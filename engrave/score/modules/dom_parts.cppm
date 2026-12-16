/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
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

module;
#include <loia/macros/assert.h>

#include "engrave/score/macros.h"

export module engrave.score.dom:parts;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_rhythm;
import :infra_staff;
import :object;
import :item_bases;
import :measure;

export namespace engrave::score {

//---------------------------------------------------------
//   NamedEventList
//---------------------------------------------------------

struct NamedEventList {
    loia::String name;
    loia::String descr;
    loia::Vec<MidiCoreEvent> events;

    inline bool operator==(const NamedEventList &i) const noexcept { return i.name == name && i.events == events; }
};

//---------------------------------------------------------
//   MidiArticulation
//---------------------------------------------------------

struct MidiArticulation {
    loia::String name;
    loia::String descr;
    int velocity = 0;  // velocity change: -100% - +100%
    int gate_time = 0; // gate time change: -100% - +100%

    inline MidiArticulation() {}

    inline MidiArticulation(const loia::String &n, const loia::String &d, int v, int g) : name(n), descr(d), velocity(v), gate_time(g) {}

    bool operator==(const MidiArticulation &i) const noexcept;
};

//---------------------------------------------------------
//   Channel
//---------------------------------------------------------

struct InstrChannel {
    static const char *default_name;
    static const char *harmony_name;
    static const char *palm_mute_name;
    static const int default_color = 0x3399ff;
    static constexpr char default_volume = 100;

    enum struct A : char { HBANK, LBANK, PROGRAM, VOLUME, PAN, CHORUS, REVERB, INIT_COUNT };

    enum struct Prop : char { VOLUME, PAN, CHORUS, REVERB, NAME, PROGRAM, BANK, COLOR, SYNTI, CHANNEL, USER_BANK_CONTROL };

    loia::Vec<MidiCoreEvent> init_list() const;

    inline loia::String name() const { return name_; }

    void set_name(const loia::String &value);

    inline loia::String synti() const { return synti_; }

    void set_synti(const loia::String &value);

    inline int color() const { return color_; }

    void set_color(int value);

    inline char volume() const { return volume_; }

    void set_volume(char value);

    inline char pan() const { return pan_; }

    void set_pan(char value);

    inline char chorus() const { return chorus_; }

    void set_chorus(char value);

    inline char reverb() const { return reverb_; }

    void set_reverb(char value);

    inline void add_to_init(const MidiCoreEvent &e) { extra_init_.push_back(e); }

    inline int program() const { return program_; }

    void set_program(int value);

    inline int bank() const { return bank_; }

    void set_bank(int value);

    inline int channel() const { return channel_; }

    void set_channel(int value);

    // If the bank controller is set by the user or not
    inline bool user_bank_controller() const { return user_bank_controller_; }

    void set_user_bank_controller(bool val);

    inline bool is_harmony_channel() const { return name_ == InstrChannel::harmony_name; }

    loia::Vec<NamedEventList> midi_actions;
    loia::Vec<MidiArticulation> articulation;

    InstrChannel();

    inline bool operator==(const InstrChannel &c) const noexcept { return (name_ == c.name_) && (channel_ == c.channel_); }

    inline void set_notify_about_changed_enabled(bool arg) { notify_about_changed_enabled_ = arg; }

private:
    friend struct PartChannelSettingsLink;
    friend struct MasterScore;

    struct Subscription {
        inline explicit Subscription(PartChannelSettingsLink *receiver = nullptr) : receiver(receiver) {}

        Subscription(const Subscription &) = delete;
        Subscription &operator=(const Subscription &) = delete;
        ~Subscription();
        void bind(InstrChannel *next) noexcept;

        InstrChannel *channel = nullptr;
        PartChannelSettingsLink *receiver;
    };

    // Subscriptions belong to the channel's address, independent of its copied settings.
    struct Subscriptions {
        Subscriptions() = default;

        inline Subscriptions(const Subscriptions &other) noexcept {
            if (EngravingObject::is_tx_snapshot_active()) entries.reserve(other.entries.size());
        }

        inline Subscriptions &operator=(const Subscriptions &) noexcept { return *this; }

