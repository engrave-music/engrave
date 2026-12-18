module engrave.api.internal;

import loia;
import engrave.score.dom;
import engrave.score.editing;
import engrave.score.types;

namespace engrave::api {
namespace {

using Tick = engrave::score::Fraction;
using engrave::score::Measure;
using engrave::score::Staff;
using engrave::score::TDuration;

constexpr int shortest_denominator = 1024;

struct PhraseLocation {
    loia::usize lane;
    loia::Optional<loia::usize> item;
    loia::Optional<loia::usize> member;

    loia::String prefix() const {
        auto text = loia::format("lane {}", lane);
        if (item) loia::format_to(text, ", item {}", *item);
        if (member) loia::format_to(text, ", member {}", *member);
        return text + ": ";
    }
};

loia::Unexpected<Error> invalid(loia::String message, Reason reason = Reason::PHRASE_SYNTAX) {
    return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT, .message = loia::move(message), .reason = reason});
}

Fraction public_fraction(Tick tick) {
    tick.reduce();
    return {tick.numerator64(), tick.denominator64()};
}

loia::Optional<Tick> as_tick(Fraction value) {
    if (value.den <= 0 || value.num < 0) return loia::nullopt;
    const auto divisor = loia::gcd(value.num, value.den);
    value.num /= divisor;
    value.den /= divisor;
    if (value.num > loia::max_value<int>() || value.den > loia::max_value<int>()) return loia::nullopt;
    return Tick(static_cast<int>(value.num), static_cast<int>(value.den));
}

// Engine comparisons multiply the terms, so reduce and fit each intermediate
// into int before using it as an operand again.
loia::Optional<Tick> checked_tick(Tick tick) { return as_tick(public_fraction(tick)); }

loia::Unexpected<Error> invalid_tick() {
    return invalid("the position or duration exceeds the engine's fraction range", Reason::UNREPRESENTABLE_TIME);
}

loia::Optional<Tick> written_duration(Fraction value) {
    const auto duration = as_tick(value);
    if (!duration || duration->is_zero() || shortest_denominator % duration->denominator() != 0) return loia::nullopt;
    return duration;
}

Result<Pitch> lane_pitch(const EntryPitch &entry, const Staff &staff, Tick tick, PitchDomain domain) {
    const auto *spelled = loia::get_if<SpelledPitch>(&entry);
    if (!spelled) return invalid("a pitched staff requires a spelled pitch");
    return entry_pitch(Pitch{.spelled = *spelled}, staff, tick, domain);
}

// One entry per note when any note carries an attribute; none otherwise.
loia::Vec<NoteAttrs> note_attrs(const loia::Vec<PhraseNote> &notes) {
    loia::Vec<NoteAttrs> attrs;
    if (loia::all_of(notes.begin(), notes.end(), [](const PhraseNote &note) { return note.attrs == NoteAttrs{}; })) return attrs;
    attrs.reserve(notes.size());
    for (const auto &note : notes) attrs.push_back(note.attrs);
    return attrs;
}

Result<DrumKey> entry_drum(const EntryPitch &entry, const engrave::score::Drumset &kit) {
    const auto *drum = loia::get_if<DrumKey>(&entry);
    if (!drum) return invalid("a drumset staff requires a drum key");
    if (!engrave::score::pitch_is_valid(drum->key) || !kit.is_valid(drum->key))
        return invalid(loia::format("key {} is absent from the staff's drumset", drum->key));
    return *drum;
}

bool is_after_grace(GraceKind kind) {
    return kind == GraceKind::Grace8After || kind == GraceKind::Grace16After || kind == GraceKind::Grace32After;
}

struct Cursor {
    const Measure *measure;
    Tick tick;
};

struct EventSpan {
    Cursor end;
    Tick last_measure_start;
};

struct ChordRefs {
    Tick end;
    loia::Vec<int> keys;
    loia::Vec<OpRef> ties;
    loia::Vec<OpRef> incoming;
    loia::usize entry_op;
    PhraseLocation location;
};

struct Rhythm {
    engrave::score::track_idx_t track;
    Tick start;
    ChordRefs chord;
};

struct RemovedTupletInfo {
    ElementId eid;
    engrave::score::track_idx_t track = 0;
    Tick start;
    Tick end;
    PhraseLocation location;
    int staff_index = 0;
    loia::i32 printed_bar = 0;
    loia::i32 physical_measure = 0;
};

struct PhraseBatch {
    loia::Vec<Op> ops;
    loia::Vec<PhraseLocation> locations;
    // AddTie needs both notes on the same physical track.
    loia::Vec<Rhythm> rhythms;
    loia::HashSet<const engrave::score::Tuplet *> removed_tuplets;
    loia::Vec<RemovedTupletInfo> removed_tuplet_infos;

    loia::usize append(Op op, const PhraseLocation &location) {
        const auto index = ops.size();
        ops.push_back(loia::move(op));
        locations.push_back(location);
        return index;
    }

