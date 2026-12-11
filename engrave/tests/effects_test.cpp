// SPDX-License-Identifier: GPL-3.0-only
// Unit tests for Stage 3 Tier-1 loia::EffectScope hooks:
//   - muse::draw::OnMissingFont
//   - mu::engraving::write::OnLossyFeature
//   - mu::iex::OnImportDiagnostic

#include <cairo/cairo.h>
#include <loia/macros/test.h>

import loia;
import loia.test;
import muse.global;
import muse.draw;
import engrave.engraving.dom;
import engrave.engraving.rw;
import engrave.iex.effects;
import engrave.test_core;

using namespace read_test;

TEST("Tier1Effects/OnMissingFontProvidesScopedFallbackWithoutPoisoningCache") {
    const auto font_path = engrave::fs::join(g_assets, "fonts/FreeSerif.ttf");
    const auto font_bytes = engrave::fs::read_file_bytes(font_path);
    REQUIRE(font_bytes, "{}", font_bytes.error().message.c_str());
    REQUIRE(!font_bytes->empty());

    music::RuntimeFontsDatabase empty_db(loia::make_arc<const music::ActiveTable>());
    empty_db.set_default_font(muse::draw::Font::Type::TEXT,
                              muse::draw::FontDataKey(muse::draw::Font::FontFamily("MissingDefaultTier1Family"), false, false));
    muse::draw::CairoFontCache cache(empty_db);

    const auto draw_missing = [&]() -> bool {
        cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 32, 32);
        cairo_t *cr = cairo_create(surface);
        bool ok = false;
        {
            muse::draw::Painter painter(cr, cache);
            muse::draw::Font font(muse::draw::Font::FontFamily("NoSuchTier1Family"), muse::draw::Font::Type::TEXT);
            font.set_point_size_f(12.0);
            painter.set_font(font);
            painter.draw_text(muse::PointF(2.0, 16.0), loia::StrView("A"));
            ok = !painter.has_error() && painter.end_draw();
        }
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
        return ok;
    };

    // Default (no EffectScope): missing font fails.
    CHECK(!draw_missing());

    // Scoped handler supplies temporary fallback bytes freed before Cairo replays/rasterizes the glyphs.
    int calls = 0;
    loia::String seen_family;
    const cairo_rectangle_t extents{0.0, 0.0, 32.0, 32.0};
    cairo_surface_t *recording = cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &extents);
    REQUIRE(cairo_surface_status(recording) == CAIRO_STATUS_SUCCESS);
    {
        loia::Optional<loia::Vec<loia::u8>> temp_bytes = *font_bytes;
        const auto handler = [&](const muse::draw::OnMissingFont::Request &req) noexcept -> loia::Optional<muse::draw::FontData> {
            ++calls;
            seen_family = loia::String(req.family);
            muse::draw::FontData data;
            data.key = muse::draw::FontDataKey(muse::draw::Font::FontFamily("FreeSerif"), false, false);
            data.data = loia::Span<const loia::u8>(temp_bytes->data(), temp_bytes->size());
            return data;
        };
        loia::EffectScope<muse::draw::OnMissingFont> scope(handler);
        CHECK(draw_missing());

        cairo_t *rec_cr = cairo_create(recording);
        {
            muse::draw::Painter painter(rec_cr, cache);
            muse::draw::Font font(muse::draw::Font::FontFamily("NoSuchTier1Family"), muse::draw::Font::Type::TEXT);
            font.set_point_size_f(12.0);
            painter.set_font(font);
            painter.draw_text(muse::PointF(2.0, 16.0), loia::StrView("A"));
            CHECK(!painter.has_error());
            CHECK(painter.end_draw());
        }
        cairo_destroy(rec_cr);

        // Poison and free the temporary font bytes before rendering the recorded glyphs.
        loia::fill(temp_bytes->begin(), temp_bytes->end(), static_cast<loia::u8>(0xDD));
        temp_bytes.reset();
    }
    CHECK(calls >= 1);
    CHECK(seen_family == "nosuchtier1family");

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

    // Outside the scope: fallback was not persistently cached, so default failure returns.
    CHECK(!draw_missing());
}

