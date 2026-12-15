// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.initializer_list;
import engrave.engraving.types;
import loia.test;
import muse.global;
import muse.mpe;
import muse.audio;
import engrave.engraving.dom;
import engrave.engraving.editing;
import engrave.engraving.playback;
import engrave.engraving.test_utils;
import muse.mpe.test_utils;

using namespace engrave::score;
using namespace engrave::base;
using namespace engrave::base::mpe;
using namespace engrave::base::audio::synth;

namespace {
constexpr duration_t quarter_note_duration = 500000; // 4/4 at 120 BPM

ArticulationPattern pattern_with(PitchPattern pitch, ExpressionPattern expression) {
    ArticulationPattern pattern;
    pattern.emplace(
        0, ArticulationPatternSegment(tests::create_arrangement_pattern(hundred_percent, 0), loia::move(pitch), loia::move(expression)));
    return pattern;
}

ArticulationPattern blank_pattern() { return pattern_with(PitchPattern(), ExpressionPattern()); }

ArticulationPattern zero_pattern() {
    return pattern_with(PitchPattern(ArticulationMap::expected_size, ten_percent, 0),
                        ExpressionPattern(ArticulationMap::expected_size, ten_percent, 0));
}

ArticulationsProfilePtr make_profile(loia::InitList<ArticulationType> types, const ArticulationPattern &pat = blank_pattern()) {
    ArticulationsProfilePtr profile = loia::make_arc<ArticulationsProfile>();
    for (const ArticulationType type : types) {
        (*profile)->set_pattern(type, pat);
    }
    return profile;
}

PlaybackContextPtr make_context(const Score *score, bool update_first_part = false) {
    PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score);
    if (update_first_part) {
        const TrackRange range = score->parts().front()->track_range();
        CHECK((*ctx)->update(range.start_track, range.end_track, 0, score->end_tick().ticks()).has_value());
    }
    return ctx;
}

TrackEvents render_chord(const Chord *chord, const ArticulationsProfilePtr &profile, const PlaybackContextPtr &ctx) {
    TrackEvents result;
    FreezeProgress progress;
    PlaybackEventsRenderer renderer;
    renderer.render(chord, 0, profile, ctx, result, progress);
    return result;
}

void add_articulation(ArticulationMap &map, const ArticulationType type, ArticulationPattern pattern, const timestamp_t timestamp,
                      const duration_t duration) {
    map.emplace(type, ArticulationAppliedData(
                          ArticulationMeta(type, loia::make_arc<const ArticulationPattern>(loia::move(pattern)), timestamp, duration), 0,
                          hundred_percent));
}

struct TimelineSequencer : FluidSequencer {
    using FluidSequencer::main_stream_events_;
};

void load_sequencer(TimelineSequencer &sequencer, const TrackEvents &track, const bool use_dynamic_events) {
    sequencer.init(track.setup, loia::nullopt, use_dynamic_events, k_fluid_channel_count);
    CHECK(sequencer.load(track).has_value());
}

loia::Vec<const midi::Event *> midi_events_at(const TimelineSequencer &sequencer, const timestamp_t timestamp,
                                              const midi::Event::Opcode opcode) {
    loia::Vec<const midi::Event *> result;
    for (const auto &entry : sequencer.main_stream_events_.events) {
        if (entry.timestamp == timestamp && entry.event.opcode() == opcode) {
            result.push_back(&entry.event);
        }
    }
    return result;
}

const Chord *find_chord(const Score *score, const int tick, const track_idx_t track) {
    for (const MeasureBase *mb = score->first(); mb; mb = mb->next()) {
        if (mb->is_measure()) {
            if (const Chord *chord = to_measure(mb)->find_chord(Fraction::from_ticks(tick), track)) {
                return chord;
            }
        }
    }
    return nullptr;
}

void add_grace(Score *score, const Chord *chord, const int pitch, const NoteType type, const int ticks) {
    score->mutation_session()->begin();
    score->set_grace_note(const_cast<Chord *>(chord), pitch, type, ticks);
    score->mutation_session()->end();
}

ArticulationMap chord_articulations(const Chord *chord, const ArticulationsProfilePtr &profile, const PlaybackContextPtr &playback_ctx) {
    RenderingContext ctx = build_rendering_ctx(chord, 0, profile, playback_ctx);
    ChordArticulationsParser::build_chord_articulation_map(chord, ctx, ctx.common_articulations);
    return ctx.common_articulations;
}

struct MixedBeforeExpect {
    bool with_after = false;
    loia::usize expected_after = 0;
    pitch_level_t acciaccatura_pitch = 0;
    pitch_level_t appoggiatura_pitch = 0;
    timestamp_t principal_start = 0;
    duration_t principal_duration = 0;
};

