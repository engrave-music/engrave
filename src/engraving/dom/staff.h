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
#include <loia/btree.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "cleflist.h"
#include "draw/types/color.h"
#include "engravingitem.h"
#include "groups.h"
#include "keylist.h"
#include "mscore.h"
#include "stafftypelist.h"

namespace mu::engraving {
struct BracketItem;
struct Clef;
struct Factory;
struct InstrumentTemplate;
struct KeyList;
struct Note;
struct Part;
struct Score;
struct StaffType;
struct TimeSig;

enum class Key : signed char;

///    Global staff data not directly related to drawing.

struct Staff final : EngravingItem {

public:
    ~Staff();

    inline void clear_dom_links_for_rollback() noexcept {
        part_ = {};
        timesigs_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    void init(const InstrumentTemplate *, const StaffType *staff_type, staff_idx_t template_staff_idx);
    void init_from_staff_type(const StaffType *staff_type);
    void init(const Staff *);

    const ID &id() const;
    void set_id(const ID &id);

    bool is_top() const;
    loia::String part_name() const;
    staff_idx_t rstaff() const;
    staff_idx_t idx() const;

    Part *part() const;

    inline PartId part_id() const noexcept { return part_; }

    void set_part(Part *p);

    Part *origin_part(const Fraction &tick) const;

    inline ClefList &clef_list() { return clefs_; }

    ClefTypeList clef_type(const Fraction &) const;
    ClefTypeList rendered_clef_type(const Fraction &) const;
    ClefType rendered_clef(const Fraction &) const;
    TimeSig *rendered_time_sig(const Fraction &) const;
    KeySigEvent rendered_key_sig_event(const Fraction &) const;

    inline Key rendered_key(const Fraction &tick) const { return rendered_key_sig_event(tick).key(); }

    Fraction rendered_time_stretch(const Fraction &) const;

    inline ClefTypeList default_clef_type() const { return default_clef_type_; }

    inline void set_default_clef_type(const ClefTypeList &l) { default_clef_type_ = l; }

    ClefType clef(const Fraction &) const;
    Fraction next_clef_tick(const Fraction &) const;
    Fraction current_clef_tick(const Fraction &) const;

    void set_clef(Clef *);
    void remove_clef(const Clef *);

    void add_time_sig(TimeSig *);
    void remove_time_sig(TimeSig *);
    void clear_time_sig();
    Fraction time_stretch(const Fraction &) const;
    TimeSig *time_sig(const Fraction &) const;
    TimeSig *next_time_sig(const Fraction &) const;
    Fraction current_time_sig_tick(const Fraction &) const;

    inline const loia::BTreeMap<int, TimeSigId> &time_sig_ids() const noexcept { return timesigs_; }

    const Groups &group(const Fraction &) const;

    Interval transpose(const Fraction &tick) const;

    inline KeyList *key_list() { return &keys_; }

    inline const KeyList *key_list() const { return &keys_; }

    inline Key key(const Fraction &tick) const { return key_sig_event(tick).key(); }

    inline Key concert_key(const Fraction &tick) const { return key_sig_event(tick).concert_key(); }

    KeySigEvent key_sig_event(const Fraction &) const;
    Fraction next_key_tick(const Fraction &) const;
    Fraction current_key_tick(const Fraction &) const;
    KeySigEvent prev_key(const Fraction &) const;
    void set_key(const Fraction &, KeySigEvent);
    void remove_key(const Fraction &);

    bool show() const;
    bool layout_show() const;
    bool stemless(const Fraction &) const;

    inline bool cutaway() const { return cutaway_; }

    inline void set_cutaway(bool val) { cutaway_ = val; }

    inline bool show_if_entire_system_empty() const { return show_if_entire_system_empty_; }

    inline void set_show_if_entire_system_empty(bool val) { show_if_entire_system_empty_ = val; }

    inline bool hide_system_bar_line() const { return hide_system_bar_line_; }

    inline void set_hide_system_bar_line(bool val) { hide_system_bar_line_ = val; }

    inline AutoOnOff hide_when_empty() const { return hide_when_empty_; }

    inline void set_hide_when_empty(AutoOnOff v) { hide_when_empty_ = v; }

    inline AutoOnOff merge_matching_rests() const { return merge_matching_rests_; }

    inline void set_merge_matching_rests(AutoOnOff val) { merge_matching_rests_ = val; }

    bool should_merge_matching_rests() const;

    inline bool bar_line_span() const { return bar_line_span_; }

    inline int bar_line_from() const { return bar_line_from_; }

    inline int bar_line_to() const { return bar_line_to_; }

    inline void set_bar_line_span(const bool val) { bar_line_span_ = val; }

    inline void set_bar_line_from(int val) { bar_line_from_ = val; }

    inline void set_bar_line_to(int val) { bar_line_to_ = val; }

    double staff_height() const;
    double staff_height(const Fraction &tick) const;

    int channel(const Fraction &, voice_idx_t voice) const;

    inline void clear_channel_list(voice_idx_t voice) { channel_list_[voice].clear(); }

    inline void insert_into_channel_list(voice_idx_t voice, const Fraction &tick, int channel_id) {
        channel_list_[voice].insert({tick.ticks(), channel_id});
    }

    SwingParameters swing(const Fraction &) const;

    inline void clear_swing_map() { swing_map_.clear(); }

    inline void insert_into_swing_map(const Fraction &tick, SwingParameters sp) { swing_map_.insert({tick.ticks(), sp}); }

    const CapoParams &capo(const Fraction &) const;
    void insert_capo_params(const Fraction &tick, const CapoParams &params, bool ignore_notation_update);
    void remove_capo_params(const Fraction &tick);

    //==== staff type helper function
    const StaffType *staff_type(const Fraction & = Fraction(0, 1)) const;
    const StaffType *const_staff_type(const Fraction &) const;
    const StaffType *staff_type_for_element(const EngravingItem *) const;
    bool is_staff_type_start_from(const Fraction & = Fraction(0, 1)) const;
    void move_staff_type(const Fraction &from, const Fraction &to);
    StaffType *staff_type(const Fraction &);
    StaffType *set_staff_type(const Fraction &, const StaffType &);
    void remove_staff_type(const Fraction &);
    void staff_type_list_changed(const Fraction &);

    loia::Pair<int, int> staff_type_range(const Fraction &) const;

    bool is_pitched_staff(const Fraction &) const;
    bool is_tab_staff(const Fraction &) const;
    bool is_drum_staff(const Fraction &) const;
    bool is_jianpu_staff(const Fraction &) const;

    int lines(const Fraction &) const;
    void set_lines(const Fraction &, int lines);
    double line_distance(const Fraction &) const;

    bool is_lines_invisible(const Fraction &) const;
    void set_is_lines_invisible(const Fraction &, bool val);

    void set_slash_style(const Fraction &, bool val);
    int middle_line(const Fraction &) const;
    int bottom_line(const Fraction &) const;

    double staff_mag(const Fraction &) const;
    double staff_mag(const EngravingItem *element) const;
    double spatium(const Fraction &) const;
    double spatium(const EngravingItem *) const;
    //===========

    int pitch_offset(const Fraction &tick) const;
    void update_ottava();

    loia::Vec<Staff *> staff_list() const;
    Staff *primary_staff() const;
    bool is_primary_staff() const;

    inline Spatium user_dist() const { return user_dist_; }

    inline void set_user_dist(Spatium val) { user_dist_ = val; }

    void set_local_spatium(double old_val, double new_val, Fraction tick);
    bool gen_key_sig();
    bool show_ledger_lines(const Fraction &) const;

    using EngravingItem::color;
    using EngravingItem::set_color;
    Color color(const Fraction &) const;
    void set_color(const Fraction &, const Color &val);
    void insert_time(const Fraction &, const Fraction &len);

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool playback_voice(int voice) const;
    void set_playback_voice(int voice, bool val);

    const loia::Array<bool, voices> &visibility_voices() const;
    bool is_voice_visible(voice_idx_t voice) const;
    bool can_disable_voice() const;

    bool reflect_transposition_in_linked_tab() const;
    void set_reflect_transposition_in_linked_tab(bool reflect);

#ifndef NDEBUG
    void dump_clefs(const char *title) const;
    void dump_keys(const char *title) const;
    void dump_time_sigs(const char *) const;
#else
    inline void dump_clefs(const char *) const {}

    inline void dump_keys(const char *) const {}

    inline void dump_time_sigs(const char *) const {}
#endif

    using EngravingItem::trigger_layout;
    void trigger_layout_impl() const;
    void trigger_layout(const Fraction &tick);

    Staff *find_linked_in_score_impl(const Score *score) const;

    inline Staff *find_linked_in_score(const Score *score) const { return find_linked_in_score_impl(score); }

    track_idx_t get_linked_track_in_staff(const Staff *linked_staff, const track_idx_t strack) const;
    bool track_has_links_in_voice_zero(track_idx_t track);

    bool should_show_measure_numbers() const;

    bool is_last_of_score() const;
    bool is_system_object_staff() const;
    bool has_system_objects_below_bottom_staff() const;

    loia::String individual_staff_name_long(const Fraction &tick) const;
    loia::String individual_staff_name_short(const Fraction &tick) const;

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Staff(Part *parent);
    Staff(const Staff &staff);

    double staff_mag(const StaffType *) const;

    friend struct Excerpt;
    void set_voice_visible(voice_idx_t voice, bool visible);
    void update_visibility_voices(const Staff *master_staff, const TracksMap &tracks);

    ID id_ = ::mu::engraving::invalid_id;
    PartId part_{};

    ClefList clefs_;
    ClefTypeList default_clef_type_;

    KeyList keys_;
    loia::BTreeMap<int, TimeSigId> timesigs_;

    bool bar_line_span_ = false; // true - span barline to next staff
    int bar_line_from_ = 0;      // line of start staff to draw the barline from (0 = staff top line, ...)
    int bar_line_to_ = 0;        // line of end staff to draw the bar line to (0= staff bottom line, ...)

    bool cutaway_ = false;
    bool show_if_entire_system_empty_ = false;         // show this staff if system is empty and hideEmptyStaves is true
    bool hide_system_bar_line_ = false;                // no system barline if not preceded by staff with barline
    AutoOnOff merge_matching_rests_ = AutoOnOff::AUTO; // merge matching rests in multiple voices
    AutoOnOff hide_when_empty_ = AutoOnOff::AUTO;      // hide empty staves

    Color color_;
    Spatium user_dist_{0.0_sp}; ///< user edited extra distance

    StaffTypeList staff_type_list_;

    loia::BTreeMap<int, int> channel_list_[::mu::engraving::voices];
    loia::BTreeMap<int, SwingParameters> swing_map_;
    loia::BTreeMap<int, CapoParams> capo_map_;
    loia::BTreeMap<int, int> pitch_offset_map_;
    bool playback_voice_[::mu::engraving::voices]{true, true, true, true};
    loia::Array<bool, ::mu::engraving::voices> visibility_voices_{true, true, true, true};

    bool reflect_transposition_in_linked_tab_ = true;

    AutoOnOff show_measure_numbers_ = AutoOnOff::AUTO;
};

inline Staff *to_staff(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff());
    return static_cast<Staff *>(e);
}

inline const Staff *to_staff(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff());
    return static_cast<const Staff *>(e);
}
} // namespace mu::engraving
