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

#include "factory.h"

#include <loia/assert.h>
#include <loia/new.h>
#include <loia/types.h>

#include "../infrastructure/dompoolstore_impl.h"
#include "accidental.h"
#include "ambitus.h"
#include "anchors.h"
#include "arpeggio.h"
#include "articulation.h"
#include "bagpembell.h"
#include "barline.h"
#include "beam.h"
#include "bend.h"
#include "box.h"
#include "breath.h"
#include "capo.h"
#include "chord.h"
#include "chordbracket.h"
#include "chordline.h"
#include "deadslapped.h"
#include "dynamic.h"
#include "engraving/dom/dummyparent.h"
#include "expression.h"
#include "fermata.h"
#include "figuredbass.h"
#include "fingering.h"
#include "fret.h"
#include "glissando.h"
#include "gradualtempochange.h"
#include "guitarbend.h"
#include "hairpin.h"
#include "hammeronpulloff.h"
#include "harmonicmark.h"
#include "harmony.h"
#include "harppedaldiagram.h"
#include "image.h"
#include "instrchange.h"
#include "instrumentname.h"
#include "jump.h"
#include "keysig.h"
#include "laissezvib.h"
#include "layoutbreak.h"
#include "letring.h"
#include "log.h"
#include "lyrics.h"
#include "marker.h"
#include "measure.h"
#include "measurenumber.h"
#include "measurerepeat.h"
#include "mmrest.h"
#include "mmrestrange.h"
#include "note.h"
#include "noteline.h"
#include "ornament.h"
#include "ottava.h"
#include "page.h"
#include "palmmute.h"
#include "parenthesis.h"
#include "part.h"
#include "partialtie.h"
#include "pedal.h"
#include "pickscrape.h"
#include "playcounttext.h"
#include "playtechannotation.h"
#include "rasgueado.h"
#include "rehearsalmark.h"
#include "rest.h"
#include "score.h"
#include "segment.h"
#include "sharedpart.h"
#include "slur.h"
#include "soundflag.h"
#include "spacer.h"
#include "staff.h"
#include "staffstate.h"
#include "stafftext.h"
#include "stafftypechange.h"
#include "stavesharinglabel.h"
#include "sticking.h"
#include "stringtunings.h"
#include "system.h"
#include "systemdivider.h"
#include "systemtext.h"
#include "tapping.h"
#include "tempotext.h"
#include "text.h"
#include "textline.h"
#include "tie.h"
#include "timesig.h"
#include "tremolobar.h"
#include "tremolosinglechord.h"
#include "tremolotwochord.h"
#include "trill.h"
#include "tripletfeel.h"
#include "tuplet.h"
#include "types/typesconv.h"
#include "vibrato.h"
#include "volta.h"
#include "whammybar.h"

using namespace mu;
using namespace mu::engraving;

template <typename T, typename Parent, typename... Args>
T *Factory::alloc_for_parent(Parent &&parent, Args &&...args) {
    EngravingObject *parent_obj = parent;
    Score *sc = parent_obj ? parent_obj->score() : nullptr;
    const bool is_layout = EngravingObject::is_layout_owned_at_birth(DomPoolTypeTraits<T>::type, parent_obj, sc);
    return alloc_dom_with<T>(sc, is_layout, [&](void *mem) {
        return mem ? ::new (mem) T(loia::forward<Parent>(parent), loia::forward<Args>(args)...) :
                     new T(loia::forward<Parent>(parent), loia::forward<Args>(args)...);
    });
}

template <typename T, typename... Args>
T *Factory::alloc_copy(const T &src, Args &&...args) {
    Score *sc = src.score();
    const bool is_layout = src.is_layout_owned() || EngravingObject::is_layout_owned_at_birth(DomPoolTypeTraits<T>::type, src.parent(), sc);
    return alloc_dom_with<T>(sc, is_layout, [&](void *mem) {
        return mem ? ::new (mem) T(src, loia::forward<Args>(args)...) : new T(src, loia::forward<Args>(args)...);
    });
}

EngravingItem *Factory::create_item(ElementType type, DummyParentOr<EngravingItem> parent) {
    EngravingItem *item = do_create_item(type, parent);

    return item;
}