void verify_mixed_before_group(const Score *score, const Chord *chord, const MixedBeforeExpect &exp) {
    mpe::ArticulationProfilesRepository repository(*engrave::base::io::file_system());
    const ArticulationsProfilePtr profile = repository.default_profile(ArticulationFamily::KEYBOARDS);
    REQUIRE(profile);
    const ArrangementPattern &acciaccatura = (*profile)->pattern(ArticulationType::ACCIACCATURA).cbegin()->second.arrangement_pattern;
    REQUIRE(acciaccatura.timestamp_offset_value == -2500);
    if (exp.with_after) {
        REQUIRE((*profile)->contains(ArticulationType::PRE_APPOGGIATURA));
        REQUIRE((*profile)->contains(ArticulationType::POST_APPOGGIATURA));
        REQUIRE(acciaccatura.duration_factor_value == 12000);
    }

    const PlaybackContextPtr playback_ctx = make_context(score);
    const ArticulationMap articulations = chord_articulations(chord, profile, playback_ctx);
    REQUIRE(articulations.contains(ArticulationType::PRE_APPOGGIATURA));
    REQUIRE(articulations.contains(ArticulationType::ACCIACCATURA));
    REQUIRE(articulations.contains(ArticulationType::POST_APPOGGIATURA) == exp.with_after);
    REQUIRE(select_grace_type(articulations) == ArticulationType::PRE_APPOGGIATURA);

    const TrackEvents result = render_chord(chord, profile, playback_ctx);
    REQUIRE(result.notes.size() == 3u + exp.expected_after);

    const NoteRecord *principal = nullptr;
    loia::Vec<const NoteRecord *> before, after;
    for (const NoteRecord &note : result.notes) {
        const pitch_level_t pitch = note.nominal_pitch_level;
        if (pitch == pitch_level(PitchClass::F, 4)) {
            principal = &note;
        } else if (pitch == exp.appoggiatura_pitch || pitch == exp.acciaccatura_pitch) {
            before.push_back(&note);
        } else {
            after.push_back(&note);
        }
    }
    REQUIRE(principal);
    REQUIRE(before.size() == 2u);
    REQUIRE(after.size() == exp.expected_after);

    const NoteRecord &p = *principal;
    CHECK(p.nominal_timestamp == exp.principal_start);
    CHECK(p.nominal_duration == exp.principal_duration);
    CHECK(p.actual_timestamp == p.nominal_timestamp);
    CHECK(!contains_articulation(result.note_articulations(p).value(), ArticulationType::PRE_APPOGGIATURA));
    CHECK(!contains_articulation(result.note_articulations(p).value(), ArticulationType::ACCIACCATURA));
    if (exp.with_after) {
        CHECK(!contains_articulation(result.note_articulations(p).value(), ArticulationType::POST_APPOGGIATURA));
    }

    duration_t nominal_sum = 0;
    for (const NoteRecord *note : before) {
        const bool is_acciaccatura = note->nominal_pitch_level == exp.acciaccatura_pitch;
        const auto arts = result.note_articulations(*note).value();
        CHECK(contains_articulation(arts, is_acciaccatura ? ArticulationType::ACCIACCATURA : ArticulationType::PRE_APPOGGIATURA));
        CHECK(!contains_articulation(arts, is_acciaccatura ? ArticulationType::PRE_APPOGGIATURA : ArticulationType::ACCIACCATURA));
        if (exp.with_after) {
            CHECK(!contains_articulation(arts, ArticulationType::POST_APPOGGIATURA));
            CHECK(note->actual_timestamp < p.actual_timestamp);
        }
        CHECK(note->actual_timestamp + note->actual_duration <= p.actual_timestamp);
        nominal_sum += note->nominal_duration;
    }
    if (!exp.with_after) {
        CHECK(nominal_sum == exp.principal_start);
    }

    for (const NoteRecord *note : after) {
        const auto arts = result.note_articulations(*note).value();
        CHECK(contains_articulation(arts, ArticulationType::POST_APPOGGIATURA));
        CHECK(!contains_articulation(arts, ArticulationType::PRE_APPOGGIATURA));
        CHECK(!contains_articulation(arts, ArticulationType::ACCIACCATURA));
        CHECK(note->actual_timestamp >= p.actual_timestamp + p.actual_duration);
        CHECK(note->actual_timestamp + note->actual_duration <= quarter_note_duration);
    }
}
} // namespace

TEST("EngravingArticulationPrecedenceTests/GraceSelectionTable") {
    const ArticulationType grace_types[] = {ArticulationType::PRE_APPOGGIATURA, ArticulationType::ACCIACCATURA,
                                            ArticulationType::POST_APPOGGIATURA};

    // Every non-empty combination, with an unrelated articulation that must never be selected.
    for (unsigned mask = 1; mask < 8; ++mask) {
        ArticulationMap articulations;
        add_articulation(articulations, ArticulationType::STANDARD, blank_pattern(), 0, quarter_note_duration);
        ArticulationType expected = ArticulationType::UNDEFINED;
        for (unsigned bit = 0; bit < 3; ++bit) {
            if (mask & (1u << bit)) {
                add_articulation(articulations, grace_types[bit], blank_pattern(), 0, quarter_note_duration);
                if (expected == ArticulationType::UNDEFINED) {
                    expected = grace_types[bit];
                }
            }
        }
        CHECK(select_grace_type(articulations) == expected, "mask {}", mask);
    }

    ArticulationMap no_graces;
    add_articulation(no_graces, ArticulationType::STANDARD, blank_pattern(), 0, quarter_note_duration);
    CHECK(select_grace_type(no_graces) == ArticulationType::UNDEFINED);
}

