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

#include "segmentlist.h"

#include <loia/utility.h>

#include "global/types/text_ops.h"
#include "log.h"
#include "measure.h"
#include "score.h"
#include "segment.h"

using namespace mu;

namespace mu::engraving {
void SegmentList::invalidate_owner() {
    if (owner_) {
        owner_->mutldata()->rendered.clear();
        owner_->mutldata()->segment_output_invalid = true;
        owner_->mutldata()->set_need_layout(true);
        owner_->score()->invalidate_layout(owner_->tick(), owner_->end_tick());
    }
}

void SegmentList::reindex_from(size_t start_idx) noexcept {
    for (size_t i = start_idx; i < items_.size(); ++i) {
        items_[i]->seg_index_ = static_cast<uint32_t>(i);
    }
}

void SegmentList::clear() {
    invalidate_owner();

    if (owner_) source_collection_cleared(*owner_, SourceCollection::SEGMENTS);
    for (Segment *s : items_) {
        s->seg_index_ = Segment::invalid_seg_index;
    }
    items_.clear();
    keys_.clear();
}

loia::Vec<Segment *> SegmentList::take_all() {
    for (Segment *s : items_) {
        s->seg_index_ = Segment::invalid_seg_index;
    }
    keys_.clear();
    loia::Vec<Segment *> taken = loia::move(items_);
    items_.clear();
    return taken;
}

void SegmentList::set_source_owner(Measure *owner) {
    owner_ = owner;
    if (owner_) {
        for (Segment *s : items_) {
            if (s->ownership_parent() != owner_) {
                s->set_ownership_parent(owner_);
            }
            source_child_added(*owner_, s);
        }
    }
}

SegmentList SegmentList::clone() const {
    SegmentList dl;
    dl.items_.reserve(items_.size());
    dl.keys_.reserve(keys_.size());
    for (Segment *s : items_) {
        Segment *ns = s->clone();
        dl.push_back(ns);
    }
    dl.check();
    return dl;
}

Segment *SegmentList::at(int index) const {
    if (index < 0 || static_cast<size_t>(index) >= items_.size()) {
        return nullptr;
    }
    return items_[static_cast<size_t>(index)];
}

Segment *SegmentList::first_active() const {
    const size_t n = keys_.size();
    for (size_t i = 0; i < n; ++i) {
        if (keys_[i].type != SegmentType::TIME_TICK && items_[i]->visible()) {
            return items_[i];
        }
    }
    return nullptr;
}

void SegmentList::sync_rtick(uint32_t idx, const Segment *s, const Fraction &rtick) noexcept {
    if (idx < items_.size() && items_[idx] == s) {
        keys_[idx].rtick = rtick;
    }
}

void SegmentList::sync_type(uint32_t idx, const Segment *s, SegmentType type) noexcept {
    if (idx < items_.size() && items_[idx] == s) {
        keys_[idx].type = type;
    }
}

#ifndef NDEBUG
void SegmentList::check() {
    assert(items_.size() == keys_.size());
    const size_t n = items_.size();
    for (size_t i = 0; i < n; ++i) {
        Segment *s = items_[i];
        assert(s != nullptr);
        assert(s->seg_index_ == i);
        assert(keys_[i].rtick.identical(s->rtick()));
        assert(keys_[i].type == s->segment_type());
        switch (s->segment_type()) {
            case SegmentType::INVALID:
            case SegmentType::BEGIN_BAR_LINE:
            case SegmentType::HEADER_CLEF:
            case SegmentType::CLEF:
            case SegmentType::KEY_SIG:
            case SegmentType::AMBITUS:
            case SegmentType::TIME_SIG:
            case SegmentType::START_REPEAT_BAR_LINE:
            case SegmentType::BAR_LINE:
            case SegmentType::CHORD_REST:
            case SegmentType::BREATH:
            case SegmentType::CLEF_REPEAT_ANNOUNCE:
            case SegmentType::TIME_SIG_REPEAT_ANNOUNCE:
            case SegmentType::KEY_SIG_REPEAT_ANNOUNCE:
            case SegmentType::CLEF_START_REPEAT_ANNOUNCE:
            case SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE:
            case SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE:
            case SegmentType::END_BAR_LINE:
            case SegmentType::TIME_SIG_ANNOUNCE:
            case SegmentType::KEY_SIG_ANNOUNCE:
            case SegmentType::TIME_TICK: break;
            default: ASSERT_X(muse::text_ops::arg("SegmentList::check: invalid segment type: %1", int(s->segment_type()))); break;
        }
        for (size_t j = i + 1; j < n; ++j) {
            if (s == items_[j]) {
                ASSERT_X("SegmentList::check: segment twice in list");
            }
        }
    }
}
#endif

void SegmentList::insert(Segment *e, Segment *el) {
    if (!el) {
        push_back(e);
        return;
    }
    assert(e && e->seg_index_ == Segment::invalid_seg_index);
    assert(el->seg_index_ < items_.size() && items_[el->seg_index_] == el);
    invalidate_owner();

    const size_t idx = el->seg_index_;
    items_.insert(items_.begin() + idx, e);
    keys_.insert(keys_.begin() + idx, SegmentKey{e->rtick(), e->segment_type()});
    reindex_from(idx);
    if (owner_) source_child_added(*owner_, e);
    check();
}

void SegmentList::remove(Segment *e) {
    invalidate_owner();
    if (owner_) source_child_removed(*owner_, e);
    check();
    assert(e && e->seg_index_ < items_.size() && items_[e->seg_index_] == e);
    if (!e || e->seg_index_ >= items_.size() || items_[e->seg_index_] != e) {
        return;
    }
    const size_t idx = e->seg_index_;
    e->seg_index_ = Segment::invalid_seg_index;
    items_.erase(items_.begin() + idx);
    keys_.erase(keys_.begin() + idx);
    reindex_from(idx);
}

void SegmentList::push_back(Segment *e) {
    assert(e && e->seg_index_ == Segment::invalid_seg_index);
    invalidate_owner();

    const uint32_t idx = static_cast<uint32_t>(items_.size());
    items_.push_back(e);
    keys_.push_back(SegmentKey{e->rtick(), e->segment_type()});
    e->seg_index_ = idx;
    if (owner_) source_child_added(*owner_, e);
    check();
}

void SegmentList::push_front(Segment *e) {
    assert(e && e->seg_index_ == Segment::invalid_seg_index);
    invalidate_owner();

    items_.insert(items_.begin(), e);
    keys_.insert(keys_.begin(), SegmentKey{e->rtick(), e->segment_type()});
    reindex_from(0);
    if (owner_) source_child_added(*owner_, e);
    check();
}

Segment *SegmentList::first_cr_segment() const { return first(SegmentType::CHORD_REST); }

Segment *SegmentList::first(SegmentType types) const {
    const size_t n = keys_.size();
    for (size_t i = 0; i < n; ++i) {
        if (keys_[i].type & types) {
            return items_[i];
        }
    }
    return nullptr;
}

Segment *SegmentList::first(ElementFlag flags) const {
    for (Segment *s : items_) {
        if (s->flag(flags)) {
            return s;
        }
    }
    return nullptr;
}

Segment *SegmentList::last(ElementFlag flags) const {
    for (size_t i = items_.size(); i-- > 0;) {
        if (items_[i]->flag(flags)) {
            return items_[i];
        }
    }
    return nullptr;
}

Segment *SegmentList::last(SegmentType types) const {
    for (size_t i = keys_.size(); i-- > 0;) {
        if (keys_[i].type & types) {
            return items_[i];
        }
    }
    return nullptr;
}
} // namespace mu::engraving