//! The parent if it is of the given type, the dummy otherwise: a parent of the wrong
//! type is no parent at all.
template <typename T>
static DummyParentOr<T> parent_of_type_or_dummy(EngravingItem *parent, DummyParent *dummy) {
    return parent_or_dummy(item_cast<T *>(parent, CastMode::MAYBE_BAD), dummy);
}

EngravingItem *Factory::do_create_item(ElementType type, DummyParentOr<EngravingItem> parent) {
    EngravingObject *parent_object = parent;
    Score *score = parent_object->score();
    DummyParent *dummy = score->dummy();
    // null when the item is to be created unattached; the cases below that need a
    // parent of a particular type fall back to the dummy either way
    EngravingItem *parent_item = parent.as<EngravingItem>();

    switch (type) {
        case ElementType::VOLTA: return alloc_for_parent<Volta>(parent);
        case ElementType::OTTAVA: return alloc_for_parent<Ottava>(parent);
        case ElementType::TEXTLINE: return alloc_for_parent<TextLine>(parent);
        case ElementType::NOTELINE: return alloc_for_parent<NoteLine>(parent);
        case ElementType::TRILL: return alloc_for_parent<Trill>(parent);
        case ElementType::LET_RING: return alloc_for_parent<LetRing>(parent);
        case ElementType::GRADUAL_TEMPO_CHANGE: return alloc_for_parent<GradualTempoChange>(parent);
        case ElementType::VIBRATO: return alloc_for_parent<Vibrato>(parent);
        case ElementType::PALM_MUTE: return alloc_for_parent<PalmMute>(parent);
        case ElementType::WHAMMY_BAR: return alloc_for_parent<WhammyBar>(parent);
        case ElementType::RASGUEADO: return alloc_for_parent<Rasgueado>(parent);
        case ElementType::HARMONIC_MARK: return alloc_for_parent<HarmonicMark>(parent);
        case ElementType::PICK_SCRAPE: return alloc_for_parent<PickScrape>(parent);
        case ElementType::PEDAL: return alloc_for_parent<Pedal>(parent);
        case ElementType::HAIRPIN: return alloc_for_parent<Hairpin>(parent);
        case ElementType::CLEF: return alloc_for_parent<Clef>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::KEYSIG: return alloc_for_parent<KeySig>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::TIMESIG: return alloc_for_parent<TimeSig>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::BAR_LINE: return alloc_for_parent<BarLine>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::SYSTEM_DIVIDER: return alloc_for_parent<SystemDivider>(parent_of_type_or_dummy<System>(parent_item, dummy));
        case ElementType::ARPEGGIO: return alloc_for_parent<Arpeggio>(parent_of_type_or_dummy<Chord>(parent_item, dummy));
        case ElementType::CHORD_BRACKET: return alloc_for_parent<ChordBracket>(parent_of_type_or_dummy<Chord>(parent_item, dummy));
        case ElementType::BREATH: return alloc_for_parent<Breath>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::GLISSANDO: return alloc_for_parent<Glissando>(parent);
        case ElementType::ARTICULATION: return alloc_for_parent<Articulation>(parent_of_type_or_dummy<ChordRest>(parent_item, dummy));
        case ElementType::TAPPING: return alloc_for_parent<Tapping>(parent_of_type_or_dummy<ChordRest>(parent_item, dummy));
        case ElementType::ORNAMENT: return alloc_for_parent<Ornament>(parent_of_type_or_dummy<ChordRest>(parent_item, dummy));
        case ElementType::FERMATA: return alloc_for_parent<Fermata>(parent);
        case ElementType::CHORDLINE: return alloc_for_parent<ChordLine>(parent_of_type_or_dummy<Chord>(parent_item, dummy));
        case ElementType::ACCIDENTAL: return alloc_for_parent<Accidental>(parent);
        case ElementType::DYNAMIC: return alloc_for_parent<Dynamic>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::EXPRESSION: return alloc_for_parent<Expression>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::TEXT: return alloc_for_parent<Text>(parent);
        case ElementType::MEASURE_NUMBER: return alloc_for_parent<MeasureNumber>(parent_of_type_or_dummy<Measure>(parent_item, dummy));
        case ElementType::MMREST_RANGE: return alloc_for_parent<MMRestRange>(parent_of_type_or_dummy<Measure>(parent_item, dummy));
        case ElementType::INSTRUMENT_NAME: return alloc_for_parent<InstrumentName>(parent_of_type_or_dummy<System>(parent_item, dummy));
        case ElementType::STAFF_TEXT: return alloc_for_parent<StaffText>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::STAVE_SHARING_LABEL:
            return alloc_for_parent<StaveSharingLabel>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::PLAY_COUNT_TEXT: return alloc_for_parent<PlayCountText>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::PLAYTECH_ANNOTATION:
            return alloc_for_parent<PlayTechAnnotation>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::CAPO: return alloc_for_parent<Capo>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::SYSTEM_TEXT: return alloc_for_parent<SystemText>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::REHEARSAL_MARK: return alloc_for_parent<RehearsalMark>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::INSTRUMENT_CHANGE: return alloc_for_parent<InstrumentChange>(parent);
        case ElementType::SOUND_FLAG: return alloc_for_parent<SoundFlag>(parent);
        case ElementType::STAFFTYPE_CHANGE:
            return alloc_for_parent<StaffTypeChange>(parent_of_type_or_dummy<MeasureBase>(parent_item, dummy));
        case ElementType::NOTEHEAD: return alloc_for_parent<NoteHead>(parent_of_type_or_dummy<Note>(parent_item, dummy));
        case ElementType::TREMOLO_SINGLECHORD:
            return alloc_for_parent<TremoloSingleChord>(parent_of_type_or_dummy<Chord>(parent_item, dummy));
        case ElementType::TREMOLO_TWOCHORD: return alloc_for_parent<TremoloTwoChord>(parent_of_type_or_dummy<Chord>(parent_item, dummy));
        case ElementType::LAYOUT_BREAK: return alloc_for_parent<LayoutBreak>(parent_of_type_or_dummy<MeasureBase>(parent_item, dummy));
        case ElementType::MARKER: return alloc_for_parent<Marker>(parent);
        case ElementType::JUMP: return alloc_for_parent<Jump>(parent_of_type_or_dummy<Measure>(parent_item, dummy));
        case ElementType::MEASURE_REPEAT: return alloc_for_parent<MeasureRepeat>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::NOTE: return alloc_for_parent<Note>(parent_of_type_or_dummy<Chord>(parent_item, dummy));
        case ElementType::SYMBOL: return alloc_for_parent<Symbol>(parent);
        case ElementType::FSYMBOL: return alloc_for_parent<FSymbol>(parent);
        case ElementType::CHORD: return alloc_for_parent<Chord>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::REST: return alloc_for_parent<Rest>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::MMREST: return alloc_for_parent<MMRest>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::DEAD_SLAPPED: return alloc_for_parent<DeadSlapped>(to_rest(parent_item));
        case ElementType::SPACER: return alloc_for_parent<Spacer>(parent_of_type_or_dummy<Measure>(parent_item, dummy));
        case ElementType::STAFF_STATE: return alloc_for_parent<StaffState>(parent);
        case ElementType::TEMPO_TEXT: return alloc_for_parent<TempoText>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::HARMONY: return alloc_for_parent<Harmony>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::FRET_DIAGRAM: return alloc_for_parent<FretDiagram>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::HARP_DIAGRAM: return alloc_for_parent<HarpPedalDiagram>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::BEND: return alloc_for_parent<Bend>(parent_of_type_or_dummy<Note>(parent_item, dummy));
        case ElementType::GUITAR_BEND: return alloc_for_parent<GuitarBend>(parent_of_type_or_dummy<Note>(parent_item, dummy));
        case ElementType::TREMOLOBAR: return alloc_for_parent<TremoloBar>(parent);
        case ElementType::LYRICS: return alloc_for_parent<Lyrics>(parent_of_type_or_dummy<ChordRest>(parent_item, dummy));
        case ElementType::LYRICSLINE: return alloc_for_parent<LyricsLine>(parent);
        case ElementType::FIGURED_BASS: return alloc_for_parent<FiguredBass>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::SLUR: return alloc_for_parent<Slur>(parent);
        case ElementType::HAMMER_ON_PULL_OFF: return alloc_for_parent<HammerOnPullOff>(parent);
        case ElementType::TIE: return alloc_for_parent<Tie>(parent);
        case ElementType::TUPLET: return alloc_for_parent<Tuplet>(parent_of_type_or_dummy<Measure>(parent_item, dummy));
        case ElementType::FINGERING: return alloc_for_parent<Fingering>(parent_of_type_or_dummy<Note>(parent_item, dummy));
        case ElementType::HBOX: return alloc_for_parent<HBox>(score);
        case ElementType::VBOX: return alloc_for_parent<VBox>(score);
        case ElementType::TBOX: return alloc_for_parent<TBox>(score);
        case ElementType::FBOX: return alloc_for_parent<FBox>(score);
        case ElementType::MEASURE: return alloc_for_parent<Measure>(score);
        case ElementType::IMAGE: return alloc_for_parent<Image>(parent);
        case ElementType::BAGPIPE_EMBELLISHMENT: return alloc_for_parent<BagpipeEmbellishment>(parent);
        case ElementType::AMBITUS: return alloc_for_parent<Ambitus>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::STICKING: return alloc_for_parent<Sticking>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::TRIPLET_FEEL: return alloc_for_parent<TripletFeel>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::STRING_TUNINGS: return alloc_for_parent<StringTunings>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::TIME_TICK_ANCHOR: return alloc_for_parent<TimeTickAnchor>(parent_of_type_or_dummy<Segment>(parent_item, dummy));
        case ElementType::LAISSEZ_VIB: return alloc_for_parent<LaissezVib>(parent_of_type_or_dummy<Note>(parent_item, dummy));
        case ElementType::PARTIAL_TIE: return alloc_for_parent<PartialTie>(parent_of_type_or_dummy<Note>(parent_item, dummy));
        case ElementType::PARTIAL_LYRICSLINE: return alloc_for_parent<PartialLyricsLine>(parent);
        case ElementType::PARENTHESIS: return alloc_for_parent<Parenthesis>(parent);

        case ElementType::JIANPU_DURATION_LINE:
        case ElementType::JIANPU_OCTAVE_DOT:
        case ElementType::TAB_DURATION_SYMBOL:
        case ElementType::TEXTLINE_BASE:
        case ElementType::TEXTLINE_SEGMENT:
        case ElementType::GLISSANDO_SEGMENT:
        case ElementType::NOTELINE_SEGMENT:
        case ElementType::GUITAR_BEND_SEGMENT:
        case ElementType::GUITAR_BEND_HOLD:
        case ElementType::GUITAR_BEND_HOLD_SEGMENT:
        case ElementType::GUITAR_BEND_TEXT:
        case ElementType::SLUR_SEGMENT:
        case ElementType::TIE_SEGMENT:
        case ElementType::LAISSEZ_VIB_SEGMENT:
        case ElementType::PARTIAL_TIE_SEGMENT:
        case ElementType::STEM:
        case ElementType::STEM_SLASH:
        case ElementType::PAGE:
        case ElementType::BEAM:
        case ElementType::HOOK:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::OTTAVA_SEGMENT:
        case ElementType::TRILL_SEGMENT:
        case ElementType::LET_RING_SEGMENT:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::VIBRATO_SEGMENT:
        case ElementType::PALM_MUTE_SEGMENT:
        case ElementType::WHAMMY_BAR_SEGMENT:
        case ElementType::RASGUEADO_SEGMENT:
        case ElementType::HARMONIC_MARK_SEGMENT:
        case ElementType::PICK_SCRAPE_SEGMENT:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::PEDAL_SEGMENT:
        case ElementType::LYRICSLINE_SEGMENT:
        case ElementType::PARTIAL_LYRICSLINE_SEGMENT:
        case ElementType::LEDGER_LINE:
        case ElementType::STAFF_LINES:
        case ElementType::SEGMENT:
        case ElementType::SYSTEM:
        case ElementType::MAXTYPE:
        case ElementType::INVALID:
        case ElementType::PART:
        case ElementType::SHARED_PART:
        case ElementType::STAFF:
        case ElementType::SCORE:
        case ElementType::BRACKET:
        case ElementType::BRACKET_ITEM:
        case ElementType::GRACE_NOTES_GROUP:
        case ElementType::ROOT_ITEM:
        case ElementType::FIGURED_BASS_ITEM:
        case ElementType::DUMMY:
        case ElementType::HAMMER_ON_PULL_OFF_SEGMENT:
        case ElementType::HAMMER_ON_PULL_OFF_TEXT:
        case ElementType::TAPPING_HALF_SLUR:
        case ElementType::TAPPING_HALF_SLUR_SEGMENT:
        case ElementType::TAPPING_TEXT: break;
    }

    LOGD() << "Cannot create element of type " << static_cast<int>(type) << " (" << TConv::to_xml(type) << ")";

    return nullptr;
}

