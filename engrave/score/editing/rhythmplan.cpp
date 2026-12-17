// SPDX-License-Identifier: GPL-3.0-only
module;
#include <loia/macros/assert.h>

module engrave.score.editing;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {

loia::Unexpected<engrave::Error> invalid_arg(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, loia::move(message)});
}

loia::Unexpected<engrave::Error> rejected(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, loia::move(message)});
}

loia::Optional<Fraction> reduce_checked(loia::i64 num, loia::i64 den) {
    if (den <= 0) return loia::nullopt;
    const auto divisor = loia::gcd(num % den, den);
    num /= divisor;
    den /= divisor;
    if (num < loia::min_value<int>() || num > loia::max_value<int>() || den > loia::max_value<int>()) return loia::nullopt;
    return Fraction(static_cast<int>(num), static_cast<int>(den));
}

engrave::Result<void> check_source_bounds(const ChordRest &cr) {
    const auto *bar = cr.measure();
    if (!bar || cr.tick() < bar->tick() || cr.end_tick() > bar->end_tick() || cr.end_tick() <= cr.tick())
        return rejected("the source chord or rest does not fit its measure");
    return {};
}

bool note_reaches_outside_measure(const Note &note) {
    return note.tie_for() || note.tie_back() || !note.spanner_for().empty() || !note.spanner_back().empty();
}

bool cr_reaches_outside_measure(const ChordRest &cr) {
    if (cr.tuplet() || cr.staff_move() || cr.stored_staff_move() || !cr.lyrics().empty()) return true;
    if (!cr.is_chord()) return false;
    const Chord &chord = *to_chord(&cr);
    for (const Chord *grace : chord.grace_notes())
        if (cr_reaches_outside_measure(*grace)) return true;
    for (const Note *note : chord.notes())
        if (note_reaches_outside_measure(*note)) return true;
    return false;
}

bool measure_has_overlapping_spanners(const Score &score, const Measure &measure) {
    return !score.spanner_map().find_overlapping(measure.tick().ticks(), measure.end_tick().ticks()).empty();
}

engrave::Result<void> check_tuplet_capacity(const Tuplet &tuplet, const Staff &staff, Fraction tick, WrittenDuration written,
                                            const ChordRest *source, const Drumset *kit) {
    const auto tuplet_end = tuplet.tick() + tuplet.actual_ticks();
    const auto needed = elapsed_duration(written, &tuplet, staff, tick).value;
    if (tick + needed > tuplet_end) {
        if (kit) return invalid_arg("drum entry must fit within its measure and tuplet");
        return rejected("the duration does not fit within its tuplet");
    }
    if (source) {
        Fraction available(0, 1);
        bool seen_source = false;
        for (const auto *de : tuplet.elements()) {
            if (de == source) seen_source = true;
            if (seen_source) available += de->ticks();
        }
        if (written.value > available) return rejected("the duration does not fit within its tuplet");
    }
    return {};
}

loia::Vec<TDuration> exact_pieces(Fraction span) {
    if (span.numerator64() <= 0 || span.denominator64() <= 0) return {};
    auto pieces = to_duration_list(span, true);
    Fraction sum;
    for (const auto &d : pieces) sum += d.fraction();
    if (sum != span) return {};
    return pieces;
}

engrave::Result<RhythmSlice> plan_slice(Measure &bar, const Staff &staff, Tuplet *tuplet, Fraction cursor, Fraction remaining) {
    const auto room = (bar.end_tick() - cursor).reduced();
    const auto needed = elapsed_duration({remaining}, tuplet, staff, cursor);
    if (room <= Fraction{} || needed.value <= Fraction{}) return rejected("the measure has no room for this entry");
    WrittenDuration written{remaining};
    if (needed.value > room) {
        const auto converted = written_duration_from_elapsed({room}, tuplet, staff, cursor);
        if (!converted) return rejected("the duration cannot be notated within the measure");
        written = *converted;
    }
    auto pieces = exact_pieces(written.value);
    if (pieces.empty()) return rejected("the duration cannot be notated within the measure");
    const ElapsedDuration elapsed{loia::min(room, needed.value)};
    return RhythmSlice{&bar, cursor, (cursor + elapsed.value).reduced(), written, elapsed, loia::move(pieces)};
}

bool rest_has_non_lyric_attachments(const Rest &target) {
    for (const auto *link : target.link_list()) {
        const auto *rest = to_rest(link);
        if (!rest->el().empty() || rest->dead_slapped() || rest->authored_beam()) return true;
    }
    return false;
}

