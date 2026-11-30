// SPDX-License-Identifier: GPL-3.0-only
// Hand-written types and JSON reading/writing helpers used by the generated MNX model (mnx_model.h).
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <base/json.h>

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

    explicit Id(std::string value) : std::string(std::move(value)) {}
};

struct SimpleColor : std::string {
    using std::string::string;

    explicit SimpleColor(std::string value) : std::string(std::move(value)) {}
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

namespace detail {

inline constexpr base::JsonReadOptions k_read_opts{.allow_bom = false, .max_depth = 256, .validate_utf8 = true};

template <class Enum>
struct EnumTable {
    static constexpr bool specialized = false;
    static constexpr bool is_string = false;
};

template <class Enum, class Value, std::size_t N>
constexpr Value enum_value(Enum value, const std::array<std::pair<Value, Enum>, N> &table) noexcept {
    for (const auto &[json, e] : table)
        if (e == value) return json;
    return table[0].first;
}

} // namespace detail

template <class Enum>
    requires detail::EnumTable<Enum>::is_string
constexpr std::string_view enum_name(Enum value) noexcept {
    return detail::enum_value(value, detail::EnumTable<Enum>::table);
}

// Pull reader over an MNX document or tagged-element slice, retaining the backing view so
// unknown and duplicate object keys can be located at their first character.
struct MnxReader {
    base::JsonReader reader;
    base::StrView input;

    explicit MnxReader(base::StrView text, base::JsonReadOptions opts = detail::k_read_opts) noexcept : reader(text, opts), input(text) {}

