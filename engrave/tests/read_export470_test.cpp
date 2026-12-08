#include <loia/hash_map.h>
#include <pugixml.hpp>

#include "engraving/dom/bracketitem.h"
#include "engraving/dom/chordlist.h"
#include "engraving/dom/partialtie.h"
#include "engraving/dom/textlinebase.h"
#include "engraving/rw/write/write470plan.h"
#include "global/containers.h"
#include "global/io/writebudget.h"
#include "read_test_fixture.h"
#include "test_json.h"

using namespace read_test;

namespace {

constexpr std::string_view kRestMeasure = "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>";

loia::String write470_sibling(loia::StrView name) { return engrave::fs::join(engrave::fs::parent_path(write470_fixture()), name); }

loia::String golden_file(loia::StrView name) {
    return engrave::fs::join(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden"), name);
}

struct StringXmlWriter : pugi::xml_writer {
    loia::StrBuf out;

    void write(const void *data, std::size_t size) override { out.append(static_cast<const char *>(data), size); }
};

loia::String save_xml(const pugi::xml_document &doc) {
    StringXmlWriter writer;
    doc.save(writer);
    return writer.out.take();
}

bool parse_export(pugi::xml_document &xml, const engrave::ExportOutput &result) {
    return bool(xml.load_buffer(result.bytes.data(), result.bytes.size()));
}

std::string replace_once(std::string text, std::string_view from, std::string_view to) {
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

std::string five_00_text(loia::StrView path) {
    return replace_once(read_text(path), "<museScore version=\"4.70\">", "<museScore version=\"5.00\">");
}

std::string duplicate_first_measure(std::string source) {
    const auto start = source.find("<Measure>"), end = source.find("</Measure>", start);
    if (start == std::string::npos || end == std::string::npos) return source;
    const auto close_end = end + std::string_view("</Measure>").size();
    std::string second = source.substr(start, close_end - start);
    for (const auto &[from, to] : {std::pair{"C_C", "H_H"}, {"D_D", "I_I"}, {"E_E", "J_J"}, {"F_F", "K_K"}, {"G_G", "L_L"}})
        second = replace_once(std::move(second), from, to);
    return source.insert(close_end, second);
}

std::string connector_score(loia::StrView first_staff, loia::StrView second_staff = kRestMeasure, loia::StrView spanners = "") {
    return to_std_string(loia::format(R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Part id="1"><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff>
<Staff><eid>C_C</eid><StaffType group="pitched"/></Staff><Instrument id="piano">
<instrumentId>keyboard.piano</instrumentId><Channel><program value="0"/></Channel>
</Instrument></Part><Staff id="1">{}</Staff><Staff id="2">{}</Staff><SpannerMap>{}</SpannerMap></Score></museScore>)",
                                      first_staff, second_staff, spanners));
}

std::string percussion_score(loia::StrView first_staff, std::string_view drums_xml, bool starts_percussion = true) {
    auto src = connector_score(first_staff);
    if (starts_percussion) src = replace_once(std::move(src), "group=\"pitched\"", "group=\"percussion\"");
    src.insert(src.find("<instrumentId>"), "<useDrumset>1</useDrumset>" + std::string(drums_xml));
    return src;
}

loia::HashMap<std::string, std::string> zip_entries(loia::Span<const loia::u8> archive) {
    auto bytes = loia::Vec<loia::u8>::from_span(archive);
    auto buffer = muse::io::Buffer::opened(muse::io::IODevice::READ_ONLY, &bytes);
    muse::ZipReader zip(&buffer);
    loia::HashMap<std::string, std::string> result;
    for (const auto &entry : zip.file_info_list()) {
        const std::string name(entry.file_path.data(), entry.file_path.size());
        const auto data = zip.file_data(name);
        EXPECT_TRUE(result.emplace(name, std::string(reinterpret_cast<const char *>(data.data()), data.size())).second) << name;
    }
    EXPECT_FALSE(zip.has_error());
    EXPECT_FALSE(result.empty());
    return result;
}

void use_full_staff_in_lower_excerpt(pugi::xml_node master) {
    auto lower = master.select_node("Score[eid='I_I']").node();
    lower.remove_child("Tracklist");
    auto m = lower.child("Staff").child("Measure");
    m.prepend_child("voice").append_child("Rest").append_child("durationType").text().set("measure");
    m.insert_child_after("voice", m.child("voice"));
}

engrave::Result<engrave::ExportOutput> export_470(engrave::Document &doc, engrave::Format format = engrave::Format::MSCX,
                                                  engrave::ScoreSel score = {}) {
    return doc.export_score_with_warnings({.format = format, .score = score, .native_version = "4.70"});
}

engrave::Result<engrave::ExportOutput> export_470_parsed(engrave::Document &doc, pugi::xml_document &xml) {
    auto out = export_470(doc);
    if (out) {
        EXPECT_TRUE(out->warnings.empty());
        EXPECT_TRUE(parse_export(xml, *out));
    }
    return out;
}

void expect_470_refused(engrave::Document &doc, std::string_view detail, const char *code = "B470_UNSUPPORTED_FEATURE",
                        std::string_view object_id = {}, bool check_plan = false, bool require_single = true) {
    if (check_plan) {
        const auto plan = mu::engraving::write::build_write470_plan(master_of(doc));
        ASSERT_TRUE(plan.refusal) << detail;
        EXPECT_EQ(plan.refusal->code, ErrorCode::UNSUPPORTED) << detail;
        if (require_single) {
            ASSERT_EQ(plan.warnings.size(), 1u) << plan.refusal->message.c_str();
        } else {
            ASSERT_FALSE(plan.warnings.empty()) << detail;
        }
        EXPECT_EQ(plan.warnings.front().code, code);
    }
    const auto result = export_470(doc);
    ASSERT_FALSE(result) << detail;
    EXPECT_EQ(result.error().code, ErrorCode::UNSUPPORTED) << detail;
    if (require_single) {
        ASSERT_EQ(result.error().export_warnings.size(), 1u) << result.error().message.c_str();
    } else {
        ASSERT_FALSE(result.error().export_warnings.empty()) << detail;
    }
    const auto &warning = result.error().export_warnings.front();
    EXPECT_EQ(warning.code, code);
    if (!detail.empty())
        EXPECT_NE(result.error().message.find(loia::String(detail.data(), detail.size())), std::string::npos)
            << result.error().message.c_str();
    if (!object_id.empty()) {
        ASSERT_TRUE(warning.object) << detail;
        EXPECT_EQ(warning.object->id, loia::String(object_id.data(), object_id.size()));
    }
}

} // namespace

TEST(Export470Plan, PlansBothTieReceiversAndPollsBeforePublishing) {
    auto doc = open_path(write470_sibling("ties.mscx"));
    ASSERT_TRUE(doc);
    auto &score = master_of(**doc);
    using namespace mu::engraving::write;
    using Progress = engrave::testing::Write470Progress;
    muse::io::WriteBudget budget;
    budget.cancelled.emplace([] {
        auto p = engrave::testing::write470_progress();
        return p.stage == Progress::Stage::CONVERTING && p.units >= 2;
    });
    {
        muse::io::WriteBudgetScope scope(budget);
        loia::ignore = build_write470_plan(score);
        EXPECT_EQ(budget.failure, muse::io::WriteBudget::Failure::CANCELLED);
    }
    EXPECT_EQ(engrave::testing::write470_progress().stage, Progress::Stage::NONE);
    const auto plan = build_write470_plan(score);
    ASSERT_FALSE(plan.refusal);
    EXPECT_TRUE(plan.warnings.empty());
    const auto &data = plan.scores.at(&score);
    EXPECT_TRUE(data.features.ties);
    ASSERT_EQ(data.note_connectors.size(), 2u);
    for (const auto &[note, connectors] : data.note_connectors) {
        ASSERT_EQ(connectors.size(), 1u);
        const auto &ev = connectors.front();
        EXPECT_EQ(ev.start, note->tie_for_non_partial() != nullptr);
        EXPECT_EQ(ev.relative_destination.frac(), (mu::engraving::Fraction(ev.start ? 1 : -1, 2)));
        EXPECT_EQ(ev.relative_destination.note(), 0);
        EXPECT_EQ(ev.relative_destination.track(), 0);
    }
}

TEST(Export470Plan, UsesTheFirstEmittedSpannerOfEachType) {
    using namespace mu::engraving;
    write::WriteContext ctx(nullptr);
    const auto first = EID::from_parts(1, 1), next = EID::from_parts(2, 2);
    EXPECT_FALSE(ctx.is_470());
    EXPECT_EQ(ctx.plan_470, nullptr);
    ctx.msc_version = 470;
    EXPECT_TRUE(ctx.is_470());
    EXPECT_EQ(ctx.first_emitted_spanner_link(1u, ElementType::SLUR, first), first);
    EXPECT_EQ(ctx.first_emitted_spanner_link(1u, ElementType::SLUR, next), first);
    EXPECT_EQ(ctx.first_emitted_spanner_link(1u, ElementType::TIE, next), next);
    EXPECT_EQ(ctx.first_emitted_spanner_link(0u, ElementType::SLUR, next), next);
}

TEST(Export470, SelectedExcerptIsStandaloneAndBounded) {
    auto doc = open_path(write470_sibling("excerpts.mscx"));
    ASSERT_TRUE(doc);
    const auto outline = (*doc)->outline();
    ASSERT_TRUE(outline && !outline->excerpts.empty());
    const engrave::ScoreSel selection{outline->excerpts.front().id};
    const auto expected = music::json_at(music::json_at(music::semantic_dump(&master_of(**doc)), "excerpts")[0], "score");
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto def_bytes = (*doc)->export_score({.format = format, .score = selection});
        auto exp_bytes = (*doc)->export_score({.format = format, .score = selection, .native_version = "5.00"});
        ASSERT_TRUE(def_bytes && exp_bytes);
        if (format == engrave::Format::MSCX)
            EXPECT_EQ(*def_bytes, *exp_bytes);
        else
            EXPECT_EQ(zip_entries(*def_bytes), zip_entries(*exp_bytes));
        engrave::ExportOptions opts{.format = format, .score = selection, .native_version = "4.70"};
        auto result = (*doc)->export_score_with_warnings(opts);
        ASSERT_TRUE(result) << result.error().message.c_str();
        EXPECT_TRUE(result->warnings.empty());
        auto reopened = g_engine->open(result->bytes, {.format = format});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto actual = music::semantic_dump(&master_of(**reopened));
        for (const char *key : {"parts", "measures", "events"})
            EXPECT_TRUE(music::json_equal(music::json_at(actual, key), music::json_at(expected, key))) << key;
        EXPECT_TRUE(music::json_at(actual, "excerpts").empty());
        opts.capture.max_bytes = result->bytes.size() - 1;
        expect_code((*doc)->export_score_with_warnings(opts), ErrorCode::RESOURCE_LIMIT, "excerpt 4.70 limit");
    }
    ASSERT_TRUE((*doc)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{selection, "staffDistance", 9.0})}));
    auto styled = export_470(**doc, engrave::Format::MSCX, selection);
    ASSERT_TRUE(styled);
    EXPECT_NE(as_text(styled->bytes).find("<staffDistance>9</staffDistance>"), std::string_view::npos);
}

TEST(Export470, WarningIdentifiersVersionSelectionBudgetsAndViewModes) {
    using namespace engrave::export_warning_code;
    EXPECT_EQ((std::array<std::string_view, 8>{shared_part, stave_sharing_label, page_lock, group_bracket, instrument_group_name,
                                               invalid_tie, unsupported_construct, unsupported_target}),
              (std::array<std::string_view, 8>{"B470_SHARED_PART_DROPPED", "B470_STAVE_SHARING_LABEL_DROPPED", "B470_PAGE_LOCK_DROPPED",
                                               "B470_GROUP_BRACKET_DROPPED", "B470_INSTRUMENT_GROUP_NAME_DROPPED", "B470_INVALID_TIE",
                                               "B470_UNSUPPORTED_FEATURE", "B470_UNSUPPORTED_TARGET"}));

    auto doc = open_path(write470_fixture());
    ASSERT_TRUE(doc);
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto orig = (*doc)->export_score({.format = format});
        auto v500 = (*doc)->export_score_with_warnings({.format = format, .native_version = "5.00"});
        ASSERT_TRUE(orig && v500);
        EXPECT_TRUE(v500->warnings.empty());
        if (format == engrave::Format::MSCX)
            EXPECT_EQ(*orig, v500->bytes);
        else
            EXPECT_EQ(zip_entries(*orig), zip_entries(v500->bytes));
        const auto invalid = (*doc)->export_score_with_warnings({.format = format, .native_version = "4.71"});
        expect_code(invalid, ErrorCode::UNSUPPORTED, "4.71");
        EXPECT_NE(invalid.error().message.find("4.71"), std::string::npos);
    }
    expect_code((*doc)->export_score_with_warnings({.format = engrave::Format::MUSIC_XML, .native_version = "4.70"}),
                ErrorCode::UNSUPPORTED, "non-native 4.70");

    const auto rev = (*doc)->revision();
    const auto xml = export_470(**doc);
    ASSERT_TRUE(xml) << xml.error().message.c_str();
    EXPECT_TRUE(xml->warnings.empty());
    const auto text = as_text(xml->bytes);
    EXPECT_NE(text.find("version=\"4.70\""), std::string_view::npos);
    EXPECT_EQ(text.find("<InstrumentLabel>"), std::string_view::npos);
    EXPECT_NE(text.find("<longName>Piano</longName>"), std::string_view::npos);
    EXPECT_NE(text.find("<shortName>Pno.</shortName>"), std::string_view::npos);
    const auto arch = export_470(**doc, engrave::Format::MSCZ);
    ASSERT_TRUE(arch && g_engine->open(arch->bytes, {.format = engrave::Format::MSCZ}));
    EXPECT_EQ((*doc)->revision(), rev);
    EXPECT_TRUE((*doc)->export_score({.format = engrave::Format::MSCX, .native_version = "4.70"}));
    const auto bounded = (*doc)->export_score_with_warnings(
        {.format = engrave::Format::MSCX, .capture = {.max_bytes = xml->bytes.size() + 1}, .native_version = "4.70"});
    ASSERT_TRUE(bounded);
    EXPECT_EQ(bounded->bytes, xml->bytes);
    expect_code(
        (*doc)->export_score_with_warnings({.format = engrave::Format::MSCX, .capture = {.max_bytes = 1024}, .native_version = "4.70"}),
        ErrorCode::RESOURCE_LIMIT, "max_bytes");
    expect_code((*doc)->export_score_with_warnings(
                    {.format = engrave::Format::MSCZ, .capture = {.cancelled = [] { return true; }}, .native_version = "4.70"}),
                ErrorCode::CANCELLED, "cancel");

    for (const std::string mode : {"line", "system"}) {
        std::string fixture = read_text(write470_fixture());
        fixture.insert(fixture.find("<Score>") + 7, "<layoutMode>" + mode + "</layoutMode>");
        auto d = g_engine->open(as_bytes(fixture));
        ASSERT_TRUE(d);
        const auto out = export_470(**d);
        ASSERT_TRUE(out);
        EXPECT_TRUE(out->warnings.empty());
        EXPECT_NE(as_text(out->bytes).find("<layoutMode>" + mode + "</layoutMode>"), std::string_view::npos);
    }
}

