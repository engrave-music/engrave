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
#include <string_view>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/charconv.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/utf8.h>
#include <loia/utility.h>

#include "bytearray.h"
#include "log.h"
#include "textscan.h"

using namespace muse;

constexpr unsigned char u8_bom[] = {239, 187, 191};
constexpr unsigned char u16_le_bom[] = {255, 254};
constexpr unsigned char u16_be_bom[] = {254, 255};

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
    //! non-Latin1 code points onto ASCII ones (U'\u4f20' onto a space, for instance).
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

UtfCodec::Encoding UtfCodec::xml_encoding(loia::StrView data) noexcept {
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

static loia::String utf16_to_utf8(loia::StrView bytes, bool little_endian) noexcept {
    const auto unit = [&](size_t pos) -> char16_t {
        const auto a = static_cast<unsigned char>(bytes[pos]);
        const auto b = static_cast<unsigned char>(bytes[pos + 1]);
        return static_cast<char16_t>(little_endian ? a | (b << 8) : (a << 8) | b);
    };
    loia::String out;
    out.reserve(bytes.size());
    size_t pos = bytes.size() >= 2 && unit(0) == Char::BYTE_ORDER_MARK ? 2 : 0;
    while (bytes.size() - pos >= 2) {
        const char16_t first = unit(pos);
        pos += 2;
        if (Char::is_high_surrogate(first) && bytes.size() - pos >= 2 && Char::is_low_surrogate(unit(pos))) {
            loia::utf8::append(out, Char::surrogate_to_ucs4(first, unit(pos)));
            pos += 2;
        } else {
            // append replaces an isolated surrogate with U+FFFD.
            loia::utf8::append(out, first);
        }
    }
    if (pos < bytes.size()) loia::utf8::append(out, Char::REPLACEMENT_CHARACTER);
    return out;
}

loia::String UtfCodec::utf16le_to_utf8(loia::StrView data) noexcept { return utf16_to_utf8(data, true); }

loia::String UtfCodec::utf16be_to_utf8(loia::StrView data) noexcept { return utf16_to_utf8(data, false); }

bool UtfCodec::is_valid_utf8(const std::string_view &src) { return loia::utf8::is_valid(src); }

void UtfCodec::replace_invalid(std::string_view src, std::string &dst) {
    const auto valid = loia::utf8::replace_invalid(src);
    dst.append(valid.data(), valid.size());
}

bool String::is_equal_ignore_case(const String &s) const noexcept {
    return size() == s.size() && textscan::starts_with_ignore_case(view(), s.view());
}

String &String::append(Char ch) {
    loia::utf8::append(data_, ch.unicode());
    return *this;
}

String &String::append(loia::StrView s) {
    data_.append(s);
    return *this;
}

String &String::prepend(Char ch) { return prepend(String(ch).view()); }

String &String::prepend(loia::StrView s) {
    if (!s.empty()) data_ = s + data_;
    return *this;
}

String String::from_utf8(const char *str) { return str ? from_utf8(loia::StrView(str)) : String(); }

String String::from_utf8(loia::StrView str) {
    if (loia::utf8::is_valid(str)) {
        return String(str);
    }
    return String(loia::utf8::replace_invalid(str));
}

String String::from_utf8(const ByteArray &data) { return from_utf8(loia::StrView(data.const_char(), data.size())); }

ByteArray String::to_utf8() const { return ByteArray(data(), size()); }

String String::from_ascii(const char *str, size_t size) {
    if (!str) return {};
    const loia::StrView bytes(str, size == muse::nidx ? std::strlen(str) : size);
    size_t prefix = 0;
    while (prefix < bytes.size() && static_cast<unsigned char>(bytes[prefix]) < 0x80) ++prefix;
    String out(bytes.substr(0, prefix));
    for (unsigned char byte : bytes.substr(prefix)) loia::utf8::append(out.data_, byte);
    return out;
}

ByteArray String::to_ascii(bool *ok) const {
    ByteArray out;
    out.reserve(size());
    bool ascii = true;
    for (const auto step : codepoints()) {
        ascii = ascii && Char::is_ascii(step.cp);
        out.push_back(static_cast<uint8_t>(Char::to_ascii(step.cp)));
        // Legacy ASCII output substitutes once per UTF-16 unit.
        if (Char::requires_surrogates(step.cp)) out.push_back('?');
    }
    if (ok) *ok = ascii;
    return out;
}

String String::from_std_string(const std::string &str) { return String(loia::StrView(str)); }

std::string String::to_std_string() const { return std::string(data(), size()); }

loia::String String::to_loia_string() const { return data_; }

std::u16string String::to_std_u16_string() const {
    std::u16string out;
    for (const auto step : codepoints()) append_codepoint_u16(out, step.cp);
    return out;
}

String String::from_ucs4(const char32_t *str, size_t size) {
    if (!str) return {};
    const std::u32string_view input(str, size == muse::nidx ? std::char_traits<char32_t>::length(str) : size);
    String out;
    out.reserve(input.size());
    for (char32_t cp : input) loia::utf8::append(out.data_, cp);
    return out;
}

String String::from_ucs4(char32_t chr) { return String(Char(chr)); }

std::u32string String::to_std_u32_string() const {
    std::u32string out;
    for (const auto step : codepoints()) out.push_back(step.cp);
    return out;
}

size_t String::size() const noexcept { return data_.size(); }

bool String::empty() const noexcept { return data_.empty(); }

void String::clear() noexcept { data_.clear(); }

Char String::at(size_t i) const {
    IF_ASSERT_FAILED(i < size()) { return {}; }
    return Char(static_cast<unsigned char>(data_[i]));
}

CodePointStep String::decode_at(size_t offset) const noexcept {
    const auto step = loia::utf8::decode_next(view(), offset);
    return {step.cp, offset, step.len};
}

CodePointStep String::decode_before(size_t end_offset) const noexcept {
    const auto step = loia::utf8::decode_prev(view(), end_offset);
    return {step.cp, loia::min(end_offset, size()) - step.len, step.len};
}

Char String::first_codepoint() const noexcept { return Char(loia::utf8::decode_next(view()).cp); }

size_t String::codepoint_count() const noexcept { return loia::utf8::codepoint_count(view()); }

size_t String::codepoint_count(size_t offset, size_t len) const noexcept {
    return offset < size() ? loia::utf8::codepoint_count(view().substr(offset, len)) : 0;
}

size_t String::offset_for_codepoint(size_t cp_index) const noexcept { return loia::utf8::byte_offset_for_codepoint(view(), cp_index); }

bool String::contains(const Char &ch) const { return index_of(ch) != muse::nidx; }

bool String::contains(const String &str, CaseSensitivity cs) const {
    if (cs == CASE_SENSITIVE) return view().contains(str.view());
    if (str.size() > size()) return false;
    for (size_t i = 0; i <= size() - str.size(); ++i) {
        if (textscan::starts_with_ignore_case(view().substr(i), str.view())) return true;
    }
    return false;
}

int String::count(const Char &ch) const { return count(String(ch)); }

int String::count(const String &str) const {
    int count = 0;
    if (!str.empty()) {
        for (auto pos = view().find(str.view()); pos; pos = view().find(str.view(), *pos + str.size())) ++count;
    }
    return count;
}

size_t String::index_of(const Char &ch, size_t from) const { return index_of(String(ch), from); }

size_t String::index_of(const String &str, size_t from) const { return view().find(str.view(), from).value_or(muse::nidx); }

size_t String::index_of(const char *str, size_t from) const { return view().find(str, from).value_or(muse::nidx); }

size_t String::last_index_of(const Char &ch, size_t from) const { return view().rfind(String(ch).view(), from).value_or(muse::nidx); }

bool String::starts_with(const String &str, CaseSensitivity cs) const {
    return cs == CASE_SENSITIVE ? view().starts_with(str.view()) : textscan::starts_with_ignore_case(view(), str.view());
}

bool String::starts_with(Char ch, CaseSensitivity cs) const { return starts_with(String(ch), cs); }

bool String::ends_with(const String &str, CaseSensitivity cs) const {
    if (cs == CASE_SENSITIVE) return view().ends_with(str.view());
    return size() >= str.size() && textscan::starts_with_ignore_case(view().substr(size() - str.size()), str.view());
}

bool String::ends_with(Char ch, CaseSensitivity cs) const { return ends_with(String(ch), cs); }

StringList String::split(const Char &ch, SplitBehavior behavior) const { return split(String(ch), behavior); }

StringList String::split(const String &str, SplitBehavior behavior) const {
    StringList out;
    size_t start = 0;
    if (!str.empty()) {
        while (const auto pos = view().find(str.view(), start)) {
            if (behavior == KEEP_EMPTY_PARTS || *pos != start) out.emplace_back(view().slice(start, *pos));
            start = *pos + str.size();
        }
    }
    if (behavior == KEEP_EMPTY_PARTS || start != size()) out.emplace_back(view().substr(start));
    return out;
}

String &String::replace(const String &before, const String &after) {
    if (before.empty() || before == after) return *this;
    auto pos = view().find(before.view());
    if (!pos) return *this;

    loia::String out;
    out.reserve(size());
    size_t start = 0;
    do {
        out.append(view().slice(start, *pos));
        out.append(after.view());
        start = *pos + before.size();
        pos = view().find(before.view(), start);
    } while (pos);
    out.append(view().substr(start));
    data_ = loia::move(out);
    return *this;
}

String &String::replace(Char before, Char after) { return replace(String(before), String(after)); }

String &String::insert(size_t position, const String &str) {
    if (position == size()) return append(str.view());
    loia::String out(view().substr(0, position));
    out.append(str.view());
    out.append(view().substr(position));
    data_ = loia::move(out);
    return *this;
}

String &String::remove(const Char &ch) {
    const String needle(ch);
    if (const auto pos = view().find(needle.view())) remove(*pos, needle.size());
    return *this;
}

String &String::remove(size_t position, size_t n) {
    if (position < size()) {
        const size_t length = loia::min(n, size() - position);
        const size_t end = position + length;
        std::memmove(data_.data() + position, data_.data() + end, size() - end);
        data_.resize(size() - length);
    }
    return *this;
}

void String::chop(size_t n) {
    if (n >= size()) {
        n = size();
    }

    remove(size() - n);
}

void String::truncate(size_t position) { data_.resize(position); }

void String::do_args(loia::String &out, loia::Span<const loia::StrView> args) const {
    size_t start = 0;
    for (size_t i = 0; i + 1 < size(); ++i) {
        if (data_[i] != '%' || data_[i + 1] < '1' || data_[i + 1] > '9') continue;
        out.append(view().slice(start, i));
        const size_t index = data_[++i] - '1';
        if (index < args.size()) {
            out.append(args[index]);
        } else {
            // Leave unmatched placeholders numbered for the next arg() call.
            out.push_back('%');
            out.push_back(static_cast<char>('1' + index - args.size()));
        }
        start = i + 1;
    }
    out.append(view().substr(start));
}

String String::arg(const String &val) const {
    String s;
    const loia::Array<loia::StrView, 1> args{val.view()};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2) const {
    String s;
    const loia::Array<loia::StrView, 2> args{val1.view(), val2.view()};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3) const {
    String s;
    const loia::Array<loia::StrView, 3> args{val1.view(), val2.view(), val3.view()};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4) const {
    String s;
    const loia::Array<loia::StrView, 4> args{val1.view(), val2.view(), val3.view(), val4.view()};
    do_args(s.data_, args);
    return s;
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4, const String &val5) const {
    String s;
    const loia::Array<loia::StrView, 5> args{val1.view(), val2.view(), val3.view(), val4.view(), val5.view()};
    do_args(s.data_, args);
    return s;
}

String String::mid(size_t pos, size_t count) const { return pos <= size() ? String(view().substr(pos, count)) : String(); }

String String::left(size_t n) const { return mid(0, n); }

String String::right(size_t n) const { return mid(size() - n); }

String String::trimmed() const {
    auto text = view();
    while (!text.empty()) {
        const auto step = loia::utf8::decode_next(text);
        if (!Char::is_space(step.cp)) break;
        text.remove_prefix(step.len);
    }
    while (!text.empty()) {
        const auto step = loia::utf8::decode_prev(text, text.size());
        if (!Char::is_space(step.cp)) break;
        text.remove_suffix(step.len);
    }
    return String(text);
}

String String::simplified() const { return *this; }

String String::to_xml_escaped(Char ch) { return String(ch).to_xml_escaped(); }

String String::to_xml_escaped(const String &s) {
    String result;
    result.reserve(s.size());
    for (char ch : s.view()) {
        switch (ch) {
            case '<': result.data_ += "&lt;"; break;
            case '>': result.data_ += "&gt;"; break;
            case '&': result.data_ += "&amp;"; break;
            case '"': result.data_ += "&quot;"; break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t' && ch != '\n' && ch != '\r') break;
                result.data_.push_back(ch);
        }
    }
    return result;
}

String String::to_xml_escaped() const { return to_xml_escaped(*this); }

String String::decode_xml_entities(const String &input_src) {
    const auto src = input_src.view();
    auto start = src.find("&#");
    if (!start) {
        return input_src;
    }

    String result;
    result.data_.reserve(src.size());
    size_t copied = 0;
    while (start) {
        size_t end = *start + 2;
        int value = 0;
        bool overflow = false;
        while (end < src.size() && textscan::is_digit(src[end])) {
            const int digit = src[end++] - '0';
            if (!overflow && value <= (0x10FFFF - digit) / 10) {
                value = value * 10 + digit;
            } else {
                overflow = true;
            }
        }
        if (!overflow && (value < 0xD800 || value > 0xDFFF) && end > *start + 2 && end < src.size() && src[end] == ';') {
            result.data_.append(src.substr(copied, *start - copied));
            loia::utf8::append(result.data_, static_cast<char32_t>(value));
            copied = ++end;
        }
        start = src.find("&#", end);
    }
    result.data_.append(src.substr(copied));
    return result;
}

String String::to_lower() const {
    String s = *this;
    for (char &c : s.data_) c = AsciiChar::to_lower(c);
    return s;
}

String String::to_upper() const {
    String s = *this;
    for (char &c : s.data_) c = AsciiChar::to_upper(c);
    return s;
}

int String::to_int(bool *ok, int base) const { return to_int_helper(std::string_view(data(), size()), ok, base); }

unsigned int String::to_u_int(bool *ok, int base) const { return to_uint_helper(std::string_view(data(), size()), ok, base); }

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

double String::to_double(bool *ok) const { return to_double_helper(std::string_view(data(), size()), ok); }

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

char AsciiChar::to_lower(char ch) noexcept { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch; }

char AsciiChar::to_upper(char ch) noexcept { return ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - ('a' - 'A')) : ch; }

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
