#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "engrave/src/api/state.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/tests/core_test_env.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/spanner.h"
#include <engrave/fs.h>

namespace {

std::string utf8_path(const std::filesystem::path &path) {
    const auto u8 = path.generic_u8string();
    return {reinterpret_cast<const char *>(u8.data()), u8.size()};
}

using engrave::ElementId;
using engrave::ElementInfo;
using engrave::Enum;
using engrave::Format;
using engrave::ResetProperty;
using engrave::SetPitch;
using engrave::SetProperty;
using engrave::harness::find_id;

auto &g_corpus = engrave::test::core_env().golden_corpus;
auto &g_engine = engrave::test::core_env().engine;

std::unique_ptr<engrave::Document> open(std::string_view name) {
    const auto found = std::ranges::find(g_corpus, name, [](const std::filesystem::path &path) { return path.filename().string(); });
    EXPECT_NE(found, g_corpus.end()) << name << " is not in the corpus";
    if (found == g_corpus.end()) return nullptr;
    auto document = g_engine->open(utf8_path(*found));
    EXPECT_TRUE(document) << name << ": " << document.error().message;
    return document ? std::move(*document) : nullptr;
}

std::unique_ptr<engrave::Document> reopen(engrave::Document &document, Format format) {
    auto saved = document.export_score({.format = format});
    EXPECT_TRUE(saved) << saved.error().message;
    if (!saved) return nullptr;
    auto reopened = g_engine->open(*saved, {.format = format});
    EXPECT_TRUE(reopened) << reopened.error().message;
    return reopened ? std::move(*reopened) : nullptr;
}

std::string native_source(engrave::Document &document) {
    return music::export_native_score(engrave::DocumentAccess::context(document), engrave::DocumentAccess::project(document), "mscx",
                                      music::ExportOptions{.standalone_score = true, .transaction_snapshot = true})
        .value();
}

std::string token(engrave::Document &document, const ElementId &id, const std::string &name) {
    const auto read = document.get(id, {name});
    if (!read) return "error: " + read.error().message;
    if (read->size() != 1) return "error: no single value";
    const auto *value = std::get_if<Enum>(&read->front().value);
    return value ? value->token : "error: not an enum";
}

// What layout draws of a spanner: its first segment. A query boxes the spanner itself.
std::optional<engrave::LayoutBox> first_segment_box(engrave::Document &document, const ElementId &id) {
    const auto &source = static_cast<const mu::engraving::Spanner &>(engrave::harness::element(document, id));
    const auto *copy = engrave::harness::master_of(document).layout_copy(source);
    const auto *segment = static_cast<const mu::engraving::Spanner &>(copy ? *copy : source).front_segment();
    if (!segment) return std::nullopt;
    const auto box = segment->page_bounding_rect(mu::engraving::LdAccess::MAYBE_NOTINITED);
    return engrave::LayoutBox{0, box.x(), box.y(), box.width(), box.height()};
}

// The staff-0 elements of the given types with their page boxes.
std::vector<ElementInfo> laid_out(engrave::Document &document, std::vector<std::string> types) {
    types.push_back("Note");
    auto result = document.query({.types = std::move(types), .staves = {0}, .props = {"placement"}, .layout_boxes = true});
    EXPECT_TRUE(result) << result.error().message;
    if (!result) return {};
    for (auto &element : result->elements)
        if (element.type == "HairPin") element.box = first_segment_box(document, element.id);
    return std::move(result->elements);
}

enum struct Side { ABOVE, BELOW, NEITHER };

// Where an element sits against the notes of its own measure.
Side side_of_notes(const std::vector<ElementInfo> &elements, const ElementId &id) {
    const auto item = std::ranges::find(elements, id, &ElementInfo::id);
    if (item == elements.end() || !item->box) return Side::NEITHER;
    double top = std::numeric_limits<double>::max();
    double bottom = std::numeric_limits<double>::lowest();
    for (const auto &element : elements) {
        if (element.type != "Note" || element.measure_index != item->measure_index || !element.box) continue;
        top = std::min(top, element.box->y);
        bottom = std::max(bottom, element.box->y + element.box->height);
    }
    if (top > bottom) return Side::NEITHER;
    if (item->box->y + item->box->height <= top) return Side::ABOVE;
    if (item->box->y >= bottom) return Side::BELOW;
    return Side::NEITHER;
}

TEST(VoicePlacement, PlacementEditMovesDirectionItemsAboveAndSurvivesSaving) {
    auto document = open("layout_elements.mscx");
    ASSERT_TRUE(document);
    const std::vector<std::string> types{"Dynamic", "Expression", "HairPin"};
    std::vector<ElementId> ids;
    for (const auto &type : types) ids.push_back(find_id(*document, type));
    const auto before = native_source(*document);
    const auto source_layout = laid_out(*document, types);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i]);
        EXPECT_EQ(token(*document, ids[i], "placement"), "below");
        EXPECT_EQ(side_of_notes(source_layout, ids[i]), Side::BELOW);
    }
    ASSERT_TRUE(document->checkpoint("source"));

    engrave::Batch above;
    for (const auto &id : ids) above.ops.push_back(SetProperty{id, "placement", Enum{"above"}});
    const auto edited = document->edit(above);
    ASSERT_TRUE(edited) << edited.error().message;
    EXPECT_FALSE(edited->rejection);
    EXPECT_EQ(edited->revision, 2u);
    const auto edited_expression = document->get(ids[1], {"placement"});
    ASSERT_TRUE(edited_expression);
    EXPECT_FALSE(edited_expression->front().styled);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i]);
        EXPECT_EQ(token(*document, ids[i], "placement"), "above");
        EXPECT_EQ(token(*document, ids[i], "direction"), "up");
    }
    const auto edited_layout = laid_out(*document, types);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i]);
        EXPECT_EQ(token(*document, ids[i], "placement"), "above");
        EXPECT_EQ(side_of_notes(edited_layout, ids[i]), Side::ABOVE);
    }

    for (const Format format : {Format::MSCX, Format::MSCZ}) {
        SCOPED_TRACE(format == Format::MSCX ? "mscx" : "mscz");
        auto reopened = reopen(*document, format);
        ASSERT_TRUE(reopened);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            SCOPED_TRACE(types[i]);
            EXPECT_EQ(token(*reopened, ids[i], "placement"), "above");
        }
        const auto reopened_layout = laid_out(*reopened, types);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            SCOPED_TRACE(types[i]);
            EXPECT_EQ(side_of_notes(reopened_layout, ids[i]), Side::ABOVE);
        }
    }

    ASSERT_TRUE(document->restore_checkpoint("source"));
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i]);
        EXPECT_EQ(token(*document, ids[i], "placement"), "below");
        EXPECT_EQ(token(*document, ids[i], "direction"), "auto");
    }
    EXPECT_EQ(native_source(*document), before);

    ASSERT_TRUE(document->edit(above));
    engrave::Batch reset;
    for (const auto &id : ids) reset.ops.push_back(ResetProperty{id, "placement"});
    ASSERT_TRUE(document->edit(reset));
    const auto reset_expression = document->get(ids[1], {"placement"});
    ASSERT_TRUE(reset_expression);
    EXPECT_TRUE(reset_expression->front().styled);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i]);
        EXPECT_EQ(token(*document, ids[i], "direction"), "auto");
    }
    EXPECT_EQ(native_source(*document), before);
    const auto reset_layout = laid_out(*document, types);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i]);
        EXPECT_EQ(token(*document, ids[i], "placement"), "below");
        EXPECT_EQ(side_of_notes(reset_layout, ids[i]), Side::BELOW);
    }
}

