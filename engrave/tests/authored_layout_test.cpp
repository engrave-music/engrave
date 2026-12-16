// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import engrave.io.mscx;
import engrave.test_core;

using namespace handles_test;

namespace {
using namespace engrave::score;

constexpr auto decorated = R"(<museScore version="4.70"><Score><Division>480</Division>
<Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><multiMeasureRest>2</multiMeasureRest><vspacerFixed>5.5</vspacerFixed>
<voice><Rest><durationType>measure</durationType><duration>2/1</duration>
<mmRestNumberOffset>1.5</mmRestNumberOffset><mmRestNumberVisible>0</mmRestNumberVisible>
<color r="34" g="56" b="78" a="255"/><Symbol><name>accidentalSharp</name></Symbol>
<NoteDot><visible>0</visible></NoteDot></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff></Score></museScore>)";

constexpr auto notes = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Rest><dots>1</dots><durationType>half</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff></Score></museScore>)";

void toggle(engrave::Document &doc, bool enabled) {
    const auto result = doc.edit(engrave::harness::make_batch(engrave::SetStyle{{}, "createMultiMeasureRests", enabled}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection);
}

template <typename CheckWarm>
void check_exports(engrave::Document &doc, CheckWarm check_warm) {
    auto &score = master_of(doc);
    auto capture = [](engrave::Document &source) {
        loia::Vec<loia::String> data;
        for (auto *version : {"5.00", "4.70"}) {
            auto out = source.export_score_with_warnings({.format = engrave::Format::MSCX, .native_version = version});
            CHECK(out, "{}", out.error().message.c_str());
            if (!out) continue;
            data.push_back(text_of(out->bytes));
            for (const auto &warning : out->warnings)
                data.push_back(loia::format("{} {} {} {}", warning.code, warning.message, warning.object->kind, warning.object->id));
        }
        return data;
    };
    const auto cold = capture(doc);
    REQUIRE(!cold.empty());
    expect_no_layout(score);
    REQUIRE(doc.render({.format = engrave::RenderFormat::SVG}));
    check_warm();
    CHECK(cold == capture(doc));
    score.layout_data_store()->clear();
    CHECK(cold == capture(doc));
    auto copy = open_text(cold.front());
    REQUIRE(copy);
    CHECK(cold == capture(**copy));
    expect_no_layout(master_of(**copy));
}

void check_exports(engrave::Document &doc) {
    check_exports(doc, [] {});
}

TEST("AuthoredLayout/HarpPedalDiagramNativeParity") {
    auto doc = open_text(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Harp</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
<HarpPedalDiagram><pedalState><string name="1">2</string></pedalState></HarpPedalDiagram>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff></Score></museScore>)");
    REQUIRE(doc);
    auto &score = master_of(**doc);
    HarpPedalDiagram *diagram = nullptr;
    for (auto *object : engrave::document_objects(score)) {
        if (object->is_harp_pedal_diagram()) diagram = to_harp_pedal_diagram(object);
    }
    REQUIRE(diagram);
    const auto text = diagram->xml_text();
    const auto plain = diagram->plain_text();
    const auto flags = diagram->property_flags(Pid::TEXT);
    REQUIRE(text != diagram->create_diagram_text());
    check_exports(**doc, [&] {
        CHECK(diagram->xml_text() == text);
        CHECK(diagram->plain_text() == plain);
        CHECK(diagram->property_flags(Pid::TEXT) == flags);
        CHECK(!diagram->ldata()->blocks.empty());
        CHECK(diagram->ldata()->bbox().width() > 0.0);
    });
}

TEST("AuthoredLayout/GeneratedLyricsLineNativeParity") {
    auto doc = open_text(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Voice</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
<Chord><durationType>quarter</durationType><Lyrics><syllabic>begin</syllabic><text>hel</text></Lyrics><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Lyrics><syllabic>end</syllabic><ticks_f>1/4</ticks_f><text>lo</text></Lyrics><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)");
    REQUIRE(doc);
    auto &score = master_of(**doc);
    REQUIRE(score.unmanaged_spanner_ids().empty());
    auto *first = score.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(first);
    auto *second = first->next(SegmentType::CHORD_REST);
    REQUIRE(second);
    auto *begin = to_chord(first->element(0))->lyrics(0, PlacementV::BELOW);
    auto *end = to_chord(second->element(0))->lyrics(0, PlacementV::BELOW);
    REQUIRE(begin);
    REQUIRE(end);
    check_exports(**doc, [&] {
        CHECK(score.unmanaged_spanner_ids().empty());
        CHECK(score.layout_data_store()->score_output().lyrics_lines.size() == 2u);
        for (auto *syllable : {begin, end}) {
            CHECK(syllable->separator_id().is_null());
            auto *line = syllable->rendered_separator();
            REQUIRE(line);
            CHECK(line->dom_id().is_layout_pool());
            CHECK(line->ownership_parent() == syllable);
            CHECK(line->is_end_melisma() == (syllable == end));
            REQUIRE(!line->lyrics_segments().empty());
            CHECK(!line->lyrics_segments().front().dashes.empty());
        }
    });
    CHECK(score.layout_data_store()->score_output().lyrics_lines.empty());
    CHECK(score.unmanaged_spanner_ids().empty());
}

TEST("AuthoredLayout/GeneratedMeasureNumberNativeParity") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *measure = score.first_measure()->next_measure();
    measure->set_measure_number_mode(MeasureNumberMode::SHOW);
    REQUIRE(!measure->mstaves()[0].measure_number());
    check_exports(**doc, [&] {
        CHECK(!measure->mstaves()[0].measure_number());
        auto *number = measure->rendered().measure_number(0);
        REQUIRE(number);
        CHECK(number->dom_id().is_layout_pool());
        CHECK(number->generated());
        CHECK(number->ownership_parent() == measure);
        CHECK(!number->ldata()->blocks.empty());
    });
    CHECK(!measure->mstaves()[0].measure_number());
}

