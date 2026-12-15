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

export module engrave.score.types.core;

import loia;
import engrave.base;
import engrave.draw;

export namespace engrave::score {
enum struct Err {
    UNDEFINED = -1,
    NO_ERROR = 0,
    UNKNOWN_ERROR = 2000,

    // file
    FILE_UNKNOWN_ERROR = 2001,
    FILE_NOT_FOUND = 2002,
    FILE_OPEN_ERROR = 2003,
    FILE_BAD_FORMAT = 2004,
    FILE_UNKNOWN_TYPE = 2005,
    FILE_TOO_OLD = 2006,
    FILE_TOO_NEW = 2007,
    FILE_OLD300_FORMAT = 2008,
    FILE_CORRUPTED = 2009,
    FILE_CRITICALLY_CORRUPTED = 2010,

    USER_ABORT = 2011,
    IGNORE_ERROR = 2012
};

struct EngravingError {
    Err code = Err::UNKNOWN_ERROR;
    loia::String message;

    inline loia::String to_string() const { return loia::format("[{}] {}", static_cast<int>(code), message); }
};

template <typename T = void>
using EngravingResult = loia::Expected<T, EngravingError>;

inline loia::Unexpected<EngravingError> make_error(Err err, loia::String text) {
    return loia::Unexpected(EngravingError{err, loia::move(text)});
}

loia::Unexpected<EngravingError> make_error(Err err, loia::StrView file_path = {});

struct EID {
    // max size of base64 string of 64-bit int is ceil(log(2^64) / log(64)) = 11
    static constexpr loia::usize max_uin_t64_bas_e64_size = 11;
    // 2 * uint64_t as base64 + separator
    static constexpr loia::usize max_str_size = 2 * ::engrave::score::EID::max_uin_t64_bas_e64_size + 1;

    inline bool is_valid() const {
        return first_ != ::engrave::score::EID::invalid_value || second_ != ::engrave::score::EID::invalid_value;
    }

    inline bool operator==(const EID &other) const noexcept { return first_ == other.first_ && second_ == other.second_; }

    // The two values the text form encodes; 0xFFFFFFFFFFFFFFFF is INVALID.
    inline loia::u64 first() const { return first_; }

    inline loia::u64 second() const { return second_; }

    char *to_chars(char *first, char *last) const;
    loia::String to_string() const;
    // Strict: a value that is not two non-empty halves of at most
    // MAX_UINT64_BASE64_SIZE base64 characters gives EID::invalid(), where upstream
    // ignored a wrong part count, accepted any character (OR-ing 0xFFFFFFFFFFFFFFFF
    // into the half) and shifted the excess bits of a longer half out.
    static EID from_string(loia::StrView v);

    static inline EID from_std_string(loia::StrView v) { return from_string(v); }

    static inline EID from_parts(loia::u64 first, loia::u64 second) { return EID(first, second); }

    static EID new_unique();

    static inline EID invalid() { return EID(::engrave::score::EID::invalid_value, ::engrave::score::EID::invalid_value); }

    // Sequential ids for MScore::deterministic_ids.
    static EID new_unique_sequential(loia::u64 &max_val);
    static void update_max_sequential_val(const EID &cur_eid, loia::u64 &max_val);

private:
    EID() = delete;

    inline EID(loia::u64 f, loia::u64 s) : first_(f), second_(s) {}

    static constexpr loia::u64 invalid_value = loia::u64(-1);

    loia::u64 first_ = ::engrave::score::EID::invalid_value;
    loia::u64 second_ = ::engrave::score::EID::invalid_value;

    friend struct loia::Hash<EID>;
};
} // namespace engrave::score

export namespace loia {
template <>
struct Hash<engrave::score::EID> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const engrave::score::EID &eid) const noexcept {
        return hash_combine(hash_u64(eid.first_), hash_u64(eid.second_));
    }
};
} // namespace loia

export inline engrave::base::logger::Stream &operator<<(engrave::base::logger::Stream &s, const engrave::score::EID &v) {
    s << v.to_string();
    return s;
}

export namespace engrave::score {
//---------------------------------------------------------
//   LayoutMode
//    PAGE   The normal page view, honors page and line breaks.
//    LINE   The panoramic view, one long system
//    FLOAT  The "reflow" mode, ignore page and line breaks, stave spacer up, fixed and down
//    SYSTEM The "never ending page", page break are turned into line break
//---------------------------------------------------------

enum struct LayoutMode : char { PAGE, FLOAT, LINE, SYSTEM, HORIZONTAL_FIXED };

struct LayoutOptions {
    LayoutMode mode = LayoutMode::PAGE;

    bool is_show_v_box = true;
    double note_head_width = 0.0;

    inline bool is_mode(LayoutMode m) const { return mode == m; }

    inline bool is_linear_mode() const { return mode == LayoutMode::LINE || mode == LayoutMode::HORIZONTAL_FIXED; }
};

struct PitchWheelSpecs {
    //! @note amplitude of the pitch wheel in semitones
    loia::u16 amplitude{12};

    //! @note absolute limit of the wheel pitch value (thus, pitch shift can be set using values from {-limit, limit} interval)
    loia::u16 limit{8192};