engrave::Result<void> plan_span_measures(RhythmPlan &plan, const Staff &staff, bool &local_ok, bool &exhausted_score) {
    Fraction cursor = plan.tick;
    Fraction remaining = plan.duration.value;
    Fraction total_elapsed(0, 1);
    exhausted_score = false;

    for (auto *bar : plan.score->measures_view().from(plan.measure->list_index())) {
        auto slice = plan_slice(*bar, staff, plan.tuplet, cursor, remaining);
        if (!slice) return loia::Unexpected(slice.error());
        const auto stop = slice->stop;
        const auto bar_written = slice->written;
        for (auto *segment : bar->segments_view(SegmentType::CHORD_REST)) {
            if (segment->tick() >= stop) break;
            const auto *item = segment->element(plan.track);
            if (!item || !item->is_chord_rest() || item == plan.source) continue;
            const auto *rhythm = to_chord_rest(item);
            if (rhythm->end_tick() > cursor && rhythm->tuplet() != plan.tuplet) {
                return invalid_arg(plan.kit ? "drum entry cannot cross a tuplet boundary" : "rhythm edit cannot cross a tuplet boundary");
            }
            if (segment->tick() < cursor) continue;
            if (auto valid = check_source_bounds(*rhythm); !valid) return valid;
            if (cr_reaches_outside_measure(*rhythm)) local_ok = false;

            if (item->is_rest() && EditRests::has_authored_attachments(*to_rest(item))) {
                const bool can_carry_onset_lyrics = plan.attachments == AttachmentPolicy::CARRY_COMPATIBLE &&
                                                    segment->tick() == plan.tick &&
                                                    (!plan.notes.empty() || plan.tuplet_placeholder == TupletPlaceholder::CHORD_ONSET) &&
                                                    !rest_has_non_lyric_attachments(*to_rest(item));
                if (plan.attachments == AttachmentPolicy::REJECT ||
                    (plan.attachments == AttachmentPolicy::CARRY_COMPATIBLE && !can_carry_onset_lyrics))
                    return invalid_arg("the entry would split or replace a rest with authored attachments");
                if (plan.attachments == AttachmentPolicy::DROP_REPORTED) {
                    plan.warnings.push_back({engrave::Severity::WARNING, "dropped authored attachments on replaced rest"});
                }
            }
            if (item->is_chord() && !to_chord(item)->grace_notes().empty() && plan.graces == GracePolicy::REJECT_IF_PRESENT) {
                return rejected("cannot replace a chord that carries grace notes");
            }
        }

        total_elapsed = (total_elapsed + slice->elapsed.value).reduced();
        plan.slices.push_back(loia::move(*slice));

        if (remaining == bar_written.value) {
            plan.total_elapsed = ElapsedDuration{total_elapsed};
            return {};
        }

        plan.crosses_barline = true;
        local_ok = false;
        const auto next_rem =
            reduce_checked((remaining - bar_written.value).numerator64(), (remaining - bar_written.value).denominator64());
        if (!next_rem || next_rem->numerator64() <= 0) return rejected("the duration cannot be notated within the measure");
        remaining = *next_rem;
        cursor = bar->end_tick();
    }

    exhausted_score = true;
    plan.total_elapsed =
        ElapsedDuration{(total_elapsed + elapsed_duration(WrittenDuration{remaining}, plan.tuplet, staff, cursor).value).reduced()};
    return {};
}

