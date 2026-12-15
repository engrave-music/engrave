module engrave.internal;

import loia;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.editing;

namespace engrave::api {
namespace {

using engrave::score::Clef;
using engrave::score::ClefType;
using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::Key;
using engrave::score::KeySigEvent;
using engrave::score::LayoutBreakType;
using engrave::score::Measure;
using engrave::score::MeasureBase;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::SegmentType;
using engrave::score::Staff;
using engrave::score::TConv;
using engrave::score::TimeSig;
using engrave::score::TimeSigType;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

loia::Unexpected<Error> refused(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

loia::usize pushed(EditContext &context) { return context.master().cmd_state().mutation_count; }

// A token of one of the engine's xml tables, and nothing else: an unknown token and
// the fallback's own token are refused, so a typo is never a silent default.
template <typename T>
loia::Optional<T> token(loia::StrView text, T fallback) {
    const T value = TConv::from_xml(text, fallback);
    if (TConv::to_xml(value) != text) return loia::nullopt;
    return value;
}

Result<Measure *> measure_of(const EditContext &context, const Target &target) {
    auto object = context.object(target);
    if (!object) return loia::Unexpected(object.error());
    if (!(*object)->is_measure()) return invalid(loia::format("a {} is not a measure", (*object)->type_name()));
    return engrave::score::to_measure(*object);
}

// The clef a staff shows at a tick: the last clef at or before it, in this score.
Clef *clef_in_effect(Score *score, const engrave::score::Fraction &tick, engrave::score::track_idx_t track) {
    for (Measure *measure = score->tick2measure(tick); measure; measure = measure->prev_measure()) {
        for (Segment *segment = measure->last(); segment; segment = segment->prev()) {
            if (!(segment->segment_type() & (SegmentType::CLEF | SegmentType::HEADER_CLEF))) continue;
            if (segment->tick() > tick) continue;
            EngravingItem *item = segment->element(track);
            if (item && item->is_clef()) return engrave::score::to_clef(item);
        }
    }
    return nullptr;
}

} // namespace

Result<Step> prepare(EditContext &context, const InsertMeasures &op) {
    loia::Optional<Target> before;
    if (op.before) {
        auto target = context.target(*op.before, "before", Selector::MEASURE);
        if (!target) return loia::Unexpected(target.error());
        if (target->object && !target->object->is_measure_base())
            return invalid(loia::format("a {} is not a measure or a frame", target->object->type_name()));
        if (target->object && target->object->score() != &context.master())
            return invalid("before: the measure or frame must belong to the master score");
        before = *target;
    }
    if (op.count < 1) return invalid("inserting needs at least one measure");
    const auto kind = token<ElementType>(op.kind, ElementType::INVALID);
    if (!kind) return invalid(loia::format("'{}' is not a measure or a frame type", op.kind));
    if (*kind != ElementType::MEASURE && *kind != ElementType::VBOX && *kind != ElementType::HBOX && *kind != ElementType::TBOX &&
        *kind != ElementType::FBOX) {
        return invalid(loia::format("'{}' is not a measure or a frame type", op.kind));
    }
    return [before, count = op.count, kind = *kind, name = op.kind](EditContext &context) -> Result<void> {
        MeasureBase *at = nullptr;
        if (before) {
            auto object = context.object(*before);
            if (!object) return loia::Unexpected(object.error());
            if (!(*object)->is_measure_base()) {
                return invalid(loia::format("a {} is not a measure or a frame", (*object)->type_name()));
            }
            if ((*object)->score() != &context.master()) return invalid("before: the measure or frame must belong to the master score");
            at = engrave::score::to_measure_base(*object);
        }
        // The master inserts a measure into every score of the document; a frame goes
        // into the master only, which is what the editor does.
        Score *score = &context.master();
        if (at && at->is_measure()) {
            auto *measure = engrave::score::to_measure(at);
            if (measure->is_mm_rest()) measure = measure->mm_rest_first();
            for (loia::usize staff = 0; staff < score->nstaves(); ++staff)
                if (measure->is_measure_repeat_group_with_prev_m(staff)) return refused("a measure repeat group cannot be split");
        }
        Score::InsertMeasureOptions options;
        for (int i = 0; i < count; ++i) {
            MeasureBase *made =
                kind == ElementType::MEASURE ? score->insert_measure(kind, at, options) : score->insert_box(kind, at, options);
            if (!made) return refused(loia::format("the engine did not insert a {}", name));
            context.created(made);
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const RemoveMeasures &op) {
    auto first = context.target(op.first, "first", Selector::MEASURE);
    if (!first) return loia::Unexpected(first.error());
    auto last = context.target(op.last, "last", Selector::MEASURE);
    if (!last) return loia::Unexpected(last.error());
    if (first->object && !first->object->is_measure()) return invalid(loia::format("a {} is not a measure", first->object->type_name()));
    if (last->object && !last->object->is_measure()) return invalid(loia::format("a {} is not a measure", last->object->type_name()));
    if (first->object && first->object->score() != &context.master()) return invalid("first: the measure must belong to the master score");
    if (last->object && last->object->score() != &context.master()) return invalid("last: the measure must belong to the master score");
    if (first->object && last->object) {
        auto *start = engrave::score::to_measure(first->object);
        auto *end = engrave::score::to_measure(last->object);
        if (end->tick() < start->tick()) return invalid("the range ends before it starts");
    }
    return [first = *first, last = *last](EditContext &context) -> Result<void> {
        auto start = measure_of(context, first);
        if (!start) return loia::Unexpected(start.error());
        auto end = measure_of(context, last);
        if (!end) return loia::Unexpected(end.error());
        if ((*start)->score() != &context.master()) return invalid("first: the measure must belong to the master score");
        if ((*end)->score() != &context.master()) return invalid("last: the measure must belong to the master score");
        if ((*end)->tick() < (*start)->tick()) return invalid("the range ends before it starts");
        // The engine's own deletion: it removes the range from every score, keeps what
        // slurs and ties need, and restores the time signature that follows.
        context.master().delete_measures(*start, *end);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetRepeatBarlines &op) {
    auto target = context.target(op.measure, "measure", Selector::MEASURE);
    if (!target) return loia::Unexpected(target.error());
    if (target->object && !target->object->is_measure()) return invalid("repeat barlines belong to a measure");
    if (op.count && *op.count < 2) return invalid("a repeat must have at least two passes");
    return [target = *target, start = op.start, end = op.end, count = op.count](EditContext &context) -> Result<void> {
        auto measure = measure_of(context, target);
        if (!measure) return loia::Unexpected(measure.error());
        for (Score *score : (*measure)->score()->score_list()) {
            Measure *linked = score->tick2measure((*measure)->tick());
            if (!linked || linked->tick() != (*measure)->tick()) return refused("the linked measure could not be found");
            for (auto staff = engrave::score::staff_idx_t{0}; staff < score->nstaves(); ++staff) {
                if ((start.value_or(false) && linked->is_measure_repeat_group_with_prev_m(staff)) ||
                    (end.value_or(false) && linked->is_measure_repeat_group_with_next_m(staff))) {
                    return refused("a repeat barline cannot split a measure repeat group");
                }
            }
            if (start.has_value()) linked->change_property(engrave::score::Pid::REPEAT_START, *start);
            if (end.has_value()) linked->change_property(engrave::score::Pid::REPEAT_END, *end);
            if (count) linked->change_property(engrave::score::Pid::REPEAT_COUNT, *count);
            if (end.has_value()) score->update_play_count_text(linked);
        }
        return {};
    };
}

Result<void> resize_measure(Measure &measure, engrave::score::Fraction length, bool pickup) {
    using engrave::score::Pid;
    if (length.numerator64() <= 0 || length.denominator64() <= 0) return invalid("the measure length must be a positive fraction");
    const auto start = measure.tick();
    const auto end = start + length;
    const auto old_end = measure.end_tick();
    loia::Vec<Measure *> measures;
    loia::Vec<engrave::score::ChordRest *> full_rests;
    loia::Vec<engrave::score::ChordRest *> trailing_rests;

    struct Extension {
        Measure *bar;
        engrave::score::track_idx_t track;
        engrave::score::Fraction duration;
    };

    loia::Vec<Extension> extensions;
    loia::HashSet<const engrave::score::EngravingObject *> seen;

    // Check every voice in every score before touching a linked object. Excerpts can
    // contain independent music, and changing a bar moves all later tick lookups.
    for (Score *score : measure.score()->score_list()) {
        auto *bar = score->tick2measure(start);
        if (!bar || bar->tick() != start || bar->end_tick() != old_end) return refused("the linked measure could not be matched");
        measures.push_back(bar);
        if (end > old_end) {
            for (loia::usize i = 0; i < score->nstaves(); ++i) {
                const auto track = engrave::score::staff2track(i);
                const auto *first = bar->find_chord_rest(start, track);
                if (first && first->is_rest() && first->is_full_measure_rest()) continue;
                const auto duration = ((end - old_end) * score->staff(i)->time_stretch(start)).reduced();
                const auto shortest = engrave::score::TDuration(engrave::score::DurationType::V_1024TH).fraction();
                if (shortest.denominator() % duration.denominator() != 0) return refused("the extension cannot be notated");
                extensions.push_back({bar, track, duration});
            }
        }
        for (auto *s = bar->first(); s; s = s->next()) {
            const bool truncated = end < old_end && s->tick() >= end;
            if (truncated) {
                for (auto *annotation : s->annotations())
                    if (!annotation->generated()) return refused("the new measure length would truncate an annotation");
            }
            for (auto *item : s->elist()) {
                if (!item) continue;
                if (!item->is_chord_rest()) {
                    // End barlines follow the measure boundary in Measure::move_ticks_impl.
                    if (truncated && !item->generated() && !(s->is_end_bar_line_type() && s->tick() == old_end))
                        return refused("the new measure length would truncate an authored element");
                    continue;
                }
                auto *cr = engrave::score::to_chord_rest(item);
                if (cr->is_rest() && cr->is_full_measure_rest() && s->tick() == start) {
                    full_rests.push_back(cr);
                } else if (s->tick() >= end || cr->end_tick() > end) {
                    if (!cr->is_rest() || cr->tuplet()) return refused("the new measure length would truncate music");
                    if (has_authored_attachments(*engrave::score::to_rest(cr)))
                        return refused("the new measure length would truncate a rest with authored attachments");
                    if (s->tick() < end) {
                        const auto kept = ((end - s->tick()) * cr->staff()->time_stretch(s->tick())).reduced();
                        const auto shortest = engrave::score::TDuration(engrave::score::DurationType::V_1024TH).fraction();
                        if (shortest.denominator() % kept.denominator() != 0) return refused("the shortened rest cannot be notated");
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
        score->update_ticks_and_time_sig_map();
        if (!delta.is_zero()) engrave::score::mutate_insert_time(*score, change_at, delta);
    }
    for (const auto &[bar, track, duration] : extensions) {
        // set_rest propagates to linked staves. Fill independent tracks only once.
        if (!bar->find_chord_rest(old_end, track)) bar->score()->set_rest(old_end, track, duration, false, nullptr, false);
    }
    return {};
}

Result<Step> prepare(EditContext &context, const SetPickup &op) {
    const auto length = to_reduced_engine_fraction(op.duration);
    if (!length || op.duration.num <= 0) return invalid("the pickup duration must be a positive fraction");
    auto target = context.target(op.measure, "measure", Selector::MEASURE);
    if (!target) return loia::Unexpected(target.error());
    if (target->object && target->object->score() != &context.master())
        return invalid("changing the measure length requires the master score");
    return [target = *target, length = *length](EditContext &context) -> Result<void> {
        auto bar = measure_of(context, target);
        if (!bar) return loia::Unexpected(bar.error());
        if ((*bar)->score() != &context.master()) return invalid("changing the measure length requires the master score");
        return resize_measure(**bar, length, true);
    };
}

Result<Step> prepare(EditContext &context, const SetTimeSig &op) {
    auto measure = context.target(op.measure, "measure", Selector::MEASURE);
    if (!measure) return loia::Unexpected(measure.error());
    if (measure->object && !measure->object->is_measure()) return invalid("measure: a time signature belongs to a measure");
    if (op.sig.num <= 0 || op.sig.den <= 0) return invalid("a time signature is a positive fraction");
    if (op.sig.num > loia::max_value<loia::i32>() || op.sig.den > loia::max_value<loia::i32>())
        return invalid("the time signature does not fit in an int");
    const engrave::score::Fraction sig(int(op.sig.num), int(op.sig.den));
    return [measure = *measure, sig](EditContext &context) -> Result<void> {
        auto target = measure_of(context, measure);
        if (!target) return loia::Unexpected(target.error());
        Score *score = (*target)->score();
        // The engine's own measure rewrite: takes a temporary signature, applies it to
        // every score and staff, and rewrites the measures up to the next signature.
        TimeSig *temp = engrave::score::Factory::create_time_sig(score->dummy());
        temp->set_sig(sig, TimeSigType::NORMAL);
        const loia::usize before = pushed(context);
        engrave::score::EditTimeSig::add_time_sig(score, *target, 0, temp, false);
        if (context.master().cmd_state().error != engrave::score::MsError::MS_NO_ERROR) return {};
        if (pushed(context) <= before) return refused("the engine kept the existing time signature");
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetKeySig &op) {
    auto measure = context.target(op.measure, "measure", Selector::MEASURE);
    if (!measure) return loia::Unexpected(measure.error());
    if (measure->object && !measure->object->is_measure()) return invalid("measure: a key signature belongs to a measure");
    loia::Optional<Target> staff;
    if (op.staff) {
        auto target = context.target(*op.staff, "staff", Selector::STAFF);
        if (!target) return loia::Unexpected(target.error());
        if (target->object && !target->object->is_staff()) return invalid("staff: a staff is required");
        staff = *target;
    }
    if (op.key < int(Key::MIN) || op.key > int(Key::MAX)) {
        return invalid(loia::format("a key signature has {} to {} accidentals", int(Key::MIN), int(Key::MAX)));
    }
    KeySigEvent event;
    event.set_concert_key(static_cast<Key>(op.key));
    return [measure = *measure, staff, event](EditContext &context) -> Result<void> {
        auto target = measure_of(context, measure);
        if (!target) return loia::Unexpected(target.error());
        Score *score = (*target)->score();
        if (staff) {
            auto object = context.object(*staff);
            if (!object) return loia::Unexpected(object.error());
            if (!(*object)->is_staff()) return invalid(loia::format("a {} is not a staff", (*object)->type_name()));
            Staff *one = engrave::score::to_staff(*object);
            if (one->score() != score) return invalid("the staff is not in the measure's score");
            engrave::score::EditKeySig::change_key_sig(score, one, (*target)->tick(), event);
        } else {
            for (Staff *each : score->staves()) engrave::score::EditKeySig::change_key_sig(score, each, (*target)->tick(), event);
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const InsertClef &op) {
    auto target = context.position_target(op.at, false);
    if (!target) return loia::Unexpected(target.error());
    return prepare_clef(context, *target, op.clef, {});
}

Result<Step> prepare_clef(EditContext &, Target target, loia::String name, const Props &props) {
    auto checked = settings(props, "Clef");
    if (!checked) return loia::Unexpected(checked.error());
    auto value = from_value(engrave::score::PType::CLEF_TYPE, Enum{name});
    if (!value) return loia::Unexpected(value.error());
    const ClefType clef = value->value<ClefType>();
    return [target = loia::move(target), clef, props = loia::move(*checked)](EditContext &context) -> Result<void> {
        auto resolve = [&]() -> Result<SegmentTrack> {
            if (target.is_position()) return context.segment_track(target);
            auto cr = context.chord_rest_at(target);
            if (!cr) return loia::Unexpected(cr.error());
            return SegmentTrack{(*cr)->segment(), (*cr)->track()};
        };
        auto at = resolve();
        if (!at) return loia::Unexpected(at.error());
        Segment *segment = at->segment;
        if (!segment) return invalid("clef anchor has no segment");
        Score *score = segment->score();
        const auto staff = engrave::score::track2staff(at->track);
        const auto voice = engrave::score::track2voice(at->track);
        Staff *staff_of = score->staff(engrave::score::staff_idx_t(staff));
        EngravingItem *before =
            segment->element(engrave::score::staff2track(engrave::score::staff_idx_t(staff), engrave::score::voice_idx_t(voice)));
        if (!before) before = segment;
        const engrave::score::Fraction tick = before->tick();
        Clef *was = clef_in_effect(score, tick, engrave::score::staff2track(engrave::score::staff_idx_t(staff)));
        engrave::score::EditClef::change_clef(score, staff_of, before, clef);
        // A clef that the change put in place of nothing, or of another clef, is what
        // the operation created; a clef that changed in place was already the caller's.
        if (Clef *now = clef_in_effect(score, tick, engrave::score::staff2track(engrave::score::staff_idx_t(staff))); now) {
            change_settings(*now, props);
            if (now != was) context.created(now);
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetLayoutBreak &op) {
    auto measure = context.target(op.measure, "measure", Selector::MEASURE);
    if (!measure) return loia::Unexpected(measure.error());
    if (measure->object && !measure->object->is_measure_base()) return invalid("measure: a layout break belongs to a measure or frame");
    const auto kind = token<LayoutBreakType>(op.kind, LayoutBreakType::LINE);
    if (!kind) return invalid(loia::format("'{}' is not a layout break kind", op.kind));
    return [measure = *measure, kind = *kind, on = op.on](EditContext &context) -> Result<void> {
        auto object = context.object(measure);
        if (!object) return loia::Unexpected(object.error());
        if (!(*object)->is_measure_base()) {
            return invalid(loia::format("a {} is not a measure or a frame", (*object)->type_name()));
        }
        auto *mb = engrave::score::to_measure_base(*object);
        mb->change_break(on, kind);
        return {};
    };
}

} // namespace engrave::api
