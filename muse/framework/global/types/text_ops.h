// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/charconv.h>
#include <loia/limits.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utf8.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace muse::text_ops {

inline constexpr loia::usize npos = loia::max_value<loia::usize>();

enum SpecialChar : char32_t {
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
    LAST_VALID_CODE_POINT = 0x10ffff,
};

enum class XmlEncoding {
    UNKNOWN,
    UTF_8,
    UTF_16LE,
    UTF_16BE,
};

namespace detail {

[[nodiscard]] constexpr bool is_hex_digit(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Encodes a single Unicode scalar into a stack-allocated UTF-8 byte sequence,
// mirroring loia::utf8::append by substituting U+FFFD for surrogates and out-of-range values.
struct Utf8CharBuf {
    char data[4]{};
    loia::usize len = 0;

    constexpr explicit Utf8CharBuf(char32_t cp) noexcept {
        if (cp <= 0x7F) {
            data[0] = static_cast<char>(cp);
            len = 1;
        } else if (cp <= 0x7FF) {
            data[0] = static_cast<char>(0xC0 | (cp >> 6));
            data[1] = static_cast<char>(0x80 | (cp & 0x3F));
            len = 2;
        } else if (cp <= 0xFFFF && (cp < 0xD800 || cp > 0xDFFF)) {
            data[0] = static_cast<char>(0xE0 | (cp >> 12));
            data[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            data[2] = static_cast<char>(0x80 | (cp & 0x3F));
            len = 3;
        } else if (cp > 0xFFFF && cp <= 0x10FFFF) {
            data[0] = static_cast<char>(0xF0 | (cp >> 18));
            data[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            data[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            data[3] = static_cast<char>(0x80 | (cp & 0x3F));
            len = 4;
        } else {
            data[0] = static_cast<char>(0xEF);
            data[1] = static_cast<char>(0xBF);
            data[2] = static_cast<char>(0xBD);
            len = 3;
        }
    }

    [[nodiscard]] constexpr loia::StrView view() const noexcept { return loia::StrView(data, len); }
};

} // namespace detail

// --- Scalar character classification, case folding & UTF-16 surrogates ---

[[nodiscard]] constexpr bool is_ascii(char32_t c) noexcept { return c <= 0x7f; }

[[nodiscard]] constexpr char to_ascii_char(char32_t c, bool *ok = nullptr) noexcept {
    if (is_ascii(c)) {
        if (ok) {
            *ok = true;
        }
        return static_cast<char>(c);
    }
    if (ok) {
        *ok = false;
    }
    return '?';
}

[[nodiscard]] constexpr bool is_ascii_space(char32_t c) noexcept { return c == U' ' || (c >= U'\t' && c <= U'\r'); }

[[nodiscard]] constexpr bool is_ascii_upper(char32_t c) noexcept { return c >= U'A' && c <= U'Z'; }

[[nodiscard]] constexpr bool is_ascii_lower(char32_t c) noexcept { return c >= U'a' && c <= U'z'; }

[[nodiscard]] constexpr char ascii_lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }

[[nodiscard]] constexpr char ascii_upper(char c) noexcept { return c >= 'a' && c <= 'z' ? static_cast<char>(c - ('a' - 'A')) : c; }

// Matches Char::is_space / QChar::isSpace() without narrowing non-ASCII scalars onto ASCII.
[[nodiscard]] constexpr bool is_unicode_space(char32_t c) noexcept {
    if (c <= 0x7F) {
        return is_ascii_space(c);
    }
    static constexpr loia::Array<char32_t, 19> kNonAsciiSpaces{
        U'\u0085', U'\u00A0', U'\u1680', U'\u2000', U'\u2001', U'\u2002', U'\u2003', U'\u2004', U'\u2005', U'\u2006',
        U'\u2007', U'\u2008', U'\u2009', U'\u200A', U'\u2028', U'\u2029', U'\u202F', U'\u205F', U'\u3000',
    };
    const auto *it = loia::lower_bound(kNonAsciiSpaces.begin(), kNonAsciiSpaces.end(), c);
    return it != kNonAsciiSpaces.end() && *it == c;
}

[[nodiscard]] constexpr bool is_unicode_letter(char32_t c) noexcept { return is_ascii_upper(c) || is_ascii_lower(c); }

[[nodiscard]] constexpr bool is_unicode_digit(char32_t c) noexcept { return c >= U'0' && c <= U'9'; }

[[nodiscard]] constexpr int digit_value(char32_t c) noexcept { return is_unicode_digit(c) ? static_cast<int>(c - U'0') : -1; }

[[nodiscard]] constexpr bool is_unicode_punct(char32_t c) noexcept {
    return (c >= 0x21 && c <= 0x2F) || (c >= 0x3A && c <= 0x40) || (c >= 0x5B && c <= 0x60) || (c >= 0x7B && c <= 0x7E);
}

[[nodiscard]] constexpr char32_t to_lower_char(char32_t c) noexcept { return is_ascii_upper(c) ? c + (U'a' - U'A') : c; }

[[nodiscard]] constexpr char32_t to_upper_char(char32_t c) noexcept { return is_ascii_lower(c) ? c - (U'a' - U'A') : c; }

// Matches legacy Char::is_lower / Char::is_upper: true whenever case folding leaves the scalar unchanged.
[[nodiscard]] constexpr bool is_lower_char(char32_t c) noexcept { return to_lower_char(c) == c; }

[[nodiscard]] constexpr bool is_upper_char(char32_t c) noexcept { return to_upper_char(c) == c; }

[[nodiscard]] constexpr bool is_musicxml_space(char32_t c) noexcept { return is_ascii_space(c) || c == U'\u00A0' || c == U'\u3000'; }

[[nodiscard]] constexpr bool is_line_break(char32_t c) noexcept { return c == U'\n' || c == U'\r' || c == U'\u2028' || c == U'\u2029'; }

[[nodiscard]] constexpr bool is_word_char(char32_t c) noexcept {
    return is_unicode_digit(c) || is_ascii_upper(c) || is_ascii_lower(c) || c == U'_';
}

[[nodiscard]] constexpr bool is_high_surrogate(char32_t ucs4) noexcept { return (ucs4 & 0xfffffc00) == 0xd800; }

[[nodiscard]] constexpr bool is_low_surrogate(char32_t ucs4) noexcept { return (ucs4 & 0xfffffc00) == 0xdc00; }

[[nodiscard]] constexpr bool is_surrogate(char32_t ucs4) noexcept { return ucs4 - 0xd800u < 2048u; }

[[nodiscard]] constexpr char32_t surrogate_to_ucs4(char16_t high, char16_t low) noexcept {
    return (static_cast<char32_t>(high) << 10) + low - 0x35fdc00;
}

[[nodiscard]] constexpr char16_t high_surrogate(char32_t ucs4) noexcept { return static_cast<char16_t>((ucs4 >> 10) + 0xd7c0); }

[[nodiscard]] constexpr char16_t low_surrogate(char32_t ucs4) noexcept { return static_cast<char16_t>(ucs4 % 0x400 + 0xdc00); }

[[nodiscard]] constexpr bool requires_surrogates(char32_t ucs4) noexcept { return ucs4 >= 0x10000; }

// --- UTF-8 / UTF-16 / UCS-4 codecs ---

[[nodiscard]] XmlEncoding xml_encoding(loia::StrView data) noexcept;

[[nodiscard]] inline XmlEncoding xml_encoding(loia::Span<const loia::u8> data) noexcept {
    return xml_encoding(loia::StrView(reinterpret_cast<const char *>(data.data()), data.size()));
}

[[nodiscard]] loia::String utf16le_to_utf8(loia::StrView data) noexcept;
[[nodiscard]] loia::String utf16be_to_utf8(loia::StrView data) noexcept;

[[nodiscard]] inline bool is_valid_utf8(loia::StrView src) noexcept { return loia::utf8::is_valid(src); }

[[nodiscard]] loia::String from_utf8(const char *str) noexcept;
[[nodiscard]] loia::String from_utf8(loia::StrView str) noexcept;

[[nodiscard]] inline loia::String from_utf8(loia::Span<const loia::u8> data) noexcept {
    return from_utf8(loia::StrView(reinterpret_cast<const char *>(data.data()), data.size()));
}

[[nodiscard]] loia::String from_ascii(const char *str, loia::usize size = npos) noexcept;
[[nodiscard]] loia::String from_ascii(loia::StrView str) noexcept;

[[nodiscard]] loia::String from_ucs4(char32_t ch) noexcept;
[[nodiscard]] loia::String from_ucs4(const char32_t *str, loia::usize size = npos) noexcept;

[[nodiscard]] loia::Vec<loia::u8> to_utf8_bytes(loia::StrView str) noexcept;
[[nodiscard]] loia::Vec<loia::u8> to_ascii_bytes(loia::StrView str, bool *ok = nullptr) noexcept;
[[nodiscard]] loia::Vec<char16_t> to_u16_vec(loia::StrView str) noexcept;
[[nodiscard]] loia::Vec<char32_t> to_u32_vec(loia::StrView str) noexcept;

// --- Codepoint navigation & scanning ---

[[nodiscard]] constexpr loia::utf8::Codepoint decode_at(loia::StrView text, loia::usize offset) noexcept {
    const auto step = loia::utf8::decode_next(text, offset);
    loia::utf8::Codepoint out{};
    out.cp = step.cp;
    out.pos = offset;
    out.len = step.len;
    return out;
}

[[nodiscard]] constexpr loia::utf8::Codepoint decode_before(loia::StrView text, loia::usize end_offset) noexcept {
    const auto step = loia::utf8::decode_prev(text, end_offset);
    loia::utf8::Codepoint out{};
    out.cp = step.cp;
    out.pos = loia::min(end_offset, text.size()) - step.len;
    out.len = step.len;
    return out;
}

[[nodiscard]] constexpr char32_t first_codepoint(loia::StrView text) noexcept { return loia::utf8::decode_next(text).cp; }

[[nodiscard]] constexpr loia::usize codepoint_count(loia::StrView text) noexcept { return loia::utf8::codepoint_count(text); }

[[nodiscard]] constexpr loia::usize codepoint_count(loia::StrView text, loia::usize offset, loia::usize len) noexcept {
    return offset < text.size() ? loia::utf8::codepoint_count(text.substr(offset, len)) : 0;
}

[[nodiscard]] constexpr loia::usize offset_for_codepoint(loia::StrView text, loia::usize cp_index) noexcept {
    return loia::utf8::byte_offset_for_codepoint(text, cp_index);
}

[[nodiscard]] constexpr loia::usize consume_musicxml_space(loia::StrView text) noexcept {
    const auto step = loia::utf8::decode_next(text);
    return is_musicxml_space(step.cp) ? step.len : 0;
}

[[nodiscard]] constexpr loia::usize find_line_break(loia::StrView text) noexcept {
    for (const auto step : loia::utf8::codepoints(text)) {
        if (is_line_break(step.cp)) {
            return step.pos;
        }
    }
    return npos;
}

[[nodiscard]] constexpr loia::StrView trim_ascii_start(loia::StrView text) noexcept {
    while (!text.empty() && is_ascii_space(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
    }
    return text;
}

[[nodiscard]] constexpr loia::usize digit_count(loia::StrView text) noexcept {
    loia::usize i = 0;
    while (i < text.size() && is_unicode_digit(static_cast<unsigned char>(text[i]))) {
        ++i;
    }
    return i;
}

// --- Case folding, comparison & trimming ---

[[nodiscard]] inline loia::String to_lower_ascii(loia::StrView text) noexcept {
    loia::String out(text);
    for (char &c : out) {
        c = ascii_lower(c);
    }
    return out;
}

[[nodiscard]] inline loia::String to_upper_ascii(loia::StrView text) noexcept {
    loia::String out(text);
    for (char &c : out) {
        c = ascii_upper(c);
    }
    return out;
}

[[nodiscard]] inline loia::String to_lower(loia::StrView text) noexcept { return to_lower_ascii(text); }

[[nodiscard]] inline loia::String to_upper(loia::StrView text) noexcept { return to_upper_ascii(text); }

[[nodiscard]] constexpr bool starts_with_ignore_case(loia::StrView text, loia::StrView prefix) noexcept {
    if (text.size() < prefix.size()) {
        return false;
    }
    for (loia::usize i = 0; i < prefix.size(); ++i) {
        if (ascii_lower(text[i]) != ascii_lower(prefix[i])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] constexpr bool equals_ignore_case(loia::StrView a, loia::StrView b) noexcept {
    return a.size() == b.size() && starts_with_ignore_case(a, b);
}

[[nodiscard]] constexpr bool ends_with_ignore_case(loia::StrView text, loia::StrView suffix) noexcept {
    return text.size() >= suffix.size() && starts_with_ignore_case(text.substr(text.size() - suffix.size()), suffix);
}

[[nodiscard]] constexpr bool contains_ignore_case(loia::StrView text, loia::StrView needle) noexcept {
    if (needle.size() > text.size()) {
        return false;
    }
    for (loia::usize i = 0; i <= text.size() - needle.size(); ++i) {
        if (starts_with_ignore_case(text.substr(i), needle)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] constexpr loia::StrView trim_ascii(loia::StrView text) noexcept { return text.trim(); }

[[nodiscard]] inline loia::StrView trim_unicode(loia::StrView text) noexcept {
    while (!text.empty()) {
        const auto step = loia::utf8::decode_next(text);
        if (!is_unicode_space(step.cp)) {
            break;
        }
        text.remove_prefix(step.len);
    }
    while (!text.empty()) {
        const auto step = loia::utf8::decode_prev(text, text.size());
        if (!is_unicode_space(step.cp)) {
            break;
        }
        text.remove_suffix(step.len);
    }
    return text;
}

// --- Slicing, searching, counting, splitting & joining ---

[[nodiscard]] constexpr loia::StrView mid(loia::StrView text, loia::usize pos, loia::usize count = npos) noexcept {
    return pos <= text.size() ? text.substr(pos, count) : loia::StrView{};
}

[[nodiscard]] constexpr loia::StrView left(loia::StrView text, loia::usize n) noexcept { return mid(text, 0, n); }

[[nodiscard]] constexpr loia::StrView right(loia::StrView text, loia::usize n) noexcept {
    return n >= text.size() ? text : text.substr(text.size() - n);
}

[[nodiscard]] constexpr loia::Optional<loia::usize> find_char(loia::StrView text, char32_t ch, loia::usize from = 0) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return text.find(needle.view(), from);
}

[[nodiscard]] constexpr loia::Optional<loia::usize> rfind_char(loia::StrView text, char32_t ch, loia::usize from = npos) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return text.rfind(needle.view(), from);
}

[[nodiscard]] constexpr bool contains_char(loia::StrView text, char32_t ch) noexcept { return find_char(text, ch).has_value(); }

[[nodiscard]] constexpr int count(loia::StrView text, loia::StrView needle) noexcept {
    int n = 0;
    if (!needle.empty()) {
        for (auto pos = text.find(needle); pos; pos = text.find(needle, *pos + needle.size())) {
            ++n;
        }
    }
    return n;
}

[[nodiscard]] constexpr int count(loia::StrView text, char32_t ch) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return count(text, needle.view());
}

[[nodiscard]] constexpr bool starts_with_char(loia::StrView text, char32_t ch, bool ignore_case = false) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return ignore_case ? starts_with_ignore_case(text, needle.view()) : text.starts_with(needle.view());
}

[[nodiscard]] constexpr bool ends_with_char(loia::StrView text, char32_t ch, bool ignore_case = false) noexcept {
    const detail::Utf8CharBuf needle(ch);
    return ignore_case ? ends_with_ignore_case(text, needle.view()) : text.ends_with(needle.view());
}

[[nodiscard]] inline loia::Vec<loia::StrView> split(loia::StrView text, char delim, bool skip_empty = false) noexcept {
    loia::Vec<loia::StrView> out;
    loia::usize start = 0;
    while (const auto pos = text.find(delim, start)) {
        if (!skip_empty || *pos != start) {
            out.push_back(text.slice(start, *pos));
        }
        start = *pos + 1;
    }
    if (!skip_empty || start != text.size()) {
        out.push_back(text.substr(start));
    }
    return out;
}

[[nodiscard]] inline loia::Vec<loia::StrView> split(loia::StrView text, loia::StrView delim, bool skip_empty = false) noexcept {
    loia::Vec<loia::StrView> out;
    loia::usize start = 0;
    if (!delim.empty()) {
        while (const auto pos = text.find(delim, start)) {
            if (!skip_empty || *pos != start) {
                out.push_back(text.slice(start, *pos));
            }
            start = *pos + delim.size();
        }
    }
    if (!skip_empty || start != text.size()) {
        out.push_back(text.substr(start));
    }
    return out;
}

[[nodiscard]] inline loia::Vec<loia::StrView> split(loia::StrView text, char32_t delim, bool skip_empty = false) noexcept {
    const detail::Utf8CharBuf needle(delim);
    return split(text, needle.view(), skip_empty);
}

[[nodiscard]] inline loia::Vec<loia::String> split_strings(loia::StrView text, loia::StrView delim, bool skip_empty = false) noexcept {
    const auto parts = split(text, delim, skip_empty);
    loia::Vec<loia::String> out;
    out.reserve(parts.size());
    for (const loia::StrView part : parts) {
        out.emplace_back(part);
    }
    return out;
}

[[nodiscard]] inline loia::Vec<loia::String> split_strings(loia::StrView text, char delim, bool skip_empty = false) noexcept {
    return split_strings(text, loia::StrView(&delim, 1), skip_empty);
}

[[nodiscard]] inline loia::Vec<loia::String> split_strings(loia::StrView text, char32_t delim, bool skip_empty = false) noexcept {
    const detail::Utf8CharBuf needle(delim);
    return split_strings(text, needle.view(), skip_empty);
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::StrView> parts, loia::StrView sep) noexcept {
    if (parts.empty()) {
        return {};
    }
    loia::usize total = sep.size() * (parts.size() - 1);
    for (const loia::StrView part : parts) {
        total += part.size();
    }
    loia::String out = loia::String::with_capacity(total);
    for (loia::usize i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out.append(sep);
        }
        out.append(parts[i]);
    }
    return out;
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::StrView> parts, char sep) noexcept {
    return join(parts, loia::StrView(&sep, 1));
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::StrView> parts, char32_t sep) noexcept {
    const detail::Utf8CharBuf buf(sep);
    return join(parts, buf.view());
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::String> parts, loia::StrView sep) noexcept {
    if (parts.empty()) {
        return {};
    }
    loia::usize total = sep.size() * (parts.size() - 1);
    for (const loia::String &part : parts) {
        total += part.size();
    }
    loia::String out = loia::String::with_capacity(total);
    for (loia::usize i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out.append(sep);
        }
        out.append(parts[i].view());
    }
    return out;
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::String> parts, char sep) noexcept {
    return join(parts, loia::StrView(&sep, 1));
}

[[nodiscard]] inline loia::String join(loia::Span<const loia::String> parts, char32_t sep) noexcept {
    const detail::Utf8CharBuf buf(sep);
    return join(parts, buf.view());
}

// --- Value & in-place mutations ---

[[nodiscard]] inline loia::String replace_all(loia::StrView text, loia::StrView from, loia::StrView to) noexcept {
    if (from.empty() || from == to) {
        return loia::String(text);
    }
    auto pos = text.find(from);
    if (!pos) {
        return loia::String(text);
    }
    loia::String out = loia::String::with_capacity(text.size());
    loia::usize start = 0;
    do {
        out.append(text.slice(start, *pos));
        out.append(to);
        start = *pos + from.size();
        pos = text.find(from, start);
    } while (pos);
    out.append(text.substr(start));
    return out;
}

loia::String &replace_in_place(loia::String &s, loia::StrView before, loia::StrView after) noexcept;

inline loia::String &replace_char(loia::String &s, char32_t before, char32_t after) noexcept {
    const detail::Utf8CharBuf b(before);
    const detail::Utf8CharBuf a(after);
    return replace_in_place(s, b.view(), a.view());
}

inline loia::String &remove_all(loia::String &s, loia::StrView needle) noexcept { return replace_in_place(s, needle, loia::StrView{}); }

loia::String &remove_range(loia::String &s, loia::usize position, loia::usize n = npos) noexcept;

// Removes only the first occurrence of ch, matching legacy muse::String::remove(Char).
inline loia::String &remove_first_char(loia::String &s, char32_t ch) noexcept {
    const detail::Utf8CharBuf needle(ch);
    if (const auto pos = s.view().find(needle.view())) {
        remove_range(s, *pos, needle.len);
    }
    return s;
}

loia::String &insert_at(loia::String &s, loia::usize position, loia::StrView str) noexcept;
loia::String &prepend(loia::String &s, loia::StrView prefix) noexcept;

inline loia::String &prepend_char(loia::String &s, char32_t ch) noexcept {
    const detail::Utf8CharBuf buf(ch);
    return prepend(s, buf.view());
}

inline loia::String &append_char(loia::String &s, char32_t ch) noexcept {
    loia::utf8::append(s, ch);
    return s;
}

inline void chop(loia::String &s, loia::usize n) noexcept {
    if (n >= s.size()) {
        s.clear();
    } else {
        s.resize(s.size() - n);
    }
}

inline void truncate(loia::String &s, loia::usize position) noexcept {
    if (position < s.size()) {
        s.resize(position);
    }
}

// --- Parsing & formatting ---

template <loia::CharconvInt T = int>
[[nodiscard]] inline loia::Optional<loia::remove_cv_t<T>> parse_int(loia::StrView text, int base = 10) noexcept {
    using U = loia::remove_cv_t<T>;
    loia::StrView sv = trim_ascii(text);
    if (sv.empty()) {
        return loia::nullopt;
    }

    bool negative = false;
    if (sv.front() == '-') {
        negative = true;
        sv.remove_prefix(1);
    } else if (sv.front() == '+') {
        sv.remove_prefix(1);
    }

    if (base == 0) {
        if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') && detail::is_hex_digit(sv[2])) {
            base = 16;
            sv.remove_prefix(2);
        } else if (!sv.empty() && sv[0] == '0') {
            base = 8;
        } else {
            base = 10;
        }
    } else if (base == 16) {
        if (sv.size() >= 3 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X') && detail::is_hex_digit(sv[2])) {
            sv.remove_prefix(2);
        }
    }

    if (sv.empty() || base < 2 || base > 36) {
        return loia::nullopt;
    }

    const auto parsed = loia::from_chars<loia::u64>(sv, base);
    if (!parsed) {
        return loia::nullopt;
    }
    const loia::u64 mag = *parsed;

    if constexpr (loia::is_signed_v<U>) {
        constexpr loia::u64 max_pos = static_cast<loia::u64>(loia::max_value<U>());
        constexpr loia::u64 max_neg = max_pos + 1ULL;
        if (mag > (negative ? max_neg : max_pos)) {
            return loia::nullopt;
        }
        if (negative) {
            if (mag == max_neg) {
                return loia::min_value<U>();
            }
            return static_cast<U>(-static_cast<loia::i64>(mag));
        }
        return static_cast<U>(mag);
    } else {
        if (negative) {
            return loia::nullopt;
        }
        constexpr loia::u64 max_val = static_cast<loia::u64>(loia::max_value<U>());
        if (mag > max_val) {
            return loia::nullopt;
        }
        return static_cast<U>(mag);
    }
}

[[nodiscard]] inline loia::Optional<double> parse_double(loia::StrView text) noexcept {
    loia::StrView sv = trim_ascii(text);
    if (sv.empty()) {
        return loia::nullopt;
    }
    if (sv.front() == '+') {
        sv.remove_prefix(1);
        if (sv.empty() || sv.front() == '+' || sv.front() == '-') {
            return loia::nullopt;
        }
    }
    const auto parsed = loia::from_chars<double>(sv);
    if (!parsed) {
        return loia::nullopt;
    }
    return *parsed;
}

[[nodiscard]] int to_int(loia::StrView sv, bool *ok = nullptr, int base = 10) noexcept;
[[nodiscard]] unsigned int to_u_int(loia::StrView sv, bool *ok = nullptr, int base = 10) noexcept;
[[nodiscard]] double to_double(loia::StrView sv, bool *ok = nullptr) noexcept;

[[nodiscard]] inline float to_float(loia::StrView sv, bool *ok = nullptr) noexcept { return static_cast<float>(to_double(sv, ok)); }

[[nodiscard]] loia::String number(int n, int base = 10) noexcept;
[[nodiscard]] loia::String number(loia::i64 n) noexcept;
[[nodiscard]] loia::String number(loia::usize n) noexcept;
[[nodiscard]] loia::String number(double n, int prec = 6) noexcept;

[[nodiscard]] loia::String do_args(loia::StrView fmt, loia::Span<const loia::StrView> args) noexcept;

namespace detail {

struct ArgValue {
    loia::String owned;
    loia::StrView borrowed;
    bool is_owned = false;

