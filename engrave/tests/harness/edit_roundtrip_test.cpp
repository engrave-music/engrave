#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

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

loia::Optional<loia::Box<engrave::Document>> open(std::string_view name) {
    const auto found = std::ranges::find(g_corpus, name, [](const std::filesystem::path &path) { return path.filename().string(); });
    EXPECT_NE(found, g_corpus.end()) << name << " is not in the corpus";
    if (found == g_corpus.end()) return loia::nullopt;
    const std::string path = utf8_path(*found);
    auto document = g_engine->open(loia::StrView(path.data(), path.size()));
    EXPECT_TRUE(document) << name << ": " << document.error().message.c_str();
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

loia::Optional<loia::Box<engrave::Document>> reopen(engrave::Document &document, Format format) {
    auto saved = document.export_score({.format = format});
    EXPECT_TRUE(saved) << saved.error().message.c_str();
    if (!saved) return loia::nullopt;
    auto reopened = g_engine->open(saved->as_span(), {.format = format});
    EXPECT_TRUE(reopened) << reopened.error().message.c_str();
    return reopened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*reopened)) : loia::nullopt;
}

std::string native_source(engrave::Document &document) {
    auto exported = music::export_native_score(engrave::DocumentAccess::context(document), engrave::DocumentAccess::project(document),
                                               "mscx", music::ExportOptions{.standalone_score = true, .transaction_snapshot = true});
    EXPECT_TRUE(exported) << exported.error().message.c_str();
    return exported ? engrave::harness::to_std(*exported) : std::string{};
}

std::string token(engrave::Document &document, const ElementId &id, const std::string &name) {
    const auto read = document.get(id, loia::Vec<loia::String>::of(loia::String(name.data(), name.size())));
    if (!read) return "error: " + engrave::harness::to_std(read.error().message);
    if (read->size() != 1) return "error: no single value";
    const auto *value = std::get_if<Enum>(&read->front().value);
    return value ? engrave::harness::to_std(value->token) : "error: not an enum";
}

// What layout draws of a spanner: its first segment. A query boxes the spanner itself.
loia::Optional<engrave::LayoutBox> first_segment_box(engrave::Document &document, const ElementId &id) {
    const auto &source = static_cast<const mu::engraving::Spanner &>(engrave::harness::element(document, id));
    const auto *copy = engrave::harness::master_of(document).layout_copy(source);
    const auto *segment = static_cast<const mu::engraving::Spanner &>(copy ? *copy : source).front_segment();
    if (!segment) return loia::nullopt;
    const auto box = segment->page_bounding_rect(mu::engraving::LdAccess::MAYBE_NOTINITED);
    return engrave::LayoutBox{0, box.x(), box.y(), box.width(), box.height()};
}

// The staff-0 elements of the given types with their page boxes.
loia::Vec<ElementInfo> laid_out(engrave::Document &document, loia::Vec<loia::String> types) {
    types.push_back(loia::String("Note"));
    auto result = document.query({.types = loia::move(types),
                                  .staves = loia::Vec<loia::i32>::of(0),
                                  .props = loia::Vec<loia::String>::of("placement"),
                                  .layout_boxes = true});
    EXPECT_TRUE(result) << result.error().message.c_str();
    if (!result) return {};
    for (auto &element : result->elements)
        if (element.type == "HairPin") element.box = first_segment_box(document, element.id);
    return loia::move(result->elements);
}

enum struct Side { ABOVE, BELOW, NEITHER };

