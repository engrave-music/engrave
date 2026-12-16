module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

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

//---------------------------------------------------------
//   MeasureBase
//---------------------------------------------------------

MeasureBase::MeasureBase(const ElementType &type, Score *parent) : EngravingItem(type, parent) {}

void MeasureBase::set_ownership_parent(Score *score) {
    before_write();
    EngravingItem::set_ownership_parent(score);
}

void MeasureBase::set_ownership_parent(Box *box) {
    before_write();
    EngravingItem::set_ownership_parent(box);
}

EngravingItem *MeasureBase::layout_parent_impl() const {
    if (auto *placed = system()) {
        return placed;
    }
    // e.g. a horizontal frame nested inside a vertical frame is placed within its parent frame
    return EngravingItem::layout_parent_impl();
}

MeasureBase::MeasureBase(const MeasureBase &m) : MeasureBase(m.type(), m) {}

MeasureBase::MeasureBase(ElementType type, const MeasureBase &m) : EngravingItem(type, m) {
    tick_ = m.tick_;

    if (is_tx_snapshot_active()) {
        len_ = m.len_;
        list_index_ = m.list_index_;
        el_ = m.el_;
        return;
    }

    // Attach cloned children directly without dispatching trigger_layout() before
    // any derived Measure/Box subobject has been constructed. Break flags were
    // already copied by EngravingItem(type, m).
    for (EngravingItem *e : m.el()) {
        EngravingItem *cloned = e->clone();
        if (cloned->ownership_parent() != this) {
            cloned->set_ownership_parent(this);
        }
        LOIA_DEBUG_ASSERT(!cloned->dom_id().is_null());
        el_.push_back(EngravingObject::dom_handle(cloned));
        source_child_added(*this, cloned);
        cloned->added();
    }
}

void MeasureBase::add_layout_element(EngravingItem *e) {
    before_write();
    LOIA_DEBUG_ASSERT(e && !e->dom_id().is_null());
    el_.push_back(EngravingObject::dom_handle(e));
}

bool MeasureBase::remove_layout_element(EngravingItem *e) {
    before_write();
    return e && !e->dom_id().is_null() && engrave::base::remove(el_, EngravingObject::dom_handle(e));
}

//---------------------------------------------------------
//   clearElements
//---------------------------------------------------------

void MeasureBase::clear_elements() {
    before_write();
    loia::Vec<ItemId> owned = loia::move(el_);
    el_.clear();
    for (ItemId id : owned) {
        delete resolve(id);
    }
}

//---------------------------------------------------------
//   takeElements
//---------------------------------------------------------

ElementList MeasureBase::take_elements() {
    ElementList taken;
    taken.reserve(el_.size());
    for (ItemId id : el_) {
        if (EngravingItem *item = resolve(id)) {
            source_child_removed(*this, item);
            taken.push_back(item);
        }
    }
    el_.clear();
    return taken;
}

//---------------------------------------------------------
//   setScore
//---------------------------------------------------------

void MeasureBase::set_score_impl(Score *score) {
    Score *old_score = this->score();
    EngravingItem::set_score_impl(score);
    Score *resolver = score ? score : old_score;
    for (ItemId id : el_) {
        if (EngravingItem *e = resolve_dom_handle(resolver, id)) {
            e->set_score(score);
        }
    }
}

//---------------------------------------------------------
//   MeasureBase
//---------------------------------------------------------

MeasureBase::~MeasureBase() {
    if (has_layout_data()) {
        if (auto *placed = system()) placed->remove_measure(this);
    }
    loia::Vec<ItemId> owned = loia::move(el_);
    el_.clear();
    for (ItemId id : owned) {
        delete resolve(id);
    }
}

System *MeasureBase::prev_non_v_box_system() const {
    const System *curr_system = system();
    const MeasureBase *first_in_curr_system = curr_system ? curr_system->first() : nullptr;
    IF_ASSERT_FAILED(first_in_curr_system) { return nullptr; }

    // TODO: This logic is coupled to moveMeasureToPrevSystem - it should be possible to
    // move a MeasureBase from below a VBox (or n VBoxes) to above. Once that's achieved,
    // we can remove lastIsValid and simply iterate until we find a "non VBox system"...
    const MeasureBase *last_in_prev_system = first_in_curr_system->prev_mm();
    const bool last_is_valid = last_in_prev_system && !last_in_prev_system->is_v_box_base();

    return last_is_valid ? last_in_prev_system->system() : nullptr;
}

