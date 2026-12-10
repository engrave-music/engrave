module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"
#include "muse/macros/global.h"

export module engrave.engraving.dom:score;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import :infra;
import :base;
import :mid;
import :leaf_a;
import :leaf_b;
import :leaf_c;
import :leaf_d;

// --- src/engraving/dom/factory.h ---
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

export namespace mu::engraving {
struct Ambitus;
struct BarLine;
struct Bend;
struct Breath;
struct Capo;
struct ChordBracket;
struct ChordLine;
struct Clef;
struct Dynamic;
struct Expression;
struct FBox;
struct FSymbol;
struct Fermata;
struct FiguredBass;
struct FiguredBassItem;
struct Fingering;
struct FretDiagram;
struct Glissando;
struct GradualTempoChange;
struct HBox;
struct HammerOnPullOff;
struct HarmonicMark;
struct Image;
struct InstrumentChange;
struct InstrumentName;
struct Jump;
struct KeySig;
struct LaissezVib;
struct LayoutBreak;
struct LetRing;
struct MMRest;
struct MMRestRange;
struct Marker;
struct MeasureNumber;
struct MeasureRepeat;
struct NoteLine;
struct Ottava;
struct Page;
struct PalmMute;
struct Part;
struct PartialLyricsLine;
struct PartialTie;
struct Pedal;
struct PickScrape;
struct PlayCountText;
struct PlayTechAnnotation;
struct Rasgueado;
struct RehearsalMark;
struct SharedPart;
struct StaffState;
struct StaffText;
struct StaffTypeChange;
struct StaveSharingLabel;
struct Sticking;
struct SystemDivider;
struct TBox;
struct Tapping;
struct TappingText;
struct TempoText;
struct TextLine;
struct TimeTickAnchor;
struct TremoloBar;
struct TremoloSingleChord;
struct TremoloTwoChord;
struct Trill;
struct TripletFeel;
struct Vibrato;
struct Volta;
struct WhammyBar;

enum class SegmentType;
enum class TripletFeelType : unsigned char;

struct Factory {

    static EngravingItem *create_item(ElementType type, DummyParentOr<EngravingItem> parent);
    static EngravingItem *create_item_by_name(loia::StrView name, DummyParentOr<EngravingItem> parent);

    static Accidental *create_accidental(DummyParentOr<EngravingItem> parent);

    static Ambitus *create_ambitus(DummyParentOr<Segment> parent);

    static Arpeggio *create_arpeggio(DummyParentOr<Chord> parent);

    static ChordBracket *create_chord_bracket(DummyParentOr<Chord> parent);

    static Articulation *create_articulation(DummyParentOr<ChordRest> parent);

    static Tapping *create_tapping(DummyParentOr<ChordRest> parent);

    static Ornament *create_ornament(DummyParentOr<ChordRest> parent);

    static BarLine *create_bar_line(DummyParentOr<Segment> parent);
    static BarLine *copy_bar_line(const BarLine &src);

    static Beam *create_beam(Score *parent);

    static Bend *create_bend(DummyParentOr<Note> parent);

    static BracketItem *create_bracket_item(DummyParentOr<EngravingItem> parent);
    static BracketItem *create_bracket_item(DummyParentOr<EngravingItem> parent, BracketType bracket_type, loia::usize span);

    static Breath *create_breath(DummyParentOr<Segment> parent);

    static Chord *create_chord(DummyParentOr<Segment> parent);
    static Chord *copy_chord(const Chord &src, bool link = false);

    static ChordLine *create_chord_line(DummyParentOr<Chord> parent);
    static ChordLine *copy_chord_line(const ChordLine &src);

    static Clef *create_clef(DummyParentOr<Segment> parent);
    static Clef *copy_clef(const Clef &src);

    static Fermata *create_fermata(DummyParentOr<Segment> parent);

    static FiguredBass *create_figured_bass(DummyParentOr<Segment> parent);
    static FiguredBassItem *create_figured_bass_item(FiguredBass *parent, int line);

    static FretDiagram *create_fret_diagram(DummyParentOr<Segment> parent);
    static FretDiagram *copy_fret_diagram(const FretDiagram &src);

    static HarpPedalDiagram *create_harp_pedal_diagram(DummyParentOr<Segment> parent);
    static HarpPedalDiagram *copy_harp_pedal_diagram(const HarpPedalDiagram &src);

    static KeySig *create_key_sig(DummyParentOr<Segment> parent);
    static KeySig *copy_key_sig(const KeySig &src);

    static LaissezVib *create_laissez_vib(DummyParentOr<Note> parent);
    static LaissezVib *copy_laissez_vib(const LaissezVib &src);

    static LayoutBreak *create_layout_break(DummyParentOr<MeasureBase> parent);
    static LayoutBreak *copy_layout_break(const LayoutBreak &src);

    static Lyrics *create_lyrics(DummyParentOr<ChordRest> parent);
    static Lyrics *copy_lyrics(const Lyrics &src);

    static LyricsLine *create_lyrics_line(DummyParentOr<EngravingItem> parent);
    static LyricsLine *copy_lyrics_line(const LyricsLine &src);

    static Measure *create_measure(Score *parent);
    static Measure *copy_measure(const Measure &src);

    static MeasureNumber *create_measure_number(DummyParentOr<Measure> parent);
    static MMRestRange *create_mm_rest_range(DummyParentOr<Measure> parent);

    static MeasureRepeat *create_measure_repeat(DummyParentOr<Segment> parent);
    static MeasureRepeat *copy_measure_repeat(const MeasureRepeat &src);

    static Note *create_note(DummyParentOr<Chord> parent);
    static Note *copy_note(const Note &src, bool link = false);

    static NoteLine *create_note_line(DummyParentOr<Note> parent);

    static Page *create_page(Score *parent);

    static Part *create_part(Score *parent);
    static SharedPart *create_shared_part(Score *parent);

    static Parenthesis *create_parenthesis(DummyParentOr<EngravingItem> parent);
    static Parenthesis *copy_parenthesis(const Parenthesis &src);

    static PartialTie *create_partial_tie(DummyParentOr<Note> parent);
    static PartialTie *copy_partial_tie(const PartialTie &src);

    static PartialLyricsLine *create_partial_lyrics_line(DummyParentOr<EngravingItem> parent);
    static PartialLyricsLine *copy_partial_lyrics_line(const PartialLyricsLine &src);

    static Rest *create_rest(DummyParentOr<Segment> parent);
    static Rest *create_rest(DummyParentOr<Segment> parent, const TDuration &t);
    static Rest *copy_rest(const Rest &src, bool link = false);
    static MMRest *create_mm_rest(DummyParentOr<Segment> parent);
    static MMRest *copy_mm_rest(const MMRest &src, bool link = false);

    static DeadSlapped *create_dead_slapped(Rest *parent);
    static DeadSlapped *copy_dead_slapped(const DeadSlapped &src);

    static Segment *create_segment(DummyParentOr<Measure> parent);
    static Segment *create_segment(DummyParentOr<Measure> parent, SegmentType type, const Fraction &t);

    static Slur *create_slur(DummyParentOr<EngravingItem> parent);

    static Spacer *create_spacer(DummyParentOr<Measure> parent);

    static Staff *create_staff(Part *parent);

    static StaffState *create_staff_state(DummyParentOr<EngravingItem> parent);

    static StaffTypeChange *create_staff_type_change(DummyParentOr<MeasureBase> parent);

    static StaffText *create_staff_text(DummyParentOr<Segment> parent, TextStyleType text_style_type = TextStyleType::STAFF);
    static StaveSharingLabel *create_stave_sharing_label(DummyParentOr<Segment> parent,
                                                         TextStyleType text_style_type = TextStyleType::STAVE_SHARING);

    static SoundFlag *create_sound_flag(DummyParentOr<EngravingItem> parent);

    static Expression *create_expression(DummyParentOr<Segment> parent);

    static RehearsalMark *create_rehearsal_mark(DummyParentOr<Segment> parent);

    static System *create_system(Score *parent);
    static SystemDivider *create_system_divider(DummyParentOr<System> parent);
    static InstrumentName *create_instrument_name(DummyParentOr<System> parent);
    static SystemText *create_system_text(DummyParentOr<Segment> parent, TextStyleType text_style_type = TextStyleType::SYSTEM,
                                          ElementType type = ElementType::SYSTEM_TEXT);

    static TappingText *create_tapping_text(Tapping *parent);

    static InstrumentChange *create_instrument_change(DummyParentOr<Segment> parent);
    static InstrumentChange *create_instrument_change(DummyParentOr<Segment> parent, const Instrument &instrument);

    static Sticking *create_sticking(DummyParentOr<Segment> parent);

    static Fingering *create_fingering(DummyParentOr<Note> parent);
    static Fingering *create_fingering(DummyParentOr<Note> parent, TextStyleType text_style_type);

    static Harmony *create_harmony(DummyParentOr<EngravingItem> parent);

    static TempoText *create_tempo_text(DummyParentOr<Segment> parent);

    static Text *create_text(DummyParentOr<EngravingItem> parent, TextStyleType tid = TextStyleType::DEFAULT);
    static Text *copy_text(const Text &src);

    static Tie *create_tie(DummyParentOr<EngravingItem> parent);
    static Tie *copy_tie(const Tie &src);

    static TimeSig *create_time_sig(DummyParentOr<Segment> parent);
    static TimeSig *copy_time_sig(const TimeSig &src);

    static TremoloTwoChord *create_tremolo_two_chord(DummyParentOr<Chord> parent);
    static TremoloTwoChord *copy_tremolo_two_chord(const TremoloTwoChord &src);

    static TremoloSingleChord *create_tremolo_single_chord(DummyParentOr<Chord> parent);
    static TremoloSingleChord *copy_tremolo_single_chord(const TremoloSingleChord &src);

    static TremoloBar *create_tremolo_bar(DummyParentOr<EngravingItem> parent);

    static TripletFeel *create_triplet_feel(DummyParentOr<Segment> parent, TripletFeelType type);

    static Tuplet *create_tuplet(DummyParentOr<Measure> parent);
    static Tuplet *copy_tuplet(const Tuplet &src);

    static Hairpin *create_hairpin(DummyParentOr<EngravingItem> parent);

    static HammerOnPullOff *create_hammer_on_pull_off(DummyParentOr<EngravingItem> parent);

    static Glissando *create_glissando(DummyParentOr<EngravingItem> parent);

    static GuitarBend *create_guitar_bend(DummyParentOr<Note> parent);

    static Jump *create_jump(DummyParentOr<Measure> parent);

    static Trill *create_trill(DummyParentOr<EngravingItem> parent);

    static Vibrato *create_vibrato(DummyParentOr<EngravingItem> parent);

    static TextLine *create_text_line(DummyParentOr<EngravingItem> parent);

    static Ottava *create_ottava(DummyParentOr<EngravingItem> parent);

    static LetRing *create_let_ring(DummyParentOr<EngravingItem> parent);

    static Marker *create_marker(DummyParentOr<EngravingItem> parent);

    static Marker *create_marker(DummyParentOr<EngravingItem> parent, TextStyleType tid);

    static GradualTempoChange *create_gradual_tempo_change(DummyParentOr<EngravingItem> parent);

    static PalmMute *create_palm_mute(DummyParentOr<EngravingItem> parent);

    static WhammyBar *create_whammy_bar(DummyParentOr<EngravingItem> parent);

    static Rasgueado *create_rasgueado(DummyParentOr<EngravingItem> parent);

    static HarmonicMark *create_harmonic_mark(DummyParentOr<EngravingItem> parent);

    static PickScrape *create_pick_scrape(DummyParentOr<EngravingItem> parent);

    static Volta *create_volta(DummyParentOr<EngravingItem> parent);

    static Pedal *create_pedal(DummyParentOr<EngravingItem> parent);

    static Dynamic *create_dynamic(DummyParentOr<Segment> parent);

    static VBox *create_v_box(Score *parent);

    static VBox *create_v_box(const ElementType &type, Score *parent);

    static VBox *create_title_v_box(Score *parent);

    static HBox *create_h_box(Score *parent);

    static TBox *create_t_box(Score *parent);

    static FBox *create_f_box(Score *parent);

    static Image *create_image(DummyParentOr<EngravingItem> parent);

    static Symbol *create_symbol(DummyParentOr<EngravingItem> parent);
    static FSymbol *create_f_symbol(DummyParentOr<EngravingItem> parent);

    static PlayCountText *create_play_count_text(DummyParentOr<Segment> parent);

    static PlayTechAnnotation *create_play_tech_annotation(DummyParentOr<Segment> parent, PlayingTechniqueType technique_type,
                                                           TextStyleType style_type);

    static Capo *create_capo(DummyParentOr<Segment> parent);

