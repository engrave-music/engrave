module engrave.api.internal;

import loia;
import engrave.score.dom;
import engrave.score.types;
import engrave.score.semantic;

namespace engrave::api {
namespace {
using engrave::score::ElementType;
using engrave::score::EngravingItem;

loia::Unexpected<Error> rejected(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

loia::Unexpected<Error> selection_error(loia::String message, SelectorError detail) {
    Error error{ErrorCode::EDIT_REJECTED, loia::move(message)};
    error.selector = detail;
    if (detail.kind == SelectorError::Kind::NOTE_REQUIRED)
        error.reason = Reason::NOTE_SELECTOR_REQUIRED;
    else {
        error.reason = Reason::INDEX_OUT_OF_RANGE;
        error.range = IndexRange{detail.kind == SelectorError::Kind::NOTE_RANGE ? IndexRange::Kind::NOTE : IndexRange::Kind::ELEMENT,
                                 detail.index, detail.count};
    }
    return loia::Unexpected(loia::move(error));
}

bool ascii_iequal(loia::StrView a, loia::StrView b) noexcept {
    if (a.size() != b.size()) return false;
    for (loia::usize i = 0; i < a.size(); ++i) {
        auto ca = static_cast<unsigned char>(a[i]);
        auto cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        if (ca != cb) return false;
    }
    return true;
}

bool matches(const EngravingItem &item, loia::StrView type) {
    if (item.type_name() == type || ascii_iequal(item.type_name(), type)) return true;
    const auto line = spanner_name(type);
    if (!line.empty()) return item.type_name() == line;
    switch (item.type()) {
        case ElementType::LYRICS: return ascii_iequal(type, "lyric");
        case ElementType::ARTICULATION: return ascii_iequal(type, "articulation");
        case ElementType::ORNAMENT: return ascii_iequal(type, "ornament");
        case ElementType::VOLTA: return ascii_iequal(type, "volta");
        case ElementType::ARPEGGIO: return ascii_iequal(type, "arpeggio");
        case ElementType::TREMOLO_SINGLECHORD:
        case ElementType::TREMOLO_TWOCHORD: return ascii_iequal(type, "tremolo");
        case ElementType::FERMATA: return ascii_iequal(type, "fermata");
        case ElementType::HARMONY: return ascii_iequal(type, "harmony");
        case ElementType::DYNAMIC: return ascii_iequal(type, "dynamic");
        case ElementType::TEMPO_TEXT: return ascii_iequal(type, "tempo") || ascii_iequal(type, "tempotext");
        case ElementType::BAR_LINE: return ascii_iequal(type, "barline");
        case ElementType::CLEF: return ascii_iequal(type, "clef");
        case ElementType::KEYSIG: return ascii_iequal(type, "keysignature") || ascii_iequal(type, "key_sig");
        case ElementType::TIMESIG: return ascii_iequal(type, "timesignature") || ascii_iequal(type, "time_sig");
        case ElementType::EXPRESSION: return ascii_iequal(type, "expression") || ascii_iequal(type, "text");
        case ElementType::REHEARSAL_MARK: return ascii_iequal(type, "rehearsal_mark") || ascii_iequal(type, "text");
        case ElementType::STAFF_TEXT: return ascii_iequal(type, "staff_text") || ascii_iequal(type, "text");
        case ElementType::SYSTEM_TEXT: return ascii_iequal(type, "system_text") || ascii_iequal(type, "text");
        case ElementType::TIE: return ascii_iequal(type, "tie");
        case ElementType::CHORD: return ascii_iequal(type, "chord");
        case ElementType::REST: return ascii_iequal(type, "rest");
        default: return false;
    }
}
} // namespace

template <typename NotePtr>
static Result<NotePtr> selected_note_impl(auto &chord, const ElementAt &at, PitchDomain mode) {
    const auto &notes = chord.notes();
    if (at.note_index) {
        if (static_cast<loia::usize>(*at.note_index) >= notes.size())
            return selection_error("the requested note is outside the chord",
                                   {SelectorError::Kind::NOTE_RANGE, *at.note_index, notes.size()});
        return notes[*at.note_index];
    }
    if (at.pitch) {
        const auto &staff = *chord.staff();
        const auto tick = chord.tick();
        auto pitch = entry_pitch(*at.pitch, staff, tick, mode, 0, false);
        if (!pitch) return loia::Unexpected(pitch.error());
        const bool apply_linked = !staff.is_drum_staff(tick) && (mode == PitchDomain::Concert || !at.pitch->spelled);
        NotePtr found = nullptr;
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
    for (const auto *note : notes) {
        const auto pv = engrave::score::semantic::pitch_view(*note);
        const auto pitch = engrave::score::semantic::spell_pitch(pv.sounding, pv.tpc_concert);
        static constexpr loia::StrView accidentals[] = {"bbb", "bb", "b", "", "#", "##", "###"};
        loia::format_to(list, "{}{}{}{}", list.empty() ? "" : ", ", "CDEFGAB"[int(pitch.step)], accidentals[pitch.alter + 3], pitch.octave);
    }
    return selection_error(loia::format("select a note by index or pitch from concert pitches [{}]", list),
                           {SelectorError::Kind::NOTE_REQUIRED});
}

Result<engrave::score::Note *> selected_note(engrave::score::Chord &chord, const ElementAt &at, PitchDomain mode) {
    return selected_note_impl<engrave::score::Note *>(chord, at, mode);
}

Result<const engrave::score::Note *> selected_note(const engrave::score::Chord &chord, const ElementAt &at, PitchDomain mode) {
    return selected_note_impl<const engrave::score::Note *>(chord, at, mode);
}

template <typename ObjectPtr>
static Result<ObjectPtr> element_at_impl(auto &measure, const ElementAt &ref, Selector selector, PitchDomain mode) {
    constexpr bool is_const = loia::is_const_v<loia::remove_pointer_t<ObjectPtr>>;
    using ItemPtr = loia::conditional_t<is_const, const EngravingItem *, EngravingItem *>;
    const auto &at = ref.at;
    auto &score = *measure.score();
    const bool bad_staff = static_cast<loia::usize>(at.staff) >= score.nstaves();
    if (bad_staff || static_cast<loia::usize>(at.voice) >= engrave::score::voices)
        return loia::Unexpected(Error{.code = ErrorCode::EDIT_REJECTED,
                                      .message = "staff or voice is outside the score",
                                      .reason = Reason::INDEX_OUT_OF_RANGE,
                                      .range = bad_staff ? IndexRange{IndexRange::Kind::STAFF, at.staff, score.nstaves()} :
                                                           IndexRange{IndexRange::Kind::VOICE, at.voice, engrave::score::voices}});
    auto offset = *to_reduced_engine_fraction(at.offset);
    const bool barline = ref.type && (*ref.type == "barline" || *ref.type == "BarLine");
    const bool boundary = barline || (ref.type && (*ref.type == "clef" || *ref.type == "Clef"));
    if (barline && !ref.offset_explicit) offset = measure.ticks();
    if (offset.numerator64() < 0 || offset > measure.ticks() || (!boundary && offset == measure.ticks()))
        return rejected("offset is outside the measure");
    const auto track = engrave::score::staff2track(at.staff, at.voice);
    auto *segment = measure.find_segment_r(engrave::score::SegmentType::CHORD_REST, offset);
    ItemPtr item = segment ? segment->element(track) : nullptr;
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

    loia::Vec<ItemPtr> found;
    auto collect = [&](ItemPtr candidate) {
        if (candidate && !candidate->generated() && matches(*candidate, *ref.type) &&
            loia::find(found.begin(), found.end(), candidate) == found.end())
            found.push_back(candidate);
    };
    // Shared semantic projection guarantees selector order matches read_music mark order.
    const bool include_system = !(at.staff > 0 && *ref.type == "text");
    const auto marks =
        engrave::score::semantic::marks_at(measure, offset, static_cast<engrave::score::staff_idx_t>(at.staff),
                                           static_cast<engrave::score::voice_idx_t>(at.voice), ref.voice_explicit, include_system);
    for (const auto &mark : marks) {
        if (mark.item) collect(score.resolve(mark.item->template dom_handle<EngravingItem>()));
    }
    if (cr) collect(cr);
    const auto sum = measure.tick() + offset;
    const auto onset = to_reduced_engine_fraction({sum.numerator64(), sum.denominator64()});
    if (!onset)
        return loia::Unexpected(Error{.code = ErrorCode::EDIT_REJECTED,
                                      .message = "the offset produces an unrepresentable score position",
                                      .reason = Reason::UNREPRESENTABLE_TIME});
    const auto tick = *onset;
    const auto spans = score.spanner();
    for (auto it = spans.lower_bound(tick.ticks()); it != spans.end() && it->first == tick.ticks(); ++it) {
        ItemPtr span = it->second;
        if (span->track() == track && span->tick() == tick) collect(span);
    }
    for (ItemPtr span : score.unmanaged_spanners())
        if (span->track() == track && span->tick() == tick) collect(span);
    if (chord) {
        for (const auto *note : chord->notes()) {
            collect(note->tie_for());
            for (ItemPtr span : note->spanner_for()) collect(span);
        }
    }
    if (!ref.index && found.size() > 1) return rejected(loia::format("{} matching '{}' elements, specify index", found.size(), *ref.type));
    const auto index = static_cast<loia::usize>(ref.index.value_or(0));
    if (index >= found.size())
        return selection_error(loia::format("the requested '{}' is missing", *ref.type),
                               {SelectorError::Kind::ELEMENT_RANGE, ref.index.value_or(0), found.size()});
    return found[index];
}

Result<engrave::score::EngravingObject *> element_at(engrave::score::Measure &measure, const ElementAt &ref, Selector selector,
                                                     PitchDomain mode) {
    return element_at_impl<engrave::score::EngravingObject *>(measure, ref, selector, mode);
}

Result<const engrave::score::EngravingObject *> element_at(const engrave::score::Measure &measure, const ElementAt &ref, Selector selector,
                                                           PitchDomain mode) {
    return element_at_impl<const engrave::score::EngravingObject *>(measure, ref, selector, mode);
}
} // namespace engrave::api
