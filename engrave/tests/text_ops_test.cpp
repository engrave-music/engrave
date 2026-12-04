// SPDX-License-Identifier: GPL-3.0-only
#include "global/types/text_ops.h"

#include <cstdint>

#include <gtest/gtest.h>
#include <loia/array.h>
#include <loia/limits.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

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
}
