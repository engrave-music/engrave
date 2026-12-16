module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :text;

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

using namespace engrave::score::rendering::score;

void DynamicsLayout::layout_dynamic(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf) {
    do_layout_dynamic(item, ldata, conf);

    // If the dynamic contains custom text, keep it aligned
    double custom_text_offset = compute_custom_text_offset(item, ldata, conf);
    ldata->move_x(-custom_text_offset);

    if (item->autoplace() && item->avoid_bar_lines()) {
        manage_barline_collisions(item, ldata);
    }
}

void DynamicsLayout::do_layout_dynamic(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf) {
    ldata->disconnect_snapped_items();

    SnapNode snap_before_hairpin_across_sys_break = item->find_snap_before_hairpin_across_system_break();
    if (snap_before_hairpin_across_sys_break) {
        connect_snap_nodes(snap_before_hairpin_across_sys_break, SnapNode{item});
    }

    const StaffType *st_type = item->staff_type();
    if (st_type && st_type->is_hidden_element_on_tab(Sid::DYNAMICS_SHOW_TAB_COMMON, Sid::DYNAMICS_SHOW_TAB_SIMPLE)) {
        ldata->set_is_skip_draw(true);
        return;
    }
    ldata->set_is_skip_draw(false);

    ldata->voice_placement =
        item->placement_based_on_voice_assignment(conf.style_v(Sid::DYNAMICS_HAIRPIN_VOICE_BASED_PLACEMENT).value<DirectionV>());

    AlignH h_pos = item->center_on_notehead() ? AlignH::HCENTER : item->position();
    const auto previous = ldata->position;
    ldata->position = h_pos;
    TextLayout::layout_base_text_base(item, ldata);
    ldata->position = previous;

    const Segment *s = item->segment();
    if (!s || (!item->center_on_notehead() && item->position() == AlignH::LEFT)) {
        return;
    }

    if (item->anchor_to_end_of_previous()) {
        layout_dynamic_to_end_of_previous(item, ldata);
        return;
    }

    if (!item->center_on_notehead()) {
        return;
    }

    // Use SMuFL optical center for dynamic if available
    SymId sym_id = TConv::sym_id(item->dynamic_type());
    double optical_center = item->sym_smufl_anchor(sym_id, SmuflAnchorId::OPTICAL_CENTER).x();
    if (sym_id != SymId::NO_SYM && optical_center) {
        double sym_width = item->sym_bbox(sym_id).width();
        double offset = sym_width / 2 - optical_center + item->sym_bbox(sym_id).left();
        double spatium_scaling = item->spatium() / conf.spatium();
        offset *= spatium_scaling;
        ldata->move_x(offset);
    }
}

double DynamicsLayout::compute_custom_text_offset(const Dynamic *item, Dynamic::LayoutData *ldata, const LayoutConfiguration &conf) {
    if (!item->center_on_notehead() || item->dynamic_type() == DynamicType::OTHER) {
        return 0.0;
    }

    auto reference_string = Dynamic::dynamic_text(item->dynamic_type());
    if (item->styled_text() == reference_string) {
        return 0.0;
    }

    ScopedLayoutAllocation layout_scope(item->score());
    Dynamic reference_dynamic(*item);
    reference_dynamic.set_styled_text(loia::move(reference_string));
    do_layout_dynamic(&reference_dynamic, conf.mut_ldata(&reference_dynamic), conf);

    TextFragment reference_fragment;
    if (!reference_dynamic.ldata()->blocks.empty()) {
        TextBlock reference_block = reference_dynamic.ldata()->blocks.front();
        if (!reference_block.fragments().empty()) {
            reference_fragment = reference_dynamic.ldata()->blocks.front().fragments().front();
        }
    }

    for (const TextBlock &block : ldata->blocks) {
        for (const TextFragment &fragment : block.fragments()) {
            if (fragment.text == reference_fragment.text) {
                return fragment.pos.x() - reference_fragment.pos.x();
            }
        }
    }

    return 0.0;
}

