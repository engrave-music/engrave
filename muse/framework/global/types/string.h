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

#include <compare>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <loia/hash.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/utf8.h>

#include "bytearray.h"
#include "containers.h"
#include "global/logstream.h"

namespace muse {
enum CaseSensitivity { CASE_INSENSITIVE = 0, CASE_SENSITIVE = 1 };

enum SplitBehavior {
    KEEP_EMPTY_PARTS = 0,
    SKIP_EMPTY_PARTS = 1,
};

struct AsciiChar {
public:
    constexpr AsciiChar() noexcept = default;

    constexpr explicit AsciiChar(char c) noexcept : ch_(c) {}

    constexpr char ascii() const noexcept { return ch_; }

    constexpr char32_t unicode() const noexcept { return static_cast<char32_t>(static_cast<unsigned char>(ch_)); }

    inline char to_lower() const noexcept { return to_lower(ch_); }

    inline char to_upper() const noexcept { return to_upper(ch_); }

    static char to_lower(char ch) noexcept;
    static char to_upper(char ch) noexcept;

private:
    char ch_ = 0;
};

struct Char {
    enum SpecialCharacter : char32_t {
        NUL = 0x0000,
        TABULATION = 0x0009,
        LINE_FEED = 0x000a,
        FORM_FEED = 0x000c,
        CARRIAGE_RETURN = 0x000d,
        SPACE = 0x0020,
        NBSP = 0x00a0,
        SOFT_HYPHEN = 0x00ad,
        REPLACEMENT_CHARACTER = 0xfffd,
        OBJECT_REPLACEMENT_CHARACTER = 0xfffc,
        BYTE_ORDER_MARK = 0xfeff,
        BYTE_ORDER_SWAPPED = 0xfffe,
        PARAGRAPH_SEPARATOR = 0x2029,
        LINE_SEPARATOR = 0x2028,
        LAST_VALID_CODE_POINT = 0x10ffff
    };

    constexpr Char() noexcept = default;

    constexpr Char(char32_t c) noexcept : ch_(c) {}

    constexpr Char(unsigned char c) noexcept : ch_(c) {}

    Char(char16_t) = delete;

    constexpr Char(char c) noexcept : ch_(static_cast<unsigned char>(c)) {}

    constexpr Char(AsciiChar c) noexcept : ch_(c.unicode()) {}

    constexpr bool operator==(Char c) const noexcept { return ch_ == c.ch_; }

    constexpr bool operator!=(Char c) const noexcept { return ch_ != c.ch_; }

    constexpr bool operator==(char32_t c) const noexcept { return ch_ == c; }

    constexpr bool operator!=(char32_t c) const noexcept { return ch_ != c; }

    constexpr bool operator==(char c) const noexcept { return ch_ == static_cast<char32_t>(static_cast<unsigned char>(c)); }

    constexpr bool operator!=(char c) const noexcept { return ch_ != static_cast<char32_t>(static_cast<unsigned char>(c)); }

    constexpr bool operator==(AsciiChar c) const noexcept { return ch_ == c.unicode(); }

    constexpr bool operator!=(AsciiChar c) const noexcept { return ch_ != c.unicode(); }

    constexpr bool operator>(Char c) const noexcept { return ch_ > c.ch_; }

    constexpr bool operator>(char32_t c) const noexcept { return ch_ > c; }

    constexpr bool operator>(char c) const noexcept { return ch_ > static_cast<char32_t>(static_cast<unsigned char>(c)); }

    constexpr bool operator<(Char c) const noexcept { return ch_ < c.ch_; }

    constexpr bool operator<(char32_t c) const noexcept { return ch_ < c; }

    constexpr bool operator<(char c) const noexcept { return ch_ < static_cast<char32_t>(static_cast<unsigned char>(c)); }

    constexpr bool operator>=(Char c) const noexcept { return ch_ >= c.ch_; }

    constexpr bool operator>=(char32_t c) const noexcept { return ch_ >= c; }

    constexpr bool operator>=(char c) const noexcept { return ch_ >= static_cast<char32_t>(static_cast<unsigned char>(c)); }

    constexpr bool operator<=(Char c) const noexcept { return ch_ <= c.ch_; }

    constexpr bool operator<=(char32_t c) const noexcept { return ch_ <= c; }

