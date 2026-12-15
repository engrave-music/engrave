module engrave.engraving.dom;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.editing;

// SPDX-License-Identifier: GPL-3.0-only

using namespace engrave::score;

void engrave::score::normalize_measure_notes(Measure &value, bool include_hidden_staves) {
    Measure *measure = &value;
    Score &dom = *measure->score();
    for (staff_idx_t staff_idx = 0; staff_idx < dom.nstaves(); ++staff_idx) {
        const Staff *staff = dom.staff(staff_idx);
        if (!include_hidden_staves && !staff->show()) {
            continue;
        }

        AccidentalState as; // list of already set accidentals for this measure
        // initAccidentalState
        {
            as.init(staff->key_sig_event(measure->tick()));

            // Trills may carry an accidental into this measure that requires a force-restate
            int ticks = measure->tick().ticks();
            auto spanners = dom.spanner_map().find_overlapping(ticks, ticks, true);
            for (auto iter : spanners) {
                Spanner *spanner = iter.value;
                if (spanner->staff_idx() != staff_idx || !spanner->is_trill() || spanner->tick() == measure->tick() ||
                    spanner->tick2() == measure->tick()) {
                    continue;
                }
                Ornament *ornament = to_trill(spanner)->ornament();
                Note *trill_note = ornament ? ornament->note_above() : nullptr;
                if (trill_note && trill_note->accidental() && ornament->show_accidental() == OrnamentShowAccidental::DEFAULT) {
                    int line = abs_step(trill_note->tpc(), trill_note->epitch());
                    as.set_force_restate_accidental(line, true);
                }
            }
        }

        const TrackRange track_range = staff->part()->track_range();
        track_idx_t main_track = staff_idx * ::engrave::score::voices;

        for (const Segment &segment : measure->segments()) {
            if (segment.is_just_type(SegmentType::KEY_SIG)) {
                KeySig *ks = item_cast<KeySig *>(segment.element(main_track));
                if (ks) {
                    Fraction tick = segment.tick();
                    as.init(staff->key_sig_event(tick));
                }
            } else if (segment.is_just_type(SegmentType::CHORD_REST)) {
                for (track_idx_t t = track_range.start_track; t < track_range.end_track; ++t) {
                    Chord *chord = item_cast<Chord *>(segment.element(t), CastMode::MAYBE_BAD); // maybe Rest
                    if (chord) {
                        chord->cmd_update_notes(&as, staff_idx);
                    }
                }
            }
        }
    }
}

static void normalize_grace_tracks(Measure *measure, const Score &dom) {
    for (staff_idx_t staff_idx = 0; staff_idx < dom.nstaves(); ++staff_idx) {
        track_idx_t start_track = staff_idx * ::engrave::score::voices;
        track_idx_t end_track = start_track + ::engrave::score::voices;

        for (const Segment &segment : measure->segments()) {
            if (!segment.is_just_type(SegmentType::CHORD_REST)) {
                continue;
            }

            for (track_idx_t t = start_track; t < end_track; ++t) {
                ChordRest *cr = segment.cr(t);
                if (!cr) {
                    continue;
                }

                if (cr->is_chord()) {
                    Chord *chord = to_chord(cr);
                    loia::usize grace_index = 0;
                    for (Chord *c : chord->grace_notes()) {
                        c->set_grace_index(grace_index++);
                        c->set_track(t);
                    }
                }
            }
        }
    }
}

static void remove_and_add_begin_segments(Measure *measure) {
    loia::Vec<Segment *> segs_to_sort;
    for (Segment &seg : measure->segments()) {
        if (seg.rtick() != Fraction(0, 1) || seg.is_chord_rest_type() || seg.is_end_bar_line_type()) {
            continue;
        }

        segs_to_sort.push_back(&seg);
    }

    // Re-add the segments. They will be placed in their correct positions
    for (Segment *seg : segs_to_sort) {
        measure->segments().remove(seg);
    }
    for (Segment *seg : segs_to_sort) {
        measure->add(seg);
    }
}

