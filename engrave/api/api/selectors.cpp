module engrave.internal;

import loia;
import engrave.engraving.dom;
import engrave.engraving.types;

namespace engrave::api {
namespace {
using engrave::score::ElementType;
using engrave::score::EngravingItem;

loia::Unexpected<Error> rejected(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

loia::Unexpected<Error> selection_error(loia::String message, SelectorError detail) {
    Error error{ErrorCode::EDIT_REJECTED, loia::move(message)};
    error.selector = detail;
    return loia::Unexpected(loia::move(error));
}

bool matches(const EngravingItem &item, loia::StrView type) {
    if (item.type_name() == type) return true;
    const auto line = spanner_name(type);
    if (!line.empty()) return item.type_name() == line;
    switch (item.type()) {
        case ElementType::LYRICS: return type == "lyric";
        case ElementType::ARTICULATION: return type == "articulation";
        case ElementType::ORNAMENT: return type == "ornament";
        case ElementType::VOLTA: return type == "volta";
        case ElementType::ARPEGGIO: return type == "arpeggio";
        case ElementType::TREMOLO_SINGLECHORD:
        case ElementType::TREMOLO_TWOCHORD: return type == "tremolo";
        case ElementType::FERMATA: return type == "fermata";
        case ElementType::HARMONY: return type == "harmony";
        case ElementType::DYNAMIC: return type == "dynamic";
        case ElementType::TEMPO_TEXT: return type == "tempo";
        case ElementType::BAR_LINE: return type == "barline";
        case ElementType::CLEF: return type == "clef";
        case ElementType::EXPRESSION: return type == "expression" || type == "text";
        case ElementType::REHEARSAL_MARK: return type == "rehearsal_mark" || type == "text";
        case ElementType::STAFF_TEXT: return type == "staff_text" || type == "text";
        case ElementType::SYSTEM_TEXT: return type == "system_text" || type == "text";
        case ElementType::TIE: return type == "tie";
        case ElementType::CHORD: return type == "chord";
        case ElementType::REST: return type == "rest";
        default: return false;
    }
}
} // namespace

Result<engrave::score::Note *> selected_note(engrave::score::Chord &chord, const ElementAt &at, PitchDomain mode) {
    const auto &notes = chord.notes();
    if (at.note_index) {
        if (static_cast<loia::usize>(*at.note_index) >= notes.size())
            return selection_error(loia::format("note index must be less than {}", notes.size()),
                                   {SelectorError::Kind::NOTE_RANGE, *at.note_index, notes.size()});
        return notes[*at.note_index];
    }
    if (at.pitch) {
        const auto &staff = *chord.staff();
        const auto tick = chord.tick();
        auto pitch = entry_pitch(*at.pitch, staff, tick, mode, 0, false);
        if (!pitch) return loia::Unexpected(pitch.error());
        const bool apply_linked = !staff.is_drum_staff(tick) && (mode == PitchDomain::Concert || !at.pitch->spelled);
        engrave::score::Note *found = nullptr;
        for (auto *note : notes) {
            const int target_midi = pitch->pitch - (apply_linked ? note->linked_ottava_pitch_offset() : 0);
            if (note->pitch() != target_midi || (pitch->tpc && note->tpc1() != *pitch->tpc)) continue;
            if (found)
                return selection_error("multiple notes have the selected pitch, specify a note index",
                                       {SelectorError::Kind::NOTE_REQUIRED});
            found = note;
        }
        if (!found) return rejected("the chord has no note with the selected pitch");
        return found;
    }
    if (notes.size() == 1) return notes.front();
    loia::String list;
    for (auto *note : notes) {
        const auto pitch = spelling(sounding_pitch(*note), note->tpc1());
        static constexpr loia::StrView accidentals[] = {"bbb", "bb", "b", "", "#", "##", "###"};
        loia::format_to(list, "{}{}{}{}", list.empty() ? "" : ", ", "CDEFGAB"[int(pitch.step)], accidentals[pitch.alter + 3], pitch.octave);
    }
    return selection_error(loia::format("select a note by index or pitch from concert pitches [{}]", list),
                           {SelectorError::Kind::NOTE_REQUIRED});
}

Result<engrave::score::EngravingObject *> element_at(engrave::score::Measure &measure, const ElementAt &ref, Selector selector,
                                                     PitchDomain mode) {
    const auto &at = ref.at;
    auto &score = *measure.score();
    if (static_cast<loia::usize>(at.staff) >= score.nstaves() || static_cast<loia::usize>(at.voice) >= engrave::score::voices)
        return rejected("staff or voice is outside the score");
    auto offset = *to_reduced_engine_fraction(at.offset);
    const bool barline = ref.type && (*ref.type == "barline" || *ref.type == "BarLine");
    const bool boundary = barline || (ref.type && (*ref.type == "clef" || *ref.type == "Clef"));
    if (barline && !ref.offset_explicit) offset = measure.ticks();
    if (offset.numerator64() < 0 || offset > measure.ticks() || (!boundary && offset == measure.ticks()))
        return rejected("offset is outside the measure");
    const auto track = engrave::score::staff2track(at.staff, at.voice);
    auto *segment = measure.find_segment_r(engrave::score::SegmentType::CHORD_REST, offset);
    auto *item = segment ? segment->element(track) : nullptr;
    auto *cr = item && item->is_chord_rest() ? engrave::score::to_chord_rest(item) : nullptr;
    auto *chord = cr && cr->is_chord() ? engrave::score::to_chord(cr) : nullptr;
    if (selector == Selector::NOTE || ref.note_index || ref.pitch || (ref.type && (*ref.type == "note" || *ref.type == "Note"))) {
        if (!chord) return rejected("a note requires a chord at the exact onset");
        auto note = selected_note(*chord, ref, mode);
        if (!note) return loia::Unexpected(note.error());
        return *note;
    }
    if (!ref.type) {
        if (!cr || (selector == Selector::CHORD && !chord)) return rejected("no matching chord or rest at the exact onset");
        return cr;
    }

    loia::Vec<EngravingItem *> found;
    auto collect = [&](EngravingItem *candidate) {
        if (candidate && !candidate->generated() && matches(*candidate, *ref.type) &&
            loia::find(found.begin(), found.end(), candidate) == found.end())
            found.push_back(candidate);
    };
    // Match the read traversal: segment annotations, then principal and grace
    // attachments. Within a scope the stable order is the order in the DOM.
    for (auto &part : measure.segments()) {
        if (part.rtick() != offset) continue;
        if (!part.is_chord_rest_type()) collect(part.element(engrave::score::staff2track(at.staff)));
        for (auto *annotation : part.annotations()) {
            if (!annotation || annotation->generated()) continue;
            if (annotation->is_fret_diagram()) annotation = engrave::score::to_fret_diagram(annotation)->harmony();
            if (!annotation || !matches(*annotation, *ref.type)) continue;
            const auto scope = annotation_scope(*annotation);
            // Specific system aliases remain addressable from any staff. A generic
            // text selector on a lower staff addresses that staff's own markings.
            if (scope == MarkScope::SYSTEM && at.staff > 0 && *ref.type == "text") continue;
            if (scope != MarkScope::SYSTEM &&
                (annotation->staff_idx() != static_cast<loia::usize>(at.staff) || (ref.voice_explicit && annotation->track() != track)))
                continue;
            if ((scope == MarkScope::SYSTEM || scope == MarkScope::INSTRUMENT) && annotation->link_group_id() &&
                loia::any_of(found.begin(), found.end(), [&](const auto *other) {
                    return other->type() == annotation->type() && other->link_group_id() == annotation->link_group_id();
                }))
                continue;
            collect(annotation);
        }
    }
    loia::stable_sort(found.begin(), found.end(), [](const auto *a, const auto *b) noexcept {
        const auto left = annotation_scope(*a);
        const auto right = annotation_scope(*b);
        if (left != right) return left < right;
        if (left == MarkScope::VOICE && a->voice() != b->voice()) return a->voice() < b->voice();
        return text_kind(a->type()) < text_kind(b->type());
    });
    auto attachments = [&](engrave::score::ChordRest *event) {
        for (auto *lyric : event->lyrics()) collect(lyric);
        if (!event->is_chord()) return;
        auto *source = engrave::score::to_chord(event);
        for (auto *art : source->articulations()) collect(art);
        collect(source->arpeggio());
        collect(source->tremolo_single_chord());
        if (auto *pair = source->tremolo_two_chord(); pair && pair->chord1() == source) collect(pair);
    };
    if (cr) {
        collect(cr);
        attachments(cr);
    }
    if (chord) {
        for (auto *grace : chord->grace_notes_before()) attachments(grace);
        for (auto *grace : chord->grace_notes_after()) attachments(grace);
    }
    if (*ref.type == "lyric" || *ref.type == "Lyrics")
        loia::stable_sort(found.begin(), found.end(), [](const auto *a, const auto *b) noexcept {
            return engrave::score::to_lyrics(a)->verse() < engrave::score::to_lyrics(b)->verse();
        });
    const auto sum = measure.tick() + offset;
    const auto onset = to_reduced_engine_fraction({sum.numerator64(), sum.denominator64()});
    if (!onset) return rejected("the offset produces an unrepresentable score tick");
    const auto tick = *onset;
    const auto spans = score.spanner();
    for (auto it = spans.lower_bound(tick.ticks()); it != spans.end() && it->first == tick.ticks(); ++it) {
        auto *span = it->second;
        if (span->track() == track && span->tick() == tick) collect(span);
    }
    for (auto *span : score.unmanaged_spanners())
        if (span->track() == track && span->tick() == tick) collect(span);
    if (chord) {
        for (auto *note : chord->notes()) {
            collect(note->tie_for());
            for (auto *span : note->spanner_for()) collect(span);
        }
    }
    if (!ref.index && found.size() > 1) return rejected(loia::format("{} matching '{}' elements, specify index", found.size(), *ref.type));
    const auto index = static_cast<loia::usize>(ref.index.value_or(0));
    if (index >= found.size())
        return selection_error(loia::format("no matching '{}' at index {}", *ref.type, index),
                               {SelectorError::Kind::ELEMENT_RANGE, ref.index.value_or(0), found.size()});
    return found[index];
}
} // namespace engrave::api
