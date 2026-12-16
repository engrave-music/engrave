#include <cairo/cairo.h>
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.draw;
import engrave.api.internal;
import engrave.test_core;

namespace engrave::base::draw {
loia::u64 hb_allocation_count() noexcept;
} // namespace engrave::base::draw

using namespace read_test;

namespace {

bool valid_utf8(loia::StrView text) { return loia::utf8::is_valid(text); }

loia::String replace_once(loia::String text, loia::StrView from, loia::StrView to) {
    const auto pos = text.find(from);
    CHECK(pos.has_value(), "{}", from);
    if (pos) replace_range(text, *pos, from.size(), to);
    return text;
}

// Transcodes well-formed UTF-8 without the engine's codec.
loia::String utf16_from_utf8(loia::StrView utf8, bool little_endian, bool bom) {
    loia::String out;
    const auto put = [&](char32_t unit) {
        const char low = static_cast<char>(unit & 0xFF);
        const char high = static_cast<char>((unit >> 8) & 0xFF);
        out.push_back(little_endian ? low : high);
        out.push_back(little_endian ? high : low);
    };
    if (bom) put(0xFEFF);
    for (loia::usize i = 0; i < utf8.size();) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        const loia::usize length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t scalar = length == 1 ? lead : lead & (0x7Fu >> length);
        for (loia::usize k = 1; k < length; ++k) scalar = (scalar << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3Fu);
        i += length;
        if (scalar >= 0x10000) {
            scalar -= 0x10000;
            put(0xD800 + (scalar >> 10));
            put(0xDC00 + (scalar & 0x3FF));
        } else {
            put(scalar);
        }
    }
    return out;
}

loia::String staff_text_source(loia::StrView markup) {
    auto source = formatted_text_fixture();
    const auto begin = position_of(source, "<text><b>");
    const auto end = position_of(source, "</text>", begin);
    replace_range(source, begin, end - begin, loia::String("<text>") + markup);
    return source;
}

loia::String before_first_chord(loia::StrView element) {
    auto source = read_text(write470_fixture());
    insert_before(source, "<Chord>", element);
    return source;
}

template <typename T, typename Is, typename To>
loia::Vec<T *> elements_of(MasterScore &master, Is is, To to) {
    loia::Vec<T *> found;
    for (auto *object : engrave::document_objects(master)) {
        if ((object->*is)()) found.push_back(to(object));
    }
    return found;
}

loia::Vec<engrave::score::Lyrics *> lyrics_of(MasterScore &master) {
    return elements_of<engrave::score::Lyrics>(master, &engrave::score::EngravingObject::is_lyrics,
                                               [](auto *object) { return engrave::score::to_lyrics(object); });
}

engrave::score::Harmony *single_harmony_of(MasterScore &master) {
    const auto found = elements_of<engrave::score::Harmony>(master, &engrave::score::EngravingObject::is_harmony,
                                                            [](auto *object) { return engrave::score::to_harmony(object); });
    return found.size() == 1 ? found.front() : nullptr;
}

