// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <limits>

#include <base/json.h>
#include <base/optional.h>

namespace muse::json {

inline constexpr base::JsonWriteOptions k_pretty_archive_opts{
    .indent = 2,
    .escape_slash = true,
    .escape_del = true,
    .repair_invalid_utf8 = true,
};

[[nodiscard]] inline base::Optional<int> rounded_int(base::JsonRef value) {
    const auto number = value.try_f64();
    if (!number) return base::nullopt;
    const double rounded = std::round(*number);
    if (rounded >= std::numeric_limits<int>::min() && rounded <= std::numeric_limits<int>::max()) {
        return static_cast<int>(rounded);
    }
    return base::nullopt;
}

} // namespace muse::json
