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

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/array.h>
#include <loia/flat_set.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "sortedrange.h"
#include "soundid.h"
#include "types/enumset.h"
#include "types/number.h"

#ifdef C
#undef C
#endif

namespace muse::mpe {
// common
using usecs_t = loia::i64; // microseconds
using percentage_t = loia::i32;
inline constexpr percentage_t one_percent = 100;
inline constexpr percentage_t fifty_percent = ::muse::mpe::one_percent * 50;
inline constexpr percentage_t hundred_percent = ::muse::mpe::one_percent * 100;
inline constexpr percentage_t ten_percent = ::muse::mpe::one_percent * 10;

constexpr inline float percentage_to_factor(const percentage_t percents) {
    return static_cast<float>(percents) / static_cast<float>(::muse::mpe::hundred_percent);
}

constexpr inline percentage_t percentage_from_factor(const float factor) {
    return static_cast<percentage_t>(factor * ::muse::mpe::hundred_percent);
}

// Arrangement
using timestamp_t = usecs_t;
using duration_t = usecs_t;
using duration_percentage_t = percentage_t;
using voice_layer_idx_t = loia::u8;
using staff_layer_idx_t = loia::u32;
using layer_idx_t = loia::u32;

inline constexpr duration_t infinite_duration = loia::max_value<duration_t>();

struct TimestampAndDuration {
    timestamp_t timestamp = 0;
    duration_t duration = 0;
};

inline constexpr voice_layer_idx_t max_voices = 4;

constexpr inline layer_idx_t make_layer_idx(const staff_layer_idx_t staff_idx, const voice_layer_idx_t voice_idx) {
    return staff_idx * ::muse::mpe::max_voices + voice_idx;
}

constexpr inline duration_percentage_t occupied_percentage(const timestamp_t timestamp, const duration_t overall_duration) {
    return percentage_from_factor(static_cast<float>(timestamp) / static_cast<float>(overall_duration));
}

//! NOTE: Curve is any key-sorted range of (duration_percentage_t, value) entries (see sortedrange.h)
template <typename Curve>
loia::Pair<duration_percentage_t, sorted_value_t<Curve>> amplitude_value_point(const Curve &curve) {
    auto abs_magnitude = [](auto value) {
        using Value = decltype(value);
        if constexpr (loia::is_signed_v<Value> && loia::is_integral_v<Value>) {
            using Unsigned = loia::conditional_t<sizeof(Value) == 1, loia::u8,
                                                 loia::conditional_t<sizeof(Value) == 2, loia::u16,
                                                                     loia::conditional_t<sizeof(Value) == 4, loia::u32, loia::u64>>>;
            return value < 0 ? Unsigned(0) - static_cast<Unsigned>(value) : static_cast<Unsigned>(value);
        } else {
            return loia::abs(value);
        }
    };
    auto max_it = curve.begin();
    if (max_it == curve.end()) {
        static const loia::Pair<duration_percentage_t, sorted_value_t<Curve>> empty{0, {}};
        return empty;
    }
    auto max_mag = abs_magnitude(entry_value(*max_it));
    for (auto it = max_it; ++it != curve.end();) {
        const auto mag = abs_magnitude(entry_value(*it));
        if (max_mag < mag) {
            max_mag = mag;
            max_it = it;
        }
    }

    return {entry_key(*max_it), entry_value(*max_it)};
}

template <typename Curve>
sorted_value_t<Curve> max_amplitude_level(const Curve &curve) {
    return ::muse::mpe::amplitude_value_point(curve).second;
}

template <typename Curve>
float velocity_fraction(const Curve &curve) {
    auto amplitude_point = ::muse::mpe::amplitude_value_point(curve);
    duration_percentage_t duration = amplitude_point.first;

    if (duration == 0) {
        return 1.f;
    }

    float factor = loia::log10(amplitude_point.second / static_cast<float>(duration));
    return (factor + 1.f) / 2.f;
}

template <typename T>
struct ValuesCurve : public loia::FlatMap<duration_percentage_t, T> {
    loia::Pair<duration_percentage_t, T> amplitude_value_point() const { return ::muse::mpe::amplitude_value_point(*this); }

    T max_amplitude_level() const { return ::muse::mpe::max_amplitude_level(*this); }

    duration_percentage_t attack_phase_duration() const { return amplitude_value_point().first; }

    duration_percentage_t release_phase_duration() const { return this->empty() ? 0 : this->back().first - amplitude_value_point().first; }

