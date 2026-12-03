// SPDX-License-Identifier: GPL-3.0-only
#include "engraving/types/propertyvalue.h"

#include <cstdio>
#include <type_traits>

#include <gtest/gtest.h>
#include <loia/limits.h>

#include "engraving/dom/textbase.h"
#include "engraving/types/fraction.h"
#include "global/types/textscan.h"

using namespace mu::engraving;

TEST(PropertyValue, ConversionsAndEquality) {
    EXPECT_FALSE(PropertyValue{}.is_valid());
    EXPECT_EQ(PropertyValue{}.value<int>(), 0);
    EXPECT_EQ(PropertyValue(BeamMode::AUTO).value<BeamMode>(), BeamMode::AUTO);
    EXPECT_TRUE(PropertyValue(BeamMode::AUTO).is_enum());
    EXPECT_FALSE(PropertyValue(1).is_enum());
    EXPECT_EQ(PropertyValue(BeamMode::AUTO).to_int(), static_cast<int>(BeamMode::AUTO));
    EXPECT_EQ(PropertyValue(3).value<BeamMode>(), static_cast<BeamMode>(3));
    EXPECT_EQ(PropertyValue(true).to_int(), 1);
    EXPECT_TRUE(PropertyValue(2).to_bool());
    EXPECT_EQ(PropertyValue(size_t(7)).to_int(), 7);
    EXPECT_EQ(PropertyValue(2.5).value<Spatium>().val(), 2.5);
    EXPECT_EQ(PropertyValue(Spatium(2.5)).to_real(), 2.5);
    EXPECT_EQ(PropertyValue(Fraction(1, 2)).value<String>(), Fraction(1, 2).to_string());
    EXPECT_EQ(PropertyValue(true), PropertyValue(2));
    EXPECT_EQ(PropertyValue(BeamMode::AUTO), PropertyValue(static_cast<int>(BeamMode::AUTO)));
    EXPECT_EQ(PropertyValue(Spatium(2.5)), PropertyValue(2.5));
    EXPECT_NE(PropertyValue(Fraction(1, 2)), PropertyValue(Fraction(2, 4)));
#ifdef NDEBUG
    EXPECT_EQ(PropertyValue(2.5).to_int(), 0);
    EXPECT_EQ(PropertyValue(2).value<String>(), String());
    EXPECT_EQ(PropertyValue(BeamMode::AUTO).value<PlacementV>(), PlacementV{});
#endif
}

TEST(PropertyValue, IndependentCopiesAndAssignment) {
    PropertyValue a(std::vector<int>{1, 2, 3});
    auto b = a;
    auto values = b.value<std::vector<int>>();
    values[0] = 9;
    b = values;
    EXPECT_EQ(a.value<std::vector<int>>()[0], 1);
    EXPECT_EQ(b.value<std::vector<int>>()[0], 9);
    PainterPath path;
    path.move_to(1, 2);
    path.line_to(3, 4);
    PropertyValue original(path);
    auto copy = original;
    EXPECT_EQ(original, copy);
    auto changed = copy.value<PainterPath>();
    changed.line_to(5, 6);
    copy = changed;
    EXPECT_NE(original, copy);
    original = original;
    EXPECT_EQ(original.value<PainterPath>(), path);
    auto moved = std::move(copy);
    EXPECT_TRUE(moved.is_valid());
    copy = original;
    EXPECT_EQ(copy, original);
    std::printf("sizeof(PropertyValue)=%zu\n", sizeof(PropertyValue));
}

namespace {
template <typename T>
void check_enum(PType type) {
    const auto e = static_cast<T>(1);
    PropertyValue v(e);
    EXPECT_EQ(v.type(), type);
    EXPECT_TRUE(v.is_enum());
    EXPECT_EQ(v.value<T>(), e);
    EXPECT_EQ(v.to_int(), 1);
}
} // namespace

