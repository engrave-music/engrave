module engrave.score.dom:impl_skyline;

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
import :chord_note;
import :beam;
import :slurs;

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

using namespace engrave::base::draw;

namespace engrave::score {
void Skyline::add(const ShapeElement &r) {
    if (r.ignore_for_layout()) {
        return;
    }
    const EngravingItem *item = r.item();
    bool cross_south = false;
    bool cross_north = false;
    if (r.is_type(ElementType::STEM) && item && item->is_chord()) {
        const Chord *chord = to_chord(item);
        if (chord) {
            const Beam *beam = chord->beam();
            const TremoloTwoChord *tremolo = chord->tremolo_two_chord();
            bool is_cross = (beam && beam->cross()) || (tremolo && tremolo->chord1()->staff_move() != tremolo->chord2()->staff_move());
            if (is_cross) {
                loia::Vec<const ChordRest *> elements;
                if (beam) {
                    const auto rendered = beam->rendered_elements();
                    elements.reserve(rendered.size());
                    for (const ChordRest *cr : rendered) {
                        elements.push_back(cr);
                    }
                } else if (tremolo) {
                    elements = loia::Vec<const ChordRest *>::of(tremolo->chord1(), tremolo->chord2());
                }
                int this_staff_move = chord->staff_move();
                if (this_staff_move < 0) {
                    cross_north = true;
                } else if (this_staff_move > 0) {
                    cross_south = true;
                }
                for (const ChordRest *element : elements) {
                    int staff_move = element->staff_move();
                    if (staff_move < this_staff_move) {
                        cross_north = true;
                    }
                    if (staff_move > this_staff_move) {
                        cross_south = true;
                    }
                }
            }
        }
    }
    if ((r.is_type(ElementType::ARPEGGIO) || r.is_type(ElementType::CHORD_BRACKET)) && item) {
        const Arpeggio *arpeggio = to_arpeggio(item);
        if (arpeggio->cross_staff()) {
            cross_south = true;
        }
    }
    if (!cross_north) {
        north_value.add(r);
    }
    if (!cross_south) {
        south_value.add(r);
    }
}

void SkylineLine::add(const Shape &s) {
    for (const ShapeElement &se : s.elements()) {
        add(se);
    }
}

SkylineLine SkylineLine::get_filtered_copy(loia::FnRef<bool(const ShapeElement &)> filter_out) const {
    SkylineLine new_skyline_line(*this);

    new_skyline_line.shape_.clear();

    for (const ShapeElement &shape_el : shape_.elements()) {
        if (filter_out(shape_el)) {
            continue;
        }
        new_skyline_line.shape_.add(shape_el);
    }

    return new_skyline_line;
}

void SkylineLine::add(const ShapeElement &r) {
    if (r.ignore_for_layout()) {
        return;
    }

    double x = r.x();
    double top = r.top();
    double bottom = r.bottom();
    double staff_lines_top = staff_lines_top_at_x(x);
    double staff_lines_bottom = staff_lines_bottom_at_x(x);

    if (r.is_type(ElementType::STAFF_LINES)) {
        if (!(engrave::base::real_is_equal(top, staff_lines_top) && engrave::base::real_is_equal(bottom, staff_lines_bottom))) {
            staff_line_edges_.emplace(loia::round(x), StaffLineEdge(top, bottom));
        }
    } else if (has_valid_staff_line_edges()) {
        if (is_north_ && engrave::base::real_is_equal_or_more(top, staff_lines_top)) {
            return; // Only add if it pokes above the staff
        }
        if (!is_north_ && engrave::base::real_is_equal_or_less(bottom, staff_lines_bottom)) {
            return; // Only add if it pokes below the staff
        }
    }

    shape_.add(r);
}

double SkylineLine::staff_lines_top_at_x(double x) const {
    if (staff_line_edges_.empty()) {
        return 0.0;
    }

    auto upper_bound_value = staff_line_edges_.upper_bound(loia::round(x)); // iterator to first element in map with key larger than x
    if (upper_bound_value != staff_line_edges_.begin()) {
        --upper_bound_value; // back by one (i.e. get last element with key smaller than x)
    }

    return (*upper_bound_value).second.top;
}

double SkylineLine::staff_lines_bottom_at_x(double x) const {
    if (staff_line_edges_.empty()) {
        return 0.0;
    }

    auto upper_bound_value = staff_line_edges_.upper_bound(loia::round(x)); // iterator to first element in map with key larger than x
    if (upper_bound_value != staff_line_edges_.begin()) {
        --upper_bound_value; // back by one (i.e. get last element with key smaller than x)
    }

    return (*upper_bound_value).second.bottom;
}

void Skyline::add(const Shape &s) {
    for (const auto &r : s.elements()) {
        add(r);
    }
}

void Skyline::clear() {
    north_value.clear();
    south_value.clear();
}

void SkylineLine::clear() {
    staff_line_edges_.clear();
    shape_.clear();
}

//-------------------------------------------------------------------
//   minDistance
//    a is located below this skyline.
//    Calculates the minimum distance between two skylines
//-------------------------------------------------------------------

double Skyline::min_distance(const Skyline &s, double min_horizontal_clearance) const {
    return south().min_distance(s.north(), min_horizontal_clearance);
}

double SkylineLine::min_distance(const SkylineLine &sl, double min_horizontal_clearance) const {
    return shape_.min_vertical_distance(sl.shape_, min_horizontal_clearance);
}

double SkylineLine::min_distance_to_shape_above(const Shape &shape_above, double min_horizontal_clearance) const {
    return shape_above.min_vertical_distance(shape_, min_horizontal_clearance);
}

double SkylineLine::min_distance_to_shape_below(const Shape &shape_below, double min_horizontal_clearance) const {
    return shape_.min_vertical_distance(shape_below, min_horizontal_clearance);
}

double SkylineLine::vertical_clearance_above(const Shape &shape_above) const { return shape_above.vertical_clearance(shape_); }

double SkylineLine::vertical_clearance_below(const Shape &shape_below) const { return shape_.vertical_clearance(shape_below); }

bool SkylineLine::valid() const { return !shape_.empty(); }

SkylineLine &SkylineLine::translate_y(double y) {
    shape_.translate_y(y);
    return *this;
}

double SkylineLine::top(double start_x, double end_x) {
    double top = loia::max_value<double>();
    for (const ShapeElement &element : shape_.elements()) {
        if (element.right() > start_x && element.left() < end_x) {
            top = loia::min(top, element.top());
        }
    }

    if (top == loia::max_value<double>()) {
        top = 0.0;
    }

    return top;
}

double SkylineLine::bottom(double start_x, double end_x) {
    double bottom = loia::lowest_value<double>();
    for (const ShapeElement &element : shape_.elements()) {
        if (element.right() > start_x && element.left() < end_x) {
            bottom = loia::max(bottom, element.bottom());
        }
    }

    if (bottom == loia::lowest_value<double>()) {
        bottom = 0.0;
    }

    return bottom;
}

double SkylineLine::max() const { return is_north_ ? shape_.top() : shape_.bottom(); }
} // namespace engrave::score
