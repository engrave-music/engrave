// SPDX-License-Identifier: GPL-3.0-only
export module engrave.io.guitarpro:gtp_model;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.io.mscx;

namespace engrave::io::guitarpro {
struct GPDrum {
    loia::i32 pitch = -1;
    loia::i32 element = -1;
    loia::i32 variation = -1;
    loia::String name_value;

    inline GPDrum() {}

    inline GPDrum(loia::i32 pitch, loia::i32 element, loia::i32 variation, const loia::String &name = loia::String("drmkt"))
        : pitch(pitch), element(element), variation(variation), name_value(name) {}
};

struct GPDrumSetResolver {

    GPDrumSetResolver() = default;
    ~GPDrumSetResolver() = default;

    void init_gp_drum();

    loia::i32 pitch(loia::i32 element, loia::i32 variation, const loia::String &name) const;

private:

    void add_drum(const GPDrum &drum);

    loia::HashMap<loia::String, loia::Vec<GPDrum>> drum_value;
};

struct GPMasterTracks {
    struct Automation {
        enum struct Type { TEMPO, VOLUME, PAN };
        int bar{0};
        Type type{Type::TEMPO};
        float position{0};
        bool linear{false};
        double value{0};
        int tempo_unit{0};
        loia::String text;

        friend inline bool operator<(const Automation &l, const Automation &r) noexcept { return l.bar < r.bar; }
    };

    GPMasterTracks() = default;
    ~GPMasterTracks() = default;
    GPMasterTracks(const GPMasterTracks &master_track) = default;
    GPMasterTracks(GPMasterTracks &&master_track) = default;
    GPMasterTracks &operator=(const GPMasterTracks &m_t) = default;
    GPMasterTracks &operator=(GPMasterTracks &&m_t) = default;

    inline void set_tempo_map(loia::Vec<Automation> &&t_m) { tempo_map_value.swap(t_m); }

    inline const loia::Vec<Automation> &tempo_map() const { return tempo_map_value; }

    inline void set_tracks_count(loia::usize tc) { tracks_count_value = tc; }

    inline loia::usize tracks_count() { return tracks_count_value; }

private:
    loia::Vec<Automation> tempo_map_value;
    loia::usize tracks_count_value;
};

struct GPNote {
    enum struct TieType { NONE, START, MEDIATE, END };
    enum struct VibratoType { NONE, SLIGHT, WIDE };
    enum struct Ornament { NONE, LOWER_MORDENT, UPPER_MORDENT, INVERTED_TURN, TURN };
    enum struct HammerOn { NONE, START, END };

    enum struct PickScrape { NONE, DOWN, UP };

    struct Harmonic {
        enum struct Type { NONE, NATURAL, ARTIFICIAL, PINCH, TAP, SEMI, FEED_BACK, TYPES };
        float fret{0};
        Type type{Type::NONE};

        static inline bool is_artificial(Type type) {
            return type == Type::ARTIFICIAL || type == Type::PINCH || type == Type::TAP || type == Type::SEMI || type == Type::FEED_BACK;
        }
    };

    struct MidiPitch {
        int midi{-1};
        int string{-1};
        int fret{-1};
        int octave{-1};
        int tone{0};
        int element{0};
        int variation{-1};
    };

    struct Bend {
        float destination_offset{-1};
        float destination_value{-1};
        float middle_offset1{-1};
        float middle_offset2{-1};
        float middle_value{-1};
        float origin_offset{-1};
        float origin_value{-1};

        inline bool is_empty() const {
            return destination_value == -1 && destination_offset == -1 && middle_value == -1 && middle_offset1 == -1 &&
                   middle_offset2 == -1 && origin_offset == -1 && origin_value == -1;
        }
    };

    struct Trill {
        int auxillary_fret{-1};
        int speed{-1};
    };

    inline void set_tie_type(GPNote::TieType t) { tie = t; }

    inline void set_midi(int m) { midi_pitch_value.midi = m; }

    inline int midi() const { return midi_pitch_value.midi; }

    inline void set_string(int s) { midi_pitch_value.string = s; }

    inline int string() const { return midi_pitch_value.string; }

    inline void set_fret(int f) { midi_pitch_value.fret = f; }

    inline int fret() const { return midi_pitch_value.fret; }

    inline void set_octave(int o) { midi_pitch_value.octave = o; }

    inline void set_tone(int t) { midi_pitch_value.tone = t; }

    inline void set_variation(int t) { midi_pitch_value.variation = t; }

    inline void set_element(int t) { midi_pitch_value.element = t; }