    static TimeTickAnchor *create_time_tick_anchor(DummyParentOr<Segment> parent);

    static StringTunings *create_string_tunings(DummyParentOr<Segment> parent);
    static StringTunings *copy_string_tunings(const StringTunings &src);

private:
    static EngravingItem *do_create_item(ElementType type, DummyParentOr<EngravingItem> parent);

    template <typename T, typename Parent, typename... Args>
    static T *alloc_for_parent(Parent &&parent, Args &&...args);

    template <typename T, typename... Args>
    static T *alloc_copy(const T &src, Args &&...args);
};
} // namespace mu::engraving

// --- src/engraving/engravingproject.h ---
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

//! NOTE In addition to the score itself, the mscz file also stores other data,
//! such as synthesizer, mixer settings, omr, etc.
//! We should talk not just about the score, but about the Project.
//! So, the Engraving Project contains the score and all other data,
//! such as additional styles, sound settings, sound samples, and others.
//!
//! To simplify logic and reduce combinatorics,
//! we need to strive to ensure that there is work with the project everywhere;
//! accordingly, only the project should create and load the master score.

export namespace mu::engraving {
struct MasterScore;
struct MStyle;

struct EngravingProject {
    ~EngravingProject() noexcept;

    EngravingProject(const EngravingProject &) = delete;
    EngravingProject &operator=(const EngravingProject &) = delete;
    EngravingProject(EngravingProject &&) = delete;
    EngravingProject &operator=(EngravingProject &&) = delete;

    // services must outlive the project.
    static loia::Arc<EngravingProject> create(const EngravingServices &services);
    static loia::Arc<EngravingProject> create(const MStyle &style, const EngravingServices &services);

    const loia::String &file_path() const;
    void set_file_path(loia::StrView path);

    loia::String app_version() const;
    int msc_version() const;

    bool read_only() const;

    MasterScore *master_score() const;
    void set_master_score(MasterScore *score);
    EngravingResult<void> setup_master_score(bool force_mode);

    EngravingResult<void> load_mscz(const MscReader &msc, rw::ReadInOutData *data, bool ignore_version_error);
    bool write_mscz(MscWriter &writer, const write::WriteContext *ctx = nullptr);

    bool is_corrupted_upon_loading() const;
    EngravingResult<void> check_corrupted() const;

private:
    friend struct MasterScore;

    EngravingProject(const EngravingServices &services, const MStyle &style, loia::Weak<EngravingProject> self);

    const EngravingServices &services_;
    MasterScore *master_score_ = nullptr;

    bool is_corrupted_upon_loading_ = false;
};

using EngravingProjectPtr = loia::Arc<EngravingProject>;
} // namespace mu::engraving

// --- src/engraving/normalization/normalize.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
struct Score;
struct Measure;
struct Lyrics;
struct MasterScore;

struct NormalizeState {
    bool dirty = true;
    bool running = false;
    bool includes_hidden_staves = false;
    bool rebuild_midi_mapping = false;
};

enum struct NormalizeMode { TRANSACTION, LOAD, REPLAY };

struct NormalizeOptions {
    NormalizeMode mode = NormalizeMode::TRANSACTION;
    // Semantic state is current even for staves with no display geometry.
    bool include_hidden_staves = true;
};

void invalidate_normalization(Score &score);
void normalize_score(Score &score, NormalizeOptions options = {});
void normalize_document(MasterScore &master, NormalizeOptions options = {});
// Explicit command barrier; getters only read the published semantic state.
void prepare_semantic_edit(Score &score);
void normalize_measure_notes(Measure &measure, bool include_hidden_staves);
Fraction normalize_lyric_ticks(Lyrics &lyrics);
int normalize_measure_number(Measure &measure, int number);
} // namespace mu::engraving

// --- src/engraving/normalization/notes.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
struct Chord;
// Returns whether the cross-measure change requires a stem refresh.
bool normalize_cross_measure(Chord &chord, bool enabled);
} // namespace mu::engraving

// --- src/engraving/types/typesconv.h ---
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

export namespace mu::engraving {
struct TConv {
    TConv() = default;

    static loia::String to_xml(const loia::Vec<int> &v);
    static loia::Vec<int> from_xml(loia::StrView tag, const loia::Vec<int> &def);

    static loia::String to_xml(const loia::Vec<string_idx_t> &v);
    static loia::Vec<string_idx_t> from_xml(loia::StrView tag, const loia::Vec<string_idx_t> &def);

    static loia::StrView to_xml(ElementType v);
    static ElementType from_xml(loia::StrView tag, ElementType def, bool silent = false);

    static loia::String to_xml(AlignH v);
    static loia::String to_xml(AlignV v);
    static loia::String to_xml(Align v);
    static Align from_xml(loia::StrView str, Align def);
    static AlignH from_xml(loia::StrView str, AlignH def);
    static AlignV from_xml(loia::StrView str, AlignV def);

    static loia::String to_xml(OrnamentInterval interval);
    static OrnamentInterval from_xml(loia::StrView str, OrnamentInterval def);
    static IntervalStep from_xml(loia::StrView tag, IntervalStep def);
    static IntervalType from_xml(loia::StrView tag, IntervalType def);

    static loia::StrView to_xml(SymId v);
    static SymId from_xml(loia::StrView tag, SymId def);

    static loia::StrView to_xml(Orientation v);
    static Orientation from_xml(loia::StrView tag, Orientation def);

    static loia::StrView to_xml(SharedLabelOrientation v);
    static SharedLabelOrientation from_xml(loia::StrView tag, SharedLabelOrientation def);

    static loia::StrView to_xml(NoteHeadType v);
    static NoteHeadType from_xml(loia::StrView tag, NoteHeadType def);
    static loia::StrView to_xml(NoteHeadScheme v);
    static NoteHeadScheme from_xml(loia::StrView tag, NoteHeadScheme def);
    static loia::StrView to_xml(InstrumentLabelVisibility v);
    static InstrumentLabelVisibility from_xml(loia::StrView tag, InstrumentLabelVisibility def);
    static loia::StrView to_xml(NoteHeadGroup v);
    static NoteHeadGroup from_xml(loia::StrView tag, NoteHeadGroup def);

    static loia::StrView to_xml(ClefType v);
    static ClefType from_xml(loia::StrView tag, ClefType def);

    static SymId sym_id(DynamicType v);
    static DynamicType dynamic_type(SymId v);
    static DynamicType dynamic_type(loia::StrView string);
    static bool dynamic_valid(loia::StrView tag);
    static loia::StrView to_xml(DynamicType v);
    static DynamicType from_xml(loia::StrView tag, DynamicType def);
    static loia::StrView to_xml(DynamicSpeed v);
    static DynamicSpeed from_xml(loia::StrView tag, DynamicSpeed def);

    static loia::String to_xml(HookType v);
    static HookType from_xml(loia::StrView tag, HookType def);

    static loia::StrView to_xml(LineType v);
    static LineType from_xml(loia::StrView tag, LineType def);

    static loia::StrView to_xml(KeyMode v);
    static KeyMode from_xml(loia::StrView tag, KeyMode def);

    static loia::StrView to_xml(JianpuNumbering v);
    static JianpuNumbering from_xml(loia::StrView tag, JianpuNumbering def);

    static loia::StrView to_xml(Key v);
    static Key from_xml(loia::StrView tag, Key def);

    static loia::StrView to_xml(TextStyleType v);
    static TextStyleType from_xml(loia::StrView tag, TextStyleType def);

    static loia::StrView to_xml(ChangeMethod v);
    static ChangeMethod from_xml(loia::StrView tag, ChangeMethod def);
    static loia::FlatMap<int /*positionTick*/, int> easing_value_curve(const int ticks_duration, const int steps_count, const int amplitude,
                                                                       const ChangeMethod method);
    static loia::FlatMap<int /*positionTick*/, double> easing_value_curve(const int ticks_duration, const int steps_count,
                                                                          const double amplitude, const ChangeMethod method);

    static loia::String to_xml(const PitchValue &v);

    static loia::String to_xml(AccidentalRole v);
    static AccidentalRole from_xml(loia::StrView tag, AccidentalRole def);

    static loia::String to_xml(BeatsPerSecond v, int precision);
    static BeatsPerSecond from_xml(loia::StrView tag, BeatsPerSecond def);

    static loia::StrView to_xml(DurationType v);
    static DurationType from_xml(loia::StrView tag, DurationType def);

    static loia::StrView user_name(PlayingTechniqueType v);
    static loia::StrView to_xml(PlayingTechniqueType v);
    static PlayingTechniqueType from_xml(loia::StrView tag, PlayingTechniqueType def);

    static loia::StrView to_xml(GradualTempoChangeType v);
    static GradualTempoChangeType from_xml(loia::StrView tag, GradualTempoChangeType def);

    static loia::StrView to_xml(OrnamentStyle v);
    static OrnamentStyle from_xml(loia::StrView str, OrnamentStyle def);

    static loia::StrView to_xml(PlacementV v);
    static PlacementV from_xml(loia::StrView str, PlacementV def);
    static loia::StrView to_xml(PlacementH v);
    static PlacementH from_xml(loia::StrView str, PlacementH def);

    static loia::StrView to_xml(TextPlace v);
    static TextPlace from_xml(loia::StrView str, TextPlace def);

    static loia::StrView to_xml(DirectionV v);
    static DirectionV from_xml(loia::StrView str, DirectionV def);
    static loia::StrView to_xml(DirectionH v);
    static DirectionH from_xml(loia::StrView str, DirectionH def);

    static loia::StrView to_xml(LayoutBreakType v);
    static LayoutBreakType from_xml(loia::StrView str, LayoutBreakType def);

    static loia::StrView to_xml(VeloType v);
    static VeloType from_xml(loia::StrView str, VeloType def);

    static loia::StrView to_xml(BeamMode v);
    static BeamMode from_xml(loia::StrView str, BeamMode def);

    static loia::StrView to_xml(GlissandoStyle v);
    static GlissandoStyle from_xml(loia::StrView str, GlissandoStyle def);

    static loia::StrView to_xml(BarLineType v);
    static BarLineType from_xml(loia::StrView str, BarLineType def);

    static loia::StrView to_xml(TremoloType v);
    static TremoloType from_xml(loia::StrView str, TremoloType def);

    static loia::StrView to_xml(TremoloBarType v);
    static TremoloBarType from_xml(loia::StrView str, TremoloBarType def);

    static loia::StrView to_xml(BracketType v);
    static BracketType from_xml(loia::StrView str, BracketType def);

    static loia::StrView to_xml(ArpeggioType v);
    static ArpeggioType from_xml(loia::StrView tag, ArpeggioType def);

    static loia::String to_xml(EmbellishmentType v);
    static EmbellishmentType from_xml(loia::StrView tag, EmbellishmentType def);
    static loia::Vec<loia::String> embellishment_notes(EmbellishmentType v);
    static loia::usize embellishments_count();

    static loia::StrView to_xml(ChordLineType v);
    static ChordLineType from_xml(loia::StrView tag, ChordLineType def);

    static loia::StrView to_xml(GuitarBendType v);
    static GuitarBendType from_xml(loia::StrView tag, GuitarBendType def);

    static loia::StrView to_xml(NoteCaseType v);
    static NoteCaseType from_xml(loia::StrView tag, NoteCaseType def);

    static const loia::String &user_name(DrumNum v);

    static loia::StrView to_xml(GlissandoType v);
    static GlissandoType from_xml(loia::StrView tag, GlissandoType def);

    static loia::StrView to_xml(MarkerType v);
    static MarkerType from_xml(loia::StrView tag, MarkerType def);

    static loia::StrView to_xml(StaffGroup v);
    static StaffGroup from_xml(loia::StrView tag, StaffGroup def);

    static loia::StrView to_xml(StaffTypes v);
    static StaffTypes from_xml(loia::StrView tag, StaffTypes def);

    static loia::StrView to_xml(TrillType v);
    static TrillType from_xml(loia::StrView tag, TrillType def);

    static loia::StrView to_xml(VibratoType v);
    static VibratoType from_xml(loia::StrView tag, VibratoType def);

    static loia::String text(ArticulationTextType v);
    static loia::StrView to_xml(ArticulationTextType v);
    static ArticulationTextType from_xml(loia::StrView tag, ArticulationTextType def);

    static loia::StrView to_xml(LyricsSyllabic v);
    static LyricsSyllabic from_xml(loia::StrView tag, LyricsSyllabic def);

    static loia::StrView to_xml(LyricsDashSystemStart v);
    static LyricsDashSystemStart from_xml(loia::StrView tag, LyricsDashSystemStart def);

    static loia::StrView to_xml(TiePlacement interval);
    static TiePlacement from_xml(loia::StrView str, TiePlacement def);

