// SPDX-License-Identifier: GPL-3.0-only
#include <array>
#include <memory>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>
#include <loia/arc.h>
#include <loia/hash_map.h>
#include <loia/limits.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/utility.h>

#include "audio/engine/internal/synthesizers/fluidsynth/fluidsequencer.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/segment.h"
#include "engraving/playback/flatplaybackscore.h"
#include "engraving/playback/playbackeventsrenderer.h"
#include "engraving/playback/playbackwalk.h"
#include "global/types/text_ops.h"
#include "utils/scorerw.h"

using namespace mu::engraving;
using namespace muse;
using namespace muse::mpe;

namespace {
constexpr duration_t quarter_at_120 = 500000;

ArticulationAppliedData applied(const ArticulationType type, const timestamp_t timestamp, const duration_t duration) {
    return ArticulationAppliedData(ArticulationMeta(type, {}, timestamp, duration), 0, hundred_percent);
}

void emit_fixture_note(TrackEvents &track, const timestamp_t at, const pitch_level_t pitch, const bool with_override,
                       FreezeProgress &progress) {
    ArticulationPatternSegment staccato;
    staccato.arrangement_pattern = ArrangementPattern(8000, 1);
    staccato.expression_pattern = ExpressionPattern(ArticulationMap::expected_size, ten_percent, 7000);
    staccato.expression_pattern.dynamic_offset_map.at(hundred_percent) = 6500;
    ArticulationPatternSegment tenuto;
    tenuto.arrangement_pattern = ArrangementPattern(hundred_percent, 0);

    auto make_single_pattern = [](ArticulationPatternSegment seg) {
        ArticulationPattern pattern;
        pattern.emplace(0, loia::move(seg));
        return loia::make_arc<const ArticulationPattern>(loia::move(pattern));
    };

    ArticulationMap articulations;
    // Insert out of order so the test exercises the ascending articulation order stored on the note.
    articulations.emplace(
        ArticulationType::TENUTO,
        ArticulationAppliedData({ArticulationType::TENUTO, make_single_pattern(loia::move(tenuto)), at, 400000}, 0, hundred_percent));
    articulations.emplace(ArticulationType::STACCATO,
                          ArticulationAppliedData({ArticulationType::STACCATO, make_single_pattern(loia::move(staccato)), at + 1, 300000},
                                                  0, hundred_percent));
    articulations.pre_calculate_average_data();
    constexpr CurvePoint curve[]{{0, 0}, {5000, -1200}};
    emit_note(track, at,
              {at, 500000, 2, 3, pitch, dynamic_level_from_type(mpe::DynamicType::NATURAL), 2.125, false, with_override ? 0.375f : 0.f},
              articulations, curve, progress);
}

TextArticulationEvent make_text(const char *text, const layer_idx_t layer) {
    TextArticulationEvent event;
    event.text = loia::String(text);
    event.layer_idx = layer;
    event.flags.set_flag(TextArticulationEvent::STARTS_AT_PLAYBACK_POSITION);
    return event;
}

SoundPresetChangeEvent make_preset(const char *code, const layer_idx_t layer) {
    SoundPresetChangeEvent event;
    event.code = loia::String(code);
    event.layer_idx = layer;
    return event;
}

SyllableEvent make_syllable(const char *text, const layer_idx_t layer) {
    SyllableEvent event;
    event.text = loia::String(text);
    event.layer_idx = layer;
    event.flags.set_flag(SyllableEvent::HYPHENED_TO_NEXT);
    return event;
}

DynamicAutomationLayers make_dynamics() {
    DynamicAutomationMap curve;
    mpe::AutomationPoint first;
    first.out_value = 0.25;
    curve.emplace(0, first);
    mpe::AutomationPoint second;
    second.in_value = mpe::AutomationPoint::ExplicitArrival{0.75, mpe::AutomationPoint::Ease{0.25, 0.625}};
    second.out_value = 0.5;
    curve.emplace(1000000, second);

    DynamicAutomationLayers layers;
    const auto shared_curve = loia::make_arc<const DynamicAutomationMap>(loia::move(curve));
    layers.emplace(4, shared_curve);
    layers.emplace(1, shared_curve);
    return layers;
}

struct FlatFixture {
    FreezeProgress progress;
    PlaybackScore flat;
    InstrumentTrackId id{ID(7), loia::String("violin")};

    template <class Event>
    void emit_context(const timestamp_t key, const std::vector<Event> &events) {
        freeze_cold_events(flat.track(id), key, loia::Span{events}, progress);
    }

    void build() {
        auto &track = flat.track(id);
        track.setup =
            PlaybackSetupData(loia::String("violin"), SoundCategory::STRINGS, loia::Vec<loia::String>::of(loia::String("orchestral")));
        track.setup.score_id = "score-1";
        freeze_dynamics(track, make_dynamics(), progress);

        // Context events first, as apply_context inserts them before the walk.
        emit_context(0, std::vector<SoundPresetChangeEvent>{make_preset("Engrave.Preset.Δ", 3)});
        emit_context(0, std::vector<TextArticulationEvent>{make_text("mute", 3)});
        emit_context(0, std::vector<SyllableEvent>{make_syllable("la", 3)});
        emit_context(250000, std::vector<SoundPresetChangeEvent>{});

        emit_fixture_note(track, 0, 6500, false, progress);
        emit_fixture_note(track, 0, 6900, true, progress);
        emit_empty_group(track, 125000, progress);
        emit_fixture_note(track, 500000, 6600, false, progress);
        emit_fixture_note(track, 0, 7300, false, progress);
    }
};

std::unique_ptr<MasterScore> read_model_fixture(const loia::String &file) {
    std::unique_ptr<MasterScore> score(ScoreRW::read_score(loia::String("playback/playbackmodel_data/") + file));
    if (score) score->init_automation();
    return score;
}

const TrackEvents *first_part_track(const PlaybackScore &playback, const MasterScore &score) {
    const Part *part = score.parts().front();
    return playback.find({part->id(), part->instrument_id()});
}

const std::vector<loia::Pair<loia::String, bool>> &builder_fixtures() {
    static const std::vector<loia::Pair<loia::String, bool>> fixtures{
        {"playback/playbackmodel_data/dynamics/dynamics.mscx", false},
        {"playback/playbackmodel_data/spanners/spanners.mscx", false},
        {"playback/playbackmodel_data/repeat_and_tremolo/repeat_and_tremolo.mscx", false},
        {"playback/playbackmodel_data/multi_measure_repeat/multi_measure_repeat.mscx", false},
        {"playback/playbackmodel_data/playback_setup_instruments/playback_setup_instruments.mscx", false},
        {"playback/playbackmodel_data/metronome_6_4_with_repeat/metronome_6_4_with_repeat.mscx", true},
        {"playback/playbackcontext_data/sound_flags/sound_flags.mscx", false},
        {"playback/playbackcontext_data/lyrics_multiverses.mscx", false},
        {"playback/playbackcontext_data/dynamics/hairpins_and_repeats.mscx", false},
    };
    return fixtures;
}
} // namespace