    inline void set_accidental(int acc) { accidental_value = acc; }

    inline int accidental() const { return accidental_value; }

    inline void set_harmonic_fret(float f) { harmonic_value.fret = f; }

    inline void set_harmonic_type(Harmonic::Type t) { harmonic_value.type = t; }

    inline const Harmonic &harmonic() const { return harmonic_value; }

    inline void set_let_ring(bool lr) { let_ring_value = lr; }

    inline bool let_ring() const { return let_ring_value; }

    inline void set_palm_mute(bool pm) { palm_muted = pm; }

    inline bool palm_mute() const { return palm_muted; }

    inline const MidiPitch &midi_pitch() const { return midi_pitch_value; }

    inline TieType tie_type() const { return tie; }

    inline void set_bend(loia::Box<Bend> &&b) { bend_value = loia::move(b); }

    inline const Bend *bend() const { return bend_value ? bend_value->get() : nullptr; }

    inline void set_ghost_note(bool b) { ghost_note_value = b; }

    inline bool ghost_note() const { return ghost_note_value; }

    inline void set_mute(bool m) { muted_value = m; }

    //! muted = dead note
    inline bool muted() const { return muted_value; }

    inline void set_right_hand_tapping(bool t) { right_hand_tapping_value = t; }

    inline bool right_hand_tapping() const { return right_hand_tapping_value; }

    inline void set_left_hand_tapped(bool v) { left_hand_tapped_value = v; }

    inline bool left_hand_tapped() const { return left_hand_tapped_value; }

    inline void set_accent(const loia::BitSet<4> &b) { accent = b; }

    inline void set_accent(loia::u64 mask) { accent = bitset_from_mask<4>(mask); }

    inline const loia::BitSet<4> &accents() const { return accent; }

    inline void set_slides(const loia::BitSet<6> &s) { slides_value = s; }

    inline void set_slides(loia::u64 mask) { slides_value = bitset_from_mask<6>(mask); }

    inline const loia::BitSet<6> &slides() const { return slides_value; }

    inline void set_left_fingering(const loia::String &ch) { left_fingering_value = ch; }

    inline const loia::String &left_fingering() const { return left_fingering_value; }

    inline void set_right_fingering(const loia::String &ch) { right_fingering_value = ch; }

    inline const loia::String &right_fingering() const { return right_fingering_value; }

    inline void set_show_string_number(bool show) { show_string_number_ = show; }

    inline bool show_string_number() const { return show_string_number_; }

    inline void set_vibrato_type(VibratoType v) { vibrato = v; }

    inline VibratoType vibrato_type() const { return vibrato; }

    inline void set_trill_fret(int fr) { trill_value.auxillary_fret = fr; }

    inline void set_trill_speed(int tr) { trill_value.speed = tr; }

    inline Trill trill() const { return trill_value; }

    inline void set_ornament(Ornament o) { ornament_value = o; }

    inline Ornament ornament() const { return ornament_value; }

    inline void set_hammer_on(HammerOn h) { hammer = h; }

    inline HammerOn hammer_on() const { return hammer; }

    inline void set_pick_scrape(PickScrape p) { pick_scrape_value = p; }

    inline PickScrape pick_scrape() const { return pick_scrape_value; }

    inline void set_id(int id) { id_value = id; }

    inline int id() const { return id_value; }

    static constexpr int invalid_accidental = -10;

private:
    int id_value{-1};
    TieType tie{TieType::NONE};
    MidiPitch midi_pitch_value;

    int accidental_value = ::engrave::io::guitarpro::GPNote::invalid_accidental;
    Harmonic harmonic_value;
    loia::Optional<loia::Box<Bend>> bend_value;
    bool let_ring_value{false};
    bool palm_muted{false};
    bool ghost_note_value{false};
    bool muted_value{false};

    template <loia::usize N>
    static constexpr loia::BitSet<N> bitset_from_mask(loia::u64 mask) noexcept {
        loia::BitSet<N> bits;
        for (loia::usize i = 0; i < N; ++i) {
            if ((mask & (loia::u64{1} << i)) != 0) {
                bits.set(i);
            }
        }
        return bits;
    }

