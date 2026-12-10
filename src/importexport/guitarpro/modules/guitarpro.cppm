// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.guitarpro;

import loia;
import loia.xml;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;

// --- src/importexport/guitarpro/internal/continiouselementsbuilder.h ---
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

export namespace mu::iex::guitarpro {
struct ContiniousElementsBuilder {
    enum class ImportType {
        NONE,
        LET_RING,
        PALM_MUTE,
        RASGUEADO,
        PICK_SCRAPE,

        /// harmonics
        HARMONIC_ARTIFICIAL,
        HARMONIC_PINCH,
        HARMONIC_TAP,
        HARMONIC_SEMI,
        HARMONIC_FEEDBACK,

        /// ottavas
        OTTAVA_MA15,
        OTTAVA_VA8,
        OTTAVA_VB8,
        OTTAVA_MB15,

        /// trill
        TRILL,

        /// hammer on / pull off
        HAMMER_ON_PULL_OFF,

        /// hairpin
        HAIRPIN_CRESCENDO,
        HAIRPIN_DIMINUENDO,

        /// vibrato
        VIBRATO_LEFT_HAND_SLIGHT,
        VIBRATO_LEFT_HAND_WIDE,
        VIBRATO_W_TREM_BAR_SLIGHT,
        VIBRATO_W_TREM_BAR_WIDE
    };

    using sub_type_t = loia::u8;

    enum VibratoSubType : sub_type_t {
        LEFT_HAND_SLIGHT = 0,
        LEFT_HAND_WIDE,
        W_TREM_BAR_SLIGHT,
        W_TREM_BAR_WIDE,
    };

    enum HarmonicMarkSubType : sub_type_t { ARTIFICIAL = 0, PINCH, TAP, SEMI, FEEDBACK };

    ContiniousElementsBuilder(mu::engraving::Score *score);

    /**
     * Making the current element of continious type (octave, let ring, trill etc.. inherited from SLine) longer or starting a new one
     *
     * @param cr ChordRest to which element will be added
     * @param elements vector storing current continious elements for each existing track
     * @param muType type from MU
     * @param importType type of imported element
     * @param elemExists indicates if element exists in imported file on current beat
     * @param subType is used when elements of same MU type with different subtypes can overlap each other (ex, vibrato)
     */
    void build_continious_element(mu::engraving::ChordRest *cr, mu::engraving::ElementType mu_type, ImportType import_type,
                                  bool elem_exists, sub_type_t sub_type = 0);
    void notify_uncompleted_measure();
    void add_elements_to_score();

private:

    using track_idx_t = mu::engraving::track_idx_t;

    enum class ContiniousElementState {
        UNDEFINED = -1,
        CHORD_NO_ELEMENT,      // there is no imported type of element
        CONTINUE_CURRENT_LINE, // element exists on current beat and was before, line will be continued
        REST_BREAK,            // element should be broken in rests, new element starts later
        REST_CONTINUE,         // element shouln't be broken in rests, end of element will be found later
        CREATE_NEW_ITEM,       // new element should be created on this beat
        ELEMENT_ON_REST,       // element was imported for Rest
    };

    void setup_added_element(track_idx_t track_idx, ImportType import_type);
    ContiniousElementState calculate_state(bool is_rest, bool elem_exists, bool split_by_rests, bool import_type_changed) const;

    struct ContiniousElement {
        loia::Vec<mu::engraving::Spanner *> elements;
        bool ended_on_rest = false;
    };

    loia::HashMap<ImportType, loia::Vec<mu::engraving::Spanner *>> elements_by_type_;

    loia::HashMap<mu::engraving::ElementType, loia::HashMap<track_idx_t, loia::HashMap<sub_type_t, ImportType>>> last_import_types_;
    loia::BTreeMap<track_idx_t, loia::BTreeMap<ImportType, loia::BTreeSet<mu::engraving::Spanner *>>> spanners_without_end_element_;
    loia::BTreeMap<track_idx_t, loia::BTreeMap<ImportType, ContiniousElement>> elements_to_add_to_score_;
    loia::Vec<mu::engraving::Spanner *> ordered_added_elements_;

    mu::engraving::Score *score_ = nullptr;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpdrumsetresolver.h ---
export namespace mu::iex::guitarpro {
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpmastertracks.h ---
export namespace mu::iex::guitarpro {
struct GPMasterTracks {
    struct Automation {
        enum class Type { TEMPO, VOLUME, PAN };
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpnote.h ---
export namespace mu::iex::guitarpro {
struct GPNote {
    enum class TieType { NONE, START, MEDIATE, END };
    enum class VibratoType { NONE, SLIGHT, WIDE };
    enum class Ornament { NONE, LOWER_MORDENT, UPPER_MORDENT, INVERTED_TURN, TURN };
    enum class HammerOn { NONE, START, END };

    enum class PickScrape { NONE, DOWN, UP };

    struct Harmonic {
        enum class Type { NONE, NATURAL, ARTIFICIAL, PINCH, TAP, SEMI, FEED_BACK, TYPES };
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

    int accidental_value = ::mu::iex::guitarpro::GPNote::invalid_accidental;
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gprhythm.h ---
export namespace mu::iex::guitarpro {
struct GPRhythm {
    enum class RhytmType { SIXTY_FOURTH, THIRTY_SECOND, SIXTEENTH, EIGHTH, QUARTER, HALF, WHOLE };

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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpbeat.h ---
export namespace mu::iex::guitarpro {
struct GPBeat {
    enum class DynamicType { FFF, FF, F, MF, MP, P, PP, PPP };
    enum class LegatoType { NONE, START, MEDIATE, END };
    enum class Arpeggio { NONE, UP, DOWN };
    enum class Brush { NONE, UP, DOWN };
    enum class GraceNotes { NONE, ON_BEAT, BEFORE_BEAT };
    enum class VibratoWTremBar { NONE, SLIGHT, WIDE };
    enum class VibratoLeftHand { NONE, SLIGHT, WIDE };
    enum class Fadding { NONE, FADE_IN, FADE_OUT, VOLUME_SWELL };
    enum class Hairpin { NONE, CRESCENDO, DECRESCENDO };
    enum class PickStroke { NONE, UP, DOWN };
    enum class Wah { NONE, OPEN, CLOSED };
    enum class Golpe { NONE, FINGER, THUMB };
    enum class TappingHand { NONE, RIGHT, LEFT };
    enum class Rasgueado {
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

    enum class OttavaType { NONE, MA15, VA8, VB8, MB15 };

    enum class HarmonicMarkType { NONE, ARTIFICIAL, PINCH, TAP, SEMI, FEED_BACK };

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

    enum class BeamMode { AUTO, JOINED, BROKEN, BROKEN2, BROKEN2_JOINED };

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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpscore.h ---
export namespace mu::iex::guitarpro {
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gptrack.h ---
export namespace mu::iex::guitarpro {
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpvoice.h ---
export namespace mu::iex::guitarpro {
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpbar.h ---
export namespace mu::iex::guitarpro {
struct GPBar {
    enum class ClefType { G2, F4, C3, C4, NEUTRAL };
    enum class OttaviaType { MA15, VA8, REGULAR, VB8, MB15 };
    enum class SimileMark { NONE, SIMPLE, FIRST_OF_DOUBLE, SECOND_OF_DOUBLE };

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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpmasterbar.h ---
export namespace mu::iex::guitarpro {
struct GPMasterBar {
    struct Repeat {
        enum class Type { NONE, START, END, START_END };
        Type type{Type::NONE};
        int count{1};
    };

    struct KeySig {
        enum class Accidentals {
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
        enum class Mode { MAJOR, MINOR };
        Accidentals accidental_count{Accidentals::C};
        Mode mode{Mode::MAJOR};
    };
    enum class TripletFeelType { TRIPLET8TH, TRIPLET16TH, DOTTED8TH, DOTTED16TH, SCOTTISH8TH, SCOTTISH16TH, NONE };

    enum class BarlineType { NORMAL, DOUBLE };

    struct TimeSig {
        int numerator{0};
        int denominator{0};
    };