EngravingItem *Factory::create_item_by_name(loia::StrView name, DummyParentOr<EngravingItem> parent) {
    ElementType type = TConv::from_xml(name, ElementType::INVALID, true);
    if (type == ElementType::INVALID) {
        LOGE() << "Invalid type: " << name;
        return nullptr;
    }
    return create_item(type, parent);
}

#define CREATE_ITEM_IMPL(T, P, create_name) \
    T *Factory::create_name(P parent) { return alloc_for_parent<T>(parent); }

#define COPY_ITEM_IMPL(T, copy_name) \
    T *Factory::copy_name(const T &src) { return alloc_copy<T>(src); }

CREATE_ITEM_IMPL(Accidental, DummyParentOr<EngravingItem>, create_accidental)

CREATE_ITEM_IMPL(Ambitus, DummyParentOr<Segment>, create_ambitus)

CREATE_ITEM_IMPL(Arpeggio, DummyParentOr<Chord>, create_arpeggio)

CREATE_ITEM_IMPL(ChordBracket, DummyParentOr<Chord>, create_chord_bracket)

CREATE_ITEM_IMPL(Articulation, DummyParentOr<ChordRest>, create_articulation)

CREATE_ITEM_IMPL(Tapping, DummyParentOr<ChordRest>, create_tapping)