TEST(Export470, InterruptsConversionAndSerializationAndRecovers) {
    using Progress = engrave::testing::Write470Progress;
    auto doc = open_path(write470_fixture());
    ASSERT_TRUE(doc);
    const auto baseline = export_470(**doc);
    ASSERT_TRUE(baseline);
    for (auto stage : {Progress::Stage::CONVERTING, Progress::Stage::SERIALIZING}) {
        Progress observed;
        const auto res = (*doc)->export_score_with_warnings({.format = engrave::Format::MSCX,
                                                             .capture = {.cancelled =
                                                                             [&] {
                                                                                 const auto p = engrave::testing::write470_progress();
                                                                                 if (p.stage == stage && p.units >= 2) {
                                                                                     observed = p;
                                                                                     return true;
                                                                                 }
                                                                                 return false;
                                                                             }},
                                                             .native_version = "4.70"});
        expect_code(res, ErrorCode::CANCELLED, "stage cancel");
        EXPECT_EQ(observed.stage, stage);
        EXPECT_GE(observed.units, 2u);
        EXPECT_EQ(engrave::testing::write470_progress().stage, Progress::Stage::NONE);
    }
    std::uint64_t allowance = 0;
    ASSERT_TRUE((*doc)->export_score_with_warnings({.format = engrave::Format::MSCX,
                                                    .capture = {.cancelled =
                                                                    [&] {
                                                                        const auto p = engrave::testing::write470_progress();
                                                                        if (!allowance && p.stage == Progress::Stage::SERIALIZING &&
                                                                            p.units >= 2)
                                                                            allowance = p.working_bytes;
                                                                        return false;
                                                                    },
                                                                .max_working_bytes = 128 * 1024 * 1024},
                                                    .native_version = "4.70"}));
    ASSERT_GT(allowance, 0u);
    Progress last;
    expect_code((*doc)->export_score_with_warnings({.format = engrave::Format::MSCX,
                                                    .capture = {.cancelled =
                                                                    [&] {
                                                                        last = engrave::testing::write470_progress();
                                                                        return false;
                                                                    },
                                                                .max_working_bytes = allowance},
                                                    .native_version = "4.70"}),
                ErrorCode::RESOURCE_LIMIT, "working bytes limit");
    EXPECT_EQ(last.stage, Progress::Stage::SERIALIZING);
    EXPECT_GE(last.units, 2u);
    const auto recovery = export_470(**doc);
    ASSERT_TRUE(recovery);
    EXPECT_EQ(recovery->bytes, baseline->bytes);
}

TEST(Export470, StyleDowngradeNeutralityAndRefusals) {
    using namespace mu::engraving;
    // Preserved legacy style fields + inactive MASK_TIES stripped.
    {
        auto doc = open_path(write470_fixture());
        ASSERT_TRUE(doc);
        auto &style = master_of(**doc).style();
        style.set(Sid::PAGE_WIDTH, 9.5);
        style.set(Sid::PAGE_ODD_LEFT_MARGIN, 1.125);
        style.set(Sid::SPATIUM, 7.25);
        style.set(Sid::HEADER_FONT_FACE, loia::String("FreeSerif"));
        style.set(Sid::LONG_INSTRUMENT_ALIGN, Align{AlignH::LEFT, AlignV::VCENTER});
        style.set(Sid::SHORT_INSTRUMENT_ALIGN, Align{AlignH::RIGHT, AlignV::BASELINE});
        style.set(Sid::HIDE_EMPTY_STAVES, true);
        style.set(Sid::MIN_SYSTEM_DISTANCE, Spatium(12.25));
        style.set(Sid::MAX_SYSTEM_DISTANCE, Spatium(18.5));
        style.set(Sid::MASK_TIES, true);
        const auto out = export_470(**doc);
        ASSERT_TRUE(out) << out.error().message.c_str();
        EXPECT_TRUE(out->warnings.empty());
        const auto xml = as_text(out->bytes);
        for (const char *f :
             {"<defaultsVersion>470</defaultsVersion>", "<pageWidth>9.5</pageWidth>", "<pageOddLeftMargin>1.125</pageOddLeftMargin>",
              "<headerFontFace>FreeSerif</headerFontFace>", "<longInstrumentAlign>left,center</longInstrumentAlign>",
              "<shortInstrumentAlign>right,baseline</shortInstrumentAlign>", "<hideEmptyStaves>1</hideEmptyStaves>",
              "<minSystemDistance>12.25</minSystemDistance>", "<maxSystemDistance>18.5</maxSystemDistance>"})
            EXPECT_NE(xml.find(f), std::string_view::npos) << f;
        EXPECT_EQ(xml.find("<maskTies>"), std::string_view::npos);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        EXPECT_NEAR(master_of(**re).style().spatium(), 7.25, 0.0001);
    }

    // Inactive staveSharingChangeMinDistance without shared parts is byte-identical.
    {
        auto plain = read_text(write470_fixture());
        auto base = g_engine->open(as_bytes(plain));
        plain.insert(plain.find("</Style>"), "<staveSharingChangeMinDistance>1.25</staveSharingChangeMinDistance>");
        auto styled = g_engine->open(as_bytes(plain));
        ASSERT_TRUE(base && styled);
        const auto a = export_470(**base), b = export_470(**styled);
        ASSERT_TRUE(a && b);
        EXPECT_EQ(b->bytes, a->bytes);
        EXPECT_EQ(as_text(b->bytes).find("staveSharingChangeMinDistance"), std::string_view::npos);
    }

    // Non-neutral MASK_TIES refused on master and on embedded excerpt (naming owner EID).
    {
        auto doc = open_path(write470_sibling("ties.mscx"));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        master.style().set(Sid::MASK_TIES, true);
        expect_470_refused(**doc, "maskTies", "B470_UNSUPPORTED_FEATURE",
                           to_std_string(engrave::to_string(engrave::from_engine(master.eid()))));
        EXPECT_TRUE(master.style().style_b(Sid::MASK_TIES));

        auto ex_doc = open_path(write470_sibling("excerpts.mscx"));
        ASSERT_TRUE(ex_doc);
        auto *ex = master_of(**ex_doc).excerpts().front()->excerpt_score();
        ex->style().set(Sid::MASK_TIES, true);
        expect_470_refused(**ex_doc, "maskTies", "B470_UNSUPPORTED_FEATURE", to_std_string(ex->eid().to_string()));
    }

    // Multiple unmapped styles deduplicate; dashBarWidth is neutral when matching barWidth.
    {
        auto src = read_text(write470_fixture());
        src.insert(src.find("</voice>"), "<BarLine><subtype>dashed</subtype></BarLine>");
        auto doc = g_engine->open(as_bytes(src));
        ASSERT_TRUE(doc);
        master_of(**doc).style().set(Sid::DASH_BAR_DASH, Spatium(1.2));
        master_of(**doc).style().set(Sid::DASH_BAR_GAP, Spatium(1.3));
        const auto res = export_470(**doc);
        ASSERT_FALSE(res);
        ASSERT_EQ(res.error().export_warnings.size(), 1u);
        EXPECT_NE(res.error().message.find("dashBarDash"), std::string::npos);
        EXPECT_NE(res.error().message.find("dashBarGap"), std::string::npos);

        const auto dash_score = [](std::string_view ver, std::string_view style_xml) {
            return to_std_string(loia::format(R"(<museScore version="{}"><Score><eid>A_A</eid><Division>480</Division><Style>{}</Style>
<Part id="1"><eid>P_P</eid><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff><Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><eid>C_C</eid><voice><Chord><eid>D_D</eid><durationType>whole</durationType><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<BarLine><subtype>dashed</subtype><eid>F_F</eid></BarLine></voice></Measure></Staff></Score></museScore>)",
                                              ver, style_xml));
        };
        for (const auto &[ver, sxml] : std::array{std::pair{"4.70", "<barWidth>0.3</barWidth>"},
                                                  std::pair{"5.00", "<barWidth>0.3</barWidth><dashBarWidth>0.3</dashBarWidth>"}}) {
            auto d = g_engine->open(as_bytes(dash_score(ver, sxml)));
            ASSERT_TRUE(d);
            const auto out = export_470(**d);
            ASSERT_TRUE(out) << ver;
            EXPECT_EQ(as_text(out->bytes).find("dashBarWidth"), std::string_view::npos);
            auto re = g_engine->open(out->bytes);
            ASSERT_TRUE(re);
            EXPECT_DOUBLE_EQ(master_of(**re).style().style_s(Sid::BAR_WIDTH).val(), 0.3);
        }
        auto bad = g_engine->open(as_bytes(dash_score("5.00", "<barWidth>0.3</barWidth><dashBarWidth>0.4</dashBarWidth>")));
        ASSERT_TRUE(bad);
        expect_470_refused(**bad, "dashBarWidth");
    }
}

