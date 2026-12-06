// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2021 MuseScore Limited and others

#include <cstddef>
#include <initializer_list>

#include <gtest/gtest.h>
#include <loia/vec.h>

#include "engraving/dom/chord.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/staff.h"
#include "engraving/editing/mutationsession.h"
#include "utils/scorecomp.h"
#include "utils/scorerw.h"
#include "utils/testutils.h"

using namespace mu::engraving;

static const loia::String parts_data_dir("parts_data/");

struct EngravingPartsTests : ::testing::Test {
    void create_linked_staff(MasterScore *master_score) {
        master_score->mutation_session()->begin();
        Staff *source_staff = master_score->staff(0);
        ASSERT_TRUE(source_staff);
        Staff *linked_staff = Factory::create_staff(source_staff->part());
        linked_staff->set_part(source_staff->part());
        master_score->insert_staff_tracked(linked_staff, 1, false);
        Excerpt::clone_staff(source_staff, linked_staff);
        master_score->mutation_session()->end();
        ASSERT_TRUE(master_score->staff(1));
    }
};

static Clef *add_clef(Measure *measure, const Fraction &rtick, ClefType type, ClefToBarlinePosition barline_position) {
    Segment *segment = measure->get_segment_r(SegmentType::CLEF, rtick);
    Clef *clef = Factory::create_clef(segment);
    clef->set_track(0);
    clef->set_clef_type(type);
    clef->set_clef_to_barline_position(barline_position);
    segment->add(clef);
    return clef;
}

static Clef *clef_at(const Measure *measure, const Fraction &rtick) {
    const Segment *segment = measure->find_segment_r(SegmentType::CLEF, rtick);
    return segment ? to_clef(segment->element(0)) : nullptr;
}

TEST_F(EngravingPartsTests, voicesExcerpt) {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "voices.mscx");
    ASSERT_TRUE(master_score);

    auto add_excerpt = [&](size_t part_idx, std::initializer_list<voice_idx_t> hidden_voices) {
        Score *nscore = master_score->create_score();
        ASSERT_TRUE(nscore);
        Excerpt *ex = new Excerpt(master_score);
        ex->set_excerpt_score(nscore);
        nscore->set_excerpt(ex);
        master_score->excerpts().push_back(ex);
        Part *part = master_score->parts()[part_idx];
        ex->set_name(part->long_name());
        loia::Vec<Part *> parts;
        parts.push_back(part);
        ex->set_parts(parts);
        Excerpt::create_excerpt(ex);
        for (voice_idx_t v : hidden_voices) {
            ex->set_voice_visible(nscore->staff(0), v, false);
        }
    };

    add_excerpt(0, {0});
    add_excerpt(1, {0, 1, 2});
    add_excerpt(1, {1, 2, 3});
    master_score->set_excerpts_changed(true);

    // Compare cloned source before layout resolves automatic articulation glyphs for remapped voices.
    ASSERT_TRUE(ScoreRW::save_source_score(master_score, "voices.mscx"));
    EXPECT_TRUE(
        ScoreComp::compare_files(ScoreRW::root_path() + "/" + ::parts_data_dir + "voices-ref.mscx", ScoreRW::scratch_path("voices.mscx")));
    delete master_score;
}

TEST_F(EngravingPartsTests, createPartAll) {
    MasterScore *score = ScoreRW::read_score(::parts_data_dir + "part-all.mscx");
    ASSERT_TRUE(score);
    EXPECT_TRUE(ScoreComp::save_compare_score(score, "part-all-1.mscx", ::parts_data_dir + "part-all.mscx"));
    TestUtils::create_parts(score, 2);
    EXPECT_TRUE(ScoreComp::save_compare_score(score, "part-all-parts.mscx", ::parts_data_dir + "part-all-parts.mscx"));
    delete score;
}

TEST_F(EngravingPartsTests, partExclusion) {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "partExclusion.mscx");
    ASSERT_TRUE(master_score);

    Score *part_score = TestUtils::create_part(master_score);
    ASSERT_TRUE(part_score);

    ScoreRW::save_score(master_score, "partExclusion.mscx");
    EXPECT_TRUE(ScoreComp::save_compare_score(part_score, "partExclusion-part-0.mscx", ::parts_data_dir + "partExclusion-part-0.mscx"));

    loia::Vec<EngravingItem *> items_to_exclude;
    for (MeasureBase *mb = master_score->first(); mb; mb = mb->next()) {
        if (!mb->is_measure()) {
            items_to_exclude.push_back(mb);
            continue;
        }
        for (Segment &segment : to_measure(mb)->segments()) {
            EngravingItem *item = segment.element(0);
            if (item && item->is_clef() && !item->generated()) {
                items_to_exclude.push_back(item);
            }
            for (EngravingItem *annotation : segment.annotations()) {
                if (annotation->is_text_base()) {
                    items_to_exclude.push_back(annotation);
                }
            }
        }
    }
    for (auto pair : master_score->spanner()) {
        if (Spanner *spanner = pair.second; spanner && spanner->is_ottava()) {
            items_to_exclude.push_back(spanner);
        }
    }

    for (EngravingItem *item : items_to_exclude) {
        bool exclude = item->get_property(Pid::EXCLUDE_FROM_OTHER_PARTS).to_bool();
        item->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, !exclude);
    }

    EXPECT_TRUE(ScoreComp::save_compare_score(part_score, "partExclusion-part-1.mscx", ::parts_data_dir + "partExclusion-part-1.mscx"));
    delete master_score;
}