CREATE_ITEM_IMPL(Ornament, DummyParentOr<ChordRest>, create_ornament)

CREATE_ITEM_IMPL(BarLine, DummyParentOr<Segment>, create_bar_line)
COPY_ITEM_IMPL(BarLine, copy_bar_line)

CREATE_ITEM_IMPL(Beam, Score *, create_beam)

CREATE_ITEM_IMPL(Bend, DummyParentOr<Note>, create_bend)

BracketItem *Factory::create_bracket_item(DummyParentOr<EngravingItem> parent) { return alloc_for_parent<BracketItem>(parent); }

BracketItem *Factory::create_bracket_item(DummyParentOr<EngravingItem> parent, BracketType bracket_type, loia::usize span) {
    return alloc_for_parent<BracketItem>(parent, bracket_type, span);
}

CREATE_ITEM_IMPL(Breath, DummyParentOr<Segment>, create_breath)

CREATE_ITEM_IMPL(Chord, DummyParentOr<Segment>, create_chord)

Chord *Factory::copy_chord(const Chord &src, bool link) { return alloc_copy<Chord>(src, link); }

CREATE_ITEM_IMPL(ChordLine, DummyParentOr<Chord>, create_chord_line)
COPY_ITEM_IMPL(ChordLine, copy_chord_line)

