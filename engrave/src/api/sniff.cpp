#include "sniff.h"

#include <cctype>
#include <string_view>

#include <loia/algo.h>
#include <loia/json.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>

#include "global/io/byteview.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/serialization/zipreader.h"
#include <engrave/fs.h>

namespace engrave {
namespace {
bool ends_with(loia::StrView text, loia::StrView suffix) {
    return text.size() >= suffix.size() && loia::equal(suffix.begin(), suffix.end(), text.end() - suffix.size(), text.end(),
                                                       [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
}

loia::Optional<Format> sniff_zip(loia::StrView data) {
    muse::io::ByteView buffer(loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(data.data()), data.size()));
    buffer.open(muse::io::IODevice::READ_ONLY);
    muse::ZipReader zip(&buffer);
    if (zip.has_error()) return loia::nullopt;
    if (zip.file_exists("META-INF/container.xml")) {
        muse::XmlStreamReader xml(zip.file_data("META-INF/container.xml"));
        bool musicxml = false;
        while (!xml.at_end()) {
            xml.read_next();
            if (!xml.is_start_element() || xml.name() != "rootfile") continue;
            const loia::String path = xml.attribute("full-path").to_loia_string();
            if (ends_with(path, ".mscx")) return Format::MSCZ;
            musicxml = musicxml || ends_with(path, ".musicxml") || (ends_with(path, ".xml") && !path.starts_with("META-INF/"));
        }
        if (musicxml) return Format::MXL;
    }
    if (zip.file_exists("Content/score.gpif")) return Format::GUITAR_PRO;
    return loia::nullopt;
}

loia::Optional<Format> sniff_xml(loia::StrView data) {
    if (!looks_like_xml(data)) return loia::nullopt;
    muse::XmlStreamReader xml{std::string_view(data.data(), data.size())};
    while (!xml.at_end()) {
        xml.read_next();
        if (xml.is_start_element()) {
            if (xml.name() == "museScore") return Format::MSCX;
            if (xml.name() == "score-partwise" || xml.name() == "score-timewise") return Format::MUSIC_XML;
            return loia::nullopt;
        }
    }
    return loia::nullopt;
}
} // namespace

bool looks_like_xml(loia::StrView data) {
    const bool little_endian = data.starts_with("\xFF\xFE");
    if (little_endian || data.starts_with("\xFE\xFF")) {
        data.remove_prefix(2);
        while (data.size() >= 2) {
            const char ch = data[little_endian ? 0 : 1];
            if (data[little_endian ? 1 : 0] != '\0') return false;
            if (ch == '<') return true;
            if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') return false;
            data.remove_prefix(2);
        }
        return false;
    }
    if (data.starts_with("\xEF\xBB\xBF")) data.remove_prefix(3);
    const auto first = data.find_first_not_of(" \t\r\n");
    return first && data[*first] == '<';
}

loia::Optional<Format> sniff_format(loia::StrView data) {
    const loia::StrView head(data.data(), loia::min<loia::usize>(data.size(), 64));
    if (head.starts_with("PK\x03\x04")) {
        if (auto format = sniff_zip(data)) return format;
    }
    loia::StrView text = data;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first && text[*first] == '{') {
        loia::JsonReader reader(text, {.allow_bom = false});
        if (reader.begin_object()) {
            loia::String key;
            bool first_key = true;
            bool has_mnx_object = false;
            while (reader.next_object_key(first_key, key)) {
                if (key == "mnx") {
                    has_mnx_object = (reader.peek() == loia::JsonToken::ObjectStart);
                }
                if (!reader.skip_value()) break;
            }
            if (!reader.has_error() && reader.expect_eof() && has_mnx_object) return Format::MNX;
        }
    }
    if (head.starts_with("MThd")) return Format::MIDI;
    if (auto format = sniff_xml(data)) return format;
    // importGTP's magics: Power Tab, GP6 (BCFZ), and GP1-5, whose header is a
    // length byte followed by "FICHIER GUITAR PRO" or "FICHIER GUITARE PRO".
    if (head.starts_with("ptab") || head.starts_with("BCFZ") || (!head.empty() && head.substr(1).starts_with("FICHIER GUITAR")))
        return Format::GUITAR_PRO;
    return loia::nullopt;
}

loia::Optional<Format> format_from_extension(loia::StrView name) {
    loia::String ext(fs::extension(name));
    for (char &c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".mnx") return Format::MNX;
    if (ext == ".mscz") return Format::MSCZ;
    if (ext == ".mscx") return Format::MSCX;
    if (ext == ".musicxml" || ext == ".xml") return Format::MUSIC_XML;
    if (ext == ".mxl") return Format::MXL;
    if (ext == ".mid" || ext == ".midi" || ext == ".kar") return Format::MIDI;
    if (ext == ".gp" || ext == ".gp3" || ext == ".gp4" || ext == ".gp5" || ext == ".gp6" || ext == ".gp7" || ext == ".gpx" ||
        ext == ".gtp" || ext == ".ptb")
        return Format::GUITAR_PRO;
    return loia::nullopt;
}

} // namespace engrave