// Where an element sits against the notes of its own measure.
Side side_of_notes(const loia::Vec<ElementInfo> &elements, const ElementId &id) {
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
    const loia::Vec<loia::String> types = loia::Vec<loia::String>::of("Dynamic", "Expression", "HairPin");
    std::vector<ElementId> ids;
    for (const auto &type : types) ids.push_back(find_id(**document, std::string_view(type.data(), type.size())));
    const auto before = native_source(**document);
    const auto source_layout = laid_out(**document, types);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i].c_str());
        EXPECT_EQ(token(**document, ids[i], "placement"), "below");
        EXPECT_EQ(side_of_notes(source_layout, ids[i]), Side::BELOW);
    }
    ASSERT_TRUE((*document)->checkpoint("source"));

    engrave::Batch above;
    for (const auto &id : ids) above.ops.push_back(SetProperty{id, "placement", Enum{"above"}});
    const auto edited = (*document)->edit(above);
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    EXPECT_FALSE(edited->rejection);
    EXPECT_EQ(edited->revision, 2u);
    const auto edited_expression = (*document)->get(ids[1], loia::Vec<loia::String>::of("placement"));
    ASSERT_TRUE(edited_expression);
    EXPECT_FALSE(edited_expression->front().styled);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i].c_str());
        EXPECT_EQ(token(**document, ids[i], "placement"), "above");
        EXPECT_EQ(token(**document, ids[i], "direction"), "up");
    }
    const auto edited_layout = laid_out(**document, types);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i].c_str());
        EXPECT_EQ(token(**document, ids[i], "placement"), "above");
        EXPECT_EQ(side_of_notes(edited_layout, ids[i]), Side::ABOVE);
    }

    for (const Format format : {Format::MSCX, Format::MSCZ}) {
        SCOPED_TRACE(format == Format::MSCX ? "mscx" : "mscz");
        auto reopened = reopen(**document, format);
        ASSERT_TRUE(reopened);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            SCOPED_TRACE(types[i].c_str());
            EXPECT_EQ(token(**reopened, ids[i], "placement"), "above");
        }
        const auto reopened_layout = laid_out(**reopened, types);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            SCOPED_TRACE(types[i].c_str());
            EXPECT_EQ(side_of_notes(reopened_layout, ids[i]), Side::ABOVE);
        }
    }

    ASSERT_TRUE((*document)->restore_checkpoint("source"));
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i].c_str());
        EXPECT_EQ(token(**document, ids[i], "placement"), "below");
        EXPECT_EQ(token(**document, ids[i], "direction"), "auto");
    }
    EXPECT_EQ(native_source(**document), before);

    ASSERT_TRUE((*document)->edit(above));
    engrave::Batch reset;
    for (const auto &id : ids) reset.ops.push_back(ResetProperty{id, "placement"});
    ASSERT_TRUE((*document)->edit(reset));
    const auto reset_expression = (*document)->get(ids[1], loia::Vec<loia::String>::of("placement"));
    ASSERT_TRUE(reset_expression);
    EXPECT_TRUE(reset_expression->front().styled);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i].c_str());
        EXPECT_EQ(token(**document, ids[i], "direction"), "auto");
    }
    EXPECT_EQ(native_source(**document), before);
    const auto reset_layout = laid_out(**document, types);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        SCOPED_TRACE(types[i].c_str());
        EXPECT_EQ(token(**document, ids[i], "placement"), "below");
        EXPECT_EQ(side_of_notes(reset_layout, ids[i]), Side::BELOW);
    }
}

// Two notes, G_G and J_J, both pitch 60, joined by tie H_H; ties_mismatched.mscx
// has J_J at pitch 62.
loia::Optional<loia::Box<engrave::Document>> open_ties(std::string_view name) {
    const loia::String path = engrave::fs::join(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/write470"),
                                                loia::StrView(name.data(), name.size()));
    auto document = g_engine->open(path.view());
    EXPECT_TRUE(document) << name << ": " << document.error().message.c_str();
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

ElementId id(std::string_view text) {
    const auto parsed = engrave::element_id_from_string(loia::StrView(text.data(), text.size()));
    if (!parsed) throw std::invalid_argument(std::string(text) + " is not an element id");
    return *parsed;
}

TEST(VoicePlacement, CreationAboveSurvivesLayoutAndNativeRoundTrip) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const engrave::Address at = engrave::SegmentAddress{id("C_C"), 0, 0, {0, 1}, "ChordRest"};
    const auto result = (*document)->edit({loia::Vec<engrave::Op>::of(
        engrave::Op{engrave::Add{at, "Dynamic", Props::of(Prop{"DYNAMIC_TYPE", Enum{"ff"}}, Prop{"placement", Enum{"above"}})}},
        engrave::Op{engrave::Add{at, "Expression", Props::of(Prop{"text", loia::String("dolce")}, Prop{"placement", Enum{"above"}})}},
        engrave::Op{engrave::AddSpanner{"HairPin", id("F_F"), id("I_I"), Props::of(Prop{"placement", Enum{"above"}})}})});
    ASSERT_TRUE(result) << result.error().message.c_str();
    ASSERT_FALSE(result->rejection) << result->rejection->error.message.c_str();
    ASSERT_EQ(result->applied, 3u);
    std::vector<ElementId> ids;
    for (const auto &operation : result->ops) {
        ASSERT_EQ(operation.created.size(), 1u);
        ASSERT_TRUE(operation.created.front());
        ids.push_back(*operation.created.front());
        EXPECT_EQ(token(**document, ids.back(), "direction"), "up");
    }

    const auto verify = [&ids](engrave::Document &score) {
        const auto layout = laid_out(score, loia::Vec<loia::String>::of("Dynamic", "Expression", "HairPin"));
        for (const ElementId &element_id : ids) {
            const auto found = std::ranges::find(layout, element_id, &ElementInfo::id);
            ASSERT_NE(found, layout.end());
            SCOPED_TRACE(found->type.c_str());
            ASSERT_EQ(found->props.size(), 1u);
            EXPECT_EQ(std::get<Enum>(found->props.front().value).token, "above");
            EXPECT_FALSE(found->props.front().styled);
            EXPECT_EQ(side_of_notes(layout, element_id), Side::ABOVE);
        }
    };
    verify(**document);
    for (const Format format : {Format::MSCX, Format::MSCZ}) {
        SCOPED_TRACE(format == Format::MSCX ? "mscx" : "mscz");
        auto reopened = reopen(**document, format);
        ASSERT_TRUE(reopened);
        verify(**reopened);
    }
}