CREATE_ITEM_IMPL(Clef, DummyParentOr<Segment>, create_clef)
COPY_ITEM_IMPL(Clef, copy_clef)

CREATE_ITEM_IMPL(DeadSlapped, Rest *, create_dead_slapped)
COPY_ITEM_IMPL(DeadSlapped, copy_dead_slapped)

CREATE_ITEM_IMPL(Fermata, DummyParentOr<Segment>, create_fermata)

CREATE_ITEM_IMPL(FiguredBass, DummyParentOr<Segment>, create_figured_bass)

FiguredBassItem *Factory::create_figured_bass_item(FiguredBass *parent, int line) {
    return alloc_for_parent<FiguredBassItem>(parent, line);
}

CREATE_ITEM_IMPL(FretDiagram, DummyParentOr<Segment>, create_fret_diagram)
COPY_ITEM_IMPL(FretDiagram, copy_fret_diagram)

CREATE_ITEM_IMPL(HarpPedalDiagram, DummyParentOr<Segment>, create_harp_pedal_diagram)
COPY_ITEM_IMPL(HarpPedalDiagram, copy_harp_pedal_diagram)

CREATE_ITEM_IMPL(KeySig, DummyParentOr<Segment>, create_key_sig)
COPY_ITEM_IMPL(KeySig, copy_key_sig)

