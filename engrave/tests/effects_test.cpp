// SPDX-License-Identifier: GPL-3.0-only
// Failure-policy tests: missing painter fonts, the 4.70 export fail_on_loss
// policy, MscWriter error latching, and the internal mu::iex::OnImportDiagnostic hook.

#include <cairo/cairo.h>
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.draw;
import engrave.score.dom;
import engrave.io.mscx;
import engrave.io.effects;
import engrave.test_core;

using namespace read_test;

namespace {

bool draw_glyph(engrave::base::draw::CairoFontCache &cache, cairo_t *cr, const char *family) {
    engrave::base::draw::Painter painter(cr, cache);
    engrave::base::draw::Font font(engrave::base::draw::Font::FontFamily(family), engrave::base::draw::Font::Type::TEXT);
    font.set_point_size_f(12.0);
    painter.set_font(font);
    painter.draw_text(engrave::base::PointF(2.0, 16.0), loia::StrView("A"));
    return !painter.has_error() && painter.end_draw();
}

bool draw_image(engrave::base::draw::CairoFontCache &cache, const char *family) {
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 32, 32);
    cairo_t *cr = cairo_create(surface);
    const bool ok = draw_glyph(cache, cr, family);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    return ok;
}

loia::String write470_sibling(loia::StrView name) { return engrave::fs::join(engrave::fs::parent_path(write470_fixture()), name); }

engrave::Result<engrave::ExportOutput> export_470(engrave::Document &doc, bool fail_on_loss, engrave::CaptureOptions capture = {}) {
    return doc.export_score_with_warnings(
        {.format = engrave::Format::MSCX, .capture = loia::move(capture), .native_version = "4.70", .fail_on_loss = fail_on_loss});
}

bool same_warnings(const loia::Vec<engrave::ExportWarning> &a, const loia::Vec<engrave::ExportWarning> &b) {
    if (a.size() != b.size()) return false;
    for (loia::usize i = 0; i < a.size(); ++i) {
        if (a[i].code != b[i].code || a[i].message != b[i].message || a[i].object != b[i].object) return false;
    }
    return true;
}

bool same_error(const engrave::Error &a, const engrave::Error &b) {
    return a.code == b.code && a.reason == b.reason && a.message == b.message && same_warnings(a.export_warnings, b.export_warnings);
}

} // namespace

TEST("Painter/TransformTracksMatrixChanges") {
    using engrave::base::PointF;
    using engrave::base::draw::Transform;
    const PointF point(2.0, 4.0);
    Transform transform;
    transform.translate(5.0, 7.0).scale(2.0, 3.0);
    CHECK(transform.map(point) == PointF(9.0, 19.0));
    transform.rotate(90.0);
    CHECK(transform.inverted().map(transform.map(point)) == point);
    transform.reset();
    CHECK(transform.map(point) == point);
    transform *= 2.0;
    CHECK(transform.map(point) == point);
    transform.set_matrix(1.0, 0.0, 0.5, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0);
    CHECK(transform.map(point) == PointF(1.0, 2.0));
}

