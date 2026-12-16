module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace {
template <typename T, loia::usize N, loia::usize... Is>
constexpr loia::Array<T, N> to_loia_array_impl(T (&&a)[N], loia::IndexSeq<Is...>) {
    return {{loia::move(a[Is])...}};
}

template <typename T, loia::usize N>
constexpr loia::Array<T, N> to_loia_array(T (&&a)[N]) {
    return to_loia_array_impl(loia::move(a), loia::MakeIndexSeq<N>{});
}

template <typename T>
struct XmlItem {
    T type;
    loia::StrView xml;
};
} // namespace

template <typename T, typename C>
static const typename C::value_type &find_item_by_type(const C &cont, const T &type) {
    const auto it = loia::find_if(cont.begin(), cont.end(), [&](const auto &item) { return item.type == type; });

    IF_ASSERT_FAILED(it != cont.end()) {
        static const typename C::value_type dummy{};
        return dummy;
    }

    return *it;
}

template <typename T, typename C>
static loia::StrView find_xml_tag_by_type(const C &cont, const T &v) {
    return find_item_by_type(cont, v).xml;
}

template <typename T, typename C>
static loia::Optional<T> try_find_type_by_xml_tag(const C &cont, loia::StrView tag) {
    // Each enum owns one static vocabulary. Avoid constructing indexes for tiny tables.
    if constexpr (C{}.size() > 8) {
        static const auto index = [&] {
            loia::HashMap<loia::StrView, T> result;
            result.reserve(cont.size());
            for (const auto &item : cont) result.emplace(item.xml, item.type);
            return result;
        }();
        const auto found = index.find(tag);
        if (found == index.end()) return loia::nullopt;
        return found->second;
    }
    auto it = loia::find_if(cont.begin(), cont.end(), [tag](const auto &i) { return i.xml == tag; });
    if (it == cont.end()) return loia::nullopt;
    return it->type;
}

template <typename Item, loia::usize N>
consteval loia::Array<loia::StrView, N> xml_tokens_of(const loia::Array<Item, N> &cont) {
    loia::Array<loia::StrView, N> out{};
    for (loia::usize i = 0; i < N; ++i) out[i] = cont[i].xml;
    return out;
}

// ==========================================================
loia::String TConv::to_xml(const loia::Vec<int> &v) {
    loia::Vec<loia::String> sl;
    sl.reserve(v.size());
    for (int i : v) {
        sl.push_back(engrave::base::text_ops::number(i));
    }
    return engrave::base::text_ops::join(sl.span(), ",");
}

loia::Vec<int> TConv::from_xml(loia::StrView tag, const loia::Vec<int> &def) {
    loia::Vec<int> list;
    loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(tag, ',', true);
    for (loia::StrView s : sl) {
        bool ok = false;
        int i = engrave::base::text_ops::to_int(s, &ok);
        if (!ok) {
            return def;
        }
        list.push_back(i);
    }
    return list;
}

loia::String TConv::to_xml(const loia::Vec<string_idx_t> &v) {
    loia::Vec<int> v_value;
    v_value.reserve(v.size());
    for (string_idx_t string : v) {
        v_value.push_back(static_cast<int>(string));
    }

    return to_xml(v_value);
}

loia::Vec<string_idx_t> TConv::from_xml(loia::StrView tag, const loia::Vec<string_idx_t> &def) {
    loia::Vec<int> def_value;
    def_value.reserve(def.size());
    for (string_idx_t string : def) {
        def_value.push_back(static_cast<int>(string));
    }

    loia::Vec<string_idx_t> v;
    loia::Vec<int> v_value = from_xml(tag, def_value);
    v.reserve(v_value.size());

    for (int string : v_value) {
        v.push_back(static_cast<string_idx_t>(string));
    }

    return v;
}

namespace {
// Only for labels that reach exported or rendered output; UI-only names do not belong here.
template <typename T>
struct LabeledItem {
    T type;
    loia::StrView xml;
    loia::StrView label;
};

template <typename T, typename C>
loia::StrView find_label_by_type(const C &cont, const T &type) {
    return find_item_by_type(cont, type).label;
}
} // namespace

static constexpr auto element_types = to_loia_array<XmlItem<ElementType>>({
    {ElementType::INVALID, "invalid"},
    {ElementType::BRACKET_ITEM, "BracketItem"},
    {ElementType::PART, "Part"},
    {ElementType::SHARED_PART, "SharedPart"},
    {ElementType::STAFF, "Staff"},
    {ElementType::SCORE, "Score"},
    {ElementType::TEXT, "Text"},
    {ElementType::MEASURE_NUMBER, "MeasureNumber"},
    {ElementType::MMREST_RANGE, "MMRestRange"},
    {ElementType::INSTRUMENT_NAME, "InstrumentName"},
    {ElementType::SLUR_SEGMENT, "SlurSegment"},
    {ElementType::TIE_SEGMENT, "TieSegment"},
    {ElementType::LAISSEZ_VIB_SEGMENT, "LaissezVibSegment"},
    {ElementType::PARTIAL_TIE_SEGMENT, "PartialTieSegment"},
    {ElementType::BAR_LINE, "BarLine"},
    {ElementType::STAFF_LINES, "StaffLines"},
    {ElementType::SYSTEM_DIVIDER, "SystemDivider"},
    {ElementType::STEM_SLASH, "StemSlash"},
    {ElementType::ARPEGGIO, "Arpeggio"},
    {ElementType::CHORD_BRACKET, "ChordBracket"},
    {ElementType::ACCIDENTAL, "Accidental"},
    {ElementType::LEDGER_LINE, "LedgerLine"},
    {ElementType::STEM, "Stem"},
    {ElementType::HOOK, "Hook"}, // internally called "Hook", but "Flag" in SMuFL
    {ElementType::NOTE, "Note"},
    {ElementType::CLEF, "Clef"},
    {ElementType::KEYSIG, "KeySig"},
    {ElementType::AMBITUS, "Ambitus"},
    {ElementType::TIMESIG, "TimeSig"},
    {ElementType::REST, "Rest"},
    {ElementType::MMREST, "MMRest"},
    {ElementType::DEAD_SLAPPED, "DeadSlapped"},
    {ElementType::SYMBOL, "Symbol"},
    {ElementType::BREATH, "Breath"},
    {ElementType::MEASURE_REPEAT, "MeasureRepeat"},
    {ElementType::TIE, "Tie"},
    {ElementType::LAISSEZ_VIB, "LaissezVib"},
    {ElementType::PARTIAL_TIE, "PartialTie"},
    {ElementType::ARTICULATION, "Articulation"},
    {ElementType::ORNAMENT, "Ornament"},
    {ElementType::FERMATA, "Fermata"},
    {ElementType::CHORDLINE, "ChordLine"},
    {ElementType::DYNAMIC, "Dynamic"},
    {ElementType::EXPRESSION, "Expression"},
    {ElementType::BEAM, "Beam"},
    {ElementType::LYRICS, "Lyrics"},
    {ElementType::FIGURED_BASS, "FiguredBass"},
    {ElementType::FIGURED_BASS_ITEM, "FiguredBassItem"},
    {ElementType::MARKER, "Marker"},
    {ElementType::JUMP, "Jump"},
    {ElementType::FINGERING, "Fingering"},
    {ElementType::TUPLET, "Tuplet"},
    {ElementType::TEMPO_TEXT, "Tempo"},
    {ElementType::STAFF_TEXT, "StaffText"},
    {ElementType::STAVE_SHARING_LABEL, "StaveSharingLabel"},
    {ElementType::SYSTEM_TEXT, "SystemText"},
    {ElementType::SOUND_FLAG, "SoundFlag"},
    {ElementType::PLAY_COUNT_TEXT, "PlayCountText"},
    {ElementType::PLAYTECH_ANNOTATION, "PlayTechAnnotation"},
    {ElementType::CAPO, "Capo"},
    {ElementType::STRING_TUNINGS, "StringTunings"},
    {ElementType::TRIPLET_FEEL, "TripletFeel"},
    {ElementType::REHEARSAL_MARK, "RehearsalMark"},
    {ElementType::INSTRUMENT_CHANGE, "InstrumentChange"},
    {ElementType::STAFFTYPE_CHANGE, "StaffTypeChange"},
    {ElementType::HARMONY, "Harmony"},
    {ElementType::FRET_DIAGRAM, "FretDiagram"},
    {ElementType::HARP_DIAGRAM, "HarpPedalDiagram"},
    {ElementType::BEND, "Bend"},
    {ElementType::TREMOLOBAR, "TremoloBar"},
    {ElementType::VOLTA, "Volta"},
    {ElementType::HAIRPIN_SEGMENT, "HairpinSegment"},
    {ElementType::OTTAVA_SEGMENT, "OttavaSegment"},
    {ElementType::TRILL_SEGMENT, "TrillSegment"},
    {ElementType::LET_RING_SEGMENT, "LetRingSegment"},
    {ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT, "GradualTempoChangeSegment"},
    {ElementType::VIBRATO_SEGMENT, "VibratoSegment"},
    {ElementType::PALM_MUTE_SEGMENT, "PalmMuteSegment"},
    {ElementType::WHAMMY_BAR_SEGMENT, "WhammyBarSegment"},
    {ElementType::RASGUEADO_SEGMENT, "RasgueadoSegment"},
    {ElementType::HARMONIC_MARK_SEGMENT, "HarmonicMarkSegment"},
    {ElementType::PICK_SCRAPE_SEGMENT, "PickScrapeSegment"},
    {ElementType::TEXTLINE_SEGMENT, "TextLineSegment"},
    {ElementType::VOLTA_SEGMENT, "VoltaSegment"},
    {ElementType::PEDAL_SEGMENT, "PedalSegment"},
    {ElementType::LYRICSLINE_SEGMENT, "LyricsLineSegment"},
    {ElementType::PARTIAL_LYRICSLINE_SEGMENT, "PartialLyricsLineSegment"},
    {ElementType::GLISSANDO_SEGMENT, "GlissandoSegment"},
    {ElementType::NOTELINE_SEGMENT, "NoteLineSegment"},
    {ElementType::LAYOUT_BREAK, "LayoutBreak"},
    {ElementType::SPACER, "Spacer"},
    {ElementType::STAFF_STATE, "StaffState"},
    {ElementType::NOTEHEAD, "NoteHead"},
    {ElementType::NOTEDOT, "NoteDot"},
    {ElementType::IMAGE, "Image"},
    {ElementType::MEASURE, "Measure"},
    {ElementType::TAB_DURATION_SYMBOL, "TabDurationSymbol"},
    {ElementType::FSYMBOL, "FSymbol"},
    {ElementType::PAGE, "Page"},
    {ElementType::PARENTHESIS, "Parenthesis"},
    {ElementType::HAIRPIN, "HairPin"},
    {ElementType::OTTAVA, "Ottava"},
    {ElementType::PEDAL, "Pedal"},
    {ElementType::TRILL, "Trill"},
    {ElementType::LET_RING, "LetRing"},
    {ElementType::GRADUAL_TEMPO_CHANGE, "GradualTempoChange"},
    {ElementType::VIBRATO, "Vibrato"},
    {ElementType::PALM_MUTE, "PalmMute"},
    {ElementType::WHAMMY_BAR, "WhammyBar"},
    {ElementType::RASGUEADO, "Rasgueado"},
    {ElementType::HARMONIC_MARK, "HarmonicMark"},
    {ElementType::PICK_SCRAPE, "PickScrape"},
    {ElementType::TEXTLINE, "TextLine"},
    {ElementType::TEXTLINE_BASE, "TextLineBase"}, // remove
    {ElementType::NOTELINE, "NoteLine"},
    {ElementType::LYRICSLINE, "LyricsLine"},
    {ElementType::PARTIAL_LYRICSLINE, "PartialLyricsLine"},
    {ElementType::GLISSANDO, "Glissando"},
    {ElementType::BRACKET, "Bracket"},
    {ElementType::SEGMENT, "Segment"},
    {ElementType::SYSTEM, "System"},
    {ElementType::CHORD, "Chord"},
    {ElementType::SLUR, "Slur"},
    {ElementType::HBOX, "HBox"},
    {ElementType::VBOX, "VBox"},
    {ElementType::TBOX, "TBox"},
    {ElementType::FBOX, "FBox"},
    {ElementType::BAGPIPE_EMBELLISHMENT, "BagpipeEmbellishment"},
    {ElementType::STICKING, "Sticking"},
    {ElementType::GRACE_NOTES_GROUP, "GraceNotesGroup"},
    {ElementType::GUITAR_BEND, "GuitarBend"},
    {ElementType::GUITAR_BEND_SEGMENT, "GuitarBendSegment"},
    {ElementType::GUITAR_BEND_HOLD, "GuitarBendHold"},
    {ElementType::GUITAR_BEND_HOLD_SEGMENT, "GuitarBendHoldSegment"},
    {ElementType::GUITAR_BEND_TEXT, "GuitarBendText"},
    {ElementType::TREMOLO_SINGLECHORD, "TremoloSingleChord"},
    {ElementType::TREMOLO_TWOCHORD, "TremoloTwoChord"},
    {ElementType::TIME_TICK_ANCHOR, "TimeTickAnchor"},
    {ElementType::HAMMER_ON_PULL_OFF, "HammerOnPullOff"},
    {ElementType::HAMMER_ON_PULL_OFF_SEGMENT, "HammerOnPullOffSegment"},
    {ElementType::HAMMER_ON_PULL_OFF_TEXT, "HammerOnPullOffText"},
    {ElementType::TAPPING, "Tapping"},
    {ElementType::TAPPING_HALF_SLUR, "TappingHalfSlur"},
    {ElementType::TAPPING_HALF_SLUR_SEGMENT, "TappingHalfSlurSegment"},
    {ElementType::TAPPING_TEXT, "TappingText"},
    {ElementType::JIANPU_OCTAVE_DOT, "JianpuOctaveDot"},
    {ElementType::JIANPU_DURATION_LINE, "JianpuDurationLine"},
    {ElementType::ROOT_ITEM, "RootItem"},
    {ElementType::DUMMY, "Dummy"},
});

static_assert(::element_types.size() == ::engrave::score::tot_element_types, "please update ELEMENT_TYPES");

loia::StrView TConv::to_xml(ElementType v) { return find_xml_tag_by_type<ElementType>(::element_types, v); }

template <>
loia::Optional<ElementType> TConv::try_from_xml<ElementType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<ElementType>(::element_types, tag);
}

ElementType TConv::from_xml(loia::StrView tag, ElementType def, bool silent) {
    if (auto found = try_from_xml<ElementType>(tag)) return *found;
    if (!silent) {
        LOGE() << "not found type for tag: " << tag;
    }
    return def;
}

static constexpr auto align_h = to_loia_array<XmlItem<AlignH>>({
    {AlignH::LEFT, "left"},
    {AlignH::RIGHT, "right"},
    {AlignH::HCENTER, "center"},
    {AlignH::JUSTIFY, "justify"},
});

static constexpr auto align_v = to_loia_array<XmlItem<AlignV>>({
    {AlignV::TOP, "top"},
    {AlignV::VCENTER, "center"},
    {AlignV::BOTTOM, "bottom"},
    {AlignV::BASELINE, "baseline"},
});

template <>
loia::Optional<AlignH> TConv::try_from_xml<AlignH>(loia::StrView tag) {
    return try_find_type_by_xml_tag<AlignH>(::align_h, tag);
}

AlignH TConv::from_xml(loia::StrView tag, AlignH def) { return try_from_xml<AlignH>(tag).value_or(def); }

template <>
loia::Optional<AlignV> TConv::try_from_xml<AlignV>(loia::StrView tag) {
    return try_find_type_by_xml_tag<AlignV>(::align_v, tag);
}

AlignV TConv::from_xml(loia::StrView tag, AlignV def) { return try_from_xml<AlignV>(tag).value_or(def); }

loia::String TConv::to_xml(AlignH v) { return engrave::base::text_ops::from_ascii(find_xml_tag_by_type<AlignH>(::align_h, v)); }

loia::String TConv::to_xml(AlignV v) { return engrave::base::text_ops::from_ascii(find_xml_tag_by_type<AlignV>(::align_v, v)); }

loia::String TConv::to_xml(Align v) {
    loia::Vec<loia::String> sl;
    sl.push_back(to_xml(v.horizontal));
    sl.push_back(to_xml(v.vertical));
    return engrave::base::text_ops::join(sl.span(), ",");
}