TEST(FlatPlaybackStoreTests, FreezeDynamicsPreservesAutomationArrivalAndClearsOldLayers) {
    TrackEvents track;
    FreezeProgress progress;
    freeze_dynamics(track, make_dynamics(), progress);
    ASSERT_EQ(track.dynamic_layers.size(), 2u);
    const auto points = track.layer_points(track.dynamic_layers.back()).value();
    ASSERT_EQ(points.size(), 2u);
    EXPECT_EQ(points[1].at, 1000000);
    const auto *arrival = loia::get_if<mpe::AutomationPoint::ExplicitArrival>(&points[1].point.in_value);
    ASSERT_NE(arrival, nullptr);
    EXPECT_EQ(arrival->value.raw(), 0.75);
    EXPECT_EQ(arrival->ease.t.raw(), 0.25);
    EXPECT_EQ(arrival->ease.value.raw(), 0.625);
    EXPECT_EQ(points[1].point.out_value.raw(), 0.5);

    freeze_dynamics(track, {}, progress);
    EXPECT_TRUE(track.dynamic_layers.empty());
    EXPECT_TRUE(track.dynamic_points.empty());
}

TEST(FlatPlaybackStoreTests, EmissionPreservesOrderAndFields) {
    FlatFixture fixture;
    fixture.build();
    const TrackEvents &track = fixture.flat.tracks.front().second;

    ASSERT_EQ(track.notes.size(), 4u);
    ASSERT_EQ(track.cold.size(), 3u);
    ASSERT_EQ(track.empty_groups.size(), 2u);

    // One emission ordinal across cold events, empty groups and notes.
    EXPECT_EQ(track.cold[0].seq, 0u);
    EXPECT_EQ(track.cold[2].seq, 2u);
    EXPECT_EQ(track.empty_groups[0].group_timestamp, 250000);
    EXPECT_EQ(track.empty_groups[0].seq, 3u);
    EXPECT_EQ(track.notes[0].seq, 4u);
    EXPECT_EQ(track.empty_groups[1].group_timestamp, 125000);
    EXPECT_EQ(track.notes[3].group_timestamp, 0);
    EXPECT_EQ(track.notes[3].seq, 8u);

    const NoteRecord &note = track.notes[1];
    EXPECT_EQ(note.nominal_timestamp, 0);
    EXPECT_EQ(note.actual_timestamp, 50);
    EXPECT_EQ(note.nominal_duration, 500000);
    EXPECT_EQ(note.actual_duration, 450000);
    EXPECT_EQ(note.bps, 2.125);
    EXPECT_EQ(note.nominal_pitch_level, 6900);
    EXPECT_EQ(note.staff_layer, 3u);
    EXPECT_EQ(note.voice_layer, 2u);
    ASSERT_TRUE(note.velocity_override.has_value());
    EXPECT_EQ(*note.velocity_override, 0.375f);
    EXPECT_FALSE(track.notes[0].velocity_override.has_value());

    const auto articulations = track.note_articulations(note).value();
    ASSERT_EQ(articulations.size(), 2u);
    EXPECT_EQ(articulations[0].type, ArticulationType::STACCATO);
    EXPECT_EQ(articulations[0].timestamp, 1);
    EXPECT_EQ(articulations[0].overall_duration, 300000);
    EXPECT_EQ(articulations[1].type, ArticulationType::TENUTO);

    const auto pitch = track.pitch_curve(note).value();
    ASSERT_EQ(pitch.size(), 2u);
    EXPECT_EQ(pitch[1].at, 5000);
    EXPECT_EQ(pitch[1].value, -1200);
    const auto expression = track.expression_curve(note).value();
    ASSERT_EQ(expression.size(), 11u);
    EXPECT_EQ(expression.front().value, 7000);
    EXPECT_EQ(expression.back().at, hundred_percent);
    EXPECT_EQ(expression.back().value, 6500);

    const auto &preset = loia::get<SoundPresetChangeEvent>(track.cold[0].event);
    EXPECT_EQ(preset.code, loia::String("Engrave.Preset.Δ"));
    EXPECT_EQ(preset.layer_idx, 3u);
    EXPECT_TRUE(loia::holds_alternative<SyllableEvent>(track.cold[2].event));

    ASSERT_EQ(track.dynamic_layers.size(), 2u);
    EXPECT_EQ(track.dynamic_layers[0].layer, 1u);
    EXPECT_EQ(track.layer_points(track.dynamic_layers[1]).value().size(), 2u);
    EXPECT_EQ(track.setup.id, loia::String("violin"));

    // Dynamics are assigned, not appended.
    freeze_dynamics(fixture.flat.track(fixture.id), make_dynamics(), fixture.progress);
    EXPECT_EQ(track.dynamic_points.size(), 4u);
}

