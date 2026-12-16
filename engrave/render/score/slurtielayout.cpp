module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import :items;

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
using namespace engrave::score;
using namespace engrave::score::rendering::score;

loia::u32 SlurTieLayout::layout_system(const Slur *item, System *system, LayoutContext &ctx) {
    const double horizontal_tie_clearance = 0.35 * item->spatium();
    const double tie_clearance = 0.65 * item->spatium();
    const double continued_slur_offset_y = item->spatium() * .4;
    const double continued_slur_max_diff = 2.5 * item->spatium();
    Fraction stick = system->first_measure()->tick();
    Fraction etick = system->last_measure()->end_tick();

    const loia::u32 seg_idx = item->get_next_layout_system_segment(system, ctx.mut_layout_data());
    SlurTieSegmentData &slur_segment = *item->slur_segment_at(seg_idx, ctx.mut_layout_data());

    SpannerSegmentType sst;
    if (item->tick() >= stick) {
        //
        // this is the first call to layoutSystem,
        // processing the first line segment
        //
        if (item->start_cr() == 0 || item->start_cr()->measure() == 0) {
            LOGD("Slur::layout(): track %zu-%zu  %p - %p tick %d-%d null start anchor", item->track(), item->track2(), item->start_cr(),
                 item->end_cr(), item->tick().ticks(), item->tick2().ticks());
            return seg_idx;
        }
        if (item->ticks().is_zero() && !(item->start_cr() && item->start_cr()->is_grace()) &&
            !(item->end_cr() && item->end_cr()->is_grace()) && !item->is_incoming() && !item->is_outgoing()) {
            LOGD("Slur::layout(): track %zu tick %d zero-length slur, skipping", item->track(), item->tick().ticks());
            return seg_idx;
        }
        compute_up(item, ctx);
        sst = item->tick2() < etick ? SpannerSegmentType::SINGLE : SpannerSegmentType::BEGIN;
    } else if (item->tick() < stick && item->tick2() >= etick) {
        sst = SpannerSegmentType::MIDDLE;
    } else {
        sst = SpannerSegmentType::END;
    }
    slur_segment.spanner_segment_type = sst;

    const auto *start_cr = item->start_cr();
    const auto *end_cr = item->end_cr();
    if (!start_cr || (!end_cr && (sst == SpannerSegmentType::SINGLE || sst == SpannerSegmentType::END || item->is_outgoing()))) {
        return seg_idx;
    }

    SlurTiePos s_pos;
    slur_pos(item, &s_pos, ctx);
    PointF p1, p2;
    // adjust for ties
    p1 = s_pos.p1;
    p2 = s_pos.p2;
    bool constrain_left_anchor = false;

    const bool incoming_partial_slur = item->is_incoming();
    const bool outgoing_partial_slur = item->is_outgoing();

    // start anchor, either on the start chordrest or at the beginning of the system
    if ((sst == SpannerSegmentType::SINGLE || sst == SpannerSegmentType::BEGIN) && !incoming_partial_slur) {
        const Chord *sc = item->start_cr()->is_chord() ? to_chord(item->start_cr()) : nullptr;

        // on chord
        if (sc) {
            const Tie *tie = (item->up() ? sc->up_note() : sc->down_note())->tie_for();
            PointF end_point = PointF();
            if (tie && (tie->is_inside() || tie->up() != item->up() || tie_segment_should_be_skipped(tie))) {
                // there is a tie that starts on this chordrest
                tie = nullptr;
            }
            if (tie && !tie->segments_empty()) {
                end_point = tie->slur_segment_at(0)->ups(Grip::START).pos();
            }
            bool adjusted_vertically = false;
            if (tie) {
                if (item->up() && tie->up()) {
                    if (end_point.y() - p1.y() < tie_clearance) {
                        p1.ry() = end_point.y() - tie_clearance;
                        adjusted_vertically = true;
                    }
                } else if (!item->up() && !tie->up()) {
                    if (p1.y() - end_point.y() < tie_clearance) {
                        p1.ry() = end_point.y() + tie_clearance;
                        adjusted_vertically = true;
                    }
                }
            }
            const Tie *tie_back = sc->up_note()->tie_back();
            if (!adjusted_vertically && tie_back && (!tie_back->is_inside() || tie_back->is_partial_tie()) &&
                tie_back->up() == item->up() && !tie_segment_should_be_skipped(tie_back)) {
                // there is a tie that ends on this chordrest
                tie = tie_back;
                if (!tie->segments_empty()) {
                    end_point = tie->back_slur_segment()->ups(Grip::END).pos();
                    if (loia::abs(end_point.y() - p1.y()) < tie_clearance) {
                        p1.rx() += horizontal_tie_clearance;
                    }
                }
            }
        }
    } else if (sst == SpannerSegmentType::END || sst == SpannerSegmentType::MIDDLE || incoming_partial_slur) {
        // beginning of system
        const Measure *measure = item->start_cr()->measure();
        const ChordRest *first_cr =
            incoming_partial_slur ? measure->first_chord_rest(item->track()) : system->first_chord_rest(item->track2());
        const bool same_staff = first_cr && first_cr->v_staff_idx() == slur_segment.v_staff_idx();
        double y = p1.y();
        if (first_cr && first_cr == item->end_cr()) {
            constrain_left_anchor = true;
        }
        if (first_cr && first_cr->is_chord() && same_staff) {
            const Chord *chord = to_chord(first_cr);
            Shape chord_shape = chord->shape();
            static const auto ignored_types = [] {
                constexpr ElementType entries[] = {ElementType::ACCIDENTAL};
                return loia::FlatSet<ElementType>::from_span(entries);
            }();
            chord_shape.remove_types(ignored_types);
            y = item->up() ? chord_shape.top() : chord_shape.bottom();
            bool is_above_stem = chord->stem() && chord->up() == item->up();
            if (!is_above_stem) {
                y += continued_slur_offset_y * (item->up() ? -1 : 1);
            }
        }

        double segment_x = incoming_partial_slur ? measure->first_note_rest_segment_x(true) : system->first_note_rest_segment_x(true);
        p1 = PointF(segment_x, y);

        // adjust for ties at the start of the system
        const ChordRest *cr = incoming_partial_slur ? measure->first_chord_rest(item->track()) : system->first_chord_rest(item->track());
        const bool tie_same_staff = cr && cr->v_staff_idx() == item->staff_idx();
        if (cr && cr->is_chord() && cr->tick() >= stick && cr->tick() <= etick && tie_same_staff) {
            const Chord *c = to_chord(cr);
            const Tie *tie = nullptr;
            PointF end_point;
            const Tie *tie_back = c->up_note()->tie_back();
            if (tie_back && (tie_back->is_partial_tie() || !tie_back->is_inside()) && tie_back->up() == item->up() &&
                !tie_segment_should_be_skipped(tie_back)) {
                // there is a tie that ends on this chordrest
                if (!tie_back->segments_empty()) {
                    tie = tie_back;
                    end_point = tie->back_slur_segment()->ups(Grip::START).pos();
                }
            }
            if (tie) {
                if (tie->is_partial_tie()) {
                    p1.rx() = end_point.rx();
                }
                if (item->up() && tie->up()) {
                    if (end_point.y() - p1.y() < tie_clearance) {
                        p1.ry() = end_point.y() - tie_clearance;
                    }
                } else if (!item->up() && !tie->up()) {
                    if (p1.y() - end_point.y() < tie_clearance) {
                        p1.ry() = end_point.y() + tie_clearance;
                    }
                }
            }
        }
    }

    // end anchor
    if ((sst == SpannerSegmentType::SINGLE || sst == SpannerSegmentType::END) && !outgoing_partial_slur) {
        const Chord *ec = item->end_cr()->is_chord() ? to_chord(item->end_cr()) : nullptr;

        // on chord
        if (ec) {
            const Tie *tie = (item->up() ? ec->up_note() : ec->down_note())->tie_back();
            PointF end_point;
            if (tie && (tie->is_inside() || tie->up() != item->up() || tie_segment_should_be_skipped(tie))) {
                tie = nullptr;
            }
            bool adjusted_vertically = false;
            if (tie && !tie->segments_empty()) {
                end_point = tie->slur_segment_at(0)->ups(Grip::END).pos();
                if (item->up() && tie->up()) {
                    if (end_point.y() - p2.y() < tie_clearance) {
                        p2.ry() = end_point.y() - tie_clearance;
                        adjusted_vertically = true;
                    }
                } else if (!item->up() && !tie->up()) {
                    if (p2.y() - end_point.y() < tie_clearance) {
                        p2.ry() = end_point.y() + tie_clearance;
                        adjusted_vertically = true;
                    }
                }
            }
            const Tie *tie_for = ec->up_note()->tie_for();
            if (!adjusted_vertically && tie_for && (tie_for->is_partial_tie() || !tie_for->is_inside()) && tie_for->up() == item->up() &&
                !tie_segment_should_be_skipped(tie_for)) {
                // there is a tie that starts on this chordrest
                if (!tie_for->segments_empty() &&
                    loia::abs(tie_for->front_slur_segment()->ups(Grip::START).pos().y() - p2.y()) < tie_clearance) {
                    p2.rx() -= horizontal_tie_clearance;
                }
            }
        }
    } else {
        // at end of system
        const Measure *measure = outgoing_partial_slur ? end_cr->measure() : system->last_measure();
        const ChordRest *last_cr = outgoing_partial_slur ? measure->last_chord_rest(item->track()) : system->last_chord_rest(item->track());
        double y = p1.y();
        const bool same_staff = last_cr && last_cr->v_staff_idx() == slur_segment.v_staff_idx();
        if (last_cr && last_cr == item->start_cr()) {
            y += 0.25 * item->spatium() * (item->up() ? -1 : 1);
        } else if (last_cr && last_cr->is_chord() && same_staff) {
            const Chord *chord = to_chord(last_cr);
            Shape chord_shape = chord->shape();
            static const auto ignored_types = [] {
                constexpr ElementType entries[] = {ElementType::ACCIDENTAL};
                return loia::FlatSet<ElementType>::from_span(entries);
            }();
            chord_shape.remove_types(ignored_types);
            y = item->up() ? chord_shape.top() : chord_shape.bottom();
            bool is_above_stem = chord->stem() && chord->up() == item->up();
            if (!is_above_stem) {
                y += continued_slur_offset_y * (item->up() ? -1 : 1);
            }
            double diff = item->up() ? y - p1.y() : p1.y() - y;
            if (diff > continued_slur_max_diff) {
                y = p1.y() + (y > p1.y() ? continued_slur_max_diff : -continued_slur_max_diff);
            }
        }

        double ending_x = ending_x_for_open_ended_slur_tie(measure, start_cr->v_staff_idx());
        p2 = PointF(ending_x, y);

        // adjust for ties at the end of the system
        const ChordRest *cr = outgoing_partial_slur ? measure->last_chord_rest(item->track()) : system->last_chord_rest(item->track());
        const bool tie_same_staff = cr && cr->v_staff_idx() == item->staff_idx();

        if (cr && cr->is_chord() && cr->tick() >= stick && cr->tick() <= etick && tie_same_staff) {
            const Chord *c = to_chord(cr);
            const Tie *tie = nullptr;
            PointF end_point;
            const Tie *tie_for = c->up_note()->tie_for();
            if (tie_for && (tie_for->is_partial_tie() || !tie_for->is_inside()) && tie_for->up() == item->up() &&
                !tie_segment_should_be_skipped(tie_for)) {
                // there is a tie that starts on this chordrest
                if (!tie_for->segments_empty()) {
                    tie = tie_for;
                    end_point = tie->slur_segment_at(0)->ups(Grip::END).pos();
                }

                if (outgoing_partial_slur && tie->type() == ElementType::TIE && tie->nsegments() == 1) {
                    // For partial slurs ending midway through a tie, get top of the tie shape at the slur's end X
                    const SlurTieSegmentData *tie_seg = tie->front_slur_segment();
                    const Shape tie_shape = tie_seg->shape.translated(tie_seg->effective_pos());
                    if (item->up() && tie->up()) {
                        end_point.ry() = p2.y() + tie_shape.top_distance(p2);
                    } else if (!item->up() && !tie->up()) {
                        end_point.ry() = p2.y() - tie_shape.bottom_distance(p2);
                    }
                }
            }
            if (tie) {
                if (item->up() && tie->up()) {
                    if (end_point.y() - p2.y() < tie_clearance) {
                        p2.ry() = end_point.y() - tie_clearance;
                    }
                } else if (!item->up() && !tie->up()) {
                    if (p2.y() - end_point.y() < tie_clearance) {
                        p2.ry() = end_point.y() + tie_clearance;
                    }
                }
            }
        }
    }
    if (constrain_left_anchor) {
        p1.ry() = p2.y() + (0.25 * item->spatium() * (item->up() ? -1 : 1));
    }

    bool is_hanging_slur =
        sst == SpannerSegmentType::BEGIN || sst == SpannerSegmentType::END || incoming_partial_slur || outgoing_partial_slur;
    if (is_hanging_slur && ctx.conf().style_b(Sid::ANGLE_HANGING_SLURS_AWAY_FROM_STAFF)) {
        adjust_slur_floating_end_point_angles(item, slur_segment, p1, p2, incoming_partial_slur, outgoing_partial_slur);
    }

    layout_segment(item, slur_segment, p1, p2, &ctx);

    return seg_idx;
}

void SlurTieLayout::adjust_slur_floating_end_point_angles(const Slur *slur, const SlurTieSegmentData &slur_seg, PointF &p1, PointF &p2,
                                                          bool incoming_partial, bool outgoing_partial) {
    bool start_is_hanging = slur_seg.spanner_segment_type == SpannerSegmentType::END || incoming_partial;
    bool end_is_hanging = slur_seg.spanner_segment_type == SpannerSegmentType::BEGIN || outgoing_partial;

    IF_ASSERT_FAILED(start_is_hanging != end_is_hanging) { return; }

    bool up = slur->up();
    const double height_diff = 1.0 * slur->spatium();

    if (start_is_hanging) {
        double y_cur = p1.y();
        p1.set_y(up ? loia::min(y_cur, p2.y() - height_diff) : loia::max(y_cur, p2.y() + height_diff));
    } else if (end_is_hanging) {
        double y_cur = p2.y();
        p2.set_y(up ? loia::min(y_cur, p1.y() - height_diff) : loia::max(y_cur, p1.y() + height_diff));
    }
}

double SlurTieLayout::ending_x_for_open_ended_slur_tie(const Measure *measure, staff_idx_t staff_idx) {
    double ending_x = measure->ending_x_for_open_ended_lines();

    const SegmentType segment_types_to_avoid = SegmentType::TIME_SIG_TYPES | SegmentType::KEY_SIG_TYPES | SegmentType::CLEF_TYPES;

    // Find the first segment at the end of the measure which meets the criteria for the SlurTie to stop before it:
    const Segment *end_segment = measure->rendered().find_segment_r(segment_types_to_avoid, measure->ticks());
    const EngravingItem *end_item = nullptr;
    while (end_segment) {
        if (end_segment->is_type(segment_types_to_avoid) && end_segment->enabled()) {
            end_item = end_segment->effective_element(staff2track(staff_idx));
            if (end_item && end_item->visible() && end_item->add_to_skyline()) {
                break;
            }
        }
        end_segment = rendered_after(*end_segment).first();
    }

    if (!end_segment || !end_item) {
        return ending_x;
    }

    const double margin = end_item->style().style_absolute(Sid::LINE_END_TO_BARLINE_DISTANCE);
    const double item_left_x = measure->x() + end_segment->x() + end_item->ldata()->shape().translated(end_item->pos()).left();

    return loia::min(ending_x, item_left_x - margin);
}

//---------------------------------------------------------
//   slurPos
//    calculate position of start- and endpoint of slur
//    relative to System() position
//---------------------------------------------------------

