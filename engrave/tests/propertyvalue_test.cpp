// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.initializer_list;
import loia.test;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;
import engrave.iex.musicxml;

using namespace engrave::score;

TEST("PropertyValue/ConversionsAndEquality") {
    CHECK(!PropertyValue{}.is_valid());
    CHECK((PropertyValue{}.value<int>()) == 0);
    CHECK((PropertyValue(BeamMode::AUTO).value<BeamMode>()) == BeamMode::AUTO);
    CHECK(PropertyValue(BeamMode::AUTO).is_enum());
    CHECK(!PropertyValue(1).is_enum());
    CHECK(PropertyValue(BeamMode::AUTO).enum_int() == (static_cast<int>(BeamMode::AUTO)));
    CHECK((PropertyValue(loia::usize(7)).value<loia::usize>()) == 7u);
    CHECK((PropertyValue(Spatium(2.5)).value<Spatium>().val()) == 2.5);
    CHECK(PropertyValue(true) == PropertyValue(2));
    CHECK(PropertyValue(BeamMode::AUTO) == PropertyValue(static_cast<int>(BeamMode::AUTO)));
    CHECK(PropertyValue(Spatium(2.5)) == PropertyValue(2.5));
    CHECK(PropertyValue(loia::usize(7)) == PropertyValue(7));
    CHECK(PropertyValue(2.5) != PropertyValue(0));
    CHECK(PropertyValue(Fraction(1, 2)) != PropertyValue(Fraction(2, 4)));
#ifdef NDEBUG
    // Values are not coerced between types.
    CHECK(PropertyValue(2.5).to_int() == 0);
    CHECK((PropertyValue(2).value<loia::String>()) == loia::String());
    CHECK((PropertyValue(BeamMode::AUTO).value<PlacementV>()) == PlacementV{});
    CHECK(PropertyValue(BeamMode::AUTO).to_int() == 0);
    CHECK((PropertyValue(3).value<BeamMode>()) == BeamMode{});
    CHECK(PropertyValue(true).to_int() == 0);
    CHECK(!PropertyValue(2).to_bool());
    CHECK(PropertyValue(loia::usize(7)).to_int() == 0);
    CHECK((PropertyValue(2.5).value<Spatium>().val()) == 0.0);
    CHECK(PropertyValue(Spatium(2.5)).to_real() == 0.0);
    CHECK((PropertyValue(Fraction(1, 2)).value<loia::String>()) == loia::String());
#endif
}

TEST("PropertyValue/IndependentCopiesAndAssignment") {
    PropertyValue a(loia::Vec<int>::of(1, 2, 3));
    auto b = a;
    auto values = b.value<loia::Vec<int>>();
    values[0] = 9;
    b = values;
    CHECK((a.value<loia::Vec<int>>()[0]) == 1);
    CHECK((b.value<loia::Vec<int>>()[0]) == 9);
    PainterPath path;
    path.move_to(1, 2);
    path.line_to(3, 4);
    PropertyValue original(path);
    auto copy = original;
    CHECK(original == copy);
    auto changed = copy.value<PainterPath>();
    changed.line_to(5, 6);
    copy = changed;
    CHECK(original != copy);
    original = original;
    CHECK((original.value<PainterPath>()) == path);
    auto moved = loia::move(copy);
    CHECK(moved.is_valid());
    copy = original;
    CHECK(copy == original);
    loia::println("sizeof(PropertyValue)={}", sizeof(PropertyValue));
}

TEST("FractionValue/NegativeIntMinWidensBeforeNegating") {
    constexpr int min_int = loia::min_value<int>();
    constexpr loia::i64 abs_min = -static_cast<loia::i64>(min_int);

    constexpr Fraction both_min(min_int, min_int);
    static_assert(both_min.numerator64() == abs_min);
    static_assert(both_min.denominator64() == abs_min);
    CHECK(both_min.numerator64() == abs_min);
    CHECK(both_min.denominator64() == abs_min);
    CHECK(both_min.reduced() == Fraction(1, 1));

    Fraction mutated(1, 2);
    mutated.set_denominator(min_int);
    CHECK(mutated.numerator64() == -1);
    CHECK(mutated.denominator64() == abs_min);

    mutated.set(min_int, -1);
    CHECK(mutated.numerator64() == abs_min);
    CHECK(mutated.denominator64() == 1);
}

