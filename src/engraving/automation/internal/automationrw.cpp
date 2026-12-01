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

#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include <base/json.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>

#include "engraving/automation/automationdata.h"
#include "engraving/dom/mscore.h"
#include "global/io/writebudget.h"
#include "global/log.h"

using namespace mu::engraving;

namespace {

constexpr base::JsonWriteOptions k_pretty_archive_opts{
    .indent = 2,
    .escape_slash = true,
    .escape_del = true,
    .repair_invalid_utf8 = true,
};

base::Optional<int> rounded_int(base::JsonRef value) {
    const auto number = value.try_f64();
    if (!number) return base::nullopt;
    const double rounded = std::round(*number);
    if (rounded >= std::numeric_limits<int>::min() && rounded <= std::numeric_limits<int>::max()) {
        return static_cast<int>(rounded);
    }
    return base::nullopt;
}

constexpr base::Pair<AutomationType, base::StrView> automation_types[]{
    {AutomationType::DYNAMICS, "Dynamics"},
    {AutomationType::TEMPO, "Tempo"},
    {AutomationType::VOLUME, "Volume"},
    {AutomationType::PAN, "Pan"},
};

constexpr base::StrView from_previous = "FromPrevious";

base::StrView automation_type_name(AutomationType type) {
    for (const auto &[candidate, name] : automation_types) {
        if (candidate == type) return name;
    }
    return {};
}

muse::ID read_id(base::JsonRef field) {
    const base::StrView text = field.str_or();
    if (text.empty()) return muse::ID{};
    std::uint64_t value = 0;
    const auto end = text.data() + text.size();
    const auto [next, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && next == end ? muse::ID(value) : muse::ID{};
}

AutomationCurveKey read_key(base::JsonRef curve) {
    const base::StrView type_name = curve["type"].str_or();
    AutomationType type = AutomationType::UNKNOWN;
    for (const auto &[candidate, name] : automation_types) {
        if (name == type_name) {
            type = candidate;
            break;
        }
    }

    if (const base::JsonRef part = curve["partId"]) {
        const base::StrView inst = curve["instrumentId"].str_or();
        return AutomationCurveKey::instrument(type, {read_id(part), muse::String::from_std_string(std::string(inst.data(), inst.size()))});
    }
    if (const base::JsonRef staff = curve["staffId"]) {
        std::optional<size_t> voice_idx;
        if (const base::JsonRef voice_field = curve["voiceId"]) {
            const auto voice = voice_field.try_f64();
            if (!voice || *voice < 0 || *voice >= ::mu::engraving::voices || std::trunc(*voice) != *voice) {
                return {};
            }
            voice_idx = static_cast<size_t>(*voice);
        }
        return AutomationCurveKey::staff(type, read_id(staff), voice_idx);
    }
    return AutomationCurveKey::global(type);
}

double number(base::JsonRef object, base::StrView key) { return object[key].f64_or(); }

AutomationPoint read_point(base::JsonRef source) {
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

    if (const base::JsonRef item = source["itemId"]) {
        const base::StrView s = item.str_or();
        point.item_id = EID::from_std_string(std::string(s.data(), s.size()));
    }
    if (const base::JsonRef generated = source["generated"]) {
        if (const auto b = generated.try_bool())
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
base::String automation_number(double value) {
    if (!std::isfinite(value)) throw std::overflow_error("Non-finite automation point");
    if (std::abs(value) < 0x1p53 && std::trunc(value) == value) {
        char buffer[32];
        const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), static_cast<std::int64_t>(value));
        if (error != std::errc{}) throw std::overflow_error("Cannot write automation point");
        return base::String(buffer, static_cast<base::usize>(end - buffer));
    }

    // A fixed decimal can need all 309 significant integer digits of a double.
    char buffer[320];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 6);
    if (error != std::errc{}) throw std::overflow_error("Cannot write automation point");
    const char *trimmed = end;
    while (trimmed[-1] == '0') --trimmed;
    if (trimmed[-1] == '.') --trimmed;
    return base::String(buffer, static_cast<base::usize>(trimmed - buffer));
}

void write_point(base::JsonWriter &writer, utick_t tick, const AutomationPoint &point) {
    writer.begin_object();
    const auto *arrival = std::get_if<AutomationPoint::ExplicitArrival>(&point.value.in_value);
    if (arrival && !arrival->ease.is_none()) {
        writer.key("ease");
        writer.begin_array();
        writer.begin_object();
        writer.key("t");
        writer.write_raw(automation_number(arrival->ease.t.raw()));
        writer.key("value");
        writer.write_raw(automation_number(arrival->ease.value.raw()));
        writer.end_object();
        writer.end_array();
    }
    if (point.generated) {
        writer.key("generated");
        writer.write_bool(true);
    }
    if (arrival) {
        writer.key("inValue");
        writer.write_raw(automation_number(arrival->value.raw()));
    } else {
        writer.key("inValueKind");
        writer.write_string(from_previous);
    }
    if (point.item_id) {
        writer.key("itemId");
        writer.write_string(point.item_id->to_std_string());
    }
    writer.key("outValue");
    writer.write_raw(automation_number(point.value.out_value.raw()));
    writer.key("tick");
    writer.write_i64(static_cast<base::i64>(tick));
    writer.end_object();
}

} // namespace

