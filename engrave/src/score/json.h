// SPDX-License-Identifier: GPL-3.0-only
// The engine's JSON DOM and text serialization.
#pragma once

#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

#include <loia/expected.h>
#include <loia/json.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>

namespace music {
// Inline sub-namespace isolates engine-internal JSON helpers from host
// music::host_json helpers at the ABI/ODR level (both alias loia::Json).
inline namespace engine_json {

using Json = loia::Json;
using JsonRef = loia::JsonRef;
using JsonArray = loia::JsonArray;
using JsonObject = loia::JsonObject;

[[nodiscard]] inline Json make_array() noexcept { return Json::array(); }

// Insertion-ordered object (semantic dump and harness evidence).
[[nodiscard]] inline Json make_object() noexcept { return Json::object(); }

// Lexicographically sorted object (metadata and positions).
[[nodiscard]] inline Json make_sorted_object() noexcept { return Json::sorted_object(); }

[[nodiscard]] inline Json json_obj(std::initializer_list<loia::Pair<loia::StrView, Json>> entries) {
    if (entries.size() == 0) return Json::object();
    loia::JsonObject obj = loia::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.insert_or_assign(key, value);
    }
    return Json(loia::move(obj));
}

[[nodiscard]] inline Json sorted_json_obj(std::initializer_list<loia::Pair<loia::StrView, Json>> entries) {
    if (entries.size() == 0) return Json::sorted_object();
    loia::JsonObject obj = loia::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.push_back(loia::String(key), value);
    }
    obj.sort_keys();
    return Json(loia::move(obj));
}

template <class... V>
[[nodiscard]] inline Json json_array_of(V &&...values) {
    if constexpr (sizeof...(V) == 0) {
        return Json::array();
    } else {
        loia::JsonArray arr;
        arr.reserve(sizeof...(V));
        (arr.push_back(Json(loia::forward<V>(values))), ...);
        return Json(loia::move(arr));
    }
}

template <class V>
inline void array_push(Json &array, V &&value) {
    if (loia::JsonArray *arr = array.try_array()) {
        arr->push_back(Json(loia::forward<V>(value)));
        return;
    }
    throw std::runtime_error("array_push: value is not an array");
}

inline void erase_key(Json &object, loia::StrView key) {
    if (loia::JsonObject *obj = object.try_object()) obj->erase(key);
}

[[nodiscard]] inline Json &json_at(Json &object, loia::StrView key) {
    if (Json *found = object.find(key)) return *found;
    throw std::out_of_range("json_at: key not found");
}

[[nodiscard]] inline const Json &json_at(const Json &object, loia::StrView key) {
    if (const Json *found = object.find(key)) return *found;
    throw std::out_of_range("json_at: key not found");
}

[[nodiscard]] inline const Json &json_at(JsonRef object, loia::StrView key) {
    if (const Json *found = object.find(key)) return *found;
    throw std::out_of_range("json_at: key not found");
}

template <class T>
[[nodiscard]] inline T json_as(JsonRef value) {
    if constexpr (loia::SameAs<T, bool>) {
        if (const auto v = value.try_bool(); v.has_value()) return *v;
        throw std::runtime_error("json_as<bool>: value is not a boolean");
    } else if constexpr (loia::SameAs<T, loia::StrView>) {
        if (const auto v = value.try_str()) return *v;
        throw std::runtime_error("json_as<StrView>: value is not a string");
    } else if constexpr (loia::SameAs<T, loia::String>) {
        if (const auto *v = value.try_string()) return *v;
        throw std::runtime_error("json_as<String>: value is not a string");
    } else if constexpr (loia::SameAs<T, std::string>) {
        if (const auto v = value.try_str()) return std::string(v->data(), v->size());
        throw std::runtime_error("json_as<std::string>: value is not a string");
    } else if constexpr (loia::SameAs<T, std::string_view>) {
        if (const auto v = value.try_str()) return std::string_view(v->data(), v->size());
        throw std::runtime_error("json_as<std::string_view>: value is not a string");
    } else if constexpr (loia::FloatingPoint<T>) {
        if (const auto v = value.try_f64()) return static_cast<T>(*v);
        throw std::runtime_error("json_as<float>: value is not a number");
    } else if constexpr (loia::Integral<T>) {
        if (const auto v = value.try_int<T>()) return *v;
        throw std::runtime_error("json_as<int>: value is not a representable integer");
    } else {
        static_assert(!loia::SameAs<T, T>, "unsupported json_as<T> target type");
    }
}

template <class T>
[[nodiscard]] inline T json_as(const Json &value) {
    return json_as<T>(value.ref());
}

template <class T>
[[nodiscard]] inline T json_value(JsonRef object, loia::StrView key, T fallback) {
    const Json *found = object.find(key);
    if (!found) return fallback;
    if constexpr (loia::SameAs<T, Json>) {
        return *found;
    } else {
        return json_as<T>(*found);
    }
}

template <class T>
[[nodiscard]] inline T json_value(const Json &object, loia::StrView key, T fallback) {
    return json_value<T>(object.ref(), key, loia::move(fallback));
}

// Object merge in source order: existing keys keep their position, new keys are appended.
inline void merge_object(loia::JsonObject &target, const loia::JsonObject &source) {
    for (const auto &[key, value] : source) {
        target.set(key.view(), value);
    }
}

inline void merge_object(Json &target, const Json &source) {
    auto *dst = target.try_object();
    const auto *src = source.try_object();
    if (!dst || !src) return;
    merge_object(*dst, *src);
}

[[nodiscard]] inline loia::Expected<Json, loia::JsonError> parse_json_expected(loia::StrView text, bool sorted_objects = false) {
    return loia::parse_json(text, {.sort_keys = sorted_objects});
}

[[nodiscard]] inline loia::Optional<Json> parse_json(loia::StrView text) {
    auto parsed = loia::parse_json(text);
    if (!parsed) return loia::nullopt;
    return loia::Optional<Json>(loia::move(*parsed));
}

[[nodiscard]] inline loia::Optional<Json> parse_sorted_json(loia::StrView text) {
    auto parsed = loia::parse_json(text, {.sort_keys = true});
    if (!parsed) return loia::nullopt;
    return loia::Optional<Json>(loia::move(*parsed));
}

// Deep equality; insertion-ordered objects compare members in position, while
// two sorted objects have already ordered their keys so pairwise equality matches.
[[nodiscard]] inline bool json_equal(const Json &left, const Json &right) noexcept { return loia::json_equal(left, right, true); }

[[nodiscard]] inline std::string dump_json(const Json &value, int indent = -1) {
    const loia::String text = loia::dump_json(value, {.indent = indent});
    return std::string(text.data(), text.size());
}

[[nodiscard]] inline std::string dump_sorted_json(const Json &value, int indent = -1) {
    const loia::String text = loia::dump_json(value, {.indent = indent, .sort_keys = true});
    return std::string(text.data(), text.size());
}

} // namespace engine_json
} // namespace music