// Offset from the chord origin to the centre of the sung syllable `core`, which
// follows `leading`. Verse-number alignment exists to make this independent of the
// decoration around the syllable.
loia::Optional<double> lyric_syllable_centre(loia::StrView lyric, const loia::String &leading, const loia::String &core) {
    using namespace engrave::score;
    auto source = read_text(write470_fixture());
    insert_before(source, "<Note>", loia::String("<Lyrics><text>") + lyric + "</text></Lyrics>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    CHECK(opened);
    if (!opened) return loia::nullopt;
    auto &document = **opened;
    auto &master = master_of(document);
    master.mut_style().set(Sid::LYRICS_CENTER_DASHED_SYLLABLES, true);
    master.set_layout_all();
    CHECK(document.render({.format = engrave::RenderFormat::SVG}));
    const auto lyrics = lyrics_of(master);
    CHECK(lyrics.size() == 1u);
    if (lyrics.size() != 1 || !lyrics.front()->has_layout_data() || lyrics.front()->ldata()->blocks.empty()) {
        CHECK(false, "lyric has no laid out block: {}", lyric);
        return loia::nullopt;
    }
    const Lyrics *item = lyrics.front();
    CHECK(item->plain_text() == lyric);
    const TextBlock &block = item->ldata()->blocks.front();
    const TextFragment &fragment = block.fragments().front();
    const engrave::base::draw::FontMetrics metrics(fragment.font(item));
    return item->ldata()->pos().x() + item->chord_rest()->x() + fragment.pos.x() + metrics.width(leading) + metrics.width(core) / 2;
}

loia::String smf_with_meta(loia::InitList<loia::Pair<int, loia::StrView>> metas) {
    loia::String track;
    for (const auto &[type, text] : metas) {
        track.append("\x00\xFF", 2);
        track.push_back(static_cast<char>(type));
        track.push_back(static_cast<char>(text.size()));
        track.append(text);
    }
    track.append("\x00\x90\x3C\x40", 4);     // C4 on at tick 0
    track.append("\x83\x60\x80\x3C\x40", 5); // off 480 ticks later
    track.append("\x00\xFF\x2F\x00", 4);
    loia::String file("MThd\x00\x00\x00\x06\x00\x00\x00\x01\x01\xE0MTrk", 18);
    for (int shift = 24; shift >= 0; shift -= 8) file.push_back(static_cast<char>((track.size() >> shift) & 0xFF));
    return file + track;
}

constexpr int ink_width = 640;
constexpr int ink_height = 360;
using Ink = loia::Vec<unsigned char>;

// The alpha plane of what `draw` paints with 20 px Edwin on a transparent image.
// Painter::set_font() scales point sizes from the 1200 dpi layout space to the device.
template <typename Draw>
Ink ink_of(engrave::Document &document, const Draw &draw) {
    using namespace engrave::base::draw;
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ink_width, ink_height);
    auto destroy_surface = loia::make_defer([&]() noexcept { cairo_surface_destroy(surface); });
    cairo_t *cr = cairo_create(surface);
    auto destroy_cr = loia::make_defer([&]() noexcept { cairo_destroy(cr); });
    {
        Painter painter(cr, engrave::DocAccess::context(document).assets().cairo_fonts(), 72);
        Font font("Edwin", Font::Type::TEXT);
        font.set_point_size_f(20.0 * 72.0 / 1200.0);
        painter.set_font(font);
        draw(painter);
    }
    CHECK(cairo_status(cr) == CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(surface);
    const unsigned char *data = cairo_image_surface_get_data(surface);
    const int stride = cairo_image_surface_get_stride(surface);
    Ink ink(static_cast<loia::usize>(ink_width) * ink_height);
    for (int y = 0; y < ink_height; ++y) {
        for (int x = 0; x < ink_width; ++x) {
            loia::u32 pixel = 0;
            loia::mem_copy(&pixel, data + y * stride + x * 4, sizeof(pixel));
            ink[static_cast<loia::usize>(y) * ink_width + x] = static_cast<unsigned char>(pixel >> 24);
        }
    }
    return ink;
}

struct InkBand {
    int top = 0;
    int bottom = 0; // exclusive
    int left = ink_width;
    int right = -1; // inclusive
};

// Runs of rows that contain ink, with their horizontal extent.
loia::Vec<InkBand> ink_bands(const Ink &ink) {
    loia::Vec<InkBand> bands;
    bool open = false;
    for (int y = 0; y < ink_height; ++y) {
        int left = ink_width;
        int right = -1;
        for (int x = 0; x < ink_width; ++x) {
            if (ink[static_cast<loia::usize>(y) * ink_width + x] == 0) continue;
            left = loia::min(left, x);
            right = x;
        }
        if (right < 0) {
            open = false;
            continue;
        }
        if (!open) bands.push_back({.top = y, .bottom = y});
        open = true;
        bands.back().bottom = y + 1;
        bands.back().left = loia::min(bands.back().left, left);
        bands.back().right = loia::max(bands.back().right, right);
    }
    return bands;
}

int ink_right(const Ink &ink) {
    int right = -1;
    for (const InkBand &band : ink_bands(ink)) right = loia::max(right, band.right);
    return right;
}

// Advance of `text`, read off the displacement of a bar drawn after it.
double advance_of(engrave::Document &document, loia::StrView text) {
    const auto bar_after = [&](loia::StrView prefix) {
        return ink_right(ink_of(document, [&](engrave::base::draw::Painter &painter) {
            const loia::String bar = loia::String(prefix) + "|";
            painter.draw_text(engrave::base::PointF(8, 40), bar);
        }));
    };
    return bar_after(text) - bar_after("");
}

} // namespace

TEST("Utf8Score/LyricsVerseNumberAndPunctuationWidthsCountScalars") {
    // Bytes and scalars coincide in this lyric, so it shows where the syllable belongs.
    const auto ascii = lyric_syllable_centre("1. La.", loia::String("1. "), loia::String("La"));
    REQUIRE(ascii);
    // IDEOGRAPHIC SPACE after the number and IDEOGRAPHIC FULL STOP after the syllable:
    // five and three bytes around the same syllable.
    const auto numbered = lyric_syllable_centre("1.\u3000La\u3002", loia::String("1.\u3000"), loia::String("La"));
    REQUIRE(numbered);
    CHECK_NEAR(*numbered, *ascii, 1e-6);
    const auto supplementary =
        lyric_syllable_centre("\U0001D11E\u00A0La\U0001D11E\U0001D11E", loia::String("\U0001D11E\u00A0"), loia::String("La"));
    REQUIRE(supplementary);
    CHECK_NEAR(*supplementary, *ascii, 1e-6);
}

