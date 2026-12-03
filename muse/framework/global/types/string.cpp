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
#include <string_view>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/charconv.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/utility.h>
#include <loia/vec.h>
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

    const auto parsed = loia::from_chars<unsigned long long>(loia::StrView(sv.data(), sv.size()), base);
    if (!parsed) {
        return false;
    }
    mag = *parsed;
    return true;
}

static int to_int_helper(std::string_view sv, bool *ok, int base) {
    bool negative = false;
    unsigned long long mag = 0;
    constexpr unsigned long long max_pos = static_cast<unsigned long long>(loia::max_value<int>());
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
            return loia::min_value<int>();
        }
        return -static_cast<int>(mag);
    }
    return static_cast<int>(mag);
}

static unsigned int to_uint_helper(std::string_view sv, bool *ok, int base) {
    bool negative = false;
    unsigned long long mag = 0;
    if (!parse_int_magnitude(sv, base, negative, mag) || negative || mag > loia::max_value<unsigned int>()) {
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

    const bool is_hex = sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') &&
                        (std::isxdigit(static_cast<unsigned char>(sv[2])) ||
                         (sv[2] == '.' && sv.size() >= 4 && std::isxdigit(static_cast<unsigned char>(sv[3]))));
    if (is_hex) {
        sv.remove_prefix(2);
        double v = 0.0;
        const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), v, std::chars_format::hex);
        const bool my_ok = (ptr != sv.data()) && (ec == std::errc{});
        if (ok) {
            *ok = my_ok;
        }
        if (!my_ok) {
            return 0.0;
        }
        return negative ? -v : v;
    }

    const auto parsed = loia::from_chars_prefix<double>(loia::StrView(sv.data(), sv.size()));
    const bool my_ok = parsed.is_ok();
    if (ok) {
        *ok = my_ok;
    }
    if (!my_ok) {
        return 0.0;
    }
    return negative ? -parsed->value : parsed->value;
}

static void ltrim_helper(std::u16string &s) {
    s.erase(s.begin(), loia::find_if(s.begin(), s.end(), [](char16_t ch) { return !Char::is_space(ch); }));
}

static void rtrim_helper(std::u16string &s) {
    s.erase(loia::find_if(s.rbegin(), s.rend(), [](char16_t ch) { return !Char::is_space(ch); }).base(), s.end());
}

static void trim_helper(std::u16string &s) {
    ltrim_helper(s);
    rtrim_helper(s);
}

static void append_codepoint_u16(std::u16string &dst, char32_t cp) {
    if (Char::requires_surrogates(cp)) {
        dst.push_back(Char::high_surrogate(cp));
        dst.push_back(Char::low_surrogate(cp));
    } else {
        dst.push_back(static_cast<char16_t>(cp));
    }
}

