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

#include <loia/box.h>
#include <loia/btree.h>
#include <loia/flat_set.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "instrument.h"
#include "mscore.h"

namespace mu::engraving {
struct Staff;
struct Score;
struct SharedPart;
struct InstrumentTemplate;

struct TrackRange {
    track_idx_t start_track = muse::nidx;
    track_idx_t end_track = muse::nidx;
};

//---------------------------------------------------------
//   @@ Part
//   @P endTrack        int         (read only)
//   @P harmonyCount    int         (read only)
//   @P hasDrumStaff    bool        (read only)
//   @P hasPitchedStaff bool        (read only)
//   @P hasTabStaff     bool        (read only)
//   @P instrumentId    string      (read only)
//   @P longName        string
//   @P lyricCount      int         (read only)
//   @P midiChannel     int         (read only)
//   @P midiProgram     int         (read only)
//   @P mute            bool
//   @P partName        string      name of the part, used in the mixer
//   @P shortName       string
//   @P show            bool        check/set whether or not a part is shown
//   @P startTrack      int         (read only)
//   @P volume          int
//---------------------------------------------------------

struct Part : EngravingObject {
private:
    DECLARE_CLASSOF(ElementType::PART)

public:
    static const Fraction main_instrument_tick;

    Part(Score *score = nullptr, ElementType type = ElementType::PART);
    Part(CheckpointCopyTag, const Part &other);
    Part(const Part &) = delete;
    Part &operator=(const Part &) = delete;
    ~Part();

    inline void clear_dom_links_for_rollback() noexcept {
        staves_.clear();
        instruments_.clear();
        harp_diagrams_.clear();
        string_tunings_.clear();
        shared_part_ = {};
        EngravingObject::clear_dom_links_for_rollback();
    }

    inline Instrument *primary_instrument() noexcept { return primary_instrument_ ? primary_instrument_->get() : nullptr; }

    inline const Instrument *primary_instrument() const noexcept { return primary_instrument_ ? primary_instrument_->get() : nullptr; }

    inline InstrumentList &mut_instruments_for_rollback() noexcept { return instruments_; }

    void init_from_instr_template(const InstrumentTemplate *);

    const muse::ID &id() const;
    void set_id(const muse::ID &id);

    loia::usize nstaves() const;
    loia::usize visible_staves_count() const;
    loia::usize layout_visible_staves_count() const;
    DomHandleRange<Staff> staves() const noexcept;

    inline const loia::Vec<StaffId> &staff_ids() const noexcept { return staves_; }

    loia::FlatSet<staff_idx_t> stave_idx_list() const;
    void append_staff(Staff *staff);
    void detach_staff(Staff *staff);
    void clear_staves();

    Staff *staff(staff_idx_t idx) const;
    loia::String family_id() const;

    TrackRange track_range() const;

    InstrumentTrackIdList instrument_track_id_list() const;
    InstrumentTrackIdSet instrument_track_id_set() const;

    loia::String long_name(const Fraction &tick = {-1, 1}) const;
    loia::String short_name(const Fraction &tick = {-1, 1}) const;
    loia::String instrument_name(const Fraction &tick = {-1, 1}) const;
    loia::String instrument_id(const Fraction &tick = {-1, 1}) const;

    void set_long_name(const loia::String &s, const Fraction &tick = {-1, 1});
    void set_short_name(const loia::String &s, const Fraction &tick = {-1, 1});
    void set_long_name_all(const loia::String &s);  // For all instruments in _instruments
    void set_short_name_all(const loia::String &s); // For all instruments in _instruments

    int number(const Fraction &tick = {-1, 1}) const;
    void set_number(int v, const Fraction &tick = {-1, 1});

    loia::String transposition(const Fraction &tick = {-1, 1}) const;
    void set_transposition(const loia::String &s, const Fraction &tick = {-1, 1});

    void set_plain_long_name(const loia::String &s);
    void set_plain_short_name(const loia::String &s);
    void set_plain_long_name_all(const loia::String &s);
    void set_plain_short_name_all(const loia::String &s);

    void set_staves(int);

    int midi_program() const;
    void set_midi_program(int, int bank = 0);

    int midi_channel() const;
    int midi_port() const;
    void set_midi_channel(int ch, int port = -1, const Fraction &tick = {-1, 1}); // tick != -1 for InstrumentChange

    void insert_staff(Staff *, staff_idx_t idx);
    void remove_staff(Staff *);
    bool show() const;
    bool layout_show() const;

    inline void set_show(bool val) { show_ = val; }

