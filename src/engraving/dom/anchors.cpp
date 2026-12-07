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

#include "anchors.h"

#include <loia/algo.h>
#include <loia/limits.h>

#include "engraving/dom/dummyparent.h"
#include "engraving/infrastructure/domchildren.h"
#include "factory.h"
#include "figuredbass.h"
#include "fret.h"
#include "harmony.h"
#include "measure.h"
#include "page.h"
#include "rendering/score/measurelayout.h"
#include "score.h"
#include "spanner.h"
#include "staff.h"
#include "system.h"
#include "textlinebase.h"
#include "timesig.h"
#include "utils.h"

using namespace mu::engraving::rendering::score;

namespace mu::engraving {
/***************************************
 * EditTimeTickAnchors
 * ************************************/

TimeTickAnchor *EditTimeTickAnchors::create_time_tick_anchor(Measure *measure, Fraction rel_tick, staff_idx_t staff_idx, bool use_mm_rests,
                                                             bool layout_output) {
    TimeTickAnchor *return_anchor = nullptr;

    Staff *staff = measure->score()->staff(staff_idx);
    IF_ASSERT_FAILED(staff) { return nullptr; }

    for (EngravingObject *linked_obj : staff->link_list()) {
        IF_ASSERT_FAILED(linked_obj) { continue; }

        Staff *linked_staff = to_staff(linked_obj);
        Measure *linked_measure = linked_obj == staff ? measure :
                                                        (use_mm_rests ? linked_staff->score()->tick2measure_mm(measure->tick()) :
                                                                        linked_staff->score()->tick2measure(measure->tick()));
        if (!linked_measure) {
            continue;
        }

        Segment *segment = layout_output ? linked_measure->get_rendered_segment_r(SegmentType::TIME_TICK, rel_tick) :
                                           linked_measure->get_segment_r(SegmentType::TIME_TICK, rel_tick);
        track_idx_t track = staff2track(linked_staff->idx());
        EngravingItem *element = segment->effective_element(track);
        TimeTickAnchor *anchor = element ? to_time_tick_anchor(element) : nullptr;
        if (!anchor) {
            {
                ScopedLayoutAllocation layout_alloc(segment->score());
                anchor = Factory::create_time_tick_anchor(segment);
            }
            anchor->set_track(track);
            anchor->set_generated(true);
            segment->add_generated(anchor);
        }
        if (linked_measure == measure) {
            return_anchor = anchor;
        }
    }

    return return_anchor;
}

void EditTimeTickAnchors::update_layout(Measure *measure) {
    measure->compute_rendered_ticks();

    Score *score = measure->score();
    LayoutContext ctx(score);
    MeasureLayout::layout_time_tick_anchors(measure, ctx);
}

void MoveElementAnchors::check_measure_boundaries_and_move_if_need(EngravingItem *element) {
    Segment *cur_seg = to_segment(element->parent());
    Fraction cur_tick = cur_seg->tick();
    Measure *cur_measure = cur_seg->measure();
    Measure *prev_measure = cur_measure->prev_measure();
    bool anchor_to_end_of_previous = element->get_property(Pid::ANCHOR_TO_END_OF_PREVIOUS).to_bool();
    bool need_move_to_next = cur_tick == cur_measure->end_tick() && !anchor_to_end_of_previous;
    bool need_move_to_previous = cur_seg->rtick().is_zero() && anchor_to_end_of_previous && prev_measure;

    if (!need_move_to_previous && !need_move_to_next) {
        return;
    }

    Segment *new_seg = nullptr;
    if (need_move_to_previous) {
        new_seg = prev_measure->find_segment(SegmentType::TIME_TICK, cur_seg->tick());
        if (!new_seg) {
            TimeTickAnchor *anchor =
                EditTimeTickAnchors::create_time_tick_anchor(prev_measure, cur_tick - prev_measure->tick(), element->staff_idx());
            EditTimeTickAnchors::update_layout(prev_measure);
            new_seg = anchor->segment();
        }
    } else {
        new_seg = cur_seg->next1(SegmentType::CHORD_REST);
    }

    if (new_seg && new_seg->tick() == cur_tick) {
        move_segment(element, new_seg, Fraction(0, 1));
    }
}

void MoveElementAnchors::move_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff) {
    switch (element->type()) {
        case ElementType::FIGURED_BASS: do_move_segment(to_figured_bass(element), new_seg, tick_diff); break;
        case ElementType::HARMONY:
        case ElementType::FRET_DIAGRAM: do_move_harmony_or_fret_diagram_segment(element, new_seg, tick_diff); break;
        default: do_move_segment(to_engraving_item(element), new_seg, tick_diff); break;
    }
}