TEST("TextBlockFragments/NothrowMoveAndMultiFragmentEditing") {
    static_assert(loia::is_nothrow_move_constructible_v<CharFormat>);
    static_assert(loia::is_nothrow_move_assignable_v<CharFormat>);
    static_assert(loia::is_nothrow_move_constructible_v<TextFragment>);
    static_assert(loia::is_nothrow_move_assignable_v<TextFragment>);
    static_assert(loia::is_same_v<TextFragments, loia::SmallVec<TextFragment, 1>>);

    TextBlock block;
    CharFormat format;
    format.set_font_family("Edwin");
    format.set_font_size(12.0);
    format.set_bold(false);

    // Single-fragment inline state
    block.append(format, "Allegro");
    REQUIRE(block.fragments().size() == 1u);
    CHECK(block.columns() == 7u);

    // Mid-fragment split with a different format forces SmallVector spill (1 -> 3 fragments)
    format.set_bold(true);
    block.insert(3, format, "XX");
    REQUIRE(block.fragments().size() == 3u);
    CHECK(block.fragments()[0].text == "All");
    CHECK(!block.fragments()[0].format.bold());
    CHECK(block.fragments()[1].text == "XX");
    CHECK(block.fragments()[1].format.bold());
    CHECK(block.fragments()[2].text == "egro");
    CHECK(!block.fragments()[2].format.bold());

    // Middle change_format splits fragment 2 ("egro") into 3 fragments ("e", "gr", "o")
    block.change_format(FormatId::ITALIC, true, 6, 2);
    REQUIRE(block.fragments().size() == 5u);
    CHECK(block.fragments()[2].text == "e");
    CHECK(!block.fragments()[2].format.italic());
    CHECK(block.fragments()[3].text == "gr");
    CHECK(block.fragments()[3].format.italic());
    CHECK(block.fragments()[4].text == "o");
    CHECK(!block.fragments()[4].format.italic());

    // Left split on fragment 0 ("All" -> "A" bold + "ll" plain)
    block.change_format(FormatId::UNDERLINE, true, 0, 1);
    REQUIRE(block.fragments().size() == 6u);
    CHECK(block.fragments()[0].text == "A");
    CHECK(block.fragments()[0].format.underline());
    CHECK(block.fragments()[1].text == "ll");
    CHECK(!block.fragments()[1].format.underline());
    CHECK(block.columns() == 9u);
}

namespace {
namespace mx = engrave::io::musicxml;

template <loia::usize N>
loia::String utf16_bytes(const char16_t (&units)[N], bool little_endian, bool bom = false) {
    loia::String bytes;
    const auto put = [&](char16_t unit) {
        const char low = static_cast<char>(unit & 0xFF);
        const char high = static_cast<char>(unit >> 8);
        bytes.push_back(little_endian ? low : high);
        bytes.push_back(little_endian ? high : low);
    };
    if (bom) put(u'\uFEFF');
    for (loia::usize i = 0; i + 1 < N; ++i) put(units[i]);
    return bytes;
}

loia::StrView view_of(const loia::String &bytes) { return {bytes.data(), bytes.size()}; }

loia::Vec<loia::String> texts_of(const loia::Vec<TextFragment> &fragments) {
    loia::Vec<loia::String> texts;
    for (const TextFragment &fragment : fragments) texts.emplace_back(fragment.text.data(), fragment.text.size());
    return texts;
}
} // namespace

