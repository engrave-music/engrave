export module engrave.engraving.rw;

import loia;
import muse.global;
import muse.draw;
import engrave;
import engrave.testing;
import engrave.engraving.types;
import engrave.engraving.dom;

// --- src/engraving/automation/internal/automationrw.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::engraving {

struct AutomationRW {
    static void read(AutomationData &data, loia::Span<const loia::u8> json);
    static loia::Expected<loia::Vec<loia::u8>, loia::String> write(const AutomationData &data, bool write_generated);
};
} // namespace mu::engraving

// --- src/engraving/rw/compat/compatutils.h ---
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

export namespace mu::engraving::compat {
struct CompatUtils {
    static void do_compatibility_conversions(MasterScore *master_score);
    static const loia::FlatMap<Sid, Sid> align_vals_to_convert;
    static void set_position_styles_from_align(MStyle *style, loia::Vec<Sid> ignore_sids = {});
    static void set_text_line_text_position_from_align(TextLineBase *tl);
    static void set_music_symbol_size470(MStyle &style);
    static Spatium convert_pre470_frame_radius(double frame_radius);
    static void convert_pre470_image_size(Image *image);
    static void do_migrate_note_parens(EngravingItem *item);
    static PointF get_adjusted_offset(EngravingItem *item, PointF offset);
    static void migrate_offset500(EngravingItem *item, PropertyValue &offset);

private:
    static Sid position_style_from_align(Sid align);
    static void remove_mm_rest_elements(MasterScore *master_score);
};
} // namespace mu::engraving::compat

// --- src/engraving/rw/compat/mmrestsources.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving { namespace rw {
// Older native files store authored elements inside display MMRs. Restore source
// ownership once during loading, before timeline/repeat/tie finalization.
void restore_mm_rest_sources(Measure &source, Measure &legacy);
}} // namespace mu::engraving::rw

// --- src/engraving/rw/compat/readchordlisthook.h ---
export extern "C++" {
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

    namespace mu::engraving::compat {
    struct ReadChordListHook {
        ReadChordListHook(Score *score);

        void read(XmlReader &e);
        void validate();

    private:
        Score *score_ = nullptr;
        bool chord_list_tag_ = false;
        loia::String old_chord_description_file_;
    };
    } // namespace mu::engraving::compat
} // extern "C++"

// --- src/engraving/rw/compat/tremolocompat.h ---
export namespace mu::engraving::compat {
struct TremoloCompat {
    DummyParentOr<Chord> parent;
    TremoloSingleChord *single = nullptr;
    TremoloTwoChord *two = nullptr;
};
} // namespace mu::engraving::compat

// --- src/engraving/rw/linksindexer.h ---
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

export namespace mu::engraving {
struct LinksIndexer {

    inline bool operator==(const LinksIndexer &i) const {
        return last_local_index == i.last_local_index && last_linked_element_loc == i.last_linked_element_loc;
    }

    inline int assign_local_index(const Location &main_element_location) {
        if (last_linked_element_loc == main_element_location) {
            return ++last_local_index;
        }

        last_local_index = 0;
        last_linked_element_loc = main_element_location;

        return 0;
    }

private:
    int last_local_index = -1;
    Location last_linked_element_loc = Location::absolute();
};
} // namespace mu::engraving

// --- src/engraving/rw/mscloader.h ---
export extern "C++" {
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

    namespace mu::engraving {

    struct MscLoader {
        MscLoader() = default;

        EngravingResult<void> load_mscz(MasterScore *score, const MscReader &msc_reader, rw::ReadInOutData *out, bool ignore_version_error);

    private:
        friend struct MasterScore;
        EngravingResult<void> read_master_score(MasterScore *score, XmlReader &, bool ignore_version_error,
                                                rw::ReadInOutData *out = nullptr);
    };
    } // namespace mu::engraving
} // extern "C++"

// --- src/engraving/rw/mscsaver.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {

struct MscSaver {
    bool write_mscz(MasterScore *score, MscWriter &msc_writer, const write::WriteContext *ctx = nullptr);
};
} // namespace mu::engraving

// --- src/engraving/rw/read/readcontext.h ---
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

