/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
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
#include "reader.h"

#include "compat/mmrestsources.h"
#include "compat/readchordlisthook.h"
#include "dom/chord.h"
#include "dom/dummyparent.h"
#include "dom/excerpt.h"
#include "dom/factory.h"
#include "dom/lyrics.h"
#include "dom/masterscore.h"
#include "dom/measure.h"
#include "dom/part.h"
#include "dom/score.h"
#include "dom/scoreorder.h"
#include "dom/sharedpart.h"
#include "dom/spanner.h"
#include "dom/staff.h"
#include "dom/text.h"
#include "dom/utils.h"
#include "engravingerrors.h"
#include "global/types/text_ops.h"
#include "inoutdata.h"
#include "log.h"
#include "read/staffread.h"
#include "read/tread.h"
#include "style/defaultstyle.h"

using namespace mu::engraving;
using namespace mu::engraving::read;
using namespace mu::engraving::rw;

EngravingResult<void> Reader::read_score_file(Score *score, XmlReader &e, ReadInOutData *data) {
    ReadContext ctx(score, format_version_);
    if (data) {
        if (data->overridden_spatium.has_value()) {
            ctx.set_spatium(data->overridden_spatium.value());
        }

        ctx.set_properties_to_skip(data->properties_to_skip);
        ctx.transaction_snapshot = !ctx.is_legacy_format() && data->transaction_snapshot;
    }

    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "programVersion") {
            loia::String ver = e.read_text();
            if (score->is_master()) {
                score->set_mscore_version(ver);
            }
        } else if (tag == "programRevision") {
            int rev = e.read_int(nullptr, 16);
            if (score->is_master()) {
                score->set_mscore_revision(rev);
            }
        } else if (tag == "Score") {
            if (!read_score_tag(score, e, ctx)) {
                if (e.error() == muse::XmlStreamReader::CUSTOM_ERROR) {
                    return make_error(Err::FILE_CRITICALLY_CORRUPTED, e.error_string());
                }
                return make_error(Err::FILE_BAD_FORMAT, e.error_string());
            }
        } else if (tag == "museScore") {
            // pass
        } else {
            e.unknown();
        }
    }

    if (!score->is_master()) {
        Excerpt *ex = score->excerpt();
        ex->set_tracks_mapping(ctx.tracks());
    }

    if (ctx.is_legacy_format()) {
        ctx.clear_orphaned_connectors();
    }

    return {};
}

