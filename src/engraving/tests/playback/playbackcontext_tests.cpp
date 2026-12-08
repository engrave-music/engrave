/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

#include <initializer_list>
#include <memory>

#include <gtest/gtest.h>
#include <loia/math.h>
#include <loia/utility.h>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/staff.h"
#include "engraving/playback/playbackcontext.h"
#include "engraving/playback/utils/arrangementutils.h"
#include "utils/scorerw.h"

using namespace mu::engraving;
using namespace muse::mpe;
using namespace muse;

namespace {
const loia::String k_data_dir("playback/playbackcontext_data/");
constexpr int k_ticks_step = 480;
constexpr int k_measure_ticks = 1920;

struct LoadedContext {
    std::unique_ptr<MasterScore> score;
    PlaybackContext ctx;

    explicit LoadedContext(MasterScore *s) : score(s), ctx(s) {}

    TrackRange update_part(size_t part_idx = 0, bool clear_first = false) {
        const TrackRange range = score->parts()[part_idx]->track_range();
        const int last_tick = score->end_tick().ticks();
        if (clear_first) {
            ctx.clear(range.start_track, range.end_track, 0, last_tick);
        }
        EXPECT_TRUE(ctx.update(range.start_track, range.end_track, 0, last_tick).has_value());
        return range;
    }

    DynamicAutomationLayers dynamics(size_t part_idx = 0, bool clear_first = false) {
        const TrackRange range = update_part(part_idx, clear_first);
        return ctx.dynamic_level_layers(range.start_track, range.end_track);
    }

    timestamp_t ts(int tick) const { return timestamp_from_ticks(score.get(), tick); }
};

LoadedContext load_context(const char *rel_path, bool init_automation = false) {
    MasterScore *score = ScoreRW::read_score(k_data_dir + rel_path);
    EXPECT_TRUE(score);
    if (score && init_automation) {
        score->init_automation();
    }
    return LoadedContext(score);
}

void expect_levels_match(const DynamicAutomationLayers &actual_layers, const loia::FlatMap<timestamp_t, dynamic_level_t> &expected) {
    EXPECT_FALSE(actual_layers.empty());
    for (const auto &layer : actual_layers) {
        for (const auto &[timestamp, expected_level] : expected) {
            const dynamic_level_t actual_level = dynamic_level_from_normalized(evaluate_curve_at(*layer.second, timestamp));
            EXPECT_EQ(actual_level, expected_level) << "at timestamp " << timestamp;
        }
    }
}

void expect_dynamics(const LoadedContext &loaded, const DynamicAutomationLayers &actual_layers,
                     std::initializer_list<loia::Pair<int, mpe::DynamicType>> expected_by_tick) {
    loia::FlatMap<timestamp_t, dynamic_level_t> expected;
    for (const auto &[tick, type] : expected_by_tick) {
        expected.emplace(loaded.ts(tick), dynamic_level_from_type(type));
    }
    expect_levels_match(actual_layers, expected);
}

void expect_level_near(const LoadedContext &loaded, const DynamicAutomationLayers &actual_layers, int tick, mpe::DynamicType type) {
    const timestamp_t timestamp = loaded.ts(tick);
    const dynamic_level_t expected_level = dynamic_level_from_type(type);
    for (const auto &layer : actual_layers) {
        const dynamic_level_t actual_level = dynamic_level_from_normalized(evaluate_curve_at(*layer.second, timestamp));
        EXPECT_LE(loia::abs(actual_level - expected_level), 1) << "at timestamp " << timestamp;
    }
}

TextArticulationEvent make_text_art(const loia::String &text, layer_idx_t layer = 0, bool starts_at_pos = false) {
    TextArticulationEvent e;
    e.text = text;
    e.layer_idx = layer;
    if (starts_at_pos) {
        e.flags.set_flag(TextArticulationEvent::STARTS_AT_PLAYBACK_POSITION, true);
    }
    return e;
}

void expect_technique_range(const PlaybackContext &ctx, track_idx_t track, int start_tick, int end_tick, timestamp_t expected_ts,
                            PlayingTechniqueType expected_type, bool inclusive_end = false) {
    for (int tick = start_tick; inclusive_end ? tick <= end_tick : tick < end_tick; tick += k_ticks_step) {
        const auto actual = ctx.playing_technique(track, tick);
        EXPECT_EQ(actual.first, expected_ts);
        EXPECT_EQ(actual.second, expected_type);
    }
}
} // namespace

