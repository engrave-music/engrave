// SPDX-License-Identifier: GPL-3.0-only
#include "text_ops.h"

#include <charconv>
#include <cstring>

#include <loia/fmt.h>
#include <loia/utility.h>

#include "log.h"

namespace muse::text_ops {

namespace {

constexpr unsigned char kUtf8Bom[] = {0xEF, 0xBB, 0xBF};
constexpr unsigned char kUtf16LeBom[] = {0xFF, 0xFE};
constexpr unsigned char kUtf16BeBom[] = {0xFE, 0xFF};

loia::String utf16_to_utf8(loia::StrView bytes, bool little_endian) noexcept {
    const auto unit = [&](loia::usize pos) noexcept -> char16_t {
        const auto a = static_cast<unsigned char>(bytes[pos]);
        const auto b = static_cast<unsigned char>(bytes[pos + 1]);
        return static_cast<char16_t>(little_endian ? a | (b << 8) : (a << 8) | b);
    };
    loia::String out;
    out.reserve(bytes.size());
    loia::usize pos = bytes.size() >= 2 && unit(0) == SpecialChar::BYTE_ORDER_MARK ? 2 : 0;
    while (bytes.size() - pos >= 2) {
        const char16_t first = unit(pos);
        pos += 2;
        if (is_high_surrogate(first) && bytes.size() - pos >= 2 && is_low_surrogate(unit(pos))) {
            loia::utf8::append(out, surrogate_to_ucs4(first, unit(pos)));
            pos += 2;
        } else {
            // loia::utf8::append replaces an isolated surrogate with U+FFFD.
            loia::utf8::append(out, first);
        }
    }
    if (pos < bytes.size()) {
        loia::utf8::append(out, SpecialChar::REPLACEMENT_CHARACTER);
    }
    return out;
}

bool parse_int_magnitude(loia::StrView sv, int base, bool &negative, unsigned long long &mag) noexcept {
    if (!sv.data()) {
        return false;
    }
    while (!sv.empty() && is_ascii_space(static_cast<unsigned char>(sv.front()))) {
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
        return false;
    }

    const auto parsed = loia::from_chars<unsigned long long>(sv, base);
    if (!parsed) {
        return false;
    }
    mag = *parsed;
    return true;
}

} // namespace

XmlEncoding xml_encoding(loia::StrView data) noexcept {
    if (data.size() < 3) {
        return XmlEncoding::UNKNOWN;
    }

    if (std::memcmp(data.data(), kUtf8Bom, 3) == 0) {
        return XmlEncoding::UTF_8;
    }
    if (std::memcmp(data.data(), kUtf16LeBom, 2) == 0) {
        return XmlEncoding::UTF_16LE;
    }
    if (std::memcmp(data.data(), kUtf16BeBom, 2) == 0) {
        return XmlEncoding::UTF_16BE;
    }

    // XML documents begin with ASCII '<' or ASCII whitespace; a zero byte in the first two bytes distinguishes UTF-16LE/BE.
    const auto *d = reinterpret_cast<const loia::u8 *>(data.data());
    if (d[0] != 0 && d[1] != 0) {
        return XmlEncoding::UTF_8;
    }
    if (d[0] != 0 && d[1] == 0) {
        return XmlEncoding::UTF_16LE;
    }
    if (d[0] == 0 && d[1] != 0) {
        return XmlEncoding::UTF_16BE;
    }

    return XmlEncoding::UNKNOWN;
}

loia::String utf16le_to_utf8(loia::StrView data) noexcept { return utf16_to_utf8(data, true); }

loia::String utf16be_to_utf8(loia::StrView data) noexcept { return utf16_to_utf8(data, false); }

loia::String from_utf8(const char *str) noexcept { return str ? from_utf8(loia::StrView(str)) : loia::String{}; }

loia::String from_utf8(loia::StrView str) noexcept {
    if (loia::utf8::is_valid(str)) {
        return loia::String(str);
    }
    return loia::utf8::replace_invalid(str);
}

loia::String from_ascii(const char *str, loia::usize size) noexcept {
    if (!str) {
        return {};
    }
    return from_ascii(loia::StrView(str, size == npos ? std::strlen(str) : size));
}

loia::String from_ascii(loia::StrView bytes) noexcept {
    loia::usize prefix = 0;
    while (prefix < bytes.size() && static_cast<unsigned char>(bytes[prefix]) < 0x80) {
        ++prefix;
    }
    loia::String out(bytes.substr(0, prefix));
    for (unsigned char byte : bytes.substr(prefix)) {
        loia::utf8::append(out, byte);
    }
    return out;
}

loia::String from_ucs4(char32_t ch) noexcept {
    loia::String out;
    loia::utf8::append(out, ch);
    return out;
}

loia::String from_ucs4(const char32_t *str, loia::usize size) noexcept {
    if (!str) {
        return {};
    }
    loia::usize len = size;
    if (len == npos) {
        len = 0;
        while (str[len] != 0) {
            ++len;
        }
    }
    loia::String out;
    out.reserve(len);
    for (loia::usize i = 0; i < len; ++i) {
        loia::utf8::append(out, str[i]);
    }
    return out;
}

loia::Vec<loia::u8> to_utf8_bytes(loia::StrView str) noexcept {
    if (str.empty()) {
        return {};
    }
    return loia::Vec<loia::u8>::from_span({reinterpret_cast<const loia::u8 *>(str.data()), str.size()});
}

loia::Vec<loia::u8> to_ascii_bytes(loia::StrView str, bool *ok) noexcept {
    loia::Vec<loia::u8> out;
    out.reserve(str.size());
    bool ascii = true;
    for (const auto step : loia::utf8::codepoints(str)) {
        ascii = ascii && is_ascii(step.cp);
        out.push_back(static_cast<loia::u8>(to_ascii_char(step.cp)));
        // Legacy ASCII output substitutes once per UTF-16 unit.
        if (requires_surrogates(step.cp)) {
            out.push_back('?');
        }
    }
    if (ok) {
        *ok = ascii;
    }
    return out;
}

loia::Vec<char16_t> to_u16_vec(loia::StrView str) noexcept {
    loia::Vec<char16_t> out;
    out.reserve(str.size());
    for (const auto step : loia::utf8::codepoints(str)) {
        if (requires_surrogates(step.cp)) {
            out.push_back(high_surrogate(step.cp));
            out.push_back(low_surrogate(step.cp));
        } else {
            out.push_back(static_cast<char16_t>(step.cp));
        }
    }
    return out;
}

loia::Vec<char32_t> to_u32_vec(loia::StrView str) noexcept {
    loia::Vec<char32_t> out;
    out.reserve(str.size());
    for (const auto step : loia::utf8::codepoints(str)) {
        out.push_back(step.cp);
    }
    return out;
}

loia::String &replace_in_place(loia::String &s, loia::StrView before, loia::StrView after) noexcept {
    if (before.empty() || before == after) {
        return s;
    }
    const loia::StrView view = s.view();
    auto pos = view.find(before);
    if (!pos) {
        return s;
    }
    loia::String out = loia::String::with_capacity(s.size());
    loia::usize start = 0;
    do {
        out.append(view.slice(start, *pos));
        out.append(after);
        start = *pos + before.size();
        pos = view.find(before, start);
    } while (pos);
    out.append(view.substr(start));
    s = loia::move(out);
    return s;
}

loia::String &remove_range(loia::String &s, loia::usize position, loia::usize n) noexcept {
    if (position < s.size()) {
        const loia::usize length = loia::min(n, s.size() - position);
        const loia::usize end = position + length;
        std::memmove(s.data() + position, s.data() + end, s.size() - end);
        s.resize(s.size() - length);
    }
    return s;
}

loia::String &insert_at(loia::String &s, loia::usize position, loia::StrView str) noexcept {
    if (position >= s.size()) {
        s.append(str);
        return s;
    }
    const loia::StrView view = s.view();
    loia::String out = loia::String::with_capacity(s.size() + str.size());
    out.append(view.substr(0, position));
    out.append(str);
    out.append(view.substr(position));
    s = loia::move(out);
    return s;
}

loia::String &prepend(loia::String &s, loia::StrView prefix) noexcept {
    if (!prefix.empty()) {
        loia::String out = loia::String::with_capacity(prefix.size() + s.size());
        out.append(prefix);
        out.append(s.view());
        s = loia::move(out);
    }
    return s;
}

int to_int(loia::StrView sv, bool *ok, int base) noexcept {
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

unsigned int to_u_int(loia::StrView sv, bool *ok, int base) noexcept {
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

double to_double(loia::StrView sv, bool *ok) noexcept {
    if (!sv.data()) {
        if (ok) {
            *ok = false;
        }
        return 0.0;
    }
    while (!sv.empty() && is_ascii_space(static_cast<unsigned char>(sv.front()))) {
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
                        (detail::is_hex_digit(sv[2]) || (sv[2] == '.' && sv.size() >= 4 && detail::is_hex_digit(sv[3])));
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

    const auto parsed = loia::from_chars_prefix<double>(sv);
    const bool my_ok = parsed.is_ok();
    if (ok) {
        *ok = my_ok;
    }
    if (!my_ok) {
        return 0.0;
    }
    return negative ? -parsed->value : parsed->value;
}

loia::String number(int n, int base) noexcept {
    IF_ASSERT_FAILED(base >= 2 && base <= 36) { base = 10; }
    loia::Array<char, 34> buf{};
    const auto written = base == 16 ? loia::to_chars(buf.span(), static_cast<unsigned int>(n), 16) : loia::to_chars(buf.span(), n, base);
    IF_ASSERT_FAILED(written.has_value()) { return {}; }
    return loia::String(*written);
}

loia::String number(loia::i64 n) noexcept { return loia::format("{}", n); }

loia::String number(loia::usize n) noexcept { return loia::format("{}", n); }

loia::String number(double n, int prec) noexcept {
    if (prec < 0) {
        return {};
    }
    loia::StrBuf out;
    loia::append_chars(out, n, loia::FloatFormat::Fixed, prec);
    loia::StrView s = out.view();
    if (s.empty()) {
        return {};
    }

    if (s.contains('.') && s.back() == '0') {
        while (s.size() > 1 && s.back() == '0') {
            s.remove_suffix(1);
        }
    }
    if (s.size() > 1 && s.back() == '.') {
        s.remove_suffix(1);
    }

    if (s == "-0") {
        s.remove_prefix(1);
    }

    return loia::String(s);
}

loia::String do_args(loia::StrView fmt, loia::Span<const loia::StrView> args) noexcept {
    loia::String out;
    loia::usize start = 0;
    for (loia::usize i = 0; i + 1 < fmt.size(); ++i) {
        if (fmt[i] != '%' || fmt[i + 1] < '1' || fmt[i + 1] > '9') {
            continue;
        }
        out.append(fmt.slice(start, i));
        const loia::usize index = static_cast<loia::usize>(fmt[++i] - '1');
        if (index < args.size()) {
            out.append(args[index]);
        } else {
            // Leave unmatched placeholders numbered for the next arg() call.
            out.push_back('%');
            out.push_back(static_cast<char>('1' + index - args.size()));
        }
        start = i + 1;
    }
    out.append(fmt.substr(start));
    return out;
}

loia::String decode_xml_entities(loia::StrView src) noexcept {
    auto start = src.find("&#");
    if (!start) {
        return loia::String(src);
    }

    loia::String result = loia::String::with_capacity(src.size());
    loia::usize copied = 0;
    while (start) {
        loia::usize end = *start + 2;
        int value = 0;
        bool overflow = false;
        while (end < src.size() && is_unicode_digit(static_cast<unsigned char>(src[end]))) {
            const int digit = src[end++] - '0';
            if (!overflow && value <= (0x10FFFF - digit) / 10) {
                value = value * 10 + digit;
            } else {
                overflow = true;
            }
        }
        if (!overflow && (value < 0xD800 || value > 0xDFFF) && end > *start + 2 && end < src.size() && src[end] == ';') {
            result.append(src.substr(copied, *start - copied));
            loia::utf8::append(result, static_cast<char32_t>(value));
            copied = ++end;
        }
        start = src.find("&#", end);
    }
    result.append(src.substr(copied));
    return result;
}

} // namespace muse::text_ops
