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
#pragma once

#include <loia/arc.h>
#include <loia/str_view.h>
#include <loia/string.h>

#include "engravingerrors.h"
#include "engravingservices.h"
#include "infrastructure/mscreader.h"
#include "infrastructure/mscwriter.h"
#include "types/types.h"

//! NOTE In addition to the score itself, the mscz file also stores other data,
//! such as synthesizer, mixer settings, omr, etc.
//! We should talk not just about the score, but about the Project.
//! So, the Engraving Project contains the score and all other data,
//! such as additional styles, sound settings, sound samples, and others.
//!
//! To simplify logic and reduce combinatorics,
//! we need to strive to ensure that there is work with the project everywhere;
//! accordingly, only the project should create and load the master score.

namespace mu::engraving::rw {
struct ReadInOutData;
} // namespace mu::engraving::rw

namespace mu::engraving::write {
struct WriteContext;
} // namespace mu::engraving::write

namespace mu::engraving {
struct MasterScore;
struct MStyle;

struct EngravingProject {
    ~EngravingProject() noexcept;

    EngravingProject(const EngravingProject &) = delete;
    EngravingProject &operator=(const EngravingProject &) = delete;
    EngravingProject(EngravingProject &&) = delete;
    EngravingProject &operator=(EngravingProject &&) = delete;

    // services must outlive the project.
    static loia::Arc<EngravingProject> create(const EngravingServices &services);
    static loia::Arc<EngravingProject> create(const MStyle &style, const EngravingServices &services);

    const loia::String &file_path() const;
    void set_file_path(loia::StrView path);

    loia::String app_version() const;
    int msc_version() const;

    bool read_only() const;

    MasterScore *master_score() const;
    void set_master_score(MasterScore *score);
    EngravingResult<void> setup_master_score(bool force_mode);

    EngravingResult<void> load_mscz(const MscReader &msc, rw::ReadInOutData *data, bool ignore_version_error);
    bool write_mscz(MscWriter &writer, const write::WriteContext *ctx = nullptr);

    bool is_corrupted_upon_loading() const;
    EngravingResult<void> check_corrupted() const;

private:
    friend struct MasterScore;

    EngravingProject(const EngravingServices &services, const MStyle &style, loia::Weak<EngravingProject> self);

    const EngravingServices &services_;
    MasterScore *master_score_ = nullptr;

    bool is_corrupted_upon_loading_ = false;
};

using EngravingProjectPtr = loia::Arc<EngravingProject>;
} // namespace mu::engraving
