module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_midimapping;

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

namespace engrave::score {
void MasterScore::before_midi_write() {
    auto *tx = dom_pool()->recorder;
    if (!tx) return;

    // Build disconnected reverse links against the saved articulation channels.
    // Endpoint identities are resolved only after all pool slots have returned.
    struct Before {
        MasterScore &master;
        decltype(midi_mapping_) mappings;
        decltype(channel_bindings_) bindings;
        decltype(mapping_positions_) positions;
        decltype(playback_settings_links_) playback;
        Score *selection;

        explicit Before(MasterScore &m)
            : master(m), positions(m.mapping_positions_), playback(m.playback_settings_links_), selection(m.playback_score_) {
            loia::HashMap<const InstrChannel *, InstrChannel *> copies;
            mappings.reserve(m.midi_mapping_.size());
            for (auto &current : m.midi_mapping_) {
                MidiMapping saved;
                saved.master_score_ = &m;
                saved.part_ = current.part_;
                saved.port_ = current.port_;
                saved.channel_ = current.channel_;
                saved.bound_ = current.bound_;
                saved.binding_id_ = current.binding_id_;
                if (auto *channel = current.articulation()) {
                    saved.articulation_ = loia::make_box<InstrChannel>(*channel);
                    copies.emplace(channel, saved.articulation());
                }
                mappings.push_back(loia::move(saved));
            }
            for (auto &[ref, links] : m.channel_bindings_) {
                for (const auto &binding : links) {
                    auto *link = binding.link.get();
                    auto it = copies.find(link->main_channel());
                    if (it == copies.end()) continue;
                    bindings[ref].push_back(
                        {binding.id, loia::make_box<PartChannelSettingsLink>(it->second, nullptr, link->for_excerpt())});
                }
            }
        }

        void retire() noexcept { master.channel_bindings_.clear(); }

        void restore() noexcept {
            master.midi_mapping_ = loia::move(mappings);
            master.channel_bindings_ = loia::move(bindings);
            master.mapping_positions_ = loia::move(positions);
            master.playback_settings_links_ = loia::move(playback);
            master.playback_score_ = selection;
        }

        void finish() noexcept {
            for (auto &[ref, links] : master.channel_bindings_) {
                auto *channel = ref.resolve(*master.dom_pool());
                for (auto &entry : links) entry.link->reconnect(channel);
            }
        }
    };

    tx->save<Before>({TxTable::MIDI, this}, *this);
}

InstrChannel *MidiMapping::bound_channel() noexcept {
    return bound_ && master_score_ ? bound_->resolve(*master_score_->dom_pool()) : nullptr;
}

const InstrChannel *MidiMapping::bound_channel() const noexcept {
    return bound_ && master_score_ ? bound_->resolve(*static_cast<const MasterScore *>(master_score_)->dom_pool()) : nullptr;
}

loia::u64 MasterScore::bind_channel(ChannelRef ref, InstrChannel *main, bool excerpt, loia::u64 id) {
    auto *bound = ref.resolve(*dom_pool());
    if (!bound || !main) loia::panic("invalid MIDI binding endpoint");
    if (!id) id = issue_entry_serial();
    if (!excerpt) mapping_positions_.emplace(id, midi_mapping_.size());
    channel_bindings_[ref].push_back({id, loia::make_box<PartChannelSettingsLink>(main, bound, excerpt)});
    return id;
}

void MasterScore::unbind_channel(ChannelRef ref, loia::u64 id) {
    mapping_positions_.erase(id);
    auto it = channel_bindings_.find(ref);
    if (it == channel_bindings_.end()) return;
    it->second.erase_if([id](const Binding &entry) { return entry.id == id; });
    if (it->second.empty()) channel_bindings_.erase(it);
}

void MasterScore::suspend_channel(ChannelRef ref, InstrChannel *next) {
    auto it = channel_bindings_.find(ref);
    if (it == channel_bindings_.end()) return;
    before_midi_write();
    if (!next) {
        for (const auto &entry : it->second) {
            auto position = mapping_positions_.find(entry.id);
            if (position == mapping_positions_.end()) continue;
            auto &mapping = midi_mapping_[position->second];
            mapping.bound_.reset();
            mapping.binding_id_ = 0;
            mapping_positions_.erase(position);
        }
        channel_bindings_.erase(it);
        return;
    }
    next->subscriptions_.entries.reserve(it->second.size());
    for (auto &entry : it->second) {
        auto *old = entry.link->bound_channel();
        if (old) next->channel_ = old->channel();
        entry.link->reconnect(nullptr);
    }
}

void MasterScore::resume_channel(ChannelRef ref, InstrChannel *next) {
    auto it = channel_bindings_.find(ref);
    if (it == channel_bindings_.end()) return;
    for (auto &entry : it->second) entry.link->reconnect(next);
}

Part *MidiMapping::part() noexcept { return master_score_ ? master_score_->resolve(part_) : nullptr; }

const Part *MidiMapping::part() const noexcept {
    return master_score_ ? static_cast<const MasterScore *>(master_score_)->resolve(part_) : nullptr;
}

//---------------------------------------------------------
//   rebuildMidiMapping
//---------------------------------------------------------

void MasterScore::before_midi_remap() {
    auto *pool = dom_pool();
    if (!pool->recorder) return;
    before_midi_write();
    // Changing an articulation also notifies its bound channels. Record every
    // endpoint before disconnecting playback links or shifting any indices.
    for (Part *part : parts()) part->before_write();
    for (const auto &[ref, links] : channel_bindings_) pool->before_write(ref.owner.owner_id);
}

void MasterScore::rebuild_midi_mapping() {
    before_midi_remap();
    Score *playback_score = playback_score_ ? playback_score_ : this;
    set_playback_score(nullptr);

    remove_deleted_midi_mapping();
    update_midi_mapping();
    reorder_midi_mapping();
    rebuild_excerpts_midi_mapping();

    set_playback_score(playback_score);
}

//---------------------------------------------------------
//   checkMidiMapping
//   midi mapping is simple if all ports and channels
//   don't decrease and don't have 'holes' except drum tracks
//---------------------------------------------------------

void MasterScore::check_midi_mapping() {
    before_midi_write();
    is_simple_midi_mapping_ = true;
    rebuild_midi_mapping();

    loia::Vec<bool> drum;
    drum.reserve(midi_mapping_.size());
    for (Part *part : parts()) {
        for (const auto &pair : part->instruments()) {
            const Instrument *instr = pair.second;
            for (loia::usize j = 0; j < instr->channel().size(); ++j) {
                drum.push_back(instr->use_drumset());
            }
        }
    }
    int last_channel = -1; // port*16+channel
    int last_drum_port = -1;
    loia::usize index = 0;
    for (const MidiMapping &m : midi_mapping_) {
        if (index >= drum.size()) {
            break;
        }
        if (drum[index]) {
            last_drum_port++;
            if (m.port() != last_drum_port) {
                is_simple_midi_mapping_ = false;
                return;
            }
        } else {
            last_channel++;
            if (last_channel % 16 == 9) {
                last_channel++;
            }
            int p = last_channel / 16;
            int c = last_channel % 16;
            if (m.port() != p || m.channel() != c) {
                is_simple_midi_mapping_ = false;
                return;
            }
        }
        index++;
    }
}

//---------------------------------------------------------
//   getNextFreeMidiMapping
//---------------------------------------------------------

int MasterScore::get_next_free_midi_mapping(loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from, int p,
                                            int ch) {
    if (ch != -1 && p != -1) {
        return p * 16 + ch;
    } else if (ch != -1 && p == -1) {
        for (int port = 0;; port++) {
            if (!engrave::base::contains(occupied_midi_channels, port * 16 + ch)) {
                occupied_midi_channels.insert(port * 16 + ch);
                return port * 16 + ch;
            }
        }
    } else if (ch == -1 && p != -1) {
        for (int channel = 0; channel < 16; channel++) {
            if (channel != 9 && !engrave::base::contains(occupied_midi_channels, p * 16 + channel)) {
                occupied_midi_channels.insert(p * 16 + channel);
                return p * 16 + channel;
            }
        }
    }

    for (;; search_midi_mapping_from++) {
        if (search_midi_mapping_from % 16 != 9 && !engrave::base::contains(occupied_midi_channels, int(search_midi_mapping_from))) {
            occupied_midi_channels.insert(search_midi_mapping_from);
            return search_midi_mapping_from;
        }
    }
}

//---------------------------------------------------------
//   getNextFreeDrumMidiMapping
//---------------------------------------------------------

int MasterScore::get_next_free_drum_midi_mapping(loia::HashSet<int> &occupied_midi_channels) {
    for (int i = 0;; i++) {
        if (!engrave::base::contains(occupied_midi_channels, i * 16 + 9)) {
            occupied_midi_channels.insert(i * 16 + 9);
            return i * 16 + 9;
        }
    }
}

//---------------------------------------------------------
//   rebuildExcerptsMidiMapping
//---------------------------------------------------------

void MasterScore::rebuild_excerpts_midi_mapping() {
    for (Excerpt *ex : excerpts()) {
        for (Part *p : ex->excerpt_score()->parts()) {
            p->before_write();
            const Part *master_part = p->master_part();
            if (!master_part->score()->is_master()) {
                LOGW() << "rebuildExcerptsMidiMapping: no part in master score is linked with " << p->part_name();
                continue;
            }
            LOIA_DEBUG_ASSERT(p->instruments().size() == master_part->instruments().size());
            for (const auto &[tick, i_master] : master_part->instruments()) {
                Instrument *i_local = p->instrument(Fraction::from_ticks(tick));
                if (dom_pool()->recorder && !i_local->channel().empty()) dom_pool()->before_write(i_local->channel_ref(0).owner.owner_id);
                const loia::usize nchannels = i_master->channel().size();
                if (i_local->channel().size() != nchannels) {
                    // may happen, e.g., if user changes an instrument
                    (*i_local) = (*i_master);
                    continue;
                }
                loia::Vec<bool> matched(nchannels);
                bool all_matched = true;
                for (loia::usize c = 0; c < nchannels; ++c) {
                    InstrChannel *c_local = i_local->channel(static_cast<int>(c));
                    const InstrChannel *c_master = nullptr;
                    for (loia::usize m = 0; m < nchannels; ++m) {
                        if (matched[m]) continue;
                        const InstrChannel *cand = i_master->channel(static_cast<int>(m));
                        if (cand->name() == c_local->name()) {
                            matched[m] = true;
                            c_master = cand;
                            break;
                        }
                    }
                    if (!c_master) {
                        all_matched = false;
                        break;
                    }
                    c_local->set_channel(c_master->channel());
                }
                if (!all_matched) {
                    (*i_local) = (*i_master);
                }
            }
        }
    }
}

//---------------------------------------------------------
//   reorderMidiMapping
//   Set mappings in order you see in Add->Instruments
//---------------------------------------------------------

void MasterScore::reorder_midi_mapping() {
    using loia::swap;
    int sequence_number = 0;
    for (Part *part : parts()) {
        for (const auto &pair : part->instruments()) {
            const Instrument *instr = pair.second;
            for (loia::usize i = 0; i < instr->channel().size(); ++i) {
                auto *channel = instr->channel_ref(i).resolve(*dom_pool());
                if (midi_mapping_[sequence_number].part() == part && midi_mapping_[sequence_number].bound_channel() == channel) {
                    sequence_number++;
                    continue;
                }

                const int should_be = channel->channel();
                swap(midi_mapping_[sequence_number], midi_mapping_[should_be]);
                mapping_positions_[midi_mapping_[sequence_number].binding_id_] = sequence_number;
                mapping_positions_[midi_mapping_[should_be].binding_id_] = should_be;
                midi_mapping_[sequence_number].articulation()->set_channel(sequence_number);
                channel->set_channel(sequence_number);
                midi_mapping_[should_be].articulation()->set_channel(should_be);

                sequence_number++;
            }
        }
    }
}

//---------------------------------------------------------
//   removeDeletedMidiMapping
//   Remove mappings to deleted instruments
//---------------------------------------------------------

void MasterScore::remove_deleted_midi_mapping() {
    auto disconnect = [&](const MidiMapping &mm) {
        if (mm.bound_) unbind_channel(*mm.bound_, mm.binding_id_);
    };
    int remove_offset = 0;
    int mapping_size = int(midi_mapping_.size());
    for (int index = 0; index < mapping_size; index++) {
        Part *part = midi_mapping(index)->part();
        if (!part || !engrave::base::contains(parts(), part)) {
            disconnect(midi_mapping_[index]);
            remove_offset++;
            continue;
        }
        // Not all channels could exist
        bool channel_exists = false;
        for (const auto &pair : part->instruments()) {
            const Instrument *instr = pair.second;
            channel_exists = (midi_mapping_[index].articulation()->channel() != -1 && midi_mapping_[index].bound_ &&
                              midi_mapping_[index].bound_->owner.resolve(*dom_pool()) == instr && midi_mapping_[index].bound_channel() &&
                              !(midi_mapping_[index].port() == -1 && midi_mapping_[index].channel() == -1));
            if (channel_exists) {
                break;
            }
        }
        if (!channel_exists) {
            disconnect(midi_mapping_[index]);
            remove_offset++;
            continue;
        }
        // Let's do a left shift by 'removeOffset' items if necessary
        if (index != 0 && remove_offset != 0) {
            midi_mapping_[index - remove_offset] = loia::move(midi_mapping_[index]);
            mapping_positions_[midi_mapping_[index - remove_offset].binding_id_] = index - remove_offset;

            const int chan_val = midi_mapping_[index - remove_offset].articulation()->channel();
            midi_mapping_[index - remove_offset].articulation()->set_channel(chan_val - remove_offset);
        }
    }
    // We have 'removeOffset' deleted instruments, let's remove their mappings
    for (int index = 0; index < remove_offset; index++) {
        midi_mapping_.pop_back();
    }
}

//---------------------------------------------------------
//   updateMidiMapping
//   Add mappings to new instruments and repair existing ones
//---------------------------------------------------------

void MasterScore::update_midi_mapping() {
    loia::HashSet<int> occupied_midi_channels; // each entry is port*16+channel, port range: 0-inf, channel: 0-15
    unsigned int search_midi_mapping_from = 0; // makes getting next free MIDI mapping faster

    for (const MidiMapping &mm : midi_mapping_) {
        if (mm.port() == -1 || mm.channel() == -1) {
            continue;
        }
        occupied_midi_channels.insert(static_cast<int>(mm.port()) * 16 + (int) mm.channel());
    }

    for (Part *part : parts()) {
        for (const auto &pair : part->instruments()) {
            const Instrument *instr = pair.second;
            const bool use_drumset = instr->use_drumset();
            for (loia::usize i = 0; i < instr->channel().size(); ++i) {
                do_update_midi_mapping(occupied_midi_channels, search_midi_mapping_from, part, instr->channel_ref(i), use_drumset);
            }
        }
    }
}

void MasterScore::do_update_midi_mapping(loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from, Part *part,
                                         ChannelRef ref, bool use_drumset) {
    auto *channel = ref.resolve(*dom_pool());
    bool channel_exists = false;
    for (const MidiMapping &mapping : midi_mapping_) {
        const bool valid_channel_index = channel->channel() >= 0 && channel->channel() < static_cast<int>(midi_mapping_.size());
        if (channel == mapping.bound_channel() && valid_channel_index) {
            channel_exists = true;
            break;
        }
    }

    if (!channel_exists) {
        int midi_port;
        int midi_channel;

        if (use_drumset) {
            midi_port = get_next_free_drum_midi_mapping(occupied_midi_channels) / 16;
            midi_channel = 9;
        } else {
            const int nm = get_next_free_midi_mapping(occupied_midi_channels, search_midi_mapping_from);
            midi_port = nm / 16;
            midi_channel = nm % 16;
        }

        append_midi_mapping(ref, part, midi_port, midi_channel);
        return;
    }

    // Channel could already exist, but have unassigned port or channel...
    MidiMapping &mapping = midi_mapping_[channel->channel()];

    if (mapping.port() == -1) {
        const int nm = get_next_free_midi_mapping(occupied_midi_channels, search_midi_mapping_from, -1, mapping.channel());
        mapping.port_ = nm / 16;
        return;
    }

    if (midi_mapping_[channel->channel()].channel() == -1) {
        if (use_drumset) {
            mapping.port_ = get_next_free_drum_midi_mapping(occupied_midi_channels) / 16;
            mapping.channel_ = 9;
            return;
        }
        const int nm = get_next_free_midi_mapping(occupied_midi_channels, search_midi_mapping_from, mapping.port());
        mapping.port_ = nm / 16;
        mapping.channel_ = nm % 16;
    }
}

//---------------------------------------------------------
//   addMidiMapping
//---------------------------------------------------------

void MasterScore::add_midi_mapping(ChannelRef ref, Part *part, int midi_port, int midi_channel) {
    if (!part->score()->is_master()) return;
    before_midi_remap();
    append_midi_mapping(ref, part, midi_port, midi_channel);
}

// A rebuild already recorded the existing endpoints. A new binding may
// introduce an InstrumentChange or StaffState that was not in that index.
void MasterScore::append_midi_mapping(ChannelRef ref, Part *part, int midi_port, int midi_channel) {
    if (dom_pool()->recorder) dom_pool()->before_write(ref.owner.owner_id);
    auto *channel = ref.resolve(*dom_pool());
    if (!channel) loia::panic("missing MIDI channel owner");
    MidiMapping mm;
    mm.master_score_ = this;
    mm.part_ = EngravingObject::dom_handle(part);
    mm.articulation_ = loia::make_box<InstrChannel>(*channel);
    mm.bound_ = ref;
    mm.binding_id_ = bind_channel(ref, mm.articulation(), false);

    mm.port_ = midi_port;
    mm.channel_ = midi_channel;

    const int mscore_channel = int(midi_mapping_.size());
    (*mm.articulation_)->set_channel(mscore_channel);
    channel->set_channel(mscore_channel);

    midi_mapping_.push_back(loia::move(mm));
}

//---------------------------------------------------------
//   updateMidiMapping
//---------------------------------------------------------

void MasterScore::update_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel) {
    const int c = channel->channel();
    if (c < 0) {
        return;
    }
    if (c >= int(master_score()->midi_mapping().size())) {
        LOGD("Can't set midi channel: midiMapping is empty!");
        return;
    }
    before_midi_write();
    MidiMapping &mm = midi_mapping_[c];

    if (midi_channel != -1) {
        mm.channel_ = midi_channel;
    }
    if (midi_port != -1) {
        mm.port_ = midi_port;
    }
    if (part) {
        mm.master_score_ = this;
        mm.part_ = EngravingObject::dom_handle(part->master_part());
    }
}
} // namespace engrave::score
