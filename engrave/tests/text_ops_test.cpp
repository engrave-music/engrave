// SPDX-License-Identifier: GPL-3.0-only
#include "global/types/text_ops.h"

#include <cctype>
#include <cstdint>
#include <string>

#include <gtest/gtest.h>
#include <loia/array.h>
#include <loia/limits.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "global/containers.h"

namespace text_ops = muse::text_ops;

static_assert(text_ops::equals_ignore_case("MuseJazz", "musejazz"));
static_assert(!text_ops::equals_ignore_case("MuseJazz", "Muse"));
static_assert(text_ops::starts_with_ignore_case("GonvilleFont", "gonville"));
static_assert(text_ops::ends_with_ignore_case("GonvilleFont", "FONT"));
static_assert(text_ops::contains_ignore_case("BravuraText", "VURA"));
static_assert(text_ops::trim_ascii(" \t\r\nabc\f\v ") == "abc");
static_assert(text_ops::is_unicode_space(U'\u00A0'));
static_assert(text_ops::is_unicode_space(U'\u3000'));
static_assert(!text_ops::is_unicode_space(U'\u4F20'));

TEST(TextOps, AsciiCaseConversionPreservesNonAsciiUtf8) {
    EXPECT_EQ(text_ops::to_lower_ascii(""), "");
    EXPECT_EQ(text_ops::to_upper_ascii(""), "");
    EXPECT_EQ(text_ops::to_lower_ascii("AbC-123_zZ!"), "abc-123_zz!");
    EXPECT_EQ(text_ops::to_upper_ascii("AbC-123_zZ!"), "ABC-123_ZZ!");

    const loia::StrView utf8 = "Très VITE \u2013 日本語 \U0001D11E Ré É";
    EXPECT_EQ(text_ops::to_lower_ascii(utf8), "très vite \u2013 日本語 \U0001D11E ré É");
    EXPECT_EQ(text_ops::to_upper_ascii(utf8), "TRèS VITE \u2013 日本語 \U0001D11E Ré É");
}

TEST(TextOps, IgnoreCaseMatchingEdgeCases) {
    EXPECT_TRUE(text_ops::equals_ignore_case("", ""));
    EXPECT_FALSE(text_ops::equals_ignore_case("", "a"));
    EXPECT_TRUE(text_ops::equals_ignore_case("STRASSE 日", "strasse 日"));
    EXPECT_FALSE(text_ops::equals_ignore_case("STRASSE 日", "strasse 本"));

    EXPECT_TRUE(text_ops::starts_with_ignore_case("", ""));
    EXPECT_TRUE(text_ops::starts_with_ignore_case("Allegro", ""));
    EXPECT_FALSE(text_ops::starts_with_ignore_case("Al", "Allegro"));
    EXPECT_TRUE(text_ops::starts_with_ignore_case("Très VITE", "très"));

    EXPECT_TRUE(text_ops::ends_with_ignore_case("", ""));
    EXPECT_TRUE(text_ops::ends_with_ignore_case("Allegro", ""));
    EXPECT_FALSE(text_ops::ends_with_ignore_case("ro", "Allegro"));
    EXPECT_TRUE(text_ops::ends_with_ignore_case("\U0001D11E Ré", "\U0001D11E ré"));

    EXPECT_TRUE(text_ops::contains_ignore_case("", ""));
    EXPECT_TRUE(text_ops::contains_ignore_case("abc", ""));
    EXPECT_FALSE(text_ops::contains_ignore_case("", "a"));
    EXPECT_FALSE(text_ops::contains_ignore_case("ab", "abc"));
    EXPECT_TRUE(text_ops::contains_ignore_case("Très VITE \u2013 日本語", "vite \u2013 日本語"));
    EXPECT_TRUE(text_ops::contains_ignore_case("xYz", "Z"));
    EXPECT_FALSE(text_ops::contains_ignore_case("xYz", "w"));
}

TEST(TextOps, TrimAsciiAndUnicodeWhitespace) {
    EXPECT_EQ(text_ops::trim_ascii(""), "");
    EXPECT_EQ(text_ops::trim_ascii(" \t\n\r\f\v "), "");
    EXPECT_EQ(text_ops::trim_ascii("  a b \t\n"), "a b");
    // trim_ascii leaves non-ASCII Unicode whitespace untouched.
    EXPECT_EQ(text_ops::trim_ascii("\u00A0abc\u3000"), "\u00A0abc\u3000");

    EXPECT_EQ(text_ops::trim_unicode(""), "");
    EXPECT_EQ(text_ops::trim_unicode(" \t\u00A0\u3000\u2028\u2029 "), "");
    EXPECT_EQ(text_ops::trim_unicode(" \t\u00A0\u3000\u2028日本\u00A0語\u2029\u3000\u00A0 \n"), "日本\u00A0語");
    // Near-miss codepoints sharing leading UTF-8 bytes or low byte 0x20 must not be trimmed.
    EXPECT_EQ(text_ops::trim_unicode("\u00A1a\u00A1"), "\u00A1a\u00A1");
    EXPECT_EQ(text_ops::trim_unicode("\u3001a\u3001"), "\u3001a\u3001");
    EXPECT_EQ(text_ops::trim_unicode("\u200Ba\u200B"), "\u200Ba\u200B");
    EXPECT_EQ(text_ops::trim_unicode("\u4F20"), "\u4F20");

    // Ill-formed UTF-8 bytes decode as U+FFFD (non-space) and terminate cleanly.
    const loia::StrView bad("\xFF\xFE", 2);
    EXPECT_EQ(text_ops::trim_unicode(bad), bad);
}

