// SPDX-License-Identifier: GPL-3.0-only

#include <ft2build.h>
#include FT_FREETYPE_H

import loia;
import engrave.base;
import engrave.draw;
import engrave;
import engrave.fs;
import engrave.api.internal.audio;
import engrave.api.internal;
import engrave.test_json;

namespace {
void expect(bool value, const char *message) {
    if (!value) loia::panic(message);
}

loia::String read_bytes(loia::StrView p) {
    auto data = engrave::fs::read_file_string(p);
    expect(bool(data), "Cannot read asset test input");
    return loia::move(*data);
}

loia::String inspect_font_family(loia::StrView bytes) {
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
    if (argc != 4 && argc != 5) {
        loia::eprintln("Usage: assets_test ASSETS UNREGISTERED_FONT OUTPUT_DIRECTORY [SOUNDFONT]");
        return 1;
    }
    const auto abs_out = engrave::fs::absolute(argv[3]);
    expect(bool(abs_out), "Cannot resolve output directory");
    const loia::String out = *abs_out;
    expect(engrave::fs::create_directories(out).is_ok(), "Cannot create output directory");

    const loia::String bytes = read_bytes(argv[2]);
    const loia::String family = inspect_font_family(bytes);
    const auto input = engrave::fs::join(out, "mutable-input.ttf");
    expect(bool(engrave::fs::write_file_string(input, bytes)), "Cannot write test font");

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
    auto &context = engrave::DocAccess::context(*document);
    engrave::runtime::RuntimeAssets &assets = context.assets();
    engrave::base::draw::FontEngine *engine = &assets.font_engine();

    engrave::base::draw::Font font(engrave::base::draw::Font::FontFamily(family), engrave::base::draw::Font::Type::TEXT);
    font.set_point_size_f(12);
    static constexpr char32_t sample_str[] = U"MMMWWWiii012345";
    const loia::Span<const char32_t> sample(sample_str, sizeof(sample_str) / sizeof(char32_t) - 1);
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
        engrave::base::draw::Font bold_font(font);
        bold_font.set_bold(true);
        bold_advance = engine->horizontal_advance(bold_font, sample);
        expect(loia::abs(after - bold_advance) < 0.0001, "Regular lookup of a bold-only family did not use the registered face");
    }

    loia::String padded = bytes;
    padded.append("\0\0\0\0", 4);
    expect(bool(engrave::fs::write_file_string(input, padded)), "Cannot write replacement font");
    const auto replaced = assets.add_font(input);
    expect(bool(replaced) && replaced->id != info.id && assets.fonts().size() == initial_count + 1, "Font replacement failed");
    expect(bool(engrave::fs::write_file_string(input, bytes)), "Cannot restore font input");
    const auto reactivated = assets.add_font(input);
    expect(bool(reactivated) && reactivated->id == info.id && reactivated->path == info.path, "Font reactivation/dedup failed");
    expect(bool(engrave::fs::write_file_string(input, "invalid-font")), "Cannot overwrite test font");
    expect(!assets.add_font(input) && read_bytes(info.path) == bytes, "Bad font altered registry or retained copy");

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
        expect(!engrave::runtime::engine_audio_initialized(audio), "Audio started before selecting a SoundFont");
        const auto sound_bytes = read_bytes(argv[4]);
        const auto sound_input = engrave::fs::join(out, "mutable-input.sf2");
        expect(bool(engrave::fs::write_file_string(sound_input, sound_bytes)), "Cannot write SoundFont fixture");
        const auto frozen = assets.freeze_sound_font(sound_input);
        expect(bool(frozen) && frozen->path != sound_input && read_bytes(frozen->path) == sound_bytes, "SoundFont freeze failed");
        sound_cached_path = frozen->path;
        expect(bool(public_engine->set_soundfonts(loia::Vec<loia::String>::of(sound_input))), "Cannot select valid SoundFont");
        expect(!engrave::runtime::engine_audio_initialized(audio), "Selecting a SoundFont started audio services");
        expect(bool(engrave::fs::write_file_string(sound_input, "invalid-soundfont")), "Cannot overwrite SoundFont fixture");
        expect(!assets.freeze_sound_font(sound_input) && read_bytes(sound_cached_path) == sound_bytes, "Invalid SoundFont altered copy");
        const auto bad_sel = public_engine->set_soundfonts(loia::Vec<loia::String>::of(sound_input));
        expect(!bad_sel && bad_sel.error().code == engrave::ErrorCode::INVALID_INPUT, "Invalid SoundFont selection was accepted");