engrave::Result<RhythmPlan> plan_resize(const RhythmRequest &request) {
    if (!request.score) return invalid_arg("a score is required");
    if (!request.source) return invalid_arg("SetDuration requires a source chord or rest");

    ChordRest *source = request.source;
    Score *score = request.score;
    if (source->score() != score) return invalid_arg("the source chord or rest does not belong to the requested score");
    if (source->is_chord() && to_chord(source)->is_grace())
        return rejected("the duration of a grace chord cannot be changed with SetDuration");
    if (source->is_measure_repeat()) return rejected("the duration of a measure repeat cannot be changed");
    if (auto valid = check_source_bounds(*source); !valid) return loia::Unexpected(valid.error());

    const auto dur = reduce_checked(request.duration.value.numerator64(), request.duration.value.denominator64());
    if (!dur || dur->numerator64() <= 0) return invalid_arg("the duration must be a positive fraction of a whole note");

    const auto tick = source->tick();
    const auto track = source->track();
    Measure *measure = source->measure();
    const Staff *staff = score->staff(track2staff(track));
    if (!staff) return invalid_arg("the source track has no staff");
    Tuplet *tuplet = source->tuplet();

    const WrittenDuration written{*dur};
    const ElapsedDuration span = elapsed_duration(written, tuplet, *staff, tick);
    if (source->is_rest() && tick + span.value > measure->end_tick()) return rejected("a rest cannot extend beyond its measure");
    if (!request.may_cross_barline && tick + span.value > measure->end_tick()) return rejected("rhythm edit cannot cross a barline");

    if (source->is_chord() && !to_chord(source)->grace_notes().empty() && request.graces == GracePolicy::REJECT_IF_PRESENT)
        return rejected("cannot replace a chord that carries grace notes");

    RhythmPlan plan{
        .kind = RhythmRequest::Kind::RESIZE,
        .score = score,
        .measure = measure,
        .start_segment = source->segment(),
        .source = source,
        .tuplet = tuplet,
        .track = track,
        .tick = tick,
        .duration = written,
        .total_elapsed = span,
        .graces = request.graces,
        .attachments = request.attachments,
    };

    if (source->is_full_measure_rest() && written.value == source->ticks()) {
        plan.noop_full_measure_rest = true;
        plan.measure_local = true;
        plan.slices.push_back(RhythmSlice{measure, tick, source->end_tick(), written, span});
        return plan;
    }

    bool local_ok =
        !tuplet && !measure->is_mm_rest() && !cr_reaches_outside_measure(*source) && !measure_has_overlapping_spanners(*score, *measure);

    if (written.value > source->ticks()) {
        if (tuplet) {
            if (auto fit = check_tuplet_capacity(*tuplet, *staff, tick, written, source, nullptr); !fit)
                return loia::Unexpected(fit.error());
        }
        bool exhausted_score = false;
        if (auto walked = plan_span_measures(plan, *staff, local_ok, exhausted_score); !walked) return loia::Unexpected(walked.error());
        if (exhausted_score) return rejected("the duration extends past the end of the score");
    } else if (written.value < source->ticks()) {
        const auto remainder = (source->ticks() - written.value).reduced();
        if (!is_exact_duration_list(written.value) || !is_exact_duration_list(remainder)) return rejected("the duration cannot be notated");
        plan.slices.push_back(RhythmSlice{measure, tick, (tick + span.value).reduced(), written, span});
    } else {
        plan.slices.push_back(RhythmSlice{measure, tick, source->end_tick(), written, span});
    }

    plan.measure_local = local_ok && !plan.crosses_barline && !plan.appends_measures && plan.slices.size() == 1;
    return plan;
}