System *MeasureBase::next_non_v_box_system() const {
    const System *curr_system = system();
    const MeasureBase *last_in_curr_system = curr_system ? curr_system->last() : nullptr;
    IF_ASSERT_FAILED(last_in_curr_system) { return nullptr; }

    // TODO: This logic is coupled to moveMeasureToNextSystem - it should be possible to
    // move a MeasureBase from above a VBox (or n VBoxes) to below. Once that's achieved,
    // we can remove firstIsValid and simply iterate until we find a "non VBox system"...
    const MeasureBase *first_in_next_system = last_in_curr_system->next_mm();
    const bool first_is_valid = first_in_next_system && !first_in_next_system->is_v_box_base();

    return first_is_valid ? first_in_next_system->system() : nullptr;
}

Page *MeasureBase::page() const { return system() ? system()->page() : nullptr; }

Page *MeasureBase::prev_page() const {
    Page *cur_page = page();
    IF_ASSERT_FAILED(cur_page) { return nullptr; }

    Page *prev_page = cur_page;
    for (const MeasureBase *mb = this; mb && prev_page == cur_page; mb = mb->prev_mm()) {
        prev_page = mb->system()->page();
    }

    return prev_page != cur_page ? prev_page : nullptr;
}

Page *MeasureBase::next_page() const {
    Page *cur_page = page();
    IF_ASSERT_FAILED(cur_page) { return nullptr; }

    Page *next_page = cur_page;
    for (const MeasureBase *mb = this; mb && next_page == cur_page; mb = mb->next_mm()) {
        next_page = mb->system()->page();
    }

    return next_page != cur_page ? next_page : nullptr;
}

//---------------------------------------------------------
//   add
///   Add new EngravingItem \a el to MeasureBase
//---------------------------------------------------------

void MeasureBase::add_impl(EngravingItem *e) {
    before_write();
    if (e->ownership_parent() != this) {
        e->set_ownership_parent(this);
    }

    LOIA_DEBUG_ASSERT(!e->dom_id().is_null());
    el_.push_back(EngravingObject::dom_handle(e));
    source_child_added(*this, e);
    if (e->is_layout_break())
        sync_break_flags(to_layout_break(e)->is_section_break());
    else
        trigger_layout();
    e->added();
}

//---------------------------------------------------------
//   remove
///   Remove EngravingItem \a el from MeasureBase.
//---------------------------------------------------------

void MeasureBase::remove_impl(EngravingItem *el) {
    before_write();
    if (!el || el->dom_id().is_null() || !engrave::base::remove(el_, EngravingObject::dom_handle(el))) {
        LOGD("MeasureBase(%p)::remove(%s,%p) not found", this, el->type_name(), el);
    } else {
        source_child_removed(*this, el);
        el->removed();
    }

    if (el->is_layout_break()) {
        sync_break_flags(to_layout_break(el)->is_section_break());
    } else {
        trigger_layout();
        if (next()) next()->trigger_layout();
    }
}

//---------------------------------------------------------
//   nextMeasure
//---------------------------------------------------------

MeasureBase *MeasureBase::next() const {
    if (list_index_ != invalid_list_index) {
        Score *s = score_;
        if (!s) return nullptr;
        const auto &ids = s->measures()->item_ids();
        const loia::u32 next_idx = list_index_ + 1;
        if (next_idx < ids.size() && ids[list_index_] == dom_handle<MeasureBase>()) {
            return s->resolve(ids[next_idx]);
        }
        return nullptr;
    }
    if (is_measure() && to_measure(this)->is_mm_rest()) {
        const Measure *l = to_measure(this)->mm_rest_last();
        if (!l) return nullptr;
        return score()->layout_options().is_show_v_box ? l->next() : l->next_measure();
    }
    return nullptr;
}

MeasureBase *MeasureBase::prev() const {
    if (list_index_ != invalid_list_index) {
        Score *s = score_;
        if (!s) return nullptr;
        const auto &ids = s->measures()->item_ids();
        if (list_index_ > 0 && list_index_ < ids.size() && ids[list_index_] == dom_handle<MeasureBase>()) {
            return s->resolve(ids[list_index_ - 1]);
        }
        return nullptr;
    }
    if (is_measure() && to_measure(this)->is_mm_rest()) {
        const Measure *f = to_measure(this)->mm_rest_first();
        return f ? f->prev() : nullptr;
    }
    return nullptr;
}

Measure *MeasureBase::next_measure() const {
    if (list_index_ == invalid_list_index) {
        // A display-only multi-measure rest is outside the authored list.
        auto *base = next();
        return !base || base->is_measure() ? to_measure(base) : base->next_measure();
    }
    if (!score_) return nullptr;
    auto &list = *score_->measures();
    const auto &ids = list.item_ids();
    if (list_index_ >= ids.size() || ids[list_index_] != dom_handle<MeasureBase>()) return nullptr;
    return list.view<Measure>().from(list_index_ + 1).first();
}

//---------------------------------------------------------
//   nextMeasureMM
//---------------------------------------------------------