    Result<void> add_ties(const engrave::score::Score &score) {
        loia::sort(rhythms.begin(), rhythms.end(),
                   [](const Rhythm &a, const Rhythm &b) noexcept { return a.track != b.track ? a.track < b.track : a.start < b.start; });
        for (auto it = rhythms.begin(); it != rhythms.end(); ++it) {
            const auto &chord = it->chord;
            for (const auto &dest : chord.incoming) {
                const auto key = chord.keys[dest.item - 1];
                if (it != rhythms.begin() && (it - 1)->track == it->track && (it - 1)->chord.end == it->start) {
                    const auto &prev = (it - 1)->chord;
                    auto match = loia::find(prev.keys.begin(), prev.keys.end(), key);
                    if (match == prev.keys.end()) return invalid(chord.location.prefix() + "the preceding event lacks the tied pitch");
                    const OpRef source{prev.entry_op, static_cast<loia::usize>(match - prev.keys.begin()) + 1};
                    if (!loia::any_of(prev.ties.begin(), prev.ties.end(), [&](const auto &tie) { return tie.item == source.item; }))
                        append(AddTie{source, dest}, chord.location);
                    continue;
                }
                auto *measure = score.tick2measure(it->start);
                if (measure && measure->tick() == it->start) measure = measure->prev_measure();
                engrave::score::Note *source = nullptr;
                if (measure) {
                    for (auto *seg : measure->segments_view(engrave::score::SegmentType::CHORD_REST)) {
                        if (seg->tick() >= it->start) break;
                        auto *item = seg->element(it->track);
                        if (!item || !item->is_chord()) continue;
                        auto *prior = engrave::score::to_chord(item);
                        if (prior->end_tick() == it->start) source = prior->find_note(key);
                    }
                }
                if (!source) return invalid(chord.location.prefix() + "tie_from_prev needs a contiguous preceding note of the same pitch");
                append(AddTie{from_engine(source->eid()), dest}, chord.location);
            }
            if (chord.ties.empty()) continue;
            const auto next = it + 1;
            if (next == rhythms.end() || next->track != it->track || next->start != chord.end) {
                auto *following = score.find_cr(chord.end, it->track);
                if (!following || !following->is_chord() || following->tick() != chord.end)
                    return invalid(chord.location.prefix() + "a tie needs a next contiguous chord on the same track");
                for (const auto &source : chord.ties) {
                    auto *note = engrave::score::to_chord(following)->find_note(chord.keys[source.item - 1]);
                    if (!note) return invalid(chord.location.prefix() + "the next chord has no note of the same pitch");
                    append(AddTie{source, from_engine(note->eid())}, chord.location);
                }
                continue;
            }
            for (const auto &source : chord.ties) {
                const auto key = chord.keys[source.item - 1];
                const auto &keys = next->chord.keys;
                const auto match = loia::find(keys.begin(), keys.end(), key);
                if (match == keys.end()) return invalid(chord.location.prefix() + "the next chord has no note of the same pitch");
                append(AddTie{source, OpRef{next->chord.entry_op, static_cast<loia::usize>(match - keys.begin()) + 1}}, chord.location);
            }
        }
        return {};
    }

    void label(Error &error) const {
        if (!error.op_index || *error.op_index >= ops.size()) return;
        const auto index = *error.op_index;
        // Phrase markings are appended as a contiguous suffix after lane edits and ties.
        const auto prefix = index < locations.size() ? locations[index].prefix() : loia::format("markings[{}]: ", index - locations.size());
        error.message = prefix + error.message;
    }
};

struct LaneBuilder {
    const Staff &staff;
    int staff_index;
    int voice;
    PitchDomain domain;
    Cursor cursor;
    PhraseBatch &batch;
    PhraseLocation location;
    bool replace_tuplets = false;

    SegmentAddress address() const {
        return {from_engine(cursor.measure->eid()), staff_index, voice, public_fraction(cursor.tick), "ChordRest"};
    }

    Result<void> check_context_change(Tick from, Tick to) const {
        const auto *origin = staff.origin_part(from);
        const auto &instruments = origin->instruments();
        const auto change = instruments.upper_bound(from.ticks());
        if (change != instruments.end() && public_fraction(Tick::from_ticks((*change).first)) < public_fraction(to))
            return invalid("an event cannot sustain across an instrument change inside a measure");
        if (staff.part()->is_shared_part()) {
            for (const auto &[tick, state] : engrave::score::to_shared_part(staff.part())->authored_states()) {
                const auto position = public_fraction(tick);
                if (public_fraction(from) < position && position < public_fraction(to) && staff.origin_part(tick) != origin)
                    return invalid("an event cannot sustain across a staff-sharing change inside a measure");
            }
        }
        const auto *meter = staff.next_time_sig(from + Tick::eps());
        if (meter && public_fraction(meter->tick()) < public_fraction(to))
            return invalid("an event cannot sustain across a meter change inside a measure");
        return {};
    }

    Result<EventSpan> advance(Tick length, bool drums, const Tick &ratio) const {
        auto end = cursor;
        while (end.measure) {
            if (staff.is_tab_staff(end.tick) || staff.is_drum_staff(end.tick) != drums)
                return invalid("the event crosses a change in staff type");
            const auto start = end.tick;
            const auto boundary = checked_tick(end.measure->end_tick());
            const auto room = boundary ? checked_tick(*boundary - start) : loia::nullopt;
            const auto room_written =
                room ? engrave::score::written_duration_from_elapsed(engrave::score::ElapsedDuration{*room}, nullptr, staff, start) :
                       loia::nullopt;
            const auto available = room_written ? checked_tick(room_written->value * ratio) : loia::nullopt;
            if (!available || available->is_zero()) return invalid_tick();
            if (length < *available) {
                const auto base_elapsed = engrave::score::elapsed_duration(engrave::score::WrittenDuration{length}, nullptr, staff, start);
                const auto elapsed = checked_tick(base_elapsed.value / ratio);
                const auto stop = elapsed ? checked_tick(start + *elapsed) : loia::nullopt;
                if (!stop) return invalid_tick();
                if (auto changed = check_context_change(start, *stop); !changed) return loia::Unexpected(loia::move(changed.error()));
                return EventSpan{{end.measure, *stop}, start};
            }
            const auto remaining = checked_tick(length - *available);
            if (!remaining) return invalid_tick();
            if (auto changed = check_context_change(start, *boundary); !changed) return loia::Unexpected(loia::move(changed.error()));
            end = {end.measure->next_measure(), *boundary};
            if (remaining->is_zero()) return EventSpan{end, start};
            length = *remaining;
        }
        return invalid("the event extends beyond the end of the score");
    }

