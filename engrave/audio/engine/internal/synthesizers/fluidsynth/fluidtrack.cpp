/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

#include <fluidsynth.h>
#include <loia/macros/try.h>

#include "engrave/base/macros/global.h"

module engrave.audio;

import :internal_synth;
import loia;
import engrave.base;
import engrave.mpe;

using namespace engrave::base;
using namespace engrave::base::midi;
using namespace engrave::base::audio;
using namespace engrave::base::audio::synth;
using namespace engrave::base::mpe;

#ifdef ENGRAVE_PLAYBACK_HARNESS
// Process-wide: a prepared render creates its tracks on the owner thread and may tear them down on another.
static loia::Atomic<int> live_tracks{0};

int FluidTrack::live_instances() { return live_tracks; }
#endif

static constexpr bool fluid_debug = false;

static constexpr double fluid_global_volume_gain = 4.8;
static constexpr int default_midi_volume = 100;
static constexpr msecs_t min_note_length = msecs_t::make(10);

/// @note
///  Fluid does not support MONO, so they start counting audio channels from 1, which means "1 pair of audio channels"
/// @see https://www.fluidsynth.org/api/settings_synth.html
static constexpr unsigned int fluid_audio_channels_pair = 1;
static constexpr unsigned int fluid_audio_channels_count = ::fluid_audio_channels_pair * 2;

static constexpr bool staff_to_midiout_channel = true;

struct engrave::base::audio::synth::Fluid {
    fluid_settings_t *settings = nullptr;
    fluid_synth_t *synth = nullptr;

    ~Fluid() {
        delete_fluid_synth(synth);
        delete_fluid_settings(settings);
    }
};

FluidTrack::FluidTrack(const AudioSourceParams &params, const engine::OfflineRenderSettings &config, engine::MidiEventSink midi_event_sink,
                       engine::AudioResources &resources)
    : params_(params), config_(config), resources_(resources), fluid_(loia::make_box<Fluid>()), midi_event_sink_(midi_event_sink) {
#ifdef ENGRAVE_PLAYBACK_HARNESS
    ++live_tracks;
#endif
}

bool FluidTrack::is_valid() const { return fluid_->synth != nullptr; }

void engrave::base::audio::synth::initialize_fluid_globals() {
    static loia::OnceFlag once;
    loia::call_once(once, [] {
        // The pinned default sink writes to stdout, which corrupts a JSON CLI's output.
        auto fluid_log_out = [](int level, const char *message, void *) {
#undef LOG_TAG
#define LOG_TAG "FluidSynth"
            switch (level) {
                case FLUID_PANIC:
                case FLUID_ERR: {
                    LOGE() << message;
                } break;
                case FLUID_WARN: {
                    LOGW() << message;
                } break;
                case FLUID_INFO: {
                    LOGI() << message;
                } break;
                case FLUID_DBG: {
                    if (::fluid_debug) {
                        LOGD() << message;
                    }
                } break;
            }

#undef LOG_TAG
#define LOG_TAG CLASSFUNC
        };

        for (const int level : loia::Array{FLUID_PANIC, FLUID_ERR, FLUID_WARN, FLUID_INFO, FLUID_DBG})
            fluid_set_log_function(level, fluid_log_out, nullptr);

        // new_fluid_synth() is the only entry to fluid_synth_init(), which fills the
        // conversion and dither tables on first use.
        fluid_settings_t *settings = new_fluid_settings();
        fluid_settings_setint(settings, "synth.lock-memory", 0);
        fluid_settings_setint(settings, "synth.threadsafe-api", 0);
        delete_fluid_synth(new_fluid_synth(settings));
        delete_fluid_settings(settings);
    });
}

