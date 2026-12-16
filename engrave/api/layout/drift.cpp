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

// Both scans test presence, so matching an equal key must not consume it.
// Sort ordinals only, then emit in the original fingerprint order.
template <typename T, typename Less>
struct GroupDiff {
    loia::Vec<loia::usize> current_order;
    loia::Vec<loia::u8> added;
    loia::Vec<loia::u8> removed;

    GroupDiff(const loia::Vec<T> &base, const loia::Vec<T> &cur, Less less) {
        const auto order = [&](const auto &rows) {
            loia::Vec<loia::usize> indices;
            indices.reserve(rows.size());
            for (loia::usize i = 0; i < rows.size(); ++i) indices.push_back(i);
            loia::sort(indices.begin(), indices.end(), [&](auto i, auto j) noexcept { return less(rows[i], rows[j]); });
            return indices;
        };
        const auto missing = [&](const auto &a, const auto &ai, const auto &b, const auto &bi) {
            auto flags = loia::Vec<loia::u8>::filled(a.size(), 0);
            loia::usize j = 0;
            for (auto i : ai) {
                while (j < bi.size() && less(b[bi[j]], a[i])) ++j;
                flags[i] = j == bi.size() || less(a[i], b[bi[j]]);
            }
            return flags;
        };
        const auto base_order = order(base);
        current_order = order(cur);
        added = missing(cur, current_order, base, base_order);
        removed = missing(base, base_order, cur, current_order);
    }
};

} // namespace

loia::Vec<LayoutDriftItem> diff_layout_fingerprints(const LayoutFingerprint &baseline, const LayoutFingerprint &current) {
    loia::Vec<LayoutDriftItem> items;

    // 1. System and page boundaries.
    diff_ranges(DriftKind::SYSTEM_BOUNDARY_MOVED, "system", baseline.systems.as_span(), current.systems.as_span(), items);
    diff_ranges(DriftKind::PAGE_BOUNDARY_MOVED, "page", baseline.pages.as_span(), current.pages.as_span(), items);

    // 2. MMRest regroupings.
    const GroupDiff rests(baseline.mmrests, current.mmrests, [](const auto &a, const auto &b) noexcept {
        if (a.first != b.first) return a.first < b.first;
        if (a.last != b.last) return a.last < b.last;
        return a.count < b.count;
    });
    for (loia::usize i = 0; i < current.mmrests.size(); ++i) {
        const auto &cur_mm = current.mmrests[i];
        if (rests.added[i]) {
            items.push_back({
                .kind = DriftKind::MMREST_REGROUPED,
                .at = measure_pos(cur_mm.first, cur_mm.first_eid),
                .end = measure_pos(cur_mm.last, cur_mm.last_eid),
                .detail =
                    loia::format("multi-measure rest now spans measures {}..{} ({} bars)", cur_mm.first + 1, cur_mm.last + 1, cur_mm.count),
            });
        }
    }
    // Prefix maxima also cover overlapping or nested ranges in imported fingerprints.
    loia::Vec<loia::i32> max_end;
    max_end.reserve(current.mmrests.size());
    for (auto i : rests.current_order) {
        const auto last = current.mmrests[i].last;
        max_end.push_back(max_end.empty() ? last : loia::max(last, max_end.back()));
    }
    for (loia::usize i = 0; i < baseline.mmrests.size(); ++i) {
        if (!rests.removed[i]) continue;
        const auto &base_mm = baseline.mmrests[i];
        const auto &order = rests.current_order;
        const auto end = loia::upper_bound(order.begin(), order.end(), base_mm.last,
                                           [&](auto last, auto j) noexcept { return last < current.mmrests[j].first; });
        if (end == order.begin() || max_end[end - order.begin() - 1] < base_mm.first) {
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
    const GroupDiff beams(baseline.beams, current.beams, [](const auto &a, const auto &b) noexcept { return a.members < b.members; });
    loia::Vec<ElementId> members;
    for (loia::usize i = 0; i < current.beams.size(); ++i) {
        const auto &cb = current.beams[i];
        members.append_range(cb.members.as_span());
        if (beams.added[i]) {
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
    loia::sort(members.begin(), members.end(), [](const auto &a, const auto &b) noexcept { return a < b; });
    for (loia::usize i = 0; i < baseline.beams.size(); ++i) {
        if (!beams.removed[i]) continue;
        const auto &bb = baseline.beams[i];
        const bool overlapped = loia::any_of(bb.members.begin(), bb.members.end(), [&](const auto &id) {
            const auto found = loia::lower_bound(members.begin(), members.end(), id);
            return found != members.end() && *found == id;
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
