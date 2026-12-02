#include <base/box.h>

#include "engine_context.h"
#include "engrave/src/audio/engine_audio.h"

namespace music {
EngineAudio &EngineContext::audio() const {
    if (!audio_) {
        auto audio = base::make_box<EngineAudio>(articulation_profiles());
        audio_ = base::move(audio).into_raw();
        audio_deleter_ = [](EngineAudio *value) {
            base::destroy_at(value);
            base::free_bytes(value, sizeof(EngineAudio), alignof(EngineAudio));
        };
    }
    return *audio_;
}
} // namespace music
