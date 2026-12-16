module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::api {
namespace {

using engrave::score::ChordRest;
using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::Note;
using engrave::score::Pid;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::SegmentType;
using engrave::score::Spanner;
using engrave::score::Tie;
using engrave::score::Tuplet;
using engrave::score::TupletBracketType;
using engrave::score::TupletNumberType;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

loia::Unexpected<Error> rejected(loia::String message, Reason reason = Reason::NONE) {
    return loia::Unexpected(Error{.code = ErrorCode::EDIT_REJECTED, .message = loia::move(message), .reason = reason});
}

Result<engrave::score::Measure *> measure_endpoint(EditContext &context, const Target &target) {
    auto object = context.object(target);
    if (!object) return loia::Unexpected(object.error());
    if (!(*object)->is_measure()) return invalid(loia::format("{}: a measure is required", target.field));
    return engrave::score::to_measure(*object);
}

Result<Note *> gliss_endpoint(EditContext &context, const Target &target) {
    const ElementAt note{.note_index = target.note};
    if (target.is_position()) {
        auto cr = context.chord_rest_at(target);
        if (!cr) return loia::Unexpected(cr.error());
        if (!(*cr)->is_chord()) return rejected("a glissando requires two notes");
        return selected_note(*engrave::score::to_chord(*cr), note);
    }
    auto found = context.object(target);
    if (!found) return loia::Unexpected(found.error());
    if ((*found)->is_note()) return engrave::score::to_note(*found);
    if ((*found)->is_chord()) return selected_note(*engrave::score::to_chord(*found), note);
    return rejected("a glissando requires two notes");
}

Result<SegmentTrack> line_endpoint(EditContext &context, const Target &target) {
    if (target.is_position()) return context.segment_track(target);
    const auto rest = context.chord_rest_at(target);
    if (!rest) return loia::Unexpected(rest.error());
    auto *segment = (*rest)->segment();
    if (!segment) return invalid(loia::format("{}: the chord or rest must occupy a segment", target.field));
    return SegmentTrack{segment, (*rest)->track()};
}

bool segment_line(ElementType type) {
    switch (type) {
        case ElementType::OTTAVA:
        case ElementType::TEXTLINE:
        case ElementType::TRILL:
        case ElementType::LET_RING:
        case ElementType::GRADUAL_TEMPO_CHANGE:
        case ElementType::VIBRATO:
        case ElementType::PALM_MUTE:
        case ElementType::WHAMMY_BAR:
        case ElementType::RASGUEADO:
        case ElementType::HARMONIC_MARK:
        case ElementType::PICK_SCRAPE:
        case ElementType::PEDAL:
        case ElementType::HAIRPIN:
        case ElementType::PARTIAL_LYRICSLINE: return true;
        default: return false;
    }
}

void set_line_properties(Spanner &spanner, const loia::Vec<Setting> &props) {
    change_settings(spanner, props);
    if (!spanner.is_trill()) return;
    // TRILL_TYPE is a local property. Its native setter materializes the
    // ornament owned by each line, independently of the chord's articulations.
    for (auto *link : spanner.link_list()) {
        if (link == &spanner || !link->is_trill()) continue;
        for (const auto &setting : props)
            if (setting.pid == Pid::TRILL_TYPE) link->change_property(setting.pid, setting.value);
    }
}

void add_at_ticks(Spanner *spanner, engrave::score::track_idx_t track, const engrave::score::Fraction &start,
                  const engrave::score::Fraction &end) {
    spanner->set_track(track);
    spanner->set_track2(track);
    spanner->set_tick(start);
    spanner->set_tick2(end);
    spanner->score()->add_element_linked(spanner, true);
}

} // namespace

Result<Step> prepare(EditContext &context, const AddSpanner &op) {
    const bool glissando = engrave::score::TConv::from_xml(op.type, ElementType::INVALID) == ElementType::GLISSANDO;
    const auto selector = [&](const Ref &ref) {
        return glissando && loia::holds_alternative<ElementAt>(ref) ? Selector::NOTE : Selector::POSITION;
    };
    auto start = context.target(op.start, "start", selector(op.start));
    if (!start) return loia::Unexpected(start.error());
    auto end = context.target(op.end, "end", selector(op.end));
    if (!end) return loia::Unexpected(end.error());
    return prepare_spanner(context, op.type, loia::move(*start), loia::move(*end), op.props, false);
}

Result<Step> prepare(EditContext &context, const AddSpannerToBarEnd &op) {
    auto start = context.target(op.start, "start", Selector::POSITION);
    if (!start) return loia::Unexpected(start.error());
    auto end = context.target(op.end.measure, "end", Selector::MEASURE);
    if (!end) return loia::Unexpected(end.error());
    return prepare_spanner(context, op.type, loia::move(*start), loia::move(*end), op.props, true);
}

Result<Step> prepare_spanner(EditContext &, loia::StrView type_name, Target start, Target end, const Props &op_props, bool to_bar_end) {
    const ElementType type = engrave::score::TConv::from_xml(type_name, ElementType::INVALID);
    if (to_bar_end) {
        if (end.object && !end.object->is_measure()) return invalid("end: a measure is required");
        if (!segment_line(type)) return invalid(loia::format("'{}' is not an addable segment spanner type", type_name));
    } else if (type != ElementType::SLUR && type != ElementType::GLISSANDO && !segment_line(type)) {
        return invalid(loia::format("'{}' is not an addable spanner type", type_name));
    }
    auto props = settings(op_props, engrave::score::TConv::to_xml(type));
    if (!props) return loia::Unexpected(props.error());
    return [start = loia::move(start), end = loia::move(end), type, to_bar_end,
            props = loia::move(*props)](EditContext &context) -> Result<void> {
        if (context.journal() && type != ElementType::SLUR && type != ElementType::HAIRPIN && type != ElementType::OTTAVA &&
            type != ElementType::TEXTLINE && type != ElementType::PEDAL)
            return context.require_checkpoint();
        if (auto *journal = context.journal()) journal->created_types[context.op()] = type;
        auto line = [&](const SegmentTrack &first, const engrave::score::Fraction &to) -> Result<void> {
            auto *score = first.segment->score();
            auto from = first.segment->tick();
            return context.publish([score, type, track = first.track, from, to, &props](EditContext &ctx) {
                // These registered line factories always construct a segment line.
                auto *spanner = engrave::score::to_spanner(engrave::score::Factory::create_item(type, score->dummy()));
                add_at_ticks(spanner, track, from, to);
                set_line_properties(*spanner, props);
                ctx.created(spanner);
            });
        };
        Spanner *spanner = nullptr;
        if (to_bar_end) {
            auto first = line_endpoint(context, start);
            if (!first) return loia::Unexpected(first.error());
            auto measure = measure_endpoint(context, end);
            if (!measure) return loia::Unexpected(measure.error());
            Score *score = first->segment->score();
            if ((*measure)->score() != score) return invalid("a spanner starts and ends in one score");
            const auto from = first->segment->tick();
            const auto to = (*measure)->end_tick();
            if (to <= from) return invalid("end: the barline must follow the start of the spanner");

            if (context.journal()) return line(*first, to);
            engrave::score::OwnedPtr<EngravingItem> item(engrave::score::Factory::create_item(type, score->dummy()));
            if (!item || !item->is_spanner() || engrave::score::to_spanner(item.get())->anchor() != Spanner::Anchor::SEGMENT) {
                return invalid("a bar-end spanner must be anchored to segments");
            }
            spanner = engrave::score::to_spanner(item.release());
            add_at_ticks(spanner, first->track, from, to);
        } else if (type == ElementType::GLISSANDO) {
            auto first = gliss_endpoint(context, start);
            if (!first) return loia::Unexpected(first.error());
            auto last = gliss_endpoint(context, end);
            if (!last) return loia::Unexpected(last.error());
            if ((*first)->score() != (*last)->score() || (*first)->tick() >= (*last)->tick())
                return rejected("glissando notes must occur in order in one score");
            auto *line = engrave::score::Factory::create_glissando(*first);
            line->set_note_span(*first, *last);
            // Glissando type is local once attached. Initialize it before copying
            // to the linked notes, then apply the remaining overrides normally.
            for (const auto &setting : props)
                if (setting.pid == Pid::GLISS_TYPE) set_setting(*line, setting);
            (*first)->score()->add_element_linked(line);
            spanner = line;
        } else if (type == ElementType::SLUR) {
            auto first = context.chord_rest_at(start);
            if (!first) return loia::Unexpected(first.error());
            auto last = context.chord_rest_at(end);
            if (!last) return loia::Unexpected(last.error());
            Score *score = (*first)->score();
            if ((*last)->score() != score) return invalid("a spanner starts and ends in one score");
            if ((*last)->is_before(*first)) return rejected("end: the slur end precedes the start");
            return context.publish([score, start_cr = *first, end_cr = *last, &props](EditContext &ctx) {
                auto *added = score->add_slur(start_cr, end_cr, nullptr);
                set_line_properties(*added, props);
                ctx.created(added);
            });
        } else {
            auto first = line_endpoint(context, start);
            if (!first) return loia::Unexpected(first.error());
            auto last = line_endpoint(context, end);
            if (!last) return loia::Unexpected(last.error());
            Score *score = first->segment->score();
            if (last->segment->score() != score) return invalid("a spanner starts and ends in one score");
            const auto from = first->segment->tick();
            const auto to = last->segment->tick();
            if (to <= from) return rejected("end: the end onset must follow the start");
            if (context.journal()) return line(*first, to);
            engrave::score::OwnedPtr<EngravingItem> created(engrave::score::Factory::create_item(type, score->dummy()));
            if (!created || !created->is_spanner() || engrave::score::to_spanner(created.get())->anchor() != Spanner::Anchor::SEGMENT)
                return invalid("the spanner must be anchored to segments");
            spanner = engrave::score::to_spanner(created.release());
            // The end operand supplies only a tick. Linked copies use the track delta in their own score.
            add_at_ticks(spanner, first->track, from, to);
        }
        set_line_properties(*spanner, props);
        context.created(spanner);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const AddVolta &op) {
    auto first = context.target(op.first_measure, "first_measure", Selector::MEASURE);
    if (!first) return loia::Unexpected(first.error());
    auto last = context.target(op.last_measure, "last_measure", Selector::MEASURE);
    if (!last) return loia::Unexpected(last.error());
    if ((first->object && !first->object->is_measure()) || (last->object && !last->object->is_measure()))
        return invalid("a volta spans measures");
    auto endings = op.endings;
    loia::sort(endings.begin(), endings.end());
    bool has_duplicate = false;
    for (loia::usize i = 1; i < endings.size(); ++i) {
        if (endings[i - 1] == endings[i]) {
            has_duplicate = true;
            break;
        }
    }
    if (endings.empty() || endings.front() < 1 || has_duplicate) return invalid("volta endings must be distinct positive pass numbers");
    loia::String text;
    for (int ending : endings) {
        if (!text.empty()) text += ", ";
        loia::format_to(text, "{}.", ending);
    }
    return [first = *first, last = *last, endings = loia::move(endings), text = loia::move(text),
            closed = op.closed](EditContext &context) -> Result<void> {
        auto start = measure_endpoint(context, first);
        if (!start) return loia::Unexpected(start.error());
        auto end = measure_endpoint(context, last);
        if (!end) return loia::Unexpected(end.error());
        Score *score = (*start)->score();
        if ((*end)->score() != score) return invalid("a volta begins and ends in one score");
        if ((*end)->tick() < (*start)->tick()) return invalid("the last measure precedes the first");
        // Playback closes a volta at either repeat barline within its span.
        for (auto *measure = *start;; measure = measure->next_measure()) {
            if ((measure != *start && measure->repeat_start()) || (measure != *end && measure->repeat_end()))
                return invalid("a volta cannot cross a repeat barline");
            if (measure == *end) break;
        }
        auto *volta = engrave::score::Factory::create_volta(score->dummy());
        volta->set_endings(endings);
        volta->set_text(engrave::base::text_ops::from_utf8(text));
        volta->set_volta_type(closed ? engrave::score::Volta::Type::CLOSED : engrave::score::Volta::Type::OPEN);
        add_at_ticks(volta, 0, (*start)->tick(), (*end)->end_tick());
        score->invalidate_repeat_list();
        context.created(volta);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const AddTie &op) {
    auto target = context.target(op.note, "note", Selector::NOTE);
    if (!target) return loia::Unexpected(target.error());
    loia::Optional<Target> end_target;
    if (op.end_note) {
        auto end = context.target(*op.end_note, "end_note", Selector::NOTE);
        if (!end) return loia::Unexpected(end.error());
        end_target = *end;
    }
    return [target = *target, end_target](EditContext &context) -> Result<void> {
        auto object = context.object(target);
        if (!object) return loia::Unexpected(object.error());
        if (!(*object)->is_note()) return invalid(loia::format("{} is not a note", (*object)->type_name()));
        Note *note = engrave::score::to_note(*object);
        Note *end = nullptr;
        if (end_target) {
            auto destination = context.object(*end_target);
            if (!destination) return loia::Unexpected(destination.error());
            if (!(*destination)->is_note()) return invalid("the tie destination must be a note");
            end = engrave::score::to_note(*destination);
            const auto matches = [note](const Note *other) {
                return other && other->score() == note->score() && other->track() == note->track() && other->pitch() == note->pitch() &&
                       other->chord() && !other->chord()->is_grace();
            };
            if (!matches(end) || !note->chord() || note->chord()->is_grace())
                return rejected("the tie requires principal notes of the same pitch and track");
            // Rhythmic entry may have written a held event in several tied pieces.
            while (note->tie_for() && note->chord()->end_tick() < end->tick()) {
                auto *continuation = note->tie_for()->end_note();
                if (!matches(continuation) || continuation->tick() != note->chord()->end_tick()) break;
                note = continuation;
            }
            if (note->tick() >= end->tick() || note->chord()->end_tick() != end->tick())
                return rejected("the tie destination must be contiguous with the source");
        }
        if (note->tie_for()) return rejected("the note already has a tie");
        Score *score = note->score();
        score->master_score()->update_repeat_list(false);
        if (!end_target) end = engrave::score::search_tie_note(note);
        if (!end) return rejected("no note of the same pitch follows this one");
        if (end->tie_back()) return rejected("the note to tie to already has a tie");

        // What EditTie's createAndAddTie makes of a tie to a note that is free: the
        // engine sets both notes' tie pointers when Score::addElement adds the tie.
        Tie *tie = engrave::score::Factory::create_tie(note);
        tie->set_start_note(note);
        tie->set_track(note->track());
        tie->set_tick(note->chord()->segment()->tick());
        tie->set_end_note(end);
        tie->set_ticks(end->chord()->segment()->tick() - note->chord()->segment()->tick());
        score->add_element_linked(tie);
        tie->add_ties_to_jump_points();
        context.created(tie);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const AddTuplet &op) {
    if (op.actual <= 0 || op.normal <= 0) return invalid(loia::format("{}:{} is not a tuplet ratio", op.actual, op.normal));
    auto first = context.target(op.first, "first", Selector::CHORD_REST);
    if (!first) return loia::Unexpected(first.error());
    auto last = context.target(op.last, "last", Selector::CHORD_REST);
    if (!last) return loia::Unexpected(last.error());
    return [first = *first, last = *last, actual = op.actual, normal = op.normal](EditContext &context) -> Result<void> {
        auto first_rest = context.chord_rest_at(first);
        if (!first_rest) return loia::Unexpected(first_rest.error());
        auto last_rest = context.chord_rest_at(last);
        if (!last_rest) return loia::Unexpected(last_rest.error());
        Score *score = (*first_rest)->score();
        const engrave::score::track_idx_t track = (*first_rest)->track();
        if ((*last_rest)->score() != score || (*last_rest)->track() != track) {
            return invalid("a tuplet covers the chords and rests of one voice");
        }
        const engrave::score::Fraction from = (*first_rest)->tick();
        const engrave::score::Fraction to = (*last_rest)->tick();
        if (to < from) return invalid("the range ends before it starts");

        // The ticks are collected first: making a tuplet replaces the chord rest it
        // starts with, and its rests are not to be tupleted again.
        loia::Vec<engrave::score::Fraction> ticks;
        for (Segment *segment = (*first_rest)->segment(); segment && segment->tick() <= to;
             segment = segment->next1(SegmentType::CHORD_REST)) {
            const EngravingItem *element = segment->element(track);
            if (element && element->is_chord_rest()) ticks.push_back(segment->tick());
        }
        if (ticks.empty()) return invalid("there is no chord or rest to divide");

        // The tuplet is what the score's style makes of one; Score::addTuplet keeps
        // the number and bracket it is given, and marks them styled when they are the
        // style's.
        const engrave::score::Fraction ratio(actual, normal);
        const TupletNumberType number_type = static_cast<TupletNumberType>(score->style().style_i(engrave::score::Sid::TUPLET_NUMBER_TYPE));
        const TupletBracketType bracket_type =
            static_cast<TupletBracketType>(score->style().style_i(engrave::score::Sid::TUPLET_BRACKET_TYPE));
        for (const engrave::score::Fraction &tick : ticks) {
            ChordRest *rest = score->find_cr(tick, track);
            if (!rest) return rejected("the selected chord or rest no longer exists");
            // Score::addTuplet's own ratio check: the base length is the chord rest's
            // reduced duration divided by the normal count.
            const engrave::score::Fraction base = rest->ticks().reduced() * engrave::score::Fraction(1, normal);
            if ((rest->duration_type() < engrave::score::TDuration(engrave::score::DurationType::V_512TH) &&
                 rest->duration_type() != engrave::score::TDuration(engrave::score::DurationType::V_MEASURE)) ||
                !engrave::score::TDuration::is_valid(base) || !score->can_add_tuplet(rest, ratio, engrave::score::TDuration(base))) {
                return rejected(loia::format("a {}:{} tuplet does not fit the selected {}", actual, normal, rest->type_name()),
                                Reason::TUPLET_BOUNDARY);
            }
        }
        for (const engrave::score::Fraction &tick : ticks) {
            ChordRest *rest = score->find_cr(tick, track);
            if (!rest) return rejected("a checked tuplet target disappeared");
            Tuplet *tuplet = score->add_tuplet(rest, ratio, number_type, bracket_type);
            if (!tuplet) return rejected("the engine did not make the tuplet");
            context.created(tuplet);
        }
        return {};
    };
}

} // namespace engrave::api