engrave::Result<RhythmPlan> plan_enter(const RhythmRequest &request) {
    if (!request.score) return invalid_arg("a score is required");
    Score *score = request.score;
    if (request.track >= score->ntracks()) return invalid_arg("track is outside the score");

    const auto dur = reduce_checked(request.duration.value.numerator64(), request.duration.value.denominator64());
    if (!dur || dur->numerator64() <= 0) return invalid_arg("the duration must be a positive fraction of a whole note");

    const auto tick_opt = reduce_checked(request.tick.numerator64(), request.tick.denominator64());
    if (!tick_opt || tick_opt->numerator64() < 0) return invalid_arg("the entry tick must be nonnegative");
    const Fraction tick = *tick_opt;

    Measure *measure = score->tick2measure(tick);
    const Staff *staff = score->staff(track2staff(request.track));
    if (!measure || !staff || tick < measure->tick() || tick >= measure->end_tick())
        return rejected("the entry position does not fall inside a measure");

    Segment *start = measure->find_segment(SegmentType::CHORD_REST, tick);
    const bool interior = measure->tick() < tick && tick < measure->end_tick();
    ChordRest *covered =
        interior && (!start || !start->element(request.track)) ? EditRests::covering(*measure, tick, request.track) : nullptr;
    if (covered) {
        if (auto valid = check_source_bounds(*covered); !valid) return loia::Unexpected(valid.error());
    }
    if (covered && !covered->is_rest()) return invalid_arg("the entry position falls inside a sounding event");
    Rest *covering = covered ? to_rest(covered) : nullptr;
    const bool open_voice = interior && track2voice(request.track) != 0 && !measure->has_voice(request.track);
    if (!start && !covering && !open_voice) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::STALE_HANDLE, loia::format("no ChordRest segment at tick {}/{}",
                                                                                              tick.numerator64(), tick.denominator64())});
    }

    Tuplet *tuplet = covering ? covering->tuplet() : nullptr;
    if (const auto *item = start ? start->element(request.track) : nullptr; item && item->is_chord_rest())
        tuplet = to_chord_rest(item)->tuplet();

    const auto shortest = TDuration(DurationType::V_1024TH).fraction();
    if (shortest.denominator() % dur->denominator() != 0) return invalid_arg("the duration cannot be written with ordinary note values");

    const WrittenDuration written{*dur};
    const ElapsedDuration first_span = elapsed_duration(written, tuplet, *staff, tick);

    if (request.kit || !request.may_cross_barline) {
        const auto entry_end = (tick + first_span.value).reduced();
        auto limit = measure->end_tick();
        if (tuplet) limit = loia::min(limit, tuplet->tick() + tuplet->actual_ticks());
        if (entry_end > limit) {
            if (request.kit) return invalid_arg("drum entry must fit within its measure and tuplet");
            return rejected("rhythm edit cannot cross a barline");
        }
    }

    if (tuplet) {
        if (auto fit = check_tuplet_capacity(*tuplet, *staff, tick, written, nullptr, request.kit); !fit)
            return loia::Unexpected(fit.error());
    }

    RhythmPlan plan{
        .kind = RhythmRequest::Kind::ENTER,
        .score = score,
        .measure = measure,
        .start_segment = start,
        .covering_rest = covering,
        .tuplet = tuplet,
        .track = request.track,
        .tick = tick,
        .duration = written,
        .total_elapsed = first_span,
        .notes = request.notes,
        .kit = request.kit,
        .graces = request.graces,
        .attachments = request.attachments,
        .tuplet_placeholder = request.tuplet_placeholder,
        .open_voice = open_voice,
    };

    if (covering && EditRests::has_authored_attachments(*covering)) {
        const bool can_carry_covering_lyrics = request.attachments == AttachmentPolicy::CARRY_COMPATIBLE &&
                                               (!request.notes.empty() || request.tuplet_placeholder == TupletPlaceholder::CHORD_ONSET) &&
                                               !rest_has_non_lyric_attachments(*covering);
        if (request.attachments == AttachmentPolicy::REJECT ||
            (request.attachments == AttachmentPolicy::CARRY_COMPATIBLE && !can_carry_covering_lyrics))
            return invalid_arg("the entry would split a rest with authored attachments");
        if (request.attachments == AttachmentPolicy::DROP_REPORTED)
            plan.warnings.push_back({engrave::Severity::WARNING, "dropped authored attachments on split rest"});
    }

    if (covering || open_voice) {
        const auto begin = covering ? covering->tick() : measure->tick();
        const auto end = covering ? covering->end_tick() : measure->end_tick();
        const auto leading =
            EditRests::split_duration(tick - begin, elapsed_duration(WrittenDuration{{1, 1}}, tuplet, *staff, begin).value);
        const auto trailing = EditRests::split_duration(end - tick, elapsed_duration(WrittenDuration{{1, 1}}, tuplet, *staff, tick).value);
        if (!leading || !trailing) return invalid_arg("the entry position does not split into notated rests");
    }

    bool local_ok = !tuplet && !measure->is_mm_rest() && (!covering || !cr_reaches_outside_measure(*covering)) &&
                    !measure_has_overlapping_spanners(*score, *measure);

    bool exhausted_score = false;
    if (auto walked = plan_span_measures(plan, *staff, local_ok, exhausted_score); !walked) return loia::Unexpected(walked.error());

    if (exhausted_score) {
        if (!request.may_cross_barline || request.kit) {
            if (request.kit) return invalid_arg("drum entry must fit within its measure and tuplet");
            return rejected("rhythm edit cannot cross a barline");
        }
        plan.appends_measures = true;
        plan.crosses_barline = true;
        local_ok = false;
    }

    plan.measure_local = local_ok && !plan.crosses_barline && !plan.appends_measures && plan.slices.size() == 1;
    return plan;
}

engrave::Result<RhythmApplied> apply_resize(const RhythmPlan &plan) {
    RhythmApplied applied;
    applied.warnings = plan.warnings;
    if (plan.noop_full_measure_rest) return applied;

    Score *score = plan.score;
    ChordRest *source = plan.source;
    const track_idx_t track = plan.track;
    const bool was_chord = source->is_chord();

    score->change_c_rlen(source, plan.duration.value);

    const auto realized = [&](const Fraction &at_tick) -> ChordRest * {
        auto *current = score->tick2measure(at_tick);
        auto *segment = current ? current->find_segment(SegmentType::CHORD_REST, at_tick) : nullptr;
        auto *elem = segment ? segment->element(track) : nullptr;
        return elem && elem->is_chord_rest() ? to_chord_rest(elem) : nullptr;
    };
    auto *piece = realized(plan.tick);
    if (!piece || piece->is_chord() != was_chord) return rejected("the engine did not realize the requested duration");

    Fraction remaining = plan.duration.value;
    for (;;) {
        applied.chord_rests.push_back(piece);
        if (piece->is_chord()) {
            for (Note *note : to_chord(piece)->notes()) applied.notes.push_back(note);
        }
        remaining -= piece->ticks();
        if (remaining.is_zero()) break;
        if (remaining.numerator64() < 0) return rejected("the engine did not realize the requested duration");
        auto *next = realized(piece->end_tick());
        if (!next || next->is_chord() != was_chord) return rejected("the engine did not realize the requested duration");
        if (was_chord) {
            const auto *prev_chord = to_chord(piece);
            const auto *next_chord = to_chord(next);
            const auto *tie = prev_chord->notes().empty() ? nullptr : prev_chord->notes().front()->tie_for();
            if (!tie || !tie->end_note() || tie->end_note()->chord() != next_chord)
                return rejected("the engine did not connect the resized chord pieces");
        }
        piece = next;
    }
    LOIA_DEBUG_ASSERT(remaining.is_zero());
    return applied;
}

