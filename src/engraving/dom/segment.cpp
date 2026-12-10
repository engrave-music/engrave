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

#include "segment.h"

#include <loia/algo.h>
#include <loia/bit.h>
#include <loia/btree.h>
#include <loia/limits.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "../editing/editspanner.h"
#include "accidental.h"
#include "barline.h"
#include "beam.h"
#include "chord.h"
#include "chordrest.h"
#include "clef.h"
#include "engravingitem.h"
#include "global/types/text_ops.h"
#include "hammeronpulloff.h"
#include "harppedaldiagram.h"
#include "instrchange.h"
#include "keysig.h"
#include "log.h"
#include "measure.h"
#include "mscore.h"
#include "note.h"
#include "ornament.h"
#include "part.h"
#include "rendering/score/chordlayout.h"
#include "rendering/score/layoutdatastore.h"
#include "rendering/score/tlayout.h"
#include "rest.h"
#include "score.h"
#include "staff.h"
#include "staffstate.h"
#include "stringtunings.h"
#include "system.h"
#include "timesig.h"
#include "tuplet.h"
#include "types/typesconv.h"
#include "utils.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
static_assert(sizeof(void *) != 8 || sizeof(Segment) == 360);

const char *Segment::sub_type_name() const { return sub_type_name(segment_type_); }

const char *Segment::sub_type_name(SegmentType t) {
    switch (t) {
        case SegmentType::INVALID: return "Invalid";
        case SegmentType::BEGIN_BAR_LINE: return "BeginBarLine";
        case SegmentType::HEADER_CLEF: return "HeaderClef";
        case SegmentType::CLEF: return "Clef";
        case SegmentType::KEY_SIG: return "Key Signature";
        case SegmentType::AMBITUS: return "Ambitus";
        case SegmentType::TIME_SIG: return "Time Signature";
        case SegmentType::START_REPEAT_BAR_LINE: return "Begin Repeat";
        case SegmentType::CLEF_START_REPEAT_ANNOUNCE: return "Clef Repeat Start Courtesy";
        case SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE: return "Key Sig Repeat Start Courtesy";
        case SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE: return "Time Sig Repeat Start Courtesy";
        case SegmentType::BAR_LINE: return "BarLine";
        case SegmentType::BREATH: return "Breath";
        case SegmentType::CHORD_REST: return "ChordRest";
        case SegmentType::CLEF_REPEAT_ANNOUNCE: return "Clef Repeat Courtesy";
        case SegmentType::KEY_SIG_REPEAT_ANNOUNCE: return "Key Sig Repeat Courtesy";
        case SegmentType::TIME_SIG_REPEAT_ANNOUNCE: return "Time Sig Repeat Courtesy";
        case SegmentType::END_BAR_LINE: return "EndBarLine";
        case SegmentType::KEY_SIG_ANNOUNCE: return "Key Sig Courtesy";
        case SegmentType::TIME_SIG_ANNOUNCE: return "Time Sig Courtesy";
        case SegmentType::TIME_TICK: return "Time tick";
        default: return "??";
    }
}

Segment::LayoutData::~LayoutData() {
    for (auto *copy : display_copies)
        if (copy && copy->score()->layout_data_store()) copy->score()->layout_data_store()->retire_layout_copy(*copy);
    muse::delete_all(display_copies);
    muse::delete_all(display_annotations);
    muse::delete_all(generated);
}

void Segment::add_display_copy(const EngravingItem &source) {
    auto &copies = mutldata()->display_copies;
    copies.resize(score()->ntracks());
    auto *copy = source.clone_layout();
    copy->set_ownership_parent(this);
    if (auto *old = copies[source.track()]) {
        if (auto *store = score()->layout_data_store()) store->retire_layout_copy(*old);
        delete old;
    }
    copies[source.track()] = copy;
    score()->register_layout_copy(source, *copy);
}

void Segment::add_display_item(EngravingItem *item) {
    LOIA_DEBUG_ASSERT(item && item->is_layout_owned());
    item->set_layout_copy(true);
    item->set_ownership_parent(this);
    if (segment_type(item->type()) == segment_type()) {
        auto &copies = mutldata()->display_copies;
        copies.resize(score()->ntracks());
        LOIA_DEBUG_ASSERT(!copies[item->track()]);
        copies[item->track()] = item;
        auto &suppressed = mutldata()->suppressed_source_tracks;
        suppressed.resize(score()->ntracks());
        suppressed[item->track()] = true;
    } else {
        mutldata()->display_annotations.push_back(item);
    }
}

void Segment::remove_display_item(EngravingItem *item) {
    auto &copies = mutldata()->display_copies;
    if (item->track() < copies.size() && copies[item->track()] == item)
        copies[item->track()] = nullptr;
    else
        muse::remove(mutldata()->display_annotations, item);
}

loia::Vec<EngravingItem *> Segment::rendered_annotations() const {
    loia::Vec<EngravingItem *> result;
    for_each_rendered_annotation([&](EngravingItem *item) { result.push_back(item); });
    return result;
}

EngravingItem *Segment::effective_element(track_idx_t track) const {
    const auto *ld = ldata();
    return ld->suppressed ? nullptr : resolve_effective_element(*ld, track);
}

loia::Vec<EngravingItem *> Segment::effective_elements() const {
    const auto *ld = ldata();
    if (ld->suppressed) return {};
    if (ld->suppressed_source_tracks.empty() && ld->display_copies.empty() && ld->generated.empty()) {
        return elist().to_vec();
    }

    loia::Vec<EngravingItem *> result;
    for (track_idx_t track = 0; track < ntracks_; ++track) {
        if (auto *item = resolve_effective_element(*ld, track)) result.push_back(item);
    }
    return result;
}

bool Segment::has_effective_elements() const { return score()->ntracks() && has_effective_elements(0, score()->ntracks() - 1); }

bool Segment::has_effective_elements(staff_idx_t staff) const { return has_effective_elements(staff * voices, (staff + 1) * voices - 1); }

bool Segment::has_effective_elements(track_idx_t first, track_idx_t last) const {
    for (track_idx_t track = first; track <= last; ++track)
        if (effective_element(track)) return true;
    return false;
}

void Segment::add_generated(EngravingItem *item) {
    auto &generated = mutldata()->generated;
    generated.resize(loia::max(generated.size(), score()->ntracks()));
    const auto track = item->track();
    LOIA_DEBUG_ASSERT(!generated[track] || generated[track] == item);
    LOIA_DEBUG_ASSERT(item && item->is_layout_owned());
    item->set_ownership_parent(this);
    generated[track] = item;
}

bool Segment::owns_generated(const EngravingItem *item) const {
    const auto &generated = ldata()->generated;
    return item->track() < generated.size() && generated[item->track()] == item;
}

void Segment::remove_generated(EngravingItem *item) {
    LOIA_DEBUG_ASSERT(owns_generated(item));
    mutldata()->generated[item->track()] = nullptr;
}

Segment *Segment::rendered_next() const {
    const auto &items = measure()->ldata()->rendered;
    if (items.empty()) return next();
    const loia::u32 idx = ldata()->rendered_index;
    if (idx < items.size() && items[idx] == this) {
        return idx + 1 < items.size() ? items[idx + 1] : nullptr;
    }
    LOIA_DEBUG_ASSERT(loia::find(items.begin(), items.end(), this) == items.end());
    return nullptr;
}

Segment *Segment::rendered_prev() const {
    const auto &items = measure()->ldata()->rendered;
    if (items.empty()) return prev();
    const loia::u32 idx = ldata()->rendered_index;
    if (idx < items.size() && items[idx] == this) {
        return idx > 0 ? items[idx - 1] : nullptr;
    }
    LOIA_DEBUG_ASSERT(loia::find(items.begin(), items.end(), this) == items.end());
    return nullptr;
}

Segment *Segment::rendered_next1() const {
    if (auto *next = rendered_next()) return next;
    auto *m = measure()->next_measure();
    return m ? m->rendered_first() : nullptr;
}

Segment *Segment::rendered_prev1() const {
    if (auto *prev = rendered_prev()) return prev;
    auto *m = measure()->prev_measure();
    return m ? m->rendered_last() : nullptr;
}

Segment *Segment::rendered_prev1_mm() const {
    if (auto *prev = rendered_prev()) return prev;
    auto *m = measure()->prev_measure_mm();
    return m ? m->rendered_last() : nullptr;
}

Segment *Segment::rendered_next(SegmentType types) const {
    for (Segment *s = rendered_next(); s; s = s->rendered_next()) {
        if (s->segment_type() & types) {
            return s;
        }
    }
    return 0;
}

Segment *Segment::rendered_prev(SegmentType types) const {
    for (Segment *s = rendered_prev(); s; s = s->rendered_prev()) {
        if (s->segment_type() & types) {
            return s;
        }
    }
    return 0;
}

Segment *Segment::rendered_prev1(SegmentType types) const {
    for (Segment *s = rendered_prev1(); s; s = s->rendered_prev1()) {
        if (s->segment_type() & types) {
            return s;
        }
    }
    return 0;
}

Segment *Segment::rendered_next_cr(track_idx_t track, bool same_staff) const {
    track_idx_t strack = track;
    track_idx_t etrack;
    if (same_staff) {
        strack &= ~(::mu::engraving::voices - 1);
        etrack = strack + ::mu::engraving::voices;
    } else {
        etrack = strack + 1;
    }
    for (Segment *seg = rendered_next1(); seg; seg = seg->rendered_next1()) {
        if (seg->is_chord_rest_type()) {
            if (track == muse::nidx) {
                return seg;
            }
            for (track_idx_t t = strack; t < etrack; ++t) {
                if (seg->effective_element(t)) {
                    return seg;
                }
            }
        }
    }
    return 0;
}

Segment *Segment::rendered_next1_enabled() const {
    Segment *s = rendered_next1();
    while (s && !s->enabled()) {
        s = s->rendered_next1();
    }
    return s;
}

Segment *Segment::rendered_prev1_enabled() const {
    Segment *s = rendered_prev1();
    while (s && !s->enabled()) {
        s = s->rendered_prev1();
    }
    return s;
}

