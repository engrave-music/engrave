// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <string_view>

namespace muse::textscan {

constexpr bool is_digit(char32_t c) noexcept { return c >= U'0' && c <= U'9'; }

constexpr bool is_upper(char32_t c) noexcept { return c >= U'A' && c <= U'Z'; }

constexpr bool is_lower(char32_t c) noexcept { return c >= U'a' && c <= U'z'; }

constexpr bool is_space(char32_t c) noexcept { return c == U' ' || (c >= U'\t' && c <= U'\r'); }

constexpr bool is_musicxml_space(char32_t c) noexcept { return is_space(c) || c == U'\u00A0'; }

constexpr bool is_line_break(char32_t c) noexcept { return c == U'\n' || c == U'\r' || c == U'\u2028' || c == U'\u2029'; }

constexpr bool is_word(char32_t c) noexcept { return is_digit(c) || is_upper(c) || is_lower(c) || c == U'_'; }

constexpr char16_t ascii_lower(char16_t c) noexcept { return is_upper(c) ? static_cast<char16_t>(c + (u'a' - u'A')) : c; }

constexpr size_t consume_musicxml_space(std::u16string_view text) noexcept {
    return !text.empty() && is_musicxml_space(text.front()) ? 1 : 0;
}

constexpr size_t find_line_break(std::u16string_view text) noexcept {
    for (size_t i = 0; i < text.size(); ++i) {
        if (is_line_break(text[i])) {
            return i;
        }
    }
    return std::u16string_view::npos;
}

constexpr bool starts_with_ignore_case(std::u16string_view text, std::u16string_view prefix) {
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

constexpr std::u16string_view trim_ascii_start(std::u16string_view text) {
    while (!text.empty() && is_space(text.front())) {
        text.remove_prefix(1);
    }
    return text;
}

constexpr size_t digit_count(std::u16string_view text) {
    size_t i = 0;
    while (i < text.size() && is_digit(text[i])) {
        ++i;
    }
    return i;
}

} // namespace muse::textscan
