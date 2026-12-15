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
using engrave::score::Pid;
using engrave::score::PropertyValue;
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
    return invalid(loia::format("AddText writes the text styles {}; not '{}'", add_text_style_names(), name));
}

// The (anchor type, child type) pairs Add creates, each one the way the engine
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
    return invalid(loia::format("Add creates {}; not a {} on a {}", add_pairs_text(), child, anchor.type_name()));
}

engrave::score::TempoText *add_tempo_text(Score &score, Segment &segment, const loia::String &text) {
    engrave::score::TempoText *tempo = engrave::score::Factory::create_tempo_text(&segment);
    tempo->set_track(0);
    tempo->set_follow_text(true);
    tempo->set_property(Pid::TEXT, engrave::base::text_ops::from_utf8(escape_text_ampersands(text)));
    score.add_element_linked(tempo);
    tempo->update_tempo();
    return tempo;
}

} // namespace

Result<Step> prepare_lyric(EditContext &, Target anchor, loia::String text, const LyricOptions &options, const Props &props) {
    using engrave::score::LyricsSyllabic;
    if (text.empty()) return invalid("a lyric needs text");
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
    loia::Vec<engrave::score::PropertySetting> score_props;
    score_props.reserve(checked->size());
    for (const auto &setting : *checked) {
        if (setting.pid == Pid::VERSE) verse = setting.value.to_int();
        if (setting.pid == Pid::TEXT && setting.value.value<loia::String>().empty()) return invalid("a lyric needs text");
        auto value = setting.pid == Pid::TEXT ? PropertyValue(escape_text_ampersands(setting.value.value<loia::String>())) : setting.value;
        score_props.push_back({setting.pid, loia::move(value)});
    }
    return [anchor = loia::move(anchor), xml_text = escape_text_ampersands(text), verse, syllabic, melisma = *melisma,
            score_props = loia::move(score_props)](EditContext &context) -> Result<void> {
        auto found = context.chord_rest_at(anchor);
        if (!found) return loia::Unexpected(found.error());
        engrave::score::LyricSpec spec{xml_text, verse, syllabic, melisma, score_props};
        auto added = engrave::score::EditLyrics::insert(**found, spec);
        if (!added) return loia::Unexpected(loia::move(added.error()));
        context.created(*added);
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
    if (*style == TextStyleType::LYRICS_ODD || *style == TextStyleType::LYRICS_EVEN)
        return prepare_lyric(context, *target, op.text, op.lyric.value_or(LyricOptions{}), {});
    if (op.lyric) return invalid("lyric options require a lyric style");
    return [target = *target, style = *style, text = op.text, name = op.style](EditContext &context) -> Result<void> {
        const auto found = context.chord_rest_at(target);
        if (!found) return loia::Unexpected(found.error());
        auto *anchor = *found;
        Segment *segment = anchor->segment();
        Score *score = segment->score();
        TextBase *added = nullptr;
        if (style == TextStyleType::TEMPO) {
            added = add_tempo_text(*score, *segment, text);
        } else {
            added = score->add_text(style, anchor);
            if (!added) return rejected(loia::format("the engine did not add a '{}' text here", name));
            // add_text creates the item without text; changing Pid::TEXT as a property
            // also reaches its linked copies.
            added->change_property(Pid::TEXT, PropertyValue(engrave::base::text_ops::from_utf8(escape_text_ampersands(text))));
        }
        context.created(added);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const Add &op) {
    return prepare_add(context, op, engrave::score::ArticulationTextType::NO_TEXT);
}

Result<Step> prepare_add(EditContext &context, const Add &op, engrave::score::ArticulationTextType text_type) {
    const ElementType type = engrave::score::TConv::from_xml(op.type, ElementType::INVALID);
    if (type == ElementType::INVALID) return invalid(loia::format("no element type '{}'", op.type));
    const loia::String name(engrave::score::TConv::to_xml(type));
    if (!addable(name)) return invalid(loia::format("Add creates {}; not a {}", add_pairs_text(), name));
    auto props = settings(op.props, name);
    if (!props) return loia::Unexpected(props.error());
    if (type == ElementType::HARMONY) {
        const Setting *last_text = nullptr;
        for (loia::usize i = props->size(); i-- > 0;) {
            if ((*props)[i].pid == Pid::TEXT) {
                last_text = &(*props)[i];
                break;
            }
        }
        if (!last_text) return invalid("a harmony requires nonempty initial text");
        if (auto valid = engrave::score::EditHarmony::validate_initial_text(last_text->value.value<loia::String>()); !valid)
            return loia::Unexpected(loia::move(valid.error()));
    }
    auto anchor = context.target(op.anchor, "anchor", Selector::POSITION);
    if (!anchor) return loia::Unexpected(anchor.error());
    // Deferred anchors are checked when the step runs against the live score.
    if (anchor->object && !(anchor->object->is_chord_rest() && add_pair("Segment", name))) {
        if (auto pair = check_pair(*anchor->object, name); !pair) return loia::Unexpected(pair.error());
    }
    return [anchor = *anchor, type, name, text_type, props = loia::move(*props)](EditContext &context) -> Result<void> {
        if (type == ElementType::HARMONY) {
            engrave::score::Measure *measure = nullptr;
            engrave::score::Fraction rtick;
            Segment *existing_segment = nullptr;
            bool create_missing = false;
            engrave::score::track_idx_t track = 0;
            if (anchor.is_position()) {
                const auto at = context.position(anchor);
                if (!at) return loia::Unexpected(at.error());
                const auto *relative = loia::get_if<RelativePosition>(&anchor.ref);
                const auto found = context.segment(*at, anchor, relative != nullptr);
                if (!found) return loia::Unexpected(found.error());
                measure = at->measure;
                existing_segment = *found;
                create_missing = relative != nullptr;
                rtick = existing_segment ? existing_segment->rtick() : *to_reduced_engine_fraction(relative->offset);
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
            loia::Vec<engrave::score::PropertySetting> score_props;
            score_props.reserve(props.size());
            for (const auto &setting : props) score_props.push_back({setting.pid, setting.value});
            auto added = engrave::score::EditHarmony::create(*measure, rtick, track, {score_props, existing_segment, create_missing});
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
        using engrave::score::Factory;
        EngravingItem *created = nullptr;
        if (object->is_chord()) {
            auto *chord = engrave::score::to_chord(object);
            if ((type == ElementType::ARPEGGIO || type == ElementType::TREMOLO_SINGLECHORD) && chord->is_grace())
                return rejected("arpeggios/tremolos must be anchored to a principal chord, not a grace chord");
            if (type == ElementType::ARPEGGIO) {
                for (const auto &setting : props) {
                    if (setting.pid != Pid::ARPEGGIO_SPAN) continue;
                    if (auto valid = validate_setting(name, setting, chord); !valid) return valid;
                }
                if (chord->arpeggio()) return rejected("the chord already has an arpeggio");
                created = Factory::create_arpeggio(chord);
            } else if (type == ElementType::TREMOLO_SINGLECHORD) {
                if (chord->tremolo_single_chord() || chord->tremolo_two_chord()) return rejected("the chord already has a tremolo");
                auto *tremolo = Factory::create_tremolo_single_chord(chord);
                tremolo->set_tremolo_type(engrave::score::TremoloType::R8);
                created = tremolo;
            } else if (type == ElementType::ORNAMENT) {
                created = Factory::create_ornament(chord);
            } else {
                created = Factory::create_articulation(chord);
            }
        } else {
            created = Factory::create_item(type, engrave::score::to_engraving_item(object));
        }
        auto guard = loia::make_defer([created] { delete created; });
        if (!created) return invalid(loia::format("the engine does not create a {}", name));
        created->set_track(track);
        if (text_type != engrave::score::ArticulationTextType::NO_TEXT) engrave::score::to_articulation(created)->set_text_type(text_type);
        for (const Setting &setting : props) set_setting(*created, setting);
        if (type == ElementType::DYNAMIC) {
            auto *dynamic = engrave::score::to_dynamic(created);
            if (dynamic->xml_text().empty()) dynamic->set_xml_text(engrave::score::Dynamic::dynamic_text(dynamic->dynamic_type()));
        }
        Score *score = created->score();
        guard.dismiss();
        score->add_element_linked(created);
        context.created(created);
        return {};
    };
}

} // namespace engrave::api
