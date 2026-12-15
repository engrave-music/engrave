// Evidence cases of SetProperty, ResetProperty and SetStyle.

import loia;
import engrave.engraving.dom;
import engrave.internal;
import engrave.test_core;

namespace engrave::harness { namespace {

using engrave::score::EngravingObject;

loia::String expect_property(Document &document, const ElementId &id, loia::StrView name, const Value &value) {
    if (property(document, id, name) != value) return loia::format("{} did not take the value", name);
    const engrave::score::Pid pid = api::pid_of(name);
    EngravingObject &target = element(document, id);
    if (!target.is_engraving_item()) return {};
    const auto &item = static_cast<const engrave::score::EngravingItem &>(target);
    for (const EngravingObject *linked : target.link_list_for_property_propagation()) {
        if (linked == &target || !linked->is_engraving_item()) continue;
        const auto &copy = static_cast<const engrave::score::EngravingItem &>(*linked);
        if (item.property_propagation(&copy, pid) == engrave::score::PropertyPropagation::PROPAGATE &&
            copy.get_property(pid) != item.get_property(pid))
            return loia::format("a linked copy kept its old {}", name);
    }
    return {};
}

OpCase property_case(loia::String name, loia::String fixture, loia::String type, loia::String prop, loia::Optional<Value> value,
                     loia::UniqueFn<bool(const EngravingObject &) const> match = {}) {
    auto target = loia::make_arc<ElementId>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [target, type, prop, value, match = loia::move(match)](Document &document) {
                *target =
                    find_id(document, type, match ? loia::Optional<loia::FnRef<bool(const EngravingObject &)>>(match) : loia::nullopt);
                return value ? make_batch(SetProperty{*target, prop, *value}) : make_batch(ResetProperty{*target, prop});
            },
        .expect = [target, prop, value](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            if (value) return expect_property(document, *target, prop, *value);
            const engrave::score::Pid pid = api::pid_of(prop);
            const EngravingObject &obj = element(document, *target);
            return obj.get_property(pid) == obj.property_default(pid) ? loia::String{} :
                                                                        loia::format("{} is not back at its default", prop);
        },
    };
}

OpCase style_case(loia::String name, loia::String fixture, loia::Optional<loia::usize> excerpt_index, loia::String style, Value value) {
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [excerpt_index, style, value](Document &document) {
                const ScoreSel score = excerpt_index ? excerpt(document, *excerpt_index) : ScoreSel{};
                return make_batch(SetStyle{score, loia::String(style), value});
            },
        .expect = [excerpt_index, style, value](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            engrave::score::Score *score = excerpt_index ? master_of(document).excerpts()[*excerpt_index]->excerpt_score() :
                                                           static_cast<engrave::score::Score *>(&master_of(document));
            const engrave::score::Sid sid = engrave::score::MStyle::style_idx(loia::String(style));
            if (api::to_value(engrave::score::MStyle::value_type(sid), score->style().style_v(sid)) != value)
                return style + " did not take the value";
            return {};
        },
    };
}

bool hidden(const EngravingObject &object) { return !object.get_property(engrave::score::Pid::VISIBLE).to_bool(); }

const bool registered = register_cases({
    property_case("SetProperty linked note color", "linked_parts.mscx", "Note", "color", Color{0, 0, 255}),
    property_case("SetProperty lyrics placement (styled)", "lyrics.mscx", "Lyrics", "placement", Enum{"above"}),
    property_case("ResetProperty dynamic visible", "hairpins_and_repeats.mscx", "Dynamic", "visible", loia::nullopt, hidden),
    style_case("SetStyle staff distance", "chordline_path.mscx", loia::nullopt, "staffDistance", 9.0),
    style_case("SetStyle excerpt page width", "linked_parts.mscx", 0, "pageWidth", 9.0),
});

}} // namespace engrave::harness
