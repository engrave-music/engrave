// Evidence cases of SetProperty, ResetProperty and SetStyle.

#include "engraving/dom/property.h"

#include <string>

#include <loia/arc.h>

#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/value_codec.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/masterscore.h"
#include "engraving/style/style.h"

namespace engrave::harness { namespace {

using mu::engraving::EngravingObject;

std::string expect_property(Document &document, const ElementId &id, std::string_view name, const Value &value) {
    const loia::StrView name_sv(name.data(), name.size());
    if (property(document, id, name) != value) return to_std(loia::format("{} did not take the value", name_sv));
    // The change reached every linked copy the engine propagates it to.
    const mu::engraving::Pid pid = api::pid_of(name_sv);
    EngravingObject &target = element(document, id);
    if (!target.is_engraving_item()) return {};
    const auto &item = static_cast<const mu::engraving::EngravingItem &>(target);
    for (const EngravingObject *linked : target.link_list_for_property_propagation()) {
        if (linked == &target || !linked->is_engraving_item()) continue;
        const auto &copy = static_cast<const mu::engraving::EngravingItem &>(*linked);
        if (item.property_propagation(&copy, pid) == mu::engraving::PropertyPropagation::PROPAGATE &&
            copy.get_property(pid) != item.get_property(pid)) {
            return to_std(loia::format("a linked copy kept its old {}", name_sv));
        }
    }
    return {};
}

std::string expect_default(Document &document, const ElementId &id, std::string_view name) {
    const loia::StrView name_sv(name.data(), name.size());
    const mu::engraving::Pid pid = api::pid_of(name_sv);
    const EngravingObject &target = element(document, id);
    if (target.get_property(pid) != target.property_default(pid)) return to_std(loia::format("{} is not back at its default", name_sv));
    return {};
}

// A case that sets or resets one property of the first element that matches.
OpCase property_case(std::string name, std::string fixture, std::string type, std::string property, loia::Optional<Value> value,
                     loia::UniqueFn<bool(const EngravingObject &) const> match = {}) {
    struct Shared {
        ElementId target;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [shared, type, property, value, match = std::move(match)](Document &document) {
                shared->target =
                    find_id(document, type, match ? loia::Optional<loia::FnRef<bool(const EngravingObject &)>>(match) : loia::nullopt);
                const loia::String prop_name(property.data(), property.size());
                if (value) return Batch{loia::Vec<Op>::of(Op{SetProperty{shared->target, prop_name, *value}})};
                return Batch{loia::Vec<Op>::of(Op{ResetProperty{shared->target, prop_name}})};
            },
        .expect =
            [shared, property, value](Document &document, const Fingerprint &, const Fingerprint &) {
                return value ? expect_property(document, shared->target, property, *value) :
                               expect_default(document, shared->target, property);
            },
    };
}

OpCase style_case(std::string name, std::string fixture, loia::Optional<std::size_t> excerpt_index, std::string style, Value value) {
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [excerpt_index, style, value](Document &document) {
                const ScoreSel score = excerpt_index ? excerpt(document, *excerpt_index) : ScoreSel{};
                return Batch{loia::Vec<Op>::of(Op{SetStyle{score, loia::String(style.data(), style.size()), value}})};
            },
        .expect = [excerpt_index, style, value](Document &document, const Fingerprint &, const Fingerprint &) -> std::string {
            mu::engraving::Score *score = &master_of(document);
            if (excerpt_index) score = master_of(document).excerpts()[*excerpt_index]->excerpt_score();
            const mu::engraving::Sid sid = mu::engraving::MStyle::style_idx(loia::String(style.data(), style.size()));
            if (api::to_value(mu::engraving::MStyle::value_type(sid), score->style().style_v(sid)) != value)
                return style + " did not take the value";
            return {};
        },
    };
}

bool hidden(const EngravingObject &object) { return !object.get_property(mu::engraving::Pid::VISIBLE).to_bool(); }

const bool registered = register_cases({
    property_case("SetProperty note color", "chordline_path.mscx", "Note", "color", Color{255, 0, 0}),
    property_case("SetProperty linked note color", "linked_parts.mscx", "Note", "color", Color{0, 0, 255}),
    property_case("SetProperty dynamic direction", "hairpins_and_repeats.mscx", "Dynamic", "direction", Enum{"up"}),
    property_case("SetProperty lyrics placement (styled)", "lyrics.mscx", "Lyrics", "placement", Enum{"above"}),
    property_case("SetProperty chord stem direction", "lyrics.mscx", "Chord", "StemDirection", Enum{"up"}),
    property_case("ResetProperty dynamic visible", "hairpins_and_repeats.mscx", "Dynamic", "visible", loia::nullopt, hidden),
    property_case("ResetProperty pedal placement (styled)", "pedal.mscx", "Pedal", "placement", loia::nullopt),
    property_case("ResetProperty symbol offset", "layout_elements.mscx", "Symbol", "offset", loia::nullopt),
    style_case("SetStyle staff distance", "chordline_path.mscx", loia::nullopt, "staffDistance", 9.0),
    style_case("SetStyle measure numbers", "repeat_with_2_voltas.mscx", loia::nullopt, "showMeasureNumber", false),
    style_case("SetStyle excerpt page width", "linked_parts.mscx", 0, "pageWidth", 9.0),
});

}} // namespace engrave::harness