static void
compute_slur_pos_common(const EngravingItem *owner, const ChordRest *scr, const ChordRest *ecr, bool up, Slur::StemFloated &stem_floated,
                        SlurTiePos *sp, LayoutContext &ctx, bool (*stem_side_fn)(const ChordRest *, bool, bool),
                        void (*fix_artic_fn)(const ChordRest *, const ChordRest *, double, PointF &, const Chord *, double, bool),
                        double (*def_stem_start_fn)(const TremoloTwoChord *), double (*def_stem_end_fn)(const TremoloTwoChord *),
                        void (*avoid_pre_bends_fn)(const Chord *, const Chord *, SlurTiePos *)) {
    stem_floated.reset();
    double spatium_value = (owner->staff_type() ? owner->staff_type()->line_distance().val() : 1.0) * owner->spatium();
    const double stem_side_inset = 0.5;
    const double stem_offset_x = 0.35;
    const double beam_clearance = 0.35;
    const double beam_anchor_inset = 0.15;
    const double straight_stem_x_offset = 0.5; // how far down a straight stem a slur attaches (percent)
    const double min_offset = 0.2;
    const loia::String font_name = engrave::base::text_ops::to_lower_ascii(ctx.engraving_font()->name());
    bool bulky_hook = font_name == "gonville" || font_name == "musejazz";
    const double fake_cutout_slope = bulky_hook ? 1.5 : 1.0;

    if (ecr == 0) {
        sp->p1 = scr->page_pos();
        sp->p1.rx() += scr->width();
        sp->p2 = sp->p1;
        sp->p2.rx() += 5 * spatium_value;
        sp->system1 = scr->measure()->system();
        sp->system2 = sp->system1;
        return;
    }

    bool use_tablature = owner->staff() && owner->staff()->is_tab_staff(ecr->tick());
    const bool use_jianpu = owner->on_jianpu_staff();
    bool staff_has_stems = !use_jianpu; // assume staff uses stems, except Jianpu
    const StaffType *stt = 0;
    if (use_tablature) {
        stt = owner->staff()->staff_type(owner->tick());
        staff_has_stems = stt->stem_through(); // if tab with stems beside, stems do not count for slur pos
    }

    const Chord *sc = nullptr;
    const Note *note1 = nullptr;
    if (scr->is_chord()) {
        sc = to_chord(scr);
        note1 = up || use_jianpu ? sc->up_note() : sc->down_note();
    }
    const Chord *ec = nullptr;
    const Note *note2 = nullptr;
    if (ecr->is_chord()) {
        ec = to_chord(ecr);
        note2 = up || use_jianpu ? ec->up_note() : ec->down_note();
    }

    sp->system1 = scr->measure()->system();
    sp->system2 = ecr->measure()->system();

    if (sp->system1 == 0) {
        LOGD("no system1");
        return;
    }

    sp->p1 = scr->pos() + scr->segment()->pos() + scr->measure()->pos();
    sp->p2 = ecr->pos() + ecr->segment()->pos() + ecr->measure()->pos();
    if (scr->is_grace()) {
        sp->p1 += scr->layout_parent()->pos();
    }
    if (ecr->is_grace()) {
        sp->p2 += ecr->layout_parent()->pos();
    }

    // adjust for cross-staff
    if (scr->v_staff_idx() != owner->v_staff_idx() && sp->system1) {
        double diff = sp->system1->staff(scr->v_staff_idx())->y() - sp->system1->staff(owner->v_staff_idx())->y();
        sp->p1.ry() += diff;
    }
    if (ecr->v_staff_idx() != owner->v_staff_idx() && sp->system2) {
        double diff = sp->system2->staff(ecr->v_staff_idx())->y() - sp->system2->staff(owner->v_staff_idx())->y();
        sp->p2.ry() += diff;
    }

    // account for centering or other adjustments (other than mirroring)
    if (note1 && !note1->ldata()->mirror.value()) {
        sp->p1.rx() += note1->x();
    }
    if (note2 && !note2->ldata()->mirror.value()) {
        sp->p2.rx() += note2->x();
    }

    PointF po = PointF();

    const Chord::StemData *stem1 = sc && staff_has_stems ? sc->stem() : nullptr;
    const Chord::StemData *stem2 = ec && staff_has_stems ? ec->stem() : nullptr;

    enum struct SlurAnchor : char { NONE, STEM };
    SlurAnchor sa1 = SlurAnchor::NONE;
    SlurAnchor sa2 = SlurAnchor::NONE;
    if (staff_has_stems) {
        if (sc && sc->hook() && sc->up() == up) {
            sa1 = SlurAnchor::STEM;
        }
        if (scr->up_or_default() == ecr->up_or_default() && scr->up_or_default() == up) {
            if (stem1 && !stem_side_fn(scr, up, true)) {
                sa1 = SlurAnchor::STEM;
            }
            if (stem2 && !stem_side_fn(ecr, up, false)) {
                sa2 = SlurAnchor::STEM;
            }
        } else if (ecr->segment()->system() != scr->segment()->system()) {
            // in the case of continued slurs, we anchor to stem when necessary
            if (stem1 && scr->up() == up && !scr->beam()) {
                sa1 = SlurAnchor::STEM;
            }
            if (stem2 && ecr->up() == up && !ecr->beam()) {
                sa2 = SlurAnchor::STEM;
            }
        }
    }

    double up_value = up ? -1.0 : 1.0;
    double hw1 = note1 ? note1->tab_head_width(stt) : scr->width() * scr->mag(); // if stt == 0, tabHeadWidth()
    double hw2 = note2 ? note2->tab_head_width(stt) : ecr->width() * ecr->mag(); // defaults to headWidth()
    PointF pt;
    switch (sa1) {
        case SlurAnchor::STEM: //sc can't be null
        {
            pt = StemLayout::stem_pos(sc) - sc->page_pos() + sc->stem()->line.p2();
            if (use_tablature) {
                pt.rx() = hw1 * 0.5 + (note1 ? note1->bbox_x_shift() : 0.0);
            }
            double yadj = -stem_side_inset * sc->intrinsic_mag();
            yadj *= spatium_value * up_value;
            double offset = loia::max(stem_offset_x * sc->intrinsic_mag(), min_offset);
            pt += PointF(offset * spatium_value, yadj);
            fix_artic_fn(scr, ecr, owner->spatium(), pt, sc, up_value, true);
            double fake_cutout = 0.0;
            if (!ctx.conf().style_b(Sid::USE_STRAIGHT_NOTE_FLAGS)) {
                const Chord::HookData *hook = sc->hook();
                if (hook && hook->bbox.translated(hook->effective_pos()).contains(pt)) {
                    fake_cutout = loia::min(0.0, loia::abs(yadj) - (hook->width() / fake_cutout_slope));
                    pt.rx() = StemLayout::stem_pos_x(sc) - fake_cutout;
                }
            } else {
                const Chord::HookData *hook = sc->hook();
                if (hook && hook->bbox.translated(hook->effective_pos()).contains(pt)) {
                    double hook_width = hook->width() * sc->mag();
                    pt.rx() = (hook_width * straight_stem_x_offset) + (hook->effective_pos().x() + sc->x());
                    if (up) {
                        pt.ry() = sc->down_note()->pos().y() - stem1->height() - (beam_clearance * spatium_value * .7);
                    } else {
                        pt.ry() = sc->up_note()->pos().y() + stem1->height() + (beam_clearance * spatium_value * .7);
                    }
                }
            }
            sp->p1 += pt;
        } break;
        case SlurAnchor::NONE: break;
    }
    switch (sa2) {
        case SlurAnchor::STEM: //ec can't be null
        {
            pt = StemLayout::stem_pos(ec) - ec->page_pos() + ec->stem()->line.p2();
            if (use_tablature) {
                pt.rx() = hw2 * 0.5;
            }
            double yadj;
            if (ec->beam() && ec->beam()->rendered_elements().front() != ec) {
                yadj = 0.75;
            } else if (ec->tremolo_two_chord() && ec->tremolo_two_chord()->chord2() == ec) {
                yadj = 0.75;
            } else {
                yadj = -stem_side_inset;
            }
            yadj *= spatium_value * up_value;
            double offset = loia::max(stem_offset_x * ec->intrinsic_mag(), min_offset);
            pt += PointF(-offset * spatium_value, yadj);
            fix_artic_fn(scr, ecr, owner->spatium(), pt, ec, up_value, true);
            sp->p2 += pt;
        } break;
        case SlurAnchor::NONE: break;
    }

    // A Jianpu slur is horizontal.
    double jianpu_y = 0.0;
    if (use_jianpu) {
        if (up) {
            jianpu_y = loia::min(scr->ldata()->bbox().top(), ecr->ldata()->bbox().top());
        } else {
            jianpu_y = loia::max(scr->ldata()->bbox().bottom(), ecr->ldata()->bbox().bottom());
        }
    }

    if (sa1 == SlurAnchor::NONE || sa2 == SlurAnchor::NONE) {
        bool stem_pos = false;

        po.rx() = hw1 * .5 + (note1 ? note1->bbox_x_shift() : 0.0);
        if (use_jianpu) {
            po.ry() = jianpu_y;
        } else if (note1) {
            po.ry() = note1->pos().y();
        } else if (up) {
            po.ry() = scr->ldata()->bbox().top();
        } else {
            po.ry() = scr->ldata()->bbox().top() + scr->height();
        }
        double offset = use_tablature ? 0.75 : 0.9;
        po.ry() += scr->intrinsic_mag() * spatium_value * offset * up_value;

        const TremoloTwoChord *trem = sc ? sc->tremolo_two_chord() : nullptr;
        if (stem1 || trem) {
            const Beam *beam1 = sc->beam();
            if (stem1 && beam1 && (beam1->rendered_elements().back() != sc) && (sc->up() == up)) {
                TLayout::layout_beam(beam1, ctx);
                double beam_width_sp = ctx.conf().style_s(Sid::BEAM_WIDTH).val() * beam1->mag_s();
                double offset2 = loia::max(beam_clearance * sc->intrinsic_mag(), min_offset) * spatium_value;
                double sh = sc->stem_length() + (beam_width_sp / 2) + offset2;
                if (up) {
                    po.ry() = StemLayout::stem_pos(sc).y() - sc->page_pos().y() - sh;
                } else {
                    po.ry() = StemLayout::stem_pos(sc).y() - sc->page_pos().y() + sh;
                }
                po.rx() = StemLayout::stem_pos_x(sc) + (beam_anchor_inset * spatium_value * sc->intrinsic_mag()) +
                          (sc->stem_line_width_mag() / 2 * up_value);
                fix_artic_fn(scr, ecr, owner->spatium(), po, sc, up_value, true);
                stem_pos = true;
            } else if (trem && trem->chord2() != sc && sc->up() == up) {
                TremoloLayout::layout(trem, ctx);
                const Note *note = up ? sc->up_note() : sc->down_note();
                double stem_height = stem1 ? sc->stem_length() : def_stem_start_fn(trem);
                double offset2 = loia::max(beam_clearance * sc->intrinsic_mag(), min_offset) * spatium_value;
                double sh = stem_height + offset2;

                if (up) {
                    po.ry() = StemLayout::stem_pos(sc).y() - sc->page_pos().y() - sh;
                } else {
                    po.ry() = StemLayout::stem_pos(sc).y() - sc->page_pos().y() + sh;
                }
                if (!stem1) {
                    po.rx() = note->notehead_center_x();
                } else {
                    po.rx() = StemLayout::stem_pos_x(sc) + (beam_anchor_inset * spatium_value * sc->intrinsic_mag()) +
                              (sc->stem_line_width_mag() / 2. * up_value);
                }
                fix_artic_fn(scr, ecr, owner->spatium(), po, sc, up_value, true);
                stem_pos = true;
            } else {
                double stem_offset_mag = stem_offset_x * sc->intrinsic_mag();
                if (sc->up() && up) {
                    if (use_tablature) {
                        po.rx() += stem_offset_mag * spatium_value;
                    } else {
                        po.rx() = hw1 + spatium_value * stem_offset_mag;
                    }
                }
                if ((sc->up() != ecr->up()) && (sc->up() == up)) {
                    stem_floated.left = true;
                    const Note *n1 = sc->up() ? sc->up_note() : sc->down_note();
                    const Note *n2 = nullptr;
                    if (ec) {
                        n2 = ec->up() ? ec->up_note() : ec->down_note();
                    }
                    double yd = (n2 ? n2->pos().y() : ecr->pos().y()) - n1->pos().y();
                    yd *= .5;
                    double sh = stem1 ? stem1->height() : 0.0;
                    if (up && yd < 0.0) {
                        po.ry() = loia::max(po.y() + yd, sc->down_note()->pos().y() - sh - spatium_value);
                    } else if (!up && yd > 0.0) {
                        po.ry() = loia::min(po.y() + yd, sc->up_note()->pos().y() + sh + spatium_value);
                    }
                    fix_artic_fn(scr, ecr, owner->spatium(), po, sc, up_value, true);
                    stem_pos = true;
                } else {
                    fix_artic_fn(scr, ecr, owner->spatium(), po, sc, up_value, sc->up() == up);
                }
            }
        } else if (sc) {
            fix_artic_fn(scr, ecr, owner->spatium(), po, sc, up_value, sc->up() == up);
        }

        if (sa1 == SlurAnchor::NONE) {
            sp->p1 += po;
        }

        if (sa2 == SlurAnchor::NONE) {
            po.rx() = hw2 * .5 + (note2 ? note2->bbox_x_shift() : 0.0);
            if (use_jianpu) {
                po.ry() = jianpu_y;
            } else if (note2) {
                po.ry() = note2->pos().y();
            } else if (up) {
                po.ry() = ecr->ldata()->bbox().top();
            } else {
                po.ry() = ecr->ldata()->bbox().top() + ecr->height();
            }
            double offset2 = use_tablature ? 0.75 : 0.9;
            po.ry() += ecr->intrinsic_mag() * spatium_value * offset2 * up_value;

            const TremoloTwoChord *trem2 = ec ? ec->tremolo_two_chord() : nullptr;
            if (stem2 || trem2) {
                const Beam *beam2 = ec->beam();
                if ((stem_pos && (scr->up() == ec->up())) ||
                    (beam2 && (!beam2->rendered_elements().empty()) && (beam2->rendered_elements().front() != ec) && (ec->up() == up) &&
                     sc && (sc->note_type() == NoteType::NORMAL)) ||
                    (trem2 && ec->up() == up)) {
                    if (beam2) {
                        TLayout::layout_beam(beam2, ctx);
                    }
                    if (trem2) {
                        TremoloLayout::layout(trem2, ctx);
                    }
                    double beam_width_sp = beam2 ? ctx.conf().style_s(Sid::BEAM_WIDTH).val() : 0;
                    const Note *note = up ? ec->up_note() : ec->down_note();
                    double stem_height = stem2 ? ec->stem_length() + (beam_width_sp / 2) : def_stem_end_fn(trem2);
                    double offset3 = loia::max(beam_clearance * ec->intrinsic_mag(), min_offset) * spatium_value;
                    double sh = stem_height + offset3;

                    if (up) {
                        po.ry() = StemLayout::stem_pos(ec).y() - ec->page_pos().y() - sh;
                    } else {
                        po.ry() = StemLayout::stem_pos(ec).y() - ec->page_pos().y() + sh;
                    }
                    if (!stem2) {
                        po.set_x(note->notehead_center_x());
                    } else {
                        po.set_x(StemLayout::stem_pos_x(ec) + (ec->stem_line_width_mag() / 2 * up_value) -
                                 (beam_anchor_inset * spatium_value * ec->intrinsic_mag()));
                    }
                    fix_artic_fn(scr, ecr, owner->spatium(), po, ec, up_value, true);
                } else {
                    double stem_offset_mag = stem_offset_x * ec->intrinsic_mag();
                    if (!ec->up() && !up) {
                        if (use_tablature) {
                            po.rx() -= stem_offset_mag * spatium_value;
                        } else {
                            po.rx() = -spatium_value * stem_offset_mag + note2->x();
                        }
                    } else if (use_tablature && up && ec->up()) {
                        po.rx() -= spatium_value * stem_offset_mag;
                    }

                    if ((scr->up() != ec->up()) && (ec->up() == up)) {
                        stem_floated.right = true;
                        const Note *n1 = nullptr;
                        if (sc) {
                            n1 = sc->up() ? sc->up_note() : sc->down_note();
                        }
                        const Note *n2 = ec->up() ? ec->up_note() : ec->down_note();
                        double yd = n2->pos().y() - (n1 ? n1->pos().y() : scr->pos().y());
                        yd *= .5;
                        double mh = stem2 ? stem2->height() : 0.0;
                        if (up && yd > 0.0) {
                            po.ry() = loia::max(po.y() - yd, ec->down_note()->pos().y() - mh - spatium_value);
                        } else if (!up && yd < 0.0) {
                            po.ry() = loia::min(po.y() - yd, ec->up_note()->pos().y() + mh + spatium_value);
                        }
                        fix_artic_fn(scr, ecr, owner->spatium(), po, ec, up_value, true);
                    } else {
                        fix_artic_fn(scr, ecr, owner->spatium(), po, ec, up_value, ec->up() == up);
                    }
                }
            } else if (ec) {
                fix_artic_fn(scr, ecr, owner->spatium(), po, ec, up_value, ec->up() == up);
            }
            sp->p2 += po;
        }
    }

    if (owner->staff_type()->is_tab_staff()) {
        avoid_pre_bends_fn(sc, ec, sp);
    }
}

void SlurTieLayout::slur_pos(const Slur *item, SlurTiePos *sp, LayoutContext &ctx) {
    compute_slur_pos_common(item, item->start_cr(), item->end_cr(), item->up(), item->stem_floated(ctx.mut_layout_data()), sp, ctx,
                            &stem_side_for_beam, &fix_articulations, &default_stem_length_start, &default_stem_length_end,
                            &avoid_pre_bends_on_tab);
}

void SlurTieLayout::adjust_for_tapping_half_slurs(const Tapping *tapping, bool up, SlurTiePos *sp, const Note *end_note) {
    if (tapping->staff_type()->is_tab_staff()) {
        return;
    }

    int staff_lines = end_note->staff()->lines(end_note->tick());
    bool note_is_inside_staff = end_note->line() > 1 && end_note->line() < 2 * (staff_lines - 1) - 1;
    bool note_is_on_space = end_note->line() % 2 != 0;
    if (note_is_inside_staff && note_is_on_space) {
        sp->p2.ry() += (up ? 0.2 : -0.2) * tapping->spatium();
    }
}

void SlurTieLayout::fix_articulations(const ChordRest *start_cr, const ChordRest *end_cr, double spatium, PointF &pt, const Chord *c,
                                      double up, bool stem_side) {
    double slur_tip_to_artic_vert_dist = c->spatium() * 0.5 * up;
    double slur_tip_inward_adjust = 0.1 * spatium;
    bool start = start_cr && start_cr == c;
    bool end = end_cr && end_cr == c;
    for (const Articulation *a : c->articulations()) {
        if (!a->layout_close_to_note() || !a->add_to_skyline()) {
            continue;
        }
        // skip if articulation on stem side but slur is not or vice versa
        if ((a->up() == c->up()) != stem_side) {
            continue;
        }
        // Correct x-position inwards
        const Note *note = c->up() ? c->down_note() : c->up_note();
        pt.rx() = a->x() + 0.5 * a->width() - note->x();
        if (start) {
            pt.rx() += slur_tip_inward_adjust;
        } else if (end) {
            pt.rx() -= slur_tip_inward_adjust;
        }
        // Adjust y-position
        if (a->up()) {
            pt.ry() = loia::min(pt.y(), a->y() + a->height() / 2 * up + slur_tip_to_artic_vert_dist);
        } else {
            pt.ry() = loia::max(pt.y(), a->y() + a->height() / 2 * up + slur_tip_to_artic_vert_dist);
        }
    }
}

