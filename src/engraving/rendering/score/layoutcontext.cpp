/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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
#include "layoutcontext.h"

#include <loia/algo.h>
#include <loia/btree.h>
#include <loia/types.h>

#include "dom/chord.h"
#include "dom/score.h"
#include "dom/segment.h"
#include "dom/spanner.h"
#include "dom/staff.h"
#include "editing/addremoveelement.h"
#include "editing/editpagelocks.h"
#include "editing/editsystemlocks.h"
#include "editing/mutationsession.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/rendering/paddingtable.h"
#include "log.h"
#include "scorerenderer.h"
#include "style/defaultstyle.h"
#include "tlayout.h"

using namespace mu::engraving;
using namespace mu::engraving::rendering::score;

// ================================================
// LayoutConfiguration
// ================================================

LayoutConfiguration::LayoutConfiguration(LayoutContext *s) : get_score_(s) {}

const Score *LayoutConfiguration::score() const {
    const Score *score = get_score_->score();
    IF_ASSERT_FAILED(score) { return nullptr; }
    return score;
}

const LayoutOptions &LayoutConfiguration::options() const { return score()->layout_options(); }

const EngravingFont *LayoutConfiguration::engraving_font() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->engraving_font();
}

const MStyle &LayoutConfiguration::style() const {
    IF_ASSERT_FAILED(score()) { return DefaultStyle::default_style(); }
    return score()->style();
}

int LayoutConfiguration::page_number_offset() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->page_number_offset();
}

bool LayoutConfiguration::is_vertical_spread_enabled() const {
    return style_b(Sid::ENABLE_VERTICAL_SPREAD) && (view_mode() != LayoutMode::SYSTEM);
}

double LayoutConfiguration::max_system_distance() const {
    if (is_vertical_spread_enabled()) {
        return style().style_absolute(Sid::MAX_SYSTEM_SPREAD);
    } else {
        return style().style_absolute(Sid::MAX_SYSTEM_DISTANCE);
    }
}

// ================================================
// DomAccessor
// ================================================

DomAccessor::DomAccessor(LayoutContext *s) : get_score_(s) {}

const Score *DomAccessor::score() const { return get_score_->score(); }

Score *DomAccessor::score() { return get_score_->score(); }

DomHandleRange<Part> DomAccessor::parts() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    return score()->parts();
}

loia::usize DomAccessor::visible_part_count() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->visible_part_count();
}

loia::Vec<Part *> DomAccessor::visible_parts() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    return score()->visible_parts();
}

loia::usize DomAccessor::npages() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->npages();
}

const loia::Vec<Page *> &DomAccessor::pages() const {
    IF_ASSERT_FAILED(score()) {
        static const loia::Vec<Page *> dummy;
        return dummy;
    }
    return score()->pages();
}

loia::Vec<Page *> &DomAccessor::pages() {
    IF_ASSERT_FAILED(score()) {
        static loia::Vec<Page *> dummy;
        return dummy;
    }
    return score()->pages();
}

const loia::Vec<System *> &DomAccessor::systems() const {
    IF_ASSERT_FAILED(score()) {
        static const loia::Vec<System *> dummy;
        return dummy;
    }
    return score()->systems();
}

loia::Vec<System *> &DomAccessor::systems() {
    IF_ASSERT_FAILED(score()) {
        static loia::Vec<System *> dummy;
        return dummy;
    }
    return score()->systems();
}

loia::usize DomAccessor::nstaves() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->nstaves();
}

loia::usize DomAccessor::visible_staff_count() const {
    IF_ASSERT_FAILED(score()) { return 0; }

    const auto s = staves();
    return static_cast<loia::usize>(loia::count_if(s.begin(), s.end(), [](const Staff *staff) noexcept { return staff->layout_show(); }));
}

DomHandleRange<Staff> DomAccessor::staves() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    return score()->staves();
}

const Staff *DomAccessor::staff(staff_idx_t idx) const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->staff(idx);
}

bool DomAccessor::all_staves_invisible() const {
    IF_ASSERT_FAILED(score()) { return false; }
    const auto s = staves();
    return loia::none_of(s.begin(), s.end(), [](const Staff *staff) noexcept { return staff->layout_show(); });
}

loia::usize DomAccessor::ntracks() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->ntracks();
}

loia::usize DomAccessor::nmeasures() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->nmeasures();
}

const Measure *DomAccessor::tick2measure(const Fraction &tick) const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->tick2measure(tick);
}

const Measure *DomAccessor::tick2measure_mm(const Fraction &tick) const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->tick2measure_mm(tick);
}

const Measure *DomAccessor::first_measure() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->first_measure();
}

Measure *DomAccessor::first_measure() {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->first_measure();
}

