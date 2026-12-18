// Tests of the public engrave API.
//
//   engrave_api_test --assets=<resources> [loia::test options]
//

#include <stdlib.h>

#include <cairo/cairo.h>
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.draw;
import engrave;
import engrave.fs;
import engrave.score.dom;
import engrave.api.internal;
import engrave.test_core;

namespace {

using engrave::ErrorCode;
using engrave::Format;

using F = engrave::Fraction;
constexpr auto max_fraction_term = loia::max_value<loia::i64>();
constexpr auto min_fraction_term = loia::min_value<loia::i64>();
static_assert(F{1, 2} > F{1, 4});
static_assert(F{1, 2} == F{2, 4});
static_assert(F{-1, 2} < F{-1, 4});
static_assert(F{min_fraction_term, 2} == F{min_fraction_term / 2, 1});
static_assert(F{min_fraction_term, max_fraction_term} < F{-1, 1});
static_assert(F{max_fraction_term - 1, max_fraction_term} > F{max_fraction_term - 2, max_fraction_term - 1});
static_assert(F{max_fraction_term - 1, max_fraction_term} < F{1, 1});

auto &g_resources = engrave::test::core_env().assets;
auto &g_engine = engrave::test::core_env().engine;

using Prop = loia::Pair<loia::String, engrave::Value>;

template <typename... Args>
engrave::Batch make_batch(Args &&...ops) {
    return engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op(loia::forward<Args>(ops))...)};
}

template <typename... Args>
loia::Vec<Prop> make_props(Args &&...props) {
    return loia::Vec<Prop>::of(loia::forward<Args>(props)...);
}

loia::Vec<loia::u8> bytes_of(loia::StrView text) {
    return loia::Vec<loia::u8>::from_span(loia::as_bytes(loia::Span<const char>(text.data(), text.size())));
}

loia::String text_of(loia::Span<const loia::u8> bytes) { return {reinterpret_cast<const char *>(bytes.data()), bytes.size()}; }

loia::String read_file(loia::StrView path) {
    const auto text = engrave::fs::read_file_string(path).value_or(loia::String{});
    return {text.data(), text.size()};
}

const loia::String &gp_data() {
    static const loia::String dir = engrave::fs::join(engrave::test::source_root(), "engrave/tests/io/guitarpro/data");
    return dir;
}

loia::Optional<loia::Box<engrave::Document>> treble_clef(loia::StrView title = {}) {
    auto document = g_engine->create_document({.template_id = "Treble_Clef", .title = loia::String(title)});
    CHECK(document, "{}", document.error().message.c_str());
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

loia::String exported(engrave::Document &document, Format format) {
    auto bytes = document.export_score({.format = format});
    CHECK(bytes, "{}", bytes.error().message.c_str());
    return bytes ? text_of(*bytes) : loia::String{};
}

loia::Optional<loia::Box<engrave::Document>> reopen_mscz(engrave::Document &document) {
    return engrave::harness::reopen_doc(document, Format::MSCZ);
}

template <typename... P>
loia::Vec<engrave::Pitch> pitches_of(P... pitches) {
    return loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitches, loia::nullopt}...);
}

TEST("Values/FractionsCompareByValueAndKeepWrittenTerms") {
    loia::Vec<F> fractions =
        loia::Vec<F>::of(F{1, 2}, F{1, 4}, F{-1, 2}, F{2, 4}, F{max_fraction_term, 1}, F{min_fraction_term, 1}, F{0, max_fraction_term});
    loia::stable_sort(fractions.begin(), fractions.end());
    const loia::Vec<F> expected =
        loia::Vec<F>::of(F{min_fraction_term, 1}, F{-1, 2}, F{0, 1}, F{1, 4}, F{1, 2}, F{2, 4}, F{max_fraction_term, 1});
    CHECK(fractions == expected);
    CHECK(fractions[4].num == 1);
    CHECK(fractions[4].den == 2);
    CHECK(fractions[5].num == 2);
    CHECK(fractions[5].den == 4);

    const F written{6, 8};
    CHECK(written == (F{3, 4}));
    CHECK(written.num == 6);
    CHECK(written.den == 8);
    // Invalid denominators are outside the API contract but remain safe to sort.
    CHECK((F{1, 0}) < (F{0, 1}));
    CHECK((F{1, 0}) == (F{1, 0}));
}

TEST("Open/RejectsPreMuseScore4") {
    for (const loia::String version : {"1.14", "2.07", "3.00", "3.02", "4.00", "4.10", "4.40", "4.50"}) {
        const auto xml = bytes_of("<museScore version=\"" + version + "\"><Score/></museScore>");
        auto result = g_engine->open(xml, {.format = Format::MSCX});
        REQUIRE(!result, "{}", version);
        CHECK(result.error().code == ErrorCode::UNSUPPORTED);
        CHECK(result.error().message.contains("written by MuseScore " + version + "; scores from before MuseScore 4.6 are not supported"));
    }
}

// The writer stores z only when it differs from the type's default stacking order,
// so the default must not move with ElementType's ordinals: a Chord's is 12700. A
// custom 12600 (the default the deletion of LASSO would have produced) survives two
// saves, and an explicit 12700 is dropped as the default.
TEST("Open/StackingOrderSurvivesSaveAndReopen") {
    const auto chord_score = [](int z) {
        return "<museScore version=\"5.00\"><Score><Division>480</Division><Part><Staff><StaffType group=\"pitched\"/></Staff>"
               "<Instrument id=\"piano\"><Channel><program value=\"0\"/></Channel></Instrument></Part><Staff id=\"1\"><Measure>"
               "<voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Chord><z>" +
               loia::format("{}", z) +
               "</z><durationType>whole</durationType><Note><pitch>60</pitch></Note></Chord></voice></Measure></Staff></Score>"
               "</museScore>";
    };
    const auto saved_twice = [&](int z) {
        auto first = g_engine->open(bytes_of(chord_score(z)), {.format = Format::MSCX});
        CHECK(first, "{}", first.error().message.c_str());
        if (!first) return loia::String{};
        const loia::String once = exported(**first, Format::MSCX);
        auto second = g_engine->open(bytes_of(once), {.format = Format::MSCX});
        CHECK(second, "{}", second.error().message.c_str());
        return second ? exported(**second, Format::MSCX) : loia::String{};
    };
    CHECK(saved_twice(12600).contains("<z>12600</z>"));
    const loia::String by_default = saved_twice(12700);
    CHECK(!by_default.empty());
    CHECK(!by_default.contains("<z>"));
}

TEST("Capabilities/ListsFormatsAndVersion") {
    const auto capabilities = g_engine->capabilities();
    CHECK(!capabilities.engine_version.empty());
    CHECK(capabilities.import_formats.size() == 7u);
    CHECK(capabilities.export_formats == (loia::Vec<Format>::of(Format::MSCX, Format::MSCZ, Format::MUSIC_XML, Format::MXL, Format::MIDI)));
}

TEST("Templates/ListsCategoriesJsonInOrder") {
    const auto templates = g_engine->templates();
    REQUIRE(templates.size() >= 40u);
    CHECK(templates.front().id == "Treble_Clef");
    CHECK(templates.front().title == "Treble Clef");
    CHECK(templates.front().category == "General");
    loia::HashSet<loia::String> ids;
    for (const auto &info : templates) {
        CHECK(ids.insert(loia::String(info.id)).second, "duplicate template id {}", info.id.c_str());
        CHECK(engrave::fs::is_regular_file(info.path), "{}", info.path.c_str());
        CHECK(!info.category.empty());
    }
    CHECK(ids.contains("SATB_+_Organ"));
}

TEST("Create/AppliesMetadataAtRevisionOne") {
    auto document = treble_clef("An engrave title");
    REQUIRE(document);
    CHECK((*document)->revision() == 1u);
    CHECK((*document)->diagnostics().empty());
    const loia::String musicxml = exported(**document, Format::MUSIC_XML);
    CHECK(musicxml.contains("An engrave title"));
    CHECK(musicxml.contains(">Piano</part-name>"));
}

TEST("Create/FromTemplatePath") {
    const auto templates = g_engine->templates();
    REQUIRE(!templates.empty());
    auto document = g_engine->create_document({.template_path = templates.back().path});
    REQUIRE(document, "{}", document.error().message.c_str());
    CHECK((*document)->revision() == 1u);
}

TEST("Create/RejectsBadOptions") {
    auto neither = g_engine->create_document({});
    REQUIRE(!neither);
    CHECK(neither.error().code == ErrorCode::INVALID_ARGUMENT);

    const auto path = g_engine->templates().front().path;
    auto both = g_engine->create_document({.template_id = "Treble_Clef", .template_path = path});
    REQUIRE(!both);
    CHECK(both.error().code == ErrorCode::INVALID_ARGUMENT);

    auto unknown = g_engine->create_document({.template_id = "No_Such_Template"});
    REQUIRE(!unknown);
    CHECK(unknown.error().code == ErrorCode::NOT_FOUND);

    auto missing = g_engine->create_document({.template_path = engrave::fs::join(engrave::fs::parent_path(path), "missing.mscx")});
    REQUIRE(!missing);
    CHECK(missing.error().code == ErrorCode::NOT_FOUND);

    auto style = g_engine->create_document({.template_path = engrave::fs::join(engrave::fs::parent_path(path), "score_style.mss")});
    REQUIRE(!style);
    CHECK(style.error().code == ErrorCode::INVALID_ARGUMENT);
}

TEST("Open/StandaloneMscxMatchesSingleEntryArchive") {
    auto source = treble_clef("Standalone MSCX");
    REQUIRE(source);
    auto xml = (*source)->export_score({.format = Format::MSCX});
    REQUIRE(xml);
    loia::Vec<loia::u8> archive;
    auto out = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY, &archive);
    engrave::base::ZipWriter writer(&out, engrave::base::ZipWriter::Compression::STORE);
    writer.add_file("score.mscx", *xml);
    writer.close();
    REQUIRE(!writer.has_error());
    auto plain = g_engine->open(*xml, {.format = Format::MSCX});
    auto zipped = g_engine->open(archive, {.format = Format::MSCZ});
    REQUIRE(plain);
    REQUIRE(zipped);
    CHECK(exported(**plain, Format::MSCX) == exported(**zipped, Format::MSCX));
}

TEST("Open/MusicXmlReleasesReplacedBarlinesAndTimeSignatures") {
    for (const char *id : {"Liturgical_Unmetrical", "Guitar_+_Tablature"}) {
        auto source = g_engine->create_document({.template_id = id});
        REQUIRE(source);
        const auto xml = (*source)->export_score({.format = Format::MUSIC_XML});
        REQUIRE(xml);
        auto reopened = g_engine->open(*xml);
        REQUIRE(reopened);
    }
}

TEST("Export/RepeatedMsczSavesUseTheDosEpoch") {
    auto document = treble_clef();
    REQUIRE(document);
    const auto first = (*document)->export_score({.format = Format::MSCZ});
    const auto second = (*document)->export_score({.format = Format::MSCZ});
    REQUIRE(first);
    REQUIRE(second);
    CHECK(*first == *second);
    REQUIRE(first->size() >= 14u);
    CHECK((*first)[10] == 0);
    CHECK((*first)[11] == 0);
    CHECK((*first)[12] == 0x21);
    CHECK((*first)[13] == 0);
}

TEST("Export/WritesEachExportFormat") {
    auto document = treble_clef();
    REQUIRE(document);
    CHECK(exported(**document, Format::MSCX).contains("<museScore"));
    CHECK(exported(**document, Format::MSCZ).starts_with("PK\x03\x04"));
    CHECK(exported(**document, Format::MXL).starts_with("PK\x03\x04"));
    CHECK(exported(**document, Format::MIDI).starts_with("MThd"));
    CHECK(exported(**document, Format::MUSIC_XML).contains("<score-partwise"));
    CHECK((*document)->revision() == 1u);
}

TEST("Export/RejectsFormatsTheEngineDoesNotWrite") {
    auto document = treble_clef();
    REQUIRE(document);
    for (const auto format : {Format::GUITAR_PRO, Format::MNX}) {
        const auto bytes = (*document)->export_score({.format = format});
        REQUIRE(!bytes);
        CHECK(bytes.error().code == ErrorCode::UNSUPPORTED);
    }
}

TEST("Sniff/DetectsEveryImportFormat") {
    auto document = treble_clef();
    REQUIRE(document);
    CHECK(engrave::sniff_format(exported(**document, Format::MSCZ)) == Format::MSCZ);
    CHECK(engrave::sniff_format(exported(**document, Format::MXL)) == Format::MXL);
    CHECK(engrave::sniff_format(exported(**document, Format::MUSIC_XML)) == Format::MUSIC_XML);
    CHECK(engrave::sniff_format(exported(**document, Format::MIDI)) == Format::MIDI);
    CHECK(engrave::sniff_format(read_file(g_engine->templates().front().path)) == Format::MSCX);
    for (const char *name : {"bend.gp3", "bend.gp4", "heavy-accent.gp5", "sforzato.gpx", "sforzato.gp", "ptb-baseline.ptb"})
        CHECK(engrave::sniff_format(read_file(engrave::fs::join(gp_data(), name))) == Format::GUITAR_PRO, "{}", name);
}