Segment *Segment::rendered_prev1_mm_enabled() const {
    Segment *s = rendered_prev1_mm();
    while (s && !s->enabled()) {
        s = s->rendered_prev1_mm();
    }
    return s;
}

Segment *Segment::rendered_next_active() const {
    Segment *ns = rendered_next();
    while (ns && !ns->is_active()) {
        ns = ns->rendered_next();
    }
    return ns;
}

Segment *Segment::rendered_prev_active() const {
    Segment *ps = rendered_prev();
    while (ps && !ps->is_active()) {
        ps = ps->rendered_prev();
    }
    return ps;
}

Segment *Segment::rendered_next_enabled() const {
    Segment *ns = rendered_next();
    while (ns && !ns->enabled()) {
        ns = ns->rendered_next();
    }
    return ns;
}

Segment *Segment::rendered_prev_enabled() const {
    Segment *ps = rendered_prev();
    while (ps && !ps->enabled()) {
        ps = ps->rendered_prev();
    }
    return ps;
}

Segment *Segment::rendered_next_in_staff(staff_idx_t staff_idx, SegmentType type) const {
    Segment *s = rendered_next(type);
    const track_idx_t min_track = staff_idx * ::mu::engraving::voices;
    const track_idx_t max_track = (staff_idx + 1) * ::mu::engraving::voices - 1;
    while (s && !s->has_effective_elements(min_track, max_track)) {
        s = s->rendered_next(type);
    }
    return s;
}

Segment *Segment::rendered_next1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type) const {
    Segment *next = rendered_next1();

    track_idx_t start_track = staff_idx * ::mu::engraving::voices;
    track_idx_t end_track = start_track + ::mu::engraving::voices - 1;
    while (next && (!(next->segment_type() & seg_type) || !next->has_effective_elements(start_track, end_track))) {
        next = next->rendered_next1();
    }

    return next;
}

void Segment::store_element(track_idx_t track, EngravingItem *el) {
    IF_ASSERT_FAILED(track < ntracks_) { return; }
    const loia::usize word = track >> 6;
    const loia::u64 bit = loia::u64{1} << (track & 63);
    const loia::usize rank = element_rank(track);
    const bool present = (elist_mask_[word] & bit) != 0;
    if (el) {
        LOIA_DEBUG_ASSERT(!el->dom_id().is_null());
        const ItemId id = EngravingObject::dom_handle(el);
        if (present) {
            elist_[rank] = id;
        } else {
            elist_mask_[word] |= bit;
            elist_.insert(elist_.begin() + rank, id);
        }
    } else if (present) {
        elist_mask_[word] &= ~bit;
        elist_.erase(elist_.begin() + rank);
    }
}

void Segment::set_element(track_idx_t track, EngravingItem *el) {
    IF_ASSERT_FAILED(track < ntracks_) { return; }
    EngravingItem *old = element(track);
    if (old != el) source_child_removed(*this, old);
    if (el) {
        el->set_ownership_parent(this);
        store_element(track, el);
        source_child_added(*this, el);
        set_empty(false);
    } else {
        if (old) store_element(track, nullptr);
        check_empty();
    }
}

void Segment::remove_element(track_idx_t track) {
    EngravingItem *el = element(track);
    if (el && el->is_chord_rest()) {
        ChordRest *cr = (ChordRest *) el;
        if (cr->has_layout_data()) {
            if (auto *rendered = cr->ldata()->rendered_beam.value_or(cr->authored_beam())) rendered->remove_rendered(cr);
        }
        Beam *beam = cr->authored_beam();
        if (beam) {
            beam->remove(cr);
        }
        Tuplet *tuplet = cr->tuplet();
        if (tuplet) {
            tuplet->remove(cr);
        }
    }
}

Segment::Segment(DummyParentOr<Measure> m) : EngravingItem(ElementType::SEGMENT, m, ElementFlag::EMPTY | ElementFlag::ENABLED) { init(); }

Segment::Segment(DummyParentOr<Measure> m, SegmentType st, const Fraction &t)
    : EngravingItem(ElementType::SEGMENT, m, ElementFlag::EMPTY | ElementFlag::ENABLED) {
    //      assert(t >= Fraction(0,1));
    //      assert(t <= m->ticks());
    segment_type_ = st;
    tick_ = t;
    init();
}

Segment::Segment(const Segment &s) : EngravingItem(s) {
    segment_type_ = s.segment_type_;
    tick_ = s.tick_;
    extra_leading_space_ = s.extra_leading_space_;
    ntracks_ = s.ntracks_;
    elist_mask_ = s.elist_mask_;

    if (is_checkpoint_copy_active()) {
        seg_index_ = s.seg_index_;
        ticks_ = s.ticks_;
        stretch_ = s.stretch_;
        width_offset_ = s.width_offset_;
        annotations_ = s.annotations_;
        elist_ = s.elist_;
        pre_appended_items_.clear();
        pre_appended_count_ = 0;
        has_pre_appended_shapes_ = 0;
        shapes_ = s.shapes_;
        spacing_ = s.spacing_;
        return;
    }

    elist_.reserve(s.elist_.size());
    for (EngravingItem *e : s.elist()) {
        EngravingItem *ne = e->clone();
        ne->set_ownership_parent(this);
        LOIA_DEBUG_ASSERT(!ne->dom_id().is_null());
        elist_.push_back(EngravingObject::dom_handle(ne));
    }

    for (EngravingItem *e : s.annotations()) {
        add(e->clone());
    }
    // Reset transient collision shapes and pre-appended slots rather than borrowing source item pointers on an unlaid-out clone.
    pre_appended_items_.clear();
    pre_appended_count_ = 0;
    has_pre_appended_shapes_ = 0;
    shapes_ = loia::Vec<Shape>(s.shapes_.size());
}

void Segment::set_ownership_parent(DummyParentOr<Measure> parent) { EngravingItem::set_ownership_parent(parent); }

void Segment::set_rtick(const Fraction &v) {
    LOIA_DEBUG_ASSERT(v >= Fraction(0, 1));
    if (tick_ != v) touch_source_subtree(*this);
    tick_ = v;
    if (seg_index_ != invalid_seg_index) {
        if (Measure *m = measure()) {
            m->segments().sync_rtick(seg_index_, this, v);
        }
    }
}

void Segment::set_segment_type(SegmentType t) {
    LOIA_DEBUG_ASSERT(segment_type_ != SegmentType::CLEF || t != SegmentType::CHORD_REST);
    if (segment_type_ != t) touch_source_subtree(*this);
    segment_type_ = t;
    if (seg_index_ != invalid_seg_index) {
        if (Measure *m = measure()) {
            m->segments().sync_type(seg_index_, this, t);
        }
    }
}

void Segment::set_score_impl(Score *score) {
    Score *old_score = this->score();
    EngravingItem::set_score_impl(score);
    Score *resolver = score ? score : old_score;
    for (ItemId id : elist_) {
        if (EngravingItem *e = resolve_dom_handle(resolver, id)) {
            e->set_score(score);
        }
    }
    for (ItemId id : annotations_) {
        if (EngravingItem *e = resolve_dom_handle(resolver, id)) {
            e->set_score(score);
        }
    }
}

Segment::~Segment() {
    if (has_layout_data() && !ldata()->generated.empty()) {
        if (auto *store = score() ? score()->layout_data_store() : nullptr) {
            if (Measure *m = measure()) store->retire_measure_borrowers(*m);
        }
    }
    // Tear down layout-owned copies and generated items while Segment is still alive.
    release_layout_data();
    for (loia::usize w = 0; w < elist_mask_.size(); ++w) {
        while (elist_mask_[w] != 0) {
            const ItemId item_id = elist_[0];
            elist_mask_[w] &= elist_mask_[w] - 1;
            elist_.erase(elist_.begin());

            EngravingItem *item = resolve(item_id);
            if (!item) continue;

            Staff *staff = item->staff();

            if (item->is_time_sig() && staff) {
                staff->remove_time_sig(to_time_sig(item));
            }

            delete item;
        }
    }

    loia::Vec<ItemId> owned_annotations = loia::move(annotations_);
    annotations_.clear();
    for (ItemId id : owned_annotations) {
        delete resolve(id);
    }
}

void Segment::init() {
    loia::usize staves = score()->nstaves();
    loia::usize tracks = staves * ::mu::engraving::voices;
    LOIA_DEBUG_ASSERT(tracks <= loia::max_value<loia::i32>());
    ntracks_ = static_cast<loia::u32>(tracks);
    elist_mask_ = loia::SmallVec<loia::u64, 1>::filled(mask_words_for(tracks), 0);
    elist_.clear();
    pre_appended_items_.clear();
    pre_appended_count_ = 0;
    has_pre_appended_shapes_ = 0;
    shapes_ = loia::Vec<Shape>(staves);
}

Fraction Segment::tick_impl() const { return measure() ? tick_ + measure()->tick() : tick_; }

Segment *Segment::next() const {
    if (seg_index_ == invalid_seg_index) return nullptr;
    const Measure *m = measure();
    if (!m) return nullptr;
    const auto &ids = m->segments().item_ids();
    const loia::u32 next_idx = seg_index_ + 1;
    if (next_idx < ids.size() && ids[seg_index_] == dom_handle<Segment>()) {
        return resolve(ids[next_idx]);
    }
    return nullptr;
}

Segment *Segment::prev() const {
    if (seg_index_ == invalid_seg_index || seg_index_ == 0) return nullptr;
    const Measure *m = measure();
    if (!m) return nullptr;
    const auto &ids = m->segments().item_ids();
    if (seg_index_ < ids.size() && ids[seg_index_] == dom_handle<Segment>()) {
        return resolve(ids[seg_index_ - 1]);
    }
    return nullptr;
}

///   return next \a Segment, don’t stop searching at end
///   of \a Measure

Segment *Segment::next1() const {
    if (Segment *s = next()) {
        return s;
    }
    Measure *m = measure()->next_measure();
    return m ? m->first() : nullptr;
}