    //[0] - staccato, [1] - unknown, [2] - heavily accidental, [3] - accidental
    loia::BitSet<4> accent{};
    //[0] shifSlide, [1] - legatoSlide, [2] - slideDownWard, [3] - slidewUpWard, [4] - slideInFormBelow, [5] - slideInFormAbove,
    loia::BitSet<6> slides_value{};
    loia::String left_fingering_value;
    loia::String right_fingering_value;
    VibratoType vibrato{VibratoType::NONE};
    Trill trill_value;
    Ornament ornament_value{Ornament::NONE};
    bool right_hand_tapping_value = false;
    bool left_hand_tapped_value = false;
    HammerOn hammer{HammerOn::NONE};
    PickScrape pick_scrape_value{PickScrape::NONE};
    bool show_string_number_ = false;
};

struct GPRhythm {
    enum struct RhytmType { SIXTY_FOURTH, THIRTY_SECOND, SIXTEENTH, EIGHTH, QUARTER, HALF, WHOLE };

    struct Tuplet {
        int num{-1};
        int denom{-1};
    };

    inline void set_rhytm(RhytmType t) { rhythm = t; }

    inline loia::Pair<int, RhytmType> length() const { return {dot_count_value, rhythm}; }

    inline RhytmType type() const { return rhythm; }

    inline void set_tuplet(Tuplet t) { tuplet_value = t; }

    inline Tuplet tuplet() const { return tuplet_value; }

    inline void set_dot_count(int c) { dot_count_value = c; }

    inline int dot_count() const { return dot_count_value; }

private:
    RhytmType rhythm{RhytmType::WHOLE};
    Tuplet tuplet_value;
    int dot_count_value{0};
};

struct GPBeat {
    enum struct DynamicType { FFF, FF, F, MF, MP, P, PP, PPP };
    enum struct LegatoType { NONE, START, MEDIATE, END };
    enum struct Arpeggio { NONE, UP, DOWN };
    enum struct Brush { NONE, UP, DOWN };
    enum struct GraceNotes { NONE, ON_BEAT, BEFORE_BEAT };
    enum struct VibratoWTremBar { NONE, SLIGHT, WIDE };
    enum struct VibratoLeftHand { NONE, SLIGHT, WIDE };
    enum struct Fadding { NONE, FADE_IN, FADE_OUT, VOLUME_SWELL };
    enum struct Hairpin { NONE, CRESCENDO, DECRESCENDO };
    enum struct PickStroke { NONE, UP, DOWN };
    enum struct Wah { NONE, OPEN, CLOSED };
    enum struct Golpe { NONE, FINGER, THUMB };
    enum struct TappingHand { NONE, RIGHT, LEFT };
    enum struct Rasgueado {
        NONE,
        II_1,
        MII_1,
        MII_2,
        PMP_1,
        PMP_2,
        PEI_1,
        PEI_2,
        PAI_1,
        PAI_2,
        AMI_1,
        AMI_2,
        PPP_1,
        AMII_1,
        AMIP_1,
        EAMI_1,
        EAMII_1,
        PEAMI_1
    };

    enum struct OttavaType { NONE, MA15, VA8, VB8, MB15 };

    enum struct HarmonicMarkType { NONE, ARTIFICIAL, PINCH, TAP, SEMI, FEED_BACK };

    struct HarmonicMarkInfo {
        bool artificial = false;
        bool pinch = false;
        bool tap = false;
        bool semi = false;
        bool feedback = false;
    };

    struct Tremolo {
        int numerator{-1};
        int denominator{-1};
    };

    struct Barre {
        int fret{-1};
        int string{-1};
    };

    struct StemOrientation {
        bool up = false; /// taken in consideration only if userDefined == true
        bool user_defined = false;
    };

    enum struct BeamMode { AUTO, JOINED, BROKEN, BROKEN2, BROKEN2_JOINED };

    struct {
        inline bool operator()(const loia::Arc<GPNote> &a, const loia::Arc<GPNote> &b) const noexcept {
            auto a_pitch = a->midi_pitch().octave * 12 + a->midi_pitch().tone;
            auto b_pitch = b->midi_pitch().octave * 12 + b->midi_pitch().tone;
            return a_pitch > b_pitch;
        }
    } compare_pitch;

    using Whammy = GPNote::Bend;

    inline void add_gp_note(const loia::Arc<GPNote> &n) { notes_value.push_back(n); }

    void sort_gp_notes();

    inline void add_gp_rhythm(const loia::Arc<GPRhythm> &n) { rhythm = n; }

    inline void set_dynamic(GPBeat::DynamicType t) { dynamic_value = t; }

    inline void set_legato_type(GPBeat::LegatoType t) { legato = t; }

    inline void set_ottava_type(GPBeat::OttavaType input_ottava_type) { ottava_type_value = input_ottava_type; }

