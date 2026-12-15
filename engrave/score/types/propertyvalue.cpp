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

bool PropertyValue::is_valid() const noexcept { return type_ != PType::UNDEFINED; }

PType PropertyValue::type() const noexcept { return type_; }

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
    if (v.type_ == PType::UNDEFINED || type_ == PType::UNDEFINED) {
        return v.type_ == type_;
    }

    // Numbers compare by value across their representations: a styled default stored as
    // int equals the enum, bool or size_t the property returns, and a real equals a Spatium.
    if (v.type_ == PType::BOOL || type_ == PType::BOOL) {
        const auto lhs = integral();
        const auto rhs = v.integral();
        return lhs && rhs && (*lhs != 0) == (*rhs != 0);
    }

    if (v.type_ == PType::INT || type_ == PType::INT) {
        const auto lhs = integral();
        const auto rhs = v.integral();
        return lhs && rhs && *lhs == *rhs;
    }

    if (v.type_ == PType::SPATIUM || type_ == PType::SPATIUM) {
        const auto lhs = real();
        const auto rhs = v.real();
        return lhs && rhs && engrave::base::real_is_equal(*lhs, *rhs);
    }

    // Fractions compare by identity, so 1/2 and 2/4 differ.
    if (v.type_ == PType::FRACTION) {
        LOIA_DEBUG_ASSERT(type_ == PType::FRACTION);
        return v.value<Fraction>().identical(value<Fraction>());
    }

    if (v.type_ == PType::REAL) {
        LOIA_DEBUG_ASSERT(type_ == PType::REAL);
        return engrave::base::real_is_equal(v.value<double>(), value<double>());
    }

    if (v.type_ != type_ || v.data_.index() != data_.index()) {
        return false;
    }
    return data_.visit([&](const auto &lhs) noexcept {
        using T = loia::remove_cvref_t<decltype(lhs)>;
        return lhs == loia::get<T>(v.data_);
    });
}