TEST("Sniff/LooksPastByteOrderMarkAndProlog") {
    CHECK(engrave::sniff_format("\xEF\xBB\xBF\n<?xml version=\"1.0\"?>\n<!-- c -->\n<museScore version=\"5.00\"/>") == Format::MSCX);
    CHECK(engrave::sniff_format("<?xml version=\"1.0\"?>\n<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 "
                                "Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">\n<score-timewise/>") == Format::MUSIC_XML);
}

TEST("Sniff/RejectsUnknownContent") {
    CHECK(engrave::sniff_format("") == loia::nullopt);
    CHECK(engrave::sniff_format("hello") == loia::nullopt);
    CHECK(engrave::sniff_format("<html><body/></html>") == loia::nullopt);
    CHECK(engrave::sniff_format("<museScore") == loia::nullopt, "malformed XML");
    CHECK(engrave::sniff_format(loia::String("PK\x03\x04", 4) + "not a zip") == loia::nullopt);
    CHECK(engrave::sniff_format("\x10"
                                "FICHIER GUITAR") == Format::GUITAR_PRO,
          "the magic alone decides");
}

TEST("Sniff/MapsExtensions") {
    CHECK(engrave::format_from_extension("a.MSCZ") == Format::MSCZ);
    CHECK(engrave::format_from_extension("a.xml") == Format::MUSIC_XML);
    CHECK(engrave::format_from_extension("a.kar") == Format::MIDI);
    CHECK(engrave::format_from_extension("a.gtp") == Format::GUITAR_PRO);
    CHECK(engrave::format_from_extension("a.pdf") == loia::nullopt);
    CHECK(engrave::format_from_extension("mscz") == loia::nullopt);
}

TEST("Open/ReadsEveryImportFormatAtRevisionOne") {
    auto source = treble_clef("Round trip");
    REQUIRE(source);
    for (const auto format : {Format::MSCZ, Format::MXL, Format::MUSIC_XML, Format::MIDI}) {
        const auto name = engrave::to_string(format);
        auto document = g_engine->open(bytes_of(exported(**source, format)));
        REQUIRE(document, "{}: {}", name, document.error().message.c_str());
        CHECK((*document)->revision() == 1u);
        CHECK((*document)->diagnostics().empty(), "{}", name);
    }
    auto mscx = g_engine->open(g_engine->templates().front().path);
    REQUIRE(mscx, "{}", mscx.error().message.c_str());
    for (const char *name : {"bend.gp3", "heavy-accent.gp5", "sforzato.gpx", "sforzato.gp", "ptb-baseline.ptb"}) {
        auto document = g_engine->open(engrave::fs::join(gp_data(), name));
        CHECK(document, "{}: {}", name, document.error().message.c_str());
    }
}

TEST("Open/ExplicitFormatSkipsSniffing") {
    auto source = treble_clef();
    REQUIRE(source);
    const auto mscz = bytes_of(exported(**source, Format::MSCZ));
    auto document = g_engine->open(mscz, {.format = Format::MIDI});
    REQUIRE(!document);
    CHECK(document.error().code == ErrorCode::INVALID_INPUT);
}

TEST("Open/FallsBackToTheExtension") {
    // Content the sniffer does not recognise is read as the extension's format.
    auto document = g_engine->open(bytes_of("not xml"), {.filename_hint = "score.musicxml"});
    REQUIRE(!document);
    CHECK(document.error().code == ErrorCode::INVALID_INPUT);
    CHECK(document.error().message.contains("MusicXML"), "{}", document.error().message.c_str());
}

TEST("Open/MusicXmlPartGroupsOnlyApplyWhenClosed") {
    const loia::String part_list = R"(<score-partwise version="4.0"><part-list>
<part-group number="1" type="start"><group-symbol>bracket</group-symbol></part-group>
<score-part id="P1"><part-name>Flute</part-name></score-part>
<score-part id="P2"><part-name>Oboe</part-name></score-part>)";
    constexpr loia::StrView body = R"(</part-list>
<part id="P1"><measure number="1"><note><rest/><duration>4</duration></note></measure></part>
<part id="P2"><measure number="1"><note><rest/><duration>4</duration></note></measure></part>
</score-partwise>)";
    for (bool closed : {true, false}) {
        INFO("{}", closed);
        loia::String xml = part_list;
        if (closed) xml += R"(<part-group number="1" type="stop"/>)";
        xml += body;
        auto document = g_engine->open(bytes_of(xml), {.format = Format::MUSIC_XML});
        REQUIRE(document, "{}", document.error().message.c_str());
        const auto result = exported(**document, Format::MUSIC_XML);
        CHECK((result.contains("<group-symbol>bracket</group-symbol>")) == closed);
    }
}

TEST("Open/ReportsCallerErrors") {
    const auto expect_error = [](const engrave::Result<loia::Box<engrave::Document>> &result, ErrorCode code) {
        REQUIRE(!result);
        CHECK(result.error().code == code, "{}", result.error().message.c_str());
        CHECK(!result.error().message.empty());
    };
    expect_error(g_engine->open(loia::Span<const loia::u8>{}), ErrorCode::INVALID_INPUT);
    expect_error(g_engine->open(bytes_of("hello")), ErrorCode::UNSUPPORTED_FORMAT);
    expect_error(g_engine->open(bytes_of("hello"), {.filename_hint = "notes.txt"}), ErrorCode::UNSUPPORTED_FORMAT);
    loia::Vec<loia::u8> oversized_input;
    oversized_input.resize(engrave::max_input_bytes + 1);
    expect_error(g_engine->open(oversized_input), ErrorCode::RESOURCE_LIMIT);
    // Malformed XML has no root to sniff; only a file name makes it MusicXML.
    expect_error(g_engine->open(bytes_of("<score-partwise><part")), ErrorCode::UNSUPPORTED_FORMAT);
    expect_error(g_engine->open(bytes_of("<score-partwise><part"), {.filename_hint = "a.xml"}), ErrorCode::INVALID_INPUT);
    expect_error(g_engine->open(bytes_of("MThd")), ErrorCode::INVALID_INPUT);
    expect_error(g_engine->open(engrave::fs::join(g_resources, "no-such-score.mscz")), ErrorCode::NOT_FOUND);
    expect_error(g_engine->open(g_resources), ErrorCode::INVALID_ARGUMENT);
}

TEST("Open/LargerUncompressedXmlMusicXmlAndUtf16FromFileOnly") {
    const auto stamp = loia::SteadyClock::now().since_epoch().as_ns();
    const auto stem = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), loia::format("engrave-ceiling-{}", stamp));

    struct Cleanup {
        loia::Vec<loia::String> paths;

        ~Cleanup() {
            for (const auto &p : paths) loia::ignore = engrave::fs::remove(p);
        }
    } cleanup{loia::Vec<loia::String>::of(stem + ".mscx", stem + ".mscz", stem + ".musicxml", stem + ".tmp")};

    auto &xml_path = cleanup.paths[0];
    auto &zip_path = cleanup.paths[1];
    auto &mxml_path = cleanup.paths[2];
    auto &tmp_path = cleanup.paths[3];

    auto original = treble_clef("Large score");
    REQUIRE(original);
    const auto expected_bars = (*original)->outline()->measures.size();
    const auto expect_ok = [&](const loia::String &path, const engrave::OpenOptions &opts = {}) {
        auto opened = g_engine->open(path, opts);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        CHECK((*opened)->outline()->measures.size() == expected_bars);
    };
    const auto expect_limit = [&](const auto &src, const engrave::OpenOptions &opts = {}) {
        const auto res = g_engine->open(src, opts);
        REQUIRE(!res);
        CHECK(res.error().code == ErrorCode::RESOURCE_LIMIT);
    };

    // 1. Native MSCX above max_input_bytes opens from file, rejects from memory/MSCZ/disguised/over-ceiling.
    auto xml = exported(**original, Format::MSCX);
    xml.resize(engrave::max_input_bytes + 1, ' ');
    REQUIRE(engrave::fs::write_file_string(xml_path, loia::StrView(xml)));
    expect_ok(xml_path);
    expect_limit(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())));
    const auto mscz = exported(**original, Format::MSCZ);
    REQUIRE(engrave::fs::write_file_string(zip_path, loia::StrView(mscz)));
    REQUIRE(engrave::fs::resize_file(zip_path, engrave::max_input_bytes + 1));
    expect_limit(zip_path);
    REQUIRE((engrave::fs::remove(xml_path).is_ok() && engrave::fs::rename(zip_path, xml_path)));
    expect_limit(xml_path);
    REQUIRE(engrave::fs::resize_file(xml_path, engrave::max_uncompressed_file_bytes + 1));
    const auto oversized = g_engine->open(xml_path);
    REQUIRE(!oversized);
    CHECK(oversized.error().code == ErrorCode::RESOURCE_LIMIT);
    CHECK(oversized.error().message.contains(loia::format("{}", engrave::max_uncompressed_file_bytes)));

    // 2. Large MusicXML honors extension, explicit format, and filename hint.
    auto mxml = exported(**original, Format::MUSIC_XML);
    mxml.resize(engrave::max_input_bytes + 1, ' ');
    REQUIRE(engrave::fs::write_file_string(mxml_path, loia::StrView(mxml)));
    expect_ok(mxml_path);
    REQUIRE(engrave::fs::rename(mxml_path, tmp_path));
    expect_ok(tmp_path, {.format = Format::MUSIC_XML, .filename_hint = "ignore.mxl"});
    expect_ok(tmp_path, {.filename_hint = "score.xml"});
    expect_limit(tmp_path);
    expect_limit(tmp_path, {.format = Format::MXL, .filename_hint = "score.xml"});

    // 3. Large native XML supports both UTF-16 LE and UTF-16 BE BOMs.
    auto utf16_src = exported(**original, Format::MSCX);
    utf16_src = " \t\r\n" + utf16_src.substr(*utf16_src.find("?>") + 2);
    auto u16 = engrave::base::text_ops::to_u16_vec(engrave::base::text_ops::from_utf8(utf16_src));
    const loia::usize target_len = engrave::max_input_bytes / 2 + 1;
    u16.reserve(target_len);
    while (u16.size() < target_len) u16.push_back(u' ');
    for (const bool le : {true, false}) {
        loia::String encoded = loia::String::repeated('\0', 2 + 2 * u16.size());
        encoded[0] = static_cast<char>(le ? 0xFF : 0xFE);
        encoded[1] = static_cast<char>(le ? 0xFE : 0xFF);
        for (loia::usize i = 0; i < u16.size(); ++i) {
            encoded[2 + 2 * i + (le ? 0 : 1)] = static_cast<char>(u16[i] & 0xff);
            encoded[2 + 2 * i + (le ? 1 : 0)] = static_cast<char>(u16[i] >> 8);
        }
        REQUIRE(engrave::fs::write_file_string(xml_path, loia::StrView(encoded)));
        expect_ok(xml_path);
    }
}

TEST("Contract/ActiveEngineRejectsAnotherCreateAfterValidatingOptions") {
    const auto invalid = engrave::Engine::create({.resources = g_resources, .audio_sample_rate = 100});
    REQUIRE(!invalid);
    CHECK(invalid.error().code == ErrorCode::INVALID_ARGUMENT);
    const auto active = engrave::Engine::create({.resources = g_resources});
    REQUIRE(!active);
    CHECK(active.error().code == ErrorCode::UNSUPPORTED);
}

TEST("Contract/CallFromAnotherThreadAborts") {
    CHECK_DEATH(loia::Thread([] { loia::ignore = g_engine->templates(); }).join(), "thread other than");
}

// Releases the shared engine for the test body and restores it afterwards.
struct EngineLifecycle {
    EngineLifecycle() { engrave::test::core_env().set_engine(loia::nullopt); }

    ~EngineLifecycle() {
        auto &env = engrave::test::core_env();
        auto created = engrave::Engine::create({.resources = env.assets, .deterministic_ids = env.deterministic});
        REQUIRE(created, "{}", created.error().message.c_str());
        env.set_engine(loia::move(*created));
    }
};

// Constructed before the globals below, so it is destroyed after them: reaching its destructor proves their teardown finished
// without crashing. CHECK_DEATH only accepts a non-zero exit, hence the dedicated exit code and the stderr marker.
struct ExitProbe {
    bool armed = false;

    ~ExitProbe() {
        if (!armed) return;
        loia::eprintln("global teardown complete");
        ::_Exit(3);
    }
};

ExitProbe exit_probe;
constinit loia::Optional<loia::Box<engrave::Engine>> engine_until_exit;
constinit loia::Optional<loia::Box<engrave::Document>> document_until_exit;

[[noreturn]] void store_engine_and_document_in_globals_then_exit() {
    auto engine = engrave::Engine::create({.resources = g_resources});
    if (!engine) ::exit(EXIT_FAILURE);
    auto document = (*engine)->create_document({.template_id = "Treble_Clef"});
    if (!document) ::exit(EXIT_FAILURE);
    document_until_exit = loia::move(*document);
    engine_until_exit = loia::move(*engine);
    exit_probe.armed = true;
    ::exit(EXIT_SUCCESS);
}

TEST("EngineLifecycleDeathTest/GlobalEngineAndDocumentCanBeDestroyedAtProcessExit") {
    const EngineLifecycle lifecycle;
    CHECK_DEATH(store_engine_and_document_in_globals_then_exit(), "global teardown complete");
}

TEST("EngineLifecycle/ConcurrentStartsHaveOneOwner") {
    const EngineLifecycle lifecycle;
    const engrave::EngineOptions options{.resources = g_resources};

    struct Rendezvous {
        loia::Mutex<int> remaining{2};
        loia::CondVar cv;

        void arrive_and_wait() {
            auto guard = remaining.lock();
            if (--*guard == 0) {
                cv.notify_all();
            } else {
                cv.wait(guard, [](int count) { return count == 0; });
            }
        }
    };

    Rendezvous before_create;
    Rendezvous after_create;
    loia::Optional<ErrorCode> worker_error;
    loia::Thread worker([&] {
        before_create.arrive_and_wait();
        auto result = engrave::Engine::create(options);
        if (!result) worker_error = result.error().code;
        after_create.arrive_and_wait();
    });
    before_create.arrive_and_wait();
    const auto result = engrave::Engine::create(options);
    after_create.arrive_and_wait();
    worker.join();

    CHECK(result.has_value() == worker_error.has_value());
    if (worker_error) CHECK(*worker_error == ErrorCode::UNSUPPORTED);
    if (!result) CHECK(result.error().code == ErrorCode::UNSUPPORTED);
}

TEST("EngineLifecycle/FontFailureReleasesInitializedRuntime") {
    const EngineLifecycle lifecycle;
    const auto bad_font = engrave::fs::join(g_resources, "engraving/instruments/instruments.xml");
    const auto failed =
        engrave::Engine::create({.resources = g_resources, .fonts = loia::Vec<loia::String>::of(bad_font), .deterministic_ids = true});
    REQUIRE(!failed);
    CHECK(failed.error().code == ErrorCode::INVALID_INPUT);
    CHECK(!engrave::score::MScore::deterministic_ids);

    const auto retried = engrave::Engine::create({.resources = g_resources});
    REQUIRE(retried, "{}", retried.error().message.c_str());
    CHECK((*retried)->runtime_fonts().empty());
}

TEST("EngineLifecycle/DeterministicIdsChangeOnlyIds") {
    // Sequential IDs leave pitch repair and exported metadata enabled.
    const EngineLifecycle lifecycle;
    auto engine = engrave::Engine::create({.resources = g_resources, .deterministic_ids = true});
    REQUIRE(engine, "{}", engine.error().message.c_str());
    CHECK(engrave::score::MScore::deterministic_ids);

    auto created = (*engine)->create_document({.template_id = "Treble_Clef"});
    REQUIRE(created, "{}", created.error().message.c_str());
    CHECK(exported(**created, Format::MSCX).contains("<programVersion>"));
    CHECK(exported(**created, Format::MUSIC_XML).contains("<instrument-sound>keyboard.piano</instrument-sound>"));

    // tpc 14 is C, so read repair moves the inconsistent pitch 61 to 60.
    const auto source = bytes_of(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>61</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)");
    auto first = (*engine)->open(source.as_span());
    REQUIRE(first, "{}", first.error().message.c_str());
    auto second = (*engine)->open(source.as_span());
    REQUIRE(second, "{}", second.error().message.c_str());
    const auto saved = exported(**first, Format::MSCX);
    CHECK(saved.contains("<pitch>60</pitch>"));
    CHECK(!saved.contains("<pitch>61</pitch>"));
    CHECK(saved == exported(**second, Format::MSCX), "two opens of one file disagree");
}

