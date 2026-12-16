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

module;

#include "engrave/base/macros/global.h"

module engrave.score.test_utils;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.io.mscx;
import engrave.api.internal;

using namespace engrave::base::io;
using namespace engrave::score;

loia::String ScoreRW::root_path_;
const EngravingServices *ScoreRW::services_ = nullptr;

void ScoreRW::set_root_path(const loia::String &path) { root_path_ = path; }

loia::String ScoreRW::root_path() { return root_path_; }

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
    rw::ReadInOutData inout;
    inout.repair_pitch = false;
    const auto loaded = MscLoader().load_mscz(score, reader, &inout, false);
    return loaded ? Err::NO_ERROR : loaded.error().code;
}
} // namespace

MasterScore *ScoreRW::read_score(const loia::String &name, bool is_absolute_path, ImportFunc import_func) {
    const loia::String path = is_absolute_path ? name : root_path() + "/" + name;
    MasterScore *score = new MasterScore(services(), DefaultStyle::base_style());
    score->set_file_path(path);
    const auto suffix = suffix_lower(path);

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

loia::String ScoreRW::scratch_path(const loia::String &name) {
    if (loia::path::is_absolute(name)) {
        return name;
    }

    loia::String &dir = scratch_dir();
    if (dir.empty()) {
        // Panics if no temp directory is available rather than falling back to the cwd. create_directory returns
        // false when the name already exists, so each process reserves a directory of its own.
        const auto temp = loia::fs::temp_directory_path();
        if (!temp) loia::panic("ScoreRW: cannot resolve temp directory");
        loia::Xoshiro256 entropy =
            loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(static_cast<loia::u64>(reinterpret_cast<loia::usize>(&dir))));
        loia::String candidate;
        for (;;) {
            candidate = loia::path::join(*temp, loia::format("engrave-score-rw-{}{}", entropy.next_u32(), entropy.next_u32()));
            const auto created = loia::fs::create_directory(candidate);
            if (!created.is_ok()) loia::panic("ScoreRW: cannot create scratch directory");
            if (*created) break;
        }
        dir = loia::move(candidate);
    }

    const loia::String full = loia::path::join(dir, name);
    const loia::StrView parent = loia::path::parent(full);
    if (!parent.empty()) {
        const auto created = loia::fs::create_directories(parent);
        if (!created.is_ok()) loia::panic("ScoreRW: cannot create scratch parent directory");
    }
    return loia::path::to_generic(full);
}

void ScoreRW::clear_scratch() {
    loia::String &dir = scratch_dir();
    if (!dir.empty()) {
        loia::ignore = loia::fs::remove_all(dir);
        dir.clear();
    }
}

bool ScoreRW::save_score(Score *score, const loia::String &name) { return save_source_score(score, name); }

bool ScoreRW::save_source_score(Score *score, const loia::String &name) {
    engrave::assign_missing_ids(*score->master_score());
    const auto path = scratch_path(name);
    loia::ignore = loia::fs::remove(path);

    auto output = Buffer::opened(IODevice::WRITE_ONLY);
    // Reference files are self-contained and independent of the machine and app version.
    rw::WriteInOutData inout(score);
    inout.ctx.omit_environment = true;
    inout.ctx.embed_style_diff = true;
    inout.ctx.set_inline_excerpts(true);
    if (!write::Writer().write_score(score, &output, &inout)) {
        return false;
    }
    output.close();

    const auto &data = output.data();
    return engrave::base::io::file_system()->write_file(path, data).has_value();
}