void SlurTieLayout::adjust_end_points(const EngravingItem *owner, bool up, SlurTieSegmentData &slur_seg) {
    double spatium = owner->spatium();
    double lw = (owner->staff_type() ? owner->staff_type()->line_distance().val() : 1.0) * spatium;
    const double staff_line_margin = 0.175 + (0.5 * owner->style().style_s(Sid::STAFF_LINE_WIDTH).val() * (spatium / lw));
    PointF p1 = slur_seg.ups(Grip::START).p;
    PointF p2 = slur_seg.ups(Grip::END).p;

    double y1sp = p1.y() / lw;
    double y2sp = p2.y() / lw;

    // point 1
    const Staff *staff = owner->staff();
    int lines = staff ? staff->lines(owner->tick()) : 0;
    auto adjust_point = [staff_line_margin](bool is_up, double ysp) {
        double y1offset = ysp - loia::floor(ysp);
        double adjust = 0;
        if (is_up) {
            if (y1offset < staff_line_margin) {
                // endpoint too close to the line above
                adjust = -(y1offset + staff_line_margin);
            } else if (y1offset > 1 - staff_line_margin) {
                // endpoint too close to the line below
                adjust = -(y1offset - (1 - staff_line_margin));
            }
        } else {
            if (y1offset < staff_line_margin) {
                // endpoint too close to the line above
                adjust = staff_line_margin - y1offset;
            }
            if (y1offset > 1 - staff_line_margin) {
                // endpoint too close to the line below
                adjust = (1 - y1offset) + staff_line_margin;
            }
        }
        return adjust;
    };
    if (y1sp > -staff_line_margin && y1sp < (lines - 1) + staff_line_margin) {
        slur_seg.ups(Grip::START).p.ry() += adjust_point(up, y1sp) * lw;
    }
    if (y2sp > -staff_line_margin && y2sp < (lines - 1) + staff_line_margin) {
        slur_seg.ups(Grip::END).p.ry() += adjust_point(up, y2sp) * lw;
    }
}

void SlurTieLayout::avoid_collisions(const Slur *slur, SlurTieSegmentData &slur_seg, PointF &pp1, PointF &p2, PointF &p3, PointF &p4,
                                     Transform &to_system_coordinates, double &slur_angle, const LayoutContext *ctx) {
    double spatium = slur->spatium();
    double slur_length = loia::abs(p2.x() / spatium);
    bool slur_up = slur->up();
    int up_sign = slur_up ? -1 : 1;

    const ChordRest *start_cr = slur->start_cr();
    const ChordRest *end_cr = slur->end_cr();

    if (!start_cr || !end_cr) {
        return;
    }

    Shape seg_shapes = get_segment_shapes(slur, slur_seg, start_cr, end_cr, ctx); // Shape of the music under this slur
    add_min_clearance_to_shapes(seg_shapes, spatium, slur_up, start_cr, end_cr);

    if (seg_shapes.empty()) {
        return;
    }

    const double arc_clearance =
        -up_sign * compute_arc_clearance(spatium, slur_length, slur_angle); // Collision clearance at the center of the slur

    double left_balance = 0.0;
    double right_balance = 0.0;
    compute_adjustment_balance(slur, slur_seg, start_cr, end_cr, left_balance, right_balance);

    static constexpr unsigned max_iter = 30; // Max iterations allowed

    double step = compute_adjustment_step(up_sign, spatium, slur_length);

    // Divide slur in several rectangles to localize collisions
    const unsigned npoints = 20;
    loia::Vec<RectF> slur_rects;
    slur_rects.reserve(npoints);

    // Define separate collision areas (left-mid-center)
    struct SlurCollision {
        bool left = false;
        bool mid = false;
        bool right = false;

        void reset() {
            left = false;
            mid = false;
            right = false;
        }
    };

    SlurCollision collision;

    // CHECK FOR COLLISIONS
    unsigned iter = 0;
    do {
        collision.reset();
        // Update tranform because pp1 may change
        to_system_coordinates.reset();
        to_system_coordinates.translate(pp1.x(), pp1.y());
        to_system_coordinates.rotate_radians(slur_angle);
        // Create rectangles
        slur_rects.clear();
        CubicBezier clearance_bezier(PointF(0, 0), p3 + PointF(0.0, arc_clearance), p4 + PointF(0.0, arc_clearance), p2);
        for (unsigned i = 0; i < npoints - 1; i++) {
            PointF clearance_point1 = clearance_bezier.point_at_percent(double(i) / double(npoints));
            PointF clearance_point2 = clearance_bezier.point_at_percent(double(i + 1) / double(npoints));
            clearance_point1 = to_system_coordinates.map(clearance_point1);
            clearance_point2 = to_system_coordinates.map(clearance_point2);
            slur_rects.push_back(RectF(clearance_point1, clearance_point2));
        }
        // Check collisions
        for (unsigned i = 0; i < slur_rects.size(); i++) {
            bool left_section = i < slur_rects.size() / 3;
            bool mid_section = i >= slur_rects.size() / 3 && i < 2 * slur_rects.size() / 3;
            bool right_section = i >= 2 * slur_rects.size() / 3;
            if ((left_section && collision.left) || (mid_section && collision.mid) ||
                (right_section && collision.right)) { // If a collision is already found in this section, no need to check again
                continue;
            }
            bool intersection =
                slur->up() ? !Shape(slur_rects[i]).clears_vertically(seg_shapes) : !seg_shapes.clears_vertically(slur_rects[i]);
            if (intersection) {
                if (left_section) {
                    collision.left = true;
                }
                if (mid_section) {
                    collision.mid = true;
                }
                if (right_section) {
                    collision.right = true;
                }
            }
        }

        // In the even iterations, adjust the shape
        if (iter % 2 == 0) {
            static constexpr double shape_prefer_center_factor = 2.0;
            if (collision.left) {
                double shape_left_step = (1 - left_balance) * step / shape_prefer_center_factor;
                // Move left Bezier point up(/down) and outwards
                p3 += PointF(-loia::abs(shape_left_step), shape_left_step);
                // and a bit also the right point to compensate asymmetry
                p4 += PointF(loia::abs(shape_left_step), shape_left_step) / 2.0;
            }
            if (collision.mid) { // Move both Bezier points up(/down)
                double shape_left_step = (1 - left_balance) * step;
                double shape_right_step = (1 - right_balance) * step;
                p3 += PointF(0.0, (shape_left_step + shape_right_step) / 2);
                p4 += PointF(0.0, (shape_left_step + shape_right_step) / 2);
            }
            if (collision.right) {
                double shape_right_step = (1 - right_balance) * step / shape_prefer_center_factor;
                // Move right Bezier point up(/down) and outwards
                p4 += PointF(loia::abs(shape_right_step), shape_right_step);
                // and a bit also the left point to compensate asymmetry
                p3 += PointF(-loia::abs(shape_right_step), shape_right_step) / 2.0;
            }
        } else if (!slur_seg.is_end_points_edited()) {
            // In the odd iterations, adjust the end points
            // Slurs steeper than 45° are gently compensated
            static constexpr double steep_limit = loia::kPi / 4;
            // If the collision is in mid region, move more the endpoint which reduces the slur slant
            static constexpr double slant_reduction_angle = 5 * loia::kPi / 180;
            static constexpr double slant_reduction_length = 8;
            PointF p2_sys_coords = to_system_coordinates.map(p2);
            double cur_slant = (p2_sys_coords.y() - pp1.y()) / (p2_sys_coords.x() - pp1.x());
            if (collision.left || collision.mid || slur_angle < -steep_limit) {
                double end_point_left_step = left_balance * step;
                if (!collision.left && collision.mid && loia::abs(cur_slant) > slant_reduction_angle &&
                    slur_length > slant_reduction_length) {
                    double slant_reduction_ratio = loia::abs(cur_slant) / slant_reduction_angle;
                    bool left_is_outer = (slur_up && cur_slant > 0) || (!slur_up && cur_slant < 0);
                    end_point_left_step *= left_is_outer ? (1 / slant_reduction_ratio) : slant_reduction_ratio;
                }
                // Lift the left end point, i.e. tilt the slur around p2
                double step_x = loia::sin(slur_angle) * end_point_left_step;
                double step_y = loia::cos(slur_angle) * end_point_left_step;
                PointF pp1delta = PointF(step_x, step_y);
                pp1 += PointF(0.0, end_point_left_step);
                p3 += pp1delta * (p2.x() - p3.x()) / p2.x();
                p4 += pp1delta * (p2.x() - p4.x()) / p2.x();
                // All points are expressed with respect to pp1, so we need
                // to subtract pp1delta to avoid the whole slur moving up
                p2 -= pp1delta;
                p3 -= pp1delta;
                p4 -= pp1delta;
            }
            if (collision.right || collision.mid || slur_angle > steep_limit) {
                double end_point_right_step = right_balance * step;
                if (!collision.right && collision.mid && loia::abs(cur_slant) > slant_reduction_angle &&
                    slur_length > slant_reduction_length) {
                    double slant_reduction_ratio = loia::abs(cur_slant) / slant_reduction_angle;
                    bool right_is_outer = (slur_up && cur_slant < 0) || (!slur_up && cur_slant > 0);
                    end_point_right_step *= right_is_outer ? (1 / slant_reduction_ratio) : slant_reduction_ratio;
                }
                // Lift the right end point, i.e. tilt the slur around p1
                double step_x = loia::sin(slur_angle) * end_point_right_step;
                double step_y = loia::cos(slur_angle) * end_point_right_step;
                PointF p2delta = PointF(step_x, step_y);
                p2 += p2delta;
                p3 += p2delta * p3.x() / p2.x();
                p4 += p2delta * p4.x() / p2.x();
            }
        }
        // Enforce non-ugliness rules
        // 1) Slur cannot be taller than it is wide
        const double max_relative_height = loia::abs(p2.x());
        p3 = slur->up() ? PointF(p3.x(), loia::max(p3.y(), -max_relative_height)) : PointF(p3.x(), loia::min(p3.y(), max_relative_height));
        p4 = slur->up() ? PointF(p4.x(), loia::max(p4.y(), -max_relative_height)) : PointF(p4.x(), loia::min(p4.y(), max_relative_height));
        // 2) Tangent rule: p3 and p4 cannot be further left than p1 nor further right than p2
        PointF p3_sys_coord = to_system_coordinates.map(p3);
        PointF p4_sys_coord = to_system_coordinates.map(p4);
        PointF p2_sys_coord = to_system_coordinates.map(p2);
        p3_sys_coord = PointF(loia::max(pp1.x(), p3_sys_coord.x()), p3_sys_coord.y());
        p3_sys_coord = PointF(loia::min(p2_sys_coord.x(), p3_sys_coord.x()), p3_sys_coord.y());
        p4_sys_coord = PointF(loia::max(pp1.x(), p4_sys_coord.x()), p4_sys_coord.y());
        p4_sys_coord = PointF(loia::min(p2_sys_coord.x(), p4_sys_coord.x()), p4_sys_coord.y());
        p3 = to_system_coordinates.inverted().map(p3_sys_coord);
        p4 = to_system_coordinates.inverted().map(p4_sys_coord);

        ++iter;
    } while ((collision.left || collision.mid || collision.right) && iter < max_iter);
}

Shape SlurTieLayout::get_segment_shapes(const Slur *slur, const SlurTieSegmentData &slur_seg, const ChordRest *start_cr,
                                        const ChordRest *end_cr, const LayoutContext *ctx) {
    Shape seg_shapes;

    // Determine start and end segments for collision checks
    const Segment *start_seg = nullptr;
    if (slur_seg.is_single_begin_type()) {
        if (start_cr->is_chord() && to_chord(start_cr)->is_grace_after()) {
            // if this is a grace-note-after, the shape is stored the *appended* segment
            const Chord *parent = to_chord(start_cr->ownership_parent());
            if (parent) {
                // Spacing may have selected a segment that later moved. During
                // layout use that pass's recorded target, not a fresh tick lookup.
                const GraceNotesGroup *group = ctx ? ctx->grace_group(parent, true) : nullptr;
                start_seg = ctx ? (group ? group->appended_segment() : nullptr) : ChordLayout::grace_notes_after_segment(parent);
            }
        } else {
            start_seg = start_cr->segment(); // first of the slur
        }
    } else {
        start_seg = slur_seg.system->first_measure()->find_first_r(SegmentType::CHORD_REST, Fraction(0, 0)); // first of the system
    }

    const Segment *end_seg = nullptr;
    if (slur_seg.is_single_end_type()) {
        if (end_cr->is_chord() && to_chord(end_cr)->is_grace_after()) {
            // if this is a grace-note-after, the shape is stored the *appended* segment
            const Chord *parent = to_chord(end_cr->ownership_parent());
            if (parent) {
                // Spacing may have selected a segment that later moved. During
                // layout use that pass's recorded target, not a fresh tick lookup.
                const GraceNotesGroup *group = ctx ? ctx->grace_group(parent, true) : nullptr;
                end_seg = ctx ? (group ? group->appended_segment() : nullptr) : ChordLayout::grace_notes_after_segment(parent);
            }
        } else {
            end_seg = end_cr->segment(); // last of the slur
        }
    } else {
        end_seg = slur_seg.system->last_measure()->rendered().last(); // last of the system
    }

    if (!start_seg || !end_seg) {
        return seg_shapes;
    }

    for (const Segment *seg = start_seg; seg && (rendered_is_before(*seg, end_seg) || seg == end_seg); seg = rendered_next1_enabled(*seg)) {
        if (seg->is_type(SegmentType::BAR_LINE_TYPES) || seg->is_breath_type() || seg->has_time_sig_above_staves() ||
            seg->is_time_tick_type()) {
            continue;
        }
        seg_shapes.add(get_segment_shape(slur, slur_seg, seg, start_cr, end_cr));
    }

    return seg_shapes;
}

Shape SlurTieLayout::get_segment_shape(const Slur *slur, const SlurTieSegmentData &slur_seg, const Segment *seg, const ChordRest *start_cr,
                                       const ChordRest *end_cr) {
    staff_idx_t start_staff_idx = start_cr->staff_idx();
    staff_idx_t end_staff_idx = end_cr->staff_idx();
    Shape seg_shape = seg->staff_shape(start_staff_idx).translated(seg->pos() + seg->measure()->pos());

    bool cross_staff_slur = slur->is_cross_staff() && seg != start_cr->segment();

    // If cross-staff, also add the shape of second staff
    if (cross_staff_slur) {
        end_staff_idx = (end_cr->staff_idx() != start_staff_idx) ? end_cr->staff_idx() : end_cr->v_staff_idx();
        SysStaff *start_staff = slur_seg.system->staves()[start_staff_idx];
        SysStaff *end_staff = slur_seg.system->staves()[end_staff_idx];
        double dist = end_staff->y() - start_staff->y();
        Shape second_staff_shape = seg->staff_shape(end_staff_idx).translated(seg->pos() + seg->measure()->pos()); // translate horizontally
        second_staff_shape.translate(PointF(0.0, dist));                                                           // translate vertically
        seg_shape.add(second_staff_shape);
    }

    for (track_idx_t track = staff2track(start_staff_idx); track < staff2track(end_staff_idx, ::engrave::score::voices); ++track) {
        const EngravingItem *e = seg->effective_element(track);
        if (!e || !e->is_chord_rest()) {
            continue;
        }
        if (e->v_staff_idx() != slur_seg.v_staff_idx() && !cross_staff_slur) {
            continue;
        }
        // Gets tie and 2 note tremolo shapes
        if (e->is_chord()) {
            const Chord *chord = to_chord(e);
            if (chord->tremolo_two_chord()) {
                seg_shape.add(chord->tremolo_two_chord()->shape());
            }
            for (const Note *note : to_chord(e)->notes()) {
                const Tie *tie_for = note->tie_for();
                const Tie *tie_back = note->tie_back();
                if (tie_for && tie_for->up() == slur->up() && !tie_for->segments_empty()) {
                    const SlurTieSegmentData *tie_segment = tie_for->front_slur_segment();
                    if (tie_segment->is_single_begin_type()) {
                        seg_shape.add(tie_segment->shape);
                    }
                }
                if (tie_back && tie_back->up() == slur->up() && !tie_back->segments_empty()) {
                    const SlurTieSegmentData *tie_segment = tie_back->back_slur_segment();
                    if (tie_segment->is_end_type()) {
                        seg_shape.add(tie_segment->shape);
                    }
                }
            }
        }
    }

    // Remove items that the slur shouldn't try to avoid
    seg_shape.remove_if([&](ShapeElement &shape_el) {
        const ElementType type = shape_el.type();
        if (type == ElementType::LEDGER_LINE || type == ElementType::JIANPU_OCTAVE_DOT) {
            return true;
        }
        if (!shape_el.item() || !shape_el.item()->ownership_parent() || !shape_el.visible()) {
            return true;
        }
        const EngravingItem *item = shape_el.item();
        const EngravingObject *parent = item->ownership_parent();
        // Don't remove arpeggio starting on a different voice and ending on the same voice as endCR when slur is on the outside
        if ((type == ElementType::ARPEGGIO || type == ElementType::CHORD_BRACKET) && (end_cr->track() == to_arpeggio(item)->end_track()) &&
            end_cr->tick() == item->tick() && (!slur->up() && to_arpeggio(item)->span() > 1)) {
            return false;
        }

        // Its own startCR or items belonging to it, lyrics, fingering, ledger lines, articulation on endCR
        const bool dot_belongs_to_start_note = type == ElementType::NOTEDOT && parent == start_cr;
        if (item == start_cr || (parent == start_cr && !dot_belongs_to_start_note) || item->is_text_base() ||
            (item->is_articulation_family() && parent == end_cr) || type == ElementType::BEND ||
            type == ElementType::TAPPING_HALF_SLUR_SEGMENT) {
            return true;
        }
        // Ornament accidentals on start or end chord
        if (type == ElementType::ACCIDENTAL && parent->is_ornament()) {
            const EngravingObject *parent_parent = parent->ownership_parent();
            if (parent_parent && (parent_parent == start_cr || parent_parent == end_cr)) {
                return true;
            }
        }
        // Items that are on the start segment but in a different voice
        if ((item->tick() == start_cr->tick() && item->track() != start_cr->track()) ||
            (item->tick() == end_cr->tick() && item->track() != end_cr->track())) {
            return true;
        }
        // Edge-case: multiple voices and slur is on the inside
        if (item->v_staff_idx() == start_cr->staff_idx() &&
            ((!slur->up() && item->track() > start_cr->track())       // slur-down: ignore lower voices
             || (slur->up() && item->track() < start_cr->track()))) { // slur-up: ignore higher voices
            return true;
        }
        // Remove arpeggios spanning more than 1 voice starting on endCR's voice when the slur is on the inside
        if ((type == ElementType::ARPEGGIO || type == ElementType::CHORD_BRACKET) &&
            (end_cr->track() != item->track() || (!slur->up() && to_arpeggio(item)->span() > 1))) {
            return true;
        }
        // Ignore big time signatures
        if (type == ElementType::TIMESIG && to_time_sig(item)->time_sig_placement() != TimeSigPlacement::NORMAL) {
            return true;
        }
        // Ignore fermatas
        if (type == ElementType::FERMATA) {
            return true;
        }
        // Ignore fret diagrams
        if (type == ElementType::FRET_DIAGRAM) {
            return true;
        }

        if (type == ElementType::NOTE && to_note(item)->should_hide_fret()) {
            return true;
        }

        return false;
    });

    return seg_shape;
}

