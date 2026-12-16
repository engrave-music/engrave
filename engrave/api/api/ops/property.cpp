// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::api {
namespace {

using engrave::score::AuthoredChildKey;
using engrave::score::AuthoredChildRole;
using engrave::score::AuthoredTarget;
using engrave::score::ChildOverride;
using engrave::score::EngravingObject;
using engrave::score::MasterScore;
using engrave::score::MeasureDecoration;
using engrave::score::MeasureDecorationSlot;
using engrave::score::MutationClass;
using engrave::score::Pid;
using engrave::score::PropertyFlags;
using engrave::score::Score;
using engrave::score::StaffBracket;
using engrave::score::SystemDecoration;
using engrave::score::SystemDecorationSlot;

loia::Unexpected<Error> invalid(loia::String message, Reason reason = Reason::NONE) {
    return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT, .message = loia::move(message), .reason = reason});
}

loia::Unexpected<Error> reject_mutation(MutationClass mc, Pid pid, loia::StrView target_desc) {
    if (mc == MutationClass::ENCODED) {
        return loia::Unexpected(Error{.code = ErrorCode::UNSUPPORTED,
                                      .message = loia::format("'{}' of {} is read-only", name_of(pid), target_desc),
                                      .reason = Reason::PROPERTY_ENCODED});
    }
    return invalid(loia::format("'{}' of {} is changed by structural operations only", name_of(pid), target_desc),
                   mc == MutationClass::DERIVED ? Reason::PROPERTY_DERIVED : Reason::PROPERTY_STRUCTURAL);
}

Result<Pid> property_id(loia::StrView name) {
    const Pid pid = pid_of(name);
    if (pid == Pid::END) return invalid(loia::format("no property '{}'", name), Reason::PROPERTY_UNKNOWN);
    return pid;
}

loia::Optional<AuthoredChildRole> parse_child_role(loia::StrView role) {
    if (role == "stem") return AuthoredChildRole::STEM;
    if (role == "hook") return AuthoredChildRole::HOOK;
    if (role == "stem_slash") return AuthoredChildRole::STEM_SLASH;
    if (role == "dot") return AuthoredChildRole::DOT;
    if (role == "paren_left") return AuthoredChildRole::PAREN_LEFT;
    if (role == "paren_right") return AuthoredChildRole::PAREN_RIGHT;
    if (role == "tuplet_number") return AuthoredChildRole::TUPLET_NUMBER;
    if (role == "beam_fragment") return AuthoredChildRole::BEAM_FRAGMENT;
    if (role == "spanner_segment") return AuthoredChildRole::SPANNER_SEGMENT;
    if (role == "segment_text") return AuthoredChildRole::SEGMENT_TEXT;
    if (role == "hold_line") return AuthoredChildRole::HOLD_LINE;
    if (role == "tapping_slur_above") return AuthoredChildRole::TAPPING_SLUR_ABOVE;
    if (role == "tapping_slur_below") return AuthoredChildRole::TAPPING_SLUR_BELOW;
    return loia::nullopt;
}

struct ResolvedAuthored {
    Score *score = nullptr;
    EngravingObject *owner = nullptr;
    AuthoredTarget target;
};

