/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

#include <memory>

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/initializer_list.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/test.h>
#include <loia/vec.h>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/part.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tremolosinglechord.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/playback/playbackeventsrenderer.h"
#include "mpe/tests/utils/articulationutils.h"
#include "utils/scorerw.h"

using namespace mu::engraving;
using namespace muse;
using namespace muse::mpe;

namespace {
const loia::String k_data_dir("playback/playbackeventsrenderer_data/");
constexpr duration_t k_quarter = 500000; // 4/4 at 120 BPM
constexpr duration_t k_quaver = k_quarter / 2;
constexpr duration_t k_semiquaver = k_quaver / 2;
constexpr duration_t k_demisemiquaver = k_quarter / 8;
constexpr duration_t k_half = k_quarter * 2;
constexpr duration_t k_whole = k_quarter * 4;

struct ExpectedNote {
    loia::Optional<timestamp_t> timestamp = loia::nullopt;
    loia::Optional<duration_t> duration = loia::nullopt;
    pitch_level_t pitch = 0;
    loia::Optional<ArticulationType> articulation = loia::nullopt;
};

struct ExpectedTimedNote {
    timestamp_t timestamp = 0;
    duration_t duration = 0;
    loia::Optional<pitch_level_t> pitch = loia::nullopt;
};
} // namespace

struct EngravingPlaybackEventsRendererTests {
    EngravingPlaybackEventsRendererTests() {
        dummy_pattern_segment_.arrangement_pattern = tests::create_arrangement_pattern(hundred_percent, 0);
        dummy_pattern_segment_.pitch_pattern = tests::create_simple_pitch_pattern(0);
        dummy_pattern_segment_.expression_pattern =
            tests::create_simple_expression_pattern(dynamic_level_from_type(mpe::DynamicType::NATURAL));
        dummy_pattern_.emplace(0, dummy_pattern_segment_);
        default_profile_ = loia::make_arc<ArticulationsProfile>();
    }

    void reset_profile(loia::Span<const ArticulationType> types) {
        default_profile_ = loia::make_arc<ArticulationsProfile>();
        for (const ArticulationType type : types) {
            (*default_profile_)->set_pattern(type, dummy_pattern_);
        }
    }

    void reset_profile(loia::InitList<ArticulationType> types) {
        reset_profile(loia::Span<const ArticulationType>(types.begin(), types.end()));
    }

    static std::unique_ptr<MasterScore> read_score(const char *rel_path) {
        return std::unique_ptr<MasterScore>(ScoreRW::read_score(k_data_dir + rel_path));
    }

    static const ChordRest *first_chord_rest(const Score *score) {
        const Measure *m = score->first_measure();
        if (!m) return nullptr;
        const Segment *seg = m->segments().first_cr_segment();
        return seg ? seg->next_chord_rest(0) : nullptr;
    }

    static const Chord *find_chord(const Score *score, int tick, track_idx_t track = 0) {
        for (const MeasureBase *mb = score->first(); mb; mb = mb->next()) {
            if (mb->is_measure()) {
                if (const Chord *chord = to_measure(mb)->find_chord(Fraction::from_ticks(tick), track)) {
                    return chord;
                }
            }
        }
        return nullptr;
    }

    void render(const EngravingItem *item, int tick_offset, const PlaybackContextPtr &ctx, TrackEvents &track) const {
        FreezeProgress progress;
        renderer_.render(item, tick_offset, default_profile_, ctx, track, progress);
    }

    TrackEvents render_first_chord(const char *rel_path, loia::Span<const ArticulationType> profile_types) {
        reset_profile(profile_types);
        const auto score = read_score(rel_path);
        CHECK(score, "{}", rel_path);
        TrackEvents result;
        if (!score) return result;
        const ChordRest *chord = first_chord_rest(score.get());
        CHECK(chord, "{}", rel_path);
        if (!chord) return result;
        render(chord, 0, loia::make_arc<PlaybackContext>(score.get()), result);
        return result;
    }

    TrackEvents render_first_chord(const char *rel_path, loia::InitList<ArticulationType> profile_types) {
        return render_first_chord(rel_path, loia::Span<const ArticulationType>(profile_types.begin(), profile_types.end()));
    }

    TrackEvents render_all_chords(const Score *score, const PlaybackContextPtr &ctx, bool with_repeats) const {
        TrackEvents result;
        auto render_measure = [&](const Measure *m, int tick_offset) {
            for (const Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
                const EngravingItem *el = s->element(0);
                if (el && el->is_chord()) {
                    render(to_chord(el), tick_offset, ctx, result);
                }
            }
        };
        if (with_repeats) {
            for (const RepeatSegment *repeat : score->repeat_list()) {
                const int tick_offset = repeat->utick - repeat->tick;
                for (const Measure *m : repeat->measure_list()) {
                    render_measure(m, tick_offset);
                }
            }
        } else {
            for (const Measure *m = score->first_measure(); m; m = m->next_measure()) {
                render_measure(m, 0);
            }
        }
        return result;
    }

    static loia::Vec<loia::Span<const NoteRecord>> note_groups(const TrackEvents &track, bool allow_empty = false) {
        CHECK(track.empty_groups.empty());
        loia::Vec<loia::Span<const NoteRecord>> groups;
        loia::Span<const NoteRecord> notes{track.notes.data(), track.notes.size()};
        while (!notes.empty()) {
            const timestamp_t timestamp = notes.front().group_timestamp;
            const auto end = loia::find_if(notes.begin(), notes.end(),
                                           [timestamp](const NoteRecord &note) noexcept { return note.group_timestamp != timestamp; });
            groups.emplace_back(notes.begin(), end);
            notes = notes.subspan(groups.back().size());
        }
        loia::sort(groups.begin(), groups.end(),
                   [](const auto &lhs, const auto &rhs) noexcept { return lhs.front().group_timestamp < rhs.front().group_timestamp; });
        for (loia::usize i = 1; i < groups.size(); ++i) {
            CHECK(groups[i - 1].front().group_timestamp != groups[i].front().group_timestamp);
        }
        if (!allow_empty) {
            CHECK(!groups.empty());
        }
        return groups;
    }

    static void expect_group_notes(const TrackEvents &result, loia::Span<const ExpectedNote> expected) {
        for (const auto group : note_groups(result)) {
            REQUIRE(group.size() == expected.size());
            for (loia::usize i = 0; i < group.size(); ++i) {
                const NoteRecord &note = group[i];
                if (expected[i].articulation) {
                    CHECK(result.note_articulations(note).value().size() == 1u);
                    CHECK(contains_articulation(result.note_articulations(note).value(), *expected[i].articulation));
                }
                if (expected[i].duration) {
                    CHECK(note.nominal_duration == *expected[i].duration);
                }
                if (expected[i].timestamp) {
                    CHECK(note.nominal_timestamp == *expected[i].timestamp);
                }
                CHECK(note.nominal_pitch_level == expected[i].pitch);
            }
        }
    }

