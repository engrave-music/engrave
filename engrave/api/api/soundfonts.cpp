module;

#include <loia/macros/try.h>

module engrave;

import loia;
import engrave.draw;
import engrave.fs;
import engrave.api.internal.audio;
import engrave.api.internal;

namespace engrave {
namespace {
Result<void> configure_soundfonts(Engine &engine, const loia::Vec<loia::String> &files, loia::Optional<loia::StrView> font) {
    auto &state = DocAccess::engine_state(engine);
    state.drain_soundfonts();
    auto &assets = (*state.context)->assets();
    auto discard = loia::make_defer([&] { assets.discard_sound_fonts(); });
    loia::Vec<EngineSoundFont> staged;
    staged.reserve(files.size());
    for (const auto &file : files) {
        if (!fs::is_regular_file(file)) return fail(ErrorCode::NOT_FOUND, "no SoundFont file '" + file + "'");
        auto abs = fs::absolute(file);
        if (!abs) return fail(ErrorCode::INVALID_INPUT, abs.error().message);
        if (state.retain_startup_soundfonts) {
            const auto &startup = state.startup_soundfonts;
            const auto it = loia::find_if(startup.begin(), startup.end(), [&](const auto &item) { return item.path == *abs; });
            if (it != startup.end()) {
                staged.push_back(*it);
                continue;
            }
        }
        auto frozen = assets.stage_sound_font(*abs, state.manage_soundfonts);
        if (!frozen) return fail(ErrorCode::INVALID_INPUT, loia::move(frozen.error()));
        staged.push_back({loia::move(frozen->path), loia::move(*abs), frozen->id, frozen->content_id, state.manage_soundfonts});
    }

    engrave::runtime::ValidatedSoundFontSet next;
    if (!staged.empty()) {
        LOIA_TRY_ASSIGN(next, engrave::runtime::validate_engine_soundfonts(loia::move(staged), state.soundfont_metadata));
    }
    assets.publish_sound_fonts();
    discard.dismiss();
    next.remember(state.soundfont_metadata);
    auto previous = loia::move(state.validated_soundfonts);
    state.validated_soundfonts = loia::move(next);

    // Delay retirement until the text-font transaction has chosen a winner.
    const auto finish = loia::make_defer([&] {
        if (state.validated_soundfonts && !state.retain_startup_soundfonts) state.startup_soundfonts.clear();
        if (state.manage_soundfonts) {
            const auto &selected = state.soundfonts();
            assets.select_sound_fonts([&](loia::u64 id) {
                const auto matches = [id](const auto &item) { return item.id == id; };
                return loia::any_of(selected.begin(), selected.end(), matches) ||
                       loia::any_of(state.startup_soundfonts.begin(), state.startup_soundfonts.end(), matches);
            });
            state.drain_soundfonts();
        }
    });
    if (!font) return {};
    auto added = engine.add_font(*font);
    if (added) return {};
    for (const auto &item : previous ? previous->assets : state.startup_soundfonts) {
        if (!fs::is_regular_file(item.path) || !fs::File::open(item.path, fs::OpenMode::Read)) {
            return fail(ErrorCode::ENGINE_FAILURE,
                        loia::format("Cannot add font: {}; SoundFont rollback failed: cannot reopen '{}'; replacement SoundFonts retained",
                                     added.error().message, item.path));
        }
    }
    state.validated_soundfonts = loia::move(previous);
    return added;
}
} // namespace

Result<void> Engine::set_soundfonts(const loia::Vec<loia::String> &files) { return configure_soundfonts(*this, files, loia::nullopt); }

Result<void> Engine::set_soundfonts_and_add_font(const loia::Vec<loia::String> &files, loia::StrView font) {
    return configure_soundfonts(*this, files, font);
}

void Engine::drain_soundfonts() { DocAccess::engine_state(*this).drain_soundfonts(); }

} // namespace engrave
