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

struct MarkRead {
    MeasureMusic &bar;
    const loia::Vec<int> &staves;
    const loia::Vec<int> &voices;
    const MeasureIndices &measure_indices;
    engrave::score::semantic::LinkedMarkSet &seen_links;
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

Result<void> encode_mark_view(const engrave::score::semantic::MarkView &view, MarkRead &read) {
    using engrave::score::ElementType;
    using engrave::score::semantic::MarkOwner;
    if (!charge(read.work, 1)) return music_limit();
    const auto &item = *view.item;
    const auto type = item.type();
    if (view.owner == MarkOwner::SEGMENT_ELEMENT) {
        if (!view.segment || !engrave::score::semantic::mark_applies_to_selection(view, read.staves.as_span(), read.voices.as_span()))
            return {};
        MarkMusic mark{.offset = written(view.rtick), .scope = view.scope, .staff = static_cast<int>(view.staff)};
        if (type == ElementType::CLEF) {
            const auto *clef = engrave::score::to_clef(&item);
            if (clef->is_courtesy() || (!view.segment->is_clef_type() && !view.segment->is_header_clef_type())) return {};
            if (clef->is_header() && view.segment->tick().is_zero()) return {};
            mark.payload = ClefMark{token(TConv::to_xml(clef->clef_type()))};
        } else if (type == ElementType::BAR_LINE) {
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

    if (view.owner == MarkOwner::SEGMENT_ANNOTATION || view.owner == MarkOwner::FRET_DIAGRAM) {
        if (type == ElementType::TEMPO_TEXT) return {};
        if (type == ElementType::DYNAMIC || type == ElementType::EXPRESSION) {
            if (!charge(read.work, read.staves.size() * read.voices.size())) return music_limit();
        }
        if (!engrave::score::semantic::mark_applies_to_selection(view, read.staves.as_span(), read.voices.as_span())) return {};
        if ((view.scope == MarkScope::SYSTEM || view.scope == MarkScope::INSTRUMENT) && view.link_group != 0 && item.is_text_base()) {
            // Count source text once per examined copy, even when only one copy can emit text.
            if (!charge(read.work, engrave::score::to_text_base(&item)->xml_text().size())) return music_limit();
        }
        if (!engrave::score::semantic::mark_link_accept(view, read.seen_links)) return {};
        MarkMusic mark{
            .offset = written(view.rtick),
            .scope = view.scope,
            .staff = view.staff == engrave::base::nidx ? -1 : static_cast<int>(view.staff),
            .voice = view.voice == engrave::base::nidx ? -1 : static_cast<int>(view.voice),
        };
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
            case ElementType::REHEARSAL_MARK:
                mark.payload = TextMark{engrave::score::semantic::mark_text_kind(type), static_cast<const TextBase &>(item).plain_text()};
                break;
            default: return {};
        }
        return append_mark(item, loia::move(mark), read);
    }

    if (view.owner == MarkOwner::CHORD_REST || view.owner == MarkOwner::GRACE_CHORD) {
        if (!engrave::score::semantic::mark_applies_to_selection(view, read.staves.as_span(), read.voices.as_span())) return {};
        MarkAttachment attachment;
        if (view.attachment && view.attachment->event) {
            attachment.event = persisted_id(*view.attachment->event);
            if (view.attachment->grace) {
                attachment.grace =
                    GraceAttachment{view.attachment->grace_after, view.attachment->grace_ordinal, persisted_id(*view.attachment->grace)};
            }
        }
        MarkMusic mark{
            .offset = written(view.rtick),
            .scope = view.scope,
            .staff = static_cast<int>(view.staff),
            .voice = static_cast<int>(view.voice),
            .attachment = loia::move(attachment),
        };
        switch (type) {
            case ElementType::LYRICS: {
                const auto *lyric = engrave::score::to_lyrics(&item);
                LyricMark value{lyric->verse(), lyric->plain_text(), token(TConv::to_xml(lyric->syllabic()))};
                if (lyric->ticks() > Tick(0, 1)) value.melisma_ticks = reduced(lyric->ticks());
                mark.payload = loia::move(value);
                break;
            }
            case ElementType::ARTICULATION:
            case ElementType::ORNAMENT: {
                const auto *articulation = engrave::score::to_articulation(&item);
                auto symbol = articulation->text_type() == engrave::score::ArticulationTextType::NO_TEXT ?
                                  symbol_token(articulation->sym_id()) :
                                  token(TConv::to_xml(articulation->text_type()));
                mark.payload = ArticulationMark{loia::move(symbol), articulation->is_ornament()};
                break;
            }
            case ElementType::ARPEGGIO:
            case ElementType::CHORD_BRACKET:
                mark.payload = ArpeggioMark{loia::String(api::arpeggio_token(engrave::score::to_arpeggio(&item)->arpeggio_type()))};
                break;
            case ElementType::TREMOLO_SINGLECHORD:
                mark.payload =
                    TremoloMark{token(TConv::to_xml(static_cast<const engrave::score::TremoloSingleChord &>(item).tremolo_type()))};
                break;
            case ElementType::TREMOLO_TWOCHORD: {
                const auto &tremolo = static_cast<const engrave::score::TremoloTwoChord &>(item);
                TremoloMark value{token(TConv::to_xml(tremolo.tremolo_type())), true};
                if (const auto *end = tremolo.chord2()) {
                    value.end_event = persisted_id(*end);
                    if (const auto *measure = end->measure())
                        value.end = span_position(*measure, end->tick(), end->track(), read.measure_indices);
                }
                mark.payload = loia::move(value);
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
        row.ghost = note->ghost();
        row.dead = note->dead_note();
        const auto pv = engrave::score::semantic::pitch_view(*note);
        if (const auto authored_head = note->authored_head_group()) {
            const bool report = drums ? (!kit || !engrave::score::pitch_is_valid(pv.stored) || !kit->is_valid(pv.stored) ||
                                         *authored_head != kit->note_head(pv.stored)) :
                                        (*authored_head != engrave::score::NoteHeadGroup::HEAD_NORMAL);
            if (report) {
                row.head = token(TConv::to_xml(*authored_head));
                if (!charge_text(budget, *row.head)) return music_limit();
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
    for (const auto *item : segment.annotations()) {
        if (!charge(read.work, 1)) return music_limit();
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

engrave::score::semantic::SpanView make_span_view(const Spanner &source, const Measure &start, const Measure &finish,
                                                  const SpanMusic &span) {
    engrave::score::semantic::SpanView view{
        .spanner = &source,
        .start_measure = &start,
        .end_measure = &finish,
        .start_measure_index = span.start.measure_index,
        .end_measure_index = span.end.measure_index,
        .start_offset = Tick(span.start.offset.num, span.start.offset.den),
        .end_offset = Tick(span.end.offset.num, span.end.offset.den),
        .start_staff = span.start.staff < 0 ? engrave::base::nidx : static_cast<engrave::score::staff_idx_t>(span.start.staff),
        .start_voice = span.start.voice < 0 ? engrave::base::nidx : static_cast<engrave::score::voice_idx_t>(span.start.voice),
        .end_staff = span.end.staff < 0 ? engrave::base::nidx : static_cast<engrave::score::staff_idx_t>(span.end.staff),
        .end_voice = span.end.voice < 0 ? engrave::base::nidx : static_cast<engrave::score::voice_idx_t>(span.end.voice),
        .scope = engrave::score::semantic::mark_scope(source),
        .type_name = source.type_name(),
    };
    if (span.subtype) view.subtype = *span.subtype;
    if (span.detail) {
        view.has_detail = true;
        view.niente = span.detail->niente;
        if (span.detail->direction) view.direction = *span.detail->direction;
        if (span.detail->text) view.text = *span.detail->text;
        if (span.detail->begin_text) view.begin_text = *span.detail->begin_text;
        if (span.detail->continue_text) view.continue_text = *span.detail->continue_text;
        if (span.detail->end_text) view.end_text = *span.detail->end_text;
        if (span.detail->begin_hook) view.begin_hook = *span.detail->begin_hook;
        if (span.detail->end_hook) view.end_hook = *span.detail->end_hook;
    }
    return view;
}

Result<void> read_spans(const Score &score, Tick begin, Tick end, const loia::Vec<int> &staves, const loia::Vec<int> &voices,
                        const MeasureIndices &indices, MusicWindow &window, ReadBudget &budget, loia::usize &work) {
    ElementIdSet seen;

    struct ProjectedSpan {
        engrave::score::semantic::SpanView view;
        SpanMusic music;
    };

    loia::Vec<ProjectedSpan> projected_spanners;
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
            auto view = make_span_view(source, *start, *finish, span);
            projected_spanners.push_back({loia::move(view), loia::move(span)});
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
    loia::stable_sort(projected_spanners.begin(), projected_spanners.end(), [](const ProjectedSpan &a, const ProjectedSpan &b) noexcept {
        return engrave::score::semantic::span_order(a.view, b.view);
    });
    window.spanners.reserve(projected_spanners.size());
    for (auto &entry : projected_spanners) window.spanners.push_back(loia::move(entry.music));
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
    engrave::score::semantic::LinkedMarkSet seen_links;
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
            if (auto result = read_segment_signatures(*segment, marks); !result) return loia::Unexpected(loia::move(result.error()));
        }
        const auto projected = engrave::score::semantic::measure_marks(*measure);
        for (const auto &view : projected->marks) {
            if (auto result = encode_mark_view(view, marks); !result) return loia::Unexpected(loia::move(result.error()));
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
                    lane.events.push_back(loia::move(*event));
                }
                if (!lane.events.empty()) bar.voices.push_back(loia::move(lane));
            }
        }
        window.measures.push_back(loia::move(bar));
        end = measure->end_tick();
    }
    if (auto result = read_spans(score, begin, end, *staves, *voices, indices, window, budget, work); !result)
        return loia::Unexpected(loia::move(result.error()));
    return window;
}

} // namespace engrave
