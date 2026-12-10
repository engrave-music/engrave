/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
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

#include <loia/box.h>
#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../infrastructure/eid.h"
#include "../types/types.h"
#include "dom/authoredoverride.h"
#include "dom/interval.h"
#include "dom/location.h"
#include "dom/ownedptr.h"
#include "engraving/internal/engravingfontsprovider.h"

namespace mu::engraving {
struct Beam;
struct DummyParent;
struct EngravingObject;
struct Measure;
struct MStyle;
struct Score;
struct Spanner;
struct Staff;
struct Tuplet;
} // namespace mu::engraving

namespace mu::engraving::read {
struct ConnectorInfoReader;

struct TextStyleMap {
    loia::String name;
    TextStyleType ss;
};

struct ReadContext {

    ReadContext(Score *score, int format_version, bool input_paste_mode = false);
    ~ReadContext();

    Score *score() const;
    void set_score(Score *score);

    const MStyle &style() const;
    EngravingFontsProvider *engraving_fonts() const;

    inline bool paste_mode() const { return paste_mode_value; }

    bool transaction_snapshot = false;
    loia::HashMap<const EngravingItem *, AuthoredChildKey> child_keys;

    int msc_version() const;

    // Excerpts can have a different score version from the file that supplied their XML.
    inline bool is_legacy_format() const { return format_version_ < 500; }

    int file_division() const;
    int file_division(int t) const;

    double spatium() const;
    void set_spatium(double v);

    inline void set_properties_to_skip(const PropertyIdSet &properties_to_skip) { properties_to_skip_ = properties_to_skip; }

    inline bool should_skip_property(Pid pid) const { return muse::contains(properties_to_skip_, pid); }

    DummyParent *dummy() const;

    Staff *staff(staff_idx_t n);

    bool is_same_score(const EngravingObject *obj) const;

    inline Fraction tick() const { return tick_value + tick_offset_value; }

    Fraction rtick() const;

    inline Fraction tick_offset() const { return tick_offset_value; }

    void set_tick(const Fraction &f);
    void inc_tick(const Fraction &f);

    inline void set_tick_offset(const Fraction &val) { tick_offset_value = val; }

    inline track_idx_t track() const { return track_value + track_offset_value; }

    inline void set_track_offset(int val) { track_offset_value = val; }

    inline int track_offset() const { return track_offset_value; }

    inline void set_track(track_idx_t val) { track_value = val; }

    inline void set_current_measure(Measure *m) { cur_measure = m; }

    inline Measure *current_measure() const { return cur_measure; }

    inline void set_last_measure(Measure *m) { last_measure_value = m; }

    inline Measure *last_measure() const { return last_measure_value; }

    inline void set_current_measure_index(int idx) { cur_measure_idx = idx; }

    inline int current_measure_index() const { return cur_measure_idx; }

    inline Interval transpose() const { return transpose_value; }

    inline void set_transpose_chromatic(loia::i8 v) { transpose_value.chromatic = v; }

    inline void set_transpose_diatonic(loia::i8 v) { transpose_value.diatonic = v; }

    inline TracksMap &tracks() { return tracks_value; }

    loia::BTreeMap<Measure *, OwnedPtr<Measure>> legacy_mmrests;

    inline Fraction time_sig_for_next_measure() { return time_sig_for_next_measure_; }

    inline void set_time_sig_for_next_measure(Fraction time_sig) { time_sig_for_next_measure_ = time_sig; }

    Location location(bool force_abs_frac = false) const;
    void fill_location(Location &, bool force_abs_frac = false) const;
    void set_location(const Location &); // sets a new reading point, taking into account its type (absolute or relative).

    void add_mm_rest_end_measure_eid(Measure *mmrest, EID last_measure_eid);
    void set_mm_rest_end_measures();

    void register_pasted_eid(const EID &clipboard_eid, const EID &file_eid);
    EID resolve_pasted_eid(const EID &clipboard_eid) const;

    void add_note_anchored_spanner_start_el(Spanner *spanner, EID start_element_eid);
    void add_note_anchored_spanner_end_el(Spanner *spanner, EID end_element_eid);
    void connect_note_anchored_spanners();

    void add_connector_info_later(loia::Box<ConnectorInfoReader> connector);
    void check_connectors();
    void reconnect_broken_connectors();
    void clear_orphaned_connectors();

private:
    void add_connector_info(loia::Box<ConnectorInfoReader> connector);
    void remove_connector(const ConnectorInfoReader *connector);

    Score *score_;
    const int format_version_;

    loia::Vec<loia::Box<ConnectorInfoReader>> connectors;
    loia::Vec<loia::Box<ConnectorInfoReader>> pending_connectors;

    bool paste_mode_value = false; // modifies read behaviour on paste operation

    Fraction tick_value{Fraction(0, 1)};
    Fraction tick_offset_value{Fraction(0, 1)};
    int int_tick = 0;

    int track_offset_value = 0;
    track_idx_t track_value = 0;

    Measure *cur_measure = nullptr;
    Measure *last_measure_value = nullptr;
    int cur_measure_idx = 0;

    Interval transpose_value;
    TracksMap tracks_value;

    PropertyIdSet properties_to_skip_;

    Fraction time_sig_for_next_measure_ = Fraction(0, 1);

    loia::HashMap<Measure *, EID> mm_rest_end_measures_;

    // On pasting we must create new EIDs for the elements, as the serialized EIDs could be used elsewhere in the score
    // This map preserves the link between the old EID used to reference items within the section of the score which was copied and the newly created EID
    loia::HashMap<EID, EID> pasted_ei_ds_;

    loia::BTreeMap<Spanner *, loia::Pair<EID, EID>> incomplete_note_anchored_spanners_;
};
} // namespace mu::engraving::read
