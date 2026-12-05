#pragma once

#include <compare>
#include <cstdint>

#include <loia/hash.h>

#include "../dom/domid.h"

namespace mu::engraving {

struct EngravingObject;
enum struct SourceCollection { SEGMENTS, MEASURES, STAVES };

// Runtime identity only. EIDs, not these handles, are stored in score files.
struct SourceHandle {
    uint64_t document = 0;
    DomId id{};

    constexpr bool is_valid() const noexcept { return document != 0 && !id.is_null() && id.generation() != 0; }

    constexpr bool valid() const noexcept { return is_valid(); }

    explicit constexpr operator bool() const noexcept { return is_valid(); }

    friend constexpr bool operator==(const SourceHandle &, const SourceHandle &) noexcept = default;
    friend constexpr auto operator<=>(const SourceHandle &, const SourceHandle &) noexcept = default;
};

static_assert(sizeof(SourceHandle) == 16 && alignof(SourceHandle) == 8);

// Actual collection membership, distinct from constructor parentage.
void source_child_added(EngravingObject &owner, EngravingObject *item);
void source_child_removed(EngravingObject &owner, EngravingObject *item);
void touch_source_subtree(EngravingObject &item);
bool source_attached(EngravingObject &item);
bool source_object(const EngravingObject &item);
void source_collection_cleared(EngravingObject &owner, SourceCollection collection);

} // namespace mu::engraving

namespace loia {
template <>
struct Hash<mu::engraving::SourceHandle> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const mu::engraving::SourceHandle &h) const noexcept {
        return hash_combine(hash_u64(h.document), Hash<mu::engraving::DomId>{}(h.id));
    }
};
} // namespace loia
