// SPDX-License-Identifier: GPL-3.0-only
#include <loia/arc.h>
#include <loia/array.h>
#include <loia/hash_map.h>
#include <loia/limits.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/utility.h>
#include <loia/vec.h>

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
#include "utils/testutils.h"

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
    void emit_context(const timestamp_t key, const loia::Vec<Event> &events) {
        freeze_cold_events(flat.track(id), key, loia::Span{events}, progress);
    }

    void build() {
        auto &track = flat.track(id);
        track.setup =
            PlaybackSetupData(loia::String("violin"), SoundCategory::STRINGS, loia::Vec<loia::String>::of(loia::String("orchestral")));
        track.setup.score_id = "score-1";
        freeze_dynamics(track, make_dynamics(), progress);

        // Context events first, as apply_context inserts them before the walk.
        emit_context(0, loia::Vec<SoundPresetChangeEvent>::of(make_preset("Engrave.Preset.Δ", 3)));
        emit_context(0, loia::Vec<TextArticulationEvent>::of(make_text("mute", 3)));
        emit_context(0, loia::Vec<SyllableEvent>::of(make_syllable("la", 3)));
        emit_context(250000, loia::Vec<SoundPresetChangeEvent>{});

        emit_fixture_note(track, 0, 6500, false, progress);
        emit_fixture_note(track, 0, 6900, true, progress);
        emit_empty_group(track, 125000, progress);
        emit_fixture_note(track, 500000, 6600, false, progress);
        emit_fixture_note(track, 0, 7300, false, progress);
    }
};

DeletePtr<MasterScore> read_model_fixture(const loia::String &file) {
    DeletePtr<MasterScore> score(ScoreRW::read_score(loia::String("playback/playbackmodel_data/") + file));
    if (score) score->init_automation();
    return score;
}

const TrackEvents *first_part_track(const PlaybackScore &playback, const MasterScore &score) {
    const Part *part = score.parts().front();
    return playback.find({part->id(), part->instrument_id()});
}

using BuilderFixture = loia::Pair<loia::String, bool>;

const loia::Array<BuilderFixture, 9> &builder_fixtures() {
    static const loia::Array<BuilderFixture, 9> fixtures{{
        {"playback/playbackmodel_data/dynamics/dynamics.mscx", false},
        {"playback/playbackmodel_data/spanners/spanners.mscx", false},
        {"playback/playbackmodel_data/repeat_and_tremolo/repeat_and_tremolo.mscx", false},
        {"playback/playbackmodel_data/multi_measure_repeat/multi_measure_repeat.mscx", false},
        {"playback/playbackmodel_data/playback_setup_instruments/playback_setup_instruments.mscx", false},
        {"playback/playbackmodel_data/metronome_6_4_with_repeat/metronome_6_4_with_repeat.mscx", true},
        {"playback/playbackcontext_data/sound_flags/sound_flags.mscx", false},
        {"playback/playbackcontext_data/lyrics_multiverses.mscx", false},
        {"playback/playbackcontext_data/dynamics/hairpins_and_repeats.mscx", false},
    }};
    return fixtures;
}
} // namespace

TEST("FlatPlaybackStoreTests/FreezeDynamicsPreservesAutomationArrivalAndClearsOldLayers") {
    TrackEvents track;
    FreezeProgress progress;
    freeze_dynamics(track, make_dynamics(), progress);
    REQUIRE(track.dynamic_layers.size() == 2u);
    const auto points = track.layer_points(track.dynamic_layers.back()).value();
    REQUIRE(points.size() == 2u);
    CHECK(points[1].at == 1000000);
    const auto *arrival = loia::get_if<mpe::AutomationPoint::ExplicitArrival>(&points[1].point.in_value);
    REQUIRE(arrival != nullptr);
    CHECK(arrival->value.raw() == 0.75);
    CHECK(arrival->ease.t.raw() == 0.25);
    CHECK(arrival->ease.value.raw() == 0.625);
    CHECK(points[1].point.out_value.raw() == 0.5);

    freeze_dynamics(track, {}, progress);
    CHECK(track.dynamic_layers.empty());
    CHECK(track.dynamic_points.empty());
}

