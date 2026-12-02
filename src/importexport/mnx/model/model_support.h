// SPDX-License-Identifier: GPL-3.0-only
// Hand-written types and JSON codecs used by the generated MNX model (mnx_model.h).
#pragma once

#include <loia/json.h>
#include <loia/json_reflect.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "global/hashmap.h"

namespace mu::iex::mnxio::model {

// An MNX fraction, written as [numerator, denominator].
struct Fraction {
    int numerator = 0;
    int denominator = 1;
    bool operator==(const Fraction &) const = default;
};

// String types the schema constrains with a pattern; reading rejects other values.
struct Id {
    using trivially_relocatable_self = Id;

    constexpr Id() = default;
    constexpr Id(const Id &) = default;
    constexpr Id(Id &&) = default;
    constexpr Id &operator=(const Id &) = default;
    constexpr Id &operator=(Id &&) = default;
    constexpr ~Id() = default;

    constexpr explicit Id(loia::String value) noexcept : value_(loia::move(value)) {}

    constexpr explicit Id(loia::StrView value) : value_(value) {}

    constexpr explicit Id(const char *value) : value_(value) {}

    constexpr Id(const char *value, loia::usize count) : value_(value, count) {}

    [[nodiscard]] constexpr const loia::String &str() const noexcept { return value_; }

    [[nodiscard]] constexpr loia::StrView view() const noexcept { return value_.view(); }

    [[nodiscard]] constexpr const char *data() const noexcept { return value_.data(); }

    [[nodiscard]] constexpr const char *c_str() const noexcept { return value_.c_str(); }

    [[nodiscard]] constexpr loia::usize size() const noexcept { return value_.size(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return value_.empty(); }

    void clear() noexcept { value_.clear(); }

    void assign(loia::StrView value) { value_.assign(value); }

    friend constexpr bool operator==(const Id &a, const Id &b) noexcept = default;

    friend constexpr bool operator==(const Id &a, const loia::String &b) noexcept { return a.value_ == b; }

    friend constexpr bool operator==(const Id &a, loia::StrView b) noexcept { return a.view() == b; }

    friend constexpr bool operator==(const Id &a, const char *b) noexcept { return a.view() == loia::StrView(b); }

    friend constexpr bool operator<(const Id &a, const Id &b) noexcept { return a.value_ < b.value_; }

private:
    loia::String value_;
};

struct SimpleColor {
    using trivially_relocatable_self = SimpleColor;

    constexpr SimpleColor() = default;
    constexpr SimpleColor(const SimpleColor &) = default;
    constexpr SimpleColor(SimpleColor &&) = default;
    constexpr SimpleColor &operator=(const SimpleColor &) = default;
    constexpr SimpleColor &operator=(SimpleColor &&) = default;
    constexpr ~SimpleColor() = default;

    constexpr explicit SimpleColor(loia::String value) noexcept : value_(loia::move(value)) {}

    constexpr explicit SimpleColor(loia::StrView value) : value_(value) {}

    constexpr explicit SimpleColor(const char *value) : value_(value) {}

    constexpr SimpleColor(const char *value, loia::usize count) : value_(value, count) {}

    [[nodiscard]] constexpr const loia::String &str() const noexcept { return value_; }

    [[nodiscard]] constexpr loia::StrView view() const noexcept { return value_.view(); }

    [[nodiscard]] constexpr const char *data() const noexcept { return value_.data(); }

    [[nodiscard]] constexpr const char *c_str() const noexcept { return value_.c_str(); }

    [[nodiscard]] constexpr loia::usize size() const noexcept { return value_.size(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return value_.empty(); }

    void clear() noexcept { value_.clear(); }

    void assign(loia::StrView value) { value_.assign(value); }

    friend constexpr bool operator==(const SimpleColor &a, const SimpleColor &b) noexcept = default;

    friend constexpr bool operator==(const SimpleColor &a, const loia::String &b) noexcept { return a.value_ == b; }

    friend constexpr bool operator==(const SimpleColor &a, loia::StrView b) noexcept { return a.view() == b; }

    friend constexpr bool operator==(const SimpleColor &a, const char *b) noexcept { return a.view() == loia::StrView(b); }

    friend constexpr bool operator<(const SimpleColor &a, const SimpleColor &b) noexcept { return a.value_ < b.value_; }

private:
    loia::String value_;
};

// Ordered key/value map for MNX patternProperties objects; decoded in O(N) time with hash-indexed duplicate rejection.
template <class V>
struct OrderedMap {
    using trivially_relocatable_self = OrderedMap;
    using entry_type = loia::Pair<loia::String, V>;
    using value_type = entry_type;
    using size_type = loia::usize;
    using iterator = entry_type *;
    using const_iterator = const entry_type *;

    constexpr OrderedMap() noexcept = default;
    OrderedMap(const OrderedMap &) = default;
    OrderedMap(OrderedMap &&) noexcept = default;
    OrderedMap &operator=(const OrderedMap &) = default;
    OrderedMap &operator=(OrderedMap &&) noexcept = default;
    ~OrderedMap() = default;