// Removal severs beam membership before new linked owners exist. DetachedStore
// keeps the old owners alive until commit, including excerpt-local overrides.
struct Predecessor {
    ChordRest *item;
    Beam *beam;
    Fraction tick;
};

void remember_linked(loia::SmallVec<Predecessor, 4> &before, ChordRest &item) {
    for (auto *link : item.link_list()) {
        auto *cr = to_chord_rest(link);
        before.push_back({cr, cr->authored_beam(), cr->tick()});
    }
}

engrave::Result<RhythmApplied> apply_enter(const RhythmPlan &plan, loia::SmallVec<Predecessor, 4> &before) {
    RhythmApplied applied;
    applied.warnings = plan.warnings;
    Score *score = plan.score;
    const track_idx_t track = plan.track;
    Segment *start = plan.start_segment;

    const bool carry_onset = !plan.notes.empty() || plan.tuplet_placeholder == TupletPlaceholder::CHORD_ONSET;
    loia::Vec<Lyrics *> carried_lyrics;
    if (plan.covering_rest && plan.attachments == AttachmentPolicy::CARRY_COMPATIBLE && carry_onset) {
        carried_lyrics = plan.covering_rest->lyrics().to_vec();
    }

    if (plan.covering_rest || plan.open_voice) {
        auto split = EditRests::split_at(*plan.measure, plan.tick, track, plan.covering_rest, plan.tuplet);
        if (!split) return loia::Unexpected(loia::move(split.error()));
        start = split->start_segment;
        if (plan.covering_rest) remember_linked(before, *split->right.front());
    }

    if (auto *old = start->element(track); old && old->is_rest() && plan.attachments == AttachmentPolicy::DROP_REPORTED) {
        for (auto *lyric : to_rest(old)->lyrics().to_vec()) score->remove_element_linked(lyric);
    }

    if (carry_onset && carried_lyrics.empty()) {
        if (auto *old = to_chord_rest(start->element(track))) carried_lyrics = old->lyrics().to_vec();
    }

    const bool target_is_rest = !start->element(track) || start->element(track)->is_rest();
    loia::Vec<Note *> previous(plan.notes.size());
    const auto enter_slice = [&](const RhythmSlice &slice, Segment &onset) {
        if (track2voice(track)) score->expand_voice(&onset, track);
        auto *old = onset.element(track);
        loia::Vec<Chord *> graces;
        if (old && old->is_chord() && !plan.notes.empty() && plan.graces == GracePolicy::KEEP_ON_SUCCESSOR)
            graces = to_chord(old)->grace_notes().to_vec();

        // Warn when overwriting chords discards lyrics, articulations, or note spanners.
        {
            loia::HashSet<const Spanner *> warned_note_spanners;
            for (auto *seg = &onset; seg && seg->tick() < slice.stop; seg = seg->next(SegmentType::CHORD_REST)) {
                auto *cr = seg->element(track);
                if (!cr || !cr->is_chord()) continue;
                const bool is_onset = seg->tick() == slice.start;
                const loia::StrView overwrite_reason =
                    plan.tuplet_placeholder != TupletPlaceholder::NONE ?
                        (is_onset && plan.tuplet_placeholder == TupletPlaceholder::REST_ONSET ? " by a rest" : " by a tuplet") :
                        (plan.notes.empty() ? " by a rest" : "");
                if ((!is_onset || !carry_onset) && !to_chord_rest(cr)->lyrics().empty()) {
                    applied.warnings.push_back(
                        {engrave::Severity::WARNING,
                         loia::format("dropped {} lyric(s) at {} on staff {} voice {} because the chord was overwritten{}",
                                      to_chord_rest(cr)->lyrics().size(), format_edit_location(*score, seg->tick()), track2staff(track) + 1,
                                      track2voice(track) + 1, overwrite_reason)});
                }
                if (!to_chord(cr)->articulations().empty()) {
                    loia::String syms;
                    loia::usize count = 0;
                    for (const Articulation *art : to_chord(cr)->articulations()) {
                        if (!art) continue;
                        if (count > 0) syms += ", ";
                        const loia::StrView sym = art->text_type() == ArticulationTextType::NO_TEXT ?
                                                      SymNames::name_for_sym_id(art->sym_id()) :
                                                      TConv::to_xml(art->text_type());
                        syms += sym.empty() ? loia::StrView(art->type_name()) : sym;
                        ++count;
                    }
                    if (count > 0) {
                        applied.warnings.push_back(
                            {engrave::Severity::WARNING,
                             loia::format("dropped {} articulation(s) ({}) at {} on staff {} voice {} because the chord was overwritten{}",
                                          count, syms, format_edit_location(*score, seg->tick()), track2staff(track) + 1,
                                          track2voice(track) + 1, overwrite_reason)});
                    }
                }
                for (const Note *note : to_chord(cr)->notes()) {
                    for (const Spanner *sp : note->spanner_for()) {
                        if (warned_note_spanners.insert(sp).second) {
                            applied.warnings.push_back(
                                {engrave::Severity::WARNING,
                                 loia::format("dropped {} at {} on staff {} voice {} because its note was replaced", sp->type_name(),
                                              format_edit_location(*score, cr->tick()), track2staff(track) + 1, track2voice(track) + 1)});
                        }
                    }
                    for (const Spanner *sp : note->spanner_back()) {
                        if (warned_note_spanners.insert(sp).second) {
                            applied.warnings.push_back(
                                {engrave::Severity::WARNING,
                                 loia::format("dropped {} ending at {} on staff {} voice {} because its note was replaced", sp->type_name(),
                                              format_edit_location(*score, cr->tick()), track2staff(track) + 1, track2voice(track) + 1)});
                        }
                    }
                }
            }
        }

        clear_track_span(onset, track, slice.stop, plan.tuplet, nullptr, target_is_rest, &applied.warnings,
                         plan.tuplet_placeholder != TupletPlaceholder::NONE ? " by a tuplet" : "");
        auto tick = slice.start;
        ChordRest *first_piece = nullptr;
        for (const auto &duration : slice.pieces) {
            ChordRest *piece;
            if (plan.notes.empty()) {
                piece = score->add_rest(tick, track, duration, plan.tuplet);
                applied.created.push_back(piece);
            } else {
                auto *chord = Factory::create_chord(score->dummy());
                chord->set_track(track);
                chord->set_duration_type(duration);
                chord->set_ticks(duration.fraction());
                chord->set_tuplet(plan.tuplet);
                if (plan.kit) chord->set_stem_direction(plan.kit->stem_direction(plan.notes.front().pitch));
                auto *lead = Factory::create_note(chord);
                chord->add(lead);
                lead->set_nval(plan.notes.front(), tick);
                score->add_cr(chord, slice.measure, tick);
                piece = chord;
                applied.created.push_back(chord);

                // Both endpoints now have linked owners. Use the request's
                // pitch order even if the chord sorts notes by staff line.
                for (loia::usize i = 0; i < plan.notes.size(); ++i) {
                    auto *note = i == 0 ? lead : NoteInput::add_note_to_chord(score, chord, plan.notes[i]);
                    if (previous[i]) {
                        auto *tie = Factory::create_tie(previous[i]);
                        tie->set_note_span(previous[i], note);
                        score->add_element_linked(tie);
                    }
                    previous[i] = note;
                    applied.notes.push_back(note);
                    applied.created.push_back(note);
                }
                for (auto *grace : graces) score->change_parent(grace, chord, chord->staff_idx());
                graces.clear();
                if (plan.kit) update_percussion_notes(chord, plan.kit);
            }
            if (!first_piece) first_piece = piece;
            for (auto *lyric : carried_lyrics) score->change_parent(lyric, piece, piece->staff_idx());
            carried_lyrics.clear();
            applied.chord_rests.push_back(piece);
            tick += piece->actual_ticks();
        }
        // Re-anchor surviving non-grace slurs at slice.start to the replacement chord (preserving surviving grace
        // anchors by identity), or drop with a warning if overwritten by a rest or if a grace endpoint was removed.
        if (first_piece) {
            const auto is_live_grace = [](const EngravingItem *item) {
                if (!item || !item->is_chord()) return false;
                const auto *ch = to_chord(item);
                if (!ch->is_grace()) return false;
                const auto *parent = ch->ownership_parent();
                if (!parent || !parent->is_chord()) return false;
                const auto *owner = to_chord(parent);
                const auto *seg = owner->segment();
                return seg && seg->element(owner->track()) == owner;
            };
            const auto slurs = score->spanner_map().find_overlapping(slice.start.ticks(), slice.start.ticks());
            for (const auto &entry : slurs) {
                Spanner *sp = entry.value;
                if (!sp || !sp->is_slur()) continue;
                const bool at_start = sp->track() == track && sp->tick() == slice.start;
                const bool at_end = sp->effective_track2() == track && sp->tick2() == slice.start;
                if (!at_start && !at_end) continue;
                const bool start_dead_grace = at_start && sp->start_element() && sp->start_element()->is_chord() &&
                                              to_chord(sp->start_element())->is_grace() && !is_live_grace(sp->start_element());
                const bool end_dead_grace = at_end && sp->end_element() && sp->end_element()->is_chord() &&
                                            to_chord(sp->end_element())->is_grace() && !is_live_grace(sp->end_element());
                if (first_piece->is_chord() && !start_dead_grace && !end_dead_grace) {
                    for (EngravingObject *link : sp->link_list()) {
                        auto *lsp = to_spanner(link);
                        if (at_start && !is_live_grace(lsp->start_element())) {
                            if (auto *cr = lsp->score()->find_cr(slice.start, lsp->track()); cr && cr->is_chord()) {
                                if (auto *prev = lsp->start_element(); prev && prev->is_chord() && prev != cr)
                                    to_chord(prev)->remove_starting_spanner(lsp);
                                lsp->set_start_element(cr);
                                to_chord(cr)->add_starting_spanner(lsp);
                            }
                        }
                        if (at_end && !is_live_grace(lsp->end_element())) {
                            if (auto *cr = lsp->score()->find_cr(slice.start, lsp->effective_track2()); cr && cr->is_chord()) {
                                if (auto *prev = lsp->end_element(); prev && prev->is_chord() && prev != cr)
                                    to_chord(prev)->remove_ending_spanner(lsp);
                                lsp->set_end_element(cr);
                                to_chord(cr)->add_ending_spanner(lsp);
                            }
                        }
                    }
                } else if (plan.tuplet_placeholder == TupletPlaceholder::CHORD_ONSET && !start_dead_grace && !end_dead_grace) {
                    // The tuplet's first member immediately enters a pitched chord at slice.start and re-anchors this slur.
                } else {
                    applied.warnings.push_back(
                        {engrave::Severity::WARNING,
                         loia::format("dropped {} spanning {}..{} on staff {} voice {} because an endpoint was {}", sp->type_name(),
                                      format_edit_location(*score, sp->tick()), format_edit_location(*score, sp->tick2()),
                                      track2staff(track) + 1, track2voice(track) + 1,
                                      (first_piece->is_chord() || plan.tuplet_placeholder == TupletPlaceholder::CHORD_ONSET) ?
                                          "removed with its grace chord" :
                                          "overwritten by a rest")});
                    score->remove_element_linked(sp);
                }
            }
        }
        LOIA_DEBUG_ASSERT(tick == slice.stop);
    };

    Fraction remaining = plan.duration.value;
    for (const auto &slice : plan.slices) {
        auto *onset = slice.measure == plan.measure ? start : slice.measure->ensure_segment(SegmentType::CHORD_REST, slice.start);
        enter_slice(slice, *onset);
        remaining -= slice.written.value;
    }
    // A new measure's actual length and local stretch are available only
    // after insertion. Plan it with the same rules as the existing bars.
    while (plan.appends_measures && remaining > Fraction{}) {
        const auto cursor = score->end_tick();
        score->append_measures(1);
        auto *bar = score->last_measure();
        if (!bar || bar->tick() != cursor) return rejected("could not append a measure for the entry");
        auto slice = plan_slice(*bar, *score->staff(track2staff(track)), nullptr, cursor, remaining);
        if (!slice) return loia::Unexpected(slice.error());
        auto *onset = bar->ensure_segment(SegmentType::CHORD_REST, cursor);
        if (!onset->element(track)) score->add_rest(onset, track, TDuration(DurationType::V_MEASURE), nullptr);
        enter_slice(*slice, *onset);
        remaining -= slice->written.value;
    }
    LOIA_DEBUG_ASSERT(remaining.is_zero());
    return applied;
}

} // namespace

