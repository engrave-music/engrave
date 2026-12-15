// SPDX-License-Identifier: GPL-3.0-only
export module engrave.mpe;

import loia;
import engrave.base;

// === flatmap ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::mpe {
using engrave::base::Buf;
using engrave::base::StoreLimit;
using engrave::base::try_checked_grow;
using engrave::base::try_emplace_checked;
using engrave::base::try_reserve_checked;
} // namespace engrave::base::mpe

// === soundid ===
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

export namespace engrave::base::mpe {
enum class SoundId {
    UNDEFINED = -1,
    UNKNOWN,

    ACCORDION,
    BANDONEON,
    CONCERTINA,
    HARMONICA,
    MELODICA,
    SHENG,
    CELESTA,
    CLAVICHORD,
    HARPSICHORD,
    VIRGINAL,
    PIANO,
    ORGAN,
    HARMONIUM,
    SYNTHESIZER,
    THEREMIN,
    ONDES_MARTENOT,

    HARP,
    CAVAQUINHO,
    GUITAR,
    BASS_GUITAR,
    BANJO,
    UKULELE,
    MANDOLIN,
    MTN_DULCIMER,
    LUTE,
    THEORBO,
    ARCHLUTE,
    BALALAIKA,
    GUZHENG,
    GUQIN,
    PIPA,
    YANGQIN,
    KOTO,
    OUD,
    SHAMISEN,
    SITAR,
    PRIM,
    BRAC,
    BUGARIJA,
    BERDA,
    CELO,
    BANDURRIA,
    LAUD,
    STRINGS_GROUP,
    VIOLIN,
    VIOLA,
    VIOLA_DA_GAMBA,
    VIOLONCELLO,
    VIOL,
    PARDESSUS_VIOL,
    BARYTON,
    VIOLONE,
    NYCKELHARPA,
    ERHU,
    AJAENG,
    GAYAGEUM,
    CONTRABASS,
    OCTOBASS,
    TIMPLE_CANARIO,

    WINDS_GROUP,
    PICCOLO,
    DULZAINA,
    HECKELPHONE,
    HECKELPHONE_CLARINET,
    OBOE,
    LUPOPHONE,
    FLUTE,
    PAN_FLUTE,
    DANSO,
    DAEGEUM,
    TRAVERSO,
    DIZI,
    SHAKUHACHI,
    HICHIRIKI,
    SHO,
    FIFE,
    WHISTLE,
    FLAGEOLET,
    RECORDER,
    OCARINA,
    GEMSHORN,
    QUENA,
    HORN,
    BASSETHORN,
    SHAWM,
    CROMORNE,
    CRUMHORN,
    CORNAMUSE,
    KELHORN,
    RAUSCHPFEIFE,
    DUDUK,
    SHENAI,
    CLARINET,
    CHALUMEAU,
    XAPHOON,
    TAROGATO,
    OCTAVIN,
    SAXOPHONE,
    AULOCHROME,
    BASSOON,
    CONTRABASSOON,
    DULCIAN,
    RACKETT,
    SARRUSOPHONE,
    BAGPIPE,
    TUBA,
    CORNET,
    POSTHORN,
    BRASS_GROUP,
    TRUMPET,
    BUGLE,
    MELLOPHONE_BUGLE,
    EUPHONIUM_BUGLE,
    EUPHONIUM,
    FISCORN,
    FLUGELHORN,
    KUHLOHORN,
    OPHICLEIDE,
    CORNETTINO,
    CORNETT,
    SERPENT,
    TROMBONE,
    CIMBASSO,
    SACKBUT,
    SOUSAPHONE,
    HELICON,
    CONCH,
    SAXHORN,
    HORAGAI,
    ALPHORN,
    RAG_DUNG,
    DIDGERIDOO,
    SHOFAR,
    VUVUZELA,

    TIMPANI,
    ROTO_TOMS,
    TUBAPHONE,
    STEEL_DRUMS,
    GLOCKENSPIEL,
    XYLOPHONE,
    XYLOMARIMBA,
    VIBRAPHONE,
    DULCIMER,
    CIMBALOM,
    MARIMBA,
    CROTALES,
    CHIMES,
    CARILLON,
    GONG,
    METALLOPHONE,
    FLEXATONE,
    MUSICAL_SAW,
    MUSICAL_GLASSES,
    KLAXON_HORNS,
    KALIMBA,
    BONGOS,
    XIAOGU,
    BANGU,
    DAGU,
    DALUO,
    XIAOLUO,
    BAN,
    DABO,
    NAOBO,
    BANGZI,
    JANGGU,
    BUK,
    SAMUL_BUK,
    SAMUL_JANGGU,
    SANJO_JANGGU,
    SORI_BUK,
    SOGO,
    KKWAENGGWARI,
    JING,
    TOM_TOMS,
    KO_TSUZUMI,
    O_TSUZUMI,
    KAKKO,
    SHIME_DAIKO,
    MIYA_DAIKO,
    TSURI_DAIKO,
    OKEDO_DAIKO,
    KANE,
    SHOKO,
    CONGA,
    DJEMBE,
    DOUMBEK,
    CAJON,
    CUICA,
    DRUMSET,
    DRUM,
    TABLAS,
    TIMBALES,
    ANVIL,
    BELL_TREE,
    BELL,
    CHAIN,
    CYMBAL,
    HI_HAT,
    PIPE,
    MARK_TREE,
    CASTANET,
    TAM_TAM,
    THUNDERSHEET,
    TRIANGLE,
    CLAVES,
    GUIRO,
    BLOCK,
    CABASA,
    MARACA,
    QUIJADA,
    RATCHET,
    SHAKER,
    SHEKERE,
    STONES,
    TAMBOURINE,
    TUBO,
    VIBRASLAP,
    WHIP,
    CANNON,
    BIRD_CALL,
    SNAP,
    CLAP,
    SLAP,
    STAMP,
    CHOIR,
    KAZOO,
    TAIKO,
    METRONOME,

