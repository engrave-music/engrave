module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_segmentlist;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :score;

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

namespace engrave::score {
SegmentList::SegmentList(Measure *owner) : owner_(owner), score_(owner ? owner->score() : nullptr) {}

Segment &SegmentList::Iterator::operator*() const noexcept { return *resolve_dom_handle(score_, *p_); }

Segment *SegmentList::Iterator::operator->() const noexcept { return resolve_dom_handle(score_, *p_); }

const Segment &SegmentList::ConstIterator::operator*() const noexcept { return *resolve_dom_handle(score_, *p_); }

const Segment *SegmentList::ConstIterator::operator->() const noexcept { return resolve_dom_handle(score_, *p_); }

void SegmentList::invalidate_owner() {
    if (owner_) {
        owner_->mutldata()->rendered.clear();
        owner_->mutldata()->segment_output_invalid = true;
        owner_->mutldata()->set_need_layout(true);
        owner_->score()->invalidate_layout(owner_->tick(), owner_->end_tick());
    }
}

void SegmentList::reindex_from(loia::usize start_idx) noexcept {
    for (loia::usize i = start_idx; i < items_.size(); ++i) {
        if (Segment *s = resolve_dom_handle(score_, items_[i])) {
            s->seg_index_ = static_cast<loia::u32>(i);
        }
    }
}

void SegmentList::clear() {
    if (owner_) record_rhythm_write(*owner_);
    invalidate_owner();

    if (owner_) source_collection_cleared(*owner_, SourceCollection::SEGMENTS);
    for (SegmentId id : items_) {
        if (Segment *s = resolve_dom_handle(score_, id)) {
            s->seg_index_ = Segment::invalid_seg_index;
        }
    }
    items_.clear();
    keys_.clear();
}

loia::Vec<Segment *> SegmentList::take_all() {
    if (owner_) record_rhythm_write(*owner_);
    loia::Vec<Segment *> taken;
    taken.reserve(items_.size());
    for (SegmentId id : items_) {
        if (Segment *s = resolve_dom_handle(score_, id)) {
            s->seg_index_ = Segment::invalid_seg_index;
            taken.push_back(s);
        }
    }
    keys_.clear();
    items_.clear();
    return taken;
}

void SegmentList::set_source_owner(Measure *owner) {
    owner_ = owner;
    if (owner_) {
        score_ = owner_->score();
        for (SegmentId id : items_) {
            Segment *s = resolve_dom_handle(score_, id);
            if (!s) continue;
            if (s->ownership_parent() != owner_) {
                s->set_ownership_parent(owner_);
            }
            source_child_added(*owner_, s);
        }
    }
}

SegmentList SegmentList::clone() const {
    SegmentList dl;
    dl.score_ = score_;
    dl.items_.reserve(items_.size());
    dl.keys_.reserve(keys_.size());
    for (SegmentId id : items_) {
        Segment *s = resolve_dom_handle(score_, id);
        Segment *ns = s->clone();
        dl.push_back(ns);
    }
    dl.check();
    return dl;
}

Segment *SegmentList::first_active() const {
    const loia::usize n = keys_.size();
    for (loia::usize i = 0; i < n; ++i) {
        if (keys_[i].type != SegmentType::TIME_TICK) {
            Segment *s = resolve_dom_handle(score_, items_[i]);
            if (s && s->visible()) {
                return s;
            }
        }
    }
    return nullptr;
}

void SegmentList::sync_rtick(loia::u32 idx, const Segment *s, const Fraction &rtick) noexcept {
    if (s && idx < items_.size() && items_[idx] == EngravingObject::dom_handle(s)) {
        keys_[idx].rtick = rtick;
    }
}

void SegmentList::sync_type(loia::u32 idx, const Segment *s, SegmentType type) noexcept {
    if (s && idx < items_.size() && items_[idx] == EngravingObject::dom_handle(s)) {
        keys_[idx].type = type;
    }
}

#ifndef NDEBUG
void SegmentList::check() {
    LOIA_DEBUG_ASSERT(items_.size() == keys_.size());
    const loia::usize n = items_.size();
    for (loia::usize i = 0; i < n; ++i) {
        Segment *s = resolve_dom_handle(score_, items_[i]);
        LOIA_DEBUG_ASSERT(s != nullptr);
        LOIA_DEBUG_ASSERT(s->seg_index_ == i);
        LOIA_DEBUG_ASSERT(keys_[i].rtick.identical(s->rtick()));
        LOIA_DEBUG_ASSERT(keys_[i].type == s->segment_type());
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
            default: ASSERT_X(engrave::base::text_ops::arg("SegmentList::check: invalid segment type: %1", int(s->segment_type()))); break;
        }
        for (loia::usize j = i + 1; j < n; ++j) {
            if (items_[i] == items_[j]) {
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
    LOIA_DEBUG_ASSERT(e && !e->dom_id().is_null() && e->seg_index_ == Segment::invalid_seg_index);
    if (!score_) score_ = e->score();
    LOIA_DEBUG_ASSERT(el->seg_index_ < items_.size() && items_[el->seg_index_] == EngravingObject::dom_handle(el));
    invalidate_owner();

    const loia::usize idx = el->seg_index_;
    items_.insert(items_.begin() + idx, EngravingObject::dom_handle(e));
    keys_.insert(keys_.begin() + idx, SegmentKey{e->rtick(), e->segment_type()});
    reindex_from(idx);
    if (owner_) source_child_added(*owner_, e);
    check();
}

void SegmentList::remove(Segment *e) {
    invalidate_owner();
    if (owner_) source_child_removed(*owner_, e);
    check();
    const SegmentId target = EngravingObject::dom_handle(e);
    LOIA_DEBUG_ASSERT(e && e->seg_index_ < items_.size() && items_[e->seg_index_] == target);
    if (!e || e->seg_index_ >= items_.size() || items_[e->seg_index_] != target) {
        return;
    }
    const loia::usize idx = e->seg_index_;
    e->seg_index_ = Segment::invalid_seg_index;
    items_.erase(items_.begin() + idx);
    keys_.erase(keys_.begin() + idx);
    reindex_from(idx);
}

void SegmentList::push_back(Segment *e) {
    LOIA_DEBUG_ASSERT(e && !e->dom_id().is_null() && e->seg_index_ == Segment::invalid_seg_index);
    if (!score_) score_ = e->score();
    invalidate_owner();

    const loia::u32 idx = static_cast<loia::u32>(items_.size());
    items_.push_back(EngravingObject::dom_handle(e));
    keys_.push_back(SegmentKey{e->rtick(), e->segment_type()});
    e->seg_index_ = idx;
    if (owner_) source_child_added(*owner_, e);
    check();
}

void SegmentList::push_front(Segment *e) {
    LOIA_DEBUG_ASSERT(e && !e->dom_id().is_null() && e->seg_index_ == Segment::invalid_seg_index);
    if (!score_) score_ = e->score();
    invalidate_owner();

    items_.insert(items_.begin(), EngravingObject::dom_handle(e));
    keys_.insert(keys_.begin(), SegmentKey{e->rtick(), e->segment_type()});
    reindex_from(0);
    if (owner_) source_child_added(*owner_, e);
    check();
}

Segment *SegmentList::first_cr_segment() const { return first(SegmentType::CHORD_REST); }

Segment *SegmentList::first(SegmentType types) const {
    const loia::usize n = keys_.size();
    for (loia::usize i = 0; i < n; ++i) {
        if (keys_[i].type & types) {
            return resolve_dom_handle(score_, items_[i]);
        }
    }
    return nullptr;
}

Segment *SegmentList::first(ElementFlag flags) const {
    for (SegmentId id : items_) {
        Segment *s = resolve_dom_handle(score_, id);
        if (s && s->flag(flags)) {
            return s;
        }
    }
    return nullptr;
}

Segment *SegmentList::last(ElementFlag flags) const {
    for (loia::usize i = items_.size(); i-- > 0;) {
        Segment *s = resolve_dom_handle(score_, items_[i]);
        if (s && s->flag(flags)) {
            return s;
        }
    }
    return nullptr;
}

Segment *SegmentList::last(SegmentType types) const {
    for (loia::usize i = keys_.size(); i-- > 0;) {
        if (keys_[i].type & types) {
            return resolve_dom_handle(score_, items_[i]);
        }
    }
    return nullptr;
}
} // namespace engrave::score