struct EngravingPlaybackContextTests : ::testing::Test {};

// Hairpins outside/inside repeats must not overlap (MuseScore#16167, MuseScore#23940).
TEST_F(EngravingPlaybackContextTests, Hairpins_Repeats) {
    auto loaded = load_context("dynamics/hairpins_and_repeats.mscx", /*init_automation*/ true);
    ASSERT_FALSE(loaded.score->parts().empty());
    const RepeatList &repeats = loaded.score->repeat_list();
    ASSERT_EQ(repeats.size(), 2u);

    const loia::Pair<timestamp_t, dynamic_level_t> expected_entries[] = {
        {loaded.ts(0), dynamic_level_from_type(mpe::DynamicType::P)},
        {loaded.ts(1920), dynamic_level_from_type(mpe::DynamicType::F)},
        {loaded.ts(3840 + 1920), dynamic_level_from_type(mpe::DynamicType::PPP)},
        {loaded.ts(3840 + 1920 + 1440), dynamic_level_from_type(mpe::DynamicType::P)},
    };
    loia::FlatMap<timestamp_t, dynamic_level_t> expected = loia::FlatMap<timestamp_t, dynamic_level_t>::from_span(expected_entries);
    for (const RepeatSegment *seg : repeats) {
        const int offset = seg->utick - seg->tick;
        expected.emplace(loaded.ts(1920 + offset), dynamic_level_from_type(mpe::DynamicType::F));
        expected.emplace(loaded.ts(1920 + 1440 + offset), dynamic_level_from_type(mpe::DynamicType::FFF));
    }

    expect_levels_match(loaded.dynamics(0), expected);
}

TEST_F(EngravingPlaybackContextTests, Dynamics_MeasureRepeats) {
    auto loaded = load_context("dynamics/dynamics_and_measure_repeats.mscx", /*init_automation*/ true);
    ASSERT_EQ(loaded.score->parts().size(), 2u);

    // 1st instrument repeats measures 2-3 into measures 4-5.
    expect_dynamics(loaded, loaded.dynamics(0),
                    {{0, mpe::DynamicType::NATURAL},
                     {1920, mpe::DynamicType::PPP},
                     {3360, mpe::DynamicType::P},
                     {4320, mpe::DynamicType::MF},
                     {5280, mpe::DynamicType::FFF},
                     {5760, mpe::DynamicType::PPP},
                     {7200, mpe::DynamicType::P},
                     {8160, mpe::DynamicType::MF},
                     {9120, mpe::DynamicType::FFF}});

    // Measure repeat on the 1st instrument must not affect the 2nd instrument.
    expect_dynamics(loaded, loaded.dynamics(1, /*clear_first*/ true), {{0, mpe::DynamicType::F}, {3840, mpe::DynamicType::FF}});
}

TEST_F(EngravingPlaybackContextTests, Dynamics_OnDifferentVoices) {
    auto loaded = load_context("dynamics/dynamics_on_voices.mscx", /*init_automation*/ true);
    ASSERT_FALSE(loaded.score->parts().empty());
    const TrackRange track_range = loaded.score->parts().front()->track_range();
    const DynamicAutomationLayers actual_layers = loaded.dynamics(0);

    loia::FlatMap<layer_idx_t, loia::FlatMap<timestamp_t, dynamic_level_t>> expected_layers;
    auto add_all = [&](mpe::DynamicType dyn, int tick) {
        for (track_idx_t t = track_range.start_track; t < track_range.end_track; ++t) {
            expected_layers[static_cast<layer_idx_t>(t)][loaded.ts(tick)] = dynamic_level_from_type(dyn);
        }
    };
    auto add_one = [&](mpe::DynamicType dyn, staff_idx_t staff, voice_idx_t voice, int tick) {
        expected_layers[static_cast<layer_idx_t>(staff2track(staff, voice))][loaded.ts(tick)] = dynamic_level_from_type(dyn);
    };

    add_all(mpe::DynamicType::PPP, 0);
    add_one(mpe::DynamicType::PP, 0, 1, 1920);
    add_one(mpe::DynamicType::MF, 0, 0, 3840);
    for (voice_idx_t v = 0; v < ::mu::engraving::voices; ++v) {
        // Staff 0 voice 0 already has its own mf at tick 3840, overriding the all-voices p.
        if (v != 0) {
            add_one(mpe::DynamicType::P, 0, v, 3840);
        }
        add_one(mpe::DynamicType::P, 1, v, 3840);
        add_one(mpe::DynamicType::F, 0, v, 5760);
    }
    add_all(mpe::DynamicType::FF, 7680);

    ASSERT_EQ(actual_layers.size(), expected_layers.size());
    for (const auto &[layer_idx, expected_levels] : expected_layers) {
        auto actual_it = actual_layers.find(layer_idx);
        ASSERT_TRUE(actual_it != actual_layers.end());
        for (const auto &[timestamp, expected_level] : expected_levels) {
            const dynamic_level_t actual_level = dynamic_level_from_normalized(evaluate_curve_at(*actual_it->second, timestamp));
            EXPECT_EQ(actual_level, expected_level) << "layer " << layer_idx << " at timestamp " << timestamp;
        }
    }
}

