module engrave;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.semantic;
import engrave.api.internal;

namespace engrave {
namespace {

struct ElementIdHash {
    using is_avalanching = void;

    loia::u64 operator()(const ElementId &id) const noexcept {
        return loia::hash_combine(loia::Hash<loia::u64>{}(id.hi), loia::Hash<loia::u64>{}(id.lo));
    }
};

using ElementIdSet = loia::HashSet<ElementId, ElementIdHash>;
using MeasureIndices = loia::HashMap<const engrave::score::Measure *, loia::i32>;

using Tick = engrave::score::Fraction;
using engrave::score::Chord;
using engrave::score::ChordRest;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::Measure;
using engrave::score::Note;
using engrave::score::NoteType;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::Spanner;
using engrave::score::Staff;
using engrave::score::TConv;
using engrave::score::TextBase;
using engrave::score::Tie;

constexpr int max_measures = 128;
constexpr loia::usize max_rows = 32768;
constexpr loia::usize max_text_bytes = 8 * 1024 * 1024;
constexpr loia::usize max_scan_work = 8 * 1024 * 1024;

struct ReadBudget {
    loia::usize rows = max_rows;
    loia::usize text_bytes = max_text_bytes;
};

struct ScanWork {
    loia::usize remaining = max_scan_work;
    bool exhausted = false;

    bool charge(loia::usize cost) noexcept {
        if (cost > remaining) {
            exhausted = true;
            return false;
        }
        remaining -= cost;
        return true;
    }
};

loia::Unexpected<Error> music_limit() {
    return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "too much music in one window; narrow the measure, staff or voice range"});
}

bool charge(loia::usize &remaining, loia::usize cost) {
    if (cost > remaining) return false;
    remaining -= cost;
    return true;
}

bool charge_text(ReadBudget &budget, loia::StrView text) { return charge(budget.text_bytes, text.size()); }

bool contains_sorted(const loia::Vec<int> &values, int target) {
    const auto it = loia::lower_bound(values.begin(), values.end(), target);
    return it != values.end() && *it == target;
}

Fraction written(Tick value) { return {value.numerator64(), value.denominator64()}; }

Fraction reduced(Tick value) {
    value.reduce();
    return written(value);
}

ElementId music_id(const EngravingObject &object) { return from_engine(object.eid()); }

loia::Optional<ElementId> optional_id(const EngravingObject *object) {
    if (object && object->eid().is_valid()) return music_id(*object);
    return loia::nullopt;
}

loia::Optional<ElementId> persisted_id(const EngravingObject &object) {
    if (object.eid().is_valid() && takes_id(object)) return music_id(object);
    return loia::nullopt;
}

loia::String token(loia::StrView value) { return loia::String(value); }

Position span_position(const Measure &measure, Tick tick, engrave::score::track_idx_t track, const MeasureIndices &indices,
                       const MeasureIndices &printed_numbers) {
    const auto found = indices.find(&measure);
    const auto printed = printed_numbers.find(&measure);
    const int staff = track == engrave::base::nidx ? -1 : static_cast<int>(engrave::score::track2staff(track));
    const int voice = track == engrave::base::nidx ? -1 : static_cast<int>(engrave::score::track2voice(track));
    return {music_id(measure),
            reduced(tick - measure.tick()),
            staff,
            voice,
            found == indices.end() ? -1 : found->second,
            printed == printed_numbers.end() ? -1 : printed->second};
}

struct MarkRead {
    MeasureMusic &bar;
    const loia::Vec<int> &staves;
    const loia::Vec<int> &voices;
    const MeasureIndices &measure_indices;
    const MeasureIndices &printed_numbers;
    engrave::score::semantic::LinkedMarkSet &seen_links;
    ReadBudget &budget;
    ScanWork &work;
};

bool charge_one(ReadBudget &budget, const loia::String &text) { return charge_text(budget, text.view()); }

bool charge_one(ReadBudget &budget, const loia::Optional<loia::String> &text) { return !text || charge_text(budget, text->view()); }

template <class... Texts>
bool charge_texts(ReadBudget &budget, const Texts &...texts) {
    return (charge_one(budget, texts) && ...);
}

bool charge_body(ReadBudget &budget, const MarkBody &body) {
    return loia::visit(
        [&](const auto &mark) {
            using T = loia::remove_cvref_t<decltype(mark)>;
            if constexpr (loia::SameAs<T, DynamicMark>) {
                return charge_texts(budget, mark.value, mark.custom_text);
            } else if constexpr (loia::SameAs<T, LyricMark>) {
                return charge_texts(budget, mark.text, mark.syllabic);
            } else if constexpr (loia::SameAs<T, HarmonyMark> || loia::SameAs<T, TextMark>) {
                return charge_texts(budget, mark.text);
            } else if constexpr (loia::SameAs<T, FermataMark> || loia::SameAs<T, ArticulationMark>) {
                return charge_texts(budget, mark.symbol);
            } else if constexpr (loia::SameAs<T, ClefMark>) {
                return charge_texts(budget, mark.clef);
            } else if constexpr (loia::SameAs<T, SlurMark>) {
                return charge_texts(budget, mark.direction);
            } else if constexpr (loia::SameAs<T, HairpinMark>) {
                return charge_texts(budget, mark.subtype, mark.begin_text, mark.continue_text);
            } else if constexpr (loia::SameAs<T, GlissandoMark>) {
                return charge_texts(budget, mark.subtype, mark.text);
            } else if constexpr (loia::SameAs<T, OttavaMark>) {
                return charge_texts(budget, mark.subtype, mark.begin_text, mark.continue_text, mark.end_text);
            } else if constexpr (loia::SameAs<T, PedalMark> || loia::SameAs<T, TextLineMark>) {
                return charge_texts(budget, mark.begin_text, mark.continue_text, mark.end_text, mark.begin_hook, mark.end_hook);
            } else if constexpr (loia::SameAs<T, OtherLineMark>) {
                return charge_texts(budget, mark.type, mark.subtype);
            } else {
                return charge_texts(budget, mark.subtype);
            }
        },
        body);
}

Result<void> append_mark(const EngravingItem &item, Mark mark, MarkRead &read) {
    mark.id = persisted_id(item);
    if (!charge(read.budget.rows, 1) || !charge_body(read.budget, mark.body)) return music_limit();
    read.bar.markings.push_back(loia::move(mark));
    return {};
}

loia::String symbol_token(engrave::score::SymId symbol) { return token(engrave::score::SymNames::name_for_sym_id(symbol)); }

