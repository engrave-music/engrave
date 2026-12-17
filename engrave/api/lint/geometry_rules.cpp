// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::api {
namespace {

using engrave::score::Articulation;
using engrave::score::BarLine;
using engrave::score::Chord;
using engrave::score::Dynamic;
using engrave::score::EngravingItem;
using engrave::score::Hairpin;
using engrave::score::LdAccess;
using engrave::score::LineF;
using engrave::score::Lyrics;
using engrave::score::LyricsLine;
using engrave::score::LyricsLineSegmentData;
using engrave::score::LyricsSyllabic;
using engrave::score::Measure;
using engrave::score::MeasureBase;
using engrave::score::PointF;
using engrave::score::RectF;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::SegmentType;
using engrave::score::staff_idx_t;
using engrave::score::Tuplet;

bool boxes_overlap(const RectF &a, const RectF &b, double eps) noexcept {
    if (a.is_empty() || b.is_empty()) return false;
    const double left = loia::max(a.left(), b.left());
    const double right = loia::min(a.right(), b.right());
    const double top = loia::max(a.top(), b.top());
    const double bottom = loia::min(a.bottom(), b.bottom());
    return (right - left) > eps && (bottom - top) > eps;
}

double box_distance_sp(const RectF &a, const RectF &b, double spatium) noexcept {
    const double dx = loia::max(0.0, loia::max(a.left() - b.right(), b.left() - a.right()));
    const double dy = loia::max(0.0, loia::max(a.top() - b.bottom(), b.top() - a.bottom()));
    if (dx == 0.0 && dy == 0.0) {
        const double ox = loia::min(a.right(), b.right()) - loia::max(a.left(), b.left());
        const double oy = loia::min(a.bottom(), b.bottom()) - loia::max(a.top(), b.top());
        return -loia::min(ox, oy) / spatium;
    }
    return loia::sqrt(dx * dx + dy * dy) / spatium;
}

} // namespace