// Regression for MuseScore#23596.
TEST_F(EngravingPlaybackContextTests, Dynamics_Overlap) {
    auto loaded = load_context("dynamics/dynamics_overlap.mscx", /*init_automation*/ true);
    ASSERT_FALSE(loaded.score->parts().empty());
    const DynamicAutomationLayers layers = loaded.dynamics(0);

    expect_dynamics(loaded, layers, {{0, mpe::DynamicType::FF}, {1920, mpe::DynamicType::FF}});
    // The curve holds { inValue=pp, outValue=ff } at tick 1920, so the ramp approaches pp without reaching it.
    expect_level_near(loaded, layers, 1919, mpe::DynamicType::PP);
}

TEST_F(EngravingPlaybackContextTests, Dynamics_Niente) {
    auto loaded = load_context("dynamics/dynamics_niente.mscx", /*init_automation*/ true);
    ASSERT_FALSE(loaded.score->parts().empty());
    constexpr mpe::DynamicType n = mpe::DynamicType::PPPPPPPPP;

    expect_dynamics(loaded, loaded.dynamics(0),
                    {{0, mpe::DynamicType::F},
                     {1920, n},
                     {3840, mpe::DynamicType::F},
                     {3840 + 1920, n},
                     {7680, n},
                     {7680 + 1920, mpe::DynamicType::F},
                     {11520, n},
                     {11520 + 1920, mpe::DynamicType::F}});
}

TEST_F(EngravingPlaybackContextTests, Dynamics_HairpinWithCompound) {
    auto loaded = load_context("dynamics/dynamics_compound.mscx", /*init_automation*/ true);
    ASSERT_FALSE(loaded.score->parts().empty());
    const DynamicAutomationLayers layers = loaded.dynamics(0);
    constexpr int compound = 384;

    // Measures 4-5 end on fp/f contradicting the pp hairpin, so the next marking wins at the boundary.
    expect_dynamics(loaded, layers,
                    {{0 * k_measure_ticks, mpe::DynamicType::F},
                     {0 * k_measure_ticks + compound, mpe::DynamicType::P},
                     {1 * k_measure_ticks, mpe::DynamicType::F},
                     {1 * k_measure_ticks + compound, mpe::DynamicType::P},
                     {2 * k_measure_ticks, mpe::DynamicType::F},
                     {3 * k_measure_ticks, mpe::DynamicType::F},
                     {3 * k_measure_ticks + compound, mpe::DynamicType::P},
                     {4 * k_measure_ticks, mpe::DynamicType::F},
                     {4 * k_measure_ticks + compound, mpe::DynamicType::P},
                     {5 * k_measure_ticks, mpe::DynamicType::F},
                     {6 * k_measure_ticks, mpe::DynamicType::F},
                     {6 * k_measure_ticks + compound, mpe::DynamicType::P},
                     {7 * k_measure_ticks, mpe::DynamicType::PP}});
    expect_level_near(loaded, layers, 4 * k_measure_ticks - 1, mpe::DynamicType::PP);
    expect_level_near(loaded, layers, 5 * k_measure_ticks - 1, mpe::DynamicType::PP);
}