Measure *MeasureBase::next_measure_mm() const {
    Measure *mm = next_measure();
    if (mm && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) && mm->has_mm_rest()) {
        return mm->mm_rest();
    }
    return mm;
}

//---------------------------------------------------------
//   prevMeasure
//---------------------------------------------------------

Measure *MeasureBase::prev_measure() const {
    if (list_index_ == invalid_list_index) {
        // A display-only multi-measure rest is outside the authored list.
        auto *base = prev();
        return !base || base->is_measure() ? to_measure(base) : base->prev_measure();
    }
    if (!score_) return nullptr;
    auto &list = *score_->measures();
    const auto &ids = list.item_ids();
    if (list_index_ >= ids.size() || ids[list_index_] != dom_handle<MeasureBase>()) return nullptr;
    return list.view<Measure>().until(list_index_).last();
}

//---------------------------------------------------------
//   prevMeasureMM
//---------------------------------------------------------

Measure *MeasureBase::prev_measure_mm() const {
    Measure *m = prev_measure();
    if (m) {
        return m->covering_mm_rest_or_this();
    }

    return nullptr;
}

const MeasureBase *MeasureBase::mb_with_preceding_section_break() const {
    // we're trying to find the MeasureBase that determines
    // if the next one after this starts a new section
    // if this is a measure, it's the one that determines this
    // but if it is a frame, we may need to look backwards
    const MeasureBase *mb = this;
    while (mb && !mb->is_measure() && !mb->section_break()) {
        mb = mb->prev();
    }
    return mb;
}

//---------------------------------------------------------
//   pause
//---------------------------------------------------------

double MeasureBase::pause() const {
    const LayoutBreak *layout_break = section_break_element();
    return layout_break ? layout_break->pause() : 0.0;
}

//---------------------------------------------------------
//   top
//---------------------------------------------------------

template <typename MB>
static MB *top_measure_base(MB *mb) {
    while (mb->ownership_parent()) {
        if (mb->ownership_parent()->is_measure_base()) {
            mb = to_measure_base(mb->ownership_parent());
        } else {
            break;
        }
    }
    return mb;
}

MeasureBase *MeasureBase::top() { return top_measure_base(this); }

const MeasureBase *MeasureBase::top() const { return top_measure_base(this); }

//---------------------------------------------------------
//   getInScore
//---------------------------------------------------------

MeasureBase *MeasureBase::get_in_score(Score *score, bool use_next_measure_fallback) {
    MeasureBase *new_mb = nullptr;
    if (!is_measure() && !exclude_from_other_parts()) {
        for (auto e : link_list()) {
            if (e->score() == score) {
                new_mb = to_measure_base(e);
                break;
            }
        }
    }
    if (is_measure() || (!new_mb && use_next_measure_fallback)) {
        new_mb = score->tick2measure(tick());
    }
    if (!new_mb) {
        LOGD("measure base not found in score");
    }
    return new_mb;
}

//---------------------------------------------------------
//   tick
//---------------------------------------------------------

Fraction MeasureBase::tick_impl() const {
    const MeasureBase *mb = top();
    return mb ? mb->tick_ : Fraction(-1, 1);
}

void MeasureBase::set_tick(const Fraction &f) {
    before_write();
    if (!tick_.identical(f)) {
        record_timeline_write(*this);
        record_rhythm_write(*this);
    }
    if (tick_ != f) touch_source_subtree(*this);
    tick_ = f;
    if (list_index_ != invalid_list_index && score()) {
        MeasureBaseList *ml = score()->measures();
        if (list_index_ < ml->item_ids().size() && ml->item_ids()[list_index_] == dom_handle<MeasureBase>()) {
            ml->sync_tick(list_index_, tick_.ticks());
        }
    }
}

void MeasureBase::move_ticks(const Fraction &diff) {
    if (is_measure()) {
        to_measure(this)->move_ticks_impl(diff);
        return;
    }
    set_tick(tick() + diff);
}

void MeasureBase::compute_min_width() {
    if (is_h_box()) {
        to_h_box(this)->compute_min_width_impl();
    }
}

//---------------------------------------------------------
//   triggerLayout
//---------------------------------------------------------

void MeasureBase::trigger_layout_impl() {
    // for measurebases within other measurebases (e.g., hbox within vbox), use top level
    const MeasureBase *mb = top();
    // avoid triggering layout before getting added to a score
    if (mb->prev() || mb->next()) {
        score()->set_layout(mb->tick(), engrave::base::nidx, mb);
    }
}

//---------------------------------------------------------
//   scanElements
//---------------------------------------------------------