Result<ResolvedAuthored> resolve_authored_target(const MasterScore &master, const AuthoredTargetRef &ref) {
    if (ref.ordinal < 0 || ref.subordinal < 0) return invalid("authored target ordinal and subordinal must be nonnegative");
    const auto resolved = resolve(master, ref.owner);
    if (!resolved) return loia::Unexpected(resolved.error());
    EngravingObject *owner = resolved->object;
    Score *score = owner->score();
    if (!score) return loia::Unexpected(Error{ErrorCode::STALE_HANDLE, "authored target owner is not in a score"});
    const auto handle = owner->source_handle();
    if (const auto child_role = parse_child_role(ref.role)) {
        const AuthoredChildKey key{*child_role, static_cast<loia::u32>(ref.ordinal), 0, static_cast<loia::u32>(ref.subordinal)};
        return ResolvedAuthored{score, owner, AuthoredTarget{ChildOverride{handle, key}}};
    }
    if (ref.subordinal != 0) return invalid(loia::format("authored target role '{}' does not use subordinal", ref.role));
    if (ref.role == "measure_number") {
        return ResolvedAuthored{score, owner,
                                AuthoredTarget{MeasureDecoration{handle, static_cast<engrave::score::staff_idx_t>(ref.ordinal),
                                                                 MeasureDecorationSlot::MeasureNumber}}};
    }
    if (ref.role == "mmrest_range") {
        return ResolvedAuthored{score, owner,
                                AuthoredTarget{MeasureDecoration{handle, static_cast<engrave::score::staff_idx_t>(ref.ordinal),
                                                                 MeasureDecorationSlot::MMRestRange}}};
    }
    if (ref.role == "spacer_up") {
        return ResolvedAuthored{score, owner,
                                AuthoredTarget{MeasureDecoration{handle, static_cast<engrave::score::staff_idx_t>(ref.ordinal),
                                                                 MeasureDecorationSlot::SpacerUp}}};
    }
    if (ref.role == "spacer_down") {
        return ResolvedAuthored{score, owner,
                                AuthoredTarget{MeasureDecoration{handle, static_cast<engrave::score::staff_idx_t>(ref.ordinal),
                                                                 MeasureDecorationSlot::SpacerDown}}};
    }
    if (ref.role == "staff_bracket") {
        return ResolvedAuthored{score, owner, AuthoredTarget{StaffBracket{handle, static_cast<loia::u32>(ref.ordinal)}}};
    }
    if (ref.role == "system_divider_left") {
        if (ref.ordinal != 0) return invalid("system_divider_left does not use ordinal");
        return ResolvedAuthored{score, owner, AuthoredTarget{SystemDecoration{handle, SystemDecorationSlot::DividerLeft}}};
    }
    if (ref.role == "system_divider_right") {
        if (ref.ordinal != 0) return invalid("system_divider_right does not use ordinal");
        return ResolvedAuthored{score, owner, AuthoredTarget{SystemDecoration{handle, SystemDecorationSlot::DividerRight}}};
    }
    return invalid(loia::format("unknown authored target role '{}'", ref.role));
}