// A principal with graces before and after renders both groups, scaled proportionally to at most half the principal.
TEST("EngravingArticulationPrecedenceTests/GraceBeforeAndAfterOneChord") {
    struct Case {
        const char *score;
        NoteType before_type;
        int before_ticks;
        ArticulationType expected;
        pitch_level_t after_pitch;
        duration_t before, after;
    };

    const char *simple = "playback/playbackeventsrenderer_data/single_note_appoggiatura_post/single_note_appoggiatura_post.mscx";
    const char *compound = "playback/playbackmodel_data/metronome_6_4_with_repeat/metronome_6_4_with_repeat.mscx";
    const Case cases[] = {
        {simple, NoteType::APPOGGIATURA, Constants::division / 2, ArticulationType::PRE_APPOGGIATURA, pitch_level(PitchClass::G, 4), 125000,
         125000},
        {simple, NoteType::ACCIACCATURA, Constants::division / 2, ArticulationType::ACCIACCATURA, pitch_level(PitchClass::G, 4), 27778,
         222222},
        {compound, NoteType::GRACE4, Constants::division, ArticulationType::PRE_APPOGGIATURA, pitch_level(PitchClass::B, 4), 142857,
         107143},
    };

    const ArticulationsProfilePtr profile =
        make_profile({ArticulationType::PRE_APPOGGIATURA, ArticulationType::ACCIACCATURA, ArticulationType::POST_APPOGGIATURA});

    for (const Case &c : cases) {
        DeletePtr<MasterScore> score(ScoreRW::read_score(c.score));
        REQUIRE(score);
        const Chord *chord = find_chord(score.get(), 0, 0);
        REQUIRE(chord);
        REQUIRE(chord->notes().front()->pitch() == 65);
        add_grace(score.get(), chord, 69, c.before_type, c.before_ticks);
        if (chord->grace_notes_after().empty()) {
            add_grace(score.get(), chord, 71, NoteType::GRACE8_AFTER, Constants::division / 2);
        }
        REQUIRE(chord->grace_notes_before().size() == 1u);
        REQUIRE(chord->grace_notes_after().size() == 1u);

        const PlaybackContextPtr playback_ctx = make_context(score.get());
        const ArticulationMap articulations = chord_articulations(chord, profile, playback_ctx);
        REQUIRE(articulations.contains(c.expected));
        REQUIRE(articulations.contains(ArticulationType::POST_APPOGGIATURA));
        CHECK(select_grace_type(articulations) == c.expected);
        REQUIRE(build_rendering_ctx(chord, 0, profile, playback_ctx).nominal_duration == quarter_note_duration);

        const TrackEvents result = render_chord(chord, profile, playback_ctx);
        const auto &notes = result.notes;
        REQUIRE(notes.size() == 3u);
        CHECK(c.before + c.after == quarter_note_duration / 2);
        CHECK(notes[0].nominal_pitch_level == pitch_level(PitchClass::A, 4));
        CHECK(notes[0].nominal_timestamp == 0);
        CHECK(notes[0].nominal_duration == c.before);
        CHECK(notes[1].nominal_pitch_level == pitch_level(PitchClass::F, 4));
        CHECK(notes[1].nominal_timestamp == c.before);
        CHECK(notes[1].nominal_duration == quarter_note_duration - c.before - c.after);
        CHECK(notes[2].nominal_pitch_level == c.after_pitch);
        CHECK(notes[2].nominal_timestamp == quarter_note_duration - c.after);
        CHECK(notes[2].nominal_duration == c.after);
    }
}

