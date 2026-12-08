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

#include "midifile.h"

#include <loia/algo.h>
#include <loia/btree.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "containers.h"
#include "global/io/writebudget.h"
#include "log.h"

using namespace mu::engraving;

namespace {
bool valid_meta_length(uchar type, int length) {
    switch (type) {
        case META_EOT: return length == 0;
        case META_TEMPO: return length == 3;
        case META_TIME_SIGNATURE: return length == 4;
        case META_KEY_SIGNATURE: return length == 2;
        case 0x20: // SMF channel prefix
        case META_PORT_CHANGE: return length == 1;
        default: return true;
    }
}
} // namespace

namespace mu::iex::midi {
MidiFile::MidiFile() {
    fp = 0;
    division_value = 0;
    is_division_in_tps_value = false;
    format_value = 1;
    no_running_status = false;

    status = 0;
    click = 0;
    read_end = 0;
    write_error = false;
    bad_format_ = false;
}

void MidiFile::set_read_error(loia::StrView msg) {
    if (!bad_format_) {
        bad_format_ = true;
        error_ = loia::String(msg);
    }
}

//---------------------------------------------------------
//   write
//    returns true on error
//---------------------------------------------------------

bool MidiFile::write(MidiIODevice *out) {
    fp = out;
    write_error = false;
    write("MThd", 4);
    write_long(6);             // header len
    write_short(format_value); // format
    write_short(static_cast<int>(tracks_value.size()));
    write_short(division_value);
    for (const auto &t : tracks_value) {
        if (write_track(t) || write_error) {
            return true;
        }
    }
    return write_error;
}

//---------------------------------------------------------
//   write
//---------------------------------------------------------

void MidiFile::write_event(const MidiEvent &event) {
    switch (event.type()) {
        case ME_NOTEON:
            write_status(ME_NOTEON, event.channel());
            put(event.pitch());
            put(event.velo());
            break;

        case ME_NOTEOFF:
            write_status(ME_NOTEOFF, event.channel());
            put(event.pitch());
            put(event.velo());
            break;

        case ME_PITCHBEND:
            write_status(ME_PITCHBEND, event.channel());
            put(event.data_a());
            put(event.data_b());
            break;

        case ME_CONTROLLER:
            switch (event.controller()) {
                case CTRL_PROGRAM:
                    write_status(ME_PROGRAM, event.channel());
                    put(event.value() & 0x7f);
                    break;
                case CTRL_PRESS:
                    write_status(ME_AFTERTOUCH, event.channel());
                    put(event.value() & 0x7f);
                    break;
                default:
                    write_status(ME_CONTROLLER, event.channel());
                    put(event.controller());
                    put(event.value() & 0x7f);
                    break;
            }
            break;

        case ME_META:
            put(ME_META);
            put(event.meta_type());
            // Don't null terminate text meta events
            if (event.meta_type() >= 0x1 && event.meta_type() <= 0x14) {
                putvl(event.len() - 1);
                write(event.edata(), event.len() - 1);
            } else {
                putvl(event.len());
                write(event.edata(), event.len());
            }
            reset_running_status(); // really ?!
            break;

        case ME_SYSEX:
            put(ME_SYSEX);
            putvl(event.len() + 1); // including 0xf7
            write(event.edata(), event.len());
            put(ME_ENDSYSEX);
            reset_running_status();
            break;
    }
}

//---------------------------------------------------------
//   writeTrack
//---------------------------------------------------------

bool MidiFile::write_track(const MidiTrack &t) {
    write("MTrk", 4);
    loia::i64 lenpos = static_cast<loia::i64>(fp->pos());
    write_long(0); // dummy len

    status = -1;
    int tick = 0;
    for (const auto &i : t.events()) {
        if (auto *budget = muse::io::active_write_budget; budget && !budget->poll()) {
            write_error = true;
            return true;
        }
        int ntick = i.first;
        putvl(ntick - tick); // write tick delta
        //
        // if track channel != -1, then use this
        //    channel for all events in this track
        //
        if (t.out_channel() != -1) {
            write_event(i.second);
        }
        if (write_error) {
            return true;
        }
        tick = ntick;
    }

    //---------------------------------------------------
    //    write "End Of Track" Meta
    //    write Track Len
    //

    putvl(1);
    put(0xff); // Meta
    put(0x2f); // EOT
    putvl(0);  // len 0
    loia::i64 endpos = static_cast<loia::i64>(fp->pos());
    fp->seek(static_cast<loia::usize>(lenpos));
    write_long(static_cast<int>(endpos - lenpos - 4)); // tracklen
    fp->seek(static_cast<loia::usize>(endpos));
    return write_error;
}

//---------------------------------------------------------
//   writeStatus
//---------------------------------------------------------

void MidiFile::write_status(int nstat, int c) {
    nstat |= (c & 0xf);
    //
    //  running status; except for Sysex- and Meta Events
    //
    if (no_running_status || (((nstat & 0xf0) != 0xf0) && (nstat != status))) {
        status = nstat;
        put(nstat);
    }
}

bool MidiFile::read(MidiIODevice *in) {
    fp = in;
    tracks_value.clear();
    read_end = fp->size();
    bad_format_ = false;
    error_.clear();

    char tag[4]{};
    read(tag, sizeof(tag));
    if (bad_format_ || loia::mem_cmp(tag, "MThd", sizeof(tag)) != 0 || read_long() != 6 || bad_format_) {
        return false;
    }

    format_value = read_short();
    const int track_count = read_short();
    if (bad_format_ || format_value > 1 || track_count == 0 || (format_value == 0 && track_count != 1)) {
        return false;
    }

    const int division = read_short();
    if (bad_format_) {
        return false;
    }
    is_division_in_tps_value = (division & 0x8000) != 0;
    if (is_division_in_tps_value) {
        const int fps = 256 - (division >> 8);
        const int ticks_per_frame = division & 0xff;
        if ((fps != 24 && fps != 25 && fps != 29 && fps != 30) || ticks_per_frame == 0) {
            return false;
        }
        division_value = fps == 29 ? static_cast<int>(loia::lround(29.97 * ticks_per_frame)) : fps * ticks_per_frame;
    } else {
        if (division == 0) {
            return false;
        }
        division_value = division;
    }

    for (int i = 0; i < track_count; ++i) {
        if (!read_track() || bad_format_) {
            return false;
        }
    }
    return !bad_format_;
}

bool MidiFile::read_track() {
    char tag[4]{};
    read(tag, sizeof(tag));
    if (bad_format_ || loia::mem_cmp(tag, "MTrk", sizeof(tag)) != 0) {
        return false;
    }
    const loia::u32 length = read_long();
    if (bad_format_) {
        return false;
    }
    const loia::usize file_end = read_end;
    if (length > file_end - fp->pos()) {
        return false;
    }
    read_end = fp->pos() + length;
    status = -1;
    click = 0;
    auto &track = tracks_value.emplace_back();
    track.set_out_port(0);

    while (fp->pos() < read_end) {
        MidiEvent event;
        if (!read_event(event) || bad_format_) {
            return false;
        }
        if (event.type() == ME_META && event.meta_type() == META_EOT) {
            const bool skipped = fp->seek(read_end);
            read_end = file_end;
            return skipped;
        }
        track.insert(click, event);
    }
    return false;
}

void MidiFile::read(void *p, loia::usize length) {
    if (bad_format_) {
        if (length > 0) loia::mem_set(p, 0, length);
        return;
    }
    if (length > read_end - fp->pos() || fp->read(static_cast<loia::u8 *>(p), length) != length) {
        set_read_error("bad midifile: unexpected end of chunk");
        if (length > 0) loia::mem_set(p, 0, length);
    }
}

loia::Vec<unsigned char> MidiFile::read_payload(loia::usize length) {
    if (bad_format_) {
        return {};
    }
    if (length > read_end - fp->pos()) {
        set_read_error("bad midifile: event payload exceeds track length");
        return {};
    }
    // Text consumers require a trailing zero outside the event payload.
    loia::Vec<unsigned char> data(length + 1);
    read(data.data(), length);
    if (bad_format_) {
        return {};
    }
    return data;
}

//---------------------------------------------------------
//   write
//---------------------------------------------------------

bool MidiFile::write(const void *p, loia::i64 len) {
    const loia::usize rv = fp->write(static_cast<const loia::u8 *>(p), static_cast<loia::usize>(len));
    if (rv == static_cast<loia::usize>(len)) {
        return false;
    }
    write_error = true;
    LOGD("write midifile failed: %s", fp->error_string().c_str());
    return true;
}

//---------------------------------------------------------
//   readShort
//---------------------------------------------------------

int MidiFile::read_short() {
    char c;
    int val = 0;
    for (int i = 0; i < 2; ++i) {
        read(&c, 1);
        val <<= 8;
        val += (c & 0xff);
    }
    return val;
}

//---------------------------------------------------------
//   writeShort
//---------------------------------------------------------

void MidiFile::write_short(int i) {
    put(i >> 8);
    put(i);
}

loia::u32 MidiFile::read_long() {
    loia::u8 bytes[4];
    read(bytes, sizeof(bytes));
    return (static_cast<loia::u32>(bytes[0]) << 24) | (static_cast<loia::u32>(bytes[1]) << 16) | (static_cast<loia::u32>(bytes[2]) << 8) |
           bytes[3];
}

//---------------------------------------------------------
//   writeLong
//---------------------------------------------------------

void MidiFile::write_long(int i) {
    put(i >> 24);
    put(i >> 16);
    put(i >> 8);
    put(i);
}

/*---------------------------------------------------------
 *    getvl
 *    Read variable-length number (7 bits per byte, MSB first)
 *--------------------------------------------------------*/

int MidiFile::getvl() {
    if (bad_format_) {
        return 0;
    }
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        uchar byte = 0;
        read(&byte, 1);
        if (bad_format_) {
            return 0;
        }
        value = (value << 7) | (byte & 0x7f);
        if (!(byte & 0x80)) {
            return value;
        }
    }
    set_read_error("bad midifile: variable-length quantity exceeds four bytes");
    return 0;
}