TEST("Painter/MissingFontFailsAndRegisteredFaceOutlivesItsCache") {
    auto font_bytes = engrave::fs::read_file_bytes(engrave::fs::join(g_assets, "fonts/FreeSerif.ttf"));
    REQUIRE(font_bytes, "{}", font_bytes.error().message.c_str());
    REQUIRE(!font_bytes->empty());

    const cairo_rectangle_t extents{0.0, 0.0, 32.0, 32.0};
    cairo_surface_t *recording = cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &extents);
    REQUIRE(cairo_surface_status(recording) == CAIRO_STATUS_SUCCESS);
    {
        engrave::base::draw::FontRegistry db;
        db.set_runtime_font(engrave::base::draw::FontDataKey(engrave::base::draw::Font::FontFamily("FreeSerif"), false, false),
                            loia::make_arc<const loia::Vec<loia::u8>>(loia::move(*font_bytes)));
        db.set_default_font(engrave::base::draw::Font::Type::TEXT,
                            engrave::base::draw::FontDataKey(engrave::base::draw::Font::FontFamily("MissingDefaultFamily"), false, false));
        engrave::base::draw::CairoFontCache cache(db);

        // An unregistered family with no usable default fails, and the failure is not cached as a face.
        CHECK(!draw_image(cache, "NoSuchFamily"));
        CHECK(draw_image(cache, "FreeSerif"));
        CHECK(!draw_image(cache, "NoSuchFamily"));

        cairo_t *rec_cr = cairo_create(recording);
        CHECK(draw_glyph(cache, rec_cr, "FreeSerif"));
        cairo_destroy(rec_cr);
    }
    // The cache, the database and the published table are gone; the recorded
    // Cairo face alone keeps the registered bytes alive for replay.
    cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 32, 32);
    cairo_t *img_cr = cairo_create(image);
    cairo_set_source_surface(img_cr, recording, 0.0, 0.0);
    cairo_paint(img_cr);
    CHECK(cairo_status(img_cr) == CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(image);
    const unsigned char *pixels = cairo_image_surface_get_data(image);
    const int byte_count = cairo_image_surface_get_stride(image) * cairo_image_surface_get_height(image);
    bool has_ink = false;
    for (int i = 0; i < byte_count; ++i) {
        if (pixels[i] != 0) {
            has_ink = true;
            break;
        }
    }
    CHECK(has_ink);
    cairo_destroy(img_cr);
    cairo_surface_destroy(image);
    cairo_surface_destroy(recording);
}

TEST("Tier1Effects/MscWriterSetErrorSuppressesContainerXmlAndClosedWriterFails") {
    using namespace engrave::score;

    // P1-7: Marking MscWriter as failed suppresses META-INF/container.xml emission during close().
    {
        loia::Vec<loia::u8> archive_bytes;
        engrave::base::io::Buffer archive_buf(&archive_bytes);
        REQUIRE(archive_buf.open(engrave::base::io::IODevice::WRITE_ONLY));

        MscWriter::Params params;
        params.device = &archive_buf;
        params.main_file_name = "score.mscx";
        params.mode = MscIoMode::ZIP;
        MscWriter writer(params);
        REQUIRE(writer.open());

        const loia::u8 style_bytes[] = {'<', 'm', 's', '/', '>'};
        writer.write_style_file(loia::Span<const loia::u8>(style_bytes, sizeof(style_bytes)));
        writer.set_error();
        writer.close();
        CHECK(writer.has_error());

        archive_buf.close();
        REQUIRE(archive_buf.open(engrave::base::io::IODevice::READ_ONLY));
        engrave::base::ZipReader reader(&archive_buf);
        CHECK(!reader.file_exists("META-INF/container.xml"));
    }

    // P1-8: Writer::write_score against a closed IODevice must latch error and return false.
    {
        auto doc = g_engine->open(as_bytes(read_text(write470_fixture())));
        REQUIRE(doc);
        auto &master = master_of(**doc);

        loia::Vec<loia::u8> out;
        engrave::base::io::Buffer closed_buf(&out);
        CHECK(!closed_buf.is_open());
        CHECK(!write::Writer().write_score(&master, &closed_buf));
        CHECK(out.empty());
    }
}

