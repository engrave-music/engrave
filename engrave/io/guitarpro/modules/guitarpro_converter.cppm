// SPDX-License-Identifier: GPL-3.0-only
module engrave.io.guitarpro:converter;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.io.mscx;
import :bend_import;
import :continuous;
import :gtp_model;

namespace engrave::io::guitarpro {

struct GPConverter {
    GPConverter(engrave::score::Score *score, loia::Box<GPDomModel> &&input_gp_dom);

    void convert_gp();

    const loia::Box<GPDomModel> &gp_dom() const;

private:
    loia::HashMap<loia::u64, engrave::score::StringData> string_datas_;

    static constexpr int perc_channel = 9;
    using track_idx_t = engrave::score::track_idx_t;
    using Fraction = engrave::score::Fraction;
    using Measure = engrave::score::Measure;
    using ChordRest = engrave::score::ChordRest;
    using Note = engrave::score::Note;

    using ChordRestContainer = loia::Vec<loia::Pair<engrave::score::ChordRest *, const GPBeat *>>;
    using TieMap = loia::BTreeMap<track_idx_t, loia::Vec<engrave::score::Tie *>>;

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
    void convert_note(const GPNote *note, engrave::score::ChordRest *cr);

    void set_up_gp_score(const GPScore *gpscore);
    void set_up_tracks(const loia::BTreeMap<int, loia::Box<GPTrack>> &tracks);
    void set_up_track(const loia::Box<GPTrack> &tracks);
    void collect_tempo_map(const GPMasterTracks *m_tr);
    void collect_fermatas(const GPMasterBar *m_b, engrave::score::Measure *measure);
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
    void add_tapping(const GPNote *gpnote, Note *note, engrave::score::TappingHand hand);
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
    void setup_tuplet_style(engrave::score::Tuplet *tuplet);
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
    int capo_fret(const engrave::score::Part *part) const;

    engrave::score::EngravingConfiguration *engraving_configuration() const;

    engrave::score::Score *score_value;
    loia::Box<GPDomModel> gp_dom_value;

    enum struct SlideHammerOn { LEGATO_SLIDE, SLIDE, HAMMER_ON };
    loia::Vec<loia::Pair<Note *, SlideHammerOn>> slide_hammer_on_map;

    GPMasterBar::TimeSig last_time_sig;
    bool inside_free_time_ = false;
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
    loia::HashMap<engrave::score::Chord *, engrave::score::TremoloType> tremolos_in_chords_;
    loia::HashMap<track_idx_t, engrave::score::Slur *> slurs; // map(track, slur)
    loia::HashMap<loia::u64 /* part ID */, int /* fret position */> capo_params_;

    GPBeat *current_gp_beat_ = nullptr; // used for passing info from notes

    loia::HashMap<loia::u16, loia::u16> drum_extension;
    engrave::score::Volta *last_volta = nullptr;
    int last_diagram_idx = -1;

    struct NextTupletInfo {
        Fraction ratio;
        Fraction duration;               // duration of all current elements
        loia::Vec<ChordRest *> elements; // elements that will be added to tuplet
        track_idx_t track;
        engrave::score::Tuplet *tuplet = nullptr;
        engrave::score::Measure *measure = nullptr;
        int lowest_base = ::engrave::io::guitarpro::GPConverter::NextTupletInfo::initial_lowest_base; // expected denominator
        static constexpr int initial_lowest_base = 1024;
    } next_tuplet_info_;

    // Index is the number of sharps. Using flat keysigs for signatures with double sharps
    loia::Vec<int> sharps_to_key_converter_ = loia::Vec<int>::of(0, 1, 2, 3, 4, 5, 6, 7, -4, -3, -2, -1);
    // Index is the number of sharps. Using sharp keysigs for signatures with double flats
    loia::Vec<int> sharps_to_flat_keys_converter_ = loia::Vec<int>::of(0, 1, 2, 3, 4, -7, -6, -5, -4, -3, -2, -1);

    static constexpr engrave::score::voice_idx_t voices = 4;

    bool show_capo_ = true; // TODO-gp : settings

    bool chord_exists_in_bar_ = false;
    loia::Array<bool, ::engrave::io::guitarpro::GPConverter::voices> chord_exists_for_voice_;

    engrave::score::BeamMode previous_beam_mode_ = engrave::score::BeamMode::AUTO;

    loia::Box<GPDrumSetResolver> drum_resolver;
    loia::Box<ContiniousElementsBuilder> continious_elements_builder_;
    loia::Box<GuitarBendImporter> guitar_bend_importer_;

    loia::HashMap<engrave::score::track_idx_t, const GPBeat *> last_whammy_beat_;
};
} // namespace engrave::io::guitarpro