static void normalize_segments(Measure *measure, Score &score) {

    // Move segments between measure which need to move

    // Move key and time signature segments to the correct measure.
    // Depending on configuration, this could mean moving segments at the end of this measure to the start of the following measure
    // or moving segments from the start of the following measure to the end of this measure

    // Loop through clef, key, time sigs in this bar.  If any are found and shouldn't be in this bar, move to the next

    auto change_applies_to_repeat_and_continuation = [&](const Segment &seg) -> bool {
        // Check if the change applies to the beginning of the repeat section as well as the continuation
        const loia::Vec<Measure *> measures = find_following_repeat_measures(measure, false);
        for (const Measure *repeat_measure : measures) {
            if (repeat_measure == measure->next_measure()) {
                continue;
            }
            const Fraction start_tick = repeat_measure->tick();
            // Key and time signatures are decided by the first staff; a clef change on any staff counts.
            for (staff_idx_t staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
                const Staff *staff = score.staff(staff_idx);

                if (seg.is_key_sig_type()) {
                    const Key continuation_key = staff->key(seg.tick());
                    const Key repeat_key = staff->key(start_tick);
                    const Key key_before_continuation = staff->key(seg.tick() - Fraction::eps());
                    return key_before_continuation != continuation_key && continuation_key == repeat_key;
                }

                if (seg.is_time_sig_type()) {
                    const TimeSig *continuation_time_sig = staff->time_sig(seg.tick());
                    const TimeSig *repeat_time_sig = staff->time_sig(start_tick);
                    const TimeSig *time_sig_before_continuation = staff->time_sig(seg.tick() - Fraction::eps());
                    return continuation_time_sig && repeat_time_sig && time_sig_before_continuation &&
                           time_sig_before_continuation->sig() != continuation_time_sig->sig() &&
                           continuation_time_sig->sig() == repeat_time_sig->sig();
                }

                if (seg.is_clef_type()) {
                    const ClefType continuation_clef = staff->clef(seg.tick());
                    const ClefType repeat_clef = staff->clef(start_tick);
                    const ClefType clef_before_continuation = staff->clef(seg.tick() - Fraction::eps());
                    if (clef_before_continuation != continuation_clef && continuation_clef == repeat_clef) {
                        return true;
                    }
                }
            }
        }
        return false;
    };

    auto clef_seg_barline_position = [&](const Segment &seg) -> ClefToBarlinePosition {
        for (EngravingItem *el : seg.elist()) {
            if (!el || !el->is_clef()) {
                continue;
            }
            const Clef *clef = to_clef(el);
            if (clef->clef_to_barline_position() != ClefToBarlinePosition::AUTO) {
                return clef->clef_to_barline_position();
            }
        }
        return ClefToBarlinePosition::AUTO;
    };

    MeasureBase *next_mb = measure ? measure->next() : nullptr;

    if (!next_mb || !next_mb->is_measure()) {
        return;
    }

    Measure *next_measure = to_measure(next_mb);

    const bool sigs_should_be_in_this_measure =
        ((measure->repeat_end() && score.style().style_b(Sid::CHANGES_BEFORE_BARLINE_REPEATS)) ||
         (measure->repeat_jump() && score.style().style_b(Sid::CHANGES_BEFORE_BARLINE_OTHER_JUMPS)));
    // An AUTO clef at an end repeat goes before the barline when clefs are placed before
    // repeats, or when changes go before the barline and the clef also applies to the
    // repeat. Both directions use this one rule, so another pass never moves it back.
    auto clef_before_repeat_barline = [&](const Segment &seg) -> bool {
        return score.style().style_b(Sid::PLACE_CLEFS_BEFORE_REPEATS) ||
               (sigs_should_be_in_this_measure && change_applies_to_repeat_and_continuation(seg));
    };
    loia::Vec<Segment *> segs_to_remove;

    loia::Vec<Segment *> segs_to_move_to_next_measure;
    for (Segment &seg : measure->segments()) {
        if (seg.tick() != measure->end_tick() || seg.is_chord_rest_type()) {
            continue;
        }

        // Move clefs at the end of this measure into the next measure
        if (seg.is_clef_type()) {
            ClefToBarlinePosition pos = clef_seg_barline_position(seg);
            // Clef position explicitly set by user
            if (pos == ClefToBarlinePosition::BEFORE) {
                continue;
            } else if (pos == ClefToBarlinePosition::AFTER) {
                segs_to_move_to_next_measure.push_back(&seg);
                continue;
            }

            // AUTO on normal barline
            if (!measure->repeat_end()) {
                continue;
            }

            // Otherwise, pos is AUTO
            if (!clef_before_repeat_barline(seg)) {
                segs_to_move_to_next_measure.push_back(&seg);
                continue;
            }
        }

        // Move key sigs and time sigs at the end of this measure into the next measure
        if ((seg.is_key_sig_type() || seg.is_time_sig_type()) &&
            (!sigs_should_be_in_this_measure || !change_applies_to_repeat_and_continuation(seg))) {
            if (next_measure && next_measure->find_segment_r(seg.segment_type(), Fraction(0, 1))) {
                segs_to_remove.push_back(&seg);
                continue;
            }
            segs_to_move_to_next_measure.push_back(&seg);
        }
    }

    // No next measure, so these segments are useless
    if (!next_measure) {
        for (Segment *seg : segs_to_move_to_next_measure) {
            score.remove_element_tracked(seg);
        }
        return;
    }

    loia::Vec<Segment *> segs_to_move_to_this_measure;
    for (Segment &seg : next_measure->segments()) {
        if (seg.tick() != next_measure->tick() || seg.is_chord_rest_type()) {
            continue;
        }

        // Move clefs at the beginning of the next measure into this measure
        if (seg.is_clef_type()) {
            ClefToBarlinePosition pos = clef_seg_barline_position(seg);
            // Clef position explicitly set by user
            if (pos == ClefToBarlinePosition::BEFORE) {
                segs_to_move_to_this_measure.push_back(&seg);
                continue;
            } else if (pos == ClefToBarlinePosition::AFTER) {
                continue;
            }

            if (!measure->repeat_end()) {
                segs_to_move_to_this_measure.push_back(&seg);
                continue;
            }

            // Otherwise, pos is AUTO
            if (clef_before_repeat_barline(seg)) {
                segs_to_move_to_this_measure.push_back(&seg);
            }
        }

        // Move key sigs and time sigs at the start of the next measure to the end of this measure
        if ((seg.is_time_sig_type() || seg.is_key_sig_type()) && sigs_should_be_in_this_measure &&
            change_applies_to_repeat_and_continuation(seg)) {
            if (measure->find_segment_r(seg.segment_type(), measure->ticks())) {
                segs_to_remove.push_back(&seg);
                continue;
            }
            segs_to_move_to_this_measure.push_back(&seg);
        }
    }

    for (Segment *seg : segs_to_remove) {
        // Don't add duplicate segs to a measure
        score.remove_element_tracked(seg);
    }

    for (Segment *seg : segs_to_move_to_next_measure) {

        seg->change_property(Pid::END_OF_MEASURE_CHANGE, false);
        mutate_reparent_segment(seg, next_measure, Fraction(0, 1));
    }

    for (Segment *seg : segs_to_move_to_this_measure) {

        seg->change_property(Pid::END_OF_MEASURE_CHANGE, true);
        mutate_reparent_segment(seg, measure, measure->ticks());
    }

    // Check end of measure changes for top and underlying measures
    measure->check_end_of_measure_change();

    // Sort segments at start of next measure
    remove_and_add_begin_segments(next_measure);

    // Sort segments at start of first measure
    Measure *prev_measure = measure->prev_measure();
    if (prev_measure && prev_measure == score.first_measure()) {
        remove_and_add_begin_segments(prev_measure);
    }
}

