module;
#include "engrave/base/macros/global.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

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

using namespace engrave::score;
using namespace engrave::score::rendering::score;

// ================================================
// LayoutConfiguration
// ================================================

LayoutConfiguration::LayoutConfiguration(LayoutContext *s) : get_score_(s) {}

LayoutDataStore &LayoutConfiguration::mut_layout_data() const { return get_score_->mut_layout_data(); }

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

DomHandleRange<const Part> DomAccessor::parts() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    return {score(), score()->parts().handles()};
}

loia::usize DomAccessor::visible_part_count() const {
    IF_ASSERT_FAILED(score()) { return 0; }
    return score()->visible_part_count();
}

loia::Vec<const Part *> DomAccessor::visible_parts() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    loia::Vec<const Part *> result;
    for (const auto *part : parts())
        if (part->show()) result.push_back(part);
    return result;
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

const loia::Vec<System *> &DomAccessor::systems() const {
    IF_ASSERT_FAILED(score()) {
        static const loia::Vec<System *> dummy;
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

DomHandleRange<const Staff> DomAccessor::staves() const {
    IF_ASSERT_FAILED(score()) { return {}; }
    return {score(), score()->staves().handles()};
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

const Measure *DomAccessor::last_measure() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_measure();
}

const Measure *DomAccessor::last_measure_mm() const {
    IF_ASSERT_FAILED(score()) { return nullptr; }
    return score()->last_measure_mm();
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

DomHandleRange<const BracketItem> DomAccessor::brackets(staff_idx_t staff_idx) const {
    return {score(), score()->brackets(staff_idx).handles()};
}

const MeasureBase *DomAccessor::first() const { return score()->first(); }

bool LayoutContext::is_valid() const { return store_.score() == &score_; }

EngravingFontPtr LayoutContext::engraving_font() const { return score_.engraving_font(); }

const DomAccessor &LayoutContext::dom() const { return dom_; }

const LayoutState &LayoutContext::state() const { return state_; }

LayoutState &LayoutContext::mut_state() { return state_; }
