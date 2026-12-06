#include <cairo/cairo.h>
#include <loia/utf8.h>

#include "draw/fontmetrics.h"
#include "draw/painter.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "global/types/text_ops.h"
#include "read_test_fixture.h"

using namespace read_test;

namespace {

bool valid_utf8(std::string_view text) { return loia::utf8::is_valid(loia::StrView(text.data(), text.size())); }

std::string replace_once(std::string text, std::string_view from, std::string_view to) {
    const auto pos = text.find(from);
    EXPECT_NE(pos, std::string::npos) << from;
    if (pos != std::string::npos) text.replace(pos, from.size(), to);
    return text;
}

// Transcodes well-formed UTF-8 without the engine's codec.
std::string utf16_from_utf8(std::string_view utf8, bool little_endian, bool bom) {
    std::string out;
    const auto put = [&](char32_t unit) {
        const char low = static_cast<char>(unit & 0xFF);
        const char high = static_cast<char>((unit >> 8) & 0xFF);
        out.push_back(little_endian ? low : high);
        out.push_back(little_endian ? high : low);
    };
    if (bom) put(0xFEFF);
    for (size_t i = 0; i < utf8.size();) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t scalar = length == 1 ? lead : lead & (0x7Fu >> length);
        for (size_t k = 1; k < length; ++k) scalar = (scalar << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3Fu);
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

std::string staff_text_source(std::string_view markup) {
    auto source = formatted_text_fixture();
    const auto begin = source.find("<text><b>");
    const auto end = source.find("</text>", begin);
    source.replace(begin, end - begin, "<text>" + std::string(markup));
    return source;
}

std::string before_first_chord(std::string_view element) {
    auto source = read_text(write470_fixture());
    source.insert(source.find("<Chord>"), element);
    return source;
}

template <typename T, typename Is, typename To>
std::vector<T *> elements_of(MasterScore &master, Is is, To to) {
    std::vector<T *> found;
    for (auto *object : engrave::document_objects(master)) {
        if ((object->*is)()) found.push_back(to(object));
    }
    return found;
}

std::vector<mu::engraving::Lyrics *> lyrics_of(MasterScore &master) {
    return elements_of<mu::engraving::Lyrics>(master, &mu::engraving::EngravingObject::is_lyrics,
                                              [](auto *object) { return mu::engraving::to_lyrics(object); });
}

// Offset from the chord origin to the centre of the sung syllable `core`, which
// follows `leading`. Verse-number alignment exists to make this independent of the
// decoration around the syllable.
loia::Optional<double> lyric_syllable_centre(std::string_view lyric, const loia::String &leading, const loia::String &core) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("<Note>"), "<Lyrics><text>" + std::string(lyric) + "</text></Lyrics>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    EXPECT_TRUE(opened);
    if (!opened) return loia::nullopt;
    auto &document = **opened;
    auto &master = master_of(document);
    master.style().set(Sid::LYRICS_CENTER_DASHED_SYLLABLES, true);
    master.set_layout_all();
    EXPECT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const auto lyrics = lyrics_of(master);
    EXPECT_EQ(lyrics.size(), 1u);
    if (lyrics.size() != 1 || !lyrics.front()->has_layout_data() || lyrics.front()->ldata()->blocks.empty()) {
        ADD_FAILURE() << "lyric has no laid out block: " << lyric;
        return loia::nullopt;
    }
    const Lyrics *item = lyrics.front();
    EXPECT_EQ(to_std_string(item->plain_text()), lyric);
    const TextBlock &block = item->ldata()->blocks.front();
    const TextFragment &fragment = block.fragments().front();
    const muse::draw::FontMetrics metrics(fragment.font(item));
    return item->ldata()->pos().x() + item->chord_rest()->x() + fragment.pos.x() + metrics.width(leading) + metrics.width(core) / 2;
}

std::string smf_with_meta(std::initializer_list<std::pair<int, std::string_view>> metas) {
    std::string track;
    for (const auto &[type, text] : metas) {
        track.append("\x00\xFF", 2);
        track.push_back(static_cast<char>(type));
        track.push_back(static_cast<char>(text.size()));
        track.append(text);
    }
    track.append("\x00\x90\x3C\x40", 4);     // C4 on at tick 0
    track.append("\x83\x60\x80\x3C\x40", 5); // off 480 ticks later
    track.append("\x00\xFF\x2F\x00", 4);
    std::string file("MThd\x00\x00\x00\x06\x00\x00\x00\x01\x01\xE0MTrk", 18);
    for (int shift = 24; shift >= 0; shift -= 8) file.push_back(static_cast<char>((track.size() >> shift) & 0xFF));
    return file + track;
}

constexpr int ink_width = 640;
constexpr int ink_height = 360;
using Ink = std::vector<unsigned char>;

// The alpha plane of what `draw` paints with 20 px Edwin on a transparent image.
// Painter::set_font() scales point sizes from the 1200 dpi layout space to the device.
template <typename Draw>
Ink ink_of(engrave::Document &document, const Draw &draw) {
    using namespace muse::draw;
    auto surface = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>(
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ink_width, ink_height), cairo_surface_destroy);
    auto cr = std::unique_ptr<cairo_t, decltype(&cairo_destroy)>(cairo_create(surface.get()), cairo_destroy);
    {
        Painter painter(cr.get(), engrave::DocumentAccess::context(document).assets().cairo_fonts(), 72);
        Font font("Edwin", Font::Type::TEXT);
        font.set_point_size_f(20.0 * 72.0 / 1200.0);
        painter.set_font(font);
        draw(painter);
    }
    EXPECT_EQ(cairo_status(cr.get()), CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(surface.get());
    const unsigned char *data = cairo_image_surface_get_data(surface.get());
    const int stride = cairo_image_surface_get_stride(surface.get());
    Ink ink(static_cast<size_t>(ink_width) * ink_height);
    for (int y = 0; y < ink_height; ++y) {
        for (int x = 0; x < ink_width; ++x) {
            std::uint32_t pixel = 0;
            std::memcpy(&pixel, data + y * stride + x * 4, sizeof(pixel));
            ink[static_cast<size_t>(y) * ink_width + x] = static_cast<unsigned char>(pixel >> 24);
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
std::vector<InkBand> ink_bands(const Ink &ink) {
    std::vector<InkBand> bands;
    bool open = false;
    for (int y = 0; y < ink_height; ++y) {
        int left = ink_width;
        int right = -1;
        for (int x = 0; x < ink_width; ++x) {
            if (ink[static_cast<size_t>(y) * ink_width + x] == 0) continue;
            left = std::min(left, x);
            right = x;
        }
        if (right < 0) {
            open = false;
            continue;
        }
        if (!open) bands.push_back({.top = y, .bottom = y});
        open = true;
        bands.back().bottom = y + 1;
        bands.back().left = std::min(bands.back().left, left);
        bands.back().right = std::max(bands.back().right, right);
    }
    return bands;
}

int ink_right(const Ink &ink) {
    int right = -1;
    for (const InkBand &band : ink_bands(ink)) right = std::max(right, band.right);
    return right;
}

// Advance of `text`, read off the displacement of a bar drawn after it.
double advance_of(engrave::Document &document, const std::string &text) {
    const auto bar_after = [&](const std::string &prefix) {
        return ink_right(ink_of(document, [&](muse::draw::Painter &painter) {
            const std::string bar = prefix + "|";
            painter.draw_text(muse::PointF(8, 40), loia::String(bar.data(), bar.size()));
        }));
    };
    return bar_after(text) - bar_after("");
}

} // namespace

TEST(Utf8Score, LyricsVerseNumberAndPunctuationWidthsCountScalars) {
    // Bytes and scalars coincide in this lyric, so it shows where the syllable belongs.
    const auto ascii = lyric_syllable_centre("1. La.", loia::String("1. "), loia::String("La"));
    ASSERT_TRUE(ascii);
    // IDEOGRAPHIC SPACE after the number and IDEOGRAPHIC FULL STOP after the syllable:
    // five and three bytes around the same syllable.
    const auto numbered = lyric_syllable_centre("1.\u3000La\u3002", loia::String("1.\u3000"), loia::String("La"));
    ASSERT_TRUE(numbered);
    EXPECT_NEAR(*numbered, *ascii, 1e-6);
    const auto supplementary =
        lyric_syllable_centre("\U0001D11E\u00A0La\U0001D11E\U0001D11E", loia::String("\U0001D11E\u00A0"), loia::String("La"));
    ASSERT_TRUE(supplementary);
    EXPECT_NEAR(*supplementary, *ascii, 1e-6);
}

TEST(Utf8Score, TextBlockXposMeasuresScalarPrefixes) {
    using namespace mu::engraving;
    const std::u32string scalars = U"日本語abc\U0001D11Eé\u00A0♭";
    auto opened = g_engine->open(as_bytes(staff_text_source("日本語abc\U0001D11Eé\u00A0♭")), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const TextBase *text = staff_text_of(master_of(document));
    ASSERT_NE(text, nullptr);
    ASSERT_TRUE(text->has_layout_data());
    ASSERT_EQ(text->ldata()->blocks.size(), 1u);
    const TextBlock &block = text->ldata()->blocks.front();
    ASSERT_EQ(block.fragments().size(), 1u);
    const TextFragment &fragment = block.fragments().front();
    EXPECT_EQ(block.columns(), scalars.size());
    EXPECT_EQ(fragment.columns(), static_cast<int>(scalars.size()));

    const muse::draw::FontMetrics metrics(fragment.font(text));
    loia::String prefix;
    double previous = block.xpos(0, text);
    EXPECT_DOUBLE_EQ(previous, fragment.pos.x());
    for (size_t column = 1; column <= scalars.size(); ++column) {
        loia::utf8::append(prefix, scalars[column - 1]);
        const double x = block.xpos(column, text);
        EXPECT_NEAR(x, fragment.pos.x() + metrics.width(prefix), 1e-9) << column;
        EXPECT_GE(x, previous) << column;
        previous = x;
    }
}

TEST(Utf8Score, SourceTextResetRoundTripsSupplementaryScalarsAndSymbols) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(formatted_text_fixture()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto *text = staff_text_of(master_of(document));
    ASSERT_NE(text, nullptr);
    const auto id = engrave::from_engine(text->eid());
    // U+F0041 lies in the plane the source parser borrows for symbol ids, U+10FFFD is
    // the last private-use scalar; both are ordinary text outside a <sym> run.
    const engrave::Op set = engrave::SetProperty{
        id, "text", loia::String("<b>\U0001D11E<sym>gClef</sym>日&lt;</b><sym>accidentalFlat</sym>\U000F0041\U0010FFFDz")};
    const engrave::Op reset = engrave::ResetProperty{id, "fontStyle"};
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(set, reset)}));
    // Which font-face tags separate the runs is not at issue here.
    std::string markup = to_std_string(text->xml_text());
    for (auto tag = markup.find("<font face=\""); tag != std::string::npos; tag = markup.find("<font face=\"", tag)) {
        markup.erase(tag, markup.find("/>", tag) + 2 - tag);
    }
    EXPECT_EQ(markup, "\U0001D11E<sym>gClef</sym>日&lt;<sym>accidentalFlat</sym>\U000F0041\U0010FFFDz");
    // SMuFL: gClef U+E050, accidentalFlat U+E260.
    EXPECT_EQ(text->plain_text(), "\U0001D11E\uE050日<\uE260\U000F0041\U0010FFFDz");

    TextBase::LayoutData source;
    text->create_blocks(&source, true);
    ASSERT_EQ(source.blocks.size(), 1u);
    EXPECT_EQ(source.blocks.front().columns(), 8u);
    ASSERT_EQ(source.blocks.front().fragments().size(), 5u);
    EXPECT_EQ(source.blocks.front().fragments()[0].text, "\U0001D11E");
    EXPECT_EQ(source.blocks.front().fragments()[1].columns(), 1);
    EXPECT_EQ(source.blocks.front().fragments()[1].format.font_family(), "ScoreText");
    EXPECT_EQ(source.blocks.front().fragments()[2].text, "日<");
    EXPECT_EQ(source.blocks.front().fragments()[4].text, "\U000F0041\U0010FFFDz");

    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_TRUE(valid_utf8(as_text(*saved)));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    auto *reread = staff_text_of(master_of(**reopened));
    ASSERT_NE(reread, nullptr);
    EXPECT_EQ(reread->xml_text(), text->xml_text());
}

TEST(Utf8Score, HeaderEscapesAndMacrosNextToMultibyteScalars) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    master.set_meta_tag("workTitle", loia::String("交响曲 № 5"));
    // '<' before NO-BREAK SPACE or a digit is text, "$$" a dollar sign, "$日" no macro.
    master.style().set(Sid::ODD_HEADER_C, loia::String("日<\u00A05 & $$♭$:workTitle:\U0001D11E <1 $P页 $日$"));
    master.set_layout_all();
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *header = master.pages().front()->header_text(1);
    ASSERT_NE(header, nullptr);
    EXPECT_EQ(header->plain_text(), "日<\u00A05 & $♭交响曲 № 5\U0001D11E <1 1页 $日$");
}

