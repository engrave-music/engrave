module engrave.internal;

import loia;
import engrave.engraving.dom;
import engrave.engraving.editing;

namespace engrave::api {

bool has_authored_attachments(const engrave::score::Rest &target) {
    for (const auto *link : target.link_list()) {
        const auto *rest = engrave::score::to_rest(link);
        if (!rest->lyrics().empty() || !rest->el().empty() || rest->dead_slapped() || rest->authored_beam() ||
            !rest->authored_overrides.entries.empty())
            return true;
    }
    return false;
}

namespace {

using engrave::score::Chord;
using engrave::score::ChordRest;
using engrave::score::DirectionV;
using engrave::score::EngravingItem;
using engrave::score::Note;
using engrave::score::NoteType;
using engrave::score::NoteVal;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::Staff;
using engrave::score::TDuration;
using engrave::score::Transpose;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

// A requested duration may cross a barline. Each existing source event that
// make_gap will consume must still belong entirely to its own bar.
Result<void> check_source(const ChordRest &cr) {
    const auto *bar = cr.measure();
    if (!bar || cr.tick() < bar->tick() || cr.end_tick() > bar->end_tick() || cr.end_tick() <= cr.tick())
        return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the source chord or rest does not fit its measure"});
    return {};
}

bool is_exact_duration_list(const engrave::score::Fraction &span) {
    if (span.numerator64() <= 0 || span.denominator64() <= 0) return false;
    const auto durations = engrave::score::to_duration_list(span, true);
    if (durations.empty()) return false;
    engrave::score::Fraction sum(0, 1);
    for (const auto &d : durations) sum += d.fraction();
    return sum == span;
}

// Entry can append measures. Lengthening an existing event only consumes
// existing bars, and retains the source event rather than replacing it.
Result<void> check_rhythm_span(engrave::score::Measure *bar, engrave::score::track_idx_t track, engrave::score::Fraction cursor,
                               engrave::score::Fraction remaining, engrave::score::Tuplet *tuplet, const ChordRest *source = nullptr) {
    const auto *staff = bar->score()->staff(engrave::score::track2staff(track));
    if (tuplet) {
        const auto tuplet_end = tuplet->tick() + tuplet->actual_ticks();
        const auto scale = engrave::score::actual_ticks({1, 1}, tuplet, staff->time_stretch(cursor));
        const auto needed = (remaining * scale).reduced();
        if (cursor + needed > tuplet_end)
            return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration does not fit within its tuplet"});
        if (source) {
            engrave::score::Fraction available = tuplet->elements_duration();
            for (const auto *de : tuplet->elements()) {
                if (de == source) break;
                available -= de->ticks();
            }
            if (remaining > available)
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration does not fit within its tuplet"});
        }
    }
    for (; bar; bar = bar->next_measure()) {
        const auto scale = engrave::score::actual_ticks({1, 1}, tuplet, staff->time_stretch(cursor));
        const auto room = (bar->end_tick() - cursor).reduced();
        const auto needed = (remaining * scale).reduced();
        const auto stop = needed <= room ? (cursor + needed).reduced() : bar->end_tick();
        if (source) {
            const auto span = needed <= room ? remaining : (room / scale).reduced();
            if (!is_exact_duration_list(span))
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration cannot be notated within the measure"});
        }
        for (auto *segment = bar->first(engrave::score::SegmentType::CHORD_REST); segment && segment->tick() < stop;
             segment = segment->next(engrave::score::SegmentType::CHORD_REST)) {
            const auto *item = segment->element(track);
            if (!item || !item->is_chord_rest() || item == source) continue;
            const auto *rhythm = engrave::score::to_chord_rest(item);
            if (rhythm->end_tick() > cursor && rhythm->tuplet() != tuplet) return invalid("rhythm edit cannot cross a tuplet boundary");
            if (segment->tick() < cursor) continue;
            if (auto valid = check_source(*rhythm); !valid) return valid;
            if (item->is_rest() && has_authored_attachments(*engrave::score::to_rest(item)))
                return invalid("the entry would split or replace a rest with authored attachments");
        }
        if (needed <= room) return {};
        remaining = (remaining - (room / scale).reduced()).reduced();
        cursor = bar->end_tick();
    }
    if (source) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration extends past the end of the score"});
    return {};
}

ChordRest *rhythm_covering(engrave::score::Measure &measure, const engrave::score::Fraction &tick, engrave::score::track_idx_t track) {
    EngravingItem *previous = nullptr;
    for (auto *segment = measure.first(engrave::score::SegmentType::CHORD_REST); segment && segment->tick() < tick;
         segment = segment->next(engrave::score::SegmentType::CHORD_REST)) {
        if (auto *item = segment->element(track)) previous = item;
    }
    if (!previous || !previous->is_chord_rest()) return nullptr;
    auto *rhythm = engrave::score::to_chord_rest(previous);
    return tick < rhythm->end_tick() ? rhythm : nullptr;
}

loia::Optional<engrave::score::Fraction> split_duration(const engrave::score::Fraction &length, const engrave::score::Fraction &unit) {
    const auto offset = to_reduced_engine_fraction({length.numerator64(), length.denominator64()});
    if (!offset) return loia::nullopt;
    const auto local = *offset / unit;
    const auto duration = to_reduced_engine_fraction({local.numerator64(), local.denominator64()});
    // A rest can only be split at multiples of the shortest notated duration.
    const auto shortest = engrave::score::TDuration(engrave::score::DurationType::V_1024TH).fraction();
    if (!duration || shortest.denominator() % duration->denominator() != 0) return loia::nullopt;
    return duration;
}

// The element a running operation works on.
Result<EngravingItem *> edited_item(EditContext &context, const Target &target) {
    auto object = context.object(target);
    if (!object) return loia::Unexpected(object.error());
    if (!(*object)->is_engraving_item()) return invalid("this operation works on an element, not on a part or a score");
    return engrave::score::to_engraving_item(*object);
}

// The concert and the written spelling of a pitch at this note's position: the pitch's
// tpc in the staff's concert key, then transposed into what the staff writes, as
// Note::setTpcFromPitch spells a note that the score enters.
loia::Pair<int, int> spell(const Note &note, int pitch, loia::Optional<int> tpc) {
    const int tpc1 = tpc.value_or(note.tpc1default(pitch));
    engrave::score::Interval interval = note.staff()->transpose(note.chord()->tick());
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
    const engrave::score::Fraction tick = chord->tick();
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

Result<loia::Vec<NoteVal>> note_values(const loia::Vec<Pitch> &pitches, const Staff &staff, engrave::score::Fraction tick,
                                       PitchDomain mode) {
    loia::Vec<NoteVal> values;
    values.reserve(pitches.size());
    loia::FlatSet<int> seen;
    for (const auto &pitch : pitches) {
        auto resolved = entry_pitch(pitch, staff, tick, mode);
        if (!resolved) return loia::Unexpected(resolved.error());
        if (!seen.insert(resolved->pitch).second) return invalid("the pitches or drum keys of one chord must differ");
        values.push_back(note_value(*resolved));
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

Result<void> validate_pitches(const loia::Vec<Pitch> &pitches, PitchDomain mode) {
    loia::FlatSet<int> raw;
    for (const auto &pitch : pitches) {
        if (auto valid = validate_pitch(pitch, mode); !valid) return valid;
        if (!pitch.spelled && !raw.insert(pitch.pitch).second) return invalid("the pitches of one chord must differ");
    }
    return {};
}

Result<Step> prepare_entry(Target target, Fraction length, loia::Vec<Pitch> pitches, PitchDomain mode, bool percussion,
                           bool replace_graces) {
    const auto duration = to_reduced_engine_fraction(length);
    if (!duration || length.num <= 0) return invalid("the duration must be a positive fraction of a whole note");
    if (auto valid = validate_pitches(pitches, mode); !valid) return loia::Unexpected(valid.error());

    return [target = loia::move(target), duration = *duration, percussion, replace_graces, pitches = loia::move(pitches),
            mode](EditContext &context) -> Result<void> {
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
        const auto track = engrave::score::staff2track(at.staff, at.voice);
        const Staff *staff = score->staff(at.staff);

        auto resolved = note_values(pitches, *staff, tick, mode);
        if (!resolved) return loia::Unexpected(resolved.error());
        const auto &values = *resolved;
        const engrave::score::Drumset *kit = nullptr;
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
        if (covered) {
            if (auto valid = check_source(*covered); !valid) return valid;
        }
        if (covered && !covered->is_rest()) return invalid("the entry position falls inside a sounding event");
        auto *covering = covered ? engrave::score::to_rest(covered) : nullptr;
        const bool open_voice = interior && at.voice != 0 && !measure->has_voice(track);
        if (!start && !covering && !open_voice) {
            auto error = missing_segment(at);
            error.message = "at: " + error.message;
            if (relative) error.code = ErrorCode::EDIT_REJECTED;
            return loia::Unexpected(loia::move(error));
        }
        auto *tuplet = covering ? covering->tuplet() : nullptr;
        if (const auto *item = start ? start->element(track) : nullptr; item && item->is_chord_rest())
            tuplet = engrave::score::to_chord_rest(item)->tuplet();
        const auto shortest = engrave::score::TDuration(engrave::score::DurationType::V_1024TH).fraction();
        if (shortest.denominator() % duration.denominator() != 0)
            return invalid("the duration cannot be written with ordinary note values");
        if (kit) {
            const auto entry_end = tick + engrave::score::actual_ticks(duration, tuplet, staff->time_stretch(tick));
            auto limit = measure->end_tick();
            if (tuplet) limit = loia::min(limit, tuplet->tick() + tuplet->actual_ticks());
            if (entry_end > limit) return invalid("drum entry must fit within its measure and tuplet");
            // Gap creation can delete a later tuplet as a unit, even when only its first note overlaps.
            for (auto *segment = measure->first(engrave::score::SegmentType::CHORD_REST); segment && segment->tick() < entry_end;
                 segment = segment->next(engrave::score::SegmentType::CHORD_REST)) {
                const auto *item = segment->element(track);
                if (!item || !item->is_chord_rest()) continue;
                const auto *rhythm = engrave::score::to_chord_rest(item);
                if (rhythm->end_tick() > tick && rhythm->tuplet() != tuplet) return invalid("drum entry cannot cross a tuplet boundary");
            }
        }
        if (covering && has_authored_attachments(*covering)) return invalid("the entry would split a rest with authored attachments");
        if (auto valid = check_rhythm_span(measure, track, tick, duration, tuplet); !valid) return valid;
        if (covering || open_voice) {
            const auto begin = covering ? covering->tick() : measure->tick();
            const auto end = covering ? covering->end_tick() : measure->end_tick();
            const auto leading = split_duration(tick - begin, engrave::score::actual_ticks({1, 1}, tuplet, staff->time_stretch(begin)));
            const auto trailing = split_duration(end - tick, engrave::score::actual_ticks({1, 1}, tuplet, staff->time_stretch(tick)));
            if (!leading || !trailing) return invalid("the entry position does not split into notated rests");
            // make_gap visits only the chord/rests at and after its start.
            const auto visible = covering ? covering->get_property(engrave::score::Pid::VISIBLE) : engrave::score::PropertyValue{};
            const auto color = covering ? covering->get_property(engrave::score::Pid::COLOR) : engrave::score::PropertyValue{};
            if (covering) score->remove_element_linked(covering);
            const auto left = score->set_rests(begin, track, *leading, true, tuplet);
            if (left.empty()) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine could not enter the leading rest"});
            const auto right = score->set_rests(tick, track, *trailing, true, tuplet);
            if (right.empty()) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine could not enter the trailing rest"});
            // Empty secondary voices normally start with implicit gaps. This split
            // authors the leading silence so normalization retains it as a rest.
            for (auto *rest : left) rest->set_gap(false);
            if (covering) {
                for (const auto *side : loia::Array{&left, &right}) {
                    for (auto *rest : *side) {
                        rest->change_property(engrave::score::Pid::VISIBLE, visible);
                        rest->change_property(engrave::score::Pid::COLOR, color);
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
        // Native entry reparents the original chord's graces. Phrase writes
        // replace both sides, then add the requested graces in separate steps.
        if (auto *old = start->element(track); replace_graces && old && old->is_chord()) {
            for (auto *grace : engrave::score::to_chord(old)->grace_notes().to_vec()) score->remove_element_linked(grace);
        }
        score->set_note_rest_at(start, track, first, duration, stem, false, {}, false, &last);
        const auto piece_at = [&](const engrave::score::Fraction &offset) -> ChordRest * {
            auto *current = measure;
            while (current && offset >= current->end_tick()) current = current->next_measure();
            auto *segment = current ? current->find_segment(engrave::score::SegmentType::CHORD_REST, offset) : nullptr;
            auto *item = segment ? segment->element(track) : nullptr;
            return item && item->is_chord_rest() ? engrave::score::to_chord_rest(item) : nullptr;
        };
        auto *piece = piece_at(tick);
        if (!piece || !last) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine left no chord or rest at this position"});

        // Stop at the last piece produced by note entry, even if there is a pre-existing
        // chord at the following tick.
        loia::Vec<Note *> previous(values.size());
        engrave::score::Fraction remaining = duration;
        for (;;) {
            context.created(piece);
            remaining -= piece->ticks();
            if (!values.empty()) {
                auto *chord = piece->is_chord() ? engrave::score::to_chord(piece) : nullptr;
                Note *lead = chord ? chord->find_note(first.pitch) : nullptr;
                if (!lead || (previous.front() && (!previous.front()->tie_for() || previous.front()->tie_for()->end_note() != lead)))
                    return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not connect the entered chord pieces"});
                context.created(lead);
                previous.front() = lead;
                for (loia::usize i = 1; i < values.size(); ++i) {
                    Note *note = engrave::score::NoteInput::add_note_to_chord(score, chord, mapped_value(values[i]));
                    if (previous[i]) {
                        auto *tie = engrave::score::Factory::create_tie(previous[i]);
                        tie->set_note_span(previous[i], note);
                        score->add_element_linked(tie);
                    }
                    context.created(note);
                    previous[i] = note;
                }
                if (kit) engrave::score::update_percussion_notes(chord, kit);
            }
            if (last == piece || (!previous.empty() && last == previous.front())) {
                if (remaining.is_zero()) return {};
                break;
            }
            if (remaining <= engrave::score::Fraction(0, 1)) break;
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
    return prepare_entry(loia::move(*at), op.duration, op.pitches, op.pitch_mode, false, op.replace_graces);
}

Result<Step> prepare(EditContext &context, const EnterDrums &op) {
    loia::Vec<Pitch> values;
    values.reserve(op.keys.size());
    for (const auto key : op.keys) {
        if (key.key < 0 || key.key >= engrave::score::drum_instruments)
            return invalid(loia::format("drum key {} must be between 0 and 127", key.key));
        values.push_back(Pitch{key.key});
    }
    auto at = context.position_target(op.at);
    if (!at) return loia::Unexpected(at.error());
    return prepare_entry(loia::move(*at), op.duration, loia::move(values), PitchDomain::Concert, true, op.replace_graces);
}

Result<Step> prepare(EditContext &context, const AddGraceChord &op) {
    const auto style = grace_style(op.grace.kind);
    const auto duration = to_reduced_engine_fraction(op.grace.written_duration);
    if (!style || !duration || duration->numerator() <= 0 || *duration > engrave::score::Fraction(1, 4))
        return invalid("a grace chord needs a written duration of a quarter note or shorter");
    const TDuration written(*duration, true);
    if (!written.is_valid() || written.fraction() != *duration ||
        (style->denominator && *duration != engrave::score::Fraction(1, style->denominator)))
        return invalid("the written duration does not fit the grace kind");
    if (op.grace.pitches.empty()) return invalid("a grace chord needs at least one pitch");
    if (auto valid = validate_pitches(op.grace.pitches, op.pitch_mode); !valid) return loia::Unexpected(valid.error());
    auto target = context.target(op.principal, "principal", Selector::CHORD);
    if (!target) return loia::Unexpected(target.error());
    const bool after = bool(style->type & (NoteType::GRACE8_AFTER | NoteType::GRACE16_AFTER | NoteType::GRACE32_AFTER));
    const auto event_end = op.event_end ? to_reduced_engine_fraction(*op.event_end) : loia::nullopt;
    if (op.event_end && (!after || !event_end || event_end->numerator() <= 0))
        return invalid("an event end requires an after-grace and a positive score tick");

    return [target = *target, type = style->type, after, event_end, written, pitches = op.grace.pitches,
            mode = op.pitch_mode](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        if (!(*item)->is_chord()) return invalid("a grace chord requires a principal chord");
        auto *principal = engrave::score::to_chord(*item);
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
        auto resolved = note_values(pitches, *principal->staff(), tick, mode);
        if (!resolved) return loia::Unexpected(resolved.error());
        const auto &values = *resolved;
        auto *score = principal->score();

        const auto &first = values.front();
        // The native after-grace view plays the stored chords in reverse order.
        const auto index = after ? 0 : principal->grace_notes().size();
        Note *note = score->set_grace_note(principal, first.pitch, type, written, index);
        auto *chord = note->chord();
        const auto [tpc1, tpc2] =
            spell(*note, first.pitch, first.tpc1 == engrave::score::TPC_INVALID ? loia::nullopt : loia::Optional<int>{first.tpc1});
        engrave::score::EditNote::change_pitch(score, note, first.pitch, tpc1, tpc2);
        context.created(chord);
        context.created(note);
        for (loia::usize i = 1; i < values.size(); ++i) {
            context.created(engrave::score::NoteInput::add_note_to_chord(score, chord, values[i]));
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetPitch &op) {
    if (auto valid = validate_pitch({op.pitch, op.tpc, op.spelled}, op.pitch_mode); !valid) return loia::Unexpected(valid.error());
    auto target = context.target(op.note, "note", Selector::NOTE);
    if (!target) return loia::Unexpected(target.error());
    target->pitch_mode = op.pitch_mode;
    return [target = *target, input = Pitch{op.pitch, op.tpc, op.spelled}, mode = op.pitch_mode](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        if (!(*item)->is_note()) return invalid("SetPitch sets the pitch of a note");
        Note *note = engrave::score::to_note(*item);
        if (const auto why = unchangeable(*note)) return invalid(loia::format("the note keeps its pitch: {}", *why));
        auto resolved = entry_pitch(input, *note->staff(), note->chord()->tick(), mode, note->linked_ottava_pitch_offset(), false);
        if (!resolved) return loia::Unexpected(resolved.error());
        const auto pitch = resolved->pitch;
        for (const auto *other : note->chord()->notes())
            if (other != note && other->pitch() == pitch) return invalid("the pitches of one chord must differ");
        const auto [tpc1, tpc2] = spell(*note, pitch, resolved->tpc);
        if (!engrave::score::tpc_is_valid(tpc1) || !engrave::score::tpc_is_valid(tpc2))
            return invalid(loia::format("the pitch cannot be spelled at this position as {}", pitch));
        loia::Vec<Note *> changed_notes;
        auto record_if_changed = [&](Note *candidate) {
            if (candidate && (candidate->pitch() != pitch || candidate->tpc1() != tpc1 || candidate->tpc2() != tpc2)) {
                changed_notes.push_back(candidate);
            }
        };
        record_if_changed(note);
        for (engrave::score::EngravingObject *linked : note->link_list()) {
            if (!linked || !linked->is_note() || linked == note) continue;
            record_if_changed(engrave::score::to_note(linked));
        }
        engrave::score::EditNote::change_pitch(note->score(), note, pitch, tpc1, tpc2);
        for (Note *changed : changed_notes) context.repitched(*changed);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetDuration &op) {
    const auto duration = to_reduced_engine_fraction(op.duration);
    if (!duration || op.duration.num <= 0) return invalid("the duration must be a positive fraction of a whole note");
    auto target = context.target(op.chord_rest, "chord_rest", Selector::CHORD_REST);
    if (!target) return loia::Unexpected(target.error());
    return [target = *target, duration = *duration](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        if (!(*item)->is_chord_rest()) return invalid("SetDuration changes the length of a chord or of a rest");
        ChordRest *chord_rest = engrave::score::to_chord_rest(*item);
        if (chord_rest->is_chord() && engrave::score::to_chord(chord_rest)->is_grace())
            return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration of a grace chord cannot be changed with SetDuration"});
        if (chord_rest->is_measure_repeat())
            return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration of a measure repeat cannot be changed"});
        if (auto valid = check_source(*chord_rest); !valid) return valid;
        const auto tick = chord_rest->tick();
        const auto track = chord_rest->track();
        auto *measure = chord_rest->measure();
        const bool was_chord = chord_rest->is_chord();
        const auto span = engrave::score::actual_ticks(duration, chord_rest->tuplet(), chord_rest->staff()->time_stretch(tick));
        if (chord_rest->is_rest() && tick + span > measure->end_tick())
            return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "a rest cannot extend beyond its measure"});
        if (chord_rest->is_full_measure_rest() && duration == chord_rest->ticks()) return {};
        if (duration > chord_rest->ticks()) {
            if (auto valid = check_rhythm_span(measure, track, tick, duration, chord_rest->tuplet(), chord_rest); !valid) return valid;
        }
        if (duration < chord_rest->ticks()) {
            if (!is_exact_duration_list(duration) || !is_exact_duration_list((chord_rest->ticks() - duration).reduced()))
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the duration cannot be notated"});
        }
        Score *score = chord_rest->score();
        score->change_c_rlen(chord_rest, duration);
        const auto realized = [&](const engrave::score::Fraction &at_tick) -> ChordRest * {
            auto *current = score->tick2measure(at_tick);
            auto *segment = current ? current->find_segment(engrave::score::SegmentType::CHORD_REST, at_tick) : nullptr;
            auto *elem = segment ? segment->element(track) : nullptr;
            return elem && elem->is_chord_rest() ? engrave::score::to_chord_rest(elem) : nullptr;
        };
        auto *piece = realized(tick);
        if (!piece || piece->is_chord() != was_chord)
            return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not realize the requested duration"});
        engrave::score::Fraction remaining = duration;
        for (;;) {
            remaining -= piece->ticks();
            if (remaining.is_zero()) break;
            if (remaining.numerator64() < 0)
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not realize the requested duration"});
            auto *next = realized(piece->end_tick());
            if (!next || next->is_chord() != was_chord)
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not realize the requested duration"});
            if (was_chord) {
                const auto *prev_chord = engrave::score::to_chord(piece);
                const auto *next_chord = engrave::score::to_chord(next);
                const auto *tie = prev_chord->notes().empty() ? nullptr : prev_chord->notes().front()->tie_for();
                if (!tie || !tie->end_note() || tie->end_note()->chord() != next_chord)
                    return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine did not connect the resized chord pieces"});
            }
            piece = next;
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const Remove &op) {
    auto target = context.target(op.target, "target", Selector::ELEMENT);
    if (!target) return loia::Unexpected(target.error());
    return [target = *target](EditContext &context) -> Result<void> {
        auto item = edited_item(context, target);
        if (!item) return loia::Unexpected(item.error());
        EngravingItem *target_item = *item;
        Score *score = target_item->score();
        if (target_item->is_rest()) {
            if (target_item->voice() == 0) return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "a first-voice rest cannot be removed"});
            if (engrave::score::to_rest(target_item)->tuplet())
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "a tuplet rest cannot be removed"});
        }
        if (target_item->is_note()) {
            // deleteItem's note case: one note of a chord goes alone; the last one goes
            // with its chord, which deleteItem replaces with a rest of the same length.
            // Only the selection it makes of the remaining down note is left out.
            Note *note = engrave::score::to_note(target_item);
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