    static loia::StrView to_xml(TieDotsPlacement placement);
    static TieDotsPlacement from_xml(loia::StrView str, TieDotsPlacement def);

    static loia::StrView to_xml(VoiceAssignment voice_appl);
    static VoiceAssignment from_xml(loia::StrView str, VoiceAssignment def);

    static loia::StrView to_xml(AutoOnOff auto_on_off);
    static AutoOnOff from_xml(loia::StrView str, AutoOnOff def);

    static loia::StrView to_xml(CapoParams::TransposeMode auto_on_off);
    static CapoParams::TransposeMode from_xml(loia::StrView str, CapoParams::TransposeMode def);

    static loia::StrView to_xml(PartialSpannerDirection v);
    static PartialSpannerDirection from_xml(loia::StrView str, PartialSpannerDirection def);

    static loia::StrView to_xml(TimeSigPlacement time_sig_pos);
    static TimeSigPlacement from_xml(loia::StrView str, TimeSigPlacement def);

    static loia::StrView to_xml(TimeSigStyle time_sig_style);
    static TimeSigStyle from_xml(loia::StrView str, TimeSigStyle def);

    static loia::StrView to_xml(TimeSigVSMargin time_sig_vs_margin);
    static TimeSigVSMargin from_xml(loia::StrView str, TimeSigVSMargin def);

    static loia::StrView to_xml(NoteSpellingType note_spelling_type);
    static NoteSpellingType from_xml(loia::StrView str, NoteSpellingType def);

    static loia::StrView to_xml(ChordStylePreset chord_style_preset);
    static ChordStylePreset from_xml(loia::StrView str, ChordStylePreset def);

    static loia::StrView to_xml(TappingHand tapping_hand);
    static TappingHand from_xml(loia::StrView str, TappingHand def);

    static loia::StrView to_xml(LHTappingSymbol lh);
    static LHTappingSymbol from_xml(loia::StrView str, LHTappingSymbol def);

    static loia::StrView to_xml(RHTappingSymbol rh);
    static RHTappingSymbol from_xml(loia::StrView str, RHTappingSymbol def);

    static loia::StrView to_xml(ParenthesesMode pm);
    static ParenthesesMode from_xml(loia::StrView str, ParenthesesMode def);

    static loia::String translated_user_name(RepeatPlayCountPreset v);
    static loia::StrView to_xml(RepeatPlayCountPreset repeat_preset);
    static RepeatPlayCountPreset from_xml(loia::StrView str, RepeatPlayCountPreset def);

    static loia::StrView to_xml(AutoCustomHide auto_on_off);
    static AutoCustomHide from_xml(loia::StrView str, AutoCustomHide def);

    static loia::StrView to_xml(MeasureNumberPlacement v);
    static MeasureNumberPlacement from_xml(loia::StrView str, MeasureNumberPlacement def);

    static loia::StrView to_xml(InstrumentNamesAlign v);
    static InstrumentNamesAlign from_xml(loia::StrView str, InstrumentNamesAlign def);

    static loia::StrView to_xml(InstrumentNamesFormat v);
    static InstrumentNamesFormat from_xml(loia::StrView str, InstrumentNamesFormat def);
};
} // namespace mu::engraving

// --- src/engraving/dom/score.h ---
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

/**
 \file
 Definition of Score class.
*/

export namespace mu::engraving {
struct BarLine;
struct DummyParent;
struct FBox;
struct GuitarBend;
struct ScoreOrder;
enum class GuitarBendType : unsigned char;
struct StringTunings;
struct StringData;

struct Articulation;
struct Box;
struct Chord;
struct ChordRest;
struct Element;
struct Excerpt;
struct Harmony;
struct InstrumentTemplate;
struct KeyList;
struct KeySigEvent;
struct LayoutBoundaries;
struct Lyrics;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct Note;
struct Page;
struct Part;
struct RehearsalMark;
struct RepeatList;
struct RepeatSegmentInfo;
struct Rest;
struct Score;
struct EngravingFont;
struct Segment;
struct Slur;
struct Spanner;
struct Staff;
struct MStaff;
struct System;
struct TempoTimeline;
struct Text;
struct TimeSig;
struct TimeSigMap;
struct Tuplet;

struct Interval;

enum class BeatType : unsigned char;
enum class NoteType : unsigned char;
enum class SegmentType;
enum class OttavaType : unsigned char;
enum class Prefer : char;
enum class AccidentalType : unsigned char;
enum class SystemDividerType : unsigned char;

// A cache that follows the committed changes of a master score (the playback
// model). MasterScore calls it synchronously, in registration order, when a
// transaction commits or an undo/redo completes.

//   @P composer        string            composer of the score (read only)
//   @P duration        int               duration of score in seconds (read only)
//   @P excerpts        array[Excerpt]    the list of the excerpts (linked parts)
//   @P firstMeasure    Measure           the first measure of the score (read only)
//   @P firstMeasureMM  Measure           the first multi-measure rest measure of the score (read only)
//   @P harmonyCount    int               number of harmony items (read only)
//   @P hasHarmonies    bool              score has chord symbols (read only)
//   @P hasLyrics       bool              score has lyrics (read only)
//   @P keysig          int               key signature at the start of the score (read only)
//   @P lastMeasure     Measure           the last measure of the score (read only)
//   @P lastMeasureMM   Measure           the last multi-measure rest measure of the score (read only)
//   @P lastSegment     Segment           the last score segment (read-only)
//   @P lyricCount      int               number of lyric items (read only)
//   @P name            string            name of the score
//   @P nmeasures       int               number of measures (read only)
//   @P npages          int               number of pages (read only)
//   @P nstaves         int               number of staves (read only)
//   @P ntracks         int               number of tracks (staves * 4) (read only)
// not to be documented?
//   @P parts           array[Part]       the list of parts (read only)
//
//    a Score has always an associated MasterScore

struct ScoreSlotTable {
    struct Slot {
        Score *score = nullptr;
        loia::u32 generation = 1;
    };

    loia::Vec<Slot> slots;

    inline DomId register_score(Score *score) {
        for (loia::usize i = 0; i < slots.size(); ++i) {
            if (!slots[i].score && slots[i].generation < DomId::max_generation) {
                slots[i].score = score;
                return DomId::make(static_cast<loia::u32>(i + 1u), slots[i].generation, ElementType::SCORE);
            }
        }
        slots.push_back(Slot{score, 1u});
        return DomId::make(static_cast<loia::u32>(slots.size()), 1u, ElementType::SCORE);
    }

    inline void unregister_score(DomId id) noexcept {
        if (id.is_null() || id.is_layout_pool() || id.type() != ElementType::SCORE) return;
        const loia::u32 idx = id.index();
        if (idx >= slots.size()) return;
        Slot &slot = slots[idx];
        if (slot.generation != id.generation()) return;
        slot.score = nullptr;
        if (slot.generation < DomId::max_generation) ++slot.generation;
    }

    inline Score *get(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() || id.type() != ElementType::SCORE) return nullptr;
        const loia::u32 idx = id.index();
        if (idx >= slots.size()) return nullptr;
        const Slot &slot = slots[idx];
        return slot.score && slot.generation == id.generation() ? slot.score : nullptr;
    }
};

struct Score : EngravingObject {
private:
    // Declared first so score_slots_, dom_pool_, and link_pool_ outlive all DOM children and layout teardown.
    loia::Optional<loia::Box<ScoreSlotTable>> owned_score_slots_;
    ScoreSlotTable *score_slots_ = nullptr;
    loia::Optional<loia::Box<DomPoolStore>> owned_dom_pool_;
    DomPoolStore *dom_pool_ = nullptr;
    loia::Optional<loia::Box<LinkGroupPool>> owned_link_pool_;
    LinkGroupPool *link_pool_ = nullptr;
    // Borrowed from Document's output owner, or renderer-owned import scratch.
    rendering::score::LayoutDataStore *layout_data_store_ = nullptr;
    DomPoolStore *layout_dom_pool_ = nullptr;
    DECLARE_CLASSOF(ElementType::SCORE)

public:
    inline const EngravingServices &services() const { return services_; }

    inline EngravingConfiguration *configuration() const { return services_.configuration; }

    inline EngravingFontsProvider *engraving_fonts() const { return services_.engraving_fonts; }

    inline rendering::score::ScoreRenderer *renderer() const { return services_.renderer; }

    Score(const Score &) = delete;
    Score &operator=(const Score &) = delete;
    ~Score();
    Score *clone();

    inline bool is_master() const { return is_master_; }

    bool read_only() const;

    static void on_element_destruction(EngravingItem *se);
    // Whether the score has not started destructing: code that reaches a score
    // through a pointer it does not own checks this before touching it.
    static bool is_alive(const Score *score);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    inline DummyParent *dummy() const { return resolve(dummy_); }

    inline DomHandleRange<EngravingObject> owned_children() const noexcept {
        return DomHandleRange<EngravingObject>(this, owned_children_.as_span());
    }

    inline const loia::Vec<ObjectId> &owned_child_ids() const noexcept { return owned_children_; }

    inline bool no_staves() const { return staves_.empty(); }

    void insert_part(Part *, loia::usize target_part_idx);
    void append_part(Part *);
    void remove_part(Part *);
    void insert_staff(Staff *, staff_idx_t);
    void append_staff(Staff *);
    void cmd_remove_staff(staff_idx_t staff_idx);
    void remove_staff(Staff *);
    void add_measure(MeasureBase *, MeasureBase *);

    inline Excerpt *excerpt() { return excerpt_; }

    inline void set_excerpt(Excerpt *e) { excerpt_ = e; }

    void cmd_remove_part(Part *);

    void remove_chord_rest(ChordRest *cr, bool clear_segment);

    inline DomHandleRange<Staff> staves() const noexcept { return DomHandleRange<Staff>(this, staves_.as_span()); }

    inline const loia::Vec<StaffId> &staff_ids() const noexcept { return staves_; }

    inline loia::usize nstaves() const { return staves_.size(); }

    loia::usize visible_staves_count() const;
    bool all_staves_invisible() const;

    inline loia::usize ntracks() const { return staves_.size() * ::mu::engraving::voices; }

    staff_idx_t staff_idx(const Staff *) const;
    staff_idx_t staff_idx(const Part *) const;

    inline Staff *staff(loia::usize n) const { return (n < staves_.size()) ? resolve(staves_[n]) : nullptr; }

    Staff *staff_by_id(const muse::ID &staff_id) const;
    Part *part_by_id(const muse::ID &part_id) const;

    void clear_system_object_staves();
    void add_system_object_staff(Staff *staff, loia::usize position = muse::nidx);
    void remove_system_object_staff(Staff *staff);

    loia::Vec<Staff *> system_object_staves() const;

    inline const loia::Vec<StaffId> &system_object_staff_ids() const noexcept { return system_object_staves_; }

    const loia::Vec<Staff *> system_object_staves_with_top_staff() const;

    void add_element_linked(EngravingItem *element, bool add_to_linked_staves = true, bool ctrl_modifier = false,
                            EngravingItem *element_to_relink = nullptr);
    void add_cr(ChordRest *element, Measure *, const Fraction &tick);
    void remove_element_linked(EngravingItem *element, bool remove_linked = true);
    void change_spanner_elements(Spanner *spanner, EngravingItem *start_element, EngravingItem *end_element);
    void change_element(EngravingItem *old_element, EngravingItem *new_element);
    void change_chord_rest_len(ChordRest *cr, const TDuration &);
    void remove_part_tracked(Part *part, loia::usize part_idx = muse::nidx);
    void insert_part_tracked(Part *part, loia::usize target_part_index);
    void remove_staff_tracked(Staff *staff);
    void insert_staff_tracked(Staff *staff, staff_idx_t idx, bool create_rests = true);

    MutationSession *mutation_session() const;
    void remove_measures(Measure *, Measure *, bool preserve_ties = false, bool move_staff_type_changes = true);
    void change_measure_repeat_count(Measure *m, int count, staff_idx_t staff_idx);
    void insert_time_linked(const Fraction &tick, const Fraction &len);
    void change_style_val(Sid idx, const PropertyValue &v);

