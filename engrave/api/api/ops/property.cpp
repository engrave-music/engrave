module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::api {
namespace {

using engrave::score::EngravingObject;
using engrave::score::Pid;
using engrave::score::PropertyFlags;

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
    if (pid == Pid::TIMESIG_ACTUAL && (*object)->score() != &context.master())
        return invalid("changing the measure length requires the master score");
    const loia::Optional<bool> listed = settable((*object)->type_name(), pid);
    if (!listed.has_value()) {
        auto message = loia::format("a {} has no property '{}'", (*object)->type_name(), name_of(pid));
        if ((*object)->is_chord() && settable("Note", pid).has_value()) {
            Error error{ErrorCode::INVALID_ARGUMENT, message + " (select a Note inside this Chord by index or pitch)"};
            error.selector = SelectorError{SelectorError::Kind::NOTE_REQUIRED};
            return loia::Unexpected(loia::move(error));
        }
        return invalid(loia::move(message));
    }
    if (!*listed)
        return invalid(loia::format("'{}' of a {} is changed by structural operations only", name_of(pid), (*object)->type_name()));
    return object;
}

} // namespace

Result<Step> prepare(EditContext &context, const SetProperty &op) {
    auto target = context.property_target(op.target);
    if (!target) return loia::Unexpected(target.error());
    const auto pid = property_id(op.property);
    if (!pid) return loia::Unexpected(pid.error());
    if (target->object) {
        const auto object = settable_object(context, *target, *pid);
        if (!object) return loia::Unexpected(object.error());
    }
    auto value = property_value(*pid, op.value);
    if (!value) return loia::Unexpected(value.error());
    return [target = *target, pid = *pid, value = *value](EditContext &context) -> Result<void> {
        const auto object = settable_object(context, target, pid);
        if (!object) return loia::Unexpected(object.error());
        if (auto valid = validate_setting((*object)->type_name(), {pid, value}, *object); !valid) return valid;
        if (pid == Pid::TIMESIG_ACTUAL && (*object)->is_measure())
            return engrave::score::EditMeasure::resize(*engrave::score::to_measure(*object), value.value<engrave::score::Fraction>(),
                                                       false);
        if (pid == Pid::BARLINE_TYPE && (*object)->is_bar_line()) {
            auto *bl = engrave::score::to_bar_line(*object);
            if (bl->segment() && bl->segment()->segment_type() != engrave::score::SegmentType::BAR_LINE) {
                return bl->score()->change_bar_line_type(bl, value.value<engrave::score::BarLineType>(), true, true);
            }
        }
        if (pid == Pid::TIMESIG && (*object)->is_time_sig()) {
            const auto *ts = engrave::score::to_time_sig(*object);
            const auto requested = value.value<engrave::score::Fraction>().reduced();
            if (requested.numerator64() <= 0 || requested.denominator64() <= 0)
                return invalid("a time signature must be a positive fraction");
            if (const auto *bar = ts->measure(); bar && requested != bar->timesig().reduced())
                return invalid("changing the measure meter requires SetTimeSig");
        }
        // A styled property that is given a value of its own stops following the style.
        const PropertyFlags flags = (*object)->property_flags(pid);
        const auto applied_flags = flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags;
        (*object)->change_property(pid, value, applied_flags);
        if ((*object)->is_tempo_text() && (pid == Pid::TEXT || pid == Pid::TEMPO_FOLLOW_TEXT)) {
            if (auto warning = engrave::score::to_tempo_text(*object)->update_tempo_with_diagnostic()) {
                context.warn(loia::move(warning->message));
            }
        }
        return {};
    };
}

Result<Step> prepare(EditContext &context, const ResetProperty &op) {
    auto target = context.property_target(op.target);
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
        if (pid == Pid::TIMESIG_ACTUAL && (*object)->is_measure()) {
            auto &bar = *engrave::score::to_measure(*object);
            return engrave::score::EditMeasure::resize(bar, bar.timesig(), false);
        }
        (*object)->reset_property_linked(pid);
        return {};
    };
}

Result<Step> prepare(EditContext &context, const SetStyle &op) {
    auto selection = context.style_selection(op.score);
    if (!selection) return loia::Unexpected(selection.error());
    if (auto score = context.score(*selection); !score) return loia::Unexpected(score.error());
    const engrave::score::Sid sid = engrave::score::MStyle::style_idx(engrave::base::text_ops::from_utf8(op.style));
    if (sid == engrave::score::Sid::NOSTYLE) return invalid(loia::format("no style '{}'", op.style));
    auto value = from_value(engrave::score::MStyle::value_type(sid), op.value);
    if (!value) return loia::Unexpected(value.error());
    // The score is looked up again when the step runs: an earlier operation may
    // have removed the excerpt.
    return [selection = *selection, sid, value = *value](EditContext &context) -> Result<void> {
        auto score = context.score(selection);
        if (!score) return loia::Unexpected(score.error());
        (*score)->change_style_val(sid, value);
        return {};
    };
}

} // namespace engrave::api