    inline GPBeat::OttavaType ottava_type() const { return ottava_type_value; }

    inline bool is_rest() const { return notes_value.empty(); }

    inline DynamicType dynamic() const { return dynamic_value; }

    inline LegatoType legato_type() const { return legato; }

    inline bool has_rhythm() const noexcept { return rhythm.has_value(); }

    loia::Pair<int, GPRhythm::RhytmType> lenth() const;
    GPRhythm::Tuplet tuplet() const;

    inline void set_let_ring(bool input_let_ring) { let_ring_value = input_let_ring; }

    inline bool let_ring() const { return let_ring_value; }

    inline void set_palm_mute(bool input_palm_mute) { palm_mute_value = input_palm_mute; }

    inline bool palm_mute() const { return palm_mute_value; }

    inline void set_trill(bool trill) { trill_value = trill; }

    inline bool trill() const { return trill_value; }

    void add_harmonic_mark_type(GPBeat::HarmonicMarkType type);

    inline bool harmonic_mark_artificial() const { return harmonic_mark_info.artificial; }

    inline bool harmonic_mark_pinch() const { return harmonic_mark_info.pinch; }

    inline bool harmonic_mark_tap() const { return harmonic_mark_info.tap; }

    inline bool harmonic_mark_semi() const { return harmonic_mark_info.semi; }

    inline bool harmonic_mark_feedback() const { return harmonic_mark_info.feedback; }

    inline void set_tapping_hand(TappingHand hand) { tapping_hand_value = hand; }

    inline TappingHand tapping_hand() const { return tapping_hand_value; }

    inline void set_slapped(bool s) { slapped_value = s; }

    inline bool slapped() const { return slapped_value; }

    inline void set_popped(bool s) { popped_value = s; }

    inline bool popped() const { return popped_value; }

    inline void set_arpeggio(Arpeggio ar) { arpeggio_value = ar; }

    inline Arpeggio arpeggio() const { return arpeggio_value; }

    inline void set_arpeggio_stretch(double input_arpeggio_stretch) { arpeggio_stretch_value = input_arpeggio_stretch; }

    inline double arpeggio_stretch() const { return arpeggio_stretch_value; }

    inline void set_brush(Brush br) { brush_value = br; }

    inline Brush brush() const { return brush_value; }

    inline void set_grace_notes(GraceNotes gn) { grace_notes_value = gn; }

    inline GraceNotes grace_notes() const { return grace_notes_value; }

    inline void set_free_text(const loia::String &s) { free_text_value = s; }

    inline const loia::String &free_text() const { return free_text_value; }

    inline void set_time(int t) { time_value = t; }

    inline int time() const { return time_value; }

    inline void set_vibrato_w_trem_bar(VibratoWTremBar v) { vibrato_w_trem_bar_value = v; }

    inline VibratoWTremBar vibrato_w_trem_bar() const { return vibrato_w_trem_bar_value; }

    inline void set_vibrato_left_hand(VibratoLeftHand v) { vibrato_left_hand_value = v; }

    inline VibratoLeftHand vibrato_left_hand() const { return vibrato_left_hand_value; }

    inline void set_fadding(Fadding f) { fadding_value = f; }

    inline Fadding fadding() const { return fadding_value; }

    inline void set_hairpin(Hairpin h) { hairpin_value = h; }

    inline Hairpin hairpin() const { return hairpin_value; }

    inline void set_rasgueado(Rasgueado r) { rasgueado_value = r; }

    inline Rasgueado rasgueado() const { return rasgueado_value; }

    inline void set_pick_stroke(PickStroke p) { pick_stroke_value = p; }

    inline PickStroke pick_stroke() const { return pick_stroke_value; }

    inline void set_tremolo(Tremolo tr) { tremolo_value = tr; }

    inline Tremolo tremolo() const { return tremolo_value; }

    inline void set_wah(Wah w) { wah_value = w; }

    inline Wah wah() const { return wah_value; }

    inline void set_golpe(Golpe g) { golpe_ = g; }

    inline Golpe golpe() const { return golpe_; }

    inline void set_barre_fret(int v) { barre_value.fret = v; }

    inline void set_barre_string(int v) { barre_value.string = v; }

    inline Barre barre() const { return barre_value; }

    inline void set_id(int id) { id_value = id; }

    inline int id() const { return id_value; }

    inline void set_whammy(const Whammy &whammy) { whammy_ = whammy; }

    inline const Whammy &whammy() const { return whammy_; }

    inline bool has_whammy() const { return !whammy_.is_empty(); }

