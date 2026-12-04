// SPDX-License-Identifier: GPL-3.0-only
#include "engraving/types/propertyvalue.h"

#include <cstdio>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utf8.h>
#include <loia/vec.h>

#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/utils.h"
#include "engraving/types/fraction.h"
#include "global/io/buffer.h"
#include "global/types/text_ops.h"
#include "importexport/musicxml/internal/import/importmusicxmltext.h"
#include "importexport/musicxml/internal/shared/musicxmlfonthandler.h"
#include "importexport/musicxml/internal/shared/musicxmlsupport.h"
#include "serialization/xmlstreamreader.h"
#include "serialization/xmlstreamwriter.h"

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
    EXPECT_EQ(PropertyValue(Fraction(1, 2)).value<loia::String>(), Fraction(1, 2).to_string());
    EXPECT_EQ(PropertyValue(true), PropertyValue(2));
    EXPECT_EQ(PropertyValue(BeamMode::AUTO), PropertyValue(static_cast<int>(BeamMode::AUTO)));
    EXPECT_EQ(PropertyValue(Spatium(2.5)), PropertyValue(2.5));
    EXPECT_NE(PropertyValue(Fraction(1, 2)), PropertyValue(Fraction(2, 4)));
#ifdef NDEBUG
    EXPECT_EQ(PropertyValue(2.5).to_int(), 0);
    EXPECT_EQ(PropertyValue(2).value<loia::String>(), loia::String());
    EXPECT_EQ(PropertyValue(BeamMode::AUTO).value<PlacementV>(), PlacementV{});
#endif
}

TEST(PropertyValue, IndependentCopiesAndAssignment) {
    PropertyValue a(loia::Vec<int>::of(1, 2, 3));
    auto b = a;
    auto values = b.value<loia::Vec<int>>();
    values[0] = 9;
    b = values;
    EXPECT_EQ(a.value<loia::Vec<int>>()[0], 1);
    EXPECT_EQ(b.value<loia::Vec<int>>()[0], 9);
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
    loia::String original("a long string beyond the short buffer");
    char &first = original[0];
    loia::String copy = original;
    first = 'A';
    EXPECT_EQ(copy, "a long string beyond the short buffer");
    copy.append(copy);
    EXPECT_EQ(original, "A long string beyond the short buffer");
    EXPECT_EQ(copy.size(), 2 * original.size());
    loia::String moved = std::move(copy);
    copy = "reused";
    EXPECT_EQ(copy, "reused");
    EXPECT_EQ(moved.size(), 2 * original.size());
    loia::String empty;
    empty.push_back('x');
    EXPECT_EQ(empty, "x");
    std::printf("sizeof(loia::String)=%zu sizeof(PropertyValue)=%zu\n", sizeof(loia::String), sizeof(PropertyValue));
}

TEST(StringValue, CharWideningAndAsciiNarrowingGuards) {
    // Supplementary codepoint and unsigned-char widening from signed char.
    constexpr char32_t g_clef = U'\U0001D11E';
    EXPECT_EQ(g_clef, U'\U0001D11E');
    EXPECT_EQ(muse::text_ops::first_codepoint(muse::text_ops::from_ascii("\xA0", 1)), char32_t(0x00A0));
    EXPECT_EQ(muse::text_ops::first_codepoint(muse::text_ops::from_ascii("A", 1)), U'A');

    // Non-ASCII codepoints whose low byte matches ASCII letters/punctuation must not narrow.
    const char32_t flat = U'\u266D';  // low byte 0x6D == 'm'
    const char32_t sharp = U'\u266F'; // low byte 0x6F == 'o'
    const char32_t peace = U'\u262E'; // low byte 0x2E == '.'
    EXPECT_FALSE(muse::text_ops::is_unicode_letter(flat));
    EXPECT_FALSE(muse::text_ops::is_unicode_letter(sharp));
    EXPECT_FALSE(muse::text_ops::is_unicode_punct(peace));
    EXPECT_EQ(muse::text_ops::to_lower_char(flat), flat);
    EXPECT_EQ(muse::text_ops::to_upper_char(flat), flat);
    EXPECT_EQ(muse::text_ops::to_lower("B\u266D Trumpet"), "b\u266D trumpet");
    EXPECT_EQ(muse::text_ops::to_upper("b\u266D trumpet"), "B\u266D TRUMPET");
}