// Two notes, G_G and J_J, both pitch 60, joined by tie H_H; ties_mismatched.mscx
// has J_J at pitch 62.
std::unique_ptr<engrave::Document> open_ties(std::string_view name) {
    auto document = g_engine->open(engrave::fs::join(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/write470"), name));
    EXPECT_TRUE(document) << name << ": " << document.error().message;
    return document ? std::move(*document) : nullptr;
}

ElementId id(std::string_view text) {
    const auto parsed = engrave::element_id_from_string(text);
    if (!parsed) throw std::invalid_argument(std::string(text) + " is not an element id");
    return *parsed;
}

TEST(VoicePlacement, CreationAboveSurvivesLayoutAndNativeRoundTrip) {
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const engrave::Address at = engrave::SegmentAddress{id("C_C"), 0, 0, {0, 1}, "ChordRest"};
    const auto result = document->edit({{engrave::Add{at, "Dynamic", {{"DYNAMIC_TYPE", Enum{"ff"}}, {"placement", Enum{"above"}}}},
                                         engrave::Add{at, "Expression", {{"text", std::string("dolce")}, {"placement", Enum{"above"}}}},
                                         engrave::AddSpanner{"HairPin", id("F_F"), id("I_I"), {{"placement", Enum{"above"}}}}}});
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_FALSE(result->rejection) << result->rejection->error.message;
    ASSERT_EQ(result->applied, 3u);
    std::vector<ElementId> ids;
    for (const auto &operation : result->ops) {
        ASSERT_EQ(operation.created.size(), 1u);
        ASSERT_TRUE(operation.created.front());
        ids.push_back(*operation.created.front());
        EXPECT_EQ(token(*document, ids.back(), "direction"), "up");
    }

    const auto verify = [&ids](engrave::Document &score) {
        const auto layout = laid_out(score, {"Dynamic", "Expression", "HairPin"});
        for (const ElementId &element_id : ids) {
            const auto found = std::ranges::find(layout, element_id, &ElementInfo::id);
            ASSERT_NE(found, layout.end());
            SCOPED_TRACE(found->type);
            ASSERT_EQ(found->props.size(), 1u);
            EXPECT_EQ(std::get<Enum>(found->props.front().value).token, "above");
            EXPECT_FALSE(found->props.front().styled);
            EXPECT_EQ(side_of_notes(layout, element_id), Side::ABOVE);
        }
    };
    verify(*document);
    for (const Format format : {Format::MSCX, Format::MSCZ}) {
        SCOPED_TRACE(format == Format::MSCX ? "mscx" : "mscz");
        auto reopened = reopen(*document, format);
        ASSERT_TRUE(reopened);
        verify(*reopened);
    }
}

TEST(VoicePlacement, AutomaticPlacementReadsStyleAndRepeatedResetIsANoOp) {
    auto document = open("layout_elements.mscx");
    ASSERT_TRUE(document);
    const auto dynamic = find_id(*document, "Dynamic");
    const auto styled = document->edit({{engrave::SetStyle{{}, "dynamicsHairpinVoiceBasedPlacement", Enum{"up"}}}});
    ASSERT_TRUE(styled) << styled.error().message;
    ASSERT_FALSE(styled->rejection) << styled->rejection->error.message;
    EXPECT_EQ(token(*document, dynamic, "direction"), "auto");
    EXPECT_EQ(token(*document, dynamic, "placement"), "above");
    const auto dynamic_prop = document->get(dynamic, {"placement"});
    ASSERT_TRUE(dynamic_prop);
    EXPECT_FALSE(dynamic_prop->front().styled);
    const auto layout = laid_out(*document, {"Dynamic"});
    EXPECT_EQ(side_of_notes(layout, dynamic), Side::ABOVE);
    EXPECT_EQ(token(*document, dynamic, "placement"), "above");

    for (int i = 0; i < 2; ++i) {
        const auto reset = document->edit({{ResetProperty{dynamic, "placement"}}});
        ASSERT_TRUE(reset) << reset.error().message;
        EXPECT_EQ(reset->applied, 1u);
        EXPECT_EQ(reset->revision, styled->revision);
        EXPECT_EQ(token(*document, dynamic, "placement"), "above");
    }
}

TEST(VoicePlacement, CenteredDynamicPlacementMatchesBeforeAndAfterLayout) {
    auto document = g_engine->open(
        engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data/project_examples/dynamicsKbdVoices_ref.mscx"));
    ASSERT_TRUE(document) << document.error().message;
    const auto dynamic = id("l_l");
    const auto before = (*document)->get(dynamic, {"placement"});
    ASSERT_TRUE(before);
    EXPECT_EQ(std::get<Enum>(before->front().value).token, "above");
    EXPECT_FALSE(before->front().styled);

    const auto after = (*document)->query({.types = {"Dynamic"}, .props = {"placement"}, .layout_boxes = true});
    ASSERT_TRUE(after) << after.error().message;
    const auto found = std::ranges::find(after->elements, dynamic, &ElementInfo::id);
    ASSERT_NE(found, after->elements.end());
    ASSERT_EQ(found->props.size(), 1u);
    EXPECT_EQ(std::get<Enum>(found->props.front().value).token, "above");
    EXPECT_FALSE(found->props.front().styled);
}

std::vector<std::string> tie_warnings(const engrave::EditResult &result) {
    std::vector<std::string> warnings;
    for (const auto &diagnostic : result.diagnostics)
        if (diagnostic.severity == engrave::Severity::WARNING && diagnostic.message.contains("different pitches"))
            warnings.push_back(diagnostic.message);
    return warnings;
}

TEST(MismatchedTie, PitchEditOfOneTiedNoteCommitsAndWarns) {
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const auto result = document->edit({{SetPitch{id("G_G"), 62, 16}}});
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(result->applied, 1u);
    EXPECT_FALSE(result->rejection);
    EXPECT_EQ(std::get<std::int64_t>(engrave::harness::property(*document, id("G_G"), "pitch")), 62);
    const auto warnings = tie_warnings(*result);
    ASSERT_EQ(warnings.size(), 1u);
    for (const auto *named : {"H_H", "G_G", "J_J"}) EXPECT_TRUE(warnings.front().contains(named)) << warnings.front();
}

TEST(MismatchedTie, PitchEditOfBothTiedNotesInOneBatchDoesNotWarn) {
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const auto result = document->edit({{SetPitch{id("G_G"), 62, 16}, SetPitch{id("J_J"), 62, 16}}});
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(result->applied, 2u);
    EXPECT_TRUE(tie_warnings(*result).empty());
}

TEST(MismatchedTie, NoOpPitchEditOfMismatchedTieDoesNotWarn) {
    auto document = open_ties("ties_mismatched.mscx");
    ASSERT_TRUE(document);
    const auto revision = document->revision();
    const auto result = document->edit({{SetPitch{id("G_G"), 60, 14}}});
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(result->applied, 1u);
    EXPECT_EQ(result->revision, revision);
    EXPECT_TRUE(result->diagnostics.empty());
}

TEST(MismatchedTie, EditsThatLeaveNoMismatchedTieDoNotWarn) {
    {
        auto document = open_ties("ties_mismatched.mscx");
        ASSERT_TRUE(document);
        const auto recolored = document->edit({{SetProperty{id("G_G"), "color", engrave::Color{255, 0, 0}}}});
        ASSERT_TRUE(recolored) << recolored.error().message;
        EXPECT_EQ(recolored->revision, 2u);
        EXPECT_TRUE(recolored->diagnostics.empty());
        const auto repaired = document->edit({{SetPitch{id("J_J"), 60, 14}}});
        ASSERT_TRUE(repaired) << repaired.error().message;
        EXPECT_EQ(repaired->revision, 3u);
        EXPECT_TRUE(tie_warnings(*repaired).empty());
    }
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const auto recolored = document->edit({{SetProperty{id("J_J"), "color", engrave::Color{0, 0, 255}}}});
    ASSERT_TRUE(recolored) << recolored.error().message;
    EXPECT_TRUE(recolored->diagnostics.empty());
}

std::string read_file_text(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::vector<std::byte> to_bytes(std::string_view text) {
    std::vector<std::byte> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char ch) { return static_cast<std::byte>(static_cast<unsigned char>(ch)); });
    return bytes;
}

TEST(MismatchedTie, PitchEditWarnsForAsymmetricLinkedTieAndDeduplicatesSymmetric) {
    // Symmetric linked tie: master + linked staff both have linked ties -> single deduplicated warning.
    {
        auto document = open("linked_parts.mscx");
        ASSERT_TRUE(document);
        const auto result = document->edit({{SetPitch{id("I_I"), 74}}});
        ASSERT_TRUE(result) << result.error().message;
        const auto warnings = tie_warnings(*result);
        ASSERT_EQ(warnings.size(), 1u);
        EXPECT_TRUE(warnings.front().contains("J_J")) << warnings.front();
        EXPECT_TRUE(warnings.front().contains("I_I")) << warnings.front();
        EXPECT_TRUE(warnings.front().contains("L_L")) << warnings.front();
    }

    // Asymmetric linked tie: drop the excerpt (<Score> nested inside master <Score>) and
    // Staff 1's tie (I_I -> L_L) while keeping Staff 2's tie as a standalone tie on the
    // linked copy. Repitching untied I_I still changes Staff 2's linked note and must warn
    // about Staff 2's mismatched tie.
    std::string xml = read_file_text(std::filesystem::path(ENGRAVE_TEST_SOURCE_ROOT) / "tests/data/inputs/golden/linked_parts.mscx");
    ASSERT_FALSE(xml.empty());
    const auto first_score = xml.find("<Score>");
    ASSERT_NE(first_score, std::string::npos);
    const auto excerpt_score = xml.find("<Score>", first_score + 1);
    ASSERT_NE(excerpt_score, std::string::npos);
    const auto excerpt_end = xml.find("</Score>", excerpt_score);
    ASSERT_NE(excerpt_end, std::string::npos);
    xml.erase(excerpt_score, excerpt_end + std::string_view("</Score>").size() - excerpt_score);
    for (int i = 0; i < 2; ++i) {
        const auto start = xml.find("<Spanner type=\"Tie\">");
        ASSERT_NE(start, std::string::npos);
        const auto end = xml.find("</Spanner>", start);
        ASSERT_NE(end, std::string::npos);
        xml.erase(start, end + std::string_view("</Spanner>").size() - start);
    }
    const auto link_tag = xml.find("<linkedTo>J_J</linkedTo>");
    ASSERT_NE(link_tag, std::string::npos);
    xml.erase(link_tag, std::string_view("<linkedTo>J_J</linkedTo>").size());

    auto document = g_engine->open(to_bytes(xml), {.format = Format::MSCX});
    ASSERT_TRUE(document) << document.error().message;
    const auto result = (*document)->edit({{SetPitch{id("I_I"), 74}}});
    ASSERT_TRUE(result) << result.error().message;
    const auto warnings = tie_warnings(*result);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_FALSE(warnings.front().contains("I_I")) << warnings.front();
}

TEST(VoicePlacement, CenteredDynamicWithHiddenEmptyStaffResolvesAfterLayout) {
    std::string xml = read_file_text(std::filesystem::path(ENGRAVE_TEST_SOURCE_ROOT) /
                                     "src/importexport/mnx/tests/data/project_examples/dynamicsKbdVoices_ref.mscx");
    ASSERT_FALSE(xml.empty());
    const auto style_pos = xml.find("<Style>");
    ASSERT_NE(style_pos, std::string::npos);
    xml.insert(style_pos + std::string_view("<Style>").size(),
               "\n      <hideEmptyStaves>1</hideEmptyStaves>\n      <dontHideStavesInFirstSystem>0</dontHideStavesInFirstSystem>");
    const auto staff1_decl = xml.find("<eid>D_D</eid>");
    ASSERT_NE(staff1_decl, std::string::npos);
    xml.insert(staff1_decl + std::string_view("<eid>D_D</eid>").size(), "\n        <hideWhenEmpty>on</hideWhenEmpty>");

    // Make Staff 1 empty across both measures so system layout hides it, and make l_l a
    // staff-wide centered dynamic (otherwise currentVoiceOnly voice 0 stays above voice 1).
    const auto staff1_start = xml.find("<Staff id=\"1\">");
    const auto staff1_end = xml.find("</Staff>", staff1_start);
    ASSERT_NE(staff1_start, std::string::npos);
    ASSERT_NE(staff1_end, std::string::npos);
    xml.replace(staff1_start, staff1_end - staff1_start,
                "<Staff id=\"1\">"
                "<Measure><eid>F_F</eid><voice><TimeSig><eid>I_I</eid><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                "<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>"
                "<Measure><eid>T_T</eid><voice>"
                "<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>");
    const auto l_l_pos = xml.find("<eid>l_l</eid>");
    ASSERT_NE(l_l_pos, std::string::npos);
    const auto va_pos = xml.rfind("<voiceAssignment>currentVoiceOnly</voiceAssignment>", l_l_pos);
    ASSERT_NE(va_pos, std::string::npos);
    xml.replace(va_pos, std::string_view("<voiceAssignment>currentVoiceOnly</voiceAssignment>").size(),
                "<voiceAssignment>allInStaff</voiceAssignment>");

    auto document = g_engine->open(to_bytes(xml), {.format = Format::MSCX});
    ASSERT_TRUE(document) << document.error().message;

    // Pre-layout reflects score-wide Staff::show(); layout hides empty Staff 1 on system 1.
    const auto dynamic = id("l_l");
    const auto before = (*document)->get(dynamic, {"placement"});
    ASSERT_TRUE(before) << before.error().message;
    EXPECT_EQ(std::get<Enum>(before->front().value).token, "above");

    const auto after = (*document)->query({.types = {"Dynamic"}, .props = {"placement"}, .layout_boxes = true});
    ASSERT_TRUE(after) << after.error().message;
    const auto found = std::ranges::find(after->elements, dynamic, &ElementInfo::id);
    ASSERT_NE(found, after->elements.end());
    ASSERT_EQ(found->props.size(), 1u);
    EXPECT_EQ(std::get<Enum>(found->props.front().value).token, "below");
}

TEST(RestLayout, ZeroLineDistanceLaysOutWithoutUndefinedConversion) {
    std::string xml = read_file_text(std::filesystem::path(ENGRAVE_TEST_SOURCE_ROOT) /
                                     "src/importexport/mnx/tests/data/project_examples/dynamicsKbdVoices_ref.mscx");
    ASSERT_FALSE(xml.empty());
    const auto staff_type = xml.find("<name>stdNormal</name>");
    ASSERT_NE(staff_type, std::string::npos);
    xml.insert(staff_type + std::string_view("<name>stdNormal</name>").size(), "\n          <lineDistance>0</lineDistance>");

    auto document = g_engine->open(to_bytes(xml), {.format = Format::MSCX});
    ASSERT_TRUE(document) << document.error().message;
    const auto laid_out_rests = (*document)->query({.types = {"Rest"}, .layout_boxes = true});
    ASSERT_TRUE(laid_out_rests) << laid_out_rests.error().message;
    EXPECT_FALSE(laid_out_rests->elements.empty());
}

} // namespace
