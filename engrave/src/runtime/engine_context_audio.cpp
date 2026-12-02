#include <loia/box.h>

#include "engine_context.h"
#include "engrave/src/audio/engine_audio.h"

namespace music {
EngineAudio &EngineContext::audio() const {
    if (!audio_) {
        auto audio = loia::make_box<EngineAudio>(articulation_profiles());
        audio_ = loia::move(audio).into_raw();
        audio_deleter_ = [](EngineAudio *value) {
            loia::destroy_at(value);
            loia::free_bytes(value, sizeof(EngineAudio), alignof(EngineAudio));
        };
    }
    return *audio_;
}
} // namespace music
