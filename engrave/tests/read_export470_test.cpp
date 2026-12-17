#include <loia/macros/test.h>

import loia;
import loia.test;
import loia.xml;
import engrave.base;
import engrave.score.dom;
import engrave.io.mscx;
import engrave.test_json;
import engrave.test_core;

using namespace read_test;

namespace {

constexpr loia::StrView k_rest_measure = "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>";

loia::String write470_sibling(loia::StrView name) { return engrave::fs::join(engrave::fs::parent_path(write470_fixture()), name); }

loia::String golden_file(loia::StrView name) {
    return engrave::fs::join(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden"), name);
}

loia::String save_xml(const loia::XmlDocument &doc) { return doc.to_string(); }

bool parse_export(loia::XmlDocument &xml, const engrave::ExportOutput &result) {
    return bool(xml.load(loia::Span<const loia::u8>(result.bytes.data(), result.bytes.size())));
}

loia::XmlNode find_by_eid(loia::XmlNode root, loia::StrView tag, loia::StrView eid_val) {
    return root.find_node([&](loia::XmlNode n) { return n.name() == tag && n.child_value("eid") == eid_val; });
}

loia::XmlNode find_child_with_attr(loia::XmlNode parent, loia::StrView tag, loia::StrView attr, loia::StrView val) {
    return parent.find_child([&](loia::XmlNode n) { return n.name() == tag && n.attribute(attr).value() == val; });
}

loia::XmlNode find_descendant_with_attr(loia::XmlNode root, loia::StrView tag, loia::StrView attr, loia::StrView val) {
    return root.find_node([&](loia::XmlNode n) { return n.name() == tag && n.attribute(attr).value() == val; });
}

loia::String replace_once(loia::String text, loia::StrView from, loia::StrView to) {
    replace_first(text, from, to);
    return text;
}

loia::String five_00_text(loia::StrView path) {
    return replace_once(read_text(path), "<museScore version=\"4.70\">", "<museScore version=\"5.00\">");
}

loia::String duplicate_first_measure(loia::String source) {
    const auto start = source.find("<Measure>");
    if (!start) return source;
    const auto end = source.find("</Measure>", *start);
    if (!end) return source;
    const auto close_end = *end + loia::StrView("</Measure>").size();
    loia::String second = source.substr(*start, close_end - *start);
    for (const auto &[from, to] : {loia::Pair{"C_C", "H_H"}, {"D_D", "I_I"}, {"E_E", "J_J"}, {"F_F", "K_K"}, {"G_G", "L_L"}})
        second = replace_once(loia::move(second), from, to);
    insert_at(source, close_end, second);
    return source;
}

loia::String connector_score(loia::StrView first_staff, loia::StrView second_staff = k_rest_measure, loia::StrView spanners = "") {
    return loia::format(R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Part id="1"><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff>
<Staff><eid>C_C</eid><StaffType group="pitched"/></Staff><Instrument id="piano">
<instrumentId>keyboard.piano</instrumentId><Channel><program value="0"/></Channel>
</Instrument></Part><Staff id="1">{}</Staff><Staff id="2">{}</Staff><SpannerMap>{}</SpannerMap></Score></museScore>)",
                        first_staff, second_staff, spanners);
}

loia::String percussion_score(loia::StrView first_staff, loia::StrView drums_xml, bool starts_percussion = true) {
    auto src = connector_score(first_staff);
    if (starts_percussion) src = replace_once(loia::move(src), "group=\"pitched\"", "group=\"percussion\"");
    insert_before(src, "<instrumentId>", loia::String("<useDrumset>1</useDrumset>") + drums_xml);
    return src;
}

loia::HashMap<loia::String, loia::String> zip_entries(loia::Span<const loia::u8> archive) {
    auto bytes = loia::Vec<loia::u8>::from_span(archive);
    auto buffer = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::READ_ONLY, &bytes);
    engrave::base::ZipReader zip(&buffer);
    loia::HashMap<loia::String, loia::String> result;
    for (const auto &entry : zip.file_info_list()) {
        const loia::String name(entry.file_path.data(), entry.file_path.size());
        const auto data = zip.file_data(name);
        CHECK(result.emplace(name, loia::String(reinterpret_cast<const char *>(data.data()), data.size())).second, "{}", name);
    }
    CHECK(!zip.has_error());
    CHECK(!result.empty());
    return result;
}

void use_full_staff_in_lower_excerpt(loia::XmlNode master) {
    auto lower = master.find_child([](loia::XmlNode n) { return n.name() == "Score" && n.child_value("eid") == "I_I"; });
    lower.remove_child("Tracklist");
    auto m = lower.child("Staff").child("Measure");
    m.prepend_child("voice").append_child("Rest").append_child("durationType").text().set("measure");
    m.insert_child_after("voice", m.child("voice"));
}

engrave::Result<engrave::ExportOutput> export_470(engrave::Document &doc, engrave::Format format = engrave::Format::MSCX,
                                                  engrave::ScoreSel score = {}) {
    return doc.export_score_with_warnings({.format = format, .score = score, .native_version = "4.70"});
}

engrave::Result<engrave::ExportOutput> export_470_parsed(engrave::Document &doc, loia::XmlDocument &xml) {
    auto out = export_470(doc);
    if (out) {
        CHECK(out->warnings.empty());
        CHECK(parse_export(xml, *out));
    }
    return out;
}

void expect_470_refused(engrave::Document &doc, loia::StrView detail, const char *code = "B470_UNSUPPORTED_FEATURE",
                        loia::StrView object_id = {}, bool check_plan = false, bool require_single = true) {
    if (check_plan) {
        const auto plan = engrave::score::write::build_write470_plan(master_of(doc));
        REQUIRE(plan.refusal, "{}", detail);
        CHECK(plan.refusal->code == ErrorCode::UNSUPPORTED, "{}", detail);
        if (require_single) {
            REQUIRE(plan.warnings.size() == 1u, "{}", plan.refusal->message.c_str());
        } else {
            REQUIRE(!plan.warnings.empty(), "{}", detail);
        }
        CHECK(plan.warnings.front().code == code);
    }
    const auto result = export_470(doc);
    REQUIRE(!result, "{}", detail);
    CHECK(result.error().code == ErrorCode::UNSUPPORTED, "{}", detail);
    if (require_single) {
        REQUIRE(result.error().export_warnings.size() == 1u, "{}", result.error().message.c_str());
    } else {
        REQUIRE(!result.error().export_warnings.empty(), "{}", detail);
    }
    const auto &warning = result.error().export_warnings.front();
    CHECK(warning.code == code);
    if (!detail.empty())
        CHECK(result.error().message.find(loia::String(detail.data(), detail.size())).has_value(), "{}", result.error().message.c_str());
    if (!object_id.empty()) {
        REQUIRE(warning.object, "{}", detail);
        CHECK(warning.object->id == loia::String(object_id.data(), object_id.size()));
    }
}

} // namespace

TEST("Export470Plan/PlansBothTieReceiversAndPollsBeforePublishing") {
    auto doc = open_path(write470_sibling("ties.mscx"));
    REQUIRE(doc);
    auto &score = master_of(**doc);
    using namespace engrave::score::write;
    using Progress = engrave::ExportProgress;
    engrave::base::io::WriteBudget budget;
    budget.cancelled.emplace([] {
        auto p = engrave::export_progress();
        return p.stage == Progress::Stage::CONVERTING && p.units >= 2;
    });
    {
        engrave::base::io::WriteBudgetScope scope(budget);
        loia::ignore = build_write470_plan(score);
        CHECK(budget.failure == engrave::base::io::WriteBudget::Failure::CANCELLED);
    }
    CHECK(engrave::export_progress().stage == Progress::Stage::NONE);
    const auto plan = build_write470_plan(score);
    REQUIRE(!plan.refusal);
    CHECK(plan.warnings.empty());
    const auto &data = plan.scores.at(&score);
    CHECK(data.features.ties);
    REQUIRE(data.note_connectors.size() == 2u);
    for (const auto &[note, connectors] : data.note_connectors) {
        REQUIRE(connectors.size() == 1u);
        const auto &ev = connectors.front();
        CHECK(ev.start == (note->tie_for_non_partial() != nullptr));
        CHECK(ev.relative_destination.frac() == (engrave::score::Fraction(ev.start ? 1 : -1, 2)));
        CHECK(ev.relative_destination.note() == 0);
        CHECK(ev.relative_destination.track() == 0);
    }
}

TEST("Export470Plan/UsesTheFirstEmittedSpannerOfEachType") {
    using namespace engrave::score;
    write::WriteContext ctx(nullptr);
    const auto first = EID::from_parts(1, 1), next = EID::from_parts(2, 2);
    CHECK(!ctx.is_470());
    CHECK(ctx.plan_470 == nullptr);
    ctx.msc_version = 470;
    CHECK(ctx.is_470());
    CHECK(ctx.first_emitted_spanner_link(1u, ElementType::SLUR, first) == first);
    CHECK(ctx.first_emitted_spanner_link(1u, ElementType::SLUR, next) == first);
    CHECK(ctx.first_emitted_spanner_link(1u, ElementType::TIE, next) == next);
    CHECK(ctx.first_emitted_spanner_link(0u, ElementType::SLUR, next) == next);
}

TEST("Export470/SelectedExcerptIsStandaloneAndBounded") {
    auto doc = open_path(write470_sibling("excerpts.mscx"));
    REQUIRE(doc);
    const auto outline = (*doc)->outline();
    REQUIRE((outline && !outline->excerpts.empty()));
    const engrave::ScoreSel selection{outline->excerpts.front().id};
    const auto expected =
        engrave::runtime::json_at(engrave::runtime::json_at(engrave::runtime::semantic_dump(&master_of(**doc)), "excerpts")[0], "score");
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto def_bytes = (*doc)->export_score({.format = format, .score = selection});
        auto exp_bytes = (*doc)->export_score({.format = format, .score = selection, .native_version = "5.00"});
        REQUIRE((def_bytes && exp_bytes));
        if (format == engrave::Format::MSCX)
            CHECK(*def_bytes == *exp_bytes);
        else
            CHECK(zip_entries(*def_bytes) == zip_entries(*exp_bytes));
        engrave::ExportOptions opts{.format = format, .score = selection, .native_version = "4.70"};
        auto result = (*doc)->export_score_with_warnings(opts);
        REQUIRE(result, "{}", result.error().message.c_str());
        CHECK(result->warnings.empty());
        auto reopened = g_engine->open(result->bytes, {.format = format});
        REQUIRE(reopened, "{}", reopened.error().message.c_str());
        const auto actual = engrave::runtime::semantic_dump(&master_of(**reopened));
        for (const char *key : {"parts", "measures", "events"})
            CHECK(engrave::runtime::json_equal(engrave::runtime::json_at(actual, key), engrave::runtime::json_at(expected, key)), "{}",
                  key);
        CHECK(engrave::runtime::json_at(actual, "excerpts").empty());
        opts.capture.max_bytes = result->bytes.size() - 1;
        expect_code((*doc)->export_score_with_warnings(opts), ErrorCode::RESOURCE_LIMIT, "excerpt 4.70 limit");
    }
    REQUIRE((*doc)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{selection, "staffDistance", 9.0})}));
    auto styled = export_470(**doc, engrave::Format::MSCX, selection);
    REQUIRE(styled);
    CHECK(as_text(styled->bytes).find("<staffDistance>9</staffDistance>").has_value());
}

TEST("Export470/WarningIdentifiersVersionSelectionBudgetsAndViewModes") {
    using namespace engrave::export_warning_code;
    CHECK((loia::Array<loia::StrView, 8>{shared_part, stave_sharing_label, page_lock, group_bracket, instrument_group_name, invalid_tie,
                                         unsupported_construct, unsupported_target}) ==
          (loia::Array<loia::StrView, 8>{"B470_SHARED_PART_DROPPED", "B470_STAVE_SHARING_LABEL_DROPPED", "B470_PAGE_LOCK_DROPPED",
                                         "B470_GROUP_BRACKET_DROPPED", "B470_INSTRUMENT_GROUP_NAME_DROPPED", "B470_INVALID_TIE",
                                         "B470_UNSUPPORTED_FEATURE", "B470_UNSUPPORTED_TARGET"}));

    auto doc = open_path(write470_fixture());
    REQUIRE(doc);
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto orig = (*doc)->export_score({.format = format});
        auto v500 = (*doc)->export_score_with_warnings({.format = format, .native_version = "5.00"});
        REQUIRE((orig && v500));
        CHECK(v500->warnings.empty());
        if (format == engrave::Format::MSCX)
            CHECK(*orig == v500->bytes);
        else
            CHECK(zip_entries(*orig) == zip_entries(v500->bytes));
        const auto invalid = (*doc)->export_score_with_warnings({.format = format, .native_version = "4.71"});
        expect_code(invalid, ErrorCode::UNSUPPORTED, "4.71");
        CHECK(invalid.error().message.find("4.71").has_value());
    }
    expect_code((*doc)->export_score_with_warnings({.format = engrave::Format::MUSIC_XML, .native_version = "4.70"}),
                ErrorCode::UNSUPPORTED, "non-native 4.70");

    const auto rev = (*doc)->revision();
    const auto xml = export_470(**doc);
    REQUIRE(xml, "{}", xml.error().message.c_str());
    CHECK(xml->warnings.empty());
    const auto text = as_text(xml->bytes);
    CHECK(text.find("version=\"4.70\"").has_value());
    CHECK(text.find("<InstrumentLabel>") == loia::nullopt);
    CHECK(text.find("<longName>Piano</longName>").has_value());
    CHECK(text.find("<shortName>Pno.</shortName>").has_value());
    const auto arch = export_470(**doc, engrave::Format::MSCZ);
    REQUIRE((arch && g_engine->open(arch->bytes, {.format = engrave::Format::MSCZ})));
    CHECK((*doc)->revision() == rev);
    CHECK((*doc)->export_score({.format = engrave::Format::MSCX, .native_version = "4.70"}));
    const auto bounded = (*doc)->export_score_with_warnings(
        {.format = engrave::Format::MSCX, .capture = {.max_bytes = xml->bytes.size() + 1}, .native_version = "4.70"});
    REQUIRE(bounded);
    CHECK(bounded->bytes == xml->bytes);
    expect_code(
        (*doc)->export_score_with_warnings({.format = engrave::Format::MSCX, .capture = {.max_bytes = 1024}, .native_version = "4.70"}),
        ErrorCode::RESOURCE_LIMIT, "max_bytes");
    expect_code((*doc)->export_score_with_warnings(
                    {.format = engrave::Format::MSCZ, .capture = {.cancelled = [] { return true; }}, .native_version = "4.70"}),
                ErrorCode::CANCELLED, "cancel");

    for (const loia::String mode : {"line", "system"}) {
        loia::String fixture = read_text(write470_fixture());
        insert_at(fixture, position_of(fixture, "<Score>") + 7, "<layoutMode>" + mode + "</layoutMode>");
        auto d = g_engine->open(as_bytes(fixture));
        REQUIRE(d);
        const auto out = export_470(**d);
        REQUIRE(out);
        CHECK(out->warnings.empty());
        CHECK(as_text(out->bytes).find("<layoutMode>" + mode + "</layoutMode>").has_value());
    }
}