    LAST
};

enum class SoundCategory {
    UNDEFINED = -1,
    KEYBOARDS,
    STRINGS,
    WINDS,
    PERCUSSIONS,
    VOICES,

    LAST
};

enum class SoundSubCategory {
    UNDEFINED = -1,
    UNKNOWN,

    ENGLISH,
    ARMENIAN,
    ALPINE,
    AUSTRALIAN,
    IRISH,
    FRENCH,
    CHINESE,
    VIENNA,
    GREEK,
    JAPANESE,
    KOREAN,
    TIBETAN,
    AFRICAN,
    INDIAN,
    SPANISH,
    CASTILIAN,
    SWEDISH,
    HUNGARIAN,
    ROMANIAN,
    CENTRAL_EUROPEAN,

    BAROQUE,
    CLASSICAL,
    MODERN,
    ORCHESTRAL,

    HAMMOND,
    WAGNER,
    ORFF,
    HUANG,
    HOHNER,

    PERCUSSIVE,
    PIPED,
    ROTARY,
    REED,
    FOOT,
    HAND,
    FINGER,
    BOY,
    GIRL,
    MALE,
    FEMALE,
    PAD,
    PLUCKED,

    FOUR_PIECE,
    FIVE_PIECE,

    TEMPLE,
    MILITARY,
    RIDE,
    SLEIGH,
    COW,
    AGOGO,
    MARCHING,
    SHOW_STYLE,
    OPERA,
    CHINA,

    SPLASH,
    CRASH,
    PLATE,
    BOWL,
    FRAME,
    SLIT,
    LOG,
    OCEAN,
    FIELD,
    SNARE,
    BRAKE,
    SLIDE,
    POCKET,
    GARKLEIN,
    TOY,
    STRING,
    TWELVE_STRING,

    GRAND,
    HONKY_TONK,
    UPRIGHT,
    PRIMA,
    SECUNDA,

    ELECTRIC,
    ELECTRONIC,
    ACOUSTIC,
    FRETLESS,
    PEDAL,
    STEEL,
    METAL,
    IRON,
    BRASS,
    TIN,
    NYLON,
    WOODEN,
    SANDPAPER,
    GLASS,
    SHELL,
    WIND,
    SOFT,

    TREBLE,
    DIATONIC,
    CHROMATIC,
    OCTAVE,

    PICCOLO,
    ALTO,
    TENOR,
    BARITONE,
    SOPRANO,
    MEZZO_SOPRANO,
    SOPRANINO,
    SOPRANISSIMO,
    COUNTER_TENOR,
    CONTRA,
    CONTRA_ALTO,
    SUB_CONTRA_ALTO,
    CONTRA_BASS,
    SUB_CONTRA_BASS,
    DOUBLE_CONTRA_BASS,
    BASS,
    BOWED,
    GREAT_BASS,
    HYPER_BASS,
    MELODY,

    FX_GOBLINS,
    FX_ATMOSPHERE,
    FX_BRIGHTNESS,
    FX_CRYSTAL,
    FX_ECHOES,
    FX_RAIN,
    FX_SCI_FI,
    FX_SOUND_TRACK,

    SWEEP,
    WARM,
    NEW_AGE,
    POLYSYNTH,
    HALO,
    METALLIC,
    CHOIR,

    SINE_WAVE,
    SQUARE_WAVE,
    SAWTOOTH_WAVE,

    PRIMARY,
    SECONDARY,
    SECTION,

    IN_C,
    IN_D,
    IN_D_FLAT,
    IN_E,
    IN_E_FLAT,
    IN_F,
    IN_G,
    IN_G_FLAT,
    IN_A,
    IN_A_FLAT,
    IN_B,
    IN_B_FLAT,

    LAST
};

using SoundSubCategories = loia::FlatSet<SoundSubCategory>;

const loia::String &sound_id_to_string(SoundId id);
SoundId sound_id_from_string(loia::StrView str);

const loia::String &sound_category_to_string(SoundCategory category);
SoundCategory sound_category_from_string(loia::StrView str);

const loia::String &sound_sub_category_to_string(const SoundSubCategory &sub_category);
SoundSubCategory sound_sub_category_from_string(loia::StrView str);
} // namespace engrave::base::mpe

// === mpetypes ===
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

#ifdef C
#undef C
#endif

export namespace engrave::base::mpe {
// common
using usecs_t = loia::i64; // microseconds
using percentage_t = loia::i32;
inline constexpr percentage_t one_percent = 100;
inline constexpr percentage_t fifty_percent = ::engrave::base::mpe::one_percent * 50;
inline constexpr percentage_t hundred_percent = ::engrave::base::mpe::one_percent * 100;
inline constexpr percentage_t ten_percent = ::engrave::base::mpe::one_percent * 10;

constexpr inline float percentage_to_factor(const percentage_t percents) {
    return static_cast<float>(percents) / static_cast<float>(::engrave::base::mpe::hundred_percent);
}

constexpr inline percentage_t percentage_from_factor(const float factor) {
    return static_cast<percentage_t>(factor * ::engrave::base::mpe::hundred_percent);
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
    return staff_idx * ::engrave::base::mpe::max_voices + voice_idx;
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
    return ::engrave::base::mpe::amplitude_value_point(curve).second;
}

template <typename Curve>
float velocity_fraction(const Curve &curve) {
    auto amplitude_point = ::engrave::base::mpe::amplitude_value_point(curve);
    duration_percentage_t duration = amplitude_point.first;

    if (duration == 0) {
        return 1.f;
    }

    float factor = loia::log10(amplitude_point.second / static_cast<float>(duration));
    return (factor + 1.f) / 2.f;
}

template <typename T>
struct ValuesCurve : public loia::FlatMap<duration_percentage_t, T> {
    loia::Pair<duration_percentage_t, T> amplitude_value_point() const { return ::engrave::base::mpe::amplitude_value_point(*this); }

    T max_amplitude_level() const { return ::engrave::base::mpe::max_amplitude_level(*this); }