int engrave::score::normalize_measure_number(Measure &value, int measure_number) {
    Measure *m = &value;
    measure_number += m->measure_number_offset();
    m->set_measure_number(measure_number);
    if (!m->exclude_from_numbering()) {
        ++measure_number;
    }

    const LayoutBreak *layout_break = m->section_break_element();
    if (layout_break && layout_break->start_with_measure_one()) {
        measure_number = 0;
    }

    return measure_number;
}

Fraction engrave::score::normalize_lyric_ticks(Lyrics &lyrics) {
    // Cleanup must see the original melisma duration before tick repair can
    // clear it; it also converts BEGIN/MIDDLE syllables to SINGLE/END.
    if (lyrics.need_remove_invalid_segments()) lyrics.remove_invalid_segments();
    Lyrics *item = &lyrics;
    auto is_end_melisma = [item]() { return item->ticks().is_not_zero(); };

    Fraction lyrics_line_ticks = Lyrics::temp_melisma_ticks;

    // Update the end tick
    if (is_end_melisma()) {
        const track_idx_t track = item->track();

        const Segment *const start_segment = item->segment();
        const Fraction start_tick = start_segment->tick();

        // if lyrics has a temporary one-chord melisma, interpret as 0 ticks (just its own chord)
        Fraction item_end_tick = item->ticks() == Lyrics::temp_melisma_ticks ? start_tick : item->end_tick();
        Fraction end_tick = item_end_tick;

        const Segment *end_segment = start_segment;
        while (end_segment && end_segment->tick() < end_tick) {
            end_segment = end_segment->next_cr(track, true);
        }
        if (!end_segment) {
            // user probably deleted measures at end of score, leaving this melisma too long
            // set endSegment to last segment and reset lyricsEndTick to trigger FIXUP code below
            end_segment = item->score()->last_segment();
            end_tick = Fraction(-1, 1);
        }

        if (!end_segment) return Fraction(0, 1);
        EngravingItem *end_segment_element = end_segment->element(track);
        if (end_segment->tick() == end_tick && end_segment_element && end_segment_element->is_chord()) {
            // everything is OK if we have reached a chord at right tick on right track
            // advance to next CR after duration of note, or last segment if no next CR
            const Segment *end_chord_seg = end_segment;
            const Chord *end_chord = to_chord(end_segment_element);

            end_segment = end_chord_seg->next_cr(track, false);

            if (!end_segment || end_segment->tick() > end_chord->end_tick()) {
                end_segment = end_chord_seg;
                while (end_segment && end_segment->tick() < end_chord->end_tick()) {
                    end_segment = end_segment->next_cr(engrave::base::nidx, true);
                }
            }
        } else {
            // FIXUP - lyrics tick count not valid
            // this happens if edits to score have removed the original end segment
            // so let's fix it here
            // endSegment is already pointing to segment past endTick (or to last segment)
            // we should shorten the lyrics tick count to make this work
            const Segment *ns = end_segment;
            const Segment *ps = end_segment->prev1(SegmentType::CHORD_REST);
            while (ps && ps != start_segment) {
                EngravingItem *pe = ps->element(track);
                // we're looking for an actual chord on this track
                if (pe && pe->is_chord()) {
                    break;
                }
                end_segment = ps;
                ps = ps->prev1(SegmentType::CHORD_REST);
            }

            if (!ps || ps == start_segment) {
                // either there is no valid previous CR, or the previous CR is the one the lyric starts on
                // we don't want to make the melisma longer arbitrarily, but there is a possibility that the next
                // CR won't extend the melisma, so let's check it
                ps = ns;
                end_segment = ps->next_cr(track, false);
                EngravingItem *e = end_segment ? end_segment->element(track) : nullptr;

                // check to make sure we have a chord
                if (!e || !e->is_chord() || ps->tick() > item_end_tick) {
                    // nope, nothing to do but set ticks to 0
                    // this will result in no melisma
                    item->change_property(Pid::LYRIC_TICKS, Fraction::from_ticks(0));
                } else {
                    item->change_property(Pid::LYRIC_TICKS, ps->tick() - start_tick);
                }
            } else {
                item->change_property(Pid::LYRIC_TICKS, ps->tick() - start_tick);
            }
        }

        if (end_segment) {
            // Lyrics::_ticks points to the beginning of the last spanned segment,
            // but the line shall include it:
            // include the duration of this last segment in the melisma duration
            lyrics_line_ticks = end_segment->tick() - start_tick;
        } else {
            lyrics_line_ticks = item->score()->end_tick() - start_tick;
        }
    }

    return lyrics_line_ticks;
}