TEST(Export470, FeatureRefusalsAndDormantFieldHandling) {
    using namespace mu::engraving;
    const auto tremolo_xml = [](std::string_view subtype) {
        auto src = five_00_text(write470_sibling("ties.mscx"));
        const std::string tag = subtype[0] == 'r' ? "TremoloSingleChord" : "TremoloTwoChord";
        src.insert(src.find("<Note>"), loia::format("<{}><subtype>{}</subtype>{}</{}>", tag, subtype,
                                                    subtype == "c16" ? "<StemDirection>up</StemDirection>" : "", tag)
                                           .c_str());
        for (auto p = src.find("<Spanner"); p != std::string::npos; p = src.find("<Spanner"))
            src.erase(p, src.find("</Spanner>", p) + 10 - p);
        return src;
    };
    const auto frag_xml = [](bool tremolo) {
        constexpr auto frag = R"(<Fragment direction="1"><y1>2</y1><y2>3</y2></Fragment>)";
        return connector_score(loia::format(
            R"(<Measure><voice>{}<Chord><BeamMode>begin</BeamMode><durationType>eighth</durationType>{}<Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><BeamMode>end</BeamMode><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots></Rest></voice></Measure>)",
            tremolo ? loia::String() : loia::format("<Beam>{}</Beam>", frag),
            tremolo ? loia::format("<TremoloTwoChord><subtype>c16</subtype>{}</TremoloTwoChord>", frag) : loia::String()));
    };
    const auto staff_change_xml = [](std::string_view change, bool force_long) {
        auto src = connector_score(
            loia::format(
                R"({}<Measure><StaffTypeChange><eid>D_D</eid><StaffType group="pitched">{}</StaffType></StaffTypeChange><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)",
                kRestMeasure, change),
            to_std_string(loia::format("{}{}", kRestMeasure, kRestMeasure)));
        if (force_long)
            src = replace_once(std::move(src), "<StaffType group=\"pitched\"/>",
                               "<StaffType group=\"pitched\"><instrumentLabelVisibility>long</instrumentLabelVisibility></StaffType>");
        return src;
    };
    const auto lyric_xml = [](const char *policy, bool grand_auto) {
        auto src = connector_score(loia::format(
            R"(<Measure><voice><Chord><durationType>whole</durationType><Lyrics><eid>D_D</eid><centerBetweenStaves>{}</centerBetweenStaves><text>La</text></Lyrics><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>)",
            policy));
        if (grand_auto) src.insert(src.find("<Part"), "<Style><lyricsAutoCenterOnGrandStaff>1</lyricsAutoCenterOnGrandStaff></Style>");
        return src;
    };
    auto harmony_src = five_00_text(write470_fixture());
    harmony_src.insert(harmony_src.find("<Chord>"),
                       "<Harmony><excludeVerticalAlign>1</excludeVerticalAlign><harmonyInfo><root>14</root></harmonyInfo></Harmony>");
    auto mr_src = read_text(golden_file("layout_elements.mscx"));
    if (const auto ver = mr_src.find("version=\"4.70\""); ver != std::string::npos) mr_src.replace(ver, 14, "version=\"5.00\"");
    mr_src.insert(mr_src.find("<MeasureRepeat>") + 15, "<measureRepeatNumberOffset>1</measureRepeatNumberOffset>");

    struct RefusalCase {
        std::string label, xml, detail, object_id;
        bool single = true;
    };

    for (
        const auto &c : std::vector<RefusalCase>{
            {"tremolo r128", tremolo_xml("r128"), "r128", ""},
            {"tremolo r256", tremolo_xml("r256"), "r256", ""},
            {"tremolo c128", tremolo_xml("c128"), "c128", ""},
            {"tremolo c256", tremolo_xml("c256"), "c256", ""},
            {"tremolo StemDirection", tremolo_xml("c16"), "TremoloTwoChord/StemDirection", ""},
            {"VBox/Image",
             connector_score(loia::format(R"(<VBox><Image><path>missing.png</path><eid>D_D</eid></Image></VBox>{})", kRestMeasure)),
             "VBox/Image", ""},
            {"nonconsecutive Beam/Fragment",
             connector_score(R"(<Measure><voice><Beam><eid>D_D</eid><Fragment no="1"><y1>2</y1><y2>3</y2></Fragment></Beam>
<Chord><BeamMode>begin</BeamMode><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><BeamMode>end</BeamMode><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots></Rest></voice></Measure>)"),
             "nonconsecutive Beam/Fragment", ""},
            {"Beam/Fragment@direction", frag_xml(false), "Beam/Fragment@direction", ""},
            {"TremoloTwoChord/Fragment@direction", frag_xml(true), "TremoloTwoChord/Fragment@direction", ""},
            {"ChordLine/o4 active",
             connector_score(R"(<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<ChordLine><subtype>1</subtype><straight>1</straight><o1 x="0" y="0"/><o2 x="0.5" y="1"/><o3 x="0.25" y="-1"/><o4 x="1" y="0"/></ChordLine></Chord></voice></Measure>)"),
             "ChordLine/o4", ""},
            {"Harmony/excludeVerticalAlign", std::move(harmony_src), "Harmony/excludeVerticalAlign", ""},
            {"MeasureRepeat/measureRepeatNumberOffset", std::move(mr_src), "MeasureRepeat/measureRepeatNumberOffset", ""},
            {"StaffTypeChange visibility", staff_change_xml("<instrumentLabelVisibility>short</instrumentLabelVisibility>", false), "",
             "D_D"},
            {"StaffTypeChange StaffLabel", staff_change_xml("<StaffLabel><longName>Solo</longName></StaffLabel>", false), "", "D_D"},
            {"StaffTypeChange reset AUTO", staff_change_xml("", true), "", "D_D"},
            {"PartialLyricsLine center on",
             connector_score(
                 R"(<Measure><voice><Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>61</pitch><tpc>21</tpc></Note></Chord></voice></Measure>)",
                 kRestMeasure,
                 R"(<PartialLyricsLine><eid>D_D</eid><track>0</track><startTick>0/1</startTick><ticks>1/2</ticks><centerBetweenStaves>on</centerBetweenStaves></PartialLyricsLine>)"),
             "PartialLyricsLine/centerBetweenStaves", ""},
            {"Lyrics center on", lyric_xml("on", false), "Lyrics/centerBetweenStaves", "", false},
            {"Lyrics center auto+grand", lyric_xml("auto", true), "Lyrics/centerBetweenStaves", "", false},
            {"TextLine/textSizeIsSpatiumDependent",
             connector_score(
                 kRestMeasure, kRestMeasure,
                 R"(<TextLine><eid>D_D</eid><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks><beginText>solo</beginText><textSizeIsSpatiumDependent>0</textSizeIsSpatiumDependent></TextLine>)"),
             "TextLine/textSizeIsSpatiumDependent", ""},
        }) {
        SCOPED_TRACE(c.label);
        auto doc = g_engine->open(as_bytes(c.xml));
        ASSERT_TRUE(doc) << doc.error().message.c_str();
        expect_470_refused(**doc, c.detail, "B470_UNSUPPORTED_FEATURE", c.object_id, true, c.single);
    }

    // Dormant/accepted counterparts: ChordLine o4=0 stripped, PartialLyricsLine auto stripped, Lyrics off kept, Pedal spatium=0 kept.
    {
        auto doc = g_engine->open(
            as_bytes(connector_score(R"(<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<ChordLine><subtype>1</subtype><straight>1</straight><o1 x="0" y="0"/><o2 x="0.5" y="1"/><o3 x="0.25" y="-1"/><o4 x="0" y="0"/></ChordLine></Chord></voice></Measure>)")));
        pugi::xml_document xml;
        ASSERT_TRUE(doc && export_470_parsed(**doc, xml));
        const auto line = xml.select_node("//ChordLine").node();
        EXPECT_TRUE(line.child("straight").text().as_bool());
        for (const auto *f : {"o1", "o2", "o3", "o4"}) EXPECT_FALSE(line.child(f));
    }
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><voice><Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord><Chord><durationType>half</durationType><Note><pitch>61</pitch><tpc>21</tpc></Note></Chord></voice></Measure>)",
            kRestMeasure,
            R"(<PartialLyricsLine><eid>D_D</eid><track>0</track><startTick>0/1</startTick><ticks>1/2</ticks><centerBetweenStaves>auto</centerBetweenStaves></PartialLyricsLine>)")));
        pugi::xml_document xml;
        ASSERT_TRUE(doc && export_470_parsed(**doc, xml));
        EXPECT_FALSE(xml.select_node("//PartialLyricsLine").node().child("centerBetweenStaves"));
    }
    {
        auto doc = g_engine->open(as_bytes(lyric_xml("off", false)));
        pugi::xml_document xml;
        ASSERT_TRUE(doc && export_470_parsed(**doc, xml));
        EXPECT_STREQ(xml.select_node("//Lyrics/centerBetweenStaves").node().child_value(), "off");
    }
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            kRestMeasure, kRestMeasure,
            R"(<Pedal><eid>D_D</eid><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks><beginText>Ped.</beginText><textSizeIsSpatiumDependent>0</textSizeIsSpatiumDependent></Pedal>)")));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        EXPECT_EQ(xml.select_node("//Pedal/textSizeIsSpatiumDependent").node().text().as_int(-1), 0);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto *item = master_of(**re).eid_register()->item_from_eid(EID::from_std_string(std::string_view("D_D")));
        ASSERT_TRUE(item && item->is_pedal());
        EXPECT_FALSE(item->get_property(Pid::TEXT_SIZE_SPATIUM_DEPENDENT).to_bool());
        EXPECT_EQ(item->property_flags(Pid::TEXT_SIZE_SPATIUM_DEPENDENT), PropertyFlags::UNSTYLED);
    }

    // Generated automation exports; authored automation point is refused.
    {
        auto doc = open_path(write470_fixture());
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        master.init_automation();
        EXPECT_TRUE(export_470(**doc));
        AutomationPoint pt;
        pt.value.out_value = normalize_tempo(BeatsPerSecond(3.0));
        auto edits = AutomationPointEdits::of(AutomationPointEdit{480, AutomationPointEdit::SetPoint{pt}});
        master.apply_automation_points(tempo_key, edits);
        expect_470_refused(**doc, "authored automation", "B470_UNSUPPORTED_FEATURE", to_std_string(master.eid().to_string()));
    }
}

TEST(Export470, JianpuDowngradeAndRefusalRules) {
    using namespace mu::engraving;
    const auto plain = five_00_text(write470_fixture());

    // Inactive Jianpu styles & inactive KeySig tonic produce byte-identical 4.70 output.
    {
        auto styled_src = read_text(write470_fixture());
        styled_src.insert(
            styled_src.find("</Style>"),
            "<jianpuNumberFontFace>Edwin</jianpuNumberFontFace><jianpuNumberFontSize>12</jianpuNumberFontSize>"
            "<jianpuDiminutionBeamPlacement>0</jianpuDiminutionBeamPlacement><jianpuOctaveDotRadius>0.25</jianpuOctaveDotRadius>");
        const auto with_key = [&](std::string_view tonic) {
            return replace_once(plain, "<TimeSig>",
                                loia::format("<KeySig><eid>M_M</eid><concertKey>-1</concertKey>{}</KeySig><TimeSig>", tonic).c_str());
        };

        struct PairCase {
            std::string base_src, mod_src;
            const char *absent;
        };

        for (const auto &c : std::array{
                 PairCase{read_text(write470_fixture()), styled_src, "jianpu"},
                 PairCase{with_key(""), with_key("<jianpuTonicKey>D</jianpuTonicKey><jianpuTonicMode>dorian</jianpuTonicMode>"),
                          "jianpuTonicMode"},
             }) {
            auto a = g_engine->open(as_bytes(c.base_src)), b = g_engine->open(as_bytes(c.mod_src));
            ASSERT_TRUE(a && b);
            const auto out_a = export_470(**a), out_b = export_470(**b);
            ASSERT_TRUE(out_a && out_b);
            EXPECT_TRUE(out_b->warnings.empty());
            EXPECT_EQ(out_b->bytes, out_a->bytes);
            EXPECT_EQ(as_text(out_b->bytes).find(c.absent), std::string_view::npos);
        }
    }

    // Active Jianpu staves, staff type changes, custom KeySig numbering, and jianpu_number text style refs.
    {
        auto stc = duplicate_first_measure(plain);
        stc.insert(
            stc.find("<Measure>", stc.find("</Measure>")) + 9,
            "<StaffTypeChange><eid>M_M</eid><StaffType group=\"jianpu\"><name>jianpu</name><lines>0</lines></StaffType></StaffTypeChange>");
        const auto staff_text = [](std::string_view s) {
            return to_std_string(loia::format("<StaffText><eid>ST_ST</eid><style>{}</style><text>1=C</text></StaffText>", s));
        };
        const auto excerpts = five_00_text(write470_sibling("excerpts.mscx"));
        const auto excerpt_text = [&](std::string_view s) {
            std::string t = excerpts;
            return t.insert(t.find("<Chord>", t.find("<eid>v_v</eid>")), staff_text(s));
        };
        const auto frets = [](std::string_view s) {
            return to_std_string(loia::format("<fretUseTextStyle>1</fretUseTextStyle><fretTextStyle>{}</fretTextStyle>", s));
        };
        const auto guitar = [](std::string_view init, std::string_view chg) {
            const auto st = chg.empty() ? loia::String() :
                                          loia::format("<StaffTypeChange><eid>J_J</eid><StaffType "
                                                       "group=\"tablature\"><name>tab6StrCommon</name>{}</StaffType></StaffTypeChange>",
                                                       chg);
            return to_std_string(loia::format(R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Part id="1"><Staff><eid>B_B</eid><StaffType group="tablature"><name>tab6StrCommon</name>{}</StaffType></Staff>
<Instrument id="classical-guitar"><instrumentId>strings.guitar.nylon</instrumentId><StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData></Instrument></Part>
<Staff id="1"><Measure><eid>C_C</eid><voice><TimeSig><eid>D_D</eid><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><eid>E_E</eid><durationType>whole</durationType><Note><eid>F_F</eid><pitch>64</pitch><tpc>18</tpc><string>0</string><fret>0</fret></Note></Chord></voice></Measure>
<Measure><eid>G_G</eid>{}<voice><Chord><eid>H_H</eid><durationType>whole</durationType><Note><eid>I_I</eid><pitch>64</pitch><tpc>18</tpc><string>0</string><fret>0</fret></Note></Chord></voice></Measure></Staff></Score></museScore>)",
                                              init, st));
        };

        struct Case {
            std::string label, refused, control, detail;
        };

        for (const auto &c : std::vector<Case>{
                 {"initial staff",
                  replace_once(replace_once(plain, "<StaffType group=\"pitched\">", "<StaffType group=\"jianpu\">"),
                               "<name>stdNormal</name>", "<name>jianpu</name><lines>0</lines>"),
                  "", "Jianpu StaffType"},
                 {"staff type change", std::move(stc), "", "Jianpu StaffType"},
                 {"keysig numbering",
                  replace_once(
                      plain, "<TimeSig>",
                      "<KeySig><eid>M_M</eid><concertKey>2</concertKey><jianpuNumbering>custom</jianpuNumbering><jianpuTonicKey>D</"
                      "jianpuTonicKey><jianpuTonicMode>dorian</jianpuTonicMode></KeySig><TimeSig>"),
                  "", "KeySig Jianpu numbering"},
                 {"master StaffText", replace_once(plain, "<Chord>", staff_text("jianpu_number") + "<Chord>"),
                  replace_once(plain, "<Chord>", staff_text("expression") + "<Chord>"), "StaffText/style jianpu_number"},
                 {"excerpt StaffText", excerpt_text("jianpu_number"), excerpt_text("expression"), "StaffText/style jianpu_number"},
                 {"tab staff", guitar(frets("jianpu_number"), ""), guitar(frets("tab_fret_number"), ""),
                  "StaffType/fretTextStyle jianpu_number"},
                 {"tab change", guitar(frets("tab_fret_number"), frets("jianpu_number")),
                  guitar(frets("tab_fret_number"), frets("tab_fret_number")), "StaffType/fretTextStyle jianpu_number"},
             }) {
            SCOPED_TRACE(c.label);
            auto doc = g_engine->open(as_bytes(c.refused));
            ASSERT_TRUE(doc) << doc.error().message.c_str();
            expect_470_refused(**doc, c.detail);
            if (!c.control.empty()) {
                auto ok = g_engine->open(as_bytes(c.control));
                ASSERT_TRUE(ok && export_470(**ok));
            }
        }
    }

    // Excerpt Jianpu style is ignored without a Jianpu staff and refused (naming excerpt) with one.
    {
        auto doc = open_path(write470_sibling("excerpts.mscx"));
        ASSERT_TRUE(doc);
        const auto before = export_470(**doc);
        auto *ex = master_of(**doc).excerpts().front()->excerpt_score();
        ex->style().set(Sid::JIANPU_NUMBER_FONT_SIZE, 12.0);
        const auto after = export_470(**doc);
        ASSERT_TRUE(before && after);
        EXPECT_EQ(after->bytes, before->bytes);
        ex->staff(0)->set_staff_type(Fraction(0, 1), *StaffType::preset(StaffTypes::JIANPU));
        const auto refused = export_470(**doc);
        ASSERT_FALSE(refused);
        EXPECT_NE(refused.error().message.find("Jianpu StaffType"), std::string::npos);
        EXPECT_NE(refused.error().message.find("style jianpuNumberFontSize"), std::string::npos);
        EXPECT_TRUE(std::ranges::any_of(refused.error().export_warnings,
                                        [&](const auto &w) { return w.object && w.object->id == ex->eid().to_string(); }));
    }
}

