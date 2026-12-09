#pragma once

#include <loia/array.h>
#include <loia/assert.h>
#include <loia/box.h>
#include <loia/btree.h>
#include <loia/hash.h>
#include <loia/optional.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "importmidi_fraction.h"

namespace mu::iex::midi {

struct MidiEventId {
    loia::u32 index = kInvalidIndex;
    loia::u32 generation = 0;
    static constexpr loia::u32 kInvalidIndex = ~loia::u32{0};

    constexpr bool valid() const noexcept { return index != kInvalidIndex; }

    constexpr explicit operator bool() const noexcept { return valid(); }

    constexpr bool operator==(const MidiEventId &) const noexcept = default;
};

// Chords and tuplets refer to each other's entries across splits and insertions.
// Paged slot storage keeps live Event addresses stable on growth while generational
// MidiEventId handles catch stale references after erasure and slot reuse.
template <typename Event>
struct MidiTimeline {
    using key_type = ReducedFraction;

    static constexpr loia::u32 kPageShift = 8;
    static constexpr loia::u32 kPageSize = 1u << kPageShift;
    static constexpr loia::u32 kPageMask = kPageSize - 1;
    static constexpr loia::u32 kNullIndex = MidiEventId::kInvalidIndex;

    MidiTimeline() = default;

    MidiTimeline(const MidiTimeline &other) {
        for (const auto entry : other.entries()) {
            insert(entry.tick, entry.event);
        }
    }

    MidiTimeline(MidiTimeline &&other) noexcept
        : pages_(loia::move(other.pages_)), index_(loia::move(other.index_)), head_(loia::exchange(other.head_, nullptr)),
          tail_(loia::exchange(other.tail_, nullptr)), free_head_(loia::exchange(other.free_head_, nullptr)),
          next_fresh_(loia::exchange(other.next_fresh_, 0)), size_(loia::exchange(other.size_, 0)) {}

    MidiTimeline &operator=(MidiTimeline other) noexcept {
        swap(other);
        return *this;
    }

    void swap(MidiTimeline &other) noexcept {
        pages_.swap(other.pages_);
        index_.swap(other.index_);
        loia::swap(head_, other.head_);
        loia::swap(tail_, other.tail_);
        loia::swap(free_head_, other.free_head_);
        loia::swap(next_fresh_, other.next_fresh_);
        loia::swap(size_, other.size_);
    }

    friend void swap(MidiTimeline &lhs, MidiTimeline &rhs) noexcept { lhs.swap(rhs); }

    [[nodiscard]] loia::usize size() const noexcept { return size_; }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] bool is_live(MidiEventId id) const noexcept {
        if (!id.valid() || id.index >= next_fresh_) {
            return false;
        }
        const Slot &s = slot_at(id.index);
        return s.value.has_value() && s.generation == id.generation;
    }

    [[nodiscard]] const ReducedFraction &tick(MidiEventId id) const {
        LOIA_DEBUG_ASSERT(is_live(id));
        return slot_at(id.index).tick;
    }

    [[nodiscard]] Event &event(MidiEventId id) {
        LOIA_DEBUG_ASSERT(is_live(id));
        return *slot_at(id.index).value;
    }

    [[nodiscard]] const Event &event(MidiEventId id) const {
        LOIA_DEBUG_ASSERT(is_live(id));
        return *slot_at(id.index).value;
    }

    [[nodiscard]] MidiEventId first() const noexcept { return head_ ? make_id(*head_) : MidiEventId{}; }

    [[nodiscard]] MidiEventId last() const noexcept { return tail_ ? make_id(*tail_) : MidiEventId{}; }

    [[nodiscard]] MidiEventId next(MidiEventId id) const noexcept {
        if (!id.valid()) {
            return {};
        }
        LOIA_DEBUG_ASSERT(is_live(id));
        const Slot *next_s = slot_at(id.index).next;
        return next_s ? make_id(*next_s) : MidiEventId{};
    }

    [[nodiscard]] MidiEventId prev(MidiEventId id) const noexcept {
        if (!id.valid()) {
            return last();
        }
        LOIA_DEBUG_ASSERT(is_live(id));
        const Slot *prev_s = slot_at(id.index).prev;
        return prev_s ? make_id(*prev_s) : MidiEventId{};
    }

    [[nodiscard]] MidiEventId lower_bound(const ReducedFraction &time) const {
        const auto pos = index_.lower_bound(time);
        return (pos == index_.end()) ? MidiEventId{} : make_id(slot_at(pos->second));
    }

