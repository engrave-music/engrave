module engrave;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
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

Position span_position(const Measure &measure, Tick tick, engrave::score::track_idx_t track, const MeasureIndices &indices) {
    const auto found = indices.find(&measure);
    const int staff = track == engrave::base::nidx ? -1 : static_cast<int>(engrave::score::track2staff(track));
    const int voice = track == engrave::base::nidx ? -1 : static_cast<int>(engrave::score::track2voice(track));
    return {music_id(measure), reduced(tick - measure.tick()), staff, voice, found == indices.end() ? -1 : found->second};
}

loia::Array<loia::StrView, 2> mark_text(const MarkPayload &payload) {
    return loia::visit(
        [](const auto &mark) -> loia::Array<loia::StrView, 2> {
            using Mark = loia::remove_cvref_t<decltype(mark)>;
            if constexpr (loia::SameAs<Mark, DynamicMark>) {
                return {mark.value.view(), mark.custom_text ? mark.custom_text->view() : loia::StrView{}};
            } else if constexpr (loia::SameAs<Mark, LyricMark>) {
                return {mark.text.view(), mark.syllabic.view()};
            } else if constexpr (loia::SameAs<Mark, HarmonyMark> || loia::SameAs<Mark, TextMark>) {
                return {mark.text.view(), loia::StrView{}};
            } else if constexpr (loia::SameAs<Mark, FermataMark> || loia::SameAs<Mark, ArticulationMark>) {
                return {mark.symbol.view(), loia::StrView{}};
            } else if constexpr (loia::SameAs<Mark, ArpeggioMark> || loia::SameAs<Mark, TremoloMark> || loia::SameAs<Mark, BarlineMark>) {
                return {mark.subtype.view(), loia::StrView{}};
            } else if constexpr (loia::SameAs<Mark, ClefMark>) {
                return {mark.clef.view(), loia::StrView{}};
            } else {
                static_assert(false, "handle text for every MarkPayload alternative");
            }
        },
        payload);
}

bool mark_before(const MarkMusic &a, const MarkMusic &b) noexcept {
    if (a.offset != b.offset) return a.offset < b.offset;
    if (a.scope != b.scope) return a.scope < b.scope;
    if (a.staff != b.staff) return a.staff < b.staff;
    if (a.voice != b.voice) return a.voice < b.voice;
    if (a.payload.index() != b.payload.index()) return a.payload.index() < b.payload.index();
    const auto *ta = loia::get_if<TextMark>(&a.payload);
    const auto *tb = loia::get_if<TextMark>(&b.payload);
    const auto ka = ta ? ta->kind : TextMark::Kind::EXPRESSION;
    const auto kb = tb ? tb->kind : TextMark::Kind::EXPRESSION;
    if (ka != kb) return ka < kb;
    if (const auto *lyric = loia::get_if<LyricMark>(&a.payload)) return lyric->verse < loia::get<LyricMark>(b.payload).verse;
    // Equal keys retain the DOM order used by occurrence selectors.
    return false;
}

struct LinkedMarkKey {
    loia::u32 link_group_id;
    engrave::score::ElementType type;
    const engrave::score::Part *part;
    loia::i64 num;
    loia::i64 den;

    friend bool operator==(const LinkedMarkKey &, const LinkedMarkKey &) = default;
};

struct LinkedMarkKeyHash {
    using is_avalanching = void;

    loia::u64 operator()(const LinkedMarkKey &key) const noexcept {
        loia::u64 h = loia::Hash<loia::u32>{}(key.link_group_id);
        h = loia::hash_combine(h, loia::Hash<engrave::score::ElementType>{}(key.type));
        h = loia::hash_combine(h, loia::Hash<const void *>{}(key.part));
        h = loia::hash_combine(h, loia::Hash<loia::i64>{}(key.num));
        h = loia::hash_combine(h, loia::Hash<loia::i64>{}(key.den));
        return h;
    }
};

using LinkedMarkSet = loia::HashSet<LinkedMarkKey, LinkedMarkKeyHash>;

struct MarkRead {
    MeasureMusic &bar;
    const loia::Vec<int> &staves;
    const loia::Vec<int> &voices;
    const MeasureIndices &measure_indices;
    LinkedMarkSet &seen_links;
    ReadBudget &budget;
    loia::usize &work;
};

