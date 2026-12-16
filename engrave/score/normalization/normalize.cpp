// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

using namespace engrave::score;

// ---------------------------------------------------------------------------
// Invalidation bookkeeping
// ---------------------------------------------------------------------------

static void insert_span(loia::Vec<NormalizeSpan> &spans, const NormalizeSpan &span) {
    if (spans.empty() || spans.back().end < span.start) {
        spans.push_back(span);
        return;
    }
    const auto at = loia::lower_bound(spans.begin(), spans.end(), span.start,
                                      [](const NormalizeSpan &s, const Fraction &start) noexcept { return s.end < start; });
    if (at != spans.end() && at->start <= span.start && span.end <= at->end) return;
    NormalizeSpan merged = span;
    auto last = at;
    while (last != spans.end() && last->start <= merged.end) {
        merged.start = loia::min(merged.start, last->start);
        merged.end = loia::max(merged.end, last->end);
        ++last;
    }
    const auto index = static_cast<loia::usize>(at - spans.begin());
    if (last == at) {
        spans.insert(spans.begin() + index, merged);
    } else {
        spans[index] = merged;
        if (at + 1 != last) spans.erase(at + 1, last);
    }
}

static void merge_spans(loia::Vec<NormalizeSpan> &dest, const loia::Vec<NormalizeSpan> &source) {
    if (source.empty()) return;
    loia::Vec<NormalizeSpan> merged;
    merged.reserve(dest.size() + source.size());
    loia::usize i = 0, j = 0;
    while (i < dest.size() || j < source.size()) {
        const auto &span = j == source.size() || (i < dest.size() && dest[i].start < source[j].start) ? dest[i++] : source[j++];
        if (merged.empty() || merged.back().end < span.start)
            merged.push_back(span);
        else
            merged.back().end = loia::max(merged.back().end, span.end);
    }
    dest = loia::move(merged);
}

void engrave::score::NormalizeState::mark_full(NormalizeDeps reason) {
    ++generation;
    scope = Scope::FULL;
    spans.clear();
    deps |= reason;
}

void engrave::score::NormalizeState::mark_span(const NormalizeSpan &span) {
    ++generation;
    if (scope == Scope::FULL) return;
    scope = Scope::MEASURES;
    insert_span(spans, span);
}

void engrave::score::NormalizeState::mark_pending_full(NormalizeDeps reason) {
    ++generation;
    pending_scope = Scope::FULL;
    pending_spans.clear();
    pending_deps |= reason;
}

void engrave::score::NormalizeState::mark_pending_span(const NormalizeSpan &span) {
    ++generation;
    if (pending_scope == Scope::FULL) return;
    pending_scope = Scope::MEASURES;
    insert_span(pending_spans, span);
}

void engrave::score::NormalizeState::clear_pending() noexcept {
    pending_scope = Scope::CLEAN;
    pending_spans.clear();
    pending_deps = 0;
}

void engrave::score::NormalizeState::merge_scope_into_repair() {
    if (scope == Scope::CLEAN) return;
    if (scope == Scope::FULL || repair_scope == Scope::FULL) {
        repair_scope = Scope::FULL;
        repair_spans.clear();
        repair_deps |= deps;
        return;
    }
    repair_scope = Scope::MEASURES;
    merge_spans(repair_spans, spans);
    repair_deps |= deps;
}

void engrave::score::NormalizeState::merge_repair_into_scope() {
    if (repair_scope == Scope::CLEAN) return;
    if (repair_scope == Scope::FULL || scope == Scope::FULL) {
        scope = Scope::FULL;
        spans.clear();
        deps |= repair_deps;
        return;
    }
    scope = Scope::MEASURES;
    merge_spans(spans, repair_spans);
    deps |= repair_deps;
}

void engrave::score::NormalizeState::clear_repair() noexcept {
    repair_scope = Scope::CLEAN;
    repair_spans.clear();
    repair_deps = 0;
}

