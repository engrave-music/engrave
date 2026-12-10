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

#include <loia/btree.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "io/iodevice.h"

//! Keep the MIDI event header's byte type available before including it.
using uchar = unsigned char;

#include "../midishared/midievent.h"

namespace mu::iex::midi {
using MidiIODevice = muse::io::IODevice;

struct MidiTrack {
private:
    loia::BTreeMultiMap<int, MidiEvent> events_value;
    int out_channel_value;
    int out_port_value;
    bool drum_track_value;

public:
    MidiTrack();
    MidiTrack(const MidiTrack &) = default;
    MidiTrack &operator=(const MidiTrack &) = default;
    MidiTrack(MidiTrack &&) noexcept = default;
    MidiTrack &operator=(MidiTrack &&) noexcept = default;
    ~MidiTrack() noexcept;

    bool empty() const;

    inline const loia::BTreeMultiMap<int, MidiEvent> &events() const { return events_value; }

    inline loia::BTreeMultiMap<int, MidiEvent> &events() { return events_value; }

    inline int out_channel() const { return out_channel_value; }

    void set_out_channel(int n);

    inline int out_port() const { return out_port_value; }

    inline void set_out_port(int n) { out_port_value = n; }

    inline bool drum_track() const { return drum_track_value; }

    void insert(int tick, const MidiEvent &);
    void merge_note_on_off();
};

//---------------------------------------------------------
//   MidiFile
//---------------------------------------------------------

struct MidiFile {
private:
    MidiIODevice *fp;
    loia::Vec<MidiTrack> tracks_value;
    int division_value;
    bool is_division_in_tps_value; ///< ticks per second, alternative - ticks per beat
    int format_value;
    bool no_running_status; ///< do not use running status on output

    int status;
    int click;
    loia::usize read_end; ///< Exclusive end of the device or current track body.

    //! Set when a low-level write() fails. The per-event helpers cannot return
    //! a status, so the top-level write() surfaces the error instead.
    bool write_error = false;
    bool bad_format_ = false;
    loia::String error_;

    void set_read_error(loia::StrView msg);
    void write_event(const MidiEvent &event);

protected:
    // write
    bool write(const void *, loia::i64);
    void write_short(int);
    void write_long(int);
    bool write_track(const MidiTrack &);
    void putvl(unsigned);

    inline void put(unsigned char c) { write(&c, 1); }

    void write_status(int type, int channel);

    // read
    void read(void *, loia::usize);
    loia::Vec<unsigned char> read_payload(loia::usize length);
    int getvl();
    int read_short();
    loia::u32 read_long();
    bool read_event(MidiEvent &);
    bool read_track();

    inline void reset_running_status() { status = -1; }

public:
    MidiFile();
    bool read(MidiIODevice *);
    bool write(MidiIODevice *);

    inline loia::Vec<MidiTrack> &tracks() { return tracks_value; }

    inline const loia::Vec<MidiTrack> &tracks() const { return tracks_value; }

    inline int format() const { return format_value; }

    inline void set_format(int fmt) { format_value = fmt; }

    inline int division() const { return division_value; }

    inline bool is_division_in_tps() const { return is_division_in_tps_value; }

    inline void set_division(int val) { division_value = val; }

    inline bool has_read_error() const { return bad_format_; }

    inline const loia::String &read_error() const { return error_; }

    void separate_channel();
};
} // namespace mu::iex::midi
