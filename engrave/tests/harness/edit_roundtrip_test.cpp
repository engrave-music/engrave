#include <loia/algo.h>
#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/initializer_list.h>
#include <loia/io.h>
#include <loia/limits.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/state.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/tests/core_test_env.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/line.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/spanner.h"
#include <engrave/fs.h>

namespace {

using engrave::ElementId;
using engrave::ElementInfo;
using engrave::Enum;
using engrave::Format;
using engrave::ResetProperty;
using engrave::SetPitch;
using engrave::SetProperty;
using engrave::harness::find_id;
using engrave::harness::make_batch;
using engrave::harness::open_golden;
using engrave::harness::reopen_doc;

engrave::Engine &engine() { return *engrave::test::core_env().engine; }

loia::Optional<loia::Box<engrave::Document>> open_rel(loia::StrView rel) {
    const loia::String path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, rel);
    auto document = engine().open(path.view());
    CHECK(document, "{}: {}", rel, document.error().message.c_str());
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

loia::String read_rel_text(loia::StrView rel) {
    const auto text = engrave::fs::read_file_string(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, rel));
    return text ? *text : loia::String{};
}

loia::Optional<loia::Box<engrave::Document>> open_xml(loia::StrView xml) {
    auto document = engine().open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = Format::MSCX});
    CHECK(document, "{}", document.error().message.c_str());
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

void insert_after(loia::String &xml, loia::StrView needle, loia::StrView insertion) {
    const auto pos = xml.find(needle);
    REQUIRE(pos, "{}", needle);
    xml = xml.substr(0, *pos + needle.size()) + insertion + xml.substr(*pos + needle.size());
}

void erase_block(loia::String &xml, loia::StrView open_tag, loia::StrView close_tag, loia::usize from = 0) {
    const auto start = xml.find(open_tag, from);
    REQUIRE(start, "{}", open_tag);
    const auto end = xml.find(close_tag, *start);
    REQUIRE(end, "{}", close_tag);
    xml = xml.substr(0, *start) + xml.substr(*end + close_tag.size());
}

loia::String native_source(engrave::Document &document) {
    auto exported = music::export_native_score(engrave::DocumentAccess::context(document), engrave::DocumentAccess::project(document),
                                               "mscx", music::ExportOptions{.standalone_score = true, .transaction_snapshot = true});
    CHECK(exported, "{}", exported.error().message.c_str());
    return exported ? *exported : loia::String{};
}

ElementId id(loia::StrView text) {
    const auto parsed = engrave::element_id_from_string(text);
    if (!parsed) loia::panic(loia::format("{} is not an element id", text));
    return *parsed;
}

loia::String token(engrave::Document &document, const ElementId &elem_id, loia::StrView name) {
    const auto read = document.get(elem_id, loia::Vec<loia::String>::of(loia::String(name)));
    if (!read) return "error: " + read.error().message;
    if (read->size() != 1) return "error: no single value";
    const auto *value = loia::get_if<Enum>(&read->front().value);
    return value ? value->token : "error: not an enum";
}

// What layout draws of a spanner: its first segment. A query boxes the spanner itself.
loia::Optional<engrave::LayoutBox> first_segment_box(engrave::Document &document, const ElementId &elem_id) {
    const auto &source = static_cast<const mu::engraving::Spanner &>(engrave::harness::element(document, elem_id));
    const auto *copy = engrave::harness::master_of(document).layout_copy(source);
    const auto &sp = static_cast<const mu::engraving::Spanner &>(copy ? *copy : source);
    if (!sp.is_s_line()) return loia::nullopt;
    const auto *line = mu::engraving::to_s_line(&sp);
    const auto *segment = line->front_value_line_segment();
    if (!segment) return loia::nullopt;
    const auto box = segment->bbox.translated(segment->page_pos(line));
    return engrave::LayoutBox{0, box.x(), box.y(), box.width(), box.height()};
}

