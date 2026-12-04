#include <loia/algo.h>
#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/api/handles.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/durationtype.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/interval.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/noteval.h"
#include "engraving/dom/part.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/utils.h"
#include "engraving/editing/editnote.h"
#include "engraving/editing/noteinput.h"
#include "engraving/editing/transpose.h"

namespace engrave::api {
namespace {

using mu::engraving::Chord;
using mu::engraving::ChordRest;
using mu::engraving::DirectionV;
using mu::engraving::EngravingItem;
using mu::engraving::Note;
using mu::engraving::NoteType;
using mu::engraving::NoteVal;
using mu::engraving::Score;
using mu::engraving::Segment;
using mu::engraving::Staff;
using mu::engraving::TDuration;
using mu::engraving::Transpose;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

ChordRest *rhythm_covering(mu::engraving::Measure &measure, const mu::engraving::Fraction &tick, mu::engraving::track_idx_t track) {
    EngravingItem *previous = nullptr;
    for (auto *segment = measure.first(mu::engraving::SegmentType::CHORD_REST); segment && segment->tick() < tick;
         segment = segment->next(mu::engraving::SegmentType::CHORD_REST)) {
        if (auto *item = segment->element(track)) previous = item;
    }
    if (!previous || !previous->is_chord_rest()) return nullptr;
    auto *rhythm = mu::engraving::to_chord_rest(previous);
    return tick < rhythm->end_tick() ? rhythm : nullptr;
}

loia::Optional<mu::engraving::Fraction> split_duration(const mu::engraving::Fraction &length, const mu::engraving::Fraction &unit) {
    const auto offset = to_reduced_engine_fraction({length.numerator64(), length.denominator64()});
    if (!offset) return loia::nullopt;
    const auto local = *offset / unit;
    const auto duration = to_reduced_engine_fraction({local.numerator64(), local.denominator64()});
    // A rest can only be split at multiples of the shortest notated duration.
    const auto shortest = mu::engraving::TDuration(mu::engraving::DurationType::V_1024TH).fraction();
    if (!duration || shortest.denominator() % duration->denominator() != 0) return loia::nullopt;
    return duration;
}

// The element a running operation works on.
Result<EngravingItem *> edited_item(EditContext &context, const Target &target) {
    auto object = context.object(target);
    if (!object) return loia::Unexpected(object.error());
    if (!(*object)->is_engraving_item()) return invalid("this operation works on an element, not on a part or a score");
    return mu::engraving::to_engraving_item(*object);
}

// The concert and the written spelling of a pitch at this note's position: the pitch's
// tpc in the staff's concert key, then transposed into what the staff writes, as
// Note::setTpcFromPitch spells a note that the score enters.
loia::Pair<int, int> spell(const Note &note, int pitch, loia::Optional<int> tpc) {
    const int tpc1 = tpc.value_or(note.tpc1default(pitch));
    mu::engraving::Interval interval = note.staff()->transpose(note.chord()->tick());
    int tpc2 = tpc1;
    if (!interval.is_zero()) {
        interval.flip();
        tpc2 = Transpose::transpose_tpc(tpc1, interval, true);
    }
    return {tpc1, tpc2};
}

// What the engine's pitch change does not do: it sets the pitch of one note and of its
// linked copies, so a tablature note (whose fret and string go with the pitch) and a
// percussion note (whose drum the pitch names) need the engine's own edits for those.
// A tied note changes alone, as it does when the score's own pitch keys move it.
loia::Optional<loia::StrView> unchangeable(const Note &note) {
    const Chord *chord = note.chord();
    const Staff *staff = note.staff();
    if (!chord || !staff) return loia::StrView("it is not in a chord of the score");
    const mu::engraving::Fraction tick = chord->tick();
    if (staff->is_tab_staff(tick)) return loia::StrView("a tablature note changes with its fret and string");
    if (staff->is_drum_staff(tick)) return loia::StrView("a percussion note is chosen from the drum set");
    return loia::nullopt;
}

// The note value a Pitch asks for. Its tpc, when given, is the concert-pitch spelling:
// the engine derives the written one from the staff's transposition.
NoteVal note_value(const Pitch &pitch) {
    NoteVal value(pitch.pitch);
    if (pitch.tpc) value.tpc1 = *pitch.tpc;
    return value;
}

Result<loia::Vec<NoteVal>> note_values(const loia::Vec<Pitch> &pitches) {
    loia::Vec<NoteVal> values;
    values.reserve(pitches.size());
    for (const auto &pitch : pitches) {
        if (!mu::engraving::pitch_is_valid(pitch.pitch)) return invalid(loia::format("{} is not a pitch", pitch.pitch));
        if (pitch.tpc && !mu::engraving::tpc_is_valid(*pitch.tpc))
            return invalid(loia::format("{} is not a tonal pitch class", *pitch.tpc));
        values.push_back(note_value(pitch));
    }
    return values;
}

struct GraceStyle {
    NoteType type;
    int denominator;
};

loia::Optional<GraceStyle> grace_style(GraceKind kind) {
    switch (kind) {
        case GraceKind::Appoggiatura: return GraceStyle{NoteType::APPOGGIATURA, 0};
        case GraceKind::Acciaccatura: return GraceStyle{NoteType::ACCIACCATURA, 0};
        case GraceKind::Grace4: return GraceStyle{NoteType::GRACE4, 4};
        case GraceKind::Grace8After: return GraceStyle{NoteType::GRACE8_AFTER, 8};
        case GraceKind::Grace16: return GraceStyle{NoteType::GRACE16, 16};
        case GraceKind::Grace16After: return GraceStyle{NoteType::GRACE16_AFTER, 16};
        case GraceKind::Grace32: return GraceStyle{NoteType::GRACE32, 32};
        case GraceKind::Grace32After: return GraceStyle{NoteType::GRACE32_AFTER, 32};
    }
    return loia::nullopt;
}

Result<void> validate_chord(const loia::Vec<NoteVal> &values) {
    loia::Vec<int> keys;
    keys.reserve(values.size());
    for (const auto &value : values) keys.push_back(value.pitch);
    loia::sort(keys.begin(), keys.end());
    for (loia::usize i = 1; i < keys.size(); ++i) {
        if (keys[i - 1] == keys[i]) return invalid("the pitches or drum keys of one chord must differ");
    }
    return {};
}

Result<Step> prepare_entry(Target target, Fraction length, loia::Vec<NoteVal> values, bool percussion) {
    const auto duration = to_reduced_engine_fraction(length);
    if (!duration || length.num <= 0) return invalid("the duration must be a positive fraction of a whole note");
    if (auto valid = validate_chord(values); !valid) return loia::Unexpected(valid.error());

    return [target = loia::move(target), duration = *duration, values = loia::move(values),
            percussion](EditContext &context) -> Result<void> {
        const auto location = context.position(target);
        if (!location) return loia::Unexpected(location.error());
        const auto &at = location->address;
        const auto tick = *to_reduced_engine_fraction(at.tick);
        auto *measure = location->measure;
        Score *score = measure->score();
        const bool relative = loia::holds_alternative<RelativePosition>(target.ref);
        const auto found = context.segment(*location, target, true);
        if (!found) return loia::Unexpected(found.error());
        Segment *start = *found;
        const auto track = mu::engraving::staff2track(at.staff, at.voice);
        const Staff *staff = score->staff(at.staff);

        const mu::engraving::Drumset *kit = nullptr;
        if (percussion) {
            if (staff->is_drum_staff(tick)) kit = staff->origin_part(tick)->instrument(tick)->drumset();
            if (!kit) return invalid("EnterDrums requires a percussion staff with a drumset");
            for (const auto &value : values) {
                if (!kit->is_valid(value.pitch)) return invalid(loia::format("key {} is absent from the staff's drumset", value.pitch));
            }
        } else if (staff->is_tab_staff(tick) || staff->is_drum_staff(tick)) {
            return invalid("EnterNotes requires a pitched staff");
        }

        const bool interior = measure->tick() < tick && tick < measure->end_tick();
        auto *covered = interior && (!start || !start->element(track)) ? rhythm_covering(*measure, tick, track) : nullptr;
        if (covered && !covered->is_rest()) return invalid("the entry position falls inside a sounding event");
        auto *covering = covered ? mu::engraving::to_rest(covered) : nullptr;
        const bool open_voice = interior && at.voice != 0 && !measure->has_voice(track);
        if (!start && !covering && !open_voice) {
            auto error = missing_segment(at);
            error.message = "at: " + error.message;
            if (relative) error.code = ErrorCode::EDIT_REJECTED;
            return loia::Unexpected(loia::move(error));
        }
        auto *tuplet = covering ? covering->tuplet() : nullptr;
        if (const auto *item = start ? start->element(track) : nullptr; item && item->is_chord_rest())
            tuplet = mu::engraving::to_chord_rest(item)->tuplet();
        const auto shortest = mu::engraving::TDuration(mu::engraving::DurationType::V_1024TH).fraction();
        if (shortest.denominator() % duration.denominator() != 0)
            return invalid("the duration cannot be written with ordinary note values");
        if (kit) {
            const auto entry_end = tick + mu::engraving::actual_ticks(duration, tuplet, staff->time_stretch(tick));
            auto limit = measure->end_tick();
            if (tuplet) limit = loia::min(limit, tuplet->tick() + tuplet->actual_ticks());
            if (entry_end > limit) return invalid("drum entry must fit within its measure and tuplet");
            // Gap creation can delete a later tuplet as a unit, even when only its first note overlaps.
            for (auto *segment = measure->first(mu::engraving::SegmentType::CHORD_REST); segment && segment->tick() < entry_end;
                 segment = segment->next(mu::engraving::SegmentType::CHORD_REST)) {
                const auto *item = segment->element(track);
                if (!item || !item->is_chord_rest()) continue;
                const auto *rhythm = mu::engraving::to_chord_rest(item);
                if (rhythm->end_tick() > tick && rhythm->tuplet() != tuplet) return invalid("drum entry cannot cross a tuplet boundary");
            }
        }
        auto has_authored_attachments = [](const mu::engraving::Rest *target) {
            for (const auto *link : target->link_list()) {
                const auto *rest = mu::engraving::to_rest(link);
                if (!rest->lyrics().empty() || !rest->el().empty() || rest->dead_slapped() || rest->authored_beam() ||
                    !rest->authored_overrides.entries.empty() || !rest->authored_overrides.carriers.empty())
                    return true;
            }
            return false;
        };
        if (covering && has_authored_attachments(covering)) return invalid("the entry would split a rest with authored attachments");
        {
            auto remaining_span = duration;
            auto cursor = tick;
            for (auto *current = measure; current && remaining_span > mu::engraving::Fraction(0, 1); current = current->next_measure()) {
                const auto scale = mu::engraving::actual_ticks({1, 1}, tuplet, staff->time_stretch(cursor));
                const auto room = (current->end_tick() - cursor).reduced();
                const auto needed = (remaining_span * scale).reduced();
                const auto stop = needed <= room ? (cursor + needed).reduced() : current->end_tick();
                for (auto *segment = current->first(mu::engraving::SegmentType::CHORD_REST); segment && segment->tick() < stop;
                     segment = segment->next(mu::engraving::SegmentType::CHORD_REST)) {
                    if (segment->tick() < cursor) continue;
                    const auto *item = segment->element(track);
                    if (item && item->is_rest() && has_authored_attachments(mu::engraving::to_rest(item)))
                        return invalid("the entry would split or replace a rest with authored attachments");
                }
                if (needed <= room) break;
                remaining_span = (remaining_span - (room / scale).reduced()).reduced();
                cursor = current->end_tick();
            }
        }
        if (covering || open_voice) {
            const auto begin = covering ? covering->tick() : measure->tick();
            const auto end = covering ? covering->end_tick() : measure->end_tick();
            const auto leading = split_duration(tick - begin, mu::engraving::actual_ticks({1, 1}, tuplet, staff->time_stretch(begin)));
            const auto trailing = split_duration(end - tick, mu::engraving::actual_ticks({1, 1}, tuplet, staff->time_stretch(tick)));
            if (!leading || !trailing) return invalid("the entry position does not split into notated rests");
            // make_gap visits only the chord/rests at and after its start.
            const auto visible = covering ? covering->get_property(mu::engraving::Pid::VISIBLE) : mu::engraving::PropertyValue{};
            const auto color = covering ? covering->get_property(mu::engraving::Pid::COLOR) : mu::engraving::PropertyValue{};
            if (covering) score->remove_element_linked(covering);
            const auto left = score->set_rests(begin, track, *leading, true, tuplet);
            if (left.empty()) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine could not enter the leading rest"});
            const auto right = score->set_rests(tick, track, *trailing, true, tuplet);
            if (right.empty()) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine could not enter the trailing rest"});
            // Empty secondary voices normally start with implicit gaps. This split
            // authors the leading silence so normalization retains it as a rest.
            for (auto *rest : left) rest->set_gap(false);
            if (covering) {
                for (const auto *side : {&left, &right}) {
                    for (auto *rest : *side) {
                        rest->change_property(mu::engraving::Pid::VISIBLE, visible);
                        rest->change_property(mu::engraving::Pid::COLOR, color);
                    }
                }
            }
            start = right.front()->segment();
        }
        auto mapped_value = [kit](NoteVal value) {
            if (kit) value.head_group = kit->note_head(value.pitch);
            return value;
        };
        const NoteVal first = values.empty() ? NoteVal() : mapped_value(values.front());
        const auto stem = kit && !values.empty() ? kit->stem_direction(first.pitch) : DirectionV::AUTO;
        EngravingItem *last = nullptr;
        score->set_note_rest_at(start, track, first, duration, stem, false, {}, false, &last);
        const auto piece_at = [&](const mu::engraving::Fraction &offset) -> ChordRest * {
            auto *current = measure;
            while (current && offset >= current->end_tick()) current = current->next_measure();
            auto *segment = current ? current->find_segment(mu::engraving::SegmentType::CHORD_REST, offset) : nullptr;
            auto *item = segment ? segment->element(track) : nullptr;
            return item && item->is_chord_rest() ? mu::engraving::to_chord_rest(item) : nullptr;
        };
        auto *piece = piece_at(tick);
        if (!piece || !last) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine left no chord or rest at this position"});

        // Stop at the last piece produced by note entry, even if there is a pre-existing
        // chord at the following tick.
        loia::Vec<Note *> previous(values.size());
        mu::engraving::Fraction remaining = duration;
        for (;;) {
            context.created(piece);
            remaining -= piece->ticks();
            if (!values.empty()) {
                auto *chord = piece->is_chord() ? mu::engraving::to_chord(piece) : nullptr;
                Note *lead = chord ? chord->find_note(first.pitch) : nullptr;
                if (!lead || (previous.front() && (!previous.front()->tie_for() || previous.front()->tie_for()->end_note() != lead)))
                    return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not connect the entered chord pieces"});
                context.created(lead);
                previous.front() = lead;
                for (loia::usize i = 1; i < values.size(); ++i) {
                    Note *note = mu::engraving::NoteInput::add_note_to_chord(score, chord, mapped_value(values[i]));
                    if (previous[i]) {
                        auto *tie = mu::engraving::Factory::create_tie(previous[i]);
                        tie->set_note_span(previous[i], note);
                        score->add_element_linked(tie);
                    }
                    context.created(note);
                    previous[i] = note;
                }
                if (kit) mu::engraving::update_percussion_notes(chord, kit);
            }
            if (last == piece || (!previous.empty() && last == previous.front())) {
                if (remaining.is_zero()) return {};
                break;
            }
            if (remaining <= mu::engraving::Fraction(0, 1)) break;
            piece = piece_at(piece->end_tick());
            if (!piece) break;
        }
        return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not fill the requested duration"});
    };
}

} // namespace

Result<Step> prepare(EditContext &context, const EnterNotes &op) {
    auto at = context.position_target(op.at, true);
    if (!at) return loia::Unexpected(at.error());
    auto values = note_values(op.pitches);
    if (!values) return loia::Unexpected(values.error());
    return prepare_entry(loia::move(*at), op.duration, loia::move(*values), false);
}

Result<Step> prepare(EditContext &context, const EnterDrums &op) {
    loia::Vec<NoteVal> values;
    values.reserve(op.keys.size());
    for (const auto key : op.keys) {
        if (key.key < 0 || key.key >= mu::engraving::drum_instruments)
            return invalid(loia::format("drum key {} must be between 0 and 127", key.key));
        values.emplace_back(key.key);
    }
    auto at = context.position_target(op.at);
    if (!at) return loia::Unexpected(at.error());
    return prepare_entry(loia::move(*at), op.duration, loia::move(values), true);
}

Result<Step> prepare(EditContext &context, const AddGraceChord &op) {
    const auto style = grace_style(op.grace.kind);
    const auto duration = to_reduced_engine_fraction(op.grace.written_duration);
    if (!style || !duration || duration->numerator() <= 0 || *duration > mu::engraving::Fraction(1, 4))
        return invalid("a grace chord needs a written duration of a quarter note or shorter");
    const TDuration written(*duration, true);
    if (!written.is_valid() || written.fraction() != *duration ||
        (style->denominator && *duration != mu::engraving::Fraction(1, style->denominator)))
        return invalid("the written duration does not fit the grace kind");
    if (op.grace.pitches.empty()) return invalid("a grace chord needs at least one pitch");
    auto values = note_values(op.grace.pitches);
    if (!values) return loia::Unexpected(values.error());
    if (auto valid = validate_chord(*values); !valid) return loia::Unexpected(valid.error());
    auto target = context.target(op.principal, "principal");
    if (!target) return loia::Unexpected(target.error());
    const bool after = bool(style->type & (NoteType::GRACE8_AFTER | NoteType::GRACE16_AFTER | NoteType::GRACE32_AFTER));
    const auto event_end = op.event_end ? to_reduced_engine_fraction(*op.event_end) : loia::nullopt;
    if (op.event_end && (!after || !event_end || event_end->numerator() <= 0))
        return invalid("an event end requires an after-grace and a positive score tick");

    return [target = *target, type = style->type, after, event_end, written,
            values = loia::move(*values)](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        if (!(*item)->is_chord()) return invalid("a grace chord requires a principal chord");
        auto *principal = mu::engraving::to_chord(*item);
        if (principal->is_grace()) return invalid("a grace chord requires a principal chord");
        if (event_end) {
            while (principal->end_tick() < *event_end) {
                const auto *tie = principal->notes().empty() ? nullptr : principal->notes().front()->tie_for();
                const auto *next = tie ? tie->end_note() : nullptr;
                auto *continuation = next ? next->chord() : nullptr;
                if (!continuation || continuation->track() != principal->track() || continuation->tick() != principal->end_tick())
                    return invalid("the grace anchor has no tied continuation at the event end");
                principal = continuation;
            }
            if (principal->end_tick() != *event_end) return invalid("the grace anchor does not end at the requested tick");
        }
        const auto tick = principal->tick();
        if (principal->staff()->is_tab_staff(tick) || principal->staff()->is_drum_staff(tick))
            return invalid("AddGraceChord requires a pitched staff");
        auto *score = principal->score();

        const auto &first = values.front();
        // The native after-grace view plays the stored chords in reverse order.
        const auto index = after ? 0 : principal->grace_notes().size();
        Note *note = score->set_grace_note(principal, first.pitch, type, written, index);
        auto *chord = note->chord();
        const auto [tpc1, tpc2] =
            spell(*note, first.pitch, first.tpc1 == mu::engraving::TPC_INVALID ? loia::nullopt : loia::Optional<int>{first.tpc1});
        mu::engraving::EditNote::change_pitch(score, note, first.pitch, tpc1, tpc2);
        context.created(chord);
        context.created(note);
        for (loia::usize i = 1; i < values.size(); ++i) {
            context.created(mu::engraving::NoteInput::add_note_to_chord(score, chord, values[i]));
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetPitch &op) {
    if (!mu::engraving::pitch_is_valid(op.pitch)) return invalid(loia::format("{} is not a pitch", op.pitch));
    if (op.tpc && !mu::engraving::tpc_is_valid(*op.tpc)) return invalid(loia::format("{} is not a tonal pitch class", *op.tpc));
    auto target = context.target(op.note, "note");
    if (!target) return loia::Unexpected(target.error());
    return [target = *target, pitch = op.pitch, tpc = op.tpc](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        if (!(*item)->is_note()) return invalid("SetPitch sets the pitch of a note");
        Note *note = mu::engraving::to_note(*item);
        if (const auto why = unchangeable(*note)) return invalid(loia::format("the note keeps its pitch: {}", *why));
        const auto [tpc1, tpc2] = spell(*note, pitch, tpc);
        if (!mu::engraving::tpc_is_valid(tpc1) || !mu::engraving::tpc_is_valid(tpc2))
            return invalid(loia::format("the pitch cannot be spelled at this position as {}", pitch));
        loia::Vec<Note *> changed_notes;
        auto record_if_changed = [&](Note *candidate) {
            if (candidate && (candidate->pitch() != pitch || candidate->tpc1() != tpc1 || candidate->tpc2() != tpc2)) {
                changed_notes.push_back(candidate);
            }
        };
        record_if_changed(note);
        for (mu::engraving::EngravingObject *linked : note->link_list()) {
            if (!linked || !linked->is_note() || linked == note) continue;
            record_if_changed(mu::engraving::to_note(linked));
        }
        if (auto *delta = context.delta_log()) delta->record_pitch(context.master(), *note);
        mu::engraving::EditNote::change_pitch(note->score(), note, pitch, tpc1, tpc2);
        for (Note *changed : changed_notes) context.repitched(*changed);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetDuration &op) {
    const auto duration = to_reduced_engine_fraction(op.duration);
    if (!duration || op.duration.num <= 0) return invalid("the duration must be a positive fraction of a whole note");
    auto target = context.target(op.chord_rest, "chord_rest");
    if (!target) return loia::Unexpected(target.error());
    return [target = *target, duration = *duration](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        if (!(*item)->is_chord_rest()) return invalid("SetDuration changes the length of a chord or of a rest");
        ChordRest *chord_rest = mu::engraving::to_chord_rest(*item);
        Score *score = chord_rest->score();
        score->change_c_rlen(chord_rest, duration);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const Remove &op) {
    auto target = context.target(op.target, "target");
    if (!target) return loia::Unexpected(target.error());
    return [target = *target](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        EngravingItem *target_item = *item;
        Score *score = target_item->score();
        if (target_item->is_note()) {
            // deleteItem's note case: one note of a chord goes alone; the last one goes
            // with its chord, which deleteItem replaces with a rest of the same length.
            // Only the selection it makes of the remaining down note is left out.
            Note *note = mu::engraving::to_note(target_item);
            Chord *chord = note->chord();
            if (chord && chord->notes().size() > 1) {
                score->remove_element_linked(note);
                return {};
            }
            score->delete_item(chord);
            return {};
        }
        score->delete_item(target_item);
        return {};
    };
}

} // namespace engrave::api
