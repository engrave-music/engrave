/* SPDX-License-Identifier: GPL-3.0-only */

#include "propertydispatch.h"

#include <loia/array.h>
#include <loia/traits.h>
#include <loia/types.h>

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
#include "bracket.h"
#include "bracketitem.h"
#include "breath.h"
#include "capo.h"
#include "chord.h"
#include "chordbracket.h"
#include "chordline.h"
#include "clef.h"
#include "deadslapped.h"
#include "dummyparent.h"
#include "dynamic.h"
#include "engravingobject.h"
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
#include "hook.h"
#include "image.h"
#include "instrchange.h"
#include "instrumentname.h"
#include "jianpudurationline.h"
#include "jianpuoctavedot.h"
#include "jump.h"
#include "keysig.h"
#include "laissezvib.h"
#include "layoutbreak.h"
#include "ledgerline.h"
#include "letring.h"
#include "lyrics.h"
#include "marker.h"
#include "measure.h"
#include "measurenumber.h"
#include "measurerepeat.h"
#include "mmrest.h"
#include "mmrestrange.h"
#include "note.h"
#include "notedot.h"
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
#include "rootitem.h"
#include "score.h"
#include "segment.h"
#include "sharedpart.h"
#include "slur.h"
#include "soundflag.h"
#include "spacer.h"
#include "staff.h"
#include "stafflines.h"
#include "staffstate.h"
#include "stafftext.h"
#include "stafftypechange.h"
#include "stavesharinglabel.h"
#include "stem.h"
#include "stemslash.h"
#include "sticking.h"
#include "stringtunings.h"
#include "symbol.h"
#include "system.h"
#include "systemdivider.h"
#include "systemtext.h"
#include "tabdurationsymbol.h"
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
#include "vibrato.h"
#include "volta.h"
#include "whammybar.h"

namespace mu::engraving {

struct PropertyDispatch::Impl {
    static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);

    struct Entry {
        EngravingObject *(*property_delegate)(const EngravingObject &, Pid);
        PropertyValue (*get_property)(const EngravingObject &, Pid);
        bool (*set_property)(EngravingObject &, Pid, const PropertyValue &);
        PropertyValue (*property_default)(const EngravingObject &, Pid);
        Sid (*get_property_style)(const EngravingObject &, Pid);
    };

    template <typename T>
    static constexpr Entry make_entry() noexcept {
        static_assert(loia::is_base_of_v<EngravingObject, T>);
        return {
            +[](const EngravingObject &o, Pid p) -> EngravingObject * { return static_cast<const T &>(o).T::property_delegate_impl(p); },
            +[](const EngravingObject &o, Pid p) -> PropertyValue { return static_cast<const T &>(o).T::get_property_impl(p); },
            +[](EngravingObject &o, Pid p, const PropertyValue &v) -> bool { return static_cast<T &>(o).T::set_property_impl(p, v); },
            +[](const EngravingObject &o, Pid p) -> PropertyValue { return static_cast<const T &>(o).T::property_default_impl(p); },
            +[](const EngravingObject &o, Pid p) -> Sid { return static_cast<const T &>(o).T::get_property_style_impl(p); },
        };
    }