TEST("Utf8Text/XmlReaderDecodesUtf16LeAndBe") {
    const char16_t document[] = u"<?xml version=\"1.0\" encoding=\"UTF-16\"?><r a=\"日\u266D\U0001D11E\">\u00E9\U0001D11E\u00A0本</r>";
    const char16_t broken[] = u"<r>a\xD834"
                              u"b</r>";
    for (const bool little_endian : {true, false}) {
        for (const bool bom : {false, true}) {
            INFO("{}", loia::format("little_endian={} bom={}", little_endian, bom).c_str());
            const loia::String bytes = utf16_bytes(document, little_endian, bom);
            engrave::base::XmlStreamReader reader(view_of(bytes));
            REQUIRE(reader.read_next_start_element(), "{}", reader.error_string().c_str());
            CHECK(reader.name() == "r");
            CHECK(reader.attribute("a") == "日\u266D\U0001D11E");
            CHECK(reader.read_text() == "\u00E9\U0001D11E\u00A0本");
            CHECK(!reader.is_error());

            const loia::String broken_bytes = utf16_bytes(broken, little_endian, bom);
            engrave::base::XmlStreamReader broken_reader(view_of(broken_bytes));
            REQUIRE(broken_reader.read_next_start_element());
            CHECK(broken_reader.read_text() == "a\uFFFDb");
        }
    }
}

TEST("Utf8Text/XmlWriterEscapesScalarsAndRepairsInvalidBytes") {
    using engrave::base::XmlStreamWriter;
    CHECK(XmlStreamWriter::escape_string("日<\U0001D11E>&\"é\u00A0") == "日&lt;\U0001D11E&gt;&amp;&quot;é\u00A0");
    CHECK(XmlStreamWriter::escape_string("日 <é", true) == "日 &lt;é");
    // One U+FFFD per maximal ill-formed subpart (Unicode 3.9, U+FFFD substitution).
    CHECK(XmlStreamWriter::escape_string("a\xFFz") == "a\uFFFDz");
    CHECK(XmlStreamWriter::escape_string("a\xE6\x97") == "a\uFFFD");
    CHECK(XmlStreamWriter::escape_string("\xED\xA0\x80") == "\uFFFD\uFFFD\uFFFD");
    CHECK(XmlStreamWriter::escape_string("\xC0\xAF") == "\uFFFD\uFFFD");
    CHECK(XmlStreamWriter::escape_string("\xF4\x90\x80\x80") == "\uFFFD\uFFFD\uFFFD\uFFFD");

    loia::Vec<loia::u8> out;
    auto buffer = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY, &out);
    {
        XmlStreamWriter xml(&buffer);
        xml.element("t", {{"a", loia::String("日\"\U0001D11E")}}, loia::String("<é\xFF>"));
    }
    CHECK(loia::String(reinterpret_cast<const char *>(out.data()), out.size()) == "<t a=\"日&quot;\U0001D11E\">&lt;é\uFFFD&gt;</t>\n");
}

TEST("XmlWriter/BoolPropertiesWriteZeroOrOne") {
    // A BOOL property is written as 0 or 1 from its bool value; every producer stores a bool
    // (the old BOOL-holding-INT fallback is gone), and a value equal to the default is skipped.
    loia::Vec<loia::u8> out;
    auto buffer = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY, &out);
    {
        XmlWriter xml(&buffer);
        xml.tag_property(Pid::VISIBLE, PropertyValue(false), PropertyValue(true));
        xml.tag_property(Pid::SMALL, PropertyValue(true), PropertyValue(false));
        xml.tag_property(Pid::GENERATED, PropertyValue(false), PropertyValue(false));
    }
    CHECK(loia::String(reinterpret_cast<const char *>(out.data()), out.size()) == "<visible>0</visible>\n<small>1</small>\n");
}