    bool next_key(bool &first, base::String &key, base::usize &key_start) {
        if (reader.has_error()) return false;
        reader.skip_ws();
        base::usize pos = reader.offset();
        if (!first && pos < input.size() && input[pos] == ',') {
            ++pos;
            while (pos < input.size() && (input[pos] == ' ' || input[pos] == '\t' || input[pos] == '\n' || input[pos] == '\r')) {
                ++pos;
            }
        }
        key_start = (pos < input.size() && input[pos] == '"') ? (pos + 1) : pos;
        return reader.next_object_key(first, key);
    }
};

// Forward-declare all primitive and container overloads so nested containers resolve in phase 1.
inline bool read_json(MnxReader &mr, bool &value);
inline void write_json(base::JsonWriter &w, bool value);

inline bool read_json(MnxReader &mr, int &value);
inline void write_json(base::JsonWriter &w, int value);

inline bool read_json(MnxReader &mr, double &value);
inline void write_json(base::JsonWriter &w, double value);

inline bool read_json(MnxReader &mr, std::string &value);
inline void write_json(base::JsonWriter &w, const std::string &value);

inline bool read_json(MnxReader &mr, Fraction &value);
inline void write_json(base::JsonWriter &w, const Fraction &value);

inline bool read_json(MnxReader &mr, Id &value);
inline void write_json(base::JsonWriter &w, const Id &value);

inline bool read_json(MnxReader &mr, SimpleColor &value);
inline void write_json(base::JsonWriter &w, const SimpleColor &value);

template <class Enum>
    requires detail::EnumTable<Enum>::specialized
inline bool read_json(MnxReader &mr, Enum &value);

template <class Enum>
    requires detail::EnumTable<Enum>::specialized
inline void write_json(base::JsonWriter &w, Enum value);

template <class T>
inline bool read_json(MnxReader &mr, std::optional<T> &value);

template <class T>
inline void write_json(base::JsonWriter &w, const std::optional<T> &value);

template <class T>
inline bool read_json(MnxReader &mr, std::vector<T> &value);

template <class T>
inline void write_json(base::JsonWriter &w, const std::vector<T> &value);

template <class V>
inline bool read_json(MnxReader &mr, std::vector<std::pair<std::string, V>> &value);

template <class V>
inline void write_json(base::JsonWriter &w, const std::vector<std::pair<std::string, V>> &value);

namespace detail {

template <class Variant, std::size_t... I>
void emplace_index(Variant &value, std::size_t index, std::index_sequence<I...>) {
    base::ignore = ((index == I ? (value.template emplace<I>(), true) : false) || ...);
}

// Reads one element of an anyOf list. The alternative is chosen by the element's "type" key
// (`tags[i]` selects alternative i); an element without one is alternative `untagged`, or an
// error when there is none. The element is read again into its alternative, and an error
// there is reported at its position in the whole input.
template <class Variant>
inline bool read_tagged(MnxReader &mr, Variant &value, std::span<const std::string_view> tags, std::optional<std::size_t> untagged) {
    if (mr.reader.has_error()) return false;
    const base::JsonToken tok = mr.reader.peek();
    if (tok == base::JsonToken::Eof) {
        mr.reader.fail_here(base::JsonErrorCode::UnexpectedEof, "expected '{'");
        return false;
    }
    if (tok != base::JsonToken::ObjectStart) {
        mr.reader.fail_here(base::JsonErrorCode::ExpectedObject, "expected '{'");
        return false;
    }
    const base::usize obj_start = mr.reader.offset();
    base::StrView raw;
    if (!mr.reader.read_raw_value(raw)) return false;

    base::JsonReader peeker(raw, k_read_opts);
    if (!peeker.begin_object()) {
        mr.reader.fail(peeker.error().code, obj_start + peeker.error().offset, peeker.error().detail);
        return false;
    }
    std::optional<base::String> tag;
    base::String key;
    bool first = true;
    while (peeker.next_object_key(first, key)) {
        if (key.view() == "type") {
            if (peeker.peek() == base::JsonToken::Null) {
                if (!peeker.read_null()) {
                    mr.reader.fail(peeker.error().code, obj_start + peeker.error().offset, peeker.error().detail);
                    return false;
                }
                tag.reset();
            } else {
                base::String parsed;
                if (!peeker.read_string(parsed)) {
                    mr.reader.fail(peeker.error().code, obj_start + peeker.error().offset, peeker.error().detail);
                    return false;
                }
                tag = base::move(parsed);
            }
        } else {
            if (!peeker.skip_value()) {
                mr.reader.fail(peeker.error().code, obj_start + peeker.error().offset, peeker.error().detail);
                return false;
            }
        }
    }
    if (peeker.has_error()) {
        mr.reader.fail(peeker.error().code, obj_start + peeker.error().offset, peeker.error().detail);
        return false;
    }

    std::size_t index = tags.size();
    if (tag) {
        const std::string_view tag_sv(tag->data(), tag->size());
        for (std::size_t i = 0; i < tags.size(); ++i) {
            if (tags[i] == tag_sv) {
                index = i;
                break;
            }
        }
        if (index == tags.size()) {
            mr.reader.fail(base::JsonErrorCode::ConstraintViolated, obj_start, "unknown \"type\" for this list");
            return false;
        }
    } else if (untagged) {
        index = *untagged;
    } else {
        mr.reader.fail(base::JsonErrorCode::MissingKey, obj_start, "the element has no \"type\"");
        return false;
    }

    emplace_index(value, index, std::make_index_sequence<std::variant_size_v<Variant>>{});
    bool ok = true;
    std::visit(
        [&](auto &alternative) {
            MnxReader sub(raw);
            if (!read_json(sub, alternative) || !sub.reader.expect_eof()) {
                mr.reader.fail(sub.reader.error().code, obj_start + sub.reader.error().offset, sub.reader.error().detail);
                ok = false;
            }
        },
        value);
    return ok;
}

template <auto Valid>
inline bool read_checked_string(MnxReader &mr, std::string &value, base::StrView message) {
    if (mr.reader.has_error()) return false;
    mr.reader.skip_ws();
    const base::usize start = mr.reader.offset();
    base::String raw;
    if (!mr.reader.read_string(raw)) return false;
    const std::string_view sv(raw.data(), raw.size());
    if (!Valid(sv)) {
        mr.reader.fail(base::JsonErrorCode::ConstraintViolated, start, message);
        return false;
    }
    value.assign(sv);
    return true;
}

template <class Enum, class Value, std::size_t N>
inline bool read_enum(MnxReader &mr, Enum &value, const std::array<std::pair<Value, Enum>, N> &table, base::StrView message) {
    if (mr.reader.has_error()) return false;
    mr.reader.skip_ws();
    const base::usize start = mr.reader.offset();
    if constexpr (std::is_same_v<Value, int>) {
        int raw = 0;
        if (!mr.reader.read_int(raw)) return false;
        for (const auto &[json, e] : table) {
            if (json == raw) {
                value = e;
                return true;
            }
        }
    } else {
        base::String raw;
        if (!mr.reader.read_string(raw)) return false;
        const std::string_view sv(raw.data(), raw.size());
        for (const auto &[json, e] : table) {
            if (json == sv) {
                value = e;
                return true;
            }
        }
    }
    mr.reader.fail(base::JsonErrorCode::ConstraintViolated, start, message);
    return false;
}

template <class Enum, class Value, std::size_t N>
inline void write_enum(base::JsonWriter &w, Enum value, const std::array<std::pair<Value, Enum>, N> &table) {
    const Value json = enum_value(value, table);
    if constexpr (std::is_same_v<Value, int>) {
        w.write_int(json);
    } else {
        w.write_string(base::StrView(json.data(), json.size()));
    }
}

} // namespace detail

inline bool read_json(MnxReader &mr, bool &value) { return mr.reader.read_bool(value); }

inline void write_json(base::JsonWriter &w, bool value) { w.write_bool(value); }

inline bool read_json(MnxReader &mr, int &value) { return mr.reader.read_int(value); }

inline void write_json(base::JsonWriter &w, int value) { w.write_int(value); }

inline bool read_json(MnxReader &mr, double &value) { return mr.reader.read_f64(value); }

inline void write_json(base::JsonWriter &w, double value) { w.write_f64(value); }

inline bool read_json(MnxReader &mr, std::string &value) {
    base::String raw;
    if (!mr.reader.read_string(raw)) return false;
    value.assign(raw.data(), raw.size());
    return true;
}

inline void write_json(base::JsonWriter &w, const std::string &value) { w.write_string(base::StrView(value.data(), value.size())); }

inline bool read_json(MnxReader &mr, Fraction &value) {
    if (mr.reader.has_error()) return false;
    mr.reader.skip_ws();
    const base::usize arr_start = mr.reader.offset();
    if (!mr.reader.begin_array()) return false;
    bool first = true;
    if (!mr.reader.next_array_elem(first)) {
        if (!mr.reader.has_error()) {
            mr.reader.fail(base::JsonErrorCode::ConstraintViolated, arr_start, "a fraction must have exactly two elements");
        }
        return false;
    }
    int numerator = 0;
    if (!mr.reader.read_int(numerator)) return false;
    if (!mr.reader.next_array_elem(first)) {
        if (!mr.reader.has_error()) {
            mr.reader.fail(base::JsonErrorCode::ConstraintViolated, arr_start, "a fraction must have exactly two elements");
        }
        return false;
    }
    int denominator = 0;
    if (!mr.reader.read_int(denominator)) return false;
    if (mr.reader.next_array_elem(first)) {
        mr.reader.fail(base::JsonErrorCode::ConstraintViolated, mr.reader.offset(), "a fraction must have exactly two elements");
        return false;
    }
    if (mr.reader.has_error()) return false;
    value.numerator = numerator;
    value.denominator = denominator;
    return true;
}

inline void write_json(base::JsonWriter &w, const Fraction &value) {
    w.begin_array();
    w.write_int(value.numerator);
    w.write_int(value.denominator);
    w.end_array();
}

inline bool read_json(MnxReader &mr, Id &value) {
    return detail::read_checked_string<is_valid_id>(mr, value, "an id must be 1 to 256 printable ASCII characters without spaces");
}

inline void write_json(base::JsonWriter &w, const Id &value) { w.write_string(base::StrView(value.data(), value.size())); }

inline bool read_json(MnxReader &mr, SimpleColor &value) {
    return detail::read_checked_string<is_valid_simple_color>(mr, value, "a color must be #rrggbb in lowercase hex");
}

inline void write_json(base::JsonWriter &w, const SimpleColor &value) { w.write_string(base::StrView(value.data(), value.size())); }

template <class Enum>
    requires detail::EnumTable<Enum>::specialized
inline bool read_json(MnxReader &mr, Enum &value) {
    return detail::read_enum(mr, value, detail::EnumTable<Enum>::table, detail::EnumTable<Enum>::invalid_message);
}

template <class Enum>
    requires detail::EnumTable<Enum>::specialized
inline void write_json(base::JsonWriter &w, Enum value) {
    detail::write_enum(w, value, detail::EnumTable<Enum>::table);
}

template <class T>
inline bool read_json(MnxReader &mr, std::optional<T> &value) {
    if (mr.reader.peek() == base::JsonToken::Null) {
        if (!mr.reader.read_null()) return false;
        value.reset();
        return true;
    }
    value.emplace();
    if (!read_json(mr, *value)) {
        value.reset();
        return false;
    }
    return true;
}

template <class T>
inline void write_json(base::JsonWriter &w, const std::optional<T> &value) {
    if (!value) {
        w.write_null();
        return;
    }
    write_json(w, *value);
}

template <class T>
inline bool read_json(MnxReader &mr, std::vector<T> &value) {
    if (!mr.reader.begin_array()) return false;
    value.clear();
    bool first = true;
    while (mr.reader.next_array_elem(first)) {
        T elem{};
        if (!read_json(mr, elem)) return false;
        value.push_back(std::move(elem));
    }
    return !mr.reader.has_error();
}

template <class T>
inline void write_json(base::JsonWriter &w, const std::vector<T> &value) {
    w.begin_array();
    for (const auto &elem : value) {
        write_json(w, elem);
    }
    w.end_array();
}

template <class V>
inline bool read_json(MnxReader &mr, std::vector<std::pair<std::string, V>> &value) {
    if (!mr.reader.begin_object()) return false;
    value.clear();
    base::String key;
    base::usize key_start = 0;
    bool first = true;
    while (mr.next_key(first, key, key_start)) {
        V elem{};
        if (!read_json(mr, elem)) return false;
        value.emplace_back(std::string(key.data(), key.size()), std::move(elem));
    }
    return !mr.reader.has_error();
}

template <class V>
inline void write_json(base::JsonWriter &w, const std::vector<std::pair<std::string, V>> &value) {
    w.begin_object();
    for (const auto &[k, v] : value) {
        w.key(base::StrView(k.data(), k.size()));
        write_json(w, v);
    }
    w.end_object();
}

} // namespace mu::iex::mnxio::model