TEST("EngineLifecycle/BadStartupDataFailsAndStaysRetryable") {
    const EngineLifecycle lifecycle;
    const auto id = loia::SteadyClock::now().since_epoch().as_ns();
    const auto alternate = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), loia::format("engrave-bad-startup-{}", id));

    struct Cleanup {
        const loia::String &path;

        ~Cleanup() { loia::ignore = engrave::fs::remove_all(path); }
    } cleanup{alternate};

    // Everything but the templates, which startup does not read.
    const auto copy_tree = [](auto &&self, loia::StrView src, loia::StrView dst) -> void {
        REQUIRE(engrave::fs::create_directories(dst).is_ok());
        const auto entries = engrave::fs::list_directory(src);
        REQUIRE(entries);
        for (const auto &entry : *entries) {
            if (entry.name == "templates") continue;
            const auto target = engrave::fs::join(dst, entry.name);
            if (engrave::fs::is_directory(entry.path))
                self(self, entry.path, target);
            else
                REQUIRE(engrave::fs::copy_file(entry.path, target, true));
        }
    };
    copy_tree(copy_tree, g_resources, alternate);

    struct Case {
        loia::StrView file;
        loia::StrView bad;
        loia::StrView message;
    };

    for (const Case c : {Case{"engraving/instruments/instruments.xml", "<museScore><instrument-group id=\"x\"></wrong></museScore>",
                              "instrument templates"},
                         Case{"fonts/fonts_figuredbass.xml", "<notMuseScore/>", "figured bass fonts"}}) {
        INFO("{}", c.file);
        const auto path = engrave::fs::join(alternate, c.file);
        const auto good = engrave::fs::read_file_string(path);
        REQUIRE(good);
        REQUIRE(engrave::fs::write_file_string(path, c.bad).is_ok());
        const auto failed = engrave::Engine::create({.resources = alternate});
        REQUIRE(!failed);
        CHECK(failed.error().code == ErrorCode::ENGINE_FAILURE);
        CHECK(failed.error().message.contains(c.message), "{}", failed.error().message.c_str());
        REQUIRE(engrave::fs::write_file_string(path, *good).is_ok());
        // The failed attempt released the process-wide context.
        const auto retried = engrave::Engine::create({.resources = alternate});
        REQUIRE(retried, "{}", retried.error().message.c_str());
    }
}

void copy_test_resources(loia::StrView destination) {
    const auto copy_tree = [](auto &&self, loia::StrView src, loia::StrView dst) -> void {
        REQUIRE(engrave::fs::create_directories(dst).is_ok());
        const auto entries = engrave::fs::list_directory(src);
        REQUIRE(entries);
        for (const auto &entry : *entries) {
            const auto target = engrave::fs::join(dst, entry.name);
            if (engrave::fs::is_directory(entry.path))
                self(self, entry.path, target);
            else
                REQUIRE(engrave::fs::copy_file(entry.path, target, true));
        }
    };
    copy_tree(copy_tree, g_resources, destination);
}

TEST("EngineLifecycle/TemplateCatalogIsCachedPerEngine") {
    const EngineLifecycle lifecycle;
    const auto id = loia::SteadyClock::now().since_epoch().as_ns();
    const auto alternate = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), loia::format("engrave-templates-{}", id));
    auto cleanup = loia::make_defer([&] { loia::ignore = engrave::fs::remove_all(alternate); });
    copy_test_resources(alternate);
    {
        auto engine = engrave::Engine::create({.resources = alternate});
        REQUIRE(engine);
        auto templates = (*engine)->templates();
        REQUIRE(!templates.empty());
        CHECK(engrave::fs::is_regular_file(templates.front().path));
        REQUIRE(engrave::fs::write_file_string(engrave::fs::join(alternate, "templates/categories.json"), "[]"));
        REQUIRE((*engine)->create_document({.template_id = templates.front().id}));
    }
    auto restarted = engrave::Engine::create({.resources = alternate});
    REQUIRE(restarted);
    CHECK((*restarted)->templates().empty());
}

TEST("EngineLifecycle/CairoFontsRefreshAcrossResourceDirectories") {
    const EngineLifecycle lifecycle;
    const auto id = loia::SteadyClock::now().since_epoch().as_ns();
    const auto alternate =
        engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), loia::format("engrave-cairo-restart-{}", id));
    REQUIRE(engrave::fs::create_directory(alternate).is_ok());

    struct Cleanup {
        const loia::String &path;

        ~Cleanup() { loia::ignore = engrave::fs::remove_all(path); }
    } cleanup{alternate};

    copy_test_resources(alternate);

    constexpr loia::StrView roman = "fonts/edwin/Edwin-Roman.otf";
    REQUIRE(engrave::fs::copy_file(engrave::fs::join(g_resources, "fonts/FreeSerif.ttf"), engrave::fs::join(alternate, roman), true));
    const auto render = [](const engrave::EngineOptions &options, loia::StrView postscript_name) {
        auto engine = engrave::Engine::create(options);
        REQUIRE(engine, "{}", engine.error().message.c_str());
        auto document = (*engine)->create_document({.template_id = "Treble_Clef", .title = "Cairo font restart"});
        REQUIRE(document, "{}", document.error().message.c_str());
        const auto pdf = (*document)->render({.format = engrave::RenderFormat::PDF});
        REQUIRE(pdf, "{}", pdf.error().message.c_str());
        CHECK(text_of(pdf->document).contains(postscript_name));
    };

    render({.resources = g_resources}, "Edwin-Roman");
    render({.resources = alternate}, "FreeSerif");
    render({.resources = alternate, .fonts = loia::Vec<loia::String>::of(engrave::fs::join(g_resources, roman))}, "Edwin-Roman");
}

TEST("EngineLifecycle/CairoContextKeepsItsFontUsableAfterEngineTeardown") {
    const EngineLifecycle lifecycle;
    using namespace engrave::base::draw;
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 200, 80);
    const auto destroy_surface = loia::make_defer([&]() noexcept { cairo_surface_destroy(surface); });
    cairo_t *cr = cairo_create(surface);
    const auto destroy_cr = loia::make_defer([&]() noexcept { cairo_destroy(cr); });
    {
        auto context_res = engrave::runtime::EngineContext::create(g_resources);
        REQUIRE(context_res, "{}", context_res.error().message.c_str());
        engrave::runtime::EngineContext &context = **context_res;
        Painter painter(cr, context.assets().cairo_fonts(), 72);
        Font font("Edwin", Font::Type::TEXT);
        font.set_point_size_f(16);
        painter.set_font(font);
        painter.draw_text(engrave::base::PointF(4, 20), loia::String("A"));
    }
    cairo_text_extents_t extent{};
    cairo_text_extents(cr, "W", &extent);
    CHECK(cairo_status(cr) == CAIRO_STATUS_SUCCESS);
    CHECK(extent.width > 0);
}

TEST("EngineLifecycle/LastDocumentReleasesRuntimeForAnotherEngine") {
    const EngineLifecycle lifecycle;
    using engrave::score::MScore;
    using engrave::score::sm_drumset;

    auto first_res = engrave::Engine::create({.resources = g_resources});
    REQUIRE(first_res, "{}", first_res.error().message.c_str());
    loia::Optional<loia::Box<engrave::Engine>> first = loia::move(*first_res);
    auto document_res = (*first)->create_document({.template_id = "Treble_Clef"});
    REQUIRE(document_res, "{}", document_res.error().message.c_str());
    loia::Optional<loia::Box<engrave::Document>> document = loia::move(*document_res);
    auto other_res = (*first)->create_document({.template_id = "Treble_Clef"});
    REQUIRE(other_res, "{}", other_res.error().message.c_str());
    loia::Optional<loia::Box<engrave::Document>> other = loia::move(*other_res);
    REQUIRE((*document)->page_count());
    first.reset();

    const auto before = (*document)->outline();
    REQUIRE(before, "{}", before.error().message.c_str());
    const auto edited = (*document)->edit(make_batch(engrave::InsertMeasures{.count = 2}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection);
    const auto measures = (*document)->query({.types = loia::Vec<loia::String>::of("Measure")});
    REQUIRE(measures, "{}", measures.error().message.c_str());
    CHECK(measures->total == (static_cast<loia::usize>(before->measure_count + 2)));
    const auto saved = (*document)->export_score({.format = Format::MSCZ});
    REQUIRE(saved, "{}", saved.error().message.c_str());
    CHECK_DEATH(loia::Thread([&] { loia::ignore = (*document)->outline(); }).join(), "thread other than");

    document.reset();
    const auto active = engrave::Engine::create({.resources = g_resources});
    REQUIRE(!active);
    CHECK(active.error().code == ErrorCode::UNSUPPORTED);

    sm_drumset->set_percussion_panel_columns(42);
    MScore::deterministic_ids = true;
    other.reset();
    CHECK(!MScore::deterministic_ids);

    auto second = engrave::Engine::create({.resources = g_resources});
    REQUIRE(second, "{}", second.error().message.c_str());
    CHECK(sm_drumset->percussion_panel_columns() == 8u);
    auto reopened = (*second)->open(*saved);
    REQUIRE(reopened, "{}", reopened.error().message.c_str());
    const auto after = (*reopened)->outline();
    REQUIRE(after, "{}", after.error().message.c_str());
    CHECK(after->measure_count == before->measure_count + 2);
    const auto edit_again = (*reopened)->edit(make_batch(engrave::InsertMeasures{.count = 1}));
    REQUIRE(edit_again, "{}", edit_again.error().message.c_str());
    REQUIRE(!edit_again->rejection);
    const auto render = (*reopened)->render({.format = engrave::RenderFormat::SVG});
    REQUIRE(render, "{}", render.error().message.c_str());
    REQUIRE(!render->pages.empty());
    CHECK(text_of(render->pages.front()).contains("<svg"));
}

loia::Optional<loia::Box<engrave::Document>> notation_score(int bars, bool pickup = false, loia::StrView part = {}) {
    constexpr loia::StrView piano = R"(<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano">
<instrumentId>keyboard.piano</instrumentId><Channel><program value="0"/></Channel></Instrument></Part>)";
    loia::String xml = R"(<museScore version="4.70"><Score><Division>480</Division>)";
    xml += part.empty() ? piano : part;
    xml += R"(<Staff id="1">)";
    for (int bar = 0; bar < bars; ++bar) {
        xml += pickup && bar == 0 ? R"(<Measure len="1/4">)" : "<Measure>";
        xml += "<voice>";
        if (bar == 0) xml += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
        xml += "<Rest><durationType>measure</durationType></Rest></voice></Measure>";
    }
    xml += "</Staff></Score></museScore>";
    auto opened = g_engine->open(bytes_of(xml));
    CHECK(opened, "{}", opened.error().message.c_str());
    return opened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*opened)) : loia::nullopt;
}

TEST("LiveEdit/CancelledInsertionRollsBackEveryStep") {
    using namespace engrave;
    for (const auto mode : {EditMode::Atomic, EditMode::Prefix}) {
        auto document = notation_score(2);
        REQUIRE(document);
        auto &doc = **document;
        const auto before = doc.export_score({.format = Format::MSCX});
        REQUIRE(before);
        const auto revision = doc.revision();
        const auto &master = harness::master_of(doc);
        // Observe the live DOM in the fixture. Stop after two of eight inserts in the second step.
        const auto stop = [&] { return master.nmeasures() == 5; };
        const auto result = doc.edit(make_batch(InsertMeasures{.count = 1}, InsertMeasures{.count = 8}), {.mode = mode, .cancelled = stop});
        REQUIRE(!result);
        CHECK(result.error().code == ErrorCode::CANCELLED);
        CHECK(result.error().applied_ops.empty());
        CHECK(!result.error().poisoned);
        CHECK(doc.revision() == revision);
        CHECK(master.nmeasures() == 2u);
        const auto after = doc.export_score({.format = Format::MSCX});
        REQUIRE(after);
        CHECK(*before == *after);
        const auto retry = doc.edit(make_batch(InsertMeasures{.count = 1}));
        REQUIRE(retry);
        CHECK(!retry->rejection);
        CHECK(master.nmeasures() == 3u);
    }
}

