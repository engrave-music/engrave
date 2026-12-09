/* SPDX-License-Identifier: GPL-3.0-only */

#include <loia/array.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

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

    loia::usize pooled_count = 0;
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) \
    check_pool_type<Type>(seen, ElementType::Tag);          \
    ++pooled_count;
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE

    if (pooled_count != 105) loia::consteval_fail("DomPoolStore concrete type count drifted from 105");

    for (loia::usize i = 0; i < tot_element_types; ++i) {
        if (!seen[i]) loia::consteval_fail("missing ElementType in DomPoolStore");
    }
    return true;
}

static_assert(validate_pool_registry());

} // namespace

struct DomPoolSnapshot::Data {
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) TypedDomPool<Type, ChunkSize>::PoolSnapshot snap_##Tag;
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE
};

DomPoolSnapshot::DomPoolSnapshot() noexcept = default;

DomPoolSnapshot::DomPoolSnapshot(loia::Box<Data> data) noexcept : data_(loia::move(data)) {}

DomPoolSnapshot::DomPoolSnapshot(DomPoolSnapshot &&) noexcept = default;
DomPoolSnapshot &DomPoolSnapshot::operator=(DomPoolSnapshot &&) noexcept = default;
DomPoolSnapshot::~DomPoolSnapshot() noexcept = default;

DomPoolStore::DomPoolStore(DomPoolKind kind) : pools_(loia::make_box<Pools>(kind == DomPoolKind::LayoutPool)), pool_kind_(kind) {
    LOIA_DEBUG_ASSERT(kind == DomPoolKind::AuthoredPool || kind == DomPoolKind::LayoutPool);
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) \
    pools_->pool_##Tag.bind_lookup_view(&views_[static_cast<unsigned char>(ElementType::Tag)]);
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE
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
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) sum += pools_->pool_##Tag.live_count();
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE
    return sum;
}

void DomPoolStore::release_all_empty_chunks() noexcept {
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) pools_->pool_##Tag.release_all_chunks();
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE
}

DomPoolSnapshot DomPoolStore::capture_snapshot() const {
    LOIA_DEBUG_ASSERT(!is_layout_pool());
    auto data = loia::make_box<DomPoolSnapshot::Data>();
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) data->snap_##Tag = pools_->pool_##Tag.capture_snapshot();
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE
    return DomPoolSnapshot(loia::move(data));
}

void DomPoolStore::restore_snapshot(DomPoolSnapshot &&snap) {
    LOIA_DEBUG_ASSERT(!is_layout_pool());
    LOIA_DEBUG_ASSERT(snap.data_.has_value());
    DomPoolSnapshot::Data &data = **snap.data_;
#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) pools_->pool_##Tag.restore_snapshot(loia::move(data.snap_##Tag));
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE
    snap.data_.reset();
}

template <typename T>
T *DomPoolStore::get_concrete(DomId id) const noexcept {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    if (id.is_null() || id.is_layout_pool() != is_layout_pool() || id.type() != DomPoolTypeTraits<T>::type) [[unlikely]] {
        return nullptr;
    }
    constexpr auto tag = static_cast<unsigned char>(DomPoolTypeTraits<T>::type);
    void *raw = views_[tag].lookup_raw_fixed<DomPoolTypeTraits<T>::chunk_size>(id);
    return raw ? __builtin_launder(reinterpret_cast<T *>(raw)) : nullptr;
}

#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) template Type *DomPoolStore::get_concrete<Type>(DomId) const noexcept;
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE

} // namespace mu::engraving