TEST("Export470/InterruptsConversionAndSerializationAndRecovers") {
    using Progress = engrave::ExportProgress;
    auto doc = open_path(write470_fixture());
    REQUIRE(doc);
    const auto baseline = export_470(**doc);
    REQUIRE(baseline);
    for (auto stage : {Progress::Stage::CONVERTING, Progress::Stage::SERIALIZING}) {
        Progress observed;
        const auto res = (*doc)->export_score_with_warnings({.format = engrave::Format::MSCX,
                                                             .capture = {.cancelled =
                                                                             [&] {
                                                                                 const auto p = engrave::export_progress();
                                                                                 if (p.stage == stage && p.units >= 2) {
                                                                                     observed = p;
                                                                                     return true;
                                                                                 }
                                                                                 return false;
                                                                             }},
                                                             .native_version = "4.70"});
        expect_code(res, ErrorCode::CANCELLED, "stage cancel");
        CHECK(observed.stage == stage);
        CHECK(observed.units >= 2u);
        CHECK(engrave::export_progress().stage == Progress::Stage::NONE);
    }
    loia::u64 allowance = 0;
    REQUIRE((*doc)->export_score_with_warnings({.format = engrave::Format::MSCX,
                                                .capture = {.cancelled =
                                                                [&] {
                                                                    const auto p = engrave::export_progress();
                                                                    if (!allowance && p.stage == Progress::Stage::SERIALIZING &&
                                                                        p.units >= 2)
                                                                        allowance = p.working_bytes;
                                                                    return false;
                                                                },
                                                            .max_working_bytes = 128 * 1024 * 1024},
                                                .native_version = "4.70"}));
    REQUIRE(allowance > 0u);
    Progress last;
    expect_code((*doc)->export_score_with_warnings({.format = engrave::Format::MSCX,
                                                    .capture = {.cancelled =
                                                                    [&] {
                                                                        last = engrave::export_progress();
                                                                        return false;
                                                                    },
                                                                .max_working_bytes = allowance},
                                                    .native_version = "4.70"}),
                ErrorCode::RESOURCE_LIMIT, "working bytes limit");
    CHECK(last.stage == Progress::Stage::SERIALIZING);
    CHECK(last.units >= 2u);
    const auto recovery = export_470(**doc);
    REQUIRE(recovery);
    CHECK(recovery->bytes == baseline->bytes);
}

TEST("Export470/ReopenedFiveScoreWithSlurAndTieDropsOnlyMaskStyles") {
    auto doc = open_path(write470_sibling("ties.mscx"));
    REQUIRE(doc);
    auto &master = master_of(**doc);
    master.mut_style().set(engrave::score::Sid::MASK_SLURS, true);
    master.mut_style().set(engrave::score::Sid::MASK_TIES, true);
    const auto edit = (*doc)->edit({loia::Vec<engrave::Op>::of(
        engrave::AddSpanner{"Slur", *engrave::element_id_from_string("F_F"), *engrave::element_id_from_string("I_I"), {}})});
    REQUIRE((edit && !edit->rejection));
    const auto saved = (*doc)->export_score({.format = engrave::Format::MSCZ, .native_version = "5.00"});
    REQUIRE(saved);
    auto reopened = g_engine->open(*saved);
    REQUIRE(reopened);
    const auto out = export_470(**reopened);
    REQUIRE(out, "{}", out.error().message);
    const auto xml = as_text(out->bytes);
    CHECK(!xml.contains("<maskSlurs>"));
    CHECK(!xml.contains("<maskTies>"));
    CHECK(xml.contains("<Tie>"));
    CHECK(xml.contains("<Slur>"));
    REQUIRE(out->warnings.size() == 2u);
    CHECK(out->warnings[0].message.contains("maskSlurs"));
    CHECK(out->warnings[1].message.contains("maskTies"));
    const auto archive = export_470(**reopened, engrave::Format::MSCZ);
    REQUIRE(archive);
    REQUIRE(g_engine->open(archive->bytes));
}

TEST("Export470/LyricStackingIsAVisualLossOnly") {
    auto src = five_00_text(write470_fixture());
    insert_before(src, "</Chord>", "<Lyrics><text>blue</text></Lyrics>");
    auto doc = g_engine->open(as_bytes(src));
    REQUIRE(doc);
    auto &master = master_of(**doc);
    constexpr auto sid = engrave::score::Sid::LYRICS_STACKING_ORDER;
    const auto out = export_470(**doc);
    REQUIRE(out, "{}", out.error().message);
    REQUIRE(out->warnings.size() == 1u);
    const auto &warning = out->warnings.front();
    CHECK(warning.code == "B470_LYRICS_STACKING_STYLE_DROPPED");
    REQUIRE(warning.object);
    CHECK(warning.object->kind == "score");
    CHECK(warning.object->id == master.eid().to_string());
    CHECK(!as_text(out->bytes).contains("<lyricsStackingOrder>"));
    auto reopened = g_engine->open(out->bytes);
    REQUIRE(reopened);
    const auto music = (*reopened)->read_music({});
    REQUIRE(music);
    const auto &marks = music->measures.front().markings;
    REQUIRE(marks.size() == 1u);
    CHECK(loia::get<engrave::LyricMark>(marks.front().body).text == "blue");
    CHECK(master_of(**reopened).style().style_v(sid).to_int() == 0);
    CHECK(master.style().style_v(sid).to_int() == 1);
    const auto strict =
        (*doc)->export_score_with_warnings({.format = engrave::Format::MSCZ, .native_version = "4.70", .fail_on_loss = true});
    REQUIRE(!strict);
    CHECK(strict.error().code == ErrorCode::UNSUPPORTED);
    REQUIRE(strict.error().export_warnings.size() == 1u);
    CHECK(strict.error().export_warnings.front().code == warning.code);
    master.mut_style().set(sid, 0);
    const auto neutral = export_470(**doc);
    REQUIRE(neutral);
    CHECK(neutral->warnings.empty());
}

TEST("Export470/StyleDowngradeNeutralityAndRefusals") {
    using namespace engrave::score;
    // Preserved legacy style fields + inactive MASK_TIES stripped.
    {
        auto doc = open_path(write470_fixture());
        REQUIRE(doc);
        auto &style = master_of(**doc).mut_style();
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
        REQUIRE(out, "{}", out.error().message.c_str());
        CHECK(out->warnings.empty());
        const auto xml = as_text(out->bytes);
        for (const char *f :
             {"<defaultsVersion>470</defaultsVersion>", "<pageWidth>9.5</pageWidth>", "<pageOddLeftMargin>1.125</pageOddLeftMargin>",
              "<headerFontFace>FreeSerif</headerFontFace>", "<longInstrumentAlign>left,center</longInstrumentAlign>",
              "<shortInstrumentAlign>right,baseline</shortInstrumentAlign>", "<hideEmptyStaves>1</hideEmptyStaves>",
              "<minSystemDistance>12.25</minSystemDistance>", "<maxSystemDistance>18.5</maxSystemDistance>"})
            CHECK(xml.find(f).has_value(), "{}", f);
        CHECK(xml.find("<maskTies>") == loia::nullopt);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        CHECK_NEAR(master_of(**re).style().spatium(), 7.25, 0.0001);
    }

    // Inactive staveSharingChangeMinDistance without shared parts is byte-identical.
    {
        auto plain = read_text(write470_fixture());
        auto base = g_engine->open(as_bytes(plain));
        insert_before(plain, "</Style>", "<staveSharingChangeMinDistance>1.25</staveSharingChangeMinDistance>");
        auto styled = g_engine->open(as_bytes(plain));
        REQUIRE((base && styled));
        const auto a = export_470(**base), b = export_470(**styled);
        REQUIRE((a && b));
        CHECK(b->bytes == a->bytes);
        CHECK(as_text(b->bytes).find("staveSharingChangeMinDistance") == loia::nullopt);
    }

    // Active mask styles are dropped with the owning score's identity.
    {
        auto doc = open_path(write470_sibling("ties.mscx"));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        master.mut_style().set(Sid::MASK_TIES, true);
        const auto expect_mask_loss = [](engrave::Document &doc, loia::StrView owner) {
            const auto out = export_470(doc);
            REQUIRE(out);
            CHECK(!as_text(out->bytes).contains("<maskTies>"));
            CHECK(loia::any_of(out->warnings.begin(), out->warnings.end(), [&](const auto &warning) {
                return warning.code == "B470_MASK_STYLE_DROPPED" && warning.message.contains("maskTies") && warning.object &&
                       warning.object->kind == "score" && warning.object->id == owner;
            }));
        };
        expect_mask_loss(**doc, master.eid().to_string());
        CHECK(master.style().style_b(Sid::MASK_TIES));

        auto ex_doc = open_path(write470_sibling("excerpts.mscx"));
        REQUIRE(ex_doc);
        auto *ex = master_of(**ex_doc).excerpts().front()->excerpt_score();
        ex->mut_style().set(Sid::MASK_TIES, true);
        expect_mask_loss(**ex_doc, ex->eid().to_string());
    }

    // Multiple unmapped styles deduplicate; dashBarWidth is neutral when matching barWidth.
    {
        auto src = read_text(write470_fixture());
        insert_before(src, "</voice>", "<BarLine><subtype>dashed</subtype></BarLine>");
        auto doc = g_engine->open(as_bytes(src));
        REQUIRE(doc);
        master_of(**doc).mut_style().set(Sid::DASH_BAR_DASH, Spatium(1.2));
        master_of(**doc).mut_style().set(Sid::DASH_BAR_GAP, Spatium(1.3));
        const auto res = export_470(**doc);
        REQUIRE(!res);
        REQUIRE(res.error().export_warnings.size() == 1u);
        CHECK(res.error().message.find("dashBarDash").has_value());
        CHECK(res.error().message.find("dashBarGap").has_value());

        const auto dash_score = [](loia::StrView ver, loia::StrView style_xml) {
            return loia::format(R"(<museScore version="{}"><Score><eid>A_A</eid><Division>480</Division><Style>{}</Style>
<Part id="1"><eid>P_P</eid><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff><Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><eid>C_C</eid><voice><Chord><eid>D_D</eid><durationType>whole</durationType><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<BarLine><subtype>dashed</subtype><eid>F_F</eid></BarLine></voice></Measure></Staff></Score></museScore>)",
                                ver, style_xml);
        };
        for (const auto &[ver, sxml] : loia::Array{loia::Pair{"4.70", "<barWidth>0.3</barWidth>"},
                                                   loia::Pair{"5.00", "<barWidth>0.3</barWidth><dashBarWidth>0.3</dashBarWidth>"}}) {
            auto d = g_engine->open(as_bytes(dash_score(ver, sxml)));
            REQUIRE(d);
            const auto out = export_470(**d);
            REQUIRE(out, "{}", ver);
            CHECK(as_text(out->bytes).find("dashBarWidth") == loia::nullopt);
            auto re = g_engine->open(out->bytes);
            REQUIRE(re);
            CHECK_NEAR(master_of(**re).style().style_s(Sid::BAR_WIDTH).val(), 0.3, 1e-9);
        }
        auto bad = g_engine->open(as_bytes(dash_score("5.00", "<barWidth>0.3</barWidth><dashBarWidth>0.4</dashBarWidth>")));
        REQUIRE(bad);
        expect_470_refused(**bad, "dashBarWidth");
    }
}

