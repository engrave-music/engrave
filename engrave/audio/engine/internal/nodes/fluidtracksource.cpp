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

module;

#include <loia/macros/try.h>

#include "engrave/base/macros/global.h"

module engrave.audio;

import loia;
import engrave.base;
import engrave.mpe;

using namespace engrave::base;
using namespace engrave::base::audio;
using namespace engrave::base::audio::engine;
using namespace engrave::base::audio::synth;
using namespace engrave::base::mpe;

FluidTrackSource::FluidTrackSource(AudioResources &resources, const OfflineRenderSettings &config, const OutputSpec &spec,
                                   MidiEventSink sink, const mpe::TrackEvents &events)
    : resources_(resources), config_(config), default_spec_(spec), sink_(loia::move(sink)), initial_data_(&events) {}

void FluidTrackSource::on_mode_changed(const ProcessMode mode) {

    if (!synth_) {
        return;
    }

    (*synth_)->set_mode(mode);
    (*synth_)->flush_sound();
}

void FluidTrackSource::on_output_spec_changed(const OutputSpec &spec) {
    if (!synth_) {
        return;
    }

    (*synth_)->set_output_spec(spec);
}

loia::Expected<void, StoreLimit> FluidTrackSource::do_self_process(float *buffer, samples_t samples_per_channel) {
    if (!synth_) {
        return {};
    }

    auto processed = (*synth_)->process(buffer, samples_per_channel);
    if (!processed) {
        return loia::Unexpected(processed.error());
    }
    return {};
}

void FluidTrackSource::seek(const TimePosition &position, const bool flush_sound) {

    IF_ASSERT_FAILED(synth_) { return; }

    if ((*synth_)->playback_position() == position) {
        return;
    }

    (*synth_)->set_playback_position(position);

    if (flush_sound) {
        (*synth_)->flush_sound();
    }
}

void FluidTrackSource::flush() {

    IF_ASSERT_FAILED(synth_) { return; }

    (*synth_)->flush_sound();
}

loia::Expected<void, StoreLimit> FluidTrackSource::apply_input_params(const AudioInputParams &required_params) {
    // Consume the borrow before any assertion, resolver or synth call can fail.
    const auto *data = loia::exchange(initial_data_, nullptr);
    IF_ASSERT_FAILED(default_spec_.is_valid()) { return {}; }

    if (synth_ && (*synth_)->params().is_valid() && (*synth_)->params() == required_params) {
        return {};
    }

    // Offline tracks load once. Their MPE input may already have been released.
    if (!data) {
        LOGE() << "Cannot reload an offline track";
        return {};
    }

    auto selected = required_params;
    auto found = resources_.resources.find(selected.resource_meta.id);
    OutputSpec spec = default_spec_;
    if (!selected.is_valid() || selected.type() != AudioSourceType::FLUID || found == resources_.resources.end()) {
        selected = config_.default_input;
        found = resources_.resources.find(selected.resource_meta.id);
        spec = default_spec_;
        if (!selected.is_valid() || found == resources_.resources.end()) {
            LOGE() << "Default synth not found!";
            return {};
        }
    }
    auto track = loia::make_box<synth::FluidTrack>(selected, config_, sink_, resources_);
    track->init(spec);
    if (!track->add_sound_fonts(loia::Span<const loia::String>(&found->second.path, 1))) {
        LOGE() << "Failed to load SoundFont: " << found->second.path;
        return {};
    }
    track->set_preset(found->second.preset);

    // Publish only a fully initialized synth. A failed setup leaves the track uninitialized.
    track->set_output_spec(default_spec_);
    LOIA_TRY_VOID(track->setup(*data));
    track->set_mode(ProcessMode::IDLE);
    // Preserve the initial adapter transition to IDLE, including its pending flush.
    track->flush_sound();
    synth_ = loia::move(track);
    return {};
}