    [[nodiscard]] MidiEventId upper_bound(const ReducedFraction &time) const {
        const auto pos = index_.upper_bound(time);
        return (pos == index_.end()) ? MidiEventId{} : make_id(slot_at(pos->second));
    }

    [[nodiscard]] loia::Pair<MidiEventId, MidiEventId> equal_range(const ReducedFraction &time) const {
        const auto [lo, hi] = index_.equal_range(time);
        return {
            (lo == index_.end()) ? MidiEventId{} : make_id(slot_at(lo->second)),
            (hi == index_.end()) ? MidiEventId{} : make_id(slot_at(hi->second)),
        };
    }

    MidiEventId insert(const ReducedFraction &tick, const Event &event) { return insert_impl(tick, event); }

    MidiEventId insert(const ReducedFraction &tick, Event &&event) { return insert_impl(tick, loia::move(event)); }

    MidiEventId erase(MidiEventId id) {
        LOIA_DEBUG_ASSERT(is_live(id));
        if (!is_live(id)) {
            return {};
        }

        Slot &s = slot_at(id.index);
        auto pos = index_.lower_bound(s.tick);
        while (pos != index_.end() && pos->second != id.index) {
            ++pos;
        }
        LOIA_DEBUG_ASSERT(pos != index_.end());
        if (pos != index_.end()) {
            index_.erase(pos);
        }

        Slot *prev_s = s.prev;
        Slot *next_s = s.next;
        if (prev_s != nullptr) {
            prev_s->next = next_s;
        } else {
            head_ = next_s;
        }
        if (next_s != nullptr) {
            next_s->prev = prev_s;
        } else {
            tail_ = prev_s;
        }

        s.value.reset();
        ++s.generation;
        s.prev = nullptr;
        s.next = free_head_;
        free_head_ = &s;
        --size_;

        return next_s ? make_id(*next_s) : MidiEventId{};
    }

    void clear() noexcept {
        for (Slot *s = head_; s != nullptr;) {
            Slot *next_s = s->next;
            s->value.reset();
            ++s->generation;
            s->prev = nullptr;
            s->next = free_head_;
            free_head_ = s;
            s = next_s;
        }
        index_.clear();
        head_ = nullptr;
        tail_ = nullptr;
        size_ = 0;
    }

private:
    struct Slot {
        Slot *next = nullptr;
        Slot *prev = nullptr;
        ReducedFraction tick;
        loia::u32 self_idx = kNullIndex;
        loia::u32 generation = 0;
        loia::Optional<Event> value;
    };

    struct SlotPage {
        loia::Array<Slot, kPageSize> slots;
    };

public:
    struct EntryRef {
        MidiEventId id;
        const ReducedFraction &tick;
        Event &event;
    };

    struct ConstEntryRef {
        MidiEventId id;
        const ReducedFraction &tick;
        const Event &event;
    };

    struct EntrySentinel {};

    template <bool IsConst>
    struct EntryIterator {
        using SlotPtr = loia::conditional_t<IsConst, const Slot *, Slot *>;
        using Ref = loia::conditional_t<IsConst, ConstEntryRef, EntryRef>;

        SlotPtr slot = nullptr;
        SlotPtr stop = nullptr;

        [[nodiscard]] Ref operator*() const noexcept {
            LOIA_DEBUG_ASSERT(slot != nullptr && slot->value.has_value());
            return Ref{MidiEventId{slot->self_idx, slot->generation}, slot->tick, *slot->value};
        }

        EntryIterator &operator++() noexcept {
            LOIA_DEBUG_ASSERT(slot != nullptr);
            slot = slot->next;
            return *this;
        }

        [[nodiscard]] bool operator==(EntrySentinel) const noexcept { return slot == stop || slot == nullptr; }
    };

    // Read-only or in-place-mutating forward range view over live slots.
    // Callers must not insert into or erase from the same MidiTimeline during iteration;
    // use MidiEventId handles with next()/erase() when mutating timeline structure.
    template <bool IsConst>
    struct EntryRange {
        using SlotPtr = loia::conditional_t<IsConst, const Slot *, Slot *>;

        SlotPtr begin_slot = nullptr;
        SlotPtr stop_slot = nullptr;

        [[nodiscard]] EntryIterator<IsConst> begin() const noexcept { return EntryIterator<IsConst>{begin_slot, stop_slot}; }

        [[nodiscard]] EntrySentinel end() const noexcept { return {}; }
    };

    [[nodiscard]] EntryRange<false> entries() noexcept { return EntryRange<false>{head_, nullptr}; }

