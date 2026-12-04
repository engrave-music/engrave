#include "engraving/dom/property.h"

#include <loia/expected.h>
#include <loia/fmt.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/value_codec.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/score.h"
#include "engraving/style/style.h"
#include "engraving/style/styledef.h"
#include "global/types/text_ops.h"

namespace engrave::api {
namespace {

using mu::engraving::EngravingObject;
using mu::engraving::Pid;
using mu::engraving::PropertyFlags;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

Result<Pid> property_id(loia::StrView name) {
    const Pid pid = pid_of(name);
    if (pid == Pid::END) return invalid(loia::format("no property '{}'", name));
    return pid;
}

// The element of a step, provided its type lets an edit set the property.
Result<EngravingObject *> settable_object(const EditContext &context, const Target &target, Pid pid) {
    auto object = context.object(target);
    if (!object) return object;
    const loia::Optional<bool> listed = settable((*object)->type_name(), pid);
    if (!listed.has_value()) return invalid(loia::format("a {} has no property '{}'", (*object)->type_name(), name_of(pid)));
    if (!*listed)
        return invalid(loia::format("'{}' of a {} is changed by structural operations only", name_of(pid), (*object)->type_name()));
    return object;
}

} // namespace

Result<Step> prepare(EditContext &context, const SetProperty &op) {
    auto target = context.target(op.target, "target");
    if (!target) return loia::Unexpected(target.error());
    const auto pid = property_id(op.property);
    if (!pid) return loia::Unexpected(pid.error());
    if (target->object) {
        const auto object = settable_object(context, *target, *pid);
        if (!object) return loia::Unexpected(object.error());
    }
    auto value = from_value(mu::engraving::property_type(*pid), op.value);
    if (!value) return loia::Unexpected(value.error());
    return [target = *target, pid = *pid, value = *value](EditContext &context) -> Result<void> {
        const auto object = settable_object(context, target, pid);
        if (!object) return loia::Unexpected(object.error());
        if (auto *delta = context.delta_log()) delta->record_property(context.master(), **object, pid);
        // A styled property that is given a value of its own stops following the style.
        const PropertyFlags flags = (*object)->property_flags(pid);
        (*object)->undo_change_property(pid, value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const ResetProperty &op) {
    auto target = context.target(op.target, "target");
    if (!target) return loia::Unexpected(target.error());
    const auto pid = property_id(op.property);
    if (!pid) return loia::Unexpected(pid.error());
    if (target->object) {
        const auto object = settable_object(context, *target, *pid);
        if (!object) return loia::Unexpected(object.error());
    }
    return [target = *target, pid = *pid](EditContext &context) -> Result<void> {
        const auto object = settable_object(context, target, pid);
        if (!object) return loia::Unexpected(object.error());
        if (auto *delta = context.delta_log()) delta->record_property(context.master(), **object, pid);
        (*object)->undo_reset_property(pid);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetStyle &op) {
    auto selection = context.style_selection(op.score);
    if (!selection) return loia::Unexpected(selection.error());
    if (auto score = context.score(*selection); !score) return loia::Unexpected(score.error());
    const mu::engraving::Sid sid = mu::engraving::MStyle::style_idx(muse::text_ops::from_utf8(op.style));
    if (sid == mu::engraving::Sid::NOSTYLE) return invalid(loia::format("no style '{}'", op.style));
    auto value = from_value(mu::engraving::MStyle::value_type(sid), op.value);
    if (!value) return loia::Unexpected(value.error());
    // The score is looked up again when the step runs: an earlier operation may
    // have removed the excerpt.
    return [selection = *selection, sid, value = *value](EditContext &context) -> Result<void> {
        auto score = context.score(selection);
        if (!score) return loia::Unexpected(score.error());
        if (auto *delta = context.delta_log()) delta->record_style(context.master(), **score, sid);
        (*score)->undo_change_style_val(sid, value);
        return {};
    };
}

} // namespace engrave::api