Segment *Segment::next1enabled() const {
    Segment *s = next1();
    return s;
}

Segment *Segment::next1_mm() const {
    if (Segment *s = next()) {
        return s;
    }
    Measure *m = measure()->next_measure_mm();
    return m ? m->first() : nullptr;
}

Segment *Segment::next1(SegmentType types) const {
    if (Segment *s = next(types)) {
        return s;
    }
    for (Measure *m = measure()->next_measure(); m; m = m->next_measure()) {
        if (Segment *s = m->first(types)) {
            return s;
        }
        if (!m->first()) {
            return nullptr;
        }
    }
    return nullptr;
}

Segment *Segment::next1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type) const {
    Segment *next = next1(seg_type);

    track_idx_t start_track = staff_idx * ::mu::engraving::voices;
    track_idx_t end_track = start_track + ::mu::engraving::voices - 1;
    while (next && !next->has_elements(start_track, end_track)) {
        next = next->next1(seg_type);
    }

    return next;
}

Segment *Segment::next1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type) const {
    Segment *next = next1(seg_type);

    while (next && !next->has_elements(track_idx, track_idx)) {
        next = next->next1(seg_type);
    }

    return next;
}

Segment *Segment::next1_mm(SegmentType types) const {
    if (Segment *s = next(types)) {
        return s;
    }
    for (Measure *m = measure()->next_measure_mm(); m; m = m->next_measure_mm()) {
        if (Segment *s = m->first(types)) {
            return s;
        }
        if (!m->first()) {
            return nullptr;
        }
    }
    return nullptr;
}

//    got to next segment which has subtype in types

Segment *Segment::next(SegmentType types) const {
    if (seg_index_ == invalid_seg_index) return nullptr;
    const Measure *m = measure();
    if (!m) return nullptr;
    const auto &segs = m->segments();
    const auto &ids = segs.item_ids();
    if (seg_index_ >= ids.size() || ids[seg_index_] != dom_handle<Segment>()) return nullptr;
    const auto &keys = segs.keys();
    for (loia::usize i = static_cast<loia::usize>(seg_index_) + 1; i < keys.size(); ++i) {
        if (keys[i].type & types) {
            return resolve(ids[i]);
        }
    }
    return nullptr;
}

///   Returns next \c Segment in the staff with given index

Segment *Segment::next_in_staff(staff_idx_t staff_idx, SegmentType type) const {
    Segment *s = next(type);
    const track_idx_t min_track = staff_idx * ::mu::engraving::voices;
    const track_idx_t max_track = (staff_idx + 1) * ::mu::engraving::voices - 1;
    while (s && !s->has_elements(min_track, max_track)) {
        s = s->next(type);
    }
    return s;
}

//    got to previous segment which has subtype in types

Segment *Segment::prev(SegmentType types) const {
    if (seg_index_ == invalid_seg_index || seg_index_ == 0) return nullptr;
    const Measure *m = measure();
    if (!m) return nullptr;
    const auto &segs = m->segments();
    const auto &ids = segs.item_ids();
    if (seg_index_ >= ids.size() || ids[seg_index_] != dom_handle<Segment>()) return nullptr;
    const auto &keys = segs.keys();
    for (loia::usize i = seg_index_; i-- > 0;) {
        if (keys[i].type & types) {
            return resolve(ids[i]);
        }
    }
    return nullptr;
}

Segment *Segment::prev_with_elements_on_track(track_idx_t track_idx, SegmentType seg_type) const {
    Segment *prev_seg = prev(seg_type);

    while (prev_seg && !prev_seg->element(track_idx)) {
        prev_seg = prev_seg->prev(seg_type);
    }

    return prev_seg;
}

///   return previous \a Segment, don’t stop searching at
///   \a Measure begin

Segment *Segment::prev1() const {
    if (Segment *s = prev()) {
        return s;
    }
    Measure *m = measure()->prev_measure();
    return m ? m->last() : nullptr;
}

Segment *Segment::prev1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type) const {
    Segment *prev = prev1(seg_type);

    track_idx_t start_track = staff_idx * ::mu::engraving::voices;
    track_idx_t end_track = start_track + ::mu::engraving::voices - 1;
    while (prev && !prev->has_elements(start_track, end_track)) {
        prev = prev->prev1(seg_type);
    }

    return prev;
}

Segment *Segment::prev1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type) const {
    Segment *prev = prev1(seg_type);

    while (prev && !prev->has_elements(track_idx, track_idx)) {
        prev = prev->prev1(seg_type);
    }

    return prev;
}

Segment *Segment::prev1enabled() const {
    Segment *s = prev1();
    return s;
}

Segment *Segment::prev1_mm() const {
    if (Segment *s = prev()) {
        return s;
    }
    Measure *m = measure()->prev_measure_mm();
    return m ? m->last() : nullptr;
}

Segment *Segment::prev1(SegmentType types) const {
    if (Segment *s = prev(types)) {
        return s;
    }
    for (Measure *m = measure()->prev_measure(); m; m = m->prev_measure()) {
        if (Segment *s = m->last(types)) {
            return s;
        }
        if (!m->last()) {
            return nullptr;
        }
    }
    return nullptr;
}

Segment *Segment::prev1_mm(SegmentType types) const {
    if (Segment *s = prev(types)) {
        return s;
    }
    for (Measure *m = measure()->prev_measure_mm(); m; m = m->prev_measure_mm()) {
        if (Segment *s = m->last(types)) {
            return s;
        }
        if (!m->last()) {
            return nullptr;
        }
    }
    return nullptr;
}

Segment *Segment::next_active() const {
    Segment *ns = next();
    while (ns && (ns->is_time_tick_type() || !ns->visible())) {
        ns = ns->next();
    }
    return ns;
}

Segment *Segment::next_enabled() const {
    Segment *ns = next();
    return ns;
}

Segment *Segment::prev_active() const {
    Segment *ps = prev();
    while (ps && (ps->is_time_tick_type() || !ps->visible())) {
        ps = ps->prev();
    }
    return ps;
}

Segment *Segment::prev_enabled() const {
    Segment *ps = prev();
    return ps;
}

//    get next ChordRest Segment

Segment *Segment::next_cr(track_idx_t track, bool same_staff) const {
    track_idx_t strack = track;
    track_idx_t etrack;
    if (same_staff) {
        strack &= ~(::mu::engraving::voices - 1);
        etrack = strack + ::mu::engraving::voices;
    } else {
        etrack = strack + 1;
    }
    for (Segment *seg = next1(); seg; seg = seg->next1()) {
        if (seg->is_chord_rest_type()) {
            if (track == muse::nidx) {
                return seg;
            }
            for (track_idx_t t = strack; t < etrack; ++t) {
                if (seg->element(t)) {
                    return seg;
                }
            }
        }
    }
    return 0;
}

//    get the next ChordRest, start at this segment

ChordRest *Segment::next_chord_rest(track_idx_t track, bool backwards, bool stop_at_measure_boundary) const {
    const Segment *seg = this;
    while (seg) {
        EngravingItem *el = seg->element(track);
        if (el && el->is_chord_rest()) {
            return to_chord_rest(el);
        }

        if (backwards) {
            seg = stop_at_measure_boundary ? seg->prev() : seg->prev1();
            continue;
        }

        seg = stop_at_measure_boundary ? seg->next() : seg->next1();
    }
    return nullptr;
}

System *Segment::system() const {
    Measure *m = measure();
    return m ? m->system() : nullptr;
}

void Segment::insert_staff(staff_idx_t staff) {
    static_assert(::mu::engraving::voices == 4);
    const track_idx_t track = staff * ::mu::engraving::voices;
    const loia::usize old_ntracks = ntracks_;
    LOIA_DEBUG_ASSERT(track <= old_ntracks);
    const loia::usize new_ntracks = old_ntracks + ::mu::engraving::voices;
    LOIA_DEBUG_ASSERT(new_ntracks <= loia::max_value<loia::i32>());
    const loia::usize new_words = mask_words_for(new_ntracks);
    elist_mask_.resize(new_words, 0);

    if (track < old_ntracks) {
        const loia::usize word = track >> 6;
        const unsigned bit = static_cast<unsigned>(track & 63);
        for (loia::usize w = new_words - 1; w > word; --w) {
            elist_mask_[w] = (elist_mask_[w] << 4) | (elist_mask_[w - 1] >> 60);
        }
        const loia::u64 low_keep_mask = (loia::u64{1} << bit) - 1;
        elist_mask_[word] = (elist_mask_[word] & low_keep_mask) | ((elist_mask_[word] & ~low_keep_mask) << 4);
    }
    ntracks_ = static_cast<loia::u32>(new_ntracks);

    if (!pre_appended_items_.empty()) {
        for (voice_idx_t voice = 0; voice < ::mu::engraving::voices; ++voice) {
            pre_appended_items_.insert(pre_appended_items_.begin() + track, nullptr);
        }
    }
    shapes_.insert(shapes_.begin() + staff, Shape());

    for (EngravingItem *e : annotations()) {
        if (move_down_when_adding_staves(e, staff)) {
            e->set_track(e->track() + ::mu::engraving::voices);
        }
    }
    fix_staff_idx();
}