template <>
loia::Optional<Align> TConv::try_from_xml<Align>(loia::StrView str) {
    loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(str, ',');
    if (sl.size() != 2) return loia::nullopt;
    auto h = try_from_xml<AlignH>(sl[0]);
    auto v = try_from_xml<AlignV>(sl[1]);
    if (!h || !v) return loia::nullopt;
    return Align{*h, *v};
}

Align TConv::from_xml(loia::StrView str, Align def) {
    if (auto found = try_from_xml<Align>(str)) return *found;
    loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(str, ',');
    if (sl.size() != 2) {
        LOGD() << "bad align value: " << str;
        return def;
    }

    Align a;
    a.horizontal = try_from_xml<AlignH>(sl[0]).value_or(def.horizontal);
    a.vertical = try_from_xml<AlignV>(sl[1]).value_or(def.vertical);
    return a;
}

static constexpr auto interval_step = to_loia_array<XmlItem<IntervalStep>>({
    {IntervalStep::UNISON, "unison"},
    {IntervalStep::SECOND, "second"},
    {IntervalStep::THIRD, "third"},
    {IntervalStep::FOURTH, "fourth"},
    {IntervalStep::FIFTH, "fifth"},
    {IntervalStep::SIXTH, "sixth"},
    {IntervalStep::SEVENTH, "seventh"},
    {IntervalStep::OCTAVE, "octave"},
});

static constexpr auto interval_type = to_loia_array<XmlItem<IntervalType>>({
    {IntervalType::AUTO, "auto"},
    {IntervalType::MINOR, "minor"},
    {IntervalType::MAJOR, "major"},
    {IntervalType::PERFECT, "perfect"},
    {IntervalType::DIMINISHED, "diminished"},
    {IntervalType::AUGMENTED, "augmented"},
});

loia::String TConv::to_xml(OrnamentInterval interval) {
    loia::Vec<loia::String> sl;
    sl.push_back(engrave::base::text_ops::from_ascii(find_xml_tag_by_type<IntervalStep>(::interval_step, interval.step)));
    sl.push_back(engrave::base::text_ops::from_ascii(find_xml_tag_by_type<IntervalType>(::interval_type, interval.type)));
    return engrave::base::text_ops::join(sl.span(), ",");
}

template <>
loia::Optional<OrnamentInterval> TConv::try_from_xml<OrnamentInterval>(loia::StrView str) {
    loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(str, ',');
    if (sl.size() != 2) return loia::nullopt;
    auto step = try_from_xml<IntervalStep>(sl[0]);
    auto type = try_from_xml<IntervalType>(sl[1]);
    if (!step || !type) return loia::nullopt;
    return OrnamentInterval{*step, *type};
}

OrnamentInterval TConv::from_xml(loia::StrView str, OrnamentInterval def) {
    if (auto found = try_from_xml<OrnamentInterval>(str)) return *found;
    loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(str, ',');
    if (sl.size() != 2) {
        LOGD() << "bad ornament interval value: " << str;
        return def;
    }

    OrnamentInterval interval;
    interval.step = try_from_xml<IntervalStep>(sl[0]).value_or(def.step);
    interval.type = try_from_xml<IntervalType>(sl[1]).value_or(def.type);
    return interval;
}

template <>
loia::Optional<IntervalStep> TConv::try_from_xml<IntervalStep>(loia::StrView tag) {
    return try_find_type_by_xml_tag<IntervalStep>(::interval_step, tag);
}

IntervalStep TConv::from_xml(loia::StrView tag, IntervalStep def) { return try_from_xml<IntervalStep>(tag).value_or(def); }

template <>
loia::Optional<IntervalType> TConv::try_from_xml<IntervalType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<IntervalType>(::interval_type, tag);
}

IntervalType TConv::from_xml(loia::StrView tag, IntervalType def) { return try_from_xml<IntervalType>(tag).value_or(def); }

static constexpr auto tie_placement_constant = to_loia_array<XmlItem<TiePlacement>>({
    {TiePlacement::AUTO, "auto"},
    {TiePlacement::INSIDE, "inside"},
    {TiePlacement::OUTSIDE, "outside"},
});

loia::StrView TConv::to_xml(TiePlacement input_tie_placement) {
    return find_xml_tag_by_type<TiePlacement>(::tie_placement_constant, input_tie_placement);
}

template <>
loia::Optional<TiePlacement> TConv::try_from_xml<TiePlacement>(loia::StrView str) {
    return try_find_type_by_xml_tag<TiePlacement>(::tie_placement_constant, str);
}

TiePlacement TConv::from_xml(loia::StrView str, TiePlacement def) { return try_from_xml<TiePlacement>(str).value_or(def); }

static constexpr auto tie_dots_placement = to_loia_array<XmlItem<TieDotsPlacement>>({
    {TieDotsPlacement::AUTO, "auto"},
    {TieDotsPlacement::BEFORE_DOTS, "before"},
    {TieDotsPlacement::AFTER_DOTS, "after"},
});

loia::StrView TConv::to_xml(TieDotsPlacement placement) { return find_xml_tag_by_type<TieDotsPlacement>(::tie_dots_placement, placement); }

template <>
loia::Optional<TieDotsPlacement> TConv::try_from_xml<TieDotsPlacement>(loia::StrView str) {
    return try_find_type_by_xml_tag<TieDotsPlacement>(::tie_dots_placement, str);
}

TieDotsPlacement TConv::from_xml(loia::StrView str, TieDotsPlacement def) { return try_from_xml<TieDotsPlacement>(str).value_or(def); }

static constexpr auto timesig_placement = to_loia_array<XmlItem<TimeSigPlacement>>({
    {TimeSigPlacement::NORMAL, "normal"},
    {TimeSigPlacement::ABOVE_STAVES, "aboveStaves"},
    {TimeSigPlacement::ACROSS_STAVES, "acrossStaves"},
});
static constexpr auto timesig_style = to_loia_array<XmlItem<TimeSigStyle>>({
    {TimeSigStyle::NORMAL, "normal"},
    {TimeSigStyle::NARROW, "narrow"},
    {TimeSigStyle::LARGE, "large"},
});
static constexpr auto timesig_margin = to_loia_array<XmlItem<TimeSigVSMargin>>({
    {TimeSigVSMargin::HANG_INTO_MARGIN, "hangIntoMargin"},
    {TimeSigVSMargin::RIGHT_ALIGN_TO_BARLINE, "rightAlignToBarline"},
    {TimeSigVSMargin::CREATE_SPACE, "createSpace"},
});

loia::StrView TConv::to_xml(TimeSigPlacement time_sig_pos) {
    return find_xml_tag_by_type<TimeSigPlacement>(::timesig_placement, time_sig_pos);
}

template <>
loia::Optional<TimeSigPlacement> TConv::try_from_xml<TimeSigPlacement>(loia::StrView str) {
    return try_find_type_by_xml_tag<TimeSigPlacement>(::timesig_placement, str);
}

TimeSigPlacement TConv::from_xml(loia::StrView str, TimeSigPlacement def) { return try_from_xml<TimeSigPlacement>(str).value_or(def); }

loia::StrView TConv::to_xml(TimeSigStyle time_sig_style) { return find_xml_tag_by_type<TimeSigStyle>(::timesig_style, time_sig_style); }

template <>
loia::Optional<TimeSigStyle> TConv::try_from_xml<TimeSigStyle>(loia::StrView str) {
    return try_find_type_by_xml_tag<TimeSigStyle>(::timesig_style, str);
}

TimeSigStyle TConv::from_xml(loia::StrView str, TimeSigStyle def) { return try_from_xml<TimeSigStyle>(str).value_or(def); }

loia::StrView TConv::to_xml(TimeSigVSMargin time_sig_vs_margin) {
    return find_xml_tag_by_type<TimeSigVSMargin>(::timesig_margin, time_sig_vs_margin);
}

template <>
loia::Optional<TimeSigVSMargin> TConv::try_from_xml<TimeSigVSMargin>(loia::StrView str) {
    return try_find_type_by_xml_tag<TimeSigVSMargin>(::timesig_margin, str);
}

TimeSigVSMargin TConv::from_xml(loia::StrView str, TimeSigVSMargin def) { return try_from_xml<TimeSigVSMargin>(str).value_or(def); }

static constexpr auto note_spelling_type_constant = to_loia_array<XmlItem<NoteSpellingType>>({
    {NoteSpellingType::STANDARD, "standard"},
    {NoteSpellingType::GERMAN, "german"},
    {NoteSpellingType::GERMAN_PURE, "germanPure"},
    {NoteSpellingType::SOLFEGGIO, "solfeggio"},
    {NoteSpellingType::FRENCH, "french"},
});

loia::StrView TConv::to_xml(NoteSpellingType input_note_spelling_type) {
    return find_xml_tag_by_type<NoteSpellingType>(::note_spelling_type_constant, input_note_spelling_type);
}

template <>
loia::Optional<NoteSpellingType> TConv::try_from_xml<NoteSpellingType>(loia::StrView str) {
    return try_find_type_by_xml_tag<NoteSpellingType>(::note_spelling_type_constant, str);
}

NoteSpellingType TConv::from_xml(loia::StrView str, NoteSpellingType def) { return try_from_xml<NoteSpellingType>(str).value_or(def); }

static constexpr auto chord_style_preset_constant = to_loia_array<XmlItem<ChordStylePreset>>({
    {ChordStylePreset::STANDARD, "std"},
    {ChordStylePreset::JAZZ, "jazz"},
    {ChordStylePreset::LEGACY, "legacy"},
    {ChordStylePreset::CUSTOM, "custom"},
});

loia::StrView TConv::to_xml(ChordStylePreset input_chord_style_preset) {
    return find_xml_tag_by_type<ChordStylePreset>(::chord_style_preset_constant, input_chord_style_preset);
}

template <>
loia::Optional<ChordStylePreset> TConv::try_from_xml<ChordStylePreset>(loia::StrView str) {
    return try_find_type_by_xml_tag<ChordStylePreset>(::chord_style_preset_constant, str);
}

ChordStylePreset TConv::from_xml(loia::StrView str, ChordStylePreset def) { return try_from_xml<ChordStylePreset>(str).value_or(def); }

static constexpr auto tapping_hand_value = to_loia_array<XmlItem<TappingHand>>({
    {TappingHand::INVALID, "invalid"},
    {TappingHand::LEFT, "left"},
    {TappingHand::RIGHT, "right"},
});

loia::StrView TConv::to_xml(TappingHand input_tapping_hand) {
    return find_xml_tag_by_type<TappingHand>(tapping_hand_value, input_tapping_hand);
}

template <>
loia::Optional<TappingHand> TConv::try_from_xml<TappingHand>(loia::StrView str) {
    return try_find_type_by_xml_tag<TappingHand>(tapping_hand_value, str);
}

TappingHand TConv::from_xml(loia::StrView str, TappingHand def) { return try_from_xml<TappingHand>(str).value_or(def); }

static constexpr auto lh_tapping_symbol = to_loia_array<XmlItem<LHTappingSymbol>>({
    {LHTappingSymbol::DOT, "dot"},
    {LHTappingSymbol::CIRCLED_T, "circledT"},
});

loia::StrView TConv::to_xml(LHTappingSymbol lh) { return find_xml_tag_by_type<LHTappingSymbol>(lh_tapping_symbol, lh); }

template <>
loia::Optional<LHTappingSymbol> TConv::try_from_xml<LHTappingSymbol>(loia::StrView str) {
    return try_find_type_by_xml_tag<LHTappingSymbol>(lh_tapping_symbol, str);
}

LHTappingSymbol TConv::from_xml(loia::StrView str, LHTappingSymbol def) { return try_from_xml<LHTappingSymbol>(str).value_or(def); }

static constexpr auto rh_tapping_symbol = to_loia_array<XmlItem<RHTappingSymbol>>({
    {RHTappingSymbol::T, "T"},
    {RHTappingSymbol::PLUS, "plus"},
});

loia::StrView TConv::to_xml(RHTappingSymbol rh) { return find_xml_tag_by_type<RHTappingSymbol>(rh_tapping_symbol, rh); }

template <>
loia::Optional<RHTappingSymbol> TConv::try_from_xml<RHTappingSymbol>(loia::StrView str) {
    return try_find_type_by_xml_tag<RHTappingSymbol>(rh_tapping_symbol, str);
}

RHTappingSymbol TConv::from_xml(loia::StrView str, RHTappingSymbol def) { return try_from_xml<RHTappingSymbol>(str).value_or(def); }

static constexpr auto parentheses_mode = to_loia_array<XmlItem<ParenthesesMode>>({
    {ParenthesesMode::NONE, "none"},
    {ParenthesesMode::BOTH, "both"},
    {ParenthesesMode::LEFT, "left"},
    {ParenthesesMode::RIGHT, "right"},
});

loia::StrView TConv::to_xml(ParenthesesMode pm) { return find_xml_tag_by_type<ParenthesesMode>(parentheses_mode, pm); }

template <>
loia::Optional<ParenthesesMode> TConv::try_from_xml<ParenthesesMode>(loia::StrView str) {
    return try_find_type_by_xml_tag<ParenthesesMode>(parentheses_mode, str);
}

ParenthesesMode TConv::from_xml(loia::StrView str, ParenthesesMode def) { return try_from_xml<ParenthesesMode>(str).value_or(def); }

static constexpr auto repeat_count_preset = to_loia_array<LabeledItem<RepeatPlayCountPreset>>({
    {RepeatPlayCountPreset::X_N, "xn", "x%1"},
    {RepeatPlayCountPreset::N_X, "nx", "%1x"},
    {RepeatPlayCountPreset::PLAY_N_TIMES, "playntimes", "Play %1 times"},
    {RepeatPlayCountPreset::N_REPEATS, "nrepeats", "%1 repeats"},
});

loia::String TConv::translated_user_name(RepeatPlayCountPreset v) { return loia::String(find_label_by_type(::repeat_count_preset, v)); }

loia::StrView TConv::to_xml(RepeatPlayCountPreset repeat_preset) {
    return find_xml_tag_by_type<RepeatPlayCountPreset>(::repeat_count_preset, repeat_preset);
}

template <>
loia::Optional<RepeatPlayCountPreset> TConv::try_from_xml<RepeatPlayCountPreset>(loia::StrView str) {
    return try_find_type_by_xml_tag<RepeatPlayCountPreset>(::repeat_count_preset, str);
}

RepeatPlayCountPreset TConv::from_xml(loia::StrView str, RepeatPlayCountPreset def) {
    return try_from_xml<RepeatPlayCountPreset>(str).value_or(def);
}

static constexpr auto auto_custom_hide_constant = to_loia_array<XmlItem<AutoCustomHide>>({
    {AutoCustomHide::AUTO, "auto"},
    {AutoCustomHide::CUSTOM, "custom"},
    {AutoCustomHide::HIDE, "hide"},
});

loia::StrView TConv::to_xml(AutoCustomHide input_auto_custom_hide) {
    return find_xml_tag_by_type<AutoCustomHide>(::auto_custom_hide_constant, input_auto_custom_hide);
}

template <>
loia::Optional<AutoCustomHide> TConv::try_from_xml<AutoCustomHide>(loia::StrView str) {
    return try_find_type_by_xml_tag<AutoCustomHide>(::auto_custom_hide_constant, str);
}

AutoCustomHide TConv::from_xml(loia::StrView str, AutoCustomHide def) { return try_from_xml<AutoCustomHide>(str).value_or(def); }

static constexpr auto voice_assignment = to_loia_array<XmlItem<VoiceAssignment>>({
    {VoiceAssignment::ALL_VOICE_IN_INSTRUMENT, "allInInstrument"},
    {VoiceAssignment::ALL_VOICE_IN_STAFF, "allInStaff"},
    {VoiceAssignment::CURRENT_VOICE_ONLY, "currentVoiceOnly"},
});

loia::StrView TConv::to_xml(VoiceAssignment voice_appl) { return find_xml_tag_by_type<VoiceAssignment>(::voice_assignment, voice_appl); }

template <>
loia::Optional<VoiceAssignment> TConv::try_from_xml<VoiceAssignment>(loia::StrView str) {
    return try_find_type_by_xml_tag<VoiceAssignment>(::voice_assignment, str);
}

VoiceAssignment TConv::from_xml(loia::StrView str, VoiceAssignment def) { return try_from_xml<VoiceAssignment>(str).value_or(def); }

