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

#include <string>

#include <loia/algo.h>
#include <loia/io_error.h>
#include <loia/json.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "global/serialization/json_archive.h"
#include "internal/articulationstringutils.h"
#include "log.h"

using namespace muse;
using namespace muse::mpe;

static const FlatMap<ArticulationFamily, loia::StrView> default_articulation_profiles = {
    {ArticulationFamily::KEYBOARDS, ":/mpe/resources/general_keyboard_articulations_profile.json"},
    {ArticulationFamily::STRINGS, ":/mpe/resources/general_strings_articulations_profile.json"},
    {ArticulationFamily::WINDS, ":/mpe/resources/general_winds_articulations_profile.json"},
    {ArticulationFamily::PERCUSSIONS, ":/mpe/resources/general_percussion_articulations_profile.json"},
    {ArticulationFamily::VOICES, ":/mpe/resources/general_voice_articulations_profile.json"}};

namespace {

int integer(loia::JsonRef object, loia::StrView key) { return muse::json::rounded_int(object[key]).value_or(0); }

template <class Map>
void read_offsets(Map &dest, loia::JsonRef source) {
    for (const auto &entry : source.elements()) {
        dest.emplace(integer(entry, "offsetPosition"), integer(entry, "offsetValue"));
    }
}

ArticulationPattern read_pattern(loia::JsonRef source) {
    ArticulationPattern pattern;
    for (const auto &entry : source.elements()) {
        const loia::JsonRef arrangement = entry["arrangementPattern"];
        const loia::JsonRef pitch = entry["pitchPattern"];
        const loia::JsonRef expression = entry["expressionPattern"];
        ArticulationPatternSegment segment;
        segment.arrangement_pattern = {integer(arrangement, "durationFactor"), integer(arrangement, "timestampOffset")};
        read_offsets(segment.pitch_pattern.pitch_offset_map, pitch["pitchOffsets"]);
        read_offsets(segment.expression_pattern.dynamic_offset_map, expression["dynamicOffsets"]);
        pattern.emplace(integer(entry, "patternPosition"), loia::move(segment));
    }
    return pattern;
}

void write_offsets(loia::JsonWriter &writer, const auto &source) {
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

void write_pattern(loia::JsonWriter &writer, const ArticulationPattern &pattern) {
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

ArticulationsProfilePtr ArticulationProfilesRepository::load_profile(loia::StrView path) const {
    loia::IoResult<loia::Vec<loia::u8>> file_reading = file_system()->read_file(path);

    if (!file_reading) {
        LOGE() << "Unable to read profile, path: " << path;
        return nullptr;
    }

    const loia::StrView source(reinterpret_cast<const char *>(file_reading->data()), file_reading->size());
    const auto parsed = loia::parse_json(source, {.sort_keys = true});
    if (!parsed) {
        LOGE() << loia::format_json_error(parsed.error(), source).view();
        return nullptr;
    }

    auto result = std::make_shared<ArticulationsProfile>();
    for (const auto &family : (*parsed)["supportedFamilies"].elements()) {
        const loia::StrView sv = family.str_or();
        result->supported_families.push_back(articulation_family_from_string(std::string(sv.data(), sv.size())));
    }
    for (const auto &[name, pattern] : (*parsed)["patterns"].members()) {
        result->set_pattern(articulation_type_from_string(std::string(name.data(), name.size())), read_pattern(pattern));
    }
    return result;
}

void ArticulationProfilesRepository::save_profile(loia::StrView path, const ArticulationsProfilePtr profile_ptr) {
    IF_ASSERT_FAILED(profile_ptr) { return; }

    loia::Vec<loia::Pair<loia::String, const ArticulationPattern *>> patterns;
    for (const auto &[type, pattern] : profile_ptr->data()) {
        patterns.emplace_back(articulation_type_to_string(type).to_loia_string(), pattern.get());
    }
    loia::stable_sort(patterns.begin(), patterns.end(), [](const auto &a, const auto &b) noexcept { return a.first < b.first; });

    loia::JsonWriter writer(muse::json::k_pretty_archive_opts);
    writer.begin_object();
    writer.key("patterns");
    writer.begin_object();
    for (loia::usize i = 0; i < patterns.size(); ++i) {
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
        writer.write_string(articulation_family_to_string(family).to_loia_string().view());
    }
    writer.end_array();
    writer.end_object();

    loia::String text = writer.take();
    text.push_back('\n');
    const loia::IoResult<void> result =
        file_system()->write_file(path, loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(text.data()), text.size()));
    if (!result) {
        LOGE() << "Unable to write MPE Articulation Profile, err: " << result.error().message;
    }
}