TEST(Export470, DroppedConstructWarningsAndPartIdentity) {
    using namespace mu::engraving;
    // Page locks emit stable id..id warnings repeatedly without mutating source locks.
    {
        auto doc = g_engine->open(as_bytes(duplicate_first_measure(read_text(write470_fixture()))));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        auto *m1 = master.first_measure(), *m2 = m1->next_measure();
        const auto id1 = engrave::to_string(engrave::from_engine(m1->eid()));
        const auto id2 = engrave::to_string(engrave::from_engine(m2->eid()));
        RangeLock l1(m1, m1), l2(m2, m2);
        master.add_page_lock(l1);
        master.add_page_lock(l2);
        for (int pass = 0; pass < 2; ++pass) {
            const auto out = export_470(**doc, engrave::Format::MSCZ);
            ASSERT_TRUE(out);
            ASSERT_EQ(out->warnings.size(), 2u);
            EXPECT_EQ(out->warnings[0].code, "B470_PAGE_LOCK_DROPPED");
            EXPECT_EQ(out->warnings[0].object->id, id1 + ".." + id1);
            EXPECT_EQ(out->warnings[1].object->id, id2 + ".." + id2);
            EXPECT_EQ(master.page_locks()->all_locks().size(), 2u);
        }
        master.remove_page_lock(l1);
        master.remove_page_lock(l2);
    }

    // StaveSharingLabel survives 5.00 roundtrip and drops with warnings in 4.70.
    {
        auto doc = open_path(write470_sibling("stave_labels.source.mscx"));
        ASSERT_TRUE(doc);
        auto saved = (*doc)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        for (const auto *v : {"<StaveSharingLabel>", "<eid>H_H</eid>", "<eid>I_I</eid>", "Players 1", "Players 2"})
            EXPECT_NE(as_text(*saved).find(v), std::string_view::npos) << v;
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        const auto downgraded = export_470(**reopened);
        ASSERT_TRUE(downgraded);
        ASSERT_EQ(downgraded->warnings.size(), 2u);
        EXPECT_EQ(as_text(downgraded->bytes).find("StaveSharingLabel"), std::string_view::npos);
        EXPECT_EQ(downgraded->warnings[0].code, "B470_STAVE_SHARING_LABEL_DROPPED");
        EXPECT_EQ(downgraded->warnings[0].object->id, "H_H");
        EXPECT_EQ(downgraded->warnings[1].object->id, "I_I");
    }

    // Shared parts drop maps/indicators/part EIDs while keeping numeric Part ids.
    {
        auto src = read_text(write470_sibling("shared_parts.source.mscx"));
        src.insert(
            src.find("</SharedPart>"),
            R"(<StaveSharingState tick="0/1"><trackMap origin="4" shared="0"/></StaveSharingState><StaveSharingState tick="1/2"><isReset>1</isReset></StaveSharingState>)");
        src.insert(src.find("<voice>") + 7, "<StaveSharingChange/>");
        src.insert(src.find("</Style>"), "<staveSharingChangeMinDistance>1.25</staveSharingChangeMinDistance>");
        auto doc = g_engine->open(as_bytes(src));
        ASSERT_TRUE(doc);
        const auto out = export_470(**doc);
        ASSERT_TRUE(out);
        ASSERT_EQ(out->warnings.size(), 2u);
        for (const auto &w : out->warnings) EXPECT_EQ(w.code, "B470_SHARED_PART_DROPPED");
        const auto text = as_text(out->bytes);
        for (const auto *tag : {"StaveSharingState", "trackMap", "isReset", "StaveSharingChange", "staveSharingChangeMinDistance"})
            EXPECT_EQ(text.find(tag), std::string_view::npos) << tag;
        for (const auto *id : {"1", "2", "3", "4"}) EXPECT_NE(text.find(std::string("<Part id=\"") + id + "\">"), std::string_view::npos);
        for (const auto *eid : {"P_P", "Q_Q", "R_R", "S_S"})
            EXPECT_EQ(text.find(std::string("<eid>") + eid + "</eid>"), std::string_view::npos);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        EXPECT_EQ(master_of(**re).parts().size(), 4u);
    }

    // Instrument group names: four_flutes, InstrumentChange attribution, hidden separator cases.
    {
        auto flutes = open_path(write470_sibling("four_flutes.mscx"));
        ASSERT_TRUE(flutes);
        const auto out = export_470(**flutes);
        ASSERT_TRUE(out);
        ASSERT_EQ(out->warnings.size(), 4u);
        for (const auto &w : out->warnings) EXPECT_EQ(w.code, "B470_INSTRUMENT_GROUP_NAME_DROPPED");
        EXPECT_FALSE((*flutes)->export_score({.format = engrave::Format::MSCX, .native_version = "4.70"}));
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        EXPECT_FALSE(master_of(**re).style().style_b(Sid::WINDS_NAME_BY_GROUP));

        const auto group_score = [](std::string_view parts, std::string_view staves) {
            return to_std_string(loia::format(
                R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division><Style><windsNameByGroup>1</windsNameByGroup></Style>{}{}</Score></museScore>)",
                parts, staves));
        };
        const auto flute_part = [](int id, const char *eid, const char *s_eid) {
            return to_std_string(loia::format(
                R"(<Part id="{}"><eid>{}</eid><Staff><eid>{}</eid><StaffType group="pitched"/></Staff><Instrument id="flute"><instrumentId>wind.flutes.flute</instrumentId><trackName>Flute</trackName></Instrument></Part>)",
                id, eid, s_eid));
        };
        const std::string change_parts =
            R"(<Part id="1"><eid>P_P</eid><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff><Instrument id="oboe"><instrumentId>wind.reed.oboe</instrumentId><trackName>Oboe</trackName></Instrument></Part>)" +
            flute_part(2, "Q_Q", "C_C");
        const auto change_staves = [](std::string_view label_xml) {
            return to_std_string(loia::format(
                R"(<Staff id="1"><Measure><voice><Rest><durationType>half</durationType></Rest><InstrumentChange><eid>D_D</eid><text>To flute</text><Instrument id="flute"><instrumentId>wind.flutes.flute</instrumentId>{}<trackName>Flute</trackName></Instrument></InstrumentChange><Rest><durationType>half</durationType></Rest></voice></Measure></Staff><Staff id="2">{}</Staff>)",
                label_xml, kRestMeasure));
        };
        const auto three_staves = to_std_string(loia::format(
            "<Staff id=\"1\">{}</Staff><Staff id=\"2\">{}</Staff><Staff id=\"3\">{}</Staff>", kRestMeasure, kRestMeasure, kRestMeasure));

        struct GroupCase {
            std::string label, xml;
            std::vector<std::string> ids;
        };

        for (
            const auto &c : std::vector<GroupCase>{
                {"InstrumentChange default", group_score(change_parts, change_staves("")), {"P_P", "Q_Q"}},
                {"InstrumentChange custom",
                 group_score(change_parts,
                             change_staves("<InstrumentLabel><useCustomGroupName>1</useCustomGroupName><customNameLongGroup>Winds</"
                                           "customNameLongGroup></InstrumentLabel>")),
                 {"P_P", "Q_Q"}},
                {"hidden different instrument",
                 group_score(
                     flute_part(1, "P_P", "B_B") +
                         R"(<Part id="2"><eid>Q_Q</eid><Staff><eid>C_C</eid><StaffType group="pitched"/></Staff><show>0</show><Instrument id="oboe"><instrumentId>wind.reed.oboe</instrumentId></Instrument></Part>)" +
                         flute_part(3, "R_R", "D_D"),
                     three_staves),
                 {}},
                {"hidden custom group name",
                 group_score(
                     flute_part(1, "P_P", "B_B") +
                         R"(<Part id="2"><eid>Q_Q</eid><Staff><eid>C_C</eid><StaffType group="pitched"/></Staff><show>0</show><Instrument id="flute"><instrumentId>wind.flutes.flute</instrumentId><InstrumentLabel><useCustomGroupName>1</useCustomGroupName><customNameShortGroup>Solo</customNameShortGroup></InstrumentLabel></Instrument></Part>)" +
                         flute_part(3, "R_R", "D_D"),
                     three_staves),
                 {"Q_Q"}},
            }) {
            SCOPED_TRACE(c.label);
            auto doc = g_engine->open(as_bytes(c.xml));
            ASSERT_TRUE(doc);
            const auto res = export_470(**doc);
            ASSERT_TRUE(res) << res.error().message.c_str();
            ASSERT_EQ(res->warnings.size(), c.ids.size());
            for (std::size_t i = 0; i < c.ids.size(); ++i) {
                EXPECT_EQ(res->warnings[i].code, "B470_INSTRUMENT_GROUP_NAME_DROPPED");
                ASSERT_TRUE(res->warnings[i].object);
                EXPECT_EQ(res->warnings[i].object->kind, "part");
                EXPECT_EQ(res->warnings[i].object->id, c.ids[i].c_str());
            }
        }
    }
}