TEST(TextOps, SplitAndJoinEdgeCases) {
    {
        const auto keep = text_ops::split("", ',', false);
        ASSERT_EQ(keep.size(), 1u);
        EXPECT_EQ(keep[0], "");

        const auto skip = text_ops::split("", ',', true);
        EXPECT_TRUE(skip.empty());
    }
    {
        const auto keep = text_ops::split(",a,,b,", ',', false);
        ASSERT_EQ(keep.size(), 5u);
        EXPECT_EQ(keep[0], "");
        EXPECT_EQ(keep[1], "a");
        EXPECT_EQ(keep[2], "");
        EXPECT_EQ(keep[3], "b");
        EXPECT_EQ(keep[4], "");

        const auto skip = text_ops::split(",a,,b,", ',', true);
        ASSERT_EQ(skip.size(), 2u);
        EXPECT_EQ(skip[0], "a");
        EXPECT_EQ(skip[1], "b");
    }
    {
        const auto all_delims = text_ops::split(",,,", ',', true);
        EXPECT_TRUE(all_delims.empty());
    }
    {
        const auto keep = text_ops::split("a::::b::", loia::StrView("::"), false);
        ASSERT_EQ(keep.size(), 4u);
        EXPECT_EQ(keep[0], "a");
        EXPECT_EQ(keep[1], "");
        EXPECT_EQ(keep[2], "b");
        EXPECT_EQ(keep[3], "");

        const auto skip = text_ops::split("a::::b::", loia::StrView("::"), true);
        ASSERT_EQ(skip.size(), 2u);
        EXPECT_EQ(skip[0], "a");
        EXPECT_EQ(skip[1], "b");
    }
    {
        const auto empty_delim = text_ops::split("abc", loia::StrView(""), false);
        ASSERT_EQ(empty_delim.size(), 1u);
        EXPECT_EQ(empty_delim[0], "abc");

        const auto empty_both_skip = text_ops::split("", loia::StrView(""), true);
        EXPECT_TRUE(empty_both_skip.empty());
    }

    EXPECT_EQ(text_ops::join(loia::Span<const loia::StrView>{}, ","), "");
    const loia::Array<loia::StrView, 1> single{"solo"};
    EXPECT_EQ(text_ops::join(single, ","), "solo");

    const auto views = text_ops::split("c,,e,g", ',', false);
    EXPECT_EQ(text_ops::join(views, ","), "c,,e,g");
    EXPECT_EQ(text_ops::join(views, ""), "ceg");

    loia::Vec<loia::String> owned;
    owned.push_back(loia::String("do"));
    owned.push_back(loia::String("re"));
    owned.push_back(loia::String("mi"));
    EXPECT_EQ(text_ops::join(owned, " - "), "do - re - mi");
}

TEST(TextOps, ReplaceAllEdgeCases) {
    EXPECT_EQ(text_ops::replace_all("", "a", "b"), "");
    EXPECT_EQ(text_ops::replace_all("abc", "", "x"), "abc");
    EXPECT_EQ(text_ops::replace_all("abc", "b", "b"), "abc");
    EXPECT_EQ(text_ops::replace_all("abc", "z", "y"), "abc");
    EXPECT_EQ(text_ops::replace_all("a,b,c,", ",", ""), "abc");
    // Expansion where replacement contains the needle must advance past the match, not loop.
    EXPECT_EQ(text_ops::replace_all("aa", "a", "aa"), "aaaa");
    // Non-overlapping left-to-right scan.
    EXPECT_EQ(text_ops::replace_all("aaa", "aa", "b"), "ba");
    EXPECT_EQ(text_ops::replace_all("C\u266F / D\u266F", "\u266F", "#"), "C# / D#");
}