// A colour override has no value validation that depends on live state.
// Resolve its handle only after the creating publication has enrolled it.
Result<void> staged_colour(EditContext &ctx, const Target &target, const PropertyValue *value) {
    const auto ref = loia::get<OpRef>(target.ref);
    const auto type = ctx.journal()->created_types[ref.op];
    using engrave::score::ElementType;
    if (ref.op + 1 != ctx.op() || (type != ElementType::DYNAMIC && type != ElementType::HAIRPIN && type != ElementType::SLUR))
        return ctx.require_checkpoint();
    const auto mutation = engrave::score::element_property_mutation(type, Pid::COLOR);
    if (!mutation || !engrave::score::is_settable(*mutation)) return ctx.require_checkpoint();
    return ctx.publish([target, value = value ? loia::Optional<PropertyValue>(*value) : loia::nullopt](EditContext &context) {
        auto object = context.object(target);
        if (!object) loia::panic("newly published element not live");
        if (!value)
            (*object)->reset_property_linked(Pid::COLOR);
        else {
            const auto flags = (*object)->property_flags(Pid::COLOR);
            (*object)->change_property(Pid::COLOR, *value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
        }
    });
}

bool stable_property_target(const EngravingObject &owner) {
    return owner.is_note() || owner.is_chord() || owner.is_rest() || owner.is_measure() || owner.is_spanner();
}

// Beam promotion, routed setters and decoration removal depend on live
// ownership. Only stable child keys and per-staff measure slots can be staged.
bool stable_override(const ResolvedAuthored &r, Pid pid, const PropertyValue &value, bool reset) {
    if (!stable_property_target(*r.owner) || !engrave::score::valid_authored_override(*r.score, r.target, pid, value, reset)) return false;
    if (const auto *child = loia::get_if<ChildOverride>(&r.target)) {
        const auto role = child->key.role;
        if (role == AuthoredChildRole::SPANNER_SEGMENT)
            return !r.owner->is_text_line_base() && (pid != Pid::SLUR_UOFF4 || r.owner->is_slur());
        return role == AuthoredChildRole::STEM || role == AuthoredChildRole::HOOK || role == AuthoredChildRole::DOT;
    }
    return loia::holds_alternative<MeasureDecoration>(r.target);
}

// Only explicitly reviewed style changes may bypass the structural checkpoint.
bool is_rhythm_neutral_style(engrave::score::Sid sid) {
    using engrave::score::Sid;
    switch (sid) {
        case Sid::PAGE_WIDTH:
        case Sid::PAGE_HEIGHT:
        case Sid::PAGE_PRINTABLE_WIDTH:
        case Sid::PAGE_EVEN_LEFT_MARGIN:
        case Sid::PAGE_ODD_LEFT_MARGIN:
        case Sid::PAGE_EVEN_TOP_MARGIN:
        case Sid::PAGE_EVEN_BOTTOM_MARGIN:
        case Sid::PAGE_ODD_TOP_MARGIN:
        case Sid::PAGE_ODD_BOTTOM_MARGIN:
        case Sid::PAGE_TWOSIDED:
        case Sid::STAFF_UPPER_BORDER:
        case Sid::STAFF_LOWER_BORDER:
        case Sid::STAFF_HEADER_FOOTER_PADDING:
        case Sid::STAFF_DISTANCE:
        case Sid::INSTRUMENT_NAME_OFFSET:
        case Sid::AKKOLADE_DISTANCE:
        case Sid::MIN_SYSTEM_DISTANCE:
        case Sid::MAX_SYSTEM_DISTANCE:
        case Sid::ALIGN_SYSTEM_TO_MARGIN:
        case Sid::ENABLE_VERTICAL_SPREAD:
        case Sid::SPREAD_SYSTEM:
        case Sid::SPREAD_SQUARE_BRACKET:
        case Sid::SPREAD_CURLY_BRACKET:
        case Sid::MIN_SYSTEM_SPREAD:
        case Sid::MAX_SYSTEM_SPREAD:
        case Sid::MIN_STAFF_SPREAD:
        case Sid::MAX_STAFF_SPREAD:
        case Sid::MAX_AKKOLADE_DISTANCE:
        case Sid::MAX_PAGE_FILL_SPREAD:
        case Sid::MIN_MEASURE_WIDTH:
        case Sid::BAR_WIDTH:
        case Sid::DOUBLE_BAR_WIDTH:
        case Sid::END_BAR_WIDTH:
        case Sid::DASH_BAR_WIDTH:
        case Sid::SPACING_DENSITY:
        case Sid::MEASURE_SPACING:
        case Sid::STAFF_LINE_WIDTH:
        case Sid::LEDGER_LINE_WIDTH:
        case Sid::HAIRPIN_LINE_WIDTH:
        case Sid::PEDAL_LINE_WIDTH:
        case Sid::LYRICS_MIN_DISTANCE:
        case Sid::LYRICS_LINE_HEIGHT:
        case Sid::LYRICS_PLACEMENT:
        case Sid::DEFAULT_FONT_FACE:
        case Sid::DEFAULT_FONT_SIZE:
        case Sid::DEFAULT_FONT_STYLE:
        case Sid::DEFAULT_COLOR:
        case Sid::DEFAULT_LINE_SPACING:
        case Sid::TITLE_FONT_FACE:
        case Sid::TITLE_FONT_SIZE:
        case Sid::TITLE_FONT_STYLE:
        case Sid::TITLE_COLOR:
        case Sid::TITLE_LINE_SPACING:
        case Sid::SUB_TITLE_FONT_FACE:
        case Sid::SUB_TITLE_FONT_SIZE:
        case Sid::SUB_TITLE_FONT_STYLE:
        case Sid::SUB_TITLE_COLOR:
        case Sid::SUB_TITLE_LINE_SPACING:
        case Sid::COMPOSER_FONT_FACE:
        case Sid::COMPOSER_FONT_SIZE:
        case Sid::COMPOSER_FONT_STYLE:
        case Sid::COMPOSER_COLOR:
        case Sid::COMPOSER_LINE_SPACING:
        case Sid::LYRICIST_FONT_FACE:
        case Sid::LYRICIST_FONT_SIZE:
        case Sid::LYRICIST_FONT_STYLE:
        case Sid::LYRICIST_COLOR:
        case Sid::LYRICIST_LINE_SPACING:
        case Sid::LYRICS_ODD_FONT_FACE:
        case Sid::LYRICS_ODD_FONT_SIZE:
        case Sid::LYRICS_ODD_FONT_STYLE:
        case Sid::LYRICS_ODD_COLOR:
        case Sid::LYRICS_ODD_LINE_SPACING:
        case Sid::LYRICS_EVEN_FONT_FACE:
        case Sid::LYRICS_EVEN_FONT_SIZE:
        case Sid::LYRICS_EVEN_FONT_STYLE:
        case Sid::LYRICS_EVEN_COLOR:
        case Sid::LYRICS_EVEN_LINE_SPACING:
        case Sid::STAFF_TEXT_FONT_FACE:
        case Sid::STAFF_TEXT_FONT_SIZE:
        case Sid::STAFF_TEXT_FONT_STYLE:
        case Sid::STAFF_TEXT_COLOR:
        case Sid::STAFF_TEXT_LINE_SPACING:
        case Sid::SYSTEM_TEXT_FONT_FACE:
        case Sid::SYSTEM_TEXT_FONT_SIZE:
        case Sid::SYSTEM_TEXT_FONT_STYLE:
        case Sid::SYSTEM_TEXT_COLOR:
        case Sid::SYSTEM_TEXT_LINE_SPACING:
        case Sid::TEMPO_FONT_FACE:
        case Sid::TEMPO_FONT_SIZE:
        case Sid::TEMPO_FONT_STYLE:
        case Sid::TEMPO_COLOR:
        case Sid::TEMPO_LINE_SPACING:
        case Sid::DYNAMICS_FONT_FACE:
        case Sid::DYNAMICS_FONT_SIZE:
        case Sid::DYNAMICS_FONT_STYLE:
        case Sid::DYNAMICS_COLOR:
        case Sid::DYNAMICS_LINE_SPACING:
        case Sid::EXPRESSION_FONT_FACE:
        case Sid::EXPRESSION_FONT_SIZE:
        case Sid::EXPRESSION_FONT_STYLE:
        case Sid::EXPRESSION_COLOR:
        case Sid::EXPRESSION_LINE_SPACING:
        case Sid::HEADER_FONT_FACE:
        case Sid::HEADER_FONT_SIZE:
        case Sid::HEADER_FONT_STYLE:
        case Sid::HEADER_COLOR:
        case Sid::HEADER_LINE_SPACING:
        case Sid::FOOTER_FONT_FACE:
        case Sid::FOOTER_FONT_SIZE:
        case Sid::FOOTER_FONT_STYLE:
        case Sid::FOOTER_COLOR:
        case Sid::FOOTER_LINE_SPACING:
        case Sid::COPYRIGHT_FONT_FACE:
        case Sid::COPYRIGHT_FONT_SIZE:
        case Sid::COPYRIGHT_FONT_STYLE:
        case Sid::COPYRIGHT_COLOR:
        case Sid::COPYRIGHT_LINE_SPACING:
        case Sid::PAGE_NUMBER_FONT_FACE:
        case Sid::PAGE_NUMBER_FONT_SIZE:
        case Sid::PAGE_NUMBER_FONT_STYLE:
        case Sid::PAGE_NUMBER_COLOR:
        case Sid::PAGE_NUMBER_LINE_SPACING:
        case Sid::MEASURE_NUMBER_FONT_FACE:
        case Sid::MEASURE_NUMBER_FONT_SIZE:
        case Sid::MEASURE_NUMBER_FONT_STYLE:
        case Sid::MEASURE_NUMBER_COLOR:
        case Sid::MEASURE_NUMBER_LINE_SPACING:
        case Sid::REHEARSAL_MARK_FONT_FACE:
        case Sid::REHEARSAL_MARK_FONT_SIZE:
        case Sid::REHEARSAL_MARK_FONT_STYLE:
        case Sid::REHEARSAL_MARK_COLOR:
        case Sid::REHEARSAL_MARK_LINE_SPACING:
        case Sid::FINGERING_FONT_FACE:
        case Sid::FINGERING_FONT_SIZE:
        case Sid::FINGERING_FONT_STYLE:
        case Sid::FINGERING_COLOR:
        case Sid::FINGERING_LINE_SPACING: return true;
        default: return false;
    }
}

// The element of a step, provided its type lets an edit set (or reset) the property.
Result<EngravingObject *> settable_object(EditContext &context, const Target &target, Pid pid, bool allow_encoded = false) {
    auto object = context.object(target);
    if (!object) return object;
    if (pid == Pid::TIMESIG_ACTUAL && (*object)->score() != &context.master())
        return invalid("changing the measure length requires the master score");
    const auto mc = engrave::score::element_property_mutation((*object)->type(), pid);
    if (!mc.has_value()) {
        auto message = loia::format("a {} has no property '{}'", (*object)->type_name(), name_of(pid));
        if ((*object)->is_chord() && settable("Note", pid).has_value()) {
            Error error{ErrorCode::INVALID_ARGUMENT, message + " (select a Note inside this Chord by index or pitch)"};
            error.reason = Reason::NOTE_SELECTOR_REQUIRED;
            error.selector = SelectorError{SelectorError::Kind::NOTE_REQUIRED};
            return loia::Unexpected(loia::move(error));
        }
        return invalid(loia::move(message), Reason::PROPERTY_NOT_ON_TYPE);
    }
    if (!engrave::score::is_settable(*mc) && !(allow_encoded && *mc == MutationClass::ENCODED))
        return reject_mutation(*mc, pid, loia::format("a {}", (*object)->type_name()));
    return object;
}

} // namespace