export namespace mu::engraving::read {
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

// --- src/engraving/rw/readchild.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
template <typename Context>
AuthoredChildKey &read_child_key(const EngravingItem &item, Context &ctx) {
    return ctx.child_keys[&item];
}

template <typename Context>
EngravingItem *read_child_owner(const EngravingItem &item, Context &) {
    auto *owner = item.ownership_parent_item();
    if (!owner) return nullptr;
    return authored_override_table(owner) ? owner : nullptr;
}

template <typename Context>
void begin_child_read(EngravingItem &item, AuthoredChildKey key, Context &ctx) {
    read_child_key(item, ctx) = key;
}

template <typename Context>
void read_child_property(EngravingItem &carrier, Pid pid, const PropertyValue &value, PropertyFlags flags, Context &ctx) {
    auto *owner = read_child_owner(carrier, ctx);
    const auto key = read_child_key(carrier, ctx);
    if (!owner || key.role == AuthoredChildRole::NONE) return;
    auto &table = *authored_override_table(owner);
    if (!table.carrier(key)) table.set_carrier({key, carrier.type(), carrier.master_score()->eid_register()->new_eid(false)});
    loia::Vec<AuthoredOverrideEntry> points;
    if (pid == Pid::SIZE_SPATIUM_DEPENDENT)
        for (const auto &entry : table.entries)
            if (entry.child == key && property_type(entry.pid) == PType::POINT) points.push_back(entry);
    set_child_override(*owner, key, pid, value, flags);
    for (const auto &entry : points) table.set(entry);
}

template <typename Context>
void finish_child_read(EngravingItem &item, Context &ctx, bool final = true) {
    auto *owner = read_child_owner(item, ctx);
    const auto key = read_child_key(item, ctx);
    if (!owner || key.role == AuthoredChildRole::NONE) return;
    auto &table = *authored_override_table(owner);
    // Legacy wire coordinates use the final carrier policy even when its unit tag followed an offset.
    for (auto &entry : table.entries) {
        if (entry.child != key || property_type(entry.pid) != PType::POINT) continue;
        const bool fixed = entry.pid == Pid::OFFSET2 || entry.pid == Pid::SLUR_UOFF1 || entry.pid == Pid::SLUR_UOFF2 ||
                           entry.pid == Pid::SLUR_UOFF3 || entry.pid == Pid::SLUR_UOFF4 || entry.pid == Pid::BEND_VERTEX_OFF;
        entry.unit = fixed || item.offset_is_spatium_dependent() ? AuthoredOverrideUnit::SPATIUM : AuthoredOverrideUnit::MILLIMETRE;
    }
    const auto *old = table.carrier(key);
    auto eid = item.eid();
    if (!eid.is_valid()) eid = old ? old->legacy_eid : item.master_score()->eid_register()->new_eid(false);
    table.set_carrier({key, item.type(), eid, old ? old->track : muse::nidx});
    if (final) ctx.child_keys.erase(&item);
}

struct AuthoredChildReadState {
    EngravingItem *owner = nullptr;
    AuthoredChildKey key;
    ElementType type = ElementType::INVALID;
    EID eid = EID::invalid();
    track_idx_t track = muse::nidx;
    bool offset_is_spatium_dependent = true;
    bool on_staff = false;
    bool place_above = false;
    loia::Optional<TextStyleType> text_style_type;
};

inline AuthoredChildReadState begin_authored_child_read(EngravingItem &owner, AuthoredChildKey key, ElementType type) {
    AuthoredChildReadState state;
    state.owner = &owner;
    state.key = key;
    state.type = type;
    if (const auto *table = authored_override_table(&owner))
        if (const auto *old = table->carrier(key)) state.track = old->track;
    return state;
}

inline void record_authored_child_property(AuthoredChildReadState &state, Pid pid, const PropertyValue &value, PropertyFlags flags) {
    if (!state.owner || state.key.role == AuthoredChildRole::NONE) return;
    auto *table = authored_override_table(state.owner);
    if (!table) return;
    if (!table->carrier(state.key))
        table->set_carrier({state.key, state.type, state.owner->master_score()->eid_register()->new_eid(false)});
    loia::Vec<AuthoredOverrideEntry> points;
    if (pid == Pid::SIZE_SPATIUM_DEPENDENT)
        for (const auto &entry : table->entries)
            if (entry.child == state.key && property_type(entry.pid) == PType::POINT) points.push_back(entry);
    set_child_override(*state.owner, state.key, pid, value, flags);
    for (const auto &entry : points) table->set(entry);
}

inline void finish_authored_child_read(AuthoredChildReadState &state) {
    if (!state.owner || state.key.role == AuthoredChildRole::NONE) return;
    auto *table = authored_override_table(state.owner);
    if (!table) return;
    // Legacy wire coordinates use the final carrier policy even when its unit tag followed an offset.
    for (auto &entry : table->entries) {
        if (entry.child != state.key || property_type(entry.pid) != PType::POINT) continue;
        const bool fixed = entry.pid == Pid::OFFSET2 || entry.pid == Pid::SLUR_UOFF1 || entry.pid == Pid::SLUR_UOFF2 ||
                           entry.pid == Pid::SLUR_UOFF3 || entry.pid == Pid::SLUR_UOFF4 || entry.pid == Pid::BEND_VERTEX_OFF;
        entry.unit = fixed || state.offset_is_spatium_dependent ? AuthoredOverrideUnit::SPATIUM : AuthoredOverrideUnit::MILLIMETRE;
    }
    const auto *old = table->carrier(state.key);
    auto eid = state.eid;
    if (!eid.is_valid()) eid = old ? old->legacy_eid : state.owner->master_score()->eid_register()->new_eid(false);
    table->set_carrier({state.key, state.type, eid, state.track});
}
} // namespace mu::engraving

// --- src/engraving/rw/write/write470_effects.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving::write {

enum class LossyAction : loia::u8 {
    Default,
    Warn,
    Refuse,
};

struct OnLossyFeature {
    struct Request {
        const engrave::ExportWarning *warning = nullptr;
    };

    using Reply = LossyAction;

    static inline Reply default_handle(const Request &) noexcept { return LossyAction::Default; }
};

static_assert(loia::EffectTag<OnLossyFeature>);

} // namespace mu::engraving::write

// --- src/engraving/rw/write/write470diagnostics.h ---
export extern "C++" {
    // SPDX-License-Identifier: GPL-3.0-only

    namespace engrave::testing {
    inline thread_local Write470Progress progress;
    } // namespace engrave::testing

    namespace engrave::write470 {
    loia::Optional<ExportWarning> &warning_identity_test_fault();

    inline void set_warning_identity_test_fault(ExportWarning warning) { warning_identity_test_fault() = loia::move(warning); }
    } // namespace engrave::write470
} // extern "C++"

