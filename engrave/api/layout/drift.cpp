// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;

namespace engrave {
namespace {

engrave::Position measure_pos(loia::i32 index, ElementId eid) {
    engrave::Position p;
    p.measure = eid;
    p.measure_index = index;
    return p;
}

loia::StrView direction_kind_name(loia::u8 kind) noexcept {
    switch (kind) {
        case 0: return "stem";
        case 1: return "slur";
        case 2: return "tuplet";
        default: return "element";
    }
}

loia::StrView override_role_name(engrave::score::AuthoredChildRole role) noexcept {
    using Role = engrave::score::AuthoredChildRole;
    switch (role) {
        case Role::STEM: return "stem";
        case Role::HOOK: return "hook";
        case Role::STEM_SLASH: return "stem_slash";
        case Role::DOT: return "dot";
        case Role::PAREN_LEFT: return "paren_left";
        case Role::PAREN_RIGHT: return "paren_right";
        case Role::TUPLET_NUMBER: return "tuplet_number";
        case Role::BEAM_FRAGMENT: return "beam_fragment";
        case Role::SPANNER_SEGMENT: return "spanner_segment";
        case Role::SEGMENT_TEXT: return "segment_text";
        case Role::HOLD_LINE: return "hold_line";
        case Role::TAPPING_SLUR_ABOVE: return "tapping_slur_above";
        case Role::TAPPING_SLUR_BELOW: return "tapping_slur_below";
        case Role::NONE: return "mmrest_decoration";
    }
    return "override";
}

void diff_ranges(DriftKind kind, loia::StrView label, loia::Span<const LayoutFingerprint::MeasureRange> base,
                 loia::Span<const LayoutFingerprint::MeasureRange> cur, loia::Vec<LayoutDriftItem> &out) {
    const loia::usize n = loia::max(base.size(), cur.size());
    for (loia::usize i = 0; i < n; ++i) {
        if (i < base.size() && i < cur.size()) {
            if (base[i].first != cur[i].first || base[i].last != cur[i].last) {
                out.push_back({
                    .kind = kind,
                    .at = measure_pos(cur[i].first, cur[i].first_eid),
                    .end = measure_pos(cur[i].last, cur[i].last_eid),
                    .detail = loia::format("{} {} changed from measures {}..{} to {}..{}", label, i + 1, base[i].first + 1,
                                           base[i].last + 1, cur[i].first + 1, cur[i].last + 1),
                });
            }
        } else if (i < cur.size()) {
            out.push_back({
                .kind = kind,
                .at = measure_pos(cur[i].first, cur[i].first_eid),
                .end = measure_pos(cur[i].last, cur[i].last_eid),
                .detail = loia::format("{} {} added covering measures {}..{}", label, i + 1, cur[i].first + 1, cur[i].last + 1),
            });
        } else {
            out.push_back({
                .kind = kind,
                .at = measure_pos(base[i].first, base[i].first_eid),
                .end = measure_pos(base[i].last, base[i].last_eid),
                .detail = loia::format("{} {} removed (previously measures {}..{})", label, i + 1, base[i].first + 1, base[i].last + 1),
            });
        }
    }
}

bool beam_members_overlap(loia::Span<const ElementId> a, loia::Span<const ElementId> b) {
    for (const auto &id : a) {
        if (loia::find(b.begin(), b.end(), id) != b.end()) return true;
    }
    return false;
}

} // namespace

loia::Vec<LayoutDriftItem> diff_layout_fingerprints(const LayoutFingerprint &baseline, const LayoutFingerprint &current) {
    loia::Vec<LayoutDriftItem> items;

    // 1. System and page boundaries.
    diff_ranges(DriftKind::SYSTEM_BOUNDARY_MOVED, "system", baseline.systems.as_span(), current.systems.as_span(), items);
    diff_ranges(DriftKind::PAGE_BOUNDARY_MOVED, "page", baseline.pages.as_span(), current.pages.as_span(), items);

    // 2. MMRest regroupings.
    for (const auto &cur_mm : current.mmrests) {
        const bool exact = loia::any_of(baseline.mmrests.begin(), baseline.mmrests.end(), [&](const auto &b) { return b == cur_mm; });
        if (!exact) {
            items.push_back({
                .kind = DriftKind::MMREST_REGROUPED,
                .at = measure_pos(cur_mm.first, cur_mm.first_eid),
                .end = measure_pos(cur_mm.last, cur_mm.last_eid),
                .detail =
                    loia::format("multi-measure rest now spans measures {}..{} ({} bars)", cur_mm.first + 1, cur_mm.last + 1, cur_mm.count),
            });
        }
    }
    for (const auto &base_mm : baseline.mmrests) {
        const bool exact = loia::any_of(current.mmrests.begin(), current.mmrests.end(), [&](const auto &c) { return c == base_mm; });
        if (exact) continue;
        const bool overlapped = loia::any_of(current.mmrests.begin(), current.mmrests.end(),
                                             [&](const auto &c) { return c.first <= base_mm.last && c.last >= base_mm.first; });
        if (!overlapped) {
            items.push_back({
                .kind = DriftKind::MMREST_REGROUPED,
                .at = measure_pos(base_mm.first, base_mm.first_eid),
                .end = measure_pos(base_mm.last, base_mm.last_eid),
                .detail = loia::format("multi-measure rest over measures {}..{} dissolved", base_mm.first + 1, base_mm.last + 1),
            });
        }
    }

    // 3. Spanner segment counts and musical endpoints.
    loia::usize bi = 0;
    loia::usize ci = 0;
    while (bi < baseline.spanners.size() && ci < current.spanners.size()) {
        const auto &b = baseline.spanners[bi];
        const auto &c = current.spanners[ci];
        if (b.id < c.id) {
            ++bi;
            continue;
        }
        if (c.id < b.id) {
            ++ci;
            continue;
        }
        const bool segs_changed = b.segment_count != c.segment_count;
        const bool span_changed =
            b.start_ticks != c.start_ticks || b.end_ticks != c.end_ticks || b.start_elem != c.start_elem || b.end_elem != c.end_elem;
        if (segs_changed || span_changed) {
            loia::String detail;
            if (segs_changed && span_changed) {
                detail = loia::format("spanner changed from {} to {} segment(s) and shifted endpoints", b.segment_count, c.segment_count);
            } else if (segs_changed) {
                detail = loia::format("spanner segment count changed from {} to {}", b.segment_count, c.segment_count);
            } else {
                detail = loia::format("spanner endpoints shifted (still {} segment(s))", c.segment_count);
            }
            items.push_back({
                .kind = DriftKind::SPANNER_SPAN_SHIFTED,
                .at = c.start_pos,
                .end = c.end_pos,
                .element = c.id,
                .detail = loia::move(detail),
            });
        }
        ++bi;
        ++ci;
    }

    // 4. Beam membership changes.
    for (const auto &cb : current.beams) {
        const bool exact =
            loia::any_of(baseline.beams.begin(), baseline.beams.end(), [&](const auto &bb) { return bb.members == cb.members; });
        if (!exact) {
            items.push_back({
                .kind = DriftKind::BEAM_SPAN_SHIFTED,
                .at = cb.start_pos,
                .end = cb.end_pos,
                .element = cb.beam_id ? cb.beam_id :
                                        (cb.members.empty() ? loia::Optional<ElementId>{} : loia::Optional<ElementId>{cb.members.front()}),
                .detail = loia::format("beam grouping changed (now {} chord/rests)", cb.members.size()),
            });
        }
    }
    for (const auto &bb : baseline.beams) {
        const bool exact =
            loia::any_of(current.beams.begin(), current.beams.end(), [&](const auto &cb) { return cb.members == bb.members; });
        if (exact) continue;
        const bool overlapped = loia::any_of(current.beams.begin(), current.beams.end(), [&](const auto &cb) {
            return beam_members_overlap(bb.members.as_span(), cb.members.as_span());
        });
        if (!overlapped) {
            items.push_back({
                .kind = DriftKind::BEAM_SPAN_SHIFTED,
                .at = bb.start_pos,
                .end = bb.end_pos,
                .element = bb.beam_id ? bb.beam_id :
                                        (bb.members.empty() ? loia::Optional<ElementId>{} : loia::Optional<ElementId>{bb.members.front()}),
                .detail = loia::format("beam group of {} chord/rests dissolved", bb.members.size()),
            });
        }
    }

    // 5. Stem, slur, and tuplet direction flips.
    bi = 0;
    ci = 0;
    while (bi < baseline.directions.size() && ci < current.directions.size()) {
        const auto &b = baseline.directions[bi];
        const auto &c = current.directions[ci];
        if (b.id < c.id || (b.id == c.id && b.kind < c.kind)) {
            ++bi;
            continue;
        }
        if (c.id < b.id || (c.id == b.id && c.kind < b.kind)) {
            ++ci;
            continue;
        }
        if (b.up != c.up) {
            items.push_back({
                .kind = DriftKind::DIRECTION_FLIPPED,
                .at = c.at,
                .element = c.id,
                .detail = loia::format("{} direction flipped from {} to {}", direction_kind_name(c.kind), b.up ? "up" : "down",
                                       c.up ? "up" : "down"),
            });
        }
        ++bi;
        ++ci;
    }

    // 6. Dormant authored overrides (no rendered carrier after relayout).
    bi = 0;
    ci = 0;
    while (ci < current.overrides.size()) {
        const auto &c = current.overrides[ci];
        while (bi < baseline.overrides.size() && (baseline.overrides[bi].owner < c.owner ||
                                                  (baseline.overrides[bi].owner == c.owner && baseline.overrides[bi].key < c.key))) {
            ++bi;
        }
        const bool matched =
            bi < baseline.overrides.size() && baseline.overrides[bi].owner == c.owner && baseline.overrides[bi].key == c.key;
        const bool was_active = !matched || baseline.overrides[bi].has_carrier;
        if (!c.has_carrier && was_active) {
            items.push_back({
                .kind = DriftKind::OVERRIDE_DORMANT,
                .at = c.at,
                .element = c.owner,
                .detail = loia::format("authored override ({}, ordinal {}) has no rendered carrier after relayout",
                                       override_role_name(c.key.role), c.key.ordinal),
            });
        }
        ++ci;
    }

    return items;
}

} // namespace engrave
