// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2021 MuseScore Limited and others

#include <loia/initializer_list.h>
#include <loia/test.h>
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

static void create_linked_staff(MasterScore *master_score) {
    master_score->mutation_session()->begin();
    Staff *source_staff = master_score->staff(0);
    REQUIRE(source_staff);
    Staff *linked_staff = Factory::create_staff(source_staff->part());
    linked_staff->set_part(source_staff->part());
    master_score->insert_staff_tracked(linked_staff, 1, false);
    Excerpt::clone_staff(source_staff, linked_staff);
    master_score->mutation_session()->end();
    REQUIRE(master_score->staff(1));
}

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

TEST("EngravingPartsTests/voicesExcerpt") {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "voices.mscx");
    REQUIRE(master_score);

    auto add_excerpt = [&](loia::usize part_idx, loia::InitList<voice_idx_t> hidden_voices) {
        Score *nscore = master_score->create_score();
        REQUIRE(nscore);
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
    REQUIRE(ScoreRW::save_source_score(master_score, "voices.mscx"));
    CHECK(
        ScoreComp::compare_files(ScoreRW::root_path() + "/" + ::parts_data_dir + "voices-ref.mscx", ScoreRW::scratch_path("voices.mscx")));
    delete master_score;
}

TEST("EngravingPartsTests/createPartAll") {
    MasterScore *score = ScoreRW::read_score(::parts_data_dir + "part-all.mscx");
    REQUIRE(score);
    CHECK(ScoreComp::save_compare_score(score, "part-all-1.mscx", ::parts_data_dir + "part-all.mscx"));
    TestUtils::create_parts(score, 2);
    CHECK(ScoreComp::save_compare_score(score, "part-all-parts.mscx", ::parts_data_dir + "part-all-parts.mscx"));
    delete score;
}

TEST("EngravingPartsTests/partExclusion") {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "partExclusion.mscx");
    REQUIRE(master_score);

    Score *part_score = TestUtils::create_part(master_score);
    REQUIRE(part_score);

    ScoreRW::save_score(master_score, "partExclusion.mscx");
    CHECK(ScoreComp::save_compare_score(part_score, "partExclusion-part-0.mscx", ::parts_data_dir + "partExclusion-part-0.mscx"));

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

    CHECK(ScoreComp::save_compare_score(part_score, "partExclusion-part-1.mscx", ::parts_data_dir + "partExclusion-part-1.mscx"));
    delete master_score;
}

TEST("EngravingPartsTests/reincluded_measure_start_clef_leaves_previous_measure_end_clef") {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "linked-ties.mscx");
    REQUIRE(master_score);

    Measure *first = master_score->first_measure();
    Measure *second = first->next_measure();
    REQUIRE(second);
    first->set_repeat_end(true);
    second->set_repeat_start(true);
    // Both clefs sit at the same tick, on either side of the repeat barlines.
    Clef *end_clef = add_clef(first, first->ticks(), ClefType::F, ClefToBarlinePosition::BEFORE);
    Clef *start_clef = add_clef(second, Fraction(0, 1), ClefType::C3, ClefToBarlinePosition::AFTER);

    Score *part_score = TestUtils::create_part(master_score);
    REQUIRE(part_score);
    Measure *part_first = part_score->first_measure();
    Measure *part_second = part_first->next_measure();
    REQUIRE(part_second);
    REQUIRE(clef_at(part_first, part_first->ticks()) != nullptr);
    REQUIRE(clef_at(part_first, part_first->ticks()) == end_clef->find_linked_in_score(part_score));
    REQUIRE(clef_at(part_second, Fraction(0, 1)) != nullptr);
    REQUIRE(clef_at(part_second, Fraction(0, 1)) == start_clef->find_linked_in_score(part_score));

    start_clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, true);
    REQUIRE(clef_at(part_second, Fraction(0, 1)) == nullptr);
    REQUIRE(start_clef->find_linked_in_score(part_score) == nullptr);

    start_clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, false);

    CHECK(clef_at(first, first->ticks()) == end_clef);
    CHECK(end_clef->clef_type() == ClefType::F);
    CHECK(clef_at(second, Fraction(0, 1)) == start_clef);
    CHECK(start_clef->clef_type() == ClefType::C3);
    CHECK(!start_clef->is_linked(end_clef));

    Clef *part_end_clef = clef_at(part_first, part_first->ticks());
    REQUIRE(part_end_clef != nullptr);
    CHECK(part_end_clef->clef_type() == ClefType::F);
    CHECK(part_end_clef == end_clef->find_linked_in_score(part_score));

    Clef *part_start_clef = clef_at(part_second, Fraction(0, 1));
    REQUIRE(part_start_clef != nullptr);
    CHECK(part_start_clef->clef_type() == ClefType::C3);
    CHECK(part_start_clef == start_clef->find_linked_in_score(part_score));
    delete master_score;
}