TEST("Utf8Text/TextFragmentColumnsAndSplitCountScalars") {
    TextFragment fragment("日本\U0001D11E語é");
    CHECK(fragment.columns() == 5);
    TextFragment tail = fragment.split(3);
    CHECK(fragment.text == "日本\U0001D11E");
    CHECK(tail.text == "語é");
    CHECK(fragment.columns() == 3);
    CHECK(tail.columns() == 2);
    CHECK(tail.split(0).text.empty());
    CHECK(tail.split(2).text.empty());
    CHECK(tail.text == "語é");

    CharFormat plain;
    plain.set_font_family("Edwin");
    plain.set_font_size(10.0);
    CharFormat bold = plain;
    bold.set_bold(true);

    TextBlock block;
    block.append(plain, "日本語abc\U0001D11E");
    CHECK(block.columns() == 7u);
    block.insert(2, bold, "\u266D");
    REQUIRE(block.fragments().size() == 3u);
    CHECK(block.fragments()[0].text == "日本");
    CHECK(block.fragments()[1].text == "\u266D");
    CHECK(block.fragments()[2].text == "語abc\U0001D11E");
    CHECK(block.columns() == 8u);

    // Column 4 is the 'a' after 語; the same format extends that fragment in place.
    block.insert(4, plain, "\U0001D122");
    REQUIRE(block.fragments().size() == 3u);
    CHECK(block.fragments()[2].text == "語\U0001D122abc\U0001D11E");
    REQUIRE(block.fragment(4) != nullptr);
    CHECK(block.fragment(4)->text == "語\U0001D122abc\U0001D11E");
    REQUIRE(block.fragment(2) != nullptr);
    CHECK(block.fragment(2)->text == "\u266D");

    // Column 8 is the final G clef.
    block.change_format(FormatId::ITALIC, true, 8, 1);
    REQUIRE(block.fragments().size() == 4u);
    CHECK(block.fragments()[2].text == "語\U0001D122abc");
    CHECK(!block.fragments()[2].format.italic());
    CHECK(block.fragments()[3].text == "\U0001D11E");
    CHECK(block.fragments()[3].format.italic());
    CHECK(block.columns() == 9u);
}

TEST("Utf8Text/MusicXmlTextHelpersScanMultibyteNeighbors") {
    CHECK(mx::matches_fingering("\u30001\u20132\n\u00A0p"));
    // EM DASH shares its first two bytes with EN DASH; FULLWIDTH DIGIT ONE is not a finger number.
    CHECK(!mx::matches_fingering("1\u20142"));
    CHECK(!mx::matches_fingering("\uFF11"));

    const auto [clarinet, clarinet_trait] = mx::process_instr_name("Clarinet\u00A0in\u3000B\u266D");
    CHECK(clarinet == "Clarinet");
    CHECK(clarinet_trait == "B\u266D");
    const auto [dizi, dizi_trait] = mx::process_instr_name("笛子 in D");
    CHECK(dizi == "笛子");
    CHECK(dizi_trait == "D");
    const auto [erhu, erhu_trait] = mx::process_instr_name("二胡 (1)");
    CHECK(erhu == "二胡 ");
    CHECK(erhu_trait.empty());
    const auto [violin, violin_trait] = mx::process_instr_name("Violin \u2013 Solo");
    CHECK(violin == "Violin \u2013 Solo");
    CHECK(violin_trait.empty());

    CHECK(mx::parse_repeat_direction("dal segno ii (第二次) al fine").type == loia::StrView("dalSegnoAlFine"));
    // A parenthesized remark may not span a line or paragraph separator.
    CHECK(mx::parse_repeat_direction("dal segno ii (第\u2028次) al fine").type.empty());

    loia::String nbsp = "\U0001D11E\u00A0q\u00A0=\u00A090";
    auto tempo = mx::substitute_tempo_note(nbsp, true, "");
    REQUIRE(tempo);
    CHECK_NEAR(*tempo, 90.0, 1e-9);
    CHECK(nbsp == "\U0001D11E\u00A0<sym>metNoteQuarterUp</sym>\u00A0=\u00A090");

    loia::String separated = "Très\u2028q = 60";
    tempo = mx::substitute_tempo_note(separated, true, "");
    REQUIRE(tempo);
    CHECK_NEAR(*tempo, 60.0, 1e-9);
    CHECK(separated == "Très\u2028<sym>metNoteQuarterUp</sym> = 60");

    // A dotted quarter at 72 is 108 quarter notes per minute.
    loia::String met_times = "日本語 Œ. = 72";
    tempo = mx::substitute_tempo_note(met_times, false, "MetTimes Plain");
    REQUIRE(tempo);
    CHECK_NEAR(*tempo, 108.0, 1e-9);
    CHECK(met_times == "日本語 <sym>metNoteQuarterUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 72");
}

