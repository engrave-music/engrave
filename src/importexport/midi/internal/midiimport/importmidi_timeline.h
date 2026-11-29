#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <base/array.h>
#include <base/utility.h>

#include "global/btree.h"
#include "importmidi_fraction.h"

namespace mu::iex::midi {

struct MidiEventId {
    uint32_t index = kInvalidIndex;
    uint32_t generation = 0;
    static constexpr uint32_t kInvalidIndex = ~uint32_t{0};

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

    static constexpr uint32_t kPageShift = 8;
    static constexpr uint32_t kPageSize = 1u << kPageShift;
    static constexpr uint32_t kPageMask = kPageSize - 1;
    static constexpr uint32_t kNullIndex = MidiEventId::kInvalidIndex;

    MidiTimeline() = default;

    MidiTimeline(const MidiTimeline &other) {
        for (MidiEventId id = other.first(); id; id = other.next(id)) {
            insert(other.tick(id), other.event(id));
        }
    }

    MidiTimeline(MidiTimeline &&other) noexcept
        : pages_(base::move(other.pages_)), index_(base::move(other.index_)), head_(base::exchange(other.head_, kNullIndex)),
          tail_(base::exchange(other.tail_, kNullIndex)), free_head_(base::exchange(other.free_head_, kNullIndex)),
          next_fresh_(base::exchange(other.next_fresh_, 0)), size_(base::exchange(other.size_, 0)) {}

    MidiTimeline &operator=(MidiTimeline other) noexcept {
        swap(other);
        return *this;
    }

    void swap(MidiTimeline &other) noexcept {
        pages_.swap(other.pages_);
        index_.swap(other.index_);
        base::swap(head_, other.head_);
        base::swap(tail_, other.tail_);
        base::swap(free_head_, other.free_head_);
        base::swap(next_fresh_, other.next_fresh_);
        base::swap(size_, other.size_);
    }

    friend void swap(MidiTimeline &lhs, MidiTimeline &rhs) noexcept { lhs.swap(rhs); }

    [[nodiscard]] size_t size() const noexcept { return size_; }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] bool is_live(MidiEventId id) const noexcept {
        if (!id.valid() || id.index >= next_fresh_) {
            return false;
        }
        const Slot &s = slot_at(id.index);
        return s.value.has_value() && s.generation == id.generation;
    }

    [[nodiscard]] const ReducedFraction &tick(MidiEventId id) const {
        assert(is_live(id));
        return slot_at(id.index).tick;
    }

    [[nodiscard]] Event &event(MidiEventId id) {
        assert(is_live(id));
        return *slot_at(id.index).value;
    }

    [[nodiscard]] const Event &event(MidiEventId id) const {
        assert(is_live(id));
        return *slot_at(id.index).value;
    }

    [[nodiscard]] MidiEventId first() const noexcept { return (head_ != kNullIndex) ? make_id(head_) : MidiEventId{}; }

    [[nodiscard]] MidiEventId last() const noexcept { return (tail_ != kNullIndex) ? make_id(tail_) : MidiEventId{}; }

    [[nodiscard]] MidiEventId next(MidiEventId id) const noexcept {
        if (!id.valid()) {
            return {};
        }
        assert(is_live(id));
        const uint32_t next_idx = slot_at(id.index).next;
        return (next_idx != kNullIndex) ? make_id(next_idx) : MidiEventId{};
    }

    [[nodiscard]] MidiEventId prev(MidiEventId id) const noexcept {
        if (!id.valid()) {
            return last();
        }
        assert(is_live(id));
        const uint32_t prev_idx = slot_at(id.index).prev;
        return (prev_idx != kNullIndex) ? make_id(prev_idx) : MidiEventId{};
    }

    [[nodiscard]] MidiEventId lower_bound(const ReducedFraction &time) const {
        const auto pos = index_.lower_bound(time);
        return (pos == index_.end()) ? MidiEventId{} : make_id(pos->second);
    }

    [[nodiscard]] MidiEventId upper_bound(const ReducedFraction &time) const {
        const auto pos = index_.upper_bound(time);
        return (pos == index_.end()) ? MidiEventId{} : make_id(pos->second);
    }

    [[nodiscard]] base::Pair<MidiEventId, MidiEventId> equal_range(const ReducedFraction &time) const {
        const auto [lo, hi] = index_.equal_range(time);
        return {
            (lo == index_.end()) ? MidiEventId{} : make_id(lo->second),
            (hi == index_.end()) ? MidiEventId{} : make_id(hi->second),
        };
    }

    MidiEventId insert(const ReducedFraction &tick, const Event &event) { return insert_impl(tick, event); }

    MidiEventId insert(const ReducedFraction &tick, Event &&event) { return insert_impl(tick, base::move(event)); }