static constexpr auto auto_on_off_constant = to_loia_array<XmlItem<AutoOnOff>>({
    {AutoOnOff::AUTO, "auto"},
    {AutoOnOff::ON, "on"},
    {AutoOnOff::OFF, "off"},
});

loia::StrView TConv::to_xml(AutoOnOff input_auto_on_off) {
    return find_xml_tag_by_type<AutoOnOff>(::auto_on_off_constant, input_auto_on_off);
}

template <>
loia::Optional<AutoOnOff> TConv::try_from_xml<AutoOnOff>(loia::StrView str) {
    return try_find_type_by_xml_tag<AutoOnOff>(::auto_on_off_constant, str);
}

AutoOnOff TConv::from_xml(loia::StrView str, AutoOnOff def) { return try_from_xml<AutoOnOff>(str).value_or(def); }

static constexpr auto capo_transpose_mode = to_loia_array<XmlItem<CapoParams::TransposeMode>>({
    {CapoParams::TransposeMode::PLAYBACK_ONLY, "playback"},
    {CapoParams::TransposeMode::STANDARD_ONLY, "standard"},
    {CapoParams::TransposeMode::TAB_ONLY, "tab"},
});

loia::StrView TConv::to_xml(CapoParams::TransposeMode mode) {
    return find_xml_tag_by_type<CapoParams::TransposeMode>(::capo_transpose_mode, mode);
}

template <>
loia::Optional<CapoParams::TransposeMode> TConv::try_from_xml<CapoParams::TransposeMode>(loia::StrView str) {
    return try_find_type_by_xml_tag<CapoParams::TransposeMode>(::capo_transpose_mode, str);
}

CapoParams::TransposeMode TConv::from_xml(loia::StrView str, CapoParams::TransposeMode def) {
    return try_from_xml<CapoParams::TransposeMode>(str).value_or(def);
}

static constexpr auto partial_spanner_direction = to_loia_array<XmlItem<PartialSpannerDirection>>({
    {PartialSpannerDirection::NONE, "none"},
    {PartialSpannerDirection::OUTGOING, "outgoing"},
    {PartialSpannerDirection::INCOMING, "incoming"},
    {PartialSpannerDirection::BOTH, "both"},
});

loia::StrView TConv::to_xml(PartialSpannerDirection v) {
    return find_xml_tag_by_type<PartialSpannerDirection>(::partial_spanner_direction, v);
}

template <>
loia::Optional<PartialSpannerDirection> TConv::try_from_xml<PartialSpannerDirection>(loia::StrView str) {
    return try_find_type_by_xml_tag<PartialSpannerDirection>(::partial_spanner_direction, str);
}

PartialSpannerDirection TConv::from_xml(loia::StrView str, PartialSpannerDirection def) {
    return try_from_xml<PartialSpannerDirection>(str).value_or(def);
}

loia::StrView TConv::to_xml(SymId v) { return SymNames::name_for_sym_id(v); }

template <>
loia::Optional<SymId> TConv::try_from_xml<SymId>(loia::StrView tag) {
    const SymId id = SymNames::sym_id_by_name(tag, SymId::NO_SYM);
    if (SymNames::name_for_sym_id(id) == tag) return id;
    return loia::nullopt;
}

SymId TConv::from_xml(loia::StrView tag, SymId def) { return try_from_xml<SymId>(tag).value_or(def); }

static constexpr auto orientation = to_loia_array<XmlItem<Orientation>>({
    {Orientation::VERTICAL, "vertical"},
    {Orientation::HORIZONTAL, "horizontal"},
});

loia::StrView TConv::to_xml(Orientation v) { return find_xml_tag_by_type<Orientation>(::orientation, v); }

template <>
loia::Optional<Orientation> TConv::try_from_xml<Orientation>(loia::StrView tag) {
    return try_find_type_by_xml_tag<Orientation>(::orientation, tag);
}

Orientation TConv::from_xml(loia::StrView tag, Orientation def) { return try_from_xml<Orientation>(tag).value_or(def); }

static constexpr auto shared_label_orientation = to_loia_array<XmlItem<SharedLabelOrientation>>({
    {SharedLabelOrientation::VERTICAL, "vertical"},
    {SharedLabelOrientation::HORIZONTAL, "horizontal"},
    {SharedLabelOrientation::VOICE, "voice"},
});

loia::StrView TConv::to_xml(SharedLabelOrientation v) {
    return find_xml_tag_by_type<SharedLabelOrientation>(::shared_label_orientation, v);
}

template <>
loia::Optional<SharedLabelOrientation> TConv::try_from_xml<SharedLabelOrientation>(loia::StrView tag) {
    return try_find_type_by_xml_tag<SharedLabelOrientation>(::shared_label_orientation, tag);
}

SharedLabelOrientation TConv::from_xml(loia::StrView tag, SharedLabelOrientation def) {
    return try_from_xml<SharedLabelOrientation>(tag).value_or(def);
}

static constexpr auto notehead_types = to_loia_array<XmlItem<NoteHeadType>>({
    {NoteHeadType::HEAD_AUTO, "auto"},
    {NoteHeadType::HEAD_WHOLE, "whole"},
    {NoteHeadType::HEAD_HALF, "half"},
    {NoteHeadType::HEAD_QUARTER, "quarter"},
    {NoteHeadType::HEAD_BREVIS, "breve"},
});

loia::StrView TConv::to_xml(NoteHeadType v) { return find_xml_tag_by_type<NoteHeadType>(::notehead_types, v); }

template <>
loia::Optional<NoteHeadType> TConv::try_from_xml<NoteHeadType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<NoteHeadType>(::notehead_types, tag);
}

NoteHeadType TConv::from_xml(loia::StrView tag, NoteHeadType def) { return try_from_xml<NoteHeadType>(tag).value_or(def); }

/* *INDENT-OFF* */
static constexpr auto notehead_schemes = to_loia_array<XmlItem<NoteHeadScheme>>({
    {NoteHeadScheme::HEAD_AUTO, "auto"},
    {NoteHeadScheme::HEAD_NORMAL, "normal"},
    {NoteHeadScheme::HEAD_PITCHNAME, "name-pitch"},
    {NoteHeadScheme::HEAD_PITCHNAME_NO_ACCIDENTALS, "name-pitch-no-acc"},
    {NoteHeadScheme::HEAD_PITCHNAME_GERMAN, "name-pitch-german"},
    {NoteHeadScheme::HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS, "name-pitch-german-no-acc"},
    {NoteHeadScheme::HEAD_SOLFEGE, "solfege-movable"},
    {NoteHeadScheme::HEAD_SOLFEGE_FIXED, "solfege-fixed"},
    {NoteHeadScheme::HEAD_SHAPE_NOTE_4, "shape-4"},
    {NoteHeadScheme::HEAD_SHAPE_NOTE_7_AIKIN, "shape-7-aikin"},
    {NoteHeadScheme::HEAD_SHAPE_NOTE_7_FUNK, "shape-7-funk"},
    {NoteHeadScheme::HEAD_SHAPE_NOTE_7_WALKER, "shape-7-walker"},
});
/* *INDENT-ON* */

loia::StrView TConv::to_xml(NoteHeadScheme v) { return find_xml_tag_by_type<NoteHeadScheme>(::notehead_schemes, v); }

template <>
loia::Optional<NoteHeadScheme> TConv::try_from_xml<NoteHeadScheme>(loia::StrView tag) {
    return try_find_type_by_xml_tag<NoteHeadScheme>(::notehead_schemes, tag);
}

NoteHeadScheme TConv::from_xml(loia::StrView tag, NoteHeadScheme def) { return try_from_xml<NoteHeadScheme>(tag).value_or(def); }

static constexpr auto instrument_label_visibilities = to_loia_array<XmlItem<InstrumentLabelVisibility>>({
    {InstrumentLabelVisibility::AUTO, "auto"},
    {InstrumentLabelVisibility::LONG, "long"},
    {InstrumentLabelVisibility::SHORT, "short"},
    {InstrumentLabelVisibility::HIDE, "hide"},
});

loia::StrView TConv::to_xml(InstrumentLabelVisibility v) {
    return find_xml_tag_by_type<InstrumentLabelVisibility>(::instrument_label_visibilities, v);
}

template <>
loia::Optional<InstrumentLabelVisibility> TConv::try_from_xml<InstrumentLabelVisibility>(loia::StrView tag) {
    return try_find_type_by_xml_tag<InstrumentLabelVisibility>(::instrument_label_visibilities, tag);
}

InstrumentLabelVisibility TConv::from_xml(loia::StrView tag, InstrumentLabelVisibility def) {
    return try_from_xml<InstrumentLabelVisibility>(tag).value_or(def);
}

static constexpr auto notehead_groups =
    to_loia_array<XmlItem<NoteHeadGroup>>({{NoteHeadGroup::HEAD_NORMAL, "normal"},
                                           {NoteHeadGroup::HEAD_CROSS, "cross"},
                                           {NoteHeadGroup::HEAD_PLUS, "plus"},
                                           {NoteHeadGroup::HEAD_XCIRCLE, "xcircle"},
                                           {NoteHeadGroup::HEAD_WITHX, "withx"},
                                           {NoteHeadGroup::HEAD_TRIANGLE_UP, "triangle-up"},
                                           {NoteHeadGroup::HEAD_TRIANGLE_DOWN, "triangle-down"},
                                           {NoteHeadGroup::HEAD_SLASHED1, "slashed1"},
                                           {NoteHeadGroup::HEAD_SLASHED2, "slashed2"},
                                           {NoteHeadGroup::HEAD_DIAMOND, "diamond"},
                                           {NoteHeadGroup::HEAD_DIAMOND_OLD, "diamond-old"},
                                           {NoteHeadGroup::HEAD_CIRCLED, "circled"},
                                           {NoteHeadGroup::HEAD_CIRCLED_LARGE, "circled-large"},
                                           {NoteHeadGroup::HEAD_LARGE_ARROW, "large-arrow"},
                                           {NoteHeadGroup::HEAD_BREVIS_ALT, "altbrevis"},

                                           {NoteHeadGroup::HEAD_SLASH, "slash"},
                                           {NoteHeadGroup::HEAD_LARGE_DIAMOND, "large-diamond"},

                                           {NoteHeadGroup::HEAD_HEAVY_CROSS, "heavy-cross"},
                                           {NoteHeadGroup::HEAD_HEAVY_CROSS_HAT, "heavy-cross-hat"},

                                           // shape notes
                                           {NoteHeadGroup::HEAD_SOL, "sol"},
                                           {NoteHeadGroup::HEAD_LA, "la"},
                                           {NoteHeadGroup::HEAD_FA, "fa"},
                                           {NoteHeadGroup::HEAD_MI, "mi"},
                                           {NoteHeadGroup::HEAD_DO, "do"},
                                           {NoteHeadGroup::HEAD_RE, "re"},
                                           {NoteHeadGroup::HEAD_TI, "ti"},

                                           // not exposed
                                           {NoteHeadGroup::HEAD_DO_WALKER, "do-walker"},
                                           {NoteHeadGroup::HEAD_RE_WALKER, "re-walker"},
                                           {NoteHeadGroup::HEAD_TI_WALKER, "ti-walker"},
                                           {NoteHeadGroup::HEAD_DO_FUNK, "do-funk"},
                                           {NoteHeadGroup::HEAD_RE_FUNK, "re-funk"},
                                           {NoteHeadGroup::HEAD_TI_FUNK, "ti-funk"},

                                           // note name
                                           {NoteHeadGroup::HEAD_DO_NAME, "do-name"},
                                           {NoteHeadGroup::HEAD_DI_NAME, "di-name"},
                                           {NoteHeadGroup::HEAD_RA_NAME, "ra-name"},
                                           {NoteHeadGroup::HEAD_RE_NAME, "re-name"},
                                           {NoteHeadGroup::HEAD_RI_NAME, "ri-name"},
                                           {NoteHeadGroup::HEAD_ME_NAME, "me-name"},
                                           {NoteHeadGroup::HEAD_MI_NAME, "mi-name"},
                                           {NoteHeadGroup::HEAD_FA_NAME, "fa-name"},
                                           {NoteHeadGroup::HEAD_FI_NAME, "fi-name"},
                                           {NoteHeadGroup::HEAD_SE_NAME, "se-name"},
                                           {NoteHeadGroup::HEAD_SOL_NAME, "sol-name"},
                                           {NoteHeadGroup::HEAD_LE_NAME, "le-name"},
                                           {NoteHeadGroup::HEAD_LA_NAME, "la-name"},
                                           {NoteHeadGroup::HEAD_LI_NAME, "li-name"},
                                           {NoteHeadGroup::HEAD_TE_NAME, "te-name"},
                                           {NoteHeadGroup::HEAD_TI_NAME, "ti-name"},
                                           {NoteHeadGroup::HEAD_SI_NAME, "si-name"},

                                           {NoteHeadGroup::HEAD_A_SHARP, "a-sharp-name"},
                                           {NoteHeadGroup::HEAD_A, "a-name"},
                                           {NoteHeadGroup::HEAD_A_FLAT, "a-flat-name"},
                                           {NoteHeadGroup::HEAD_B_SHARP, "b-sharp-name"},
                                           {NoteHeadGroup::HEAD_B, "b-name"},
                                           {NoteHeadGroup::HEAD_B_FLAT, "b-flat-name"},
                                           {NoteHeadGroup::HEAD_C_SHARP, "c-sharp-name"},
                                           {NoteHeadGroup::HEAD_C, "c-name"},
                                           {NoteHeadGroup::HEAD_C_FLAT, "c-flat-name"},
                                           {NoteHeadGroup::HEAD_D_SHARP, "d-sharp-name"},
                                           {NoteHeadGroup::HEAD_D, "d-name"},
                                           {NoteHeadGroup::HEAD_D_FLAT, "d-flat-name"},
                                           {NoteHeadGroup::HEAD_E_SHARP, "e-sharp-name"},
                                           {NoteHeadGroup::HEAD_E, "e-name"},
                                           {NoteHeadGroup::HEAD_E_FLAT, "e-flat-name"},
                                           {NoteHeadGroup::HEAD_F_SHARP, "f-sharp-name"},
                                           {NoteHeadGroup::HEAD_F, "f-name"},
                                           {NoteHeadGroup::HEAD_F_FLAT, "f-flat-name"},
                                           {NoteHeadGroup::HEAD_G_SHARP, "g-sharp-name"},
                                           {NoteHeadGroup::HEAD_G, "g-name"},
                                           {NoteHeadGroup::HEAD_G_FLAT, "g-flat-name"},
                                           {NoteHeadGroup::HEAD_H, "h-name"},
                                           {NoteHeadGroup::HEAD_H_SHARP, "h-sharp-name"},

                                           // Swiss rudiments
                                           {NoteHeadGroup::HEAD_SWISS_RUDIMENTS_FLAM, "swiss-rudiments-flam"},
                                           {NoteHeadGroup::HEAD_SWISS_RUDIMENTS_DOUBLE, "swiss-rudiments-double"},

                                           {NoteHeadGroup::HEAD_CUSTOM, "custom"}});

loia::StrView TConv::to_xml(NoteHeadGroup v) { return find_xml_tag_by_type<NoteHeadGroup>(::notehead_groups, v); }

template <>
loia::Optional<NoteHeadGroup> TConv::try_from_xml<NoteHeadGroup>(loia::StrView tag) {
    return try_find_type_by_xml_tag<NoteHeadGroup>(::notehead_groups, tag);
}

NoteHeadGroup TConv::from_xml(loia::StrView tag, NoteHeadGroup def) {
    auto it = loia::find_if(::notehead_groups.begin(), ::notehead_groups.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::notehead_groups.end()) {
        return it->type;
    }

    // compatibility
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        return static_cast<NoteHeadGroup>(*v);
    }

    return def;
}