TEST("Utf8Score/TextBlockXposMeasuresScalarPrefixes") {
    using namespace engrave::score;
    constexpr char32_t scalars_raw[] = U"日本語abc\U0001D11Eé\u00A0♭";
    const loia::Span<const char32_t> scalars(scalars_raw, sizeof(scalars_raw) / sizeof(scalars_raw[0]) - 1);
    auto opened = g_engine->open(as_bytes(staff_text_source("日本語abc\U0001D11Eé\u00A0♭")), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &document = **opened;
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    const TextBase *text = staff_text_of(master_of(document));
    REQUIRE(text != nullptr);
    REQUIRE(text->has_layout_data());
    REQUIRE(text->ldata()->blocks.size() == 1u);
    const TextBlock &block = text->ldata()->blocks.front();
    REQUIRE(block.fragments().size() == 1u);
    const TextFragment &fragment = block.fragments().front();
    CHECK(block.columns() == scalars.size());
    CHECK(fragment.columns() == (static_cast<int>(scalars.size())));

    const engrave::base::draw::FontMetrics metrics(fragment.font(text));
    loia::String prefix;
    double previous = block.xpos(0, text);
    CHECK_NEAR(previous, fragment.pos.x(), 1e-9);
    for (loia::usize column = 1; column <= scalars.size(); ++column) {
        loia::utf8::append(prefix, scalars[column - 1]);
        const double x = block.xpos(column, text);
        CHECK_NEAR(x, fragment.pos.x() + metrics.width(prefix), 1e-9, "{}", column);
        CHECK(x >= previous, "{}", column);
        previous = x;
    }
}

TEST("Utf8Score/SourceTextResetRoundTripsSupplementaryScalarsAndSymbols") {
    using namespace engrave::score;
    auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    auto &document = **opened;
    auto *text = staff_text_of(master_of(document));
    REQUIRE(text != nullptr);
    const auto id = engrave::from_engine(text->eid());
    // U+F0041 lies in the plane the source parser borrows for symbol ids, U+10FFFD is
    // the last private-use scalar; both are ordinary text outside a <sym> run.
    const engrave::Op set = engrave::SetProperty{
        id, "text", loia::String("<b>\U0001D11E<sym>gClef</sym>日&lt;</b><sym>accidentalFlat</sym>\U000F0041\U0010FFFDz")};
    const engrave::Op reset = engrave::ResetProperty{id, "fontStyle"};
    REQUIRE(document.edit({loia::Vec<engrave::Op>::of(set, reset)}));
    // Which font-face tags separate the runs is not at issue here.
    loia::String markup = text->xml_text();
    for (auto tag = markup.find("<font face=\""); tag; tag = markup.find("<font face=\"", *tag)) {
        const auto end = position_of(markup, "/>", *tag);
        erase_range(markup, *tag, end + 2 - *tag);
    }
    CHECK(markup == "\U0001D11E<sym>gClef</sym>日&lt;<sym>accidentalFlat</sym>\U000F0041\U0010FFFDz");
    // SMuFL: gClef U+E050, accidentalFlat U+E260.
    CHECK(text->plain_text() == "\U0001D11E\uE050日<\uE260\U000F0041\U0010FFFDz");

    TextBase::LayoutData source;
    text->create_blocks(&source, true);
    REQUIRE(source.blocks.size() == 1u);
    CHECK(source.blocks.front().columns() == 8u);
    REQUIRE(source.blocks.front().fragments().size() == 5u);
    CHECK(source.blocks.front().fragments()[0].text == "\U0001D11E");
    CHECK(source.blocks.front().fragments()[1].columns() == 1);
    CHECK(source.blocks.front().fragments()[1].format.font_family() == "ScoreText");
    CHECK(source.blocks.front().fragments()[2].text == "日<");
    CHECK(source.blocks.front().fragments()[4].text == "\U000F0041\U0010FFFDz");

    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    REQUIRE(saved);
    CHECK(valid_utf8(as_text(*saved)));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    auto *reread = staff_text_of(master_of(**reopened));
    REQUIRE(reread != nullptr);
    CHECK(reread->xml_text() == text->xml_text());
}

TEST("Utf8Score/HeaderEscapesAndMacrosNextToMultibyteScalars") {
    using namespace engrave::score;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    master.set_meta_tag("workTitle", loia::String("交响曲 № 5"));
    // '<' before NO-BREAK SPACE or a digit is text, "$$" a dollar sign, "$日" no macro.
    master.mut_style().set(Sid::ODD_HEADER_C, loia::String("日<\u00A05 & $$♭$:workTitle:\U0001D11E <1 $P页 $日$"));
    master.set_layout_all();
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *header = master.pages().front()->header_text(1);
    REQUIRE(header != nullptr);
    CHECK(header->plain_text() == "日<\u00A05 & $♭交响曲 № 5\U0001D11E <1 1页 $日$");
}

TEST("Utf8Score/Utf16NativeAndMusicXmlIngressYieldsTheSameUtf8") {
    const loia::String title = "日本語 B♭ C♯ \U0001D11E";
    const loia::String part_name = "二胡 \U0001D11E";
    auto mscx = read_text(write470_fixture());
    mscx = replace_once(mscx, "encoding=\"UTF-8\"", "encoding=\"UTF-16\"");
    mscx = replace_once(mscx, "Version header fixture", title);
    mscx = replace_once(mscx, "<longName>Piano</longName>", "<longName>" + part_name + "</longName>");
    const loia::String musicxml =
        "<?xml version=\"1.0\" encoding=\"UTF-16\"?><score-partwise version=\"4.0\"><work><work-title>" + title +
        "</work-title></work><part-list><score-part id=\"P1\"><part-name>" + part_name +
        "</part-name></score-part></part-list><part id=\"P1\"><measure number=\"1\"><attributes><divisions>1</divisions>"
        "<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>"
        "<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type>"
        "<lyric><syllabic>single</syllabic><text>你好。\U0001D11E</text></lyric></note></measure></part></score-partwise>";

    for (const auto format : {engrave::Format::MSCX, engrave::Format::MUSIC_XML}) {
        const loia::String &source = format == engrave::Format::MSCX ? mscx : musicxml;
        for (const bool little_endian : {true, false}) {
            for (const bool bom : {false, true}) {
                INFO("{}", loia::format("format={} little_endian={} bom={}", static_cast<int>(format), little_endian, bom).c_str());
                auto opened = g_engine->open(as_bytes(utf16_from_utf8(source, little_endian, bom)), {.format = format});
                REQUIRE(opened, "{}", opened.error().message.c_str());
                auto &master = master_of(**opened);
                CHECK(master.meta_tag("workTitle") == title);
                REQUIRE(!master.parts().empty());
                CHECK(master.parts().front()->long_name() == part_name);
                if (format == engrave::Format::MUSIC_XML) {
                    const auto lyrics = lyrics_of(master);
                    REQUIRE(lyrics.size() == 1u);
                    CHECK(lyrics.front()->plain_text() == "你好。\U0001D11E");
                }
                REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
                const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
                REQUIRE(saved);
                const auto xml = as_text(*saved);
                CHECK(valid_utf8(xml));
                CHECK(xml.contains(title));
                CHECK(xml.contains(part_name));
            }
        }
    }

    // An unpaired high surrogate inside the title becomes one U+FFFD.
    const auto cut = position_of(mscx, title) + loia::StrView("日本語").size();
    for (const bool little_endian : {true, false}) {
        loia::String bytes = utf16_from_utf8(mscx.substr(0, cut), little_endian, true);
        bytes.append(little_endian ? "\x34\xD8" : "\xD8\x34", 2);
        bytes += utf16_from_utf8(mscx.substr(cut), little_endian, false);
        auto opened = g_engine->open(as_bytes(bytes), {.format = engrave::Format::MSCX});
        REQUIRE(opened, "{}", opened.error().message.c_str());
        CHECK(master_of(**opened).meta_tag("workTitle") == "日本語\uFFFD B♭ C♯ \U0001D11E");
    }
}

// Scores may only hold well-formed UTF-8: outline(), the semantic dump and every text
// export hand these strings to consumers that require it (JSON, XML).
TEST("Utf8Score/IllFormedUtf8IngressIsRejectedOrRepaired") {
    auto mscx = read_text(write470_fixture());
    // A Latin-1 e-acute, then a four-byte sequence cut after three bytes.
    mscx = replace_once(mscx, "Version header fixture", "Caf\xE9 \xF0\x9D\x84 fin");
    mscx = replace_once(mscx, "<longName>Piano</longName>", "<longName>Pno \xFF</longName>");
    insert_before(mscx, "<Chord>", "<StaffText><text>na\xEFve</text></StaffText>");
    REQUIRE(!valid_utf8(mscx));
    auto opened = g_engine->open(as_bytes(mscx), {.format = engrave::Format::MSCX});
    if (!opened) return;
    auto &document = **opened;
    auto &master = master_of(document);
    CHECK(loia::utf8::is_valid(master.meta_tag("workTitle").view()));
    CHECK(loia::utf8::is_valid(master.parts().front()->long_name().view()));
    const auto *text = staff_text_of(master);
    REQUIRE(text != nullptr);
    CHECK(loia::utf8::is_valid(text->xml_text().view()));
    CHECK(loia::utf8::is_valid(text->plain_text().view()));
    const auto outline = document.outline();
    REQUIRE(outline);
    CHECK(loia::utf8::is_valid(outline->title.view()));
    REQUIRE(!outline->parts.empty());
    CHECK(loia::utf8::is_valid(outline->parts.front().name.view()));
    CHECK(loia::utf8::is_valid(engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master), 1).view()));
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    for (const auto format : {engrave::Format::MSCX, engrave::Format::MUSIC_XML}) {
        const auto saved = document.export_score({.format = format});
        REQUIRE(saved, "{}", static_cast<int>(format));
        CHECK(valid_utf8(as_text(*saved)), "{}", static_cast<int>(format));
    }
}