void SlurTieLayout::add_min_clearance_to_shapes(Shape &seg_shapes, double spatium, bool slur_up, const ChordRest *start_cr,
                                                const ChordRest *end_cr) {
    const double note_clearance = 0.4 * spatium;
    const double articulation_clearance = 0.20 * spatium;
    const double item_clearance = 0.1 * spatium;

    for (ShapeElement &shape_el : seg_shapes.elements()) {
        const EngravingItem *item = shape_el.item();
        const ElementType type = shape_el.type();
        if (!item) {
            continue;
        }
        const EngravingObject *virtual_parent = (type != item->type()) ? item : item->parent();
        if (virtual_parent == start_cr || virtual_parent == end_cr) {
            continue;
        }

        double clearance = 0.0;
        switch (shape_el.type()) {
            case ElementType::NOTE: clearance = note_clearance; break;
            case ElementType::ARTICULATION:
            case ElementType::ORNAMENT:
            case ElementType::TAPPING: clearance = articulation_clearance; break;
            default: clearance = item_clearance; break;
        }

        slur_up ? shape_el.adjust(0.0, -clearance, 0.0, 0.0) : shape_el.adjust(0.0, 0.0, 0.0, clearance);
    }
}

double SlurTieLayout::compute_arc_clearance(double spatium, double slur_length, double slur_angle) {
    static constexpr double clearance_to_length_ratio = 0.04;
    static constexpr double max_clearance = 0.5;
    static constexpr double min_clearance = 0.1;

    double clearance = clearance_to_length_ratio * slur_length * loia::pow(loia::cos(slur_angle), 2);
    clearance = loia::clamp(clearance, min_clearance, max_clearance);

    return clearance * spatium;
}

void SlurTieLayout::compute_adjustment_balance(const Slur *slur, const SlurTieSegmentData &slur_seg, const ChordRest *start_cr,
                                               const ChordRest *end_cr, double &left_balance, double &right_balance) {
    if (slur_seg.is_single_begin_type() && !slur->stem_floated().left) {
        if (slur_seg.is_begin_type() || has_articulation_above(slur->up(), start_cr) || slur->is_cross_staff()) {
            left_balance = 0.1;
        } else {
            left_balance = 0.4;
        }
    } else {
        left_balance = 0.9;
    }

    if (slur_seg.is_single_end_type() && !slur->stem_floated().right) {
        if (slur_seg.is_end_type() || has_articulation_above(slur->up(), end_cr) || slur->is_cross_staff()) {
            right_balance = 0.1;
        } else {
            right_balance = 0.4;
        }
    } else {
        right_balance = 0.9;
    }
}

bool SlurTieLayout::has_articulation_above(bool slur_up, const ChordRest *chord_rest) {
    IF_ASSERT_FAILED(chord_rest) { return false; }

    if (!chord_rest->is_chord()) {
        return false;
    }

    const Chord *chord = to_chord(chord_rest);

    for (const Articulation *artic : chord->articulations()) {
        if (!artic->layout_close_to_note() && artic->up() == slur_up) {
            return true;
        }
    }

    if (const Ornament *ornament = chord->find_ornament()) {
        if (ornament->up() == slur_up) {
            return true;
        }
    }

    return false;
}

double SlurTieLayout::compute_adjustment_step(int up_sign, double spatium, double slur_length) {
    double step = up_sign * 0.30 * spatium;

    static constexpr double long_slur_limit = 16.0; // in spaces
    if (slur_length > long_slur_limit) {
        step *= slur_length / long_slur_limit;
        step = loia::min(step, 1.5 * spatium);
    }

    return step;
}

bool SlurTieLayout::stem_side_for_beam(const ChordRest *cr, bool up, bool start) {
    if (!cr) {
        return false;
    }

    const Chord *c = cr->is_chord() ? to_chord(cr) : nullptr;
    bool adjust_for_beam = cr->beam() && cr->up() == up;
    if (start) {
        adjust_for_beam = adjust_for_beam && cr->beam()->rendered_elements().back() != cr;
    } else {
        adjust_for_beam = adjust_for_beam && cr->beam()->rendered_elements().front() != cr;
    }
    if (adjust_for_beam) {
        return true;
    }

    bool adjust_for_trem = false;
    const TremoloTwoChord *trem = c ? c->tremolo_two_chord() : nullptr;
    adjust_for_trem = trem && trem->up() == up;
    if (start) {
        adjust_for_trem = adjust_for_trem && trem->chord2() != c;
    } else {
        adjust_for_trem = adjust_for_trem && trem->chord1() != c;
    }
    return adjust_for_trem;
}

bool SlurTieLayout::is_over_beams(const ChordRest *start_cr, const ChordRest *end_cr, bool up) {
    // returns true if all the chords spanned by the slur are beamed, and all beams are on the same side of the slur
    if (!start_cr || !end_cr) {
        return false;
    }
    if (start_cr->track() != end_cr->track() || start_cr->tick() >= end_cr->tick()) {
        return false;
    }
    loia::usize track = start_cr->track();
    const Segment *seg = start_cr->segment();
    while (seg && seg->tick() <= end_cr->tick()) {
        const EngravingItem *el = seg->is_chord_rest_type() ? seg->effective_element(track) : nullptr;
        if (!el || !el->is_chord_rest()) {
            return false;
        }
        const ChordRest *cr = to_chord_rest(el);
        bool has_beam = cr->beam() && cr->up() == up;
        bool has_trem = false;
        if (cr->is_chord()) {
            const Chord *c = to_chord(cr);
            has_trem = c->tremolo_two_chord() && c->up() == up;
        }
        if (!(has_beam || has_trem)) {
            return false;
        }
        if ((!rendered_after(*seg).first() || rendered_after(*seg).first()->is_end_bar_line_type()) && seg->measure()->next_measure()) {
            seg = seg->measure()->next_measure()->rendered().first();
        } else {
            seg = rendered_after(*seg).first();
        }
    }
    return true;
}

void SlurTieLayout::avoid_pre_bends_on_tab(const Chord *sc, const Chord *ec, SlurTiePos *sp) {
    const GuitarBend *bend_on_start = nullptr;
    const GuitarBend *bend_on_end = nullptr;
    if (sc) {
        for (const Note *note : sc->notes()) {
            const GuitarBend *bf = note->bend_for();
            const GuitarBend *bb = note->bend_back();
            if (bf && !bf->segments_empty() && bf->bend_type() == GuitarBendType::PRE_BEND && !bf->angled_pre_bend()) {
                bend_on_start = bf;
            } else if (bb && !bb->segments_empty() && bb->bend_type() == GuitarBendType::PRE_BEND && !bb->angled_pre_bend()) {
                bend_on_start = bb;
            }
            if (bend_on_start) {
                break;
            }
        }
    }
    if (ec) {
        for (const Note *note : ec->notes()) {
            const GuitarBend *bf = note->bend_for();
            const GuitarBend *bb = note->bend_back();
            if (bf && !bf->segments_empty() && bf->bend_type() == GuitarBendType::PRE_BEND && !bf->angled_pre_bend()) {
                bend_on_end = bf;
            } else if (bb && !bb->segments_empty() && bb->bend_type() == GuitarBendType::PRE_BEND && !bb->angled_pre_bend()) {
                bend_on_end = bb;
            }
            if (bend_on_end) {
                break;
            }
        }
    }

    if (bend_on_start) {
        sp->p1.rx() = loia::max(sp->p1.x(), bend_on_start->front_bend_segment()->effective_pos().x() + 0.33 * sc->spatium());
    }
    if (bend_on_end) {
        sp->p2.rx() = loia::min(sp->p2.x(), bend_on_end->front_bend_segment()->effective_pos().x() - 0.33 * ec->spatium());
    }
}

bool SlurTieLayout::tie_segment_should_be_skipped(const Tie *item) {
    const Note *start_note = item->start_note();
    const StaffType *st = item->staff()->staff_type(start_note ? start_note->tick() : Fraction(0, 1));
    if (!st || !st->is_tab_staff()) {
        return false;
    }

    if (start_note && start_note->is_continuation_of_bend()) {
        return true;
    }

    ShowTiedFret show_tied_fret = static_cast<ShowTiedFret>(item->style().value(Sid::TAB_SHOW_TIED_FRET).to_int());

    return show_tied_fret == ShowTiedFret::NONE;
}

SlurTieSegmentData *SlurTieLayout::layout_tie_for(const Tie *item, System *system, LayoutContext &ctx) {
    ctx.mut_ldata(item)->set_pos(0, 0);

    if (!item->start_note()) {
        LOGD("no start note");
        return nullptr;
    }

    // do not layout ties in tablature if not showing back-tied fret marks
    if (tie_segment_should_be_skipped(item)) {
        if (!item->segments_empty()) {
            item->erase_spanner_segments(ctx.mut_layout_data());
        }

        return nullptr;
    }

    if (item->is_partial_tie()) {
        return layout_partial_tie(to_partial_tie(item), ctx);
    }

    calculate_direction(item, ctx);
    calculate_is_inside(item, ctx.mut_layout_data());

    SlurTiePos s_pos;
    s_pos.p1 = compute_default_start_or_end_point(item, Grip::START);

    compute_start_and_end_system(item, s_pos);

    int segment_count = s_pos.system1 == s_pos.system2 ? 1 : 2;
    if (segment_count == 2) {
        s_pos.p2 = PointF(ending_x_for_open_ended_slur_tie(system->last_measure(), item->start_note()->v_staff_idx()), s_pos.p1.y());
    } else {
        s_pos.p2 = compute_default_start_or_end_point(item, Grip::END);
    }

    correct_for_cross_staff(item, s_pos, s_pos.system1 != s_pos.system2 ? SpannerSegmentType::BEGIN : SpannerSegmentType::SINGLE);
    force_horizontal(item, s_pos);
    correct_for_jianpu(item, s_pos);

    item->fixup_segments(segment_count, ctx.mut_layout_data());
    SlurTieSegmentData &segment = *item->slur_segment_at(0, ctx.mut_layout_data());
    segment.track = item->track();
    segment.spanner_segment_type = s_pos.system1 != s_pos.system2 ? SpannerSegmentType::BEGIN : SpannerSegmentType::SINGLE;
    item->move_segment_to_system(0, system, ctx.mut_layout_data());
    segment.reset_adjustment_offset();
    segment.all_jump_points_inactive = item->all_jump_points_inactive();

    if (segment.autoplace_enabled(*item) && !segment.is_edited()) {
        adjust_x(item, segment, s_pos, Grip::START);
        if (segment.is_single_type()) {
            adjust_x(item, segment, s_pos, Grip::END);
        }
    }

    adjust_yfor_ledger_lines(item, segment, s_pos);

    segment.ups(Grip::START).p = s_pos.p1;
    segment.ups(Grip::END).p = s_pos.p2;

    if (segment.autoplace_enabled(*item) && !segment.is_edited()) {
        adjust_y(item, segment);
    } else {
        compute_bezier(item, segment);
    }

    add_line_attach_points(item, segment, ctx.mut_layout_data());
    return &segment;
}

// A Jianpu tie runs above the digits of both chords.
void SlurTieLayout::correct_for_jianpu(const Tie *item, SlurTiePos &s_pos) {
    if (!item->start_note() || !item->end_note()) {
        return;
    }

    if (!item->staff()->is_jianpu_staff(item->start_note()->tick())) {
        return;
    }

    const Chord *chord1 = item->start_note()->chord();
    const Chord *chord2 = item->end_note()->chord();
    if (!chord1 || !chord2) {
        return;
    }

    const double min_y = loia::min(chord1->ldata()->bbox().top(), chord2->ldata()->bbox().top());
    s_pos.p1 += PointF(0, min_y);
    s_pos.p2 += PointF(0, min_y);
}

SlurTieSegmentData *SlurTieLayout::layout_tie_back(const Tie *item, System *system, LayoutContext &ctx) {
    const Chord *chord = item->end_note() ? item->end_note()->chord() : nullptr;

    if (item->staff_type() && item->staff_type()->is_tab_staff()) {
        // On TAB, the presence of this tie may require to add a parenthesis
        ChordLayout::layout(chord, ctx);
    }
    // do not layout ties in tablature if not showing back-tied fret marks
    if (tie_segment_should_be_skipped(item)) {
        if (!item->segments_empty()) {
            item->erase_spanner_segments(ctx.mut_layout_data());
        }

        return nullptr;
    }

    if (item->is_partial_tie()) {
        return layout_partial_tie(to_partial_tie(item), ctx);
    }

    SlurTiePos s_pos;
    compute_start_and_end_system(item, s_pos);
    s_pos.p2 = compute_default_start_or_end_point(item, Grip::END);

    double x = system ? system->first_note_rest_segment_x(true) : 0;
    double y = s_pos.p2.y();
    s_pos.p1 = PointF(x, y);

    item->fixup_segments(2, ctx.mut_layout_data());
    SlurTieSegmentData &segment = *item->slur_segment_at(1, ctx.mut_layout_data());
    segment.track = item->track();
    item->move_segment_to_system(1, system, ctx.mut_layout_data());
    segment.reset_adjustment_offset();

    if (chord) {
        segment.staff_move = static_cast<int>(chord->v_staff_idx() - segment.staff_idx());
    }

    adjust_y(item, segment);
    segment.spanner_segment_type = SpannerSegmentType::END;

    if (segment.autoplace_enabled(*item) && !segment.is_edited()) {
        adjust_x(item, segment, s_pos, Grip::END);
    }

    adjust_yfor_ledger_lines(item, segment, s_pos);

    segment.ups(Grip::START).p = s_pos.p1;
    segment.ups(Grip::END).p = s_pos.p2;

    if (segment.autoplace_enabled(*item) && !segment.is_edited()) {
        adjust_y(item, segment);
    } else {
        compute_bezier(item, segment);
    }

    add_line_attach_points(item, segment, ctx.mut_layout_data());
    return &segment;
}

void SlurTieLayout::compute_start_and_end_system(const Tie *item, SlurTiePos &slur_tie_pos) {
    const Chord *start_chord = item->start_note() ? item->start_note()->chord() : nullptr;
    const Chord *end_chord = item->end_note() ? item->end_note()->chord() : nullptr;

    System *start_system = start_chord ? start_chord->measure()->system() : nullptr;

    System *end_system = end_chord ? end_chord->measure()->system() : start_system;

    if (!start_system && !end_system) {
        if (start_chord) {
            const Measure *m = start_chord->measure();
            LOGD("No system: measure is %d has %d count %d", m->is_mm_rest(), m->has_mm_rest(), m->mm_rest_count());
        } else {
            LOGD("No start or end system for tie at ") << item->tick().to_string();
        }
    }

    slur_tie_pos.system1 = start_system;
    slur_tie_pos.system2 = end_system;
}

PointF SlurTieLayout::compute_default_start_or_end_point(const Tie *tie, Grip start_or_end) {
    if (start_or_end != Grip::START && start_or_end != Grip::END) {
        return PointF();
    }

    bool start = start_or_end == Grip::START;

    const Note *note = start ? tie->start_note() : tie->end_note();
    const Chord *chord = note ? note->chord() : nullptr;

    if (!chord) {
        return PointF();
    }

    PointF result = note->pos() + chord->pos() + chord->segment()->pos() + chord->measure()->pos();

    const bool up = tie->up();
    const bool inside = tie->is_inside();
    const bool note_is_hidden_fret = note->should_hide_fret();
    const int up_sign = up ? -1 : 1;
    const int left_right_sign = start ? +1 : -1;
    const double note_width = note->width();
    const double note_height = note->height();
    const double spatium = tie->spatium();

    double base_x = (inside && !note_is_hidden_fret) ? (start ? note_width : 0.0) : note_optical_center_for_tie(note, up);
    double base_y = inside ? 0.0 : up_sign * note_height / 2;

    result += PointF(base_x, base_y);

    double visual_inset_sp = 0.0;
    if (inside || note->head_group() == NoteHeadGroup::HEAD_SLASH || note_is_hidden_fret) {
        visual_inset_sp = 0.2;
    } else if (note->has_another_straight_above_or_below(up)) {
        visual_inset_sp = 0.45;
    } else {
        visual_inset_sp = 0.1;
    }

    double visual_inset = visual_inset_sp * spatium * left_right_sign;
    const double y_offset = 0.20 * spatium * up_sign; // TODO: style

    result += PointF(visual_inset, y_offset);

    return result;
}

double SlurTieLayout::note_optical_center_for_tie(const Note *note, bool up) {
    if (note->head_group() == NoteHeadGroup::HEAD_SLASH) {
        double single_slash_width = note->sym_bbox(SymId::NOTEHEAD_SLASH_HORIZONTAL_ENDS).width();
        double note_width = note->head_width();
        double center = 0.20 * note->spatium() + 0.5 * (note_width - single_slash_width);
        return up ? note->ldata()->bbox().right() - center : note->ldata()->bbox().left() + center;
    }
    // Fret numbers and Jianpu digits have no SMuFL notehead anchors.
    if (!note->ldata()->cached_notehead_sym.has_value()) return 0.5 * note->width();
    SymId sym_id = note->ldata()->cached_notehead_sym.value();
    PointF cut_out_left = note->sym_smufl_anchor(sym_id, up ? SmuflAnchorId::CUT_OUT_NW : SmuflAnchorId::CUT_OUT_SW);
    PointF cut_out_right = note->sym_smufl_anchor(sym_id, up ? SmuflAnchorId::CUT_OUT_NE : SmuflAnchorId::CUT_OUT_SE);

    if (cut_out_left.is_null() || cut_out_right.is_null()) {
        return 0.5 * note->width();
    }

    return 0.5 * (cut_out_left.x() + cut_out_right.x());
}