    //! @note step of pitch wheel in ticks
    loia::u16 step{10};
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

enum MidiMetaEvent {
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
};

enum struct Grip : signed char {
    NO_GRIP = -1,
    START = 0,
    END = 1, // arpeggio etc.
    LEFT = START,
    RIGHT = END, // aliases for dynamic
    MIDDLE = 2,
    APERTURE = 3, // Line
    /*START, END , */
    BEZIER1 = 2,
    SHOULDER = 3,
    BEZIER2 = 4,
    DRAG = 5, // Slur
    GRIPS = 6 // number of grips for slur
};

using staff_idx_t = loia::usize;

using track_idx_t = loia::usize;
using TracksMap = loia::BTreeMultiMap<track_idx_t, track_idx_t>;

using voice_idx_t = loia::usize;

using system_idx_t = loia::usize;
using part_idx_t = loia::usize;
using page_idx_t = loia::usize;

using string_idx_t = loia::usize;

using semitone_t = loia::i8;

///   The value of this enum determines the "stacking order"
///   of elements on the canvas.
///   Note: keep in sync with array in TConv
enum struct ElementType : unsigned char {
    INVALID = 0,
    BRACKET_ITEM,
    PART,
    SHARED_PART,
    STAFF,
    SCORE,
    TEXT,
    LAYOUT_BREAK,
    MEASURE_NUMBER,
    MMREST_RANGE,
    INSTRUMENT_NAME,
    BAR_LINE,
    STAFF_LINES,
    SYSTEM_DIVIDER,
    SLUR,
    SLUR_SEGMENT,
    TIE,
    TIE_SEGMENT,
    LAISSEZ_VIB,
    LAISSEZ_VIB_SEGMENT,
    PARTIAL_TIE,
    PARTIAL_TIE_SEGMENT,
    STEM_SLASH,
    ARPEGGIO,
    CHORD_BRACKET,
    ACCIDENTAL,
    LEDGER_LINE,
    STEM, // list STEM before NOTE: notes in TAB might 'break' stems
    HOOK, // and this requires stems to be drawn before notes
    NOTE, // elements from CLEF to TIMESIG need to be in the order
    CLEF, // in which they appear in a measure
    KEYSIG,
    AMBITUS,
    TIMESIG,
    REST,
    MMREST,
    DEAD_SLAPPED,
    SYMBOL,
    BREATH,
    MEASURE_REPEAT,
    ARTICULATION,
    ORNAMENT,
    FERMATA,
    CHORDLINE,
    DYNAMIC,
    EXPRESSION,
    BEAM,
    LYRICS,
    FIGURED_BASS,
    FIGURED_BASS_ITEM,
    MARKER,
    JUMP,
    FINGERING,
    TUPLET,
    TEMPO_TEXT,
    STAFF_TEXT,
    SYSTEM_TEXT,
    STAVE_SHARING_LABEL,
    SOUND_FLAG,
    PLAY_COUNT_TEXT,
    PLAYTECH_ANNOTATION,
    CAPO,
    STRING_TUNINGS,
    TRIPLET_FEEL,
    REHEARSAL_MARK,
    INSTRUMENT_CHANGE,
    STAFFTYPE_CHANGE,
    FRET_DIAGRAM,
    HARMONY,
    HARP_DIAGRAM,
    BEND,
    TREMOLOBAR,
    VOLTA,
    VOLTA_SEGMENT,
    HAIRPIN,
    HAIRPIN_SEGMENT,
    OTTAVA,
    OTTAVA_SEGMENT,
    TRILL,
    TRILL_SEGMENT,
    LET_RING,
    LET_RING_SEGMENT,
    GRADUAL_TEMPO_CHANGE,
    GRADUAL_TEMPO_CHANGE_SEGMENT,
    VIBRATO,
    VIBRATO_SEGMENT,
    PALM_MUTE,
    PALM_MUTE_SEGMENT,
    WHAMMY_BAR,
    WHAMMY_BAR_SEGMENT,
    RASGUEADO,
    RASGUEADO_SEGMENT,
    HARMONIC_MARK,
    HARMONIC_MARK_SEGMENT,
    PICK_SCRAPE,
    PICK_SCRAPE_SEGMENT,
    TEXTLINE,
    TEXTLINE_SEGMENT,
    PEDAL,
    PEDAL_SEGMENT,
    LYRICSLINE,
    LYRICSLINE_SEGMENT,
    PARTIAL_LYRICSLINE,
    PARTIAL_LYRICSLINE_SEGMENT,
    GLISSANDO,
    GLISSANDO_SEGMENT,
    NOTELINE,
    NOTELINE_SEGMENT,
    SPACER,
    STAFF_STATE,
    NOTEHEAD,
    NOTEDOT,
    IMAGE,
    MEASURE,
    TAB_DURATION_SYMBOL,
    FSYMBOL,
    PAGE,
    TEXTLINE_BASE,
    BRACKET,
    SEGMENT,
    SYSTEM,
    CHORD,
    HBOX,
    VBOX,
    TBOX,
    FBOX,
    BAGPIPE_EMBELLISHMENT,
    STICKING,
    GRACE_NOTES_GROUP,
    GUITAR_BEND,
    GUITAR_BEND_SEGMENT,
    GUITAR_BEND_HOLD,
    GUITAR_BEND_HOLD_SEGMENT,
    GUITAR_BEND_TEXT,
    TREMOLO_TWOCHORD,
    TREMOLO_SINGLECHORD,
    TIME_TICK_ANCHOR,
    PARENTHESIS,
    HAMMER_ON_PULL_OFF,
    HAMMER_ON_PULL_OFF_SEGMENT,
    HAMMER_ON_PULL_OFF_TEXT,
    TAPPING,
    TAPPING_HALF_SLUR,
    TAPPING_HALF_SLUR_SEGMENT,
    TAPPING_TEXT,
    JIANPU_OCTAVE_DOT,
    JIANPU_DURATION_LINE,

    ROOT_ITEM,
    DUMMY,