// table must be in sync with enum ClefType in types.h
static constexpr auto clef_types = to_loia_array<XmlItem<ClefType>>({
    {ClefType::G, "G"},
    {ClefType::G15_MB, "G15mb"},
    {ClefType::G8_VB, "G8vb"},
    {ClefType::G8_VA, "G8va"},
    {ClefType::G15_MA, "G15ma"},
    {ClefType::G8_VB_O, "G8vbo"},
    {ClefType::G8_VB_P, "G8vbp"},
    {ClefType::G_1, "G1"},
    {ClefType::C1, "C1"},
    {ClefType::C2, "C2"},
    {ClefType::C3, "C3"},
    {ClefType::C4, "C4"},
    {ClefType::C5, "C5"},
    {ClefType::C_19C, "C_19C"},
    {ClefType::C1_F18C, "C1_F18C"},
    {ClefType::C3_F18C, "C3_F18C"},
    {ClefType::C4_F18C, "C4_F18C"},
    {ClefType::C1_F20C, "C1_F20C"},
    {ClefType::C3_F20C, "C3_F20C"},
    {ClefType::C4_F20C, "C4_F20C"},
    {ClefType::F, "F"},
    {ClefType::F15_MB, "F15mb"},
    {ClefType::F8_VB, "F8vb"},
    {ClefType::F_8VA, "F8va"},
    {ClefType::F_15MA, "F15ma"},
    {ClefType::F_B, "F3"},
    {ClefType::F_C, "F5"},
    {ClefType::F_F18C, "F_F18C"},
    {ClefType::F_19C, "F_19C"},

    {ClefType::PERC, "PERC"},
    {ClefType::PERC2, "PERC2"},

    {ClefType::TAB, "TAB"},
    {ClefType::TAB4, "TAB4"},
    {ClefType::TAB_SERIF, "TAB2"},
    {ClefType::TAB4_SERIF, "TAB4_SERIF"},

    {ClefType::C4_8VB, "C4_8VB"},
    {ClefType::G8_VB_C, "G8vbc"},
});

loia::StrView TConv::to_xml(ClefType v) { return find_xml_tag_by_type<ClefType>(::clef_types, v); }

template <>
loia::Optional<ClefType> TConv::try_from_xml<ClefType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<ClefType>(::clef_types, tag);
}

ClefType TConv::from_xml(loia::StrView tag, ClefType def) {
    auto it = loia::find_if(::clef_types.begin(), ::clef_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::clef_types.end()) {
        return it->type;
    }

    // compatibility
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        return static_cast<ClefType>(*v);
    }

    return def;
}

struct DynamicItem {
    DynamicType type;
    loia::StrView xml;
    SymId sym_id;
};

static constexpr auto dynamic_types = to_loia_array<DynamicItem>({
    {DynamicType::OTHER, "other-dynamics", SymId::NO_SYM},
    {DynamicType::PPPPPP, "pppppp", SymId::DYNAMIC_PPPPPP},
    {DynamicType::PPPPP, "ppppp", SymId::DYNAMIC_PPPPP},
    {DynamicType::PPPP, "pppp", SymId::DYNAMIC_PPPP},
    {DynamicType::PPP, "ppp", SymId::DYNAMIC_PPP},
    {DynamicType::PP, "pp", SymId::DYNAMIC_PP},
    {DynamicType::P, "p", SymId::DYNAMIC_PIANO},

    {DynamicType::MP, "mp", SymId::DYNAMIC_MP},
    {DynamicType::MF, "mf", SymId::DYNAMIC_MF},

    {DynamicType::F, "f", SymId::DYNAMIC_FORTE},
    {DynamicType::FF, "ff", SymId::DYNAMIC_FF},
    {DynamicType::FFF, "fff", SymId::DYNAMIC_FFF},
    {DynamicType::FFFF, "ffff", SymId::DYNAMIC_FFFF},
    {DynamicType::FFFFF, "fffff", SymId::DYNAMIC_FFFFF},
    {DynamicType::FFFFFF, "ffffff", SymId::DYNAMIC_FFFFFF},

    {DynamicType::FP, "fp", SymId::DYNAMIC_FORTE_PIANO},
    {DynamicType::PF, "pf", SymId::NO_SYM},

    {DynamicType::SF, "sf", SymId::DYNAMIC_SFORZANDO1},
    {DynamicType::SFZ, "sfz", SymId::DYNAMIC_SFORZATO},
    {DynamicType::SFF, "sff", SymId::NO_SYM},
    {DynamicType::SFFZ, "sffz", SymId::DYNAMIC_SFORZATO_FF},
    {DynamicType::SFFF, "sfff", SymId::NO_SYM},
    {DynamicType::SFFFZ, "sfffz", SymId::NO_SYM},
    {DynamicType::SFP, "sfp", SymId::DYNAMIC_SFORZANDO_PIANO},
    {DynamicType::SFPP, "sfpp", SymId::DYNAMIC_SFORZANDO_PIANISSIMO},

    {DynamicType::RFZ, "rfz", SymId::DYNAMIC_RINFORZANDO2},
    {DynamicType::RF, "rf", SymId::DYNAMIC_RINFORZANDO1},
    {DynamicType::FZ, "fz", SymId::DYNAMIC_FORZANDO},
    {DynamicType::M, "m", SymId::DYNAMIC_MEZZO},
    {DynamicType::R, "r", SymId::DYNAMIC_RINFORZANDO},
    {DynamicType::S, "s", SymId::DYNAMIC_SFORZANDO},
    {DynamicType::Z, "z", SymId::DYNAMIC_Z},
    {DynamicType::N, "n", SymId::DYNAMIC_NIENTE},
});

SymId TConv::sym_id(DynamicType v) {
    auto it = loia::find_if(::dynamic_types.begin(), ::dynamic_types.end(), [v](const DynamicItem &i) { return i.type == v; });

    IF_ASSERT_FAILED(it != ::dynamic_types.end()) { return SymId::NO_SYM; }
    return it->sym_id;
}

DynamicType TConv::dynamic_type(SymId v) {
    auto it = loia::find_if(::dynamic_types.begin(), ::dynamic_types.end(), [v](const DynamicItem &i) { return i.sym_id == v; });

    IF_ASSERT_FAILED(it != ::dynamic_types.end()) { return DynamicType::OTHER; }
    return it->type;
}

DynamicType TConv::dynamic_type(loia::StrView tag) {
    static const auto dynamic_str_map = [] {
        using Map = loia::HashMap<loia::StrView, DynamicType>;
        const Map::value_type entries[] = {
            {"<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</"
             "sym><sym>dynamicPiano</sym>",
             DynamicType::PPPPPP},
            {
                "<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>",
                DynamicType::PPPPP,
            },
            {"<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>", DynamicType::PPPP},
            {"<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>", DynamicType::PPP},
            {"<sym>dynamicPiano</sym><sym>dynamicPiano</sym>", DynamicType::PP},
            {"<sym>dynamicPiano</sym>", DynamicType::P},

            {"<sym>dynamicMezzo</sym><sym>dynamicPiano</sym>", DynamicType::MP},
            {"<sym>dynamicMezzo</sym><sym>dynamicForte</sym>", DynamicType::MF},

            {"<sym>dynamicForte</sym>", DynamicType::F},
            {"<sym>dynamicForte</sym><sym>dynamicForte</sym>", DynamicType::FF},
            {"<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>", DynamicType::FFF},
            {"<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>", DynamicType::FFFF},
            {"<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>",
             DynamicType::FFFFF},
            {"<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</"
             "sym><sym>dynamicForte</sym>",
             DynamicType::FFFFFF},

            {"<sym>dynamicForte</sym><sym>dynamicPiano</sym>", DynamicType::FP},
            {"<sym>dynamicPiano</sym><sym>dynamicForte</sym>", DynamicType::PF},

            {"<sym>dynamicSforzando</sym><sym>dynamicForte</sym>", DynamicType::SF},
            {"<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>", DynamicType::SFZ},
            {"<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>", DynamicType::SFF},
            {"<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>", DynamicType::SFFZ},
            {"<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym>", DynamicType::SFP},
            {"<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>", DynamicType::SFPP},

            {"<sym>dynamicRinforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>", DynamicType::RFZ},
            {"<sym>dynamicRinforzando</sym><sym>dynamicForte</sym>", DynamicType::RF},
            {"<sym>dynamicForte</sym><sym>dynamicZ</sym>", DynamicType::FZ},

            {"<sym>dynamicMezzo</sym>", DynamicType::M},
            {"<sym>dynamicRinforzando</sym>", DynamicType::R},
            {"<sym>dynamicSforzando</sym>", DynamicType::S},
            {"<sym>dynamicZ</sym>", DynamicType::Z},
            {"<sym>dynamicNiente</sym>", DynamicType::N},
        };
        return Map::from_span(entries);
    }();

    auto search = dynamic_str_map.find(tag);
    if (search != dynamic_str_map.end()) {
        return search->second;
    }

    return DynamicType::OTHER;
}

bool TConv::dynamic_valid(loia::StrView tag) {
    auto it = loia::find_if(::dynamic_types.begin(), ::dynamic_types.end(), [tag](const DynamicItem &i) { return i.xml == tag; });

    if (it != ::dynamic_types.end()) {
        return true;
    }
    return false;
}

loia::StrView TConv::to_xml(DynamicType v) {
    auto it = loia::find_if(::dynamic_types.begin(), ::dynamic_types.end(), [v](const DynamicItem &i) { return i.type == v; });

    IF_ASSERT_FAILED(it != ::dynamic_types.end()) {
        static loia::StrView dummy;
        return dummy;
    }
    return it->xml;
}

template <>
loia::Optional<DynamicType> TConv::try_from_xml<DynamicType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<DynamicType>(::dynamic_types, tag);
}

DynamicType TConv::from_xml(loia::StrView tag, DynamicType def) { return try_from_xml<DynamicType>(tag).value_or(def); }

static constexpr auto dynamic_speeds = to_loia_array<XmlItem<DynamicSpeed>>({
    {DynamicSpeed::NORMAL, "normal"},
    {DynamicSpeed::SLOW, "slow"},
    {DynamicSpeed::FAST, "fast"},
});

loia::StrView TConv::to_xml(DynamicSpeed v) { return find_xml_tag_by_type<DynamicSpeed>(::dynamic_speeds, v); }

template <>
loia::Optional<DynamicSpeed> TConv::try_from_xml<DynamicSpeed>(loia::StrView tag) {
    return try_find_type_by_xml_tag<DynamicSpeed>(::dynamic_speeds, tag);
}

DynamicSpeed TConv::from_xml(loia::StrView tag, DynamicSpeed def) { return try_from_xml<DynamicSpeed>(tag).value_or(def); }

loia::String TConv::to_xml(HookType v) { return engrave::base::text_ops::number(static_cast<int>(v)); }

template <>
loia::Optional<HookType> TConv::try_from_xml<HookType>(loia::StrView tag) {
    const auto v = engrave::base::text_ops::parse_int<int>(tag);
    if (!v || *v < static_cast<int>(HookType::NONE) || *v > static_cast<int>(HookType::ROSETTE)) return loia::nullopt;
    const auto parsed = static_cast<HookType>(*v);
    return to_xml(parsed) == tag ? loia::Optional<HookType>(parsed) : loia::nullopt;
}

HookType TConv::from_xml(loia::StrView tag, HookType def) {
    if (auto found = try_from_xml<HookType>(tag)) return *found;
    const auto v = engrave::base::text_ops::parse_int<int>(tag);
    return v ? HookType(*v) : def;
}

static constexpr auto line_types = to_loia_array<XmlItem<LineType>>({
    {LineType::SOLID, "solid"},
    {LineType::DASHED, "dashed"},
    {LineType::DOTTED, "dotted"},
});

loia::StrView TConv::to_xml(LineType v) { return find_xml_tag_by_type(::line_types, v); }

template <>
loia::Optional<LineType> TConv::try_from_xml<LineType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<LineType>(::line_types, tag);
}

LineType TConv::from_xml(loia::StrView tag, LineType def) {
    // Pre-4.0 files
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        PenStyle pen_style = static_cast<PenStyle>(*v);
        switch (pen_style) {
            case PenStyle::NO_PEN: return def;
            case PenStyle::SOLID_LINE: return LineType::SOLID;
            case PenStyle::DASH_LINE:
            case PenStyle::DASH_DOT_LINE:
            case PenStyle::CUSTOM_DASH_LINE: return LineType::DASHED;
            case PenStyle::DOT_LINE:
            case PenStyle::DASH_DOT_DOT_LINE: return LineType::DOTTED;
        }
    }

    return try_from_xml<LineType>(tag).value_or(def);
}

static constexpr auto key_modes = to_loia_array<XmlItem<KeyMode>>({
    {KeyMode::UNKNOWN, "unknown"},
    {KeyMode::NONE, "none"},
    {KeyMode::MAJOR, "major"},
    {KeyMode::MINOR, "minor"},
    {KeyMode::DORIAN, "dorian"},
    {KeyMode::PHRYGIAN, "phrygian"},
    {KeyMode::LYDIAN, "lydian"},
    {KeyMode::MIXOLYDIAN, "mixolydian"},
    {KeyMode::AEOLIAN, "aeolian"},
    {KeyMode::IONIAN, "ionian"},
    {KeyMode::LOCRIAN, "locrian"},
});

loia::StrView TConv::to_xml(KeyMode v) { return find_xml_tag_by_type<KeyMode>(::key_modes, v); }

template <>
loia::Optional<KeyMode> TConv::try_from_xml<KeyMode>(loia::StrView tag) {
    return try_find_type_by_xml_tag<KeyMode>(::key_modes, tag);
}

KeyMode TConv::from_xml(loia::StrView tag, KeyMode def) { return try_from_xml<KeyMode>(tag).value_or(def); }

static constexpr auto jianpu_numberings = to_loia_array<XmlItem<JianpuNumbering>>({
    {JianpuNumbering::FOLLOW_SCORE_KEY, "followScoreKey"},
    {JianpuNumbering::CUSTOM, "custom"},
});

loia::StrView TConv::to_xml(JianpuNumbering v) { return find_xml_tag_by_type(::jianpu_numberings, v); }

template <>
loia::Optional<JianpuNumbering> TConv::try_from_xml<JianpuNumbering>(loia::StrView tag) {
    return try_find_type_by_xml_tag<JianpuNumbering>(::jianpu_numberings, tag);
}

JianpuNumbering TConv::from_xml(loia::StrView tag, JianpuNumbering def) { return try_from_xml<JianpuNumbering>(tag).value_or(def); }

static constexpr auto keys = to_loia_array<XmlItem<Key>>({
    {Key::INVALID, "invalid"},
    {Key::C_B, "Cb"},
    {Key::G_B, "Gb"},
    {Key::D_B, "Db"},
    {Key::A_B, "Ab"},
    {Key::E_B, "Eb"},
    {Key::B_B, "Bb"},
    {Key::F, "F"},
    {Key::C, "C"},
    {Key::G, "G"},
    {Key::D, "D"},
    {Key::A, "A"},
    {Key::E, "E"},
    {Key::B, "B"},
    {Key::F_S, "F#"},
    {Key::C_S, "C#"},
});

loia::StrView TConv::to_xml(Key v) { return find_xml_tag_by_type(::keys, v); }

template <>
loia::Optional<Key> TConv::try_from_xml<Key>(loia::StrView tag) {
    return try_find_type_by_xml_tag<Key>(::keys, tag);
}

Key TConv::from_xml(loia::StrView tag, Key def) { return try_from_xml<Key>(tag).value_or(def); }

