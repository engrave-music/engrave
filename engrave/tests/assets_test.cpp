// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>
#include <stdexcept>

#include <ft2build.h>
#include <loia/box.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/thread.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/score/json.h"
#include <engrave/fs.h>
#include FT_FREETYPE_H

#include "draw/internal/fontfaceft.h"
#include "draw/types/font.h"
#include "engrave/src/api/state.h"
#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/fonts_engine_proxy.h"
#include "engrave/src/runtime/resource_filesystem.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "global/types/text_ops.h"
#include <engrave/engine.h>

namespace {
void expect(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

std::string read(loia::StrView p) {
    const auto data = engrave::fs::read_file_string(p);
    expect(bool(data), "Cannot read font test input");
    return std::string(data->data(), data->size());
}

struct FontFixture {
    std::string bytes;
    std::string family;
    bool bold = false;
    bool italic = false;
};

FontFixture inspect_font(FT_Library lib, loia::StrView p) {
    FontFixture result;
    result.bytes = read(p);
    FT_Face face = nullptr;
    expect(FT_New_Memory_Face(lib, reinterpret_cast<const FT_Byte *>(result.bytes.data()), static_cast<FT_Long>(result.bytes.size()), 0,
                              &face) == 0,
           "Invalid font fixture");

    struct FaceGuard {
        FT_Face p;

        ~FaceGuard() {
            if (p) FT_Done_Face(p);
        }
    } guard{face};

    expect(face->num_faces == 1 && face->family_name, "Use a single-face font fixture");
    result.family = face->family_name;
    result.bold = (face->style_flags & FT_STYLE_FLAG_BOLD) != 0;
    result.italic = (face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    return result;
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 4 && argc != 5) throw std::invalid_argument("Usage: assets_test ASSETS UNREGISTERED_FONT OUTPUT_DIRECTORY [SOUNDFONT]");
        const auto abs_out = engrave::fs::absolute(argv[3]);
        expect(bool(abs_out), "Cannot resolve output directory");
        const loia::String out = *abs_out;
        expect(engrave::fs::create_directories(out).is_ok(), "Cannot create output directory");
        FT_Library lib = nullptr;
        expect(FT_Init_FreeType(&lib) == 0, "Cannot initialize FreeType for test");

        struct LibGuard {
            FT_Library p;

            ~LibGuard() { FT_Done_FreeType(p); }
        } lg{lib};

        const auto fixture = inspect_font(lib, argv[2]);
        const auto &bytes = fixture.bytes;
        const std::string family = fixture.family;
        const auto input = engrave::fs::join(out, "mutable-input.ttf");
        expect(bool(engrave::fs::write_file_string(input, loia::StrView(bytes.data(), bytes.size()))), "Cannot write test font");
        engrave::EngineOptions options;
        options.resources = argv[1];
        auto created = engrave::Engine::create(options);
        expect(bool(created), "Cannot create public engine for asset tests");
        auto public_engine = std::move(*created);
        const auto startup_fonts = public_engine->runtime_fonts();
        expect(startup_fonts.empty(), "Bundled fonts appeared as runtime registrations");
        engrave::CreateOptions create;
        create.template_path = options.resources + "/templates/01-General/01-Treble_Clef/01-Treble_Clef.mscx";
        auto opened = public_engine->create_document(create);
        expect(bool(opened), "Cannot create public document for asset tests");
        auto document = std::move(*opened);
        auto &context = engrave::DocumentAccess::context(*document);
        music::RuntimeAssets &assets = context.assets();
        music::RuntimeFontsEngine *engine = &assets.fonts_engine();
        muse::draw::Font font(muse::draw::Font::FontFamily(family), muse::draw::Font::Type::TEXT);
        font.set_point_size_f(12);
        const std::u32string sample_str = U"MMMWWWiii012345";
        const loia::Span<const char32_t> sample(sample_str.data(), sample_str.size());
        const auto before = engine->horizontal_advance(font, sample); // Cache its missing-family fallback.
        const auto initial_count = assets.fonts().size();
        const auto added_info = assets.add_font(input);
        expect(bool(added_info), "Cannot register font");
        const auto &info = *added_info;
        expect(info.family == family && info.path != input, "Font was not copied with correct family");
        expect(assets.fonts().size() == initial_count + 1, "Font registry count mismatch");
        const auto public_fonts = public_engine->runtime_fonts();
        expect(public_fonts.size() == initial_count + 1 && public_fonts.back().id == info.id && public_fonts.back().family == info.family &&
                   public_fonts.back().bold == info.bold && public_fonts.back().italic == info.italic &&
                   public_fonts.back().path == info.path && public_fonts.back().content_fingerprint == info.content_hash,
               "Public font metadata does not match the active retained font");
        const auto after = engine->horizontal_advance(font, sample);
        expect(before > 0 && after > 0 && loia::abs(after - before) > 0.01,
               "Cached fallback was not invalidated; choose an unregistered font");
        // A family that only ships a Medium/Bold face (FreeType flags it bold)
        // must still satisfy the regular lookup with that registered face.
        const bool bold_only_family = info.bold && !info.italic;
        double bold_advance = 0;
        if (bold_only_family) {
            muse::draw::Font bold_font(font);
            bold_font.set_bold(true);
            bold_advance = engine->horizontal_advance(bold_font, sample);
            expect(loia::abs(after - bold_advance) < 0.0001, "Regular lookup of a bold-only family did not use the registered face");
        }
        // Every face size borrows the same registry bytes. Replacing the active
        // resource must leave already-created faces usable until they die.
        {
            const auto borrowed = context.fonts_database().font_data(muse::draw::FontDataKey(font.family()), muse::draw::Font::Type::TEXT);
            {
                const auto table = context.fonts_database().active_table();
                const auto *record = music::find_record(*table, borrowed.key);
                expect(record && record->bytes && borrowed.data.data() == (*record->bytes)->data(),
                       "Runtime font lookup copied resource bytes");
            }
            loia::Vec<loia::Box<muse::draw::FontFaceFT>> faces;
            for (int size = 10; size < 20; ++size) {
                auto face = loia::make_box<muse::draw::FontFaceFT>();
                expect(face->load({borrowed.key, muse::draw::Font::Type::TEXT, size}, borrowed, false), "Cannot load borrowed font face");
                faces.push_back(loia::move(face));
            }
            const auto padded_path = engrave::fs::join(out, "replacement.ttf");
            {
                std::string padded_bytes = bytes;
                padded_bytes.append("\0\0\0\0", 4);
                expect(bool(engrave::fs::write_file_string(padded_path, loia::StrView(padded_bytes.data(), padded_bytes.size()))),
                       "Cannot write replacement font");
            }
            const auto replacement = assets.add_font(padded_path);
            expect(bool(replacement) && replacement->id != info.id, "Replacement font was not registered");
            const auto replaced = context.fonts_database().font_data(borrowed.key, muse::draw::Font::Type::TEXT);
            expect(replaced.data.data() != borrowed.data.data(), "Replacement reused old resource bytes");
            for (const auto &face : faces) expect(face->glyph_index(U'M') != 0, "Replacement invalidated a borrowed face");
            const auto reactivated = assets.add_font(input);
            expect(bool(reactivated) && reactivated->id == info.id, "Original resource reactivation failed");
            for (const auto &face : faces) expect(face->glyph_index(U'W') != 0, "Reactivation invalidated a borrowed face");
        }
        const auto again = assets.add_font(input);
        expect(bool(again) && again->id == info.id && again->path == info.path, "Identical font was not deduplicated");
        expect(assets.fonts().size() == initial_count + 1, "Deduplication added a font");
        muse::draw::Font folded(muse::draw::Font::FontFamily(muse::text_ops::to_lower(muse::text_ops::from_utf8(family))),
                                muse::draw::Font::Type::TEXT);
        folded.set_point_size_f(12);
        expect(loia::abs(engine->horizontal_advance(folded, sample) - after) < 0.0001, "Family lookup lost case-insensitivity");
        expect(bool(engrave::fs::write_file_string(input, "invalid-font")), "Cannot overwrite test font");
        const auto bad = assets.add_font(input);
        expect(!bad && assets.fonts().size() == initial_count + 1, "Bad font changed registry");
        expect(read(info.path) == bytes, "Cached font changed with source file");
        expect(loia::abs(engine->horizontal_advance(font, sample) - after) < 0.0001, "Bad input changed font engine state");
        bool thread_rejected = false, engine_thread_rejected = false;
        loia::Thread other([&] {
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
        });
        other.join();
        expect(thread_rejected && engine_thread_rejected, "Font service accepted wrong thread");
        const auto active = assets.fonts();
        expect(active.back().content_hash == info.content_hash, "Font fingerprint changed");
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
        result.set("immutableCopy", true);
        result.set("caseInsensitive", true);
        result.set("wrongThreadRejected", true);
        loia::Optional<loia::JsonObject> soundfont_obj;
        if (argc == 5) {
            const auto sound_bytes = read(argv[4]);
            const auto sound_input = engrave::fs::join(out, "mutable-input.sf2");
            expect(bool(engrave::fs::write_file_string(sound_input, loia::StrView(sound_bytes.data(), sound_bytes.size()))),
                   "Cannot write SoundFont test fixture");
            const auto frozen_sound = assets.freeze_sound_font(sound_input);
            expect(bool(frozen_sound), "Cannot freeze SoundFont");
            const auto &sound = *frozen_sound;
            const auto repeated = assets.freeze_sound_font(sound_input);
            expect(bool(repeated) && sound.path != sound_input && repeated->path == sound.path, "SoundFont immutable copy/dedup failed");
            expect(read(sound.path) == sound_bytes, "SoundFont copy changed bytes");
            const auto cache_dir = engrave::fs::parent_path(sound.path);
            const auto initial_entries = engrave::fs::list_directory(cache_dir);
            expect(bool(initial_entries), "Cannot list SoundFont cache dir");
            const auto file_count = initial_entries->size();
            expect(bool(engrave::fs::write_file_string(sound_input, "invalid-soundfont")), "Cannot overwrite SoundFont fixture");
            expect(!assets.freeze_sound_font(sound_input), "Invalid SoundFont was published");
            const auto after_entries = engrave::fs::list_directory(cache_dir);
            expect(bool(after_entries) && after_entries->size() == file_count, "Rejected SoundFont leaked a cache file");
            expect(read(sound.path) == sound_bytes, "Source mutation altered retained SoundFont");
            bool wrong_thread = false;
            loia::Thread wrong([&] {
                try {
                    loia::ignore = assets.freeze_sound_font(sound.path);
                } catch (const std::exception &) {
                    wrong_thread = true;
                }
            });
            wrong.join();
            expect(wrong_thread, "SoundFont accepted wrong owner thread");
            loia::JsonObject sf = loia::JsonObject::sorted();
            sf.set("cachedPath", sound.path.c_str());
            sf.set("contentHash", sound.content_hash.c_str());
            sf.set("sourceBytes", sound_bytes.size());
            sf.set("invalidRejected", true);
            sf.set("immutableCopy", true);
            soundfont_obj = loia::move(sf);
        }
        if (argc == 5) {
            auto &audio = context.audio();
            expect(!music::engine_audio_initialized(audio), "Audio started before selecting a SoundFont");
            const auto sound_input_value = engrave::fs::join(out, "mutable-input.sf2");
            const auto sound_bytes_value = read(argv[4]);
            expect(
                bool(engrave::fs::write_file_string(sound_input_value, loia::StrView(sound_bytes_value.data(), sound_bytes_value.size()))),
                "Cannot write SoundFont fixture");
            expect(bool(public_engine->set_soundfonts(loia::Vec<loia::String>::of(sound_input_value))), "Cannot select valid SoundFont");
            const auto selection = public_engine->capabilities().soundfonts;
            expect(selection.size() == 1 && selection[0] != sound_input_value, "SoundFont selection was not retained");
            expect(!music::engine_audio_initialized(audio), "Selecting a SoundFont started audio services");
            expect(bool(engrave::fs::write_file_string(sound_input_value, loia::StrView("RIFF\x04\0\0\0sfbk", 12))),
                   "Cannot overwrite SoundFont fixture");
            expect(read(selection[0]) == sound_bytes_value, "Retained SoundFont changed with its source");
            const auto invalid = public_engine->set_soundfonts(loia::Vec<loia::String>::of(sound_input_value));
            expect(!invalid && invalid.error().code == engrave::ErrorCode::INVALID_INPUT, "Invalid SoundFont was accepted");
            expect(public_engine->capabilities().soundfonts == selection, "Invalid selection changed capabilities");
            expect(!music::engine_audio_initialized(audio), "Failed SoundFont selection started audio services");
            expect(bool(engrave::fs::write_file_string(sound_input_value, "invalid-soundfont")), "Cannot overwrite SoundFont fixture");
            soundfont_obj->set("publicSelectionDeferredAudio", true);
            result.set("soundfont", loia::move(*soundfont_obj));
        }
        { auto doomed = loia::move(document); }
        auto lease = assets.retain();
        expect(bool(assets.shutdown()), "RuntimeAssets shutdown failed");
        expect(engrave::fs::exists(info.path), "Outstanding lease lost its font file");
        if (const auto *sf = result.find_value("soundfont"))
            expect(engrave::fs::exists(music::json_as<loia::StrView>((*sf)["cachedPath"])), "Outstanding lease lost its SoundFont file");
        lease.reset();
        expect(!engrave::fs::exists(info.path), "Font cache survived runtime shutdown");
        if (const auto *sf = result.find_value("soundfont"))
            expect(!engrave::fs::exists(music::json_as<loia::StrView>((*sf)["cachedPath"])), "SoundFont cache survived runtime shutdown");
        { auto doomed = loia::move(public_engine); }
        expect(muse::io::file_system() == nullptr, "Engine teardown left the file system bound");
        result.set("contextTeardown", true);
        result.set("shutdownCleanup", true);
        result.set("leaseDeferredCleanup", true);
        const music::Json result_json(loia::move(result));
        const loia::String evidence = music::dump_json(result_json, 2);
        expect(bool(engrave::fs::write_file_string(engrave::fs::join(out, "evidence.json"), evidence)), "Cannot write evidence");
        std::cout << music::dump_json(result_json).c_str() << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
