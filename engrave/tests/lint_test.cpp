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
    CHECK(any_of_in(report->skipped_rules, [](auto rule) { return rule == LintRule::LYRIC_CROWDING; }));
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

TEST("Lint/LyricCrowdingDetectsTightWordsAndClearsWithLyricsMinDistance") {
    auto doc = open_fixture(piano_score_xml(R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>eighth</durationType><Lyrics><text>peers</text></Lyrics><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><text>through</text></Lyrics><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><syllabic>begin</syllabic><text>sil</text></Lyrics><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><syllabic>end</syllabic><text>ver</text></Lyrics><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><text>shadows</text></Lyrics><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><text>across</text></Lyrics><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><text>distant</text></Lyrics><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><text>mountains</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>)"));
    REQUIRE(doc);

    auto source_only = (*doc)->lint({.geometry = false});
    REQUIRE(source_only);
    CHECK(any_of_in(source_only->skipped_rules, [](auto rule) { return rule == LintRule::LYRIC_CROWDING; }));
    CHECK(none_of_in(source_only->findings, [](const auto &f) { return f.rule == LintRule::LYRIC_CROWDING; }));

    auto tight = (*doc)->lint({.geometry = true});
    REQUIRE(tight);
    CHECK(tight->skipped_rules.empty());
    CHECK(any_of_in(tight->findings, [](const auto &f) {
        return f.rule == LintRule::LYRIC_CROWDING && f.severity == Severity::WARNING && f.at.measure_index == 0 &&
               f.at.printed_measure == 1 && f.at.staff == 0 && f.elements.size() == 2u && f.message.contains("peers") &&
               f.message.contains("through") && f.message.contains("lyricsMinDistance");
    }));
    // Intra-word hyphenated syllables ("sil" -> "ver") must NOT be flagged.
    CHECK(none_of_in(tight->findings, [](const auto &f) {
        return f.rule == LintRule::LYRIC_CROWDING && f.message.contains("'sil'") && f.message.contains("'ver'");
    }));

    REQUIRE(!refused((*doc)->edit(make_batch(SetStyle{{}, "lyricsMinDistance", 0.75}))));
    auto relaxed = (*doc)->lint({.geometry = true});
    REQUIRE(relaxed);
    CHECK(none_of_in(relaxed->findings, [](const auto &f) { return f.rule == LintRule::LYRIC_CROWDING; }));
}