    static void expect_group_notes(const TrackEvents &result, loia::InitList<ExpectedNote> expected) {
        expect_group_notes(result, loia::Span<const ExpectedNote>(expected.begin(), expected.end()));
    }

    static void expect_timed_sequence(const TrackEvents &result, loia::InitList<ExpectedTimedNote> expected) {
        CHECK(!result.notes.empty());
        const loia::Span<const ExpectedTimedNote> list(expected.begin(), expected.end());
        loia::usize idx = 0;
        for (const auto group : note_groups(result)) {
            for (const NoteRecord &note : group) {
                REQUIRE(idx < list.size());
                CHECK(note.group_timestamp == list[idx].timestamp);
                CHECK(note.actual_timestamp == list[idx].timestamp);
                CHECK(note.actual_duration == list[idx].duration);
                if (list[idx].pitch) {
                    CHECK(note.nominal_pitch_level == *list[idx].pitch);
                }
                ++idx;
            }
        }
        CHECK(idx == list.size());
    }

    ArticulationsProfilePtr default_profile_ = loia::nullopt;
    ArticulationPattern dummy_pattern_;
    ArticulationPatternSegment dummy_pattern_segment_;
    PlaybackEventsRenderer renderer_;
};

TEST("EngravingPlaybackEventsRendererTests/SingleNote_Basic") {
    EngravingPlaybackEventsRendererTests fx;

    struct Case {
        const char *file;
        loia::Vec<ArticulationType> arts;

        Case(const char *f, loia::InitList<ArticulationType> a) : file(f), arts(a.begin(), a.end()) {}
    };

    const Case cases[] = {
        {"single_note_tenuto_accent/tenuto_accent.mscx", {ArticulationType::TENUTO, ArticulationType::ACCENT}},
        {"single_note_no_articulations/no_articulations.mscx", {ArticulationType::STANDARD}},
    };

    for (const Case &c : cases) {
        INFO("{}", c.file);
        const TrackEvents result = fx.render_first_chord(c.file, c.arts);

        REQUIRE(result.notes.size() == 1u);
        const NoteRecord &event = result.notes.front();
        CHECK(event.nominal_timestamp == 0);
        CHECK(event.nominal_duration == k_quarter);
        CHECK(event.nominal_pitch_level == pitch_level(PitchClass::F, 4));
        CHECK(event.nominal_dynamic_level == dynamic_level_from_type(mpe::DynamicType::NATURAL));
        CHECK(result.note_articulations(event).value().size() == c.arts.size());
        for (const ArticulationType art : c.arts) {
            CHECK(contains_articulation(result.note_articulations(event).value(), art));
        }
    }
}

TEST("EngravingPlaybackEventsRendererTests/Ornaments_Trills") {
    EngravingPlaybackEventsRendererTests fx;
    constexpr pitch_level_t f4 = pitch_level(PitchClass::F, 4);

    // Modern trill: 8 sub-notes starting on F4 with even positions a diatonic step above.
    {
        const TrackEvents result =
            fx.render_first_chord("single_note_trill_default_tempo/single_note_trill_default_tempo.mscx", {ArticulationType::TRILL});
        for (const auto group : fx.note_groups(result)) {
            CHECK(group.size() == 8u);
            for (loia::usize i = 0; i < group.size(); ++i) {
                CHECK(result.note_articulations(group[i]).value().size() == 1u);
                CHECK(contains_articulation(result.note_articulations(group[i]).value(), ArticulationType::TRILL));
                if (i == 0) CHECK(group[i].nominal_pitch_level == f4);
                if ((i + 1) % 2 == 0) CHECK(group[i].nominal_pitch_level == f4 + 2 * pitch_level_step);
            }
        }
    }

    // Unexpandable 32nd-note trill remains 1 group.
    {
        const TrackEvents result =
            fx.render_first_chord("single_note_unexpandable_trill/single_note_unexpandable_trill.mscx", {ArticulationType::TRILL});
        CHECK(fx.note_groups(result).size() == 1u);
    }

    // Baroque trill: 10 sub-notes starting on upper neighbor, lower neighbor before last, ending on F4.
    {
        const TrackEvents result =
            fx.render_first_chord("single_note_trill_baroque/single_note_trill_baroque.mscx", {ArticulationType::TRILL_BAROQUE});
        for (const auto group : fx.note_groups(result)) {
            CHECK(group.size() == 10u);
            for (loia::usize i = 0; i < group.size(); ++i) {
                CHECK(result.note_articulations(group[i]).value().size() == 1u);
                CHECK(contains_articulation(result.note_articulations(group[i]).value(), ArticulationType::TRILL_BAROQUE));
                if (i == 0 || (i % 2 == 0 && i < group.size() - 2)) {
                    CHECK(group[i].nominal_pitch_level == f4 + 2 * pitch_level_step);
                }
                if (i == group.size() - 2) CHECK(group[i].nominal_pitch_level == f4 - pitch_level_step);
                if (i == group.size() - 1) CHECK(group[i].nominal_pitch_level == f4);
            }
        }
    }
}

TEST("EngravingPlaybackEventsRendererTests/Ornaments_TurnsAndMordents") {
    EngravingPlaybackEventsRendererTests fx;
    constexpr pitch_level_t f4 = pitch_level(PitchClass::F, 4);
    constexpr pitch_level_t plus = f4 + 2 * pitch_level_step;
    constexpr pitch_level_t minus = f4 - pitch_level_step;
    constexpr duration_t turn_sub = k_quaver / 4;
    constexpr duration_t turn_tail = 312500;
    constexpr duration_t mordent_tail = 3 * k_quarter / 4;

    struct Case {
        const char *file;
        ArticulationType art;
        loia::Vec<ExpectedNote> notes;

        Case(const char *f, ArticulationType a, loia::InitList<ExpectedNote> n) : file(f), art(a), notes(n.begin(), n.end()) {}
    };

    const Case cases[] = {
        {"single_note_regular_turn/single_note_regular_turn.mscx",
         ArticulationType::TURN,
         {{timestamp_t{0}, turn_sub, plus, ArticulationType::TURN},
          {turn_sub, turn_sub, f4, ArticulationType::TURN},
          {turn_sub * 2, turn_sub, minus, ArticulationType::TURN},
          {turn_sub * 3, turn_tail, f4, ArticulationType::TURN}}},
        {"single_note_inverted_turn/single_note_inverted_turn.mscx",
         ArticulationType::INVERTED_TURN,
         {{timestamp_t{0}, turn_sub, minus, ArticulationType::INVERTED_TURN},
          {turn_sub, turn_sub, f4, ArticulationType::INVERTED_TURN},
          {turn_sub * 2, turn_sub, plus, ArticulationType::INVERTED_TURN},
          {turn_sub * 3, turn_tail, f4, ArticulationType::INVERTED_TURN}}},
        {"single_note_inverted_turn_slash_variation/single_note_inverted_turn_slash_variation.mscx",
         ArticulationType::INVERTED_TURN,
         {{timestamp_t{0}, turn_sub, minus, ArticulationType::INVERTED_TURN},
          {turn_sub, turn_sub, f4, ArticulationType::INVERTED_TURN},
          {turn_sub * 2, turn_sub, plus, ArticulationType::INVERTED_TURN},
          {turn_sub * 3, turn_tail, f4, ArticulationType::INVERTED_TURN}}},
        {"single_note_upper_mordent/single_note_upper_mordent.mscx",
         ArticulationType::UPPER_MORDENT,
         {{timestamp_t{0}, k_demisemiquaver, f4, ArticulationType::UPPER_MORDENT},
          {k_demisemiquaver, k_demisemiquaver, plus, ArticulationType::UPPER_MORDENT},
          {k_demisemiquaver * 2, mordent_tail, f4, ArticulationType::UPPER_MORDENT}}},
        {"single_note_lower_mordent/single_note_lower_mordent.mscx",
         ArticulationType::LOWER_MORDENT,
         {{timestamp_t{0}, k_demisemiquaver, f4, ArticulationType::LOWER_MORDENT},
          {k_demisemiquaver, k_demisemiquaver, minus, ArticulationType::LOWER_MORDENT},
          {k_demisemiquaver * 2, mordent_tail, f4, ArticulationType::LOWER_MORDENT}}},
    };

    for (const Case &c : cases) {
        INFO("{}", c.file);
        fx.expect_group_notes(fx.render_first_chord(c.file, {c.art}), c.notes);
    }
}

