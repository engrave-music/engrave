module;
#include <loia/macros/try.h>

module engrave;

import loia;
import engrave.fs;
import engrave.api.internal.audio;
import engrave.api.internal;

namespace engrave {
namespace {
loia::Unexpected<Error> unknown_asset(const AssetRef &ref) {
    const auto *name = loia::get_if<loia::String>(&ref);
    const bool missing_default = name && *name == "default";
    return loia::Unexpected(Error{.code = missing_default ? ErrorCode::INVALID_ARGUMENT : ErrorCode::NOT_FOUND,
                                  .message = missing_default ? loia::String("no default SoundFont was configured at startup") :
                                             name ? loia::format("SoundFont '{}' is not in the configured SoundFont list", *name) :
                                                    loia::String("unknown SoundFont"),
                                  .reason = missing_default ? Reason::ASSET_NO_DEFAULT : Reason::ASSET_UNKNOWN});
}

Result<EngineSoundFont> stage(EngineState &state, loia::StrView file, loia::String &fingerprint) {
    if (!fs::is_regular_file(file)) return unknown_asset(loia::String(file));
    auto abs = fs::absolute(file);
    if (!abs) return fail(ErrorCode::INVALID_INPUT, abs.error().message);
    auto frozen = (*state.context)->assets().stage_sound_font(*abs, true);
    if (!frozen) return fail(ErrorCode::INVALID_INPUT, loia::move(frozen.error()));
    fingerprint = frozen->content_hash;
    return EngineSoundFont{loia::move(frozen->path), loia::move(*abs), frozen->id, frozen->content_id, true};
}
} // namespace

Result<AssetInfo> Engine::register_asset(AssetKind kind, loia::StrView file) {
    auto &state = DocAccess::engine_state(*this);
    state.check_thread();
    if (kind == AssetKind::FONT) {
        if (!fs::is_regular_file(file)) return fail(ErrorCode::NOT_FOUND, loia::format("no font file '{}'", file));
        auto abs = fs::absolute(file);
        if (!abs) return fail(ErrorCode::INVALID_INPUT, abs.error().message);
        auto added = (*state.context)->assets().add_font(*abs);
        if (!added) return fail(ErrorCode::INVALID_INPUT, loia::move(added.error()));
        ++state.font_generation;
        auto info = state.remember_asset(kind, added->id, *abs, added->path, added->content_hash, false, true).info;
        info.selected = true;
        return info;
    }
    auto &assets = (*state.context)->assets();
    auto discard = loia::make_defer([&] { assets.discard_sound_fonts(); });
    loia::String hash;
    LOIA_TRY_LET(auto font, stage(state, file, hash));
    for (auto &asset : state.registry) {
        if (asset.info.kind != kind || asset.content != font.content_id) continue;
        asset.pinned = true;
        auto info = asset.info;
        info.selected = loia::any_of(state.soundfonts().begin(), state.soundfonts().end(),
                                     [&](const auto &f) { return f.content_id == asset.content; });
        return info;
    }
    LOIA_TRY_LET(auto validated, runtime::validate_engine_soundfonts(loia::Vec<EngineSoundFont>::of(font), state.soundfont_metadata));
    assets.publish_sound_fonts();
    discard.dismiss();
    validated.remember(state.soundfont_metadata);
    return state.remember_asset(kind, font.content_id, font.source, font.path, hash, false, true, font).info;
}

loia::Vec<AssetInfo> Engine::assets(loia::Optional<AssetKind> kind) const {
    auto &state = DocAccess::engine_state(*this);
    state.check_thread();
    const auto fonts = (*state.context)->assets().fonts();
    loia::Vec<AssetInfo> result;
    for (const auto &asset : state.registry) {
        if (kind && *kind != asset.info.kind) continue;
        auto info = asset.info;
        info.selected = info.kind == AssetKind::FONT ?
                            loia::any_of(fonts.begin(), fonts.end(), [&](const auto &f) { return f.path == info.retained_path; }) :
                            loia::any_of(state.soundfonts().begin(), state.soundfonts().end(),
                                         [&](const auto &f) { return f.content_id == asset.content; });
        result.push_back(loia::move(info));
    }
    return result;
}

Result<void> Engine::configure_assets(const AssetConfig &config) {
    auto &state = DocAccess::engine_state(*this);
    state.check_thread();
    state.drain_soundfonts();
    auto &assets = (*state.context)->assets();
    auto discard = loia::make_defer([&] { assets.discard_sound_fonts(); });
    loia::Vec<EngineSoundFont> staged;
    loia::Vec<loia::Pair<EngineSoundFont, loia::String>> fresh;
    runtime::ValidatedSoundFontSet next;
    if (config.soundfonts) {
        for (const auto &ref : *config.soundfonts) {
            const auto *name = loia::get_if<loia::String>(&ref);
            if (name && *name == "default") {
                if (state.startup_soundfonts.empty()) return unknown_asset(ref);
                staged.append_range(state.startup_soundfonts.as_span());
            } else if (const auto *asset = state.find_asset(ref);
                       asset && (!name || !fs::is_regular_file(*name) || asset->info.retained_path == *name)) {
                staged.push_back(asset->soundfont);
            } else if (name) {
                loia::String hash;
                LOIA_TRY_LET(auto font, stage(state, *name, hash));
                fresh.emplace_back(font, loia::move(hash));
                staged.push_back(loia::move(font));
            } else
                return unknown_asset(ref);
        }
        if (!staged.empty()) {
            LOIA_TRY_ASSIGN(next, runtime::validate_engine_soundfonts(loia::move(staged), state.soundfont_metadata));
        }
    }
    loia::Vec<loia::String> sources;
    for (const auto &file : config.add_fonts) {
        if (!fs::is_regular_file(file)) return fail(ErrorCode::NOT_FOUND, loia::format("no font file '{}'", file));
        auto abs = fs::absolute(file);
        if (!abs) return fail(ErrorCode::INVALID_INPUT, abs.error().message);
        sources.push_back(loia::move(*abs));
    }
    auto fonts = assets.add_fonts(sources.as_span());
    if (!fonts) {
        // A caller may have removed a private file behind the engine's back.
        // In that case keep the validated replacement available for recovery.
        if (!config.soundfonts || loia::all_of(state.soundfonts().begin(), state.soundfonts().end(),
                                               [](const auto &font) { return fs::is_regular_file(font.path); }))
            return fail(ErrorCode::INVALID_INPUT, loia::move(fonts.error()));
    } else {
        for (loia::usize i = 0; i < fonts->size(); ++i) {
            const auto &font = (*fonts)[i];
            state.remember_asset(AssetKind::FONT, font.id, sources[i], font.path, font.content_hash, false, true);
        }
        if (!fonts->empty()) ++state.font_generation;
    }
    if (!config.soundfonts) return {};
    assets.publish_sound_fonts();
    discard.dismiss();
    next.remember(state.soundfont_metadata);
    state.validated_soundfonts = loia::move(next);
    for (const auto &[font, hash] : fresh)
        state.remember_asset(AssetKind::SOUNDFONT, font.content_id, font.source, font.path, hash, false, false, font);
    const auto &selected = state.soundfonts();
    loia::ignore = state.registry.erase_if([&](const auto &item) {
        return !item.pinned && !loia::any_of(selected.begin(), selected.end(), [&](const auto &f) { return f.content_id == item.content; });
    });
    assets.select_sound_fonts([&](loia::u64 id) {
        const auto matches = [&](const auto &f) { return f.id == id; };
        return loia::any_of(selected.begin(), selected.end(), matches) ||
               loia::any_of(state.startup_soundfonts.begin(), state.startup_soundfonts.end(), matches) ||
               loia::any_of(state.registry.begin(), state.registry.end(), [&](const auto &item) { return item.soundfont.id == id; });
    });
    state.drain_soundfonts();
    if (!fonts)
        return fail(
            ErrorCode::ENGINE_FAILURE,
            loia::format(
                "Cannot add font: {}. SoundFont rollback failed because a retained file is missing. Replacement SoundFonts retained.",
                fonts.error()));
    return {};
}

Result<void> Engine::set_soundfonts(const loia::Vec<loia::String> &files) {
    AssetConfig config;
    config.soundfonts.emplace();
    for (const auto &file : files) config.soundfonts->emplace_back(file);
    return configure_assets(config);
}

void Engine::drain_soundfonts() { DocAccess::engine_state(*this).drain_soundfonts(); }
} // namespace engrave