TEST_F(EngravingPlaybackContextTests, PlayTechniques) {
    auto loaded = load_context("play_techniques/play_tech_annotations.mscx");
    ASSERT_FALSE(loaded.score->parts().empty());
    const track_idx_t track_idx = loaded.score->parts().front()->track_range().start_track;
    const int max_tick = loaded.score->end_tick().ticks();

    expect_technique_range(loaded.ctx, track_idx, 0, max_tick, 0, PlayingTechniqueType::NATURAL, /*inclusive_end*/ true);

    loaded.update_part(0);

    const loia::Pair<int, PlayingTechniqueType> expected_type_entries[] = {
        {0, PlayingTechniqueType::PIZZICATO},
        {1440, PlayingTechniqueType::OPEN},
        {k_measure_ticks * 1, PlayingTechniqueType::MUTE},
        {k_measure_ticks * 2, PlayingTechniqueType::TREMOLO},
        {k_measure_ticks * 3, PlayingTechniqueType::DETACHE},
        {k_measure_ticks * 4, PlayingTechniqueType::MARTELE},
        {k_measure_ticks * 5, PlayingTechniqueType::COL_LEGNO},
        {k_measure_ticks * 6, PlayingTechniqueType::SUL_PONTICELLO},
        {k_measure_ticks * 7, PlayingTechniqueType::SUL_TASTO},
        {k_measure_ticks * 8, PlayingTechniqueType::VIBRATO},
        {k_measure_ticks * 9, PlayingTechniqueType::LEGATO},
        {k_measure_ticks * 10, PlayingTechniqueType::DISTORTION},
        {k_measure_ticks * 11, PlayingTechniqueType::OVERDRIVE},
        {k_measure_ticks * 12, PlayingTechniqueType::HARMONICS},
        {k_measure_ticks * 13, PlayingTechniqueType::JAZZ_TONE},
        {k_measure_ticks * 14, PlayingTechniqueType::HANDBELLS_SWING},
        {k_measure_ticks * 15, PlayingTechniqueType::HANDBELLS_SWING_UP},
        {k_measure_ticks * 16, PlayingTechniqueType::HANDBELLS_SWING_DOWN},
        {k_measure_ticks * 17, PlayingTechniqueType::HANDBELLS_ECHO1},
        {k_measure_ticks * 18, PlayingTechniqueType::HANDBELLS_ECHO2},
        {k_measure_ticks * 19, PlayingTechniqueType::HANDBELLS_R},
        {k_measure_ticks * 20, PlayingTechniqueType::HANDBELLS_LV},
        {k_measure_ticks * 21, PlayingTechniqueType::HANDBELLS_DAMP},
    };
    const auto expected_types = loia::FlatMap<int, PlayingTechniqueType>::from_span(expected_type_entries);

    for (int tick = 0; tick <= max_tick; tick += k_ticks_step) {
        auto it = muse::find_less_or_equal(expected_types, tick);
        const loia::Pair<timestamp_t, PlayingTechniqueType> expected =
            it == expected_types.end() ? loia::Pair<timestamp_t, PlayingTechniqueType>{0, PlayingTechniqueType::NATURAL} :
                                         loia::Pair<timestamp_t, PlayingTechniqueType>{loaded.ts(it->first), it->second};
        EXPECT_EQ(loaded.ctx.playing_technique(track_idx, tick), expected);
    }

    EXPECT_EQ(loaded.ctx.find_playing_technique_timestamp(track_idx, PlayingTechniqueType::HANDBELLS_DAMP, k_measure_ticks * 20),
              loaded.ts(k_measure_ticks * 21));

    loaded.ctx.clear(0, muse::nidx, 0, max_tick);
    expect_technique_range(loaded.ctx, track_idx, 0, max_tick, 0, PlayingTechniqueType::NATURAL, /*inclusive_end*/ true);
}