static constexpr auto textstyle_types = to_loia_array<XmlItem<TextStyleType>>({
    {TextStyleType::DEFAULT, "default"},
    {TextStyleType::TITLE, "title"},
    {TextStyleType::SUBTITLE, "subtitle"},
    {TextStyleType::COMPOSER, "composer"},
    {TextStyleType::LYRICIST, "poet"},
    {TextStyleType::TRANSLATOR, "translator"},
    {TextStyleType::FRAME, "frame"},
    {TextStyleType::INSTRUMENT_EXCERPT, "instrument_excerpt"},
    {TextStyleType::INSTRUMENT_LONG, "instrument_long"},
    {TextStyleType::INSTRUMENT_SHORT, "instrument_short"},
    {TextStyleType::INSTRUMENT_CHANGE, "instrument_change"},
    {TextStyleType::GROUP_BRACKET, "group_bracket"},
    {TextStyleType::HEADER, "header"},
    {TextStyleType::FOOTER, "footer"},
    {TextStyleType::COPYRIGHT, "copyright"},
    {TextStyleType::PAGE_NUMBER, "page_number"},

    {TextStyleType::MEASURE_NUMBER, "measure_number"},
    {TextStyleType::MEASURE_NUMBER_ALTERNATE, "measure_number_alternate"},
    {TextStyleType::MMREST_RANGE, "mmrest_range"},

    {TextStyleType::TEMPO, "tempo"},
    {TextStyleType::TEMPO_CHANGE, "tempo change"},
    {TextStyleType::METRONOME, "metronome"},
    {TextStyleType::REPEAT_PLAY_COUNT, "repeat_play_count"},
    {TextStyleType::REPEAT_LEFT, "repeat_left"},
    {TextStyleType::REPEAT_RIGHT, "repeat_right"},
    {TextStyleType::REHEARSAL_MARK, "rehearsal_mark"},
    {TextStyleType::SYSTEM, "system"},

    {TextStyleType::STAFF, "staff"},
    {TextStyleType::STAVE_SHARING, "stave_sharing"},
    {TextStyleType::EXPRESSION, "expression"},
    {TextStyleType::DYNAMICS, "dynamics"},
    {TextStyleType::HAIRPIN, "hairpin"},
    {TextStyleType::LYRICS_ODD, "lyrics_odd"},
    {TextStyleType::LYRICS_EVEN, "lyrics_even"},
    {TextStyleType::HARMONY_A, "harmony_a"},
    {TextStyleType::HARMONY_B, "harmony_b"},
    {TextStyleType::HARMONY_ROMAN, "harmony_roman"},
    {TextStyleType::HARMONY_NASHVILLE, "harmony_nashville"},

    {TextStyleType::TUPLET, "tuplet"},
    {TextStyleType::STICKING, "sticking"},
    {TextStyleType::FINGERING, "fingering"},
    {TextStyleType::TAB_FRET_NUMBER, "tab_fret_number"},
    {TextStyleType::LH_GUITAR_FINGERING, "guitar_fingering_lh"},
    {TextStyleType::RH_GUITAR_FINGERING, "guitar_fingering_rh"},
    {TextStyleType::HAMMER_ON_PULL_OFF, "hammer_on_pull_off"},
    {TextStyleType::STRING_NUMBER, "string_number"},
    {TextStyleType::STRING_TUNINGS, "string_tunings"},
    {TextStyleType::FRET_DIAGRAM_FINGERING, "fret_diagram_fingering"},
    {TextStyleType::FRET_DIAGRAM_FRET_NUMBER, "fret_diagram_fret_number"},
    {TextStyleType::HARP_PEDAL_DIAGRAM, "harp_pedal_diagram"},
    {TextStyleType::HARP_PEDAL_TEXT_DIAGRAM, "harp_pedal_text_diagram"},
    {TextStyleType::ARTICULATION, "articulation"},
    {TextStyleType::JIANPU_NUMBER, "jianpu_number"},

    {TextStyleType::TEXTLINE, "textline"},
    {TextStyleType::SYSTEM_TEXTLINE, "system_textline"},
    {TextStyleType::NOTELINE, "noteline"},
    {TextStyleType::VOLTA, "volta"},
    {TextStyleType::OTTAVA, "ottava"},
    {TextStyleType::GLISSANDO, "glissando"},
    {TextStyleType::PEDAL, "pedal"},
    {TextStyleType::BEND, "bend"},
    {TextStyleType::LET_RING, "let_ring"},
    {TextStyleType::WHAMMY_BAR, "whammy_bar"},
    {TextStyleType::PALM_MUTE, "palm_mute"},

    {TextStyleType::USER1, "user_1"},
    {TextStyleType::USER2, "user_2"},
    {TextStyleType::USER3, "user_3"},
    {TextStyleType::USER4, "user_4"},
    {TextStyleType::USER5, "user_5"},
    {TextStyleType::USER6, "user_6"},
    {TextStyleType::USER7, "user_7"},
    {TextStyleType::USER8, "user_8"},
    {TextStyleType::USER9, "user_9"},
    {TextStyleType::USER10, "user_10"},
    {TextStyleType::USER11, "user_11"},
    {TextStyleType::USER12, "user_12"},
});

loia::StrView TConv::to_xml(TextStyleType v) { return find_xml_tag_by_type<TextStyleType>(::textstyle_types, v); }

template <>
loia::Optional<TextStyleType> TConv::try_from_xml<TextStyleType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<TextStyleType>(::textstyle_types, tag);
}

TextStyleType TConv::from_xml(loia::StrView tag, TextStyleType def) {
    auto it = loia::find_if(::textstyle_types.begin(), ::textstyle_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::textstyle_types.end()) {
        return it->type;
    }

    // compatibility

    static const auto old_tst_tags = [] {
        using Map = loia::HashMap<loia::StrView, TextStyleType>;
        const Map::value_type entries[] = {
            {"Default", TextStyleType::DEFAULT},
            {"Title", TextStyleType::TITLE},
            {"Subtitle", TextStyleType::SUBTITLE},
            {"Composer", TextStyleType::COMPOSER},
            {"Lyricist", TextStyleType::LYRICIST},
            {"Translator", TextStyleType::TRANSLATOR},
            {"Frame", TextStyleType::FRAME},
            {"Instrument Name (Part)", TextStyleType::INSTRUMENT_EXCERPT},
            {"Instrument Name (Long)", TextStyleType::INSTRUMENT_LONG},
            {"Instrument Name (Short)", TextStyleType::INSTRUMENT_SHORT},
            {"Instrument Change", TextStyleType::INSTRUMENT_CHANGE},
            {"Header", TextStyleType::HEADER},
            {"Footer", TextStyleType::FOOTER},
            {"Copyright", TextStyleType::COPYRIGHT},
            {"Page Number", TextStyleType::PAGE_NUMBER},

            {"Measure Number", TextStyleType::MEASURE_NUMBER},
            {"Multimeasure Rest Range", TextStyleType::MMREST_RANGE},

            {"Tempo", TextStyleType::TEMPO},
            {"Metronome", TextStyleType::METRONOME},
            {"Repeat Text Left", TextStyleType::REPEAT_LEFT},
            {"Repeat Text Right", TextStyleType::REPEAT_RIGHT},
            {"Rehearsal Mark", TextStyleType::REHEARSAL_MARK},
            {"System", TextStyleType::SYSTEM},

            {"Staff", TextStyleType::STAFF},
            {"Expression", TextStyleType::EXPRESSION},
            {"Dynamics", TextStyleType::DYNAMICS},
            {"Hairpin", TextStyleType::HAIRPIN},
            {"Lyrics Odd Lines", TextStyleType::LYRICS_ODD},
            {"Lyrics Even Lines", TextStyleType::LYRICS_EVEN},
            {"Chord Symbol", TextStyleType::HARMONY_A},
            {"Chord Symbol (Alternate)", TextStyleType::HARMONY_B},
            {"Roman Numeral Analysis", TextStyleType::HARMONY_ROMAN},
            {"Nashville Number", TextStyleType::HARMONY_NASHVILLE},

            {"Tuplet", TextStyleType::TUPLET},
            {"Sticking", TextStyleType::STICKING},
            {"Fingering", TextStyleType::FINGERING},
            {"LH Guitar Fingering", TextStyleType::LH_GUITAR_FINGERING},
            {"RH Guitar Fingering", TextStyleType::RH_GUITAR_FINGERING},
            {"String Number", TextStyleType::STRING_NUMBER},

            {"Text Line", TextStyleType::TEXTLINE},
            {"Note-anchored Line", TextStyleType::NOTELINE},
            {"Volta", TextStyleType::VOLTA},
            {"Ottava", TextStyleType::OTTAVA},
            {"Glissando", TextStyleType::GLISSANDO},
            {"Pedal", TextStyleType::PEDAL},
            {"Bend", TextStyleType::BEND},
            {"Let Ring", TextStyleType::LET_RING},
            {"Palm Mute", TextStyleType::PALM_MUTE},

            {"User-1", TextStyleType::USER1},
            {"User-2", TextStyleType::USER2},
            {"User-3", TextStyleType::USER3},
            {"User-4", TextStyleType::USER4},
            {"User-5", TextStyleType::USER5},
            {"User-6", TextStyleType::USER6},
            {"User-7", TextStyleType::USER7},
            {"User-8", TextStyleType::USER8},
            {"User-9", TextStyleType::USER9},
            {"User-10", TextStyleType::USER10},
            {"User-11", TextStyleType::USER11},
            {"User-12", TextStyleType::USER12},

            {"Technique", TextStyleType::EXPRESSION},

            {"12", TextStyleType::DYNAMICS},
            {"26", TextStyleType::STAFF},
        };
        return Map::from_span(entries);
    }();

    auto old = old_tst_tags.find(tag);
    if (old != old_tst_tags.end()) {
        return old->second;
    }

    LOGE() << "not found type for tag: " << tag;
    UNREACHABLE;
    return def;
}

static constexpr auto change_methods = to_loia_array<XmlItem<ChangeMethod>>({
    {ChangeMethod::NORMAL, "normal"},
    {ChangeMethod::EASE_IN, "ease-in"},
    {ChangeMethod::EASE_OUT, "ease-out"},
    {ChangeMethod::EASE_IN_OUT, "ease-in-out"},
    {ChangeMethod::EXPONENTIAL, "exponential"},
});

static double easing_factor(const double x, const ChangeMethod method) {
    switch (method) {
        case ChangeMethod::NORMAL: return x;
        case ChangeMethod::EASE_IN: return 1 - loia::sqrt(1 - loia::pow(x, 2));
        case ChangeMethod::EASE_OUT: return loia::sqrt(1 - loia::pow(x - 1, 2));
        case ChangeMethod::EASE_IN_OUT:
            if (x < 0.5) {
                return (1.0 - loia::sqrt(1 - loia::pow(2 * x, 2))) / 2;
            } else {
                return (loia::sqrt(1.0 - loia::pow(-2 * x + 2, 2)) + 1) / 2;
            }
        case ChangeMethod::EXPONENTIAL:
            if (engrave::base::real_is_equal(x, 1.0)) {
                return x;
            } else {
                return 1.0 - loia::pow(2, -10 * x);
            }
    }

    return 1.0;
}

template <typename T>
static loia::FlatMap<int /*tickPosition*/, T> build_eased_value_curve(const int ticks_duration, const int steps_count, const T amplitude,
                                                                      const ChangeMethod method) {
    if (steps_count <= 0) {
        return {};
    }

    loia::FlatMap<int, T> result;

    double duration_step = static_cast<double>(ticks_duration) / static_cast<double>(steps_count);

    for (int i = 0; i <= steps_count; ++i) {
        result.emplace(i * duration_step, easing_factor(static_cast<double>(i) / static_cast<double>(steps_count), method) * amplitude);
    }

    return result;
}

loia::FlatMap<int, int> TConv::easing_value_curve(const int ticks_duration, const int steps_count, const int amplitude,
                                                  const ChangeMethod method) {
    return build_eased_value_curve(ticks_duration, steps_count, amplitude, method);
}

loia::FlatMap<int, double> TConv::easing_value_curve(const int ticks_duration, const int steps_count, const double amplitude,
                                                     const ChangeMethod method) {
    return build_eased_value_curve(ticks_duration, steps_count, amplitude, method);
}

loia::StrView TConv::to_xml(ChangeMethod v) { return find_xml_tag_by_type<ChangeMethod>(::change_methods, v); }

template <>
loia::Optional<ChangeMethod> TConv::try_from_xml<ChangeMethod>(loia::StrView tag) {
    return try_find_type_by_xml_tag<ChangeMethod>(::change_methods, tag);
}

ChangeMethod TConv::from_xml(loia::StrView tag, ChangeMethod def) { return try_from_xml<ChangeMethod>(tag).value_or(def); }

loia::String TConv::to_xml(const PitchValue &v) {
    return engrave::base::text_ops::arg("point time=\"%1\" pitch=\"%2\" vibrato=\"%3\"", v.time, v.pitch, v.vibrato);
}

loia::String TConv::to_xml(AccidentalRole v) { return engrave::base::text_ops::number(static_cast<int>(v)); }

template <>
loia::Optional<AccidentalRole> TConv::try_from_xml<AccidentalRole>(loia::StrView tag) {
    const auto r = engrave::base::text_ops::parse_int<int>(tag);
    if (!r || *r < static_cast<int>(AccidentalRole::AUTO) || *r > static_cast<int>(AccidentalRole::USER)) return loia::nullopt;
    const auto parsed = static_cast<AccidentalRole>(*r);
    return to_xml(parsed) == tag ? loia::Optional<AccidentalRole>(parsed) : loia::nullopt;
}

AccidentalRole TConv::from_xml(loia::StrView tag, AccidentalRole def) {
    if (auto found = try_from_xml<AccidentalRole>(tag)) return *found;
    const auto r = engrave::base::text_ops::parse_int<int>(tag);
    return r ? static_cast<AccidentalRole>(*r) : def;
}

static constexpr auto guitar_bend_types = to_loia_array<XmlItem<GuitarBendType>>({
    {GuitarBendType::BEND, "bend"},
    {GuitarBendType::PRE_BEND, "pre-bend"},
    {GuitarBendType::GRACE_NOTE_BEND, "grace-note-bend"},
    {GuitarBendType::SLIGHT_BEND, "slight-bend"},
    {GuitarBendType::DIVE, "dive"},
    {GuitarBendType::PRE_DIVE, "pre-dive"},
    {GuitarBendType::DIP, "dip"},
    {GuitarBendType::SCOOP, "scoop"},
});

loia::StrView TConv::to_xml(GuitarBendType v) { return find_xml_tag_by_type(::guitar_bend_types, v); }

template <>
loia::Optional<GuitarBendType> TConv::try_from_xml<GuitarBendType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<GuitarBendType>(::guitar_bend_types, tag);
}

GuitarBendType TConv::from_xml(loia::StrView tag, GuitarBendType def) { return try_from_xml<GuitarBendType>(tag).value_or(def); }

static constexpr auto note_case_types = to_loia_array<XmlItem<NoteCaseType>>({
    {NoteCaseType::AUTO, "auto"},
    {NoteCaseType::CAPITAL, "capital"},
    {NoteCaseType::LOWER, "lower"},
    {NoteCaseType::UPPER, "upper"},
});

loia::StrView TConv::to_xml(NoteCaseType v) { return find_xml_tag_by_type(::note_case_types, v); }

template <>
loia::Optional<NoteCaseType> TConv::try_from_xml<NoteCaseType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<NoteCaseType>(::note_case_types, tag);
}

NoteCaseType TConv::from_xml(loia::StrView tag, NoteCaseType def) { return try_from_xml<NoteCaseType>(tag).value_or(def); }

loia::String TConv::to_xml(BeatsPerSecond v, int precision) { return engrave::base::text_ops::number(v.val, precision); }

BeatsPerSecond TConv::from_xml(loia::StrView tag, BeatsPerSecond def) {
    const auto v = engrave::base::text_ops::parse_double(tag);
    return v ? BeatsPerSecond(*v) : def;
}

static constexpr auto duration_types = to_loia_array<XmlItem<DurationType>>({
    {DurationType::V_QUARTER, "quarter"},
    {DurationType::V_EIGHTH, "eighth"},
    {DurationType::V_1024TH, "1024th"},
    {DurationType::V_512TH, "512th"},
    {DurationType::V_256TH, "256th"},
    {DurationType::V_128TH, "128th"},
    {DurationType::V_64TH, "64th"},
    {DurationType::V_32ND, "32nd"},
    {DurationType::V_16TH, "16th"},
    {DurationType::V_HALF, "half"},
    {DurationType::V_WHOLE, "whole"},
    {DurationType::V_MEASURE, "measure"},
    {DurationType::V_BREVE, "breve"},
    {DurationType::V_LONG, "long"},
    {DurationType::V_ZERO, ""},
    {DurationType::V_INVALID, ""},
});

loia::StrView TConv::to_xml(DurationType v) { return find_xml_tag_by_type<DurationType>(::duration_types, v); }

template <>
loia::Optional<DurationType> TConv::try_from_xml<DurationType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<DurationType>(::duration_types, tag);
}

DurationType TConv::from_xml(loia::StrView tag, DurationType def) { return try_from_xml<DurationType>(tag).value_or(def); }