TEST(TextOps, ParseIntBoundsBasesAndWhitespace) {
    EXPECT_EQ(text_ops::parse_int("0"), 0);
    EXPECT_EQ(text_ops::parse_int("-0"), 0);
    EXPECT_EQ(text_ops::parse_int("  +42\t\n"), 42);
    EXPECT_EQ(text_ops::parse_int(" \r-123 "), -123);

    EXPECT_EQ(text_ops::parse_int("2147483647"), loia::max_value<int>());
    EXPECT_EQ(text_ops::parse_int("-2147483648"), loia::min_value<int>());
    EXPECT_FALSE(text_ops::parse_int("2147483648").has_value());
    EXPECT_FALSE(text_ops::parse_int("-2147483649").has_value());

    EXPECT_EQ(text_ops::parse_int<int8_t>("127"), int8_t{127});
    EXPECT_EQ(text_ops::parse_int<int8_t>("-128"), int8_t{-128});
    EXPECT_FALSE(text_ops::parse_int<int8_t>("128").has_value());
    EXPECT_FALSE(text_ops::parse_int<int8_t>("-129").has_value());

    EXPECT_EQ(text_ops::parse_int<int64_t>("9223372036854775807"), loia::max_value<int64_t>());
    EXPECT_EQ(text_ops::parse_int<int64_t>("-9223372036854775808"), loia::min_value<int64_t>());
    EXPECT_FALSE(text_ops::parse_int<int64_t>("9223372036854775808").has_value());
    EXPECT_FALSE(text_ops::parse_int<int64_t>("-9223372036854775809").has_value());

    EXPECT_EQ(text_ops::parse_int<unsigned int>("0"), 0u);
    EXPECT_EQ(text_ops::parse_int<unsigned int>("4294967295"), loia::max_value<unsigned int>());
    EXPECT_FALSE(text_ops::parse_int<unsigned int>("4294967296").has_value());
    EXPECT_FALSE(text_ops::parse_int<unsigned int>("-1").has_value());
    EXPECT_FALSE(text_ops::parse_int<unsigned int>("-0").has_value());

    EXPECT_EQ(text_ops::parse_int<uint64_t>("18446744073709551615"), loia::max_value<uint64_t>());
    EXPECT_FALSE(text_ops::parse_int<uint64_t>("18446744073709551616").has_value());

    EXPECT_EQ(text_ops::parse_int("0xff", 0), 255);
    EXPECT_EQ(text_ops::parse_int("-0X1A", 0), -26);
    EXPECT_EQ(text_ops::parse_int("010", 0), 8);
    EXPECT_EQ(text_ops::parse_int("010", 10), 10);
    EXPECT_EQ(text_ops::parse_int("0x1f", 16), 31);
    EXPECT_EQ(text_ops::parse_int("1F", 16), 31);
    EXPECT_EQ(text_ops::parse_int("10110", 2), 22);
    EXPECT_EQ(text_ops::parse_int("z", 36), 35);

    EXPECT_FALSE(text_ops::parse_int("").has_value());
    EXPECT_FALSE(text_ops::parse_int("   ").has_value());
    EXPECT_FALSE(text_ops::parse_int("+").has_value());
    EXPECT_FALSE(text_ops::parse_int("-").has_value());
    EXPECT_FALSE(text_ops::parse_int("- 5").has_value());
    EXPECT_FALSE(text_ops::parse_int("--5").has_value());
    EXPECT_FALSE(text_ops::parse_int("+-5").has_value());
    EXPECT_FALSE(text_ops::parse_int("42abc").has_value());
    EXPECT_FALSE(text_ops::parse_int("0x", 0).has_value());
    EXPECT_FALSE(text_ops::parse_int("0x", 16).has_value());
    EXPECT_FALSE(text_ops::parse_int("08", 0).has_value());
    EXPECT_FALSE(text_ops::parse_int("42", 1).has_value());
    EXPECT_FALSE(text_ops::parse_int("42", 37).has_value());
    EXPECT_FALSE(text_ops::parse_int("42", -10).has_value());
}

TEST(TextOps, ParseDoubleDecimalScientificAndFailures) {
    ASSERT_TRUE(text_ops::parse_double("0").has_value());
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("0"), 0.0);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("  +3.25\t"), 3.25);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("-2.5"), -2.5);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double(".5"), 0.5);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("5."), 5.0);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("1.25e-2"), 0.0125);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("-4.5E+2"), -450.0);
    EXPECT_DOUBLE_EQ(*text_ops::parse_double("0e-999"), 0.0);

    EXPECT_FALSE(text_ops::parse_double("").has_value());
    EXPECT_FALSE(text_ops::parse_double("   ").has_value());
    EXPECT_FALSE(text_ops::parse_double(".").has_value());
    EXPECT_FALSE(text_ops::parse_double("++1.0").has_value());
    EXPECT_FALSE(text_ops::parse_double("+-1.0").has_value());
    EXPECT_FALSE(text_ops::parse_double("-+1.0").has_value());
    EXPECT_FALSE(text_ops::parse_double("3.14xyz").has_value());
    EXPECT_FALSE(text_ops::parse_double("1,5").has_value());
    EXPECT_FALSE(text_ops::parse_double("1e999").has_value());
    EXPECT_FALSE(text_ops::parse_double("1e-999").has_value());
    EXPECT_FALSE(text_ops::parse_double("nan").has_value());
    EXPECT_FALSE(text_ops::parse_double("inf").has_value());
    EXPECT_FALSE(text_ops::parse_double("-inf").has_value());
}