        ~Subscriptions();

        loia::Vec<Subscription *> entries;
    } subscriptions_;

    void fire_property_changed(Prop prop);
    bool notify_about_changed_enabled_ = true;

    // this are the indexes of controllers which are always present in
    // Channel init EventList (maybe zero)
    loia::String name_;

    int color_ = 0; //rgb

    loia::String synti_;

    char volume_ = 0;
    char pan_ = 0;

    char chorus_ = 0;
    char reverb_ = 0;

    int program_ = 0; // current values as shown in mixer
    int bank_ = 0;    // initialized from "init"
    int channel_ = 0; // mscore channel number, mapped to midi port/channel

    // MuseScore General-specific SND flags:
    //! TODO Needs porting to MU4
    bool user_bank_controller_ = false; // if the user has changed the bank controller
    //bool _switchedToExpressive = false;   // if the patch has been automatically switched to an expr variant

    loia::Vec<MidiCoreEvent> extra_init_;
};

//---------------------------------------------------------
//   PartChannelSettingsLink
//---------------------------------------------------------

struct PartChannelSettingsLink final {
    PartChannelSettingsLink() = default;
    PartChannelSettingsLink(InstrChannel *main, InstrChannel *bound, bool excerpt);
    PartChannelSettingsLink(const PartChannelSettingsLink &) = delete;
    PartChannelSettingsLink(PartChannelSettingsLink &&) noexcept;
    PartChannelSettingsLink &operator=(const PartChannelSettingsLink &) = delete;
    PartChannelSettingsLink &operator=(PartChannelSettingsLink &&) noexcept;

    inline InstrChannel *main_channel() const noexcept { return main_.channel; }

    inline bool for_excerpt() const noexcept { return excerpt_; }

    inline InstrChannel *bound_channel() const { return bound_.channel; }

    inline void reconnect(InstrChannel *channel) { bound_.bind(channel); }

    friend void swap(PartChannelSettingsLink &, PartChannelSettingsLink &) noexcept;

private:

    static void apply_property(InstrChannel::Prop p, const InstrChannel *from, InstrChannel *to);
    friend struct InstrChannel;
    void property_changed(InstrChannel::Prop p);

    // Only the main endpoint forwards changes. Both track channel destruction.
    InstrChannel::Subscription main_{this};
    InstrChannel::Subscription bound_;
    bool excerpt_ = false;
};

//---------------------------------------------------------
//   Trait
//---------------------------------------------------------

enum struct TraitType : unsigned char { UNKNOWN, TUNING, TRANSPOSITION, COURSE };

struct Trait {
    loia::String name;

    TraitType type = TraitType::UNKNOWN;

    bool is_default = false;
    bool is_hidden_on_score = false;

    inline bool is_valid() const { return !name.empty(); }
};

//---------------------------------------------------------
//   Instrument
//---------------------------------------------------------

enum struct InstrumentOwnerKind : loia::u8 { PRIMARY, INSTRUMENT_CHANGE, STAFF_STATE };

struct InstrumentOwnerRef {
    InstrumentOwnerKind kind;
    DomId owner_id;
    constexpr auto operator<=>(const InstrumentOwnerRef &) const noexcept = default;
    Instrument *resolve(DomPoolStore &pool) const noexcept;
    const Instrument *resolve(const DomPoolStore &pool) const noexcept;
};

struct ChannelRef {
    InstrumentOwnerRef owner;
    loia::u64 serial;
    constexpr auto operator<=>(const ChannelRef &) const noexcept = default;
    InstrChannel *resolve(DomPoolStore &pool) const noexcept;
    const InstrChannel *resolve(const DomPoolStore &pool) const noexcept;
};

struct ChannelEntry {
    loia::u64 serial;
    loia::Box<InstrChannel> value;
};

template <typename Entries, typename Value>
struct ChannelView {
    Entries &entries;

    struct Iterator {
        decltype(entries.data()) entry;

        inline Value *operator*() const { return entry->value.get(); }

        inline Iterator &operator++() {
            ++entry;
            return *this;
        }

        inline bool operator==(const Iterator &) const = default;
    };

    inline Iterator begin() const { return {entries.data()}; }