        const auto registration_source = engrave::fs::join(out, "registered.sf2");
        expect(bool(engrave::fs::write_file_string(registration_source, sound_bytes)), "Cannot create registration fixture");
        const auto registered = public_engine->register_asset(engrave::AssetKind::SOUNDFONT, registration_source);
        expect(registered && engrave::fs::remove(registration_source).value_or(false), "Cannot register and delete a SoundFont source");
        expect(bool(public_engine->set_soundfonts({})), "Cannot clear selection");
        engrave::AssetConfig retained;
        retained.soundfonts = loia::Vec<engrave::AssetRef>::of(registered->id);
        expect(bool(public_engine->configure_assets(retained)) && engrave::fs::exists(registered->retained_path),
               "Registered SoundFont did not survive source deletion and deselection");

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
    expect(engrave::base::io::file_system() == nullptr, "Engine teardown left the file system bound");

    if (argc == 5) {
        namespace fs = engrave::fs;
        const auto startup = fs::join(out, "startup.sf2");
        const auto bad = fs::join(out, "candidate.sf2");
        expect(bool(fs::copy_file(argv[4], startup, true)), "Cannot create managed startup input");
        options.cache_dir = out;
        options.soundfonts = loia::Vec<loia::String>::of(startup);
        auto managed = engrave::Engine::create(options);
        expect(bool(managed), "Cannot create managed engine");
        auto &owner = **managed;
        const auto previous = owner.soundfont_selection().front();
        expect(fs::remove(startup).value_or(false), "Cannot remove startup source");
        const auto cache = fs::parent_path(fs::parent_path(previous.retained_path));
        for (int i = 0; i < 35; ++i) {
            loia::String riff(loia::StrView("RIFF\x04\0\0\0sfbk", 12));
            riff += loia::format("{}", i);
            expect(bool(fs::write_file_string(bad, riff)), "Cannot create RIFF fixture");
            auto invalid = owner.set_soundfonts(loia::Vec<loia::String>::of(bad));
            expect(!invalid && invalid.error().message.contains("failed to load SoundFont"), "Invalid candidate consumed the file budget");
        }
        expect(fs::list_directory(cache)->size() == 1, "Unparseable candidates left private copies");
        expect(bool(owner.set_soundfonts(loia::Vec<loia::String>::of(argv[4]))), "Invalid candidates exhausted the cache");
        expect(fs::exists(previous.retained_path), "Startup copy was not retained");

        engrave::AssetConfig config;
        config.soundfonts.emplace();
        config.soundfonts->emplace_back(loia::String("default"));
        expect(bool(owner.configure_assets(config)) && owner.soundfont_selection().front().retained_path == previous.retained_path,
               "Default source was not retained");
        config.soundfonts->clear();
        config.add_fonts = loia::Vec<loia::String>::of(argv[2], input);
        expect(!owner.configure_assets(config) && owner.runtime_fonts().empty() &&
                   owner.soundfont_selection().front().retained_path == previous.retained_path,
               "Partial asset commit");
        config.add_fonts.pop_back();
        expect(bool(owner.configure_assets(config)) && owner.runtime_fonts().size() == 1 && owner.soundfont_selection().empty(),
               "Combined configure did not commit");
        const auto copy = fs::join(out, "alias.ttf");
        expect(bool(fs::copy_file(argv[2], copy, true)), "Cannot copy font");
        auto registered = owner.register_asset(engrave::AssetKind::FONT, copy);
        expect(registered && fs::remove(copy).value_or(false) && fs::exists(registered->retained_path) &&
                   owner.assets(engrave::AssetKind::FONT).size() == 1,
               "Font deduplication failed");

        const auto collision = fs::join(out, "startup.ttf");
        expect(bool(fs::copy_file(fs::join(options.resources, "fonts/FreeSerif.ttf"), collision, true)), "Cannot prepare collision");
        auto other = owner.register_asset(engrave::AssetKind::FONT, collision);
        expect(other && other->name == "startup#2" && fs::remove(collision).value_or(false), "Stem collision or source deletion failed");
        auto bank = owner.register_asset(engrave::AssetKind::SOUNDFONT, argv[4]);
        expect(bank && bank->is_default && owner.assets(engrave::AssetKind::SOUNDFONT).size() == 1, "SoundFont deduplication failed");
        config.add_fonts.clear();
        config.soundfonts->emplace_back(bank->id);
        expect(bool(owner.configure_assets(config)) && owner.soundfont_selection().front().retained_path == previous.retained_path,
               "Cannot select by id");

        // A >128 MiB SoundFont is still rejected for runtime replacements,
        // while managed startup accepts it via bounded-memory streaming.
        const auto large_sf = fs::join(out, "large_startup.sf2");
        {
            auto f = fs::File::open(large_sf, fs::OpenMode::CreateNew);
            expect(bool(f), "Cannot create large SoundFont fixture");
            constexpr loia::u64 large_bytes = 130ull * 1024ull * 1024ull;
            loia::Vec<loia::u8> chunk(1024u * 1024u);
            loia::mem_set(chunk.data(), 0, chunk.size());
            loia::mem_copy(chunk.data(), "RIFF", 4);
            loia::mem_copy(chunk.data() + 8, "sfbk", 4);
            expect(bool(f->write_all(chunk)), "Cannot write first chunk of large SoundFont");
            loia::mem_set(chunk.data(), 0, 12);
            for (loia::u64 off = chunk.size(); off < large_bytes; off += chunk.size()) {
                expect(bool(f->write_all(chunk)), "Cannot write large SoundFont body");
            }
            expect(bool(f->close()), "Cannot close large SoundFont fixture");
        }
        auto too_large = owner.set_soundfonts(loia::Vec<loia::String>::of(large_sf));
        expect(!too_large && too_large.error().code == engrave::ErrorCode::INVALID_INPUT,
               "Runtime replacement accepted >128 MiB SoundFont");
        { auto doomed_managed = loia::move(managed); }

        engrave::EngineOptions large_opts = options;
        large_opts.soundfonts = loia::Vec<loia::String>::of(large_sf);
        auto large_engine = engrave::Engine::create(large_opts);
        expect(bool(large_engine), "Managed startup rejected >128 MiB SoundFont");
        const auto large_staged = (*large_engine)->soundfont_selection();
        expect(large_staged.size() == 1u && fs::filename(large_staged[0].retained_path) == "large_startup.sf2" &&
                   fs::file_size(large_staged[0].retained_path).value_or(0) == 130ull * 1024ull * 1024ull,
               "Managed startup did not preserve large SoundFont");
        // Runtime replacement still works alongside an unbudgeted large startup SoundFont.
        expect(bool((*large_engine)->set_soundfonts(loia::Vec<loia::String>::of(argv[4]))),
               "Runtime replacement failed after large managed startup SoundFont");
        expect(fs::exists(large_staged[0].retained_path), "Large startup SoundFont was not retained");
        { auto doomed_large = loia::move(large_engine); }
        loia::ignore = fs::remove(large_sf);
    }

    const engrave::runtime::Json result_json(loia::move(result));
    expect(bool(engrave::fs::write_file_string(engrave::fs::join(out, "evidence.json"), engrave::runtime::dump_json(result_json, 2))),
           "Cannot write evidence");
    loia::println("{}", engrave::runtime::dump_json(result_json));
    return 0;
}
