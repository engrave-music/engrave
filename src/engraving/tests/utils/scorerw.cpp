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

#include "scorerw.h"

#include <stdexcept>

#include <loia/fmt.h>
#include <loia/fs.h>
#include <loia/path.h>
#include <loia/rng.h>
#include <loia/string.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/runtime/resource_filesystem.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/factory.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/rw/mscloader.h"
#include "engraving/rw/reader.h"
#include "engraving/rw/write/twrite.h"
#include "engraving/rw/write/writer.h"
#include "engraving/style/defaultstyle.h"
#include "engraving/types/constants.h"
#include "global/io/buffer.h"
#include "log.h"

using namespace mu;
using namespace muse::io;
using namespace mu::engraving;

String ScoreRW::root_path_;
const EngravingServices *ScoreRW::services_ = nullptr;

void ScoreRW::set_root_path(const String &path) { root_path_ = path; }

String ScoreRW::root_path() { return root_path_; }

void ScoreRW::set_services(const EngravingServices *services) { services_ = services; }

const EngravingServices &ScoreRW::services() { return *services_; }

namespace {
Err load_mscz_or_mscx(MasterScore *score, loia::StrView path) {
    MscReader::Params params;
    params.file_path = path;
    params.mode = msc_io_mode_by_suffix(suffix_lower(path));

    MscReader reader(params);
    if (const auto opened = reader.open(); !opened) {
        return opened.error().code;
    }
    const auto loaded = MscLoader().load_mscz(score, reader, nullptr, false);
    return loaded ? Err::NO_ERROR : loaded.error().code;
}
} // namespace

MasterScore *ScoreRW::read_score(const String &name, bool is_absolute_path, ImportFunc import_func) {
    const loia::String path = (is_absolute_path ? name : root_path() + u"/" + name).to_loia_string();
    MasterScore *score = new MasterScore(services(), DefaultStyle::base_style());
    score->set_file_path(path);
    const auto suffix = suffix_lower(path);

    ScoreLoad sl;
    Err rv;
    if (suffix == "mscz" || suffix == "mscx") {
        rv = load_mscz_or_mscx(score, path);
    } else if (import_func) {
        rv = import_func(score, path);
    } else {
        rv = Err::FILE_UNKNOWN_TYPE;
    }

    if (rv != Err::NO_ERROR) {
        LOGE() << "can't load score, path: " << path;
        delete score;
        return nullptr;
    }

    engrave::assign_missing_ids(*score);
    score->update_repeat_list(false);
    for (Score *s : score->score_list()) {
        s->do_layout();
    }

    score->init_automation();
    return score;
}

namespace {
loia::String &scratch_dir() {
    static loia::String dir;
    return dir;
}
} // namespace

String ScoreRW::scratch_path(const String &name) {
    const loia::String utf8_name = name.to_loia_string();
    if (loia::path::is_absolute(utf8_name)) {
        return name;
    }

    loia::String &dir = scratch_dir();
    if (dir.empty()) {
        // Throws if no temp directory is available rather than falling back to the cwd. create_directory returns
        // false when the name already exists, so each process reserves a directory of its own.
        const auto temp = loia::fs::temp_directory_path();
        if (!temp) throw std::runtime_error("ScoreRW: cannot resolve temp directory");
        loia::Xoshiro256 entropy =
            loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(static_cast<loia::u64>(reinterpret_cast<loia::usize>(&dir))));
        loia::String candidate;
        for (;;) {
            candidate = loia::path::join(*temp, loia::format("engrave-score-rw-{}{}", entropy.next_u32(), entropy.next_u32()));
            const auto created = loia::fs::create_directory(candidate);
            if (!created.is_ok()) throw std::runtime_error("ScoreRW: cannot create scratch directory");
            if (*created) break;
        }
        dir = loia::move(candidate);
    }

    const loia::String full = loia::path::join(dir, utf8_name);
    const loia::StrView parent = loia::path::parent(full);
    if (!parent.empty()) {
        const auto created = loia::fs::create_directories(parent);
        if (!created.is_ok()) throw std::runtime_error("ScoreRW: cannot create scratch parent directory");
    }
    return String::from_utf8(loia::path::to_generic(full));
}

void ScoreRW::clear_scratch() {
    loia::String &dir = scratch_dir();
    if (!dir.empty()) {
        loia::ignore = loia::fs::remove_all(dir);
        dir.clear();
    }
}

bool ScoreRW::save_score(Score *score, const String &name) { return save_source_score(score, name); }

bool ScoreRW::save_source_score(Score *score, const String &name) {
    engrave::assign_missing_ids(*score->master_score());
    const auto path = scratch_path(name).to_loia_string();
    loia::ignore = loia::fs::remove(path);

    auto output = Buffer::opened(IODevice::WRITE_ONLY);
    if (!write::Writer().write_score(score, &output)) {
        return false;
    }
    output.close();

    const auto &data = output.data();
    return muse::io::file_system()->write_file(path, {data.const_data(), data.size()}).has_value();
}

bool ScoreRW::save_score(Score *score, const String &name, ExportFunc export_func) {
    const auto path = scratch_path(name).to_loia_string();
    loia::ignore = loia::fs::remove(path);
    Err rv = export_func(score, path);

    if (rv != Err::NO_ERROR) {
        LOGE() << "can't load score, path: " << path;
        return false;
    } else {
        return true;
    }
}

muse::ByteArray ScoreRW::write_element(const EngravingItem *element) {
    auto buffer = Buffer::opened(IODevice::WRITE_ONLY);
    XmlWriter xml(&buffer);
    xml.start_document();
    write::Writer().write_item(element, xml);
    xml.flush();
    buffer.close();
    return buffer.data();
}

EngravingItem *ScoreRW::write_read_element(EngravingItem *element) {
    XmlReader e(write_element(element));
    e.read_next_start_element();
    element = Factory::create_item_by_name(e.name(), element->score()->dummy());
    rw::Reader(Constants::msc_version).read_item(element, e);
    return element;
}

bool ScoreRW::save_mime_data(muse::ByteArray mime_data, const String &save_name) {
    return muse::io::file_system()
        ->write_file(scratch_path(save_name).to_loia_string(), {mime_data.const_data(), mime_data.size()})
        .has_value();
}