    Result<void> check_tuplet_overlap(Tick end) {
        const auto track = engrave::score::staff2track(staff_index, voice);
        if (!cursor.measure) return {};
        const auto *score = staff.score();
        for (const auto *measure : score->measures_view().from(cursor.measure->list_index())) {
            if (measure->tick() >= end) break;
            for (auto *segment : measure->segments_view(engrave::score::SegmentType::CHORD_REST)) {
                if (segment->tick() >= end) break;
                const auto *item = segment->element(track);
                if (!item || !item->is_chord_rest()) continue;
                const auto *rhythm = engrave::score::to_chord_rest(item);
                if (!rhythm->tuplet() || rhythm->end_tick() <= cursor.tick) continue;
                const auto *top = rhythm->tuplet();
                while (top->tuplet()) top = top->tuplet();
                const auto tuplet_location_numbers = [&](const engrave::score::Measure *target_measure) {
                    loia::i32 physical = 0;
                    loia::i32 printed = 0;
                    for (const auto *m : score->measures_view()) {
                        ++physical;
                        const loia::i32 bar = m->exclude_from_numbering() ? 0 : ++printed;
                        if (m == target_measure) return loia::Pair<loia::i32, loia::i32>{bar, physical};
                    }
                    return loia::Pair<loia::i32, loia::i32>{0, 0};
                };
                const auto [bar, physical] = tuplet_location_numbers(measure);
                if (!replace_tuplets) {
                    if (physical > 0) {
                        if (bar != physical) {
                            return invalid(loia::format("the event overlaps an existing tuplet at staff {} bar {} (measure {}); "
                                                        "set replace_tuplets=true to replace overlapping tuplets",
                                                        staff_index + 1, bar, physical),
                                           Reason::TUPLET_BOUNDARY);
                        }
                        return invalid(loia::format("the event overlaps an existing tuplet at staff {} bar {}; "
                                                    "set replace_tuplets=true to replace overlapping tuplets",
                                                    staff_index + 1, bar),
                                       Reason::TUPLET_BOUNDARY);
                    }
                    return invalid(loia::format("the event overlaps an existing tuplet at staff {}; "
                                                "set replace_tuplets=true to replace overlapping tuplets",
                                                staff_index + 1),
                                   Reason::TUPLET_BOUNDARY);
                }
                if (batch.removed_tuplets.insert(top).second) {
                    for (const auto *link : top->link_list()) {
                        if (link && link->is_tuplet() && link->score() == score)
                            batch.removed_tuplets.insert(engrave::score::to_tuplet(link));
                    }
                    if (!top->eid().is_valid())
                        return invalid("overlapping tuplet has no element id and cannot be replaced", Reason::TUPLET_BOUNDARY);
                    const auto eid = from_engine(top->eid());
                    batch.removed_tuplet_infos.push_back(
                        {eid, top->track(), top->tick(), top->tick() + top->actual_ticks(), location, staff_index, bar, physical});
                    batch.append(Remove{eid}, location);
                }
            }
        }
        return {};
    }

    Result<void> add_graces(const loia::Vec<PhraseGrace> &graces, OpRef principal, Tick pitch_tick,
                            loia::Optional<Fraction> event_end = {}) {
        for (const auto &grace : graces) {
            if (is_after_grace(grace.kind) != event_end.has_value())
                return invalid("the grace kind does not match its side of the principal chord");
            loia::Vec<Pitch> pitches;
            for (const auto &note : grace.notes) {
                auto pitch = lane_pitch(note.pitch, staff, pitch_tick, domain);
                if (!pitch) return loia::Unexpected(loia::move(pitch.error()));
                pitches.push_back(Pitch{.spelled = loia::get<SpelledPitch>(note.pitch)});
            }
            batch.append(
                AddGraceChord{
                    principal, {grace.kind, grace.written_duration, loia::move(pitches), note_attrs(grace.notes)}, event_end, domain},
                location);
        }
        return {};
    }

    Result<loia::usize> enter(const PhraseEvent &event, Tick duration, Tick end, bool drums, bool continue_ties,
                              bool carry_rest_attachments = false) {
        ChordRefs result{.end = end, .location = location};
        loia::FlatSet<int> seen;
        loia::Vec<Pitch> pitches;
        loia::Vec<DrumKey> keys;
        const auto *kit = drums ? staff.origin_part(cursor.tick)->instrument(cursor.tick)->drumset() : nullptr;
        if (drums && !kit) return invalid("the staff has no effective drumset");
        for (const auto &note : event.notes) {
            int key;
            if (kit) {
                auto drum = entry_drum(note.pitch, *kit);
                if (!drum) return loia::Unexpected(loia::move(drum.error()));
                key = drum->key;
                keys.push_back(*drum);
            } else {
                auto pitch = lane_pitch(note.pitch, staff, cursor.tick, domain);
                if (!pitch) return loia::Unexpected(loia::move(pitch.error()));
                key = pitch->pitch;
                pitches.push_back(Pitch{.spelled = loia::get<SpelledPitch>(note.pitch)});
            }
            if (!seen.insert(key).second) return invalid("the pitches or drum keys of one chord must differ");
            result.keys.push_back(key);
        }
        const auto at = address();
        const auto length = public_fraction(duration);
        auto attrs = note_attrs(event.notes);
        result.entry_op = drums ? batch.append(EnterDrums{.at = at,
                                                          .duration = length,
                                                          .keys = loia::move(keys),
                                                          .replace_graces = true,
                                                          .attrs = loia::move(attrs),
                                                          .carry_rest_attachments = carry_rest_attachments},
                                               location) :
                                  batch.append(EnterNotes{.at = at,
                                                          .duration = length,
                                                          .pitches = loia::move(pitches),
                                                          .pitch_mode = domain,
                                                          .replace_graces = true,
                                                          .attrs = loia::move(attrs),
                                                          .carry_rest_attachments = carry_rest_attachments},
                                               location);
        for (loia::usize i = 0; i < event.notes.size(); ++i) {
            if (event.notes[i].tie_from_prev) result.incoming.push_back({result.entry_op, i + 1});
            if (continue_ties || event.notes[i].tie_to_next) result.ties.push_back({result.entry_op, i + 1});
        }
        const auto entry = result.entry_op;
        batch.rhythms.push_back({engrave::score::staff2track(staff_index, voice), cursor.tick, loia::move(result)});
        return entry;
    }

