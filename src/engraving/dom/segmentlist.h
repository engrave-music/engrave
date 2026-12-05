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

#pragma once

#include <loia/vec.h>

#include "segment.h"

namespace mu::engraving {
struct Segment;

struct SegmentKey {
    Fraction rtick;
    SegmentType type = SegmentType::INVALID;
};

struct SegmentList {
    explicit SegmentList(Measure *owner = nullptr) : owner_(owner) {}

    void set_source_owner(Measure *owner);

    void clear();
    loia::Vec<Segment *> take_all();
#ifndef NDEBUG
    void check();
#else
    void check() {}
#endif
    SegmentList clone() const;

    int size() const { return static_cast<int>(items_.size()); }

    bool empty() const noexcept { return items_.empty(); }

    const loia::Vec<Segment *> &items() const noexcept { return items_; }

    const loia::Vec<SegmentKey> &keys() const noexcept { return keys_; }

    Segment *at(int index) const;

    Segment *first() const { return items_.empty() ? nullptr : items_.front(); }

    Segment *first_active() const;
    Segment *first(SegmentType) const;
    Segment *first(ElementFlag) const;

    Segment *last() const { return items_.empty() ? nullptr : items_.back(); }

    Segment *last(ElementFlag) const;
    Segment *last(SegmentType) const;
    Segment *first_cr_segment() const;
    void remove(Segment *);
    void push_back(Segment *);
    void push_front(Segment *);
    void insert(Segment *e, Segment *el); // insert e before el

    void sync_rtick(uint32_t idx, const Segment *s, const Fraction &rtick) noexcept;
    void sync_type(uint32_t idx, const Segment *s, SegmentType type) noexcept;

    struct Iterator {
    private:
        Segment *const *p_;
    public:
        explicit Iterator(Segment *const *p) noexcept : p_(p) {}

        Iterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        Iterator operator++(int) noexcept {
            Iterator i = *this;
            ++p_;
            return i;
        }

        bool operator==(const Iterator &i) const noexcept { return p_ == i.p_; }

        bool operator!=(const Iterator &i) const noexcept { return p_ != i.p_; }

        Segment &operator*() const noexcept { return **p_; }

        Segment *operator->() const noexcept { return *p_; }
    };

    struct ConstIterator {
    private:
        Segment *const *p_;
    public:
        explicit ConstIterator(Segment *const *p) noexcept : p_(p) {}

        ConstIterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        ConstIterator operator++(int) noexcept {
            ConstIterator i = *this;
            ++p_;
            return i;
        }

        bool operator==(const ConstIterator &i) const noexcept { return p_ == i.p_; }

        bool operator!=(const ConstIterator &i) const noexcept { return p_ != i.p_; }

        const Segment &operator*() const noexcept { return **p_; }

        const Segment *operator->() const noexcept { return *p_; }
    };

    Iterator begin() noexcept { return Iterator(items_.data()); }

    Iterator end() noexcept { return Iterator(items_.data() + items_.size()); }

    ConstIterator begin() const noexcept { return ConstIterator(items_.data()); }

    ConstIterator end() const noexcept { return ConstIterator(items_.data() + items_.size()); }

private:
    void invalidate_owner();
    void reindex_from(size_t start_idx) noexcept;

    Measure *owner_ = nullptr;
    loia::Vec<Segment *> items_;
    loia::Vec<SegmentKey> keys_;
};
} // namespace mu::engraving