    void change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t input_staff, bool change_links_parents = true);

    void update_play_count_text(Measure *m);
    void change_bar_line_type(BarLine *bl, BarLineType bar_type, bool all_staves, bool replace = false);

    void update_instrument_change_transpositions(KeySigEvent &key, Staff *staff, const Fraction &tick);

    Note *set_grace_note(Chord *, int pitch, NoteType type, int len, loia::usize index = 0);
    Note *set_grace_note(Chord *, int pitch, NoteType type, const TDuration &duration, loia::usize index = 0);

    GuitarBend *add_guitar_bend(GuitarBendType type, Note *note, Note *end_note = nullptr);

    Segment *set_note_rest_at(Segment *, track_idx_t track, NoteVal nval, Fraction, DirectionV stem_direction = DirectionV::AUTO,
                              bool force_accidental = false, const loia::FlatSet<SymId> &articulation_ids = {}, bool rhythmic = false,
                              EngravingItem **last_entered = nullptr);
    Segment *set_note_rest(Segment *, track_idx_t track, NoteVal nval, Fraction, DirectionV stem_direction = DirectionV::AUTO,
                           bool force_accidental = false, const loia::FlatSet<SymId> &articulation_ids = {}, bool rhythmic = false);
    void change_c_rlen(ChordRest *cr, const TDuration &);
    void change_c_rlen(ChordRest *cr, const Fraction &, bool fill_with_rest = true);

    Fraction make_gap(Segment *, track_idx_t track, const Fraction &, Tuplet *, bool keep_chord = false, bool delete_annotations = true);

    Rest *add_rest(const Fraction &tick, track_idx_t track, TDuration, Tuplet *);
    Rest *add_rest(Segment *seg, track_idx_t track, TDuration d, Tuplet *);
    Chord *add_chord(const Fraction &tick, TDuration d, Chord *oc, bool gen_tie, Tuplet *tuplet);

    Tuplet *add_tuplet(ChordRest *destination_chord_rest, Fraction ratio, TupletNumberType number_type, TupletBracketType bracket_type);
    Tuplet *add_tuplet(ChordRest *destination_chord_rest, const Fraction &ratio, const TDuration &base_len, TupletNumberType number_type,
                       TupletBracketType bracket_type);
    bool can_add_tuplet(const ChordRest *chord_rest, const Fraction &ratio, const TDuration &base_len) const;

    ChordRest *add_clone(ChordRest *cr, const Fraction &tick, const TDuration &d);
    Rest *set_rest(const Fraction &tick, track_idx_t track, const Fraction &, bool use_dots, Tuplet *tuplet,
                   bool use_full_measure_rest = true);
    loia::Vec<Rest *> set_rests(const Fraction &tick, track_idx_t track, const Fraction &l, bool use_dots, Tuplet *tuplet,
                                bool use_full_measure_rest = true);

    // undo/redo ops
    void add_element(EngravingItem *);
    void add_element_tracked(EngravingItem *);
    void remove_element(EngravingItem *);
    void remove_element_tracked(EngravingItem *);

    Slur *add_slur(ChordRest *first_chord_rest, ChordRest *second_chord_rest, const Slur *slur_template);
    TextBase *add_text(TextStyleType type, EngravingItem *destination_element = nullptr);

    void delete_item(EngravingItem *);
    void delete_measures(MeasureBase *first_measure, MeasureBase *last_measure, bool preserve_ties = false);
    void restore_initial_key_sig_and_time_sig();
    void reconnect_slurs(MeasureBase *mb_start, MeasureBase *mb_last);

    void update();

    void set_update_all();
    void set_layout_all(staff_idx_t staff = muse::nidx, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e = nullptr);
    CmdState &cmd_state();
    const CmdState &cmd_state() const;
    void add_layout_flags(LayoutFlags);
    void set_instruments_changed(bool);

    inline DomHandleRange<Part> parts() const noexcept { return DomHandleRange<Part>(this, parts_.as_span()); }

    inline const loia::Vec<PartId> &part_ids() const noexcept { return parts_; }

    loia::usize visible_part_count() const;
    loia::Vec<Part *> visible_parts() const;
    loia::Vec<SharedPart *> shared_parts() const;
    bool has_shared_parts() const;

    using StaffAccepted = loia::Optional<loia::FnRef<bool(const Staff &)>>;
    loia::FlatSet<staff_idx_t> staff_idx_set_from_range(const track_idx_t track_from, const track_idx_t track_to,
                                                        StaffAccepted staff_accepted = loia::nullopt) const;

    void append_part(const InstrumentTemplate *);
    void sort_system_objects(loia::Vec<staff_idx_t> &dst);
    void sort_staves(loia::Vec<staff_idx_t> &dst);

    Measure *tick2measure(const Fraction &tick) const;
    Measure *tick2measure_mm(const Fraction &tick) const;
    MeasureBase *tick2measure_base(const Fraction &tick) const;
    Segment *tick2segment(const Fraction &tick, bool first, SegmentType st, bool use_m_mrest = false) const;

    Segment *find_rendered_segment(const Fraction &tick, bool first, SegmentType type, bool use_mmrest = false) const;

    Segment *find_rendered_right_segment(const Fraction &tick, bool use_mmrest = false, SegmentType type = SegmentType::CHORD_REST) const;

    Segment *tick2segment(const Fraction &tick) const;
    Segment *tick2segment(const Fraction &tick, bool first) const;
    Segment *tick2segment_mm(const Fraction &tick, bool first, SegmentType st) const;
    Segment *tick2segment_mm(const Fraction &tick) const;
    Segment *tick2segment_mm(const Fraction &tick, bool first) const;
    Segment *tick2left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST) const;

    Segment *find_rendered_left_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType type = SegmentType::CHORD_REST) const;

    Segment *tick2right_segment(const Fraction &tick, bool use_m_mrest = false, SegmentType seg_type = SegmentType::CHORD_REST) const;

    inline Segment *tick2left_segment_mm(const Fraction &tick) { return tick2left_segment(tick, /* useMMRest */ true); }

    void update_ticks_and_time_sig_map(bool sync_mm_rests = true);

    inline void update_ticks_and_time_sig_map_later() { need_update_ticks_and_time_sig_map_ = true; }

    inline bool need_update_ticks_and_time_sig_map() const { return need_update_ticks_and_time_sig_map_; }

    MeasureBase *get_next_prev_section_break(MeasureBase *, bool) const;
    EngravingItem *get_score_element_of_measure_base(MeasureBase *) const;

    inline int file_division(int t) const {
        return static_cast<int>((static_cast<loia::i64>(t) * Constants::division + file_division_ / 2) / file_division_);
    }

    inline void set_file_division(int t) { file_division_ = t; }

    bool dirty() const;

    inline bool saved_capture() const { return saved_capture_; }

    inline void set_saved_capture(bool v) { saved_capture_ = v; }

    inline bool has_corrupted_measures() const { return corrupted_; }

    inline void set_has_corrupted_measures(bool val) { corrupted_ = val; }

    bool is_open() const;
    void set_is_open(bool open);

    inline ChordList *chord_list() { return &chord_list_; }

    inline const ChordList *chord_list() const { return &chord_list_; }

    void check_chord_list();

    inline MStyle &style() { return style_; }

    inline const MStyle &style() const { return style_; }

    inline PageSizeGetAccessor page_size() const { return PageSizeGetAccessor(style_); }

    inline PageSizeSetAccessor page_size() { return PageSizeSetAccessor(style_); }

    void reset_style_value(Sid style_to_reset);

    void set_style(const MStyle &s, const bool overlap = false);

    // These position are in ticks and not uticks
    inline Fraction loop_in_tick() const { return loop_boundary_tick(LoopBoundaryType::LOOP_IN); }

    inline Fraction loop_out_tick() const { return loop_boundary_tick(LoopBoundaryType::LOOP_OUT); }

    inline void set_loop_in_tick(const Fraction &tick) { set_loop_boundary_tick(LoopBoundaryType::LOOP_IN, tick); }

    inline void set_loop_out_tick(const Fraction &tick) { set_loop_boundary_tick(LoopBoundaryType::LOOP_OUT, tick); }

    Fraction loop_boundary_tick(LoopBoundaryType type) const;
    void set_loop_boundary_tick(LoopBoundaryType type, Fraction tick);

    void spatium_changed(double old_value, double new_value);
    void style_changed_impl();

    BeatType tick2beat_type(const Fraction &tick) const;

    inline int msc_version() const { return msc_version_; }

    inline void set_msc_version(int v) { msc_version_ = v; }

    void add_lyrics(const Fraction &tick, staff_idx_t staff_idx, const loia::String &);

    void update_swing();

    void update_capo(bool ignore_notation_update = false);
    void update_channel();

    void cmd_concert_pitch_changed(bool);

    TimeSigMap *sigmap() const;

    BeatsPerSecond tempo(const Fraction &tick) const;
    BeatsPerSecond multiplied_tempo(const Fraction &tick) const;
    BeatsPerSecond multiplied_tempo_at_utick(int utick) const;

    Text *get_text(TextStyleType subtype) const;

    ScoreOrder score_order() const;
    void set_score_order(ScoreOrder order);
    void update_braces_and_barlines(Part *part, loia::usize index);
    void set_brackets_and_barlines();
    void remap_brackets_and_barlines();

    void cmd_delete_tuplet(Tuplet *, bool replace_with_rest);

    void adjust_key_sigs(track_idx_t sidx, track_idx_t eidx, KeyList km);
    KeyList key_list() const;

    /// To be used together with setExpandRepeats.
    /// For bigger operations, where suboperations might also use it,
    /// where those need to have the same value for expandRepeats.
    const RepeatList &repeat_list() const;
    /// For small, one-step operations, where you need to get the relevant repeatList just once
    const RepeatList &repeat_list(bool expand_repeats) const;
    /// Read-only snapshot, safe to call mid-edit (e.g. before a structural change invalidates the current repeatList)
    loia::Vec<RepeatSegmentInfo> repeat_segment_info_list(bool expand_repeats) const;
    /// Always the repeat-expanded list, regardless of the current playback setting
    const RepeatList &expanded_repeat_list() const;

    void invalidate_repeat_list();

    double utick2utime(int tick) const;
    int utime2utick(double utime) const;

    const TempoTimeline &tempo_timeline() const;
    const TempoTimeline &tempo_timeline(bool expand_repeats) const;
    void set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline);

    inline loia::usize npages() const { return pages().size(); }

    inline page_idx_t page_idx(const Page *page) const { return muse::index_of(pages(), page); }

    const loia::Vec<Page *> &pages() const;

    loia::Vec<Page *> &pages();

    const loia::Vec<System *> &systems() const;

    loia::Vec<System *> &systems();

    inline MeasureBaseList *measures() { return &measures_; }

    inline const MeasureBaseList *measures() const { return &measures_; }

    bool check_has_measures() const;

    inline MeasureBase *first() const noexcept { return measures_.first(); }

    MeasureBase *first_mm() const;

    inline MeasureBase *last() const noexcept { return measures_.last(); }

    Measure *first_measure() const;
    Measure *first_measure_mm() const;
    Measure *last_measure() const;
    Measure *last_measure_mm() const;
    MeasureBase *measure(int idx) const;
    Measure *cr_measure(int idx) const;

    Fraction end_tick() const;

    Segment *first_segment(SegmentType s) const;
    Segment *first_segment_mm(SegmentType s) const;
    Segment *last_segment() const;
    Segment *last_segment_mm() const;

    void connect_ties(bool silent = false);
    void remove_stale_tie_jump_points(bool undo = true);

    inline int file_division() const { return file_division_; } ///< division of current loading *.msc file

    void split_staff(staff_idx_t staff_idx, int split_point);
    void expand_voice(Segment *s, track_idx_t track);

    void cmd_create_tuplet(ChordRest *, Tuplet *);

    bool auto_layout_enabled() const;

    // Persistent geometry state: CmdState is reset after each mutation session.
    struct LayoutState {
        bool dirty = true;
        Fraction start{0, 1};
        Fraction end{-1, 1};
        loia::u64 whole_count = 0;
        loia::u64 range_count = 0;
        loia::u64 font_generation = 0;
        loia::u64 revision = 0;
        Fraction last_start{0, 1};
        Fraction last_end{-1, 1};
    };

    // Geometry consumers use this map after ensure_layout(); semantic readers
    // always keep the original source item. Copies are owned by display measures.
    void register_layout_copy(const EngravingItem &source, EngravingItem &display);
    const EngravingItem *layout_copy(const EngravingItem &source) const;
    void clear_layout_copies(const Measure &display);

    LayoutState layout_state;

    inline rendering::score::LayoutDataStore *layout_data_store() const { return layout_data_store_; }

    void bind_layout_data_store(rendering::score::LayoutDataStore *store);

    inline DomPoolStore *dom_pool() const noexcept { return dom_pool_; }

    inline DomPoolStore *layout_dom_pool() const noexcept { return layout_dom_pool_; }

    Score *resolve_score_slot(DomId id) const noexcept;

    template <typename T>
    T *resolve(DomHandle<T> h) const noexcept {
        return resolve_dom_handle(this, h);
    }

    inline EngravingObject *resolve_object(DomId id) const noexcept {
        if (id.is_null()) [[unlikely]] {
            return nullptr;
        }
        return resolve_dom_object(this, id);
    }

    inline LinkGroupPool *link_pool() const noexcept { return link_pool_; }

    NormalizeState normalize_state;
    // Installed on the master by Document; excerpts resolve through their master.
    loia::Optional<loia::Box<LayoutBoundaries>> layout_boundaries;
    void invalidate_layout(const Fraction &start, const Fraction &end);
    void invalidate_layouts(const Fraction &start, const Fraction &end);
    void ensure_layout();
    void layout_if_dirty();
    void do_layout();
    void do_layout_range(const Fraction &st, const Fraction &et);

    inline SynthesizerState &synthesizer_state() { return synthesizer_state_; }

    void set_synthesizer_state(const SynthesizerState &s);

    inline MasterScore *master_score() const { return master_score_; }

    inline void set_master_score(MasterScore *s) { master_score_ = s; }

    inline const loia::BTreeMap<loia::String, loia::String> &meta_tags() const { return *meta_tags_; }

    inline loia::BTreeMap<loia::String, loia::String> &meta_tags() {
        if (meta_tags_.use_count() > 1) {
            meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>(*meta_tags_);
        }
        return *meta_tags_;
    }

    inline void set_meta_tags(const loia::BTreeMap<loia::String, loia::String> &t) {
        meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>(t);
    }

    inline loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags_arc() const noexcept { return meta_tags_; }

    inline void restore_meta_tags_arc(loia::Arc<loia::BTreeMap<loia::String, loia::String>> arc) noexcept { meta_tags_ = loia::move(arc); }

    loia::String meta_tag(const loia::String &tag) const;
    void set_meta_tag(const loia::String &tag, const loia::String &val);

    inline int page_number_offset() const { return page_number_offset_; }

    inline void set_page_number_offset(int v) { page_number_offset_ = v; }

    inline const loia::String &mscore_version() const { return mscore_version_; }

    inline int mscore_revision() const { return mscore_revision_; }

    inline void set_mscore_version(const loia::String &val) { mscore_version_ = val; }

    inline void set_mscore_revision(int val) { mscore_revision_ = val; }

    //! NOTE Layout
    inline const LayoutOptions &layout_options() const { return layout_options_; }

    inline void set_layout_mode(LayoutMode lm) {
        if (layout_options_.mode == lm) return;
        layout_options_.mode = lm;
        invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }

    inline void set_show_v_box(bool v) {
        if (layout_options_.is_show_v_box == v) return;
        layout_options_.is_show_v_box = v;
        invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    }

    inline double note_head_width() const { return layout_options_.note_head_width; }

    inline void set_note_head_width(double n) { layout_options_.note_head_width = n; }

    // temporary methods
    inline bool is_layout_mode(LayoutMode lm) const { return layout_options_.is_mode(lm); }

    inline LayoutMode layout_mode() const { return layout_options_.mode; }

    inline bool line_mode() const { return layout_options_.is_mode(LayoutMode::LINE); }

    inline bool linear_mode() const { return false; }

    // ----

    struct InsertMeasureOptions {
        inline InsertMeasureOptions() {}

        bool create_measure_rests = false;
        bool move_signatures_clef = true;
        bool clone_box_to_all_parts = true;
        bool move_staff_type_changes = true;
        bool ignore_bar_lines = false;
    };

    MeasureBase *insert_measure(ElementType type, MeasureBase *before_measure = nullptr,
                                const InsertMeasureOptions &options = InsertMeasureOptions());
    MeasureBase *insert_box(ElementType type, MeasureBase *before_measure = nullptr,
                            const InsertMeasureOptions &options = InsertMeasureOptions());
    MeasureBase *insert_box(MeasureBase *box, MeasureBase *before_measure = nullptr,
                            const InsertMeasureOptions &options = InsertMeasureOptions());

    loia::Vec<Score *> score_list();

    void append_measures(int num_measures);

    inline SpannerMap::MapView spanner() const noexcept { return spanner_.map(); }

    inline SpannerMap &spanner_map() { return spanner_; }

    inline const SpannerMap &spanner_map() const { return spanner_; }

    loia::Vec<Spanner *> spanner_list() const; // Return all spanners as a vector for Plugin API
    bool is_spanner_start_end(const Fraction &tick, track_idx_t track) const;
    void remove_spanner(Spanner *);
    void add_spanner(Spanner *, bool compute_start_end = true);
    void check_spanner(const Fraction &start_tick, const Fraction &last_tick, bool remove_orphans = true);

    loia::Vec<Spanner *> unmanaged_spanners() const;

    inline const loia::Vec<SpannerId> &unmanaged_spanner_ids() const noexcept { return unmanaged_spanner_; }

    void add_unmanaged_spanner(Spanner *);
    void remove_unmanaged_spanner(Spanner *);

    ChordRest *find_cr(Fraction tick, track_idx_t track) const;
    ChordRest *find_chord_rest_ending_before_tick_in_staff(const Fraction &tick, staff_idx_t staff_idx) const;
    ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, voice_idx_t voice) const;
    ChordRest *find_chord_rest_ending_before_tick_in_track(const Fraction &tick, track_idx_t track_idx) const;
    void insert_time(const Fraction &tick_pos, const Fraction &tick_len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    inline EngravingFont *engraving_font() const { return engraving_font_; }

    inline void set_engraving_font(EngravingFont *f) { engraving_font_ = f; }

    loia::Vec<staff_idx_t> unique_staves() const;

    loia::usize nmeasures() const;

    bool has_harmonies() const;
    int harmony_count() const;

    bool has_lyrics() const;
    int lyric_count() const;
    loia::Vec<Lyrics *> lyrics() const;
    loia::String extract_lyrics() const;

    int keysig() const;
    int duration() const;
    int duration_without_repeats() const;

    Measure *first_trailing_measure(ChordRest **cr = nullptr);

    EngravingResult<void> sanity_check_local();

    bool check_keys();

    void switch_to_page_mode();

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    /// For MasterScores: returns the filename without extension
    /// For Scores: returns the excerpt name
    loia::String name() const;

    void for_all_lyrics(loia::FnRef<void(Lyrics *)> f);

    void update_padding_tables();

    const PaddingTables &padding_tables() const;

    inline bool is_layout_allocation_active() const noexcept { return layout_alloc_depth_ > 0; }

    inline void begin_layout_allocation() noexcept { ++layout_alloc_depth_; }

    inline void end_layout_allocation() noexcept {
        LOIA_DEBUG_ASSERT(layout_alloc_depth_ > 0);
        --layout_alloc_depth_;
    }

    inline const RangeLocks *system_locks() const { return &system_locks_; }

    void add_system_lock(const RangeLock &lock);
    void remove_system_lock(const RangeLock &lock);

    inline void clear_system_locks() { system_locks_.clear(); }

    inline const RangeLocks *page_locks() const { return &page_locks_; }

    void add_page_lock(const RangeLock &lock);
    void remove_page_lock(const RangeLock &lock);

    void rebuild_fret_box();

    inline const auto &system_dividers() const { return system_dividers_; }

    const SystemDivider *system_divider(loia::usize system_idx, SystemDividerType type) const;
    void add_system_divider(loia::usize system_idx, OwnedPtr<SystemDivider> divider);

    AutomationDataConstPtr automation_data() const;

    friend struct Chord;

    BracketType bracket_type(staff_idx_t staff_idx, loia::usize idx) const;
    loia::usize bracket_span(staff_idx_t staff_idx, loia::usize idx) const;
    DomHandleRange<BracketItem> brackets(staff_idx_t staff_idx) const;
    loia::Vec<BracketItemId> &mut_bracket_ids(staff_idx_t staff_idx);
    loia::usize bracket_levels(staff_idx_t staff_idx) const;

protected:
    void on_time_inserted(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    friend struct MasterScore;
    explicit Score(const EngravingServices &services, bool is_master = false, MasterScore *master = nullptr);
    Score(MasterScore *, bool force_part_style = true);
    Score(MasterScore *, const MStyle &);

    int file_division_ = 0; // division of current loading *.msc file
    SynthesizerState synthesizer_state_;

private:

    friend struct CheckpointAccess;
    friend struct rw::Reader;
    friend struct write::Writer;

    ChordRest *find_chord_rest_ending_before_tick_in_staff_and_voice(const Fraction &tick, staff_idx_t staff_idx, bool force_voice,
                                                                     voice_idx_t voice) const;

    void check_score();

    loia::Vec<Fraction> split_gap_to_measure_boundaries(ChordRest *, Fraction);

    void rebuild_time_sig_map(Measure *m);

    void remove_stale_tie_jump_point(Tie *tie, bool undo = true);
    void reset_partial_slur(Slur *slur, bool undo);

    void delete_slurs_from_range(const Fraction &t1, const Fraction &t2, track_idx_t track_start, track_idx_t track_end);

    muse::ID new_staff_id() const;
    muse::ID new_part_id() const;

    void assign_id_if_need(Staff &staff) const;
    void assign_id_if_need(Part &part) const;

    void update_staves_number_for_systems();

    FBox *find_fret_box() const;

    const EngravingServices &services_;
    const bool is_master_ = false;
    MasterScore *master_score_ = nullptr;
    Excerpt *excerpt_ = nullptr;

    loia::String mscore_version_;
    int mscore_revision_ = 0;

    EngravingFont *engraving_font_ = nullptr;

    int page_number_offset_ = 0; // Offset for page numbers.

    MeasureBaseList measures_{this}; // here are the notes
    loia::Vec<PartId> parts_;
    loia::Vec<StaffId> staves_;
    loia::Vec<StaffId> system_object_staves_;
    RangeLocks system_locks_{this};

    RangeLocks page_locks_{this};

    SpannerMap spanner_{this};
    loia::Vec<SpannerId> unmanaged_spanner_;

    loia::Vec<loia::Vec<BracketItemId>> brackets_;

    //
    // objects generated by layout:
    //

    // Authored entries never participate in layout; systems own generated clones.
    loia::BTreeMap<loia::usize, loia::Array<SystemDividerId, 2>> system_dividers_;

    MStyle style_;
    ChordList chord_list_;

    bool show_invisible_ = true;
    bool show_unprintable_ = true;
    bool show_frames_ = true;
    bool show_pageborders_ = false;
    bool show_sound_flags_ = true;
    bool mark_irregular_measures_ = true;
    bool saved_capture_ = false; // True if we saved an image capture
    bool corrupted_ = false;
    bool need_update_ticks_and_time_sig_map_ = false;

    loia::Optional<loia::Box<ScoreOrder>> score_order_;
    int msc_version_ = Constants::msc_version; // version of current loading *.msc file

    bool is_open_ = false;

    loia::Arc<loia::BTreeMap<loia::String, loia::String>> meta_tags_ = loia::make_arc<loia::BTreeMap<loia::String, loia::String>>();

    friend struct EngravingObject;
    void add_owned_child(EngravingObject *o);
    void remove_owned_child(ObjectId id);

    DummyParentId dummy_{};
    loia::Vec<ObjectId> owned_children_;
    LayoutOptions layout_options_;

    loia::Optional<loia::Box<PaddingTables>> padding_tables_;
    double minimum_padding_unit_ = 0.0;
    loia::u32 layout_alloc_depth_ = 0;
};

struct ScopedLayoutAllocation {
    Score *score = nullptr;

    inline explicit ScopedLayoutAllocation(Score *sc) noexcept : score(sc) {
        if (score) score->begin_layout_allocation();
    }

    inline explicit ScopedLayoutAllocation(Score &sc) noexcept : score(&sc) { score->begin_layout_allocation(); }

    inline ~ScopedLayoutAllocation() noexcept {
        if (score) score->end_layout_allocation();
    }

    ScopedLayoutAllocation(const ScopedLayoutAllocation &) = delete;
    ScopedLayoutAllocation &operator=(const ScopedLayoutAllocation &) = delete;
};

inline Score *to_score(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_score());
    return static_cast<Score *>(e);
}