TEST("Export470/FeatureRefusalsAndDormantFieldHandling") {
    using namespace engrave::score;
    const auto tremolo_xml = [](loia::StrView subtype) {
        auto src = five_00_text(write470_sibling("ties.mscx"));
        const loia::String tag = subtype[0] == 'r' ? "TremoloSingleChord" : "TremoloTwoChord";
        insert_before(src, "<Note>",
                      loia::format("<{}><subtype>{}</subtype>{}</{}>", tag, subtype,
                                   subtype == "c16" ? "<StemDirection>up</StemDirection>" : "", tag));
        for (auto p = src.find("<Spanner"); p; p = src.find("<Spanner")) {
            const auto close = position_of(src, "</Spanner>", *p);
            erase_range(src, *p, close + 10 - *p);
        }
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
    const auto staff_change_xml = [](loia::StrView change, bool force_long) {
        auto src = connector_score(
            loia::format(
                R"({}<Measure><StaffTypeChange><eid>D_D</eid><StaffType group="pitched">{}</StaffType></StaffTypeChange><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)",
                k_rest_measure, change),
            loia::format("{}{}", k_rest_measure, k_rest_measure));
        if (force_long)
            src = replace_once(loia::move(src), "<StaffType group=\"pitched\"/>",
                               "<StaffType group=\"pitched\"><instrumentLabelVisibility>long</instrumentLabelVisibility></StaffType>");
        return src;
    };
    const auto lyric_xml = [](const char *policy, bool grand_auto) {
        auto src = connector_score(loia::format(
            R"(<Measure><voice><Chord><durationType>whole</durationType><Lyrics><eid>D_D</eid><centerBetweenStaves>{}</centerBetweenStaves><text>La</text></Lyrics><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>)",
            policy));
        if (grand_auto) insert_before(src, "<Part", "<Style><lyricsAutoCenterOnGrandStaff>1</lyricsAutoCenterOnGrandStaff></Style>");
        return src;
    };
    auto harmony_src = five_00_text(write470_fixture());
    insert_before(harmony_src, "<Chord>",
                  "<Harmony><excludeVerticalAlign>1</excludeVerticalAlign><harmonyInfo><root>14</root></harmonyInfo></Harmony>");
    auto mr_src = read_text(golden_file("layout_elements.mscx"));
    if (const auto ver = mr_src.find("version=\"4.70\"")) replace_range(mr_src, *ver, 14, "version=\"5.00\"");
    insert_at(mr_src, position_of(mr_src, "<MeasureRepeat>") + 15, "<measureRepeatNumberOffset>1</measureRepeatNumberOffset>");

    struct RefusalCase {
        loia::String label, xml, detail, object_id;
        bool single = true;
    };

    for (
        const auto &c : loia::Array{
            RefusalCase{"tremolo r128", tremolo_xml("r128"), "r128", ""},
            RefusalCase{"tremolo r256", tremolo_xml("r256"), "r256", ""},
            RefusalCase{"tremolo c128", tremolo_xml("c128"), "c128", ""},
            RefusalCase{"tremolo c256", tremolo_xml("c256"), "c256", ""},
            RefusalCase{"tremolo StemDirection", tremolo_xml("c16"), "TremoloTwoChord/StemDirection", ""},
            RefusalCase{
                "VBox/Image",
                connector_score(loia::format(R"(<VBox><Image><path>missing.png</path><eid>D_D</eid></Image></VBox>{})", k_rest_measure)),
                "VBox/Image", ""},
            RefusalCase{"nonconsecutive Beam/Fragment",
                        connector_score(R"(<Measure><voice><Beam><eid>D_D</eid><Fragment no="1"><y1>2</y1><y2>3</y2></Fragment></Beam>
<Chord><BeamMode>begin</BeamMode><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><BeamMode>end</BeamMode><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots></Rest></voice></Measure>)"),
                        "nonconsecutive Beam/Fragment", ""},
            RefusalCase{"Beam/Fragment@direction", frag_xml(false), "Beam/Fragment@direction", ""},
            RefusalCase{"TremoloTwoChord/Fragment@direction", frag_xml(true), "TremoloTwoChord/Fragment@direction", ""},
            RefusalCase{
                "ChordLine/o4 active",
                connector_score(R"(<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<ChordLine><subtype>1</subtype><straight>1</straight><o1 x="0" y="0"/><o2 x="0.5" y="1"/><o3 x="0.25" y="-1"/><o4 x="1" y="0"/></ChordLine></Chord></voice></Measure>)"),
                "ChordLine/o4", ""},
            RefusalCase{"Harmony/excludeVerticalAlign", loia::move(harmony_src), "Harmony/excludeVerticalAlign", ""},
            RefusalCase{"MeasureRepeat/measureRepeatNumberOffset", loia::move(mr_src), "MeasureRepeat/measureRepeatNumberOffset", ""},
            RefusalCase{"StaffTypeChange visibility",
                        staff_change_xml("<instrumentLabelVisibility>short</instrumentLabelVisibility>", false), "", "D_D"},
            RefusalCase{"StaffTypeChange StaffLabel", staff_change_xml("<StaffLabel><longName>Solo</longName></StaffLabel>", false), "",
                        "D_D"},
            RefusalCase{"StaffTypeChange reset AUTO", staff_change_xml("", true), "", "D_D"},
            RefusalCase{
                "PartialLyricsLine center on",
                connector_score(
                    R"(<Measure><voice><Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>61</pitch><tpc>21</tpc></Note></Chord></voice></Measure>)",
                    k_rest_measure,
                    R"(<PartialLyricsLine><eid>D_D</eid><track>0</track><startTick>0/1</startTick><ticks>1/2</ticks><centerBetweenStaves>on</centerBetweenStaves></PartialLyricsLine>)"),
                "PartialLyricsLine/centerBetweenStaves", ""},
            RefusalCase{"Lyrics center on", lyric_xml("on", false), "Lyrics/centerBetweenStaves", "", false},
            RefusalCase{"Lyrics center auto+grand", lyric_xml("auto", true), "Lyrics/centerBetweenStaves", "", false},
            RefusalCase{
                "TextLine/textSizeIsSpatiumDependent",
                connector_score(
                    k_rest_measure, k_rest_measure,
                    R"(<TextLine><eid>D_D</eid><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks><beginText>solo</beginText><textSizeIsSpatiumDependent>0</textSizeIsSpatiumDependent></TextLine>)"),
                "TextLine/textSizeIsSpatiumDependent", ""},
        }) {
        INFO("{}", c.label);
        auto doc = g_engine->open(as_bytes(c.xml));
        REQUIRE(doc, "{}", doc.error().message.c_str());
        // Isolate the feature refusal from the independent lyric stacking warning.
        master_of(**doc).mut_style().set(Sid::LYRICS_STACKING_ORDER, 0);
        expect_470_refused(**doc, c.detail, "B470_UNSUPPORTED_FEATURE", c.object_id, true, c.single);
    }

    // Dormant/accepted counterparts: ChordLine o4=0 stripped, PartialLyricsLine auto stripped, Lyrics off kept, Pedal spatium=0 kept.
    {
        auto doc = g_engine->open(
            as_bytes(connector_score(R"(<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<ChordLine><subtype>1</subtype><straight>1</straight><o1 x="0" y="0"/><o2 x="0.5" y="1"/><o3 x="0.25" y="-1"/><o4 x="0" y="0"/></ChordLine></Chord></voice></Measure>)")));
        loia::XmlDocument xml;
        REQUIRE((doc && export_470_parsed(**doc, xml)));
        const auto line = xml.find_descendant("ChordLine");
        CHECK(line.child("straight").text().as_bool());
        for (const auto *f : {"o1", "o2", "o3", "o4"}) CHECK(!line.child(f));
    }
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><voice><Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord><Chord><durationType>half</durationType><Note><pitch>61</pitch><tpc>21</tpc></Note></Chord></voice></Measure>)",
            k_rest_measure,
            R"(<PartialLyricsLine><eid>D_D</eid><track>0</track><startTick>0/1</startTick><ticks>1/2</ticks><centerBetweenStaves>auto</centerBetweenStaves></PartialLyricsLine>)")));
        loia::XmlDocument xml;
        REQUIRE(doc);
        master_of(**doc).mut_style().set(Sid::LYRICS_STACKING_ORDER, 0);
        REQUIRE(export_470_parsed(**doc, xml));
        CHECK(!(xml.find_descendant("PartialLyricsLine").child("centerBetweenStaves")));
    }
    {
        auto doc = g_engine->open(as_bytes(lyric_xml("off", false)));
        loia::XmlDocument xml;
        REQUIRE(doc);
        master_of(**doc).mut_style().set(Sid::LYRICS_STACKING_ORDER, 0);
        REQUIRE(export_470_parsed(**doc, xml));
        CHECK(xml.find_descendant("Lyrics").child("centerBetweenStaves").child_value() == loia::StrView("off"));
    }
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            k_rest_measure, k_rest_measure,
            R"(<Pedal><eid>D_D</eid><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks><beginText>Ped.</beginText><textSizeIsSpatiumDependent>0</textSizeIsSpatiumDependent></Pedal>)")));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        CHECK(xml.find_descendant("Pedal").child("textSizeIsSpatiumDependent").text().as_int(-1) == 0);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto *item = master_of(**re).eid_register()->item_from_eid(EID::from_std_string(loia::StrView("D_D")));
        REQUIRE((item && item->is_pedal()));
        CHECK(!item->get_property(Pid::TEXT_SIZE_SPATIUM_DEPENDENT).to_bool());
        CHECK(item->property_flags(Pid::TEXT_SIZE_SPATIUM_DEPENDENT) == PropertyFlags::UNSTYLED);
    }

    // Generated automation exports; authored automation point is refused.
    {
        auto doc = open_path(write470_fixture());
        REQUIRE(doc);
        auto &master = master_of(**doc);
        master.init_automation();
        CHECK(export_470(**doc));
        AutomationPoint pt;
        pt.value.out_value = normalize_tempo(BeatsPerSecond(3.0));
        auto edits = AutomationPointEdits::of(AutomationPointEdit{480, AutomationPointEdit::SetPoint{pt}});
        master.apply_automation_points(tempo_key, edits);
        expect_470_refused(**doc, "authored automation", "B470_UNSUPPORTED_FEATURE", master.eid().to_string());
    }
}

TEST("Export470/JianpuDowngradeAndRefusalRules") {
    using namespace engrave::score;
    const auto plain = five_00_text(write470_fixture());

    // Inactive Jianpu styles & inactive KeySig tonic produce byte-identical 4.70 output.
    {
        auto styled_src = read_text(write470_fixture());
        insert_before(
            styled_src, "</Style>",
            "<jianpuNumberFontFace>Edwin</jianpuNumberFontFace><jianpuNumberFontSize>12</jianpuNumberFontSize>"
            "<jianpuDiminutionBeamPlacement>0</jianpuDiminutionBeamPlacement><jianpuOctaveDotRadius>0.25</jianpuOctaveDotRadius>");
        const auto with_key = [&](loia::StrView tonic) {
            return replace_once(plain, "<TimeSig>",
                                loia::format("<KeySig><eid>M_M</eid><concertKey>-1</concertKey>{}</KeySig><TimeSig>", tonic).c_str());
        };

        struct PairCase {
            loia::String base_src, mod_src;
            const char *absent;
        };

        for (const auto &c : loia::Array{
                 PairCase{read_text(write470_fixture()), styled_src, "jianpu"},
                 PairCase{with_key(""), with_key("<jianpuTonicKey>D</jianpuTonicKey><jianpuTonicMode>dorian</jianpuTonicMode>"),
                          "jianpuTonicMode"},
             }) {
            auto a = g_engine->open(as_bytes(c.base_src)), b = g_engine->open(as_bytes(c.mod_src));
            REQUIRE((a && b));
            const auto out_a = export_470(**a), out_b = export_470(**b);
            REQUIRE((out_a && out_b));
            CHECK(out_b->warnings.empty());
            CHECK(out_b->bytes == out_a->bytes);
            CHECK(as_text(out_b->bytes).find(c.absent) == loia::nullopt);
        }
    }

    // Active Jianpu staves, staff type changes, custom KeySig numbering, and jianpu_number text style refs.
    {
        auto stc = duplicate_first_measure(plain);
        insert_at(
            stc, position_of(stc, "<Measure>", position_of(stc, "</Measure>")) + 9,
            "<StaffTypeChange><eid>M_M</eid><StaffType group=\"jianpu\"><name>jianpu</name><lines>0</lines></StaffType></StaffTypeChange>");
        const auto staff_text = [](loia::StrView s) {
            return loia::format("<StaffText><eid>ST_ST</eid><style>{}</style><text>1=C</text></StaffText>", s);
        };
        const auto excerpts = five_00_text(write470_sibling("excerpts.mscx"));
        const auto excerpt_text = [&](loia::StrView s) {
            loia::String t = excerpts;
            insert_at(t, position_of(t, "<Chord>", position_of(t, "<eid>v_v</eid>")), staff_text(s));
            return t;
        };
        const auto frets = [](loia::StrView s) {
            return loia::format("<fretUseTextStyle>1</fretUseTextStyle><fretTextStyle>{}</fretTextStyle>", s);
        };
        const auto guitar = [](loia::StrView init, loia::StrView chg) {
            const auto st = chg.empty() ? loia::String() :
                                          loia::format("<StaffTypeChange><eid>J_J</eid><StaffType "
                                                       "group=\"tablature\"><name>tab6StrCommon</name>{}</StaffType></StaffTypeChange>",
                                                       chg);
            return loia::format(R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Part id="1"><Staff><eid>B_B</eid><StaffType group="tablature"><name>tab6StrCommon</name>{}</StaffType></Staff>
<Instrument id="classical-guitar"><instrumentId>strings.guitar.nylon</instrumentId><StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData></Instrument></Part>
<Staff id="1"><Measure><eid>C_C</eid><voice><TimeSig><eid>D_D</eid><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><eid>E_E</eid><durationType>whole</durationType><Note><eid>F_F</eid><pitch>64</pitch><tpc>18</tpc><string>0</string><fret>0</fret></Note></Chord></voice></Measure>
<Measure><eid>G_G</eid>{}<voice><Chord><eid>H_H</eid><durationType>whole</durationType><Note><eid>I_I</eid><pitch>64</pitch><tpc>18</tpc><string>0</string><fret>0</fret></Note></Chord></voice></Measure></Staff></Score></museScore>)",
                                init, st);
        };

        struct Case {
            loia::String label, refused, control, detail;
        };

        for (const auto &c : loia::Array{
                 Case{"initial staff",
                      replace_once(replace_once(plain, "<StaffType group=\"pitched\">", "<StaffType group=\"jianpu\">"),
                                   "<name>stdNormal</name>", "<name>jianpu</name><lines>0</lines>"),
                      "", "Jianpu StaffType"},
                 Case{"staff type change", loia::move(stc), "", "Jianpu StaffType"},
                 Case{"keysig numbering",
                      replace_once(
                          plain, "<TimeSig>",
                          "<KeySig><eid>M_M</eid><concertKey>2</concertKey><jianpuNumbering>custom</jianpuNumbering><jianpuTonicKey>D</"
                          "jianpuTonicKey><jianpuTonicMode>dorian</jianpuTonicMode></KeySig><TimeSig>"),
                      "", "KeySig Jianpu numbering"},
                 Case{"master StaffText", replace_once(plain, "<Chord>", staff_text("jianpu_number") + "<Chord>"),
                      replace_once(plain, "<Chord>", staff_text("expression") + "<Chord>"), "StaffText/style jianpu_number"},
                 Case{"excerpt StaffText", excerpt_text("jianpu_number"), excerpt_text("expression"), "StaffText/style jianpu_number"},
                 Case{"tab staff", guitar(frets("jianpu_number"), ""), guitar(frets("tab_fret_number"), ""),
                      "StaffType/fretTextStyle jianpu_number"},
                 Case{"tab change", guitar(frets("tab_fret_number"), frets("jianpu_number")),
                      guitar(frets("tab_fret_number"), frets("tab_fret_number")), "StaffType/fretTextStyle jianpu_number"},
             }) {
            INFO("{}", c.label);
            auto doc = g_engine->open(as_bytes(c.refused));
            REQUIRE(doc, "{}", doc.error().message.c_str());
            expect_470_refused(**doc, c.detail);
            if (!c.control.empty()) {
                auto ok = g_engine->open(as_bytes(c.control));
                REQUIRE((ok && export_470(**ok)));
            }
        }
    }

    // Excerpt Jianpu style is ignored without a Jianpu staff and refused (naming excerpt) with one.
    {
        auto doc = open_path(write470_sibling("excerpts.mscx"));
        REQUIRE(doc);
        const auto before = export_470(**doc);
        auto *ex = master_of(**doc).excerpts().front()->excerpt_score();
        ex->mut_style().set(Sid::JIANPU_NUMBER_FONT_SIZE, 12.0);
        const auto after = export_470(**doc);
        REQUIRE((before && after));
        CHECK(after->bytes == before->bytes);
        ex->staff(0)->set_staff_type(Fraction(0, 1), *StaffType::preset(StaffTypes::JIANPU));
        const auto refused = export_470(**doc);
        REQUIRE(!refused);
        CHECK(refused.error().message.find("Jianpu StaffType").has_value());
        CHECK(refused.error().message.find("style jianpuNumberFontSize").has_value());
        CHECK(loia::any_of(refused.error().export_warnings.span(),
                           [&](const auto &w) { return w.object && w.object->id == ex->eid().to_string(); }));
    }
}

