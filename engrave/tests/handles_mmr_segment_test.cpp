#include <loia/macros/test.h>

import loia;
import loia.test;
import muse.global;
import engrave;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;
import engrave.test_core;

using namespace handles_test;

namespace {

loia::Vec<Segment *> source_segments(MasterScore &master) {
    loia::Vec<Segment *> out;
    for (auto *m = master.first_measure(); m; m = m->next_measure())
        for (auto *s = m->first(); s; s = s->next()) out.push_back(s);
    return out;
}

loia::String write_inline_score(MasterScore &master) {
    engrave::base::io::Buffer buffer;
    buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
    engrave::score::rw::WriteInOutData inout(&master);
    inout.ctx.set_inline_style(true);
    CHECK(engrave::score::write::Writer().write_score(&master, &buffer, &inout));
    return loia::String(reinterpret_cast<const char *>(buffer.data().data()), buffer.data().size());
}

} // namespace

TEST("MmrOutput/BoundaryRenderDiscardAndTogglePreserveSource") {
    using namespace engrave::score;
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/mmr-boundary.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *first = master.first_measure();
    auto *second = first->next_measure();
    auto *third = second->next_measure();
    auto *last = third->next_measure();
    REQUIRE(last != nullptr);
    CHECK(first->mm_rest() == nullptr);
    CHECK(last->next() == nullptr);
    auto *key = third->find_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    auto *time = third->find_segment_r(SegmentType::TIME_SIG, Fraction(0, 1));
    auto *clef = second->find_segment_r(SegmentType::CLEF, second->ticks());
    REQUIRE((key && time && clef));
    CHECK(to_key_sig(key->element(0))->key() == Key::D);
    CHECK(to_clef(clef->element(0))->clef_type() == ClefType::F);
    const auto objects = engrave::document_objects(master);
    const auto segments = source_segments(master);
    const auto cold = write_inline_score(master);
    for (const auto *tag : {"<multiMeasureRest>", "<mmRestLast>", "<MMRest>", "<MMRestRange>"}) CHECK(!cold.contains(tag));
    loia::Vec<loia::Vec<loia::u8>> baseline;
    for (int cycle = 0; cycle < 2; ++cycle) {
        auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
        REQUIRE(svg, "{}", svg.error().message.c_str());
        REQUIRE(!svg->pages.empty());
        auto *display = first->mm_rest();
        REQUIRE(display != nullptr);
        CHECK(display->mm_rest_count() == 2);
        CHECK(display->mm_rest_first() == first);
        CHECK(display->mm_rest_last() == second);
        CHECK(first->next() == second);
        CHECK(second->next() == third);
        CHECK(!source_object(*display));
        CHECK(engrave::id_class(*display->first(SegmentType::CHORD_REST)) == IdClass::LAYOUT);
        auto *rest = display->first(SegmentType::CHORD_REST)->effective_element(0);
        REQUIRE(rest != nullptr);
        CHECK(rest->is_mm_rest());
        CHECK(rest->width() > 0.0);
        const auto *shown_clef = master.layout_copy(*clef->element(0));
        REQUIRE(shown_clef != nullptr);
        CHECK(shown_clef->find_measure() == display);
        CHECK(shown_clef->tick() == display->end_tick());
        CHECK(shown_clef->width() > 0.0);
        for (auto *signature : {key->element(0), time->element(0)}) {
            auto *copy = master.layout_copy(*signature);
            REQUIRE(copy != nullptr);
            CHECK(copy->find_measure() == third->mm_rest());
            CHECK(copy->width() > 0.0);
        }
        CHECK(write_inline_score(master) == cold);
        CHECK(engrave::document_objects(master) == objects);
        CHECK(source_segments(master) == segments);
        if (cycle == 0)
            baseline = svg->pages;
        else
            CHECK(svg->pages == baseline);
        master.layout_data_store()->clear();
        CHECK(first->mm_rest() == nullptr);
        CHECK(master.layout_copy(*clef->element(0)) == nullptr);
        CHECK(write_inline_score(master) == cold);
    }
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, false);
    master.invalidate_layout(third->tick(), third->end_tick());
    REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
    CHECK(first->mm_rest() == nullptr);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    master.invalidate_layout(third->tick(), third->end_tick());
    auto ranged = (*document)->render({.format = engrave::RenderFormat::SVG});
    REQUIRE(ranged);
    master.layout_data_store()->clear();
    auto full = (*document)->render({.format = engrave::RenderFormat::SVG});
    REQUIRE(full);
    CHECK(ranged->pages == full->pages);
    CHECK(full->pages == baseline);
}