    inline Iterator end() const { return {entries.data() + entries.size()}; }

    inline bool empty() const { return entries.empty(); }

    inline loia::usize size() const { return entries.size(); }
};

struct Instrument {
    Instrument(loia::String id = loia::String());
    Instrument(const Instrument &);
    ~Instrument();

    const NamedEventList *midi_action(const loia::String &s, int channel) const;
    int channel_idx(const loia::String &s) const;
    double get_velocity_multiplier(const loia::String &name) const;
    void update_gate_time(int *gate_time, const loia::String &name) const;

    loia::String recognize_music_xml_id() const;
    loia::String recognize_id() const;
    int recognize_midi_program() const;

    void operator=(const Instrument &);
    bool operator==(const Instrument &) const;

    bool is_different_instrument(const Instrument &i) const;

    inline const loia::String &id() const { return id_; }

    inline const loia::String &sound_id() const { return sound_id_; }

    inline void set_sound_id(const loia::String &id) { sound_id_ = id; }

    loia::String family() const;
    loia::String group() const;

    inline void set_id(const loia::String &id) { id_ = id; }

    inline void set_min_pitch_p(int v) { min_pitch_p_ = v; }

    inline void set_max_pitch_p(int v) { max_pitch_p_ = v; }

    inline void set_min_pitch_a(int v) { min_pitch_a_ = v; }

    inline void set_max_pitch_a(int v) { max_pitch_a_ = v; }

    inline Interval transpose() const { return transpose_; }

    inline void set_transpose(const Interval &v) { transpose_ = v; }

    inline void set_music_xml_id(const loia::String &music_xml_id) { music_xml_id_ = music_xml_id; }

    void set_drumset(const Drumset *ds);

    inline const Drumset *drumset() const { return drumset_ ? drumset_->get() : nullptr; }

    inline Drumset *drumset() { return drumset_ ? drumset_->get() : nullptr; }

    inline bool use_drumset() const { return use_drumset_; }

    void set_use_drumset(bool val);

    inline void set_amateur_pitch_range(int a, int b) {
        min_pitch_a_ = a;
        max_pitch_a_ = b;
    }

    inline void set_professional_pitch_range(int a, int b) {
        min_pitch_p_ = a;
        max_pitch_p_ = b;
    }

    inline InstrChannel *channel(int idx) { return idx >= 0 && loia::usize(idx) < channel_.size() ? channel_[idx].value.get() : nullptr; }

    inline const InstrChannel *channel(int idx) const {
        return idx >= 0 && loia::usize(idx) < channel_.size() ? channel_[idx].value.get() : nullptr;
    }

    InstrChannel *playback_channel(int idx, MasterScore *);
    const InstrChannel *playback_channel(int idx, const MasterScore *) const;
    loia::usize cleff_type_count() const;
    ClefTypeList clef_type(loia::usize staff_idx) const;
    void set_clef_type(loia::usize staff_idx, const ClefTypeList &c);

    inline const loia::Vec<NamedEventList> &midi_actions() const { return midi_actions_; }

    inline void add_midi_action(const NamedEventList &l) { midi_actions_.push_back(l); }

    inline const loia::Vec<MidiArticulation> &articulation() const { return articulation_; }

    inline void add_midi_articulation(const MidiArticulation &a) { articulation_.push_back(a); }

    inline ChannelView<const loia::Vec<ChannelEntry>, const InstrChannel> channel() const { return {channel_}; }

    inline ChannelView<loia::Vec<ChannelEntry>, InstrChannel> channel() { return {channel_}; }

    inline ChannelRef channel_ref(loia::usize position) const { return {owner_, channel_[position].serial}; }

    InstrChannel *resolve_channel(loia::u64 serial);
    const InstrChannel *resolve_channel(loia::u64 serial) const;
    void assign_owner(EngravingObject &owner, InstrumentOwnerKind kind);

    inline void detach_from_master() noexcept { master_ = nullptr; }

    void append_channel(loia::Box<InstrChannel>);

    void remove_channel(InstrChannel *);

    void clear_channels();

    inline void set_midi_actions(const loia::Vec<NamedEventList> &l) { midi_actions_ = l; }