// ---------------------------------------------------------------------------
// Invalidation bookkeeping
// ---------------------------------------------------------------------------

static void insert_span(loia::Vec<NormalizeSpan> &spans, const NormalizeSpan &span) {
    auto at = spans.begin();
    while (at != spans.end() && at->end < span.start) ++at;
    NormalizeSpan merged = span;
    auto last = at;
    while (last != spans.end() && last->start <= merged.end) {
        merged.start = loia::min(merged.start, last->start);
        merged.end = loia::max(merged.end, last->end);
        ++last;
    }
    const auto index = static_cast<loia::usize>(at - spans.begin());
    spans.erase(at, last);
    spans.insert(spans.begin() + index, merged);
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

// Before its content pass a queued score still takes new work into its own
// state; afterwards writes are kept apart so the run neither loses them nor
// treats its own output as new input.
static void record_full(Score &score, NormalizeDeps reason) {
    auto &state = score.normalize_state;
    if (state.pass == NormalizeState::Pass::ACTIVE || state.pass == NormalizeState::Pass::DONE)
        state.mark_pending_full(reason);
    else
        state.mark_full(reason);
}

static void record_span(Score &score, const NormalizeSpan &span) {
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
    if (state.running || score.master_score()->cmd_state().locked()) return;
    state.mark_full(reason);
}

static void invalidate_document(MasterScore &master, NormalizeDeps reason) {
    invalidate_normalization(master, reason);
    for (Excerpt *excerpt : master.excerpts()) {
        if (auto *score = excerpt->excerpt_score()) invalidate_normalization(*score, reason);
    }
}

void engrave::score::invalidate_normalization_at(MasterScore &master, const Fraction &tick) {
    auto &tracking = master.normalize_tracking;
    if (!tracking.force_full) {
        // Inside a session every write of a normalization run is recorded per
        // object, linked copies included; its layout requests add nothing.
        if (tracking.running_depth > 0 && master.mutation_session()->is_active()) return;
        if (tracking.classified_edit) {
            tracking.layout_ticks.push_back(tick);
            return;
        }
    }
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
        case ElementType::FINGERING: break;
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

void engrave::score::record_normalize_change(EngravingObject &object) {
    Score *score = object.score();
    if (!score) return;
    MasterScore &master = *score->master_score();
    auto &tracking = master.normalize_tracking;
    if (tracking.force_full) {
        // Reference mode: every mutation dirties every idle score in full.
        invalidate_document(master, normalize_dep::general);
        return;
    }
    if (!tracking.classified_edit && tracking.running_depth == 0) {
        record_document_full(master, normalize_dep::general);
        return;
    }
    NormalizeDeps reason = 0;
    if (const auto span = measure_local_span(object, reason)) {
        record_span(*score, *span);
        if (tracking.classified_edit) tracking.edit_spans.push_back(*span);
        return;
    }
    // An edit may reach anything; normalization writes stay in their score
    // (linked copies are recorded by their own mutations).
    if (tracking.classified_edit)
        record_document_full(master, reason);
    else
        record_full(*score, reason);
}

void engrave::score::begin_classified_edit(MasterScore &master) {
    auto &tracking = master.normalize_tracking;
    if (tracking.force_full) return;
    tracking.classified_edit = true;
    tracking.layout_ticks.clear();
    tracking.edit_spans.clear();
}

void engrave::score::end_classified_edit(MasterScore &master) {
    auto &tracking = master.normalize_tracking;
    if (!tracking.classified_edit) return;
    tracking.classified_edit = false;
    // A layout request outside every recorded measure means the operation
    // changed something its classified mutations do not account for.
    for (const Fraction &tick : tracking.layout_ticks) {
        const bool covered = loia::any_of(tracking.edit_spans.begin(), tracking.edit_spans.end(),
                                          [&](const NormalizeSpan &span) noexcept { return span.start <= tick && tick <= span.end; });
        if (!covered) {
            record_document_full(master, normalize_dep::general);
            break;
        }
    }
    tracking.layout_ticks.clear();
    tracking.edit_spans.clear();
}

static void normalize_glissando_style(Glissando &glissando) {
    const bool harp = glissando.staff()->part()->instrument_id(glissando.tick()) == "harp";
    const auto previous = glissando.is_harp_gliss();
    glissando.set_is_harp_gliss(harp);

    // Preserve the source's styled/explicit choice when an instrument changes.
    if (previous.has_value() && previous != harp && glissando.is_styled(Pid::GLISS_STYLE)) {
        glissando.change_property(Pid::GLISS_STYLE, glissando.property_default(Pid::GLISS_STYLE), PropertyFlags::STYLED);
    }
    if (harp && glissando.glissando_style() != GlissandoStyle::DIATONIC && glissando.glissando_style() != GlissandoStyle::CHROMATIC) {
        glissando.change_property(Pid::GLISS_STYLE, GlissandoStyle::DIATONIC, glissando.property_flags(Pid::GLISS_STYLE));
    }
}

static void normalize_note_spanner(Spanner &spanner) {
    if (!spanner.start_element()) spanner.compute_start_element();
    if (!spanner.end_element()) spanner.compute_end_element();
    if (spanner.start_element()) spanner.set_tick(spanner.start_element()->tick());
    if (spanner.end_element()) spanner.set_tick2(spanner.end_element()->tick());
    if (spanner.is_glissando() && spanner.staff()) normalize_glissando_style(*to_glissando(&spanner));
    if (spanner.is_guitar_bend() && spanner.start_element() && spanner.end_element()) {
        auto &bend = *to_guitar_bend(&spanner);
        bend.compute_bend_amount(false);
        Note *start = bend.start_note();
        Note *end = bend.end_note();
        const auto type = bend.bend_type();
        const bool tab = bend.staff_type()->is_tab_staff();
        const auto &parens = start->chord()->note_parentheses();
        const bool parenthesized =
            start->parentheses_mode() != ParenthesesMode::NONE ||
            loia::any_of(parens.begin(), parens.end(), [&](const NoteParenthesisInfo &group) noexcept { return group.contains(start); });
        // These derived rules apply per staff; generic property propagation would
        // overwrite linked TAB notes with the standard staff's display convention.
        if (!tab && (type == GuitarBendType::PRE_BEND || type == GuitarBendType::PRE_DIVE) && !parenthesized && !start->ghost())
            mutate_property(start, Pid::GHOST, true);
        if (tab && !bend.is_dive() && type != GuitarBendType::SLIGHT_BEND && bend.is_release_bend() && !end->ghost())
            mutate_property(end, Pid::GHOST, true);
    }
}

static void normalize_chord_anchors(Chord &chord) {
    for (Chord *grace : chord.grace_notes()) normalize_chord_anchors(*grace);
    for (Note *note : chord.notes()) {
        if (auto *tie = note->tie_for()) tie->set_tick(chord.tick());
        // Note-owned lines do not live in Score::spanner_map(). Include incoming
        // lines too: a partial line may have only its end note in this score.
        const auto normalize_lines = [](const auto &lines) {
            for (Spanner *spanner : lines) {
                if (spanner->is_glissando() || spanner->is_guitar_bend() || spanner->is_note_line()) normalize_note_spanner(*spanner);
            }
        };
        normalize_lines(note->spanner_for());
        normalize_lines(note->spanner_back());
    }
}

static void normalize_anchors(Score &score, bool include_hidden_staves) {
    if (!include_hidden_staves && score.all_staves_invisible()) return;
    // Temporal setters can reindex the registry, so retain a stable work list.
    loia::Vec<Spanner *> spanners;
    for (const auto &[tick, spanner] : score.spanner_map().map()) spanners.push_back(spanner);
    for (Spanner *spanner : spanners) {
        if (!include_hidden_staves && spanner->staff() && !spanner->staff()->show()) continue;
        if (spanner->is_slur()) {
            Slur *slur = to_slur(spanner);
            if (slur->track2() == engrave::base::nidx) slur->set_track2(slur->track());
            if (!slur->start_cr() || !slur->start_cr()->measure()) continue;
            if (slur->ticks().is_zero() && !slur->start_cr()->is_grace() && !(slur->end_cr() && slur->end_cr()->is_grace()) &&
                !slur->is_incoming() && !slur->is_outgoing())
                continue;
            if (!slur->end_cr()) {
                slur->set_end_element(slur->start_cr());
                slur->set_tick2(slur->tick());
            }
        } else if (spanner->is_glissando() || spanner->is_guitar_bend() || spanner->is_note_line()) {
            normalize_note_spanner(*spanner);
        } else {
            spanner->compute_start_element();
            spanner->compute_end_element();
        }
    }
    loia::Vec<Spanner *> moved;
    for (const auto &[tick, spanner] : score.spanner_map().map()) {
        if (tick != spanner->tick().ticks()) moved.push_back(spanner);
    }
    for (Spanner *spanner : moved) {
        score.spanner_map().remove_spanner(spanner);
        score.spanner_map().add_spanner(spanner);
    }
    score.spanner_map().update();
}

static bool needs_normalization(const Score &score, const NormalizeOptions &options) {
    const auto &state = score.normalize_state;
    return !state.running && (state.dirty() || state.rebuild_midi_mapping || score.need_update_ticks_and_time_sig_map() ||
                              (options.include_hidden_staves && !state.includes_hidden_staves));
}

static void prepare_timeline(Score &score) {
    // Whole-score fallback until all mutation categories have bounded closures.
    int number = 0;
    for (MeasureBase *base = score.first(); base; base = base->next()) {
        if (base->is_measure())
            number = normalize_measure_number(*to_measure(base), number);
        else if (auto *section = base->section_break_element(); section && section->start_with_measure_one())
            number = 0;
    }
    score.update_ticks_and_time_sig_map(false);
    if (score.is_master() && score.normalize_state.rebuild_midi_mapping) {
        auto *master = score.master_score();
        master->check_midi_mapping();
    }
}

static void prepare_measure_anchors(Score &score, Measure *measure, const NormalizeOptions &options) {
    normalize_grace_tracks(measure, score);
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (!item || !item->is_chord_rest()) continue;
            auto *cr = to_chord_rest(item);
            if (cr->staff_move() || cr->stored_staff_move()) cr->check_staff_move_validity();
            if (item->is_chord() && (options.include_hidden_staves || item->staff()->show())) {
                normalize_chord_anchors(*to_chord(item));
            }
        }
    }
}