inline const Score *to_score(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_score());
    return static_cast<const Score *>(e);
}

struct ScoreLoad {
private:
    static int loading_;

public:
    inline ScoreLoad() { ++loading_; }

    inline ~ScoreLoad() { --loading_; }

    static inline bool loading() { return loading_ > 0; }
};

DECLARE_OPERATORS_FOR_FLAGS(LayoutFlags)
} // namespace mu::engraving

// --- src/engraving/dom/anchors.h ---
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

export namespace mu::engraving {
struct Factory;
struct FiguredBass;

struct EditTimeTickAnchors {

    static TimeTickAnchor *create_time_tick_anchor(Measure *measure, Fraction rel_tick, staff_idx_t staff_idx, bool use_mm_rests = true,
                                                   bool layout_output = false);
    static void update_layout(Measure *measure);
};

struct MoveElementAnchors {
    static void move_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff);
    static void check_measure_boundaries_and_move_if_need(EngravingItem *element);

private:

    static void do_move_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff);
    static void do_move_segment(FiguredBass *element, Segment *new_seg, Fraction tick_diff);
    static void do_move_harmony_or_fret_diagram_segment(EngravingItem *element, Segment *new_seg, Fraction tick_diff);

    static void move_snapped_items(EngravingItem *element, Segment *new_seg, Fraction tick_diff);
};