void FluidTrack::init(const OutputSpec &spec) {
    initialize_fluid_globals();
    output_spec_ = spec;

    fluid_->settings = new_fluid_settings();
    fluid_settings_setnum(fluid_->settings, "synth.gain", ::fluid_global_volume_gain);
    fluid_settings_setint(fluid_->settings, "synth.audio-channels", ::fluid_audio_channels_pair); // 1 pair of audio channels
    fluid_settings_setint(fluid_->settings, "synth.lock-memory", 0);
    fluid_settings_setint(fluid_->settings, "synth.threadsafe-api", 0);
    fluid_settings_setint(fluid_->settings, "synth.midi-channels", k_fluid_channel_count);
    fluid_settings_setint(fluid_->settings, "synth.dynamic-sample-loading", 1);
    fluid_settings_setint(fluid_->settings, "synth.polyphony", 512);

    if (spec.sample_rate > 0) {
        fluid_settings_setnum(fluid_->settings, "synth.sample-rate", static_cast<double>(spec.sample_rate));
    }

    fluid_settings_setint(fluid_->settings, "synth.min-note-length", ::min_note_length);

    fluid_settings_setint(fluid_->settings, "synth.chorus.active", 0);
    fluid_settings_setint(fluid_->settings, "synth.reverb.active", 0);
    fluid_settings_setint(fluid_->settings, "synth.iir-lowpass-filter.active", config_.low_pass_filter ? 1 : 0);

    fluid_settings_setstr(fluid_->settings, "audio.sample-format", "float");

    create_fluid_instance();

    LOGD() << "synth inited\n";
}

void FluidTrack::create_fluid_instance() {
    OfflineTimer timer(OfflineTiming::current().create);
    fluid_->synth = new_fluid_synth(fluid_->settings);

    install_cached_sfloader(fluid_->synth, fluid_->settings, resources_.cache->get());
}

void FluidTrack::do_flush_sound() {
    IF_ASSERT_FAILED(fluid_->synth) { return; }

    fluid_synth_all_notes_off(fluid_->synth, -1);

    const int channel_count = static_cast<int>(sequencer_.channels().channel_count());
    for (int i = 0; i < channel_count; ++i) {
        set_controller_value(i, midi::sustain_pedal_controller, 0);
        set_controller_value(i, midi::sostenuto_pedal_controller, 0);
        set_pitch_bend(i, 8192);
    }

    if (midi_event_sink_) {
        // Send all notes off to connected midi ports.
        // Room for improvement:
        // - We could record which groups/channels we sent something or which channels were scheduled in the sequencer.
        // - We could send all events at once.
        int lower_bound = 0;
        int upper_bound = 0;
        if (::staff_to_midiout_channel) {
            int channel = sequencer_.last_staff();
            if (channel < 0) {
                return;
            }
            channel = channel % k_fluid_channel_count;
            lower_bound = channel;
            upper_bound = channel + 1;
        } else {
            upper_bound = min(channel_count, static_cast<int>(k_fluid_channel_count));
        }
        for (int i = lower_bound; i < upper_bound; i++) {
            engrave::base::midi::Event e(engrave::base::midi::Event::Opcode::CONTROL_CHANGE,
                                         engrave::base::midi::Event::MessageType::CHANNEL_VOICE20);
            e.set_channel(i);
            e.set_index(123); // CC#123 = All notes off
            (*midi_event_sink_)(e);
        }
        for (int i = lower_bound; i < upper_bound; i++) {
            engrave::base::midi::Event e(engrave::base::midi::Event::Opcode::CONTROL_CHANGE,
                                         engrave::base::midi::Event::MessageType::CHANNEL_VOICE20);
            e.set_channel(i);
            e.set_index(midi::sustain_pedal_controller);
            e.set_data(0);
            (*midi_event_sink_)(e);
        }
        for (int i = lower_bound; i < upper_bound; i++) {
            engrave::base::midi::Event e(engrave::base::midi::Event::Opcode::PITCH_BEND,
                                         engrave::base::midi::Event::MessageType::CHANNEL_VOICE20);
            e.set_channel(i);
            e.set_data(0x80000000);
            (*midi_event_sink_)(e);
        }
    }
}

bool FluidTrack::handle_event(const midi::Event &event) {
    int ret = FLUID_OK;
    switch (event.opcode()) {
        case Event::Opcode::NOTE_ON: {
            // fluid_synth_noteon expects 0...127
            ret = fluid_synth_noteon(fluid_->synth, event.channel(), event.note(), event.velocity7());
            tuning_.add(event.note(), event.pitch_tuning_cents());
        } break;
        case Event::Opcode::NOTE_OFF: {
            ret = fluid_synth_noteoff(fluid_->synth, event.channel(), event.note());
            tuning_.add(event.note(), event.pitch_tuning_cents());
        } break;
        case Event::Opcode::CONTROL_CHANGE: {
            ret = fluid_synth_cc(fluid_->synth, event.channel(), event.index(), event.data7());
        } break;
        case Event::Opcode::PROGRAM_CHANGE: {
            // Selecting a preset loads samples through the owner-thread SoundFont cache
            // and rewrites shared preset counts, so only setup may change programs.
            IF_ASSERT_FAILED(mode_ != ProcessMode::PLAYING_OFFLINE) {
                ret = FLUID_FAILED;
                break;
            }
            fluid_synth_program_change(fluid_->synth, event.channel(), event.program());
        } break;
        case Event::Opcode::PITCH_BEND: {
            ret = set_pitch_bend(event.channel(), event.pitch_bend14());
        } break;
        default: {
            LOGD() << "not supported event type: " << event.opcode_string();
            ret = FLUID_FAILED;
        }
    }

    if (midi_event_sink_) {
        if (::staff_to_midiout_channel && event.is_channel_voice()) {
            int staff = sequencer_.last_staff();
            if (staff >= 0) {
                int channel = staff % k_fluid_channel_count;
                midi::Event me(event);
                me.set_channel(channel);
                (*midi_event_sink_)(me);
            }
        } else {
            (*midi_event_sink_)(event);
        }
    }

    return ret == FLUID_OK;
}

