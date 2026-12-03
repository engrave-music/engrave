/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

#include <tuple>
#include <vector>

#include <loia/algo.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/variant.h>

#include "engraving/infrastructure/eid.h"
#include "engraving/types/types.h"
#include "global/btree.h"
#include "global/types/id.h"
#include "global/types/number.h"
#include "mpe/automationpoint.h"

namespace mu::engraving {
struct AutomationPoint {
    using Ease = muse::mpe::AutomationPoint::Ease;
    using ArrivalFromPrevious = muse::mpe::AutomationPoint::ArrivalFromPrevious;
    using ExplicitArrival = muse::mpe::AutomationPoint::ExplicitArrival;
    using InValue = muse::mpe::AutomationPoint::InValue;

    muse::mpe::AutomationPoint value;
    loia::Optional<EID> item_id; // valid if it was created from an engraving item (e.g., Dynamic)
    bool generated = false;      // true if the point was generated automatically and hasn't been edited by the user

    bool operator==(const AutomationPoint &p) const noexcept {
        return value == p.value && item_id == p.item_id && generated == p.generated;
    }
};

using utick_t = int;
using AutomationCurve = muse::BTreeMap<utick_t, AutomationPoint>;

inline loia::Optional<AutomationPoint::Ease> ease(const AutomationPoint &point) noexcept { return muse::mpe::ease(point.value); }

inline muse::real_t resolve_in_value(const AutomationCurve &curve, AutomationCurve::const_iterator it) {
    const loia::Optional<muse::real_t> prev_out_value =
        it == curve.begin() ? loia::nullopt : loia::Optional(std::prev(it)->second.value.out_value);
    return muse::mpe::resolve_in_value(it->second.value, prev_out_value);
}

enum class AutomationType : unsigned char {
    UNKNOWN = 0,
    DYNAMICS,
    TEMPO,
    VOLUME,
    PAN,
};

struct AutomationCurveKey {
    //! NOTE: applies to a whole instrument (e.g. Volume, Pan)
    struct Instrument {
        InstrumentTrackId track_id;

        bool is_valid() const { return track_id.is_valid(); }

        bool operator==(const Instrument &o) const noexcept { return track_id == o.track_id; }

        bool operator<(const Instrument &o) const noexcept { return track_id < o.track_id; }
    };

    //! NOTE: applies to a specific staff (and optionally voice) (e.g. Dynamics)
    struct StaffVoice {
        muse::ID staff_id;
        loia::Optional<size_t> voice_idx;

        bool is_valid() const { return staff_id.is_valid(); }

        bool operator==(const StaffVoice &o) const noexcept { return staff_id == o.staff_id && voice_idx == o.voice_idx; }

        bool operator<(const StaffVoice &o) const noexcept {
            if (staff_id != o.staff_id) return staff_id < o.staff_id;
            if (voice_idx.has_value() != o.voice_idx.has_value()) return !voice_idx.has_value();
            return voice_idx.has_value() && *voice_idx < *o.voice_idx;
        }
    };

    //! NOTE: loia::Monostate scope means the key applies to the whole score (e.g. Tempo)
    using Scope = loia::Variant<loia::Monostate, Instrument, StaffVoice>;

    AutomationType type = AutomationType::UNKNOWN;
    Scope scope;

    static AutomationCurveKey global(AutomationType type) {
        AutomationCurveKey key;
        key.type = type;
        return key;
    }

    static AutomationCurveKey instrument(AutomationType type, const InstrumentTrackId &track_id) {
        AutomationCurveKey key;
        key.type = type;
        key.scope = Instrument{track_id};
        return key;
    }

    static AutomationCurveKey staff(AutomationType type, const muse::ID &staff_id, loia::Optional<size_t> voice_idx = loia::nullopt) {
        AutomationCurveKey key;
        key.type = type;
        key.scope = StaffVoice{staff_id, voice_idx};
        return key;
    }

    bool is_valid() const {
        if (type == AutomationType::UNKNOWN) {
            return false;
        }

        return loia::visit(
            [](const auto &s) {
                using T = loia::decay_t<decltype(s)>;
                if constexpr (loia::is_same_v<T, loia::Monostate>) {
                    return true;
                } else {
                    return s.is_valid();
                }
            },
            scope);
    }

    bool is_global() const { return loia::holds_alternative<loia::Monostate>(scope); }

    loia::Optional<InstrumentTrackId> track_id() const {
        const Instrument *instrument = loia::get_if<Instrument>(&scope);
        return instrument ? loia::Optional(instrument->track_id) : loia::nullopt;
    }

    loia::Optional<muse::ID> staff_id() const {
        const StaffVoice *staff_voice = loia::get_if<StaffVoice>(&scope);
        return staff_voice ? loia::Optional(staff_voice->staff_id) : loia::nullopt;
    }

    loia::Optional<size_t> voice_idx() const {
        const StaffVoice *staff_voice = loia::get_if<StaffVoice>(&scope);
        return staff_voice ? staff_voice->voice_idx : loia::nullopt;
    }

    //! NOTE: same staff, but the shared (voice-independent) curve
    AutomationCurveKey without_voice() const {
        AutomationCurveKey copy = *this;
        if (StaffVoice *staff_voice = loia::get_if<StaffVoice>(&copy.scope)) {
            staff_voice->voice_idx = loia::nullopt;
        }
        return copy;
    }

    bool operator==(const AutomationCurveKey &k) const noexcept { return type == k.type && scope == k.scope; }

    bool operator<(const AutomationCurveKey &k) const noexcept { return std::tie(type, scope) < std::tie(k.type, k.scope); }
};

using AutomationCurveMap = muse::BTreeMap<AutomationCurveKey, AutomationCurve>;

inline const AutomationCurveKey tempo_key = AutomationCurveKey::global(AutomationType::TEMPO);

struct AutomationPointEdit {
    //! NOTE: write point at tick
    struct SetPoint {
        AutomationPoint point;
    };

    //! NOTE: write point at tick, removing whatever point currently sits at from
    struct MovePoint {
        AutomationPoint point;
        utick_t from = 0;
    };

    //! NOTE: erase whatever point currently sits at tick
    struct ErasePoint {};

    utick_t tick = 0; // destination tick for SetPoint/MovePoint, or the tick to erase for ErasePoint
    loia::Variant<SetPoint, MovePoint, ErasePoint> change;
};

using AutomationPointEdits = std::vector<AutomationPointEdit>;

struct AutomationChanges {
    bool is_full_reset = false;
    muse::BTreeSet<AutomationCurveKey> affected_keys;
    utick_t tick_from = -1;
    utick_t tick_to = -1;

    bool is_empty() const { return !is_full_reset && affected_keys.empty(); }

    void extend(utick_t from, utick_t to) {
        tick_from = (tick_from < 0) ? from : loia::min(tick_from, from);
        tick_to = loia::max(tick_to, to);
    }

    void extend(const AutomationCurveKey &key, utick_t from, utick_t to) {
        affected_keys.insert(key);
        extend(from, to);
    }

    void clear() { *this = {}; }
};
} // namespace mu::engraving
