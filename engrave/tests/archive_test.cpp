// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

TEST("Archive/ExcerptMixOnlyPatchesCanonicalSettings") {
    constexpr loia::StrView nested = "Excerpts/0_Piano/plugin/audiosettings.json";
    constexpr loia::StrView opaque = R"({ "plugin": true, "tracks": [1, 2] })";
    constexpr loia::StrView canonical = "Excerpts/0_Piano/audiosettings.json";
    for (bool malformed : {false, true}) {
        loia::Vec<loia::u8> input;
        base::io::Buffer buffer(&input);
        REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
        base::ZipWriter writer(&buffer);
        const auto add = [&](loia::StrView name, loia::StrView text) { writer.add_file(name, text.as_bytes()); };
        add_linked_score(writer, "0_Piano", "Piano", "piano");
        add(nested, opaque);
        add(canonical, malformed ? "not JSON" : "{}");
        writer.close();
        buffer.close();
        auto doc = test::core_env().engine->open(input);
        REQUIRE(doc, "{}", doc.error().message);
        const ScoreSel part{(*doc)->outline()->excerpts.front().id};
        REQUIRE(!refused((*doc)->set_audio_mix({.score = part, .master = MixPatch{.mute = true}})));
        auto out = (*doc)->export_score_with_warnings({.format = Format::MSCZ});
        REQUIRE(out);
        base::io::ByteView saved(out->bytes);
        REQUIRE(saved.open(base::io::IODevice::READ_ONLY));
        base::ZipReader zip(&saved);
        const auto plugin = zip.file_data(nested);
        CHECK(loia::StrView(reinterpret_cast<const char *>(plugin.data()), plugin.size()) == opaque);
        const auto settings = zip.file_data(canonical);
        REQUIRE(!zip.has_error());
        const loia::StrView text(reinterpret_cast<const char *>(settings.data()), settings.size());
        CHECK(any_of_in(out->warnings, [](const auto &w) { return w.code == "AUDIO_SETTINGS_UNPATCHED"; }) == malformed);
        if (malformed) {
            CHECK(text == "not JSON");
        } else {
            const auto json = loia::parse_json(text);
            REQUIRE(json);
            CHECK((*json)["master"]["mute"].try_bool().value_or(false));
        }
    }
}
