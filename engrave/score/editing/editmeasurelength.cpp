// SPDX-License-Identifier: GPL-3.0-only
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

loia::Unexpected<engrave::Error> rejected_edit(loia::String message) {
    return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, loia::move(message)});
}

} // namespace

engrave::Result<void> EditMeasure::resize(Measure &measure, Fraction length, bool pickup) {
    if (length.numerator64() <= 0 || length.denominator64() <= 0) return invalid_arg("the measure length must be a positive fraction");
    const auto start = measure.tick();
    const auto end = start + length;
    const auto old_end = measure.end_tick();
    loia::Vec<Measure *> measures;
    loia::Vec<ChordRest *> full_rests;
    loia::Vec<ChordRest *> trailing_rests;

    struct Extension {
        Measure *bar;
        track_idx_t track;
        Fraction duration;
    };

    loia::Vec<Extension> extensions;
    loia::HashSet<const EngravingObject *> seen;

    // Check every voice in every score before touching a linked object. Excerpts can
    // contain independent music, and changing a bar moves all later tick lookups.
    for (Score *score : measure.score()->score_list()) {
        auto *bar = score->tick2measure(start);
        if (!bar || bar->tick() != start || bar->end_tick() != old_end) return rejected_edit("the linked measure could not be matched");
        measures.push_back(bar);
        if (end > old_end) {
            for (loia::usize i = 0; i < score->nstaves(); ++i) {
                const auto track = staff2track(i);
                const auto *first = bar->find_chord_rest(start, track);
                if (first && first->is_rest() && first->is_full_measure_rest()) continue;
                const auto duration = ((end - old_end) * score->staff(i)->time_stretch(start)).reduced();
                const auto shortest = TDuration(DurationType::V_1024TH).fraction();
                if (shortest.denominator() % duration.denominator() != 0) return rejected_edit("the extension cannot be notated");
                extensions.push_back({bar, track, duration});
            }
        }
        for (auto *s = bar->first(); s; s = s->next()) {
            const bool truncated = end < old_end && s->tick() >= end;
            if (truncated) {
                for (auto *annotation : s->annotations())
                    if (!annotation->generated()) return rejected_edit("the new measure length would truncate an annotation");
            }
            for (auto *item : s->elist()) {
                if (!item) continue;
                if (!item->is_chord_rest()) {
                    // End barlines follow the measure boundary in Measure::move_ticks_impl.
                    if (truncated && !item->generated() && !(s->is_end_bar_line_type() && s->tick() == old_end))
                        return rejected_edit("the new measure length would truncate an authored element");
                    continue;
                }
                auto *cr = to_chord_rest(item);
                if (cr->is_rest() && cr->is_full_measure_rest() && s->tick() == start) {
                    full_rests.push_back(cr);
                } else if (s->tick() >= end || cr->end_tick() > end) {
                    if (!cr->is_rest() || cr->tuplet()) return rejected_edit("the new measure length would truncate music");
                    if (EditRests::has_authored_attachments(*to_rest(cr)))
                        return rejected_edit("the new measure length would truncate a rest with authored attachments");
                    if (s->tick() < end) {
                        const auto kept = ((end - s->tick()) * cr->staff()->time_stretch(s->tick())).reduced();
                        const auto shortest = TDuration(DurationType::V_1024TH).fraction();
                        if (shortest.denominator() % kept.denominator() != 0) return rejected_edit("the shortened rest cannot be notated");
                    }
                    if (seen.insert(cr).second) {
                        for (auto *link : cr->link_list()) seen.insert(link);
                        trailing_rests.push_back(cr);
                    }
                }
            }
        }
    }
    for (auto *cr : trailing_rests) {
        if (cr->tick() >= end)
            cr->score()->remove_element_linked(cr);
        else
            cr->score()->change_c_rlen(cr, (end - cr->tick()) * cr->staff()->time_stretch(cr->tick()), false);
    }
    const auto delta = end - old_end;
    const auto change_at = loia::min(end, old_end);
    if (!delta.is_zero()) measure.master_score()->insert_time_linked(change_at, delta);
    for (auto *bar : measures) {
        bar->change_property(Pid::TIMESIG_ACTUAL, length);
        if (pickup) bar->change_property(Pid::EXCLUDE_FROM_NUMBERING, true);
    }
    for (auto *cr : full_rests) cr->change_property(Pid::DURATION, cr->measure()->stretched_len(cr->staff()));
    for (auto *bar : measures) {
        auto *score = bar->score();
        score->update_ticks_and_time_sig_map(false);
        if (!delta.is_zero()) mutate_insert_time(*score, change_at, delta);
    }
    for (const auto &[bar, track, duration] : extensions) {
        // set_rest propagates to linked staves. Fill independent tracks only once.
        if (!bar->find_chord_rest(old_end, track)) bar->score()->set_rest(old_end, track, duration, false, nullptr, false);
    }
    return {};
}

} // namespace engrave::score
