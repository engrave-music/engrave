// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2021 MuseScore Limited and others

#include <gtest/gtest.h>
#include <loia/arc.h>
#include <loia/utility.h>

#include "mpe/events.h"
#include "mpe/tests/utils/articulationutils.h"

using namespace muse::mpe;
using namespace muse::mpe::tests;

namespace {
constexpr duration_t k_duration = 500;
const dynamic_level_t k_natural = dynamic_level_from_type(DynamicType::NATURAL);

ArticulationPatternSegment make_segment(duration_percentage_t duration_factor, duration_percentage_t ts_offset, pitch_level_t pitch_diff,
                                        dynamic_level_t expr_dyn) {
    return {create_arrangement_pattern(duration_factor, ts_offset), create_simple_pitch_pattern(pitch_diff),
            create_simple_expression_pattern(expr_dyn)};
}

void add_articulation(ArticulationMap &map, ArticulationType type, const ArticulationPatternSegment &seg, timestamp_t ts) {
    ArticulationPattern scope;
    scope.emplace(0, seg);
    ArticulationMeta meta(type, loia::make_arc<const ArticulationPattern>(loia::move(scope)), ts, k_duration);
    map.emplace(type, ArticulationAppliedData(loia::move(meta), 0, hundred_percent));
}

TrackEvents emit_single(timestamp_t ts, dynamic_level_t nominal_dyn, ArticulationMap &applied) {
    applied.pre_calculate_average_data();
    TrackEvents track;
    FreezeProgress progress;
    emit_note(track, ts, {ts, k_duration, 0, 0, pitch_level(PitchClass::A, 4), nominal_dyn, 0}, applied, {}, progress);
    return track;
}
} // namespace

TEST(MpeSingleNoteArticulationsTest, SingleArticulationPatterns) {
    const auto run = [](ArticulationType type, const ArticulationPatternSegment &seg, timestamp_t ts = 0,
                        dynamic_level_t nominal_dyn = k_natural) {
        ArticulationMap applied;
        add_articulation(applied, type, seg, ts);
        return emit_single(ts, nominal_dyn, applied);
    };

    // Standard: default expression curve, zero pitch offset.
    const auto std_seg = make_segment(hundred_percent, 0, 0, k_natural);
    const TrackEvents std_track = run(ArticulationType::STANDARD, std_seg);
    ASSERT_EQ(std_track.notes.size(), 1u);
    EXPECT_TRUE(curve_matches(std_track.expression_curve(std_track.notes.front()).value(), std_seg.expression_pattern.dynamic_offset_map));
    for (const CurvePoint &point : std_track.pitch_curve(std_track.notes.front()).value()) {
        EXPECT_EQ(point.value, 0);
    }

    // Staccato: nominal duration preserved, actual duration halved.
    const TrackEvents stacc = run(ArticulationType::STACCATO, make_segment(5 * ten_percent, 0, 0, k_natural));
    ASSERT_EQ(stacc.notes.size(), 1u);
    EXPECT_EQ(stacc.notes.front().nominal_duration, k_duration);
    EXPECT_EQ(stacc.notes.front().actual_duration, k_duration * 0.5);

    // Accent from NATURAL -> MF, and from MF -> F.
    struct AccentCase {
        dynamic_level_t nominal;
        dynamic_level_t pattern_dyn;
        dynamic_level_t expected_max;
    };

    const AccentCase accent_cases[] = {
        {k_natural, dynamic_level_from_type(DynamicType::MF), dynamic_level_from_type(DynamicType::MF)},
        {dynamic_level_from_type(DynamicType::MF), k_natural + dynamic_level_step, dynamic_level_from_type(DynamicType::F)},
    };
    for (const AccentCase &c : accent_cases) {
        const TrackEvents acc = run(ArticulationType::ACCENT, make_segment(hundred_percent, 0, 0, c.pattern_dyn), 0, c.nominal);
        ASSERT_EQ(acc.notes.size(), 1u);
        EXPECT_EQ(acc.notes.front().nominal_duration, k_duration);
        EXPECT_EQ(acc.notes.front().nominal_dynamic_level, c.nominal);
        EXPECT_EQ(max_amplitude_level(acc.expression_curve(acc.notes.front()).value()), c.expected_max);
    }

    // Quick fall: decreasing linear pitch curve matches pattern.
    const auto fall_seg = make_segment(hundred_percent, 0, -pitch_level_step / (max_pitch_level / ten_percent), k_natural);
    const TrackEvents fall = run(ArticulationType::QUICK_FALL, fall_seg);
    ASSERT_EQ(fall.notes.size(), 1u);
    EXPECT_TRUE(curve_matches(fall.pitch_curve(fall.notes.front()).value(), fall_seg.pitch_pattern.pitch_offset_map));

    // Scoop: pitch curve matches and actual timestamp shifts earlier by timestamp_offset.
    const auto ts_offset = static_cast<duration_percentage_t>(-2.5 * ten_percent);
    const auto scoop_seg = make_segment(hundred_percent, ts_offset, ArticulationMap::expected_size, k_natural);
    const TrackEvents scoop = run(ArticulationType::SCOOP, scoop_seg, 1000);
    ASSERT_EQ(scoop.notes.size(), 1u);
    EXPECT_TRUE(curve_matches(scoop.pitch_curve(scoop.notes.front()).value(), scoop_seg.pitch_pattern.pitch_offset_map));
    EXPECT_EQ(scoop.notes.front().actual_timestamp, 1000 + k_duration * percentage_to_factor(ts_offset));
}

TEST(MpeSingleNoteArticulationsTest, PocoTenuto) {
    ArticulationMap applied;
    add_articulation(applied, ArticulationType::STACCATO, make_segment(5 * ten_percent, 0, 0, k_natural), 0);
    add_articulation(applied, ArticulationType::TENUTO, make_segment(hundred_percent, 0, 0, k_natural), 0);
    const TrackEvents track = emit_single(0, k_natural, applied);
    ASSERT_EQ(track.notes.size(), 1u);
    EXPECT_EQ(track.notes.front().nominal_duration, k_duration);
    EXPECT_EQ(track.notes.front().actual_duration, k_duration * 0.75);
}