TEST("AuthoredLayout/NativeParity") {
    for (const auto *name : {"golden/pedal.mscx", "mmr-boundary.mscx", "native-save-overrides.mscx"}) {
        INFO("{}", name);
        auto doc = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs", name));
        REQUIRE(doc);
        check_exports(**doc);
    }
}

TEST("AuthoredLayout/FretBarreAndFingeringNativeParity") {
    constexpr auto score = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Guitar</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
<FretDiagram><fretDiagram><string no="1"><dot fret="2">cross</dot></string>
<barre start="0" end="-1">2</barre></fretDiagram></FretDiagram>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc>
<Fingering><text>2</text></Fingering></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto doc = open_text(score);
    REQUIRE(doc);
    const auto xml = source_native(master_of(**doc));
    REQUIRE(xml.contains(R"(<dot fret="2">cross</dot>)"));
    REQUIRE(xml.contains("<barre "));
    REQUIRE(xml.contains("<Fingering>"));
    check_exports(**doc);
}

TEST("AuthoredLayout/LegacyDecoration") {
    auto doc = open_text(decorated);
    REQUIRE(doc);
    auto &master = master_of(**doc);
    const auto xml = source_native(master);
    CHECK(xml.contains("<MMRestDecoration last="));
    CHECK(xml.contains("<NoteDot>"));
    CHECK(xml.contains("<Symbol>"));
    auto legacy = (*doc)->export_score_with_warnings({.format = engrave::Format::MSCX, .native_version = "4.70"});
    REQUIRE(legacy);
    REQUIRE(!legacy->warnings.empty());
    CHECK(legacy->warnings.front().code == engrave::export_warning_code::mmrest_decoration);
    REQUIRE(legacy->warnings.front().object);
    CHECK(legacy->warnings.front().object->id == master.first_measure()->eid().to_string());
    expect_no_layout(master);
    auto copy = open_text(xml);
    REQUIRE(copy);
    auto &score = master_of(**copy);
    auto *first = score.first_measure();
    const AuthoredTarget target =
        MMRestDecorationTarget{first->source_handle(), first->next_measure()->source_handle(), 0, MMRestDecorationSlot::Rest};
    REQUIRE(get_authored(score, target, Pid::MMREST_NUMBER_OFFSET));
    CHECK(get_authored(score, target, Pid::MMREST_NUMBER_OFFSET)->value<Spatium>().val() == 1.5);
    const auto *dot = first->mstaves()[0].decorations.front().authored.find({AuthoredChildRole::DOT}, Pid::VISIBLE);
    REQUIRE(dot);
    CHECK(!dot->value.to_bool());
    CHECK(source_native(score) == xml);
    toggle(**copy, false);
    CHECK(!enumerate_authored(score).empty());
    CHECK(source_native(score).contains("<MMRestDecoration last="));
    expect_no_layout(score);
    REQUIRE((*copy)->render({.format = engrave::RenderFormat::SVG}));
    CHECK(!first->mm_rest());
    toggle(**copy, true);
    REQUIRE((*copy)->render({.format = engrave::RenderFormat::SVG}));
    auto *display = first->mm_rest();
    REQUIRE(display);
    auto *rest = to_mm_rest(display->first(SegmentType::CHORD_REST)->effective_element(0));
    REQUIRE(rest);
    CHECK(rest->number_offset().val() == 1.5);
    CHECK(!rest->get_property(Pid::MMREST_NUMBER_VISIBLE).to_bool());
    CHECK(rest->color() == Color(34, 56, 78));
    CHECK(rest->el().size() == 1u);
    REQUIRE(display->vspacer_down(0));
    CHECK(display->vspacer_down(0)->spacer_type() == SpacerType::FIXED);
    CHECK(display->vspacer_down(0)->gap().val() == 5.5);
    CHECK(source_native(score) == xml);
}

