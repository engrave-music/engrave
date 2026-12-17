// AddText and Add: text at a position through the engine's own Score::add_text, and
// the generic Add that Factory::create_item and Score::add_element_linked make of one
// (table-driven; a pair the table does not list is not an operation).

module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::api {
namespace {

using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::TextBase;
using engrave::score::TextStyleType;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

loia::Unexpected<Error> rejected(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

// The text styles AddText writes at a chord or rest: the ones Score::add_text
// (editing/editelement.cpp) handles for one. The page styles need a frame, the
// harmony styles change the part's channels, an instrument change rebuilds the MIDI
// mapping, and a dynamic carries a DynamicType apart from its text; each is left to
// its own operation or slice.
constexpr TextStyleType add_text_styles[] = {
    TextStyleType::STAFF,      TextStyleType::SYSTEM,      TextStyleType::TEMPO,
    TextStyleType::LYRICS_ODD, TextStyleType::LYRICS_EVEN, TextStyleType::REHEARSAL_MARK,
};

loia::String add_text_style_names() {
    loia::String names;
    for (const TextStyleType style : add_text_styles) {
        names += names.empty() ? "" : ", ";
        names += engrave::score::TConv::to_xml(style);
    }
    return names;
}

// The style an AddText names: the engine's own style name, as a saved score writes
// it ("staff", "tempo", "lyrics_odd").
Result<TextStyleType> add_text_style(const loia::String &name) {
    if (name == "lyric") return TextStyleType::LYRICS_ODD;
    if (name == "rehearsal_mark") return TextStyleType::REHEARSAL_MARK;
    const TextStyleType style = engrave::score::TConv::from_xml(name, TextStyleType::TEXT_TYPES);
    for (const TextStyleType allowed : add_text_styles) {
        if (allowed == style) return style;
    }
    return invalid(loia::format("available text styles are {}; not '{}'", add_text_style_names(), name));
}

// The (anchor type, child type) pairs available additions are, each one the way the engine
// itself makes the pair.
struct Pair {
    loia::StrView anchor;
    loia::StrView child;
};

constexpr Pair add_pairs[] = {
    // EditChord::toggle_articulation (editing/editchord.cpp) sets the symbol,
    // the parent and the track, then adds the articulation to the chord.
    {"Chord", "Articulation"},
    {"Chord", "Ornament"},
    {"Chord", "Arpeggio"},
    {"Chord", "TremoloSingleChord"},
    // The reader attaches a fermata to its segment (track, ownership parent, add).
    {"Segment", "Fermata"},
    // Score::add_text's DYNAMICS case (editing/editelement.cpp), which attaches a Dynamic to its segment.
    {"Segment", "Dynamic"},
    {"Segment", "Expression"},
    // Score::add_text's STAFF case (editing/editelement.cpp), and the reader's
    // StaffText (rw/read/measureread.cpp).
    {"Segment", "StaffText"},
    {"Segment", "SystemText"},
    {"Segment", "RehearsalMark"},
    // Score::add_text's TEMPO case (editing/editelement.cpp) and the reader's
    // TempoText (rw/read/measureread.cpp).
    {"Segment", "Tempo"},
    {"Segment", "Harmony"},
};

const Pair *add_pair(loia::StrView anchor, loia::StrView child) {
    for (const Pair &pair : add_pairs) {
        if (pair.anchor == anchor && pair.child == child) return &pair;
    }
    return nullptr;
}

bool addable(loia::StrView child) {
    for (const Pair &pair : add_pairs) {
        if (pair.child == child) return true;
    }
    return false;
}

loia::String add_pairs_text() {
    loia::String pairs;
    for (const Pair &pair : add_pairs) {
        pairs += loia::format("{}{} on a {}", pairs.empty() ? "" : ", ", pair.child, pair.anchor);
    }
    return pairs;
}

Result<void> check_pair(const EngravingObject &anchor, loia::StrView child) {
    if (add_pair(anchor.type_name(), child)) return {};
    return invalid(loia::format("available additions are {}; not a {} on a {}", add_pairs_text(), child, anchor.type_name()));
}

Result<engrave::score::TempoText *> add_tempo_text(Score &score, Segment &segment, const loia::String &text, bool rich,
                                                   EditContext &context) {
    engrave::score::OwnedPtr<engrave::score::TempoText> tempo(engrave::score::Factory::create_tempo_text(&segment));
    tempo->set_track(0);
    tempo->set_follow_text(true);
    if (rich) {
        if (auto ok = tempo->set_rich_text(engrave::score::RichText{text.view()}); !ok) {
            return loia::Unexpected(loia::move(ok.error()));
        }
    } else {
        tempo->set_plain_text(engrave::score::PlainText{text.view()});
    }
    engrave::score::TempoText *raw = tempo.release();
    score.add_element_linked(raw);
    if (auto warning = raw->update_tempo_with_diagnostic()) {
        context.warn(loia::move(warning->message));
    }
    return raw;
}

} // namespace

Result<Step> prepare_lyric(EditContext &, Target anchor, loia::String text, const LyricOptions &options, const Props &props, bool rich) {
    using engrave::score::LyricsSyllabic;
    if (text.empty()) return invalid("a lyric needs text");
    if (rich && !engrave::base::is_valid_xml_fragment(text.view())) return invalid("rich text must be a valid XML fragment");
    if (options.verse && (*options.verse < 0 || *options.verse >= lyric_verse_count))
        return invalid("lyric verse must be in 1..64 (0..63 internally)");
    auto syllabic = LyricsSyllabic::SINGLE;
    if (options.syllabic) {
        if (*options.syllabic == "begin")
            syllabic = LyricsSyllabic::BEGIN;
        else if (*options.syllabic == "middle")
            syllabic = LyricsSyllabic::MIDDLE;
        else if (*options.syllabic == "end")
            syllabic = LyricsSyllabic::END;
        else if (*options.syllabic != "single")
            return invalid("invalid lyric syllabic");
    }
    auto melisma = to_reduced_engine_fraction(options.melisma.value_or(Fraction{}));
    if (!melisma || melisma->numerator() < 0) return invalid("melisma must be a nonnegative fraction");
    auto checked = settings(props, "Lyrics");
    if (!checked) return loia::Unexpected(checked.error());
    auto verse = options.verse;
    for (const auto &setting : *checked) {
        if (setting.is_verse()) verse = setting.value.to_int();
        if (setting.is_text() && setting.value.value<loia::String>().empty()) return invalid("a lyric needs text");
    }
    auto content = rich ? engrave::score::parse_rich_text_xml(text.view()) : engrave::score::StyledText(text.view());
    return [anchor = loia::move(anchor), content = loia::move(content), verse, syllabic, melisma = *melisma,
            score_props = loia::move(*checked)](EditContext &context) -> Result<void> {
        auto found = context.chord_rest_at(anchor);
        if (!found) return loia::Unexpected(found.error());
        engrave::score::LyricSpec spec{content, verse, syllabic, melisma, score_props};
        auto number = engrave::score::EditLyrics::select_verse(**found, spec);
        if (!number) return loia::Unexpected(loia::move(number.error()));
        context.created(engrave::score::EditLyrics::insert_at(**found, {content, *number, syllabic, melisma, score_props}, *number));
        return {};
    };
}

Result<Step> prepare(EditContext &context, const AddLyrics &op) {
    using engrave::score::Chord;
    using engrave::score::EditLyrics;
    using engrave::score::LyricsSyllabic;
    auto target = context.target(op.at, "at", Selector::POSITION);
    if (!target) return loia::Unexpected(target.error());
    if (op.verse && (*op.verse < 0 || *op.verse >= EditLyrics::max_verses)) return invalid("lyric verse must be in 0..63");

    struct Syllable {
        engrave::score::StyledText content;
        LyricsSyllabic type;
        loia::usize extensions = 0;
    };

    loia::Vec<Syllable> lane;
    const auto text = op.text.view();
    for (loia::usize pos = 0; pos < text.size();) {
        if (loia::is_ascii_space(text[pos])) {
            ++pos;
            continue;
        }
        if (text[pos] == '_') {
            if (lane.empty()) return invalid("a melisma needs a preceding syllable");
            while (pos < text.size() && text[pos] == '_') {
                ++lane.back().extensions;
                ++pos;
            }
            if (pos < text.size() && !loia::is_ascii_space(text[pos])) return invalid("underscores must end a lyric token");
            continue;
        }
        bool first = true;
        for (;;) {
            const auto begin = pos;
            while (pos < text.size() && !loia::is_ascii_space(text[pos]) && text[pos] != '-' && text[pos] != '_') ++pos;
            if (begin == pos) return invalid("a hyphen must separate two syllables");
            const bool more = pos < text.size() && text[pos] == '-';
            const auto type =
                first ? (more ? LyricsSyllabic::BEGIN : LyricsSyllabic::SINGLE) : (more ? LyricsSyllabic::MIDDLE : LyricsSyllabic::END);
            lane.push_back({engrave::score::StyledText(text.substr(begin, pos - begin)), type});
            if (!more) break;
            ++pos;
            first = false;
        }
    }
    if (lane.empty()) return invalid("a lyric lane needs at least one syllable");

    return [target = *target, verse = op.verse, lane = loia::move(lane)](EditContext &context) -> Result<void> {
        auto start = context.chord_rest_at(target);
        if (!start) return loia::Unexpected(start.error());
        if ((*start)->is_grace()) return rejected("a lyric lane needs a principal chord or rest");
        const auto track = (*start)->track();
        auto *segment = (*start)->segment();
        const auto next_attack = [&]() -> Chord * {
            while (segment) {
                auto *item = segment->element(track);
                segment = segment->next1(engrave::score::SegmentType::CHORD_REST);
                if (!item || !item->is_chord()) continue;
                auto *chord = engrave::score::to_chord(item);
                const auto &notes = chord->notes();
                if (loia::any_of(notes.begin(), notes.end(), [](const auto *note) { return !note->tie_back(); })) return chord;
            }
            return nullptr;
        };
        // Plan the entire lane before writing so even a Prefix rejection is clean.
        loia::Vec<Chord *> anchors;
        loia::Vec<Chord *> touched;
        loia::Vec<engrave::score::Fraction> lengths;
        loia::Array<bool, EditLyrics::max_verses> occupied{};
        for (const auto &syllable : lane) {
            Chord *first = nullptr;
            Chord *last = nullptr;
            for (loia::usize step = 0; step <= syllable.extensions; ++step) {
                last = next_attack();
                if (!last) return rejected("not enough chords in the voice for the lyric lane");
                if (!first) first = last;
                touched.push_back(last);
                for (const auto *link : last->link_list()) {
                    if (!link->is_chord_rest()) continue;
                    for (const auto *lyric : engrave::score::to_chord_rest(link)->lyrics()) {
                        const int number = lyric->verse();
                        if (number >= 0 && number < EditLyrics::max_verses) occupied[number] = true;
                    }
                }
            }
            anchors.push_back(first);
            lengths.push_back(last->tick() - first->tick());
        }
        int number = verse.value_or(0);
        if (!verse) {
            while (number < EditLyrics::max_verses && occupied[number]) ++number;
            if (number == EditLyrics::max_verses) return rejected("no free verse for the lyric lane");
        } else if (occupied[number]) {
            loia::Vec<engrave::score::Lyrics *> to_remove;
            for (Chord *chord : touched) {
                for (auto *lyric : chord->lyrics()) {
                    if (lyric && lyric->verse() == number && loia::find(to_remove.begin(), to_remove.end(), lyric) == to_remove.end()) {
                        to_remove.push_back(lyric);
                    }
                }
            }
            for (auto *lyric : to_remove) lyric->score()->remove_element_linked(lyric);
        }
        loia::Vec<engrave::score::LyricSpec> specs;
        specs.reserve(lane.size());
        for (loia::usize i = 0; i < lane.size(); ++i) {
            auto &spec = specs.emplace_back(engrave::score::LyricSpec{lane[i].content, number, lane[i].type, lengths[i], {}});
            if (auto checked = EditLyrics::select_verse(*anchors[i], spec); !checked) return loia::Unexpected(loia::move(checked.error()));
        }
        for (loia::usize i = 0; i < specs.size(); ++i) context.created(EditLyrics::insert_at(*anchors[i], specs[i], number));
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetScoreInfo &op) {
    auto selection = context.style_selection({});
    if (!selection) return loia::Unexpected(selection.error());
    if (!op.title && !op.subtitle && !op.composer && !op.lyricist && !op.copyright) return invalid("no score information supplied");
    return [selection = *selection, op](EditContext &context) -> Result<void> {
        auto selected = context.score(selection);
        if (!selected) return loia::Unexpected(selected.error());
        auto &score = **selected;
        auto *frame = score.first();
        const auto set = [&](TextStyleType style, const char *tag, const loia::Optional<loia::String> &value) -> Result<void> {
            if (!value) return {};
            const auto before = score.master_score()->cmd_state().mutation_count;
            auto *item = score.get_text(style);
            if (value->empty()) {
                if (item) score.remove_element_linked(item);
            } else if (!item) {
                if (!frame || !frame->is_v_box()) {
                    auto made = score.insert_box(ElementType::VBOX, frame);
                    if (!made) return loia::Unexpected(loia::move(made.error()));
                    frame = *made;
                    context.created(frame);
                    if (score.mutation_session()->reject_after(engrave::score::RollbackPoint::FRAME))
                        return rejected("rejected after frame creation");
                }
                item = engrave::score::Factory::create_text(frame, style);
                item->set_plain_text(engrave::score::PlainText{value->view()});
                score.add_element_linked(item);
                context.created(item);
            } else {
                mutate_styled_text(*item, engrave::score::StyledText(value->view()));
            }
            const loia::String key(tag);
            const auto &tags = static_cast<const Score &>(score).meta_tags();
            const auto existing = tags.find(key);
            const bool meta_changed = existing == tags.end() || existing->second != *value;
            if (meta_changed) {
                score.set_meta_tag(key, *value);
                if (score.mutation_session()->reject_after(engrave::score::RollbackPoint::METADATA))
                    return rejected("rejected after metadata replacement");
                if (score.master_score()->cmd_state().mutation_count == before) engrave::score::note_change(&score);
            }
            return {};
        };
        if (auto ok = set(TextStyleType::TITLE, "workTitle", op.title); !ok) return ok;
        if (auto ok = set(TextStyleType::SUBTITLE, "subtitle", op.subtitle); !ok) return ok;
        if (auto ok = set(TextStyleType::COMPOSER, "composer", op.composer); !ok) return ok;
        if (auto ok = set(TextStyleType::LYRICIST, "lyricist", op.lyricist); !ok) return ok;
        if (auto ok = set(TextStyleType::COPYRIGHT, "copyright", op.copyright); !ok) return ok;
        return {};
    };
}

Result<Step> prepare(EditContext &context, const AddText &op) {
    auto target = context.position_target(op.at, true);
    if (!target) return loia::Unexpected(target.error());
    auto style = add_text_style(op.style);
    if (!style) return loia::Unexpected(style.error());
    // The writer stores no id for an empty text, so one is not an item a caller can
    // address afterwards.
    if (op.text.empty()) return invalid("a text has at least one character");
    if (op.rich && !engrave::base::is_valid_xml_fragment(op.text.view())) return invalid("rich text must be a valid XML fragment");
    if (*style == TextStyleType::LYRICS_ODD || *style == TextStyleType::LYRICS_EVEN)
        return prepare_lyric(context, *target, op.text, op.lyric.value_or(LyricOptions{}), {}, op.rich);
    if (op.lyric) return invalid("lyric options require a lyric style");
    return [target = *target, style = *style, text = op.text, rich = op.rich, name = op.style](EditContext &context) -> Result<void> {
        const auto found = context.chord_rest_at(target);
        if (!found) return loia::Unexpected(found.error());
        auto *anchor = *found;
        Segment *segment = anchor->segment();
        Score *score = segment->score();
        TextBase *added = nullptr;
        if (style == TextStyleType::TEMPO) {
            auto tempo = add_tempo_text(*score, *segment, text, rich, context);
            if (!tempo) return loia::Unexpected(loia::move(tempo.error()));
            added = *tempo;
        } else {
            added = score->add_text(style, anchor);
            if (!added) return rejected(loia::format("the engine did not add a '{}' text here", name));
            // Fill the new item and its linked copies.
            const auto content = rich ? engrave::score::parse_rich_text_xml(text.view()) : engrave::score::StyledText(text.view());
            mutate_styled_text(*added, content);
        }
        context.created(added);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetTempo &op) {
    auto target = context.target(op.at, "at", Selector::POSITION);
    if (!target) return loia::Unexpected(target.error());
    const auto beat_frac = to_reduced_engine_fraction(op.beat_unit);
    if (!beat_frac || beat_frac->numerator() <= 0) return invalid("tempo beat_unit must be a positive fraction");
    if (op.dots > 2) return invalid("tempo dots must be 0, 1, or 2");
    engrave::score::TDuration beat_dur(*beat_frac, op.dots == 0);
    if (!beat_dur.is_valid() || beat_dur.is_measure() || beat_dur.fraction() != *beat_frac)
        return invalid("tempo beat_unit must be a standard note duration");
    if (op.dots > 0) {
        if (beat_dur.dots() != 0) return invalid("tempo beat_unit cannot combine a dotted fraction with dots");
        beat_dur.set_dots(op.dots);
    }
    if (op.bpm && !engrave::score::TempoText::valid_bpm(*op.bpm, beat_dur)) return invalid("tempo bpm is out of range for the beat unit");
    if (!op.bpm && (!op.text || op.text->empty())) return invalid("tempo requires bpm or nonempty text");
    if (op.text && op.text->empty()) return invalid("tempo text must be nonempty when provided");
    if (op.text && op.rich && !engrave::base::is_valid_xml_fragment(op.text->view()))
        return invalid("rich text must be a valid XML fragment");
    if (!op.text && engrave::score::TempoText::duration2tempo_text_string(beat_dur).empty())
        return invalid("unsupported tempo beat_unit/dots combination for generated display text");

    auto props = settings(op.props, "Tempo");
    if (!props) return loia::Unexpected(props.error());
    for (const auto &setting : *props)
        if (!tempo_appearance_setting(setting)) return invalid("tempo props support placement, offset, color and visible");
    return [target = *target, beat_dur, bpm = op.bpm, text = op.text, rich = op.rich, props = loia::move(*props),
            follow_text = op.follow_text, stack = op.stack](EditContext &context) -> Result<void> {
        const auto found = context.chord_rest_at(target);
        if (!found) return loia::Unexpected(found.error());
        Segment *segment = (*found)->segment();
        Score *score = segment->score();

        loia::Vec<engrave::score::TempoText *> existing;
        for (auto *ann : segment->annotations()) {
            if (ann && !ann->generated() && ann->is_tempo_text()) existing.push_back(engrave::score::to_tempo_text(ann));
        }
        auto inherited_tempo = score->tempo(segment->tick());
        if (!existing.empty()) {
            inherited_tempo = existing.back()->tempo();
        } else {
            const auto target_tick = segment->tick();
            const engrave::score::TempoText *latest = nullptr;
            for (const auto *bar : score->master_score()->measures_view()) {
                if (bar->tick() > target_tick) break;
                for (const auto *seg : bar->segments_view()) {
                    if (seg->tick() > target_tick) break;
                    for (const auto *ann : seg->annotations()) {
                        if (ann && !ann->generated() && ann->is_tempo_text()) latest = engrave::score::to_tempo_text(ann);
                    }
                }
            }
            if (latest) inherited_tempo = latest->tempo();
        }
        if (!stack && !existing.empty()) {
            for (auto *old : existing) score->remove_element_linked(old);
        }

        engrave::score::OwnedPtr<engrave::score::TempoText> tempo(engrave::score::Factory::create_tempo_text(segment));
        tempo->set_track(0);
        tempo->set_tempo(inherited_tempo);

        if (!bpm && text && !rich) {
            tempo->set_follow_text(follow_text);
            tempo->set_plain_text(engrave::score::PlainText{text->view()});
            if (!follow_text) tempo->set_authored_beat(beat_dur);
        } else {
            engrave::score::TempoMark mark{
                .beat_unit = beat_dur.type(),
                .dots = static_cast<loia::u8>(beat_dur.dots()),
                .rate_bpm = bpm,
                .relative = loia::nullopt,
                .display = text ? loia::Optional<loia::String>(rich ? *text : TextBase::plain_to_xml_text(text->view())) : loia::nullopt,
                .follow_text = follow_text,
            };
            if (auto ok = tempo->set_tempo_mark(mark); !ok) return loia::Unexpected(loia::move(ok.error()));
        }

        for (const auto &setting : props) set_setting(*tempo, setting);
        engrave::score::TempoText *raw = tempo.release();
        score->add_element_linked(raw);
        if (follow_text) {
            if (auto warning = raw->update_tempo_with_diagnostic()) {
                context.warn(loia::move(warning->message));
            }
        }
        context.created(raw);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const Add &op) {
    auto anchor = context.target(op.anchor, "anchor", Selector::POSITION);
    if (!anchor) return loia::Unexpected(anchor.error());
    return prepare_add(context, loia::move(*anchor), op.type, op.props, engrave::score::ArticulationTextType::NO_TEXT);
}

Result<Step> prepare_add(EditContext &, Target anchor, loia::StrView type_name, const Props &op_props,
                         engrave::score::ArticulationTextType text_type, bool replace_existing, MarkScope mark_scope) {
    const ElementType type = engrave::score::TConv::from_xml(type_name, ElementType::INVALID);
    if (type == ElementType::INVALID) return invalid(loia::format("no element type '{}'", type_name));
    const loia::String name(engrave::score::TConv::to_xml(type));
    if (!addable(name)) return invalid(loia::format("available additions are {}; not a {}", add_pairs_text(), name));
    auto props = settings(op_props, name);
    if (!props) return loia::Unexpected(props.error());
    if (type == ElementType::HARMONY) {
        const Setting *last_text = nullptr;
        for (loia::usize i = props->size(); i-- > 0;) {
            if ((*props)[i].is_text()) {
                last_text = &(*props)[i];
                break;
            }
        }
        if (!last_text) return invalid("a harmony requires nonempty initial text");
        if (auto valid = engrave::score::EditHarmony::validate_initial_text(last_text->value.value<loia::String>()); !valid)
            return loia::Unexpected(loia::move(valid.error()));
    }
    // Deferred anchors are checked when the step runs against the live score.
    if (anchor.object && !(anchor.object->is_chord_rest() && add_pair("Segment", name))) {
        if (auto pair = check_pair(*anchor.object, name); !pair) return loia::Unexpected(pair.error());
    }
    return [anchor = loia::move(anchor), type, name, text_type, props = loia::move(*props), replace_existing,
            mark_scope](EditContext &context) -> Result<void> {
        if (type == ElementType::HARMONY) {
            engrave::score::Measure *measure = nullptr;
            engrave::score::Fraction rtick;
            Segment *existing_segment = nullptr;
            bool create_missing = false;
            engrave::score::track_idx_t track = 0;
            if (anchor.is_position()) {
                const auto at = context.position(anchor);
                if (!at) return loia::Unexpected(at.error());
                const auto offset = anchor.offset();
                const auto found = context.segment(*at, anchor, offset.has_value());
                if (!found) return loia::Unexpected(found.error());
                measure = at->measure;
                existing_segment = *found;
                create_missing = offset.has_value();
                rtick = existing_segment ? existing_segment->rtick() : *to_reduced_engine_fraction(*offset);
                track = engrave::score::staff2track(at->address.staff, at->address.voice);
            } else {
                const auto found = context.object(anchor);
                if (!found) return loia::Unexpected(found.error());
                EngravingObject *object = *found;
                if (object->is_segment()) return invalid("anchor: a segment address is required to specify the track");
                if (!object->is_engraving_item()) return invalid("anchor requires a score item");
                track = engrave::score::to_engraving_item(object)->track();
                if (object->is_chord_rest()) object = engrave::score::to_chord_rest(object)->segment();
                if (!object) return invalid("anchor has no segment");
                if (auto pair = check_pair(*object, name); !pair) return loia::Unexpected(pair.error());
                existing_segment = engrave::score::to_segment(object);
                measure = existing_segment->measure();
                rtick = existing_segment->rtick();
            }
            if (replace_existing && existing_segment) {
                const auto target_staff = engrave::score::track2staff(track);
                loia::Vec<EngravingItem *> old_harmonies;
                for (auto *ann : existing_segment->annotations()) {
                    if (ann && !ann->generated() && ann->type() == ElementType::HARMONY &&
                        engrave::score::track2staff(ann->track()) == target_staff) {
                        old_harmonies.push_back(ann);
                    }
                }
                for (auto *old : old_harmonies) measure->score()->remove_element_linked(old);
            }
            auto added = engrave::score::EditHarmony::create(*measure, rtick, track, {props, existing_segment, create_missing});
            if (!added) return loia::Unexpected(loia::move(added.error()));
            for (auto &warning : added->warnings) context.warn(loia::move(warning.message));
            context.created(added->harmony);
            return {};
        }

        EngravingObject *object = nullptr;
        engrave::score::track_idx_t track;
        if (anchor.is_position() && add_pair("Segment", name)) {
            const auto at = context.position(anchor);
            if (!at) return loia::Unexpected(at.error());
            const auto found = context.segment(*at, anchor, false);
            if (!found) return loia::Unexpected(found.error());
            if (!(*found)->is_chord_rest_type()) return invalid("anchor: a ChordRest segment is required");
            object = *found;
            track = engrave::score::staff2track(at->address.staff, at->address.voice);
        } else if (anchor.is_position()) {
            const auto chord = context.chord_rest_at(anchor);
            if (!chord) return loia::Unexpected(chord.error());
            if (!(*chord)->is_chord()) return rejected("anchor: this marking requires a chord");
            object = *chord;
            track = (*chord)->track();
        } else {
            const auto found = context.object(anchor);
            if (!found) return loia::Unexpected(found.error());
            object = *found;
            if (object->is_segment()) return invalid("anchor: a segment address is required to specify the track");
            if (!object->is_engraving_item()) return invalid("anchor requires a score item");
            track = engrave::score::to_engraving_item(object)->track();
            if (object->is_chord_rest() && add_pair("Segment", name)) object = engrave::score::to_chord_rest(object)->segment();
            if (!object) return invalid("anchor has no segment");
            if (auto pair = check_pair(*object, name); !pair) return loia::Unexpected(pair.error());
        }
        if (replace_existing && object->is_segment() &&
            (type == ElementType::DYNAMIC || type == ElementType::FERMATA || type == ElementType::REHEARSAL_MARK)) {
            auto *seg = engrave::score::to_segment(object);
            const auto target_staff = engrave::score::track2staff(track);
            loia::Vec<EngravingItem *> to_replace;
            for (auto *ann : seg->annotations()) {
                if (!ann || ann->generated() || ann->type() != type) continue;
                bool match = false;
                if (type == ElementType::REHEARSAL_MARK) {
                    match = true;
                } else if (type == ElementType::FERMATA) {
                    match = engrave::score::track2staff(ann->track()) == target_staff;
                } else if (type == ElementType::DYNAMIC) {
                    const auto existing_va = engrave::score::to_dynamic(ann)->voice_assignment();
                    match = ann->track() == track ||
                            (engrave::score::track2staff(ann->track()) == target_staff && mark_scope != MarkScope::VOICE &&
                             existing_va != engrave::score::VoiceAssignment::CURRENT_VOICE_ONLY);
                }
                if (match) to_replace.push_back(ann);
            }
            for (auto *old : to_replace) seg->score()->remove_element_linked(old);
        }
        using engrave::score::Factory;
        engrave::score::OwnedPtr<EngravingItem> created;
        auto make_item = [type, object]() -> EngravingItem * {
            if (!object->is_chord()) return Factory::create_item(type, engrave::score::to_engraving_item(object));
            auto *chord = engrave::score::to_chord(object);
            if (type == ElementType::ORNAMENT) return Factory::create_ornament(chord);
            return Factory::create_articulation(chord);
        };
        if (object->is_chord() && (type == ElementType::ARPEGGIO || type == ElementType::TREMOLO_SINGLECHORD)) {
            auto *chord = engrave::score::to_chord(object);
            if (chord->is_grace()) return rejected("arpeggios/tremolos must be anchored to a principal chord, not a grace chord");
            if (type == ElementType::ARPEGGIO) {
                for (const auto &setting : props) {
                    if (!arpeggio_span_setting(setting)) continue;
                    if (auto valid = validate_setting(name, setting, chord); !valid) return valid;
                }
                if (chord->arpeggio()) return rejected("the chord already has an arpeggio");
                created.reset(Factory::create_arpeggio(chord));
            } else if (type == ElementType::TREMOLO_SINGLECHORD) {
                if (chord->tremolo_single_chord() || chord->tremolo_two_chord()) return rejected("the chord already has a tremolo");
                auto *tremolo = Factory::create_tremolo_single_chord(chord);
                tremolo->set_tremolo_type(engrave::score::TremoloType::R8);
                created.reset(tremolo);
            }
        }
        if (!created) created.reset(make_item());
        if (!created) return invalid(loia::format("the engine does not create a {}", name));
        created->set_track(track);
        if (text_type != engrave::score::ArticulationTextType::NO_TEXT)
            engrave::score::to_articulation(created.get())->set_text_type(text_type);
        for (const Setting &setting : props) set_setting(*created, setting);
        if (type == ElementType::DYNAMIC) {
            auto *dynamic = engrave::score::to_dynamic(created.get());
            if (dynamic->empty()) dynamic->set_styled_text(engrave::score::Dynamic::dynamic_text(dynamic->dynamic_type()));
        }
        Score *score = created->score();
        EngravingItem *raw = created.release();
        score->add_element_linked(raw);
        context.created(raw);
        return {};
    };
}

} // namespace engrave::api