    constexpr bool operator<=(char c) const noexcept { return ch_ <= static_cast<char32_t>(static_cast<unsigned char>(c)); }

    constexpr char32_t unicode() const noexcept { return ch_; }

    constexpr bool is_null() const noexcept { return ch_ == 0; }

    constexpr bool is_ascii() const noexcept { return is_ascii(ch_); }

    static constexpr bool is_ascii(char32_t c) noexcept { return c <= 0x7f; }

    inline char to_ascii(bool *ok = nullptr) const noexcept { return to_ascii(ch_, ok); }

    static char to_ascii(char32_t c, bool *ok = nullptr) noexcept;

    static constexpr Char from_ascii(char c) noexcept { return Char(c); }

    inline bool is_letter() const noexcept { return is_letter(ch_); }

    static bool is_letter(char32_t c) noexcept;

    inline bool is_space() const noexcept { return is_space(ch_); }

    static bool is_space(char32_t c) noexcept;

    inline bool is_digit() const noexcept { return is_digit(ch_); }

    static bool is_digit(char32_t c) noexcept;
    int digit_value() const noexcept;

    inline bool is_punct() const noexcept { return is_punct(ch_); }

    static bool is_punct(char32_t c) noexcept;

    inline bool is_lower() const noexcept { return to_lower() == ch_; }

    inline Char to_lower() const noexcept { return to_lower(ch_); }

    static char32_t to_lower(char32_t ch) noexcept;

    inline bool is_upper() const noexcept { return to_upper() == ch_; }

    inline Char to_upper() const noexcept { return to_upper(ch_); }

    static char32_t to_upper(char32_t ch) noexcept;

    inline bool is_high_surrogate() const noexcept { return is_high_surrogate(ch_); }

    inline bool is_low_surrogate() const noexcept { return is_low_surrogate(ch_); }

    inline bool is_surrogate() const noexcept { return is_surrogate(ch_); }

    static constexpr char32_t surrogate_to_ucs4(char16_t high, char16_t low) noexcept { return (char32_t(high) << 10) + low - 0x35fdc00; }

    static constexpr char32_t surrogate_to_ucs4(Char high, Char low) noexcept {
        return surrogate_to_ucs4(static_cast<char16_t>(high.ch_), static_cast<char16_t>(low.ch_));
    }

    static constexpr bool is_high_surrogate(char32_t ucs4) noexcept { return (ucs4 & 0xfffffc00) == 0xd800; }

    static constexpr bool is_low_surrogate(char32_t ucs4) noexcept { return (ucs4 & 0xfffffc00) == 0xdc00; }

    static constexpr bool is_surrogate(char32_t ucs4) noexcept { return ucs4 - 0xd800u < 2048u; }

    static constexpr char16_t high_surrogate(char32_t ucs4) noexcept { return char16_t((ucs4 >> 10) + 0xd7c0); }

    static constexpr char16_t low_surrogate(char32_t ucs4) noexcept { return char16_t(ucs4 % 0x400 + 0xdc00); }

    static constexpr bool requires_surrogates(char32_t ucs4) noexcept { return ucs4 >= 0x10000; }

private:
    char32_t ch_ = 0;
};

struct CodePointStep {
    char32_t cp = 0;
    size_t pos = 0;
    size_t len = 0;

    constexpr CodePointStep(char32_t cp = 0, size_t pos = 0, size_t len = 0) noexcept : cp(cp), pos(pos), len(len) {}

    constexpr CodePointStep(loia::utf8::Codepoint step) noexcept : CodePointStep(step.cp, step.pos, step.len) {}

    constexpr bool operator==(const CodePointStep &) const noexcept = default;
};

struct UtfCodec {
    enum class Encoding {
        UNKNOWN,
        UTF_8,
        UTF_16LE,
        UTF_16BE,
    };

    static Encoding xml_encoding(loia::StrView data) noexcept;

    static Encoding xml_encoding(const ByteArray &data) noexcept { return xml_encoding(loia::StrView(data.const_char(), data.size())); }

    static loia::String utf16le_to_utf8(loia::StrView data) noexcept;
    static loia::String utf16be_to_utf8(loia::StrView data) noexcept;
    static void replace_invalid(std::string_view src, std::string &dst);
    static bool is_valid_utf8(const std::string_view &src);
};

struct StringList;
struct AsciiStringView;

struct String {
    using CodePointStep = muse::CodePointStep;

