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
#pragma once

#include <loia/array.h>
#include <loia/fn.h>

#include "articulation.h"

namespace mu::engraving {
struct AccidentalState;

struct Ornament final : Articulation {
private:
    DECLARE_CLASSOF(ElementType::ORNAMENT)

public:
    Ornament(DummyParentOr<ChordRest> parent);

    Ornament(const Ornament &o);
    ~Ornament();

    inline void clear_dom_links_for_rollback() noexcept {
        cue_note_chord_ = {};
        notes_above_and_below_ = {};
        accidentals_above_and_below_ = {};
        trill_old_compat_accidental_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    static SymId from_trill_type(TrillType trill_type);

    PropertyValue get_property_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    bool has_interval_above() const;
    bool has_interval_below() const;
    bool has_full_interval_choice() const;
    bool show_cue_note();

    void compute_notes_above_and_below(AccidentalState *acc_state);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void remove_impl(EngravingItem *e);

    inline Chord *cue_note_chord() const noexcept { return resolve_dom_handle(score_, cue_note_chord_); }

    inline ChordId cue_note_chord_id() const noexcept { return cue_note_chord_; }

    void set_cue_note_chord(Chord *c);

    void set_note_above(Note *n);

    inline DomHandleRange<Accidental> accidentals_above_and_below() const noexcept {
        return DomHandleRange<Accidental>(
            score(), loia::Span<const AccidentalId>(accidentals_above_and_below_.data(), accidentals_above_and_below_.size()));
    }

    inline Accidental *accidental_above() const noexcept { return resolve_dom_handle(score_, accidentals_above_and_below_[0]); }

    inline Accidental *accidental_below() const noexcept { return resolve_dom_handle(score_, accidentals_above_and_below_[1]); }

    void set_accidental_above(Accidental *a);

    void set_accidental_below(Accidental *a);

    void set_trill_old_compat_accidental(Accidental *a);

    inline Note *note_above() const noexcept { return resolve_dom_handle(score_, notes_above_and_below_[0]); }

    inline Note *note_below() const noexcept { return resolve_dom_handle(score_, notes_above_and_below_[1]); }

    void set_track_impl(track_idx_t val);

    inline void set_show_cue_note(AutoOnOff show) { show_cue_note_ = show; }

private:
    void update_accidentals_above_and_below();
    void update_cue_note();
    void map_old_trill_accidental(Note *note, const Note *main_note);
    void manage_accidental_visibility_rules(Note *note);

private:
    M_PROPERTY(OrnamentInterval, interval_above, set_interval_above)
    M_PROPERTY(OrnamentInterval, interval_below, set_interval_below)
    M_PROPERTY(OrnamentShowAccidental, show_accidental, set_show_accidental)
    M_PROPERTY(bool, start_on_upper_note, set_start_on_upper_note)

    loia::Array<NoteId, 2> notes_above_and_below_{}; // [0] = above, [1] = below

    loia::Array<AccidentalId, 2> accidentals_above_and_below_{}; // [0] = above, [1] = below

    ChordId cue_note_chord_{};
    AutoOnOff show_cue_note_ = AutoOnOff::AUTO;

    AccidentalId trill_old_compat_accidental_{}; // used temporarily to map old (i.e. pre-4.1) trill accidentals
};

inline Ornament *to_ornament(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ornament());
    return static_cast<Ornament *>(e);
}

inline const Ornament *to_ornament(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_ornament());
    return static_cast<const Ornament *>(e);
}
} // namespace mu::engraving