TEST("Utf8Score/MusicXmlPartNameDisplayOnlyForMusicalAccidentals") {
    struct Case {
        const char *name;
        const char *abbreviation;
        const char *plain_name;
        loia::Vec<loia::String> name_display;
        const char *plain_abbreviation;
        loia::Vec<loia::String> abbreviation_display;
    };

    // EN DASH, MUSIC NATURAL SIGN, EIGHTH NOTE and TRADE MARK SIGN share lead bytes
    // with the flat and sharp signs; only those two get an accidental display.
    const Case cases[] = {
        {"Violin – Solo", "Vln. –", "Violin – Solo", {}, "Vln. –", {}},
        {"Flute ♮ ♪ ™ 日本", "Fl. ♮", "Flute ♮ ♪ ™ 日本", {}, "Fl. ♮", {}},
        {"Clarinet in B♭", "B♭ Cl.", "Clarinet in Bb",
         loia::Vec<loia::String>::of("<display-text>Clarinet in B</display-text>", "<accidental-text>flat</accidental-text>"), "Bb Cl.",
         loia::Vec<loia::String>::of("<display-text>B</display-text>", "<accidental-text>flat</accidental-text>",
                                     "<display-text> Cl.</display-text>")},
        {"Horn F♯ – 日本",
         "Hn.",
         "Horn F# – 日本",
         loia::Vec<loia::String>::of("<display-text>Horn F</display-text>", "<accidental-text>sharp</accidental-text>",
                                     "<display-text> – 日本</display-text>"),
         "Hn.",
         {}},
    };

    const auto display_children = [](loia::StrView xml, loia::StrView tag) -> loia::Optional<loia::Vec<loia::String>> {
        const auto begin = xml.find(loia::String("<") + tag);
        if (!begin) return loia::nullopt;
        const auto end = xml.find(loia::String("</") + tag + ">", *begin);
        CHECK(end.has_value());
        if (!end) return loia::nullopt;
        loia::Vec<loia::String> children;
        for (auto pos = xml.find('\n', *begin); pos && *pos < *end;) {
            const auto first = xml.find('<', *pos);
            if (!first || *first >= *end) break;
            const auto line_end = xml.find('\n', *first);
            const loia::StrView line = line_end ? xml.slice(*first, *line_end) : xml.substr(*first);
            children.emplace_back(line.trim_end("\r\n"));
            pos = line_end;
        }
        return children;
    };

    for (const Case &c : cases) {
        INFO("{}", c.name);
        auto opened = g_engine->open(write470_fixture());
        REQUIRE(opened);
        auto *part = master_of(**opened).parts().front();
        part->set_long_name(loia::String(c.name));
        part->set_short_name(loia::String(c.abbreviation));
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(saved);
        const auto xml = as_text(*saved);
        REQUIRE(valid_utf8(xml));
        CHECK(xml.contains(loia::String(">") + c.plain_name + "</part-name>"));
        CHECK(xml.contains(loia::String(">") + c.plain_abbreviation + "</part-abbreviation>"));
        const auto name_display = display_children(xml, "part-name-display");
        CHECK(name_display.has_value() == !c.name_display.empty());
        if (name_display) CHECK(*name_display == c.name_display);
        const auto abbr_display = display_children(xml, "part-abbreviation-display");
        CHECK(abbr_display.has_value() == !c.abbreviation_display.empty());
        if (abbr_display) CHECK(*abbr_display == c.abbreviation_display);

        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        REQUIRE(reopened, "{}", reopened.error().message.c_str());
        const auto *reimported = master_of(**reopened).parts().front();
        CHECK(reimported->long_name() == c.name);
        CHECK(reimported->short_name() == c.abbreviation);
    }
}

