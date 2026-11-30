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
#include "string.h"

#include <cctype>
#include <charconv>
#include <cstring>
#include <exception>
#include <iterator>
#include <limits>
#include <string_view>

#include <base/algo.h>
#include <base/array.h>
#include <base/fmt.h>
#include <base/utility.h>
#include <base/vec.h>
#include <utf8.h>

#include "bytearray.h"
#include "log.h"
#include "textscan.h"

using namespace muse;

constexpr unsigned char u8_bom[] = {239, 187, 191};
constexpr unsigned char u16_le_bom[] = {255, 254};
constexpr unsigned char u16_be_bom[] = {254, 255};

// Helpers

static bool parse_int_magnitude(std::string_view sv, int base, bool &negative, unsigned long long &mag) {
    if (!sv.data()) {
        return false;
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    if (sv.empty()) {
        return false;
    }

    negative = false;
    if (sv.front() == '-') {
        negative = true;
        sv.remove_prefix(1);
    } else if (sv.front() == '+') {
        sv.remove_prefix(1);
    }

    if (base == 0) {
        if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') && std::isxdigit(static_cast<unsigned char>(sv[2]))) {
            base = 16;
            sv.remove_prefix(2);
        } else if (!sv.empty() && sv[0] == '0') {
            base = 8;
        } else {
            base = 10;
        }
    } else if (base == 16) {
        if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') && std::isxdigit(static_cast<unsigned char>(sv[2]))) {
            sv.remove_prefix(2);
        }
    }

    if (sv.empty() || base < 2 || base > 36) {
        return false;
    }

    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), mag, base);
    return (ec == std::errc{}) && (ptr == sv.data() + sv.size());
}

static int to_int_helper(std::string_view sv, bool *ok, int base) {
    bool negative = false;
    unsigned long long mag = 0;
    constexpr unsigned long long max_pos = static_cast<unsigned long long>(std::numeric_limits<int>::max());
    constexpr unsigned long long max_neg = max_pos + 1ULL;
    if (!parse_int_magnitude(sv, base, negative, mag) || mag > (negative ? max_neg : max_pos)) {
        if (ok) {
            *ok = false;
        }
        return 0;
    }

    if (ok) {
        *ok = true;
    }
    if (negative) {
        if (mag == max_neg) {
            return std::numeric_limits<int>::min();
        }
        return -static_cast<int>(mag);
    }
    return static_cast<int>(mag);
}

static unsigned int to_uint_helper(std::string_view sv, bool *ok, int base) {
    bool negative = false;
    unsigned long long mag = 0;
    if (!parse_int_magnitude(sv, base, negative, mag) || negative || mag > std::numeric_limits<unsigned int>::max()) {
        if (ok) {
            *ok = false;
        }
        return 0;
    }

    if (ok) {
        *ok = true;
    }
    return static_cast<unsigned int>(mag);
}

static double to_double_helper(std::string_view sv, bool *ok) {
    if (!sv.data()) {
        if (ok) {
            *ok = false;
        }
        return 0.0;
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    if (sv.empty()) {
        if (ok) {
            *ok = false;
        }
        return 0.0;
    }

    bool negative = false;
    if (sv.front() == '-') {
        negative = true;
        sv.remove_prefix(1);
    } else if (sv.front() == '+') {
        sv.remove_prefix(1);
    }
    if (sv.empty() || sv.front() == '+' || sv.front() == '-') {
        if (ok) {
            *ok = false;
        }
        return 0.0;
    }

    std::chars_format fmt = std::chars_format::general;
    if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') &&
        (std::isxdigit(static_cast<unsigned char>(sv[2])) ||
         (sv[2] == '.' && sv.size() >= 4 && std::isxdigit(static_cast<unsigned char>(sv[3]))))) {
        fmt = std::chars_format::hex;
        sv.remove_prefix(2);
    }

    double v = 0.0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), v, fmt);
    const bool my_ok = (ptr != sv.data()) && (ec == std::errc{});
    if (ok) {
        *ok = my_ok;
    }
    if (!my_ok) {
        return 0.0;
    }
    return negative ? -v : v;
}