CREATE_ITEM_IMPL(LaissezVib, DummyParentOr<Note>, create_laissez_vib)
COPY_ITEM_IMPL(LaissezVib, copy_laissez_vib);

CREATE_ITEM_IMPL(LayoutBreak, DummyParentOr<MeasureBase>, create_layout_break)
COPY_ITEM_IMPL(LayoutBreak, copy_layout_break)

CREATE_ITEM_IMPL(Lyrics, DummyParentOr<ChordRest>, create_lyrics)
COPY_ITEM_IMPL(Lyrics, copy_lyrics)

CREATE_ITEM_IMPL(LyricsLine, DummyParentOr<EngravingItem>, create_lyrics_line)
COPY_ITEM_IMPL(LyricsLine, copy_lyrics_line)

CREATE_ITEM_IMPL(Measure, Score *, create_measure)
COPY_ITEM_IMPL(Measure, copy_measure)

CREATE_ITEM_IMPL(MeasureNumber, DummyParentOr<Measure>, create_measure_number)
CREATE_ITEM_IMPL(MMRestRange, DummyParentOr<Measure>, create_mm_rest_range)

CREATE_ITEM_IMPL(MeasureRepeat, DummyParentOr<Segment>, create_measure_repeat)
COPY_ITEM_IMPL(MeasureRepeat, copy_measure_repeat)

CREATE_ITEM_IMPL(StringTunings, DummyParentOr<Segment>, create_string_tunings)
COPY_ITEM_IMPL(StringTunings, copy_string_tunings)

CREATE_ITEM_IMPL(Note, DummyParentOr<Chord>, create_note)

Note *Factory::copy_note(const Note &src, bool link) { return alloc_copy<Note>(src, link); }

CREATE_ITEM_IMPL(NoteLine, DummyParentOr<Note>, create_note_line)

CREATE_ITEM_IMPL(Page, Score *, create_page)

CREATE_ITEM_IMPL(Part, Score *, create_part)
CREATE_ITEM_IMPL(SharedPart, Score *, create_shared_part)

CREATE_ITEM_IMPL(PartialTie, DummyParentOr<Note>, create_partial_tie)
COPY_ITEM_IMPL(PartialTie, copy_partial_tie)

CREATE_ITEM_IMPL(PartialLyricsLine, DummyParentOr<EngravingItem>, create_partial_lyrics_line)
COPY_ITEM_IMPL(PartialLyricsLine, copy_partial_lyrics_line)

CREATE_ITEM_IMPL(Rest, DummyParentOr<Segment>, create_rest)

Rest *Factory::create_rest(DummyParentOr<Segment> parent, const TDuration &t) { return alloc_for_parent<Rest>(parent, t); }

Rest *Factory::copy_rest(const Rest &src, bool link) { return alloc_copy<Rest>(src, link); }

CREATE_ITEM_IMPL(Segment, DummyParentOr<Measure>, create_segment)

Segment *Factory::create_segment(DummyParentOr<Measure> parent, SegmentType type, const Fraction &t) {
    return alloc_for_parent<Segment>(parent, type, t);
}

CREATE_ITEM_IMPL(Slur, DummyParentOr<EngravingItem>, create_slur)

CREATE_ITEM_IMPL(Spacer, DummyParentOr<Measure>, create_spacer)

Staff *Factory::create_staff(Part *parent) {
    Staff *staff = alloc_for_parent<Staff>(parent);
    staff->set_part(parent);
    return staff;
}

CREATE_ITEM_IMPL(StaffState, DummyParentOr<EngravingItem>, create_staff_state)

CREATE_ITEM_IMPL(StaffTypeChange, DummyParentOr<MeasureBase>, create_staff_type_change)

StaffText *Factory::create_staff_text(DummyParentOr<Segment> parent, TextStyleType text_style_type) {
    return alloc_for_parent<StaffText>(parent, text_style_type);
}