TEST("LiveEdit/DocumentAndBatchGrowthLimits") {
    using namespace engrave;
    auto document = g_engine->create_document({.template_id = "Treble_Clef", .measures = static_cast<int>(max_document_measures)});
    REQUIRE(document);
    auto &doc = **document;
    const auto batch = doc.edit(make_batch(InsertMeasures{.count = max_batch_insertions}, InsertMeasures{.count = 1}));
    REQUIRE(!batch);
    CHECK(batch.error().code == ErrorCode::INVALID_ARGUMENT);
    CHECK(batch.error().op_index == 1u);
    const auto extra = doc.edit(make_batch(InsertMeasures{.count = 1}));
    REQUIRE(extra);
    REQUIRE(extra->rejection);
    CHECK(extra->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
    CHECK(harness::master_of(doc).nmeasures() == max_document_measures);
    CHECK(doc.revision() == 1u);

    CreateOptions options{.measures = 1};
    for (loia::usize i = 0; i < max_document_parts; ++i) options.parts.push_back("piano");
    auto full = g_engine->create_document(options);
    REQUIRE(full, "{}", full.error().message);
    CHECK(harness::master_of(**full).nstaves() == max_document_staves);
    for (const auto &op : {Op(AddPart{"flute"}), Op(AddStaff{PartIndex{0}})}) {
        const auto res = (*full)->edit(make_batch(op));
        REQUIRE(res);
        REQUIRE(res->rejection);
        CHECK(res->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
        CHECK((*full)->revision() == 1u);
    }
    options.parts.push_back("flute");
    const auto over = g_engine->create_document(options);
    REQUIRE(!over);
    CHECK(over.error().code == ErrorCode::INVALID_ARGUMENT);
}

TEST("LiveEdit/InsertionShiftsOrdinalsAndSpannerEndpoints") {
    using namespace engrave;
    auto document = notation_score(2);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto original_second = from_engine(score.last_measure()->eid());
    const auto edited = (*document)->edit(make_batch(InsertMeasures{MeasureIndex{1}, 1},
                                                     EnterNotes{RelativePosition{{1}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})},
                                                     EnterNotes{RelativePosition{{2}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{64})},
                                                     AddSpanner{"HairPin", RelativePosition{{1}}, RelativePosition{{2}}, {}}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());
    CHECK(edited->applied == 4u);
    CHECK(from_engine(score.last_measure()->eid()) == original_second);
    const auto *inserted = score.find_cr({1, 1}, 0);
    const auto *shifted = score.find_cr({2, 1}, 0);
    REQUIRE((inserted && inserted->is_chord()));
    REQUIRE((shifted && shifted->is_chord()));
    CHECK(engrave::score::to_chord(inserted)->notes().front()->pitch() == 62);
    CHECK(engrave::score::to_chord(shifted)->notes().front()->pitch() == 64);
    const auto lines = score.spanner_list();
    REQUIRE(lines.size() == 1u);
    CHECK(lines.front()->is_hairpin());
    CHECK(lines.front()->tick() == engrave::score::Fraction(1, 1));
    CHECK(lines.front()->tick2() == engrave::score::Fraction(2, 1));
}

TEST("LiveEdit/DeletingOrdinalRangeRetargetsTheFollowingEntry") {
    using namespace engrave;
    auto document = notation_score(4);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto original_last = from_engine(score.last_measure()->eid());
    const auto edited =
        (*document)->edit(make_batch(RemoveMeasures{MeasureIndex{1}, MeasureIndex{2}},
                                     EnterNotes{RelativePosition{{1}, 0, 0, {1, 4}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{67})}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());
    CHECK(score.first_measure()->next_measure() == score.last_measure());
    CHECK(from_engine(score.last_measure()->eid()) == original_last);
    const auto *entered = score.find_cr({5, 4}, 0);
    REQUIRE((entered && entered->is_chord()));
    CHECK(engrave::score::to_chord(entered)->notes().front()->pitch() == 67);
}

TEST("LiveEdit/ExpandingMeterMakesNewOffsetsWritable") {
    using namespace engrave;
    auto document = notation_score(1);
    REQUIRE(document);
    const auto edited = (*document)->edit(make_batch(
        SetTimeSig{MeasureIndex{0}, {5, 4}}, EnterNotes{RelativePosition{{0}, 0, 0, {1, 1}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{70})}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());
    auto &score = harness::master_of(**document);
    CHECK(score.first_measure()->ticks() == engrave::score::Fraction(5, 4));
    const auto *entered = score.find_cr({1, 1}, 0);
    REQUIRE((entered && entered->is_chord()));
    CHECK(engrave::score::to_chord(entered)->notes().front()->pitch() == 70);
}

TEST("LiveEdit/ShrinkingMeterRejectsAFormerOnsetWithAtomicAndPrefixSemantics") {
    using namespace engrave;
    for (const auto mode : {EditMode::Atomic, EditMode::Prefix}) {
        auto document = notation_score(1);
        REQUIRE(document);
        const auto revision = (*document)->revision();
        const auto edited =
            (*document)->edit(make_batch(SetTimeSig{MeasureIndex{0}, {3, 4}},
                                         EnterNotes{RelativePosition{{0}, 0, 0, {3, 4}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})}),
                              {.mode = mode});
        REQUIRE(edited, "{}", edited.error().message.c_str());
        REQUIRE(edited->rejection);
        CHECK(edited->rejection->op_index == 1u);
        CHECK(edited->rejection->error.code == ErrorCode::EDIT_REJECTED);
        CHECK(edited->rejection->error.message.starts_with("at:"));
        CHECK(edited->rejection->error.message.contains("offset"));
        CHECK(!edited->rejection->error.poisoned);
        const bool prefix = mode == EditMode::Prefix;
        CHECK(edited->applied == (prefix ? 1u : 0u));
        CHECK((*document)->revision() == revision + prefix);
        auto &score = harness::master_of(**document);
        CHECK(score.first_measure()->ticks() == (prefix ? engrave::score::Fraction(3, 4) : engrave::score::Fraction(1, 1)));
        const auto retry =
            (*document)->edit(make_batch(EnterNotes{RelativePosition{{0}, 0, 0, {1, 4}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})}));
        REQUIRE(retry, "{}", retry.error().message.c_str());
        CHECK(!retry->rejection);
        const auto *entered = score.find_cr({1, 4}, 0);
        REQUIRE((entered && entered->is_chord()));
        CHECK(engrave::score::to_chord(entered)->notes().front()->pitch() == 65);
    }
}

TEST("LiveEdit/AddingPartsAndStavesMovesStaffOrdinalsBeforeEntry") {
    using namespace engrave;
    auto document = notation_score(1);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto original_part = harness::find_id(**document, "Part");
    const auto *original_staff = score.staff(0);
    const auto edited =
        (*document)->edit(make_batch(AddPart{"violin", original_part}, AddStaff{OpRef{0, 0}}, SetKeySig{MeasureIndex{0}, 2, StaffIndex{2}},
                                     EnterNotes{RelativePosition{{0}, 2}, {1, 4}, loia::Vec<Pitch>::of(Pitch{68})},
                                     EnterNotes{RelativePosition{{0}, 1}, {1, 4}, loia::Vec<Pitch>::of(Pitch{72})}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());
    REQUIRE(score.nstaves() == 3u);
    CHECK(score.staff(2) == original_staff);
    CHECK((static_cast<int>(score.staff(2)->key({0, 1}))) == 2);
    CHECK((static_cast<int>(score.staff(0)->key({0, 1}))) == 0);
    for (const auto [track, pitch] : {loia::Pair{4, 72}, {8, 68}}) {
        const auto *entered = score.find_cr({0, 1}, track);
        REQUIRE((entered && entered->is_chord()));
        CHECK(engrave::score::to_chord(entered)->notes().front()->pitch() == pitch);
    }
    const auto removed = (*document)->edit(make_batch(RemoveStaff{StaffIndex{1}}));
    REQUIRE(removed, "{}", removed.error().message.c_str());
    CHECK(!removed->rejection);
    REQUIRE(score.nstaves() == 2u);
    CHECK(score.staff(1) == original_staff);
}

struct ExcerptFixture {
    loia::Box<engrave::Document> doc;
    engrave::ScoreSel scope;
    engrave::score::Score *excerpt = nullptr;
};

loia::Optional<ExcerptFixture> score_with_excerpt(int bars, bool add_violin = true) {
    auto doc = notation_score(bars);
    if (!doc) return loia::nullopt;
    engrave::Batch setup =
        add_violin ?
            make_batch(engrave::AddPart{"violin"},
                       engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{engrave::OpRef{0, 0}})}) :
            make_batch(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{engrave::harness::find_id(**doc, "Part")})});
    const auto res = (*doc)->edit(setup);
    CHECK((res && !res->rejection));
    if (!res || res->rejection) return loia::nullopt;
    const engrave::ScoreSel scope{res->ops.back().created[0]};
    auto &master = engrave::harness::master_of(**doc);
    return ExcerptFixture{loia::move(*doc), scope, master.score_list().back()};
}

TEST("LiveEdit/ExcerptScopeUsesLocalStaffAndRejectsForeignOperands") {
    using namespace engrave;
    using engrave::score::Sid;
    auto fx = score_with_excerpt(2);
    REQUIRE((fx && fx->scope.excerpt));
    auto &doc = *fx->doc;
    auto &master = harness::master_of(doc);
    auto *excerpt = fx->excerpt;
    REQUIRE(excerpt != &master);
    REQUIRE(excerpt->nstaves() == 1u);
    const auto master_bar = from_engine(master.first_measure()->eid());
    const auto master_rest = harness::find_id(doc, "Rest", [&](const auto &o) { return &o == master.find_cr({0, 1}, 0); });
    const auto master_width = master.style().style_d(Sid::PAGE_WIDTH);
    const auto edited = doc.edit({.ops = loia::Vec<Op>::of(Op(EnterNotes{RelativePosition{{0}}, {1, 4}, pitches_of(69)}),
                                                           Op(SetStyle{loia::nullopt, "pageWidth", 9.0})),
                                  .scope = fx->scope});
    REQUIRE((edited && !edited->rejection));
    for (const auto *chord : {excerpt->find_cr({0, 1}, 0), master.find_cr({0, 1}, 4)}) {
        REQUIRE((chord && chord->is_chord()));
        CHECK(engrave::score::to_chord(chord)->notes().front()->pitch() == 69);
    }
    CHECK(master.find_cr({0, 1}, 0)->is_rest());
    CHECK(excerpt->style().style_d(Sid::PAGE_WIDTH) == 9.0);
    CHECK(master.style().style_d(Sid::PAGE_WIDTH) == master_width);

    const auto revision = doc.revision();
    const auto part = harness::find_id(doc, "Part", [&](const auto &o) { return o.score() == &master; });
    const auto foreign_ops = loia::Vec<Op>::of(
        Op(SetProperty{master_rest, "visible", false}),
        Op(EnterNotes{SegmentAddress{master_bar, 0, 0, {0, 1}, "ChordRest"}, {1, 4}, pitches_of(70)}), Op(InsertMeasures{{}, 1}),
        Op(RemoveMeasures{MeasureIndex{0}, MeasureIndex{0}}), Op(AddPart{"violin"}), Op(RemovePart{part}),
        Op(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}), Op(SetStyle{ScoreSel{}, "pageWidth", 12.0}));
    for (const Op &op : foreign_ops) {
        const auto refused = doc.edit({.ops = loia::Vec<Op>::of(Op(SetStyle{loia::nullopt, "pageWidth", 10.0}), op), .scope = fx->scope},
                                      {.mode = EditMode::Prefix});
        REQUIRE(!refused);
        CHECK(refused.error().code == ErrorCode::INVALID_ARGUMENT);
        CHECK(refused.error().op_index == 1u);
        CHECK(doc.revision() == revision);
        CHECK(excerpt->style().style_d(Sid::PAGE_WIDTH) == 9.0);
    }
    const auto foreign_result = doc.edit(
        {.ops = loia::Vec<Op>::of(Op(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}), Op(SetProperty{OpRef{0, 0}, "visible", false})),
         .scope = ScoreSel{}},
        {.mode = EditMode::Prefix});
    REQUIRE((foreign_result && foreign_result->rejection));
    CHECK(foreign_result->applied == 1u);
    CHECK(foreign_result->rejection->op_index == 1u);
    CHECK(foreign_result->rejection->error.message.contains("different score"));
    const auto invalid_scope = doc.edit({.ops = {}, .scope = ScoreSel{master_bar}});
    REQUIRE(!invalid_scope);
    CHECK(invalid_scope.error().code == ErrorCode::INVALID_ARGUMENT);
}

TEST("LiveEdit/ForeignInsertBeforeAndExcerptMeterRepeatChangesRejectCleanly") {
    using namespace engrave;
    using engrave::score::Sid;
    auto fx = score_with_excerpt(3);
    REQUIRE((fx && fx->scope.excerpt));
    auto &doc = *fx->doc;
    auto &master = harness::master_of(doc);
    const auto *excerpt = fx->excerpt;
    const auto score_shape = [](const engrave::score::Score &s) {
        loia::Vec<ElementId> bars;
        loia::usize frames = 0;
        for (const auto *b = s.first(); b; b = b->next()) b->is_measure() ? bars.push_back(from_engine(b->eid())) : void(++frames);
        return loia::Pair{loia::move(bars), frames};
    };
    const auto master_before = score_shape(master);
    const auto excerpt_before = score_shape(*excerpt);
    const auto width = excerpt->style().style_d(Sid::PAGE_WIDTH);
    const auto rev = doc.revision();

    for (const auto mode : {EditMode::Atomic, EditMode::Prefix}) {
        for (const auto *kind : {"VBox", "Measure"}) {
            const auto res = doc.edit(make_batch(InsertMeasures{excerpt_before.first[1], 1, kind}), {.mode = mode});
            REQUIRE(!res);
            CHECK(res.error().code == ErrorCode::INVALID_ARGUMENT);
            CHECK(res.error().op_index == 0u);
            CHECK(doc.revision() == rev);
            CHECK(score_shape(master) == master_before);
            CHECK(score_shape(*master.score_list().back()) == excerpt_before);
        }
        for (const auto &op : loia::Vec<Op>::of(Op(SetTimeSig{MeasureIndex{1}, {3, 4}}), Op(SetRepeatBarlines{MeasureIndex{1}, true}))) {
            const auto res = doc.edit(
                {.ops = loia::Vec<Op>::of(Op(SetStyle{loia::nullopt, "pageWidth", width + 1}), op), .scope = fx->scope}, {.mode = mode});
            REQUIRE(!res);
            CHECK(res.error().code == ErrorCode::INVALID_ARGUMENT);
            CHECK(res.error().op_index == 1u);
            CHECK(doc.revision() == rev);
            CHECK(excerpt->style().style_d(Sid::PAGE_WIDTH) == width);
            for (const auto *s : {static_cast<const engrave::score::Score *>(&master), excerpt}) {
                const auto *bar = s->first_measure()->next_measure();
                CHECK(bar->timesig() == engrave::score::Fraction(4, 4));
                CHECK(!bar->repeat_start());
            }
        }
    }
}

TEST("LiveEdit/ExcerptStaffEditsStayLocalAndKeepTheMasterSaveGuard") {
    using namespace engrave;
    auto fx = score_with_excerpt(2, false);
    REQUIRE((fx && fx->scope.excerpt));
    auto &doc = *fx->doc;
    auto &master = harness::master_of(doc);
    auto *excerpt = fx->excerpt;
    const auto master_part = harness::find_id(doc, "Part", [&](const auto &o) { return o.score() == &master; });
    const auto excerpt_part = harness::find_id(doc, "Part", [&](const auto &o) { return o.score() == excerpt; });

    const auto added = doc.edit({.ops = loia::Vec<Op>::of(Op(AddStaff{excerpt_part})), .scope = fx->scope});
    REQUIRE((added && !added->rejection));
    CHECK(excerpt->nstaves() == 2u);
    CHECK(master.nstaves() == 1u);
    const auto removed = doc.edit({.ops = loia::Vec<Op>::of(Op(RemoveStaff{StaffIndex{1}})), .scope = fx->scope});
    REQUIRE((removed && !removed->rejection));
    CHECK(excerpt->nstaves() == 1u);
    CHECK(master.nstaves() == 1u);

    const auto guarded = doc.edit(make_batch(AddStaff{master_part}));
    REQUIRE((guarded && guarded->rejection));
    CHECK(guarded->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
    CHECK(guarded->rejection->error.message.contains("does not survive a save"));
    CHECK(guarded->applied == 0u);

    auto reopened = reopen_mscz(doc);
    REQUIRE(reopened);
    const auto scores = harness::master_of(**reopened).score_list();
    REQUIRE(scores.size() == 2u);
    for (auto *s : scores) CHECK(s->nstaves() == 1u);
}

TEST("LiveEdit/MeasureOrdinalsSkipFramesAndUseAuthoredBarsInsideMultiMeasureRests") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    constexpr loia::StrView source = R"(<museScore version="4.70"><Score><Division>480</Division>
<Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part><Staff id="1">
<VBox><height>10</height></VBox>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure><HBox><width>5</width></HBox>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
</Staff></Score></museScore>)";
    auto document = g_engine->open(bytes_of(source));
    REQUIRE(document, "{}", document.error().message.c_str());
    auto &score = harness::master_of(**document);
    REQUIRE((*document)->render({.format = RenderFormat::SVG}));
    auto *first = score.first_measure();
    REQUIRE((first->prev() && first->prev()->is_v_box()));
    REQUIRE((first->next() && first->next()->is_h_box()));
    const auto *rest_run = first->next_measure()->mm_rest();
    REQUIRE(rest_run != nullptr);
    REQUIRE(rest_run->mm_rest_count() == 3);

    const auto edited =
        (*document)->edit(make_batch(EnterNotes{RelativePosition{{2}, 0, 0, {1, 4}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{67})},
                                     SetLayoutBreak{MeasureIndex{3}, "line", true}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());
    const auto *second = first->next_measure();
    const auto *third = second->next_measure();
    REQUIRE(third->tick() == Tick(2, 1));
    const auto *segment = third->find_segment_r(engrave::score::SegmentType::CHORD_REST, {1, 4});
    REQUIRE(segment != nullptr);
    REQUIRE((segment->element(0) && segment->element(0)->is_chord()));
    CHECK(engrave::score::to_chord(segment->element(0))->notes().front()->pitch() == 67);
    CHECK(second->first(engrave::score::SegmentType::CHORD_REST)->element(0)->is_rest());
    CHECK(score.last_measure()->tick() == Tick(3, 1));
    CHECK(score.last_measure()->line_break());
    CHECK(!third->line_break());
}