void MeasureBase::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const {
    if (is_measure()) {
        for (EngravingItem *e : el()) {
            staff_idx_t staff_idx = e->staff_idx();
            if (staff_idx != engrave::base::nidx && staff_idx >= score()->staves().size()) {
                LOGD("MeasureBase::scanElements: bad staffIdx %zu in element %s", staff_idx, e->type_name());
            }
            if ((e->track() == engrave::base::nidx) || e->system_flag() || to_measure(this)->visible(staff_idx)) {
                e->scan_elements(func);
            }
        }
    } else {
        for (EngravingItem *e : el()) {
            e->scan_elements(func);
        }
    }
    if (is_box()) {
        func(this);
    }
}

void MeasureBase::sync_break_flags(bool section_changed) {
    const bool was_section = section_break();
    bool line = false;
    bool page = false;
    bool section = false;
    bool no_break = false;
    for (const auto *item : el()) {
        if (!item->is_layout_break()) continue;
        const auto *br = to_layout_break(item);
        line |= br->is_line_break();
        page |= br->is_page_break();
        section |= br->is_section_break();
        no_break |= br->is_no_break();
    }
    set_line_break(line);
    set_page_break(page);
    set_section_break(section);
    set_no_break(no_break);
    if (section_changed || section != was_section) {
        score()->invalidate_repeat_list();
        trigger_layout_to_end();
    }
    trigger_layout();
    if (next()) next()->trigger_layout();
}

void MeasureBase::change_break(bool v, LayoutBreakType type) {
    before_write();
    MeasureBase *mb = (is_measure() && to_measure(this)->is_mm_rest()) ? to_measure(this)->mm_rest_last() : this;
    loia::Vec<EngravingItem *> remove;
    bool present = false;
    for (auto *item : mb->el()) {
        if (!item->is_layout_break()) continue;
        const auto existing = to_layout_break(item)->layout_break_type();
        present |= existing == type;
        if ((!v && existing == type) || (v && existing != type && !breaks_coexist(existing, type))) remove.push_back(item);
    }
    for (auto *item : remove) {
        if (!v && score()->is_master() && type == LayoutBreakType::SECTION) {
            loia::Vec<LayoutBreak *> linked_sections;
            for (auto *linked : item->link_list()) {
                if (linked == item || !linked->is_layout_break()) continue;
                auto *lb = to_layout_break(linked);
                if (lb->is_section_break() && lb->is_property_linked_to_master(Pid::LAYOUT_BREAK)) linked_sections.push_back(lb);
            }
            // Removal disconnects links, so collect the eligible copies first.
            for (auto *lb : linked_sections) lb->score()->remove_element_linked(lb, false);
        }
        score()->remove_element_linked(item, false);
    }
    if (v && !present) {
        auto *lb = Factory::create_layout_break(mb);
        lb->set_layout_break_type(type);
        lb->set_track(0);
        score()->add_element_linked(lb);
    }
}

void MeasureBase::move_break(MeasureBase &to, LayoutBreakType type) {
    MeasureBase *from = (is_measure() && to_measure(this)->is_mm_rest()) ? to_measure(this)->mm_rest_last() : this;
    MeasureBase *dest = (to.is_measure() && to_measure(&to)->is_mm_rest()) ? to_measure(&to)->mm_rest_last() : &to;
    if (!from || !dest || from == dest || from->score() != dest->score()) return;

    LayoutBreak *moving = nullptr;
    for (auto *item : from->el()) {
        if (item->is_layout_break() && to_layout_break(item)->layout_break_type() == type) {
            moving = to_layout_break(item);
            break;
        }
    }
    if (!moving) return;

    bool dest_has_same = false;
    loia::Vec<EngravingItem *> conflicts;
    for (auto *item : dest->el()) {
        if (!item->is_layout_break()) continue;
        const auto existing = to_layout_break(item)->layout_break_type();
        if (existing == type)
            dest_has_same = true;
        else if (!breaks_coexist(existing, type))
            conflicts.push_back(item);
    }
    if (dest_has_same) {
        from->change_break(false, type);
        return;
    }
    loia::Vec<loia::Pair<MeasureBase *, MeasureBase *>> linked_moves;
    if (type == LayoutBreakType::SECTION && score()->is_master()) {
        for (auto *linked : moving->link_list()) {
            if (linked == moving || !linked->is_layout_break() || linked->score()->is_master()) continue;
            auto *copy = to_layout_break(linked);
            if (!copy->is_section_break() || !copy->is_property_linked_to_master(Pid::LAYOUT_BREAK)) continue;
            auto *source = from->get_in_score(copy->score());
            auto *target = dest->get_in_score(copy->score());
            if (source && target && source->section_break_element() == copy) linked_moves.emplace_back(source, target);
        }
    }
    for (auto *item : conflicts) score()->remove_element_linked(item, false);

    note_change(from);
    note_change(dest);
    note_change(moving);
    from->remove(moving);
    moving->set_ownership_parent(dest);
    dest->add(moving);
    for (const auto &[source, target] : linked_moves) source->move_break(*target, type);
}