// --- src/engraving/rw/write/write470plan.h ---
export extern "C++" {
    // SPDX-License-Identifier: GPL-3.0-only

    namespace mu::engraving::write {
    struct Write470Features {
        bool lyrics = false, slurs = false, ties = false, dynamics = false, dashed_bars = false;
        bool grand_staff = false, vocal_staves = false, names = false, force_names = false, jianpu = false;
    };

    // Absolute endpoints use the reader's measure and chord-local note ordinals.
    // The connector carries destination.to_relative(source), including the destination grace index.
    using Write470Location = Location;

    struct Write470NoteParenMerge {
        loia::Vec<int> note_indices;
        // First source group owns the emitted pair. Later groups contribute missing authored fields.
        loia::Vec<unsigned> source_ordinals;
    };

    using ParenthesisAliases = loia::HashMap<EID, EID>;

    struct Write470SpannerPlacement {
        const Spanner *spanner;
        bool start;
        Write470Location location;
        Write470Location relative_destination;
    };

    using Write470Voice = loia::Pair<const Measure *, track_idx_t>;

    struct Write470InstrumentName {
        bool long_name;
        int position;
        loia::String xml_text;
    };

    struct Write470ScorePlan {
        Write470Features features;
        loia::HashMap<const Chord *, loia::Vec<Write470NoteParenMerge>> note_paren_groups;
        ParenthesisAliases parenthesis_aliases;
        loia::HashMap<const Note *, loia::Vec<Write470SpannerPlacement>> note_connectors;
        loia::HashMap<const ChordRest *, loia::Vec<Write470SpannerPlacement>> chordrest_connectors;
        loia::HashMap<Write470Voice, loia::Vec<Write470SpannerPlacement>> voice_events;
        // Missing lanes up to the highest scheduled voice must have a voice element.
        loia::HashSet<Write470Voice> empty_voice_tracks;
        loia::Vec<loia::Pair<track_idx_t, track_idx_t>> legacy_excerpt_tracks;
        loia::HashMap<const BracketItem *, loia::String> bracket_colors;
        // The owner is the Part, InstrumentChange or StaffState that writes this Instrument.
        loia::HashMap<const EngravingObject *, loia::Vec<Write470InstrumentName>> legacy_instrument_names;
    };

    struct Write470Refusal {
        engrave::ErrorCode code;
        loia::String message;
    };

    struct Write470Plan {
        loia::HashMap<const Score *, Write470ScorePlan> scores;
        loia::Vec<engrave::ExportWarning> warnings;
        loia::Optional<Write470Refusal> refusal;
    };

    // Validators run after feature discovery and may capture the selected score and archive format.
    // A non-empty result refuses the owning score with that diagnostic detail. An active WriteBudget may interrupt traversal via sticky failure.
    using Write470Validator = loia::FnRef<loia::Optional<loia::String>(const Score &, const Write470Features &) const>;
    Write470Plan build_write470_plan(const Score &selected, loia::Optional<Write470Validator> style = loia::nullopt,
                                     loia::Optional<Write470Validator> chord_list = loia::nullopt);
    } // namespace mu::engraving::write
} // extern "C++"

// --- src/engraving/rw/write/writecontext.h ---
export extern "C++" {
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

    namespace mu::engraving::write {

    struct WriteRange {
        MeasureBase *start_measure = nullptr;
        MeasureBase *end_measure = nullptr;
        staff_idx_t start_staff_idx = muse::nidx;
        staff_idx_t end_staff_idx = muse::nidx;

        inline bool operator==(const WriteRange &r) const noexcept {
            return start_measure == r.start_measure && end_measure == r.end_measure && start_staff_idx == r.start_staff_idx &&
                   end_staff_idx == r.end_staff_idx;
        }
    };

    struct WriteContext {

        inline WriteContext(const Score *s, bool clipboard_mode = false) : score_(s), clipboardmode_value(clipboard_mode) {}

        int msc_version = Constants::msc_version;
        const Write470Plan *plan_470 = nullptr;

        inline bool is_470() const noexcept { return msc_version == 470; }

        EID first_emitted_spanner_link(loia::u32 link_group_id, ElementType type, EID eid);

        loia::HashSet<const Segment *> written_segments;
        const loia::BTreeMap<loia::String, loia::String> *metadata_override = nullptr;

        EngravingConfiguration *configuration() const;

        inline Fraction cur_tick() const { return cur_tick_value; }

        inline void set_cur_tick(const Fraction &v) { cur_tick_value = v; }

        inline void inc_cur_tick(const Fraction &v) { cur_tick_value += v; }

        inline Fraction tick_diff() const { return tick_diff_value; }

        inline void set_tick_diff(const Fraction &v) { tick_diff_value = v; }

        inline track_idx_t cur_track() const { return cur_track_value; }

        inline void set_cur_track(track_idx_t v) { cur_track_value = v; }

        inline int track_diff() const { return track_diff_value; }

        inline void set_track_diff(int v) { track_diff_value = v; }

        inline bool clipboardmode() const { return clipboardmode_value; }

        // For a standalone excerpt, resolve link groups to the first member that
        // this writer actually emits, never to an absent master-score element.
        inline void set_standalone(bool value) { standalone_value = value; }

        inline bool standalone() const { return standalone_value; }

        inline EID standalone_link(loia::u32 group_id, EID current) {
            return standalone_links.try_emplace(group_id, current).first->second;
        }

        inline void set_inline_style(bool value) { inline_style_value = value; }

        inline bool inline_style() const { return inline_style_value; }

        inline void set_inline_excerpts(bool value) { inline_excerpts_value = value; }

        inline bool inline_excerpts() const { return inline_excerpts_value; }

        inline void set_transaction_snapshot(bool value) { transaction_snapshot_value = value; }

        inline bool transaction_snapshot() const { return transaction_snapshot_value; }

        inline bool should_write_range() const { return range_value.has_value(); }

        inline const loia::Optional<WriteRange> &range() const { return range_value; }

        inline void set_range(const WriteRange &v) { range_value = v; }

        inline bool operator==(const WriteContext &c) const {
            return cur_tick_value == c.cur_tick_value && tick_diff_value == c.tick_diff_value && cur_track_value == c.cur_track_value &&
                   track_diff_value == c.track_diff_value && clipboardmode_value == c.clipboardmode_value &&
                   standalone_value == c.standalone_value && inline_style_value == c.inline_style_value &&
                   inline_excerpts_value == c.inline_excerpts_value && transaction_snapshot_value == c.transaction_snapshot_value &&
                   msc_version == c.msc_version && plan_470 == c.plan_470 && spanner_links == c.spanner_links &&
                   standalone_links == c.standalone_links && written_segments == c.written_segments &&
                   metadata_override == c.metadata_override && range_value == c.range_value;
        }

    private:

        const Score *score_ = nullptr;

        Fraction cur_tick_value{0, 1}; // used to optimize output
        Fraction tick_diff_value{0, 1};
        track_idx_t cur_track_value = muse::nidx;
        int track_diff_value{0}; // saved track is curTrack-trackDiff

        bool clipboardmode_value{false}; // used to modify write() behaviour
        bool standalone_value{false};
        bool inline_style_value{false};
        bool inline_excerpts_value{false};
        bool transaction_snapshot_value{false};
        loia::HashMap<loia::Pair<loia::u32, ElementType>, EID> spanner_links;
        loia::HashMap<loia::u32, EID> standalone_links;

        loia::Optional<WriteRange> range_value;
    };
    } // namespace mu::engraving::write
} // extern "C++"