    float velocity_fraction() const { return ::muse::mpe::velocity_fraction(*this); }
};

// Pitch
enum class PitchClass : signed char {
    UNDEFINED = -1,
    C = 0,
    C_SHARP = 1,
    D = 2,
    D_SHARP = 3,
    E = 4,
    F = 5,
    F_SHARP = 6,
    G = 7,
    G_SHARP = 8,
    A = 9,
    A_SHARP = 10,
    B = 11
};

inline constexpr int steps_per_octave = 12;

using octave_t = loia::i8;
using pitch_level_t = percentage_t;
using PitchCurve = ValuesCurve<pitch_level_t>;

inline constexpr pitch_level_t pitch_level_step = 50;
inline constexpr pitch_level_t max_pitch_level = ::muse::mpe::hundred_percent;

inline constexpr int zero_pitch_level_midi_equivalent = 12; // C0 in MIDI standard

constexpr inline pitch_level_t pitch_level(const PitchClass pitch_class, const octave_t octave) {
    return (::muse::mpe::pitch_level_step * ::muse::mpe::steps_per_octave * octave) +
           (::muse::mpe::pitch_level_step * static_cast<int>(pitch_class));
}

constexpr inline pitch_level_t pitch_level_diff(const PitchClass f_class, const octave_t f_octave, const PitchClass s_class,
                                                const octave_t s_octave) {
    return pitch_level(f_class, f_octave) - pitch_level(s_class, s_octave);
}

constexpr inline loia::usize pitch_steps_count(const pitch_level_t pitch_range) {
    loia::usize range = pitch_range > 0 ? pitch_range : -pitch_range;
    return range / ::muse::mpe::pitch_level_step;
}

// Expression
using ArticulationFamily = mpe::SoundCategory;

enum class ArticulationType : signed char {
    UNDEFINED = -1,

    // single note articulations
    STANDARD,
    STACCATO,
    STACCATISSIMO,
    TENUTO,
    MARCATO,
    ACCENT,
    SOFT_ACCENT,

    LAISSEZ_VIBRER,

    SUBITO,

    FADE_IN,
    FADE_OUT,

    HARMONIC,
    JAZZ_TONE,
    PALM_MUTE,
    MUTE,
    OPEN,
    PIZZICATO,
    SNAP_PIZZICATO,
    RANDOM_PIZZICATO,
    UP_BOW,
    DOWN_BOW,
    DETACHE,
    MARTELE,
    JETE,
    COL_LEGNO,
    SUL_PONT,
    SUL_TASTO,

    GHOST_NOTE,
    CROSS_NOTE,
    CROSS_LARGE_NOTE,
    CROSS_ORNATE_NOTE,
    CIRCLE_NOTE,
    CIRCLE_CROSS_NOTE,
    CIRCLE_DOT_NOTE,
    TRIANGLE_LEFT_NOTE,
    TRIANGLE_RIGHT_NOTE,
    TRIANGLE_UP_NOTE,
    TRIANGLE_DOWN_NOTE,
    TRIANGLE_ROUND_DOWN_NOTE,
    DIAMOND_NOTE,
    MOON_NOTE,
    PLUS_NOTE,
    SLASH_NOTE,
    SQUARE_NOTE,
    SLASHED_BACKWARDS_NOTE,
    SLASHED_FORWARDS_NOTE,

    FALL,
    QUICK_FALL,
    DOIT,
    PLOP,
    SCOOP,
    BRASS_BEND,
    SLIDE_OUT_DOWN,
    SLIDE_OUT_UP,
    SLIDE_IN_ABOVE,
    SLIDE_IN_BELOW,
    VOLUME_SWELL,

    VIBRATO,
    WIDE_VIBRATO,
    MOLTO_VIBRATO,
    SENZA_VIBRATO,

    TREMOLO8TH,
    TREMOLO16TH,
    TREMOLO32ND,
    TREMOLO64TH,
    TREMOLO_BUZZ,

    TRILL_BAROQUE,
    UPPER_MORDENT,
    LOWER_MORDENT,
    UPPER_MORDENT_BAROQUE,
    LOWER_MORDENT_BAROQUE,
    PRALL_MORDENT,
    MORDENT_WITH_UPPER_PREFIX,
    UP_MORDENT,
    DOWN_MORDENT,
    TREMBLEMENT,
    UP_PRALL,
    PRALL_UP,
    PRALL_DOWN,
    LINE_PRALL,
    SLIDE,
    TURN,
    INVERTED_TURN,