    inline void set_pick_scrape(bool pick_scrape) { pick_scrape_ = pick_scrape; }

    inline bool pick_scrape() const { return pick_scrape_; }

    inline void set_dead_slapped(bool dead_slapped) { dead_slapped_ = dead_slapped; }

    inline bool dead_slapped() const { return dead_slapped_; }

    inline void set_stem_orientation_up(bool up) { stem_orientation_.up = up; }

    inline void set_stem_orientation_user_defined(bool user_defined) { stem_orientation_.user_defined = user_defined; }

    inline bool stem_orientation_up() const { return stem_orientation_.up; }

    inline bool stem_orientation_user_defined() const { return stem_orientation_.user_defined; }

    inline void set_beam_mode(BeamMode mode) { beam_mode_ = mode; }

    inline BeamMode beam_mode() const { return beam_mode_; }

    inline const loia::Vec<loia::Arc<GPNote>> &notes() const { return notes_value; }

    //! NOTE In GP version 6.2.0+ already arranged lyrics are written into bits, so the lyrics field of the beat is enough.
    //! In earlier versions of GP, there was no arrangement of lyrics by bits,
    //! i.e. it was necessary to parse the general lyrics each time a tab was opened and arrange them by bits.
    //! At the same time, the same beat can be used in different bars, even if it has different lyrics
    //! (i.e. the lyrics did not participate in determining the uniqueness of the beat).
    //! Therefore, in order to write lyrics into such bits, a key was added - the bar number (master bar)

    using Key = loia::Pair<loia::i32, loia::i32>;

    inline void set_lyrics(const loia::String &ly) { set_lyrics(-1, -1, ly); }

    inline void set_lyrics(loia::i32 ti, loia::i32 mi, const loia::String &ly) { lyrics_value.insert_or_assign(Key(ti, mi), ly); }

    inline loia::String lyrics(loia::i32 ti = -1, loia::i32 mi = -1) const {
        Key key(ti, mi);
        auto it = lyrics_value.find(key);
        if (it == lyrics_value.end()) {
            if (ti != -1 && mi != -1) {
                return lyrics(-1, -1);
            }
            return {};
        }
        return it->second;
    }

    //! NOTE Same problem as with lyrics
    inline void set_diagram_idx(int idx) { set_diagram_idx(-1, -1, idx); }

    inline void set_diagram_idx(loia::i32 ti, loia::i32 mi, int idx) { diagram_idx_value[Key(ti, mi)] = idx; }

    inline int diagram_idx(loia::i32 ti = -1, loia::i32 mi = -1) const {
        Key key(ti, mi);
        if (diagram_idx_value.find(key) == diagram_idx_value.end()) {
            if (ti != -1 && mi != -1) {
                return diagram_idx(-1, -1);
            }

            return -1;
        }
        return diagram_idx_value.at(key);
    }

private:
    int id_value = -1;
    loia::Vec<loia::Arc<GPNote>> notes_value;
    loia::HashMap<Key, loia::String> lyrics_value;
    loia::HashMap<Key, int> diagram_idx_value;
    loia::Optional<loia::Arc<GPRhythm>> rhythm;
    DynamicType dynamic_value = DynamicType::MF;
    LegatoType legato = LegatoType::NONE;
    OttavaType ottava_type_value = OttavaType::NONE;
    bool let_ring_value = false;
    bool palm_mute_value = false;
    bool trill_value = false;
    TappingHand tapping_hand_value = TappingHand::NONE;
    bool slapped_value = false;
    bool popped_value = false;
    HarmonicMarkInfo harmonic_mark_info;
    Arpeggio arpeggio_value = Arpeggio::NONE;
    Brush brush_value = Brush::NONE;
    GraceNotes grace_notes_value = GraceNotes::NONE;
    int time_value = -1;
    loia::String free_text_value;
    VibratoWTremBar vibrato_w_trem_bar_value = VibratoWTremBar::NONE;
    VibratoLeftHand vibrato_left_hand_value = VibratoLeftHand::NONE;
    Fadding fadding_value = Fadding::NONE;
    Hairpin hairpin_value = Hairpin::NONE;
    Rasgueado rasgueado_value = Rasgueado::NONE;
    PickStroke pick_stroke_value = PickStroke::NONE;
    Tremolo tremolo_value;
    Wah wah_value = Wah::NONE;
    Golpe golpe_ = Golpe::NONE;
    Barre barre_value;
    double arpeggio_stretch_value = 0.0;
    Whammy whammy_;
    bool pick_scrape_ = false;
    bool dead_slapped_ = false;
    StemOrientation stem_orientation_;
    BeamMode beam_mode_ = BeamMode::AUTO;
};

struct GPScore {