/*---------------------------------------------------------
 *    putvl
 *    Write variable-length number (7 bits per byte, MSB first)
 *--------------------------------------------------------*/

void MidiFile::putvl(unsigned val) {
    unsigned long buf = val & 0x7f;
    while ((val >>= 7) > 0) {
        buf <<= 8;
        buf |= 0x80;
        buf += (val & 0x7f);
    }
    for (;;) {
        put(buf);
        if (buf & 0x80) {
            buf >>= 8;
        } else {
            break;
        }
    }
}

//---------------------------------------------------------
//   MidiTrack
//---------------------------------------------------------

MidiTrack::MidiTrack() {
    out_channel_value = -1;
    out_port_value = -1;
    drum_track_value = false;
}

MidiTrack::~MidiTrack() noexcept = default;

//---------------------------------------------------------
//   insert
//---------------------------------------------------------

void MidiTrack::insert(int tick, const MidiEvent &event) { events_value.emplace(tick, event); }

bool MidiFile::read_event(MidiEvent &event) {
    const int delta = getvl();
    if (bad_format_ || click > loia::max_value<int>() - delta) {
        return false;
    }
    click += delta;

    uchar first = 0;
    read(&first, 1);
    if (bad_format_) {
        return false;
    }
    if (first == ME_SYSEX || first == ME_ENDSYSEX) {
        const int length = getvl();
        if (bad_format_ || length == 0) {
            return false;
        }
        auto data = read_payload(length);
        if (bad_format_) {
            return false;
        }
        event.set_type(ME_SYSEX);
        event.set_len(data[length - 1] == ME_ENDSYSEX ? length - 1 : length);
        event.set_e_data(loia::move(data));
        return true;
    }

    if (first == ME_META) {
        uchar type = 0;
        read(&type, 1);
        const int length = getvl();
        if (bad_format_ || !valid_meta_length(type, length)) {
            return false;
        }
        auto data = read_payload(length);
        if (bad_format_) {
            return false;
        }
        if (type == META_TEMPO && (data[0] | data[1] | data[2]) == 0) {
            return false;
        }
        if (type == META_TIME_SIGNATURE && (data[0] == 0 || data[1] > 30)) {
            return false;
        }
        event.set_type(ME_META);
        event.set_meta_type(type);
        event.set_len(length);
        event.set_e_data(loia::move(data));
        return true;
    }

    // Keep the last channel status across meta and SysEx events in this track.
    if (first >= 0xf0) {
        return false;
    }
    uchar a = first;
    if (first >= 0x80) {
        status = first;
        read(&a, 1);
        if (bad_format_) {
            return false;
        }
    } else if (status < 0) {
        return false;
    }
    if (a >= 0x80) {
        return false;
    }
    const int type = status & 0xf0;
    uchar b = 0;
    if (type != ME_PROGRAM && type != ME_AFTERTOUCH) {
        read(&b, 1);
        if (bad_format_ || b >= 0x80) {
            return false;
        }
    }

    event.set_channel(status & 0x0f);
    event.set_type(type);
    switch (type) {
        case ME_NOTEOFF:
        case ME_NOTEON:
        case ME_PITCHBEND:
            event.set_data_a(a);
            event.set_data_b(b);
            break;
        case ME_POLYAFTER:
            event.set_type(ME_CONTROLLER);
            event.set_controller(CTRL_POLYAFTER);
            event.set_value((a << 8) | b);
            break;
        case ME_CONTROLLER:
            event.set_controller(a);
            event.set_value(b);
            break;
        case ME_PROGRAM: event.set_value(a); break;
        case ME_AFTERTOUCH:
            event.set_type(ME_CONTROLLER);
            event.set_controller(CTRL_PRESS);
            event.set_value(a);
            break;
    }
    return true;
}