void MoveElementAnchors::do_move_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff) {
    IF_ASSERT_FAILED(element->parent() && element->parent()->is_segment()) { return; }

    // NOTE: when creating mmRests, we clone text elements from the underlying measure onto the
    // mmRest measure. This creates lots of additional linked copies which are hard to manage
    // and can result in duplicates. Here we need to remove copies on mmRests because they are invalidated
    // when moving segments (and if needed will be recreated at the next layout). In future we need to
    // change approach and *move* elements onto the mmRests, not clone them. [M.S.]

    Score *score = element->score();
    Measure *parent_measure = to_measure(element->find_ancestor(ElementType::MEASURE));
    bool parent_measure_is_mm_rest = parent_measure && parent_measure->is_mm_rest();

    const auto linked_elements = element->link_list();
    for (EngravingObject *linked_element : linked_elements) {
        if (linked_element == element) {
            continue;
        }
        Measure *linked_parent_measure = to_measure(to_engraving_item(linked_element)->find_ancestor(ElementType::MEASURE));
        bool linked_parent_measure_is_m_mrest = linked_parent_measure && linked_parent_measure->is_mm_rest();
        if (linked_parent_measure_is_m_mrest != parent_measure_is_mm_rest) {
            loia::Vec<EngravingItem *> children;
            for_each_owned_item_child(*to_engraving_item(linked_element), [&](EngravingItem *child) {
                if (child) children.push_back(child);
            });
            for (EngravingItem *child : children) {
                // e.g. fret diagram should also remove the harmony
                child->unlink_tracked();
                score->remove_element_linked(child);
            }
            linked_element->unlink_tracked();
            score->remove_element_linked(static_cast<EngravingItem *>(linked_element));
        }
    }

    score->change_parent(element, new_seg, element->staff_idx());
    move_snapped_items(element, new_seg, tick_diff);
}

void MoveElementAnchors::do_move_segment(FiguredBass *element, Segment *new_seg, Fraction tick_diff) {
    IF_ASSERT_FAILED(element->parent() && element->parent()->is_segment()) { return; }

    Segment *old_seg = element->segment();

    do_move_segment(to_engraving_item(element), new_seg, tick_diff);

    track_idx_t start_track = staff2track(element->staff_idx());
    track_idx_t end_track = start_track + ::mu::engraving::voices;

    // Shorten this if needed
    if (new_seg->tick() > old_seg->tick()) {
        FiguredBass *next_fb = nullptr;
        Fraction end_tick = new_seg->tick() + element->ticks();
        for (Segment *seg = new_seg->next1(SegmentType::DURATION); seg && seg->tick() <= end_tick;
             seg = seg->next1(SegmentType::DURATION)) {
            next_fb = to_figured_bass(seg->find_annotation(ElementType::FIGURED_BASS, start_track, end_track));
            if (next_fb) {
                break;
            }
        }
        if (next_fb) {
            element->set_ticks(next_fb->tick() - new_seg->tick());
        }
    }

    // Shorten previous if needed
    if (new_seg->tick() < old_seg->tick()) {
        FiguredBass *prev_fb = nullptr;
        for (Segment *seg = new_seg->prev1(SegmentType::DURATION); seg && seg->measure()->is_after_or_equal(new_seg->measure());
             seg = seg->prev1(SegmentType::DURATION)) {
            prev_fb = (FiguredBass *) (seg->find_annotation(ElementType::FIGURED_BASS, start_track, end_track));
            if (prev_fb) {
                break;
            }
        }
        if (prev_fb) {
            prev_fb->set_ticks(loia::min(prev_fb->ticks(), new_seg->tick() - prev_fb->tick()));
        }
    }
}

void MoveElementAnchors::do_move_harmony_or_fret_diagram_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff) {
    for (EngravingObject *item : element->link_list()) {
        Score *score = item->score();
        Measure *measure = score->tick2measure(new_seg->tick());
        Segment *chord_rest_seg = measure->ensure_segment(SegmentType::CHORD_REST, new_seg->tick());
        if (item == element) {
            new_seg = chord_rest_seg;
        }
    }

    Fraction old_tick = element->tick();

    do_move_segment(to_engraving_item(element), new_seg, tick_diff);

    for (EngravingObject *item : element->link_list()) {
        Score *score = item->score();
        Segment *old_segment = score->tick2segment(old_tick, true, SegmentType::CHORD_REST, false);
        if (old_segment) {
            old_segment->check_empty();
            if (old_segment->empty()) {
                score->remove_element_linked(old_segment);
            }
        }
    }
}

void MoveElementAnchors::move_snapped_items(EngravingItem *element, Segment *new_seg, Fraction tick_diff) {
    if (SnapNode after = element->mutldata()->snapped_after()) {
        if (!after.is_segment() && after.item->is_text_base() && after.item->parent() != new_seg) {
            element->score()->change_parent(after.item, new_seg, after.item->staff_idx());
            move_snapped_items(after.item, new_seg, tick_diff);
        } else if (after.is_segment() && after.item->is_text_line_base()) {
            TextLineBase *text_line = static_cast<TextLineBase *>(after.item);
            if (text_line->tick() != new_seg->tick()) {
                text_line->move_start(tick_diff);
            }
        }
    }

    if (SnapNode before = element->mutldata()->snapped_before()) {
        if (!before.is_segment() && before.item->is_text_base() && before.item->parent() != new_seg) {
            element->score()->change_parent(before.item, new_seg, before.item->staff_idx());
            move_snapped_items(before.item, new_seg, tick_diff);
        } else if (before.is_segment() && before.item->is_text_line_base()) {
            TextLineBase *text_line = static_cast<TextLineBase *>(before.item);
            if (text_line->tick2() != new_seg->tick()) {
                text_line->move_end(tick_diff);
            }
        }
    }
}

/********************************************
 * TimeTickAnchor
 * *****************************************/

TimeTickAnchor::TimeTickAnchor(DummyParentOr<Segment> parent)
    : EngravingItem(ElementType::TIME_TICK_ANCHOR, parent, ElementFlag::ON_STAFF | ElementFlag::GENERATED) {
    set_z(-loia::max_value<int>()); // Make sure it is behind everything
}
} // namespace mu::engraving
