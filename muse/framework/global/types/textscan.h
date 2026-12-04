// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>

#include <loia/limits.h>
#include <loia/utf8.h>

namespace muse::textscan {

constexpr bool is_digit(char32_t c) noexcept { return c >= U'0' && c <= U'9'; }

constexpr bool is_upper(char32_t c) noexcept { return c >= U'A' && c <= U'Z'; }

constexpr bool is_lower(char32_t c) noexcept { return c >= U'a' && c <= U'z'; }

constexpr bool is_space(char32_t c) noexcept { return c == U' ' || (c >= U'\t' && c <= U'\r'); }

constexpr bool is_musicxml_space(char32_t c) noexcept { return is_space(c) || c == U'\u00A0' || c == U'\u3000'; }

constexpr bool is_line_break(char32_t c) noexcept { return c == U'\n' || c == U'\r' || c == U'\u2028' || c == U'\u2029'; }

constexpr bool is_word(char32_t c) noexcept { return is_digit(c) || is_upper(c) || is_lower(c) || c == U'_'; }

constexpr char ascii_lower(char c) noexcept { return is_upper(c) ? static_cast<char>(c + ('a' - 'A')) : c; }

constexpr char ascii_upper(char c) noexcept { return is_lower(c) ? static_cast<char>(c - ('a' - 'A')) : c; }

constexpr size_t consume_musicxml_space(loia::StrView text) noexcept {
    const auto step = loia::utf8::decode_next(text);
    return is_musicxml_space(step.cp) ? step.len : 0;
}

constexpr size_t find_line_break(loia::StrView text) noexcept {
    for (const auto step : loia::utf8::codepoints(text)) {
        if (is_line_break(step.cp)) return step.pos;
    }
    return loia::max_value<size_t>();
}

constexpr bool starts_with_ignore_case(loia::StrView text, loia::StrView prefix) noexcept {
    if (text.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (ascii_lower(text[i]) != ascii_lower(prefix[i])) {
            return false;
        }
    }
    return true;
}

constexpr loia::StrView trim_ascii_start(loia::StrView text) noexcept {
    while (!text.empty() && is_space(text.front())) {
        text.remove_prefix(1);
    }
    return text;
}

constexpr size_t digit_count(loia::StrView text) noexcept {
    size_t i = 0;
    while (i < text.size() && is_digit(text[i])) {
        ++i;
    }
    return i;
}

} // namespace muse::textscan