TEST(Export470, TiesWarningIdentitiesAndAccidentals) {
    using namespace mu::engraving;
    // Malformed warning identities fail with INVALID_ARGUMENT and never publish bytes.
    {
        auto doc = open_path(write470_fixture());
        ASSERT_TRUE(doc);
        const std::array<loia::Optional<engrave::ExportWarningObject>, 12> bad_ids{
            loia::nullopt,
            engrave::ExportWarningObject{"", "H_H"},
            engrave::ExportWarningObject{"tie", ""},
            engrave::ExportWarningObject{"tie", engrave::to_string(engrave::ElementId{UINT64_MAX, UINT64_MAX})},
            engrave::ExportWarningObject{"page_lock", "A.."},
            engrave::ExportWarningObject{"group_bracket", "B:"},
            engrave::ExportWarningObject{"group_bracket", ":1"},
            engrave::ExportWarningObject{"tie", "not-an-identity"},
            engrave::ExportWarningObject{"tie", "locator:score:0/measure:0/tick:0/track:0/tieFor"},
            engrave::ExportWarningObject{"tie", "locator:garbage"},
            engrave::ExportWarningObject{"tie", "locator:score:0/measure:0/tick:0/track:0/note:/tieFor"},
            engrave::ExportWarningObject{"tie", "locator:score:0/measure:0/tick:0/track:0/note:0/tieFor/extra"},
        };
        for (const auto &obj : bad_ids) {
            engrave::ExportWarning warning =
                obj ? engrave::ExportWarning{"B470_UNSUPPORTED_FEATURE", "test invalid identity", *obj} :
                      engrave::ExportWarning{"B470_UNSUPPORTED_FEATURE", "test invalid identity", loia::Optional<engrave::ElementId>{}};
            engrave::write470::set_warning_identity_test_fault(warning);
            const auto plan = write::build_write470_plan(master_of(**doc));
            ASSERT_TRUE(plan.refusal);
            EXPECT_EQ(plan.refusal->code, ErrorCode::INVALID_ARGUMENT);
            engrave::write470::set_warning_identity_test_fault(std::move(warning));
            const auto res = export_470(**doc);
            expect_code(res, ErrorCode::INVALID_ARGUMENT, "malformed warning id");
            EXPECT_TRUE(res.error().export_warnings.empty());
        }
        EXPECT_TRUE(export_470(**doc));
    }

    // Valid connections succeed; mismatched & hidden ties are refused.
    for (const auto *name : {"ties", "ties_paired_edit", "spanners", "brackets"}) {
        auto doc = open_path(write470_sibling(loia::format("{}.mscx", name)));
        ASSERT_TRUE(doc);
        const auto res = export_470(**doc);
        ASSERT_TRUE(res) << name << ": " << res.error().message.c_str();
        EXPECT_TRUE(res->warnings.empty());
    }
    for (const auto *name : {"ties_mismatched.mscx", "ties_hidden.mscx"}) {
        auto doc = open_path(write470_sibling(name));
        ASSERT_TRUE(doc);
        expect_470_refused(**doc, "", "B470_INVALID_TIE", "H_H", true);
    }

    // Missing tie EID falls back to start note, then deterministic locator when all EIDs are stripped.
    {
        auto doc = g_engine->open(as_bytes(replace_once(read_text(write470_sibling("ties_mismatched.mscx")), "<eid>H_H</eid>", "")));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        const auto resolved = engrave::resolve(master, *engrave::element_id_from_string("G_G"));
        ASSERT_TRUE(resolved);
        master.eid_register()->remove_item(to_note(resolved->object)->tie_for());
        const auto res = export_470(**doc);
        ASSERT_FALSE(res);
        EXPECT_EQ(res.error().export_warnings[0].object, (engrave::ExportWarningObject{"note", "G_G"}));
        for (auto *obj : engrave::document_objects(master))
            if (obj->eid().is_valid()) master.eid_register()->remove_item(obj);
        const auto first = export_470(**doc), second = export_470(**doc);
        ASSERT_FALSE(first);
        ASSERT_FALSE(second);
        EXPECT_EQ(first.error().export_warnings[0].object, second.error().export_warnings[0].object);
        EXPECT_EQ(first.error().export_warnings[0].object->id, "locator:score:0/measure:0/tick:0/track:0/note:0/tieFor");
    }

    // Hidden excerpt & master staves are both checked; standalone excerpt ignores master mismatches.
    {
        auto doc = open_path(write470_sibling("excerpts.mscx"));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        std::vector<Tie *> ties;
        for (auto *obj : engrave::document_objects(master)) {
            if (obj->is_note()) {
                if (auto *tie = to_note(obj)->tie_for(); tie && tie->end_note()) {
                    ties.push_back(tie);
                    if (tie->start_note()->score() == &master) tie->end_note()->set_pitch(tie->start_note()->pitch() + 2);
                }
            }
        }
        ASSERT_EQ(ties.size(), 4u);
        const auto outline = (*doc)->outline();
        ASSERT_TRUE(outline && !outline->excerpts.empty());
        ASSERT_TRUE(export_470(**doc, engrave::Format::MSCX, engrave::ScoreSel{outline->excerpts.front().id}));
        for (auto *tie : ties) {
            tie->end_note()->set_pitch(tie->start_note()->pitch() + 2);
            tie->start_note()->staff()->set_visible(false);
        }
        const auto res = export_470(**doc);
        ASSERT_FALSE(res);
        ASSERT_EQ(res.error().export_warnings.size(), ties.size());
        for (const auto &w : res.error().export_warnings) EXPECT_EQ(w.code, "B470_INVALID_TIE");
    }

    // One-ended pitch edit refused; paired sharp edit & user/courtesy accidentals roundtrip.
    {
        auto doc = open_path(write470_sibling("ties.mscx"));
        ASSERT_TRUE(doc);
        const auto first = *engrave::element_id_from_string("G_G"), last = *engrave::element_id_from_string("J_J");
        ASSERT_TRUE((*doc)->edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{first, 62, 16})}));
        expect_470_refused(**doc, "", "B470_INVALID_TIE");
        ASSERT_TRUE((*doc)->edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{first, 73, 21}, engrave::SetPitch{last, 73, 21})}));
        const auto out = export_470(**doc);
        ASSERT_TRUE(out);
        EXPECT_NE(as_text(out->bytes).find("<subtype>accidentalSharp</subtype>"), std::string_view::npos);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        auto *reg = master_of(**re).eid_register();
        auto *s = to_note(reg->item_from_eid(engrave::to_engine(first))), *e = to_note(reg->item_from_eid(engrave::to_engine(last)));
        ASSERT_TRUE(s && e && s->accidental() && e->tie_back());
        EXPECT_EQ(s->accidental()->accidental_type(), AccidentalType::SHARP);
        EXPECT_EQ(e->tie_back()->start_note(), s);

        auto acc_src = read_text(write470_sibling("ties.mscx"));
        for (const auto &[id, acc] :
             std::array{std::pair{"G_G", "<Accidental><role>1</role><subtype>sharp</subtype></Accidental>"},
                        std::pair{"J_J", "<Accidental><role>1</role><subtype>sharp</subtype><bracket>1</bracket></Accidental>"}}) {
            const auto p = acc_src.find("<pitch>60</pitch>", acc_src.find(loia::format("<eid>{}</eid>", id).c_str()));
            acc_src.replace(p, 17, std::string(acc) + "<pitch>61</pitch>");
            acc_src.replace(acc_src.find("<tpc>14</tpc>", p), 13, "<tpc>21</tpc>");
        }
        auto acc_doc = g_engine->open(as_bytes(acc_src));
        ASSERT_TRUE(acc_doc);
        const auto acc_out = export_470(**acc_doc);
        ASSERT_TRUE(acc_out);
        auto acc_re = g_engine->open(acc_out->bytes);
        ASSERT_TRUE(acc_re);
        auto *r2 = master_of(**acc_re).eid_register();
        const auto *s2 = to_note(r2->item_from_eid(EID::from_std_string(std::string_view("G_G"))));
        const auto *e2 = to_note(r2->item_from_eid(EID::from_std_string(std::string_view("J_J"))));
        ASSERT_TRUE(s2 && e2 && s2->accidental() && e2->accidental());
        EXPECT_EQ(s2->accidental()->role(), AccidentalRole::USER);
        EXPECT_EQ(static_cast<int>(s2->accidental()->bracket()), 0);
        EXPECT_EQ(static_cast<int>(e2->accidental()->bracket()), 1);
    }

    // Mismatched note connector endpoints are rejected.
    for (const auto *mutation : {"missing start", "foreign end", "wrong receiver"}) {
        SCOPED_TRACE(mutation);
        auto doc = open_path(write470_sibling("staff_type_change_tie.mscx"));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        const auto note = [&](std::string_view id) { return to_note(master.eid_register()->item_from_eid(EID::from_std_string(id))); };
        auto *start = note("C_C"), *end = note("E_E"), *other = note("F_F");
        ASSERT_TRUE(start && end && other);
        auto *tie = start->tie_for_non_partial();
        const int orig_pitch = other->pitch();
        if (std::string_view(mutation) == "missing start")
            tie->set_start_element(nullptr);
        else if (std::string_view(mutation) == "foreign end") {
            other->set_pitch(start->pitch());
            tie->set_end_element(other);
        } else {
            end->set_tie_back(nullptr);
            other->set_tie_back(tie);
        }
        expect_470_refused(**doc, "Tie endpoint mapping", "B470_UNSUPPORTED_FEATURE", {}, true);
        other->set_pitch(orig_pitch);
        tie->set_start_element(start);
        tie->set_end_element(end);
        other->set_tie_back(nullptr);
        end->set_tie_back(tie);
    }
}

TEST(Export470, ParenthesisGroupsOrdinalsAndAliasCycles) {
    using namespace mu::engraving;
    const auto eid = [](loia::StrView id) { return EID::from_std_string(id); };

    // Duplicate ghost-note groups merge & rebase both linked parenthesis EIDs.
    {
        auto doc = open_path(golden_file("ghost_note.mscx"));
        ASSERT_TRUE(doc);
        const auto plan = write::build_write470_plan(master_of(**doc));
        ASSERT_FALSE(plan.refusal);
        const auto &aliases = plan.scores.at(&master_of(**doc)).parenthesis_aliases;
        EXPECT_EQ(aliases.at(eid("H8nahz86XqJ_Ys2trOYZj5I")), eid("xuRxhYhEgwC_JMh0LQIeg2P"));
        EXPECT_EQ(aliases.at(eid("iEjnNoEEXWC_5VNFDO4DGYE")), eid("elgMPb24DwF_uHOs8mN13FO"));
        pugi::xml_document xml;
        ASSERT_TRUE(export_470_parsed(**doc, xml));
        const auto groups = xml.select_nodes("//NoteParenGroup");
        ASSERT_EQ(groups.size(), 2u);
        const auto left = groups[0].node().child("Parenthesis"), right = left.next_sibling("Parenthesis");
        EXPECT_STREQ(left.child_value("eid"), "xuRxhYhEgwC_JMh0LQIeg2P");
        EXPECT_STREQ(right.child_value("eid"), "elgMPb24DwF_uHOs8mN13FO");
        const auto linked = groups[1].node().child("Parenthesis");
        EXPECT_STREQ(linked.child_value("linkedTo"), left.child_value("eid"));
        EXPECT_STREQ(linked.next_sibling("Parenthesis").child_value("linkedTo"), right.child_value("eid"));
    }

    // Overlapping NoteParenGroups sharing a note are refused.
    {
        auto doc = g_engine->open(as_bytes(connector_score(R"(<Measure><voice><Chord><durationType>whole</durationType>
<Note><eid>D_D</eid><pitch>60</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>64</pitch><tpc>18</tpc></Note>
<NoteParenGroup><Notes><NoteEID>D_D</NoteEID></Notes></NoteParenGroup>
<NoteParenGroup><Notes><NoteEID>E_E</NoteEID><NoteEID>D_D</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)")));
        ASSERT_TRUE(doc);
        expect_470_refused(**doc, "overlapping NoteParenGroups");
    }

    // Legacy unison (pitched), percussion, and StaffTypeChange note ordering.
    constexpr std::string_view kTwoDrums =
        R"(<Drum pitch="36"><head>normal</head><line>7</line></Drum><Drum pitch="42"><head>cross</head><line>-1</line></Drum>)";
    for (const bool drums : {false, true}) {
        const std::string body =
            "<Measure><voice><Chord><durationType>whole</durationType>" +
            std::string(
                drums ?
                    "<Note><eid>D_D</eid><pitch>36</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>42</pitch><tpc>20</tpc></Note>" :
                    "<Note><eid>D_D</eid><pitch>60</pitch><tpc>14</tpc></Note><Note><eid>F_F</eid><pitch>60</pitch><tpc>14</tpc></"
                    "Note><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note>") +
            "<NoteParenGroup><Notes><NoteEID>E_E</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>";
        auto doc = g_engine->open(as_bytes(drums ? percussion_score(body, kTwoDrums) : connector_score(body)));
        pugi::xml_document xml;
        ASSERT_TRUE(doc && export_470_parsed(**doc, xml));
        EXPECT_EQ(xml.select_node("//NoteParenGroup/Notes/NoteIdx").node().text().as_int(-1), drums ? 1 : 2);
    }

    // Percussion unisons with incoming partial ties (unambiguous -> NoteIdx 0; ambiguous -> refused).
    for (const bool ambiguous : {false, true}) {
        auto doc = g_engine->open(as_bytes(percussion_score(
            R"(<Measure><voice><Chord><durationType>whole</durationType><Note><eid>D_D</eid><pitch>36</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>36</pitch><tpc>14</tpc></Note><NoteParenGroup><Notes><NoteEID>E_E</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)",
            R"(<Drum pitch="36"><head>normal</head><line>7</line></Drum>)")));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        const std::vector<std::string_view> ids =
            ambiguous ? std::vector<std::string_view>{"D_D", "E_E"} : std::vector<std::string_view>{"E_E"};
        for (const std::string_view id : ids) {
            auto *note = to_note(master.eid_register()->item_from_eid(eid(id)));
            ASSERT_TRUE(note);
            auto *pt = Factory::create_partial_tie(note);
            pt->set_partial_spanner_direction(PartialSpannerDirection::INCOMING);
            pt->set_end_note(note);
            note->add(pt);
            std::ignore = pt->assign_new_eid();
        }
        if (ambiguous) {
            expect_470_refused(**doc, "percussion unisons with ambiguous incoming ties");
        } else {
            pugi::xml_document xml;
            ASSERT_TRUE(export_470_parsed(**doc, xml));
            ASSERT_TRUE(xml.select_node("//Note[eid='E_E']/PartialTie[partialSpannerDirection='incoming']"));
            EXPECT_EQ(xml.select_node("//NoteParenGroup/Notes/NoteIdx").node().text().as_int(-1), 0);
        }
    }

    // Percussion full tie endpoints (incoming vs outgoing).
    for (const bool incoming : {false, true}) {
        auto doc = open_path(write470_sibling(incoming ? "percussion_paren_incoming_tie.mscx" : "percussion_paren_outgoing_tie.mscx"));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        EXPECT_EQ(xml.select_node("//NoteParenGroup/Notes/NoteIdx").node().text().as_int(-1), incoming ? 0 : 1);
        EXPECT_EQ(xml.select_node("//Note[eid='D_D']/Spanner[@type='Tie']/next/location/notes").node().text().as_int(), incoming ? 1 : -1);
        EXPECT_EQ(xml.select_node("//Note[eid='F_F']/Spanner[@type='Tie']/prev/location/notes").node().text().as_int(), incoming ? -1 : 1);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *s = to_note(reg->item_from_eid(eid("D_D"))), *o = to_note(reg->item_from_eid(eid("E_E"))),
                   *e = to_note(reg->item_from_eid(eid("F_F")));
        ASSERT_TRUE(s && o && e && s->tie_for());
        EXPECT_EQ(s->tie_for()->end_note(), e);
        EXPECT_EQ(s->parenthesis_info() != nullptr, !incoming);
        EXPECT_EQ(o->parenthesis_info() != nullptr, incoming);
    }

    // Initial staff type across StaffTypeChange governs parenthesis ordinals.
    for (const bool starts_percussion : {false, true}) {
        auto doc = g_engine->open(as_bytes(percussion_score(
            loia::format(
                R"({}<Measure><StaffTypeChange><StaffType group="{}"/></StaffTypeChange><voice><Chord><durationType>whole</durationType><Note><eid>D_D</eid><pitch>36</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>42</pitch><tpc>20</tpc></Note><NoteParenGroup><Notes><NoteEID>E_E</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)",
                kRestMeasure, starts_percussion ? "pitched" : "percussion"),
            R"(<Drum pitch="36"><name>Bass Drum</name><head>normal</head><line>-1</line></Drum><Drum pitch="42"><name>Hi-Hat</name><head>cross</head><line>7</line></Drum>)",
            starts_percussion)));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        EXPECT_EQ(xml.select_node("//NoteParenGroup/Notes/NoteIdx").node().text().as_int(-1), starts_percussion ? 0 : 1);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *plain = to_note(reg->item_from_eid(eid("D_D")));
        const auto *paren = to_note(reg->item_from_eid(eid("E_E")));
        ASSERT_TRUE(plain && paren);
        EXPECT_FALSE(plain->parenthesis_info());
        EXPECT_TRUE(paren->parenthesis_info());
    }

    // Parenthesis alias cycle does not hang, and acyclic chain resolves transitively.
    for (const bool cycle : {true, false}) {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><eid>D_D</eid><voice><Chord><eid>E_E</eid><durationType>whole</durationType><Note><eid>F_F</eid><parentheses>both</parentheses><pitch>60</pitch><tpc>14</tpc></Note>
<NoteParenGroup><Parenthesis><eid>P_A</eid></Parenthesis><Parenthesis><horizontalDirection>right</horizontalDirection><eid>Q_A</eid></Parenthesis><Notes><NoteEID>F_F</NoteEID></Notes></NoteParenGroup>
<NoteParenGroup><Parenthesis><eid>P_B</eid></Parenthesis><Parenthesis><horizontalDirection>right</horizontalDirection><eid>Q_B</eid></Parenthesis><Notes><NoteEID>F_F</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)",
            loia::format(
                R"(<Measure><voice><Chord><eid>G_G</eid><linkedTo>E_E</linkedTo><durationType>whole</durationType><Note><eid>H_H</eid><linkedTo>F_F</linkedTo><parentheses>both</parentheses><pitch>60</pitch><tpc>14</tpc></Note>
<NoteParenGroup><Parenthesis><eid>P_B</eid></Parenthesis><Parenthesis><horizontalDirection>right</horizontalDirection><eid>R_A</eid></Parenthesis><Notes><NoteEID>H_H</NoteEID></Notes></NoteParenGroup>
<NoteParenGroup><Parenthesis><eid>{}</eid></Parenthesis><Parenthesis><horizontalDirection>right</horizontalDirection><eid>R_B</eid></Parenthesis><Notes><NoteEID>H_H</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)",
                cycle ? "P_A" : "P_C"))));
        ASSERT_TRUE(doc);
        const auto plan = write::build_write470_plan(master_of(**doc));
        ASSERT_FALSE(plan.refusal);
        const auto &aliases = plan.scores.at(&master_of(**doc)).parenthesis_aliases;
        EXPECT_EQ(aliases.at(eid("P_B")), eid("P_A"));
        if (cycle)
            EXPECT_EQ(aliases.find(eid("P_A")), aliases.end());
        else
            EXPECT_EQ(aliases.at(eid("P_C")), eid("P_A"));
        pugi::xml_document xml;
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        if (cycle) {
            const auto groups = xml.select_nodes("//NoteParenGroup");
            ASSERT_EQ(groups.size(), 2u);
            EXPECT_STREQ(groups[0].node().child("Parenthesis").child_value("eid"), "P_A");
            EXPECT_STREQ(groups[1].node().child("Parenthesis").child_value("linkedTo"), "P_A");
        }
        ASSERT_TRUE(g_engine->open(out->bytes));
    }
}