    duration_percentage_t attack_phase_duration() const { return amplitude_value_point().first; }

    duration_percentage_t release_phase_duration() const { return this->empty() ? 0 : this->back().first - amplitude_value_point().first; }

    float velocity_fraction() const { return ::engrave::base::mpe::velocity_fraction(*this); }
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
inline constexpr pitch_level_t max_pitch_level = ::engrave::base::mpe::hundred_percent;

inline constexpr int zero_pitch_level_midi_equivalent = 12; // C0 in MIDI standard

constexpr inline pitch_level_t pitch_level(const PitchClass pitch_class, const octave_t octave) {
    return (::engrave::base::mpe::pitch_level_step * ::engrave::base::mpe::steps_per_octave * octave) +
           (::engrave::base::mpe::pitch_level_step * static_cast<int>(pitch_class));
}

constexpr inline pitch_level_t pitch_level_diff(const PitchClass f_class, const octave_t f_octave, const PitchClass s_class,
                                                const octave_t s_octave) {
    return pitch_level(f_class, f_octave) - pitch_level(s_class, s_octave);
}

constexpr inline loia::usize pitch_steps_count(const pitch_level_t pitch_range) {
    loia::usize range = pitch_range > 0 ? pitch_range : -pitch_range;
    return range / ::engrave::base::mpe::pitch_level_step;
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

    return engrave::base::contains(multi_types, type);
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
inline constexpr dynamic_level_t max_dynamic_level = ::engrave::base::mpe::hundred_percent;
inline constexpr dynamic_level_t min_dynamic_level = 0;
inline constexpr dynamic_level_t dynamic_level_step = 5 * ::engrave::base::mpe::one_percent;

inline dynamic_level_t dynamic_level_from_normalized(const real_t normalized) {
    return static_cast<dynamic_level_t>(loia::lround(normalized.raw() * ::engrave::base::mpe::max_dynamic_level));
}

enum class DynamicType : percentage_t {
    UNDEFINED = -1,
    PPPPPPPPP = ::engrave::base::mpe::min_dynamic_level,
    PPPPPPPP = static_cast<int>(7.5f * ::engrave::base::mpe::one_percent),
    PPPPPPP = static_cast<int>(12.5f * ::engrave::base::mpe::one_percent),
    PPPPPP = static_cast<int>(17.5f * ::engrave::base::mpe::one_percent),
    PPPPP = static_cast<int>(22.5f * ::engrave::base::mpe::one_percent),
    PPPP = static_cast<int>(27.5f * ::engrave::base::mpe::one_percent),
    PPP = static_cast<int>(32.5f * ::engrave::base::mpe::one_percent),
    PP = static_cast<int>(37.5f * ::engrave::base::mpe::one_percent),
    P = static_cast<int>(42.5f * ::engrave::base::mpe::one_percent),
    MP = static_cast<int>(47.5f * ::engrave::base::mpe::one_percent),
    NATURAL = 50 * ::engrave::base::mpe::one_percent,
    MF = static_cast<int>(52.5f * ::engrave::base::mpe::one_percent),
    F = static_cast<int>(57.5f * ::engrave::base::mpe::one_percent),
    FF = static_cast<int>(62.5f * ::engrave::base::mpe::one_percent),
    FFF = static_cast<int>(67.5f * ::engrave::base::mpe::one_percent),
    FFFF = static_cast<int>(72.5f * ::engrave::base::mpe::one_percent),
    FFFFF = static_cast<int>(77.5f * ::engrave::base::mpe::one_percent),
    FFFFFF = static_cast<int>(82.5f * ::engrave::base::mpe::one_percent),
    FFFFFFF = static_cast<int>(87.5f * ::engrave::base::mpe::one_percent),
    FFFFFFFF = static_cast<int>(92.5f * ::engrave::base::mpe::one_percent),
    FFFFFFFFF = ::engrave::base::mpe::max_dynamic_level,
    LAST
};

inline DynamicType approximate_dynamic_type(const dynamic_level_t dynamic_level) {
    if (dynamic_level < ::engrave::base::mpe::min_dynamic_level) {
        return DynamicType::PPPPPPPPP;
    }

    if (dynamic_level > ::engrave::base::mpe::max_dynamic_level) {
        return DynamicType::FFFFFFFFF;
    }

    return static_cast<DynamicType>(dynamic_level);
}

constexpr inline dynamic_level_t dynamic_level_from_type(const DynamicType type) {
    if (type == DynamicType::UNDEFINED) {
        return ::engrave::base::mpe::min_dynamic_level;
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
    duration_percentage_t occupied_to_value = ::engrave::base::mpe::hundred_percent;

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

        if (occupied_from_value == 0 && occupied_to_value == ::engrave::base::mpe::hundred_percent) {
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
    static constexpr loia::usize expected_size = (::engrave::base::mpe::hundred_percent / ::engrave::base::mpe::ten_percent) + 1;

    inline void update_occupied_range(const ArticulationType type, const duration_percentage_t input_occupied_from,
                                      const duration_percentage_t input_occupied_to) {
        if (!contains(type)) {
            return;
        }

        ArticulationAppliedData &data = at(type);
        data.update_occupied_range(input_occupied_from, input_occupied_to);

        if (input_occupied_from == 0 && input_occupied_to == ::engrave::base::mpe::hundred_percent) {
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
                    static_cast<int>(i) * ::engrave::base::mpe::ten_percent,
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
                    static_cast<int>(i) * ::engrave::base::mpe::ten_percent,
                    clamped_average<pitch_level_t>(params_sum.pitch_offset_map[i], pitch_changes_count));
            }
        } else if (pitch_changes_count == 0) {
            average_pitch_range_ = cbegin()->second.meta.overall_pitch_changes_range;
            average_pitch_offset_map_ = cbegin()->second.applied_pattern_segment().pitch_pattern.pitch_offset_map;
        }
    }

    duration_percentage_t average_duration_factor_ = ::engrave::base::mpe::hundred_percent;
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
} // namespace engrave::base::mpe

// === automationpoint ===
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

export namespace engrave::base::mpe {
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
        const bool is_flat = (!next_ease || next_ease->is_none()) && engrave::base::real_is_equal(next_arrival, entry_value(*it).out_value);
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
} // namespace engrave::base::mpe

// === events ===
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

export namespace engrave::base::mpe {
struct TextArticulationEvent {
    enum FlagType : unsigned char {
        NO_FLAGS = 0,
        STARTS_AT_PLAYBACK_POSITION,
    };

    loia::String text;
    layer_idx_t layer_idx = 0;
    Flags<FlagType> flags;

    inline bool operator==(const TextArticulationEvent &e) const noexcept {
        return text == e.text && layer_idx == e.layer_idx && flags == e.flags;
    }
};

using TextArticulationEventList = loia::Vec<TextArticulationEvent>;

struct SoundPresetChangeEvent {
    loia::String code;
    layer_idx_t layer_idx = 0;

    inline bool operator==(const SoundPresetChangeEvent &e) const noexcept { return code == e.code && layer_idx == e.layer_idx; }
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

    inline bool operator==(const SyllableEvent &e) const noexcept { return text == e.text && layer_idx == e.layer_idx && flags == e.flags; }
};

using SyllableEventList = loia::Vec<SyllableEvent>;

using DynamicAutomationMap = AutomationCurve<timestamp_t>;

struct DynamicAutomationLayers : loia::FlatMap<layer_idx_t, loia::Arc<const DynamicAutomationMap>> {
    using Base = loia::FlatMap<layer_idx_t, loia::Arc<const DynamicAutomationMap>>;
    using Base::Base;

    friend inline bool operator==(const DynamicAutomationLayers &lhs, const DynamicAutomationLayers &rhs) noexcept {
        if (lhs.size() != rhs.size()) {
            return false;
        }
        return loia::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), [](const auto &a, const auto &b) noexcept {
            return a.first == b.first && (a.second == b.second || *a.second == *b.second);
        });
    }
};

} // namespace engrave::base::mpe

// === playbacksetupdata ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace engrave::base::mpe {
struct PlaybackSetupData {
    loia::String id;
    loia::Vec<loia::String> sub_categories;

