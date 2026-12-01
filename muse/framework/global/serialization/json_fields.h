/*
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <cmath>
#include <limits>
#include <optional>
#include <string>

#include <base/json.h>
#include <base/str_view.h>
#include <base/string.h>

#include "types/bytearray.h"

namespace muse::json {

inline base::StrView text(const ByteArray &bytes) noexcept { return {bytes.const_char(), bytes.size()}; }

// These formats accept partial settings. A missing member and a value of the
// wrong type usually share a fallback, although some callers need presence.
inline const base::Json *find(const base::Json &value, base::StrView key) noexcept { return value.find(key); }

inline const base::Json &member(const base::Json &value, base::StrView key) noexcept {
    if (const base::Json *found = value.find(key)) return *found;
    static const base::Json k_null;
    return k_null;
}

inline const base::JsonObject &object(const base::Json &value) noexcept {
    if (value.is_object()) return value.as_object();
    static const base::JsonObject k_empty;
    return k_empty;
}

inline const base::JsonArray &array(const base::Json &value) noexcept {
    if (value.is_array()) return value.as_array();
    static const base::JsonArray k_empty;
    return k_empty;
}

inline base::StrView string_view(const base::Json &value) noexcept { return value.str_or(); }

inline std::string std_string(const base::Json &value) {
    const auto sv = value.str_or();
    return std::string(sv.data(), sv.size());
}

inline double number(const base::Json &value, double fallback = 0.0) noexcept { return value.f64_or(fallback); }

inline std::optional<int> rounded_int(const base::Json &value) {
    if (!value.is_number()) return std::nullopt;
    const double rounded = std::round(value.as_f64());
    if (rounded >= std::numeric_limits<int>::min() && rounded <= std::numeric_limits<int>::max()) {
        return static_cast<int>(rounded);
    }
    return std::nullopt;
}

inline constexpr base::JsonWriteOptions k_pretty_archive_opts{
    .indent = 2,
    .escape_slash = true,
    .escape_del = true,
    .repair_invalid_utf8 = true,
};

inline ByteArray serialized_bytes(base::String text) {
    text.push_back('\n');
    return ByteArray(text.data(), text.size());
}

} // namespace muse::json
