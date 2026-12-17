// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {

loia::Optional<Fraction> reduce_engine_fraction(loia::i64 num, loia::i64 den) {
    if (den <= 0) return loia::nullopt;
    // Taking the remainder first keeps INT64_MIN out of loia::gcd.
    const auto divisor = loia::gcd(num % den, den);
    num /= divisor;
    den /= divisor;
    if (num < loia::min_value<int>() || num > loia::max_value<int>() || den > loia::max_value<int>()) return loia::nullopt;
    return Fraction(static_cast<int>(num), static_cast<int>(den));
}

// The entry onset keeps its anchors. Remove only annotations and slur
// endpoints on displaced segments strictly inside the cleared span.
void clear_interior_anchors(Score &score, track_idx_t track, Fraction start_tick, Fraction stop, loia::Vec<engrave::Diagnostic> *warnings) {
    if (start_tick >= stop) return;
    auto *first = score.tick2right_segment(start_tick);
    while (first && first->tick() <= start_tick) first = first->next1();
    auto *last = score.tick2right_segment(stop);
    if (first && last && *first < *last) {
        for (auto *seg = first, *next = first; seg && seg != last; seg = next) {
            next = seg->next1();
            for (auto *item : seg->annotations().to_vec()) {
                if (item->track() == track && !item->system_flag() && !item->allow_time_anchor()) loia::ignore = score.delete_item(item);
            }
        }
    }

    const auto inside = [&](Fraction tick) { return start_tick < tick && tick < stop; };
    const auto spanners = score.spanner_map().find_overlapping(start_tick.ticks(), stop.ticks() - 1);
    for (const auto &entry : spanners) {
        auto *sp = entry.value;
        if (!sp->is_slur()) continue;
        const bool start_inside = sp->track() == track && inside(sp->tick());
        const bool end_inside = sp->effective_track2() == track && inside(sp->tick2());
        if (start_inside || end_inside) {
            if (warnings) {
                auto t1 = sp->tick();
                auto t2 = sp->tick2();
                t1.reduce();
                t2.reduce();
                warnings->push_back(
                    {engrave::Severity::WARNING,
                     loia::format("dropped {} spanning {}/{}..{}/{} on staff {} voice {} because an endpoint was overwritten",
                                  sp->type_name(), t1.numerator64(), t1.denominator64(), t2.numerator64(), t2.denominator64(),
                                  track2staff(track) + 1, track2voice(track) + 1)});
            }
            score.remove_element_linked(sp);
        }
    }
}

void restore_tail(ChordRest &source, Tuplet *scope, Fraction start, Fraction end, bool removed_tuplet) {
    auto &score = *source.score();
    auto &staff = *source.staff();
    auto *measure = source.measure();
    const auto written = written_duration_from_elapsed({end - start}, scope, staff, start);
    if (!written) return;
    loia::Vec<TDuration> durations;
    if (scope) {
        durations = to_duration_list(written->value, false);
        loia::reverse(durations.begin(), durations.end());
    } else {
        auto *sig = staff.time_sig(start);
        const auto stretch = staff.time_stretch(start);
        durations = to_rhythmic_duration_list(written->value, true, (start - measure->tick()) * stretch,
                                              sig ? sig->sig() : score.sigmap()->timesig(start).nominal(), measure, 0, stretch);
    }
    for (const auto &duration : durations) {
        // A removed tuplet cannot own the new tail. Otherwise retain the
        // uncovered portion of the original chord/rest, including appearance.
        auto *piece = removed_tuplet ? score.add_rest(start, source.track(), duration, scope) : score.add_clone(&source, start, duration);
        start += piece->actual_ticks();
    }
}

} // namespace

void clear_track_span(Segment &start, track_idx_t track, Fraction stop, Tuplet *scope, ChordRest *retain, bool tail_as_rest,
                      loia::Vec<engrave::Diagnostic> *warnings) {
    auto &score = *start.score();
    const auto start_tick = start.tick();
    stop = loia::min(stop, scope ? scope->end_tick() : start.measure()->end_tick());
    // Walk actual onsets. Empty slots on secondary voices consume no events.
    for (auto *seg = &start, *next = &start; seg && seg->tick() < stop; seg = next) {
        next = seg->next(SegmentType::CHORD_REST);
        auto *cr = to_chord_rest(seg->element(track));
        if (!cr) continue;
        auto *nested = cr->tuplet();
        if (nested != scope) {
            while (nested && nested->tuplet() != scope) nested = nested->tuplet();
            if (!nested) break;
        }
        if (cr->is_chord()) {
            if (auto *tremolo = to_chord(cr)->tremolo_two_chord()) score.remove_element_linked(tremolo);
        }
        const bool remove_group = nested != scope;
        const auto end = remove_group ? nested->end_tick() : cr->end_tick();
        if (remove_group) {
            while (next && next->tick() < end) next = next->next(SegmentType::CHORD_REST);
            score.cmd_delete_tuplet(nested, false);
        } else if (cr != retain) {
            score.remove_element_linked(cr);
        }
        if (end > stop) restore_tail(*cr, scope, stop, end, remove_group || tail_as_rest);
    }
    clear_interior_anchors(score, track, start_tick, stop, warnings);
}