struct TimeTickAnchor : EngravingItem {
    DECLARE_CLASSOF(ElementType::TIME_TICK_ANCHOR)

private:
    TimeTickAnchor(DummyParentOr<Segment> parent);
    friend struct Factory;

public:
    inline Segment *segment() const { return to_segment(ownership_parent_item()); }

    struct LayoutData : public EngravingItem::LayoutData {
        inline bool darker() const { return darker_; }

        inline void set_darker(bool v) { darker_ = v; }

    private:
        bool darker_ = false;
    };
    DECLARE_LAYOUTDATA_METHODS(TimeTickAnchor)
};

inline TimeTickAnchor *to_time_tick_anchor(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_time_tick_anchor());
    return static_cast<TimeTickAnchor *>(e);
}

inline const TimeTickAnchor *to_time_tick_anchor(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_time_tick_anchor());
    return static_cast<const TimeTickAnchor *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/harmony.h ---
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

export namespace mu::engraving {
struct ChordDescription;
struct FretDiagram;
struct ParsedChord;
struct Score;

enum class HarmonyType : unsigned char { STANDARD, ROMAN, NASHVILLE };

enum class HarmonyRenderItemType : unsigned char { TEXT, PAREN };

struct HarmonyRenderItemCommon {
    HarmonyRenderItemCommon() noexcept = default;

    inline HarmonyRenderItemCommon(bool align, double input_x, double input_y) noexcept : h_align_(align), pos_(input_x, input_y) {}

    inline PointF pos() const noexcept { return pos_ + offset_; }

    inline double x() const noexcept { return pos_.x(); }

    inline double y() const noexcept { return pos_.y(); }

    inline void movex(double v) noexcept { pos_.rx() += v; }

    inline void movey(double v) noexcept { pos_.ry() += v; }

    inline void setx(double v) noexcept { pos_.rx() = v; }

    inline void sety(double v) noexcept { pos_.ry() = v; }

    inline void set_offset(const PointF &p) noexcept { offset_ = p; }

    inline bool align() const noexcept { return h_align_; }

private:
    bool h_align_ = true;
    PointF offset_; // Offset for placing within the TextBase.
    PointF pos_;    // Position of segments relative to Harmony position
};

struct ChordSymbolParen : HarmonyRenderItemCommon {
    inline ChordSymbolParen(DirectionH dir, bool h_align, double input_x, double input_y) noexcept
        : HarmonyRenderItemCommon(h_align, input_x, input_y) {
        paren.direction = dir;
        paren.generated = true;
    }

    ChordSymbolParen(const ChordSymbolParen &) = default;
    ChordSymbolParen &operator=(const ChordSymbolParen &) = default;
    ChordSymbolParen(ChordSymbolParen &&) noexcept = default;
    ChordSymbolParen &operator=(ChordSymbolParen &&) noexcept = default;
    ~ChordSymbolParen() noexcept = default;

    inline RectF bounding_rect() const { return paren.bbox(); }

    inline RectF tight_bounding_rect() const { return paren.bbox(); }

    double top = loia::max_value<double>();
    double bottom = -loia::max_value<double>();
    double closing_paren_pos = -loia::max_value<double>();

    ParenthesisData paren;

    inline double height() const { return paren.bbox().height(); }

    inline double left_padding() const noexcept { return paren.direction == DirectionH::LEFT ? outer_padding : inner_padding; }

    inline double right_padding() const noexcept { return paren.direction == DirectionH::LEFT ? inner_padding : outer_padding; }

    inline HarmonyRenderItemType type() const noexcept { return HarmonyRenderItemType::PAREN; }

private:
    static constexpr double inner_padding = 0.05;
    static constexpr double outer_padding = 0.1;
};

struct TextSegment : HarmonyRenderItemCommon {
    double width() const;
    double cap_height() const;
    RectF bounding_rect() const;
    RectF tight_bounding_rect() const;

    inline void set_text(const loia::String &t) { text_ = t; }

    inline const loia::String &text() const noexcept { return text_; }

    inline const muse::draw::Font &font() const noexcept { return font_; }

    void set_font(const muse::draw::Font &f);

    inline double left_padding() const noexcept { return 0.0; }

    inline double right_padding() const noexcept { return 0.0; }

    inline double height() const { return tight_bounding_rect().height(); }

    inline HarmonyRenderItemType type() const noexcept { return HarmonyRenderItemType::TEXT; }

    inline TextSegment(const loia::String &s, const muse::draw::Font &f, double input_x, double input_y, bool align)
        : HarmonyRenderItemCommon(align, input_x, input_y) {
        set_text(s);
        set_font(f);
    }

private:
    muse::draw::Font font_;
    loia::String text_;
};

struct HarmonyRenderItem {
    using trivially_relocatable_self = HarmonyRenderItem;
    using Payload = loia::Variant<TextSegment, ChordSymbolParen>;

    inline HarmonyRenderItem(TextSegment seg) noexcept : payload_(loia::move(seg)) {}

    inline HarmonyRenderItem(ChordSymbolParen paren) noexcept : payload_(loia::move(paren)) {}

    HarmonyRenderItem(const HarmonyRenderItem &) = delete;
    HarmonyRenderItem &operator=(const HarmonyRenderItem &) = delete;
    HarmonyRenderItem(HarmonyRenderItem &&) noexcept = default;
    HarmonyRenderItem &operator=(HarmonyRenderItem &&) noexcept = default;
    ~HarmonyRenderItem() noexcept = default;

    inline PointF pos() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.pos(); }, payload_);
    }

    inline double x() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.x(); }, payload_);
    }

    inline double y() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.y(); }, payload_);
    }

    inline void movex(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.movex(v); }, payload_);
    }

    inline void movey(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.movey(v); }, payload_);
    }

    inline void setx(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.setx(v); }, payload_);
    }

    inline void sety(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.sety(v); }, payload_);
    }

    inline void set_offset(const PointF &p) noexcept {
        loia::visit([&p](auto &item) noexcept { item.set_offset(p); }, payload_);
    }

    inline bool align() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.align(); }, payload_);
    }

    inline double height() const {
        return loia::visit([](const auto &item) { return item.height(); }, payload_);
    }

    inline RectF bounding_rect() const {
        return loia::visit([](const auto &item) { return item.bounding_rect(); }, payload_);
    }

    inline RectF tight_bounding_rect() const {
        return loia::visit([](const auto &item) { return item.tight_bounding_rect(); }, payload_);
    }

    inline double left_padding() const {
        return loia::visit([](const auto &item) { return item.left_padding(); }, payload_);
    }

    inline double right_padding() const {
        return loia::visit([](const auto &item) { return item.right_padding(); }, payload_);
    }

    inline HarmonyRenderItemType type() const noexcept { return static_cast<HarmonyRenderItemType>(payload_.index()); }

    inline TextSegment *as_text() noexcept { return loia::get_if<TextSegment>(&payload_); }

    inline const TextSegment *as_text() const noexcept { return loia::get_if<TextSegment>(&payload_); }

    inline ChordSymbolParen *as_paren() noexcept { return loia::get_if<ChordSymbolParen>(&payload_); }

    inline const ChordSymbolParen *as_paren() const noexcept { return loia::get_if<ChordSymbolParen>(&payload_); }

    inline Payload &payload() noexcept { return payload_; }

    inline const Payload &payload() const noexcept { return payload_; }

private:
    Payload payload_;
};

struct HarmonyRenderItems {
    using trivially_relocatable_self = HarmonyRenderItems;

    HarmonyRenderItems() noexcept = default;
    HarmonyRenderItems(const HarmonyRenderItems &) = delete;
    HarmonyRenderItems &operator=(const HarmonyRenderItems &) = delete;
    HarmonyRenderItems(HarmonyRenderItems &&) noexcept = default;
    HarmonyRenderItems &operator=(HarmonyRenderItems &&) noexcept = default;
    ~HarmonyRenderItems() noexcept = default;

    inline const loia::Vec<HarmonyRenderItem> &value() const noexcept { return items_; }

    inline loia::Vec<HarmonyRenderItem> &mut_value() noexcept { return items_; }

    inline const loia::Vec<HarmonyRenderItem> &operator()() const noexcept { return items_; }

    inline bool empty() const noexcept { return items_.empty(); }

    inline loia::usize size() const noexcept { return items_.size(); }

    inline HarmonyRenderItem &front() noexcept { return items_.front(); }

    inline const HarmonyRenderItem &front() const noexcept { return items_.front(); }

    inline HarmonyRenderItem &back() noexcept { return items_.back(); }

    inline const HarmonyRenderItem &back() const noexcept { return items_.back(); }

    inline HarmonyRenderItem &operator[](loia::usize i) noexcept { return items_[i]; }

    inline const HarmonyRenderItem &operator[](loia::usize i) const noexcept { return items_[i]; }

    inline auto begin() noexcept { return items_.begin(); }

    inline auto end() noexcept { return items_.end(); }

    inline auto begin() const noexcept { return items_.begin(); }

    inline auto end() const noexcept { return items_.end(); }

    void clear() noexcept;
    void push(HarmonyRenderItem item);
    void append(HarmonyRenderItems &&source);

private:
    loia::Vec<HarmonyRenderItem> items_;
};

struct HDegree;

//---------------------------------------------------------
//   @@ HarmonyInfo
//      Contains all identifying information for a chord. The Harmony DOM class can have many of these
//      as polychords
//
//   @P bassTpc_       int             bass note as "tonal pitch class"
//   @P rootTpc_       int             root note as "tonal pitch class"
//   @P id_            int             harmony identifier
//   @P textName_      String          plaintext representation of chord
//   @P parsedChord_   ParsedChord*    parsed representation of the plaintext chord
//---------------------------------------------------------

struct HarmonyInfo {
    inline HarmonyInfo(int id, int root_tpc, int bass_tpc, loia::String text_name, ParsedChord *pc, Score *score)
        : id_(id), root_tpc_(root_tpc), bass_tpc_(bass_tpc), text_name_(text_name), parsed_chord_(pc), score_(score) {}

    inline HarmonyInfo(Score *score) : score_(score) {}

    HarmonyInfo(const HarmonyInfo &h);
    ~HarmonyInfo();

    inline int id() const { return id_; }

    inline void set_id(int v) { id_ = v; }

    inline int root_tpc() const { return root_tpc_; }

    inline void set_root_tpc(int v) { root_tpc_ = v; }

    inline int bass_tpc() const { return bass_tpc_; }

    inline void set_bass_tpc(int v) { bass_tpc_ = v; }

    inline loia::String text_name() const { return text_name_; }

    inline void set_text_name(const loia::String &v) { text_name_ = v; }

    inline ChordList *chord_list() const { return score_ ? score_->chord_list() : nullptr; }

    const ChordDescription *descr() const;
    const ChordDescription *descr(const loia::String &, const ParsedChord *pc = 0) const;
    const ChordDescription *get_description();
    const ChordDescription *get_description(const loia::String &, const ParsedChord *pc = 0);
    const ChordDescription *generate_description();

    inline void set_parsed_chord(ParsedChord *v) { parsed_chord_ = v; }

    inline ParsedChord *parsed_chord() const { return parsed_chord_; }

    ParsedChord *get_parsed_chord();

    bool has_modifiers() const;

private:
    int id_ = -1;                     // >0 = id of matched chord from chord list, if applicable
                                      // -1 = invalid chord
                                      // <-10000 = private id of generated chord or matched chord with no id
    int root_tpc_ = Tpc::TPC_INVALID; // root note for chord
    int bass_tpc_ = Tpc::TPC_INVALID; // bass note or chord bass; used for "slash" chords
                                      // or notation of bass note in chord

    loia::String text_name_;              // name recognized from chord list, read from score file, or constructed from imported source
                                          // Also stores the whole RNA string to be rendered
    ParsedChord *parsed_chord_ = nullptr; // parsed form of chord
    Score *score_ = nullptr;
};

//---------------------------------------------------------
//   @@ Harmony
//      This DOM class represents the chord symbol in the score. It contains the necessary information to
//      layout standard chords and polychords
//---------------------------------------------------------

struct Harmony final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::HARMONY)