TEST("Export470/DroppedConstructWarningsAndPartIdentity") {
    using namespace engrave::score;
    // Page locks emit stable id..id warnings repeatedly without mutating source locks.
    {
        auto doc = g_engine->open(as_bytes(duplicate_first_measure(read_text(write470_fixture()))));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        auto *m1 = master.first_measure(), *m2 = m1->next_measure();
        const auto id1 = engrave::to_string(engrave::from_engine(m1->eid()));
        const auto id2 = engrave::to_string(engrave::from_engine(m2->eid()));
        RangeLock l1(m1, m1), l2(m2, m2);
        master.add_page_lock(l1);
        master.add_page_lock(l2);
        for (int pass = 0; pass < 2; ++pass) {
            const auto out = export_470(**doc, engrave::Format::MSCZ);
            REQUIRE(out);
            REQUIRE(out->warnings.size() == 2u);
            CHECK(out->warnings[0].code == "B470_PAGE_LOCK_DROPPED");
            CHECK(out->warnings[0].object->id == id1 + ".." + id1);
            CHECK(out->warnings[1].object->id == id2 + ".." + id2);
            CHECK(master.page_locks()->all_locks().size() == 2u);
        }
        master.remove_page_lock(l1);
        master.remove_page_lock(l2);
    }

    // StaveSharingLabel survives 5.00 roundtrip and drops with warnings in 4.70.
    {
        auto doc = open_path(write470_sibling("stave_labels.source.mscx"));
        REQUIRE(doc);
        auto saved = (*doc)->export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        for (const auto *v : {"<StaveSharingLabel>", "<eid>H_H</eid>", "<eid>I_I</eid>", "Players 1", "Players 2"})
            CHECK(as_text(*saved).find(v).has_value(), "{}", v);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        const auto downgraded = export_470(**reopened);
        REQUIRE(downgraded);
        REQUIRE(downgraded->warnings.size() == 2u);
        CHECK(as_text(downgraded->bytes).find("StaveSharingLabel") == loia::nullopt);
        CHECK(downgraded->warnings[0].code == "B470_STAVE_SHARING_LABEL_DROPPED");
        CHECK(downgraded->warnings[0].object->id == "H_H");
        CHECK(downgraded->warnings[1].object->id == "I_I");
    }

    // Shared parts drop maps/indicators/part EIDs while keeping numeric Part ids.
    {
        auto src = read_text(write470_sibling("shared_parts.source.mscx"));
        insert_before(
            src, "</SharedPart>",
            R"(<StaveSharingState tick="0/1"><trackMap origin="4" shared="0"/></StaveSharingState><StaveSharingState tick="1/2"><isReset>1</isReset></StaveSharingState>)");
        insert_at(src, position_of(src, "<voice>") + 7, "<StaveSharingChange/>");
        insert_before(src, "</Style>", "<staveSharingChangeMinDistance>1.25</staveSharingChangeMinDistance>");
        auto doc = g_engine->open(as_bytes(src));
        REQUIRE(doc);
        const auto out = export_470(**doc);
        REQUIRE(out);
        REQUIRE(out->warnings.size() == 2u);
        for (const auto &w : out->warnings) CHECK(w.code == "B470_SHARED_PART_DROPPED");
        const auto text = as_text(out->bytes);
        for (const auto *tag : {"StaveSharingState", "trackMap", "isReset", "StaveSharingChange", "staveSharingChangeMinDistance"})
            CHECK(text.find(tag) == loia::nullopt, "{}", tag);
        for (const auto *id : {"1", "2", "3", "4"}) CHECK(text.find(loia::String("<Part id=\"") + id + "\">").has_value());
        for (const auto *eid : {"P_P", "Q_Q", "R_R", "S_S"}) CHECK(text.find(loia::String("<eid>") + eid + "</eid>") == loia::nullopt);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        CHECK(master_of(**re).parts().size() == 4u);
    }

    // Instrument group names: four_flutes, InstrumentChange attribution, hidden separator cases.
    {
        auto flutes = open_path(write470_sibling("four_flutes.mscx"));
        REQUIRE(flutes);
        const auto out = export_470(**flutes);
        REQUIRE(out);
        REQUIRE(out->warnings.size() == 4u);
        for (const auto &w : out->warnings) CHECK(w.code == "B470_INSTRUMENT_GROUP_NAME_DROPPED");
        CHECK(!((*flutes)->export_score({.format = engrave::Format::MSCX, .native_version = "4.70"})));
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        CHECK(!master_of(**re).style().style_b(Sid::WINDS_NAME_BY_GROUP));

        const auto group_score = [](loia::StrView parts, loia::StrView staves) {
            return loia::format(
                R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division><Style><windsNameByGroup>1</windsNameByGroup></Style>{}{}</Score></museScore>)",
                parts, staves);
        };
        const auto flute_part = [](int id, const char *eid, const char *s_eid) {
            return loia::format(
                R"(<Part id="{}"><eid>{}</eid><Staff><eid>{}</eid><StaffType group="pitched"/></Staff><Instrument id="flute"><instrumentId>wind.flutes.flute</instrumentId><trackName>Flute</trackName></Instrument></Part>)",
                id, eid, s_eid);
        };
        const loia::String change_parts =
            R"(<Part id="1"><eid>P_P</eid><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff><Instrument id="oboe"><instrumentId>wind.reed.oboe</instrumentId><trackName>Oboe</trackName></Instrument></Part>)" +
            flute_part(2, "Q_Q", "C_C");
        const auto change_staves = [](loia::StrView label_xml) {
            return loia::format(
                R"(<Staff id="1"><Measure><voice><Rest><durationType>half</durationType></Rest><InstrumentChange><eid>D_D</eid><text>To flute</text><Instrument id="flute"><instrumentId>wind.flutes.flute</instrumentId>{}<trackName>Flute</trackName></Instrument></InstrumentChange><Rest><durationType>half</durationType></Rest></voice></Measure></Staff><Staff id="2">{}</Staff>)",
                label_xml, k_rest_measure);
        };
        const auto three_staves = loia::format("<Staff id=\"1\">{}</Staff><Staff id=\"2\">{}</Staff><Staff id=\"3\">{}</Staff>",
                                               k_rest_measure, k_rest_measure, k_rest_measure);

        struct GroupCase {
            loia::String label, xml;
            loia::Vec<loia::String> ids;
        };

        for (
            const auto &c : loia::Array{
                GroupCase{"InstrumentChange default", group_score(change_parts, change_staves("")),
                          loia::Vec<loia::String>::of("P_P", "Q_Q")},
                GroupCase{
                    "InstrumentChange custom",
                    group_score(change_parts,
                                change_staves("<InstrumentLabel><useCustomGroupName>1</useCustomGroupName><customNameLongGroup>Winds</"
                                              "customNameLongGroup></InstrumentLabel>")),
                    loia::Vec<loia::String>::of("P_P", "Q_Q")},
                GroupCase{
                    "hidden different instrument",
                    group_score(
                        flute_part(1, "P_P", "B_B") +
                            R"(<Part id="2"><eid>Q_Q</eid><Staff><eid>C_C</eid><StaffType group="pitched"/></Staff><show>0</show><Instrument id="oboe"><instrumentId>wind.reed.oboe</instrumentId></Instrument></Part>)" +
                            flute_part(3, "R_R", "D_D"),
                        three_staves),
                    {}},
                GroupCase{
                    "hidden custom group name",
                    group_score(
                        flute_part(1, "P_P", "B_B") +
                            R"(<Part id="2"><eid>Q_Q</eid><Staff><eid>C_C</eid><StaffType group="pitched"/></Staff><show>0</show><Instrument id="flute"><instrumentId>wind.flutes.flute</instrumentId><InstrumentLabel><useCustomGroupName>1</useCustomGroupName><customNameShortGroup>Solo</customNameShortGroup></InstrumentLabel></Instrument></Part>)" +
                            flute_part(3, "R_R", "D_D"),
                        three_staves),
                    loia::Vec<loia::String>::of("Q_Q")},
            }) {
            INFO("{}", c.label);
            auto doc = g_engine->open(as_bytes(c.xml));
            REQUIRE(doc);
            const auto res = export_470(**doc);
            REQUIRE(res, "{}", res.error().message.c_str());
            REQUIRE(res->warnings.size() == c.ids.size());
            for (loia::usize i = 0; i < c.ids.size(); ++i) {
                CHECK(res->warnings[i].code == "B470_INSTRUMENT_GROUP_NAME_DROPPED");
                REQUIRE(res->warnings[i].object);
                CHECK(res->warnings[i].object->kind == "part");
                CHECK(res->warnings[i].object->id == c.ids[i].c_str());
            }
        }
    }
}