void MeasureBase::cleanup_layout_breaks(bool undo) {
    loia::Vec<EngravingItem *> retained;
    loia::Vec<EngravingItem *> to_delete;
    for (auto *e : el()) {
        if (!e->is_layout_break()) continue;
        const auto incoming = to_layout_break(e)->layout_break_type();
        // Import order determines precedence, independently of the cached flags.
        retained.erase_if([&](auto *previous) {
            if (breaks_coexist(to_layout_break(previous)->layout_break_type(), incoming)) return false;
            to_delete.push_back(previous);
            return true;
        });
        retained.push_back(e);
    }
    for (EngravingItem *e : to_delete) {
        if (undo) {
            score()->remove_element_linked(e, false);
        } else {
            remove(e);
            delete e;
        }
    }
}

//---------------------------------------------------------
//   nextMM
//---------------------------------------------------------

MeasureBase *MeasureBase::next_mm() const {
    MeasureBase *n = next();
    if (n && n->is_measure() && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) && to_measure(n)->has_mm_rest()) {
        return to_measure(n)->mm_rest();
    }
    return n;
}

//---------------------------------------------------------
//   prevMM
//---------------------------------------------------------

MeasureBase *MeasureBase::prev_mm() const {
    MeasureBase *p = prev();
    if (p && p->is_measure() && style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
        return to_measure(p)->covering_mm_rest_or_this();
    }
    return p;
}

//---------------------------------------------------------
//   index
//---------------------------------------------------------

int MeasureBase::index() const {
    const MeasureBase *target = this;
    if (is_measure() && to_measure(this)->is_mm_rest()) {
        target = to_measure(this)->mm_rest_first();
        if (!target) return -1;
    }
    if (target->list_index_ == invalid_list_index) return -1;
    const Score *s = score();
    if (!s) return -1;
    const auto &ids = s->measures()->item_ids();
    if (target->list_index_ < ids.size() && ids[target->list_index_] == target->dom_handle<MeasureBase>()) {
        return static_cast<int>(target->list_index_);
    }
    return -1;
}

//---------------------------------------------------------
//   measureIndex
//    returns index of measure counting only Measures but
//    skipping other MeasureBase descendants
//---------------------------------------------------------

int MeasureBase::measure_index() const {
    int idx = 0;
    const MeasureBase *m = score()->first_measure();
    const Measure *mm_rest_first = nullptr;
    if (is_measure() && to_measure(this)->is_mm_rest()) {
        mm_rest_first = to_measure(this)->mm_rest_first();
    }
    while (m) {
        if (m == this || m == mm_rest_first) {
            return idx;
        }
        m = m->next();
        if (m && m->is_measure()) {
            ++idx;
        }
    }
    return -1;
}

bool MeasureBase::is_before_impl(const EngravingItem *other) const {
    if (other->is_measure_base()) {
        const MeasureBase *other_mb = to_measure_base(other);
        return is_before(other_mb);
    }

    return EngravingItem::is_before_impl(other);
}

bool MeasureBase::is_before(const MeasureBase *other) const {
    if (this == other) {
        return false;
    }

    Fraction other_tick = other->tick();
    if (other_tick != tick_) {
        return tick_ < other_tick;
    }

    const bool this_is_mm_rest = is_measure() && to_measure(this)->is_mm_rest();
    const bool other_is_mm_rest = other->is_measure() && to_measure(other)->is_mm_rest();
    const MeasureBase *this_base = this_is_mm_rest ? to_measure(this)->mm_rest_first() : this;
    const MeasureBase *other_base = other_is_mm_rest ? to_measure(other)->mm_rest_first() : other;

    if (this_base && other_base && this_base->score() == other_base->score() && this_base->list_index_ != invalid_list_index &&
        other_base->list_index_ != invalid_list_index) {
        if (this_base->list_index_ != other_base->list_index_) {
            return this_base->list_index_ < other_base->list_index_;
        }
        // By convention an MMRest precedes the underlying measure it starts on.
        return this_is_mm_rest;
    }

    if (this->is_measure() && other->is_measure()) {
        return this_is_mm_rest;
    }

    return false;
}

static const MeasureBase *display_lock_endpoint(const MeasureBase *source, bool end) {
    if (!source->is_measure()) return source;
    const auto *display = to_measure(source)->covering_mm_rest_or_this();
    if (display == source || end || display->mm_rest_first() == source) return display;
    return display->next_mm();
}