TEST("Utf8Text/MusicXmlFragmentSplitCountsScalars") {
    const auto in = loia::Vec<TextFragment>::of(TextFragment("\U0001D11E日本 "), TextFragment("("), TextFragment("\uECA5 = 120"),
                                                TextFragment(")"), TextFragment(" très"));
    using Texts = loia::Vec<loia::String>;
    loia::Vec<TextFragment> left, mid, right;

    REQUIRE(mx::MScoreTextToMusicXml::split(in, 4, 9, left, mid, right));
    CHECK(texts_of(left) == (Texts::of("\U0001D11E日本 ")));
    CHECK(texts_of(mid) == (Texts::of("(", "\uECA5 = 120", ")")));
    CHECK(texts_of(right) == (Texts::of(" très")));

    REQUIRE(mx::MScoreTextToMusicXml::split(in, 2, 3, left, mid, right));
    CHECK(texts_of(left) == (Texts::of("\U0001D11E日")));
    CHECK(texts_of(mid) == (Texts::of("本 ", "(")));
    CHECK(texts_of(right) == (Texts::of("\uECA5 = 120", ")", " très")));

    REQUIRE(mx::MScoreTextToMusicXml::split(in, 0, 1, left, mid, right));
    CHECK(left.empty());
    CHECK(texts_of(mid) == (Texts::of("\U0001D11E")));
    CHECK(texts_of(right) == (Texts::of("日本 ", "(", "\uECA5 = 120", ")", " très")));
}

TEST("Utf8Text/PitchNamesKeepWholeAccidentalScalars") {
    // MIDI 61 is C sharp / D flat above middle C; MIDI 1 and 10 lie in octave -1.
    CHECK(pitch2string(61, false) == "c\u266F4");
    CHECK(pitch2string(61, true) == "d\u266D4");
    CHECK(pitch2string(1, false) == "C\u266F-1");
    CHECK(string2pitch("c\u266F4") == 61);
    CHECK(string2pitch("D\u266D4") == 61);
    CHECK(string2pitch("B\u266D-1") == 10);
    CHECK(string2pitch("c\u266F") == -1);
    CHECK(string2pitch("\u266F4") == -1);
    CHECK(string2pitch("c\u266E4") == -1);

    CHECK(convert_pitch_string_flats_and_sharps_to_unicode("Bb") == "B\u266D");
    CHECK(convert_pitch_string_flats_and_sharps_to_unicode("F#") == "F\u266F");
    CHECK(convert_pitch_string_flats_and_sharps_to_unicode("EBB") == "E\u266D\u266D");
    CHECK(convert_pitch_string_flats_and_sharps_to_unicode("é#") == "é\u266F");

    CHECK(tpc_user_name(TPC_B_B, 70) == "B\u266D4");
    CHECK(tpc_user_name(TPC_F_S, 66) == "F\u266F4");
}

TEST("Utf8Text/FrenchReConsumesBothBytesOfEAcute") {
    NoteCaseType note_case = NoteCaseType::AUTO;
    loia::usize idx = 0;
    CHECK(convert_note("Ré", NoteSpellingType::FRENCH, note_case, idx) == TPC_D);
    CHECK(idx == 3u);
    CHECK(convert_note("Réb7", NoteSpellingType::FRENCH, note_case, idx) == TPC_D_B);
    CHECK(idx == 4u);
    CHECK(convert_note("ré#", NoteSpellingType::FRENCH, note_case, idx) == TPC_D_S);
    CHECK(idx == 4u);
    CHECK(convert_note("Reb", NoteSpellingType::SOLFEGGIO, note_case, idx) == TPC_D_B);
    CHECK(idx == 3u);

    CHECK(tpc2name(TPC_D, NoteSpellingType::FRENCH, NoteCaseType::CAPITAL) == "Ré");
    CHECK(tpc2name(TPC_D_B, NoteSpellingType::FRENCH, NoteCaseType::AUTO) == "Réb");
    CHECK(tpc2name(TPC_D, NoteSpellingType::FRENCH, NoteCaseType::LOWER) == "ré");
}