    loia::Optional<loia::String> score_id;
    loia::Optional<loia::String> music_xml_sound_id;

    SoundCategory category = SoundCategory::UNDEFINED;

    bool supports_single_note_dynamics = false;

    PlaybackSetupData() = default;

    inline PlaybackSetupData(SoundId id, SoundCategory category, SoundSubCategories &&sound_sub_categories = {}, bool supports_snd = false)
        : id(sound_id_to_string(id)), category(category), supports_single_note_dynamics(supports_snd) {
        for (SoundSubCategory sub_category : sound_sub_categories) {
            sub_categories.push_back(sound_sub_category_to_string(sub_category));
        }
    }

    template <loia::usize N>
    PlaybackSetupData(SoundId id, SoundCategory category, const SoundSubCategory (&sound_sub_categories)[N], bool supports_snd = false)
        : PlaybackSetupData(id, category, SoundSubCategories::from_span(sound_sub_categories), supports_snd) {}

    inline PlaybackSetupData(loia::String id, SoundCategory category, loia::Vec<loia::String> &&sub_categories = {})
        : id(loia::move(id)), sub_categories(loia::move(sub_categories)), category(category) {}

    inline SoundId sound_id() const { return sound_id_from_string(id); }

    inline SoundSubCategories sound_sub_categories() const {
        SoundSubCategories result;
        for (const loia::String &sub_category : sub_categories) {
            result.insert(sound_sub_category_from_string(sub_category));
        }

        return result;
    }

    inline bool is_known_sound() const {
        if (sound_id_from_string(id) == SoundId::UNKNOWN) {
            return false;
        }

        for (const loia::String &sub_category : sub_categories) {
            if (sound_sub_category_from_string(sub_category) == SoundSubCategory::UNKNOWN) {
                return false;
            }
        }

        return true;
    }

    inline bool contains(const SoundSubCategory subcategory) const {
        return loia::contains(sub_categories.span(), sound_sub_category_to_string(subcategory));
    }

    inline void add(const SoundSubCategory subcategory) {
        auto insert_pos = loia::find_if(sub_categories.cbegin(), sub_categories.cend(), [subcategory](const loia::String &str) {
            SoundSubCategory existing_sub_category = sound_sub_category_from_string(str);
            return subcategory < existing_sub_category;
        });

        sub_categories.insert(insert_pos, sound_sub_category_to_string(subcategory));
    }

    inline bool operator==(const PlaybackSetupData &other) const {
        return id == other.id && category == other.category && sub_categories == other.sub_categories &&
               supports_single_note_dynamics == other.supports_single_note_dynamics;
    }

    inline bool operator<(const PlaybackSetupData &other) const {
        if (other.id > id) {
            return true;
        } else if (other.id == id) {
            if (other.category > category) {
                return true;
            } else if (other.category == category) {
                return other.sub_categories > sub_categories;
            }
        }

        return false;
    }

    inline bool is_valid() const {
        if (category == SoundCategory::UNDEFINED) {
            return false;
        }

        if (id.empty()) {
            return false;
        }

        if (id == sound_id_to_string(SoundId::UNDEFINED)) {
            return false;
        }

        return true;
    }

    inline loia::String to_string() const {
        loia::String result;

        if (!sub_categories.empty()) {
            result = text_ops::arg("%1.%2.%3", sound_category_to_string(category), id, text_ops::join(sub_categories.span(), ":"));
        } else {
            result = text_ops::arg("%1.%2", sound_category_to_string(category), id);
        }

        return result;
    }

