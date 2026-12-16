module;
#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_hammeronpulloff;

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
import :slurs;
import :page_layout;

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

namespace engrave::score {
HammerOnPullOff::HammerOnPullOff(DummyParentOr<EngravingItem> parent) : Slur(parent, ElementType::HAMMER_ON_PULL_OFF) {}

HammerOnPullOff::HammerOnPullOff(const HammerOnPullOff &other) : Slur(ElementType::HAMMER_ON_PULL_OFF, other) {}

void HammerOnPullOff::update_hopo_text(SlurTieSegmentData &seg) const {
    Chord *start_chord = nullptr;
    if (seg.is_single_begin_type()) {
        EngravingItem *start_el = start_element();
        start_chord = start_el && start_el->is_chord() ? to_chord(start_el) : nullptr;
    } else if (seg.system) {
        ChordRest *first_cr = seg.system->first_chord_rest(seg.track);
        start_chord = first_cr && first_cr->is_chord() ? to_chord(first_cr) : nullptr;
    }

    Chord *end_chord = nullptr;
    if (seg.is_single_end_type()) {
        EngravingItem *end_el = end_element();
        end_chord = end_el && end_el->is_chord() ? to_chord(end_el) : nullptr;
    } else if (seg.system) {
        // If the segment doesn't end in this system, the endChord is the first chord of next system
        ChordRest *last_cr = seg.system->last_chord_rest(seg.track);
        if (last_cr) {
            last_cr = to_chord_rest(last_cr->segment()->next1_with_elems_on_track(seg.track)->element(seg.track));
        }
        end_chord = last_cr && last_cr->is_chord() ? to_chord(last_cr) : nullptr;
    }

    if (!start_chord || !end_chord) {
        seg.hopo_texts.clear();
        return;
    }

    loia::Vec<HopoTextRegion> regions = compute_hopo_text_regions(start_chord, end_chord);
    seg.hopo_texts.clear();
    seg.hopo_texts.reserve(regions.size());

    const bool upper = style().style_b(Sid::HOPO_UPPER_CASE);
    for (const HopoTextRegion &cur_region : regions) {
        HopoTextData &ht = seg.hopo_texts.emplace_back();
        ht.start_chord = cur_region.start_chord;
        ht.end_chord = cur_region.end_chord;
        ht.is_valid = cur_region.is_valid;
        ht.is_hammer_on = cur_region.is_hammer_on;
        ht.text.element_type = ElementType::HAMMER_ON_PULL_OFF_TEXT;
        ht.text.text_style_type = TextStyleType::HAMMER_ON_PULL_OFF;
        ht.text.placement = PlacementV::ABOVE;
        ht.text.track = seg.track;
        ht.text.content = StyledText(upper ? (cur_region.is_hammer_on ? "H" : "P") : (cur_region.is_hammer_on ? "h" : "p"));
    }
}

loia::Vec<HammerOnPullOff::HopoTextRegion> HammerOnPullOff::compute_hopo_text_regions(Chord *start_chord, Chord *end_chord) const {
    loia::Vec<HopoTextRegion> result;
    const StaffType *st = staff_type();
    bool is_tab_staff = st && st->is_tab_staff();
    if ((is_tab_staff && !style().style_b(Sid::HOPO_SHOW_ON_TAB_STAVES)) ||
        (!is_tab_staff && !style().style_b(Sid::HOPO_SHOW_ON_STANDARD_STAVES))) {
        return result;
    }

    for (Chord *cur_chord = start_chord; cur_chord != end_chord;) {
        IF_ASSERT_FAILED(cur_chord->tick() <= end_chord->tick()) { break; }

        Chord *next_chord = cur_chord->next();
        if (!next_chord) {
            break;
        }

        Note *cur_note = nullptr;
        Note *next_note = nullptr;
        resolve_start_end_notes(&cur_note, &next_note, cur_chord, next_chord, is_tab_staff);

        bool is_valid = is_tab_staff ? next_note->string() == cur_note->string() : next_note->pitch() != cur_note->pitch();
        bool is_hammer_on = is_tab_staff ? next_note->fret() > cur_note->fret() : next_note->pitch() > cur_note->pitch();

        bool start_new_region = result.empty() || style().style_b(Sid::HOPO_SHOW_ALL) || result.back().is_hammer_on != is_hammer_on;

        if (start_new_region) {
            HopoTextRegion region;
            region.start_chord = cur_chord;
            region.end_chord = next_chord;
            region.is_valid = is_valid;
            region.is_hammer_on = is_hammer_on;
            result.push_back(region);
        } else {
            HopoTextRegion &cur_region = result.back();
            cur_region.end_chord = next_chord;
            cur_region.is_valid = cur_region.is_valid && is_valid;
        }

        cur_chord = next_chord;
    }

    return result;
}

void HammerOnPullOff::resolve_start_end_notes(Note **start_note, Note **end_note, Chord *start_chord, Chord *end_chord,
                                              bool is_tab_staff) const {
    const auto start_notes = start_chord->notes();
    const auto end_notes = end_chord->notes();
    int start_notes_size = static_cast<int>(start_notes.size());
    int end_notes_size = static_cast<int>(end_notes.size());
    int larger_note_count = start_notes_size > end_notes_size ? start_notes_size : end_notes_size;

    for (int i = larger_note_count - 1; i >= 0; --i) {
        int start_note_idx = loia::min(i, start_notes_size - 1);
        int end_note_idx = loia::min(i, end_notes_size - 1);
        Note *s_note = start_notes[start_note_idx];
        Note *e_note = end_notes[end_note_idx];
        if (s_note->tie_for() && s_note->tie_for() == e_note->tie_back()) {
            continue;
        }

        bool usable_pair = s_note->pitch() != e_note->pitch();
        if (is_tab_staff) {
            usable_pair &= s_note->string() == e_note->string();
        }

        if (usable_pair) {
            *start_note = s_note;
            *end_note = e_note;
            return;
        }
    }

    *start_note = start_chord->up_note();
    *end_note = end_chord->up_note();
}
} // namespace engrave::score
