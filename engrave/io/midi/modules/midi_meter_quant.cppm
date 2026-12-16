// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
module engrave.io.midi:meter_quant;

import loia;
import engrave.score.types;
import engrave.score.dom;
import :fraction;
import :timeline;
import :chord;
import :tuplet;

namespace engrave::io::midi {
namespace MidiOperations {
// All enums below keep 0-based default indexes matching the UI/operations model.
enum struct QuantValue { Q_4 = 0, Q_8, Q_16, Q_32, Q_64, Q_128, Q_256, Q_512, Q_1024, Q_INVALID = -1 };
enum struct VoiceCount { V_1 = 0, V_2, V_3, V_4 };
enum struct Swing { NONE = 0, SWING, SHUFFLE };
enum struct TimeSigNumerator { TWO = 0, THREE, FOUR, FIVE, SIX, SEVEN, NINE, TWELVE, FIFTEEN, TWENTY_ONE };
enum struct TimeSigDenominator { TWO = 0, FOUR, EIGHT, SIXTEEN, THIRTY_TWO };
} // namespace MidiOperations

namespace Meter {
// max level for tuplets: duration cannot go over the tuplet boundary
// this level should be greater than any other level
inline constexpr int tuplet_boundary_level = 10;

enum struct DurationType : char { NOTE, REST };

struct MaxLevel {
    int level = 0;          // 0 - the biggest, whole bar level; other: -1, -2, ...
    int level_count = 0;    // number of positions with 'level' value
    Fraction pos = {-1, 1}; // first position with value 'level'; -1 - undefined pos
};

struct DivLengthInfo {
    Fraction len;
    int level;
};

struct DivisionInfo {
    Fraction on_time; // division start tick (tick is counted from the beginning of bar)
    Fraction len;     // length of this whole division
    bool is_tuplet = false;
    loia::Vec<DivLengthInfo> div_lengths; // lengths of 'len' subdivisions
};

bool is_simple(const Fraction &bar_fraction);
bool is_compound(const Fraction &bar_fraction);
bool is_complex(const Fraction &bar_fraction);
bool is_duple(const Fraction &bar_fraction);
bool is_triple(const Fraction &bar_fraction);
bool is_quadruple(const Fraction &bar_fraction);
bool is_quintuple(const Fraction &bar_fraction);
bool is_septuple(const Fraction &bar_fraction);

Fraction beat_length(const Fraction &bar_fraction);

DivisionInfo metric_divisions_of_bar(const Fraction &bar_fraction);
DivisionInfo metric_divisions_of_tuplet(const MidiTuplet::TupletData &tuplet, int tuplet_start_level);

// result in vector: first elements - all tuplets info, one at the end - bar division info
loia::Vec<DivisionInfo> division_info(const Fraction &bar_fraction, const loia::Vec<MidiTuplet::TupletData> &tuplets_in_bar);

// tick is counted from the beginning of bar
int level_of_tick(const Fraction &tick, const loia::Vec<DivisionInfo> &divs_info);

loia::Vec<int> metric_levels_of_bar(const Fraction &bar_fraction, const loia::Vec<DivisionInfo> &divs_info, const Fraction &min_duration);

bool is_simple_note_duration(const Fraction &duration); // quarter, half, eighth, 16th ...

// division lengths of bar, each can be a tuplet length
loia::Vec<Fraction> divisions_of_bar_for_tuplets(const Fraction &bar_fraction);

// duration and all tuplets should belong to the same voice; nested tuplets are not allowed
loia::Vec<loia::Pair<Fraction, engrave::score::TDuration>> to_duration_list(const Fraction &start_tick_in_bar,
                                                                            const Fraction &end_tick_in_bar, const Fraction &bar_fraction,
                                                                            const loia::Vec<MidiTuplet::TupletData> &tuplets_in_bar,
                                                                            DurationType duration_type, bool use_dots,
                                                                            bool print_rest_remains = true);

Fraction user_time_sig_to_fraction(MidiOperations::TimeSigNumerator time_sig_numerator,
                                   MidiOperations::TimeSigDenominator time_sig_denominator);
MidiOperations::TimeSigNumerator fraction_numerator_to_user_value(int n);
MidiOperations::TimeSigDenominator fraction_denominator_to_user_value(int z);
} // namespace Meter

namespace Quantize {
Fraction quant_value_to_fraction(MidiOperations::QuantValue quant_value);
MidiOperations::QuantValue fraction_to_quant_value(const Fraction &fraction);
MidiOperations::QuantValue default_quant_value_from_preferences();

Fraction find_quant_for_range(const MidiTimeline<MidiChord> &chords, MidiEventId beg, MidiEventId end, const Fraction &basic_quant);

Fraction find_quantized_tuplet_chord_on_time(const Fraction &on_time, const Fraction &tuplet_len, const Fraction &tuplet_ratio,
                                             const Fraction &range_start);

Fraction find_quantized_chord_on_time(const Fraction &on_time, const MidiChord &chord, const Fraction &basic_quant);

// <offTime, resulting quant>
loia::Pair<Fraction, Fraction> find_quantized_tuplet_note_off_time(const Fraction &on_time, const Fraction &off_time,
                                                                   const Fraction &tuplet_len, const Fraction &tuplet_ratio,
                                                                   const Fraction &range_start);

// <offTime, resulting quant>
loia::Pair<Fraction, Fraction> find_quantized_note_off_time(const Fraction &on_time, const Fraction &off_time, const Fraction &basic_quant);

Fraction find_min_quantized_on_time(const Fraction &on_time, const MidiChord &chord, const Fraction &basic_quant);

Fraction find_max_quantized_tuplet_off_time(const Fraction &on_time, const MidiChord &chord, const Fraction &tuplet_len,
                                            const Fraction &tuplet_ratio, const Fraction &range_start);

Fraction find_max_quantized_off_time(const Fraction &on_time, const MidiChord &chord, const Fraction &basic_quant);

Fraction find_on_time_tuplet_quant_error(const Fraction &on_time, const Fraction &tuplet_len, const Fraction &tuplet_ratio,
                                         const Fraction &range_start);

Fraction find_on_time_quant_error(const Fraction &on_time, const MidiChord &chord, const Fraction &basic_quant);

Fraction find_off_time_tuplet_quant_error(const Fraction &on_time, const Fraction &off_time, const Fraction &tuplet_len,
                                          const Fraction &tuplet_ratio, const Fraction &range_start);

Fraction find_off_time_quant_error(const Fraction &on_time, const Fraction &off_time, const Fraction &basic_quant);

Fraction quantize_value(const Fraction &value, const Fraction &quant);
Fraction quant_for_len(const Fraction &note_len, const Fraction &basic_quant);
Fraction quantize_to_large(const Fraction &time, const Fraction &quant);

void quantize_chords(MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                     const engrave::score::TimeSigMap *sigmap, const Fraction &basic_quant);
} // namespace Quantize

namespace MidiCharset {
// Decodes a NUL-terminated MIDI meta-event payload.  The requested charset comes
// from the optional MIDI-import operations XML; without one it is UTF-8.
// See importmidi_inner.cpp for the fallback policy.
loia::String convert_to_charset(loia::StrView text);
loia::String default_charset();
loia::String from_uchar(const unsigned char *text);
} // namespace MidiCharset

namespace MidiBar {
Fraction find_bar_start(const Fraction &time, const engrave::score::TimeSigMap *sigmap);
} // namespace MidiBar

namespace MidiDuration {
double duration_count(const loia::Vec<loia::Pair<Fraction, engrave::score::TDuration>> &durations);
} // namespace MidiDuration
} // namespace engrave::io::midi
