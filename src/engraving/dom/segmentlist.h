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

#include <loia/types.h>
#include <loia/vec.h>

#include "segment.h"

namespace mu::engraving {
struct Segment;

struct SegmentKey {
    Fraction rtick;
    SegmentType type = SegmentType::INVALID;
};

struct SegmentList {
    explicit SegmentList(Measure *owner = nullptr);

    void set_source_owner(Measure *owner);

    void set_score(Score *score) noexcept { score_ = score; }

    void clear_for_rollback() noexcept {
        owner_ = nullptr;
        score_ = nullptr;
        items_.clear();
        keys_.clear();
    }

    void set_owner_for_rollback(Measure *owner, Score *score) noexcept {
        owner_ = owner;
        score_ = score;
    }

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

    DomHandleRange<Segment> items() const noexcept { return DomHandleRange<Segment>(score_, items_.as_span()); }

    const loia::Vec<SegmentId> &item_ids() const noexcept { return items_; }

    const loia::Vec<SegmentKey> &keys() const noexcept { return keys_; }

    Segment *at(int index) const noexcept {
        if (index < 0 || static_cast<loia::usize>(index) >= items_.size()) {
            return nullptr;
        }
        return resolve_dom_handle(score_, items_[static_cast<loia::usize>(index)]);
    }

    Segment *first() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(score_, items_.front()); }

    Segment *first_active() const;
    Segment *first(SegmentType) const;
    Segment *first(ElementFlag) const;

    Segment *last() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(score_, items_.back()); }

    Segment *last(ElementFlag) const;
    Segment *last(SegmentType) const;
    Segment *first_cr_segment() const;
    void remove(Segment *);
    void push_back(Segment *);
    void push_front(Segment *);
    void insert(Segment *e, Segment *el); // insert e before el

    void sync_rtick(loia::u32 idx, const Segment *s, const Fraction &rtick) noexcept;
    void sync_type(loia::u32 idx, const Segment *s, SegmentType type) noexcept;

    struct Iterator {
    private:
        const Score *score_ = nullptr;
        const SegmentId *p_ = nullptr;
    public:
        constexpr Iterator() noexcept = default;

        constexpr Iterator(const Score *score, const SegmentId *p) noexcept : score_(score), p_(p) {}

        constexpr Iterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator i = *this;
            ++p_;
            return i;
        }

        constexpr bool operator==(const Iterator &i) const noexcept { return p_ == i.p_; }

        constexpr bool operator!=(const Iterator &i) const noexcept { return p_ != i.p_; }

        Segment &operator*() const noexcept;
        Segment *operator->() const noexcept;
    };

    struct ConstIterator {
    private:
        const Score *score_ = nullptr;
        const SegmentId *p_ = nullptr;
    public:
        constexpr ConstIterator() noexcept = default;

        constexpr ConstIterator(const Score *score, const SegmentId *p) noexcept : score_(score), p_(p) {}

        constexpr ConstIterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        constexpr ConstIterator operator++(int) noexcept {
            ConstIterator i = *this;
            ++p_;
            return i;
        }

        constexpr bool operator==(const ConstIterator &i) const noexcept { return p_ == i.p_; }

        constexpr bool operator!=(const ConstIterator &i) const noexcept { return p_ != i.p_; }

        const Segment &operator*() const noexcept;
        const Segment *operator->() const noexcept;
    };

    Iterator begin() noexcept { return Iterator(score_, items_.data()); }

    Iterator end() noexcept { return Iterator(score_, items_.data() + items_.size()); }

    ConstIterator begin() const noexcept { return ConstIterator(score_, items_.data()); }

    ConstIterator end() const noexcept { return ConstIterator(score_, items_.data() + items_.size()); }

private:
    void invalidate_owner();
    void reindex_from(loia::usize start_idx) noexcept;

    Measure *owner_ = nullptr;
    Score *score_ = nullptr;
    loia::Vec<SegmentId> items_;
    loia::Vec<SegmentKey> keys_;
};
} // namespace mu::engraving