StaveSharingLabel *Factory::create_stave_sharing_label(DummyParentOr<Segment> parent, TextStyleType text_style_type) {
    return alloc_for_parent<StaveSharingLabel>(parent, text_style_type);
}

CREATE_ITEM_IMPL(SoundFlag, DummyParentOr<EngravingItem>, create_sound_flag)

CREATE_ITEM_IMPL(Expression, DummyParentOr<Segment>, create_expression)

CREATE_ITEM_IMPL(RehearsalMark, DummyParentOr<Segment>, create_rehearsal_mark)

CREATE_ITEM_IMPL(System, Score *, create_system)
CREATE_ITEM_IMPL(SystemDivider, DummyParentOr<System>, create_system_divider)
CREATE_ITEM_IMPL(InstrumentName, DummyParentOr<System>, create_instrument_name)

SystemText *Factory::create_system_text(DummyParentOr<Segment> parent, TextStyleType text_style_type, ElementType type) {
    LOIA_DEBUG_ASSERT(type == ElementType::SYSTEM_TEXT);
    return alloc_for_parent<SystemText>(parent, text_style_type, type);
}

CREATE_ITEM_IMPL(TappingText, Tapping *, create_tapping_text)

CREATE_ITEM_IMPL(InstrumentChange, DummyParentOr<Segment>, create_instrument_change)

InstrumentChange *Factory::create_instrument_change(DummyParentOr<Segment> parent, const Instrument &instrument) {
    EngravingObject *parent_obj = parent;
    Score *sc = parent_obj ? parent_obj->score() : nullptr;
    const bool is_layout = EngravingObject::is_layout_owned_at_birth(ElementType::INSTRUMENT_CHANGE, parent_obj, sc);
    return alloc_dom_with<InstrumentChange>(sc, is_layout, [&](void *mem) {
        return mem ? ::new (mem) InstrumentChange(instrument, parent) : new InstrumentChange(instrument, parent);
    });
}

CREATE_ITEM_IMPL(Sticking, DummyParentOr<Segment>, create_sticking)

CREATE_ITEM_IMPL(Fingering, DummyParentOr<Note>, create_fingering)

Fingering *Factory::create_fingering(DummyParentOr<Note> parent, TextStyleType text_style_type) {
    return alloc_for_parent<Fingering>(parent, text_style_type);
}

CREATE_ITEM_IMPL(Harmony, DummyParentOr<EngravingItem>, create_harmony)

CREATE_ITEM_IMPL(TempoText, DummyParentOr<Segment>, create_tempo_text)

Text *Factory::create_text(DummyParentOr<EngravingItem> parent, TextStyleType tid) { return alloc_for_parent<Text>(parent, tid); }

COPY_ITEM_IMPL(Text, copy_text)

CREATE_ITEM_IMPL(Tie, DummyParentOr<EngravingItem>, create_tie)

Tie *Factory::copy_tie(const Tie &src) {
    if (src.is_laissez_vib()) {
        return alloc_copy<LaissezVib>(*to_laissez_vib(&src));
    }
    return alloc_copy<Tie>(src);
}

CREATE_ITEM_IMPL(TimeSig, DummyParentOr<Segment>, create_time_sig)
COPY_ITEM_IMPL(TimeSig, copy_time_sig)

CREATE_ITEM_IMPL(TremoloTwoChord, DummyParentOr<Chord>, create_tremolo_two_chord)
COPY_ITEM_IMPL(TremoloTwoChord, copy_tremolo_two_chord)

CREATE_ITEM_IMPL(TremoloSingleChord, DummyParentOr<Chord>, create_tremolo_single_chord)
COPY_ITEM_IMPL(TremoloSingleChord, copy_tremolo_single_chord)

CREATE_ITEM_IMPL(TremoloBar, DummyParentOr<EngravingItem>, create_tremolo_bar)

CREATE_ITEM_IMPL(Tuplet, DummyParentOr<Measure>, create_tuplet)
COPY_ITEM_IMPL(Tuplet, copy_tuplet)

CREATE_ITEM_IMPL(Hairpin, DummyParentOr<EngravingItem>, create_hairpin)

CREATE_ITEM_IMPL(HammerOnPullOff, DummyParentOr<EngravingItem>, create_hammer_on_pull_off)

CREATE_ITEM_IMPL(Glissando, DummyParentOr<EngravingItem>, create_glissando)