    PRE_APPOGGIATURA,
    POST_APPOGGIATURA,
    ACCIACCATURA,

    TREMOLO_BAR,
    DISTORTION,
    OVERDRIVE,
    SLAP,
    POP,

    LEFT_HAND_TAPPING,
    RIGHT_HAND_TAPPING,

    CONTINUOUS_GLISSANDO,

    BREATH,

    // Handbells
    MALLET_BELL_ON_TABLE,
    MALLET_BELL_SUSPENDED,
    MALLET_LIFT,
    PLUCK,
    PLUCK_LIFT,
    GYRO,
    MARTELLATO,
    MARTELLATO_LIFT,
    HAND_MARTELLATO,
    MUTED_MARTELLATO,
    THUMB_DAMP,
    BRUSH_DAMP,
    RING,
    RING_TOUCH,
    SINGING_BELL,
    SINGING_VIBRATE,
    SWING,
    ECHO,

    // multi-note articulations
    TRILL,
    CRESCENDO,
    DIMINUENDO,
    DISCRETE_GLISSANDO,
    LEGATO,
    PEDAL,
    MULTIBEND,
    ARPEGGIO,
    ARPEGGIO_UP,
    ARPEGGIO_DOWN,
    ARPEGGIO_STRAIGHT_UP,
    ARPEGGIO_STRAIGHT_DOWN,

    LAST
};

using ArticulationTypeSet = EnumSet<ArticulationType, static_cast<loia::usize>(ArticulationType::LAST) + 1>;

inline bool is_multi_note_articulation(const ArticulationType type) {
    static const ArticulationTypeSet multi_types{
        ArticulationType::TRILL,
        ArticulationType::CRESCENDO,
        ArticulationType::DIMINUENDO,
        ArticulationType::DISCRETE_GLISSANDO,
        ArticulationType::LEGATO,
        ArticulationType::PEDAL,
        ArticulationType::MULTIBEND,
        ArticulationType::ARPEGGIO,
        ArticulationType::ARPEGGIO_UP,
        ArticulationType::ARPEGGIO_DOWN,
        ArticulationType::ARPEGGIO_STRAIGHT_UP,
        ArticulationType::ARPEGGIO_STRAIGHT_DOWN,
    };

    return muse::contains(multi_types, type);
}

inline bool is_single_note_articulation(const ArticulationType type) { return !is_multi_note_articulation(type); }

inline bool is_ranged_articulation(const ArticulationType type) {
    if (is_single_note_articulation(type)) {
        return false;
    }

    return type == ArticulationType::LEGATO || type == ArticulationType::PEDAL || type == ArticulationType::MULTIBEND;
}

inline const loia::String ordinary_playing_technique_code("ordinary_technique");

using dynamic_level_t = percentage_t;
inline constexpr dynamic_level_t max_dynamic_level = ::muse::mpe::hundred_percent;
inline constexpr dynamic_level_t min_dynamic_level = 0;
inline constexpr dynamic_level_t dynamic_level_step = 5 * ::muse::mpe::one_percent;

inline dynamic_level_t dynamic_level_from_normalized(const real_t normalized) {
    return static_cast<dynamic_level_t>(loia::lround(normalized.raw() * ::muse::mpe::max_dynamic_level));
}

enum class DynamicType : percentage_t {
    UNDEFINED = -1,
    PPPPPPPPP = ::muse::mpe::min_dynamic_level,
    PPPPPPPP = static_cast<int>(7.5f * ::muse::mpe::one_percent),
    PPPPPPP = static_cast<int>(12.5f * ::muse::mpe::one_percent),
    PPPPPP = static_cast<int>(17.5f * ::muse::mpe::one_percent),
    PPPPP = static_cast<int>(22.5f * ::muse::mpe::one_percent),
    PPPP = static_cast<int>(27.5f * ::muse::mpe::one_percent),
    PPP = static_cast<int>(32.5f * ::muse::mpe::one_percent),
    PP = static_cast<int>(37.5f * ::muse::mpe::one_percent),
    P = static_cast<int>(42.5f * ::muse::mpe::one_percent),
    MP = static_cast<int>(47.5f * ::muse::mpe::one_percent),
    NATURAL = 50 * ::muse::mpe::one_percent,
    MF = static_cast<int>(52.5f * ::muse::mpe::one_percent),
    F = static_cast<int>(57.5f * ::muse::mpe::one_percent),
    FF = static_cast<int>(62.5f * ::muse::mpe::one_percent),
    FFF = static_cast<int>(67.5f * ::muse::mpe::one_percent),
    FFFF = static_cast<int>(72.5f * ::muse::mpe::one_percent),
    FFFFF = static_cast<int>(77.5f * ::muse::mpe::one_percent),
    FFFFFF = static_cast<int>(82.5f * ::muse::mpe::one_percent),
    FFFFFFF = static_cast<int>(87.5f * ::muse::mpe::one_percent),
    FFFFFFFF = static_cast<int>(92.5f * ::muse::mpe::one_percent),
    FFFFFFFFF = ::muse::mpe::max_dynamic_level,
    LAST
};

inline DynamicType approximate_dynamic_type(const dynamic_level_t dynamic_level) {
    if (dynamic_level < ::muse::mpe::min_dynamic_level) {
        return DynamicType::PPPPPPPPP;
    }

    if (dynamic_level > ::muse::mpe::max_dynamic_level) {
        return DynamicType::FFFFFFFFF;
    }

    return static_cast<DynamicType>(dynamic_level);
}

constexpr inline dynamic_level_t dynamic_level_from_type(const DynamicType type) {
    if (type == DynamicType::UNDEFINED) {
        return ::muse::mpe::min_dynamic_level;
    }

    return static_cast<dynamic_level_t>(type);
}

struct ArrangementPattern {
    duration_percentage_t duration_factor_value = 0;
    duration_percentage_t timestamp_offset_value = 0;