    inline void set_title(const loia::String &title) { title_value = title; }

    inline loia::String title() const { return title_value; }

    inline void set_sub_title(const loia::String &input_sub_title) { sub_title_value = input_sub_title; }

    inline loia::String sub_title() const { return sub_title_value; }

    inline void set_artist(const loia::String &artist) { artist_value = artist; }

    inline loia::String artist() const { return artist_value; }

    inline void set_album(const loia::String &album) { album_value = album; }

    inline loia::String album() const { return album_value; }

    inline void set_poet(const loia::String &poet) { poet_value = poet; }

    inline loia::String poet() const { return poet_value; }

    inline void set_composer(const loia::String &composer) { composer_value = composer; }

    inline loia::String composer() const { return composer_value; }

    inline void set_multi_voice(bool input_multi_voice) { multi_voice_value = input_multi_voice; }

    inline bool multi_voice() const { return multi_voice_value; }

private:
    loia::String title_value;
    loia::String sub_title_value;
    loia::String artist_value;
    loia::String album_value;
    loia::String poet_value;
    loia::String composer_value;
    bool multi_voice_value = false;
};

struct GPTrack {
    struct RSE {
        float pan{0};
        float volume{0};
        float chorus{0};
        float reverb{0};
        float phase{0};
        float tremolo{0};
    };

    struct StaffProperties {
        int fret_count{24};
        int capo_fret{0};
        loia::Vec<int> tuning;
        bool use_flats{false};
        bool ignore_flats{false};
    };

    struct InstrumentString {
        int num{0};
        int tunning{0};
    };

    struct Diagram {
        int id{0};
        loia::String name;
        int string_count{0};
        int fret_count{0};
        int base_fret{0};
        loia::BTreeMap<int, int> frets;
        // there are some other tags
        // which cant be used in MU
    };

    struct Sound {
        int programm{0};
        loia::String name;
        loia::String label;
        loia::String path;
        loia::String role;
    };

    struct SoundAutomation {
        loia::String type;
        loia::String value;
        int bar = 0;
        bool linear = 0;
        float position = 0;
    };

    inline GPTrack(int idx) : idx_value(idx) {}

    ~GPTrack() = default;

    inline void set_name(const loia::String &n) { name_value = n; }

    inline loia::String name() const { return name_value; }

    inline void set_short_name(const loia::String &s) { short_name_value = s; }

    inline loia::String short_name() const { return short_name_value; }

    inline void set_instrument(const loia::String &s) { instrument_value = s; }

    inline loia::String instrument() const { return instrument_value; }

    inline void set_rse(const RSE &r) { rse_value = r; }

    inline const RSE &rse() const { return rse_value; }

    inline void set_programm(int pr) { programm_value = pr; }

    inline int programm() const { return programm_value; }

    inline void set_midi_channel(int ch) { midi_channel_value = ch; }

    inline int midi_channel() const { return midi_channel_value; }

    inline void set_is_guitar(bool arg) { is_guitar_value = arg; }

    inline bool is_guitar() const { return is_guitar_value; }

    inline void set_staff_properties(const StaffProperties &st) { staff_properties_value = st; }

    inline const StaffProperties &staff_properties() const { return staff_properties_value; }

    void add_sound(Sound sound);

    struct SoundAutomationPos {
        int bar = 0;
        float pos = 0;

        inline bool operator<(const SoundAutomationPos &other) const noexcept {
            if (bar != other.bar) return bar < other.bar;
            return pos < other.pos;
        }
    };

    inline void add_sound_automation(SoundAutomation val) { automations.emplace(SoundAutomationPos{val.bar, val.position}, val); }

    inline const loia::HashMap<loia::String, Sound> &sounds() const { return sounds_value; }

    inline const loia::BTreeMap<SoundAutomationPos, SoundAutomation> &sound_automations() const { return automations; }

    inline loia::Vec<InstrumentString> strings() const {
        loia::Vec<InstrumentString> ss;
        for (loia::usize i = 0; i < staff_properties_value.tuning.size(); ++i) {
            ss.push_back({static_cast<int>(i + 1), staff_properties_value.tuning[i]});
        }

        return ss;
    }

    inline void set_staff_count(loia::usize n) { staff_count_value = n; }

    inline loia::usize staff_count() const { return staff_count_value; }

    inline void set_transpose(int t) { transpose_value = t; }

