/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

#include <memory>

#include <loia/algo.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "automationpoint.h"
#include "global/flatmap.h"
#include "mpetypes.h"
#include "types/flags.h"

namespace muse::mpe {
struct TextArticulationEvent {
    enum FlagType : unsigned char {
        NO_FLAGS = 0,
        STARTS_AT_PLAYBACK_POSITION,
    };

    loia::String text;
    layer_idx_t layer_idx = 0;
    Flags<FlagType> flags;

    bool operator==(const TextArticulationEvent &e) const noexcept {
        return text == e.text && layer_idx == e.layer_idx && flags == e.flags;
    }
};

using TextArticulationEventList = loia::Vec<TextArticulationEvent>;

struct SoundPresetChangeEvent {
    loia::String code;
    layer_idx_t layer_idx = 0;

    bool operator==(const SoundPresetChangeEvent &e) const noexcept { return code == e.code && layer_idx == e.layer_idx; }
};

using SoundPresetChangeEventList = loia::Vec<SoundPresetChangeEvent>;

struct SyllableEvent {
    enum FlagType : unsigned char {
        NO_FLAGS = 0,
        STARTS_AT_PLAYBACK_POSITION,
        HYPHENED_TO_NEXT,
    };

    loia::String text;
    layer_idx_t layer_idx = 0;
    Flags<FlagType> flags;

    bool operator==(const SyllableEvent &e) const noexcept { return text == e.text && layer_idx == e.layer_idx && flags == e.flags; }
};

using SyllableEventList = loia::Vec<SyllableEvent>;

using DynamicAutomationMap = AutomationCurve<timestamp_t>;

struct DynamicAutomationLayers : muse::FlatMap<layer_idx_t, std::shared_ptr<const DynamicAutomationMap>> {
    using Base = muse::FlatMap<layer_idx_t, std::shared_ptr<const DynamicAutomationMap>>;
    using Base::Base;

    friend bool operator==(const DynamicAutomationLayers &lhs, const DynamicAutomationLayers &rhs) noexcept {
        if (lhs.size() != rhs.size()) {
            return false;
        }
        return loia::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), [](const auto &a, const auto &b) noexcept {
            return a.first == b.first && (a.second == b.second || (a.second && b.second && *a.second == *b.second));
        });
    }
};

} // namespace muse::mpe