TEST("FlatPlaybackStoreTests/EmissionPreservesOrderAndFields") {
    FlatFixture fixture;
    fixture.build();
    const TrackEvents &track = fixture.flat.tracks.front().second;

    REQUIRE(track.notes.size() == 4u);
    REQUIRE(track.cold.size() == 3u);
    REQUIRE(track.empty_groups.size() == 2u);

    // One emission ordinal across cold events, empty groups and notes.
    CHECK(track.cold[0].seq == 0u);
    CHECK(track.cold[2].seq == 2u);
    CHECK(track.empty_groups[0].group_timestamp == 250000);
    CHECK(track.empty_groups[0].seq == 3u);
    CHECK(track.notes[0].seq == 4u);
    CHECK(track.empty_groups[1].group_timestamp == 125000);
    CHECK(track.notes[3].group_timestamp == 0);
    CHECK(track.notes[3].seq == 8u);

    const NoteRecord &note = track.notes[1];
    CHECK(note.nominal_timestamp == 0);
    CHECK(note.actual_timestamp == 50);
    CHECK(note.nominal_duration == 500000);
    CHECK(note.actual_duration == 450000);
    CHECK(note.bps == 2.125);
    CHECK(note.nominal_pitch_level == 6900);
    CHECK(note.staff_layer == 3u);
    CHECK(note.voice_layer == 2u);
    REQUIRE(note.velocity_override.has_value());
    CHECK(*note.velocity_override == 0.375f);
    CHECK(!track.notes[0].velocity_override.has_value());

    const auto articulations = track.note_articulations(note).value();
    REQUIRE(articulations.size() == 2u);
    CHECK(articulations[0].type == ArticulationType::STACCATO);
    CHECK(articulations[0].timestamp == 1);
    CHECK(articulations[0].overall_duration == 300000);
    CHECK(articulations[1].type == ArticulationType::TENUTO);

    const auto pitch = track.pitch_curve(note).value();
    REQUIRE(pitch.size() == 2u);
    CHECK(pitch[1].at == 5000);
    CHECK(pitch[1].value == -1200);
    const auto expression = track.expression_curve(note).value();
    REQUIRE(expression.size() == 11u);
    CHECK(expression.front().value == 7000);
    CHECK(expression.back().at == hundred_percent);
    CHECK(expression.back().value == 6500);

    const auto &preset = loia::get<SoundPresetChangeEvent>(track.cold[0].event);
    CHECK(preset.code == loia::String("Engrave.Preset.Δ"));
    CHECK(preset.layer_idx == 3u);
    CHECK(loia::holds_alternative<SyllableEvent>(track.cold[2].event));

    REQUIRE(track.dynamic_layers.size() == 2u);
    CHECK(track.dynamic_layers[0].layer == 1u);
    CHECK(track.layer_points(track.dynamic_layers[1]).value().size() == 2u);
    CHECK(track.setup.id == loia::String("violin"));

    // Dynamics are assigned, not appended.
    freeze_dynamics(fixture.flat.track(fixture.id), make_dynamics(), fixture.progress);
    CHECK(track.dynamic_points.size() == 4u);
}

TEST("FlatPlaybackStoreTests/EmissionRejectsMismatchedArticulationKey") {
    TrackEvents track;
    FreezeProgress progress;
    ArticulationMap articulations;
    articulations.emplace(ArticulationType::ACCENT, applied(ArticulationType::MARCATO, 0, 1));
    CHECK_DEATH(emit_note(track, 0, {}, articulations, {}, progress), "");
    CHECK(track.notes.empty());

    const loia::Array<CurvePoint, 2> unordered{{{5000, 100}, {5000, 200}}};
    CHECK_DEATH(emit_note(track, 0, {}, {}, unordered, progress), "");
    CHECK(track.notes.empty());

    // Passing a custom pitch curve that aliases track.curve_points survives forced buffer growth.
    const loia::Array<CurvePoint, 2> seed{{{0, 0}, {5000, 750}}};
    emit_note(track, 0, {0, 1000, 0, 0, 6000, 5000, 2.0}, {}, seed, progress);
    for (int i = 0; i < 8; ++i) {
        emit_note(track, i + 1, {0, 1000, 0, 0, 6000, 5000, 2.0}, {}, track.pitch_curve(track.notes[0]).value(), progress);
    }
    const auto copied = track.pitch_curve(track.notes.back()).value();
    REQUIRE(copied.size() == 2u);
    CHECK(copied[0].at == 0);
    CHECK(copied[0].value == 0);
    CHECK(copied[1].at == 5000);
    CHECK(copied[1].value == 750);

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
    CHECK(inf_timing.actual_timestamp == 0);
    CHECK(inf_timing.actual_duration == infinite_duration);

    TrackEvents scaled_track;
    emit_note(scaled_track, 0, {0, 1000, 0, 0, 6000, 5000, 2.0}, scaled_arts, {}, progress);
    const auto clamped_pitch = scaled_track.pitch_curve(scaled_track.notes[0]).value();
    REQUIRE(clamped_pitch.size() == 2u);
    CHECK(clamped_pitch[0].value == loia::max_value<pitch_level_t>());
    CHECK(clamped_pitch[1].value == loia::min_value<pitch_level_t>());
}