    inline void set_articulation(const loia::Vec<MidiArticulation> &l) { articulation_ = l; }

    inline const StringData *string_data() const { return &string_data_; }

    inline void set_string_data(const StringData &d) { string_data_.set(d); }

    inline bool has_strings() const { return string_data_.strings() > 0; }

    inline void set_long_name(const loia::String &f) { instrument_label_.set_long_name(f); }

    inline void set_short_name(const loia::String &f) { instrument_label_.set_short_name(f); }

    inline void set_instrument_name(const InstrumentLabel &n) { instrument_label_ = n; }

    inline const loia::String &long_name() const { return instrument_label_.long_name(); }

    inline const loia::String &short_name() const { return instrument_label_.short_name(); }

    inline const InstrumentLabel &instrument_label() const { return instrument_label_; }

    inline InstrumentLabel &instrument_label() { return instrument_label_; }

    inline int number() const { return instrument_label_.number(); }

    inline void set_number(int v) { return instrument_label_.set_number(v); }

    inline const loia::String &transposition() const { return instrument_label_.transposition(); }

    inline void set_transposition(const loia::String &s) { instrument_label_.set_transposition(s); }

    int min_pitch_p() const;
    int max_pitch_p() const;
    int min_pitch_a() const;
    int max_pitch_a() const;
    loia::String music_xml_id() const;

    loia::String track_name() const;
    void set_track_name(const loia::String &s);
    loia::String name_as_xml_text() const;
    loia::String name_as_plain_text() const;
    loia::String abbreviature_as_xml_text() const;
    loia::String abbreviature_as_plain_text() const;
    static Instrument from_template(const InstrumentTemplate *t);

    Trait trait() const;
    void set_trait(const Trait &trait);

    bool is_primary() const;
    void set_is_primary(bool is_primary);

    void update_instrument_id();

    inline bool single_note_dynamics() const { return single_note_dynamics_; }

    inline void set_single_note_dynamics(bool val) { single_note_dynamics_ = val; }

    void set_single_note_dynamics_from_template();
    bool get_single_note_dynamics_from_template() const;

    bool is_vocal_instrument() const;
    bool is_normally_multi_stave_instrument() const;

    GlissandoStyle glissando_style() const;
    void set_glissando_style(GlissandoStyle style);

private:

    friend struct Part;
    friend struct InstrumentChange;
    friend struct StaffState;
    loia::FlatMap<loia::u64, loia::usize> prepare_channels(loia::Vec<ChannelEntry> &next);
    void resume_channels();

    InstrumentLabel instrument_label_;

    loia::String track_name_;
    loia::String id_;
    loia::String sound_id_;

    int min_pitch_a_ = 0;
    int max_pitch_a_ = 0;
    int min_pitch_p_ = 0;
    int max_pitch_p_ = 0;
    Interval transpose_;
    loia::String music_xml_id_;

    bool use_drumset_ = false;
    loia::Optional<loia::Box<Drumset>> drumset_;
    StringData string_data_;

    loia::Vec<NamedEventList> midi_actions_;
    loia::Vec<MidiArticulation> articulation_;
    loia::Vec<ChannelEntry> channel_;
    loia::FlatMap<loia::u64, loia::usize> channel_positions_;
    InstrumentOwnerRef owner_{};
    MasterScore *master_ = nullptr;
    loia::Vec<ClefTypeList> clef_type_;

    bool single_note_dynamics_ = false;

    Trait trait_;
    bool is_primary_ = false;

    GlissandoStyle glissando_style_ = GlissandoStyle::CHROMATIC;
};

struct InstrumentTimeline {
    using Rows = loia::FlatMap<int, InstrumentOwnerRef>;
    Rows at_tick;

    inline const InstrumentOwnerRef *at(int tick) const {
        auto it = at_tick.upper_bound(tick);
        return it == at_tick.begin() ? nullptr : &(--it)->second;
    }
};

struct InstrumentView {
    const Part &part;
    const InstrumentTimeline::Rows &rows;

    struct Iterator {
        const Part *part;
        InstrumentTimeline::Rows::const_iterator it;