TEST(StringValue, SupplementaryCharOperationsAndCodepointCursors) {
    constexpr char32_t g_clef = U'\U0001D11E';
    constexpr char32_t f_clef = U'\U0001D122';

    // Construction, append, prepend emit UTF-8 byte sequences.
    loia::String s = muse::text_ops::from_ucs4(g_clef);
    EXPECT_EQ(s.size(), 4u);
    EXPECT_EQ(s.view(), loia::StrView("\xF0\x9D\x84\x9E", 4));
    EXPECT_EQ(muse::text_ops::to_u32_vec(s), loia::Vec<char32_t>::of(g_clef));

    muse::text_ops::prepend_char(s, U'A');
    muse::text_ops::append_char(s, f_clef);
    muse::text_ops::append_char(s, U'Z');
    // Layout: [0]='A'(1), [1..4]=g_clef(4), [5..8]=f_clef(4), [9]='Z'(1)
    EXPECT_EQ(s.size(), 10u);
    EXPECT_EQ(muse::text_ops::codepoint_count(s), 4u);
    EXPECT_EQ(muse::text_ops::codepoint_count(s, 1, 8), 2u);
    EXPECT_EQ(muse::text_ops::codepoint_count(s, 1, 100), 3u);
    EXPECT_EQ(muse::text_ops::codepoint_count(s, 10, 5), 0u);
    EXPECT_EQ(muse::text_ops::first_codepoint(s), U'A');
    EXPECT_EQ(muse::text_ops::first_codepoint(muse::text_ops::from_ucs4(g_clef)), g_clef);
    EXPECT_EQ(muse::text_ops::first_codepoint(loia::String()), char32_t(0));

    EXPECT_EQ(muse::text_ops::offset_for_codepoint(s, 0), 0u);
    EXPECT_EQ(muse::text_ops::offset_for_codepoint(s, 1), 1u);
    EXPECT_EQ(muse::text_ops::offset_for_codepoint(s, 2), 5u);
    EXPECT_EQ(muse::text_ops::offset_for_codepoint(s, 3), 9u);
    EXPECT_EQ(muse::text_ops::offset_for_codepoint(s, 4), 10u);
    EXPECT_EQ(muse::text_ops::offset_for_codepoint(s, 99), 10u);

    // Forward iteration via codepoints() range.
    const loia::utf8::Codepoint expected[] = {
        {U'A', 0, 1},
        {g_clef, 1, 4},
        {f_clef, 5, 4},
        {U'Z', 9, 1},
    };
    const auto expect_step = [](const loia::utf8::Codepoint &a, const loia::utf8::Codepoint &b) {
        EXPECT_EQ(a.cp, b.cp);
        EXPECT_EQ(a.pos, b.pos);
        EXPECT_EQ(a.len, b.len);
    };
    size_t idx = 0;
    for (const loia::utf8::Codepoint step : loia::utf8::codepoints(s.view())) {
        ASSERT_LT(idx, 4u);
        expect_step(step, expected[idx++]);
    }
    EXPECT_EQ(idx, 4u);
    expect_step(muse::text_ops::decode_at(s, 10), loia::utf8::Codepoint{0, 10, 0});
    expect_step(muse::text_ops::decode_at(s, 99), loia::utf8::Codepoint{0, 99, 0});

    // Backward iteration via decode_before().
    expect_step(muse::text_ops::decode_before(s, 0), loia::utf8::Codepoint{0, 0, 0});
    size_t back_pos = s.size();
    for (size_t k = 4; k > 0; --k) {
        const loia::utf8::Codepoint step = muse::text_ops::decode_before(s, back_pos);
        expect_step(step, expected[k - 1]);
        back_pos = step.pos;
    }
    EXPECT_EQ(back_pos, 0u);

    // Search, split, replace, and first-occurrence-only remove with supplementary codepoints.
    loia::String dup =
        muse::text_ops::from_ucs4(g_clef) + "-" + muse::text_ops::from_ucs4(g_clef) + "-" + muse::text_ops::from_ucs4(g_clef);
    EXPECT_TRUE(muse::text_ops::contains_char(dup, g_clef));
    EXPECT_EQ(muse::text_ops::count(dup, g_clef), 3);
    EXPECT_EQ(muse::text_ops::find_char(dup, g_clef), 0u);
    EXPECT_EQ(muse::text_ops::find_char(dup, g_clef, 1), 5u);
    EXPECT_EQ(muse::text_ops::rfind_char(dup, g_clef), 10u);
    EXPECT_EQ(muse::text_ops::split(dup, g_clef).size(), 4u);

    loia::String removed = dup;
    muse::text_ops::remove_first_char(removed, g_clef);
    EXPECT_EQ(muse::text_ops::count(removed, g_clef), 2);
    EXPECT_EQ(muse::text_ops::find_char(removed, g_clef), 1u);

    loia::String removed_bmp("a=b=c");
    muse::text_ops::remove_first_char(removed_bmp, U'=');
    EXPECT_EQ(removed_bmp, "ab=c");
    muse::text_ops::remove_first_char(removed_bmp, U'=');
    EXPECT_EQ(removed_bmp, "abc");

    loia::String replaced = dup;
    muse::text_ops::replace_char(replaced, g_clef, f_clef);
    EXPECT_EQ(muse::text_ops::count(replaced, g_clef), 0);
    EXPECT_EQ(muse::text_ops::count(replaced, f_clef), 3);

    // text_ops codepoint & UTF-8 prefix helpers.
    EXPECT_TRUE(muse::text_ops::is_musicxml_space(U'\u00A0'));
    EXPECT_FALSE(muse::text_ops::is_musicxml_space(U'\U00010020'));
    EXPECT_TRUE(muse::text_ops::is_line_break(U'\u2028'));
    EXPECT_TRUE(muse::text_ops::is_line_break(U'\u2029'));
    EXPECT_FALSE(muse::text_ops::is_line_break(U'\U0001000A'));
    EXPECT_EQ(muse::text_ops::consume_musicxml_space("\u00A0x"), 2u);
    EXPECT_EQ(muse::text_ops::consume_musicxml_space("x"), 0u);
    EXPECT_EQ(muse::text_ops::find_line_break("ab\u2028cd"), 2u);
    EXPECT_EQ(muse::text_ops::find_line_break("abcd"), muse::nidx);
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
    format.set_font_family("Edwin");
    format.set_font_size(12.0);
    format.set_bold(false);

    // Single-fragment inline state
    block.append(format, "Allegro");
    ASSERT_EQ(block.fragments().size(), 1u);
    EXPECT_EQ(block.columns(), 7u);

    // Mid-fragment split with a different format forces SmallVector spill (1 -> 3 fragments)
    format.set_bold(true);
    block.insert(3, format, "XX");
    ASSERT_EQ(block.fragments().size(), 3u);
    EXPECT_EQ(block.fragments()[0].text, "All");
    EXPECT_FALSE(block.fragments()[0].format.bold());
    EXPECT_EQ(block.fragments()[1].text, "XX");
    EXPECT_TRUE(block.fragments()[1].format.bold());
    EXPECT_EQ(block.fragments()[2].text, "egro");
    EXPECT_FALSE(block.fragments()[2].format.bold());

    // Middle change_format splits fragment 2 ("egro") into 3 fragments ("e", "gr", "o")
    block.change_format(FormatId::ITALIC, true, 6, 2);
    ASSERT_EQ(block.fragments().size(), 5u);
    EXPECT_EQ(block.fragments()[2].text, "e");
    EXPECT_FALSE(block.fragments()[2].format.italic());
    EXPECT_EQ(block.fragments()[3].text, "gr");
    EXPECT_TRUE(block.fragments()[3].format.italic());
    EXPECT_EQ(block.fragments()[4].text, "o");
    EXPECT_FALSE(block.fragments()[4].format.italic());

    // Left split on fragment 0 ("All" -> "A" bold + "ll" plain)
    block.change_format(FormatId::UNDERLINE, true, 0, 1);
    ASSERT_EQ(block.fragments().size(), 6u);
    EXPECT_EQ(block.fragments()[0].text, "A");
    EXPECT_TRUE(block.fragments()[0].format.underline());
    EXPECT_EQ(block.fragments()[1].text, "ll");
    EXPECT_FALSE(block.fragments()[1].format.underline());
    EXPECT_EQ(block.columns(), 9u);
}

