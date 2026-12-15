// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

using namespace engrave::score;

namespace engrave::api {
namespace {

// The name of a property value type whose value is opaque to the API.
loia::StrView opaque_name(PType type) {
    switch (type) {
        case PType::DRAW_PATH: return "draw_path";
        case PType::GROUPS: return "groups";
        case PType::PITCH_VALUES: return "pitch_values";
        case PType::DURATION_TYPE_WITH_DOTS: return "duration_type_with_dots";
        default: return "undefined";
    }
}

loia::StrView kind_name(ValueKind kind) {
    switch (kind) {
        case ValueKind::BOOL: return "bool";
        case ValueKind::INT: return "int";
        case ValueKind::REAL: return "real";
        case ValueKind::STRING: return "string";
        case ValueKind::POINT: return "point";
        case ValueKind::SIZE: return "size";
        case ValueKind::COLOR: return "color";
        case ValueKind::FRACTION: return "fraction";
        case ValueKind::ENUM: return "enum token";
        case ValueKind::INT_LIST: return "int list";
        case ValueKind::OPAQUE: return "opaque";
    }
    return "?";
}

Result<PropertyValue> fail(ValueKind expected) {
    return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                  .message = loia::format("expected a {} value", kind_name(expected)),
                                  .reason = Reason::VALUE_KIND});
}

// A caller's integer has to fit what the engine stores: a narrowing conversion that
// wraps or truncates is a value the caller did not ask for.
bool fits_int(loia::i64 value) { return value >= loia::min_value<int>() && value <= loia::max_value<int>(); }

Result<PropertyValue> out_of_range(loia::StrView what) {
    return loia::Unexpected(
        Error{.code = ErrorCode::INVALID_ARGUMENT, .message = loia::format("{} is out of range", what), .reason = Reason::VALUE_RANGE});
}

// An enum exchanged as its integer accepts exactly its contiguous enumerators
// [first, last]; a cast would store a value no enumerator names.
template <typename T>
Result<PropertyValue> int_enum_value(loia::i64 value, T first, T last) {
    if (value < static_cast<loia::i64>(first) || value > static_cast<loia::i64>(last)) {
        return out_of_range(
            loia::format("the value {} (expected {}..{})", value, static_cast<loia::i64>(first), static_cast<loia::i64>(last)));
    }
    return PropertyValue(static_cast<T>(value));
}

loia::Vec<loia::i64> int_list(loia::Span<const int> values) {
    loia::Vec<loia::i64> out;
    out.reserve(values.size());
    for (int v : values) out.push_back(v);
    return out;
}

} // namespace

ValueKind kind_of(PType type) noexcept {
    if (engrave::score::enum_spec(type) != nullptr) return ValueKind::ENUM;
    switch (type) {
        case PType::BOOL: return ValueKind::BOOL;
        case PType::INT:
        case PType::SIZE_T:
        // The enum types the engine stores and writes as plain ints.
        case PType::ORNAMENT_SHOW_ACCIDENTAL:
        case PType::CLEF_TO_BARLINE_POS:
        case PType::SLUR_STYLE_TYPE:
        case PType::NOTELINE_PLACEMENT_TYPE: return ValueKind::INT;
        case PType::INT_VEC: return ValueKind::INT_LIST;
        case PType::REAL:
        case PType::SPATIUM:
        case PType::ABSOLUTE:
        case PType::TEMPO: return ValueKind::REAL;
        case PType::STRING: return ValueKind::STRING;
        case PType::POINT:
        case PType::PAIR_REAL: return ValueKind::POINT;
        case PType::SIZE:
        case PType::SCALE: return ValueKind::SIZE;
        case PType::COLOR: return ValueKind::COLOR;
        case PType::FRACTION: return ValueKind::FRACTION;
        case PType::UNDEFINED:
        case PType::DRAW_PATH:
        case PType::GROUPS:
        case PType::PITCH_VALUES:
        case PType::DURATION_TYPE_WITH_DOTS: return ValueKind::OPAQUE;
        default: return ValueKind::OPAQUE;
    }
}

Unit unit_of(PType type) noexcept {
    switch (type) {
        case PType::SPATIUM: return Unit::SPATIUM;
        case PType::ABSOLUTE: return Unit::ABSOLUTE;
        default: return Unit::NONE;
    }
}