void SlurTieLayout::create_slur_segments(const Slur *item, LayoutContext &ctx) {
    const ChordRest *start_cr = item->start_cr();
    const ChordRest *end_cr = item->end_cr();
    LOIA_DEBUG_ASSERT(start_cr && end_cr);

    const System *start_sys = start_cr->measure()->system();
    const System *end_sys = end_cr->measure()->system();

    const loia::Vec<System *> &systems = ctx.dom().systems();
    system_idx_t start_sys_idx = engrave::base::index_of(systems, start_sys);
    system_idx_t end_sys_idx = engrave::base::index_of(systems, end_sys);
    if (start_sys_idx == engrave::base::nidx || end_sys_idx == engrave::base::nidx) {
        return;
    }

    int segments_needed = 0;
    for (system_idx_t i = start_sys_idx; i <= end_sys_idx; ++i) {
        if (systems[i]->vbox()) {
            continue;
        }
        ++segments_needed;
    }
    int current_segments = int(item->nsegments());

    if (current_segments != segments_needed) {
        item->fixup_segments(segments_needed, ctx.mut_layout_data());
    }

    loia::u32 seg_idx = 0;
    for (system_idx_t i = start_sys_idx; i <= end_sys_idx; ++i) {
        System *system = systems[i];
        if (system->vbox()) {
            continue;
        }
        SlurTieSegmentData &line_segm = *item->slur_segment_at(seg_idx, ctx.mut_layout_data());
        item->move_segment_to_system(seg_idx, system, ctx.mut_layout_data());
        ++seg_idx;
        if (start_sys_idx == end_sys_idx) {
            line_segm.spanner_segment_type = SpannerSegmentType::SINGLE;
        } else if (i == start_sys_idx) {
            line_segm.spanner_segment_type = SpannerSegmentType::BEGIN;
        } else if (i > 0 && i != end_sys_idx) {
            line_segm.spanner_segment_type = SpannerSegmentType::MIDDLE;
        } else if (i == end_sys_idx) {
            line_segm.spanner_segment_type = SpannerSegmentType::END;
        }
    }
}

void SlurTieLayout::adjust_overlapping_slurs(const loia::Vec<System::SpannerSegmentRef> &segment_refs, const LayoutContext *ctx) {
    struct SlurSegRef {
        const Slur *slur = nullptr;
        SlurTieSegmentData *seg = nullptr;
    };

    loia::Vec<SlurSegRef> segments;
    for (const System::SpannerSegmentRef &ref : segment_refs) {
        if (ref.spanner && ref.spanner->is_slur()) {
            const Slur *slur = to_slur(ref.spanner);
            if (SlurTieSegmentData *seg = ctx ? slur->slur_segment_at(ref.seg_idx, ctx->mut_layout_data()) : nullptr) {
                segments.push_back({slur, seg});
            }
        }
    }
    if (segments.size() <= 1) {
        return;
    }

    const double spatium = segments.front().slur->spatium();
    const double slur_collision_vert_offset = 0.65 * spatium;
    const double slur_collision_horiz_offset = 0.2 * spatium;
    const double fuzzy_horiz_compare = 0.25 * spatium;
    auto compare = [fuzzy_horiz_compare](double x1, double x2) { return loia::abs(x1 - x2) < fuzzy_horiz_compare; };
    for (const SlurSegRef &r1 : segments) {
        const Slur *slur1 = r1.slur;
        SlurTieSegmentData *seg1 = r1.seg;
        for (const SlurSegRef &r2 : segments) {
            const Slur *slur2 = r2.slur;
            SlurTieSegmentData *seg2 = r2.seg;
            if (seg2 == seg1) {
                continue;
            }
            if (slur1->end_chord() == slur2->start_chord() && compare(seg1->ups(Grip::END).p.y(), seg2->ups(Grip::START).p.y())) {
                seg1->ups(Grip::END).p.rx() -= slur_collision_horiz_offset;
                seg2->ups(Grip::START).p.rx() += slur_collision_horiz_offset;
                SlurTieLayout::compute_bezier(slur1, *seg1, PointF(), ctx);
                SlurTieLayout::compute_bezier(slur2, *seg2, PointF(), ctx);
                continue;
            }

            // slurs don't collide with themselves or slurs on other staves
            if (seg1->v_staff_idx() != seg2->v_staff_idx()) {
                continue;
            }
            // slurs which don't overlap don't need to be checked
            if (seg1->ups(Grip::END).p.x() < seg2->ups(Grip::START).p.x() || seg2->ups(Grip::END).p.x() < seg1->ups(Grip::START).p.x() ||
                slur1->up() != slur2->up()) {
                continue;
            }
            // START POINT
            if (compare(seg1->ups(Grip::START).p.x(), seg2->ups(Grip::START).p.x())) {
                if (seg1->ups(Grip::END).p.x() > seg2->ups(Grip::END).p.x()) {
                    seg1->ups(Grip::START).p.ry() += slur_collision_vert_offset * (slur1->up() ? -1 : 1);
                    SlurTieLayout::compute_bezier(slur1, *seg1, PointF(), ctx);
                }
            }
            // END POINT
            if (compare(seg1->ups(Grip::END).p.x(), seg2->ups(Grip::END).p.x())) {
                if (seg1->ups(Grip::START).p.x() < seg2->ups(Grip::START).p.x()) {
                    seg1->ups(Grip::END).p.ry() += slur_collision_vert_offset * (slur1->up() ? -1 : 1);
                    SlurTieLayout::compute_bezier(slur1, *seg1, PointF(), ctx);
                }
            }
        }
    }
}

SlurTieSegmentData *SlurTieLayout::create_laissez_vib_segment(const LaissezVib *item, LayoutContext &ctx) {
    calculate_direction(item, ctx);
    calculate_is_inside(item, ctx.mut_layout_data());

    item->fixup_segments(1, ctx.mut_layout_data());
    SlurTieSegmentData &segment = *item->slur_segment_at(0, ctx.mut_layout_data());
    segment.spanner_segment_type = SpannerSegmentType::SINGLE;
    segment.track = item->track();
    item->move_segment_to_system(0, item->start_note()->chord()->segment()->measure()->system(), ctx.mut_layout_data());
    segment.reset_adjustment_offset();

    return &segment;
}

void SlurTieLayout::calculate_laissez_vib_x(const LaissezVib *lv, SlurTieSegmentData &segment, SlurTiePos &s_pos, bool smufl) {
    compute_start_and_end_system(lv, s_pos);
    s_pos.p1 = compute_default_start_or_end_point(lv, Grip::START);

    correct_for_cross_staff(lv, s_pos, SpannerSegmentType::SINGLE);

    if (segment.autoplace_enabled(*lv) && !segment.is_edited()) {
        adjust_x(lv, segment, s_pos, Grip::START);
    }

    if (smufl) {
        segment.symbol = lv->sym_id();
        const RectF sym_bb = lv->sym_bbox(segment.symbol);
        segment.shape.clear();
        segment.shape.add(sym_bb, lv, ElementType::LAISSEZ_VIB_SEGMENT, false, segment.visible);
        segment.mag = lv->start_note()->mag();
    }

    const double width = smufl ? segment.width() : lv->absolute_from_spatium(lv->min_length());

    s_pos.p2 = PointF(s_pos.p1.x() + width, s_pos.p1.y());
}

void SlurTieLayout::calculate_laissez_vib_y(const LaissezVib *lv, SlurTieSegmentData &segment, SlurTiePos &s_pos) {
    adjust_yfor_ledger_lines(lv, segment, s_pos);

    const Note *note = lv->start_note();
    const Chord *chord = note->chord();

    const auto *note_paren_info = chord->layout_parenthesis_group(note);

    const bool avoid_stem = chord->stem() && chord->stem()->visible && chord->up() == lv->up();
    if (note_paren_info && (!lv->is_outer_tie_of_chord(Grip::START) || avoid_stem)) {
        const ParenthesisData &paren = note_paren_info->left;
        RectF paren_bbox = paren.bbox().translated(chord->system_pos() + paren.effective_pos());
        double adj = s_pos.p1.y() - (lv->up() ? paren_bbox.top() : paren_bbox.bottom());
        const double paren_lv_padding = 0.1 * lv->spatium();
        adj += paren_lv_padding * (lv->up() ? 1.0 : -1.0);
        s_pos.p1.ry() -= adj;
        s_pos.p2.ry() -= adj;
    }

    segment.ups(Grip::START).p = s_pos.p1;
    segment.ups(Grip::END).p = s_pos.p2;

    if (segment.autoplace_enabled(*lv) && !segment.is_edited()) {
        adjust_y(lv, segment);
    } else {
        compute_bezier(lv, segment);
    }
}

SlurTieSegmentData *SlurTieLayout::create_partial_tie_segment(const PartialTie *item, LayoutContext &ctx) {
    const Chord *chord = item->is_outgoing() ? item->start_note()->chord() : item->end_note()->chord();

    calculate_direction(item, ctx);
    calculate_is_inside(item, ctx.mut_layout_data());

    item->fixup_segments(1, ctx.mut_layout_data());
    SlurTieSegmentData &segment = *item->slur_segment_at(0, ctx.mut_layout_data());
    segment.spanner_segment_type = SpannerSegmentType::SINGLE;
    item->move_segment_to_system(0, chord->segment()->measure()->system(), ctx.mut_layout_data());
    segment.track = item->track();
    segment.reset_adjustment_offset();
    segment.all_jump_points_inactive = item->all_jump_points_inactive();

    return &segment;
}

SlurTieSegmentData *SlurTieLayout::layout_partial_tie(const PartialTie *item, LayoutContext &ctx) {
    const bool outgoing = item->is_outgoing();
    SlurTieSegmentData *segment = create_partial_tie_segment(item, ctx);
    SlurTiePos s_pos;

    compute_start_and_end_system(item, s_pos);
    if (outgoing) {
        s_pos.p1 = compute_default_start_or_end_point(item, Grip::START);
    } else {
        s_pos.p2 = compute_default_start_or_end_point(item, Grip::END);
    }

    if (segment->autoplace_enabled(*item) && !segment->is_edited()) {
        adjust_x(item, *segment, s_pos, outgoing ? Grip::START : Grip::END);
    }

    set_partial_tie_end_pos(item, s_pos);

    correct_for_cross_staff(item, s_pos, SpannerSegmentType::SINGLE);

    adjust_yfor_ledger_lines(item, *segment, s_pos);

    segment->ups(Grip::START).p = s_pos.p1;
    segment->ups(Grip::END).p = s_pos.p2;

    if (segment->autoplace_enabled(*item) && !segment->is_edited()) {
        adjust_y(item, *segment);
    } else {
        compute_bezier(item, *segment);
    }

    add_partial_tie_line_attach_points(item, *segment, ctx.mut_layout_data());

    return segment;
}

void SlurTieLayout::set_partial_tie_end_pos(const PartialTie *item, SlurTiePos &s_pos) {
    const bool outgoing = item->is_outgoing();

    const Chord *chord = item->parent_note()->chord();
    const Segment *seg = chord->segment();
    const Measure *measure = seg->measure();
    const System *system = measure->system();

    if (seg->measure()->is_first_in_system() && !outgoing) {
        s_pos.p1 = PointF((system ? system->first_note_rest_segment_x(true) : 0), s_pos.p2.y());
        return;
    }

    auto should_skip_segment = [](const Segment *adj_seg, staff_idx_t staff) {
        bool inactive_or_invisible =
            !adj_seg->is_active() || !adj_seg->enabled() || adj_seg->all_elements_invisible() || !adj_seg->has_effective_elements(staff);
        bool is_above_staff = adj_seg->is_breath_type() || adj_seg->has_time_sig_above_staves();
        return inactive_or_invisible || is_above_staff;
    };

    const Segment *adj_seg = outgoing ? rendered_next1(*seg) : rendered_prev1(*seg);
    while (adj_seg && should_skip_segment(adj_seg, item->v_staff_idx())) {
        adj_seg = outgoing ? rendered_next1(*adj_seg) : rendered_prev1(*adj_seg);
    }

    double width_to_segment = 0.0;
    if (adj_seg) {
        const EngravingItem *element = adj_seg->effective_element(staff2track(item->v_staff_idx()));
        double el_pos = 0.0;
        double element_width = 0.0;
        if (element) {
            const Shape &elem_shape = element->shape();
            el_pos = element->pos().x() + elem_shape.bbox().x();
            element_width = elem_shape.bbox().width();
        }

        const double el_pos_in_system_coords = adj_seg->x_pos_in_system_coords() + el_pos;
        width_to_segment = outgoing ? el_pos_in_system_coords - s_pos.p1.x() : s_pos.p2.x() - (el_pos_in_system_coords + element_width);
        bool incoming_from_barline =
            !outgoing && element && element->is_bar_line() && to_bar_line(element)->display_bar_line_type() != BarLineType::START_REPEAT;
        width_to_segment -=
            item->style().style_absolute(incoming_from_barline ? Sid::BARLINE_TO_LINE_START_DISTANCE : Sid::LINE_END_TO_BARLINE_DISTANCE);
    }

    if (outgoing) {
        s_pos.p2 = PointF(s_pos.p1.x() + width_to_segment, s_pos.p1.y());
    } else {
        s_pos.p1 = PointF(s_pos.p2.x() - width_to_segment, s_pos.p2.y());
    }
}

void SlurTieLayout::layout_laissez_vib_chord(const Chord *chord, LayoutContext &ctx) {
    double chord_lv_end_point = loia::lowest_value<double>();

    struct LvEntry {
        const LaissezVib *lv = nullptr;
        SlurTiePos s_pos;
    };

    loia::Vec<LvEntry> lv_entries;
    const bool smufl_layout = ctx.conf().style_b(Sid::LAISSEZ_VIB_USE_SMUFL_SYM);

    for (const Note *note : chord->notes()) {
        const LaissezVib *lv = note->laissez_vib();
        if (!lv) {
            continue;
        }
        SlurTiePos s_pos;
        SlurTieSegmentData *lv_seg = create_laissez_vib_segment(lv, ctx);

        calculate_laissez_vib_x(lv, *lv_seg, s_pos, smufl_layout);

        chord_lv_end_point = loia::max(chord_lv_end_point, s_pos.p2.x());

        lv_entries.push_back({lv, s_pos});
    }

    for (LvEntry &entry : lv_entries) {
        const LaissezVib *lv = entry.lv;
        SlurTieSegmentData &lv_seg = *lv->slur_segment_at(0, ctx.mut_layout_data());
        const Note *note = lv->start_note();
        SlurTiePos s_pos = entry.s_pos;
        const double x_diff = chord_lv_end_point - s_pos.p2.x();
        s_pos.p2.set_x(chord_lv_end_point);
        if (smufl_layout) {
            s_pos.p1.set_x(s_pos.p1.x() + x_diff);
        }

        calculate_laissez_vib_y(lv, lv_seg, s_pos);

        if (smufl_layout) {
            const RectF sym_bb = lv->sym_bbox(lv_seg.symbol);
            lv_seg.shape.clear();
            lv_seg.shape.add(sym_bb, lv, ElementType::LAISSEZ_VIB_SEGMENT, false, lv_seg.visible);
            lv_seg.pos = s_pos.p1;
        }

        double y_origin = s_pos.system1->staff(chord->staff_idx())->y();
        double y_moved = s_pos.system1->staff(chord->v_staff_idx())->y();
        double y_diff = y_moved - y_origin;

        const PointF chord_pos = chord->pos() + chord->segment()->pos() + chord->measure()->pos() + PointF(0.0, y_diff);
        const PointF note_pos = chord_pos + note->pos();
        lv_seg.pos_relative_to_note = s_pos.p1 - note_pos;

        TLayout::fill_note_shape(note, ctx.mut_ldata(note));
    }
}

void SlurTieLayout::correct_for_cross_staff(const Tie *tie, SlurTiePos &s_pos, SpannerSegmentType type) {
    const Chord *start_chord = tie->start_note() ? tie->start_note()->chord() : nullptr;
    const Chord *end_chord = tie->end_note() ? tie->end_note()->chord() : nullptr;

    if (!start_chord) {
        return;
    }

    bool start_staff_diff = start_chord->v_staff_idx() != tie->staff_idx();
    bool end_staff_diff = end_chord ? end_chord->v_staff_idx() != tie->staff_idx() : false;
    double cur_y1 = s_pos.p1.y();
    double cur_y2 = s_pos.p2.y();

    if (type == SpannerSegmentType::BEGIN) {
        // Cross-system start tie
        if (start_staff_diff && s_pos.system1) {
            double y_origin = s_pos.system1->staff(tie->staff_idx())->y();
            double y_moved = s_pos.system1->staff(start_chord->v_staff_idx())->y();
            double y_diff = y_moved - y_origin;
            s_pos.p1.set_y(cur_y1 + y_diff);
            s_pos.p2.set_y(cur_y2 + y_diff);
        }
    } else if (type == SpannerSegmentType::SINGLE) {
        // Same system single tie
        if (start_staff_diff && s_pos.system1) {
            double y_origin = s_pos.system1->staff(tie->staff_idx())->y();
            double y_moved = s_pos.system1->staff(start_chord->v_staff_idx())->y();
            double y_diff = y_moved - y_origin;
            s_pos.p1.set_y(cur_y1 + y_diff);
            if (tie->is_laissez_vib()) {
                s_pos.p2.set_y(cur_y2 + y_diff);
                return;
            }
        }
        if (!end_chord) {
            return;
        }
        if (end_staff_diff && s_pos.system2) {
            double y_origin = s_pos.system2->staff(tie->staff_idx())->y();
            double y_moved = s_pos.system2->staff(end_chord->v_staff_idx())->y();
            double y_diff = y_moved - y_origin;
            s_pos.p2.set_y(cur_y2 + y_diff);
        }
    }
}

