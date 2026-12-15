// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;

namespace engrave {
namespace {

using engrave::score::ElementPropertySpec;
using engrave::score::ElementSpec;
using engrave::score::Pid;
using engrave::score::PropertyGroup;
using engrave::score::PropertySpec;
using engrave::score::StyleDef;

MutationClass to_public_mutation(engrave::score::MutationClass mc) noexcept {
    switch (mc) {
        case engrave::score::MutationClass::INDEPENDENT: return MutationClass::INDEPENDENT;
        case engrave::score::MutationClass::STYLE_OVERRIDE: return MutationClass::STYLE_OVERRIDE;
        case engrave::score::MutationClass::STRUCTURAL: return MutationClass::STRUCTURAL;
        case engrave::score::MutationClass::DERIVED: return MutationClass::DERIVED;
        case engrave::score::MutationClass::ENCODED: return MutationClass::ENCODED;
    }
    return MutationClass::DERIVED;
}

loia::StrView group_name(PropertyGroup group) {
    switch (group) {
        case PropertyGroup::POSITION: return "position";
        case PropertyGroup::TEXT: return "text";
        case PropertyGroup::APPEARANCE: return "appearance";
        case PropertyGroup::NONE: return "none";
    }
    return "none";
}

template <typename Info>
void fill_value_shape(Info &info, api::PType type) {
    info.kind = api::kind_of(type);
    info.unit = api::unit_of(type);
    for (const loia::StrView token : api::enum_tokens(type)) info.enum_tokens.emplace_back(token);
}

TypeInfo type_info(const ElementSpec &spec) {
    TypeInfo info{.type = loia::String(spec.xml_name)};
    info.props.reserve(spec.properties.size());
    for (const ElementPropertySpec &entry : spec.properties) {
        const PropertySpec &ps = engrave::score::property_spec(entry.pid);
        const engrave::score::MutationClass mc = entry.override_.value_or(ps.mutation);
        PropInfo prop;
        prop.name = loia::String(ps.api_name);
        fill_value_shape(prop, ps.type);
        prop.mutation = to_public_mutation(mc);
        prop.settable = engrave::score::is_settable(mc);
        prop.link = ps.link;
        prop.group = loia::String(group_name(ps.group));
        info.props.push_back(loia::move(prop));
    }
    loia::sort(info.props.begin(), info.props.end(), [](const PropInfo &a, const PropInfo &b) noexcept { return a.name < b.name; });
    return info;
}

} // namespace

loia::StrView api::name_of(Pid pid) { return engrave::score::property_api_name(pid); }

Pid api::pid_of(loia::StrView name) { return engrave::score::property_id_by_api_name(name); }

bool api::has_type(loia::StrView type) { return engrave::score::element_spec(type) != nullptr; }

loia::Vec<Pid> api::pids_of(loia::StrView type) {
    const ElementSpec *spec = engrave::score::element_spec(type);
    if (!spec) return {};
    loia::Vec<Pid> pids;
    pids.reserve(spec->properties.size());
    for (const ElementPropertySpec &entry : spec->properties) pids.push_back(entry.pid);
    loia::sort(pids.begin(), pids.end(),
               [](Pid a, Pid b) noexcept { return engrave::score::property_api_name(a) < engrave::score::property_api_name(b); });
    return pids;
}

loia::Optional<bool> api::settable(loia::StrView type, Pid pid) {
    const ElementSpec *spec = engrave::score::element_spec(type);
    if (!spec) return loia::nullopt;
    const auto mc = engrave::score::element_property_mutation(spec->type, pid);
    if (!mc) return loia::nullopt;
    return engrave::score::is_settable(*mc);
}

loia::Vec<TypeInfo> api::describe_all() {
    const auto specs = engrave::score::element_specs();
    loia::Vec<TypeInfo> types;
    types.reserve(specs.size());
    for (const ElementSpec &spec : specs) types.push_back(type_info(spec));
    return types;
}

Result<TypeInfo> api::describe_type(loia::StrView type) {
    const ElementSpec *spec = engrave::score::element_spec(type);
    if (!spec) return loia::Unexpected(Error{ErrorCode::NOT_FOUND, loia::format("no element type '{}'", type)});
    return type_info(*spec);
}

loia::Vec<StyleInfo> api::describe_styles() {
    loia::Vec<StyleInfo> styles;
    styles.reserve(StyleDef::style_values.size());
    for (const StyleDef::StyleValue &value : StyleDef::style_values) {
        StyleInfo info;
        info.name = loia::String(value.xml_name);
        fill_value_shape(info, value.value_type());
        info.default_value = api::to_value(value.value_type(), value.default_value);
        styles.push_back(loia::move(info));
    }
    return styles;
}

} // namespace engrave