    Result<void> add_event(const PhraseEvent &event, const Tick &ratio = {1, 1}, bool carry_rest_attachments = false) {
        if (!cursor.measure) return invalid("the event starts past the end of the score");
        const auto duration = written_duration(event.written_duration);
        if (!duration) return invalid("the event needs a positive duration in ordinary note values");
        const bool drums = staff.is_drum_staff(cursor.tick);
        const bool has_grace = !event.before.empty() || !event.after.empty();
        if (has_grace && event.notes.empty()) return invalid("a rest cannot carry grace chords");
        if (has_grace && drums) return invalid("drumset grace entry is unavailable");
        auto span = advance(*duration, drums, ratio);
        if (!span) return loia::Unexpected(loia::move(span.error()));
        const auto end = span->end.tick;
        if (event.expected_elapsed) {
            const auto expected = as_tick(*event.expected_elapsed);
            const auto elapsed = public_fraction(end - cursor.tick);
            if (!expected || public_fraction(*expected) != elapsed)
                return invalid(loia::format("expected_elapsed {}/{} does not match actual elapsed duration {}/{}",
                                            event.expected_elapsed->num, event.expected_elapsed->den, elapsed.num, elapsed.den));
        }
        if (auto checked = check_tuplet_overlap(end); !checked) return checked;

        auto remaining = *duration;
        bool carry_first = carry_rest_attachments;
        // The drum operation uses the kit active at its entry and is bounded by a barline.
        while (drums && public_fraction(cursor.measure->end_tick()) < public_fraction(end)) {
            // advance checked the terms and the unscaled length for this same measure.
            const auto boundary = *checked_tick(cursor.measure->end_tick());
            const auto piece = engrave::score::written_duration_from_elapsed(
                                   engrave::score::ElapsedDuration{*checked_tick(boundary - cursor.tick)}, nullptr, staff, cursor.tick)
                                   ->value;
            auto source = enter(event, piece, boundary, true, true, carry_first);
            if (!source) return loia::Unexpected(loia::move(source.error()));
            carry_first = false;
            remaining = *checked_tick(remaining - piece);
            cursor = {cursor.measure->next_measure(), boundary};
        }
        auto source = enter(event, remaining, end, drums, false, carry_first);
        if (!source) return loia::Unexpected(loia::move(source.error()));
        const OpRef principal{*source, 0};
        if (auto graces = add_graces(event.before, principal, cursor.tick); !graces) return graces;
        if (auto graces = add_graces(event.after, principal, span->last_measure_start, public_fraction(end)); !graces) return graces;
        cursor = span->end;
        return {};
    }

    Result<Tick> tuplet_duration(const TupletGroup &group, int depth) {
        if (depth > 32) return invalid("tuplet nesting exceeds 32 levels");
        if (group.actual <= 0 || group.normal <= 0 || group.actual > shortest_denominator || group.normal > shortest_denominator)
            return invalid("the tuplet counts must be between 1 and 1024");
        if (group.members.empty()) return invalid("a tuplet needs at least one member");
        Tick sum;
        for (loia::usize index = 0; index < group.members.size(); ++index) {
            location.member = index;
            const auto &member = group.members[index];
            Tick length;
            if (const auto *event = loia::get_if<PhraseEvent>(&member)) {
                const auto duration = written_duration(event->written_duration);
                if (!duration) return invalid("the tuplet member needs a positive duration in ordinary note values");
                length = *duration;
            } else {
                const auto duration = tuplet_duration(*loia::get<loia::Arc<const TupletGroup>>(member), depth + 1);
                if (!duration) return loia::Unexpected(duration.error());
                length = *duration;
            }
            const auto total = checked_tick(sum + length);
            if (!total) return invalid_tick();
            sum = *total;
        }
        location.member.reset();
        const auto base = checked_tick(sum / group.actual);
        const auto placeholder = base ? checked_tick(*base * group.normal) : loia::nullopt;
        if (!placeholder) return invalid_tick();
        if (!TDuration::is_valid(*base) || *placeholder < Tick(1, 512) || engrave::score::to_duration_list(*placeholder, true).size() != 1)
            return invalid("the ratio and member durations do not give one notated span for a tuplet");
        return *placeholder;
    }

    static bool tuplet_starts_with_chord(const TupletGroup &group) {
        if (group.members.empty()) return false;
        const auto &first = group.members.front();
        if (const auto *event = loia::get_if<PhraseEvent>(&first)) return !event->notes.empty();
        return tuplet_starts_with_chord(*loia::get<loia::Arc<const TupletGroup>>(first));
    }

    Result<void> add_tuplet(const TupletGroup &group, Tick parent_ratio = {1, 1}, bool carry_rest_attachments = false) {
        if (!cursor.measure) return invalid("the tuplet starts past the end of the score");
        auto placeholder = tuplet_duration(group, 1);
        if (!placeholder) return loia::Unexpected(placeholder.error());
        const bool drums = staff.is_drum_staff(cursor.tick);
        auto span = advance(*placeholder, drums, parent_ratio);
        if (!span) return loia::Unexpected(loia::move(span.error()));
        if (public_fraction(span->end.tick) > public_fraction(cursor.measure->end_tick()))
            return invalid("a tuplet must fit within one measure", Reason::TUPLET_BOUNDARY);
        if (auto checked = check_tuplet_overlap(span->end.tick); !checked) return checked;
        const auto at = address();
        const auto length = public_fraction(*placeholder);
        const bool chord_onset = tuplet_starts_with_chord(group);
        const TupletSetup setup = chord_onset ? TupletSetup::ChordOnset : TupletSetup::RestOnset;
        const auto rest = drums ? batch.append(EnterDrums{.at = at,
                                                          .duration = length,
                                                          .keys = {},
                                                          .replace_graces = true,
                                                          .tuplet_setup = setup,
                                                          .carry_rest_attachments = carry_rest_attachments},
                                               location) :
                                  batch.append(EnterNotes{.at = at,
                                                          .duration = length,
                                                          .pitches = {},
                                                          .replace_graces = true,
                                                          .tuplet_setup = setup,
                                                          .carry_rest_attachments = carry_rest_attachments},
                                               location);
        const OpRef target{rest, 0};
        batch.append(AddTuplet{target, target, group.actual, group.normal}, location);

        const auto ratio = checked_tick(parent_ratio * Tick(group.actual, group.normal));
        if (!ratio) return invalid_tick();
        for (loia::usize index = 0; index < group.members.size(); ++index) {
            location.member = index;
            const auto &member = group.members[index];
            const bool carry_first = (index == 0) && chord_onset;
            const auto *event = loia::get_if<PhraseEvent>(&member);
            auto result = event ? add_event(*event, *ratio, carry_first) :
                                  add_tuplet(*loia::get<loia::Arc<const TupletGroup>>(member), *ratio, carry_first);
            if (!result) return result;
        }
        location.member.reset();
        return {};
    }
};

