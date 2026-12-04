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

#ifndef MU_ENGRAVING_SETUPRESOLVERBASE_H
#define MU_ENGRAVING_SETUPRESOLVERBASE_H

#include <cassert>

#include <loia/optional.h>

#include "dom/instrument.h"
#include "mpe/playbacksetupdata.h"

namespace mu::engraving {
template <class T>
struct SetupDataResolverBase {
    static bool resolve(const Instrument *instrument, muse::mpe::PlaybackSetupData &result) {
        assert(instrument);
        if (!instrument) {
            return false;
        }

        result = T::do_resolve(instrument);
        result.supports_single_note_dynamics = instrument->single_note_dynamics();
        result.music_xml_sound_id = loia::Optional(instrument->music_xml_id().to_loia_string());

        return result.is_valid();
    }
};
} // namespace mu::engraving

#endif // MU_ENGRAVING_SETUPRESOLVERBASE_H