Result<loia::Vec<PropertyRead>> read_authored_target(const MasterScore &master, const AuthoredTargetRef &ref,
                                                     const loia::Vec<loia::String> &props) {
    const auto resolved = resolve_authored_target(master, ref);
    if (!resolved) return loia::Unexpected(resolved.error());
    loia::Vec<PropertyRead> reads;
    if (props.empty()) {
        for (const auto &spec : engrave::score::property_specs()) {
            if (const auto value = engrave::score::get_authored(*resolved->score, resolved->target, spec.id); value && value->is_valid()) {
                reads.push_back(PropertyRead{
                    .name = loia::String(spec.api_name),
                    .value = to_value(spec.type, *value),
                    .is_default = false,
                    .styled = false,
                });
            }
        }
        loia::sort(reads.begin(), reads.end(), [](const PropertyRead &a, const PropertyRead &b) noexcept { return a.name < b.name; });
        return reads;
    }
    reads.reserve(props.size());
    for (const loia::String &name : props) {
        const Pid pid = pid_of(name);
        if (pid == Pid::END) return loia::Unexpected(Error{ErrorCode::NOT_FOUND, loia::format("no property '{}'", name)});
        const auto value = engrave::score::get_authored(*resolved->score, resolved->target, pid);
        const bool present = value.has_value() && value->is_valid();
        reads.push_back(PropertyRead{
            .name = loia::String(name_of(pid)),
            .value = present ? to_value(engrave::score::property_type(pid), *value) : Value{},
            .is_default = !present,
            .styled = false,
        });
    }
    return reads;
}