// Bent principal with a grace before and bent graces after: the after-graces' bend segments get scaled durations.
TEST("EngravingArticulationPrecedenceTests/GraceBeforeAndAfterInMultibend") {
    DeletePtr<MasterScore> score(ScoreRW::read_score("playback/playbackeventsrenderer_data/guitar_bends/guitar_bends.mscx"));
    REQUIRE(score);

    const Chord *principal = find_chord(score.get(), 2880, 0);
    REQUIRE(principal);
    REQUIRE(principal->notes().front()->pitch() == 55);
    REQUIRE(principal->grace_notes_after().size() == 2u);
    REQUIRE(principal->notes().front()->bend_for());
    REQUIRE(principal->grace_notes_before().empty());
    add_grace(score.get(), principal, 59, NoteType::APPOGGIATURA, Constants::division / 2);
    REQUIRE(principal->grace_notes_before().size() == 1u);

    const ArticulationsProfilePtr profile =
        make_profile({ArticulationType::STANDARD, ArticulationType::MULTIBEND, ArticulationType::PRE_APPOGGIATURA,
                      ArticulationType::POST_APPOGGIATURA, ArticulationType::DISTORTION},
                     zero_pattern());
    const PlaybackContextPtr playback_ctx = make_context(score.get(), /*update_first_part*/ true);

    RenderingContext principal_ctx = build_rendering_ctx(principal, 0, profile, playback_ctx);
    ChordArticulationsParser::build_chord_articulation_map(principal, principal_ctx, principal_ctx.common_articulations);
    REQUIRE(principal_ctx.common_articulations.contains(ArticulationType::PRE_APPOGGIATURA));
    REQUIRE(principal_ctx.common_articulations.contains(ArticulationType::POST_APPOGGIATURA));
    REQUIRE(select_grace_type(principal_ctx.common_articulations) == ArticulationType::PRE_APPOGGIATURA);

    // Before 250 ms and after 250 ms scale to 125 + 125; after-graces split 62.5 ms each.
    const timestamp_t start = principal_ctx.nominal_timestamp;
    const GraceChordCtx grace_ctx = GraceChordCtx::build_ctx(principal, ArticulationType::PRE_APPOGGIATURA, principal_ctx);
    CHECK(grace_ctx.principal_chord_ctx.nominal_timestamp == start + 125000);
    CHECK(grace_ctx.principal_chord_ctx.nominal_duration == 250000);
    REQUIRE(grace_ctx.grace_chord_ctx_list.size() == 1u);
    CHECK(grace_ctx.grace_chord_ctx_list[0].second.nominal_timestamp == start);
    CHECK(grace_ctx.grace_chord_ctx_list[0].second.nominal_duration == 125000);
    REQUIRE(grace_ctx.after_grace_chord_ctx_list.size() == 2u);
    CHECK(grace_ctx.after_grace_chord_ctx_list[0].second.nominal_timestamp == start + 375000);
    CHECK(grace_ctx.after_grace_chord_ctx_list[0].second.nominal_duration == 62500);
    CHECK(grace_ctx.after_grace_chord_ctx_list[1].second.nominal_timestamp == start + 437500);
    CHECK(grace_ctx.after_grace_chord_ctx_list[1].second.nominal_duration == 62500);

    const Chord *start_chord = find_chord(score.get(), 480, 0);
    REQUIRE(start_chord);
    TrackEvents events;
    FreezeProgress progress;
    const auto ctx = build_rendering_ctx(start_chord, 0, profile, playback_ctx);
    BendsRenderer::render(start_chord->notes().front(), ctx, NoteEmitter{events, ctx.nominal_timestamp, progress});

    REQUIRE(events.notes.size() == 1u);
    PitchCurve expected_pitch_curve;
    for (const auto &[at, val] : loia::InitList<loia::Pair<duration_percentage_t, pitch_level_t>>{
             {0, 0}, {1600, 100}, {3300, 0}, {5000, 100}, {5800, 200}, {8700, 100}, {9500, 200}, {9700, 100}}) {
        expected_pitch_curve.emplace(at, val);
    }
    CHECK(tests::curve_matches(events.pitch_curve(events.notes.front()).value(), expected_pitch_curve));
}

// Program choice: technique wins over timbre, channel allocation order, and STANDARD / override bypasses.
TEST("EngravingArticulationPrecedenceTests/ProgramChoice") {
    const auto make_typed_track = [](loia::InitList<ArticulationType> types) {
        ArticulationMap articulations;
        for (const ArticulationType type : types) {
            add_articulation(articulations, type, blank_pattern(), 0, quarter_note_duration);
        }
        articulations.pre_calculate_average_data();
        TrackEvents track;
        FreezeProgress progress;
        emit_note(track, 0, {0, quarter_note_duration, 0, 0, pitch_level(PitchClass::C, 4)}, articulations, {}, progress);
        return track;
    };
    const auto resolve = [](ChannelMap &channels, const TrackEvents &track) {
        const auto &note = track.notes.front();
        return channels.resolve_channel_for_event(note, track.note_articulations(note).value());
    };
    auto subs = [](auto... items) {
        const SoundSubCategory arr[] = {items...};
        return SoundSubCategories::from_span(arr);
    };

    struct Case {
        PlaybackSetupData setup;
        ArticulationType technique;
        ArticulationType timbre;
    };

    const Case cases[] = {
        {PlaybackSetupData(SoundId::GUITAR, SoundCategory::STRINGS, subs(SoundSubCategory::ELECTRIC, SoundSubCategory::PLUCKED)),
         ArticulationType::HARMONIC, ArticulationType::DISTORTION},
        {PlaybackSetupData(SoundId::VIOLIN, SoundCategory::STRINGS, subs(SoundSubCategory::ORCHESTRAL)), ArticulationType::PIZZICATO,
         ArticulationType::MUTE},
    };

    for (const Case &c : cases) {
        const ArticulationMapping &mapping = articulation_sounds(c.setup);
        REQUIRE(mapping.contains(c.technique));
        REQUIRE(mapping.contains(c.timbre));
        REQUIRE(mapping.at(c.technique) != mapping.at(c.timbre));

        loia::Vec<loia::Pair<midi::channel_t, midi::Program>> added;
        ChannelMap channels;
        channels.on_channel_added = [&added](const midi::channel_t channel, const midi::Program &program) {
            added.push_back({channel, program});
        };
        channels.init(c.setup, loia::nullopt, 16);
        REQUIRE(channels.channel_count() == 1u);

        const TrackEvents both = make_typed_track({c.timbre, c.technique});
        const auto articulations = both.note_articulations(both.notes.front()).value();
        REQUIRE(articulations.size() == 2u);
        CHECK(channels.select_program_articulation(articulations) == c.technique);

        CHECK(resolve(channels, both) == 1);
        REQUIRE(added.size() == 2u);
        CHECK(added[1] == (loia::Pair<midi::channel_t, midi::Program>{midi::channel_t(1), mapping.at(c.technique)}));

        CHECK(resolve(channels, make_typed_track({c.timbre})) == 2);
        REQUIRE(added.size() == 3u);
        CHECK(added[2] == (loia::Pair<midi::channel_t, midi::Program>{midi::channel_t(2), mapping.at(c.timbre)}));
        CHECK(resolve(channels, make_typed_track({c.technique, c.timbre})) == 1);
        CHECK(channels.channel_count() == 3u);

        CHECK(resolve(channels, make_typed_track({ArticulationType::STANDARD, c.technique, c.timbre})) == 0);

        ChannelMap overridden;
        overridden.init(c.setup, midi::Program(0, 5), 16);
        CHECK(resolve(overridden, both) == 0);
        CHECK(overridden.channel_count() == 1u);
    }
}