    String() noexcept = default;
    String(const String &) noexcept = default;
    String(String &&) noexcept = default;
    String &operator=(const String &) noexcept = default;
    String &operator=(String &&) noexcept = default;
    ~String() noexcept = default;

    String(const char *str) noexcept : data_(str) {}

    explicit String(loia::StrView str) noexcept : data_(str) {}

    explicit String(loia::String &&str) noexcept : data_(loia::move(str)) {}

    String(const Char &ch) noexcept { loia::utf8::append(data_, ch.unicode()); }

    String &operator=(const char *str) noexcept {
        data_ = str;
        return *this;
    }

    String &operator=(loia::StrView str) noexcept {
        data_ = str;
        return *this;
    }

    String &operator=(loia::String &&str) noexcept {
        data_ = loia::move(str);
        return *this;
    }

    String &operator=(Char ch) noexcept { return *this = String(ch); }

    void reserve(size_t i) { data_.reserve(i); }

    bool operator==(const String &s) const noexcept { return view() == s.view(); }

    bool operator==(const char *s) const noexcept { return s && view() == s; }

    template <class S>
        requires loia::ConvertibleTo<const S &, loia::StrView>
    bool operator==(const S &s) const noexcept {
        return view() == loia::StrView(s);
    }

    bool operator==(Char ch) const noexcept { return *this == String(ch); }

    bool is_equal_ignore_case(const String &s) const noexcept;

    auto operator<=>(Char ch) const noexcept { return view().compare(String(ch).view()) <=> 0; }

    auto operator<=>(const String &s) const noexcept { return view().compare(s.view()) <=> 0; }

    template <class S>
        requires loia::ConvertibleTo<const S &, loia::StrView>
    auto operator<=>(const S &s) const noexcept {
        return view().compare(loia::StrView(s)) <=> 0;
    }

    String &operator+=(loia::StrView s) { return append(s); }

    String &operator+=(Char s) { return append(s); }

    template <class S>
        requires loia::ConvertibleTo<const S &, loia::StrView>
    String operator+(const S &s) const {
        String result(*this);
        result += loia::StrView(s);
        return result;
    }

    String operator+(Char ch) const {
        String result(*this);
        result += ch;
        return result;
    }

    char operator[](size_t i) const noexcept { return data_[i]; }

    char &operator[](size_t i) noexcept { return data_[i]; }

    String &append(Char ch);
    String &append(loia::StrView s);
    String &prepend(Char ch);
    String &prepend(loia::StrView s);

    static String from_utf8(const char *str);
    static String from_utf8(loia::StrView str);
    static String from_utf8(const ByteArray &data);
    ByteArray to_utf8() const;

    static String from_ascii(const char *str, size_t size = muse::nidx);
    ByteArray to_ascii(bool *ok = nullptr) const;

    static String from_std_string(const std::string &str);
    std::string to_std_string() const;
    loia::String to_loia_string() const;
    std::u16string to_std_u16_string() const;

    loia::StrView view() const noexcept [[clang::lifetimebound]] { return data_.view(); }

    operator loia::StrView() const noexcept [[clang::lifetimebound]] { return view(); }

    const char *data() const noexcept [[clang::lifetimebound]] { return data_.data(); }

    char *data() noexcept [[clang::lifetimebound]] { return data_.data(); }

    const char *c_str() const noexcept [[clang::lifetimebound]] { return data_.c_str(); }

    static String from_ucs4(const char32_t *str, size_t size = muse::nidx);
    static String from_ucs4(char32_t chr);
    std::u32string to_std_u32_string() const;

    size_t size() const noexcept;
    bool empty() const noexcept;

    inline bool is_empty() const noexcept { return empty(); }

    void clear() noexcept;
    Char at(size_t i) const;

    Char front() const { return at(0); }

    Char back() const { return at(size() - 1); }

    CodePointStep decode_at(size_t offset) const noexcept;
    CodePointStep decode_before(size_t end_offset) const noexcept;
    Char first_codepoint() const noexcept;
    size_t codepoint_count() const noexcept;
    size_t codepoint_count(size_t offset, size_t len) const noexcept;
    size_t offset_for_codepoint(size_t cp_index) const noexcept;

    loia::utf8::Codepoints codepoints() const noexcept [[clang::lifetimebound]] { return loia::utf8::codepoints(view()); }

