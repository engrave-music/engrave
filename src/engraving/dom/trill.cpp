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

#include "trill.h"

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/types.h>

#include "../editing/addremoveelement.h"
#include "../editing/mutationsession.h"
#include "accidental.h"
#include "chord.h"
#include "clef.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/internal/engravingfont.h"
#include "engraving/style/styletypes.h"
#include "factory.h"
#include "measure.h"
#include "ornament.h"
#include "rendering/score/chordlayout.h"
#include "score.h"
#include "system.h"

using namespace mu::engraving;

//---------------------------------------------------------
//   trillStyle
//---------------------------------------------------------

static const ElementStyle trill_style = ElementStyle::of(StyledProperty{Sid::TRILL_PLACEMENT, Pid::PLACEMENT});

Trill::LayoutData::~LayoutData() noexcept {
    if (!segments.empty() && item_) {
        Spanner *owner = const_cast<Spanner *>(static_cast<const Spanner *>(item_));
        for (SymbolLineSegmentData &seg : segments) {
            if (seg.system) {
                seg.system->remove_spanner_refs(owner);
                seg.system = nullptr;
            }
        }
    }
}

const loia::Vec<SymbolLineSegmentData> &Trill::trill_segments() const {
    static const loia::Vec<SymbolLineSegmentData> empty;
    return is_layout_data_current() ? ldata()->segments : empty;
}

SymbolLineSegmentData *Trill::trill_segment_at(loia::usize idx) {
    if (!is_layout_data_current()) return nullptr;
    auto &segs = mutldata()->segments;
    return idx < segs.size() ? &segs[idx] : nullptr;
}

const SymbolLineSegmentData *Trill::trill_segment_at(loia::usize idx) const {
    const auto &segs = trill_segments();
    return idx < segs.size() ? &segs[idx] : nullptr;
}

Trill::Trill(DummyParentOr<EngravingItem> parent) : SLine(ElementType::TRILL, parent) {
    trill_type_ = TrillType::TRILL_LINE;
    ornament_style_ = OrnamentStyle::DEFAULT;
    init_element_style(&::trill_style);
}

Trill::Trill(const Trill &t) : SLine(t) {
    trill_type_ = t.trill_type_;
    ornament_style_ = t.ornament_style_;
    if (is_checkpoint_copy_active()) {
        accidental_ = t.accidental_;
        cue_note_chord_ = t.cue_note_chord_;
        ornament_ = t.ornament_;
        return;
    }
    if (Ornament *src_o = t.ornament()) {
        ornament_ = EngravingObject::dom_handle(src_o->clone());
    }
    init_element_style(&::trill_style);
}

Trill::~Trill() {
    Ornament *o = resolve(ornament_);
    ornament_ = {};
    delete o;
}

EngravingItem *Trill::linked_clone_impl() {
    Trill *linked_trill = clone();
    if (Ornament *o = ornament()) {
        Ornament *linked_ornament = to_ornament(o->linked_clone());
        linked_trill->set_ornament(linked_ornament);
    }
    linked_trill->set_autoplace(true);
    mutate_link_objects(linked_trill, this);
    return linked_trill;
}

//---------------------------------------------------------
//   remove
//---------------------------------------------------------

void Trill::remove_impl(EngravingItem *e) {
    if (e && e->dom_id() == accidental_.id) {
        accidental_ = {};
        e->removed();
    }
}

void Trill::set_track_impl(track_idx_t n) {
    EngravingItem::set_track_impl(n);

    if (is_layout_data_current()) {
        for (SymbolLineSegmentData &seg : mutldata()->segments) {
            seg.track = n;
        }
    }

    if (Ornament *o = ornament()) {
        o->set_track(n);
    }
}

void Trill::set_score_impl(Score *s) {
    Score *old_score = this->score();
    Score *resolver = old_score ? old_score : s;
    Ornament *o = resolve_dom_handle(resolver, ornament_);
    Spanner::set_score_impl(s);
    if (o) {
        o->set_score(s);
    }
}

void Trill::compute_start_element_impl() {
    Spanner::compute_start_element_impl();
    if (Ornament *o = ornament(); start_element() && start_element()->is_chord() && o) {
        o->set_ownership_parent(start_element());

        Chord *cue_chord = o->cue_note_chord();
        if (cue_chord) {
            cue_chord->set_ownership_parent(to_chord(start_element())->segment());
        }
    }
}