TEST(TextOps, XmlEscapeEntitiesControlCharsAndUtf8) {
    EXPECT_EQ(text_ops::xml_escape(""), "");
    EXPECT_EQ(text_ops::xml_escape("<tag a=\"1\" & 'x'>"), "&lt;tag a=&quot;1&quot; &amp; 'x'&gt;");
    // Tab, LF, and CR are legal XML 1.0 whitespace; other bytes < 0x20 are dropped.
    constexpr char raw[] = "a\0\x01\x08\t\n\x0B\x0C\r\x1F"
                           "b\U0001D11E";
    EXPECT_EQ(text_ops::xml_escape(loia::StrView(raw, sizeof(raw) - 1)), "a\t\n\rb\U0001D11E");

    EXPECT_EQ(text_ops::xml_escape(U'<'), "&lt;");
    EXPECT_EQ(text_ops::xml_escape(U'&'), "&amp;");
    EXPECT_EQ(text_ops::xml_escape(U'"'), "&quot;");
    EXPECT_EQ(text_ops::xml_escape(U'\x07'), "");
    EXPECT_EQ(text_ops::xml_escape(U'\n'), "\n");
    EXPECT_EQ(text_ops::xml_escape(U'\U0001D11E'), "\U0001D11E");
}

TEST(TextOps, ScalarClassificationCaseAndSurrogates) {
    static_assert(text_ops::npos == muse::nidx);
    static_assert(loia::SameAs<int64_t, loia::i64>);
    static_assert(loia::SameAs<size_t, loia::usize>);
    static_assert(text_ops::is_ascii(U'A'));
    static_assert(text_ops::is_ascii(0x7F));
    static_assert(!text_ops::is_ascii(0x80));
    static_assert(text_ops::is_unicode_letter(U'Z'));
    static_assert(!text_ops::is_unicode_letter(U'\u266D')); // low byte 0x6D == 'm'
    static_assert(!text_ops::is_unicode_punct(U'\u262E'));  // low byte 0x2E == '.'
    static_assert(text_ops::is_unicode_digit(U'7'));
    static_assert(text_ops::digit_value(U'7') == 7);
    static_assert(text_ops::digit_value(U'a') == -1);
    static_assert(text_ops::to_lower_char(U'Q') == U'q');
    static_assert(text_ops::to_upper_char(U'q') == U'Q');
    static_assert(text_ops::to_lower_char(U'\u266D') == U'\u266D');
    // Legacy Char::is_lower/is_upper treat uncased characters as both lower and upper.
    static_assert(text_ops::is_lower_char(U'a'));
    static_assert(!text_ops::is_lower_char(U'A'));
    static_assert(text_ops::is_lower_char(U'1'));
    static_assert(text_ops::is_upper_char(U'A'));
    static_assert(!text_ops::is_upper_char(U'a'));
    static_assert(text_ops::is_upper_char(U'1'));
    static_assert(!text_ops::is_ascii_lower(U'1'));
    static_assert(!text_ops::is_ascii_upper(U'1'));

    for (unsigned c = 0; c <= 0x7F; ++c) {
        EXPECT_EQ(text_ops::is_unicode_letter(c), std::isalpha(static_cast<int>(c)) != 0) << c;
        EXPECT_EQ(text_ops::is_unicode_punct(c), std::ispunct(static_cast<int>(c)) != 0) << c;
        EXPECT_EQ(text_ops::is_ascii_space(c), std::isspace(static_cast<int>(c)) != 0) << c;
    }

    bool ok = false;
    EXPECT_EQ(text_ops::to_ascii_char(U'K', &ok), 'K');
    EXPECT_TRUE(ok);
    EXPECT_EQ(text_ops::to_ascii_char(U'\u266F', &ok), '?');
    EXPECT_FALSE(ok);

    constexpr char32_t g_clef = U'\U0001D11E';
    EXPECT_TRUE(text_ops::requires_surrogates(g_clef));
    EXPECT_FALSE(text_ops::requires_surrogates(U'\uFFFF'));
    const char16_t hi = text_ops::high_surrogate(g_clef);
    const char16_t lo = text_ops::low_surrogate(g_clef);
    EXPECT_EQ(hi, char16_t(0xD834));
    EXPECT_EQ(lo, char16_t(0xDD1E));
    EXPECT_TRUE(text_ops::is_high_surrogate(hi));
    EXPECT_TRUE(text_ops::is_low_surrogate(lo));
    EXPECT_TRUE(text_ops::is_surrogate(hi));
    EXPECT_TRUE(text_ops::is_surrogate(lo));
    EXPECT_FALSE(text_ops::is_surrogate(U'A'));
    EXPECT_EQ(text_ops::surrogate_to_ucs4(hi, lo), g_clef);

    EXPECT_TRUE(text_ops::is_musicxml_space(U'\u00A0'));
    EXPECT_TRUE(text_ops::is_musicxml_space(U'\u3000'));
    EXPECT_FALSE(text_ops::is_musicxml_space(U'\U00010020'));
    EXPECT_TRUE(text_ops::is_line_break(U'\u2028'));
    EXPECT_TRUE(text_ops::is_line_break(U'\u2029'));
    EXPECT_FALSE(text_ops::is_line_break(U'\U0001000A'));
    EXPECT_TRUE(text_ops::is_word_char(U'_'));
    EXPECT_EQ(text_ops::consume_musicxml_space("\u00A0x"), 2u);
    EXPECT_EQ(text_ops::consume_musicxml_space("x"), 0u);
    EXPECT_EQ(text_ops::find_line_break("ab\u2028cd"), 2u);
    EXPECT_EQ(text_ops::find_line_break("abcd"), text_ops::npos);
    EXPECT_EQ(text_ops::trim_ascii_start(" \t\r\nabc "), "abc ");
    EXPECT_EQ(text_ops::digit_count("1234a5"), 4u);
}