static constexpr auto play_tech_types = to_loia_array<LabeledItem<PlayingTechniqueType>>({
    {PlayingTechniqueType::UNDEFINED, "undefined", "Undefined"},
    {PlayingTechniqueType::NATURAL, "natural", "Normal"},
    {PlayingTechniqueType::PIZZICATO, "pizzicato", "Pizzicato"},
    {PlayingTechniqueType::OPEN, "open", "Open"},
    {PlayingTechniqueType::MUTE, "mute", "Mute"},
    {PlayingTechniqueType::TREMOLO, "tremolo", "Tremolo"},
    {PlayingTechniqueType::DETACHE, "detache", "Détaché"},
    {PlayingTechniqueType::MARTELE, "martele", "Martelé"},
    {PlayingTechniqueType::COL_LEGNO, "col_legno", "Col legno"},
    {PlayingTechniqueType::SUL_PONTICELLO, "sul_ponticello", "Sul ponticello"},
    {PlayingTechniqueType::SUL_TASTO, "sul_tasto", "Sul tasto"},
    {PlayingTechniqueType::VIBRATO, "vibrato", "Vibrato"},
    {PlayingTechniqueType::LEGATO, "legato", "Legato"},
    {PlayingTechniqueType::DISTORTION, "distortion", "Distortion"},
    {PlayingTechniqueType::OVERDRIVE, "overdrive", "Overdrive"},
    {PlayingTechniqueType::HARMONICS, "harmonics", "Harmonics"},
    {PlayingTechniqueType::JAZZ_TONE, "jazz_tone", "Jazz tone"},
    // Handbells
    {PlayingTechniqueType::HANDBELLS_SWING, "handbells_swing", "Swing"},
    {PlayingTechniqueType::HANDBELLS_SWING_UP, "handbells_swing_up", "Swing up"},
    {PlayingTechniqueType::HANDBELLS_SWING_DOWN, "handbells_swing_down", "Swing down"},
    {PlayingTechniqueType::HANDBELLS_ECHO1, "handbells_echo_1", "Echo"},
    {PlayingTechniqueType::HANDBELLS_ECHO2, "handbells_echo_2", "Echo"},
    {PlayingTechniqueType::HANDBELLS_DAMP, "handbells_damp", "Damp"},
    {PlayingTechniqueType::HANDBELLS_LV, "handbells_lv", "Let vibrate"},
    {PlayingTechniqueType::HANDBELLS_R, "handbells_r", "Ring"},
});

loia::StrView TConv::user_name(PlayingTechniqueType v) { return find_label_by_type(::play_tech_types, v); }

loia::StrView TConv::to_xml(PlayingTechniqueType v) { return find_xml_tag_by_type<PlayingTechniqueType>(::play_tech_types, v); }

template <>
loia::Optional<PlayingTechniqueType> TConv::try_from_xml<PlayingTechniqueType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<PlayingTechniqueType>(::play_tech_types, tag);
}

PlayingTechniqueType TConv::from_xml(loia::StrView tag, PlayingTechniqueType def) {
    return try_from_xml<PlayingTechniqueType>(tag).value_or(def);
}

static constexpr auto tempo_change_types = to_loia_array<XmlItem<GradualTempoChangeType>>({
    {GradualTempoChangeType::UNDEFINED, "undefined"},
    {GradualTempoChangeType::ACCELERANDO, "accelerando"},
    {GradualTempoChangeType::ALLARGANDO, "allargando"},
    {GradualTempoChangeType::CALANDO, "calando"},
    {GradualTempoChangeType::LENTANDO, "lentando"},
    {GradualTempoChangeType::MORENDO, "morendo"},
    {GradualTempoChangeType::PRECIPITANDO, "precipitando"},
    {GradualTempoChangeType::RALLENTANDO, "rallentando"},
    {GradualTempoChangeType::RITARDANDO, "ritardando"},
    {GradualTempoChangeType::SMORZANDO, "smorzando"},
    {GradualTempoChangeType::SOSTENUTO, "sostenuto"},
    {GradualTempoChangeType::STRINGENDO, "stringendo"},
});

loia::StrView TConv::to_xml(GradualTempoChangeType v) { return find_xml_tag_by_type<GradualTempoChangeType>(::tempo_change_types, v); }

template <>
loia::Optional<GradualTempoChangeType> TConv::try_from_xml<GradualTempoChangeType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<GradualTempoChangeType>(::tempo_change_types, tag);
}

GradualTempoChangeType TConv::from_xml(loia::StrView tag, GradualTempoChangeType def) {
    return try_from_xml<GradualTempoChangeType>(tag).value_or(def);
}

static constexpr auto ornamentstyle_types = to_loia_array<XmlItem<OrnamentStyle>>({
    {OrnamentStyle::BAROQUE, "baroque"},
    {OrnamentStyle::DEFAULT, "default"},
});

loia::StrView TConv::to_xml(OrnamentStyle v) { return find_xml_tag_by_type<OrnamentStyle>(::ornamentstyle_types, v); }

template <>
loia::Optional<OrnamentStyle> TConv::try_from_xml<OrnamentStyle>(loia::StrView tag) {
    return try_find_type_by_xml_tag<OrnamentStyle>(::ornamentstyle_types, tag);
}

OrnamentStyle TConv::from_xml(loia::StrView tag, OrnamentStyle def) { return try_from_xml<OrnamentStyle>(tag).value_or(def); }

static constexpr auto placementv_types = to_loia_array<XmlItem<PlacementV>>({
    {PlacementV::ABOVE, "above"},
    {PlacementV::BELOW, "below"},
});

loia::StrView TConv::to_xml(PlacementV v) { return find_xml_tag_by_type<PlacementV>(::placementv_types, v); }

template <>
loia::Optional<PlacementV> TConv::try_from_xml<PlacementV>(loia::StrView tag) {
    return try_find_type_by_xml_tag<PlacementV>(::placementv_types, tag);
}

PlacementV TConv::from_xml(loia::StrView tag, PlacementV def) { return try_from_xml<PlacementV>(tag).value_or(def); }

static constexpr auto placementh_types = to_loia_array<XmlItem<PlacementH>>({
    {PlacementH::LEFT, "left"},
    {PlacementH::RIGHT, "center"},
    {PlacementH::CENTER, "right"},
});

loia::StrView TConv::to_xml(PlacementH v) { return find_xml_tag_by_type<PlacementH>(::placementh_types, v); }

template <>
loia::Optional<PlacementH> TConv::try_from_xml<PlacementH>(loia::StrView tag) {
    return try_find_type_by_xml_tag<PlacementH>(::placementh_types, tag);
}

PlacementH TConv::from_xml(loia::StrView tag, PlacementH def) { return try_from_xml<PlacementH>(tag).value_or(def); }

static constexpr auto textplace_types = to_loia_array<XmlItem<TextPlace>>({
    {TextPlace::AUTO, "auto"},
    {TextPlace::ABOVE, "above"},
    {TextPlace::BELOW, "below"},
    {TextPlace::LEFT, "left"},
});

loia::StrView TConv::to_xml(TextPlace v) { return find_xml_tag_by_type<TextPlace>(::textplace_types, v); }

template <>
loia::Optional<TextPlace> TConv::try_from_xml<TextPlace>(loia::StrView tag) {
    return try_find_type_by_xml_tag<TextPlace>(::textplace_types, tag);
}

TextPlace TConv::from_xml(loia::StrView tag, TextPlace def) {
    auto it = loia::find_if(::textplace_types.begin(), ::textplace_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::textplace_types.end()) {
        return it->type;
    }

    // compatibility
    static constexpr auto old_textplace_types = to_loia_array<XmlItem<TextPlace>>({
        {TextPlace::AUTO, "0"},
        {TextPlace::ABOVE, "1"},
        {TextPlace::BELOW, "2"},
        {TextPlace::LEFT, "3"},
    });

    auto oldit = loia::find_if(old_textplace_types.begin(), old_textplace_types.end(), [tag](const auto &i) { return i.xml == tag; });

    IF_ASSERT_FAILED(oldit != old_textplace_types.end()) { return def; }
    return oldit->type;
}

static constexpr auto directionv_types = to_loia_array<XmlItem<DirectionV>>({
    {DirectionV::AUTO, "auto"},
    {DirectionV::UP, "up"},
    {DirectionV::DOWN, "down"},
});

loia::StrView TConv::to_xml(DirectionV v) { return find_xml_tag_by_type<DirectionV>(::directionv_types, v); }

template <>
loia::Optional<DirectionV> TConv::try_from_xml<DirectionV>(loia::StrView tag) {
    return try_find_type_by_xml_tag<DirectionV>(::directionv_types, tag);
}

DirectionV TConv::from_xml(loia::StrView tag, DirectionV def) { return try_from_xml<DirectionV>(tag).value_or(def); }

static constexpr auto directionh_types = to_loia_array<XmlItem<DirectionH>>({
    {DirectionH::AUTO, "auto"},
    {DirectionH::RIGHT, "right"},
    {DirectionH::LEFT, "left"},
});

loia::StrView TConv::to_xml(DirectionH v) { return find_xml_tag_by_type<DirectionH>(::directionh_types, v); }

template <>
loia::Optional<DirectionH> TConv::try_from_xml<DirectionH>(loia::StrView tag) {
    return try_find_type_by_xml_tag<DirectionH>(::directionh_types, tag);
}

DirectionH TConv::from_xml(loia::StrView tag, DirectionH def) {
    auto it = loia::find_if(::directionh_types.begin(), ::directionh_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::directionh_types.end()) {
        return it->type;
    }

    // compatibility
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        return static_cast<DirectionH>(*v);
    }

    return def;
}

static constexpr auto layoutbreak_types = to_loia_array<XmlItem<LayoutBreakType>>({
    {LayoutBreakType::LINE, "line"},
    {LayoutBreakType::PAGE, "page"},
    {LayoutBreakType::SECTION, "section"},
    {LayoutBreakType::NOBREAK, "nobreak"},
});

loia::StrView TConv::to_xml(LayoutBreakType v) { return find_xml_tag_by_type<LayoutBreakType>(::layoutbreak_types, v); }

template <>
loia::Optional<LayoutBreakType> TConv::try_from_xml<LayoutBreakType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<LayoutBreakType>(::layoutbreak_types, tag);
}

LayoutBreakType TConv::from_xml(loia::StrView tag, LayoutBreakType def) { return try_from_xml<LayoutBreakType>(tag).value_or(def); }

static constexpr auto velo_types = to_loia_array<XmlItem<VeloType>>({
    {VeloType::OFFSET_VAL, "offset"},
    {VeloType::USER_VAL, "user"},
});

loia::StrView TConv::to_xml(VeloType v) { return find_xml_tag_by_type<VeloType>(::velo_types, v); }

template <>
loia::Optional<VeloType> TConv::try_from_xml<VeloType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<VeloType>(::velo_types, tag);
}

VeloType TConv::from_xml(loia::StrView tag, VeloType def) { return try_from_xml<VeloType>(tag).value_or(def); }

static constexpr auto beammode_types = to_loia_array<XmlItem<BeamMode>>({
    {BeamMode::AUTO, "auto"},
    {BeamMode::BEGIN, "begin"},
    {BeamMode::MID, "mid"},
    {BeamMode::END, "end"},
    {BeamMode::NONE, "no"},
    {BeamMode::BEGIN16, "begin16"},
    {BeamMode::BEGIN32, "begin32"},
    {BeamMode::INVALID, "invalid"},
});

loia::StrView TConv::to_xml(BeamMode v) { return find_xml_tag_by_type<BeamMode>(::beammode_types, v); }

template <>
loia::Optional<BeamMode> TConv::try_from_xml<BeamMode>(loia::StrView tag) {
    return try_find_type_by_xml_tag<BeamMode>(::beammode_types, tag);
}

BeamMode TConv::from_xml(loia::StrView tag, BeamMode def) {
    auto it = loia::find_if(::beammode_types.begin(), ::beammode_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::beammode_types.end()) {
        return it->type;
    }

    // compatibility
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        return static_cast<BeamMode>(*v);
    }

    return def;
}

static constexpr auto glissandostyle_types = to_loia_array<XmlItem<GlissandoStyle>>({
    {GlissandoStyle::BLACK_KEYS, "blackkeys"},
    {GlissandoStyle::WHITE_KEYS, "whitekeys"},
    {GlissandoStyle::DIATONIC, "diatonic"},
    {GlissandoStyle::PORTAMENTO, "portamento"},
    {GlissandoStyle::CHROMATIC, "chromatic"},
});

loia::StrView TConv::to_xml(GlissandoStyle v) { return find_xml_tag_by_type<GlissandoStyle>(::glissandostyle_types, v); }

template <>
loia::Optional<GlissandoStyle> TConv::try_from_xml<GlissandoStyle>(loia::StrView tag) {
    return try_find_type_by_xml_tag<GlissandoStyle>(::glissandostyle_types, tag);
}

GlissandoStyle TConv::from_xml(loia::StrView tag, GlissandoStyle def) {
    auto it = loia::find_if(::glissandostyle_types.begin(), ::glissandostyle_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::glissandostyle_types.end()) {
        return it->type;
    }

    // compatibility
    if (tag == "Chromatic") {
        return GlissandoStyle::CHROMATIC;
    }

    return def;
}

static constexpr auto barline_types = to_loia_array<XmlItem<BarLineType>>({
    {BarLineType::NORMAL, "normal"},
    {BarLineType::DOUBLE, "double"},
    {BarLineType::START_REPEAT, "start-repeat"},
    {BarLineType::END_REPEAT, "end-repeat"},
    {BarLineType::BROKEN, "dashed"},
    {BarLineType::END, "end"},
    {BarLineType::END_START_REPEAT, "end-start-repeat"},
    {BarLineType::DOTTED, "dotted"},
    {BarLineType::REVERSE_END, "reverse-end"},
    {BarLineType::HEAVY, "heavy"},
    {BarLineType::DOUBLE_HEAVY, "double-heavy"},
});

loia::StrView TConv::to_xml(BarLineType v) { return find_xml_tag_by_type<BarLineType>(::barline_types, v); }

template <>
loia::Optional<BarLineType> TConv::try_from_xml<BarLineType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<BarLineType>(::barline_types, tag);
}

BarLineType TConv::from_xml(loia::StrView tag, BarLineType def) {
    auto it = loia::find_if(::barline_types.begin(), ::barline_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::barline_types.end()) {
        return it->type;
    }

    // compatibility
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        return static_cast<BarLineType>(*v);
    }

    return def;
}

static constexpr auto tremolo_types = to_loia_array<XmlItem<TremoloType>>({
    {TremoloType::INVALID_TREMOLO, ""},
    {TremoloType::R8, "r8"},
    {TremoloType::R16, "r16"},
    {TremoloType::R32, "r32"},
    {TremoloType::R64, "r64"},
    {TremoloType::R128, "r128"},
    {TremoloType::R256, "r256"},
    {TremoloType::BUZZ_ROLL, "buzzroll"},
    {TremoloType::C8, "c8"},
    {TremoloType::C16, "c16"},
    {TremoloType::C32, "c32"},
    {TremoloType::C64, "c64"},
    {TremoloType::C128, "c128"},
    {TremoloType::C256, "c256"},
});

loia::StrView TConv::to_xml(TremoloType v) { return find_xml_tag_by_type<TremoloType>(::tremolo_types, v); }

template <>
loia::Optional<TremoloType> TConv::try_from_xml<TremoloType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<TremoloType>(::tremolo_types, tag);
}

TremoloType TConv::from_xml(loia::StrView tag, TremoloType def) { return try_from_xml<TremoloType>(tag).value_or(def); }

static constexpr auto tremolobar_types = to_loia_array<XmlItem<TremoloBarType>>({
    {TremoloBarType::DIP, "dip"},
    {TremoloBarType::DIVE, "dive"},
    {TremoloBarType::RELEASE_UP, "release (up)"},
    {TremoloBarType::INVERTED_DIP, "inverted dip"},
    {TremoloBarType::RETURN, "return"},
    {TremoloBarType::RELEASE_DOWN, "release (down)"},
    {TremoloBarType::CUSTOM, "custom"},
});

loia::StrView TConv::to_xml(TremoloBarType v) { return find_xml_tag_by_type<TremoloBarType>(::tremolobar_types, v); }

template <>
loia::Optional<TremoloBarType> TConv::try_from_xml<TremoloBarType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<TremoloBarType>(::tremolobar_types, tag);
}

TremoloBarType TConv::from_xml(loia::StrView tag, TremoloBarType def) { return try_from_xml<TremoloBarType>(tag).value_or(def); }

static constexpr auto bracket_types = to_loia_array<XmlItem<BracketType>>({
    {BracketType::NORMAL, "Normal"},
    {BracketType::BRACE, "Brace"},
    {BracketType::SQUARE, "Square"},
    {BracketType::LINE, "Line"},
    {BracketType::GROUP, "Group"},
    {BracketType::NO_BRACKET, "NoBracket"},
});

loia::StrView TConv::to_xml(BracketType v) { return find_xml_tag_by_type<BracketType>(::bracket_types, v); }

template <>
loia::Optional<BracketType> TConv::try_from_xml<BracketType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<BracketType>(::bracket_types, tag);
}