TEST("AuthoredLayout/RemoveDecorationChild") {
    auto doc = open_text(decorated);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    const auto &record = score.first_measure()->mstaves()[0].decorations.front();
    REQUIRE(record.children.size() == 1u);
    auto *symbol = score.resolve(record.children.front());
    const auto id = engine_id(*symbol);
    const auto handle = symbol->source_handle();
    const auto result = (*doc)->edit(engrave::harness::make_batch(engrave::Remove{id}));
    REQUIRE((result && !result->rejection));
    CHECK(record.children.empty());
    CHECK(!score.eid_register()->item_from_handle(handle));
    CHECK(!source_native(score).contains("<Symbol>"));
}

TEST("AuthoredLayout/DecorationRollback") {
    auto doc = open_text(decorated);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    const auto xml = source_native(score);
    const auto revision = score.source_revision();
    const auto first = score.first_measure()->source_handle();
    const auto last = score.first_measure()->next_measure()->source_handle();
    const AuthoredTarget target = MMRestDecorationTarget{first, last, 0, MMRestDecorationSlot::Rest};
    score.begin_transaction();
    score.mutation_session()->begin();
    REQUIRE(reset_authored(score, target, Pid::MMREST_NUMBER_OFFSET));
    CHECK(!get_authored(score, target, Pid::MMREST_NUMBER_OFFSET));
    REQUIRE(set_authored(score, target, Pid::COLOR, Color(1, 2, 3)));
    score.finish_transaction(false);
    CHECK(score.source_revision() == revision);
    CHECK(source_native(score) == xml);
    expect_no_layout(score);
}

TEST("AuthoredLayout/BracketAndLabelIdentity") {
    auto doc = open_path(engrave::fs::join(engrave::test::source_root(), "engrave/tests/data/write470/brackets.mscx"));
    REQUIRE(doc);
    auto &master = master_of(**doc);
    auto *measure = master.first_measure();
    auto *bracket = master.brackets(0)[0];
    const AuthoredTarget target = StaffBracket{master.staff(0)->source_handle(), 0};
    REQUIRE(set_authored(master, target, Pid::COLOR, Color(15, 45, 75)));
    REQUIRE(set_authored(master, MeasureDecoration{measure->source_handle(), 0, MeasureDecorationSlot::MeasureNumber}, Pid::COLOR,
                         Color(10, 20, 30)));
    auto *number = measure->mstaves()[0].measure_number();
    REQUIRE(number);
    const auto bracket_id = engine_id(*bracket);
    const auto label_id = engine_id(*number);
    auto copy = reopen(**doc);
    REQUIRE(copy);
    auto &score = master_of(**copy);
    expect_no_layout(score);
    REQUIRE((*copy)->render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(engrave::resolve(score, bracket_id));
    REQUIRE(engrave::resolve(score, label_id));
    CHECK(score.brackets(0)[0]->color() == Color(15, 45, 75));
}

TEST("AuthoredLayout/VisibleMeasureNumber") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    REQUIRE((*doc)->edit(engrave::harness::make_batch(engrave::SetLayoutBreak{engrave::MeasureIndex{0}, "line", true})));
    auto *measure = score.first_measure()->next_measure();
    measure->set_measure_number_mode(MeasureNumberMode::SHOW);
    REQUIRE(set_authored(score, MeasureDecoration{measure->source_handle(), 0, MeasureDecorationSlot::MeasureNumber}, Pid::COLOR,
                         Color(15, 45, 75)));
    auto *number = measure->mstaves()[0].measure_number();
    REQUIRE(number);
    const auto text = number->xml_text();
    const auto cold = source_native(score);
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
    CHECK(number->xml_text() == text);
    CHECK(!number->ldata()->blocks.empty());
    CHECK((source_native(score) == cold));

    // The persisted label must be removable even before its system exists.
    for (bool warm : {false, true}) {
        auto saved = open_text(cold);
        REQUIRE(saved);
        if (warm) REQUIRE((*saved)->render({.format = engrave::RenderFormat::SVG}));
        auto *bar = master_of(**saved).first_measure()->next_measure();
        REQUIRE(bar->measure_number_mode() == MeasureNumberMode::SHOW);
        CHECK(bar->show_measure_number_in_auto_mode() == warm);
        auto result = (*saved)->edit(engrave::harness::make_batch(engrave::Remove{engine_id(*number)}));
        REQUIRE((result && !result->rejection));
        CHECK(bar->measure_number_mode() == MeasureNumberMode::HIDE);
    }
}