void Segment::remove_staff(staff_idx_t staff) {
    static_assert(::mu::engraving::voices == 4);
    const track_idx_t track = staff * ::mu::engraving::voices;
    LOIA_DEBUG_ASSERT(track + ::mu::engraving::voices <= ntracks_);
    for (track_idx_t t = track; t < track + ::mu::engraving::voices; ++t) {
        if (EngravingItem *item = element(t)) {
            store_element(t, nullptr);
            if (item->is_time_sig() && item->staff()) {
                item->staff()->remove_time_sig(to_time_sig(item));
            }
            delete item;
        }
    }

    const loia::usize old_words = elist_mask_.size();
    const loia::usize new_ntracks = ntracks_ - ::mu::engraving::voices;
    const loia::usize new_words = mask_words_for(new_ntracks);
    const loia::usize word = track >> 6;
    const unsigned bit = static_cast<unsigned>(track & 63);
    const loia::u64 low_keep_mask = (loia::u64{1} << bit) - 1;
    const loia::u64 kept_low = elist_mask_[word] & low_keep_mask;
    // Bits [bit .. bit + 3] were cleared above, so shifting ~low_keep_mask right by 4 moves [bit + 4 .. 63] into [bit .. 59].
    const loia::u64 shifted_high = (elist_mask_[word] & ~low_keep_mask) >> 4;
    const loia::u64 carry_in = (word + 1 < old_words) ? (elist_mask_[word + 1] << 60) : loia::u64{0};
    elist_mask_[word] = kept_low | shifted_high | carry_in;
    for (loia::usize w = word + 1; w < old_words; ++w) {
        const loia::u64 next_carry = (w + 1 < old_words) ? (elist_mask_[w + 1] << 60) : loia::u64{0};
        elist_mask_[w] = (elist_mask_[w] >> 4) | next_carry;
    }
    elist_mask_.resize(new_words);
    ntracks_ = static_cast<loia::u32>(new_ntracks);

    if (!pre_appended_items_.empty()) {
        for (track_idx_t t = track; t < track + ::mu::engraving::voices; ++t) {
            if (pre_appended_items_[t]) {
                --pre_appended_count_;
            }
        }
        if (pre_appended_count_ == 0) {
            pre_appended_items_ = {};
        } else {
            pre_appended_items_.erase(pre_appended_items_.begin() + track, pre_appended_items_.begin() + track + ::mu::engraving::voices);
        }
    }
    shapes_.erase(shapes_.begin() + staff);

    for (EngravingItem *e : annotations()) {
        staff_idx_t staff_idx = e->staff_idx();
        if (staff_idx > staff) {
            e->set_track(e->track() - ::mu::engraving::voices);
        }
    }

    fix_staff_idx();
}

void Segment::check_element(EngravingItem *el, track_idx_t track) {
    // prevent segmentation fault on out of bounds index
    IF_ASSERT_FAILED(track < ntracks_) { return; }
    // generated elements can be overwritten
    if (EngravingItem *existing = element(track); existing && !existing->generated()) {
        LOGD("add(%s): there is already a %s at track %zu tick %d", el->type_name(), existing->type_name(), track, tick().ticks());
        //            abort();
    }
}

void Segment::add_layout_annotation(EngravingItem *item) {
    LOIA_DEBUG_ASSERT(item && item->is_layout_copy() && !item->dom_id().is_null());
    item->set_ownership_parent(this);
    annotations_.push_back(EngravingObject::dom_handle(item));
}

void Segment::remove_layout_copy(EngravingItem *item) {
    LOIA_DEBUG_ASSERT(item && item->is_layout_copy());
    if (!item->dom_id().is_null()) {
        muse::remove(annotations_, EngravingObject::dom_handle(item));
    }
    if (element(item->track()) == item) store_element(item->track(), nullptr);
    delete item;
    check_empty();
}

void Segment::add_impl(EngravingItem *el) {
    //      LOGD("%p segment %s add(%d, %d, %s)", this, subTypeName(), tick(), el->track(), el->typeName());

    if (el->ownership_parent() != this) {
        el->set_ownership_parent(this);
    }

    track_idx_t track = el->track();
    LOIA_DEBUG_ASSERT(track != muse::nidx);
    LOIA_DEBUG_ASSERT(track < score()->ntracks());
    LOIA_DEBUG_ASSERT(el->score() == score());
    LOIA_DEBUG_ASSERT(score()->nstaves() * ::mu::engraving::voices == ntracks_);
    LOIA_DEBUG_ASSERT(!el->dom_id().is_null());

    bool inserted = true;
    switch (el->type()) {
        case ElementType::MEASURE_REPEAT:
            store_element(track, el);
            set_empty(false);
            break;

        //fallthrough
        case ElementType::HARMONY:
        case ElementType::FRET_DIAGRAM:
        case ElementType::TEMPO_TEXT:
        case ElementType::DYNAMIC:
        case ElementType::EXPRESSION:
        case ElementType::SYMBOL:
        case ElementType::STAFF_TEXT:
        case ElementType::STAVE_SHARING_LABEL:
        case ElementType::SYSTEM_TEXT:
        case ElementType::TRIPLET_FEEL:
        case ElementType::PLAYTECH_ANNOTATION:
        case ElementType::CAPO:
        case ElementType::REHEARSAL_MARK:
        case ElementType::MARKER:
        case ElementType::IMAGE:
        case ElementType::TEXT:
        case ElementType::TREMOLOBAR:
        case ElementType::FIGURED_BASS:
        case ElementType::FERMATA:
        case ElementType::STICKING: annotations_.push_back(EngravingObject::dom_handle(el)); break;

        case ElementType::STRING_TUNINGS: {
            annotations_.push_back(EngravingObject::dom_handle(el));
            // Shared parts display copies of their origin parts' string tunings. Tunings should not be registered in them
            if (!el->part()->is_shared_part()) {
                el->part()->add_string_tunings(to_string_tunings(el));
            }
            break;
        }

        case ElementType::PLAY_COUNT_TEXT:
            LOIA_DEBUG_ASSERT(is_type(SegmentType::BAR_LINE_TYPES));
            if (!find_annotation(ElementType::PLAY_COUNT_TEXT, el->track(), el->track())) {
                annotations_.push_back(EngravingObject::dom_handle(el));
            } else {
                inserted = false;
            }
            break;

        case ElementType::STAFF_STATE:
            if (to_staff_state(el)->staff_state_type() == StaffStateType::INSTRUMENT) {
                StaffState *ss = to_staff_state(el);
                Part *part = el->part();
                part->set_instrument_at(*ss->instrument(), tick());
            }
            annotations_.push_back(EngravingObject::dom_handle(el));
            break;

        case ElementType::INSTRUMENT_CHANGE: {
            InstrumentChange *is = to_instrument_change(el);
            Part *part = is->part();
            part->set_instrument_at(*is->instrument(), tick());
            annotations_.push_back(EngravingObject::dom_handle(el));
            break;
        }

        case ElementType::HARP_DIAGRAM:
            // Shared parts display copies of their origin parts' diagrams; the origin parts own them
            if (el->part()->is_shared_part()) {
                annotations_.push_back(EngravingObject::dom_handle(el));
                break;
            }
            // already a diagram in this segment
            if (el->part()->harp_diagrams().count(to_harp_pedal_diagram(el)->segment()->tick().ticks()) > 0) {
                inserted = false;
                break;
            }
            el->part()->add_harp_diagram(to_harp_pedal_diagram(el));
            annotations_.push_back(EngravingObject::dom_handle(el));
            break;

        case ElementType::CLEF:
            LOIA_DEBUG_ASSERT(segment_type_ & SegmentType::CLEF_TYPES);
            check_element(el, track);
            store_element(track, el);
            if (!el->generated()) {
                el->staff()->set_clef(to_clef(el));
            }
            set_empty(false);
            break;

        case ElementType::TIMESIG:
            LOIA_DEBUG_ASSERT(segment_type() & SegmentType::TIME_SIG_TYPES);
            check_element(el, track);
            store_element(track, el);
            el->staff()->add_time_sig(to_time_sig(el));
            set_empty(false);
            if (segment_type() & SegmentType::COURTESY_TIME_SIG_TYPES) {
                to_time_sig(el)->set_is_courtesy(true);
            }
            break;

        case ElementType::KEYSIG:
            LOIA_DEBUG_ASSERT(segment_type_ & SegmentType::KEY_SIG_TYPES);
            check_element(el, track);
            store_element(track, el);
            if (segment_type_ & SegmentType::COURTESY_KEY_SIG_TYPES) {
                to_key_sig(el)->set_is_courtesy(true);
            }
            if (!el->generated() && !to_key_sig(el)->is_courtesy()) {
                el->staff()->set_key(tick(), to_key_sig(el)->key_sig_event());
            }
            set_empty(false);
            break;

        case ElementType::CHORD:
        case ElementType::REST:
        case ElementType::MMREST:
            LOIA_DEBUG_ASSERT(segment_type_ == SegmentType::CHORD_REST);
            {
                if (track % ::mu::engraving::voices) {
                    bool v;
                    if (el->is_chord()) {
                        v = false;
                        // consider chord visible if any note is visible
                        Chord *c = to_chord(el);
                        for (Note *n : c->notes()) {
                            if (n->visible()) {
                                v = true;
                                break;
                            }
                        }
                    } else {
                        v = el->visible();
                    }

                    if (v && measure()->score()->ntracks() > track) {
                        measure()->set_has_voices(track / ::mu::engraving::voices, true);
                    }
                }
            }
            // fall through

        case ElementType::BAR_LINE:
        case ElementType::BREATH:
            if (track < score()->nstaves() * ::mu::engraving::voices) {
                check_element(el, track);
                store_element(track, el);
            } else {
                inserted = false;
            }
            set_empty(false);
            break;

        case ElementType::AMBITUS:
            LOIA_DEBUG_ASSERT(segment_type_ == SegmentType::AMBITUS);
            check_element(el, track);
            store_element(track, el);
            set_empty(false);
            break;

        case ElementType::TIME_TICK_ANCHOR:
            LOIA_DEBUG_ASSERT(segment_type_ == SegmentType::TIME_TICK);
            store_element(track, el);
            set_empty(false);
            break;

        default: ASSERT_X(muse::text_ops::arg("Segment::add() unknown %1", muse::text_ops::from_ascii(el->type_name()))); return;
    }

    if (inserted) source_child_added(*this, el);

    el->added();
}

