/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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
#pragma once

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/assert.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace mu::engraving {
struct EngravingObject;

struct SmallLinkList {
    static constexpr loia::usize inline_capacity = 8;

    using value_type = EngravingObject *;
    using iterator = EngravingObject **;
    using const_iterator = EngravingObject *const *;

    SmallLinkList() = default;
    SmallLinkList(const SmallLinkList &) = default;
    SmallLinkList &operator=(const SmallLinkList &) = default;

    inline SmallLinkList(SmallLinkList &&other) noexcept
        : inline_(other.inline_), overflow_(loia::move(other.overflow_)), size_(other.size_) {
        other.overflow_.clear();
        other.size_ = 0;
    }

    inline SmallLinkList &operator=(SmallLinkList &&other) noexcept {
        if (this == &other) {
            return *this;
        }
        inline_ = other.inline_;
        overflow_ = loia::move(other.overflow_);
        size_ = other.size_;
        other.overflow_.clear();
        other.size_ = 0;
        return *this;
    }

    template <typename It>
    SmallLinkList(It first, It last) {
        for (; first != last; ++first) {
            push_back(*first);
        }
    }

    inline void push_back(EngravingObject *item) {
        if (!overflow_.empty()) {
            overflow_.push_back(item);
            size_ = overflow_.size();
            return;
        }
        if (size_ < inline_capacity) {
            inline_[size_++] = item;
            return;
        }
        overflow_.reserve(inline_capacity * 2);
        overflow_.assign(inline_.begin(), inline_.end());
        overflow_.push_back(item);
        size_ = overflow_.size();
    }

    inline EngravingObject **data() noexcept { return overflow_.empty() ? inline_.data() : overflow_.data(); }

    inline EngravingObject *const *data() const noexcept { return overflow_.empty() ? inline_.data() : overflow_.data(); }

    inline iterator begin() noexcept { return data(); }

    inline iterator end() noexcept { return data() + size_; }

    inline const_iterator begin() const noexcept { return data(); }

    inline const_iterator end() const noexcept { return data() + size_; }

    inline const_iterator cbegin() const noexcept { return begin(); }

    inline const_iterator cend() const noexcept { return end(); }

    inline loia::usize size() const noexcept { return size_; }

    inline bool empty() const noexcept { return size_ == 0; }

    inline EngravingObject *&front() noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[0];
    }

    inline EngravingObject *front() const noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[0];
    }

    inline EngravingObject *&back() noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[size_ - 1];
    }

    inline EngravingObject *back() const noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[size_ - 1];
    }

    inline EngravingObject *&operator[](loia::usize index) noexcept {
        LOIA_DEBUG_ASSERT(index < size_);
        return data()[index];
    }

    inline EngravingObject *operator[](loia::usize index) const noexcept {
        LOIA_DEBUG_ASSERT(index < size_);
        return data()[index];
    }

    inline const_iterator find(const EngravingObject *item) const noexcept { return loia::find(begin(), end(), item); }

    inline bool contains(const EngravingObject *item) const noexcept { return find(item) != end(); }

private:
    loia::Array<EngravingObject *, inline_capacity> inline_{};
    loia::Vec<EngravingObject *> overflow_;
    loia::usize size_ = 0;
};
} // namespace mu::engraving