        inline bool operator==(const Iterator &other) const { return it == other.it; }

        inline Iterator &operator++() {
            ++it;
            return *this;
        }

        loia::Pair<int, const Instrument *> operator*() const;
    };

    inline Iterator begin() const { return {&part, rows.begin()}; }

    inline Iterator end() const { return {&part, rows.end()}; }

    inline Iterator upper_bound(int tick) const { return {&part, rows.upper_bound(tick)}; }

    inline loia::usize size() const { return rows.size(); }

    inline bool empty() const { return rows.empty(); }
};

} // namespace engrave::score

export namespace engrave::score {

struct InstrumentChange final : TextBase {
    friend struct TxTraits<InstrumentChange>;
private:
    InstrumentChange(InstrumentChange &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::INSTRUMENT_CHANGE)

public:
    InstrumentChange(EngravingObject *parent);
    InstrumentChange(const Instrument &, EngravingObject *parent);
    InstrumentChange(const InstrumentChange &);

    inline Instrument *instrument() { return instrument_->get(); }

    inline const Instrument *instrument() const { return instrument_->get(); }

    inline void set_instrument(const Instrument &i) {
        before_write();
        **instrument_ = i;
    }

    inline void rebind_after_restore() noexcept {
        if (instrument_) instrument()->resume_channels();
    }

    inline void clear_dom_links_for_tx() noexcept {
        if (instrument_) (*instrument_)->detach_from_master();
        TextBase::clear_dom_links_for_tx();
    }

    loia::Vec<KeySig *> key_sigs(bool all = false) const;
    loia::Vec<Clef *> clefs() const;

    inline bool init() const { return init_; }

    inline void set_init(bool init) {
        before_write();
        init_ = init;
    }

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    PropertyValue property_default_impl(Pid) const;

    inline bool place_multiple_impl() const { return false; }

private:

    loia::Optional<loia::Box<Instrument>> instrument_;
    bool init_ = false; // Set if the instrument has been set by the user, as there is no other way to tell.
};

inline InstrumentChange *to_instrument_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_change());
    return static_cast<InstrumentChange *>(e);
}

inline const InstrumentChange *to_instrument_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_change());
    return static_cast<const InstrumentChange *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   InstrumentGenre
//---------------------------------------------------------

struct InstrumentGenre {
    loia::String id;
    loia::String name;

    inline InstrumentGenre() {}

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
};

//---------------------------------------------------------
//   InstrumentFamily
//---------------------------------------------------------

struct InstrumentFamily {
    loia::String id;
    loia::String name;

    inline InstrumentFamily() {}

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
};

//---------------------------------------------------------
//   InstrumentTemplate
//---------------------------------------------------------

struct InstrumentTemplate {
    InstrumentTemplate();
    InstrumentTemplate(const InstrumentTemplate &);
    InstrumentTemplate &operator=(const InstrumentTemplate &);

    loia::String id;
    loia::String sound_id;
    loia::String track_name;
    InstrumentLabel instrument_name;
    loia::String music_xml_id; ///< used in MusicXML 3.0
    loia::String description;  ///< a longer description of the instrument

    loia::usize staff_count = 0;
    int sequence_order = 0;

    Trait trait;

    int min_pitch_a = 0; // pitch range playable by an amateur
    int max_pitch_a = 0;
    int min_pitch_p = 0; // pitch range playable by professional
    int max_pitch_p = 0;

    Interval transpose; // for transposing instruments

    StaffGroup staff_group;
    const StaffType *staff_type_preset = nullptr;
    bool use_drumset = false;
    loia::Optional<loia::Box<Drumset>> drumset;

    StringData string_data;

    loia::Vec<NamedEventList> midi_actions;
    loia::Vec<MidiArticulation> midi_articulations;
    loia::Vec<InstrChannel> channel;
    loia::Vec<const InstrumentGenre *> genres; //; list of genres this instrument belongs to
    const InstrumentFamily *family = nullptr;  //; family the instrument belongs to