TEST("LiveEdit/MarkingsAndLinesUseTheRequestedOnsetAndTrack") {
    using namespace engrave;
    auto document = notation_score(1);
    REQUIRE(document);
    const RelativePosition first{{0}, 0, 0, {0, 1}};
    const RelativePosition second{{0}, 0, 0, {1, 4}};
    const RelativePosition line_start{{0}, 0, 1, {0, 1}};
    const RelativePosition line_end{{0}, 0, 1, {1, 4}};
    const auto edited = (*document)->edit(
        make_batch(EnterNotes{first, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})}, EnterNotes{second, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})},
                   Add{first, "Articulation", make_props(Prop{"symbol", Enum{"articStaccatoAbove"}})},
                   Add{line_start, "Dynamic", make_props(Prop{"DYNAMIC_TYPE", Enum{"ff"}})},
                   Add{first, "Fermata", make_props(Prop{"symbol", Enum{"fermataAbove"}})},
                   Add{first, "Harmony", make_props(Prop{"text", loia::String("Dm")})},
                   Add{first, "StaffText", make_props(Prop{"text", loia::String("dolce")})},
                   Add{first, "Tempo", make_props(Prop{"text", loia::String("Vivace")})},
                   Add{first, "Expression", make_props(Prop{"text", loia::String("sempre")})}, AddText{second, "staff", "second beat"},
                   InsertClef{second, "F"}, AddSpanner{"Slur", first, second, {}}, AddSpanner{"HairPin", line_start, line_end, {}},
                   InsertMeasures{{}, 1}, AddSpannerToBarEnd{"TextLine", line_start, {MeasureIndex{1}}, {}},
                   AddSpannerToBarEnd{"Pedal", first, {OpRef{13, 0}}, {}}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{} {}", edited->rejection->op_index, edited->rejection->error.message.c_str());
    auto &score = harness::master_of(**document);
    const auto *chord = engrave::score::to_chord(score.find_cr({0, 1}, 0));
    CHECK(chord->articulations().size() == 1u);
    const auto *segment = chord->segment();
    CHECK(segment->element(1) == nullptr);
    for (const loia::StrView type : {"Dynamic", "Fermata", "Harmony", "StaffText", "Tempo", "Expression"}) {
        const auto items = segment->annotations();
        const auto found = loia::find_if(items.begin(), items.end(), [&](const auto *item) { return item->type_name() == type; });
        REQUIRE(found != items.end(), "{}", type);
        CHECK((*found)->track() == (type == "Dynamic" ? 1u : 0u));
    }
    const auto lines = score.spanner_list();
    REQUIRE(lines.size() == 4u);
    for (const auto *line : lines) {
        CHECK(line->tick() == engrave::score::Fraction(0, 1));
        CHECK(line->tick2() == (line->is_slur() || line->is_hairpin() ? engrave::score::Fraction(1, 4) : engrave::score::Fraction(2, 1)));
        CHECK(line->track() == (line->is_hairpin() || line->is_text_line() ? 1u : 0u));
    }
}

TEST("LiveEdit/ExplicitSegmentAnchorsWorkWithOtherReferenceTypes") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(2);
    REQUIRE(document);
    const RelativePosition first{{0}, 0, 1, {0, 1}};
    const RelativePosition second{{0}, 0, 1, {1, 4}};
    const auto setup = (*document)->edit(make_batch(EnterNotes{first, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})},
                                                    EnterNotes{second, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})}));
    REQUIRE(setup, "{}", setup.error().message.c_str());
    REQUIRE(!setup->rejection, "{}", setup->rejection->error.message.c_str());
    REQUIRE(setup->ops[1].created[0]);

    auto &score = harness::master_of(**document);
    const auto bar_id = from_engine(score.first_measure()->eid());
    const Address first_segment = SegmentAddress{bar_id, 0, 1, {0, 1}, "ChordRest"};
    const Address second_segment = SegmentAddress{bar_id, 0, 1, {1, 4}, "ChordRest"};
    const ElementId second_chord = *setup->ops[1].created[0];
    const auto edited = (*document)->edit(make_batch(
        Add{first_segment, "Articulation", make_props(Prop{"symbol", Enum{"articStaccatoAbove"}})},
        Add{first_segment, "Dynamic", make_props(Prop{"DYNAMIC_TYPE", Enum{"ff"}})}, AddSpanner{"Slur", first_segment, second_chord, {}},
        AddSpanner{"Slur", first, second_segment, {}}, AddSpanner{"HairPin", first_segment, second, {}},
        AddSpanner{"HairPin", first, second_segment, {}}, AddSpanner{"HairPin", first_segment, second_chord, {}},
        AddSpannerToBarEnd{"TextLine", first_segment, {MeasureIndex{1}}, {}}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{} {}", edited->rejection->op_index, edited->rejection->error.message.c_str());
    const auto *first_chord = score.find_cr({0, 1}, 1);
    REQUIRE((first_chord && first_chord->is_chord()));
    CHECK(engrave::score::to_chord(first_chord)->articulations().size() == 1u);
    const auto &annotations = first_chord->segment()->annotations();
    const auto dynamic = loia::find_if(annotations.begin(), annotations.end(), [](const auto *item) { return item->is_dynamic(); });
    REQUIRE(dynamic != annotations.end());
    CHECK((*dynamic)->track() == 1u);

    const auto lines = score.spanner_list();
    REQUIRE(lines.size() == 6u);
    for (const auto *line : lines) {
        CHECK(line->tick() == Tick(0, 1));
        CHECK(line->tick2() == (line->is_text_line() ? Tick(2, 1) : Tick(1, 4)));
        CHECK(line->track() == 1u);
        if (line->is_slur()) {
            CHECK(line->start_element() == first_chord);
            REQUIRE(line->end_element());
            CHECK(from_engine(line->end_element()->eid()) == second_chord);
        } else {
            CHECK(line->effective_track2() == 1u);
        }
    }
}

TEST("NotationEdits/ReversedSlursRejectWithoutMutation") {
    using namespace engrave;
    auto document = notation_score(1);
    REQUIRE(document);
    const RelativePosition first{{0}};
    const RelativePosition second{{0}, 0, 0, {1, 4}};
    const auto setup = (*document)->edit(make_batch(EnterNotes{first, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})},
                                                    EnterNotes{second, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})}));
    REQUIRE(setup, "{}", setup.error().message.c_str());
    REQUIRE(!setup->rejection, "{}", setup->rejection->error.message.c_str());
    REQUIRE((setup->ops[0].created[0] && setup->ops[1].created[0]));
    const auto bar_id = from_engine(harness::master_of(**document).first_measure()->eid());
    const Address explicit_second = SegmentAddress{bar_id, 0, 0, {1, 4}, "ChordRest"};
    const auto revision = (*document)->revision();

    for (const auto mode : {EditMode::Atomic, EditMode::Prefix}) {
        const auto ops = loia::Vec<AddSpanner>::of(AddSpanner{"Slur", second, first, {}}, AddSpanner{"Slur", explicit_second, first, {}},
                                                   AddSpanner{"Slur", *setup->ops[1].created[0], *setup->ops[0].created[0], {}});
        for (const auto &op : ops) {
            const auto edited = (*document)->edit(make_batch(op), {.mode = mode});
            REQUIRE(edited, "{}", edited.error().message.c_str());
            REQUIRE(edited->rejection);
            CHECK(edited->rejection->error.code == ErrorCode::EDIT_REJECTED);
            CHECK(edited->rejection->op_index == 0u);
            CHECK(edited->applied == 0u);
            CHECK(!edited->rejection->error.poisoned);
            CHECK((edited->created.empty() && edited->removed.empty() && edited->replaced.empty()));
            CHECK((*document)->revision() == revision);
            CHECK(harness::master_of(**document).spanner_list().empty());
        }
    }
}

TEST("LiveEdit/FailedAnchorLookupsLeaveTheSegmentListIntact") {
    using namespace engrave;
    using engrave::score::SegmentType;
    auto document = notation_score(2);
    REQUIRE(document);
    const auto revision = (*document)->revision();
    auto &score = harness::master_of(**document);
    auto *first_bar = score.first_measure();
    const RelativePosition first{{0}};
    const RelativePosition absent{{0}, 0, 0, {1, 2}};
    const RelativePosition empty_voice{{1}, 0, 1};
    const auto failed_ops = loia::Vec<Op>::of(Op(Add{absent, "Dynamic", make_props(Prop{"DYNAMIC_TYPE", Enum{"ff"}})}),
                                              Op(Add{first, "Articulation", make_props(Prop{"symbol", Enum{"articStaccatoAbove"}})}),
                                              Op(AddSpanner{"Slur", first, empty_voice, {}}), Op(AddSpanner{"HairPin", first, absent, {}}),
                                              Op(AddSpannerToBarEnd{"HairPin", absent, {MeasureIndex{1}}, {}}), Op(InsertClef{absent, "F"}),
                                              Op(AddText{absent, "staff", "missing"}));
    for (const Op &op : failed_ops) {
        const auto edited = (*document)->edit(make_batch(op));
        REQUIRE(edited, "{}", edited.error().message.c_str());
        REQUIRE(edited->rejection);
        CHECK(edited->applied == 0u);
        CHECK(edited->rejection->op_index == 0u);
        CHECK(!edited->rejection->error.poisoned);
        CHECK((*document)->revision() == revision);
        CHECK(!first_bar->find_segment(SegmentType::CHORD_REST, {1, 2}));
        CHECK(score.spanner_list().empty());
    }

    // Two ChordRest segments can share an onset. The edit must not choose by list order.
    auto *duplicate = engrave::score::Factory::create_segment(first_bar, SegmentType::CHORD_REST, {0, 1});
    first_bar->add(duplicate);
    const auto edited = (*document)->edit(make_batch(Add{first, "StaffText", make_props(Prop{"text", loia::String("ambiguous")})}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(edited->rejection);
    CHECK(edited->rejection->error.message.contains("more than one"));
    CHECK(duplicate->annotations().empty());
    CHECK(first_bar->first(SegmentType::CHORD_REST)->annotations().empty());
}

TEST("LiveEdit/AmbiguousRelativeNoteAndDrumEntryDoNotMutateOrPoisonTheBatch") {
    using namespace engrave;
    using engrave::score::SegmentType;
    for (const auto mode : {EditMode::Atomic, EditMode::Prefix}) {
        const auto ops = loia::Vec<Op>::of(Op(EnterNotes{RelativePosition{{0}, 0}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})}),
                                           Op(EnterDrums{RelativePosition{{0}, 1}, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{38})}));
        for (const Op &op : ops) {
            auto document = notation_score(2);
            REQUIRE(document);
            const auto setup = (*document)->edit(make_batch(AddPart{"drumset"}));
            REQUIRE(setup, "{}", setup.error().message.c_str());
            REQUIRE(!setup->rejection, "{}", setup->rejection->error.message.c_str());
            auto *bar = harness::master_of(**document).first_measure();
            auto *original = bar->first(SegmentType::CHORD_REST);
            REQUIRE((original->element(0) && original->element(0)->is_rest()));
            REQUIRE((original->element(4) && original->element(4)->is_rest()));
            const auto note_rest = original->element(0)->eid();
            const auto drum_rest = original->element(4)->eid();
            auto *duplicate = engrave::score::Factory::create_segment(bar, SegmentType::CHORD_REST, {0, 1});
            bar->add(duplicate);
            const auto revision = (*document)->revision();
            const auto result = (*document)->edit(make_batch(op), {.mode = mode});
            REQUIRE(result, "{}", result.error().message.c_str());
            REQUIRE(result->rejection);
            CHECK(result->rejection->error.code == ErrorCode::EDIT_REJECTED);
            CHECK(result->rejection->error.message == "at: more than one ChordRest segment matches this onset");
            CHECK(!result->rejection->error.poisoned);
            CHECK(result->applied == 0u);
            CHECK((result->created.empty() && result->removed.empty() && result->replaced.empty()));
            CHECK((*document)->revision() == revision);

            // Atomic rollback reopens the score and drops the empty fixture segment.
            auto &score = harness::master_of(**document);
            for (const auto &[track, id] : {loia::Pair{0u, note_rest}, loia::Pair{4u, drum_rest}}) {
                const auto *rest = score.find_cr({0, 1}, track);
                REQUIRE((rest && rest->is_rest()));
                CHECK(rest->eid() == id);
                CHECK(rest->ticks() == engrave::score::Fraction(1, 1));
            }
            if (mode == EditMode::Prefix) {
                CHECK(duplicate->element(0) == nullptr);
                CHECK(duplicate->element(4) == nullptr);
            }
            CHECK(score.first_measure()->find_segment(SegmentType::CHORD_REST, {1, 4}) == nullptr);
            const auto retry = (*document)->edit(
                make_batch(EnterNotes{RelativePosition{{1}, 0, 0, {1, 4}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})}), {.mode = mode});
            REQUIRE(retry, "{}", retry.error().message.c_str());
            REQUIRE(!retry->rejection, "{}", retry->rejection->error.message.c_str());
            const auto *chord = score.find_cr({5, 4}, 0);
            REQUIRE((chord && chord->is_chord()));
            CHECK(engrave::score::to_chord(chord)->notes().front()->pitch() == 65);
        }
    }
}