Result<void> encode_mark_view(const engrave::score::semantic::MarkView &view, MarkRead &read) {
    using engrave::score::ElementType;
    using engrave::score::semantic::MarkOwner;
    if (!read.work.charge(1)) return music_limit();
    const auto &item = *view.item;
    const auto type = item.type();
    const auto at = [&](MarkScope scope, int staff, int voice) {
        return Mark{.scope = scope,
                    .start = {.at = {read.bar.measure.id, written(view.rtick), staff, voice, read.bar.measure.index,
                                     read.bar.measure.printed_measure}}};
    };
    if (view.owner == MarkOwner::SEGMENT_ELEMENT) {
        if (!view.segment || !engrave::score::semantic::mark_applies_to_selection(view, read.staves.as_span(), read.voices.as_span()))
            return {};
        auto mark = at(view.scope, static_cast<int>(view.staff), -1);
        if (type == ElementType::CLEF) {
            const auto *clef = engrave::score::to_clef(&item);
            if (clef->is_courtesy() || (!view.segment->is_clef_type() && !view.segment->is_header_clef_type())) return {};
            if (clef->is_header() && view.segment->tick().is_zero()) return {};
            mark.body = ClefMark{token(TConv::to_xml(clef->clef_type()))};
        } else if (type == ElementType::BAR_LINE) {
            using engrave::score::BarLineType;
            const auto subtype = engrave::score::to_bar_line(&item)->bar_line_type();
            if (subtype == BarLineType::NORMAL || subtype == BarLineType::START_REPEAT || subtype == BarLineType::END_REPEAT ||
                subtype == BarLineType::END_START_REPEAT)
                return {};
            mark.body = BarlineMark{token(TConv::to_xml(subtype))};
        } else {
            return {};
        }
        return append_mark(item, loia::move(mark), read);
    }

    if (view.owner == MarkOwner::SEGMENT_ANNOTATION || view.owner == MarkOwner::FRET_DIAGRAM) {
        if (type == ElementType::TEMPO_TEXT) return {};
        if (type == ElementType::DYNAMIC || type == ElementType::EXPRESSION) {
            if (!read.work.charge(read.staves.size() * read.voices.size())) return music_limit();
        }
        if (!engrave::score::semantic::mark_applies_to_selection(view, read.staves.as_span(), read.voices.as_span())) return {};
        if ((view.scope == MarkScope::SYSTEM || view.scope == MarkScope::INSTRUMENT) && view.link_group != 0 && item.is_text_base()) {
            // Count source text once per examined copy, even when only one copy can emit text.
            if (!read.work.charge(engrave::score::to_text_base(&item)->styled_text().size_hint())) return music_limit();
        }
        if (!engrave::score::semantic::mark_link_accept(view, read.seen_links)) return {};
        auto mark = at(view.scope, view.staff == engrave::base::nidx ? -1 : static_cast<int>(view.staff),
                       view.voice == engrave::base::nidx ? -1 : static_cast<int>(view.voice));
        switch (type) {
            case ElementType::DYNAMIC: {
                const auto &dynamic = static_cast<const engrave::score::Dynamic &>(item);
                if (dynamic.dynamic_type() == engrave::score::DynamicType::OTHER) {
                    mark.body = DynamicMark{dynamic.plain_text()};
                } else {
                    DynamicMark value{token(TConv::to_xml(dynamic.dynamic_type()))};
                    if (dynamic.has_custom_text()) {
                        loia::String text = dynamic.plain_text();
                        if (text != value.value) value.custom_text = loia::move(text);
                    }
                    mark.body = loia::move(value);
                }
                break;
            }
            case ElementType::FERMATA: mark.body = FermataMark{symbol_token(engrave::score::to_fermata(&item)->sym_id())}; break;
            case ElementType::HARMONY: mark.body = HarmonyMark{engrave::score::to_harmony(&item)->harmony_name()}; break;
            case ElementType::EXPRESSION:
            case ElementType::STAFF_TEXT:
            case ElementType::SYSTEM_TEXT:
            case ElementType::REHEARSAL_MARK:
                mark.body = TextMark{engrave::score::semantic::mark_text_kind(type), static_cast<const TextBase &>(item).plain_text()};
                break;
            default: return {};
        }
        return append_mark(item, loia::move(mark), read);
    }

    if (view.owner == MarkOwner::CHORD_REST || view.owner == MarkOwner::GRACE_CHORD) {
        if (!engrave::score::semantic::mark_applies_to_selection(view, read.staves.as_span(), read.voices.as_span())) return {};
        auto mark = at(view.scope, static_cast<int>(view.staff), static_cast<int>(view.voice));
        if (view.attachment && view.attachment->event) {
            mark.start.event = persisted_id(*view.attachment->event);
            if (view.attachment->grace) {
                mark.start.grace =
                    GraceAttachment{view.attachment->grace_after, view.attachment->grace_ordinal, persisted_id(*view.attachment->grace)};
            }
        }
        switch (type) {
            case ElementType::LYRICS: {
                const auto *lyric = engrave::score::to_lyrics(&item);
                LyricMark value{lyric->verse(), lyric->plain_text(), token(TConv::to_xml(lyric->syllabic()))};
                if (lyric->ticks() > Tick(0, 1)) value.melisma_ticks = reduced(lyric->ticks());
                mark.body = loia::move(value);
                break;
            }
            case ElementType::ARTICULATION:
            case ElementType::ORNAMENT: {
                const auto *articulation = engrave::score::to_articulation(&item);
                auto symbol = articulation->text_type() == engrave::score::ArticulationTextType::NO_TEXT ?
                                  symbol_token(articulation->sym_id()) :
                                  token(TConv::to_xml(articulation->text_type()));
                mark.body = ArticulationMark{loia::move(symbol), articulation->is_ornament()};
                break;
            }
            case ElementType::ARPEGGIO:
            case ElementType::CHORD_BRACKET:
                mark.body = ArpeggioMark{loia::String(api::arpeggio_token(engrave::score::to_arpeggio(&item)->arpeggio_type()))};
                break;
            case ElementType::TREMOLO_SINGLECHORD:
                mark.body = TremoloMark{token(TConv::to_xml(static_cast<const engrave::score::TremoloSingleChord &>(item).tremolo_type()))};
                break;
            case ElementType::TREMOLO_TWOCHORD: {
                const auto &tremolo = static_cast<const engrave::score::TremoloTwoChord &>(item);
                if (const auto *end = tremolo.chord2(); end && end->measure()) {
                    mark.end = MarkAnchor{
                        .at = span_position(*end->measure(), end->tick(), end->track(), read.measure_indices, read.printed_numbers),
                        .event = persisted_id(*end)};
                }
                mark.body = TremoloMark{token(TConv::to_xml(tremolo.tremolo_type())), true};
                break;
            }
            default: return {};
        }
        return append_mark(item, loia::move(mark), read);
    }
    return {};
}

loia::Optional<TieLink> tie_link(const Tie *tie, bool incoming) {
    const auto id = optional_id(tie);
    if (!id) return loia::nullopt;
    return TieLink{*id, optional_id(incoming ? tie->start_note() : tie->end_note())};
}

Result<loia::Vec<NoteMusic>> read_notes(const Chord &chord, const Staff &staff, Tick tick, ReadBudget &budget) {
    if (!charge(budget.rows, chord.notes().size())) return music_limit();
    const bool drums = staff.is_drum_staff(tick);
    const auto *kit = drums ? staff.origin_part(tick)->instrument(tick)->drumset() : nullptr;
    loia::Vec<NoteMusic> notes;
    notes.reserve(chord.notes().size());
    for (const auto *note : chord.notes()) {
        NoteMusic row{.id = music_id(*note), .incoming = tie_link(note->tie_back(), true), .outgoing = tie_link(note->tie_for(), false)};
        row.attrs.ghost = note->ghost();
        row.attrs.dead = note->dead_note();
        const auto pv = engrave::score::semantic::pitch_view(*note);
        if (const auto authored_head = note->authored_head_group()) {
            const bool report = drums ? (!kit || !engrave::score::pitch_is_valid(pv.stored) || !kit->is_valid(pv.stored) ||
                                         *authored_head != kit->note_head(pv.stored)) :
                                        (*authored_head != engrave::score::NoteHeadGroup::HEAD_NORMAL);
            if (report) {
                row.attrs.head = token(TConv::to_xml(*authored_head));
                if (!charge_text(budget, *row.attrs.head)) return music_limit();
            }
        }
        if (drums) {
            DrumNote drum{pv.stored};
            if (kit && engrave::score::pitch_is_valid(pv.stored) && kit->is_valid(pv.stored)) {
                loia::String name = kit->name(pv.stored);
                if (!charge_text(budget, name)) return music_limit();
                drum.kit_name = loia::move(name);
            }
            row.pitch = loia::move(drum);
        } else {
            row.pitch = PitchedNote{pv.sounding, engrave::score::semantic::spell_pitch(pv.sounding, pv.tpc_concert),
                                    engrave::score::semantic::spell_pitch(pv.notated, pv.tpc_written)};
        }
        notes.push_back(loia::move(row));
    }
    return notes;
}