public:
    Harmony(EngravingObject *parent = 0); // Segment or FretDiagram
    Harmony(const Harmony &);
    ~Harmony();

    inline void clear_dom_links_for_rollback() noexcept {
        realized_harmony_.set_harmony(nullptr);
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline void rebind_realized_harmony_after_restore() noexcept { realized_harmony_.set_harmony(this); }

    int id() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED

    inline bool play() const { return play_; }

    inline void set_bass_case(NoteCaseType c) { bass_case_ = c; }

    inline NoteCaseType bass_case() const { return bass_case_; }

    inline void set_root_case(NoteCaseType c) { root_case_ = c; }

    inline NoteCaseType root_case() const { return root_case_; }

    Segment *get_parent_seg() const;
    FretDiagram *get_parent_fret_diagram() const;
    Harmony *find_next() const;
    Harmony *find_prev() const;
    Fraction ticks_till_next(int utick, bool stop_at_measure_end = false) const;

    RealizedHarmony &realized_harmony();
    const RealizedHarmony &get_realized_harmony() const;

    bool is_playable_impl() const;

    bool is_realizable() const;
    bool is_in_fret_box() const;

    int bass_tpc() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED
    int root_tpc() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED
    void add_degree(const HDegree &d);
    const loia::Vec<HDegree> &degree_list() const;

    inline HarmonyType harmony_type() const { return harmony_type_; }

    void set_harmony_type(HarmonyType val);

    const ParsedChord *parsed_form() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED

    void after_read();
    void render();

    inline bool is_polychord() const { return chords_.size() > 1; }

    inline const loia::Vec<HarmonyInfo *> chords() const { return chords_; }

    inline void add_chord(HarmonyInfo *info) { chords_.push_back(info); }

    bool has_modifiers() const;

    struct DisplayAction {
        enum class Kind { TEXT, SET, COMMAND, RESET, NOMINAL_ADJUST, PAREN };
        Kind kind = Kind::TEXT;
        RenderAction command;
        loia::String text;
        int font_idx = 0;
        double scale = 1.0;
        bool literal = false;
    };

    // Retain positioning commands for layout while deriving all text from source.
    loia::String display_name(loia::Vec<loia::Vec<DisplayAction>> *chords = nullptr) const;
    loia::String display_text() const;
    loia::String harmony_name() const;

    double base_line_impl() const;
    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);
    void set_harmony(const loia::String &s);

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    double mag_impl() const;

    inline double bass_scale() const { return bass_scale_; }

    inline void set_bass_scale(double v) { bass_scale_ = v; }

    void set_color_impl(const Color &color);

    inline bool do_not_stack_modifiers() const { return do_not_stack_modifiers_; }

    NoteCaseType root_render_case(HarmonyInfo *info) const;
    NoteCaseType bass_render_case() const;

    inline FontStyle font_style_impl() const { return font_style_; }

    inline loia::String family_impl() const { return font_family_; }

    inline double size_impl() const { return font_size_; }

    inline void set_font_style_impl(const FontStyle &val) { font_style_ = val; }

    inline void set_family_impl(const loia::String &val) { font_family_ = val; }

    inline void set_size_impl(const double &val) { font_size_ = val; }

    struct LayoutData : public TextBase::LayoutData {
        ld_field<double> harmony_height = {"[Harmony] harmonyHeight", 0.0}; // used for calculating the height is frame while editing.
        ld_field<loia::Vec<LineF>> polychord_divider_lines = {"[Harmony] polychordDividerLine", loia::Vec<LineF>()};
        ld_field<double> polychord_divider_offset = {"[Harmony] polychordDividerOffset", 0.0};
        ld_field<double> baseline = {"[Harmony] baseline", 0.0};
        ld_field<loia::Vec<muse::draw::Font>> font_list = "[Harmony] fontList"; // temp values used in render()
        HarmonyRenderItems render_item_list;
    };
    DECLARE_LAYOUTDATA_METHODS(Harmony)

private:
    friend struct PropertyDispatch;

    loia::Vec<HarmonyInfo *> chords_;

    const loia::Vec<const ChordDescription *> parse_harmony(const loia::String &s, bool syntax_only = false);
    const ChordDescription *parse_single_harmony(const loia::String &s, HarmonyInfo *info, bool syntax_only = false);

    Sid get_property_style_impl(Pid) const;

    Harmony *find_in_seg(Segment *seg) const;

    bool is_misspelled_ = false;                       // show spell check warning
    HarmonyType harmony_type_ = HarmonyType::STANDARD; // used to control rendering, transposition, export, etc.

    mutable RealizedHarmony realized_harmony_; // the realized harmony used for playback

    loia::Vec<HDegree> degree_list_;

    bool play_ = true; // whether or not to play back the harmony
    bool do_not_stack_modifiers_ = false;

    NoteCaseType root_case_ = NoteCaseType::AUTO;
    NoteCaseType bass_case_ = NoteCaseType::AUTO; // case as typed

    double bass_scale_ = 1.0;

    // Overridden textbase properties to apply to whole item
    double font_size_ = 10.0;
    loia::String font_family_ = "";
    FontStyle font_style_;
};

inline Harmony *to_harmony(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmony());
    return static_cast<Harmony *>(e);
}

inline const Harmony *to_harmony(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmony());
    return static_cast<const Harmony *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/masterscore.h ---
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

export namespace mu::engraving {
struct EngravingProject;
struct MscReader;
struct MscWriter;
} // namespace mu::engraving

export namespace mu::engraving {
struct Excerpt;
struct MasterScore;
struct Part;
struct RepeatList;
struct RuntimeTempoState;
struct RepeatSegmentInfo;
struct Revisions;
struct TempoTimeline;
struct TimeSigMap;

struct MidiMapping {
    Part *part() noexcept;

    const Part *part() const noexcept;

    inline PartId part_id() const noexcept { return part_; }

    inline InstrChannel *articulation() { return articulation_ ? articulation_->get() : nullptr; }

    inline const InstrChannel *articulation() const { return articulation_ ? articulation_->get() : nullptr; }

    inline signed char port() const { return port_; }

    inline signed char channel() const { return channel_; }

private:

    MidiMapping() = default; // should be created only within MasterScore
    friend struct CheckpointAccess;
    friend struct MasterScore;

    const MasterScore *master_score_ = nullptr;
    PartId part_{};
    loia::Optional<loia::Box<InstrChannel>> articulation_;
    signed char port_ = 0;
    signed char channel_ = 0;
    PartChannelSettingsLink link_;
};

struct MasterScore : Score {

public:

    explicit MasterScore(const EngravingServices &services, loia::Weak<EngravingProject> project = {});
    MasterScore(const EngravingServices &services, const MStyle &, loia::Weak<EngravingProject> project = {});
    ~MasterScore();
    MasterScore *clone();

    Score *create_score();
    Score *create_score(const MStyle &s);

    inline loia::Optional<loia::Arc<EngravingProject>> project() const { return project_.upgrade(); }

    inline EIDRegister *eid_register() { return &eid_register_; }

    inline const EIDRegister *eid_register() const { return &eid_register_; }

    inline loia::u64 document_id() const noexcept { return eid_register_.document_id(); }

    inline void set_read_only(bool ro) { read_only_ = ro; }

    inline MutationSession *mutation_session() const { return mutation_session_ ? mutation_session_->get() : nullptr; }

    inline loia::u64 source_revision() const { return source_revision_; }

    inline loia::u64 saved_revision() const { return saved_revision_; }

    inline void mark_saved() { saved_revision_ = source_revision_; }

    inline void advance_source_revision() noexcept { ++source_revision_; }

    inline void restore_source_revisions(loia::u64 current, loia::u64 saved) noexcept {
        source_revision_ = current;
        saved_revision_ = saved;
    }

    void set_automation_data(AutomationDataPtr data);
    // Source setup outside an edit batch; the host exposes no point-edit operation.
    void apply_automation_points(const AutomationCurveKey &key, AutomationPointEdits &edits);

    /// Always call this before calling `repeatList()`
    /// No need to set it back after use, because everyone always calls it before using `repeatList()`
    void set_expand_repeats(bool expand_repeats);

    inline bool expand_repeats() const { return expand_repeats_; }

    void update_repeat_list_tempo();
    // Rebuild both lists before optionally recording stale tie-jump repairs.
    void update_repeat_list(bool update_ties = true);

    const RepeatList &repeat_list() const;
    const RepeatList &repeat_list(bool expand_repeats) const;

    void invalidate_repeat_list();

    const TempoTimeline &tempo_timeline() const;
    const TempoTimeline &tempo_timeline(bool expand_repeats) const;
    bool set_tempo_multiplier(BeatsPerSecond val);
    void set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline);
    RuntimeTempoState runtime_tempo_state() const;
    const TempoTimeline *tempo_timeline_override() const;
    void restore_runtime_tempo_state(RuntimeTempoState state);

    inline loia::Vec<Excerpt *> &excerpts() { return excerpts_; }

    inline const loia::Vec<Excerpt *> &excerpts() const { return excerpts_; }

    void set_layout_all(staff_idx_t staff = muse::nidx, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick, staff_idx_t staff, const EngravingItem *e = nullptr);
    void set_layout(const Fraction &tick1, const Fraction &tick2, staff_idx_t staff1, staff_idx_t staff2, const EngravingItem *e = nullptr);

    inline void set_excerpts_changed(bool val) { cmd_state_.excerpts_changed = val; }

    inline bool excerpts_changed() const { return cmd_state_.excerpts_changed; }

    inline bool instruments_changed() const { return cmd_state_.instruments_changed; }

    inline void update() { update(true); }

    inline int midi_port_count() const { return midi_port_count_; }

    inline void set_midi_port_count(int val) { midi_port_count_ = val; }

    inline loia::Vec<MidiMapping> &midi_mapping() { return midi_mapping_; }

    inline MidiMapping *midi_mapping(int channel) { return &midi_mapping_[channel]; }

    void add_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel);
    void update_midi_mapping(InstrChannel *channel, Part *part, int midi_port, int midi_channel);

    inline int midi_port(int idx) const { return midi_mapping_[idx].port(); }

    inline int midi_channel(int idx) const { return midi_mapping_[idx].channel(); }

    void rebuild_midi_mapping();
    void check_midi_mapping();

    inline bool export_midi_mapping() { return !is_simple_midi_mapping_; }

    int get_next_free_midi_mapping(loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from, int p = -1,
                                   int ch = -1);
    int get_next_free_drum_midi_mapping(loia::HashSet<int> &occupied_midi_channels);
    void rebuild_and_update_expressive(Synthesizer *synth);
    void update_expressive(Synthesizer *synth);
    void update_expressive(Synthesizer *synth, bool expressive, bool force = false);

    using Score::loop_boundary_tick;
    Fraction loop_boundary_tick(LoopBoundaryType type) const;
    void set_loop_boundary_tick(LoopBoundaryType type, Fraction tick);

    void add_excerpt(Excerpt *, loia::usize index = muse::nidx);
    void remove_excerpt(Excerpt *);
    void delete_excerpt(Excerpt *);

    void init_and_add_excerpt(Excerpt *, bool);
    void init_excerpt(Excerpt *);
    void init_empty_excerpt(Excerpt *);

    void init_automation(); // TODO: Placeholder?

    void set_playback_score(Score *);

    inline Score *playback_score() { return playback_score_; }

    inline const Score *playback_score() const { return playback_score_; }

    inline InstrChannel *playback_channel(const InstrChannel *c) { return midi_mapping_[c->channel()].articulation(); }

    inline const InstrChannel *playback_channel(const InstrChannel *c) const { return midi_mapping_[c->channel()].articulation(); }

    MeasureBase *insert_measure(MeasureBase *before_measure = nullptr, const InsertMeasureOptions &options = InsertMeasureOptions());

    const loia::String &file_path() const;
    void set_file_path(loia::StrView path);

    EngravingResult<void> sanity_check();

