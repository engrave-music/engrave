/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "automationrw.h"

#include <loia/charconv.h>
#include <loia/json.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/try.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>

#include "engraving/automation/automationdata.h"
#include "engraving/dom/mscore.h"
#include "global/io/writebudget.h"
#include "global/log.h"
#include "global/serialization/json_archive.h"
#include "global/types/text_ops.h"

using namespace mu::engraving;

namespace {

constexpr loia::Pair<AutomationType, loia::StrView> automation_types[]{
    {AutomationType::DYNAMICS, "Dynamics"},
    {AutomationType::TEMPO, "Tempo"},
    {AutomationType::VOLUME, "Volume"},
    {AutomationType::PAN, "Pan"},
};

constexpr loia::StrView from_previous = "FromPrevious";

loia::StrView automation_type_name(AutomationType type) {
    for (const auto &[candidate, name] : automation_types) {
        if (candidate == type) return name;
    }
    return {};
}

muse::ID read_id(loia::JsonRef field) {
    const loia::StrView text = field.str_or();
    const auto parsed = loia::from_chars<loia::u64>(text);
    return parsed ? muse::ID(*parsed) : muse::ID{};
}

AutomationCurveKey read_key(loia::JsonRef curve) {
    const loia::StrView type_name = curve["type"].str_or();
    AutomationType type = AutomationType::UNKNOWN;
    for (const auto &[candidate, name] : automation_types) {
        if (name == type_name) {
            type = candidate;
            break;
        }
    }

    if (const loia::JsonRef part = curve["partId"]) {
        const loia::StrView inst = curve["instrumentId"].str_or();
        return AutomationCurveKey::instrument(type, {read_id(part), muse::text_ops::from_utf8(inst)});
    }
    if (const loia::JsonRef staff = curve["staffId"]) {
        loia::Optional<loia::usize> voice_idx;
        if (const loia::JsonRef voice_field = curve["voiceId"]) {
            const auto voice = voice_field.try_f64();
            if (!voice || *voice < 0 || *voice >= ::mu::engraving::voices || loia::trunc(*voice) != *voice) {
                return {};
            }
            voice_idx = static_cast<loia::usize>(*voice);
        }
        return AutomationCurveKey::staff(type, read_id(staff), voice_idx);
    }
    return AutomationCurveKey::global(type);
}

double number(loia::JsonRef object, loia::StrView key) { return object[key].f64_or(); }

AutomationPoint read_point(loia::JsonRef source) {
    AutomationPoint point;
    point.value.out_value = number(source, "outValue");

    if (source["inValueKind"].str_or() == from_previous) {
        point.value.in_value = AutomationPoint::ArrivalFromPrevious{};
    } else {
        AutomationPoint::Ease ease;
        const auto controls = source["ease"].elements();
        if (!controls.empty()) {
            const auto &control = controls.front();
            ease.t = number(control, "t");
            ease.value = number(control, "value");
        }
        point.value.in_value = AutomationPoint::ExplicitArrival{number(source, "inValue"), ease};
    }

    if (const loia::JsonRef item = source["itemId"]) {
        const loia::StrView s = item.str_or();
        point.item_id = EID::from_string(s);
    }
    if (const loia::JsonRef generated = source["generated"]) {
        if (const auto b = generated.try_bool(); b.has_value())
            point.generated = *b;
        else if (const auto n = generated.try_f64())
            point.generated = *n != 0.0;
        else if (const auto s = generated.try_str())
            point.generated = !s->empty();
        else
            point.generated = !generated.is_null();
    }
    return point;
}

// Older MSCZ writers stored decimals with up to six places, without exponents.
loia::Expected<loia::String, loia::String> automation_number(double value) {
    if (!loia::is_finite(value)) return loia::err(loia::String("Non-finite automation point"));
    if (loia::abs(value) < 0x1p53 && loia::trunc(value) == value) {
        char buffer[loia::kMaxIntChars];
        const auto written = loia::to_chars(loia::Span<char>(buffer), static_cast<loia::i64>(value));
        if (!written) return loia::err(loia::String("Cannot write automation point"));
        return loia::String(*written);
    }

    // A fixed decimal can need all 309 significant integer digits of a double.
    char buffer[320];
    const auto written = loia::to_chars(loia::Span<char>(buffer), value, loia::FloatFormat::Fixed, 6);
    if (!written) return loia::err(loia::String("Cannot write automation point"));
    loia::StrView trimmed = *written;
    while (!trimmed.empty() && trimmed.back() == '0') trimmed.remove_suffix(1);
    if (!trimmed.empty() && trimmed.back() == '.') trimmed.remove_suffix(1);
    return loia::String(trimmed);
}

loia::Expected<void, loia::String> write_point(loia::JsonWriter &writer, utick_t tick, const AutomationPoint &point) {
    writer.begin_object();
    const auto *arrival = loia::get_if<AutomationPoint::ExplicitArrival>(&point.value.in_value);
    if (arrival && !arrival->ease.is_none()) {
        LOIA_TRY_LET(const auto ease_t, automation_number(arrival->ease.t.raw()));
        LOIA_TRY_LET(const auto ease_val, automation_number(arrival->ease.value.raw()));
        writer.key("ease");
        writer.begin_array();
        writer.begin_object();
        writer.key("t");
        writer.write_raw(ease_t);
        writer.key("value");
        writer.write_raw(ease_val);
        writer.end_object();
        writer.end_array();
    }
    if (point.generated) {
        writer.key("generated");
        writer.write_bool(true);
    }
    if (arrival) {
        LOIA_TRY_LET(const auto in_val, automation_number(arrival->value.raw()));
        writer.key("inValue");
        writer.write_raw(in_val);
    } else {
        writer.key("inValueKind");
        writer.write_string(from_previous);
    }
    if (point.item_id) {
        writer.key("itemId");
        writer.write_string(point.item_id->to_string());
    }
    LOIA_TRY_LET(const auto out_val, automation_number(point.value.out_value.raw()));
    writer.key("outValue");
    writer.write_raw(out_val);
    writer.key("tick");
    writer.write_i64(static_cast<loia::i64>(tick));
    writer.end_object();
    return {};
}

} // namespace