TEST_F(EngravingPartsTests, reincluded_measure_start_clef_leaves_previous_measure_end_clef) {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "linked-ties.mscx");
    ASSERT_TRUE(master_score);

    Measure *first = master_score->first_measure();
    Measure *second = first->next_measure();
    ASSERT_TRUE(second);
    first->set_repeat_end(true);
    second->set_repeat_start(true);
    // Both clefs sit at the same tick, on either side of the repeat barlines.
    Clef *end_clef = add_clef(first, first->ticks(), ClefType::F, ClefToBarlinePosition::BEFORE);
    Clef *start_clef = add_clef(second, Fraction(0, 1), ClefType::C3, ClefToBarlinePosition::AFTER);

    Score *part_score = TestUtils::create_part(master_score);
    ASSERT_TRUE(part_score);
    Measure *part_first = part_score->first_measure();
    Measure *part_second = part_first->next_measure();
    ASSERT_TRUE(part_second);
    ASSERT_NE(clef_at(part_first, part_first->ticks()), nullptr);
    ASSERT_EQ(clef_at(part_first, part_first->ticks()), end_clef->find_linked_in_score(part_score));
    ASSERT_NE(clef_at(part_second, Fraction(0, 1)), nullptr);
    ASSERT_EQ(clef_at(part_second, Fraction(0, 1)), start_clef->find_linked_in_score(part_score));

    start_clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, true);
    ASSERT_EQ(clef_at(part_second, Fraction(0, 1)), nullptr);
    ASSERT_EQ(start_clef->find_linked_in_score(part_score), nullptr);

    start_clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, false);

    EXPECT_EQ(clef_at(first, first->ticks()), end_clef);
    EXPECT_EQ(end_clef->clef_type(), ClefType::F);
    EXPECT_EQ(clef_at(second, Fraction(0, 1)), start_clef);
    EXPECT_EQ(start_clef->clef_type(), ClefType::C3);
    EXPECT_FALSE(start_clef->is_linked(end_clef));

    Clef *part_end_clef = clef_at(part_first, part_first->ticks());
    ASSERT_NE(part_end_clef, nullptr);
    EXPECT_EQ(part_end_clef->clef_type(), ClefType::F);
    EXPECT_EQ(part_end_clef, end_clef->find_linked_in_score(part_score));

    Clef *part_start_clef = clef_at(part_second, Fraction(0, 1));
    ASSERT_NE(part_start_clef, nullptr);
    EXPECT_EQ(part_start_clef->clef_type(), ClefType::C3);
    EXPECT_EQ(part_start_clef, start_clef->find_linked_in_score(part_score));
    delete master_score;
}

TEST_F(EngravingPartsTests, reincluded_clef_closing_last_measure_stays_in_last_measure) {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "linked-ties.mscx");
    ASSERT_TRUE(master_score);

    Measure *last = master_score->last_measure();
    ASSERT_NE(last, master_score->first_measure());
    Clef *clef = add_clef(last, last->ticks(), ClefType::F, ClefToBarlinePosition::BEFORE);

    Score *part_score = TestUtils::create_part(master_score);
    ASSERT_TRUE(part_score);
    Measure *part_first = part_score->first_measure();
    Measure *part_last = part_score->last_measure();
    ASSERT_NE(part_last, part_first);
    ASSERT_NE(clef_at(part_last, part_last->ticks()), nullptr);

    clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, true);
    ASSERT_EQ(clef_at(part_last, part_last->ticks()), nullptr);

    clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, false);

    EXPECT_EQ(clef_at(last, last->ticks()), clef);
    Clef *part_clef = clef_at(part_last, part_last->ticks());
    ASSERT_NE(part_clef, nullptr);
    EXPECT_EQ(part_clef->clef_type(), ClefType::F);
    EXPECT_EQ(part_clef, clef->find_linked_in_score(part_score));
    EXPECT_EQ(clef_at(part_first, part_first->ticks()), nullptr);
    delete master_score;
}