    ArrangementPattern() = default;

    inline ArrangementPattern(duration_percentage_t input_duration_factor, duration_percentage_t input_timestamp_offset)
        : duration_factor_value(input_duration_factor), timestamp_offset_value(input_timestamp_offset) {}

    inline bool operator==(const ArrangementPattern &other) const noexcept {
        return duration_factor_value == other.duration_factor_value && timestamp_offset_value == other.timestamp_offset_value;
    }
};

using ArrangementPatternList = loia::Vec<ArrangementPattern>;

struct PitchPattern {
    using PitchOffsetMap = PitchCurve;

    PitchOffsetMap pitch_offset_map;

    PitchPattern() = default;

    inline PitchPattern(loia::usize size, percentage_t step, pitch_level_t default_value) {
        for (loia::usize i = 0; i < size; ++i) {
            pitch_offset_map.emplace(step * static_cast<int>(i), default_value);
        }
    }

    inline pitch_level_t max_amplitude_level() const { return pitch_offset_map.max_amplitude_level(); }

    inline bool operator==(const PitchPattern &other) const noexcept { return pitch_offset_map == other.pitch_offset_map; }
};

using PitchPatternList = loia::Vec<PitchPattern>;

using ExpressionCurve = ValuesCurve<dynamic_level_t>;

struct ExpressionPattern {
    using DynamicOffsetMap = ExpressionCurve;

    ExpressionCurve dynamic_offset_map;

    ExpressionPattern() = default;

    inline ExpressionPattern(loia::usize size, percentage_t step, dynamic_level_t default_value) {
        for (loia::usize i = 0; i < size; ++i) {
            dynamic_offset_map.emplace(step * static_cast<int>(i), default_value);
        }
    }

    inline dynamic_level_t max_amplitude_level() const { return dynamic_offset_map.max_amplitude_level(); }

    inline bool operator==(const ExpressionPattern &other) const noexcept { return dynamic_offset_map == other.dynamic_offset_map; }
};

using ExpressionPatternList = loia::Vec<ExpressionPattern>;

struct ArticulationPatternSegment {
    ArrangementPattern arrangement_pattern;
    PitchPattern pitch_pattern;
    ExpressionPattern expression_pattern;

    ArticulationPatternSegment() = default;

    inline ArticulationPatternSegment(ArrangementPattern &&arrangement, PitchPattern &&pitch, ExpressionPattern &&expression)
        : arrangement_pattern(arrangement), pitch_pattern(loia::move(pitch)), expression_pattern(loia::move(expression)) {}

    inline bool operator==(const ArticulationPatternSegment &other) const noexcept {
        return arrangement_pattern == other.arrangement_pattern && pitch_pattern == other.pitch_pattern &&
               expression_pattern == other.expression_pattern;
    }
};

using ArticulationPattern = loia::FlatMap<duration_percentage_t, ArticulationPatternSegment>;
using ArticulationPatternPtr = loia::Optional<loia::Arc<const ArticulationPattern>>;

inline const ArticulationPattern &pattern_or_empty(const ArticulationPatternPtr &pattern) noexcept {
    static const ArticulationPattern empty_pattern;
    return pattern ? **pattern : empty_pattern;
}

struct ArticulationsProfile {
    loia::Vec<ArticulationFamily> supported_families;