TEST(VoicePlacement, AutomaticPlacementReadsStyleAndRepeatedResetIsANoOp) {
    auto document = open("layout_elements.mscx");
    ASSERT_TRUE(document);
    const auto dynamic = find_id(**document, "Dynamic");
    const auto styled = (*document)->edit(
        {loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetStyle{loia::nullopt, "dynamicsHairpinVoiceBasedPlacement", Enum{"up"}}})});
    ASSERT_TRUE(styled) << styled.error().message.c_str();
    ASSERT_FALSE(styled->rejection) << styled->rejection->error.message.c_str();
    EXPECT_EQ(token(**document, dynamic, "direction"), "auto");
    EXPECT_EQ(token(**document, dynamic, "placement"), "above");
    const auto dynamic_prop = (*document)->get(dynamic, loia::Vec<loia::String>::of("placement"));
    ASSERT_TRUE(dynamic_prop);
    EXPECT_FALSE(dynamic_prop->front().styled);
    const auto layout = laid_out(**document, loia::Vec<loia::String>::of("Dynamic"));
    EXPECT_EQ(side_of_notes(layout, dynamic), Side::ABOVE);
    EXPECT_EQ(token(**document, dynamic, "placement"), "above");

    for (int i = 0; i < 2; ++i) {
        const auto reset = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{ResetProperty{dynamic, "placement"}})});
        ASSERT_TRUE(reset) << reset.error().message.c_str();
        EXPECT_EQ(reset->applied, 1u);
        EXPECT_EQ(reset->revision, styled->revision);
        EXPECT_EQ(token(**document, dynamic, "placement"), "above");
    }
}

TEST(VoicePlacement, CenteredDynamicPlacementMatchesBeforeAndAfterLayout) {
    const loia::String path =
        engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/importexport/mnx/tests/data/project_examples/dynamicsKbdVoices_ref.mscx");
    auto document = g_engine->open(path.view());
    ASSERT_TRUE(document) << document.error().message.c_str();
    const auto dynamic = id("l_l");
    const auto before = (*document)->get(dynamic, loia::Vec<loia::String>::of("placement"));
    ASSERT_TRUE(before);
    EXPECT_EQ(std::get<Enum>(before->front().value).token, "above");
    EXPECT_FALSE(before->front().styled);

    const auto after = (*document)->query(
        {.types = loia::Vec<loia::String>::of("Dynamic"), .props = loia::Vec<loia::String>::of("placement"), .layout_boxes = true});
    ASSERT_TRUE(after) << after.error().message.c_str();
    const auto found = std::ranges::find(after->elements, dynamic, &ElementInfo::id);
    ASSERT_NE(found, after->elements.end());
    ASSERT_EQ(found->props.size(), 1u);
    EXPECT_EQ(std::get<Enum>(found->props.front().value).token, "above");
    EXPECT_FALSE(found->props.front().styled);
}

std::vector<std::string> tie_warnings(const engrave::EditResult &result) {
    std::vector<std::string> warnings;
    for (const auto &diagnostic : result.diagnostics) {
        const std::string_view message(diagnostic.message.data(), diagnostic.message.size());
        if (diagnostic.severity == engrave::Severity::WARNING && message.contains("different pitches")) warnings.emplace_back(message);
    }
    return warnings;
}

