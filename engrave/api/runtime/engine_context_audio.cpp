module engrave.api.internal;

import loia;
import engrave.draw;
import engrave.api.internal.audio;

namespace engrave::runtime {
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
} // namespace engrave::runtime

namespace engrave {
void EngineState::drain_soundfonts() {
    check_thread();
    if (audio_job_active.load(loia::MemoryOrder::Acquire)) return;
    auto *audio = (*context)->existing_audio();
    // Deselecting the last bank releases the live synthesizer resources.
    // The registry keeps startup bytes and parsed metadata for later reuse.
    if (audio && soundfonts().empty()) {
        for (const auto &asset : registry) {
            if (asset.info.kind == AssetKind::SOUNDFONT) loia::ignore = runtime::evict_engine_soundfont(*audio, asset.info.retained_path);
        }
    }
    (*context)->assets().drain_sound_fonts([&](loia::u64 id, loia::StrView path) {
        if (audio && !engrave::runtime::evict_engine_soundfont(*audio, path)) return false;
        soundfont_metadata.erase(id);
        return true;
    });
}
} // namespace engrave
