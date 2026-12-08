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

#include <gtest/gtest.h>
#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/optional.h>
#include <loia/utility.h>

#include "engraving/dom/guitarbend.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/playback/renderers/bendsrenderer.h"
#include "engraving/playback/renderingcontext.h"
#include "engraving/playback/utils/expressionutils.h"
#include "mpe/tests/utils/articulationutils.h"
#include "utils/scorerw.h"

using namespace mu::engraving;
using namespace muse;
using namespace muse::mpe;

static constexpr duration_t quarter_note_duration = 500000; // 4/4 at 120 BPM
static constexpr track_idx_t bends_track = staff2track(0);
static constexpr track_idx_t dives_track = staff2track(2);

struct EngravingBendsRendererTests : ::testing::Test {
protected:
    using CurvePoints = std::initializer_list<loia::Pair<duration_percentage_t, pitch_level_t>>;

    struct BendExpect {
        loia::Optional<pitch_level_t> pitch = loia::nullopt;
        loia::Optional<timestamp_t> timestamp = loia::nullopt;
        loia::Optional<duration_t> duration = loia::nullopt;
        loia::Optional<duration_t> multibend_duration = loia::nullopt;
        bool multibend_at_note_tick = false;
        bool require_distortion = false;
    };

    static void SetUpTestSuite() {
        s_score = ScoreRW::read_score("playback/playbackeventsrenderer_data/guitar_bends/guitar_bends.mscx");
        ASSERT_TRUE(s_score);
        ASSERT_EQ(s_score->parts().size(), 2u);
        ASSERT_EQ(s_score->nstaves(), 3u);

        s_playback_ctx = loia::make_arc<PlaybackContext>(s_score);
        const TrackRange track_range = s_score->parts().front()->track_range();
        ASSERT_TRUE((*s_playback_ctx)->update(track_range.start_track, track_range.end_track, 0, s_score->end_tick().ticks()).has_value());

        s_profile = loia::make_arc<ArticulationsProfile>();
        for (const ArticulationType type : {ArticulationType::STANDARD, ArticulationType::MULTIBEND, ArticulationType::PRE_APPOGGIATURA,
                                            ArticulationType::POST_APPOGGIATURA, ArticulationType::DISTORTION}) {
            (*s_profile)->set_pattern(type, build_test_articulation_pattern());
        }
    }

    static void TearDownTestSuite() {
        delete s_score;
        s_score = nullptr;
        s_playback_ctx.reset();
        s_profile.reset();
    }

    static ArticulationPattern build_test_articulation_pattern() {
        ArticulationPatternSegment blank_segment(ArrangementPattern(hundred_percent, 0),
                                                 PitchPattern(ArticulationMap::expected_size, ten_percent, 0),
                                                 ExpressionPattern(ArticulationMap::expected_size, ten_percent, 0));
        ArticulationPattern pattern;
        pattern.emplace(0, loia::move(blank_segment));
        return pattern;
    }

    static PitchCurve make_curve(CurvePoints points) {
        PitchCurve curve;
        for (const auto &[at, value] : points) {
            curve.emplace(at, value);
        }
        return curve;
    }

    static RenderingContext build_context(const Chord *chord, int tick_offset = 0) {
        return build_rendering_ctx(chord, tick_offset, s_profile, s_playback_ctx);
    }

    static const Chord *find_chord(int tick, track_idx_t track) {
        for (const MeasureBase *mb = s_score->first(); mb; mb = mb->next()) {
            if (mb->is_measure()) {
                if (const Chord *chord = to_measure(mb)->find_chord(Fraction::from_ticks(tick), track)) {
                    return chord;
                }
            }
        }
        return nullptr;
    }

    static void expect_bend(const Note *note, const RenderingContext &ctx, CurvePoints curve, const BendExpect &exp,
                            TrackEvents *out_events = nullptr) {
        TrackEvents events;
        FreezeProgress progress;
        BendsRenderer::render(note, ctx, NoteEmitter{events, ctx.nominal_timestamp, progress});
        ASSERT_EQ(events.notes.size(), 1u);

        const NoteRecord &event = events.notes.front();
        if (exp.pitch) EXPECT_EQ(event.nominal_pitch_level, *exp.pitch);
        if (exp.timestamp) EXPECT_EQ(event.actual_timestamp, *exp.timestamp);
        if (exp.duration) EXPECT_EQ(event.actual_duration, *exp.duration);
        EXPECT_TRUE(tests::curve_matches(events.pitch_curve(event).value(), make_curve(curve)));

        const auto articulations = events.note_articulations(event).value();
        if (exp.multibend_duration) {
            auto it = loia::find_if(articulations.begin(), articulations.end(),
                                    [](const ArticulationRecord &rec) noexcept { return rec.type == ArticulationType::MULTIBEND; });
            ASSERT_NE(it, articulations.end());
            EXPECT_EQ(it->timestamp,
                      exp.multibend_at_note_tick ? timestamp_from_ticks(s_score, note->tick().ticks()) : event.actual_timestamp);
            EXPECT_EQ(it->overall_duration, *exp.multibend_duration);
        }
        if (exp.require_distortion) EXPECT_TRUE(contains_articulation(articulations, ArticulationType::DISTORTION));
        if (out_events) *out_events = loia::move(events);
    }