TEST(MismatchedTie, PitchEditOfOneTiedNoteCommitsAndWarns) {
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const auto result = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetPitch{id("G_G"), 62, 16}})});
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_EQ(result->applied, 1u);
    EXPECT_FALSE(result->rejection);
    EXPECT_EQ(std::get<std::int64_t>(engrave::harness::property(**document, id("G_G"), "pitch")), 62);
    const auto warnings = tie_warnings(*result);
    ASSERT_EQ(warnings.size(), 1u);
    for (const auto *named : {"H_H", "G_G", "J_J"}) EXPECT_TRUE(warnings.front().contains(named)) << warnings.front();
}

TEST(MismatchedTie, PitchEditOfBothTiedNotesInOneBatchDoesNotWarn) {
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const auto result =
        (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetPitch{id("G_G"), 62, 16}}, engrave::Op{SetPitch{id("J_J"), 62, 16}})});
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_EQ(result->applied, 2u);
    EXPECT_TRUE(tie_warnings(*result).empty());
}

TEST(MismatchedTie, NoOpPitchEditOfMismatchedTieDoesNotWarn) {
    auto document = open_ties("ties_mismatched.mscx");
    ASSERT_TRUE(document);
    const auto revision = (*document)->revision();
    const auto result = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetPitch{id("G_G"), 60, 14}})});
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_EQ(result->applied, 1u);
    EXPECT_EQ(result->revision, revision);
    EXPECT_TRUE(result->diagnostics.empty());
}

TEST(MismatchedTie, EditsThatLeaveNoMismatchedTieDoNotWarn) {
    {
        auto document = open_ties("ties_mismatched.mscx");
        ASSERT_TRUE(document);
        const auto recolored =
            (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetProperty{id("G_G"), "color", engrave::Color{255, 0, 0}}})});
        ASSERT_TRUE(recolored) << recolored.error().message.c_str();
        EXPECT_EQ(recolored->revision, 2u);
        EXPECT_TRUE(recolored->diagnostics.empty());
        const auto repaired = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetPitch{id("J_J"), 60, 14}})});
        ASSERT_TRUE(repaired) << repaired.error().message.c_str();
        EXPECT_EQ(repaired->revision, 3u);
        EXPECT_TRUE(tie_warnings(*repaired).empty());
    }
    auto document = open_ties("ties.mscx");
    ASSERT_TRUE(document);
    const auto recolored =
        (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetProperty{id("J_J"), "color", engrave::Color{0, 0, 255}}})});
    ASSERT_TRUE(recolored) << recolored.error().message.c_str();
    EXPECT_TRUE(recolored->diagnostics.empty());
}

std::string read_file_text(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

loia::Span<const loia::u8> to_bytes(std::string_view text) { return loia::as_bytes(loia::Span<const char>(text.data(), text.size())); }

TEST(MismatchedTie, PitchEditWarnsForAsymmetricLinkedTieAndDeduplicatesSymmetric) {
    // Symmetric linked tie: master + linked staff both have linked ties -> single deduplicated warning.
    {
        auto document = open("linked_parts.mscx");
        ASSERT_TRUE(document);
        const auto result = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetPitch{id("I_I"), 74}})});
        ASSERT_TRUE(result) << result.error().message.c_str();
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
    ASSERT_TRUE(document) << document.error().message.c_str();
    const auto result = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{SetPitch{id("I_I"), 74}})});
    ASSERT_TRUE(result) << result.error().message.c_str();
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
    ASSERT_TRUE(document) << document.error().message.c_str();

    // Pre-layout reflects score-wide Staff::show(); layout hides empty Staff 1 on system 1.
    const auto dynamic = id("l_l");
    const auto before = (*document)->get(dynamic, loia::Vec<loia::String>::of("placement"));
    ASSERT_TRUE(before) << before.error().message.c_str();
    EXPECT_EQ(std::get<Enum>(before->front().value).token, "above");

    const auto after = (*document)->query(
        {.types = loia::Vec<loia::String>::of("Dynamic"), .props = loia::Vec<loia::String>::of("placement"), .layout_boxes = true});
    ASSERT_TRUE(after) << after.error().message.c_str();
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
    ASSERT_TRUE(document) << document.error().message.c_str();
    const auto laid_out_rests = (*document)->query({.types = loia::Vec<loia::String>::of("Rest"), .layout_boxes = true});
    ASSERT_TRUE(laid_out_rests) << laid_out_rests.error().message.c_str();
    EXPECT_FALSE(laid_out_rests->elements.empty());
}

} // namespace
