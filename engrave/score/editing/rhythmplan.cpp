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

engrave::Result<void> plan_span_measures(RhythmPlan &plan, const Staff &staff, bool &local_ok, bool &exhausted_score) {
    Measure *bar = plan.measure;
    Fraction cursor = plan.tick;
    Fraction remaining = plan.duration.value;
    Fraction total_elapsed(0, 1);
    exhausted_score = false;

    for (; bar; bar = bar->next_measure()) {
        const auto room = (bar->end_tick() - cursor).reduced();
        const auto needed = elapsed_duration(WrittenDuration{remaining}, plan.tuplet, staff, cursor).value;
        const bool fits_in_bar = needed <= room;
        const auto stop = fits_in_bar ? (cursor + needed).reduced() : bar->end_tick();

        WrittenDuration bar_written;
        if (fits_in_bar) {
            bar_written = WrittenDuration{remaining};
        } else {
            const auto converted = written_duration_from_elapsed(ElapsedDuration{room}, plan.tuplet, staff, cursor);
            if (!converted) return rejected("the duration cannot be notated within the measure");
            bar_written = *converted;
        }
        if (!is_exact_duration_list(bar_written.value)) return rejected("the duration cannot be notated within the measure");

        for (auto *segment = bar->first(SegmentType::CHORD_REST); segment && segment->tick() < stop;
             segment = segment->next(SegmentType::CHORD_REST)) {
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
                if (plan.attachments == AttachmentPolicy::REJECT)
                    return invalid_arg("the entry would split or replace a rest with authored attachments");
                if (plan.attachments == AttachmentPolicy::DROP_REPORTED) {
                    plan.warnings.push_back({engrave::Severity::WARNING, "dropped authored attachments on replaced rest"});
                }
            }
            if (item->is_chord() && !to_chord(item)->grace_notes().empty() && plan.graces == GracePolicy::REJECT_IF_PRESENT) {
                return rejected("cannot replace a chord that carries grace notes");
            }
        }

        const ElapsedDuration slice_elapsed{fits_in_bar ? needed : room};
        plan.slices.push_back(RhythmSlice{bar, cursor, stop, bar_written, slice_elapsed});
        total_elapsed = (total_elapsed + slice_elapsed.value).reduced();

        if (fits_in_bar) {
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
        .open_voice = open_voice,
    };

    if (covering && EditRests::has_authored_attachments(*covering)) {
        if (request.attachments == AttachmentPolicy::REJECT) return invalid_arg("the entry would split a rest with authored attachments");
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

    loia::Vec<Lyrics *> carried_lyrics;
    if (plan.covering_rest && plan.attachments == AttachmentPolicy::CARRY_COMPATIBLE && !plan.notes.empty()) {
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

    auto mapped_value = [](NoteVal value) { return value; };
    const NoteVal first = plan.notes.empty() ? NoteVal() : mapped_value(plan.notes.front());
    const auto stem = plan.kit && !plan.notes.empty() ? plan.kit->stem_direction(first.pitch) : DirectionV::AUTO;
    EngravingItem *last = nullptr;
    score->set_note_rest_at(start, track, first, plan.duration.value, stem, false, {}, false, &last);

    const auto piece_at = [&](const Fraction &offset) -> ChordRest * {
        auto *current = plan.measure;
        while (current && offset >= current->end_tick()) current = current->next_measure();
        auto *segment = current ? current->find_segment(SegmentType::CHORD_REST, offset) : nullptr;
        auto *item = segment ? segment->element(track) : nullptr;
        return item && item->is_chord_rest() ? to_chord_rest(item) : nullptr;
    };
    auto *piece = piece_at(plan.tick);
    if (!piece || !last) return rejected("the engine left no chord or rest at this position");

    if (!carried_lyrics.empty()) {
        for (Lyrics *lyric : carried_lyrics) score->change_parent(lyric, piece, piece->staff_idx());
    }

    loia::Vec<Note *> previous(plan.notes.size());
    Fraction remaining = plan.duration.value;
    for (;;) {
        applied.chord_rests.push_back(piece);
        applied.created.push_back(piece);
        remaining -= piece->ticks();
        if (!plan.notes.empty()) {
            auto *chord = piece->is_chord() ? to_chord(piece) : nullptr;
            Note *lead = chord ? chord->find_note(first.pitch) : nullptr;
            if (!lead || (previous.front() && (!previous.front()->tie_for() || previous.front()->tie_for()->end_note() != lead)))
                return rejected("the engine did not connect the entered chord pieces");
            applied.notes.push_back(lead);
            applied.created.push_back(lead);
            previous.front() = lead;
            for (loia::usize i = 1; i < plan.notes.size(); ++i) {
                Note *note = NoteInput::add_note_to_chord(score, chord, mapped_value(plan.notes[i]));
                if (previous[i]) {
                    auto *tie = Factory::create_tie(previous[i]);
                    tie->set_note_span(previous[i], note);
                    score->add_element_linked(tie);
                }
                applied.notes.push_back(note);
                applied.created.push_back(note);
                previous[i] = note;
            }
            if (plan.kit) update_percussion_notes(chord, plan.kit);
        }
        if (last == piece || (!previous.empty() && last == previous.front())) {
            if (remaining.is_zero()) return applied;
            break;
        }
        if (remaining <= Fraction(0, 1)) break;
        piece = piece_at(piece->end_tick());
        if (!piece) break;
    }
    return rejected("the engine did not fill the requested duration");
}

} // namespace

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

bool is_exact_duration_list(const Fraction &span) {
    if (span.numerator64() <= 0 || span.denominator64() <= 0) return false;
    const auto durations = to_duration_list(span, true);
    if (durations.empty()) return false;
    Fraction sum(0, 1);
    for (const auto &d : durations) sum += d.fraction();
    return sum == span;
}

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
        for (auto *seg = slice.measure->first(SegmentType::CHORD_REST); seg && seg->tick() < slice.stop;
             seg = seg->next(SegmentType::CHORD_REST)) {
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