GraceKind grace_kind(NoteType kind) {
    switch (kind) {
        case NoteType::APPOGGIATURA: return GraceKind::Appoggiatura;
        case NoteType::ACCIACCATURA: return GraceKind::Acciaccatura;
        case NoteType::GRACE4: return GraceKind::Grace4;
        case NoteType::GRACE8_AFTER: return GraceKind::Grace8After;
        case NoteType::GRACE16: return GraceKind::Grace16;
        case NoteType::GRACE16_AFTER: return GraceKind::Grace16After;
        case NoteType::GRACE32: return GraceKind::Grace32;
        case NoteType::GRACE32_AFTER: return GraceKind::Grace32After;
        case NoteType::NORMAL:
        case NoteType::INVALID: break;
    }
    check(false, "grace chord has an invalid note type");
    return GraceKind::Appoggiatura;
}

Result<loia::Vec<GraceMusic>> read_graces(const engrave::score::GraceNotesView &graces, const Staff &staff, Tick tick, ReadBudget &budget) {
    loia::Vec<GraceMusic> result;
    for (const auto *grace : graces) {
        if (!charge(budget.rows, 1)) return music_limit();
        auto notes = read_notes(*grace, staff, tick, budget);
        if (!notes) return loia::Unexpected(loia::move(notes.error()));
        result.push_back({music_id(*grace), grace_kind(grace->note_type()), reduced(grace->ticks()), loia::move(*notes)});
    }
    return result;
}

Result<MusicEvent> read_event(const ChordRest &source, const Staff &staff, const Measure &measure, MusicWindow &window,
                              ElementIdSet &seen_tuplets, ReadBudget &budget) {
    if (!charge(budget.rows, 1)) return music_limit();
    const auto tick = source.tick();
    MusicEvent event{music_id(source), reduced(tick - measure.tick()), reduced(source.ticks()), reduced(source.actual_ticks())};
    for (auto *tuplet = source.tuplet(); tuplet; tuplet = tuplet->tuplet()) {
        if (!charge(budget.rows, 1)) return music_limit();
        const auto id = music_id(*tuplet);
        event.tuplet_path.push_back(id);
        if (seen_tuplets.insert(id).second) {
            const auto ratio = tuplet->ratio();
            window.tuplets.push_back({id, ratio.numerator(), ratio.denominator(), reduced(tuplet->base_len().fraction())});
        }
    }
    loia::reverse(event.tuplet_path.begin(), event.tuplet_path.end());
    if (source.is_measure_repeat()) {
        event.body = RestMusic{false, static_cast<const engrave::score::MeasureRepeat &>(source).num_measures()};
        return event;
    }
    if (source.is_rest()) {
        event.body = RestMusic{source.is_full_measure_rest()};
        return event;
    }
    const auto &chord = static_cast<const Chord &>(source);
    auto notes = read_notes(chord, staff, tick, budget);
    if (!notes) return loia::Unexpected(loia::move(notes.error()));
    auto before = read_graces(chord.grace_notes_before(), staff, tick, budget);
    if (!before) return loia::Unexpected(loia::move(before.error()));
    auto after = read_graces(chord.grace_notes_after(), staff, tick, budget);
    if (!after) return loia::Unexpected(loia::move(after.error()));
    event.body = ChordMusic{loia::move(*notes), loia::move(*before), loia::move(*after)};
    return event;
}

Result<void> read_segment_signatures(const Segment &segment, MarkRead &read) {
    const auto tick = reduced(segment.tick());
    if (segment.is_time_sig_type() || segment.is_key_sig_type()) {
        for (int staff : read.staves) {
            if (!read.work.charge(1)) return music_limit();
            const auto *item = segment.element(engrave::score::staff2track(staff));
            if (!item || item->generated()) continue;
            SignatureInfo signature{.tick = tick, .staff = staff};
            if (item->is_time_sig()) {
                const auto *time = engrave::score::to_time_sig(item);
                if (time->is_courtesy()) continue;
                signature.type = "TimeSig";
                signature.timesig = written(time->sig());
            } else if (item->is_key_sig()) {
                const auto *key = engrave::score::to_key_sig(item);
                if (key->is_courtesy()) continue;
                signature.type = "KeySig";
                signature.key = static_cast<int>(key->concert_key());
                signature.written_key = static_cast<int>(key->key());
            } else {
                continue;
            }
            if (!charge(read.budget.rows, 1)) return music_limit();
            signature.id = persisted_id(*item);
            read.bar.signature_changes.push_back(loia::move(signature));
        }
    }
    for (const auto *item : segment.annotations()) {
        if (!read.work.charge(1)) return music_limit();
        if (!item || item->generated() || !item->is_tempo_text()) continue;
        if (!charge(read.budget.rows, 1)) return music_limit();
        const auto *tempo = engrave::score::to_tempo_text(item);
        loia::String text = tempo->readable_text();
        if (!charge_text(read.budget, text)) return music_limit();
        loia::Optional<Fraction> beat_unit;
        if (const auto dur = tempo->duration(); dur.is_valid() && dur.fraction().is_not_zero()) {
            beat_unit = reduced(dur.fraction());
        }
        read.bar.signature_changes.push_back({"Tempo",
                                              tick,
                                              -1,
                                              {},
                                              0,
                                              loia::round(tempo->tempo().val * 60.0 * 1e4) / 1e4,
                                              loia::move(text),
                                              persisted_id(*tempo),
                                              beat_unit});
    }
    return {};
}

Result<loia::Vec<int>> selection(loia::Vec<int> indices, int count, loia::StrView label) {
    if (indices.empty()) {
        if (count > static_cast<int>(max_rows)) return music_limit();
        for (int index = 0; index < count; ++index) indices.push_back(index);
    } else {
        loia::sort(indices.begin(), indices.end());
        loia::usize write = 0;
        for (loia::usize read = 0; read < indices.size(); ++read) {
            if (write == 0 || indices[read] != indices[write - 1]) indices[write++] = indices[read];
        }
        indices.resize(write);
        if (indices.front() < 0 || indices.back() >= count)
            return loia::Unexpected(
                Error{.code = ErrorCode::INVALID_ARGUMENT,
                      .message = loia::String(label) + " selection is outside the score",
                      .reason = Reason::INDEX_OUT_OF_RANGE,
                      .field = loia::String(label),
                      .range = IndexRange{label == "staff" ? IndexRange::Kind::STAFF : IndexRange::Kind::VOICE,
                                          indices.front() < 0 ? indices.front() : indices.back(), static_cast<loia::usize>(count)}});
    }
    return indices;
}

const Measure *source_measure(const Score &score, Tick tick) {
    auto *measure = score.tick2measure(tick);
    while (measure && tick < measure->tick()) measure = measure->prev_measure();
    if (measure && tick <= measure->end_tick()) return measure;
    return nullptr;
}