    ClefTypeList clef_types[::engrave::score::max_staves];
    int staff_lines[::engrave::score::max_staves];
    BracketType bracket[::engrave::score::max_staves]; // bracket type (NO_BRACKET)
    int bracket_span[::engrave::score::max_staves];
    loia::Array<bool, ::engrave::score::max_staves> barline_span{};
    bool small_staff[::engrave::score::max_staves];

    bool extended = false; // belongs to extended instrument set if true
    bool single_note_dynamics = false;

    loia::String group_id;

    GlissandoStyle glissando_style = GlissandoStyle::CHROMATIC;

    bool is_valid() const;

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
    ClefTypeList clef_type(staff_idx_t staff_idx) const;
    loia::String family_id() const;
    bool contains_genre(const loia::String &genre_id) const;

private:
    void inherit_from(const InstrumentTemplate &);
    void set_pitch_range(const loia::String &s, int &a, int &b) const;
    void link_genre(const loia::String &);
};

//---------------------------------------------------------
//   InstrumentGroup
//---------------------------------------------------------

struct InstrumentGroup {
    loia::String id;
    loia::String name;
    bool extended; // belongs to extended instruments set if true
    loia::Vec<loia::Box<InstrumentTemplate>> instrument_templates;
    void read(XmlReader &);

    inline InstrumentGroup() { extended = false; }
};

//---------------------------------------------------------
//   InstrumentIndex
//---------------------------------------------------------

struct InstrumentIndex {
    int group_index = 0;
    int instr_index = 0;
    loia::usize template_count = 0;
    const InstrumentTemplate *instr_template = nullptr;

    InstrumentIndex(int g, int i, const InstrumentTemplate *it);
};

struct InstrumentCatalog {
    InstrumentCatalog();
    ~InstrumentCatalog();

    InstrumentCatalog(const InstrumentCatalog &) = delete;
    InstrumentCatalog &operator=(const InstrumentCatalog &) = delete;

    loia::Vec<loia::Box<InstrumentGroup>> groups;
    loia::Vec<loia::Box<InstrumentGenre>> genres;
    loia::Vec<loia::Box<InstrumentFamily>> families;
    loia::Vec<MidiArticulation> articulations;
    loia::Vec<ScoreOrder> orders;
};

InstrumentCatalog &instrument_catalog();
extern bool load_instrument_templates(loia::StrView instr_templates_path);
extern const InstrumentTemplate *combined_template_search(const Instrument &instrument);
extern InstrumentIndex search_template_index_for_track_name(const loia::String &track_name);
extern InstrumentIndex search_template_index_for_id(const loia::String &id);
extern const InstrumentTemplate *search_template(const loia::String &name);
extern const InstrumentTemplate *search_template_for_music_xml_id(const loia::String &mxml_id);
extern const InstrumentTemplate *search_template_for_instr_name_list(const loia::Vec<loia::String> &name_list, bool use_drumset = false,
                                                                     bool case_sensitive = true);
extern const InstrumentTemplate *search_template_for_midi_program(int bank, int program, bool use_drumset = false);
extern const InstrumentGenre *search_instrument_genre(const loia::String &id);

extern ClefType default_clef(int patch);
} // namespace engrave::score

export namespace engrave::score {

struct TrackRange {
    track_idx_t start_track = engrave::base::nidx;
    track_idx_t end_track = engrave::base::nidx;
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
    friend struct TxTraits<Part>;
protected:
    Part(Part &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::PART)

public:
    static const Fraction main_instrument_tick;

    Part(Score *score = nullptr, ElementType type = ElementType::PART);
    Part(TxCopyTag, const Part &other);
    Part(const Part &) = delete;
    Part &operator=(const Part &) = delete;
    ~Part();

    inline void rebind_after_restore() noexcept {
        if (auto *i = primary_instrument()) i->resume_channels();
    }

    inline void clear_dom_links_for_tx() noexcept {
        if (primary_instrument_) (*primary_instrument_)->detach_from_master();
        staves_.clear();
        instruments_.at_tick.clear();
        harp_diagrams_.clear();
        string_tunings_.clear();
        shared_part_ = {};
        EngravingObject::clear_dom_links_for_tx();
    }

    inline Instrument *primary_instrument() noexcept { return primary_instrument_ ? primary_instrument_->get() : nullptr; }

