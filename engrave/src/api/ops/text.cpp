// AddText and Add: text at a position through the engine's own Score::addText, and
// the generic Add that Factory::createItem and undoAddElement make of one
// (table-driven; a pair the table does not list is not an operation).

#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utf8.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/value_codec.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordrest.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/property.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/textbase.h"
#include "engraving/types/constants.h"
#include "engraving/types/propertyvalue.h"
#include "engraving/types/types.h"
#include "engraving/types/typesconv.h"
#include "global/types/text_ops.h"

namespace engrave::api {
namespace {

using mu::engraving::Chord;
using mu::engraving::DirectionV;
using mu::engraving::ElementType;
using mu::engraving::EngravingItem;
using mu::engraving::EngravingObject;
using mu::engraving::Pid;
using mu::engraving::PlacementV;
using mu::engraving::PropertyFlags;
using mu::engraving::PropertyValue;
using mu::engraving::Score;
using mu::engraving::Segment;
using mu::engraving::TextBase;
using mu::engraving::TextStyleType;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

loia::Unexpected<Error> rejected(loia::String message) { return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, loia::move(message)}); }

// The text styles AddText writes at a chord or rest: the ones Score::addText
// (editing/edit.cpp:718-1040) handles for one. The page styles need a frame, the
// harmony styles change the part's channels, an instrument change rebuilds the MIDI
// mapping, and a dynamic carries a DynamicType apart from its text; each is left to
// its own operation or slice.
constexpr TextStyleType add_text_styles[] = {
    TextStyleType::STAFF,
    TextStyleType::SYSTEM,
    TextStyleType::TEMPO,
    TextStyleType::LYRICS_ODD,
};

loia::String add_text_style_names() {
    loia::String names;
    for (const TextStyleType style : add_text_styles) {
        names += names.empty() ? "" : ", ";
        names += mu::engraving::TConv::to_xml(style);
    }
    return names;
}

