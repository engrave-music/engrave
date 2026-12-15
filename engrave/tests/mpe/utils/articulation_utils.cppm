// SPDX-License-Identifier: GPL-3.0-only
export module engrave.mpe.test_utils;

import loia;
import engrave.mpe;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

export namespace engrave::base::mpe::tests {
template <class Curve>
bool curve_matches(loia::Span<const CurvePoint> actual, const Curve &expected) {
    return loia::equal(
        actual.begin(), actual.end(), expected.begin(), expected.end(),
        [](const CurvePoint &point, const auto &entry) noexcept { return point.at == entry.first && point.value == entry.second; });
}

inline ArrangementPattern create_arrangement_pattern(const duration_percentage_t duration_factor,
                                                     const duration_percentage_t timestamp_offset) {
    ArrangementPattern result;
    result.duration_factor_value = duration_factor;
    result.timestamp_offset_value = timestamp_offset;
    return result;
}

inline PitchPattern create_simple_pitch_pattern(const pitch_level_t increment_diff = 0) {
    PitchPattern result;

    for (loia::usize i = 0; i < ArticulationMap::expected_size; ++i) {
        result.pitch_offset_map.insert_or_assign(static_cast<int>(i) * ::engrave::base::mpe::ten_percent,
                                                 static_cast<int>(i) * increment_diff);
    }

    return result;
}

inline ExpressionPattern create_simple_expression_pattern(const dynamic_level_t amplitude_level) {
    ExpressionPattern result;

    double amplitude_sqrt = loia::sqrt(amplitude_level);

    for (loia::usize i = 0; i < ArticulationMap::expected_size; ++i) {
        duration_percentage_t current_pos = static_cast<int>(i) * ::engrave::base::mpe::ten_percent;
        dynamic_level_t value =
            amplitude_level -
            static_cast<dynamic_level_t>(loia::pow(
                (2 * (amplitude_sqrt / static_cast<float>(::engrave::base::mpe::hundred_percent)) * current_pos) - amplitude_sqrt, 2));

        result.dynamic_offset_map.insert_or_assign(current_pos, value);
    }

    return result;
}
} // namespace engrave::base::mpe::tests