    struct Fermata {
        enum class Type { SHORT, MEDIUM, LONG };
        Type type{Type::MEDIUM};
        float length{0};
        int offset_num{0};   //numerator of offset field in GP
        int offset_denom{1}; //denominator of offset field in GP
    };

    struct Direction {
        enum class Type { REPEAT, JUMP, MARKER };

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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpdommodel.h ---
export namespace mu::iex::guitarpro {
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
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gp67dombuilder.h ---
export namespace mu::iex::guitarpro {

inline loia::StrView xml_node_name(loia::XmlNode node) {
    if (!node) {
        return {};
    }
    switch (node.type()) {
        case loia::XmlNodeType::Element:
        case loia::XmlNodeType::Pi:
        case loia::XmlNodeType::Declaration:
        case loia::XmlNodeType::Doctype:
        case loia::XmlNodeType::Document: return node.name();
        case loia::XmlNodeType::Pcdata:
        case loia::XmlNodeType::Cdata:
        case loia::XmlNodeType::Comment: return node.value();
        case loia::XmlNodeType::Null:
        default: return {};
    }
}

inline loia::String xml_text(loia::XmlNode node) {
    if (!node || node.type() != loia::XmlNodeType::Element) {
        return {};
    }
    loia::String result;
    for (loia::XmlNode child = node.first_child(); child; child = child.next_sibling()) {
        const loia::XmlNodeType type = child.type();
        if (type == loia::XmlNodeType::Pcdata || type == loia::XmlNodeType::Cdata) {
            result += muse::text_ops::from_utf8(child.value());
        }
    }
    return result;
}

inline loia::String xml_attr(loia::XmlNode node, loia::StrView name) {
    if (!node || node.type() != loia::XmlNodeType::Element) {
        return {};
    }
    const loia::XmlAttribute attr = node.attribute(name);
    return attr ? muse::text_ops::from_utf8(attr.value()) : loia::String();
}

struct GP67DomBuilder {

    enum class Version { GP6, GP7 };
    explicit GP67DomBuilder(Version version);

    void build_gp_dom_model(loia::XmlNode dom_elem);
    loia::Box<GPDomModel> get_gp_dom_model();

protected:

    void build_gp_score(loia::XmlNode score_node);
    void build_gp_master_tracks(loia::XmlNode master_track);
    void build_gp_audio_tracks(loia::XmlNode audio_track);
    void build_gp_tracks(loia::XmlNode tracks_node, loia::XmlNode version_node);
    void build_gp_master_bars(loia::XmlNode master_bars);
    void build_gp_bars(loia::XmlNode bars);
    void build_gp_voices(loia::XmlNode voices_node);
    void build_gp_beats(loia::XmlNode beats);
    void build_gp_notes(loia::XmlNode notes_node);
    void build_gp_rhythms(loia::XmlNode rhythms);

    void break_lyrics_on_beats_if_need();
    bool is_lyrics_on_beats() const;

    loia::Pair<int, loia::Box<GPTrack>> create_gp_track(loia::XmlNode track_node, loia::XmlNode version_node);

    loia::Box<GPMasterTracks> create_gp_master_track(loia::XmlNode metadata);
    loia::Box<GPMasterBar> create_gp_master_bar(loia::XmlNode master_bar_node);
    loia::Pair<int, loia::Box<GPBar>> create_gp_bar(loia::XmlNode bar_node);
    loia::Pair<int, loia::Box<GPVoice>> create_gp_voice(loia::XmlNode voice_node);
    loia::Pair<int, loia::Arc<GPBeat>> create_gp_beat(loia::XmlNode beat_node);
    loia::Pair<int, loia::Arc<GPNote>> create_gp_note(loia::XmlNode note_node);
    loia::Pair<int, loia::Arc<GPRhythm>> create_gp_rhythm(loia::XmlNode rhythm_node);

    void read_note_x_properties(loia::XmlNode properties_node, GPNote *n);
    void read_note_properties(loia::XmlNode properties_node, GPNote *n);
    void read_beat_x_properties(loia::XmlNode properties_node, GPBeat *b);
    loia::Box<GPNote::Bend> create_bend(loia::XmlNode property_node);
    GPBeat::Whammy read_whammy(loia::XmlNode elem) const;
    void read_harmonic(loia::XmlNode property_node, GPNote *note) const;

    loia::Vec<GPMasterTracks::Automation> read_tempo_map(loia::XmlNode current_node);
    GPTrack::RSE read_track_rse(loia::XmlNode track_child_node) const;
    GPMasterBar::KeySig read_key_sig(loia::XmlNode key_node) const;
    bool read_use_flats(loia::XmlNode key_node) const;
    GPMasterBar::TimeSig read_time_sig(loia::XmlNode time_node) const;
    void read_track_properties(loia::XmlNode properties_node, GPTrack *track, bool ignore_tuning_flats) const;
    void read_beat_properties(loia::XmlNode properties_node, GPBeat *beat) const;
    void read_diagram(loia::XmlNode items, GPTrack *track) const;
    void read_lyrics(loia::XmlNode items, GPTrack *track) const;
    loia::Vec<GPMasterBar::Fermata> read_fermatas(loia::XmlNode fermatas_node) const;
    loia::Vec<GPMasterBar::Direction> read_repeats_jumps(loia::XmlNode repeats_jumps_node) const;
    loia::Pair<loia::String, loia::String> read_master_bar_section(loia::XmlNode section_node) const;
    GPMasterBar::Repeat read_repeat(loia::XmlNode repeat_node) const;
    loia::Vec<int> read_ending(loia::XmlNode end_node) const;

    loia::HashMap<int, loia::Arc<GPNote>> notes;
    loia::HashMap<int, loia::Arc<GPRhythm>> rhythms_value;
    loia::HashMap<int, loia::Arc<GPBeat>> beats_value;
    loia::HashMap<int, loia::Box<GPVoice>> voices;
    loia::HashMap<int, loia::Box<GPBar>> bars_value;

    Version version_;

    loia::Pair<int, loia::Box<GPTrack>> create_gp6_track(loia::XmlNode track_node, loia::XmlNode version_node);
    void set_up_instrument(loia::XmlNode track_child_node, GPTrack *track);
    GPTrack::SoundAutomation read_rse_pick_up(loia::XmlNode rse_node) const;

    loia::Pair<int, loia::Box<GPTrack>> create_gp7_track(loia::XmlNode track_node, loia::XmlNode version_node);

    int read_midi_channel(loia::XmlNode track_child_node) const;
    int read_midi_programm(loia::XmlNode track_child_node) const;
    GPTrack::Sound read_sounds(loia::XmlNode track_child_node) const;
    GPTrack::SoundAutomation read_track_automation(loia::XmlNode automation_node) const;

    loia::Box<GPDomModel> gp_dom;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/guitarbendimporttypes.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
inline constexpr int gp_pitch_per_quartertone = 25;

// ---- shared types ----

struct SegmentData {
    double start_factor = 0.0;
    double end_factor = 1.0;
    int quarter_tones = 0;
};

// tie between originally tied notes should be removed and instead the bend after last grace note should be placed
struct LastGraceNoteData {
    bool should_move_tie = false;
    double end_factor = 1.0; // grace notes' durations are split equally and they have startFactor 0 (bend starts from the beginning)
};

struct GraceNotesImportInfo {
    loia::Vec<SegmentData> data;
    LastGraceNoteData last_note_data;
};

using segment_data_map_t = loia::BTreeMap<loia::usize, SegmentData>;
using grace_segment_map_t =
    loia::BTreeMap<loia::usize /* idx in chord */, GraceNotesImportInfo>; // each note can have multiple grace notes connected

using GraceAfterTrackMap = loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, grace_segment_map_t>>;

using TiedNotesTrackMap = loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, segment_data_map_t>>;

// ---- bend types ----

struct BendChordData {
    mu::engraving::Fraction start_tick;
    segment_data_map_t note_data_by_idx;
};

struct BendSegment {
    int start_time = -1;
    int middle_time = -1;
    int end_time = -1;
    int start_pitch = -1;
    int end_pitch = -1;