void AutomationRW::read(AutomationData &data, loia::Span<const loia::u8> bytes) {
    if (bytes.empty()) return;

    const loia::StrView source(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    const auto parsed = loia::parse_json(source);
    if (!parsed) {
        LOGE() << "Failed to parse automation JSON: " << loia::format_json_error(parsed.error(), source).view();
        return;
    }
    if (!parsed->is_array()) {
        LOGE() << "Automation JSON must contain an array";
        return;
    }

    AutomationCurveMap curves;
    for (const auto &entry : parsed->elements()) {
        const AutomationCurveKey key = read_key(entry);
        if (!key.is_valid()) continue;

        for (const auto &point : entry["points"].elements()) {
            const loia::JsonRef tick_field = point["tick"];
            const auto tick_num = tick_field.try_f64();
            if (!tick_num || *tick_num < 0.0) continue;
            const auto tick = muse::json::rounded_int(tick_field);
            if (!tick) continue;

            AutomationCurve &curve = curves[key];
            curve.try_emplace(curve.end(), *tick, read_point(point));
        }
    }

    data.set_curves(loia::move(curves));
}

loia::Expected<loia::Vec<loia::u8>, loia::String> AutomationRW::write(const AutomationData &data, bool write_generated) {
    auto *budget = muse::io::active_write_budget;
    if (budget && !budget->archive_entry) budget = nullptr;
    auto budget_error = [budget]() -> loia::Unexpected<loia::String> {
        if (budget && budget->failure == muse::io::WriteBudget::Failure::CANCELLED) {
            return loia::err(loia::String("Automation write cancelled"));
        }
        return loia::err(loia::String("Automation write budget exceeded"));
    };
    // Each point can materialize four fixed decimals of up to 320 bytes,
    // plus the formatted JSON representation.
    constexpr loia::u64 curve_workspace = 512;
    constexpr loia::u64 point_workspace = 8 * 320 + 256;

    loia::JsonWriter writer(muse::json::k_pretty_archive_opts);
    writer.begin_array();
    for (const auto &[key, curve] : data.curves()) {
        IF_ASSERT_FAILED(key.is_valid()) { continue; }

        if (budget && !budget->charge(curve_workspace)) return budget_error();
        bool has_points = false;
        for (const auto &[tick, point] : curve) {
            loia::ignore = tick;
            if (write_generated || !point.generated) {
                has_points = true;
                break;
            }
            if (budget && !budget->poll()) return budget_error();
        }
        if (!has_points) continue;

        writer.begin_object();
        const auto track = key.track_id();
        const auto staff = !track ? key.staff_id() : loia::nullopt;
        if (track) {
            writer.key("instrumentId");
            writer.write_string(track->instrument_id.view());
            writer.key("partId");
            writer.write_string(track->part_id.to_string());
        }
        writer.key("points");
        writer.begin_array();
        for (const auto &[tick, point] : curve) {
            if (write_generated || !point.generated) {
                if (budget && !budget->charge(point_workspace)) return budget_error();
                LOIA_TRY_VOID(write_point(writer, tick, point));
            } else if (budget && !budget->poll()) {
                return budget_error();
            }
        }
        writer.end_array();
        if (staff) {
            writer.key("staffId");
            writer.write_string(staff->to_string());
        }
        writer.key("type");
        writer.write_string(automation_type_name(key.type));
        if (staff) {
            if (const auto voice = key.voice_idx()) {
                writer.key("voiceId");
                writer.write_int(static_cast<int>(*voice));
            }
        }
        writer.end_object();
    }
    writer.end_array();
    loia::String text = writer.take();
    text.push_back('\n');
    return loia::Vec<loia::u8>::from_span({reinterpret_cast<const loia::u8 *>(text.data()), text.size()});
}