Result<void> append_mark(const EngravingItem &item, MarkMusic mark, MarkRead &read) {
    mark.id = persisted_id(item);
    if (!charge(read.budget.rows, 1)) return music_limit();
    for (auto text : mark_text(mark.payload)) {
        if (!charge_text(read.budget, text)) return music_limit();
    }
    read.bar.markings.push_back(loia::move(mark));
    return {};
}

loia::String symbol_token(engrave::score::SymId symbol) { return token(engrave::score::SymNames::name_for_sym_id(symbol)); }

bool applies_to_selection(const EngravingItem &item, const loia::Vec<int> &staves, const loia::Vec<int> &voices) {
    return loia::any_of(staves.begin(), staves.end(), [&](int staff) {
        return loia::any_of(voices.begin(), voices.end(),
                            [&](int voice) { return item.element_applies_to_track(engrave::score::staff2track(staff, voice)); });
    });
}

Result<bool> first_linked_annotation(const EngravingItem &item, MarkScope scope, MarkRead &read) {
    // Staff and voice rows describe the individual source objects and their own anchors.
    if (scope != MarkScope::SYSTEM && scope != MarkScope::INSTRUMENT) return true;
    const loia::u32 link_group_id = item.link_group_id();
    if (link_group_id == 0) return true;
    // Count source text once per examined copy, even when only one copy can emit text.
    if (item.is_text_base() && !charge(read.work, engrave::score::to_text_base(&item)->xml_text().size())) return music_limit();
    const auto tick = reduced(item.tick());
    const auto *part = scope == MarkScope::INSTRUMENT ? item.part() : nullptr;
    return read.seen_links.insert(LinkedMarkKey{link_group_id, item.type(), part, tick.num, tick.den}).second;
}

Result<void> read_annotation(const EngravingItem &item, Fraction offset, MarkRead &read) {
    using engrave::score::ElementType;
    const auto type = item.type();
    if (type == ElementType::FRET_DIAGRAM) {
        const auto *harmony = engrave::score::to_fret_diagram(&item)->harmony();
        if (!harmony) return {};
        if (!charge(read.work, 1)) return music_limit();
        if (harmony->generated()) return {};
        return read_annotation(*harmony, offset, read);
    }
    MarkMusic mark{.offset = offset, .scope = api::annotation_scope(item)};
    if (mark.scope == MarkScope::SYSTEM) {
        if (read.staves.empty()) return {};
    } else {
        if (item.track() == engrave::base::nidx) return {};
        mark.staff = static_cast<int>(item.staff_idx());
        if (type == ElementType::DYNAMIC || type == ElementType::EXPRESSION) {
            if (!charge(read.work, read.staves.size() * read.voices.size())) return music_limit();
            if (!applies_to_selection(item, read.staves, read.voices)) return {};
            if (mark.scope == MarkScope::VOICE) mark.voice = static_cast<int>(item.voice());
        } else if (!contains_sorted(read.staves, mark.staff)) {
            return {};
        }
    }
    const auto first = first_linked_annotation(item, mark.scope, read);
    if (!first.is_ok()) return loia::Unexpected(first.error());
    if (!*first) return {};
    switch (type) {
        case ElementType::DYNAMIC: {
            const auto &dynamic = static_cast<const engrave::score::Dynamic &>(item);
            if (dynamic.dynamic_type() == engrave::score::DynamicType::OTHER) {
                mark.payload = DynamicMark{dynamic.plain_text()};
            } else {
                DynamicMark value{token(TConv::to_xml(dynamic.dynamic_type()))};
                if (dynamic.has_custom_text()) {
                    loia::String text = dynamic.plain_text();
                    if (text != value.value) value.custom_text = loia::move(text);
                }
                mark.payload = loia::move(value);
            }
            break;
        }
        case ElementType::FERMATA: mark.payload = FermataMark{symbol_token(engrave::score::to_fermata(&item)->sym_id())}; break;
        case ElementType::HARMONY: mark.payload = HarmonyMark{engrave::score::to_harmony(&item)->harmony_name()}; break;
        case ElementType::EXPRESSION:
        case ElementType::STAFF_TEXT:
        case ElementType::SYSTEM_TEXT:
        case ElementType::REHEARSAL_MARK: {
            mark.payload = TextMark{api::text_kind(type), static_cast<const TextBase &>(item).plain_text()};
            break;
        }
        default: return {};
    }
    return append_mark(item, loia::move(mark), read);
}