TEST_F(EngravingPlaybackContextTests, PlayTechniques_MeasureRepeats) {
    auto loaded = load_context("play_techniques/play_techniques_measure_repeats.mscx");
    ASSERT_FALSE(loaded.score->parts().empty());
    const TrackRange range = loaded.update_part(0);

    constexpr int repeat_offset = k_measure_ticks;
    const loia::Pair<int, PlayingTechniqueType> expected_entries[] = {
        {0, PlayingTechniqueType::NATURAL},
        {1920 + repeat_offset, PlayingTechniqueType::MUTE},
        {4320 + repeat_offset, PlayingTechniqueType::DISTORTION},
        {5760 + repeat_offset, PlayingTechniqueType::MUTE},
        {8160 + repeat_offset, PlayingTechniqueType::DISTORTION},
    };
    const auto expected = loia::FlatMap<int, PlayingTechniqueType>::from_span(expected_entries);
    for (const auto &[tick, type] : expected) {
        const auto actual = loaded.ctx.playing_technique(range.start_track, tick);
        EXPECT_EQ(actual.first, loaded.ts(tick));
        EXPECT_EQ(actual.second, type);
    }
}

TEST_F(EngravingPlaybackContextTests, SoundFlags_TextArticulations) {
    auto loaded = load_context("sound_flags/sound_flags.mscx");
    ASSERT_FALSE(loaded.score->parts().empty());
    const TrackRange range = loaded.update_part(0);
    const layer_idx_t staff1 = static_cast<layer_idx_t>(staff2track(1));

    const loia::Pair<timestamp_t, TextArticulationEventList> expected_entries[] = {
        {loaded.ts(1920), TextArticulationEventList::of(make_text_art("Sul Tasto", 0), make_text_art("Sul Tasto", staff1))},
        {loaded.ts(3840), TextArticulationEventList::of(make_text_art("bartok", 0), make_text_art("pizzicato", staff1))},
        {loaded.ts(7680), TextArticulationEventList::of(make_text_art("Espressivo", staff1))},
    };
    const auto expected = loia::FlatMap<timestamp_t, TextArticulationEventList>::from_span(expected_entries);
    EXPECT_EQ(loaded.ctx.text_articulations(range.start_track, range.end_track), expected);

    for (track_idx_t t = range.start_track; t < range.end_track; ++t) {
        const layer_idx_t layer = static_cast<layer_idx_t>(t);
        const bool first_staff = track2staff(t) == 0;
        EXPECT_TRUE(loaded.ctx.text_articulation(t, 0).text.empty());
        EXPECT_EQ(loaded.ctx.text_articulation(t, 2000), make_text_art("Sul Tasto", layer));
        EXPECT_EQ(loaded.ctx.text_articulation(t, 4500), make_text_art(first_staff ? "bartok" : "pizzicato", layer));
        EXPECT_EQ(loaded.ctx.text_articulation(t, 7680),
                  first_staff ? make_text_art("bartok", layer, false) : make_text_art("Espressivo", layer, true));
    }
}

TEST_F(EngravingPlaybackContextTests, SoundFlags_MeasureRepeats) {
    auto loaded = load_context("sound_flags/sound_flags_measure_repeats.mscx");
    ASSERT_FALSE(loaded.score->parts().empty());
    const TrackRange range = loaded.update_part(0);

    const loia::Pair<timestamp_t, TextArticulationEventList> expected_entries[] = {
        {loaded.ts(1920), TextArticulationEventList::of(make_text_art("Espressivo"))},
        {loaded.ts(3840), TextArticulationEventList::of(make_text_art("bartok"))},
        {loaded.ts(5760), TextArticulationEventList::of(make_text_art("Espressivo"))},
        {loaded.ts(7680), TextArticulationEventList::of(make_text_art("bartok"))},
    };
    const auto expected = loia::FlatMap<timestamp_t, TextArticulationEventList>::from_span(expected_entries);
    EXPECT_EQ(expected, loaded.ctx.text_articulations(range.start_track, range.end_track));
}