TEST("EngravingArticulationPrecedenceTests/GhostDeadAndVelocityBounds") {
    for (const bool dynamic : {false, true}) {
        const auto velocity = [&](NoteAttack attack, float scale = 1.f) {
            ArticulationMap articulations;
            add_articulation(articulations, ArticulationType::STANDARD, blank_pattern(), 0, quarter_note_duration);
            articulations.pre_calculate_average_data();
            TrackEvents track;
            track.setup = PlaybackSetupData(SoundId::PIANO, SoundCategory::KEYBOARDS, {}, dynamic);
            FreezeProgress progress;
            NoteEmitInput note{
                0, quarter_note_duration, 0, 0, pitch_level(PitchClass::C, 4), dynamic_level_from_type(mpe::DynamicType::NATURAL), 2.0};
            note.attack = attack;
            emit_note(track, 0, note, articulations, {}, progress);
            CHECK(track.notes.size() == 1u);
            if (track.notes.empty()) return -1;
            auto &record = track.notes.front();
            record.velocity_scale *= scale;
            if (attack == NoteAttack::DEAD) CHECK(record.actual_duration < record.nominal_duration);
            TimelineSequencer sequencer;
            load_sequencer(sequencer, track, dynamic);
            const auto events = midi_events_at(sequencer, 0, midi::Event::Opcode::NOTE_ON);
            CHECK(events.size() == 1u);
            if (events.empty()) return -1;
            return static_cast<int>(events.front()->velocity7());
        };
        const int normal = velocity(NoteAttack::NORMAL);
        CHECK_NEAR(velocity(NoteAttack::GHOST), normal * 0.5, 1.0);
        CHECK_NEAR(velocity(NoteAttack::DEAD), normal * 0.6, 1.0);
        CHECK(velocity(NoteAttack::NORMAL, 0.f) == 1);
        CHECK(velocity(NoteAttack::NORMAL, 4.f) == 127);
    }
}

// Averaging fallback when no articulation has a meaningful dynamic: the lowest enum type's curve is used.
TEST("EngravingArticulationPrecedenceTests/NaturalFallback") {
    const ArticulationPattern empty_curve = blank_pattern();
    const ArticulationPattern natural_curve = pattern_with(
        PitchPattern(), ExpressionPattern(ArticulationMap::expected_size, ten_percent, dynamic_level_from_type(mpe::DynamicType::NATURAL)));
    REQUIRE(empty_curve.cbegin()->second.expression_pattern.dynamic_offset_map.empty());
    REQUIRE(natural_curve.cbegin()->second.expression_pattern.max_amplitude_level() == dynamic_level_from_type(mpe::DynamicType::NATURAL));

    struct Case {
        const ArticulationPattern &staccato;
        const ArticulationPattern &tenuto;
        bool expect_empty;
    };

    const Case cases[] = {{empty_curve, natural_curve, true}, {natural_curve, empty_curve, false}};
    loia::Vec<midi::velocity_t> velocities_without_snd;

    for (const Case &c : cases) {
        ArticulationMap articulations;
        add_articulation(articulations, ArticulationType::STACCATO, c.staccato, 0, quarter_note_duration);
        add_articulation(articulations, ArticulationType::TENUTO, c.tenuto, 0, quarter_note_duration);
        articulations.pre_calculate_average_data();
        constexpr NoteEmitInput note{
            0, quarter_note_duration, 0, 0, pitch_level(PitchClass::C, 4), dynamic_level_from_type(mpe::DynamicType::NATURAL), 2.0};
        TrackEvents track;
        FreezeProgress progress;
        emit_note(track, 0, note, articulations, {}, progress);
        REQUIRE(track.notes.size() == 1u);
        REQUIRE(track.note_articulations(track.notes.front()).value().size() == 2u);

        CHECK(articulations.average_dynamic_offset_map().empty() == c.expect_empty);
        CHECK(articulations.average_max_amplitude_level() == (c.expect_empty ? 0 : dynamic_level_from_type(mpe::DynamicType::NATURAL)));
        CHECK(track.expression_curve(track.notes.front()).value().empty() == c.expect_empty);

        for (const bool single_note_dynamics : {true, false}) {
            track.setup = PlaybackSetupData(SoundId::PIANO, SoundCategory::KEYBOARDS, {}, single_note_dynamics);
            TimelineSequencer sequencer;
            load_sequencer(sequencer, track, single_note_dynamics);
            const auto note_on = midi_events_at(sequencer, 0, midi::Event::Opcode::NOTE_ON);
            REQUIRE(note_on.size() == 1u);
            if (single_note_dynamics) {
                CHECK(note_on.front()->velocity7() == (c.expect_empty ? 64 : 127));
            } else {
                velocities_without_snd.push_back(note_on.front()->velocity16());
            }
        }
    }

    REQUIRE(velocities_without_snd.size() == 2u);
    CHECK(velocities_without_snd[0] == velocities_without_snd[1]);
}