    inline const ArticulationPatternPtr &pattern_ptr(const ArticulationType type,
                                                     const ArticulationType fallback = ArticulationType::UNDEFINED) const {
        auto search = patterns_.find(type);
        if (search == patterns_.end() && fallback != ArticulationType::UNDEFINED) {
            search = patterns_.find(fallback);
        }

        static const ArticulationPatternPtr missing;
        return search == patterns_.end() ? missing : search->second;
    }

    inline const ArticulationPattern &pattern(const ArticulationType type,
                                              const ArticulationType fallback = ArticulationType::UNDEFINED) const {
        return pattern_or_empty(pattern_ptr(type, fallback));
    }

    inline void set_pattern(const ArticulationType type, ArticulationPattern pattern) {
        patterns_.insert_or_assign(type, loia::make_arc<const ArticulationPattern>(loia::move(pattern)));
    }

    inline void remove_pattern(const ArticulationType type) { patterns_.erase(type); }

    inline const loia::FlatMap<ArticulationType, ArticulationPatternPtr> &data() const { return patterns_; }

    inline bool contains(const ArticulationType type) const { return patterns_.find(type) != patterns_.cend(); }

    inline bool is_valid() const { return !patterns_.empty(); }

    inline bool operator==(const ArticulationsProfile &other) const noexcept {
        return loia::equal(patterns_.begin(), patterns_.end(), other.patterns_.begin(), other.patterns_.end(),
                           [](const auto &a, const auto &b) noexcept {
                               return a.first == b.first && (a.second == b.second || (a.second && b.second && **a.second == **b.second));
                           });
    }

private:
    loia::FlatMap<ArticulationType, ArticulationPatternPtr> patterns_;
};

using ArticulationsProfilePtr = loia::Optional<loia::Arc<ArticulationsProfile>>;

struct ArticulationMeta {
    ArticulationType type = ArticulationType::UNDEFINED;
    ArticulationPatternPtr pattern;

    timestamp_t timestamp = 0;
    duration_t overall_duration = 0;
    pitch_level_t overall_pitch_changes_range = 0;
    dynamic_level_t overall_dynamic_changes_range = 0;

    ArticulationMeta() = default;

    inline ArticulationMeta(const ArticulationType input_type) : type(input_type) {}

    inline ArticulationMeta(const ArticulationType input_type, ArticulationPatternPtr input_pattern, const timestamp_t input_timestamp,
                            const duration_t input_duration, const pitch_level_t overall_pitch_range = 0,
                            const dynamic_level_t overall_dynamic_range = 0)
        : type(input_type), pattern(loia::move(input_pattern)), timestamp(input_timestamp), overall_duration(input_duration),
          overall_pitch_changes_range(overall_pitch_range), overall_dynamic_changes_range(overall_dynamic_range) {}

    inline bool operator==(const ArticulationMeta &other) const noexcept {
        return type == other.type && (pattern == other.pattern || pattern_or_empty(pattern) == pattern_or_empty(other.pattern)) &&
               timestamp == other.timestamp && overall_duration == other.overall_duration &&
               overall_pitch_changes_range == other.overall_pitch_changes_range &&
               overall_dynamic_changes_range == other.overall_dynamic_changes_range;
    }

    inline bool has_start() const { return overall_duration > 0; }

    inline bool has_end() const { return overall_duration != mpe::infinite_duration; }
};

struct ArticulationAppliedData {
    ArticulationMeta meta;

    duration_percentage_t occupied_from_value = 0;
    duration_percentage_t occupied_to_value = ::muse::mpe::hundred_percent;

    pitch_level_t occupied_pitch_changes_range = 0;
    dynamic_level_t occupied_dynamic_changes_range = 0;

    ArticulationAppliedData() = default;

    inline explicit ArticulationAppliedData(ArticulationMeta &&input_meta, const duration_percentage_t input_occupied_from,
                                            const duration_percentage_t input_occupied_to)
        : meta(loia::move(input_meta)) {
        update_occupied_range(input_occupied_from, input_occupied_to);
    }

