module engrave;

import loia;
import muse.draw;
import engrave.fs;
import engrave.audio.internal;
import engrave.internal;

namespace engrave {
Result<void> Engine::set_soundfonts(const loia::Vec<loia::String> &files) {
    DocAccess::engine_state(*this).check_thread();
    loia::Vec<EngineSoundFont> retained;
    retained.reserve(files.size());
    for (const auto &file : files) {
        if (!fs::is_regular_file(file)) {
            return loia::Unexpected(Error{ErrorCode::NOT_FOUND, "no SoundFont file '" + file + "'"});
        }
        auto abs = fs::absolute(file);
        if (!abs) {
            return loia::Unexpected(Error{ErrorCode::INVALID_INPUT, abs.error().message});
        }
        auto frozen = (*DocAccess::engine_state(*this).context)->assets().freeze_sound_font(*abs);
        if (!frozen) {
            return loia::Unexpected(Error{ErrorCode::INVALID_INPUT, loia::move(frozen.error())});
        }
        retained.push_back({loia::move(frozen->path), loia::move(*abs)});
    }
    if (!retained.empty()) {
        loia::String error;
        loia::Vec<loia::String> paths;
        paths.reserve(retained.size());
        for (const auto &font : retained) paths.push_back(font.path);
        if (!music::validate_engine_soundfonts(paths.as_span(), &error)) {
            return loia::Unexpected(Error{ErrorCode::INVALID_INPUT, error});
        }
    }
    DocAccess::engine_state(*this).soundfonts.swap(retained);
    return {};
}

} // namespace engrave