static const RangeLock *display_lock_at(const RangeLocks &locks, const MeasureBase *base, bool start_only) {
    const auto *display = base->is_measure() ? to_measure(base)->covering_mm_rest_or_this() : base;
    for (const auto &[_, lock] : locks.entries()) {
        const MeasureBase *lock_start = lock.start_mb();
        const MeasureBase *lock_end = lock.end_mb();
        if (!lock_start || !lock_end) continue;
        const auto *start = display_lock_endpoint(lock_start, false);
        const auto *end = display_lock_endpoint(lock_end, true);
        // A lock wholly inside one collapsed range has no display boundary.
        if (!start || start->is_after(end) || (start == end && start->is_measure() && to_measure(start)->is_mm_rest())) continue;
        if (start_only ? start == display : start->is_before_or_equal(display) && display->is_before_or_equal(end)) return &lock;
    }
    return nullptr;
}

const RangeLock *MeasureBase::system_lock() const { return display_lock_at(*score()->system_locks(), this, false); }

bool MeasureBase::is_start_of_system_lock() const { return display_lock_at(*score()->system_locks(), this, true); }

bool MeasureBase::is_end_of_system_lock() const {
    const auto *lock = system_lock();
    const auto *display = is_measure() ? to_measure(this)->covering_mm_rest_or_this() : this;
    return lock && display_lock_endpoint(lock->end_mb(), true) == display;
}

const RangeLock *MeasureBase::page_lock() const { return display_lock_at(*score()->page_locks(), this, false); }

bool MeasureBase::is_start_of_page_lock() const { return display_lock_at(*score()->page_locks(), this, true); }

bool MeasureBase::is_end_of_page_lock() const {
    const auto *lock = page_lock();
    const auto *display = is_measure() ? to_measure(this)->covering_mm_rest_or_this() : this;
    return lock && display_lock_endpoint(lock->end_mb(), true) == display;
}

//---------------------------------------------------------
//   sectionBreakElement
//---------------------------------------------------------

LayoutBreak *MeasureBase::section_break_element() const {
    if (section_break()) {
        for (EngravingItem *e : el()) {
            if (e->is_layout_break() && to_layout_break(e)->is_section_break()) {
                return to_layout_break(e);
            }
        }
    }

    return nullptr;
}

// Detached measures remain alive until batch cleanup. Their display overlays are no
// longer geometry for source items that survived elsewhere in the score.
static void clear_measure_layout_copies(MeasureBase *base) {
    if (base->is_measure() && base->has_layout_data()) {
        auto *measure = to_measure(base);
        if (auto *display = measure->mutldata()->mm_rest) measure->score()->clear_layout_copies(*display);
    }
}

MeasureBaseList::MeasureBaseList(Score *owner) : owner_(owner) {}

void MeasureBaseList::before_splice(loia::usize pos, loia::usize remove, loia::usize insert) {
    if (auto *tx = owner_ ? owner_->dom_pool()->recorder : nullptr) {
        tx->before_splice([this]() -> auto & { return items_; }, pos, remove, insert);
        tx->before_splice([this]() -> auto & { return ticks_; }, pos, remove, insert);
    }
}

void MeasureBaseList::reindex_from(loia::usize start_idx) {
    for (loia::usize i = start_idx; i < items_.size(); ++i) {
        if (MeasureBase *m = resolve_dom_handle(owner_, items_[i])) {
            m->before_write();
            m->list_index_ = static_cast<loia::u32>(i);
        }
    }
}

void MeasureBaseList::clear() {
    if (owner_) {
        owner_->record_measure_membership();
        record_repeat_write(*owner_);
        record_rhythm_write(*owner_);
    }
    if (owner_) source_collection_cleared(*owner_, SourceCollection::MEASURES);
    for (MeasureBaseId id : items_) {
        if (MeasureBase *m = resolve_dom_handle(owner_, id)) {
            m->before_write();
            m->list_index_ = MeasureBase::invalid_list_index;
        }
    }
    before_splice(0, items_.size(), 0);
    items_.clear();
    ticks_.clear();
}

loia::Vec<MeasureBase *> MeasureBaseList::take_all() {
    if (owner_) {
        owner_->record_measure_membership();
        record_repeat_write(*owner_);
        record_rhythm_write(*owner_);
    }
    loia::Vec<MeasureBase *> taken;
    taken.reserve(items_.size());
    for (MeasureBaseId id : items_) {
        if (MeasureBase *m = resolve_dom_handle(owner_, id)) {
            m->before_write();
            m->list_index_ = MeasureBase::invalid_list_index;
            taken.push_back(m);
        }
    }
    before_splice(0, items_.size(), 0);
    ticks_.clear();
    items_.clear();
    return taken;
}

void MeasureBaseList::push_front(MeasureBase *m) {
    LOIA_DEBUG_ASSERT(m && !m->dom_id().is_null() && m->list_index_ == MeasureBase::invalid_list_index);
    if (!owner_) owner_ = m->score();
    if (owner_) owner_->record_measure_membership();
    before_splice(0, 0, 1);
    items_.insert(items_.begin(), EngravingObject::dom_handle(m));
    ticks_.insert(ticks_.begin(), m->tick().ticks());
    reindex_from(0);
    if (owner_) source_child_added(*owner_, m);
}

