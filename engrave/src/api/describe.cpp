#include <engrave/describe.h>

#include <base/algo.h>
#include <base/expected.h>
#include <base/fmt.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>
#include <base/vec.h>

#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/state.h"
#include "engrave/src/api/value_codec.h"
#include "engraving/dom/property.h"
#include "engraving/style/styledef.h"
#include "engraving/style/styletypes.h"

namespace engrave {
namespace {
using mu::engraving::Pid;
using mu::engraving::PropertyGroup;
using mu::engraving::StyleDef;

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
    base::usize first;
    base::usize count;
};

#include "engrave/src/api/pid_support.generated.inc"

const TypePids *find_type_row(base::StrView type) {
    for (const TypePids &row : type_pids) {
        if (base::StrView(row.type) == type) return &row;
    }
    return nullptr;
}

base::StrView group_name(PropertyGroup group) {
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
    for (const base::StrView token : api::enum_tokens(type)) info.enum_tokens.emplace_back(token);
}

TypeInfo type_info(const TypePids &row) {
    TypeInfo info{.type = row.type};
    info.props.reserve(row.count);
    for (base::usize i = row.first; i < row.first + row.count; ++i) {
        const PidEntry &entry = pid_support[i];
        PropInfo prop;
        prop.name = api::name_of(entry.pid);
        fill_value_shape(prop, mu::engraving::property_type(entry.pid));
        prop.settable = entry.settable;
        prop.link = mu::engraving::property_link(entry.pid);
        prop.group = group_name(mu::engraving::property_group(entry.pid));
        info.props.push_back(base::move(prop));
    }
    base::sort(info.props.begin(), info.props.end(), [](const PropInfo &a, const PropInfo &b) { return a.name < b.name; });
    return info;
}
} // namespace

base::StrView api::name_of(Pid pid) {
    for (const PidName &row : pid_names)
        if (row.pid == pid) return row.name;
    return mu::engraving::property_name(pid);
}

Pid api::pid_of(base::StrView name) {
    for (int pid = 0; pid < int(Pid::END); ++pid)
        if (name_of(Pid(pid)) == name) return Pid(pid);
    return Pid::END;
}

bool api::has_type(base::StrView type) { return find_type_row(type) != nullptr; }

base::Vec<Pid> api::pids_of(base::StrView type) {
    const TypePids *row = find_type_row(type);
    if (!row) return {};
    base::Vec<Pid> pids;
    pids.reserve(row->count);
    for (base::usize i = row->first; i < row->first + row->count; ++i) pids.push_back(pid_support[i].pid);
    return pids;
}

base::Optional<bool> api::settable(base::StrView type, Pid pid) {
    const TypePids *row = find_type_row(type);
    if (!row) return base::nullopt;
    for (base::usize i = row->first; i < row->first + row->count; ++i)
        if (pid_support[i].pid == pid) return pid_support[i].settable;
    return base::nullopt;
}

base::Vec<TypeInfo> Engine::describe() const {
    impl_->state->check_thread();
    base::Vec<TypeInfo> types;
    types.reserve(sizeof(type_pids) / sizeof(type_pids[0]));
    for (const TypePids &row : type_pids) types.push_back(type_info(row));
    return types;
}

Result<TypeInfo> Engine::describe(base::StrView type) const {
    impl_->state->check_thread();
    const TypePids *row = find_type_row(type);
    if (!row) return base::Unexpected(Error{ErrorCode::NOT_FOUND, base::format("no element type '{}'", type)});
    return type_info(*row);
}

base::Vec<StyleInfo> Engine::describe_styles() const {
    impl_->state->check_thread();
    base::Vec<StyleInfo> styles;
    styles.reserve(StyleDef::style_values.size());
    for (const StyleDef::StyleValue &value : StyleDef::style_values) {
        StyleInfo info;
        info.name = value.xml_name.ascii();
        fill_value_shape(info, value.value_type());
        info.default_value = api::to_value(value.value_type(), value.default_value);
        styles.push_back(base::move(info));
    }
    return styles;
}

} // namespace engrave