TEST(Utf8Score, Utf16NativeAndMusicXmlIngressYieldsTheSameUtf8) {
    const std::string title = "日本語 B♭ C♯ \U0001D11E";
    const std::string part_name = "二胡 \U0001D11E";
    auto mscx = read_text(write470_fixture());
    mscx = replace_once(mscx, "encoding=\"UTF-8\"", "encoding=\"UTF-16\"");
    mscx = replace_once(mscx, "Version header fixture", title);
    mscx = replace_once(mscx, "<longName>Piano</longName>", "<longName>" + part_name + "</longName>");
    const std::string musicxml =
        "<?xml version=\"1.0\" encoding=\"UTF-16\"?><score-partwise version=\"4.0\"><work><work-title>" + title +
        "</work-title></work><part-list><score-part id=\"P1\"><part-name>" + part_name +
        "</part-name></score-part></part-list><part id=\"P1\"><measure number=\"1\"><attributes><divisions>1</divisions>"
        "<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>"
        "<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type>"
        "<lyric><syllabic>single</syllabic><text>你好。\U0001D11E</text></lyric></note></measure></part></score-partwise>";

    for (const auto format : {engrave::Format::MSCX, engrave::Format::MUSIC_XML}) {
        const std::string &source = format == engrave::Format::MSCX ? mscx : musicxml;
        for (const bool little_endian : {true, false}) {
            for (const bool bom : {false, true}) {
                SCOPED_TRACE(loia::format("format={} little_endian={} bom={}", static_cast<int>(format), little_endian, bom).c_str());
                auto opened = g_engine->open(as_bytes(utf16_from_utf8(source, little_endian, bom)), {.format = format});
                ASSERT_TRUE(opened) << opened.error().message.c_str();
                auto &master = master_of(**opened);
                EXPECT_EQ(master.meta_tag("workTitle"), title.c_str());
                ASSERT_FALSE(master.parts().empty());
                EXPECT_EQ(master.parts().front()->long_name(), part_name.c_str());
                if (format == engrave::Format::MUSIC_XML) {
                    const auto lyrics = lyrics_of(master);
                    ASSERT_EQ(lyrics.size(), 1u);
                    EXPECT_EQ(lyrics.front()->plain_text(), "你好。\U0001D11E");
                }
                ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
                const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
                ASSERT_TRUE(saved);
                const auto xml = as_text(*saved);
                EXPECT_TRUE(valid_utf8(xml));
                EXPECT_NE(xml.find(title), std::string_view::npos);
                EXPECT_NE(xml.find(part_name), std::string_view::npos);
            }
        }
    }

    // An unpaired high surrogate inside the title becomes one U+FFFD.
    const auto cut = mscx.find(title) + std::string("日本語").size();
    for (const bool little_endian : {true, false}) {
        std::string bytes = utf16_from_utf8(mscx.substr(0, cut), little_endian, true);
        bytes.append(little_endian ? "\x34\xD8" : "\xD8\x34", 2);
        bytes += utf16_from_utf8(mscx.substr(cut), little_endian, false);
        auto opened = g_engine->open(as_bytes(bytes), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        EXPECT_EQ(master_of(**opened).meta_tag("workTitle"), "日本語\uFFFD B♭ C♯ \U0001D11E");
    }
}

// Scores may only hold well-formed UTF-8: outline(), the semantic dump and every text
// export hand these strings to consumers that require it (JSON, XML).
TEST(Utf8Score, IllFormedUtf8IngressIsRejectedOrRepaired) {
    auto mscx = read_text(write470_fixture());
    // A Latin-1 e-acute, then a four-byte sequence cut after three bytes.
    mscx = replace_once(mscx, "Version header fixture", "Caf\xE9 \xF0\x9D\x84 fin");
    mscx = replace_once(mscx, "<longName>Piano</longName>", "<longName>Pno \xFF</longName>");
    mscx.insert(mscx.find("<Chord>"), "<StaffText><text>na\xEFve</text></StaffText>");
    ASSERT_FALSE(valid_utf8(mscx));
    auto opened = g_engine->open(as_bytes(mscx), {.format = engrave::Format::MSCX});
    if (!opened) return;
    auto &document = **opened;
    auto &master = master_of(document);
    EXPECT_TRUE(loia::utf8::is_valid(master.meta_tag("workTitle").view()));
    EXPECT_TRUE(loia::utf8::is_valid(master.parts().front()->long_name().view()));
    const auto *text = staff_text_of(master);
    ASSERT_NE(text, nullptr);
    EXPECT_TRUE(loia::utf8::is_valid(text->xml_text().view()));
    EXPECT_TRUE(loia::utf8::is_valid(text->plain_text().view()));
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    EXPECT_TRUE(loia::utf8::is_valid(outline->title.view()));
    ASSERT_FALSE(outline->parts.empty());
    EXPECT_TRUE(loia::utf8::is_valid(outline->parts.front().name.view()));
    EXPECT_TRUE(loia::utf8::is_valid(music::dump_json(music::semantic_dump(&master), 1).view()));
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    for (const auto format : {engrave::Format::MSCX, engrave::Format::MUSIC_XML}) {
        const auto saved = document.export_score({.format = format});
        ASSERT_TRUE(saved) << static_cast<int>(format);
        EXPECT_TRUE(valid_utf8(as_text(*saved))) << static_cast<int>(format);
    }
}

TEST(Utf8Score, MusicXmlPartNameDisplayOnlyForMusicalAccidentals) {
    struct Case {
        std::string name;
        std::string abbreviation;
        std::string plain_name;
        std::vector<std::string> name_display;
        std::string plain_abbreviation;
        std::vector<std::string> abbreviation_display;
    };

    // EN DASH, MUSIC NATURAL SIGN, EIGHTH NOTE and TRADE MARK SIGN share lead bytes
    // with the flat and sharp signs; only those two get an accidental display.
    const Case cases[] = {
        {"Violin – Solo", "Vln. –", "Violin – Solo", {}, "Vln. –", {}},
        {"Flute ♮ ♪ ™ 日本", "Fl. ♮", "Flute ♮ ♪ ™ 日本", {}, "Fl. ♮", {}},
        {"Clarinet in B♭",
         "B♭ Cl.",
         "Clarinet in Bb",
         {"<display-text>Clarinet in B</display-text>", "<accidental-text>flat</accidental-text>"},
         "Bb Cl.",
         {"<display-text>B</display-text>", "<accidental-text>flat</accidental-text>", "<display-text> Cl.</display-text>"}},
        {"Horn F♯ – 日本",
         "Hn.",
         "Horn F# – 日本",
         {"<display-text>Horn F</display-text>", "<accidental-text>sharp</accidental-text>", "<display-text> – 日本</display-text>"},
         "Hn.",
         {}},
    };

    // The child elements of the first `tag` element, one per line as written, or
    // nullopt without such an element.
    const auto display_children = [](std::string_view xml, const std::string &tag) -> loia::Optional<std::vector<std::string>> {
        const auto begin = xml.find("<" + tag);
        if (begin == std::string_view::npos) return loia::nullopt;
        const auto end = xml.find("</" + tag + ">", begin);
        EXPECT_NE(end, std::string_view::npos);
        std::vector<std::string> children;
        for (auto pos = xml.find('\n', begin); pos != std::string_view::npos && pos < end;) {
            const auto first = xml.find('<', pos);
            if (first >= end) break;
            const auto line_end = xml.find('\n', first);
            children.emplace_back(xml.substr(first, xml.find_last_not_of("\r\n", line_end) + 1 - first));
            pos = line_end;
        }
        return children;
    };

    for (const Case &c : cases) {
        SCOPED_TRACE(c.name);
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened);
        auto *part = master_of(**opened).parts().front();
        part->set_long_name(loia::String(c.name.data(), c.name.size()));
        part->set_short_name(loia::String(c.abbreviation.data(), c.abbreviation.size()));
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const auto xml = as_text(*saved);
        ASSERT_TRUE(valid_utf8(xml));
        EXPECT_NE(xml.find(">" + c.plain_name + "</part-name>"), std::string_view::npos);
        EXPECT_NE(xml.find(">" + c.plain_abbreviation + "</part-abbreviation>"), std::string_view::npos);
        const auto name_display = display_children(xml, "part-name-display");
        EXPECT_EQ(name_display.has_value(), !c.name_display.empty());
        if (name_display) EXPECT_EQ(*name_display, c.name_display);
        const auto abbreviation_display = display_children(xml, "part-abbreviation-display");
        EXPECT_EQ(abbreviation_display.has_value(), !c.abbreviation_display.empty());
        if (abbreviation_display) EXPECT_EQ(*abbreviation_display, c.abbreviation_display);

        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto *reimported = master_of(**reopened).parts().front();
        EXPECT_EQ(reimported->long_name(), c.name.c_str());
        EXPECT_EQ(reimported->short_name(), c.abbreviation.c_str());
    }
}

