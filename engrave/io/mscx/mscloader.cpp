module;
#include "engrave/base/macros/global.h"

module engrave.io.mscx;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

extern "C++" {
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

using namespace engrave::base;
using namespace engrave::base::io;
using namespace engrave::score;
using namespace engrave::score::rw;

static EngravingResult<void> validate_reader_version(int version, bool ignore_version_error) {
    if (version < 460) {
        return make_error(Err::FILE_TOO_OLD);
    }
    if (!ignore_version_error && version > Constants::msc_version) {
        return make_error(Err::FILE_TOO_NEW);
    }

    return {};
}

EngravingResult<void> MscLoader::load_mscz(MasterScore *master_score, MscReader &msc_reader, rw::ReadInOutData *in_out,
                                           bool ignore_version_error) {

    IF_ASSERT_FAILED(msc_reader.is_opened()) { return make_error(Err::FILE_OPEN_ERROR, msc_reader.params().file_path.view()); }
    return load(master_score, &msc_reader, {}, in_out, ignore_version_error);
}

EngravingResult<void> MscLoader::load_mscx(MasterScore *score, loia::Span<const loia::u8> xml, rw::ReadInOutData *out) {
    return load(score, nullptr, xml, out, false);
}

EngravingResult<void> MscLoader::load(MasterScore *master_score, MscReader *reader, loia::Span<const loia::u8> score_data,
                                      rw::ReadInOutData *in_out, bool ignore_version_error) {
    // A standalone MSCX has the same defaults as a container with no sidecars.
    if (!reader || reader->is_container()) {
        // Read style
        if (reader) {
            loia::Vec<loia::u8> style_data = reader->read_style_file();
            if (!style_data.empty()) {
                auto buf = Buffer::opened(IODevice::READ_ONLY, &style_data);
                master_score->mut_style().read(&buf);
                if (in_out) {
                    in_out->original_spatium = master_score->style().spatium();
                }
            }
        }

        // Read ChordList
        {
            bool chord_list_ok = false;
            loia::Vec<loia::u8> chord_list_data;
            if (reader) chord_list_data = reader->read_chord_list_file();
            if (!chord_list_data.empty()) {
                auto buf = Buffer::opened(IODevice::READ_ONLY, &chord_list_data);

                chord_list_ok = master_score->chord_list()->read(&buf);
            }

            master_score->chord_list()->set_custom_chord_list(chord_list_ok);

            if (!chord_list_ok) {
                // See also ReadChordListHook::validate()
                MStyle &style = master_score->mut_style();
                ChordList *chord_list = master_score->chord_list();

                bool custom = style.style_v(Sid::CHORD_STYLE).value<ChordStylePreset>() == ChordStylePreset::CUSTOM;
                chord_list->set_custom_chord_list(custom);

                // Ensure that `checkChordList` loads the default chord list
                chord_list->unload();
            }
        }

        // Read images
        {
            if (reader) {
                loia::Vec<loia::String> images = reader->image_file_names();
                for (const loia::String &name : images) {
                    image_store().add(name.view(), reader->read_image_file(name));
                }
            }
        }
    }

    ReadInOutData master_read_out_data;
    if (!in_out) {
        in_out = &master_read_out_data;
    }

    EngravingResult<void> ret;

    // Read score
    {
        loia::Vec<loia::u8> extracted;
        if (reader) {
            extracted = reader->read_score_file();
            if (reader->has_error()) return make_error(Err::FILE_CRITICALLY_CORRUPTED, loia::String("cannot read native ZIP score data"));
            score_data = extracted;
        }
        loia::String doc_name = engrave::base::text_ops::from_utf8(loia::path::filename(master_score->file_path()));

        XmlReader xml(score_data);
        xml.set_doc_name(doc_name);

        ret = read_master_score(master_score, xml, ignore_version_error, in_out);
    }

    // Read excerpts
    if (ret && reader && reader->is_container()) {
        loia::Vec<loia::String> excerpt_file_names = reader->excerpt_file_names();
        for (const loia::String &excerpt_file_name : excerpt_file_names) {
            loia::Vec<loia::u8> excerpt_style_data = reader->read_excerpt_style_file(excerpt_file_name);
            loia::Vec<loia::u8> excerpt_data = reader->read_excerpt_file(excerpt_file_name);
            if (reader->has_error() || excerpt_data.empty())
                return make_error(Err::FILE_CRITICALLY_CORRUPTED, "cannot read excerpt " + excerpt_file_name);

            auto part_owner = master_score->create_score();
            Score *part_score = part_owner.get();

            const int defaults_version = master_score->style().default_style_version();
            part_score->set_style(DefaultStyle::resolve_style_defaults(defaults_version));
            part_score->mut_style().set_default_style_version(defaults_version);

            auto ex = loia::make_box<Excerpt>(master_score);
            ex->set_excerpt_score(loia::move(part_owner));
            ex->set_file_name(excerpt_file_name);

            auto excerpt_style_buf = Buffer::opened(IODevice::READ_ONLY, &excerpt_style_data);
            part_score->mut_style().read(&excerpt_style_buf);

            XmlReader xml(excerpt_data);
            xml.set_doc_name(excerpt_file_name);

            ReadInOutData part_read_in_data;
            part_read_in_data.links = in_out->links;
            part_read_in_data.repair_pitch = in_out->repair_pitch;
            part_read_in_data.transaction_snapshot = in_out->transaction_snapshot;

            ret = validate_reader_version(master_score->msc_version(), ignore_version_error);
            if (!ret) {
                break;
            }

            ret = Reader(master_score->msc_version()).read_score_file(part_score, xml, &part_read_in_data);
            if (!ret) {
                break;
            }
            if (xml.error() != XmlReader::NO_ERROR) return make_error(Err::FILE_CRITICALLY_CORRUPTED, xml.error_string());

            Excerpt::link_measures(part_score, master_score);

            if (ex->name().empty()) {
                // If no excerpt name tag was found while reading, try the "partName" meta tag
                const loia::String name_from_meta = part_score->meta_tag("partName");

                if (name_from_meta.empty()) {
                    // If that's also empty, fall back to the filename
                    ex->set_name(excerpt_file_name, /*saveAndNotify=*/false);
                } else {
                    ex->set_name(name_from_meta, /*saveAndNotify=*/false);
                }
            }

            master_score->add_excerpt(loia::move(ex));
        }
    }

    // Compatibility conversions
    // NOTE: must be done after all score and parts have been read
    compat::CompatUtils::do_compatibility_conversions(master_score);

    // Read automation
    {
        loia::Vec<loia::u8> ba;
        if (reader) ba = reader->read_automation_json_file();
        if (reader && reader->has_error())
            return make_error(Err::FILE_CRITICALLY_CORRUPTED, loia::String("cannot read native ZIP automation data"));
        auto automation_data = loia::make_arc<AutomationData>();
        AutomationRW::read(*automation_data, ba);
        master_score->set_automation_data(loia::move(automation_data));
    }

    return ret;
}

EngravingResult<void> MscLoader::read_master_score(MasterScore *score, XmlReader &e, bool ignore_version_error, ReadInOutData *out) {
    while (e.read_next_start_element()) {
        if (e.name() == "museScore") {
            const loia::String version = e.attribute("version");
            const loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(version, '.');
            if (sl.size() < 2) return make_error(Err::FILE_BAD_FORMAT);
            score->set_msc_version(engrave::base::text_ops::to_int(sl[0]) * 100 + engrave::base::text_ops::to_int(sl[1]));
            if (score->msc_version() < 460) {
                return make_error(Err::FILE_TOO_OLD,
                                  "written by MuseScore " + version + "; scores from before MuseScore 4.6 are not supported");
            }

            if (auto ver_ret = validate_reader_version(score->msc_version(), ignore_version_error); !ver_ret) {
                return ver_ret;
            }

            score->check_chord_list();

            auto ret = Reader(score->msc_version()).read_score_file(score, e, out);

            score->set_excerpts_changed(false);

            return ret;
        } else {
            e.unknown();
        }
    }

    return make_error(Err::FILE_CRITICALLY_CORRUPTED, e.error_string());
}
} // extern "C++"