    inline int transpose() const { return transpose_value; }

    inline void add_diagram(loia::Pair<int, Diagram> &&d) { diagrams.insert(loia::move(d)); }

    inline const loia::HashMap<int, Diagram> &diagram() const { return diagrams; }

    inline void set_lyrics(const loia::String &l) { lyrics_value = l; }

    inline const loia::String &lyrics() const { return lyrics_value; }

    inline void set_lyrics_offset(int n) { lyrics_offset_value = n; }

    inline int lyrics_offset() const { return lyrics_offset_value; }

    inline void set_line_count(int n) { line_count_value = n; }

    inline int line_count() const { return line_count_value; }

    inline int idx() const { return idx_value; }

protected:

    loia::String name_value;
    loia::String short_name_value;
    loia::String instrument_value;
    RSE rse_value;
    int programm_value{0};
    int midi_channel_value{0};
    bool is_guitar_value{false};
    int idx_value{-1};
    loia::usize staff_count_value{1};
    StaffProperties staff_properties_value;
    loia::HashMap<loia::String, Sound> sounds_value;
    loia::BTreeMap<SoundAutomationPos, SoundAutomation> automations;
    int transpose_value{0};
    loia::HashMap<int, Diagram> diagrams;
    loia::String lyrics_value;
    int lyrics_offset_value = {0};
    int line_count_value{5}; // for percussion lines
};

struct GPVoice {

    inline void add_gp_beat(const loia::Arc<GPBeat> &b) { beats_value.push_back(b); }

    inline void set_id(int id) { id_value = id; }

    inline void set_position(int pos) { pos_value = pos; }

    inline int position() const { return pos_value; }

    inline const loia::Vec<loia::Arc<GPBeat>> &beats() const { return beats_value; }

private:

    int id_value = -1; // imported id
    int pos_value = 0; // for defining correct track number
    loia::Vec<loia::Arc<GPBeat>> beats_value;
};

struct GPBar {
    enum struct ClefType { G2, F4, C3, C4, NEUTRAL };
    enum struct OttaviaType { MA15, VA8, REGULAR, VB8, MB15 };
    enum struct SimileMark { NONE, SIMPLE, FIRST_OF_DOUBLE, SECOND_OF_DOUBLE };

    struct Clef {
        ClefType type{ClefType::G2};
        OttaviaType ottavia{OttaviaType::REGULAR};

        inline bool operator==(const GPBar::Clef &c) const noexcept { return type == c.type && ottavia == c.ottavia; }
    };

    ~GPBar() = default;

    inline void add_gp_voice(loia::Box<GPVoice> &&v) { voices_value.push_back(loia::move(v)); }

    inline void set_clef_type(GPBar::ClefType clef) { clef_value.type = clef; }

    inline void set_ottavia_type(GPBar::OttaviaType ottavia) { clef_value.ottavia = ottavia; }

    inline GPBar::Clef clef() const { return clef_value; }

    inline void set_simile_mark(SimileMark s) { simile_mark_value = s; }

    inline SimileMark simile_mark() const { return simile_mark_value; }

    inline void set_id(int id) { id_value = id; }

    inline const loia::Vec<loia::Box<GPVoice>> &voices() const { return voices_value; }

private:

    int id_value{-1};
    loia::Vec<loia::Box<GPVoice>> voices_value;
    Clef clef_value;
    SimileMark simile_mark_value{SimileMark::NONE};
};

struct GPMasterBar {
    struct Repeat {
        enum struct Type { NONE, START, END, START_END };
        Type type{Type::NONE};
        int count{1};
    };

    struct KeySig {
        enum struct Accidentals {
            C_B = -7,
            G_B,
            D_B,
            A_B,
            E_B,
            B_B,
            F,
            C,
            G,
            D,
            A,
            E,
            B,
            F_S,
            C_S,
        };
        enum struct Mode { MAJOR, MINOR };
        Accidentals accidental_count{Accidentals::C};
        Mode mode{Mode::MAJOR};
    };
    enum struct TripletFeelType { TRIPLET8TH, TRIPLET16TH, DOTTED8TH, DOTTED16TH, SCOTTISH8TH, SCOTTISH16TH, NONE };

    enum struct BarlineType { NORMAL, DOUBLE };

    struct TimeSig {
        int numerator{0};
        int denominator{0};
    };

    struct Fermata {
        enum struct Type { SHORT, MEDIUM, LONG };
        Type type{Type::MEDIUM};
        float length{0};
        int offset_num{0};   //numerator of offset field in GP
        int offset_denom{1}; //denominator of offset field in GP
    };