static void ltrim_helper(std::u16string &s) {
    s.erase(s.begin(), base::find_if(s.begin(), s.end(), [](char16_t ch) { return !Char::is_space(ch); }));
}

static void rtrim_helper(std::u16string &s) {
    s.erase(base::find_if(s.rbegin(), s.rend(), [](char16_t ch) { return !Char::is_space(ch); }).base(), s.end());
}

static void trim_helper(std::u16string &s) {
    ltrim_helper(s);
    rtrim_helper(s);
}

// ============================
// Char
// ============================
char Char::to_ascii(char16_t c, bool *ok) noexcept {
    if (is_ascii(c)) {
        if (ok) {
            *ok = true;
        }
        return static_cast<char>(c);
    } else {
        if (ok) {
            *ok = false;
        }
        return '?';
    }
}

bool Char::is_letter(char16_t c) noexcept {
    //! TODO
    return std::isalpha(static_cast<unsigned char>(c));
}

bool Char::is_space(char16_t c) noexcept {
    //! Mirrors the code points QChar::isSpace() accepts above ASCII; keeping the
    //! set here explicit avoids narrowing c to unsigned char, which would alias
    //! non-Latin1 code points onto ASCII ones (u'\u4f20' onto a space, for instance).
    static constexpr base::Array<char16_t, 19> non_ascii_spaces{u'\u0085', u'\u00A0', u'\u1680', u'\u2000', u'\u2001', u'\u2002', u'\u2003',
                                                                u'\u2004', u'\u2005', u'\u2006', u'\u2007', u'\u2008', u'\u2009', u'\u200A',
                                                                u'\u2028', u'\u2029', u'\u202F', u'\u205F', u'\u3000'};

    if (c <= 0x7F) {
        return c == u' ' || (c >= u'\t' && c <= u'\r');
    }
    const auto *it = base::lower_bound(non_ascii_spaces.begin(), non_ascii_spaces.end(), c);
    return it != non_ascii_spaces.end() && *it == c;
}

bool Char::is_digit(char16_t c) noexcept { return c >= u'0' && c <= u'9'; }

int Char::digit_value() const noexcept {
    if (!is_digit()) {
        return -1;
    }
    return ch_ - '0';
}

bool Char::is_punct(char16_t ch) noexcept { return std::ispunct(static_cast<unsigned char>(ch)); }

char16_t Char::to_lower(char16_t ch) noexcept {
    //! TODO
    return std::tolower(static_cast<unsigned char>(ch));
}

char16_t Char::to_upper(char16_t ch) noexcept {
    //! TODO
    return std::toupper(static_cast<unsigned char>(ch));
}

// ============================
// UtfCodec
// ============================
UtfCodec::Encoding UtfCodec::xml_encoding(std::string_view data) noexcept {
    if (data.size() < 3) {
        return Encoding::UNKNOWN;
    }

    // Check Bom
    if (std::memcmp(data.data(), ::u8_bom, 3) == 0) {
        return Encoding::UTF_8;
    }

    if (std::memcmp(data.data(), ::u16_le_bom, 2) == 0) {
        return Encoding::UTF_16LE;
    }

    if (std::memcmp(data.data(), ::u16_be_bom, 2) == 0) {
        return Encoding::UTF_16BE;
    }

    // Check content
    //! NOTE For XML we know that the content starts with an ascii character '<',
    //! it takes up 8 bits, so the remaining bits will be zero if the encoding is greater than UTF-8
    //! (for other content type this may not be true)
    const uint8_t *d = reinterpret_cast<const uint8_t *>(data.data());
    if (d[0] != 0 && d[1] != 0) {
        return Encoding::UTF_8;
    }

    if (d[0] != 0 && d[1] == 0) {
        return Encoding::UTF_16LE;
    }

    if (d[0] == 0 && d[1] != 0) {
        return Encoding::UTF_16BE;
    }

    return Encoding::UNKNOWN;
}

