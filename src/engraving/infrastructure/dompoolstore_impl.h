/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/assert.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "../dom/accidental.h"
#include "../dom/ambitus.h"
#include "../dom/anchors.h"
#include "../dom/arpeggio.h"
#include "../dom/articulation.h"
#include "../dom/bagpembell.h"
#include "../dom/barline.h"
#include "../dom/beam.h"
#include "../dom/bend.h"
#include "../dom/box.h"
#include "../dom/bracketitem.h"
#include "../dom/breath.h"
#include "../dom/capo.h"
#include "../dom/chord.h"
#include "../dom/chordbracket.h"
#include "../dom/chordline.h"
#include "../dom/clef.h"
#include "../dom/deadslapped.h"
#include "../dom/dummyparent.h"
#include "../dom/dynamic.h"
#include "../dom/engravingobject.h"
#include "../dom/expression.h"
#include "../dom/fermata.h"
#include "../dom/figuredbass.h"
#include "../dom/fingering.h"
#include "../dom/fret.h"
#include "../dom/glissando.h"
#include "../dom/gradualtempochange.h"
#include "../dom/guitarbend.h"
#include "../dom/hairpin.h"
#include "../dom/hammeronpulloff.h"
#include "../dom/harmonicmark.h"
#include "../dom/harmony.h"
#include "../dom/harppedaldiagram.h"
#include "../dom/image.h"
#include "../dom/instrchange.h"
#include "../dom/instrumentname.h"
#include "../dom/jump.h"
#include "../dom/keysig.h"
#include "../dom/laissezvib.h"
#include "../dom/layoutbreak.h"
#include "../dom/letring.h"
#include "../dom/lyrics.h"
#include "../dom/marker.h"
#include "../dom/measure.h"
#include "../dom/measurenumber.h"
#include "../dom/measurerepeat.h"
#include "../dom/mmrest.h"
#include "../dom/mmrestrange.h"
#include "../dom/note.h"
#include "../dom/noteline.h"
#include "../dom/ornament.h"
#include "../dom/ottava.h"
#include "../dom/page.h"
#include "../dom/palmmute.h"
#include "../dom/parenthesis.h"
#include "../dom/part.h"
#include "../dom/partialtie.h"
#include "../dom/pedal.h"
#include "../dom/pickscrape.h"
#include "../dom/playcounttext.h"
#include "../dom/playtechannotation.h"
#include "../dom/rasgueado.h"
#include "../dom/rehearsalmark.h"
#include "../dom/rest.h"
#include "../dom/rootitem.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/sharedpart.h"
#include "../dom/slur.h"
#include "../dom/soundflag.h"
#include "../dom/spacer.h"
#include "../dom/staff.h"
#include "../dom/staffstate.h"
#include "../dom/stafftext.h"
#include "../dom/stafftypechange.h"
#include "../dom/stavesharinglabel.h"
#include "../dom/sticking.h"
#include "../dom/stringtunings.h"
#include "../dom/symbol.h"
#include "../dom/system.h"
#include "../dom/systemdivider.h"
#include "../dom/systemtext.h"
#include "../dom/tapping.h"
#include "../dom/tempotext.h"
#include "../dom/text.h"
#include "../dom/textline.h"
#include "../dom/tie.h"
#include "../dom/timesig.h"
#include "../dom/tremolobar.h"
#include "../dom/tremolosinglechord.h"
#include "../dom/tremolotwochord.h"
#include "../dom/trill.h"
#include "../dom/tripletfeel.h"
#include "../dom/tuplet.h"
#include "../dom/vibrato.h"
#include "../dom/volta.h"
#include "../dom/whammybar.h"
#include "../rendering/score/layoutdatastore.h"
#include "dompoolstore.h"
#include "typeddompool.h"

namespace mu::engraving {

struct CheckpointAccess {
    struct Impl;

    template <typename T>
    static T *copy_construct(void *mem, const T &src) {
        ScopedCheckpointCopy guard;
        if constexpr (requires { ::new (mem) T(CheckpointCopyTag{}, src); }) {
            return ::new (mem) T(CheckpointCopyTag{}, src);
        } else if constexpr (requires { ::new (mem) T(src); }) {
            return ::new (mem) T(src);
        } else {
            LOIA_DEBUG_ASSERT(false && "TypedDomPool type is not checkpoint-copyable");
            __builtin_trap();
        }
    }
};

template <typename T>
struct DomPoolSnapshotTraits<T, loia::enable_if_t<loia::is_base_of_v<EngravingObject, T>>> {
    static T *copy_construct(void *mem, const T &src) { return CheckpointAccess::copy_construct<T>(mem, src); }