loia::Vec<LintFinding> geometry_findings(const Score &score, int first, int last) {
    loia::Vec<LintFinding> result;
    auto *store = score.layout_data_store();
    if (!store) return result;

    loia::HashMap<const Measure *, int> measure_indices;
    loia::HashMap<const Measure *, loia::i32> printed_numbers;
    int total_measures = 0;
    loia::i32 printed_count = 0;
    for (const auto *m : score.measures_view()) {
        printed_numbers.insert({m, m->exclude_from_numbering() ? 0 : ++printed_count});
        measure_indices.insert({m, total_measures++});
    }
    if (total_measures == 0) return result;

    const auto printed_of = [&](const Measure *m) -> loia::i32 {
        const auto it = printed_numbers.find(m);
        return it == printed_numbers.end() ? -1 : it->second;
    };
    const auto index_of = [&](const Measure *m) -> int {
        const auto it = measure_indices.find(m);
        return it == measure_indices.end() ? -1 : it->second;
    };
    const auto make_position = [&](const Measure *measure, int measure_idx, const EngravingItem &item) -> engrave::Position {
        engrave::Position at;
        if (measure) {
            auto offset = item.tick() - measure->tick();
            if (offset < engrave::score::Fraction(0, 1)) offset = engrave::score::Fraction(0, 1);
            offset.reduce();
            if (measure->eid().is_valid()) at.measure = from_engine(measure->eid());
            at.offset = {offset.numerator64(), offset.denominator64()};
            at.measure_index = measure_idx;
            at.printed_measure = printed_of(measure);
        }
        if (item.track() != engrave::base::nidx) {
            at.staff = static_cast<int>(engrave::score::track2staff(item.track()));
            at.voice = static_cast<int>(engrave::score::track2voice(item.track()));
        }
        return at;
    };

    const double spatium = score.style().spatium();
    const double overlap_eps = 0.05 * spatium;
    constexpr double lyric_min_gap_sp = 0.45;
    constexpr double tuplet_art_min_gap_sp = 0.12;
    constexpr double inter_system_min_gap_sp = 1.50;

    struct DynamicBox {
        const Dynamic *dyn = nullptr;
        const Measure *measure = nullptr;
        int measure_idx = -1;
        staff_idx_t staff = engrave::base::nidx;
        RectF box;
    };

    struct HairpinBox {
        const Hairpin *hairpin = nullptr;
        loia::u32 seg_idx = 0;
        staff_idx_t staff = engrave::base::nidx;
        RectF box;
    };

    struct LyricBox {
        const Lyrics *lyric = nullptr;
        const Measure *measure = nullptr;
        int measure_idx = -1;
        staff_idx_t staff = engrave::base::nidx;
        int verse = 0;
        RectF box;
    };

    struct BarLineBox {
        const BarLine *barline = nullptr;
        const Measure *measure = nullptr;
        int measure_idx = -1;
        RectF box;
    };

    struct TupletNumBox {
        const Tuplet *tuplet = nullptr;
        const Measure *measure = nullptr;
        int measure_idx = -1;
        staff_idx_t staff = engrave::base::nidx;
        RectF box;
    };

    struct ArticulationBox {
        const Articulation *art = nullptr;
        const Measure *measure = nullptr;
        int measure_idx = -1;
        staff_idx_t staff = engrave::base::nidx;
        RectF box;
    };

    struct BoundaryItem {
        const EngravingItem *item = nullptr;
        const Measure *measure = nullptr;
        int measure_idx = -1;
        RectF box;
    };

    struct SystemBoundary {
        loia::i32 system_idx = 0;
        loia::Vec<BoundaryItem> top_items;
        loia::Vec<BoundaryItem> bottom_items;
    };

    const auto &output = store->score_output();
    loia::i32 page_idx = -1;
    loia::i32 global_system_idx = 0;
    for (const auto *page : output.pages) {
        ++page_idx;
        if (!page) continue;
        loia::Vec<SystemBoundary> page_systems;
        for (const auto *system : page->systems()) {
            if (!system) continue;

            // Collect musical measures on this system.
            loia::Vec<const Measure *> sys_measures;
            for (const MeasureBase *mb : system->measures()) {
                if (!mb || !mb->is_measure()) continue;
                sys_measures.push_back(engrave::score::to_measure(mb));
            }
            if (sys_measures.empty()) continue;
            const loia::i32 sys_idx = global_system_idx++;

            // Identify top-most and bottom-most visible staves on this system (respecting hide-empty-staves).
            const staff_idx_t top_visible_staff = system->first_visible_staff();
            const staff_idx_t bottom_visible_staff = system->last_visible_staff();
            SystemBoundary boundary{.system_idx = sys_idx};

            // Rule 1: ONE_BAR_SYSTEM
            if (total_measures > 1 && sys_measures.size() == 1u) {
                const Measure *only = sys_measures.front();
                const int idx = index_of(only);
                const bool in_range = idx >= first && idx <= last;
                const bool is_mmr = only->is_mm_rest();
                const bool is_pickup = only->is_irregular();
                const bool explicitly_locked_single = only->is_start_of_system_lock() && only->is_end_of_system_lock();
                const bool prev_section = only->prev_measure() && only->prev_measure()->section_break();
                const bool isolated_one_bar_section = only->section_break() && (idx == 0 || prev_section);
                if (in_range && !is_mmr && !is_pickup && !explicitly_locked_single && !isolated_one_bar_section) {
                    engrave::Position at;
                    if (only->eid().is_valid()) at.measure = from_engine(only->eid());
                    at.measure_index = idx;
                    at.printed_measure = printed_of(only);
                    LintFinding finding{
                        .rule = LintRule::ONE_BAR_SYSTEM,
                        .severity = Severity::WARNING,
                        .at = at,
                        .message = loia::format("System contains only a single measure (measure {}).", idx + 1),
                        .page = page_idx,
                        .system = sys_idx,
                    };
                    if (only->eid().is_valid()) finding.elements.push_back(from_engine(only->eid()));
                    result.push_back(loia::move(finding));
                }
            }

            // Collect per-system geometry items in a single pass over sys_measures.
            loia::Vec<DynamicBox> dynamics;
            loia::Vec<LyricBox> lyrics;
            loia::Vec<BarLineBox> barlines;
            loia::Vec<TupletNumBox> tuplets;
            loia::Vec<ArticulationBox> articulations;
            loia::HashSet<const Tuplet *> seen_tuplets;

            for (const Measure *m : sys_measures) {
                const Measure *source_m = m->is_mm_rest() ? m->mm_rest_first() : m;
                const int idx = index_of(source_m);
                for (const auto *seg : m->segments_view(SegmentType::ALL, /*include_output=*/true)) {
                    for (const EngravingItem *item : seg->annotations()) {
                        if (!item || !item->visible() || !item->has_layout_data()) continue;
                        const RectF box = item->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                        if (box.is_empty()) continue;
                        const staff_idx_t si = item->staff_idx();
                        if (item->is_dynamic()) {
                            dynamics.push_back({engrave::score::to_dynamic(item), source_m, idx, si, box});
                        }
                        const bool is_boundary_ann = item->is_dynamic() || item->is_staff_text() || item->is_expression() ||
                                                     item->is_rehearsal_mark() || item->is_tempo_text();
                        if (is_boundary_ann) {
                            if (si == top_visible_staff || item->system_flag()) {
                                boundary.top_items.push_back({item, source_m, idx, box});
                            }
                            if (si == bottom_visible_staff) {
                                boundary.bottom_items.push_back({item, source_m, idx, box});
                            }
                        }
                    }

                    if (seg->is_type(SegmentType::BAR_LINE_TYPES)) {
                        seg->for_each_effective_element([&](const EngravingItem *item) {
                            if (!item || !item->is_bar_line() || !item->visible() || !item->has_layout_data()) return;
                            const RectF box = item->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                            if (box.is_empty()) return;
                            barlines.push_back({engrave::score::to_bar_line(item), source_m, idx, box});
                        });
                    }

                    if (seg->is_chord_rest_type()) {
                        seg->for_each_effective_element([&](const EngravingItem *item) {
                            if (!item || !item->is_chord_rest()) return;
                            const auto *cr = engrave::score::to_chord_rest(item);
                            for (const Lyrics *lyric : cr->lyrics()) {
                                if (!lyric || !lyric->visible() || lyric->generated() || !lyric->has_layout_data()) continue;
                                const RectF box = lyric->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                                if (box.is_empty()) continue;
                                const staff_idx_t si = lyric->staff_idx();
                                if (idx >= first && idx <= last) {
                                    lyrics.push_back({lyric, source_m, idx, si, lyric->verse(), box});
                                }
                                if (si == top_visible_staff) boundary.top_items.push_back({lyric, source_m, idx, box});
                                if (si == bottom_visible_staff) boundary.bottom_items.push_back({lyric, source_m, idx, box});
                            }
                            if (cr->is_chord()) {
                                const Chord *chord = engrave::score::to_chord(cr);
                                for (const Articulation *art : chord->articulations()) {
                                    if (!art || !art->visible() || !art->has_layout_data()) continue;
                                    const RectF box = art->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                                    if (box.is_empty()) continue;
                                    articulations.push_back({art, source_m, idx, art->staff_idx(), box});
                                }
                            }
                            for (const Tuplet *t = cr->tuplet(); t; t = t->tuplet()) {
                                if (!seen_tuplets.insert(t).second) continue;
                                if (!t->visible() || !t->has_layout_data()) continue;
                                const staff_idx_t si = t->staff_idx();
                                if (const auto *num = t->number(); num && !num->bbox.is_empty()) {
                                    const RectF nbox = num->bbox.translated(t->page_pos() + num->effective_pos());
                                    if (!nbox.is_empty()) {
                                        tuplets.push_back({t, source_m, idx, si, nbox});
                                    }
                                }
                                const RectF tbox = t->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                                if (!tbox.is_empty()) {
                                    if (si == top_visible_staff) boundary.top_items.push_back({t, source_m, idx, tbox});
                                    if (si == bottom_visible_staff) boundary.bottom_items.push_back({t, source_m, idx, tbox});
                                }
                            }
                        });
                    }
                }
            }

            // Rule 2: DYNAMIC_HAIRPIN_COLLISION
            if (!dynamics.empty()) {
                loia::Vec<HairpinBox> hairpins;
                for (const auto &ref : system->segment_refs()) {
                    if (!ref.spanner || !ref.spanner->is_hairpin()) continue;
                    const Hairpin *hp = engrave::score::to_hairpin(ref.spanner);
                    if (!hp->visible()) continue;
                    const auto *seg = hp->text_line_segment_at(ref.seg_idx);
                    if (!seg || !seg->visible || seg->skip_draw) continue;
                    const RectF box = seg->bbox.translated(seg->page_pos(hp));
                    if (box.is_empty()) continue;
                    hairpins.push_back({hp, ref.seg_idx, seg->effective_staff_idx(hp), box});
                }
                if (!hairpins.empty()) {
                    for (const auto &d : dynamics) {
                        if (d.measure_idx < first || d.measure_idx > last) continue;
                        for (const auto &h : hairpins) {
                            if (d.staff != h.staff) continue;
                            if (!boxes_overlap(d.box, h.box, overlap_eps)) continue;

                            LintFinding finding{
                                .rule = LintRule::DYNAMIC_HAIRPIN_COLLISION,
                                .severity = Severity::WARNING,
                                .at = make_position(d.measure, d.measure_idx, *d.dyn),
                                .message = loia::String("Dynamic overlaps a hairpin on the same staff."),
                                .page = page_idx,
                                .system = sys_idx,
                            };
                            if (d.dyn->eid().is_valid()) finding.elements.push_back(from_engine(d.dyn->eid()));
                            if (h.hairpin->eid().is_valid()) finding.elements.push_back(from_engine(h.hairpin->eid()));
                            result.push_back(loia::move(finding));
                        }
                    }
                }
            }

            // Rule 3: LYRIC_CROWDING
            if (spatium > 0.0 && lyrics.size() >= 2u) {
                loia::sort(lyrics.begin(), lyrics.end(), [](const LyricBox &a, const LyricBox &b) noexcept {
                    if (a.staff != b.staff) return a.staff < b.staff;
                    if (a.verse != b.verse) return a.verse < b.verse;
                    if (a.box.left() != b.box.left()) return a.box.left() < b.box.left();
                    return a.box.right() < b.box.right();
                });
                for (loia::usize i = 1; i < lyrics.size(); ++i) {
                    const auto &prev = lyrics[i - 1];
                    const auto &curr = lyrics[i];
                    if (prev.staff != curr.staff || prev.verse != curr.verse) continue;
                    const auto syllabic = prev.lyric->syllabic();
                    if (syllabic != LyricsSyllabic::SINGLE && syllabic != LyricsSyllabic::END) continue;
                    if (!(prev.box.top() < curr.box.bottom() && curr.box.top() < prev.box.bottom())) continue;
                    const double gap_sp = (curr.box.left() - prev.box.right()) / spatium;
                    if (gap_sp >= lyric_min_gap_sp) continue;

                    LintFinding finding{
                        .rule = LintRule::LYRIC_CROWDING,
                        .severity = Severity::WARNING,
                        .at = make_position(prev.measure, prev.measure_idx, *prev.lyric),
                        .message = loia::format("Lyrics '{}' and '{}' have a tight horizontal gap ({:.2f} sp); consider increasing "
                                                "style 'lyricsMinDistance' (e.g. 0.75).",
                                                prev.lyric->plain_text(), curr.lyric->plain_text(), gap_sp),
                        .gap_sp = gap_sp,
                        .threshold_sp = lyric_min_gap_sp,
                        .page = page_idx,
                        .system = sys_idx,
                    };
                    if (prev.lyric->eid().is_valid()) finding.elements.push_back(from_engine(prev.lyric->eid()));
                    if (curr.lyric->eid().is_valid()) finding.elements.push_back(from_engine(curr.lyric->eid()));
                    result.push_back(loia::move(finding));
                }
            }

            // Rule 4: LYRIC_HYPHEN_BARLINE_COLLISION
            if (spatium > 0.0 && !barlines.empty()) {
                for (const auto &ref : system->segment_refs()) {
                    if (!ref.spanner || !ref.spanner->is_lyrics_line()) continue;
                    const LyricsLine *line = engrave::score::to_lyrics_line(ref.spanner);
                    if (!line->is_dash() || !line->visible()) continue;
                    const LyricsLineSegmentData *seg = line->lyrics_segment_at(ref.seg_idx);
                    if (!seg || !seg->visible || seg->skip_draw || seg->dashes.empty()) continue;
                    const Lyrics *lyric = line->lyrics();
                    const Measure *m = lyric ? lyric->find_measure() : score.tick2measure(line->tick());
                    const Measure *source_m = m && m->is_mm_rest() ? m->mm_rest_first() : m;
                    const int m_idx = source_m ? index_of(source_m) : -1;
                    const PointF origin = seg->page_pos(line);
                    const double half_w = 0.5 * line->absolute_from_spatium(line->line_width());
                    for (const auto &bl : barlines) {
                        const bool in_range = (m_idx >= first && m_idx <= last) || (bl.measure_idx >= first && bl.measure_idx <= last);
                        if (!in_range) continue;
                        bool hit = false;
                        double overlap_sp = 0.0;
                        for (const LineF &dash : seg->dashes) {
                            const double x1 = origin.x() + loia::min(dash.x1(), dash.x2());
                            const double x2 = origin.x() + loia::max(dash.x1(), dash.x2());
                            const double y1 = origin.y() + loia::min(dash.y1(), dash.y2()) - half_w;
                            const double y2 = origin.y() + loia::max(dash.y1(), dash.y2()) + half_w;
                            const double hx = loia::min(x2, bl.box.right()) - loia::max(x1, bl.box.left());
                            const double hy = loia::min(y2, bl.box.bottom()) - loia::max(y1, bl.box.top());
                            if (hx > 0.0 && hy > 0.0) {
                                hit = true;
                                overlap_sp = hx / spatium;
                                break;
                            }
                        }
                        if (!hit) continue;
                        const EngravingItem &anchor =
                            lyric ? static_cast<const EngravingItem &>(*lyric) : static_cast<const EngravingItem &>(*line);
                        LintFinding finding{
                            .rule = LintRule::LYRIC_HYPHEN_BARLINE_COLLISION,
                            .severity = Severity::WARNING,
                            .at = make_position(source_m ? source_m : bl.measure, m_idx >= 0 ? m_idx : bl.measure_idx, anchor),
                            .message = lyric ? loia::format("Lyric hyphen after '{}' intersects a barline; consider setting lyric "
                                                            "position='right' or widening the measure.",
                                                            lyric->plain_text()) :
                                               loia::String("Lyric hyphen intersects a barline."),
                            .gap_sp = -overlap_sp,
                            .threshold_sp = 0.0,
                            .page = page_idx,
                            .system = sys_idx,
                        };
                        if (lyric && lyric->eid().is_valid()) finding.elements.push_back(from_engine(lyric->eid()));
                        if (bl.barline->eid().is_valid()) finding.elements.push_back(from_engine(bl.barline->eid()));
                        result.push_back(loia::move(finding));
                    }
                }
            }

            // Rule 5: TUPLET_ARTICULATION_COLLISION
            if (spatium > 0.0 && !tuplets.empty() && !articulations.empty()) {
                for (const auto &t : tuplets) {
                    for (const auto &a : articulations) {
                        if (t.staff != a.staff) continue;
                        const bool in_range =
                            (t.measure_idx >= first && t.measure_idx <= last) || (a.measure_idx >= first && a.measure_idx <= last);
                        if (!in_range) continue;
                        const double gap_sp = box_distance_sp(t.box, a.box, spatium);
                        if (gap_sp >= tuplet_art_min_gap_sp) continue;

                        LintFinding finding{
                            .rule = LintRule::TUPLET_ARTICULATION_COLLISION,
                            .severity = Severity::WARNING,
                            .at = make_position(a.measure, a.measure_idx, *a.art),
                            .message = loia::format("Tuplet numeral and articulation have a tight gap ({:.2f} sp < {:.2f} sp); "
                                                    "consider adjusting tuplet placement/offset or measure stretch.",
                                                    gap_sp, tuplet_art_min_gap_sp),
                            .gap_sp = gap_sp,
                            .threshold_sp = tuplet_art_min_gap_sp,
                            .page = page_idx,
                            .system = sys_idx,
                        };
                        if (t.tuplet->eid().is_valid()) finding.elements.push_back(from_engine(t.tuplet->eid()));
                        if (a.art->eid().is_valid()) finding.elements.push_back(from_engine(a.art->eid()));
                        result.push_back(loia::move(finding));
                    }
                }
            }

            page_systems.push_back(loia::move(boundary));
        }

        // Rule 6: INTER_SYSTEM_PROXIMITY (adjacent musical systems on the same page)
        if (spatium > 0.0 && page_systems.size() >= 2u) {
            for (loia::usize si = 1; si < page_systems.size(); ++si) {
                const auto &upper = page_systems[si - 1];
                const auto &lower = page_systems[si];
                const BoundaryItem *best_u = nullptr;
                const BoundaryItem *best_l = nullptr;
                double min_gap_sp = inter_system_min_gap_sp;
                for (const auto &u : upper.bottom_items) {
                    for (const auto &l : lower.top_items) {
                        const double h_overlap = loia::min(u.box.right(), l.box.right()) - loia::max(u.box.left(), l.box.left());
                        if (h_overlap <= 0.0) continue;
                        const double gap_sp = (l.box.top() - u.box.bottom()) / spatium;
                        if (gap_sp < min_gap_sp) {
                            min_gap_sp = gap_sp;
                            best_u = &u;
                            best_l = &l;
                        }
                    }
                }
                if (!best_u || !best_l) continue;
                const bool in_range = (best_u->measure_idx >= first && best_u->measure_idx <= last) ||
                                      (best_l->measure_idx >= first && best_l->measure_idx <= last);
                if (!in_range) continue;

                LintFinding finding{
                    .rule = LintRule::INTER_SYSTEM_PROXIMITY,
                    .severity = Severity::WARNING,
                    .at = make_position(best_l->measure, best_l->measure_idx, *best_l->item),
                    .message = loia::format("Tight vertical gap ({:.2f} sp < {:.2f} sp) between {} in system {} and {} in system {}; "
                                            "consider increasing inter-system spacing.",
                                            min_gap_sp, inter_system_min_gap_sp, best_u->item->type_name(), upper.system_idx + 1,
                                            best_l->item->type_name(), lower.system_idx + 1),
                    .gap_sp = min_gap_sp,
                    .threshold_sp = inter_system_min_gap_sp,
                    .page = page_idx,
                    .system = lower.system_idx,
                };
                if (best_u->item->eid().is_valid()) finding.elements.push_back(from_engine(best_u->item->eid()));
                if (best_l->item->eid().is_valid()) finding.elements.push_back(from_engine(best_l->item->eid()));
                result.push_back(loia::move(finding));
            }
        }
    }

    return result;
}

} // namespace engrave::api
