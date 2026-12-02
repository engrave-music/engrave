#include <loia/expected.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "state.h"
#include <engrave/engine.h>
#include <engrave/fs.h>

namespace engrave {
Result<void> Engine::set_soundfonts(const loia::Vec<loia::String> &files) {
    impl_->state->check_thread();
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
        auto frozen = (*impl_->state->context)->assets().freeze_sound_font(*abs);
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
    impl_->state->soundfonts.swap(retained);
    return {};
}

} // namespace engrave