// Before its content pass a queued score still takes new work into its own
// state; afterwards writes are kept apart so the run neither loses them nor
// treats its own output as new input.
static void record_full(Score &score, NormalizeDeps reason) {
    score.capture_hot_header();
    auto &state = score.normalize_state;
    if (state.pass == NormalizeState::Pass::ACTIVE || state.pass == NormalizeState::Pass::DONE)
        state.mark_pending_full(reason);
    else
        state.mark_full(reason);
}

static void record_span(Score &score, const NormalizeSpan &span) {
    score.capture_hot_header();
    auto &state = score.normalize_state;
    if (state.pass == NormalizeState::Pass::ACTIVE || state.pass == NormalizeState::Pass::DONE)
        state.mark_pending_span(span);
    else
        state.mark_span(span);
}

static void record_document_full(MasterScore &master, NormalizeDeps reason) {
    record_full(master, reason);
    for (Excerpt *excerpt : master.excerpts()) {
        if (auto *score = excerpt->excerpt_score()) record_full(*score, reason);
    }
}

void engrave::score::invalidate_normalization(Score &score, NormalizeDeps reason) {
    auto &state = score.normalize_state;
    if (state.running || score.is_layout_locked()) return;
    score.capture_hot_header();
    state.mark_full(reason);
}

static void invalidate_document(MasterScore &master, NormalizeDeps reason) {
    invalidate_normalization(master, reason);
    for (Excerpt *excerpt : master.excerpts()) {
        if (auto *score = excerpt->excerpt_score()) invalidate_normalization(*score, reason);
    }
}

static bool span_covered(const NormalizeState &state, Fraction start, Fraction end) {
    if (state.scope == NormalizeState::Scope::FULL) return true;
    if (state.scope != NormalizeState::Scope::MEASURES) return false;
    for (const auto &span : state.spans) {
        if (span.start <= start && end <= span.end) return true;
    }
    return false;
}

static bool layout_request_covered(const MasterScore &master, const EngravingItem *item) {
    // Wide coordinate-only repaints (item == nullptr) do not carry semantic debt during a session.
    if (!item) return true;
    const auto &changed = master.cmd_state().changes.changed_objects;
    if (item->is_layout_owned() || changed.contains(item)) return true;
    for (const auto *at = item->parent(); at && !at->is_segment() && !at->is_measure_base() && !at->is_score(); at = at->parent()) {
        if (changed.contains(at)) return true;
    }
    // Unattached items configured before add_element_tracked are recorded when attached.
    if (const auto *registry = master.eid_register(); registry && registry->tracking_ids()) {
        if (!registry->live_item(registry->handle_of(item))) return true;
    }
    if (item->score() && (item->is_measure() || item->is_segment())) {
        const auto *measure = item->is_measure() ? to_measure(item) : to_segment(item)->measure();
        if (measure && span_covered(item->score()->normalize_state, measure->tick(), measure->end_tick())) return true;
    }
    return false;
}

void engrave::score::invalidate_normalization_at(MasterScore &master, const EngravingItem *item) {
    if (master.normalize_tracking.running_depth > 0) return;
    // Suppress wide repaint invalidation only when the requesting item is
    // layout-owned, unattached, or already in the active session's write tracker.
    if (!master.normalize_tracking.force_full && master.mutation_session()->is_active() && layout_request_covered(master, item)) return;
    invalidate_document(master, normalize_dep::general);
}

static bool note_reaches_out(const Note &note) {
    return note.tie_for() || note.tie_back() || !note.spanner_for().empty() || !note.spanner_back().empty();
}