    inline const Instrument *primary_instrument() const noexcept { return primary_instrument_ ? primary_instrument_->get() : nullptr; }

    Instrument *resolve_instrument(InstrumentOwnerRef ref);
    const Instrument *resolve_instrument(InstrumentOwnerRef ref) const;
    void update_instrument_ids();

    void init_from_instr_template(const InstrumentTemplate *);

    const engrave::base::ID &id() const;
    void set_id(const engrave::base::ID &id);

    loia::usize nstaves() const;
    loia::usize visible_staves_count() const;
    loia::usize layout_visible_staves_count() const;
    DomHandleRange<Staff> staves() const noexcept;

    inline const loia::Vec<StaffId> &staff_ids() const noexcept { return staves_; }

    loia::FlatSet<staff_idx_t> stave_idx_list() const;
    void append_staff(Staff *staff);
    void detach_staff(Staff *staff);
    void clear_staves();

    Staff *staff(staff_idx_t idx);
    const Staff *staff(staff_idx_t idx) const;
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

    inline void set_show(bool val) {
        before_write();
        show_ = val;
    }

    inline bool soloist() const { return soloist_; }

    inline void set_soloist(bool val) {
        before_write();
        soloist_ = val;
    }

    Instrument *instrument(Fraction = {-1, 1});
    const Instrument *instrument(Fraction = {-1, 1}) const;
    const Instrument *instrument_by_id(const loia::String &id) const;
    void set_instrument(loia::Box<Instrument>);
    void set_instrument(const Instrument &);
    void set_instrument_at(const InstrumentChange &, const Fraction &);
    void set_instrument_at(const StaffState &, const Fraction &);
    void remove_instrument(Instrument *, const Fraction &);

    inline InstrumentView instruments() const { return {*this, instruments_.at_tick}; }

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

    inline void set_hide_when_empty(AutoOnOff v) {
        before_write();
        hide_when_empty_ = v;
    }

    inline bool hide_staves_when_individually_empty() const { return hide_staves_when_individually_empty_; }

    inline void set_hide_staves_when_individually_empty(bool v) {
        before_write();
        hide_staves_when_individually_empty_ = v;
    }

    inline PreferSharpFlat prefer_sharp_flat() const { return prefer_sharp_flat_; }

    inline void set_prefer_sharp_flat(PreferSharpFlat v) {
        before_write();
        prefer_sharp_flat_ = v;
    }

    const Part *origin_part(track_idx_t track, const Fraction &tick) const;
    Part *origin_part(track_idx_t track, const Fraction &tick);

    inline SharedPart *shared_part() const noexcept { return resolve_dom_handle(score_, shared_part_); }

    inline SharedPartId shared_part_id() const noexcept { return shared_part_; }

    void set_shared_part(SharedPart *p);

private:
    friend struct TxAccess;
    friend struct SharedPart;

    static loia::String plain_part_name(const Instrument *instrument);

    loia::Optional<loia::Box<Instrument>> primary_instrument_;
    // Timed entries borrow from score annotations and follow their add/remove operations.
    InstrumentTimeline instruments_;
    loia::Vec<StaffId> staves_;
    engrave::base::ID id_ = ::engrave::score::invalid_id; ///< used for MusicXML import
    bool show_ = false;                                   ///< show part in partitur if true
    bool soloist_ = false;                                ///< used in score ordering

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
} // namespace engrave::score

export namespace engrave::score {
loia::String dump(const SharedTrackMap &map);

struct AuthoredStaveSharingState {
    SharedTrackMap user_track_map;
    bool is_reset = false;
    bool operator==(const AuthoredStaveSharingState &) const noexcept = default;
};

using AuthoredStaveSharingStates = loia::Vec<loia::Pair<Fraction, AuthoredStaveSharingState>>;

struct SharedPart final : Part {
private:
    DECLARE_CLASSOF(ElementType::SHARED_PART)

public:
    SharedPart(Score *score);

    inline SharedPart(TxCopyTag, const SharedPart &other)
        : Part(TxCopyTag{}, other), is_same_instruments_(other.is_same_instruments_), authored_states_(other.authored_states_),
          enabled_(other.enabled_), origin_parts_(other.origin_parts_) {}

