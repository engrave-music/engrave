module;
#include "engrave/base/macros/global.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :spacing;
import :system;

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

namespace engrave::score::rendering::score {
void AlignmentLayout::align_items_group(LayoutDataStore &store, const loia::Vec<const EngravingItem *> &elements, const System *system) {
    if (elements.empty()) {
        return;
    }

    double outermost_y = y_optical_center(elements.front());
    for (const EngravingItem *element : elements) {
        double cur_y = y_optical_center(element);
        outermost_y = is_above(element) ? loia::min(outermost_y, cur_y) : loia::max(outermost_y, cur_y);
    }

    for (const EngravingItem *element : elements) {
        move_item_to_y(store, element, outermost_y, system);
    }
}

void AlignmentLayout::align_items_group(LayoutDataStore &store, const loia::Vec<SnapNode> &elements, const System *system) {
    if (elements.empty()) {
        return;
    }

    double outermost_y = y_optical_center(elements.front());
    for (SnapNode element : elements) {
        double cur_y = y_optical_center(element);
        outermost_y = is_above(element) ? loia::min(outermost_y, cur_y) : loia::max(outermost_y, cur_y);
    }

    for (SnapNode element : elements) {
        move_item_to_y(store, element, outermost_y, system);
    }
}

void AlignmentLayout::align_hopo_letters(LayoutDataStore &store, const HammerOnPullOff *hopo, const System *system) {
    IF_ASSERT_FAILED(!hopo->segments_empty()) { return; }

    SlurTieSegmentData *hopo_segment = nullptr;
    for (SlurTieSegmentData &seg : store.mut_data(*hopo)->slur_segments) {
        if (seg.system == system) {
            hopo_segment = &seg;
            break;
        }
    }

    if (!hopo_segment || hopo_segment->hopo_texts.empty()) {
        return;
    }

    const bool above = hopo_segment->hopo_texts.front().text.place_above();
    for (const HopoTextData &ht : hopo_segment->hopo_texts) {
        if (ht.text.place_above() != above) {
            return; // Don't try to align items split above/below
        }
    }

    loia::Vec<const EngravingItem *> tappings_to_align;
    const ChordRest *scr = to_chord_rest(hopo->start_element());
    if (scr && scr->is_chord()) {
        for (const Articulation *art : to_chord(scr)->articulations()) {
            if (art->is_tapping() && to_tapping(art)->text() && is_above(art) == above) {
                tappings_to_align.push_back(art);
            }
        }
    }

    double outermost_y = hopo_segment->hopo_texts.front().text.pos.y();
    for (const HopoTextData &ht : hopo_segment->hopo_texts) {
        const double cur_y = ht.text.pos.y();
        outermost_y = above ? loia::min(outermost_y, cur_y) : loia::max(outermost_y, cur_y);
    }
    for (const EngravingItem *art : tappings_to_align) {
        const double cur_y = y_optical_center(art);
        outermost_y = above ? loia::min(outermost_y, cur_y) : loia::max(outermost_y, cur_y);
    }

    Skyline &skyline = system->staff(hopo->staff_idx())->skyline();
    SkylineLine &skyline_line = above ? skyline.north() : skyline.south();

    for (HopoTextData &ht : hopo_segment->hopo_texts) {
        const double y_diff = outermost_y - ht.text.pos.y();
        if (engrave::base::real_is_null(y_diff)) {
            continue;
        }
        const Shape old_shape = ht.text.shape.translated(ht.text.pos);
        ht.text.pos.ry() += y_diff;
        for (ShapeElement &shape_el : skyline_line.elements()) {
            if (shape_el.item() == hopo && shape_el.type() == ElementType::HAMMER_ON_PULL_OFF_TEXT) {
                for (const ShapeElement &old_el : old_shape.elements()) {
                    if (static_cast<const RectF &>(shape_el) == static_cast<const RectF &>(old_el)) {
                        shape_el.translate(0.0, y_diff);
                        break;
                    }
                }
            }
        }
    }

    for (const EngravingItem *art : tappings_to_align) {
        move_item_to_y(store, art, outermost_y, system);
    }
}

void AlignmentLayout::align_items_with_their_snapping_chain(LayoutDataStore &store, const loia::Vec<SnapNode> &elements,
                                                            const System *system) {
    loia::HashSet<SnapNode> aligned_items;

    double outermost_y = 0.0;
    bool first_item = true;
    auto compute_outermost_y = [&outermost_y, &first_item](SnapNode node) {
        double cur_y = y_optical_center(node);
        if (first_item) {
            outermost_y = cur_y;
            first_item = false;
        } else {
            outermost_y = node.item->place_above() ? loia::min(outermost_y, cur_y) : loia::max(outermost_y, cur_y);
        }
    };

    auto move_elements_to_outermost_y = [&store, &outermost_y, &aligned_items, system](SnapNode node) {
        aligned_items.insert(node);
        move_item_to_y(store, node, outermost_y, system);
    };

    for (SnapNode node : elements) {
        if (!node || engrave::base::contains(aligned_items, node)) {
            continue;
        }
        first_item = true;
        scan_connected_snap_chain(node, system, compute_outermost_y);
        scan_connected_snap_chain(node, system, move_elements_to_outermost_y);
    }
}

void AlignmentLayout::align_items_for_system(LayoutDataStore &store, const loia::Vec<const EngravingItem *> &elements,
                                             const System *system) {
    struct StaffItemGroups {
        loia::Vec<const EngravingItem *> items_above;
        loia::Vec<const EngravingItem *> items_below;
    };

    loia::BTreeMap<staff_idx_t, StaffItemGroups> staff_items;

    for (const EngravingItem *item : elements) {
        if (item->add_to_skyline() && !item->exclude_vertical_align()) {
            item->place_above() ? staff_items[item->staff_idx()].items_above.push_back(item) :
                                  staff_items[item->staff_idx()].items_below.push_back(item);
        }
    }

    for (const auto &staff_item : staff_items) {
        AlignmentLayout::align_items_group(store, staff_item.second.items_above, system);
        AlignmentLayout::align_items_group(store, staff_item.second.items_below, system);
    }
}

void AlignmentLayout::move_item_to_y(LayoutDataStore &store, const EngravingItem *item, double y, const System *system) {
    double cur_y = y_optical_center(item);
    double y_diff = y - cur_y;
    store.mut_data(*item)->move_y(y_diff);
    SystemLayout::update_skyline_for_element(item, system, y_diff);
}

void AlignmentLayout::move_item_to_y(LayoutDataStore &store, SnapNode node, double y, const System *system) {
    if (!node.is_segment()) {
        move_item_to_y(store, node.item, y, system);
        return;
    }
    double cur_y = y_optical_center(node);
    double y_diff = y - cur_y;
    if (node.item->is_text_line_base()) {
        const auto *line = to_text_line_base(node.item);
        if (line->text_line_segment_at(node.seg_idx)) store.mut_data(*line)->segments[node.seg_idx].pos.ry() += y_diff;
    }
    SystemLayout::update_skyline_for_element(node.item, system, y_diff);
}

double AlignmentLayout::y_optical_center(SnapNode node) {
    if (!node.is_segment()) {
        return y_optical_center(node.item);
    }
    if (!node.item->is_text_line_base()) {
        return 0.0;
    }
    const TextLineBase *tl = to_text_line_base(node.item);
    const TextLineBaseSegmentData *seg = tl->text_line_segment_at(node.seg_idx);
    if (!seg) {
        return 0.0;
    }
    double cur_y = seg->pos.y();
    if (tl->is_hairpin() && to_hairpin(tl)->is_line_type()) {
        const ValueTextData *text = seg->begin_text ? &*seg->begin_text : (seg->end_text ? &*seg->end_text : nullptr);
        if (text) {
            cur_y -= 0.5 * engrave::base::draw::FontMetrics(text->base_font(tl)).x_height();
        } else {
            cur_y -= 0.5 * tl->spatium();
        }
    }
    return cur_y;
}

double AlignmentLayout::y_optical_center(const EngravingItem *item) {
    double cur_y = item->ldata()->pos().y();
    switch (item->type()) {
        case ElementType::DYNAMIC:
        case ElementType::EXPRESSION: {
            // Please keep `Dynamic::gripsPositions` in sync with this calculation
            cur_y += item->staff_offset_y();
            AlignV vert_align = to_text_base(item)->align().vertical;
            double bbox_height = item->ldata()->bbox().height();
            switch (vert_align) {
                case AlignV::TOP: cur_y += 0.5 * bbox_height; break;
                case AlignV::VCENTER: break;
                case AlignV::BOTTOM: cur_y -= 0.5 * bbox_height; break;
                case AlignV::BASELINE:
                    if (item->is_dynamic()) {
                        cur_y -= 0.46 * item->spatium() * to_dynamic(item)->symbol_scale(); // approximated half x-height of dynamic
                    } else {
                        cur_y -= 0.5 * to_expression(item)->font_metrics().x_height();
                    }
                    break;
            }
            break;
        }
        case ElementType::FRET_DIAGRAM: cur_y += to_fret_diagram(item)->ldata()->grid_height; break;
        case ElementType::HARMONY: {
            const EngravingItem *parent = to_harmony(item)->layout_parent();
            if (parent && parent->is_fret_diagram()) {
                cur_y += parent->pos().y();
            }
            break;
        }
        default: break;
    }
    return cur_y;
}

bool AlignmentLayout::is_above(const EngravingItem *item) {
    return item->is_articulation_family() ? to_articulation(item)->ldata()->up() : item->place_above();
}

bool AlignmentLayout::is_above(SnapNode node) { return node.is_segment() ? node.item->place_above() : is_above(node.item); }
} // namespace engrave::score::rendering::score