    inline explicit ArticulationAppliedData(const ArticulationMeta &input_meta, const duration_percentage_t input_occupied_from,
                                            const duration_percentage_t input_occupied_to)
        : meta(input_meta) {
        update_occupied_range(input_occupied_from, input_occupied_to);
    }

    inline bool operator==(const ArticulationAppliedData &other) const noexcept {
        return meta == other.meta && applied_pattern_segment() == other.applied_pattern_segment() &&
               occupied_from_value == other.occupied_from_value && occupied_to_value == other.occupied_to_value &&
               occupied_pitch_changes_range == other.occupied_pitch_changes_range &&
               occupied_dynamic_changes_range == other.occupied_dynamic_changes_range;
    }

    inline void update_occupied_range(const duration_percentage_t from, const duration_percentage_t to) {
        occupied_from_value = from;
        occupied_to_value = to;

        const auto &pattern = pattern_or_empty(meta.pattern);
        if (pattern.empty()) {
            return;
        }

        if (occupied_from_value == 0 && occupied_to_value == ::muse::mpe::hundred_percent) {
            segment_index_ = 0;
            occupied_pitch_changes_range = meta.overall_pitch_changes_range;
            occupied_dynamic_changes_range = meta.overall_dynamic_changes_range;
            return;
        }

        float occupied_factor = percentage_to_factor(occupied_to_value);
        occupied_pitch_changes_range = static_cast<pitch_level_t>(static_cast<float>(meta.overall_pitch_changes_range) * occupied_factor);
        occupied_dynamic_changes_range =
            static_cast<pitch_level_t>(static_cast<float>(meta.overall_dynamic_changes_range) * occupied_factor);

        const auto lower = pattern.lower_bound(occupied_from_value);
        segment_index_ = lower == pattern.end() ? 0 : lower - pattern.begin();
    }

    inline const ArticulationPatternSegment &applied_pattern_segment() const noexcept {
        static const ArticulationPatternSegment empty_segment;
        const auto &pattern = pattern_or_empty(meta.pattern);
        return pattern.empty() ? empty_segment : (pattern.begin() + segment_index_)->second;
    }

private:
    // The selected segment lives in the immutable pattern owned by meta.
    ArticulationPattern::difference_type segment_index_ = 0;
};

//! Ascending ArticulationType determines precedence for averaging fallbacks, per-note emission, and articulation selection.
struct ArticulationMap : public loia::FlatMap<ArticulationType, ArticulationAppliedData> {
    static constexpr loia::usize expected_size = (::muse::mpe::hundred_percent / ::muse::mpe::ten_percent) + 1;

    inline void update_occupied_range(const ArticulationType type, const duration_percentage_t input_occupied_from,
                                      const duration_percentage_t input_occupied_to) {
        if (!contains(type)) {
            return;
        }

        ArticulationAppliedData &data = at(type);
        data.update_occupied_range(input_occupied_from, input_occupied_to);

        if (input_occupied_from == 0 && input_occupied_to == ::muse::mpe::hundred_percent) {
            return;
        }

        pre_calculate_average_data();
    }

    inline duration_percentage_t average_duration_factor() const { return average_duration_factor_; }

    inline duration_percentage_t average_timestamp_offset() const { return average_timestamp_offset_; }

    inline const PitchPattern::PitchOffsetMap &average_pitch_offset_map() const { return average_pitch_offset_map_; }

    inline pitch_level_t average_pitch_range() const { return average_pitch_range_; }

    inline dynamic_level_t average_max_amplitude_level() const { return average_max_amplitude_level_; }

    inline dynamic_level_t average_dynamic_range() const { return average_dynamic_range_; }

    inline const ExpressionPattern::DynamicOffsetMap &average_dynamic_offset_map() const { return average_dynamic_offset_map_; }