//---------------------------------------------------------
//   setOutChannel
//---------------------------------------------------------

void MidiTrack::set_out_channel(int n) {
    out_channel_value = n;
    if (out_channel_value == 9) {
        drum_track_value = true;
    }
}

//---------------------------------------------------------
//   mergeNoteOnOffAndFindMidiType
//    - find matching note on / note off events and merge
//      into a note event with tick duration
//---------------------------------------------------------

void MidiTrack::merge_note_on_off() {
    loia::BTreeMultiMap<int, MidiEvent> el;

    int hbank = 0xff;
    int lbank = 0xff;
    int rpnh = -1;
    int rpnl = -1;
    int datah = 0;
    int datal = 0;
    int data_type = 0; // 0 : disabled, 0x20000 : rpn, 0x30000 : nrpn;

    for (auto i = events_value.begin(); i != events_value.end(); ++i) {
        MidiEvent &ev = i->second;
        if (ev.type() == ME_INVALID) {
            continue;
        }
        if ((ev.type() != ME_NOTEON) && (ev.type() != ME_NOTEOFF)) {
            if (ev.type() == ME_CONTROLLER) {
                int val = ev.value();
                int cn = ev.controller();
                if (cn == CTRL_HBANK) {
                    hbank = val;
                    ev.set_type(ME_INVALID);
                    continue;
                } else if (cn == CTRL_LBANK) {
                    lbank = val;
                    ev.set_type(ME_INVALID);
                    continue;
                } else if (cn == CTRL_HDATA) {
                    datah = val;

                    // check if a CTRL_LDATA follows
                    // e.g. wie have a 14 bit controller:
                    auto ii = i;
                    ++ii;
                    bool found = false;
                    for (; ii != events_value.end(); ++ii) {
                        MidiEvent &ev1 = ii->second;
                        if (ev1.type() == ME_CONTROLLER) {
                            if (ev1.controller() == CTRL_LDATA) {
                                // handle later
                                found = true;
                            }
                            break;
                        }
                    }
                    if (!found) {
                        if (rpnh == -1 || rpnl == -1) {
                            LOGD("parameter number not defined, data 0x%x", datah);
                            ev.set_type(ME_INVALID);
                            continue;
                        } else {
                            ev.set_controller(data_type | (rpnh << 8) | rpnl);
                            ev.set_value(datah);
                        }
                    } else {
                        ev.set_type(ME_INVALID);
                        continue;
                    }
                } else if (cn == CTRL_LDATA) {
                    datal = val;

                    if (rpnh == -1 || rpnl == -1) {
                        LOGD("parameter number not defined, data 0x%x 0x%x, tick %d, channel %d", datah, datal, i->first, ev.channel());
                        continue;
                    }
                    // assume that the sequence is always
                    //    CTRL_HDATA - CTRL_LDATA
                    // eg. that LDATA is always send last

                    // 14 Bit RPN/NRPN
                    ev.set_controller((data_type + 0x30000) | (rpnh << 8) | rpnl);
                    ev.set_value((datah << 7) | datal);
                } else if (cn == CTRL_HRPN) {
                    rpnh = val;
                    data_type = 0x20000;
                    ev.set_type(ME_INVALID);
                    continue;
                } else if (cn == CTRL_LRPN) {
                    rpnl = val;
                    data_type = 0x20000;
                    ev.set_type(ME_INVALID);
                    continue;
                } else if (cn == CTRL_HNRPN) {
                    rpnh = val;
                    data_type = 0x30000;
                    ev.set_type(ME_INVALID);
                    continue;
                } else if (cn == CTRL_LNRPN) {
                    rpnl = val;
                    data_type = 0x30000;
                    ev.set_type(ME_INVALID);
                    continue;
                } else if (cn == CTRL_PROGRAM) {
                    ev.set_value((hbank << 16) | (lbank << 8) | ev.value());
                    // TODO el.insert(ev);
                    ev.set_type(ME_INVALID);
                    continue;
                }
            } else if (ev.type() == ME_SYSEX) {
                int len = ev.len();
                const uchar *buffer = ev.edata();
                // Yamaha
                if (buffer[0] == 0x43) {
                    int type = buffer[1] & 0xf0;
                    if (type == 0x10) {
                        if (len == 7 && buffer[2] == 0x4c && buffer[3] == 0x08 && buffer[5] == 7) {
                            // part mode
                            // 0 - normal
                            // 1 - DRUM
                            // 2 - DRUM 1
                            // 3 - DRUM 2
                            // 4 - DRUM 3
                            // 5 - DRUM 4
                            if (buffer[6] != 0 && buffer[4] == ev.channel()) {
                                drum_track_value = true;
                            }
                            ev.set_type(ME_INVALID);
                            continue;
                        }
                    }
                }
            }
            el.emplace(i->first, ev);
            ev.set_type(ME_INVALID);
            continue;
        }
        int tick = i->first;
        if (ev.type() == ME_NOTEOFF || ev.velo() == 0) {
            LOGD("-extra note off at %d", tick);
            ev.set_type(ME_INVALID);
            continue;
        }
        MidiEvent note(ME_NOTE, ev.channel(), ev.data_a(), ev.data_b());

        auto k = i;
        ++k;
        for (; k != events_value.end(); ++k) {
            MidiEvent &e = k->second;
            if (e.type() != ME_NOTEON && e.type() != ME_NOTEOFF) {
                continue;
            }
            if ((e.type() == ME_NOTEOFF || (e.type() == ME_NOTEON && e.velo() == 0)) && (e.pitch() == note.pitch())) {
                int t = k->first - tick;
                if (t <= 0) {
                    t = 1;
                }
                note.set_len(t);
                e.set_type(ME_INVALID);
                break;
            }
        }
        if (k == events_value.end()) {
            LOGD("-no note-off for note at %d", tick);
            note.set_len(1);
        }
        el.emplace(tick, note);
        ev.set_type(ME_INVALID);
    }
    events_value = el;
}