void Segment::remove_impl(EngravingItem *el) {
    if (owns_generated(el)) {
        remove_generated(el);
        return;
    }
    // LOGD("%p Segment::remove %s %p", this, el->typeName(), el);

    track_idx_t track = el->track();

    switch (el->type()) {
        case ElementType::CHORD:
        case ElementType::REST: {
            store_element(track, nullptr);
            staff_idx_t staff_idx = el->staff_idx();
            measure()->check_multi_voices(staff_idx);
            // spanners with this cr as start or end element will need relayout
            SpannerMap &smap = score()->spanner_map();
            auto spanners = smap.find_overlapping(tick().ticks(), tick().ticks());
            for (auto interval : spanners) {
                Spanner *s = interval.value;
                EngravingItem *start = s->start_element();
                EngravingItem *end = s->end_element();
                if (s->start_element() == el) {
                    start = nullptr;
                }
                if (s->end_element() == el) {
                    end = nullptr;
                }
                if (start != s->start_element() || end != s->end_element()) {
                    apply_change_start_end_spanner(s, start, end);
                }
            }
        } break;

        case ElementType::MMREST:
        case ElementType::MEASURE_REPEAT:
        case ElementType::TIME_TICK_ANCHOR: store_element(track, nullptr); break;

        case ElementType::HARMONY:
        case ElementType::FRET_DIAGRAM: score()->rebuild_fret_box();
        //fallthrough
        case ElementType::DYNAMIC:
        case ElementType::EXPRESSION:
        case ElementType::FIGURED_BASS:
        case ElementType::IMAGE:
        case ElementType::MARKER:
        case ElementType::REHEARSAL_MARK:
        case ElementType::STAFF_TEXT:
        case ElementType::STAVE_SHARING_LABEL:
        case ElementType::SYSTEM_TEXT:
        case ElementType::TRIPLET_FEEL:
        case ElementType::PLAYTECH_ANNOTATION:
        case ElementType::SYMBOL:
        case ElementType::TEMPO_TEXT:
        case ElementType::TEXT:
        case ElementType::TREMOLOBAR:
        case ElementType::FERMATA:
        case ElementType::STICKING:
        case ElementType::PLAY_COUNT_TEXT: remove_annotation(el); break;
        case ElementType::CAPO:
            for (Staff *staff : el->part()->staves()) {
                staff->remove_capo_params(el->tick());
            }
            remove_annotation(el);
            break;

        case ElementType::STRING_TUNINGS:
            if (!el->part()->is_shared_part()) {
                el->part()->remove_string_tunings(to_string_tunings(el));
            }
            remove_annotation(el);
            break;

        case ElementType::STAFF_STATE:
            if (to_staff_state(el)->staff_state_type() == StaffStateType::INSTRUMENT) {
                el->part()->remove_instrument(to_staff_state(el)->instrument(), tick());
            }
            remove_annotation(el);
            break;

        case ElementType::INSTRUMENT_CHANGE:
            // Ensure that the entry in the Part's InstrumentList for this segment's tick is the one this InstrumentChange owns:
            el->part()->remove_instrument(to_instrument_change(el)->instrument(), tick());
            remove_annotation(el);
            break;

        case ElementType::HARP_DIAGRAM:
            if (!el->part()->is_shared_part()) {
                el->part()->remove_harp_diagram(to_harp_pedal_diagram(el));
            }
            remove_annotation(el);
            break;

        case ElementType::TIMESIG:
            store_element(track, nullptr);
            el->staff()->remove_time_sig(to_time_sig(el));
            break;

        case ElementType::KEYSIG:
            store_element(track, nullptr);
            if (!el->generated() && !to_key_sig(el)->is_courtesy()) {
                el->staff()->remove_key(tick());
            }
            break;

        case ElementType::CLEF:
            el->staff()->remove_clef(to_clef(el));
            // updateNoteLines(this, el->track());
            // fall through

        case ElementType::BAR_LINE:
        case ElementType::AMBITUS: store_element(track, nullptr); break;

        case ElementType::BREATH: store_element(track, nullptr); break;

        default: ASSERT_X(muse::text_ops::arg("Segment::remove() unknown %1", muse::text_ops::from_ascii(el->type_name()))); return;
    }
    trigger_layout();
    check_empty();
    source_child_removed(*this, el);
    el->removed();
}

//    returns segment type suitable for storage of EngravingItem

SegmentType Segment::segment_type(ElementType type) {
    switch (type) {
        case ElementType::CHORD:
        case ElementType::REST:
        case ElementType::MMREST:
        case ElementType::MEASURE_REPEAT:
        case ElementType::JUMP:
        case ElementType::MARKER: return SegmentType::CHORD_REST;
        case ElementType::CLEF: return SegmentType::CLEF;
        case ElementType::KEYSIG: return SegmentType::KEY_SIG;
        case ElementType::TIMESIG: return SegmentType::TIME_SIG;
        case ElementType::BAR_LINE: return SegmentType::START_REPEAT_BAR_LINE;
        case ElementType::BREATH: return SegmentType::BREATH;
        default: {
            const loia::StrView name = TConv::to_xml(type);
            LOGD("Segment:segmentType():  bad type: <%.*s>", static_cast<int>(name.size()), name.data());
            return SegmentType::INVALID;
        }
    }
}

void Segment::sort_staves(loia::Vec<staff_idx_t> &dst) {
    const loia::usize new_ntracks = dst.size() * ::mu::engraving::voices;
    LOIA_DEBUG_ASSERT(new_ntracks <= loia::max_value<loia::i32>());
    auto new_mask = loia::SmallVec<loia::u64, 1>::filled(mask_words_for(new_ntracks), 0);
    loia::SmallVec<ItemId, 4> new_elist;
    new_elist.reserve(elist_.size());

    for (staff_idx_t i = 0; i < dst.size(); ++i) {
        const track_idx_t src_start = dst[i] * ::mu::engraving::voices;
        const track_idx_t dst_start = i * ::mu::engraving::voices;
        for (voice_idx_t v = 0; v < ::mu::engraving::voices; ++v) {
            if (EngravingItem *e = element(src_start + v)) {
                const track_idx_t dst_track = dst_start + v;
                new_mask[dst_track >> 6] |= loia::u64{1} << (dst_track & 63);
                new_elist.push_back(EngravingObject::dom_handle(e));
            }
        }
    }
    ntracks_ = static_cast<loia::u32>(new_ntracks);
    elist_mask_ = loia::move(new_mask);
    elist_ = loia::move(new_elist);

    if (!pre_appended_items_.empty()) {
        loia::Vec<GraceNotesGroup *> new_pre = loia::Vec<GraceNotesGroup *>::filled(new_ntracks, nullptr);
        loia::u32 new_count = 0;
        for (staff_idx_t i = 0; i < dst.size(); ++i) {
            const track_idx_t src_start = dst[i] * ::mu::engraving::voices;
            const track_idx_t dst_start = i * ::mu::engraving::voices;
            for (voice_idx_t v = 0; v < ::mu::engraving::voices; ++v) {
                if (src_start + v < pre_appended_items_.size()) {
                    if (GraceNotesGroup *g = pre_appended_items_[src_start + v]) {
                        new_pre[dst_start + v] = g;
                        ++new_count;
                    }
                }
            }
        }
        pre_appended_count_ = new_count;
        if (new_count == 0) {
            pre_appended_items_ = {};
        } else {
            pre_appended_items_ = loia::move(new_pre);
        }
    }

    loia::BTreeMap<staff_idx_t, staff_idx_t> map;
    for (staff_idx_t k = 0; k < dst.size(); ++k) {
        map.insert({dst[k], k});
    }
    for (EngravingItem *e : annotations()) {
        if (e->is_top_system_object()) {
            continue;
        }
        e->set_track(map[e->staff_idx()] * ::mu::engraving::voices + e->voice());
    }
    fix_staff_idx();
}

void Segment::fix_staff_idx() {
    loia::usize rank = 0;
    for (loia::usize w = 0; w < elist_mask_.size(); ++w) {
        loia::u64 bits = elist_mask_[w];
        while (bits != 0) {
            const unsigned bit = static_cast<unsigned>(loia::countr_zero(bits));
            resolve(elist_[rank++])->set_track(static_cast<track_idx_t>((w << 6) + bit));
            bits &= bits - 1;
        }
    }
    LOIA_DEBUG_ASSERT(rank == elist_.size());
}

void Segment::check_empty() const { set_empty(annotations_.empty() && elist_.empty()); }

double Segment::x_pos_in_system_coords() const { return ldata()->pos().x() + measure()->x(); }

void Segment::set_x_pos_in_system_coords(double x) { mutldata()->set_pos_x(x - measure()->x()); }

bool Segment::is_tuplet_subdivision_on_staff(staff_idx_t staff_idx) const {
    Fraction time_stretch = score()->staff(staff_idx)->time_stretch(tick());
    int denom = (tick_ * time_stretch).reduced().denominator();
    bool denom_is_pow_of_two = (denom & (denom - 1)) == 0;
    // A non-power-of-two denominator is possible only with tuplets
    return !denom_is_pow_of_two;
}

bool Segment::is_inside_tuplet_on_staff(staff_idx_t staff_idx) const {
    const Segment *ref_cr_seg =
        is_chord_rest_type() && has_elements(staff_idx) ? this : prev1_with_elems_on_staff(staff_idx, SegmentType::CHORD_REST);
    if (!ref_cr_seg || ref_cr_seg->measure() != measure()) {
        return false;
    }

    track_idx_t start_track = staff2track(staff_idx);
    track_idx_t end_track = start_track + ::mu::engraving::voices;
    for (track_idx_t track = start_track; track < end_track; ++track) {
        ChordRest *chord_rest = to_chord_rest(ref_cr_seg->element(track));
        if (chord_rest && chord_rest->tuplet() && tick() != chord_rest->top_tuplet()->tick()) {
            return true;
        }
    }

    return false;
}

void Segment::swap_elements(track_idx_t i1, track_idx_t i2) {
    EngravingItem *e1 = element(i1);
    EngravingItem *e2 = element(i2);
    if (i1 != i2) {
        store_element(i1, e2);
        store_element(i2, e1);
    }
    if (e2) {
        e2->set_track(i1);
    }
    if (e1) {
        e1->set_track(i2);
    }
    trigger_layout();
}

PropertyValue Segment::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TICK: return tick_;
        case Pid::LEADING_SPACE: return extra_leading_space();
        case Pid::END_OF_MEASURE_CHANGE: return end_of_measure_change();
        default: return EngravingItem::get_property_impl(property_id);
    }
}