TEST(TextOps, UtfCodecsXmlEncodingAndRepairs) {
    using Encoding = text_ops::XmlEncoding;
    EXPECT_EQ(text_ops::xml_encoding(""), Encoding::UNKNOWN);
    EXPECT_EQ(text_ops::xml_encoding("<?"), Encoding::UNKNOWN);
    EXPECT_EQ(text_ops::xml_encoding("<?xml"), Encoding::UTF_8);
    EXPECT_EQ(text_ops::xml_encoding("\xEF\xBB\xBF<a/>"), Encoding::UTF_8);
    EXPECT_EQ(text_ops::xml_encoding(loia::StrView("\xFF\xFE<\0", 4)), Encoding::UTF_16LE);
    EXPECT_EQ(text_ops::xml_encoding(loia::StrView("\xFE\xFF\0<", 4)), Encoding::UTF_16BE);
    EXPECT_EQ(text_ops::xml_encoding(loia::StrView("<\0?\0", 4)), Encoding::UTF_16LE);
    EXPECT_EQ(text_ops::xml_encoding(loia::StrView("\0<\0?", 4)), Encoding::UTF_16BE);
    const loia::u8 bom_bytes[] = {0xEF, 0xBB, 0xBF, '<'};
    EXPECT_EQ(text_ops::xml_encoding(loia::Span<const loia::u8>(bom_bytes)), Encoding::UTF_8);

    const auto encode_u16 = [](loia::Span<const char16_t> units, bool le, bool bom) {
        loia::String out;
        if (bom) {
            out.push_back(static_cast<char>(le ? 0xFF : 0xFE));
            out.push_back(static_cast<char>(le ? 0xFE : 0xFF));
        }
        for (const char16_t u : units) {
            out.push_back(static_cast<char>(le ? (u & 0xFF) : (u >> 8)));
            out.push_back(static_cast<char>(le ? (u >> 8) : (u & 0xFF)));
        }
        return out;
    };

    const char16_t sample_u16[] = {u'A', 0x266D, 0xD834, 0xDD1E};
    for (const bool le : {true, false}) {
        const auto decode = [&](loia::StrView raw) { return le ? text_ops::utf16le_to_utf8(raw) : text_ops::utf16be_to_utf8(raw); };
        EXPECT_EQ(decode(encode_u16(sample_u16, le, false)), "A\u266D\U0001D11E");
        EXPECT_EQ(decode(encode_u16(sample_u16, le, true)), "A\u266D\U0001D11E");
        const char16_t broken[] = {u'a', 0xD834, u'b', 0xDD1E};
        EXPECT_EQ(decode(encode_u16(broken, le, false)), "a\uFFFDb\uFFFD");
        EXPECT_EQ(decode("x"), "\uFFFD");
        EXPECT_EQ(decode(""), "");
    }

    EXPECT_TRUE(text_ops::from_utf8(static_cast<const char *>(nullptr)).empty());
    const loia::StrView with_nul("a\0日\U0001D11E", 9);
    EXPECT_EQ(text_ops::from_utf8(with_nul), with_nul);
    EXPECT_EQ(text_ops::from_utf8("Caf\xE9"), "Caf\uFFFD");
    EXPECT_EQ(text_ops::from_utf8(loia::StrView("\xF0\x9D\x84 fin", 7)), "\uFFFD fin");
    const loia::u8 raw_u8[] = {'O', 'K', 0xFF};
    EXPECT_EQ(text_ops::from_utf8(loia::Span<const loia::u8>(raw_u8)), "OK\uFFFD");
    EXPECT_TRUE(text_ops::is_valid_utf8("日本語\U0001D11E"));
    EXPECT_FALSE(text_ops::is_valid_utf8("Caf\xE9"));

    EXPECT_TRUE(text_ops::from_ascii(static_cast<const char *>(nullptr)).empty());
    EXPECT_EQ(text_ops::from_ascii("Stra\xDF"
                                   "e",
                                   6),
              "Straße");
    EXPECT_EQ(text_ops::from_ascii(loia::StrView("plain")), "plain");

    EXPECT_EQ(text_ops::from_ucs4(U'\U0001D11E'), "\U0001D11E");
    EXPECT_EQ(text_ops::from_ucs4(char32_t(0xD800)), "\uFFFD");
    EXPECT_TRUE(text_ops::from_ucs4(static_cast<const char32_t *>(nullptr)).empty());
    const char32_t ucs4[] = {U'X', 0, U'\U0001D11E', 0};
    EXPECT_EQ(text_ops::from_ucs4(ucs4), "X");
    EXPECT_EQ(text_ops::from_ucs4(ucs4, 3), loia::StrView("X\0\U0001D11E", 6));

    const auto utf8_bytes = text_ops::to_utf8_bytes("A\u266D");
    ASSERT_EQ(utf8_bytes.size(), 4u);
    EXPECT_EQ(utf8_bytes[0], loia::u8('A'));
    EXPECT_EQ(utf8_bytes[1], loia::u8(0xE2));
    EXPECT_TRUE(text_ops::to_utf8_bytes("").empty());

    bool ascii_ok = false;
    const auto ascii_good = text_ops::to_ascii_bytes("abc", &ascii_ok);
    EXPECT_TRUE(ascii_ok);
    ASSERT_EQ(ascii_good.size(), 3u);
    EXPECT_EQ(ascii_good[2], loia::u8('c'));

    const auto ascii_mixed = text_ops::to_ascii_bytes("A\u266D\U0001D11E", &ascii_ok);
    EXPECT_FALSE(ascii_ok);
    // BMP non-ASCII emits one '?', supplementary scalar emits two '?' (one per UTF-16 code unit).
    ASSERT_EQ(ascii_mixed.size(), 4u);
    EXPECT_EQ(loia::StrView(reinterpret_cast<const char *>(ascii_mixed.data()), ascii_mixed.size()), "A???");

    const auto u16 = text_ops::to_u16_vec("A\u266D\U0001D11E");
    ASSERT_EQ(u16.size(), 4u);
    EXPECT_EQ(u16[0], u'A');
    EXPECT_EQ(u16[1], char16_t(0x266D));
    EXPECT_EQ(u16[2], char16_t(0xD834));
    EXPECT_EQ(u16[3], char16_t(0xDD1E));

    const auto u32 = text_ops::to_u32_vec("A\u266D\U0001D11E");
    ASSERT_EQ(u32.size(), 3u);
    EXPECT_EQ(u32[0], U'A');
    EXPECT_EQ(u32[1], U'\u266D');
    EXPECT_EQ(u32[2], U'\U0001D11E');
}