loia::Span<const loia::StrView> enum_tokens(PType type) noexcept {
    if (const auto *spec = engrave::score::enum_spec(type)) return spec->tokens;
    return {};
}

Value to_value(PType type, const PropertyValue &value) {
    if (const auto *spec = engrave::score::enum_spec(type)) return Enum{spec->print(value)};
    switch (type) {
        case PType::UNDEFINED: return {};
        case PType::BOOL: return value.to_bool();
        case PType::INT: return loia::i64(value.to_int());
        case PType::SIZE_T: return loia::i64(value.value<loia::usize>());
        case PType::INT_VEC: return int_list(value.value<loia::Vec<int>>());
        case PType::REAL: return value.to_double();
        case PType::SPATIUM: return value.value<Spatium>().val();
        case PType::ABSOLUTE: return value.to_double();
        case PType::TEMPO: return value.value<BeatsPerSecond>().val;
        case PType::STRING: return value.value<loia::String>();
        case PType::POINT: {
            const PointF point = value.value<PointF>();
            return Point{point.x(), point.y()};
        }
        case PType::PAIR_REAL: {
            const PairF pair = value.value<PairF>();
            return Point{pair.first, pair.second};
        }
        case PType::SIZE: {
            const SizeF size = value.value<SizeF>();
            return Size{size.width(), size.height()};
        }
        case PType::SCALE: {
            const ScaleF scale = value.value<ScaleF>();
            return Size{scale.width(), scale.height()};
        }
        case PType::COLOR: {
            const engrave::score::Color color = value.value<engrave::score::Color>();
            return Color{loia::u8(color.red()), loia::u8(color.green()), loia::u8(color.blue()), loia::u8(color.alpha())};
        }
        case PType::FRACTION: {
            const engrave::score::Fraction fraction = value.value<engrave::score::Fraction>();
            return engrave::Fraction{fraction.numerator(), fraction.denominator()};
        }
        case PType::ORNAMENT_SHOW_ACCIDENTAL: return loia::i64(value.value<OrnamentShowAccidental>());
        case PType::CLEF_TO_BARLINE_POS: return loia::i64(value.value<ClefToBarlinePosition>());
        case PType::SLUR_STYLE_TYPE: return loia::i64(value.value<SlurStyleType>());
        case PType::NOTELINE_PLACEMENT_TYPE: return loia::i64(value.value<NoteLineEndPlacement>());
        case PType::DRAW_PATH:
        case PType::GROUPS:
        case PType::PITCH_VALUES:
        case PType::DURATION_TYPE_WITH_DOTS: return Opaque{loia::String(opaque_name(type))};
        default: return {};
    }
}