TEST(Export470, CustomChordListAndArchiveSidecar) {
    using namespace mu::engraving;
    const auto read_sidecar = [](const engrave::ExportOutput &archive) {
        auto bytes = archive.bytes;
        auto buf = muse::io::Buffer::opened(muse::io::IODevice::READ_ONLY, &bytes);
        return muse::ZipReader(&buf).file_data("chordlist.xml");
    };

    // 5.00 sidecar + 4.70 inline MSCX and MSCZ sidecar roundtrip + preset collision.
    {
        auto doc = open_path(write470_sibling("custom_chordlist.mscx"));
        ASSERT_TRUE(doc);
        const auto cur = (*doc)->export_score_with_warnings({.format = engrave::Format::MSCZ, .native_version = "5.00"});
        ASSERT_TRUE(cur);
        pugi::xml_document cur_xml;
        const auto cur_sidecar = read_sidecar(*cur);
        ASSERT_TRUE(cur_xml.load_buffer(cur_sidecar.data(), cur_sidecar.size()));
        EXPECT_STREQ(cur_xml.child("museScore").attribute("version").value(), "5.00");
        EXPECT_STREQ(cur_xml.select_node("/museScore/token[name='engraveAccidental']").node().attribute("class").value(), "accidental");

        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            const auto out = export_470(**doc, format);
            ASSERT_TRUE(out);
            EXPECT_TRUE(out->warnings.empty());
            pugi::xml_document xml;
            pugi::xml_node root;
            if (format == engrave::Format::MSCX) {
                ASSERT_TRUE(parse_export(xml, *out));
                root = xml.child("museScore").child("Score").child("Style").child("ChordList");
            } else {
                const auto sc = read_sidecar(*out);
                ASSERT_TRUE(xml.load_buffer(sc.data(), sc.size()));
                root = xml.child("museScore");
                EXPECT_STREQ(root.attribute("version").value(), "4.70");
            }
            ASSERT_TRUE(root);
            EXPECT_STREQ(root.child("renderRoot").child_value(), ":n :a");
            EXPECT_STREQ(root.select_node("font/sym[@name='diamond']").node().attribute("value").value(), "◇");
            EXPECT_STREQ(root.select_node("font[sym/@name='engraveAccidentalGlyph']").node().attribute("family").value(),
                         format == engrave::Format::MSCX ? "ScoreText" : "Leland Text");
            EXPECT_STREQ(root.select_node("chord[@id='801']/name").node().child_value(), "altDiamond");
            auto re = g_engine->open(out->bytes, {.format = format});
            ASSERT_TRUE(re);
            const auto &list = *master_of(**re).chord_list();
            EXPECT_TRUE(list.custom_chord_list());
            EXPECT_DOUBLE_EQ(list.nominal_adjust(), 0.125);
            EXPECT_EQ(list.symbol("diamond").value, "◇");
            EXPECT_EQ(list.fonts[static_cast<std::size_t>(list.symbol("engraveAccidentalGlyph").font_idx)].family, "Leland Text");
            ASSERT_TRUE(list.description(801));
            EXPECT_EQ(list.description(801)->names.front(), "altDiamond");
        }

        // Stock preset omissions refused inline MSCX, allowed in MSCZ sidecar.
        const auto base = export_470(**doc, engrave::Format::MSCZ);
        ASSERT_TRUE(base);
        const auto orig_sidecar = read_sidecar(*base);
        for (const auto *xpath : {"/museScore/font/sym[@name='triangle']", "/museScore/token[@class='accidental'][name='#']",
                                  "/museScore/font[@class='type']"}) {
            SCOPED_TRACE(xpath);
            pugi::xml_document xml;
            ASSERT_TRUE(xml.load_buffer(orig_sidecar.data(), orig_sidecar.size()));
            const auto node = xml.select_node(xpath).node();
            ASSERT_TRUE(node.parent().remove_child(node));
            auto bytes = as_bytes(save_xml(xml));
            auto buf = muse::io::Buffer::opened(muse::io::IODevice::READ_ONLY, &bytes);
            auto &list = *master_of(**doc).chord_list();
            list.unload();
            ASSERT_TRUE(list.read(&buf));
            expect_470_refused(**doc, "inline custom chord list");
            const auto arch = export_470(**doc, engrave::Format::MSCZ);
            ASSERT_TRUE(arch);
            const auto sc = read_sidecar(*arch);
            ASSERT_TRUE(xml.load_buffer(sc.data(), sc.size()));
            EXPECT_FALSE(xml.select_node(xpath));
            ASSERT_TRUE(g_engine->open(arch->bytes, {.format = engrave::Format::MSCZ}));
        }
    }

    // Preset collision (inline refused / MSCZ ok), unserializable action, and fonts-without-descriptions.
    {
        auto doc = open_path(write470_sibling("custom_chordlist.mscx"));
        ASSERT_TRUE(doc);
        auto &list = *master_of(**doc).chord_list();
        const auto tok = std::ranges::find_if(list.chord_token_list, [](const auto &e) {
            return e.token_class == ChordTokenClass::ACCIDENTAL && muse::contains(e.names, loia::String("#"));
        });
        ASSERT_NE(tok, list.chord_token_list.end());
        tok->render_list = loia::Vec<RenderAction>::of(RenderAction::set("diamond"));
        expect_470_refused(**doc, "conflicting with the 4.7.6 preset");
        const auto arch = export_470(**doc, engrave::Format::MSCZ);
        ASSERT_TRUE(arch);
        auto re = g_engine->open(arch->bytes, {.format = engrave::Format::MSCZ});
        ASSERT_TRUE(re);
        EXPECT_EQ(master_of(**re).chord_list()->token("#", ChordTokenClass::ACCIDENTAL).render_list.front().as<RenderActionSet>().text(),
                  "diamond");

        auto doc2 = open_path(write470_sibling("custom_chordlist.mscx"));
        ASSERT_TRUE(doc2);
        master_of(**doc2).chord_list()->at(801)->render_list.push_back(RenderAction::move_text_width("diamond"));
        expect_470_refused(**doc2, "custom chord list");

        pugi::xml_document xml;
        ASSERT_TRUE(xml.load_string(read_text(write470_sibling("custom_chordlist.mscx")).c_str()));
        const auto score = xml.child("museScore").child("Score");
        auto chords = score.child("Style").child("ChordList");
        chords.remove_children();
        constexpr std::string_view font = R"(<font family="Edwin"><sym name="diamond" value="◇"/></font>)";
        ASSERT_TRUE(chords.append_buffer(font.data(), font.size()));
        score.child("Staff").child("Measure").child("voice").remove_child("Harmony");
        auto doc3 = g_engine->open(as_bytes(save_xml(xml)));
        ASSERT_TRUE(doc3 && master_of(**doc3).chord_list()->empty());
        const auto out = export_470(**doc3);
        ASSERT_TRUE(out);
        auto re3 = g_engine->open(out->bytes);
        ASSERT_TRUE(re3);
        const auto &reloaded = *master_of(**re3).chord_list();
        EXPECT_TRUE(reloaded.custom_chord_list());
        EXPECT_EQ(reloaded.fonts[static_cast<std::size_t>(reloaded.symbol("diamond").font_idx)].family, "Edwin");
    }
}