void SlurTieLayout::force_horizontal(const Tie *tie, SlurTiePos &s_pos) {
    const Note *start_note = tie->start_note();
    const Note *end_note = tie->end_note();

    if (start_note && end_note && start_note->line() == end_note->line() && start_note->v_staff_idx() == end_note->v_staff_idx()) {
        double y1 = s_pos.p1.y();
        double y2 = s_pos.p2.y();
        double outer_y = tie->up() ? loia::min(y1, y2) : loia::max(y1, y2);
        s_pos.p1.set_y(outer_y);
        s_pos.p2.set_y(outer_y);
    }
}

void SlurTieLayout::adjust_x(const Tie *tie, SlurTieSegmentData &tie_segment, SlurTiePos &s_pos, Grip start_or_end) {
    bool start = start_or_end == Grip::START;

    PointF &tie_point = start ? s_pos.p1 : s_pos.p2;
    double resulting_x = tie_point.x();

    const Note *note = start ? tie->start_note() : tie->end_note();
    const Note *other_note = start ? tie->end_note() : tie->start_note();
    if (!note || note->should_hide_fret()) {
        return;
    }

    const Chord *chord = note->chord();
    const Chord *other_chord = other_note ? other_note->chord() : nullptr;
    const Segment *chord_seg = chord->segment();
    const double spatium = tie->spatium();
    const double padding = 0.20 * spatium * (start ? 1 : -1); // TODO: style
    const bool is_grace =
        (chord && chord->is_grace()) || ((other_chord && other_chord->is_grace()) && chord->segment() == other_chord->segment());

    PointF system_pos = chord_seg->pos() + chord->measure()->pos() + (is_grace ? chord->pos() : PointF());
    if (chord->v_staff_idx() != tie_segment.v_staff_idx()) {
        System *system = tie_segment.system;
        double y_diff = system->staff(chord->v_staff_idx())->y() - system->staff(tie->staff_idx())->y();
        system_pos += PointF(0.0, y_diff);
    }

    const bool is_outer_tie_of_chord = tie->is_outer_tie_of_chord(start_or_end);

    TieDotsPlacement dots_placement = tie->style().style_v(Sid::TIE_DOTS_PLACEMENT).value<TieDotsPlacement>();
    bool clear_all_dots = start && dots_placement == TieDotsPlacement::AFTER_DOTS && !is_outer_tie_of_chord && chord->dots() > 0 &&
                          !ChordLayout::chord_has_dots_all_invisible(chord);
    if (clear_all_dots) {
        double dots_outer_edge = loia::lowest_value<double>();
        for (const Note *n : chord->notes()) {
            for (const NoteDotData &dot : n->dots()) {
                dots_outer_edge = loia::max(dots_outer_edge, dot.effective_pos().x() + dot.bbox.width() + n->x());
            }
        }
        dots_outer_edge += system_pos.x();
        resulting_x = dots_outer_edge + padding;
        tie_segment.add_adjustment_offset(PointF(resulting_x - tie_point.x(), 0.0), start_or_end);
        tie_point.set_x(resulting_x);
        return;
    }

    if (is_outer_tie_of_chord) {
        const Tie *other_tie = start ? note->tie_back() : note->tie_for();
        bool avoid_other_tie = other_tie && other_tie->up() == tie->up() && !other_tie->is_inside();
        if (avoid_other_tie) {
            resulting_x += 0.1 * spatium * (start ? 1 : -1);
        }
    }

    const bool avoid_stem = chord->stem() && chord->stem()->visible && chord->up() == tie->up();

    if (is_outer_tie_of_chord && !avoid_stem) {
        tie_segment.add_adjustment_offset(PointF(resulting_x - tie_point.x(), 0.0), start_or_end);
        tie_point.set_x(resulting_x);
        return;
    }

    Shape shape = is_grace ? chord->shape().translate(system_pos) : chord_seg->staff_shape(chord->v_staff_idx()).translated(system_pos);
    bool ignore_dot = start && (is_outer_tie_of_chord || dots_placement == TieDotsPlacement::BEFORE_DOTS);
    bool ignore_lv_seg = tie->is_laissez_vib();
    bool ignore_arpeggio = note == chord->down_note() && !tie->up();
    bool ignore_paren = tie->is_laissez_vib() && start;
    auto ignore_accidental = [&](const Accidental *acc) {
        bool acc_is_inward_of_tie = tie->up() ? acc->line() >= note->line() : acc->line() <= note->line();
        return !start && is_outer_tie_of_chord && acc_is_inward_of_tie;
    };

    static const auto ignored_types = [] {
        constexpr ElementType entries[] = {ElementType::HOOK,   ElementType::STEM_SLASH, ElementType::LEDGER_LINE,
                                           ElementType::LYRICS, ElementType::HARMONY,    ElementType::FRET_DIAGRAM};
        return loia::FlatSet<ElementType>::from_span(entries);
    }();
    shape.remove_if([&](ShapeElement &s) {
        const ElementType type = s.type();
        if (engrave::base::contains(ignored_types, type) || (type == ElementType::NOTEDOT && ignore_dot)) {
            return true;
        }
        bool remove = !s.item() || (type != ElementType::NOTEDOT && s.item() == note) ||
                      (type == ElementType::ACCIDENTAL && ignore_accidental(to_accidental(s.item()))) ||
                      (type == ElementType::LAISSEZ_VIB_SEGMENT && ignore_lv_seg) ||
                      ((type == ElementType::ARPEGGIO || type == ElementType::CHORD_BRACKET) && ignore_arpeggio) ||
                      (type == ElementType::PARENTHESIS && ignore_paren) ||
                      (type != s.item()->type() ? !s.visible() : !s.item()->add_to_skyline());
        return remove;
    });

    const double arc_side_margin = 0.3 * spatium;
    const double points_side_margin = 0.15 * spatium;
    const double y_below = tie_point.y() - (tie->up() ? arc_side_margin : points_side_margin);
    const double y_above = tie_point.y() + (tie->up() ? points_side_margin : arc_side_margin);
    double point_to_clear = start ? shape.right_most_edge_at_height(y_below, y_above) : shape.left_most_edge_at_height(y_below, y_above);

    point_to_clear += padding;

    resulting_x = start ? loia::max(resulting_x, point_to_clear) : loia::min(resulting_x, point_to_clear);

    adjust_xfor_ledger_lines(tie, start, chord, note, system_pos, padding, resulting_x);

    tie_segment.add_adjustment_offset(PointF(resulting_x - tie_point.x(), 0.0), start_or_end);
    tie_point.set_x(resulting_x);
}

void SlurTieLayout::adjust_xfor_ledger_lines(const Tie *tie, bool start, const Chord *chord, const Note *note,
                                             const PointF &chord_system_pos, double padding, double &resulting_x) {
    if (tie->is_inside() || chord->ledger_lines().empty()) {
        return;
    }

    bool is_outer_note = note == chord->up_note() || note == chord->down_note();
    if (is_outer_note) {
        return;
    }

    bool ledgers_above = false;
    bool ledgers_below = false;
    for (const Chord::LedgerLineData &ledger : chord->ledger_lines()) {
        if (ledger.pos.y() < 0.0) {
            ledgers_above = true;
        } else {
            ledgers_below = true;
        }
        if (ledgers_above && ledgers_below) {
            break;
        }
    }

    int note_line = note->line();
    bool is_odd_line = note_line % 2 != 0;
    bool is_above_staff = note_line <= 0;
    bool is_below_staff = note_line >= 2 * (note->staff()->lines(note->tick()) - 1);
    bool is_inside_staff = !is_above_staff && !is_below_staff;
    if (is_odd_line || is_inside_staff || (is_above_staff && !ledgers_above) || (is_below_staff && !ledgers_below)) {
        return;
    }

    Shape note_shape = note->shape();
    note_shape.remove_if([&](ShapeElement &s) {
        const ElementType type = s.type();
        if (type == ElementType::NOTEDOT || (tie->is_laissez_vib() && type == ElementType::LAISSEZ_VIB_SEGMENT)) {
            return true;
        }
        return s.item() && !s.item()->add_to_skyline();
    });
    note_shape.translate(note->pos() + chord_system_pos);
    double x_note_edge = (start ? note_shape.right() : note_shape.left()) + padding;

    resulting_x = start ? loia::max(resulting_x, x_note_edge) : loia::min(resulting_x, x_note_edge);
}

void SlurTieLayout::adjust_yfor_ledger_lines(const Tie *tie, SlurTieSegmentData &tie_segment, SlurTiePos &s_pos) {
    const Note *note = tie_segment.is_single_begin_type() ? tie->start_note() : tie->end_note();
    if (!note) {
        return;
    }

    const Chord *chord = note->chord();
    if (chord->ledger_lines().empty()) {
        return;
    }
    PointF chord_system_pos = chord->pos() + chord->segment()->pos() + chord->segment()->measure()->pos();
    PointF &tie_point = tie_segment.is_single_begin_type() ? s_pos.p1 : s_pos.p2;
    double spatium = tie->spatium();
    int up_sign = tie->up() ? -1 : 1;
    double margin = 0.4 * spatium;

    for (const Chord::LedgerLineData &ledger : chord->ledger_lines()) {
        PointF ledger_pos = ledger.pos + chord_system_pos;
        double y_diff = up_sign * (ledger_pos.y() - tie_point.y());
        bool collision = y_diff > 0 && y_diff < margin;
        if (collision) {
            s_pos.p1 += PointF(0.0, -up_sign * (margin - y_diff));
            s_pos.p2 += PointF(0.0, -up_sign * (margin - y_diff));
            compute_bezier(tie, tie_segment);
            break;
        }
    }
}

void SlurTieLayout::adjust_y(const Tie *tie, SlurTieSegmentData &tie_segment) {
    const Staff *staff = tie->score() ? tie->score()->staff(tie_segment.v_staff_idx()) : nullptr;
    if (!staff) {
        return;
    }

    const double spatium = tie->spatium();

    tie_segment.pos = PointF(0.0, tie->staff_offset_y());

    Fraction tick = tie->tick();

    compute_bezier(tie, tie_segment);

    bool up = tie->up();
    int up_sign = up ? -1 : 1;

    const double staff_line_dist = staff->line_distance(tick) * spatium;
    const double staff_line_thickness = tie->style().style_absolute(Sid::STAFF_LINE_WIDTH) * staff->staff_mag(tick);

    // 1. Check for bad end point protrusion

    const double end_point_y = tie_segment.ups(Grip::START).p.y();
    const int closest_line_to_endpoints = up ? loia::floor(end_point_y / staff_line_dist) : loia::ceil(end_point_y / staff_line_dist);
    const bool is_end_inside_staff = closest_line_to_endpoints >= 0 && closest_line_to_endpoints < staff->lines(tick);
    const bool is_end_inside_ledger_lines = !is_end_inside_staff && !tie->is_outer_tie_of_chord(Grip::START);

    const double half_line_thickness_correction = 0.5 * staff_line_thickness * up_sign;
    const double protrusion = loia::abs(end_point_y - (closest_line_to_endpoints * spatium - half_line_thickness_correction));
    const double bad_intersection_limit = 0.15 * spatium; // TODO: style

    bool bad_intersection = protrusion < bad_intersection_limit && (is_end_inside_staff || is_end_inside_ledger_lines);
    if (bad_intersection) {
        double corrected_y = closest_line_to_endpoints * spatium + half_line_thickness_correction + bad_intersection_limit * up_sign;
        tie_segment.add_adjustment_offset(PointF(0.0, corrected_y - end_point_y), Grip::START);
        tie_segment.add_adjustment_offset(PointF(0.0, corrected_y - end_point_y), Grip::END);
        tie_segment.ups(Grip::START).p.set_y(corrected_y);
        tie_segment.ups(Grip::END).p.set_y(corrected_y);
        compute_bezier(tie, tie_segment);
    }

    // 2. Check for bad arc protrusion

    RectF tie_segment_b_box = tie_segment.bbox();
    double tie_length = tie_segment_b_box.width();
    double tie_height = tie_segment_b_box.height();
    double mid_thickness = tie_segment.mid_thickness * 2;
    double y_outer_apogee = up ? tie_segment_b_box.top() : tie_segment_b_box.bottom();
    double y_inner_apogee = y_outer_apogee - mid_thickness * up_sign;
    double y_mid_apogee = 0.5 * (y_outer_apogee + y_inner_apogee);

    int closest_line_to_arc = loia::round(y_mid_apogee / staff_line_dist);
    bool is_arc_inside_staff = closest_line_to_arc >= 0 && closest_line_to_arc < staff->lines(tick);
    if (!is_arc_inside_staff) {
        return;
    }

    double outward_margin = -up_sign * (y_outer_apogee - (closest_line_to_arc * staff_line_dist - half_line_thickness_correction));
    double inward_margin = up_sign * (y_inner_apogee - (closest_line_to_arc * staff_line_dist + half_line_thickness_correction));
    const double bad_arc_intersection_limit = tie_length < 3 * spatium ? 0.1 * spatium : 0.15 * spatium;

    bool increase_arc = outward_margin - 0.5 * bad_arc_intersection_limit < inward_margin;
    bool correct_outwards = inward_margin < bad_arc_intersection_limit && increase_arc;
    bool correct_inwards = outward_margin < bad_arc_intersection_limit && !increase_arc;

    if (!correct_inwards && !correct_outwards) {
        return;
    }

    bool is_small_tie = tie_length < 2.0 * spatium && tie_height < 0.7 * spatium;
    // For ties this small, try to fit them within a staff space before changing their arc
    if (is_small_tie) {
        bool is_inside = tie->is_inside();
        bool is_outer_of_chord = tie->is_outer_tie_of_chord(Grip::START) || tie->is_outer_tie_of_chord(Grip::END);
        bool has_tied_second_inside = tie->has_tied_second_inside();
        if (!is_inside && !is_outer_of_chord && !has_tied_second_inside && !has_end_point_above_note(tie, tie_segment)) {
            double current_y = tie_segment.ups(Grip::START).p.y();
            double y_correction = -up_sign * (bad_arc_intersection_limit - outward_margin);
            tie_segment.add_adjustment_offset(PointF(0.0, y_correction), Grip::START);
            tie_segment.add_adjustment_offset(PointF(0.0, y_correction), Grip::END);
            tie_segment.ups(Grip::START).p.set_y(current_y + y_correction);
            tie_segment.ups(Grip::END).p.set_y(current_y + y_correction);
            compute_bezier(tie, tie_segment);
            return;
        } else {
            correct_outwards = true;
        }
    }

    double arc_correction = correct_outwards ? (bad_arc_intersection_limit - inward_margin) : (bad_arc_intersection_limit - outward_margin);
    double max_arc_correction = 0.75 * tie_height;
    double rest = arc_correction > max_arc_correction ? arc_correction - max_arc_correction : 0.0;
    arc_correction = loia::min(arc_correction, max_arc_correction);
    if (correct_outwards) {
        if (rest > 0) {
            rest *= up_sign;
            double current_y = tie_segment.ups(Grip::START).p.y();
            tie_segment.add_adjustment_offset(PointF(0.0, rest), Grip::START);
            tie_segment.add_adjustment_offset(PointF(0.0, rest), Grip::END);
            tie_segment.ups(Grip::START).p.set_y(current_y + rest);
            tie_segment.ups(Grip::END).p.set_y(current_y + rest);
        }
        compute_bezier(tie, tie_segment, PointF(0.0, -arc_correction));
    } else if (correct_inwards) {
        compute_bezier(tie, tie_segment, PointF(0.0, arc_correction));
    }
}

bool SlurTieLayout::has_end_point_above_note(const Tie *tie, const SlurTieSegmentData &tie_segment) {
    const Note *start_note = tie->start_note();
    const Note *end_note = tie->end_note();

    if ((tie_segment.is_single_begin_type() && !start_note) || (tie_segment.is_single_end_type() && !end_note)) {
        return false;
    }

    const Chord *start_chord = start_note->chord();
    PointF start_note_pos = start_note->pos() + start_chord->pos() + start_chord->segment()->pos() + start_chord->measure()->pos();

    const Chord *end_chord = end_note->chord();
    PointF end_note_pos = end_note->pos() + end_chord->pos() + end_chord->segment()->pos() + end_chord->measure()->pos();

    PointF tie_start_pos = tie_segment.ups(Grip::START).pos();
    PointF tie_end_pos = tie_segment.ups(Grip::END).pos();

    return (tie_start_pos.x() < start_note_pos.x() + start_note->width() && !start_note->should_hide_fret()) ||
           (tie_end_pos.x() > end_note_pos.x() && !end_note->should_hide_fret());
}