// Overlapping bends emit in ascending type order, so the higher enum type's event wins on a timestamp collision.
TEST("EngravingArticulationPrecedenceTests/OverlappingBendResetCollision") {
    constexpr timestamp_t collision = quarter_note_duration;
    constexpr CurvePoint curve[]{{0, 0}, {fifty_percent, 100}, {hundred_percent, 100}};

    for (const bool short_is_lower : {true, false}) {
        const ArticulationType short_bend = short_is_lower ? ArticulationType::FALL : ArticulationType::MULTIBEND;
        const ArticulationType long_bend = short_is_lower ? ArticulationType::MULTIBEND : ArticulationType::FALL;
        REQUIRE(ArticulationType::FALL < ArticulationType::MULTIBEND);

        ArticulationMap articulations;
        add_articulation(articulations, short_bend, blank_pattern(), 0, collision);
        add_articulation(articulations, long_bend, blank_pattern(), 0, 2 * collision);
        articulations.pre_calculate_average_data();
        constexpr NoteEmitInput note{
            0, 2 * collision, 0, 0, pitch_level(PitchClass::C, 4), dynamic_level_from_type(mpe::DynamicType::NATURAL), 2.0};
        REQUIRE(bend_supported_types.contains(short_bend));
        REQUIRE(bend_supported_types.contains(long_bend));
        REQUIRE(articulations.at(short_bend).meta.timestamp + articulations.at(short_bend).meta.overall_duration == collision);
        REQUIRE(articulations.at(long_bend).meta.overall_duration * fifty_percent / hundred_percent == collision);

        TrackEvents track;
        track.setup = PlaybackSetupData(SoundId::PIANO, SoundCategory::KEYBOARDS);
        FreezeProgress progress;
        emit_note(track, 0, note, articulations, curve, progress);
        TimelineSequencer sequencer;
        load_sequencer(sequencer, track, false);

        const auto bends = midi_events_at(sequencer, collision, midi::Event::Opcode::PITCH_BEND);
        REQUIRE(bends.size() == 2u);
        if (short_is_lower) {
            CHECK(bends[0]->data() == 8192);
            CHECK(bends[1]->data() != 8192);
        } else {
            CHECK(bends[0]->data() != 8192);
            CHECK(bends[1]->data() == 8192);
        }
    }
}

// Arpeggios take precedence over tremolo and ornament even though both have lower enum values.
TEST("EngravingArticulationPrecedenceTests/ArpeggioOverOrnamentAndTremolo") {
    const ArticulationsProfilePtr profile =
        make_profile({ArticulationType::ARPEGGIO, ArticulationType::TRILL, ArticulationType::TREMOLO16TH});

    for (const bool tremolo : {false, true}) {
        DeletePtr<MasterScore> score(ScoreRW::read_score("playback/playbackeventsrenderer_data/chord_arpeggio/chord_arpeggio.mscx"));
        REQUIRE(score);
        Chord *chord = const_cast<Chord *>(find_chord(score.get(), 0, 0));
        REQUIRE(chord);
        REQUIRE(chord->arpeggio());

        score->mutation_session()->begin();
        if (tremolo) {
            TremoloSingleChord *t = Factory::create_tremolo_single_chord(chord);
            t->set_tremolo_type(TremoloType::R16);
            t->set_track(chord->track());
            t->set_ownership_parent(chord);
            score->add_element_linked(t);
        } else {
            Ornament *trill = Factory::create_ornament(chord);
            trill->set_sym_id(SymId::ORNAMENT_TRILL);
            trill->set_track(chord->track());
            trill->set_ownership_parent(chord);
            score->add_element_linked(trill);
        }
        score->mutation_session()->end();

        const ArticulationType other = tremolo ? ArticulationType::TREMOLO16TH : ArticulationType::TRILL;
        REQUIRE(tremolo == (chord->tremolo_single_chord() != nullptr));

        const PlaybackContextPtr playback_ctx = make_context(score.get());
        const ArticulationMap articulations = chord_articulations(chord, profile, playback_ctx);
        REQUIRE(articulations.contains(ArticulationType::ARPEGGIO));
        REQUIRE(articulations.contains(other));
        REQUIRE(other < ArticulationType::ARPEGGIO);

        const TrackEvents result = render_chord(chord, profile, playback_ctx);
        constexpr duration_t sixteenth = quarter_note_duration / 4;
        const pitch_level_t pitches[] = {pitch_level(PitchClass::F, 4), pitch_level(PitchClass::A, 4), pitch_level(PitchClass::C, 5)};
        REQUIRE(result.notes.size() == 3u, "{}", (tremolo ? "tremolo" : "trill"));
        for (loia::usize i = 0; i < 3; ++i) {
            CHECK(result.notes[i].nominal_pitch_level == pitches[i]);
            CHECK(result.notes[i].nominal_timestamp == static_cast<timestamp_t>(i) * (sixteenth / 3));
        }
    }
}

