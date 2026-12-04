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
#include <loia/vec.h>

#include "textscan.h"

namespace muse::text_ops {

namespace detail {

[[nodiscard]] constexpr bool is_hex_digit(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

} // namespace detail

// Matches Char::is_space / QChar::isSpace() without narrowing non-ASCII scalars onto ASCII.
[[nodiscard]] constexpr bool is_unicode_space(char32_t c) noexcept {
    if (c <= 0x7F) {
        return textscan::is_space(c);
    }
    static constexpr loia::Array<char32_t, 19> kNonAsciiSpaces{
        U'\u0085', U'\u00A0', U'\u1680', U'\u2000', U'\u2001', U'\u2002', U'\u2003', U'\u2004', U'\u2005', U'\u2006',
        U'\u2007', U'\u2008', U'\u2009', U'\u200A', U'\u2028', U'\u2029', U'\u202F', U'\u205F', U'\u3000',
    };
    const auto *it = loia::lower_bound(kNonAsciiSpaces.begin(), kNonAsciiSpaces.end(), c);
    return it != kNonAsciiSpaces.end() && *it == c;
}

[[nodiscard]] inline loia::String to_lower_ascii(loia::StrView text) noexcept {
    loia::String out(text);
    for (char &c : out) {
        c = textscan::ascii_lower(c);
    }
    return out;
}

[[nodiscard]] inline loia::String to_upper_ascii(loia::StrView text) noexcept {
    loia::String out(text);
    for (char &c : out) {
        c = textscan::ascii_upper(c);
    }
    return out;
}

[[nodiscard]] constexpr bool equals_ignore_case(loia::StrView a, loia::StrView b) noexcept {
    return a.size() == b.size() && textscan::starts_with_ignore_case(a, b);
}

[[nodiscard]] constexpr bool starts_with_ignore_case(loia::StrView text, loia::StrView prefix) noexcept {
    return textscan::starts_with_ignore_case(text, prefix);
}

[[nodiscard]] constexpr bool ends_with_ignore_case(loia::StrView text, loia::StrView suffix) noexcept {
    return text.size() >= suffix.size() && textscan::starts_with_ignore_case(text.substr(text.size() - suffix.size()), suffix);
}

[[nodiscard]] constexpr bool contains_ignore_case(loia::StrView text, loia::StrView needle) noexcept {
    if (needle.size() > text.size()) {
        return false;
    }
    for (loia::usize i = 0; i <= text.size() - needle.size(); ++i) {
        if (textscan::starts_with_ignore_case(text.substr(i), needle)) {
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

} // namespace muse::text_ops
