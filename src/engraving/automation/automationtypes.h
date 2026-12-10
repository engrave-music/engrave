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

#include <loia/btree.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engraving/infrastructure/eid.h"
#include "engraving/types/types.h"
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

    inline bool operator==(const AutomationPoint &p) const noexcept {
        return value == p.value && item_id == p.item_id && generated == p.generated;
    }
};

using utick_t = int;
using AutomationCurve = loia::BTreeMap<utick_t, AutomationPoint>;

inline loia::Optional<AutomationPoint::Ease> ease(const AutomationPoint &point) noexcept { return muse::mpe::ease(point.value); }

inline muse::real_t resolve_in_value(const AutomationCurve &curve, AutomationCurve::const_iterator it) {
    loia::Optional<muse::real_t> prev_out_value;
    if (it != curve.begin()) {
        auto prev = it;
        --prev;
        prev_out_value = prev->second.value.out_value;
    }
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

        inline bool is_valid() const { return track_id.is_valid(); }

        inline bool operator==(const Instrument &o) const noexcept { return track_id == o.track_id; }

        inline bool operator<(const Instrument &o) const noexcept { return track_id < o.track_id; }
    };

    //! NOTE: applies to a specific staff (and optionally voice) (e.g. Dynamics)
    struct StaffVoice {
        muse::ID staff_id;
        loia::Optional<loia::usize> voice_idx;

        inline bool is_valid() const { return staff_id.is_valid(); }

        inline bool operator==(const StaffVoice &o) const noexcept { return staff_id == o.staff_id && voice_idx == o.voice_idx; }

        inline bool operator<(const StaffVoice &o) const noexcept {
            if (staff_id != o.staff_id) return staff_id < o.staff_id;
            if (voice_idx.has_value() != o.voice_idx.has_value()) return !voice_idx.has_value();
            return voice_idx.has_value() && *voice_idx < *o.voice_idx;
        }
    };

    //! NOTE: loia::Monostate scope means the key applies to the whole score (e.g. Tempo)
    using Scope = loia::Variant<loia::Monostate, Instrument, StaffVoice>;

    AutomationType type = AutomationType::UNKNOWN;
    Scope scope;

    static inline AutomationCurveKey global(AutomationType type) {
        AutomationCurveKey key;
        key.type = type;
        return key;
    }

    static inline AutomationCurveKey instrument(AutomationType type, const InstrumentTrackId &track_id) {
        AutomationCurveKey key;
        key.type = type;
        key.scope = Instrument{track_id};
        return key;
    }

    static inline AutomationCurveKey staff(AutomationType type, const muse::ID &staff_id,
                                           loia::Optional<loia::usize> voice_idx = loia::nullopt) {
        AutomationCurveKey key;
        key.type = type;
        key.scope = StaffVoice{staff_id, voice_idx};
        return key;
    }

    inline bool is_valid() const {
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

    inline bool is_global() const { return loia::holds_alternative<loia::Monostate>(scope); }

    inline loia::Optional<InstrumentTrackId> track_id() const {
        const Instrument *instrument = loia::get_if<Instrument>(&scope);
        return instrument ? loia::Optional(instrument->track_id) : loia::nullopt;
    }

    inline loia::Optional<muse::ID> staff_id() const {
        const StaffVoice *staff_voice = loia::get_if<StaffVoice>(&scope);
        return staff_voice ? loia::Optional(staff_voice->staff_id) : loia::nullopt;
    }

    inline loia::Optional<loia::usize> voice_idx() const {
        const StaffVoice *staff_voice = loia::get_if<StaffVoice>(&scope);
        return staff_voice ? staff_voice->voice_idx : loia::nullopt;
    }

    //! NOTE: same staff, but the shared (voice-independent) curve
    inline AutomationCurveKey without_voice() const {
        AutomationCurveKey copy = *this;
        if (StaffVoice *staff_voice = loia::get_if<StaffVoice>(&copy.scope)) {
            staff_voice->voice_idx = loia::nullopt;
        }
        return copy;
    }

    inline bool operator==(const AutomationCurveKey &k) const noexcept { return type == k.type && scope == k.scope; }

    inline bool operator<(const AutomationCurveKey &k) const noexcept {
        if (type != k.type) return type < k.type;
        return scope < k.scope;
    }
};

using AutomationCurveMap = loia::BTreeMap<AutomationCurveKey, AutomationCurve>;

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

using AutomationPointEdits = loia::Vec<AutomationPointEdit>;
} // namespace mu::engraving
