/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

#include <loia/algo.h>
#include <loia/btree.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/variant.h>

#include "containers.h"
#include "realfn.h"
#include "sortedrange.h"
#include "types/number.h"

namespace muse::mpe {
struct AutomationPoint {
    //! NOTE: eases the segment through point (t, value)
    struct Ease {
        real_t t = real_t::make(0.5);     // [0; 1]
        real_t value = real_t::make(0.5); // [0; 1]

        static constexpr Ease none() { return {}; }

        inline bool is_none() const { return *this == none(); }

        inline bool operator==(const Ease &e) const noexcept { return t == e.t && value == e.value; }
    };

    //! NOTE: arrival value equals whatever precedes this point in the curve
    struct ArrivalFromPrevious {
        inline bool operator==(const ArrivalFromPrevious &) const noexcept { return true; }
    };

    //! NOTE: arrival value is an explicit number
    struct ExplicitArrival {
        real_t value = 0.;
        Ease ease;

        inline bool operator==(const ExplicitArrival &o) const noexcept { return value == o.value && ease == o.ease; }
    };

    using InValue = loia::Variant<ArrivalFromPrevious, ExplicitArrival>;

    InValue in_value = ArrivalFromPrevious{};
    real_t out_value = 0.;

    inline bool operator==(const AutomationPoint &p) const noexcept { return in_value == p.in_value && out_value == p.out_value; }
};

template <typename KeyT>
using AutomationCurve = loia::BTreeMap<KeyT, AutomationPoint>;

//! NOTE: this point's ease, if it can have one; nullopt for ArrivalFromPrevious
inline loia::Optional<AutomationPoint::Ease> ease(const AutomationPoint &point) noexcept {
    return loia::visit(
        [](const auto &v) -> loia::Optional<AutomationPoint::Ease> {
            using T = loia::decay_t<decltype(v)>;
            if constexpr (loia::is_same_v<T, AutomationPoint::ArrivalFromPrevious>) {
                return loia::nullopt;
            } else {
                return v.ease;
            }
        },
        point.in_value);
}

//! NOTE: resolves what this point's arrival value actually is, given prevOutValue
//! (the outValue of whatever precedes it in its curve, if any)
inline real_t resolve_in_value(const AutomationPoint &point, loia::Optional<real_t> prev_out_value) noexcept {
    return loia::visit(
        [&](const auto &v) -> real_t {
            using T = loia::decay_t<decltype(v)>;
            if constexpr (loia::is_same_v<T, AutomationPoint::ArrivalFromPrevious>) {
                return prev_out_value ? *prev_out_value : real_t(0.0);
            } else {
                return v.value;
            }
        },
        point.in_value);
}

//! NOTE: value at normalized position t ([0, 1]) across the segment arriving at point
//! The segment is split into two quadratic Bezier arcs meeting at the bend point. The arcs
//! share a tangent there, producing a smooth bend whose position follows bend.t. When there's
//! no bend, this reduces to a straight line
inline real_t evaluate_at(const AutomationPoint &point, loia::Optional<real_t> prev_out_value, real_t t) noexcept {
    const real_t prev_out = prev_out_value ? *prev_out_value : real_t(0.0);
    const real_t this_in = resolve_in_value(point, prev_out_value);
    const real_t range = this_in - prev_out;
    const loia::Optional<AutomationPoint::Ease> point_ease = ease(point);

    if (!point_ease || point_ease->is_none() || point_ease->t <= 0.0 || point_ease->t >= 1.0) {
        return loia::clamp(prev_out + range * t, real_t(0.0), real_t(1.0));
    }

    auto quadratic_bezier = [](real_t s, real_t p0, real_t p1, real_t p2) {
        const real_t u = 1.0 - s;
        return loia::clamp(u * u * p0 + 2.0 * u * s * p1 + s * s * p2, real_t(0.0), real_t(1.0));
    };

    const real_t fraction = loia::clamp(point_ease->value, real_t(0.0), real_t(1.0));
    const real_t bend_value = prev_out + fraction * range;
    const real_t lo = loia::min(prev_out, this_in);
    const real_t hi = loia::max(prev_out, this_in);
    const real_t half_slope = 0.5 * range;
    const real_t remainder = 1.0 - point_ease->t;

    // Clamped control points (q1, q2) for each arc
    const real_t q1 = loia::clamp(bend_value - point_ease->t * half_slope, lo, hi);

    if (t <= point_ease->t) {
        return quadratic_bezier(t / point_ease->t, prev_out, q1, bend_value);
    }

    const real_t q2 = loia::clamp(bend_value + remainder * half_slope, lo, hi);
    return quadratic_bezier((t - point_ease->t) / remainder, bend_value, q2, this_in);
}

//! NOTE: Curve is any key-sorted range of (key, AutomationPoint) entries (see sortedrange.h)
template <typename Curve>
inline real_t evaluate_curve_at(const Curve &curve, const sorted_key_t<Curve> &pos) {
    if (curve.empty()) {
        return real_t{};
    }

    auto it = find_less_or_equal(curve, pos);
    if (it == curve.end()) {
        //! NOTE: hold the first point's value backwards in time, matching standard envelope semantics
        return entry_value(*curve.begin()).out_value;
    }

    real_t normalized = entry_value(*it).out_value;
    auto next = it;
    ++next;
    if (next != curve.end()) {
        const real_t t = static_cast<real_t>(pos - entry_key(*it)) / static_cast<real_t>(entry_key(*next) - entry_key(*it));
        normalized = evaluate_at(entry_value(*next), entry_value(*it).out_value, t);
    }

    return normalized;
}

//! NOTE: resamples a curve into discrete samples for consumers that can't evaluate on read.
//! If Callback returns bool, returning false stops resampling immediately.
template <typename Curve, typename Callback>
void resample_curve(const Curve &curve, sorted_key_t<Curve> step_interval, Callback &&on_sample) {
    using Key = sorted_key_t<Curve>;
    using Result = loia::invoke_result_t<Callback &, Key, real_t>;
    static_assert(loia::is_void_v<Result> || loia::is_same_v<Result, bool>);

    auto emit = [&](Key t, real_t normalized) -> bool {
        if constexpr (loia::is_same_v<Result, bool>) {
            return on_sample(t, normalized);
        } else {
            on_sample(t, normalized);
            return true;
        }
    };

    for (auto it = curve.begin(); it != curve.end(); ++it) {
        if (!emit(entry_key(*it), entry_value(*it).out_value)) {
            return;
        }

        auto next = it;
        ++next;
        if (next == curve.end()) {
            continue;
        }

        const real_t next_arrival = resolve_in_value(entry_value(*next), entry_value(*it).out_value);
        const loia::Optional<AutomationPoint::Ease> next_ease = ease(entry_value(*next));
        const bool is_flat = (!next_ease || next_ease->is_none()) && muse::real_is_equal(next_arrival, entry_value(*it).out_value);
        if (is_flat) {
            continue;
        }

        const Key interval_duration = entry_key(*next) - entry_key(*it);
        const loia::usize steps = loia::max(loia::usize((interval_duration + step_interval - 1) / step_interval), loia::usize(1));

        for (loia::usize j = 1; j < steps; ++j) {
            const Key t = entry_key(*it) + interval_duration * j / steps;
            const real_t normalized = evaluate_at(entry_value(*next), entry_value(*it).out_value, real_t(j) / real_t(steps));
            if (!emit(t, normalized)) {
                return;
            }
        }
    }
}
} // namespace muse::mpe