void FluidTrack::set_mode(const ProcessMode mode) {
    if (mode_ == mode) {
        return;
    }

    mode_ = mode;

    sequencer_.set_active(is_mode_playing(mode));
    update_expression_levels();
}

void FluidTrack::set_output_spec(const OutputSpec &spec) {
    if (output_spec_ == spec) {
        return;
    }

    output_spec_ = spec;

    if (fluid_->settings) {
        fluid_settings_setnum(fluid_->settings, "synth.sample-rate", static_cast<double>(spec.sample_rate));
    }

    if (fluid_->synth) {
        delete_fluid_synth(fluid_->synth);
    }

    create_fluid_instance();
    loia::Vec<loia::String> paths;
    paths.reserve(sfont_paths_.size());
    for (const loia::String &path : sfont_paths_) {
        paths.push_back(path);
    }
    add_sound_fonts(paths);

    if (setup_data_.is_valid()) {
        setup_sound(setup_data_);
    }
}

bool FluidTrack::add_sound_fonts(const loia::Span<const loia::String> sfonts) {
    OfflineTimer timer(OfflineTiming::current().fonts);
    IF_ASSERT_FAILED(fluid_->synth) { return false; }

    bool ok = true;
    for (const loia::String &sfont : sfonts) {
        if (fluid_synth_sfload(fluid_->synth, sfont.c_str(), 0) == FLUID_FAILED) {
            LOGE() << "failed load soundfont: " << sfont;
            ok = false;
            continue;
        }

        LOGI() << "success load soundfont: " << sfont;
        sfont_paths_.insert(sfont);
    }

    return ok;
}

void FluidTrack::set_preset(const loia::Optional<midi::Program> &preset) { preset_ = preset; }

loia::String FluidTrack::name() const { return "Fluid"; }

AudioSourceType FluidTrack::type() const { return AudioSourceType::FLUID; }

void FluidTrack::setup_sound(const PlaybackSetupData &setup_data) {
    IF_ASSERT_FAILED(fluid_->synth) { return; }

#ifdef ENGRAVE_PLAYBACK_HARNESS
#define FLUID_SETUP(function, ...) test::PlaybackCapture::setup_call(&sequencer_, #function, function, fluid_->synth, __VA_ARGS__)
#else
#define FLUID_SETUP(function, ...) function(fluid_->synth, __VA_ARGS__)
#endif
    FLUID_SETUP(fluid_synth_activate_key_tuning, 0, 0, "standard", nullptr, true);

    preset_substitutions_.clear();

    auto setup_channel = [this](const midi::channel_t channel_idx, const midi::Program &program) {
        if (OfflineCancellation::requested()) return;
        FLUID_SETUP(fluid_synth_set_interp_method, channel_idx, FLUID_INTERP_DEFAULT);
        FLUID_SETUP(fluid_synth_pitch_wheel_sens, channel_idx, 24);
        FLUID_SETUP(fluid_synth_bank_select, channel_idx, program.bank);
        FLUID_SETUP(fluid_synth_program_change, channel_idx, program.program);
        fluid_preset_t *preset = fluid_synth_get_channel_preset(fluid_->synth, channel_idx);
        loia::Optional<midi::Program> actual;
        if (preset) {
            actual = midi::Program(fluid_preset_get_banknum(preset), fluid_preset_get_num(preset));
        }
        if (!actual || *actual != program) {
            const PresetSubstitution sub{program, actual};
            if (loia::find(preset_substitutions_.begin(), preset_substitutions_.end(), sub) == preset_substitutions_.end()) {
                preset_substitutions_.push_back(sub);
            }
        }
        FLUID_SETUP(fluid_synth_cc, channel_idx, 7, ::default_midi_volume);
        FLUID_SETUP(fluid_synth_cc, channel_idx, engrave::base::midi::expression_controller, sequencer_.natural_expression_level());
        FLUID_SETUP(fluid_synth_cc, channel_idx, 74, 0);
        FLUID_SETUP(fluid_synth_set_portamento_mode, channel_idx, FLUID_CHANNEL_PORTAMENTO_MODE_EACH_NOTE);
        FLUID_SETUP(fluid_synth_set_legato_mode, channel_idx, FLUID_CHANNEL_LEGATO_MODE_RETRIGGER);
        FLUID_SETUP(fluid_synth_activate_tuning, channel_idx, 0, 0, 0);
    };

#undef FLUID_SETUP

    sequencer_.set_on_channel_added(setup_channel);

    sequencer_.init(setup_data, preset_ ? loia::Optional<midi::Program>(*preset_) : loia::nullopt, setup_data.supports_single_note_dynamics,
                    k_fluid_channel_count);

    for (const auto &voice : sequencer_.channels().data()) {
        for (const auto &pair : voice.second) {
            const ChannelMap::ChannelMapping &channel_mapping = pair.second;
            setup_channel(channel_mapping.first, channel_mapping.second);
        }
    }
}