loia::Vec<ElementInfo> laid_out(engrave::Document &document, loia::Vec<loia::String> types) {
    types.push_back(loia::String("Note"));
    auto result = document.query({.types = loia::move(types),
                                  .staves = loia::Vec<loia::i32>::of(0),
                                  .props = loia::Vec<loia::String>::of("placement"),
                                  .layout_boxes = true});
    CHECK(result, "{}", result.error().message.c_str());
    if (!result) return {};
    for (auto &el : result->elements)
        if (el.type == "HairPin") el.box = first_segment_box(document, el.id);
    return loia::move(result->elements);
}

enum struct Side { ABOVE, BELOW, NEITHER };

Side side_of_notes(const loia::Vec<ElementInfo> &elements, const ElementId &elem_id) {
    const auto item = loia::find_if(elements.begin(), elements.end(), [&elem_id](const ElementInfo &info) { return info.id == elem_id; });
    if (item == elements.end() || !item->box) return Side::NEITHER;
    double top = loia::max_value<double>();
    double bottom = loia::lowest_value<double>();
    for (const auto &el : elements) {
        if (el.type != "Note" || el.measure_index != item->measure_index || !el.box) continue;
        top = loia::min(top, el.box->y);
        bottom = loia::max(bottom, el.box->y + el.box->height);
    }
    if (top > bottom) return Side::NEITHER;
    if (item->box->y + item->box->height <= top) return Side::ABOVE;
    if (item->box->y >= bottom) return Side::BELOW;
    return Side::NEITHER;
}

void expect_placement_and_side(engrave::Document &document, const loia::Vec<loia::String> &types, const loia::Vec<ElementId> &ids,
                               loia::StrView expected_placement, Side expected_side) {
    const auto layout = laid_out(document, types);
    for (loia::usize i = 0; i < ids.size(); ++i) {
        INFO("{}", types[i].c_str());
        CHECK(token(document, ids[i], "placement") == expected_placement);
        CHECK(side_of_notes(layout, ids[i]) == expected_side);
    }
}

TEST("VoicePlacement/PlacementEditMovesDirectionItemsAboveAndSurvivesSaving") {
    auto document = open_golden("layout_elements.mscx");
    REQUIRE(document);
    const loia::Vec<loia::String> types = loia::Vec<loia::String>::of("Dynamic", "Expression", "HairPin");
    loia::Vec<ElementId> ids;
    for (const auto &type : types) ids.push_back(find_id(**document, loia::StrView(type)));
    const auto before = native_source(**document);
    expect_placement_and_side(**document, types, ids, "below", Side::BELOW);
    REQUIRE((*document)->checkpoint("source"));

    engrave::Batch above;
    for (const auto &elem_id : ids) above.ops.push_back(SetProperty{elem_id, "placement", Enum{"above"}});
    const auto edited = (*document)->edit(above);
    REQUIRE(edited, "{}", edited.error().message.c_str());
    CHECK(!edited->rejection);
    CHECK(edited->revision == 2u);
    const auto edited_expr = (*document)->get(ids[1], loia::Vec<loia::String>::of("placement"));
    REQUIRE(edited_expr);
    CHECK(!edited_expr->front().styled);
    for (const auto &elem_id : ids) CHECK(token(**document, elem_id, "direction") == "up");
    expect_placement_and_side(**document, types, ids, "above", Side::ABOVE);

    for (const Format format : {Format::MSCX, Format::MSCZ}) {
        INFO("{}", format == Format::MSCX ? "mscx" : "mscz");
        auto reopened = reopen_doc(**document, format);
        REQUIRE(reopened);
        expect_placement_and_side(**reopened, types, ids, "above", Side::ABOVE);
    }

    REQUIRE((*document)->restore_checkpoint("source"));
    for (const auto &elem_id : ids) {
        CHECK(token(**document, elem_id, "placement") == "below");
        CHECK(token(**document, elem_id, "direction") == "auto");
    }
    CHECK(native_source(**document) == before);

    REQUIRE((*document)->edit(above));
    engrave::Batch reset;
    for (const auto &elem_id : ids) reset.ops.push_back(ResetProperty{elem_id, "placement"});
    REQUIRE((*document)->edit(reset));
    const auto reset_expr = (*document)->get(ids[1], loia::Vec<loia::String>::of("placement"));
    REQUIRE(reset_expr);
    CHECK(reset_expr->front().styled);
    for (const auto &elem_id : ids) CHECK(token(**document, elem_id, "direction") == "auto");
    CHECK(native_source(**document) == before);
    expect_placement_and_side(**document, types, ids, "below", Side::BELOW);
}