void AutomationRW::read(AutomationData &data, const muse::ByteArray &bytes) {
    if (bytes.empty()) return;

    const base::StrView source(bytes.const_char(), bytes.size());
    const auto parsed = base::parse_json(source);
    if (!parsed) {
        LOGE() << "Failed to parse automation JSON: " << base::format_json_error(parsed.error(), source).view();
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
            const base::JsonRef tick_field = point["tick"];
            const auto tick_num = tick_field.try_f64();
            if (!tick_num || *tick_num < 0.0) continue;
            const auto tick = rounded_int(tick_field);
            if (!tick) continue;

            AutomationCurve &curve = curves[key];
            curve.try_emplace(curve.end(), *tick, read_point(point));
        }
    }

    data.set_curves(std::move(curves));
}

muse::ByteArray AutomationRW::write(const AutomationData &data, bool write_generated) {
    auto *budget = muse::io::active_write_budget;
    if (budget && !budget->archive_entry) budget = nullptr;
    // Each point can materialize four fixed decimals of up to 320 bytes,
    // plus the formatted JSON representation.
    constexpr std::uint64_t curve_workspace = 512;
    constexpr std::uint64_t point_workspace = 8 * 320 + 256;

    base::JsonWriter writer(k_pretty_archive_opts);
    writer.begin_array();
    for (const auto &[key, curve] : data.curves()) {
        IF_ASSERT_FAILED(key.is_valid()) { continue; }

        if (budget && !budget->charge(curve_workspace)) throw muse::io::WriteBudgetStop{};
        bool has_points = false;
        for (const auto &[tick, point] : curve) {
            base::ignore = tick;
            if (write_generated || !point.generated) {
                has_points = true;
                break;
            }
            if (budget && !budget->poll()) throw muse::io::WriteBudgetStop{};
        }
        if (!has_points) continue;

        writer.begin_object();
        const auto track = key.track_id();
        const auto staff = !track ? key.staff_id() : std::nullopt;
        if (track) {
            writer.key("instrumentId");
            writer.write_string(track->instrument_id.to_std_string());
            writer.key("partId");
            writer.write_string(track->part_id.to_std_string());
        }
        writer.key("points");
        writer.begin_array();
        for (const auto &[tick, point] : curve) {
            if (write_generated || !point.generated) {
                if (budget && !budget->charge(point_workspace)) throw muse::io::WriteBudgetStop{};
                write_point(writer, tick, point);
            } else if (budget && !budget->poll()) {
                throw muse::io::WriteBudgetStop{};
            }
        }
        writer.end_array();
        if (staff) {
            writer.key("staffId");
            writer.write_string(staff->to_std_string());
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
    base::String text = writer.take();
    text.push_back('\n');
    return muse::ByteArray(text.data(), text.size());
}