TEST(PropertyValue, EveryEnumRetainsItsTag) {
    check_enum<SymId>(PType::SYMID);
    check_enum<OrnamentStyle>(PType::ORNAMENT_STYLE);
    check_enum<GlissandoStyle>(PType::GLISS_STYLE);
    check_enum<GlissandoType>(PType::GLISS_TYPE);
    check_enum<AlignH>(PType::ALIGN_H);
    check_enum<PlacementV>(PType::PLACEMENT_V);
    check_enum<PlacementH>(PType::PLACEMENT_H);
    check_enum<TextPlace>(PType::TEXT_PLACE);
    check_enum<DirectionV>(PType::DIRECTION_V);
    check_enum<DirectionH>(PType::DIRECTION_H);
    check_enum<Orientation>(PType::ORIENTATION);
    check_enum<SharedLabelOrientation>(PType::SHARED_LABEL_ORIENTATION);
    check_enum<BeamMode>(PType::BEAM_MODE);
    check_enum<AccidentalRole>(PType::ACCIDENTAL_ROLE);
    check_enum<TiePlacement>(PType::TIE_PLACEMENT);
    check_enum<TieDotsPlacement>(PType::TIE_DOTS_PLACEMENT);
    check_enum<TimeSigPlacement>(PType::TIMESIG_PLACEMENT);
    check_enum<TimeSigStyle>(PType::TIMESIG_STYLE);
    check_enum<TimeSigVSMargin>(PType::TIMESIG_MARGIN);
    check_enum<NoteSpellingType>(PType::NOTE_SPELLING_TYPE);
    check_enum<ChordStylePreset>(PType::CHORD_PRESET_TYPE);
    check_enum<ParenthesesMode>(PType::PARENTHESES_MODE);
    check_enum<RepeatPlayCountPreset>(PType::PLAY_COUNT_PRESET);
    check_enum<ChangeMethod>(PType::CHANGE_METHOD);
    check_enum<LayoutBreakType>(PType::LAYOUTBREAK_TYPE);
    check_enum<VeloType>(PType::VELO_TYPE);
    check_enum<BarLineType>(PType::BARLINE_TYPE);
    check_enum<NoteHeadType>(PType::NOTEHEAD_TYPE);
    check_enum<NoteHeadScheme>(PType::NOTEHEAD_SCHEME);
    check_enum<NoteHeadGroup>(PType::NOTEHEAD_GROUP);
    check_enum<ClefType>(PType::CLEF_TYPE);
    check_enum<ClefToBarlinePosition>(PType::CLEF_TO_BARLINE_POS);
    check_enum<DynamicType>(PType::DYNAMIC_TYPE);
    check_enum<DynamicSpeed>(PType::DYNAMIC_SPEED);
    check_enum<LineType>(PType::LINE_TYPE);
    check_enum<HookType>(PType::HOOK_TYPE);
    check_enum<KeyMode>(PType::KEY_MODE);
    check_enum<Key>(PType::KEY);
    check_enum<JianpuNumbering>(PType::JIANPU_NUMBERING);
    check_enum<TextStyleType>(PType::TEXT_STYLE);
    check_enum<PlayingTechniqueType>(PType::PLAYTECH_TYPE);
    check_enum<GradualTempoChangeType>(PType::TEMPOCHANGE_TYPE);
    check_enum<SlurStyleType>(PType::SLUR_STYLE_TYPE);
    check_enum<NoteLineEndPlacement>(PType::NOTELINE_PLACEMENT_TYPE);
    check_enum<OrnamentShowAccidental>(PType::ORNAMENT_SHOW_ACCIDENTAL);
    check_enum<LyricsDashSystemStart>(PType::LYRICS_DASH_SYSTEM_START_TYPE);
    check_enum<PartialSpannerDirection>(PType::PARTIAL_SPANNER_DIRECTION);
    check_enum<LHTappingSymbol>(PType::LH_TAPPING_SYMBOL);
    check_enum<RHTappingSymbol>(PType::RH_TAPPING_SYMBOL);
    check_enum<VibratoType>(PType::VIBRATO_LINE_TYPE);
    check_enum<VoiceAssignment>(PType::VOICE_ASSIGNMENT);
    check_enum<AutoOnOff>(PType::AUTO_ON_OFF);
    check_enum<AutoCustomHide>(PType::AUTO_CUSTOM_HIDE);
    check_enum<MarkerType>(PType::MARKER_TYPE);
    check_enum<MeasureNumberPlacement>(PType::MEASURE_NUMBER_PLACEMENT);
    check_enum<CapoParams::TransposeMode>(PType::CAPO_TRANSPOSE_MODE);
    check_enum<InstrumentNamesAlign>(PType::INSTRUMENT_NAMES_ALIGN);
    check_enum<InstrumentNamesFormat>(PType::INSTRUMENT_NAMES_FORMAT);
    check_enum<InstrumentLabelVisibility>(PType::INSTRUMENT_LABEL_VISIBILITY);
}