    template <typename T>
    static constexpr void bind(loia::Array<Entry, 256> &table, loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) throw "ElementType out of range in PropertyDispatch";
        if (seen[idx]) throw "duplicate ElementType in PropertyDispatch";
        seen[idx] = true;
        table[idx] = make_entry<T>();
    }

    static constexpr void bind_sentinel(loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) throw "sentinel ElementType out of range in PropertyDispatch";
        if (seen[idx]) throw "duplicate ElementType in PropertyDispatch";
        seen[idx] = true;
    }

    static constexpr loia::Array<Entry, 256> make_table() {
        loia::Array<Entry, 256> result{};
        result.fill(make_entry<EngravingObject>());
        loia::Array<bool, 256> seen{};

        bind_sentinel(seen, ElementType::INVALID);
        bind<BracketItem>(result, seen, ElementType::BRACKET_ITEM);
        bind<Part>(result, seen, ElementType::PART);
        bind<SharedPart>(result, seen, ElementType::SHARED_PART);
        bind<Staff>(result, seen, ElementType::STAFF);
        bind<Score>(result, seen, ElementType::SCORE);
        bind<Text>(result, seen, ElementType::TEXT);
        bind<LayoutBreak>(result, seen, ElementType::LAYOUT_BREAK);
        bind<MeasureNumber>(result, seen, ElementType::MEASURE_NUMBER);
        bind<MMRestRange>(result, seen, ElementType::MMREST_RANGE);
        bind<InstrumentName>(result, seen, ElementType::INSTRUMENT_NAME);
        bind<BarLine>(result, seen, ElementType::BAR_LINE);
        bind<StaffLines>(result, seen, ElementType::STAFF_LINES);
        bind<SystemDivider>(result, seen, ElementType::SYSTEM_DIVIDER);
        bind<Slur>(result, seen, ElementType::SLUR);
        bind<SlurSegment>(result, seen, ElementType::SLUR_SEGMENT);
        bind<Tie>(result, seen, ElementType::TIE);
        bind<TieSegment>(result, seen, ElementType::TIE_SEGMENT);
        bind<LaissezVib>(result, seen, ElementType::LAISSEZ_VIB);
        bind<LaissezVibSegment>(result, seen, ElementType::LAISSEZ_VIB_SEGMENT);
        bind<PartialTie>(result, seen, ElementType::PARTIAL_TIE);
        bind<PartialTieSegment>(result, seen, ElementType::PARTIAL_TIE_SEGMENT);
        bind<StemSlash>(result, seen, ElementType::STEM_SLASH);
        bind<Arpeggio>(result, seen, ElementType::ARPEGGIO);
        bind<ChordBracket>(result, seen, ElementType::CHORD_BRACKET);
        bind<Accidental>(result, seen, ElementType::ACCIDENTAL);
        bind<LedgerLine>(result, seen, ElementType::LEDGER_LINE);
        bind<Stem>(result, seen, ElementType::STEM);
        bind<Hook>(result, seen, ElementType::HOOK);
        bind<Note>(result, seen, ElementType::NOTE);
        bind<Clef>(result, seen, ElementType::CLEF);
        bind<KeySig>(result, seen, ElementType::KEYSIG);
        bind<Ambitus>(result, seen, ElementType::AMBITUS);
        bind<TimeSig>(result, seen, ElementType::TIMESIG);
        bind<Rest>(result, seen, ElementType::REST);
        bind<MMRest>(result, seen, ElementType::MMREST);
        bind<DeadSlapped>(result, seen, ElementType::DEAD_SLAPPED);
        bind<Symbol>(result, seen, ElementType::SYMBOL);
        bind<Breath>(result, seen, ElementType::BREATH);
        bind<MeasureRepeat>(result, seen, ElementType::MEASURE_REPEAT);
        bind<Articulation>(result, seen, ElementType::ARTICULATION);
        bind<Ornament>(result, seen, ElementType::ORNAMENT);
        bind<Fermata>(result, seen, ElementType::FERMATA);
        bind<ChordLine>(result, seen, ElementType::CHORDLINE);
        bind<Dynamic>(result, seen, ElementType::DYNAMIC);
        bind<Expression>(result, seen, ElementType::EXPRESSION);
        bind<Beam>(result, seen, ElementType::BEAM);
        bind<Lyrics>(result, seen, ElementType::LYRICS);
        bind<FiguredBass>(result, seen, ElementType::FIGURED_BASS);
        bind<FiguredBassItem>(result, seen, ElementType::FIGURED_BASS_ITEM);
        bind<Marker>(result, seen, ElementType::MARKER);
        bind<Jump>(result, seen, ElementType::JUMP);
        bind<Fingering>(result, seen, ElementType::FINGERING);
        bind<Tuplet>(result, seen, ElementType::TUPLET);
        bind<TempoText>(result, seen, ElementType::TEMPO_TEXT);
        bind<StaffText>(result, seen, ElementType::STAFF_TEXT);
        bind<SystemText>(result, seen, ElementType::SYSTEM_TEXT);
        bind<StaveSharingLabel>(result, seen, ElementType::STAVE_SHARING_LABEL);
        bind<SoundFlag>(result, seen, ElementType::SOUND_FLAG);
        bind<PlayCountText>(result, seen, ElementType::PLAY_COUNT_TEXT);
        bind<PlayTechAnnotation>(result, seen, ElementType::PLAYTECH_ANNOTATION);
        bind<Capo>(result, seen, ElementType::CAPO);
        bind<StringTunings>(result, seen, ElementType::STRING_TUNINGS);
        bind<TripletFeel>(result, seen, ElementType::TRIPLET_FEEL);
        bind<RehearsalMark>(result, seen, ElementType::REHEARSAL_MARK);
        bind<InstrumentChange>(result, seen, ElementType::INSTRUMENT_CHANGE);
        bind<StaffTypeChange>(result, seen, ElementType::STAFFTYPE_CHANGE);
        bind<FretDiagram>(result, seen, ElementType::FRET_DIAGRAM);
        bind<Harmony>(result, seen, ElementType::HARMONY);
        bind<HarpPedalDiagram>(result, seen, ElementType::HARP_DIAGRAM);
        bind<Bend>(result, seen, ElementType::BEND);
        bind<TremoloBar>(result, seen, ElementType::TREMOLOBAR);
        bind<Volta>(result, seen, ElementType::VOLTA);
        bind<VoltaSegment>(result, seen, ElementType::VOLTA_SEGMENT);
        bind<Hairpin>(result, seen, ElementType::HAIRPIN);
        bind<HairpinSegment>(result, seen, ElementType::HAIRPIN_SEGMENT);
        bind<Ottava>(result, seen, ElementType::OTTAVA);
        bind<OttavaSegment>(result, seen, ElementType::OTTAVA_SEGMENT);
        bind<Trill>(result, seen, ElementType::TRILL);
        bind<TrillSegment>(result, seen, ElementType::TRILL_SEGMENT);
        bind<LetRing>(result, seen, ElementType::LET_RING);
        bind<LetRingSegment>(result, seen, ElementType::LET_RING_SEGMENT);
        bind<GradualTempoChange>(result, seen, ElementType::GRADUAL_TEMPO_CHANGE);
        bind<GradualTempoChangeSegment>(result, seen, ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT);
        bind<Vibrato>(result, seen, ElementType::VIBRATO);
        bind<VibratoSegment>(result, seen, ElementType::VIBRATO_SEGMENT);
        bind<PalmMute>(result, seen, ElementType::PALM_MUTE);
        bind<PalmMuteSegment>(result, seen, ElementType::PALM_MUTE_SEGMENT);
        bind<WhammyBar>(result, seen, ElementType::WHAMMY_BAR);
        bind<WhammyBarSegment>(result, seen, ElementType::WHAMMY_BAR_SEGMENT);
        bind<Rasgueado>(result, seen, ElementType::RASGUEADO);
        bind<RasgueadoSegment>(result, seen, ElementType::RASGUEADO_SEGMENT);
        bind<HarmonicMark>(result, seen, ElementType::HARMONIC_MARK);
        bind<HarmonicMarkSegment>(result, seen, ElementType::HARMONIC_MARK_SEGMENT);
        bind<PickScrape>(result, seen, ElementType::PICK_SCRAPE);
        bind<PickScrapeSegment>(result, seen, ElementType::PICK_SCRAPE_SEGMENT);
        bind<TextLine>(result, seen, ElementType::TEXTLINE);
        bind<TextLineSegment>(result, seen, ElementType::TEXTLINE_SEGMENT);
        bind<Pedal>(result, seen, ElementType::PEDAL);
        bind<PedalSegment>(result, seen, ElementType::PEDAL_SEGMENT);
        bind<LyricsLine>(result, seen, ElementType::LYRICSLINE);
        bind<LyricsLineSegment>(result, seen, ElementType::LYRICSLINE_SEGMENT);
        bind<PartialLyricsLine>(result, seen, ElementType::PARTIAL_LYRICSLINE);
        bind<PartialLyricsLineSegment>(result, seen, ElementType::PARTIAL_LYRICSLINE_SEGMENT);
        bind<Glissando>(result, seen, ElementType::GLISSANDO);
        bind<GlissandoSegment>(result, seen, ElementType::GLISSANDO_SEGMENT);
        bind<NoteLine>(result, seen, ElementType::NOTELINE);
        bind<NoteLineSegment>(result, seen, ElementType::NOTELINE_SEGMENT);
        bind<Spacer>(result, seen, ElementType::SPACER);
        bind<StaffState>(result, seen, ElementType::STAFF_STATE);
        bind<NoteHead>(result, seen, ElementType::NOTEHEAD);
        bind<NoteDot>(result, seen, ElementType::NOTEDOT);
        bind<Image>(result, seen, ElementType::IMAGE);
        bind<Measure>(result, seen, ElementType::MEASURE);
        bind<TabDurationSymbol>(result, seen, ElementType::TAB_DURATION_SYMBOL);
        bind<FSymbol>(result, seen, ElementType::FSYMBOL);
        bind<Page>(result, seen, ElementType::PAGE);
        bind_sentinel(seen, ElementType::TEXTLINE_BASE);
        bind<Bracket>(result, seen, ElementType::BRACKET);
        bind<Segment>(result, seen, ElementType::SEGMENT);
        bind<System>(result, seen, ElementType::SYSTEM);
        bind<Chord>(result, seen, ElementType::CHORD);
        bind<HBox>(result, seen, ElementType::HBOX);
        bind<VBox>(result, seen, ElementType::VBOX);
        bind<TBox>(result, seen, ElementType::TBOX);
        bind<FBox>(result, seen, ElementType::FBOX);
        bind<BagpipeEmbellishment>(result, seen, ElementType::BAGPIPE_EMBELLISHMENT);
        bind<Sticking>(result, seen, ElementType::STICKING);
        bind<GraceNotesGroup>(result, seen, ElementType::GRACE_NOTES_GROUP);
        bind<GuitarBend>(result, seen, ElementType::GUITAR_BEND);
        bind<GuitarBendSegment>(result, seen, ElementType::GUITAR_BEND_SEGMENT);
        bind<GuitarBendHold>(result, seen, ElementType::GUITAR_BEND_HOLD);
        bind<GuitarBendHoldSegment>(result, seen, ElementType::GUITAR_BEND_HOLD_SEGMENT);
        bind<GuitarBendText>(result, seen, ElementType::GUITAR_BEND_TEXT);
        bind<TremoloTwoChord>(result, seen, ElementType::TREMOLO_TWOCHORD);
        bind<TremoloSingleChord>(result, seen, ElementType::TREMOLO_SINGLECHORD);
        bind<TimeTickAnchor>(result, seen, ElementType::TIME_TICK_ANCHOR);
        bind<Parenthesis>(result, seen, ElementType::PARENTHESIS);
        bind<HammerOnPullOff>(result, seen, ElementType::HAMMER_ON_PULL_OFF);
        bind<HammerOnPullOffSegment>(result, seen, ElementType::HAMMER_ON_PULL_OFF_SEGMENT);
        bind<HammerOnPullOffText>(result, seen, ElementType::HAMMER_ON_PULL_OFF_TEXT);
        bind<Tapping>(result, seen, ElementType::TAPPING);
        bind<TappingHalfSlur>(result, seen, ElementType::TAPPING_HALF_SLUR);
        bind<TappingHalfSlurSegment>(result, seen, ElementType::TAPPING_HALF_SLUR_SEGMENT);
        bind<TappingText>(result, seen, ElementType::TAPPING_TEXT);
        bind<JianpuOctaveDot>(result, seen, ElementType::JIANPU_OCTAVE_DOT);
        bind<JianpuDurationLine>(result, seen, ElementType::JIANPU_DURATION_LINE);
        bind<RootItem>(result, seen, ElementType::ROOT_ITEM);
        bind<DummyParent>(result, seen, ElementType::DUMMY);

        for (loia::usize i = 0; i < tot_element_types; ++i) {
            if (!seen[i]) throw "missing ElementType in PropertyDispatch";
        }
        return result;
    }

    static const loia::Array<Entry, 256> table;
};

constinit const loia::Array<PropertyDispatch::Impl::Entry, 256> PropertyDispatch::Impl::table = PropertyDispatch::Impl::make_table();

EngravingObject *PropertyDispatch::property_delegate(const EngravingObject &obj, Pid id) {
    return Impl::table[static_cast<unsigned char>(obj.type())].property_delegate(obj, id);
}

PropertyValue PropertyDispatch::get_property(const EngravingObject &obj, Pid id) {
    return Impl::table[static_cast<unsigned char>(obj.type())].get_property(obj, id);
}

bool PropertyDispatch::set_property(EngravingObject &obj, Pid id, const PropertyValue &v) {
    return Impl::table[static_cast<unsigned char>(obj.type())].set_property(obj, id, v);
}

PropertyValue PropertyDispatch::property_default(const EngravingObject &obj, Pid id) {
    return Impl::table[static_cast<unsigned char>(obj.type())].property_default(obj, id);
}

Sid PropertyDispatch::get_property_style(const EngravingObject &obj, Pid id) {
    return Impl::table[static_cast<unsigned char>(obj.type())].get_property_style(obj, id);
}

} // namespace mu::engraving