bool Reader::read_score_tag(Score *score, XmlReader &e, ReadContext &ctx) {
    loia::Vec<int> sys_staves;
    while (e.read_next_start_element()) {
        ctx.set_track(muse::nidx);
        const loia::StrView tag(e.name());
        if (tag == "eid") {
            TRead::read_item_eid(score, e, ctx);
        } else if (tag == "Staff") {
            StaffRead::read_staff(score, e, ctx);
        } else if (tag == "Synthesizer") {
            score->synthesizer_state_.read(e);
        } else if (tag == "page-offset") {
            score->page_number_offset_ = e.read_int();
        } else if (tag == "Division") {
            score->file_division_ = e.read_int();
        } else if (tag == "open") {
            score->is_open_ = e.read_bool();
        } else if (tag == "showInvisible") {
            score->show_invisible_ = e.read_int();
        } else if (tag == "showUnprintable") {
            score->show_unprintable_ = e.read_int();
        } else if (tag == "showFrames") {
            score->show_frames_ = e.read_int();
        } else if (tag == "showMargins") {
            score->show_pageborders_ = e.read_int();
        } else if (tag == "showSoundFlags") {
            score->show_sound_flags_ = e.read_int();
        } else if (tag == "markIrregularMeasures") {
            score->mark_irregular_measures_ = e.read_int();
        } else if (tag == "Style") {
            // Since version 400, the Style is usually stored in a separate file,
            // but we also support reading it from the mscx file.
            compat::ReadChordListHook clhook(score);
            score->style().read(e, &clhook, score->msc_version());
            score->engraving_font_ = score->engraving_fonts()->font_by_name(score->style().style_st(Sid::MUSICAL_SYMBOL_FONT).view());
        } else if (tag == "copyright" || tag == "rights") {
            score->set_meta_tag("copyright", Text::read_xml_text(e, score));
        } else if (tag == "movement-number") {
            score->set_meta_tag("movementNumber", e.read_text());
        } else if (tag == "movement-title") {
            score->set_meta_tag("movementTitle", e.read_text());
        } else if (tag == "work-number") {
            score->set_meta_tag("workNumber", e.read_text());
        } else if (tag == "work-title") {
            score->set_meta_tag("workTitle", e.read_text());
        } else if (tag == "source") {
            score->set_meta_tag("source", e.read_text());
        } else if (tag == "metaTag") {
            loia::String name = e.attribute("name");
            score->set_meta_tag(name, e.read_text());
        } else if (tag == "Order") {
            ScoreOrder order;
            order.read(e);
            if (order.is_valid()) {
                score->set_score_order(order);
            }
        } else if (tag == "SystemObjects") {
            score->clear_system_object_staves();
            while (e.read_next_start_element()) {
                if (e.name() == "Instance") {
                    int staff_idx = muse::text_ops::to_int(e.attribute("staffId")) - 1;
                    if (staff_idx > 0) {
                        sys_staves.push_back(staff_idx);
                    }
                    e.skip_current_element();
                } else {
                    e.skip_current_element();
                }
            }
        } else if (!ctx.is_legacy_format() && tag == "PageLocks") {
            TRead::read_page_locks(score, e);
        } else if (tag == "SystemLocks") {
            TRead::read_system_locks(score, e);
        } else if (tag == "SystemDividers") {
            TRead::read_system_dividers(score, e, ctx);
        } else if (!ctx.is_legacy_format() && tag == "SpannerMap") {
            TRead::read_score_spanners(score, e, ctx);
        } else if (tag == "Part") {
            Part *part = Factory::create_part(score);
            TRead::read(part, e, ctx);
            score->append_part(part);
        } else if (!ctx.is_legacy_format() && tag == "SharedPart") {
            SharedPart *shared_part = Factory::create_shared_part(score);
            TRead::read(shared_part, e, ctx);
            score->append_part(shared_part);
        } else if (ctx.is_legacy_format() && (tag == "HairPin" || tag == "Ottava" || tag == "TextLine" || tag == "Volta" ||
                                              tag == "Trill" || tag == "Slur" || tag == "Pedal")) {
            Spanner *s = to_spanner(Factory::create_item_by_name(tag, score->dummy()));
            TRead::read_item(s, e, ctx);
            score->add_spanner(s);
        } else if (e.name() == "initialPartId") {
            if (score->excerpt()) {
                score->excerpt()->set_initial_part_id(ID(e.read_int()));
            } else {
                e.skip_current_element();
            }
        } else if (e.name() == "Tracklist") {
            int strack = e.int_attribute("sTrack", -1);
            int dtrack = e.int_attribute("dstTrack", -1);
            if (strack != -1 && dtrack != -1) {
                ctx.tracks().emplace(static_cast<track_idx_t>(strack), static_cast<track_idx_t>(dtrack));
            }
            e.skip_current_element();
        } else if (tag == "Score") {
            // Since version 400, Excerpts are usually stored in separate files,
            // but we also support reading them from the main mscx file.

            ctx.tracks().clear(); // ???
            MasterScore *m = score->master_score();
            Score *s = m->create_score();

            const int defaults_version = m->style().default_style_version();
            s->set_style(DefaultStyle::resolve_style_defaults(defaults_version));
            s->style().set_default_style_version(defaults_version);

            Excerpt *ex = new Excerpt(m);
            ex->set_excerpt_score(s);
            ctx.set_last_measure(nullptr);

            Score *cur_score = ctx.score();
            ctx.set_score(s);

            read_score_tag(s, e, ctx); // recursion

            ctx.set_score(cur_score);

            Excerpt::link_measures(s, m);
            ex->set_tracks_mapping(ctx.tracks());
            m->add_excerpt(ex);
        } else if (tag == "name") {
            loia::String n = e.read_text();
            if (!score->is_master()) { //ignore the name if it's not a child score
                score->excerpt()->set_name(n, /*saveAndNotify=*/false);
            }
        } else if (tag == "layoutMode") {

            loia::String s = e.read_text();
            if (s == "line") {
                score->set_layout_mode(LayoutMode::LINE);
            } else if (s == "system") {
                score->set_layout_mode(LayoutMode::SYSTEM);
            } else {
                LOGD("layoutMode: %s", s.c_str());
            }
        } else {
            e.unknown();
        }
    }
    if (ctx.is_legacy_format()) {
        ctx.reconnect_broken_connectors();
    } else {
        ctx.set_mm_rest_end_measures();
        ctx.connect_note_anchored_spanners();
    }
    if (e.error() != muse::XmlStreamReader::NO_ERROR) {
        if (e.error() == muse::XmlStreamReader::CUSTOM_ERROR) {
            LOGE() << e.error_string();
        } else {
            LOGE() << muse::text_ops::arg("XML read error at byte offset %1: %2", e.byte_offset(), muse::text_ops::from_ascii(e.name()));
        }
        return false;
    }

    for (Spanner *sp : score->unmanaged_spanners()) {
        if (sp->is_lyrics_line() && to_lyrics_line(sp)->is_dash()) {
            LyricsLine *line = to_lyrics_line(sp);
            line->set_next_lyrics(
                search_next_lyrics(line->lyrics()->segment(), line->staff_idx(), line->lyrics()->verse(), line->lyrics()->placement()));
            line->set_track2(line->next_lyrics() ? line->next_lyrics()->track() : line->track());
        }
    }

    score->file_division_ = Constants::division;

    // Make sure every instrument has an instrumentId set.
    for (Part *part : score->parts()) {
        for (const auto &pair : part->instruments()) {
            pair.second->update_instrument_id();
        }
    }

    for (auto it = ctx.legacy_mmrests.begin(); it != ctx.legacy_mmrests.end();) {
        if (it->first->score() != score) {
            ++it;
            continue;
        }
        rw::restore_mm_rest_sources(*it->first, *it->second);
        it = ctx.legacy_mmrests.erase(it);
    }
    score->update_ticks_and_time_sig_map();
    if (score->is_master()) {
        // Publish the completed repeat structure before repairing tie jump points.
        static_cast<MasterScore *>(score)->invalidate_repeat_list();
        static_cast<MasterScore *>(score)->update_repeat_list(false);
    }
    score->connect_ties();
    score->remove_stale_tie_jump_points(false);

    for (Part *p : score->parts()) {
        p->update_harmony_channels(false);
    }

    score->master_score()->rebuild_midi_mapping();
    score->master_score()->update_channel();

    for (Staff *staff : score->staves()) {
        staff->update_ottava();
    }
    for (int idx : sys_staves) {
        score->add_system_object_staff(score->staff(idx));
    }

    return true;
}

void Reader::do_read_item(EngravingItem *item, XmlReader &xml) {
    ReadContext ctx(item->score(), format_version_, /* paste_mode = */ true);
    TRead::read_item(item, xml, ctx);
}