TEST("Utf8Text/NashvilleFunction2TpcHandlesAsciiAndUnicodeAccidentals") {
    struct Case {
        const char *input;
        int expected_tpc;
        loia::usize expected_idx;
        const char *expected_tail;
    };

    const Case cases[] = {
        {"3", TPC_E, 1u, ""},      {"♭3", TPC_E_B, 4u, ""},     {"♯4", TPC_F_S, 4u, ""},       {"♭♭7", TPC_B_BB, 7u, ""},
        {"♯♯4", TPC_F_SS, 7u, ""}, {"b3", TPC_E_B, 2u, ""},     {"#4", TPC_F_S, 2u, ""},       {"##4", TPC_F_SS, 3u, ""},
        {"bb7", TPC_B_BB, 3u, ""}, {"♭3m7", TPC_E_B, 4u, "m7"}, {"♮3", TPC_INVALID, 0u, "♮3"}, {"♭", TPC_INVALID, 0u, "♭"},
        {"", TPC_INVALID, 0u, ""}, {"0", TPC_INVALID, 0u, "0"}, {"♭0", TPC_INVALID, 0u, "♭0"},
    };

    for (const Case &c : cases) {
        INFO("{}", c.input);
        const loia::String input(c.input);
        loia::usize idx = 99u;
        CHECK(function2_tpc(input, Key::C, idx) == c.expected_tpc);
        CHECK(idx == c.expected_idx);
        const loia::String tail(engrave::base::text_ops::mid(input, idx));
        CHECK(loia::utf8::is_valid(tail.view()));
        CHECK(!engrave::base::text_ops::contains_char(tail, engrave::base::text_ops::SpecialChar::REPLACEMENT_CHARACTER));
        CHECK(tail == c.expected_tail);
    }
}

namespace {
PropertyFlags pattern_flag(loia::usize index, loia::usize phase) {
    static constexpr PropertyFlags kFlags[3] = {PropertyFlags::NOSTYLE, PropertyFlags::UNSTYLED, PropertyFlags::STYLED};
    return kFlags[(index + phase) % 3u];
}
} // namespace