TEST(StringValue, IndependentStorageAndMoves) {
    String original(u"a long string beyond the short buffer");
    char16_t &first = original[0];
    String copy = original;
    first = u'A';
    EXPECT_EQ(copy, u"a long string beyond the short buffer");
    copy.append(copy);
    EXPECT_EQ(original, u"A long string beyond the short buffer");
    EXPECT_EQ(copy.size(), 2 * original.size());
    String moved = std::move(copy);
    copy = u"reused";
    EXPECT_EQ(copy, u"reused");
    EXPECT_EQ(moved.size(), 2 * original.size());
    String empty;
    empty.append(u'x');
    EXPECT_EQ(empty, u"x");
    std::printf("sizeof(String)=%zu sizeof(PropertyValue)=%zu\n", sizeof(String), sizeof(PropertyValue));
}

TEST(StringValue, CharWideningAndAsciiNarrowingGuards) {
    static_assert(sizeof(muse::Char) == sizeof(char32_t));

    // Supplementary codepoint and unsigned-char widening from signed char.
    constexpr muse::Char g_clef(U'\U0001D11E');
    EXPECT_EQ(g_clef.unicode(), U'\U0001D11E');
    EXPECT_EQ(muse::Char('\xA0').unicode(), char32_t(0x00A0));
    EXPECT_EQ(muse::Char::from_ascii('\xA0').unicode(), char32_t(0x00A0));
    EXPECT_EQ(muse::Char(muse::AsciiChar('A')).unicode(), U'A');

    // Non-ASCII codepoints whose low byte matches ASCII letters/punctuation must not narrow.
    const muse::Char flat(U'\u266D');  // low byte 0x6D == 'm'
    const muse::Char sharp(U'\u266F'); // low byte 0x6F == 'o'
    const muse::Char peace(U'\u262E'); // low byte 0x2E == '.'
    EXPECT_FALSE(flat.is_letter());
    EXPECT_FALSE(sharp.is_letter());
    EXPECT_FALSE(peace.is_punct());
    EXPECT_EQ(flat.to_lower(), flat);
    EXPECT_EQ(flat.to_upper(), flat);
    EXPECT_EQ(String(u"B\u266D Trumpet").to_lower(), u"b\u266D trumpet");
    EXPECT_EQ(String(u"b\u266D trumpet").to_upper(), u"B\u266D TRUMPET");
}