TEST("Utf8Score/MusicXmlMetronomeSplitsAfterMultibytePrefix") {
    struct Case {
        loia::StrView markup, parentheses, left, right;
    };

    const Case cases[] = {
        {"\U0001D11E 日本 <sym>metNoteQuarterUp</sym> = 120 très", "parentheses=\"no\"", ">\U0001D11E 日本 </words>", "> très</words>"},
        {"\U0001D11E\u00A0(<sym>metNoteQuarterUp</sym> = 120) 日本", "parentheses=\"yes\"", ">\U0001D11E\u00A0</words>", "> 日本</words>"},
    };
    for (const Case &c : cases) {
        INFO("{}", c.markup);
        const auto source =
            before_first_chord(loia::String("<Tempo><tempo>2</tempo><followText>1</followText><text>") + c.markup + "</text></Tempo>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        REQUIRE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        REQUIRE(saved);
        const auto xml = as_text(*saved);
        REQUIRE(valid_utf8(xml));
        const auto left = xml.find(c.left), metronome = xml.find("<metronome"), right = xml.find(c.right);
        REQUIRE(left.has_value(), "{}", xml);
        REQUIRE(metronome.has_value());
        REQUIRE(right.has_value(), "{}", xml);
        CHECK(*left < *metronome);
        CHECK(*metronome < *right);
        CHECK(xml.find(c.parentheses, *metronome).has_value());
        CHECK(xml.find("<beat-unit>quarter</beat-unit>", *metronome).has_value());
        CHECK(xml.find("<per-minute>120</per-minute>", *metronome).has_value());
    }
}

TEST("Utf8Score/ChordSymbolsKeepUnicodeTextThroughRenderAndReopen") {
    using namespace engrave::score;

    struct Case {
        const char *text;
        int root;
        const char *extension;
    };

    // The parser spells accidentals with ASCII only, so these roots are naturals and
    // everything after the letter is the chord's literal text.
    const Case cases[] = {{"C♯m7", TPC_C, "♯m7"}, {"B♭Δ9", TPC_B, "♭Δ9"}, {"Fø7", TPC_F, "ø7"}};
    for (const Case &c : cases) {
        INFO("{}", c.text);
        const auto source = before_first_chord(
            loia::format("<Harmony><harmonyInfo><root>{}</root><name>{}</name></harmonyInfo></Harmony>", c.root, c.extension));
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        REQUIRE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        Harmony *harmony = single_harmony_of(master);
        REQUIRE(harmony != nullptr);
        CHECK(harmony->harmony_name() == c.text);

        DeletePtr<Harmony> typed(Factory::create_harmony(master.dummy()));
        typed->set_harmony(c.text);
        REQUIRE(typed->chords().size() == 1u);
        CHECK(typed->chords().front()->root_tpc() == c.root);
        CHECK(typed->harmony_name() == c.text);

        for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
            const auto rendered = document.render({.format = format});
            REQUIRE(rendered, "{}", rendered.error().message.c_str());
            REQUIRE(rendered->pages.size() == 1u);
            CHECK(!rendered->pages.front().empty());
        }
        CHECK(harmony->harmony_name() == c.text);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        CHECK(as_text(*saved).contains(loia::String("<name>") + c.extension + "</name>"));
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        Harmony *reread = single_harmony_of(master_of(**reopened));
        REQUIRE(reread != nullptr);
        CHECK(reread->harmony_name() == c.text);
    }
}