// Regressions for MuseScore#18676 and MuseScore#27472: trill line and trill ornament on tied notes.
TEST("EngravingPlaybackEventsRendererTests/Ornaments_TiedTrills") {
    EngravingPlaybackEventsRendererTests fx;
    // Trill line covering only the middle 2 of 4 tied whole notes.
    {
        const auto score = fx.read_score("trill_line_on_tied_notes.mscx");
        REQUIRE(score);
        fx.reset_profile({ArticulationType::STANDARD, ArticulationType::TRILL});
        const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ false);

        const auto groups = fx.note_groups(result);
        REQUIRE(groups.size() == 4u);
        constexpr timestamp_t trill_start = k_whole;
        constexpr duration_t trill_dur = k_whole * 2;
        constexpr loia::usize sub_notes = 32;
        constexpr duration_t sub_dur = k_whole / sub_notes;
        loia::usize start_hits = 0, end_hits = 0;

        for (loia::usize g = 0; g < groups.size(); ++g) {
            const auto group = groups[g];
            if (g == 0 || g == 3) {
                REQUIRE(group.size() == 1u);
                CHECK(result.note_articulations(group[0]).value().size() == 1u);
                CHECK(contains_articulation(result.note_articulations(group[0]).value(), ArticulationType::STANDARD));
                CHECK(group[0].nominal_pitch_level == pitch_level(PitchClass::A, 4));
                CHECK(group[0].actual_duration == k_whole);
            } else {
                REQUIRE(group.size() == sub_notes);
                for (loia::usize i = 0; i < group.size(); ++i) {
                    const NoteRecord &note = group[i];
                    REQUIRE(result.note_articulations(note).value().size() == 1u);
                    const ArticulationRecord &art = result.note_articulations(note).value().front();
                    CHECK(art.type == ArticulationType::TRILL);
                    CHECK(art.timestamp == trill_start);
                    CHECK(art.overall_duration == trill_dur);
                    if (note.nominal_timestamp == trill_start)
                        ++start_hits;
                    else if (note.nominal_timestamp + note.nominal_duration == trill_start + trill_dur)
                        ++end_hits;
                    CHECK(note.nominal_duration == sub_dur);
                    CHECK(note.nominal_timestamp == note.group_timestamp + static_cast<duration_t>(i) * sub_dur);
                    CHECK(note.actual_timestamp == note.nominal_timestamp);
                    CHECK(note.actual_duration == sub_dur);
                }
            }
        }
        CHECK(start_hits == 1u);
        CHECK(end_hits == 1u);
    }

    // Trill ornament on 2 tied whole notes inside a repeated section.
    {
        const auto score = fx.read_score("trill_on_tied_notes.mscx");
        REQUIRE(score);
        REQUIRE(score->repeat_list().size() == 2u);
        fx.reset_profile({ArticulationType::TRILL});

        const ChordRest *cr = fx.first_chord_rest(score.get());
        REQUIRE((cr && cr->is_chord()));
        const Chord *chord = to_chord(cr);
        REQUIRE(chord->notes().size() == 1u);
        REQUIRE(chord->articulations().size() == 1u);
        REQUIRE(chord->articulations().front()->is_ornament());
        REQUIRE(to_ornament(chord->articulations().front())->sym_id() == SymId::ORNAMENT_TRILL);

        const PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());
        TrackEvents result;
        for (const RepeatSegment *repeat : score->repeat_list()) {
            fx.render(chord, repeat->utick - repeat->tick, ctx, result);
        }

        const auto groups = fx.note_groups(result);
        REQUIRE(groups.size() == 2u);
        constexpr duration_t trill_dur = k_whole * 2;
        constexpr timestamp_t expected_ts[] = {0, trill_dur};
        constexpr loia::usize sub_notes = 64;
        constexpr duration_t sub_dur = trill_dur / sub_notes;
        loia::usize start_hits = 0, end_hits = 0;

        for (loia::usize r = 0; r < groups.size(); ++r) {
            REQUIRE(groups[r].size() == sub_notes);
            for (loia::usize i = 0; i < groups[r].size(); ++i) {
                const NoteRecord &note = groups[r][i];
                REQUIRE(result.note_articulations(note).value().size() == 1u);
                const ArticulationRecord &art = result.note_articulations(note).value().front();
                CHECK(art.type == ArticulationType::TRILL);
                CHECK(art.timestamp == expected_ts[r]);
                CHECK(art.overall_duration == trill_dur);
                if (note.nominal_timestamp == expected_ts[r])
                    ++start_hits;
                else if (note.nominal_timestamp + note.nominal_duration == expected_ts[r] + trill_dur)
                    ++end_hits;
                CHECK(note.nominal_duration == sub_dur);
                CHECK(note.nominal_timestamp == note.group_timestamp + static_cast<duration_t>(i) * sub_dur);
                CHECK(note.actual_timestamp == note.nominal_timestamp);
                CHECK(note.actual_duration == sub_dur);
            }
        }
        CHECK(start_hits == 2u);
        CHECK(end_hits == 2u);
    }
}