TEST(StringValue, SupplementaryCharOperationsAndCodepointCursors) {
    constexpr char32_t g_clef = U'\U0001D11E';
    constexpr char32_t f_clef = U'\U0001D122';

    // Construction, append, prepend emit UTF-16 surrogate pairs.
    String s{muse::Char(g_clef)};
    EXPECT_EQ(s.size(), 2u);
    EXPECT_EQ(s[0], char16_t(0xD834));
    EXPECT_EQ(s[1], char16_t(0xDD1E));
    EXPECT_EQ(s.to_std_u32_string(), std::u32string({g_clef}));

    s.prepend(muse::Char(u'A'));
    s.append(muse::Char(f_clef));
    s.append(muse::Char(u'Z'));
    // Layout: [0]='A'(1), [1..2]=g_clef(2), [3..4]=f_clef(2), [5]='Z'(1)
    EXPECT_EQ(s.size(), 6u);
    EXPECT_EQ(s.codepoint_count(), 4u);
    EXPECT_EQ(s.codepoint_count(1, 4), 2u);
    EXPECT_EQ(s.codepoint_count(1, 100), 3u);
    EXPECT_EQ(s.codepoint_count(6, 5), 0u);
    EXPECT_EQ(s.first_codepoint(), muse::Char(u'A'));
    EXPECT_EQ(String(muse::Char(g_clef)).first_codepoint(), muse::Char(g_clef));
    EXPECT_EQ(String().first_codepoint(), muse::Char());

    EXPECT_EQ(s.offset_for_codepoint(0), 0u);
    EXPECT_EQ(s.offset_for_codepoint(1), 1u);
    EXPECT_EQ(s.offset_for_codepoint(2), 3u);
    EXPECT_EQ(s.offset_for_codepoint(3), 5u);
    EXPECT_EQ(s.offset_for_codepoint(4), 6u);
    EXPECT_EQ(s.offset_for_codepoint(99), 6u);

    // Forward iteration via codepoints() range.
    const muse::CodePointStep expected[] = {
        {U'A', 0, 1},
        {g_clef, 1, 2},
        {f_clef, 3, 2},
        {U'Z', 5, 1},
    };
    size_t idx = 0;
    for (const muse::CodePointStep step : s.codepoints()) {
        ASSERT_LT(idx, 4u);
        EXPECT_EQ(step, expected[idx++]);
    }
    EXPECT_EQ(idx, 4u);
    EXPECT_EQ(s.decode_at(6), (muse::CodePointStep{0, 6, 0}));
    EXPECT_EQ(s.decode_at(99), (muse::CodePointStep{0, 99, 0}));

    // Backward iteration via decode_before().
    EXPECT_EQ(s.decode_before(0), (muse::CodePointStep{0, 0, 0}));
    size_t back_pos = s.size();
    for (size_t k = 4; k > 0; --k) {
        const muse::CodePointStep step = s.decode_before(back_pos);
        EXPECT_EQ(step, expected[k - 1]);
        back_pos = step.pos;
    }
    EXPECT_EQ(back_pos, 0u);

    // Search, split, replace, and first-occurrence-only remove with supplementary codepoints.
    String dup = String(muse::Char(g_clef)) + u"-" + muse::Char(g_clef) + u"-" + muse::Char(g_clef);
    EXPECT_TRUE(dup.contains(muse::Char(g_clef)));
    EXPECT_EQ(dup.count(muse::Char(g_clef)), 3);
    EXPECT_EQ(dup.index_of(muse::Char(g_clef)), 0u);
    EXPECT_EQ(dup.index_of(muse::Char(g_clef), 1), 3u);
    EXPECT_EQ(dup.last_index_of(muse::Char(g_clef)), 6u);
    EXPECT_EQ(dup.split(muse::Char(g_clef)).size(), 4u);

    String removed = dup;
    removed.remove(muse::Char(g_clef));
    EXPECT_EQ(removed.count(muse::Char(g_clef)), 2);
    EXPECT_EQ(removed.index_of(muse::Char(g_clef)), 1u);

    String removed_bmp(u"a=b=c");
    removed_bmp.remove(u'=');
    EXPECT_EQ(removed_bmp, u"ab=c");
    removed_bmp.remove('=');
    EXPECT_EQ(removed_bmp, u"abc");

    String replaced = dup;
    replaced.replace(muse::Char(g_clef), muse::Char(f_clef));
    EXPECT_EQ(replaced.count(muse::Char(g_clef)), 0);
    EXPECT_EQ(replaced.count(muse::Char(f_clef)), 3);

    // textscan codepoint & UTF-16 prefix helpers.
    EXPECT_TRUE(muse::textscan::is_musicxml_space(U'\u00A0'));
    EXPECT_FALSE(muse::textscan::is_musicxml_space(U'\U00010020'));
    EXPECT_TRUE(muse::textscan::is_line_break(U'\u2028'));
    EXPECT_TRUE(muse::textscan::is_line_break(U'\u2029'));
    EXPECT_FALSE(muse::textscan::is_line_break(U'\U0001000A'));
    EXPECT_EQ(muse::textscan::consume_musicxml_space(u"\u00A0x"), 1u);
    EXPECT_EQ(muse::textscan::consume_musicxml_space(u"x"), 0u);
    EXPECT_EQ(muse::textscan::find_line_break(u"ab\u2028cd"), 2u);
    EXPECT_EQ(muse::textscan::find_line_break(u"abcd"), std::u16string_view::npos);
}

TEST(FractionValue, NegativeIntMinWidensBeforeNegating) {
    constexpr int min_int = loia::min_value<int>();
    constexpr int64_t abs_min = -static_cast<int64_t>(min_int);

    constexpr Fraction both_min(min_int, min_int);
    static_assert(both_min.numerator64() == abs_min);
    static_assert(both_min.denominator64() == abs_min);
    EXPECT_EQ(both_min.numerator64(), abs_min);
    EXPECT_EQ(both_min.denominator64(), abs_min);
    EXPECT_EQ(both_min.reduced(), Fraction(1, 1));

    Fraction mutated(1, 2);
    mutated.set_denominator(min_int);
    EXPECT_EQ(mutated.numerator64(), -1);
    EXPECT_EQ(mutated.denominator64(), abs_min);

    mutated.set(min_int, -1);
    EXPECT_EQ(mutated.numerator64(), abs_min);
    EXPECT_EQ(mutated.denominator64(), 1);
}