PropertyValue Segment::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::LEADING_SPACE: return 0.0_sp;
        default: return EngravingItem::property_default_impl(property_id);
    }
}

bool Segment::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::TICK: set_rtick(v.value<Fraction>()); break;
        case Pid::LEADING_SPACE:
            set_extra_leading_space(v.value<Spatium>());
            for (EngravingItem *e : elist()) {
                e->set_generated(false);
            }
            break;
        case Pid::END_OF_MEASURE_CHANGE: set_end_of_measure_change(v.to_bool()); break;
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

double Segment::width_in_staff(staff_idx_t staff_idx, SegmentType next_seg_type) const {
    const double seg_x = x();
    double next_seg_x = seg_x;

    Segment *next_seg = rendered_next_in_staff(staff_idx, next_seg_type);
    if (next_seg) {
        next_seg_x = next_seg->x();
    } else {
        Segment *last_seg = measure()->rendered_last_enabled();
        if (last_seg->segment_type() & next_seg_type) {
            next_seg_x = last_seg->x() + last_seg->width();
        } else {
            next_seg_x = last_seg->x();
        }
    }

    return next_seg_x - seg_x;
}

Fraction Segment::ticks_in_staff(staff_idx_t staff_idx) const {
    const Fraction seg_tick = tick();
    Fraction next_seg_tick = seg_tick;

    Segment *next_seg = next_in_staff(staff_idx, SegmentType::DURATION);
    if (next_seg) {
        next_seg_tick = next_seg->tick();
    } else {
        Segment *last_seg = measure()->last();
        next_seg_tick = last_seg->tick() + last_seg->ticks();
    }

    return next_seg_tick - seg_tick;
}

bool Segment::splits_tuplet() const {
    for (EngravingItem *e : elist()) {
        if (!e->is_chord_rest()) {
            continue;
        }
        // an outer tuplet's first element is the inner tuplet, not the chord or rest
        const DurationElement *el = to_chord_rest(e);
        for (const Tuplet *t = el->tuplet(); t; el = t, t = t->tuplet()) {
            if (el != t->elements().front()) {
                return true;
            }
        }
    }
    return false;
}

bool Segment::operator<(const Segment &s) const {
    if (this == &s) {
        return false;
    }
    const Fraction t1 = tick();
    const Fraction t2 = s.tick();
    if (t1 < t2) {
        return true;
    }
    if (t1 > t2) {
        return false;
    }
    const Measure *m1 = measure();
    const Measure *m2 = s.measure();
    if (m1 && m2 && seg_index_ != invalid_seg_index && s.seg_index_ != invalid_seg_index) {
        if (m1 == m2) {
            return seg_index_ < s.seg_index_;
        }
        if (m1->score() == m2->score() && m1->list_index() != MeasureBase::invalid_list_index &&
            m2->list_index() != MeasureBase::invalid_list_index) {
            return m1->list_index() < m2->list_index();
        }
    }
    if (!m1) {
        return false;
    }
    for (Segment *ns = next1(); ns && (ns->tick() == t2); ns = ns->next1()) {
        if (ns == &s) {
            return true;
        }
    }
    return false;
}

bool Segment::operator>(const Segment &s) const {
    if (this == &s) {
        return false;
    }
    const Fraction t1 = tick();
    const Fraction t2 = s.tick();
    if (t1 > t2) {
        return true;
    }
    if (t1 < t2) {
        return false;
    }
    const Measure *m1 = measure();
    const Measure *m2 = s.measure();
    if (m1 && m2 && seg_index_ != invalid_seg_index && s.seg_index_ != invalid_seg_index) {
        if (m1 == m2) {
            return seg_index_ > s.seg_index_;
        }
        if (m1->score() == m2->score() && m1->list_index() != MeasureBase::invalid_list_index &&
            m2->list_index() != MeasureBase::invalid_list_index) {
            return m1->list_index() > m2->list_index();
        }
    }
    if (!m1) {
        return false;
    }
    for (Segment *ns = prev1(); ns && (ns->tick() == t2); ns = ns->prev1()) {
        if (ns == &s) {
            return true;
        }
    }
    return false;
}

bool Segment::has_elements(track_idx_t min_track, track_idx_t max_track) const {
    if (ntracks_ == 0 || min_track > max_track || min_track >= ntracks_) {
        return false;
    }
    if (max_track >= ntracks_) {
        max_track = ntracks_ - 1;
    }
    const loia::usize first_word = min_track >> 6;
    const loia::usize last_word = max_track >> 6;
    const unsigned first_bit = static_cast<unsigned>(min_track & 63);
    const unsigned last_bit = static_cast<unsigned>(max_track & 63);
    const loia::u64 low_mask = ~loia::u64{0} << first_bit;
    const loia::u64 high_mask = ~loia::u64{0} >> (63 - last_bit);
    if (first_word == last_word) {
        return (elist_mask_[first_word] & low_mask & high_mask) != 0;
    }
    if ((elist_mask_[first_word] & low_mask) != 0) {
        return true;
    }
    for (loia::usize w = first_word + 1; w < last_word; ++w) {
        if (elist_mask_[w] != 0) {
            return true;
        }
    }
    return (elist_mask_[last_word] & high_mask) != 0;
}

///  return true if all elements in the segment are invisible

bool Segment::all_elements_invisible() const {
    if (is_type(SegmentType::TIME_TICK)) {
        return true;
    }

    if (is_type(SegmentType::BAR_LINE_TYPES | SegmentType::CHORD_REST)) {
        return false;
    }

    System *sys = system();
    for (staff_idx_t staff_idx = 0; staff_idx < score()->nstaves(); ++staff_idx) {
        Staff *staff = score()->staves()[staff_idx];
        if (!staff->visible()) {
            continue;
        }
        if (sys && staff_idx < sys->staves().size() && !sys->staves()[staff_idx]->show()) {
            continue;
        }
        track_idx_t end_track = staff_idx * ::mu::engraving::voices + ::mu::engraving::voices;
        for (track_idx_t track = staff_idx * ::mu::engraving::voices; track < end_track; ++track) {
            EngravingItem *e = effective_element(track);
            if (e && e->visible() && !muse::real_is_equal(e->width(), 0.0)) {
                return false;
            }
        }
    }

    return true;
}

///  return true if an annotation of type type or and element is found in the track range

bool Segment::has_annotation_or_element(ElementType type, track_idx_t min_track, track_idx_t max_track) const {
    for (const EngravingItem *e : annotations()) {
        if (e->type() == type && e->track() >= min_track && e->track() <= max_track) {
            return true;
        }
    }
    return has_elements(min_track, max_track);
}

bool Segment::has_annotation_or_element(staff_idx_t staff_idx) const {
    for (const EngravingItem *e : annotations()) {
        if (e->staff_idx() == staff_idx) {
            return true;
        }
    }
    return has_elements(staff_idx);
}

///  Returns the first found annotation of type type
///  or nullptr if nothing was found.

EngravingItem *Segment::find_annotation(ElementType type, track_idx_t min_track, track_idx_t max_track) const {
    for (EngravingItem *e : annotations()) {
        if (e->type() == type && e->track() >= min_track && e->track() <= max_track) {
            return e;
        }
    }
    return nullptr;
}

///  Returns the list of found annotations
///  or an empty list if nothing was found.

loia::Vec<EngravingItem *> Segment::find_annotations(ElementType type, track_idx_t min_track, track_idx_t max_track) const {
    loia::Vec<EngravingItem *> found;
    for (EngravingItem *e : annotations()) {
        if (e->type() == type && e->track() >= min_track && e->track() <= max_track) {
            found.push_back(e);
        }
    }
    return found;
}

void Segment::remove_annotation(EngravingItem *e) {
    if (!e || e->dom_id().is_null()) return;
    const ItemId target = EngravingObject::dom_handle(e);
    for (auto i = annotations_.begin(); i != annotations_.end(); ++i) {
        if (*i == target) {
            source_child_removed(*this, e);
            annotations_.erase(i);
            break;
        }
    }
}

void Segment::clear_annotations() {
    for (auto *e : annotations()) source_child_removed(*this, e);
    annotations_.clear();
}

void Segment::scan_elements_impl(loia::FnRef<void(EngravingItem *)> func) {
    bool scan_all_time_sigs = (is_type(SegmentType::TIME_SIG_TYPES) &&
                               style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() != TimeSigPlacement::NORMAL);
    for (loia::usize track = 0; track < score()->nstaves() * ::mu::engraving::voices; ++track) {
        loia::usize staff_idx = track / ::mu::engraving::voices;
        bool this_measure_visible = measure()->visible(staff_idx) && score()->staff(staff_idx)->layout_show();
        if (!scan_all_time_sigs && !this_measure_visible) {
            Measure *next_measure = measure()->next_measure();
            bool next_measure_visible = next_measure && next_measure->system() == measure()->system() && next_measure->visible(staff_idx) &&
                                        score()->staff(staff_idx)->layout_show();
            if (!((is_end_bar_line_type() && (next_measure_visible || measure()->is_cutaway_clef(staff_idx))) ||
                  (is_clef_type() && measure()->is_cutaway_clef(staff_idx)))) {
                track += ::mu::engraving::voices - 1;
                continue;
            }
        }
        EngravingItem *e = effective_element(track);
        if (e == 0) {
            continue;
        }
        e->scan_elements(func);
    }
    for (EngravingItem *e : rendered_annotations()) {
        if (!e->system_flag() && (!measure() || !measure()->visible(e->staff_idx()))) {
            continue;
        }
        e->scan_elements(func);
    }
}

//   returns the first non null element

EngravingItem *Segment::first_element_of_segment(staff_idx_t active_staff) const {
    if (is_time_tick_type()) {
        return nullptr;
    }

    for (auto *i : elist()) {
        if (i->staff_idx() == active_staff) {
            if (i->is_duration_element()) {
                DurationElement *de = to_duration_element(i);
                Tuplet *tuplet = de->tuplet();
                if (tuplet && de == tuplet->elements().front()) {
                    return tuplet;
                }
            }

            if (i->is_chord()) {
                Chord *chord = to_chord(i);
                return chord->first_grace_or_note();
            } else {
                return i;
            }
        }
    }
    return nullptr;
}