loia::Expected<void, engine::StoreLimit> FluidTrack::setup_events(const mpe::TrackEvents &events) { return sequencer_.load(events); }

void FluidTrack::flush_sound() {
    sequencer_.flush_offstream();
    flush_sound_requested_ = true;
}

TimePosition FluidTrack::playback_position() const {
    return TimePosition::from_time(engrave::base::usecs_to_secs(sequencer_.playback_position().raw()), output_spec_.sample_rate);
}

void FluidTrack::set_playback_position(const TimePosition &position) {
    IF_ASSERT_FAILED(position.is_valid()) { return; }

    //! NOTE Don't trust that msecs_t is used everywhere here,
    // in fact, usecs_t (microseconds) is stored there.
    const usecs_t usecs = engrave::base::secs_to_usecs(position.time());
    sequencer_.set_playback_position(msecs_t(usecs.raw()));

    if (sequencer_.is_active()) {
        update_expression_levels();
    }
}

loia::Expected<samples_t, engine::StoreLimit> FluidTrack::process(float *buffer, samples_t samples_per_channel) {
    IF_ASSERT_FAILED(samples_per_channel > 0) { return samples_t(0); }

    if (OfflineCancellation::requested()) return samples_t(0);
    if (flush_sound_requested_) {
        do_flush_sound();
        flush_sound_requested_ = false;
    }

    const msecs_t next_msecs = samples_to_msecs(samples_per_channel, output_spec_.sample_rate);
    LOIA_TRY_LET(const loia::Span<const engine::ChunkSlice> plan, sequencer_.move_playback_forward(next_msecs));
#ifdef ENGRAVE_PLAYBACK_HARNESS
    if (test::PlaybackCapture::synth)
        test::PlaybackCapture::synth(loia::format("process {} {} {}\n", test::PlaybackCapture::id(&sequencer_), samples_per_channel,
                                                  sequencer_.playback_position().raw()));
#endif
    samples_t sample_offset = 0;

    for (loia::u32 i = 0; i < plan.size(); ++i) {
        if (OfflineCancellation::requested()) return samples_t(0);
        const engine::ChunkSlice &slice = plan[i];
        LOIA_TRY_LET(const loia::Span<const engine::TimedMidiEvent> events, sequencer_.slice_events(slice));
        samples_t duration_in_samples = samples_per_channel - sample_offset;

        if (i + 1 < plan.size()) {
            msecs_t duration = plan[i + 1].at - slice.at;
            duration_in_samples = micro_secs_to_samples(duration, output_spec_.sample_rate);
        }

        IF_ASSERT_FAILED(sample_offset + duration_in_samples <= samples_per_channel) { break; }

#ifdef ENGRAVE_PLAYBACK_HARNESS
        if (test::PlaybackCapture::synth) {
            loia::StrBuf out;
            loia::format_to(out, "slice {} {} {} {}\n", slice.at, sample_offset, duration_in_samples, events.size());
            for (const engine::TimedMidiEvent &item : events) {
                const auto *words = item.event.midi20_words();
                loia::format_to(out, "slice_midi {} {} {} {}\n", words[0], words[1], words[2], words[3]);
            }
            test::PlaybackCapture::synth(out.view());
        }
#endif
        if (!process_sequence(events, duration_in_samples, buffer + sample_offset * ::fluid_audio_channels_count)) {
            return samples_t(0);
        }

        sample_offset += duration_in_samples;
    }

    return samples_per_channel;
}

