// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;
import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {
static const auto break_types = [] {
    constexpr ElementType entries[] = {
        ElementType::TEMPO_TEXT,
        ElementType::REHEARSAL_MARK,
        ElementType::HARMONY,
        ElementType::STAFF_TEXT,
        ElementType::EXPRESSION,
        ElementType::DYNAMIC,
        ElementType::SYSTEM_TEXT,
        ElementType::TRIPLET_FEEL,
        ElementType::PLAYTECH_ANNOTATION,
        ElementType::CAPO,
        ElementType::INSTRUMENT_CHANGE,
        ElementType::STRING_TUNINGS,
        ElementType::SYMBOL,
        ElementType::FRET_DIAGRAM,
        ElementType::HARP_DIAGRAM,
        ElementType::PLAY_COUNT_TEXT,
        ElementType::FERMATA,
    };
    return loia::HashSet<ElementType>::from_span(entries);
}();

static const auto always_break_types = [] {
    constexpr ElementType entries[] = {ElementType::TEMPO_TEXT, ElementType::REHEARSAL_MARK};
    return loia::HashSet<ElementType>::from_span(entries);
}();

static const auto conditional_break_types = [] {
    constexpr ElementType entries[] = {
        ElementType::HARMONY,
        ElementType::STAFF_TEXT,
        ElementType::EXPRESSION,
        ElementType::DYNAMIC,
        ElementType::SYSTEM_TEXT,
        ElementType::TRIPLET_FEEL,
        ElementType::PLAYTECH_ANNOTATION,
        ElementType::CAPO,
        ElementType::INSTRUMENT_CHANGE,
        ElementType::STRING_TUNINGS,
        ElementType::SYMBOL,
        ElementType::FRET_DIAGRAM,
        ElementType::HARP_DIAGRAM,
    };
    return loia::HashSet<ElementType>::from_span(entries);
}();

// MMRs are chosen before stave sharing can expose music on the shared or origin staves.
static bool staff_contributes_to_mm_rest(const Staff *staff) {
    const auto *shared = staff->part()->shared_part();
    return staff->show() || (shared && shared->show() && shared->visible_staves_count() > 0);
}

bool valid_mm_rest_measure(const Score &score, const Measure *m) {
    if (m->exclude_from_numbering()) {
        return false;
    }

    const loia::usize nstaves = score.nstaves();
    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        if (staff_contributes_to_mm_rest(score.staff(staff_idx)) && m->is_measure_repeat_group(staff_idx)) {
            return false;
        }
    }

    int n = 0;
    for (const auto *s : m->segments_view()) {
        for (const EngravingItem *e : s->annotations()) {
            if (e->staff_idx() >= nstaves || !staff_contributes_to_mm_rest(e->staff()) || !e->visible()) {
                continue;
            }
            if (engrave::base::contains(break_types, e->type()) && !s->rtick().is_zero()) {
                // play count text and fermatas are permitted at the end of a measure
                if (!e->is_play_count_text() && !e->is_fermata()) {
                    return false;
                }
            }
        }
        loia::usize tracks = score.ntracks();
        if (!s->is_chord_rest_type()) {
            continue;
        }
        bool rest_found = false;
        for (track_idx_t track = 0; track < tracks; ++track) {
            if ((track % ::engrave::score::voices) == 0 && !staff_contributes_to_mm_rest(score.staff(track2staff(track)))) {
                track += ::engrave::score::voices - 1;
                continue;
            }
            if (!s->element(track)) {
                continue;
            }
            if (!s->element(track)->is_rest()) {
                return false;
            } else {
                bool is_non_empty_irregular = m->is_irregular() && !to_rest(s->element(track))->is_full_measure_rest();
                if (is_non_empty_irregular) {
                    return false;
                }
            }
            rest_found = true;
        }
        for (const EngravingItem *e : s->annotations()) {
            if (e->is_fermata()) {
                return false;
            }
        }
        if (rest_found) {
            ++n;
        }
        // measure is not empty if there is more than one rest
        if (n > 1) {
            return false;
        }
    }
    return true;
}