BracketType TConv::from_xml(loia::StrView tag, BracketType def) {
    auto it = loia::find_if(::bracket_types.begin(), ::bracket_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::bracket_types.end()) {
        return it->type;
    }

    // compatibility
    if (tag == "Akkolade") {
        return BracketType::BRACE;
    }

    return def;
}

//! TODO Add xml names
static constexpr auto arpeggio_types = to_loia_array<XmlItem<ArpeggioType>>({
    {ArpeggioType::NORMAL, "0"},
    {ArpeggioType::UP, "1"},
    {ArpeggioType::DOWN, "2"},
    {ArpeggioType::BRACKET, "3"},
    {ArpeggioType::UP_STRAIGHT, "4"},
    {ArpeggioType::DOWN_STRAIGHT, "5"},
});

loia::StrView TConv::to_xml(ArpeggioType v) { return find_xml_tag_by_type<ArpeggioType>(::arpeggio_types, v); }

template <>
loia::Optional<ArpeggioType> TConv::try_from_xml<ArpeggioType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<ArpeggioType>(::arpeggio_types, tag);
}

ArpeggioType TConv::from_xml(loia::StrView tag, ArpeggioType def) { return try_from_xml<ArpeggioType>(tag).value_or(def); }

// Indexed by EmbellishmentType, which is the ordinal stored in score files: never reorder or remove entries.
static constexpr auto embellishment_types = to_loia_array<loia::StrView>({
    // Single Grace notes
    "LG",
    "LA",
    "B",
    "C",
    "D",
    "E",
    "F",
    "HG",
    "HA",

    // Double Grace notes
    "D LG",
    "D LA",
    "D B",
    "D C",
    "E LG",
    "E LA",
    "E B",
    "E C",
    "E D",

    "F LG",
    "F LA",
    "F B",
    "F C",
    "F D",
    "F E",

    "HG LG",
    "HG LA",
    "HG B",
    "HG C",
    "HG D",
    "HG E",
    "HG F",

    "HA LG",
    "HA LA",
    "HA B",
    "HA C",
    "HA D",
    "HA E",
    "HA F",
    "HA HG",

    // Half Doublings
    "LG D",
    "LA D",
    "B D",
    "C D",
    "D E",
    "E F",
    "F HG",

    // Regular Doublings
    "HG F",
    "HA HG",

    // Half Strikes
    "LA LG",
    "B LG",
    "C LG",
    "D LG",
    "D C",
    "E LA",
    "F E",
    "HG F",

    // Regular Grip
    "D LG",

    // D Throw
    "D C",

    // Regular Doublings (continued)
    "HG LG D",
    "HG LA D",
    "HG B D",
    "HG C D",
    "HG D E",
    "HG E F",
    "HG F HG",

    // Thumb Doublings
    "HA LG D",
    "HA LA D",
    "HA B D",
    "HA C D",
    "HA D E",
    "HA E F",
    "HA F HG",

    // G Grace note Strikes
    "HG LA LG",
    "HG B LG",
    "HG C LG",
    "HG D LG",
    "HG D C",
    "HG E LA",
    "HG F E",

    // Regular Double Strikes
    "LG LA LG",
    "LG B LG",
    "LG C LG",
    "LG D LG",
    "C D C",
    "LA E LA",
    "E F E",
    "F HG F",
    "HG HA HG",

    // Thumb Strikes
    "HA LA LG",
    "HA B LG",
    "HA C LG",
    "HA D LG",
    "HA D C",
    "HA E LA",
    "HA F E",
    "HA HG F",

    // Regular Grips (continued)
    "LG D LG",
    "LG B LG",

    // Taorluath and Birl
    "LG LA LG",
    "LG D C",
    "D LG C",
    "D LG E",

    // Birl, Bubbly, D Throws (cont/bagpipeembellishmentinued) and Taorluaths (continued)
    "LA LG LA LG",
    "D LG C LG",
    "LG D LG C",
    "LG D LG E",
    "LG B LG E",

    // Half Double Strikes
    "LA LG LA LG",
    "B LG B LG",
    "C LG C LG",
    "D LG D LG",
    "D C D C",
    "E LA E LA",
    "F E F E",
    "HG F HG F",
    "HA HG HA HG",

    // Half Grips
    "LA LG D LG",
    "B LG D LG",
    "C LG D LG",
    "D LG D LG",
    "D LG B LG",
    "E LG D LG",
    "F LG F LG",
    "HG LG D LG",
    "HA LG D LG",

    // Half Peles
    "LA E LA LG",
    "B E B LG",
    "C E C LG",
    "D E D LG",
    "D E D C",
    "E F E LA",
    "F HG F E",
    "HG HA HG F",

    // G Grace note Grips
    "HG LA LG D LG",
    "HG B LG D LG",
    "HG C LG D LG",
    "HG D LG D LG",
    "HG D LG B LG",
    "HG E LG D LG",
    "HG F LG F LG",

    // Thumb Grips
    "HA LA LG D LG",
    "HA B LG D LG",
    "HA C LG D LG",
    "HA D LG D LG",
    "HA D LG B LG",
    "HA E LG D LG",
    "HA F LG F LG",
    "HA HG LG F LG",

    // Bubbly
    "LG D LG C LG",

    //  Birls
    "HG LA LG LA LG",
    "HA LA LG LA LG",

    // Regular Peles
    "HG LA E LA LG",
    "HG B E B LG",
    "HG C E C LG",
    "HG D E D LG",
    "HG D E D C",
    "HG E F E LA",
    "HG F HG F E",

    // Thumb Grace Note Peles
    "HA LA E LA LG",
    "HA B E B LG",
    "HA C E C LG",
    "HA D E D LG",
    "HA D E D C",
    "HA E F E LA",
    "HA F HG F E",
    "HA HG HA HG F",

    // G Grace note Double Strikes
    "HG LA LG LA LG",
    "HG B LG B LG",
    "HG C LG C LG",
    "HG D LG D LG",
    "HG D C D C",
    "HG E LA E LA",
    "HG F E F E",

    // Thumb Double Strikes
    "HA LA LG LA LG",
    "HA B LG B LG",
    "HA C LG C LG",
    "HA D LG D LG",
    "HA D C D C",
    "HA E LA E LA",
    "HA F E F E",
    "HA HG F HG F",

    // Regular Triple Strikes
    "LG LA LG LA LG",
    "LG B LG B LG",
    "LG C LG C LG",
    "LG D LG D LG",
    "C D C D C",
    "LA E LA E LA",
    "E F E F E",
    "F HG F HG F",
    "HG HA HG HA HG",

    // Half Triple Strikes
    "LA LG LA LG LA LG",
    "B LG B LG B LG",
    "C LG C LG C LG",
    "D LG D LG D LG",
    "D C D C D C",
    "E LA E LA E LA",
    "F E F E F E",
    "HG F HG F HG F",
    "HA HG HA HG HA HG",

    // G Grace note Triple Strikes
    "HG LA LG LA LG LA LG",
    "HG B LG B LG B LG",
    "HG C LG C LG C LG",
    "HG D LG D LG D LG",
    "HG D C D C D C",
    "HG E LA E LA E LA",
    "HG F E F E F E",

    // Thumb Triple Strikes
    "HA LA LG LA LG LA LG",
    "HA B LG B LG B LG",
    "HA C LG C LG C LG",
    "HA D LG D LG D LG",
    "HA D C D C D C",
    "HA E LA E LA E LA",
    "HA F E F E F E",
    "HA HG F HG F HG F",
});

loia::String TConv::to_xml(EmbellishmentType v) { return engrave::base::text_ops::number(static_cast<loia::usize>(v)); }

EmbellishmentType TConv::from_xml(loia::StrView tag, EmbellishmentType def) {
    if (const auto v = engrave::base::text_ops::parse_int<int>(tag)) {
        return static_cast<EmbellishmentType>(*v);
    }
    return def;
}

loia::Vec<loia::String> TConv::embellishment_notes(EmbellishmentType v) {
    const auto idx = static_cast<loia::usize>(v);
    if (idx >= ::embellishment_types.size()) {
        loia::panic("EmbellishmentType out of range");
    }
    return engrave::base::text_ops::split_strings(::embellishment_types[idx], ' ');
}

loia::usize TConv::embellishments_count() { return ::embellishment_types.size(); }

//! TODO Add xml names
static constexpr auto chordline_types = to_loia_array<XmlItem<ChordLineType>>({
    {ChordLineType::NOTYPE, "0"},
    {ChordLineType::FALL, "1"},
    {ChordLineType::DOIT, "2"},
    {ChordLineType::PLOP, "3"},
    {ChordLineType::SCOOP, "4"},
});

loia::StrView TConv::to_xml(ChordLineType v) { return find_xml_tag_by_type<ChordLineType>(::chordline_types, v); }

template <>
loia::Optional<ChordLineType> TConv::try_from_xml<ChordLineType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<ChordLineType>(::chordline_types, tag);
}

ChordLineType TConv::from_xml(loia::StrView tag, ChordLineType def) { return try_from_xml<ChordLineType>(tag).value_or(def); }

struct DrumPitchItem {
    DrumNum num = DrumNum(0);
    loia::String user_name;
};

static const auto drumpitchs = to_loia_array<DrumPitchItem>({
    {DrumNum(27), "High Q"},           {DrumNum(28), "Slap"},           {DrumNum(29), "Scratch Push"},

    {DrumNum(30), "Scratch Pull"},     {DrumNum(31), "Sticks"},         {DrumNum(32), "Square Click"},
    {DrumNum(33), "Metronome Click"},  {DrumNum(34), "Metronome Bell"}, {DrumNum(35), "Acoustic Bass Drum"},
    {DrumNum(36), "Bass Drum 1"},      {DrumNum(37), "Side Stick"},     {DrumNum(38), "Acoustic Snare"},
    {DrumNum(39), "Hand Clap"},

    {DrumNum(40), "Electric Snare"},   {DrumNum(41), "Low Floor Tom"},  {DrumNum(42), "Closed Hi-Hat"},
    {DrumNum(43), "High Floor Tom"},   {DrumNum(44), "Pedal Hi-Hat"},   {DrumNum(45), "Low Tom"},
    {DrumNum(46), "Open Hi-Hat"},      {DrumNum(47), "Low-Mid Tom"},    {DrumNum(48), "Hi-Mid Tom"},
    {DrumNum(49), "Crash Cymbal 1"},

    {DrumNum(50), "High Tom"},         {DrumNum(51), "Ride Cymbal 1"},  {DrumNum(52), "Chinese Cymbal"},
    {DrumNum(53), "Ride Bell"},        {DrumNum(54), "Tambourine"},     {DrumNum(55), "Splash Cymbal"},
    {DrumNum(56), "Cowbell"},          {DrumNum(57), "Crash Cymbal 2"}, {DrumNum(58), "Vibraslap"},
    {DrumNum(59), "Ride Cymbal 2"},

    {DrumNum(60), "Hi Bongo"},         {DrumNum(61), "Low Bongo"},      {DrumNum(62), "Mute Hi Conga"},
    {DrumNum(63), "Open Hi Conga"},    {DrumNum(64), "Low Conga"},      {DrumNum(65), "High Timbale"},
    {DrumNum(66), "Low Timbale"},      {DrumNum(67), "High Agogo"},     {DrumNum(68), "Low Agogo"},
    {DrumNum(69), "Cabasa"},

    {DrumNum(70), "Maracas"},          {DrumNum(71), "Short Whistle"},  {DrumNum(72), "Long Whistle"},
    {DrumNum(73), "Short Güiro"},      {DrumNum(74), "Long Güiro"},     {DrumNum(75), "Claves"},
    {DrumNum(76), "Hi Wood Block"},    {DrumNum(77), "Low Wood Block"}, {DrumNum(78), "Mute Cuica"},
    {DrumNum(79), "Open Cuica"},

    {DrumNum(80), "Mute Triangle"},    {DrumNum(81), "Open Triangle"},  {DrumNum(82), "Shaker"},
    {DrumNum(83), "Sleigh Bell"},      {DrumNum(84), "Mark Tree"},      {DrumNum(85), "Castanets"},
    {DrumNum(86), "Mute Surdo"},       {DrumNum(87), "Open Surdo"},

    {DrumNum(91), "Snare (Rim shot)"},

    {DrumNum(93), "Ride (Edge)"},

    {DrumNum(99), "Cowbell Low"},

    {DrumNum(102), "Cowbell High"},
});

const loia::String &TConv::user_name(DrumNum v) {
    auto it = loia::find_if(::drumpitchs.begin(), ::drumpitchs.end(), [v](const DrumPitchItem &i) { return i.num == v; });

    IF_ASSERT_FAILED(it != ::drumpitchs.end()) {
        static const loia::String dummy;
        return dummy;
    }
    return it->user_name;
}

//! TODO Add xml names
static constexpr auto glissando_types = to_loia_array<XmlItem<GlissandoType>>({
    {GlissandoType::STRAIGHT, "0"},
    {GlissandoType::WAVY, "1"},
});

loia::StrView TConv::to_xml(GlissandoType v) { return find_xml_tag_by_type<GlissandoType>(::glissando_types, v); }

template <>
loia::Optional<GlissandoType> TConv::try_from_xml<GlissandoType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<GlissandoType>(::glissando_types, tag);
}

GlissandoType TConv::from_xml(loia::StrView tag, GlissandoType def) { return try_from_xml<GlissandoType>(tag).value_or(def); }

static constexpr auto marker_types = to_loia_array<XmlItem<MarkerType>>({
    {MarkerType::SEGNO, "segno"},
    {MarkerType::VARSEGNO, "varsegno"},
    {MarkerType::CODA, "codab"},
    {MarkerType::VARCODA, "varcoda"},
    {MarkerType::CODETTA, "codetta"},
    {MarkerType::FINE, "fine"},
    {MarkerType::TOCODA, "coda"},
    {MarkerType::TOCODASYM, "codasym"},
    {MarkerType::DA_CODA, "dacoda"},
    {MarkerType::DA_DBLCODA, "dadblcoda"},
    {MarkerType::USER, "user"},
});

loia::StrView TConv::to_xml(MarkerType v) { return find_xml_tag_by_type<MarkerType>(::marker_types, v); }

template <>
loia::Optional<MarkerType> TConv::try_from_xml<MarkerType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<MarkerType>(::marker_types, tag);
}

MarkerType TConv::from_xml(loia::StrView tag, MarkerType def) {
    auto it = loia::find_if(::marker_types.begin(), ::marker_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::marker_types.end()) {
        return it->type;
    }

    // compatibility

    if (tag == "Repeat") {
        return MarkerType::TOCODA;
    }

    return def;
}

static constexpr auto staffgroup_types = to_loia_array<XmlItem<StaffGroup>>({
    {StaffGroup::STANDARD, "pitched"},
    {StaffGroup::PERCUSSION, "percussion"},
    {StaffGroup::TAB, "tablature"},
    {StaffGroup::JIANPU, "jianpu"},
});

loia::StrView TConv::to_xml(StaffGroup v) { return find_xml_tag_by_type<StaffGroup>(::staffgroup_types, v); }

template <>
loia::Optional<StaffGroup> TConv::try_from_xml<StaffGroup>(loia::StrView tag) {
    return try_find_type_by_xml_tag<StaffGroup>(::staffgroup_types, tag);
}

StaffGroup TConv::from_xml(loia::StrView tag, StaffGroup def) { return try_from_xml<StaffGroup>(tag).value_or(def); }

static constexpr auto stafftypes_items = to_loia_array<XmlItem<StaffTypes>>({
    {StaffTypes::STANDARD, "stdNormal"},          {StaffTypes::PERC_1LINE, "perc1Line"},
    {StaffTypes::PERC_2LINE, "perc2Line"},        {StaffTypes::PERC_3LINE, "perc3Line"},
    {StaffTypes::PERC_5LINE, "perc5Line"},        {StaffTypes::TAB_6SIMPLE, "tab6StrSimple"},
    {StaffTypes::TAB_6COMMON, "tab6StrCommon"},   {StaffTypes::TAB_6FULL, "tab6StrFull"},
    {StaffTypes::TAB_4SIMPLE, "tab4StrSimple"},   {StaffTypes::TAB_4COMMON, "tab4StrCommon"},
    {StaffTypes::TAB_4FULL, "tab4StrFull"},       {StaffTypes::TAB_5SIMPLE, "tab5StrSimple"},
    {StaffTypes::TAB_5COMMON, "tab5StrCommon"},   {StaffTypes::TAB_5FULL, "tab5StrFull"},
    {StaffTypes::TAB_UKULELE, "tabUkulele"},      {StaffTypes::TAB_BALALAJKA, "tabBalajka"},
    {StaffTypes::TAB_DULCIMER, "tabDulcimer"},    {StaffTypes::TAB_ITALIAN, "tab6StrItalian"},
    {StaffTypes::TAB_FRENCH, "tab6StrFrench"},    {StaffTypes::TAB_7COMMON, "tab7StrCommon"},
    {StaffTypes::TAB_8COMMON, "tab8StrCommon"},   {StaffTypes::TAB_9COMMON, "tab9StrCommon"},
    {StaffTypes::TAB_10COMMON, "tab10StrCommon"}, {StaffTypes::TAB_7SIMPLE, "tab7StrSimple"},
    {StaffTypes::TAB_8SIMPLE, "tab8StrSimple"},   {StaffTypes::TAB_9SIMPLE, "tab9StrSimple"},
    {StaffTypes::TAB_10SIMPLE, "tab10StrSimple"}, {StaffTypes::JIANPU, "jianpu"},
});