TEST("EngravingPlaybackEventsRendererTests/Glissando_DiscreteAndContinuous") {
    EngravingPlaybackEventsRendererTests fx;
    // Discrete chromatic glissando (F4 -> B4).
    {
        const loia::usize steps = pitch_steps_count(loia::abs(pitch_level_diff(PitchClass::F, 4, PitchClass::B, 4)));
        const float step_dur = static_cast<float>(k_quarter) / steps;
        loia::Vec<ExpectedNote> expected;
        for (loia::usize i = 0; i < steps; ++i) {
            expected.push_back({timestamp_t{static_cast<int>(i * step_dur)}, duration_t{static_cast<int>(step_dur)},
                                pitch_level(PitchClass::F, 4) + static_cast<int>(i) * pitch_level_step,
                                ArticulationType::DISCRETE_GLISSANDO});
        }
        fx.expect_group_notes(
            fx.render_first_chord("two_notes_discrete_glissando/two_notes_discrete_glissando.mscx", {ArticulationType::DISCRETE_GLISSANDO}),
            expected);
    }

    // Continuous glissando in a repeated measure (MuseScore#27287).
    {
        const auto score = fx.read_score("two_notes_continuous_glissando/two_notes_continuous_glissando.mscx");
        REQUIRE(score);
        REQUIRE(score->repeat_list().size() == 2u);
        const ChordRest *chord = fx.first_chord_rest(score.get());
        REQUIRE(chord);
        fx.reset_profile({ArticulationType::CONTINUOUS_GLISSANDO});
        const PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());
        TrackEvents result;
        for (const RepeatSegment *repeat : score->repeat_list()) {
            fx.render(chord, repeat->utick - repeat->tick, ctx, result);
        }

        const auto groups = fx.note_groups(result);
        REQUIRE(groups.size() == 2u);
        constexpr timestamp_t expected_ts[] = {0, k_whole};
        for (loia::usize g = 0; g < groups.size(); ++g) {
            REQUIRE(groups[g].size() == 1u);
            const NoteRecord &note = groups[g][0];
            CHECK(note.nominal_duration == k_quarter);
            CHECK(note.nominal_timestamp == expected_ts[g]);
            CHECK(note.nominal_pitch_level == pitch_level(PitchClass::F, 4));
            const auto arts = result.note_articulations(note).value();
            CHECK(arts.size() == 1u);
            auto it = loia::find_if(arts.begin(), arts.end(), [](const ArticulationRecord &rec) noexcept {
                return rec.type == ArticulationType::CONTINUOUS_GLISSANDO;
            });
            REQUIRE(it != arts.end());
            CHECK(it->timestamp == expected_ts[g]);
            CHECK(it->overall_duration == k_quarter);
        }
    }

    // Glissando marked "no play" falls back to Standard.
    fx.expect_group_notes(fx.render_first_chord("two_notes_continuous_glissando_no_play/two_notes_continuous_glissando_no_play.mscx",
                                                {ArticulationType::STANDARD}),
                          {{timestamp_t{0}, k_quarter, pitch_level(PitchClass::F, 4), ArticulationType::STANDARD}});

    // Discrete harp glissando with pedal diagrams (whole-tone ascending, then Cmaj descending).
    {
        const auto score = fx.read_score("TwoNotes_Discrete_Harp_Glissando/TwoNotes_Discrete_Harp_Glissando.mscx");
        REQUIRE(score);
        const ChordRest *first = fx.first_chord_rest(score.get());
        REQUIRE(first);
        const Measure *second_measure = score->first_measure()->next_measure();
        REQUIRE((second_measure && second_measure->segments().first_cr_segment()));
        const ChordRest *second = second_measure->segments().first_cr_segment()->next_chord_rest(0);
        REQUIRE(second);

        fx.reset_profile({ArticulationType::DISCRETE_GLISSANDO});
        const PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());

        TrackEvents result1;
        fx.render(first, 0, ctx, result1);
        constexpr int wt_steps[] = {0, 0, 2, 4, 6, 8, 10, 12};
        const float dur1 = static_cast<float>(k_whole) / 8;
        loia::Vec<ExpectedNote> exp1;
        for (loia::usize i = 0; i < 8; ++i) {
            exp1.push_back({timestamp_t{static_cast<int>(i * dur1)}, duration_t{static_cast<int>(dur1)},
                            pitch_level(PitchClass::C, 4) + wt_steps[i] * pitch_level_step, ArticulationType::DISCRETE_GLISSANDO});
        }
        fx.expect_group_notes(result1, exp1);

        TrackEvents result2;
        fx.render(second, 0, ctx, result2);
        constexpr int desc_steps[] = {0, 1, 3, 6};
        const float dur2 = static_cast<float>(k_whole) / 4;
        loia::Vec<ExpectedNote> exp2;
        for (loia::usize i = 0; i < 4; ++i) {
            exp2.push_back({k_whole + static_cast<int>(i * dur2), duration_t{static_cast<int>(dur2)},
                            pitch_level(PitchClass::C, 5) - desc_steps[i] * pitch_level_step, ArticulationType::DISCRETE_GLISSANDO});
        }
        fx.expect_group_notes(result2, exp2);
    }
}

TEST("EngravingPlaybackEventsRendererTests/Glissando_OnTiedNotes") {
    EngravingPlaybackEventsRendererTests fx;
    const auto score = fx.read_score("glissando_on_tied_notes/glissando_on_tied_notes.mscx");
    REQUIRE(score);
    fx.reset_profile({ArticulationType::DISCRETE_GLISSANDO, ArticulationType::CONTINUOUS_GLISSANDO});
    const PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());
    constexpr pitch_level_t a4 = pitch_level(PitchClass::A, 4);
    constexpr duration_t step_dur = k_quarter / 4;

    // 1st tied A4 extends into the 1st discrete glissando sub-note with Standard articulation.
    const Chord *chord = fx.find_chord(score.get(), 960);
    REQUIRE((chord && chord->notes().size() == 1 && chord->notes().front()->tie_for()));
    TrackEvents result;
    fx.render(chord, 0, ctx, result);
    REQUIRE(result.notes.size() == 1u);
    CHECK(result.note_articulations(result.notes[0]).value().size() == 1u);
    CHECK(contains_articulation(result.note_articulations(result.notes[0]).value(), ArticulationType::STANDARD));
    CHECK(result.notes[0].nominal_pitch_level == a4);
    CHECK(result.notes[0].nominal_duration == k_quarter + step_dur);

    // 2nd tied A4 emits the remaining 3 discrete glissando steps.
    chord = fx.find_chord(score.get(), 1440);
    REQUIRE((chord && chord->notes().size() == 1 && chord->notes().front()->tie_back()));
    result = {};
    fx.render(chord, 0, ctx, result);
    const timestamp_t start_ts = timestamp_from_ticks(score.get(), chord->tick().ticks()) + step_dur;
    fx.expect_group_notes(result, {{start_ts, step_dur, a4 - pitch_level_step, ArticulationType::DISCRETE_GLISSANDO},
                                   {start_ts + step_dur, step_dur, a4 - 2 * pitch_level_step, ArticulationType::DISCRETE_GLISSANDO},
                                   {start_ts + 2 * step_dur, step_dur, a4 - 3 * pitch_level_step, ArticulationType::DISCRETE_GLISSANDO}});

    // Continuous glissando on a tied A4 spans both quarters.
    chord = fx.find_chord(score.get(), 4800);
    REQUIRE((chord && !chord->notes().empty() && chord->notes().front()->tie_for()));
    result = {};
    fx.render(chord, 0, ctx, result);
    fx.expect_group_notes(
        result, {{timestamp_from_ticks(score.get(), chord->tick().ticks()), k_quarter * 2, a4, ArticulationType::CONTINUOUS_GLISSANDO}});
}

