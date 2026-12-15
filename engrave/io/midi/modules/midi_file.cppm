// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2025 MuseScore Limited and others
export module engrave.iex.midi:file;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;

namespace engrave::io::midi {
// General MIDI Level 1 program numbers (internal to MIDI import/export).
enum class GM1Program : loia::u8 {
    // 0-7: Piano
    ACOUSTIC_GRAND_PIANO = 0,
    BRIGHT_ACOUSTIC_PIANO,
    ELECTRIC_GRAND_PIANO,
    HONKY_TONK_PIANO,
    ELECTRIC_PIANO1,
    ELECTRIC_PIANO2,
    HARPSICHORD,
    CLAVI,
    // 8-15: Chromatic Percussion
    CELESTA,
    GLOCKENSPIEL,
    MUSIC_BOX,
    VIBRAPHONE,
    MARIMBA,
    XYLOPHONE,
    TUBULAR_BELLS,
    DULCIMER,
    // 16-23: Organ
    DRAWBAR_ORGAN,
    PERCUSSIVE_ORGAN,
    ROCK_ORGAN,
    CHURCH_ORGAN,
    REED_ORGAN,
    ACCORDION,
    HARMONICA,
    TANGO_ACCORDION,
    // 24-31: Guitar
    ACOUSTIC_GUITAR_NYLON,
    ACOUSTIC_GUITAR_STEEL,
    ELECTRIC_GUITAR_JAZZ,
    ELECTRIC_GUITAR_CLEAN,
    ELECTRIC_GUITAR_MUTED,
    OVERDRIVEN_GUITAR,
    DISTORTION_GUITAR,
    GUITAR_HARMONICS,
    // 32-39: Bass
    ACOUSTIC_BASS,
    ELECTRIC_BASS_FINGER,
    ELECTRIC_BASS_PICK,
    FRETLESS_BASS,
    SLAP_BASS1,
    SLAP_BASS2,
    SYNTH_BASS1,
    SYNTH_BASS2,
    // 40-47: Strings
    VIOLIN,
    VIOLA,
    CELLO,
    CONTRABASS,
    TREMOLO_STRINGS,
    PIZZICATO_STRINGS,
    ORCHESTRAL_HARP,
    TIMPANI,
    // 48-55: Ensemble
    STRING_ENSEMBLE1,
    STRING_ENSEMBLE2,
    SYNTH_STRINGS1,
    SYNTH_STRINGS2,
    CHOIR_AAHS,
    VOICE_OOHS,
    SYNTH_VOICE,
    ORCHESTRA_HIT,
    // 56-63: Brass
    TRUMPET,
    TROMBONE,
    TUBA,
    MUTED_TRUMPET,
    FRENCH_HORN,
    BRASS_SECTION,
    SYNTH_BRASS1,
    SYNTH_BRASS2,
    // 64-71: Reed
    SOPRANO_SAX,
    ALTO_SAX,
    TENOR_SAX,
    BARITONE_SAX,
    OBOE,
    ENGLISH_HORN,
    BASSOON,
    CLARINET,
    // 72-79: Pipe
    PICCOLO,
    FLUTE,
    RECORDER,
    PAN_FLUTE,
    BLOWN_BOTTLE,
    SHAKUHACHI,
    WHISTLE,
    OCARINA,
    // 80-87: Synth Lead
    LEAD1_SQUARE,
    LEAD2_SAWTOOTH,
    LEAD3_CALLIOPE,
    LEAD4_CHIFF,
    LEAD5_CHARANG,
    LEAD6_VOICE,
    LEAD7_FIFTHS,
    LEAD8_BASS_AND_LEAD,
    // 88-95: Synth Pad
    PAD1_NEW_AGE,
    PAD2_WARM,
    PAD3_POLYSYNTH,
    PAD4_CHOIR,
    PAD5_BOWED,
    PAD6_METALLIC,
    PAD7_HALO,
    PAD8_SWEEP,
    // 96-103: Synth Effects
    F_X1_RAIN,
    F_X2_SOUNDTRACK,
    F_X3_CRYSTAL,
    F_X4_ATMOSPHERE,
    F_X5_BRIGHTNESS,
    F_X6_GOBLINS,
    F_X7_ECHOES,
    F_X8_SCI_FI,
    // 104-111: Ethnic
    SITAR,
    BANJO,
    SHAMISEN,
    KOTO,
    KALIMBA,
    BAG_PIPE,
    FIDDLE,
    SHANAI,
    // 112-119: Percussive
    TINKLE_BELL,
    AGOGO,
    STEEL_DRUMS,
    WOODBLOCK,
    TAIKO_DRUM,
    MELODIC_TOM,
    SYNTH_DRUM,
    REVERSE_CYMBAL,
    // 120-127: Sound Effects
    GUITAR_FRET_NOISE,
    BREATH_NOISE,
    SEASHORE,
    BIRD_TWEET,
    TELEPHONE_RING,
    HELICOPTER,
    APPLAUSE,
    GUNSHOT,
};

constexpr loia::Optional<GM1Program> to_gm1_program(const loia::u8 v) {
    if (v > 127) {
        return loia::nullopt;
    }

    return GM1Program{v};
}

constexpr loia::u8 to_midi_data(const GM1Program p) { return static_cast<loia::u8>(p); }

loia::StrView get_midi_name(GM1Program);

export using uchar = unsigned char;
export using MidiIODevice = engrave::base::io::IODevice;

export struct MidiEvent : engrave::score::MidiCoreEvent {
protected:
    loia::Vec<uchar> edata_value;
    int len_value{0};
    int meta_type_value{0};

public:
    inline MidiEvent() {}

    inline MidiEvent(uchar t, uchar c, uchar a, uchar b) : MidiCoreEvent(t, c, a, b), len_value(0) {}

    inline const uchar *edata() const { return edata_value.data(); }

    inline void set_e_data(loia::Vec<uchar> &&d) { edata_value = loia::move(d); }

    inline int len() const { return len_value; }

    inline void set_len(int l) { len_value = l; }

    inline int meta_type() const { return meta_type_value; }

    inline void set_meta_type(int v) { meta_type_value = v; }
};

export struct MidiTrack {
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

export struct MidiFile {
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
} // namespace engrave::io::midi