Result<void> read_structural_mark(const EngravingItem &item, const Segment &segment, MarkRead &read) {
    const auto staff = static_cast<int>(item.staff_idx());
    if (item.generated() || !contains_sorted(read.staves, staff)) return {};
    MarkMusic mark{.offset = reduced(segment.rtick()), .staff = staff};
    if (item.is_clef()) {
        const auto *clef = engrave::score::to_clef(&item);
        if (clef->is_courtesy() || (!segment.is_clef_type() && !segment.is_header_clef_type())) return {};
        if (clef->is_header() && segment.tick().is_zero()) return {};
        mark.payload = ClefMark{token(TConv::to_xml(clef->clef_type()))};
    } else if (item.is_bar_line()) {
        using engrave::score::BarLineType;
        const auto subtype = engrave::score::to_bar_line(&item)->bar_line_type();
        if (subtype == BarLineType::NORMAL || subtype == BarLineType::START_REPEAT || subtype == BarLineType::END_REPEAT ||
            subtype == BarLineType::END_START_REPEAT)
            return {};
        mark.payload = BarlineMark{token(TConv::to_xml(subtype))};
    } else {
        return {};
    }
    return append_mark(item, loia::move(mark), read);
}

Result<void> read_event_marks(const ChordRest &source, MarkMusic mark, MarkRead &read) {
    for (const auto *lyric : source.lyrics()) {
        if (!charge(read.work, 1)) return music_limit();
        if (lyric->generated()) continue;
        LyricMark value{lyric->verse(), lyric->plain_text(), token(TConv::to_xml(lyric->syllabic()))};
        if (lyric->ticks() > Tick(0, 1)) value.melisma_ticks = reduced(lyric->ticks());
        mark.payload = loia::move(value);
        if (auto result = append_mark(*lyric, mark, read); !result) return result;
    }
    if (!source.is_chord()) return {};
    const auto &chord = static_cast<const Chord &>(source);
    for (const auto *articulation : chord.articulations()) {
        if (!charge(read.work, 1)) return music_limit();
        if (articulation->generated()) continue;
        auto symbol = articulation->text_type() == engrave::score::ArticulationTextType::NO_TEXT ?
                          symbol_token(articulation->sym_id()) :
                          token(TConv::to_xml(articulation->text_type()));
        mark.payload = ArticulationMark{loia::move(symbol), articulation->is_ornament()};
        if (auto result = append_mark(*articulation, mark, read); !result) return result;
    }
    if (const auto *arpeggio = chord.arpeggio()) {
        if (!charge(read.work, 1)) return music_limit();
        if (!arpeggio->generated()) {
            mark.payload = ArpeggioMark{loia::String(api::arpeggio_token(arpeggio->arpeggio_type()))};
            if (auto result = append_mark(*arpeggio, mark, read); !result) return result;
        }
    }
    if (const auto *tremolo = chord.tremolo_single_chord()) {
        if (!charge(read.work, 1)) return music_limit();
        if (!tremolo->generated()) {
            mark.payload = TremoloMark{token(TConv::to_xml(tremolo->tremolo_type()))};
            if (auto result = append_mark(*tremolo, mark, read); !result) return result;
        }
    }
    if (const auto *tremolo = chord.tremolo_two_chord()) {
        if (!charge(read.work, 1)) return music_limit();
        if (!tremolo->generated() && tremolo->chord1() == &chord) {
            TremoloMark value{token(TConv::to_xml(tremolo->tremolo_type())), true};
            if (const auto *end = tremolo->chord2()) {
                value.end_event = persisted_id(*end);
                if (const auto *measure = end->measure())
                    value.end = span_position(*measure, end->tick(), end->track(), read.measure_indices);
            }
            mark.payload = loia::move(value);
            if (auto result = append_mark(*tremolo, mark, read); !result) return result;
        }
    }
    return {};
}