TEST("LiveEdit/OutOfRangeOrdinalsAndUnrepresentableTicksRejectTheStep") {
    using namespace engrave;
    auto document = notation_score(3);
    REQUIRE(document);
    const auto revision = (*document)->revision();
    const auto max_term = loia::max_value<loia::i32>();
    using Kind = PositionError::Kind;

    struct Case {
        Op op;
        loia::StrView field;
        loia::Optional<PositionError> position;
    };

    // The fixture has three measures and one staff.
    const auto cases = loia::Vec<Case>::of(
        Case{SetLayoutBreak{MeasureIndex{3}, "line", true}, "measure:", PositionError{Kind::MEASURE, "measure", 3, 3}},
        Case{SetKeySig{MeasureIndex{0}, 2, StaffIndex{1}}, "staff:", PositionError{Kind::STAFF, "staff", 1, 1}},
        Case{EnterNotes{RelativePosition{{7}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})}, "at:", PositionError{Kind::MEASURE, "at", 7, 3}},
        Case{EnterNotes{RelativePosition{{0}, 1}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})}, "at:", PositionError{Kind::STAFF, "at", 1, 1}},
        Case{AddSpannerToBarEnd{"HairPin", RelativePosition{}, {MeasureIndex{4}}, {}}, "end:", PositionError{Kind::MEASURE, "end", 4, 3}},
        Case{EnterNotes{RelativePosition{{0}, 0, 4}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})},
             "at:", PositionError{Kind::VOICE, "at", 4, 4}},
        Case{EnterNotes{RelativePosition{{2}, 0, 0, {1, max_term}}, {1, 4}, loia::Vec<Pitch>::of(Pitch{65})}, "at:", loia::nullopt});
    for (const auto &[op, field, position] : cases) {
        const auto edited = (*document)->edit(make_batch(op));
        REQUIRE(edited, "{}", edited.error().message.c_str());
        REQUIRE(edited->rejection);
        const auto &error = edited->rejection->error;
        CHECK(error.code == ErrorCode::EDIT_REJECTED);
        CHECK(error.message.starts_with(field), "{}", error.message.c_str());
        REQUIRE(error.position.has_value() == position.has_value(), "{}", error.message.c_str());
        if (position) {
            CHECK(error.position->kind == position->kind, "{}", error.message.c_str());
            CHECK(error.position->field == position->field, "{}", error.message.c_str());
            CHECK(error.position->index == position->index, "{}", error.message.c_str());
            CHECK(error.position->count == position->count, "{}", error.message.c_str());
        }
        CHECK(edited->applied == 0u);
        CHECK((*document)->revision() == revision);
    }
}

TEST("LiveEdit/DrumEntryUsesTheNewPercussionStaffAtAMeasureOffset") {
    using namespace engrave;
    auto document = notation_score(2);
    REQUIRE(document);
    const auto edited = (*document)->edit(
        make_batch(AddPart{"drumset"}, EnterDrums{RelativePosition{{1}, 1, 0, {1, 2}}, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{38})}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());
    auto &score = harness::master_of(**document);
    REQUIRE(score.nstaves() == 2u);
    const auto *entered = score.find_cr({3, 2}, 4);
    REQUIRE((entered && entered->is_chord()));
    CHECK(engrave::score::to_chord(entered)->notes().front()->pitch() == 38);
}

TEST("LiveEdit/StaticSelectorErrorsDoNotStartABatch") {
    using namespace engrave;
    auto document = notation_score(1);
    REQUIRE(document);
    const auto revision = (*document)->revision();
    const auto invalid_ops = loia::Vec<Op>::of(
        Op(SetTimeSig{MeasureIndex{-1}, {3, 4}}), Op(RemoveStaff{StaffIndex{-1}}), Op(Remove{MeasureIndex{0}}), Op(Remove{StaffIndex{0}}),
        Op(Remove{RelativePosition{}}), Op(EnterNotes{RelativePosition{{-1}}, {1, 4}, {}}),
        Op(EnterNotes{RelativePosition{{0}, -1}, {1, 4}, {}}), Op(EnterNotes{RelativePosition{{0}, 0, -1}, {1, 4}, {}}),
        Op(EnterNotes{RelativePosition{{0}, 0, 0, {1, 0}}, {1, 4}, {}}), Op(EnterNotes{RelativePosition{{0}, 0, 0, {-1, 4}}, {1, 4}, {}}),
        Op(EnterNotes{RelativePosition{{0}, 0, 0, {1, max_fraction_term}}, {1, 4}, {}}),
        Op(AddSpannerToBarEnd{"HairPin", RelativePosition{}, {OpRef{3, 0}}, {}}));
    for (const Op &op : invalid_ops) {
        const auto edited = (*document)->edit(make_batch(InsertMeasures{{}, 1}, op), {.mode = EditMode::Prefix});
        REQUIRE(!edited);
        CHECK(edited.error().op_index == 1u);
        CHECK(edited.error().code == ErrorCode::INVALID_ARGUMENT);
        CHECK((*document)->revision() == revision);
    }
}

TEST("LiveEdit/MasterOnlyDeletionAndChordRestAnchorsRejectInvalidTargets") {
    using namespace engrave;
    auto document = notation_score(2);
    REQUIRE(document);
    REQUIRE((*document)->edit(make_batch(AddPart{"violin"}, GenerateExcerpts{loia::Vec<Ref>::of(Ref{OpRef{0, 0}})})));
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    REQUIRE(outline->excerpts.size() == 1u);
    const auto excerpt_outline = (*document)->outline(ScoreSel{outline->excerpts.front().id});
    REQUIRE(excerpt_outline);
    REQUIRE(excerpt_outline->measures.size() >= 2u);
    const auto excerpt_m0 = excerpt_outline->measures[0].id;
    const auto excerpt_m1 = excerpt_outline->measures[1].id;
    const auto master_m0 = outline->measures[0].id;
    const auto revision = (*document)->revision();

    for (const auto mode : {EditMode::Atomic, EditMode::Prefix}) {
        const auto removed = (*document)->edit(make_batch(RemoveMeasures{excerpt_m0, excerpt_m1}), {.mode = mode});
        REQUIRE(!removed);
        CHECK(removed.error().code == ErrorCode::INVALID_ARGUMENT);
        CHECK(!removed.error().poisoned);
        CHECK((*document)->revision() == revision);
    }

    const auto non_cr = (*document)->edit(make_batch(
        Add{SegmentAddress{master_m0, 0, 0, {0, 1}, "TimeSig"}, "Dynamic", make_props(Prop{"DYNAMIC_TYPE", loia::String("p")})}));
    REQUIRE(!non_cr);
    CHECK(non_cr.error().code == ErrorCode::INVALID_ARGUMENT);
    CHECK((*document)->revision() == revision);

    const auto neg_voice = (*document)->edit(
        make_batch(EnterNotes{SegmentAddress{master_m0, 0, -1, {0, 1}, "ChordRest"}, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})}));
    REQUIRE(!neg_voice);
    CHECK(neg_voice.error().code == ErrorCode::INVALID_ARGUMENT);
    CHECK(!neg_voice.error().position.has_value());
}

TEST("NotationEdits/SegmentLinesReachPickupAndFinalBarlines") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(2, true);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto pickup = harness::find_id(**document, "Measure");
    const auto final = harness::find_id(**document, "Measure",
                                        [](const auto &object) { return engrave::score::to_measure(&object)->tick() == Tick(1, 4); });
    const auto result = (*document)->edit(
        make_batch(EnterNotes{SegmentAddress{pickup, 0, 0, {0, 1}, "ChordRest"}, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})},
                   AddSpannerToBarEnd{"HairPin", OpRef{0, 0}, {final}, {}}, AddSpannerToBarEnd{"TextLine", OpRef{0, 0}, {pickup}, {}}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());
    auto check = [](engrave::score::Score &score) {
        const auto lines = score.spanner_list();
        REQUIRE(lines.size() == 2u);
        for (const auto *line : lines) {
            CHECK(line->tick() == Tick(0, 1));
            if (line->is_hairpin()) {
                CHECK(line->tick2() == Tick(5, 4));
            } else {
                CHECK(line->is_text_line());
                CHECK(line->tick2() == Tick(1, 4));
            }
            REQUIRE(!line->segments_empty());
        }
    };
    auto render = (*document)->render({.format = RenderFormat::SVG});
    REQUIRE(render, "{}", render.error().message.c_str());
    check(score);
    auto saved = (*document)->export_score({.format = Format::MSCZ});
    REQUIRE(saved, "{}", saved.error().message.c_str());
    auto reopened = g_engine->open(*saved);
    REQUIRE(reopened, "{}", reopened.error().message.c_str());
    render = (*reopened)->render({.format = RenderFormat::SVG});
    REQUIRE(render, "{}", render.error().message.c_str());
    check(harness::master_of(**reopened));

    const auto start = *result->ops[0].created[0];
    const auto rejected = (*document)->edit(make_batch(AddSpannerToBarEnd{"Slur", start, {final}, {}}));
    REQUIRE(!rejected);
    CHECK(rejected.error().code == ErrorCode::INVALID_ARGUMENT);
}

TEST("NotationEdits/MixedLineEndpointsKeepBothTracksOnTheStartStaffInLinkedScores") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(2);
    REQUIRE(document);
    const RelativePosition lead{{0}, 1};
    const RelativePosition second_voice{{0}, 1, 1};
    const RelativePosition other_staff{{0}, 0, 0, {1, 4}};
    const RelativePosition end{{0}, 1, 0, {1, 4}};
    const auto edited = (*document)->edit(make_batch(
        AddPart{"violin"}, EnterNotes{lead, {1, 4}, loia::Vec<Pitch>::of(Pitch{67})},
        EnterNotes{second_voice, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})}, EnterNotes{other_staff, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})},
        EnterNotes{end, {1, 4}, loia::Vec<Pitch>::of(Pitch{69})}, GenerateExcerpts{loia::Vec<Ref>::of(Ref{OpRef{0, 0}})},
        AddSpanner{"HairPin", OpRef{1, 0}, other_staff, {}}, AddSpanner{"TextLine", second_voice, OpRef{4, 0}, {}}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{} {}", edited->rejection->op_index, edited->rejection->error.message.c_str());
    auto check = [](engrave::score::MasterScore &master) {
        const auto scores = master.score_list();
        REQUIRE(scores.size() == 2u);
        REQUIRE(master.nstaves() == 2u);
        const auto *excerpt = scores.back();
        REQUIRE(excerpt->nstaves() == 1u);
        const auto master_lines = master.spanner_list();
        const auto excerpt_lines = excerpt->spanner_list();
        REQUIRE(master_lines.size() == 2u);
        REQUIRE(excerpt_lines.size() == 2u);
        for (const auto *line : master_lines) {
            INFO("{}", line->type_name());
            REQUIRE((line->is_hairpin() || line->is_text_line()));
            const unsigned voice = line->is_text_line() ? 1 : 0;
            CHECK(line->track() == 4u + voice);
            CHECK(line->effective_track2() == 4u + voice);
            const auto copy =
                loia::find_if(excerpt_lines.begin(), excerpt_lines.end(), [&](const auto *item) { return item->type() == line->type(); });
            REQUIRE(copy != excerpt_lines.end());
            const auto *copy_line = *copy;
            CHECK(line->find_linked_in_score(excerpt) == copy_line);
            CHECK(copy_line->track() == voice);
            CHECK(copy_line->effective_track2() == voice);
            for (const auto *linked : {line, copy_line}) {
                CHECK(linked->tick() == Tick(0, 1));
                CHECK(linked->tick2() == Tick(1, 4));
            }
        }
    };
    check(harness::master_of(**document));
    const auto saved = (*document)->export_score({.format = Format::MSCZ});
    REQUIRE(saved, "{}", saved.error().message.c_str());
    auto reopened = g_engine->open(*saved);
    REQUIRE(reopened, "{}", reopened.error().message.c_str());
    REQUIRE((*reopened)->render({.format = RenderFormat::SVG}));
    check(harness::master_of(**reopened));
}

TEST("NotationEdits/LyricsLineRequiresAnOwnerForEitherSpannerOperation") {
    using namespace engrave;
    auto document = notation_score(2);
    REQUIRE(document);
    const auto revision = (*document)->revision();
    const RelativePosition first{{0}};
    const auto ops = loia::Vec<Op>::of(Op(AddSpanner{"LyricsLine", first, RelativePosition{{1}}, {}}),
                                       Op(AddSpannerToBarEnd{"LyricsLine", first, {MeasureIndex{1}}, {}}));
    for (const Op &op : ops) {
        const auto result = (*document)->edit(make_batch(op));
        REQUIRE(!result);
        CHECK(result.error().code == ErrorCode::INVALID_ARGUMENT);
        CHECK(result.error().op_index == 0u);
        CHECK(result.error().message.contains("LyricsLine"));
        CHECK((*document)->revision() == revision);
        CHECK(harness::master_of(**document).spanner_list().empty());
    }
}

TEST("NotationEdits/PositionalAnchorsUsePrincipalChordsAtGraceOnsets") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(1);
    REQUIRE(document);
    const RelativePosition first{{0}};
    const RelativePosition second{{0}, 0, 0, {1, 4}};
    const auto edited = (*document)->edit(
        make_batch(EnterNotes{first, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})}, EnterNotes{second, {1, 4}, loia::Vec<Pitch>::of(Pitch{62})},
                   AddGraceChord{OpRef{0, 0}, {GraceKind::Acciaccatura, {1, 8}, loia::Vec<Pitch>::of(Pitch{65})}},
                   AddGraceChord{OpRef{1, 0}, {GraceKind::Grace8After, {1, 8}, loia::Vec<Pitch>::of(Pitch{67})}},
                   AddSpanner{"Slur", first, second, {}}, AddSpanner{"TextLine", OpRef{2, 1}, second, {}},
                   Add{second, "Articulation", make_props(Prop{"symbol", Enum{"articStaccatoAbove"}})}));
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection, "{} {}", edited->rejection->op_index, edited->rejection->error.message.c_str());
    auto &score = harness::master_of(**document);
    auto *from = score.find_cr(Tick(0, 1), 0);
    auto *to = score.find_cr(Tick(1, 4), 0);
    REQUIRE((from && from->is_chord()));
    REQUIRE((to && to->is_chord()));
    const auto *from_chord = engrave::score::to_chord(from);
    const auto *to_chord = engrave::score::to_chord(to);
    const auto before = from_chord->grace_notes_before();
    const auto after = to_chord->grace_notes_after();
    REQUIRE(before.size() == 1u);
    REQUIRE(after.size() == 1u);
    CHECK((*before.begin())->notes().front()->pitch() == 65);
    CHECK((*after.begin())->notes().front()->pitch() == 67);
    CHECK(to_chord->articulations().size() == 1u);
    CHECK((*after.begin())->articulations().empty());

    const auto spanners = score.spanner_list();
    REQUIRE(spanners.size() == 2u);
    for (const auto *spanner : spanners) {
        CHECK(spanner->tick() == Tick(0, 1));
        CHECK(spanner->tick2() == Tick(1, 4));
        if (spanner->is_slur()) {
            CHECK(spanner->start_element() == from);
            CHECK(spanner->end_element() == to);
        } else {
            REQUIRE(spanner->is_text_line());
            CHECK(spanner->start_segment() == from->segment());
            CHECK(spanner->end_segment() == to->segment());
        }
    }
}

