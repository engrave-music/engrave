module;
#include <loia/macros/assert.h>

module engrave.score.types.property;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

using namespace engrave::score;

PType PropertyValue::type() const noexcept { // Only enums share a variant alternative. Its payload carries their discriminator.
    return data_.visit(loia::Overloaded{
        [](const EnumValue &v) noexcept { return v.type; },
        [](const loia::Monostate &) noexcept { return PType::UNDEFINED; },
        [](const bool &) noexcept { return PType::BOOL; },
        [](const int &) noexcept { return PType::INT; },
        [](const loia::Vec<int> &) noexcept { return PType::INT_VEC; },
        [](const loia::usize &) noexcept { return PType::SIZE_T; },
        [](const double &) noexcept { return PType::REAL; },
        [](const loia::String &) noexcept { return PType::STRING; },
        [](const PointF &) noexcept { return PType::POINT; },
        [](const PairF &) noexcept { return PType::PAIR_REAL; },
        [](const SizeF &) noexcept { return PType::SIZE; },
        [](const PathValue &) noexcept { return PType::DRAW_PATH; },
        [](const ScaleF &) noexcept { return PType::SCALE; },
        [](const Spatium &) noexcept { return PType::SPATIUM; },
        [](const Color &) noexcept { return PType::COLOR; },
        [](const Align &) noexcept { return PType::ALIGN; },
        [](const Fraction &) noexcept { return PType::FRACTION; },
        [](const DurationTypeWithDots &) noexcept { return PType::DURATION_TYPE_WITH_DOTS; },
        [](const PitchValues &) noexcept { return PType::PITCH_VALUES; },
        [](const BeatsPerSecond &) noexcept { return PType::TEMPO; },
        [](const GroupNodes &) noexcept { return PType::GROUPS; },
        [](const OrnamentInterval &) noexcept { return PType::ORNAMENT_INTERVAL; },
    });
}

loia::Optional<loia::i64> PropertyValue::integral() const noexcept {
    if (const auto *v = loia::get_if<int>(&data_)) return *v;
    if (const auto *v = loia::get_if<bool>(&data_)) return *v ? 1 : 0;
    if (const auto *v = loia::get_if<loia::usize>(&data_)) return static_cast<loia::i64>(*v);
    if (const auto *v = loia::get_if<EnumValue>(&data_)) return v->value;
    return loia::nullopt;
}

loia::Optional<double> PropertyValue::real() const noexcept {
    if (const auto *v = loia::get_if<double>(&data_)) return *v;
    if (const auto *v = loia::get_if<Spatium>(&data_)) return v->val();
    return loia::nullopt;
}

bool PropertyValue::operator==(const PropertyValue &v) const noexcept {
    const PType lhs_type = type(), rhs_type = v.type();
    if (rhs_type == PType::UNDEFINED || lhs_type == PType::UNDEFINED) {
        return rhs_type == lhs_type;
    }

    // Numbers compare by value across their representations: a styled default stored as
    // int equals the enum, bool or size_t the property returns, and a real equals a Spatium.
    if (rhs_type == PType::BOOL || lhs_type == PType::BOOL) {
        const auto lhs = integral();
        const auto rhs = v.integral();
        return lhs && rhs && (*lhs != 0) == (*rhs != 0);
    }

    if (rhs_type == PType::INT || lhs_type == PType::INT) {
        const auto lhs = integral();
        const auto rhs = v.integral();
        return lhs && rhs && *lhs == *rhs;
    }

    if (rhs_type == PType::SPATIUM || lhs_type == PType::SPATIUM) {
        const auto lhs = real();
        const auto rhs = v.real();
        return lhs && rhs && engrave::base::real_is_equal(*lhs, *rhs);
    }

    // Fractions compare by identity, so 1/2 and 2/4 differ.
    if (rhs_type == PType::FRACTION) {
        LOIA_DEBUG_ASSERT(lhs_type == PType::FRACTION);
        return v.value<Fraction>().identical(value<Fraction>());
    }

    if (rhs_type == PType::REAL) {
        LOIA_DEBUG_ASSERT(lhs_type == PType::REAL);
        return engrave::base::real_is_equal(v.value<double>(), value<double>());
    }

    if (rhs_type != lhs_type || v.data_.index() != data_.index()) {
        return false;
    }
    return data_.visit([&](const auto &lhs) noexcept {
        using T = loia::remove_cvref_t<decltype(lhs)>;
        return lhs == loia::get<T>(v.data_);
    });
}