TEST("EngravingPlaybackEventsRendererTests/GraceNotes") {
    EngravingPlaybackEventsRendererTests fx;
    constexpr duration_t acc_dur = k_demisemiquaver / 2;
    constexpr pitch_level_t f4 = pitch_level(PitchClass::F, 4);
    constexpr pitch_level_t g4 = pitch_level(PitchClass::G, 4);
    constexpr pitch_level_t a4 = pitch_level(PitchClass::A, 4);
    constexpr pitch_level_t b4 = pitch_level(PitchClass::B, 4);
    constexpr pitch_level_t d5 = pitch_level(PitchClass::D, 5);
    constexpr pitch_level_t f5 = pitch_level(PitchClass::F, 5);

    struct Case {
        const char *file;
        ArticulationType pattern;
        loia::Vec<ExpectedNote> notes;

        Case(const char *f, ArticulationType p, loia::InitList<ExpectedNote> n) : file(f), pattern(p), notes(n.begin(), n.end()) {}
    };

    const Case cases[] = {
        {"single_note_acciaccatura/single_note_acciaccatura.mscx",
         ArticulationType::ACCIACCATURA,
         {{timestamp_t{0}, acc_dur, g4, ArticulationType::ACCIACCATURA}, {acc_dur, k_quarter - acc_dur, f4, ArticulationType::STANDARD}}},
        {"single_note_acciaccatura_chord/single_note_acciaccatura_chord.mscx",
         ArticulationType::ACCIACCATURA,
         {{timestamp_t{0}, acc_dur, g4, ArticulationType::ACCIACCATURA},
          {timestamp_t{0}, acc_dur, b4, ArticulationType::ACCIACCATURA},
          {timestamp_t{0}, acc_dur, d5, ArticulationType::ACCIACCATURA},
          {timestamp_t{0}, acc_dur, f5, ArticulationType::ACCIACCATURA},
          {acc_dur, k_quarter - acc_dur, f4, ArticulationType::STANDARD}}},
        {"single_note_multi_acciaccatura/single_note_multi_acciaccatura.mscx",
         ArticulationType::ACCIACCATURA,
         {{timestamp_t{0}, acc_dur, a4, ArticulationType::ACCIACCATURA},
          {acc_dur, acc_dur, g4, ArticulationType::ACCIACCATURA},
          {k_demisemiquaver, k_quarter - k_demisemiquaver, f4, ArticulationType::STANDARD}}},
        {"grace_note_with_tied_notes/grace_note_with_tied_notes.mscx",
         ArticulationType::PRE_APPOGGIATURA,
         {{timestamp_t{0}, k_half / 2, f4, ArticulationType::PRE_APPOGGIATURA},
          {k_half / 2, 2 * k_half - k_half / 2, g4, ArticulationType::STANDARD}}},
        {"single_note_appoggiatura_post/single_note_appoggiatura_post.mscx",
         ArticulationType::POST_APPOGGIATURA,
         {{timestamp_t{0}, k_quaver, f4, ArticulationType::STANDARD}, {k_quaver, k_quaver, g4, ArticulationType::POST_APPOGGIATURA}}},
        {"single_note_appoggiatura_chord_post/single_note_appoggiatura_chord_post.mscx",
         ArticulationType::POST_APPOGGIATURA,
         {{timestamp_t{0}, k_quaver, f4, ArticulationType::STANDARD},
          {k_quaver, k_quaver, g4, ArticulationType::POST_APPOGGIATURA},
          {k_quaver, k_quaver, b4, ArticulationType::POST_APPOGGIATURA},
          {k_quaver, k_quaver, d5, ArticulationType::POST_APPOGGIATURA},
          {k_quaver, k_quaver, f5, ArticulationType::POST_APPOGGIATURA}}},
        {"single_note_multi_appoggiatura_post/single_note_multi_appoggiatura_post.mscx",
         ArticulationType::POST_APPOGGIATURA,
         {{timestamp_t{0}, k_quarter - k_semiquaver - k_demisemiquaver, f4, ArticulationType::STANDARD},
          {k_quarter - k_semiquaver - k_demisemiquaver, k_semiquaver, g4, ArticulationType::POST_APPOGGIATURA},
          {k_quarter - k_demisemiquaver, k_demisemiquaver, a4, ArticulationType::POST_APPOGGIATURA}}},
    };

    for (const Case &c : cases) {
        INFO("{}", c.file);
        fx.expect_group_notes(fx.render_first_chord(c.file, {c.pattern}), c.notes);
    }
}