TEST("Utf8Score/NashvilleHarmonyParsesUnicodeAccidentalsAndPreservesUnsupportedInput") {
    using namespace engrave::score;

    struct Case {
        const char *input;
        int expected_root;
        const char *expected_name;
    };

    const Case cases[] = {{"♭3m7", TPC_E_B, "b3m7"}, {"♮3", TPC_INVALID, "♮3"}};
    for (const Case &c : cases) {
        INFO("{}", c.input);
        auto opened = g_engine->open(write470_fixture());
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &document = **opened;
        auto &master = master_of(document);
        Segment *seg = master.first_measure()->first(SegmentType::CHORD_REST);
        REQUIRE(seg != nullptr);
        Harmony *harmony = Factory::create_harmony(seg);
        harmony->set_track(0);
        harmony->set_harmony_type(HarmonyType::NASHVILLE);
        seg->add(harmony);
        harmony->assign_new_eid();
        harmony->set_harmony(c.input);
        REQUIRE(harmony->chords().size() == 1u);
        CHECK(harmony->chords().front()->root_tpc() == c.expected_root);
        CHECK(harmony->harmony_name() == c.expected_name);
        CHECK(loia::utf8::is_valid(harmony->harmony_name().view()));
        CHECK(
            !engrave::base::text_ops::contains_char(harmony->harmony_name(), engrave::base::text_ops::SpecialChar::REPLACEMENT_CHARACTER));

        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        const auto xml = as_text(*saved);
        CHECK(valid_utf8(xml));
        CHECK(!xml.contains("\uFFFD"));
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        REQUIRE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        Harmony *reread = single_harmony_of(master_of(**reopened));
        REQUIRE(reread != nullptr);
        CHECK(reread->harmony_type() == HarmonyType::NASHVILLE);
        REQUIRE(reread->chords().size() == 1u);
        CHECK(reread->chords().front()->root_tpc() == c.expected_root);
        CHECK(reread->harmony_name() == c.expected_name);
        CHECK(!engrave::base::text_ops::contains_char(reread->harmony_name(), engrave::base::text_ops::SpecialChar::REPLACEMENT_CHARACTER));
    }
}

TEST("Utf8Score/FiguredBassDisplayTextUsesWholePrivateUseGlyphs") {
    using namespace engrave::score;
    const loia::String no_brackets = "<brackets b0=\"0\" b1=\"0\" b2=\"0\" b3=\"0\" b4=\"0\"/>";
    // Modifier codes: 1 double flat, 2 flat, 4 sharp, 7 backslash.
    const auto source = before_first_chord("<FiguredBass><ticks>1/1</ticks><FiguredBassItem>" + no_brackets +
                                           "<prefix>2</prefix><digit>6</digit></FiguredBassItem><FiguredBassItem>" + no_brackets +
                                           "<digit>5</digit><suffix>7</suffix></FiguredBassItem><FiguredBassItem>" + no_brackets +
                                           "<prefix>4</prefix></FiguredBassItem>"
                                           "<FiguredBassItem><brackets b0=\"1\" b1=\"0\" b2=\"0\" b3=\"0\" b4=\"0\"/>"
                                           "<prefix>1</prefix><digit>10</digit></FiguredBassItem></FiguredBass>");
    // Glyphs of the first font in fonts/fonts_figuredbass.xml: flat U+E114, the
    // backslashed 5 U+E211, sharp U+E10E, double flat U+E11A.
    const auto expected = loia::Vec<loia::String>::of("\uE1146", "\uE211", "\uE10E", "(\uE11A10");
    const auto display_texts = [](engrave::Document &document) {
        loia::Vec<loia::String> texts;
        const auto basses = elements_of<FiguredBass>(master_of(document), &EngravingObject::is_figured_bass,
                                                     [](auto *object) { return to_figured_bass(object); });
        CHECK(basses.size() == 1u);
        if (basses.size() != 1) return texts;
        for (const FiguredBassItem *item : basses.front()->items()) {
            CHECK(item->has_layout_data());
            if (item->has_layout_data()) texts.push_back(item->ldata()->display_text);
        }
        return texts;
    };

    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    REQUIRE(opened);
    for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
        const auto rendered = (*opened)->render({.format = format});
        REQUIRE(rendered, "{}", rendered.error().message.c_str());
        CHECK(!rendered->pages.front().empty());
    }
    CHECK(display_texts(**opened) == expected);

    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(saved);
    CHECK(valid_utf8(as_text(*saved)));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    REQUIRE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    CHECK(display_texts(**reopened) == expected);
}