// Where a grace chord sits among its principal's graces.
loia::Optional<GraceAttachment> grace_attachment(const Chord &grace, const Chord *&principal) {
    const auto *owner = grace.ownership_parent();
    principal = owner && owner->is_chord() ? engrave::score::to_chord(owner) : nullptr;
    if (!principal) return loia::nullopt;
    for (bool after : loia::Array{false, true}) {
        int ordinal = 0;
        for (const auto *candidate : after ? principal->grace_notes_after() : principal->grace_notes_before()) {
            if (candidate == &grace) return GraceAttachment{after, ordinal, optional_id(&grace)};
            ++ordinal;
        }
    }
    return loia::nullopt;
}

MarkAnchor span_anchor(const Spanner &span, const Measure &measure, Tick tick, bool end, const MeasureIndices &indices,
                       const MeasureIndices &printed_numbers) {
    MarkAnchor anchor{.at = span_position(measure, tick, end ? span.effective_track2() : span.track(), indices, printed_numbers)};
    const auto *attached = end ? span.end_element() : span.start_element();
    // The track and tick cannot distinguish a grace anchor from its principal.
    const auto narrow_to_grace = [&](const Chord &chord) {
        const Chord *principal = nullptr;
        if (!chord.is_grace()) return false;
        if (auto grace = grace_attachment(chord, principal)) {
            anchor.event = optional_id(principal);
            anchor.grace = loia::move(grace);
        } else {
            anchor.event = optional_id(&chord);
        }
        return true;
    };
    if (span.anchor() == Spanner::Anchor::NOTE) {
        anchor.event = optional_id(attached);
        if (attached && attached->is_note()) {
            const auto &note = *engrave::score::to_note(attached);
            if (const auto *chord = note.chord()) {
                const auto &notes = chord->notes();
                anchor.note = static_cast<loia::i32>(loia::find(notes.begin(), notes.end(), &note) - notes.begin());
                const Chord *principal = nullptr;
                if (chord->is_grace()) anchor.grace = grace_attachment(*chord, principal);
            }
        }
        return anchor;
    }
    if (span.anchor() == Spanner::Anchor::MEASURE) {
        anchor.event = music_id(measure);
        return anchor;
    }
    if (span.system_flag()) return anchor;
    if (span.anchor() == Spanner::Anchor::CHORDREST && attached && attached->is_chord() && attached->score() == measure.score() &&
        attached->tick() == tick && narrow_to_grace(*engrave::score::to_chord(attached)))
        return anchor;
    const auto track = end ? span.effective_track2() : span.track();
    if (track == engrave::base::nidx) return anchor;
    const auto *segment = measure.find_segment(engrave::score::SegmentType::CHORD_REST, tick);
    if (!segment) return anchor;
    anchor.event = optional_id(segment->element(track));
    if (!anchor.event && span.anchor() == Spanner::Anchor::SEGMENT && !span.is_voice_specific())
        anchor.event = optional_id(segment->first_element(engrave::score::track2staff(track)));
    return anchor;
}

bool span_selected(const Spanner &source, const loia::Vec<int> &staves, const loia::Vec<int> &voices) {
    return engrave::score::semantic::span_applies_to_selection(source, staves.as_span(), voices.as_span());
}

loia::Optional<loia::String> hook_token(engrave::score::HookType hook) {
    using engrave::score::HookType;
    switch (hook) {
        case HookType::NONE: return loia::nullopt;
        case HookType::HOOK_90: return loia::String("hook_90");
        case HookType::HOOK_45: return loia::String("hook_45");
        case HookType::HOOK_90T: return loia::String("hook_90t");
        case HookType::ARROW: return loia::String("arrow");
        case HookType::ARROW_FILLED: return loia::String("arrow_filled");
        case HookType::ROSETTE: return loia::String("rosette");
    }
    return loia::nullopt;
}

loia::Optional<loia::String> line_text(const Spanner &source, loia::String text) {
    if (text.empty()) return loia::nullopt;
    loia::String plain = engrave::score::rich_to_plain(text.view(), source.score());
    if (plain.empty()) return loia::nullopt;
    return plain;
}

// What a line shows beside its ends. Each kind keeps the fields its mark has.
struct LineRead {
    loia::Optional<loia::String> subtype;
    loia::Optional<loia::String> direction;
    bool niente = false;
    loia::Optional<loia::String> text;
    loia::Optional<loia::String> begin_text;
    loia::Optional<loia::String> continue_text;
    loia::Optional<loia::String> end_text;
    loia::Optional<loia::String> begin_hook;
    loia::Optional<loia::String> end_hook;

    bool has_detail() const { return direction || niente || text || begin_text || continue_text || end_text || begin_hook || end_hook; }
};

LineRead read_line(const Spanner &source) {
    using engrave::score::DirectionV;
    using engrave::score::Pid;
    using engrave::score::PropertyFlags;
    using engrave::score::TextLineBase;
    LineRead line;
    if (source.is_slur()) {
        const auto direction = engrave::score::to_slur(&source)->slur_direction();
        if (direction == DirectionV::UP) line.direction = loia::String("up");
        if (direction == DirectionV::DOWN) line.direction = loia::String("down");
    } else if (source.is_hairpin()) {
        const auto &hairpin = *engrave::score::to_hairpin(&source);
        const auto name = api::hairpin_token(hairpin.hairpin_type());
        if (!name.empty()) line.subtype = loia::String(name);
        line.niente = hairpin.hairpin_circled_tip();
        if (hairpin.property_flags(Pid::BEGIN_TEXT) != PropertyFlags::STYLED) line.begin_text = line_text(source, hairpin.begin_text());
        if (hairpin.property_flags(Pid::CONTINUE_TEXT) != PropertyFlags::STYLED)
            line.continue_text = line_text(source, hairpin.continue_text());
    } else if (source.is_glissando()) {
        const auto &gliss = *engrave::score::to_glissando(&source);
        line.subtype = loia::String(gliss.glissando_type() == engrave::score::GlissandoType::WAVY ? "wavy" : "straight");
        if (gliss.property_flags(Pid::GLISS_TEXT) != PropertyFlags::STYLED) line.text = line_text(source, gliss.text());
    } else if (source.is_trill()) {
        line.subtype = token(TConv::to_xml(engrave::score::to_trill(&source)->trill_type()));
    } else if (source.is_ottava()) {
        const auto &ottava = *engrave::score::to_ottava(&source);
        line.subtype = loia::String(engrave::score::Ottava::ottava_type_name(ottava.ottava_type()));
        if (ottava.property_flags(Pid::BEGIN_TEXT) != PropertyFlags::STYLED) line.begin_text = line_text(source, ottava.begin_text());
        if (ottava.property_flags(Pid::CONTINUE_TEXT) != PropertyFlags::STYLED)
            line.continue_text = line_text(source, ottava.continue_text());
        if (ottava.property_flags(Pid::END_TEXT) != PropertyFlags::STYLED) line.end_text = line_text(source, ottava.end_text());
    } else if (source.is_pedal() || source.is_text_line()) {
        const auto &text_line = static_cast<const TextLineBase &>(source);
        line.begin_text = line_text(source, text_line.begin_text());
        line.continue_text = line_text(source, text_line.continue_text());
        line.end_text = line_text(source, text_line.end_text());
        line.begin_hook = hook_token(text_line.begin_hook_type());
        line.end_hook = hook_token(text_line.end_hook_type());
    }
    return line;
}

