/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

#include <vector>

#include <loia/utility.h>

#include "playback/renderingcontext.h"

namespace mu::engraving {
struct Chord;

struct GraceChordCtx {
    RenderingContext principal_chord_ctx;
    //! The group of the requested type
    std::vector<loia::Pair<const Chord *, RenderingContext>> grace_chord_ctx_list;
    //! The after-graces when the requested type is a before-grace and the principal has both groups
    std::vector<loia::Pair<const Chord *, RenderingContext>> after_grace_chord_ctx_list;

    static GraceChordCtx build_ctx(const Chord *chord, const muse::mpe::ArticulationType type, const RenderingContext &ctx);
};
} // namespace mu::engraving