static void prepare_source_anchors(Score &score, const NormalizeOptions &options, NormalizeStats &stats) {
    for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
        ++stats.measure_visits;
        if (!options.include_hidden_staves && score.all_staves_invisible()) continue;
        prepare_measure_anchors(score, measure, options);
    }
    normalize_anchors(score, options.include_hidden_staves);
}

static void normalize_tab_fretting(Chord &chord) {
    for (Chord *grace : chord.grace_notes()) normalize_tab_fretting(*grace);
    if (chord.staff()->is_tab_staff(chord.tick())) {
        for (Note *note : chord.notes()) note->update_fretting_for_ties_and_bends();
    }
}

static void normalize_fret_boxes(Score &score, NormalizeStats &stats) {
    const auto descriptions = [](Harmony *harmony) {
        if (harmony && harmony->harmony_type() != HarmonyType::ROMAN)
            for (auto *info : harmony->chords()) info->get_description();
    };
    for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
        ++stats.measure_visits;
        for (const Segment &segment : measure->segments()) {
            for (auto *item : segment.annotations()) {
                if (item->is_harmony())
                    descriptions(to_harmony(item));
                else if (item->is_fret_diagram())
                    descriptions(to_fret_diagram(item)->harmony());
            }
        }
    }
    for (MeasureBase *base = score.first(); base; base = base->next()) {
        if (!base->is_f_box()) continue;
        FBox *box = to_f_box(base);
        for (auto *child : box->el()) descriptions(to_fret_diagram(child)->harmony());
        box->init();
        box->set_needs_rebuild(false);
    }
}

