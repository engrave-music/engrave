/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

#include <loia/types.h>

namespace mu::engraving {
struct PitchWheelSpecs {
    //! @note amplitude of the pitch wheel in semitones
    loia::u16 m_amplitude{12};

    //! @note absolute limit of the  wheel pitch value (thus,  pitch shift can be set using values from {-mLimit, mLimit} interval
    loia::u16 m_limit{8192};

    //! @note step of pith wheel in ticks
    loia::u16 m_step{10};
};

//---------------------------------------------------------
//   Event types
//---------------------------------------------------------

enum EventType {
    ME_INVALID = 0,
    ME_NOTEOFF = 0x80,
    ME_NOTEON = 0x90,
    ME_POLYAFTER = 0xa0,
    ME_CONTROLLER = 0xb0, //! Control change message
    ME_PROGRAM = 0xc0,    //! Program change message
    ME_AFTERTOUCH = 0xd0, //! Channel pressure message
    ME_PITCHBEND = 0xe0,
    ME_SYSEX = 0xf0,
    ME_META = 0xff,
    ME_SONGPOS = 0xf2,
    ME_ENDSYSEX = 0xf7,
    ME_CLOCK = 0xf8,
    ME_START = 0xfa,
    ME_CONTINUE = 0xfb,
    ME_STOP = 0xfc,
    ME_SENSE = 0xfe, // active sense (used by yamaha)

    ME_NOTE = 0x1,
    ME_CHORD = 0x2,
    ME_TICK1 = 0x3, // metronome tick akzent
    ME_TICK2 = 0x4, // metronome tick
    ME_EOT = 0x5
};

//---------------------------------------------------------
//   Midi Meta Events
//---------------------------------------------------------

enum {
    META_SEQUENCE_NUMBER = 0,
    META_TEXT = 1,
    META_COPYRIGHT = 2,
    META_TRACK_NAME = 3,
    META_INSTRUMENT_NAME = 4,
    META_LYRIC = 5,
    META_MARKER = 6,
    META_CUE_POINT = 7,
    META_PROGRAM_NAME = 8,    // MIDI Meta Events 8 and 9 were defined as above by the MMA in 1998
    META_DEVICE_NAME = 9,     // It is therefore necessary to redefine MuseScore's private meta events
    META_TRACK_COMMENT = 0xf, // Using the block starting 0x10 seems sensible as that is currently clear
    META_TITLE = 0x10,        // mscore extension
    META_SUBTITLE = 0x11,     // mscore extension
    META_COMPOSER = 0x12,     // mscore extension
    META_TRANSLATOR = 0x13,   // mscore extension
    META_POET = 0x14,         // mscore extension
    META_PORT_CHANGE = 0x21,
    META_CHANNEL_PREFIX = 0x22,
    META_EOT = 0x2f, // end of track
    META_TEMPO = 0x51,
    META_TIME_SIGNATURE = 0x58,
    META_KEY_SIGNATURE = 0x59,
    META_SPECIFIC = 0x7F // sequencer specific
};

//---------------------------------------------------------
//   Midi Controller
//---------------------------------------------------------

enum CntrType {
    CTRL_HBANK = 0x00,
    CTRL_LBANK = 0x20,

    CTRL_HDATA = 0x06,
    CTRL_LDATA = 0x26,

    CTRL_HNRPN = 0x63,
    CTRL_LNRPN = 0x62,

    CTRL_HRPN = 0x65,
    CTRL_LRPN = 0x64,

    CTRL_MODULATION = 0x01,
    CTRL_BREATH = 0x02,
    CTRL_FOOT = 0x04,
    CTRL_PORTAMENTO_TIME_MSB = 0x05,
    CTRL_VOLUME = 0x07,
    CTRL_PANPOT = 0x0a,
    CTRL_EXPRESSION = 0x0b,
    CTRL_PORTAMENTO_TIME_LSB = 0x25,
    CTRL_SUSTAIN = 0x40,
    CTRL_PORTAMENTO = 0x41,
    CTRL_SOSTENUTO = 0x42,
    CTRL_SOFT_PEDAL = 0x43,
    CTRL_HARMONIC_CONTENT = 0x47,
    CTRL_RELEASE_TIME = 0x48,
    CTRL_ATTACK_TIME = 0x49,

    CTRL_BRIGHTNESS = 0x4a,
    CTRL_PORTAMENTO_CONTROL = 0x54,
    CTRL_REVERB_SEND = 0x5b,
    CTRL_CHORUS_SEND = 0x5d,
    CTRL_VARIATION_SEND = 0x5e,

    CTRL_ALL_SOUNDS_OFF = 0x78, // 120
    CTRL_RESET_ALL_CTRL = 0x79, // 121
    CTRL_LOCAL_OFF = 0x7a,      // 122
    CTRL_ALL_NOTES_OFF = 0x7b,  // 123

