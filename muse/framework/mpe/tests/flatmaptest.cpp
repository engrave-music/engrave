// SPDX-License-Identifier: GPL-3.0-only

#include <cstddef>
#include <vector>

#include <gtest/gtest.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/utility.h>

#include "audio/engine/internal/synthesizers/fluidsynth/soundmapping.h"
#include "global/containers.h"
#include "types/enumset.h"

using namespace muse;
using namespace muse::mpe;
using namespace muse::audio::synth;

TEST(MpeFlatMapTest, SoundMappingProgramTablesAndLookups) {
    // Duplicate keys in initializer arrays keep the first entry, matching single-key insertion.
    const ProgramMapping::value_type flat_dup_entries[] = {
        {{SoundId::LUTE, {SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},
        {{SoundId::LUTE, {SoundSubCategory::PLUCKED}}, {midi::Program(99, 99)}},
    };
    const ProgramMapping flat_dup = ProgramMapping::from_span(flat_dup_entries);
    ASSERT_EQ(flat_dup.size(), 1u);
    EXPECT_EQ(flat_dup.at({SoundId::LUTE, {SoundSubCategory::PLUCKED}}), (midi::Programs{midi::Program(8, 25)}));

    // Unsorted subcategory lists normalize to sorted sets and compare lexicographically.
    const SoundMappingKey key_a{SoundId::BELL, {SoundSubCategory::PLATE, SoundSubCategory::METAL}};
    const SoundMappingKey key_b{SoundId::BELL, {SoundSubCategory::METAL, SoundSubCategory::PLATE, SoundSubCategory::METAL}};
    EXPECT_EQ(key_a, key_b);
    EXPECT_FALSE(key_a < key_b);
    EXPECT_FALSE(key_b < key_a);
    EXPECT_EQ(mapping_by_category(SoundCategory::PERCUSSIONS).at(key_b), (midi::Programs{midi::Program(0, 11)}));

    // find_programs strips PRIMARY and SECONDARY subcategories and falls back to Program(0, 0) when unmapped.
    EXPECT_EQ(find_programs(PlaybackSetupData(SoundId::SYNTHESIZER, SoundCategory::KEYBOARDS,
                                              {SoundSubCategory::ELECTRIC, SoundSubCategory::FX_RAIN, SoundSubCategory::PRIMARY})),
              (midi::Programs{midi::Program(0, 96)}));
    EXPECT_EQ(find_programs(PlaybackSetupData(SoundId::SYNTHESIZER, SoundCategory::KEYBOARDS,
                                              {SoundSubCategory::ELECTRIC, SoundSubCategory::FX_RAIN, SoundSubCategory::SECONDARY})),
              (midi::Programs{midi::Program(0, 96)}));
    EXPECT_EQ(find_programs(
                  PlaybackSetupData(SoundId::CELESTA, SoundCategory::KEYBOARDS, {SoundSubCategory::PRIMARY, SoundSubCategory::SECONDARY})),
              (midi::Programs{midi::Program(0, 8)}));
    EXPECT_EQ(find_programs(PlaybackSetupData(SoundId::VIOLIN, SoundCategory::STRINGS,
                                              {SoundSubCategory::ORCHESTRAL, SoundSubCategory::SECTION, SoundSubCategory::SECONDARY})),
              (midi::Programs{midi::Program(20, 48)}));
    EXPECT_EQ(find_programs(PlaybackSetupData(SoundId::UNDEFINED, SoundCategory::KEYBOARDS, {})), (midi::Programs{midi::Program(0, 0)}));
}

TEST(MpeFlatMapTest, ChannelMapSameProgramAndExhaustionReusePreserveOrder) {
    const PlaybackSetupData violin_sec(SoundId::VIOLIN, SoundCategory::STRINGS, {SoundSubCategory::ORCHESTRAL, SoundSubCategory::SECTION},
                                       true);
    auto resolve = [](ChannelMap &map, staff_layer_idx_t staff, voice_layer_idx_t voice, ArticulationType type) {
        NoteRecord note;
        note.staff_layer = staff;
        note.voice_layer = voice;
        const ArticulationRecord rec{0, 100, type};
        return map.resolve_channel_for_event(note, loia::Span<const ArticulationRecord>{&rec, 1});
    };

    // 1. 3-channel budget: init, same-layer same-program sharing (before & after), existing hit,
    // new-layer allocation to budget limit, exhaustion fallback storing actual_program, and cross-layer reuse.
    ChannelMap traced;
    std::vector<loia::Pair<midi::channel_t, midi::Program>> callbacks;
    traced.on_channel_added = [&](const midi::channel_t ch, const midi::Program &prog) { callbacks.emplace_back(ch, prog); };
    traced.init(violin_sec, loia::nullopt, 3);
    EXPECT_EQ(traced.channel_count(), 1u);

    struct Step {
        staff_layer_idx_t staff;
        voice_layer_idx_t voice;
        ArticulationType art;
        midi::channel_t expected_ch;
        midi::channel_t expected_count;
    };

    constexpr Step steps[] = {
        {0, 0, ArticulationType::PIZZICATO, 1, 2},      // allocates ch 1 for Program(20, 45)
        {0, 0, ArticulationType::PALM_MUTE, 1, 2},      // same-layer reuse (key < PIZZICATO)
        {0, 0, ArticulationType::SNAP_PIZZICATO, 1, 2}, // same-layer reuse (key > PIZZICATO)
        {0, 0, ArticulationType::PIZZICATO, 1, 2},      // cached hit
        {1, 0, ArticulationType::MUTE, 2, 3},           // allocates layer 4 STANDARD on ch 2, MUTE falls back to ch 2
        {1, 0, ArticulationType::PIZZICATO, 1, 3},      // exhausted: reuses ch 1 from layer 0 carrying Program(20, 45)
        {0, 0, ArticulationType::MUTE, 0, 3},           // layer 4 stored actual Program(20, 48), so layer 0 falls back to ch 0
        {2, 1, ArticulationType::TREMOLO64TH, 0, 3},    // layer 9 STANDARD reuses ch 0; TREMOLO64TH falls back to ch 0
        {1, 0, ArticulationType::TREMOLO8TH, 2, 3},     // layer 9 stored actual Program(20, 48), so layer 4 falls back to ch 2
        {0, 0, ArticulationType::STANDARD, 0, 3},       // cached standard hit
    };
    for (std::size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); ++i) {
        EXPECT_EQ(resolve(traced, steps[i].staff, steps[i].voice, steps[i].art), steps[i].expected_ch) << "step " << i;
        EXPECT_EQ(traced.channel_count(), steps[i].expected_count) << "step " << i;
    }

    const std::vector<loia::Pair<midi::channel_t, midi::Program>> expected_callbacks = {
        {0, midi::Program(20, 48)},
        {1, midi::Program(20, 45)},
        {2, midi::Program(20, 48)},
    };
    EXPECT_EQ(callbacks, expected_callbacks);
    // Exhausted MUTE on layer 4 stores its actual fallback program (20, 48), while PIZZICATO reuses ch 1's (20, 45).
    EXPECT_EQ(traced.data().at(4).at(ArticulationType::MUTE).second, midi::Program(20, 48));
    EXPECT_EQ(traced.data().at(4).at(ArticulationType::PIZZICATO).second, midi::Program(20, 45));

    // 2. 16-channel budget: front-insertion same-program sharing across tremolo and pizzicato families.
    ChannelMap channels;
    channels.init(violin_sec, loia::nullopt, 16);
    ASSERT_LT(ArticulationType::PALM_MUTE, ArticulationType::PIZZICATO);
    ASSERT_LT(ArticulationType::TREMOLO8TH, ArticulationType::TREMOLO64TH);

    const midi::channel_t ch_trem64 = resolve(channels, 0, 0, ArticulationType::TREMOLO64TH);
    const midi::channel_t ch_pizz = resolve(channels, 0, 0, ArticulationType::PIZZICATO);
    const midi::channel_t ch_mute = resolve(channels, 0, 0, ArticulationType::MUTE);
    EXPECT_EQ(ch_trem64, 1u);
    EXPECT_EQ(ch_pizz, 2u);
    EXPECT_EQ(ch_mute, 3u);
    EXPECT_EQ(resolve(channels, 0, 0, ArticulationType::PALM_MUTE), ch_pizz);
    EXPECT_EQ(resolve(channels, 0, 0, ArticulationType::SNAP_PIZZICATO), ch_pizz);
    EXPECT_EQ(resolve(channels, 0, 0, ArticulationType::TREMOLO8TH), ch_trem64);
    EXPECT_EQ(resolve(channels, 0, 0, ArticulationType::TREMOLO16TH), ch_trem64);
    EXPECT_EQ(resolve(channels, 0, 0, ArticulationType::TREMOLO32ND), ch_trem64);
    EXPECT_EQ(channels.channel_count(), 4u);
}

TEST(MpeFlatMapTest, EnumSetMembershipAndOrder) {
    enum class E { A, B, C, LAST };
    EnumSet<E, 3> set{E::C, E::A, E::C};
    EXPECT_EQ(set.size(), 2);
    EXPECT_TRUE(contains(set, E::A));
    EXPECT_FALSE(set.contains(E::B));
    auto it = set.begin();
    EXPECT_EQ(*it++, E::A);
    EXPECT_EQ(*it++, E::C);
    EXPECT_EQ(it, set.end());
}

TEST(MpeFlatMapTest, EnumSetBoundsChecked) {
    enum class E : int { UNDEF = -1, A = 0, B = 1, C = 2 };
    EnumSet<E, 3> set;
    set.insert(E::UNDEF);
    EXPECT_TRUE(set.contains(E::UNDEF));
    set.erase(E::UNDEF);
    EXPECT_FALSE(set.contains(E::UNDEF));

    const auto below = static_cast<E>(-2);
    const auto above = static_cast<E>(3);
    EXPECT_FALSE(set.contains(below));
    EXPECT_FALSE(set.contains(above));
    EXPECT_THROW(set.insert(below), std::out_of_range);
    EXPECT_THROW(set.erase(below), std::out_of_range);
    EXPECT_THROW(set.insert(above), std::out_of_range);
    EXPECT_THROW(set.erase(above), std::out_of_range);
}

TEST(MpeFlatMapTest, ProfileReplacementKeepsExistingAppliedPattern) {
    ArticulationsProfile profile;
    const auto make_pattern = [](duration_percentage_t factor) {
        ArticulationPatternSegment segment;
        segment.arrangement_pattern.duration_factor_value = factor;
        ArticulationPattern pattern;
        pattern.emplace(0, loia::move(segment));
        return pattern;
    };
    profile.set_pattern(ArticulationType::STANDARD, make_pattern(7500));
    ArticulationsProfile equal_profile;
    equal_profile.set_pattern(ArticulationType::STANDARD, make_pattern(7500));
    EXPECT_EQ(profile, equal_profile);
    EXPECT_TRUE(profile.pattern(ArticulationType::STACCATO).empty());

    const ArticulationAppliedData applied(
        ArticulationMeta(ArticulationType::STACCATO, profile.pattern_ptr(ArticulationType::STACCATO, ArticulationType::STANDARD), 0, 1000),
        0, hundred_percent);
    profile.set_pattern(ArticulationType::STANDARD, make_pattern(5000));
    EXPECT_NE(profile, equal_profile);
    EXPECT_EQ(applied.applied_pattern_segment().arrangement_pattern.duration_factor_value, 7500);
    EXPECT_EQ(profile.pattern(ArticulationType::STANDARD).begin()->second.arrangement_pattern.duration_factor_value, 5000);
}
