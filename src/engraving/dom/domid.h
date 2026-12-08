/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <assert.h>

#include <loia/hash.h>
#include <loia/span.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"

namespace mu::engraving {

struct Accidental;
struct Arpeggio;
struct Articulation;
struct BSymbol;
struct Beam;
struct BracketItem;
struct Chord;
struct ChordRest;
struct DeadSlapped;
struct DummyParent;
struct DurationElement;
struct EngravingItem;
struct EngravingObject;
struct FiguredBassItem;
struct Hairpin;
struct Harmony;
struct HarpPedalDiagram;
struct Lyrics;
struct LyricsLine;
struct MMRestRange;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct MeasureNumber;
struct Note;
struct Ornament;
struct Parenthesis;
struct Part;
struct Rest;
struct Score;
struct Segment;
struct SharedPart;
struct Slur;
struct SoundFlag;
struct Spacer;
struct Spanner;
struct Staff;
struct StringTunings;
struct SystemDivider;
struct Text;
struct Tie;
struct TimeSig;
struct TremoloSingleChord;
struct TremoloTwoChord;
struct Tuplet;

static_assert(tot_element_types <= 255, "ElementType must fit in the 8-bit DomId type tag");

enum class DomPoolKind : loia::u8 {
    Heap = 0,
    AuthoredPool = 1,
    LayoutPool = 2,
};

struct DomId {
    static constexpr loia::u32 layout_pool_bit = 0x80000000u;
    static constexpr loia::u32 slot_mask = 0x7FFFFFFFu;
    static constexpr loia::u32 gen_mask = 0x00FFFFFFu;
    static constexpr loia::u32 max_generation = 0x00FFFFFFu;
    static constexpr loia::u32 type_shift = 24u;

    loia::u32 slot = 0;
    loia::u32 gen_type = 0;

    constexpr bool is_null() const noexcept { return (slot & slot_mask) == 0; }

    explicit constexpr operator bool() const noexcept { return !is_null(); }

    constexpr bool is_layout_pool() const noexcept { return (slot & layout_pool_bit) != 0; }

    constexpr loia::u32 index() const noexcept {
        assert(!is_null());
        return (slot & slot_mask) - 1u;
    }

    constexpr loia::u32 generation() const noexcept { return gen_type & gen_mask; }

    constexpr ElementType type() const noexcept { return static_cast<ElementType>(gen_type >> type_shift); }

    static constexpr DomId make(loia::u32 slot1, loia::u32 gen, ElementType type, bool layout_pool = false) noexcept {
        assert(slot1 != 0 && (slot1 & layout_pool_bit) == 0);
        assert(gen >= 1u && gen <= max_generation);
        return DomId{
            slot1 | (layout_pool ? layout_pool_bit : 0u),
            (static_cast<loia::u32>(static_cast<unsigned char>(type)) << type_shift) | (gen & gen_mask),
        };
    }

    constexpr bool operator==(const DomId &) const noexcept = default;
    constexpr bool operator!=(const DomId &) const noexcept = default;

    constexpr bool operator<(const DomId &other) const noexcept {
        return slot != other.slot ? slot < other.slot : gen_type < other.gen_type;
    }

    constexpr bool operator<=(const DomId &other) const noexcept { return !(other < *this); }

    constexpr bool operator>(const DomId &other) const noexcept { return other < *this; }

    constexpr bool operator>=(const DomId &other) const noexcept { return !(*this < other); }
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

    constexpr loia::u32 index() const noexcept { return id.index(); }

    constexpr loia::u32 generation() const noexcept { return id.generation(); }

    constexpr ElementType type() const noexcept { return id.type(); }

    constexpr bool operator==(const DomHandle &) const noexcept = default;
    constexpr bool operator!=(const DomHandle &) const noexcept = default;

    constexpr bool operator<(const DomHandle &other) const noexcept { return id < other.id; }

    constexpr bool operator<=(const DomHandle &other) const noexcept { return id <= other.id; }

    constexpr bool operator>(const DomHandle &other) const noexcept { return id > other.id; }