    // special midi events are mapped to internal
    // controller
    //
    CTRL_PROGRAM = 0x81,
    /*             = 0x82,*/
    CTRL_PRESS = 0x83,
    CTRL_POLYAFTER = 0x84
};

//---------------------------------------------------------
//   MidiCoreEvent
//---------------------------------------------------------

struct MidiCoreEvent {
protected:
    loia::u8 type_value = 0;
    loia::u8 channel_value = 0;
    loia::u8 a_value = 0;
    loia::u8 b_value = 0;

public:
    inline MidiCoreEvent() {}

    inline MidiCoreEvent(loia::u8 t, loia::u8 c, loia::u8 a, loia::u8 b) : type_value(t), channel_value(c), a_value(a), b_value(b) {}

    inline void set(loia::u8 t, loia::u8 c, loia::u8 a, loia::u8 b) {
        type_value = t;
        channel_value = c;
        a_value = a;
        b_value = b;
    }

    inline loia::u8 type() const { return type_value; }

    inline void set_type(loia::u8 t) { type_value = t; }

    inline loia::u8 channel() const { return channel_value; }

    inline void set_channel(loia::u8 c) { channel_value = c; }

    inline loia::u8 data_a() const { return a_value; }

    inline loia::u8 pitch() const { return a_value; }

    inline loia::u8 controller() const { return a_value; }

    inline void set_data_a(int v) { a_value = static_cast<loia::u8>(v); }

    inline void set_pitch(int v) { a_value = static_cast<loia::u8>(v); }

    inline void set_controller(int v) { a_value = static_cast<loia::u8>(v); }

    inline loia::u8 data_b() const { return b_value; }

    inline loia::u8 velo() const { return b_value; }

    inline loia::u8 value() const { return b_value; }

    inline void set_data_b(int v) { b_value = static_cast<loia::u8>(v); }

    inline void set_velo(int v) { b_value = static_cast<loia::u8>(v); }

    inline void set_value(int v) { b_value = static_cast<loia::u8>(v); }

    inline void set_data(int a, int b) {
        a_value = static_cast<loia::u8>(a);
        b_value = static_cast<loia::u8>(b);
    }

    inline void set_data(int t, int a, int b) {
        type_value = static_cast<loia::u8>(t);
        a_value = static_cast<loia::u8>(a);
        b_value = static_cast<loia::u8>(b);
    }

    inline bool is_channel_event() const {
        switch (type_value) {
            case ME_NOTEOFF:
            case ME_NOTEON:
            case ME_POLYAFTER:
            case ME_CONTROLLER:
            case ME_PROGRAM:
            case ME_AFTERTOUCH:
            case ME_PITCHBEND:
            case ME_NOTE:
            case ME_CHORD: return true;
            default: break;
        }

        return false;
    }

    inline bool operator==(const MidiCoreEvent &e) const noexcept {
        return e.type_value == type_value && e.channel_value == channel_value && e.a_value == a_value && e.b_value == b_value;
    }

    inline loia::u32 to_package() const {
        union {
            unsigned char data_as_bytes[4];
            loia::u32 data_as_uint32 = 0;
        } u;

        switch (type()) {
            case EventType::ME_NOTEOFF:
                u.data_as_bytes[0] = 0x80 | channel();
                u.data_as_bytes[1] = static_cast<unsigned char>(pitch());
                u.data_as_bytes[2] = 0;
                u.data_as_bytes[3] = 0;
                break;

            case EventType::ME_NOTEON:
                u.data_as_bytes[0] = 0x90 | channel();
                u.data_as_bytes[1] = static_cast<unsigned char>(pitch());
                u.data_as_bytes[2] = static_cast<unsigned char>(velo());
                u.data_as_bytes[3] = 0;
                break;

            case EventType::ME_CONTROLLER:
                u.data_as_bytes[0] = 0xB0 | channel();
                u.data_as_bytes[1] = static_cast<unsigned char>(controller());
                u.data_as_bytes[2] = static_cast<unsigned char>(value());
                u.data_as_bytes[3] = 0;
                break;

            case EventType::ME_PROGRAM:
                u.data_as_bytes[0] = 0xC0 | channel();
                u.data_as_bytes[1] = static_cast<unsigned char>(value());
                u.data_as_bytes[2] = 0;
                u.data_as_bytes[3] = 0;
                break;

            case EventType::ME_PITCHBEND:
                u.data_as_bytes[0] = 0xE0 | channel();
                u.data_as_bytes[1] = pitch() & 0x7F;
                u.data_as_bytes[2] = static_cast<unsigned char>(pitch() >> 7);
                u.data_as_bytes[3] = 0;
                break;

            default: break;
        }
        return u.data_as_uint32;
    }
};
} // namespace mu::engraving