    inline void pre_calculate_average_data() {
        if (empty()) {
            return;
        }

        if (size() == 1) {
            const ArticulationAppliedData &art_data = cbegin()->second;
            const ArticulationPatternSegment &segment = art_data.applied_pattern_segment();
            average_duration_factor_ = segment.arrangement_pattern.duration_factor_value;
            average_timestamp_offset_ = segment.arrangement_pattern.timestamp_offset_value;
            average_max_amplitude_level_ = segment.expression_pattern.max_amplitude_level();
            average_pitch_range_ = art_data.occupied_pitch_changes_range;
            average_dynamic_range_ = art_data.occupied_dynamic_changes_range;
            average_dynamic_offset_map_ = segment.expression_pattern.dynamic_offset_map;
            average_pitch_offset_map_ = segment.pitch_pattern.pitch_offset_map;
            return;
        }

        reset_data();

        ParamsSum params_sum;

        for (auto it = cbegin(); it != cend(); ++it) {
            const ArticulationAppliedData &applied_articulation = it->second;
            sum_up_data(applied_articulation, params_sum);
        }

        calculate_average(params_sum);
    }

private:
    inline void reset_data() {
        average_duration_factor_ = 0;
        average_timestamp_offset_ = 0;
        average_max_amplitude_level_ = 0;
        average_dynamic_range_ = 0;
        average_pitch_range_ = 0;
        average_pitch_offset_map_.clear();
        average_dynamic_offset_map_.clear();
    }

    struct ParamsSum {
        loia::i64 duration_factor_value = 0;
        loia::i64 timestamp_offset_value = 0;
        loia::i64 max_amplitude_level = 0;
        loia::i64 pitch_range = 0;
        loia::i64 dynamic_range = 0;
        loia::Array<loia::i64, expected_size> pitch_offset_map{};
        loia::Array<loia::i64, expected_size> dynamic_offset_map{};
    };

    template <typename T>
    static T clamped_average(loia::i64 sum, int count) {
        return static_cast<T>(loia::clamp<loia::i64>(sum / count, loia::min_value<T>(), loia::max_value<T>()));
    }

    inline void sum_up_data(const ArticulationAppliedData &applied_articulation, ParamsSum &out) {
        const ArticulationPatternSegment &segment = applied_articulation.applied_pattern_segment();

        out.duration_factor_value += segment.arrangement_pattern.duration_factor_value;
        out.timestamp_offset_value += segment.arrangement_pattern.timestamp_offset_value;
        out.max_amplitude_level += segment.expression_pattern.max_amplitude_level();
        out.pitch_range += applied_articulation.occupied_pitch_changes_range;
        out.dynamic_range += applied_articulation.occupied_dynamic_changes_range;

        sum_up_offsets(segment, out);
    }

    inline void sum_up_offsets(const ArticulationPatternSegment &segment, ParamsSum &out) {
        // Dynamic offsets
        const ExpressionPattern &exp_pattern = segment.expression_pattern;
        const bool has_meaningful_dynamic_offset =
            !exp_pattern.dynamic_offset_map.empty() && exp_pattern.max_amplitude_level() != dynamic_level_from_type(DynamicType::NATURAL);

        if (has_meaningful_dynamic_offset) {
            loia::usize idx = 0;
            for (auto seg_it = exp_pattern.dynamic_offset_map.cbegin();
                 idx < out.dynamic_offset_map.size() && seg_it != exp_pattern.dynamic_offset_map.cend(); ++idx, ++seg_it) {
                out.dynamic_offset_map[idx] += seg_it->second;
            }
        }

        // Pitch offsets
        const PitchPattern &pitch_pattern = segment.pitch_pattern;
        const bool has_meaningful_pitch_offset = !pitch_pattern.pitch_offset_map.empty() && pitch_pattern.max_amplitude_level() != 0;

        if (has_meaningful_pitch_offset) {
            loia::usize idx = 0;
            for (auto seg_it = pitch_pattern.pitch_offset_map.cbegin();
                 idx < out.pitch_offset_map.size() && seg_it != pitch_pattern.pitch_offset_map.cend(); ++idx, ++seg_it) {
                out.pitch_offset_map[idx] += seg_it->second;
            }
        }
    }