TEST("AuthoredLayout/LockBoundaries") {
    for (bool warm : {false, true}) {
        auto doc = open_text(notes);
        REQUIRE(doc);
        auto &score = master_of(**doc);
        toggle(**doc, true);
        auto *first = score.first_measure();
        auto *second = first->next_measure();
        for (const auto &lock : loia::Array{RangeLock(first, first), RangeLock(second, second->next_measure())}) {
            score.add_system_lock(lock);
            score.add_page_lock(lock);
        }
        if (warm) REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
        toggle(**doc, false);
        for (auto *locks : loia::Array{score.system_locks(), score.page_locks()}) {
            REQUIRE(locks->all_locks().size() == 1u);
            CHECK(locks->all_locks().front().start_mb() == first);
        }
        if (!warm) expect_no_layout(score);
    }
}

TEST("AuthoredLayout/BoundsAndBeamPromotion") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *segment = score.first_measure()->first(SegmentType::CHORD_REST);
    auto *first = to_chord(segment->element(0));
    auto *second = to_chord(segment->next(SegmentType::CHORD_REST)->element(0));
    const auto revision = score.source_revision();
    CHECK(!set_authored(score, ChildOverride{first->source_handle(), {AuthoredChildRole::STEM}}, Pid::PITCH, 62));
    CHECK(!set_authored(score, ChildOverride{first->notes().front()->source_handle(), {AuthoredChildRole::DOT}}, Pid::VISIBLE, false));
    const PairF pos(-1.25, -2.5);
    CHECK(!set_authored(score, ChildOverride{second->source_handle(), {AuthoredChildRole::BEAM_FRAGMENT, 1}}, Pid::BEAM_POS, pos));
    CHECK(score.source_revision() == revision);
    CHECK(!first->authored_beam());
    CHECK(!set_authored(score, ChildOverride{first->source_handle(), {AuthoredChildRole::STEM}}, Pid::VISIBLE, 42));
    const AuthoredTarget target = ChildOverride{second->source_handle(), {AuthoredChildRole::BEAM_FRAGMENT}};
    REQUIRE(set_authored(score, target, Pid::BEAM_POS, pos));
    CHECK(score.source_revision() == revision + 1);
    REQUIRE(first->authored_beam());
    CHECK(!second->authored_beam());
    CHECK(first->authored_beam()->elements().size() == 1u);
    CHECK(first->authored_beam()->source_elements().size() == 2u);
    REQUIRE(get_authored(score, target, Pid::BEAM_POS));
    CHECK(get_authored(score, target, Pid::BEAM_POS)->value<PairF>() == pos);
    auto copy = reopen(**doc);
    REQUIRE(copy);
    auto &loaded = master_of(**copy);
    auto *beam = to_chord(loaded.first_measure()->first(SegmentType::CHORD_REST)->element(0))->authored_beam();
    REQUIRE(beam);
    CHECK(beam->beam_pos() == pos);
    expect_no_layout(score);
    expect_no_layout(loaded);
}