// --- src/engraving/rw/xmlreader.h ---
export extern "C++" {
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

    namespace mu::engraving {
    struct XmlReader : muse::XmlStreamReader {

        XmlReader() = default;

        inline XmlReader(loia::Span<const loia::u8> d) : XmlStreamReader(d) {}

        inline XmlReader(loia::StrView d) : XmlStreamReader(d) {}

        inline XmlReader(muse::io::IODevice *d) : XmlStreamReader(d) {}

        XmlReader(const XmlReader &) = delete;
        XmlReader &operator=(const XmlReader &) = delete;

        ~XmlReader();

        void unknown();

        inline bool read_bool() { return XmlStreamReader::read_int(); }

        inline double read_double(bool *ok = nullptr) { return XmlStreamReader::read_double(ok); }

        double read_double(double min, double max);

        PointF read_point();
        SizeF read_size();
        ScaleF read_scale();
        RectF read_rect();
        Color read_color();
        Fraction read_fraction();
        loia::String read_xml();

        inline void set_doc_name(const loia::String &s) { doc_name_ = s; }

        inline loia::String doc_name() const { return doc_name_; }

        // for reading old files (< 3.01)
        inline void set_byte_offset_adjustment(loia::i64 val) { byte_offset_adjustment_ = val; }

    private:

        void html_to_string(int level, loia::String *);

        loia::String doc_name_; // used for error reporting
        loia::i64 byte_offset_adjustment_ = 0;
    };
    } // namespace mu::engraving
} // extern "C++"