//   returns the next element after the given element

EngravingItem *Segment::next_element_of_segment(EngravingItem *e, staff_idx_t active_staff) const {
    for (loia::usize track = 0; track < score()->nstaves() * ::mu::engraving::voices - 1; ++track) {
        if (element(track) == 0) {
            continue;
        }
        EngravingItem *el = element(track);
        if (el == e) {
            EngravingItem *next = element(track + 1);
            while (track < score()->nstaves() * ::mu::engraving::voices - 1 && (!next || next->staff_idx() != active_staff)) {
                next = element(++track);
            }
            if (!next || next->staff_idx() != active_staff) {
                return nullptr;
            }
            if (next->is_chord()) {
                return to_chord(next)->notes().back();
            } else {
                return next;
            }
        }
        if (el->is_chord()) {
            loia::Vec<Note *> notes = to_chord(el)->notes().to_vec();
            auto i = loia::find(notes.begin(), notes.end(), e);
            if (i == notes.end()) {
                continue;
            }
            if (i != notes.begin()) {
                return *(i - 1);
            } else {
                EngravingItem *next_el = element(++track);
                while (track < score()->nstaves() * ::mu::engraving::voices - 1 && (!next_el || next_el->staff_idx() != active_staff)) {
                    next_el = element(++track);
                }
                if (!next_el || next_el->staff_idx() != active_staff) {
                    return nullptr;
                }
                if (next_el->is_chord()) {
                    return to_chord(next_el)->notes().back();
                }
                return next_el;
            }
        }
    }
    return nullptr;
}

EngravingItem *Segment::first_element(staff_idx_t staff_idx) const {
    static_assert(::mu::engraving::voices == 4);
    if (staff_idx >= (static_cast<loia::usize>(ntracks_) + ::mu::engraving::voices - 1) / ::mu::engraving::voices) {
        return nullptr;
    }
    const track_idx_t start_track = staff_idx * ::mu::engraving::voices;
    const loia::usize word = start_track >> 6;
    const unsigned shift = static_cast<unsigned>(start_track & 63);
    const loia::u64 nibble = elist_mask_[word] & (loia::u64{0xF} << shift);
    if (nibble == 0) {
        return nullptr;
    }
    const track_idx_t track = (word << 6) + static_cast<unsigned>(loia::countr_zero(nibble));
    return resolve(elist_[element_rank(track)]);
}

void Segment::create_shapes() {
    set_visible(false);
    has_pre_appended_shapes_ = false;
    for (loia::usize staff_idx = 0; staff_idx < score()->nstaves(); ++staff_idx) {
        create_shape(staff_idx);
    }
}

void Segment::create_shape(staff_idx_t staff_idx) {
    Shape &s = shapes_[staff_idx];
    s.clear();

    if (const System *system = this->system()) {
        const loia::Vec<SysStaff *> &staves = system->staves();

        if (staff_idx < staves.size() && !staves[staff_idx]->show()) {
            return;
        }
    }

    if (!score()->staff(staff_idx)->layout_show()) {
        return;
    }

    track_idx_t strack = staff_idx * ::mu::engraving::voices;
    track_idx_t etrack = strack + ::mu::engraving::voices;
    for_each_effective_element([&](EngravingItem *e) {
        track_idx_t effective_track = e->v_staff_idx() * ::mu::engraving::voices + e->voice();
        if (effective_track >= strack && effective_track < etrack) {
            set_visible(true);
            if (e->is_rest() && to_rest(e)->is_full_measure_rest() && measure()->has_rendered_voices(e->staff_idx())) {
                // A full measure rest in a measure with multiple voices must be ignored
                // Unless the measure is made of *only* full rests
                bool is_all_full_rests = true;
                for (track_idx_t track = strack; track < etrack; ++track) {
                    EngravingItem *element = effective_element(track);
                    if (element && !(element->is_rest() && to_rest(element)->is_full_measure_rest())) {
                        is_all_full_rests = false;
                        break;
                    }
                }
                if (!is_all_full_rests) {
                    return;
                }
            }
            if (e->is_mm_rest() || (e->is_measure_repeat() && to_measure_repeat(e)->num_measures() > 1)) {
                return;
            }
            if (e->add_to_skyline() || (e->is_chord_rest() && to_chord_rest(e)->lyrics().size() > 0)) {
                if (e->is_chord_rest()) {
                    rendering::score::LayoutContext ctx(score());
                    auto *cr = to_chord_rest(e);
                    rendering::score::ChordLayout::fill_shape(cr, cr->mutldata(), ctx.conf());
                }
                e->append_shape(s, (e->is_clef() ? e->ldata()->pos() : e->pos()) + e->staff_offset());
            }
            // Non-standard trills display a cue note that we must add to shape here
            if (e->is_chord()) {
                add_articulations_to_shape(to_chord(e), s);
            }
        }
    });

    for_each_rendered_annotation([&](EngravingItem *e) {
        if (!e || e->staff_idx() != staff_idx) {
            return;
        }

        set_visible(true);

        // Still include harmony attached to fret diagram
        if (e->is_fret_diagram() && !e->add_to_skyline() && to_fret_diagram(e)->harmony()) {
            e = to_harmony(to_fret_diagram(e)->harmony());
        }

        if (!e->add_to_skyline()) {
            return;
        }

        if (e->is_harmony() || e->is_fret_diagram()) {
            // TODO: eliminate once and for all this addHorizontalSpace hack [M.S.]
            PointF pos = e->pos();
            // Harmony attached to invisible fret diagram
            const EngravingItem *parent = e->layout_parent();
            if (e->is_harmony() && parent && parent->is_fret_diagram()) {
                pos += parent->pos();
            }
            RectF bbox = e->ldata()->bbox().translated(pos);
            if (Parenthesis *p = e->left_paren()) {
                bbox.unite(p->ldata()->bbox().translated(p->pos() + pos));
            }
            if (Parenthesis *p = e->right_paren()) {
                bbox.unite(p->ldata()->bbox().translated(p->pos() + pos));
            }
            s.add_horizontal_spacing(e, bbox.left(), bbox.right());
            if (e->is_fret_diagram()) {
                if (Harmony *harmony = to_fret_diagram(e)->harmony()) {
                    RectF harm_bbox = harmony->ldata()->bbox().translated(harmony->pos() + e->pos());
                    if (Parenthesis *p = harmony->left_paren()) {
                        harm_bbox.unite(p->ldata()->bbox().translated(p->pos() + harmony->pos() + e->pos()));
                    }
                    if (Parenthesis *p = harmony->right_paren()) {
                        harm_bbox.unite(p->ldata()->bbox().translated(p->pos() + harmony->pos() + e->pos()));
                    }
                    s.add_horizontal_spacing(harmony, harm_bbox.left(), harm_bbox.right());
                }
            }
        } else if (!e->is_rehearsal_mark() && !e->is_fret_diagram() && !e->is_harmony() && !e->is_tempo_text() && !e->is_dynamic() &&
                   !e->is_expression() && !e->is_figured_bass() && !e->is_symbol() && !e->is_f_symbol() && !e->is_system_text() &&
                   !e->is_triplet_feel() && !e->is_instrument_change() && !e->is_articulation_family() && !e->is_staff_text() &&
                   !e->is_harp_pedal_diagram() && !e->is_play_tech_annotation() && !e->is_capo() && !e->is_string_tunings() &&
                   !e->is_play_count_text()) {
            // annotations added here are candidates for collision detection
            e->append_shape(s, e->pos() + e->staff_offset());
        }
    });

    if (has_pre_appended_items()) {
        for (track_idx_t track = strack; track < etrack; ++track) {
            if (GraceNotesGroup *group = pre_appended_item(track)) {
                group->add_to_shape();
            }
        }
    }
}

void Segment::add_articulations_to_shape(const Chord *chord, Shape &shape) {
    auto add_tapping_half_slur_to_shape = [&](const TappingHalfSlurData &slur) {
        Shape slur_seg_shape = slur.seg.shape;
        // Semi-hack: we don't know the exact position at this stage, but we know that it
        // must end approx on the center of the notehead
        Note *note = slur.up ? chord->up_note() : chord->down_note();
        double approx_pos_x = chord->x() + note->x() + 0.5 * note->head_width() - slur_seg_shape.right();
        slur_seg_shape.translate_x(approx_pos_x);
        shape.add(slur_seg_shape);
    };

    for (Articulation *art : chord->articulations()) {
        if (art->is_ornament() || !art->add_to_skyline()) {
            continue;
        }
        art->append_shape(shape, art->pos() + chord->pos());
        if (art->is_tapping()) {
            if (const TappingHalfSlurData *half_slur = to_tapping(art)->half_slur_above()) {
                add_tapping_half_slur_to_shape(*half_slur);
            }
            if (const TappingHalfSlurData *half_slur = to_tapping(art)->half_slur_below()) {
                add_tapping_half_slur_to_shape(*half_slur);
            }
        }
    }

    Ornament *ornament = chord->find_ornament();
    if (ornament) {
        Chord *cue_note_chord = ornament->cue_note_chord();
        if (cue_note_chord && cue_note_chord->up_note()->add_to_skyline()) {
            cue_note_chord->append_shape(shape, cue_note_chord->pos() + cue_note_chord->staff_offset());
        }
    }
}

//    calculate minimum distance needed to the right

double Segment::min_right() const {
    double distance = 0.0;
    for (const Shape &shape : shapes()) {
        for (const auto &element : shape.elements()) {
            if (element.item() && element.item()->is_articulation_or_fermata()) continue;
            distance = loia::max(distance, element.right());
        }
    }
    return distance;
}

double Segment::min_left() const {
    double distance = loia::max_value<double>();
    for (const Shape &shape : shapes()) {
        for (const auto &element : shape.elements()) {
            if (muse::real_is_null(element.height())) continue;
            if (const auto *item = element.item(); item && (item->is_articulation_or_fermata() || item->is_fingering())) continue;
            distance = loia::min(distance, element.left());
        }
    }
    return distance != loia::max_value<double>() ? -distance : 0.0;
}

