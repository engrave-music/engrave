// SPDX-License-Identifier: GPL-3.0-only
// Hand-written types and JSON codecs used by the generated MNX model (mnx_model.h).
#pragma once

#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <base/json.h>
#include <base/json_reflect.h>

namespace mu::iex::mnxio::model {

// An MNX fraction, written as [numerator, denominator].
struct Fraction {
    int numerator = 0;
    int denominator = 1;
    bool operator==(const Fraction &) const = default;
};

// String types the schema constrains with a pattern; reading rejects other values.
struct Id : std::string {
    using std::string::string;

    constexpr Id() = default;
    constexpr Id(const Id &) = default;
    constexpr Id(Id &&) = default;
    constexpr Id &operator=(const Id &) = default;
    constexpr Id &operator=(Id &&) = default;
    constexpr ~Id() = default;

    constexpr explicit Id(std::string value) : std::string(std::move(value)) {}
};

struct SimpleColor : std::string {
    using std::string::string;

    constexpr SimpleColor() = default;
    constexpr SimpleColor(const SimpleColor &) = default;
    constexpr SimpleColor(SimpleColor &&) = default;
    constexpr SimpleColor &operator=(const SimpleColor &) = default;
    constexpr SimpleColor &operator=(SimpleColor &&) = default;
    constexpr ~SimpleColor() = default;

    constexpr explicit SimpleColor(std::string value) : std::string(std::move(value)) {}
};

// ^[\x21-\x7E]{1,256}$
constexpr bool is_valid_id(std::string_view text) {
    if (text.empty() || text.size() > 256) return false;
    for (const char c : text)
        if (c < 0x21 || c > 0x7E) return false;
    return true;
}

// ^#[0-9a-f]{6}$
constexpr bool is_valid_simple_color(std::string_view text) {
    if (text.size() != 7 || text[0] != '#') return false;
    for (const char c : text.substr(1))
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

template <class Enum>
    requires std::is_enum_v<Enum> && requires { base::JsonEnum<Enum>::table; } &&
             base::ConvertibleTo<base::remove_cvref_t<decltype(base::JsonEnum<Enum>::table[0].first)>, base::StrView>
constexpr std::string_view enum_name(Enum value) noexcept {
    for (const auto &[name, e] : base::JsonEnum<Enum>::table) {
        if (e == value) {
            const base::StrView sv(name);
            return std::string_view(sv.data(), sv.size());
        }
    }
    const base::StrView fallback(base::JsonEnum<Enum>::table[0].first);
    return std::string_view(fallback.data(), fallback.size());
}

} // namespace mu::iex::mnxio::model

namespace base {

template <>
struct JsonCodec<mu::iex::mnxio::model::Fraction> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::Array;

    static bool read(JsonReader &r, mu::iex::mnxio::model::Fraction &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize arr_start = r.offset();
        if (!r.begin_array()) return false;
        bool first = true;
        if (!r.next_array_elem(first)) {
            if (!r.has_error()) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = arr_start;
                err.detail.assign("a fraction must have exactly two elements");
            }
            return false;
        }
        int numerator = 0;
        if (!r.read_int(numerator)) return false;
        if (!r.next_array_elem(first)) {
            if (!r.has_error()) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = arr_start;
                err.detail.assign("a fraction must have exactly two elements");
            }
            return false;
        }
        int denominator = 0;
        if (!r.read_int(denominator)) return false;
        if (r.next_array_elem(first)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = r.offset();
            err.detail.assign("a fraction must have exactly two elements");
            return false;
        }
        if (r.has_error()) return false;
        out.numerator = numerator;
        out.denominator = denominator;
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::Fraction &value) {
        w.begin_array();
        w.write_int(value.numerator);
        w.write_int(value.denominator);
        w.end_array();
    }
};

template <>
struct JsonCodec<mu::iex::mnxio::model::Id> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, mu::iex::mnxio::model::Id &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        String raw;
        if (!r.read_string(raw)) return false;
        const std::string_view sv(raw.data(), raw.size());
        if (!mu::iex::mnxio::model::is_valid_id(sv)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("an id must be 1 to 256 printable ASCII characters without spaces");
            return false;
        }
        out.assign(sv);
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::Id &value) { w.write_string(StrView(value.data(), value.size())); }
};

template <>
struct JsonCodec<mu::iex::mnxio::model::SimpleColor> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, mu::iex::mnxio::model::SimpleColor &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        String raw;
        if (!r.read_string(raw)) return false;
        const std::string_view sv(raw.data(), raw.size());
        if (!mu::iex::mnxio::model::is_valid_simple_color(sv)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("a color must be #rrggbb in lowercase hex");
            return false;
        }
        out.assign(sv);
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::SimpleColor &value) {
        w.write_string(StrView(value.data(), value.size()));
    }
};

} // namespace base