TEST(FlatPlaybackStoreTests, EmissionRejectsMismatchedArticulationKey) {
    TrackEvents track;
    FreezeProgress progress;
    ArticulationMap articulations;
    articulations.emplace(ArticulationType::ACCENT, applied(ArticulationType::MARCATO, 0, 1));
    EXPECT_DEATH(emit_note(track, 0, {}, articulations, {}, progress), "");
    EXPECT_TRUE(track.notes.empty());

    const std::array<CurvePoint, 2> unordered{{{5000, 100}, {5000, 200}}};
    EXPECT_DEATH(emit_note(track, 0, {}, {}, unordered, progress), "");
    EXPECT_TRUE(track.notes.empty());

    // Passing a custom pitch curve that aliases track.curve_points survives forced buffer growth.
    const std::array<CurvePoint, 2> seed{{{0, 0}, {5000, 750}}};
    emit_note(track, 0, {0, 1000, 0, 0, 6000, 5000, 2.0}, {}, seed, progress);
    for (int i = 0; i < 8; ++i) {
        emit_note(track, i + 1, {0, 1000, 0, 0, 6000, 5000, 2.0}, {}, track.pitch_curve(track.notes[0]).value(), progress);
    }
    const auto copied = track.pitch_curve(track.notes.back()).value();
    ASSERT_EQ(copied.size(), 2u);
    EXPECT_EQ(copied[0].at, 0);
    EXPECT_EQ(copied[0].value, 0);
    EXPECT_EQ(copied[1].at, 5000);
    EXPECT_EQ(copied[1].value, 750);

    // Scaled pitch curves clamp extreme profile offsets to int32 bounds, and infinite_duration stays untouched.
    ArticulationPatternSegment extreme_segment;
    extreme_segment.arrangement_pattern.duration_factor_value = hundred_percent;
    extreme_segment.arrangement_pattern.timestamp_offset_value = 500;
    extreme_segment.pitch_pattern.pitch_offset_map.emplace(0, loia::max_value<pitch_level_t>());
    extreme_segment.pitch_pattern.pitch_offset_map.emplace(hundred_percent, loia::min_value<pitch_level_t>());
    ArticulationPattern extreme_pat;
    extreme_pat.emplace(0, extreme_segment);
    auto extreme_pattern = loia::make_arc<const ArticulationPattern>(loia::move(extreme_pat));
    ArticulationMap scaled_arts;
    ArticulationMeta meta(ArticulationType::CONTINUOUS_GLISSANDO, extreme_pattern, 0, 1000, 4 * pitch_level_step, 0);
    scaled_arts.emplace(ArticulationType::CONTINUOUS_GLISSANDO, ArticulationAppliedData(loia::move(meta), 0, hundred_percent));
    scaled_arts.pre_calculate_average_data();

    const NoteTiming inf_timing = compute_note_timing({-10, infinite_duration, 0, 0, 6000, 5000, 2.0, true, 0.f}, scaled_arts);
    EXPECT_EQ(inf_timing.actual_timestamp, 0);
    EXPECT_EQ(inf_timing.actual_duration, infinite_duration);

    TrackEvents scaled_track;
    emit_note(scaled_track, 0, {0, 1000, 0, 0, 6000, 5000, 2.0}, scaled_arts, {}, progress);
    const auto clamped_pitch = scaled_track.pitch_curve(scaled_track.notes[0]).value();
    ASSERT_EQ(clamped_pitch.size(), 2u);
    EXPECT_EQ(clamped_pitch[0].value, loia::max_value<pitch_level_t>());
    EXPECT_EQ(clamped_pitch[1].value, loia::min_value<pitch_level_t>());
}

TEST(FlatPlaybackStoreTests, CurvePointsRetainSignedValuesAndAmplitude) {
    static_assert(std::is_same_v<decltype(CurvePoint::value), std::int32_t>);
    static_assert(std::is_same_v<decltype(CurvePoint::at), duration_percentage_t>);

    constexpr auto min = loia::min_value<std::int32_t>();
    constexpr auto max = loia::max_value<std::int32_t>();
    const std::vector<std::vector<CurvePoint>> cases{{{0, 0}, {500, 500}, {1000, -340}}, {{0, max}, {500, -5}}, {{0, 7}, {500, min}}};
    constexpr CurvePoint peaks[]{{500, 500}, {0, max}, {500, min}};

    for (std::size_t i = 0; i < cases.size(); ++i) {
        ArticulationPatternSegment segment;
        segment.arrangement_pattern.duration_factor_value = hundred_percent;
        for (const auto &[at, value] : cases[i]) {
            segment.expression_pattern.dynamic_offset_map.emplace(at, value);
        }
        ArticulationPattern pat;
        pat.emplace(0, segment);
        auto pattern = loia::make_arc<const ArticulationPattern>(loia::move(pat));
        ArticulationMap articulations;
        articulations.emplace(ArticulationType::STANDARD,
                              ArticulationAppliedData({ArticulationType::STANDARD, pattern, 0, 1000}, 0, hundred_percent));
        articulations.pre_calculate_average_data();

        TrackEvents track;
        FreezeProgress progress;
        emit_note(track, 0, {0, 1000, 0, 0, 6500, dynamic_level_from_type(mpe::DynamicType::NATURAL)}, articulations, cases[i], progress);
        ASSERT_EQ(track.notes.size(), 1u);
        const auto pitch = track.pitch_curve(track.notes.front()).value();
        const auto expression = track.expression_curve(track.notes.front()).value();
        ASSERT_EQ(pitch.size(), cases[i].size());
        ASSERT_EQ(expression.size(), cases[i].size());
        for (std::size_t j = 0; j < cases[i].size(); ++j) {
            EXPECT_EQ(pitch[j].at, cases[i][j].at);
            EXPECT_EQ(pitch[j].value, cases[i][j].value);
            EXPECT_EQ(expression[j].at, cases[i][j].at);
            EXPECT_EQ(expression[j].value, cases[i][j].value);
        }
        EXPECT_EQ(max_amplitude_level(pitch), peaks[i].value);
        EXPECT_EQ(amplitude_value_point(expression), (loia::Pair{peaks[i].at, peaks[i].value}));
        if (i == 0) {
            EXPECT_FLOAT_EQ(velocity_fraction(expression), 0.5f);
        }
    }
}

