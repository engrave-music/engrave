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
    for (auto rule : {LintRule::LYRIC_CROWDING, LintRule::LYRIC_HYPHEN_BARLINE_COLLISION, LintRule::TUPLET_ARTICULATION_COLLISION,
                      LintRule::INTER_SYSTEM_PROXIMITY}) {
        CHECK(any_of_in(source_only->skipped_rules, [&](auto r) { return r == rule; }));
    }
    CHECK(none_of_in(source_only->findings, [](const auto &f) { return f.rule == LintRule::LYRIC_CROWDING; }));

    auto tight = (*doc)->lint({.geometry = true});
    REQUIRE(tight);
    CHECK(tight->skipped_rules.empty());
    CHECK(any_of_in(tight->findings, [](const auto &f) {
        return f.rule == LintRule::LYRIC_CROWDING && f.severity == Severity::WARNING && f.at.measure_index == 0 &&
               f.at.printed_measure == 1 && f.at.staff == 0 && f.elements.size() == 2u && f.message.contains("peers") &&
               f.message.contains("through") && f.message.contains("lyricsMinDistance") && f.gap_sp.has_value() &&
               f.threshold_sp.has_value() && *f.gap_sp < *f.threshold_sp && f.page == loia::Optional<int>(0) &&
               f.system == loia::Optional<int>(0);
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

TEST("Lint/LyricOnTiedNoteFlagsTiedChordsWithoutLayout") {
    constexpr loia::StrView tied_xml = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Lyrics><text>moon</text></Lyrics>
<Note><Spanner type="Tie"><Tie/><next><location><fractions>1/4</fractions></location></next></Spanner><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Lyrics><text>moon</text></Lyrics>
<Note><Spanner type="Tie"><prev><location><fractions>-1/4</fractions></location></prev></Spanner><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Lyrics><text>fresh</text></Lyrics>
<Note><Spanner type="Tie"><Tie/><next><location><fractions>1/4</fractions></location></next></Spanner><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Lyrics><text>partial</text></Lyrics>
<Note><Spanner type="Tie"><prev><location><fractions>-1/4</fractions></location></prev></Spanner><pitch>64</pitch><tpc>18</tpc></Note>
<Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>half</durationType>
<Note><Spanner type="Tie"><Tie/><next><location><fractions>1/2</fractions></location></next></Spanner><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Lyrics><text>_</text></Lyrics>
<Note><Spanner type="Tie"><prev><location><fractions>-1/2</fractions></location></prev></Spanner><pitch>62</pitch><tpc>16</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto doc = open_fixture(tied_xml);
    REQUIRE(doc);

    const auto &master = read_test::master_of(**doc);
    auto report = (*doc)->lint({.geometry = false});
    REQUIRE(report);
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);

    loia::usize hits = 0;
    for (const auto &f : report->findings) {
        if (f.rule != LintRule::LYRIC_ON_TIED_NOTE) continue;
        ++hits;
        CHECK(f.severity == Severity::WARNING);
        CHECK(f.at.measure_index == 0);
        CHECK(f.at.offset == (Fraction{1, 4}));
        CHECK(f.message.contains("moon"));
        CHECK(!f.elements.empty());
    }
    // Only the fully tied-in chord carrying "moon" is flagged (neither partial-tie nor "_" placeholder).
    CHECK(hits == 1u);
}

TEST("Lint/LyricHyphenBarlineCollisionFlagsAndClearsWithPosition") {
    // Reproduces City Blue m9-10: grand-staff piano barline spanning staff 1 -> staff 2 intersects
    // the hyphen in "Some-day" between staves; setting position='right' on "Some" clears it.
    constexpr loia::StrView grand_staff_xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff><barLineSpan>1</barLineSpan></Staff><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Lyrics><syllabic>begin</syllabic><text>Some</text></Lyrics><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>eighth</durationType><Lyrics><syllabic>end</syllabic><text>day</text></Lyrics><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Rest><durationType>eighth</durationType></Rest><Rest><durationType>quarter</durationType></Rest><Rest><durationType>half</durationType></Rest>
</voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
</Staff>
<Staff id="2">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
</Staff>
</Score></museScore>)";
    auto doc = open_fixture(grand_staff_xml);
    REQUIRE(doc);

    auto geom = (*doc)->lint({.geometry = true});
    REQUIRE(geom);
    CHECK(any_of_in(geom->findings, [](const auto &f) {
        return f.rule == LintRule::LYRIC_HYPHEN_BARLINE_COLLISION && f.severity == Severity::WARNING && f.message.contains("Some") &&
               f.page == loia::Optional<int>(0) && f.system == loia::Optional<int>(0) && f.gap_sp.has_value() && f.threshold_sp.has_value();
    }));

    // Setting position='right' on "Some" (matching the City Blue m9 fix) moves the hyphen clear of the barline.
    auto lyrics = (*doc)->query({.types = loia::Vec<loia::String>::of("Lyrics")});
    REQUIRE((lyrics && lyrics->elements.size() == 2u));
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{lyrics->elements[0].id, "position", Enum{"right"}}))));
    auto cleared = (*doc)->lint({.geometry = true});
    REQUIRE(cleared);
    CHECK(none_of_in(cleared->findings, [](const auto &f) { return f.rule == LintRule::LYRIC_HYPHEN_BARLINE_COLLISION; }));
}

