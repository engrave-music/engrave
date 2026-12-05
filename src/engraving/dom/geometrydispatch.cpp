/* SPDX-License-Identifier: GPL-3.0-only */

#include "geometrydispatch.h"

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
#include "dynamic.h"
#include "engravingitem.h"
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
#include "partialtie.h"
#include "pedal.h"
#include "pickscrape.h"
#include "playcounttext.h"
#include "playtechannotation.h"
#include "rasgueado.h"
#include "rehearsalmark.h"
#include "rest.h"
#include "rootitem.h"
#include "segment.h"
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

struct GeometryDispatch::Impl {
    static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);

    struct Entry {
        double (*mag)(const EngravingItem &);
        void (*trigger_layout)(const EngravingItem &);
        staff_idx_t (*v_staff_idx)(const EngravingItem &);
        Fraction (*tick)(const EngravingItem &);
        Fraction (*rtick)(const EngravingItem &);
        EngravingItem *(*layout_parent)(const EngravingItem &);
        PointF (*page_pos)(const EngravingItem &);
        PointF (*canvas_pos)(const EngravingItem &);
        PlacementV (*placement)(const EngravingItem &);
        EngravingItem *(*element_base)(const EngravingItem &);
        Color (*color)(const EngravingItem &);
        Color (*cur_color)(const EngravingItem &);
        bool (*collect_for_drawing)(const EngravingItem &);
        double (*base_line)(const EngravingItem &);
    };

    static constexpr Entry make_noop_entry() noexcept {
        return {
            +[](const EngravingItem &) -> double { return 1.0; },
            +[](const EngravingItem &) {},
            +[](const EngravingItem &) -> staff_idx_t { return muse::nidx; },
            +[](const EngravingItem &) -> Fraction { return Fraction(0, 1); },
            +[](const EngravingItem &) -> Fraction { return Fraction(0, 1); },
            +[](const EngravingItem &) -> EngravingItem * { return nullptr; },
            +[](const EngravingItem &) -> PointF { return PointF(); },
            +[](const EngravingItem &) -> PointF { return PointF(); },
            +[](const EngravingItem &) -> PlacementV { return PlacementV::BELOW; },
            +[](const EngravingItem &) -> EngravingItem * { return nullptr; },
            +[](const EngravingItem &) -> Color { return Color(); },
            +[](const EngravingItem &) -> Color { return Color(); },
            +[](const EngravingItem &) -> bool { return false; },
            +[](const EngravingItem &) -> double { return 0.0; },
        };
    }

    template <typename T>
    static constexpr Entry make_item_entry() noexcept {
        static_assert(loia::is_base_of_v<EngravingItem, T>);
        return {
            +[](const EngravingItem &i) -> double { return static_cast<const T &>(i).T::mag_impl(); },
            +[](const EngravingItem &i) { static_cast<const T &>(i).T::trigger_layout_impl(); },
            +[](const EngravingItem &i) -> staff_idx_t { return static_cast<const T &>(i).T::v_staff_idx_impl(); },
            +[](const EngravingItem &i) -> Fraction { return static_cast<const T &>(i).T::tick_impl(); },
            +[](const EngravingItem &i) -> Fraction { return static_cast<const T &>(i).T::rtick_impl(); },
            +[](const EngravingItem &i) -> EngravingItem * { return static_cast<const T &>(i).T::layout_parent_impl(); },
            +[](const EngravingItem &i) -> PointF { return static_cast<const T &>(i).T::page_pos_impl(); },
            +[](const EngravingItem &i) -> PointF { return static_cast<const T &>(i).T::canvas_pos_impl(); },
            +[](const EngravingItem &i) -> PlacementV { return static_cast<const T &>(i).T::placement_impl(); },
            +[](const EngravingItem &i) -> EngravingItem * { return static_cast<const T &>(i).T::element_base_impl(); },
            +[](const EngravingItem &i) -> Color { return static_cast<const T &>(i).T::color_impl(); },
            +[](const EngravingItem &i) -> Color { return static_cast<const T &>(i).T::cur_color_impl(); },
            +[](const EngravingItem &i) -> bool { return static_cast<const T &>(i).T::collect_for_drawing_impl(); },
            +[](const EngravingItem &i) -> double { return static_cast<const T &>(i).T::base_line_impl(); },
        };
    }

    template <typename T>
    static constexpr void bind_item(loia::Array<Entry, 256> &table, loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) throw "ElementType out of range in GeometryDispatch";
        if (seen[idx]) throw "duplicate ElementType in GeometryDispatch";
        seen[idx] = true;
        table[idx] = make_item_entry<T>();
    }

    static constexpr void bind_sentinel(loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) throw "sentinel ElementType out of range in GeometryDispatch";
        if (seen[idx]) throw "duplicate ElementType in GeometryDispatch";
        seen[idx] = true;
    }

    static constexpr loia::Array<Entry, 256> make_table() {
        loia::Array<Entry, 256> result{};
        result.fill(make_noop_entry());
        loia::Array<bool, 256> seen{};

        bind_sentinel(seen, ElementType::INVALID);
        bind_item<BracketItem>(result, seen, ElementType::BRACKET_ITEM);
        bind_sentinel(seen, ElementType::PART);
        bind_sentinel(seen, ElementType::SHARED_PART);
        bind_item<Staff>(result, seen, ElementType::STAFF);
        bind_sentinel(seen, ElementType::SCORE);
        bind_item<Text>(result, seen, ElementType::TEXT);
        bind_item<LayoutBreak>(result, seen, ElementType::LAYOUT_BREAK);
        bind_item<MeasureNumber>(result, seen, ElementType::MEASURE_NUMBER);
        bind_item<MMRestRange>(result, seen, ElementType::MMREST_RANGE);
        bind_item<InstrumentName>(result, seen, ElementType::INSTRUMENT_NAME);
        bind_item<BarLine>(result, seen, ElementType::BAR_LINE);
        bind_item<StaffLines>(result, seen, ElementType::STAFF_LINES);
        bind_item<SystemDivider>(result, seen, ElementType::SYSTEM_DIVIDER);
        bind_item<Slur>(result, seen, ElementType::SLUR);
        bind_item<SlurSegment>(result, seen, ElementType::SLUR_SEGMENT);
        bind_item<Tie>(result, seen, ElementType::TIE);
        bind_item<TieSegment>(result, seen, ElementType::TIE_SEGMENT);
        bind_item<LaissezVib>(result, seen, ElementType::LAISSEZ_VIB);
        bind_item<LaissezVibSegment>(result, seen, ElementType::LAISSEZ_VIB_SEGMENT);
        bind_item<PartialTie>(result, seen, ElementType::PARTIAL_TIE);
        bind_item<PartialTieSegment>(result, seen, ElementType::PARTIAL_TIE_SEGMENT);
        bind_item<StemSlash>(result, seen, ElementType::STEM_SLASH);
        bind_item<Arpeggio>(result, seen, ElementType::ARPEGGIO);
        bind_item<ChordBracket>(result, seen, ElementType::CHORD_BRACKET);
        bind_item<Accidental>(result, seen, ElementType::ACCIDENTAL);
        bind_item<LedgerLine>(result, seen, ElementType::LEDGER_LINE);
        bind_item<Stem>(result, seen, ElementType::STEM);
        bind_item<Hook>(result, seen, ElementType::HOOK);
        bind_item<Note>(result, seen, ElementType::NOTE);
        bind_item<Clef>(result, seen, ElementType::CLEF);
        bind_item<KeySig>(result, seen, ElementType::KEYSIG);
        bind_item<Ambitus>(result, seen, ElementType::AMBITUS);
        bind_item<TimeSig>(result, seen, ElementType::TIMESIG);
        bind_item<Rest>(result, seen, ElementType::REST);
        bind_item<MMRest>(result, seen, ElementType::MMREST);
        bind_item<DeadSlapped>(result, seen, ElementType::DEAD_SLAPPED);
        bind_item<Symbol>(result, seen, ElementType::SYMBOL);
        bind_item<Breath>(result, seen, ElementType::BREATH);
        bind_item<MeasureRepeat>(result, seen, ElementType::MEASURE_REPEAT);
        bind_item<Articulation>(result, seen, ElementType::ARTICULATION);
        bind_item<Ornament>(result, seen, ElementType::ORNAMENT);
        bind_item<Fermata>(result, seen, ElementType::FERMATA);
        bind_item<ChordLine>(result, seen, ElementType::CHORDLINE);
        bind_item<Dynamic>(result, seen, ElementType::DYNAMIC);
        bind_item<Expression>(result, seen, ElementType::EXPRESSION);
        bind_item<Beam>(result, seen, ElementType::BEAM);
        bind_item<Lyrics>(result, seen, ElementType::LYRICS);
        bind_item<FiguredBass>(result, seen, ElementType::FIGURED_BASS);
        bind_item<FiguredBassItem>(result, seen, ElementType::FIGURED_BASS_ITEM);
        bind_item<Marker>(result, seen, ElementType::MARKER);
        bind_item<Jump>(result, seen, ElementType::JUMP);
        bind_item<Fingering>(result, seen, ElementType::FINGERING);
        bind_item<Tuplet>(result, seen, ElementType::TUPLET);
        bind_item<TempoText>(result, seen, ElementType::TEMPO_TEXT);
        bind_item<StaffText>(result, seen, ElementType::STAFF_TEXT);
        bind_item<SystemText>(result, seen, ElementType::SYSTEM_TEXT);
        bind_item<StaveSharingLabel>(result, seen, ElementType::STAVE_SHARING_LABEL);
        bind_item<SoundFlag>(result, seen, ElementType::SOUND_FLAG);
        bind_item<PlayCountText>(result, seen, ElementType::PLAY_COUNT_TEXT);
        bind_item<PlayTechAnnotation>(result, seen, ElementType::PLAYTECH_ANNOTATION);
        bind_item<Capo>(result, seen, ElementType::CAPO);
        bind_item<StringTunings>(result, seen, ElementType::STRING_TUNINGS);
        bind_item<TripletFeel>(result, seen, ElementType::TRIPLET_FEEL);
        bind_item<RehearsalMark>(result, seen, ElementType::REHEARSAL_MARK);
        bind_item<InstrumentChange>(result, seen, ElementType::INSTRUMENT_CHANGE);
        bind_item<StaffTypeChange>(result, seen, ElementType::STAFFTYPE_CHANGE);
        bind_item<FretDiagram>(result, seen, ElementType::FRET_DIAGRAM);
        bind_item<Harmony>(result, seen, ElementType::HARMONY);
        bind_item<HarpPedalDiagram>(result, seen, ElementType::HARP_DIAGRAM);
        bind_item<Bend>(result, seen, ElementType::BEND);
        bind_item<TremoloBar>(result, seen, ElementType::TREMOLOBAR);
        bind_item<Volta>(result, seen, ElementType::VOLTA);
        bind_item<VoltaSegment>(result, seen, ElementType::VOLTA_SEGMENT);
        bind_item<Hairpin>(result, seen, ElementType::HAIRPIN);
        bind_item<HairpinSegment>(result, seen, ElementType::HAIRPIN_SEGMENT);
        bind_item<Ottava>(result, seen, ElementType::OTTAVA);
        bind_item<OttavaSegment>(result, seen, ElementType::OTTAVA_SEGMENT);
        bind_item<Trill>(result, seen, ElementType::TRILL);
        bind_item<TrillSegment>(result, seen, ElementType::TRILL_SEGMENT);
        bind_item<LetRing>(result, seen, ElementType::LET_RING);
        bind_item<LetRingSegment>(result, seen, ElementType::LET_RING_SEGMENT);
        bind_item<GradualTempoChange>(result, seen, ElementType::GRADUAL_TEMPO_CHANGE);
        bind_item<GradualTempoChangeSegment>(result, seen, ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT);
        bind_item<Vibrato>(result, seen, ElementType::VIBRATO);
        bind_item<VibratoSegment>(result, seen, ElementType::VIBRATO_SEGMENT);
        bind_item<PalmMute>(result, seen, ElementType::PALM_MUTE);
        bind_item<PalmMuteSegment>(result, seen, ElementType::PALM_MUTE_SEGMENT);
        bind_item<WhammyBar>(result, seen, ElementType::WHAMMY_BAR);
        bind_item<WhammyBarSegment>(result, seen, ElementType::WHAMMY_BAR_SEGMENT);
        bind_item<Rasgueado>(result, seen, ElementType::RASGUEADO);
        bind_item<RasgueadoSegment>(result, seen, ElementType::RASGUEADO_SEGMENT);
        bind_item<HarmonicMark>(result, seen, ElementType::HARMONIC_MARK);
        bind_item<HarmonicMarkSegment>(result, seen, ElementType::HARMONIC_MARK_SEGMENT);
        bind_item<PickScrape>(result, seen, ElementType::PICK_SCRAPE);
        bind_item<PickScrapeSegment>(result, seen, ElementType::PICK_SCRAPE_SEGMENT);
        bind_item<TextLine>(result, seen, ElementType::TEXTLINE);
        bind_item<TextLineSegment>(result, seen, ElementType::TEXTLINE_SEGMENT);
        bind_item<Pedal>(result, seen, ElementType::PEDAL);
        bind_item<PedalSegment>(result, seen, ElementType::PEDAL_SEGMENT);
        bind_item<LyricsLine>(result, seen, ElementType::LYRICSLINE);
        bind_item<LyricsLineSegment>(result, seen, ElementType::LYRICSLINE_SEGMENT);
        bind_item<PartialLyricsLine>(result, seen, ElementType::PARTIAL_LYRICSLINE);
        bind_item<PartialLyricsLineSegment>(result, seen, ElementType::PARTIAL_LYRICSLINE_SEGMENT);
        bind_item<Glissando>(result, seen, ElementType::GLISSANDO);
        bind_item<GlissandoSegment>(result, seen, ElementType::GLISSANDO_SEGMENT);
        bind_item<NoteLine>(result, seen, ElementType::NOTELINE);
        bind_item<NoteLineSegment>(result, seen, ElementType::NOTELINE_SEGMENT);
        bind_item<Spacer>(result, seen, ElementType::SPACER);
        bind_item<StaffState>(result, seen, ElementType::STAFF_STATE);
        bind_item<NoteHead>(result, seen, ElementType::NOTEHEAD);
        bind_item<NoteDot>(result, seen, ElementType::NOTEDOT);
        bind_item<Image>(result, seen, ElementType::IMAGE);
        bind_item<Measure>(result, seen, ElementType::MEASURE);
        bind_item<TabDurationSymbol>(result, seen, ElementType::TAB_DURATION_SYMBOL);
        bind_item<FSymbol>(result, seen, ElementType::FSYMBOL);
        bind_item<Page>(result, seen, ElementType::PAGE);
        bind_sentinel(seen, ElementType::TEXTLINE_BASE);
        bind_item<Bracket>(result, seen, ElementType::BRACKET);
        bind_item<Segment>(result, seen, ElementType::SEGMENT);
        bind_item<System>(result, seen, ElementType::SYSTEM);
        bind_item<Chord>(result, seen, ElementType::CHORD);
        bind_item<HBox>(result, seen, ElementType::HBOX);
        bind_item<VBox>(result, seen, ElementType::VBOX);
        bind_item<TBox>(result, seen, ElementType::TBOX);
        bind_item<FBox>(result, seen, ElementType::FBOX);
        bind_item<BagpipeEmbellishment>(result, seen, ElementType::BAGPIPE_EMBELLISHMENT);
        bind_item<Sticking>(result, seen, ElementType::STICKING);
        bind_item<GraceNotesGroup>(result, seen, ElementType::GRACE_NOTES_GROUP);
        bind_item<GuitarBend>(result, seen, ElementType::GUITAR_BEND);
        bind_item<GuitarBendSegment>(result, seen, ElementType::GUITAR_BEND_SEGMENT);
        bind_item<GuitarBendHold>(result, seen, ElementType::GUITAR_BEND_HOLD);
        bind_item<GuitarBendHoldSegment>(result, seen, ElementType::GUITAR_BEND_HOLD_SEGMENT);
        bind_item<GuitarBendText>(result, seen, ElementType::GUITAR_BEND_TEXT);
        bind_item<TremoloTwoChord>(result, seen, ElementType::TREMOLO_TWOCHORD);
        bind_item<TremoloSingleChord>(result, seen, ElementType::TREMOLO_SINGLECHORD);
        bind_item<TimeTickAnchor>(result, seen, ElementType::TIME_TICK_ANCHOR);
        bind_item<Parenthesis>(result, seen, ElementType::PARENTHESIS);
        bind_item<HammerOnPullOff>(result, seen, ElementType::HAMMER_ON_PULL_OFF);
        bind_item<HammerOnPullOffSegment>(result, seen, ElementType::HAMMER_ON_PULL_OFF_SEGMENT);
        bind_item<HammerOnPullOffText>(result, seen, ElementType::HAMMER_ON_PULL_OFF_TEXT);
        bind_item<Tapping>(result, seen, ElementType::TAPPING);
        bind_item<TappingHalfSlur>(result, seen, ElementType::TAPPING_HALF_SLUR);
        bind_item<TappingHalfSlurSegment>(result, seen, ElementType::TAPPING_HALF_SLUR_SEGMENT);
        bind_item<TappingText>(result, seen, ElementType::TAPPING_TEXT);
        bind_item<JianpuOctaveDot>(result, seen, ElementType::JIANPU_OCTAVE_DOT);
        bind_item<JianpuDurationLine>(result, seen, ElementType::JIANPU_DURATION_LINE);
        bind_item<RootItem>(result, seen, ElementType::ROOT_ITEM);
        bind_sentinel(seen, ElementType::DUMMY);

        for (loia::usize i = 0; i < tot_element_types; ++i) {
            if (!seen[i]) throw "missing ElementType in GeometryDispatch";
        }
        return result;
    }

    static const loia::Array<Entry, 256> table;
};