TEST("Tier1Effects/MscWriterSetErrorSuppressesContainerXmlAndClosedWriterFails") {
    using namespace mu::engraving;

    // P1-7: Marking MscWriter as failed suppresses META-INF/container.xml emission during close().
    {
        loia::Vec<loia::u8> archive_bytes;
        muse::io::Buffer archive_buf(&archive_bytes);
        REQUIRE(archive_buf.open(muse::io::IODevice::WRITE_ONLY));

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
        REQUIRE(archive_buf.open(muse::io::IODevice::READ_ONLY));
        muse::ZipReader reader(&archive_buf);
        CHECK(!reader.file_exists("META-INF/container.xml"));
    }

    // P1-8: Writer::write_score against a closed IODevice must latch error and return false.
    {
        auto doc = g_engine->open(as_bytes(read_text(write470_fixture())));
        REQUIRE(doc);
        auto &master = master_of(**doc);

        loia::Vec<loia::u8> out;
        muse::io::Buffer closed_buf(&out);
        CHECK(!closed_buf.is_open());
        CHECK(!write::Writer().write_score(&master, &closed_buf));
        CHECK(out.empty());
    }
}

TEST("Tier1Effects/OnLossyFeatureOverridesRefusalAndWarningPolicy") {
    using namespace mu::engraving;
    using namespace mu::engraving::write;

    const auto export_470 = [](engrave::Document &doc) {
        return doc.export_score_with_warnings({.format = engrave::Format::MSCX, .native_version = "4.70"});
    };

    // 1. Default-refused feature (active MASK_TIES on a score with ties).
    const auto ties_path = engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties.mscx");
    auto doc = open_path(ties_path);
    REQUIRE(doc);
    auto &score = master_of(**doc);
    score.style().set(Sid::MASK_TIES, true);

    const auto default_res = export_470(**doc);
    REQUIRE(!default_res);
    CHECK(default_res.error().code == ErrorCode::UNSUPPORTED);

    // Override refusal -> Warn: export succeeds and preserves the warning.
    int warn_calls = 0;
    {
        const auto handler = [&](const OnLossyFeature::Request &req) noexcept {
            ++warn_calls;
            if (!req.warning) return LossyAction::Default;
            return LossyAction::Warn;
        };
        loia::EffectScope<OnLossyFeature> scope(handler);
        const auto warned_res = export_470(**doc);
        REQUIRE(warned_res, "{}", warned_res.error().message.c_str());
        CHECK(!warned_res->warnings.empty());
    }
    CHECK(warn_calls >= 1);

    // 2. Default-degraded feature (page lock dropped) upgraded to Refuse via EffectScope.
    auto lock_doc = g_engine->open(as_bytes(read_text(write470_fixture())));
    REQUIRE(lock_doc);
    auto &lock_master = master_of(**lock_doc);
    REQUIRE(lock_master.first_measure() != nullptr);
    RangeLock lock(lock_master.first_measure(), lock_master.first_measure());
    lock_master.add_page_lock(lock);

    const auto degraded_res = export_470(**lock_doc);
    REQUIRE(degraded_res, "{}", degraded_res.error().message.c_str());
    CHECK(!degraded_res->warnings.empty());

    int refuse_calls = 0;
    {
        const auto handler = [&](const OnLossyFeature::Request &req) noexcept {
            ++refuse_calls;
            if (!req.warning) return LossyAction::Default;
            return LossyAction::Refuse;
        };
        loia::EffectScope<OnLossyFeature> scope(handler);
        const auto refused_res = export_470(**lock_doc);
        REQUIRE(!refused_res);
        CHECK(refused_res.error().code == ErrorCode::UNSUPPORTED);
    }
    lock_master.remove_page_lock(lock);
    CHECK(refuse_calls >= 1);
}

TEST("Tier1Effects/OnImportDiagnosticDefaultAbortsAndSkipRecovers") {
    using namespace mu::iex;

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
