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

#include "../infrastructure/mscreader.h"
#include "engraving/engravingerrors.h"

namespace mu::engraving::rw {
struct ReadInOutData;
} // namespace mu::engraving::rw

namespace mu::engraving {
struct MasterScore;
struct XmlReader;

struct MscLoader {
    MscLoader() = default;

    EngravingResult<void> load_mscz(MasterScore *score, const MscReader &msc_reader, rw::ReadInOutData *out, bool ignore_version_error);

private:
    friend struct MasterScore;
    EngravingResult<void> read_master_score(MasterScore *score, XmlReader &, bool ignore_version_error, rw::ReadInOutData *out = nullptr);
};
} // namespace mu::engraving