    MAXTYPE
};

inline constexpr loia::usize tot_element_types = static_cast<loia::usize>(ElementType::MAXTYPE);

// Items must be added here to enable autoplace
// Add new types to the appropriate group below as needed
constexpr bool autoplace_applies_to_type(ElementType type) {
    switch (type) {
        // Ties, slurs and lines with their segments
        case ElementType::SLUR:
        case ElementType::SLUR_SEGMENT:
        case ElementType::TIE:
        case ElementType::TIE_SEGMENT:
        case ElementType::LAISSEZ_VIB:
        case ElementType::LAISSEZ_VIB_SEGMENT:
        case ElementType::PARTIAL_TIE:
        case ElementType::PARTIAL_TIE_SEGMENT:
        case ElementType::VOLTA:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::HAIRPIN:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::OTTAVA:
        case ElementType::OTTAVA_SEGMENT:
        case ElementType::TRILL:
        case ElementType::TRILL_SEGMENT:
        case ElementType::LET_RING:
        case ElementType::LET_RING_SEGMENT:
        case ElementType::GRADUAL_TEMPO_CHANGE:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::VIBRATO:
        case ElementType::VIBRATO_SEGMENT:
        case ElementType::PALM_MUTE:
        case ElementType::PALM_MUTE_SEGMENT:
        case ElementType::WHAMMY_BAR:
        case ElementType::WHAMMY_BAR_SEGMENT:
        case ElementType::RASGUEADO:
        case ElementType::RASGUEADO_SEGMENT:
        case ElementType::HARMONIC_MARK:
        case ElementType::HARMONIC_MARK_SEGMENT:
        case ElementType::PICK_SCRAPE:
        case ElementType::PICK_SCRAPE_SEGMENT:
        case ElementType::TEXTLINE:
        case ElementType::TEXTLINE_SEGMENT:
        case ElementType::PEDAL:
        case ElementType::PEDAL_SEGMENT:
        case ElementType::LYRICSLINE:
        case ElementType::LYRICSLINE_SEGMENT:
        case ElementType::PARTIAL_LYRICSLINE:
        case ElementType::PARTIAL_LYRICSLINE_SEGMENT:
        case ElementType::GLISSANDO:
        case ElementType::GLISSANDO_SEGMENT:
        case ElementType::NOTELINE:
        case ElementType::NOTELINE_SEGMENT:
        case ElementType::GUITAR_BEND:
        case ElementType::GUITAR_BEND_SEGMENT:
        case ElementType::GUITAR_BEND_HOLD:
        case ElementType::GUITAR_BEND_HOLD_SEGMENT:
        case ElementType::HAMMER_ON_PULL_OFF:
        case ElementType::HAMMER_ON_PULL_OFF_SEGMENT:
        case ElementType::TAPPING:
        case ElementType::TAPPING_HALF_SLUR:
        case ElementType::TAPPING_HALF_SLUR_SEGMENT:

        // Measure/system attachments
        case ElementType::MEASURE_NUMBER:
        case ElementType::MMREST_RANGE:

        // Note/measure-attached texts and symbols
        case ElementType::TIMESIG:
        case ElementType::REST:
        case ElementType::MMREST:
        case ElementType::ARTICULATION:
        case ElementType::ORNAMENT:
        case ElementType::FERMATA:
        case ElementType::DYNAMIC:
        case ElementType::EXPRESSION:
        case ElementType::LYRICS:
        case ElementType::FIGURED_BASS:
        case ElementType::MARKER:
        case ElementType::JUMP:
        case ElementType::FINGERING:
        case ElementType::TUPLET:
        case ElementType::TEMPO_TEXT:
        case ElementType::STAFF_TEXT:
        case ElementType::SYSTEM_TEXT:
        case ElementType::STAVE_SHARING_LABEL:
        case ElementType::PLAY_COUNT_TEXT:
        case ElementType::PLAYTECH_ANNOTATION:
        case ElementType::CAPO:
        case ElementType::STRING_TUNINGS:
        case ElementType::TRIPLET_FEEL:
        case ElementType::REHEARSAL_MARK:
        case ElementType::INSTRUMENT_CHANGE:
        case ElementType::FRET_DIAGRAM:
        case ElementType::HARMONY:
        case ElementType::HARP_DIAGRAM:
        case ElementType::STICKING: return true;
        default: return false;
    }
}

using ElementTypeSet = loia::HashSet<ElementType>;

// ========================================
// ========================================
using real_t = engrave::base::real_t;
using ID = engrave::base::ID;

using Point = engrave::base::Point;
using PointF = engrave::base::PointF; // P_TYPE::POINT
using RectF = engrave::base::RectF;
using LineF = engrave::base::LineF;
using SizeF = engrave::base::SizeF;                   // P_TYPE::SIZE
using PainterPath = engrave::base::draw::PainterPath; // P_TYPE::PATH
using ScaleF = engrave::base::ScaleF;                 // P_TYPE::SCALE
using PairF = engrave::base::PairF;                   // P_TYPE::PAIR_REAL
using PolygonF = engrave::base::PolygonF;

using Color = engrave::base::draw::Color; // P_TYPE::COLOR

enum struct OrnamentStyle : unsigned char { DEFAULT, BAROQUE };

// P_TYPE::GLISS_STYLE
enum struct GlissandoStyle : unsigned char { CHROMATIC, WHITE_KEYS, BLACK_KEYS, DIATONIC, PORTAMENTO };

// P_TYPE::ALIGN
enum struct AlignV : unsigned char { TOP, VCENTER, BOTTOM, BASELINE };

enum struct AlignH : unsigned char { LEFT, RIGHT, HCENTER, JUSTIFY };

enum struct InstrumentNamesAlign : unsigned char {
    // Represents possible INSTRUMENT_STAFF alignment combinations
    RIGHT_RIGHT,
    CENTER_RIGHT,
    CENTER_CENTER,
    LEFT_RIGHT,
};

enum struct InstrumentNamesFormat : unsigned char {
    NAME_IN_TRANSP_NUM,
    NAME_NUM_IN_TRANSP,
    TRANSP_NAME_NUM,
    CUSTOM,
};

struct Align {
    AlignH horizontal = AlignH::LEFT;
    AlignV vertical = AlignV::TOP;

    Align() = default;

    inline Align(AlignH ah, AlignV av) : horizontal(ah), vertical(av) {}

    inline Align(AlignH a) : horizontal(a) {}

    inline Align(AlignV a) : vertical(a) {}

    inline Align &operator=(AlignH a) {
        horizontal = a;
        return *this;
    }

    inline Align &operator=(AlignV a) {
        vertical = a;
        return *this;
    }

    inline bool operator==(const Align &a) const { return a.vertical == vertical && a.horizontal == horizontal; }

    inline bool operator==(const AlignV &a) const { return a == vertical; }