// Freeze loops poll every FreezeProgress::k_stride records, including across calls.
TEST(FlatPlaybackStoreTests, FreezeLoopsPollWithinTheStride) {
    constexpr std::uint32_t stride = FreezeProgress::k_stride;

    {
        std::vector<TextArticulationEvent> texts(stride * 2 + 10, make_text("t", 1));
        TrackEvents track;
        auto cancel = [] { return true; };
        FreezeProgress progress{.checkpoint = cancel};
        freeze_cold_events(track, 0, loia::Span{texts}, progress);
        EXPECT_TRUE(progress.cancelled);
        EXPECT_EQ(track.cold.size(), stride);
    }
    {
        TrackEvents track;
        std::uint32_t polls = 0;
        auto bump = [&polls] {
            ++polls;
            return false;
        };
        FreezeProgress progress{.checkpoint = bump};
        for (std::uint32_t i = 0; i < stride + 1; ++i) emit_fixture_note(track, 0, 6500, false, progress);
        EXPECT_EQ(polls, 16u);
        EXPECT_EQ(progress.pending, 16u);
    }
    {
        DynamicAutomationMap curve;
        for (std::uint32_t i = 0; i < stride + 1; ++i) curve.emplace(i, mpe::AutomationPoint{});
        DynamicAutomationLayers layers;
        layers.emplace(0, loia::make_arc<const DynamicAutomationMap>(loia::move(curve)));
        TrackEvents track;
        auto cancel = [] { return true; };
        FreezeProgress progress{.checkpoint = cancel};
        freeze_dynamics(track, layers, progress);
        EXPECT_TRUE(progress.cancelled);
        EXPECT_EQ(track.dynamic_points.size(), stride);
    }
    {
        TrackEvents track;
        std::uint32_t polls = 0;
        auto bump = [&polls] {
            ++polls;
            return false;
        };
        FreezeProgress progress{.checkpoint = bump};
        const std::vector<SyllableEvent> one{make_syllable("a", 0)};
        for (std::uint32_t i = 0; i < stride * 3; ++i) freeze_cold_events(track, i, loia::Span{one}, progress);
        EXPECT_EQ(polls, 3u);
    }
}

TEST(FlatPlaybackStoreTests, RecordSpansAreChecked) {
    FlatFixture fixture;
    fixture.build();
    TrackEvents &track = fixture.flat.track(fixture.id);
    NoteRecord note = track.notes[0];
    note.pitch_curve.count = static_cast<std::uint32_t>(track.curve_points.size()) + 1;
    EXPECT_FALSE(track.pitch_curve(note).has_value());
    note.pitch_curve = {loia::max_value<std::uint32_t>(), 1};
    EXPECT_FALSE(track.pitch_curve(note).has_value());
}

// The sequencer lowers records in (group, seq) order regardless of emission order.
TEST(FlatPlaybackStoreTests, SequencerLowersRecordsInGroupOrder) {
    struct TimelineSequencer : muse::audio::synth::FluidSequencer {
        using FluidSequencer::main_stream_events_;
    };

    const auto lower = [](const TrackEvents &events) {
        TimelineSequencer sequencer;
        sequencer.init(events.setup, loia::nullopt, false, muse::audio::synth::k_fluid_channel_count);
        EXPECT_TRUE(sequencer.load(events).has_value());
        std::vector<loia::Pair<timestamp_t, std::uint32_t>> timeline;
        for (const auto &entry : sequencer.main_stream_events_.events) timeline.push_back({entry.timestamp, entry.event.note()});
        return timeline;
    };
    for (const std::uint32_t count : {1u, 6000u}) {
        TrackEvents emitted;
        emitted.setup = PlaybackSetupData(loia::String("piano"), SoundCategory::KEYBOARDS, loia::Vec<loia::String>{});
        FreezeProgress progress;
        for (std::uint32_t i = 0; i < count; ++i) {
            const timestamp_t group = static_cast<timestamp_t>(count - i) * 10;
            const pitch_level_t pitch = pitch_level(PitchClass::C, 4) + static_cast<pitch_level_t>(i % 24) * pitch_level_step;
            const auto level = dynamic_level_from_type(mpe::DynamicType::NATURAL);
            emit_note(emitted, group, {100, 1000, 0, 0, pitch, level}, {}, {}, progress);
            emit_note(emitted, group, {100, 1000, 0, 0, pitch + pitch_level_step, level}, {}, {}, progress);
        }
        const auto actual = lower(emitted);
        ASSERT_EQ(actual.size(), 4u * count);
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t first = 60 + (count - 1 - i) % 24;
            EXPECT_EQ(actual[2 * i], (loia::Pair<timestamp_t, std::uint32_t>{timestamp_t{100}, first}));
            EXPECT_EQ(actual[2 * i + 1], (loia::Pair<timestamp_t, std::uint32_t>{timestamp_t{100}, first + 1}));
            EXPECT_EQ(actual[2 * (count + i)], (loia::Pair<timestamp_t, std::uint32_t>{timestamp_t{1100}, first}));
            EXPECT_EQ(actual[2 * (count + i) + 1], (loia::Pair<timestamp_t, std::uint32_t>{timestamp_t{1100}, first + 1}));
        }
    }
}

struct PlaybackScoreBuilderTests : ::testing::Test {
protected:
    struct BuiltScore {
        std::unique_ptr<MasterScore> score;
        PlaybackScore playback;
        const TrackEvents *track = nullptr;
    };

    void SetUp() override {
        ArticulationPatternSegment segment(ArrangementPattern(hundred_percent, 0),
                                           PitchPattern(ArticulationMap::expected_size, ten_percent, 0),
                                           ExpressionPattern(ArticulationMap::expected_size, ten_percent, 0));
        ArticulationPattern pattern;
        pattern.emplace(0, loia::move(segment));
        profile_ = loia::make_arc<ArticulationsProfile>();
        for (const ArticulationType type :
             {ArticulationType::STANDARD, ArticulationType::STACCATO, ArticulationType::TENUTO, ArticulationType::ACCENT,
              ArticulationType::TREMOLO32ND, ArticulationType::PIZZICATO, ArticulationType::STACCATISSIMO, ArticulationType::TREMOLO8TH,
              ArticulationType::PEDAL, ArticulationType::TRILL, ArticulationType::LEGATO}) {
            (*profile_)->set_pattern(type, pattern);
        }
        profiles_.profiles.fill(profile_);
    }