// The style an AddText names: the engine's own style name, as a saved score writes
// it ("staff", "tempo", "lyrics_odd").
Result<TextStyleType> add_text_style(const loia::String &name) {
    const TextStyleType style = mu::engraving::TConv::from_xml(name, TextStyleType::TEXT_TYPES);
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
    // EditChord::toggleArticulation (editing/editchord.cpp:97-101) sets the symbol,
    // the parent and the track, then adds the articulation to the chord.
    {"Chord", "Articulation"},
    // The reader attaches a fermata to its segment (track, ownership parent, add).
    {"Segment", "Fermata"},
    // Score::addText's DYNAMICS case (editing/edit.cpp), which attaches a Dynamic to its segment.
    {"Segment", "Dynamic"},
    {"Segment", "Expression"},
    // Score::addText's STAFF case (editing/edit.cpp:763-771), and the reader's
    // StaffText (rw/read/measureread.cpp).
    {"Segment", "StaffText"},
    // Score::addText's TEMPO case (editing/edit.cpp:941-1005) and the reader's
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

struct Setting {
    Pid pid;
    PropertyValue value;
};

// The properties of an operation, resolved against the type the new item will have
// and checked against the catalogue, as SetProperty checks them.
Result<loia::Vec<Setting>> settings(const loia::Vec<loia::Pair<loia::String, Value>> &props, loia::StrView type) {
    loia::Vec<Setting> settings;
    settings.reserve(props.size());
    for (const auto &[name, value] : props) {
        const Pid pid = pid_of(name);
        if (pid == Pid::END) return invalid(loia::format("no property '{}'", name));
        const loia::Optional<bool> listed = settable(type, pid);
        if (!listed.has_value()) return invalid(loia::format("a {} has no property '{}'", type, name_of(pid)));
        if (!*listed) {
            return invalid(loia::format("'{}' of a {} is changed by structural operations only", name_of(pid), type));
        }
        auto checked = from_value(mu::engraving::property_type(pid), value);
        if (!checked) return loia::Unexpected(checked.error());
        settings.push_back({pid, *checked});
    }
    return settings;
}

void set_setting(EngravingItem &item, const Setting &setting) {
    auto [pid, value] = setting;
    if (pid == Pid::PLACEMENT && item.has_voice_assignment_properties()) {
        pid = Pid::DIRECTION;
        value = value.value<PlacementV>() == PlacementV::ABOVE ? DirectionV::UP : DirectionV::DOWN;
    }
    const PropertyFlags flags = item.property_flags(pid);
    item.set_property(pid, value);
    item.set_property_flags(pid, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
}

mu::engraving::TempoText *add_tempo_text(Score &score, Segment &segment, const loia::String &text) {
    mu::engraving::TempoText *tempo = mu::engraving::Factory::create_tempo_text(&segment);
    tempo->set_track(0);
    tempo->set_follow_text(true);
    tempo->set_xml_text(muse::text_ops::from_utf8(text));
    score.add_element_linked(tempo);
    tempo->update_tempo();
    return tempo;
}

} // namespace

Result<Step> prepare(EditContext &context, const AddText &op) {
    auto target = context.position_target(op.at, true);
    if (!target) return loia::Unexpected(target.error());
    auto style = add_text_style(op.style);
    if (!style) return loia::Unexpected(style.error());
    // The writer stores no id for an empty text, so one is not an item a caller can
    // address afterwards.
    if (op.text.empty()) return invalid("a text has at least one character");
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
            // addText's lyrics branch (editing/edit.cpp:880-910) writes under a note or
            // a rest, not under the chord.
            EngravingItem *destination = anchor;
            if (style == TextStyleType::LYRICS_ODD && anchor->is_chord()) {
                Chord *chord = mu::engraving::to_chord(anchor);
                if (chord->notes().empty()) return rejected("the chord has no note to write the lyrics under");
                destination = chord->notes().front();
            }
            added = score->add_text(style, destination);
            if (!added) return rejected(loia::format("the engine did not add a '{}' text here", name));
            if (auto *delta = context.delta_log()) delta->record_added_item(context.master(), *added);
            // addText creates the item but writes no text; the engine's text edit changes
            // it as a property, which also reaches its linked copies (editing/textedit.cpp:237).
            added->change_property(Pid::TEXT, PropertyValue(muse::text_ops::from_utf8(text)));
        }
        context.created(added);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const Add &op) {
    const ElementType type = mu::engraving::TConv::from_xml(op.type, ElementType::INVALID);
    if (type == ElementType::INVALID) return invalid(loia::format("no element type '{}'", op.type));
    const loia::String name(mu::engraving::TConv::to_xml(type));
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
        // Parsing creates authored parentheses, so reject empty tokens before running setters.
        loia::String text(muse::text_ops::trim_unicode(last_text->value.value<loia::String>()));
        if (text.starts_with('(')) muse::text_ops::remove_range(text, 0, 1);
        if (text.ends_with(')') && muse::text_ops::count(text, U'(') < muse::text_ops::count(text, U')')) {
            muse::text_ops::remove_range(text, text.size() - 1, 1);
        }
        bool has_content = false;
        for (const auto step : loia::utf8::codepoints(text.view())) {
            if (step.cp != U'|' && !muse::text_ops::is_unicode_space(step.cp)) {
                has_content = true;
                break;
            }
        }
        if (!has_content) return invalid("a harmony requires nonempty initial text");
    }
    auto anchor = context.target(op.anchor, "anchor", Selector::POSITION);
    if (!anchor) return loia::Unexpected(anchor.error());
    // Deferred anchors are checked when the step runs against the live score.
    if (anchor->object) {
        if (auto pair = check_pair(*anchor->object, name); !pair) return loia::Unexpected(pair.error());
    }
    return [anchor = *anchor, type, name, props = loia::move(*props)](EditContext &context) -> Result<void> {
        EngravingObject *object = nullptr;
        mu::engraving::track_idx_t track;
        if (anchor.is_position() && type != ElementType::ARTICULATION) {
            const auto at = context.segment_track(anchor);
            if (!at) return loia::Unexpected(at.error());
            if (at->segment->segment_type() != mu::engraving::SegmentType::CHORD_REST)
                return invalid("anchor: a ChordRest segment is required");
            object = at->segment;
            track = at->track;
        } else if (anchor.is_position()) {
            const auto chord = context.chord_rest_at(anchor);
            if (!chord) return loia::Unexpected(chord.error());
            if (!(*chord)->is_chord()) return rejected("anchor: an articulation requires a chord");
            object = *chord;
            track = (*chord)->track();
        } else {
            const auto found = context.object(anchor);
            if (!found) return loia::Unexpected(found.error());
            object = *found;
            if (auto pair = check_pair(*object, name); !pair) return loia::Unexpected(pair.error());
            if (object->is_segment()) return invalid("anchor: a segment address is required to specify the track");
            track = mu::engraving::to_engraving_item(object)->track();
        }
        EngravingItem *created = mu::engraving::Factory::create_item(type, mu::engraving::to_engraving_item(object));
        auto guard = loia::make_defer([created] { delete created; });
        if (!created) return invalid(loia::format("the engine does not create a {}", name));
        created->set_track(track);
        if (type == ElementType::HARMONY) {
            // The parser's meaning depends on the type, independently of property order.
            for (const Setting &setting : props)
                if (setting.pid == Pid::HARMONY_TYPE) set_setting(*created, setting);
        }
        for (const Setting &setting : props)
            if (type != ElementType::HARMONY || setting.pid != Pid::HARMONY_TYPE) set_setting(*created, setting);
        if (type == ElementType::HARMONY) {
            const auto *harmony = mu::engraving::to_harmony(created);
            if (harmony->chords().empty() || muse::text_ops::trim_unicode(harmony->xml_text()).empty())
                return invalid("a harmony requires nonempty initial text");
        }
        Score *score = created->score();
        guard.dismiss();
        score->add_element_linked(created);
        if (auto *delta = context.delta_log()) delta->record_added_item(context.master(), *created);
        context.created(created);
        return {};
    };
}

} // namespace engrave::api
