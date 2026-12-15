// SPDX-License-Identifier: GPL-3.0-only
module engrave.internal;

import loia;
import engrave;
import engrave.engraving.types;
import engrave.engraving.dom;

namespace engrave {
namespace {
using engrave::score::Pid;
using engrave::score::PropertyGroup;
using engrave::score::StyleDef;

struct PidEntry {
    Pid pid;
    bool settable;
};

struct PidName {
    Pid pid;
    const char *name;
};

struct TypePids {
    const char *type;
    loia::usize first;
    loia::usize count;
};

#include "engrave/api/api/pid_support.generated.inc"

const TypePids *find_type_row(loia::StrView type) {
    const auto *end = type_pids + sizeof(type_pids) / sizeof(type_pids[0]);
    const auto *found = loia::lower_bound(type_pids, end, type,
                                          [](const TypePids &row, loia::StrView key) noexcept { return loia::StrView(row.type) < key; });
    return found != end && loia::StrView(found->type) == type ? found : nullptr;
}

static_assert(sizeof(pids_by_name) / sizeof(pids_by_name[0]) == static_cast<loia::usize>(Pid::END));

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

TypeInfo type_info(const TypePids &row) {
    TypeInfo info{.type = row.type};
    info.props.reserve(row.count);
    for (loia::usize i = row.first; i < row.first + row.count; ++i) {
        const PidEntry &entry = pid_support[i];
        PropInfo prop;
        prop.name = api::name_of(entry.pid);
        fill_value_shape(prop, engrave::score::property_type(entry.pid));
        prop.settable = entry.settable;
        prop.link = engrave::score::property_link(entry.pid);
        prop.group = group_name(engrave::score::property_group(entry.pid));
        info.props.push_back(loia::move(prop));
    }
    loia::sort(info.props.begin(), info.props.end(), [](const PropInfo &a, const PropInfo &b) noexcept { return a.name < b.name; });
    return info;
}
} // namespace

loia::StrView api::name_of(Pid pid) {
    for (const PidName &row : pid_names)
        if (row.pid == pid) return row.name;
    return engrave::score::property_name(pid);
}

Pid api::pid_of(loia::StrView name) {
    const auto *end = pids_by_name + sizeof(pids_by_name) / sizeof(pids_by_name[0]);
    const auto *found = loia::lower_bound(pids_by_name, end, name,
                                          [](const PidName &row, loia::StrView key) noexcept { return loia::StrView(row.name) < key; });
    return found != end && loia::StrView(found->name) == name ? found->pid : Pid::END;
}

bool api::has_type(loia::StrView type) { return find_type_row(type) != nullptr; }

loia::Vec<Pid> api::pids_of(loia::StrView type) {
    const TypePids *row = find_type_row(type);
    if (!row) return {};
    loia::Vec<Pid> pids;
    pids.reserve(row->count);
    for (loia::usize i = row->first; i < row->first + row->count; ++i) pids.push_back(pid_support[i].pid);
    return pids;
}

loia::Optional<bool> api::settable(loia::StrView type, Pid pid) {
    const TypePids *row = find_type_row(type);
    if (!row) return loia::nullopt;
    for (loia::usize i = row->first; i < row->first + row->count; ++i)
        if (pid_support[i].pid == pid) return pid_support[i].settable;
    return loia::nullopt;
}

loia::Vec<TypeInfo> api::describe_all() {
    loia::Vec<TypeInfo> types;
    types.reserve(sizeof(type_pids) / sizeof(type_pids[0]));
    for (const TypePids &row : type_pids) types.push_back(type_info(row));
    return types;
}

Result<TypeInfo> api::describe_type(loia::StrView type) {
    const TypePids *row = find_type_row(type);
    if (!row) return loia::Unexpected(Error{ErrorCode::NOT_FOUND, loia::format("no element type '{}'", type)});
    return type_info(*row);
}

loia::Vec<StyleInfo> api::describe_styles() {
    loia::Vec<StyleInfo> styles;
    styles.reserve(StyleDef::style_values.size());
    for (const StyleDef::StyleValue &value : StyleDef::style_values) {
        StyleInfo info;
        info.name = value.xml_name;
        fill_value_shape(info, value.value_type());
        info.default_value = api::to_value(value.value_type(), value.default_value);
        styles.push_back(loia::move(info));
    }
    return styles;
}

} // namespace engrave