void MeasureBaseList::append(MeasureBase *m) {
    LOIA_DEBUG_ASSERT(m && !m->dom_id().is_null() && m->list_index_ == MeasureBase::invalid_list_index);
    if (!owner_) owner_ = m->score();
    const loia::u32 idx = static_cast<loia::u32>(items_.size());
    if (owner_) owner_->record_measure_membership();
    before_splice(idx, 0, 1);
    items_.push_back(EngravingObject::dom_handle(m));
    ticks_.push_back(m->tick().ticks());
    m->before_write();
    m->list_index_ = idx;
    if (owner_) source_child_added(*owner_, m);
}

void MeasureBaseList::insert_before(MeasureBase *before, MeasureBase *m) {
    IF_ASSERT_FAILED(m && !m->dom_id().is_null() && m->list_index_ == MeasureBase::invalid_list_index) { return; }
    if (!owner_) owner_ = m->score();
    if (!before) {
        append(m);
        return;
    }
    IF_ASSERT_FAILED(before->list_index_ != MeasureBase::invalid_list_index && before->list_index_ < items_.size() &&
                     items_[before->list_index_] == EngravingObject::dom_handle(before)) {
        append(m);
        return;
    }
    const loia::usize idx = before->list_index_;
    if (owner_) owner_->record_measure_membership();
    before_splice(idx, 0, 1);
    items_.insert(items_.begin() + idx, EngravingObject::dom_handle(m));
    ticks_.insert(ticks_.begin() + idx, m->tick().ticks());
    reindex_from(idx);
    if (owner_) source_child_added(*owner_, m);
}

void MeasureBaseList::insert_before(MeasureBase *before, loia::Span<MeasureBase *const> chain) {
    if (chain.empty()) return;
    if (!owner_ && chain.front()) owner_ = chain.front()->score();
    loia::usize idx = items_.size();
    if (before) {
        IF_ASSERT_FAILED(before->list_index_ != MeasureBase::invalid_list_index && before->list_index_ < items_.size() &&
                         items_[before->list_index_] == EngravingObject::dom_handle(before)) {
            idx = items_.size();
        }
        else {
            idx = static_cast<loia::usize>(before->list_index_);
        }
    }
    const loia::usize count = chain.size();
    const loia::usize old_size = items_.size();
    if (owner_) owner_->record_measure_membership();
    before_splice(idx, 0, count);
    items_.resize(old_size + count);
    ticks_.resize(old_size + count);
    for (loia::usize i = old_size; i > idx; --i) {
        items_[i + count - 1] = items_[i - 1];
        ticks_[i + count - 1] = ticks_[i - 1];
    }
    for (loia::usize i = 0; i < count; ++i) {
        MeasureBase *m = chain[i];
        LOIA_DEBUG_ASSERT(m && !m->dom_id().is_null() && m->list_index_ == MeasureBase::invalid_list_index);
        items_[idx + i] = EngravingObject::dom_handle(m);
        ticks_[idx + i] = m->tick().ticks();
    }
    reindex_from(idx);
    if (owner_) {
        for (MeasureBase *m : chain) {
            source_child_added(*owner_, m);
        }
    }
}

void MeasureBaseList::remove(MeasureBase *m) {
    IF_ASSERT_FAILED(m && m->list_index_ != MeasureBase::invalid_list_index && m->list_index_ < items_.size() &&
                     items_[m->list_index_] == EngravingObject::dom_handle(m)) {
        return;
    }
    if (owner_) source_child_removed(*owner_, m);
    clear_measure_layout_copies(m);
    const loia::usize idx = m->list_index_;
    m->before_write();
    m->list_index_ = MeasureBase::invalid_list_index;
    if (owner_) owner_->record_measure_membership();
    before_splice(idx, 1, 0);
    items_.erase(items_.begin() + idx);
    ticks_.erase(ticks_.begin() + idx);
    reindex_from(idx);
}

void MeasureBaseList::remove(MeasureBase *fm, MeasureBase *lm) {
    IF_ASSERT_FAILED(fm && lm) { return; }
    const loia::u32 first_idx = fm->list_index_;
    const loia::u32 last_idx = lm->list_index_;
    IF_ASSERT_FAILED(first_idx != MeasureBase::invalid_list_index && last_idx != MeasureBase::invalid_list_index &&
                     first_idx < items_.size() && last_idx < items_.size() && first_idx <= last_idx &&
                     items_[first_idx] == EngravingObject::dom_handle(fm) && items_[last_idx] == EngravingObject::dom_handle(lm)) {
        return;
    }
    for (loia::usize i = first_idx; i <= last_idx; ++i) {
        MeasureBase *measure = resolve_dom_handle(owner_, items_[i]);
        if (!measure) continue;
        if (owner_) source_child_removed(*owner_, measure);
        clear_measure_layout_copies(measure);
        measure->before_write();
        measure->list_index_ = MeasureBase::invalid_list_index;
    }
    if (owner_) owner_->record_measure_membership();
    before_splice(first_idx, last_idx - first_idx + 1, 0);
    items_.erase(items_.begin() + first_idx, items_.begin() + last_idx + 1);
    ticks_.erase(ticks_.begin() + first_idx, ticks_.begin() + last_idx + 1);
    reindex_from(first_idx);
}