    static void before_destroy(T &obj) noexcept { obj.clear_dom_links_for_rollback(); }
};

template <typename Entry>
struct DomPoolSlot {
    explicit DomPoolSlot(bool layout_pool) noexcept : pool(Entry::type, layout_pool) {}

    TypedDomPool<typename Entry::Type, Entry::chunk_size> pool;
};

template <typename Registry>
struct DomPoolSet;

// One base per registry entry: a flat pack expansion instead of recursive instantiation over 105 types.
// Pools are constructed in registry order and destroyed in reverse.
template <typename... Entries>
struct DomPoolSet<DomPoolRegistry<Entries...>> : DomPoolSlot<Entries>... {
    explicit DomPoolSet(bool layout_pool) noexcept : DomPoolSlot<Entries>(layout_pool)... {}

    template <typename Fn>
    void for_each_slot(Fn &&fn) {
        (fn(static_cast<DomPoolSlot<Entries> &>(*this)), ...);
    }

    template <typename Fn>
    void for_each_slot(Fn &&fn) const {
        (fn(static_cast<const DomPoolSlot<Entries> &>(*this)), ...);
    }
};

struct DomPoolStore::Pools : DomPoolSet<PooledDomTypes> {
    using DomPoolSet::DomPoolSet;

    template <typename T>
    auto &typed() noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return static_cast<DomPoolSlot<decltype(PooledDomTypes::entry_for(DomPoolTypeTag<T>{}))> &>(*this).pool;
    }

    template <typename T>
    const auto &typed() const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return static_cast<const DomPoolSlot<decltype(PooledDomTypes::entry_for(DomPoolTypeTag<T>{}))> &>(*this).pool;
    }
};

template <typename T, typename ConstructFn>
T *DomPoolStore::alloc_with(ConstructFn &&construct_fn) {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    auto [id, ptr] = pools_->typed<T>().emplace_with([&](void *mem, DomId pending_id) {
        EngravingObject::ScopedPendingPoolIdentity pending(mem, pending_id, pool_kind_);
        return construct_fn(mem);
    });
    LOIA_DEBUG_ASSERT(ptr->dom_id() == id && ptr->pool_kind() == pool_kind_);
    LOIA_DEBUG_ASSERT(id.is_layout_pool() == is_layout_pool());
    LOIA_DEBUG_ASSERT(is_layout_pool() == ptr->is_layout_owned());
    LOIA_DEBUG_ASSERT(static_cast<const void *>(static_cast<const EngravingObject *>(ptr)) == static_cast<const void *>(ptr));
    return ptr;
}

template <typename T, typename... Args>
T *DomPoolStore::alloc(Args &&...args) {
    return alloc_with<T>([&](void *mem) { return loia::construct_at(reinterpret_cast<T *>(mem), loia::forward<Args>(args)...); });
}

template <typename T>
void DomPoolStore::destroy(T *ptr, loia::u32 slot_index) noexcept {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    LOIA_DEBUG_ASSERT(ptr != nullptr);
    LOIA_DEBUG_ASSERT(ptr->dom_id().is_layout_pool() == is_layout_pool());
    LOIA_DEBUG_ASSERT(ptr->dom_id().index() == slot_index);
    pools_->typed<T>().destroy(ptr, slot_index);
}

template <typename T, typename Fn>
void DomPoolStore::for_each_live(Fn &&fn) {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    pools_->typed<T>().for_each_live(loia::forward<Fn>(fn));
}

template <typename T, typename Fn>
void DomPoolStore::for_each_live(Fn &&fn) const {
    static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
    pools_->typed<T>().for_each_live(loia::forward<Fn>(fn));
}

// make(void *mem) must placement-new T at mem when mem != nullptr, or heap-new T when mem == nullptr.
template <typename T, typename MakeFn>
T *alloc_dom_with(Score *sc, bool layout_owned, MakeFn &&make) {
    if (layout_owned && sc && sc->layout_data_store()) {
        return sc->layout_data_store()->dom_pool().template alloc_with<T>(loia::forward<MakeFn>(make));
    }
    if (!layout_owned && sc) {
        if (DomPoolStore *pool = sc->dom_pool()) {
            return pool->template alloc_with<T>(loia::forward<MakeFn>(make));
        }
    }
    return make(nullptr);
}

template <typename T, typename... Args>
T *alloc_dom(Score *sc, bool layout_owned, Args &&...args) {
    return alloc_dom_with<T>(sc, layout_owned, [&](void *mem) {
        return mem ? ::new (mem) T(loia::forward<Args>(args)...) : new T(loia::forward<Args>(args)...);
    });
}

} // namespace mu::engraving
