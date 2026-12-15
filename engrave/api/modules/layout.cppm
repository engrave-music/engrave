export module engrave:layout;

import :handle;
import loia.containers.seq;
import loia.core;
import loia.text;

export namespace engrave {

enum struct DriftKind : loia::u8 {
    SYSTEM_BOUNDARY_MOVED,
    PAGE_BOUNDARY_MOVED,
    SPANNER_SPAN_SHIFTED,
    BEAM_SPAN_SHIFTED,
    DIRECTION_FLIPPED,
    OVERRIDE_DORMANT,
    MMREST_REGROUPED,
};

struct LayoutDriftItem {
    DriftKind kind = DriftKind::SYSTEM_BOUNDARY_MOVED;
    Position at;
    loia::Optional<Position> end;
    loia::Optional<ElementId> element;
    loia::String detail;
};

struct LayoutDrift {
    bool has_baseline = false;
    loia::u64 baseline_revision = 0;
    loia::u64 current_revision = 0;
    loia::Vec<LayoutDriftItem> items;
};

enum struct LockConflictKind : loia::u8 {
    LINE_BREAK_REMOVED,
    NO_BREAK_REMOVED,
    PAGE_BREAK_MOVED,
    SECTION_BREAK_MOVED,
    MMREST_SPLIT,
    EXISTING_LOCK_OVERLAP,
};

struct LockConflict {
    LockConflictKind kind = LockConflictKind::LINE_BREAK_REMOVED;
    Position at;
    loia::String detail;
};

struct LayoutStats {
    loia::u64 whole_layout_count = 0;
    loia::u64 range_layout_count = 0;
};

} // namespace engrave