TEST(TextOps, CodepointNavigationAndSlicing) {
    const loia::StrView s = "A\U0001D11E\U0001D122Z";
    EXPECT_EQ(text_ops::first_codepoint(""), char32_t(0));
    EXPECT_EQ(text_ops::first_codepoint(s), U'A');
    EXPECT_EQ(text_ops::first_codepoint("\U0001D11E"), U'\U0001D11E');
    EXPECT_EQ(text_ops::codepoint_count(s), 4u);
    EXPECT_EQ(text_ops::codepoint_count(s, 1, 8), 2u);
    EXPECT_EQ(text_ops::codepoint_count(s, 10, 5), 0u);
    EXPECT_EQ(text_ops::offset_for_codepoint(s, 0), 0u);
    EXPECT_EQ(text_ops::offset_for_codepoint(s, 1), 1u);
    EXPECT_EQ(text_ops::offset_for_codepoint(s, 2), 5u);
    EXPECT_EQ(text_ops::offset_for_codepoint(s, 3), 9u);
    EXPECT_EQ(text_ops::offset_for_codepoint(s, 99), 10u);

    const auto at1 = text_ops::decode_at(s, 1);
    EXPECT_EQ(at1.cp, U'\U0001D11E');
    EXPECT_EQ(at1.pos, 1u);
    EXPECT_EQ(at1.len, 4u);
    const auto at_oob = text_ops::decode_at(s, 99);
    EXPECT_EQ(at_oob.cp, char32_t(0));
    EXPECT_EQ(at_oob.pos, 99u);
    EXPECT_EQ(at_oob.len, 0u);

    const auto before5 = text_ops::decode_before(s, 5);
    EXPECT_EQ(before5.cp, U'\U0001D11E');
    EXPECT_EQ(before5.pos, 1u);
    EXPECT_EQ(before5.len, 4u);
    const auto before0 = text_ops::decode_before(s, 0);
    EXPECT_EQ(before0.cp, char32_t(0));
    EXPECT_EQ(before0.pos, 0u);
    EXPECT_EQ(before0.len, 0u);
    const auto before_oob = text_ops::decode_before(s, 99);
    EXPECT_EQ(before_oob.cp, U'Z');
    EXPECT_EQ(before_oob.pos, 9u);
    EXPECT_EQ(before_oob.len, 1u);

    EXPECT_EQ(text_ops::left("abcdef", 3), "abc");
    EXPECT_EQ(text_ops::left("abcdef", 0), "");
    EXPECT_EQ(text_ops::left("abcdef", 99), "abcdef");
    EXPECT_EQ(text_ops::right("abcdef", 2), "ef");
    EXPECT_EQ(text_ops::right("abcdef", 0), "");
    EXPECT_EQ(text_ops::right("abcdef", 99), "abcdef");
    EXPECT_EQ(text_ops::mid("abcdef", 2, 3), "cde");
    EXPECT_EQ(text_ops::mid("abcdef", 4, 99), "ef");
    EXPECT_EQ(text_ops::mid("abcdef", 6), "");
    EXPECT_EQ(text_ops::mid("abcdef", 99), "");
}