void DynamicsLayout::layout_dynamic_to_end_of_previous(const Dynamic *item, TextBase::LayoutData *ldata) {
    const Segment *cur_segment = item->segment();
    const Segment *left_most_segment = cur_segment;
    const Segment *prev_seg = cur_segment;
    while (true) {
        prev_seg = rendered_prev1_enabled(*prev_seg);
        if (!prev_seg || prev_seg->tick() != cur_segment->tick()) {
            break;
        }
        if (prev_seg->is_active() && prev_seg->has_effective_elements(item->staff_idx())) {
            left_most_segment = prev_seg;
            break;
        }
    }

    double x_diff = cur_segment->x() + cur_segment->measure()->x() - (left_most_segment->x() + left_most_segment->measure()->x());
    ldata->set_pos_x(-x_diff - ldata->bbox().right() - 0.50 * item->spatium());
}

void DynamicsLayout::manage_barline_collisions(const Dynamic *item, TextBase::LayoutData *ldata) {
    if (item->score()->nstaves() <= 1 || item->anchor_to_end_of_previous()) {
        return;
    }

    const Segment *this_segment = item->segment();
    if (!this_segment) {
        return;
    }

    const System *system = this_segment->measure()->system();
    if (!system) {
        return;
    }

    staff_idx_t staff_idx = item->staff_idx();
    staff_idx_t bar_line_staff = engrave::base::nidx;
    if (item->place_above()) {
        // need to find the barline from the staff above
        // taking into account there could be invisible staves
        if (staff_idx == 0) {
            return;
        }
        for (int staff_index = static_cast<int>(staff_idx) - 1; staff_index >= 0; --staff_index) {
            if (system->staff(staff_index)->show()) {
                bar_line_staff = staff_index;
                break;
            }
        }
    } else {
        bar_line_staff = staff_idx;
    }

    if (bar_line_staff == engrave::base::nidx) {
        return;
    }

    if (!item->score()->staff(bar_line_staff)->bar_line_span()) {
        return; // Barline doesn't extend through staves
    }

    const double min_bar_line_distance = 0.25 * item->spatium();

    RectF reference_b_box = ldata->bbox();

    // Check barlines to the right
    const Segment *right_bar_line_segment = nullptr;
    for (const Segment *segment = this_segment; segment && segment->measure()->system() == system;
         segment = rendered_next1_enabled(*segment)) {
        if (segment->segment_type() & SegmentType::BAR_LINE_TYPES) {
            right_bar_line_segment = segment;
            break;
        }
    }

    if (right_bar_line_segment) {
        const EngravingItem *e = right_bar_line_segment->effective_element(bar_line_staff * ::engrave::score::voices);
        if (e) {
            double right_margin = e->ldata()->bbox().translated(e->page_pos()).left() -
                                  reference_b_box.translated(item->page_pos() - item->offset()).right() - min_bar_line_distance;
            if (right_margin < 0) {
                ldata->move_x(right_margin);
            }
        }
    }

    // Check barlines to the left
    const Segment *left_bar_line_segment = nullptr;
    for (const Segment *segment = this_segment; segment && segment->measure()->system() == system;
         segment = rendered_prev1_enabled(*segment)) {
        if (segment->segment_type() & SegmentType::BAR_LINE_TYPES) {
            left_bar_line_segment = segment;
            break;
        }
    }
    if (left_bar_line_segment) {
        const EngravingItem *e = left_bar_line_segment->effective_element(bar_line_staff * ::engrave::score::voices);
        if (e) {
            double left_margin = reference_b_box.translated(item->page_pos() - item->offset()).left() -
                                 e->ldata()->bbox().translated(e->page_pos()).right() - min_bar_line_distance;
            if (left_margin < 0) {
                ldata->move_x(-left_margin);
            }
        }
    }
}