TEST("Export470/FailOnLossRefusesDegradationsBeforeSerialization") {
    using Stage = engrave::ExportProgress::Stage;

    // A clean score exports identically under either policy.
    {
        auto doc = open_path(write470_fixture());
        REQUIRE(doc);
        const auto lenient = export_470(**doc, false);
        const auto strict = export_470(**doc, true);
        REQUIRE(lenient, "{}", lenient.error().message.c_str());
        REQUIRE(strict, "{}", strict.error().message.c_str());
        CHECK(strict->warnings.empty());
        CHECK(strict->bytes == lenient->bytes);
        const auto bytes = (*doc)->export_score({.format = engrave::Format::MSCX, .native_version = "4.70"});
        REQUIRE(bytes);
        CHECK(*bytes == lenient->bytes);
    }

    // Four instrument group-name overrides are documented degradations.
    auto doc = open_path(write470_sibling("four_flutes.mscx"));
    REQUIRE(doc);
    const auto lenient = export_470(**doc, false);
    REQUIRE(lenient, "{}", lenient.error().message.c_str());
    CHECK(!lenient->bytes.empty());
    REQUIRE(lenient->warnings.size() == 4u);
    for (const auto &w : lenient->warnings) CHECK(w.code == "B470_INSTRUMENT_GROUP_NAME_DROPPED");

    // fail_on_loss refuses with the same normalized warnings, in order, and no bytes.
    const auto strict = export_470(**doc, true);
    REQUIRE(!strict);
    CHECK(strict.error().code == ErrorCode::UNSUPPORTED);
    CHECK(strict.error().reason == engrave::Reason::EXPORT_LOSSY_REFUSED, "{}", strict.error().message.c_str());
    CHECK(same_warnings(strict.error().export_warnings, lenient->warnings));

    // The byte-only overload always fails on loss, even when the caller clears the flag.
    for (const bool flag : {false, true}) {
        const auto bytes = (*doc)->export_score({.format = engrave::Format::MSCX, .native_version = "4.70", .fail_on_loss = flag});
        REQUIRE(!bytes);
        CHECK(same_error(bytes.error(), strict.error()));
    }

    // The refusal happens after planning and before serialization starts.
    for (const bool fail_on_loss : {false, true}) {
        bool serialized = false;
        const auto res = export_470(**doc, fail_on_loss, {.cancelled = [&] {
            serialized |= engrave::export_progress().stage == Stage::SERIALIZING;
            return false;
        }});
        CHECK(bool(res) == !fail_on_loss);
        CHECK(serialized == !fail_on_loss);
        if (!res) CHECK(same_error(res.error(), strict.error()));
    }

    // Budget and cancellation failures during planning take precedence over the loss refusal.
    for (const bool fail_on_loss : {false, true}) {
        expect_code(export_470(**doc, fail_on_loss, {.max_working_bytes = 1}), ErrorCode::RESOURCE_LIMIT, "planning budget");
        expect_code(export_470(**doc, fail_on_loss, {.cancelled = [] { return engrave::export_progress().stage == Stage::CONVERTING; }}),
                    ErrorCode::CANCELLED, "planning cancel");
    }
}