PointF Trill::trill_line_pos(const SLine *line, Grip grip, System **system) {
    if (!line) {
        return PointF();
    }

    bool start = grip == Grip::START;
    bool mm_rest = line->style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
    double grace_offset = 0.0;
    double clef_offset = 0.0;

    Segment *segment = start ? line->start_segment() : line->end_segment();
    if (!segment) {
        return PointF();
    }

    if (start) {
        *system = segment->measure()->system();
        double x = segment->x() + segment->measure()->x();
        return PointF(x, 0.0);
    }

    Segment *clef_seg = segment->is_clef_type() ? segment : nullptr;
    Fraction cur_tick = segment->tick();
    while (true) {
        Segment *prev_seg = mm_rest ? segment->rendered_prev1_mm() : segment->rendered_prev1();
        if (prev_seg && prev_seg->tick() == cur_tick) {
            clef_seg = prev_seg->is_clef_type() ? prev_seg : clef_seg;
            segment = prev_seg;
        } else {
            break;
        }
    }

    // Stop line before clefs
    if (clef_seg) {
        EngravingItem *clef_item = clef_seg->effective_element(line->track2());
        if (clef_item && clef_item->is_clef()) {
            Clef *clef = to_clef(clef_item);
            SymId clef_sym = ClefInfo::sym_id(clef->clef_type());
            Shape clef_shape = line->sym_shape_with_cutouts(clef_sym).translated(clef->pos());
            clef_offset = segment->page_x() - clef->page_x() + clef_shape.left_most_edge_at_top();
        }
    }

    // During layout the segment borrows its pass-owned group. Outside a layout
    // run, derive membership from live source chords instead of retaining it.
    const Chord *left_most_grace_chord = nullptr;
    const auto consider = [&](const Chord *grace) {
        if (!left_most_grace_chord || grace->x() <= left_most_grace_chord->x()) {
            left_most_grace_chord = grace;
        }
    };
    if (const GraceNotesGroup *gng = segment->pre_appended_item(line->track2())) {
        for (const Chord *grace : *gng) {
            consider(grace);
        }
    } else {
        for (const Measure *measure : loia::Array{segment->measure()->prev_measure(), segment->measure()}) {
            if (!measure) {
                continue;
            }
            for (const Segment &source : measure->segments()) {
                if (line->track2() >= source.ntracks()) {
                    continue;
                }
                const EngravingItem *item = source.element(line->track2());
                if (!item || !item->is_chord()) {
                    continue;
                }
                const Chord *chord = to_chord(item);
                if (&source == segment) {
                    for (const Chord *grace : chord->grace_notes_before()) {
                        consider(grace);
                    }
                }
                if (rendering::score::ChordLayout::grace_notes_after_segment(chord) == segment) {
                    for (const Chord *grace : chord->grace_notes_after()) {
                        consider(grace);
                    }
                }
            }
        }
    }
    if (left_most_grace_chord) {
        grace_offset = segment->page_x() - left_most_grace_chord->page_x();
    }

    double offset = loia::max(grace_offset, clef_offset);

    *system = segment->measure()->system();
    double x = segment->x() + segment->measure()->x() - line->spatium() - offset;
    return PointF(x, 0.0);
}

PointF Trill::line_pos_impl(Grip grip, System **system) const { return trill_line_pos(this, grip, system); }

void Trill::set_trill_type(TrillType tt) {
    trill_type_ = tt;
    Ornament *o = ornament();
    if (!o) {
        // ornament parent will be explicitely set at layout stage
        o = Factory::create_ornament(score()->dummy());
        ornament_ = EngravingObject::dom_handle(o);
    }
    o->set_track(track());
    o->set_sym_id(Ornament::from_trill_type(tt));
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Trill::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TRILL_TYPE: return int(trill_type());
        case Pid::ORNAMENT_STYLE: return ornament_style();
        default: break;
    }
    return SLine::get_property_impl(property_id);
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Trill::set_property_impl(Pid property_id, const PropertyValue &val) {
    switch (property_id) {
        case Pid::TRILL_TYPE: set_trill_type(TrillType(val.to_int())); break;
        case Pid::ORNAMENT_STYLE: set_ornament_style(val.value<OrnamentStyle>()); break;
        case Pid::COLOR:
            set_color(val.value<Color>());
            set_line_color(val.value<Color>());
            break;
        default: return SLine::set_property_impl(property_id, val);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Trill::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TRILL_TYPE: return static_cast<int>(TrillType::TRILL_LINE);
        case Pid::ORNAMENT_STYLE: return OrnamentStyle::DEFAULT;
        case Pid::PLACEMENT: return style().style_v(Sid::TRILL_PLACEMENT);

        default: return SLine::property_default_impl(property_id);
    }
}

void Trill::do_compute_end_element_impl() {
    set_end_element(score()->find_chord_rest_ending_before_tick_in_staff_and_voice(tick2(), track2staff(track2()), voice()));
}

void Trill::set_accidental(Accidental *a) { accidental_ = EngravingObject::dom_handle(a); }

void Trill::set_cue_note_chord(Chord *c) { cue_note_chord_ = EngravingObject::dom_handle(c); }

Ornament *Trill::ornament() const { return resolve(ornament_); }

void Trill::set_ornament(Ornament *o) { ornament_ = EngravingObject::dom_handle(o); }

Accidental *Trill::accidental() const {
    if (Ornament *o = ornament()) {
        return trill_type_ == TrillType::DOWNPRALL_LINE ? o->accidental_below() : o->accidental_above();
    }
    return resolve(accidental_);
}

Chord *Trill::cue_note_chord() const {
    if (Ornament *o = ornament()) {
        return o->cue_note_chord();
    }
    return resolve(cue_note_chord_);
}

PlacementV Trill::placement_impl() const {
    Ornament *o = ornament();
    if (!o) return EngravingItem::placement_impl();
    const auto anchor = o->anchor();
    return anchor == ArticulationAnchor::AUTO ? (track() % 2 ? PlacementV::BELOW : PlacementV::ABOVE) :
                                                (anchor == ArticulationAnchor::TOP ? PlacementV::ABOVE : PlacementV::BELOW);
}