// Whether a rhythm event depends on, or is depended on by, anything outside
// its measure that a measure-local pass would not repair.
static bool reaches_out(const ChordRest &cr) {
    if (cr.tuplet() || cr.staff_move() || cr.stored_staff_move() || !cr.lyrics().empty()) return true;
    if (!cr.is_chord()) return false;
    const Chord &chord = *to_chord(&cr);
    for (const Chord *grace : chord.grace_notes())
        if (reaches_out(*grace)) return true;
    for (const Note *note : chord.notes())
        if (note_reaches_out(*note)) return true;
    return false;
}

static NormalizeDeps dependency_of(const EngravingObject &object) {
    switch (object.type()) {
        case ElementType::MEASURE:
        case ElementType::HBOX:
        case ElementType::VBOX:
        case ElementType::TBOX:
        case ElementType::LAYOUT_BREAK:
        case ElementType::SPACER:
        case ElementType::MMREST: return normalize_dep::timeline;
        case ElementType::BAR_LINE:
        case ElementType::VOLTA:
        case ElementType::MARKER:
        case ElementType::JUMP:
        case ElementType::MEASURE_REPEAT: return normalize_dep::repeats;
        case ElementType::CLEF:
        case ElementType::KEYSIG:
        case ElementType::TIMESIG:
        case ElementType::STAFFTYPE_CHANGE: return normalize_dep::signatures;
        case ElementType::HARMONY:
        case ElementType::FRET_DIAGRAM:
        case ElementType::FBOX: return normalize_dep::fret_boxes;
        case ElementType::PART:
        case ElementType::STAFF:
        case ElementType::SHARED_PART:
        case ElementType::INSTRUMENT_CHANGE: return normalize_dep::midi_mapping;
        case ElementType::TUPLET:
        case ElementType::LYRICS:
        case ElementType::ORNAMENT:
        case ElementType::BEND:
        case ElementType::TREMOLO_TWOCHORD: return normalize_dep::anchors;
        default: break;
    }
    if (object.is_spanner()) return normalize_dep::anchors;
    return normalize_dep::general;
}

// The source measure whose local normalization covers a mutation of object,
// or nothing when the mutation can reach other measures or scores.
static loia::Optional<NormalizeSpan> measure_local_span(const EngravingObject &object, NormalizeDeps &reason) {
    reason = dependency_of(object);
    switch (object.type()) {
        case ElementType::NOTE:
        case ElementType::CHORD:
        case ElementType::REST:
        case ElementType::ACCIDENTAL:
        case ElementType::ARTICULATION:
        case ElementType::NOTEDOT:
        case ElementType::STEM:
        case ElementType::HOOK:
        case ElementType::FINGERING:
        case ElementType::DYNAMIC:
        case ElementType::EXPRESSION:
        case ElementType::STAFF_TEXT:
        case ElementType::SYSTEM_TEXT:
        case ElementType::REHEARSAL_MARK:
        case ElementType::SYMBOL:
        case ElementType::FERMATA: break;
        case ElementType::SEGMENT:
            if (to_segment(&object)->is_chord_rest_type()) break;
            reason = normalize_dep::signatures;
            return loia::nullopt;
        default: return loia::nullopt;
    }
    reason = normalize_dep::anchors;
    if (object.is_note() && note_reaches_out(*to_note(&object))) return loia::nullopt;
    const Measure *measure = nullptr;
    for (const EngravingObject *at = &object; at; at = at->parent()) {
        if (at->is_chord_rest() && reaches_out(*to_chord_rest(at))) return loia::nullopt;
        if (at->is_measure()) {
            measure = to_measure(at);
            break;
        }
    }
    reason = normalize_dep::general;
    if (!measure || measure->score() != object.score() || measure->is_mm_rest()) return loia::nullopt;
    return NormalizeSpan{measure->tick(), measure->end_tick()};
}

static bool local_line(const EngravingObject &object) {
    if (object.type() == ElementType::SLUR) {
        const auto *slur = to_slur(&object);
        return !slur->is_incoming() && !slur->is_outgoing();
    }
    return (object.is_hairpin() || object.is_text_line() || object.is_pedal() || object.is_vibrato()) &&
           to_spanner(&object)->anchor() == Spanner::Anchor::SEGMENT;
}