TEST("AuthoredLayout/BeamGeometryIsDiscardedWithLayout") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *first = to_chord(score.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    const PairF pos(-1.25, -2.5);
    REQUIRE(set_authored(score, ChildOverride{first->source_handle(), {AuthoredChildRole::BEAM_FRAGMENT}}, Pid::BEAM_POS, pos));
    const Beam *beam = first->authored_beam();
    REQUIRE(beam);
    const auto revision = score.source_revision();
    check_exports(**doc, [&] {
        CHECK(beam->beam_width() > 0.0);
        CHECK(beam->slope() != 0.0);
        CHECK(!beam->note_positions().empty());
        CHECK(beam->beam_pos() == pos);
        CHECK(score.source_revision() == revision);
    });
    CHECK(!beam->has_layout_data());
    CHECK(beam->beam_width() == 0.0);
    CHECK(beam->slope() == 0.0);
    CHECK(beam->note_positions().empty());
    CHECK(beam->beam_pos() == pos);
}

TEST("AuthoredLayout/BeamAnchorSurvivesAdjacentDeletionAndReplacement") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto first = [&] { return to_chord(score.first_measure()->first(SegmentType::CHORD_REST)->element(0)); };
    const PairF pos(-1.25, -2.5);
    REQUIRE(set_authored(score, ChildOverride{first()->source_handle(), {AuthoredChildRole::BEAM_FRAGMENT}}, Pid::BEAM_POS, pos));
    const auto handle = first()->authored_beam()->source_handle();
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
    const auto second = engrave::MeasureIndex{1};
    const auto erased = (*doc)->edit(engrave::harness::make_batch(engrave::RemoveMeasures{second, second}));
    REQUIRE((erased && !erased->rejection));
    REQUIRE(first()->authored_beam());
    CHECK(first()->authored_beam()->source_handle() == handle);
    const auto replace = [&](int denominator) {
        return (*doc)->edit(
            engrave::harness::make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}},
                                                             {1, denominator},
                                                             loia::Vec<engrave::Pitch>::of(engrave::Pitch{65})}));
    };
    const auto kept = replace(8);
    REQUIRE((kept && !kept->rejection));
    CHECK(kept->dropped_overrides.empty());
    REQUIRE(first()->authored_beam());
    CHECK(first()->authored_beam()->source_handle() == handle);
    CHECK(first()->authored_beam()->beam_pos() == pos);
    CHECK(source_native(score).contains("<Fragment"));
    const auto dropped = replace(4);
    REQUIRE((dropped && !dropped->rejection));
    REQUIRE(dropped->dropped_overrides.size() == 1u);
    CHECK(dropped->dropped_overrides.front().property == loia::i32(Pid::BEAM_POS));
    CHECK(!score.eid_register()->item_from_handle(handle));
}

TEST("AuthoredLayout/SpannerBounds") {
    auto doc = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/native-save-overrides.mscx"));
    REQUIRE(doc);
    auto &score = master_of(**doc);
    GuitarBend *bend = nullptr;
    for (auto *obj : engrave::document_objects(score))
        if (obj->is_guitar_bend()) {
            bend = to_guitar_bend(obj);
            break;
        }
    REQUIRE(bend);
    const auto bound = loia::u32(spanner_segment_bound(*bend));
    for (auto role : loia::Array{AuthoredChildRole::SPANNER_SEGMENT, AuthoredChildRole::SEGMENT_TEXT}) {
        CHECK(valid_child_key(*bend, {role, bound - 1}));
        CHECK(!set_authored(score, ChildOverride{bend->source_handle(), {role, bound}}, Pid::VISIBLE, false));
    }
    expect_no_layout(score);
}

TEST("AuthoredLayout/RenderedAddressGeneration") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *first = to_chord(score.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    const auto revision = score.source_revision();
    const auto owner = first->source_handle();
    const AuthoredChildKey key{AuthoredChildRole::BEAM_FRAGMENT};
    CHECK(!rendered_target(score, owner, key, revision, 0));
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
    const auto generation = score.layout_data_store()->layout_state.whole_count + score.layout_data_store()->layout_state.range_count;
    CHECK(!rendered_target(score, owner, key, revision + 1, generation));
    CHECK(!rendered_target(score, owner, key, revision, generation - 1));
    const auto target = rendered_target(score, owner, key, revision, generation);
    REQUIRE(target);
    REQUIRE(set_authored(score, *target, Pid::BEAM_POS, PairF(-1.25, -2.5)));
    CHECK(!rendered_target(score, owner, key, revision, generation));
    REQUIRE(first->authored_beam());
    CHECK(score.layout_data_store()->layout_state.whole_count + score.layout_data_store()->layout_state.range_count == generation);
    CHECK(source_native(score).contains("<Fragment"));
}

