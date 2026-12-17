module engrave.api.internal;

import loia;
import engrave.score.dom;
import engrave.score.editing;
import engrave.score.semantic;

namespace engrave::api {
namespace {

using engrave::score::Chord;
using engrave::score::ChordRest;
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
    return engrave::score::semantic::spell_note_tpcs(note, pitch, tpc);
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

// What the attributes of one entered note change, checked before the entry runs.
struct NoteSettings {
    bool ghost = false;
    bool dead = false;
    loia::Optional<engrave::score::NoteHeadGroup> head;

    void apply(Note &note) const {
        if (ghost) mutate_note_ghost(note, true);
        if (dead) mutate_note_dead(note, true);
        if (head) mutate_note_head_group(note, *head);
    }
};

Result<loia::Vec<NoteSettings>> note_settings(const loia::Vec<NoteAttrs> &attrs, loia::usize notes) {
    if (!attrs.empty() && attrs.size() != notes) return invalid("attrs must be empty or hold one entry per pitch");
    loia::Vec<NoteSettings> settings;
    settings.reserve(attrs.size());
    for (const auto &entry : attrs) {
        NoteSettings setting{entry.ghost, entry.dead};
        if (entry.head) {
            if (!is_notehead_token(*entry.head)) return invalid(loia::format("'{}' is not a notehead", *entry.head));
            setting.head = engrave::score::TConv::from_xml(*entry.head, engrave::score::NoteHeadGroup::HEAD_NORMAL);
        }
        settings.push_back(setting);
    }
    return settings;
}

Result<Step> prepare_entry(Target target, Fraction length, loia::Vec<Pitch> pitches, PitchDomain mode, bool percussion, bool replace_graces,
                           const loia::Vec<NoteAttrs> &attrs, TupletSetup tuplet_setup, bool carry_rest_attachments) {
    const auto duration = to_reduced_engine_fraction(length);
    if (!duration || length.num <= 0) return invalid("the duration must be a positive fraction of a whole note");
    if (auto valid = validate_pitches(pitches, mode); !valid) return loia::Unexpected(valid.error());
    auto note_attrs = note_settings(attrs, pitches.size());
    if (!note_attrs) return loia::Unexpected(note_attrs.error());

    return [target = loia::move(target), duration = *duration, percussion, replace_graces, tuplet_setup, carry_rest_attachments,
            pitches = loia::move(pitches), mode, note_attrs = loia::move(*note_attrs)](EditContext &context) -> Result<void> {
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
        const engrave::score::Drumset *kit = nullptr;
        if (percussion) {
            if (staff->is_drum_staff(tick)) kit = staff->origin_part(tick)->instrument(tick)->drumset();
            if (!kit) return invalid("drum entry requires a percussion staff with a drumset");
            for (const auto &value : *resolved) {
                if (!kit->is_valid(value.pitch)) return invalid(loia::format("key {} is absent from the staff's drumset", value.pitch));
            }
        } else if (staff->is_tab_staff(tick) || staff->is_drum_staff(tick)) {
            return invalid("note entry requires a pitched staff");
        }

        const engrave::score::TupletPlaceholder tuplet_placeholder =
            !resolved->empty()                      ? engrave::score::TupletPlaceholder::NONE :
            tuplet_setup == TupletSetup::ChordOnset ? engrave::score::TupletPlaceholder::CHORD_ONSET :
            tuplet_setup == TupletSetup::RestOnset  ? engrave::score::TupletPlaceholder::REST_ONSET :
                                                      engrave::score::TupletPlaceholder::NONE;
        const bool onset_is_tuplet_rest =
            start && start->element(track) && start->element(track)->is_rest() && engrave::score::to_rest(start->element(track))->tuplet();
        const engrave::score::RhythmRequest request{
            .kind = engrave::score::RhythmRequest::Kind::ENTER,
            .score = score,
            .track = track,
            .tick = tick,
            .duration = {duration},
            .notes = loia::move(*resolved),
            .kit = kit,
            .graces = replace_graces ? engrave::score::GracePolicy::REPLACE : engrave::score::GracePolicy::KEEP_ON_SUCCESSOR,
            .attachments = (carry_rest_attachments && onset_is_tuplet_rest) ? engrave::score::AttachmentPolicy::CARRY_COMPATIBLE :
                                                                              engrave::score::AttachmentPolicy::REJECT,
            .may_cross_barline = (kit == nullptr),
            .tuplet_placeholder = tuplet_placeholder,
        };
        auto plan = engrave::score::plan_rhythm(request);
        if (!plan) {
            if (plan.error().code == ErrorCode::STALE_HANDLE && !start) {
                auto error = missing_segment(at);
                error.message = "at: " + error.message;
                if (relative) error.code = ErrorCode::EDIT_REJECTED;
                return loia::Unexpected(loia::move(error));
            }
            return loia::Unexpected(loia::move(plan.error()));
        }
        auto applied = engrave::score::apply_rhythm(*plan, *score->master_score()->mutation_session());
        if (!applied) return loia::Unexpected(loia::move(applied.error()));
        // Each created chord is followed by its notes in input order.
        loia::usize index = 0;
        for (auto *item : applied->created) {
            context.created(item);
            if (!item->is_note()) {
                index = 0;
            } else if (index < note_attrs.size()) {
                note_attrs[index++].apply(*engrave::score::to_note(item));
            }
        }
        for (auto &warning : applied->warnings) context.warn(loia::move(warning.message));
        return {};
    };
}

} // namespace

Result<Step> prepare(EditContext &context, const EnterNotes &op) {
    auto at = context.position_target(op.at, true);
    if (!at) return loia::Unexpected(at.error());
    return prepare_entry(loia::move(*at), op.duration, op.pitches, op.pitch_mode, false, op.replace_graces, op.attrs, op.tuplet_setup,
                         op.carry_rest_attachments);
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
    return prepare_entry(loia::move(*at), op.duration, loia::move(values), PitchDomain::Concert, true, op.replace_graces, op.attrs,
                         op.tuplet_setup, op.carry_rest_attachments);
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
    auto note_attrs = note_settings(op.grace.attrs, op.grace.pitches.size());
    if (!note_attrs) return loia::Unexpected(note_attrs.error());
    auto target = context.target(op.principal, "principal", Selector::CHORD);
    if (!target) return loia::Unexpected(target.error());
    const bool after = bool(style->type & (NoteType::GRACE8_AFTER | NoteType::GRACE16_AFTER | NoteType::GRACE32_AFTER));
    const auto event_end = op.event_end ? to_reduced_engine_fraction(*op.event_end) : loia::nullopt;
    if (op.event_end && (!after || !event_end || event_end->numerator() <= 0))
        return invalid("an event end requires an after-grace and a positive score position");

    return [target = *target, type = style->type, after, event_end, written, pitches = op.grace.pitches, mode = op.pitch_mode,
            note_attrs = loia::move(*note_attrs)](EditContext &context) -> Result<void> {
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
            if (principal->end_tick() != *event_end) return invalid("the grace anchor does not end at the requested position");
        }
        const auto tick = principal->tick();
        if (principal->staff()->is_tab_staff(tick) || principal->staff()->is_drum_staff(tick))
            return invalid("grace note entry requires a pitched staff");
        auto resolved = note_values(pitches, *principal->staff(), tick, mode);
        if (!resolved) return loia::Unexpected(resolved.error());
        const auto &values = *resolved;
        auto *score = principal->score();

        const auto &first = values.front();
        // The native after-grace view plays the stored chords in reverse order.
        const auto index = after ? 0 : principal->grace_notes().size();
        Note *note = engrave::score::EditChord::set_grace_note(principal, first.pitch, type, written, index);
        auto *chord = note->chord();
        const auto [tpc1, tpc2] =
            spell(*note, first.pitch, first.tpc1 == engrave::score::TPC_INVALID ? loia::nullopt : loia::Optional<int>{first.tpc1});
        engrave::score::EditNote::change_pitch(score, note, first.pitch, tpc1, tpc2);
        context.created(chord);
        context.created(note);
        if (!note_attrs.empty()) note_attrs[0].apply(*note);
        for (loia::usize i = 1; i < values.size(); ++i) {
            auto *added = engrave::score::NoteInput::add_note_to_chord(score, chord, values[i]);
            context.created(added);
            if (added && i < note_attrs.size()) note_attrs[i].apply(*added);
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
        if (!(*item)->is_note()) return invalid("select a note to change its pitch");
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
        if (!(*item)->is_chord_rest()) return invalid("select a chord or rest to change its duration");
        ChordRest *chord_rest = engrave::score::to_chord_rest(*item);
        const engrave::score::RhythmRequest request{
            .kind = engrave::score::RhythmRequest::Kind::RESIZE,
            .score = chord_rest->score(),
            .track = chord_rest->track(),
            .tick = chord_rest->tick(),
            .duration = {duration},
            .source = chord_rest,
            .graces = engrave::score::GracePolicy::KEEP_ON_SUCCESSOR,
            .attachments = engrave::score::AttachmentPolicy::REJECT,
            .may_cross_barline = true,
        };
        auto plan = engrave::score::plan_rhythm(request);
        if (!plan) return loia::Unexpected(loia::move(plan.error()));
        auto applied = engrave::score::apply_rhythm(*plan, *chord_rest->score()->master_score()->mutation_session());
        if (!applied) return loia::Unexpected(loia::move(applied.error()));
        for (auto &warning : applied->warnings) context.warn(loia::move(warning.message));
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
            return score->delete_item(chord);
        }
        return score->delete_item(target_item);
    };
}

} // namespace engrave::api