    inline bool operator==(const AlignH &a) const { return a == horizontal; }
};

// P_TYPE::PLACEMENT_V
enum struct PlacementV : unsigned char { ABOVE, BELOW };

// P_TYPE::PLACEMENT_H
enum struct PlacementH : unsigned char { LEFT, CENTER, RIGHT };

// P_TYPE::TEXT_PLACE
enum struct TextPlace : unsigned char { AUTO, ABOVE, BELOW, LEFT };

// P_TYPE::DIRECTION
enum struct DirectionV : unsigned char { AUTO, UP, DOWN };

// P_TYPE::DIRECTION_H
enum struct DirectionH : unsigned char { AUTO, LEFT, RIGHT };

// P_TYPE::ORIENTATION
enum struct Orientation : signed char { VERTICAL, HORIZONTAL };

enum struct SharedLabelOrientation : signed char {
    HORIZONTAL,
    VERTICAL,
    VOICE,
};

enum struct AutoOnOff : unsigned char { AUTO, ON, OFF };

enum struct AutoCustomHide : unsigned char { AUTO, CUSTOM, HIDE };

//! Note: from lowest to highest priority
enum struct VoiceAssignment : unsigned char { ALL_VOICE_IN_INSTRUMENT, ALL_VOICE_IN_STAFF, CURRENT_VOICE_ONLY };

// P_TYPE::BEAM_MODE
//! Note: for historical reasons, these have strange names
//!
enum struct BeamMode : signed char {
    INVALID = -1,
    AUTO,
    NONE,
    BEGIN,
    // TODO:
    // strange names aside, mscx files refer to BEGIN16 and BEGIN32 as begin32/begin64, which would describe the 3rd and 4th beams,
    // which is wildly incorrect.These enum names are CORRECT, but I haven't touched the mscx files yet.
    // changing this for the save files would necessitate some serious file version / import work. -A
    BEGIN16,
    BEGIN32,
    MID,
    END
};

enum struct DurationType : signed char {
    V_LONG,
    V_BREVE,
    V_WHOLE,
    V_HALF,
    V_QUARTER,
    V_EIGHTH,
    V_16TH,
    V_32ND,
    V_64TH,
    V_128TH,
    V_256TH,
    V_512TH,
    V_1024TH,
    V_ZERO,
    V_MEASURE,
    V_INVALID
};

// P_TYPE::DURATION_TYPE_WITH_DOTS
struct DurationTypeWithDots {
    DurationType type = DurationType::V_INVALID;
    int dots = 0;
    DurationTypeWithDots() = default;

    inline DurationTypeWithDots(DurationType t, int d = 0) : type(t), dots(d) {}

    inline bool operator==(const DurationTypeWithDots &other) const { return other.type == type && other.dots == dots; }
};

// P_TYPE::LAYOUTBREAK_TYPE
enum struct LayoutBreakType : unsigned char { PAGE, LINE, SECTION, NOBREAK };

// P_TYPE::VELO_TYPE
enum struct VeloType : unsigned char { OFFSET_VAL, USER_VAL };

// P_TYPE::BARLINE_TYPE
enum struct BarLineType {
    NORMAL = 1,
    SINGLE = BarLineType::NORMAL,
    DOUBLE = 2,
    START_REPEAT = 4,
    LEFT_REPEAT = BarLineType::START_REPEAT,
    END_REPEAT = 8,
    RIGHT_REPEAT = BarLineType::END_REPEAT,
    BROKEN = 0x10,
    DASHED = BarLineType::BROKEN,
    END = 0x20,
    FINAL = BarLineType::END,
    END_START_REPEAT = 0x40,
    LEFT_RIGHT_REPEAT = BarLineType::END_START_REPEAT,
    DOTTED = 0x80,
    REVERSE_END = 0x100,
    REVERSE_FINALE = BarLineType::REVERSE_END,
    HEAVY = 0x200,
    DOUBLE_HEAVY = 0x400,
};

constexpr BarLineType operator|(BarLineType t1, BarLineType t2) {
    return static_cast<BarLineType>(static_cast<int>(t1) | static_cast<int>(t2));
}

constexpr bool operator&(BarLineType t1, BarLineType t2) { return static_cast<int>(t1) & static_cast<int>(t2); }

enum struct MeasureNumberPlacement { ABOVE_SYSTEM, BELOW_SYSTEM, ON_SYSTEM_OBJECT_STAVES, ON_ALL_STAVES };

// P_TYPE::NOTEHEAD_TYPE
enum struct NoteHeadType : signed char { HEAD_AUTO = -1, HEAD_WHOLE = 0, HEAD_HALF = 1, HEAD_QUARTER = 2, HEAD_BREVIS = 3, HEAD_TYPES };

// P_TYPE::NOTEHEAD_SCHEME
enum struct NoteHeadScheme : signed char {
    HEAD_AUTO = -1,
    HEAD_NORMAL,
    HEAD_PITCHNAME,
    HEAD_PITCHNAME_NO_ACCIDENTALS,
    HEAD_PITCHNAME_GERMAN,
    HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS,
    HEAD_SOLFEGE,
    HEAD_SOLFEGE_FIXED,
    HEAD_SHAPE_NOTE_4,
    HEAD_SHAPE_NOTE_7_AIKIN,
    HEAD_SHAPE_NOTE_7_FUNK,
    HEAD_SHAPE_NOTE_7_WALKER,
    HEAD_SCHEMES
};

// P_TYPE::NOTEHEAD_GROUP
enum struct NoteHeadGroup : signed char {
    HEAD_NORMAL = 0,
    HEAD_CROSS,
    HEAD_PLUS,
    HEAD_XCIRCLE,
    HEAD_WITHX,
    HEAD_TRIANGLE_UP,
    HEAD_TRIANGLE_DOWN,
    HEAD_SLASHED1,
    HEAD_SLASHED2,
    HEAD_DIAMOND,
    HEAD_DIAMOND_OLD,
    HEAD_CIRCLED,
    HEAD_CIRCLED_LARGE,
    HEAD_LARGE_ARROW,
    HEAD_BREVIS_ALT,

    HEAD_SLASH,
    HEAD_LARGE_DIAMOND,

