module engrave;

import loia;
import muse.draw;
import engrave.fs;
import engrave.audio.internal;
import engrave.internal;

namespace engrave {
Result<void> Engine::set_soundfonts(const loia::Vec<loia::String> &files) {
    DocAccess::engine_state_from_impl(impl_.get()).check_thread();
    loia::Vec<loia::String> retained;
    retained.reserve(files.size());
    for (const auto &file : files) {
        if (!fs::is_regular_file(file)) {
            return loia::Unexpected(Error{ErrorCode::NOT_FOUND, "no SoundFont file '" + file + "'"});
        }
        auto abs = fs::absolute(file);
        if (!abs) {
            return loia::Unexpected(Error{ErrorCode::INVALID_INPUT, abs.error().message});
        }
        auto frozen = (*DocAccess::engine_state_from_impl(impl_.get()).context)->assets().freeze_sound_font(*abs);
        if (!frozen) {
            return loia::Unexpected(Error{ErrorCode::INVALID_INPUT, loia::move(frozen.error())});
        }
        retained.push_back(loia::move(frozen->path));
    }
    if (!retained.empty()) {
        loia::String error;
        if (!music::validate_engine_soundfonts(retained.as_span(), &error)) {
            return loia::Unexpected(Error{ErrorCode::INVALID_INPUT, error});
        }
    }
    DocAccess::engine_state_from_impl(impl_.get()).soundfonts.swap(retained);
    return {};
}

} // namespace engrave