    BuiltScore build_fixture(const loia::String &file) const {
        BuiltScore out;
        out.score = read_model_fixture(file);
        EXPECT_TRUE(out.score) << file.c_str();
        if (!out.score) return out;
        auto built = PlaybackScoreBuilder{profiles_}.build(out.score.get());
        EXPECT_TRUE(built.has_value()) << file.c_str();
        if (!built) return out;
        out.playback = loia::move(*built);
        out.track = first_part_track(out.playback, *out.score);
        EXPECT_TRUE(out.track) << file.c_str();
        return out;
    }

    muse::mpe::ArticulationProfileBundle profiles_;
    ArticulationsProfilePtr profile_;
};

TEST_F(PlaybackScoreBuilderTests, UnrollsRepeatsAndJumps) {
    const loia::Pair<loia::String, size_t> fixtures[]{
        {"repeat_range/repeat_range.mscx", 6 * 4},
        {"repeat_with_2_voltas/repeat_with_2_voltas.mscx", 7 * 4},
        {"da_capo_al_fine/da_capo_al_fine.mscx", 8 * 4},
        {"dal_segno_al_coda/dal_segno_al_coda.mscx", 8 * 4},
        {"dal_segno_al_fine/dal_segno_al_fine.mscx", 9 * 4},
        {"da_capo_al_coda/da_capo_al_coda.mscx", 11 * 4},
        {"single_measure_repeat/single_measure_repeat.mscx", 2 * 4 + 4 * 8 + 1},
        {"multi_measure_repeat/multi_measure_repeat.mscx", 8 * 4 + 1},
    };
    for (const auto &[file, count] : fixtures) {
        SCOPED_TRACE(file.c_str());
        const auto built = build_fixture(file);
        ASSERT_TRUE(built.track);
        EXPECT_EQ(built.track->notes.size(), count);
    }
}

TEST_F(PlaybackScoreBuilderTests, TremoloStaysOnTimeAfterRepeats) {
    const auto built = build_fixture("repeat_and_tremolo/repeat_and_tremolo.mscx");
    ASSERT_TRUE(built.track);
    constexpr std::array offsets{0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12};
    constexpr duration_t half_note = 2 * quarter_at_120;
    ASSERT_EQ(built.track->notes.size(), offsets.size() * 16);
    for (size_t group = 0; group < offsets.size(); ++group) {
        const timestamp_t start = offsets[group] * half_note;
        for (int stroke = 0; stroke < 16; ++stroke) {
            const auto &note = built.track->notes[group * 16 + stroke];
            EXPECT_EQ(note.group_timestamp, start);
            EXPECT_EQ(note.actual_timestamp, start + stroke * (half_note / 16));
        }
    }
}

TEST_F(PlaybackScoreBuilderTests, PreservesTiesThroughMeasureRepeats) {
    const auto built = build_fixture("measure_repeat_tied_notes.mscx");
    ASSERT_TRUE(built.track);
    constexpr std::array measure_offsets{1, 2, 4, 5};
    constexpr duration_t whole_note = 4 * quarter_at_120;
    ASSERT_EQ(built.track->notes.size(), measure_offsets.size());
    for (size_t i = 0; i < measure_offsets.size(); ++i) {
        EXPECT_EQ(built.track->notes[i].actual_timestamp, measure_offsets[i] * whole_note);
        EXPECT_EQ(built.track->notes[i].actual_duration, whole_note);
    }
}

TEST_F(PlaybackScoreBuilderTests, PreservesTiedDurationAfterTempoChangesAndRepeats) {
    const auto built = build_fixture("repeat_tempo_changes_and_tie/repeat_tempo_changes_and_tie.mscx");
    ASSERT_TRUE(built.track);
    ASSERT_EQ(built.track->notes.size(), 1u);
    EXPECT_EQ(built.track->notes.front().nominal_duration, 8 * quarter_at_120);
}

TEST_F(PlaybackScoreBuilderTests, IntegratesTempoChangesWithinNotes) {
    const auto built = build_fixture("tempo_changes_during_notes/tempo_changes_during_notes.mscx");
    ASSERT_TRUE(built.track);

    const auto quarter = [](int bpm) { return duration_t{60000000} / bpm; };
    constexpr std::array stepped_tempo{100, 100, 10, 10, 10, 10, 100, 100};
    constexpr std::array ritenuto{100, 95, 90, 85, 80, 75, 70, 65};
    const auto tied_duration = [&](const auto &tempos) {
        duration_t duration = 0;
        for (int bpm : tempos) duration += quarter(bpm);
        return duration;
    };
    std::vector<duration_t> expected{tied_duration(stepped_tempo), tied_duration(ritenuto)};
    for (const auto &tempos : {stepped_tempo, ritenuto}) {
        for (int bpm : tempos) expected.insert(expected.end(), 2, quarter(bpm) / 2);
    }
    expected.push_back(tied_duration(stepped_tempo));
    expected.push_back(tied_duration(ritenuto));

    ASSERT_EQ(built.track->notes.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        SCOPED_TRACE(i);
        const auto &note = built.track->notes[i];
        EXPECT_NEAR(note.nominal_duration, expected[i], 2000);
        if (i >= expected.size() - 2) {
            const auto articulations = built.track->note_articulations(note).value();
            ASSERT_EQ(articulations.size(), 1u);
            EXPECT_EQ(articulations.front().type, ArticulationType::PEDAL);
            EXPECT_NEAR(articulations.front().timestamp, note.nominal_timestamp, 2000);
            EXPECT_NEAR(articulations.front().overall_duration, expected[i], 2000);
        }
    }
}

