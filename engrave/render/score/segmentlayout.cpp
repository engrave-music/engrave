module;
#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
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

using namespace engrave::score::rendering::score;

void SegmentLayout::layout_measure_independent_elements(const Segment &segment, track_idx_t track, const LayoutContext &ctx) {

    if (segment.is_just_type(SegmentType::KEY_SIG)) {
        const KeySig *ks = to_key_sig(segment.effective_element(track));
        if (ks) {
            TLayout::layout_key_sig(ks, ctx.mut_ldata(ks), ctx.conf());
        }
    } else if (segment.is_just_type(SegmentType::CLEF)) {
        const Clef *cl = item_cast<const Clef *>(segment.effective_element(track));
        if (cl) {
            TLayout::layout_clef(cl, ctx.mut_ldata(cl), ctx.conf());
        }
    } else if (segment.is_type(SegmentType::HEADER_CLEF)) {
        const Clef *cl = item_cast<const Clef *>(segment.effective_element(track));
        if (cl) {
            TLayout::layout_clef(cl, ctx.mut_ldata(cl), ctx.conf());
        }
    } else if (segment.is_type(SegmentType::TIME_SIG)) {
        const TimeSig *ts = item_cast<const TimeSig *>(segment.effective_element(track));
        if (ts) {
            TLayout::layout_time_sig(ts, ctx.mut_ldata(ts), ctx);
        }
    } else if (segment.is_type(SegmentType::AMBITUS)) {
        const Ambitus *am = item_cast<const Ambitus *>(segment.effective_element(track));
        if (am) {
            TLayout::layout_ambitus(am, ctx.mut_ldata(am), ctx);
        }
    } else if (segment.is_type(SegmentType::BAR_LINE)) {
        const BarLine *bl = to_bar_line(segment.effective_element(track));
        if (bl) {
            TLayout::layout_bar_line(bl, ctx.mut_ldata(bl), ctx);
        }
    }
}

void SegmentLayout::set_chord_mag(const Staff *staff, const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                                  const LayoutConfiguration &conf) {

    IF_ASSERT_FAILED(segment.is_just_type(SegmentType::CHORD_REST)) { return; }

    const double staff_mag = staff->staff_mag(&segment);
    const double small_note_mag = conf.style_d(Sid::SMALL_NOTE_MAG);
    const double grace_note_mag = conf.style_d(Sid::GRACE_NOTE_MAG);

    for (track_idx_t t = start_track; t < end_track; ++t) {
        const ChordRest *cr = to_chord_rest(segment.effective_element(t));
        if (!cr) {
            continue;
        }

        double m = staff_mag;
        if (cr->is_small()) {
            m *= small_note_mag;
        }

        if (cr->is_chord()) {
            double grace_mag = m * grace_note_mag;
            const Chord *chord = to_chord(cr);
            for (const Chord *c : chord->grace_notes()) {
                conf.mut_ldata(c)->set_mag(grace_mag);
            }
        }
        conf.mut_ldata(cr)->set_mag(m);
    }
}

void SegmentLayout::check_staff_move_validity(const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                                              const LayoutContext &ctx) {

    IF_ASSERT_FAILED(segment.is_just_type(SegmentType::CHORD_REST)) { return; }

    for (track_idx_t t = start_track; t < end_track; ++t) {
        const ChordRest *cr = to_chord_rest(segment.effective_element(t));
        if (cr) {
            // Check if requested cross-staff is possible
            if (cr->authored_staff_move() || cr->stored_staff_move() || (cr->has_layout_data() && cr->ldata()->has_effective_staff_move)) {
                cr->check_staff_move_validity(ctx.mut_layout_data());
            }
        }
    }
}

void SegmentLayout::layout_chord_drumset(const Staff *staff, const Segment &segment, track_idx_t start_track, track_idx_t end_track,
                                         const LayoutConfiguration &conf) {

    IF_ASSERT_FAILED(segment.is_just_type(SegmentType::CHORD_REST)) { return; }

    const Instrument *ins = staff->origin_part(segment.tick())->instrument(segment.tick());
    if (!ins->use_drumset()) {
        return;
    }

    const Drumset *drumset = ins->drumset();
    IF_ASSERT_FAILED(drumset) { return; }

    const StaffType *st = staff->staff_type_for_element(&segment);

    auto layout_drumset = [&conf](const Chord *c, const Drumset *drumset, const StaffType *st, double spatium) {
        for (const Note *note : c->notes()) {
            int pitch = note->pitch();
            if (!drumset->is_valid(pitch)) {
                // LOGD("unmapped drum note %d", pitch);
            } else if (!note->fixed()) {
                // Head and line are normalized by Chord::cmd_update_notes.
                int line = note->line();

                int off = st->step_offset();
                double ld = st->line_distance().val();
                conf.mut_ldata(note)->set_pos_y((line + off * 2.0) * spatium * .5 * ld);
            }
        }
    };

    double spatium = conf.spatium();
    for (track_idx_t t = start_track; t < end_track; ++t) {
        const Chord *chord = item_cast<const Chord *>(segment.effective_element(t), CastMode::MAYBE_BAD); // maybe Rest
        if (!chord) {
            continue;
        }

        for (const Chord *c : chord->grace_notes()) {
            layout_drumset(c, drumset, st, spatium);
        }

        layout_drumset(chord, drumset, st, spatium);
    }
}

void SegmentLayout::compute_chords_up(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx) {
    IF_ASSERT_FAILED(segment.is_just_type(SegmentType::CHORD_REST)) { return; }

    for (track_idx_t t = start_track; t < end_track; ++t) {
        const ChordRest *cr = to_chord_rest(segment.effective_element(t));
        if (!cr) {
            continue;
        }

        if (cr->is_chord()) {
            const Chord *chord = to_chord(cr);

            for (const Chord *c : chord->grace_notes()) {
                ChordLayout::compute_up(c, ctx);
            }

            ChordLayout::compute_up(chord, ctx);
        }
    }
}

void SegmentLayout::layout_chords_stem(const Segment &segment, track_idx_t start_track, track_idx_t end_track, const LayoutContext &ctx) {
    IF_ASSERT_FAILED(segment.is_just_type(SegmentType::CHORD_REST)) { return; }

    for (track_idx_t t = start_track; t < end_track; ++t) {
        const ChordRest *cr = to_chord_rest(segment.effective_element(t));
        if (!cr) {
            continue;
        }

        if (cr->is_chord()) {
            const Chord *chord = to_chord(cr);

            for (const Chord *c : chord->grace_notes()) {
                ChordLayout::layout_stem(c, ctx);
            }

            ChordLayout::layout_stem(chord, ctx);
            // stem direction can change later during beam processing
        }
    }
}
