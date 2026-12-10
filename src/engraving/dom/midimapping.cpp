module;
#include <loia/macros/assert.h>

#include "muse/macros/global.h"

module engrave.engraving.dom:impl_midimapping;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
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

using namespace mu;

namespace mu::engraving {
Part *MidiMapping::part() noexcept { return master_score_ ? master_score_->resolve(part_) : nullptr; }

const Part *MidiMapping::part() const noexcept { return master_score_ ? master_score_->resolve(part_) : nullptr; }

//---------------------------------------------------------
//   rebuildMidiMapping
//---------------------------------------------------------

void MasterScore::rebuild_midi_mapping() {
    Score *playback_score = playback_score_ ? playback_score_ : this;
    set_playback_score(nullptr);

    remove_deleted_midi_mapping();
    int maxport = update_midi_mapping();
    reorder_midi_mapping();
    rebuild_excerpts_midi_mapping();
    master_score()->set_midi_port_count(maxport);

    set_playback_score(playback_score);
}

//---------------------------------------------------------
//   checkMidiMapping
//   midi mapping is simple if all ports and channels
//   don't decrease and don't have 'holes' except drum tracks
//---------------------------------------------------------

void MasterScore::check_midi_mapping() {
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
            if (!muse::contains(occupied_midi_channels, port * 16 + ch)) {
                occupied_midi_channels.insert(port * 16 + ch);
                return port * 16 + ch;
            }
        }
    } else if (ch == -1 && p != -1) {
        for (int channel = 0; channel < 16; channel++) {
            if (channel != 9 && !muse::contains(occupied_midi_channels, p * 16 + channel)) {
                occupied_midi_channels.insert(p * 16 + channel);
                return p * 16 + channel;
            }
        }
    }

    for (;; search_midi_mapping_from++) {
        if (search_midi_mapping_from % 16 != 9 && !muse::contains(occupied_midi_channels, int(search_midi_mapping_from))) {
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
        if (!muse::contains(occupied_midi_channels, i * 16 + 9)) {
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
            const Part *master_part = p->master_part();
            if (!master_part->score()->is_master()) {
                LOGW() << "rebuildExcerptsMidiMapping: no part in master score is linked with " << p->part_name();
                continue;
            }
            LOIA_DEBUG_ASSERT(p->instruments().size() == master_part->instruments().size());
            for (const auto &[tick, i_master] : master_part->instruments()) {
                Instrument *i_local = p->instrument(Fraction::from_ticks(tick));
                const loia::usize nchannels = i_master->channel().size();
                if (i_local->channel().size() != nchannels) {
                    // may happen, e.g., if user changes an instrument
                    (*i_local) = (*i_master);
                    continue;
                }
                for (loia::usize c = 0; c < nchannels; ++c) {
                    InstrChannel *c_local = i_local->channel(static_cast<int>(c));
                    const InstrChannel *c_master = i_master->channel(static_cast<int>(c));
                    c_local->set_channel(c_master->channel());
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
            for (InstrChannel *channel : instr->channel()) {
                if (midi_mapping_[sequence_number].part() == part && midi_mapping_[sequence_number].link_.bound_channel() == channel) {
                    sequence_number++;
                    continue;
                }

                const int should_be = channel->channel();
                swap(midi_mapping_[sequence_number], midi_mapping_[should_be]);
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
    int remove_offset = 0;
    int mapping_size = int(midi_mapping_.size());
    for (int index = 0; index < mapping_size; index++) {
        Part *part = midi_mapping(index)->part();
        if (!part || !muse::contains(parts(), part)) {
            remove_offset++;
            continue;
        }
        // Not all channels could exist
        bool channel_exists = false;
        for (const auto &pair : part->instruments()) {
            const Instrument *instr = pair.second;
            channel_exists = (midi_mapping_[index].articulation()->channel() != -1 &&
                              muse::contains(instr->channel(), midi_mapping_[index].link_.bound_channel()) &&
                              !(midi_mapping_[index].port() == -1 && midi_mapping_[index].channel() == -1));
            if (channel_exists) {
                break;
            }
        }
        if (!channel_exists) {
            remove_offset++;
            continue;
        }
        // Let's do a left shift by 'removeOffset' items if necessary
        if (index != 0 && remove_offset != 0) {
            midi_mapping_[index - remove_offset] = loia::move(midi_mapping_[index]);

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

int MasterScore::update_midi_mapping() {
    int maxport = 0;
    loia::HashSet<int> occupied_midi_channels; // each entry is port*16+channel, port range: 0-inf, channel: 0-15
    unsigned int search_midi_mapping_from = 0; // makes getting next free MIDI mapping faster

    for (const MidiMapping &mm : midi_mapping_) {
        if (mm.port() == -1 || mm.channel() == -1) {
            continue;
        }
        occupied_midi_channels.insert(static_cast<int>(mm.port()) * 16 + (int) mm.channel());
        if (maxport < mm.port()) {
            maxport = mm.port();
        }
    }

    for (Part *part : parts()) {
        for (const auto &pair : part->instruments()) {
            const Instrument *instr = pair.second;
            const bool use_drumset = instr->use_drumset();
            for (InstrChannel *channel : instr->channel()) {
                do_update_midi_mapping(maxport, occupied_midi_channels, search_midi_mapping_from, part, channel, use_drumset);
            }
        }
    }

    return maxport;
}

void MasterScore::do_update_midi_mapping(int &maxport, loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from,
                                         Part *part, InstrChannel *channel, bool use_drumset) {
    bool channel_exists = false;
    for (const MidiMapping &mapping : midi_mapping_) {
        const bool valid_channel_index = channel->channel() >= 0 && channel->channel() < static_cast<int>(midi_mapping_.size());
        if (channel == mapping.link_.bound_channel() && valid_channel_index) {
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

        if (midi_port > maxport) {
            maxport = midi_port;
        }

        add_midi_mapping(channel, part, midi_port, midi_channel);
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

void MasterScore::add_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel) {
    if (!part->score()->is_master()) {
        return;
    }

    MidiMapping mm;
    mm.master_score_ = this;
    mm.part_ = EngravingObject::dom_handle(part);
    mm.articulation_ = loia::make_box<InstrChannel>(*channel);
    mm.link_ = PartChannelSettingsLink(mm.articulation(), channel, /* excerpt */ false);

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
} // namespace mu::engraving