    static inline PlaybackSetupData from_string(loia::StrView str) {
        if (str.empty()) {
            return PlaybackSetupData();
        }

        loia::Vec<loia::String> sub_str_list = text_ops::split_strings(str, ".");

        if (sub_str_list.size() < 2) {
            return PlaybackSetupData();
        }

        loia::Vec<loia::String> sub_categories;
        if (sub_str_list.size() == 3) {
            sub_categories = text_ops::split_strings(sub_str_list[2], ":");
        }

        PlaybackSetupData result = {sub_str_list[1], sound_category_from_string(sub_str_list[0]), loia::move(sub_categories)};

        return result;
    }
};

inline const PlaybackSetupData &generic_setup_data() {
    static const PlaybackSetupData data = {SoundId::LAST, SoundCategory::LAST, {SoundSubCategory::LAST}};
    return data;
}

inline const loia::String generic_setup_data_string("last.last.last");
} // namespace engrave::base::mpe

// === flatevents ===
// SPDX-License-Identifier: GPL-3.0-only

//! NOTE: the flat MPE store (playback DoD design 4.1). One TrackEvents holds a track's frozen
//! playback events as plain records in emission order: every record carries its legacy group
//! key (the renderer's group timestamp) and a per-track emission ordinal shared by notes, cold
//! events and empty groups, so a stable order by (group, seq) is the legacy map order. Owner thread only

export namespace engrave::base::mpe {
struct Span {
    loia::u32 first = 0;
    loia::u32 count = 0;
};

//! The records of buf that span names; a span outside the buffer returns StoreLimit
template <class T>
loia::Expected<loia::Span<const T>, StoreLimit> checked_span(const Buf<T> &buf, const Span span) noexcept {
    const auto end = try_checked_grow<T>(span.first, span.count);
    if (!end) {
        return loia::Unexpected(end.error());
    }
    if (*end > buf.size()) {
        return loia::Unexpected(StoreLimit{"flat record span exceeds its buffer"});
    }
    return loia::Span<const T>{buf.data() + span.first, span.count};
}

//! The ArticulationMeta fields the sequencer reads; type is also the legacy map key
struct ArticulationRecord {
    timestamp_t timestamp = 0;
    duration_t overall_duration = 0;
    ArticulationType type = ArticulationType::UNDEFINED;

    // As ArticulationMeta::has_start/has_end
    inline bool has_start() const { return overall_duration > 0; }

    inline bool has_end() const { return overall_duration != infinite_duration; }
};

//! Selection helpers (select_articulation) read the type of a flat record as of an ArticulationMap entry
inline ArticulationType articulation_type(const ArticulationRecord &record) { return record.type; }

inline bool contains_articulation(loia::Span<const ArticulationRecord> articulations, const ArticulationType type) {
    for (const ArticulationRecord &record : articulations) {
        if (record.type == type) {
            return true;
        }
    }
    return false;
}

//! A ValuesCurve entry in the curve's own key and value types (design B3: no narrowing). The sorted-range
//! helpers (amplitude_value_point, velocity_fraction, ...) run on deterministic 32-bit percentage_t everywhere
struct CurvePoint {
    duration_percentage_t at = 0;
    percentage_t value = 0;
};

enum class NoteAttack { NORMAL, GHOST, DEAD };

struct NoteEmitInput {
    timestamp_t nominal_timestamp = 0;
    duration_t nominal_duration = 0;
    voice_layer_idx_t voice_layer = 0;
    staff_layer_idx_t staff_layer = 0;
    pitch_level_t nominal_pitch_level = 0;
    dynamic_level_t nominal_dynamic_level = 0;
    double bps = 0.0;
    bool clamp_negative_timestamp = false;
    float required_velocity_fraction = 0.f;
    NoteAttack attack = NoteAttack::NORMAL;
};

struct NoteTiming {
    timestamp_t actual_timestamp = 0;
    duration_t actual_duration = 0;
};

NoteTiming compute_note_timing(const NoteEmitInput &input, const ArticulationMap &articulations);

struct NoteRecord {
    timestamp_t group_timestamp = 0;
    loia::u32 seq = 0;
    timestamp_t nominal_timestamp = 0;
    timestamp_t actual_timestamp = 0;
    duration_t nominal_duration = 0;
    duration_t actual_duration = 0;
    double bps = 0.0;
    Span articulations;    // canonical (ascending ArticulationType) order, as the legacy map iterates
    Span pitch_curve;      // key order
    Span expression_curve; // key order
    pitch_level_t nominal_pitch_level = 0;
    dynamic_level_t nominal_dynamic_level = 0;
    loia::Optional<float> velocity_override;
    float velocity_scale = 1.f; // Applied after the backend maps dynamics to velocity.
    staff_layer_idx_t staff_layer = 0;
    voice_layer_idx_t voice_layer = 0;
};

struct DynamicPoint {
    timestamp_t at = 0;
    AutomationPoint point;
};

struct DynamicLayer {
    layer_idx_t layer = 0;
    Span points;
};

//! Text, preset and syllable events, kept whole for full identity. Not trivially copyable: loia::Vec only
struct ColdEvent {
    timestamp_t group_timestamp = 0;
    loia::u32 seq = 0;
    loia::Variant<TextArticulationEvent, SoundPresetChangeEvent, SyllableEvent> event;
};

//! A group key emitted with no event; the legacy map keeps such keys
struct EmptyGroup {
    timestamp_t group_timestamp = 0;
    loia::u32 seq = 0;
};

static_assert(loia::is_trivially_copyable_v<Span>);
static_assert(loia::is_trivially_copyable_v<ArticulationRecord>);
static_assert(loia::is_trivially_copyable_v<CurvePoint>);
static_assert(loia::is_trivially_copyable_v<NoteRecord>);
static_assert(loia::is_trivially_copyable_v<AutomationPoint>, "DynamicPoint must fall back to loia::Vec");
static_assert(loia::is_trivially_copyable_v<DynamicPoint>);
static_assert(loia::is_trivially_copyable_v<DynamicLayer>);
static_assert(loia::is_trivially_copyable_v<EmptyGroup>);

// The flat curve entry restores exactly the legacy curve types, whatever their platform width
static_assert(loia::is_same_v<pitch_level_t, percentage_t> && loia::is_same_v<dynamic_level_t, percentage_t>);
static_assert(loia::is_same_v<PitchCurve::key_type, decltype(CurvePoint::at)>);
static_assert(loia::is_same_v<PitchCurve::mapped_type, decltype(CurvePoint::value)>);
static_assert(loia::is_same_v<ExpressionCurve::key_type, decltype(CurvePoint::at)>);
static_assert(loia::is_same_v<ExpressionCurve::mapped_type, decltype(CurvePoint::value)>);
static_assert(loia::is_same_v<sorted_key_t<loia::Span<const CurvePoint>>, sorted_key_t<PitchCurve>>);
static_assert(loia::is_same_v<sorted_value_t<loia::Span<const CurvePoint>>, sorted_value_t<PitchCurve>>);
static_assert(loia::is_same_v<sorted_value_t<loia::Span<const CurvePoint>>, sorted_value_t<ExpressionCurve>>);
static_assert(sizeof(CurvePoint::value) == sizeof(percentage_t) && sizeof(CurvePoint::at) == sizeof(duration_percentage_t));

struct TrackEvents;

//! Bounded cancellation inside the emission loops (design 4.4): checkpoint runs after every
//! k_stride frozen records (notes, articulations, curve points, cold events, empty groups,
//! dynamic points), counted across calls. Returning true stops emission; the store is then discarded.
struct FreezeProgress {
    static constexpr loia::u32 k_stride = 4096;

    loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt;
    loia::u32 pending = 0;
    bool cancelled = false;
    loia::Optional<StoreLimit> limit_error;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Dump A reads the original articulation data before it leaves the renderer.
    loia::Optional<loia::FnRef<loia::String(const TrackEvents &, const NoteRecord &, const ArticulationMap &)>> dump_note = loia::nullopt;
#endif

    inline bool stopped() const noexcept { return cancelled || limit_error.has_value(); }

    inline void set_limit(const StoreLimit limit = StoreLimit{}) noexcept {
        if (!limit_error) {
            limit_error = limit;
        }
    }

    inline bool advance() {
        if (stopped()) {
            return false;
        }
        if (++pending < k_stride) {
            return true;
        }
        pending = 0;
        if (checkpoint && (*checkpoint)()) {
            cancelled = true;
            return false;
        }
        return true;
    }
};

struct TrackEvents {
    Buf<NoteRecord> notes;
    Buf<ArticulationRecord> articulations;
    Buf<CurvePoint> curve_points;
    Buf<DynamicLayer> dynamic_layers; // ascending layer
    Buf<DynamicPoint> dynamic_points;
    Buf<EmptyGroup> empty_groups;
    loia::Vec<ColdEvent> cold;
    PlaybackSetupData setup; // deferred exception E3
    loia::u32 next_seq = 0;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    //! Test only: FreezeProgress::dump_note's text for notes[i], when set for the whole export
    loia::Vec<loia::String> note_dumps;
#endif

    inline loia::Expected<loia::Span<const ArticulationRecord>, StoreLimit> note_articulations(const NoteRecord &note) const noexcept {
        return view(articulations, note.articulations);
    }

    inline loia::Expected<loia::Span<const CurvePoint>, StoreLimit> pitch_curve(const NoteRecord &note) const noexcept {
        return view(curve_points, note.pitch_curve);
    }

    inline loia::Expected<loia::Span<const CurvePoint>, StoreLimit> expression_curve(const NoteRecord &note) const noexcept {
        return view(curve_points, note.expression_curve);
    }

    inline loia::Expected<loia::Span<const DynamicPoint>, StoreLimit> layer_points(const DynamicLayer &layer) const noexcept {
        return view(dynamic_points, layer.points);
    }

private:
    template <class T>
    static loia::Expected<loia::Span<const T>, StoreLimit> view(const Buf<T> &buf, const Span span) noexcept {
        return checked_span(buf, span);
    }
};

// Custom pitch points are supplied in ascending order with unique keys.
void emit_note(TrackEvents &track, timestamp_t group_timestamp, const NoteEmitInput &input, const ArticulationMap &articulations,
               loia::Span<const CurvePoint> custom_pitch_curve, FreezeProgress &progress);
void emit_empty_group(TrackEvents &track, timestamp_t group_timestamp, FreezeProgress &progress);

//! Empty context lists preserve their group timestamp.
void freeze_cold_events(TrackEvents &track, timestamp_t group_timestamp, loia::Span<const SoundPresetChangeEvent> events,
                        FreezeProgress &progress);
void freeze_cold_events(TrackEvents &track, timestamp_t group_timestamp, loia::Span<const TextArticulationEvent> events,
                        FreezeProgress &progress);
void freeze_cold_events(TrackEvents &track, timestamp_t group_timestamp, loia::Span<const SyllableEvent> events, FreezeProgress &progress);

//! Replaces the track's dynamics with a copy of the layers
void freeze_dynamics(TrackEvents &track, const DynamicAutomationLayers &dynamics, FreezeProgress &progress);

} // namespace engrave::base::mpe

// === articulationstringutils ===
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