TEST(Utf8Score, MusicXmlMetronomeSplitsAfterMultibytePrefix) {
    struct Case {
        std::string_view markup;
        std::string_view parentheses;
        std::string_view left;
        std::string_view right;
    };

    const Case cases[] = {
        {"\U0001D11E 日本 <sym>metNoteQuarterUp</sym> = 120 très", "parentheses=\"no\"", ">\U0001D11E 日本 </words>", "> très</words>"},
        {"\U0001D11E\u00A0(<sym>metNoteQuarterUp</sym> = 120) 日本", "parentheses=\"yes\"", ">\U0001D11E\u00A0</words>", "> 日本</words>"},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(c.markup);
        const auto source =
            before_first_chord("<Tempo><tempo>2</tempo><followText>1</followText><text>" + std::string(c.markup) + "</text></Tempo>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        const auto saved = (*opened)->export_score({.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(saved);
        const auto xml = as_text(*saved);
        ASSERT_TRUE(valid_utf8(xml));
        const auto left = xml.find(c.left);
        const auto metronome = xml.find("<metronome");
        const auto right = xml.find(c.right);
        ASSERT_NE(left, std::string_view::npos) << xml;
        ASSERT_NE(metronome, std::string_view::npos);
        ASSERT_NE(right, std::string_view::npos) << xml;
        EXPECT_LT(left, metronome);
        EXPECT_LT(metronome, right);
        EXPECT_NE(xml.find(c.parentheses, metronome), std::string_view::npos);
        EXPECT_NE(xml.find("<beat-unit>quarter</beat-unit>", metronome), std::string_view::npos);
        EXPECT_NE(xml.find("<per-minute>120</per-minute>", metronome), std::string_view::npos);
    }
}

TEST(Utf8Score, ChordSymbolsKeepUnicodeTextThroughRenderAndReopen) {
    using namespace mu::engraving;

    struct Case {
        const char *text;
        int root;
        const char *extension;
    };

    // The parser spells accidentals with ASCII only, so these roots are naturals and
    // everything after the letter is the chord's literal text.
    const Case cases[] = {{"C♯m7", TPC_C, "♯m7"}, {"B♭Δ9", TPC_B, "♭Δ9"}, {"Fø7", TPC_F, "ø7"}};
    for (const Case &c : cases) {
        SCOPED_TRACE(c.text);
        const auto source = before_first_chord(to_std_string(
            loia::format("<Harmony><harmonyInfo><root>{}</root><name>{}</name></harmonyInfo></Harmony>", c.root, c.extension)));
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto harmony_of = [](MasterScore &score) -> Harmony * {
            const auto found = elements_of<Harmony>(score, &EngravingObject::is_harmony, [](auto *object) { return to_harmony(object); });
            return found.size() == 1 ? found.front() : nullptr;
        };
        Harmony *harmony = harmony_of(master);
        ASSERT_NE(harmony, nullptr);
        EXPECT_EQ(harmony->harmony_name(), c.text);

        std::unique_ptr<Harmony> typed(Factory::create_harmony(master.dummy()));
        typed->set_harmony(c.text);
        ASSERT_EQ(typed->chords().size(), 1u);
        EXPECT_EQ(typed->chords().front()->root_tpc(), c.root);
        EXPECT_EQ(typed->harmony_name(), c.text);

        for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
            const auto rendered = document.render({.format = format});
            ASSERT_TRUE(rendered) << rendered.error().message.c_str();
            ASSERT_EQ(rendered->pages.size(), 1u);
            EXPECT_FALSE(rendered->pages.front().empty());
        }
        EXPECT_EQ(harmony->harmony_name(), c.text);
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        EXPECT_NE(as_text(*saved).find("<name>" + std::string(c.extension) + "</name>"), std::string_view::npos);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        Harmony *reread = harmony_of(master_of(**reopened));
        ASSERT_NE(reread, nullptr);
        EXPECT_EQ(reread->harmony_name(), c.text);
    }
}