TEST("Export470/HardRefusalsIgnoreFailOnLoss") {
    using namespace engrave::score;

    loia::Vec<engrave::ExportWarning> warnings;
    const auto expect_refused = [&warnings](engrave::Document &doc, const char *code, loia::StrView message) {
        warnings.clear();
        const auto lenient = export_470(doc, false);
        const auto strict = export_470(doc, true);
        REQUIRE(!lenient);
        REQUIRE(!strict);
        CHECK(lenient.error().code == ErrorCode::UNSUPPORTED);
        CHECK(lenient.error().message.view().starts_with(message), "{}", lenient.error().message.c_str());
        REQUIRE(!lenient.error().export_warnings.empty());
        CHECK(lenient.error().export_warnings.back().code == code);
        CHECK(same_error(strict.error(), lenient.error()));
        warnings = lenient.error().export_warnings;
    };

    // A score-level mask is a visual loss, but an explicit tie mask still refuses export.
    {
        auto doc = open_path(write470_sibling("ties.mscx"));
        REQUIRE(doc);
        master_of(**doc).mut_style().set(Sid::MASK_TIES, true);
        const auto lenient = export_470(**doc, false);
        REQUIRE(lenient);
        REQUIRE(lenient->warnings.size() == 1u);
        CHECK(lenient->warnings[0].code == engrave::export_warning_code::mask_style_dropped);
        const auto strict = export_470(**doc, true);
        REQUIRE(!strict);
        CHECK(strict.error().reason == engrave::Reason::EXPORT_LOSSY_REFUSED);
        CHECK(same_warnings(strict.error().export_warnings, lenient->warnings));

        auto *tie = to_chord(master_of(**doc).first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->tie_for();
        REQUIRE(tie);
        tie->set_mask_slur_tie(AutoOnOff::ON);
        expect_refused(**doc, "B470_UNSUPPORTED_FEATURE", "This score contains content the 4.70 writer cannot convert.");
        REQUIRE(warnings.size() == 2u);
        CHECK(warnings.front().code == engrave::export_warning_code::mask_style_dropped);
        CHECK((warnings.back().object && warnings.back().object->kind == "tie"));
        master_of(**doc).mut_style().set(Sid::MASK_TIES, false);
        expect_refused(**doc, "B470_UNSUPPORTED_FEATURE", "This score contains content the 4.70 writer cannot convert.");

        // Degradations precede the unsupported feature under either policy.
        auto &master = master_of(**doc);
        REQUIRE(master.first_measure() != nullptr);
        RangeLock lock(master.first_measure(), master.first_measure());
        master.add_page_lock(lock);
        expect_refused(**doc, "B470_UNSUPPORTED_FEATURE", "This score contains content the 4.70 writer cannot convert.");
        REQUIRE(warnings.size() == 2u);
        CHECK(warnings.front().code == "B470_PAGE_LOCK_DROPPED");
        master.remove_page_lock(lock);
    }

    // Tied notes with different pitches.
    {
        auto doc = open_path(write470_sibling("ties_mismatched.mscx"));
        REQUIRE(doc);
        expect_refused(**doc, "B470_INVALID_TIE", "Cannot write 4.70: tied notes have different pitches.");
        CHECK(warnings.size() == 1u);
    }
}

TEST("Tier1Effects/OnImportDiagnosticDefaultAbortsAndSkipRecovers") {
    using namespace engrave::io;

    // Solfege notehead-text on a note with no pitch step triggers OnImportDiagnostic in MusicXML pass 2.
    constexpr loia::StrView malformed_notehead = R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <part-list>
    <score-part id="P1"><part-name>Piano</part-name></score-part>
  </part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>
      <note>
        <pitch><step>Z</step><octave>4</octave></pitch>
        <duration>4</duration>
        <type>whole</type>
        <notehead-text><display-text>Do</display-text></notehead-text>
      </note>
    </measure>
  </part>
</score-partwise>)";

    // Default (no EffectScope): the tag's own default aborts, and so does the import.
    REQUIRE(!loia::has_handler<OnImportDiagnostic>());
    CHECK(loia::perform<OnImportDiagnostic>(OnImportDiagnostic::Request{}) == ImportRecovery::Abort);
    const auto default_res = g_engine->open(as_bytes(malformed_notehead), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(!default_res);
    CHECK(default_res.error().code == ErrorCode::INVALID_INPUT);
    // The parser's own message reaches the caller.
    CHECK(default_res.error().message.contains("invalid MusicXML pitch step"), "{}", default_res.error().message.c_str());

    // Explicit Abort handler: invoked with the diagnostic detail and rejects.
    int abort_calls = 0;
    loia::String seen_detail;
    {
        const auto handler = [&](const OnImportDiagnostic::Request &req) noexcept {
            ++abort_calls;
            seen_detail = loia::String(req.detail);
            return ImportRecovery::Abort;
        };
        loia::EffectScope<OnImportDiagnostic> scope(handler);
        const auto abort_res = g_engine->open(as_bytes(malformed_notehead), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(!abort_res);
        CHECK(abort_res.error().code == ErrorCode::INVALID_INPUT);
    }
    CHECK(abort_calls >= 1);
    CHECK(seen_detail == "invalid MusicXML pitch step");

    // Explicit Skip handler: recovers and opens the score cleanly.
    int skip_calls = 0;
    {
        const auto handler = [&](const OnImportDiagnostic::Request &) noexcept {
            ++skip_calls;
            return ImportRecovery::Skip;
        };
        loia::EffectScope<OnImportDiagnostic> scope(handler);
        const auto skip_res = g_engine->open(as_bytes(malformed_notehead), {.format = engrave::Format::MUSIC_XML});
        REQUIRE(skip_res, "{}", skip_res.error().message.c_str());
    }
    CHECK(skip_calls >= 1);
}

TEST("Tier1Effects/MusicXmlImportFailureCarriesTheParserMessage") {
    constexpr loia::StrView timewise = R"(<?xml version="1.0" encoding="UTF-8"?>
<score-timewise version="4.0"><part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list></score-timewise>)";
    const auto res = g_engine->open(as_bytes(timewise), {.format = engrave::Format::MUSIC_XML});
    REQUIRE(!res);
    CHECK(res.error().code == ErrorCode::INVALID_INPUT);
    CHECK(res.error().message.contains("not a MusicXML score-partwise file"), "{}", res.error().message.c_str());
}