void UtfCodec::utf8to16(std::string_view src, std::u16string &dst) {
    try {
        utf8::utf8to16(src.begin(), src.end(), std::back_inserter(dst));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
}

void UtfCodec::utf16to8(std::u16string_view src, std::string &dst) {
    try {
        utf8::utf16to8(src.begin(), src.end(), std::back_inserter(dst));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
}

void UtfCodec::utf8to32(std::string_view src, std::u32string &dst) {
    try {
        utf8::utf8to32(src.begin(), src.end(), std::back_inserter(dst));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
}

void UtfCodec::utf32to8(std::u32string_view src, std::string &dst) {
    try {
        utf8::utf32to8(src.begin(), src.end(), std::back_inserter(dst));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
}

bool UtfCodec::is_valid_utf8(const std::string_view &src) { return utf8::is_valid(src.begin(), src.end()); }

void UtfCodec::replace_invalid(std::string_view src, std::string &dst) {
    try {
        utf8::replace_invalid(src.begin(), src.end(), std::back_inserter(dst));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
}

// ============================
// String
// ============================

String::String() noexcept = default;

String::String(const char16_t *str) : data_(str ? str : u"") {}

String::String(std::u16string_view str) : data_(str) {}

String::String(const Char &ch) : data_(1, ch.unicode()) {}

String::String(const Char *unicode, size_t size) {
    if (!unicode) {
        data_.clear();
        return;
    }

    static_assert(sizeof(Char) == sizeof(char16_t));
    const char16_t *str = reinterpret_cast<const char16_t *>(unicode);
    if (size == muse::nidx) {
        data_ = str;
    } else {
        data_.assign(str, size);
    }
}

void String::reserve(size_t i) { data_.reserve(i); }

bool String::is_equal_ignore_case(const String &s) const noexcept {
    const std::u16string_view a{const_str()};
    const std::u16string_view b{s.const_str()};

    if (a.size() != b.size()) {
        return false;
    }

    return base::equal(a.begin(), a.end(), b.begin(),
                       [](const char16_t c1, const char16_t c2) { return Char::to_lower(c1) == Char::to_lower(c2); });
}

bool String::operator==(const AsciiStringView &s) const {
    if (size() != s.size()) {
        return false;
    }

    for (size_t i = 0; i < s.size(); ++i) {
        if (at(i).to_ascii() != s.at(i).ascii()) {
            return false;
        }
    }
    return true;
}

bool String::operator==(const char *s) const {
    if (!s) {
        return false;
    }

    std::string_view v(s);
    if (size() != v.size()) {
        return false;
    }

    for (size_t i = 0; i < v.size(); ++i) {
        IF_ASSERT_FAILED(Char::is_ascii(v.at(i))) {}
        if (at(i).to_ascii() != v.at(i)) {
            return false;
        }
    }
    return true;
}

String &String::operator=(const char16_t *str) {
    data_ = str;
    return *this;
}

String &String::operator+=(const char16_t *s) {
    data_ += s;
    return *this;
}

char16_t String::operator[](size_t i) const noexcept { return const_str()[i]; }

char16_t &String::operator[](size_t i) noexcept { return data_[i]; }

String &String::append(Char ch) {
    data_ += ch.unicode();
    return *this;
}

String &String::append(const String &s) {
    data_ += s.const_str();
    return *this;
}

String &String::prepend(Char ch) {
    data_ = ch.unicode() + const_str();
    return *this;
}

String &String::prepend(const String &s) {
    data_ = s.const_str() + const_str();
    return *this;
}

String String::from_utf16_le(const ByteArray &data) {
    //make sure len is divisible by 2
    size_t len = data.size();
    if (len % 2) {
        len--;
    }

    if (len < 2) {
        return String();
    }

    String u16;
    u16.reserve(len / 2);
    std::u16string &mut = u16.data_;

    const uint8_t *d = data.const_data();
    size_t start = 0;
    if (std::memcmp(d, ::u16_le_bom, 2) == 0) {
        start += 2;
    }

    for (size_t i = start; i < len;) {
        //little-endian
        int lo = d[i++] & 0xFF;
        int hi = d[i++] & 0xFF;
        mut.push_back(hi << 8 | lo);
    }

    return u16;
}

String String::from_utf16_be(const ByteArray &data) {
    //make sure len is divisible by 2
    size_t len = data.size();
    if (len % 2) {
        len--;
    }

    if (len < 2) {
        return String();
    }

    String u16;
    u16.reserve(len / 2);
    std::u16string &mut = u16.data_;

    const uint8_t *d = data.const_data();
    size_t start = 0;
    if (std::memcmp(d, ::u16_be_bom, 2) == 0) {
        start += 2;
    }

    for (size_t i = start; i < len;) {
        //big-endian
        int hi = d[i++] & 0xFF;
        int lo = d[i++] & 0xFF;
        mut.push_back(hi << 8 | lo);
    }

    return u16;
}

String String::from_utf8(const char *str) {
    if (!str) {
        return String();
    }
    return from_utf8(base::StrView(str));
}

String String::from_utf8(const base::StrView str) {
    String s;
    if (!str.empty()) {
        UtfCodec::utf8to16(std::string_view(str.data(), str.size()), s.data_);
    }
    return s;
}

String String::from_utf8(const ByteArray &data) {
    if (data.empty()) {
        return String();
    }
    String s;
    UtfCodec::utf8to16(std::string_view(data.const_char(), data.size()), s.data_);
    return s;
}

ByteArray String::to_utf8() const {
    ByteArray ba;
    std::u16string_view v(const_str());
    try {
        utf8::utf16to8(v.begin(), v.end(), std::back_inserter(ba));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
    return ba;
}

String String::from_ascii(const char *str, size_t size) {
    if (!str) {
        return String();
    }

    size = (size == muse::nidx) ? std::strlen(str) : size;
    String s;
    std::u16string &data = s.data_;
    data.resize(size);
    for (size_t i = 0; i < size; ++i) {
        data[i] = Char::from_ascii(str[i]).unicode();
    }
    return s;
}

ByteArray String::to_ascii(bool *ok) const {
    ByteArray ba;
    ba.resize(size());

    if (ok) {
        *ok = true;
    }

    for (size_t i = 0; i < size(); ++i) {
        bool cok = false;
        char ch = Char::to_ascii(const_str().at(i), &cok);
        if (!cok && ok) {
            *ok = false;
        }
        ba[i] = static_cast<uint8_t>(ch);
    }
    return ba;
}

String String::from_std_string(const std::string &str) {
    String s;
    UtfCodec::utf8to16(std::string_view(str), s.data_);
    return s;
}

std::string String::to_std_string() const {
    std::string s;
    UtfCodec::utf16to8(std::u16string_view(const_str()), s);
    return s;
}

base::String String::to_base_string() const {
    base::String s;
    const std::u16string_view v(const_str());
    if (v.empty()) {
        return s;
    }
    if (v.size() > base::String::sso_capacity) {
        s.reserve(v.size());
    }
    try {
        utf8::utf16to8(v.begin(), v.end(), std::back_inserter(s));
    } catch (const std::exception &e) {
        LOGE() << e.what();
    }
    return s;
}

std::u16string String::to_std_u16_string() const { return const_str(); }

String String::from_ucs4(const char32_t *str, size_t size) {
    std::u32string_view v32;
    if (size == muse::nidx) {
        v32 = std::u32string_view(str);
    } else {
        v32 = std::u32string_view(str, size);
    }

    std::string s8;
    UtfCodec::utf32to8(v32, s8);

    String s;
    UtfCodec::utf8to16(s8, s.data_);
    return s;
}

String String::from_ucs4(char32_t chr) { return from_ucs4(&chr, 1); }

std::u32string String::to_std_u32_string() const {
    std::string s;
    UtfCodec::utf16to8(const_str(), s);
    std::u32string s32;
    UtfCodec::utf8to32(s, s32);
    return s32;
}

size_t String::size() const noexcept { return const_str().size(); }

bool String::empty() const noexcept { return const_str().empty(); }

void String::clear() noexcept { data_.clear(); }

Char String::at(size_t i) const {
    IF_ASSERT_FAILED(i < size()) { return Char(); }
    return Char(const_str().at(i));
}

bool String::contains(const Char &ch) const { return const_str().find(ch.unicode()) != std::u16string::npos; }

bool String::contains(const String &str, CaseSensitivity cs) const {
    if (cs == CaseSensitivity::CASE_SENSITIVE) {
        return const_str().find(str.const_str()) != std::u16string::npos;
    } else {
        std::u16string self = const_str();
        for (char16_t &c : self) {
            c = Char::to_lower(c);
        }
        std::u16string other = str.const_str();
        for (char16_t &c : other) {
            c = Char::to_lower(c);
        }
        return self.find(other) != std::u16string::npos;
    }
}

int String::count(const Char &ch) const {
    int count = 0;
    for (size_t i = 0; i < const_str().size(); ++i) {
        if (const_str().at(i) == ch.unicode()) {
            ++count;
        }
    }
    return count;
}

int String::count(const String &str) const {
    int count = 0;
    std::string::size_type pos = 0;
    std::u16string other_str = str.const_str();
    while ((pos = const_str().find(other_str, pos)) != std::string::npos) {
        ++count;
        pos += str.size();
    }
    return count;
}

size_t String::index_of(const Char &ch, size_t from) const {
    for (size_t i = from; i < const_str().size(); ++i) {
        if (const_str().at(i) == ch.unicode()) {
            return i;
        }
    }
    return muse::nidx;
}

size_t String::index_of(const String &str, size_t from) const { return const_str().find(str.const_str(), from); }

size_t String::index_of(const char16_t *str, size_t from) const { return const_str().find(str, from); }

size_t String::last_index_of(const Char &ch, size_t from) const {
    from = base::min(from, const_str().size() - 1);

    for (int i = static_cast<int>(from); i >= 0; --i) {
        if (const_str().at(i) == ch.unicode()) {
            return i;
        }
    }
    return muse::nidx;
}

bool String::starts_with(const String &str, CaseSensitivity cs) const {
    if (str.size() > size()) {
        return false;
    }

    for (size_t i = 0; i < str.size(); ++i) {
        if (Char(const_str().at(i)) == str.at(i)) {
            continue;
        }

        if (cs == CASE_INSENSITIVE) {
            if (Char::to_lower(const_str().at(i)) == Char::to_lower(str.const_str().at(i))) {
                continue;
            }
        }

        return false;
    }

    return true;
}

bool String::starts_with(char16_t ch, CaseSensitivity cs) const {
    if (empty()) {
        return false;
    }

    if (const_str().front() == ch) {
        return true;
    }

    if (cs == CASE_INSENSITIVE) {
        if (Char::to_lower(const_str().front()) == Char::to_lower(ch)) {
            return true;
        }
    }

    return false;
}

bool String::ends_with(const String &str, CaseSensitivity cs) const {
    if (str.size() > size()) {
        return false;
    }

    size_t start = size() - str.size();
    for (size_t i = 0; i < str.size(); ++i) {
        if (const_str().at(start + i) == str.at(i)) {
            continue;
        }

        if (cs == CASE_INSENSITIVE) {
            if (Char::to_lower(const_str().at(start + i)) == Char::to_lower(str.const_str().at(i))) {
                continue;
            }
        }

        return false;
    }

    return true;
}

bool String::ends_with(char16_t ch, CaseSensitivity cs) const {
    if (empty()) {
        return false;
    }

    if (const_str().back() == ch) {
        return true;
    }

    if (cs == CASE_INSENSITIVE) {
        if (Char::to_lower(const_str().back()) == Char::to_lower(ch)) {
            return true;
        }
    }

    return false;
}

StringList String::split(const Char &ch, SplitBehavior behavior) const {
    StringList out;
    std::size_t current, previous = 0;
    current = const_str().find(ch.unicode());
    while (current != std::string::npos) {
        String sub = mid(previous, current - previous);
        if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
            // skip
        } else {
            out.push_back(base::move(sub));
        }
        previous = current + 1;
        current = const_str().find(ch.unicode(), previous);
    }
    String sub = mid(previous, current - previous);
    if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
        // skip
    } else {
        out.push_back(base::move(sub));
    }

    return out;
}

StringList String::split(const String &str, SplitBehavior behavior) const {
    StringList out;
    std::size_t current, previous = 0;
    current = const_str().find(str.const_str());
    while (current != std::string::npos) {
        String sub = mid(previous, current - previous);
        if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
            // skip
        } else {
            out.push_back(base::move(sub));
        }
        previous = current + str.size();
        current = const_str().find(str.const_str(), previous);
    }
    String sub = mid(previous, current - previous);
    if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
        // skip
    } else {
        out.push_back(base::move(sub));
    }

    return out;
}

String &String::replace(const String &before, const String &after) {
    if (before == after) {
        return *this;
    }
    std::u16string &str = data_;
    size_t start_pos = 0;
    while ((start_pos = str.find(before.const_str(), start_pos)) != std::string::npos) {
        str.replace(start_pos, before.size(), after.const_str());
        start_pos += after.size(); // Handles case where 'after' is a substring of 'before'
    }
    return *this;
}

String &String::replace(char16_t before, char16_t after) {
    std::u16string &str = data_;
    for (size_t i = 0; i < str.size(); ++i) {
        if (str.at(i) == before) {
            str[i] = after;
        }
    }
    return *this;
}

String &String::insert(size_t position, const String &str) {
    data_.insert(position, str.const_str());
    return *this;
}

String &String::remove(const Char &ch) { return remove(ch.unicode()); }

String &String::remove(char16_t ch) {
    auto it = const_str().find(ch);
    if (it != std::u16string::npos) {
        data_.erase(it, 1);
    }
    return *this;
}

String &String::remove(size_t position, size_t n) {
    data_.erase(position, n);
    return *this;
}

void String::chop(size_t n) {
    if (n >= size()) {
        n = size();
    }

    remove(size() - n);
}

void String::truncate(size_t position) { data_.resize(position); }

static constexpr bool is1_to9(char16_t chr) { return u'1' <= chr && chr <= '9'; }

void String::do_args(std::u16string &out, base::Span<const std::u16string_view> args) const {
    struct Part {
        std::u16string_view substr;
        size_t arg_idx_to_insert_after = muse::nidx;
    };

    const std::u16string &str = const_str();
    const std::u16string_view view(str);
    base::Vec<Part> parts;

    {
        std::size_t current_percent_idx = view.find(u'%'), part_start_idx = 0;

        while (current_percent_idx != std::string::npos) {
            std::u16string_view sub = view.substr(part_start_idx, current_percent_idx - part_start_idx);
            std::size_t next_char_idx = current_percent_idx + 1;
            if (next_char_idx < view.size() && is1_to9(view.at(next_char_idx))) {
                size_t arg_idx = view.at(next_char_idx) - u'1';
                parts.push_back({base::move(sub), arg_idx});
                part_start_idx = next_char_idx + 1;
            }
            current_percent_idx = view.find(u'%', next_char_idx);
        }

        std::u16string_view sub = view.substr(part_start_idx);
        parts.push_back({base::move(sub)});
    }

    {
        for (const auto &[substr, arg_idx_to_insert_after] : parts) {
            if (!substr.empty()) {
                out += substr;
            }

            if (arg_idx_to_insert_after != muse::nidx) {
                if (arg_idx_to_insert_after < args.size()) {
                    out += args[arg_idx_to_insert_after];
                } else {
                    // When there are 5 args, %6 becomes %1
                    out.push_back(u'%');
                    out.push_back(u'1' + static_cast<char16_t>(arg_idx_to_insert_after - args.size()));
                }
            }
        }
    }
}

String String::arg(const String &val) const {
    String s;
    const base::Array<std::u16string_view, 1> args{std::u16string_view(val.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2) const {
    String s;
    const base::Array<std::u16string_view, 2> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3) const {
    String s;
    const base::Array<std::u16string_view, 3> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str()),
                                                   std::u16string_view(val3.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4) const {
    String s;
    const base::Array<std::u16string_view, 4> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str()),
                                                   std::u16string_view(val3.const_str()), std::u16string_view(val4.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4, const String &val5) const {
    String s;
    const base::Array<std::u16string_view, 5> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str()),
                                                   std::u16string_view(val3.const_str()), std::u16string_view(val4.const_str()),
                                                   std::u16string_view(val5.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::mid(size_t pos, size_t count) const {
    String s;
    if (pos > size()) {
        return s;
    }
    s.data_ = const_str().substr(pos, count);
    return s;
}

String String::left(size_t n) const { return mid(0, n); }

String String::right(size_t n) const { return mid(size() - n); }

String String::trimmed() const {
    String s = *this;
    trim_helper(s.data_);
    return s;
}

String String::simplified() const {
    //! TODO
    return *this;
}

String String::to_xml_escaped(char16_t c) {
    switch (c) {
        case u'<': return String(u"&lt;");
        case u'>': return String(u"&gt;");
        case u'&': return String(u"&amp;");
        case u'\"': return String(u"&quot;");
        default:
            // ignore invalid characters in xml 1.0
            if ((c < 0x0020 && c != 0x0009 && c != 0x000A && c != 0x000D)) {
                return String();
            }
            return String(Char(c));
    }
}

String String::to_xml_escaped(const String &s) {
    String escaped;
    escaped.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char16_t c = s.at(i).unicode();
        escaped += to_xml_escaped(c);
    }
    return escaped;
}

String String::to_xml_escaped() const { return to_xml_escaped(*this); }

String String::decode_xml_entities(const String &input_src) {
    const auto src = input_src.view();
    size_t start = src.find(u"&#");
    if (start == src.npos) {
        return input_src;
    }

    String result;
    result.data_.reserve(src.size());
    size_t copied = 0;
    while (start != src.npos) {
        size_t end = start + 2;
        int value = 0;
        bool overflow = false;
        while (end < src.size() && textscan::is_digit(src[end])) {
            const int digit = src[end++] - u'0';
            if (!overflow && value <= (0x10FFFF - digit) / 10) {
                value = value * 10 + digit;
            } else {
                overflow = true;
            }
        }
        if (!overflow && (value < 0xD800 || value > 0xDFFF) && end > start + 2 && end < src.size() && src[end] == u';') {
            result.data_.append(src.substr(copied, start - copied));
            if (value >= 0x10000) {
                const int supplementary = value - 0x10000;
                result.data_.push_back(static_cast<char16_t>(0xD800 + (supplementary >> 10)));
                result.data_.push_back(static_cast<char16_t>(0xDC00 + (supplementary & 0x3FF)));
            } else {
                result.data_.push_back(static_cast<char16_t>(value));
            }
            copied = ++end;
        }
        start = src.find(u"&#", end);
    }
    result.data_.append(src.substr(copied));
    return result;
}

String String::to_lower() const {
    //! TODO
    String s = *this;
    for (char16_t &c : s.data_) {
        c = Char::to_lower(c);
    }
    return s;
}

String String::to_upper() const {
    //! TODO
    String s = *this;
    for (char16_t &c : s.data_) {
        c = Char::to_upper(c);
    }
    return s;
}

int String::to_int(bool *ok, int base) const {
    ByteArray ba = to_utf8();
    return to_int_helper(std::string_view(ba.const_char(), ba.size()), ok, base);
}

unsigned int String::to_u_int(bool *ok, int base) const {
    ByteArray ba = to_utf8();
    return to_uint_helper(std::string_view(ba.const_char(), ba.size()), ok, base);
}

String String::number(int n, int base) {
    IF_ASSERT_FAILED(base >= 2 && base <= 36) { base = 10; }
    base::Array<char, 34> buf{};
    std::to_chars_result res{};
    if (base == 16) {
        res = std::to_chars(buf.data(), buf.data() + buf.size(), static_cast<unsigned int>(n), 16);
    } else {
        res = std::to_chars(buf.data(), buf.data() + buf.size(), n, base);
    }
    IF_ASSERT_FAILED(res.ec == std::errc{}) { return {}; }
    return from_ascii(buf.data(), static_cast<size_t>(res.ptr - buf.data()));
}

String String::number(int64_t n) {
    const base::String s = base::format("{}", n);
    return from_ascii(s.c_str(), s.size());
}

String String::number(size_t n) {
    const base::String s = base::format("{}", n);
    return from_ascii(s.c_str(), s.size());
}

String String::number(double n, int prec) {
    std::string s;
    base::Array<char, 64> stack_buf{};
    auto [last, ec] = std::to_chars(stack_buf.data(), stack_buf.data() + stack_buf.size(), n, std::chars_format::fixed, prec);
    if (ec == std::errc{}) {
        s.assign(stack_buf.data(), static_cast<size_t>(last - stack_buf.data()));
    } else if (ec == std::errc::value_too_large) {
        size_t cap = 512;
        while (true) {
            s.resize(cap);
            auto [heap_last, heap_ec] = std::to_chars(s.data(), s.data() + s.size(), n, std::chars_format::fixed, prec);
            if (heap_ec == std::errc{}) {
                s.resize(static_cast<size_t>(heap_last - s.data()));
                break;
            }
            if (heap_ec != std::errc::value_too_large) {
                return {};
            }
            cap *= 2;
        }
    } else {
        return {};
    }

    size_t corrected_idx = s.size() - 1;

    // remove extra '0'
    auto pos = s.find('.');
    if (pos != std::string::npos) {
        if (s.back() == '0') {
            for (int i = static_cast<int>(s.size() - 1); i > 0; --i) {
                if (s.at(i) != '0') {
                    corrected_idx = i;
                    break;
                }
            }
        }
    }

    if (s.at(corrected_idx) == '.') {
        --corrected_idx;
    }

    // remove extra '-'
    const char *cs = s.c_str();
    if (corrected_idx == 1 && std::strncmp(cs, "-0", 2) == 0) {
        ++cs;
        --corrected_idx;
    }

    return from_ascii(cs, corrected_idx + 1);
}

float String::to_float(bool *ok) const { return static_cast<float>(to_double(ok)); }

double String::to_double(bool *ok) const {
    ByteArray ba = to_utf8();
    return to_double_helper(std::string_view(ba.const_char(), ba.size()), ok);
}

// ============================
// StringList
// ============================
StringList &StringList::append(const StringList &l) {
    for (const String &s : l) {
        push_back(s);
    }
    return *this;
}

StringList StringList::filter(const String &str) const {
    StringList result;
    for (const String &s : *this) {
        if (s.contains(str)) {
            result << s;
        }
    }
    return result;
}

String StringList::join(const String &sep) const {
    String res;
    for (size_t i = 0; i < size(); ++i) {
        if (i) {
            res += sep;
        }
        res += at(i);
    }
    return res;
}

void StringList::insert(size_t idx, const String &str) { std::vector<String>::insert(begin() + idx, str); }

void StringList::insert(const_iterator it, const String &str) { std::vector<String>::insert(it, str); }

void StringList::replace(size_t idx, const String &str) { this->operator[](idx) = str; }

bool StringList::remove_all(const String &str) { return muse::remove<String>(*this, str); }

void StringList::remove_at(size_t i) { erase(begin() + i); }

std::vector<std::string> StringList::to_std_string_list() const {
    std::vector<std::string> result;
    result.reserve(size());
    for (const String &s : *this) {
        result.push_back(s.to_std_string());
    }
    return result;
}

// ============================
// AsciiChar
// ============================

char AsciiChar::to_lower(char ch) noexcept { return static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); }

char AsciiChar::to_upper(char ch) noexcept { return static_cast<char>(std::toupper(static_cast<unsigned char>(ch))); }

// ============================
// AsciiStringView
// ============================
const char *AsciiStringView::ascii() const noexcept { return data_; }

size_t AsciiStringView::size() const noexcept { return size_; }

bool AsciiStringView::empty() const noexcept { return size_ == 0; }

AsciiChar AsciiStringView::at(size_t i) const {
    IF_ASSERT_FAILED(i < size()) { return AsciiChar(); }
    return AsciiChar(data_[i]);
}

bool AsciiStringView::contains(char ch) const noexcept { return index_of(ch) != muse::nidx; }

size_t AsciiStringView::index_of(char ch) const noexcept {
    for (size_t i = 0; i < size_; ++i) {
        if (data_[i] == ch) {
            return i;
        }
    }
    return muse::nidx;
}

int AsciiStringView::to_int(bool *ok, int base) const { return to_int_helper(std::string_view(data_, size_), ok, base); }

double AsciiStringView::to_double(bool *ok) const { return to_double_helper(std::string_view(data_, size_), ok); }