TEST("AuthoredLayout/Successors") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *measure = score.first_measure();
    auto *first = measure->first(SegmentType::CHORD_REST);
    auto *rest = to_rest(first->next(SegmentType::CHORD_REST)->next(SegmentType::CHORD_REST)->element(0));
    const AuthoredChildKey dot{AuthoredChildRole::DOT};
    REQUIRE(set_authored(score, ChildOverride{rest->source_handle(), dot}, Pid::VISIBLE, false));
    OwnedPtr<Rest> copy(Factory::copy_rest(rest->score(), *rest));
    CHECK(carry_overrides(*rest, *copy).empty());
    CHECK(copy->authored_overrides.find(dot, Pid::VISIBLE));
    rest->set_color(Color(15, 45, 75));
    const auto at = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 4}};
    auto enter = [&](int pitch) {
        return (*doc)->edit(
            engrave::harness::make_batch(engrave::EnterNotes{at, {3, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitch})}));
    };
    auto result = enter(64);
    REQUIRE(result);
    REQUIRE(!result->rejection);
    REQUIRE(result->dropped_overrides.size() == 1u);
    auto *chord = to_chord(measure->find_segment(SegmentType::CHORD_REST, Fraction(1, 4))->element(0));
    REQUIRE(chord);
    CHECK(chord->color() == Color(15, 45, 75));
    const AuthoredChildKey stem{AuthoredChildRole::STEM};
    REQUIRE(set_authored(score, ChildOverride{chord->source_handle(), stem}, Pid::VISIBLE, false));
    REQUIRE(set_authored(score, ChildOverride{chord->notes().front()->source_handle(), dot}, Pid::VISIBLE, false));
    auto next = enter(65);
    REQUIRE(next);
    REQUIRE(!next->rejection);
    CHECK(next->dropped_overrides.empty());
    auto *successor = to_chord(measure->find_segment(SegmentType::CHORD_REST, Fraction(1, 4))->element(0));
    REQUIRE(successor);
    CHECK(successor->authored_overrides.find(stem, Pid::VISIBLE));
    CHECK(successor->notes().front()->authored_overrides.find(dot, Pid::VISIBLE));
    expect_no_layout(score);
}

TEST("AuthoredLayout/CarryAndReport") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *first = score.first_measure()->first(SegmentType::CHORD_REST);
    auto *chord = to_chord(first->element(0));
    auto *rest = to_rest(first->next(SegmentType::CHORD_REST)->next(SegmentType::CHORD_REST)->element(0));
    REQUIRE(set_authored(score, ChildOverride{rest->source_handle(), {AuthoredChildRole::DOT}}, Pid::VISIBLE, false));
    auto resized = (*doc)->edit(engrave::harness::make_batch(engrave::SetDuration{engine_id(*rest), {1, 2}}));
    REQUIRE(resized);
    REQUIRE(!resized->rejection);
    REQUIRE(resized->dropped_overrides.size() == 1u);
    CHECK(!resized->diagnostics.empty());
    REQUIRE(set_authored(score, ChildOverride{chord->source_handle(), {AuthoredChildRole::STEM}}, Pid::VISIBLE, false));
    chord->set_color(Color(15, 45, 75));
    auto removed = (*doc)->edit(engrave::harness::make_batch(engrave::Remove{engine_id(*chord)}));
    REQUIRE(removed);
    REQUIRE(!removed->rejection);
    REQUIRE(removed->dropped_overrides.size() == 1u);
    CHECK(first->element(0)->is_rest());
    CHECK(first->element(0)->color() == Color(15, 45, 75));
    expect_no_layout(score);
}