void SlurTieLayout::resolve_vertical_tie_collisions(const loia::Vec<TieSegRef> &stacked_ties) {
    if (stacked_ties.size() < 2) {
        return;
    }

    loia::SmallVec<TieSegRef, 8> downward_ties;
    loia::SmallVec<TieSegRef, 8> upward_ties;
    for (const TieSegRef &ref : stacked_ties) {
        if (!ref.tie->up()) {
            downward_ties.push_back(ref);
        } else {
            upward_ties.push_back(ref);
        }
    }

    auto fix_tie_collision = [](const TieSegRef &this_ref, const TieSegRef &next_ref) {
        const Tie *this_tie_owner = this_ref.tie;
        const Tie *next_tie_owner = next_ref.tie;
        SlurTieSegmentData &this_tie = *this_ref.seg;
        SlurTieSegmentData &next_tie = *next_ref.seg;

        double spatium = this_tie_owner->spatium();
        bool up = this_tie_owner->up();
        int up_sign = up ? -1 : 1;

        double this_tie_outer_y = up ? this_tie.bbox().top() : this_tie.bbox().bottom();
        double next_tie_inner_y = (up ? next_tie.bbox().top() : next_tie.bbox().bottom()) - up_sign * 2 * next_tie.mid_thickness;
        double clearance_margin = 0.15 * spatium;
        bool collision = up_sign * (next_tie_inner_y - this_tie_outer_y) < clearance_margin;
        if (!collision) {
            return;
        }

        if (!this_tie_owner->score()) {
            return;
        }
        const Staff *staff = this_tie_owner->score()->staff(this_tie.v_staff_idx());
        if (!staff) {
            return;
        }

        Fraction tick = this_tie_owner->tick();
        double y_mid_point = 0.5 * (this_tie_outer_y + next_tie_inner_y);
        double half_line_dist = 0.5 * staff->line_distance(tick) * spatium;
        int mid_line = loia::round(y_mid_point / half_line_dist);
        bool inside_staff = mid_line >= -1 && mid_line <= 2 * (staff->lines(tick) - 1) + 1;
        if (inside_staff) {
            y_mid_point = mid_line * half_line_dist;
        }

        double this_tie_y_correction = y_mid_point - up_sign * 0.5 * clearance_margin - this_tie_outer_y;
        double next_tie_y_correction = y_mid_point + up_sign * 0.5 * clearance_margin - next_tie_inner_y;

        double this_shoulder_off = this_tie.adjustment_offset(Grip::BEZIER1).y();
        double next_shoulder_off = next_tie.adjustment_offset(Grip::BEZIER1).y();
        // Subtract it otherwise it gets summed twice
        this_tie.add_adjustment_offset(PointF(0.0, -this_shoulder_off), Grip::BEZIER1);
        this_tie.add_adjustment_offset(PointF(0.0, -this_shoulder_off), Grip::BEZIER2);
        next_tie.add_adjustment_offset(PointF(0.0, -next_shoulder_off), Grip::BEZIER1);
        next_tie.add_adjustment_offset(PointF(0.0, -next_shoulder_off), Grip::BEZIER2);

        compute_bezier(this_tie_owner, this_tie, PointF(0.0, -up_sign * (this_shoulder_off + this_tie_y_correction)));
        compute_bezier(next_tie_owner, next_tie, PointF(0.0, -up_sign * (next_shoulder_off + next_tie_y_correction)));
    };

    if (upward_ties.size() >= 2) {
        for (loia::usize i = 0; i + 1 < upward_ties.size(); ++i) {
            fix_tie_collision(upward_ties[i], upward_ties[i + 1]);
        }
    }

    if (downward_ties.size() >= 2) {
        // Walk from bottom to top, reversing stacked_ties order for downward ties.
        for (loia::usize i = downward_ties.size() - 1; i > 0; --i) {
            fix_tie_collision(downward_ties[i], downward_ties[i - 1]);
        }
    }
}

void SlurTieLayout::compute_up(const Slur *slur, LayoutContext &ctx) {
    LayoutDataStore &store = ctx.mut_layout_data();
    switch (slur->slur_direction()) {
        case DirectionV::UP: slur->set_up(true, store); break;
        case DirectionV::DOWN: slur->set_up(false, store); break;
        case DirectionV::AUTO: {
            //
            // assumption:
            // slurs have only chords or rests as start/end elements
            //
            const ChordRest *chord_rest1 = slur->start_cr();
            const ChordRest *chord_rest2 = slur->end_cr();
            if (chord_rest1 == 0 || chord_rest2 == 0) {
                slur->set_up(true, store);
                break;
            }
            const Chord *chord1 = slur->start_cr()->is_chord() ? to_chord(slur->start_cr()) : nullptr;
            const Chord *chord2 = slur->end_cr()->is_chord() ? to_chord(slur->end_cr()) : nullptr;
            if (chord2 && !chord2->staff()->is_drum_staff(chord2->tick()) &&
                slur->start_cr()->measure()->system() != slur->end_cr()->measure()->system()) {
                // HACK: if the end chord is in a different system, it may have never been laid out yet.
                // But we need to know its direction to decide slur direction, so need to compute it here.
                for (const Note *note : chord2->notes()) {
                    note->update_layout_line(store); // because chord direction is based on note lines
                }

                ChordLayout::compute_up(chord2, ctx);
            }

            if (chord1 && chord1->beam() && chord1->beam()->cross()) {
                // TODO: stem direction is not finalized, so we cannot use it here
                slur->set_up(true, store);
                break;
            }

            if (chord1 && chord1->on_jianpu_staff()) {
                // A Jianpu slur takes the side opposite the diminution beams.
                slur->set_up(ctx.conf().style().style_v(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT).value<PlacementV>() != PlacementV::ABOVE,
                             store);
                break;
            }

            slur->set_up(!(chord_rest1->up()), store);

            // Check if multiple voices
            bool multiple_voices = false;
            const Measure *m1 = chord_rest1->measure();
            while (m1 && m1->tick() <= chord_rest2->tick()) {
                if ((m1->rendered().has_voices(chord_rest1->staff_idx(), slur->tick(), slur->ticks() + chord_rest2->ticks())) && chord1) {
                    multiple_voices = true;
                    break;
                }
                m1 = m1->next_measure();
            }
            if (multiple_voices) {
                // slurs go on the stem side
                if (chord_rest1->voice() > 0 || chord_rest2->voice() > 0) {
                    slur->set_up(false, store);
                } else {
                    slur->set_up(true, store);
                }
            } else if (chord1 && chord2 && !chord1->is_grace() && is_direction_mixture(chord1, chord2, ctx)) {
                // slurs go above if there are mixed direction stems between c1 and c2
                // but grace notes are exceptions
                slur->set_up(true, store);
            } else if (chord1 && chord2 && chord1->is_grace() && chord2 != chord1->parent() && is_direction_mixture(chord1, chord2, ctx)) {
                slur->set_up(true, store);
            }
        } break;
    }
}

void SlurTieLayout::compute_bezier(const Tie *tie, SlurTieSegmentData &tie_seg, PointF shoulder_offset) {
    const PointF tie_start = tie_seg.ups(Grip::START).p + tie_seg.ups(Grip::START).off;
    const PointF tie_end = tie_seg.ups(Grip::END).p + tie_seg.ups(Grip::END).off;
    if (!engrave::base::real_is_equal_or_more(tie_end.x(), tie_start.x())) {
        return;
    }

    PointF tie_end_normalized = tie_end - tie_start; // normalize to zero
    if (engrave::base::real_is_null(tie_end_normalized.x())) {
        return;
    }

    const double tie_angle =
        loia::atan(tie_end_normalized.y() / tie_end_normalized.x()); // angle required from tie start to tie end--zero if horizontal
    Transform t;
    t.rotate_radians(-tie_angle); // rotate so that we are working with horizontal ties regardless of endpoint height difference
    tie_end_normalized = t.map(tie_end_normalized); // apply that rotation
    shoulder_offset = t.map(shoulder_offset);       // also apply to shoulderOffset

    const double spatium_value = tie->spatium();
    double tie_length_in_sp = tie_end_normalized.x() / spatium_value;

    const double min_shoulder_height = tie->min_shoulder_height();
    const double max_shoulder_height = tie->max_shoulder_height();
    double shoulder_h = min_shoulder_height + spatium_value * 0.3 * loia::sqrt(loia::abs(tie_length_in_sp - 1));
    shoulder_h = loia::clamp(shoulder_h, min_shoulder_height, max_shoulder_height);

    shoulder_h -= shoulder_offset.y();

    PointF shoulder_adjust_offset = tie->up() ? PointF(0.0, shoulder_offset.y()) : PointF(0.0, -shoulder_offset.y());
    tie_seg.add_adjustment_offset(shoulder_adjust_offset, Grip::BEZIER1);
    tie_seg.add_adjustment_offset(shoulder_adjust_offset, Grip::BEZIER2);

    if (!tie->up()) {
        shoulder_h = -shoulder_h;
    }

    double shoulder_w = 0.6; // TODO: style

    const double tie_width = tie_end_normalized.x();
    const double bezier1_x = (tie_width - tie_width * shoulder_w) * .5 + shoulder_offset.x();
    const double bezier2_x = bezier1_x + tie_width * shoulder_w + shoulder_offset.x();

    const PointF tie_drag = PointF(tie_width * .5, 0.0);

    const PointF bezier1(bezier1_x, -shoulder_h);
    const PointF bezier2(bezier2_x, -shoulder_h);

    compute_mid_thickness(tie, false, tie->style_type(), tie->scaling_factor(), tie_seg, tie_length_in_sp);

    PointF tie_thickness(0.0, 0.0);
    if (tie->style_type() == SlurStyleType::SOLID) {
        tie_thickness.set_y(tie_seg.mid_thickness);
    }

    const PointF bezier1_offset = t.map(tie_seg.ups(Grip::BEZIER1).off);
    const PointF bezier2_offset = t.map(tie_seg.ups(Grip::BEZIER2).off);

    //-----------------------------------calculate p6
    const PointF bezier1_final = bezier1 + bezier1_offset;
    const PointF bezier2_final = bezier2 + bezier2_offset;

    const PointF tie_shoulder = 0.5 * (bezier1_final + bezier2_final);
    //-----------------------------------

    PainterPath path = PainterPath();
    path.move_to(PointF());
    path.cubic_to(bezier1 + bezier1_offset - tie_thickness, bezier2 + bezier2_offset - tie_thickness, tie_end_normalized);
    if (tie->style_type() == SlurStyleType::SOLID) {
        path.cubic_to(bezier2 + bezier2_offset + tie_thickness, bezier1 + bezier1_offset + tie_thickness, PointF());
    }

    // translate back
    t.reset();
    t.translate(tie_start.x(), tie_start.y());
    t.rotate_radians(tie_angle);
    path = t.map(path);
    tie_seg.path = path;

    tie_seg.ups(Grip::BEZIER1).p = t.map(bezier1);
    tie_seg.ups(Grip::BEZIER2).p = t.map(bezier2);
    tie_seg.ups(Grip::END).p = t.map(tie_end_normalized) - tie_seg.ups(Grip::END).off;
    tie_seg.ups(Grip::DRAG).p = t.map(tie_drag);
    tie_seg.ups(Grip::SHOULDER).p = t.map(tie_shoulder);

    fill_shape(tie, spanner_segment_type(tie->type()), tie->style_type(), tie_seg, tie_length_in_sp);
}

static void compute_slur_bezier_impl(
    const EngravingItem *owner, ElementType seg_type, bool is_tapping_half_slur, const Slur *as_slur, bool up, SlurStyleType style_type,
    double scaling_factor, const ChordRest *start_cr, const ChordRest *end_cr, SlurTieSegmentData &slur_seg, PointF shoulder_offset,
    const LayoutContext *ctx, void (*adjust_end_points_fn)(const EngravingItem *, bool, SlurTieSegmentData &),
    double (*compute_shoulder_h_fn)(const EngravingItem *, bool, bool, const ChordRest *, const ChordRest *, double, PointF),
    void (*avoid_collisions_fn)(const Slur *, SlurTieSegmentData &, PointF &, PointF &, PointF &, PointF &, Transform &, double &,
                                const LayoutContext *),
    void (*compute_mid_thickness_fn)(const EngravingItem *, bool, SlurStyleType, double, SlurTieSegmentData &, double),
    void (*fill_shape_fn)(const EngravingItem *, ElementType, SlurStyleType, SlurTieSegmentData &, double)) {
    // Avoid bad staff line intersections
    if (slur_seg.autoplace) {
        adjust_end_points_fn(owner, up, slur_seg);
    }
    // If end point adjustment is locked, restore the endpoints to where they were before
    if (slur_seg.is_end_points_edited()) {
        slur_seg.ups(Grip::START).off += slur_seg.end_point_off1;
        slur_seg.ups(Grip::END).off += slur_seg.end_point_off2;
    }
    // Get start and end points (have been calculated before)
    PointF pp1 = slur_seg.ups(Grip::START).p + slur_seg.ups(Grip::START).off;
    PointF pp2 = slur_seg.ups(Grip::END).p + slur_seg.ups(Grip::END).off;
    PointF oldp1 = pp1;
    PointF oldp2 = pp2;

    double slur_angle = loia::atan((pp2.y() - pp1.y()) / (pp2.x() - pp1.x()));
    Transform rotate;
    rotate.rotate_radians(-slur_angle);
    Transform to_slur_coordinates;
    to_slur_coordinates.rotate_radians(-slur_angle);
    to_slur_coordinates.translate(-pp1.x(), -pp1.y());
    Transform to_system_coordinates = to_slur_coordinates.inverted();
    PointF p2 = to_slur_coordinates.map(pp2);
    shoulder_offset = rotate.map(shoulder_offset);

    double spatium_value = owner->spatium();
    double shoulder_w;
    double d = p2.x() / spatium_value;

    if (d < 0) {
        return;
    }

    if (d < 2) {
        shoulder_w = 0.60;
    } else if (d < 10) {
        shoulder_w = 0.5;
    } else if (d < 18) {
        shoulder_w = 0.6;
    } else {
        shoulder_w = 0.7;
    }

    double shoulder_h = compute_shoulder_h_fn(owner, is_tapping_half_slur, up, start_cr, end_cr, d, shoulder_offset);

    double c = p2.x();
    double c1 = (c - c * shoulder_w) * .5 + shoulder_offset.x();
    double c2 = c1 + c * shoulder_w + shoulder_offset.x();
    PointF p3(c1, -shoulder_h);
    PointF p4(c2, -shoulder_h);
    slur_seg.ups(Grip::BEZIER1).p = to_system_coordinates.map(p3);
    slur_seg.ups(Grip::BEZIER2).p = to_system_coordinates.map(p4);
    p3 += shoulder_offset + rotate.map(slur_seg.ups(Grip::BEZIER1).off);
    p4 += shoulder_offset + rotate.map(slur_seg.ups(Grip::BEZIER2).off);
    slur_seg.ups(Grip::BEZIER1).off += rotate.inverted().map(shoulder_offset);
    slur_seg.ups(Grip::BEZIER2).off += rotate.inverted().map(shoulder_offset);

    if (slur_seg.autoplace && !is_tapping_half_slur && as_slur) {
        avoid_collisions_fn(as_slur, slur_seg, pp1, p2, p3, p4, to_system_coordinates, slur_angle, ctx);
    }

    slur_seg.ups(Grip::START).p = pp1 - slur_seg.ups(Grip::START).off;
    slur_seg.ups(Grip::END).p = to_system_coordinates.map(p2) - slur_seg.ups(Grip::END).off;
    adjust_end_points_fn(owner, up, slur_seg);
    PointF newpp1 = slur_seg.ups(Grip::START).p + slur_seg.ups(Grip::START).off;
    PointF difference = rotate.map(newpp1 - pp1);
    pp1 = newpp1;
    pp2 = slur_seg.ups(Grip::END).p + slur_seg.ups(Grip::END).off;
    p3 -= difference;
    p4 -= difference;
    if (!slur_seg.is_end_points_edited()) {
        slur_seg.end_point_off1 = pp1 - oldp1;
        slur_seg.end_point_off2 = pp2 - oldp2;
    } else {
        slur_seg.end_point_off1 = PointF();
        slur_seg.end_point_off2 = PointF();
    }
    to_slur_coordinates.reset();
    to_slur_coordinates.rotate_radians(-slur_angle);
    to_slur_coordinates.translate(-pp1.x(), -pp1.y());
    to_system_coordinates = to_slur_coordinates.inverted();
    p2 = to_slur_coordinates.map(pp2);

    PointF p5 = 0.5 * p2;
    PointF p6 = 0.5 * (p3 + p4);

    slur_seg.ups(Grip::BEZIER1).p = to_system_coordinates.map(p3) - slur_seg.ups(Grip::BEZIER1).off;
    slur_seg.ups(Grip::BEZIER2).p = to_system_coordinates.map(p4) - slur_seg.ups(Grip::BEZIER2).off;
    slur_seg.ups(Grip::DRAG).p = to_system_coordinates.map(p5);
    slur_seg.ups(Grip::SHOULDER).p = to_system_coordinates.map(p6);

    compute_mid_thickness_fn(owner, true, style_type, scaling_factor, slur_seg, p2.x() / spatium_value);

    PointF thick(0.0, 0.0);
    if (style_type == SlurStyleType::SOLID) {
        thick.set_y(slur_seg.mid_thickness);
    }

    PainterPath path = PainterPath();
    path.move_to(PointF());
    path.cubic_to(p3 - thick, p4 - thick, p2);
    if (style_type == SlurStyleType::SOLID) {
        path.cubic_to(p4 + thick, p3 + thick, PointF());
    }

    path = to_system_coordinates.map(path);
    slur_seg.path = path;

    fill_shape_fn(owner, seg_type, style_type, slur_seg, p2.x() / spatium_value);
}

void SlurTieLayout::compute_bezier(const Slur *slur, SlurTieSegmentData &slur_seg, PointF shoulder_offset, const LayoutContext *ctx) {
    compute_slur_bezier_impl(slur, spanner_segment_type(slur->type()), false, slur, slur->up(), slur->style_type(), slur->scaling_factor(),
                             slur->start_cr(), slur->end_cr(), slur_seg, shoulder_offset, ctx, &adjust_end_points, &compute_shoulder_height,
                             &avoid_collisions, &compute_mid_thickness, &fill_shape);
}