struct LaneInterval {
    engrave::score::track_idx_t track;
    Tick start;
    Tick end;
    loia::usize lane;
};

Result<void> check_overlaps(loia::Vec<LaneInterval> &intervals) {
    loia::sort(intervals.begin(), intervals.end(), [](const LaneInterval &a, const LaneInterval &b) noexcept {
        return a.track != b.track ? a.track < b.track : a.start < b.start;
    });

    // Report the first conflict in input order, including when several intervals nest.
    struct LaneMinHeap {
        loia::Vec<const LaneInterval *> heap;

        bool empty() const noexcept { return heap.empty(); }

        const LaneInterval *top() const noexcept { return heap.front(); }

        void push(const LaneInterval *item) {
            loia::usize i = heap.size();
            heap.push_back(item);
            while (i > 0) {
                const loia::usize parent = (i - 1) / 2;
                if (heap[parent]->lane <= heap[i]->lane) break;
                loia::swap(heap[parent], heap[i]);
                i = parent;
            }
        }

        void pop() {
            const loia::usize last = heap.size() - 1;
            if (last == 0) {
                heap.pop_back();
                return;
            }
            heap[0] = heap[last];
            heap.pop_back();
            loia::usize i = 0;
            const loia::usize n = heap.size();
            for (;;) {
                const loia::usize left = 2 * i + 1;
                if (left >= n) break;
                loia::usize smallest = left;
                const loia::usize right = left + 1;
                if (right < n && heap[right]->lane < heap[left]->lane) smallest = right;
                if (heap[i]->lane <= heap[smallest]->lane) break;
                loia::swap(heap[i], heap[smallest]);
                i = smallest;
            }
        }
    };

    LaneMinHeap active;
    loia::usize first_conflict = intervals.size();
    for (const auto &interval : intervals) {
        while (!active.empty() && (active.top()->track != interval.track || active.top()->end <= interval.start)) active.pop();
        if (!active.empty()) first_conflict = loia::min(first_conflict, loia::max(active.top()->lane, interval.lane));
        active.push(&interval);
    }
    if (first_conflict < intervals.size())
        return invalid(PhraseLocation{first_conflict}.prefix() + "the lane overlaps another lane on the same track",
                       Reason::PHRASE_OVERLAP);
    return {};
}

Result<void> lower_lane(const PhraseLane &lane, engrave::score::Score &score, EditContext &context, loia::usize index, PhraseBatch &batch,
                        loia::Vec<LaneInterval> &intervals, loia::Vec<LaneInterval> &written_intervals, bool replace_tuplets) {
    const auto &start = lane.start;
    const PhraseLocation location{index};
    auto prefix_error = [](Error error, const PhraseLocation &at) {
        error.message = at.prefix() + error.message;
        return loia::Unexpected(loia::move(error));
    };
    if (loia::none_of(lane.items.begin(), lane.items.end(), [](const auto &item) {
            return loia::holds_alternative<PhraseEvent>(item) || loia::holds_alternative<TupletGroup>(item) ||
                   loia::holds_alternative<MeasureRepeat>(item);
        }))
        return invalid(location.prefix() + "a lane needs at least one musical event or tuplet");
    if (lane.domain != PitchDomain::Concert && lane.domain != PitchDomain::Written)
        return invalid(location.prefix() + "unknown pitch domain");
    if (start.staff < 0 || static_cast<loia::usize>(start.staff) >= score.nstaves() || start.voice < 0 ||
        start.voice >= engrave::score::voices)
        return invalid(location.prefix() + "the staff or voice is outside the score");
    auto target = context.target(lane.start_measure.value_or(Ref{start.measure}), "start_measure", Selector::MEASURE);
    if (!target) return prefix_error(loia::move(target.error()), location);
    auto resolved = context.object(*target, &score);
    if (!resolved) return prefix_error(loia::move(resolved.error()), location);
    if (!(*resolved)->is_measure() || (*resolved)->score() != &score)
        return invalid(location.prefix() + "the starting measure must belong to the selected score");
    const auto *measure = engrave::score::to_measure(*resolved);
    const auto offset = as_tick(start.offset);
    if (!offset || public_fraction(*offset) >= public_fraction(measure->ticks()))
        return invalid(location.prefix() + "the offset is outside the starting measure");

    const auto begin = checked_tick(measure->tick());
    const auto tick = begin ? checked_tick(*begin + *offset) : loia::nullopt;
    if (!tick) return prefix_error(invalid_tick().error(), location);
    const auto &staff = *score.staff(start.staff);
    auto linked_staff = staff.idx();
    for (const auto *link : staff.link_list()) {
        if (link->score() == &score) linked_staff = loia::min(linked_staff, engrave::score::to_staff(link)->idx());
    }
    const auto linked_track = engrave::score::staff2track(linked_staff, start.voice);
    const auto physical_track = engrave::score::staff2track(start.staff, start.voice);
    LaneBuilder builder{staff, start.staff, start.voice, lane.domain, {measure, *tick}, batch, location, replace_tuplets};
    auto run_start = *tick;
    auto flush = [&] {
        if (run_start < builder.cursor.tick) {
            intervals.push_back({linked_track, run_start, builder.cursor.tick, index});
            written_intervals.push_back({physical_track, run_start, builder.cursor.tick, index});
        }
    };
    for (loia::usize item = 0; item < lane.items.size(); ++item) {
        if (context.cancelled()) return fail(ErrorCode::CANCELLED, "edit cancelled");
        builder.location.item = item;
        auto result = loia::visit(
            [&](const auto &entry) -> Result<void> {
                if constexpr (loia::SameAs<loia::decay_t<decltype(entry)>, PhraseEvent>)
                    return builder.add_event(entry);
                else if constexpr (loia::SameAs<loia::decay_t<decltype(entry)>, TupletGroup>)
                    return builder.add_tuplet(entry);
                else if constexpr (loia::SameAs<loia::decay_t<decltype(entry)>, OffsetSeek>) {
                    auto &cursor = builder.cursor;
                    const auto local = as_tick(entry.offset);
                    if (!cursor.measure || !local || *local >= cursor.measure->ticks())
                        return invalid("seek offset is outside the measure");
                    auto target = checked_tick(cursor.measure->tick() + *local);
                    if (!target) return invalid_tick();
                    if (*target < cursor.tick) return invalid("an offset seek cannot move backwards");
                    if (*target > cursor.tick) {
                        flush();
                        run_start = cursor.tick = *target;
                    }
                    return {};
                } else if constexpr (loia::SameAs<loia::decay_t<decltype(entry)>, MeasureRepeat>) {
                    return loia::Unexpected(Error{.code = ErrorCode::UNSUPPORTED,
                                                  .message = "a measure repeat cannot be written; enter the repeated notes",
                                                  .reason = Reason::MEASURE_REPEAT_UNWRITABLE});
                } else {
                    if (!builder.cursor.measure || builder.cursor.tick == builder.cursor.measure->tick()) return {};
                    return invalid("bar check is not at a measure boundary");
                }
            },
            lane.items[item]);
        if (!result) return prefix_error(loia::move(result.error()), builder.location);
    }
    flush();
    return {};
}