bool break_mmr_for_element(const Measure *measure, const Measure *prev_measure, const Score &score) {
    auto break_for_annotation = [&](const EngravingItem *e) {
        if (engrave::base::contains(always_break_types, e->type())) {
            return true;
        }
        bool break_for_element = e->system_flag() || (e->staff_idx() < score.nstaves() && staff_contributes_to_mm_rest(e->staff()));
        if (engrave::base::contains(conditional_break_types, e->type()) && break_for_element) {
            return true;
        }
        return false;
    };

    // break for marker in this measure
    for (const EngravingItem *e : measure->el()) {
        if (e->is_marker()) {
            const Marker *mark = to_marker(e);
            if (!(mark->align() == AlignH::RIGHT)) {
                return true;
            }
        }
    }

    for (const auto *s : measure->segments_view()) {
        for (const EngravingItem *e : s->annotations()) {
            if (!e->visible()) {
                continue;
            }
            if (break_for_annotation(e)) {
                return true;
            }
        }
        for (loia::usize staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
            if (!staff_contributes_to_mm_rest(score.staff(staff_idx))) {
                continue;
            }
            const EngravingItem *e = s->element(staff_idx * ::engrave::score::voices);
            if (!e || e->generated()) {
                continue;
            }
            if (s->is_start_repeat_bar_line_type()) {
                return true;
            }
            if (s->is_type(SegmentType::KEY_SIG | SegmentType::TIME_SIG) && measure->tick().is_not_zero()) {
                return true;
            }
            if (s->is_clef_type()) {
                if (s->tick() != measure->end_tick() && measure->tick().is_not_zero()) {
                    return true;
                }
            }
        }
    }

    if (!prev_measure) {
        return false;
    }

    // break for marker & jump in previous measure
    for (const EngravingItem *e : prev_measure->el()) {
        if (e->is_jump()) {
            return true;
        } else if (e->is_marker()) {
            const Marker *mark = to_marker(e);
            if (mark->align() == AlignH::RIGHT) {
                return true;
            }
        }
    }

    // Break for breaths and annotations found mid-way into the previous measure
    for (const auto *s : prev_measure->segments_view()) {
        for (loia::usize staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
            if (!staff_contributes_to_mm_rest(score.staff(staff_idx))) {
                continue;
            }
            const EngravingItem *e = s->element(staff_idx * ::engrave::score::voices);
            if (!e || e->generated()) {
                continue;
            }
            if (s->is_breath_type()) {
                return true;
            }
        }

        for (const EngravingItem *e : s->annotations()) {
            if (!e->visible()) {
                continue;
            }
            if (e->rtick() == Fraction(0, 1)) {
                continue;
            }
            if (break_for_annotation(e) || e->is_fermata()) {
                return true;
            }
        }
    }

    // Break for non-normal end barline in previous measure
    const Segment *end_bar_seg = prev_measure->find_segment_r(SegmentType::END_BAR_LINE, prev_measure->ticks());
    if (end_bar_seg) {
        for (loia::usize staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
            const BarLine *bl = to_bar_line(end_bar_seg->element(staff_idx * ::engrave::score::voices));
            if (!bl) {
                continue;
            }
            BarLineType t = bl->bar_line_type();
            if (t != BarLineType::NORMAL && t != BarLineType::BROKEN && t != BarLineType::DOTTED && !bl->generated()) {
                return true;
            } else {
                break;
            }
        }
    }

    // Break for courtesy clefs/sigs at the end of the previous measure,
    // only if the element is on a visible staff
    auto has_visible_element = [&score](const Segment *seg) -> bool {
        for (loia::usize staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
            if (!staff_contributes_to_mm_rest(score.staff(staff_idx))) {
                continue;
            }
            const EngravingItem *e = seg->element(staff_idx * ::engrave::score::voices);
            if (e && !e->generated()) {
                return true;
            }
        }
        return false;
    };

    if (const Segment *clef_seg = prev_measure->find_segment(SegmentType::CLEF, measure->tick())) {
        if (has_visible_element(clef_seg)) {
            return true;
        }
    }
    if (const Segment *ts_seg = prev_measure->find_segment(SegmentType::TIME_SIG_TYPES, measure->tick())) {
        if (has_visible_element(ts_seg)) {
            return true;
        }
    }
    if (const Segment *ks_seg = prev_measure->find_segment(SegmentType::KEY_SIG_TYPES, measure->tick())) {
        if (has_visible_element(ks_seg)) {
            return true;
        }
    }

    return false;
}

