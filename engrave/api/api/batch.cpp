module engrave.internal;

import loia;
import engrave.engraving.dom;
import engrave.engraving.editing;

namespace engrave { namespace api {
namespace {
using engrave::score::EngravingObject;
using engrave::score::MasterScore;
using engrave::score::MScore;
using engrave::score::MsError;
using engrave::score::Note;
using engrave::score::Tie;

bool engine_failed(const MasterScore &master) {
    const auto &state = master.cmd_state();
    return state.error != MsError::MS_NO_ERROR && !state.error_is_warning;
}

bool engine_warned(const MasterScore &master) {
    const auto &state = master.cmd_state();
    return state.error != MsError::MS_NO_ERROR && state.error_is_warning;
}

loia::String id_text(const EngravingObject &object) {
    return object.eid().is_valid() ? to_string(from_engine(object.eid())) : loia::String("(no id)");
}

// SetPitch moves only the note it names, so pairing a tie's ends is left to the
// rest of the batch. A tie still joining two pitches when the batch ends stays
// in the score, but MusicXML and 4.70 exports cannot keep it.
void warn_mismatched_ties(MasterScore &master, const loia::Vec<engrave::score::SourceHandle> &notes, loia::Vec<Diagnostic> &out) {
    loia::Vec<const Tie *> reported;
    for (const auto handle : notes) {
        const EngravingObject *object = master.eid_register()->live_item(handle);
        if (!object || !object->is_note()) continue;
        const Note *note = engrave::score::to_note(object);
        for (const Tie *tie : loia::Array{note->tie_back(), note->tie_for()}) {
            if (!tie || !tie->start_note() || !tie->end_note() || tie->start_note()->ppitch() == tie->end_note()->ppitch()) continue;
            const bool duplicate = loia::any_of(reported.begin(), reported.end(), [&](const Tie *prev) {
                return prev == tie || (prev->has_links() && prev->link_group_id() == tie->link_group_id());
            });
            if (duplicate) continue;
            reported.push_back(tie);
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

// Note, rhythm and property operations whose source mutations are classified
// per object for scoped normalization. Every other operation keeps the
// whole-score invalidation of its layout requests.
template <class Op>
constexpr bool classified_operation = loia::SameAs<Op, EnterNotes> || loia::SameAs<Op, EnterDrums> || loia::SameAs<Op, SetPitch> ||
                                      loia::SameAs<Op, SetDuration> || loia::SameAs<Op, Remove> || loia::SameAs<Op, AddGraceChord> ||
                                      loia::SameAs<Op, SetProperty> || loia::SameAs<Op, ResetProperty> || loia::SameAs<Op, Add>;

template <class T>
Result<T> in_field(Result<T> result, loia::StrView field) {
    if (result) return result;
    auto &error = result.error();
    error.message = loia::format("{}: {}", field, error.message);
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
    Error error{code, loia::format("the score has no {} at index {}", noun, index)};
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

Result<Target> EditContext::property_target(const Ref &ref) const {
    if (loia::holds_alternative<MeasureIndex>(ref)) return target(ref, "target", Selector::MEASURE);
    if (loia::holds_alternative<StaffIndex>(ref)) return target(ref, "target", Selector::STAFF);
    if (loia::holds_alternative<PartIndex>(ref)) return target(ref, "target", Selector::PART);
    return target(ref, "target", Selector::ELEMENT);
}

Result<Target> EditContext::target(const Ref &ref, loia::StrView field, Selector selector) const {
    const auto prepare = [&]() -> Result<Target> {
        if (const auto *made = loia::get_if<OpRef>(&ref)) {
            if (made->op >= op_) {
                return fail(ErrorCode::INVALID_ARGUMENT,
                            loia::format("an OpRef names operation {}, which does not run before this one", made->op));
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
                return fail(ErrorCode::INVALID_ARGUMENT, "offset must be a nonnegative fraction representable by the engine");
            return Target{*position, field};
        }
        if (const auto *address = loia::get_if<Address>(&ref)) {
            if (selector == Selector::MEASURE || selector == Selector::STAFF)
                return fail(ErrorCode::INVALID_ARGUMENT, "an address cannot name a measure or staff");
            const auto *segment = loia::get_if<SegmentAddress>(address);
            if (!segment) {
                if (const auto *spanner_segment = loia::get_if<SpannerSegmentAddress>(address)) {
                    const auto spanner = resolve(master_, spanner_segment->spanner);
                    if (!spanner) return loia::Unexpected(spanner.error());
                    if (!spanner->object->is_spanner())
                        return fail(ErrorCode::INVALID_ARGUMENT, "a spanner segment address names a spanner");
                    if (auto *score = spanner->object->score()) score->ensure_layout();
                    const auto found = resolve_spanner_segment(master_, *spanner_segment);
                    if (!found) return loia::Unexpected(found.error());
                } else {
                    const auto found = resolve(master_, *address);
                    if (!found) return loia::Unexpected(found.error());
                }
                return fail(ErrorCode::INVALID_ARGUMENT, "layout builds this element; it cannot be edited");
            }
            if (auto valid = validate_segment_address(*segment); !valid) return loia::Unexpected(valid.error());
            if (segment->staff < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the staff index must be nonnegative");
            if (segment->voice < 0) return fail(ErrorCode::INVALID_ARGUMENT, "the voice index must be nonnegative");
            if (static_cast<loia::usize>(segment->voice) >= engrave::score::voices)
                return past_end(PositionError::Kind::VOICE, segment->voice, engrave::score::voices, ErrorCode::INVALID_ARGUMENT);
            const auto measure = segment_measure(master_, *segment);
            if (!measure) return loia::Unexpected(measure.error());
            if (auto allowed = check_scope(**measure); !allowed) return loia::Unexpected(allowed.error());
            return Target{*segment, field};
        }
        const auto id = loia::get<ElementId>(ref);
        const auto found = resolve(master_, id);
        if (!found) return loia::Unexpected(found.error());
        if (auto allowed = check_scope(*found->object); !allowed) return loia::Unexpected(allowed.error());
        return Target{id, field, found->object, epoch_, master_.eid_register()->handle_of(found->object)};
    };
    return in_field(prepare(), field);
}

Result<Target> EditContext::position_target(const EditAddress &at, bool chord_rest_only) const {
    if (const auto *relative = loia::get_if<RelativePosition>(&at)) return target(*relative, "at", Selector::POSITION);
    const auto &address = loia::get<Address>(at);
    const auto *segment = loia::get_if<SegmentAddress>(&address);
    if (!segment || (chord_rest_only && segment->kind != "ChordRest"))
        return fail(ErrorCode::INVALID_ARGUMENT,
                    chord_rest_only ? "at: a ChordRest segment address is required" : "at: a segment address is required");
    return target(address, "at");
}

Result<Target> EditContext::position_target(const EntryAddress &at) const {
    return loia::visit([this](const auto &value) { return position_target(EditAddress{value}, true); }, at);
}

Result<void> EditContext::check_scope(const EngravingObject &object) const {
    if (scoped_score_ && object.score() != scoped_score_)
        return fail(ErrorCode::INVALID_ARGUMENT, "the operand belongs to a different score than the batch scope");
    return {};
}

Result<engrave::score::Measure *> EditContext::measure_at(MeasureIndex index) const {
    auto &score = scoped_score_ ? *scoped_score_ : master_;
    auto *measure = score.first_measure();
    for (loia::i32 i = 0; measure && i < index.index; ++i) measure = measure->next_measure();
    if (measure) return measure;
    return past_end(PositionError::Kind::MEASURE, index.index, score.nmeasures(), ErrorCode::EDIT_REJECTED);
}

Result<Position> EditContext::position(const Target &target) const {
    const auto locate = [&]() -> Result<Position> {
        if (const auto *address = loia::get_if<SegmentAddress>(&target.ref)) {
            const auto measure = segment_measure(master_, *address);
            if (!measure) return loia::Unexpected(measure.error());
            if (auto allowed = check_scope(**measure); !allowed) return loia::Unexpected(allowed.error());
            if ((*measure)->score()->read_only() || id_class(**measure) == IdClass::LAYOUT)
                return fail(ErrorCode::INVALID_ARGUMENT, "the measure cannot be edited");
            if (const auto staves = (*measure)->score()->nstaves(); static_cast<loia::usize>(address->staff) >= staves)
                return past_end(PositionError::Kind::STAFF, address->staff, staves, ErrorCode::INVALID_ARGUMENT);
            return Position{*address, *measure};
        }

        const auto &relative = loia::get<RelativePosition>(target.ref);
        const auto measure = measure_at(relative.measure);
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
        if (!onset) return fail(ErrorCode::EDIT_REJECTED, "the measure's tick cannot be represented by the engine");
        // Two reduced int-sized fractions can be added with the engine's 64-bit intermediates.
        const auto sum = *onset + *to_reduced_engine_fraction(relative.offset);
        const auto tick = to_reduced_engine_fraction({sum.numerator64(), sum.denominator64()});
        if (!tick) return fail(ErrorCode::EDIT_REJECTED, "offset produces an unrepresentable score tick");
        return Position{
            {from_engine((*measure)->eid()), relative.staff, relative.voice, {tick->numerator64(), tick->denominator64()}, "ChordRest"},
            *measure};
    };
    return in_field(locate(), target.field);
}

Result<engrave::score::Segment *> EditContext::segment(const Position &position, const Target &target, bool allow_missing) const {
    const auto locate = [&]() -> Result<engrave::score::Segment *> {
        const bool relative = loia::holds_alternative<RelativePosition>(target.ref);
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

Result<SegmentTrack> EditContext::segment_track(const Target &target) const {
    const auto at = position(target);
    if (!at) return loia::Unexpected(at.error());
    const auto found = segment(*at, target);
    if (!found) return loia::Unexpected(found.error());
    return SegmentTrack{*found, engrave::score::staff2track(at->address.staff, at->address.voice)};
}

Result<engrave::score::ChordRest *> EditContext::chord_rest_at(const Target &target) const {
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
    if (item && item->is_chord_rest()) return engrave::score::to_chord_rest(item);
    const auto code = target.is_position() ? ErrorCode::EDIT_REJECTED : ErrorCode::INVALID_ARGUMENT;
    return fail(code, loia::format("{}: a chord or rest is required at the requested position", target.field));
}

Result<EngravingObject *> EditContext::object(const Target &target) const {
    if (target.is_position()) {
        const auto found = segment_track(target);
        if (!found) return loia::Unexpected(found.error());
        return found->segment;
    }
    const auto locate = [&]() -> Result<EngravingObject *> {
        if (const auto *part = loia::get_if<PartIndex>(&target.ref)) {
            const auto &parts = (scoped_score_ ? *scoped_score_ : master_).parts();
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
            const auto found = measure_at(*measure);
            if (!found) return loia::Unexpected(found.error());
            return *found;
        }
        if (const auto *staff = loia::get_if<StaffIndex>(&target.ref)) {
            auto &score = scoped_score_ ? *scoped_score_ : master_;
            if (static_cast<loia::usize>(staff->index) >= score.nstaves())
                return past_end(PositionError::Kind::STAFF, staff->index, score.nstaves(), ErrorCode::EDIT_REJECTED);
            return score.staff(staff->index);
        }
        if (const auto *made = loia::get_if<OpRef>(&target.ref)) {
            const auto &list = created_[made->op];
            if (made->item >= list.size()) {
                return fail(ErrorCode::INVALID_ARGUMENT,
                            loia::format("operation {} created {} element(s), not {}", made->op, list.size(), made->item + 1));
            }
            EngravingObject *object = master_.eid_register()->live_item(list[made->item]);
            if (!object) {
                return fail(ErrorCode::STALE_HANDLE,
                            loia::format("element {} of operation {} is no longer part of the score", made->item, made->op));
            }
            return object;
        }
        if (target.epoch == epoch_) {
            if (auto *object = master_.eid_register()->live_item(target.handle)) return object;
            return fail(ErrorCode::STALE_HANDLE, "the prepared source element is no longer live");
        }
        const auto again = resolve(master_, loia::get<ElementId>(target.ref));
        if (!again) return loia::Unexpected(again.error());
        return again->object;
    };
    auto found = locate();
    if (found) {
        if (auto allowed = check_scope(**found); !allowed) found = loia::Unexpected(allowed.error());
    }
    return in_field(loia::move(found), target.field);
}

Result<ScoreSel> EditContext::style_selection(const loia::Optional<ScoreSel> &selection) const {
    if (scope_ && selection && selection->excerpt != scope_->excerpt)
        return fail(ErrorCode::INVALID_ARGUMENT, "score: the style selection conflicts with the batch scope");
    return selection ? *selection : scope_.value_or(ScoreSel{});
}

Result<engrave::score::Score *> EditContext::score(const ScoreSel &selection) const {
    auto selected = select_score(master_, selection);
    if (!selected) return selected;
    if (selection.excerpt && (*selected)->is_master()) return fail(ErrorCode::INVALID_ARGUMENT, "the selection must identify an excerpt");
    if ((*selected)->read_only()) return fail(ErrorCode::INVALID_ARGUMENT, "the selected score is read-only");
    return selected;
}

void EditContext::created(EngravingObject *object) {
    created_[op_].push_back(object ? master_.eid_register()->enroll(*object) : engrave::score::SourceHandle{});
}

void EditContext::repitched(EngravingObject &note) { repitched_.push_back(master_.eid_register()->enroll(note)); }

void EditContext::prepare_semantics() {
    bool pending = false;
    for (auto *score : master_.score_list()) {
        const auto &state = score->normalize_state;
        pending |=
            state.dirty() || state.rebuild_midi_mapping || !state.includes_hidden_staves || score->need_update_ticks_and_time_sig_map();
    }
    if (!pending) return;
    engrave::score::normalize_document(master_, {.include_hidden_staves = true});
    // Repairs can add/remove semantic children or change direct source anchors,
    // so earlier targets must be resolved again.
    ++epoch_;
    assign_missing_ids(master_);
}

BatchGuard::BatchGuard(Document &document) : document_(document), context_(*DocAccess::impl(document).master) {}

Result<void> BatchGuard::admit(loia::Optional<loia::u64> expected_revision) const {
    const auto &document = DocAccess::impl(document_);
    if (document.poisoned) return fail(ErrorCode::POISONED, "restore_checkpoint or reopen the document before editing");
    if (expected_revision && *expected_revision != document.revision)
        return fail(ErrorCode::REVISION_CONFLICT,
                    loia::format("the document is at revision {}, not {}", document.revision, *expected_revision));
    const auto &master = context_.master();
    if (master.read_only() || master.cmd_state().locked() || master.mutation_session()->is_active())
        return fail(ErrorCode::EDIT_REJECTED, "the score cannot be edited now");
    return {};
}

Result<loia::Vec<Step>> BatchGuard::prepare_batch(const Batch &batch) {
    context_.scope_ = batch.scope;
    if (batch.scope) {
        auto selected = in_field(context_.score(*batch.scope), "scope");
        if (!selected) return loia::Unexpected(selected.error());
        context_.scoped_score_ = *selected;
    }
    context_.created_.clear();
    context_.created_.resize(batch.ops.size());
    classified_.clear();
    classified_.reserve(batch.ops.size());
    for (const auto &op : batch.ops)
        classified_.push_back(
            loia::visit([](const auto &value) { return classified_operation<loia::remove_cvref_t<decltype(value)>>; }, op));
    loia::Vec<Step> steps;
    steps.reserve(batch.ops.size());
    for (loia::usize i = 0; i < batch.ops.size(); ++i) {
        context_.op_ = i;
        auto step = loia::visit(
            [this](const auto &op) -> Result<Step> {
                if (context_.scope_ && context_.scope_->excerpt && requires_master_score(op))
                    return fail(ErrorCode::INVALID_ARGUMENT, "scope: this operation requires the master score");
                return prepare(context_, op);
            },
            batch.ops[i]);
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
    classified_.clear();
    context_.created_.clear();
    context_.created_.resize(steps.size());
    return execute(loia::move(steps), EditMode::Prefix);
}

Result<EditResult> BatchGuard::execute(loia::Vec<Step> steps, EditMode mode) {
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
            master.cmd_state().clear_error();
            return;
        }
        const bool changed = master.cmd_state().mutation_count != 0;
        document.poisoned = changed;
        if (changed) {
            ++document.revision;
            master.invalidate_repeat_list();
        }
        session->end(true);
        master.cmd_state().clear_error();
    };
    const auto report_failure = [&](Error error) -> Result<EditResult> {
        error.poisoned = document.poisoned;
        error.applied_ops = loia::move(applied_ops);
        return loia::Unexpected(loia::move(error));
    };
    const auto check_engine = [&](loia::Optional<loia::usize> op) {
        if (engine_failed(master))
            failure = Error{ErrorCode::EDIT_REJECTED,
                            loia::format("the engine refused it: {}", MScore::error_to_string(master.cmd_state().error)), op};
        else if (engine_warned(master))
            result.diagnostics.push_back({Severity::WARNING, loia::String(MScore::error_to_string(master.cmd_state().error))});
        master.cmd_state().clear_error();
        return !failure;
    };

    struct RhythmViolation {
        loia::String key;
        loia::String message;
    };

    const auto collect_measure_violations = [](loia::usize score_idx, const engrave::score::Score &score,
                                               const engrave::score::Measure &bar, loia::Vec<RhythmViolation> &out) {
        using engrave::score::Fraction;
        using engrave::score::SegmentType;
        const auto bar_start = bar.tick();
        const auto bar_len = bar.ticks();
        const auto bar_end = bar.end_tick();
        const auto add = [&](loia::String key, loia::StrView message) { out.push_back({loia::move(key), loia::String(message)}); };
        if (bar_len.numerator64() <= 0 || bar_len.denominator64() <= 0 || bar_end != bar_start + bar_len) {
            add(loia::format("bar:{}:{}/{}:{}/{}:len", score_idx, bar_start.numerator64(), bar_start.denominator64(), bar_len.numerator64(),
                             bar_len.denominator64()),
                "measure has a non-positive or inconsistent length");
            return;
        }
        if (const auto *next = bar.next_measure(); next && next->tick() != bar_end) {
            add(loia::format("bar:{}:{}/{}:{}/{}:contig", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                             bar_end.numerator64(), bar_end.denominator64()),
                "adjacent measures are not contiguous");
        }
        const auto ntracks = score.ntracks();
        loia::Vec<Fraction> track_end(ntracks);
        for (auto &end : track_end) end = bar_start;
        loia::Vec<loia::u8> track_seen(ntracks);
        loia::HashSet<const engrave::score::Tuplet *> tuplets;
        for (const auto *seg = bar.first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
            const auto seg_tick = seg->tick();
            if (seg_tick < bar_start || seg_tick >= bar_end) {
                add(loia::format("seg:{}:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                                 seg_tick.numerator64(), seg_tick.denominator64()),
                    "chord or rest segment falls outside its measure");
                continue;
            }
            for (const auto *item : seg->elist()) {
                if (!item || !item->is_chord_rest()) continue;
                const auto *cr = engrave::score::to_chord_rest(item);
                const auto track = cr->track();
                if (track >= ntracks) {
                    add(loia::format("cr:{}:{}/{}:{}:track", score_idx, bar_start.numerator64(), bar_start.denominator64(), track),
                        "chord or rest track is outside the score");
                    continue;
                }
                const auto written = cr->ticks();
                const auto actual = cr->actual_ticks();
                const auto cr_end = cr->end_tick();
                if (written.numerator64() <= 0 || actual.numerator64() <= 0) {
                    add(loia::format("cr:{}:{}/{}:{}:nonpos:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                     seg_tick.numerator64(), seg_tick.denominator64()),
                        "chord or rest has a non-positive duration");
                    continue;
                }
                if (cr_end <= seg_tick || cr_end > bar_end) {
                    add(loia::format("cr:{}:{}/{}:{}:bounds:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                                     track, seg_tick.numerator64(), seg_tick.denominator64(), cr_end.numerator64(), cr_end.denominator64()),
                        "chord or rest extends beyond its measure");
                }
                if (track_seen[track] && seg_tick < track_end[track]) {
                    add(loia::format("cr:{}:{}/{}:{}:overlap:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                                     track, seg_tick.numerator64(), seg_tick.denominator64(), track_end[track].numerator64(),
                                     track_end[track].denominator64()),
                        "overlapping chords or rests in the same voice");
                }
                if (engrave::score::track2voice(track) == 0 && seg_tick > track_end[track]) {
                    add(loia::format("cr:{}:{}/{}:{}:v0gap:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                                     track, track_end[track].numerator64(), track_end[track].denominator64(), seg_tick.numerator64(),
                                     seg_tick.denominator64()),
                        "primary voice has an uncovered gap in its measure");
                }
                if (cr->is_rest() && cr->is_full_measure_rest() && !cr->tuplet() && actual != bar_len) {
                    add(loia::format("cr:{}:{}/{}:{}:fmr:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                     actual.numerator64(), actual.denominator64()),
                        "full-measure rest does not match its measure's actual length");
                }
                for (const auto *tup = cr->tuplet(); tup; tup = tup->tuplet()) {
                    tuplets.insert(tup);
                    const auto tup_start = tup->tick();
                    const auto tup_actual = tup->actual_ticks();
                    if (tup_actual.numerator64() <= 0) continue;
                    const auto tup_end = tup_start + tup_actual;
                    if (seg_tick < tup_start || cr_end > tup_end) {
                        add(loia::format("tup:{}:{}/{}:{}:member:{}/{}:{}/{}", score_idx, bar_start.numerator64(),
                                         bar_start.denominator64(), track, seg_tick.numerator64(), seg_tick.denominator64(),
                                         cr_end.numerator64(), cr_end.denominator64()),
                            "tuplet member falls outside its tuplet");
                    }
                }
                track_seen[track] = 1;
                track_end[track] = cr_end;
            }
        }
        for (const auto *tup : tuplets) {
            const auto tup_start = tup->tick();
            const auto tup_actual = tup->actual_ticks();
            const auto track = tup->track();
            if (tup_actual.numerator64() <= 0) {
                add(loia::format("tup:{}:{}/{}:{}:nonpos:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 tup_start.numerator64(), tup_start.denominator64()),
                    "tuplet has a non-positive duration");
                continue;
            }
            const auto tup_end = tup_start + tup_actual;
            if (tup_start < bar_start || tup_end > bar_end) {
                add(loia::format("tup:{}:{}/{}:{}:bounds:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 tup_start.numerator64(), tup_start.denominator64(), tup_end.numerator64(), tup_end.denominator64()),
                    "tuplet extends beyond its measure");
            }
            struct Span {
                Fraction start;
                Fraction end;
            };
            loia::Vec<Span> spans;
            spans.reserve(tup->elements().size());
            bool bad_member = false;
            for (const auto *member : tup->elements()) {
                if (!member) {
                    bad_member = true;
                    continue;
                }
                const auto m_start = member->tick();
                const auto m_actual = member->actual_ticks();
                if (m_actual.numerator64() <= 0) {
                    bad_member = true;
                    continue;
                }
                spans.push_back({m_start, m_start + m_actual});
            }
            loia::sort(spans.begin(), spans.end(),
                       [](const Span &a, const Span &b) noexcept { return a.start < b.start || (a.start == b.start && a.end < b.end); });
            Fraction cursor = tup_start;
            bool complete = !bad_member && !spans.empty();
            for (const auto &span : spans) {
                if (span.start != cursor || span.end > tup_end) {
                    complete = false;
                    break;
                }
                cursor = span.end;
            }
            if (!complete || cursor != tup_end) {
                add(loia::format("tup:{}:{}/{}:{}:coverage:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                                 track, tup_start.numerator64(), tup_start.denominator64(), tup_end.numerator64(), tup_end.denominator64()),
                    "tuplet members do not contiguously cover their tuplet");
            }
        }
        for (loia::usize staff = 0; staff < score.nstaves(); ++staff) {
            const auto track = engrave::score::staff2track(staff, 0);
            if (!track_seen[track] || track_end[track] != bar_end) {
                add(loia::format("v0:{}:{}/{}:{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 track_end[track].numerator64(), track_end[track].denominator64()),
                    "primary voice does not fill its measure");
            }
        }
    };
    const auto collect_all_violations = [&]() {
        loia::Vec<RhythmViolation> violations;
        const auto scores = master.score_list();
        for (loia::usize s = 0; s < scores.size(); ++s) {
            for (const auto *bar = scores[s]->first_measure(); bar; bar = bar->next_measure()) {
                collect_measure_violations(s, *scores[s], *bar, violations);
            }
        }
        return violations;
    };
    loia::HashSet<loia::String> preexisting_violations;
    for (auto &violation : collect_all_violations()) preexisting_violations.insert(loia::move(violation.key));
    const auto check_rhythm_integrity = [&]() -> loia::Optional<loia::String> {
        if (master.cmd_state().mutation_count == 0) return loia::nullopt;
        for (auto &violation : collect_all_violations()) {
            if (!preexisting_violations.contains(violation.key)) return loia::move(violation.message);
        }
        return loia::nullopt;
    };

    session->begin();
    for (loia::usize i = 0; i < steps.size(); ++i) {
        context_.op_ = i;
        if (!defer_note_entry_ || master.need_update_ticks_and_time_sig_map()) {
            context_.prepare_semantics();
            defer_note_entry_ = false;
        }
        const auto marking = master.cmd_state().mutation_count;
        if (context_.scope_) {
            auto selected = in_field(context_.score(*context_.scope_), "scope");
            if (!selected)
                failure = loia::move(selected.error());
            else
                context_.scoped_score_ = *selected;
        }
        if (!failure) {
            const bool classified = i < classified_.size() && classified_[i];
            if (classified) engrave::score::begin_classified_edit(master);
            if (auto applied = steps[i](context_); !applied) failure = loia::move(applied.error());
            if (classified) engrave::score::end_classified_edit(master);
        }
        if (failure) {
            failure->op_index = i;
        }
        if (!failure) check_engine(i);
        if (failure) {
            if (mode == EditMode::Prefix && master.cmd_state().mutation_count == marking) {
                result.rejection = BatchRejection{i, loia::move(*failure)};
                failure.reset();
                master.cmd_state().clear_error();
            }
            break;
        }
        applied_ops.push_back(i);
        ++context_.epoch_;
    }
    if (!failure) {
        context_.op_ = steps.size();
        if (auto prepared = session->prepare_commit(); !prepared) {
            failure = Error{ErrorCode::EDIT_REJECTED, loia::format("the engine refused to commit the batch: {}", prepared.error())};
        } else if (auto integrity = check_rhythm_integrity()) {
            failure = Error{ErrorCode::EDIT_REJECTED, loia::format("the edit broke measure rhythm integrity: {}", *integrity)};
        } else if (check_engine({})) {
            assign_missing_ids(master);
            result.diagnostics.append_range(context_.diagnostics_.as_span());
            warn_mismatched_ties(master, context_.repitched_, result.diagnostics);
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
            if (auto committed = session->commit_prepared(); !committed) {
                failure = Error{ErrorCode::EDIT_REJECTED, loia::format("the engine refused to commit the batch: {}", committed.error())};
            } else {
                if (changed) ++document.revision;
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