// A hairpin carries the voice assignment a dynamic does; every other line has the scope of its kind.
MarkScope line_scope(const Spanner &source) {
    using engrave::score::VoiceAssignment;
    if (!source.is_hairpin()) return engrave::score::semantic::mark_scope(source);
    switch (engrave::score::to_hairpin(&source)->voice_assignment()) {
        case VoiceAssignment::ALL_VOICE_IN_INSTRUMENT: return MarkScope::INSTRUMENT;
        case VoiceAssignment::CURRENT_VOICE_ONLY: return MarkScope::VOICE;
        case VoiceAssignment::ALL_VOICE_IN_STAFF: break;
    }
    return MarkScope::STAFF;
}

MarkBody line_body(const Spanner &source, LineRead line) {
    auto subtype = [&] { return line.subtype.value_or(loia::String{}); };
    if (source.is_slur()) return SlurMark{loia::move(line.direction)};
    if (source.is_hairpin()) return HairpinMark{subtype(), line.niente, loia::move(line.begin_text), loia::move(line.continue_text)};
    if (source.is_glissando()) return GlissandoMark{subtype(), loia::move(line.text)};
    if (source.is_trill()) return TrillMark{subtype()};
    if (source.is_ottava())
        return OttavaMark{subtype(), loia::move(line.begin_text), loia::move(line.continue_text), loia::move(line.end_text)};
    if (source.is_pedal())
        return PedalMark{loia::move(line.begin_text), loia::move(line.continue_text), loia::move(line.end_text),
                         loia::move(line.begin_hook), loia::move(line.end_hook)};
    if (source.is_text_line())
        return TextLineMark{loia::move(line.begin_text), loia::move(line.continue_text), loia::move(line.end_text),
                            loia::move(line.begin_hook), loia::move(line.end_hook)};
    return OtherLineMark{source.type_name(), loia::move(line.subtype)};
}

engrave::score::semantic::SpanView make_span_view(const Spanner &source, const Measure &start, const Measure &finish, const Position &from,
                                                  const Position &to, const LineRead &line) {
    const auto text = [](const loia::Optional<loia::String> &value) { return value.value_or(loia::String{}); };
    return {
        .spanner = &source,
        .start_measure = &start,
        .end_measure = &finish,
        .start_measure_index = from.measure_index,
        .end_measure_index = to.measure_index,
        .start_offset = Tick(from.offset.num, from.offset.den),
        .end_offset = Tick(to.offset.num, to.offset.den),
        .start_staff = from.staff < 0 ? engrave::base::nidx : static_cast<engrave::score::staff_idx_t>(from.staff),
        .start_voice = from.voice < 0 ? engrave::base::nidx : static_cast<engrave::score::voice_idx_t>(from.voice),
        .end_staff = to.staff < 0 ? engrave::base::nidx : static_cast<engrave::score::staff_idx_t>(to.staff),
        .end_voice = to.voice < 0 ? engrave::base::nidx : static_cast<engrave::score::voice_idx_t>(to.voice),
        .scope = engrave::score::semantic::mark_scope(source),
        .type_name = source.type_name(),
        .subtype = text(line.subtype),
        .has_detail = line.has_detail(),
        .niente = line.niente,
        .direction = text(line.direction),
        .text = text(line.text),
        .begin_text = text(line.begin_text),
        .continue_text = text(line.continue_text),
        .end_text = text(line.end_text),
        .begin_hook = text(line.begin_hook),
        .end_hook = text(line.end_hook),
    };
}

struct ProjectedSpan {
    engrave::score::semantic::SpanView view;
    Mark music;
    loia::usize seq = 0;
};

struct OrderedVolta {
    VoltaMusic volta;
    loia::usize seq = 0;
};

struct SpanSink {
    loia::Vec<ProjectedSpan> &spanners;
    loia::Vec<OrderedVolta> &voltas;
};

struct PendingSpanner {
    loia::i32 bar_offset = 0;
    loia::usize seq = 0;
    const Spanner *spanner = nullptr;
};

Result<void> project_span(const Score &score, const Spanner &source, Tick begin, Tick end, const loia::Vec<int> &staves,
                          const loia::Vec<int> &voices, const MeasureIndices &indices, const MeasureIndices &printed_numbers,
                          ElementIdSet &seen, SpanSink sink, loia::usize seq, ReadBudget &budget, ScanWork &work,
                          bool charge_entry_work = true) {
    if (charge_entry_work && !work.charge(1)) return music_limit();
    const auto start_tick = source.tick();
    const auto end_tick = source.tick2();
    const auto anchor = source.anchor();
    const bool includes_end = anchor == Spanner::Anchor::CHORDREST || anchor == Spanner::Anchor::NOTE;
    if (start_tick >= end || end_tick < begin || (end_tick == begin && start_tick < begin && !includes_end)) return {};
    const auto id = optional_id(&source);
    if (!id || seen.contains(*id)) return {};
    if (source.has_voice_assignment_properties() && !work.charge(staves.size() * voices.size())) return music_limit();
    if (!span_selected(source, staves, voices)) return {};
    const auto *start = source_measure(score, start_tick);
    const auto *finish = source_measure(score, end_tick);
    if (finish && anchor == Spanner::Anchor::MEASURE && end_tick == finish->tick() && end_tick > start_tick)
        finish = finish->prev_measure();
    if (!finish && end_tick == score.last_measure()->end_tick()) finish = score.last_measure();
    if (!start || !finish) return {};
    if (!charge(budget.rows, 1) || !charge_text(budget, source.type_name())) return music_limit();
    seen.insert(*id);
    const auto from = span_position(*start, start_tick, source.track(), indices, printed_numbers);
    const auto to = span_position(*finish, end_tick, source.effective_track2(), indices, printed_numbers);
    if (source.is_volta()) {
        const auto &volta = static_cast<const engrave::score::Volta &>(source);
        const auto &src_endings = volta.endings();
        if (!charge(budget.rows, src_endings.size())) return music_limit();
        loia::Vec<int> endings(src_endings.data(), src_endings.data() + src_endings.size());
        sink.voltas.push_back({{*id, from, to, loia::move(endings), volta.volta_type() == engrave::score::Volta::Type::CLOSED}, seq});
        return {};
    }
    auto line = read_line(source);
    auto view = make_span_view(source, *start, *finish, from, to, line);
    Mark mark{.id = *id,
              .scope = line_scope(source),
              .start = span_anchor(source, *start, start_tick, false, indices, printed_numbers),
              .end = span_anchor(source, *finish, end_tick, true, indices, printed_numbers),
              .body = line_body(source, loia::move(line))};
    // A segment line that reaches the end of its last bar cannot name that onset as a position.
    mark.end->bar_end = anchor == Spanner::Anchor::SEGMENT && end_tick == finish->end_tick() && end_tick > finish->tick();
    if (!charge_body(budget, mark.body)) return music_limit();
    sink.spanners.push_back({loia::move(view), loia::move(mark), seq});
    return {};
}