Result<void> read_attached_marks(const ChordRest &event, Fraction offset, int staff, int voice, MarkRead &read) {
    MarkMusic mark{
        .offset = offset, .scope = MarkScope::VOICE, .staff = staff, .voice = voice, .attachment = MarkAttachment{persisted_id(event)}};
    if (auto result = read_event_marks(event, mark, read); !result) return result;
    if (!event.is_chord()) return {};
    const auto &chord = static_cast<const Chord &>(event);
    for (bool after : loia::Array{false, true}) {
        int ordinal = 0;
        const auto graces = after ? chord.grace_notes_after() : chord.grace_notes_before();
        for (const auto *grace : graces) {
            if (!charge(read.work, 1)) return music_limit();
            mark.attachment->grace = GraceAttachment{after, ordinal++, persisted_id(*grace)};
            if (auto result = read_event_marks(*grace, mark, read); !result) return result;
        }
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
    const auto transpose = staff.transpose(tick);
    loia::Vec<NoteMusic> notes;
    notes.reserve(chord.notes().size());
    for (const auto *note : chord.notes()) {
        NoteMusic row{.id = music_id(*note), .incoming = tie_link(note->tie_back(), true), .outgoing = tie_link(note->tie_for(), false)};
        row.ghost = note->ghost();
        row.dead = note->dead_note();
        const int pitch = note->pitch();
        if (const auto authored_head = note->authored_head_group()) {
            const bool report = drums ? (!kit || !engrave::score::pitch_is_valid(pitch) || !kit->is_valid(pitch) ||
                                         *authored_head != kit->note_head(pitch)) :
                                        (*authored_head != engrave::score::NoteHeadGroup::HEAD_NORMAL);
            if (report) {
                row.head = token(TConv::to_xml(*authored_head));
                if (!charge_text(budget, *row.head)) return music_limit();
            }
        }
        if (drums) {
            DrumNote drum{pitch};
            if (kit && engrave::score::pitch_is_valid(pitch) && kit->is_valid(pitch)) {
                loia::String name = kit->name(pitch);
                if (!charge_text(budget, name)) return music_limit();
                drum.kit_name = loia::move(name);
            }
            row.pitch = loia::move(drum);
        } else {
            const int sounding = api::sounding_pitch(*note);
            row.pitch =
                PitchedNote{sounding, api::spelling(sounding, note->tpc1()), api::spelling(pitch - transpose.chromatic, note->tpc2())};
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

Result<void> read_segment_marks(const Segment &segment, MarkRead &read) {
    using engrave::score::SegmentType;
    const auto tick = reduced(segment.tick());
    const auto offset = reduced(segment.rtick());
    if (segment.is_time_sig_type() || segment.is_key_sig_type()) {
        for (int staff : read.staves) {
            if (!charge(read.work, 1)) return music_limit();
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
            } else {
                continue;
            }
            if (!charge(read.budget.rows, 1)) return music_limit();
            signature.id = persisted_id(*item);
            read.bar.signature_changes.push_back(loia::move(signature));
        }
    }
    if (segment.is_type(SegmentType::CLEF_TYPES | SegmentType::BAR_LINE_TYPES)) {
        for (const auto *item : segment.elist()) {
            if (!charge(read.work, 1)) return music_limit();
            if (item) {
                if (auto result = read_structural_mark(*item, segment, read); !result) return result;
            }
        }
    }
    for (const auto *item : segment.annotations()) {
        if (!charge(read.work, 1)) return music_limit();
        if (!item || item->generated()) continue;
        if (item->is_tempo_text()) {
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
        } else if (auto result = read_annotation(*item, offset, read); !result) {
            return result;
        }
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
            return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::String(label) + " selection is outside the score"});
    }
    return indices;
}

const Measure *source_measure(const Score &score, Tick tick) {
    auto *measure = score.tick2measure(tick);
    while (measure && tick < measure->tick()) measure = measure->prev_measure();
    if (measure && tick <= measure->end_tick()) return measure;
    return nullptr;
}

loia::Optional<ElementId> source_anchor(const Spanner &span, const Measure &measure, Tick tick, bool end) {
    const auto *attached = end ? span.end_element() : span.start_element();
    if (span.anchor() == Spanner::Anchor::NOTE) return optional_id(attached);
    if (span.anchor() == Spanner::Anchor::MEASURE) return music_id(measure);
    if (span.system_flag()) return loia::nullopt;
    // The track and tick cannot distinguish a grace anchor from its principal.
    if (span.anchor() == Spanner::Anchor::CHORDREST && attached && attached->is_chord() && engrave::score::to_chord(attached)->is_grace() &&
        attached->score() == measure.score() && attached->tick() == tick)
        return optional_id(attached);
    const auto track = end ? span.effective_track2() : span.track();
    if (track == engrave::base::nidx) return loia::nullopt;
    const auto *segment = measure.find_segment(engrave::score::SegmentType::CHORD_REST, tick);
    if (!segment) return loia::nullopt;
    if (const auto id = optional_id(segment->element(track))) return id;
    if (span.anchor() == Spanner::Anchor::SEGMENT && !span.is_voice_specific())
        return optional_id(segment->first_element(engrave::score::track2staff(track)));
    return loia::nullopt;
}

bool span_selected(const Spanner &source, const loia::Vec<int> &staves, const loia::Vec<int> &voices) {
    if (source.system_flag() || source.is_volta()) return true;
    if (source.has_voice_assignment_properties()) return applies_to_selection(source, staves, voices);
    const bool staff_wide = source.anchor() == Spanner::Anchor::SEGMENT && !source.is_voice_specific();
    auto matches = [&](engrave::score::track_idx_t track) {
        return track == engrave::base::nidx ||
               (contains_sorted(staves, static_cast<int>(engrave::score::track2staff(track))) &&
                (staff_wide || contains_sorted(voices, static_cast<int>(engrave::score::track2voice(track)))));
    };
    return matches(source.track()) || matches(source.effective_track2());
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

loia::Optional<SpanDetail> read_span_detail(const Spanner &source, loia::Optional<loia::String> &subtype) {
    using engrave::score::DirectionV;
    using engrave::score::Pid;
    using engrave::score::PropertyFlags;
    using engrave::score::TextLineBase;
    SpanDetail detail;
    if (source.is_slur()) {
        const auto direction = engrave::score::to_slur(&source)->slur_direction();
        if (direction == DirectionV::UP) detail.direction = loia::String("up");
        if (direction == DirectionV::DOWN) detail.direction = loia::String("down");
    } else if (source.is_hairpin()) {
        const auto &hairpin = *engrave::score::to_hairpin(&source);
        const auto name = api::hairpin_token(hairpin.hairpin_type());
        if (!name.empty()) subtype = loia::String(name);
        detail.niente = hairpin.hairpin_circled_tip();
        if (hairpin.property_flags(Pid::BEGIN_TEXT) != PropertyFlags::STYLED) detail.begin_text = line_text(source, hairpin.begin_text());
        if (hairpin.property_flags(Pid::CONTINUE_TEXT) != PropertyFlags::STYLED)
            detail.continue_text = line_text(source, hairpin.continue_text());
    } else if (source.is_glissando()) {
        const auto &gliss = *engrave::score::to_glissando(&source);
        subtype = loia::String(gliss.glissando_type() == engrave::score::GlissandoType::WAVY ? "wavy" : "straight");
        if (gliss.property_flags(Pid::GLISS_TEXT) != PropertyFlags::STYLED) detail.text = line_text(source, gliss.text());
    } else if (source.is_trill()) {
        subtype = token(TConv::to_xml(engrave::score::to_trill(&source)->trill_type()));
    } else if (source.is_ottava()) {
        const auto &ottava = *engrave::score::to_ottava(&source);
        subtype = loia::String(engrave::score::Ottava::ottava_type_name(ottava.ottava_type()));
        if (ottava.property_flags(Pid::BEGIN_TEXT) != PropertyFlags::STYLED) detail.begin_text = line_text(source, ottava.begin_text());
        if (ottava.property_flags(Pid::CONTINUE_TEXT) != PropertyFlags::STYLED)
            detail.continue_text = line_text(source, ottava.continue_text());
        if (ottava.property_flags(Pid::END_TEXT) != PropertyFlags::STYLED) detail.end_text = line_text(source, ottava.end_text());
    } else if (source.is_pedal() || source.is_text_line()) {
        const auto &line = static_cast<const TextLineBase &>(source);
        detail.begin_text = line_text(source, line.begin_text());
        detail.continue_text = line_text(source, line.continue_text());
        detail.end_text = line_text(source, line.end_text());
        detail.begin_hook = hook_token(line.begin_hook_type());
        detail.end_hook = hook_token(line.end_hook_type());
    }
    if (detail.direction || detail.niente || detail.text || detail.begin_text || detail.continue_text || detail.end_text ||
        detail.begin_hook || detail.end_hook)
        return detail;
    return loia::nullopt;
}

// File formats can enumerate simultaneous lines in different orders. Compare
// musical positions and visible content only, independent of regenerated IDs.
bool span_before(const SpanMusic &a, const SpanMusic &b) noexcept {
    if (a.start.measure_index != b.start.measure_index) return a.start.measure_index < b.start.measure_index;
    if (a.start.offset != b.start.offset) return a.start.offset < b.start.offset;
    if (a.end.measure_index != b.end.measure_index) return a.end.measure_index < b.end.measure_index;
    if (a.end.offset != b.end.offset) return a.end.offset < b.end.offset;
    if (a.start.staff != b.start.staff) return a.start.staff < b.start.staff;
    if (a.start.voice != b.start.voice) return a.start.voice < b.start.voice;
    if (a.end.staff != b.end.staff) return a.end.staff < b.end.staff;
    if (a.end.voice != b.end.voice) return a.end.voice < b.end.voice;
    if (a.type != b.type) return a.type < b.type;
    const auto text = [](const loia::Optional<loia::String> &s) { return s ? s->view() : loia::StrView{}; };
    if (text(a.subtype) != text(b.subtype)) return text(a.subtype) < text(b.subtype);
    if (!a.detail || !b.detail) return !a.detail && b.detail.has_value();
    if (a.detail->niente != b.detail->niente) return a.detail->niente < b.detail->niente;
    for (const auto field : loia::Array{&SpanDetail::direction, &SpanDetail::text, &SpanDetail::begin_text, &SpanDetail::continue_text,
                                        &SpanDetail::end_text, &SpanDetail::begin_hook, &SpanDetail::end_hook}) {
        const auto left = text((*a.detail).*field);
        const auto right = text((*b.detail).*field);
        if (left != right) return left < right;
    }
    return false;
}

Result<void> read_spans(const Score &score, Tick begin, Tick end, const loia::Vec<int> &staves, const loia::Vec<int> &voices,
                        const MeasureIndices &indices, MusicWindow &window, ReadBudget &budget, loia::usize &work) {
    ElementIdSet seen;
    auto append = [&](const Spanner &source) -> Result<void> {
        if (!charge(work, 1)) return music_limit();
        const auto start_tick = source.tick();
        const auto end_tick = source.tick2();
        const auto anchor = source.anchor();
        const bool includes_end = anchor == Spanner::Anchor::CHORDREST || anchor == Spanner::Anchor::NOTE;
        if (start_tick >= end || end_tick < begin || (end_tick == begin && start_tick < begin && !includes_end)) return {};
        const auto id = optional_id(&source);
        if (!id || seen.contains(*id)) return {};
        if (source.has_voice_assignment_properties() && !charge(work, staves.size() * voices.size())) return music_limit();
        if (!span_selected(source, staves, voices)) return {};
        const auto *start = source_measure(score, start_tick);
        const auto *finish = source_measure(score, end_tick);
        if (finish && anchor == Spanner::Anchor::MEASURE && end_tick == finish->tick() && end_tick > start_tick)
            finish = finish->prev_measure();
        if (!finish && end_tick == score.last_measure()->end_tick()) finish = score.last_measure();
        if (!start || !finish) return {};
        if (!charge(budget.rows, 1)) return music_limit();
        loia::String type_name = source.type_name();
        if (!charge_text(budget, type_name)) return music_limit();
        loia::Optional<loia::String> subtype;
        auto detail = read_span_detail(source, subtype);
        if (subtype && !charge_text(budget, *subtype)) return music_limit();
        if (detail) {
            for (const auto *text : loia::Array{&detail->direction, &detail->text, &detail->begin_text, &detail->continue_text,
                                                &detail->end_text, &detail->begin_hook, &detail->end_hook}) {
                if (*text && !charge_text(budget, **text)) return music_limit();
            }
        }
        seen.insert(*id);
        SpanMusic span{*id,
                       loia::move(type_name),
                       loia::move(subtype),
                       span_position(*start, start_tick, source.track(), indices),
                       span_position(*finish, end_tick, source.effective_track2(), indices),
                       source_anchor(source, *start, start_tick, false),
                       source_anchor(source, *finish, end_tick, true),
                       loia::move(detail)};
        if (source.is_volta()) {
            const auto &volta = static_cast<const engrave::score::Volta &>(source);
            const auto &src_endings = volta.endings();
            if (!charge(budget.rows, src_endings.size())) return music_limit();
            loia::Vec<int> endings(src_endings.data(), src_endings.data() + src_endings.size());
            window.voltas.push_back({loia::move(span), loia::move(endings), volta.volta_type() == engrave::score::Volta::Type::CLOSED});
        } else {
            window.spanners.push_back(loia::move(span));
        }
        return {};
    };
    for (const auto &[tick, spanner] : score.spanner()) {
        if (auto result = append(*spanner); !result) return result;
    }
    for (const auto *spanner : score.unmanaged_spanners()) {
        if (auto result = append(*spanner); !result) return result;
    }
    // Note-owned lines can start before the window and end after it.
    auto note_spans = [&](const Chord &chord, bool in_window) -> Result<void> {
        if (!charge(work, 1 + chord.notes().size())) return music_limit();
        Result<void> status;
        for (const auto *note : chord.notes()) {
            engrave::score::for_each_note_owned_spanner(*note, [&](const Spanner &span) {
                const auto *start = span.start_element();
                if (!in_window && (!start || start->score() != note->score())) return true;
                status = append(span);
                return status.has_value();
            });
            if (!status) return status;
        }
        return {};
    };
    const auto staff_selected = [&](int staff) { return contains_sorted(staves, staff); };
    for (auto *measure = score.first_measure(); measure && measure->tick() < end; measure = measure->next_measure()) {
        if (!charge(work, 1)) return music_limit();
        for (auto *segment = measure->first(engrave::score::SegmentType::CHORD_REST); segment && segment->tick() < end;
             segment = segment->next(engrave::score::SegmentType::CHORD_REST)) {
            if (!charge(work, 1)) return music_limit();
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
    }
    return {};
}

} // namespace

Result<MusicWindow> Document::read_music(const MusicRange &range) const {
    DocAccess::impl(*this).engine->check_thread();
    auto selected = select_score(*DocAccess::impl(*this).master, range.score);
    if (!selected) return loia::Unexpected(loia::move(selected.error()));
    const auto &score = **selected;
    if (range.first_measure < 0 || range.measure_count <= 0)
        return loia::Unexpected(
            Error{ErrorCode::INVALID_ARGUMENT, "the music window needs a nonnegative measure index and a positive count"});
    if (range.measure_count > max_measures) return music_limit();
    auto staves = selection(range.staves, static_cast<int>(score.nstaves()), "staff");
    if (!staves) return loia::Unexpected(loia::move(staves.error()));
    auto voices = selection(range.voices, engrave::score::voices, "voice");
    if (!voices) return loia::Unexpected(loia::move(voices.error()));

    auto work = max_scan_work;
    MeasureIndices indices;
    const Measure *measure = nullptr;
    loia::i32 measure_count = 0;
    for (const auto *bar = score.first_measure(); bar; bar = bar->next_measure()) {
        if (!charge(work, 1)) return music_limit();
        if (measure_count == range.first_measure) measure = bar;
        indices.emplace(bar, measure_count++);
    }
    if (!measure) return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, "measure: outside score; expected an existing bar"});
    const auto remaining = measure_count - range.first_measure;
    if (range.measure_count > remaining && !range.clamp_to_score_end)
        return loia::Unexpected(
            Error{ErrorCode::INVALID_ARGUMENT, "count: window extends past score; expected a count within the remaining bars"});
    const auto count = loia::min(range.measure_count, remaining);

    MusicWindow window{.score = range.score, .revision = DocAccess::impl(*this).revision};
    const auto begin = measure->tick();
    auto end = begin;
    ReadBudget budget;
    if (!charge(budget.rows, staves->size())) return music_limit();
    for (int staff_index : *staves) {
        const auto &staff = *score.staff(staff_index);
        const auto *meter = staff.time_sig(begin);
        const auto transpose = staff.transpose(begin);
        const auto key = staff.concert_key(begin);
        loia::String part_name = staff.part()->part_name();
        loia::String instrument_id = staff.origin_part(begin)->instrument_id(begin);
        loia::String clef = token(TConv::to_xml(staff.clef(begin)));
        if (!charge_text(budget, part_name) || !charge_text(budget, instrument_id) || !charge_text(budget, clef)) return music_limit();
        window.staves.push_back({staff_index,
                                 loia::move(part_name),
                                 loia::move(instrument_id),
                                 written(meter ? meter->sig() : measure->timesig()),
                                 key == engrave::score::Key::INVALID ? 0 : static_cast<int>(key),
                                 {transpose.diatonic, transpose.chromatic},
                                 staff.is_drum_staff(begin),
                                 loia::move(clef)});
    }

    ElementIdSet seen_tuplets;
    LinkedMarkSet seen_links;
    for (int index = 0; index < count; ++index, measure = measure->next_measure()) {
        MeasureMusic bar{{music_id(*measure), range.first_measure + index, reduced(measure->tick()), reduced(measure->ticks())},
                         measure->repeat_start(),
                         measure->repeat_end(),
                         measure->repeat_end() ? measure->repeat_count() : 1};
        if (measure->section_break())
            bar.layout_break = "section";
        else if (measure->page_break())
            bar.layout_break = "page";
        else if (measure->line_break())
            bar.layout_break = "line";
        else if (measure->no_break())
            bar.layout_break = "nobreak";
        MarkRead marks{bar, *staves, *voices, indices, seen_links, budget, work};
        for (const auto *segment = measure->first(); segment; segment = segment->next()) {
            if (!charge(work, 1)) return music_limit();
            if (auto result = read_segment_marks(*segment, marks); !result) return loia::Unexpected(loia::move(result.error()));
        }
        for (int staff : *staves) {
            for (int voice : *voices) {
                VoiceEvents lane{staff, voice};
                const auto track = engrave::score::staff2track(staff, voice);
                for (const auto *segment = measure->first(engrave::score::SegmentType::CHORD_REST); segment;
                     segment = segment->next(engrave::score::SegmentType::CHORD_REST)) {
                    if (!charge(work, 1)) return music_limit();
                    const auto *item = segment->element(track);
                    if (!item || (!item->is_chord() && !item->is_rest() && !item->is_measure_repeat())) continue;
                    if (item->is_rest() && engrave::score::to_rest(item)->is_gap()) continue;
                    auto event =
                        read_event(*engrave::score::to_chord_rest(item), *score.staff(staff), *measure, window, seen_tuplets, budget);
                    if (!event) return loia::Unexpected(loia::move(event.error()));
                    if (auto result = read_attached_marks(*engrave::score::to_chord_rest(item), event->offset, staff, voice, marks);
                        !result)
                        return loia::Unexpected(loia::move(result.error()));
                    lane.events.push_back(loia::move(*event));
                }
                if (!lane.events.empty()) bar.voices.push_back(loia::move(lane));
            }
        }
        loia::stable_sort(bar.markings.begin(), bar.markings.end(), mark_before);
        window.measures.push_back(loia::move(bar));
        end = measure->end_tick();
    }
    if (auto result = read_spans(score, begin, end, *staves, *voices, indices, window, budget, work); !result)
        return loia::Unexpected(loia::move(result.error()));
    loia::stable_sort(window.spanners.begin(), window.spanners.end(), span_before);
    return window;
}

} // namespace engrave
