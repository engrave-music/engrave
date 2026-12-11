module engrave.internal;

import loia;
import engrave.audio.internal;

namespace music {
EngineAudio &EngineContext::audio() const {
    if (!audio_) {
        audio_ = loia::make_box<EngineAudio>(articulation_profiles()).into_raw();
        // Re-adopt the Box so destruction follows its exact contract. The deleter is
        // instantiated here, in the audio library, so engrave_core links without
        // ~EngineAudio.
        audio_deleter_ = [](EngineAudio *value) { [[maybe_unused]] auto owned = loia::Box<EngineAudio>::from_raw(value); };
    }
    return *audio_;
}
} // namespace music