void Segment::set_spacing(double val) { spacing_ = val; }

double Segment::spacing() const { return spacing_; }

bool Segment::has_time_sig_above_staves() const {
    return is_type(SegmentType::TIME_SIG_TYPES) &&
           style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() == TimeSigPlacement::ABOVE_STAVES;
}

bool Segment::make_space_for_time_sig_above_staves() const {
    bool make_space = style().style_b(Sid::TIME_SIG_CENTER_ON_BARLINE) ?
                          style().style_v(Sid::TIME_SIG_VS_MARGIN_CENTERED).value<TimeSigVSMargin>() == TimeSigVSMargin::CREATE_SPACE :
                          style().style_v(Sid::TIME_SIG_VS_MARGIN_NON_CENTERED).value<TimeSigVSMargin>() == TimeSigVSMargin::CREATE_SPACE;
    return has_time_sig_above_staves() && make_space;
}

bool Segment::has_time_sig_across_staves() const {
    return is_type(SegmentType::TIME_SIG_TYPES) &&
           style().style_v(Sid::TIME_SIG_PLACEMENT).value<TimeSigPlacement>() == TimeSigPlacement::ACROSS_STAVES;
}

bool Segment::can_write_spanner_start_end(track_idx_t track, const Spanner *spanner) const {
    staff_idx_t staff_idx = track2staff(track);
    if (is_chord_rest_type() && (element(track) || (!spanner->is_voice_specific() && has_elements(staff_idx)))) {
        return true;
    }

    if (is_time_tick_type()) {
        Segment *cr_seg_at_same_tick =
            score()->tick2segment(tick(), true, SegmentType::CHORD_REST, style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS));
        if (!cr_seg_at_same_tick || !cr_seg_at_same_tick->can_write_spanner_start_end(track, spanner)) {
            return true;
        }
    }

    return score()->last_measure()->last() == this;
}

double Segment::elements_top_offset_from_skyline(staff_idx_t staff_index) const {
    System *segment_system = measure()->system();
    SysStaff *staff_system = segment_system ? segment_system->staff(staff_index) : nullptr;

    if (!staff_system) {
        return 0;
    }

    SkylineLine north = staff_system->skyline().north();
    int top_offset = loia::max_value<int>();
    for (const ShapeElement &element : north.elements()) {
        Segment *seg = rendered_prev1_enabled();
        if (!seg) {
            continue;
        }
        bool ok = seg->page_pos().x() <= element.left() && element.left() <= page_pos().x();
        if (!ok) {
            continue;
        }

        if (element.top() < top_offset) {
            top_offset = element.top();
        }
    }

    if (top_offset == loia::max_value<int>()) {
        top_offset = 0;
    }

    return top_offset;
}

double Segment::elements_bottom_offset_from_skyline(staff_idx_t staff_index) const {
    System *segment_system = measure()->system();
    SysStaff *staff_system = segment_system ? segment_system->staff(staff_index) : nullptr;

    if (!staff_system) {
        return 0;
    }

    SkylineLine south = staff_system->skyline().south();
    int bottom_offset = loia::min_value<int>();
    for (const ShapeElement &element : south.elements()) {
        Segment *seg = rendered_prev1_enabled();
        if (!seg) {
            continue;
        }
        bool ok = seg->page_pos().x() <= element.left() && element.left() <= page_pos().x();
        if (!ok) {
            continue;
        }

        if (element.bottom() > bottom_offset) {
            bottom_offset = element.bottom();
        }
    }

    if (bottom_offset == loia::min_value<int>()) {
        bottom_offset = staff_system->bbox().height();
    }

    return bottom_offset;
}

// returns the shortest chordRest of a segment. IMPORTANT:
// this is not the same as the ticks() of the segment. The
// actual duration of the segment may be shorter than its
// shortest chordRest. Invisible chordRests are ignored.
Fraction Segment::shortest_chord_rest() const {
    Fraction shortest = measure()->ticks(); // Initializing at the highest possible value ( = time signature of the measure)
    Fraction cur = measure()->ticks();
    for (auto elem : effective_elements()) {
        if (!elem || !elem->staff()->layout_show() || !elem->is_chord_rest() || (elem->is_rest() && to_rest(elem)->is_gap()) ||
            (!elem->visible() &&
             measure()->has_rendered_voices(elem->staff_idx(), measure()->tick(), measure()->ticks(), /*considerInvisible*/ true))) {
            continue;
        }
        cur = to_chord_rest(elem)->actual_ticks();
        LOIA_DEBUG_ASSERT(cur.is_not_zero());
        if (cur < shortest) {
            shortest = cur;
        }
    }
    return shortest;
}

bool Segment::has_accidentals() const {
    if (!is_chord_rest_type()) {
        return false;
    }
    for (EngravingItem *e : effective_elements()) {
        if (!e || !e->is_chord() || (e->staff() && !e->staff()->layout_show())) {
            continue;
        }
        for (Note *note : to_chord(e)->notes()) {
            if (note->accidental() && note->accidental()->add_to_skyline()) {
                return true;
            }
        }
    }
    return false;
}

bool Segment::goes_before(const Segment *next_segment, bool rendered) const {
    Measure *meas = measure();
    Measure *prev_measure = meas->prev_measure();
    const bool this_measure_is_start_repeat = meas->repeat_start();
    const bool prev_measure_is_end_repeat = prev_measure ? prev_measure->repeat_end() : false;

    bool this_is_clef = is_clef_type();
    bool next_is_clef = next_segment->is_clef_type();
    bool this_is_barline = is_type(SegmentType::BAR_LINE | SegmentType::END_BAR_LINE | SegmentType::START_REPEAT_BAR_LINE);
    bool next_is_barline = next_segment->is_type(SegmentType::BAR_LINE | SegmentType::END_BAR_LINE | SegmentType::START_REPEAT_BAR_LINE);

    bool this_is_start_repeat = is_start_repeat_bar_line_type();
    bool next_is_start_repeat = next_segment->is_start_repeat_bar_line_type();
    bool this_is_key_sig = is_key_sig_type();
    bool this_is_time_sig = is_time_sig_type();
    bool next_is_key_sig = next_segment->is_key_sig_type();
    bool next_is_time_sig = next_segment->is_time_sig_type();

    // Place non header clefs AFTER header clefs, key signatures, time signatures
    bool first_system_measure = meas->find_segment_r(SegmentType::HEADER_CLEF, Fraction(0, 1));
    if (rendered && !first_system_measure) {
        for (auto *output : meas->ldata()->segments) {
            if (output->is_header_clef_type() && output->rtick().is_zero()) {
                first_system_measure = true;
                break;
            }
        }
    }
    bool this_is_header = is_header_clef_type() || (rtick() == Fraction(0, 1) && first_system_measure && !this_is_clef);
    bool next_is_header =
        next_segment->is_header_clef_type() || (next_segment->rtick() == Fraction(0, 1) && first_system_measure && !next_is_clef);

    bool this_is_end_of_measure = rendered && !ldata()->display_copies.empty() ? rtick() == meas->ticks() : end_of_measure_change();

    // Place segments in correct place when "Place all changes before the barline" is enabled
    if (this_is_end_of_measure && next_segment->tick() != meas->end_tick()) {
        return false;
    }

    if (this_is_end_of_measure && next_is_barline) {
        return true;
    }

    // Place key signatures and time signatures in correct place when "Allow changes between end-start repeats" is enabled
    if ((this_is_key_sig || this_is_time_sig || this_is_clef) && next_is_start_repeat && this_measure_is_start_repeat &&
        prev_measure_is_end_repeat) {
        return style().style_b(Sid::CHANGES_BETWEEN_END_START_REPEAT);
    }
    if ((next_is_key_sig || next_is_time_sig || next_is_clef) && this_is_start_repeat && this_measure_is_start_repeat &&
        prev_measure_is_end_repeat) {
        return !style().style_b(Sid::CHANGES_BETWEEN_END_START_REPEAT);
    }

    if (this_is_clef && next_is_barline) {
        ClefToBarlinePosition clef_pos = ClefToBarlinePosition::AUTO;
        auto check_clef = [&](EngravingItem *item) {
            if (item && item->is_clef()) {
                clef_pos = to_clef(item)->clef_to_barline_position();
                return true;
            }
            return false;
        };
        if (rendered) {
            any_effective_element(check_clef);
        } else {
            for (EngravingItem *item : elist()) {
                if (check_clef(item)) break;
            }
        }
        return clef_pos != ClefToBarlinePosition::AFTER;
    }

    if (this_is_barline && next_is_clef) {
        ClefToBarlinePosition clef_pos = ClefToBarlinePosition::AUTO;
        auto check_clef = [&](EngravingItem *item) {
            if (item && item->is_clef()) {
                clef_pos = to_clef(item)->clef_to_barline_position();
                return true;
            }
            return false;
        };
        if (rendered) {
            next_segment->any_effective_element(check_clef);
        } else {
            for (EngravingItem *item : next_segment->elist()) {
                if (check_clef(item)) break;
            }
        }
        return clef_pos == ClefToBarlinePosition::AFTER;
    }

    if (this_is_clef && (next_is_key_sig || next_is_time_sig) && rtick() == Fraction(0, 1) && next_segment->rtick() == Fraction(0, 1) &&
        !next_is_header && this_measure_is_start_repeat && prev_measure_is_end_repeat) {
        // Between repeats
        return true;
    }

    if ((this_is_key_sig || this_is_time_sig) && next_is_clef && rtick() == Fraction(0, 1) && next_segment->rtick() == Fraction(0, 1) &&
        !this_is_header && this_measure_is_start_repeat && prev_measure_is_end_repeat) {
        // Between repeats
        return false;
    }

    return segment_type() < next_segment->segment_type();
}
} // namespace mu::engraving

bool Segment::rendered_is_before(const Segment *other) const {
    if (!other) return false;
    if (tick() != other->tick() || measure() != other->measure()) return is_before(other);
    return goes_before(other, true);
}
