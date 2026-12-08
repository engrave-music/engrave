/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "mscsaver.h"

#include <loia/diag.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "dom/excerpt.h"
#include "dom/imageStore.h"
#include "dom/masterscore.h"
#include "dom/utils.h"
#include "engraving/automation/internal/automationrw.h"
#include "global/io/buffer.h"
#include "global/io/writebudget.h"
#include "global/types/text_ops.h"
#include "inoutdata.h"
#include "log.h"
#include "write/writer.h"

using namespace mu;
using namespace muse;
using namespace muse::io;
using namespace mu::engraving;
using namespace mu::engraving::rw;

namespace {
struct EntryBuffer final : Buffer {
    EntryBuffer(OpenMode mode, loia::Vec<loia::u8> &data) : Buffer(&data) { open(mode); }
protected:
    bool resize_data(loia::usize size) override {
        if (active_write_budget && !active_write_budget->entry_size(size)) return false;
        return Buffer::resize_data(size);
    }
};
} // namespace

bool MscSaver::write_mscz(MasterScore *score, MscWriter &msc_writer, const write::WriteContext *ctx) {

    IF_ASSERT_FAILED(msc_writer.is_opened()) { return false; }

    const bool transaction_snapshot = ctx && ctx->transaction_snapshot();

    const auto budget_failed = []() noexcept { return active_write_budget && active_write_budget->failed(); };
    const auto fail = [&]() noexcept -> bool {
        msc_writer.set_error();
        return false;
    };

    // Write style of MasterScore
    {
        //! NOTE The style is writing to a separate file only for the master score.
        //! At the moment, the style for the parts is still writing to the score file.
        loia::Vec<loia::u8> style_data;
        EntryBuffer style_buf(IODevice::WRITE_ONLY, style_data);
        if (!score->style().write(&style_buf, transaction_snapshot) || budget_failed()) {
            return fail();
        }
        msc_writer.write_style_file(style_data);
        if (msc_writer.has_error() || budget_failed()) {
            return fail();
        }
    }

    WriteInOutData master_write_out_data(score);

    if (ctx) {
        master_write_out_data.ctx = *ctx;
    }

    // Write MasterScore
    {
        loia::Vec<loia::u8> score_data;
        EntryBuffer score_buf(IODevice::READ_WRITE, score_data);

        if (!write::Writer().write_score(score, &score_buf, &master_write_out_data) || budget_failed()) {
            return fail();
        }

        msc_writer.write_score_file(score_data);
        if (msc_writer.has_error() || budget_failed()) {
            return fail();
        }
    }

    // Write Excerpts
    {
        if (!ctx || !ctx->should_write_range()) {
            const loia::Vec<Excerpt *> &excerpts = score->excerpts();

            struct ExcerptData {
                loia::String file_name;
                loia::Vec<loia::u8> style_data;
                loia::Vec<loia::u8> score_data;
                bool ok = false;
            };

            auto serialize_excerpt = [master_write_out_data, score, transaction_snapshot,
                                      &budget_failed](Excerpt *excerpt, loia::usize excerpt_index) -> ExcerptData {
                Score *part_score = excerpt->excerpt_score();
                IF_ASSERT_FAILED(part_score && part_score != score) { return ExcerptData(); }

                ExcerptData data;
                data.file_name = muse::text_ops::arg("%1_%2", muse::text_ops::number(excerpt_index), escape_file_name(excerpt->name()));

                EntryBuffer style_buf(IODevice::WRITE_ONLY, data.style_data);
                if (!part_score->style().write(&style_buf, transaction_snapshot) || budget_failed()) {
                    return data;
                }

                WriteInOutData write_out_data = master_write_out_data;
                EntryBuffer score_buf(IODevice::READ_WRITE, data.score_data);
                if (!write::Writer().write_score(part_score, &score_buf, &write_out_data) || budget_failed()) {
                    return data;
                }

                data.ok = true;
                return data;
            };

            for (loia::usize excerpt_index = 0; excerpt_index < excerpts.size(); ++excerpt_index) {
                if (budget_failed()) {
                    return fail();
                }
                Excerpt *excerpt = excerpts[excerpt_index];

                ExcerptData data = serialize_excerpt(excerpt, excerpt_index);
                if (!data.ok || budget_failed()) {
                    return fail();
                }
                msc_writer.add_excerpt_style_file(data.file_name, data.style_data);
                msc_writer.add_excerpt_file(data.file_name, data.score_data);
                if (msc_writer.has_error() || budget_failed()) {
                    return fail();
                }
            }
        }
    }

    // Write ChordList
    {
        ChordList *chord_list = score->chord_list();
        if (chord_list->custom_chord_list() && !chord_list->empty()) {
            loia::Vec<loia::u8> chl_data;
            EntryBuffer chl_buf(IODevice::WRITE_ONLY, chl_data);
            if (!chord_list->write(&chl_buf, transaction_snapshot) || budget_failed()) {
                return fail();
            }
            msc_writer.write_chord_list_file(chl_data);
            if (msc_writer.has_error() || budget_failed()) {
                return fail();
            }
        }
    }

    // Write images
    {
        for (ImageStoreItem *ip : image_store()) {
            if (budget_failed()) {
                return fail();
            }
            if (!ip->is_used(score)) {
                continue;
            }
            msc_writer.add_image_file(loia::String(ip->hash_name()), ip->buffer());
            if (msc_writer.has_error() || budget_failed()) {
                return fail();
            }
        }
    }

    // Write automation
    {
        if (score->automation_data()) {
            auto data = AutomationRW::write(**score->automation_data(), false /*writeGenerated*/);
            if (!data) {
                loia::emplace_diag<loia::String>(data.error());
                return fail();
            }
            if (!data->empty()) {
                msc_writer.write_automation_json_file(*data);
                if (msc_writer.has_error() || budget_failed()) {
                    return fail();
                }
            }
        }
    }

    if (msc_writer.has_error() || budget_failed()) {
        return fail();
    }
    return true;
}
