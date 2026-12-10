#pragma once

#include <loia/arc.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "gpnote.h"
#include "gprhythm.h"

namespace mu::iex::guitarpro {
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
