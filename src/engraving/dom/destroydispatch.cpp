/* SPDX-License-Identifier: GPL-3.0-only */

#include "destroydispatch.h"

#include <loia/array.h>
#include <loia/assert.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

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
#include "image.h"
#include "instrchange.h"
#include "instrumentname.h"
#include "jump.h"
#include "keysig.h"
#include "laissezvib.h"
#include "layoutbreak.h"
#include "letring.h"
#include "lyrics.h"
#include "marker.h"
#include "masterscore.h"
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
#include "rootitem.h"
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
#include "symbol.h"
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
#include "vibrato.h"
#include "volta.h"
#include "whammybar.h"

namespace mu::engraving {

struct DestroyDispatch::Impl {
    static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);

    using Fn = void (*)(EngravingObject *) noexcept;

    static void invalid_destroy(EngravingObject *) noexcept {
        LOIA_DEBUG_ASSERT(false && "DestroyDispatch::destroy called on invalid ElementType");
        __builtin_trap();
    }

    template <typename T>
    static void destroy_as(EngravingObject *o) noexcept {
        static_assert(loia::is_base_of_v<EngravingObject, T>);
        static_assert(!__is_polymorphic(T));
        static_assert(alignof(T) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__);
        auto *p = static_cast<T *>(o);
        if constexpr (!loia::is_same_v<T, Score> && !loia::is_same_v<T, MasterScore>) {
            const auto kind = o->pool_kind();
            if (kind != EngravingObject::PoolKind::Heap) {
                LOIA_DEBUG_ASSERT(o->dom_id().is_layout_pool() == (kind == EngravingObject::PoolKind::LayoutPool));
                const loia::u32 slot_idx = o->dom_id().index();
                DomPoolStore *pool = nullptr;
                if (kind == EngravingObject::PoolKind::AuthoredPool) {
                    Score *sc = o->score();
                    pool = sc ? sc->dom_pool() : nullptr;
                } else {
                    Score *sc = o->score();
                    auto *lds = sc ? sc->layout_data_store() : nullptr;
                    pool = lds ? &lds->dom_pool() : nullptr;
                }
                LOIA_DEBUG_ASSERT(pool != nullptr);
                if (pool) {
                    pool->destroy<T>(p, slot_idx);
                    return;
                }
                __builtin_trap();
            }
        }
        p->~T();
#if defined(__cpp_sized_deallocation) && __cpp_sized_deallocation >= 201309L
        ::operator delete(p, sizeof(T));
#else
        ::operator delete(p);
#endif
    }

    static void destroy_score(EngravingObject *o) noexcept {
        if (static_cast<Score *>(o)->is_master()) {
            destroy_as<MasterScore>(o);
        } else {
            destroy_as<Score>(o);
        }
    }