Result<void> scan_measure_note_spans(const Score &score, const Measure &measure, Tick begin, Tick end, const loia::Vec<int> &staves,
                                     const loia::Vec<int> &voices, const MeasureIndices &indices, const MeasureIndices &printed_numbers,
                                     ElementIdSet &seen, SpanSink sink, ReadBudget &budget, ScanWork &work) {
    if (!work.charge(1)) return music_limit();
    auto note_spans = [&](const Chord &chord, bool in_window) -> Result<void> {
        if (!work.charge(1 + chord.notes().size())) return music_limit();
        Result<void> status;
        for (const auto *note : chord.notes()) {
            engrave::score::for_each_note_owned_spanner(*note, [&](const Spanner &span) {
                const auto *start = span.start_element();
                if (!in_window && (!start || start->score() != note->score())) return true;
                status = project_span(score, span, begin, end, staves, voices, indices, printed_numbers, seen, sink, 0, budget, work);
                return status.has_value();
            });
            if (!status) return status;
        }
        return {};
    };
    const auto staff_selected = [&](int staff) { return contains_sorted(staves, staff); };
    for (auto *segment : measure.segments_view(engrave::score::SegmentType::CHORD_REST)) {
        if (segment->tick() >= end) break;
        if (!work.charge(1)) return music_limit();
        // Scan every track so cross-staff note lines starting on an excluded staff
        // and ending on a selected staff are still discovered via spanner_for().
        const loia::usize ntracks = score.ntracks();
        for (loia::usize track = 0; track < ntracks; ++track) {
            const auto *item = segment->element(track);
            if (!item || !item->is_chord()) continue;
            const auto &chord = *engrave::score::to_chord(item);
            const bool in_window = chord.tick() >= begin && staff_selected(static_cast<int>(engrave::score::track2staff(track)));
            if (auto result = note_spans(chord, in_window); !result) return result;
            for (const auto *grace : chord.grace_notes()) {
                if (auto result = note_spans(*grace, in_window); !result) return result;
            }
        }
    }
    return {};
}

Result<void> collect_pending(const Score &score, const Spanner &spanner, Tick begin, Tick max_end, loia::i32 first_measure, loia::i32 count,
                             const MeasureIndices &indices, loia::usize seq, loia::Vec<PendingSpanner> &out, ScanWork &work) {
    if (!work.charge(1)) return music_limit();
    const auto start_tick = spanner.tick();
    const auto end_tick = spanner.tick2();
    const auto anchor = spanner.anchor();
    const bool includes_end = anchor == Spanner::Anchor::CHORDREST || anchor == Spanner::Anchor::NOTE;
    if (start_tick >= max_end || end_tick < begin || (end_tick == begin && start_tick < begin && !includes_end)) return {};
    loia::i32 bar_offset = 0;
    if (start_tick >= begin) {
        const auto *start = source_measure(score, start_tick);
        if (!start) return {};
        const auto found = indices.find(start);
        if (found == indices.end()) return {};
        if (found->second >= first_measure + count) return {};
        if (found->second > first_measure) bar_offset = found->second - first_measure;
    }
    out.push_back({bar_offset, seq, &spanner});
    return {};
}

Result<void> read_spans(const Score &score, Tick begin, Tick end, const loia::Vec<int> &staves, const loia::Vec<int> &voices,
                        const MeasureIndices &indices, const MeasureIndices &printed_numbers, MusicWindow &window, ReadBudget &budget,
                        ScanWork &work) {
    ElementIdSet seen;
    loia::Vec<ProjectedSpan> projected_spanners;
    loia::Vec<OrderedVolta> ordered_voltas;
    SpanSink sink{projected_spanners, ordered_voltas};
    for (const auto &[tick, spanner] : score.spanner()) {
        if (auto result = project_span(score, *spanner, begin, end, staves, voices, indices, printed_numbers, seen, sink, 0, budget, work);
            !result)
            return result;
    }
    for (const auto *spanner : score.unmanaged_spanners()) {
        if (auto result = project_span(score, *spanner, begin, end, staves, voices, indices, printed_numbers, seen, sink, 0, budget, work);
            !result)
            return result;
    }
    // Note-owned lines can start before the window and end after it.
    for (auto *measure : score.measures_view()) {
        if (measure->tick() >= end) break;
        if (auto result =
                scan_measure_note_spans(score, *measure, begin, end, staves, voices, indices, printed_numbers, seen, sink, budget, work);
            !result)
            return result;
    }
    loia::stable_sort(projected_spanners.begin(), projected_spanners.end(), [](const ProjectedSpan &a, const ProjectedSpan &b) noexcept {
        return engrave::score::semantic::span_order(a.view, b.view);
    });
    window.spanners.reserve(projected_spanners.size());
    for (auto &entry : projected_spanners) window.spanners.push_back(loia::move(entry.music));
    window.voltas.reserve(ordered_voltas.size());
    for (auto &entry : ordered_voltas) window.voltas.push_back(loia::move(entry.volta));
    return {};
}

struct ReadContext {
    const Score *score = nullptr;
    loia::Vec<int> staves;
    loia::Vec<int> voices;
    MeasureIndices indices;
    MeasureIndices printed_numbers;
    const Measure *first_measure = nullptr;
    Tick begin;
    Tick max_end;
    loia::i32 count = 0;
    MusicWindow window;
    ReadBudget budget;
    ScanWork work;
};

Result<ReadContext> prepare_read(const Document &doc, const MusicRange &range, bool enforce_max_measures) {
    DocAccess::impl(doc).engine->check_thread();
    auto selected = select_score(*DocAccess::impl(doc).master, range.score);
    if (!selected) return loia::Unexpected(loia::move(selected.error()));
    const auto &score = **selected;
    if (range.first_measure < 0 || range.measure_count <= 0)
        return loia::Unexpected(
            Error{ErrorCode::INVALID_ARGUMENT, "the music window needs a nonnegative measure index and a positive count"});
    if (enforce_max_measures && range.measure_count > max_measures) return music_limit();
    auto staves = selection(range.staves, static_cast<int>(score.nstaves()), "staff");
    if (!staves) return loia::Unexpected(loia::move(staves.error()));
    auto voices = selection(range.voices, engrave::score::voices, "voice");
    if (!voices) return loia::Unexpected(loia::move(voices.error()));

    ReadContext ctx;
    ctx.score = &score;
    ctx.staves = loia::move(*staves);
    ctx.voices = loia::move(*voices);

    const Measure *measure = nullptr;
    const Measure *last_candidate = nullptr;
    const auto target_last = static_cast<loia::i64>(range.first_measure) + range.measure_count - 1;
    loia::i32 measure_count = 0;
    loia::i32 printed_count = 0;
    for (const auto *bar : score.measures_view()) {
        if (!ctx.work.charge(1)) return music_limit();
        if (measure_count == range.first_measure) measure = bar;
        if (static_cast<loia::i64>(measure_count) <= target_last) last_candidate = bar;
        ctx.printed_numbers.emplace(bar, bar->exclude_from_numbering() ? 0 : ++printed_count);
        ctx.indices.emplace(bar, measure_count++);
    }
    if (!measure)
        return loia::Unexpected(
            Error{.code = ErrorCode::INVALID_ARGUMENT,
                  .message = "measure: outside score; expected an existing bar",
                  .reason = Reason::INDEX_OUT_OF_RANGE,
                  .field = loia::String("measure"),
                  .range = IndexRange{IndexRange::Kind::MEASURE, range.first_measure, static_cast<loia::usize>(measure_count)}});
    const auto remaining = measure_count - range.first_measure;
    if (range.measure_count > remaining && !range.clamp_to_score_end)
        return loia::Unexpected(
            Error{ErrorCode::INVALID_ARGUMENT, "count: window extends past score; expected a count within the remaining bars"});
    ctx.count = loia::min(range.measure_count, remaining);
    ctx.first_measure = measure;
    ctx.begin = measure->tick();
    ctx.max_end = last_candidate ? last_candidate->end_tick() : measure->end_tick();

    ctx.window.score = range.score;
    ctx.window.revision = DocAccess::impl(doc).revision;
    if (!charge(ctx.budget.rows, ctx.staves.size())) return music_limit();
    for (int staff_index : ctx.staves) {
        const auto &staff = *score.staff(staff_index);
        const auto *meter = staff.time_sig(ctx.begin);
        const auto transpose = staff.transpose(ctx.begin);
        const auto key = staff.concert_key(ctx.begin);
        const auto wkey = staff.key(ctx.begin);
        loia::String part_name = staff.part()->part_name();
        loia::String instrument_id = staff.origin_part(ctx.begin)->instrument_id(ctx.begin);
        loia::String clef = token(TConv::to_xml(staff.clef(ctx.begin)));
        if (!charge_text(ctx.budget, part_name) || !charge_text(ctx.budget, instrument_id) || !charge_text(ctx.budget, clef))
            return music_limit();
        ctx.window.staves.push_back({staff_index,
                                     loia::move(part_name),
                                     loia::move(instrument_id),
                                     written(meter ? meter->sig() : measure->timesig()),
                                     key == engrave::score::Key::INVALID ? 0 : static_cast<int>(key),
                                     {transpose.diatonic, transpose.chromatic},
                                     staff.is_drum_staff(ctx.begin),
                                     loia::move(clef),
                                     wkey == engrave::score::Key::INVALID ? 0 : static_cast<int>(wkey)});
    }
    return ctx;
}

