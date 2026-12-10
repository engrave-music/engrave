/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <loia/box.h>
#include <loia/expected.h>
#include <loia/optional.h>

#include "../synthesizers/fluidsynth/fluidtrack.h"
#include "audio/common/audiotypes.h"
#include "audio/engine/audioresources.h"
#include "mpe/events.h"

namespace muse::audio::engine {
struct FluidTrackSource {
    // Resources outlive this concrete per-track owner.
    FluidTrackSource(AudioResources &resources, const OfflineRenderSettings &config, const OutputSpec &spec, MidiEventSink sink,
                     const mpe::TrackEvents &events);

    void seek(const TimePosition &position, const bool flush_sound = true);
    void flush();

    loia::Expected<void, StoreLimit> apply_input_params(const AudioInputParams &required_params);

    inline bool initialized() const { return synth_.has_value(); }

    inline void set_output_spec(const OutputSpec &spec) {
        if (synth_) {
            if ((*synth_)->output_spec() != spec) on_output_spec_changed(spec);
        } else {
            default_spec_ = spec;
        }
    }

    inline loia::Expected<void, StoreLimit> process(float *buffer, samples_t frames) { return do_self_process(buffer, frames); }

    inline void set_mode(ProcessMode mode) {
        if (!synth_ || (*synth_)->mode() == mode) return;
        on_mode_changed(mode);
    }

private:

    void on_mode_changed(const ProcessMode mode);
    void on_output_spec_changed(const OutputSpec &spec);

    loia::Expected<void, StoreLimit> do_self_process(float *buffer, samples_t samples_per_channel);

    AudioResources &resources_;
    OfflineRenderSettings config_;
    OutputSpec default_spec_;
    MidiEventSink sink_;
    // Borrowed only until initial setup. The export flat store outlives that call.
    const mpe::TrackEvents *initial_data_;
    loia::Optional<loia::Box<synth::FluidTrack>> synth_;
};

} // namespace muse::audio::engine
