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
#include <loia/flat_set.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/midicoreevent.h"
#include "clef.h"
#include "global/containers.h"
#include "interval.h"
#include "notifier.h"
#include "stafflabel.h"
#include "stringdata.h"

namespace mu::engraving {
struct ChannelListener;
struct Drumset;
struct InstrumentTemplate;
struct MasterScore;
struct Part;
struct StringData;
struct Synthesizer;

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

    enum class A : char { HBANK, LBANK, PROGRAM, VOLUME, PAN, CHORUS, REVERB, INIT_COUNT };

    enum class Prop : char { VOLUME, PAN, CHORUS, REVERB, NAME, PROGRAM, BANK, COLOR, SYNTI, CHANNEL, USER_BANK_CONTROL };

    loia::Vec<MidiCoreEvent> &init_list() const;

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

    inline void add_to_init(const MidiCoreEvent &e) { init_.push_back(e); }

    inline void set_must_update_init(bool arg) { must_update_init_ = arg; }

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

    void update_init_list() const;

    inline bool operator==(const InstrChannel &c) const noexcept { return (name_ == c.name_) && (channel_ == c.channel_); }

    void add_listener(ChannelListener *l);
    void remove_listener(ChannelListener *l);

    void switch_expressive(Synthesizer *synth, bool expressive, bool force = false);

    inline void set_notify_about_changed_enabled(bool arg) { notify_about_changed_enabled_ = arg; }

private:
    inline void fire_property_changed(InstrChannel::Prop prop) {
        if (notify_about_changed_enabled_) {
            notifier_.notify(prop);
        }
    }

    Notifier<InstrChannel::Prop> notifier_;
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
    bool user_bank_controller_ = false; // if the user has changed the bank controller as opposed to switchExpressive
    //bool _switchedToExpressive = false;   // if the patch has been automatically switched to an expr variant

    mutable loia::Vec<MidiCoreEvent> init_;
    mutable bool must_update_init_ = true;
};

//---------------------------------------------------------
//   ChannelListener
//---------------------------------------------------------

struct ChannelListener : Listener<InstrChannel::Prop> {
public:
    virtual void property_changed(InstrChannel::Prop property) = 0;

    inline void set_notifier(InstrChannel *ch) {
        Listener::set_notifier(nullptr);
        if (ch) {
            ch->add_listener(this);
        }
    }

private:
    inline void receive(InstrChannel::Prop prop) override { property_changed(prop); }
};

//---------------------------------------------------------
//   PartChannelSettingsLink
//---------------------------------------------------------

struct PartChannelSettingsLink final : private ChannelListener {
    PartChannelSettingsLink() = default;
    PartChannelSettingsLink(InstrChannel *main, InstrChannel *bound, bool excerpt);
    PartChannelSettingsLink(const PartChannelSettingsLink &) = delete;
    PartChannelSettingsLink(PartChannelSettingsLink &&) noexcept;
    PartChannelSettingsLink &operator=(const PartChannelSettingsLink &) = delete;
    PartChannelSettingsLink &operator=(PartChannelSettingsLink &&) noexcept;

    inline InstrChannel *bound_channel() const { return bound_lifetime_.notifier() ? bound_ : nullptr; }

    friend void swap(PartChannelSettingsLink &, PartChannelSettingsLink &) noexcept;

private:

    static void apply_property(InstrChannel::Prop p, const InstrChannel *from, InstrChannel *to);
    void property_changed(InstrChannel::Prop p) override;

    InstrChannel *main_ = nullptr;

    // Either endpoint can be destroyed before a MIDI mapping is rebuilt.
    struct BoundChannelListener : ChannelListener {
        inline void property_changed(InstrChannel::Prop) override {}
    } bound_lifetime_;

    InstrChannel *bound_ = nullptr;
    bool excerpt_ = false;
};

//---------------------------------------------------------
//   Trait
//---------------------------------------------------------

enum class TraitType : unsigned char { UNKNOWN, TUNING, TRANSPOSITION, COURSE };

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

struct Instrument {
    Instrument(loia::String id = loia::String());
    Instrument(const Instrument &);
    ~Instrument();

    NamedEventList *midi_action(const loia::String &s, int channel) const;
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

    inline InstrChannel *channel(int idx) { return muse::value(channel_, idx); }

    inline const InstrChannel *channel(int idx) const { return muse::value(channel_, idx); }

    InstrChannel *playback_channel(int idx, MasterScore *);
    const InstrChannel *playback_channel(int idx, const MasterScore *) const;
    loia::usize cleff_type_count() const;
    ClefTypeList clef_type(loia::usize staff_idx) const;
    void set_clef_type(loia::usize staff_idx, const ClefTypeList &c);

    inline const loia::Vec<NamedEventList> &midi_actions() const { return midi_actions_; }

    inline void add_midi_action(const NamedEventList &l) { midi_actions_.push_back(l); }

    inline const loia::Vec<MidiArticulation> &articulation() const { return articulation_; }

    inline void add_midi_articulation(const MidiArticulation &a) { articulation_.push_back(a); }

    inline const loia::Vec<InstrChannel *> &channel() const { return channel_; }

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
    void switch_expressive(MasterScore *score, Synthesizer *synth, bool expressive, bool force = false);

    bool is_vocal_instrument() const;
    bool is_normally_multi_stave_instrument() const;

    GlissandoStyle glissando_style() const;
    void set_glissando_style(GlissandoStyle style);

private:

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
    loia::Vec<InstrChannel *> channel_; // at least one entry
    loia::Vec<ClefTypeList> clef_type_;

    bool single_note_dynamics_ = false;

    Trait trait_;
    bool is_primary_ = false;

    mutable loia::String family_cache_;
    mutable loia::String group_cache_;

    GlissandoStyle glissando_style_ = GlissandoStyle::CHROMATIC;
};

//---------------------------------------------------------
//   InstrumentList
//---------------------------------------------------------

struct InstrumentList : loia::FlatMap<int, Instrument *> {

public:
    inline InstrumentList() {}

    const Instrument *instrument(int tick) const;
    Instrument *instrument(int tick);
    void set_instrument(Instrument *, int tick);
    bool contains(const loia::String &instrument_id) const;

private:

    static Instrument default_instrument;
};
} // namespace mu::engraving
