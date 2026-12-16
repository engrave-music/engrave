module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;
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
using namespace engrave::base::draw;

namespace engrave::score {
Slur::Slur(const Slur &s) : Slur(ElementType::SLUR, s) {}

Slur::Slur(ElementType type, const Slur &s) : SlurTie(type, s) {
    connected_element_value = s.connected_element_value;
    partial_spanner_direction_value = s.partial_spanner_direction_value;
    if (is_checkpoint_copy_active()) {
        stem_floated_ = s.stem_floated_;
    }
}

//---------------------------------------------------------
//   Slur
//---------------------------------------------------------

Slur::Slur(DummyParentOr<EngravingItem> parent, ElementType type) : SlurTie(type, parent) {}

double Slur::scaling_factor_impl() const {
    Chord *start_c = start_element() && start_element()->is_chord() ? to_chord(start_element()) : nullptr;
    Chord *end_c = end_element() && end_element()->is_chord() ? to_chord(end_element()) : nullptr;

    if (!start_c || !end_c) {
        return 1.0;
    }

    if ((start_c->is_grace_before() && start_c->parent() == end_c) || (end_c->is_grace_after() && end_c->parent() == start_c)) {
        return style().style_d(Sid::GRACE_NOTE_MAG);
    }

    if (start_c->is_grace()) {
        start_c = to_chord(start_c->parent());
    }
    if (end_c->is_grace()) {
        end_c = to_chord(end_c->parent());
    }

    return 0.5 * (start_c->intrinsic_mag() + end_c->intrinsic_mag());
}

void Slur::change_incoming(bool incoming) {
    before_write();
    if (incoming == is_incoming()) {
        return;
    }

    change_property(Pid::PARTIAL_SPANNER_DIRECTION, calc_incoming_direction(incoming), PropertyFlags::UNSTYLED);
}

void Slur::change_outgoing(bool outgoing) {
    before_write();
    if (outgoing == is_outgoing()) {
        return;
    }

    change_property(Pid::PARTIAL_SPANNER_DIRECTION, calc_outgoing_direction(outgoing), PropertyFlags::UNSTYLED);
}

void Slur::set_incoming(bool incoming) {
    before_write();
    if (incoming == is_incoming()) {
        return;
    }

    partial_spanner_direction_value = calc_incoming_direction(incoming);
}

void Slur::set_outgoing(bool outgoing) {
    before_write();
    if (outgoing == is_outgoing()) {
        return;
    }

    partial_spanner_direction_value = calc_outgoing_direction(outgoing);
}

PartialSpannerDirection Slur::calc_incoming_direction(bool incoming) {
    PartialSpannerDirection dir = PartialSpannerDirection::INCOMING;
    if (incoming) {
        if (SlurTieSegmentData *first_seg = front_slur_segment()) {
            first_seg->set_slur_offset(Grip::START, PointF(0, 0));
        }
        dir = partial_spanner_direction_value == PartialSpannerDirection::OUTGOING ? PartialSpannerDirection::BOTH :
                                                                                     PartialSpannerDirection::INCOMING;
    } else {
        dir = partial_spanner_direction_value == PartialSpannerDirection::BOTH ? PartialSpannerDirection::OUTGOING :
                                                                                 PartialSpannerDirection::NONE;
    }
    return dir;
}

PartialSpannerDirection Slur::calc_outgoing_direction(bool outgoing) {
    PartialSpannerDirection dir = PartialSpannerDirection::OUTGOING;
    if (outgoing) {
        if (SlurTieSegmentData *last_seg = back_slur_segment()) {
            last_seg->set_slur_offset(Grip::END, PointF(0, 0));
        }
        dir = partial_spanner_direction_value == PartialSpannerDirection::INCOMING ? PartialSpannerDirection::BOTH :
                                                                                     PartialSpannerDirection::OUTGOING;
    } else {
        dir = partial_spanner_direction_value == PartialSpannerDirection::BOTH ? PartialSpannerDirection::INCOMING :
                                                                                 PartialSpannerDirection::NONE;
    }
    return dir;
}

bool Slur::is_incoming() const {
    return partial_spanner_direction_value == PartialSpannerDirection::BOTH ||
           partial_spanner_direction_value == PartialSpannerDirection::INCOMING;
}

bool Slur::is_outgoing() const {
    return partial_spanner_direction_value == PartialSpannerDirection::BOTH ||
           partial_spanner_direction_value == PartialSpannerDirection::OUTGOING;
}

void Slur::change_start_end_elements(ChordRest *scr, ChordRest *ecr) {
    before_write();
    for (EngravingObject *lsp : link_list()) {
        Spanner *sp = to_spanner(lsp);
        if (sp == this) {
            apply_change_spanner_elements(this, scr, ecr);
        } else {
            EngravingItem *se = 0;
            EngravingItem *ee = 0;
            if (scr) {
                const auto sel = scr->link_list();
                for (EngravingObject *lcr : sel) {
                    EngravingItem *le = to_engraving_item(lcr);
                    if (le->score() == sp->score() && le->track() == sp->track()) {
                        se = le;
                        break;
                    }
                }
            }
            if (ecr) {
                const auto sel = ecr->link_list();
                for (EngravingObject *lcr : sel) {
                    EngravingItem *le = to_engraving_item(lcr);
                    if (le->score() == sp->score() && le->track() == sp->track2()) {
                        ee = le;
                        break;
                    }
                }
            }
            if (se && ee) {
                apply_change_start_end_spanner(sp, se, ee);
                renderer()->layout_item(sp);
            }
        }
    }
}

//---------------------------------------------------------
//   setTrack
//---------------------------------------------------------

void Slur::set_track_impl(track_idx_t n) {
    before_write();
    EngravingItem::set_track_impl(n);
    if (is_layout_data_current()) {
        for (SlurTieSegmentData &ss : mutldata()->slur_segments) {
            ss.track = n;
            for (HopoTextData &ht : ss.hopo_texts) {
                ht.text.track = n;
            }
        }
    }
}

bool Slur::is_cross_staff() const {
    const auto *start = start_element() && start_element()->score() == score() ? start_element() : find_start_cr();
    const auto *end = end_element() && end_element()->score() == score() ? end_element() : find_end_cr();
    if (!start || !end || !start->is_chord_rest() || !end->is_chord_rest()) return false;
    return to_chord_rest(start)->staff_move() != 0 || to_chord_rest(end)->staff_move() != 0 || start->v_staff_idx() != end->v_staff_idx();
}

bool Slur::has_cross_beams() {
    return (start_cr() && start_cr()->beam() && start_cr()->beam()->cross()) || (end_cr() && end_cr()->beam() && end_cr()->beam()->cross());
}

PropertyValue Slur::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: return partial_spanner_direction();
        default: return SlurTie::get_property_impl(property_id);
    }
}

PropertyValue Slur::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: return PartialSpannerDirection::NONE;
        default: return SlurTie::property_default_impl(id);
    }
}

bool Slur::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: set_partial_spanner_direction(v.value<PartialSpannerDirection>()); break;
        default: return SlurTie::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}
} // namespace engrave::score