struct DetachedTupletSlur {
    engrave::score::Spanner *slur = nullptr;
    engrave::score::EngravingItem *orig_start = nullptr;
    bool was_grace = false;
};

bool is_live_grace_chord(const engrave::score::EngravingItem *item) {
    if (!item || !item->is_chord()) return false;
    const auto *chord = engrave::score::to_chord(item);
    if (!chord->is_grace()) return false;
    const auto *parent = chord->ownership_parent();
    if (!parent || !parent->is_chord()) return false;
    const auto *owner = engrave::score::to_chord(parent);
    const auto *seg = owner->segment();
    return seg && seg->element(owner->track()) == owner;
}

void collect_tuplet_chords(const engrave::score::Tuplet *tuplet, loia::Vec<engrave::score::Chord *> &out) {
    if (!tuplet) return;
    for (auto *el : tuplet->elements()) {
        if (!el) continue;
        if (el->is_tuplet()) {
            collect_tuplet_chords(engrave::score::to_tuplet(el), out);
        } else if (el->is_chord()) {
            auto *chord = engrave::score::to_chord(el);
            out.push_back(chord);
            for (auto *grace : chord->grace_notes()) out.push_back(grace);
        }
    }
}

loia::Vec<DetachedTupletSlur> detach_slurs_starting_in_tuplets(engrave::score::Score &score,
                                                               loia::Span<const RemovedTupletInfo> removed_tuplets) {
    loia::Vec<DetachedTupletSlur> detached;
    if (removed_tuplets.empty()) return detached;
    loia::HashSet<engrave::score::Spanner *> seen;
    const auto *reg = score.master_score() ? score.master_score()->eid_register() : nullptr;
    if (!reg) return detached;
    for (const auto &info : removed_tuplets) {
        const auto *item = reg->item_from_eid(to_engine(info.eid));
        if (!item || !item->is_tuplet()) continue;
        for (auto *link : item->link_list()) {
            if (!link || !link->is_tuplet()) continue;
            loia::Vec<engrave::score::Chord *> chords;
            collect_tuplet_chords(engrave::score::to_tuplet(link), chords);
            for (auto *chord : chords) {
                for (auto *sp : chord->starting_spanners()) {
                    if (!sp || !sp->is_slur() || !seen.insert(sp).second) continue;
                    detached.push_back({sp, sp->start_element(), chord->is_grace()});
                    chord->remove_starting_spanner(sp);
                    sp->set_start_element(nullptr);
                }
            }
        }
    }
    return detached;
}