TEST("EngravingPartsTests/reincluded_clef_closing_last_measure_stays_in_last_measure") {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "linked-ties.mscx");
    REQUIRE(master_score);

    Measure *last = master_score->last_measure();
    REQUIRE(last != master_score->first_measure());
    Clef *clef = add_clef(last, last->ticks(), ClefType::F, ClefToBarlinePosition::BEFORE);

    Score *part_score = TestUtils::create_part(master_score);
    REQUIRE(part_score);
    Measure *part_first = part_score->first_measure();
    Measure *part_last = part_score->last_measure();
    REQUIRE(part_last != part_first);
    REQUIRE(clef_at(part_last, part_last->ticks()) != nullptr);

    clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, true);
    REQUIRE(clef_at(part_last, part_last->ticks()) == nullptr);

    clef->change_property(Pid::EXCLUDE_FROM_OTHER_PARTS, false);

    CHECK(clef_at(last, last->ticks()) == clef);
    Clef *part_clef = clef_at(part_last, part_last->ticks());
    REQUIRE(part_clef != nullptr);
    CHECK(part_clef->clef_type() == ClefType::F);
    CHECK(part_clef == clef->find_linked_in_score(part_score));
    CHECK(clef_at(part_first, part_first->ticks()) == nullptr);
    delete master_score;
}

TEST("EngravingPartsTests/partPropertyLinking") {
    MasterScore *master_score = ScoreRW::read_score(::parts_data_dir + "partPropertyLinking.mscx");
    REQUIRE(master_score);

    Score *part_score = TestUtils::create_part(master_score);
    REQUIRE(part_score);

    ScoreRW::save_score(master_score, "partPropertyLinking.mscx");
    CHECK(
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
    REQUIRE(dynamic);
    Dynamic *test_item = to_dynamic(dynamic->find_linked_in_score(part_score));
    REQUIRE(test_item);

    test_item->change_property(Pid::PLACEMENT, PropertyValue::from_value(PlacementV::ABOVE), PropertyFlags::NOSTYLE);
    test_item->change_property(Pid::MUSICAL_SYMBOLS_SCALE, PropertyValue::from_value(1.2), PropertyFlags::NOSTYLE);
    CHECK(!test_item->is_position_linked_to_master());
    CHECK(!test_item->is_appearance_linked_to_master());
    CHECK(
        ScoreComp::save_compare_score(part_score, "partPropertyLinking-part-1.mscx", ::parts_data_dir + "partPropertyLinking-part-1.mscx"));

    test_item->change_property(Pid::POSITION_LINKED_TO_MASTER, true, PropertyFlags::NOSTYLE);
    test_item->change_property(Pid::APPEARANCE_LINKED_TO_MASTER, true, PropertyFlags::NOSTYLE);
    CHECK(
        ScoreComp::save_compare_score(part_score, "partPropertyLinking-part-0.mscx", ::parts_data_dir + "partPropertyLinking-part-0.mscx"));
    delete master_score;
}

TEST("EngravingPartsTests/partTies") {
    const loia::String test = "linked-ties";
    MasterScore *score = ScoreRW::read_score(::parts_data_dir + test + ".mscx");
    REQUIRE(score);
    create_linked_staff(score);
    CHECK(ScoreComp::save_compare_score(score, test + "-1.mscx", ::parts_data_dir + test + "-1.mscx"));
    TestUtils::create_part(score);
    CHECK(ScoreComp::save_compare_score(score, test + "-parts.mscx", ::parts_data_dir + test + "-parts.mscx"));
    delete score;
}

TEST("EngravingPartsTests/inputFromParts") {
    Score *score = ScoreRW::read_score(::parts_data_dir + "input-from-parts.mscz");
    REQUIRE(score);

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
        REQUIRE(part, "{}", c.name);

        Measure *measure = part->first_measure();
        for (int i = 0; i < c.measure_offset; ++i) {
            measure = measure->next_measure();
        }
        Segment *part_segment = measure->find_first_r(SegmentType::CHORD_REST, Fraction(0, 1));
        REQUIRE(part_segment, "{}", c.name);
        part->set_note_rest(part_segment, c.voice, NoteVal(60), Fraction(1, 1));

        Segment *score_segment = score->tick2segment(part_segment->tick(), true, SegmentType::CHORD_REST);
        REQUIRE(score_segment, "{}", c.name);
        CHECK(to_chord(score_segment->element(staff2track(c.staff) + c.voice)), "{}", c.name);
    }
    delete score;
}

TEST("EngravingPartsTests/crossMeasureUpwardGlissExcerpt") {
    MasterScore *master = ScoreRW::read_score(::parts_data_dir + "cross-measure-gliss.mscx");
    REQUIRE(master);
    const Note *original = to_chord(master->first_measure()->first_chord_rest(4))->up_note();
    REQUIRE(original->pitch() == 48);
    REQUIRE(original->spanner_for().size() == 1u);
    REQUIRE(to_note(original->spanner_for().front()->end_element())->pitch() == 84);
    REQUIRE(original->spanner_for().front()->end_element()->find_measure() == master->first_measure()->next_measure());
    REQUIRE(original->spanner_for().front()->end_element()->track() == 0u);
    Score *part = TestUtils::create_part(master, 0);
    REQUIRE(part);
    part->do_layout();
    const Note *cloned = to_chord(part->first_measure()->first_chord_rest(4))->up_note();
    REQUIRE(cloned->spanner_for().size() == 1u);
    CHECK(cloned->spanner_for().front()->end_element()->track() == 0u);
    CHECK(cloned->pitch() == 48);
    CHECK(cloned->spanner_for().front()->start_element() == cloned);
    CHECK(cloned->spanner_for().front()->end_element()->score() == part);
    CHECK(cloned->spanner_for().front()->end_element()->find_measure() == part->first_measure()->next_measure());
    CHECK(to_note(cloned->spanner_for().front()->end_element())->pitch() == 84);
    delete master;
}
