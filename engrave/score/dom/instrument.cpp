module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_instrument;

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
import :text;
import :staff;
import :parts;
import :page_layout;
import :score;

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

using namespace engrave::score;

namespace engrave::score {
//: Channel name for otherwise unnamed channels
const char *InstrChannel::default_name = "normal";
const char *InstrChannel::harmony_name = "harmony";
const char *InstrChannel::palm_mute_name = "palmmute";

//---------------------------------------------------------
//   operator
//---------------------------------------------------------

bool MidiArticulation::operator==(const MidiArticulation &i) const noexcept {
    return (i.name == name) && (i.velocity == velocity) && (i.gate_time == gate_time);
}

//---------------------------------------------------------
//   Instrument
//---------------------------------------------------------

Instrument::Instrument(loia::String id) {
    id_ = id;
    auto channel = loia::make_box<InstrChannel>();
    channel->set_name(loia::String(InstrChannel::default_name));
    append_channel(loia::move(channel));

    min_pitch_a_ = ::engrave::score::min_pitch;
    max_pitch_a_ = ::engrave::score::max_pitch;
    min_pitch_p_ = ::engrave::score::min_pitch;
    max_pitch_p_ = ::engrave::score::max_pitch;
    use_drumset_ = false;
    single_note_dynamics_ = true;
}

Instrument::Instrument(const Instrument &i) { *this = i; }

void Instrument::operator=(const Instrument &i) {
    if (this == &i) {
        return;
    }

    const bool restoring = EngravingObject::is_tx_snapshot_active();
    loia::Vec<ChannelEntry> channels;
    channels.reserve(i.channel_.size());
    for (const auto &entry : i.channel_) {
        channels.push_back({restoring ? entry.serial : issue_entry_serial(), loia::make_box<InstrChannel>(*entry.value)});
    }

    if (!restoring && id_ != i.id_) clear_channels();
    id_ = i.id_;
    sound_id_ = i.sound_id_;
    instrument_label_ = i.instrument_label_;
    track_name_ = i.track_name_;
    min_pitch_a_ = i.min_pitch_a_;
    max_pitch_a_ = i.max_pitch_a_;
    min_pitch_p_ = i.min_pitch_p_;
    max_pitch_p_ = i.max_pitch_p_;
    transpose_ = i.transpose_;
    music_xml_id_ = i.music_xml_id_;
    string_data_ = i.string_data_;
    midi_actions_ = i.midi_actions_;
    articulation_ = i.articulation_;
    single_note_dynamics_ = i.single_note_dynamics_;
    clef_type_ = i.clef_type_;
    trait_ = i.trait_;
    glissando_style_ = i.glissando_style_;

    set_drumset(i.drumset());
    use_drumset_ = i.use_drumset_;
    if (restoring) {
        is_primary_ = i.is_primary_;
        owner_ = i.owner_;
        master_ = i.master_;
    }
    channel_positions_ = prepare_channels(channels);
    channel_ = loia::move(channels);
    if (!restoring) resume_channels();
}

Instrument::~Instrument() {
    if (master_ && Score::is_alive(master_) && !master_->is_tearing_down() && !EngravingObject::is_tx_snapshot_active()) {
        for (const auto &entry : channel_) {
            master_->suspend_channel({owner_, entry.serial}, nullptr);
        }
    }
}

void Instrument::assign_owner(EngravingObject &owner, InstrumentOwnerKind kind) {
    owner_ = {kind, owner.dom_id()};
    master_ = owner.score() ? owner.master_score() : nullptr;
}

loia::FlatMap<loia::u64, loia::usize> Instrument::prepare_channels(loia::Vec<ChannelEntry> &next) {
    // Keep the identity of each name and occurrence across settings replacement.
    // An explicit erase and append always issues a fresh identity.
    loia::FlatMap<loia::u64, loia::usize> positions;
    for (loia::usize i = 0; i < next.size(); ++i) {
        auto &entry = next[i];
        for (const auto &old : channel_) {
            if (old.value->name() != entry.value->name() || positions.contains(old.serial)) continue;
            entry.serial = old.serial;
            break;
        }
        positions.emplace(entry.serial, i);
    }
    if (master_) {
        for (const auto &old : channel_) {
            const auto pos = positions.find(old.serial);
            master_->suspend_channel({owner_, old.serial}, pos == positions.end() ? nullptr : next[pos->second].value.get());
        }
    }
    return positions;
}

void Instrument::resume_channels() {
    if (!master_) return;
    for (auto &entry : channel_) master_->resume_channel({owner_, entry.serial}, entry.value.get());
}

InstrChannel *ChannelRef::resolve(DomPoolStore &pool) const noexcept {
    auto *instrument = owner.resolve(pool);
    return instrument ? instrument->resolve_channel(serial) : nullptr;
}

const InstrChannel *ChannelRef::resolve(const DomPoolStore &pool) const noexcept {
    const auto *instrument = owner.resolve(pool);
    return instrument ? instrument->resolve_channel(serial) : nullptr;
}

InstrChannel *Instrument::resolve_channel(loia::u64 serial) {
    auto it = channel_positions_.find(serial);
    return it == channel_positions_.end() ? nullptr : channel_[it->second].value.get();
}

const InstrChannel *Instrument::resolve_channel(loia::u64 serial) const {
    auto it = channel_positions_.find(serial);
    return it == channel_positions_.end() ? nullptr : channel_[it->second].value.get();
}

void Instrument::append_channel(loia::Box<InstrChannel> channel) {
    const auto serial = issue_entry_serial();
    channel_positions_.emplace(serial, channel_.size());
    channel_.push_back({serial, loia::move(channel)});
}

void Instrument::remove_channel(InstrChannel *channel) {
    for (loia::usize i = 0; i < channel_.size(); ++i) {
        if (channel_[i].value.get() != channel) continue;
        if (master_) master_->suspend_channel(channel_ref(i), nullptr);
        channel_positions_.erase(channel_[i].serial);
        channel_.erase(channel_.begin() + i);
        for (; i < channel_.size(); ++i) channel_positions_[channel_[i].serial] = i;
        return;
    }
}

void Instrument::clear_channels() {
    if (master_) {
        for (const auto &entry : channel_) master_->suspend_channel({owner_, entry.serial}, nullptr);
    }
    channel_.clear();
    channel_positions_.clear();
}

loia::String Instrument::recognize_music_xml_id() const {
    // Return a MusicXML "Sound ID", which is essentially an instrument ID.
    // See https://github.com/w3c/musicxml/blob/gh-pages/schema/sounds.xml
    static const loia::String default_music_xml_id("keyboard.piano");
    static const loia::String default_music_xml_percussion_id("drum.group"); // our General MIDI Percussion

    loia::Vec<loia::String> name_list;
    name_list.reserve(3);

    name_list.push_back(track_name_);
    name_list.push_back(instrument_label_.long_name());
    name_list.push_back(instrument_label_.short_name());

    const InstrumentTemplate *tmpl_by_name = engrave::score::search_template_for_instr_name_list(name_list, use_drumset_);

    if (tmpl_by_name && !tmpl_by_name->music_xml_id.empty()) {
        return tmpl_by_name->music_xml_id;
    }

    const InstrChannel *channel = this->channel(0);

    if (!channel) {
        return default_music_xml_id;
    }

    const InstrumentTemplate *tmpl_midi_program =
        engrave::score::search_template_for_midi_program(channel->bank(), channel->program(), use_drumset_);

    if (tmpl_midi_program && !tmpl_midi_program->music_xml_id.empty()) {
        return tmpl_midi_program->music_xml_id;
    }

    return use_drumset_ ? default_music_xml_percussion_id : default_music_xml_id;
}

loia::String Instrument::recognize_id() const {
    // When reading a score created with pre-3.6, MuseScore's instrument ID
    // isn't saved in the score file, so we must try to guess the ID based on
    // the MusicXML ID, which is saved. However, MusicXML IDs are not unique,
    // so we must also consider other data to find the best match, preferring
    // more generic instruments when there's a tie.

    // In these cases, the best and/or most generic match is already known,
    // and we don't want to risk returning something else.
    if (music_xml_id_ == "drum.group") {
        return "percussion-synthesizer"; // General MIDI Percussion (most generic kit)
    } else if (music_xml_id_ == "drum.group.set") {
        return "drumset"; // Large Drum Kit (most generic drum kit)
    } else if (music_xml_id_.starts_with("mdl.")) {
        // Use fixed mapping for MDL1 instruments to ensure we get the
        // marching versions (e.g. "marching-snare" and not "snare-drum").
        // See https://github.com/musescore/mdl/blob/master/resources/instruments/mdl_1_3_0.xml
        if (music_xml_id_ == "mdl.drum.snare-drum") {
            return "marching-snare";
        } else if (music_xml_id_ == "mdl.drum.tenor-drum") {
            return "marching-tenor-drums";
        } else if (music_xml_id_ == "mdl.drum.bass-drum") {
            return "marching-bass-drums";
        } else if (music_xml_id_ == "mdl.metal.cymbal.crash") {
            return "marching-cymbals";
        } else if (music_xml_id_ == "mdl.drum.group.set") {
            return "drumset";
        }
    }

    // Several instruments have MusicXML ID "strings.group". Let's use the
    // value of controller 32 of the "arco" channel to distinguish them.
    const loia::String arco = loia::String("arco");
    const bool group_hack = music_xml_id_ == "strings.group";
    const int idxref = channel_idx(arco);
    const int val32ref = (idxref < 0) ? -1 : channel(idxref)->bank();

    // For other instruments, consider how closely the instrument data
    // matches each of our templates. Use the ID that gives the best match.
    loia::String fallback;       // ID that gave the best match so far
    int best_match_strength = 0; // higher when ID is a better match

    for (const auto &g : instrument_catalog().groups) {
        for (const auto &entry_box : g->instrument_templates) {
            const auto *it = entry_box.get();
            if (it->music_xml_id != music_xml_id_) {
                continue;
            }
            if (group_hack) {
                if (fallback.empty()) {
                    // Instrument "Strings" doesn't have bank defined so
                    // if no "strings.group" instrument with requested bank
                    // is found, assume "Strings".
                    fallback = it->id;
                }
                for (const InstrChannel &chan : it->channel) {
                    if ((chan.name() == arco) && (chan.bank() == val32ref)) {
                        return it->id;
                    }
                }
            } else {
                int match_strength = 0 + ((min_pitch_p() == it->min_pitch_p) ? 1 : 0) + ((min_pitch_a() == it->min_pitch_a) ? 1 : 0) +
                                     ((max_pitch_a() == it->max_pitch_a) ? 1 : 0) + ((max_pitch_p() == it->max_pitch_p) ? 1 : 0);
                const int perfect_match_strength = 4;
                LOIA_DEBUG_ASSERT(match_strength <= perfect_match_strength);
                if (fallback.empty() || match_strength > best_match_strength) {
                    // Set a fallback ID or update it because we've found a better one.
                    fallback = it->id;
                    best_match_strength = match_strength;
                    if (best_match_strength == perfect_match_strength) {
                        break; // stop looking for matches
                    }
                } else if ((match_strength == best_match_strength) && (it->id.size() < fallback.size())) {
                    // Update fallback ID because we've found a shorter one that is equally good.
                    // Shorter IDs tend to correspond to more generic instruments (e.g. "piano"
                    // vs. "grand-piano") so it's better to use a shorter one if unsure.
                    fallback = it->id;
                }
            }
        }
    }

    if (!fallback.empty()) {
        return fallback;
    }

    return use_drumset_ ? "percussion-synthesizer" // General MIDI Percussion (most generic kit)
                          :
                          "piano";
}

int Instrument::recognize_midi_program() const {
    const InstrumentTemplate *tp = search_template(id_);

    if (tp && !tp->channel.empty() && tp->channel[0].program() >= 0) {
        return tp->channel[0].program();
    }

    return 0;
}

//---------------------------------------------------------
//   action
//---------------------------------------------------------

const NamedEventList *Instrument::midi_action(const loia::String &s, int channel_idx) const {
    // first look in channel list

    for (const NamedEventList &a : channel_[channel_idx].value->midi_actions) {
        if (s == a.name) {
            return &a;
        }
    }

    for (const NamedEventList &a : midi_actions_) {
        if (s == a.name) {
            return &a;
        }
    }
    return 0;
}

//---------------------------------------------------------
//   Channel
//---------------------------------------------------------

InstrChannel::InstrChannel() {
    synti_ = "Fluid"; // default synthesizer
    channel_ = -1;
    program_ = -1;
    bank_ = 0;
    volume_ = ::engrave::score::InstrChannel::default_volume;
    pan_ = 64; // actually 63.5 for center
    chorus_ = 0;
    reverb_ = 0;
    color_ = ::engrave::score::InstrChannel::default_color;
}

//---------------------------------------------------------
//   setVolume
//---------------------------------------------------------

void InstrChannel::set_volume(char value) {
    if (volume_ != value) {
        volume_ = value;
        fire_property_changed(Prop::VOLUME);
    }
}

//---------------------------------------------------------
//   setPan
//---------------------------------------------------------

void InstrChannel::set_pan(char value) {
    if (pan_ != value) {
        pan_ = value;
        fire_property_changed(Prop::PAN);
    }
}

//---------------------------------------------------------
//   setChorus
//---------------------------------------------------------

void InstrChannel::set_chorus(char value) {
    if (chorus_ != value) {
        chorus_ = value;
        fire_property_changed(Prop::CHORUS);
    }
}

//---------------------------------------------------------
//   setReverb
//---------------------------------------------------------

void InstrChannel::set_reverb(char value) {
    if (reverb_ != value) {
        reverb_ = value;
        fire_property_changed(Prop::REVERB);
    }
}

//---------------------------------------------------------
//   setName
//---------------------------------------------------------

void InstrChannel::set_name(const loia::String &value) {
    if (name_ != value) {
        name_ = value;
        fire_property_changed(Prop::NAME);
    }
}

//---------------------------------------------------------
//   setSynti
//---------------------------------------------------------

void InstrChannel::set_synti(const loia::String &value) {
    if (synti_ != value) {
        synti_ = value;
        fire_property_changed(Prop::SYNTI);
    }
}

//---------------------------------------------------------
//   setColor
//---------------------------------------------------------

void InstrChannel::set_color(int value) {
    if (color_ != value) {
        color_ = value;
        fire_property_changed(Prop::COLOR);
    }
}

//---------------------------------------------------------
//   setProgram
//---------------------------------------------------------

void InstrChannel::set_program(int value) {
    if (program_ != value) {
        program_ = value;
        fire_property_changed(Prop::PROGRAM);
    }
}

//---------------------------------------------------------
//   setBank
//---------------------------------------------------------

void InstrChannel::set_bank(int value) {
    if (bank_ != value) {
        bank_ = value;
        fire_property_changed(Prop::BANK);
    }
}

//---------------------------------------------------------
//   setChannel
//---------------------------------------------------------

void InstrChannel::set_channel(int value) {
    if (channel_ != value) {
        channel_ = value;
        fire_property_changed(Prop::CHANNEL);
    }
}

//---------------------------------------------------------
//   setUserBankController
//---------------------------------------------------------

void InstrChannel::set_user_bank_controller(bool val) {
    if (user_bank_controller_ != val) {
        user_bank_controller_ = val;
        fire_property_changed(Prop::USER_BANK_CONTROL);
    }
}

//---------------------------------------------------------
//   initList
//---------------------------------------------------------

loia::Vec<MidiCoreEvent> InstrChannel::init_list() const {
    loia::Vec<MidiCoreEvent> events;
    events.resize(int(A::INIT_COUNT));
    MidiCoreEvent e;
    if (program_ != -1) {
        e.set_type(ME_CONTROLLER);
        e.set_data_a(CTRL_PROGRAM);
        e.set_data_b(program_);
        events[int(A::PROGRAM)] = e;
    }

    e.set_data(ME_CONTROLLER, CTRL_HBANK, (bank_ >> 7) & 0x7f);
    events[int(A::HBANK)] = e;

    e.set_data(ME_CONTROLLER, CTRL_LBANK, bank_ & 0x7f);
    events[int(A::LBANK)] = e;

    e.set_data(ME_CONTROLLER, CTRL_VOLUME, volume());
    events[int(A::VOLUME)] = e;

    e.set_data(ME_CONTROLLER, CTRL_PANPOT, pan());
    events[int(A::PAN)] = e;

    e.set_data(ME_CONTROLLER, CTRL_CHORUS_SEND, chorus());
    events[int(A::CHORUS)] = e;

    e.set_data(ME_CONTROLLER, CTRL_REVERB_SEND, reverb());
    events[int(A::REVERB)] = e;
    events.append_range(extra_init_.as_span());
    return events;
}

InstrChannel::Subscriptions::~Subscriptions() {
    for (auto *entry : entries) entry->channel = nullptr;
}

InstrChannel::Subscription::~Subscription() { bind(nullptr); }

void InstrChannel::Subscription::bind(InstrChannel *next) noexcept {
    if (channel == next) return;
    if (channel) {
        channel->subscriptions_.entries.erase_if([this](Subscription *entry) noexcept { return entry == this; });
    }
    channel = next;
    if (channel) channel->subscriptions_.entries.push_back(this);
}

void InstrChannel::fire_property_changed(Prop prop) {
    if (!notify_about_changed_enabled_) return;
    for (auto *entry : subscriptions_.entries) {
        if (entry->receiver) entry->receiver->property_changed(prop);
    }
}

PartChannelSettingsLink::PartChannelSettingsLink(InstrChannel *main, InstrChannel *bound, bool excerpt) : excerpt_(excerpt) {
    main_.bind(main);
    bound_.bind(bound);
}

PartChannelSettingsLink::PartChannelSettingsLink(PartChannelSettingsLink &&other) noexcept { swap(*this, other); }

//---------------------------------------------------------
//   PartChannelSettingsLink::operator=
//---------------------------------------------------------

PartChannelSettingsLink &PartChannelSettingsLink::operator=(PartChannelSettingsLink &&other) noexcept {
    if (this != &other) {
        swap(*this, other);
    }
    return *this;
}

//---------------------------------------------------------
//   swap
//---------------------------------------------------------

void swap(PartChannelSettingsLink &l1, PartChannelSettingsLink &l2) noexcept {
    // Keep each receiver attached to its enclosing link as the endpoints change.
    auto *main = l1.main_.channel;
    auto *bound = l1.bound_.channel;
    l1.main_.bind(l2.main_.channel);
    l2.main_.bind(main);
    l1.bound_.bind(l2.bound_.channel);
    l2.bound_.bind(bound);
    loia::swap(l1.excerpt_, l2.excerpt_);
}

//---------------------------------------------------------
//   PartChannelSettingsLink::applyProperty
//---------------------------------------------------------

void PartChannelSettingsLink::apply_property(InstrChannel::Prop p, const InstrChannel *from, InstrChannel *to) {
    switch (p) {
        case InstrChannel::Prop::VOLUME: to->set_volume(from->volume()); break;
        case InstrChannel::Prop::PAN: to->set_pan(from->pan()); break;
        case InstrChannel::Prop::CHORUS: to->set_chorus(from->chorus()); break;
        case InstrChannel::Prop::REVERB: to->set_reverb(from->reverb()); break;
        case InstrChannel::Prop::NAME: to->set_name(from->name()); break;
        case InstrChannel::Prop::PROGRAM: to->set_program(from->program()); break;
        case InstrChannel::Prop::BANK: to->set_bank(from->bank()); break;
        case InstrChannel::Prop::COLOR: to->set_color(from->color()); break;
        case InstrChannel::Prop::SYNTI: to->set_synti(from->synti()); break;
        case InstrChannel::Prop::CHANNEL: to->set_channel(from->channel()); break;
        case InstrChannel::Prop::USER_BANK_CONTROL: to->set_user_bank_controller(from->user_bank_controller()); break;
    }
}

//---------------------------------------------------------
//   PartChannelSettingsLink::propertyChanged
//---------------------------------------------------------

void PartChannelSettingsLink::property_changed(InstrChannel::Prop p) {
    if (auto *channel = bound_channel()) {
        apply_property(p, main_.channel, channel);
    }
}

//---------------------------------------------------------
//   channelIdx
//---------------------------------------------------------

int Instrument::channel_idx(const loia::String &s) const {
    int idx = 0;
    for (const InstrChannel *a : channel()) {
        if (a->name().empty() && s == InstrChannel::default_name) {
            return idx;
        }
        if (s == a->name()) {
            return idx;
        }
        ++idx;
    }
    return -1;
}

//---------------------------------------------------------
//   getVelocityMultiplier
//---------------------------------------------------------

double Instrument::get_velocity_multiplier(const loia::String &name) const {
    for (const MidiArticulation &a : articulation_) {
        if (a.name == name) {
            return double(a.velocity) / 100;
        }
    }
    return 1;
}

//---------------------------------------------------------
//   updateGateTime
//---------------------------------------------------------

void Instrument::update_gate_time(int *gate_time, const loia::String &name) const {
    for (const MidiArticulation &a : articulation_) {
        if (a.name == name) {
            // Imagine ["staccato", "accent"] articulations
            // accent will override the gate time,
            // so we have to take the minimum value from all articulations
            *gate_time = loia::min(*gate_time, a.gate_time);
            break;
        }
    }
}

bool Instrument::is_vocal_instrument() const {
    loia::String instrument_family = family();
    return instrument_family == "voices" || instrument_family == "voice-groups";
}

bool Instrument::is_normally_multi_stave_instrument() const {
    loia::String instrument_family = family();
    return instrument_family == "keyboards" || instrument_family == "organs" || instrument_family == "keyboard-percussion" ||
           instrument_family == "harps" || instrument_family == "accordions";
}

GlissandoStyle Instrument::glissando_style() const { return glissando_style_; }

void Instrument::set_glissando_style(GlissandoStyle style) { glissando_style_ = style; }

//---------------------------------------------------------
//   operator==
//---------------------------------------------------------

bool Instrument::operator==(const Instrument &i) const {
    bool equal = i.instrument_label_ == instrument_label_;
    equal &= i.track_name_ == track_name_;
    equal &= i.id_ == id_;
    equal &= i.sound_id_ == sound_id_;
    equal &= i.music_xml_id_ == music_xml_id_;

    equal &= i.min_pitch_a_ == min_pitch_a_;
    equal &= i.max_pitch_a_ == max_pitch_a_;
    equal &= i.min_pitch_p_ == min_pitch_p_;
    equal &= i.max_pitch_p_ == max_pitch_p_;
    equal &= i.transpose_.diatonic == transpose_.diatonic;
    equal &= i.transpose_.chromatic == transpose_.chromatic;

    equal &= i.use_drumset_ == use_drumset_;
    if (i.drumset_ && drumset_) {
        equal &= **i.drumset_ == **drumset_;
    } else {
        equal &= i.drumset_.has_value() == drumset_.has_value();
    }
    equal &= *i.string_data() == *string_data();

    equal &= i.midi_actions_ == midi_actions_;
    equal &= i.articulation_ == articulation_;

    if (i.channel_.size() == channel_.size()) {
        for (loia::usize cur = 0; cur < channel_.size(); cur++) {
            if (*i.channel_[cur].value != *channel_[cur].value) {
                return false;
            }
        }
    } else {
        return false;
    }

    equal &= i.clef_type_ == clef_type_;

    equal &= i.single_note_dynamics_ == single_note_dynamics_;

    return equal;
}

//---------------------------------------------------------
//   isDifferentInstrument
///   Checks if the passed instrument is a different instrument.
///   Does not compare channels.
//---------------------------------------------------------

bool Instrument::is_different_instrument(const Instrument &i) const { return *this != i; }

loia::String Instrument::family() const {
    const auto search = search_template_index_for_id(id_);
    return search.instr_template ? search.instr_template->family_id() : loia::String{};
}

loia::String Instrument::group() const {
    const auto search = search_template_index_for_id(id_);
    return search.instr_template ? search.instr_template->group_id : loia::String{};
}

//---------------------------------------------------------
//   setUseDrumset
//---------------------------------------------------------

void Instrument::set_use_drumset(bool val) {
    use_drumset_ = val;
    if (val && !drumset_) {
        drumset_ = loia::make_box<Drumset>(*sm_drumset);
    }
}

//---------------------------------------------------------
//   setDrumset
//---------------------------------------------------------

void Instrument::set_drumset(const Drumset *ds) {
    if (ds) {
        drumset_ = loia::make_box<Drumset>(*ds);
    } else {
        drumset_.reset();
    }
    use_drumset_ = ds != nullptr;
}

loia::usize Instrument::cleff_type_count() const { return clef_type_.size(); }

//---------------------------------------------------------
//   clefType
//---------------------------------------------------------

ClefTypeList Instrument::clef_type(loia::usize staff_idx) const {
    if (staff_idx >= clef_type_.size()) {
        if (clef_type_.empty()) {
            return ClefTypeList();
        }
        return clef_type_[0];
    }
    return clef_type_[staff_idx];
}

//---------------------------------------------------------
//   setClefType
//---------------------------------------------------------

void Instrument::set_clef_type(loia::usize staff_idx, const ClefTypeList &c) {
    while (clef_type_.size() <= staff_idx) {
        clef_type_.push_back(ClefTypeList());
    }
    clef_type_[staff_idx] = c;
}

//---------------------------------------------------------
//   minPitchP
//---------------------------------------------------------

int Instrument::min_pitch_p() const { return min_pitch_p_; }

//---------------------------------------------------------
//   maxPitchP
//---------------------------------------------------------

int Instrument::max_pitch_p() const { return max_pitch_p_; }

//---------------------------------------------------------
//   minPitchA
//---------------------------------------------------------

int Instrument::min_pitch_a() const { return min_pitch_a_; }

//---------------------------------------------------------
//   maxPitchA
//---------------------------------------------------------

int Instrument::max_pitch_a() const { return max_pitch_a_; }

//---------------------------------------------------------
//   musicXmlId
//---------------------------------------------------------

loia::String Instrument::music_xml_id() const { return music_xml_id_; }

//---------------------------------------------------------
//   instrument
//---------------------------------------------------------

loia::String Instrument::track_name() const { return track_name_; }

void Instrument::set_track_name(const loia::String &s) {
    if (master_ && master_->dom_pool()->recorder) master_->dom_pool()->before_write(owner_.owner_id);
    track_name_ = s;
}

loia::String Instrument::name_as_xml_text() const { return instrument_label_.long_name(); }

loia::String Instrument::name_as_plain_text() const { return TextBase::un_escape(instrument_label_.long_name()); }

loia::String Instrument::abbreviature_as_xml_text() const { return instrument_label_.short_name(); }

loia::String Instrument::abbreviature_as_plain_text() const { return TextBase::un_escape(instrument_label_.short_name()); }

Instrument Instrument::from_template(const InstrumentTemplate *templ) {
    Instrument instrument(templ->id);
    instrument.set_sound_id(templ->sound_id);
    instrument.set_amateur_pitch_range(templ->min_pitch_a, templ->max_pitch_a);
    instrument.set_professional_pitch_range(templ->min_pitch_p, templ->max_pitch_p);
    instrument.set_instrument_name(templ->instrument_name);

    instrument.set_track_name(templ->track_name);
    instrument.set_transpose(templ->transpose);
    instrument.set_music_xml_id(templ->music_xml_id);
    instrument.use_drumset_ = templ->use_drumset;

    if (templ->use_drumset) {
        instrument.set_drumset(templ->drumset ? templ->drumset->get() : sm_drumset);
    }

    for (staff_idx_t i = 0; i < templ->staff_count; ++i) {
        instrument.set_clef_type(i, templ->clef_types[i]);
    }

    instrument.set_midi_actions(templ->midi_actions);
    instrument.set_articulation(templ->midi_articulations);
    instrument.clear_channels();

    for (const InstrChannel &c : templ->channel) {
        instrument.append_channel(loia::make_box<InstrChannel>(c));
    }

    if (instrument.channel_.empty()) {
        auto fallback_channel = loia::make_box<InstrChannel>();
        fallback_channel->set_name(loia::String(InstrChannel::default_name));
        fallback_channel->set_program(instrument.recognize_midi_program());
        instrument.append_channel(loia::move(fallback_channel));
    }

    instrument.set_string_data(templ->string_data);
    instrument.set_single_note_dynamics(templ->single_note_dynamics);
    instrument.set_trait(templ->trait);
    instrument.glissando_style_ = templ->glissando_style;

    return instrument;
}

Trait Instrument::trait() const { return trait_; }

void Instrument::set_trait(const Trait &trait) { trait_ = trait; }

bool Instrument::is_primary() const { return is_primary_; }

void Instrument::set_is_primary(bool is_primary) { is_primary_ = is_primary; }

void Instrument::update_instrument_id() {
    if (music_xml_id_.empty()) {
        music_xml_id_ = recognize_music_xml_id();
    }

    if (id_.empty()) {
        id_ = recognize_id();
    }
}

//---------------------------------------------------------
//   Instrument::playbackChannel
//---------------------------------------------------------

const InstrChannel *Instrument::playback_channel(int idx, const MasterScore *score) const { return score->playback_channel(channel(idx)); }

//---------------------------------------------------------
//   Instrument::playbackChannel
//---------------------------------------------------------

InstrChannel *Instrument::playback_channel(int idx, MasterScore *score) { return score->playback_channel(channel(idx)); }

//---------------------------------------------------------
//   getSingleNoteDynamicsFromTemplate
//---------------------------------------------------------

bool Instrument::get_single_note_dynamics_from_template() const {
    loia::String template_name = engrave::base::text_ops::to_lower(track_name());
    engrave::base::text_ops::replace_in_place(template_name, " ", "-");
    engrave::base::text_ops::replace_in_place(template_name, "♭", "b");
    const InstrumentTemplate *tp = search_template(template_name);
    if (tp) {
        return tp->single_note_dynamics;
    }
    return true;
}

//---------------------------------------------------------
//   setSingleNoteDynamicsFromTemplate
//---------------------------------------------------------

void Instrument::set_single_note_dynamics_from_template() { set_single_note_dynamics(get_single_note_dynamics_from_template()); }
} // namespace engrave::score