bool FluidTrack::process_sequence(const loia::Span<const engine::TimedMidiEvent> sequence, const samples_t samples, float *buffer) {
    OfflineCancellation::SynthesisScope synthesis_scope;
    if (!sequence.empty()) {
        tuning_.reset();
    }

    for (const engine::TimedMidiEvent &item : sequence) {
        if (OfflineCancellation::requested()) return false;
        handle_event(item.event);
    }

    if (OfflineCancellation::requested()) return false;
    fluid_synth_tune_notes(fluid_->synth, 0, 0, tuning_.size(), tuning_.keys.data(), tuning_.pitches.data(), true);

    if (samples == 0) {
        return true;
    }

    // FluidSynth retains its 64-frame internal buffer across calls. Slice only
    // the sink copy, leaving event timing and upstream 4096-frame DSP unchanged.
    for (samples_t offset = 0; offset < samples;) {
        if (OfflineCancellation::requested()) return false;
        const samples_t count = loia::min<samples_t>(64, samples - offset);
        float *out = buffer + offset * ::fluid_audio_channels_count;
        if (fluid_synth_write_float(fluid_->synth, count, out, 0, ::fluid_audio_channels_count, out, 1, ::fluid_audio_channels_count) !=
            FLUID_OK)
            return false;
        offset += count;
    }
    return true;
}

void FluidTrack::update_expression_levels() {
    IF_ASSERT_FAILED(fluid_->synth) { return; }

    loia::Vec<FluidSequencer::ChannelExpressionLevel> levels;
    if (sequencer_.is_active()) {
        auto current = sequencer_.current_expression_levels();
        if (current) {
            levels = loia::move(*current);
        } else {
            LOGE() << current.error().message;
        }
    }

    const int natural_level = sequencer_.natural_expression_level();
    const midi::channel_t channel_count = sequencer_.channels().channel_count();

    if (levels.empty()) {
        for (midi::channel_t i = 0; i < channel_count; ++i) {
            fluid_synth_cc(fluid_->synth, i, engrave::base::midi::expression_controller, natural_level);
        }
        return;
    }

    auto covered = loia::Vec<bool>::filled(channel_count, false);

    for (const FluidSequencer::ChannelExpressionLevel &expression_level : levels) {
        fluid_synth_cc(fluid_->synth, expression_level.channel, engrave::base::midi::expression_controller, expression_level.level);
        if (expression_level.channel < channel_count) {
            covered[expression_level.channel] = true;
        }
    }

    for (midi::channel_t i = 0; i < channel_count; ++i) {
        if (!covered[i]) {
            fluid_synth_cc(fluid_->synth, i, engrave::base::midi::expression_controller, natural_level);
        }
    }
}

int FluidTrack::set_controller_value(int channel, int ctrl, int value) {
    int current_value = 0;
    fluid_synth_get_cc(fluid_->synth, channel, ctrl, &current_value);

    if (value == current_value) {
        return FLUID_OK;
    }

    return fluid_synth_cc(fluid_->synth, channel, ctrl, value);
}

int FluidTrack::set_pitch_bend(int channel, int pitch_bend) {
    int current_value = 0;
    fluid_synth_get_pitch_bend(fluid_->synth, channel, &current_value);

    if (pitch_bend == current_value) {
        return FLUID_OK;
    }

    return fluid_synth_pitch_bend(fluid_->synth, channel, pitch_bend);
}

FluidTrack::~FluidTrack() {
#ifdef ENGRAVE_PLAYBACK_HARNESS
    --live_tracks;
#endif
}

loia::Expected<void, engine::StoreLimit> FluidTrack::setup(const mpe::TrackEvents &events) {
    setup_data_ = events.setup;
    setup_sound(events.setup);
    return setup_events(events);
}

msecs_t FluidTrack::samples_to_msecs(samples_t samples, samples_t rate) const { return samples * 1000000 / rate; }

samples_t FluidTrack::micro_secs_to_samples(msecs_t duration, samples_t rate) const { return (duration.raw() / 1000000.f) * rate; }