TEST("NotationEdits/UnsupportedSpannerPropertiesRejectTheBatchBeforeMutation") {
    using namespace engrave;
    auto document = notation_score(2);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto first = harness::find_id(**document, "Rest");
    const auto last = harness::find_id(**document, "Rest", [&](const auto &object) { return &object == score.find_cr({1, 1}, 0); });
    const auto final = harness::find_id(**document, "Measure", [&](const auto &object) { return &object == score.last_measure(); });

    const auto invalid =
        loia::Vec<Op>::of(Op(AddSpannerToBarEnd{"HairPin", first, {final}, make_props(Prop{"visible", false}, Prop{"pitch", 60})}),
                          Op(AddSpanner{"HairPin", first, last, make_props(Prop{"pitch", 60})}),
                          Op(AddSpanner{"Slur", first, last, make_props(Prop{"pitch", 60})}));
    for (const auto &op : invalid) {
        const auto result = (*document)->edit(make_batch(SetProperty{first, "visible", false}, op), {.mode = EditMode::Prefix});
        REQUIRE(!result);
        CHECK(result.error().op_index == 1u);
        CHECK(result.error().code == ErrorCode::INVALID_ARGUMENT);
        CHECK(harness::property(**document, first, "visible") == Value{true});
        CHECK(score.spanner_list().empty());
    }
    const auto result = (*document)->edit(make_batch(AddSpannerToBarEnd{"HairPin", first, {final}, {}}), {.mode = EditMode::Prefix});
    REQUIRE(result, "{}", result.error().message.c_str());
    CHECK(!result->rejection);
    CHECK(score.spanner_list().size() == 1u);
}

TEST("NotationEdits/ExcerptSystemLinesKeepTheirLiveIdsAndGuitarLinesFollowStaffLinks") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(2);
    REQUIRE(document);
    auto &master = harness::master_of(**document);
    const auto part = harness::find_id(**document, "Part");
    const auto generated = (*document)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}));
    REQUIRE(generated, "{}", generated.error().message.c_str());
    REQUIRE(!generated->rejection, "{}", generated->rejection->error.message.c_str());
    const auto scores = master.score_list();
    REQUIRE(scores.size() == 2u);
    auto *excerpt = scores.back();
    const auto bar = [&](engrave::score::Score *score) {
        return harness::find_id(**document, "Measure", [&](const auto &object) { return &object == score->last_measure(); });
    };
    const auto rest = [&](engrave::score::Score *score) {
        return harness::find_id(**document, "Rest", [&](const auto &object) { return &object == score->find_cr({1, 1}, 0); });
    };
    const auto result = (*document)->edit(make_batch(AddVolta{bar(excerpt), bar(excerpt), loia::Vec<int>::of(1)},
                                                     AddSpannerToBarEnd{"GradualTempoChange", rest(excerpt), {bar(excerpt)}, {}},
                                                     AddSpannerToBarEnd{"Rasgueado", rest(&master), {bar(&master)}, {}},
                                                     AddSpannerToBarEnd{"HarmonicMark", rest(&master), {bar(&master)}, {}},
                                                     AddSpannerToBarEnd{"PickScrape", rest(&master), {bar(&master)}, {}}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());

    const auto types = loia::Vec<loia::StrView>::of("Volta", "GradualTempoChange", "Rasgueado", "HarmonicMark", "PickScrape");
    REQUIRE(result->ops.size() == types.size());
    for (auto *score : scores) CHECK(score->spanner_list().size() == types.size());
    for (loia::usize i = 0; i < types.size(); ++i) {
        INFO("{}", types[i]);
        REQUIRE(result->ops[i].created.size() == 1u);
        REQUIRE(result->ops[i].created.front());
        auto &object = harness::element(**document, *result->ops[i].created.front());
        REQUIRE(object.type_name() == types[i]);
        const auto *line = engrave::score::to_spanner(&object);
        auto *origin = i < 2 ? excerpt : &master;
        auto *other = i < 2 ? &master : excerpt;
        const auto originals = origin->spanner_list();
        CHECK(loia::find(originals.begin(), originals.end(), line) != originals.end());
        CHECK(line->score() == origin);
        CHECK(line->tick() == Tick(1, 1));
        CHECK(line->tick2() == Tick(2, 1));
        // An unattached original would leave a third member in the linked group.
        CHECK(line->link_list().size() == 2u);
        const auto copies = other->spanner_list();
        const auto linked = loia::find_if(copies.begin(), copies.end(), [&](const auto *copy) { return copy->type_name() == types[i]; });
        REQUIRE(linked != copies.end());
        CHECK(line->find_linked_in_score(other) == *linked);
        CHECK((*linked)->tick() == Tick(1, 1));
        CHECK((*linked)->tick2() == Tick(2, 1));
    }
}

TEST("NotationEdits/ShortEntryPreservesBothSidesOfAColoredInvisibleRest") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(1);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto part = harness::find_id(**document, "Part");
    const auto bar = harness::find_id(**document, "Measure");
    const auto rest = harness::find_id(**document, "Rest");
    const Color color{42, 82, 120, 255};
    const auto result = (*document)->edit(
        make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}, SetProperty{rest, "visible", false}, SetProperty{rest, "color", color},
                   EnterNotes{SegmentAddress{bar, 0, 0, {1, 4}, "ChordRest"}, {1, 4}, loia::Vec<Pitch>::of(Pitch{60})}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());
    for (auto *copy : score.score_list()) {
        for (const auto &[start, end] : {loia::Pair{Tick(0, 1), Tick(1, 4)}, loia::Pair{Tick(1, 2), Tick(1, 1)}}) {
            const auto *split = copy->find_cr(start, 0);
            REQUIRE((split && split->is_rest()));
            CHECK(split->tick() == start);
            CHECK(split->end_tick() == end);
            CHECK(!split->visible());
            CHECK(split->color().red() == 42);
            CHECK(split->color().green() == 82);
            CHECK(split->color().blue() == 120);
        }
    }
}

void expect_tied_chain(const engrave::score::Score &score, const loia::Vec<engrave::score::Fraction> &ticks,
                       engrave::score::Fraction final_end, const loia::Vec<int> &pitches) {
    loia::Vec<const engrave::score::Chord *> chords;
    for (const auto &tick : ticks) {
        const auto *piece = score.find_cr(tick, 0);
        REQUIRE((piece && piece->is_chord()));
        REQUIRE(piece->tick() == tick);
        const auto *chord = engrave::score::to_chord(piece);
        REQUIRE(chord->notes().size() == pitches.size());
        chords.push_back(chord);
    }
    CHECK(chords.back()->end_tick() == final_end);
    for (int pitch : pitches) {
        const engrave::score::Note *prev = nullptr;
        for (const auto *chord : chords) {
            const auto *note = chord->find_note(pitch);
            REQUIRE(note != nullptr);
            if (prev) {
                REQUIRE(prev->tie_for() != nullptr);
                CHECK(prev->tie_for()->start_note() == prev);
                CHECK(prev->tie_for()->end_note() == note);
                CHECK(note->tie_back() == prev->tie_for());
            } else {
                CHECK(note->tie_back() == nullptr);
            }
            prev = note;
        }
        CHECK(prev->tie_for() == nullptr);
    }
}

TEST("NotationEdits/ChordContinuationsTieEveryPitchAndPreserveTheLeadingRest") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    const auto pitches = pitches_of(67, 60, 64);
    for (const auto &[duration, piece_count] : {loia::Pair{F{1, 2}, 2u}, loia::Pair{F{23, 16}, 3u}}) {
        INFO("{}", piece_count);
        auto document = notation_score(3);
        REQUIRE(document);
        const auto part = harness::find_id(**document, "Part");
        const auto first_bar = harness::find_id(**document, "Measure");
        const auto first_rest = harness::find_id(**document, "Rest");
        const auto result =
            (*document)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}, SetProperty{first_rest, "visible", false},
                                         SetProperty{first_rest, "color", Color{42, 82, 120, 255}},
                                         EnterNotes{SegmentAddress{first_bar, 0, 0, {3, 4}, "ChordRest"}, duration, pitches}));
        REQUIRE((result && !result->rejection));
        const auto &ids = result->ops[3].created;
        REQUIRE(ids.size() == piece_count * 4);
        for (loia::usize i = 0; i < ids.size(); ++i) {
            auto &object = harness::element(**document, *ids[i]);
            if (i % 4 == 0)
                CHECK(object.is_chord());
            else
                CHECK(engrave::score::to_note(&object)->pitch() == pitches[(i % 4) - 1].pitch);
        }
        auto check = [&](engrave::score::MasterScore &master) {
            REQUIRE(master.score_list().size() == 2u);
            auto ticks = loia::Vec<Tick>::of(Tick(3, 4), Tick(1, 1));
            if (piece_count == 3) ticks.emplace_back(2, 1);
            for (auto *copy : master.score_list()) {
                for (const auto &[start, end] : {loia::Pair{Tick(0, 1), Tick(1, 2)}, loia::Pair{Tick(1, 2), Tick(3, 4)}}) {
                    auto *leading = copy->find_cr(start, 0);
                    REQUIRE((leading && leading->is_rest()));
                    CHECK(leading->end_tick() == end);
                    CHECK(!leading->visible());
                    CHECK(leading->color().red() == 42);
                }
                expect_tied_chain(*copy, ticks, piece_count == 3 ? Tick(35, 16) : Tick(5, 4), loia::Vec<int>::of(67, 60, 64));
            }
        };
        check(harness::master_of(**document));
        auto reopened = reopen_mscz(**document);
        REQUIRE(reopened);
        check(harness::master_of(**reopened));
    }

    // Within one measure, 21/32 splits into three tied written values (1/2 + 1/8 + 1/32).
    auto single = notation_score(1);
    REQUIRE(single);
    const auto res = (*single)->edit(make_batch(
        EnterNotes{SegmentAddress{harness::find_id(**single, "Measure"), 0, 0, {0, 1}, "ChordRest"}, {21, 32}, pitches_of(60, 64, 67)}));
    REQUIRE((res && !res->rejection));
    expect_tied_chain(harness::master_of(**single), loia::Vec<Tick>::of(Tick(0, 1), Tick(1, 2), Tick(5, 8)), Tick(21, 32),
                      loia::Vec<int>::of(60, 64, 67));
}

TEST("NotationEdits/RepeatBarlinesPatchLinkedScoresAndVoltasChooseThePass") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = notation_score(3);
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto part = harness::find_id(**document, "Part");
    loia::Vec<ElementId> bars;
    for (int b = 0; b < 3; ++b)
        bars.push_back(
            harness::find_id(**document, "Measure", [b](const auto &o) { return engrave::score::to_measure(&o)->tick() == Tick(b, 1); }));
    const auto traversal = [](const engrave::score::Score &s) {
        loia::Vec<int> order;
        for (const auto *seg : s.expanded_repeat_list())
            for (const auto *m : seg->measure_list()) order.push_back(m->tick().ticks() / Tick(1, 1).ticks());
        return order;
    };
    const auto apply = [&](auto &&...ops) {
        const auto res = (*document)->edit(make_batch(loia::forward<decltype(ops)>(ops)...));
        REQUIRE((res && !res->rejection));
    };
    CHECK(traversal(score) == (loia::Vec<int>::of(0, 1, 2)));
    apply(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}, SetRepeatBarlines{.measure = bars[0], .start = true},
          SetRepeatBarlines{.measure = bars[1], .end = true, .count = 3});
    for (auto *copy : score.score_list()) {
        CHECK(copy->first_measure()->repeat_start());
        CHECK(copy->tick2measure(Tick(1, 1))->repeat_end());
        CHECK(copy->tick2measure(Tick(1, 1))->repeat_count() == 3);
    }
    CHECK(traversal(score) == (loia::Vec<int>::of(0, 1, 0, 1, 0, 1, 2)));
    apply(SetRepeatBarlines{.measure = bars[1], .count = 2});
    CHECK(traversal(score) == (loia::Vec<int>::of(0, 1, 0, 1, 2)));
    apply(SetRepeatBarlines{.measure = bars[0], .start = false}, SetRepeatBarlines{.measure = bars[1], .end = false});
    CHECK(traversal(score) == (loia::Vec<int>::of(0, 1, 2)));
    const auto reject_crossing = [&](const AddVolta &volta) {
        const auto res = (*document)->edit(make_batch(volta), {.mode = EditMode::Prefix});
        REQUIRE((res && res->rejection));
        CHECK(res->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
        CHECK(res->applied == 0u);
        for (auto *copy : score.score_list()) CHECK(copy->spanner_list().empty());
    };
    apply(SetRepeatBarlines{.measure = bars[1], .start = true});
    reject_crossing(AddVolta{bars[0], bars[1], loia::Vec<int>::of(1), false});
    apply(SetRepeatBarlines{.measure = bars[1], .start = false, .end = true}, SetRepeatBarlines{.measure = bars[0], .start = true});
    reject_crossing(AddVolta{bars[0], bars[2], loia::Vec<int>::of(1)});
    apply(AddVolta{bars[1], bars[1], loia::Vec<int>::of(1)}, AddVolta{bars[2], bars[2], loia::Vec<int>::of(2), false});
    auto check = [&](engrave::score::MasterScore &master) {
        CHECK(traversal(master) == (loia::Vec<int>::of(0, 1, 0, 2)));
        for (auto *copy : master.score_list()) {
            const auto spans = copy->spanner_list();
            REQUIRE(spans.size() == 2u);
            for (loia::usize i = 0; i < spans.size(); ++i) {
                auto *volta = engrave::score::to_volta(spans[i]);
                const int pass = static_cast<int>(i + 1);
                CHECK(volta->tick() == Tick(pass, 1));
                CHECK(volta->tick2() == Tick(pass + 1, 1));
                CHECK(volta->endings() == (loia::Vec<int>::of(pass)));
                CHECK(volta->text() == loia::format("{}.", pass));
                CHECK(volta->volta_type() == (i == 0 ? engrave::score::Volta::Type::CLOSED : engrave::score::Volta::Type::OPEN));
            }
        }
    };
    check(score);
    auto reopened = reopen_mscz(**document);
    REQUIRE(reopened);
    check(harness::master_of(**reopened));
}