TEST(Utf8Score, NashvilleHarmonyParsesUnicodeAccidentalsAndPreservesUnsupportedInput) {
    using namespace mu::engraving;

    struct Case {
        const char *input;
        int expected_root;
        const char *expected_name;
    };

    const Case cases[] = {
        {"♭3", TPC_E_B, "b3"}, {"♯4", TPC_F_S, "#4"},    {"♭♭7", TPC_B_BB, "bb7"},  {"♯♯4", TPC_F_SS, "##4"},  {"b3", TPC_E_B, "b3"},
        {"#4", TPC_F_S, "#4"}, {"##4", TPC_F_SS, "##4"}, {"♭3m7", TPC_E_B, "b3m7"}, {"♮3", TPC_INVALID, "♮3"},
    };

    const auto harmony_of = [](MasterScore &score) -> Harmony * {
        const auto found = elements_of<Harmony>(score, &EngravingObject::is_harmony, [](auto *object) { return to_harmony(object); });
        return found.size() == 1 ? found.front() : nullptr;
    };

    for (const Case &c : cases) {
        SCOPED_TRACE(c.input);
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        Segment *seg = master.first_measure()->first(SegmentType::CHORD_REST);
        ASSERT_NE(seg, nullptr);

        Harmony *harmony = Factory::create_harmony(seg);
        harmony->set_track(0);
        harmony->set_harmony_type(HarmonyType::NASHVILLE);
        seg->add(harmony);
        harmony->assign_new_eid();
        harmony->set_harmony(c.input);

        ASSERT_EQ(harmony->chords().size(), 1u);
        EXPECT_EQ(harmony->chords().front()->root_tpc(), c.expected_root);
        EXPECT_EQ(harmony->harmony_name(), c.expected_name);
        EXPECT_TRUE(loia::utf8::is_valid(harmony->harmony_name().view()));
        EXPECT_FALSE(muse::text_ops::contains_char(harmony->harmony_name(), muse::text_ops::SpecialChar::REPLACEMENT_CHARACTER));

        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        const auto xml = as_text(*saved);
        EXPECT_TRUE(valid_utf8(xml));
        EXPECT_EQ(xml.find("\uFFFD"), std::string_view::npos);

        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
        Harmony *reread = harmony_of(master_of(**reopened));
        ASSERT_NE(reread, nullptr);
        EXPECT_EQ(reread->harmony_type(), HarmonyType::NASHVILLE);
        ASSERT_EQ(reread->chords().size(), 1u);
        EXPECT_EQ(reread->chords().front()->root_tpc(), c.expected_root);
        EXPECT_EQ(reread->harmony_name(), c.expected_name);
        EXPECT_FALSE(muse::text_ops::contains_char(reread->harmony_name(), muse::text_ops::SpecialChar::REPLACEMENT_CHARACTER));
    }
}