loia::StrView TConv::to_xml(StaffTypes v) { return find_xml_tag_by_type<StaffTypes>(::stafftypes_items, v); }

template <>
loia::Optional<StaffTypes> TConv::try_from_xml<StaffTypes>(loia::StrView tag) {
    return try_find_type_by_xml_tag<StaffTypes>(::stafftypes_items, tag);
}

StaffTypes TConv::from_xml(loia::StrView tag, StaffTypes def) { return try_from_xml<StaffTypes>(tag).value_or(def); }

static constexpr auto trill_types = to_loia_array<XmlItem<TrillType>>({
    {TrillType::TRILL_LINE, "trill"},
    {TrillType::UPPRALL_LINE, "upprall"},
    {TrillType::DOWNPRALL_LINE, "downprall"},
    {TrillType::PRALLPRALL_LINE, "prallprall"},
});

loia::StrView TConv::to_xml(TrillType v) { return find_xml_tag_by_type<TrillType>(::trill_types, v); }

template <>
loia::Optional<TrillType> TConv::try_from_xml<TrillType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<TrillType>(::trill_types, tag);
}

TrillType TConv::from_xml(loia::StrView tag, TrillType def) {
    auto it = loia::find_if(::trill_types.begin(), ::trill_types.end(), [tag](const auto &i) { return i.xml == tag; });

    if (it != ::trill_types.end()) {
        return it->type;
    }

    // compatibility

    if (tag == "0") {
        return TrillType::TRILL_LINE;
    } else if (tag == "pure") {
        return TrillType::PRALLPRALL_LINE; // obsolete, compatibility only
    }

    return def;
}

static constexpr auto vibrato_types = to_loia_array<XmlItem<VibratoType>>({
    {VibratoType::NONE, "none"},
    {VibratoType::GUITAR_VIBRATO, "guitarVibrato"},
    {VibratoType::GUITAR_VIBRATO_WIDE, "guitarVibratoWide"},
    {VibratoType::VIBRATO_SAWTOOTH, "vibratoSawtooth"},
    {VibratoType::VIBRATO_SAWTOOTH_WIDE, "vibratoSawtoothWide"},
});

loia::StrView TConv::to_xml(VibratoType v) { return find_xml_tag_by_type<VibratoType>(::vibrato_types, v); }

template <>
loia::Optional<VibratoType> TConv::try_from_xml<VibratoType>(loia::StrView tag) {
    return try_find_type_by_xml_tag<VibratoType>(::vibrato_types, tag);
}

VibratoType TConv::from_xml(loia::StrView tag, VibratoType def) { return try_from_xml<VibratoType>(tag).value_or(def); }

struct ArticulationTextTypeItem {
    ArticulationTextType type;
    loia::StrView xml;
    loia::String text;
};

const loia::Array<ArticulationTextTypeItem, 9> articulationtext_types = {{
    // Guitar
    {ArticulationTextType::SLAP, "Slap", loia::String("S")},
    {ArticulationTextType::POP, "Pop", loia::String("P")},
    // Handbells
    {ArticulationTextType::TD, "TD", loia::String("TD")},
    {ArticulationTextType::BD, "BD", loia::String("BD")},
    {ArticulationTextType::RT, "RT", loia::String("RT")},
    {ArticulationTextType::PL, "PL", loia::String("Pl")},
    {ArticulationTextType::SB, "SB", loia::String("SB")},
    {ArticulationTextType::VIB, "VIB", loia::String("vib.")},
}};

loia::String TConv::text(ArticulationTextType v) {
    auto it = loia::find_if(::articulationtext_types.begin(), ::articulationtext_types.end(),
                            [v](const ArticulationTextTypeItem &i) { return i.type == v; });

    IF_ASSERT_FAILED(it != ::articulationtext_types.end()) {
        static loia::String dummy;
        return dummy;
    }
    return it->text;
}

loia::StrView TConv::to_xml(ArticulationTextType v) {
    auto it = loia::find_if(::articulationtext_types.begin(), ::articulationtext_types.end(),
                            [v](const ArticulationTextTypeItem &i) { return i.type == v; });

    IF_ASSERT_FAILED(it != ::articulationtext_types.end()) {
        static loia::StrView dummy;
        return dummy;
    }
    return it->xml;
}

template <>
loia::Optional<ArticulationTextType> TConv::try_from_xml<ArticulationTextType>(loia::StrView tag) {
    if (tag.empty()) return loia::nullopt;
    return try_find_type_by_xml_tag<ArticulationTextType>(::articulationtext_types, tag);
}

ArticulationTextType TConv::from_xml(loia::StrView tag, ArticulationTextType def) {
    return try_from_xml<ArticulationTextType>(tag).value_or(def);
}

static constexpr auto lyricssyllabic_types = to_loia_array<XmlItem<LyricsSyllabic>>({
    {LyricsSyllabic::SINGLE, "single"},
    {LyricsSyllabic::BEGIN, "begin"},
    {LyricsSyllabic::END, "end"},
    {LyricsSyllabic::MIDDLE, "middle"},
});

loia::StrView TConv::to_xml(LyricsSyllabic v) { return find_xml_tag_by_type<LyricsSyllabic>(::lyricssyllabic_types, v); }

template <>
loia::Optional<LyricsSyllabic> TConv::try_from_xml<LyricsSyllabic>(loia::StrView tag) {
    return try_find_type_by_xml_tag<LyricsSyllabic>(::lyricssyllabic_types, tag);
}

LyricsSyllabic TConv::from_xml(loia::StrView tag, LyricsSyllabic def) { return try_from_xml<LyricsSyllabic>(tag).value_or(def); }

static constexpr auto lyrics_dash_system_start_types = to_loia_array<XmlItem<LyricsDashSystemStart>>({
    {LyricsDashSystemStart::STANDARD, "standard"},
    {LyricsDashSystemStart::UNDER_HEADER, "underHeader"},
    {LyricsDashSystemStart::UNDER_FIRST_NOTE, "underFirstNote"},
});

loia::StrView TConv::to_xml(LyricsDashSystemStart v) {
    return find_xml_tag_by_type<LyricsDashSystemStart>(::lyrics_dash_system_start_types, v);
}

template <>
loia::Optional<LyricsDashSystemStart> TConv::try_from_xml<LyricsDashSystemStart>(loia::StrView tag) {
    return try_find_type_by_xml_tag<LyricsDashSystemStart>(::lyrics_dash_system_start_types, tag);
}

LyricsDashSystemStart TConv::from_xml(loia::StrView tag, LyricsDashSystemStart def) {
    return try_from_xml<LyricsDashSystemStart>(tag).value_or(def);
}

static constexpr auto measure_number_modes = to_loia_array<XmlItem<MeasureNumberPlacement>>({
    {MeasureNumberPlacement::ABOVE_SYSTEM, "above-system"},
    {MeasureNumberPlacement::BELOW_SYSTEM, "below-system"},
    {MeasureNumberPlacement::ON_SYSTEM_OBJECT_STAVES, "on-so-staves"},
    {MeasureNumberPlacement::ON_ALL_STAVES, "on-all-staves"},
});

loia::StrView TConv::to_xml(MeasureNumberPlacement v) { return find_xml_tag_by_type<MeasureNumberPlacement>(::measure_number_modes, v); }

template <>
loia::Optional<MeasureNumberPlacement> TConv::try_from_xml<MeasureNumberPlacement>(loia::StrView tag) {
    return try_find_type_by_xml_tag<MeasureNumberPlacement>(::measure_number_modes, tag);
}

MeasureNumberPlacement TConv::from_xml(loia::StrView tag, MeasureNumberPlacement def) {
    return try_from_xml<MeasureNumberPlacement>(tag).value_or(def);
}

static constexpr auto instr_labels_align = to_loia_array<XmlItem<InstrumentNamesAlign>>({
    {InstrumentNamesAlign::RIGHT_RIGHT, "right-right"},
    {InstrumentNamesAlign::CENTER_RIGHT, "center-right"},
    {InstrumentNamesAlign::CENTER_CENTER, "center-center"},
    {InstrumentNamesAlign::LEFT_RIGHT, "left-right"},
});

loia::StrView engrave::score::TConv::to_xml(InstrumentNamesAlign v) {
    return find_xml_tag_by_type<InstrumentNamesAlign>(::instr_labels_align, v);
}

template <>
loia::Optional<InstrumentNamesAlign> TConv::try_from_xml<InstrumentNamesAlign>(loia::StrView str) {
    return try_find_type_by_xml_tag<InstrumentNamesAlign>(::instr_labels_align, str);
}

InstrumentNamesAlign TConv::from_xml(loia::StrView str, InstrumentNamesAlign def) {
    return try_from_xml<InstrumentNamesAlign>(str).value_or(def);
}

static constexpr auto instr_names_format = to_loia_array<XmlItem<InstrumentNamesFormat>>({
    {InstrumentNamesFormat::NAME_IN_TRANSP_NUM, "name-in-transp-num"},
    {InstrumentNamesFormat::NAME_NUM_IN_TRANSP, "name-num-in-transp"},
    {InstrumentNamesFormat::TRANSP_NAME_NUM, "transp-name-num"},
    {InstrumentNamesFormat::CUSTOM, "custom"},
});

loia::StrView engrave::score::TConv::to_xml(InstrumentNamesFormat v) {
    return find_xml_tag_by_type<InstrumentNamesFormat>(::instr_names_format, v);
}

template <>
loia::Optional<InstrumentNamesFormat> TConv::try_from_xml<InstrumentNamesFormat>(loia::StrView str) {
    return try_find_type_by_xml_tag<InstrumentNamesFormat>(::instr_names_format, str);
}

InstrumentNamesFormat TConv::from_xml(loia::StrView str, InstrumentNamesFormat def) {
    return try_from_xml<InstrumentNamesFormat>(str).value_or(def);
}

// ==========================================================
// Canonical XML token spans extracted directly from TConv tables

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<AlignH>() {
    static constexpr auto tokens = xml_tokens_of(::align_h);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<AutoCustomHide>() {
    static constexpr auto tokens = xml_tokens_of(::auto_custom_hide_constant);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<AutoOnOff>() {
    static constexpr auto tokens = xml_tokens_of(::auto_on_off_constant);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<BarLineType>() {
    static constexpr auto tokens = xml_tokens_of(::barline_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<BeamMode>() {
    static constexpr auto tokens = xml_tokens_of(::beammode_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<CapoParams::TransposeMode>() {
    static constexpr auto tokens = xml_tokens_of(::capo_transpose_mode);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<ChangeMethod>() {
    static constexpr auto tokens = xml_tokens_of(::change_methods);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<ChordStylePreset>() {
    static constexpr auto tokens = xml_tokens_of(::chord_style_preset_constant);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<ClefType>() {
    static constexpr auto tokens = xml_tokens_of(::clef_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<DirectionH>() {
    static constexpr auto tokens = xml_tokens_of(::directionh_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<DirectionV>() {
    static constexpr auto tokens = xml_tokens_of(::directionv_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<DynamicSpeed>() {
    static constexpr auto tokens = xml_tokens_of(::dynamic_speeds);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<DynamicType>() {
    static constexpr auto tokens = xml_tokens_of(::dynamic_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<GlissandoStyle>() {
    static constexpr auto tokens = xml_tokens_of(::glissandostyle_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<GlissandoType>() {
    static constexpr auto tokens = xml_tokens_of(::glissando_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<GradualTempoChangeType>() {
    static constexpr auto tokens = xml_tokens_of(::tempo_change_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<InstrumentLabelVisibility>() {
    static constexpr auto tokens = xml_tokens_of(::instrument_label_visibilities);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<InstrumentNamesAlign>() {
    static constexpr auto tokens = xml_tokens_of(::instr_labels_align);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<InstrumentNamesFormat>() {
    static constexpr auto tokens = xml_tokens_of(::instr_names_format);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<JianpuNumbering>() {
    static constexpr auto tokens = xml_tokens_of(::jianpu_numberings);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<Key>() {
    static_assert(static_cast<int>(::keys[0].type) == static_cast<int>(Key::INVALID));
    static constexpr auto tokens = xml_tokens_of(::keys);
    return loia::Span<const loia::StrView>(tokens).subspan(1);
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<KeyMode>() {
    static constexpr auto tokens = xml_tokens_of(::key_modes);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<LayoutBreakType>() {
    static constexpr auto tokens = xml_tokens_of(::layoutbreak_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<LHTappingSymbol>() {
    static constexpr auto tokens = xml_tokens_of(::lh_tapping_symbol);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<LineType>() {
    static constexpr auto tokens = xml_tokens_of(::line_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<LyricsDashSystemStart>() {
    static constexpr auto tokens = xml_tokens_of(::lyrics_dash_system_start_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<MarkerType>() {
    static constexpr auto tokens = xml_tokens_of(::marker_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<MeasureNumberPlacement>() {
    static constexpr auto tokens = xml_tokens_of(::measure_number_modes);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<NoteHeadGroup>() {
    static constexpr auto tokens = xml_tokens_of(::notehead_groups);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<NoteHeadScheme>() {
    static constexpr auto tokens = xml_tokens_of(::notehead_schemes);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<NoteHeadType>() {
    static constexpr auto tokens = xml_tokens_of(::notehead_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<NoteSpellingType>() {
    static constexpr auto tokens = xml_tokens_of(::note_spelling_type_constant);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<Orientation>() {
    static constexpr auto tokens = xml_tokens_of(::orientation);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<OrnamentStyle>() {
    static constexpr auto tokens = xml_tokens_of(::ornamentstyle_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<ParenthesesMode>() {
    static constexpr auto tokens = xml_tokens_of(::parentheses_mode);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<PartialSpannerDirection>() {
    static constexpr auto tokens = xml_tokens_of(::partial_spanner_direction);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<PlacementH>() {
    static constexpr auto tokens = xml_tokens_of(::placementh_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<PlacementV>() {
    static constexpr auto tokens = xml_tokens_of(::placementv_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<PlayingTechniqueType>() {
    static constexpr auto tokens = xml_tokens_of(::play_tech_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<RepeatPlayCountPreset>() {
    static constexpr auto tokens = xml_tokens_of(::repeat_count_preset);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<RHTappingSymbol>() {
    static constexpr auto tokens = xml_tokens_of(::rh_tapping_symbol);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<SharedLabelOrientation>() {
    static constexpr auto tokens = xml_tokens_of(::shared_label_orientation);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TextPlace>() {
    static constexpr auto tokens = xml_tokens_of(::textplace_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TextStyleType>() {
    static constexpr auto tokens = xml_tokens_of(::textstyle_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TieDotsPlacement>() {
    static constexpr auto tokens = xml_tokens_of(::tie_dots_placement);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TiePlacement>() {
    static constexpr auto tokens = xml_tokens_of(::tie_placement_constant);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TimeSigPlacement>() {
    static constexpr auto tokens = xml_tokens_of(::timesig_placement);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TimeSigStyle>() {
    static constexpr auto tokens = xml_tokens_of(::timesig_style);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<TimeSigVSMargin>() {
    static constexpr auto tokens = xml_tokens_of(::timesig_margin);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<VeloType>() {
    static constexpr auto tokens = xml_tokens_of(::velo_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<VibratoType>() {
    static constexpr auto tokens = xml_tokens_of(::vibrato_types);
    return tokens;
}

template <>
loia::Span<const loia::StrView> TConv::xml_tokens<VoiceAssignment>() {
    static constexpr auto tokens = xml_tokens_of(::voice_assignment);
    return tokens;
}
