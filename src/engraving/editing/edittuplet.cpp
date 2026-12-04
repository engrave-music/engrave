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

#include <loia/vec.h>

#include "../dom/chord.h"
#include "../dom/factory.h"
#include "../dom/measure.h"
#include "../dom/note.h"
#include "../dom/rest.h"
#include "../dom/score.h"
#include "../dom/staff.h"
#include "../dom/tuplet.h"
#include "../dom/utils.h"
#include "engraving/dom/dummyparent.h"

namespace mu::engraving {

Tuplet *Score::add_tuplet(ChordRest *destination_chord_rest, Fraction ratio, TupletNumberType number_type, TupletBracketType bracket_type) {
    if (destination_chord_rest->duration_type() < TDuration(DurationType::V_512TH) &&
        destination_chord_rest->duration_type() != TDuration(DurationType::V_MEASURE)) {
        return nullptr;
    }

    Measure *measure = destination_chord_rest->measure();
    if (measure && measure->is_mm_rest()) {
        return nullptr;
    }

    Fraction f(destination_chord_rest->ticks());

    f.reduce(); //measure duration might not be reduced

    Fraction ratio_value;
    ratio_value.set_numerator(ratio.numerator() != -1 ? ratio.numerator() : f.numerator());
    ratio_value.set_denominator(ratio.denominator() != -1 ? ratio.denominator() : f.numerator());

    Fraction fr = f * Fraction(1, ratio_value.denominator());
    if (!TDuration::is_valid(fr)) {
        return nullptr;
    }

    return add_tuplet(destination_chord_rest, ratio_value, TDuration(fr), number_type, bracket_type);
}

//    Whether addTuplet() can create a tuplet with this ratio
//    and base length at chordRest

bool Score::can_add_tuplet(const ChordRest *chord_rest, const Fraction &ratio, const TDuration &base_len) const {
    if (!chord_rest || !base_len.is_valid() || base_len.is_measure() || ratio.numerator() <= 0 || ratio.denominator() <= 0) {
        return false;
    }

    const Measure *measure = chord_rest->measure();
    if (!measure || measure->is_mm_rest() || chord_rest->is_grace()) {
        return false;
    }

    // changeCRlen() can't change the length of a measure repeat
    const Fraction ticks = base_len.fraction() * ratio.denominator();
    if (chord_rest->is_measure_repeat() && ticks != chord_rest->ticks()) {
        return false;
    }

    // the tuplet must not cross a barline or the end of a parent tuplet
    Tuplet *parent = chord_rest->tuplet();
    const Fraction time_stretch = chord_rest->staff()->time_stretch(chord_rest->tick());
    const Fraction end = chord_rest->tick() + actual_ticks(ticks, parent, time_stretch);
    const Fraction limit = parent ? parent->tick() + parent->actual_ticks() : measure->end_tick();

    return end <= limit;
}

//    Create a tuplet of ratio.denominator() * baseLen, starting
//    at destinationChordRest and replacing everything in that
//    time in its track. The tuplet can be longer or shorter than
//    destinationChordRest, but must not cross a barline or the end
//    of a parent tuplet.

Tuplet *Score::add_tuplet(ChordRest *destination_chord_rest, const Fraction &ratio, const TDuration &base_len, TupletNumberType number_type,
                          TupletBracketType bracket_type) {
    if (!can_add_tuplet(destination_chord_rest, ratio, base_len)) {
        return nullptr;
    }

    Measure *measure = destination_chord_rest->measure();
    Tuplet *ot = destination_chord_rest->tuplet();
    const Fraction f = base_len.fraction() * ratio.denominator();

    // Shorten a longer chord/rest first, so that the remainder is filled with rests. Shorten it to
    // the base length, since changeCRlen() only shortens correctly to a single note value
    if (destination_chord_rest->ticks() > f) {
        change_c_rlen(destination_chord_rest, base_len.fraction());
    }

    // Clear the rest of the time the tuplet will take
    if (destination_chord_rest->ticks() < f) {
        make_gap(destination_chord_rest->segment(), destination_chord_rest->track(), f, ot, /*keepChord*/ true);
    }

    Tuplet *tuplet = Factory::create_tuplet(measure);
    tuplet->set_ratio(ratio);

    tuplet->set_number_type(number_type);
    if (tuplet->number_type() == TupletNumberType(tuplet->style().style_i(Sid::TUPLET_NUMBER_TYPE))) {
        tuplet->set_property_flags(Pid::NUMBER_TYPE, PropertyFlags::STYLED);
    } else {
        tuplet->set_property_flags(Pid::NUMBER_TYPE, PropertyFlags::UNSTYLED);
    }

    tuplet->set_bracket_type(bracket_type);
    if (tuplet->bracket_type() == TupletBracketType(tuplet->style().style_i(Sid::TUPLET_BRACKET_TYPE))) {
        tuplet->set_property_flags(Pid::BRACKET_TYPE, PropertyFlags::STYLED);
    } else {
        tuplet->set_property_flags(Pid::BRACKET_TYPE, PropertyFlags::UNSTYLED);
    }

    tuplet->set_ticks(f);
    tuplet->set_base_len(base_len);

    tuplet->set_track(destination_chord_rest->track());
    tuplet->set_tick(destination_chord_rest->tick());

    if (ot) {
        tuplet->set_tuplet(ot);
    }

    cmd_create_tuplet(destination_chord_rest, tuplet);

    return tuplet;
}

//    replace cr with tuplet

void Score::cmd_create_tuplet(ChordRest *ocr, Tuplet *tuplet) {
    track_idx_t track = ocr->track();
    Measure *measure = ocr->measure();
    Fraction tick = ocr->tick();
    Fraction an = (tuplet->ticks() * tuplet->ratio()) / tuplet->base_len().fraction();
    if (!an.denominator()) {
        return;
    }

    if (ocr->tuplet()) {
        tuplet->set_tuplet(ocr->tuplet());
    }
    // A tuplet is not attached to a segment: it hangs off the chord rests added below, so the
    // undo stack has to own it, as RemoveElement does for a tuplet when the last of its elements
    // goes. The command comes first, so that an undo drops it only after the chord rests that
    // reference it are gone.
    do_undo_add_element(tuplet);
    remove_chord_rest(ocr, false);

    ChordRest *cr;
    if (ocr->is_chord()) {
        cr = Factory::create_chord(this->dummy());
        to_chord(cr)->set_stem_direction(to_chord(ocr)->stem_direction());
        for (Note *old_note : to_chord(ocr)->notes()) {
            Note *note = Factory::create_note(to_chord(cr));
            note->set_pitch(old_note->pitch());
            note->set_tpc1(old_note->tpc1());
            note->set_tpc2(old_note->tpc2());
            cr->add(note);
        }
    } else {
        cr = Factory::create_rest(this->dummy());
    }

    int actual_notes = an.numerator() / an.denominator();

    tuplet->set_track(track);
    cr->set_tuplet(tuplet);
    cr->set_track(track);
    cr->set_duration_type(tuplet->base_len());
    cr->set_ticks(tuplet->base_len().fraction());

    undo_add_cr(cr, measure, tick);

    Fraction ticks = cr->actual_ticks();

    for (int i = 0; i < (actual_notes - 1); ++i) {
        tick += ticks;
        Rest *rest = Factory::create_rest(this->dummy());
        rest->set_tuplet(tuplet);
        rest->set_track(track);
        rest->set_duration_type(tuplet->base_len());
        rest->set_ticks(tuplet->base_len().fraction());
        undo_add_cr(rest, measure, tick);
    }
}

//    remove tuplet and replace with rest

void Score::cmd_delete_tuplet(Tuplet *tuplet, bool replace_with_rest) {
    loia::Vec<DurationElement *> elements = tuplet->elements();
    for (DurationElement *de : elements) {
        if (de->is_chord_rest()) {
            remove_chord_rest(to_chord_rest(de), true);
        } else {
            assert(de->is_tuplet());
            cmd_delete_tuplet(to_tuplet(de), false);
        }
    }
    if (replace_with_rest) {
        set_rest(tuplet->tick(), tuplet->track(), tuplet->ticks(), true, tuplet->tuplet());
    }
}

} // namespace mu::engraving