Result<PropertyValue> from_value(PType type, const Value &value) {
    if (const auto *spec = engrave::score::enum_spec(type)) {
        if (const auto *token = loia::get_if<Enum>(&value)) {
            const loia::StrView text = type == PType::BARLINE_TYPE ? barline_token(token->token) : loia::StrView(token->token);
            if (auto parsed = spec->parse(text)) return loia::move(*parsed);
            return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                          .message = loia::format("unknown token '{}'", token->token),
                                          .reason = Reason::VALUE_TOKEN});
        }
        return fail(ValueKind::ENUM);
    }
    switch (type) {
        case PType::BOOL:
            if (const auto *v = loia::get_if<bool>(&value)) return PropertyValue(*v);
            return fail(ValueKind::BOOL);
        case PType::INT:
            if (const auto *v = loia::get_if<loia::i64>(&value)) {
                if (!fits_int(*v)) return out_of_range(loia::format("the int {}", *v));
                return PropertyValue(int(*v));
            }
            return fail(ValueKind::INT);
        case PType::SIZE_T:
            if (const auto *v = loia::get_if<loia::i64>(&value)) {
                if (*v < 0 || static_cast<loia::u64>(*v) > loia::max_value<loia::usize>()) {
                    return out_of_range(loia::format("the size {}", *v));
                }
                return PropertyValue(loia::usize(*v));
            }
            return fail(ValueKind::INT);
        case PType::INT_VEC:
            if (const auto *v = loia::get_if<loia::Vec<loia::i64>>(&value)) {
                loia::Vec<int> ints;
                ints.reserve(v->size());
                for (const loia::i64 entry : *v) {
                    if (!fits_int(entry)) return out_of_range(loia::format("the int {} in the list", entry));
                    ints.push_back(int(entry));
                }
                return PropertyValue(loia::move(ints));
            }
            return fail(ValueKind::INT_LIST);
        case PType::REAL:
            if (const auto *v = loia::get_if<double>(&value)) return PropertyValue(*v);
            return fail(ValueKind::REAL);
        case PType::SPATIUM:
            if (const auto *v = loia::get_if<double>(&value)) return PropertyValue(Spatium(*v));
            return fail(ValueKind::REAL);
        case PType::ABSOLUTE:
            if (const auto *v = loia::get_if<double>(&value)) return PropertyValue(*v);
            return fail(ValueKind::REAL);
        case PType::TEMPO:
            if (const auto *v = loia::get_if<double>(&value)) return PropertyValue(BeatsPerSecond(*v));
            return fail(ValueKind::REAL);
        case PType::STRING:
            if (const auto *v = loia::get_if<loia::String>(&value)) {
                return PropertyValue(engrave::base::text_ops::from_utf8(*v));
            }
            return fail(ValueKind::STRING);
        case PType::POINT:
            if (const auto *v = loia::get_if<Point>(&value)) return PropertyValue(PointF(v->x, v->y));
            return fail(ValueKind::POINT);
        case PType::PAIR_REAL:
            if (const auto *v = loia::get_if<Point>(&value)) return PropertyValue(PairF(v->x, v->y));
            return fail(ValueKind::POINT);
        case PType::SIZE:
            if (const auto *v = loia::get_if<Size>(&value)) return PropertyValue(SizeF(v->w, v->h));
            return fail(ValueKind::SIZE);
        case PType::SCALE:
            if (const auto *v = loia::get_if<Size>(&value)) return PropertyValue(ScaleF(v->w, v->h));
            return fail(ValueKind::SIZE);
        case PType::COLOR:
            if (const auto *v = loia::get_if<engrave::Color>(&value)) return PropertyValue(engrave::score::Color(v->r, v->g, v->b, v->a));
            return fail(ValueKind::COLOR);
        case PType::FRACTION:
            if (const auto *v = loia::get_if<engrave::Fraction>(&value)) {
                if (!fits_int(v->num) || !fits_int(v->den)) return out_of_range("a fraction term");
                return PropertyValue(engrave::score::Fraction(int(v->num), int(v->den)));
            }
            return fail(ValueKind::FRACTION);
        case PType::ORNAMENT_SHOW_ACCIDENTAL:
            if (const auto *v = loia::get_if<loia::i64>(&value))
                return int_enum_value(*v, OrnamentShowAccidental::DEFAULT, OrnamentShowAccidental::ALWAYS);
            return fail(ValueKind::INT);
        case PType::CLEF_TO_BARLINE_POS:
            if (const auto *v = loia::get_if<loia::i64>(&value))
                return int_enum_value(*v, ClefToBarlinePosition::AUTO, ClefToBarlinePosition::AFTER);
            return fail(ValueKind::INT);
        case PType::SLUR_STYLE_TYPE:
            // UNDEFINED is a slur's unset style, which to_value reports as -1.
            if (const auto *v = loia::get_if<loia::i64>(&value))
                return int_enum_value(*v, SlurStyleType::UNDEFINED, SlurStyleType::WIDE_DASHED);
            return fail(ValueKind::INT);
        case PType::NOTELINE_PLACEMENT_TYPE:
            if (const auto *v = loia::get_if<loia::i64>(&value))
                return int_enum_value(*v, NoteLineEndPlacement::LEFT_EDGE, NoteLineEndPlacement::OFFSET_ENDS);
            return fail(ValueKind::INT);
        case PType::DRAW_PATH:
        case PType::GROUPS:
        case PType::PITCH_VALUES:
        case PType::DURATION_TYPE_WITH_DOTS:
        case PType::UNDEFINED:
            return loia::Unexpected(Error{ErrorCode::UNSUPPORTED, loia::format("a {} value is read-only", opaque_name(type))});
        default: return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, "unknown property value type"});
    }
}

} // namespace engrave::api