TEST("EngravingPlaybackEventsRendererTests/Arpeggios") {
    EngravingPlaybackEventsRendererTests fx;
    constexpr pitch_level_t e4 = pitch_level(PitchClass::E, 4);
    constexpr pitch_level_t f4 = pitch_level(PitchClass::F, 4);
    constexpr pitch_level_t a4 = pitch_level(PitchClass::A, 4);
    constexpr pitch_level_t b4 = pitch_level(PitchClass::B, 4);
    constexpr pitch_level_t c5 = pitch_level(PitchClass::C, 5);
    constexpr pitch_level_t d5 = pitch_level(PitchClass::D, 5);
    constexpr duration_t arp16 = k_semiquaver / 3;
    constexpr duration_t arp60 = 60000;

    struct Case {
        const char *file;
        loia::Vec<ArticulationType> patterns;
        loia::Vec<ExpectedNote> notes;

        Case(const char *f, loia::InitList<ArticulationType> p, loia::InitList<ExpectedNote> n)
            : file(f), patterns(p.begin(), p.end()), notes(n.begin(), n.end()) {}
    };

    const Case cases[] = {
        {"chord_arpeggio/chord_arpeggio.mscx",
         {ArticulationType::ARPEGGIO},
         {{timestamp_t{0}, k_semiquaver, f4, ArticulationType::ARPEGGIO},
          {arp16, k_semiquaver - arp16, a4, ArticulationType::ARPEGGIO},
          {arp16 * 2, k_semiquaver - arp16 * 2, c5, ArticulationType::ARPEGGIO}}},
        {"chord_arpeggio_grace/chord_arpeggio_grace.mscx",
         {ArticulationType::ARPEGGIO, ArticulationType::ACCIACCATURA},
         {{loia::nullopt, loia::nullopt, e4, loia::nullopt},
          {loia::nullopt, loia::nullopt, f4, loia::nullopt},
          {loia::nullopt, loia::nullopt, a4, loia::nullopt},
          {loia::nullopt, loia::nullopt, c5, loia::nullopt}}},
        {"chord_arpeggio_up/chord_arpeggio_up.mscx",
         {ArticulationType::ARPEGGIO_UP},
         {{timestamp_t{0}, k_quarter, f4, ArticulationType::ARPEGGIO_UP},
          {arp60, k_quarter - arp60, a4, ArticulationType::ARPEGGIO_UP},
          {arp60 * 2, k_quarter - arp60 * 2, c5, ArticulationType::ARPEGGIO_UP}}},
        {"chord_arpeggio_with_tied_notes/chord_arpeggio_with_tied_notes.mscx",
         {ArticulationType::ARPEGGIO_UP},
         {{timestamp_t{0}, k_half * 3, b4, ArticulationType::ARPEGGIO_UP}, {arp60, k_half * 3 - arp60, d5, ArticulationType::ARPEGGIO_UP}}},
        {"chord_arpeggio_down/chord_arpeggio_down.mscx",
         {ArticulationType::ARPEGGIO_DOWN},
         {{timestamp_t{0}, k_quarter, c5, ArticulationType::ARPEGGIO_DOWN},
          {arp60, k_quarter - arp60, a4, ArticulationType::ARPEGGIO_DOWN},
          {arp60 * 2, k_quarter - arp60 * 2, f4, ArticulationType::ARPEGGIO_DOWN}}},
        {"chord_arpeggio_straight_down/chord_arpeggio_straight_down.mscx",
         {ArticulationType::ARPEGGIO_STRAIGHT_DOWN},
         {{timestamp_t{0}, k_quarter, c5, ArticulationType::ARPEGGIO_STRAIGHT_DOWN},
          {arp60, k_quarter - arp60, a4, ArticulationType::ARPEGGIO_STRAIGHT_DOWN},
          {arp60 * 2, k_quarter - arp60 * 2, f4, ArticulationType::ARPEGGIO_STRAIGHT_DOWN}}},
        {"chord_arpeggio_straight_up/chord_arpeggio_straight_up.mscx",
         {ArticulationType::ARPEGGIO_STRAIGHT_UP},
         {{timestamp_t{0}, k_quarter, f4, ArticulationType::ARPEGGIO_STRAIGHT_UP},
          {arp60, k_quarter - arp60, a4, ArticulationType::ARPEGGIO_STRAIGHT_UP},
          {arp60 * 2, k_quarter - arp60 * 2, c5, ArticulationType::ARPEGGIO_STRAIGHT_UP}}},
        {"chord_arpeggio_bracket/chord_arpeggio_bracket.mscx",
         {ArticulationType::STANDARD},
         {{loia::nullopt, k_quarter, f4, ArticulationType::STANDARD},
          {loia::nullopt, k_quarter, a4, ArticulationType::STANDARD},
          {loia::nullopt, k_quarter, c5, ArticulationType::STANDARD}}},
    };

    for (const Case &c : cases) {
        INFO("{}", c.file);
        fx.expect_group_notes(fx.render_first_chord(c.file, c.patterns), c.notes);
    }
}

TEST("EngravingPlaybackEventsRendererTests/PartiallyTiedArpeggio") {
    EngravingPlaybackEventsRendererTests fx;
    const auto score = fx.read_score("partially_tied_arpeggio.mscx");
    REQUIRE(score);
    fx.reset_profile({ArticulationType::ARPEGGIO_UP});
    const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ true);

    constexpr timestamp_t expected_ts[] = {0, 3500000, 7500000};
    constexpr duration_t expected_dur[] = {k_quarter, k_quarter * 2, k_quarter};
    const auto groups = fx.note_groups(result);
    REQUIRE(groups.size() <= 3u);
    for (loia::usize g = 0; g < groups.size(); ++g) {
        for (loia::usize i = 0; i < groups[g].size(); ++i) {
            const NoteRecord &note = groups[g][i];
            CHECK(result.note_articulations(note).value().size() == 1u);
            REQUIRE(contains_articulation(result.note_articulations(note).value(), ArticulationType::ARPEGGIO_UP));
            const duration_t offset = 60000 * static_cast<duration_t>(i);
            CHECK(note.actual_timestamp == expected_ts[g] + offset);
            CHECK(note.actual_duration == expected_dur[g] - offset);
        }
    }
}

TEST("EngravingPlaybackEventsRendererTests/Tremolo_SingleAndTwoChord") {
    EngravingPlaybackEventsRendererTests fx;
    constexpr pitch_level_t f4 = pitch_level(PitchClass::F, 4);
    constexpr pitch_level_t a4 = pitch_level(PitchClass::A, 4);
    constexpr pitch_level_t c5 = pitch_level(PitchClass::C, 5);
    constexpr pitch_level_t e5 = pitch_level(PitchClass::E, 5);
    constexpr pitch_level_t g5 = pitch_level(PitchClass::G, 5);

    // Single-note 8th tremolo on F4 half note (4 strokes).
    fx.expect_group_notes(fx.render_first_chord("single_note_tremolo/single_note_tremolo.mscx", {ArticulationType::TREMOLO8TH}),
                          loia::Vec<ExpectedNote>::filled(4, {loia::nullopt, k_quaver, f4, ArticulationType::TREMOLO8TH}));

    // Single-chord 16th tremolo on F4+A4+C5 quarter chord (4 strokes x 3 notes).
    {
        const TrackEvents result = fx.render_first_chord("single_chord_tremolo/single_chord_tremolo.mscx", {ArticulationType::TREMOLO16TH});
        const pitch_level_t pitches[] = {f4, a4, c5};
        REQUIRE(result.notes.size() == 12u);
        for (loia::usize c = 0; c < 4; ++c) {
            for (loia::usize n = 0; n < 3; ++n) {
                const NoteRecord &note = result.notes[c * 3 + n];
                CHECK(result.note_articulations(note).value().size() == 1u);
                CHECK(contains_articulation(result.note_articulations(note).value(), ArticulationType::TREMOLO16TH));
                CHECK(note.nominal_duration == k_semiquaver);
                CHECK(note.nominal_pitch_level == pitches[n]);
            }
        }
    }

    // Two-chord 16th tremolo alternating F4+A4+C5 and C5+E5+G5 (16 strokes x 3 notes).
    {
        const TrackEvents result = fx.render_first_chord("two_chords_tremolo/two_chords_tremolo.mscx", {ArticulationType::TREMOLO16TH});
        const pitch_level_t first_pitches[] = {f4, a4, c5};
        const pitch_level_t second_pitches[] = {c5, e5, g5};
        REQUIRE(result.notes.size() == 48u);
        for (loia::usize c = 0; c < 16; ++c) {
            for (loia::usize n = 0; n < 3; ++n) {
                const NoteRecord &note = result.notes[c * 3 + n];
                CHECK(result.note_articulations(note).value().size() == 1u);
                CHECK(contains_articulation(result.note_articulations(note).value(), ArticulationType::TREMOLO16TH));
                CHECK(note.nominal_duration == k_semiquaver);
                CHECK(note.nominal_pitch_level == (c % 2 == 0 ? first_pitches : second_pitches)[n]);
            }
        }
    }
}