loia::String format_edit_location(const Score &score, Fraction tick) {
    tick.reduce();
    if (const Measure *bar = score.tick2measure(tick)) {
        loia::i32 printed = 0;
        for (const Measure *m : score.measures_view()) {
            if (!m->exclude_from_numbering()) ++printed;
            if (m == bar) {
                const loia::i32 bar_num = m->exclude_from_numbering() ? 0 : printed;
                auto offset = (tick - bar->tick()).reduced();
                if (offset.numerator64() == 0) {
                    return loia::format("bar {} offset 0", bar_num);
                }
                return loia::format("bar {} offset {}/{}", bar_num, offset.numerator64(), offset.denominator64());
            }
        }
    }
    return loia::format("{}/{}", tick.numerator64(), tick.denominator64());
}

ElapsedDuration elapsed_duration(WrittenDuration duration, const Tuplet *tuplet, const Staff &staff, Fraction tick) {
    Fraction f = duration.value / staff.time_stretch(tick);
    for (const Tuplet *t = tuplet; t; t = t->tuplet()) {
        f /= t->ratio();
    }
    f.reduce();
    return ElapsedDuration{f};
}

loia::Optional<WrittenDuration> written_duration_from_elapsed(ElapsedDuration duration, const Tuplet *tuplet, const Staff &staff,
                                                              Fraction tick) {
    auto cur = reduce_checked(duration.value.numerator64(), duration.value.denominator64());
    if (!cur || cur->numerator64() < 0) return loia::nullopt;
    const auto stretch = reduce_checked(staff.time_stretch(tick).numerator64(), staff.time_stretch(tick).denominator64());
    if (!stretch || stretch->numerator64() <= 0) return loia::nullopt;
    cur = reduce_checked(cur->numerator64() * stretch->numerator64(), cur->denominator64() * stretch->denominator64());
    if (!cur) return loia::nullopt;
    for (const Tuplet *t = tuplet; t; t = t->tuplet()) {
        const auto ratio = reduce_checked(t->ratio().numerator64(), t->ratio().denominator64());
        if (!ratio || ratio->numerator64() <= 0) return loia::nullopt;
        cur = reduce_checked(cur->numerator64() * ratio->numerator64(), cur->denominator64() * ratio->denominator64());
        if (!cur) return loia::nullopt;
    }
    return WrittenDuration{*cur};
}

