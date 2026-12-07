// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/json.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/optional.h>

namespace muse::json {

inline constexpr loia::JsonWriteOptions k_pretty_archive_opts{
    .indent = 2,
    .escape_slash = true,
    .escape_del = true,
    .repair_invalid_utf8 = true,
};

[[nodiscard]] inline loia::Optional<int> rounded_int(loia::JsonRef value) {
    const auto number = value.try_f64();
    if (!number) return loia::nullopt;
    const double rounded = loia::round(*number);
    if (rounded >= loia::min_value<int>() && rounded <= loia::max_value<int>()) {
        return static_cast<int>(rounded);
    }
    return loia::nullopt;
}

} // namespace muse::json