char Char::to_ascii(char32_t c, bool *ok) noexcept {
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

bool Char::is_letter(char32_t c) noexcept { return c <= 0x7F && std::isalpha(static_cast<unsigned char>(c)) != 0; }

bool Char::is_space(char32_t c) noexcept {
    //! Mirrors the code points QChar::isSpace() accepts above ASCII; keeping the
    //! set here explicit avoids narrowing c to unsigned char, which would alias
    //! non-Latin1 code points onto ASCII ones (u'\u4f20' onto a space, for instance).
    static constexpr loia::Array<char32_t, 19> non_ascii_spaces{U'\u0085', U'\u00A0', U'\u1680', U'\u2000', U'\u2001', U'\u2002', U'\u2003',
                                                                U'\u2004', U'\u2005', U'\u2006', U'\u2007', U'\u2008', U'\u2009', U'\u200A',
                                                                U'\u2028', U'\u2029', U'\u202F', U'\u205F', U'\u3000'};

    if (c <= 0x7F) {
        return c == U' ' || (c >= U'\t' && c <= U'\r');
    }
    const auto *it = loia::lower_bound(non_ascii_spaces.begin(), non_ascii_spaces.end(), c);
    return it != non_ascii_spaces.end() && *it == c;
}

bool Char::is_digit(char32_t c) noexcept { return c >= U'0' && c <= U'9'; }

int Char::digit_value() const noexcept {
    if (!is_digit()) {
        return -1;
    }
    return static_cast<int>(ch_ - U'0');
}

bool Char::is_punct(char32_t ch) noexcept { return ch <= 0x7F && std::ispunct(static_cast<unsigned char>(ch)) != 0; }

char32_t Char::to_lower(char32_t ch) noexcept {
    if (ch <= 0x7F) {
        return static_cast<char32_t>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return ch;
}

char32_t Char::to_upper(char32_t ch) noexcept {
    if (ch <= 0x7F) {
        return static_cast<char32_t>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return ch;
}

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

String::String() noexcept = default;

String::String(const char16_t *str) : data_(str ? str : u"") {}

String::String(std::u16string_view str) : data_(str) {}

String::String(const Char &ch) { append_codepoint_u16(data_, ch.unicode()); }

void String::reserve(size_t i) { data_.reserve(i); }

bool String::is_equal_ignore_case(const String &s) const noexcept {
    const std::u16string_view a{const_str()};
    const std::u16string_view b{s.const_str()};

    if (a.size() != b.size()) {
        return false;
    }

    return loia::equal(a.begin(), a.end(), b.begin(), b.end(),
                       [](const char16_t c1, const char16_t c2) noexcept { return Char::to_lower(c1) == Char::to_lower(c2); });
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
    append_codepoint_u16(data_, ch.unicode());
    return *this;
}

String &String::append(const String &s) {
    data_ += s.const_str();
    return *this;
}

String &String::prepend(Char ch) {
    if (Char::requires_surrogates(ch.unicode())) {
        const char16_t pair[2] = {Char::high_surrogate(ch.unicode()), Char::low_surrogate(ch.unicode())};
        data_.insert(0, pair, 2);
    } else {
        data_.insert(0, 1, static_cast<char16_t>(ch.unicode()));
    }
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
    return from_utf8(loia::StrView(str));
}

String String::from_utf8(const loia::StrView str) {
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
        data[i] = static_cast<char16_t>(Char::from_ascii(str[i]).unicode());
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

loia::String String::to_loia_string() const {
    loia::String s;
    const std::u16string_view v(const_str());
    if (v.empty()) {
        return s;
    }
    if (v.size() > loia::String::sso_capacity) {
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

CodePointStep String::decode_at(size_t offset) const noexcept {
    if (offset >= data_.size()) {
        return {0, offset, 0};
    }
    const char16_t u0 = data_[offset];
    if (Char::is_high_surrogate(u0) && offset + 1 < data_.size()) {
        const char16_t u1 = data_[offset + 1];
        if (Char::is_low_surrogate(u1)) {
            return {Char::surrogate_to_ucs4(u0, u1), offset, 2};
        }
    }
    return {static_cast<char32_t>(u0), offset, 1};
}

CodePointStep String::decode_before(size_t end_offset) const noexcept {
    if (end_offset == 0 || data_.empty()) {
        return {0, 0, 0};
    }
    const size_t clamped = loia::min(end_offset, data_.size());
    const size_t last = clamped - 1;
    const char16_t u1 = data_[last];
    if (Char::is_low_surrogate(u1) && last > 0) {
        const char16_t u0 = data_[last - 1];
        if (Char::is_high_surrogate(u0)) {
            return {Char::surrogate_to_ucs4(u0, u1), last - 1, 2};
        }
    }
    return {static_cast<char32_t>(u1), last, 1};
}

Char String::first_codepoint() const noexcept {
    if (data_.empty()) {
        return Char();
    }
    return Char(decode_at(0).cp);
}

size_t String::codepoint_count() const noexcept { return codepoint_count(0, data_.size()); }

size_t String::codepoint_count(size_t offset, size_t len) const noexcept {
    if (offset >= data_.size() || len == 0) {
        return 0;
    }
    const size_t end = offset + loia::min(len, data_.size() - offset);
    size_t count = 0;
    size_t pos = offset;
    while (pos < end) {
        if (pos + 1 < end && Char::is_high_surrogate(data_[pos]) && Char::is_low_surrogate(data_[pos + 1])) {
            pos += 2;
        } else {
            pos += 1;
        }
        ++count;
    }
    return count;
}

size_t String::offset_for_codepoint(size_t cp_index) const noexcept {
    size_t pos = 0;
    size_t idx = 0;
    while (pos < data_.size() && idx < cp_index) {
        pos += decode_at(pos).len;
        ++idx;
    }
    return pos;
}

bool String::contains(const Char &ch) const { return index_of(ch) != muse::nidx; }

bool String::contains(const String &str, CaseSensitivity cs) const {
    if (cs == CaseSensitivity::CASE_SENSITIVE) {
        return const_str().find(str.const_str()) != std::u16string::npos;
    } else {
        std::u16string self = const_str();
        for (char16_t &c : self) {
            c = static_cast<char16_t>(Char::to_lower(c));
        }
        std::u16string other = str.const_str();
        for (char16_t &c : other) {
            c = static_cast<char16_t>(Char::to_lower(c));
        }
        return self.find(other) != std::u16string::npos;
    }
}

int String::count(const Char &ch) const {
    if (Char::requires_surrogates(ch.unicode())) {
        return count(String(ch));
    }
    const char16_t target = static_cast<char16_t>(ch.unicode());
    int count = 0;
    for (size_t i = 0; i < const_str().size(); ++i) {
        if (const_str().at(i) == target) {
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
    if (Char::requires_surrogates(ch.unicode())) {
        const char16_t pair[2] = {Char::high_surrogate(ch.unicode()), Char::low_surrogate(ch.unicode())};
        const size_t pos = const_str().find(pair, from, 2);
        return pos == std::u16string::npos ? muse::nidx : pos;
    }
    const size_t pos = const_str().find(static_cast<char16_t>(ch.unicode()), from);
    return pos == std::u16string::npos ? muse::nidx : pos;
}

size_t String::index_of(const String &str, size_t from) const { return const_str().find(str.const_str(), from); }

size_t String::index_of(const char16_t *str, size_t from) const { return const_str().find(str, from); }

size_t String::last_index_of(const Char &ch, size_t from) const {
    if (const_str().empty()) {
        return muse::nidx;
    }
    if (Char::requires_surrogates(ch.unicode())) {
        const char16_t pair[2] = {Char::high_surrogate(ch.unicode()), Char::low_surrogate(ch.unicode())};
        const size_t pos = const_str().rfind(pair, from, 2);
        return pos == std::u16string::npos ? muse::nidx : pos;
    }
    const size_t pos = const_str().rfind(static_cast<char16_t>(ch.unicode()), from);
    return pos == std::u16string::npos ? muse::nidx : pos;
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
    if (Char::requires_surrogates(ch.unicode())) {
        return split(String(ch), behavior);
    }
    const char16_t sep = static_cast<char16_t>(ch.unicode());
    StringList out;
    std::size_t current, previous = 0;
    current = const_str().find(sep);
    while (current != std::string::npos) {
        String sub = mid(previous, current - previous);
        if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
            // skip
        } else {
            out.push_back(loia::move(sub));
        }
        previous = current + 1;
        current = const_str().find(sep, previous);
    }
    String sub = mid(previous, current - previous);
    if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
        // skip
    } else {
        out.push_back(loia::move(sub));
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
            out.push_back(loia::move(sub));
        }
        previous = current + str.size();
        current = const_str().find(str.const_str(), previous);
    }
    String sub = mid(previous, current - previous);
    if (behavior == SplitBehavior::SKIP_EMPTY_PARTS && sub.empty()) {
        // skip
    } else {
        out.push_back(loia::move(sub));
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

String &String::replace(Char before, Char after) {
    if (before == after) {
        return *this;
    }
    if (Char::requires_surrogates(before.unicode()) || Char::requires_surrogates(after.unicode())) {
        return replace(String(before), String(after));
    }
    const char16_t b = static_cast<char16_t>(before.unicode());
    const char16_t a = static_cast<char16_t>(after.unicode());
    for (char16_t &unit : data_) {
        if (unit == b) {
            unit = a;
        }
    }
    return *this;
}

String &String::insert(size_t position, const String &str) {
    data_.insert(position, str.const_str());
    return *this;
}

String &String::remove(const Char &ch) {
    if (Char::requires_surrogates(ch.unicode())) {
        const char16_t pair[2] = {Char::high_surrogate(ch.unicode()), Char::low_surrogate(ch.unicode())};
        const size_t pos = const_str().find(pair, 0, 2);
        if (pos != std::u16string::npos) {
            data_.erase(pos, 2);
        }
    } else {
        const size_t pos = const_str().find(static_cast<char16_t>(ch.unicode()));
        if (pos != std::u16string::npos) {
            data_.erase(pos, 1);
        }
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

void String::do_args(std::u16string &out, loia::Span<const std::u16string_view> args) const {
    struct Part {
        std::u16string_view substr;
        size_t arg_idx_to_insert_after = muse::nidx;
    };

    const std::u16string &str = const_str();
    const std::u16string_view view(str);
    loia::Vec<Part> parts;

    {
        std::size_t current_percent_idx = view.find(u'%'), part_start_idx = 0;

        while (current_percent_idx != std::string::npos) {
            std::u16string_view sub = view.substr(part_start_idx, current_percent_idx - part_start_idx);
            std::size_t next_char_idx = current_percent_idx + 1;
            if (next_char_idx < view.size() && is1_to9(view.at(next_char_idx))) {
                size_t arg_idx = view.at(next_char_idx) - u'1';
                parts.push_back({loia::move(sub), arg_idx});
                part_start_idx = next_char_idx + 1;
            }
            current_percent_idx = view.find(u'%', next_char_idx);
        }

        std::u16string_view sub = view.substr(part_start_idx);
        parts.push_back({loia::move(sub)});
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
    const loia::Array<std::u16string_view, 1> args{std::u16string_view(val.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2) const {
    String s;
    const loia::Array<std::u16string_view, 2> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3) const {
    String s;
    const loia::Array<std::u16string_view, 3> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str()),
                                                   std::u16string_view(val3.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4) const {
    String s;
    const loia::Array<std::u16string_view, 4> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str()),
                                                   std::u16string_view(val3.const_str()), std::u16string_view(val4.const_str())};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4, const String &val5) const {
    String s;
    const loia::Array<std::u16string_view, 5> args{std::u16string_view(val1.const_str()), std::u16string_view(val2.const_str()),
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
        char16_t c = s[i];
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
        c = static_cast<char16_t>(Char::to_lower(c));
    }
    return s;
}

String String::to_upper() const {
    //! TODO
    String s = *this;
    for (char16_t &c : s.data_) {
        c = static_cast<char16_t>(Char::to_upper(c));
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
    loia::Array<char, 34> buf{};
    const auto written = base == 16 ? loia::to_chars(buf.span(), static_cast<unsigned int>(n), 16) : loia::to_chars(buf.span(), n, base);
    IF_ASSERT_FAILED(written.has_value()) { return {}; }
    return from_ascii(written->data(), written->size());
}

String String::number(int64_t n) {
    const loia::String s = loia::format("{}", n);
    return from_ascii(s.c_str(), s.size());
}

String String::number(size_t n) {
    const loia::String s = loia::format("{}", n);
    return from_ascii(s.c_str(), s.size());
}

String String::number(double n, int prec) {
    if (prec < 0) {
        return {};
    }
    loia::StrBuf out;
    loia::append_chars(out, n, loia::FloatFormat::Fixed, prec);
    loia::StrView s = out.view();
    if (s.empty()) {
        return {};
    }

    // remove extra '0'
    if (s.contains('.') && s.back() == '0') {
        while (s.size() > 1 && s.back() == '0') {
            s.remove_suffix(1);
        }
    }
    if (s.size() > 1 && s.back() == '.') {
        s.remove_suffix(1);
    }

    // remove extra '-'
    if (s == "-0") {
        s.remove_prefix(1);
    }

    return from_ascii(s.data(), s.size());
}

float String::to_float(bool *ok) const { return static_cast<float>(to_double(ok)); }

double String::to_double(bool *ok) const {
    ByteArray ba = to_utf8();
    return to_double_helper(std::string_view(ba.const_char(), ba.size()), ok);
}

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

char AsciiChar::to_lower(char ch) noexcept { return static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); }

char AsciiChar::to_upper(char ch) noexcept { return static_cast<char>(std::toupper(static_cast<unsigned char>(ch))); }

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