constinit const loia::Array<GeometryDispatch::Impl::Entry, 256> GeometryDispatch::Impl::table = GeometryDispatch::Impl::make_table();

double GeometryDispatch::mag(const EngravingItem &item) { return Impl::table[static_cast<unsigned char>(item.type())].mag(item); }

void GeometryDispatch::trigger_layout(const EngravingItem &item) {
    Impl::table[static_cast<unsigned char>(item.type())].trigger_layout(item);
}

staff_idx_t GeometryDispatch::v_staff_idx(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].v_staff_idx(item);
}

Fraction GeometryDispatch::tick(const EngravingItem &item) { return Impl::table[static_cast<unsigned char>(item.type())].tick(item); }

Fraction GeometryDispatch::rtick(const EngravingItem &item) { return Impl::table[static_cast<unsigned char>(item.type())].rtick(item); }

EngravingItem *GeometryDispatch::layout_parent(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].layout_parent(item);
}

PointF GeometryDispatch::page_pos(const EngravingItem &item) { return Impl::table[static_cast<unsigned char>(item.type())].page_pos(item); }

PointF GeometryDispatch::canvas_pos(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].canvas_pos(item);
}

PlacementV GeometryDispatch::placement(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].placement(item);
}

EngravingItem *GeometryDispatch::element_base(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].element_base(item);
}

Color GeometryDispatch::color(const EngravingItem &item) { return Impl::table[static_cast<unsigned char>(item.type())].color(item); }

Color GeometryDispatch::cur_color(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].cur_color(item);
}

bool GeometryDispatch::collect_for_drawing(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].collect_for_drawing(item);
}

double GeometryDispatch::base_line(const EngravingItem &item) {
    return Impl::table[static_cast<unsigned char>(item.type())].base_line(item);
}

} // namespace mu::engraving