TEST("Lint/TupletArticulationCollisionFlagsAndClears") {
    // Reproduces City Blue m33/m41: triplet numeral colliding with an accent articulation on the same staff.
    auto doc = open_fixture(piano_score_xml(R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><eid>T_1</eid><direction>up</direction><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote>
<Number><style>tuplet</style><text>3</text></Number></Tuplet>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Articulation><subtype>articAccentAbove</subtype><autoplace>0</autoplace><offset x="0" y="-6.8"/></Articulation>
<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<endTuplet/>
<Rest><durationType>quarter</durationType></Rest><Rest><durationType>half</durationType></Rest>
</voice></Measure>)"));
    REQUIRE(doc);

    auto report = (*doc)->lint({.geometry = true});
    REQUIRE(report);
    CHECK(any_of_in(report->findings, [](const auto &f) {
        return f.rule == LintRule::TUPLET_ARTICULATION_COLLISION && f.severity == Severity::WARNING && f.gap_sp.has_value() &&
               f.threshold_sp.has_value() && *f.gap_sp < *f.threshold_sp && f.page == loia::Optional<int>(0) &&
               f.system == loia::Optional<int>(0) && f.elements.size() == 2u;
    }));

    // Flipping the tuplet direction to down clears the collision with the above-staff accent.
    auto tuplets = (*doc)->query({.types = loia::Vec<loia::String>::of("Tuplet")});
    REQUIRE((tuplets && tuplets->elements.size() == 1u));
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{tuplets->elements[0].id, "direction", Enum{"down"}}))));
    auto cleared = (*doc)->lint({.geometry = true});
    REQUIRE(cleared);
    CHECK(none_of_in(cleared->findings, [](const auto &f) { return f.rule == LintRule::TUPLET_ARTICULATION_COLLISION; }));
}

TEST("Lint/InterSystemProximityFlagsTightSystemsAndClears") {
    constexpr loia::StrView tight_systems_xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Style><minSystemDistance>0.5</minSystemDistance><maxSystemDistance>0.5</maxSystemDistance></Style>
<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Lyrics><autoplace>0</autoplace><offset x="0" y="7.5"/><text>low-system-one</text></Lyrics><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
</voice><LayoutBreak><subtype>line</subtype></LayoutBreak></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Lyrics><placement>above</placement><autoplace>0</autoplace><offset x="0" y="-4"/><text>high-system-two</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto doc = open_fixture(tight_systems_xml);
    REQUIRE(doc);

    auto tight = (*doc)->lint({.geometry = true});
    REQUIRE(tight);
    CHECK(any_of_in(tight->findings, [](const auto &f) {
        return f.rule == LintRule::INTER_SYSTEM_PROXIMITY && f.severity == Severity::WARNING && f.gap_sp.has_value() &&
               f.threshold_sp.has_value() && *f.gap_sp < *f.threshold_sp && f.page == loia::Optional<int>(0) &&
               f.system == loia::Optional<int>(1) && f.elements.size() == 2u;
    }));

    REQUIRE(!refused((*doc)->edit(make_batch(SetStyle{{}, "enableVerticalSpread", false}, SetStyle{{}, "minSystemDistance", 22.0},
                                             SetStyle{{}, "maxSystemDistance", 22.0}))));
    auto spaced = (*doc)->lint({.geometry = true});
    REQUIRE(spaced);
    CHECK(none_of_in(spaced->findings, [](const auto &f) { return f.rule == LintRule::INTER_SYSTEM_PROXIMITY; }));
}