TEST("Utf8Score/MidiWindows1252TextDecodesAndSurvivesNativeRoundTrip") {
    // Windows-1252: A9 copyright, FC u-diaeresis, 99 trade mark, DF sharp s, 80 euro,
    // 93/94 curly quotes, 97 em dash, EF i-diaeresis, 85 ellipsis (all non-UTF-8).
    const auto midi = smf_with_meta({{0x02, "\xA9 2024 M\xFCller \x99"},
                                     {0x03, "Stra\xDF"
                                            "e \x80 \x93q\x94 \x97"},
                                     {0x05, "na\xEFve\x85"}});
    const loia::String copyright("© 2024 Müller ™");
    const loia::String name("Straße € “q” —");
    const loia::String lyric("naïve…");
    const auto check = [&](engrave::Document &document) {
        auto &master = master_of(document);
        CHECK(loia::utf8::is_valid(master.meta_tag("copyright").view()));
        CHECK(master.meta_tag("copyright") == copyright);
        REQUIRE(!master.parts().empty());
        const loia::String long_name = master.parts().front()->long_name();
        CHECK(loia::utf8::is_valid(long_name.view()));
        CHECK(long_name.contains(name), "{}", long_name.c_str());
        const auto lyrics = lyrics_of(master);
        REQUIRE(lyrics.size() == 1u);
        CHECK(lyrics.front()->plain_text() == lyric);
    };

    auto opened = g_engine->open(as_bytes(midi), {.format = engrave::Format::MIDI});
    REQUIRE(opened, "{}", opened.error().message.c_str());
    check(**opened);
    if (loia::test::current_failed()) return;
    CHECK(loia::utf8::is_valid(engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master_of(**opened)), 1).view()));
    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(saved);
    const auto xml = as_text(*saved);
    CHECK(valid_utf8(xml));
    CHECK(xml.contains(name));
    CHECK(xml.contains(lyric));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    REQUIRE(reopened);
    check(**reopened);
    if (loia::test::current_failed()) return;

    // Well-formed UTF-8 meta text is taken as is.
    auto utf8 =
        g_engine->open(as_bytes(smf_with_meta({{0x03, "二胡 B♭ \U0001D11E"}, {0x05, "你好。"}})), {.format = engrave::Format::MIDI});
    REQUIRE(utf8, "{}", utf8.error().message.c_str());
    CHECK(master_of(**utf8).parts().front()->long_name().contains("二胡 B♭ \U0001D11E"));
    const auto utf8_lyrics = lyrics_of(master_of(**utf8));
    REQUIRE(utf8_lyrics.size() == 1u);
    CHECK(utf8_lyrics.front()->plain_text() == "你好。");
}

TEST("Utf8Score/SemanticDumpAndOutlineStripTagsAroundMultibyteNames") {
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *part = master.parts().front();
    part->set_long_name(loia::String("<b>日本語♭\U0001D11E</b>"));
    part->set_short_name(loia::String("<i>é &amp; \u00A0ü</i>"));

    const loia::String dump = engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master), 1);
    CHECK(loia::utf8::is_valid(dump.view()));
    CHECK(dump.view().contains("\"日本語♭\U0001D11E\""));
    CHECK(dump.view().contains("\"é & \u00A0ü\""));
    CHECK(!(dump.view().contains("<b>")));
    // "日" re-encoded from its bytes read as Latin-1.
    CHECK(!(dump.view().contains("æ\u0097¥")));

    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(outline->parts.size() == 1u);
    CHECK(loia::utf8::is_valid(outline->parts.front().name.view()));
    CHECK(outline->parts.front().name.view().contains("日本語♭\U0001D11E"));
}

TEST("Utf8Score/CjkAndSupplementaryTextRendersInEveryFormat") {
    using Pages = loia::Vec<loia::Vec<loia::u8>>;
    const auto pages_of = [](loia::StrView markup, loia::StrView lyric, engrave::RenderFormat format) -> Pages {
        auto source = staff_text_source(markup);
        insert_before(source, "<Note>", loia::String("<Lyrics><text>") + lyric + "</text></Lyrics>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        CHECK(opened);
        if (!opened) return {};
        auto rendered = (*opened)->render({.format = format});
        CHECK(rendered);
        if (!rendered) return {};
        if (format == engrave::RenderFormat::PDF) return Pages::of(loia::move(rendered->document));
        return loia::move(rendered->pages);
    };
    for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG, engrave::RenderFormat::PDF}) {
        INFO("{}", static_cast<int>(format));
        const auto full = pages_of("<b>日本語</b> abc \U0001D11E é B♭\n<i>中文\u3000第二行</i>", "1.\u3000你好。", format);
        const auto shorter = pages_of("<b>日本</b> abc \U0001D11E é B♭\n<i>中文\u3000第二行</i>", "1.\u3000你好。", format);
        REQUIRE(full.size() == 1u);
        REQUIRE(shorter.size() == 1u);
        CHECK(!full.front().empty());
        // One ideograph fewer must change what is drawn.
        CHECK(full.front() != shorter.front());
        if (format == engrave::RenderFormat::SVG) CHECK(valid_utf8(as_text(full.front())));
    }
}

TEST("Utf8Score/PainterWrapsAnywhereBetweenWholeScalars") {
    using namespace engrave::base::draw;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &document = **opened;

    // Two-, three- and four-byte scalars alternate with digits.
    constexpr char32_t scalars_raw[] = U"日0本1語2\U0001D11E3é4€5日6本7語8\U0001D11E9é0€1";
    const loia::Span<const char32_t> scalars(scalars_raw, sizeof(scalars_raw) / sizeof(scalars_raw[0]) - 1);
    loia::Vec<loia::String> encoded;
    loia::Vec<double> advances;
    loia::String text;
    for (const char32_t scalar : scalars) {
        loia::String one;
        loia::utf8::append(one, scalar);
        encoded.push_back(loia::move(one));
        text += encoded.back();
        loia::String run;
        for (int i = 0; i < 8; ++i) run += encoded.back();
        advances.push_back(advance_of(document, run) / 8.0);
        REQUIRE(advances.back() > 1.0, "{}", encoded.back().c_str());
    }

    // Greedy filling by whole scalars; a width is usable when every fit/overflow
    // decision clears the one-pixel resolution of the measured advances.
    const auto fill = [&](double width) -> loia::Optional<loia::String> {
        loia::String lines;
        double used = 0;
        for (loia::usize i = 0; i < encoded.size(); ++i) {
            if (used > 0 && used + advances[i] > width) {
                if (used + advances[i] < width + 2.0) return loia::nullopt;
                lines += "\n";
                used = 0;
            } else if (used > 0 && used + advances[i] > width - 2.0) {
                return loia::nullopt;
            }
            lines += encoded[i];
            used += advances[i];
        }
        return lines;
    };
    int checked = 0;
    for (double width = 60.0; width < 200.0 && checked < 3; width += 3.7) {
        const auto lines = fill(width);
        if (!lines || !lines->contains('\n')) continue;
        INFO("{}", width);
        ++checked;
        const engrave::base::RectF rect(8, 8, width, 340);
        const Ink wrapped = ink_of(document, [&](Painter &painter) {
            painter.draw_text(rect, ALIGN_LEFT | ALIGN_TOP, TEXT_WRAP_ANYWHERE | TEXT_DONT_CLIP, text);
        });
        const Ink broken =
            ink_of(document, [&](Painter &painter) { painter.draw_text(rect, ALIGN_LEFT | ALIGN_TOP, TextFlags(TEXT_DONT_CLIP), *lines); });
        REQUIRE(ink_right(wrapped) >= 0);
        CHECK(wrapped == broken, "{}", lines->c_str());
        CHECK(ink_right(wrapped) <= rect.right() + 2.0);
    }
    CHECK(checked == 3);
}