    template <typename T>
    static constexpr void bind(loia::Array<Fn, 256> &table, loia::Array<bool, 256> &seen, ElementType type) {
        static_assert(loia::is_base_of_v<EngravingObject, T>);
        static_assert(!__is_polymorphic(T));
        static_assert(alignof(T) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__);
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) loia::consteval_fail("ElementType out of range in DestroyDispatch");
        if (seen[idx]) loia::consteval_fail("duplicate ElementType in DestroyDispatch");
        seen[idx] = true;
        table[idx] = &destroy_as<T>;
    }

    static constexpr void bind_score(loia::Array<Fn, 256> &table, loia::Array<bool, 256> &seen) {
        static_assert(!__is_polymorphic(Score));
        static_assert(!__is_polymorphic(MasterScore));
        static_assert(alignof(Score) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__);
        static_assert(alignof(MasterScore) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__);
        const auto idx = static_cast<unsigned char>(ElementType::SCORE);
        if (idx >= tot_element_types) loia::consteval_fail("ElementType::SCORE out of range in DestroyDispatch");
        if (seen[idx]) loia::consteval_fail("duplicate ElementType in DestroyDispatch");
        seen[idx] = true;
        table[idx] = &destroy_score;
    }

    static constexpr void bind_sentinel(loia::Array<bool, 256> &seen, ElementType type) {
        const auto idx = static_cast<unsigned char>(type);
        if (idx >= tot_element_types) loia::consteval_fail("sentinel ElementType out of range in DestroyDispatch");
        if (seen[idx]) loia::consteval_fail("duplicate ElementType in DestroyDispatch");
        seen[idx] = true;
    }

    static constexpr loia::Array<Fn, 256> make_table() {
        loia::Array<Fn, 256> result{};
        result.fill(&invalid_destroy);
        loia::Array<bool, 256> seen{};

        bind_sentinel(seen, ElementType::INVALID);
        bind<BracketItem>(result, seen, ElementType::BRACKET_ITEM);
        bind<Part>(result, seen, ElementType::PART);
        bind<SharedPart>(result, seen, ElementType::SHARED_PART);
        bind<Staff>(result, seen, ElementType::STAFF);
        bind_score(result, seen);
        bind<Text>(result, seen, ElementType::TEXT);
        bind<LayoutBreak>(result, seen, ElementType::LAYOUT_BREAK);
        bind<MeasureNumber>(result, seen, ElementType::MEASURE_NUMBER);
        bind<MMRestRange>(result, seen, ElementType::MMREST_RANGE);
        bind<InstrumentName>(result, seen, ElementType::INSTRUMENT_NAME);
        bind<BarLine>(result, seen, ElementType::BAR_LINE);
        bind_sentinel(seen, ElementType::STAFF_LINES);
        bind<SystemDivider>(result, seen, ElementType::SYSTEM_DIVIDER);
        bind<Slur>(result, seen, ElementType::SLUR);
        bind_sentinel(seen, ElementType::SLUR_SEGMENT);
        bind<Tie>(result, seen, ElementType::TIE);
        bind_sentinel(seen, ElementType::TIE_SEGMENT);
        bind<LaissezVib>(result, seen, ElementType::LAISSEZ_VIB);
        bind_sentinel(seen, ElementType::LAISSEZ_VIB_SEGMENT);
        bind<PartialTie>(result, seen, ElementType::PARTIAL_TIE);
        bind_sentinel(seen, ElementType::PARTIAL_TIE_SEGMENT);
        bind_sentinel(seen, ElementType::STEM_SLASH);
        bind<Arpeggio>(result, seen, ElementType::ARPEGGIO);
        bind<ChordBracket>(result, seen, ElementType::CHORD_BRACKET);
        bind<Accidental>(result, seen, ElementType::ACCIDENTAL);
        bind_sentinel(seen, ElementType::LEDGER_LINE);
        bind_sentinel(seen, ElementType::STEM);
        bind_sentinel(seen, ElementType::HOOK);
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
        bind_sentinel(seen, ElementType::VOLTA_SEGMENT);
        bind<Hairpin>(result, seen, ElementType::HAIRPIN);
        bind_sentinel(seen, ElementType::HAIRPIN_SEGMENT);
        bind<Ottava>(result, seen, ElementType::OTTAVA);
        bind_sentinel(seen, ElementType::OTTAVA_SEGMENT);
        bind<Trill>(result, seen, ElementType::TRILL);
        bind_sentinel(seen, ElementType::TRILL_SEGMENT);
        bind<LetRing>(result, seen, ElementType::LET_RING);
        bind_sentinel(seen, ElementType::LET_RING_SEGMENT);
        bind<GradualTempoChange>(result, seen, ElementType::GRADUAL_TEMPO_CHANGE);
        bind_sentinel(seen, ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT);
        bind<Vibrato>(result, seen, ElementType::VIBRATO);
        bind_sentinel(seen, ElementType::VIBRATO_SEGMENT);
        bind<PalmMute>(result, seen, ElementType::PALM_MUTE);
        bind_sentinel(seen, ElementType::PALM_MUTE_SEGMENT);
        bind<WhammyBar>(result, seen, ElementType::WHAMMY_BAR);
        bind_sentinel(seen, ElementType::WHAMMY_BAR_SEGMENT);
        bind<Rasgueado>(result, seen, ElementType::RASGUEADO);
        bind_sentinel(seen, ElementType::RASGUEADO_SEGMENT);
        bind<HarmonicMark>(result, seen, ElementType::HARMONIC_MARK);
        bind_sentinel(seen, ElementType::HARMONIC_MARK_SEGMENT);
        bind<PickScrape>(result, seen, ElementType::PICK_SCRAPE);
        bind_sentinel(seen, ElementType::PICK_SCRAPE_SEGMENT);
        bind<TextLine>(result, seen, ElementType::TEXTLINE);
        bind_sentinel(seen, ElementType::TEXTLINE_SEGMENT);
        bind<Pedal>(result, seen, ElementType::PEDAL);
        bind_sentinel(seen, ElementType::PEDAL_SEGMENT);
        bind<LyricsLine>(result, seen, ElementType::LYRICSLINE);
        bind_sentinel(seen, ElementType::LYRICSLINE_SEGMENT);
        bind<PartialLyricsLine>(result, seen, ElementType::PARTIAL_LYRICSLINE);
        bind_sentinel(seen, ElementType::PARTIAL_LYRICSLINE_SEGMENT);
        bind<Glissando>(result, seen, ElementType::GLISSANDO);
        bind_sentinel(seen, ElementType::GLISSANDO_SEGMENT);
        bind<NoteLine>(result, seen, ElementType::NOTELINE);
        bind_sentinel(seen, ElementType::NOTELINE_SEGMENT);
        bind<Spacer>(result, seen, ElementType::SPACER);
        bind<StaffState>(result, seen, ElementType::STAFF_STATE);
        bind<NoteHead>(result, seen, ElementType::NOTEHEAD);
        bind_sentinel(seen, ElementType::NOTEDOT);
        bind<Image>(result, seen, ElementType::IMAGE);
        bind<Measure>(result, seen, ElementType::MEASURE);
        bind_sentinel(seen, ElementType::TAB_DURATION_SYMBOL);
        bind<FSymbol>(result, seen, ElementType::FSYMBOL);
        bind<Page>(result, seen, ElementType::PAGE);
        bind_sentinel(seen, ElementType::TEXTLINE_BASE);
        bind_sentinel(seen, ElementType::BRACKET);
        bind<Segment>(result, seen, ElementType::SEGMENT);
        bind<System>(result, seen, ElementType::SYSTEM);
        bind<Chord>(result, seen, ElementType::CHORD);
        bind<HBox>(result, seen, ElementType::HBOX);
        bind<VBox>(result, seen, ElementType::VBOX);
        bind<TBox>(result, seen, ElementType::TBOX);
        bind<FBox>(result, seen, ElementType::FBOX);
        bind<BagpipeEmbellishment>(result, seen, ElementType::BAGPIPE_EMBELLISHMENT);
        bind<Sticking>(result, seen, ElementType::STICKING);
        bind_sentinel(seen, ElementType::GRACE_NOTES_GROUP);
        bind<GuitarBend>(result, seen, ElementType::GUITAR_BEND);
        bind_sentinel(seen, ElementType::GUITAR_BEND_SEGMENT);
        bind_sentinel(seen, ElementType::GUITAR_BEND_HOLD);
        bind_sentinel(seen, ElementType::GUITAR_BEND_HOLD_SEGMENT);
        bind_sentinel(seen, ElementType::GUITAR_BEND_TEXT);
        bind<TremoloTwoChord>(result, seen, ElementType::TREMOLO_TWOCHORD);
        bind<TremoloSingleChord>(result, seen, ElementType::TREMOLO_SINGLECHORD);
        bind<TimeTickAnchor>(result, seen, ElementType::TIME_TICK_ANCHOR);
        bind<Parenthesis>(result, seen, ElementType::PARENTHESIS);
        bind<HammerOnPullOff>(result, seen, ElementType::HAMMER_ON_PULL_OFF);
        bind_sentinel(seen, ElementType::HAMMER_ON_PULL_OFF_SEGMENT);
        bind_sentinel(seen, ElementType::HAMMER_ON_PULL_OFF_TEXT);
        bind<Tapping>(result, seen, ElementType::TAPPING);
        bind_sentinel(seen, ElementType::TAPPING_HALF_SLUR);
        bind_sentinel(seen, ElementType::TAPPING_HALF_SLUR_SEGMENT);
        bind<TappingText>(result, seen, ElementType::TAPPING_TEXT);
        bind_sentinel(seen, ElementType::JIANPU_OCTAVE_DOT);
        bind_sentinel(seen, ElementType::JIANPU_DURATION_LINE);
        bind<RootItem>(result, seen, ElementType::ROOT_ITEM);
        bind<DummyParent>(result, seen, ElementType::DUMMY);

        for (loia::usize i = 0; i < tot_element_types; ++i) {
            if (!seen[i]) loia::consteval_fail("missing ElementType in DestroyDispatch");
        }
        return result;
    }

    static const loia::Array<Fn, 256> table;
};

constinit const loia::Array<DestroyDispatch::Impl::Fn, 256> DestroyDispatch::Impl::table = DestroyDispatch::Impl::make_table();

void DestroyDispatch::destroy(EngravingObject *o) noexcept {
    if (!o) return;
    Impl::table[static_cast<unsigned char>(o->type())](o);
}

} // namespace mu::engraving