TEST(TextBlockFragments, NothrowMoveAndMultiFragmentEditing) {
    static_assert(std::is_nothrow_move_constructible_v<CharFormat>);
    static_assert(std::is_nothrow_move_assignable_v<CharFormat>);
    static_assert(std::is_nothrow_move_constructible_v<TextFragment>);
    static_assert(std::is_nothrow_move_assignable_v<TextFragment>);
    static_assert(std::is_same_v<TextFragments, loia::SmallVec<TextFragment, 1>>);

    TextBlock block;
    CharFormat format;
    format.set_font_family(u"Edwin");
    format.set_font_size(12.0);
    format.set_bold(false);

    // Single-fragment inline state
    block.append(format, u"Allegro");
    ASSERT_EQ(block.fragments().size(), 1u);
    EXPECT_EQ(block.columns(), 7u);

    // Mid-fragment split with a different format forces SmallVector spill (1 -> 3 fragments)
    format.set_bold(true);
    block.insert(3, format, u"XX");
    ASSERT_EQ(block.fragments().size(), 3u);
    EXPECT_EQ(block.fragments()[0].text, u"All");
    EXPECT_FALSE(block.fragments()[0].format.bold());
    EXPECT_EQ(block.fragments()[1].text, u"XX");
    EXPECT_TRUE(block.fragments()[1].format.bold());
    EXPECT_EQ(block.fragments()[2].text, u"egro");
    EXPECT_FALSE(block.fragments()[2].format.bold());

    // Middle change_format splits fragment 2 ("egro") into 3 fragments ("e", "gr", "o")
    block.change_format(FormatId::ITALIC, true, 6, 2);
    ASSERT_EQ(block.fragments().size(), 5u);
    EXPECT_EQ(block.fragments()[2].text, u"e");
    EXPECT_FALSE(block.fragments()[2].format.italic());
    EXPECT_EQ(block.fragments()[3].text, u"gr");
    EXPECT_TRUE(block.fragments()[3].format.italic());
    EXPECT_EQ(block.fragments()[4].text, u"o");
    EXPECT_FALSE(block.fragments()[4].format.italic());

    // Left split on fragment 0 ("All" -> "A" bold + "ll" plain)
    block.change_format(FormatId::UNDERLINE, true, 0, 1);
    ASSERT_EQ(block.fragments().size(), 6u);
    EXPECT_EQ(block.fragments()[0].text, u"A");
    EXPECT_TRUE(block.fragments()[0].format.underline());
    EXPECT_EQ(block.fragments()[1].text, u"ll");
    EXPECT_FALSE(block.fragments()[1].format.underline());
    EXPECT_EQ(block.columns(), 9u);
}

TEST(StringValue, NumberParsingAndFormattingBounds) {
    bool ok = false;
    EXPECT_EQ(String(u"2147483647").to_int(&ok), loia::max_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(String(u"-2147483648").to_int(&ok), loia::min_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(String(u"2147483648").to_int(&ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(String(u"-2147483649").to_int(&ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(String(u"4294967296").to_int(&ok), 0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(muse::AsciiStringView("2147483647").to_int(&ok), loia::max_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(muse::AsciiStringView("-2147483648").to_int(&ok), loia::min_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(muse::AsciiStringView("2147483648").to_int(&ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(muse::AsciiStringView("-2147483649").to_int(&ok), 0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(String(u"0").to_u_int(&ok), 0u);
    EXPECT_TRUE(ok);
    EXPECT_EQ(String(u"4294967295").to_u_int(&ok), loia::max_value<unsigned int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(String(u"-1").to_u_int(&ok), 0u);
    EXPECT_FALSE(ok);
    EXPECT_EQ(String(u"4294967296").to_u_int(&ok), 0u);
    EXPECT_FALSE(ok);

    EXPECT_DOUBLE_EQ(String(u"0x1p2").to_double(&ok), 4.0);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(String(u"-0x1.8p1").to_double(&ok), -3.0);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(muse::AsciiStringView("0x1p2").to_double(&ok), 4.0);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(String(u"1e999").to_double(&ok), 0.0);
    EXPECT_FALSE(ok);
    EXPECT_DOUBLE_EQ(String(u"bad").to_double(&ok), 0.0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(String::number(42), u"42");
    EXPECT_EQ(String::number(255, 16), u"ff");
    EXPECT_EQ(String::number(-1, 16), u"ffffffff");
    EXPECT_EQ(String::number(5, 2), u"101");
    EXPECT_EQ(String::number(35, 36), u"z");
#ifdef NDEBUG
    EXPECT_EQ(String::number(42, 1), u"42");
    EXPECT_EQ(String::number(42, 99), u"42");
#endif
}