    inline int pitch_diff() const { return end_pitch - start_pitch; }
};

enum class BendType { NORMAL_BEND, PREBEND, HOLD, SLIGHT_BEND };

enum class ConnectionToNextNoteType {
    NONE,               // note doesn't connect to next tied note -> using "grace note after"
    MAIN_NOTE_CONNECTS, // new note isn't added, only adding bend between 2 originally tied notes
    LAST_GRACE_CONNECTS // grace notes are created and last of them connects to next tied note with bend
};

struct ImportedBendInfo {
    const mu::engraving::Note *note = nullptr;
    loia::Vec<BendSegment> segments;
    BendType type = BendType::NORMAL_BEND;
    int time_offset_from_start = 0;
    int pitch_offset_from_start = 0;

    ConnectionToNextNoteType connection_type = ConnectionToNextNoteType::NONE;
};

struct ChordImportedBendData {
    const mu::engraving::Chord *chord = nullptr;
    loia::HashMap<const mu::engraving::Note *, ImportedBendInfo> data_by_note;
};

using tied_chords_bend_data_chunk_t = loia::BTreeMap<mu::engraving::Fraction, ChordImportedBendData>;

// ---- dive types ----

enum class DiveType {
    NONE,
    DIVE,
    PRE_DIVE,
};

struct ImportedDiveInfo {
    const mu::engraving::Note *note = nullptr;
    DiveType type = DiveType::NONE;
    int quarter_tones = 0;
    double start_factor = 0.0;
    double end_factor = 1.0;
    loia::Vec<SegmentData> grace_dive_segments;
};

// ---- data contexts ----

struct BendDataContextSplitChord;

struct BendDataContext {
    GraceAfterTrackMap grace_after_bend_data;
    TiedNotesTrackMap tied_notes_bends_data;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, segment_data_map_t>> prebend_data;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, segment_data_map_t>> slight_bend_data;
    loia::Optional<loia::Box<BendDataContextSplitChord>> split_chord_ctx;
};

struct DiveDataContext {
    GraceAfterTrackMap grace_after_dive_data;
    TiedNotesTrackMap tied_notes_dives_data;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, segment_data_map_t>> pre_dive_data;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/bendinfoconverter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendInfoConverter {
    static ImportedBendInfo fill_bend_info(const mu::engraving::Note *note, const mu::engraving::PitchValues &pitch_values);
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/divedatacollector.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct DiveDataCollector {
    DiveDataCollector() = default;

    void collect_dive_data(const mu::engraving::Chord *chord, const mu::engraving::PitchValues &pitch_values);

    inline DiveDataContext &context() { return ctx_; }

private:
    struct PrevWhammy {
        int dest_pitch = 0;
        mu::engraving::Fraction end_tick;
    };

    DiveDataContext ctx_;
    loia::HashMap<mu::engraving::track_idx_t, PrevWhammy> last_whammy_by_track_;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/diveinfoconverter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
int gp_pitch_to_quarter_tones(int gp_pitch);

struct DiveInfoConverter {
    static ImportedDiveInfo fill_dive_info(const mu::engraving::Note *note, const mu::engraving::PitchValues &pitch_values,
                                           bool is_continued_whammy = false);

    static ImportedDiveInfo from_pitch_values(const mu::engraving::PitchValues &pitch_values, bool is_continued_whammy = false);
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/splitchord/bendchorddurationsplitter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendChordDurationSplitter {
    static loia::Vec<mu::engraving::Fraction> find_valid_note_split(const mu::engraving::Fraction &total_duration,
                                                                    const loia::Vec<mu::engraving::Fraction> &proportions,
                                                                    int max_denominator);
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/splitchord/benddatacontextsplitchord.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendDataContextSplitChord {
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<int, BendChordData>> bend_data_by_end_tick;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<int, loia::Vec<mu::engraving::Fraction>>> bend_chord_durations;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeSet<mu::engraving::Fraction>> reduntant_chord_ticks;
    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeSet<mu::engraving::Fraction>> chord_ticks_for_tie_back;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/splitchord/benddatacollectorsplitchord.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendDataCollectorSplitChord {

    void store_bend_data(const mu::engraving::Note *note, const mu::engraving::PitchValues &pitch_values);
    BendDataContextSplitChord collect_bend_data_context();

private:
    struct ChordBends {
        loia::Vec<ImportedBendInfo> bends;
        loia::HashMap<const mu::engraving::Note *, loia::usize> index_by_note;
    };

    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, ChordBends>> bend_info_for_note_;

    void fill_bends_durations(BendDataContextSplitChord &bend_data_ctx);
    void fill_bend_data(BendDataContextSplitChord &bend_data_ctx);
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/benddatacollector.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendDataCollector {

    BendDataCollector(mu::engraving::Score *score);
    void store_bend_data(const mu::engraving::Note *note, const mu::engraving::PitchValues &pitch_values);
    BendDataContext collect_bend_data_context();

private:
    mu::engraving::Score *score_ = nullptr;
    loia::BTreeMap<mu::engraving::track_idx_t,
                   loia::BTreeMap<mu::engraving::Fraction, loia::HashMap<const mu::engraving::Note *, ImportedBendInfo>>>
        bend_info_for_note_;

    loia::BTreeMap<mu::engraving::track_idx_t, loia::BTreeMap<mu::engraving::Fraction, tied_chords_bend_data_chunk_t>>
        regrouped_data_by_tied_chords_;

    loia::Optional<loia::Box<BendDataCollectorSplitChord>> bend_data_collector_split_chord_;

    // converts bendInfoForNote_ to regroupedData_, leaves bendInfoForNote_ empty
    // bendInfoForNote_ is needed to store separate bend data for each note, while regroupedData_ stores in format, comfortoble for import
    void regroup_bend_data_by_tied_chords();
    void fill_bend_data_context(BendDataContext &bend_data_ctx);

    // if first chord in chunk has more segments than tied notes, move segments forward to other notes
    void move_segments_to_tied_notes(tied_chords_bend_data_chunk_t &data_chunk, ImportedBendInfo &data_for_first_note,
                                     loia::usize note_idx);
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/splitchord/benddataprocessorsplitchord.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendDataProcessorSplitChord {
    BendDataProcessorSplitChord(mu::engraving::Score *score);
    void process_bends(const BendDataContextSplitChord &bend_data_ctx);

private:
    mu::engraving::Score *score_ = nullptr;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/bendbuilder.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct BendBuilder {
    void add_elements_to_score(mu::engraving::Score *score, const BendDataContext &bend_ctx, const DiveDataContext &dive_ctx);

private:
    loia::Optional<loia::Box<BendDataProcessorSplitChord>> bend_data_processor_split_chord_;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarbendimport/guitarbendimporter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::iex::guitarpro {
struct GuitarBendImporter {

    GuitarBendImporter(mu::engraving::Score *score);

    void collect_bend(mu::engraving::Note *note, const mu::engraving::PitchValues &pitch_values);
    void collect_dive(const mu::engraving::Chord *chord, const mu::engraving::PitchValues &pitch_values);
    void add_elements_to_score();

private:

    BendDataCollector bend_collector_;
    DiveDataCollector dive_collector_;
    BendBuilder bend_builder_;
    mu::engraving::Score *score_ = nullptr;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/gtp/gpconverter.h ---
export namespace mu::iex::guitarpro {

struct GPConverter {
    GPConverter(mu::engraving::Score *score, loia::Box<GPDomModel> &&input_gp_dom);

    void convert_gp();

    const loia::Box<GPDomModel> &gp_dom() const;

private:

    static constexpr int perc_channel = 9;
    using track_idx_t = mu::engraving::track_idx_t;
    using Fraction = mu::engraving::Fraction;
    using Measure = mu::engraving::Measure;
    using ChordRest = mu::engraving::ChordRest;
    using Note = mu::engraving::Note;

    using ChordRestContainer = loia::Vec<loia::Pair<mu::engraving::ChordRest *, const GPBeat *>>;
    using TieMap = loia::BTreeMap<track_idx_t, loia::Vec<mu::engraving::Tie *>>;

    struct Context {
        loia::i32 master_bar_index = 0;
        track_idx_t cur_track = 0;
        Fraction cur_tick;
    };

    void convert(const loia::Vec<loia::Box<GPMasterBar>> &m_bs);
    void clear_defected_spanner();

    void convert_master_bar(const GPMasterBar *m_b, Context ctx);
    void fix_empty_measures();
    void convert_bars(const loia::Vec<loia::Box<GPBar>> &bars, Context ctx);
    void convert_bar(const GPBar *bar, Context ctx);
    void convert_voices(const loia::Vec<loia::Box<GPVoice>> &, Context ctx);
    void convert_voice(const GPVoice *, Context ctx);
    void convert_beats(const loia::Vec<loia::Arc<GPBeat>> &beats, Context ctx);
    Fraction convert_beat(const GPBeat *beat, ChordRestContainer &grace_chords, Context ctx);
    void configure_grace_chord(const GPBeat *beat, ChordRest *cr, GPBeat::OttavaType type);
    void convert_notes(const loia::Vec<loia::Arc<GPNote>> &notes, ChordRest *cr);
    void convert_note(const GPNote *note, mu::engraving::ChordRest *cr);

    void set_up_gp_score(const GPScore *gpscore);
    void set_up_tracks(const loia::BTreeMap<int, loia::Box<GPTrack>> &tracks);
    void set_up_track(const loia::Box<GPTrack> &tracks);
    void collect_tempo_map(const GPMasterTracks *m_tr);
    void collect_fermatas(const GPMasterBar *m_b, mu::engraving::Measure *measure);
    void fix_percussion();

    Measure *add_measure(const GPMasterBar *m_b);
    void add_time_sig(const GPMasterBar *m_b, Measure *measure);
    void add_key_sig(const GPMasterBar *m_b, Measure *measure);
    void add_triplet_feel(const GPMasterBar *m_b, Measure *measure);
    void add_direction(const GPMasterBar *m_b, Measure *measure);
    void add_section(const GPMasterBar *m_b, Measure *measure);
    void add_repeat(const GPMasterBar *m_b, Measure *measure);
    void add_volta(const GPMasterBar *m_b, Measure *measure);
    void do_add_volta(const GPMasterBar *m_b, Measure *measure);
    void add_clef(const GPBar *bar, int cur_track);
    bool add_simile_mark(const GPBar *bar, int cur_track);
    void add_barline(const GPMasterBar *m_b, Measure *measure, loia::i32 master_bar_index);

    void add_tie(const GPNote *gpnote, Note *note, TieMap &ties);
    void add_fret_diagram(const GPBeat *gpnote, ChordRest *note, const Context &ctx, bool as_harmony = true);
    ChordRest *add_chord_rest(const GPBeat *beats, const Context &ctx);
    void add_ornament(const GPNote *gpnote, Note *note);
    void add_vibrato_left_hand(const GPNote *gpnote, Note *note);
    void add_trill(const GPNote *gpnote, Note *note);
    Note *add_harmonic(const GPNote *gpnote, Note *note);
    void add_fingering(const GPNote *gpnote, Note *note);
    void add_accent(const GPNote *gpnote, Note *note);
    void add_string_number(const GPNote *gpnote, Note *note);
    void add_tapping(const GPNote *gpnote, Note *note, engraving::TappingHand hand);
    void add_left_hand_tapping(const GPNote *gpnote);
    void add_right_hand_tapping(const GPNote *gpnote);
    void add_slide(const GPNote *gpnote, Note *note);
    void add_single_slide(const GPNote *gpnote, Note *note);
    void add_pick_scrape(const GPNote *gpnote, Note *note);
    void add_let_ring(const GPNote *gpnote, Note *note);
    void add_palm_mute(const GPNote *gpnote, Note *note);
    void collect_continuous_slide(const GPNote *gpnote, Note *note);
    void collect_hammer_on(const GPNote *gpnote, Note *note);
    void add_bend(const GPNote *gpnote, Note *note);
    void set_pitch(Note *note, const GPNote::MidiPitch &midi_pitch);
    void set_tpc(Note *note, int accidental);
    int calculate_drum_pitch(int element, int variation, const loia::String &instrument_name);
    void add_text_to_note(loia::String string, Note *note);

    void add_legato(const GPBeat *beat, ChordRest *cr);
    void add_ottava(const GPBeat *gpb, ChordRest *cr);
    void add_dynamic(const GPBeat *beat, ChordRest *cr);
    void add_tapping(const GPBeat *beat, ChordRest *cr);
    void add_slapped(const GPBeat *beat, ChordRest *cr);
    void add_popped(const GPBeat *beat, ChordRest *cr);
    void add_brush(const GPBeat *beat, ChordRest *cr);
    void add_arpeggio(const GPBeat *beat, ChordRest *cr);
    void add_timer(const GPBeat *beat, ChordRest *cr);
    void add_free_text(const GPBeat *beat, ChordRest *cr);
    void add_tuplet(const GPBeat *beat, ChordRest *cr);
    void add_let_ring(const GPBeat *gpbeat, ChordRest *cr);
    void add_palm_mute(const GPBeat *gpbeat, ChordRest *cr);
    void add_trill(const GPBeat *gpbeat, ChordRest *cr);
    void add_dive(const GPBeat *beat, ChordRest *cr);
    void add_pick_scrape(const GPBeat *beat, ChordRest *cr);
    void add_harmonic_mark(const GPBeat *gpbeat, ChordRest *cr);
    void setup_tuplet_style(mu::engraving::Tuplet *tuplet);
    void add_vibrato_w_trem_bar(const GPBeat *beat, ChordRest *cr);
    void add_vibrato_left_hand(const GPBeat *beat, ChordRest *cr);
    void add_fadding(const GPBeat *beat, ChordRest *cr);
    void add_hair_pin(const GPBeat *beat, ChordRest *cr);
    void add_rasgueado(const GPBeat *beat, ChordRest *cr);
    void add_pick_stroke(const GPBeat *beat, ChordRest *cr);
    void add_tremolo(const GPBeat *beat, ChordRest *cr);
    void add_wah(const GPBeat *beat, ChordRest *cr);
    void add_golpe(const GPBeat *beat, ChordRest *cr);
    void add_barre(const GPBeat *beat, ChordRest *cr);
    void add_lyrics(const GPBeat *beat, ChordRest *cr, const Context &ctx);
    void clear_defected_grace_chord(ChordRestContainer &grace_ghords);

    void add_continuous_slide_hammer_on();
    void add_fermatas();
    void add_tempo_map();
    void add_instrument_changes();
    void fill_uncompleted_measure(const Context &ctx);
    void hide_rests_in_empty_measures(track_idx_t start_track, track_idx_t end_track);
    int get_string_number_for(Note *p_note, int pitch) const;
    void fill_tuplet();
    bool tuplet_params_changed(const GPBeat *beat, const ChordRest *cr);
    void set_beam_mode(const GPBeat *beat, ChordRest *cr, Measure *measure, Fraction tick);
    void add_tuning();
    void add_capos();
    int capo_fret(const mu::engraving::Part *part) const;

    mu::engraving::EngravingConfiguration *engraving_configuration() const;

    mu::engraving::Score *score_value;
    loia::Box<GPDomModel> gp_dom_value;

    enum class SlideHammerOn { LEGATO_SLIDE, SLIDE, HAMMER_ON };
    loia::Vec<loia::Pair<Note *, SlideHammerOn>> slide_hammer_on_map;

    GPMasterBar::TimeSig last_time_sig;
    GPMasterBar::TripletFeelType last_triplet_feel = GPMasterBar::TripletFeelType::NONE;
    loia::HashMap<loia::usize, GPMasterBar::KeySig> last_key_sigs;
    loia::Vec<loia::Pair<Measure *, GPMasterBar::Fermata>> fermatas;
    loia::BTreeMultiMap<int, GPMasterTracks::Automation> tempo_map;
    loia::HashMap<track_idx_t, GPBar::Clef> clefs;
    loia::HashMap<track_idx_t, GPBeat::DynamicType> dynamics;
    loia::HashMap<track_idx_t, bool> has_capo_;
    TieMap ties_value;
    TieMap harmonic_ties;
    loia::HashMap<Note *, int> original_pitches_; // info of changed pitches for keeping track of ties
    loia::HashMap<mu::engraving::Chord *, mu::engraving::TremoloType> tremolos_in_chords_;
    loia::HashMap<track_idx_t, mu::engraving::Slur *> slurs; // map(track, slur)
    loia::HashMap<loia::u64 /* part ID */, int /* fret position */> capo_params_;

    mutable GPBeat *current_gp_beat_ = nullptr; // used for passing info from notes

    loia::HashMap<loia::u16, loia::u16> drum_extension;
    mu::engraving::Volta *last_volta = nullptr;
    int last_diagram_idx = -1;

    struct NextTupletInfo {
        Fraction ratio;
        Fraction duration;               // duration of all current elements
        loia::Vec<ChordRest *> elements; // elements that will be added to tuplet
        track_idx_t track;
        mu::engraving::Tuplet *tuplet = nullptr;
        mu::engraving::Measure *measure = nullptr;
        int lowest_base = ::mu::iex::guitarpro::GPConverter::NextTupletInfo::initial_lowest_base; // expected denominator
        static constexpr int initial_lowest_base = 1024;
    } next_tuplet_info_;

    // Index is the number of sharps. Using flat keysigs for signatures with double sharps
    loia::Vec<int> sharps_to_key_converter_ = loia::Vec<int>::of(0, 1, 2, 3, 4, 5, 6, 7, -4, -3, -2, -1);
    // Index is the number of sharps. Using sharp keysigs for signatures with double flats
    loia::Vec<int> sharps_to_flat_keys_converter_ = loia::Vec<int>::of(0, 1, 2, 3, 4, -7, -6, -5, -4, -3, -2, -1);

    static constexpr mu::engraving::voice_idx_t voices = 4;

    bool show_capo_ = true; // TODO-gp : settings

    bool chord_exists_in_bar_ = false;
    loia::Array<bool, ::mu::iex::guitarpro::GPConverter::voices> chord_exists_for_voice_;

    mu::engraving::BeamMode previous_beam_mode_ = mu::engraving::BeamMode::AUTO;

    loia::Box<GPDrumSetResolver> drum_resolver;
    loia::Box<ContiniousElementsBuilder> continious_elements_builder_;
    loia::Box<GuitarBendImporter> guitar_bend_importer_;

    loia::HashMap<mu::engraving::track_idx_t, const GPBeat *> last_whammy_beat_;
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/guitarprodrumset.h ---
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

export namespace mu::iex::guitarpro::drumset {
enum class DrumSetType : loia::u16 {
    DRUMS = 0,
    AGOGO,
    HAND_CLAP,
    TAMBOURINE,
    COWBELL,
    VIBRASLAP,
    BONGOS,
    CONGAS,
    TIMBALE,
    CABASA,
    MARACAS,
    WHISTLE,
    GUIRO,
    CLAVES,
    WOODBLOCK,
    CUICA,
    TRIANGLE,
    SHAKER,
    JINGLE_BELL,
    BELL_TREE,
    CASTANETS,
    SURDO
};

struct GpDrumSet {
    loia::StrView name;
    DrumSetType idx;
    loia::u8 num_lines;
};

inline const auto perc_staff_lines_from_instrument = [] {
    using Map = loia::HashMap<loia::StrView, GpDrumSet>;
    const Map::value_type entries[] = {
        {"Agogo", {"Agogo", DrumSetType::AGOGO, 2}},
        {"Hand Clap", {"Hand Clap", DrumSetType::HAND_CLAP, 1}},
        {"Tambourine", {"Tambourine", DrumSetType::TAMBOURINE, 1}},
        {"Cowbell", {"Cowbell", DrumSetType::COWBELL, 3}},
        {"Vibraslap", {"Vibraslap", DrumSetType::VIBRASLAP, 1}},
        {"Bongos", {"Bongos", DrumSetType::BONGOS, 2}},
        {"Congas", {"Congas", DrumSetType::CONGAS, 2}},
        {"Timbale", {"Timbale", DrumSetType::TIMBALE, 2}},
        {"Cabasa", {"Cabasa", DrumSetType::CABASA, 1}},
        {"Maracas", {"Maracas", DrumSetType::MARACAS, 2}},
        {"Whistle", {"Whistle", DrumSetType::WHISTLE, 2}},
        {"Guiro", {"Guiro", DrumSetType::GUIRO, 2}},
        {"Claves", {"Claves", DrumSetType::CLAVES, 1}},
        {"Woodblock", {"Woodblock", DrumSetType::WOODBLOCK, 2}},
        {"Cuica", {"Cuica", DrumSetType::CUICA, 1}},
        {"Triangle", {"Triangle", DrumSetType::TRIANGLE, 1}},
        {"Shaker", {"Shaker", DrumSetType::SHAKER, 1}},
        {"Jingle Bell", {"Jingle Bell", DrumSetType::JINGLE_BELL, 1}},
        {"Bell Tree", {"Bell Tree", DrumSetType::BELL_TREE, 1}},
        {"Castanets", {"Castanets", DrumSetType::CASTANETS, 1}},
        {"Surdo", {"Surdo", DrumSetType::SURDO, 1}},
    };
    return Map::from_span(entries);
}();

inline mu::engraving::Drumset *gp_drumset = nullptr;
inline mu::engraving::Drumset *gp_agogo_set = nullptr;
inline mu::engraving::Drumset *gp_hand_clap_set = nullptr;
inline mu::engraving::Drumset *gp_tambourine_set = nullptr;
inline mu::engraving::Drumset *gp_cowbell_set = nullptr;
inline mu::engraving::Drumset *gp_vibraslap_set = nullptr;
inline mu::engraving::Drumset *gp_bongos_set = nullptr;
inline mu::engraving::Drumset *gp_congas_set = nullptr;
inline mu::engraving::Drumset *gp_timbales_set = nullptr;
inline mu::engraving::Drumset *gp_cabasa_set = nullptr;
inline mu::engraving::Drumset *gp_maracas_set = nullptr;
inline mu::engraving::Drumset *gp_whistle_set = nullptr;
inline mu::engraving::Drumset *gp_guiro_set = nullptr;
inline mu::engraving::Drumset *gp_claves_set = nullptr;
inline mu::engraving::Drumset *gp_woodblock_set = nullptr;
inline mu::engraving::Drumset *gp_cuica_set = nullptr;
inline mu::engraving::Drumset *gp_triangle_set = nullptr;
inline mu::engraving::Drumset *gp_shaker_set = nullptr;
inline mu::engraving::Drumset *gp_jingle_bell_set = nullptr;
inline mu::engraving::Drumset *gp_bell_tree_set = nullptr;
inline mu::engraving::Drumset *gp_castanets_set = nullptr;
inline mu::engraving::Drumset *gp_surdo_set = nullptr;

void init_guitar_pro_drumset();
void init_guitar_pro_percussion_set(const GpDrumSet &ds);
void set_instrument_drumset(mu::engraving::Instrument *instrument, const GpDrumSet &ds);
} // namespace mu::iex::guitarpro::drumset

// --- src/importexport/guitarpro/internal/importgtp.h ---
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

export namespace mu::iex::guitarpro {
inline constexpr int gp_max_lyric_lines = 5;
inline constexpr int gp_max_track_number = 32;
inline constexpr int gp_max_string_number = 7;
inline constexpr int gp_default_percussion_channel = 9;
inline constexpr int gp_invalid_keysig = 127;
inline constexpr int gp_volta_binary = 1;
inline constexpr int gp_volta_flags = 2;

mu::engraving::Err import_gtp(mu::engraving::MasterScore *score, muse::io::IODevice *io, bool experimental);

enum class Repeat : char;

struct GpTrack {
    int patch;
    loia::u8 volume, pan, chorus, reverb, phase, tremolo;
};

struct GPVolta {
    int volta_type;
    loia::Vec<int> volta_info;
};

/* How the fermatas are represented in Guitar Pro is two integers, the
 * first is an index value and the second is the time division that
 * index value refers to, and they are givin with respect to a
 * measure. Time division 0 means a minim, 1 is a crotchet, 2 is a
 * quaver and so on, with the index (counting from 0) referring to how
 * many time divisions occur before the fermata. These numbers are
 * separated in GP6 with a '/' character. For example, a note
 * occurring on the third beat of a measure in a 4/4 bar would be
 * represented as 2/1.
 */

struct GPFermata {
    int index;
    int time_division;
    loia::String type;
};

struct GPLyrics {
    loia::Vec<loia::String> lyrics;
    loia::Vec<mu::engraving::Segment *> segments;
    loia::Vec<loia::usize> lyric_pos;
    loia::usize from_beat = 0;
    loia::usize beat_counter_value = 0;
    loia::usize lyric_track = 0;
};

struct GpBar {
    mu::engraving::Fraction timesig = mu::engraving::Fraction(4, 4);
    bool free_time = false;
    int keysig = ::mu::iex::guitarpro::gp_invalid_keysig;
    loia::String marker;
    mu::engraving::BarLineType bar_line = mu::engraving::BarLineType::NORMAL;
    mu::engraving::Repeat repeat_flags = mu::engraving::Repeat::NONE;
    int repeats = 2;
    GPVolta volta;
    loia::String direction;
    loia::String direction_style;
    loia::String section[2];
    loia::Vec<loia::String> directions;
};

//---------------------------------------------------------
//   GuitarPro
//---------------------------------------------------------

struct GuitarPro {
    mu::engraving::EngravingConfiguration *engraving_configuration() const;

protected:

    using staff_idx_t = mu::engraving::staff_idx_t;
    using track_idx_t = mu::engraving::track_idx_t;
    using Fraction = mu::engraving::Fraction;
    using Measure = mu::engraving::Measure;
    using ChordRest = mu::engraving::ChordRest;
    using Chord = mu::engraving::Chord;
    using Note = mu::engraving::Note;

    enum class TabImportOption { STANDARD = 1, TAB = 2, BOTH = 3 };

    struct GPProperties {
        loia::Vec<TabImportOption> parts_import_options;
    };

    struct ReadNoteResult {
        bool slur = false;
        bool hammer_on_pull_off = false;
        bool let_ring = false;
        bool palm_mute = false;
        bool trill = false;
        bool vibrato = false;

        /// harmonic marks
        bool harmonic_artificial = false;
        bool harmonic_pinch = false;
        bool harmonic_tap = false;
        bool harmonic_semi = false;
    };

    GPProperties properties_;

    loia::Vec<Note *> slide_list; //list of start slide notes

    // note effect bit masks
    static const loia::u8 effect_bend = 0x1;
    static const loia::u8 effect_staccato = 0x1;
    static const loia::u8 effect_hammer = 0x2;
    static const loia::u8 effect_palm_mute = 0x2;
    static const loia::u8 effect_tremolo = 0x4;
    static const loia::u8 effect_let_ring = 0x8;
    static const loia::u8 effect_slide_old = 0x4;
    static const loia::u8 effect_slide = 0x8;
    static const loia::u8 effect_grace = 0x10;
    static const loia::u8 effect_artificial_harmonic = 0x10;
    static const loia::u8 effect_trill = 0x20;
    static const loia::u8 effect_ghost = 0x01;
    static const loia::u8 effect_vibrato = 0x40;

    // arpeggio direction masks
    static const loia::u8 arpeggio_up = 0xa;
    static const loia::u8 arpeggio_down = 0x2;

    // note bit masks
    static const loia::u8 note_ghost = 0x04;       // 2
    static const loia::u8 note_dead = 0x20;        //5
    static const loia::u8 note_dynamic = 0x10;     // 4
    static const loia::u8 note_fret = 0x20;        //5
    static const loia::u8 note_fingering = 0x80;   //7
    static const loia::u8 note_marcato = 0x02;     //1
    static const loia::u8 note_sforzato = 0x40;    //6
    static const loia::u8 note_slur = 0x8;         //3
    static const loia::u8 note_appogiatura = 0x02; //1

    // beat bit masks
    static const loia::u8 beat_rasgueado = 0x01;
    static const loia::u8 beat_vibrato_tremolo = 0x02;
    static const loia::u8 beat_fade = 0x10;
    static const loia::u8 beat_effect = 0x20;
    static const loia::u8 beat_tremolo = 0x04;
    static const loia::u8 beat_arpeggio = 0x40;
    static const loia::u8 beat_stroke_dir = 0x02;
    static const loia::u8 beat_dotted = 0x01;
    static const loia::u8 beat_pause = 0x40;
    static const loia::u8 beat_tuplet = 0x20;
    static const loia::u8 beat_lyrics = 0x4;
    static const loia::u8 beat_effects_value = 0x8;
    static const loia::u8 beat_mix_change = 0x10;
    static const loia::u8 beat_chord = 0x2;

    // score bit masks
    static const loia::u8 score_timesig_numerator = 0x1;
    static const loia::u8 score_timesig_denominator = 0x2;
    static const loia::u8 score_repeat_start = 0x4;
    static const loia::u8 score_repeat_end = 0x8;
    static const loia::u8 score_marker = 0x20;
    static const loia::u8 score_volta = 0x10;
    static const loia::u8 score_keysig = 0x40;
    static const loia::u8 score_double_bar = 0x80;

    // slide kinds
    static const int shift_slide = 1;
    static const int legato_slide = 2;
    static const int slide_out_down = 4;
    static const int slide_out_up = 8;
    static const int slide_in_above = 16;
    static const int slide_in_below = 32;

    // harmonic mark types
    static const int harmonic_mark_natural = 1;
    static const int harmonic_mark_artificial = 2;
    static const int harmonic_mark_tap = 3;
    static const int harmonic_mark_pinch = 4;
    static const int harmonic_mark_semi = 5;

    static const int max_pitch = 127;
    static const char *const errmsg[];
    int version = 0;
    int key = 0;

    mu::engraving::Segment *last_segment = nullptr;
    Measure *last_measure = nullptr;
    int last_tempo = -1;

    loia::Vec<mu::engraving::Ottava *> ottava;   /// will be removed
    mu::engraving::Hairpin **hairpins = nullptr; /// will be removed
    mu::engraving::MasterScore *score = nullptr;
    muse::io::IODevice *f = nullptr;
    int cur_pos = 0;
    int previous_tempo = -1;
    loia::Vec<int> previous_dynamic_by_track;
    constexpr static int invalid_dynamic = -1;
    constexpr static int default_dynamic = 0;
    int tempo = -1;
    loia::HashMap<int, int> slides;

    GPLyrics gp_lyrics;
    int slide = 0;
    int volta_sequence = 0;
    loia::Vec<mu::engraving::Slur *> slurs;
    loia::Optional<loia::String> read_error_;

    void set_read_error(loia::StrView msg);
    void skip(loia::i64 len);
    void read(void *p, loia::i64 len);
    loia::u8 read_u_int8();
    int read_char();
    loia::String read_pascal_string(int);

    loia::String read_word_pascal_string();
    loia::String read_byte_pascal_string();
    int read_int();
    loia::String read_delphi_string();
    void read_volta(GPVolta *, Measure *);
    void read_bend(Note *);
    loia::Vec<mu::engraving::PitchValue> read_bend_data_from_file();
    void create_bend(Note *note, loia::Vec<mu::engraving::PitchValue> &bend_data);
    virtual bool read_mix_change(Measure *measure);
    virtual int read_beat_effects(int track, mu::engraving::Segment *) = 0;
    void read_lyrics();
    void read_channels();
    void set_tuplet(mu::engraving::Tuplet *tuplet, int tuple);
    void setup_tuplet_style(mu::engraving::Tuplet *tuplet);
    Fraction len2fraction(int len);
    void add_dynamic(Note *, int d);
    void create_measures();
    void apply_beat_effects(mu::engraving::Chord *, int input_beat_effects, bool &has_vibrato_left_hand, bool &has_vibrato_w_trem_bar);
    void read_tremolo_bar(int track, mu::engraving::Segment *);
    void read_chord(mu::engraving::Segment *seg, int track, int num_strings, loia::String name, bool gp_header);
    void rests_for_empty_beats(mu::engraving::Segment *seg, Measure *measure, ChordRest *cr, Fraction &l, int track, const Fraction &tick);
    void create_slur(bool has_slur, staff_idx_t staff_idx, ChordRest *cr);
    void create_slide(int slide, ChordRest *cr, int staff_idx, Note *note = nullptr);
    /// GP4 and GP5 store a shift or legato slide on its start note only. It ends on the note on
    /// the same string in one of the next max_chords chords of the start's track; rests and
    /// barlines in between do not stop it.
    static Note *slide_end_note(const Note &start, loia::usize max_chords);
    void add_text_to_note(loia::String text, Note *note);
    void add_text_articulation(Note *note, mu::engraving::ArticulationTextType type);
    void add_palm_mute(ChordRest *cr, bool has_palm_mute);
    void add_let_ring(ChordRest *cr, bool has_palm_mute);
    void add_trill(ChordRest *cr, bool has_trill);
    void add_hammer_on_pull_off(ChordRest *cr, bool has_hammer_on_pull_off);
    void add_rasgueado(ChordRest *cr, bool has_rasgueado);
    void add_vibrato_left_hand(ChordRest *cr, bool has_vibrato_left_hand);
    void add_vibrato_w_trem_bar(ChordRest *cr, bool has_vibrato_w_trem_bar);
    void add_harmonic_marks(ChordRest *cr, bool has_harmonic_artificial, bool has_harmonic_pinch, bool has_harmonic_tap,
                            bool has_harmonic_semi);
    void add_tap(Chord *);
    void add_slap(Note *);
    void add_pop(Note *);
    bool create_tuning_string(int strings, int tuning[]); // returns useFlats

    virtual inline loia::Optional<loia::Box<GP67DomBuilder>> create_gp_dom_builder() const { return loia::nullopt; }

    [[nodiscard]] bool init_dynamics(loia::usize staves_num);
    void add_tunings();

public:
    loia::Vec<loia::String> tunings;

    void set_tempo(int n, Measure *measure);
    loia::String title, subtitle, artist, album, composer, poet;
    loia::Vec<loia::String> comments;
    loia::Array<GpTrack, ::mu::iex::guitarpro::gp_max_track_number * 2> channel_defaults;
    loia::usize staves = 0;
    loia::usize measures = 0;
    loia::Vec<GpBar> bars;
    loia::Optional<loia::Box<ContiniousElementsBuilder>> continious_elements_builder_;
    loia::Optional<loia::Box<GuitarBendImporter>> guitar_bend_importer_;

    enum class GuitarProError : char { GP_NO_ERROR, GP_UNKNOWN_FORMAT, GP_EOF, GP_BAD_NUMBER_OF_STRINGS };

    GuitarPro(mu::engraving::MasterScore *, int v);

    virtual inline ~GuitarPro() {}

    virtual bool read(muse::io::IODevice *) = 0;

    inline bool has_read_error() const { return read_error_.has_value(); }

    inline const loia::Optional<loia::String> &read_error() const { return read_error_; }

    inline loia::String error(GuitarProError n) const { return muse::text_ops::from_utf8(errmsg[int(n)]); }
};

//---------------------------------------------------------
//   GuitarPro1
//---------------------------------------------------------

struct GuitarPro1 : GuitarPro {
protected:
    ReadNoteResult read_note(int string, mu::engraving::Note *note);
    int read_beat_effects(int track, mu::engraving::Segment *) override;

public:
    inline GuitarPro1(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro2
//---------------------------------------------------------

struct GuitarPro2 : GuitarPro1 {
    inline GuitarPro2(mu::engraving::MasterScore *s, int v) : GuitarPro1(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro3
//---------------------------------------------------------

struct GuitarPro3 : GuitarPro1 {
private:
    int read_beat_effects(int track, mu::engraving::Segment *segment) override;

public:
    inline GuitarPro3(mu::engraving::MasterScore *s, int v) : GuitarPro1(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro4
//---------------------------------------------------------

struct GuitarPro4 : GuitarPro {
private:
    loia::Vec<int> cur_dynam;
    loia::Vec<int> tuple_kind;
    void read_info();
    ReadNoteResult read_note(int string, int staff_idx, Note *note);
    int read_beat_effects(int track, mu::engraving::Segment *segment) override;
    bool read_mix_change(mu::engraving::Measure *measure) override;
    int convert_g_p4_slide_num(int slide);

public:
    inline GuitarPro4(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro5
//---------------------------------------------------------

struct GuitarPro5 : GuitarPro {
private:
    loia::HashMap<loia::Pair<int, int>, bool> dead_end;
    int beat_counter_value{0};
    loia::HashMap<mu::engraving::Chord *, mu::engraving::TremoloType> tremolos_in_chords_; // for adding tremolo for tied notes
    loia::HashMap<Note *, Note *> harmonic_notes_;                                         // for adding ties for harmonic notes
    bool current_beat_has_rasgueado_ = false;
    loia::HashSet<ChordRest *> let_ring_for_chords_; // fixing gp5 bug with no storing let ring for tied notes
    loia::Vec<loia::Pair<Note *, Note *>> glissando_note_pairs_;

    void read_info();
    void read_page_setup();
    int read_beat_effects(int track, mu::engraving::Segment *segment) override;
    ReadNoteResult read_note(int string, Note *note);
    bool read_mix_change(Measure *measure) override;
    void read_measure(Measure *measure, int staff_idx, mu::engraving::Tuplet *[], bool mix_change);
    bool read_tracks();
    void read_measures(int starting_tempo);
    Fraction read_beat(const Fraction &tick, int voice, Measure *measure, int staff_idx, mu::engraving::Tuplet **tuplets, bool mix_change);
    ReadNoteResult read_note_effects(Note *);
    float natural_harmonic_from_fret(int fret);
    void add_glissandos();

public:
    inline GuitarPro5(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

//---------------------------------------------------------
//   GuitarPro6
//---------------------------------------------------------

struct GuitarPro6 : GuitarPro {
private:
    // an integer stored in the header indicating that the file is not compressed (BCFS).
    const int gpx_header_uncompressed = 1397113666;
    // an integer stored in the header indicating that the file is not compressed (BCFZ).
    const int gpx_header_compressed = 1514554178;
    int position = 0;
    // a constant storing the amount of bits per byte
    const int bits_in_byte = 8;
    bool gpx_eof_ = false;

    loia::Expected<void, loia::String> parse_file(loia::StrView filename, loia::Vec<loia::u8> *data);

    loia::Optional<int> try_read_bit(loia::Vec<loia::u8> *buffer);
    loia::Expected<loia::Vec<loia::u8>, loia::String> get_bytes(loia::Vec<loia::u8> *buffer, int offset, int length);
    loia::Expected<void, loia::String> read_gpx(loia::Vec<loia::u8> *buffer);
    loia::Expected<void, loia::String> read_gpx(loia::Vec<loia::u8> *buffer, int depth);
    loia::Expected<int, loia::String> read_integer(loia::Vec<loia::u8> *buffer, int offset);
    loia::Expected<loia::Vec<loia::u8>, loia::String> read_string(loia::Vec<loia::u8> *buffer, int offset, int length);
    loia::Optional<int> try_read_bits(loia::Vec<loia::u8> *buffer, int bits_to_read);
    loia::Optional<int> try_read_bits_reversed(loia::Vec<loia::u8> *buffer, int bits_to_read);
    void read_drum_note(Note *note, int element, int variation);
    void make_tie(Note *note);

    inline int read_beat_effects(int /*track*/, mu::engraving::Segment *) override { return 0; }

    loia::HashMap<loia::Pair<int, int>, Note *> slide_map;

protected:
    bool gpif_read_ = false;
    const static loia::HashMap<loia::String, loia::String> instrument_mapping;
    void read_gpif(loia::Vec<loia::u8> *data);

    virtual loia::Optional<loia::Box<GP67DomBuilder>> create_gp_dom_builder() const override;

public:
    inline GuitarPro6(mu::engraving::MasterScore *s) : GuitarPro(s, 6) {}

    inline GuitarPro6(mu::engraving::MasterScore *s, int v) : GuitarPro(s, v) {}

    bool read(muse::io::IODevice *) override;
};

struct GuitarPro7 : GuitarPro6 {
private:
    virtual loia::Optional<loia::Box<GP67DomBuilder>> create_gp_dom_builder() const override;

public:
    inline GuitarPro7(mu::engraving::MasterScore *s) : GuitarPro6(s, 7) {}

    bool read(muse::io::IODevice *) override;
    GPProperties read_properties(loia::Vec<loia::u8> *data);
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/importptb.h ---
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

export namespace mu::iex::guitarpro {
struct PowerTab {
private:
    muse::io::IODevice *file = nullptr;
    mu::engraving::MasterScore *score = nullptr;

    bool read_boolean();
    unsigned char read_u_int8();
    char read_char();
    unsigned short read_short();
    int read_int();
    void skip(int len = 1);
    loia::String read_string(int length = -1);

    struct PtSongInfo {
        int classification{0};
        int release_type{0};
        int album_type{0};
        int day{0};
        int month{0};
        int year{0};
        int style{0};
        int level{0};
        bool liverecording{0};
        loia::String name;
        loia::String interpret;
        loia::String album;
        loia::String author;
        loia::String lyricist;
        loia::String arranger;
        loia::String guitar_transcriber;
        loia::String bass_transcriber;
        loia::String lyrics;
        loia::String guitar_instructions;
        loia::String bass_instructions;
        loia::String instructions;
        loia::String copyright;
    };

    struct PtComponent {
        enum Type { EMPTY, GUITAR_IN, TEMPO, SYMBOL, BAR, NOTE, BEAT, T_DIRECTION };

        virtual inline Type type() { return EMPTY; }

        virtual inline ~PtComponent() {}
    };

    struct StRhytmSlash final : public PtComponent {
        int position{0};
        int duration{0};
        bool triplet{false};
        bool tripletend{false};
        bool dotted{false};
        bool double_dotted{false};
        bool is_rest{false};
    };

    struct PtGuitarIn final : public PtComponent {
        int rhythm_slash{true};
        int staff{0};
        int trackinfo{0};
        int section{0};
        int position{0};

        inline Type type() override { return GUITAR_IN; }
    };

    struct PtBar final : public PtComponent {
        int measure_no{0};
        int repeat_close{0};
        bool repeat_start{false};

        int numerator{0};
        int denominator{0};

        inline Type type() override { return BAR; }
    };

    loia::Vec<PtBar *> bars;

    struct PtNote final : public PtComponent {
        int value{0};
        int str{0};
        int bend{0};
        bool tied{false};
        bool dead{false};
        bool hammer{false};
        int slide{0};

        inline Type type() override { return NOTE; }
    };

    struct PtChord final : public PtComponent {
        int key;
        int formula;
        int modification;
        int extra;
        int top_fret;
        loia::Vec<int> frets;
    };

    struct PtChordText final : public PtComponent {
        int position;
        int key;
        int formula;
        int formula_mod;
        int extra;
    };

    struct PtBeat final : public PtComponent {
        int position{0};
        int staff{0};
        int voice{0};
        int mmrest{0};
        bool is_rest_value{false};
        int duration{0};
        int enters{0};
        int times{0};
        bool dotted{false};
        bool tuplet{false};
        bool double_dotted{false};
        bool vibrato{false};
        bool grace{false};
        bool arpeggio_up{false};
        bool arpeggio_down{false};
        bool palm_mute{false};
        bool accent{false};
        bool staccato{false};
        loia::Vec<PtNote> notes;

        inline PtBeat(int input_staff, int input_voice) : staff(input_staff), voice(input_voice) {}

        PtBeat() = default;

        inline Type type() override { return BEAT; }
    };

    struct TrackInfo {
        int number{0};
        loia::String name;
        int instrument{0};
        int volume{0};
        int balance{0};
        int reverb{0};
        int chorus{0};
        int tremolo{0};
        int phaser{0};
        int capo{0};
        loia::String tuning_name;
        int offset{0};
        loia::Vec<int> strings;
        int notes_count{0};
    };

    typedef loia::Ring<PtBeat> tBeatList;

    struct PtTrack;

    struct PtSection {
        int number{0};
        int staves{0};
        loia::String part_name;
        char part_marker{0};

        loia::Vec<int> staff_map;

        int tempo{0};

        loia::Vec<StRhytmSlash> rhythm;

        loia::BTreeMap<int, PtChordText> chord_text_map;
        loia::Vec<tBeatList> beats;
        loia::Ring<PtBar> bars;
        bool readed{false};

        void copy_tracks(PtTrack *);

        PtSection(int num);
    };

    struct ChordData {
        int a[3];

        auto operator<=>(const ChordData &) const noexcept = default;
    };

    struct PtTrack {
        loia::Vec<TrackInfo> infos;
        loia::Vec<PtSection> sections;
        PtSection &get_section(int ind);
        loia::BTreeMap<ChordData, PtChord> diagram_map;

        loia::Ring<PtGuitarIn> guitar_ins;
    };

    struct PtSong {
        PtSongInfo info;
        PtTrack track1;
        PtTrack track2;
    };

    void read_song_info(PtSongInfo &info);
    void read_data_instruments(PtTrack &info);
    void read_track_info(PtTrack &info);
    void read_guitar_in(PtTrack &info);
    void read_tempo_marker(PtTrack &info);
    void read_section_symbol(PtTrack &info);
    void read_section(PtSection &sec);
    void read_bar_line(PtSection &sec);
    void read_direction(PtSection &sec);
    void read_time_signature(PtBar *bar);
    void read_staff(int staff, PtSection &sec);
    void read_position(int staff, int voice, PtSection &sec);
    void read_note(PtBeat *beat);
    void read_rehearsal_sign(PtSection &sec);
    void read_chord_text(PtSection &sec);
    void read_chord(PtTrack &si);
    void read_rhytm_slash(PtSection &sec);

    void read_floating_text();
    void read_font_settings();
    void read_dynamic();
    void read_key_signature();

    bool read_version();
    int read_header_items();

    loia::Vec<int> last_staff_map;
    loia::Vec<int> get_staff_map(PtSection &sec);
    int repeat_count{0};
    void add_to_score(PtSection &sec);

    mu::engraving::Measure *create_measure(PtBar *bar, const mu::engraving::Fraction &tick);
    void fill_measure(tBeatList &elist, mu::engraving::Measure *measure, int staff, loia::Vec<mu::engraving::Note *> &);

    int staves{0};

    PtTrack *cur_track;
    int staff_inc{0};
    char last_part{0};

    PtSection *cur_section;

    loia::Vec<mu::engraving::PalmMute *> palm_mutes;
    void add_palm_mute(mu::engraving::Chord *);

public:
    inline PowerTab(muse::io::IODevice *f, mu::engraving::MasterScore *s) : file(f), score(s) {}

    mu::engraving::Err read();
};
} // namespace mu::iex::guitarpro

// --- src/importexport/guitarpro/internal/utils.h ---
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

export namespace mu::iex::guitarpro::utils {
int harmonic_overtone(mu::engraving::Note *note, float harmonic_value, int harmonic_type);
loia::Vec<int> standard_tuning_for(int midi_program, int strings_count);
bool is_standard_tuning(int midi_program, const loia::Vec<int> &tuning);
mu::engraving::Chord *get_located_chord(mu::engraving::Score *score, mu::engraving::Fraction tick_fr, mu::engraving::track_idx_t track);
void create_ghost_note_paren_groups(mu::engraving::Chord *ch);
void add_play_count_texts(mu::engraving::Score *score);
} // namespace mu::iex::guitarpro::utils