    static void expect_single_note_bend(int tick, track_idx_t track, CurvePoints curve, const BendExpect &exp) {
        const Chord *chord = find_chord(tick, track);
        ASSERT_TRUE(chord);
        ASSERT_EQ(chord->notes().size(), 1u);
        expect_bend(chord->notes().front(), build_context(chord), curve, exp);
    }

    static Score *s_score;
    static PlaybackContextPtr s_playback_ctx;
    static ArticulationsProfilePtr s_profile;
};

Score *EngravingBendsRendererTests::s_score = nullptr;
PlaybackContextPtr EngravingBendsRendererTests::s_playback_ctx = loia::nullopt;
ArticulationsProfilePtr EngravingBendsRendererTests::s_profile = loia::nullopt;

// F3 -> G3 -> F3 -> G3 (appoggiatura) -> A3 -> hold A3 -> G3 -> A3 (grace after) -> G3 (grace after)
TEST_F(EngravingBendsRendererTests, Multibend) {
    const Chord *start_chord = find_chord(480, bends_track);
    ASSERT_TRUE(start_chord);
    ASSERT_EQ(start_chord->notes().size(), 1u);
    const Note *start_note = start_chord->notes().front();
    EXPECT_TRUE(BendsRenderer::is_multibend_part(start_note));

    // A multibend remains one sounding note across its pitch changes (see MuseScore#28645 for after-grace curve points).
    expect_bend(start_note, build_context(start_chord),
                {{0, 0}, {1600, 100}, {3300, 0}, {5000, 100}, {5800, 200}, {8300, 100}, {9100, 200}, {9500, 100}},
                {.pitch = pitch_level(PitchClass::F, 3),
                 .timestamp = quarter_note_duration,
                 .duration = quarter_note_duration * 6,
                 .multibend_duration = quarter_note_duration * 6,
                 .require_distortion = true});

    // Subsequent notes in the bend chain must not emit duplicate events.
    const GuitarBend *bend = start_note->bend_for();
    ASSERT_TRUE(bend);
    FreezeProgress progress;
    while (bend) {
        const Note *note = bend->end_note();
        ASSERT_TRUE(note);
        EXPECT_TRUE(BendsRenderer::is_multibend_part(note));
        RenderingContext ctx = build_context(note->chord());
        TrackEvents events;
        BendsRenderer::render(note, ctx, NoteEmitter{events, ctx.nominal_timestamp, progress});
        EXPECT_TRUE(events.notes.empty());
        bend = note->bend_for();
    }
}

TEST_F(EngravingBendsRendererTests, MultipleBendsOnOneChord) {
    const Chord *chord = find_chord(3840, bends_track);
    ASSERT_TRUE(chord);
    ASSERT_EQ(chord->notes().size(), 3u);

    RenderingContext ctx = build_context(chord);
    TrackEvents events;
    FreezeProgress progress;
    for (const Note *note : chord->notes()) {
        BendsRenderer::render(note, ctx, NoteEmitter{events, ctx.nominal_timestamp, progress});
    }
    ASSERT_EQ(events.notes.size(), 3u);

    const PitchCurve expected_bend = make_curve({{0, 0}, {5000, 100}});
    EXPECT_EQ(events.notes[0].nominal_pitch_level, pitch_level(PitchClass::D, 3));
    EXPECT_TRUE(tests::curve_matches(events.pitch_curve(events.notes[0]).value(), expected_bend));
    EXPECT_EQ(events.notes[1].nominal_pitch_level, pitch_level(PitchClass::G, 3));
    EXPECT_TRUE(tests::curve_matches(events.pitch_curve(events.notes[1]).value(), expected_bend));
    EXPECT_EQ(events.notes[2].nominal_pitch_level, pitch_level(PitchClass::C, 4));
    EXPECT_FALSE(tests::curve_matches(events.pitch_curve(events.notes[2]).value(), expected_bend));
}

// Pre-bend grace note (G3->A3) is unplayable; only the principal note (A3 -> hold -> release to G3) renders.
TEST_F(EngravingBendsRendererTests, PreBend) {
    const Chord *chord = find_chord(5760, bends_track);
    ASSERT_TRUE(chord);
    ASSERT_EQ(chord->grace_notes_before().size(), 1u);
    const Chord *grace_chord = chord->grace_notes_before().front();
    ASSERT_EQ(grace_chord->notes().size(), 1u);
    const Note *grace_note = grace_chord->notes().front();
    ASSERT_TRUE(grace_note->is_pre_bend_or_dive_start());

    ASSERT_EQ(chord->notes().size(), 1u);
    const Note *principal = chord->notes().front();
    ASSERT_TRUE(principal->bend_back());
    ASSERT_EQ(principal->bend_back()->start_note(), grace_note);

    RenderingContext ctx = build_context(chord);
    TrackEvents grace_events;
    FreezeProgress progress;
    BendsRenderer::render(grace_note, ctx, NoteEmitter{grace_events, ctx.nominal_timestamp, progress});
    EXPECT_TRUE(grace_events.notes.empty());

    expect_bend(principal, ctx, {{0, 0}, {3300, 0}, {6600, -100}},
                {.pitch = pitch_level(PitchClass::A, 3), .duration = quarter_note_duration * 3});
}

