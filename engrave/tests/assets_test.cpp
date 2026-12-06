// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>
#include <stdexcept>
#include <string>

#include <ft2build.h>
#include <loia/math.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/thread.h>
#include <loia/utility.h>
#include <loia/vec.h>
#include FT_FREETYPE_H

#include "draw/types/font.h"
#include "engrave/src/api/state.h"
#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/fonts_engine_proxy.h"
#include "engrave/src/runtime/resource_filesystem.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "engrave/src/score/json.h"
#include <engrave/engine.h>
#include <engrave/fs.h>

namespace {
void expect(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

std::string read_bytes(loia::StrView p) {
    const auto data = engrave::fs::read_file_string(p);
    expect(bool(data), "Cannot read asset test input");
    return std::string(data->data(), data->size());
}

std::string inspect_font_family(const std::string &bytes) {
    FT_Library lib = nullptr;
    expect(FT_Init_FreeType(&lib) == 0, "Cannot initialize FreeType for test");

    struct LibGuard {
        FT_Library p;

        ~LibGuard() { FT_Done_FreeType(p); }
    } lg{lib};

    FT_Face face = nullptr;
    expect(FT_New_Memory_Face(lib, reinterpret_cast<const FT_Byte *>(bytes.data()), static_cast<FT_Long>(bytes.size()), 0, &face) == 0,
           "Invalid font fixture");

    struct FaceGuard {
        FT_Face p;

        ~FaceGuard() {
            if (p) FT_Done_Face(p);
        }
    } fg{face};

    expect(face->num_faces == 1 && face->family_name, "Use a single-face font fixture");
    return face->family_name;
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 4 && argc != 5) throw std::invalid_argument("Usage: assets_test ASSETS UNREGISTERED_FONT OUTPUT_DIRECTORY [SOUNDFONT]");
        const auto abs_out = engrave::fs::absolute(argv[3]);
        expect(bool(abs_out), "Cannot resolve output directory");
        const loia::String out = *abs_out;
        expect(engrave::fs::create_directories(out).is_ok(), "Cannot create output directory");

        const std::string bytes = read_bytes(argv[2]);
        const std::string family = inspect_font_family(bytes);
        const auto input = engrave::fs::join(out, "mutable-input.ttf");
        expect(bool(engrave::fs::write_file_string(input, loia::StrView(bytes.data(), bytes.size()))), "Cannot write test font");

        engrave::EngineOptions options;
        options.resources = argv[1];
        auto created = engrave::Engine::create(options);
        expect(bool(created), "Cannot create public engine for asset tests");
        auto public_engine = loia::move(*created);
        expect(public_engine->runtime_fonts().empty(), "Bundled fonts appeared as runtime registrations");

        engrave::CreateOptions create;
        create.template_path = options.resources + "/templates/01-General/01-Treble_Clef/01-Treble_Clef.mscx";
        auto opened = public_engine->create_document(create);
        expect(bool(opened), "Cannot create public document for asset tests");
        auto document = loia::move(*opened);
        auto &context = engrave::DocumentAccess::context(*document);
        music::RuntimeAssets &assets = context.assets();
        music::RuntimeFontsEngine *engine = &assets.fonts_engine();

        muse::draw::Font font(muse::draw::Font::FontFamily(family), muse::draw::Font::Type::TEXT);
        font.set_point_size_f(12);
        const std::u32string sample_str = U"MMMWWWiii012345";
        const loia::Span<const char32_t> sample(sample_str.data(), sample_str.size());
        const auto before = engine->horizontal_advance(font, sample); // Cache missing-family fallback.

        // Font add, replacement, reactivation, and invalid-input rejection.
        const auto initial_count = assets.fonts().size();
        const auto added = assets.add_font(input);
        expect(bool(added), "Cannot register font");
        const auto info = *added;
        expect(info.family == family && info.path != input && assets.fonts().size() == initial_count + 1, "Font registration mismatch");
        const auto after = engine->horizontal_advance(font, sample);
        expect(before > 0 && after > 0 && loia::abs(after - before) > 0.01, "Cached fallback was not invalidated");

        // Bold/Medium-only family must still satisfy regular lookup with the registered face.
        const bool bold_only_family = info.bold && !info.italic;
        double bold_advance = 0;
        if (bold_only_family) {
            muse::draw::Font bold_font(font);
            bold_font.set_bold(true);
            bold_advance = engine->horizontal_advance(bold_font, sample);
            expect(loia::abs(after - bold_advance) < 0.0001, "Regular lookup of a bold-only family did not use the registered face");
        }

        std::string padded = bytes;
        padded.append("\0\0\0\0", 4);
        expect(bool(engrave::fs::write_file_string(input, loia::StrView(padded.data(), padded.size()))), "Cannot write replacement font");
        const auto replaced = assets.add_font(input);
        expect(bool(replaced) && replaced->id != info.id && assets.fonts().size() == initial_count + 1, "Font replacement failed");
        expect(bool(engrave::fs::write_file_string(input, loia::StrView(bytes.data(), bytes.size()))), "Cannot restore font input");
        const auto reactivated = assets.add_font(input);
        expect(bool(reactivated) && reactivated->id == info.id && reactivated->path == info.path, "Font reactivation/dedup failed");
        expect(bool(engrave::fs::write_file_string(input, "invalid-font")), "Cannot overwrite test font");
        expect(!assets.add_font(input) && read_bytes(info.path) == bytes, "Bad font altered registry or retained copy");

        bool thread_rejected = false, engine_thread_rejected = false;
        loia::Thread([&] {
            try {
                assets.fonts();
            } catch (const std::exception &) {
                thread_rejected = true;
            }
            try {
                engine->height(font);
            } catch (const std::exception &) {
                engine_thread_rejected = true;
            }
        }).join();
        expect(thread_rejected && engine_thread_rejected, "Font service accepted wrong thread");

        loia::JsonObject result = loia::JsonObject::sorted();
        result.set("status", "passed");
        result.set("family", family);
        result.set("id", info.id);
        result.set("contentHash", info.content_hash.c_str());
        result.set("cachedPath", info.path.c_str());
        result.set("before", before);
        result.set("after", after);
        result.set("bold", info.bold);
        result.set("boldOnlyFamily", bold_only_family);
        result.set("boldAdvance", bold_advance);
        result.set("sourceBytes", bytes.size());

        loia::String sound_cached_path;
        if (argc == 5) {
            auto &audio = context.audio();
            expect(!music::engine_audio_initialized(audio), "Audio started before selecting a SoundFont");
            const auto sound_bytes = read_bytes(argv[4]);
            const auto sound_input = engrave::fs::join(out, "mutable-input.sf2");
            expect(bool(engrave::fs::write_file_string(sound_input, loia::StrView(sound_bytes.data(), sound_bytes.size()))),
                   "Cannot write SoundFont fixture");
            const auto frozen = assets.freeze_sound_font(sound_input);
            expect(bool(frozen) && frozen->path != sound_input && read_bytes(frozen->path) == sound_bytes, "SoundFont freeze failed");
            sound_cached_path = frozen->path;
            expect(bool(public_engine->set_soundfonts(loia::Vec<loia::String>::of(sound_input))), "Cannot select valid SoundFont");
            expect(!music::engine_audio_initialized(audio), "Selecting a SoundFont started audio services");
            expect(bool(engrave::fs::write_file_string(sound_input, "invalid-soundfont")), "Cannot overwrite SoundFont fixture");
            expect(!assets.freeze_sound_font(sound_input) && read_bytes(sound_cached_path) == sound_bytes,
                   "Invalid SoundFont altered copy");
            const auto bad_sel = public_engine->set_soundfonts(loia::Vec<loia::String>::of(sound_input));
            expect(!bad_sel && bad_sel.error().code == engrave::ErrorCode::INVALID_INPUT, "Invalid SoundFont selection was accepted");

            bool wrong_thread = false;
            loia::Thread([&] {
                try {
                    loia::ignore = assets.freeze_sound_font(sound_cached_path);
                } catch (const std::exception &) {
                    wrong_thread = true;
                }
            }).join();
            expect(wrong_thread, "SoundFont accepted wrong owner thread");

            loia::JsonObject sf = loia::JsonObject::sorted();
            sf.set("cachedPath", sound_cached_path.c_str());
            sf.set("contentHash", frozen->content_hash.c_str());
            sf.set("sourceBytes", sound_bytes.size());
            result.set("soundfont", loia::move(sf));
        }

        // Shutdown defers cleanup while a retain() lease is held, then removes all retained copies.
        { auto doomed = loia::move(document); }
        auto lease = assets.retain();
        expect(bool(assets.shutdown()), "RuntimeAssets shutdown failed");
        expect(engrave::fs::exists(info.path), "Outstanding lease lost its font file");
        if (!sound_cached_path.empty()) expect(engrave::fs::exists(sound_cached_path), "Outstanding lease lost its SoundFont file");
        lease.reset();
        expect(!engrave::fs::exists(info.path), "Font cache survived runtime shutdown");
        if (!sound_cached_path.empty()) expect(!engrave::fs::exists(sound_cached_path), "SoundFont cache survived runtime shutdown");

        { auto doomed = loia::move(public_engine); }
        expect(muse::io::file_system() == nullptr, "Engine teardown left the file system bound");

        const music::Json result_json(loia::move(result));
        expect(bool(engrave::fs::write_file_string(engrave::fs::join(out, "evidence.json"), music::dump_json(result_json, 2))),
               "Cannot write evidence");
        std::cout << music::dump_json(result_json).c_str() << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