// Returns whether the measure holds a lyric melisma, whose end no
// measure-local pass can bound.
static bool normalize_measure_content(Score &score, Measure *measure, const NormalizeOptions &options) {
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (item && item->is_chord() && (options.include_hidden_staves || item->staff()->show()))
                normalize_cross_measure(*to_chord(item), score.style().style_b(Sid::CROSS_MEASURE_VALUES));
        }
    }
    measure->connect_tremolo();
    normalize_measure_notes(*measure, options.include_hidden_staves);
    for (const Segment &segment : measure->segments()) {
        for (auto *item : segment.elist()) {
            if (item && item->is_chord() && (options.include_hidden_staves || item->staff()->show()))
                normalize_tab_fretting(*to_chord(item));
        }
    }
    normalize_segments(measure, score);
    bool melisma = false;
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (!item || !item->is_chord_rest()) continue;
            for (Lyrics *lyrics : to_chord_rest(item)->lyrics()) {
                melisma |= lyrics->ticks().is_not_zero();
                if (options.include_hidden_staves || item->staff()->show()) normalize_lyric_ticks(*lyrics);
            }
        }
    }
    return melisma;
}

static void normalize_content(Score &score, const NormalizeOptions &options, NormalizeStats &stats) {
    normalize_fret_boxes(score, stats);
    auto &state = score.normalize_state;
    if (!options.include_hidden_staves && score.all_staves_invisible()) {
        state.melisma_lyrics = true; // not inspected
        return;
    }
    bool melisma = false;
    for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
        ++stats.measure_visits;
        melisma |= normalize_measure_content(score, measure, options);
    }
    state.melisma_lyrics = melisma;
}

