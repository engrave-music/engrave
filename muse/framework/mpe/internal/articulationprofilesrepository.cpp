/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

#include "articulationprofilesrepository.h"

#include <cmath>
#include <limits>
#include <string>

#include <base/algo.h>
#include <base/json.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/utility.h>
#include <base/vec.h>

#include "internal/articulationstringutils.h"
#include "log.h"

using namespace muse;
using namespace muse::mpe;

static const FlatMap<ArticulationFamily, io::PathT> default_articulation_profiles = {
    {ArticulationFamily::KEYBOARDS, io::PathT(":/mpe/resources/general_keyboard_articulations_profile.json")},
    {ArticulationFamily::STRINGS, io::PathT(":/mpe/resources/general_strings_articulations_profile.json")},
    {ArticulationFamily::WINDS, io::PathT(":/mpe/resources/general_winds_articulations_profile.json")},
    {ArticulationFamily::PERCUSSIONS, io::PathT(":/mpe/resources/general_percussion_articulations_profile.json")},
    {ArticulationFamily::VOICES, io::PathT(":/mpe/resources/general_voice_articulations_profile.json")}};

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

int integer(base::JsonRef object, base::StrView key) { return rounded_int(object[key]).value_or(0); }

template <class Map>
void read_offsets(Map &dest, base::JsonRef source) {
    for (const auto &entry : source.elements()) {
        dest.emplace(integer(entry, "offsetPosition"), integer(entry, "offsetValue"));
    }
}

ArticulationPattern read_pattern(base::JsonRef source) {
    ArticulationPattern pattern;
    for (const auto &entry : source.elements()) {
        const base::JsonRef arrangement = entry["arrangementPattern"];
        const base::JsonRef pitch = entry["pitchPattern"];
        const base::JsonRef expression = entry["expressionPattern"];
        ArticulationPatternSegment segment;
        segment.arrangement_pattern = {integer(arrangement, "durationFactor"), integer(arrangement, "timestampOffset")};
        read_offsets(segment.pitch_pattern.pitch_offset_map, pitch["pitchOffsets"]);
        read_offsets(segment.expression_pattern.dynamic_offset_map, expression["dynamicOffsets"]);
        pattern.emplace(integer(entry, "patternPosition"), base::move(segment));
    }
    return pattern;
}

void write_offsets(base::JsonWriter &writer, const auto &source) {
    writer.begin_array();
    for (const auto &[position, value] : source) {
        writer.begin_object();
        writer.key("offsetPosition");
        writer.write_int(static_cast<int>(position));
        writer.key("offsetValue");
        writer.write_int(static_cast<int>(value));
        writer.end_object();
    }
    writer.end_array();
}

void write_pattern(base::JsonWriter &writer, const ArticulationPattern &pattern) {
    writer.begin_array();
    for (const auto &[position, segment] : pattern) {
        writer.begin_object();
        writer.key("arrangementPattern");
        writer.begin_object();
        writer.key("durationFactor");
        writer.write_int(static_cast<int>(segment.arrangement_pattern.duration_factor_value));
        writer.key("timestampOffset");
        writer.write_int(static_cast<int>(segment.arrangement_pattern.timestamp_offset_value));
        writer.end_object();

        writer.key("expressionPattern");
        writer.begin_object();
        writer.key("dynamicOffsets");
        write_offsets(writer, segment.expression_pattern.dynamic_offset_map);
        writer.end_object();

        writer.key("patternPosition");
        writer.write_int(static_cast<int>(position));

        writer.key("pitchPattern");
        writer.begin_object();
        writer.key("pitchOffsets");
        write_offsets(writer, segment.pitch_pattern.pitch_offset_map);
        writer.end_object();
        writer.end_object();
    }
    writer.end_array();
}

} // namespace

ArticulationsProfilePtr ArticulationProfilesRepository::create_new() const { return std::make_shared<ArticulationsProfile>(); }

ArticulationsProfilePtr ArticulationProfilesRepository::default_profile(const ArticulationFamily family) const {
    if (default_profile_override) return *default_profile_override;
    const auto index = static_cast<size_t>(family);
    if (index >= default_profiles_.size()) {
        return nullptr;
    }
    auto &cached = default_profiles_[index];
    if (cached.has_value()) {
        return *cached;
    }

    auto path_search = ::default_articulation_profiles.find(family);

    if (path_search == ::default_articulation_profiles.cend()) {
        LOGE() << "Unable to find path for undefined articulations family";
        return nullptr;
    }

    ArticulationsProfilePtr result = load_profile(path_search->second);
    cached = result;

    return result;
}

ArticulationsProfilePtr ArticulationProfilesRepository::load_profile(const io::PathT &path) const {
    RetVal<ByteArray> file_reading = file_system()->read_file(path);

    if (!file_reading.ret) {
        LOGE() << "Unable to read profile, path: " << path;
        return nullptr;
    }

    const base::StrView source(file_reading.val.const_char(), file_reading.val.size());
    const auto parsed = base::parse_json(source, {.sort_keys = true});
    if (!parsed) {
        LOGE() << base::format_json_error(parsed.error(), source).view();
        return nullptr;
    }

    auto result = std::make_shared<ArticulationsProfile>();
    for (const auto &family : (*parsed)["supportedFamilies"].elements()) {
        const base::StrView sv = family.str_or();
        result->supported_families.push_back(articulation_family_from_string(std::string(sv.data(), sv.size())));
    }
    for (const auto &[name, pattern] : (*parsed)["patterns"].members()) {
        result->set_pattern(articulation_type_from_string(std::string(name.data(), name.size())), read_pattern(pattern));
    }
    return result;
}

void ArticulationProfilesRepository::save_profile(const io::PathT &path, const ArticulationsProfilePtr profile_ptr) {
    IF_ASSERT_FAILED(profile_ptr) { return; }

    base::Vec<base::Pair<base::String, const ArticulationPattern *>> patterns;
    for (const auto &[type, pattern] : profile_ptr->data()) {
        patterns.emplace_back(articulation_type_to_string(type).to_base_string(), pattern.get());
    }
    base::stable_sort(patterns.begin(), patterns.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

    base::JsonWriter writer(k_pretty_archive_opts);
    writer.begin_object();
    writer.key("patterns");
    writer.begin_object();
    for (base::usize i = 0; i < patterns.size(); ++i) {
        if (i + 1 < patterns.size() && patterns[i].first == patterns[i + 1].first) {
            continue;
        }
        writer.key(patterns[i].first.view());
        write_pattern(writer, *patterns[i].second);
    }
    writer.end_object();
    writer.key("supportedFamilies");
    writer.begin_array();
    for (const auto family : profile_ptr->supported_families) {
        writer.write_string(articulation_family_to_string(family).to_base_string().view());
    }
    writer.end_array();
    writer.end_object();

    base::String text = writer.take();
    text.push_back('\n');
    const Ret result = file_system()->write_file(path, ByteArray(text.data(), text.size()));
    if (!result) {
        LOGE() << "Unable to write MPE Articulation Profile, err: " << result.to_string();
    }
}