TEST("AuthoredLayout/WarmRemoveHeaderKeySig") {
    constexpr auto keyed = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice><KeySig><concertKey>2</concertKey></KeySig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
    auto doc = open_text(keyed);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
    auto *measure = score.first_measure();
    auto *seg = measure->find_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    REQUIRE(seg);
    CHECK(seg->header());
    auto *ks = to_key_sig(seg->element(0));
    REQUIRE(ks);
    auto removed = (*doc)->edit(engrave::harness::make_batch(engrave::Remove{engine_id(*ks)}));
    REQUIRE(removed);
    REQUIRE(!removed->rejection);
    CHECK(!measure->find_segment_r(SegmentType::KEY_SIG, Fraction(0, 1)));
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
}

TEST("AuthoredLayout/MeasureNumberPlacementParity") {
    constexpr auto numbered = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><measureNumberMode>1</measureNumberMode>
<MeasureNumber><placement>below</placement></MeasureNumber>
<voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
    auto doc = open_text(numbered);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *number = score.first_measure()->mstaves()[0].measure_number();
    REQUIRE(number);
    CHECK(number->placement() == PlacementV::BELOW);
    CHECK(source_native(score).contains("<placement>below</placement>"));
    check_exports(**doc);
    CHECK(number->placement() == PlacementV::BELOW);
}

TEST("AuthoredLayout/DeleteMeasureRetiresGraceBeam") {
    constexpr auto graced = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice>
<Chord><durationType>eighth</durationType><appoggiatura/><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><appoggiatura/><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><grace8after/><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><grace8after/><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto doc = open_text(graced);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *measure = score.first_measure()->next_measure();
    auto *main_chord = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE(main_chord);
    const auto before = main_chord->grace_notes_before();
    const auto after = main_chord->grace_notes_after();
    REQUIRE(before.size() == 2u);
    REQUIRE(after.size() == 2u);
    const PairF pos(-1.0, -1.5);
    REQUIRE(set_authored(score, ChildOverride{before.front()->source_handle(), {AuthoredChildRole::BEAM_FRAGMENT}}, Pid::BEAM_POS, pos));
    REQUIRE(set_authored(score, ChildOverride{after.front()->source_handle(), {AuthoredChildRole::BEAM_FRAGMENT}}, Pid::BEAM_POS, pos));
    REQUIRE(before.front()->authored_beam());
    REQUIRE(after.front()->authored_beam());
    const auto before_handle = before.front()->authored_beam()->source_handle();
    const auto after_handle = after.front()->authored_beam()->source_handle();
    CHECK(score.eid_register()->live_item(before_handle));
    CHECK(score.eid_register()->live_item(after_handle));
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
    const auto second = engrave::MeasureIndex{1};
    auto erased = (*doc)->edit(engrave::harness::make_batch(engrave::RemoveMeasures{second, second}));
    REQUIRE(erased);
    REQUIRE(!erased->rejection);
    CHECK(!score.eid_register()->live_item(before_handle));
    CHECK(!score.eid_register()->live_item(after_handle));
    CHECK(!score.eid_register()->item_from_handle(before_handle));
    CHECK(!score.eid_register()->item_from_handle(after_handle));
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));
}