    HEAD_SOL,
    HEAD_LA,
    HEAD_FA,
    HEAD_MI,
    HEAD_DO,
    HEAD_RE,
    HEAD_TI,

    HEAD_HEAVY_CROSS,
    HEAD_HEAVY_CROSS_HAT,

    // not exposed from here
    HEAD_DO_WALKER,
    HEAD_RE_WALKER,
    HEAD_TI_WALKER,
    HEAD_DO_FUNK,
    HEAD_RE_FUNK,
    HEAD_TI_FUNK,

    HEAD_DO_NAME,
    HEAD_DI_NAME,
    HEAD_RA_NAME,
    HEAD_RE_NAME,
    HEAD_RI_NAME,
    HEAD_ME_NAME,
    HEAD_MI_NAME,
    HEAD_FA_NAME,
    HEAD_FI_NAME,
    HEAD_SE_NAME,
    HEAD_SOL_NAME,
    HEAD_LE_NAME,
    HEAD_LA_NAME,
    HEAD_LI_NAME,
    HEAD_TE_NAME,
    HEAD_TI_NAME,
    HEAD_SI_NAME,

    HEAD_A_SHARP,
    HEAD_A,
    HEAD_A_FLAT,
    HEAD_B_SHARP,
    HEAD_B,
    HEAD_B_FLAT,
    HEAD_C_SHARP,
    HEAD_C,
    HEAD_C_FLAT,
    HEAD_D_SHARP,
    HEAD_D,
    HEAD_D_FLAT,
    HEAD_E_SHARP,
    HEAD_E,
    HEAD_E_FLAT,
    HEAD_F_SHARP,
    HEAD_F,
    HEAD_F_FLAT,
    HEAD_G_SHARP,
    HEAD_G,
    HEAD_G_FLAT,
    HEAD_H,
    HEAD_H_SHARP,

    HEAD_SWISS_RUDIMENTS_FLAM,
    HEAD_SWISS_RUDIMENTS_DOUBLE,

    HEAD_CUSTOM,
    HEAD_GROUPS,
    HEAD_INVALID = -1
};

// P_TYPE::CLEF_TYPE
// keep in sync with clefTable in clef.cpp, CLEF_TYPES in typesconv.cpp and CLEF_INFOS in exportxml.cpp
enum struct ClefType : signed char {
    INVALID = -1,
    G = 0,
    G15_MB,
    G8_VB,
    G8_VA,
    G15_MA,
    G8_VB_O,
    G8_VB_P,
    G_1,
    C1,
    C2,
    C3,
    C4,
    C5,
    C_19C,
    C1_F18C,
    C3_F18C,
    C4_F18C,
    C1_F20C,
    C3_F20C,
    C4_F20C,
    F,
    F15_MB,
    F8_VB,
    F_8VA,
    F_15MA,
    F_B,
    F_C,
    F_F18C,
    F_19C,
    PERC,
    PERC2,
    TAB,
    TAB4,
    TAB_SERIF,
    TAB4_SERIF,
    // new clefs to be added between here
    C4_8VB,
    G8_VB_C,
    // and here in oder to not break TAB clef style
    MAX
};

enum struct ClefToBarlinePosition : unsigned char { AUTO, BEFORE, AFTER };

// P_TYPE::DYNAMIC_TYPE
enum struct DynamicType : unsigned char {
    OTHER,
    PPPPPP,
    PPPPP,
    PPPP,
    PPP,
    PP,
    P,
    MP,
    MF,
    F,
    FF,
    FFF,
    FFFF,
    FFFFF,
    FFFFFF,
    FP,
    PF,
    SF,
    SFZ,
    SFF,
    SFFZ,
    SFFF,
    SFFFZ,
    SFP,
    SFPP,
    RFZ,
    RF,
    FZ,
    M,
    R,
    S,
    Z,
    N,
    LAST
};

// P_TYPE::DYNAMIC_SPEED
enum struct DynamicSpeed : unsigned char { SLOW, NORMAL, FAST };

// P_TYPE::LINE_TYPE
enum struct LineType : unsigned char { SOLID, DASHED, DOTTED };

// P_TYPE::HOOK_TYPE
enum struct HookType : unsigned char { NONE, HOOK_90, HOOK_45, HOOK_90T, ARROW, ARROW_FILLED, ROSETTE };

// P_TYPE::KEY_MODE
enum struct KeyMode : signed char { UNKNOWN = -1, NONE, MAJOR, MINOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYDIAN, AEOLIAN, IONIAN, LOCRIAN };

// P_TYPE::INT
enum struct ArpeggioType : unsigned char { NORMAL, UP, DOWN, BRACKET, UP_STRAIGHT, DOWN_STRAIGHT };

enum struct IntervalStep : unsigned char { UNISON, SECOND, THIRD, FOURTH, FIFTH, SIXTH, SEVENTH, OCTAVE };

enum struct IntervalType : unsigned char { AUTO, AUGMENTED, MAJOR, PERFECT, MINOR, DIMINISHED };

enum struct InstrumentLabelVisibility : unsigned char { LONG, SHORT, HIDE, AUTO };

struct OrnamentInterval {
    IntervalStep step = IntervalStep::SECOND;
    IntervalType type = IntervalType::AUTO;

    OrnamentInterval() = default;

    inline OrnamentInterval(IntervalStep s, IntervalType t) : step(s), type(t) {}

    inline bool operator==(const OrnamentInterval &interval) const { return step == interval.step && type == interval.type; }

    static inline bool is_perfect_step(IntervalStep step) {
        static constexpr IntervalStep vals[] = {IntervalStep::UNISON, IntervalStep::FOURTH, IntervalStep::FIFTH, IntervalStep::OCTAVE};
        static const loia::HashSet<IntervalStep> perfect_steps = loia::HashSet<IntervalStep>::from_span(vals);
        return engrave::base::contains(perfect_steps, step);
    }

