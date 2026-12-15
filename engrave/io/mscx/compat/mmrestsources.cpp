module engrave.io.mscx;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :read_internal;

// SPDX-License-Identifier: GPL-3.0-only

namespace engrave::score::rw {
void restore_mm_rest_sources(Measure &source, Measure &legacy) {
    Measure *first = &source;
    Measure *display = &legacy;
    // The owning real measure and saved count are authoritative on load.
    // Display prev/next/ticks can be stale in a source-only transaction snapshot.
    Measure *last = first;
    for (int i = 1; i < display->mm_rest_count() && last->next_measure(); ++i) last = last->next_measure();
    for (staff_idx_t staff = 0; staff < display->mstaves().size(); ++staff) {
        auto &row = display->mstaves()[staff];
        MMRestDecoration record{.last = EngravingObject::dom_handle(last)};
        if (auto *segment = display->first(SegmentType::CHORD_REST)) {
            auto *item = segment->element(staff2track(staff));
            if (item && item->is_mm_rest()) record.capture(*first, *to_mm_rest(item));
        }
        if (auto *up = row.vspacer_up()) record.up = up->gap();
        if (auto *down = row.vspacer_down()) {
            record.down = down->gap();
            record.fixed = down->spacer_type() == SpacerType::FIXED;
        }
        if (!record.empty()) first->mstaves()[staff].decorations.push_back(loia::move(record));
        if (auto *number = row.measure_number(); number && !number->generated() && !first->mstaves()[staff].measure_number()) {
            display->remove(number);
            first->add(number);
        }
        if (auto *range = row.mm_range_text(); range && !range->generated() && !first->mstaves()[staff].mm_range_text()) {
            display->remove(range);
            first->add(range);
        }
    }
    const auto items = display->el().to_vec();
    for (EngravingItem *item : items) {
        if (item->generated() || item->is_layout_copy()) continue;
        // Built-in stop/jump markers apply after the last real measure.
        // Legacy MMR layout also collected right-positioned custom markers
        // from that measure; left markers came from the first measure.
        const auto *marker = item->is_marker() ? to_marker(item) : nullptr;
        const bool at_start = marker && !marker->is_right_marker() && marker->align() != AlignH::RIGHT;
        Measure *target = at_start ? first : last;
        display->remove(item);
        target->add(item);
    }
    for (Segment &segment : display->segments()) {
        const bool at_start = segment.rtick().is_zero();
        Measure *target_measure = at_start ? first : last;
        const Fraction tick = at_start ? Fraction(0, 1) : last->ticks();
        auto target_segment = [&] {
            Segment *target = target_measure->get_segment_r(segment.segment_type(), tick);
            target->set_end_of_measure_change(segment.end_of_measure_change());
            return target;
        };
        loia::SmallVec<EngravingItem *, 8> elements;
        for (EngravingItem *el : segment.elist()) elements.push_back(el);
        for (EngravingItem *item : elements) {
            if (!item || item->is_chord_rest() || item->generated() || item->is_layout_copy()) continue;
            Segment *target = target_segment();
            segment.remove(item);
            target->add(item);
        }
        const auto annotations = segment.annotations().to_vec();
        for (EngravingItem *item : annotations) {
            if (item->generated() || item->is_layout_copy()) continue;
            Segment *target = target_segment();
            segment.remove(item);
            target->add(item);
        }
    }
}
} // namespace engrave::score::rw