// --- src/engraving/rw/xmlwriter.h ---
export extern "C++" {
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

    namespace mu::engraving {

    struct XmlWriter : muse::XmlStreamWriter {
        XmlWriter() = default;
        XmlWriter(muse::io::IODevice *dev);
        ~XmlWriter();

        inline const loia::Vec<loia::Pair<const EngravingObject *, loia::StrView>> &elements() const { return elements_value; }

        inline void set_record_elements(bool record) { record_elements = record; }

        void start_element_raw(const loia::String &name);
        void start_element(loia::StrView name, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void start_element(loia::StrView name, const Attribute (&attrs)[N]) {
            start_element(name, loia::Span<const Attribute>(attrs, N));
        }

        void start_element(const EngravingObject *se, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void start_element(const EngravingObject *se, const Attribute (&attrs)[N]) {
            start_element(se, loia::Span<const Attribute>(attrs, N));
        }

        void start_element(loia::StrView name, const EngravingObject *se, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void start_element(loia::StrView name, const EngravingObject *se, const Attribute (&attrs)[N]) {
            start_element(name, se, loia::Span<const Attribute>(attrs, N));
        }

        void tag(loia::StrView name, loia::Span<const Attribute> attrs = {});

        template <loia::usize N>
        void tag(loia::StrView name, const Attribute (&attrs)[N]) {
            tag(name, loia::Span<const Attribute>(attrs, N));
        }

        void tag(loia::StrView name, const Value &body);
        void tag(loia::StrView name, const Value &val, const Value &def);
        void tag(loia::StrView name, loia::Span<const Attribute> attrs, const Value &body);

        template <loia::usize N>
        void tag(loia::StrView name, const Attribute (&attrs)[N], const Value &body) {
            tag(name, loia::Span<const Attribute>(attrs, N), body);
        }

        void tag_raw(const loia::String &element_with_attrs, const Value &body = Value());

        void tag_property(Pid id, const PropertyValue &data, const PropertyValue &def = PropertyValue());
        void tag_property(loia::StrView name, const PropertyValue &data, const PropertyValue &def = PropertyValue());

        void tag_fraction(loia::StrView name, const Fraction &v, const Fraction &def = Fraction());
        void tag_point(loia::StrView name, const PointF &v);

        void write_xml(const loia::String &name, const loia::String &text, bool line_breaks = false);
        void write_xml(const loia::String &name, loia::Span<const Attribute> attrs, const loia::String &text, bool line_breaks = false);

        template <loia::usize N>
        void write_xml(const loia::String &name, const Attribute (&attrs)[N], const loia::String &text, bool line_breaks = false) {
            write_xml(name, loia::Span<const Attribute>(attrs, N), text, line_breaks);
        }

        void comment(const loia::String &text);

        void fail(loia::String message);

        inline const loia::String &error_string() const noexcept { return error_string_; }

        static loia::String xml_string(const loia::String &);

    private:
        void tag_property(loia::StrView name, PType type, const PropertyValue &data);

        loia::Vec<loia::Pair<const EngravingObject *, loia::StrView>> elements_value;
        loia::String error_string_;
        bool record_elements = false;
    };
    } // namespace mu::engraving
} // extern "C++"

// --- src/engraving/rw/inoutdata.h ---
export extern "C++" {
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

    namespace mu::engraving::rw {
    struct ReadLinks {
        LinksIndexer links_indexer;
    };

    struct ReadInOutData {
        // for master - out
        // for except - in
        ReadLinks links;
        loia::Optional<double> overridden_spatium = loia::nullopt;
        PropertyIdSet properties_to_skip;
        bool transaction_snapshot = false;

        // out
        loia::Optional<double> original_spatium = loia::nullopt;
    };

    struct WriteInOutData {
        write::WriteContext ctx;

        inline WriteInOutData(const Score *s) : ctx(s) {}
    };
    } // namespace mu::engraving::rw
} // extern "C++"

// --- src/engraving/rw/harmonytodiagramreader.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving::rw {
struct HarmonyToDiagramReader {
    struct FretDiagramInfo {
        loia::String xml;
        loia::String pattern;
    };

    static loia::HashMap<loia::String, FretDiagramInfo> read(XmlReader &reader);
};
} // namespace mu::engraving::rw

// --- src/engraving/rw/read/connectorinforeader.h ---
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

export namespace mu::engraving::read {
struct ReadContext;

struct ConnectorInfoReader final : ConnectorInfo {

public:
    ConnectorInfoReader(XmlReader &e, ReadContext *ctx, EngravingItem *current, int track = -1);
    ConnectorInfoReader(XmlReader &e, ReadContext *ctx, Score *current, int track = -1);

    inline ConnectorInfoReader *prev() const { return static_cast<ConnectorInfoReader *>(prev_); }

    inline ConnectorInfoReader *next() const { return static_cast<ConnectorInfoReader *>(next_); }

    EngravingItem *connector();
    const EngravingItem *connector() const;
    EngravingItem *release_connector();

    bool read();
    void update();
    void add_to_score(bool paste_mode);

    static void read_connector(loia::Box<ConnectorInfoReader> info, XmlReader &e, ReadContext &ctx);

    static void read_add_connector(ChordRest *item, ConnectorInfoReader *info, bool paste_mode);
    static void read_add_connector(Measure *item, ConnectorInfoReader *info, bool paste_mode);
    static void read_add_connector(Note *item, ConnectorInfoReader *info, bool paste_mode);
    static void read_add_connector(Score *item, ConnectorInfoReader *info, bool paste_mode);

private:
    void read_endpoint_location(Location &l);
    Fraction cur_tick() const;

    XmlReader *reader_ = nullptr;
    ReadContext *ctx_ = nullptr;
    EngravingItem *connector_ = nullptr;
    EngravingObject *connector_receiver_ = nullptr;
};
} // namespace mu::engraving::read

// --- src/engraving/rw/read/measureread.h ---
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

export namespace mu::engraving::read {
struct MeasureRead {

    static void read_measure(Measure *measure, XmlReader &xml, ReadContext &ctx, int staff_idx);

private:
    static void read_voice(Measure *measure, XmlReader &e, ReadContext &ctx, int staff_idx, bool irregular);
};
} // namespace mu::engraving::read

// --- src/engraving/rw/read/staffread.h ---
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

export namespace mu::engraving::read {
struct StaffRead {

    static void read_staff(Score *score, XmlReader &, ReadContext &ctx);
};
} // namespace mu::engraving::read

// --- src/engraving/rw/read/tread.h ---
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

export namespace mu::engraving {
struct Audio;

struct AuthoredChildReadState;

} // namespace mu::engraving

export namespace mu::engraving::compat {
struct TremoloCompat;
} // namespace mu::engraving::compat

export namespace mu::engraving::read {
struct TRead {
    TRead() = default;

    // factory
    static void read_item(EngravingItem *el, XmlReader &xml, ReadContext &ctx);

    // types

    static void read(TextBase *t, XmlReader &xml, ReadContext &ctx);
    static void read(TempoText *t, XmlReader &xml, ReadContext &ctx);
    static void read(Dynamic *d, XmlReader &xml, ReadContext &ctx);
    static void read(SystemText *t, XmlReader &xml, ReadContext &ctx);
    static void read(RehearsalMark *m, XmlReader &xml, ReadContext &ctx);
    static void read(Image *i, XmlReader &xml, ReadContext &ctx);
    static void read(Ambitus *a, XmlReader &xml, ReadContext &ctx);
    static void read(Accidental *a, XmlReader &xml, ReadContext &ctx);
    static void read(Jump *j, XmlReader &xml, ReadContext &ctx);
    static void read(MMRestRange *r, XmlReader &xml, ReadContext &ctx);
    static void read(Arpeggio *a, XmlReader &xml, ReadContext &ctx);
    static void read(ChordBracket *b, XmlReader &e, ReadContext &ctx);
    static void read(Articulation *a, XmlReader &xml, ReadContext &ctx);
    static void read(Audio *a, XmlReader &xml, ReadContext &ctx);

    static void read(BagpipeEmbellishment *b, XmlReader &xml, ReadContext &ctx);
    static void read(BarLine *l, XmlReader &xml, ReadContext &ctx);
    static void read(Beam *b, XmlReader &xml, ReadContext &ctx);
    static void read(Bend *b, XmlReader &xml, ReadContext &ctx);
    static void read(Box *b, XmlReader &xml, ReadContext &ctx);
    static void read(HBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(VBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(FBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(TBox *b, XmlReader &xml, ReadContext &ctx);
    static void read(Breath *b, XmlReader &xml, ReadContext &ctx);

    static void read(Chord *ch, XmlReader &xml, ReadContext &ctx);
    static void read(ChordLine *l, XmlReader &xml, ReadContext &ctx);
    /// @param isHeader receives whether the clef belongs in a header clef segment
    static void read(Clef *c, XmlReader &xml, ReadContext &ctx, bool *is_header = nullptr);
    static void read(Capo *c, XmlReader &xml, ReadContext &ctx);

    static void read(Excerpt *item, XmlReader &xml, ReadContext &ctx);
    static void read(Expression *item, XmlReader &xml, ReadContext &ctx);

    static void read(Fermata *f, XmlReader &xml, ReadContext &ctx);
    static void read(FiguredBass *b, XmlReader &xml, ReadContext &ctx);
    static void read(FiguredBassItem *i, XmlReader &xml, ReadContext &ctx);
    static void read(Fingering *f, XmlReader &xml, ReadContext &ctx);
    static void read(FretDiagram *d, XmlReader &xml, ReadContext &ctx);

    static void read(Glissando *g, XmlReader &xml, ReadContext &ctx);
    static void read(GradualTempoChange *c, XmlReader &xml, ReadContext &ctx);
    static void read(Groups *g, XmlReader &xml, ReadContext &ctx);
    static void read(GuitarBend *g, XmlReader &xml, ReadContext &ctx);
    static void read_authored_guitar_bend_hold(GuitarBend &owner, XmlReader &xml, ReadContext &ctx);

    static void read(Hairpin *h, XmlReader &xml, ReadContext &ctx);
    static void read(HammerOnPullOff *h, XmlReader &xml, ReadContext &ctx);
    static void read(Harmony *h, XmlReader &xml, ReadContext &ctx);
    static void read(HarpPedalDiagram *h, XmlReader &xml, ReadContext &ctx);
    static void read(HarmonicMark *h, XmlReader &xml, ReadContext &ctx);
    static void read_authored_hook(Chord *owner, XmlReader &xml, ReadContext &ctx);

    static void read(Instrument *item, XmlReader &xml, ReadContext &ctx, Part *part);
    static void read(InstrChannel *item, XmlReader &e, Part *part);
    static void read(InstrumentChange *c, XmlReader &xml, ReadContext &ctx);

    static void read(KeyList *item, XmlReader &xml, ReadContext &ctx);
    static void read(KeySig *s, XmlReader &xml, ReadContext &ctx);

    static void read(LaissezVib *lv, XmlReader &xml, ReadContext &ctx);
    static void read(LayoutBreak *b, XmlReader &xml, ReadContext &ctx);
    static void read(LetRing *r, XmlReader &xml, ReadContext &ctx);
    static void read(Location *l, XmlReader &xml, ReadContext &ctx);
    static void read(Lyrics *l, XmlReader &xml, ReadContext &ctx);
    static void read(LyricsLine *l, XmlReader &xml, ReadContext &ctx);

    static void read(Marker *m, XmlReader &xml, ReadContext &ctx);
    static void read(MeasureNumber *n, XmlReader &xml, ReadContext &ctx);
    static void read(MeasureNumberBase *b, XmlReader &xml, ReadContext &ctx);
    static void read(MeasureRepeat *r, XmlReader &xml, ReadContext &ctx);
    static void read(MidiArticulation *item, XmlReader &xml);
    static void read(MMRest *r, XmlReader &xml, ReadContext &ctx);

    static void read(Note *n, XmlReader &xml, ReadContext &ctx);
    static void read(NoteEvent *item, XmlReader &xml, ReadContext &ctx);
    static void read_authored_dot(EngravingItem *owner, XmlReader &xml, ReadContext &ctx);
    static void read(NoteHead *h, XmlReader &xml, ReadContext &ctx);
    static void read(NoteLine *nl, XmlReader &xml, ReadContext &ctx);
    static void read(Ornament *o, XmlReader &xml, ReadContext &ctx);
    static void read(Ottava *o, XmlReader &xml, ReadContext &ctx);

    static void read(Page *p, XmlReader &xml, ReadContext &ctx);
    static void read(PalmMute *p, XmlReader &xml, ReadContext &ctx);
    static void read(Parenthesis *p, XmlReader &xml, ReadContext &ctx);
    static void read(Part *p, XmlReader &xml, ReadContext &ctx);
    static void read(SharedPart *p, XmlReader &xml, ReadContext &ctx);
    static void read(PartialLyricsLine *p, XmlReader &xml, ReadContext &ctx);
    static void read(PartialTie *p, XmlReader &xml, ReadContext &ctx);
    static void read(Pedal *p, XmlReader &xml, ReadContext &ctx);
    static void read(PlayCountText *t, XmlReader &xml, ReadContext &ctx);
    static void read(PlayTechAnnotation *a, XmlReader &xml, ReadContext &ctx);

    static void read(Rasgueado *r, XmlReader &xml, ReadContext &ctx);
    static void read(Rest *r, XmlReader &xml, ReadContext &ctx);

    static void read(Segment *s, XmlReader &xml, ReadContext &ctx);
    static void read(SLine *l, XmlReader &xml, ReadContext &ctx);
    static void read(Slur *s, XmlReader &xml, ReadContext &ctx);
    static void read(SlurTie *s, XmlReader &xml, ReadContext &ctx);
    static void read(Spacer *s, XmlReader &xml, ReadContext &ctx);
    static void read(Staff *s, XmlReader &xml, ReadContext &ctx);
    static void read(StaffState *s, XmlReader &xml, ReadContext &ctx);
    static void read(StaffText *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaveSharingLabel *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaffTextBase *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaffType *t, XmlReader &xml, ReadContext &ctx);
    static void read(StaffTypeChange *c, XmlReader &xml, ReadContext &ctx);
    static void read(Sticking *s, XmlReader &xml, ReadContext &ctx);
    static void read_authored_stem(Chord *owner, XmlReader &xml, ReadContext &ctx);
    static void read_authored_stem_slash(Chord *owner, XmlReader &xml, ReadContext &ctx);
    static void read(StringData *item, XmlReader &xml);
    static void read(StringTunings *s, XmlReader &xml, ReadContext &ctx);
    static void read(System *s, XmlReader &xml, ReadContext &ctx);
    static void read(SystemDivider *d, XmlReader &xml, ReadContext &ctx);
    static void read(Symbol *sym, XmlReader &xml, ReadContext &ctx);
    static void read(SoundFlag *sym, XmlReader &xml, ReadContext &ctx);
    static void read(FSymbol *sym, XmlReader &xml, ReadContext &ctx);

    static void read(Tapping *t, XmlReader &xml, ReadContext &ctx);
    static void read_authored_tapping_half_slur(Tapping &owner, XmlReader &xml, ReadContext &ctx);
    static void read(Text *t, XmlReader &xml, ReadContext &ctx);
    static void read(TextLine *l, XmlReader &xml, ReadContext &ctx);
    static void read(TextLineBase *b, XmlReader &xml, ReadContext &ctx);
    static void read(Tie *t, XmlReader &xml, ReadContext &ctx);
    static void read(TimeSig *s, XmlReader &xml, ReadContext &ctx);
    static void read(TremoloTwoChord *t, XmlReader &xml, ReadContext &ctx);
    static void read(TremoloSingleChord *t, XmlReader &xml, ReadContext &ctx);

    static void read(TremoloBar *b, XmlReader &xml, ReadContext &ctx);
    static void read(Trill *t, XmlReader &xml, ReadContext &ctx);
    static void read(Tuplet *t, XmlReader &xml, ReadContext &ctx);
    static void read(Vibrato *v, XmlReader &xml, ReadContext &ctx);
    static void read(Volta *v, XmlReader &xml, ReadContext &ctx);

    // compat
    static void read(compat::TremoloCompat *tc, XmlReader &xml, ReadContext &ctx);

    // temp compat

    static PropertyValue read_property_value(Pid type, XmlReader &e, ReadContext &ctx);
    static bool read_property(EngravingItem *item, loia::StrView, XmlReader &, ReadContext &, Pid);
    static void read_property(EngravingItem *item, XmlReader &, ReadContext &, Pid);
    static bool read_styled_property(EngravingItem *item, loia::StrView tag, XmlReader &xml, ReadContext &ctx);

    static bool read_item_properties(EngravingItem *item, XmlReader &xml, ReadContext &ctx);
    static bool read_authored_property(AuthoredChildReadState &state, loia::StrView tag, XmlReader &xml, ReadContext &ctx, Pid pid,
                                       PropertyFlags flags = PropertyFlags::NOSTYLE);
    static bool read_authored_item_property(AuthoredChildReadState &state, XmlReader &xml, ReadContext &ctx);
    static bool read_authored_nested_spanner_property(AuthoredChildReadState &state, XmlReader &xml, ReadContext &ctx);
    static void read_authored_segment_text(EngravingItem &owner, AuthoredChildKey key, ElementType type, TextStyleType default_style,
                                           bool on_staff, XmlReader &xml, ReadContext &ctx);
    static void read_authored_line_segment(EngravingItem &owner, AuthoredChildKey key, ElementType seg_type, bool on_staff,
                                           bool has_styled_min_distance, XmlReader &xml, ReadContext &ctx);
    static void read_authored_slur_tie_segment(EngravingItem &owner, AuthoredChildKey key, ElementType seg_type, XmlReader &xml,
                                               ReadContext &ctx);
    static bool read_box_properties(Box *b, XmlReader &xml, ReadContext &ctx);
    static bool read_text_properties(TextBase *t, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Ambitus *a, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Arpeggio *a, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Articulation *a, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(BSymbol *sym, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Chord *ch, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(ChordRest *ch, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Clef *c, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Fermata *f, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Instrument *item, XmlReader &xml, ReadContext &ctx, Part *part, bool *custom_drumset);

    static bool read_properties(Lyrics *l, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(MMRest *r, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(MeasureNumberBase *r, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(MeasureBase *b, XmlReader &xml, ReadContext &ctx);

    static void read(NamedEventList *item, XmlReader &xml);
    static bool read_properties(Note *n, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Ornament *o, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Ottava *o, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(Part *p, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(SLine *l, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Slur *s, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(SlurTie *s, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Spanner *s, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(Staff *s, XmlReader &e, ReadContext &ctx);

    static bool read_properties(TextLineBase *b, XmlReader &e, ReadContext &ctx);
    static bool read_properties(Volta *v, XmlReader &e, ReadContext &ctx);

    static void read_spanner(XmlReader &e, ReadContext &ctx, EngravingItem *current, track_idx_t track);

    static void read_page_locks(Score *score, XmlReader &e);
    static void read_system_locks(Score *score, XmlReader &e);
    static void read_system_dividers(Score *score, XmlReader &e, ReadContext &ctx);

    static void read_score_spanners(Score *score, XmlReader &e, ReadContext &ctx);

    static void read_item_eid(EngravingObject *item, XmlReader &xml, ReadContext &ctx);
    static void read_item_link(EngravingItem *item, XmlReader &xml, ReadContext &ctx);

    static loia::String read_legacy_staff_name(XmlReader &xml);

    static void read_staff_label(StaffLabel &item, XmlReader &xml);
    static void read_instrument_label(InstrumentLabel &item, XmlReader &xml);

private:
    static bool read_properties(Box *b, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(HBox *b, XmlReader &xml, ReadContext &ctx);

    static bool read_properties(TextBase *t, XmlReader &xml, ReadContext &ctx);
    static bool read_properties(StaffTextBase *t, XmlReader &xml, ReadContext &ctx);

    static void read_page_lock(Score *score, XmlReader &e);
    static void read_system_lock(Score *score, XmlReader &e);

    static loia::String line_break_from_tag(const loia::String &str);

    static void read_note_paren_group(Chord *ch, XmlReader &e, ReadContext &ctx);

    static bool read_properties(StaffLabel &item, XmlReader &xml);
    static bool read_properties(InstrumentLabel &item, XmlReader &xml);

    static void read(BracketItem *b, XmlReader &xml, ReadContext &ctx);
};
} // namespace mu::engraving::read

// --- src/engraving/rw/reader.h ---
export extern "C++" {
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

    namespace mu::engraving::rw {

    struct Reader {
        inline explicit Reader(int format_version) : format_version_(format_version) {}

        EngravingResult<void> read_score_file(Score *score, XmlReader &xml, ReadInOutData *out);

        using Supported =
            loia::Variant<loia::Monostate, Accidental *, ChordRest *, Harmony *, Spanner *, StaffTypeChange *, Symbol *, Text *, Tuplet *>;

        template <typename T>
        static void check_supported_static(T item) {
            if constexpr (!loia::is_same_v<T, EngravingItem *>) {
                [[maybe_unused]] Supported check(item);
            }
        }

        template <typename T>
        void read_item(T item, XmlReader &xml) {
#ifndef NDEBUG
            check_supported_static(item);
#endif
            do_read_item(static_cast<EngravingItem *>(item), xml);
        }

    private:
        static bool read_score_tag(Score *score, XmlReader &xml, read::ReadContext &ctx);
        void do_read_item(EngravingItem *item, XmlReader &xml);

        int format_version_;
    };
    } // namespace mu::engraving::rw
} // extern "C++"

// --- src/engraving/rw/readertypes.h ---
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

export namespace mu::engraving::compat {
struct TremoloCompat;
} // namespace mu::engraving::compat

// --- src/engraving/rw/write/measurewrite.h ---
export extern "C++" {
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

    namespace mu::engraving::write {
    struct MeasureWrite {

        static void write_measure(const Measure *measure, XmlWriter &xml, WriteContext &ctx, staff_idx_t staff, bool write_system_elements,
                                  bool force_time_sig);

    private:
        static loia::Vec<Segment *> segments_to_write(const Measure *measure);
    };
    } // namespace mu::engraving::write
} // extern "C++"

// --- src/engraving/rw/write/staffwrite.h ---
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

export namespace mu::engraving::write {
struct StaffWrite {

    static void write_staff(const Staff *staff, XmlWriter &xml, WriteContext &ctx, MeasureBase *measure_start, MeasureBase *measure_end,
                            staff_idx_t staff_start, staff_idx_t staff_idx);
};
} // namespace mu::engraving::write

// --- src/engraving/rw/write/twrite.h ---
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

export namespace mu::engraving {

struct Audio;

} // namespace mu::engraving

export namespace mu::engraving::write {
struct TWrite {
    TWrite() = default;

    static void write_item(const EngravingItem *item, XmlWriter &xml, WriteContext &ctx);
    static void write_items(DomHandleRange<EngravingItem> items, XmlWriter &xml, WriteContext &ctx);

    static void write(const Accidental *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Ambitus *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Arpeggio *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const ChordBracket *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Articulation *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Audio *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const BagpipeEmbellishment *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const BarLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Beam *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Bend *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Box *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const VBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TBox *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Breath *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Chord *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const ChordLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Clef *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Capo *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Dynamic *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Expression *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Fermata *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FiguredBass *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FiguredBassItem *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Fingering *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FretDiagram *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Glissando *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const GradualTempoChange *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Groups *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const GuitarBend *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Hairpin *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HammerOnPullOff *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Harmony *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HarmonicMark *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const HarpPedalDiagram *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Image *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Instrument *item, XmlWriter &xml, WriteContext &ctx, const Part *part, const EngravingObject *owner = nullptr);
    static void write(const InstrChannel *item, XmlWriter &xml, const Part *part);
    static void write(const InstrumentChange *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Jump *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const KeySig *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const LaissezVib *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const LayoutBreak *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const LetRing *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Location *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Lyrics *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const LyricsLine *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Marker *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MeasureNumber *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MeasureRepeat *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MidiArticulation *item, XmlWriter &xml);
    static void write(const MMRest *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const MMRestRange *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const NamedEventList *item, XmlWriter &xml, loia::StrView n);
    static void write(const Note *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const NoteEvent *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const NoteHead *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const NoteLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Ornament *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Ottava *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Page *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PalmMute *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Parenthesis *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Part *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SharedPart *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PartialTie *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PartialLyricsLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Pedal *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PickScrape *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PlayCountText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const PlayTechAnnotation *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Rasgueado *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const RehearsalMark *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Rest *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Segment *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Slur *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Spacer *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Staff *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffState *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaveSharingLabel *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffType *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StaffTypeChange *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Sticking *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const StringData *item, XmlWriter &xml);
    static void write(const StringTunings *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Symbol *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const FSymbol *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const System *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SystemDivider *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SystemText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const SoundFlag *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Tapping *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TempoText *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Text *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TextLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Tie *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TimeSig *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TremoloSingleChord *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TremoloTwoChord *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const TremoloBar *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Trill *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Tuplet *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const Vibrato *item, XmlWriter &xml, WriteContext &ctx);
    static void write(const Volta *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const WhammyBar *item, XmlWriter &xml, WriteContext &ctx);

    static void write_segments(XmlWriter &xml, WriteContext &ctx, track_idx_t st, track_idx_t et, Segment *sseg, Segment *eseg, bool, bool);
    static void write_segments(XmlWriter &xml, WriteContext &ctx, track_idx_t st, track_idx_t et, const loia::Vec<Segment *> &segments,
                               bool, bool);

    static void write_property(const EngravingItem *item, XmlWriter &xml, Pid pid, bool force = false);

    static void write_page_locks(const Score *score, XmlWriter &xml);
    static void write_system_locks(const Score *score, XmlWriter &xml);
    static void write_system_dividers(const Score *score, XmlWriter &xml, WriteContext &ctx);

    static void write_score_spanners(const Score *score, XmlWriter &xml, WriteContext &ctx);
    static void write_score_spanners(const Score *score, track_idx_t start_track, track_idx_t end_track, Segment *start_segment,
                                     Segment *end_segment, XmlWriter &xml, WriteContext &ctx);

    static void write_item_eid(const EngravingObject *item, XmlWriter &xml);
    static void write_item_link(const EngravingObject *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const StaffLabel &item, XmlWriter &xml);
    static void write(const InstrumentLabel &item, XmlWriter &xml);

private:

    static void write_styled_properties(const EngravingItem *item, XmlWriter &xml);

    static void write_item_properties(const EngravingItem *item, XmlWriter &xml, WriteContext &ctx);
    static void write_box_properties(const Box *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Articulation *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Arpeggio *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Box *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const HBox *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const ChordRest *item, XmlWriter &xml, WriteContext &ctx);
    static void write_chord_rest_beam(const ChordRest *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const Part *part, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const Rest *item, XmlWriter &xml, WriteContext &ctx);

    static void write(const StaffTextBase *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const StaffTextBase *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const SlurTie *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const SLine *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const Spanner *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const BSymbol *item, XmlWriter &xml, WriteContext &ctx);

    static void write_properties(const TextLineBase *item, XmlWriter &xml, WriteContext &ctx);
    static void write_properties(const TextBase *item, XmlWriter &xml, WriteContext &ctx, bool write_text);

    static void write_tuplet_start(DurationElement *item, XmlWriter &xml, WriteContext &ctx);
    static void write_tuplet_end(DurationElement *item, XmlWriter &xml, WriteContext &ctx);

    static void write_page_lock(const RangeLock *page_lock, XmlWriter &xml);
    static void write_system_lock(const RangeLock *system_lock, XmlWriter &xml);

    static void write_properties(const StaffLabel &item, XmlWriter &xml);
    static void write_properties(const InstrumentLabel &item, XmlWriter &xml);

    static void write(const BracketItem *item, XmlWriter &xml, WriteContext &ctx);
};
} // namespace mu::engraving::write

// --- src/engraving/rw/write/writer.h ---
export extern "C++" {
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

    namespace mu::engraving::write {

    struct Writer {
        using Supported = loia::Variant<loia::Monostate>;

        template <typename T>
        static void check_supported_static(T item) {
            if constexpr (loia::is_same_v<T, const EngravingItem *> || loia::is_same_v<T, EngravingItem *>) {
                // supported
            } else {
                [[maybe_unused]] Supported check(item);
            }
        }

        template <typename T>
        void write_item(const T item, XmlWriter &xml) {
#ifndef NDEBUG
            check_supported_static(item);
#endif
            do_write_item(static_cast<const EngravingItem *>(item), xml);
        }

        Writer();

        bool write_score(Score *score, muse::io::IODevice *device, rw::WriteInOutData *out = nullptr);
        bool write_score_470(Score *score, muse::io::IODevice *device, const Write470Plan &plan, bool inline_master_chord_list,
                             const rw::WriteInOutData *inout = nullptr);

        static void write(Score *score, XmlWriter &xml, WriteContext &ctx);

    private:
        static void write(Score *score, XmlWriter &xml, WriteContext &ctx, bool inline_chord_list);
        void do_write_item(const EngravingItem *item, XmlWriter &xml);
    };
    } // namespace mu::engraving::write
} // extern "C++"