void SlurTieLayout::layout_tapping_half_slur(const Tapping *tapping, TappingHalfSlurData &half_slur, System *system, LayoutContext &ctx) {
    const Chord *chord = tapping->parent() && tapping->parent()->is_chord() ? to_chord(tapping->parent()) : nullptr;
    if (!chord || !chord->measure()) {
        return;
    }

    SlurTieSegmentData &seg = half_slur.seg;
    seg.system = system;
    seg.spanner_segment_type = SpannerSegmentType::SINGLE;

    switch (half_slur.slur_direction) {
        case DirectionV::UP: half_slur.up = true; break;
        case DirectionV::DOWN: half_slur.up = false; break;
        case DirectionV::AUTO:
            if (chord->on_jianpu_staff()) {
                half_slur.up = ctx.conf().style().style_v(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT).value<PlacementV>() != PlacementV::ABOVE;
            } else {
                half_slur.up = !chord->up();
                if (chord->measure()->rendered().has_voices(chord->staff_idx(), chord->tick(), chord->ticks())) {
                    half_slur.up = chord->voice() == 0;
                }
            }
            break;
    }

    SlurTiePos s_pos;
    Slur::StemFloated stem_floated;
    compute_slur_pos_common(tapping, chord, chord, half_slur.up, stem_floated, &s_pos, ctx, &stem_side_for_beam, &fix_articulations,
                            &default_stem_length_start, &default_stem_length_end, &avoid_pre_bends_on_tab);
    const bool use_jianpu = tapping->on_jianpu_staff();
    const Note *note2 = half_slur.up || use_jianpu ? chord->up_note() : chord->down_note();
    if (note2) {
        adjust_for_tapping_half_slurs(tapping, half_slur.up, &s_pos, note2);
    }

    PointF p2 = s_pos.p2;
    const double horizontal_tie_clearance = 0.35 * tapping->spatium();
    const double tie_clearance = 0.65 * tapping->spatium();
    const Tie *tie = (half_slur.up ? chord->up_note() : chord->down_note())->tie_back();
    if (tie && (tie->is_inside() || tie->up() != half_slur.up || tie_segment_should_be_skipped(tie))) {
        tie = nullptr;
    }
    bool adjusted_vertically = false;
    if (tie && !tie->segments_empty()) {
        PointF end_point = tie->slur_segment_at(0)->ups(Grip::END).pos();
        if (half_slur.up && tie->up()) {
            if (end_point.y() - p2.y() < tie_clearance) {
                p2.ry() = end_point.y() - tie_clearance;
                adjusted_vertically = true;
            }
        } else if (!half_slur.up && !tie->up()) {
            if (p2.y() - end_point.y() < tie_clearance) {
                p2.ry() = end_point.y() + tie_clearance;
                adjusted_vertically = true;
            }
        }
    }
    const Tie *tie_for = chord->up_note()->tie_for();
    if (!adjusted_vertically && tie_for && (tie_for->is_partial_tie() || !tie_for->is_inside()) && tie_for->up() == half_slur.up &&
        !tie_segment_should_be_skipped(tie_for)) {
        if (!tie_for->segments_empty() && loia::abs(tie_for->front_slur_segment()->ups(Grip::START).pos().y() - p2.y()) < tie_clearance) {
            p2.rx() -= horizontal_tie_clearance;
        }
    }

    const PointF p1 = p2 - PointF(2.5 * tapping->spatium(), 0.0);

    const StaffType *st_type = tapping->staff_type();
    if (st_type && st_type->is_hidden_element_on_tab(Sid::SLUR_SHOW_TAB_COMMON, Sid::SLUR_SHOW_TAB_SIMPLE)) {
        seg.skip_draw = true;
        seg.system = nullptr;
        return;
    }

    seg.skip_draw = false;
    seg.pos = PointF(0.0, tapping->staff_offset_y());
    seg.ups(Grip::START).p = p1;
    seg.ups(Grip::END).p = p2;
    seg.extra_height = 0.0;

    const double scaling_factor = chord->is_grace() ? to_chord(chord->parent())->intrinsic_mag() : chord->intrinsic_mag();
    compute_slur_bezier_impl(tapping, ElementType::TAPPING_HALF_SLUR_SEGMENT, true, nullptr, half_slur.up, half_slur.style_type,
                             scaling_factor, chord, chord, seg, PointF(), &ctx, &adjust_end_points, &compute_shoulder_height,
                             &avoid_collisions, &compute_mid_thickness, &fill_shape);
    // Tapping half-slurs are not registered in System::segment_refs; do not retain an untracked System *.
    seg.system = nullptr;
}

double SlurTieLayout::compute_shoulder_height(const EngravingItem *owner, bool is_tapping_half_slur, bool up, const ChordRest *start_cr,
                                              const ChordRest *end_cr, double slur_length_in_sp, PointF shoulder_offset) {
    double spatium = owner->spatium();

    if (is_tapping_half_slur) {
        double shoulder_h = (owner->staff_type()->is_tab_staff() ? 1.0 : 0.6) * spatium;
        return up ? shoulder_h : -shoulder_h;
    }

    double shoulder_h = loia::sqrt(slur_length_in_sp / 4) * spatium;

    static constexpr double shoulder_reduction = 0.75;
    if (is_over_beams(start_cr, end_cr, up)) {
        shoulder_h *= shoulder_reduction;
    }

    shoulder_h -= shoulder_offset.y();
    if (!up) {
        shoulder_h = -shoulder_h;
    }

    return shoulder_h;
}

double SlurTieLayout::default_stem_length_start(const TremoloTwoChord *tremolo) {
    return TremoloLayout::extended_stem_len_with_two_note_tremolo(tremolo, tremolo->chord1()->default_stem_length(),
                                                                  tremolo->chord2()->default_stem_length())
        .first;
}

double SlurTieLayout::default_stem_length_end(const TremoloTwoChord *tremolo) {
    return TremoloLayout::extended_stem_len_with_two_note_tremolo(tremolo, tremolo->chord1()->default_stem_length(),
                                                                  tremolo->chord2()->default_stem_length())
        .second;
}

bool SlurTieLayout::is_direction_mixture(const Chord *c1, const Chord *c2, LayoutContext &ctx) {
    if (c1->track() != c2->track()) {
        return false;
    }
    const bool up = c1->up();
    if (c2->is_grace() && c2->up() != up) {
        return true;
    }
    if (c1->is_grace_before() && c2->is_grace_after() && c1->ownership_parent() == c2->ownership_parent()) {
        const Chord *main_chord = to_chord(c1->ownership_parent());
        if (main_chord->stem() && main_chord->up() != up) {
            return true;
        }
    }
    const track_idx_t track = c1->track();
    for (const Segment *seg = c1->segment(); seg && seg->tick() <= c2->tick(); seg = seg->next1(SegmentType::CHORD_REST)) {
        if ((c1->is_grace() || c2->is_grace_before()) && seg->tick() == c2->tick()) {
            // if slur ends at a grace-note-before, we don't need to look at the main note
            return false;
        }
        const EngravingItem *e = seg->effective_element(track);
        if (!e || !e->is_chord()) {
            continue;
        }
        const Chord *c = to_chord(e);
        const Measure *m = c->measure();
        const System *c1_sys = c1->measure()->system();
        const System *c_sys = m->system();
        if (!c->staff()->is_drum_staff(c->tick()) && c1_sys && c_sys && c1_sys != c_sys) {
            // This chord is on a different system and may not have been laid out yet
            for (const Note *note : c->notes()) {
                note->update_layout_line(ctx.mut_layout_data()); // because chord direction is based on note lines
            }
            ChordLayout::compute_up(c, ctx);
        }

        if (c->up() != up) {
            return true;
        }
    }
    return false;
}

bool SlurTieLayout::should_hide_slur_segment(const Slur *slur) {
    if (slur->is_hammer_on_pull_off()) {
        return false;
    }

    const StaffType *st_type = slur->staff_type();
    if (st_type && st_type->is_hidden_element_on_tab(Sid::SLUR_SHOW_TAB_COMMON, Sid::SLUR_SHOW_TAB_SIMPLE)) {
        return true;
    }

    return false;
}

void SlurTieLayout::add_line_attach_points(const Tie *tie, const SlurTieSegmentData &segment, LayoutDataStore &store) {
    const Note *start_note = tie->start_note();
    const Note *end_note = tie->end_note();

    const bool single_or_begin =
        segment.spanner_segment_type == SpannerSegmentType::SINGLE || segment.spanner_segment_type == SpannerSegmentType::BEGIN;

    const bool single_or_end =
        segment.spanner_segment_type == SpannerSegmentType::SINGLE || segment.spanner_segment_type == SpannerSegmentType::END;

    if (start_note && single_or_begin) {
        start_note->add_start_line_attach_point(segment.ups(Grip::START).pos(), tie, store);
    }
    if (end_note && single_or_end) {
        end_note->add_end_line_attach_point(segment.ups(Grip::END).pos(), tie, store);
    }
}

void SlurTieLayout::add_partial_tie_line_attach_points(const PartialTie *tie, const SlurTieSegmentData &segment, LayoutDataStore &store) {
    const Note *note = tie ? tie->note() : nullptr;
    if (!note) {
        return;
    }

    if (tie->is_outgoing()) {
        note->add_start_line_attach_point(segment.ups(Grip::START).pos(), tie, store);
    } else {
        note->add_end_line_attach_point(segment.ups(Grip::END).pos(), tie, store);
    }
}

void SlurTieLayout::calculate_direction(const Tie *item, const LayoutContext &ctx) {
    LayoutDataStore &store = ctx.mut_layout_data();
    if (!item->start_note() && !item->end_note()) {
        return;
    }
    const bool tie_has_both_notes = item->start_note() && item->end_note();

    const Note *primary_note = item->start_note() ? item->start_note() : item->end_note();
    const Chord *primary_chord = primary_note->chord();
    const Measure *primary_measure = primary_chord->measure();

    const Note *secondary_note = tie_has_both_notes ? item->end_note() : nullptr;
    const Chord *secondary_chord = secondary_note ? secondary_note->chord() : nullptr;
    const Measure *secondary_measure = secondary_chord ? secondary_chord->measure() : nullptr;

    if (item->slur_direction() == DirectionV::AUTO) {
        loia::Vec<const Note *> notes;
        notes.reserve(primary_chord->notes().size());
        for (const Note *note : primary_chord->notes()) {
            notes.push_back(note);
        }
        loia::usize n = notes.size();
        const StaffType *st = item->staff()->staff_type(primary_note ? primary_note->tick() : Fraction(0, 1));
        bool simple_exception = st && st->is_simple_tab_staff();
        // if there are multiple voices, the tie direction goes on stem side
        if (item->staff()->is_jianpu_staff(primary_note ? primary_note->tick() : Fraction(0, 1))) {
            item->set_up(true, store);
        } else if (primary_measure->rendered().has_voices(primary_chord->staff_idx(), primary_chord->tick(),
                                                          primary_chord->actual_ticks())) {
            item->set_up(simple_exception ? is_up_voice(primary_chord->voice()) : primary_chord->up(), store);
        } else if (tie_has_both_notes && secondary_measure->rendered().has_voices(secondary_chord->staff_idx(), secondary_chord->tick(),
                                                                                  secondary_chord->actual_ticks())) {
            item->set_up(simple_exception ? is_up_voice(secondary_chord->voice()) : secondary_chord->up_or_default(), store);
        } else if (n == 1) {
            if (tie_has_both_notes && primary_chord->up_or_default() != secondary_chord->up_or_default()) {
                item->set_up(true, store);
            } else {
                item->set_up(!primary_chord->up_or_default(), store);
            }
        } else {
            const Note *pivot_point = nullptr;
            bool multiple_pivots = false;
            for (loia::usize i = 0; i < n - 1; ++i) {
                if (!notes[i]->tie_for()) {
                    continue;
                }
                for (loia::usize j = i + 1; j < n; ++j) {
                    if (!notes[j]->tie_for()) {
                        continue;
                    }
                    int note_diff = compare_notes_pos(notes[i], notes[j]);
                    if (!multiple_pivots && loia::abs(note_diff) <= 1) {
                        if (pivot_point) {
                            multiple_pivots = true;
                            pivot_point = nullptr;
                        } else {
                            pivot_point = note_diff < 0 ? notes[i] : notes[j];
                        }
                    }
                }
            }
            if (!pivot_point) {
                int notes_above = 0, ties_above = 0;
                int notes_below = 0, ties_below = 0;
                int unison_ties = 0;
                for (loia::usize i = 0; i < n; ++i) {
                    if (notes[i] == primary_note) {
                        continue;
                    }
                    int note_diff = compare_notes_pos(primary_note, notes[i]);
                    if (note_diff == 0) {
                        if (notes[i]->tie_for()) {
                            unison_ties++;
                        }
                    }
                    if (note_diff < 0) {
                        notes_above++;
                        if (notes[i]->tie_for()) {
                            ties_above++;
                        }
                    }
                    if (note_diff > 0) {
                        notes_below++;
                        if (notes[i]->tie_for()) {
                            ties_below++;
                        }
                    }
                }

                if (ties_above == 0 && ties_below == 0 && unison_ties == 0) {
                    if (notes_above == notes_below) {
                        item->set_up(!primary_chord->up_or_default(), store);
                    } else {
                        item->set_up(notes_above < notes_below, store);
                    }
                } else if (ties_above == ties_below) {
                    item->set_up(!primary_chord->up_or_default(), store);
                } else {
                    item->set_up(ties_above < ties_below, store);
                }
            } else if (pivot_point == primary_note) {
                item->set_up(false, store);
            } else {
                int note_diff = compare_notes_pos(primary_note, pivot_point);
                item->set_up(note_diff >= 0, store);
            }
        }
    } else {
        item->set_up(item->slur_direction() == DirectionV::UP ? true : false, store);
    }
}

void SlurTieLayout::calculate_is_inside(const Tie *item, LayoutDataStore &store) {
    if (item->tie_placement() != TiePlacement::AUTO) {
        item->set_is_inside(item->tie_placement() == TiePlacement::INSIDE, store);
        return;
    }

    const Note *start_n = item->start_note();
    const Chord *start_chord = start_n ? start_n->chord() : nullptr;
    const Note *end_n = item->end_note();
    const Chord *end_chord = end_n ? end_n->chord() : nullptr;

    if (!start_chord && !end_chord) {
        item->set_is_inside(false, store);
        return;
    }

    const bool start_is_single_note = start_chord ? start_chord->notes().size() <= 1 : false;
    const bool end_is_single_note = end_chord ? end_chord->notes().size() <= 1 : false;

    const bool should_place_inside =
        start_chord && end_chord ? start_is_single_note && end_is_single_note : start_is_single_note || end_is_single_note;

    if (should_place_inside) {
        item->set_is_inside(item->style().style_v(Sid::TIE_PLACEMENT_SINGLE_NOTE).value<TiePlacement>() == TiePlacement::INSIDE, store);
    } else {
        item->set_is_inside(item->style().style_v(Sid::TIE_PLACEMENT_CHORD).value<TiePlacement>() == TiePlacement::INSIDE, store);
    }
}

void SlurTieLayout::layout_segment(const Slur *slur, SlurTieSegmentData &seg, const PointF &p1, const PointF &p2,
                                   const LayoutContext *ctx) {
    if (should_hide_slur_segment(slur)) {
        seg.skip_draw = true;
        return;
    }

    seg.skip_draw = false;
    seg.pos = PointF(0.0, slur->staff_offset_y());
    seg.ups(Grip::START).p = p1;
    seg.ups(Grip::END).p = p2;
    seg.extra_height = 0.0;

    compute_bezier(slur, seg, PointF(), ctx);
}

void SlurTieLayout::compute_mid_thickness(const EngravingItem *owner, bool is_slur, SlurStyleType style_type, double scaling_factor,
                                          SlurTieSegmentData &slur_tie_seg, double slur_tie_length_in_sp) {
    const Staff *staff = owner->score() ? owner->score()->staff(slur_tie_seg.v_staff_idx()) : nullptr;
    const double mag = staff ? staff->staff_mag(owner->tick()) : 1.0;

    const double dotted_width = owner->style().style_absolute(is_slur ? Sid::SLUR_DOTTED_WIDTH : Sid::TIE_DOTTED_WIDTH);
    if (style_type != SlurStyleType::SOLID) {
        slur_tie_seg.mid_thickness = 0.5 * dotted_width * mag * scaling_factor;
        return;
    }

    const double end_width = owner->style().style_absolute(is_slur ? Sid::SLUR_END_WIDTH : Sid::TIE_END_WIDTH);
    const double mid_width = owner->style().style_absolute(is_slur ? Sid::SLUR_MID_WIDTH : Sid::TIE_MID_WIDTH);
    const double min_tie_length = mag * owner->style().style_s(Sid::MIN_TIE_LENGTH).val();
    const double short_tie_limit = mag * 4.0;
    const double min_tie_thickness = mag * (0.15 * owner->spatium() - end_width);
    const double normal_thickness = mag * (mid_width - end_width);

    bool invalid = engrave::base::real_is_equal_or_more(min_tie_length, short_tie_limit);

    double final_thickness;
    if (slur_tie_length_in_sp > short_tie_limit || invalid) {
        final_thickness = normal_thickness;
    } else {
        const double A = 1 / (short_tie_limit - min_tie_length);
        const double B = normal_thickness - min_tie_thickness;
        const double C = short_tie_limit * min_tie_thickness - min_tie_length * normal_thickness;
        final_thickness = A * (B * slur_tie_length_in_sp + C);
    }

    final_thickness = loia::min(final_thickness, normal_thickness * scaling_factor);

    slur_tie_seg.mid_thickness = final_thickness;
}

void SlurTieLayout::fill_shape(const EngravingItem *owner, ElementType seg_type, SlurStyleType style_type, SlurTieSegmentData &slur_tie_seg,
                               double slur_tie_length_in_sp) {
    Shape shape(Shape::Type::COMPOSITE);
    PointF start_point = slur_tie_seg.ups(Grip::START).pos();

    double mid_thickness = 2 * slur_tie_seg.mid_thickness;
    int nb_shapes = loia::round(5.0 * slur_tie_length_in_sp);
    nb_shapes = loia::max(nb_shapes, 20);
    nb_shapes = loia::min(nb_shapes, 50);
    const CubicBezier b(start_point, slur_tie_seg.ups(Grip::BEZIER1).pos(), slur_tie_seg.ups(Grip::BEZIER2).pos(),
                        slur_tie_seg.ups(Grip::END).pos());
    for (int i = 1; i <= nb_shapes; i++) {
        double percent = loia::pow(loia::sin(0.5 * loia::kPi * (double(i) / double(nb_shapes))), 2);
        const PointF point = b.point_at_percent(percent);
        RectF re = RectF(start_point, point).normalized();
        double approx_thickness_at_percent = mid_thickness;
        if (style_type == SlurStyleType::SOLID) {
            approx_thickness_at_percent *= (1 - 2 * loia::abs(0.5 - percent));
        }
        if (re.height() < approx_thickness_at_percent) {
            double adjust = (approx_thickness_at_percent - re.height()) * .5;
            re.adjust(0.0, -adjust, 0.0, adjust);
        }
        shape.add(re, owner, seg_type, false, slur_tie_seg.visible);
        start_point = point;
    }

    slur_tie_seg.shape = shape;
}