//---------------------------------------------------------
//  breakMultiMeasureRest
//    return true if this measure should start a new
//    multi measure rest
//---------------------------------------------------------

bool break_multi_measure_rest(const Score &score, const Measure *m) {
    if (m->break_multi_measure_rest()) {
        return true;
    }

    if (m->repeat_start() || (m->prev_measure() && m->prev_measure()->repeat_end()) || (m->is_irregular()) ||
        (m->prev_measure() && m->prev_measure()->is_irregular()) || (m->prev_measure() && (m->prev_measure()->section_break()))) {
        return true;
    }

    static const auto break_spanner_types = [] {
        constexpr ElementType entries[] = {
            ElementType::VOLTA,
            ElementType::GRADUAL_TEMPO_CHANGE,
            ElementType::TEXTLINE,
        };
        return loia::FlatSet<ElementType>::from_span(entries);
    }();
    // Break for spanners/textLines in this measure
    auto sl = score.spanner_map().find_overlapping(m->tick().ticks(), m->end_tick().ticks());
    for (auto i : sl) {
        const Spanner *s = i.value;
        if (!s->visible()) {
            continue;
        }
        Fraction spanner_start = s->tick();
        Fraction spanner_end = s->tick2();
        Fraction measure_start = m->tick();
        Fraction measure_end = m->end_tick();
        bool spanner_starts_inside = spanner_start >= measure_start && spanner_start < measure_end;
        bool spanner_ends_inside = spanner_end >= measure_start && spanner_end < measure_end;
        if (engrave::base::contains(break_spanner_types, s->type()) && (spanner_starts_inside || spanner_ends_inside)) {
            return true;
        }
    }
    // Break for spanners/textLines starting or ending mid-way inside the *previous* measure
    const Measure *prev_meas = m->prev_measure();
    if (prev_meas) {
        auto prev_meas_spanners = score.spanner_map().find_overlapping(prev_meas->tick().ticks(), prev_meas->end_tick().ticks());
        for (auto i : prev_meas_spanners) {
            const Spanner *s = i.value;
            if (!s->visible()) {
                continue;
            }
            Fraction spanner_start = s->tick();
            Fraction spanner_end = s->tick2();
            Fraction measure_start = prev_meas->tick();
            Fraction measure_end = prev_meas->end_tick();
            bool spanner_starts_inside = spanner_start > measure_start && spanner_start < measure_end;
            bool spanner_ends_inside = spanner_end > measure_start && spanner_end < measure_end;
            if (engrave::base::contains(break_spanner_types, s->type()) && (spanner_starts_inside || spanner_ends_inside)) {
                return true;
            }
        }
    }

    return break_mmr_for_element(m, prev_meas, score);
}

} // namespace

bool mm_rest_annotation(ElementType type) { return engrave::base::contains(break_types, type); }

MMRestRun mm_rest_run(const Score &score, const MStyle &style, const Measure *first) {
    MMRestRun run{first};
    if (!score.nstaves() || !style.style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) return run;
    for (const Measure *m = first; m && valid_mm_rest_measure(score, m);) {
        if (run.count && break_multi_measure_rest(score, m)) break;
        ++run.count;
        run.duration += m->ticks();
        run.last = m;
        const auto *next = score.layout_options().is_show_v_box ? m->next() : m->next_measure();
        m = next && next->is_measure() ? to_measure(next) : nullptr;
    }
    if (run.count < style.style_i(Sid::MIN_EMPTY_MEASURES)) return {first};
    return run;
}

loia::Vec<MMRestRun> mm_rest_plan(const Score &score, const MStyle &style) {
    LayoutReadBarrier barrier;
    loia::Vec<MMRestRun> runs;
    if (!style.style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) return runs;
    for (const Measure *m = score.first_measure(); m;) {
        auto run = mm_rest_run(score, style, m);
        if (run.last) runs.push_back(run);
        m = (run.last ? run.last : m)->next_measure();
    }
    return runs;
}
} // namespace engrave::score