TEST("PropertyFlagsStorage/InlineCapacityAndBitIsolation") {
    static_assert(loia::is_nothrow_move_constructible_v<PropertyFlagsStorage>);
    static_assert(loia::is_nothrow_move_assignable_v<PropertyFlagsStorage>);
    static_assert(loia::is_nothrow_destructible_v<PropertyFlagsStorage>);

    PropertyFlagsStorage empty_storage;
    CHECK(empty_storage.empty());
    CHECK(!empty_storage.is_inline());
    CHECK(!empty_storage.is_heap());
    CHECK(empty_storage.get(0) == PropertyFlags::NOSTYLE);
    empty_storage.set(0, PropertyFlags::STYLED);
    CHECK(empty_storage.empty());
    CHECK(empty_storage.get(0) == PropertyFlags::NOSTYLE);

    for (const loia::usize count : {loia::usize{1}, loia::usize{16}, PropertyFlagsStorage::inline_capacity}) {
        PropertyFlagsStorage s;
        s.reset(count, PropertyFlags::STYLED);
        CHECK(s.is_inline());
        CHECK(!s.is_heap());
        for (loia::usize i = 0; i < count; ++i) {
            CHECK(s.get(i) == PropertyFlags::STYLED, "count={} i={}", count, i);
        }
        CHECK(s.get(count) == PropertyFlags::NOSTYLE);
        CHECK(s.get(PropertyFlagsStorage::inline_capacity) == PropertyFlags::NOSTYLE);
    }

    PropertyFlagsStorage s;
    s.reset(PropertyFlagsStorage::inline_capacity, PropertyFlags::NOSTYLE);
    REQUIRE(s.is_inline());
    for (loia::usize i = 0; i < PropertyFlagsStorage::inline_capacity; ++i) {
        s.set(i, pattern_flag(i, 0));
    }
    for (loia::usize i = 0; i < PropertyFlagsStorage::inline_capacity; ++i) {
        CHECK(s.get(i) == pattern_flag(i, 0), "i={}", i);
    }

    // Mutating each slot must leave adjacent slots intact across the full 31-slot inline word.
    for (loia::usize i = 0; i < PropertyFlagsStorage::inline_capacity; ++i) {
        const PropertyFlags before_prev = i > 0 ? s.get(i - 1) : PropertyFlags::NOSTYLE;
        const PropertyFlags before_next = i + 1 < PropertyFlagsStorage::inline_capacity ? s.get(i + 1) : PropertyFlags::NOSTYLE;
        const PropertyFlags next_val = pattern_flag(i, 1);
        s.set(i, next_val);
        CHECK(s.get(i) == next_val, "i={}", i);
        if (i > 0) CHECK(s.get(i - 1) == before_prev, "i={}", i);
        if (i + 1 < PropertyFlagsStorage::inline_capacity) CHECK(s.get(i + 1) == before_next, "i={}", i);
    }

    // Out-of-bounds writes must not corrupt the highest inline slot.
    const PropertyFlags last_before = s.get(PropertyFlagsStorage::inline_capacity - 1);
    s.set(PropertyFlagsStorage::inline_capacity, PropertyFlags::STYLED);
    s.set(64, PropertyFlags::UNSTYLED);
    CHECK(s.get(PropertyFlagsStorage::inline_capacity - 1) == last_before);
    CHECK(s.get(PropertyFlagsStorage::inline_capacity) == PropertyFlags::NOSTYLE);

    // Copy and move semantics in inline mode.
    PropertyFlagsStorage copy(s);
    REQUIRE(copy.is_inline());
    copy.set(0, PropertyFlags::NOSTYLE);
    copy.set(30, PropertyFlags::UNSTYLED);
    CHECK(s.get(0) == pattern_flag(0, 1));
    CHECK(s.get(30) == pattern_flag(30, 1));

    PropertyFlagsStorage moved(loia::move(copy));
    CHECK(copy.empty());
    CHECK(moved.is_inline());
    CHECK(moved.get(0) == PropertyFlags::NOSTYLE);
    CHECK(moved.get(30) == PropertyFlags::UNSTYLED);
}