TEST("Export470/TiesWarningIdentitiesAndAccidentals") {
    using namespace engrave::score;
    // Malformed warning identities fail with INVALID_ARGUMENT and never publish bytes.
    {
        auto doc = open_path(write470_fixture());
        REQUIRE(doc);
        const loia::Array<loia::Optional<engrave::ExportWarningObject>, 12> bad_ids{
            loia::nullopt,
            engrave::ExportWarningObject{"", "H_H"},
            engrave::ExportWarningObject{"tie", ""},
            engrave::ExportWarningObject{"tie", engrave::to_string(engrave::ElementId{~loia::u64{0}, ~loia::u64{0}})},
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
            REQUIRE(plan.refusal);
            CHECK(plan.refusal->code == ErrorCode::INVALID_ARGUMENT);
            engrave::write470::set_warning_identity_test_fault(loia::move(warning));
            const auto res = export_470(**doc);
            expect_code(res, ErrorCode::INVALID_ARGUMENT, "malformed warning id");
            CHECK(res.error().export_warnings.empty());
        }
        CHECK(export_470(**doc));
    }

    // Valid connections succeed; mismatched & hidden ties are refused.
    for (const auto *name : {"ties", "ties_paired_edit", "spanners", "brackets"}) {
        auto doc = open_path(write470_sibling(loia::format("{}.mscx", name)));
        REQUIRE(doc);
        const auto res = export_470(**doc);
        REQUIRE(res, "{}: {}", name, res.error().message.c_str());
        CHECK(res->warnings.empty());
    }
    for (const auto *name : {"ties_mismatched.mscx", "ties_hidden.mscx"}) {
        auto doc = open_path(write470_sibling(name));
        REQUIRE(doc);
        expect_470_refused(**doc, "", "B470_INVALID_TIE", "H_H", true);
    }

    // Missing tie EID falls back to start note, then deterministic locator when all EIDs are stripped.
    {
        auto doc = g_engine->open(as_bytes(replace_once(read_text(write470_sibling("ties_mismatched.mscx")), "<eid>H_H</eid>", "")));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        const auto resolved = engrave::resolve(master, *engrave::element_id_from_string("G_G"));
        REQUIRE(resolved);
        master.eid_register()->remove_item(to_note(resolved->object)->tie_for());
        const auto res = export_470(**doc);
        REQUIRE(!res);
        CHECK(res.error().export_warnings[0].object == (engrave::ExportWarningObject{"note", "G_G"}));
        for (auto *obj : engrave::document_objects(master))
            if (obj->eid().is_valid()) master.eid_register()->remove_item(obj);
        const auto first = export_470(**doc), second = export_470(**doc);
        REQUIRE(!first);
        REQUIRE(!second);
        CHECK(first.error().export_warnings[0].object == second.error().export_warnings[0].object);
        CHECK(first.error().export_warnings[0].object->id == "locator:score:0/measure:0/tick:0/track:0/note:0/tieFor");
    }

    // Hidden excerpt & master staves are both checked; standalone excerpt ignores master mismatches.
    {
        auto doc = open_path(write470_sibling("excerpts.mscx"));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        loia::Vec<Tie *> ties;
        for (auto *obj : engrave::document_objects(master)) {
            if (obj->is_note()) {
                if (auto *tie = to_note(obj)->tie_for(); tie && tie->end_note()) {
                    ties.push_back(tie);
                    if (tie->start_note()->score() == &master) tie->end_note()->set_pitch(tie->start_note()->pitch() + 2);
                }
            }
        }
        REQUIRE(ties.size() == 4u);
        const auto outline = (*doc)->outline();
        REQUIRE((outline && !outline->excerpts.empty()));
        REQUIRE(export_470(**doc, engrave::Format::MSCX, engrave::ScoreSel{outline->excerpts.front().id}));
        for (auto *tie : ties) {
            tie->end_note()->set_pitch(tie->start_note()->pitch() + 2);
            tie->start_note()->staff()->set_visible(false);
        }
        const auto res = export_470(**doc);
        REQUIRE(!res);
        REQUIRE(res.error().export_warnings.size() == ties.size());
        for (const auto &w : res.error().export_warnings) CHECK(w.code == "B470_INVALID_TIE");
    }

    // One-ended pitch edit refused; paired sharp edit & user/courtesy accidentals roundtrip.
    {
        auto doc = open_path(write470_sibling("ties.mscx"));
        REQUIRE(doc);
        const auto first = *engrave::element_id_from_string("G_G"), last = *engrave::element_id_from_string("J_J");
        REQUIRE((*doc)->edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{first, 62, 16})}));
        expect_470_refused(**doc, "", "B470_INVALID_TIE");
        REQUIRE((*doc)->edit({loia::Vec<engrave::Op>::of(engrave::SetPitch{first, 73, 21}, engrave::SetPitch{last, 73, 21})}));
        const auto out = export_470(**doc);
        REQUIRE(out);
        CHECK(as_text(out->bytes).find("<subtype>accidentalSharp</subtype>").has_value());
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        auto *reg = master_of(**re).eid_register();
        auto *s = to_note(reg->item_from_eid(engrave::to_engine(first))), *e = to_note(reg->item_from_eid(engrave::to_engine(last)));
        REQUIRE((s && e && s->accidental() && e->tie_back()));
        CHECK(s->accidental()->accidental_type() == AccidentalType::SHARP);
        CHECK(e->tie_back()->start_note() == s);

        auto acc_src = read_text(write470_sibling("ties.mscx"));
        for (const auto &[id, acc] :
             loia::Array{loia::Pair{"G_G", "<Accidental><role>1</role><subtype>sharp</subtype></Accidental>"},
                         loia::Pair{"J_J", "<Accidental><role>1</role><subtype>sharp</subtype><bracket>1</bracket></Accidental>"}}) {
            const auto p = position_of(acc_src, "<pitch>60</pitch>", position_of(acc_src, loia::format("<eid>{}</eid>", id)));
            replace_range(acc_src, p, 17, loia::String(acc) + "<pitch>61</pitch>");
            replace_range(acc_src, position_of(acc_src, "<tpc>14</tpc>", p), 13, "<tpc>21</tpc>");
        }
        auto acc_doc = g_engine->open(as_bytes(acc_src));
        REQUIRE(acc_doc);
        const auto acc_out = export_470(**acc_doc);
        REQUIRE(acc_out);
        auto acc_re = g_engine->open(acc_out->bytes);
        REQUIRE(acc_re);
        auto *r2 = master_of(**acc_re).eid_register();
        const auto *s2 = to_note(r2->item_from_eid(EID::from_std_string(loia::StrView("G_G"))));
        const auto *e2 = to_note(r2->item_from_eid(EID::from_std_string(loia::StrView("J_J"))));
        REQUIRE((s2 && e2 && s2->accidental() && e2->accidental()));
        CHECK(s2->accidental()->role() == AccidentalRole::USER);
        CHECK((static_cast<int>(s2->accidental()->bracket())) == 0);
        CHECK((static_cast<int>(e2->accidental()->bracket())) == 1);
    }

    // Mismatched note connector endpoints are rejected.
    for (const auto *mutation : {"missing start", "foreign end", "wrong receiver"}) {
        INFO("{}", mutation);
        auto doc = open_path(write470_sibling("staff_type_change_tie.mscx"));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        const auto note = [&](loia::StrView id) { return to_note(master.eid_register()->item_from_eid(EID::from_std_string(id))); };
        auto *start = note("C_C"), *end = note("E_E"), *other = note("F_F");
        REQUIRE((start && end && other));
        auto *tie = start->tie_for_non_partial();
        const int orig_pitch = other->pitch();
        if (loia::StrView(mutation) == "missing start")
            tie->set_start_element(nullptr);
        else if (loia::StrView(mutation) == "foreign end") {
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

TEST("Export470/ParenthesisGroupsOrdinalsAndAliasCycles") {
    using namespace engrave::score;
    const auto eid = [](loia::StrView id) { return EID::from_std_string(id); };

    // Duplicate ghost-note groups merge & rebase both linked parenthesis EIDs.
    {
        auto doc = open_path(golden_file("ghost_note.mscx"));
        REQUIRE(doc);
        const auto plan = write::build_write470_plan(master_of(**doc));
        REQUIRE(!plan.refusal);
        const auto &aliases = plan.scores.at(&master_of(**doc)).parenthesis_aliases;
        CHECK(aliases.at(eid("H8nahz86XqJ_Ys2trOYZj5I")) == eid("xuRxhYhEgwC_JMh0LQIeg2P"));
        CHECK(aliases.at(eid("iEjnNoEEXWC_5VNFDO4DGYE")) == eid("elgMPb24DwF_uHOs8mN13FO"));
        loia::XmlDocument xml;
        REQUIRE(export_470_parsed(**doc, xml));
        const auto groups = xml.find_descendants("NoteParenGroup");
        REQUIRE(groups.size() == 2u);
        const auto left = groups[0].child("Parenthesis"), right = left.next_sibling("Parenthesis");
        CHECK(left.child_value("eid") == loia::StrView("xuRxhYhEgwC_JMh0LQIeg2P"));
        CHECK(right.child_value("eid") == loia::StrView("elgMPb24DwF_uHOs8mN13FO"));
        const auto linked = groups[1].child("Parenthesis");
        CHECK(linked.child_value("linkedTo") == left.child_value("eid"));
        CHECK(linked.next_sibling("Parenthesis").child_value("linkedTo") == right.child_value("eid"));
    }

    // Overlapping NoteParenGroups sharing a note are refused.
    {
        auto doc = g_engine->open(as_bytes(connector_score(R"(<Measure><voice><Chord><durationType>whole</durationType>
<Note><eid>D_D</eid><pitch>60</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>64</pitch><tpc>18</tpc></Note>
<NoteParenGroup><Notes><NoteEID>D_D</NoteEID></Notes></NoteParenGroup>
<NoteParenGroup><Notes><NoteEID>E_E</NoteEID><NoteEID>D_D</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)")));
        REQUIRE(doc);
        expect_470_refused(**doc, "overlapping NoteParenGroups");
    }

    // Legacy unison (pitched), percussion, and StaffTypeChange note ordering.
    constexpr loia::StrView k_two_drums =
        R"(<Drum pitch="36"><head>normal</head><line>7</line></Drum><Drum pitch="42"><head>cross</head><line>-1</line></Drum>)";
    for (const bool drums : {false, true}) {
        const loia::String body =
            "<Measure><voice><Chord><durationType>whole</durationType>" +
            loia::String(
                drums ?
                    "<Note><eid>D_D</eid><pitch>36</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>42</pitch><tpc>20</tpc></Note>" :
                    "<Note><eid>D_D</eid><pitch>60</pitch><tpc>14</tpc></Note><Note><eid>F_F</eid><pitch>60</pitch><tpc>14</tpc></"
                    "Note><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note>") +
            "<NoteParenGroup><Notes><NoteEID>E_E</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>";
        auto doc = g_engine->open(as_bytes(drums ? percussion_score(body, k_two_drums) : connector_score(body)));
        loia::XmlDocument xml;
        REQUIRE((doc && export_470_parsed(**doc, xml)));
        CHECK(xml.find_descendant("NoteParenGroup").child("Notes").child("NoteIdx").text().as_int(-1) == (drums ? 1 : 2));
    }

    // Percussion unisons with incoming partial ties (unambiguous -> NoteIdx 0; ambiguous -> refused).
    for (const bool ambiguous : {false, true}) {
        auto doc = g_engine->open(as_bytes(percussion_score(
            R"(<Measure><voice><Chord><durationType>whole</durationType><Note><eid>D_D</eid><pitch>36</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>36</pitch><tpc>14</tpc></Note><NoteParenGroup><Notes><NoteEID>E_E</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)",
            R"(<Drum pitch="36"><head>normal</head><line>7</line></Drum>)")));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        const loia::Vec<loia::StrView> ids = ambiguous ? loia::Vec<loia::StrView>::of("D_D", "E_E") : loia::Vec<loia::StrView>::of("E_E");
        for (const loia::StrView id : ids) {
            auto *note = to_note(master.eid_register()->item_from_eid(eid(id)));
            REQUIRE(note);
            auto *pt = Factory::create_partial_tie(note);
            pt->set_partial_spanner_direction(PartialSpannerDirection::INCOMING);
            pt->set_end_note(note);
            note->add(pt);
            loia::ignore = pt->assign_new_eid();
        }
        if (ambiguous) {
            expect_470_refused(**doc, "percussion unisons with ambiguous incoming ties");
        } else {
            loia::XmlDocument xml;
            REQUIRE(export_470_parsed(**doc, xml));
            REQUIRE(find_by_eid(xml, "Note", "E_E").find_child([](loia::XmlNode n) {
                return n.name() == "PartialTie" && n.child_value("partialSpannerDirection") == "incoming";
            }));
            CHECK(xml.find_descendant("NoteParenGroup").child("Notes").child("NoteIdx").text().as_int(-1) == 0);
        }
    }

    // Percussion full tie endpoints (incoming vs outgoing).
    for (const bool incoming : {false, true}) {
        auto doc = open_path(write470_sibling(incoming ? "percussion_paren_incoming_tie.mscx" : "percussion_paren_outgoing_tie.mscx"));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        CHECK(xml.find_descendant("NoteParenGroup").child("Notes").child("NoteIdx").text().as_int(-1) == (incoming ? 0 : 1));
        CHECK(find_child_with_attr(find_by_eid(xml, "Note", "D_D"), "Spanner", "type", "Tie")
                  .child("next")
                  .child("location")
                  .child("notes")
                  .text()
                  .as_int() == (incoming ? 1 : -1));
        CHECK(find_child_with_attr(find_by_eid(xml, "Note", "F_F"), "Spanner", "type", "Tie")
                  .child("prev")
                  .child("location")
                  .child("notes")
                  .text()
                  .as_int() == (incoming ? -1 : 1));
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *s = to_note(reg->item_from_eid(eid("D_D"))), *o = to_note(reg->item_from_eid(eid("E_E"))),
                   *e = to_note(reg->item_from_eid(eid("F_F")));
        REQUIRE((s && o && e && s->tie_for()));
        CHECK(s->tie_for()->end_note() == e);
        CHECK((s->parenthesis_info() != nullptr) == !incoming);
        CHECK((o->parenthesis_info() != nullptr) == incoming);
    }

    // Initial staff type across StaffTypeChange governs parenthesis ordinals.
    for (const bool starts_percussion : {false, true}) {
        auto doc = g_engine->open(as_bytes(percussion_score(
            loia::format(
                R"({}<Measure><StaffTypeChange><StaffType group="{}"/></StaffTypeChange><voice><Chord><durationType>whole</durationType><Note><eid>D_D</eid><pitch>36</pitch><tpc>14</tpc></Note><Note><eid>E_E</eid><pitch>42</pitch><tpc>20</tpc></Note><NoteParenGroup><Notes><NoteEID>E_E</NoteEID></Notes></NoteParenGroup></Chord></voice></Measure>)",
                k_rest_measure, starts_percussion ? "pitched" : "percussion"),
            R"(<Drum pitch="36"><name>Bass Drum</name><head>normal</head><line>-1</line></Drum><Drum pitch="42"><name>Hi-Hat</name><head>cross</head><line>7</line></Drum>)",
            starts_percussion)));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        CHECK(xml.find_descendant("NoteParenGroup").child("Notes").child("NoteIdx").text().as_int(-1) == (starts_percussion ? 0 : 1));
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *plain = to_note(reg->item_from_eid(eid("D_D")));
        const auto *paren = to_note(reg->item_from_eid(eid("E_E")));
        REQUIRE((plain && paren));
        CHECK(!plain->parenthesis_info());
        CHECK(paren->parenthesis_info());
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
        REQUIRE(doc);
        const auto plan = write::build_write470_plan(master_of(**doc));
        REQUIRE(!plan.refusal);
        const auto &aliases = plan.scores.at(&master_of(**doc)).parenthesis_aliases;
        CHECK(aliases.at(eid("P_B")) == eid("P_A"));
        if (cycle)
            CHECK(aliases.find(eid("P_A")) == aliases.end());
        else
            CHECK(aliases.at(eid("P_C")) == eid("P_A"));
        loia::XmlDocument xml;
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        if (cycle) {
            const auto groups = xml.find_descendants("NoteParenGroup");
            REQUIRE(groups.size() == 2u);
            CHECK(groups[0].child("Parenthesis").child_value("eid") == loia::StrView("P_A"));
            CHECK(groups[1].child("Parenthesis").child_value("linkedTo") == loia::StrView("P_A"));
        }
        REQUIRE(g_engine->open(out->bytes));
    }
}

TEST("Export470/CustomChordListAndArchiveSidecar") {
    using namespace engrave::score;
    const auto read_sidecar = [](const engrave::ExportOutput &archive) {
        auto bytes = archive.bytes;
        auto buf = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::READ_ONLY, &bytes);
        return engrave::base::ZipReader(&buf).file_data("chordlist.xml");
    };

    // 5.00 sidecar + 4.70 inline MSCX and MSCZ sidecar roundtrip + preset collision.
    {
        auto doc = open_path(write470_sibling("custom_chordlist.mscx"));
        REQUIRE(doc);
        const auto cur = (*doc)->export_score_with_warnings({.format = engrave::Format::MSCZ, .native_version = "5.00"});
        REQUIRE(cur);
        loia::XmlDocument cur_xml;
        const auto cur_sidecar = read_sidecar(*cur);
        REQUIRE(cur_xml.load(loia::Span<const loia::u8>(cur_sidecar.data(), cur_sidecar.size())));
        CHECK(cur_xml.child("museScore").attribute("version").value() == loia::StrView("5.00"));
        CHECK(cur_xml.child("museScore")
                  .find_child([](loia::XmlNode n) { return n.name() == "token" && n.child_value("name") == "engraveAccidental"; })
                  .attribute("class")
                  .value() == loia::StrView("accidental"));

        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            const auto out = export_470(**doc, format);
            REQUIRE(out);
            CHECK(out->warnings.empty());
            loia::XmlDocument xml;
            loia::XmlNode root;
            if (format == engrave::Format::MSCX) {
                REQUIRE(parse_export(xml, *out));
                root = xml.child("museScore").child("Score").child("Style").child("ChordList");
            } else {
                const auto sc = read_sidecar(*out);
                REQUIRE(xml.load(loia::Span<const loia::u8>(sc.data(), sc.size())));
                root = xml.child("museScore");
                CHECK(root.attribute("version").value() == loia::StrView("4.70"));
            }
            REQUIRE(root);
            CHECK(root.child("renderRoot").child_value() == loia::StrView(":n :a"));
            CHECK(root.find_node([](loia::XmlNode n) {
                          return n.name() == "sym" && n.parent().name() == "font" && n.attribute("name").value() == "diamond";
                      })
                      .attribute("value")
                      .value() == loia::StrView("◇"));
            CHECK(root.find_child([](loia::XmlNode n) {
                          return n.name() == "font" && static_cast<bool>(find_child_with_attr(n, "sym", "name", "engraveAccidentalGlyph"));
                      })
                      .attribute("family")
                      .value() == loia::StrView(format == engrave::Format::MSCX ? "ScoreText" : "Leland Text"));
            CHECK(find_child_with_attr(root, "chord", "id", "801").child("name").child_value() == loia::StrView("altDiamond"));
            auto re = g_engine->open(out->bytes, {.format = format});
            REQUIRE(re);
            const auto &list = *master_of(**re).chord_list();
            CHECK(list.custom_chord_list());
            CHECK_NEAR(list.nominal_adjust(), 0.125, 1e-9);
            CHECK(list.symbol("diamond").value == "◇");
            CHECK(list.fonts[static_cast<loia::usize>(list.symbol("engraveAccidentalGlyph").font_idx)].family == "Leland Text");
            REQUIRE(list.description(801));
            CHECK(list.description(801)->names.front() == "altDiamond");
        }

        // Stock preset omissions refused inline MSCX, allowed in MSCZ sidecar.
        const auto base = export_470(**doc, engrave::Format::MSCZ);
        REQUIRE(base);
        const auto orig_sidecar = read_sidecar(*base);
        const auto find_preset = [](const loia::XmlDocument &doc, int kind) -> loia::XmlNode {
            const auto ms = doc.child("museScore");
            if (kind == 0) {
                for (auto font : ms.children("font")) {
                    if (auto sym = find_child_with_attr(font, "sym", "name", "triangle")) return sym;
                }
                return {};
            }
            if (kind == 1) {
                return ms.find_child([](loia::XmlNode n) {
                    return n.name() == "token" && n.attribute("class").value() == "accidental" && n.child_value("name") == "#";
                });
            }
            return find_child_with_attr(ms, "font", "class", "type");
        };
        constexpr loia::StrView preset_labels[] = {
            "/museScore/font/sym[@name='triangle']",
            "/museScore/token[@class='accidental'][name='#']",
            "/museScore/font[@class='type']",
        };
        for (int kind = 0; kind < 3; ++kind) {
            INFO("{}", preset_labels[kind]);
            loia::XmlDocument xml;
            REQUIRE(xml.load(loia::Span<const loia::u8>(orig_sidecar.data(), orig_sidecar.size())));
            const auto node = find_preset(xml, kind);
            REQUIRE(node.parent().remove_child(node));
            auto bytes = as_bytes(save_xml(xml));
            auto buf = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::READ_ONLY, &bytes);
            auto &list = *master_of(**doc).chord_list();
            list.unload();
            REQUIRE(list.read(&buf));
            expect_470_refused(**doc, "inline custom chord list");
            const auto arch = export_470(**doc, engrave::Format::MSCZ);
            REQUIRE(arch);
            const auto sc = read_sidecar(*arch);
            REQUIRE(xml.load(loia::Span<const loia::u8>(sc.data(), sc.size())));
            CHECK(!find_preset(xml, kind));
            REQUIRE(g_engine->open(arch->bytes, {.format = engrave::Format::MSCZ}));
        }
    }

    // Preset collision (inline refused / MSCZ ok), unserializable action, and fonts-without-descriptions.
    {
        auto doc = open_path(write470_sibling("custom_chordlist.mscx"));
        REQUIRE(doc);
        auto &list = *master_of(**doc).chord_list();
        const auto tok = loia::find_if(list.chord_token_list.begin(), list.chord_token_list.end(), [](const auto &e) {
            return e.token_class == ChordTokenClass::ACCIDENTAL && engrave::base::contains(e.names, loia::String("#"));
        });
        REQUIRE(tok != list.chord_token_list.end());
        tok->render_list = loia::Vec<RenderAction>::of(RenderAction::set("diamond"));
        expect_470_refused(**doc, "conflicting with the 4.7.6 preset");
        const auto arch = export_470(**doc, engrave::Format::MSCZ);
        REQUIRE(arch);
        auto re = g_engine->open(arch->bytes, {.format = engrave::Format::MSCZ});
        REQUIRE(re);
        CHECK((master_of(**re).chord_list()->token("#", ChordTokenClass::ACCIDENTAL).render_list.front().as<RenderActionSet>().text()) ==
              "diamond");

        auto doc2 = open_path(write470_sibling("custom_chordlist.mscx"));
        REQUIRE(doc2);
        master_of(**doc2).chord_list()->at(801)->render_list.push_back(RenderAction::move_text_width("diamond"));
        expect_470_refused(**doc2, "custom chord list");

        loia::XmlDocument xml;
        REQUIRE(xml.load(read_text(write470_sibling("custom_chordlist.mscx"))));
        const auto score = xml.child("museScore").child("Score");
        auto chords = score.child("Style").child("ChordList");
        chords.remove_children();
        constexpr loia::StrView font = R"(<font family="Edwin"><sym name="diamond" value="◇"/></font>)";
        REQUIRE(chords.append_buffer(font));
        score.child("Staff").child("Measure").child("voice").remove_child("Harmony");
        auto doc3 = g_engine->open(as_bytes(save_xml(xml)));
        REQUIRE((doc3 && master_of(**doc3).chord_list()->empty()));
        const auto out = export_470(**doc3);
        REQUIRE(out);
        auto re3 = g_engine->open(out->bytes);
        REQUIRE(re3);
        const auto &reloaded = *master_of(**re3).chord_list();
        CHECK(reloaded.custom_chord_list());
        CHECK(reloaded.fonts[static_cast<loia::usize>(reloaded.symbol("diamond").font_idx)].family == "Edwin");
    }
}

TEST("Export470/NotationTemplatesBraceColorAndExcerptTracklists") {
    using namespace engrave::score;
    // Blank grand staff Piano template preserves brace, bass clef, and semantic dump.
    {
        auto doc = g_engine->create_document({.template_id = "Piano"});
        REQUIRE(doc);
        const auto out = export_470(**doc);
        REQUIRE(out);
        for (const auto *f : {"<bracket type=\"1\" span=\"2\" col=\"0\" visible=\"1\"", "<defaultClef>F</defaultClef>",
                              "<durationType>measure</durationType>"})
            CHECK(as_text(out->bytes).find(f).has_value(), "{}", f);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        CHECK(master_of(**re).staff(0)->default_clef_type().concert_clef == ClefType::G);
        CHECK(master_of(**re).staff(1)->default_clef_type().concert_clef == ClefType::F);
        const auto exp = engrave::runtime::semantic_dump(&master_of(**doc)), act = engrave::runtime::semantic_dump(&master_of(**re));
        for (const char *k : {"parts", "measures", "events"})
            CHECK(engrave::runtime::json_equal(engrave::runtime::json_at(act, k), engrave::runtime::json_at(exp, k)), "{}", k);
    }

    // Common notation & Harmony rootCase/bassCase cases.
    {
        auto src = five_00_text(write470_fixture());
        insert_before(src, "</Style>", "<lyricsStackingOrder>0</lyricsStackingOrder>");
        insert_before(src, "<Part ", R"(<Order id="custom"><name>Test order</name></Order>)");
        insert_before(src, "<Measure>", "<VBox><height>10</height><Text><style>title</style><text>Title</text></Text></VBox>");
        insert_before(src, "<TimeSig>", "<KeySig><concertKey>-1</concertKey></KeySig>");
        const auto c0 = position_of(src, "<Chord>"), c1 = position_of(src, "</Chord>") + 8;
        replace_range(
            src, c0, c1 - c0,
            R"(<Harmony><rootCase>auto</rootCase><bassCase>capital</bassCase><harmonyInfo><root>15</root><bass>14</bass></harmonyInfo></Harmony>
<Dynamic><subtype>mf</subtype></Dynamic><Tempo><tempo>1.5</tempo><text>Andante</text></Tempo>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Articulation><subtype>articStaccatoAbove</subtype></Articulation><Lyrics><text>word</text><centerBetweenStaves>off</centerBetweenStaves></Lyrics><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord><endTuplet/>
<Harmony><rootCase>lower</rootCase><bassCase>upper</bassCase><harmonyInfo><root>14</root><bass>15</bass></harmonyInfo></Harmony><Rest><durationType>half</durationType><dots>1</dots></Rest>)");
        auto doc = g_engine->open(as_bytes(src));
        REQUIRE(doc);
        const auto out = export_470(**doc);
        REQUIRE(out);
        for (const char *f : {"<Order id=\"custom\"", "<VBox>", "<concertKey>-1</concertKey>", "<Tuplet>", "<endTuplet", "<Dynamic>",
                              "<tempo>1.5</tempo>", "<Articulation>", "<centerBetweenStaves>off</centerBetweenStaves>",
                              "<rootCase>-1</rootCase>", "<rootCase>1</rootCase>", "<bassCase>2</bassCase>"})
            CHECK(as_text(out->bytes).find(f).has_value(), "{}", f);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        loia::Vec<NoteCaseType> roots, basses;
        for (const auto *item : engrave::document_objects(master_of(**re))) {
            if (!item->is_harmony()) continue;
            const auto *h = static_cast<const Harmony *>(item);
            roots.push_back(h->root_case());
            basses.push_back(h->bass_case());
        }
        using enum NoteCaseType;
        CHECK(roots == (loia::Vec<NoteCaseType>::of(AUTO, LOWER)));
        CHECK(basses == (loia::Vec<NoteCaseType>::of(CAPITAL, UPPER)));
    }

    // Authored brace color (RGB and ARGB) roundtrips.
    for (const auto &[color, alpha] : {loia::Pair{"#234567", 0xff}, loia::Pair{"#80234567", 0x80}}) {
        auto src = replace_once(connector_score(k_rest_measure), "version=\"5.00\"", "version=\"4.70\"");
        insert_before(src, "</Staff>", loia::format(R"(<bracket type="1" span="2" col="0" visible="1" color="{}"/>)", color));
        auto doc = g_engine->open(as_bytes(src));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        CHECK(xml.find_node([](loia::XmlNode n) {
                     return n.name() == "bracket" && n.parent().name() == "Staff" && n.parent().parent().name() == "Part" &&
                            n.attribute("type").value() == "1" && n.attribute("span").value() == "2";
                 })
                  .attribute("color")
                  .value() == loia::StrView(color));
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto &brackets = master_of(**re).brackets(0);
        REQUIRE(!brackets.empty());
        REQUIRE(brackets.front());
        const auto c = brackets.front()->color();
        CHECK(c.red() == 0x23);
        CHECK(c.green() == 0x45);
        CHECK(c.blue() == 0x67);
        CHECK(c.alpha() == alpha);
    }

    // Attached excerpt tracklists: invalid embedded tracklist refused on master (allowed standalone); valid full-staff roundtrips.
    {
        auto bad = open_path(write470_sibling("attached_tracklists.mscx"));
        REQUIRE(bad);
        expect_470_refused(**bad, "Tracklist", "B470_UNSUPPORTED_FEATURE", "I_I", true);
        const auto *lower = master_of(**bad).excerpts().back()->excerpt_score();
        const auto standalone = write::build_write470_plan(*lower);
        REQUIRE(!standalone.refusal);
        CHECK(standalone.scores.at(lower).legacy_excerpt_tracks.empty());

        loia::XmlDocument xml;
        REQUIRE(xml.load(read_text(write470_sibling("attached_tracklists.mscx"))));
        use_full_staff_in_lower_excerpt(xml.child("museScore").child("Score"));
        auto doc = g_engine->open(as_bytes(save_xml(xml)));
        REQUIRE(doc);
        const auto out = export_470(**doc);
        REQUIRE(out);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto &excerpts = master_of(**re).excerpts();
        REQUIRE(excerpts.size() == 2u);

        struct Check {
            unsigned idx;
            const char *eid, *name;
            double dist;
        };

        for (const auto &c : {Check{0u, "F_F", "Upper winds", 7.25}, Check{1u, "I_I", "Lower winds", 8.5}}) {
            auto *ex = excerpts[c.idx];
            CHECK(ex->name() == c.name);
            CHECK(ex->initial_part_id().to_uint64() == c.idx + 1);
            CHECK(ex->excerpt_score()->eid().to_string() == c.eid);
            CHECK_NEAR(ex->excerpt_score()->style().style_v(Sid::STAFF_DISTANCE).value<Spatium>().val(), c.dist, 1e-9);
            const TracksMap expected = c.idx == 0 ? TracksMap{{{1u, 0}}} : TracksMap{{{4, 0}, {5, 1}, {6, 2}, {7, 3}}};
            CHECK(ex->tracks_mapping() == expected);
        }
    }
}

TEST("Export470/ReconstructsCrossMeasureStaffVoiceGraceAndUnisonEndpoints") {
    using namespace engrave::score;
    auto doc = g_engine->open(as_bytes(connector_score(
        R"(<Measure><voice><Chord><eid>D_D</eid><acciaccatura/><durationType>eighth</durationType><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><eid>F_F</eid><durationType>whole</durationType><Note><eid>G_G</eid><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)",
        R"(<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice><voice><Chord><eid>H_H</eid><durationType>whole</durationType>
<Note><eid>I_I</eid><pitch>60</pitch><tpc>14</tpc><Tie><eid>K_K</eid><startElement>E_E</startElement><endElement>I_I</endElement><track>0</track></Tie></Note>
<Note><eid>J_J</eid><pitch>60</pitch><tpc>14</tpc></Note><Note><eid>L_L</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>)",
        R"(<Slur><eid>M_M</eid><startElement>F_F</startElement><endElement>H_H</endElement><track>0</track></Slur>)")));
    REQUIRE(doc);
    auto *target = to_note(master_of(**doc).eid_register()->item_from_eid(EID::from_std_string(loia::StrView("I_I"))));
    REQUIRE(target);
    auto &unisons = target->chord()->mut_note_ids();
    REQUIRE(unisons.size() == 3u);
    auto *found = loia::find(unisons.begin(), unisons.end(), EngravingObject::dom_handle(target));
    REQUIRE(found != unisons.end());
    loia::swap(*found, unisons[1]);
    loia::XmlDocument xml;
    const auto legacy = export_470_parsed(**doc, xml);
    REQUIRE(legacy, "{}", legacy.error().message.c_str());
    const auto tie = find_child_with_attr(find_by_eid(xml, "Note", "E_E"), "Spanner", "type", "Tie").child("next").child("location");
    REQUIRE(tie);
    CHECK(tie.child("staves").text().as_int() == 1);
    CHECK(tie.child("voices").text().as_int() == 1);
    CHECK(tie.child("measures").text().as_int() == 1);
    CHECK(tie.child("notes").text().as_int() == 2);
    const auto rev = find_child_with_attr(find_by_eid(xml, "Note", "I_I"), "Spanner", "type", "Tie").child("prev").child("location");
    CHECK(rev.child("grace").text().as_int(-1) == 0);
    CHECK(rev.child("notes").text().as_int() == -2);
    const auto slur = find_child_with_attr(find_by_eid(xml, "Chord", "F_F"), "Spanner", "type", "Slur").child("next").child("location");
    CHECK(slur.child("staves").text().as_int() == 1);
    CHECK(slur.child("voices").text().as_int() == 1);
    CHECK(slur.child("measures").text().as_int() == 1);
    auto re = g_engine->open(legacy->bytes);
    REQUIRE(re);
    const auto *reg = master_of(**re).eid_register();
    const auto *end = to_note(reg->item_from_eid(EID::from_std_string(loia::StrView("I_I"))));
    REQUIRE((end && end->tie_back_non_partial()));
    CHECK(end->tie_back_non_partial()->start_note()->eid().to_string() == "E_E");
    const auto *span = to_slur(reg->item_from_eid(EID::from_std_string(loia::StrView("M_M"))));
    REQUIRE((span && span->end_element()));
    CHECK(span->end_element()->eid().to_string() == "H_H");
}

