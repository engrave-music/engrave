// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MuseScore Limited and others

#include <initializer_list>
#include <memory>
#include <vector>

#include <gtest/gtest.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/api/handles.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/infrastructure/mscwriter.h"
#include "engraving/rw/mscloader.h"
#include "engraving/rw/mscsaver.h"
#include "engraving/tests/utils/scorerw.h"
#include "global/io/buffer.h"

using namespace mu::engraving;
using namespace muse::io;

namespace {
constexpr int k_num_measures = 10;

void set_part_visible(Part *part, bool visible) {
    auto &master = *part->master_score();
    engrave::assign_missing_ids(master);
    engrave::api::EditContext context(master);
    auto prepared = engrave::api::prepare(context, engrave::SetProperty{engrave::from_engine(part->eid()), "visible", visible});
    ASSERT_TRUE(prepared) << prepared.error().message.c_str();
    const auto result = (*prepared)(context);
    ASSERT_TRUE(result) << result.error().message.c_str();
}

// Two single-staff instruments: upper has notes only in measures 1 and 10 (forming an 8-bar MM rest),
// lower has a note in `hidden_note_measure` and is hidden at part level only (staff stays visible).
std::unique_ptr<MasterScore> make_score_with_hidden_part(int hidden_note_measure) {
    std::unique_ptr<MasterScore> score(new MasterScore(ScoreRW::services()));
    for (int i = 0; i < 2; ++i) {
        Part *part = Factory::create_part(score.get());
        score->append_part(part);
        score->append_staff(Factory::create_staff(part));
    }
    score->append_measures(k_num_measures);
    score->mutation_session()->run([&] {
        auto add_note = [&](int measure_number, staff_idx_t staff_idx) {
            Segment *seg = score->cr_measure(measure_number - 1)->first(SegmentType::CHORD_REST);
            score->set_note_rest(seg, staff_idx * ::mu::engraving::voices, NoteVal(60), Fraction(1, 4));
        };
        add_note(1, 0);
        add_note(k_num_measures, 0);
        add_note(hidden_note_measure, 1);
        score->change_style_val(Sid::CREATE_MULTI_MEASURE_RESTS, true);
        set_part_visible(score->parts().back(), false);
    });
    return score;
}

loia::Vec<loia::u8> save_mscz(MasterScore *score) {
    score->ensure_layout();
    loia::Vec<loia::u8> data;
    Buffer buffer(&data);
    MscWriter::Params params;
    params.device = &buffer;
    MscWriter writer(params);
    EXPECT_TRUE(writer.open());
    EXPECT_TRUE(MscSaver().write_mscz(score, writer));
    writer.close();
    return data;
}

std::unique_ptr<MasterScore> load_mscz(loia::Vec<loia::u8> data) {
    Buffer buffer(&data);
    MscReader::Params params;
    params.device = &buffer;
    MscReader reader(params);
    EXPECT_TRUE(reader.open());
    std::unique_ptr<MasterScore> score(new MasterScore(ScoreRW::services()));
    score->set_file_path({});
    EXPECT_TRUE(MscLoader().load_mscz(score.get(), reader, nullptr, /*ignoreVersionError*/ true));
    score->do_layout();
    return score;
}

std::vector<loia::Pair<int, int>> mm_rests(Score *score) {
    score->ensure_layout();
    std::vector<loia::Pair<int, int>> result;
    for (const Measure *m = score->first_measure(); m; m = m->next_measure()) {
        if (const Measure *mm = m->mm_rest()) {
            result.push_back({static_cast<int>(m->measure_index()) + 1, mm->mm_rest_count()});
        }
    }
    return result;
}
} // namespace

TEST(EngravingSaveHiddenPartsTests, SavingDoesNotChangeOrRelayoutTheScore) {
    auto score = make_score_with_hidden_part(5);
    ASSERT_EQ(mm_rests(score.get()), (std::vector<loia::Pair<int, int>>{{2, 8}}));

    const loia::Vec<System *> systems_before = score->systems();
    const Measure *mm_rest_before = score->cr_measure(1)->mm_rest();
    const auto source_revision_before = score->source_revision();

    save_mscz(score.get());

    // Saving must not re-layout (which frees systems/MM rests held by concurrent readers) or mutate the score.
    EXPECT_EQ(score->systems(), systems_before);
    EXPECT_EQ(score->cr_measure(1)->mm_rest(), mm_rest_before);
    EXPECT_FALSE(score->parts().back()->show());
    EXPECT_EQ(score->source_revision(), source_revision_before);
}

TEST(EngravingSaveHiddenPartsTests, HiddenInstrumentSurvivesSaveAndReload) {
    auto score = make_score_with_hidden_part(5);
    ASSERT_EQ(mm_rests(score.get()), (std::vector<loia::Pair<int, int>>{{2, 8}}));

    auto reloaded = load_mscz(save_mscz(score.get()));

    ASSERT_EQ(reloaded->parts().size(), 2u);
    EXPECT_FALSE(reloaded->parts().back()->show());
    ASSERT_EQ(reloaded->nmeasures(), k_num_measures);
    const EngravingItem *hidden_item = reloaded->cr_measure(4)->first(SegmentType::CHORD_REST)->element(1 * ::mu::engraving::voices);
    EXPECT_TRUE(hidden_item && hidden_item->is_chord());
    EXPECT_EQ(mm_rests(reloaded.get()), mm_rests(score.get()));

    for (MasterScore *s : {score.get(), reloaded.get()}) {
        s->mutation_session()->run([&] {
            for (Part *part : s->parts()) {
                set_part_visible(part, true);
            }
        });
    }

    EXPECT_EQ(mm_rests(score.get()), (std::vector<loia::Pair<int, int>>{{2, 3}, {6, 4}}));
    EXPECT_EQ(mm_rests(reloaded.get()), mm_rests(score.get()));
}