TEST("NotationEdits/GraceChordsPreserveWrittenSpellingAndOrderOnBothSides") {
    using namespace engrave;
    using namespace engrave::score;
    using Tick = engrave::score::Fraction;
    constexpr auto clarinet = R"(<Part id="1"><Staff/><trackName>Clarinet</trackName><Instrument id="clarinet">
<instrumentId>wind.reed.clarinet.bflat</instrumentId><transposeDiatonic>-1</transposeDiatonic><transposeChromatic>-2</transposeChromatic>
<Channel><program value="71"/></Channel></Instrument></Part>)";
    auto document = notation_score(1, false, clarinet);
    REQUIRE(document);
    const auto at = SegmentAddress{harness::find_id(**document, "Measure"), 0, 0, {0, 1}, "ChordRest"};
    const auto result = (*document)->edit(make_batch(
        GenerateExcerpts{loia::Vec<Ref>::of(Ref{harness::find_id(**document, "Part")})}, EnterNotes{at, {1, 4}, pitches_of(60)},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Acciaccatura, {1, 16}, loia::Vec<Pitch>::of(Pitch{61, TPC_D_B}, Pitch{66, TPC_F_S})}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Grace8After, {1, 8}, pitches_of(62)}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Appoggiatura, {1, 8}, pitches_of(63)}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Grace16After, {1, 16}, pitches_of(64)}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Grace4, {1, 4}, pitches_of(65)}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Grace32After, {1, 32}, pitches_of(67)}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Grace16, {1, 16}, pitches_of(68)}},
        AddGraceChord{OpRef{1, 0}, {GraceKind::Grace32, {1, 32}, pitches_of(69)}}));
    REQUIRE((result && !result->rejection));
    const auto &created = result->ops[2].created;
    REQUIRE(created.size() == 3u);
    CHECK(harness::element(**document, *created[0]).is_chord());
    CHECK(to_note(&harness::element(**document, *created[1]))->pitch() == 61);
    CHECK(to_note(&harness::element(**document, *created[2]))->pitch() == 66);

    auto check = [](MasterScore &master) {
        REQUIRE(master.score_list().size() == 2u);
        for (auto *score : master.score_list()) {
            const auto *chord = to_chord(score->find_cr(Tick(0, 1), 0));
            REQUIRE(chord != nullptr);
            const auto before = chord->grace_notes_before();
            const auto after = chord->grace_notes_after();
            REQUIRE(before.size() == 5u);
            REQUIRE(after.size() == 3u);
            const auto before_types = loia::Vec<NoteType>::of(NoteType::ACCIACCATURA, NoteType::APPOGGIATURA, NoteType::GRACE4,
                                                              NoteType::GRACE16, NoteType::GRACE32);
            const auto after_types = loia::Vec<NoteType>::of(NoteType::GRACE8_AFTER, NoteType::GRACE16_AFTER, NoteType::GRACE32_AFTER);
            for (loia::usize i = 0; i < before.size(); ++i) CHECK(before.at(i)->note_type() == before_types[i]);
            for (loia::usize i = 0; i < after.size(); ++i) CHECK(after.at(i)->note_type() == after_types[i]);
            const auto *flat = before.at(0)->find_note(61);
            const auto *sharp = before.at(0)->find_note(66);
            REQUIRE((flat && sharp));
            CHECK(flat->tpc1() == TPC_D_B);
            CHECK(flat->tpc2() == TPC_E_B);
            CHECK(sharp->tpc1() == TPC_F_S);
            CHECK(sharp->tpc2() == TPC_G_S);
            CHECK(before.at(1)->up_note()->pitch() == 63);
            CHECK(after.at(0)->up_note()->pitch() == 62);
            CHECK(after.at(2)->up_note()->pitch() == 67);
            CHECK(after.at(2)->ticks() == Tick(1, 32));
        }
    };
    check(harness::master_of(**document));
    auto reopened = reopen_mscz(**document);
    REQUIRE(reopened);
    check(harness::master_of(**reopened));

    const auto revision = (*document)->revision();
    CHECK((*document)
              ->edit(make_batch(AddGraceChord{*result->ops[1].created[0], {GraceKind::Grace16, {1, 8}, pitches_of(60)}}))
              .error()
              .code == ErrorCode::INVALID_ARGUMENT);
    for (const auto &target : {*created[0], harness::find_id(**document, "Rest")}) {
        const auto bad = (*document)->edit(make_batch(AddGraceChord{target, {GraceKind::Appoggiatura, {1, 8}, pitches_of(60)}}));
        REQUIRE((bad && bad->rejection));
        CHECK(bad->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
    }
    CHECK((*document)->revision() == revision);
}

loia::Optional<loia::Box<engrave::Document>> drum_score(loia::StrView drums = {}) {
    loia::String part = R"(<Part id="1"><Staff><StaffType group="percussion"><lines>5</lines></StaffType></Staff>
<trackName>Drums</trackName><Instrument id="drumset"><useDrumset>1</useDrumset>)";
    part += drums;
    part += "<Channel><program value=\"0\"/></Channel></Instrument></Part>";
    return notation_score(2, false, part);
}

TEST("NotationEdits/DrumEntryRejectsCrossingATupletBoundaryBeforeChangingTheScore") {
    using namespace engrave;
    using Tick = engrave::score::Fraction;
    auto document = drum_score();
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto bar = harness::find_id(**document, "Measure");
    const auto start = SegmentAddress{bar, 0, 0, {0, 1}, "ChordRest"};
    const auto inside = SegmentAddress{bar, 0, 0, {1, 4}, "ChordRest"};
    const auto setup = (*document)->edit(
        make_batch(EnterDrums{inside, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{36})}, AddTuplet{OpRef{0, 0}, OpRef{0, 0}, 3, 2}));
    REQUIRE(setup, "{}", setup.error().message.c_str());
    REQUIRE(!setup->rejection, "{}", setup->rejection->error.message.c_str());
    const auto *ordinary = score.find_cr(Tick(0, 1), 0);
    REQUIRE((ordinary && ordinary->is_rest()));
    REQUIRE(ordinary->tuplet() == nullptr);
    REQUIRE(ordinary->end_tick() == Tick(1, 4));
    const auto *tupleted = score.find_cr(Tick(1, 4), 0);
    REQUIRE((tupleted && tupleted->tuplet()));
    const auto before = exported(**document, Format::MSCX);
    const auto entries = loia::Vec<EnterDrums>::of(EnterDrums{start, {3, 8}, loia::Vec<DrumKey>::of(DrumKey{38})},
                                                   EnterDrums{inside, {1, 2}, loia::Vec<DrumKey>::of(DrumKey{38})});
    for (const auto &entry : entries) {
        const auto result = (*document)->edit(make_batch(entry), {.mode = EditMode::Prefix});
        REQUIRE(result, "{}", result.error().message.c_str());
        REQUIRE(result->rejection);
        CHECK(result->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
        CHECK(result->applied == 0u);
        CHECK(exported(**document, Format::MSCX) == before);
    }
    const auto result = (*document)->edit(make_batch(EnterDrums{start, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{38})}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());
    CHECK(score.find_cr(Tick(1, 4), 0) == tupleted);
}

TEST("NotationEdits/DrumEntryUsesKitAndRequestedVoice") {
    using namespace engrave;
    using namespace engrave::score;
    using Tick = engrave::score::Fraction;
    auto document = drum_score();
    REQUIRE(document);
    auto &score = harness::master_of(**document);
    const auto bar = harness::find_id(**document, "Measure");
    const auto at = SegmentAddress{bar, 0, 0, {1, 4}, "ChordRest"};
    const auto result =
        (*document)->edit(make_batch(EnterDrums{at, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{36}, DrumKey{42}, DrumKey{38})}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());
    const auto *leading = score.find_cr(Tick(0, 1), 0);
    REQUIRE((leading && leading->is_rest()));
    CHECK(leading->end_tick() == Tick(1, 4));
    const auto *entry = score.find_cr(Tick(1, 4), 0);
    REQUIRE((entry && entry->is_chord()));
    const auto *chord = to_chord(entry);
    REQUIRE(chord->notes().size() == 3u);
    CHECK(chord->stem_direction() == DirectionV::DOWN);

    struct DrumMapping {
        int key;
        int line;
        NoteHeadGroup head;
    };

    const DrumMapping mapping[] = {
        {36, 7, NoteHeadGroup::HEAD_NORMAL}, {42, -1, NoteHeadGroup::HEAD_CROSS}, {38, 3, NoteHeadGroup::HEAD_NORMAL}};
    for (const auto &[key, line, head] : mapping) {
        const auto *note = chord->find_note(key);
        REQUIRE(note != nullptr);
        CHECK(note->line() == line);
        CHECK(note->head_group() == head);
    }

    const auto revision = (*document)->revision();
    const auto out_of_range = (*document)->edit(make_batch(EnterDrums{at, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{128})}));
    REQUIRE(!out_of_range);
    CHECK(out_of_range.error().code == ErrorCode::INVALID_ARGUMENT);
    const auto invalid_entries = loia::Vec<EnterDrums>::of(EnterDrums{at, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{127})},
                                                           EnterDrums{at, {1, 1}, loia::Vec<DrumKey>::of(DrumKey{36})});
    for (const auto &invalid : invalid_entries) {
        const auto result = (*document)->edit(make_batch(invalid));
        REQUIRE(result);
        REQUIRE(result->rejection);
        CHECK(result->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
    }
    CHECK((*document)->revision() == revision);
    const auto replace = (*document)->edit(make_batch(EnterDrums{at, {1, 4}, {}}));
    REQUIRE(replace);
    REQUIRE(!replace->rejection, "{}", replace->rejection->error.message.c_str());
    auto *replaced = score.find_cr(Tick(1, 4), 0);
    REQUIRE((replaced && replaced->is_rest()));

    auto pitched = notation_score(1);
    REQUIRE(pitched);
    const auto pitched_bar = harness::find_id(**pitched, "Measure");
    const auto wrong_staff = (*pitched)->edit(
        make_batch(EnterDrums{SegmentAddress{pitched_bar, 0, 0, {0, 1}, "ChordRest"}, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{36})}));
    REQUIRE(wrong_staff);
    REQUIRE(wrong_staff->rejection);
    CHECK(wrong_staff->rejection->error.code == ErrorCode::INVALID_ARGUMENT);
}

TEST("NotationEdits/CustomDrumkitMapsKeysAfterSaveAndReopen") {
    using namespace engrave;
    using namespace engrave::score;
    using Tick = engrave::score::Fraction;
    auto document =
        drum_score(R"(<Drum pitch="36"><name>High drum</name><head>diamond</head><line>-4</line><stem>1</stem><voice>0</voice></Drum>
<Drum pitch="72"><name>Low drum</name><head>cross</head><line>10</line><stem>2</stem><voice>1</voice></Drum>)");
    REQUIRE(document);
    const auto bar = harness::find_id(**document, "Measure");
    const auto result = (*document)->edit(
        make_batch(EnterDrums{SegmentAddress{bar, 0, 2, {1, 2}, "ChordRest"}, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{36}, DrumKey{72})}));
    REQUIRE(result, "{}", result.error().message.c_str());
    REQUIRE(!result->rejection, "{}", result->rejection->error.message.c_str());
    auto check = [](MasterScore &score) {
        const auto *piece = score.find_cr(Tick(1, 2), 2);
        REQUIRE((piece && piece->is_chord()));
        CHECK(piece->track() == 2u);
        const auto *chord = to_chord(piece);
        REQUIRE(chord->notes().size() == 2u);
        CHECK(chord->stem_direction() == DirectionV::UP);
        const auto *high = chord->find_note(36);
        const auto *low = chord->find_note(72);
        REQUIRE((high && low));
        CHECK(high->head_group() == NoteHeadGroup::HEAD_DIAMOND);
        CHECK(high->line() == -4);
        CHECK(low->head_group() == NoteHeadGroup::HEAD_CROSS);
        CHECK(low->line() == 10);
    };
    check(harness::master_of(**document));
    const auto saved = (*document)->export_score({.format = Format::MSCZ});
    REQUIRE(saved);
    auto reopened = g_engine->open(*saved);
    REQUIRE(reopened, "{}", reopened.error().message.c_str());
    check(harness::master_of(**reopened));
}

} // namespace

TEST("Open/UnicodeFilenameLyricsAndNonBmpRoundTrip") {
    const loia::String text = "\xe9\x9f\xb3\xe6\xa5\xbd \xf0\x9d\x84\x9e \xf0\x9f\x98\x80";
    const loia::String xml = "<?xml version=\"1.0\" encoding=\"utf-8\"?><score-partwise version=\"4.0\">"
                             "<part-list><score-part id=\"P1\"><part-name>Piano</part-name></score-part></part-list>"
                             "<part id=\"P1\"><measure number=\"1\"><attributes><divisions>1</divisions>"
                             "<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>"
                             "</attributes><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration>"
                             "<type>whole</type><lyric><text>" +
                             text + "</text></lyric></note></measure></part></score-partwise>";
    const auto cwd = engrave::fs::current_path();
    REQUIRE(cwd);
    const auto path = engrave::fs::join(*cwd, loia::String(text) + ".musicxml");

    struct Cleanup {
        loia::String p;

        ~Cleanup() { loia::ignore = engrave::fs::remove(p); }
    } cleanup{path};

    REQUIRE(engrave::fs::write_file_string(path, loia::StrView(xml)));
    auto document = g_engine->open(path);
    REQUIRE(document, "{}", document.error().message.c_str());
    const auto saved = (*document)->export_score({.format = Format::MSCZ});
    REQUIRE(saved, "{}", saved.error().message.c_str());
    auto reopened = g_engine->open(*saved);
    REQUIRE(reopened, "{}", reopened.error().message.c_str());
    CHECK(exported(**reopened, Format::MUSIC_XML).contains(text));
    const auto render = (*reopened)->render({.format = engrave::RenderFormat::SVG});
    REQUIRE(render, "{}", render.error().message.c_str());
}

TEST("Export/LegacyBendPitchLabelsAndExtremeCurvesRenderAndExport") {
    using engrave::score::Bend;
    for (const auto &[cents, label] : {
             loia::Pair{0, ""},
             loia::Pair{12, ""},
             loia::Pair{13, "1/4"},
             loia::Pair{25, "1/4"},
             loia::Pair{50, "1/2"},
             loia::Pair{75, "3/4"},
             loia::Pair{100, "full"},
             loia::Pair{300, "3"},
             loia::Pair{312, "3"},
             loia::Pair{313, "3 1/4"},
             loia::Pair{386, "3 3/4"},
             loia::Pair{-12, ""},
             loia::Pair{-13, "-1/4"},
             loia::Pair{-25, "-1/4"},
             loia::Pair{-100, "-full"},
             loia::Pair{-1090, "-11"},
             loia::Pair{loia::min_value<int>(), "-21474836 1/2"},
             loia::Pair{loia::max_value<int>(), "21474836 1/2"},
         })
        CHECK(Bend::pitch_label(cents) == label, "{}", cents);

    constexpr loia::StrView mscx = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.60"><Score><Division>480</Division>
<Part id="1"><Staff id="1"><StaffType group="pitched"><name>stdNormal</name></StaffType></Staff>
<trackName>Voice</trackName><Instrument id="voice"><trackName>Voice</trackName><Channel/></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc>
<Bend><point time="0" pitch="-1090" vibrato="0"/><point time="30" pitch="-100" vibrato="0"/><point time="60" pitch="0" vibrato="0"/></Bend></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc>
<Bend><point time="0" pitch="0" vibrato="0"/><point time="30" pitch="386" vibrato="0"/><point time="60" pitch="386" vibrato="0"/></Bend></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>69</pitch><tpc>17</tpc><Bend/></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>71</pitch><tpc>19</tpc><Bend><point time="0" pitch="-200" vibrato="0"/></Bend></Note></Chord>
</voice></Measure></Staff></Score></museScore>)xml";
    auto document = g_engine->open(bytes_of(mscx), {.format = Format::MSCX});
    REQUIRE(document, "{}", document.error().message.c_str());
    const auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
    const auto pdf = (*document)->render({.format = engrave::RenderFormat::PDF});
    const auto mxl = (*document)->export_score({.format = Format::MUSIC_XML});
    const auto midi = (*document)->export_score({.format = Format::MIDI});
    REQUIRE((svg && !svg->pages.empty() && pdf && !pdf->document.empty() && mxl && !mxl->empty() && midi && !midi->empty()));
}