    inline void calculate_average(const ParamsSum &params_sum) {
        int count = static_cast<int>(size());

        if (count == 1) {
            return;
        }

        int dynamic_changes_count = 0;
        int pitch_changes_count = 0;
        int timestamp_changes_count = 0;

        for (auto it = cbegin(); it != cend(); ++it) {
            // Only articulations with a meaningful dynamic offset participate in the average: an empty
            // dynamicOffsetMap means "use the nominal dynamic" (see sumUpOffsets), so it must not count as a
            // dynamic change. Otherwise two articulations without an expression pattern (the default in the
            // 5.0 profiles) produce a non-empty all-zero average map, and noteVelocity() then reads a maximum
            // amplitude level of 0 instead of falling back to the nominal dynamic level.
            const ExpressionPattern &exp_pattern = it->second.applied_pattern_segment().expression_pattern;
            const bool has_meaningful_dynamic_offset = !exp_pattern.dynamic_offset_map.empty() &&
                                                       exp_pattern.max_amplitude_level() != dynamic_level_from_type(DynamicType::NATURAL);

            if (has_meaningful_dynamic_offset) {
                dynamic_changes_count++;
            }

            if (it->second.applied_pattern_segment().pitch_pattern.max_amplitude_level() != 0) {
                pitch_changes_count++;
            }

            if (it->second.applied_pattern_segment().arrangement_pattern.timestamp_offset_value != 0) {
                timestamp_changes_count++;
            }
        }

        average_duration_factor_ = clamped_average<duration_percentage_t>(params_sum.duration_factor_value, count);

        if (timestamp_changes_count > 0) {
            average_timestamp_offset_ = clamped_average<duration_percentage_t>(params_sum.timestamp_offset_value, timestamp_changes_count);
        }

        if (dynamic_changes_count > 0) {
            average_max_amplitude_level_ = clamped_average<dynamic_level_t>(params_sum.max_amplitude_level, dynamic_changes_count);
            average_dynamic_range_ = clamped_average<dynamic_level_t>(params_sum.dynamic_range, dynamic_changes_count);
            average_dynamic_offset_map_.reserve(expected_size);

            for (loia::usize i = 0; i < expected_size; ++i) {
                average_dynamic_offset_map_.insert_or_assign(
                    static_cast<int>(i) * ::muse::mpe::ten_percent,
                    clamped_average<dynamic_level_t>(params_sum.dynamic_offset_map[i], dynamic_changes_count));
            }
        } else if (dynamic_changes_count == 0) {
            average_max_amplitude_level_ = cbegin()->second.applied_pattern_segment().expression_pattern.max_amplitude_level();
            average_dynamic_range_ = cbegin()->second.meta.overall_dynamic_changes_range;
            average_dynamic_offset_map_ = cbegin()->second.applied_pattern_segment().expression_pattern.dynamic_offset_map;
        }

        if (pitch_changes_count > 0) {
            average_pitch_range_ = clamped_average<pitch_level_t>(params_sum.pitch_range, pitch_changes_count);
            average_pitch_offset_map_.reserve(expected_size);

            for (loia::usize i = 0; i < expected_size; ++i) {
                average_pitch_offset_map_.insert_or_assign(
                    static_cast<int>(i) * ::muse::mpe::ten_percent,
                    clamped_average<pitch_level_t>(params_sum.pitch_offset_map[i], pitch_changes_count));
            }
        } else if (pitch_changes_count == 0) {
            average_pitch_range_ = cbegin()->second.meta.overall_pitch_changes_range;
            average_pitch_offset_map_ = cbegin()->second.applied_pattern_segment().pitch_pattern.pitch_offset_map;
        }
    }

    duration_percentage_t average_duration_factor_ = ::muse::mpe::hundred_percent;
    duration_percentage_t average_timestamp_offset_ = 0;
    pitch_level_t average_pitch_range_ = 0;
    dynamic_level_t average_max_amplitude_level_ = 0;
    dynamic_level_t average_dynamic_range_ = 0;
    PitchPattern::PitchOffsetMap average_pitch_offset_map_;
    ExpressionPattern::DynamicOffsetMap average_dynamic_offset_map_;
};

//! Picks the accepted articulation with the lowest (rank, ArticulationType). A type's rank is its index in
//! `precedence`; unlisted types rank after every listed one, so the order is total. Returns UNDEFINED when
//! no articulation is accepted.
//! `articulations` is an ArticulationMap or any range in ascending ArticulationType whose entries
//! articulation_type() reads (the flat ArticulationRecord, flatevents.h).
inline ArticulationType articulation_type(const ArticulationMap::value_type &entry) { return entry.first; }

template <typename Articulations, typename Accept>
ArticulationType select_articulation(const Articulations &articulations, loia::Span<const ArticulationType> precedence, Accept &&accept) {
    ArticulationType best = ArticulationType::UNDEFINED;
    loia::usize best_rank = precedence.size() + 1;

    // ascending ArticulationType, so the first type of a rank wins
    for (const auto &entry : articulations) {
        const ArticulationType type = articulation_type(entry);
        if (!accept(type)) {
            continue;
        }

        const loia::usize rank = static_cast<loia::usize>(loia::find(precedence.begin(), precedence.end(), type) - precedence.begin());
        if (rank < best_rank) {
            best = type;
            best_rank = rank;
        }
    }

    return best;
}
} // namespace muse::mpe