TEST("Utf8Score/PainterWordWrapAndJustificationTreatUnicodeSpacesAsSpaces") {
    using namespace engrave::base::draw;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &document = **opened;

    // Lines end at a NO-BREAK SPACE and an IDEOGRAPHIC SPACE. The ASCII space inside
    // each line is its fifth scalar but starts at byte 10, the cluster HarfBuzz reports.
    const loia::String line = "x日本語 abc";
    const loia::String text = line + "\u00A0" + line + "\u3000" + line;
    const double fits = advance_of(document, line);
    const double overflows = loia::min(advance_of(document, line + "\u00A0x"), advance_of(document, line + "\u3000x"));
    REQUIRE(overflows > fits + 4.0);
    const double width = fits + 0.8 * (overflows - fits);
    const engrave::base::RectF rect(8, 8, width, 340);
    const auto draw = [&](Alignment alignment, TextFlags flags, const loia::String &content) {
        return ink_of(document, [&](Painter &painter) { painter.draw_text(rect, alignment, flags, content); });
    };

    const auto allocations_before = hb_allocation_count();
    const Ink wrapped = draw(ALIGN_LEFT | ALIGN_TOP, TEXT_WORD_WRAP | TEXT_DONT_CLIP, text);
    CHECK(hb_allocation_count() > allocations_before);
    const Ink broken = draw(ALIGN_LEFT | ALIGN_TOP, TextFlags(TEXT_DONT_CLIP), line + "\n" + line + "\n" + line);
    const auto lines = ink_bands(broken);
    REQUIRE(lines.size() == 3u);
    CHECK(wrapped == broken);

    const auto justified = ink_bands(draw(ALIGN_JUSTIFY | ALIGN_TOP, TEXT_WORD_WRAP | TEXT_DONT_CLIP, text));
    REQUIRE(justified.size() == 3u);
    for (loia::usize i = 0; i < 3; ++i) {
        INFO("{}", i);
        CHECK(justified[i].left == lines[i].left);
        // Every line but the last stretches its one space to the full width.
        CHECK_NEAR(justified[i].right - lines[i].right, i < 2 ? width - fits : 0.0, 2.0);
    }
}

TEST("Read/MusicXmlMalformedPartGroupAndPitchStepReturnInvalidInput") {
    const auto make_musicxml = [](loia::StrView part_list, loia::StrView step) {
        return loia::format(
            R"(<?xml version="1.0" encoding="UTF-8"?><score-partwise version="3.1"><part-list>{}</part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions><key><fifths>0</fifths></key>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
<note><pitch><step>{}</step><octave>4</octave></pitch><duration>4</duration><type>whole</type>
<notehead-text><display-text>Do</display-text></notehead-text></note></measure></part></score-partwise>)",
            part_list, step);
    };

    const auto valid =
        g_engine->open(as_bytes(make_musicxml(R"(<part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
<score-part id="P1"><part-name>Music</part-name></score-part><part-group type="stop" number="1"/>)",
                                              "C")),
                       {.format = engrave::Format::MUSIC_XML});
    REQUIRE(valid, "{}", valid.error().message.c_str());

    struct BadCase {
        const char *label;
        loia::StrView part_list;
        loia::StrView step;
    };

    for (const BadCase &c : {
             BadCase{"empty tail group",
                     R"(<score-part id="P1"><part-name>Music</part-name></score-part>
<part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group><part-group type="stop" number="1"/>)",
                     "C"},
             BadCase{"duplicate part in group",
                     R"(<part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
<score-part id="P1"><part-name>Music</part-name></score-part><score-part id="P1"><part-name>Dup</part-name></score-part>
<part-group type="stop" number="1"/>)",
                     "C"},
             BadCase{"invalid pitch step", R"(<score-part id="P1"><part-name>Music</part-name></score-part>)", "2"},
         }) {
        INFO("{}", c.label);
        const auto res = g_engine->open(as_bytes(make_musicxml(c.part_list, c.step)), {.format = engrave::Format::MUSIC_XML});
        expect_code(res, engrave::ErrorCode::INVALID_INPUT, c.label);
    }
}