export namespace engrave::base::mpe {
inline const loia::HashMap<ArticulationFamily, loia::StrView> articulation_family_names = [] {
    using Map = loia::HashMap<ArticulationFamily, loia::StrView>;
    const Map::value_type entries[] = {
        {ArticulationFamily::UNDEFINED, "Undefined"},
        {ArticulationFamily::KEYBOARDS, "KeyboardsArticulation"},
        {ArticulationFamily::STRINGS, "StringsArticulation"},
        {ArticulationFamily::WINDS, "WindsArticulation"},
        {ArticulationFamily::PERCUSSIONS, "PercussionsArticulation"},
        {ArticulationFamily::VOICES, "VoicesArticulation"},
    };
    return Map::from_span(entries);
}();

inline const loia::HashMap<ArticulationType, loia::StrView> articulation_type_names = [] {
    using Map = loia::HashMap<ArticulationType, loia::StrView>;
    const Map::value_type entries[] = {
        {ArticulationType::UNDEFINED, "Undefined"},
        {ArticulationType::STANDARD, "Standard"},
        {ArticulationType::STACCATO, "Staccato"},
        {ArticulationType::STACCATISSIMO, "Staccatissimo"},
        {ArticulationType::TENUTO, "Tenuto"},
        {ArticulationType::MARCATO, "Marcato"},
        {ArticulationType::ACCENT, "Accent"},
        {ArticulationType::SOFT_ACCENT, "SoftAccent"},
        {ArticulationType::LAISSEZ_VIBRER, "LaissezVibrer"},
        {ArticulationType::SUBITO, "Subito"},
        {ArticulationType::FADE_IN, "FadeIn"},
        {ArticulationType::FADE_OUT, "FadeOut"},
        {ArticulationType::HARMONIC, "Harmonic"},
        {ArticulationType::JAZZ_TONE, "JazzTone"},
        {ArticulationType::PALM_MUTE, "PalmMute"},
        {ArticulationType::MUTE, "Mute"},
        {ArticulationType::OPEN, "Open"},
        {ArticulationType::PIZZICATO, "Pizzicato"},
        {ArticulationType::SNAP_PIZZICATO, "SnapPizzicato"},
        {ArticulationType::RANDOM_PIZZICATO, "RandomPizzicato"},
        {ArticulationType::UP_BOW, "UpBow"},
        {ArticulationType::DOWN_BOW, "DownBow"},
        {ArticulationType::DETACHE, "Detache"},
        {ArticulationType::MARTELE, "Martele"},
        {ArticulationType::JETE, "Jete"},
        {ArticulationType::COL_LEGNO, "ColLegno"},
        {ArticulationType::SUL_PONT, "SulPonticello"},
        {ArticulationType::SUL_TASTO, "SulTasto"},
        {ArticulationType::GHOST_NOTE, "GhostNote"},
        {ArticulationType::CROSS_NOTE, "CrossNote"},
        {ArticulationType::CROSS_LARGE_NOTE, "CrossLargeNote"},
        {ArticulationType::CROSS_ORNATE_NOTE, "CrossOrnateNote"},
        {ArticulationType::CIRCLE_NOTE, "CircleNote"},
        {ArticulationType::CIRCLE_CROSS_NOTE, "CircleCrossNote"},
        {ArticulationType::CIRCLE_DOT_NOTE, "CircleDotNote"},
        {ArticulationType::TRIANGLE_LEFT_NOTE, "TriangleLeftNote"},
        {ArticulationType::TRIANGLE_RIGHT_NOTE, "TriangleRightNote"},
        {ArticulationType::TRIANGLE_UP_NOTE, "TriangleUpNote"},
        {ArticulationType::TRIANGLE_DOWN_NOTE, "TriangleDownNote"},
        {ArticulationType::TRIANGLE_ROUND_DOWN_NOTE, "TriangleRoundDownNote"},
        {ArticulationType::DIAMOND_NOTE, "DiamondNote"},
        {ArticulationType::MOON_NOTE, "MoonNote"},
        {ArticulationType::PLUS_NOTE, "PlusNote"},
        {ArticulationType::SLASH_NOTE, "SlashNote"},
        {ArticulationType::SQUARE_NOTE, "SquareNote"},
        {ArticulationType::SLASHED_BACKWARDS_NOTE, "SlashedBackwardsNote"},
        {ArticulationType::SLASHED_FORWARDS_NOTE, "SlashedForwardsNote"},
        {ArticulationType::FALL, "Fall"},
        {ArticulationType::QUICK_FALL, "QuickFall"},
        {ArticulationType::DOIT, "Doit"},
        {ArticulationType::PLOP, "Plop"},
        {ArticulationType::SCOOP, "Scoop"},
        {ArticulationType::BRASS_BEND, "BrassBend"},
        {ArticulationType::MULTIBEND, "Multibend"},
        {ArticulationType::SLIDE_OUT_DOWN, "SlideOutDown"},
        {ArticulationType::SLIDE_OUT_UP, "SlideOutUp"},
        {ArticulationType::SLIDE_IN_ABOVE, "SlideInAbove"},
        {ArticulationType::SLIDE_IN_BELOW, "SlideInBelow"},
        {ArticulationType::CRESCENDO, "Crescendo"},
        {ArticulationType::DIMINUENDO, "Diminuendo"},
        {ArticulationType::DISCRETE_GLISSANDO, "DiscreteGlissando"},
        {ArticulationType::CONTINUOUS_GLISSANDO, "ContinuousGlissando"},
        {ArticulationType::BREATH, "Breath"},
        {ArticulationType::LEGATO, "Legato"},
        {ArticulationType::PEDAL, "Pedal"},
        {ArticulationType::ARPEGGIO, "Arpeggio"},
        {ArticulationType::ARPEGGIO_UP, "ArpeggioUp"},
        {ArticulationType::ARPEGGIO_DOWN, "ArpeggioDown"},
        {ArticulationType::ARPEGGIO_STRAIGHT_UP, "ArpeggioStraightUp"},
        {ArticulationType::ARPEGGIO_STRAIGHT_DOWN, "ArpeggioStraightDown"},
        {ArticulationType::VIBRATO, "Vibrato"},
        {ArticulationType::WIDE_VIBRATO, "WideVibrato"},
        {ArticulationType::MOLTO_VIBRATO, "MoltoVibrato"},
        {ArticulationType::SENZA_VIBRATO, "SenzaVibrato"},
        {ArticulationType::TREMOLO8TH, "Tremolo8th"},
        {ArticulationType::TREMOLO16TH, "Tremolo16th"},
        {ArticulationType::TREMOLO32ND, "Tremolo32nd"},
        {ArticulationType::TREMOLO64TH, "Tremolo64th"},
        {ArticulationType::TREMOLO_BUZZ, "TremoloBuzz"},
        {ArticulationType::UPPER_MORDENT, "ShortTrill"},
        {ArticulationType::TRILL, "Trill"},
        {ArticulationType::TRILL_BAROQUE, "TrillBaroque"},
        {ArticulationType::LOWER_MORDENT, "Mordent"},
        {ArticulationType::PRALL_MORDENT, "PrallMordent"},
        {ArticulationType::UPPER_MORDENT_BAROQUE, "UpperMordentBaroque"},
        {ArticulationType::LOWER_MORDENT_BAROQUE, "LowerMordentBaroque"},
        {ArticulationType::MORDENT_WITH_UPPER_PREFIX, "MordentWithUpperPrefix"},
        {ArticulationType::UP_MORDENT, "UpMordent"},
        {ArticulationType::DOWN_MORDENT, "DownMordent"},
        {ArticulationType::TREMBLEMENT, "Tremblement"},
        {ArticulationType::UP_PRALL, "UpPrall"},
        {ArticulationType::PRALL_UP, "PrallUp"},
        {ArticulationType::PRALL_DOWN, "PrallDown"},
        {ArticulationType::LINE_PRALL, "LinePrall"},
        {ArticulationType::SLIDE, "Slide"},
        {ArticulationType::TURN, "Turn"},
        {ArticulationType::INVERTED_TURN, "InvertedTurn"},
        {ArticulationType::PRE_APPOGGIATURA, "PreAppoggiatura"},
        {ArticulationType::POST_APPOGGIATURA, "PostAppoggiatura"},
        {ArticulationType::ACCIACCATURA, "Acciaccatura"},
        {ArticulationType::TREMOLO_BAR, "TremoloBar"},
        {ArticulationType::DISTORTION, "Distortion"},
        {ArticulationType::OVERDRIVE, "Overdrive"},
        {ArticulationType::SLAP, "Slap"},
        {ArticulationType::POP, "Pop"},
        {ArticulationType::LEFT_HAND_TAPPING, "LeftHandTapping"},
        {ArticulationType::RIGHT_HAND_TAPPING, "RightHandTapping"},
        {ArticulationType::MALLET_BELL_ON_TABLE, "MalletBellOnTable"},
        {ArticulationType::MALLET_BELL_SUSPENDED, "MalletBellSuspended"},
        {ArticulationType::MALLET_LIFT, "MalletLift"},
        {ArticulationType::PLUCK, "Pluck"},
        {ArticulationType::PLUCK_LIFT, "PluckLift"},
        {ArticulationType::GYRO, "Gyro"},
        {ArticulationType::MARTELLATO, "Martellato"},
        {ArticulationType::MARTELLATO_LIFT, "MartellatoLift"},
        {ArticulationType::HAND_MARTELLATO, "HandMartellato"},
        {ArticulationType::MUTED_MARTELLATO, "MutedMartellato"},
        {ArticulationType::THUMB_DAMP, "ThumbDamp"},
        {ArticulationType::BRUSH_DAMP, "BrushDamp"},
        {ArticulationType::RING, "Ring"},
        {ArticulationType::RING_TOUCH, "RingTouch"},
        {ArticulationType::SINGING_BELL, "SingingBell"},
        {ArticulationType::SINGING_VIBRATE, "SingingVibrate"},
        {ArticulationType::SWING, "Swing"},
        {ArticulationType::ECHO, "Echo"},
    };
    return Map::from_span(entries);
}();

inline ArticulationFamily articulation_family_from_string(loia::StrView str) {
    return engrave::base::key(::engrave::base::mpe::articulation_family_names, str, ArticulationFamily::UNDEFINED);
}

inline loia::String articulation_family_to_string(const ArticulationFamily family) {
    return loia::String(engrave::base::value(::engrave::base::mpe::articulation_family_names, family));
}

inline ArticulationType articulation_type_from_string(loia::StrView str) {
    return engrave::base::key(::engrave::base::mpe::articulation_type_names, str, ArticulationType::UNDEFINED);
}

inline loia::String articulation_type_to_string(const ArticulationType type) {
    return loia::String(engrave::base::value(::engrave::base::mpe::articulation_type_names, type));
}
} // namespace engrave::base::mpe

