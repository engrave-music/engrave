/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

#ifndef MUSE_AUDIO_REVERBPROCESSOR_H
#define MUSE_AUDIO_REVERBPROCESSOR_H

#include <loia/expected.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "audio/common/audiotypes.h"

namespace muse::audio::fx {
struct ReverbProcessor {
    ReverbProcessor(const audio::AudioFxParams &params);
    ~ReverbProcessor();

    loia::Expected<void, loia::String> init(const OutputSpec &spec);
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Fail before the pointer array or either channel allocation (0, 1, 2).
    static thread_local int fail_signal_allocation;
#endif

    AudioFxType type() const;
    loia::String name() const;
    const AudioFxParams &params() const;
    loia::Expected<void, loia::String> set_output_spec(const OutputSpec &spec);

    bool active() const;
    void set_active(bool active);

    void set_mode(const ProcessMode mode);

    bool should_process_during_silence() const;

    loia::Expected<void, loia::String> process(float *buffer, samples_t sample_count, samples_t playback_position_samples = 0);

private:
    enum Params {
        QUALITY,
        VELVET_IN,
        VELVET_OUT,

        DRY_LEVEL,
        LATE_LEVEL,
        ER_LEVEL,
        E_RTO_LATE,

        PRE_DELAY_MS,
        STEREO_SPREAD,
        MOD_DELAY_FREQ,
        MOD_DELAY_AMP,
        MOD_TYPE, // currently 0 = sine with regular phase offset | 1 = all channel synced sine

        REVERB_TIME_MS,
        LATE_ROOM_SCALE,
        TIME_LOW,
        TIME_MID,
        TIME_HIGH,
        FEEDBACK_TOP,
        XOVER_LOW_MID,
        XOVER_MID_HIGH,

        LOW_CUT_FREQ,
        HIGH_CUT_FREQ,
        PEAK_FREQ,
        PEAK_GAIN,
        PEAK_Q,

        NUM_PARAMS,
    };

    struct ParameterInfo {
        loia::String name;
        loia::Pair<float, float> range;
    };

    void get_parameter_info(loia::i32 index, ParameterInfo &info);

    float get_parameter(loia::i32 index);

    void set_parameter(loia::i32 index, float new_value);

    loia::Expected<void, loia::String> set_format(audioch_t input_audio_channels_count, double input_sample_rate,
                                                  loia::i32 maximum_block_size);

    void delete_signal_buffers();

    void reset();

    // Base Processor data
    struct Processor {
        struct Parameter {
            loia::String name;
            loia::Pair<float, float> value_range;
            float current_value;

            Parameter() : value_range{0.f, 1.f}, current_value(0.f) {}
        };

        loia::Vec<Parameter> param;

        void allocate_parameters(int num);
        void setup_parameter(int index, loia::StrView name, loia::Pair<float, float> value_range, float initial_value);
        bool set_format(audioch_t input_audio_channels_count, double input_sample_rate, loia::i32 maximum_block_size);

        audioch_t audio_channels_count_value = 0;
        double sample_rate_value = 0.0;
        double sample_t = 0.0;
        int block_size = 0;
    };

    Processor processor_;

    // Specific effect data
    template <int num_lines>
    void process_lines(float **signal_ptr, loia::i32 num_samples);
    static constexpr int max_num_delays = 24;

    void calculate_tail_params();
    void calculate_mod_params();

    struct Impl;
    Impl *d = nullptr; // aligned pointer

    float late_gain_ = 0.1f;
    float late_gain_correction_ = 1.f;
    float er_to_late_gain_ = 0.f;

    int delays_ = 16;

    AudioFxParams params_;

    loia::Vec<loia::Vec<float>> signal_storage_;
    loia::Vec<float *> signal_ptrs_;
};
} // namespace muse::audio::fx

#endif // MUSE_AUDIO_REVERBPROCESSOR_H