TEST(TextOps, CharSearchCountSplitStringsAndMutations) {
    const loia::StrView dup = "\U0001D11E-\U0001D11E-\U0001D11E";
    EXPECT_TRUE(text_ops::contains_char(dup, U'\U0001D11E'));
    EXPECT_FALSE(text_ops::contains_char(dup, U'\U0001D122'));
    EXPECT_EQ(text_ops::find_char(dup, U'\U0001D11E'), 0u);
    EXPECT_EQ(text_ops::find_char(dup, U'\U0001D11E', 1), 5u);
    EXPECT_EQ(text_ops::rfind_char(dup, U'\U0001D11E'), 10u);
    EXPECT_EQ(text_ops::rfind_char(dup, U'\U0001D11E', 9), 5u);
    EXPECT_FALSE(text_ops::rfind_char(dup, U'Z').has_value());

    EXPECT_EQ(text_ops::count(dup, U'\U0001D11E'), 3);
    EXPECT_EQ(text_ops::count("aaa", "aa"), 1);
    EXPECT_EQ(text_ops::count("aaa", ""), 0);

    EXPECT_TRUE(text_ops::starts_with_char("Allegro", U'A'));
    EXPECT_FALSE(text_ops::starts_with_char("Allegro", U'a'));
    EXPECT_TRUE(text_ops::starts_with_char("Allegro", U'a', true));
    EXPECT_TRUE(text_ops::ends_with_char("Allegro", U'o'));
    EXPECT_TRUE(text_ops::ends_with_char("Allegro", U'O', true));
    EXPECT_TRUE(text_ops::starts_with_char(dup, U'\U0001D11E'));
    EXPECT_TRUE(text_ops::ends_with_char(dup, U'\U0001D11E'));

    const auto u_split = text_ops::split(dup, U'\U0001D11E', true);
    ASSERT_EQ(u_split.size(), 2u);
    EXPECT_EQ(u_split[0], "-");
    EXPECT_EQ(u_split[1], "-");

    const auto owned_parts = text_ops::split_strings("a,,b", ',', true);
    ASSERT_EQ(owned_parts.size(), 2u);
    EXPECT_EQ(owned_parts[0], "a");
    EXPECT_EQ(owned_parts[1], "b");
    EXPECT_EQ(text_ops::join(owned_parts, ':'), "a:b");
    EXPECT_EQ(text_ops::join(owned_parts, U'\u2013'), "a\u2013b");

    EXPECT_EQ(text_ops::to_lower("B\u266D Trumpet"), "b\u266D trumpet");
    EXPECT_EQ(text_ops::to_upper("b\u266D trumpet"), "B\u266D TRUMPET");

    loia::String s("a=b=c");
    text_ops::remove_first_char(s, U'=');
    EXPECT_EQ(s, "ab=c");
    text_ops::remove_first_char(s, U'=');
    EXPECT_EQ(s, "abc");
    text_ops::remove_first_char(s, U'=');
    EXPECT_EQ(s, "abc");

    text_ops::prepend(s, ">>");
    text_ops::prepend_char(s, U'\U0001D11E');
    text_ops::append_char(s, U'!');
    EXPECT_EQ(s, "\U0001D11E>>abc!");
    text_ops::replace_char(s, U'\U0001D11E', U'\U0001D122');
    EXPECT_EQ(s, "\U0001D122>>abc!");
    text_ops::remove_all(s, ">");
    EXPECT_EQ(s, "\U0001D122abc!");
    text_ops::insert_at(s, 4, "XY");
    EXPECT_EQ(s, "\U0001D122XYabc!");
    text_ops::insert_at(s, 999, "Z");
    EXPECT_EQ(s, "\U0001D122XYabc!Z");
    text_ops::remove_range(s, 4, 2);
    EXPECT_EQ(s, "\U0001D122abc!Z");
    text_ops::chop(s, 2);
    EXPECT_EQ(s, "\U0001D122abc");
    text_ops::truncate(s, 99);
    EXPECT_EQ(s, "\U0001D122abc");
    text_ops::truncate(s, 5);
    EXPECT_EQ(s, "\U0001D122a");
    text_ops::chop(s, 99);
    EXPECT_TRUE(s.empty());
}

