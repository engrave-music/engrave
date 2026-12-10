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

#include <loia/str_view.h>
#include <loia/types.h>

#include "engravingitem.h"

namespace mu::engraving {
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
struct Instrument;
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