TEST_F(PlaybackScoreBuilderTests, AppliesSpannersToTheirCoveredNotes) {
    const auto built = build_fixture("spanners/spanners.mscx");
    ASSERT_TRUE(built.track);
    constexpr std::array types{ArticulationType::PEDAL, ArticulationType::TRILL, ArticulationType::LEGATO};
    size_t next = 0;
    for (size_t beat = 0; beat < types.size() * 4; ++beat) {
        SCOPED_TRACE(beat);
        const auto start = static_cast<timestamp_t>(beat) * quarter_at_120;
        ASSERT_LT(next, built.track->notes.size());
        ASSERT_EQ(built.track->notes[next].group_timestamp, start);
        const bool covered = beat % 4 == 1 || beat % 4 == 2;
        const auto expected = covered ? types[beat / 4] : ArticulationType::STANDARD;
        do {
            const auto articulations = built.track->note_articulations(built.track->notes[next++]).value();
            ASSERT_EQ(articulations.size(), 1u);
            EXPECT_EQ(articulations.front().type, expected);
            if (covered) {
                EXPECT_EQ(articulations.front().timestamp, (beat / 4 * 4 + 1) * quarter_at_120);
                EXPECT_EQ(articulations.front().overall_duration, 2 * quarter_at_120);
            }
        } while (next < built.track->notes.size() && built.track->notes[next].group_timestamp == start);
    }
    EXPECT_EQ(next, built.track->notes.size());
}

TEST_F(PlaybackScoreBuilderTests, ResetsPizzicatoAtArco) {
    const auto built = build_fixture("pizz_to_arco/pizz_to_arco.mscx");
    ASSERT_TRUE(built.track);
    ASSERT_EQ(built.track->notes.size(), 4u);
    for (size_t i = 0; i < built.track->notes.size(); ++i) {
        SCOPED_TRACE(i);
        const auto &note = built.track->notes[i];
        EXPECT_EQ(note.group_timestamp, i * quarter_at_120);
        const auto articulations = built.track->note_articulations(note).value();
        ASSERT_EQ(articulations.size(), i == 0 ? 2u : 1u);
        EXPECT_TRUE(contains_articulation(articulations, i < 2 ? ArticulationType::PIZZICATO : ArticulationType::STANDARD));
        if (i == 0) EXPECT_TRUE(contains_articulation(articulations, ArticulationType::STACCATISSIMO));
    }
}

TEST_F(PlaybackScoreBuilderTests, ResolvesSparseDynamicsAcrossHairpins) {
    const auto built = build_fixture("dynamics/dynamics.mscx");
    ASSERT_TRUE(built.track);
    ASSERT_FALSE(built.track->dynamic_layers.empty());
    const auto curve = built.track->layer_points(built.track->dynamic_layers.front()).value();
    ASSERT_FALSE(curve.empty());
    EXPECT_LT(curve.size(), 10u);
    const auto level_at = [&](timestamp_t time) { return dynamic_level_from_normalized(evaluate_curve_at(curve, time)); };
    const auto piano = dynamic_level_from_type(mpe::DynamicType::P);
    const auto forte = dynamic_level_from_type(mpe::DynamicType::F);
    const auto pianissimo = dynamic_level_from_type(mpe::DynamicType::PP);
    EXPECT_EQ(level_at(0), piano);
    EXPECT_EQ(level_at(4 * quarter_at_120), piano);
    EXPECT_EQ(level_at(8 * quarter_at_120), forte);
    EXPECT_EQ(level_at(12 * quarter_at_120), forte);
    EXPECT_NEAR(level_at(16 * quarter_at_120 - quarter_at_120 / 480), forte + dynamic_level_step, 1);
    EXPECT_EQ(level_at(16 * quarter_at_120), pianissimo);
    EXPECT_EQ(curve.back().at, 16 * quarter_at_120);
}

TEST_F(PlaybackScoreBuilderTests, ResolvesSetupDataForMultiInstrumentScore) {
    const auto score = read_model_fixture("playback_setup_instruments/playback_setup_instruments.mscx");
    ASSERT_TRUE(score);
    ASSERT_EQ(score->parts().size(), 12u);

    constexpr bool supports_snd = true;
    auto subs = [](auto... items) {
        const SoundSubCategory arr[] = {items...};
        return SoundSubCategories::from_span(arr);
    };
    using SetupMap = loia::HashMap<loia::String, PlaybackSetupData>;
    const SetupMap::value_type expected_entries[] = {
        {"sopranissimo-saxophone", {SoundId::SAXOPHONE, SoundCategory::WINDS, subs(SoundSubCategory::SOPRANISSIMO), supports_snd}},
        {"marching-tenor-drums",
         {SoundId::DRUM, SoundCategory::PERCUSSIONS, subs(SoundSubCategory::MARCHING, SoundSubCategory::SNARE, SoundSubCategory::TENOR)}},
        {"hand-clap", {SoundId::CLAP, SoundCategory::PERCUSSIONS, subs(SoundSubCategory::HAND)}},
        {"guitar-steel",
         {SoundId::GUITAR, SoundCategory::STRINGS, subs(SoundSubCategory::ACOUSTIC, SoundSubCategory::STEEL, SoundSubCategory::PLUCKED)}},
        {"bass-steel-drums",
         {SoundId::STEEL_DRUMS, SoundCategory::PERCUSSIONS,
          subs(SoundSubCategory::METAL, SoundSubCategory::STEEL, SoundSubCategory::BASS)}},
        {"alto-viol", {SoundId::VIOL, SoundCategory::STRINGS, subs(SoundSubCategory::ALTO), supports_snd}},
        {"f-wagner-tuba", {SoundId::TUBA, SoundCategory::WINDS, subs(SoundSubCategory::WAGNER), supports_snd}},
        {"bass-harmonica-hohner",
         {SoundId::HARMONICA, SoundCategory::WINDS, subs(SoundSubCategory::BASS, SoundSubCategory::HOHNER), supports_snd}},
        {"chinese-tom-toms", {SoundId::TOM_TOMS, SoundCategory::PERCUSSIONS, subs(SoundSubCategory::CHINESE)}},
        {"electric-piano", {SoundId::PIANO, SoundCategory::KEYBOARDS, subs(SoundSubCategory::ELECTRIC)}},
        {"crystal-synth",
         {SoundId::SYNTHESIZER, SoundCategory::KEYBOARDS, subs(SoundSubCategory::ELECTRIC, SoundSubCategory::FX_CRYSTAL), supports_snd}},
        {"boy-soprano", {SoundId::CHOIR, SoundCategory::VOICES, subs(SoundSubCategory::SOPRANO, SoundSubCategory::BOY), supports_snd}},
    };
    const SetupMap expected_setup_data = SetupMap::from_span(expected_entries);

    const auto playback_res = PlaybackScoreBuilder{profiles_}.build(score.get());
    ASSERT_TRUE(playback_res.has_value());
    const auto &playback = *playback_res;
    for (const Part *part : score->parts()) {
        for (const auto &pair : part->instruments()) {
            const loia::String &instrument_id = pair.second->id();
            const TrackEvents *track = playback.find({part->id(), instrument_id});
            ASSERT_TRUE(track) << instrument_id.c_str();
            EXPECT_EQ(track->setup, expected_setup_data.at(instrument_id)) << instrument_id.c_str();
        }
    }
}