    inline bool soloist() const { return soloist_; }

    inline void set_soloist(bool val) { soloist_ = val; }

    Instrument *instrument(Fraction = {-1, 1});
    const Instrument *instrument(Fraction = {-1, 1}) const;
    const Instrument *instrument_by_id(const loia::String &id) const;
    void set_instrument(loia::Box<Instrument>);
    void set_instrument(const Instrument &);
    void set_instrument_at(Instrument &, const Fraction &);
    void remove_instrument(Instrument *, const Fraction &);
    const InstrumentList &instruments() const;

    loia::BTreeMap<int, StringTunings *> string_tunings() const;

    inline const loia::BTreeMap<int, StringTuningsId> &string_tuning_ids() const noexcept { return string_tunings_; }

    const StringData *string_data(const Fraction &tick, staff_idx_t staff_idx) const;
    void add_string_tunings(StringTunings *string_tunings);
    void remove_string_tunings(StringTunings *string_tunings);
    StringTunings *next_string_tuning(const Fraction &tick) const;

    void insert_time(const Fraction &tick, const Fraction &len);

    loia::BTreeMap<int, HarpPedalDiagram *> harp_diagrams() const;

    inline const loia::BTreeMap<int, HarpPedalDiagramId> &harp_diagram_ids() const noexcept { return harp_diagrams_; }

    void add_harp_diagram(HarpPedalDiagram *);
    void remove_harp_diagram(HarpPedalDiagram *);
    void clear_harp_diagrams();
    HarpPedalDiagram *current_harp_diagram(const Fraction &) const;
    HarpPedalDiagram *next_harp_diagram(const Fraction &) const;
    HarpPedalDiagram *prev_harp_diagram(const Fraction &) const;
    Fraction current_harp_diagram_tick(const Fraction &) const;

    loia::String part_name() const;

    bool is_visible() const;

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);

    int lyric_count() const;
    int harmony_count() const;
    bool has_pitched_staff() const;
    bool has_tab_staff() const;
    bool has_drum_staff() const;

    void update_harmony_channels(bool is_do_on_instrument_changed, bool check_removal = false);
    const InstrChannel *harmony_channel() const;
    bool has_chord_symbol() const;

    const Part *master_part() const;
    Part *master_part();

    inline AutoOnOff hide_when_empty() const { return hide_when_empty_; }

    inline void set_hide_when_empty(AutoOnOff v) { hide_when_empty_ = v; }

    inline bool hide_staves_when_individually_empty() const { return hide_staves_when_individually_empty_; }

    inline void set_hide_staves_when_individually_empty(bool v) { hide_staves_when_individually_empty_ = v; }

    inline PreferSharpFlat prefer_sharp_flat() const { return prefer_sharp_flat_; }

    inline void set_prefer_sharp_flat(PreferSharpFlat v) { prefer_sharp_flat_ = v; }

    const Part *origin_part(track_idx_t track, const Fraction &tick) const;
    Part *origin_part(track_idx_t track, const Fraction &tick);

    inline SharedPart *shared_part() const noexcept { return resolve_dom_handle(score_, shared_part_); }

    inline SharedPartId shared_part_id() const noexcept { return shared_part_; }

    void set_shared_part(SharedPart *p);

private:
    friend struct CheckpointAccess;
    friend struct SharedPart;

    static loia::String plain_part_name(const Instrument *instrument);

    loia::Optional<loia::Box<Instrument>> primary_instrument_;
    // Timed entries borrow from score annotations and follow their add/remove operations.
    InstrumentList instruments_;
    loia::Vec<StaffId> staves_;
    muse::ID id_ = ::mu::engraving::invalid_id; ///< used for MusicXML import
    bool show_ = false;                         ///< show part in partitur if true
    bool soloist_ = false;                      ///< used in score ordering

    /// Hide staves in this part when empty
    AutoOnOff hide_when_empty_ = AutoOnOff::AUTO;

    /// Hide staves when they are individually empty, rather than only if all this part's staves are empty
    bool hide_staves_when_individually_empty_ = false;

    PreferSharpFlat prefer_sharp_flat_ = PreferSharpFlat::AUTO;

    loia::BTreeMap<int, HarpPedalDiagramId> harp_diagrams_;
    loia::BTreeMap<int, StringTuningsId> string_tunings_;

    SharedPartId shared_part_{};
};

inline Part *to_part(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_part());
    return static_cast<Part *>(e);
}

inline const Part *to_part(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_part());
    return static_cast<const Part *>(e);
}
} // namespace mu::engraving
