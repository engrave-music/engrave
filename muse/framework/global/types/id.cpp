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

#include "id.h"

#include <loia/charconv.h>
#include <loia/fmt.h>

using namespace muse;

ID::ID(loia::StrView id) {
    if (!id.empty()) {
        if (const auto parsed = loia::from_chars<loia::u64>(id)) {
            id_ = *parsed;
        }
    }
}

bool ID::is_valid() const { return id_ != 0; }

ID &ID::operator+=(const ID &id) {
    id_ += id.id_;
    return *this;
}

ID ID::operator+(const ID &id) const { return ID(id_ + id.id_); }

ID ID::operator^(const ID &id) const { return ID(id_ ^ id.id_); }

bool ID::operator==(const ID &id) const noexcept { return id_ == id.id_; }

bool ID::operator==(loia::u64 id) const noexcept { return id_ == id; }

bool ID::operator!=(const ID &id) const noexcept { return id_ != id.id_; }

bool ID::operator<(const ID &id) const noexcept { return id_ < id.id_; }

bool ID::operator>(const ID &id) const noexcept { return id_ > id.id_; }

loia::u64 ID::to_uint64() const { return id_; }

loia::String ID::to_string() const { return loia::format("{}", id_); }