bool is_exact_duration_list(const Fraction &span) { return !exact_pieces(span).empty(); }

engrave::Result<RhythmPlan> plan_rhythm(const RhythmRequest &request) {
    switch (request.kind) {
        case RhythmRequest::Kind::ENTER: return plan_enter(request);
        case RhythmRequest::Kind::RESIZE: return plan_resize(request);
    }
    return invalid_arg("unknown rhythm request kind");
}

engrave::Result<RhythmApplied> apply_rhythm(const RhythmPlan &plan, MutationSession &session) {
    if (!session.is_active()) return rejected("apply_rhythm requires an active MutationSession");
    if (!plan.score) return invalid_arg("a rhythm plan requires a score");

    loia::SmallVec<Predecessor, 4> before;
    for (const auto &slice : plan.slices) {
        for (auto *seg : slice.measure->segments_view(SegmentType::CHORD_REST)) {
            if (seg->tick() >= slice.stop) break;
            if (seg->tick() < slice.start) continue;
            auto *item = seg->element(plan.track);
            if (!item || !item->is_chord_rest()) continue;
            remember_linked(before, *to_chord_rest(item));
            if (plan.graces == GracePolicy::REPLACE && item->is_chord()) {
                for (auto *grace : to_chord(item)->grace_notes().to_vec()) plan.score->remove_element_linked(grace);
            }
        }
    }

    auto applied = plan.kind == RhythmRequest::Kind::ENTER ? apply_enter(plan, before) : apply_resize(plan);
    if (!applied) return applied;
    loia::Vec<Beam *> unclaimed;
    for (const auto &[old, beam, tick] : before) {
        auto *measure = old->score()->tick2measure(tick);
        auto *seg = measure ? measure->find_segment(SegmentType::CHORD_REST, tick) : nullptr;
        auto *next = seg ? to_chord_rest(seg->element(old->track())) : nullptr;
        if (old == next) continue;
        if (next) session.carry(*old, *next);
        if (!beam) continue;
        if (next && !next->authored_beam() && !compute_beam_group(*next).empty()) {
            beam->add(next);
        } else if (beam->empty() && loia::find(unclaimed.begin(), unclaimed.end(), beam) == unclaimed.end()) {
            unclaimed.push_back(beam);
        }
    }
    for (auto *beam : unclaimed) {
        if (!beam->empty()) continue;
        for (const auto &entry : beam->authored_overrides.entries())
            session.dropped_overrides.push_back({beam->eid(), entry.child, entry.pid});
    }
    return applied;
}

} // namespace engrave::score