    inline void clear_dom_links_for_tx() noexcept {
        origin_parts_.clear();
        Part::clear_dom_links_for_tx();
    }

    void add_origin_part(Part *p, loia::usize position = engrave::base::nidx);
    void remove_origin_part(Part *p);

    loia::Vec<Part *> origin_parts() const;

    inline const loia::Vec<PartId> &origin_part_ids() const noexcept { return origin_parts_; }

    Part *mapped_or_first_origin(track_idx_t shared_track, const Fraction &tick) const;
    Part *origin_part_for_staff(staff_idx_t shared_staff_idx, const Fraction &tick) const;

    loia::String part_name_impl() const;

    PropertyValue get_property_impl(Pid pid) const;
    PropertyValue property_default_impl(Pid pid) const;
    bool set_property_impl(Pid pid, const PropertyValue &v);

    bool enabled() const;
    bool show_impl() const;

    const SharedTrackMap &track_map_at_tick(const Fraction &tick) const;
    const RenderedStaveSharingState *rendered_state_at_tick(const Fraction &tick) const;
    const RenderedStaveSharingStates &rendered_states() const;

    inline const AuthoredStaveSharingStates &authored_states() const { return authored_states_; }

    const AuthoredStaveSharingState *exact_authored_state(const Fraction &tick) const;
    void set_authored_state(const Fraction &tick, AuthoredStaveSharingState state);
    void remove_authored_state(const Fraction &tick);
    void insert_time_shared(const Fraction &tick, const Fraction &len);

    bool is_same_instruments_at_tick(const Fraction &tick);
    bool is_same_instruments_at_tick(const Fraction &tick) const;

    inline bool is_same_instruments() const { return is_same_instruments_; }

private:
    Part *mapped_origin_part(track_idx_t shared_track, const Fraction &tick) const;

    void compute_is_same_instruments();
    bool is_same_instruments_ = true;

    AuthoredStaveSharingStates authored_states_;
    bool enabled_ = true;
    loia::Vec<PartId> origin_parts_;
};

inline SharedPart *to_shared_part(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_shared_part());
    return static_cast<SharedPart *>(e);
}

inline const SharedPart *to_shared_part(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_shared_part());
    return static_cast<const SharedPart *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
enum struct StaffStateType : char { INSTRUMENT, TYPE, VISIBLE, INVISIBLE };

//---------------------------------------------------------
//   @@ StaffState
//---------------------------------------------------------

struct StaffState final : EngravingItem {
    friend struct TxTraits<StaffState>;
private:
    StaffState(StaffState &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::STAFF_STATE)

public:

    ~StaffState();

    inline void rebind_after_restore() noexcept { instrument()->resume_channels(); }

    inline void clear_dom_links_for_tx() noexcept {
        if (instrument_) instrument()->detach_from_master();
        EngravingItem::clear_dom_links_for_tx();
    }

    void set_staff_state_type(const loia::String &);

    inline void set_staff_state_type(StaffStateType st) {
        before_write();
        staff_state_type_ = st;
    }

    inline StaffStateType staff_state_type() const { return staff_state_type_; }

    loia::String staff_state_type_name() const;

    inline Instrument *instrument() { return instrument_->get(); }

    inline const Instrument *instrument() const { return instrument_->get(); }

    inline void set_instrument(const Instrument *i) {
        before_write();
        **instrument_ = *i;
    }

    inline void set_instrument(const Instrument &&i) {
        before_write();
        **instrument_ = i;
    }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    struct LayoutData : public EngravingItem::LayoutData {
        double lw = 0.0;
        engrave::base::draw::PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(StaffState)

private:

    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    StaffState(DummyParentOr<EngravingItem> parent);
    StaffState(const StaffState &);

    StaffStateType staff_state_type_ = StaffStateType::INVISIBLE;

    loia::Optional<loia::Box<Instrument>> instrument_;
};

inline StaffState *to_staff_state(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_state());
    return static_cast<StaffState *>(e);
}

inline const StaffState *to_staff_state(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_state());
    return static_cast<const StaffState *>(e);
}
} // namespace engrave::score
