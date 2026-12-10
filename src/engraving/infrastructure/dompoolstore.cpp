/* SPDX-License-Identifier: GPL-3.0-only */

#include <loia/array.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "../dom/masterscore.h"
#include "dompoolstore_impl.h"

namespace mu::engraving {
namespace {

template <typename T>
constexpr void check_pool_type(loia::Array<bool, 256> &seen, ElementType type) {
    static_assert(loia::is_base_of_v<EngravingObject, T>);
    static_assert(!__is_polymorphic(T));
    static_assert(alignof(T) >= 8 && sizeof(T) % 8 == 0);
    const auto idx = static_cast<unsigned char>(type);
    if (idx >= tot_element_types) loia::consteval_fail("ElementType out of range in DomPoolStore");
    if (seen[idx]) loia::consteval_fail("duplicate ElementType in DomPoolStore");
    seen[idx] = true;
}

constexpr void bind_sentinel(loia::Array<bool, 256> &seen, ElementType type) {
    const auto idx = static_cast<unsigned char>(type);
    if (idx >= tot_element_types) loia::consteval_fail("sentinel ElementType out of range in DomPoolStore");
    if (seen[idx]) loia::consteval_fail("duplicate ElementType in DomPoolStore");
    seen[idx] = true;
}

template <typename... Entries>
constexpr void check_pool_types(loia::Array<bool, 256> &seen, DomPoolRegistry<Entries...> *) {
    (check_pool_type<typename Entries::Type>(seen, Entries::type), ...);
}

consteval bool validate_pool_registry() {
    loia::Array<bool, 256> seen{};

    bind_sentinel(seen, ElementType::INVALID);
    bind_sentinel(seen, ElementType::SCORE);
    bind_sentinel(seen, ElementType::STAFF_LINES);
    bind_sentinel(seen, ElementType::SLUR_SEGMENT);
    bind_sentinel(seen, ElementType::TIE_SEGMENT);
    bind_sentinel(seen, ElementType::LAISSEZ_VIB_SEGMENT);
    bind_sentinel(seen, ElementType::PARTIAL_TIE_SEGMENT);
    bind_sentinel(seen, ElementType::STEM_SLASH);
    bind_sentinel(seen, ElementType::LEDGER_LINE);
    bind_sentinel(seen, ElementType::STEM);
    bind_sentinel(seen, ElementType::HOOK);
    bind_sentinel(seen, ElementType::VOLTA_SEGMENT);
    bind_sentinel(seen, ElementType::HAIRPIN_SEGMENT);
    bind_sentinel(seen, ElementType::OTTAVA_SEGMENT);
    bind_sentinel(seen, ElementType::TRILL_SEGMENT);
    bind_sentinel(seen, ElementType::LET_RING_SEGMENT);
    bind_sentinel(seen, ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT);
    bind_sentinel(seen, ElementType::VIBRATO_SEGMENT);
    bind_sentinel(seen, ElementType::PALM_MUTE_SEGMENT);
    bind_sentinel(seen, ElementType::WHAMMY_BAR_SEGMENT);
    bind_sentinel(seen, ElementType::RASGUEADO_SEGMENT);
    bind_sentinel(seen, ElementType::HARMONIC_MARK_SEGMENT);
    bind_sentinel(seen, ElementType::PICK_SCRAPE_SEGMENT);
    bind_sentinel(seen, ElementType::TEXTLINE_SEGMENT);
    bind_sentinel(seen, ElementType::PEDAL_SEGMENT);
    bind_sentinel(seen, ElementType::LYRICSLINE_SEGMENT);
    bind_sentinel(seen, ElementType::PARTIAL_LYRICSLINE_SEGMENT);
    bind_sentinel(seen, ElementType::GLISSANDO_SEGMENT);
    bind_sentinel(seen, ElementType::NOTELINE_SEGMENT);
    bind_sentinel(seen, ElementType::NOTEDOT);
    bind_sentinel(seen, ElementType::TAB_DURATION_SYMBOL);
    bind_sentinel(seen, ElementType::TEXTLINE_BASE);
    bind_sentinel(seen, ElementType::BRACKET);
    bind_sentinel(seen, ElementType::GRACE_NOTES_GROUP);
    bind_sentinel(seen, ElementType::GUITAR_BEND_SEGMENT);
    bind_sentinel(seen, ElementType::GUITAR_BEND_HOLD);
    bind_sentinel(seen, ElementType::GUITAR_BEND_HOLD_SEGMENT);
    bind_sentinel(seen, ElementType::GUITAR_BEND_TEXT);
    bind_sentinel(seen, ElementType::HAMMER_ON_PULL_OFF_SEGMENT);
    bind_sentinel(seen, ElementType::HAMMER_ON_PULL_OFF_TEXT);
    bind_sentinel(seen, ElementType::TAPPING_HALF_SLUR);
    bind_sentinel(seen, ElementType::TAPPING_HALF_SLUR_SEGMENT);
    bind_sentinel(seen, ElementType::JIANPU_OCTAVE_DOT);
    bind_sentinel(seen, ElementType::JIANPU_DURATION_LINE);

    check_pool_types(seen, static_cast<PooledDomTypes *>(nullptr));

    if (PooledDomTypes::size != 105) loia::consteval_fail("DomPoolStore concrete type count drifted from 105");

    for (loia::usize i = 0; i < tot_element_types; ++i) {
        if (!seen[i]) loia::consteval_fail("missing ElementType in DomPoolStore");
    }
    return true;
}

static_assert(validate_pool_registry());

} // namespace

template <typename Entry>
struct DomPoolSnapshotSlot {
    typename TypedDomPool<typename Entry::Type, Entry::chunk_size>::PoolSnapshot snap;
};

template <typename Registry>
struct DomPoolSnapshotSet;

template <typename... Entries>
struct DomPoolSnapshotSet<DomPoolRegistry<Entries...>> : DomPoolSnapshotSlot<Entries>... {};

struct DomPoolSnapshot::Data : DomPoolSnapshotSet<PooledDomTypes> {};

DomPoolSnapshot::DomPoolSnapshot() noexcept = default;

DomPoolSnapshot::DomPoolSnapshot(loia::Box<Data> data) noexcept : data_(loia::move(data)) {}

DomPoolSnapshot::DomPoolSnapshot(DomPoolSnapshot &&) noexcept = default;
DomPoolSnapshot &DomPoolSnapshot::operator=(DomPoolSnapshot &&) noexcept = default;
DomPoolSnapshot::~DomPoolSnapshot() noexcept = default;

DomPoolStore::DomPoolStore(DomPoolKind kind) : pools_(loia::make_box<Pools>(kind == DomPoolKind::LayoutPool)), pool_kind_(kind) {
    LOIA_DEBUG_ASSERT(kind == DomPoolKind::AuthoredPool || kind == DomPoolKind::LayoutPool);
    pools_->for_each_slot(
        [this]<typename Entry>(DomPoolSlot<Entry> &slot) { slot.pool.bind_lookup_view(&views_[static_cast<unsigned char>(Entry::type)]); });
}

DomPoolStore::~DomPoolStore() noexcept = default;

EngravingObject *DomPoolStore::get_object(DomId id) const noexcept {
    if (id.is_null() || id.is_layout_pool() != is_layout_pool()) [[unlikely]] {
        return nullptr;
    }
    return get_object_unchecked(id);
}

EngravingObject *DomPoolStore::get_object_unchecked(DomId id) const noexcept {
    void *raw = views_[static_cast<unsigned char>(id.type())].lookup_raw(id);
    // Every concrete pooled DOM type is non-polymorphic single-inheritance with EngravingObject at offset 0.
    // std::launder / __builtin_launder recovers the live EngravingObject base subobject located at `raw`.
    return raw ? __builtin_launder(reinterpret_cast<EngravingObject *>(raw)) : nullptr;
}

loia::u64 DomPoolStore::total_live() const noexcept {
    loia::u64 sum = 0;
    pools_->for_each_slot([&sum](const auto &slot) { sum += slot.pool.live_count(); });
    return sum;
}

void DomPoolStore::release_all_empty_chunks() noexcept {
    pools_->for_each_slot([](auto &slot) { slot.pool.release_all_chunks(); });
}

DomPoolSnapshot DomPoolStore::capture_snapshot() const {
    LOIA_DEBUG_ASSERT(!is_layout_pool());
    auto data = loia::make_box<DomPoolSnapshot::Data>();
    pools_->for_each_slot([&data]<typename Entry>(const DomPoolSlot<Entry> &slot) {
        static_cast<DomPoolSnapshotSlot<Entry> &>(*data).snap = slot.pool.capture_snapshot();
    });
    return DomPoolSnapshot(loia::move(data));
}

void DomPoolStore::restore_snapshot(DomPoolSnapshot &&snap) {
    LOIA_DEBUG_ASSERT(!is_layout_pool());
    LOIA_DEBUG_ASSERT(snap.data_.has_value());
    DomPoolSnapshot::Data &data = **snap.data_;
    pools_->for_each_slot([&data]<typename Entry>(DomPoolSlot<Entry> &slot) {
        slot.pool.restore_snapshot(loia::move(static_cast<DomPoolSnapshotSlot<Entry> &>(data).snap));
    });
    snap.data_.reset();
}

EngravingObject *resolve_dom_object(const Score *score, DomId id) noexcept {
    if (!score || id.is_null()) [[unlikely]] {
        return nullptr;
    }
    if (id.type() == ElementType::SCORE) [[unlikely]] {
        return score->resolve_score_slot(id);
    }
    const DomPoolStore *pool = id.is_layout_pool() ? score->layout_dom_pool() : score->dom_pool();
    return pool ? pool->get_object_unchecked(id) : nullptr;
}

Score *resolve_dom_score(const Score *score, DomId id) noexcept {
    return score && !id.is_null() && id.type() == ElementType::SCORE ? score->resolve_score_slot(id) : nullptr;
}

MasterScore *resolve_dom_master_score(const Score *score, DomId id) noexcept {
    Score *sc = resolve_dom_score(score, id);
    return sc && sc->is_master() ? static_cast<MasterScore *>(sc) : nullptr;
}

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

} // namespace mu::engraving