    inline bool is_perfect() const { return is_perfect_step(step); }
};

inline const OrnamentInterval default_ornament_interval = OrnamentInterval(IntervalStep::SECOND, IntervalType::AUTO);

enum struct OrnamentShowAccidental : unsigned char {
    DEFAULT,
    ANY_ALTERATION,
    ALWAYS,
};

enum struct PartialSpannerDirection : signed char { NONE = -1, INCOMING, OUTGOING, BOTH };

enum ChordStylePreset : unsigned char { STANDARD, JAZZ, LEGACY, CUSTOM };

enum struct DisplayCapoChordType : unsigned char { CONCERT, BOTH, TRANSPOSED };

// P_TYPE::PARENTHESES_MODE
enum struct ParenthesesMode : unsigned char {
    NONE = 0x0,
    LEFT = 0x1,
    RIGHT = 0x2,
    BOTH = 0x3,
};

constexpr bool operator&(const ParenthesesMode &t1, const ParenthesesMode &t2) { return static_cast<int>(t1) & static_cast<int>(t2); }

constexpr bool operator|(const ParenthesesMode &t1, const ParenthesesMode &t2) { return static_cast<int>(t1) | static_cast<int>(t2); }

constexpr void operator|=(ParenthesesMode &t1, const ParenthesesMode &t2) {
    int t1i = static_cast<int>(t1);
    t1i |= static_cast<int>(t2);
    t1 = ParenthesesMode(t1i);
}

constexpr void operator&=(ParenthesesMode &t1, const ParenthesesMode &t2) {
    int t1i = static_cast<int>(t1);
    t1i &= static_cast<int>(t2);
    t1 = ParenthesesMode(t1i);
}

enum RepeatPlayCountPreset : unsigned char { X_N, N_X, PLAY_N_TIMES, N_REPEATS };

// Must be in sync with textStyles (in textstyle.cpp)
// P_TYPE::TEXT_STYLE
enum struct TextStyleType : unsigned char {
    DEFAULT,

    // Page-oriented styles
    TITLE,
    SUBTITLE,
    COMPOSER,
    LYRICIST,
    TRANSLATOR,
    FRAME,
    INSTRUMENT_EXCERPT,
    INSTRUMENT_LONG,
    INSTRUMENT_SHORT,
    INSTRUMENT_CHANGE,
    GROUP_BRACKET,
    HEADER,
    FOOTER,
    COPYRIGHT,
    PAGE_NUMBER,

    // Measure-oriented styles
    MEASURE_NUMBER,
    MEASURE_NUMBER_ALTERNATE,
    MMREST_RANGE,

    // System-level styles
    TEMPO,
    TEMPO_CHANGE,
    METRONOME,
    REPEAT_PLAY_COUNT,
    REPEAT_LEFT,  // align to start of measure
    REPEAT_RIGHT, // align to end of measure
    REHEARSAL_MARK,
    SYSTEM,

    // Staff oriented styles
    STAFF,
    STAVE_SHARING,
    EXPRESSION,
    DYNAMICS,
    HAIRPIN,
    LYRICS_ODD,
    LYRICS_EVEN,
    HARMONY_A,
    HARMONY_B,
    HARMONY_ROMAN,
    HARMONY_NASHVILLE,

    // Note oriented styles
    TUPLET,
    ARTICULATION,
    STICKING,
    FINGERING,
    TAB_FRET_NUMBER,
    LH_GUITAR_FINGERING,
    RH_GUITAR_FINGERING,
    HAMMER_ON_PULL_OFF,
    STRING_NUMBER,
    STRING_TUNINGS,
    FRET_DIAGRAM_FINGERING,
    FRET_DIAGRAM_FRET_NUMBER,
    HARP_PEDAL_DIAGRAM,
    HARP_PEDAL_TEXT_DIAGRAM,
    JIANPU_NUMBER,

    // Line-oriented styles
    TEXTLINE,
    SYSTEM_TEXTLINE,
    NOTELINE,
    VOLTA,
    OTTAVA,
    GLISSANDO,
    PEDAL,
    BEND,
    LET_RING,
    WHAMMY_BAR,
    PALM_MUTE,

