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
#ifndef MU_ENGRAVING_READCHORDLISTHOOK_H
#define MU_ENGRAVING_READCHORDLISTHOOK_H

#include <loia/string.h>

namespace mu::engraving {
struct XmlReader;
struct Score;
} // namespace mu::engraving

namespace mu::engraving::compat {
struct ReadChordListHook {
    ReadChordListHook(Score *score);

    void read(XmlReader &e);
    void validate();

private:
    Score *score_ = nullptr;
    bool chord_list_tag_ = false;
    loia::String old_chord_description_file_;
};
} // namespace mu::engraving::compat

#endif // MU_ENGRAVING_READCHORDLISTHOOK_H