// ---------------------------------------------------------------------------
// Measure-scoped normalization
// ---------------------------------------------------------------------------

template <class F>
static bool for_span_measures(Score &score, const NormalizeSpan &span, F &&visit) {
    Measure *measure = score.tick2measure(span.start);
    if (!measure || measure->tick() != span.start) return false;
    for (; measure && measure->tick() < span.end; measure = measure->next_measure()) {
        if (!visit(measure)) return false;
    }
    return true;
}

// A dirty span qualifies when it still starts a measure and nothing in it
// reaches another measure: no spanner of the score's map overlaps it (slurs,
// hairpins, trills, ottavas, voltas, pedals) and no rhythm event in it has a
// tie, note-anchored line, tuplet, lyric or cross-staff move.
static bool span_is_local(Score &score, const NormalizeSpan &span) {
    if (!score.spanner_map().find_overlapping(span.start.ticks(), span.end.ticks()).empty()) return false;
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
    return loia::any_of(visited.begin(), visited.end(),
                        [&](const NormalizeSpan &done) noexcept { return done.start <= span.start && span.end <= done.end; });
}

// Content pass over the dirty measures of one score, following its own writes
// into measures it has not visited yet. Returns false when it fell back to the
// whole score.
static bool normalize_dirty_content(Score &score, const NormalizeOptions &options, NormalizeStats &stats) {
    auto &state = score.normalize_state;
    if (state.scope == NormalizeState::Scope::FULL) {
        // A write before this pass (from an earlier score) was not local.
        normalize_content(score, options, stats);
        return false;
    }
    loia::Vec<NormalizeSpan> visited;
    loia::Vec<NormalizeSpan> queue = state.spans;
    constexpr int max_rounds = 8;
    for (int round = 0; !queue.empty(); ++round) {
        if (round == max_rounds) {
            normalize_content(score, options, stats);
            return false;
        }
        for (const auto &span : queue) {
            if (span_visited(visited, span)) continue;
            const bool whole = for_span_measures(score, span, [&](Measure *measure) {
                ++stats.measure_visits;
                if (normalize_measure_content(score, measure, options)) state.melisma_lyrics = true;
                return true;
            });
            if (!whole) {
                normalize_content(score, options, stats);
                return false;
            }
            insert_span(visited, span);
        }
        if (state.pending_scope == NormalizeState::Scope::FULL) {
            state.clear_pending();
            normalize_content(score, options, stats);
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

static void normalize_scores(MasterScore &master, const loia::Vec<Score *> &scores, NormalizeOptions options) {
    auto &tracking = master.normalize_tracking;
    auto &stats = tracking.stats;
    loia::Vec<Score *> work;
    for (auto *score : scores)
        if (needs_normalization(*score, options)) work.push_back(score);
    stats.scores_skipped += scores.size() - work.size();
    if (work.empty()) return;

    // Scoped only when every queued score qualifies; otherwise this is the
    // whole-score normalization, global phases included.
    bool narrow = !tracking.force_full && options.mode == NormalizeMode::TRANSACTION;
    for (auto *score : work) narrow = narrow && narrow_eligible(*score, options);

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
                    prepare_measure_anchors(*score, measure, options);
                    return true;
                });
            }
        }
        bool escalated = false;
        for (auto *score : work) {
            auto &state = score->normalize_state;
            state.pass = NormalizeState::Pass::ACTIVE;
            if (!normalize_dirty_content(*score, options, stats)) {
                escalated = true;
                ++stats.escalations;
            }
            state.clear_pending();
            state.pass = NormalizeState::Pass::DONE;
        }
        if (escalated) master.check_midi_mapping();
    } else {
        ++stats.full_runs;
        // All linked timelines/anchors are current before repeat identity is used
        // by signature placement. Neither phase needs display measures.
        for (auto *score : work) prepare_timeline(*score);
        for (auto *score : work) prepare_source_anchors(*score, options, stats);
        master.invalidate_repeat_list();
        master.update_repeat_list(false);
        // Tie-jump cleanup can mark lyrics for repair or remove partial slurs.
        // Do it before content normalization, in the same mutation session.
        if (options.mode == NormalizeMode::TRANSACTION && master.mutation_session()->is_active()) {
            master.update_repeat_list(true);
            for (auto *score : work) score->spanner_map().update();
        }
        for (auto *score : work) {
            auto &state = score->normalize_state;
            state.pass = NormalizeState::Pass::ACTIVE;
            normalize_content(*score, options, stats);
            // A whole-score pass's writes to its own score are its output.
            state.clear_pending();
            state.pass = NormalizeState::Pass::DONE;
        }
        master.check_midi_mapping();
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
        // Writes that reached a score after its content pass (linked copies
        // written by a later score) are the next run's work.
        state.scope = state.pending_scope;
        state.spans = loia::move(state.pending_spans);
        state.deps = state.pending_deps;
        state.clear_pending();
        if (state.dirty()) ++stats.carried;
        state.rebuild_midi_mapping = false;
        state.includes_hidden_staves = options.include_hidden_staves;
        state.pass = NormalizeState::Pass::IDLE;
        state.running = false;
    }
    guard.committed = true;
}

void engrave::score::normalize_document(MasterScore &master, NormalizeOptions options) {
    loia::Vec<Score *> scores;
    for (auto *score : master.score_list()) scores.push_back(score);
    normalize_scores(master, scores, options);
}

void engrave::score::normalize_score(Score &score, NormalizeOptions options) {
    loia::Vec<Score *> scores = loia::Vec<Score *>::of(score.master_score());
    if (!score.is_master()) scores.push_back(&score);
    normalize_scores(*score.master_score(), scores, options);
}

void engrave::score::prepare_semantic_edit(Score &score) { normalize_document(*score.master_score(), {.include_hidden_staves = true}); }