    // User styles
    USER1,
    USER2,
    USER3,
    USER4,
    USER5,
    USER6,
    USER7,
    USER8,
    USER9,
    USER10,
    USER11,
    USER12,
    // special, no-contents, styles used while importing older scores
    TEXT_TYPES,   // used for user-defined types
    IGNORED_TYPES // used for types no longer relevant (mainly Figured bass text type)
};

enum struct FontStyle : signed char { UNDEFINED = -1, NORMAL = 0, BOLD = 1 << 0, ITALIC = 1 << 1, UNDERLINE = 1 << 2, STRIKE = 1 << 3 };

constexpr FontStyle operator+(FontStyle a1, FontStyle a2) { return static_cast<FontStyle>(static_cast<char>(a1) | static_cast<char>(a2)); }

constexpr FontStyle operator|(FontStyle a1, FontStyle a2) { return static_cast<FontStyle>(static_cast<char>(a1) | static_cast<char>(a2)); }

constexpr FontStyle operator-(FontStyle a1, FontStyle a2) { return static_cast<FontStyle>(static_cast<char>(a1) & ~static_cast<char>(a2)); }

constexpr bool operator&(FontStyle a1, FontStyle a2) { return static_cast<bool>(static_cast<char>(a1) & static_cast<char>(a2)); }

enum struct PlayingTechniqueType : signed char {
    UNDEFINED = -1,
    NATURAL,
    PIZZICATO,
    OPEN,
    MUTE,
    TREMOLO,
    DETACHE,
    MARTELE,
    COL_LEGNO,
    SUL_PONTICELLO,
    SUL_TASTO,
    VIBRATO,
    LEGATO,
    DISTORTION,
    OVERDRIVE,
    HARMONICS,
    JAZZ_TONE,
    // Handbells
    HANDBELLS_SWING,
    HANDBELLS_SWING_UP,
    HANDBELLS_SWING_DOWN,
    HANDBELLS_ECHO1,
    HANDBELLS_ECHO2,
    HANDBELLS_DAMP,
    HANDBELLS_LV,
    HANDBELLS_R,
};

enum struct GradualTempoChangeType : signed char {
    UNDEFINED = -1,
    ACCELERANDO,
    ALLARGANDO,
    CALANDO,
    LENTANDO,
    MORENDO,
    PRECIPITANDO,
    RALLENTANDO,
    RITARDANDO,
    SMORZANDO,
    SOSTENUTO,
    STRINGENDO
};

// P_TYPE::CHANGE_METHOD
enum struct ChangeMethod : signed char {
    NORMAL,
    EXPONENTIAL,
    EASE_IN,
    EASE_OUT,
    EASE_IN_OUT // and shake it all about
};

enum struct ChangeDirection : signed char { INCREASING, DECREASING };

// P_TYPE::ACCIDENTAL_ROLE
enum struct AccidentalRole : unsigned char {
    AUTO, // layout created accidental
    USER  // user created accidental
};

enum struct AccidentalVal : signed char {
    SHARP3 = 3,
    SHARP2 = 2,
    SHARP = 1,
    NATURAL = 0,
    FLAT = -1,
    FLAT2 = -2,
    FLAT3 = -3,
    MIN = FLAT3,
    MAX = SHARP3
};

// Positions of naturals in key sig. changes
enum struct KeySigNatural : char {
    NONE = 0,   // no naturals, except for change to CMaj/Amin
    BEFORE = 1, // naturals before accidentals
    AFTER = 2   // naturals after accidentals (but always before if going sharps <=> flats)
};

// For barlines before key sig. and time sig. changes
enum struct CourtesyBarlineMode : char {
    ALWAYS_SINGLE = 0,
    ALWAYS_DOUBLE = 1,
    DOUBLE_BEFORE_COURTESY = 2,
};

// How the tonic ("1") of a Jianpu staff is determined
enum struct JianpuNumbering : char {
    FOLLOW_SCORE_KEY = 0, // tonic follows the actual key signature
    CUSTOM = 1            // tonic and mode are selected independently
};

enum struct FermataType : signed char { UNDEFINED = -1, VERY_SHORT, SHORT, SHORT_HENZE, NORMAL, LONG, LONG_HENZE, VERY_LONG };

enum struct ChordLineType : unsigned char { NOTYPE, FALL, DOIT, PLOP, SCOOP };

enum struct SlurStyleType : signed char { UNDEFINED = -1, SOLID, DOTTED, DASHED, WIDE_DASHED };

enum struct TappingHand {
    INVALID = -1,
    LEFT,
    RIGHT,
};

enum struct LHTappingSymbol : unsigned char {
    DOT,
    CIRCLED_T,
};

enum struct RHTappingSymbol : unsigned char {
    T,
    PLUS,
};

enum struct LHTappingShowItems : unsigned char {
    HALF_SLUR,
    SYMBOL,
    BOTH,
};

struct InstrumentTrackId {
    engrave::base::ID part_id = 0;
    loia::String instrument_id;

    inline bool operator==(const InstrumentTrackId &other) const noexcept {
        return part_id == other.part_id && instrument_id == other.instrument_id;
    }

    inline bool operator<(const InstrumentTrackId &other) const noexcept {
        if (part_id != other.part_id) return part_id < other.part_id;
        return instrument_id < other.instrument_id;
    }

