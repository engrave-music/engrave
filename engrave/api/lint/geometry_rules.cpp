// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::api {
namespace {

using engrave::score::Dynamic;
using engrave::score::EngravingItem;
using engrave::score::Hairpin;
using engrave::score::LdAccess;
using engrave::score::Lyrics;
using engrave::score::LyricsSyllabic;
using engrave::score::Measure;
using engrave::score::MeasureBase;
using engrave::score::RectF;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::SegmentType;
using engrave::score::staff_idx_t;

bool boxes_overlap(const RectF &a, const RectF &b, double eps) noexcept {
    if (a.is_empty() || b.is_empty()) return false;
    const double left = loia::max(a.left(), b.left());
    const double right = loia::min(a.right(), b.right());
    const double top = loia::max(a.top(), b.top());
    const double bottom = loia::min(a.bottom(), b.bottom());
    return (right - left) > eps && (bottom - top) > eps;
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

    const double spatium = score.style().spatium();
    const double overlap_eps = 0.05 * spatium;
    constexpr double lyric_min_gap_sp = 0.45;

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

    const auto &output = store->score_output();
    for (const auto *page : output.pages) {
        if (!page) continue;
        for (const auto *system : page->systems()) {
            if (!system) continue;

            // Collect musical measures on this system.
            loia::Vec<const Measure *> sys_measures;
            for (const MeasureBase *mb : system->measures()) {
                if (!mb || !mb->is_measure()) continue;
                sys_measures.push_back(engrave::score::to_measure(mb));
            }

            // Rule 1: ONE_BAR_SYSTEM
            if (total_measures > 1 && sys_measures.size() == 1u) {
                const Measure *only = sys_measures.front();
                const auto idx_it = measure_indices.find(only);
                const int idx = idx_it != measure_indices.end() ? idx_it->second : -1;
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
                    };
                    if (only->eid().is_valid()) finding.elements.push_back(from_engine(only->eid()));
                    result.push_back(loia::move(finding));
                }
            }

            // Rule 2: DYNAMIC_HAIRPIN_COLLISION
            loia::Vec<DynamicBox> dynamics;
            for (const Measure *m : sys_measures) {
                const Measure *source_m = m->is_mm_rest() ? m->mm_rest_first() : m;
                const auto idx_it = measure_indices.find(source_m);
                const int idx = idx_it != measure_indices.end() ? idx_it->second : -1;
                for (const auto *seg : m->segments_view()) {
                    for (const EngravingItem *item : seg->annotations()) {
                        if (!item || !item->is_dynamic() || !item->visible() || !item->has_layout_data()) continue;
                        const Dynamic *dyn = engrave::score::to_dynamic(item);
                        const RectF box = dyn->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                        if (box.is_empty()) continue;
                        dynamics.push_back({dyn, source_m, idx, dyn->staff_idx(), box});
                    }
                }
            }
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

                            auto offset = d.dyn->tick() - d.measure->tick();
                            if (offset < engrave::score::Fraction(0, 1)) offset = engrave::score::Fraction(0, 1);
                            offset.reduce();
                            engrave::Position at;
                            if (d.measure->eid().is_valid()) at.measure = from_engine(d.measure->eid());
                            at.offset = {offset.numerator64(), offset.denominator64()};
                            at.staff = static_cast<int>(engrave::score::track2staff(d.dyn->track()));
                            at.voice = static_cast<int>(engrave::score::track2voice(d.dyn->track()));
                            at.measure_index = d.measure_idx;
                            at.printed_measure = printed_of(d.measure);

                            LintFinding finding{
                                .rule = LintRule::DYNAMIC_HAIRPIN_COLLISION,
                                .severity = Severity::WARNING,
                                .at = at,
                                .message = loia::String("Dynamic overlaps a hairpin on the same staff."),
                            };
                            if (d.dyn->eid().is_valid()) finding.elements.push_back(from_engine(d.dyn->eid()));
                            if (h.hairpin->eid().is_valid()) finding.elements.push_back(from_engine(h.hairpin->eid()));
                            result.push_back(loia::move(finding));
                        }
                    }
                }
            }

            // Rule 3: LYRIC_CROWDING
            if (spatium > 0.0) {
                loia::Vec<LyricBox> lyrics;
                for (const Measure *m : sys_measures) {
                    const Measure *source_m = m->is_mm_rest() ? m->mm_rest_first() : m;
                    const auto idx_it = measure_indices.find(source_m);
                    const int idx = idx_it != measure_indices.end() ? idx_it->second : -1;
                    if (idx < first || idx > last) continue;
                    for (const auto *seg : m->segments_view(SegmentType::CHORD_REST)) {
                        seg->for_each_effective_element([&](const EngravingItem *item) {
                            if (!item || !item->is_chord_rest()) return;
                            const auto *cr = engrave::score::to_chord_rest(item);
                            for (const Lyrics *lyric : cr->lyrics()) {
                                if (!lyric || !lyric->visible() || lyric->generated() || !lyric->has_layout_data()) continue;
                                const RectF box = lyric->page_bounding_rect(LdAccess::MAYBE_NOTINITED);
                                if (box.is_empty()) continue;
                                lyrics.push_back({lyric, source_m, idx, lyric->staff_idx(), lyric->verse(), box});
                            }
                        });
                    }
                }
                if (lyrics.size() >= 2u) {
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

                        auto offset = prev.lyric->tick() - prev.measure->tick();
                        if (offset < engrave::score::Fraction(0, 1)) offset = engrave::score::Fraction(0, 1);
                        offset.reduce();
                        engrave::Position at;
                        if (prev.measure->eid().is_valid()) at.measure = from_engine(prev.measure->eid());
                        at.offset = {offset.numerator64(), offset.denominator64()};
                        at.staff = static_cast<int>(engrave::score::track2staff(prev.lyric->track()));
                        at.voice = static_cast<int>(engrave::score::track2voice(prev.lyric->track()));
                        at.measure_index = prev.measure_idx;
                        at.printed_measure = printed_of(prev.measure);

                        LintFinding finding{
                            .rule = LintRule::LYRIC_CROWDING,
                            .severity = Severity::WARNING,
                            .at = at,
                            .message = loia::format("Lyrics '{}' and '{}' have a tight horizontal gap ({:.2f} sp); consider increasing "
                                                    "style 'lyricsMinDistance' (e.g. 0.75).",
                                                    prev.lyric->plain_text(), curr.lyric->plain_text(), gap_sp),
                        };
                        if (prev.lyric->eid().is_valid()) finding.elements.push_back(from_engine(prev.lyric->eid()));
                        if (curr.lyric->eid().is_valid()) finding.elements.push_back(from_engine(curr.lyric->eid()));
                        result.push_back(loia::move(finding));
                    }
                }
            }
        }
    }

    return result;
}

} // namespace engrave::api