TEST("Export470/CursorInteriorMovesMeasureRepeatAndStaffTypeOrdinals") {
    using namespace engrave::score;
    // Initial non-tab staff type across StaffTypeChange governs legacy note ordinals.
    {
        auto doc = open_path(write470_sibling("staff_type_change_tie.mscx"));
        REQUIRE(doc);
        const auto &src = master_of(**doc);
        const auto plan = write::build_write470_plan(src);
        REQUIRE(!plan.refusal);
        const auto note = [&](loia::StrView id) { return to_note(src.eid_register()->item_from_eid(EID::from_std_string(id))); };
        CHECK(plan.scores.at(&src).note_connectors.at(note("C_C")).front().relative_destination.note() == 1);
        CHECK(plan.scores.at(&src).note_paren_groups.at(note("E_E")->chord()).front().note_indices == (loia::Vec<int>::of(1)));
        loia::XmlDocument xml;
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        CHECK(find_by_eid(xml, "Note", "C_C").child("Spanner").child("next").child("location").child("notes").text().as_int(-1) == 1);
        CHECK(xml.find_descendant("NoteParenGroup").child("Notes").child("NoteIdx").text().as_int(-1) == 1);
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *s = to_note(reg->item_from_eid(EID::from_std_string(loia::StrView("C_C")))),
                   *e = to_note(reg->item_from_eid(EID::from_std_string(loia::StrView("E_E"))));
        REQUIRE((s && e && s->tie_for()));
        CHECK(s->tie_for()->end_note() == e);
    }

    // Interior HairPin moves, voice-2 Ottava timeTick anchor, outgoing partial Slur.
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><voice><Chord><eid>D_D</eid><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><eid>E_E</eid><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>)",
            k_rest_measure,
            R"(<HairPin><eid>F_F</eid><subtype>0</subtype><track>0</track><track2>0</track2><startTick>1/8</startTick><ticks>3/8</ticks></HairPin>