const Measure *DomAccessor::last_measure() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_measure();
}

const Measure *DomAccessor::last_measure_mm() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_measure_mm();
}

Measure *DomAccessor::last_measure() {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_measure();
}

Measure *DomAccessor::last_measure_mm() {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_measure_mm();
}

Measure *DomAccessor::tick2measure(const Fraction &tick) {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->tick2measure(tick);
}

Measure *DomAccessor::tick2measure_mm(const Fraction &tick) {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->tick2measure_mm(tick);
}

const SpannerMap &DomAccessor::spanner_map() const {
    IF_ASSERT_FAILED(score()) {
        static const SpannerMap dummy;
        return dummy;
    }
    return score()->spanner_map();
}

const Segment *DomAccessor::last_segment() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_segment();
}

const ChordRest *DomAccessor::find_cr(Fraction tick, track_idx_t track) const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->find_cr(tick, track);
}

const RangeLocks *DomAccessor::system_locks() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->system_locks();
}

const RangeLocks *DomAccessor::page_locks() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->page_locks();
}

const PaddingTable &DomAccessor::padding_table() const { return score()->padding_tables().horizontal_padding_table(); }

DomHandleRange<BracketItem> DomAccessor::brackets(staff_idx_t staff_idx) const { return score()->brackets(staff_idx); }

ChordRest *DomAccessor::find_cr(Fraction tick, track_idx_t track) {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->find_cr(tick, track);
}

MeasureBase *DomAccessor::first() {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->first();
}

DummyParent *DomAccessor::dummy_parent() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->dummy();
}

void DomAccessor::add_element_tracked(EngravingItem *item) {
    IF_ASSERT_FAILED(score()) { return; }
    if (item->generated()) {
        add_element(item);
    } else {
        mutate_add_element(item);
    }
}

void DomAccessor::add_element_linked(EngravingItem *item, bool add_to_linked_staves, bool ctrl_modifier) {
    IF_ASSERT_FAILED(score()) { return; }
    score()->add_element_linked(item, add_to_linked_staves, ctrl_modifier);
}

void DomAccessor::remove_element_tracked(EngravingItem *item) {
    IF_ASSERT_FAILED(score()) { return; }
    if (item->generated()) {
        remove_element(item);
        item->delete_later();
    } else {
        mutate_remove_element(item);
    }
}

void DomAccessor::remove_element_linked(EngravingItem *item) {
    IF_ASSERT_FAILED(score()) { return; }
    score()->remove_element_linked(item);
}

void DomAccessor::add_element(EngravingItem *item) {
    IF_ASSERT_FAILED(score()) { return; }
    if (item->generated() && item->ownership_parent() && item->ownership_parent()->is_segment()) {
        to_segment(item->ownership_parent())->add_generated(item);
        return;
    }
    score()->add_element(item);
}

void DomAccessor::remove_element(EngravingItem *item) {
    IF_ASSERT_FAILED(score()) { return; }
    if (item->ownership_parent() && item->ownership_parent()->is_segment()) {
        auto *segment = to_segment(item->ownership_parent());
        if (segment->owns_generated(item)) {
            segment->remove_generated(item);
            return;
        }
    }
    score()->remove_element(item);
}

void DomAccessor::update_locks_on_create_mm_rest(Measure *first, Measure *last) {
    IF_ASSERT_FAILED(score()) { return; }
    EditPageLocks::update_page_locks_on_create_mm_rests(score(), first, last);
    EditSystemLocks::update_system_locks_on_create_mm_rests(score(), first, last);
}

void DomAccessor::change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t staff, bool change_links_parents) {
    IF_ASSERT_FAILED(score()) { return; }
    score()->change_parent(element, parent, staff, change_links_parents);
}

void DomAccessor::add_unmanaged_spanner(Spanner *s) {
    IF_ASSERT_FAILED(score()) { return; }
    score()->add_unmanaged_spanner(s);
}

loia::Vec<Spanner *> DomAccessor::unmanaged_spanners() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    return score()->unmanaged_spanners();
}

// =============================================================
// LayoutContext
// =============================================================

bool LayoutContext::is_valid() const { return score_ != nullptr; }

LayoutDataStore &LayoutContext::mut_layout_data() { return score_->renderer()->layout_data_store(*score_); }

EngravingFontPtr LayoutContext::engraving_font() const {
    IF_ASSERT_FAILED(score_) { return nullptr; }
    return score_->engraving_font();
}

const DomAccessor &LayoutContext::dom() const { return dom_; }

DomAccessor &LayoutContext::mut_dom() { return dom_; }

const LayoutState &LayoutContext::state() const { return state_; }

LayoutState &LayoutContext::mut_state() { return state_; }