TEST(StringValue, NumberParsingAndFormattingBounds) {
    bool ok = false;
    EXPECT_EQ(muse::text_ops::to_int("2147483647", &ok), loia::max_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(muse::text_ops::to_int("-2147483648", &ok), loia::min_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(muse::text_ops::to_int("2147483648", &ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(muse::text_ops::to_int("-2147483649", &ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(muse::text_ops::to_int("4294967296", &ok), 0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(muse::text_ops::to_u_int("0", &ok), 0u);
    EXPECT_TRUE(ok);
    EXPECT_EQ(muse::text_ops::to_u_int("4294967295", &ok), loia::max_value<unsigned int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(muse::text_ops::to_u_int("-1", &ok), 0u);
    EXPECT_FALSE(ok);
    EXPECT_EQ(muse::text_ops::to_u_int("4294967296", &ok), 0u);
    EXPECT_FALSE(ok);

    EXPECT_DOUBLE_EQ(muse::text_ops::to_double("0x1p2", &ok), 4.0);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(muse::text_ops::to_double("-0x1.8p1", &ok), -3.0);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(muse::text_ops::to_double("1e999", &ok), 0.0);
    EXPECT_FALSE(ok);
    EXPECT_DOUBLE_EQ(muse::text_ops::to_double("bad", &ok), 0.0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(muse::text_ops::number(42), "42");
    EXPECT_EQ(muse::text_ops::number(255, 16), "ff");
    EXPECT_EQ(muse::text_ops::number(-1, 16), "ffffffff");
    EXPECT_EQ(muse::text_ops::number(5, 2), "101");
    EXPECT_EQ(muse::text_ops::number(35, 36), "z");
#ifdef NDEBUG
    EXPECT_EQ(muse::text_ops::number(42, 1), "42");
    EXPECT_EQ(muse::text_ops::number(42, 99), "42");
#endif
}

namespace {
namespace mx = mu::iex::musicxml;

std::string utf16_bytes(std::u16string_view units, bool little_endian, bool bom = false) {
    std::string bytes;
    const auto put = [&](char16_t unit) {
        const char low = static_cast<char>(unit & 0xFF);
        const char high = static_cast<char>(unit >> 8);
        bytes.push_back(little_endian ? low : high);
        bytes.push_back(little_endian ? high : low);
    };
    if (bom) put(u'\uFEFF');
    for (const char16_t unit : units) put(unit);
    return bytes;
}

loia::StrView view_of(const std::string &bytes) { return {bytes.data(), bytes.size()}; }

std::vector<std::string> texts_of(const loia::Vec<TextFragment> &fragments) {
    std::vector<std::string> texts;
    for (const TextFragment &fragment : fragments) texts.emplace_back(fragment.text.data(), fragment.text.size());
    return texts;
}
} // namespace

TEST(Utf8Text, TrimmedStripsUnicodeSpacesOnly) {
    EXPECT_EQ(muse::text_ops::trim_unicode(" \t\u00A0\u3000\u2028日本\u00A0語\u2029\u3000\u00A0 \n"), "日本\u00A0語");
    EXPECT_EQ(muse::text_ops::trim_unicode("\u00A0\u3000 "), "");
    // U+3001 and U+00A1 differ from U+3000 and U+00A0 only in their last byte.
    EXPECT_EQ(muse::text_ops::trim_unicode("\u3001a\u3001"), "\u3001a\u3001");
    EXPECT_EQ(muse::text_ops::trim_unicode("\u00A1a\u00A1"), "\u00A1a\u00A1");
    EXPECT_EQ(muse::text_ops::trim_unicode("\u200Ba\u200B"), "\u200Ba\u200B");
}

TEST(Utf8Text, CaseInsensitiveSearchMatchesAcrossMultibyteScalars) {
    const loia::String text("Très VITE \u2013 日本語 \U0001D11E Ré");
    EXPECT_TRUE(muse::text_ops::contains_ignore_case(text, "vite \u2013 日本語"));
    EXPECT_TRUE(muse::text_ops::starts_with_ignore_case(text, "très"));
    EXPECT_TRUE(muse::text_ops::ends_with_ignore_case(text, "\U0001D11E ré"));
    EXPECT_TRUE(muse::text_ops::equals_ignore_case("STRASSE 日", "strasse 日"));
    EXPECT_FALSE(muse::text_ops::equals_ignore_case("STRASSE 日", "strasse 本"));
    EXPECT_EQ(muse::text_ops::arg("%1\u2013%2", loia::String("日"), loia::String("\U0001D11E")), "日\u2013\U0001D11E");
    EXPECT_EQ(muse::text_ops::from_ascii("Stra\xDF"
                                         "e",
                                         6),
              "Straße");
}

TEST(Utf8Text, XmlEntitiesDecodeSupplementaryScalarsAndNul) {
    const loia::String decoded = muse::text_ops::decode_xml_entities("日&#119070;本&#9837;&#1114111;");
    EXPECT_EQ(decoded, "日\U0001D11E本\u266D\U0010FFFF");
    EXPECT_EQ(muse::text_ops::codepoint_count(decoded), 5u);
    EXPECT_TRUE(loia::utf8::is_valid(decoded.view()));
    // A surrogate or out-of-range reference stays literal rather than becoming ill-formed UTF-8.
    EXPECT_EQ(muse::text_ops::decode_xml_entities("&#55357;&#56832;&#1114112;"), "&#55357;&#56832;&#1114112;");

    const loia::String nul = muse::text_ops::decode_xml_entities("a&#0;b");
    EXPECT_EQ(nul.view(), loia::StrView("a\0b", 3));
    EXPECT_EQ(muse::text_ops::codepoint_count(nul), 3u);
    // XML 1.0 has no NUL: serialization drops it and keeps what follows.
    EXPECT_EQ(muse::text_ops::xml_escape(nul), "ab");
    EXPECT_EQ(muse::XmlStreamWriter::escape_string(nul.view()), "ab");

    const loia::String raw(loia::StrView("a\0\U0001D11E", 6));
    EXPECT_EQ(raw.size(), 6u);
    EXPECT_EQ(muse::text_ops::decode_at(raw, 2).cp, U'\U0001D11E');
    EXPECT_EQ(muse::text_ops::xml_escape(raw), "a\U0001D11E");
}

TEST(Utf8Text, Utf16CodecReplacesBrokenSurrogatesAndOddTail) {
    constexpr char16_t high = 0xD834;
    constexpr char16_t low = 0xDD1E;
    for (const bool little_endian : {true, false}) {
        SCOPED_TRACE(little_endian ? "UTF-16LE" : "UTF-16BE");
        const auto decode_bytes = [&](const std::string &bytes) {
            return little_endian ? muse::text_ops::utf16le_to_utf8(view_of(bytes)) : muse::text_ops::utf16be_to_utf8(view_of(bytes));
        };
        const auto decode = [&](const std::u16string &units, bool bom = false) {
            return decode_bytes(utf16_bytes(units, little_endian, bom));
        };
        EXPECT_EQ(decode(u"日本語 B\u266D C\u266F \U0001D11E"), "日本語 B\u266D C\u266F \U0001D11E");
        EXPECT_EQ(decode(u"\U0001D11E\u00A0\u3000", true), "\U0001D11E\u00A0\u3000");
        EXPECT_EQ(decode({u'a', high, u'b'}), "a\uFFFDb");
        EXPECT_EQ(decode({u'a', low, u'b'}), "a\uFFFDb");
        EXPECT_EQ(decode({u'a', high}), "a\uFFFD");
        EXPECT_EQ(decode({high, high, low}), "\uFFFD\U0001D11E");
        EXPECT_EQ(decode({low, high}), "\uFFFD\uFFFD");
        EXPECT_EQ(decode_bytes(utf16_bytes(u"a", little_endian) + "b"), "a\uFFFD");
        EXPECT_EQ(decode_bytes(utf16_bytes(std::u16string{high}, little_endian) + "b"), "\uFFFD\uFFFD");
        EXPECT_EQ(decode_bytes("a"), "\uFFFD");
        EXPECT_EQ(decode_bytes(""), "");
        for (const std::u16string &units : {std::u16string{high}, std::u16string{low, low}, std::u16string{u'x', high, high}}) {
            EXPECT_TRUE(loia::utf8::is_valid(decode(units).view()));
        }
    }
}

TEST(Utf8Text, XmlEncodingIsDetectedFromBomOrFirstUnit) {
    using Encoding = muse::text_ops::XmlEncoding;
    const auto detect = [](const std::string &bytes) { return muse::text_ops::xml_encoding(view_of(bytes)); };
    EXPECT_EQ(detect("<?xml"), Encoding::UTF_8);
    EXPECT_EQ(detect("\xEF\xBB\xBF<a/>"), Encoding::UTF_8);
    for (const bool bom : {false, true}) {
        EXPECT_EQ(detect(utf16_bytes(u"<?xml", true, bom)), Encoding::UTF_16LE);
        EXPECT_EQ(detect(utf16_bytes(u"<?xml", false, bom)), Encoding::UTF_16BE);
    }
}

TEST(Utf8Text, XmlReaderDecodesUtf16LeAndBe) {
    const std::u16string document = u"<?xml version=\"1.0\" encoding=\"UTF-16\"?><r a=\"日\u266D\U0001D11E\">\u00E9\U0001D11E\u00A0本</r>";
    std::u16string broken = u"<r>a";
    broken.push_back(char16_t(0xD834));
    broken += u"b</r>";
    for (const bool little_endian : {true, false}) {
        for (const bool bom : {false, true}) {
            SCOPED_TRACE(loia::format("little_endian={} bom={}", little_endian, bom).c_str());
            const std::string bytes = utf16_bytes(document, little_endian, bom);
            muse::XmlStreamReader reader(view_of(bytes));
            ASSERT_TRUE(reader.read_next_start_element()) << reader.error_string().c_str();
            EXPECT_TRUE(reader.name() == "r");
            EXPECT_EQ(reader.attribute("a"), "日\u266D\U0001D11E");
            EXPECT_EQ(reader.read_text(), "\u00E9\U0001D11E\u00A0本");
            EXPECT_FALSE(reader.is_error());

            const std::string broken_bytes = utf16_bytes(broken, little_endian, bom);
            muse::XmlStreamReader broken_reader(view_of(broken_bytes));
            ASSERT_TRUE(broken_reader.read_next_start_element());
            EXPECT_EQ(broken_reader.read_text(), "a\uFFFDb");
        }
    }
}

TEST(Utf8Text, XmlWriterEscapesScalarsAndRepairsInvalidBytes) {
    using muse::XmlStreamWriter;
    EXPECT_EQ(XmlStreamWriter::escape_string("日<\U0001D11E>&\"é\u00A0"), "日&lt;\U0001D11E&gt;&amp;&quot;é\u00A0");
    EXPECT_EQ(XmlStreamWriter::escape_string("日 <é", true), "日 &lt;é");
    // One U+FFFD per maximal ill-formed subpart (Unicode 3.9, U+FFFD substitution).
    EXPECT_EQ(XmlStreamWriter::escape_string("a\xFFz"), "a\uFFFDz");
    EXPECT_EQ(XmlStreamWriter::escape_string("a\xE6\x97"), "a\uFFFD");
    EXPECT_EQ(XmlStreamWriter::escape_string("\xED\xA0\x80"), "\uFFFD\uFFFD\uFFFD");
    EXPECT_EQ(XmlStreamWriter::escape_string("\xC0\xAF"), "\uFFFD\uFFFD");
    EXPECT_EQ(XmlStreamWriter::escape_string("\xF4\x90\x80\x80"), "\uFFFD\uFFFD\uFFFD\uFFFD");

    loia::Vec<loia::u8> out;
    auto buffer = muse::io::Buffer::opened(muse::io::IODevice::WRITE_ONLY, &out);
    {
        XmlStreamWriter xml(&buffer);
        xml.element("t", {{"a", loia::String("日\"\U0001D11E")}}, loia::String("<é\xFF>"));
    }
    EXPECT_EQ(std::string(reinterpret_cast<const char *>(out.data()), out.size()), "<t a=\"日&quot;\U0001D11E\">&lt;é\uFFFD&gt;</t>\n");
}

TEST(Utf8Text, TextFragmentColumnsAndSplitCountScalars) {
    TextFragment fragment("日本\U0001D11E語é");
    EXPECT_EQ(fragment.columns(), 5);
    TextFragment tail = fragment.split(3);
    EXPECT_EQ(fragment.text, "日本\U0001D11E");
    EXPECT_EQ(tail.text, "語é");
    EXPECT_EQ(fragment.columns(), 3);
    EXPECT_EQ(tail.columns(), 2);
    EXPECT_TRUE(tail.split(0).text.empty());
    EXPECT_TRUE(tail.split(2).text.empty());
    EXPECT_EQ(tail.text, "語é");

    CharFormat plain;
    plain.set_font_family("Edwin");
    plain.set_font_size(10.0);
    CharFormat bold = plain;
    bold.set_bold(true);

    TextBlock block;
    block.append(plain, "日本語abc\U0001D11E");
    EXPECT_EQ(block.columns(), 7u);
    block.insert(2, bold, "\u266D");
    ASSERT_EQ(block.fragments().size(), 3u);
    EXPECT_EQ(block.fragments()[0].text, "日本");
    EXPECT_EQ(block.fragments()[1].text, "\u266D");
    EXPECT_EQ(block.fragments()[2].text, "語abc\U0001D11E");
    EXPECT_EQ(block.columns(), 8u);

    // Column 4 is the 'a' after 語; the same format extends that fragment in place.
    block.insert(4, plain, "\U0001D122");
    ASSERT_EQ(block.fragments().size(), 3u);
    EXPECT_EQ(block.fragments()[2].text, "語\U0001D122abc\U0001D11E");
    ASSERT_NE(block.fragment(4), nullptr);
    EXPECT_EQ(block.fragment(4)->text, "語\U0001D122abc\U0001D11E");
    ASSERT_NE(block.fragment(2), nullptr);
    EXPECT_EQ(block.fragment(2)->text, "\u266D");

    // Column 8 is the final G clef.
    block.change_format(FormatId::ITALIC, true, 8, 1);
    ASSERT_EQ(block.fragments().size(), 4u);
    EXPECT_EQ(block.fragments()[2].text, "語\U0001D122abc");
    EXPECT_FALSE(block.fragments()[2].format.italic());
    EXPECT_EQ(block.fragments()[3].text, "\U0001D11E");
    EXPECT_TRUE(block.fragments()[3].format.italic());
    EXPECT_EQ(block.columns(), 9u);
}

TEST(Utf8Text, TextScanUnicodeSpacesAndLineBreaks) {
    using namespace muse::text_ops;
    EXPECT_EQ(consume_musicxml_space("\u3000x"), 3u);
    EXPECT_EQ(consume_musicxml_space("\u3001x"), 0u);
    EXPECT_EQ(consume_musicxml_space("\u00A1x"), 0u);
    EXPECT_EQ(find_line_break("日本\u2029x"), 6u);
    EXPECT_EQ(find_line_break("日本\u2027x\u202A"), muse::nidx);
    EXPECT_EQ(trim_ascii_start(" \t\u00A0x"), loia::StrView("\u00A0x"));
    // FULLWIDTH DIGIT THREE is not an ASCII digit.
    EXPECT_EQ(digit_count("12\uFF13"), 2u);
}

TEST(Utf8Text, MusicXmlTextHelpersScanMultibyteNeighbors) {
    EXPECT_TRUE(mx::matches_fingering("\u30001\u20132\n\u00A0p"));
    // EM DASH shares its first two bytes with EN DASH; FULLWIDTH DIGIT ONE is not a finger number.
    EXPECT_FALSE(mx::matches_fingering("1\u20142"));
    EXPECT_FALSE(mx::matches_fingering("\uFF11"));

    const auto [clarinet, clarinet_trait] = mx::process_instr_name("Clarinet\u00A0in\u3000B\u266D");
    EXPECT_EQ(clarinet, "Clarinet");
    EXPECT_EQ(clarinet_trait, "B\u266D");
    const auto [dizi, dizi_trait] = mx::process_instr_name("笛子 in D");
    EXPECT_EQ(dizi, "笛子");
    EXPECT_EQ(dizi_trait, "D");
    const auto [erhu, erhu_trait] = mx::process_instr_name("二胡 (1)");
    EXPECT_EQ(erhu, "二胡 ");
    EXPECT_TRUE(erhu_trait.empty());
    const auto [violin, violin_trait] = mx::process_instr_name("Violin \u2013 Solo");
    EXPECT_EQ(violin, "Violin \u2013 Solo");
    EXPECT_TRUE(violin_trait.empty());

    EXPECT_EQ(mx::parse_repeat_direction("dal segno ii (第二次) al fine").type, loia::StrView("dalSegnoAlFine"));
    // A parenthesized remark may not span a line or paragraph separator.
    EXPECT_TRUE(mx::parse_repeat_direction("dal segno ii (第\u2028次) al fine").type.empty());

    loia::String nbsp = "\U0001D11E\u00A0q\u00A0=\u00A090";
    auto tempo = mx::substitute_tempo_note(nbsp, true, "");
    ASSERT_TRUE(tempo);
    EXPECT_DOUBLE_EQ(*tempo, 90.0);
    EXPECT_EQ(nbsp, "\U0001D11E\u00A0<sym>metNoteQuarterUp</sym>\u00A0=\u00A090");

    loia::String separated = "Très\u2028q = 60";
    tempo = mx::substitute_tempo_note(separated, true, "");
    ASSERT_TRUE(tempo);
    EXPECT_DOUBLE_EQ(*tempo, 60.0);
    EXPECT_EQ(separated, "Très\u2028<sym>metNoteQuarterUp</sym> = 60");

    // A dotted quarter at 72 is 108 quarter notes per minute.
    loia::String met_times = "日本語 Œ. = 72";
    tempo = mx::substitute_tempo_note(met_times, false, "MetTimes Plain");
    ASSERT_TRUE(tempo);
    EXPECT_DOUBLE_EQ(*tempo, 108.0);
    EXPECT_EQ(met_times, "日本語 <sym>metNoteQuarterUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 72");
}

TEST(Utf8Text, MusicXmlFragmentSplitCountsScalars) {
    const auto in = loia::Vec<TextFragment>::of(TextFragment("\U0001D11E日本 "), TextFragment("("), TextFragment("\uECA5 = 120"),
                                                TextFragment(")"), TextFragment(" très"));
    using Texts = std::vector<std::string>;
    loia::Vec<TextFragment> left, mid, right;

    ASSERT_TRUE(mx::MScoreTextToMusicXml::split(in, 4, 9, left, mid, right));
    EXPECT_EQ(texts_of(left), (Texts{"\U0001D11E日本 "}));
    EXPECT_EQ(texts_of(mid), (Texts{"(", "\uECA5 = 120", ")"}));
    EXPECT_EQ(texts_of(right), (Texts{" très"}));

    ASSERT_TRUE(mx::MScoreTextToMusicXml::split(in, 2, 3, left, mid, right));
    EXPECT_EQ(texts_of(left), (Texts{"\U0001D11E日"}));
    EXPECT_EQ(texts_of(mid), (Texts{"本 ", "("}));
    EXPECT_EQ(texts_of(right), (Texts{"\uECA5 = 120", ")", " très"}));

    ASSERT_TRUE(mx::MScoreTextToMusicXml::split(in, 0, 1, left, mid, right));
    EXPECT_TRUE(left.empty());
    EXPECT_EQ(texts_of(mid), (Texts{"\U0001D11E"}));
    EXPECT_EQ(texts_of(right), (Texts{"日本 ", "(", "\uECA5 = 120", ")", " très"}));
}

TEST(Utf8Text, PitchNamesKeepWholeAccidentalScalars) {
    // MIDI 61 is C sharp / D flat above middle C; MIDI 1 and 10 lie in octave -1.
    EXPECT_EQ(pitch2string(61, false), "c\u266F4");
    EXPECT_EQ(pitch2string(61, true), "d\u266D4");
    EXPECT_EQ(pitch2string(1, false), "C\u266F-1");
    EXPECT_EQ(string2pitch("c\u266F4"), 61);
    EXPECT_EQ(string2pitch("D\u266D4"), 61);
    EXPECT_EQ(string2pitch("B\u266D-1"), 10);
    EXPECT_EQ(string2pitch("c\u266F"), -1);
    EXPECT_EQ(string2pitch("\u266F4"), -1);
    EXPECT_EQ(string2pitch("c\u266E4"), -1);

    EXPECT_EQ(convert_pitch_string_flats_and_sharps_to_unicode("Bb"), "B\u266D");
    EXPECT_EQ(convert_pitch_string_flats_and_sharps_to_unicode("F#"), "F\u266F");
    EXPECT_EQ(convert_pitch_string_flats_and_sharps_to_unicode("EBB"), "E\u266D\u266D");
    EXPECT_EQ(convert_pitch_string_flats_and_sharps_to_unicode("é#"), "é\u266F");

    EXPECT_EQ(tpc_user_name(TPC_B_B, 70), "B\u266D4");
    EXPECT_EQ(tpc_user_name(TPC_F_S, 66), "F\u266F4");
}

TEST(Utf8Text, FrenchReConsumesBothBytesOfEAcute) {
    NoteCaseType note_case = NoteCaseType::AUTO;
    size_t idx = 0;
    EXPECT_EQ(convert_note("Ré", NoteSpellingType::FRENCH, note_case, idx), TPC_D);
    EXPECT_EQ(idx, 3u);
    EXPECT_EQ(convert_note("Réb7", NoteSpellingType::FRENCH, note_case, idx), TPC_D_B);
    EXPECT_EQ(idx, 4u);
    EXPECT_EQ(convert_note("ré#", NoteSpellingType::FRENCH, note_case, idx), TPC_D_S);
    EXPECT_EQ(idx, 4u);
    EXPECT_EQ(convert_note("Reb", NoteSpellingType::SOLFEGGIO, note_case, idx), TPC_D_B);
    EXPECT_EQ(idx, 3u);

    EXPECT_EQ(tpc2name(TPC_D, NoteSpellingType::FRENCH, NoteCaseType::CAPITAL), "Ré");
    EXPECT_EQ(tpc2name(TPC_D_B, NoteSpellingType::FRENCH, NoteCaseType::AUTO), "Réb");
    EXPECT_EQ(tpc2name(TPC_D, NoteSpellingType::FRENCH, NoteCaseType::LOWER), "ré");
}

TEST(Utf8Text, FromUtf8RepairsIllFormedSequencesAndPreservesEmbeddedNul) {
    const loia::StrView with_nul("a\0日\U0001D11E", 9);
    const loia::String preserved = muse::text_ops::from_utf8(with_nul);
    EXPECT_EQ(preserved.view(), with_nul);
    EXPECT_EQ(preserved.size(), 9u);

    EXPECT_TRUE(muse::text_ops::from_utf8(static_cast<const char *>(nullptr)).empty());

    const loia::String from_cstr = muse::text_ops::from_utf8("Caf\xE9");
    EXPECT_TRUE(loia::utf8::is_valid(from_cstr.view()));
    EXPECT_EQ(from_cstr, "Caf\uFFFD");

    const loia::String from_view = muse::text_ops::from_utf8(loia::StrView("\xF0\x9D\x84 fin", 7));
    EXPECT_TRUE(loia::utf8::is_valid(from_view.view()));
    EXPECT_EQ(from_view, "\uFFFD fin");

    const loia::u8 raw_bytes[] = {'P', 'n', 'o', ' ', 0xFF};
    const loia::String from_bytes = muse::text_ops::from_utf8(loia::Span<const loia::u8>(raw_bytes));
    EXPECT_TRUE(loia::utf8::is_valid(from_bytes.view()));
    EXPECT_EQ(from_bytes, "Pno \uFFFD");
}

TEST(Utf8Text, NashvilleFunction2TpcHandlesAsciiAndUnicodeAccidentals) {
    struct Case {
        const char *input;
        int expected_tpc;
        size_t expected_idx;
        const char *expected_tail;
    };

    const Case cases[] = {
        {"3", TPC_E, 1u, ""},      {"♭3", TPC_E_B, 4u, ""},     {"♯4", TPC_F_S, 4u, ""},       {"♭♭7", TPC_B_BB, 7u, ""},
        {"♯♯4", TPC_F_SS, 7u, ""}, {"b3", TPC_E_B, 2u, ""},     {"#4", TPC_F_S, 2u, ""},       {"##4", TPC_F_SS, 3u, ""},
        {"bb7", TPC_B_BB, 3u, ""}, {"♭3m7", TPC_E_B, 4u, "m7"}, {"♮3", TPC_INVALID, 0u, "♮3"}, {"♭", TPC_INVALID, 0u, "♭"},
        {"", TPC_INVALID, 0u, ""}, {"0", TPC_INVALID, 0u, "0"}, {"♭0", TPC_INVALID, 0u, "♭0"},
    };

    for (const Case &c : cases) {
        SCOPED_TRACE(c.input);
        const loia::String input(c.input);
        size_t idx = 99u;
        EXPECT_EQ(function2_tpc(input, Key::C, idx), c.expected_tpc);
        EXPECT_EQ(idx, c.expected_idx);
        const loia::String tail(muse::text_ops::mid(input, idx));
        EXPECT_TRUE(loia::utf8::is_valid(tail.view()));
        EXPECT_FALSE(muse::text_ops::contains_char(tail, muse::text_ops::SpecialChar::REPLACEMENT_CHARACTER));
        EXPECT_EQ(tail, c.expected_tail);
    }
}

namespace {
PropertyFlags pattern_flag(loia::usize index, loia::usize phase) {
    static constexpr PropertyFlags kFlags[3] = {PropertyFlags::NOSTYLE, PropertyFlags::UNSTYLED, PropertyFlags::STYLED};
    return kFlags[(index + phase) % 3u];
}
} // namespace

TEST(PropertyFlagsStorage, InlineCapacityAndBitIsolation) {
    static_assert(sizeof(PropertyFlagsStorage) == sizeof(void *));
    static_assert(std::is_nothrow_move_constructible_v<PropertyFlagsStorage>);
    static_assert(std::is_nothrow_move_assignable_v<PropertyFlagsStorage>);
    static_assert(std::is_nothrow_destructible_v<PropertyFlagsStorage>);

    PropertyFlagsStorage empty_storage;
    EXPECT_TRUE(empty_storage.empty());
    EXPECT_FALSE(empty_storage.is_inline());
    EXPECT_FALSE(empty_storage.is_heap());
    EXPECT_EQ(empty_storage.get(0), PropertyFlags::NOSTYLE);
    empty_storage.set(0, PropertyFlags::STYLED);
    EXPECT_TRUE(empty_storage.empty());
    EXPECT_EQ(empty_storage.get(0), PropertyFlags::NOSTYLE);

    for (const loia::usize count : {loia::usize{1}, loia::usize{16}, PropertyFlagsStorage::inline_capacity}) {
        PropertyFlagsStorage s;
        s.reset(count, PropertyFlags::STYLED);
        EXPECT_TRUE(s.is_inline());
        EXPECT_FALSE(s.is_heap());
        for (loia::usize i = 0; i < count; ++i) {
            EXPECT_EQ(s.get(i), PropertyFlags::STYLED) << "count=" << count << " i=" << i;
        }
        EXPECT_EQ(s.get(count), PropertyFlags::NOSTYLE);
        EXPECT_EQ(s.get(PropertyFlagsStorage::inline_capacity), PropertyFlags::NOSTYLE);
    }

    PropertyFlagsStorage s;
    s.reset(PropertyFlagsStorage::inline_capacity, PropertyFlags::NOSTYLE);
    ASSERT_TRUE(s.is_inline());
    for (loia::usize i = 0; i < PropertyFlagsStorage::inline_capacity; ++i) {
        s.set(i, pattern_flag(i, 0));
    }
    for (loia::usize i = 0; i < PropertyFlagsStorage::inline_capacity; ++i) {
        EXPECT_EQ(s.get(i), pattern_flag(i, 0)) << "i=" << i;
    }

    // Mutating each slot must leave adjacent slots intact across the full 31-slot inline word.
    for (loia::usize i = 0; i < PropertyFlagsStorage::inline_capacity; ++i) {
        const PropertyFlags before_prev = i > 0 ? s.get(i - 1) : PropertyFlags::NOSTYLE;
        const PropertyFlags before_next = i + 1 < PropertyFlagsStorage::inline_capacity ? s.get(i + 1) : PropertyFlags::NOSTYLE;
        const PropertyFlags next_val = pattern_flag(i, 1);
        s.set(i, next_val);
        EXPECT_EQ(s.get(i), next_val) << "i=" << i;
        if (i > 0) EXPECT_EQ(s.get(i - 1), before_prev) << "i=" << i;
        if (i + 1 < PropertyFlagsStorage::inline_capacity) EXPECT_EQ(s.get(i + 1), before_next) << "i=" << i;
    }

    // Out-of-bounds writes must not corrupt the highest inline slot.
    const PropertyFlags last_before = s.get(PropertyFlagsStorage::inline_capacity - 1);
    s.set(PropertyFlagsStorage::inline_capacity, PropertyFlags::STYLED);
    s.set(64, PropertyFlags::UNSTYLED);
    EXPECT_EQ(s.get(PropertyFlagsStorage::inline_capacity - 1), last_before);
    EXPECT_EQ(s.get(PropertyFlagsStorage::inline_capacity), PropertyFlags::NOSTYLE);

    // Copy and move semantics in inline mode.
    PropertyFlagsStorage copy(s);
    ASSERT_TRUE(copy.is_inline());
    copy.set(0, PropertyFlags::NOSTYLE);
    copy.set(30, PropertyFlags::UNSTYLED);
    EXPECT_EQ(s.get(0), pattern_flag(0, 1));
    EXPECT_EQ(s.get(30), pattern_flag(30, 1));

    PropertyFlagsStorage moved(loia::move(copy));
    EXPECT_TRUE(copy.empty());
    EXPECT_TRUE(moved.is_inline());
    EXPECT_EQ(moved.get(0), PropertyFlags::NOSTYLE);
    EXPECT_EQ(moved.get(30), PropertyFlags::UNSTYLED);
}

TEST(PropertyFlagsStorage, HeapOverflowAndModeTransitions) {
    for (const loia::usize count : {loia::usize{32}, loia::usize{40}, loia::usize{48}, loia::usize{64}, loia::usize{80}}) {
        PropertyFlagsStorage s;
        s.reset(count, PropertyFlags::STYLED);
        ASSERT_TRUE(s.is_heap()) << "count=" << count;
        ASSERT_FALSE(s.is_inline()) << "count=" << count;
        for (loia::usize i = 0; i < count; ++i) {
            EXPECT_EQ(s.get(i), PropertyFlags::STYLED) << "count=" << count << " i=" << i;
        }
        EXPECT_EQ(s.get(count), PropertyFlags::NOSTYLE);
        EXPECT_EQ(s.get(count + 17), PropertyFlags::NOSTYLE);

        for (loia::usize i = 0; i < count; ++i) {
            s.set(i, pattern_flag(i, 2));
        }
        for (loia::usize i = 0; i < count; ++i) {
            EXPECT_EQ(s.get(i), pattern_flag(i, 2)) << "count=" << count << " i=" << i;
        }
        s.set(count, PropertyFlags::UNSTYLED);
        EXPECT_EQ(s.get(count), PropertyFlags::NOSTYLE);
        EXPECT_EQ(s.get(count - 1), pattern_flag(count - 1, 2));
    }

    // Deep copy and assignment across inline <-> heap and different heap sizes.
    PropertyFlagsStorage heap48;
    heap48.reset(48, PropertyFlags::NOSTYLE);
    for (loia::usize i = 0; i < 48; ++i) {
        heap48.set(i, pattern_flag(i, 1));
    }
    PropertyFlagsStorage copied(heap48);
    ASSERT_TRUE(copied.is_heap());
    copied.set(31, PropertyFlags::NOSTYLE);
    copied.set(32, PropertyFlags::NOSTYLE);
    EXPECT_EQ(heap48.get(31), pattern_flag(31, 1));
    EXPECT_EQ(heap48.get(32), pattern_flag(32, 1));

    // Self-assignment must preserve all entries.
    PropertyFlagsStorage &self_ref = heap48;
    heap48 = self_ref;
    ASSERT_TRUE(heap48.is_heap());
    for (loia::usize i = 0; i < 48; ++i) {
        EXPECT_EQ(heap48.get(i), pattern_flag(i, 1));
    }

    // Exercise every mode transition: empty -> inline -> heap -> heap (same words) -> heap (grow) -> inline -> heap -> empty.
    PropertyFlagsStorage t;
    t.reset(16, PropertyFlags::UNSTYLED);
    ASSERT_TRUE(t.is_inline());
    EXPECT_EQ(t.get(15), PropertyFlags::UNSTYLED);

    t.reset(48, PropertyFlags::STYLED);
    ASSERT_TRUE(t.is_heap());
    EXPECT_EQ(t.get(0), PropertyFlags::STYLED);
    EXPECT_EQ(t.get(47), PropertyFlags::STYLED);
    EXPECT_EQ(t.get(48), PropertyFlags::NOSTYLE);

    t.reset(40, PropertyFlags::UNSTYLED);
    ASSERT_TRUE(t.is_heap());
    EXPECT_EQ(t.get(39), PropertyFlags::UNSTYLED);
    EXPECT_EQ(t.get(40), PropertyFlags::NOSTYLE);

    t.reset(80, PropertyFlags::STYLED);
    ASSERT_TRUE(t.is_heap());
    t.set(63, PropertyFlags::NOSTYLE);
    t.set(64, PropertyFlags::UNSTYLED);
    EXPECT_EQ(t.get(62), PropertyFlags::STYLED);
    EXPECT_EQ(t.get(63), PropertyFlags::NOSTYLE);
    EXPECT_EQ(t.get(64), PropertyFlags::UNSTYLED);
    EXPECT_EQ(t.get(79), PropertyFlags::STYLED);
    EXPECT_EQ(t.get(80), PropertyFlags::NOSTYLE);

    // Copy-assign heap -> inline, then inline -> heap, then heap -> heap (shrink words).
    PropertyFlagsStorage dst;
    dst.reset(8, PropertyFlags::STYLED);
    dst = t;
    ASSERT_TRUE(dst.is_heap());
    EXPECT_EQ(dst.get(63), PropertyFlags::NOSTYLE);
    EXPECT_EQ(dst.get(64), PropertyFlags::UNSTYLED);

    dst = copied;
    ASSERT_TRUE(dst.is_heap());
    EXPECT_EQ(dst.get(31), PropertyFlags::NOSTYLE);
    EXPECT_EQ(dst.get(47), pattern_flag(47, 1));
    EXPECT_EQ(dst.get(48), PropertyFlags::NOSTYLE);

    t.reset(20, PropertyFlags::UNSTYLED);
    ASSERT_TRUE(t.is_inline());
    for (loia::usize i = 0; i < 20; ++i) {
        EXPECT_EQ(t.get(i), PropertyFlags::UNSTYLED);
    }
    EXPECT_EQ(t.get(20), PropertyFlags::NOSTYLE);

    dst = t;
    ASSERT_TRUE(dst.is_inline());
    EXPECT_EQ(dst.get(19), PropertyFlags::UNSTYLED);

    t.reset(32, PropertyFlags::STYLED);
    ASSERT_TRUE(t.is_heap());
    EXPECT_EQ(t.get(31), PropertyFlags::STYLED);
    EXPECT_EQ(t.get(32), PropertyFlags::NOSTYLE);

    PropertyFlagsStorage moved_heap(loia::move(t));
    EXPECT_TRUE(t.empty());
    ASSERT_TRUE(moved_heap.is_heap());
    EXPECT_EQ(moved_heap.get(31), PropertyFlags::STYLED);

    moved_heap.reset(0);
    EXPECT_TRUE(moved_heap.empty());
    EXPECT_EQ(moved_heap.get(0), PropertyFlags::NOSTYLE);
}