TEST_F(EngravingBendsRendererTests, SlightBend) {
    expect_single_note_bend(
        7680, bends_track, {{0, 0}, {10000, 25}},
        {.pitch = pitch_level(PitchClass::A, 3), .multibend_duration = quarter_note_duration, .multibend_at_note_tick = true});
}

TEST_F(EngravingBendsRendererTests, Multibend_CustomTimeOffsets) {
    const Chord *start_chord = find_chord(9600, bends_track);
    ASSERT_TRUE(start_chord);
    ASSERT_EQ(start_chord->grace_notes_before().size(), 1u);
    const Chord *grace_chord = start_chord->grace_notes_before().front();
    ASSERT_EQ(grace_chord->notes().size(), 1u);

    expect_bend(grace_chord->notes().front(), build_context(start_chord),
                {{0, 0}, {400, 0}, {1200, 50}, {2450, 50}, {3300, 250}, {4125, 250}, {4950, 150}}, {.duration = quarter_note_duration * 3});
}

// Regression for MuseScore#21345: bend starting from a tied note.
TEST_F(EngravingBendsRendererTests, BendOnTiedNotes) {
    const Chord *chord = find_chord(11520, bends_track);
    ASSERT_TRUE(chord);
    ASSERT_EQ(chord->notes().size(), 1u);
    const Note *note = chord->notes().front();
    ASSERT_TRUE(note->tie_for());
    ASSERT_FALSE(note->tie_back());
    EXPECT_TRUE(BendsRenderer::is_multibend_part(note));

    auto profile = loia::make_arc<ArticulationsProfile>(**s_profile);
    auto pattern = build_test_articulation_pattern();
    auto tail = pattern.begin()->second;
    constexpr auto bend_level = dynamic_level_from_type(mpe::DynamicType::MF);
    tail.expression_pattern = tests::create_simple_expression_pattern(bend_level);
    pattern.emplace(hundred_percent, tail);
    profile->set_pattern(ArticulationType::MULTIBEND, pattern);
    ArticulationPatternSegment distortion;
    distortion.arrangement_pattern.duration_factor_value = hundred_percent;
    ArticulationPattern distortion_pattern;
    distortion_pattern.emplace(0, loia::move(distortion));
    profile->set_pattern(ArticulationType::DISTORTION, loia::move(distortion_pattern));
    RenderingContext ctx = build_rendering_ctx(chord, 0, profile, s_playback_ctx);

    TrackEvents events;
    expect_bend(note, ctx, {{0, 0}, {3300, 0}, {6600, 100}},
                {.pitch = pitch_level(PitchClass::A, 3),
                 .timestamp = ctx.nominal_timestamp,
                 .duration = quarter_note_duration * 3,
                 .multibend_duration = quarter_note_duration * 3},
                &events);

    const NoteRecord &event = events.notes.front();
    EXPECT_EQ(event.group_timestamp, ctx.nominal_timestamp);
    EXPECT_EQ(event.nominal_timestamp, ctx.nominal_timestamp);
    EXPECT_EQ(event.nominal_dynamic_level, dynamic_level_from_type(mpe::DynamicType::NATURAL));
    EXPECT_EQ(max_amplitude_level(events.expression_curve(event).value()), bend_level);

    ArticulationMap window;
    window.emplace(ArticulationType::MULTIBEND,
                   ArticulationAppliedData({ArticulationType::MULTIBEND, profile->pattern_ptr(ArticulationType::MULTIBEND), 100, 200}, 0,
                                           hundred_percent));
    update_articulation_boundaries(ArticulationType::MULTIBEND, 150, 100, window);
    const auto &applied = window.at(ArticulationType::MULTIBEND);
    EXPECT_EQ(applied.occupied_from_value, 2500);
    EXPECT_EQ(applied.occupied_to_value, 7500);
    EXPECT_EQ(window.average_max_amplitude_level(), bend_level);
}

TEST_F(EngravingBendsRendererTests, Dip) {
    expect_single_note_bend(
        480, dives_track, {{0, 0}, {800, -50}, {1600, 0}, {3300, 0}, {4100, -50}, {5000, 0}},
        {.pitch = pitch_level(PitchClass::A, 3), .multibend_duration = quarter_note_duration * 3, .multibend_at_note_tick = true});
}

TEST_F(EngravingBendsRendererTests, Scoop) {
    expect_single_note_bend(
        1920, dives_track, {{0, -50}, {2500, 0}},
        {.pitch = pitch_level(PitchClass::B, 3), .multibend_duration = quarter_note_duration, .multibend_at_note_tick = true});
}
