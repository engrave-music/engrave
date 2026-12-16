module;
#include <loia/macros/assert.h>

module engrave.score.dom;

import loia;
import engrave.score.types;

namespace engrave::score {
namespace {

template <typename T>
constexpr void check_pool_type(loia::Array<bool, 256> &seen, ElementType type) {
    static_assert(loia::is_base_of_v<EngravingObject, T>);
    static_assert(!__is_polymorphic(T));
    using Traits = TxTraits<T>;
    static_assert(requires(T &item, typename Traits::Image &image, void *mem) {
        Traits::capture(item);
        { Traits::retire_inert(item) } noexcept;
        { Traits::restore_at(mem, loia::move(image)) } noexcept;
        { Traits::finish_local(item) } noexcept;
    });
    static_assert(__is_nothrow_destructible(T) && __is_nothrow_destructible(typename Traits::Image));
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

DomPoolStore::DomPoolStore(DomPoolKind kind) : pools_(loia::make_box<Pools>(kind == DomPoolKind::LayoutPool)), pool_kind_(kind) {
    LOIA_DEBUG_ASSERT(kind == DomPoolKind::AuthoredPool || kind == DomPoolKind::LayoutPool);
    pools_->for_each_slot([this]<typename Entry>(DomPoolSlot<Entry> &slot) {
        if (!is_layout_pool()) slot.pool.bind_recorder(&recorder);
        slot.pool.bind_lookup_view(&views_[static_cast<unsigned char>(Entry::type)]);
    });
}

DomPoolStore::~DomPoolStore() noexcept = default;

void DomPoolStore::before_write(DomId id) noexcept {
    if (!recorder || id.is_null() || id.is_layout_pool()) return;
    using Barrier = void (*)(Pools &, loia::u32);
    static constexpr auto dispatch = []<typename... Entries>(DomPoolRegistry<Entries...> *) {
        loia::Array<Barrier, 256> result{};
        ((result[static_cast<unsigned char>(Entries::type)] =
              [](Pools &pools, loia::u32 index) { pools.typed<typename Entries::Type>().record_slot(index); }),
         ...);
        return result;
    }(static_cast<PooledDomTypes *>(nullptr));
    if (auto fn = dispatch[static_cast<unsigned char>(id.type())]) fn(*pools_, id.index());
}

EngravingObject *DomPoolStore::get_object(DomId id) noexcept {
    if (id.is_null() || id.is_layout_pool() != is_layout_pool()) [[unlikely]] {
        return nullptr;
    }
    return get_object_unchecked(id);
}

const EngravingObject *DomPoolStore::get_object(DomId id) const noexcept {
    if (id.is_null() || id.is_layout_pool() != is_layout_pool()) [[unlikely]] {
        return nullptr;
    }
    return get_object_unchecked(id);
}

EngravingObject *DomPoolStore::get_object_unchecked(DomId id) noexcept {
    void *raw = views_[static_cast<unsigned char>(id.type())].lookup_raw(id);
    // Every concrete pooled DOM type is non-polymorphic single-inheritance with EngravingObject at offset 0.
    // std::launder / __builtin_launder recovers the live EngravingObject base subobject located at `raw`.
    return raw ? __builtin_launder(reinterpret_cast<EngravingObject *>(raw)) : nullptr;
}

const EngravingObject *DomPoolStore::get_object_unchecked(DomId id) const noexcept {
    const void *raw = views_[static_cast<unsigned char>(id.type())].lookup_raw(id);
    // Every concrete pooled DOM type is non-polymorphic single-inheritance with EngravingObject at offset 0.
    // std::launder / __builtin_launder recovers the live EngravingObject base subobject located at `raw`.
    return raw ? __builtin_launder(reinterpret_cast<const EngravingObject *>(raw)) : nullptr;
}

loia::u64 DomPoolStore::total_live() const noexcept {
    loia::u64 sum = 0;
    pools_->for_each_slot([&sum](const auto &slot) { sum += slot.pool.live_count(); });
    return sum;
}

void DomPoolStore::release_all_empty_chunks() noexcept {
    pools_->for_each_slot([](auto &slot) { slot.pool.release_all_chunks(); });
}

EngravingObject *resolve_dom_object(Score *score, DomId id) noexcept {
    if (!score || id.is_null()) [[unlikely]] {
        return nullptr;
    }
    if (id.type() == ElementType::SCORE) [[unlikely]] {
        return score->resolve_score_slot(id);
    }
    DomPoolStore *pool = id.is_layout_pool() ? score->layout_dom_pool() : score->dom_pool();
    return pool ? pool->get_object_unchecked(id) : nullptr;
}

const EngravingObject *resolve_dom_object(const Score *score, DomId id) noexcept {
    if (!score || id.is_null()) [[unlikely]] {
        return nullptr;
    }
    if (id.type() == ElementType::SCORE) [[unlikely]] {
        return score->resolve_score_slot(id);
    }
    const DomPoolStore *pool = id.is_layout_pool() ? score->layout_dom_pool() : score->dom_pool();
    return pool ? pool->get_object_unchecked(id) : nullptr;
}

Score *resolve_dom_score(Score *score, DomId id) noexcept {
    return score && !id.is_null() && id.type() == ElementType::SCORE ? score->resolve_score_slot(id) : nullptr;
}

const Score *resolve_dom_score(const Score *score, DomId id) noexcept {
    return score && !id.is_null() && id.type() == ElementType::SCORE ? score->resolve_score_slot(id) : nullptr;
}

MasterScore *resolve_dom_master_score(Score *score, DomId id) noexcept {
    Score *sc = resolve_dom_score(score, id);
    return sc && sc->is_master() ? static_cast<MasterScore *>(sc) : nullptr;
}

const MasterScore *resolve_dom_master_score(const Score *score, DomId id) noexcept {
    const Score *sc = resolve_dom_score(score, id);
    return sc && sc->is_master() ? static_cast<const MasterScore *>(sc) : nullptr;
}

} // namespace engrave::score