    explicit ArgValue(loia::StrView v) noexcept : borrowed(v) {}

    explicit ArgValue(const char *s) noexcept : borrowed(s ? loia::StrView(s) : loia::StrView{}) {}

    explicit ArgValue(loia::String s) noexcept : owned(loia::move(s)), is_owned(true) {}

    [[nodiscard]] loia::StrView view() const noexcept { return is_owned ? owned.view() : borrowed; }
};

template <class T>
[[nodiscard]] inline ArgValue to_arg_value(const T &v) noexcept {
    using U = loia::remove_cvref_t<T>;
    if constexpr (loia::SameAs<U, const char *> || loia::SameAs<U, char *>) {
        return ArgValue(static_cast<const char *>(v));
    } else if constexpr (loia::ConvertibleTo<const T &, loia::StrView>) {
        return ArgValue(loia::StrView(v));
    } else if constexpr (loia::SameAs<U, double> || loia::SameAs<U, float>) {
        return ArgValue(number(static_cast<double>(v)));
    } else if constexpr (loia::is_integral_v<U>) {
        if constexpr (loia::SameAs<U, bool> || (loia::is_signed_v<U> && sizeof(U) <= sizeof(int))) {
            return ArgValue(number(static_cast<int>(v)));
        } else if constexpr (loia::is_signed_v<U>) {
            return ArgValue(number(static_cast<loia::i64>(v)));
        } else {
            return ArgValue(number(static_cast<loia::usize>(v)));
        }
    } else {
        static_assert(loia::SameAs<U, void>, "Unsupported argument type for muse::text_ops::arg");
    }
}

} // namespace detail

template <class... Args>
    requires(sizeof...(Args) >= 1)
[[nodiscard]] inline loia::String arg(loia::StrView fmt, const Args &...args) noexcept {
    const loia::Array<detail::ArgValue, sizeof...(Args)> values{detail::to_arg_value(args)...};
    loia::Array<loia::StrView, sizeof...(Args)> views{};
    for (loia::usize i = 0; i < sizeof...(Args); ++i) {
        views[i] = values[i].view();
    }
    return do_args(fmt, views);
}

// --- XML escaping & entity decoding ---

// Escapes XML special characters and strips XML 1.0 illegal control bytes (< 0x20 except \t, \n, \r).
[[nodiscard]] inline loia::String xml_escape(loia::StrView text) noexcept {
    loia::String out = loia::String::with_capacity(text.size());
    for (char ch : text) {
        switch (ch) {
            case '<': out.append("&lt;"); break;
            case '>': out.append("&gt;"); break;
            case '&': out.append("&amp;"); break;
            case '"': out.append("&quot;"); break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t' && ch != '\n' && ch != '\r') {
                    break;
                }
                out.push_back(ch);
        }
    }
    return out;
}

[[nodiscard]] inline loia::String xml_escape(char32_t ch) noexcept {
    const detail::Utf8CharBuf buf(ch);
    return xml_escape(buf.view());
}

[[nodiscard]] loia::String decode_xml_entities(loia::StrView src) noexcept;

} // namespace muse::text_ops