// Tied note into tremolo, and MuseScore#30858: disabled tremolo playback must not double-play the tied note.
TEST("EngravingPlaybackEventsRendererTests/Tremolo_OnTiedNotes") {
    EngravingPlaybackEventsRendererTests fx;
    for (const bool disable_playback : {false, true}) {
        INFO("{}", disable_playback ? "playback_disabled" : "playback_enabled");
        const auto score = fx.read_score("single_note_tremolo_on_tied_note/single_note_tremolo_on_tied_note.mscx");
        REQUIRE(score);
        const Chord *first_chord = fx.find_chord(score.get(), 1920);
        const Chord *second_chord = fx.find_chord(score.get(), 2880);
        REQUIRE((first_chord && first_chord->notes().size() == 1));
        REQUIRE((first_chord->notes().front()->tie_for() && !first_chord->notes().front()->tie_back()));
        REQUIRE((second_chord && second_chord->notes().size() == 1));
        REQUIRE((second_chord->notes().front()->tie_back() && !second_chord->notes().front()->tie_for()));

        if (disable_playback) {
            if (auto *t1 = second_chord->tremolo_single_chord()) t1->set_play_tremolo(false);
            if (auto *t2 = second_chord->tremolo_two_chord()) t2->set_play_tremolo(false);
        }

        fx.reset_profile({ArticulationType::STANDARD, ArticulationType::TREMOLO32ND});
        const PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());

        TrackEvents first_result;
        fx.render(first_chord, 0, ctx, first_result);
        REQUIRE(first_result.notes.size() == 1u);
        CHECK(first_result.note_articulations(first_result.notes[0]).value().size() == 1u);
        CHECK(contains_articulation(first_result.note_articulations(first_result.notes[0]).value(), ArticulationType::STANDARD));
        CHECK(first_result.notes[0].nominal_pitch_level == pitch_level(PitchClass::A, 4));
        CHECK(first_result.notes[0].nominal_duration == (disable_playback ? k_whole : k_half));

        TrackEvents second_result;
        fx.render(second_chord, 0, ctx, second_result);
        if (disable_playback) {
            CHECK(fx.note_groups(second_result, /*allow_empty*/ true).size() == 0u);
        } else {
            fx.expect_group_notes(second_result,
                                  loia::Vec<ExpectedNote>::filled(
                                      16, {loia::nullopt, k_half / 16, pitch_level(PitchClass::A, 4), ArticulationType::TREMOLO32ND}));
        }
    }
}

// Regression for MuseScore#23168 (tied tremolo span) and partially tied tremolo across repeats.
TEST("EngravingPlaybackEventsRendererTests/Tremolo_TiedSpanAndRepeats") {
    EngravingPlaybackEventsRendererTests fx;
    // Two tied whole notes with 32nd tremolo; subdivisions after onset use the later pattern segment.
    {
        const auto score = fx.read_score("single_chord_tremolo_tied_notes/single_chord_tremolo_tied_notes.mscx");
        REQUIRE(score);
        auto sustained = fx.dummy_pattern_;
        auto later = fx.dummy_pattern_segment_;
        later.arrangement_pattern.duration_factor_value = fifty_percent;
        constexpr dynamic_level_t later_level = dynamic_level_from_type(mpe::DynamicType::MF);
        later.expression_pattern = tests::create_simple_expression_pattern(later_level);
        sustained.emplace(hundred_percent, later);
        fx.default_profile_ = loia::make_arc<ArticulationsProfile>();
        (*fx.default_profile_)->set_pattern(ArticulationType::TREMOLO32ND, sustained);

        const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ false);
        const auto groups = fx.note_groups(result);
        REQUIRE(groups.size() == 2u);

        constexpr timestamp_t trem_start = 2000000;
        constexpr duration_t trem_dur = k_whole * 2;
        constexpr duration_t sub_dur = 62500;
        loia::usize start_hits = 0, end_hits = 0;

        for (const auto group : groups) {
            REQUIRE(group.size() == 32u);
            for (loia::usize i = 0; i < group.size(); ++i) {
                const NoteRecord &note = group[i];
                CHECK(result.note_articulations(note).value().size() == 1u);
                REQUIRE(contains_articulation(result.note_articulations(note).value(), ArticulationType::TREMOLO32ND));
                const ArticulationRecord &art = result.note_articulations(note).value().front();
                CHECK(art.type == ArticulationType::TREMOLO32ND);
                CHECK(art.timestamp == trem_start);
                CHECK(art.overall_duration == trem_dur);
                if (note.nominal_timestamp == trem_start)
                    ++start_hits;
                else if (note.nominal_timestamp + note.nominal_duration == trem_start + trem_dur)
                    ++end_hits;
                CHECK(note.nominal_pitch_level == pitch_level(PitchClass::F, 4));
                CHECK(note.nominal_duration == sub_dur);
                CHECK(note.nominal_timestamp == note.group_timestamp + static_cast<duration_t>(i) * sub_dur);
                CHECK(note.actual_timestamp == note.nominal_timestamp);
                const bool onset = note.nominal_timestamp == trem_start;
                CHECK(note.actual_duration == (onset ? sub_dur : sub_dur / 2));
                CHECK(max_amplitude_level(result.expression_curve(note).value()) ==
                      (onset ? dynamic_level_from_type(mpe::DynamicType::NATURAL) : later_level));
            }
        }
        CHECK(start_hits == 1u);
        CHECK(end_hits == 1u);
    }

    // Partially tied 16th tremolo across repeats.
    {
        const auto score = fx.read_score("partially_tied_tremolo.mscx");
        REQUIRE(score);
        fx.reset_profile({ArticulationType::TREMOLO16TH});
        const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ true);

        const auto groups = fx.note_groups(result);
        REQUIRE(groups.size() == 4u);
        constexpr timestamp_t expected_ts[] = {0, 5000000, 5000000, 11000000};
        constexpr duration_t expected_dur[] = {k_half, k_half * 2, k_half * 2, k_half};
        constexpr duration_t sub_dur = k_half / 8;
        loia::usize start_hits = 0, end_hits = 0;

        for (loia::usize g = 0; g < groups.size(); ++g) {
            REQUIRE(groups[g].size() == 8u);
            for (loia::usize i = 0; i < groups[g].size(); ++i) {
                const NoteRecord &note = groups[g][i];
                CHECK(result.note_articulations(note).value().size() == 1u);
                REQUIRE(contains_articulation(result.note_articulations(note).value(), ArticulationType::TREMOLO16TH));
                const ArticulationRecord &art = result.note_articulations(note).value().front();
                CHECK(art.type == ArticulationType::TREMOLO16TH);
                CHECK(art.timestamp == expected_ts[g]);
                CHECK(art.overall_duration == expected_dur[g]);
                if (note.nominal_timestamp == expected_ts[g])
                    ++start_hits;
                else if (note.nominal_timestamp + note.nominal_duration == expected_ts[g] + expected_dur[g])
                    ++end_hits;
                CHECK(note.nominal_pitch_level == pitch_level(PitchClass::A, 4));
                CHECK(note.nominal_duration == sub_dur);
                CHECK(note.nominal_timestamp == note.group_timestamp + static_cast<duration_t>(i) * sub_dur);
                CHECK(note.actual_timestamp == note.nominal_timestamp);
                CHECK(note.actual_duration == sub_dur);
            }
        }
        CHECK(start_hits == 3u);
        CHECK(end_hits == 3u);
    }
}