TEST("SegmentOutput/MixedBarlineKeepsAuthoredContentAndSourceIdentity") {
    using namespace engrave::score;
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/segment-purity.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure();
    auto *end = measure->find_segment_r(SegmentType::END_BAR_LINE, measure->ticks());
    REQUIRE(end != nullptr);
    REQUIRE(end->element(0) != nullptr);
    REQUIRE(end->annotations().size() == 1u);
    CHECK(end->annotations().front()->is_fermata());
    CHECK(to_bar_line(end->element(0))->bar_line_type() == BarLineType::DOUBLE);
    CHECK(to_bar_line(end->element(0))->span_from() == 1);
    CHECK(to_bar_line(end->element(0))->span_to() == 2);
    CHECK(end->element(4) == nullptr);
    const auto source = source_segments(master);
    const auto objects = engrave::document_objects(master);
    auto authored_query = (*document)->query({.types = loia::Vec<loia::String>::of("BarLine", "Fermata")});
    REQUIRE(authored_query);
    REQUIRE(authored_query->elements.size() == 2u);
    const auto cold = write_inline_score(master);
    CHECK(cold.contains("<subtype>double</subtype>"));
    CHECK(cold.contains("<Fermata>"));
    for (int cycle = 0; cycle < 2; ++cycle) {
        auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
        REQUIRE(rendered, "{}", rendered.error().message.c_str());
        REQUIRE(end->effective_element(4) != nullptr);
        CHECK(end->effective_element(4)->generated());
        CHECK(end->effective_element(4)->width() > 0.0);
        CHECK(end->element(4) == nullptr);
        CHECK(!source_object(*end->effective_element(4)));
        CHECK(write_inline_score(master) == cold);
        CHECK(source_segments(master) == source);
        CHECK(engrave::document_objects(master) == objects);
        auto query = (*document)->query({.types = loia::Vec<loia::String>::of("BarLine", "Fermata")});
        REQUIRE(query);
        REQUIRE(query->elements.size() == 2u);
        for (loia::usize i = 0; i < query->elements.size(); ++i) CHECK(query->elements[i].id == authored_query->elements[i].id);
        master.layout_data_store()->clear();
        CHECK(write_inline_score(master) == cold);
        CHECK(engrave::document_objects(master) == objects);
    }
}

TEST("Normalize/ClefBeforeRepeatChecksEveryStaff") {
    // The second staff returns to the repeat's opening F clef right after the end
    // repeat. With changes before the barline at repeats (the default), that clef
    // applies to the repeat and the continuation, so it moves before the barline,
    // both in source normalization and in the MMR copy of it. The staff scan once
    // compared tracks with the staff count and saw only the first staff.
    using namespace engrave::score;
    constexpr loia::StrView source = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>A</trackName></Instrument></Part>
<Part><Staff id="2"/><Instrument><trackName>B</trackName></Instrument></Part>
<Staff id="1">
<Measure><startRepeat/><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><endRepeat>2</endRepeat><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure></Staff>
<Staff id="2">
<Measure><startRepeat/><voice><Clef><concertClefType>F</concertClefType><transposingClefType>F</transposingClefType></Clef><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType><duration>4/4</duration></Rest><Clef><concertClefType>G</concertClefType><transposingClefType>G</transposingClefType></Clef></voice></Measure>
<Measure><endRepeat>2</endRepeat><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
<Measure><voice><Clef><concertClefType>F</concertClefType><transposingClefType>F</transposingClefType></Clef>
<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure></Staff></Score></museScore>)";
    auto document = open_text(source);
    REQUIRE(document);
    auto &master = master_of(**document);
    REQUIRE(master.nstaves() == 2u);
    auto *repeat_end = master.first_measure()->next_measure();
    REQUIRE(repeat_end != nullptr);
    REQUIRE(repeat_end->repeat_end());
    auto *continuation = repeat_end->next_measure();
    REQUIRE(continuation != nullptr);
    auto *before = repeat_end->find_segment_r(SegmentType::CLEF, repeat_end->ticks());
    REQUIRE(before != nullptr, "the clef stayed after the end repeat");
    REQUIRE(before->element(4) != nullptr);
    CHECK(to_clef(before->element(4))->clef_type() == ClefType::F);
    auto *after = continuation->find_segment_r(SegmentType::CLEF, Fraction(0, 1));
    CHECK((!after || !after->element(4)), "the clef stayed after the end repeat");
}