private:
    void update(bool reset_cmd_state, NormalizeMode mode = NormalizeMode::TRANSACTION);

    void update_automation(const ScoreChanges &changes);

    AutomationDataConstPtr automation_data_master() const;
    void add_layout_flags_master(LayoutFlags val);
    loia::String name_master() const;
    void on_time_inserted_master(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);

    void reorder_midi_mapping();
    void rebuild_excerpts_midi_mapping();
    void remove_deleted_midi_mapping();

    int update_midi_mapping();
    void do_update_midi_mapping(int &maxport, loia::HashSet<int> &occupied_midi_channels, unsigned int &search_midi_mapping_from,
                                Part *part, InstrChannel *channel, bool use_drumset);

    friend struct CheckpointAccess;
    friend struct Score;
    friend struct EngravingProject;
    friend struct MutationSession;

    void init_parts(Excerpt *);

    EIDRegister eid_register_;
    mutable loia::Optional<loia::Box<MutationSession>> mutation_session_;
    loia::u64 source_revision_ = 0;
    loia::u64 saved_revision_ = 0;
    TimeSigMap *sigmap_ = nullptr;
    RepeatList *expanded_repeat_list_ = nullptr;
    RepeatList *non_expanded_repeat_list_ = nullptr;
    bool repeat_ties_dirty_ = false;
    ScoreAutomationController *automation_controller_ = nullptr;
    bool expand_repeats_ = true;

    loia::Vec<Excerpt *> excerpts_;
    loia::Vec<PartChannelSettingsLink> playback_settings_links_;
    Score *playback_score_ = nullptr;

    bool read_only_ = false;

    CmdState cmd_state_; // modified during cmd processing
    bool updates_locked_ = false;

    loia::Array<Fraction, 2> loop_boundaries_; ///< 0 - LoopIn, 1 - LoopOut

    int midi_port_count_ = 0; // A count of ALSA midi out ports
    loia::Vec<MidiMapping> midi_mapping_;
    bool is_simple_midi_mapping_ = false; // midi mapping is simple if all ports and channels
    // don't decrease and don't have gaps

    loia::Weak<EngravingProject> project_;

    // FIXME: Move to EngravingProject
    // We can't yet, because project_ is not set on every MasterScore
    loia::String file_path_;
};
} // namespace mu::engraving

// --- src/engraving/dom/harmonydisplay.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
// Callers resolve the source key, including a mapped origin for display copies.
loia::String harmony_display_name(const Harmony &harmony, Key source_key, loia::Vec<loia::Vec<Harmony::DisplayAction>> *output = nullptr);
} // namespace mu::engraving

// --- src/engraving/infrastructure/domchildren.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

template <typename Fn>
void for_each_layout_payload_child(const EngravingItem &owner, const EngravingItem::LayoutData &data, Fn &&visit) {
    switch (owner.type()) {
        case ElementType::SEGMENT: {
            const auto *seg_data = static_cast<const Segment::LayoutData *>(&data);
            for (auto *copy : seg_data->display_copies) visit(copy);
            for (auto *ann : seg_data->display_annotations) visit(ann);
            for (auto *gen : seg_data->generated) visit(gen);
            break;
        }
        case ElementType::MEASURE: {
            const auto *meas_data = static_cast<const Measure::LayoutData *>(&data);
            visit(meas_data->mm_rest);
            for (auto *seg : meas_data->segments) visit(seg);
            break;
        }
        case ElementType::ARTICULATION:
        case ElementType::ORNAMENT: {
            const auto *art_data = static_cast<const Articulation::LayoutData *>(&data);
            visit(art_data->text);
            break;
        }
        case ElementType::TAPPING: {
            const auto *tap_data = static_cast<const Tapping::LayoutData *>(&data);
            visit(tap_data->text);
            visit(tap_data->tapping_text);
            break;
        }
        default: break;
    }
}

template <typename Fn>
void for_each_owned_item_child(EngravingItem &item, Fn &&visit) {
    visit(item.left_paren());
    visit(item.right_paren());

    if (item.is_chord_rest()) {
        auto *cr = to_chord_rest(&item);
        for (auto *lyric : cr->lyrics()) visit(lyric);
        for (auto *el : cr->el()) visit(el);
    }
    if (item.is_measure_base()) {
        auto *mb = to_measure_base(&item);
        for (auto *el : mb->el()) visit(el);
        if (item.is_t_box()) visit(to_t_box(&item)->text());
    }
    if (item.is_b_symbol()) {
        for (auto *leaf : to_b_symbol(&item)->leafs()) visit(leaf);
    }

    switch (item.type()) {
        case ElementType::NOTE: {
            auto *note = to_note(&item);
            visit(note->accidental());
            if (auto *tf = note->tie_for(); tf && tf->parent() == note) visit(tf);
            if (auto *tb = note->tie_back(); tb && tb->parent() == note) visit(tb);
            for (auto *sp : note->spanner_for()) {
                if (sp && sp->parent() == note) visit(sp);
            }
            for (auto *el : note->el()) visit(el);
            break;
        }
        case ElementType::CHORD: {
            auto *chord = to_chord(&item);
            for (auto *note : chord->notes()) visit(note);
            for (auto *grace : chord->grace_notes()) visit(grace);
            for (auto *art : chord->articulations()) visit(art);
            visit(chord->arpeggio());
            visit(chord->tremolo_single_chord());
            if (auto *tremolo = chord->tremolo_two_chord(); tremolo && tremolo->chord1_id() == chord->dom_handle<Chord>()) visit(tremolo);
            break;
        }
        case ElementType::REST:
        case ElementType::MMREST:
        case ElementType::MEASURE_REPEAT: visit(to_rest(&item)->dead_slapped()); break;
        case ElementType::FRET_DIAGRAM: visit(to_fret_diagram(&item)->harmony()); break;
        case ElementType::STAFF_TEXT: visit(to_staff_text(&item)->sound_flag()); break;
        case ElementType::ORNAMENT: {
            auto *orn = to_ornament(&item);
            auto *cue = orn->cue_note_chord();
            visit(cue);
            if (auto *above = orn->note_above(); above && (!cue || !muse::contains(cue->notes(), above))) visit(above);
            visit(orn->note_below());
            visit(orn->accidental_above());
            visit(orn->accidental_below());
            break;
        }
        case ElementType::TRILL: visit(to_trill(&item)->ornament()); break;
        case ElementType::BAR_LINE:
            for (auto *el : to_bar_line(&item)->el()) visit(el);
            break;
        case ElementType::FIGURED_BASS:
            for (auto *fbi : to_figured_bass(&item)->items()) visit(fbi);
            break;
        case ElementType::AMBITUS: {
            auto *amb = to_ambitus(&item);
            visit(amb->top_accidental());
            visit(amb->bottom_accidental());
            break;
        }
        case ElementType::LYRICS: visit(to_lyrics(&item)->separator()); break;
        case ElementType::SEGMENT: {
            auto *seg = to_segment(&item);
            for (auto *el : seg->elist()) visit(el);
            for (auto *ann : seg->annotations()) visit(ann);
            break;
        }
        case ElementType::MEASURE: {
            auto *m = to_measure(&item);
            for (const auto &row : m->mstaves()) {
                visit(row.measure_number());
                visit(row.mm_range_text());
                visit(row.vspacer_up());
                visit(row.vspacer_down());
            }
            for (auto *s = m->first(); s; s = s->next()) visit(s);
            for (auto *t : m->tuplets()) visit(t);
            break;
        }
        case ElementType::PAGE: {
            auto *page = to_page(&item);
            for (int i = 0; i < ::mu::engraving::max_headers; ++i) visit(page->header_text(i));
            for (int i = 0; i < ::mu::engraving::max_footers; ++i) visit(page->footer_text(i));
            break;
        }
        case ElementType::SYSTEM: {
            auto *sys = to_system(&item);
            for (const auto &br : sys->brackets()) {
                if (br.text) visit(br.text.get());
            }
            for (auto *st : sys->staves()) {
                if (!st) continue;
                for (const auto &entry : st->instrument_names()) visit(entry.second);
            }
            break;
        }
        default: break;
    }
}

template <typename Fn>
void for_each_owned_item_child(const EngravingItem &item, Fn &&visit) {
    for_each_owned_item_child(const_cast<EngravingItem &>(item),
                              [&](EngravingItem *child) { visit(static_cast<const EngravingItem *>(child)); });
}

} // namespace mu::engraving

// --- src/engraving/infrastructure/dompoolstore_impl.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

struct CheckpointAccess {
    struct Impl;

    template <typename T>
    static T *copy_construct(void *mem, const T &src) {
        ScopedCheckpointCopy guard;
        if constexpr (requires { ::new (mem) T(CheckpointCopyTag{}, src); }) {
            return ::new (mem) T(CheckpointCopyTag{}, src);
        } else if constexpr (requires { ::new (mem) T(src); }) {
            return ::new (mem) T(src);
        } else {
            LOIA_DEBUG_ASSERT(false && "TypedDomPool type is not checkpoint-copyable");
            __builtin_trap();
        }
    }
};

template <typename T>
struct DomPoolSnapshotTraits<T, loia::enable_if_t<loia::is_base_of_v<EngravingObject, T>>> {
    static T *copy_construct(void *mem, const T &src) { return CheckpointAccess::copy_construct<T>(mem, src); }

    static void before_destroy(T &obj) noexcept { obj.clear_dom_links_for_rollback(); }
};

template <typename Entry>
struct DomPoolSlot {
    explicit DomPoolSlot(bool layout_pool) noexcept : pool(Entry::type, layout_pool) {}

    TypedDomPool<typename Entry::Type, Entry::chunk_size> pool;
};

template <typename Registry>
struct DomPoolSet;

// One base per registry entry: a flat pack expansion instead of recursive instantiation over 105 types.
// Pools are constructed in registry order and destroyed in reverse.
template <typename... Entries>
struct DomPoolSet<DomPoolRegistry<Entries...>> : DomPoolSlot<Entries>... {
    explicit DomPoolSet(bool layout_pool) noexcept : DomPoolSlot<Entries>(layout_pool)... {}

    template <typename Fn>
    void for_each_slot(Fn &&fn) {
        (fn(static_cast<DomPoolSlot<Entries> &>(*this)), ...);
    }

    template <typename Fn>
    void for_each_slot(Fn &&fn) const {
        (fn(static_cast<const DomPoolSlot<Entries> &>(*this)), ...);
    }
};

struct DomPoolStore::Pools : DomPoolSet<PooledDomTypes> {
    using DomPoolSet::DomPoolSet;

    template <typename T>
    auto &typed() noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return static_cast<DomPoolSlot<decltype(PooledDomTypes::entry_for(DomPoolTypeTag<T>{}))> &>(*this).pool;
    }

    template <typename T>
    const auto &typed() const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return static_cast<const DomPoolSlot<decltype(PooledDomTypes::entry_for(DomPoolTypeTag<T>{}))> &>(*this).pool;
    }
};

template <typename T, typename ConstructFn>
T *DomPoolStore::alloc_with(ConstructFn &&construct_fn) {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    auto [id, ptr] = pools_->typed<T>().emplace_with([&](void *mem, DomId pending_id) {
        EngravingObject::ScopedPendingPoolIdentity pending(mem, pending_id, pool_kind_);
        return construct_fn(mem);
    });
    LOIA_DEBUG_ASSERT(ptr->dom_id() == id && ptr->pool_kind() == pool_kind_);
    LOIA_DEBUG_ASSERT(id.is_layout_pool() == is_layout_pool());
    LOIA_DEBUG_ASSERT(is_layout_pool() == ptr->is_layout_owned());
    LOIA_DEBUG_ASSERT(static_cast<const void *>(static_cast<const EngravingObject *>(ptr)) == static_cast<const void *>(ptr));
    return ptr;
}

template <typename T, typename... Args>
T *DomPoolStore::alloc(Args &&...args) {
    return alloc_with<T>([&](void *mem) { return loia::construct_at(reinterpret_cast<T *>(mem), loia::forward<Args>(args)...); });
}

template <typename T>
void DomPoolStore::destroy(T *ptr, loia::u32 slot_index) noexcept {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    LOIA_DEBUG_ASSERT(ptr != nullptr);
    LOIA_DEBUG_ASSERT(ptr->dom_id().is_layout_pool() == is_layout_pool());
    LOIA_DEBUG_ASSERT(ptr->dom_id().index() == slot_index);
    pools_->typed<T>().destroy(ptr, slot_index);
}

template <typename T, typename Fn>
void DomPoolStore::for_each_live(Fn &&fn) {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    pools_->typed<T>().for_each_live(loia::forward<Fn>(fn));
}

template <typename T, typename Fn>
void DomPoolStore::for_each_live(Fn &&fn) const {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    pools_->typed<T>().for_each_live(loia::forward<Fn>(fn));
}

// make(void *mem) must placement-new T at mem when mem != nullptr, or heap-new T when mem == nullptr.
template <typename T, typename MakeFn>
T *alloc_dom_with(Score *sc, bool layout_owned, MakeFn &&make) {
    if (layout_owned && sc && sc->layout_data_store()) {
        return sc->layout_data_store()->dom_pool().template alloc_with<T>(loia::forward<MakeFn>(make));
    }
    if (!layout_owned && sc) {
        if (DomPoolStore *pool = sc->dom_pool()) {
            return pool->template alloc_with<T>(loia::forward<MakeFn>(make));
        }
    }
    return make(nullptr);
}

template <typename T, typename... Args>
T *alloc_dom(Score *sc, bool layout_owned, Args &&...args) {
    return alloc_dom_with<T>(sc, layout_owned, [&](void *mem) {
        return mem ? ::new (mem) T(loia::forward<Args>(args)...) : new T(loia::forward<Args>(args)...);
    });
}

} // namespace mu::engraving