    bool contains(const Char &ch) const;
    bool contains(const String &str, CaseSensitivity cs = CASE_SENSITIVE) const;
    int count(const Char &ch) const;
    int count(const String &str) const;
    size_t index_of(const Char &ch, size_t from = 0) const;
    size_t index_of(const String &str, size_t from = 0) const;
    size_t index_of(const char *str, size_t from = 0) const;
    size_t last_index_of(const Char &ch, size_t from = muse::nidx) const;

    bool starts_with(const String &str, CaseSensitivity cs = CASE_SENSITIVE) const;
    bool starts_with(Char ch, CaseSensitivity cs = CASE_SENSITIVE) const;
    bool ends_with(const String &str, CaseSensitivity cs = CASE_SENSITIVE) const;
    bool ends_with(Char ch, CaseSensitivity cs = CASE_SENSITIVE) const;

    StringList split(const Char &ch, SplitBehavior behavior = KEEP_EMPTY_PARTS) const;
    StringList split(const String &str, SplitBehavior behavior = KEEP_EMPTY_PARTS) const;
    String &replace(const String &before, const String &after);
    String &replace(Char before, Char after);
    String &insert(size_t position, const String &str);

    String &remove(const String &str) { return replace(str, String()); }

    String &remove(const Char &ch);

    String &remove(char32_t ch) { return remove(Char(ch)); }

    String &remove(char16_t) = delete;

    String &remove(char ch) { return remove(Char(ch)); }

    String &remove(size_t position, size_t n = muse::nidx);
    void chop(size_t n);
    void truncate(size_t position);

    String arg(const String &val) const;
    String arg(const String &val1, const String &val2) const;
    String arg(const String &val1, const String &val2, const String &val3) const;
    String arg(const String &val1, const String &val2, const String &val3, const String &val4) const;
    String arg(const String &val1, const String &val2, const String &val3, const String &val4, const String &val5) const;

    String arg(int val) const { return arg(number(val)); }

    String arg(int val1, int val2) const { return arg(number(val1), number(val2)); }

    String arg(int val1, int val2, int val3) const { return arg(number(val1), number(val2), number(val3)); }

    String arg(int64_t val) const { return arg(number(val)); }

    String arg(int64_t val1, int64_t val2) const { return arg(number(val1), number(val2)); }

    String arg(int64_t val1, int64_t val2, int64_t val3) const { return arg(number(val1), number(val2), number(val3)); }

    String arg(size_t val) const { return arg(number(val)); }

    String arg(size_t val1, size_t val2) const { return arg(number(val1), number(val2)); }

    String arg(size_t val1, size_t val2, size_t val3) const { return arg(number(val1), number(val2), number(val3)); }

    String arg(double val) const { return arg(number(val)); }

    String arg(double val1, double val2) const { return arg(number(val1), number(val2)); }

    String arg(double val1, double val2, double val3) const { return arg(number(val1), number(val2), number(val3)); }

    String mid(size_t pos, size_t count = muse::nidx) const;
    String left(size_t n) const;
    String right(size_t n) const;

    String trimmed() const;
    String simplified() const;
    String to_xml_escaped() const;
    static String to_xml_escaped(const String &str);
    static String to_xml_escaped(Char c);
    static String decode_xml_entities(const String &src);

    String to_lower() const;
    String to_upper() const;

    int to_int(bool *ok = nullptr, int base = 10) const;
    unsigned int to_u_int(bool *ok = nullptr, int base = 10) const;
    float to_float(bool *ok = nullptr) const;
    double to_double(bool *ok = nullptr) const;

    static String number(int n, int base = 10);
    static String number(int64_t n);
    static String number(size_t n);
    static String number(double n, int prec = 6);

    size_t hash() const noexcept { return loia::hash_bytes(data(), size()); }

private:
    void do_args(loia::String &out, loia::Span<const loia::StrView> args) const;
    loia::String data_;
};

struct StringList : std::vector<String> {
    StringList() = default;

    StringList(std::initializer_list<String> l) : std::vector<String>(l) {}

    StringList &operator<<(const String &s) { return append(s); }

    StringList &append(const String &s) {
        push_back(s);
        return *this;
    }

    StringList &operator<<(const StringList &l) { return append(l); }

    StringList &append(const StringList &l);

    size_t index_of(const String &s) const { return muse::index_of(*this, s); }

