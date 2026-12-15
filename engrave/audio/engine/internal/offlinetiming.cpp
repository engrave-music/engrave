// SPDX-License-Identifier: GPL-3.0-only
module engrave.audio;

import loia;

namespace engrave::base::audio {

OfflineTimingReport::~OfflineTimingReport() {
    if (!OfflineTiming::enabled()) return;
    const auto &t = OfflineTiming::current();
    loia::eprintln("offline_audio_seconds synth={:.9f} mix={:.9f} encode={:.9f} encode_wait={:.9f}", t.synth, t.mix, t.encode,
                   t.encode_wait);
    loia::eprintln("offline_audio_seconds setup={:.9f} teardown={:.9f} create={:.9f} fonts={:.9f} flush={:.9f}", t.setup, t.teardown,
                   t.create, t.fonts, t.flush);
    loia::eprintln("offline_audio_seconds model={:.9f} tracks={:.9f} aux={:.9f}", t.model, t.tracks, t.aux);
    loia::eprintln("offline_audio_seconds synth_wall={:.9f} synth_total={:.9f} synth_max_track={:.9f}", t.synth, t.synth_total,
                   t.synth_max_track);
    loia::eprintln("offline_audio_synth threads={} tracks={}", t.synth_threads, t.synth_tracks);
}

} // namespace engrave::base::audio