TEST("VoicePlacement/CreationAboveSurvivesLayoutAndNativeRoundTrip") {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;
    auto document = open_rel("engrave/tests/data/write470/ties.mscx");
    REQUIRE(document);
    const engrave::Address at = engrave::SegmentAddress{id("C_C"), 0, 0, {0, 1}, "ChordRest"};
    const auto result = (*document)->edit(
        make_batch(engrave::Add{at, "Dynamic", Props::of(Prop{"DYNAMIC_TYPE", Enum{"ff"}}, Prop{"placement", Enum{"above"}})},
                   engrave::Add{at, "Expression", Props::of(Prop{"text", loia::String("dolce")}, Prop{"placement", Enum{"above"}})},
                   engrave::AddSpanner{"HairPin", id("F_F"), id("I_I"), Props::of(Prop{"placement", Enum{"above"}})}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());
    REQUIRE(result->applied == 3u);
    loia::Vec<ElementId> ids;
    for (const auto &op : result->ops) {
        REQUIRE(op.created.size() == 1u);
        REQUIRE(op.created.front());
        ids.push_back(*op.created.front());
        CHECK(token(**document, ids.back(), "direction") == "up");
    }

    const auto verify = [&ids](engrave::Document &score) {
        const auto layout = laid_out(score, loia::Vec<loia::String>::of("Dynamic", "Expression", "HairPin"));
        for (const ElementId &elem_id : ids) {
            const auto found =
                loia::find_if(layout.begin(), layout.end(), [&elem_id](const ElementInfo &info) { return info.id == elem_id; });
            REQUIRE(found != layout.end());
            REQUIRE(found->props.size() == 1u);
            CHECK((loia::get<Enum>(found->props.front().value).token) == "above");
            CHECK(!found->props.front().styled);
            CHECK(side_of_notes(layout, elem_id) == Side::ABOVE);
        }
    };
    verify(**document);
    for (const Format format : {Format::MSCX, Format::MSCZ}) {
        auto reopened = reopen_doc(**document, format);
        REQUIRE(reopened);
        verify(**reopened);
    }
}

TEST("VoicePlacement/AutomaticPlacementReadsStyleAndRepeatedResetIsANoOp") {
    auto document = open_golden("layout_elements.mscx");
    REQUIRE(document);
    const auto dynamic = find_id(**document, "Dynamic");
    const auto styled = (*document)->edit(make_batch(engrave::SetStyle{loia::nullopt, "dynamicsHairpinVoiceBasedPlacement", Enum{"up"}}));
    REQUIRE(styled, "{}", styled.error().message.c_str());
    REQUIRE(!styled->rejection, "{}", styled->rejection->error.message.c_str());
    CHECK(token(**document, dynamic, "direction") == "auto");
    CHECK(token(**document, dynamic, "placement") == "above");
    const auto prop = (*document)->get(dynamic, loia::Vec<loia::String>::of("placement"));
    REQUIRE(prop);
    CHECK(!prop->front().styled);
    CHECK(side_of_notes(laid_out(**document, loia::Vec<loia::String>::of("Dynamic")), dynamic) == Side::ABOVE);

    for (int i = 0; i < 2; ++i) {
        const auto reset = (*document)->edit(make_batch(ResetProperty{dynamic, "placement"}));
        REQUIRE(reset, "{}", reset.error().message.c_str());
        CHECK(reset->applied == 1u);
        CHECK(reset->revision == styled->revision);
        CHECK(token(**document, dynamic, "placement") == "above");
    }
}

TEST("VoicePlacement/CenteredDynamicPlacementBeforeAfterLayoutAndWithHiddenEmptyStaff") {
    const loia::StrView kFixture = "src/importexport/mnx/tests/data/project_examples/dynamicsKbdVoices_ref.mscx";
    const auto query_placement = [](engrave::Document &doc, const ElementId &dyn, loia::StrView expected, bool check_unstyled) {
        const auto after = doc.query(
            {.types = loia::Vec<loia::String>::of("Dynamic"), .props = loia::Vec<loia::String>::of("placement"), .layout_boxes = true});
        REQUIRE(after, "{}", after.error().message.c_str());
        const auto found =
            loia::find_if(after->elements.begin(), after->elements.end(), [&dyn](const ElementInfo &info) { return info.id == dyn; });
        REQUIRE(found != after->elements.end());
        REQUIRE(found->props.size() == 1u);
        CHECK((loia::get<Enum>(found->props.front().value).token) == expected);
        if (check_unstyled) CHECK(!found->props.front().styled);
    };

    // Unmodified: placement matches before and after layout.
    {
        auto doc = open_rel(kFixture);
        REQUIRE(doc);
        const auto dyn = id("l_l");
        const auto before = (*doc)->get(dyn, loia::Vec<loia::String>::of("placement"));
        REQUIRE(before);
        CHECK((loia::get<Enum>(before->front().value).token) == "above");
        CHECK(!before->front().styled);
        query_placement(**doc, dyn, "above", true);
    }

    // Hidden empty Staff 1: pre-layout reflects Staff::show(); layout hides empty Staff 1 -> below.
    {
        loia::String xml = read_rel_text(kFixture);
        REQUIRE(!xml.empty());
        insert_after(xml, "<Style>",
                     "\n      <hideEmptyStaves>1</hideEmptyStaves>\n      <dontHideStavesInFirstSystem>0</dontHideStavesInFirstSystem>");
        insert_after(xml, "<eid>D_D</eid>", "\n        <hideWhenEmpty>on</hideWhenEmpty>");
        const auto s1 = xml.find("<Staff id=\"1\">");
        REQUIRE(s1);
        const auto s1_end = xml.find("</Staff>", *s1);
        REQUIRE(s1_end);
        xml = xml.substr(0, *s1) +
              loia::String("<Staff id=\"1\">"
                           "<Measure><eid>F_F</eid><voice><TimeSig><eid>I_I</eid><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                           "<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>"
                           "<Measure><eid>T_T</eid><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></"
                           "voice></Measure>") +
              xml.substr(*s1_end);
        const auto l_l = xml.find("<eid>l_l</eid>");
        REQUIRE(l_l);
        const auto va = xml.rfind("<voiceAssignment>currentVoiceOnly</voiceAssignment>", *l_l);
        REQUIRE(va);
        constexpr loia::StrView kOldAssignment = "<voiceAssignment>currentVoiceOnly</voiceAssignment>";
        xml = xml.substr(0, *va) + "<voiceAssignment>allInStaff</voiceAssignment>" + xml.substr(*va + kOldAssignment.size());

        auto doc = open_xml(xml);
        REQUIRE(doc);
        const auto dyn = id("l_l");
        CHECK(token(**doc, dyn, "placement") == "above");
        query_placement(**doc, dyn, "below", false);
    }
}

loia::Vec<loia::String> tie_warnings(const engrave::EditResult &result) {
    loia::Vec<loia::String> warnings;
    for (const auto &diag : result.diagnostics) {
        const loia::StrView msg = diag.message;
        if (diag.severity == engrave::Severity::WARNING && msg.contains("different pitches")) warnings.emplace_back(msg);
    }
    return warnings;
}

TEST("MismatchedTie/PitchAndPropertyEditsWarnOnlyWhenMismatched") {
    struct Case {
        const char *label;
        const char *fixture;
        bool golden;
        engrave::Batch batch;
        bool expect_rev_bump;
        loia::Vec<const char *> expected_warning_tokens; // empty => expect 0 warnings
    };

    const loia::StrView kTies = "engrave/tests/data/write470/ties.mscx";
    const loia::StrView kMis = "engrave/tests/data/write470/ties_mismatched.mscx";
    const Case cases[] = {
        {"one tied note repitched", kTies.data(), false, make_batch(SetPitch{id("G_G"), 62, 16}), true,
         loia::Vec<const char *>::of("H_H", "G_G", "J_J")},
        {"both tied notes repitched", kTies.data(), false, make_batch(SetPitch{id("G_G"), 62, 16}, SetPitch{id("J_J"), 62, 16}), true, {}},
        {"no-op repitch on mismatched tie", kMis.data(), false, make_batch(SetPitch{id("G_G"), 60, 14}), false, {}},
        {"recolor on mismatched tie", kMis.data(), false, make_batch(SetProperty{id("G_G"), "color", engrave::Color{255, 0, 0}}), true, {}},
        {"repair mismatched tie", kMis.data(), false, make_batch(SetPitch{id("J_J"), 60, 14}), true, {}},
        {"recolor on matched tie", kTies.data(), false, make_batch(SetProperty{id("J_J"), "color", engrave::Color{0, 0, 255}}), true, {}},
        {"symmetric linked tie deduplicates", "linked_parts.mscx", true, make_batch(SetPitch{id("I_I"), 74}), true,
         loia::Vec<const char *>::of("J_J", "I_I", "L_L")},
    };
    for (const auto &c : cases) {
        INFO("{}", c.label);
        auto doc = c.golden ? open_golden(c.fixture) : open_rel(c.fixture);
        REQUIRE(doc);
        const auto rev = (*doc)->revision();
        const auto res = (*doc)->edit(c.batch);
        REQUIRE(res, "{}", res.error().message.c_str());
        CHECK(!res->rejection);
        CHECK(res->applied == c.batch.ops.size());
        CHECK(res->revision == (c.expect_rev_bump ? rev + 1 : rev));
        if (loia::StrView(c.label) == "one tied note repitched")
            CHECK((loia::get<loia::i64>(engrave::harness::property(**doc, id("G_G"), "pitch"))) == 62);
        const auto warnings = tie_warnings(*res);
        if (c.expected_warning_tokens.empty()) {
            CHECK(warnings.empty());
        } else {
            REQUIRE(warnings.size() == 1u);
            for (const char *tok : c.expected_warning_tokens) CHECK(warnings.front().contains(tok), "{}", warnings.front());
        }
    }

    // Asymmetric linked tie: remove excerpt and Staff 1's tie while keeping Staff 2's tie on the linked copy.
    loia::String xml = read_rel_text("tests/data/inputs/golden/linked_parts.mscx");
    REQUIRE(!xml.empty());
    const auto first_score = xml.find("<Score>");
    REQUIRE(first_score);
    erase_block(xml, "<Score>", "</Score>", *first_score + 1);
    erase_block(xml, "<Spanner type=\"Tie\">", "</Spanner>");
    erase_block(xml, "<Spanner type=\"Tie\">", "</Spanner>");
    erase_block(xml, "<linkedTo>J_J</linkedTo>", "</linkedTo>");

    auto doc = open_xml(xml);
    REQUIRE(doc);
    const auto res = (*doc)->edit(make_batch(SetPitch{id("I_I"), 74}));
    REQUIRE(res, "{}", res.error().message.c_str());
    const auto warnings = tie_warnings(*res);
    REQUIRE(warnings.size() == 1u);
    CHECK(!warnings.front().contains("I_I"), "{}", warnings.front());
}

TEST("RestLayout/ZeroLineDistanceLaysOutWithoutUndefinedConversion") {
    loia::String xml = read_rel_text("src/importexport/mnx/tests/data/project_examples/dynamicsKbdVoices_ref.mscx");
    REQUIRE(!xml.empty());
    insert_after(xml, "<name>stdNormal</name>", "\n          <lineDistance>0</lineDistance>");
    auto doc = open_xml(xml);
    REQUIRE(doc);
    const auto laid_out_rests = (*doc)->query({.types = loia::Vec<loia::String>::of("Rest"), .layout_boxes = true});
    REQUIRE(laid_out_rests, "{}", laid_out_rests.error().message.c_str());
    CHECK(!laid_out_rests->elements.empty());
}

} // namespace
