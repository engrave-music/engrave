/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <cassert>
#include <compare>
#include <cstdint>

#include <loia/hash.h>
#include <loia/traits.h>

#include "../types/types.h"

namespace mu::engraving {

struct Arpeggio;
struct Beam;
struct Chord;
struct ChordRest;
struct DurationElement;
struct EngravingItem;
struct EngravingObject;
struct Hairpin;
struct HarpPedalDiagram;
struct Lyrics;
struct Measure;
struct MeasureBase;
struct Note;
struct Part;
struct Rest;
struct Segment;
struct SharedPart;
struct Slur;
struct Spanner;
struct Staff;
struct StringTunings;
struct Tie;
struct TimeSig;
struct TremoloTwoChord;
struct Tuplet;

static_assert(tot_element_types <= 255, "ElementType must fit in the 8-bit DomId type tag");

enum class DomPoolKind : uint8_t {
    Heap = 0,
    AuthoredPool = 1,
    LayoutPool = 2,
};

struct DomId {
    static constexpr uint32_t layout_pool_bit = 0x80000000u;
    static constexpr uint32_t slot_mask = 0x7FFFFFFFu;
    static constexpr uint32_t gen_mask = 0x00FFFFFFu;
    static constexpr uint32_t max_generation = 0x00FFFFFFu;
    static constexpr uint32_t type_shift = 24u;

    uint32_t slot = 0;
    uint32_t gen_type = 0;

    constexpr bool is_null() const noexcept { return (slot & slot_mask) == 0; }

    explicit constexpr operator bool() const noexcept { return !is_null(); }

    constexpr bool is_layout_pool() const noexcept { return (slot & layout_pool_bit) != 0; }

    constexpr uint32_t index() const noexcept {
        assert(!is_null());
        return (slot & slot_mask) - 1u;
    }

    constexpr uint32_t generation() const noexcept { return gen_type & gen_mask; }

    constexpr ElementType type() const noexcept { return static_cast<ElementType>(gen_type >> type_shift); }

    static constexpr DomId make(uint32_t slot1, uint32_t gen, ElementType type, bool layout_pool = false) noexcept {
        assert(slot1 != 0 && (slot1 & layout_pool_bit) == 0);
        assert(gen >= 1u && gen <= max_generation);
        return DomId{
            slot1 | (layout_pool ? layout_pool_bit : 0u),
            (static_cast<uint32_t>(static_cast<unsigned char>(type)) << type_shift) | (gen & gen_mask),
        };
    }

    constexpr bool operator==(const DomId &) const noexcept = default;
    constexpr auto operator<=>(const DomId &) const noexcept = default;
};

static_assert(sizeof(DomId) == 8 && alignof(DomId) == 4);

template <typename T>
struct DomHandle {
    DomId id{};

    constexpr DomHandle() noexcept = default;

    explicit constexpr DomHandle(DomId raw) noexcept : id(raw) {}

    template <typename U, loia::enable_if_t<!loia::is_same_v<T, U> && loia::is_base_of_v<T, U>, int> = 0>
    constexpr DomHandle(DomHandle<U> other) noexcept : id(other.id) {}

    template <typename Derived>
    constexpr DomHandle<Derived> as() const noexcept {
        static_assert(loia::is_base_of_v<T, Derived>);
        return DomHandle<Derived>{id};
    }

    constexpr bool is_null() const noexcept { return id.is_null(); }

    constexpr bool is_layout_pool() const noexcept { return id.is_layout_pool(); }

    explicit constexpr operator bool() const noexcept { return static_cast<bool>(id); }

    constexpr uint32_t index() const noexcept { return id.index(); }

    constexpr uint32_t generation() const noexcept { return id.generation(); }

    constexpr ElementType type() const noexcept { return id.type(); }

    constexpr bool operator==(const DomHandle &) const noexcept = default;
    constexpr auto operator<=>(const DomHandle &) const noexcept = default;
};

using ObjectId = DomHandle<EngravingObject>;
using ItemId = DomHandle<EngravingItem>;
using NoteId = DomHandle<Note>;
using ChordId = DomHandle<Chord>;
using RestId = DomHandle<Rest>;
using ChordRestId = DomHandle<ChordRest>;
using DurationElementId = DomHandle<DurationElement>;
using SegmentId = DomHandle<Segment>;
using MeasureId = DomHandle<Measure>;
using MeasureBaseId = DomHandle<MeasureBase>;
using SpannerId = DomHandle<Spanner>;
using TupletId = DomHandle<Tuplet>;
using BeamId = DomHandle<Beam>;
using ArpeggioId = DomHandle<Arpeggio>;
using TremoloTwoChordId = DomHandle<TremoloTwoChord>;
using StaffId = DomHandle<Staff>;
using PartId = DomHandle<Part>;
using SharedPartId = DomHandle<SharedPart>;
using TieId = DomHandle<Tie>;
using SlurId = DomHandle<Slur>;
using LyricsId = DomHandle<Lyrics>;
using HairpinId = DomHandle<Hairpin>;
using HarpPedalDiagramId = DomHandle<HarpPedalDiagram>;
using StringTuningsId = DomHandle<StringTunings>;
using TimeSigId = DomHandle<TimeSig>;

static_assert(sizeof(ObjectId) == 8 && alignof(ObjectId) == 4);
static_assert(sizeof(NoteId) == 8 && alignof(NoteId) == 4);

} // namespace mu::engraving

namespace loia {
template <>
struct Hash<mu::engraving::DomId> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const mu::engraving::DomId &id) const noexcept {
        const u64 packed = (static_cast<u64>(id.gen_type) << 32) | static_cast<u64>(id.slot);
        return hash_u64(packed);
    }
};

template <typename T>
struct Hash<mu::engraving::DomHandle<T>> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const mu::engraving::DomHandle<T> &h) const noexcept { return Hash<mu::engraving::DomId>{}(h.id); }
};
} // namespace loia
