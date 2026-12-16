module engrave.api.internal;

import loia;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave { namespace api {
namespace {
using engrave::score::EngravingObject;
using engrave::score::MasterScore;
using engrave::score::Note;
using engrave::score::Tie;

loia::String id_text(const EngravingObject &object) {
    return object.eid().is_valid() ? to_string(from_engine(object.eid())) : loia::String("(no id)");
}

// SetPitch moves only the note it names, so pairing a tie's ends is left to the
// rest of the batch. A tie still joining two pitches when the batch ends stays
// in the score, but MusicXML and 4.70 exports cannot keep it.
void warn_mismatched_ties(MasterScore &master, const loia::Vec<engrave::score::SourceHandle> &notes, loia::Vec<Diagnostic> &out) {
    loia::HashSet<const Tie *> reported;
    loia::HashSet<loia::u32> groups;
    for (const auto handle : notes) {
        const EngravingObject *object = master.eid_register()->live_item(handle);
        if (!object || !object->is_note()) continue;
        const Note *note = engrave::score::to_note(object);
        for (const Tie *tie : loia::Array{note->tie_back(), note->tie_for()}) {
            if (!tie || !tie->start_note() || !tie->end_note() || tie->start_note()->ppitch() == tie->end_note()->ppitch()) continue;
            if (!reported.insert(tie).second || (tie->has_links() && !groups.insert(tie->link_group_id()).second)) continue;
            out.push_back({Severity::WARNING,
                           loia::format("tie {} now joins notes {} and {}, which have different pitches; MusicXML and 4.70 exports cannot "
                                        "keep it",
                                        id_text(*tie), id_text(*tie->start_note()), id_text(*tie->end_note()))});
        }
    }
}

template <class Op>
bool requires_master_score(const Op &op) {
    if constexpr (loia::SameAs<Op, SetProperty> || loia::SameAs<Op, ResetProperty>)
        return pid_of(op.property) == engrave::score::Pid::TIMESIG_ACTUAL;
    return loia::SameAs<Op, InsertMeasures> || loia::SameAs<Op, RemoveMeasures> || loia::SameAs<Op, AddPart> ||
           loia::SameAs<Op, RemovePart> || loia::SameAs<Op, GenerateExcerpts> || loia::SameAs<Op, SetTimeSig> ||
           loia::SameAs<Op, SetPickup> || loia::SameAs<Op, SetRepeatBarlines>;
}

// Source-only operations resolve live handles, positions and authored values.
// They can share a publication boundary. Rhythm, signatures, structural changes,
// composite operations and geometry consumers still require derived state.
OperationPolicy operation_policy(const Op &op) {
    return loia::visit(
        [](const auto &value) -> OperationPolicy {
            using T = loia::remove_cvref_t<decltype(value)>;
            using engrave::score::Pid;
            if constexpr (loia::SameAs<T, SetProperty> || loia::SameAs<T, ResetProperty>) {
                const auto pid = pid_of(value.property);
                const bool appearance = pid != Pid::END &&
                                        engrave::score::property_group(pid) == engrave::score::PropertyGroup::APPEARANCE &&
                                        !loia::holds_alternative<AuthoredTargetRef>(value.target);
                return {true, appearance, pid == Pid::TIMESIG_ACTUAL};
            }
            if constexpr (loia::SameAs<T, AddMark>) {
                const auto &body = value.mark.body;
                return {true, !loia::holds_alternative<ClefMark>(body) && !loia::holds_alternative<BarlineMark>(body) &&
                                  !loia::holds_alternative<TremoloMark>(body)};
            }
            if constexpr (loia::SameAs<T, AddSpanner> || loia::SameAs<T, AddSpannerToBarEnd> || loia::SameAs<T, AddLyrics> ||
                          loia::SameAs<T, AddText> || loia::SameAs<T, SetTempo> || loia::SameAs<T, SetScoreInfo> ||
                          loia::SameAs<T, AddVolta> || loia::SameAs<T, SetAudioMix>)
                return {true, true};
            if constexpr (loia::SameAs<T, Add>) return {true, value.type != "Clef"};
            if constexpr (loia::SameAs<T, EnterNotes> || loia::SameAs<T, EnterDrums> || loia::SameAs<T, SetPitch> ||
                          loia::SameAs<T, SetDuration> || loia::SameAs<T, AddGraceChord> || loia::SameAs<T, AddTie> ||
                          loia::SameAs<T, AddTuplet>)
                return {true};
            if constexpr (loia::SameAs<T, Remove>) return {true, false, true};
            return {false, false,
                    loia::SameAs<T, InsertMeasures> || loia::SameAs<T, RemoveMeasures> || loia::SameAs<T, SetTimeSig> ||
                        loia::SameAs<T, SetPickup> || loia::SameAs<T, GenerateExcerpts> || loia::SameAs<T, RemovePart> ||
                        loia::SameAs<T, WritePhrase>};
        },
        op);
}

// Consecutive source-only edits can share semantic preparation.
struct SourceRun {
    bool active = false;

    bool prepare(MasterScore &master, bool source_only) {
        const bool prepare = !active || !source_only || master.need_update_ticks_and_time_sig_map();
        active = source_only;
        return prepare;
    }
};

bool is_geometry_operation(const Op &op) noexcept {
    if (const auto *lock = loia::get_if<LockSystems>(&op)) {
        return !lock->unlock && lock->mode == LockSystems::Mode::CURRENT_LAYOUT;
    }
    return false;
}

bool is_incremental_allowlisted_op(const Op &op) {
    if (loia::holds_alternative<SetPitch>(op)) return true;
    if (const auto *set_prop = loia::get_if<SetProperty>(&op)) {
        if (loia::holds_alternative<AuthoredTargetRef>(set_prop->target)) return false;
        const auto pid = pid_of(set_prop->property);
        if (pid == engrave::score::Pid::END) return false;
        using engrave::score::Pid;
        if (engrave::score::property_group(pid) == engrave::score::PropertyGroup::APPEARANCE) {
            return pid == Pid::COLOR || pid == Pid::Z || pid == Pid::HEAD_GROUP || pid == Pid::HEAD_TYPE || pid == Pid::SMALL ||
                   pid == Pid::GHOST || pid == Pid::DEAD || pid == Pid::MIRROR_HEAD;
        }
        return pid == Pid::HEAD_GROUP || pid == Pid::HEAD_TYPE || pid == Pid::GHOST || pid == Pid::DEAD || pid == Pid::SMALL ||
               pid == Pid::PLAY || pid == Pid::TUNING || pid == Pid::CENT_OFFSET || pid == Pid::MIRROR_HEAD;
    }
    return false;
}

bool is_structural_changed_object(const EngravingObject &obj) noexcept {
    using engrave::score::ElementType;
    switch (obj.type()) {
        case ElementType::SCORE:
        case ElementType::PART:
        case ElementType::STAFF:
        case ElementType::LAYOUT_BREAK:
        case ElementType::TIMESIG:
        case ElementType::KEYSIG:
        case ElementType::CLEF:
        case ElementType::BAR_LINE:
        case ElementType::VBOX:
        case ElementType::HBOX:
        case ElementType::TBOX:
        case ElementType::FBOX:
        case ElementType::BEAM:
        case ElementType::TUPLET: return true;
        default: return obj.is_spanner();
    }
}

template <class T>
Result<T> in_field(Result<T> result, loia::StrView field) {
    if (result) return result;
    auto &error = result.error();
    error.message = loia::format("{}: {}", field, error.message);
    if (!error.field) error.field = loia::String(field);
    if (error.position && error.position->field.empty()) error.position->field = field;
    return result;
}

loia::Unexpected<Error> past_end(PositionError::Kind kind, loia::i32 index, loia::usize count, ErrorCode code) {
    loia::StrView noun;
    switch (kind) {
        case PositionError::Kind::MEASURE: noun = "measure"; break;
        case PositionError::Kind::STAFF: noun = "staff"; break;
        case PositionError::Kind::VOICE: noun = "voice"; break;
    }
    Error error{code, loia::format("the {} is outside the score", noun)};
    error.reason = Reason::INDEX_OUT_OF_RANGE;
    error.range = IndexRange{static_cast<IndexRange::Kind>(kind), index, count};
    error.position = PositionError{kind, {}, index, count};
    return loia::Unexpected(loia::move(error));
}
} // namespace

// Entries in disjoint spans of measure rests read the edited rhythm directly.
// In an unlinked score with no spanning dependencies, accidental repair and
// ID publication can wait for commit.
bool can_defer_note_entry(const MasterScore &master, const Batch &batch) {
    if (batch.ops.size() < 2 || !master.excerpts().empty() || !master.spanner_map().map().empty() || (batch.scope && batch.scope->excerpt))
        return false;
    const auto &state = master.normalize_state;
    if (state.dirty() || state.rebuild_midi_mapping || !state.includes_hidden_staves || master.need_update_ticks_and_time_sig_map())
        return false;
    for (const auto &op : batch.ops) {
        const auto *entry = loia::get_if<EnterNotes>(&op);
        if (!entry || !loia::holds_alternative<RelativePosition>(entry->at) || entry->pitches.size() != 1) return false;
    }
    for (const auto *staff : master.staves())
        if (staff->has_links()) return false;

    // Resolve only the prefix needed by the entry addresses. Reject invalid
    // durations, occupied measures and overlapping spans before checking the
    // rest of the score for dependencies that prevent deferral.
    loia::Vec<const engrave::score::Measure *> measures;
    auto *next = master.first_measure();

    struct EntrySpan {
        int staff;
        loia::i32 measure;
        Fraction begin;
        Fraction end;
    };

    loia::Vec<EntrySpan> spans;
    spans.reserve(batch.ops.size());
    for (const auto &op : batch.ops) {
        const auto &entry = loia::get<EnterNotes>(op);
        const auto &at = loia::get<RelativePosition>(entry.at);
        while (next && at.measure.index >= 0 && measures.size() <= static_cast<loia::usize>(at.measure.index)) {
            measures.push_back(next);
            next = next->next_measure();
        }
        if (at.measure.index < 0 || static_cast<loia::usize>(at.measure.index) >= measures.size() || at.staff < 0 ||
            static_cast<loia::usize>(at.staff) >= master.nstaves() || at.voice != 0 || at.offset.num < 0 || entry.duration.num <= 0)
            return false;
        const auto *measure = measures[at.measure.index];
        const auto offset = to_reduced_engine_fraction(at.offset);
        const auto length = to_reduced_engine_fraction(entry.duration);
        const auto onset = to_reduced_engine_fraction({measure->tick().numerator64(), measure->tick().denominator64()});
        const auto measure_length = to_reduced_engine_fraction({measure->ticks().numerator64(), measure->ticks().denominator64()});
        if (!offset || !length || !onset || !measure_length) return false;
        // Two reduced int-sized fractions add without overflowing 64-bit intermediates.
        const auto raw_rel_end = *offset + *length;
        const auto rel_end = to_reduced_engine_fraction({raw_rel_end.numerator64(), raw_rel_end.denominator64()});
        if (!rel_end || Fraction{rel_end->numerator64(), rel_end->denominator64()} >
                            Fraction{measure_length->numerator64(), measure_length->denominator64()})
            return false;
        const auto duration = engrave::score::TDuration(*length, true);
        if (!duration.is_valid() || duration.is_measure() || duration.fraction() != *length) return false;
        const auto raw_start = *onset + *offset;
        const auto start = to_reduced_engine_fraction({raw_start.numerator64(), raw_start.denominator64()});
        if (!start) return false;
        const auto raw_abs_end = *start + *length;
        const auto abs_end = to_reduced_engine_fraction({raw_abs_end.numerator64(), raw_abs_end.denominator64()});
        if (!abs_end) return false;
        const auto *staff = master.staff(at.staff);
        if (staff->time_stretch(*start) != engrave::score::Fraction(1, 1)) return false;
        const auto track = engrave::score::staff2track(at.staff, 0);
        const auto *rest = measure->find_chord_rest(measure->tick(), track);
        if (!rest || !rest->is_rest() || !rest->is_full_measure_rest()) return false;
        const auto rest_end = rest->end_tick();
        if (Fraction{rest_end.numerator64(), rest_end.denominator64()} < Fraction{abs_end->numerator64(), abs_end->denominator64()})
            return false;
        spans.push_back({at.staff,
                         at.measure.index,
                         {offset->numerator64(), offset->denominator64()},
                         {rel_end->numerator64(), rel_end->denominator64()}});
    }
    loia::sort(spans.begin(), spans.end(), [](const EntrySpan &a, const EntrySpan &b) noexcept {
        if (a.staff != b.staff) return a.staff < b.staff;
        if (a.measure != b.measure) return a.measure < b.measure;
        return a.begin < b.begin;
    });
    for (loia::usize i = 1; i < spans.size(); ++i)
        if (spans[i - 1].staff == spans[i].staff && spans[i - 1].measure == spans[i].measure && spans[i - 1].end > spans[i].begin)
            return false;
    for (auto *measure = master.first_measure(); measure; measure = measure->next_measure()) {
        if (measure->repeat_start() || measure->repeat_end()) return false;
        for (const auto &segment : measure->segments()) {
            if (!segment.is_chord_rest_type()) continue;
            for (const auto *item : segment.elist()) {
                if (!item) continue;
                if (!item->is_rest() && !item->is_chord()) return false;
                const auto *rhythm = engrave::score::to_chord_rest(item);
                if (rhythm->tuplet() || !rhythm->lyrics().empty() || rhythm->staff_move() || rhythm->stored_staff_move()) return false;
                if (!item->is_chord()) continue;
                const auto *chord = engrave::score::to_chord(item);
                if (chord->tremolo_two_chord() || !chord->grace_notes().empty()) return false;
                for (const auto *note : chord->notes())
                    if (note->tie_for() || note->tie_back() || !note->spanner_for().empty() || !note->spanner_back().empty()) return false;
            }
        }
    }

    return true;
}

Result<Target> TargetContext::property_target(const Ref &ref) const {
    if (loia::holds_alternative<MeasureIndex>(ref)) return target(ref, "target", Selector::MEASURE);
    if (loia::holds_alternative<StaffIndex>(ref)) return target(ref, "target", Selector::STAFF);
    if (loia::holds_alternative<PartIndex>(ref)) return target(ref, "target", Selector::PART);
    return target(ref, "target", Selector::ELEMENT);
}

Result<Target> TargetContext::target(const Ref &ref, loia::StrView field, Selector selector) const {
    const auto prepare = [&]() -> Result<Target> {
        if (const auto *made = loia::get_if<OpRef>(&ref)) {
            if (made->op >= op_) {
                return fail(ErrorCode::INVALID_ARGUMENT, "a reference must name an earlier operation");
            }
            return Target{*made, field};
        }
        if (const auto *part = loia::get_if<PartIndex>(&ref)) {
            if (selector != Selector::PART || part->index < 0)
                return fail(ErrorCode::INVALID_ARGUMENT, "expected a nonnegative part selector in a part field");
            return Target{*part, field};
        }
        if (const auto *element = loia::get_if<ElementAt>(&ref)) {
            if (selector != Selector::POSITION && selector != Selector::ELEMENT && selector != Selector::NOTE &&
                selector != Selector::CHORD && selector != Selector::CHORD_REST)
                return fail(ErrorCode::INVALID_ARGUMENT, "an element selector is not accepted here");
            const auto &at = element->at;
            if (at.measure.index < 0 || at.staff < 0 || at.voice < 0 || at.offset.num < 0 || !to_reduced_engine_fraction(at.offset))
                return fail(ErrorCode::INVALID_ARGUMENT, "invalid measure, staff, voice or offset");
            if ((element->note_index && *element->note_index < 0) || (element->index && *element->index < 0))
                return fail(ErrorCode::INVALID_ARGUMENT, "indices must be nonnegative");
            if (element->note_index && element->pitch)
                return fail(ErrorCode::INVALID_ARGUMENT, "note index and pitch are mutually exclusive");
            const bool note = element->type && (*element->type == "note" || *element->type == "Note");
            if ((element->note_index || element->pitch || note) &&
                ((element->type && !note) || (selector != Selector::NOTE && selector != Selector::ELEMENT)))
                return fail(ErrorCode::INVALID_ARGUMENT, "a note selector requires a note target");
            if ((element->type && !note && selector != Selector::ELEMENT) || (element->index && (!element->type || note)))
                return fail(ErrorCode::INVALID_ARGUMENT, "an occurrence index requires a marking type on an element target");
            if (selector == Selector::POSITION) return Target{at, field};
            return Target{.ref = *element, .field = field, .selector = selector};
        }
        if (const auto *index = loia::get_if<MeasureIndex>(&ref)) {
            if (selector != Selector::MEASURE) return fail(ErrorCode::INVALID_ARGUMENT, "a measure index is not accepted here");
            if (index->index < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the measure index must be nonnegative");
            return Target{*index, field};
        }
        if (const auto *index = loia::get_if<StaffIndex>(&ref)) {
            if (selector != Selector::STAFF) return fail(ErrorCode::INVALID_ARGUMENT, "a staff index is not accepted here");
            if (index->index < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            return Target{*index, field};
        }
        if (const auto *position = loia::get_if<RelativePosition>(&ref)) {
            if (selector != Selector::POSITION) return fail(ErrorCode::INVALID_ARGUMENT, "a relative position is not accepted here");
            if (position->measure.index < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the measure index must be nonnegative");
            if (position->staff < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            if (position->voice < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the voice index must be nonnegative");
            if (position->offset.num < 0 || !to_reduced_engine_fraction(position->offset))
                return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                              .message = "offset must be a nonnegative fraction representable by the engine",
                                              .reason = Reason::UNREPRESENTABLE_TIME});
            return Target{*position, field};
        }
        if (const auto *address = loia::get_if<Address>(&ref)) {
            if (selector == Selector::MEASURE || selector == Selector::STAFF || selector == Selector::PART)
                return fail(ErrorCode::INVALID_ARGUMENT, "an address cannot name a measure, staff or part");
            const auto *segment = loia::get_if<SegmentAddress>(address);
            if (!segment) {
                if (const auto *spanner_segment = loia::get_if<SpannerSegmentAddress>(address)) {
                    const auto spanner = resolve(source_, spanner_segment->spanner);
                    if (!spanner) return loia::Unexpected(spanner.error());
                    if (!spanner->object->is_spanner())
                        return fail(ErrorCode::INVALID_ARGUMENT, "a spanner segment address names a spanner");
                    if (spanner_segment->index < 0 ||
                        static_cast<loia::usize>(spanner_segment->index) >=
                            engrave::score::spanner_segment_bound(*engrave::score::to_spanner(spanner->object)))
                        return fail(ErrorCode::STALE_HANDLE, "the requested segment is outside the spanner");
                } else {
                    const auto found = resolve(source_, *address);
                    if (!found) return loia::Unexpected(found.error());
                }
                return fail(ErrorCode::INVALID_ARGUMENT, "layout builds this element; it cannot be edited");
            }
            if (auto valid = validate_segment_address(*segment); !valid) return loia::Unexpected(valid.error());
            if (segment->staff < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            if (segment->voice < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the voice index must be nonnegative");
            if (static_cast<loia::usize>(segment->voice) >= engrave::score::voices)
                return past_end(PositionError::Kind::VOICE, segment->voice, engrave::score::voices, ErrorCode::INVALID_ARGUMENT);
            const auto measure = segment_measure(source_, *segment);
            if (!measure) return loia::Unexpected(measure.error());
            if (auto allowed = check_scope(**measure); !allowed) return loia::Unexpected(allowed.error());
            return Target{*segment, field};
        }
        if (loia::holds_alternative<AuthoredTargetRef>(ref)) {
            return fail(ErrorCode::INVALID_ARGUMENT, "an authored target reference is only accepted for property reads and edits");
        }
        const auto id = loia::get<ElementId>(ref);
        const auto found = resolve(source_, id);
        if (!found) return loia::Unexpected(found.error());
        if (auto allowed = check_scope(*found->object); !allowed) return loia::Unexpected(allowed.error());
        return Target{id, field, found->object, epoch_, source_.eid_register()->handle_of(found->object)};
    };
    return in_field(prepare(), field);
}

Result<Target> TargetContext::position_target(const EditAddress &at, bool chord_rest_only) const {
    if (const auto *relative = loia::get_if<RelativePosition>(&at)) return target(*relative, "at", Selector::POSITION);
    const auto &address = loia::get<Address>(at);
    const auto *segment = loia::get_if<SegmentAddress>(&address);
    if (!segment || (chord_rest_only && segment->kind != "ChordRest"))
        return fail(ErrorCode::INVALID_ARGUMENT,
                    chord_rest_only ? "at: a ChordRest segment address is required" : "at: a segment address is required");
    return target(address, "at");
}

Result<Target> TargetContext::position_target(const EntryAddress &at) const {
    return loia::visit([this](const auto &value) { return position_target(EditAddress{value}, true); }, at);
}

Result<Target> TargetContext::target(const MarkAnchor &anchor, loia::StrView field, Selector selector) const {
    Result<Target> made = Target{};
    if (anchor.grace && anchor.grace->chord) {
        made = target(Ref{*anchor.grace->chord}, field, selector);
    } else if (anchor.event) {
        made = target(Ref{*anchor.event}, field, selector);
        if (made) made->grace = anchor.grace;
    } else {
        // A read leaves the staff or voice at -1 where the mark has none; such a mark sits on the first.
        const auto &at = anchor.at;
        if (at.offset.num < 0 || !to_reduced_engine_fraction(at.offset))
            return in_field(Result<Target>(fail(ErrorCode::INVALID_ARGUMENT, "invalid offset")), field);
        made = Target{.ref = MeasurePosition{at.measure, loia::max(at.staff, 0), loia::max(at.voice, 0), at.offset},
                      .field = field,
                      .grace = anchor.grace};
    }
    if (made) made->note = anchor.note;
    return made;
}

Result<EngravingObject *> TargetContext::narrowed(const Target &target, EngravingObject *object) const {
    if (!target.grace || !object) return object;
    if (!object->is_chord()) return fail(ErrorCode::EDIT_REJECTED, "a grace attachment requires a principal chord");
    const auto *chord = engrave::score::to_chord(object);
    int ordinal = 0;
    for (auto *grace : target.grace->after ? chord->grace_notes_after() : chord->grace_notes_before())
        if (ordinal++ == target.grace->ordinal) return grace;
    return fail(ErrorCode::EDIT_REJECTED, "the requested grace chord is missing on that side");
}

Result<void> TargetContext::check_scope(const EngravingObject &object) const {
    if (scoped_score_ && object.score() != scoped_score_)
        return fail(ErrorCode::INVALID_ARGUMENT, "the operand belongs to a different score than the batch scope");
    return {};
}

Result<engrave::score::Measure *> TargetContext::measure_at(MeasureIndex index, const engrave::score::Score *ordinal_score) {
    const auto &score = target_score(ordinal_score);
    auto &measures = measures_[&score];
    const auto ordinal = static_cast<loia::usize>(index.index);
    while (measures.size() <= ordinal) {
        auto *next = measures.empty() ? score.first_measure() : measures.back()->next_measure();
        if (!next) return past_end(PositionError::Kind::MEASURE, index.index, measures.size(), ErrorCode::EDIT_REJECTED);
        measures.push_back(next);
    }
    return measures[ordinal];
}

Result<Position> TargetContext::position(const Target &target) {
    const auto locate = [&]() -> Result<Position> {
        if (const auto *address = loia::get_if<SegmentAddress>(&target.ref)) {
            const auto measure = segment_measure(source_, *address);
            if (!measure) return loia::Unexpected(measure.error());
            if (auto allowed = check_scope(**measure); !allowed) return loia::Unexpected(allowed.error());
            if ((*measure)->score()->read_only() || id_class(**measure) == IdClass::LAYOUT)
                return fail(ErrorCode::INVALID_ARGUMENT, "the measure cannot be edited");
            if (const auto staves = (*measure)->score()->nstaves(); static_cast<loia::usize>(address->staff) >= staves)
                return past_end(PositionError::Kind::STAFF, address->staff, staves, ErrorCode::INVALID_ARGUMENT);
            return Position{*address, *measure};
        }

        RelativePosition relative;
        Result<engrave::score::Measure *> measure = nullptr;
        if (const auto *named = loia::get_if<MeasurePosition>(&target.ref)) {
            relative = {{}, named->staff, named->voice, named->offset};
            const auto found = resolve(source_, named->measure);
            if (!found) return loia::Unexpected(found.error());
            if (!found->object->is_measure()) return fail(ErrorCode::INVALID_ARGUMENT, "the position must name a measure");
            if (auto allowed = check_scope(*found->object); !allowed) return loia::Unexpected(allowed.error());
            if (found->object->score()->read_only()) return fail(ErrorCode::INVALID_ARGUMENT, "the measure cannot be edited");
            measure = engrave::score::to_measure(found->object);
        } else {
            relative = loia::get<RelativePosition>(target.ref);
            measure = measure_at(relative.measure);
        }
        if (!measure) return loia::Unexpected(measure.error());
        if (const auto staves = (*measure)->score()->nstaves(); static_cast<loia::usize>(relative.staff) >= staves)
            return past_end(PositionError::Kind::STAFF, relative.staff, staves, ErrorCode::EDIT_REJECTED);
        if (static_cast<loia::usize>(relative.voice) >= engrave::score::voices)
            return past_end(PositionError::Kind::VOICE, relative.voice, engrave::score::voices, ErrorCode::EDIT_REJECTED);
        const auto length = (*measure)->ticks();
        if (relative.offset >= Fraction{length.numerator64(), length.denominator64()})
            return fail(ErrorCode::EDIT_REJECTED, "offset must fall within the measure's duration");
        const auto start = (*measure)->tick();
        const auto onset = to_reduced_engine_fraction({start.numerator64(), start.denominator64()});
        if (!onset)
            return loia::Unexpected(Error{.code = ErrorCode::EDIT_REJECTED,
                                          .message = "the measure's start cannot be represented by the engine",
                                          .reason = Reason::UNREPRESENTABLE_TIME});
        // Two reduced int-sized fractions can be added with the engine's 64-bit intermediates.
        const auto sum = *onset + *to_reduced_engine_fraction(relative.offset);
        const auto tick = to_reduced_engine_fraction({sum.numerator64(), sum.denominator64()});
        if (!tick)
            return loia::Unexpected(Error{.code = ErrorCode::EDIT_REJECTED,
                                          .message = "offset produces an unrepresentable score position",
                                          .reason = Reason::UNREPRESENTABLE_TIME});
        return Position{
            {from_engine((*measure)->eid()), relative.staff, relative.voice, {tick->numerator64(), tick->denominator64()}, "ChordRest"},
            *measure};
    };
    auto result = in_field(locate(), target.field);
    if (!result) {
        if (const auto *p = loia::get_if<RelativePosition>(&target.ref))
            result.error().at = engrave::Position{{}, p->offset, p->staff, p->voice, p->measure.index};
        if (const auto *p = loia::get_if<MeasurePosition>(&target.ref))
            result.error().at = engrave::Position{p->measure, p->offset, p->staff, p->voice};
    }
    return result;
}

Result<engrave::score::Segment *> TargetContext::segment(const Position &position, const Target &target, bool allow_missing) const {
    const auto locate = [&]() -> Result<engrave::score::Segment *> {
        const bool relative = !loia::holds_alternative<SegmentAddress>(target.ref);
        bool ambiguous = false;
        auto *segment = find_segment(*position.measure, position.address, &ambiguous);
        if (ambiguous)
            return fail(ErrorCode::EDIT_REJECTED, loia::format("more than one {} segment matches this onset", position.address.kind));
        if (!segment) {
            if (allow_missing) return nullptr;
            auto error = missing_segment(position.address);
            if (relative) error.code = ErrorCode::EDIT_REJECTED;
            return loia::Unexpected(loia::move(error));
        }
        if (id_class(*segment) == IdClass::LAYOUT)
            return fail(ErrorCode::INVALID_ARGUMENT, "layout builds this element; it cannot be edited");
        return segment;
    };
    return in_field(locate(), target.field);
}

Result<SegmentTrack> TargetContext::segment_track(const Target &target) {
    const auto at = position(target);
    if (!at) return loia::Unexpected(at.error());
    const auto found = segment(*at, target);
    if (!found) return loia::Unexpected(found.error());
    return SegmentTrack{*found, engrave::score::staff2track(at->address.staff, at->address.voice)};
}

Result<engrave::score::ChordRest *> TargetContext::chord_rest_at(const Target &target) {
    EngravingObject *item = nullptr;
    if (target.is_position()) {
        const auto at = segment_track(target);
        if (!at) return loia::Unexpected(at.error());
        item = at->segment->element(at->track);
    } else {
        const auto found = object(target);
        if (!found) return loia::Unexpected(found.error());
        item = *found;
        if (item->is_note()) item = engrave::score::to_note(item)->chord();
    }
    if (item && item->is_chord_rest()) {
        const auto found = in_field(narrowed(target, item), target.field);
        if (!found) return loia::Unexpected(found.error());
        return engrave::score::to_chord_rest(*found);
    }
    const auto code = target.is_position() ? ErrorCode::EDIT_REJECTED : ErrorCode::INVALID_ARGUMENT;
    return fail(code, loia::format("{}: a chord or rest is required at the requested position", target.field));
}

Result<EngravingObject *> TargetContext::object(const Target &target, engrave::score::Score *ordinal_score) {
    if (target.is_position()) {
        const auto found = segment_track(target);
        if (!found) return loia::Unexpected(found.error());
        return found->segment;
    }
    const auto locate = [&]() -> Result<EngravingObject *> {
        if (const auto *part = loia::get_if<PartIndex>(&target.ref)) {
            const auto &parts = target_score(ordinal_score).parts();
            if (static_cast<loia::usize>(part->index) >= parts.size())
                return fail(ErrorCode::EDIT_REJECTED, "part index outside the score");
            return parts[part->index];
        }
        if (const auto *element = loia::get_if<ElementAt>(&target.ref)) {
            const auto measure = measure_at(element->at.measure);
            if (!measure) return loia::Unexpected(measure.error());
            return element_at(**measure, *element, target.selector, target.pitch_mode);
        }
        if (const auto *measure = loia::get_if<MeasureIndex>(&target.ref)) {
            const auto found = measure_at(*measure, ordinal_score);
            if (!found) return loia::Unexpected(found.error());
            return *found;
        }
        if (const auto *staff = loia::get_if<StaffIndex>(&target.ref)) {
            const auto &score = target_score();
            if (static_cast<loia::usize>(staff->index) >= score.nstaves())
                return past_end(PositionError::Kind::STAFF, staff->index, score.nstaves(), ErrorCode::EDIT_REJECTED);
            return score.staves()[staff->index];
        }
        if (const auto *made = loia::get_if<OpRef>(&target.ref)) {
            const auto &list = created_[made->op];
            if (made->item >= list.size()) {
                return fail(ErrorCode::INVALID_ARGUMENT, "the earlier operation did not create the requested element");
            }
            EngravingObject *object = source_.eid_register()->live_item(list[made->item]);
            if (!object) {
                return fail(ErrorCode::STALE_HANDLE, "the element created by the earlier operation is no longer part of the score");
            }
            return object;
        }
        if (target.epoch == epoch_) {
            if (auto *object = source_.eid_register()->live_item(target.handle)) return object;
            return fail(ErrorCode::STALE_HANDLE, "the prepared source element is no longer live");
        }
        const auto again = resolve(source_, loia::get<ElementId>(target.ref));
        if (!again) return loia::Unexpected(again.error());
        return again->object;
    };
    auto found = locate();
    if (found) found = narrowed(target, *found);
    if (found) {
        if (auto allowed = check_scope(**found); !allowed) found = loia::Unexpected(allowed.error());
    }
    if (!found) {
        if (const auto *element = loia::get_if<ElementAt>(&target.ref)) {
            const auto &at = element->at;
            found.error().at = engrave::Position{{}, at.offset, at.staff, at.voice, at.measure.index};
        }
    }
    return in_field(loia::move(found), target.field);
}

Result<ScoreSel> TargetContext::style_selection(const loia::Optional<ScoreSel> &selection) const {
    if (scope_ && selection && selection->excerpt != scope_->excerpt)
        return fail(ErrorCode::INVALID_ARGUMENT, "score: the style selection conflicts with the batch scope");
    return selection ? *selection : scope_.value_or(ScoreSel{});
}

static auto checked_score(auto &master, const ScoreSel &selection) -> decltype(select_score(master, selection)) {
    auto selected = select_score(master, selection);
    if (!selected) return selected;
    if (selection.excerpt && (*selected)->is_master()) return fail(ErrorCode::INVALID_ARGUMENT, "the selection must identify an excerpt");
    if ((*selected)->read_only()) return fail(ErrorCode::INVALID_ARGUMENT, "the selected score is read-only");
    return selected;
}

Result<const engrave::score::Score *> TargetContext::score(const ScoreSel &selection) const { return checked_score(source_, selection); }

Result<engrave::score::Score *> EditContext::score(const ScoreSel &selection) const { return checked_score(master_, selection); }

void EditContext::created(EngravingObject *object) {
    created_[op_].push_back(object ? master_.eid_register()->enroll(*object) : engrave::score::SourceHandle{});
}

void EditContext::repitched(EngravingObject &note) { repitched_.push_back(master_.eid_register()->enroll(note)); }

void EditContext::prepare_semantics() {
    bool pending = false;
    for (auto *score : master_.score_list_view()) {
        const auto &state = score->normalize_state;
        pending |=
            state.dirty() || state.rebuild_midi_mapping || !state.includes_hidden_staves || score->need_update_ticks_and_time_sig_map();
    }
    if (!pending) return;
    // Mid-batch steps only recompute pure derived state; destructive repairs
    // (such as lyric melisma cleanup and signature relocation) wait for commit.
    engrave::score::derive_state(master_, {.include_hidden_staves = true});
    // Derived-state updates can change anchor ticks or accidentals; resolve
    // earlier targets again.
    ++epoch_;
    assign_missing_ids(master_);
}

Result<Step> EditContext::prepare_op(const Op &op) {
    return loia::visit(
        [this](const auto &value) -> Result<Step> {
            if (scope_ && scope_->excerpt && requires_master_score(value))
                return fail(ErrorCode::INVALID_ARGUMENT, "scope: this operation requires the master score");
            return prepare(*this, value);
        },
        op);
}

namespace {
// Swaps in the scope and the OpRef numbering of a composite operation's sub-operations.
struct NestedScope {
    loia::Optional<ScoreSel> &scope;
    engrave::score::Score *&scoped_score;
    loia::Vec<loia::Vec<engrave::score::SourceHandle>> &created;
    loia::usize &op;
    loia::Optional<ScoreSel> outer_scope = scope;
    engrave::score::Score *outer_score = scoped_score;
    loia::Vec<loia::Vec<engrave::score::SourceHandle>> outer_created = loia::move(created);
    loia::usize outer_op = op;
    bool keep = false;

    // Restores the enclosing operation and, once every sub-operation ran, hands it what they created.
    ~NestedScope() {
        auto nested = loia::move(created);
        scope = loia::move(outer_scope);
        scoped_score = outer_score;
        created = loia::move(outer_created);
        op = outer_op;
        if (!keep) return;
        for (auto &list : nested) created[op].append_range(list.as_span());
    }
};
} // namespace

Result<EditContext::Nested> EditContext::prepare_nested(const ScoreSel &selection, loia::Span<const Op> ops) {
    if (scope_ && scope_->excerpt != selection.excerpt)
        return fail(ErrorCode::INVALID_ARGUMENT, "score: the selection conflicts with the batch scope");
    auto selected = in_field(score(selection), "scope");
    if (!selected) return loia::Unexpected(selected.error());
    NestedScope nesting{scope_, scoped_score_, created_, op_};
    scope_ = selection;
    scoped_score_ = *selected;
    created_.clear();
    created_.resize(ops.size());
    Nested nested{.score = selection};
    nested.steps.reserve(ops.size());
    for (loia::usize i = 0; i < ops.size(); ++i) {
        op_ = i;
        auto step = prepare_op(ops[i]);
        if (!step) {
            step.error().op_index = i;
            return loia::Unexpected(loia::move(step.error()));
        }
        nested.steps.push_back(loia::move(*step));
        nested.policies.push_back(operation_policy(ops[i]));
    }
    return nested;
}

Result<void> EditContext::run_nested(Nested &nested) {
    NestedScope nesting{scope_, scoped_score_, created_, op_};
    scope_ = nested.score;
    created_.clear();
    created_.resize(nested.steps.size());
    SourceRun run;
    for (loia::usize i = 0; i < nested.steps.size(); ++i) {
        op_ = i;
        const auto policy = nested.policies[i];
        if (run.prepare(master_, policy.source_only) && i) prepare_semantics();
        auto selected = in_field(score(nested.score), "scope");
        Result<void> applied = selected ? Result<void>{} : Result<void>(loia::Unexpected(selected.error()));
        if (selected) {
            scoped_score_ = *selected;
            if (policy.classified) engrave::score::begin_classified_edit(master_);
            applied = nested.steps[i](*this);
            if (policy.classified) engrave::score::end_classified_edit(master_);
        }
        if (!applied) {
            applied.error().op_index = i;
            return applied;
        }
        if (policy.changes_measures) measures_.clear();
        ++epoch_;
    }
    nesting.keep = true;
    return {};
}

BatchGuard::BatchGuard(Document &document) : document_(document), context_(*DocAccess::impl(document).master) {
    context_.document_ = &DocAccess::impl(document);
}

Result<void> BatchGuard::admit(loia::Optional<loia::u64> expected_revision) const {
    const auto &document = DocAccess::impl(document_);
    if (document.poisoned) return fail(ErrorCode::POISONED, "restore a checkpoint or reopen the document before editing");
    if (expected_revision && *expected_revision != document.revision)
        return fail(ErrorCode::REVISION_CONFLICT,
                    loia::format("the document is at revision {}, not {}", document.revision, *expected_revision));
    const auto &master = context_.master();
    if (master.read_only() || master.is_layout_locked() || master.mutation_session()->is_active())
        return loia::Unexpected(
            Error{.code = ErrorCode::EDIT_REJECTED, .message = "the score cannot be edited now", .reason = Reason::LOCK_CONFLICT});
    return {};
}

Result<loia::Vec<Step>> BatchGuard::prepare_batch(const Batch &batch) {
    engrave::score::LayoutReadBarrier barrier;
    context_.scope_ = batch.scope;
    if (batch.scope) {
        auto selected = in_field(context_.score(*batch.scope), "scope");
        if (!selected) return loia::Unexpected(selected.error());
        context_.scoped_score_ = *selected;
    }
    context_.created_.clear();
    context_.created_.resize(batch.ops.size());
    policies_.clear();
    policies_.reserve(batch.ops.size());
    geometry_op_.clear();
    geometry_op_.reserve(batch.ops.size());
    incremental_allowlisted_ = !batch.ops.empty();
    for (const auto &op : batch.ops) {
        policies_.push_back(operation_policy(op));
        geometry_op_.push_back(is_geometry_operation(op));
        incremental_allowlisted_ &= is_incremental_allowlisted_op(op);
    }
    loia::Vec<Step> steps;
    steps.reserve(batch.ops.size());
    for (loia::usize i = 0; i < batch.ops.size(); ++i) {
        context_.op_ = i;
        auto step = context_.prepare_op(batch.ops[i]);
        if (!step) {
            auto error = loia::move(step.error());
            error.op_index = i;
            return loia::Unexpected(loia::move(error));
        }
        steps.push_back(loia::move(*step));
    }
    defer_note_entry_ = can_defer_note_entry(context_.master(), batch);
    return steps;
}

Result<EditResult> BatchGuard::run(loia::Vec<Step> steps) {
    if (auto admitted = admit({}); !admitted) return loia::Unexpected(admitted.error());
    policies_.clear();
    geometry_op_.clear();
    incremental_allowlisted_ = false;
    context_.created_.clear();
    context_.created_.resize(steps.size());
    return execute(steps.as_span(), EditMode::Prefix);
}

// Mix steps only stage values in EditContext. Discarding the guard rolls back
// the entire batch without opening a DOM mutation session or taking an ID diff.
Result<EditResult> BatchGuard::execute_mix(loia::Vec<Step> steps, EditMode mode) {
    auto &document = DocAccess::impl(document_);
    if (document.revision == loia::max_value<loia::u64>()) return fail(ErrorCode::RESOURCE_LIMIT, "document revision exhausted");
    engrave::score::LayoutReadBarrier barrier;
    EditResult result{.revision = document.revision};
    for (loia::usize i = 0; i < steps.size(); ++i) {
        context_.op_ = i;
        if (auto applied = steps[i](context_); !applied) {
            applied.error().op_index = i;
            result.rejection = BatchRejection{i, loia::move(applied.error())};
            if (mode == EditMode::Atomic) {
                result.applied = 0;
                return result;
            }
            break;
        }
        ++result.applied;
    }
    if (context_.mixes_) {
        document.mixes = loia::move(*context_.mixes_);
        ++document.mix_generation;
        result.revision = ++document.revision;
    }
    result.ops.resize(result.applied);
    return result;
}

// The journal publishes only operations that preserve every input of
// rhythmverify::emit_row. A pending derive/repair pass can invalidate that
// argument or change target resolution before the first operation.
bool can_use_edit_journal(MasterScore &master, const Batch &batch) {
    auto *session = master.mutation_session();
    if (master.normalize_tracking.force_full || session->is_cleanup_deferred() || session->detached().has_sources() ||
        session->detached().has_layout() || !session->detached().mstaves().empty())
        return false;
    for (const auto *score : master.score_list_view()) {
        const auto &state = score->normalize_state;
        if (state.running || state.dirty() || state.repair_dirty() || state.rebuild_midi_mapping || !state.includes_hidden_staves ||
            score->need_update_ticks_and_time_sig_map())
            return false;
    }

    // Only staged_colour supports a live OpRef. A lyric lane can create
    // multiple items, at most one per input byte.
    const auto independent = [&](const Ref &ref) {
        const auto *made = loia::get_if<OpRef>(&ref);
        if (!made) return true;
        if (made->op >= batch.ops.size()) return false;
        if (const auto *lane = loia::get_if<AddLyrics>(&batch.ops[made->op])) return made->item >= lane->text.size();
        return made->item > 0;
    };
    bool break_seen = false;
    bool pitches_only = true;
    bool lyric_seen = false;
    for (const auto &op : batch.ops) {
        if (const auto *pitch = loia::get_if<SetPitch>(&op)) {
            // A previous ottava/style or a derived reordering of a chord can
            // change pitch conversion and ordinal selection.
            if (!pitches_only || !independent(pitch->note)) return false;
            if (&op != &batch.ops.front()) {
                const auto *id = loia::get_if<ElementId>(&pitch->note);
                if (!id) return false;
                const auto found = resolve(master, *id);
                if (!found || !found->object || !found->object->is_note()) return false;
            }
            continue;
        }
        pitches_only = false;
        if (const auto *change = loia::get_if<SetLayoutBreak>(&op)) {
            if (break_seen || !independent(change->measure) || (change->kind != "line" && change->kind != "page")) return false;
            break_seen = true;
            continue;
        }
        if (const auto *lyrics = loia::get_if<AddLyrics>(&op)) {
            if (lyric_seen || !independent(lyrics->at)) return false;
            lyric_seen = true;
            continue;
        }
        if (const auto *tempo = loia::get_if<SetTempo>(&op)) {
            if (!tempo->bpm || tempo->text || tempo->follow_text || !tempo->props.empty()) return false;
            continue;
        }
        if (const auto *mark = loia::get_if<AddMark>(&op)) {
            if (!mark->props.empty()) return false;
            if ((mark->start && !independent(*mark->start)) || (mark->end && !independent(*mark->end))) return false;
            const auto &body = mark->mark.body;
            if (loia::holds_alternative<LyricMark>(body)) {
                if (lyric_seen) return false;
                lyric_seen = true;
            } else if (!loia::holds_alternative<DynamicMark>(body) && !loia::holds_alternative<ArticulationMark>(body) &&
                       !loia::holds_alternative<FermataMark>(body) && !loia::holds_alternative<TextMark>(body) &&
                       !loia::holds_alternative<SlurMark>(body) && !loia::holds_alternative<HairpinMark>(body) &&
                       !loia::holds_alternative<OttavaMark>(body) && !loia::holds_alternative<PedalMark>(body) &&
                       !loia::holds_alternative<TextLineMark>(body))
                return false;
            continue;
        }
        if (const auto *line = loia::get_if<AddSpanner>(&op)) {
            if (!line->props.empty() || !independent(line->start) || !independent(line->end)) return false;
            continue;
        }
        if (const auto *line = loia::get_if<AddSpannerToBarEnd>(&op)) {
            if (!line->props.empty() || !independent(line->start) || !independent(line->end.measure)) return false;
            continue;
        }
        if (loia::holds_alternative<SetStyle>(op) || loia::holds_alternative<SetScoreInfo>(op)) continue;
        const auto property = [&](const auto &change) {
            using engrave::score::Pid;
            if (!independent(change.target)) {
                const auto &made = loia::get<OpRef>(change.target);
                if (made.item || batch.scope || pid_of(change.property) != Pid::COLOR) return false;
            }
            if (const auto *at = loia::get_if<ElementAt>(&change.target); at && (&op != &batch.ops.front() || at->type)) return false;
            const auto pid = pid_of(change.property);
            return pid == Pid::COLOR || pid == Pid::VISIBLE || pid == Pid::Z || pid == Pid::OFFSET || pid == Pid::AUTOPLACE ||
                   pid == Pid::MIN_DISTANCE || pid == Pid::PLACEMENT || pid == Pid::USER_LEN || pid == Pid::SPACE || pid == Pid::SLUR_UOFF4;
        };
        if (const auto *set = loia::get_if<SetProperty>(&op)) {
            if (!property(*set)) return false;
        } else if (const auto *reset = loia::get_if<ResetProperty>(&op)) {
            if (!property(*reset)) return false;
        } else
            return false;
    }
    return true;
}

loia::Optional<Result<EditResult>> BatchGuard::try_journal(const Batch &batch, loia::Vec<Step> &steps) {
    auto &master = context_.master();
    if (!can_use_edit_journal(master, batch)) return loia::nullopt;
    EditJournal journal;
    journal.publications.reserve(steps.size());
    journal.created_types.resize(steps.size(), engrave::score::ElementType::INVALID);
    bool staged_annotation = false;
    {
        engrave::score::LayoutReadBarrier barrier;
        for (loia::usize i = 0; i < steps.size(); ++i) {
            context_.op_ = i;
            context_.journal_ = &journal;
            auto staged = steps[i](context_);
            context_.journal_ = nullptr;
            if (journal.fallback) return loia::nullopt;
            if (!staged) {
                if (staged_annotation && staged.error().reason == Reason::STALE_SEGMENT) return loia::nullopt;
                auto error = loia::move(staged.error());
                error.op_index = i;
                return Result<EditResult>(EditResult{.rejection = BatchRejection{i, loia::move(error)}, .revision = document_.revision()});
            }
            if (journal.publications.size() != i + 1) loia::panic("missing edit publication");
            if (loia::holds_alternative<AddMark>(batch.ops[i]) || loia::holds_alternative<SetTempo>(batch.ops[i]) ||
                loia::holds_alternative<AddLyrics>(batch.ops[i]))
                staged_annotation = true;
        }
    }
    // Replay resolved writes in order through the normal session. In particular,
    // note_change must see the old pitch, even after repeated writes to a lane.
    journal.notes.rollback();
    return execute(steps.as_span(), EditMode::Atomic, &journal);
}

Result<EditResult> BatchGuard::execute(loia::Span<Step> steps, EditMode mode, EditJournal *validated) {
    auto &document = DocAccess::impl(document_);
    EditResult result{.revision = document.revision};
    if (steps.empty()) return result;
    if (document.revision == loia::max_value<loia::u64>()) return fail(ErrorCode::RESOURCE_LIMIT, "document revision exhausted");
    auto &master = context_.master();
    auto *session = master.mutation_session();
    auto &registry = *master.eid_register();
    registry.begin_id_diff();

    struct DiffScope {
        engrave::score::EIDRegister &registry;

        ~DiffScope() { registry.end_id_diff(); }
    } diff_scope{registry};

    loia::Vec<loia::usize> applied_ops;
    applied_ops.reserve(steps.size());
    result.ops.resize(steps.size());
    loia::Optional<Error> failure;
    const auto close_failed_batch = [&] {
        if (mode == EditMode::Atomic) {
            session->end_for_rollback();
            return;
        }
        const bool changed = master.cmd_state().mutation_count != 0;
        document.poisoned = changed;
        if (changed) {
            ++document.revision;
            ++document.geometry_generation;
            master.invalidate_repeat_list();
        }
        session->end(true);
    };
    const auto report_failure = [&](Error error) -> Result<EditResult> {
        error.poisoned = document.poisoned;
        error.applied_ops = loia::move(applied_ops);
        return loia::Unexpected(loia::move(error));
    };

    session->begin();
    SourceRun run;
    for (loia::usize i = 0; i < steps.size(); ++i) {
        loia::Optional<engrave::score::LayoutReadBarrier> barrier;
        if (!(i < geometry_op_.size() && geometry_op_[i])) barrier.emplace();
        context_.op_ = i;
        const auto policy = i < policies_.size() ? policies_[i] : OperationPolicy{};
        if (run.prepare(master, policy.source_only) && (!defer_note_entry_ || master.need_update_ticks_and_time_sig_map())) {
            context_.prepare_semantics();
            defer_note_entry_ = false;
        }
        const auto marking = master.cmd_state().mutation_count;
        if (!validated && context_.scope_) {
            auto selected = in_field(context_.score(*context_.scope_), "scope");
            if (!selected)
                failure = loia::move(selected.error());
            else
                context_.scoped_score_ = *selected;
        }
        if (!failure) {
            const bool classified = policy.classified;
            if (classified) engrave::score::begin_classified_edit(master);
            if (validated)
                validated->publications[i](context_);
            else if (auto applied = steps[i](context_); !applied)
                failure = loia::move(applied.error());
            if (classified) engrave::score::end_classified_edit(master);
        }
        if (failure) {
            failure->op_index = i;
            if (mode == EditMode::Prefix && master.cmd_state().mutation_count == marking) {
                result.rejection = BatchRejection{i, loia::move(*failure)};
                failure.reset();
            }
            break;
        }
        if (policy.changes_measures) context_.measures_.clear();
        applied_ops.push_back(i);
        ++context_.epoch_;
    }
    if (!failure) {
        context_.op_ = steps.size();
        loia::Expected<void, loia::String> prepared;
        if (validated)
            session->prepare_rhythm_neutral_commit();
        else
            prepared = session->prepare_commit();
        if (!prepared) {
            failure = Error{ErrorCode::EDIT_REJECTED, loia::format("the engine refused to commit the batch: {}", prepared.error())};
        } else {
            assign_missing_ids(master);
            result.diagnostics.append_range(context_.diagnostics_.as_span());
            warn_mismatched_ties(master, context_.repitched_, result.diagnostics);
            for (const auto &drop : session->dropped_overrides) {
                result.dropped_overrides.push_back({from_engine(drop.owner), loia::u32(drop.key.role), drop.key.ordinal, drop.key.direction,
                                                    drop.key.subordinal, loia::i32(drop.pid)});
                result.diagnostics.push_back(
                    {Severity::WARNING, loia::format("Dropped an incompatible override of '{}' on {}",
                                                     engrave::score::property_name(drop.pid), drop.owner.to_string())});
            }
            auto diff = batch_id_diff(master);
            result.created = loia::move(diff.created);
            result.removed = loia::move(diff.removed);
            result.replaced = loia::move(diff.replaced);
            for (loia::usize i = 0; i < steps.size(); ++i)
                for (auto handle : context_.created_[i]) {
                    const auto *object = master.eid_register()->live_item(handle);
                    result.ops[i].created.push_back(object && takes_id(*object) && object->eid().is_valid() ?
                                                        loia::Optional<ElementId>(from_engine(object->eid())) :
                                                        loia::nullopt);
                }
            const bool changed = master.cmd_state().mutation_count != 0;
            const auto start = master.cmd_state().start_tick();
            const auto end = master.cmd_state().end_tick();
            auto fp_start = start;
            auto fp_end = end;
            if (fp_start < engrave::score::Fraction(0, 1) || fp_end < engrave::score::Fraction(0, 1)) {
                const auto &ch = master.cmd_state().changes;
                if (ch.tick_from >= 0 && ch.tick_to >= ch.tick_from) {
                    fp_start = engrave::score::Fraction::from_ticks(ch.tick_from);
                    fp_end = engrave::score::Fraction::from_ticks(ch.tick_to);
                }
            }
            bool structural = !incremental_allowlisted_ || fp_start < engrave::score::Fraction(0, 1) ||
                              fp_end < engrave::score::Fraction(0, 1) || fp_end < fp_start;
            if (!structural) {
                for (const auto *obj : master.cmd_state().changes.changed_objects) {
                    if (obj && is_structural_changed_object(*obj)) {
                        structural = true;
                        break;
                    }
                }
            }
            loia::Expected<void, loia::String> committed;
            if (validated)
                session->publish_prepared();
            else
                committed = session->commit_prepared();
            if (!committed) {
                failure = Error{ErrorCode::EDIT_REJECTED, loia::format("the engine refused to commit the batch: {}", committed.error())};
            } else {
                if (changed || context_.mixes_) ++document.revision;
                if (changed) {
                    ++document.geometry_generation;
                    document.record_edit_footprint(fp_start, fp_end, structural);
                }
                if (context_.mixes_) {
                    ++document.mix_generation;
                    document.mixes = loia::move(*context_.mixes_);
                }
                if (changed) {
                    auto &selected = context_.scoped_score_ ? *context_.scoped_score_ : static_cast<engrave::score::Score &>(master);
                    int first = 0, last = -1, index = 0;
                    for (auto *m = selected.first_measure(); m; m = m->next_measure(), ++index) {
                        if (m->end_tick() <= start) first = index + 1;
                        if (end.numerator64() >= 0 && m->tick() > end) break;
                        last = index;
                    }
                    result.findings = source_findings(selected, first, last);
                }
                result.applied = applied_ops.size();
                result.ops.resize(result.applied);
                result.revision = document.revision;
                return result;
            }
        }
    }
    close_failed_batch();
    return report_failure(loia::move(*failure));
}
}} // namespace engrave::api