    struct Direction {
        enum struct Type { REPEAT, JUMP, MARKER };

        Type type = Type::REPEAT;
        loia::String name;
    };

    ~GPMasterBar() = default;

    inline void add_gp_bar(loia::Box<GPBar> &&b) { bars_value.push_back(loia::move(b)); }

    inline void set_time_sig(const GPMasterBar::TimeSig &sig) { time_sig_value = sig; }

    inline TimeSig time_sig() const { return time_sig_value; }

    inline bool use_flats() const { return use_flats_value; }

    inline void set_key_sig(GPMasterBar::KeySig sig, bool input_use_flats = false) {
        key_sig_value = sig;
        use_flats_value = input_use_flats;
    }

    inline KeySig key_sig() const { return key_sig_value; }

    inline void set_fermatas(loia::Vec<Fermata> &&f) { fermatas_value.swap(f); }

    inline const loia::Vec<Fermata> &fermatas() const { return fermatas_value; }

    inline void set_repeat(Repeat r) { repeat_value = r; }

    inline Repeat repeat() const { return repeat_value; }

    inline void set_triplet_feel(TripletFeelType t) { triplet_feel_value = t; }

    inline TripletFeelType triplet_feel() const { return triplet_feel_value; }

    inline void set_barline_type(BarlineType t) { barline_type_value = t; }

    inline BarlineType barline_type() const { return barline_type_value; }

    inline void set_free_time(bool input_free_time) { free_time_value = input_free_time; }

    inline bool free_time() const { return free_time_value; }

    inline void set_alternative_ending(loia::Vec<int> &&r) { alternate_endings.swap(r); }

    inline const loia::Vec<int> &alternate_ending() const { return alternate_endings; }

    inline void set_section(loia::Pair<loia::String, loia::String> &&s) { section_value.swap(s); }

    inline const loia::Pair<loia::String, loia::String> &section() const { return section_value; }

    inline void set_directions(loia::Vec<Direction> &&d) { directions_value.swap(d); }

    inline const loia::Vec<Direction> &directions() const { return directions_value; }

    inline void set_id(int id) { id_value = id; }

    inline int id() const { return id_value; } //debug helper

    inline const loia::Vec<loia::Box<GPBar>> &bars() const { return bars_value; }

private:

    int id_value{-1};
    loia::Vec<loia::Box<GPBar>> bars_value;
    loia::Vec<Fermata> fermatas_value;
    loia::Vec<Direction> directions_value;
    TimeSig time_sig_value;
    KeySig key_sig_value;
    bool use_flats_value = false;
    Repeat repeat_value;
    loia::Vec<int> alternate_endings;
    TripletFeelType triplet_feel_value = TripletFeelType::NONE;
    BarlineType barline_type_value = BarlineType::NORMAL;
    bool free_time_value = false;
    loia::Pair<loia::String, loia::String> section_value;
    Direction direction;
};

struct GPDomModel {

    GPDomModel() = default;
    ~GPDomModel() = default;

    GPDomModel(const GPDomModel &gp) = delete;
    GPDomModel &operator=(const GPDomModel &) = delete;

    inline void add_gp_score(loia::Box<GPScore> &&score) { score_value = loia::move(score); }

    inline void add_gp_master_tracks(loia::Box<GPMasterTracks> &&m_tr) { master_tracks_value = loia::move(m_tr); }

    inline void add_gp_tracks(loia::BTreeMap<int, loia::Box<GPTrack>> &&tr) { tracks_value.swap(tr); }

    inline void add_gp_master_bars(loia::Vec<loia::Box<GPMasterBar>> &&m_b) { master_bars_value.swap(m_b); }

    inline const GPScore *score() const { return score_value ? score_value->get() : nullptr; }

    inline const GPMasterTracks *master_tracks() const { return master_tracks_value ? master_tracks_value->get() : nullptr; }

    inline const loia::BTreeMap<int, loia::Box<GPTrack>> &tracks() const { return tracks_value; }

    inline const loia::Vec<loia::Box<GPMasterBar>> &master_bars() const { return master_bars_value; }

private:

    loia::Optional<loia::Box<GPScore>> score_value;
    loia::Optional<loia::Box<GPMasterTracks>> master_tracks_value;
    loia::BTreeMap<int, loia::Box<GPTrack>> tracks_value;
    loia::Vec<loia::Box<GPMasterBar>> master_bars_value;
};
} // namespace engrave::io::guitarpro