// Regressions for MuseScore#20669, #20557, #21289: caesura and section-break pauses across repeats.
TEST("EngravingPlaybackEventsRendererTests/Pauses") {
    EngravingPlaybackEventsRendererTests fx;
    const auto score = fx.read_score("pauses/pauses.mscx");
    REQUIRE(score);
    fx.reset_profile({ArticulationType::STANDARD});
    const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ true);

    constexpr timestamp_t m2 = k_quarter * 4;
    constexpr timestamp_t m3 = m2 + k_quarter + 2000000 + k_half + k_quarter + 4000000;
    constexpr timestamp_t m4 = m3 + k_half + k_quarter + 3000000 + k_quarter;
    constexpr timestamp_t m5 = m4 + k_whole * 2 + 5000000;

    fx.expect_timed_sequence(result, {{m2, k_quarter},
                                      {m2 + k_quarter + 2000000, k_half},
                                      {m2 + k_quarter + 2000000 + k_half, k_quarter},
                                      {m3, k_half + k_quarter},
                                      {m3 + k_half + k_quarter + 3000000, k_quarter},
                                      {m4, k_whole},
                                      {m4 + k_whole, k_whole},
                                      {m5, k_half}});
}

// Regressions for MuseScore#22863 and #27661: tied note durations inside/outside repeats.
TEST("EngravingPlaybackEventsRendererTests/TiedNotesAndRepeats") {
    EngravingPlaybackEventsRendererTests fx;
    const auto score = fx.read_score("tied_notes_and_repeats.mscx");
    REQUIRE(score);
    fx.reset_profile({ArticulationType::STANDARD});
    const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ true);

    constexpr pitch_level_t a4 = pitch_level(PitchClass::A, 4);
    constexpr pitch_level_t b4 = pitch_level(PitchClass::B, 4);
    constexpr pitch_level_t c5 = pitch_level(PitchClass::C, 5);

    fx.expect_timed_sequence(result, {{k_whole, k_quarter * 2, c5},
                                      {k_whole + k_quarter * 2, k_half, a4},
                                      {k_whole * 2, k_quarter * 2, c5},
                                      {k_whole * 2 + k_half, k_half + k_quarter, a4},
                                      {k_whole * 3 + k_quarter * 3, k_quarter * 2, b4},
                                      {k_whole * 4 + k_quarter * 3, k_quarter * 2, b4},
                                      {k_whole * 5 + k_quarter * 3, k_quarter + k_half, b4}});
}

TEST("EngravingPlaybackEventsRendererTests/PartialTie") {
    EngravingPlaybackEventsRendererTests fx;
    const auto score = fx.read_score("partial_tie.mscx");
    REQUIRE(score);
    fx.reset_profile({ArticulationType::STANDARD});
    const TrackEvents result = fx.render_all_chords(score.get(), loia::make_arc<PlaybackContext>(score.get()), /*with_repeats*/ true);

    constexpr pitch_level_t f4 = pitch_level(PitchClass::F, 4);
    constexpr pitch_level_t a4 = pitch_level(PitchClass::A, 4);
    constexpr timestamp_t m3 = k_whole * 2;
    constexpr timestamp_t m3_rep = k_whole * 3 + k_whole * 2;

    fx.expect_timed_sequence(result, {{0, k_whole, a4},
                                      {m3, k_quarter, f4},
                                      {m3 + k_quarter, k_quarter, f4},
                                      {m3 + k_quarter * 2, k_quarter, f4},
                                      {m3 + k_quarter * 3, k_quarter + k_whole, a4},
                                      {m3_rep, k_quarter, f4},
                                      {m3_rep + k_quarter, k_quarter, f4},
                                      {m3_rep + k_quarter * 2, k_quarter, f4},
                                      {m3_rep + k_quarter * 3, k_quarter * 2, a4}});
}

TEST("EngravingPlaybackEventsRendererTests/HandbellsLetVibrate") {
    EngravingPlaybackEventsRendererTests fx;
    const auto score = fx.read_score("handbells_let_vibrate.mscx");
    REQUIRE(score);
    REQUIRE(score->parts().size() == 1u);
    fx.reset_profile({ArticulationType::PEDAL});

    const PlaybackContextPtr ctx = loia::make_arc<PlaybackContext>(score.get());
    const TrackRange track_range = score->parts().front()->track_range();
    REQUIRE((*ctx)->update(track_range.start_track, track_range.end_track, 0, score->end_tick().ticks()).has_value());
    const TrackEvents result = fx.render_all_chords(score.get(), ctx, /*with_repeats*/ false);

    constexpr timestamp_t lv1_start = 0;
    constexpr timestamp_t lv1_end = 2000000;
    constexpr timestamp_t lv2_start = 4000000;

    CHECK(!result.notes.empty());
    for (const auto group : fx.note_groups(result)) {
        CHECK(!group.empty());
        for (const NoteRecord &note : group) {
            const auto arts = result.note_articulations(note).value();
            auto it = loia::find_if(arts.begin(), arts.end(),
                                    [](const ArticulationRecord &rec) noexcept { return rec.type == ArticulationType::PEDAL; });
            if (note.actual_timestamp < lv1_end) {
                REQUIRE(it != arts.end());
                CHECK(it->timestamp == lv1_start);
                CHECK(it->overall_duration == lv1_end);
            } else if (note.actual_timestamp < lv2_start) {
                REQUIRE(it == arts.end());
            } else {
                REQUIRE(it != arts.end());
                CHECK(it->timestamp == lv2_start);
                CHECK(it->overall_duration == infinite_duration);
            }
        }
    }
}