Result<MeasureMusic> read_measure_body(const Score &score, const Measure &current, loia::i32 measure_index, loia::i32 printed_measure,
                                       const loia::Vec<int> &staves, const loia::Vec<int> &voices, const MeasureIndices &indices,
                                       const MeasureIndices &printed_numbers, engrave::score::semantic::LinkedMarkSet &seen_links,
                                       MusicWindow &window, ElementIdSet &seen_tuplets, ReadBudget &budget, ScanWork &work) {
    MeasureMusic bar{{music_id(current), measure_index, reduced(current.tick()), reduced(current.ticks()), printed_measure,
                      current.exclude_from_numbering()},
                     current.repeat_start(),
                     current.repeat_end(),
                     current.repeat_end() ? current.repeat_count() : 1};
    if (current.section_break())
        bar.layout_break = "section";
    else if (current.page_break())
        bar.layout_break = "page";
    else if (current.line_break())
        bar.layout_break = "line";
    else if (current.no_break())
        bar.layout_break = "nobreak";
    MarkRead marks{bar, staves, voices, indices, printed_numbers, seen_links, budget, work};
    for (const auto *segment : current.segments_view()) {
        if (!work.charge(1)) return music_limit();
        if (auto result = read_segment_signatures(*segment, marks); !result) return loia::Unexpected(loia::move(result.error()));
    }
    const auto projected = engrave::score::semantic::measure_marks(current);
    for (const auto &view : projected->marks) {
        if (auto result = encode_mark_view(view, marks); !result) return loia::Unexpected(loia::move(result.error()));
    }
    for (int staff : staves) {
        for (int voice : voices) {
            VoiceEvents lane{staff, voice};
            const auto track = engrave::score::staff2track(staff, voice);
            for (const auto *segment : current.segments_view(engrave::score::SegmentType::CHORD_REST)) {
                if (!work.charge(1)) return music_limit();
                const auto *item = segment->element(track);
                if (!item || (!item->is_chord() && !item->is_rest() && !item->is_measure_repeat())) continue;
                if (item->is_rest() && engrave::score::to_rest(item)->is_gap()) continue;
                auto event = read_event(*engrave::score::to_chord_rest(item), *score.staff(staff), current, window, seen_tuplets, budget);
                if (!event) return loia::Unexpected(loia::move(event.error()));
                lane.events.push_back(loia::move(*event));
            }
            if (!lane.events.empty()) bar.voices.push_back(loia::move(lane));
        }
    }
    return bar;
}

} // namespace

Result<MusicWindow> Document::read_music(const MusicRange &range) const {
    auto prepared = prepare_read(*this, range, true);
    if (!prepared) return loia::Unexpected(loia::move(prepared.error()));
    auto &ctx = *prepared;
    const auto &score = *ctx.score;

    auto end = ctx.begin;
    ElementIdSet seen_tuplets;
    engrave::score::semantic::LinkedMarkSet seen_links;
    loia::i32 index = 0;
    for (const auto *current : score.measures_view().from(ctx.first_measure->list_index())) {
        if (index >= ctx.count) break;
        const auto printed_it = ctx.printed_numbers.find(current);
        const auto printed_num = printed_it == ctx.printed_numbers.end() ? 0 : printed_it->second;
        auto bar = read_measure_body(score, *current, range.first_measure + index++, printed_num, ctx.staves, ctx.voices, ctx.indices,
                                     ctx.printed_numbers, seen_links, ctx.window, seen_tuplets, ctx.budget, ctx.work);
        if (!bar) return loia::Unexpected(loia::move(bar.error()));
        ctx.window.measures.push_back(loia::move(*bar));
        end = current->end_tick();
    }
    if (auto result =
            read_spans(score, ctx.begin, end, ctx.staves, ctx.voices, ctx.indices, ctx.printed_numbers, ctx.window, ctx.budget, ctx.work);
        !result)
        return loia::Unexpected(loia::move(result.error()));
    return loia::move(ctx.window);
}

