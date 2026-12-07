/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <cstdint>

#include <loia/array.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/types.h>

#include "../dom/domid.h"
#include "poollookupview.h"
#include "rtti.h"

namespace mu::engraving {

struct BSymbol;
struct Box;
struct DurationElement;
struct EngravingItem;
struct EngravingObject;
struct SlurTie;

#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf) struct Type;
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE

template <typename T>
struct DomPoolTypeTraits {
    static constexpr bool is_pooled = false;
    static constexpr bool is_leaf = false;
    static constexpr ElementType type = ElementType::INVALID;
    static constexpr loia::usize chunk_size = 0;
};

#define ENGRAVE_DOM_POOL_TYPE(Type, Tag, ChunkSize, IsLeaf)   \
    template <>                                               \
    struct DomPoolTypeTraits<Type> {                          \
        static constexpr bool is_pooled = true;               \
        static constexpr bool is_leaf = IsLeaf;               \
        static constexpr ElementType type = ElementType::Tag; \
        static constexpr loia::usize chunk_size = ChunkSize;  \
    };
#include "dompooltypes.inc"
#undef ENGRAVE_DOM_POOL_TYPE

struct DomPoolStore;

struct DomPoolSnapshot {
    struct Data;

    DomPoolSnapshot() noexcept;
    explicit DomPoolSnapshot(loia::Box<Data> data) noexcept;
    DomPoolSnapshot(DomPoolSnapshot &&) noexcept;
    DomPoolSnapshot &operator=(DomPoolSnapshot &&) noexcept;
    ~DomPoolSnapshot() noexcept;

    DomPoolSnapshot(const DomPoolSnapshot &) = delete;
    DomPoolSnapshot &operator=(const DomPoolSnapshot &) = delete;

    explicit operator bool() const noexcept { return data_.has_value(); }

private:
    friend struct DomPoolStore;
    loia::Optional<loia::Box<Data>> data_;
};

struct DomPoolStore {
    struct Pools;

    explicit DomPoolStore(DomPoolKind kind = DomPoolKind::AuthoredPool);
    ~DomPoolStore() noexcept;
    DomPoolStore(const DomPoolStore &) = delete;
    DomPoolStore &operator=(const DomPoolStore &) = delete;

    DomPoolKind pool_kind() const noexcept { return pool_kind_; }

    bool is_layout_pool() const noexcept { return pool_kind_ == DomPoolKind::LayoutPool; }

    template <typename T, typename ConstructFn>
    T *alloc_with(ConstructFn &&construct_fn);

    template <typename T, typename... Args>
    T *alloc(Args &&...args);

    template <typename T>
    void destroy(T *ptr, uint32_t slot_index) noexcept;

    template <typename T>
    T *get(DomHandle<T> h) const noexcept {
        if (h.is_null() || h.id.is_layout_pool() != is_layout_pool()) [[unlikely]]
            return nullptr;
        return get_unchecked(h);
    }

    // Caller must guarantee !h.is_null() && h.id.is_layout_pool() == is_layout_pool().
    template <typename T>
    T *get_unchecked(DomHandle<T> h) const noexcept {
        if constexpr (DomPoolTypeTraits<T>::is_leaf) {
            return get_concrete_unchecked<T>(h.id);
        } else {
            return narrow_object<T>(get_object_unchecked(h.id));
        }
    }

    EngravingObject *get_object(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() != is_layout_pool()) [[unlikely]]
            return nullptr;
        return get_object_unchecked(id);
    }

    EngravingObject *get_object_unchecked(DomId id) const noexcept {
        return reinterpret_cast<EngravingObject *>(views_[static_cast<unsigned char>(id.type())].lookup_raw(id));
    }

    uint64_t total_live() const noexcept;
    void release_all_empty_chunks() noexcept;

    DomPoolSnapshot capture_snapshot() const;
    void restore_snapshot(DomPoolSnapshot &&snap);

    template <typename T, typename Fn>
    void for_each_live(Fn &&fn);

    template <typename T, typename Fn>
    void for_each_live(Fn &&fn) const;

    template <typename T>
    T *get_concrete(DomId id) const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        if (id.is_null() || id.is_layout_pool() != is_layout_pool()) [[unlikely]] {
            return nullptr;
        }
        return get_concrete_unchecked<T>(id);
    }

    template <typename T>
    T *get_concrete_unchecked(DomId id) const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        if (id.type() != DomPoolTypeTraits<T>::type) [[unlikely]] {
            return nullptr;
        }
        constexpr auto tag = static_cast<unsigned char>(DomPoolTypeTraits<T>::type);
        void *raw = views_[tag].lookup_raw_fixed<DomPoolTypeTraits<T>::chunk_size>(id);
        if constexpr (requires { sizeof(T); }) {
            return raw ? __builtin_launder(reinterpret_cast<T *>(raw)) : nullptr;
        } else {
            return reinterpret_cast<T *>(raw);
        }
    }

    template <typename T>
    const PoolLookupView &view_for() const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return views_[static_cast<unsigned char>(DomPoolTypeTraits<T>::type)];
    }

    const PoolLookupView *views() const noexcept { return views_.data(); }

private:
    template <typename T, typename Obj>
    static T *narrow_object(Obj *obj) noexcept {
        if (!obj) return nullptr;
        if constexpr (loia::is_same_v<T, EngravingObject>) {
            return obj;
        } else if constexpr (loia::is_same_v<T, EngravingItem>) {
            return obj->is_engraving_item() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, DurationElement>) {
            return obj->is_duration_element() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Box>) {
            return obj->is_box() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, BSymbol>) {
            return obj->is_b_symbol() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, SlurTie>) {
            return obj->is_slur_tie() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Part>) {
            return (obj->is_part() || obj->is_shared_part()) ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Arpeggio>) {
            return (obj->is_arpeggio() || obj->is_chord_bracket()) ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Tie>) {
            return obj->is_tie() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Slur>) {
            return obj->is_slur() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, LyricsLine>) {
            return obj->is_lyrics_line() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Spanner>) {
            return obj->is_spanner() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, MeasureBase>) {
            return obj->is_measure_base() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, ChordRest>) {
            return obj->is_chord_rest() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Rest>) {
            return obj->is_rest_family() ? reinterpret_cast<T *>(obj) : nullptr;
        } else if constexpr (loia::is_same_v<T, Articulation>) {
            return obj->is_articulation_family() ? reinterpret_cast<T *>(obj) : nullptr;
        } else {
            return item_cast<T *>(obj, CastMode::MAYBE_BAD);
        }
    }

    Pools &pools() noexcept { return *pools_; }

    const Pools &pools() const noexcept { return *pools_; }

    // 256-entry direct table eliminates bounds checks on the 8-bit DomId::type() tag;
    // unbound/sentinel slots stay zero-initialized (next_fresh == 0 -> nullptr).
    loia::Array<PoolLookupView, 256> views_{};
    loia::Box<Pools> pools_;
    DomPoolKind pool_kind_;
};

} // namespace mu::engraving