void engrave::score::record_normalize_change(EngravingObject &object, bool adding) {
    Score *score = object.score();
    if (!score) return;
    MasterScore &master = *score->master_score();
    auto &tracking = master.normalize_tracking;
    if (tracking.force_full) {
        // Reference mode: every mutation dirties every idle score in full.
        invalidate_document(master, normalize_dep::general);
        return;
    }
    // A newly attached ordinary line has no old search range. If both
    // endpoints are local, only its own anchors need derivation. Further
    // property writes on the same new line join this work item.
    auto &state = score->normalize_state;
    if (!state.running && local_line(object)) {
        const auto &line = *to_spanner(&object);
        const auto id = SpannerId{line.dom_id()};
        // linked_clone records the link before changing ownership to the
        // excerpt. The subsequent attachment supplies the actual score.
        if (!adding && !score->spanner_map().contains(id)) return;
        if (adding || state.added_spanner_ids.contains(id)) {
            const auto *bar = score->tick2measure(line.tick());
            if (bar && bar->tick() <= line.tick() && line.tick() < line.tick2() && line.tick2() <= bar->end_tick()) {
                score->capture_hot_header();
                if (state.added_spanner_ids.insert(id).second) state.added_spanners.push_back(id);
                if (!state.dirty()) state.scope = NormalizeState::Scope::MEASURES;
                ++state.generation;
                return;
            }
        }
    }
    NormalizeDeps reason = 0;
    if (const auto span = measure_local_span(object, reason)) {
        record_span(*score, *span);
        return;
    }
    // An edit may reach anything; normalization writes stay in their score
    // (linked copies are recorded by their own mutations).
    if (!tracking.running_depth)
        record_document_full(master, reason);
    else
        record_full(*score, reason);
}

// ---------------------------------------------------------------------------
// Measure-scoped & full orchestration across derive / repair phases
// ---------------------------------------------------------------------------

static bool needs_normalization(const Score &score, const NormalizeOptions &options, bool include_repair) {
    const auto &state = score.normalize_state;
    if (state.running) return false;
    if (state.dirty() || state.rebuild_midi_mapping || score.need_update_ticks_and_time_sig_map() ||
        (options.include_hidden_staves && !state.includes_hidden_staves)) {
        return true;
    }
    return include_repair && state.repair_dirty();
}

template <class F>
static bool for_span_measures(Score &score, const NormalizeSpan &span, F &&visit) {
    Measure *measure = score.tick2measure(span.start);
    if (!measure || measure->tick() != span.start) return false;
    for (auto *current : score.measures_view().from(measure->list_index())) {
        if (current->tick() >= span.end) break;
        if (!visit(current)) return false;
    }
    return true;
}

// A dirty span qualifies when it still starts a measure and nothing in it
// reaches another measure. Check registered lines and reject events with a
// tie, note-anchored line, tuplet, lyric or cross-staff move.
static bool span_is_local(Score &score, const NormalizeSpan &span) {
    for (const auto &hit : score.spanner_map().find_overlapping(span.start.ticks(), span.end.ticks())) {
        // Pitch, marks and appearance cannot change the selected chord or
        // segment. The index includes lines merely touching a boundary.
        const auto *line = hit.value;
        const auto *session = score.master_score()->mutation_session();
        if (!session->is_active() || session->impact.scope > EditScope::TrackLocal || (session->impact.effects & edit_effect::rhythm) ||
            !local_line(*line) ||
            (line->tick() < span.end && line->tick2() > span.start && (line->tick() < span.start || line->tick2() > span.end)))
            return false;
    }
    return for_span_measures(score, span, [](Measure *measure) {
        if (measure->is_mm_rest()) return false;
        for (const Segment &segment : measure->segments()) {
            for (const EngravingItem *item : segment.elist()) {
                if (item && item->is_chord_rest() && reaches_out(*to_chord_rest(item))) return false;
            }
        }
        return true;
    });
}