TEST("Lint/InterSystemProximityRespectsPerSystemHiddenEmptyStaves") {
    constexpr loia::StrView hidden_staff_xml = R"(<museScore version="5.00"><Score><Division>480</Division>
<Style><hideEmptyStaves>1</hideEmptyStaves><dontHideStavesInFirstSystem>0</dontHideStavesInFirstSystem>
<minSystemDistance>0.5</minSystemDistance><maxSystemDistance>0.5</maxSystemDistance></Style>
<Part id="1"><Staff/><trackName>Voice</trackName><Instrument id="voice"/></Part>
<Part id="2"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Lyrics><autoplace>0</autoplace><offset x="0" y="7.5"/><text>low-sys-one</text></Lyrics><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
</voice><LayoutBreak><subtype>line</subtype></LayoutBreak></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Lyrics><placement>above</placement><autoplace>0</autoplace><offset x="0" y="-4"/><text>high-sys-two</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure></Staff>
<Staff id="2">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><durationType>whole</durationType><Note><pitch>48</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
</Staff></Score></museScore>)";
    auto doc = open_fixture(hidden_staff_xml);
    REQUIRE(doc);

    auto report = (*doc)->lint({.geometry = true});
    REQUIRE(report);
    // Staff 2 is empty and hidden on system 1, so system 1's actual bottom visible staff is staff 1.
    CHECK(any_of_in(report->findings, [](const auto &f) {
        return f.rule == LintRule::INTER_SYSTEM_PROXIMITY && f.severity == Severity::WARNING && f.gap_sp.has_value() &&
               f.threshold_sp.has_value() && *f.gap_sp < *f.threshold_sp && f.page == loia::Optional<int>(0) &&
               f.system == loia::Optional<int>(1);
    }));
}

TEST("Query/VisibleFlagAndSpannerBoundingBoxes") {
    auto doc = open_fixture(piano_score_xml(R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Dynamic><subtype>mf</subtype><text>mf</text></Dynamic>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Dynamic><visible>0</visible><subtype>p</subtype><text>p</text></Dynamic>
<Chord><durationType>half</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure>)"));
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(AddSpanner{"Slur", onset(0), onset(1), {}}, AddSpanner{"HairPin", onset(0), onset(2), {}}))));

    auto dynamics = (*doc)->query({.types = loia::Vec<loia::String>::of("Dynamic"), .layout_boxes = true});
    REQUIRE((dynamics && dynamics->elements.size() == 2u));
    CHECK(dynamics->elements[0].visible);
    CHECK(!dynamics->elements[1].visible);

    auto slurs = (*doc)->query({.types = loia::Vec<loia::String>::of("Slur"), .layout_boxes = true});
    REQUIRE((slurs && slurs->elements.size() == 1u));
    CHECK(slurs->elements[0].visible);
    REQUIRE(slurs->elements[0].box.has_value());
    CHECK(slurs->elements[0].box->width > 0.0);
    CHECK(slurs->elements[0].box->height > 0.0);

    auto hairpins = (*doc)->query({.types = loia::Vec<loia::String>::of("HairPin"), .layout_boxes = true});
    REQUIRE((hairpins && hairpins->elements.size() == 1u));
    CHECK(hairpins->elements[0].visible);
    REQUIRE(hairpins->elements[0].box.has_value());
    CHECK(hairpins->elements[0].box->width > 0.0);
    CHECK(hairpins->elements[0].box->height > 0.0);
}
