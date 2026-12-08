// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2021 MuseScore Limited and others

#include <array>
#include <cstddef>

#include <gtest/gtest.h>
#include <loia/arc.h>
#include <loia/utility.h>

#include "mpe/events.h"
#include "mpe/tests/utils/articulationutils.h"

using namespace muse::mpe;
using namespace muse::mpe::tests;

namespace {
struct NoteSeed {
    timestamp_t ts;
    pitch_level_t pitch;
};

constexpr duration_t k_duration = 500;
const dynamic_level_t k_forte = dynamic_level_from_type(DynamicType::F);
const dynamic_level_t k_natural = dynamic_level_from_type(DynamicType::NATURAL);
const std::array<NoteSeed, 4> k_notes = {{
    {0, pitch_level(PitchClass::A, 3)},
    {500, pitch_level(PitchClass::C, 4)},
    {1000, pitch_level(PitchClass::A, 3)},
    {1500, pitch_level(PitchClass::C, 4)},
}};

ArticulationPatternSegment make_segment(pitch_level_t pitch_diff, dynamic_level_t expr_dyn) {
    return {create_arrangement_pattern(hundred_percent, 0), create_simple_pitch_pattern(pitch_diff),
            create_simple_expression_pattern(expr_dyn)};
}

ArticulationPatternPtr make_single_scope(const ArticulationPatternSegment &seg) {
    ArticulationPattern scope;
    scope.emplace(0, seg);
    return loia::make_arc<const ArticulationPattern>(loia::move(scope));
}

TrackEvents emit_sequence(std::array<ArticulationMap, 4> &articulations) {
    TrackEvents track;
    FreezeProgress progress;
    for (size_t i = 0; i < k_notes.size(); ++i) {
        articulations[i].pre_calculate_average_data();
        emit_note(track, k_notes[i].ts, {k_notes[i].ts, k_duration, 0, 0, k_notes[i].pitch, k_forte, 0}, articulations[i], {}, progress);
    }
    return track;
}
} // namespace

TEST(MpeMultiNoteArticulationsTest, StandardPattern) {
    const auto standard = make_segment(0, k_natural);
    const auto pattern = make_single_scope(standard);

    std::array<ArticulationMap, 4> applied;
    for (auto &map : applied) {
        map.emplace(ArticulationType::STANDARD,
                    ArticulationAppliedData(ArticulationMeta(ArticulationType::STANDARD, pattern, 0, k_duration), 0, hundred_percent));
    }

    const TrackEvents track = emit_sequence(applied);
    ASSERT_EQ(track.notes.size(), k_notes.size());
    for (const NoteRecord &note : track.notes) {
        EXPECT_EQ(note.nominal_timestamp, note.actual_timestamp);
        EXPECT_EQ(note.nominal_duration, note.actual_duration);
        EXPECT_EQ(max_amplitude_level(track.expression_curve(note).value()), k_forte);
        EXPECT_TRUE(curve_matches(track.pitch_curve(note).value(), standard.pitch_pattern.pitch_offset_map));
    }
}

TEST(MpeMultiNoteArticulationsTest, GlissandoPattern) {
    const auto standard = make_segment(0, k_natural);
    const auto gliss = make_segment((k_notes[0].pitch - k_notes[1].pitch) / (max_pitch_level / ten_percent), k_natural);
    const ArticulationMeta gliss_meta(ArticulationType::DISCRETE_GLISSANDO, make_single_scope(gliss), 0, 2 * k_duration);
    const auto std_pattern = make_single_scope(standard);

    std::array<ArticulationMap, 4> applied;
    applied[0].emplace(ArticulationType::DISCRETE_GLISSANDO, ArticulationAppliedData(gliss_meta, 0, 5 * ten_percent));
    applied[1].emplace(ArticulationType::DISCRETE_GLISSANDO, ArticulationAppliedData(gliss_meta, 5 * ten_percent, hundred_percent));
    for (size_t i = 2; i < 4; ++i) {
        applied[i].emplace(ArticulationType::STANDARD,
                           ArticulationAppliedData(ArticulationMeta(ArticulationType::STANDARD, std_pattern, k_notes[i].ts, k_duration), 0,
                                                   hundred_percent));
    }

    const TrackEvents track = emit_sequence(applied);
    ASSERT_EQ(track.notes.size(), k_notes.size());
    for (size_t i = 0; i < k_notes.size(); ++i) {
        EXPECT_EQ(max_amplitude_level(track.expression_curve(track.notes[i]).value()), k_forte);
        const auto &expected_pitch = (i < 2 ? gliss : standard).pitch_pattern.pitch_offset_map;
        EXPECT_TRUE(curve_matches(track.pitch_curve(track.notes[i]).value(), expected_pitch));
    }
}

TEST(MpeMultiNoteArticulationsTest, CrescendoPattern) {
    constexpr int k_segments = 3;
    const dynamic_level_t dyn_diff = dynamic_level_from_type(DynamicType::FF) - k_forte;

    ArticulationPattern scope;
    for (int i = 0; i <= k_segments; ++i) {
        scope.emplace(25 * one_percent * i, make_segment(0, k_natural + i * dynamic_level_step / k_segments));
    }
    const ArticulationMeta meta(ArticulationType::CRESCENDO, loia::make_arc<const ArticulationPattern>(loia::move(scope)), 0,
                                4 * k_duration, 0, dyn_diff);

    std::array<ArticulationMap, 4> applied;
    for (int i = 0; i < 4; ++i) {
        applied[static_cast<size_t>(i)].emplace(ArticulationType::CRESCENDO,
                                                ArticulationAppliedData(meta, 25 * one_percent * i, 25 * one_percent * (i + 1)));
    }

    const TrackEvents track = emit_sequence(applied);
    ASSERT_EQ(track.notes.size(), k_notes.size());
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(max_amplitude_level(track.expression_curve(track.notes[static_cast<size_t>(i)]).value()),
                  k_forte + i * dyn_diff / k_segments);
    }
}