static bool narrow_eligible(Score &score, const NormalizeOptions &options) {
    const auto &state = score.normalize_state;
    if (state.scope != NormalizeState::Scope::MEASURES || state.deps != 0 || state.rebuild_midi_mapping || state.melisma_lyrics)
        return false;
    if (score.need_update_ticks_and_time_sig_map() || !state.includes_hidden_staves || !options.include_hidden_staves) return false;
    if (score.style().style_b(Sid::CROSS_MEASURE_VALUES)) return false;
    for (const auto &span : state.spans) {
        if (!span_is_local(score, span)) return false;
    }
    return true;
}

static bool span_visited(const loia::Vec<NormalizeSpan> &visited, const NormalizeSpan &span) {
    const auto it = loia::lower_bound(visited.begin(), visited.end(), span.start,
                                      [](const NormalizeSpan &done, const Fraction &start) noexcept { return done.end < start; });
    return it != visited.end() && it->start <= span.start && span.end <= it->end;
}

static bool run_measure_content(Score &score, Measure *measure, const NormalizeOptions &options, bool run_derive, bool run_repair) {
    if (run_derive) detail::derive_measure_content(score, measure, options);
    if (run_repair) return detail::repair_measure_content(score, measure, options);
    return false;
}

static void run_full_content(Score &score, const NormalizeOptions &options, NormalizeStats &stats, bool run_derive, bool run_repair) {
    if (run_repair) detail::repair_fret_boxes(score, stats);
    score.capture_hot_header();
    auto &state = score.normalize_state;
    if (!options.include_hidden_staves && score.all_staves_invisible()) {
        if (run_repair) state.melisma_lyrics = true; // not inspected
        return;
    }
    bool melisma = false;
    for (auto *measure : score.measures_view()) {
        ++stats.measure_visits;
        melisma |= run_measure_content(score, measure, options, run_derive, run_repair);
    }
    if (run_repair) state.melisma_lyrics = melisma;
}

// Content pass over the dirty measures of one score, following its own writes
// into measures it has not visited yet. Returns false when it fell back to the
// whole score.
static bool run_dirty_content(Score &score, const NormalizeOptions &options, NormalizeStats &stats, bool run_derive, bool run_repair) {
    score.capture_hot_header();
    auto &state = score.normalize_state;
    if (state.scope == NormalizeState::Scope::FULL) {
        // A write before this pass (from an earlier score) was not local.
        run_full_content(score, options, stats, run_derive, run_repair);
        return false;
    }
    loia::Vec<NormalizeSpan> visited;
    loia::Vec<NormalizeSpan> queue = state.spans;
    constexpr int max_rounds = 8;
    for (int round = 0; !queue.empty(); ++round) {
        if (round == max_rounds) {
            run_full_content(score, options, stats, run_derive, run_repair);
            return false;
        }
        for (const auto &span : queue) {
            if (span_visited(visited, span)) continue;
            const bool whole = for_span_measures(score, span, [&](Measure *measure) {
                ++stats.measure_visits;
                if (run_measure_content(score, measure, options, run_derive, run_repair)) state.melisma_lyrics = true;
                return true;
            });
            if (!whole) {
                run_full_content(score, options, stats, run_derive, run_repair);
                return false;
            }
            insert_span(visited, span);
        }
        if (state.pending_scope == NormalizeState::Scope::FULL) {
            state.clear_pending();
            run_full_content(score, options, stats, run_derive, run_repair);
            return false;
        }
        queue.clear();
        for (const auto &span : state.pending_spans) {
            if (!span_visited(visited, span)) queue.push_back(span);
        }
        state.clear_pending();
    }
    return true;
}