CREATE_ITEM_IMPL(GuitarBend, DummyParentOr<Note>, create_guitar_bend)

CREATE_ITEM_IMPL(Jump, DummyParentOr<Measure>, create_jump)

CREATE_ITEM_IMPL(Trill, DummyParentOr<EngravingItem>, create_trill)

TripletFeel *Factory::create_triplet_feel(DummyParentOr<Segment> parent, TripletFeelType type) {
    return alloc_for_parent<TripletFeel>(parent, type);
}

CREATE_ITEM_IMPL(Vibrato, DummyParentOr<EngravingItem>, create_vibrato)

CREATE_ITEM_IMPL(TextLine, DummyParentOr<EngravingItem>, create_text_line)

CREATE_ITEM_IMPL(Ottava, DummyParentOr<EngravingItem>, create_ottava)

CREATE_ITEM_IMPL(LetRing, DummyParentOr<EngravingItem>, create_let_ring)

CREATE_ITEM_IMPL(Marker, DummyParentOr<EngravingItem>, create_marker)

Marker *Factory::create_marker(DummyParentOr<EngravingItem> parent, TextStyleType tid) { return alloc_for_parent<Marker>(parent, tid); }

CREATE_ITEM_IMPL(GradualTempoChange, DummyParentOr<EngravingItem>, create_gradual_tempo_change)

CREATE_ITEM_IMPL(PalmMute, DummyParentOr<EngravingItem>, create_palm_mute)

CREATE_ITEM_IMPL(WhammyBar, DummyParentOr<EngravingItem>, create_whammy_bar)

CREATE_ITEM_IMPL(Rasgueado, DummyParentOr<EngravingItem>, create_rasgueado)

CREATE_ITEM_IMPL(HarmonicMark, DummyParentOr<EngravingItem>, create_harmonic_mark)

CREATE_ITEM_IMPL(PickScrape, DummyParentOr<EngravingItem>, create_pick_scrape)

CREATE_ITEM_IMPL(Volta, DummyParentOr<EngravingItem>, create_volta)

CREATE_ITEM_IMPL(Pedal, DummyParentOr<EngravingItem>, create_pedal)

CREATE_ITEM_IMPL(Dynamic, DummyParentOr<Segment>, create_dynamic)

CREATE_ITEM_IMPL(MMRest, DummyParentOr<Segment>, create_mm_rest)

MMRest *Factory::copy_mm_rest(const MMRest &src, bool link) { return alloc_copy<MMRest>(src, link); }

CREATE_ITEM_IMPL(VBox, Score *, create_v_box)

VBox *Factory::create_title_v_box(Score *parent) {
    VBox *b = alloc_for_parent<VBox>(parent);
    b->set_size_is_spatium_dependent(false);
    b->set_tick(Fraction(0, 1));

    return b;
}

CREATE_ITEM_IMPL(HBox, Score *, create_h_box)

CREATE_ITEM_IMPL(TBox, Score *, create_t_box)

CREATE_ITEM_IMPL(FBox, Score *, create_f_box)

Image *Factory::create_image(DummyParentOr<EngravingItem> parent) { return alloc_for_parent<Image>(parent); }

CREATE_ITEM_IMPL(Symbol, DummyParentOr<EngravingItem>, create_symbol)
CREATE_ITEM_IMPL(FSymbol, DummyParentOr<EngravingItem>, create_f_symbol)

CREATE_ITEM_IMPL(PlayCountText, DummyParentOr<Segment>, create_play_count_text)

PlayTechAnnotation *Factory::create_play_tech_annotation(DummyParentOr<Segment> parent, PlayingTechniqueType technique_type,
                                                         TextStyleType style_type) {
    return alloc_for_parent<PlayTechAnnotation>(parent, technique_type, style_type);
}

CREATE_ITEM_IMPL(Capo, DummyParentOr<Segment>, create_capo)

CREATE_ITEM_IMPL(TimeTickAnchor, DummyParentOr<Segment>, create_time_tick_anchor)

CREATE_ITEM_IMPL(Parenthesis, DummyParentOr<EngravingItem>, create_parenthesis);
COPY_ITEM_IMPL(Parenthesis, copy_parenthesis)