// Mixed before-group (appoggiatura + acciaccatura) with after-graces on the real keyboard profile:
// 2 x 31.25 ms before + 250 ms after scales to 50 + 200 ms.
TEST("EngravingArticulationPrecedenceTests/MixedBeforeGroupWithDefaultProfile") {
    DeletePtr<MasterScore> score(
        ScoreRW::read_score("playback/playbackeventsrenderer_data/single_note_appoggiatura_post/single_note_appoggiatura_post.mscx"));
    REQUIRE(score);
    const Chord *chord = find_chord(score.get(), 0, 0);
    REQUIRE(chord);
    add_grace(score.get(), chord, 69, NoteType::APPOGGIATURA, Constants::division / 2);
    add_grace(score.get(), chord, 71, NoteType::ACCIACCATURA, Constants::division / 2);
    add_grace(score.get(), chord, 64, NoteType::GRACE8_AFTER, Constants::division / 2);
    add_grace(score.get(), chord, 62, NoteType::GRACE8_AFTER, Constants::division / 2);
    REQUIRE(chord->grace_notes_before().size() == 2u);
    REQUIRE(chord->grace_notes_after().size() == 3u);

    verify_mixed_before_group(score.get(), chord,
                              {.with_after = true,
                               .expected_after = 3,
                               .acciaccatura_pitch = pitch_level(PitchClass::B, 4),
                               .appoggiatura_pitch = pitch_level(PitchClass::A, 4),
                               .principal_start = 50000,
                               .principal_duration = 250000});
}

// Rounded grace durations fill each group's budget exactly, with no zero-duration member.
TEST("EngravingArticulationPrecedenceTests/GraceGroupBudgetRounding") {
    struct Case {
        NoteType before_type;
        loia::Vec<int> after_ticks;
        duration_t before, after;

        Case(NoteType type, loia::InitList<int> ticks, duration_t b, duration_t a)
            : before_type(type), after_ticks(ticks.begin(), ticks.end()), before(b), after(a) {}
    };

    const Case cases[] = {
        {NoteType::APPOGGIATURA, {Constants::division / 2, Constants::division / 2}, 50000, 200000},
        {NoteType::ACCIACCATURA, {Constants::division / 4, Constants::division / 8}, 27778, 222222},
    };
    const ArticulationsProfilePtr profile =
        make_profile({ArticulationType::PRE_APPOGGIATURA, ArticulationType::ACCIACCATURA, ArticulationType::POST_APPOGGIATURA});

    for (const Case &c : cases) {
        DeletePtr<MasterScore> score(
            ScoreRW::read_score("playback/playbackeventsrenderer_data/single_note_appoggiatura_post/single_note_appoggiatura_post.mscx"));
        REQUIRE(score);
        const Chord *chord = find_chord(score.get(), 0, 0);
        REQUIRE(chord);
        add_grace(score.get(), chord, 69, c.before_type, Constants::division / 2);
        if (c.before_type == NoteType::APPOGGIATURA) {
            add_grace(score.get(), chord, 71, NoteType::ACCIACCATURA, Constants::division / 2);
        }
        for (const int ticks : c.after_ticks) {
            add_grace(score.get(), chord, 64,
                      ticks == Constants::division / 2 ? NoteType::GRACE8_AFTER :
                      ticks == Constants::division / 4 ? NoteType::GRACE16_AFTER :
                                                         NoteType::GRACE32_AFTER,
                      ticks);
        }
        REQUIRE(chord->grace_notes_after().size() == 1u + c.after_ticks.size());

        const PlaybackContextPtr playback_ctx = make_context(score.get());
        RenderingContext ctx = build_rendering_ctx(chord, 0, profile, playback_ctx);
        ChordArticulationsParser::build_chord_articulation_map(chord, ctx, ctx.common_articulations);
        const GraceChordCtx grace_ctx = GraceChordCtx::build_ctx(chord, select_grace_type(ctx.common_articulations), ctx);

        duration_t before_sum = 0;
        timestamp_t expected_start = 0;
        for (const auto &pair : grace_ctx.grace_chord_ctx_list) {
            CHECK(pair.second.nominal_timestamp == expected_start);
            CHECK(pair.second.nominal_duration > 0);
            expected_start += pair.second.nominal_duration;
            before_sum += pair.second.nominal_duration;
        }
        CHECK(before_sum == c.before);
        CHECK(grace_ctx.principal_chord_ctx.nominal_timestamp == c.before);

        duration_t after_sum = 0;
        expected_start = quarter_note_duration - c.after;
        REQUIRE(grace_ctx.after_grace_chord_ctx_list.size() == 1u + c.after_ticks.size());
        for (const auto &pair : grace_ctx.after_grace_chord_ctx_list) {
            CHECK(pair.second.nominal_timestamp == expected_start);
            CHECK(pair.second.nominal_duration > 0);
            expected_start += pair.second.nominal_duration;
            after_sum += pair.second.nominal_duration;
        }
        CHECK(after_sum == c.after);
        CHECK(expected_start == quarter_note_duration);
        CHECK(grace_ctx.principal_chord_ctx.nominal_timestamp + grace_ctx.principal_chord_ctx.nominal_duration ==
              quarter_note_duration - c.after);
    }
}