TEST("FlatPlaybackStoreTests/CurvePointsRetainSignedValuesAndAmplitude") {
    static_assert(loia::is_same_v<decltype(CurvePoint::value), loia::i32>);
    static_assert(loia::is_same_v<decltype(CurvePoint::at), duration_percentage_t>);

    constexpr auto min = loia::min_value<loia::i32>();
    constexpr auto max = loia::max_value<loia::i32>();
    constexpr CurvePoint case_a[]{{0, 0}, {500, 500}, {1000, -340}};
    constexpr CurvePoint case_b[]{{0, max}, {500, -5}};
    constexpr CurvePoint case_c[]{{0, 7}, {500, min}};
    const loia::Array<loia::Span<const CurvePoint>, 3> cases{{case_a, case_b, case_c}};
    constexpr CurvePoint peaks[]{{500, 500}, {0, max}, {500, min}};

    for (loia::usize i = 0; i < cases.size(); ++i) {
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
        REQUIRE(track.notes.size() == 1u);
        const auto pitch = track.pitch_curve(track.notes.front()).value();
        const auto expression = track.expression_curve(track.notes.front()).value();
        REQUIRE(pitch.size() == cases[i].size());
        REQUIRE(expression.size() == cases[i].size());
        for (loia::usize j = 0; j < cases[i].size(); ++j) {
            CHECK(pitch[j].at == cases[i][j].at);
            CHECK(pitch[j].value == cases[i][j].value);
            CHECK(expression[j].at == cases[i][j].at);
            CHECK(expression[j].value == cases[i][j].value);
        }
        CHECK(max_amplitude_level(pitch) == peaks[i].value);
        CHECK(amplitude_value_point(expression) == (loia::Pair{peaks[i].at, peaks[i].value}));
        if (i == 0) {
            CHECK_NEAR(velocity_fraction(expression), 0.5f, 1e-6);
        }
    }
}

// Freeze loops poll every FreezeProgress::k_stride records, including across calls.
TEST("FlatPlaybackStoreTests/FreezeLoopsPollWithinTheStride") {
    constexpr loia::u32 stride = FreezeProgress::k_stride;

    {
        const auto texts = loia::Vec<TextArticulationEvent>::filled(stride * 2 + 10, make_text("t", 1));
        TrackEvents track;
        auto cancel = [] { return true; };
        FreezeProgress progress{.checkpoint = cancel};
        freeze_cold_events(track, 0, loia::Span{texts}, progress);
        CHECK(progress.cancelled);
        CHECK(track.cold.size() == stride);
    }
    {
        TrackEvents track;
        loia::u32 polls = 0;
        auto bump = [&polls] {
            ++polls;
            return false;
        };
        FreezeProgress progress{.checkpoint = bump};
        for (loia::u32 i = 0; i < stride + 1; ++i) emit_fixture_note(track, 0, 6500, false, progress);
        CHECK(polls == 16u);
        CHECK(progress.pending == 16u);
    }
    {
        DynamicAutomationMap curve;
        for (loia::u32 i = 0; i < stride + 1; ++i) curve.emplace(i, mpe::AutomationPoint{});
        DynamicAutomationLayers layers;
        layers.emplace(0, loia::make_arc<const DynamicAutomationMap>(loia::move(curve)));
        TrackEvents track;
        auto cancel = [] { return true; };
        FreezeProgress progress{.checkpoint = cancel};
        freeze_dynamics(track, layers, progress);
        CHECK(progress.cancelled);
        CHECK(track.dynamic_points.size() == stride);
    }
    {
        TrackEvents track;
        loia::u32 polls = 0;
        auto bump = [&polls] {
            ++polls;
            return false;
        };
        FreezeProgress progress{.checkpoint = bump};
        const auto one = loia::Vec<SyllableEvent>::of(make_syllable("a", 0));
        for (loia::u32 i = 0; i < stride * 3; ++i) freeze_cold_events(track, i, loia::Span{one}, progress);
        CHECK(polls == 3u);
    }
}

TEST("FlatPlaybackStoreTests/RecordSpansAreChecked") {
    FlatFixture fixture;
    fixture.build();
    TrackEvents &track = fixture.flat.track(fixture.id);
    NoteRecord note = track.notes[0];
    note.pitch_curve.count = static_cast<loia::u32>(track.curve_points.size()) + 1;
    CHECK(!track.pitch_curve(note).has_value());
    note.pitch_curve = {loia::max_value<loia::u32>(), 1};
    CHECK(!track.pitch_curve(note).has_value());
}

