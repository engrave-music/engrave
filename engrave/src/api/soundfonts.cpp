#include <stdexcept>
#include <string>
#include <vector>

#include "engrave/src/audio/engine_audio.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "state.h"
#include <engrave/engine.h>
#include <engrave/fs.h>

namespace engrave {
Result<void> Engine::set_soundfonts(const std::vector<std::string> &files) {
    impl_->state->check_thread();
    std::vector<std::string> retained;
    retained.reserve(files.size());
    for (const auto &file : files) {
        if (!fs::is_regular_file(file)) {
            return std::unexpected(Error{ErrorCode::NOT_FOUND, "no SoundFont file '" + file + "'"});
        }
        auto abs = fs::absolute(file);
        if (!abs) {
            return std::unexpected(Error{ErrorCode::INVALID_INPUT, abs.error().message});
        }
        try {
            retained.push_back(impl_->state->context->assets().freeze_sound_font(*abs).path);
        } catch (const std::runtime_error &error) {
            return std::unexpected(Error{ErrorCode::INVALID_INPUT, error.what()});
        }
    }
    if (!retained.empty()) {
        std::string error;
        if (!music::validate_engine_soundfonts(retained, &error)) {
            return std::unexpected(Error{ErrorCode::INVALID_INPUT, error});
        }
    }
    impl_->state->soundfonts.swap(retained);
    return {};
}

} // namespace engrave
