// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021 MuseScore Limited and others
module engrave.iex.midi:meter_quant;

import loia;
import engrave.engraving.types;
import engrave.engraving.dom;
import :fraction;
import :timeline;
import :chord;
import :tuplet;

namespace engrave::io::midi {
namespace MidiOperations {
// All enums below keep 0-based default indexes matching the UI/operations model.
enum class QuantValue { Q_4 = 0, Q_8, Q_16, Q_32, Q_64, Q_128, Q_256, Q_512, Q_1024, Q_INVALID = -1 };
enum class VoiceCount { V_1 = 0, V_2, V_3, V_4 };
enum class Swing { NONE = 0, SWING, SHUFFLE };
enum class TimeSigNumerator { TWO = 0, THREE, FOUR, FIVE, SIX, SEVEN, NINE, TWELVE, FIFTEEN, TWENTY_ONE };
enum class TimeSigDenominator { TWO = 0, FOUR, EIGHT, SIXTEEN, THIRTY_TWO };
} // namespace MidiOperations

namespace Meter {
// max level for tuplets: duration cannot go over the tuplet boundary
// this level should be greater than any other level
inline constexpr int tuplet_boundary_level = 10;

enum class DurationType : char { NOTE, REST };

struct MaxLevel {
    int level = 0;                 // 0 - the biggest, whole bar level; other: -1, -2, ...
    int level_count = 0;           // number of positions with 'level' value
    ReducedFraction pos = {-1, 1}; // first position with value 'level'; -1 - undefined pos
};

struct DivLengthInfo {
    ReducedFraction len;
    int level;
};

struct DivisionInfo {
    ReducedFraction on_time; // division start tick (tick is counted from the beginning of bar)
    ReducedFraction len;     // length of this whole division
    bool is_tuplet = false;
    loia::Vec<DivLengthInfo> div_lengths; // lengths of 'len' subdivisions
};

bool is_simple(const ReducedFraction &bar_fraction);
bool is_compound(const ReducedFraction &bar_fraction);
bool is_complex(const ReducedFraction &bar_fraction);
bool is_duple(const ReducedFraction &bar_fraction);
bool is_triple(const ReducedFraction &bar_fraction);
bool is_quadruple(const ReducedFraction &bar_fraction);
bool is_quintuple(const ReducedFraction &bar_fraction);
bool is_septuple(const ReducedFraction &bar_fraction);

ReducedFraction beat_length(const ReducedFraction &bar_fraction);

DivisionInfo metric_divisions_of_bar(const ReducedFraction &bar_fraction);
DivisionInfo metric_divisions_of_tuplet(const MidiTuplet::TupletData &tuplet, int tuplet_start_level);

// result in vector: first elements - all tuplets info, one at the end - bar division info
loia::Vec<DivisionInfo> division_info(const ReducedFraction &bar_fraction, const loia::Vec<MidiTuplet::TupletData> &tuplets_in_bar);

// tick is counted from the beginning of bar
int level_of_tick(const ReducedFraction &tick, const loia::Vec<DivisionInfo> &divs_info);

loia::Vec<int> metric_levels_of_bar(const ReducedFraction &bar_fraction, const loia::Vec<DivisionInfo> &divs_info,
                                    const ReducedFraction &min_duration);

bool is_simple_note_duration(const ReducedFraction &duration); // quarter, half, eighth, 16th ...

// division lengths of bar, each can be a tuplet length
loia::Vec<ReducedFraction> divisions_of_bar_for_tuplets(const ReducedFraction &bar_fraction);

// duration and all tuplets should belong to the same voice; nested tuplets are not allowed
loia::Vec<loia::Pair<ReducedFraction, engrave::score::TDuration>>
to_duration_list(const ReducedFraction &start_tick_in_bar, const ReducedFraction &end_tick_in_bar, const ReducedFraction &bar_fraction,
                 const loia::Vec<MidiTuplet::TupletData> &tuplets_in_bar, DurationType duration_type, bool use_dots,
                 bool print_rest_remains = true);

ReducedFraction user_time_sig_to_fraction(MidiOperations::TimeSigNumerator time_sig_numerator,
                                          MidiOperations::TimeSigDenominator time_sig_denominator);
MidiOperations::TimeSigNumerator fraction_numerator_to_user_value(int n);
MidiOperations::TimeSigDenominator fraction_denominator_to_user_value(int z);
} // namespace Meter

namespace Quantize {
ReducedFraction quant_value_to_fraction(MidiOperations::QuantValue quant_value);
MidiOperations::QuantValue fraction_to_quant_value(const ReducedFraction &fraction);
MidiOperations::QuantValue default_quant_value_from_preferences();

ReducedFraction find_quant_for_range(const MidiTimeline<MidiChord> &chords, MidiEventId beg, MidiEventId end,
                                     const ReducedFraction &basic_quant);

ReducedFraction find_quantized_tuplet_chord_on_time(const ReducedFraction &on_time, const ReducedFraction &tuplet_len,
                                                    const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start);

ReducedFraction find_quantized_chord_on_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

// <offTime, resulting quant>
loia::Pair<ReducedFraction, ReducedFraction>
find_quantized_tuplet_note_off_time(const ReducedFraction &on_time, const ReducedFraction &off_time, const ReducedFraction &tuplet_len,
                                    const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start);

// <offTime, resulting quant>
loia::Pair<ReducedFraction, ReducedFraction> find_quantized_note_off_time(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                                          const ReducedFraction &basic_quant);

ReducedFraction find_min_quantized_on_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

ReducedFraction find_max_quantized_tuplet_off_time(const ReducedFraction &on_time, const MidiChord &chord,
                                                   const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio,
                                                   const ReducedFraction &range_start);

ReducedFraction find_max_quantized_off_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

ReducedFraction find_on_time_tuplet_quant_error(const ReducedFraction &on_time, const ReducedFraction &tuplet_len,
                                                const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start);

ReducedFraction find_on_time_quant_error(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

ReducedFraction find_off_time_tuplet_quant_error(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                 const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio,
                                                 const ReducedFraction &range_start);

ReducedFraction find_off_time_quant_error(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                          const ReducedFraction &basic_quant);

ReducedFraction quantize_value(const ReducedFraction &value, const ReducedFraction &quant);
ReducedFraction quant_for_len(const ReducedFraction &note_len, const ReducedFraction &basic_quant);
ReducedFraction quantize_to_large(const ReducedFraction &time, const ReducedFraction &quant);

void quantize_chords(MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                     const engrave::score::TimeSigMap *sigmap, const ReducedFraction &basic_quant);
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
ReducedFraction find_bar_start(const ReducedFraction &time, const engrave::score::TimeSigMap *sigmap);
} // namespace MidiBar

namespace MidiDuration {
double duration_count(const loia::Vec<loia::Pair<ReducedFraction, engrave::score::TDuration>> &durations);
} // namespace MidiDuration
} // namespace engrave::io::midi