void clear_measure_track(Measure &measure, track_idx_t track) {
    if (auto *first = measure.first(SegmentType::CHORD_REST)) clear_track_span(*first, track, measure.end_tick(), nullptr);
}

bool EditRests::has_authored_attachments(const Rest &target) {
    for (const auto *link : target.link_list()) {
        const auto *rest = to_rest(link);
        if (!rest->lyrics().empty() || !rest->el().empty() || rest->dead_slapped() || rest->authored_beam()) return true;
    }
    return false;
}

ChordRest *EditRests::covering(Measure &measure, const Fraction &tick, track_idx_t track) {
    EngravingItem *previous = nullptr;
    for (auto *segment : measure.segments_view(SegmentType::CHORD_REST)) {
        if (segment->tick() >= tick) break;
        if (auto *item = segment->element(track)) previous = item;
    }
    if (!previous || !previous->is_chord_rest()) return nullptr;
    auto *rhythm = to_chord_rest(previous);
    return tick < rhythm->end_tick() ? rhythm : nullptr;
}

loia::Optional<Fraction> EditRests::split_duration(const Fraction &length, const Fraction &unit) {
    const auto offset = reduce_engine_fraction(length.numerator64(), length.denominator64());
    if (!offset) return loia::nullopt;
    const auto local = *offset / unit;
    const auto duration = reduce_engine_fraction(local.numerator64(), local.denominator64());
    // A rest can only be split at multiples of the shortest notated duration.
    const auto shortest = TDuration(DurationType::V_1024TH).fraction();
    if (!duration || shortest.denominator() % duration->denominator() != 0) return loia::nullopt;
    return duration;
}

engrave::Result<SplitRests> EditRests::split_at(Measure &measure, const Fraction &tick, track_idx_t track, Rest *covering, Tuplet *tuplet) {
    Score *score = measure.score();
    const Staff *staff = score->staff(track2staff(track));
    const auto begin = covering ? covering->tick() : measure.tick();
    const auto end = covering ? covering->end_tick() : measure.end_tick();
    const auto leading = split_duration(tick - begin, actual_ticks({1, 1}, tuplet, staff->time_stretch(begin)));
    const auto trailing = split_duration(end - tick, actual_ticks({1, 1}, tuplet, staff->time_stretch(tick)));
    if (!leading || !trailing)
        return loia::Unexpected(
            engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "the entry position does not split into notated rests"});
    const auto originals = covering ? covering->link_list() : SmallLinkList{};
    if (covering) score->remove_element_linked(covering);
    auto left = score->set_rests(begin, track, *leading, true, tuplet);
    if (left.empty())
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "the engine could not enter the leading rest"});
    auto right = score->set_rests(tick, track, *trailing, true, tuplet);
    if (right.empty())
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "the engine could not enter the trailing rest"});
    // Empty secondary voices normally start with implicit gaps. This split
    // authors the leading silence so normalization retains it as a rest.
    for (auto *rest : left) rest->set_gap(false);
    // The leading rest at the original onset inherits compatible dot overrides.
    // Appearance applies to every piece, independently on each linked staff.
    for (auto *owner : originals) {
        auto *original = to_rest(owner);
        for (const auto *side : loia::Array{&left, &right}) {
            for (auto *rest : *side) {
                auto *piece = original == covering ? rest : rest->find_linked_in_staff(original->staff());
                if (!piece) continue;
                if (rest == left.front())
                    score->master_score()->mutation_session()->carry(*original, *to_rest(piece));
                else {
                    piece->set_visible(original->visible());
                    piece->trigger_layout();
                    piece->set_color(original->color());
                    piece->trigger_layout();
                }
            }
        }
    }
    Segment *start_segment = right.front()->segment();
    return SplitRests{loia::move(left), loia::move(right), start_segment};
}

} // namespace engrave::score