void MeasureBaseList::sync_tick(loia::u32 idx, int tick) {
    if (idx < ticks_.size()) {
        if (ticks_[idx] == tick) return;
        if (auto *tx = owner_ ? owner_->dom_pool()->recorder : nullptr) tx->before_splice([this]() -> auto & { return ticks_; }, idx, 1, 1);
        ticks_[idx] = tick;
    }
}

Measure *MeasureBaseList::measure_by_tick(int tick) {
    if (empty()) {
        return nullptr;
    }
    MeasureBase *last_mb = resolve_dom_handle(owner_, items_.back());
    if (!last_mb || tick > last_mb->end_tick().ticks()) {
        return nullptr;
    }

    auto it = loia::upper_bound(ticks_.begin(), ticks_.end(), tick);
    const loia::usize pos = static_cast<loia::usize>(it - ticks_.begin());
    if (pos == 0) {
        MeasureBase *first_mb = resolve_dom_handle(owner_, items_[0]);
        return first_mb && first_mb->is_measure() ? to_measure(first_mb) : nullptr;
    }

    for (loia::usize j = pos; j-- > 0;) {
        MeasureBase *mb = resolve_dom_handle(owner_, items_[j]);
        if (!mb) {
            break;
        }
        if (mb->is_measure()) {
            return to_measure(mb);
        }
    }

    return nullptr;
}

const Measure *MeasureBaseList::measure_by_tick(int tick) const {
    if (empty()) {
        return nullptr;
    }
    const Score *owner = owner_;
    const MeasureBase *last_mb = resolve_dom_handle(owner, items_.back());
    if (!last_mb || tick > last_mb->end_tick().ticks()) {
        return nullptr;
    }

    auto it = loia::upper_bound(ticks_.begin(), ticks_.end(), tick);
    const loia::usize pos = static_cast<loia::usize>(it - ticks_.begin());
    if (pos == 0) {
        const MeasureBase *first_mb = resolve_dom_handle(owner, items_[0]);
        return first_mb && first_mb->is_measure() ? to_measure(first_mb) : nullptr;
    }

    for (loia::usize j = pos; j-- > 0;) {
        const MeasureBase *mb = resolve_dom_handle(owner, items_[j]);
        if (!mb) {
            break;
        }
        if (mb->is_measure()) {
            return to_measure(mb);
        }
    }

    return nullptr;
}

MeasureBase *MeasureBaseList::first_measure_base_at_tick(int tick) {
    if (empty()) {
        return nullptr;
    }
    MeasureBase *last_mb = resolve_dom_handle(owner_, items_.back());
    if (!last_mb || tick > last_mb->end_tick().ticks()) {
        return nullptr;
    }

    auto it = loia::upper_bound(ticks_.begin(), ticks_.end(), tick);
    const loia::usize pos = static_cast<loia::usize>(it - ticks_.begin());
    return resolve_dom_handle(owner_, items_[pos > 0 ? pos - 1 : 0]);
}

const MeasureBase *MeasureBaseList::first_measure_base_at_tick(int tick) const {
    if (empty()) {
        return nullptr;
    }
    const Score *owner = owner_;
    const MeasureBase *last_mb = resolve_dom_handle(owner, items_.back());
    if (!last_mb || tick > last_mb->end_tick().ticks()) {
        return nullptr;
    }

    auto it = loia::upper_bound(ticks_.begin(), ticks_.end(), tick);
    const loia::usize pos = static_cast<loia::usize>(it - ticks_.begin());
    return resolve_dom_handle(owner, items_[pos > 0 ? pos - 1 : 0]);
}

void MeasureBaseList::update_tick_index() {
    if (auto *tx = owner_ ? owner_->dom_pool()->recorder : nullptr)
        tx->before_splice([this]() -> auto & { return ticks_; }, 0, ticks_.size(), items_.size());
    ticks_.resize(items_.size());
    for (loia::usize i = 0; i < items_.size(); ++i) {
        MeasureBase *mb = resolve_dom_handle(owner_, items_[i]);
        ticks_[i] = mb ? mb->tick().ticks() : 0;
    }
}