TEST(Utf8Score, FiguredBassDisplayTextUsesWholePrivateUseGlyphs) {
    using namespace mu::engraving;
    const std::string no_brackets = "<brackets b0=\"0\" b1=\"0\" b2=\"0\" b3=\"0\" b4=\"0\"/>";
    // Modifier codes: 1 double flat, 2 flat, 4 sharp, 7 backslash.
    const auto source = before_first_chord("<FiguredBass><ticks>1/1</ticks><FiguredBassItem>" + no_brackets +
                                           "<prefix>2</prefix><digit>6</digit></FiguredBassItem><FiguredBassItem>" + no_brackets +
                                           "<digit>5</digit><suffix>7</suffix></FiguredBassItem><FiguredBassItem>" + no_brackets +
                                           "<prefix>4</prefix></FiguredBassItem>"
                                           "<FiguredBassItem><brackets b0=\"1\" b1=\"0\" b2=\"0\" b3=\"0\" b4=\"0\"/>"
                                           "<prefix>1</prefix><digit>10</digit></FiguredBassItem></FiguredBass>");
    // Glyphs of the first font in fonts/fonts_figuredbass.xml: flat U+E114, the
    // backslashed 5 U+E211, sharp U+E10E, double flat U+E11A.
    const std::vector<std::string> expected{"\uE1146", "\uE211", "\uE10E", "(\uE11A10"};
    const auto display_texts = [](engrave::Document &document) {
        std::vector<std::string> texts;
        const auto basses = elements_of<FiguredBass>(master_of(document), &EngravingObject::is_figured_bass,
                                                     [](auto *object) { return to_figured_bass(object); });
        EXPECT_EQ(basses.size(), 1u);
        if (basses.size() != 1) return texts;
        for (const FiguredBassItem *item : basses.front()->items()) {
            EXPECT_TRUE(item->has_layout_data());
            if (item->has_layout_data()) texts.push_back(to_std_string(item->ldata()->display_text));
        }
        return texts;
    };

    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG}) {
        const auto rendered = (*opened)->render({.format = format});
        ASSERT_TRUE(rendered) << rendered.error().message.c_str();
        EXPECT_FALSE(rendered->pages.front().empty());
    }
    EXPECT_EQ(display_texts(**opened), expected);

    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_TRUE(valid_utf8(as_text(*saved)));
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(display_texts(**reopened), expected);
}