// The sequencer lowers records in (group, seq) order regardless of emission order.
TEST("FlatPlaybackStoreTests/SequencerLowersRecordsInGroupOrder") {
    struct TimelineSequencer : muse::audio::synth::FluidSequencer {
        using FluidSequencer::main_stream_events_;
    };

    const auto lower = [](const TrackEvents &events) {
        TimelineSequencer sequencer;
        sequencer.init(events.setup, loia::nullopt, false, muse::audio::synth::k_fluid_channel_count);
        CHECK(sequencer.load(events).has_value());
        loia::Vec<loia::Pair<timestamp_t, loia::u32>> timeline;
        for (const auto &entry : sequencer.main_stream_events_.events) timeline.push_back({entry.timestamp, entry.event.note()});
        return timeline;
    };
    for (const loia::u32 count : loia::Array{1u, 6000u}) {
        TrackEvents emitted;
        emitted.setup = PlaybackSetupData(loia::String("piano"), SoundCategory::KEYBOARDS, loia::Vec<loia::String>{});
        FreezeProgress progress;
        for (loia::u32 i = 0; i < count; ++i) {
            const timestamp_t group = static_cast<timestamp_t>(count - i) * 10;
            const pitch_level_t pitch = pitch_level(PitchClass::C, 4) + static_cast<pitch_level_t>(i % 24) * pitch_level_step;
            const auto level = dynamic_level_from_type(mpe::DynamicType::NATURAL);
            emit_note(emitted, group, {100, 1000, 0, 0, pitch, level}, {}, {}, progress);
            emit_note(emitted, group, {100, 1000, 0, 0, pitch + pitch_level_step, level}, {}, {}, progress);
        }
        const auto actual = lower(emitted);
        REQUIRE(actual.size() == 4u * count);
        for (loia::u32 i = 0; i < count; ++i) {
            const loia::u32 first = 60 + (count - 1 - i) % 24;
            CHECK(actual[2 * i] == (loia::Pair<timestamp_t, loia::u32>{timestamp_t{100}, first}));
            CHECK(actual[2 * i + 1] == (loia::Pair<timestamp_t, loia::u32>{timestamp_t{100}, first + 1}));
            CHECK(actual[2 * (count + i)] == (loia::Pair<timestamp_t, loia::u32>{timestamp_t{1100}, first}));
            CHECK(actual[2 * (count + i) + 1] == (loia::Pair<timestamp_t, loia::u32>{timestamp_t{1100}, first + 1}));
        }
    }
}

struct PlaybackScoreBuilderTests {
    struct BuiltScore {
        DeletePtr<MasterScore> score;
        PlaybackScore playback;
        const TrackEvents *track = nullptr;
    };

    PlaybackScoreBuilderTests() {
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
        CHECK(out.score, "{}", file.c_str());
        if (!out.score) return out;
        auto built = PlaybackScoreBuilder{profiles_}.build(out.score.get());
        CHECK(built.has_value(), "{}", file.c_str());
        if (!built) return out;
        out.playback = loia::move(*built);
        out.track = first_part_track(out.playback, *out.score);
        CHECK(out.track, "{}", file.c_str());
        return out;
    }

    muse::mpe::ArticulationProfileBundle profiles_;
    ArticulationsProfilePtr profile_;
};

TEST("PlaybackScoreBuilderTests/UnrollsRepeatsAndJumps") {
    PlaybackScoreBuilderTests fx;
    const loia::Pair<loia::String, loia::usize> fixtures[]{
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
        INFO("{}", file.c_str());
        const auto built = fx.build_fixture(file);
        REQUIRE(built.track);
        CHECK(built.track->notes.size() == count);
    }
}

TEST("PlaybackScoreBuilderTests/TremoloStaysOnTimeAfterRepeats") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("repeat_and_tremolo/repeat_and_tremolo.mscx");
    REQUIRE(built.track);
    constexpr loia::Array offsets{0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12};
    constexpr duration_t half_note = 2 * quarter_at_120;
    REQUIRE(built.track->notes.size() == offsets.size() * 16);
    for (loia::usize group = 0; group < offsets.size(); ++group) {
        const timestamp_t start = offsets[group] * half_note;
        for (int stroke = 0; stroke < 16; ++stroke) {
            const auto &note = built.track->notes[group * 16 + stroke];
            CHECK(note.group_timestamp == start);
            CHECK(note.actual_timestamp == start + stroke * (half_note / 16));
        }
    }
}