<Ottava><eid>G_G</eid><subtype>8va</subtype><track>2</track><track2>2</track2><startTick>0/1</startTick><ticks>3/4</ticks></Ottava>)")));
        REQUIRE(doc);
        auto &master = master_of(**doc);
        auto *anchor = to_chord(master.eid_register()->item_from_eid(EID::from_std_string(loia::StrView("D_D"))));
        REQUIRE(anchor);
        auto *partial = Factory::create_slur(master.dummy());
        loia::ignore = partial->assign_new_eid();
        partial->set_partial_spanner_direction(PartialSpannerDirection::OUTGOING);
        partial->set_tick(anchor->tick());
        partial->set_tick2(anchor->tick());
        partial->set_track(anchor->track());
        partial->set_track2(anchor->track());
        partial->set_start_element(anchor);
        partial->set_end_element(anchor);
        const AuthoredChildKey seg{AuthoredChildRole::SPANNER_SEGMENT};
        partial->authored_overrides.set_carrier({seg, ElementType::SLUR_SEGMENT});
        partial->authored_overrides.set({seg, Pid::SLUR_UOFF1, engrave::base::PointF(0.5, -1)});
        master.add_spanner(partial, false);
        loia::XmlDocument xml;
        const auto legacy = export_470_parsed(**doc, xml);
        REQUIRE(legacy);
        auto first = find_child_with_attr(xml.find_descendant("Score"), "Staff", "id", "1").child("Measure").child("voice");
        auto second = first.next_sibling("voice"), third = second.next_sibling("voice");
        REQUIRE(third);
        CHECK(!second.first_child());
        CHECK(third.first_child().child("timeTick").text().as_int() == 1);
        const auto start = first.find_child([](loia::XmlNode n) {
            return n.name() == "Spanner" && n.attribute("type").value() == "HairPin" && static_cast<bool>(n.child("next"));
        });
        CHECK(start.previous_sibling().child_value("fractions") == loia::StrView("-3/8"));
        CHECK(start.next_sibling().child_value("fractions") == loia::StrView("3/8"));
        const auto slur = find_by_eid(first, "Chord", "D_D").find_child([](loia::XmlNode n) {
            return n.name() == "Spanner" && n.attribute("type").value() == "Slur" && static_cast<bool>(n.child("next"));
        });
        CHECK(slur.child("Slur").child_value("partialSpannerDirection") == loia::StrView("outgoing"));
        CHECK(slur.child("Slur").child("SlurSegment").attribute("no"));
        auto re = g_engine->open(legacy->bytes);
        REQUIRE(re);
        CHECK(engrave::runtime::json_equal(engrave::runtime::json_at(engrave::runtime::semantic_dump(&master_of(**re)), "events"),
                                           engrave::runtime::json_at(engrave::runtime::semantic_dump(&master), "events")));
    }

    // MeasureRepeat advances 4.70 cursor for spanner locations.
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><eid>D_D</eid><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><eid>E_E</eid><durationType>whole</durationType><Note><eid>F_F</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><eid>G_G</eid><measureRepeatCount>1</measureRepeatCount><voice><MeasureRepeat><eid>H_H</eid><subtype>1</subtype><durationType>measure</durationType></MeasureRepeat></voice></Measure>)",
            loia::format("{}{}", k_rest_measure, k_rest_measure),
            R"(<HairPin><eid>I_I</eid><subtype>0</subtype><track>0</track><track2>0</track2><startTick>1/1</startTick><ticks>1/2</ticks></HairPin>)")));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto legacy = export_470_parsed(**doc, xml);
        REQUIRE(legacy);
        const auto m2_voice = find_descendant_with_attr(xml, "Staff", "id", "1").child("Measure").next_sibling("Measure").child("voice");
        const auto loc = m2_voice.find_child([](loia::XmlNode n) {
            if (n.name() != "location") return false;
            for (auto sib = n.next_sibling(); sib; sib = sib.next_sibling()) {
                if (sib.name() == "Spanner" && sib.attribute("type").value() == "HairPin" && static_cast<bool>(sib.child("prev"))) {
                    return true;
                }
            }
            return false;
        });
        REQUIRE(loc);
        CHECK(loc.child_value("fractions") == loia::StrView("-1/2"));
        auto re = g_engine->open(legacy->bytes);
        REQUIRE(re);
        const auto *hp = master_of(**re).eid_register()->item_from_eid(EID::from_std_string(loia::StrView("I_I")));
        REQUIRE((hp && hp->is_hairpin()));
        CHECK(to_spanner(hp)->tick() == (Fraction{1, 1}));
        CHECK(to_spanner(hp)->ticks() == (Fraction{1, 2}));
    }
}

TEST("Export470/GuitarBendsLinkedStartsSpannerSegmentsAndVoltaEnds") {
    using namespace engrave::score;
    // GuitarBend tokens 0..7 translate; 8 (unknown) is refused.
    {
        auto doc = open_path(golden_file("bend.gp"));
        REQUIRE(doc);
        GuitarBend *bend = nullptr;
        for (auto *obj : engrave::document_objects(master_of(**doc))) {
            if (obj->is_guitar_bend()) {
                bend = to_guitar_bend(obj);
                break;
            }
        }
        REQUIRE(bend != nullptr);
        const loia::String bend_eid = bend->eid().to_string();
        const auto orig = bend->bend_type();
        for (loia::usize i = 0; i <= 8; ++i) {
            bend->set_bend_type(static_cast<GuitarBendType>(i));
            if (i == 8) {
                expect_470_refused(**doc, "GuitarBend/guitarBendType", "B470_UNSUPPORTED_FEATURE", {}, true);
            } else {
                loia::XmlDocument xml;
                REQUIRE(export_470_parsed(**doc, xml));
                const auto node = find_by_eid(xml, "GuitarBend", bend_eid);
                REQUIRE(node);
                CHECK(node.child("guitarBendType").text().as_int(-1) == (static_cast<int>(i)));
            }
        }
        bend->set_bend_type(orig);
    }

    // Linked Pedal starts rebase to first emitted member; standalone excerpt keeps internal link.
    {
        loia::XmlDocument source;
        const auto fixture = read_text(write470_sibling("attached_tracklists.mscx"));
        REQUIRE(source.load(fixture));
        auto master = source.child("museScore").child("Score");
        use_full_staff_in_lower_excerpt(master);
        auto excerpt = master.child("Score");
        for (auto s : {master, excerpt, excerpt.next_sibling("Score")})
            for (auto st : s.children("Staff")) REQUIRE(st.append_buffer(k_rest_measure));
        constexpr loia::StrView m_sp =
            R"(<Pedal><eid>L_L</eid><track>0</track><track2>0</track2><startTick>1/1</startTick><ticks>1/2</ticks></Pedal><Pedal><eid>M_M</eid><linkedTo>L_L</linkedTo><track>1</track><track2>1</track2><startTick>0/1</startTick><ticks>1/2</ticks></Pedal>)";
        constexpr loia::StrView e_sp =
            R"(<Pedal><eid>N_N</eid><linkedTo>L_L</linkedTo><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks></Pedal><Pedal><eid>O_O</eid><linkedTo>L_L</linkedTo><track>1</track><track2>1</track2><startTick>0/1</startTick><ticks>1/2</ticks></Pedal>)";
        REQUIRE(master.insert_child_before("SpannerMap", excerpt)
                    .append_buffer(m_sp, loia::xml_parse::default_flags | loia::xml_parse::fragment));
        REQUIRE(excerpt.append_child("SpannerMap").append_buffer(e_sp, loia::xml_parse::default_flags | loia::xml_parse::fragment));
        auto doc = g_engine->open(as_bytes(save_xml(source)));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto legacy = export_470_parsed(**doc, xml);
        REQUIRE(legacy);
        loia::Vec<loia::XmlNode> starts;
        for (auto st : xml.child("museScore").child("Score").children("Staff")) {
            for (auto n : st.find_nodes([](loia::XmlNode x) {
                     return x.name() == "Pedal" && x.parent().name() == "Spanner" && x.parent().attribute("type").value() == "Pedal";
                 })) {
                starts.push_back(n);
            }
        }
        REQUIRE(starts.size() == 2u);
        CHECK(starts[0].child_value("eid") == loia::StrView("M_M"));
        CHECK(!(starts[0].child("linkedTo")));
        CHECK(starts[1].child_value("linkedTo") == loia::StrView("M_M"));
        auto re = g_engine->open(legacy->bytes);
        REQUIRE(re);
        const auto find = [](const MasterScore &s, loia::StrView id) { return s.eid_register()->item_from_eid(EID::from_std_string(id)); };
        const auto &full = master_of(**re);
        const auto *first = find(full, "M_M"), *m2 = find(full, "L_L"), *e1 = find(full, "N_N"), *e2 = find(full, "O_O");
        REQUIRE((first && m2 && e1 && e2 && first->link_count() == 4u));
        for (const auto *m : {m2, e1, e2}) CHECK(m->link_group_id() == first->link_group_id());
        const auto standalone = export_470(**doc, engrave::Format::MSCX, {*engrave::element_id_from_string("F_F")});
        REQUIRE(standalone);
        auto sel = g_engine->open(standalone->bytes);
        REQUIRE(sel);
        const auto *l = find(master_of(**sel), "N_N"), *r = find(master_of(**sel), "O_O");
        REQUIRE((l && r && l->link_count() == 2u));
        CHECK(l->link_group_id() == r->link_group_id());
    }

    // Sparse pedal carriers use positional subtypes, including an implicit final END.
    {
        constexpr loia::StrView sys =
            R"(<Measure><voice><Rest><durationType>measure</durationType></Rest></voice><LayoutBreak><subtype>line</subtype></LayoutBreak></Measure>)";
        const auto s1 = loia::format("{}{}{}", sys, sys, k_rest_measure);
        const auto s2 = loia::format("{}{}{}", k_rest_measure, k_rest_measure, k_rest_measure);
        for (const bool has_subtype : {true, false}) {
            auto src = connector_score(
                s1, s2,
                loia::format(
                    R"(<Pedal><eid>D_D</eid><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>3/1</ticks><Segment no="2">{}<offset x="1.25" y="-0.5"/></Segment></Pedal>)",
                    has_subtype ? "<subtype>3</subtype>" : ""));
            insert_before(src, "<Division>", R"(<Style><pedalPosBelow x="0" y="0"/></Style>)");
            auto doc = g_engine->open(as_bytes(src));
            loia::XmlDocument xml;
            REQUIRE(doc);
            const auto out = export_470_parsed(**doc, xml);
            REQUIRE(out);
            const auto segs = xml.find_nodes([](loia::XmlNode n) { return n.name() == "Segment" && n.parent().name() == "Pedal"; });
            REQUIRE(segs.size() == 3u);
            for (loia::usize i = 0; i < 3u; ++i) {
                CHECK(!(segs[i].attribute("no")));
                CHECK(segs[i].child("subtype").text().as_int() == (static_cast<int>(i + 1)));
                CHECK(bool(segs[i].child("offset")) == (i == 2));
            }
            auto re = g_engine->open(out->bytes);
            REQUIRE(re);
            auto &score = master_of(**re);
            const auto *item = score.eid_register()->item_from_eid(EID::from_std_string(loia::StrView("D_D")));
            REQUIRE((item && item->is_pedal()));
            const auto *pedal = to_spanner(item);
            CHECK(!pedal->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 0}, Pid::OFFSET));
            const auto *off = pedal->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT, 2}, Pid::OFFSET);
            REQUIRE(off);
            CHECK(off->value == PropertyValue(engrave::base::PointF(1.25, -0.5)));
            score.do_layout();
            REQUIRE(to_text_line_base(pedal)->text_line_segments().size() == 3u);
            CHECK(to_text_line_base(pedal)->text_line_segments()[2].offset == engrave::base::PointF(1.25, -0.5) * score.style().spatium());
        }
    }

    // Golden Glissando, inline LaissezVib, and Volta families + interior vs final Volta ends.
    for (const auto &[file, tag] :
         loia::Array{loia::Pair{"layout_elements.mscx", "Glissando"}, loia::Pair{"coverage.musicxml", "LaissezVib"},
                     loia::Pair{"repeat_with_2_voltas.mscx", "Volta"}}) {
        auto doc = open_path(golden_file(file));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        const auto bodies = xml.find_descendants(tag);
        REQUIRE(!bodies.empty());
        for (const auto n : bodies) {
            if (loia::StrView(tag) == "LaissezVib")
                CHECK(n.parent().name() == loia::StrView("Note"));
            else {
                CHECK(n.parent().attribute("type").value() == loia::StrView(tag));
                CHECK(n.parent().parent().name() == loia::StrView(loia::StrView(tag) == "Volta" ? "voice" : "Note"));
            }
        }
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        if (loia::StrView(tag) == "Volta") {
            int count = 0;
            for (const auto &[k, sp] : master_of(**re).spanner_map().map()) {
                if (!sp->is_volta()) continue;
                ++count;
                CHECK(sp->tick2() == to_measure(sp->end_element())->end_tick());
            }
            CHECK(count == 2);
        }
    }
    {
        auto doc = g_engine->open(as_bytes(connector_score(
            R"(<Measure><eid>D_D</eid><voice><Rest><durationType>measure</durationType></Rest></voice></Measure><Measure><eid>E_E</eid><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)",
            loia::format("{}{}", k_rest_measure, k_rest_measure),
            R"(<Volta><eid>F_F</eid><startElement>D_D</startElement><endElement>D_D</endElement><track>0</track><endings>1</endings></Volta><Volta><eid>G_G</eid><startElement>E_E</startElement><endElement>E_E</endElement><track>0</track><endings>2</endings></Volta>)")));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto out = export_470_parsed(**doc, xml);
        REQUIRE(out);
        const auto ends = xml.find_nodes([](loia::XmlNode n) {
            return n.name() == "Spanner" && n.parent().name() == "voice" && n.attribute("type").value() == "Volta" &&
                   static_cast<bool>(n.child("prev"));
        });
        REQUIRE(ends.size() == 2u);
        CHECK(ends[0].child("prev").child("location").child("measures").text().as_int() == -1);
        CHECK(ends[1].child("prev").child("location").child_value("fractions") == loia::StrView("-1/1"));
        auto re = g_engine->open(out->bytes);
        REQUIRE(re);
        const auto *reg = master_of(**re).eid_register();
        const auto *v1 = reg->item_from_eid(EID::from_std_string(loia::StrView("F_F")));
        const auto *v2 = reg->item_from_eid(EID::from_std_string(loia::StrView("G_G")));
        REQUIRE((v1 && v1->is_volta() && v2 && v2->is_volta()));
        CHECK(to_spanner(v1)->tick2() == (Fraction{1, 1}));
        CHECK(to_spanner(v2)->tick2() == (Fraction{2, 1}));
    }
}

