// SPDX-License-Identifier: GPL-3.0-only
// The engine's JSON DOM and text serialization.
#pragma once

#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

#include <base/expected.h>
#include <base/json.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>

namespace music {
// Inline sub-namespace isolates engine-internal JSON helpers from host
// music::host_json helpers at the ABI/ODR level (both alias base::Json).
inline namespace engine_json {

using Json = base::Json;

template <class J = Json>
[[nodiscard]] inline J make_array() noexcept {
    return J::array();
}

// Insertion-ordered object (semantic dump and harness evidence).
template <class J = Json>
[[nodiscard]] inline J make_object() noexcept {
    return J::object();
}

// Lexicographically sorted object (metadata and positions).
template <class J = Json>
[[nodiscard]] inline J make_sorted_object() noexcept {
    return J::sorted_object();
}

[[nodiscard]] inline Json json_obj(std::initializer_list<base::Pair<base::StrView, Json>> entries) {
    if (entries.size() == 0) return Json::object();
    base::JsonObject obj = base::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.insert_or_assign(key, value);
    }
    return Json(base::move(obj));
}

[[nodiscard]] inline Json sorted_json_obj(std::initializer_list<base::Pair<base::StrView, Json>> entries) {
    if (entries.size() == 0) return Json::sorted_object();
    base::JsonObject obj = base::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.push_back(base::String(key), value);
    }
    obj.sort_keys();
    return Json(base::move(obj));
}

template <class J = Json, class... V>
[[nodiscard]] inline J json_array_of(V &&...values) {
    if constexpr (sizeof...(V) == 0) {
        return J::array();
    } else {
        base::JsonArray arr;
        arr.reserve(sizeof...(V));
        (arr.push_back(J(base::forward<V>(values))), ...);
        return J(base::move(arr));
    }
}

template <class V>
inline void array_push(Json &array, V &&value) {
    array.push_back(Json(base::forward<V>(value)));
}

inline void erase_key(Json &object, base::StrView key) {
    if (object.is_object()) object.as_object().erase(key);
}

[[nodiscard]] inline Json &json_at(Json &object, base::StrView key) {
    if (Json *found = object.find(key)) return *found;
    throw std::out_of_range("json_at: key not found");
}

[[nodiscard]] inline const Json &json_at(const Json &object, base::StrView key) {
    if (const Json *found = object.find(key)) return *found;
    throw std::out_of_range("json_at: key not found");
}

template <class T>
[[nodiscard]] inline T json_as(const Json &value) {
    if constexpr (base::SameAs<T, bool>) {
        if (!value.is_bool()) throw std::runtime_error("json_as<bool>: value is not a boolean");
        return value.as_bool();
    } else if constexpr (base::SameAs<T, base::StrView>) {
        if (!value.is_string()) throw std::runtime_error("json_as<StrView>: value is not a string");
        return value.as_str();
    } else if constexpr (base::SameAs<T, base::String>) {
        if (!value.is_string()) throw std::runtime_error("json_as<String>: value is not a string");
        return value.as_string();
    } else if constexpr (base::SameAs<T, std::string>) {
        if (!value.is_string()) throw std::runtime_error("json_as<std::string>: value is not a string");
        const base::StrView sv = value.as_str();
        return std::string(sv.data(), sv.size());
    } else if constexpr (base::SameAs<T, std::string_view>) {
        if (!value.is_string()) throw std::runtime_error("json_as<std::string_view>: value is not a string");
        const base::StrView sv = value.as_str();
        return std::string_view(sv.data(), sv.size());
    } else if constexpr (base::FloatingPoint<T>) {
        if (!value.is_number()) throw std::runtime_error("json_as<float>: value is not a number");
        return static_cast<T>(value.as_f64());
    } else if constexpr (base::Integral<T>) {
        if (!value.is_number()) throw std::runtime_error("json_as<int>: value is not a number");
        if (value.is_int()) return static_cast<T>(value.as_i64());
        if (value.is_uint()) return static_cast<T>(value.as_u64());
        return static_cast<T>(value.as_f64());
    } else {
        static_assert(!base::SameAs<T, T>, "unsupported json_as<T> target type");
    }
}

template <class T>
[[nodiscard]] inline T json_value(const Json &object, base::StrView key, T fallback) {
    const Json *found = object.find(key);
    if (!found) return fallback;
    if constexpr (base::SameAs<T, Json>) {
        return *found;
    } else {
        return json_as<T>(*found);
    }
}

// Object merge in source order: existing keys keep their position, new keys are appended.
inline void merge_object(Json &target, const Json &source) {
    if (!source.is_object()) return;
    for (const auto &[key, value] : source.as_object()) {
        target[key.view()] = value;
    }
}

[[nodiscard]] inline base::Expected<Json, base::JsonError> parse_json_expected(base::StrView text, bool sorted_objects = false) {
    return base::parse_json(text, {.sort_keys = sorted_objects});
}

[[nodiscard]] inline base::Optional<Json> parse_json(base::StrView text) {
    auto parsed = base::parse_json(text);
    if (!parsed) return base::nullopt;
    return base::Optional<Json>(base::move(*parsed));
}

[[nodiscard]] inline base::Optional<Json> parse_sorted_json(base::StrView text) {
    auto parsed = base::parse_json(text, {.sort_keys = true});
    if (!parsed) return base::nullopt;
    return base::Optional<Json>(base::move(*parsed));
}

// Deep equality; insertion-ordered objects compare members in position, while
// two sorted objects have already ordered their keys so pairwise equality matches.
[[nodiscard]] inline bool json_equal(const Json &left, const Json &right) noexcept { return base::json_equal(left, right, true); }

[[nodiscard]] inline std::string dump_json(const Json &value, int indent = -1) {
    const base::String text = base::dump_json(value, {.indent = indent});
    return std::string(text.data(), text.size());
}

[[nodiscard]] inline std::string dump_sorted_json(const Json &value, int indent = -1) {
    const base::String text = base::dump_json(value, {.indent = indent, .sort_keys = true});
    return std::string(text.data(), text.size());
}

} // namespace engine_json
} // namespace music