TEST("PlaybackScoreBuilderTests/PreservesTiesThroughMeasureRepeats") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("measure_repeat_tied_notes.mscx");
    REQUIRE(built.track);
    constexpr loia::Array measure_offsets{1, 2, 4, 5};
    constexpr duration_t whole_note = 4 * quarter_at_120;
    REQUIRE(built.track->notes.size() == measure_offsets.size());
    for (loia::usize i = 0; i < measure_offsets.size(); ++i) {
        CHECK(built.track->notes[i].actual_timestamp == measure_offsets[i] * whole_note);
        CHECK(built.track->notes[i].actual_duration == whole_note);
    }
}

TEST("PlaybackScoreBuilderTests/PreservesTiedDurationAfterTempoChangesAndRepeats") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("repeat_tempo_changes_and_tie/repeat_tempo_changes_and_tie.mscx");
    REQUIRE(built.track);
    REQUIRE(built.track->notes.size() == 1u);
    CHECK(built.track->notes.front().nominal_duration == 8 * quarter_at_120);
}

TEST("PlaybackScoreBuilderTests/IntegratesTempoChangesWithinNotes") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("tempo_changes_during_notes/tempo_changes_during_notes.mscx");
    REQUIRE(built.track);

    const auto quarter = [](int bpm) { return duration_t{60000000} / bpm; };
    constexpr loia::Array stepped_tempo{100, 100, 10, 10, 10, 10, 100, 100};
    constexpr loia::Array ritenuto{100, 95, 90, 85, 80, 75, 70, 65};
    const auto tied_duration = [&](const auto &tempos) {
        duration_t duration = 0;
        for (int bpm : tempos) duration += quarter(bpm);
        return duration;
    };
    auto expected = loia::Vec<duration_t>::of(tied_duration(stepped_tempo), tied_duration(ritenuto));
    for (const auto &tempos : loia::Array{stepped_tempo, ritenuto}) {
        for (int bpm : tempos) {
            expected.push_back(quarter(bpm) / 2);
            expected.push_back(quarter(bpm) / 2);
        }
    }
    expected.push_back(tied_duration(stepped_tempo));
    expected.push_back(tied_duration(ritenuto));

    REQUIRE(built.track->notes.size() == expected.size());
    for (loia::usize i = 0; i < expected.size(); ++i) {
        INFO("{}", i);
        const auto &note = built.track->notes[i];
        CHECK_NEAR(note.nominal_duration, expected[i], 2000);
        if (i >= expected.size() - 2) {
            const auto articulations = built.track->note_articulations(note).value();
            REQUIRE(articulations.size() == 1u);
            CHECK(articulations.front().type == ArticulationType::PEDAL);
            CHECK_NEAR(articulations.front().timestamp, note.nominal_timestamp, 2000);
            CHECK_NEAR(articulations.front().overall_duration, expected[i], 2000);
        }
    }
}

TEST("PlaybackScoreBuilderTests/AppliesSpannersToTheirCoveredNotes") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("spanners/spanners.mscx");
    REQUIRE(built.track);
    constexpr loia::Array types{ArticulationType::PEDAL, ArticulationType::TRILL, ArticulationType::LEGATO};
    loia::usize next = 0;
    for (loia::usize beat = 0; beat < types.size() * 4; ++beat) {
        INFO("{}", beat);
        const auto start = static_cast<timestamp_t>(beat) * quarter_at_120;
        REQUIRE(next < built.track->notes.size());
        REQUIRE(built.track->notes[next].group_timestamp == start);
        const bool covered = beat % 4 == 1 || beat % 4 == 2;
        const auto expected = covered ? types[beat / 4] : ArticulationType::STANDARD;
        do {
            const auto articulations = built.track->note_articulations(built.track->notes[next++]).value();
            REQUIRE(articulations.size() == 1u);
            CHECK(articulations.front().type == expected);
            if (covered) {
                CHECK(articulations.front().timestamp == (beat / 4 * 4 + 1) * quarter_at_120);
                CHECK(articulations.front().overall_duration == 2 * quarter_at_120);
            }
        } while (next < built.track->notes.size() && built.track->notes[next].group_timestamp == start);
    }
    CHECK(next == built.track->notes.size());
}

