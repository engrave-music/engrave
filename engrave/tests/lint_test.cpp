#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

TEST("Lint/SourceFindingsNeedNoLayout") {
    auto doc = open_fixture(piano_score_xml(R"(<Measure><voice>
<Harmony><harmonyInfo><name>???</name></harmonyInfo></Harmony>
<Harmony><harmonyInfo><root>14</root></harmonyInfo></Harmony>
<Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice>
<voice><Rest><durationType>whole</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>)"));
    REQUIRE(doc);
    auto &master = read_test::master_of(**doc);
    auto report = (*doc)->lint();
    REQUIRE(report);
    for (auto rule : {LintRule::VISIBLE_REST_IN_EMPTY_VOICE, LintRule::CHORD_SYMBOL_UNPARSED, LintRule::CHORD_SYMBOL_DUPLICATE}) {
        CHECK(any_of_in(report->findings, [&](const auto &f) { return f.rule == rule && f.at.measure_index == 0 && !f.elements.empty(); }));
    }
    CHECK(any_of_in(report->skipped_rules, [](auto rule) { return rule == LintRule::ONE_BAR_SYSTEM; }));
    CHECK((*doc)->lint({.first_measure = 1})->findings.empty());
    auto edited = (*doc)->edit(make_batch(add_mark(DynamicMark{"f"}, onset(0))));
    REQUIRE(!refused(edited));
    CHECK(!edited->findings.empty());
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
    auto bad = (*doc)->lint({.last_measure = 2});
    REQUIRE(!bad);
    CHECK(bad.error().reason == Reason::INDEX_OUT_OF_RANGE);
    REQUIRE(bad.error().range);
    CHECK(bad.error().range->count == 2u);
    auto failed = (*doc)->edit(make_batch(single(0, 60, 5)));
    REQUIRE((failed && failed->rejection));
    const auto &error = failed->rejection->error;
    CHECK(error.reason == Reason::INDEX_OUT_OF_RANGE);
    REQUIRE(error.at);
    CHECK(error.at->measure_index == 5);
    CHECK(error.field.value_or("") == "at");
    CHECK(!clipping_finding({}));
    CHECK(clipping_finding({.peak_sample = 1.5f, .clipped_samples = 1})->rule == LintRule::AUDIO_CLIPPING);
}