TEST(Utf8Score, MidiWindows1252TextDecodesAndSurvivesNativeRoundTrip) {
    // Windows-1252: DF sharp s, 80 euro, 93/94 curly quotes, 97 em dash, EF i-diaeresis,
    // 85 ellipsis. None of these byte strings is well-formed UTF-8.
    const auto midi = smf_with_meta({{0x03, "Stra\xDF"
                                            "e \x80 \x93q\x94 \x97"},
                                     {0x05, "na\xEFve\x85"}});
    const loia::String name("Straße € “q” —");
    const loia::String lyric("naïve…");
    const auto check = [&](engrave::Document &document) {
        auto &master = master_of(document);
        ASSERT_FALSE(master.parts().empty());
        const loia::String long_name = master.parts().front()->long_name();
        EXPECT_TRUE(loia::utf8::is_valid(long_name.view()));
        EXPECT_TRUE(long_name.contains(name)) << long_name.c_str();
        const auto lyrics = lyrics_of(master);
        ASSERT_EQ(lyrics.size(), 1u);
        EXPECT_EQ(lyrics.front()->plain_text(), lyric);
    };

    auto opened = g_engine->open(as_bytes(midi), {.format = engrave::Format::MIDI});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    ASSERT_NO_FATAL_FAILURE(check(**opened));
    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    const auto xml = as_text(*saved);
    EXPECT_TRUE(valid_utf8(xml));
    EXPECT_NE(xml.find(to_std_string(name)), std::string_view::npos);
    EXPECT_NE(xml.find(to_std_string(lyric)), std::string_view::npos);
    auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    ASSERT_NO_FATAL_FAILURE(check(**reopened));

    // Well-formed UTF-8 meta text is taken as is.
    auto utf8 =
        g_engine->open(as_bytes(smf_with_meta({{0x03, "二胡 B♭ \U0001D11E"}, {0x05, "你好。"}})), {.format = engrave::Format::MIDI});
    ASSERT_TRUE(utf8) << utf8.error().message.c_str();
    EXPECT_TRUE(master_of(**utf8).parts().front()->long_name().contains("二胡 B♭ \U0001D11E"));
    const auto utf8_lyrics = lyrics_of(master_of(**utf8));
    ASSERT_EQ(utf8_lyrics.size(), 1u);
    EXPECT_EQ(utf8_lyrics.front()->plain_text(), "你好。");
}