// A multibend starting on a grace bend must not pass its PRE marker to later chords in the chain.
TEST("EngravingArticulationPrecedenceTests/MultibendInheritedGraceMarker") {
    const ArticulationsProfilePtr profile =
        make_profile({ArticulationType::STANDARD, ArticulationType::MULTIBEND, ArticulationType::PRE_APPOGGIATURA,
                      ArticulationType::ACCIACCATURA, ArticulationType::POST_APPOGGIATURA},
                     zero_pattern());

    for (const bool after_only : {true, false}) {
        DeletePtr<MasterScore> score(
            ScoreRW::read_score("playback/playbackmodel_data/metronome_6_4_with_repeat/metronome_6_4_with_repeat.mscx"));
        REQUIRE(score);
        Chord *first = const_cast<Chord *>(find_chord(score.get(), 0, 0));
        Chord *second = const_cast<Chord *>(find_chord(score.get(), Constants::division, 0));
        REQUIRE((first && second));
        Note *second_note = second->notes().front();
        second_note->set_pitch(67);
        second_note->set_tpc_from_pitch();

        score->mutation_session()->begin();
        REQUIRE(score->add_guitar_bend(GuitarBendType::GRACE_NOTE_BEND, first->notes().front(), nullptr));
        score->mutation_session()->end();
        score->mutation_session()->begin();
        REQUIRE(score->add_guitar_bend(GuitarBendType::BEND, first->notes().front(), second_note));
        score->mutation_session()->end();

        if (after_only) {
            add_grace(score.get(), second, 69, NoteType::GRACE8_AFTER, Constants::division / 2);
            add_grace(score.get(), second, 67, NoteType::GRACE8_AFTER, Constants::division / 2);
        } else {
            add_grace(score.get(), second, 69, NoteType::ACCIACCATURA, Constants::division / 2);
        }

        const PlaybackContextPtr playback_ctx = make_context(score.get(), /*update_first_part*/ true);
        REQUIRE(first->grace_notes_before().size() == 1u);
        REQUIRE(first->grace_notes_before().front()->notes().front()->is_grace_bend_start());
        REQUIRE(chord_articulations(first, profile, playback_ctx).contains(ArticulationType::PRE_APPOGGIATURA));
        const ArticulationMap later = chord_articulations(second, profile, playback_ctx);
        REQUIRE(!later.contains(ArticulationType::PRE_APPOGGIATURA));
        REQUIRE(later.contains(ArticulationType::POST_APPOGGIATURA) == after_only);
        REQUIRE(later.contains(ArticulationType::ACCIACCATURA) == !after_only);
        REQUIRE(build_rendering_ctx(second, 0, profile, playback_ctx).time_signature_fraction.is_compound());

        const TrackEvents result = render_chord(first, profile, playback_ctx);
        const NoteRecord *bend = nullptr;
        for (const NoteRecord &note : result.notes) {
            if (contains_articulation(result.note_articulations(note).value(), ArticulationType::MULTIBEND)) {
                bend = &note;
            }
        }
        REQUIRE(bend);

        if (after_only) {
            // Compound after-only rule takes 2/3 of the quarter (333,333 us), so G4 ends at 666,667 us.
            CHECK(bend->actual_timestamp + bend->actual_duration == 666667);
        } else {
            // G4 is delayed by its own acciaccatura (31.25 ms), arriving at 531,250 us (53%) of the 1 s bend.
            CHECK(bend->actual_timestamp + bend->actual_duration == 1000000);
            const auto curve = result.pitch_curve(*bend).value();
            const auto point = loia::find_if(curve.begin(), curve.end(), [](const CurvePoint &p) noexcept { return p.at == 5300; });
            REQUIRE(point != curve.end());
            CHECK(point->value == 150);
        }
    }
}

// Mixed before-group with no after-graces: the principal must not keep the acciaccatura marker (-25% offset).
TEST("EngravingArticulationPrecedenceTests/MixedBeforeGroupWithoutAfterGraces") {
    DeletePtr<MasterScore> score(
        ScoreRW::read_score("playback/playbackeventsrenderer_data/single_note_acciaccatura/single_note_acciaccatura.mscx"));
    REQUIRE(score);
    const Chord *chord = find_chord(score.get(), 0, 0);
    REQUIRE(chord);
    REQUIRE(chord->grace_notes_before().size() == 1u);
    add_grace(score.get(), chord, 69, NoteType::APPOGGIATURA, Constants::division / 2);
    REQUIRE(chord->grace_notes_before().size() == 2u);
    REQUIRE(chord->grace_notes_after().empty());

    verify_mixed_before_group(score.get(), chord,
                              {.with_after = false,
                               .expected_after = 0,
                               .acciaccatura_pitch = pitch_level(PitchClass::G, 4),
                               .appoggiatura_pitch = pitch_level(PitchClass::A, 4),
                               .principal_start = 62500,
                               .principal_duration = quarter_note_duration - 62500});
}
