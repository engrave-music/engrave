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

#include <cstdint>
#include <vector>

#include <loia/btree.h>

#include "midievent.h"

namespace muse::midi {
using track_t = int32_t;
using program_t = int32_t;
using bank_t = int32_t;
using tick_t = uint32_t;
using tempo_t = uint32_t;
using velocity_t = uint16_t;
using note_idx_t = uint8_t;
using TempoMap = loia::BTreeMap<tick_t, tempo_t>;
using Events = loia::BTreeMap<tick_t, std::vector<Event>>;

static constexpr int modwheel_controller = 1;
static constexpr int expression_controller = 11;
static constexpr int sustain_pedal_controller = 64;
static constexpr int sostenuto_pedal_controller = 66;

struct Program {
    Program(bank_t b = 0, program_t p = 0) : bank(b), program(p) {}

    bank_t bank = 0;
    program_t program = 0;

    bool operator==(const Program &other) const noexcept { return bank == other.bank && program == other.program; }

    bool operator<(const Program &other) const noexcept {
        if (bank < other.bank) {
            return true;
        }

        if (bank == other.bank) {
            return program < other.program;
        }

        return false;
    }
};

using Programs = std::vector<midi::Program>;

struct MidiMapping {
    int division = 480;
    TempoMap tempo;
    Programs programms;

    bool is_valid() const { return !programms.empty() && !tempo.empty(); }

    bool operator==(const MidiMapping &other) const {
        return division == other.division && tempo == other.tempo && programms == other.programms;
    }
};
} // namespace muse::midi