TEST(Export470, NotationTemplatesBraceColorAndExcerptTracklists) {
    using namespace mu::engraving;
    // Blank grand staff Piano template preserves brace, bass clef, and semantic dump.
    {
        auto doc = g_engine->create_document({.template_id = "Piano"});
        ASSERT_TRUE(doc);
        const auto out = export_470(**doc);
        ASSERT_TRUE(out);
        for (const auto *f : {"<bracket type=\"1\" span=\"2\" col=\"0\" visible=\"1\"", "<defaultClef>F</defaultClef>",
                              "<durationType>measure</durationType>"})
            EXPECT_NE(as_text(out->bytes).find(f), std::string_view::npos) << f;
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        EXPECT_EQ(master_of(**re).staff(0)->default_clef_type().concert_clef, ClefType::G);
        EXPECT_EQ(master_of(**re).staff(1)->default_clef_type().concert_clef, ClefType::F);
        const auto exp = music::semantic_dump(&master_of(**doc)), act = music::semantic_dump(&master_of(**re));
        for (const char *k : {"parts", "measures", "events"})
            EXPECT_TRUE(music::json_equal(music::json_at(act, k), music::json_at(exp, k))) << k;
    }

    // Common notation & Harmony rootCase/bassCase cases.
    {
        auto src = five_00_text(write470_fixture());
        src.insert(src.find("</Style>"), "<lyricsStackingOrder>0</lyricsStackingOrder>");
        src.insert(src.find("<Part "), R"(<Order id="custom"><name>Test order</name></Order>)");
        src.insert(src.find("<Measure>"), "<VBox><height>10</height><Text><style>title</style><text>Title</text></Text></VBox>");
        src.insert(src.find("<TimeSig>"), "<KeySig><concertKey>-1</concertKey></KeySig>");
        const auto c0 = src.find("<Chord>"), c1 = src.find("</Chord>") + 8;
        src.replace(
            c0, c1 - c0,
            R"(<Harmony><rootCase>auto</rootCase><bassCase>capital</bassCase><harmonyInfo><root>15</root><bass>14</bass></harmonyInfo></Harmony>
<Dynamic><subtype>mf</subtype></Dynamic><Tempo><tempo>1.5</tempo><text>Andante</text></Tempo>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Articulation><subtype>articStaccatoAbove</subtype></Articulation><Lyrics><text>word</text><centerBetweenStaves>off</centerBetweenStaves></Lyrics><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord><endTuplet/>
<Harmony><rootCase>lower</rootCase><bassCase>upper</bassCase><harmonyInfo><root>14</root><bass>15</bass></harmonyInfo></Harmony><Rest><durationType>half</durationType><dots>1</dots></Rest>)");
        auto doc = g_engine->open(as_bytes(src));
        ASSERT_TRUE(doc);
        const auto out = export_470(**doc);
        ASSERT_TRUE(out);
        for (const char *f : {"<Order id=\"custom\"", "<VBox>", "<concertKey>-1</concertKey>", "<Tuplet>", "<endTuplet", "<Dynamic>",
                              "<tempo>1.5</tempo>", "<Articulation>", "<centerBetweenStaves>off</centerBetweenStaves>",
                              "<rootCase>-1</rootCase>", "<rootCase>1</rootCase>", "<bassCase>2</bassCase>"})
            EXPECT_NE(as_text(out->bytes).find(f), std::string_view::npos) << f;
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        std::vector<NoteCaseType> roots, basses;
        for (const auto *item : engrave::document_objects(master_of(**re))) {
            if (!item->is_harmony()) continue;
            const auto *h = static_cast<const Harmony *>(item);
            roots.push_back(h->root_case());
            basses.push_back(h->bass_case());
        }
        using enum NoteCaseType;
        EXPECT_EQ(roots, (std::vector{AUTO, LOWER}));
        EXPECT_EQ(basses, (std::vector{CAPITAL, UPPER}));
    }

    // Authored brace color (RGB and ARGB) roundtrips.
    for (const auto &[color, alpha] : {std::pair{"#234567", 0xff}, std::pair{"#80234567", 0x80}}) {
        auto src = replace_once(connector_score(kRestMeasure), "version=\"5.00\"", "version=\"4.70\"");
        src.insert(src.find("</Staff>"), loia::format(R"(<bracket type="1" span="2" col="0" visible="1" color="{}"/>)", color).c_str());
        auto doc = g_engine->open(as_bytes(src));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        EXPECT_STREQ(xml.select_node("//Part/Staff/bracket[@type='1'][@span='2']").node().attribute("color").value(), color);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto &brackets = master_of(**re).brackets(0);
        ASSERT_FALSE(brackets.empty());
        ASSERT_TRUE(brackets.front());
        const auto c = brackets.front()->color();
        EXPECT_EQ(c.red(), 0x23);
        EXPECT_EQ(c.green(), 0x45);
        EXPECT_EQ(c.blue(), 0x67);
        EXPECT_EQ(c.alpha(), alpha);
    }

    // Attached excerpt tracklists: invalid embedded tracklist refused on master (allowed standalone); valid full-staff roundtrips.
    {
        auto bad = open_path(write470_sibling("attached_tracklists.mscx"));
        ASSERT_TRUE(bad);
        expect_470_refused(**bad, "Tracklist", "B470_UNSUPPORTED_FEATURE", "I_I", true);
        const auto *lower = master_of(**bad).excerpts().back()->excerpt_score();
        const auto standalone = write::build_write470_plan(*lower);
        ASSERT_FALSE(standalone.refusal);
        EXPECT_TRUE(standalone.scores.at(lower).legacy_excerpt_tracks.empty());

        pugi::xml_document xml;
        ASSERT_TRUE(xml.load_string(read_text(write470_sibling("attached_tracklists.mscx")).c_str()));
        use_full_staff_in_lower_excerpt(xml.child("museScore").child("Score"));
        auto doc = g_engine->open(as_bytes(save_xml(xml)));
        ASSERT_TRUE(doc);
        const auto out = export_470(**doc);
        ASSERT_TRUE(out);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto &excerpts = master_of(**re).excerpts();
        ASSERT_EQ(excerpts.size(), 2u);

        struct Check {
            unsigned idx;
            const char *eid, *name;
            double dist;
        };

        for (const auto &c : {Check{0u, "F_F", "Upper winds", 7.25}, Check{1u, "I_I", "Lower winds", 8.5}}) {
            auto *ex = excerpts[c.idx];
            EXPECT_EQ(ex->name(), c.name);
            EXPECT_EQ(ex->initial_part_id().to_uint64(), c.idx + 1);
            EXPECT_EQ(ex->excerpt_score()->eid().to_string(), c.eid);
            EXPECT_DOUBLE_EQ(ex->excerpt_score()->style().style_v(Sid::STAFF_DISTANCE).value<Spatium>().val(), c.dist);
            const TracksMap expected = c.idx == 0 ? TracksMap{{{1u, 0}}} : TracksMap{{{4, 0}, {5, 1}, {6, 2}, {7, 3}}};
            EXPECT_EQ(ex->tracks_mapping(), expected);
        }
    }
}

TEST(Export470, ReconstructsCrossMeasureStaffVoiceGraceAndUnisonEndpoints) {
    using namespace mu::engraving;
    auto doc = g_engine->open(as_bytes(connector_score(
        R"(<Measure><voice><Chord><eid>D_D</eid><acciaccatura/><durationType>eighth</durationType><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><eid>F_F</eid><durationType>whole</durationType><Note><eid>G_G</eid><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)",
        R"(<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice><voice><Chord><eid>H_H</eid><durationType>whole</durationType>
<Note><eid>I_I</eid><pitch>60</pitch><tpc>14</tpc><Tie><eid>K_K</eid><startElement>E_E</startElement><endElement>I_I</endElement><track>0</track></Tie></Note>
<Note><eid>J_J</eid><pitch>60</pitch><tpc>14</tpc></Note><Note><eid>L_L</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>)",
        R"(<Slur><eid>M_M</eid><startElement>F_F</startElement><endElement>H_H</endElement><track>0</track></Slur>)")));
    ASSERT_TRUE(doc);
    auto *target = to_note(master_of(**doc).eid_register()->item_from_eid(EID::from_std_string(std::string_view("I_I"))));
    ASSERT_TRUE(target);
    auto &unisons = target->chord()->mut_note_ids();
    ASSERT_EQ(unisons.size(), 3u);
    std::iter_swap(std::ranges::find(unisons, EngravingObject::dom_handle(target)), unisons.begin() + 1);
    pugi::xml_document xml;
    const auto legacy = export_470_parsed(**doc, xml);
    ASSERT_TRUE(legacy) << legacy.error().message.c_str();
    const auto tie = xml.select_node("//Note[eid='E_E']/Spanner[@type='Tie']/next/location").node();
    ASSERT_TRUE(tie);
    EXPECT_EQ(tie.child("staves").text().as_int(), 1);
    EXPECT_EQ(tie.child("voices").text().as_int(), 1);
    EXPECT_EQ(tie.child("measures").text().as_int(), 1);
    EXPECT_EQ(tie.child("notes").text().as_int(), 2);
    const auto rev = xml.select_node("//Note[eid='I_I']/Spanner[@type='Tie']/prev/location").node();
    EXPECT_EQ(rev.child("grace").text().as_int(-1), 0);
    EXPECT_EQ(rev.child("notes").text().as_int(), -2);
    const auto slur = xml.select_node("//Chord[eid='F_F']/Spanner[@type='Slur']/next/location").node();
    EXPECT_EQ(slur.child("staves").text().as_int(), 1);
    EXPECT_EQ(slur.child("voices").text().as_int(), 1);
    EXPECT_EQ(slur.child("measures").text().as_int(), 1);
    auto re = g_engine->open(legacy->bytes);
    ASSERT_TRUE(re);
    const auto *reg = master_of(**re).eid_register();
    const auto *end = to_note(reg->item_from_eid(EID::from_std_string(std::string_view("I_I"))));
    ASSERT_TRUE(end && end->tie_back_non_partial());
    EXPECT_EQ(end->tie_back_non_partial()->start_note()->eid().to_string(), "E_E");
    const auto *span = to_slur(reg->item_from_eid(EID::from_std_string(std::string_view("M_M"))));
    ASSERT_TRUE(span && span->end_element());
    EXPECT_EQ(span->end_element()->eid().to_string(), "H_H");
}

TEST(Export470, CursorInteriorMovesMeasureRepeatAndStaffTypeOrdinals) {
    using namespace mu::engraving;
    // Initial non-tab staff type across StaffTypeChange governs legacy note ordinals.
    {
        auto doc = open_path(write470_sibling("staff_type_change_tie.mscx"));
        ASSERT_TRUE(doc);
        const auto &src = master_of(**doc);
        const auto plan = write::build_write470_plan(src);
        ASSERT_FALSE(plan.refusal);
        const auto note = [&](std::string_view id) { return to_note(src.eid_register()->item_from_eid(EID::from_std_string(id))); };
        EXPECT_EQ(plan.scores.at(&src).note_connectors.at(note("C_C")).front().relative_destination.note(), 1);
        EXPECT_EQ(plan.scores.at(&src).note_paren_groups.at(note("E_E")->chord()).front().note_indices, loia::Vec<int>::of(1));
        pugi::xml_document xml;
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        EXPECT_EQ(xml.select_node("//Note[eid='C_C']/Spanner/next/location/notes").node().text().as_int(-1), 1);
        EXPECT_EQ(xml.select_node("//NoteParenGroup/Notes/NoteIdx").node().text().as_int(-1), 1);
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *s = to_note(reg->item_from_eid(EID::from_std_string(std::string_view("C_C")))),
                   *e = to_note(reg->item_from_eid(EID::from_std_string(std::string_view("E_E"))));
        ASSERT_TRUE(s && e && s->tie_for());
        EXPECT_EQ(s->tie_for()->end_note(), e);
    }

    // Interior HairPin moves, voice-2 Ottava timeTick anchor, outgoing partial Slur.
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><voice><Chord><eid>D_D</eid><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><eid>E_E</eid><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>)",
            kRestMeasure,
            R"(<HairPin><eid>F_F</eid><subtype>0</subtype><track>0</track><track2>0</track2><startTick>1/8</startTick><ticks>3/8</ticks></HairPin>
<Ottava><eid>G_G</eid><subtype>8va</subtype><track>2</track><track2>2</track2><startTick>0/1</startTick><ticks>3/4</ticks></Ottava>)")));
        ASSERT_TRUE(doc);
        auto &master = master_of(**doc);
        auto *anchor = to_chord(master.eid_register()->item_from_eid(EID::from_std_string(std::string_view("D_D"))));
        ASSERT_TRUE(anchor);
        auto *partial = Factory::create_slur(master.dummy());
        std::ignore = partial->assign_new_eid();
        partial->set_partial_spanner_direction(PartialSpannerDirection::OUTGOING);
        partial->set_tick(anchor->tick());
        partial->set_tick2(anchor->tick());
        partial->set_track(anchor->track());
        partial->set_track2(anchor->track());
        partial->set_start_element(anchor);
        partial->set_end_element(anchor);
        const AuthoredChildKey seg{AuthoredChildRole::SPANNER_SEGMENT};
        partial->authored_overrides.set_carrier({seg, ElementType::SLUR_SEGMENT});
        partial->authored_overrides.set({seg, Pid::SLUR_UOFF1, muse::PointF(0.5, -1)});
        master.add_spanner(partial, false);
        pugi::xml_document xml;
        const auto legacy = export_470_parsed(**doc, xml);
        ASSERT_TRUE(legacy);
        auto first = xml.select_node("//Score/Staff[@id='1']/Measure").node().child("voice");
        auto second = first.next_sibling("voice"), third = second.next_sibling("voice");
        ASSERT_TRUE(third);
        EXPECT_FALSE(second.first_child());
        EXPECT_EQ(third.first_child().child("timeTick").text().as_int(), 1);
        const auto start = first.select_node("Spanner[@type='HairPin'][next]").node();
        EXPECT_STREQ(start.previous_sibling().child_value("fractions"), "-3/8");
        EXPECT_STREQ(start.next_sibling().child_value("fractions"), "3/8");
        const auto slur = first.select_node("Chord[eid='D_D']/Spanner[@type='Slur'][next]").node();
        EXPECT_STREQ(slur.child("Slur").child_value("partialSpannerDirection"), "outgoing");
        EXPECT_TRUE(slur.child("Slur").child("SlurSegment").attribute("no"));
        auto re = g_engine->open(legacy->bytes);
        ASSERT_TRUE(re);
        EXPECT_TRUE(music::json_equal(music::json_at(music::semantic_dump(&master_of(**re)), "events"),
                                      music::json_at(music::semantic_dump(&master), "events")));
    }

    // MeasureRepeat advances 4.70 cursor for spanner locations.
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><eid>D_D</eid><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><eid>E_E</eid><durationType>whole</durationType><Note><eid>F_F</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><eid>G_G</eid><measureRepeatCount>1</measureRepeatCount><voice><MeasureRepeat><eid>H_H</eid><subtype>1</subtype><durationType>measure</durationType></MeasureRepeat></voice></Measure>)",
            to_std_string(loia::format("{}{}", kRestMeasure, kRestMeasure)),
            R"(<HairPin><eid>I_I</eid><subtype>0</subtype><track>0</track><track2>0</track2><startTick>1/1</startTick><ticks>1/2</ticks></HairPin>)")));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto legacy = export_470_parsed(**doc, xml);
        ASSERT_TRUE(legacy);
        const auto loc =
            xml.select_node("//Staff[@id='1']/Measure[2]/voice/location[following-sibling::Spanner[@type='HairPin'][prev]]").node();
        ASSERT_TRUE(loc);
        EXPECT_STREQ(loc.child_value("fractions"), "-1/2");
        auto re = g_engine->open(legacy->bytes);
        ASSERT_TRUE(re);
        const auto *hp = master_of(**re).eid_register()->item_from_eid(EID::from_std_string(std::string_view("I_I")));
        ASSERT_TRUE(hp && hp->is_hairpin());
        EXPECT_EQ(to_spanner(hp)->tick(), (Fraction{1, 1}));
        EXPECT_EQ(to_spanner(hp)->ticks(), (Fraction{1, 2}));
    }
}