//---------------------------------------------------------
//   separateChannel
//    if a track contains events for different midi channels,
//    then split events into separate tracks
//---------------------------------------------------------

void MidiFile::separate_channel() {
    for (loia::usize i = 0; i < tracks_value.size(); ++i) {
        // create a list of channels used in current track
        loia::Vec<int> channel;
        MidiTrack &midi_track = tracks_value[i]; // current track
        for (const auto &ie : midi_track.events()) {
            const MidiEvent &e = ie.second;
            if (e.is_channel_event() && !muse::contains(channel, static_cast<int>(e.channel()))) {
                channel.push_back(e.channel());
            }
        }
        midi_track.set_out_channel(channel.empty() ? 0 : channel[0]);
        loia::usize nn = channel.size();
        if (nn <= 1) {
            continue;
        }
        loia::sort(channel.begin(), channel.end());
        // -- split --
        // insert additional tracks, assign to them found channels
        for (loia::usize ii = 1; ii < nn; ++ii) {
            MidiTrack t;
            t.set_out_channel(channel[ii]);
            tracks_value.insert(tracks_value.begin() + i + ii, loia::move(t));
        }

        //! NOTE: Midi track memory area may be invalid after inserting new elements into tracks
        //!       Let's get the actual track data again
        MidiTrack &actual_midi_track = tracks_value[i];

        // extract all different channel events from current track to inserted tracks
        for (auto ie = actual_midi_track.events().begin(); ie != actual_midi_track.events().end();) {
            const MidiEvent &e = ie->second;
            if (e.is_channel_event()) {
                int ch = e.channel();
                loia::usize idx = muse::index_of(channel, ch);
                MidiTrack &t = tracks_value[i + idx];
                if (&t != &actual_midi_track) {
                    t.insert(ie->first, e);
                    ie = actual_midi_track.events().erase(ie);
                    continue;
                }
            }
            ++ie;
        }
        i += nn - 1;
    }
}
} // namespace mu::iex::midi