Result<Step> prepare(EditContext &context, const SetProperty &op) {
    const auto pid = property_id(op.property);
    if (!pid) return loia::Unexpected(pid.error());
    if (const auto *authored = loia::get_if<AuthoredTargetRef>(&op.target)) {
        const MutationClass mc = engrave::score::property_spec(*pid).mutation;
        if (!engrave::score::is_settable(mc)) return reject_mutation(mc, *pid, loia::format("authored target '{}'", authored->role));
        auto preflight = resolve_authored_target(context.master(), *authored);
        if (!preflight) return loia::Unexpected(preflight.error());
        if (auto allowed = context.check_scope(*preflight->owner); !allowed) return loia::Unexpected(allowed.error());
        auto value = property_value(*pid, op.value);
        if (!value) return loia::Unexpected(value.error());
        return [ref = *authored, pid = *pid, value = *value](EditContext &ctx) -> Result<void> {
            const auto resolved = resolve_authored_target(ctx.master(), ref);
            if (!resolved) return loia::Unexpected(resolved.error());
            if (auto allowed = ctx.check_scope(*resolved->owner); !allowed) return loia::Unexpected(allowed.error());
            if (ctx.journal()) {
                if (!stable_override(*resolved, pid, value, false)) return ctx.require_checkpoint();
                return ctx.publish([r = *resolved, pid, value](EditContext &) {
                    if (!engrave::score::set_authored(*r.score, r.target, pid, value)) loia::panic("validated authored override rejected");
                });
            }
            if (!engrave::score::set_authored(*resolved->score, resolved->target, pid, value)) {
                return invalid(loia::format("authored target '{}' does not accept property '{}'", ref.role, name_of(pid)));
            }
            return {};
        };
    }
    auto target = context.property_target(op.target);
    if (!target) return loia::Unexpected(target.error());
    if (target->object) {
        const auto object = settable_object(context, *target, *pid);
        if (!object) return loia::Unexpected(object.error());
    }
    auto value = property_value(*pid, op.value);
    if (!value) return loia::Unexpected(value.error());
    return [target = *target, pid = *pid, value = *value](EditContext &context) -> Result<void> {
        if (context.journal() && pid == Pid::COLOR) {
            if (const auto *made = loia::get_if<OpRef>(&target.ref); made && !made->item) return staged_colour(context, target, &value);
        }
        const auto object = settable_object(context, target, pid);
        if (!object) return loia::Unexpected(object.error());
        if (auto valid = validate_setting((*object)->type_name(), {pid, value}, *object); !valid) return valid;
        if (context.journal()) {
            if (!stable_property_target(**object)) return context.require_checkpoint();
            return context.publish([item = *object, pid, value](EditContext &) {
                const auto flags = item->property_flags(pid);
                item->change_property(pid, value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
            });
        }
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
                return invalid("changing the measure meter requires a time signature change");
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
    const auto pid = property_id(op.property);
    if (!pid) return loia::Unexpected(pid.error());
    if (const auto *authored = loia::get_if<AuthoredTargetRef>(&op.target)) {
        const MutationClass mc = engrave::score::property_spec(*pid).mutation;
        if (!engrave::score::is_settable(mc)) return reject_mutation(mc, *pid, loia::format("authored target '{}'", authored->role));
        auto preflight = resolve_authored_target(context.master(), *authored);
        if (!preflight) return loia::Unexpected(preflight.error());
        if (auto allowed = context.check_scope(*preflight->owner); !allowed) return loia::Unexpected(allowed.error());
        return [ref = *authored, pid = *pid](EditContext &ctx) -> Result<void> {
            const auto resolved = resolve_authored_target(ctx.master(), ref);
            if (!resolved) return loia::Unexpected(resolved.error());
            if (auto allowed = ctx.check_scope(*resolved->owner); !allowed) return loia::Unexpected(allowed.error());
            if (ctx.journal()) {
                if (!stable_override(*resolved, pid, {}, true)) return ctx.require_checkpoint();
                return ctx.publish([r = *resolved, pid](EditContext &) {
                    if (!engrave::score::reset_authored(*r.score, r.target, pid)) loia::panic("validated authored override rejected");
                });
            }
            if (!engrave::score::reset_authored(*resolved->score, resolved->target, pid)) {
                return invalid(loia::format("authored target '{}' does not accept property '{}'", ref.role, name_of(pid)));
            }
            return {};
        };
    }
    auto target = context.property_target(op.target);
    if (!target) return loia::Unexpected(target.error());
    if (target->object) {
        const auto object = settable_object(context, *target, *pid, true);
        if (!object) return loia::Unexpected(object.error());
    }
    return [target = *target, pid = *pid](EditContext &context) -> Result<void> {
        if (context.journal() && pid == Pid::COLOR) {
            if (const auto *made = loia::get_if<OpRef>(&target.ref); made && !made->item) return staged_colour(context, target, nullptr);
        }
        const auto object = settable_object(context, target, pid, true);
        if (!object) return loia::Unexpected(object.error());
        if (context.journal() && !stable_property_target(**object)) return context.require_checkpoint();
        return context.publish([item = *object, pid](EditContext &) { item->reset_property_linked(pid); });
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
        if (context.journal() && !is_rhythm_neutral_style(sid)) return context.require_checkpoint();
        return context.publish([owner = *score, sid, value](EditContext &) { owner->change_style_val(sid, value); });
    };
}

} // namespace engrave::api