TEST(Export470, GuitarBendsLinkedStartsSpannerSegmentsAndVoltaEnds) {
    using namespace mu::engraving;
    // GuitarBend tokens 0..7 translate; 8 (unknown) is refused.
    {
        auto doc = open_path(golden_file("bend.gp"));
        ASSERT_TRUE(doc);
        GuitarBend *bend = nullptr;
        for (auto *obj : engrave::document_objects(master_of(**doc))) {
            if (obj->is_guitar_bend()) {
                bend = to_guitar_bend(obj);
                break;
            }
        }
        ASSERT_NE(bend, nullptr);
        const loia::String bend_eid = bend->eid().to_string();
        const auto orig = bend->bend_type();
        for (std::size_t i = 0; i <= 8; ++i) {
            bend->set_bend_type(static_cast<GuitarBendType>(i));
            if (i == 8) {
                expect_470_refused(**doc, "GuitarBend/guitarBendType", "B470_UNSUPPORTED_FEATURE", {}, true);
            } else {
                pugi::xml_document xml;
                ASSERT_TRUE(export_470_parsed(**doc, xml));
                const auto node = xml.select_node(loia::format("//GuitarBend[eid='{}']", bend_eid).c_str()).node();
                ASSERT_TRUE(node);
                EXPECT_EQ(node.child("guitarBendType").text().as_int(-1), static_cast<int>(i));
            }
        }
        bend->set_bend_type(orig);
    }

    // Linked Pedal starts rebase to first emitted member; standalone excerpt keeps internal link.
    {
        pugi::xml_document source;
        const auto fixture = read_text(write470_sibling("attached_tracklists.mscx"));
        ASSERT_TRUE(source.load_buffer(fixture.data(), fixture.size()));
        auto master = source.child("museScore").child("Score");
        use_full_staff_in_lower_excerpt(master);
        auto excerpt = master.child("Score");
        for (auto s : {master, excerpt, excerpt.next_sibling("Score")})
            for (auto st : s.children("Staff")) ASSERT_TRUE(st.append_buffer(kRestMeasure.data(), kRestMeasure.size()));
        constexpr std::string_view m_sp =
            R"(<Pedal><eid>L_L</eid><track>0</track><track2>0</track2><startTick>1/1</startTick><ticks>1/2</ticks></Pedal><Pedal><eid>M_M</eid><linkedTo>L_L</linkedTo><track>1</track><track2>1</track2><startTick>0/1</startTick><ticks>1/2</ticks></Pedal>)";
        constexpr std::string_view e_sp =
            R"(<Pedal><eid>N_N</eid><linkedTo>L_L</linkedTo><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks></Pedal><Pedal><eid>O_O</eid><linkedTo>L_L</linkedTo><track>1</track><track2>1</track2><startTick>0/1</startTick><ticks>1/2</ticks></Pedal>)";
        ASSERT_TRUE(master.insert_child_before("SpannerMap", excerpt)
                        .append_buffer(m_sp.data(), m_sp.size(), pugi::parse_default | pugi::parse_fragment));
        ASSERT_TRUE(excerpt.append_child("SpannerMap").append_buffer(e_sp.data(), e_sp.size(), pugi::parse_default | pugi::parse_fragment));
        auto doc = g_engine->open(as_bytes(save_xml(source)));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto legacy = export_470_parsed(**doc, xml);
        ASSERT_TRUE(legacy);
        const auto starts = xml.select_nodes("/museScore/Score/Staff//Spanner[@type='Pedal']/Pedal");
        ASSERT_EQ(starts.size(), 2u);
        EXPECT_STREQ(starts[0].node().child_value("eid"), "M_M");
        EXPECT_FALSE(starts[0].node().child("linkedTo"));
        EXPECT_STREQ(starts[1].node().child_value("linkedTo"), "M_M");
        auto re = g_engine->open(legacy->bytes);
        ASSERT_TRUE(re);
        const auto find = [](const MasterScore &s, std::string_view id) {
            return s.eid_register()->item_from_eid(EID::from_std_string(id));
        };
        const auto &full = master_of(**re);
        const auto *first = find(full, "M_M"), *m2 = find(full, "L_L"), *e1 = find(full, "N_N"), *e2 = find(full, "O_O");
        ASSERT_TRUE(first && m2 && e1 && e2 && first->link_count() == 4u);
        for (const auto *m : {m2, e1, e2}) EXPECT_EQ(m->link_group_id(), first->link_group_id());
        const auto standalone = export_470(**doc, engrave::Format::MSCX, {*engrave::element_id_from_string("F_F")});
        ASSERT_TRUE(standalone);
        auto sel = g_engine->open(standalone->bytes);
        ASSERT_TRUE(sel);
        const auto *l = find(master_of(**sel), "N_N"), *r = find(master_of(**sel), "O_O");
        ASSERT_TRUE(l && r && l->link_count() == 2u);
        EXPECT_EQ(l->link_group_id(), r->link_group_id());
    }

    // Sparse Pedal line segments padded with DOM subtypes.
    {
        constexpr std::string_view sys =
            R"(<Measure><voice><Rest><durationType>measure</durationType></Rest></voice><LayoutBreak><subtype>line</subtype></LayoutBreak></Measure>)";
        const auto s1 = loia::format("{}{}{}", sys, sys, kRestMeasure);
        const auto s2 = loia::format("{}{}{}", kRestMeasure, kRestMeasure, kRestMeasure);
        for (const bool has_subtype : {true, false}) {
            auto src = connector_score(
                s1, s2,
                loia::format(
                    R"(<Pedal><eid>D_D</eid><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>3/1</ticks><Segment no="2">{}<offset x="1.25" y="-0.5"/></Segment></Pedal>)",
                    has_subtype ? "<subtype>3</subtype>" : ""));
            src.insert(src.find("<Division>"), R"(<Style><pedalPosBelow x="0" y="0"/></Style>)");
            auto doc = g_engine->open(as_bytes(src));
            pugi::xml_document xml;
            ASSERT_TRUE(doc);
            const auto out = export_470_parsed(**doc, xml);
            ASSERT_TRUE(out);
            const auto segs = xml.select_nodes("//Pedal/Segment");
            ASSERT_EQ(segs.size(), 3u);
            for (std::size_t i = 0; i < 3u; ++i) {
                EXPECT_FALSE(segs[i].node().attribute("no"));
                if (i < 2 || has_subtype)
                    EXPECT_EQ(segs[i].node().child("subtype").text().as_int(), static_cast<int>(i + 1));
                else
                    EXPECT_FALSE(segs[i].node().child("subtype"));
                EXPECT_EQ(bool(segs[i].node().child("offset")), i == 2);
            }
            auto re = g_engine->open(out->bytes);
            ASSERT_TRUE(re);
            auto &score = master_of(**re);
            const auto *item = score.eid_register()->item_from_eid(EID::from_std_string(std::string_view("D_D")));
            ASSERT_TRUE(item && item->is_pedal());
            const auto *pedal = to_spanner(item);
            EXPECT_FALSE(pedal->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 0}, Pid::OFFSET));
            const auto *off = pedal->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 2}, Pid::OFFSET);
            ASSERT_TRUE(off);
            EXPECT_EQ(off->value, PropertyValue(muse::PointF(1.25, -0.5)));
            score.do_layout();
            ASSERT_EQ(to_text_line_base(pedal)->text_line_segments().size(), 3u);
            EXPECT_EQ(to_text_line_base(pedal)->text_line_segments()[2].offset, muse::PointF(1.25, -0.5) * score.style().spatium());
        }
    }

    // Golden Glissando, inline LaissezVib, and Volta families + interior vs final Volta ends.
    for (const auto &[file, tag] : std::array{std::pair{"layout_elements.mscx", "Glissando"}, std::pair{"coverage.musicxml", "LaissezVib"},
                                              std::pair{"repeat_with_2_voltas.mscx", "Volta"}}) {
        auto doc = open_path(golden_file(file));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        const auto bodies = xml.select_nodes((std::string("//") + tag).c_str());
        ASSERT_FALSE(bodies.empty());
        for (const auto body : bodies) {
            const auto n = body.node();
            if (std::string_view(tag) == "LaissezVib")
                EXPECT_STREQ(n.parent().name(), "Note");
            else {
                EXPECT_STREQ(n.parent().attribute("type").value(), tag);
                EXPECT_STREQ(n.parent().parent().name(), std::string_view(tag) == "Volta" ? "voice" : "Note");
            }
        }
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        if (std::string_view(tag) == "Volta") {
            int count = 0;
            for (const auto &[k, sp] : master_of(**re).spanner_map().map()) {
                if (!sp->is_volta()) continue;
                ++count;
                EXPECT_EQ(sp->tick2(), to_measure(sp->end_element())->end_tick());
            }
            EXPECT_EQ(count, 2);
        }
    }
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><eid>D_D</eid><voice><Rest><durationType>measure</durationType></Rest></voice></Measure><Measure><eid>E_E</eid><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)",
            to_std_string(loia::format("{}{}", kRestMeasure, kRestMeasure)),
            R"(<Volta><eid>F_F</eid><startElement>D_D</startElement><endElement>D_D</endElement><track>0</track><endings>1</endings></Volta><Volta><eid>G_G</eid><startElement>E_E</startElement><endElement>E_E</endElement><track>0</track><endings>2</endings></Volta>)")));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto out = export_470_parsed(**doc, xml);
        ASSERT_TRUE(out);
        const auto ends = xml.select_nodes("//voice/Spanner[@type='Volta'][prev]");
        ASSERT_EQ(ends.size(), 2u);
        EXPECT_EQ(ends[0].node().child("prev").child("location").child("measures").text().as_int(), -1);
        EXPECT_STREQ(ends[1].node().child("prev").child("location").child_value("fractions"), "-1/1");
        auto re = g_engine->open(out->bytes);
        ASSERT_TRUE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *v1 = reg->item_from_eid(EID::from_std_string(std::string_view("F_F")));
        const auto *v2 = reg->item_from_eid(EID::from_std_string(std::string_view("G_G")));
        ASSERT_TRUE(v1 && v1->is_volta() && v2 && v2->is_volta());
        EXPECT_EQ(to_spanner(v1)->tick2(), (Fraction{1, 1}));
        EXPECT_EQ(to_spanner(v2)->tick2(), (Fraction{2, 1}));
    }
}

TEST(Export470, EscapesCustomInstrumentNameFormatAndPreservesRichMarkup) {
    const auto make_score = [](std::string_view fmt, std::string_view long_name) {
        return to_std_string(loia::format(R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Style><instrumentNamesFormatLong>custom</instrumentNamesFormatLong><instrumentNamesCustomFormatLong>{}</instrumentNamesCustomFormatLong></Style>
<Part id="1"><eid>P_P</eid><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff>
<Instrument id="flute"><InstrumentLabel><longName>{}</longName><shortName>Fl.</shortName><transposition>G</transposition></InstrumentLabel>
<instrumentId>wind.flutes.flute</instrumentId><Channel><program value="73"/></Channel></Instrument></Part>
<Staff id="1"><Measure><eid>C_C</eid><voice><Chord><eid>D_D</eid><durationType>whole</durationType><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff></Score></museScore>)",
                                          fmt, long_name));
    };

    struct Case {
        std::string_view fmt, long_name, emitted, reopened;
    };

    for (const auto &c : std::array{
             Case{"$name &amp; $transposition", "Flute", "<longName>Flute &amp; G</longName>", "Flute &amp; G"},
             Case{"$name &lt; $transposition", "Flute", "<longName>Flute &lt; G</longName>", "Flute &lt; G"},
             Case{"$name &amp; $transposition", "<i>Flute</i><br/><sym>accidentalFlat</sym>",
                  "<longName><i>Flute</i><br/><sym>accidentalFlat</sym> &amp; G</longName>",
                  "<i>Flute</i>\n<sym>accidentalFlat</sym> &amp; G"},
         }) {
        SCOPED_TRACE(std::string(c.emitted));
        auto doc = g_engine->open(as_bytes(make_score(c.fmt, c.long_name)));
        pugi::xml_document xml;
        ASSERT_TRUE(doc);
        const auto legacy = export_470_parsed(**doc, xml);
        ASSERT_TRUE(legacy);
        EXPECT_NE(as_text(legacy->bytes).find(c.emitted), std::string_view::npos);
        auto re = g_engine->open(legacy->bytes);
        ASSERT_TRUE(re);
        EXPECT_EQ(to_std_string(master_of(**re).parts().front()->instrument()->long_name()), c.reopened);
    }

    // Malformed XML in an instrument label is refused rather than emitting invalid XML.
    auto bad = g_engine->open(as_bytes(make_score("$name", "Flute")));
    ASSERT_TRUE(bad);
    master_of(**bad).parts().front()->instrument()->set_long_name("Flute & G");
    expect_470_refused(**bad, "", "B470_UNSUPPORTED_FEATURE", {}, false, false);
}