void cleanup_phrase_post_write(engrave::score::Score &score, loia::Span<const LaneInterval> written_intervals,
                               loia::Span<const DetachedTupletSlur> detached_slurs, EditContext &context) {
    if (written_intervals.empty() && detached_slurs.empty()) return;

    // Collect tracks written by this phrase (including linked staves within the same score).
    loia::Vec<LaneInterval> affected;
    affected.reserve(written_intervals.size());
    for (const auto &iv : written_intervals) {
        affected.push_back(iv);
        const auto staff_idx = engrave::score::track2staff(iv.track);
        const auto voice_idx = engrave::score::track2voice(iv.track);
        if (const auto *st = score.staff(staff_idx)) {
            for (const auto *link : st->link_list()) {
                if (link && link->is_staff() && link->score() == &score) {
                    const auto linked_idx = engrave::score::to_staff(link)->idx();
                    if (linked_idx != staff_idx) {
                        affected.push_back({engrave::score::staff2track(linked_idx, voice_idx), iv.start, iv.end, iv.lane});
                    }
                }
            }
        }
    }

    // 1. Clear stale lyric melisma ticks_f for lyrics overlapping any rewritten span.
    loia::HashSet<engrave::score::Lyrics *> visited_lyrics;
    for (auto *measure : score.measures_view()) {
        for (auto *seg : measure->segments_view(engrave::score::SegmentType::CHORD_REST)) {
            for (const auto &iv : affected) {
                auto *item = seg->element(iv.track);
                if (!item || !item->is_chord_rest()) continue;
                auto *cr = engrave::score::to_chord_rest(item);
                for (auto *lyr : cr->lyrics().to_vec()) {
                    if (!lyr || !visited_lyrics.insert(lyr).second) continue;
                    const auto ticks = lyr->ticks();
                    if (!ticks.is_not_zero() || ticks == Tick::eps()) continue;
                    const auto lyr_start = lyr->tick();
                    const auto lyr_end = lyr->end_tick();
                    const bool overlaps = loia::any_of(affected.begin(), affected.end(), [&](const LaneInterval &span) {
                        return span.track == iv.track && lyr_start <= span.end && lyr_end >= span.start;
                    });
                    if (!overlaps) continue;
                    const auto *end_cr = score.find_cr(lyr_end, lyr->track());
                    const bool stale = ticks < cr->actual_ticks() || !end_cr || !end_cr->is_chord() || end_cr->tick() != lyr_end ||
                                       end_cr == cr || end_cr->lyrics(lyr->verse(), lyr->placement()) != nullptr;
                    if (!stale) continue;
                    for (auto *link : lyr->link_list()) {
                        if (!link || !link->is_lyrics()) continue;
                        auto *linked_lyr = engrave::score::to_lyrics(link);
                        linked_lyr->apply_melisma_ticks(Tick(0, 1));
                        if (auto *sep = linked_lyr->separator()) {
                            linked_lyr->set_separator(nullptr);
                            sep->set_ticks(Tick(0, 1));
                            sep->remove_unmanaged();
                            delete sep;
                        }
                    }
                }
            }
        }
    }

    // 2. Re-anchor slurs preserved across tuplet removal, or drop with an explicit warning if no chord survives.
    loia::Vec<engrave::score::Spanner *> to_drop;
    loia::HashSet<engrave::score::Spanner *> queued_drop;
    const auto queue_drop = [&](engrave::score::Spanner *sp) {
        if (!sp) return;
        for (auto *link : sp->link_list()) {
            if (link && link->is_spanner() && link->score() == &score) {
                if (queued_drop.insert(engrave::score::to_spanner(link)).second) to_drop.push_back(engrave::score::to_spanner(link));
                return;
            }
        }
        if (sp->score() == &score && queued_drop.insert(sp).second) to_drop.push_back(sp);
    };

    for (const auto &ds : detached_slurs) {
        if (!ds.slur || ds.slur->score() != &score) continue;
        if (ds.was_grace) {
            queue_drop(ds.slur);
            continue;
        }
        const auto t1 = ds.slur->tick();
        auto *start_cr = score.find_cr(t1, ds.slur->track());
        if (start_cr && start_cr->is_chord() && start_cr->tick() == t1) {
            for (auto *link : ds.slur->link_list()) {
                auto *lsp = engrave::score::to_spanner(link);
                if (auto *cr = lsp->score()->find_cr(t1, lsp->track()); cr && cr->is_chord() && cr->tick() == t1) {
                    if (auto *prev = lsp->start_element(); prev && prev->is_chord() && prev != cr)
                        engrave::score::to_chord(prev)->remove_starting_spanner(lsp);
                    lsp->set_start_element(cr);
                    engrave::score::to_chord(cr)->add_starting_spanner(lsp);
                }
            }
        } else {
            queue_drop(ds.slur);
        }
    }

    // 3. Verify slurs touching rewritten spans [start, end): re-anchor surviving non-grace endpoints
    // to chords at the same onset/track, preserve live grace endpoints by identity, or drop with a warning.
    loia::HashSet<engrave::score::Spanner *> checked_slurs;
    for (const auto &iv : affected) {
        const auto spanners = score.spanner_map().find_overlapping(iv.start.ticks(), iv.end.ticks());
        for (const auto &entry : spanners) {
            auto *sp = entry.value;
            if (!sp || !sp->is_slur() || queued_drop.contains(sp) || !checked_slurs.insert(sp).second) continue;
            const auto t1 = sp->tick();
            const auto t2 = sp->tick2();
            const bool touches_start = sp->track() == iv.track && iv.start <= t1 && t1 < iv.end;
            const bool touches_end = sp->effective_track2() == iv.track && iv.start <= t2 && t2 < iv.end;
            if (!touches_start && !touches_end) continue;

            const bool start_is_grace =
                sp->start_element() && sp->start_element()->is_chord() && engrave::score::to_chord(sp->start_element())->is_grace();
            const bool end_is_grace =
                sp->end_element() && sp->end_element()->is_chord() && engrave::score::to_chord(sp->end_element())->is_grace();
            const bool start_grace = is_live_grace_chord(sp->start_element());
            const bool end_grace = is_live_grace_chord(sp->end_element());
            auto *start_cr = score.find_cr(t1, sp->track());
            auto *end_cr = score.find_cr(t2, sp->effective_track2());
            const bool start_ok =
                !touches_start || start_grace || (!start_is_grace && start_cr && start_cr->is_chord() && start_cr->tick() == t1);
            const bool end_ok = !touches_end || end_grace || (!end_is_grace && end_cr && end_cr->is_chord() && end_cr->tick() == t2);
            if (start_ok && end_ok) {
                for (auto *link : sp->link_list()) {
                    auto *lsp = engrave::score::to_spanner(link);
                    if (touches_start && !is_live_grace_chord(lsp->start_element())) {
                        if (auto *cr = lsp->score()->find_cr(t1, lsp->track()); cr && cr->is_chord() && cr->tick() == t1) {
                            if (auto *prev = lsp->start_element(); prev && prev->is_chord() && prev != cr)
                                engrave::score::to_chord(prev)->remove_starting_spanner(lsp);
                            lsp->set_start_element(cr);
                            engrave::score::to_chord(cr)->add_starting_spanner(lsp);
                        }
                    }
                    if (touches_end && !is_live_grace_chord(lsp->end_element())) {
                        if (auto *cr = lsp->score()->find_cr(t2, lsp->effective_track2()); cr && cr->is_chord() && cr->tick() == t2) {
                            if (auto *prev = lsp->end_element(); prev && prev->is_chord() && prev != cr)
                                engrave::score::to_chord(prev)->remove_ending_spanner(lsp);
                            lsp->set_end_element(cr);
                            engrave::score::to_chord(cr)->add_ending_spanner(lsp);
                        }
                    }
                }
            } else {
                queue_drop(sp);
            }
        }
    }
    for (auto *sp : to_drop) {
        context.warn(loia::format("dropped {} spanning {}..{} on staff {} voice {} because an endpoint no longer has a chord",
                                  sp->type_name(), engrave::score::format_edit_location(score, sp->tick()),
                                  engrave::score::format_edit_location(score, sp->tick2()), engrave::score::track2staff(sp->track()) + 1,
                                  engrave::score::track2voice(sp->track()) + 1));
        score.remove_element_linked(sp);
    }
}