    bool contains(const String &s) const { return muse::contains(*this, s); }

    StringList filter(const String &str) const;
    String join(const String &sep) const;

    void insert(size_t idx, const String &str);
    void insert(const_iterator it, const String &str);
    void replace(size_t idx, const String &str);
    bool remove_all(const String &str);
    void remove_at(size_t i);

    std::vector<std::string> to_std_string_list() const;
};

// Non-owning: the viewed string must outlive the view.
struct AsciiStringView {

    constexpr AsciiStringView() noexcept = default;

    constexpr AsciiStringView(const char *str) noexcept : size_(str ? std::char_traits<char>::length(str) : 0), data_(str) {}

    constexpr AsciiStringView(const char *str, size_t size) noexcept : size_(size), data_(str) {}

    AsciiStringView(const std::string &str) noexcept : size_(str.size()), data_(str.c_str()) {}

    operator std::string_view() const noexcept {
        if (!data_) {
            return std::string_view{};
        }
        return std::string_view(data_, size_);
    }

    inline bool operator==(const AsciiStringView &s) const noexcept {
        return size_ == s.size_ && (size_ == 0 || std::memcmp(data_, s.data_, size_) == 0);
    }

    inline bool operator!=(const AsciiStringView &s) const noexcept { return !this->operator==(s); }

    inline bool operator==(std::string_view s) const noexcept {
        return size_ == s.size() && (size_ == 0 || std::memcmp(data_, s.data(), size_) == 0);
    }

    inline bool operator==(const char *s) const noexcept {
        size_t sz = (s ? std::char_traits<char>::length(s) : 0);
        return size_ == sz && (size_ == 0 || std::memcmp(data_, s, size_) == 0);
    }

    inline bool operator!=(const char *s) const noexcept { return !this->operator==(s); }

    inline bool operator<(const AsciiStringView &s) const noexcept {
        if (size_ != s.size_) {
            return size_ < s.size_;
        }
        return size_ > 0 && std::memcmp(data_, s.data_, size_) < 0;
    }

    constexpr const char *data() const noexcept { return data_; }

    const char *ascii() const noexcept;
    size_t size() const noexcept;
    bool empty() const noexcept;
    AsciiChar at(size_t i) const;
    bool contains(char ch) const noexcept;
    size_t index_of(char ch) const noexcept;

    int to_int(bool *ok = nullptr, int base = 10) const;
    double to_double(bool *ok = nullptr) const;

private:
    size_t size_ = 0;
    const char *data_ = nullptr;
};

inline String operator+(Char ch, const String &s) {
    String result(ch);
    result += s;
    return result;
}

template <class S>
    requires(!loia::SameAs<S, String> && loia::ConvertibleTo<const S &, loia::StrView>)
inline String operator+(const S &prefix, const String &s) {
    String result{loia::StrView(prefix)};
    result += s;
    return result;
}
} // namespace muse

inline constexpr bool operator==(const char32_t c1, const muse::Char c2) noexcept { return c2 == c1; }

inline constexpr bool operator!=(const char32_t c1, const muse::Char c2) noexcept { return c2 != c1; }

inline constexpr bool operator==(const char c1, const muse::Char c2) noexcept { return c2 == c1; }

inline constexpr bool operator!=(const char c1, const muse::Char c2) noexcept { return c2 != c1; }

template <>
struct std::hash<muse::String> {
    std::size_t operator()(const muse::String &s) const noexcept { return s.hash(); }
};

namespace loia {
template <>
struct IsTriviallyRelocatable<muse::String> : true_type {};

template <>
struct Hash<muse::String> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const muse::String &s) const noexcept {
        const auto v = s.view();
        return hash_bytes(v.data(), v.size());
    }
};
} // namespace loia

inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const muse::String &str) {
    s << str.view();
    return s;
}

inline muse::logger::Stream &operator<<(muse::logger::Stream &s, muse::Char ch) { return s << muse::String(ch); }

inline bool operator==(const char *s1, const muse::AsciiStringView &s2) noexcept { return s2 == s1; }

inline bool operator!=(const char *s1, const muse::AsciiStringView &s2) noexcept { return s2 != s1; }

inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const muse::AsciiStringView &str) {
    s << str.ascii();
    return s;
}

#ifndef muPrintable
#define muPrintable(string) string.c_str()
#endif
