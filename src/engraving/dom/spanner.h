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

#include <loia/fn.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "draw/types/color.h"
#include "elementtypetraits.h"
#include "engravingitem.h"

namespace mu::engraving {
struct Spanner;

constexpr ElementType spanner_segment_type(ElementType spanner_type) noexcept {
    switch (spanner_type) {
        case ElementType::SLUR: return ElementType::SLUR_SEGMENT;
        case ElementType::TIE: return ElementType::TIE_SEGMENT;
        case ElementType::LAISSEZ_VIB: return ElementType::LAISSEZ_VIB_SEGMENT;
        case ElementType::PARTIAL_TIE: return ElementType::PARTIAL_TIE_SEGMENT;
        case ElementType::HAMMER_ON_PULL_OFF: return ElementType::HAMMER_ON_PULL_OFF_SEGMENT;
        case ElementType::TAPPING_HALF_SLUR: return ElementType::TAPPING_HALF_SLUR_SEGMENT;
        case ElementType::LYRICSLINE: return ElementType::LYRICSLINE_SEGMENT;
        case ElementType::PARTIAL_LYRICSLINE: return ElementType::PARTIAL_LYRICSLINE_SEGMENT;
        case ElementType::TRILL: return ElementType::TRILL_SEGMENT;
        case ElementType::GLISSANDO: return ElementType::GLISSANDO_SEGMENT;
        case ElementType::VIBRATO: return ElementType::VIBRATO_SEGMENT;
        case ElementType::GUITAR_BEND: return ElementType::GUITAR_BEND_SEGMENT;
        case ElementType::GUITAR_BEND_HOLD: return ElementType::GUITAR_BEND_HOLD_SEGMENT;
        case ElementType::HAIRPIN: return ElementType::HAIRPIN_SEGMENT;
        case ElementType::LET_RING: return ElementType::LET_RING_SEGMENT;
        case ElementType::GRADUAL_TEMPO_CHANGE: return ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT;
        case ElementType::TEXTLINE: return ElementType::TEXTLINE_SEGMENT;
        case ElementType::OTTAVA: return ElementType::OTTAVA_SEGMENT;
        case ElementType::PALM_MUTE: return ElementType::PALM_MUTE_SEGMENT;
        case ElementType::PICK_SCRAPE: return ElementType::PICK_SCRAPE_SEGMENT;
        case ElementType::WHAMMY_BAR: return ElementType::WHAMMY_BAR_SEGMENT;
        case ElementType::RASGUEADO: return ElementType::RASGUEADO_SEGMENT;
        case ElementType::HARMONIC_MARK: return ElementType::HARMONIC_MARK_SEGMENT;
        case ElementType::PEDAL: return ElementType::PEDAL_SEGMENT;
        case ElementType::VOLTA: return ElementType::VOLTA_SEGMENT;
        case ElementType::NOTELINE: return ElementType::NOTELINE_SEGMENT;
        default: return ElementType::INVALID;
    }
}

Sid spanner_segment_min_distance_sid(ElementType segment_type, bool system_flag) noexcept;

///   Base class for slurs, ties, lines etc.

struct Spanner : EngravingItem {
public:
    AuthoredOverrideTable authored_overrides;

    struct LayoutData : EngravingItem::LayoutData {};
    DECLARE_LAYOUTDATA_METHODS(Spanner)

    enum class Anchor : unsigned char { SEGMENT, MEASURE, CHORDREST, NOTE };

    ~Spanner();

    inline void clear_dom_links_for_rollback() noexcept {
        start_element_ = {};
        end_element_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    double mag_impl() const;

    void set_score_impl(Score *s);

    inline Fraction tick_impl() const { return tick_; }

    inline Fraction tick2() const { return tick_ + ticks_; }

    inline Fraction ticks() const { return ticks_; }

    void set_tick(const Fraction &);
    void set_tick2(const Fraction &);
    void set_ticks(const Fraction &);

    bool is_voice_specific() const;
    track_idx_t track2() const;
    void set_track2(track_idx_t v);
    track_idx_t effective_track2() const;
    bool can_be_cross_staff() const;

    inline bool play_spanner() const { return play_spanner_; }

    inline void set_play_spanner(bool p) { play_spanner_ = p; }

    inline Anchor anchor() const { return static_cast<Anchor>(element_type_traits(type()).spanner_anchor); }

    loia::usize nsegments() const;

    inline bool segments_empty() const { return nsegments() == 0; }

    void erase_spanner_segments();
    void erase_detached_segments();
    void detach_all_segments();
    bool either_end_visible() const;

    void trigger_layout_impl() const;
    void removed_impl();

    inline void scan_elements_impl(loia::FnRef<void(EngravingItem *)>) {}

    bool remove_spanner_back();
    void remove_unmanaged();
    void remove_unmanaged_impl();
    void insert_time_unmanaged(const Fraction &tick, const Fraction &len);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid property_id) const;

    void compute_start_element();
    void compute_start_element_impl();
    void compute_end_element();
    void do_compute_end_element_impl();

    static Note *end_element_from_spanner(Spanner *sp, EngravingItem *new_start);
    static Note *start_element_from_spanner(Spanner *sp, EngravingItem *new_end);
    void set_note_span(Note *start_note, Note *end_note);

    inline EngravingItem *start_element() const noexcept { return resolve_dom_handle(score_, start_element_); }

    inline EngravingItem *end_element() const noexcept { return resolve_dom_handle(score_, end_element_); }

    inline ItemId start_element_id() const noexcept { return start_element_; }

    inline ItemId end_element_id() const noexcept { return end_element_; }

    Measure *start_measure() const;
    Measure *end_measure() const;

    Measure *find_start_measure() const;
    Measure *find_end_measure() const;

    void set_start_element(EngravingItem *e);
    void set_end_element(EngravingItem *e);
    void set_end_element_impl(EngravingItem *e);

    ChordRest *start_cr();
    ChordRest *end_cr();

    Chord *start_chord();
    Chord *end_chord();

    ChordRest *find_start_cr() const;
    ChordRest *find_end_cr() const;

    Chord *find_start_chord() const;
    Chord *find_end_chord() const;

    Segment *start_segment() const;
    Segment *end_segment() const;

    bool element_applies_to_track_impl(const track_idx_t ref_track) const;

    void set_visible_impl(bool f);
    void set_autoplace_impl(bool f);
    void set_color_impl(const Color &col);
    void set_z_impl(int val);

    using EngravingObject::change_property;

    bool is_user_modified_impl() const;

protected:

    Spanner(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    Spanner(const Spanner &);
    Spanner(ElementType type, const Spanner &);

    void do_compute_start_element();
    void do_compute_end_element();

    inline bool is_in_spanner_map() const { return element_type_traits(type()).is_in_spanner_map; }

private:
    void reset_segment_overrides(PropertyGroup group);

    ItemId start_element_{};
    ItemId end_element_{};

    bool play_spanner_ = true;

    Fraction tick_ = Fraction(-1, 1);
    Fraction ticks_ = Fraction(0, 1);
    track_idx_t track2_ = muse::nidx;
};

inline Spanner *to_spanner(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spanner());
    return static_cast<Spanner *>(e);
}

inline const Spanner *to_spanner(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spanner());
    return static_cast<const Spanner *>(e);
}
} // namespace mu::engraving
