// SPDX-License-Identifier: GPL-3.0-only
// The engine's JSON DOM and text serialization.
//
// glaze is used as the in-memory generic DOM and as the writer; this header
// only fixes the writer options the engine relies on (valid JSON string
// escaping and the indentation widths its callers pass to dump_json).
#pragma once

#include <string>
#include <string_view>

#include <base/expected.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/traits.h>
#include <base/utility.h>
#include <glaze/json/generic.hpp>
#include <glaze/json/read.hpp>
#include <glaze/json/write.hpp>

#include "global/btree.h"

namespace music {

// Insertion-ordered DOM: the semantic dump and the harness evidence keep the
// order in which their fields are built.
using Json = glz::generic_u64;
// Lexicographically ordered DOM backed by gtl::btree_map (metadata, positions).
using SortedJson = glz::generic_json<glz::num_mode::u64, muse::IndirectStringBTreeMap>;
static_assert(sizeof(SortedJson) <= sizeof(Json));

template <class J>
J make_array() {
    return J(typename J::array_t{});
}

template <class J>
J make_object() {
    return J(typename J::object_t{});
}

template <class J, class... V>
J json_array_of(V &&...values) {
    J array = make_array<J>();
    (array.get_array().emplace_back(J(base::forward<V>(values))), ...);
    return array;
}

template <class J, class V>
void array_push(J &array, V &&value) {
    array.get_array().emplace_back(base::forward<V>(value));
}

template <class J>
void erase_key(J &object, base::StrView key) {
    object.get_object().erase(std::string_view(key.data(), key.size()));
}

// Values of an object, with a default for a missing key (the old
// json::value(key, default) contract).
template <class T, class J>
T json_value(const J &object, base::StrView key, T fallback) {
    if (!object.template holds<typename J::object_t>()) return fallback;
    const auto &values = object.get_object();
    const auto found = values.find(std::string_view(key.data(), key.size()));
    if (found == values.end()) return fallback;
    return found->second.template as<T>();
}

// Object merge in source order: existing keys keep their position, new keys
// are appended (json::update semantics).
template <class J>
void merge_object(J &target, const J &source) {
    for (const auto &[key, value] : source.get_object()) target[key] = value;
}

namespace json_detail {

// nlohmann rejected trailing content and skipped one leading UTF-8 BOM; glaze
// needs both behaviours opted in explicitly.
struct ReadOpts : glz::opts {
    bool validate_trailing_whitespace = true;
};

inline std::string_view without_bom(base::StrView text) {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }
    return std::string_view(text.data(), text.size());
}

} // namespace json_detail

template <class J>
base::Expected<J, glz::error_ctx> parse_json_expected(base::StrView text) {
    const std::string_view view = json_detail::without_bom(text);
    J value{};
    glz::context context{};
    const auto error = glz::read<json_detail::ReadOpts{}>(value, view, context);
    if (error) return base::Unexpected(error);
    return value;
}

// Non-throwing parse: base::nullopt where json::parse(text, nullptr, false)
// returned a discarded value.
template <class J>
base::Optional<J> parse_json(base::StrView text) {
    auto parsed = parse_json_expected<J>(text);
    if (!parsed) return base::nullopt;
    return base::Optional<J>(base::move(*parsed));
}

// Deep equality; both DOMs must use the same ordering map.
template <template <class> class MapType>
inline constexpr bool insertion_ordered_map = base::SameAs<MapType<int>, glz::ordered_small_map<int>>;

template <template <class> class MapType>
bool json_equal(const glz::generic_json<glz::num_mode::u64, MapType> &left, const glz::generic_json<glz::num_mode::u64, MapType> &right) {
    if (left.is_number() && right.is_number()) {
        if (left.template holds<base::u64>() && right.template holds<base::u64>()) {
            return left.template get<base::u64>() == right.template get<base::u64>();
        }
        if (left.template holds<base::i64>() && right.template holds<base::i64>()) {
            return left.template get<base::i64>() == right.template get<base::i64>();
        }
        if (left.template holds<double>() || right.template holds<double>()) return left.as_number() == right.as_number();
        // One unsigned, one signed value.
        const auto unsigned_value = left.template holds<base::u64>() ? left.template get<base::u64>() : right.template get<base::u64>();
        const auto signed_value = left.template holds<base::i64>() ? left.template get<base::i64>() : right.template get<base::i64>();
        return signed_value >= 0 && unsigned_value == static_cast<base::u64>(signed_value);
    }
    if (left.template holds<std::string>() && right.template holds<std::string>()) {
        return left.template get<std::string>() == right.template get<std::string>();
    }
    if (left.template holds<bool>() && right.template holds<bool>()) {
        return left.template get<bool>() == right.template get<bool>();
    }
    if (left.template holds<base::nullptr_t>() && right.template holds<base::nullptr_t>()) return true;
    if (left.is_array() && right.is_array()) {
        const auto &a = left.get_array();
        const auto &b = right.get_array();
        if (a.size() != b.size()) return false;
        for (base::usize i = 0; i < a.size(); ++i)
            if (!json_equal<MapType>(a[i], b[i])) return false;
        return true;
    }
    if (left.is_object() && right.is_object()) {
        const auto &a = left.get_object();
        const auto &b = right.get_object();
        if (a.size() != b.size()) return false;
        if constexpr (insertion_ordered_map<MapType>) {
            // Insertion order is semantic for ordered_json: the harness evidence
            // compares the same members in the same positions.
            auto a_it = a.begin();
            auto b_it = b.begin();
            for (; a_it != a.end(); ++a_it, ++b_it) {
                if (a_it->first != b_it->first || !json_equal<MapType>(a_it->second, b_it->second)) return false;
            }
            return true;
        } else {
            for (const auto &[key, value] : a) {
                const auto found = b.find(key);
                if (found == b.end() || !json_equal<MapType>(value, found->second)) return false;
            }
            return true;
        }
    }
    return false;
}

namespace json_detail {

// Control characters have no two-byte escape, so glaze needs this opt-in to
// write them as \uXXXX instead of emitting an invalid JSON string.
struct CompactOpts : glz::opts {
    bool escape_control_characters = true;
};

template <base::u8 Width>
struct PrettyOpts : glz::opts {
    bool prettify = true;
    char indentation_char = ' ';
    base::u8 indentation_width = Width;
    bool escape_control_characters = true;
};

template <class J, class Opts>
std::string write_with(const J &value) {
    auto text = glz::write<Opts{}>(value);
    return text ? base::move(*text) : std::string{};
}

} // namespace json_detail

// Serialize the DOM; indent < 0 is the compact form, otherwise the number of
// spaces per level of the old dump(indent) argument.
template <template <class> class MapType>
std::string dump_json(const glz::generic_json<glz::num_mode::u64, MapType> &value, int indent = -1) {
    using J = glz::generic_json<glz::num_mode::u64, MapType>;
    if (indent < 0) return json_detail::write_with<J, json_detail::CompactOpts>(value);
    switch (indent) {
        case 0: return json_detail::write_with<J, json_detail::PrettyOpts<0>>(value);
        case 1: return json_detail::write_with<J, json_detail::PrettyOpts<1>>(value);
        case 2: return json_detail::write_with<J, json_detail::PrettyOpts<2>>(value);
        case 3: return json_detail::write_with<J, json_detail::PrettyOpts<3>>(value);
        case 4: return json_detail::write_with<J, json_detail::PrettyOpts<4>>(value);
        default: return json_detail::write_with<J, json_detail::PrettyOpts<2>>(value);
    }
}

} // namespace music