    inline bool is_valid() const { return part_id.is_valid() && !instrument_id.empty(); }
};

// Tremolo subtypes:
enum struct TremoloType : signed char {
    INVALID_TREMOLO = -1,
    R8 = 0,
    R16,
    R32,
    R64,
    R128,
    R256,
    BUZZ_ROLL, // one note tremolo (repeat)
    C8,
    C16,
    C32,
    C64,
    C128,
    C256 // two note tremolo (change)
};

inline bool is_tremolo_two_chord(TremoloType type) { return type >= TremoloType::C8; }

// only applicable to minim two-note tremolo in non-TAB staves
enum struct TremoloStyle : signed char { DEFAULT = 0, TRADITIONAL, TRADITIONAL_ALTERNATE };

enum struct TremoloChordType : unsigned char { TREMOLO_NONE, TREMOLO_SINGLE, TREMOLO_FIRST_CHORD, TREMOLO_SECOND_CHORD };

enum struct BracketType : signed char { NORMAL, BRACE, SQUARE, LINE, GROUP, NO_BRACKET = -1 };

using InstrumentTrackIdList = loia::Vec<InstrumentTrackId>;
using InstrumentTrackIdSet = loia::HashSet<InstrumentTrackId>;

enum EmbellishmentType : unsigned char {};

enum DrumNum : unsigned char {};

enum struct GlissandoType : unsigned char { STRAIGHT, WAVY };

enum struct JumpType : unsigned char {
    DC,
    DC_AL_FINE,
    DC_AL_CODA,
    DS_AL_CODA,
    DS_AL_FINE,
    DS,
    DC_AL_DBLCODA,
    DS_AL_DBLCODA,
    DSS,
    DSS_AL_CODA,
    DSS_AL_DBLCODA,
    DSS_AL_FINE,
    USER
};

enum struct MarkerType : unsigned char {
    SEGNO,
    VARSEGNO,
    CODA,
    VARCODA,
    CODETTA, // not in SMuFL, but still needed for 1.x compatibility, rendered as a double coda
    FINE,
    TOCODA,
    TOCODASYM,
    DA_CODA,
    DA_DBLCODA,
    USER
};

enum struct StaffGroup : unsigned char { STANDARD, PERCUSSION, TAB, JIANPU };
inline constexpr int staff_group_max =
    int(StaffGroup::JIANPU) + 1; // out of enum to avoid compiler complains about not handled switch cases

// keep in sync with the _presets initialization in StaffType::initStaffTypes() and _defaultPreset for legacy scores
enum struct StaffTypes : signed char {
    STANDARD,
    PERC_1LINE,
    PERC_2LINE,
    PERC_3LINE,
    PERC_5LINE,
    TAB_6SIMPLE,
    TAB_6COMMON,
    TAB_6FULL,
    TAB_4SIMPLE,
    TAB_4COMMON,
    TAB_4FULL,
    TAB_5SIMPLE,
    TAB_5COMMON,
    TAB_5FULL,
    TAB_UKULELE,
    TAB_BALALAJKA,
    TAB_DULCIMER,
    TAB_ITALIAN,
    TAB_FRENCH,
    TAB_7COMMON,
    TAB_8COMMON,
    TAB_9COMMON,
    TAB_10COMMON,
    TAB_7SIMPLE,
    TAB_8SIMPLE,
    TAB_9SIMPLE,
    TAB_10SIMPLE,
    JIANPU,
    STAFF_TYPES,
    PERC_DEFAULT = StaffTypes::PERC_5LINE,
    TAB_DEFAULT = StaffTypes::TAB_6COMMON,
};

enum struct TrillType : unsigned char {
    TRILL_LINE,
    UPPRALL_LINE,
    DOWNPRALL_LINE,
    PRALLPRALL_LINE,
};

enum struct VibratoType : signed char { NONE = -1, GUITAR_VIBRATO, GUITAR_VIBRATO_WIDE, VIBRATO_SAWTOOTH, VIBRATO_SAWTOOTH_WIDE };

enum struct ArticulationTextType : unsigned char {
    NO_TEXT,
    // Guitar
    SLAP,
    POP,
    // Handbells
    TD,
    BD,
    RT,
    PL,
    SB,
    VIB,
};

enum struct LyricsSyllabic : unsigned char { SINGLE, BEGIN, END, MIDDLE };

enum struct LyricsDashSystemStart : unsigned char { STANDARD, UNDER_HEADER, UNDER_FIRST_NOTE };

enum struct LyricsStackingOrder : unsigned char {
    LYRICS_AFTER_PEDALS,   // < v5.0
    LYRICS_BEFORE_DYNAMICS // >= v5.0
};

enum struct NoteLineEndPlacement : unsigned char {
    LEFT_EDGE,
    OFFSET_ENDS,
};

enum struct SpannerSegmentType : unsigned char { SINGLE, BEGIN, MIDDLE, END };

enum struct TiePlacement : unsigned char {
    AUTO,
    INSIDE,
    OUTSIDE,
};

enum struct TieDotsPlacement : unsigned char { AUTO, BEFORE_DOTS, AFTER_DOTS };

enum struct TimeSigPlacement : unsigned char { NORMAL, ABOVE_STAVES, ACROSS_STAVES };

enum struct TimeSigStyle : unsigned char { NORMAL, NARROW, LARGE };

enum struct TimeSigVSMargin : unsigned char {
    HANG_INTO_MARGIN,
    RIGHT_ALIGN_TO_BARLINE,
    CREATE_SPACE,
};

enum struct NoteSpellingType : unsigned char { STANDARD = 0, GERMAN, GERMAN_PURE, SOLFEGGIO, FRENCH };

enum struct Key : signed char {
    C_B = -7,
    G_B,
    D_B,
    A_B,
    E_B,
    B_B,
    F,
    C, // == 0
    G,
    D,
    A,
    E,
    B,
    F_S,
    C_S,
    MIN = Key::C_B,
    MAX = Key::C_S,
    INVALID = Key::MIN - 1,
    NUM_OF = Key::MAX - Key::MIN + 1,
    DELTA_ENHARMONIC = 12
};

inline bool operator<(Key a, Key b) { return static_cast<int>(a) < static_cast<int>(b); }

inline bool operator>(Key a, Key b) { return static_cast<int>(a) > static_cast<int>(b); }

inline bool operator>(Key a, int b) { return static_cast<int>(a) > b; }

inline bool operator<(Key a, int b) { return static_cast<int>(a) < b; }

inline bool operator==(const Key a, const Key b) { return int(a) == int(b); }

inline Key operator+=(Key &a, const Key &b) { return a = Key(static_cast<int>(a) + static_cast<int>(b)); }

inline Key operator-=(Key &a, const Key &b) { return a = Key(static_cast<int>(a) - static_cast<int>(b)); }

enum struct PreferSharpFlat : char { NONE, SHARPS, FLATS, AUTO };

struct SwingParameters {
    int swing_unit = 0;
    int swing_ratio = 0;

    inline bool is_on() const { return swing_unit != 0; }
};

struct CapoParams {
    enum struct TransposeMode {
        PLAYBACK_ONLY = 0,
        STANDARD_ONLY = 1,
        TAB_ONLY = 2,
    };
    loia::BTreeSet<string_idx_t> ignored_strings;
    int fret_position = 0;
    TransposeMode transpose_mode = TransposeMode::PLAYBACK_ONLY;
    bool active = false;
};

struct MeasureBeat {
    int measure_index = 0;
    int max_measure_index = 0;
    float beat = 0.f;
    int max_beat_index = 0;
};

//    There is an implied order from least invasive update
//    to most invasive update. LayoutAll is fallback and
//    recreates all.

enum struct UpdateMode : unsigned char {
    DO_NOTHING,
    UPDATE,     // do screen refresh of RectF "refresh"
    UPDATE_ALL, // do complete screen refresh
    LAYOUT,     // do partial layout for tick range
};

//   LayoutFlag bits

enum struct LayoutFlag : unsigned char {
    NO_FLAGS = 0,
    PLAY_EVENTS = 2,
    REBUILD_MIDI_MAPPING = 4,
};

using LayoutFlags = engrave::base::Flags<LayoutFlag>;

enum struct LoopBoundaryType : signed char { UNKNOWN = -1, LOOP_IN = 0, LOOP_OUT = 1 };

enum struct TupletNumberType : unsigned char { SHOW_NUMBER, SHOW_RELATION, NO_TEXT };

enum struct TupletBracketType : unsigned char { AUTO_BRACKET, SHOW_BRACKET, SHOW_NO_BRACKET };
} // namespace engrave::score

export namespace loia {
template <>
struct Hash<engrave::score::InstrumentTrackId> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const engrave::score::InstrumentTrackId &s) const noexcept {
        return hash_combine(hash_u64(s.part_id.to_uint64()), Hash<loia::String>{}(s.instrument_id));
    }
};
} // namespace loia
