// SPDX-License-Identifier: GPL-3.0-only
// The engine's JSON DOM and text serialization.
#pragma once

#include <loia/expected.h>
#include <loia/json.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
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

[[nodiscard]] inline Json json_obj() noexcept { return Json::object(); }

[[nodiscard]] inline Json json_obj(loia::Span<const loia::Pair<loia::StrView, Json>> entries) {
    if (entries.empty()) return Json::object();
    loia::JsonObject obj = loia::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.insert_or_assign(key, value);
    }
    return Json(loia::move(obj));
}

template <loia::usize N>
[[nodiscard]] inline Json json_obj(const loia::Pair<loia::StrView, Json> (&entries)[N]) {
    return json_obj(loia::Span<const loia::Pair<loia::StrView, Json>>(entries, N));
}

[[nodiscard]] inline Json sorted_json_obj() noexcept { return Json::sorted_object(); }

[[nodiscard]] inline Json sorted_json_obj(loia::Span<const loia::Pair<loia::StrView, Json>> entries) {
    if (entries.empty()) return Json::sorted_object();
    loia::JsonObject obj = loia::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.push_back(loia::String(key), value);
    }
    obj.sort_keys();
    return Json(loia::move(obj));
}

template <loia::usize N>
[[nodiscard]] inline Json sorted_json_obj(const loia::Pair<loia::StrView, Json> (&entries)[N]) {
    return sorted_json_obj(loia::Span<const loia::Pair<loia::StrView, Json>>(entries, N));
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
inline bool array_push(Json &array, V &&value) {
    if (loia::JsonArray *arr = array.try_array()) {
        arr->push_back(Json(loia::forward<V>(value)));
        return true;
    }
    return false;
}

inline void erase_key(Json &object, loia::StrView key) {
    if (loia::JsonObject *obj = object.try_object()) obj->erase(key);
}

template <class T>
[[nodiscard]] inline T json_value(JsonRef object, loia::StrView key, T fallback) {
    const Json *found = object.find(key);
    if (!found) return fallback;
    if constexpr (loia::SameAs<T, Json>) {
        return *found;
    } else if constexpr (loia::SameAs<T, bool>) {
        return found->try_bool().value_or(fallback);
    } else if constexpr (loia::SameAs<T, loia::StrView>) {
        return found->try_str().value_or(fallback);
    } else if constexpr (loia::SameAs<T, loia::String>) {
        if (const auto *v = found->try_string()) return *v;
        return fallback;
    } else if constexpr (loia::FloatingPoint<T>) {
        if (const auto v = found->try_f64()) return static_cast<T>(*v);
        return fallback;
    } else if constexpr (loia::Integral<T>) {
        return found->try_int<T>().value_or(fallback);
    } else {
        static_assert(!loia::SameAs<T, T>, "unsupported json_value<T> target type");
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

[[nodiscard]] inline loia::String dump_json(const Json &value, int indent = -1) { return loia::dump_json(value, {.indent = indent}); }

[[nodiscard]] inline loia::String dump_sorted_json(const Json &value, int indent = -1) {
    return loia::dump_json(value, {.indent = indent, .sort_keys = true});
}

} // namespace engine_json
} // namespace music