    [[nodiscard]] constexpr loia::usize size() const noexcept { return entries_.size(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return entries_.empty(); }

    void clear() noexcept { entries_.clear(); }

    void reserve(loia::usize min_cap) { entries_.reserve(min_cap); }

    [[nodiscard]] constexpr entry_type *begin() noexcept { return entries_.begin(); }

    [[nodiscard]] constexpr entry_type *end() noexcept { return entries_.end(); }

    [[nodiscard]] constexpr const entry_type *begin() const noexcept { return entries_.begin(); }

    [[nodiscard]] constexpr const entry_type *end() const noexcept { return entries_.end(); }

    [[nodiscard]] constexpr const entry_type *cbegin() const noexcept { return entries_.cbegin(); }

    [[nodiscard]] constexpr const entry_type *cend() const noexcept { return entries_.cend(); }

    [[nodiscard]] entry_type &operator[](loia::usize i) noexcept { return entries_[i]; }

    [[nodiscard]] const entry_type &operator[](loia::usize i) const noexcept { return entries_[i]; }

    [[nodiscard]] entry_type &front() noexcept { return entries_.front(); }

    [[nodiscard]] const entry_type &front() const noexcept { return entries_.front(); }

    [[nodiscard]] entry_type &back() noexcept { return entries_.back(); }

    [[nodiscard]] const entry_type &back() const noexcept { return entries_.back(); }

    void push_back(const entry_type &entry) { entries_.push_back(entry); }

    void push_back(entry_type &&entry) { entries_.push_back(loia::move(entry)); }

    template <class K, class... Args>
    entry_type &emplace_back(K &&key, Args &&...args) {
        return entries_.emplace_back(entry_type{loia::String(loia::forward<K>(key)), V(loia::forward<Args>(args)...)});
    }

    friend bool operator==(const OrderedMap &lhs, const OrderedMap &rhs) = default;

private:
    loia::Vec<entry_type> entries_;
};

// ^[\x21-\x7E]{1,256}$
constexpr bool is_valid_id(loia::StrView text) {
    if (text.empty() || text.size() > 256) return false;
    for (const char c : text)
        if (c < 0x21 || c > 0x7E) return false;
    return true;
}

// ^#[0-9a-f]{6}$
constexpr bool is_valid_simple_color(loia::StrView text) {
    if (text.size() != 7 || text[0] != '#') return false;
    for (const char c : text.substr(1))
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

template <class Enum>
    requires loia::is_enum_v<Enum> && requires { loia::JsonEnum<Enum>::table; } &&
             loia::ConvertibleTo<loia::remove_cvref_t<decltype(loia::JsonEnum<Enum>::table[0].first)>, loia::StrView>
constexpr loia::StrView enum_name(Enum value) noexcept {
    for (const auto &[name, e] : loia::JsonEnum<Enum>::table) {
        if (e == value) return loia::StrView(name);
    }
    return loia::StrView(loia::JsonEnum<Enum>::table[0].first);
}

} // namespace mu::iex::mnxio::model

namespace loia {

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
        StrView raw{};
        String scratch;
        if (!r.read_string_view(raw, scratch)) return false;
        if (!mu::iex::mnxio::model::is_valid_id(raw)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("an id must be 1 to 256 printable ASCII characters without spaces");
            return false;
        }
        out.assign(raw);
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::Id &value) { w.write_string(value.view()); }
};

template <>
struct JsonCodec<mu::iex::mnxio::model::SimpleColor> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, mu::iex::mnxio::model::SimpleColor &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        StrView raw{};
        String scratch;
        if (!r.read_string_view(raw, scratch)) return false;
        if (!mu::iex::mnxio::model::is_valid_simple_color(raw)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("a color must be #rrggbb in lowercase hex");
            return false;
        }
        out.assign(raw);
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::SimpleColor &value) { w.write_string(value.view()); }
};

template <class V>
struct JsonCodec<mu::iex::mnxio::model::OrderedMap<V>> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::Object;

    static bool read(JsonReader &r, mu::iex::mnxio::model::OrderedMap<V> &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        if (!r.begin_object()) return false;
        out.clear();
        muse::HashSet<String> seen;
        StrView key{};
        String scratch;
        usize key_start = 0;
        bool first = true;
        while (r.next_object_key_view_with_offset(first, key, key_start, scratch)) {
            String owned_key(key);
            if (!seen.insert(owned_key).second) {
                err.code = JsonErrorCode::DuplicateKey;
                err.offset = key_start;
                err.detail.assign("duplicate key");
                err.prepend_field(key);
                return false;
            }
            r.skip_ws();
            const usize val_start = r.offset();
            StrView raw;
            if (!r.read_raw_value(raw)) return false;
            auto parsed = from_json<V>(raw, r.options());
            if (!parsed) {
                err = move(parsed.error());
                err.offset += val_start;
                err.prepend_field(key);
                return false;
            }
            out.emplace_back(move(owned_key), move(*parsed));
        }
        return !r.has_error();
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::OrderedMap<V> &value) {
        w.begin_object();
        for (const auto &[k, v] : value) {
            w.key(k.view());
            to_json(w, v);
        }
        w.end_object();
    }
};

} // namespace loia