TEST_F(PlaybackScoreBuilderTests, FallsBackToStandardArticulationWhenUnsupported) {
    const auto score = read_model_fixture("wrong_articulations/wrong_articulations.mscx");
    ASSERT_TRUE(score);
    ASSERT_EQ(score->parts().size(), 2u);
    ASSERT_EQ(score->parts()[0]->instrument_id(), "winds");
    ASSERT_EQ(score->parts()[1]->instrument_id(), "voice");

    auto standard_only_profile = loia::make_arc<ArticulationsProfile>();
    standard_only_profile->set_pattern(ArticulationType::STANDARD, (*profile_)->pattern(ArticulationType::STANDARD));
    muse::mpe::ArticulationProfileBundle standard_only_bundle;
    standard_only_bundle.profiles.fill(standard_only_profile);

    const auto playback_res = PlaybackScoreBuilder{standard_only_bundle}.build(score.get());
    ASSERT_TRUE(playback_res.has_value());
    const auto &playback = *playback_res;
    for (const Part *part : {score->parts()[0], score->parts()[1]}) {
        const loia::String instrument_id_str = part->instrument_id();
        const char *instrument_id = instrument_id_str.c_str();
        const TrackEvents *track = playback.find({part->id(), instrument_id_str});
        ASSERT_TRUE(track) << instrument_id;
        ASSERT_EQ(track->notes.size(), 8u) << instrument_id;
        for (const NoteRecord &note : track->notes) {
            const auto articulations = track->note_articulations(note).value();
            ASSERT_EQ(articulations.size(), 1u) << instrument_id;
            EXPECT_EQ(articulations.front().type, ArticulationType::STANDARD) << instrument_id;
            EXPECT_GT(note.actual_duration, 0) << instrument_id;
        }
    }
}

TEST_F(PlaybackScoreBuilderTests, RendersFixtureNotesAndOptionalMetronome) {
    for (const auto &[path, metronome] : builder_fixtures()) {
        const std::unique_ptr<MasterScore> score(ScoreRW::read_score(path));
        ASSERT_TRUE(score) << path.c_str();
        score->init_automation();
        PlaybackScoreBuilder builder{profiles_};
        builder.metronome_enabled = metronome;
        const auto flat_res = builder.build(score.get());
        ASSERT_TRUE(flat_res.has_value()) << path.c_str();
        const auto &flat = *flat_res;

        const auto *clicks = flat.find(playback_metronome_track_id());
        ASSERT_TRUE(clicks) << path.c_str();
        EXPECT_EQ(clicks->notes.size(), metronome ? 6u * 5u : 0u) << path.c_str();
        std::size_t notes = 0;
        for (const auto &[id, track] : flat.tracks)
            if (id != playback_metronome_track_id()) notes += track.notes.size();
        EXPECT_GT(notes, 0u) << path.c_str();
    }
}

TEST_F(PlaybackScoreBuilderTests, BuilderCarriesDistinctPresets) {
    const loia::String fixture =
        muse::text_ops::from_utf8(ENGRAVING_TESTS_DATA_ROOT) + "/../../../tests/data/playback_dod/cold_preset.mscx";
    const std::unique_ptr<MasterScore> score(ScoreRW::read_score(fixture, true));
    ASSERT_TRUE(score);
    score->init_automation();
    const auto flat_res = PlaybackScoreBuilder{profiles_}.build(score.get());
    ASSERT_TRUE(flat_res.has_value());
    const auto &flat = *flat_res;

    const TrackEvents *track = first_part_track(flat, *score);
    ASSERT_TRUE(track);
    std::vector<loia::String> presets;
    bool text = false, syllable = false;
    for (const ColdEvent &cold : track->cold) {
        if (const auto *preset = loia::get_if<SoundPresetChangeEvent>(&cold.event)) presets.push_back(preset->code);
        text = text || loia::holds_alternative<TextArticulationEvent>(cold.event);
        syllable = syllable || (loia::holds_alternative<SyllableEvent>(cold.event) && cold.group_timestamp == 0);
    }
    ASSERT_GE(presets.size(), 3u);
    EXPECT_EQ(presets[0], loia::String("Engrave.Preset.Δ1"));
    EXPECT_EQ(presets[1], loia::String("Second.Preset"));
    EXPECT_EQ(presets.back(), loia::String("Third.Preset"));
    EXPECT_TRUE(text);
    EXPECT_TRUE(syllable);
    ASSERT_FALSE(track->notes.empty());
    EXPECT_GT(track->notes.front().seq, track->cold.front().seq);
}