TEST("PlaybackScoreBuilderTests/ResetsPizzicatoAtArco") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("pizz_to_arco/pizz_to_arco.mscx");
    REQUIRE(built.track);
    REQUIRE(built.track->notes.size() == 4u);
    for (loia::usize i = 0; i < built.track->notes.size(); ++i) {
        INFO("{}", i);
        const auto &note = built.track->notes[i];
        CHECK(note.group_timestamp == i * quarter_at_120);
        const auto articulations = built.track->note_articulations(note).value();
        REQUIRE(articulations.size() == (i == 0 ? 2u : 1u));
        CHECK(contains_articulation(articulations, i < 2 ? ArticulationType::PIZZICATO : ArticulationType::STANDARD));
        if (i == 0) CHECK(contains_articulation(articulations, ArticulationType::STACCATISSIMO));
    }
}

TEST("PlaybackScoreBuilderTests/ResolvesSparseDynamicsAcrossHairpins") {
    PlaybackScoreBuilderTests fx;
    const auto built = fx.build_fixture("dynamics/dynamics.mscx");
    REQUIRE(built.track);
    REQUIRE(!built.track->dynamic_layers.empty());
    const auto curve = built.track->layer_points(built.track->dynamic_layers.front()).value();
    REQUIRE(!curve.empty());
    CHECK(curve.size() < 10u);
    const auto level_at = [&](timestamp_t time) { return dynamic_level_from_normalized(evaluate_curve_at(curve, time)); };
    const auto piano = dynamic_level_from_type(mpe::DynamicType::P);
    const auto forte = dynamic_level_from_type(mpe::DynamicType::F);
    const auto pianissimo = dynamic_level_from_type(mpe::DynamicType::PP);
    CHECK(level_at(0) == piano);
    CHECK(level_at(4 * quarter_at_120) == piano);
    CHECK(level_at(8 * quarter_at_120) == forte);
    CHECK(level_at(12 * quarter_at_120) == forte);
    CHECK_NEAR(level_at(16 * quarter_at_120 - quarter_at_120 / 480), forte + dynamic_level_step, 1);
    CHECK(level_at(16 * quarter_at_120) == pianissimo);
    CHECK(curve.back().at == 16 * quarter_at_120);
}

TEST("PlaybackScoreBuilderTests/ResolvesSetupDataForMultiInstrumentScore") {
    PlaybackScoreBuilderTests fx;
    const auto score = read_model_fixture("playback_setup_instruments/playback_setup_instruments.mscx");
    REQUIRE(score);
    REQUIRE(score->parts().size() == 12u);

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

    const auto playback_res = PlaybackScoreBuilder{fx.profiles_}.build(score.get());
    REQUIRE(playback_res.has_value());
    const auto &playback = *playback_res;
    for (const Part *part : score->parts()) {
        for (const auto &pair : part->instruments()) {
            const loia::String &instrument_id = pair.second->id();
            const TrackEvents *track = playback.find({part->id(), instrument_id});
            REQUIRE(track, "{}", instrument_id.c_str());
            CHECK(track->setup == expected_setup_data.at(instrument_id), "{}", instrument_id.c_str());
        }
    }
}

TEST("PlaybackScoreBuilderTests/FallsBackToStandardArticulationWhenUnsupported") {
    PlaybackScoreBuilderTests fx;
    const auto score = read_model_fixture("wrong_articulations/wrong_articulations.mscx");
    REQUIRE(score);
    REQUIRE(score->parts().size() == 2u);
    REQUIRE(score->parts()[0]->instrument_id() == "winds");
    REQUIRE(score->parts()[1]->instrument_id() == "voice");

    auto standard_only_profile = loia::make_arc<ArticulationsProfile>();
    standard_only_profile->set_pattern(ArticulationType::STANDARD, (*fx.profile_)->pattern(ArticulationType::STANDARD));
    muse::mpe::ArticulationProfileBundle standard_only_bundle;
    standard_only_bundle.profiles.fill(standard_only_profile);

    const auto playback_res = PlaybackScoreBuilder{standard_only_bundle}.build(score.get());
    REQUIRE(playback_res.has_value());
    const auto &playback = *playback_res;
    const Part *const checked_parts[] = {score->parts()[0], score->parts()[1]};
    for (const Part *part : checked_parts) {
        const loia::String instrument_id_str = part->instrument_id();
        const char *instrument_id = instrument_id_str.c_str();
        const TrackEvents *track = playback.find({part->id(), instrument_id_str});
        REQUIRE(track, "{}", instrument_id);
        REQUIRE(track->notes.size() == 8u, "{}", instrument_id);
        for (const NoteRecord &note : track->notes) {
            const auto articulations = track->note_articulations(note).value();
            REQUIRE(articulations.size() == 1u, "{}", instrument_id);
            CHECK(articulations.front().type == ArticulationType::STANDARD, "{}", instrument_id);
            CHECK(note.actual_duration > 0, "{}", instrument_id);
        }
    }
}