TEST(TextOps, ToNumberFormattingArgAndDecodeXmlEntities) {
    bool ok = false;
    EXPECT_EQ(text_ops::to_int("  -42", &ok), -42);
    EXPECT_TRUE(ok);
    EXPECT_EQ(text_ops::to_int("0x1f", &ok, 0), 31);
    EXPECT_TRUE(ok);
    EXPECT_EQ(text_ops::to_int("010", &ok, 0), 8);
    EXPECT_TRUE(ok);
    EXPECT_EQ(text_ops::to_int("-2147483648", &ok), loia::min_value<int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(text_ops::to_int("2147483648", &ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(text_ops::to_int("42 ", &ok), 0);
    EXPECT_FALSE(ok);
    EXPECT_EQ(text_ops::to_int("bad", &ok), 0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(text_ops::to_u_int("4294967295", &ok), loia::max_value<unsigned int>());
    EXPECT_TRUE(ok);
    EXPECT_EQ(text_ops::to_u_int("-1", &ok), 0u);
    EXPECT_FALSE(ok);
    EXPECT_EQ(text_ops::to_u_int("0xFF", &ok, 16), 255u);
    EXPECT_TRUE(ok);

    EXPECT_DOUBLE_EQ(text_ops::to_double("  +3.25", &ok), 3.25);
    EXPECT_TRUE(ok);
    // Matches legacy String::to_double prefix-parsing and hex-float behavior.
    EXPECT_DOUBLE_EQ(text_ops::to_double("3.5px", &ok), 3.5);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(text_ops::to_double("-0x1.8p3", &ok), -12.0);
    EXPECT_TRUE(ok);
    EXPECT_FLOAT_EQ(text_ops::to_float("-1.25", &ok), -1.25f);
    EXPECT_TRUE(ok);
    EXPECT_DOUBLE_EQ(text_ops::to_double("++1.0", &ok), 0.0);
    EXPECT_FALSE(ok);
    EXPECT_DOUBLE_EQ(text_ops::to_double("1e999", &ok), 0.0);
    EXPECT_FALSE(ok);
    EXPECT_DOUBLE_EQ(text_ops::to_double("", &ok), 0.0);
    EXPECT_FALSE(ok);

    EXPECT_EQ(text_ops::number(0), "0");
    EXPECT_EQ(text_ops::number(-42), "-42");
    EXPECT_EQ(text_ops::number(-1, 16), "ffffffff");
    EXPECT_EQ(text_ops::number(255, 16), "ff");
    EXPECT_EQ(text_ops::number(5, 2), "101");
    EXPECT_EQ(text_ops::number(35, 36), "z");
#ifdef NDEBUG
    EXPECT_EQ(text_ops::number(42, 1), "42");
    EXPECT_EQ(text_ops::number(42, 99), "42");
#endif
    EXPECT_EQ(text_ops::number(loia::i64{-9000000000000LL}), "-9000000000000");
    EXPECT_EQ(text_ops::number(loia::usize{1234567890123ULL}), "1234567890123");
    EXPECT_EQ(text_ops::number(3.500000, 6), "3.5");
    EXPECT_EQ(text_ops::number(4.0, 6), "4");
    EXPECT_EQ(text_ops::number(-0.0000001, 3), "0");
    EXPECT_EQ(text_ops::number(1.2345, 2), "1.23");
    EXPECT_EQ(text_ops::number(1.2345, 0), "1");
    EXPECT_EQ(text_ops::number(1.5, -1), "");

    EXPECT_EQ(text_ops::arg("%1-%2-%1", "C", "G"), "C-G-C");
    EXPECT_EQ(text_ops::arg("%1:%2:%3", 4, loia::usize{2}, 1.5), "4:2:1.5");
    EXPECT_EQ(text_ops::arg("%1/%2/%3/%4/%5", "a", "b", "c", "d", "e"), "a/b/c/d/e");
    // Unmatched placeholders renumber down for chained arg() calls.
    const loia::String partial = text_ops::arg("%1:%2:%3", "first");
    EXPECT_EQ(partial, "first:%1:%2");
    EXPECT_EQ(text_ops::arg(partial, "second", 3), "first:second:3");
    EXPECT_EQ(text_ops::arg("%0 %1", static_cast<const char *>(nullptr)), "%0 ");
    EXPECT_EQ(text_ops::arg("%1\u2013%2", loia::StrView("日"), loia::String("\U0001D11E")), "日\u2013\U0001D11E");

    EXPECT_EQ(text_ops::decode_xml_entities("plain text"), "plain text");
    const loia::String decoded = text_ops::decode_xml_entities("日&#119070;本&#9837;&#1114111;");
    EXPECT_EQ(decoded, "日\U0001D11E本\u266D\U0010FFFF");
    EXPECT_TRUE(text_ops::is_valid_utf8(decoded));
    EXPECT_EQ(text_ops::decode_xml_entities("&#55357;&#56832;&#1114112;&#65"), "&#55357;&#56832;&#1114112;&#65");
    EXPECT_EQ(text_ops::decode_xml_entities("a&#0;b"), loia::StrView("a\0b", 3));

    // Signed-char widening & near-miss Unicode space boundaries (differ only in last UTF-8 byte).
    EXPECT_EQ(text_ops::first_codepoint(text_ops::from_ascii("\xA0", 1)), char32_t(0x00A0));
    EXPECT_EQ(text_ops::trim_unicode("\u3001a\u3001"), "\u3001a\u3001");
    EXPECT_EQ(text_ops::trim_unicode("\u00A1a\u00A1"), "\u00A1a\u00A1");
    EXPECT_EQ(text_ops::trim_unicode("\u200Ba\u200B"), "\u200Ba\u200B");
}