TEST(Utf8Score, MidiWindows1252CopyrightDecodesLikeOtherMetaText) {
    // Windows-1252: A9 copyright sign, FC u-diaeresis, 99 trade mark sign.
    auto opened = g_engine->open(as_bytes(smf_with_meta({{0x02, "\xA9 2024 M\xFCller \x99"}})), {.format = engrave::Format::MIDI});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    const loia::String copyright = master_of(**opened).meta_tag("copyright");
    EXPECT_TRUE(loia::utf8::is_valid(copyright.view()));
    EXPECT_EQ(copyright, "© 2024 Müller ™");
    const auto saved = (*opened)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    EXPECT_TRUE(valid_utf8(as_text(*saved)));
    EXPECT_TRUE(loia::utf8::is_valid(music::dump_json(music::semantic_dump(&master_of(**opened)), 1).view()));
}

TEST(Utf8Score, SemanticDumpAndOutlineStripTagsAroundMultibyteNames) {
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *part = master.parts().front();
    part->set_long_name(loia::String("<b>日本語♭\U0001D11E</b>"));
    part->set_short_name(loia::String("<i>é &amp; \u00A0ü</i>"));

    const loia::String dump = music::dump_json(music::semantic_dump(&master), 1);
    EXPECT_TRUE(loia::utf8::is_valid(dump.view()));
    EXPECT_TRUE(dump.view().contains("\"日本語♭\U0001D11E\""));
    EXPECT_TRUE(dump.view().contains("\"é & \u00A0ü\""));
    EXPECT_FALSE(dump.view().contains("<b>"));
    // "日" re-encoded from its bytes read as Latin-1.
    EXPECT_FALSE(dump.view().contains("æ\u0097¥"));

    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->parts.size(), 1u);
    EXPECT_TRUE(loia::utf8::is_valid(outline->parts.front().name.view()));
    EXPECT_TRUE(outline->parts.front().name.view().contains("日本語♭\U0001D11E"));
}

TEST(Utf8Score, CjkAndSupplementaryTextRendersInEveryFormat) {
    using Pages = loia::Vec<loia::Vec<loia::u8>>;
    const auto pages_of = [](std::string_view markup, std::string_view lyric, engrave::RenderFormat format) -> Pages {
        auto source = staff_text_source(markup);
        source.insert(source.find("<Note>"), "<Lyrics><text>" + std::string(lyric) + "</text></Lyrics>");
        auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
        EXPECT_TRUE(opened);
        if (!opened) return {};
        auto rendered = (*opened)->render({.format = format});
        EXPECT_TRUE(rendered);
        if (!rendered) return {};
        if (format == engrave::RenderFormat::PDF) return Pages::of(loia::move(rendered->document));
        return loia::move(rendered->pages);
    };
    for (const auto format : {engrave::RenderFormat::SVG, engrave::RenderFormat::PNG, engrave::RenderFormat::PDF}) {
        SCOPED_TRACE(static_cast<int>(format));
        const auto full = pages_of("<b>日本語</b> abc \U0001D11E é B♭\n<i>中文\u3000第二行</i>", "1.\u3000你好。", format);
        const auto shorter = pages_of("<b>日本</b> abc \U0001D11E é B♭\n<i>中文\u3000第二行</i>", "1.\u3000你好。", format);
        ASSERT_EQ(full.size(), 1u);
        ASSERT_EQ(shorter.size(), 1u);
        EXPECT_FALSE(full.front().empty());
        // One ideograph fewer must change what is drawn.
        EXPECT_NE(full.front(), shorter.front());
        if (format == engrave::RenderFormat::SVG) EXPECT_TRUE(valid_utf8(as_text(full.front())));
    }
}