TEST_F(PlaybackScoreBuilderTests, BuilderPollsAndClearsTheCheckpoint) {
    const auto score = read_model_fixture("spanners/spanners.mscx");
    ASSERT_TRUE(score);
    const PlaybackScoreBuilder builder{profiles_};

    std::uint64_t built_polls = 0;
    const auto count_poll = [&] {
        ++built_polls;
        return false;
    };
    auto flat_res = builder.build(score.get(), count_poll);
    ASSERT_TRUE(flat_res.has_value());
    auto &flat = *flat_res;
    const auto polls_before_release = built_polls;
    EXPECT_TRUE(flat.release());
    EXPECT_EQ(built_polls, polls_before_release);
    EXPECT_GT(built_polls, 50u);

    std::uint64_t polls = 0;
    const auto cancelled = builder.build(score.get(), [&] { return ++polls == 50; });
    ASSERT_FALSE(cancelled.has_value());
    EXPECT_EQ(cancelled.error().kind, PlaybackBuildError::Kind::Cancelled);
}

TEST_F(PlaybackScoreBuilderTests, BuilderReturnsNoTracksForNullScore) {
    const auto built = PlaybackScoreBuilder{profiles_}.build(nullptr);
    ASSERT_TRUE(built.has_value());
    EXPECT_TRUE(built->tracks.empty());
}

TEST_F(PlaybackScoreBuilderTests, RendererEmitsEmptyGroupsAndAppendsToExistingKeys) {
    const auto score = read_model_fixture("repeat_range/repeat_range.mscx");
    ASSERT_TRUE(score);
    Segment *segment = score->first_measure()->first(SegmentType::CHORD_REST);
    ASSERT_TRUE(segment);
    const Chord *chord = nullptr;
    for (EngravingItem *item : segment->elist()) {
        if (item && item->is_chord()) {
            chord = to_chord(item);
            break;
        }
    }
    ASSERT_TRUE(chord);
    std::unique_ptr<Chord> empty_chord(Factory::create_chord(segment));
    empty_chord->set_track(chord->track());
    ASSERT_TRUE(empty_chord->notes().empty());

    PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());
    const PlaybackEventsRenderer renderer;
    const dynamic_level_t level = dynamic_level_from_type(mpe::DynamicType::MF);

    TrackEvents events;
    FreezeProgress progress;
    renderer.render(empty_chord.get(), 1000, 2000, level, ctx, profile_, events, progress);
    ASSERT_EQ(events.empty_groups.size(), 1u);
    EXPECT_EQ(events.empty_groups.front().group_timestamp, 1000);
    EXPECT_EQ(events.empty_groups.front().seq, 0u);
    EXPECT_TRUE(events.notes.empty());

    renderer.render(chord, 1000, 2000, level, ctx, profile_, events, progress);
    renderer.render(chord, 1000, 3000, level, ctx, profile_, events, progress);
    const std::size_t chord_size = chord->notes().size();
    ASSERT_EQ(events.notes.size(), 2 * chord_size);
    for (std::size_t i = 0; i < events.notes.size(); ++i) {
        EXPECT_EQ(events.notes[i].group_timestamp, 1000);
        EXPECT_EQ(events.notes[i].seq, i + 1);
        EXPECT_EQ(events.notes[i].nominal_duration, i < chord_size ? 2000 : 3000);
    }

    Harmony harmony(segment);
    harmony.set_track(chord->track());
    harmony.set_harmony(loia::String("C"));
    ASSERT_TRUE(harmony.is_realizable());
    harmony.realized_harmony().set_dirty(false);
    ASSERT_TRUE(harmony.get_realized_harmony().notes().empty());
    const std::size_t previous_notes = events.notes.size();
    renderer.render_chord_symbol(&harmony, 0, profile_, ctx, events, progress);
    ASSERT_EQ(events.empty_groups.size(), 2u);
    EXPECT_EQ(events.empty_groups.back().group_timestamp, 0);
    EXPECT_EQ(events.empty_groups.back().seq, previous_notes + 1);
    EXPECT_EQ(events.notes.size(), previous_notes);
}

namespace mu::engraving {
struct PlaybackContextReleaseTestAccess {
    static void populate(PlaybackContext &context, int count) {
        auto &syllables = context.syllables_by_track_[0];
        for (int i = 0; i < count; ++i) syllables.emplace(i, SyllableEvent{loia::String("s")});
    }

    static std::size_t size(const PlaybackContext &context) {
        std::size_t total = 0;
        for (const auto &[track, syllables] : context.syllables_by_track_) total += syllables.size();
        return total;
    }
};
} // namespace mu::engraving

TEST(FlatPlaybackStoreTests, ReleaseDrainsMultiChunkAndFinishesAfterCancellation) {
    for (const std::size_t cancel_at : {std::size_t{0}, std::size_t{2}}) {
        PlaybackScore score;
        score.context = loia::make_arc<PlaybackContext>(nullptr);
        PlaybackContextReleaseTestAccess::populate(**score.context, 5000);
        const loia::Weak<PlaybackContext> owner = (*score.context).downgrade();
        auto &events = score.track({1, loia::String("test")});
        for (int i = 0; i < 5000; ++i) events.cold.push_back({i, static_cast<std::uint32_t>(i), SyllableEvent{loia::String("s")}});

        std::size_t previous = 10000, polls = 0;
        const auto release = [&] {
            return score.release([&] {
                const std::size_t current = (score.context ? PlaybackContextReleaseTestAccess::size(**score.context) : 0) +
                                            (score.tracks.empty() ? 0 : score.tracks.front().second.cold.size());
                EXPECT_LE(previous - current, 4096u);
                previous = current;
                ++polls;
                return cancel_at != 0 && polls == cancel_at;
            });
        };
        if (cancel_at) {
            EXPECT_FALSE(release());
            EXPECT_EQ(polls, cancel_at);
        } else {
            EXPECT_TRUE(release());
            EXPECT_GE(polls, 3u);
        }
        EXPECT_TRUE(score.tracks.empty());
        EXPECT_FALSE(score.context);
        EXPECT_TRUE(owner.expired());
    }

    // PlaybackPartData::~PlaybackPartData drains in polled strides without aborting on cancellation.
    std::size_t polls = 0;
    {
        const auto checkpoint = [&] { return ++polls == 2u; };
        PlaybackPartData data(checkpoint);
        for (int i = 0; i < 5000; ++i) data.syllables[i].push_back(SyllableEvent{loia::String("s")});
    }
    EXPECT_EQ(polls, 2u);
}