    MidiEventId erase(MidiEventId id) {
        assert(is_live(id));
        if (!is_live(id)) {
            return {};
        }

        Slot &s = slot_at(id.index);
        auto pos = index_.lower_bound(s.tick);
        while (pos != index_.end() && pos->second != id.index) {
            ++pos;
        }
        assert(pos != index_.end());
        if (pos != index_.end()) {
            index_.erase(pos);
        }

        const uint32_t prev_idx = s.prev;
        const uint32_t next_idx = s.next;
        if (prev_idx != kNullIndex) {
            slot_at(prev_idx).next = next_idx;
        } else {
            head_ = next_idx;
        }
        if (next_idx != kNullIndex) {
            slot_at(next_idx).prev = prev_idx;
        } else {
            tail_ = prev_idx;
        }

        s.value.reset();
        ++s.generation;
        s.prev = kNullIndex;
        s.next = free_head_;
        free_head_ = id.index;
        --size_;

        return (next_idx != kNullIndex) ? make_id(next_idx) : MidiEventId{};
    }

    void clear() noexcept {
        uint32_t idx = head_;
        while (idx != kNullIndex) {
            Slot &s = slot_at(idx);
            const uint32_t next_idx = s.next;
            s.value.reset();
            ++s.generation;
            s.prev = kNullIndex;
            s.next = free_head_;
            free_head_ = idx;
            idx = next_idx;
        }
        index_.clear();
        head_ = kNullIndex;
        tail_ = kNullIndex;
        size_ = 0;
    }

private:
    struct Slot {
        std::optional<Event> value;
        ReducedFraction tick;
        uint32_t generation = 0;
        uint32_t prev = kNullIndex;
        uint32_t next = kNullIndex;
    };

    struct SlotPage {
        base::Array<Slot, kPageSize> slots;
    };

    Slot &slot_at(uint32_t idx) noexcept { return pages_[idx >> kPageShift]->slots[idx & kPageMask]; }

    const Slot &slot_at(uint32_t idx) const noexcept { return pages_[idx >> kPageShift]->slots[idx & kPageMask]; }

    MidiEventId make_id(uint32_t idx) const noexcept { return MidiEventId{idx, slot_at(idx).generation}; }

    uint32_t allocate_slot() {
        if (free_head_ != kNullIndex) {
            const uint32_t idx = free_head_;
            free_head_ = slot_at(idx).next;
            return idx;
        }
        if (next_fresh_ == pages_.size() * kPageSize) {
            pages_.push_back(std::make_unique<SlotPage>());
        }
        return next_fresh_++;
    }

    template <typename E>
    MidiEventId insert_impl(const ReducedFraction &tick, E &&event) {
        auto pos = index_.upper_bound(tick);
        const uint32_t next_idx = (pos == index_.end()) ? kNullIndex : pos->second;
        const uint32_t idx = allocate_slot();
        Slot &s = slot_at(idx);

        struct SlotGuard {
            MidiTimeline &self;
            uint32_t slot_idx;
            bool committed = false;

            ~SlotGuard() noexcept {
                if (!committed) {
                    Slot &slot = self.slot_at(slot_idx);
                    slot.value.reset();
                    slot.prev = kNullIndex;
                    slot.next = self.free_head_;
                    self.free_head_ = slot_idx;
                }
            }
        } guard{*this, idx};

        s.value.emplace(base::forward<E>(event));
        index_.emplace_hint(pos, tick, idx);
        guard.committed = true;

        s.tick = tick;
        const uint32_t prev_idx = (next_idx == kNullIndex) ? tail_ : slot_at(next_idx).prev;
        s.prev = prev_idx;
        s.next = next_idx;
        if (prev_idx != kNullIndex) {
            slot_at(prev_idx).next = idx;
        } else {
            head_ = idx;
        }
        if (next_idx != kNullIndex) {
            slot_at(next_idx).prev = idx;
        } else {
            tail_ = idx;
        }
        ++size_;

        return MidiEventId{idx, s.generation};
    }

    std::vector<std::unique_ptr<SlotPage>> pages_;
    muse::BTreeMultiMap<ReducedFraction, uint32_t> index_;
    uint32_t head_ = kNullIndex;
    uint32_t tail_ = kNullIndex;
    uint32_t free_head_ = kNullIndex;
    uint32_t next_fresh_ = 0;
    size_t size_ = 0;
};

} // namespace mu::iex::midi

template <>
struct std::hash<mu::iex::midi::MidiEventId> {
    std::size_t operator()(const mu::iex::midi::MidiEventId &id) const noexcept {
        const uint64_t packed = (static_cast<uint64_t>(id.generation) << 32) | static_cast<uint64_t>(id.index);
        return std::hash<uint64_t>{}(packed);
    }
};
