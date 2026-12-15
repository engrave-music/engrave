// SPDX-License-Identifier: GPL-3.0-only
//
// Link and lifecycle probe for the offline audio services and render session.
// Musical output, encoder finalization and parity are checked by the public
// output tests and engine_audio_probe.

import loia;
import engrave.audio;

int main() {
    engrave::base::audio::engine::AudioResources resources;
    engrave::base::audio::engine::AudioServices setup;

    engrave::base::audio::OutputSpec spec;
    spec.sample_rate = 44100;
    spec.samples_per_channel = 4096;
    spec.audio_channel_count = 2;

    engrave::base::audio::AudioEngineConfig config;
    config.use_sound_font_low_pass_filter = true;
    auto configuration = &setup.configuration();
    configuration->set_config(config);

    engrave::base::audio::engine::OfflineRenderSession session(spec, resources, configuration->render_settings(), {});

    loia::println("audio engine linked");
    return 0;
}