// === articulationprofilesrepository ===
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

export namespace engrave::base::mpe {
struct ArticulationProfilesRepository {
    loia::Optional<ArticulationsProfilePtr> default_profile_override;

    inline explicit ArticulationProfilesRepository(engrave::base::io::NativeFileSystem &file_system) : file_system_(file_system) {}

    ArticulationsProfilePtr create_new() const;
    ArticulationsProfilePtr default_profile(const ArticulationFamily family) const;
    ArticulationsProfilePtr load_profile(loia::StrView path) const;

private:
    inline engrave::base::io::NativeFileSystem *file_system() const { return &file_system_; }

    // optional preserves cached load failures (a cached nullopt is still a cache hit).
    mutable loia::Array<loia::Optional<ArticulationsProfilePtr>, static_cast<loia::usize>(SoundCategory::LAST)> default_profiles_;

    engrave::base::io::NativeFileSystem &file_system_;
};
} // namespace engrave::base::mpe

// === articulationprofilebundle ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::mpe {
// Owner-thread lookup at first use; direct population needs no repository.
struct ArticulationProfileBundle {
    mutable loia::Array<ArticulationsProfilePtr, static_cast<loia::usize>(SoundCategory::LAST)> profiles;
    const ArticulationProfilesRepository *repository = nullptr;

    inline ArticulationsProfilePtr default_profile(ArticulationFamily family) const {
        const auto index = static_cast<loia::usize>(family);
        if (index >= profiles.size()) return loia::nullopt;
        if (repository && !resolved_[index]) {
            profiles[index] = repository->ArticulationProfilesRepository::default_profile(family);
            resolved_[index] = true;
        }
        return profiles[index];
    }

private:
    mutable loia::Array<bool, static_cast<loia::usize>(SoundCategory::LAST)> resolved_{};
};
} // namespace engrave::base::mpe