TEST("PlaybackScoreBuilderTests/RendersFixtureNotesAndOptionalMetronome") {
    PlaybackScoreBuilderTests fx;
    for (const auto &[path, metronome] : builder_fixtures()) {
        const DeletePtr<MasterScore> score(ScoreRW::read_score(path));
        REQUIRE(score, "{}", path.c_str());
        score->init_automation();
        PlaybackScoreBuilder builder{fx.profiles_};
        builder.metronome_enabled = metronome;
        const auto flat_res = builder.build(score.get());
        REQUIRE(flat_res.has_value(), "{}", path.c_str());
        const auto &flat = *flat_res;

        const auto *clicks = flat.find(playback_metronome_track_id());
        REQUIRE(clicks, "{}", path.c_str());
        CHECK(clicks->notes.size() == (metronome ? 6u * 5u : 0u), "{}", path.c_str());
        loia::usize notes = 0;
        for (const auto &[id, track] : flat.tracks)
            if (id != playback_metronome_track_id()) notes += track.notes.size();
        CHECK(notes > 0u, "{}", path.c_str());
    }
}

TEST("PlaybackScoreBuilderTests/BuilderCarriesDistinctPresets") {
    PlaybackScoreBuilderTests fx;
    const loia::String fixture =
        muse::text_ops::from_utf8(ENGRAVING_TESTS_DATA_ROOT) + "/../../../tests/data/playback_dod/cold_preset.mscx";
    const DeletePtr<MasterScore> score(ScoreRW::read_score(fixture, true));
    REQUIRE(score);
    score->init_automation();
    const auto flat_res = PlaybackScoreBuilder{fx.profiles_}.build(score.get());
    REQUIRE(flat_res.has_value());
    const auto &flat = *flat_res;

    const TrackEvents *track = first_part_track(flat, *score);
    REQUIRE(track);
    loia::Vec<loia::String> presets;
    bool text = false, syllable = false;
    for (const ColdEvent &cold : track->cold) {
        if (const auto *preset = loia::get_if<SoundPresetChangeEvent>(&cold.event)) presets.push_back(preset->code);
        text = text || loia::holds_alternative<TextArticulationEvent>(cold.event);
        syllable = syllable || (loia::holds_alternative<SyllableEvent>(cold.event) && cold.group_timestamp == 0);
    }
    REQUIRE(presets.size() >= 3u);
    CHECK(presets[0] == loia::String("Engrave.Preset.Δ1"));
    CHECK(presets[1] == loia::String("Second.Preset"));
    CHECK(presets.back() == loia::String("Third.Preset"));
    CHECK(text);
    CHECK(syllable);
    REQUIRE(!track->notes.empty());
    CHECK(track->notes.front().seq > track->cold.front().seq);
}

TEST("PlaybackScoreBuilderTests/BuilderPollsAndClearsTheCheckpoint") {
    PlaybackScoreBuilderTests fx;
    const auto score = read_model_fixture("spanners/spanners.mscx");
    REQUIRE(score);
    const PlaybackScoreBuilder builder{fx.profiles_};

    loia::u64 built_polls = 0;
    const auto count_poll = [&] {
        ++built_polls;
        return false;
    };
    auto flat_res = builder.build(score.get(), count_poll);
    REQUIRE(flat_res.has_value());
    auto &flat = *flat_res;
    const auto polls_before_release = built_polls;
    CHECK(flat.release());
    CHECK(built_polls == polls_before_release);
    CHECK(built_polls > 50u);

    loia::u64 polls = 0;
    const auto cancelled = builder.build(score.get(), [&] { return ++polls == 50; });
    REQUIRE(!cancelled.has_value());
    CHECK(cancelled.error().kind == PlaybackBuildError::Kind::Cancelled);
}

TEST("PlaybackScoreBuilderTests/BuilderReturnsNoTracksForNullScore") {
    PlaybackScoreBuilderTests fx;
    const auto built = PlaybackScoreBuilder{fx.profiles_}.build(nullptr);
    REQUIRE(built.has_value());
    CHECK(built->tracks.empty());
}

