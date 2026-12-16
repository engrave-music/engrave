// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MuseScore Limited and others

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import engrave.io.mscx;
import engrave.api.internal;
import engrave.score.test_utils;

using namespace engrave::score;
using namespace engrave::base::io;

namespace {
constexpr int k_num_measures = 10;

void set_part_visible(Part *part, bool visible) {
    auto &master = *part->master_score();
    engrave::assign_missing_ids(master);
    engrave::api::EditContext context(master);
    auto prepared = engrave::api::prepare(context, engrave::SetProperty{engrave::from_engine(part->eid()), "visible", visible});
    REQUIRE(prepared, "{}", prepared.error().message.c_str());
    const auto result = (*prepared)(context);
    REQUIRE(result, "{}", result.error().message.c_str());
}

// Two single-staff instruments: upper has notes only in measures 1 and 10 (forming an 8-bar MM rest),
// lower has a note in `hidden_note_measure` and is hidden at part level only (staff stays visible).
loia::Box<MasterScore> make_score_with_hidden_part(int hidden_note_measure) {
    auto score = loia::make_box<MasterScore>(ScoreRW::services());
    for (int i = 0; i < 2; ++i) {
        Part *part = Factory::create_part(score.get());
        score->append_part(part);
        score->append_staff(Factory::create_staff(part));
    }
    score->append_measures(k_num_measures);
    score->mutation_session()->run([&] {
        auto add_note = [&](int measure_number, staff_idx_t staff_idx) {
            Segment *seg = score->cr_measure(measure_number - 1)->first(SegmentType::CHORD_REST);
            const auto plan = plan_rhythm({.score = score.get(),
                                           .track = staff2track(staff_idx),
                                           .tick = seg->tick(),
                                           .duration = {{1, 4}},
                                           .notes = loia::Vec<NoteVal>::of(NoteVal(60))});
            REQUIRE(plan);
            REQUIRE(apply_rhythm(*plan, *score->mutation_session()));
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
    CHECK(writer.open());
    CHECK(MscSaver().write_mscz(score, writer));
    writer.close();
    return data;
}

loia::Box<MasterScore> load_mscz(loia::Vec<loia::u8> data) {
    Buffer buffer(&data);
    MscReader::Params params;
    params.device = &buffer;
    MscReader reader(params);
    CHECK(reader.open());
    auto score = loia::make_box<MasterScore>(ScoreRW::services());
    score->set_file_path({});
    CHECK(MscLoader().load_mscz(score.get(), reader, nullptr, /*ignoreVersionError*/ true));
    score->do_layout();
    return score;
}

using MmRest = loia::Pair<int, int>;

loia::Vec<MmRest> mm_rests(Score *score) {
    score->ensure_layout();
    loia::Vec<MmRest> result;
    for (const Measure *m = score->first_measure(); m; m = m->next_measure()) {
        if (const Measure *mm = m->mm_rest()) {
            result.push_back({static_cast<int>(m->measure_index()) + 1, mm->mm_rest_count()});
        }
    }
    return result;
}
} // namespace

TEST("EngravingSaveHiddenPartsTests/SavingDoesNotChangeOrRelayoutTheScore") {
    auto score = make_score_with_hidden_part(5);
    REQUIRE(mm_rests(score.get()) == (loia::Vec<MmRest>::of(MmRest{2, 8})));

    const loia::Vec<System *> systems_before = score->systems();
    const Measure *mm_rest_before = score->cr_measure(1)->mm_rest();
    const auto source_revision_before = score->source_revision();

    save_mscz(score.get());

    // Saving must not re-layout (which frees systems/MM rests held by concurrent readers) or mutate the score.
    CHECK(score->systems() == systems_before);
    CHECK(score->cr_measure(1)->mm_rest() == mm_rest_before);
    CHECK(!score->parts().back()->show());
    CHECK(score->source_revision() == source_revision_before);
}

TEST("EngravingSaveHiddenPartsTests/HiddenInstrumentSurvivesSaveAndReload") {
    auto score = make_score_with_hidden_part(5);
    REQUIRE(mm_rests(score.get()) == (loia::Vec<MmRest>::of(MmRest{2, 8})));

    auto reloaded = load_mscz(save_mscz(score.get()));

    REQUIRE(reloaded->parts().size() == 2u);
    CHECK(!reloaded->parts().back()->show());
    REQUIRE(reloaded->nmeasures() == k_num_measures);
    const EngravingItem *hidden_item = reloaded->cr_measure(4)->first(SegmentType::CHORD_REST)->element(1 * ::engrave::score::voices);
    CHECK((hidden_item && hidden_item->is_chord()));
    CHECK(mm_rests(reloaded.get()) == mm_rests(score.get()));

    for (MasterScore *s : loia::Array{score.get(), reloaded.get()}) {
        s->mutation_session()->run([&] {
            for (Part *part : s->parts()) {
                set_part_visible(part, true);
            }
        });
    }

    CHECK(mm_rests(score.get()) == (loia::Vec<MmRest>::of(MmRest{2, 3}, MmRest{6, 4})));
    CHECK(mm_rests(reloaded.get()) == mm_rests(score.get()));
}