    [[nodiscard]] EntryRange<true> entries() const noexcept { return EntryRange<true>{head_, nullptr}; }

    [[nodiscard]] EntryRange<false> entries(MidiEventId from, MidiEventId to = {}) noexcept {
        LOIA_DEBUG_ASSERT(!from.valid() || is_live(from));
        LOIA_DEBUG_ASSERT(!to.valid() || is_live(to));
        return EntryRange<false>{
            from.valid() ? &slot_at(from.index) : nullptr,
            to.valid() ? &slot_at(to.index) : nullptr,
        };
    }

    [[nodiscard]] EntryRange<true> entries(MidiEventId from, MidiEventId to = {}) const noexcept {
        LOIA_DEBUG_ASSERT(!from.valid() || is_live(from));
        LOIA_DEBUG_ASSERT(!to.valid() || is_live(to));
        return EntryRange<true>{
            from.valid() ? &slot_at(from.index) : nullptr,
            to.valid() ? &slot_at(to.index) : nullptr,
        };
    }

    [[nodiscard]] EntryRange<false> entries_at(const ReducedFraction &time) {
        const auto [lo, hi] = index_.equal_range(time);
        return EntryRange<false>{
            (lo == index_.end()) ? nullptr : &slot_at(lo->second),
            (hi == index_.end()) ? nullptr : &slot_at(hi->second),
        };
    }

    [[nodiscard]] EntryRange<true> entries_at(const ReducedFraction &time) const {
        const auto [lo, hi] = index_.equal_range(time);
        return EntryRange<true>{
            (lo == index_.end()) ? nullptr : &slot_at(lo->second),
            (hi == index_.end()) ? nullptr : &slot_at(hi->second),
        };
    }

private:
    Slot &slot_at(loia::u32 idx) noexcept { return pages_[idx >> kPageShift]->slots[idx & kPageMask]; }

    const Slot &slot_at(loia::u32 idx) const noexcept { return pages_[idx >> kPageShift]->slots[idx & kPageMask]; }

    static MidiEventId make_id(const Slot &s) noexcept { return MidiEventId{s.self_idx, s.generation}; }

    Slot &allocate_slot() {
        if (free_head_ != nullptr) {
            Slot *s = free_head_;
            free_head_ = s->next;
            return *s;
        }
        if (next_fresh_ == pages_.size() * kPageSize) {
            pages_.push_back(loia::make_box<SlotPage>());
        }
        const loia::u32 idx = next_fresh_++;
        Slot &s = slot_at(idx);
        s.self_idx = idx;
        return s;
    }

    template <typename E>
    MidiEventId insert_impl(const ReducedFraction &tick, E &&event) {
        auto pos = index_.upper_bound(tick);
        Slot *next_s = (pos == index_.end()) ? nullptr : &slot_at(pos->second);
        Slot &s = allocate_slot();

        struct SlotGuard {
            MidiTimeline &self;
            Slot *slot;
            bool committed = false;

            ~SlotGuard() noexcept {
                if (!committed) {
                    slot->value.reset();
                    slot->prev = nullptr;
                    slot->next = self.free_head_;
                    self.free_head_ = slot;
                }
            }
        } guard{*this, &s};

        s.value.emplace(loia::forward<E>(event));
        index_.emplace_hint(pos, tick, s.self_idx);
        guard.committed = true;

        s.tick = tick;
        Slot *prev_s = (next_s == nullptr) ? tail_ : next_s->prev;
        s.prev = prev_s;
        s.next = next_s;
        if (prev_s != nullptr) {
            prev_s->next = &s;
        } else {
            head_ = &s;
        }
        if (next_s != nullptr) {
            next_s->prev = &s;
        } else {
            tail_ = &s;
        }
        ++size_;

        return MidiEventId{s.self_idx, s.generation};
    }

    loia::Vec<loia::Box<SlotPage>> pages_;
    loia::BTreeMultiMap<ReducedFraction, loia::u32> index_;
    Slot *head_ = nullptr;
    Slot *tail_ = nullptr;
    Slot *free_head_ = nullptr;
    loia::u32 next_fresh_ = 0;
    loia::usize size_ = 0;
};

} // namespace mu::iex::midi

template <>
struct loia::Hash<mu::iex::midi::MidiEventId> {
    using is_avalanching = void;

    [[nodiscard]] constexpr loia::u64 operator()(const mu::iex::midi::MidiEventId &id) const noexcept {
        const loia::u64 packed = (static_cast<loia::u64>(id.generation) << 32) | static_cast<loia::u64>(id.index);
        return loia::Hash<loia::u64>{}(packed);
    }
};