TEST("PlaybackScoreBuilderTests/RendererEmitsEmptyGroupsAndAppendsToExistingKeys") {
    PlaybackScoreBuilderTests fx;
    const auto score = read_model_fixture("repeat_range/repeat_range.mscx");
    REQUIRE(score);
    Segment *segment = score->first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(segment);
    const Chord *chord = nullptr;
    for (EngravingItem *item : segment->elist()) {
        if (item && item->is_chord()) {
            chord = to_chord(item);
            break;
        }
    }
    REQUIRE(chord);
    DeletePtr<Chord> empty_chord(Factory::create_chord(segment));
    empty_chord->set_track(chord->track());
    REQUIRE(empty_chord->notes().empty());

    PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());
    const PlaybackEventsRenderer renderer;
    const dynamic_level_t level = dynamic_level_from_type(mpe::DynamicType::MF);

    TrackEvents events;
    FreezeProgress progress;
    renderer.render(empty_chord.get(), 1000, 2000, level, ctx, fx.profile_, events, progress);
    REQUIRE(events.empty_groups.size() == 1u);
    CHECK(events.empty_groups.front().group_timestamp == 1000);
    CHECK(events.empty_groups.front().seq == 0u);
    CHECK(events.notes.empty());

    renderer.render(chord, 1000, 2000, level, ctx, fx.profile_, events, progress);
    renderer.render(chord, 1000, 3000, level, ctx, fx.profile_, events, progress);
    const loia::usize chord_size = chord->notes().size();
    REQUIRE(events.notes.size() == 2 * chord_size);
    for (loia::usize i = 0; i < events.notes.size(); ++i) {
        CHECK(events.notes[i].group_timestamp == 1000);
        CHECK(events.notes[i].seq == i + 1);
        CHECK(events.notes[i].nominal_duration == (i < chord_size ? 2000 : 3000));
    }

    Harmony harmony(segment);
    harmony.set_track(chord->track());
    harmony.set_harmony(loia::String("C"));
    REQUIRE(harmony.is_realizable());
    harmony.realized_harmony().set_dirty(false);
    REQUIRE(harmony.get_realized_harmony().notes().empty());
    const loia::usize previous_notes = events.notes.size();
    renderer.render_chord_symbol(&harmony, 0, fx.profile_, ctx, events, progress);
    REQUIRE(events.empty_groups.size() == 2u);
    CHECK(events.empty_groups.back().group_timestamp == 0);
    CHECK(events.empty_groups.back().seq == previous_notes + 1);
    CHECK(events.notes.size() == previous_notes);
}

namespace mu::engraving {
struct PlaybackContextReleaseTestAccess {
    static void populate(PlaybackContext &context, int count) {
        auto &syllables = context.syllables_by_track_[0];
        for (int i = 0; i < count; ++i) syllables.emplace(i, SyllableEvent{loia::String("s")});
    }

    static loia::usize size(const PlaybackContext &context) {
        loia::usize total = 0;
        for (const auto &[track, syllables] : context.syllables_by_track_) total += syllables.size();
        return total;
    }
};
} // namespace mu::engraving

TEST("FlatPlaybackStoreTests/ReleaseDrainsMultiChunkAndFinishesAfterCancellation") {
    for (const loia::usize cancel_at : loia::Array<loia::usize, 2>{{0, 2}}) {
        PlaybackScore score;
        score.context = loia::make_arc<PlaybackContext>(nullptr);
        PlaybackContextReleaseTestAccess::populate(**score.context, 5000);
        const loia::Weak<PlaybackContext> owner = (*score.context).downgrade();
        auto &events = score.track({1, loia::String("test")});
        for (int i = 0; i < 5000; ++i) events.cold.push_back({i, static_cast<loia::u32>(i), SyllableEvent{loia::String("s")}});

        loia::usize previous = 10000, polls = 0;
        const auto release = [&] {
            return score.release([&] {
                const loia::usize current = (score.context ? PlaybackContextReleaseTestAccess::size(**score.context) : 0) +
                                            (score.tracks.empty() ? 0 : score.tracks.front().second.cold.size());
                CHECK(previous - current <= 4096u);
                previous = current;
                ++polls;
                return cancel_at != 0 && polls == cancel_at;
            });
        };
        if (cancel_at) {
            CHECK(!release());
            CHECK(polls == cancel_at);
        } else {
            CHECK(release());
            CHECK(polls >= 3u);
        }
        CHECK(score.tracks.empty());
        CHECK(!score.context);
        CHECK(owner.expired());
    }

    // PlaybackPartData::~PlaybackPartData drains in polled strides without aborting on cancellation.
    loia::usize polls = 0;
    {
        const auto checkpoint = [&] { return ++polls == 2u; };
        PlaybackPartData data(checkpoint);
        for (int i = 0; i < 5000; ++i) data.syllables[i].push_back(SyllableEvent{loia::String("s")});
    }
    CHECK(polls == 2u);
}