TEST(Utf8Score, PainterWrapsAnywhereBetweenWholeScalars) {
    using namespace muse::draw;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;

    // Two-, three- and four-byte scalars alternate with digits.
    const std::u32string scalars = U"日0本1語2\U0001D11E3é4€5日6本7語8\U0001D11E9é0€1";
    std::vector<std::string> encoded;
    std::vector<double> advances;
    std::string text;
    for (const char32_t scalar : scalars) {
        loia::String one;
        loia::utf8::append(one, scalar);
        encoded.emplace_back(one.data(), one.size());
        text += encoded.back();
        std::string run;
        for (int i = 0; i < 8; ++i) run += encoded.back();
        advances.push_back(advance_of(document, run) / 8.0);
        ASSERT_GT(advances.back(), 1.0) << encoded.back();
    }

    // Greedy filling by whole scalars; a width is usable when every fit/overflow
    // decision clears the one-pixel resolution of the measured advances.
    const auto fill = [&](double width) -> loia::Optional<std::string> {
        std::string lines;
        double used = 0;
        for (size_t i = 0; i < encoded.size(); ++i) {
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
        if (!lines || lines->find('\n') == std::string::npos) continue;
        SCOPED_TRACE(width);
        ++checked;
        const muse::RectF rect(8, 8, width, 340);
        const Ink wrapped = ink_of(document, [&](Painter &painter) {
            painter.draw_text(rect, ALIGN_LEFT | ALIGN_TOP, TEXT_WRAP_ANYWHERE | TEXT_DONT_CLIP, loia::String(text.data(), text.size()));
        });
        const Ink broken = ink_of(document, [&](Painter &painter) {
            painter.draw_text(rect, ALIGN_LEFT | ALIGN_TOP, TextFlags(TEXT_DONT_CLIP), loia::String(lines->data(), lines->size()));
        });
        ASSERT_GE(ink_right(wrapped), 0);
        EXPECT_TRUE(wrapped == broken) << *lines;
        EXPECT_LE(ink_right(wrapped), rect.right() + 2.0);
    }
    EXPECT_EQ(checked, 3);
}

TEST(Utf8Score, PainterWordWrapAndJustificationTreatUnicodeSpacesAsSpaces) {
    using namespace muse::draw;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &document = **opened;

    // Lines end at a NO-BREAK SPACE and an IDEOGRAPHIC SPACE. The ASCII space inside
    // each line is its fifth scalar but starts at byte 10, the cluster HarfBuzz reports.
    const std::string line = "x日本語 abc";
    const std::string text = line + "\u00A0" + line + "\u3000" + line;
    const double fits = advance_of(document, line);
    const double overflows = std::min(advance_of(document, line + "\u00A0x"), advance_of(document, line + "\u3000x"));
    ASSERT_GT(overflows, fits + 4.0);
    const double width = fits + 0.8 * (overflows - fits);
    const muse::RectF rect(8, 8, width, 340);
    const auto draw = [&](Alignment alignment, TextFlags flags, const std::string &content) {
        return ink_of(document,
                      [&](Painter &painter) { painter.draw_text(rect, alignment, flags, loia::String(content.data(), content.size())); });
    };

    const Ink wrapped = draw(ALIGN_LEFT | ALIGN_TOP, TEXT_WORD_WRAP | TEXT_DONT_CLIP, text);
    const Ink broken = draw(ALIGN_LEFT | ALIGN_TOP, TextFlags(TEXT_DONT_CLIP), line + "\n" + line + "\n" + line);
    const auto lines = ink_bands(broken);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_TRUE(wrapped == broken);

    const auto justified = ink_bands(draw(ALIGN_JUSTIFY | ALIGN_TOP, TEXT_WORD_WRAP | TEXT_DONT_CLIP, text));
    ASSERT_EQ(justified.size(), 3u);
    for (size_t i = 0; i < 3; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(justified[i].left, lines[i].left);
        // Every line but the last stretches its one space to the full width.
        EXPECT_NEAR(justified[i].right - lines[i].right, i < 2 ? width - fits : 0.0, 2.0);
    }
}

TEST(Read, MusicXmlMalformedPartGroupAndPitchStepReturnInvalidInput) {
    auto make_musicxml = [](std::string_view part_list_body, std::string_view step_text) {
        std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="3.1">
  <part-list>
)";
        xml += part_list_body;
        xml += R"(  </part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>1</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
      <note><pitch><step>)";
        xml += step_text;
        xml +=
            R"(</step><octave>4</octave></pitch><duration>4</duration><type>whole</type><notehead-text><display-text>Do</display-text></notehead-text></note>
    </measure>
  </part>
</score-partwise>)";
        return xml;
    };

    const std::string valid_xml = make_musicxml(R"(    <part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
    <score-part id="P1"><part-name>Music</part-name></score-part>
    <part-group type="stop" number="1"/>
)",
                                                "C");
    auto valid = g_engine->open(as_bytes(valid_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(valid) << valid.error().message.c_str();

    const std::string empty_tail_group = make_musicxml(R"(    <score-part id="P1"><part-name>Music</part-name></score-part>
    <part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
    <part-group type="stop" number="1"/>
)",
                                                       "C");
    auto res_empty_tail = g_engine->open(as_bytes(empty_tail_group), {.format = engrave::Format::MUSIC_XML});
    ASSERT_FALSE(res_empty_tail);
    EXPECT_EQ(res_empty_tail.error().code, engrave::ErrorCode::INVALID_INPUT);

    const std::string dup_part_group =
        make_musicxml(R"(    <part-group type="start" number="1"><group-symbol>bracket</group-symbol></part-group>
    <score-part id="P1"><part-name>Music</part-name></score-part>
    <score-part id="P1"><part-name>Dup</part-name></score-part>
    <part-group type="stop" number="1"/>
)",
                      "C");
    auto res_dup_part = g_engine->open(as_bytes(dup_part_group), {.format = engrave::Format::MUSIC_XML});
    ASSERT_FALSE(res_dup_part);
    EXPECT_EQ(res_dup_part.error().code, engrave::ErrorCode::INVALID_INPUT);

    const std::string invalid_step = make_musicxml(R"(    <score-part id="P1"><part-name>Music</part-name></score-part>
)",
                                                   "2");
    auto res_invalid_step = g_engine->open(as_bytes(invalid_step), {.format = engrave::Format::MUSIC_XML});
    ASSERT_FALSE(res_invalid_step);
    EXPECT_EQ(res_invalid_step.error().code, engrave::ErrorCode::INVALID_INPUT);
}