template <typename Scores>
static void normalize_scores(MasterScore &master, const Scores &scores, NormalizeOptions options, bool run_derive, bool run_repair) {
    auto &tracking = master.normalize_tracking;
    auto &stats = tracking.stats;
    loia::Vec<Score *> work;
    for (auto *score : scores) {
        if (needs_normalization(*score, options, run_repair))
            work.push_back(score);
        else
            ++stats.scores_skipped;
    }

    if (work.empty()) return;
    for (auto *score : work) score->capture_hot_header();

    // When repairs run, pull any repair debt deferred by earlier mid-batch
    // derive_state() calls back into the active scope before classifying narrow vs full.
    if (run_repair) {
        for (auto *score : work) {
            score->normalize_state.merge_repair_into_scope();
            score->normalize_state.clear_repair();
        }
    }

    // Scoped only when every queued score qualifies; otherwise this is the
    // whole-score normalization, global phases included.
    bool narrow = !tracking.force_full && options.mode == NormalizeMode::TRANSACTION;
    for (auto *score : work) narrow = narrow && narrow_eligible(*score, options);
    // A stale playback cache can predate the edit (e.g. after loading).
    // Refresh it independently of the dirty measure spans.
    if (narrow && master.repeat_list_stale()) master.update_repeat_list(false);

    for (auto *score : work) {
        auto &state = score->normalize_state;
        state.running = true;
        state.pass = NormalizeState::Pass::QUEUED;
        state.clear_pending();
    }
    ++tracking.running_depth;

    struct NormalizeGuard {
        const loia::Vec<Score *> &work;
        NormalizeTracking &tracking;
        bool committed = false;

        ~NormalizeGuard() noexcept {
            if (committed) return;
            --tracking.running_depth;
            for (auto *score : work) {
                auto &state = score->normalize_state;
                state.clear_pending();
                state.clear_repair();
                state.mark_full(normalize_dep::general);
                state.pass = NormalizeState::Pass::IDLE;
                state.running = false;
            }
        }
    } guard{work, tracking};

    stats.scores_normalized += work.size();
    if (narrow) {
        ++stats.narrow_runs;
        // Measure numbers, the tick map, the spanner registry, repeats,
        // signature placement, fret boxes and the MIDI mapping cannot change
        // through a qualifying edit; only the dirty measures are revisited.
        for (auto *score : work) {
            for (const auto &span : score->normalize_state.spans) {
                for_span_measures(*score, span, [&](Measure *measure) {
                    ++stats.measure_visits;
                    if (run_derive) detail::derive_measure_anchors(*score, measure, options);
                    if (run_repair) detail::repair_measure_anchors(*score, measure, options);
                    return true;
                });
            }
            if (run_derive) {
                for (auto id : score->normalize_state.added_spanners) {
                    if (!score->spanner_map().contains(id)) continue;
                    if (auto *line = resolve_dom_handle(score, id)) {
                        detail::derive_spanner_anchor(*line);
                        ++stats.local_spanners;
                    }
                }
            }
        }
        // A load may already have rebuilt both lists but deferred tie cleanup.
        // Consume it in the same phase as the full path, before lyric repair.
        if (run_repair && master.repeat_ties_pending()) detail::repair_tie_jumps(master, options);
        bool escalated = false;
        for (auto *score : work) {
            auto &state = score->normalize_state;
            state.pass = NormalizeState::Pass::ACTIVE;
            if (!run_dirty_content(*score, options, stats, run_derive, run_repair)) {
                escalated = true;
                ++stats.escalations;
            }
            state.clear_pending();
            state.pass = NormalizeState::Pass::DONE;
        }
        if (escalated && run_derive) master.check_midi_mapping();
    } else {
        ++stats.full_runs;
        // All linked timelines/anchors are current before repeat identity is used
        // by signature placement. Neither phase needs display measures.
        if (run_derive) {
            for (auto *score : work) detail::prepare_timeline(*score);
        }
        for (auto *score : work) {
            for (auto *measure : score->measures_view()) {
                ++stats.measure_visits;
                if (!options.include_hidden_staves && score->all_staves_invisible()) continue;
                if (run_derive) detail::derive_measure_anchors(*score, measure, options);
                if (run_repair) detail::repair_measure_anchors(*score, measure, options);
            }
            if (run_derive) detail::derive_anchors(*score, options.include_hidden_staves);
        }
        if (run_derive) {
            master.invalidate_repeat_list();
            master.update_repeat_list(false);
        }
        if (run_repair) {
            detail::repair_tie_jumps(master, options);
        }
        for (auto *score : work) {
            auto &state = score->normalize_state;
            state.pass = NormalizeState::Pass::ACTIVE;
            run_full_content(*score, options, stats, run_derive, run_repair);
            // A whole-score pass's writes to its own score are its output.
            state.clear_pending();
            state.pass = NormalizeState::Pass::DONE;
        }
        if (run_derive) master.check_midi_mapping();
    }
    // Content normalization moves signature segments, notes and lyrics. The
    // list built above stays exact unless a repeat setter invalidated it or a
    // tick map left stale changes measure timing, so rebuild only then.
    bool rebuild_repeats = master.repeat_list_stale();
    for (auto *score : work) {
        if (!score->need_update_ticks_and_time_sig_map()) continue;
        score->update_ticks_and_time_sig_map(false);
        rebuild_repeats = true;
    }
    if (rebuild_repeats) {
        master.invalidate_repeat_list();
        master.update_repeat_list(false);
    }
    --tracking.running_depth;
    for (auto *score : work) {
        auto &state = score->normalize_state;
        if (!run_repair) {
            // Retain repair debt for commit-time repair_document / normalize_document.
            if (state.scope == NormalizeState::Scope::CLEAN &&
                (!narrow || (options.include_hidden_staves && !state.includes_hidden_staves))) {
                state.repair_scope = NormalizeState::Scope::FULL;
                state.repair_spans.clear();
                state.repair_deps |= normalize_dep::general;
            } else {
                state.merge_scope_into_repair();
            }
        } else {
            state.clear_repair();
        }
        // Writes that reached a score after its content pass (linked copies
        // written by a later score) are the next run's work.
        if (run_derive) {
            state.added_spanners.clear();
            state.added_spanner_ids.clear();
        }
        state.scope = state.pending_scope;
        state.spans = loia::move(state.pending_spans);
        state.deps = state.pending_deps;
        state.clear_pending();
        if (state.dirty()) ++stats.carried;
        if (run_derive) {
            state.rebuild_midi_mapping = false;
            state.includes_hidden_staves = options.include_hidden_staves;
        }
        state.pass = NormalizeState::Pass::IDLE;
        state.running = false;
    }
    guard.committed = true;
}

void engrave::score::derive_state(MasterScore &master, NormalizeOptions options) {
    auto scores = master.score_list_view();
    normalize_scores(master, scores, options, /*run_derive=*/true, /*run_repair=*/false);
}

void engrave::score::repair_document(MasterScore &master, NormalizeOptions options) {
    auto scores = master.score_list_view();
    normalize_scores(master, scores, options, /*run_derive=*/false, /*run_repair=*/true);
}

void engrave::score::normalize_document(MasterScore &master, NormalizeOptions options) {
    auto scores = master.score_list_view();
    normalize_scores(master, scores, options, /*run_derive=*/true, /*run_repair=*/true);
}

void engrave::score::normalize_score(Score &score, NormalizeOptions options) {
    loia::Vec<Score *> scores = loia::Vec<Score *>::of(score.master_score());
    if (!score.is_master()) scores.push_back(&score);
    normalize_scores(*score.master_score(), scores, options, /*run_derive=*/true, /*run_repair=*/true);
}

void engrave::score::prepare_semantic_edit(Score &score) { derive_state(*score.master_score(), {.include_hidden_staves = true}); }
