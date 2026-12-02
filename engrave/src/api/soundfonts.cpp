#include <stdexcept>

#include <base/expected.h>
#include <base/string.h>
#include <base/vec.h>

#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "state.h"
#include <engrave/engine.h>
#include <engrave/fs.h>

namespace engrave {
Result<void> Engine::set_soundfonts(const base::Vec<base::String> &files) {
    impl_->state->check_thread();
    base::Vec<base::String> retained;
    retained.reserve(files.size());
    for (const auto &file : files) {
        if (!fs::is_regular_file(file)) {
            return base::Unexpected(Error{ErrorCode::NOT_FOUND, "no SoundFont file '" + file + "'"});
        }
        auto abs = fs::absolute(file);
        if (!abs) {
            return base::Unexpected(Error{ErrorCode::INVALID_INPUT, abs.error().message});
        }
        try {
            retained.push_back((*impl_->state->context)->assets().freeze_sound_font(*abs).path);
        } catch (const std::runtime_error &error) {
            return base::Unexpected(Error{ErrorCode::INVALID_INPUT, error.what()});
        }
    }
    if (!retained.empty()) {
        base::String error;
        if (!music::validate_engine_soundfonts(retained.as_span(), &error)) {
            return base::Unexpected(Error{ErrorCode::INVALID_INPUT, error});
        }
    }
    impl_->state->soundfonts.swap(retained);
    return {};
}

} // namespace engrave