Result<void> check_replaced_tuplet_coverage(const engrave::score::Score &score, loia::Span<const RemovedTupletInfo> removed,
                                            loia::Span<const LaneInterval> written) {
    if (removed.empty()) return {};
    loia::Vec<LaneInterval> all;
    all.reserve(written.size());
    for (const auto &iv : written) {
        all.push_back(iv);
        const auto staff_idx = engrave::score::track2staff(iv.track);
        const auto voice_idx = engrave::score::track2voice(iv.track);
        if (const auto *st = score.staff(staff_idx)) {
            for (const auto *link : st->link_list()) {
                if (link && link->is_staff() && link->score() == &score) {
                    const auto linked_idx = engrave::score::to_staff(link)->idx();
                    if (linked_idx != staff_idx)
                        all.push_back({engrave::score::staff2track(linked_idx, voice_idx), iv.start, iv.end, iv.lane});
                }
            }
        }
    }
    loia::sort(all.begin(), all.end(), [](const LaneInterval &a, const LaneInterval &b) noexcept {
        return a.track != b.track ? a.track < b.track : a.start < b.start;
    });
    loia::Vec<LaneInterval> merged;
    for (const auto &iv : all) {
        if (!merged.empty() && merged.back().track == iv.track && iv.start <= merged.back().end) {
            if (iv.end > merged.back().end) merged.back().end = iv.end;
        } else {
            merged.push_back(iv);
        }
    }
    for (const auto &info : removed) {
        const bool covered = loia::any_of(merged.begin(), merged.end(), [&](const LaneInterval &iv) {
            return iv.track == info.track && iv.start <= info.start && info.end <= iv.end;
        });
        if (!covered) {
            loia::String where;
            if (info.physical_measure > 0) {
                where = info.printed_bar != info.physical_measure ?
                            loia::format("staff {} bar {} (measure {})", info.staff_index + 1, info.printed_bar, info.physical_measure) :
                            loia::format("staff {} bar {}", info.staff_index + 1, info.printed_bar);
            } else {
                where = loia::format("staff {}", info.staff_index + 1);
            }
            return invalid(loia::format("{}the written span only partially overlaps an existing tuplet at {}; extend the lane to cover "
                                        "the full tuplet before using replace_tuplets=true",
                                        info.location.prefix(), where),
                           Reason::TUPLET_BOUNDARY);
        }
    }
    return {};
}

// The phrase as sub-operations of one WritePhrase: lane entries, then ties, then markings.
struct PhrasePlan {
    PhraseBatch batch;
    EditContext::Nested nested;
    ScoreSel score;
    loia::Vec<LaneInterval> written_intervals;
    loia::Vec<RemovedTupletInfo> removed_tuplets;
};

Result<PhrasePlan> plan_phrase(EditContext &context, const Phrase &phrase, bool replace_tuplets) {
    auto &master = context.master();
    auto score = select_score(master, phrase.score);
    if (!score) return loia::Unexpected(loia::move(score.error()));
    if (phrase.lanes.empty()) return invalid("a phrase needs at least one lane");
    PhraseBatch batch;
    loia::Vec<LaneInterval> intervals;
    loia::Vec<LaneInterval> written_intervals;
    Result<void> lowered;
    for (loia::usize index = 0; index < phrase.lanes.size(); ++index) {
        lowered = lower_lane(phrase.lanes[index], **score, context, index, batch, intervals, written_intervals, replace_tuplets);
        if (!lowered) break;
    }
    if (auto overlap = check_overlaps(intervals); !overlap) return loia::Unexpected(loia::move(overlap.error()));
    if (!lowered) return loia::Unexpected(loia::move(lowered.error()));
    if (replace_tuplets) {
        if (auto cov = check_replaced_tuplet_coverage(**score, batch.removed_tuplet_infos.as_span(), written_intervals.as_span()); !cov)
            return loia::Unexpected(loia::move(cov.error()));
    }
    if (auto ties = batch.add_ties(**score); !ties) return loia::Unexpected(loia::move(ties.error()));
    for (const auto &mark : phrase.markings) batch.ops.push_back(AddMark{mark});
    auto nested = context.prepare_nested(phrase.score, batch.ops);
    if (!nested) {
        batch.label(nested.error());
        return loia::Unexpected(loia::move(nested.error()));
    }
    auto removed_tuplets = loia::move(batch.removed_tuplet_infos);
    return PhrasePlan{loia::move(batch), loia::move(*nested), phrase.score, loia::move(written_intervals), loia::move(removed_tuplets)};
}

} // namespace

Result<Step> prepare(EditContext &context, const WritePhrase &op) {
    // A phrase that opens its batch is planned against the score as it stands, so an
    // invalid one is refused before anything runs. Later in a batch the score it
    // meets is the one the earlier operations leave.
    loia::Optional<PhrasePlan> ready;
    if (context.op() == 0) {
        auto planned = plan_phrase(context, op.phrase, op.replace_tuplets);
        if (!planned) return loia::Unexpected(loia::move(planned.error()));
        ready = loia::move(*planned);
    }
    return [phrase = ready ? Phrase{} : op.phrase, replace_tuplets = op.replace_tuplets,
            ready = loia::move(ready)](EditContext &context) mutable -> Result<void> {
        if (!ready) {
            auto planned = plan_phrase(context, phrase, replace_tuplets);
            if (!planned) return loia::Unexpected(loia::move(planned.error()));
            ready = loia::move(*planned);
        }
        loia::Vec<DetachedTupletSlur> detached_slurs;
        if (auto score = context.score(ready->score)) {
            detached_slurs = detach_slurs_starting_in_tuplets(**score, ready->removed_tuplets.as_span());
        }
        auto ran = context.run_nested(ready->nested);
        if (!ran) {
            for (const auto &ds : detached_slurs) {
                if (ds.slur && ds.orig_start) {
                    ds.slur->set_start_element(ds.orig_start);
                    if (ds.orig_start->is_chord()) engrave::score::to_chord(ds.orig_start)->add_starting_spanner(ds.slur);
                }
            }
            ready->batch.label(ran.error());
            return ran;
        }
        if (auto score = context.score(ready->score)) {
            cleanup_phrase_post_write(**score, ready->written_intervals.as_span(), detached_slurs.as_span(), context);
        }
        return {};
    };
}

} // namespace engrave::api