TEST("AuthoredLayout/LinkedReplacementPreservesExcerptAppearance") {
    auto doc = open_text(notes);
    REQUIRE(doc);
    auto &master = master_of(**doc);
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    auto gen =
        (*doc)->edit(engrave::harness::make_batch(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)}));
    REQUIRE(gen);
    REQUIRE(!gen->rejection);
    REQUIRE(master.excerpts().size() == 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    REQUIRE(excerpt);

    auto *m_seg0 = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *m_seg1 = m_seg0->next(SegmentType::CHORD_REST);
    auto *e_seg0 = excerpt->first_measure()->first(SegmentType::CHORD_REST);
    auto *e_seg1 = e_seg0->next(SegmentType::CHORD_REST);
    auto *m_chord0 = to_chord(m_seg0->element(0));
    auto *m_chord1 = to_chord(m_seg1->element(0));
    auto *e_chord0 = to_chord(e_seg0->element(0));
    auto *e_chord1 = to_chord(e_seg1->element(0));
    REQUIRE((m_chord0 && m_chord1 && e_chord0 && e_chord1));

    auto styled =
        (*doc)->edit(engrave::harness::make_batch(engrave::SetProperty{engine_id(*m_chord0), "color", engrave::Color{10, 20, 30, 255}},
                                                  engrave::SetProperty{engine_id(*m_chord1), "color", engrave::Color{15, 25, 35, 255}},
                                                  engrave::SetProperty{engine_id(*e_chord0), "color", engrave::Color{200, 10, 20, 255}},
                                                  engrave::SetProperty{engine_id(*e_chord0), "visible", false},
                                                  engrave::SetProperty{engine_id(*e_chord1), "color", engrave::Color{20, 160, 40, 255}},
                                                  engrave::SetProperty{engine_id(*e_chord1), "visible", false}));
    REQUIRE(styled);
    REQUIRE(!styled->rejection);
    CHECK(!e_chord0->is_appearance_linked_to_master());
    CHECK(!e_chord1->is_appearance_linked_to_master());

    // Remove master chord directly and remove another master chord's sole note.
    auto removed = (*doc)->edit(
        engrave::harness::make_batch(engrave::Remove{engine_id(*m_chord0)}, engrave::Remove{engine_id(*m_chord1->notes().front())}));
    REQUIRE(removed);
    REQUIRE(!removed->rejection);

    auto *m_rest0 = m_seg0->element(0);
    auto *m_rest1 = m_seg1->element(0);
    auto *e_rest0 = e_seg0->element(0);
    auto *e_rest1 = e_seg1->element(0);
    REQUIRE((m_rest0 && m_rest0->is_rest() && m_rest1 && m_rest1->is_rest()));
    REQUIRE((e_rest0 && e_rest0->is_rest() && e_rest1 && e_rest1->is_rest()));
    CHECK(m_rest0->color() == Color(10, 20, 30));
    CHECK(m_rest0->visible());
    CHECK(m_rest1->color() == Color(15, 25, 35));
    CHECK(m_rest1->visible());
    CHECK(e_rest0->color() == Color(200, 10, 20));
    CHECK(!e_rest0->visible());
    CHECK(!e_rest0->is_appearance_linked_to_master());
    CHECK(e_rest1->color() == Color(20, 160, 40));
    CHECK(!e_rest1->visible());
    CHECK(!e_rest1->is_appearance_linked_to_master());
}

TEST("AuthoredLayout/CrossSystemSlurRemovalClearsCachedNoteLayoutLine") {
    constexpr auto two_systems = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak><voice>
<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";
    auto doc = open_text(two_systems);
    REQUIRE(doc);
    auto added = (*doc)->edit(
        engrave::harness::make_batch(engrave::AddSpanner{"Slur", engrave::RelativePosition{{0}}, engrave::RelativePosition{{1}}, {}}));
    REQUIRE(added);
    REQUIRE(!added->rejection);
    REQUIRE((*doc)->render({.format = engrave::RenderFormat::SVG}));

    auto &score = master_of(**doc);
    auto *m2 = score.first_measure()->next_measure();
    REQUIRE(m2);
    auto *note = to_chord(m2->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    REQUIRE(note);
    const Slur *slur = nullptr;
    for (const auto &[_, sp] : score.spanner()) {
        if (sp->is_slur()) {
            slur = to_slur(sp);
            break;
        }
    }
    REQUIRE(slur);

    auto edited = (*doc)->edit(engrave::harness::make_batch(engrave::SetPitch{engine_id(*note), 76}, engrave::Remove{engine_id(*slur)}));
    REQUIRE(edited);
    REQUIRE(!edited->rejection);
    CHECK(note->line() == 1);

    auto warm_svg = (*doc)->render({.format = engrave::RenderFormat::SVG});
    REQUIRE(warm_svg);
    CHECK(note->line() == 1);
    CHECK(note->ldata()->layout_line == invalid_line);

    auto cold_doc = open_text(two_systems);
    REQUIRE(cold_doc);
    auto *cold_m2 = master_of(**cold_doc).first_measure()->next_measure();
    REQUIRE(cold_m2);
    auto *cold_note = to_chord(cold_m2->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    REQUIRE(cold_note);
    auto cold_edited = (*cold_doc)->edit(engrave::harness::make_batch(engrave::SetPitch{engine_id(*cold_note), 76}));
    REQUIRE(cold_edited);
    REQUIRE(!cold_edited->rejection);
    auto cold_svg = (*cold_doc)->render({.format = engrave::RenderFormat::SVG});
    REQUIRE(cold_svg);
    CHECK(warm_svg->pages == cold_svg->pages);
}
} // namespace
