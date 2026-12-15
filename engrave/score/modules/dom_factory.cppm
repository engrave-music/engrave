/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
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

module;
#include <loia/macros/assert.h>

export module engrave.score.dom:factory;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :beam;
import :slurs;
import :lines;
import :notation;
import :text;
import :lyrics_harmony;
import :staff;
import :parts;
import :page_layout;
import :score;

export namespace engrave::score {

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
} // namespace engrave::score

export namespace engrave::score {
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
} // namespace engrave::score

export namespace engrave::score {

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
            if (auto *above = orn->note_above(); above && (!cue || !engrave::base::contains(cue->notes(), above))) visit(above);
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
                for (const auto &record : row.decorations)
                    for (auto id : record.children) visit(m->score()->resolve(id));
                visit(row.vspacer_up());
                visit(row.vspacer_down());
            }
            for (auto *s = m->first(); s; s = s->next()) visit(s);
            for (auto *t : m->tuplets()) visit(t);
            break;
        }
        case ElementType::PAGE: {
            auto *page = to_page(&item);
            for (int i = 0; i < ::engrave::score::max_headers; ++i) visit(page->header_text(i));
            for (int i = 0; i < ::engrave::score::max_footers; ++i) visit(page->footer_text(i));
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

} // namespace engrave::score

export namespace engrave::score {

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

} // namespace engrave::score
