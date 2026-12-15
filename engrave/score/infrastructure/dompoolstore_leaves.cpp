module engrave.engraving.dom:impl_dompoolstore_leaves;

import loia;
import engrave.engraving.types;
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

namespace engrave::score {

template <typename T>
T *resolve_dom_leaf(const Score *score, DomId id) noexcept {
    if (!score) {
        return nullptr;
    }
    const DomPoolStore *pool = id.is_layout_pool() ? score->layout_dom_pool() : score->dom_pool();
    return pool ? pool->get_concrete<T>(id) : nullptr;
}

// Every leaf entry of PooledDomTypes; a missing line shows up as an undefined resolve_dom_leaf<T> at link time.
template Accidental *resolve_dom_leaf<Accidental>(const Score *, DomId) noexcept;
template Ambitus *resolve_dom_leaf<Ambitus>(const Score *, DomId) noexcept;
template BagpipeEmbellishment *resolve_dom_leaf<BagpipeEmbellishment>(const Score *, DomId) noexcept;
template BarLine *resolve_dom_leaf<BarLine>(const Score *, DomId) noexcept;
template Beam *resolve_dom_leaf<Beam>(const Score *, DomId) noexcept;
template Bend *resolve_dom_leaf<Bend>(const Score *, DomId) noexcept;
template BracketItem *resolve_dom_leaf<BracketItem>(const Score *, DomId) noexcept;
template Breath *resolve_dom_leaf<Breath>(const Score *, DomId) noexcept;
template Capo *resolve_dom_leaf<Capo>(const Score *, DomId) noexcept;
template Chord *resolve_dom_leaf<Chord>(const Score *, DomId) noexcept;
template ChordBracket *resolve_dom_leaf<ChordBracket>(const Score *, DomId) noexcept;
template ChordLine *resolve_dom_leaf<ChordLine>(const Score *, DomId) noexcept;
template Clef *resolve_dom_leaf<Clef>(const Score *, DomId) noexcept;
template DeadSlapped *resolve_dom_leaf<DeadSlapped>(const Score *, DomId) noexcept;
template DummyParent *resolve_dom_leaf<DummyParent>(const Score *, DomId) noexcept;
template Dynamic *resolve_dom_leaf<Dynamic>(const Score *, DomId) noexcept;
template Expression *resolve_dom_leaf<Expression>(const Score *, DomId) noexcept;
template FBox *resolve_dom_leaf<FBox>(const Score *, DomId) noexcept;
template Fermata *resolve_dom_leaf<Fermata>(const Score *, DomId) noexcept;
template FiguredBass *resolve_dom_leaf<FiguredBass>(const Score *, DomId) noexcept;
template FiguredBassItem *resolve_dom_leaf<FiguredBassItem>(const Score *, DomId) noexcept;
template Fingering *resolve_dom_leaf<Fingering>(const Score *, DomId) noexcept;
template FretDiagram *resolve_dom_leaf<FretDiagram>(const Score *, DomId) noexcept;
template FSymbol *resolve_dom_leaf<FSymbol>(const Score *, DomId) noexcept;
template Glissando *resolve_dom_leaf<Glissando>(const Score *, DomId) noexcept;
template GradualTempoChange *resolve_dom_leaf<GradualTempoChange>(const Score *, DomId) noexcept;
template GuitarBend *resolve_dom_leaf<GuitarBend>(const Score *, DomId) noexcept;
template Hairpin *resolve_dom_leaf<Hairpin>(const Score *, DomId) noexcept;
template HammerOnPullOff *resolve_dom_leaf<HammerOnPullOff>(const Score *, DomId) noexcept;
template HarmonicMark *resolve_dom_leaf<HarmonicMark>(const Score *, DomId) noexcept;
template Harmony *resolve_dom_leaf<Harmony>(const Score *, DomId) noexcept;
template HarpPedalDiagram *resolve_dom_leaf<HarpPedalDiagram>(const Score *, DomId) noexcept;
template HBox *resolve_dom_leaf<HBox>(const Score *, DomId) noexcept;
template Image *resolve_dom_leaf<Image>(const Score *, DomId) noexcept;
template InstrumentChange *resolve_dom_leaf<InstrumentChange>(const Score *, DomId) noexcept;
template InstrumentName *resolve_dom_leaf<InstrumentName>(const Score *, DomId) noexcept;
template Jump *resolve_dom_leaf<Jump>(const Score *, DomId) noexcept;
template KeySig *resolve_dom_leaf<KeySig>(const Score *, DomId) noexcept;
template LaissezVib *resolve_dom_leaf<LaissezVib>(const Score *, DomId) noexcept;
template LayoutBreak *resolve_dom_leaf<LayoutBreak>(const Score *, DomId) noexcept;
template LetRing *resolve_dom_leaf<LetRing>(const Score *, DomId) noexcept;
template Lyrics *resolve_dom_leaf<Lyrics>(const Score *, DomId) noexcept;
template Marker *resolve_dom_leaf<Marker>(const Score *, DomId) noexcept;
template Measure *resolve_dom_leaf<Measure>(const Score *, DomId) noexcept;
template MeasureNumber *resolve_dom_leaf<MeasureNumber>(const Score *, DomId) noexcept;
template MeasureRepeat *resolve_dom_leaf<MeasureRepeat>(const Score *, DomId) noexcept;
template MMRest *resolve_dom_leaf<MMRest>(const Score *, DomId) noexcept;
template MMRestRange *resolve_dom_leaf<MMRestRange>(const Score *, DomId) noexcept;
template Note *resolve_dom_leaf<Note>(const Score *, DomId) noexcept;
template NoteHead *resolve_dom_leaf<NoteHead>(const Score *, DomId) noexcept;
template NoteLine *resolve_dom_leaf<NoteLine>(const Score *, DomId) noexcept;
template Ornament *resolve_dom_leaf<Ornament>(const Score *, DomId) noexcept;
template Ottava *resolve_dom_leaf<Ottava>(const Score *, DomId) noexcept;
template Page *resolve_dom_leaf<Page>(const Score *, DomId) noexcept;
template PalmMute *resolve_dom_leaf<PalmMute>(const Score *, DomId) noexcept;
template Parenthesis *resolve_dom_leaf<Parenthesis>(const Score *, DomId) noexcept;
template PartialLyricsLine *resolve_dom_leaf<PartialLyricsLine>(const Score *, DomId) noexcept;
template PartialTie *resolve_dom_leaf<PartialTie>(const Score *, DomId) noexcept;
template Pedal *resolve_dom_leaf<Pedal>(const Score *, DomId) noexcept;
template PickScrape *resolve_dom_leaf<PickScrape>(const Score *, DomId) noexcept;
template PlayCountText *resolve_dom_leaf<PlayCountText>(const Score *, DomId) noexcept;
template PlayTechAnnotation *resolve_dom_leaf<PlayTechAnnotation>(const Score *, DomId) noexcept;
template Rasgueado *resolve_dom_leaf<Rasgueado>(const Score *, DomId) noexcept;
template RehearsalMark *resolve_dom_leaf<RehearsalMark>(const Score *, DomId) noexcept;
template RootItem *resolve_dom_leaf<RootItem>(const Score *, DomId) noexcept;
template Segment *resolve_dom_leaf<Segment>(const Score *, DomId) noexcept;
template SharedPart *resolve_dom_leaf<SharedPart>(const Score *, DomId) noexcept;
template SoundFlag *resolve_dom_leaf<SoundFlag>(const Score *, DomId) noexcept;
template Spacer *resolve_dom_leaf<Spacer>(const Score *, DomId) noexcept;
template Staff *resolve_dom_leaf<Staff>(const Score *, DomId) noexcept;
template StaffState *resolve_dom_leaf<StaffState>(const Score *, DomId) noexcept;
template StaffText *resolve_dom_leaf<StaffText>(const Score *, DomId) noexcept;
template StaffTypeChange *resolve_dom_leaf<StaffTypeChange>(const Score *, DomId) noexcept;
template StaveSharingLabel *resolve_dom_leaf<StaveSharingLabel>(const Score *, DomId) noexcept;
template Sticking *resolve_dom_leaf<Sticking>(const Score *, DomId) noexcept;
template StringTunings *resolve_dom_leaf<StringTunings>(const Score *, DomId) noexcept;
template System *resolve_dom_leaf<System>(const Score *, DomId) noexcept;
template SystemDivider *resolve_dom_leaf<SystemDivider>(const Score *, DomId) noexcept;
template Tapping *resolve_dom_leaf<Tapping>(const Score *, DomId) noexcept;
template TappingText *resolve_dom_leaf<TappingText>(const Score *, DomId) noexcept;
template TBox *resolve_dom_leaf<TBox>(const Score *, DomId) noexcept;
template TempoText *resolve_dom_leaf<TempoText>(const Score *, DomId) noexcept;
template Text *resolve_dom_leaf<Text>(const Score *, DomId) noexcept;
template TextLine *resolve_dom_leaf<TextLine>(const Score *, DomId) noexcept;
template TimeSig *resolve_dom_leaf<TimeSig>(const Score *, DomId) noexcept;
template TimeTickAnchor *resolve_dom_leaf<TimeTickAnchor>(const Score *, DomId) noexcept;
template TremoloBar *resolve_dom_leaf<TremoloBar>(const Score *, DomId) noexcept;
template TremoloSingleChord *resolve_dom_leaf<TremoloSingleChord>(const Score *, DomId) noexcept;
template TremoloTwoChord *resolve_dom_leaf<TremoloTwoChord>(const Score *, DomId) noexcept;
template Trill *resolve_dom_leaf<Trill>(const Score *, DomId) noexcept;
template TripletFeel *resolve_dom_leaf<TripletFeel>(const Score *, DomId) noexcept;
template Tuplet *resolve_dom_leaf<Tuplet>(const Score *, DomId) noexcept;
template Vibrato *resolve_dom_leaf<Vibrato>(const Score *, DomId) noexcept;
template Volta *resolve_dom_leaf<Volta>(const Score *, DomId) noexcept;
template WhammyBar *resolve_dom_leaf<WhammyBar>(const Score *, DomId) noexcept;

} // namespace engrave::score