// Arco, Open, and "Ord." cancel active playing techniques (MuseScore#22403).
TEST_F(EngravingPlaybackContextTests, SoundFlags_CancelPlayingTechniques) {
    auto loaded = load_context("sound_flags/cancel_playing_technique.mscx");
    ASSERT_EQ(loaded.score->parts().size(), 2u);
    const int last_tick = loaded.score->last_measure()->tick().ticks();

    const TrackRange violin = loaded.update_part(0);
    expect_technique_range(loaded.ctx, violin.start_track, 0, 1920, 0, PlayingTechniqueType::PIZZICATO);
    expect_technique_range(loaded.ctx, violin.start_track, 1920, last_tick, loaded.ts(1920), PlayingTechniqueType::NATURAL);

    const loia::Pair<timestamp_t, TextArticulationEventList> expected_violin_entries[] = {
        {loaded.ts(1920), TextArticulationEventList::of(make_text_art(mpe::ordinary_playing_technique_code, 0))},
        {loaded.ts(3840), TextArticulationEventList::of(make_text_art("bartok", 0))},
        {loaded.ts(5760), TextArticulationEventList::of(make_text_art(mpe::ordinary_playing_technique_code, 0))},
    };
    const auto expected_violin = loia::FlatMap<timestamp_t, TextArticulationEventList>::from_span(expected_violin_entries);
    EXPECT_EQ(expected_violin, loaded.ctx.text_articulations(violin.start_track, violin.end_track));

    const TrackRange brass = loaded.update_part(1, /*clear_first*/ true);
    expect_technique_range(loaded.ctx, brass.start_track, 0, 1920, 0, PlayingTechniqueType::NATURAL);
    expect_technique_range(loaded.ctx, brass.start_track, 1920, last_tick, loaded.ts(1920), PlayingTechniqueType::OPEN);

    const layer_idx_t staff1 = static_cast<layer_idx_t>(staff2track(1));
    const loia::Pair<timestamp_t, TextArticulationEventList> expected_brass_entries[] = {
        {loaded.ts(0), TextArticulationEventList::of(make_text_art("mute", staff1))},
        {loaded.ts(1920), TextArticulationEventList::of(make_text_art(mpe::ordinary_playing_technique_code, staff1))},
    };
    const auto expected_brass = loia::FlatMap<timestamp_t, TextArticulationEventList>::from_span(expected_brass_entries);
    EXPECT_EQ(expected_brass, loaded.ctx.text_articulations(brass.start_track, brass.end_track));
}

TEST_F(EngravingPlaybackContextTests, Lyrics_Multiverses) {
    auto loaded = load_context("lyrics_multiverses.mscx");
    ASSERT_EQ(loaded.score->parts().size(), 1u);
    const TrackRange range = loaded.update_part(0);

    auto make_syllable = [](const loia::String &text, bool hyphened = false) {
        SyllableEvent e;
        e.text = text;
        e.flags.set_flag(SyllableEvent::HYPHENED_TO_NEXT, hyphened);
        return e;
    };
    const loia::Pair<timestamp_t, SyllableEventList> expected_entries[] = {
        {0, SyllableEventList::of(make_syllable("Wal", true))},    {250000, SyllableEventList::of(make_syllable("king"))},
        {500000, SyllableEventList::of(make_syllable("a", true))}, {750000, SyllableEventList::of(make_syllable("round"))},
        {1000000, SyllableEventList::of(make_syllable("in"))},     {1250000, SyllableEventList::of(make_syllable("the"))},
        {1500000, SyllableEventList::of(make_syllable("park"))},   {2000000, SyllableEventList::of(make_syllable("Should"))},
        {2500000, SyllableEventList::of(make_syllable("feel"))},   {3000000, SyllableEventList::of(make_syllable("like"))},
        {3500000, SyllableEventList::of(make_syllable("work"))},   {4000000, SyllableEventList::of(make_syllable("Hello"))},
        {4500000, SyllableEventList::of(make_syllable("world"))},  {6000000, SyllableEventList::of(make_syllable("Hello"))},
        {6500000, SyllableEventList::of(make_syllable("world"))},
    };
    const auto expected = loia::FlatMap<timestamp_t, SyllableEventList>::from_span(expected_entries);

    const auto actual = loaded.ctx.syllables(range.start_track, range.end_track);
    EXPECT_EQ(actual.size(), expected.size());
    for (const auto &[ts, actual_list] : actual) {
        auto it = expected.find(ts);
        ASSERT_TRUE(it != expected.end());
        ASSERT_EQ(it->second.size(), actual_list.size());
        for (size_t i = 0; i < it->second.size(); ++i) {
            EXPECT_EQ(actual_list[i].text, it->second[i].text);
            EXPECT_EQ(actual_list[i].layer_idx, it->second[i].layer_idx);
            EXPECT_EQ(actual_list[i].flags, it->second[i].flags);
        }
    }
}