    constexpr bool operator>=(const DomHandle &other) const noexcept { return id >= other.id; }
};

using ObjectId = DomHandle<EngravingObject>;
using ItemId = DomHandle<EngravingItem>;
using ScoreId = DomHandle<Score>;
using MasterScoreId = DomHandle<MasterScore>;
using DummyParentId = DomHandle<DummyParent>;
using NoteId = DomHandle<Note>;
using ChordId = DomHandle<Chord>;
using RestId = DomHandle<Rest>;
using ChordRestId = DomHandle<ChordRest>;
using DurationElementId = DomHandle<DurationElement>;
using SegmentId = DomHandle<Segment>;
using MeasureId = DomHandle<Measure>;
using MeasureBaseId = DomHandle<MeasureBase>;
using MeasureNumberId = DomHandle<MeasureNumber>;
using MMRestRangeId = DomHandle<MMRestRange>;
using SpacerId = DomHandle<Spacer>;
using TextId = DomHandle<Text>;
using BracketItemId = DomHandle<BracketItem>;
using SystemDividerId = DomHandle<SystemDivider>;
using SpannerId = DomHandle<Spanner>;
using TupletId = DomHandle<Tuplet>;
using BeamId = DomHandle<Beam>;
using ArpeggioId = DomHandle<Arpeggio>;
using ArticulationId = DomHandle<Articulation>;
using AccidentalId = DomHandle<Accidental>;
using BSymbolId = DomHandle<BSymbol>;
using DeadSlappedId = DomHandle<DeadSlapped>;
using FiguredBassItemId = DomHandle<FiguredBassItem>;
using HarmonyId = DomHandle<Harmony>;
using LyricsLineId = DomHandle<LyricsLine>;
using OrnamentId = DomHandle<Ornament>;
using ParenthesisId = DomHandle<Parenthesis>;
using SoundFlagId = DomHandle<SoundFlag>;
using TremoloSingleChordId = DomHandle<TremoloSingleChord>;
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

template <typename T>
T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept;

template <typename T>
struct DomHandleRange {
    using value_type = T *;
    using size_type = loia::usize;
    using difference_type = loia::isize;

    struct Iterator {
        using value_type = T *;
        using difference_type = loia::isize;
        using pointer = void;
        using reference = T *;

        constexpr Iterator() noexcept = default;

        constexpr Iterator(const Score *score, const DomHandle<T> *ptr) noexcept : score_(score), ptr_(ptr) {}

        T *operator*() const noexcept { return resolve_dom_handle(score_, *ptr_); }

        T *operator[](difference_type n) const noexcept { return resolve_dom_handle(score_, ptr_[n]); }

        constexpr Iterator &operator++() noexcept {
            ++ptr_;
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator tmp = *this;
            ++ptr_;
            return tmp;
        }

        constexpr Iterator &operator--() noexcept {
            --ptr_;
            return *this;
        }

        constexpr Iterator operator--(int) noexcept {
            Iterator tmp = *this;
            --ptr_;
            return tmp;
        }

        constexpr Iterator &operator+=(difference_type n) noexcept {
            ptr_ += n;
            return *this;
        }

        constexpr Iterator &operator-=(difference_type n) noexcept {
            ptr_ -= n;
            return *this;
        }

        friend constexpr Iterator operator+(Iterator it, difference_type n) noexcept { return it += n; }

        friend constexpr Iterator operator+(difference_type n, Iterator it) noexcept { return it += n; }

        friend constexpr Iterator operator-(Iterator it, difference_type n) noexcept { return it -= n; }

        friend constexpr difference_type operator-(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ - b.ptr_; }

        friend constexpr bool operator==(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ == b.ptr_; }

        friend constexpr bool operator!=(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ != b.ptr_; }

        friend constexpr bool operator<(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ < b.ptr_; }

        friend constexpr bool operator<=(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ <= b.ptr_; }

        friend constexpr bool operator>(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ > b.ptr_; }

        friend constexpr bool operator>=(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ >= b.ptr_; }

    private:
        const Score *score_ = nullptr;
        const DomHandle<T> *ptr_ = nullptr;
    };

    constexpr DomHandleRange() noexcept = default;

    constexpr DomHandleRange(const Score *score, loia::Span<const DomHandle<T>> handles) noexcept : score_(score), handles_(handles) {}

    constexpr Iterator begin() const noexcept { return Iterator(score_, handles_.data()); }

    constexpr Iterator end() const noexcept { return Iterator(score_, handles_.data() + handles_.size()); }

    constexpr Iterator cbegin() const noexcept { return begin(); }

    constexpr Iterator cend() const noexcept { return end(); }

    constexpr loia::usize size() const noexcept { return handles_.size(); }

    constexpr bool empty() const noexcept { return handles_.empty(); }

    T *operator[](loia::usize idx) const noexcept { return resolve_dom_handle(score_, handles_[idx]); }

    T *front() const noexcept { return resolve_dom_handle(score_, handles_.front()); }

    T *back() const noexcept { return resolve_dom_handle(score_, handles_.back()); }

    constexpr loia::Span<const DomHandle<T>> handles() const noexcept { return handles_; }

    loia::Vec<T *> to_vec() const {
        loia::Vec<T *> out;
        out.reserve(handles_.size());
        for (DomHandle<T> h : handles_) {
            out.push_back(resolve_dom_handle(score_, h));
        }
        return out;
    }

private:
    const Score *score_ = nullptr;
    loia::Span<const DomHandle<T>> handles_{};
};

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
