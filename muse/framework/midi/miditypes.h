/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

#include <loia/btree.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "midievent.h"

namespace muse::midi {
using track_t = loia::i32;
using program_t = loia::i32;
using bank_t = loia::i32;
using tick_t = loia::u32;
using tempo_t = loia::u32;
using velocity_t = loia::u16;
using note_idx_t = loia::u8;
using TempoMap = loia::BTreeMap<tick_t, tempo_t>;
using Events = loia::BTreeMap<tick_t, loia::Vec<Event>>;

inline constexpr int modwheel_controller = 1;
inline constexpr int expression_controller = 11;
inline constexpr int sustain_pedal_controller = 64;
inline constexpr int sostenuto_pedal_controller = 66;

struct Program {
    inline Program(bank_t b = 0, program_t p = 0) : bank(b), program(p) {}

    bank_t bank = 0;
    program_t program = 0;

    inline bool operator==(const Program &other) const noexcept { return bank == other.bank && program == other.program; }

    inline bool operator<(const Program &other) const noexcept {
        if (bank < other.bank) {
            return true;
        }

        if (bank == other.bank) {
            return program < other.program;
        }

        return false;
    }
};

struct Programs : loia::Vec<midi::Program> {
    using trivially_relocatable_self = Programs;
    using loia::Vec<midi::Program>::Vec;
    Programs() noexcept = default;

    template <class... Ps>
        requires(sizeof...(Ps) > 0 && (loia::SameAs<loia::remove_cvref_t<Ps>, midi::Program> && ...))
    Programs(Ps &&...programs) {
        this->reserve_exact(sizeof...(Ps));
        (this->push_back(loia::forward<Ps>(programs)), ...);
    }
};

struct MidiMapping {
    int division = 480;
    TempoMap tempo;
    Programs programms;

    inline bool is_valid() const { return !programms.empty() && !tempo.empty(); }

    inline bool operator==(const MidiMapping &other) const {
        return division == other.division && tempo == other.tempo && programms == other.programms;
    }
};
} // namespace muse::midi