TEST("Export470/EscapesCustomInstrumentNameFormatAndPreservesRichMarkup") {
    const auto make_score = [](loia::StrView fmt, loia::StrView long_name) {
        return loia::format(R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Style><instrumentNamesFormatLong>custom</instrumentNamesFormatLong><instrumentNamesCustomFormatLong>{}</instrumentNamesCustomFormatLong></Style>
<Part id="1"><eid>P_P</eid><Staff><eid>B_B</eid><StaffType group="pitched"/></Staff>
<Instrument id="flute"><InstrumentLabel><longName>{}</longName><shortName>Fl.</shortName><transposition>G</transposition></InstrumentLabel>
<instrumentId>wind.flutes.flute</instrumentId><Channel><program value="73"/></Channel></Instrument></Part>
<Staff id="1"><Measure><eid>C_C</eid><voice><Chord><eid>D_D</eid><durationType>whole</durationType><Note><eid>E_E</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff></Score></museScore>)",
                            fmt, long_name);
    };

    struct Case {
        loia::StrView fmt, long_name, emitted, reopened;
    };

    for (const auto &c : loia::Array{
             Case{"$name &amp; $transposition", "Flute", "<longName>Flute &amp; G</longName>", "Flute &amp; G"},
             Case{"$name &lt; $transposition", "Flute", "<longName>Flute &lt; G</longName>", "Flute &lt; G"},
             Case{"$name &amp; $transposition", "<i>Flute</i><br/><sym>accidentalFlat</sym>",
                  "<longName><i>Flute</i><br/><sym>accidentalFlat</sym> &amp; G</longName>",
                  "<i>Flute</i>\n<sym>accidentalFlat</sym> &amp; G"},
         }) {
        INFO("{}", loia::String(c.emitted));
        auto doc = g_engine->open(as_bytes(make_score(c.fmt, c.long_name)));
        loia::XmlDocument xml;
        REQUIRE(doc);
        const auto legacy = export_470_parsed(**doc, xml);
        REQUIRE(legacy);
        CHECK(as_text(legacy->bytes).find(c.emitted).has_value());
        auto re = g_engine->open(legacy->bytes);
        REQUIRE(re);
        CHECK(master_of(**re).parts().front()->instrument()->long_name() == c.reopened);
    }

    // Malformed XML in an instrument label is refused rather than emitting invalid XML.
    auto bad = g_engine->open(as_bytes(make_score("$name", "Flute")));
    REQUIRE(bad);
    master_of(**bad).parts().front()->instrument()->set_long_name("Flute & G");
    expect_470_refused(**bad, "", "B470_UNSUPPORTED_FEATURE", {}, false, false);
}

TEST("Export470/LyricsManualOffsetPreservesRenderedYPosition") {
    using namespace engrave::score;
    constexpr loia::StrView xml = R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Style><maskSlurs>0</maskSlurs><maskTies>0</maskTies></Style>
<Part id="1"><eid>P_P</eid><Staff><eid>S_S</eid><StaffType group="pitched"/></Staff>
<Instrument id="voice"><instrumentId>voice.vocals</instrumentId><trackName>Voice</trackName><Channel><program value="52"/></Channel></Instrument></Part>
<Staff id="1"><Measure><eid>M_M</eid><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType>
<Lyrics><eid>L_1</eid><offset x="-1.31" y="0"/><text>below</text></Lyrics>
<Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>quarter</durationType>
<Lyrics><eid>L_2</eid><placement>above</placement><offset x="0.5" y="-0.25"/><text>above</text></Lyrics>
<Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
<Chord><durationType>quarter</durationType>
<Lyrics><eid>L_3</eid><offset x="0" y="-3"/><text>cancel</text></Lyrics>
<Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>quarter</durationType>
<Lyrics><eid>L_4</eid><text>default</text></Lyrics>
<Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";

    auto src = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
    REQUIRE(src, "{}", src.error().message.c_str());

    const auto out500 = (*src)->export_score_with_warnings({.format = engrave::Format::MSCX});
    const auto out470 = (*src)->export_score_with_warnings({.format = engrave::Format::MSCX, .native_version = "4.70"});
    REQUIRE(out500);
    REQUIRE(out470);
    for (const auto &w : out470->warnings) {
        CHECK(w.code == "B470_LYRICS_STACKING_STYLE_DROPPED", "unexpected 4.70 warning: {} ({})", w.code, w.message);
    }

    // In 4.70, <offset x="0" y="0"/> must still be emitted when 5.00 offset == -default_pos(),
    // and <placement>above</placement> must appear before <offset> so 4.70 reader uses above default_pos().
    const auto text470 = as_text(out470->bytes);
    const auto above_pos = text470.find("<placement>above</placement>");
    REQUIRE(above_pos.has_value());
    const auto above_offset_pos = text470.find("<offset ", *above_pos);
    REQUIRE(above_offset_pos.has_value());
    CHECK(*above_pos < *above_offset_pos);

    auto re500 = g_engine->open(out500->bytes, {.format = engrave::Format::MSCX});
    auto re470 = g_engine->open(out470->bytes, {.format = engrave::Format::MSCX});
    REQUIRE((re500 && re470));

    const engrave::Query filter{.types = loia::Vec<loia::String>::of("Lyrics"), .layout_boxes = true};
    const auto q500 = (*re500)->query(filter);
    const auto q470 = (*re470)->query(filter);
    REQUIRE((q500 && q470));
    REQUIRE(q500->elements.size() == 4u);
    REQUIRE(q470->elements.size() == 4u);

    for (loia::usize i = 0; i < 4u; ++i) {
        INFO("lyric {}", i);
        REQUIRE((q500->elements[i].box.has_value() && q470->elements[i].box.has_value()));
        CHECK(loia::abs(q500->elements[i].box->x - q470->elements[i].box->x) < 1e-2);
        CHECK(loia::abs(q500->elements[i].box->y - q470->elements[i].box->y) < 1e-2);
        CHECK(loia::abs(q500->elements[i].box->width - q470->elements[i].box->width) < 1e-2);
        CHECK(loia::abs(q500->elements[i].box->height - q470->elements[i].box->height) < 1e-2);
    }

    // Also verify 4.70 MSCZ round-trip preserves exact y parity.
    const auto mscz470 = (*src)->export_score_with_warnings({.format = engrave::Format::MSCZ, .native_version = "4.70"});
    REQUIRE(mscz470);
    auto re_mscz = g_engine->open(mscz470->bytes);
    REQUIRE(re_mscz);
    const auto q_mscz = (*re_mscz)->query(filter);
    REQUIRE((q_mscz && q_mscz->elements.size() == 4u));
    for (loia::usize i = 0; i < 4u; ++i) {
        REQUIRE(q_mscz->elements[i].box.has_value());
        CHECK(loia::abs(q500->elements[i].box->y - q_mscz->elements[i].box->y) < 1e-2);
    }
}

TEST("Export470/SLineStyledPlacementPrecedesOffsetAndPreservesRenderedY") {
    constexpr loia::StrView xml = R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Style><maskSlurs>0</maskSlurs><maskTies>0</maskTies></Style>
<Part id="1"><eid>P_P</eid><Staff><eid>S_S</eid><StaffType group="pitched"/></Staff>
<Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><trackName>Piano</trackName><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><eid>M_M</eid><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><eid>C_1</eid><durationType>half</durationType><Note><eid>N_1</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><eid>C_2</eid><durationType>half</durationType><Note><eid>N_2</eid><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";

    auto src = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
    REQUIRE(src, "{}", src.error().message.c_str());

    const engrave::ElementAt start_at{.at = {engrave::MeasureIndex{0}, 0, 0, {0, 1}}, .offset_explicit = true};
    const engrave::ElementAt end_at{.at = {engrave::MeasureIndex{0}, 0, 0, {1, 2}}, .offset_explicit = true};
    auto added = (*src)->edit({loia::Vec<engrave::Op>::of(engrave::AddSpanner{"Pedal", start_at, end_at, {}})});
    REQUIRE((added && !added->rejection && !added->ops[0].created.empty() && added->ops[0].created.front().has_value()));
    const auto pedal_id = *added->ops[0].created.front();
    REQUIRE((*src)->edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{pedal_id, "placement", engrave::Enum{"above"}},
                                                     engrave::SetProperty{pedal_id, "offset", engrave::Point{0.5, -0.5}})}));

    const auto out500 = (*src)->export_score_with_warnings({.format = engrave::Format::MSCX});
    const auto out470 = (*src)->export_score_with_warnings({.format = engrave::Format::MSCX, .native_version = "4.70"});
    REQUIRE((out500 && out470));

    const auto text470 = as_text(out470->bytes);
    const auto pedal_pos = text470.find("<Pedal>");
    REQUIRE(pedal_pos.has_value());
    const auto place_pos = text470.find("<placement>above</placement>", *pedal_pos);
    const auto offset_pos = text470.find("<offset ", *pedal_pos);
    REQUIRE((place_pos.has_value() && offset_pos.has_value()));
    CHECK(*place_pos < *offset_pos);

    auto re500 = g_engine->open(out500->bytes, {.format = engrave::Format::MSCX});
    auto re470 = g_engine->open(out470->bytes, {.format = engrave::Format::MSCX});
    REQUIRE((re500 && re470));
    const engrave::Query filter{.types = loia::Vec<loia::String>::of("Pedal"), .layout_boxes = true};
    const auto q500 = (*re500)->query(filter);
    const auto q470 = (*re470)->query(filter);
    REQUIRE((q500 && q470 && q500->elements.size() == 1u && q470->elements.size() == 1u));
    REQUIRE((q500->elements[0].box.has_value() && q470->elements[0].box.has_value()));
    CHECK(loia::abs(q500->elements[0].box->x - q470->elements[0].box->x) < 1e-2);
    CHECK(loia::abs(q500->elements[0].box->y - q470->elements[0].box->y) < 1e-2);
}