Result<MusicReadPage> Document::read_music(const MusicRange &range, const WindowPrintOptions &print) const {
    if (print.max_bytes == 0) {
        auto window = read_music(range);
        if (!window) return loia::Unexpected(loia::move(window.error()));
        auto text = print_window(*window, print);
        return MusicReadPage{loia::move(*window), loia::move(text)};
    }

    auto prepared = prepare_read(*this, range, false);
    if (!prepared) return loia::Unexpected(loia::move(prepared.error()));
    auto &ctx = *prepared;
    const auto &score = *ctx.score;

    loia::Vec<PendingSpanner> pending_managed;
    loia::usize managed_seq = 0;
    for (const auto &[tick, spanner] : score.spanner()) {
        if (auto result = collect_pending(score, *spanner, ctx.begin, ctx.max_end, range.first_measure, ctx.count, ctx.indices,
                                          managed_seq++, pending_managed, ctx.work);
            !result) {
            return loia::Unexpected(loia::move(result.error()));
        }
    }
    loia::Vec<PendingSpanner> pending_unmanaged;
    loia::usize unmanaged_seq = 0;
    for (const auto *spanner : score.unmanaged_spanners()) {
        if (auto result = collect_pending(score, *spanner, ctx.begin, ctx.max_end, range.first_measure, ctx.count, ctx.indices,
                                          unmanaged_seq++, pending_unmanaged, ctx.work);
            !result) {
            return loia::Unexpected(loia::move(result.error()));
        }
    }
    const auto pending_order = [](const PendingSpanner &a, const PendingSpanner &b) noexcept {
        return a.bar_offset != b.bar_offset ? a.bar_offset < b.bar_offset : a.seq < b.seq;
    };
    loia::sort(pending_managed.begin(), pending_managed.end(), pending_order);
    loia::sort(pending_unmanaged.begin(), pending_unmanaged.end(), pending_order);

    api::WindowTextBuilder builder{print, range.first_measure};
    builder.write_header(ctx.window.score, ctx.window.staves.as_span());

    ElementIdSet seen_tuplets;
    ElementIdSet seen_spans;
    engrave::score::semantic::LinkedMarkSet seen_links;
    loia::Vec<ProjectedSpan> managed_spanners, unmanaged_spanners, note_spanners;
    loia::Vec<OrderedVolta> managed_voltas, unmanaged_voltas, note_voltas;
    loia::usize managed_cursor = 0, unmanaged_cursor = 0;
    loia::Optional<loia::i32> next_measure;

    loia::i32 k = 0;
    for (const auto *current : score.measures_view().from(ctx.first_measure->list_index())) {
        if (k >= ctx.count) break;
        if (k > 0 && builder.budget_exhausted()) {
            next_measure = range.first_measure + k;
            break;
        }

        const auto prev_tuplets = ctx.window.tuplets.size();
        const auto rollback_bar = [&] {
            for (loia::usize i = prev_tuplets; i < ctx.window.tuplets.size(); ++i) {
                seen_tuplets.erase(ctx.window.tuplets[i].id);
                builder.erase_tuplet(ctx.window.tuplets[i].id);
            }
            ctx.window.tuplets.resize(prev_tuplets);
            next_measure = range.first_measure + k;
        };

        const auto printed_it = ctx.printed_numbers.find(current);
        const auto printed_num = printed_it == ctx.printed_numbers.end() ? 0 : printed_it->second;
        auto bar = read_measure_body(score, *current, range.first_measure + k, printed_num, ctx.staves, ctx.voices, ctx.indices,
                                     ctx.printed_numbers, seen_links, ctx.window, seen_tuplets, ctx.budget, ctx.work);
        if (!bar) {
            if (k > 0 && !ctx.work.exhausted && bar.error().code == ErrorCode::RESOURCE_LIMIT) {
                rollback_bar();
                break;
            }
            return loia::Unexpected(loia::move(bar.error()));
        }

        loia::Vec<ProjectedSpan> bar_managed_spanners, bar_unmanaged_spanners, bar_note_spanners;
        loia::Vec<OrderedVolta> bar_managed_voltas, bar_unmanaged_voltas, bar_note_voltas;
        const auto bar_end = current->end_tick();
        auto collect_bar_spans = [&]() -> Result<void> {
            while (managed_cursor < pending_managed.size() && pending_managed[managed_cursor].bar_offset <= k) {
                const auto &entry = pending_managed[managed_cursor++];
                if (auto result =
                        project_span(score, *entry.spanner, ctx.begin, bar_end, ctx.staves, ctx.voices, ctx.indices, ctx.printed_numbers,
                                     seen_spans, {bar_managed_spanners, bar_managed_voltas}, entry.seq, ctx.budget, ctx.work, false);
                    !result) {
                    return result;
                }
            }
            while (unmanaged_cursor < pending_unmanaged.size() && pending_unmanaged[unmanaged_cursor].bar_offset <= k) {
                const auto &entry = pending_unmanaged[unmanaged_cursor++];
                if (auto result =
                        project_span(score, *entry.spanner, ctx.begin, bar_end, ctx.staves, ctx.voices, ctx.indices, ctx.printed_numbers,
                                     seen_spans, {bar_unmanaged_spanners, bar_unmanaged_voltas}, entry.seq, ctx.budget, ctx.work, false);
                    !result) {
                    return result;
                }
            }
            if (k == 0) {
                for (const auto *prior : score.measures_view()) {
                    if (prior->tick() >= ctx.begin) break;
                    if (auto result = scan_measure_note_spans(score, *prior, ctx.begin, bar_end, ctx.staves, ctx.voices, ctx.indices,
                                                              ctx.printed_numbers, seen_spans, {bar_note_spanners, bar_note_voltas},
                                                              ctx.budget, ctx.work);
                        !result) {
                        return result;
                    }
                }
            }
            return scan_measure_note_spans(score, *current, ctx.begin, bar_end, ctx.staves, ctx.voices, ctx.indices, ctx.printed_numbers,
                                           seen_spans, {bar_note_spanners, bar_note_voltas}, ctx.budget, ctx.work);
        };
        if (auto result = collect_bar_spans(); !result) {
            if (k > 0 && !ctx.work.exhausted && result.error().code == ErrorCode::RESOURCE_LIMIT) {
                rollback_bar();
                break;
            }
            return loia::Unexpected(loia::move(result.error()));
        }

        for (loia::usize i = prev_tuplets; i < ctx.window.tuplets.size(); ++i) {
            builder.add_tuplet(ctx.window.tuplets[i]);
        }

        loia::usize owned = 0;
        for (const auto &entry : bar_managed_spanners) owned += builder.line_tail_bytes(entry.music);
        for (const auto &entry : bar_unmanaged_spanners) owned += builder.line_tail_bytes(entry.music);
        for (const auto &entry : bar_note_spanners) owned += builder.line_tail_bytes(entry.music);
        for (const auto &entry : bar_managed_voltas) owned += builder.volta_tail_bytes(entry.volta);
        for (const auto &entry : bar_unmanaged_voltas) owned += builder.volta_tail_bytes(entry.volta);
        for (const auto &entry : bar_note_voltas) owned += builder.volta_tail_bytes(entry.volta);

        if (!builder.try_append_bar(*bar, owned)) {
            rollback_bar();
            break;
        }

        ctx.window.measures.push_back(loia::move(*bar));
        const auto append_vec = [](auto &dst, auto &src) {
            dst.reserve(dst.size() + src.size());
            for (auto &item : src) dst.push_back(loia::move(item));
        };
        append_vec(managed_spanners, bar_managed_spanners);
        append_vec(unmanaged_spanners, bar_unmanaged_spanners);
        append_vec(note_spanners, bar_note_spanners);
        append_vec(managed_voltas, bar_managed_voltas);
        append_vec(unmanaged_voltas, bar_unmanaged_voltas);
        append_vec(note_voltas, bar_note_voltas);
        ++k;
    }

    const auto seq_order = [](const auto &a, const auto &b) noexcept { return a.seq < b.seq; };
    loia::sort(managed_spanners.begin(), managed_spanners.end(), seq_order);
    loia::sort(unmanaged_spanners.begin(), unmanaged_spanners.end(), seq_order);
    loia::sort(managed_voltas.begin(), managed_voltas.end(), seq_order);
    loia::sort(unmanaged_voltas.begin(), unmanaged_voltas.end(), seq_order);

    loia::Vec<ProjectedSpan> projected_spanners;
    projected_spanners.reserve(managed_spanners.size() + unmanaged_spanners.size() + note_spanners.size());
    for (auto &entry : managed_spanners) projected_spanners.push_back(loia::move(entry));
    for (auto &entry : unmanaged_spanners) projected_spanners.push_back(loia::move(entry));
    for (auto &entry : note_spanners) projected_spanners.push_back(loia::move(entry));
    loia::stable_sort(projected_spanners.begin(), projected_spanners.end(), [](const ProjectedSpan &a, const ProjectedSpan &b) noexcept {
        return engrave::score::semantic::span_order(a.view, b.view);
    });
    ctx.window.spanners.reserve(projected_spanners.size());
    for (auto &entry : projected_spanners) ctx.window.spanners.push_back(loia::move(entry.music));

    ctx.window.voltas.reserve(managed_voltas.size() + unmanaged_voltas.size() + note_voltas.size());
    for (auto &entry : managed_voltas) ctx.window.voltas.push_back(loia::move(entry.volta));
    for (auto &entry : unmanaged_voltas) ctx.window.voltas.push_back(loia::move(entry.volta));
    for (auto &entry : note_voltas) ctx.window.voltas.push_back(loia::move(entry.volta));

    auto text = builder.finish(ctx.window.spanners.as_span(), ctx.window.voltas.as_span(), next_measure);
    return MusicReadPage{loia::move(ctx.window), loia::move(text)};
}

} // namespace engrave