TEST("PropertyFlagsStorage/HeapOverflowAndModeTransitions") {
    for (const loia::usize count : {loia::usize{32}, loia::usize{40}, loia::usize{48}, loia::usize{64}, loia::usize{80}}) {
        PropertyFlagsStorage s;
        s.reset(count, PropertyFlags::STYLED);
        REQUIRE(s.is_heap(), "count={}", count);
        REQUIRE(!s.is_inline(), "count={}", count);
        for (loia::usize i = 0; i < count; ++i) {
            CHECK(s.get(i) == PropertyFlags::STYLED, "count={} i={}", count, i);
        }
        CHECK(s.get(count) == PropertyFlags::NOSTYLE);
        CHECK(s.get(count + 17) == PropertyFlags::NOSTYLE);

        for (loia::usize i = 0; i < count; ++i) {
            s.set(i, pattern_flag(i, 2));
        }
        for (loia::usize i = 0; i < count; ++i) {
            CHECK(s.get(i) == pattern_flag(i, 2), "count={} i={}", count, i);
        }
        s.set(count, PropertyFlags::UNSTYLED);
        CHECK(s.get(count) == PropertyFlags::NOSTYLE);
        CHECK(s.get(count - 1) == pattern_flag(count - 1, 2));
    }

    // Deep copy and assignment across inline <-> heap and different heap sizes.
    PropertyFlagsStorage heap48;
    heap48.reset(48, PropertyFlags::NOSTYLE);
    for (loia::usize i = 0; i < 48; ++i) {
        heap48.set(i, pattern_flag(i, 1));
    }
    PropertyFlagsStorage copied(heap48);
    REQUIRE(copied.is_heap());
    copied.set(31, PropertyFlags::NOSTYLE);
    copied.set(32, PropertyFlags::NOSTYLE);
    CHECK(heap48.get(31) == pattern_flag(31, 1));
    CHECK(heap48.get(32) == pattern_flag(32, 1));

    // Self-assignment must preserve all entries.
    PropertyFlagsStorage &self_ref = heap48;
    heap48 = self_ref;
    REQUIRE(heap48.is_heap());
    for (loia::usize i = 0; i < 48; ++i) {
        CHECK(heap48.get(i) == pattern_flag(i, 1));
    }

    // Exercise every mode transition: empty -> inline -> heap -> heap (same words) -> heap (grow) -> inline -> heap -> empty.
    PropertyFlagsStorage t;
    t.reset(16, PropertyFlags::UNSTYLED);
    REQUIRE(t.is_inline());
    CHECK(t.get(15) == PropertyFlags::UNSTYLED);

    t.reset(48, PropertyFlags::STYLED);
    REQUIRE(t.is_heap());
    CHECK(t.get(0) == PropertyFlags::STYLED);
    CHECK(t.get(47) == PropertyFlags::STYLED);
    CHECK(t.get(48) == PropertyFlags::NOSTYLE);

    t.reset(40, PropertyFlags::UNSTYLED);
    REQUIRE(t.is_heap());
    CHECK(t.get(39) == PropertyFlags::UNSTYLED);
    CHECK(t.get(40) == PropertyFlags::NOSTYLE);

    t.reset(80, PropertyFlags::STYLED);
    REQUIRE(t.is_heap());
    t.set(63, PropertyFlags::NOSTYLE);
    t.set(64, PropertyFlags::UNSTYLED);
    CHECK(t.get(62) == PropertyFlags::STYLED);
    CHECK(t.get(63) == PropertyFlags::NOSTYLE);
    CHECK(t.get(64) == PropertyFlags::UNSTYLED);
    CHECK(t.get(79) == PropertyFlags::STYLED);
    CHECK(t.get(80) == PropertyFlags::NOSTYLE);

    // Copy-assign heap -> inline, then inline -> heap, then heap -> heap (shrink words).
    PropertyFlagsStorage dst;
    dst.reset(8, PropertyFlags::STYLED);
    dst = t;
    REQUIRE(dst.is_heap());
    CHECK(dst.get(63) == PropertyFlags::NOSTYLE);
    CHECK(dst.get(64) == PropertyFlags::UNSTYLED);

    dst = copied;
    REQUIRE(dst.is_heap());
    CHECK(dst.get(31) == PropertyFlags::NOSTYLE);
    CHECK(dst.get(47) == pattern_flag(47, 1));
    CHECK(dst.get(48) == PropertyFlags::NOSTYLE);

    t.reset(20, PropertyFlags::UNSTYLED);
    REQUIRE(t.is_inline());
    for (loia::usize i = 0; i < 20; ++i) {
        CHECK(t.get(i) == PropertyFlags::UNSTYLED);
    }
    CHECK(t.get(20) == PropertyFlags::NOSTYLE);

    dst = t;
    REQUIRE(dst.is_inline());
    CHECK(dst.get(19) == PropertyFlags::UNSTYLED);

    t.reset(32, PropertyFlags::STYLED);
    REQUIRE(t.is_heap());
    CHECK(t.get(31) == PropertyFlags::STYLED);
    CHECK(t.get(32) == PropertyFlags::NOSTYLE);

    PropertyFlagsStorage moved_heap(loia::move(t));
    CHECK(t.empty());
    REQUIRE(moved_heap.is_heap());
    CHECK(moved_heap.get(31) == PropertyFlags::STYLED);

    moved_heap.reset(0);
    CHECK(moved_heap.empty());
    CHECK(moved_heap.get(0) == PropertyFlags::NOSTYLE);
}