TEST_F(EngravingPartsTests, partPropertyLinking) {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "partPropertyLinking.mscx");
    ASSERT_TRUE(master_score);

    Score *part_score = TestUtils::create_part(master_score);
    ASSERT_TRUE(part_score);

    ScoreRW::save_score(master_score, "partPropertyLinking.mscx");
    EXPECT_TRUE(
        ScoreComp::save_compare_score(part_score, "partPropertyLinking-part-0.mscx", ::parts_data_dir + "partPropertyLinking-part-0.mscx"));

    Dynamic *dynamic = nullptr;
    for (Segment &segment : master_score->first_measure()->segments()) {
        for (EngravingItem *annotation : segment.annotations()) {
            if (annotation->is_dynamic()) {
                dynamic = to_dynamic(annotation);
                break;
            }
        }
    }
    ASSERT_TRUE(dynamic);
    Dynamic *test_item = to_dynamic(dynamic->find_linked_in_score(part_score));
    ASSERT_TRUE(test_item);

    test_item->change_property(Pid::PLACEMENT, PropertyValue::from_value(PlacementV::ABOVE), PropertyFlags::NOSTYLE);
    test_item->change_property(Pid::MUSICAL_SYMBOLS_SCALE, PropertyValue::from_value(1.2), PropertyFlags::NOSTYLE);
    EXPECT_FALSE(test_item->is_position_linked_to_master());
    EXPECT_FALSE(test_item->is_appearance_linked_to_master());
    EXPECT_TRUE(
        ScoreComp::save_compare_score(part_score, "partPropertyLinking-part-1.mscx", ::parts_data_dir + "partPropertyLinking-part-1.mscx"));

    test_item->change_property(Pid::POSITION_LINKED_TO_MASTER, true, PropertyFlags::NOSTYLE);
    test_item->change_property(Pid::APPEARANCE_LINKED_TO_MASTER, true, PropertyFlags::NOSTYLE);
    EXPECT_TRUE(
        ScoreComp::save_compare_score(part_score, "partPropertyLinking-part-0.mscx", ::parts_data_dir + "partPropertyLinking-part-0.mscx"));
    delete master_score;
}

TEST_F(EngravingPartsTests, partTies) {
    const loia::String test = "linked-ties";
    MasterScore *score = ScoreRW::read_score(::parts_data_dir + test + ".mscx");
    ASSERT_TRUE(score);
    create_linked_staff(score);
    EXPECT_TRUE(ScoreComp::save_compare_score(score, test + "-1.mscx", ::parts_data_dir + test + "-1.mscx"));
    TestUtils::create_part(score);
    EXPECT_TRUE(ScoreComp::save_compare_score(score, test + "-parts.mscx", ::parts_data_dir + test + "-parts.mscx"));
    delete score;
}

TEST_F(EngravingPartsTests, inputFromParts) {
    Score *score = ScoreRW::read_score(::parts_data_dir + "input-from-parts.mscz");
    ASSERT_TRUE(score);

    struct InputCase {
        const char *name;
        staff_idx_t staff;
        int measure_offset;
        track_idx_t voice;
    };

    constexpr InputCase cases[] = {
        {"Flute", 0, 0, 3},
        {"Oboe", 1, 1, 2},
        {"Clarinet in B♭", 2, 2, 1},
        {"Bassoon", 3, 3, 0},
    };

    for (const auto &c : cases) {
        Score *part = nullptr;
        for (Score *candidate : score->score_list()) {
            if (candidate->name() == c.name) {
                part = candidate;
                break;
            }
        }
        ASSERT_TRUE(part) << c.name;

        Measure *measure = part->first_measure();
        for (int i = 0; i < c.measure_offset; ++i) {
            measure = measure->next_measure();
        }
        Segment *part_segment = measure->find_first_r(SegmentType::CHORD_REST, Fraction(0, 1));
        ASSERT_TRUE(part_segment) << c.name;
        part->set_note_rest(part_segment, c.voice, NoteVal(60), Fraction(1, 1));

        Segment *score_segment = score->tick2segment(part_segment->tick(), true, SegmentType::CHORD_REST);
        ASSERT_TRUE(score_segment) << c.name;
        EXPECT_TRUE(to_chord(score_segment->element(staff2track(c.staff) + c.voice))) << c.name;
    }
    delete score;
}

TEST_F(EngravingPartsTests, crossMeasureUpwardGlissExcerpt) {
    MasterScore *master = ScoreRW::read_score(::parts_data_dir + "cross-measure-gliss.mscx");
    ASSERT_TRUE(master);
    const Note *original = to_chord(master->first_measure()->first_chord_rest(4))->up_note();
    ASSERT_EQ(original->pitch(), 48);
    ASSERT_EQ(original->spanner_for().size(), 1u);
    ASSERT_EQ(to_note(original->spanner_for().front()->end_element())->pitch(), 84);
    ASSERT_EQ(original->spanner_for().front()->end_element()->find_measure(), master->first_measure()->next_measure());
    ASSERT_EQ(original->spanner_for().front()->end_element()->track(), 0u);
    Score *part = TestUtils::create_part(master, 0);
    ASSERT_TRUE(part);
    part->do_layout();
    const Note *cloned = to_chord(part->first_measure()->first_chord_rest(4))->up_note();
    ASSERT_EQ(cloned->spanner_for().size(), 1u);
    EXPECT_EQ(cloned->spanner_for().front()->end_element()->track(), 0u);
    EXPECT_EQ(cloned->pitch(), 48);
    EXPECT_EQ(cloned->spanner_for().front()->start_element(), cloned);
    EXPECT_EQ(cloned->spanner_for().front()->end_element()->score(), part);
    EXPECT_EQ(cloned->spanner_for().front()->end_element()->find_measure(), part->first_measure()->next_measure());
    EXPECT_EQ(to_note(cloned->spanner_for().front()->end_element())->pitch(), 84);
    delete master;
}
