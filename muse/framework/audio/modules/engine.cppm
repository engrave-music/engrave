// SPDX-License-Identifier: GPL-3.0-only
module;

#include <loia/macros/assert.h>

#include "muse/macros/global.h"

export module muse.audio:engine;

import :midi;
import :common;
import loia;
import loia.initializer_list;
import muse.global;
import muse.mpe;

// === vectorops ===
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

//
// This header is provided for convenience, to easily wrap vector operations around
// their platform-specific optimised libraries (e.g. IPP, vDSP), if desired.
// This can be done by adding #if defined(...) compile-time branches to each function
// and calling the corresponding library function, e.g. ippsAdd_32f or vDSP_vadd
// inside add().
//

export namespace muse::audio::fx { namespace vo {
template <class T>
void copy(const T *src, T *dst, loia::i32 n) {
    loia::mem_copy(dst, src, static_cast<loia::usize>(n) * sizeof(T));
}

template <class T>
void add(const T *src1, const T *src2, T *dst, loia::i32 n) {
    for (loia::i32 i = 0; i < n; i++) {
        dst[i] = src1[i] + src2[i];
    }
}

template <class T>
void subtract(const T *src1, const T *src2, T *dst, loia::i32 n) {
    for (loia::i32 i = 0; i < n; i++) {
        dst[i] = src2[i] - src1[i];
    }
}

template <class T>
void constant_multiply(const T *src, T constant, T *dst, loia::i32 n) {
    for (loia::i32 i = 0; i < n; i++) {
        dst[i] = src[i] * constant;
    }
}

template <class T>
inline void constant_multiply_and_add(const T *src, T constant, T *dst, loia::i32 n) {
    for (loia::i32 i = 0; i < n; i++) {
        dst[i] += src[i] * constant;
    }
}

template <class T>
void set_to_zero(T *dst, loia::i32 n) {
    loia::fill(dst, dst + n, 0.f);
}
}} // namespace muse::audio::fx::vo

// === circularsamplebuffer ===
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

/*
 * Utility buffer class for delay-based effects
 * Allocates a 2^n size buffer for branchless write and read using a bitmask
 * It can read and write to past and future samples, but does not check for overlaps
 */

export namespace muse::audio::fx {
template <typename SampleT>
struct CircularSampleBuffer {
    CircularSampleBuffer() = default;
    ~CircularSampleBuffer() = default;

    void set_size(int n) {
        if (n > allocated_size_) {
            auto find_larger_power_of_two = [](loia::i32 number) {
                loia::i32 power_of2 = 1;
                while (power_of2 < number) {
                    power_of2 *= 2;
                }
                return power_of2;
            };

            allocated_size_ = find_larger_power_of_two(n);
            buffer_size_mask_ = allocated_size_ - 1;
            buffer_.resize(static_cast<loia::usize>(allocated_size_));
        }
    }

    int get_allocated_size() const { return allocated_size_; }

    void reset() {
        if (!buffer_.empty()) {
            loia::mem_set(buffer_.data(), 0, sizeof(SampleT) * buffer_.size());
        }
        position_index_ = 0;
    }

    void write(int offset, const SampleT &sample) { buffer_[(position_index_ + offset) & buffer_size_mask_] = sample; }

    void write_offset0(const SampleT &sample) { buffer_[position_index_] = sample; }

    const SampleT &read(int offset) const { return buffer_[(position_index_ + offset) & buffer_size_mask_]; }

    /// change the 0 position by n
    void advance(int n) {
        position_index_ += n;
        position_index_ &= buffer_size_mask_;
    }

private:
    template <typename fnc>
    void split_block_offset_function(int start_offset, int n, fnc f) const {
        LOIA_DEBUG_ASSERT(n <= allocated_size_);
        int first_index = (position_index_ + start_offset) & buffer_size_mask_;
        int n_to_end = allocated_size_ - first_index;
        if (n_to_end > n) {
            f(first_index, 0, n);
        } else {
            f(first_index, 0, n_to_end);
            f(0, n_to_end, n - n_to_end);
        }
    }

public:
    void write_block(int start_offset, int n, const SampleT *source_block) {
        split_block_offset_function(start_offset, n, [this, source_block](int buffer_off, int sample_off, int n) {
            vo::copy(&source_block[sample_off], buffer_.data() + buffer_off, n);
        });
    }

    void read_block_with_gain(int start_offset, int n, SampleT *target_block, float gain_factor) const {
        split_block_offset_function(start_offset, n, [this, target_block, gain_factor](int buffer_off, int sample_off, int n) {
            vo::constant_multiply(buffer_.data() + buffer_off, gain_factor, &target_block[sample_off], n);
        });
    }

    void read_add_block_with_gain(int start_offset, int n, SampleT *target_block, float gain_factor) const {
        split_block_offset_function(start_offset, n, [this, target_block, gain_factor](int buffer_off, int sample_off, int n) {
            vo::constant_multiply_and_add(buffer_.data() + buffer_off, gain_factor, &target_block[sample_off], n);
        });
    }

private:
    loia::Vec<SampleT> buffer_;

    int position_index_ = 0;   // position of sample index 0 inside _buffer. This is where the next sample will be written to
    int allocated_size_ = 0;   // 2^n buffer size
    int buffer_size_mask_ = 0; // 2^n-1 buffer mask
};
} // namespace muse::audio::fx

// === sampledelay ===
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

export namespace muse::audio::fx {
template <typename SampleT, int maxNumChannels>
struct SampleDelay {
    SampleDelay() {}

    ~SampleDelay() {}

    void allocate_for_max_delay_samples(int max_delay_samples) {
        for (auto ch = 0; ch < maxNumChannels; ++ch) {
            buffer_[ch].set_size(max_delay_samples);
        }
    }

    void set_delay_samples(int samples) {
        if (delay_samples_ == samples) {
            return;
        }

        delay_samples_ = samples;
        allocate_for_max_delay_samples(samples);
        reset();
    }

    int get_delay_samples() const { return delay_samples_; }

    void reset() {
        for (auto ch = 0; ch < maxNumChannels; ++ch) {
            buffer_[ch].reset();
        }
    }

    SampleT process_sample(const SampleT &sample, int ch) {
        if (delay_samples_ == 0) {
            return sample;
        }

        auto s = buffer_[ch].read(-delay_samples_);
        buffer_[ch].write_offset0(sample);
        buffer_[ch].advance(1);
        return s;
    }

    void process_block(SampleT **smp, int num_ch, int num_samples) {
        LOIA_DEBUG_ASSERT(num_ch <= maxNumChannels);
        if (delay_samples_ == 0) {
            return;
        }

        for (auto ch = 0; ch < num_ch; ++ch) {
            for (auto i = 0; i < num_samples; ++i) {
                auto s = buffer_[ch].read(-delay_samples_);
                buffer_[ch].write_offset0(smp[ch][i]);
                smp[ch][i] = s;
                buffer_[ch].advance(1);
            }
        }
    }

private:
    CircularSampleBuffer<SampleT> buffer_[maxNumChannels];
    int delay_samples_ = 0;
};
} // namespace muse::audio::fx

// === sparsefirfilter ===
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

export namespace muse::audio::fx {
struct SparseFirFilter {
    inline SparseFirFilter() {}

    inline void reset() { buffer_.reset(); }

    inline void set_format(int max_block_size, int max_impulse_offset) {
        buffer_.set_size(max_block_size + max_impulse_offset + 1);
        block_size_ = max_block_size;
        max_allowed_offset_ = max_impulse_offset;
    }

    inline void process_block(const float *signal_in, float *signal_out, int n) {
        LOIA_DEBUG_ASSERT(n <= block_size_);
        LOIA_DEBUG_ASSERT(impulses_.size() > 0);

        buffer_.write_block(0, n, signal_in);

        buffer_.read_block_with_gain(-impulses_[0].offset, n, signal_out, impulses_[0].gain_fact);
        for (loia::usize i = 1; i < impulses_.size(); ++i) {
            buffer_.read_add_block_with_gain(-impulses_[i].offset, n, signal_out, impulses_[i].gain_fact);
        }

        buffer_.advance(n);
    }

    inline float process_sample(float smp) {
        buffer_.write_offset0(smp);

        smp = 0.f;
        for (const auto &i : impulses_) {
            smp += buffer_.read(-i.offset) * i.gain_fact;
        }

        buffer_.advance(1);
        return smp;
    }

    inline void clear_impulses() { impulses_.clear(); }

    inline void append_impulse(int offset, float value) {
        LOIA_DEBUG_ASSERT(offset >= 0 && offset <= max_allowed_offset_);

        impulses_.push_back({offset, value});
        buffer_.set_size(offset + 1);
    }

private:
    struct Impulse {
        int offset;
        float gain_fact;
    };

    loia::Vec<Impulse> impulses_;

    int block_size_ = 0;
    int max_allowed_offset_ = 0;
    CircularSampleBuffer<float> buffer_;
};
} // namespace muse::audio::fx

// === ivndecorrelation ===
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

/*
 Improved Velvet Noise Decorrelation using pre-optimized impulse sequences.
*/

export namespace muse::audio::fx {
extern const float ivn15_gn[64][15];
extern const float ivn15_ms[64][15];

struct ImprovedVelvetNoiseDecorrelation {
    inline void configure(int sequence_number, double samplerate, int max_block_size) {
        LOIA_DEBUG_ASSERT(sequence_number >= 0 && sequence_number < 64);

        filter_.set_format(max_block_size, int(samplerate * 0.03));
        filter_.clear_impulses();
        for (int i = 0; i < 15; ++i) {
            filter_.append_impulse(int(ivn15_ms[sequence_number][i] * 0.001f * samplerate + 0.5f), ivn15_gn[sequence_number][i]);
        }
    }

    inline float process_sample(float smp) { return filter_.process_sample(smp); }

    inline void process_block(const float *smp_in, float *smp_out, int n) { filter_.process_block(smp_in, smp_out, n); }

    inline void reset() { filter_.reset(); }

private:
    SparseFirFilter filter_;
};
} // namespace muse::audio::fx

// === iirbiquadfilter ===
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

/**
 * Biquad filter routines with per-sample processing
 * and not containing any allocation/deallocation
 */

export namespace muse::audio::fx { namespace IirBiquadFilter {
template <typename T>
T inline sq(T x) {
    return x * x;
}

/// all 2p filter types have similar poles. Calculate a1 and a2 from the analog poles using matched-Z transform
template <typename coeffT>
inline void matched_zpole_coeffs(coeffT normf, coeffT Q, coeffT &a1, coeffT &a2) {
    auto q = 1 / (2 * Q);
    auto w0 = normf * 6.28318530717958647692;

    auto ex = loia::exp(-q * w0);
    a1 = -2 * ex;
    if (q <= 1.0) {
        a1 *= loia::cos(loia::sqrt(1 - sq(q)) * w0);
    } else {
        const auto x = loia::sqrt(sq(q) - 1) * w0;
        a1 *= coeffT(0.5) * (loia::exp(x) + loia::exp(-x));
    }
    a2 = sq(ex);
}

/// calculate the phi angles for vicanek's matching form
inline loia::Array<double, 3> phi_factors_for_freq(double normf) {
    auto cw = 0.5 * loia::cos(normf * 6.28318530717958647692);
    loia::Array<double, 3> phi;
    phi[0] = 0.5 + cw;
    phi[1] = 0.5 - cw;
    phi[2] = 4 * phi[0] * phi[1]; // very precision-sensitive at low freq.
    return phi;
}

/// convert biquad coefficients to phi matching form coefficients
inline loia::Array<double, 3> phi_coeffs_for_biquad_coeffs(double c0, double c1, double c2) {
    return {sq(c0 + c1 + c2), sq(c0 - c1 + c2), -4 * c0 * c2};
}

/// convert phi matching form coeffs to biquad coeffs
inline void biquad_coeffs_for_phi_coeffs(const loia::Array<double, 3> &C, double &c0, double &c1, double &c2) {
    auto W = 0.5 * (loia::sqrt(C[0]) + loia::sqrt(C[1]));
    c0 = 0.5 * (W + loia::sqrt(sq(W) + C[2]));
    c1 = 0.5 * (loia::sqrt(C[0]) - loia::sqrt(C[1]));
    c2 = -0.25 * C[2] / c0;
}

template <typename T>
struct Coeffs {
    T a1 = T(0), a2 = T(0);            // poles
    T b0 = T(1), b1 = T(0), b2 = T(0); // zeros

    // operator support for step-wise smoothing
    bool operator!=(const Coeffs &rhs) const { return a1 != rhs.a1 || a2 != rhs.a2 || b0 != rhs.b0 || b1 != rhs.b1 || b2 != rhs.b2; }

    Coeffs &operator+=(const Coeffs &rhs) {
        a1 += rhs.a1;
        a2 += rhs.a2;
        b0 += rhs.b0;
        b1 += rhs.b1;
        b2 += rhs.b2;
        return *this;
    }
};

template <typename T>
inline Coeffs<T> operator-(const Coeffs<T> &a, const Coeffs<T> &b) {
    return {a.a1 - b.a1, a.a2 - b.a2, a.b0 - b.b0, a.b1 - b.b1, a.b2 - b.b2};
}

template <typename T>
inline Coeffs<T> operator*(T f, const Coeffs<T> &a) {
    return {f * a.a1, f * a.a2, f * a.b0, f * a.b1, f * a.b2};
}

template <typename T>
struct DF1State {
    T x1 = {0}, y1 = {0};
    T x2 = {0}, y2 = {0};
};

template <typename T>
inline void reset_state(DF1State<T> &state) {
    state = {0};
}

/// Calculate one sample of direct-form-I filtered audio
template <typename SampleT, typename CoeffT, typename StateT>
inline SampleT process_sample_d_f1(SampleT x0, const Coeffs<CoeffT> &cf, DF1State<StateT> &st) {
    auto y0 = cf.b0 * x0 + cf.b1 * st.x1 + cf.b2 * st.x2 - cf.a1 * st.y1 - cf.a2 * st.y2;
    st.x2 = st.x1;
    st.y2 = st.y1;
    st.x1 = x0;
    st.y1 = y0;
    return (SampleT) y0;
}

template <typename SampleT, typename CoeffT, typename StateT>
inline void process_block_d_f1(SampleT *smp, int num_samples, const Coeffs<CoeffT> &coeffs, DF1State<StateT> &state) {
    const auto cf = coeffs;
    auto st = state;
    for (int i = 0; i < num_samples; ++i) {
        smp[i] = process_sample_d_f1(smp[i], cf, st);
    }

    state = st;
}

template <typename SampleT, typename CoeffT, typename StateT>
inline void process_block_delta_d_f1(SampleT *smp, int num_samples, const Coeffs<CoeffT> &coeffs, const Coeffs<CoeffT> &coeffs_dt,
                                     DF1State<StateT> &state) {
    auto cf = coeffs;
    const auto cf_dt = coeffs_dt;
    auto st = state;
    for (int i = 0; i < num_samples; ++i) {
        smp[i] = process_sample_d_f1(smp[i], cf, st);
        cf += cf_dt;
    }
    state = st;
}

template <typename T>
struct DF2State {
    T w1 = {0}, w2 = {0};
};

template <typename T>
inline void reset_state(DF2State<T> &state) {
    state = {0};
}

template <typename SampleT, typename CoeffT, typename StateT>
inline SampleT process_sample_d_f2(SampleT x0, const Coeffs<CoeffT> &cf, DF2State<StateT> &st) {
    auto y0 = x0 * cf.b0 + st.w1;
    st.w1 = x0 * cf.b1 - y0 * cf.a1 + st.w2;
    st.w2 = x0 * cf.b2 - y0 * cf.a2;
    return (SampleT) y0;
}

//! Utility class to process a DF1 biquad with coefficient smoothing.
template <typename coeffT>
struct DF1Processor {
    DF1Processor() {
        set_smoothing_steps(32);
        reset();
    }

    void process(float **signal, int num_channels, int n) {
        LOIA_DEBUG_ASSERT(num_channels <= 2);
        int smooth_samples = loia::min(smooth_n, n);
        if (smooth_samples > 0) {
            for (int ch = 0; ch < num_channels; ++ch) {
                process_block_delta_d_f1(signal[ch], smooth_samples, coeffs_value, coeffs_delta, state_value[ch]);
            }

            coeffs_value += coeffT(smooth_samples) * coeffs_delta;
            smooth_n -= smooth_samples;
            if (smooth_samples < n) {
                for (int ch = 0; ch < num_channels; ++ch) {
                    process_block_d_f1(signal[ch] + smooth_samples, n - smooth_samples, coeffs_target, state_value[ch]);
                }
            }
        } else {
            for (int ch = 0; ch < num_channels; ++ch) {
                process_block_d_f1(signal[ch], n, coeffs_target, state_value[ch]);
            }
        }
    }

    void process_mono_sample(float &s) {
        if (smooth_n <= 0) {
            s = process_sample_d_f1(s, coeffs_target, state_value[0]);
        } else {
            s = process_sample_d_f1(s, coeffs_value, state_value[0]);
            coeffs_value += coeffs_delta;
            smooth_n--;
        }
    }

    void process_stereo_sample(float &l, float &r) {
        if (smooth_n <= 0) {
            l = process_sample_d_f1(l, coeffs_target, state_value[0]);
            r = process_sample_d_f1(r, coeffs_target, state_value[1]);
        } else {
            l = process_sample_d_f1(l, coeffs_value, state_value[0]);
            r = process_sample_d_f1(r, coeffs_value, state_value[1]);
            coeffs_value += coeffs_delta;
            smooth_n--;
        }
    }

    void reset() {
        coeffs_value = coeffs_target;
        smooth_n = 0;
        for (int ch = 0; ch < 2; ++ch) {
            reset_state(state_value[ch]);
        }
    }

    void set_smoothing_steps(int n) { smoothing_steps = n; }

    void set_target_coefficients(const Coeffs<coeffT> &cf) {
        if (cf != coeffs_target) {
            coeffs_target = cf;
            coeffs_delta = (coeffT(1) / coeffT(smoothing_steps)) * (coeffs_target - coeffs_value);
            smooth_n = smoothing_steps;
        }
    }

private:
    DF1State<coeffT> state_value[2]; // max 2 channels for now
    Coeffs<coeffT> coeffs_target, coeffs_value, coeffs_delta;
    int smooth_n = 0;
    int smoothing_steps = 32;
};

#if 0
#pragma mark -
#pragma mark IIR Biquad standard type coefficient calculation
#endif

/**
  Calculate biquad coeffs that just apply a gain factor
 */
template <typename coeffT>
inline Coeffs<coeffT> create_gain_filter(coeffT gain_fact) {
    return {0.0, 0.0, gain_fact, 0.0, 0.0};
}

/**
 * Calculate biquad coeffs for a band shelfing filter
 *
 * @param cutOffFrequency Cutoff freq
 * @param Q Q-Value (sqrt(0.5) = Butterworth response)
 * @param sampleRate Sampling Rate
 * @param gainFact gainFactor at cutoff freq
 *
 * @return The coefficients of the biquad filter
 */
inline Coeffs<double> create_band_shelf_matched(double cut_off_frequency, double Q, double gain_fact, double sample_rate) {
    // From Vicanek: Matched Second Order Digital Filters.
    auto normf = cut_off_frequency / sample_rate;
    // this method cannot handle freqs above nyquist, matched-z poles would alias
    normf = loia::min(normf, 0.5);

    Coeffs<double> cf;
    matched_zpole_coeffs(normf, loia::sqrt(gain_fact) * Q, cf.a1, cf.a2);
    auto phi = phi_factors_for_freq(normf);
    auto A = phi_coeffs_for_biquad_coeffs(1.0, cf.a1, cf.a2);

    // zero coeffs calculated to match analog response
    auto r1 = (A[0] * phi[0] + A[1] * phi[1] + A[2] * phi[2]) * sq(gain_fact);
    auto r2 = (-A[0] + A[1] + 4 * (phi[0] - phi[1]) * A[2]) * sq(gain_fact);
    loia::Array<double, 3> B;
    B[0] = A[0];
    B[2] = 0.25 * (r1 - r2 * phi[1] - B[0]) / sq(phi[1]);
    B[1] = r2 + B[0] + 4 * (phi[1] - phi[0]) * B[2];

    biquad_coeffs_for_phi_coeffs(B, cf.b0, cf.b1, cf.b2);
    return cf;
}

/**
 * Calculate biquad coeffs for a 6db/oct low pass filter
 *
 * @param cutOffFrequency Cutoff freq
 * @param sampleRate Sampling Rate
 *
 * @return The coefficients of the biquad filter
 */
template <typename coeffT>
inline Coeffs<coeffT> create_low_pass1_p_matched(coeffT cut_off_frequency, coeffT sample_rate) {
    // adrian's method similar to simple Vicanek, but for 1 pole.
    auto normf = cut_off_frequency / sample_rate;

    Coeffs<coeffT> cf;
    coeffT w0 = normf * 6.28318530717958647692;
    cf.a1 = -loia::exp(-w0);
    cf.a2 = 0;

    coeffT normf_sq = sq(normf);
    coeffT gn = loia::sqrt(normf_sq / (coeffT(0.25) + normf_sq));
    // 1. gain 1 at DC
    // 2. match gain at nyquist
    cf.b0 = coeffT(0.5) * (gn * (1 - cf.a1) + 1 + cf.a1);
    cf.b1 = coeffT(1) + cf.a1 - cf.b0;
    cf.b2 = coeffT(0);
    return cf;
}

/**
 * Calculate biquad coeffs for a 6db/oct high pass filter
 *
 * @param cutOffFrequency Cutoff freq
 * @param sampleRate Sampling Rate
 *
 * @return The coefficients of the biquad filter
 */
template <typename coeffT>
inline Coeffs<coeffT> create_high_pass1_p_matched(coeffT cut_off_frequency, coeffT sample_rate) {
    // adrian's method similar to simple Vicanek, but for 1 pole.
    auto normf = cut_off_frequency / sample_rate;

    Coeffs<coeffT> cf;
    coeffT w0 = normf * 6.28318530717958647692;
    cf.a1 = -loia::exp(-w0);
    cf.a2 = 0;

    coeffT gn = loia::sqrt(0.25 / (0.25 + sq(normf))); // analog gain at nyquist
    // 1. gain 0 at DC
    // 2. match gain at nyquist
    cf.b0 = coeffT(0.5) * (gn * (1 - cf.a1));
    cf.b1 = -cf.b0;
    cf.b2 = 0.0;
    return cf;
}

/**
 * Calculate biquad coeffs for an allpass filter using BLT
 *
 * @param cutoffFrequency Cutoff freq
 * @param Q filter q
 * @param sampleRate Sampling Rate
 *
 * @return The coefficients of the biquad filter
 */
template <typename T>
inline Coeffs<T> create_allpass2_p(T cutoff_frequency, T Q, T sample_rate) {
    T w0 = 6.28318530717958647692 * cutoff_frequency / sample_rate;
    auto alpha = 0.5 * loia::sin(w0) / Q;

    auto b0 = 1 - alpha;
    auto b1 = -2 * loia::cos(w0);
    auto b2 = 1 + alpha;
    auto a0 = b2;
    auto a1 = b1;
    auto a2 = b0;
    auto ia0 = 1 / a0;

    Coeffs<T> cf;
    cf.b0 = b0 * ia0;
    cf.b1 = b1 * ia0;
    cf.b2 = b2 * ia0;
    cf.a1 = a1 * ia0;
    cf.a2 = a2 * ia0;
    return cf;
}

template <typename T>
inline Coeffs<T> create_high_shelf2_p(T freq, T gain_fact, T sample_rate) {
    auto w = (6.28318530717958647692 * freq) / sample_rate;
    auto alpha = loia::sin(w) / loia::sqrt(2.0);
    auto cosw = loia::cos(w);
    auto A = loia::sqrt(gain_fact);
    auto B = A + 1;
    auto C = 2 * loia::sqrt(A) * alpha;
    auto D = (A - 1) * cosw;

    auto b0 = A * (B + D + C);
    auto b1 = -2 * A * ((A - 1) + B * cosw);
    auto b2 = A * (B + D - C);

    auto a0 = B - D + C;
    auto a1 = 2 * ((A - 1) - B * cosw);
    auto a2 = B - D - C;

    auto ia0 = 1 / a0;
    Coeffs<T> cf;
    cf.b0 = T(b0 * ia0);
    cf.b1 = T(b1 * ia0);
    cf.b2 = T(b2 * ia0);
    cf.a1 = T(a1 * ia0);
    cf.a2 = T(a2 * ia0);
    return cf;
}

/**
 * Calculate a three band tone control filter with variable crossover frequencies using two 2P shelfing filters
 * @param xoverFreqLM crossover freq between low and mid
 * @param xoverFreqMH crossover freq between mid and high
 * @param gainFactL gain factor for low band
 * @param gainFactM gain factor for middle band
 * @param gainFactH gain factor for high band
 */
template <typename T>
inline void create3_band_tone_control4_p(T xover_freq_lm, T xover_freq_mh, T gain_fact_l, T gain_fact_m, T gain_fact_h, T sample_rate,
                                         Coeffs<T> &cf1, Coeffs<T> &cf2) {
    cf1 = create_high_shelf2_p(xover_freq_lm, gain_fact_m / gain_fact_l, sample_rate);
    cf2 = create_high_shelf2_p(xover_freq_mh, gain_fact_h / gain_fact_m, sample_rate);

    // adjust gain to match at DC
    float gain_l = loia::sqrt(gain_fact_l);
    cf1.b0 *= gain_l;
    cf1.b1 *= gain_l;
    cf1.b2 *= gain_l;
    cf2.b0 *= gain_l;
    cf2.b1 *= gain_l;
    cf2.b2 *= gain_l;
}
}} // namespace muse::audio::fx::IirBiquadFilter

// === allpassdispersion ===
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

export namespace muse::audio::fx {
struct AllPassDispersion {
    inline AllPassDispersion() {
        // these values have been manually tuned to produce a 50-sample IR that has a (low) peak of 0.453731
        processor_[0].set_target_coefficients(IirBiquadFilter::create_allpass2_p(0.2492, 2.168, 1.0));
        processor_[1].set_target_coefficients(IirBiquadFilter::create_allpass2_p(0.1119, 2.033, 1.0));
        reset();
    }

    inline void reset() {
        for (auto &p : processor_) {
            p.reset();
        }
    }

    inline void process(float **signal_ptr, int num_ch, int n) {
        for (auto &p : processor_) {
            p.process(signal_ptr, num_ch, n);
        }
    }

    inline void process_mono_sample(float &s) {
        for (auto &p : processor_) {
            p.process_mono_sample(s);
        }
    }

    inline void process_stereo_sample(float &l, float &r) {
        for (auto &p : processor_) {
            p.process_stereo_sample(l, r);
        }
    }

private:
    loia::Array<IirBiquadFilter::DF1Processor<double>, 2> processor_;
};
} // namespace muse::audio::fx

// === allpassmodulateddelay ===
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

export namespace muse::audio::fx {
struct AllPassModulatedDelay {
    inline AllPassModulatedDelay() {}

    inline void allocate_for_max_delay_samples(int max_delay_samples) { buffer_.set_size(max_delay_samples); }

    inline void set_base_delay(float samples, float max_modulation_offset) {
        int alloc_size = int(samples + max_modulation_offset + 16.f); // some extra space for interpolation
        if (samples != base_delay_ || alloc_size > buffer_.get_allocated_size()) {
            allocate_for_max_delay_samples(alloc_size);
            base_delay_ = samples;
            set_mod_offset(0.f);
            reset();
        }
    }

    inline float get_base_delay() const { return base_delay_; }

    inline void set_mod_offset(float smp_offset) {
        float total = -base_delay_ + smp_offset; // negative!
        float flr = loia::floor(total);
        mod_fraction_ = total - flr;
        read_offset_ = int(flr);
    }

    inline void write_sample_and_advance(float sample) {
        buffer_.write_offset0(sample);
        buffer_.advance(1);
    }

    inline float read_sample() {
        auto res = buffer_.read(read_offset_);
        auto x1 = buffer_.read(read_offset_ + 1);

        res += mod_fraction_ * (x1 - y1_);
        y1_ = res;
        return res;
    }

    inline float process_sample(float sample) {
        write_sample_and_advance(sample);
        return read_sample();
    }

    inline void reset() {
        buffer_.reset();
        y1_ = 0.f;
    }

private:
    int read_offset_ = 0;
    float mod_fraction_ = 0.f;
    float base_delay_ = 0.f;

    CircularSampleBuffer<float> buffer_;
    float y1_ = 0.f;
};
} // namespace muse::audio::fx

// === reverbfilters ===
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

export namespace muse::audio::fx::reverbfilters {
template <typename T>
struct OneZeroCoeffs {
    T b0 = T(1), b1 = T(0);
};

/// define the gain at nyquist. <1 = steep lowpass  >2 6dB/oct highfshelf
template <typename T>
auto one_zero_coeffs_from_nyquist_gain(T gain_fact_nyq) {
    OneZeroCoeffs<T> cf;
    auto r = gain_fact_nyq;
    auto alpha = (T(1) - r) / (T(1) + r);
    cf.b0 = T(1) / (T(1) + alpha);
    cf.b1 = alpha * cf.b0;
    return cf;
}

template <typename T>
struct OneZeroFilter {
    T process_sample(T x0) {
        auto res = cf.b0 * x0 + cf.b1 * x1;
        x1 = x0;
        return res;
    }

    void reset() { x1 = T(0); }

    OneZeroCoeffs<T> cf;

private:
    T x1 = T(0);
};

template <typename T>
struct OnePoleCoeffs {
    T b0 = T(1), b1 = T(0), a1 = T(0);
};

/// coeffs for a one-pole one zero lowpass filter using the bilinear transform.
/// @param freq the -3dB point of the filter
/// this leads to gain 0 at nyquist.
template <typename T>
auto one_pole_coeffs_lowpass_blt(T freq, double sample_rate) {
    auto alpha = loia::tan(3.14159265358979323846 * freq / sample_rate); // prewarp
    OnePoleCoeffs<T> cf;
    auto n = 1 / (1 + alpha);
    cf.b0 = alpha * n;
    cf.b1 = cf.b0;
    cf.a1 = (alpha - 1) * n;
    return cf;
}

/// coeffs for a one-pole one zero lowpass filter using the bilinear transform.
/// gain 1 at DC, gain 0 at nyquist, one defined point with gain < 1
template <typename T>
auto one_pole_coeffs_lowpass1_point(T freq, T gain_fact, double sample_rate) {
    gain_fact = loia::min(T(0.9999), gain_fact);

    auto cw = loia::cos(6.28318530717958647692 * freq / sample_rate);
    T g2 = gain_fact * gain_fact;
    T root = (T) loia::sqrt((1 - cw * cw) * (1 - g2));

    OnePoleCoeffs<T> cf;
    cf.b0 = -T((gain_fact * root - (1 - cw) * g2) / (2 * g2 - 1 - cw));
    cf.b1 = cf.b0;
    cf.a1 = 2 * cf.b0 - 1;
    return cf;
}

template <typename T>
struct OnePoleFilter {
    T process_sample(T x0) {
        auto res = cf.b0 * x0 + cf.b1 * x1 - cf.a1 * y1_;
        x1 = x0;
        y1_ = res;
        return res;
    }

    void reset() {
        y1_ = T(0);
        x1 = T(0);
    }

    OnePoleCoeffs<T> cf;

private:
    T y1_ = T(0), x1 = T(0);
};
} // namespace muse::audio::fx::reverbfilters

// === reverbmatrices ===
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

export namespace muse::audio::fx { namespace reverb_matrices {
template <int n>
inline void hadamard([[maybe_unused]] const float i[n], [[maybe_unused]] float o[n]) {

    // Hadamard matrix not defined for this size
    LOIA_DEBUG_ASSERT(false);
}

template <>
inline void hadamard<8>(const float i[8], float o[8]) {
    // log2(n)*n adds n muls = 24 adds, 8 muls

    const float fact = 1.f / loia::sqrt(8.f);

    float a[] = {i[7] + i[0], i[6] + i[1], i[5] + i[3], i[2] + i[4]};
    float b[] = {i[7] - i[0], i[6] - i[1], i[5] - i[3], i[2] - i[4]};

    float c[] = {a[0] + a[1], a[2] + a[3], b[0] + b[1], b[2] + b[3]};
    float d[] = {a[0] - a[1], a[2] - a[3], b[0] - b[1], b[2] - b[3]};

    o[0] = fact * (c[0] + c[1]);
    o[1] = fact * (c[2] + c[3]);
    o[2] = fact * (d[0] + d[1]);
    o[3] = fact * (d[2] + d[3]);
    o[4] = fact * (c[0] - c[1]);
    o[5] = fact * (c[2] - c[3]);
    o[6] = fact * (d[0] - d[1]);
    o[7] = fact * (d[2] - d[3]);
}

template <>
inline void hadamard<12>(const float i[12], float o[12]) {
    // adds 12 + 24 + 24 = 60 adds, 12 muls

    // this might seem a bit crazy and it took me 4 attempts to get all signs and numbers right.. I don't have enough
    // autism. The 12x12 hadamard matrix is quite irregular (there exists only one).
    // I grouped operations as simd-friendly as I could.

    const float fact = 1.f / loia::sqrt(12.f);

    float a[] = {i[7] + i[4], i[10] + i[11], i[2] + i[5], i[0] + i[1], i[8] + i[9], i[6] + i[3]};
    float b[] = {i[7] - i[4], i[10] - i[11], i[2] - i[5], i[0] - i[1], i[8] - i[9], i[6] - i[3]};

    float c[] = {a[0] + a[1], a[0] + b[1], b[0] + a[1], b[0] + b[1], a[0] - a[1], a[0] - b[1], b[0] - a[1], b[0] - b[1]};
    float d[] = {a[2] + a[3], a[2] + b[3], b[2] + a[3], b[2] + b[3], a[2] - a[3], a[2] - b[3], b[2] - a[3], b[2] - b[3]};
    float e[] = {a[4] + a[5], a[4] + b[5], b[4] + a[5], b[4] + b[5], a[4] - a[5], a[4] - b[5], b[4] - a[5], b[4] - b[5]};

    o[0] = fact * (c[0] + d[0] + e[0]);
    o[1] = fact * (c[3] + d[1] - e[5]);
    o[2] = fact * (c[7] - d[6] - e[1]);
    o[3] = fact * (c[4] + d[2] + e[6]);
    o[4] = fact * (c[3] - d[3] + e[4]);
    o[5] = fact * (c[7] - d[5] + e[1]);
    o[6] = fact * (c[6] + d[7] - e[6]);
    o[7] = fact * (c[4] - d[2] + e[2]);
    o[8] = fact * (c[1] - d[5] - e[3]);
    o[9] = fact * (c[0] - d[1] - e[5]);
    o[10] = fact * (c[2] + d[6] + e[7]);
    o[11] = fact * (c[5] + d[4] - e[2]);
}

template <>
inline void hadamard<16>(const float i[16], float o[16]) {
    // 16 + 16 + 16 + 16 = 64 adds, 16 muls

    const float fact = 1.f / loia::sqrt(16.f);

    float a[] = {i[10] + i[4], i[0] + i[5], i[15] + i[11], i[12] + i[7], i[2] + i[14], i[1] + i[8], i[3] + i[9], i[13] + i[6]};
    float b[] = {i[10] - i[4], i[0] - i[5], i[15] - i[11], i[12] - i[7], i[2] - i[14], i[1] - i[8], i[3] - i[9], i[13] - i[6]};

    float c[] = {a[0] + a[1], a[2] + a[3], a[4] + a[5], a[6] + a[7], b[0] + b[1], b[2] + b[3], b[4] + b[5], b[6] + b[7]};
    float d[] = {a[0] - a[1], a[2] - a[3], a[4] - a[5], a[6] - a[7], b[0] - b[1], b[2] - b[3], b[4] - b[5], b[6] - b[7]};

    float e[] = {c[0] + c[1], c[2] + c[3], d[0] + d[1], d[2] + d[3], c[4] + c[5], c[6] + c[7], d[4] + d[5], d[6] + d[7]};
    float f[] = {c[0] - c[1], c[2] - c[3], d[0] - d[1], d[2] - d[3], c[4] - c[5], c[6] - c[7], d[4] - d[5], d[6] - d[7]};

    o[0] = fact * (e[0] + e[1]);
    o[1] = fact * (e[2] + e[3]);
    o[2] = fact * (e[4] + e[5]);
    o[3] = fact * (e[6] + e[7]);
    o[4] = fact * (f[0] + f[1]);
    o[5] = fact * (f[2] + f[3]);
    o[6] = fact * (f[4] + f[5]);
    o[7] = fact * (f[6] + f[7]);
    o[8] = fact * (e[0] - e[1]);
    o[9] = fact * (e[2] - e[3]);
    o[10] = fact * (e[4] - e[5]);
    o[11] = fact * (e[6] - e[7]);
    o[12] = fact * (f[0] - f[1]);
    o[13] = fact * (f[2] - f[3]);
    o[14] = fact * (f[4] - f[5]);
    o[15] = fact * (f[6] - f[7]);
}

template <>
inline void hadamard<24>(const float i[24], float o[24]) {
    // 24 + 48 + 48 = 120 adds, 24 muls
    const float fact = 1.f / loia::sqrt(24.f);

    float a[] = {i[11] + i[12], i[23] + i[14], i[4] + i[2],   i[1] + i[22], i[3] + i[19], i[9] + i[0],
                 i[17] + i[7],  i[5] + i[10],  i[21] + i[13], i[6] + i[18], i[8] + i[15], i[20] + i[16]};
    float b[] = {i[11] - i[12], i[23] - i[14], i[4] - i[2],   i[1] - i[22], i[3] - i[19], i[9] - i[0],
                 i[17] - i[7],  i[5] - i[10],  i[21] - i[13], i[6] - i[18], i[8] - i[15], i[20] - i[16]};

    float c[] = {a[0] + a[1], a[0] + b[1], b[0] + a[1], b[0] + b[1], a[0] - a[1], a[0] - b[1], b[0] - a[1], b[0] - b[1]};
    float d[] = {a[2] + a[3], a[2] + b[3], b[2] + a[3], b[2] + b[3], a[2] - a[3], a[2] - b[3], b[2] - a[3], b[2] - b[3]};
    float e[] = {a[4] + a[5], a[4] + b[5], b[4] + a[5], b[4] + b[5], a[4] - a[5], a[4] - b[5], b[4] - a[5], b[4] - b[5]};
    float f[] = {a[6] + a[7], a[6] + b[7], b[6] + a[7], b[6] + b[7], a[6] - a[7], a[6] - b[7], b[6] - a[7], b[6] - b[7]};
    float g[] = {a[8] + a[9], a[8] + b[9], b[8] + a[9], b[8] + b[9], a[8] - a[9], a[8] - b[9], b[8] - a[9], b[8] - b[9]};
    float h[] = {a[10] + a[11], a[10] + b[11], b[10] + a[11], b[10] + b[11], a[10] - a[11], a[10] - b[11], b[10] - a[11], b[10] - b[11]};

    o[0] = fact * (+c[0] + d[0] + e[0] + f[0] + g[0] + h[0]);
    o[1] = fact * (-c[2] - d[5] + e[7] + f[7] + g[3] + h[0]);
    o[2] = fact * (-c[7] - d[1] - e[2] + f[4] + g[5] - h[6]);
    o[3] = fact * (-c[6] - d[0] + e[3] - f[7] - g[7] + h[2]);
    o[4] = fact * (-c[6] + d[6] - e[3] - f[4] - g[4] - h[3]);
    o[5] = fact * (-c[6] + d[4] - e[5] + f[7] + g[7] + h[3]);
    o[6] = fact * (-c[4] + d[1] - e[1] - f[2] + g[4] + h[5]);
    o[7] = fact * (-c[3] + d[0] - e[0] + f[3] - g[7] - h[7]);
    o[8] = fact * (-c[5] + d[0] + e[6] - f[3] - g[4] - h[4]);
    o[9] = fact * (-c[3] - d[6] + e[4] - f[5] + g[7] + h[7]);
    o[10] = fact * (-c[7] + d[2] + e[1] - f[1] - g[2] + h[4]);
    o[11] = fact * (-c[4] - d[3] + e[0] - f[0] + g[3] - h[7]);
    o[12] = fact * (-c[1] + d[3] + e[0] + f[6] - g[3] - h[4]);
    o[13] = fact * (-c[2] + d[5] - e[6] + f[4] - g[5] + h[7]);
    o[14] = fact * (-c[7] - d[7] + e[2] + f[1] - g[1] - h[2]);
    o[15] = fact * (-c[4] - d[4] - e[3] + f[0] - g[0] + h[3]);
    o[16] = fact * (-c[1] + d[7] + e[3] + f[0] + g[6] - h[3]);
    o[17] = fact * (-c[2] + d[4] + e[5] - f[6] + g[4] - h[5]);
    o[18] = fact * (-c[5] - d[7] - e[7] + f[2] + g[1] - h[1]);
    o[19] = fact * (-c[3] - d[4] - e[4] - f[3] + g[0] - h[0]);
    o[20] = fact * (-c[5] + d[7] + e[7] + f[3] + g[0] + h[6]);
    o[21] = fact * (-c[1] - d[2] + e[4] + f[5] - g[6] + h[4]);
    o[22] = fact * (-c[0] + d[3] - e[7] - f[7] + g[2] + h[1]);
    o[23] = fact * (-c[0] - d[3] - e[4] - f[4] - g[3] + h[0]);
}
}} // namespace muse::audio::fx::reverb_matrices

// === smoothgain ===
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

export namespace muse::audio::fx {
/// helper logic to apply gain ramps to blocks of audio
inline void apply_smooth_gain(dsp::SmoothLinearValue<float> &smooth_value, float **s_in, float **s_out, int num_channels, int num_s) {
    if (smooth_value.is_at_target_value()) {
        for (int ch = 0; ch < num_channels; ++ch) {
            vo::constant_multiply(s_in[ch], smooth_value.get_target_value(), s_out[ch], num_s);
        }
    } else {
        for (int i = 0; i < num_s; ++i) {
            for (int ch = 0; ch < num_channels; ++ch) {
                s_out[ch][i] = s_in[ch][i] * smooth_value.get_value();
            }
            smooth_value.tick();
        }
    }
}
} // namespace muse::audio::fx

// === reverbprocessor ===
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

export namespace muse::audio::fx {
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

            inline Parameter() : value_range{0.f, 1.f}, current_value(0.f) {}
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
    loia::Box<Impl> d;

    float late_gain_ = 0.1f;
    float late_gain_correction_ = 1.f;
    float er_to_late_gain_ = 0.f;

    int delays_ = 16;

    AudioFxParams params_;

    loia::Vec<loia::Vec<float>> signal_storage_;
    loia::Vec<float *> signal_ptrs_;
};
} // namespace muse::audio::fx

// === fluidsoundfontparser ===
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

export namespace muse::audio::synth {
struct FluidSoundFontParser {
    static loia::Expected<SoundFontMeta, loia::String> parse_sound_font(loia::StrView path);
};
} // namespace muse::audio::synth

// === soundmapping ===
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

export namespace muse::audio::synth {
struct SoundMappingKey {
    using SubCategories = mpe::SoundSubCategories;

    mpe::SoundId id = mpe::SoundId::UNDEFINED;
    SubCategories sub_categories;

    SoundMappingKey() = default;

    inline SoundMappingKey(const mpe::SoundId sound_id, loia::InitList<mpe::SoundSubCategory> categories)
        : id(sound_id), sub_categories(categories.begin(), categories.end()) {}

    inline SoundMappingKey(const mpe::SoundId sound_id, SubCategories categories) : id(sound_id), sub_categories(loia::move(categories)) {}

    inline bool operator<(const SoundMappingKey &other) const noexcept {
        if (id < other.id) {
            return true;
        }

        if (id > other.id) {
            return false;
        }

        return sub_categories < other.sub_categories;
    }

    bool operator==(const SoundMappingKey &other) const noexcept = default;
};

using ArticulationMapping = loia::FlatMap<mpe::ArticulationType, midi::Program>;
using ProgramMapping = loia::FlatMap<SoundMappingKey, midi::Programs>;

static_assert(loia::is_trivially_copyable_v<ArticulationMapping::value_type>);
static_assert(loia::is_trivially_relocatable_v<ProgramMapping>);

inline const ProgramMapping &mapping_by_category(const mpe::SoundCategory category) {
    static const ProgramMapping keyboards_mappings = [] {
        const ProgramMapping::value_type entries[] = {
            {{mpe::SoundId::CELESTA, {}}, {midi::Program(0, 8)}},
            {{mpe::SoundId::CLAVICHORD, {mpe::SoundSubCategory::BAROQUE}}, {midi::Program(0, 7)}},
            {{mpe::SoundId::CLAVICHORD, {mpe::SoundSubCategory::ELECTRIC}}, {midi::Program(0, 7)}},
            {{mpe::SoundId::ONDES_MARTENOT, {mpe::SoundSubCategory::ELECTRIC}}, {midi::Program(0, 79)}},
            {{mpe::SoundId::HARPSICHORD, {}}, {midi::Program(0, 6)}},
            {{mpe::SoundId::VIRGINAL, {mpe::SoundSubCategory::BAROQUE}}, {midi::Program(0, 6)}},
            {{mpe::SoundId::PIANO, {mpe::SoundSubCategory::ELECTRIC}}, {midi::Program(0, 4)}},
            {{mpe::SoundId::PIANO, {mpe::SoundSubCategory::GRAND}}, {midi::Program(0, 0)}},
            {{mpe::SoundId::PIANO, {mpe::SoundSubCategory::HONKY_TONK}}, {midi::Program(0, 3)}},
            {{mpe::SoundId::PIANO, {}}, {midi::Program(0, 0)}},
            {{mpe::SoundId::PIANO, {mpe::SoundSubCategory::TOY}}, {midi::Program(0, 8)}},
            {{mpe::SoundId::PIANO, {mpe::SoundSubCategory::UPRIGHT}}, {midi::Program(0, 0)}},

            {{mpe::SoundId::ORGAN, {mpe::SoundSubCategory::HAMMOND}}, {midi::Program(0, 16)}},
            {{mpe::SoundId::ORGAN, {}}, {midi::Program(0, 19)}},
            {{mpe::SoundId::ORGAN, {mpe::SoundSubCategory::PERCUSSIVE}}, {midi::Program(0, 17)}},
            {{mpe::SoundId::ORGAN, {mpe::SoundSubCategory::PIPED}}, {midi::Program(0, 19)}},
            {{mpe::SoundId::ORGAN, {mpe::SoundSubCategory::ROTARY}}, {midi::Program(0, 18)}},
            {{mpe::SoundId::ORGAN, {mpe::SoundSubCategory::REED}}, {midi::Program(0, 20)}},

            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::STRING}},
             {midi::Program(0, 50), midi::Program(0, 51)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::BRASS}},
             {midi::Program(0, 62), midi::Program(0, 63)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC}}, {midi::Program(0, 80)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_ATMOSPHERE}}, {midi::Program(0, 99)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_BRIGHTNESS}}, {midi::Program(0, 100)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_CRYSTAL}}, {midi::Program(0, 98)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_ECHOES}}, {midi::Program(0, 102)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_GOBLINS}}, {midi::Program(0, 101)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_RAIN}}, {midi::Program(0, 96)}},
            {{mpe::SoundId::SYNTHESIZER,
              {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_ATMOSPHERE, mpe::SoundSubCategory::FX_BRIGHTNESS,
               mpe::SoundSubCategory::FX_CRYSTAL, mpe::SoundSubCategory::FX_ECHOES, mpe::SoundSubCategory::FX_GOBLINS,
               mpe::SoundSubCategory::FX_RAIN}},
             {midi::Program(0, 80), midi::Program(0, 99), midi::Program(0, 100), midi::Program(0, 98), midi::Program(0, 102),
              midi::Program(0, 101), midi::Program(0, 96)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::SINE_WAVE}}, {midi::Program(8, 80)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::SQUARE_WAVE}}, {midi::Program(0, 80)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::SAWTOOTH_WAVE}}, {midi::Program(0, 81)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::NEW_AGE}}, {midi::Program(0, 88)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::PAD}}, {midi::Program(0, 88)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::WARM}}, {midi::Program(0, 89)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::POLYSYNTH}}, {midi::Program(0, 90)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::CHOIR}}, {midi::Program(0, 91)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::METALLIC}}, {midi::Program(0, 93)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::HALO}}, {midi::Program(0, 94)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::SWEEP}}, {midi::Program(0, 95)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_SOUND_TRACK}}, {midi::Program(0, 97)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FX_SCI_FI}}, {midi::Program(0, 103)}},
        };
        return ProgramMapping::from_span(entries);
    }();

    static const ProgramMapping strings_mappings = [] {
        const ProgramMapping::value_type entries[] = {
            {{mpe::SoundId::HARP, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 46)}},

            {{mpe::SoundId::GUITAR,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::NYLON, mpe::SoundSubCategory::SOPRANO,
               mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 24)}},
            {{mpe::SoundId::GUITAR,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::NYLON, mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 24)}},
            {{mpe::SoundId::GUITAR,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::NYLON, mpe::SoundSubCategory::BARITONE,
               mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 24)}},
            {{mpe::SoundId::GUITAR,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::NYLON, mpe::SoundSubCategory::CONTRA,
               mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 24)}},

            {{mpe::SoundId::GUITAR, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 27)}},

            {{mpe::SoundId::GUITAR, {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 25)}},

            {{mpe::SoundId::GUITAR,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::TWELVE_STRING,
               mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(8, 25)}},

            {{mpe::SoundId::GUITAR,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::PEDAL, mpe::SoundSubCategory::STEEL,
               mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 25)}},

            {{mpe::SoundId::GUITAR, {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},

            {{mpe::SoundId::GUITAR, {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::NYLON, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 24)}},

            {{mpe::SoundId::BASS_GUITAR, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 33)}},
            {{mpe::SoundId::BASS_GUITAR, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 33)}},
            {{mpe::SoundId::BASS_GUITAR,
              {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::FRETLESS, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 35)}},
            {{mpe::SoundId::BASS_GUITAR, {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 32)}},

            {{mpe::SoundId::BANJO, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 105)}},
            {{mpe::SoundId::BANJO, {mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 105)}},
            {{mpe::SoundId::BANJO, {mpe::SoundSubCategory::IRISH, mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 105)}},

            {{mpe::SoundId::UKULELE, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 24)}},
            {{mpe::SoundId::UKULELE, {mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 24)}},
            {{mpe::SoundId::UKULELE, {mpe::SoundSubCategory::BARITONE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 24)}},

            {{mpe::SoundId::MANDOLIN, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(16, 25)}},
            {{mpe::SoundId::MANDOLIN,
              {
                  mpe::SoundSubCategory::ALTO,
                  mpe::SoundSubCategory::PLUCKED,
              }},
             {midi::Program(16, 25)}},
            {{mpe::SoundId::MANDOLIN, {mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(16, 25)}},
            {{mpe::SoundId::MANDOLIN, {mpe::SoundSubCategory::OCTAVE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(16, 25)}},

            {{mpe::SoundId::MTN_DULCIMER, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 25)}},
            {{mpe::SoundId::MTN_DULCIMER, {mpe::SoundSubCategory::BARITONE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(16, 25)}},
            {{mpe::SoundId::MTN_DULCIMER, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(16, 25)}},

            {{mpe::SoundId::CAVAQUINHO, {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 25)}},

            {{mpe::SoundId::LUTE, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},
            {{mpe::SoundId::LUTE, {mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},
            {{mpe::SoundId::LUTE, {mpe::SoundSubCategory::BAROQUE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},
            {{mpe::SoundId::LUTE, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},
            {{mpe::SoundId::LUTE, {mpe::SoundSubCategory::GREEK, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},

            {{mpe::SoundId::THEORBO, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},

            {{mpe::SoundId::BALALAIKA, {mpe::SoundSubCategory::PRIMA, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 107)}},
            {{mpe::SoundId::BALALAIKA, {mpe::SoundSubCategory::PICCOLO, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 107)}},
            {{mpe::SoundId::BALALAIKA, {mpe::SoundSubCategory::PRIMA, mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(8, 107)}},
            {{mpe::SoundId::BALALAIKA,
              {
                  mpe::SoundSubCategory::PRIMA,
                  mpe::SoundSubCategory::BASS,
                  mpe::SoundSubCategory::PLUCKED,
              }},
             {midi::Program(8, 107)}},
            {{mpe::SoundId::BALALAIKA,
              {
                  mpe::SoundSubCategory::PRIMA,
                  mpe::SoundSubCategory::CONTRA_BASS,
                  mpe::SoundSubCategory::PLUCKED,
              }},
             {midi::Program(8, 107)}},
            {{mpe::SoundId::BALALAIKA,
              {
                  mpe::SoundSubCategory::SECUNDA,
                  mpe::SoundSubCategory::PLUCKED,
              }},
             {midi::Program(8, 107)}},

            {{mpe::SoundId::GUZHENG, {mpe::SoundSubCategory::CHINESE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 107)}},
            {{mpe::SoundId::GUQIN, {mpe::SoundSubCategory::CHINESE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 107)}},
            {{mpe::SoundId::PIPA, {mpe::SoundSubCategory::CHINESE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 106)}},
            {{mpe::SoundId::YANGQIN, {mpe::SoundSubCategory::CHINESE}}, {midi::Program(0, 15)}},
            {{mpe::SoundId::KOTO, {mpe::SoundSubCategory::JAPANESE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 107)}},
            {{mpe::SoundId::GAYAGEUM, {mpe::SoundSubCategory::KOREAN, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 107)}},
            {{mpe::SoundId::OUD, {mpe::SoundSubCategory::AFRICAN, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(8, 25)}},
            {{mpe::SoundId::SHAMISEN, {mpe::SoundSubCategory::JAPANESE, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 106)}},
            {{mpe::SoundId::SITAR, {mpe::SoundSubCategory::INDIAN, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 104)}},
            {{mpe::SoundId::PRIM,
              {
                  mpe::SoundSubCategory::PLUCKED,
              }},
             {midi::Program(0, 24)}},
            {{mpe::SoundId::BRAC, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},
            {{mpe::SoundId::BUGARIJA, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},
            {{mpe::SoundId::BERDA, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 32)}},
            {{mpe::SoundId::CELO, {mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},
            {{mpe::SoundId::BANDURRIA, {mpe::SoundSubCategory::SPANISH, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},
            {{mpe::SoundId::LAUD, {mpe::SoundSubCategory::SPANISH, mpe::SoundSubCategory::PLUCKED}}, {midi::Program(0, 24)}},

            {{mpe::SoundId::STRINGS_GROUP, {}}, {midi::Program(0, 48)}},
            {{mpe::SoundId::CONTRABASS, {mpe::SoundSubCategory::ORCHESTRAL}}, {midi::Program(0, 43)}},
            {{mpe::SoundId::CONTRABASS, {mpe::SoundSubCategory::ORCHESTRAL, mpe::SoundSubCategory::SECTION}}, {midi::Program(50, 48)}},
            {{mpe::SoundId::VIOLIN, {mpe::SoundSubCategory::ORCHESTRAL}}, {midi::Program(0, 40)}},
            {{mpe::SoundId::VIOLIN, {mpe::SoundSubCategory::ORCHESTRAL, mpe::SoundSubCategory::SECTION}}, {midi::Program(20, 48)}},
            {{mpe::SoundId::VIOLA, {mpe::SoundSubCategory::ORCHESTRAL}}, {midi::Program(0, 41)}},
            {{mpe::SoundId::VIOLA, {mpe::SoundSubCategory::ORCHESTRAL, mpe::SoundSubCategory::SECTION}}, {midi::Program(30, 48)}},
            {{mpe::SoundId::VIOLONCELLO, {mpe::SoundSubCategory::ORCHESTRAL}}, {midi::Program(0, 42)}},
            {{mpe::SoundId::VIOLONCELLO, {mpe::SoundSubCategory::ORCHESTRAL, mpe::SoundSubCategory::SECTION}}, {midi::Program(40, 48)}},

            {{mpe::SoundId::VIOL, {}}, {midi::Program(0, 40)}},
            {{mpe::SoundId::VIOL, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 41)}},
            {{mpe::SoundId::PARDESSUS_VIOL, {}}, {midi::Program(0, 40)}},
            {{mpe::SoundId::VIOL, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 41)}},
            {{mpe::SoundId::VIOL, {mpe::SoundSubCategory::BARITONE}}, {midi::Program(0, 42)}},
            {{mpe::SoundId::VIOLA_DA_GAMBA, {}}, {midi::Program(0, 42)}},
            {{mpe::SoundId::VIOLONE, {}}, {midi::Program(0, 43)}},

            {{mpe::SoundId::OCTOBASS, {}}, {midi::Program(0, 43)}},
            {{mpe::SoundId::TIMPLE_CANARIO,
              {mpe::SoundSubCategory::ACOUSTIC, mpe::SoundSubCategory::NYLON, mpe::SoundSubCategory::SPANISH,
               mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 24)}},

            {{mpe::SoundId::ERHU, {mpe::SoundSubCategory::CHINESE}}, {midi::Program(0, 110)}},
            {{mpe::SoundId::NYCKELHARPA, {mpe::SoundSubCategory::SWEDISH}}, {midi::Program(0, 41)}},
            {{mpe::SoundId::AJAENG, {mpe::SoundSubCategory::KOREAN}}, {midi::Program(0, 110)}},

            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::PLUCKED}},
             {midi::Program(0, 38)}},
            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::BOWED}}, {midi::Program(0, 92)}},
        };
        return ProgramMapping::from_span(entries);
    }();

    static const ProgramMapping winds_mappings = [] {
        const ProgramMapping::value_type entries[] = {
            {{mpe::SoundId::WINDS_GROUP, {}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::PICCOLO, {}}, {midi::Program(0, 72)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::TREBLE}}, {midi::Program(0, 72)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::CONTRA_ALTO}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::SUB_CONTRA_ALTO}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::DOUBLE_CONTRA_BASS}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::HYPER_BASS}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {mpe::SoundSubCategory::IRISH}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::FLUTE, {}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::TRAVERSO, {mpe::SoundSubCategory::BAROQUE}}, {midi::Program(0, 73)}},
            {{mpe::SoundId::DANSO, {}}, {midi::Program(0, 76)}},
            {{mpe::SoundId::DAEGEUM, {mpe::SoundSubCategory::KOREAN}}, {midi::Program(0, 73)}},

            {{mpe::SoundId::DIZI, {mpe::SoundSubCategory::CHINESE}}, {midi::Program(0, 72)}},

            {{mpe::SoundId::SHAKUHACHI, {mpe::SoundSubCategory::JAPANESE}}, {midi::Program(0, 77)}},
            {{mpe::SoundId::HICHIRIKI, {mpe::SoundSubCategory::JAPANESE}}, {midi::Program(0, 68)}},
            {{mpe::SoundId::FIFE, {}}, {midi::Program(0, 72)}},

            {{mpe::SoundId::WHISTLE, {mpe::SoundSubCategory::TIN}}, {midi::Program(0, 78)}},
            {{mpe::SoundId::WHISTLE, {mpe::SoundSubCategory::SLIDE}}, {midi::Program(0, 79)}},

            {{mpe::SoundId::FLAGEOLET, {}}, {midi::Program(0, 78)}},

            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::GARKLEIN}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::GREAT_BASS}}, {midi::Program(0, 74)}},
            {{mpe::SoundId::RECORDER, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 74)}},

            {{mpe::SoundId::OCARINA, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 79)}},
            {{mpe::SoundId::OCARINA, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 79)}},
            {{mpe::SoundId::OCARINA, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 79)}},

            {{mpe::SoundId::GEMSHORN, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 79)}},
            {{mpe::SoundId::GEMSHORN, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 79)}},
            {{mpe::SoundId::GEMSHORN, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 79)}},
            {{mpe::SoundId::GEMSHORN, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 79)}},

            {{mpe::SoundId::THEREMIN, {mpe::SoundSubCategory::ELECTRIC}}, {midi::Program(0, 79)}},

            {{mpe::SoundId::PAN_FLUTE, {}}, {midi::Program(0, 75)}},

            {{mpe::SoundId::QUENA, {}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::DULZAINA, {mpe::SoundSubCategory::CASTILIAN}}, {midi::Program(0, 68)}},

            {{mpe::SoundId::HECKELPHONE, {}}, {midi::Program(0, 68)}},
            {{mpe::SoundId::OBOE, {mpe::SoundSubCategory::BAROQUE}}, {midi::Program(0, 69)}},
            {{mpe::SoundId::OBOE, {}}, {midi::Program(0, 68)}},
            {{mpe::SoundId::OBOE, {mpe::SoundSubCategory::ENGLISH}}, {midi::Program(0, 69)}},
            {{mpe::SoundId::OBOE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 68)}},
            {{mpe::SoundId::LUPOPHONE, {}}, {midi::Program(0, 68)}},

            {{mpe::SoundId::SHAWM, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SHAWM, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SHAWM, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SHAWM, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SHAWM, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SHAWM, {mpe::SoundSubCategory::GREAT_BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::CROMORNE, {mpe::SoundSubCategory::FRENCH, mpe::SoundSubCategory::BAROQUE, mpe::SoundSubCategory::REED}},
             {midi::Program(0, 67)}},

            {{mpe::SoundId::CRUMHORN, {}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CRUMHORN, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CRUMHORN, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CRUMHORN, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CRUMHORN, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CRUMHORN, {mpe::SoundSubCategory::GREAT_BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::CORNAMUSE, {}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CORNAMUSE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CORNAMUSE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CORNAMUSE, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CORNAMUSE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::KELHORN, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::KELHORN, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::KELHORN, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::KELHORN, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::KELHORN, {mpe::SoundSubCategory::GREAT_BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::RAUSCHPFEIFE, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::RAUSCHPFEIFE, {}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::RAUSCHPFEIFE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::DUDUK, {mpe::SoundSubCategory::ARMENIAN}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::DUDUK, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::ARMENIAN}}, {midi::Program(0, 71)}},

            {{mpe::SoundId::SHENAI, {mpe::SoundSubCategory::INDIAN}}, {midi::Program(0, 111)}},

            {{mpe::SoundId::CLARINET, {}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::SOPRANINO, mpe::SoundSubCategory::IN_E_FLAT}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::SOPRANO, mpe::SoundSubCategory::IN_B_FLAT}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::IN_B_FLAT}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::CONTRA_ALTO}}, {midi::Program(0, 71)}},
            {{mpe::SoundId::CLARINET, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 71)}},

            {{mpe::SoundId::CHALUMEAU, {}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CHALUMEAU, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CHALUMEAU, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CHALUMEAU, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CHALUMEAU, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::CHALUMEAU, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::XAPHOON, {}}, {midi::Program(0, 71)}},

            {{mpe::SoundId::TAROGATO, {mpe::SoundSubCategory::HUNGARIAN, mpe::SoundSubCategory::ROMANIAN}}, {midi::Program(0, 69)}},

            {{mpe::SoundId::OCTAVIN, {}}, {midi::Program(0, 69)}},

            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::SOPRANISSIMO}}, {midi::Program(0, 64)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 64)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 64)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::MEZZO_SOPRANO}}, {midi::Program(0, 65)}},
            {{mpe::SoundId::HECKELPHONE_CLARINET, {}}, {midi::Program(0, 68)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 65)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::MELODY}}, {midi::Program(0, 66)}},
            {{mpe::SoundId::SAXOPHONE, {}}, {midi::Program(0, 66)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 66)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::BARITONE}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SAXOPHONE, {mpe::SoundSubCategory::SUB_CONTRA_BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::BASSOON, {}}, {midi::Program(0, 70)}},
            {{mpe::SoundId::CONTRABASSOON, {}}, {midi::Program(0, 70)}},
            {{mpe::SoundId::CONTRABASSOON, {mpe::SoundSubCategory::REED}}, {midi::Program(0, 70)}},
            {{mpe::SoundId::DULCIAN, {}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::RACKETT, {}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::SOPRANINO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::BARITONE}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 67)}},
            {{mpe::SoundId::SARRUSOPHONE, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 67)}},

            {{mpe::SoundId::BAGPIPE, {}}, {midi::Program(0, 109)}},
            {{mpe::SoundId::ACCORDION, {}}, {midi::Program(0, 21)}},
            {{mpe::SoundId::BANDONEON, {}}, {midi::Program(0, 23)}},
            {{mpe::SoundId::CONCERTINA, {}}, {midi::Program(0, 21)}},

            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::DIATONIC}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::CHROMATIC}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::CHROMATIC, mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::CHROMATIC}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::HUANG}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::HOHNER}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::HUANG}}, {midi::Program(0, 22)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 22)}},

            {{mpe::SoundId::MELODICA, {}}, {midi::Program(0, 22)}},

            {{mpe::SoundId::SHO, {mpe::SoundSubCategory::JAPANESE}}, {midi::Program(0, 20)}},
            {{mpe::SoundId::SHENG, {}}, {midi::Program(0, 20)}},
            {{mpe::SoundId::SHENG, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 20)}},
            {{mpe::SoundId::SHENG, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 20)}},
            {{mpe::SoundId::SHENG, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 20)}},
            {{mpe::SoundId::SHENG, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 20)}},

            {{mpe::SoundId::BRASS_GROUP, {}}, {midi::Program(0, 61)}},

            {{mpe::SoundId::HORN, {}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_A}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_A_FLAT}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_G}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_E}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_E_FLAT}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_D}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::IN_C}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::FRENCH, mpe::SoundSubCategory::IN_F}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::IN_C}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::IN_B_FLAT}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::IN_B_FLAT}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::IN_C}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::VIENNA}}, {midi::Program(0, 60), midi::Program(0, 59)}},

            {{mpe::SoundId::TUBA, {mpe::SoundSubCategory::WAGNER}}, {midi::Program(0, 56)}},

            {{mpe::SoundId::CORNET, {}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::CORNET, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 56), midi::Program(0, 59)}},

            {{mpe::SoundId::SAXHORN, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::BARITONE}}, {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::BARITONE, mpe::SoundSubCategory::TREBLE}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN,
              {mpe::SoundSubCategory::CENTRAL_EUROPEAN, mpe::SoundSubCategory::BARITONE, mpe::SoundSubCategory::TREBLE}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::HORN, {mpe::SoundSubCategory::BARITONE, mpe::SoundSubCategory::CENTRAL_EUROPEAN}},
             {midi::Program(0, 60), midi::Program(0, 59)}},
            {{mpe::SoundId::POSTHORN, {}}, {midi::Program(0, 60), midi::Program(0, 59)}},

            {{mpe::SoundId::TRUMPET, {}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::TRUMPET, {mpe::SoundSubCategory::PICCOLO}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::TRUMPET, {mpe::SoundSubCategory::POCKET}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::TRUMPET, {mpe::SoundSubCategory::SLIDE}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::TRUMPET, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::TRUMPET, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::TRUMPET, {mpe::SoundSubCategory::BAROQUE}}, {midi::Program(0, 56), midi::Program(0, 59)}},

            {{mpe::SoundId::EUPHONIUM_BUGLE, {}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::MELLOPHONE_BUGLE, {}}, {midi::Program(0, 57)}},

            {{mpe::SoundId::BUGLE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::BUGLE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::BUGLE, {mpe::SoundSubCategory::BARITONE}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::BUGLE, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 58)}},

            {{mpe::SoundId::FISCORN, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 56), midi::Program(0, 59)}},

            {{mpe::SoundId::FLUGELHORN, {}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::KUHLOHORN, {}}, {midi::Program(0, 56), midi::Program(0, 59)}},

            {{mpe::SoundId::OPHICLEIDE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::OPHICLEIDE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::OPHICLEIDE, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 58)}},

            {{mpe::SoundId::CORNETTINO, {}}, {midi::Program(0, 56)}},

            {{mpe::SoundId::CORNETT, {}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::CORNETT, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::CORNETT, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::CORNETT, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 56)}},

            {{mpe::SoundId::SERPENT, {}}, {midi::Program(0, 56)}},

            {{mpe::SoundId::TROMBONE, {}}, {midi::Program(0, 57), midi::Program(0, 59)}},
            {{mpe::SoundId::TROMBONE, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 57), midi::Program(0, 59)}},
            {{mpe::SoundId::TROMBONE, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 57), midi::Program(0, 59)}},
            {{mpe::SoundId::TROMBONE, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 57), midi::Program(0, 59)}},
            {{mpe::SoundId::TROMBONE, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 57), midi::Program(0, 59)}},
            {{mpe::SoundId::TROMBONE, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 57), midi::Program(0, 59)}},
            {{mpe::SoundId::TROMBONE, {mpe::SoundSubCategory::TREBLE}}, {midi::Program(0, 56), midi::Program(0, 59)}},

            {{mpe::SoundId::CIMBASSO, {}}, {midi::Program(0, 57)}},

            {{mpe::SoundId::SACKBUT, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 57)}},
            {{mpe::SoundId::SACKBUT, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 57)}},
            {{mpe::SoundId::SACKBUT, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 57)}},

            {{mpe::SoundId::EUPHONIUM, {}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::EUPHONIUM, {mpe::SoundSubCategory::TREBLE}}, {midi::Program(0, 58)}},

            {{mpe::SoundId::TUBA, {}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::TUBA, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::TUBA, {mpe::SoundSubCategory::TREBLE, mpe::SoundSubCategory::BASS}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::TUBA, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::TUBA, {mpe::SoundSubCategory::TREBLE}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::TUBA, {mpe::SoundSubCategory::SUB_CONTRA_BASS}}, {midi::Program(0, 58)}},

            {{mpe::SoundId::SOUSAPHONE, {}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::SOUSAPHONE, {mpe::SoundSubCategory::TREBLE}}, {midi::Program(0, 58)}},
            {{mpe::SoundId::HELICON, {}}, {midi::Program(0, 58)}},

            {{mpe::SoundId::CONCH, {}}, {midi::Program(0, 60)}},

            {{mpe::SoundId::HORAGAI, {mpe::SoundSubCategory::JAPANESE}}, {midi::Program(0, 60)}},

            {{mpe::SoundId::ALPHORN, {mpe::SoundSubCategory::ALPINE}}, {midi::Program(0, 60)}},
            {{mpe::SoundId::RAG_DUNG, {mpe::SoundSubCategory::TIBETAN}}, {midi::Program(0, 56), midi::Program(0, 59)}},
            {{mpe::SoundId::DIDGERIDOO, {mpe::SoundSubCategory::AUSTRALIAN}}, {midi::Program(0, 57)}},
            {{mpe::SoundId::SHOFAR, {}}, {midi::Program(0, 60)}},
            {{mpe::SoundId::VUVUZELA, {}}, {midi::Program(0, 56)}},
            {{mpe::SoundId::KLAXON_HORNS, {}}, {midi::Program(0, 84)}},
            {{mpe::SoundId::KAZOO, {}}, {midi::Program(0, 85)}},
        };
        return ProgramMapping::from_span(entries);
    }();

    static const ProgramMapping percussion_mappings = [] {
        const ProgramMapping::value_type entries[] = {
            {{mpe::SoundId::TIMPANI, {}}, {midi::Program(0, 47)}},
            {{mpe::SoundId::ROTO_TOMS, {}}, {midi::Program(0, 117)}},
            {{mpe::SoundId::TUBAPHONE, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 12)}},

            {{mpe::SoundId::STEEL_DRUMS, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::SOPRANO}},
             {midi::Program(0, 114)}},
            {{mpe::SoundId::STEEL_DRUMS, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::ALTO}},
             {midi::Program(0, 114)}},
            {{mpe::SoundId::STEEL_DRUMS, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::TENOR}},
             {midi::Program(0, 114)}},
            {{mpe::SoundId::STEEL_DRUMS, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL}}, {midi::Program(0, 114)}},
            {{mpe::SoundId::STEEL_DRUMS, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::FOUR_PIECE}},
             {midi::Program(0, 114)}},
            {{mpe::SoundId::STEEL_DRUMS,
              {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::TENOR, mpe::SoundSubCategory::BASS}},
             {midi::Program(0, 114)}},
            {{mpe::SoundId::STEEL_DRUMS, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::STEEL, mpe::SoundSubCategory::BASS}},
             {midi::Program(0, 114)}},

            {{mpe::SoundId::VIBRAPHONE, {}}, {midi::Program(0, 11)}},
            {{mpe::SoundId::DULCIMER, {}}, {midi::Program(0, 15)}},
            {{mpe::SoundId::CIMBALOM, {}}, {midi::Program(0, 15)}},

            {{mpe::SoundId::XYLOMARIMBA, {}}, {midi::Program(0, 12)}},
            {{mpe::SoundId::MARIMBA, {}}, {midi::Program(0, 12)}},
            {{mpe::SoundId::MARIMBA, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 12)}},
            {{mpe::SoundId::MARIMBA, {mpe::SoundSubCategory::CONTRA_BASS}}, {midi::Program(0, 12)}},

            {{mpe::SoundId::CROTALES, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 10)}},

            {{mpe::SoundId::CARILLON, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 14)}},
            {{mpe::SoundId::GONG, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 14)}},
            {{mpe::SoundId::GONG, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::WIND}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::GONG, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::OPERA}}, {midi::Program(0, 14)}},

            {{mpe::SoundId::GLOCKENSPIEL, {}}, {midi::Program(0, 9)}},
            {{mpe::SoundId::GLOCKENSPIEL, {mpe::SoundSubCategory::SOPRANO, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 9)}},
            {{mpe::SoundId::GLOCKENSPIEL, {mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 9)}},

            {{mpe::SoundId::METALLOPHONE, {mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 11)}},
            {{mpe::SoundId::METALLOPHONE, {mpe::SoundSubCategory::SOPRANO, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 11)}},
            {{mpe::SoundId::METALLOPHONE, {mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 11)}},
            {{mpe::SoundId::METALLOPHONE, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 11)}},

            {{mpe::SoundId::XYLOPHONE, {}}, {midi::Program(0, 13)}},
            {{mpe::SoundId::XYLOPHONE, {mpe::SoundSubCategory::SOPRANO, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 13)}},
            {{mpe::SoundId::XYLOPHONE, {mpe::SoundSubCategory::ALTO, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 13)}},
            {{mpe::SoundId::XYLOPHONE, {mpe::SoundSubCategory::BASS, mpe::SoundSubCategory::ORFF}}, {midi::Program(0, 12)}},

            {{mpe::SoundId::FLEXATONE, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 14)}},

            {{mpe::SoundId::MUSICAL_SAW, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 92)}},

            {{mpe::SoundId::MUSICAL_GLASSES, {mpe::SoundSubCategory::GLASS}}, {midi::Program(0, 93)}},
            {{mpe::SoundId::HARMONICA, {mpe::SoundSubCategory::GLASS}}, {midi::Program(0, 92)}},

            {{mpe::SoundId::KALIMBA, {}}, {midi::Program(0, 108)}},
            {{mpe::SoundId::KALIMBA, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 108)}},
            {{mpe::SoundId::KALIMBA, {mpe::SoundSubCategory::TREBLE}}, {midi::Program(0, 108)}},
            {{mpe::SoundId::KALIMBA, {mpe::SoundSubCategory::METAL}}, {midi::Program(0, 108)}},

            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::BRAKE}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BONGOS, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::TOM_TOMS, {mpe::SoundSubCategory::CHINESE}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::TOM_TOMS, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::KO_TSUZUMI, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::O_TSUZUMI, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::KAKKO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SHIME_DAIKO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::MIYA_DAIKO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::TSURI_DAIKO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::OKEDO_DAIKO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::KANE, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SHOKO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::JANGGU, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::BUK, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SAMUL_BUK, {mpe::SoundSubCategory::KOREAN}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SAMUL_JANGGU, {mpe::SoundSubCategory::KOREAN}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SANJO_JANGGU, {mpe::SoundSubCategory::KOREAN}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SORI_BUK, {mpe::SoundSubCategory::KOREAN}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::SOGO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::KKWAENGGWARI, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::JING, {}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::CONGA, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::XIAOGU, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::BANGU, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DAGU, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DALUO, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::XIAOLUO, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BAN, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DABO, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::NAOBO, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BANGZI, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DJEMBE, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DOUMBEK, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::CUICA, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CAJON, {}}, {midi::Program(128, 40)}},

            {{mpe::SoundId::DRUMSET, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::DRUMSET, {mpe::SoundSubCategory::FOUR_PIECE}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::DRUMSET, {mpe::SoundSubCategory::FIVE_PIECE}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::DRUMSET, {mpe::SoundSubCategory::ORCHESTRAL}}, {midi::Program(128, 48)}},

            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::BASS}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::SNARE}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::MILITARY}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::FRAME}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::SNARE, mpe::SoundSubCategory::PICCOLO}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::SLIT}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::TABLAS, {mpe::SoundSubCategory::INDIAN}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::TIMBALES, {}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::ANVIL, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::BELL_TREE, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::GONG, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::BOWL}}, {midi::Program(0, 11)}},
            {{mpe::SoundId::CHAIN, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::BELL, {mpe::SoundSubCategory::HAND}}, {midi::Program(0, 112)}},
            {{mpe::SoundId::CHIMES, {mpe::SoundSubCategory::HAND}}, {midi::Program(0, 112)}},
            {{mpe::SoundId::BELL, {mpe::SoundSubCategory::PLATE, mpe::SoundSubCategory::METAL}}, {midi::Program(0, 11)}},
            {{mpe::SoundId::BELL, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BELL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::COW}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BELL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::AGOGO}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BELL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::SLEIGH}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::CRASH}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::FINGER}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::CHINA}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::SPLASH}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::RIDE}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::HI_HAT, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::PIPE, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::IRON}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::MARK_TREE, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CASTANET, {mpe::SoundSubCategory::WOODEN}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CASTANET, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 48)}},

            {{mpe::SoundId::CHIMES, {}}, {midi::Program(0, 14)}},
            {{mpe::SoundId::CHIMES, {mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::WIND}}, {midi::Program(0, 14)}},
            {{mpe::SoundId::CHIMES, {mpe::SoundSubCategory::WOODEN, mpe::SoundSubCategory::WIND}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CHIMES, {mpe::SoundSubCategory::GLASS, mpe::SoundSubCategory::WIND}}, {midi::Program(0, 14)}},
            {{mpe::SoundId::CHIMES, {mpe::SoundSubCategory::SHELL, mpe::SoundSubCategory::WIND}}, {midi::Program(0, 14)}},

            {{mpe::SoundId::TAM_TAM, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::THUNDERSHEET, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::TRIANGLE, {mpe::SoundSubCategory::METAL}}, {midi::Program(128, 48)}},

            {{mpe::SoundId::CLAVES, {mpe::SoundSubCategory::WOODEN}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::GUIRO, {mpe::SoundSubCategory::WOODEN}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::BLOCK, {mpe::SoundSubCategory::WOODEN, mpe::SoundSubCategory::TEMPLE}}, {midi::Program(1, 115)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::WOODEN, mpe::SoundSubCategory::LOG}}, {midi::Program(1, 115)}},
            {{mpe::SoundId::BLOCK, {mpe::SoundSubCategory::WOODEN}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::BLOCK, {mpe::SoundSubCategory::SANDPAPER}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::CABASA, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::MARACA, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::QUIJADA, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::RATCHET, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::SHAKER, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::SHEKERE, {}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::STONES, {}}, {midi::Program(0, 13)}},
            {{mpe::SoundId::TAMBOURINE, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::TUBO, {}}, {midi::Program(128, 48)}},
            {{mpe::SoundId::VIBRASLAP, {}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::WHIP, {}}, {midi::Program(128, 56)}},
            {{mpe::SoundId::CANNON, {}}, {midi::Program(0, 127)}},
            {{mpe::SoundId::BIRD_CALL, {}}, {midi::Program(0, 123)}},
            {{mpe::SoundId::DRUM,
              {
                  mpe::SoundSubCategory::OCEAN,
              }},
             {midi::Program(0, 122)}},

            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::MARCHING, mpe::SoundSubCategory::SNARE}}, {midi::Program(128, 56)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::MARCHING, mpe::SoundSubCategory::SNARE, mpe::SoundSubCategory::TENOR}},
             {midi::Program(128, 96)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::SHOW_STYLE, mpe::SoundSubCategory::SNARE, mpe::SoundSubCategory::TENOR}},
             {midi::Program(128, 0)}},
            {{mpe::SoundId::DRUM, {mpe::SoundSubCategory::MARCHING, mpe::SoundSubCategory::SNARE, mpe::SoundSubCategory::BASS}},
             {midi::Program(128, 59)}},

            {{mpe::SoundId::CYMBAL, {mpe::SoundSubCategory::MARCHING, mpe::SoundSubCategory::METAL, mpe::SoundSubCategory::CRASH}},
             {midi::Program(128, 58)}},

            {{mpe::SoundId::SNAP, {mpe::SoundSubCategory::FINGER}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::CLAP, {mpe::SoundSubCategory::HAND}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::SLAP, {mpe::SoundSubCategory::HAND}}, {midi::Program(128, 0)}},
            {{mpe::SoundId::STAMP, {mpe::SoundSubCategory::FOOT}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::TAIKO, {}}, {midi::Program(128, 0)}},

            {{mpe::SoundId::SYNTHESIZER, {mpe::SoundSubCategory::ELECTRIC, mpe::SoundSubCategory::PERCUSSIVE}}, {midi::Program(128, 0)}},
        };
        return ProgramMapping::from_span(entries);
    }();

    static const ProgramMapping voice_mappings = [] {
        const ProgramMapping::value_type entries[] = {
            {{mpe::SoundId::CHOIR, {}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::SOPRANO, mpe::SoundSubCategory::BOY}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::SOPRANO}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::MEZZO_SOPRANO}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::COUNTER_TENOR}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::ALTO}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::CONTRA_ALTO}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::TENOR}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::BARITONE}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::BASS}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::FEMALE}}, {midi::Program(0, 52)}},
            {{mpe::SoundId::CHOIR, {mpe::SoundSubCategory::MALE}}, {midi::Program(0, 52)}},
        };
        return ProgramMapping::from_span(entries);
    }();

    switch (category) {
        case mpe::SoundCategory::KEYBOARDS: return keyboards_mappings;
        case mpe::SoundCategory::STRINGS: return strings_mappings;
        case mpe::SoundCategory::WINDS: return winds_mappings;
        case mpe::SoundCategory::PERCUSSIONS: return percussion_mappings;
        case mpe::SoundCategory::VOICES: return voice_mappings;
        default: static const ProgramMapping empty; return empty;
    }
}

inline const midi::Programs &find_programs(const mpe::PlaybackSetupData &setup_data) {
    const ProgramMapping &mapping = mapping_by_category(setup_data.category);

    SoundMappingKey::SubCategories sub_category_set;
    for (const loia::String &sub_category : setup_data.sub_categories) {
        const mpe::SoundSubCategory cat = mpe::sound_sub_category_from_string(sub_category);
        if (cat != mpe::SoundSubCategory::PRIMARY && cat != mpe::SoundSubCategory::SECONDARY) {
            sub_category_set.insert(cat);
        }
    }

    mpe::SoundId sound_id = setup_data.sound_id();
    auto search = mapping.find({sound_id, loia::move(sub_category_set)});

    if (search != mapping.cend()) {
        return search->second;
    }

    static const midi::Programs fallback{midi::Program(0, 0)};
    return fallback;
}

inline const ArticulationMapping &articulation_sounds(const mpe::PlaybackSetupData &setup_data) {
    static const ArticulationMapping electric_guitar = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::JAZZ_TONE, midi::Program(0, 26)},  {mpe::ArticulationType::PALM_MUTE, midi::Program(0, 28)},
            {mpe::ArticulationType::MUTE, midi::Program(0, 28)},       {mpe::ArticulationType::HARMONIC, midi::Program(0, 31)},
            {mpe::ArticulationType::DISTORTION, midi::Program(0, 30)}, {mpe::ArticulationType::OVERDRIVE, midi::Program(0, 29)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping acoustic_guitar = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::JAZZ_TONE, midi::Program(0, 26)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(0, 28)},
            {mpe::ArticulationType::MUTE, midi::Program(0, 28)},
            {mpe::ArticulationType::HARMONIC, midi::Program(8, 31)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping electric_bass_guitar = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SLAP, midi::Program(0, 36)},
            {mpe::ArticulationType::POP, midi::Program(0, 37)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(0, 28)},
            {mpe::ArticulationType::MUTE, midi::Program(0, 28)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping acoustic_bass_guitar = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SLAP, midi::Program(0, 36)},      {mpe::ArticulationType::POP, midi::Program(0, 37)},
            {mpe::ArticulationType::PIZZICATO, midi::Program(0, 32)}, {mpe::ArticulationType::PALM_MUTE, midi::Program(0, 32)},
            {mpe::ArticulationType::MUTE, midi::Program(0, 32)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping basic_string_section = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(0, 45)},
            {mpe::ArticulationType::PIZZICATO, midi::Program(0, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(0, 45)},
            {mpe::ArticulationType::MUTE, midi::Program(0, 49)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping basic_viol_section = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(0, 45)}, {mpe::ArticulationType::PIZZICATO, midi::Program(0, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(0, 45)},      {mpe::ArticulationType::MUTE, midi::Program(0, 49)},
            {mpe::ArticulationType::TREMOLO8TH, midi::Program(0, 44)},     {mpe::ArticulationType::TREMOLO16TH, midi::Program(0, 44)},
            {mpe::ArticulationType::TREMOLO32ND, midi::Program(0, 44)},    {mpe::ArticulationType::TREMOLO64TH, midi::Program(0, 44)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping violin_section = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(20, 45)}, {mpe::ArticulationType::PIZZICATO, midi::Program(20, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(20, 45)},      {mpe::ArticulationType::MUTE, midi::Program(20, 49)},
            {mpe::ArticulationType::TREMOLO8TH, midi::Program(20, 44)},     {mpe::ArticulationType::TREMOLO16TH, midi::Program(20, 44)},
            {mpe::ArticulationType::TREMOLO32ND, midi::Program(20, 44)},    {mpe::ArticulationType::TREMOLO64TH, midi::Program(20, 44)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping violin = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(20, 45)},
            {mpe::ArticulationType::PIZZICATO, midi::Program(20, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(20, 45)},
            {mpe::ArticulationType::MUTE, midi::Program(20, 40)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping viola_section = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(30, 45)}, {mpe::ArticulationType::PIZZICATO, midi::Program(30, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(30, 45)},      {mpe::ArticulationType::MUTE, midi::Program(30, 49)},
            {mpe::ArticulationType::TREMOLO8TH, midi::Program(30, 44)},     {mpe::ArticulationType::TREMOLO16TH, midi::Program(30, 44)},
            {mpe::ArticulationType::TREMOLO32ND, midi::Program(30, 44)},    {mpe::ArticulationType::TREMOLO64TH, midi::Program(30, 44)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping viola = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(30, 45)},
            {mpe::ArticulationType::PIZZICATO, midi::Program(30, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(30, 45)},
            {mpe::ArticulationType::MUTE, midi::Program(30, 41)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping violoncello_section = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(40, 45)}, {mpe::ArticulationType::PIZZICATO, midi::Program(40, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(40, 45)},      {mpe::ArticulationType::MUTE, midi::Program(40, 49)},
            {mpe::ArticulationType::TREMOLO8TH, midi::Program(40, 44)},     {mpe::ArticulationType::TREMOLO16TH, midi::Program(40, 44)},
            {mpe::ArticulationType::TREMOLO32ND, midi::Program(40, 44)},    {mpe::ArticulationType::TREMOLO64TH, midi::Program(40, 44)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping violoncello = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(40, 45)},
            {mpe::ArticulationType::PIZZICATO, midi::Program(40, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(40, 45)},
            {mpe::ArticulationType::MUTE, midi::Program(40, 49)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping contrabass_section = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(50, 45)}, {mpe::ArticulationType::PIZZICATO, midi::Program(50, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(50, 45)},      {mpe::ArticulationType::MUTE, midi::Program(50, 49)},
            {mpe::ArticulationType::TREMOLO8TH, midi::Program(50, 44)},     {mpe::ArticulationType::TREMOLO16TH, midi::Program(50, 44)},
            {mpe::ArticulationType::TREMOLO32ND, midi::Program(50, 44)},    {mpe::ArticulationType::TREMOLO64TH, midi::Program(50, 44)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping contrabass = [] {
        const ArticulationMapping::value_type entries[] = {
            {mpe::ArticulationType::SNAP_PIZZICATO, midi::Program(50, 45)},
            {mpe::ArticulationType::PIZZICATO, midi::Program(50, 45)},
            {mpe::ArticulationType::PALM_MUTE, midi::Program(50, 45)},
            {mpe::ArticulationType::MUTE, midi::Program(50, 43)},
        };
        return ArticulationMapping::from_span(entries);
    }();

    static const ArticulationMapping brass = [] {
        const ArticulationMapping::value_type entries[] = {{mpe::ArticulationType::MUTE, midi::Program(0, 59)}};
        return ArticulationMapping::from_span(entries);
    }();

    mpe::SoundId sound_id = setup_data.sound_id();

    if (sound_id == mpe::SoundId::GUITAR) {
        if (setup_data.contains(mpe::SoundSubCategory::ACOUSTIC)) {
            return acoustic_guitar;
        }

        if (setup_data.contains(mpe::SoundSubCategory::ELECTRIC)) {
            return electric_guitar;
        }
    }

    if (sound_id == mpe::SoundId::BASS_GUITAR) {
        if (setup_data.contains(mpe::SoundSubCategory::ACOUSTIC)) {
            return acoustic_bass_guitar;
        }

        if (setup_data.contains(mpe::SoundSubCategory::ELECTRIC)) {
            return electric_bass_guitar;
        }
    }

    if (sound_id == mpe::SoundId::VIOLIN && setup_data.contains(mpe::SoundSubCategory::SECTION)) {
        return violin_section;
    }

    if (sound_id == mpe::SoundId::VIOLIN) {
        return violin;
    }

    if (sound_id == mpe::SoundId::VIOLA && setup_data.contains(mpe::SoundSubCategory::SECTION)) {
        return viola_section;
    }

    if (sound_id == mpe::SoundId::VIOLA) {
        return viola;
    }

    if (sound_id == mpe::SoundId::VIOLONCELLO && setup_data.contains(mpe::SoundSubCategory::SECTION)) {
        return violoncello_section;
    }

    if (sound_id == mpe::SoundId::VIOLONCELLO) {
        return violoncello;
    }

    if (sound_id == mpe::SoundId::CONTRABASS && setup_data.contains(mpe::SoundSubCategory::SECTION)) {
        return contrabass_section;
    }

    if (sound_id == mpe::SoundId::CONTRABASS) {
        return contrabass;
    }

    if (setup_data.category == mpe::SoundCategory::STRINGS) {
        static const auto viol_section = [] {
            constexpr mpe::SoundId entries[] = {mpe::SoundId::VIOL, mpe::SoundId::PARDESSUS_VIOL, mpe::SoundId::VIOLA_DA_GAMBA,
                                                mpe::SoundId::VIOLONE};
            return loia::FlatSet<mpe::SoundId>::from_span(entries);
        }();

        if (viol_section.contains(sound_id)) {
            return basic_viol_section;
        }

        return basic_string_section;
    }

    if (setup_data.category == mpe::SoundCategory::WINDS) {
        static const auto brass_section = [] {
            constexpr mpe::SoundId entries[] = {mpe::SoundId::BUGLE,   mpe::SoundId::EUPHONIUM, mpe::SoundId::HORN,
                                                mpe::SoundId::TRUMPET, mpe::SoundId::TROMBONE,  mpe::SoundId::TUBA};
            return loia::FlatSet<mpe::SoundId>::from_span(entries);
        }();

        if (brass_section.contains(sound_id)) {
            return brass;
        }
    }

    static const ArticulationMapping empty;
    return empty;
}

inline const mpe::ArticulationTypeSet sustain_pedal_cc_supported_types{mpe::ArticulationType::PEDAL};

inline const mpe::ArticulationTypeSet sostenuto_pedal_cc_supported_types{
    mpe::ArticulationType::LAISSEZ_VIBRER,
};

inline const mpe::ArticulationTypeSet bend_supported_types = {
    mpe::ArticulationType::BRASS_BEND,     mpe::ArticulationType::MULTIBEND,
    mpe::ArticulationType::SLIDE_OUT_UP,   mpe::ArticulationType::CONTINUOUS_GLISSANDO,
    mpe::ArticulationType::FALL,           mpe::ArticulationType::QUICK_FALL,
    mpe::ArticulationType::DOIT,           mpe::ArticulationType::PLOP,
    mpe::ArticulationType::SCOOP,          mpe::ArticulationType::SLIDE_OUT_DOWN,
    mpe::ArticulationType::SLIDE_IN_ABOVE, mpe::ArticulationType::SLIDE_IN_BELOW};

//! Program precedence when several mapped articulations apply to one note: technique over timbre, then
//! ascending ArticulationType for everything unlisted
inline constexpr loia::Array<mpe::ArticulationType, 10> program_articulation_precedence{
    mpe::ArticulationType::SNAP_PIZZICATO, mpe::ArticulationType::PIZZICATO, mpe::ArticulationType::SLAP, mpe::ArticulationType::POP,
    mpe::ArticulationType::HARMONIC,       mpe::ArticulationType::PALM_MUTE, mpe::ArticulationType::MUTE, mpe::ArticulationType::JAZZ_TONE,
    mpe::ArticulationType::DISTORTION,     mpe::ArticulationType::OVERDRIVE,
};

inline constexpr midi::channel_t k_fluid_channel_count = 16;

inline void check_fluid_channel_limit(const midi::channel_t max_channels) {
    if (max_channels > k_fluid_channel_count) {
        loia::panic("ChannelMap exceeds FluidSynth channel limit");
    }
}

struct ChannelMap {
    using ChannelMapping = loia::Pair<midi::channel_t, midi::Program>;
    using VoiceMappings = loia::FlatMap<mpe::ArticulationType, ChannelMapping>;
    using LayerMappings = loia::FlatMap<mpe::layer_idx_t, VoiceMappings>;

    static_assert(loia::is_trivially_copyable_v<ChannelMapping>);
    static_assert(loia::is_trivially_copyable_v<VoiceMappings::value_type>);
    static_assert(loia::is_trivially_relocatable_v<LayerMappings::value_type>);

    inline void init(const mpe::PlaybackSetupData &setup_data, const loia::Optional<midi::Program> &program_override,
                     const midi::channel_t max_channels) {
        check_fluid_channel_limit(max_channels);
        max_channels_ = max_channels;
        program_override_ = program_override;
        uses_staff_layers_ = setup_data.supports_single_note_dynamics;

        if (program_override_.has_value()) {
            resolve_channel(0, mpe::ArticulationType::STANDARD, program_override_.value());
        }

        standard_programs_ = find_programs(setup_data);
        articulation_mapping_ = articulation_sounds(setup_data);

        if (standard_programs_.empty()) {
            return;
        }

        //!Note ensuring that the default channel being pre-initialized
        const midi::Program &standard_program = standard_programs_[0];
        resolve_channel(0, mpe::ArticulationType::STANDARD, standard_program);
    }

    //! The flat-record form: the note's layers and its articulations in ascending ArticulationType
    inline midi::channel_t resolve_channel_for_event(const mpe::NoteRecord &note, loia::Span<const mpe::ArticulationRecord> articulations) {
        return resolve_channel_for_note(note.staff_layer, note.voice_layer, articulations);
    }

    //! The mapped articulation that selects the program of a multi-articulation note, or UNDEFINED if none is mapped
    template <class Articulations>
    mpe::ArticulationType select_program_articulation(const Articulations &articulations) const {
        return mpe::select_articulation(articulations, program_articulation_precedence,
                                        [this](const mpe::ArticulationType type) { return articulation_mapping_.contains(type); });
    }

    inline midi::channel_t channel_count() const { return channel_count_; }

    inline const LayerMappings &data() const { return data_; }

    // Called when a new channel is mapped, before its first event; the
    // synthesizer that owns the mapping programs the channel.
    loia::UniqueFn<void(midi::channel_t, const midi::Program &) const> on_channel_added;

private:
    static inline bool has_standard_articulation(loia::Span<const mpe::ArticulationRecord> articulations) {
        return mpe::contains_articulation(articulations, mpe::ArticulationType::STANDARD);
    }

    inline midi::channel_t resolve_channel_for_note(const mpe::staff_layer_idx_t staff_layer, const mpe::voice_layer_idx_t voice_layer,
                                                    loia::Span<const mpe::ArticulationRecord> articulations) {
        //! NOTE: without single-note dynamics, voices don't need their own channel per staff
        const mpe::staff_layer_idx_t staff_idx = uses_staff_layers_ ? staff_layer : 0;
        const mpe::layer_idx_t layer_idx = mpe::make_layer_idx(staff_idx, voice_layer);

        if (program_override_.has_value()) {
            return resolve_channel(layer_idx, mpe::ArticulationType::STANDARD, program_override_.value());
        }

        if (standard_programs_.empty()) {
            return 0;
        }

        const midi::Program &standard_program = standard_programs_[0];

        //! NOTE: always resolve the layer's own channel first: it must exist so that articulation
        //! channels below have somewhere to fall back to once the channel budget runs out
        const midi::channel_t standard_channel = resolve_channel(layer_idx, mpe::ArticulationType::STANDARD, standard_program);

        if (has_standard_articulation(articulations) || articulations.empty() || articulation_mapping_.empty()) {
            return standard_channel;
        }

        const mpe::ArticulationType type = select_program_articulation(articulations);
        if (type == mpe::ArticulationType::UNDEFINED) {
            return standard_channel;
        }

        return resolve_channel(layer_idx, type, articulation_mapping_.at(type), standard_channel, standard_program);
    }

    //! Resolves the channel for a (layer, articulation) pair. Same-program articulations share a channel;
    //! once maxChannels_ is exhausted, new ones fold onto the layer's own channel (fallbackChannel/fallbackProgram)
    inline midi::channel_t resolve_channel(const mpe::layer_idx_t layer_idx, const mpe::ArticulationType type, const midi::Program &program,
                                           const loia::Optional<midi::channel_t> &fallback_channel = loia::nullopt,
                                           const loia::Optional<midi::Program> &fallback_program = loia::nullopt) {
        VoiceMappings &mapping = data_[layer_idx];

        auto it = mapping.find(type);
        if (it != mapping.cend()) {
            return it->second.first;
        }

        for (const auto &entry : mapping) {
            if (entry.second.second == program) {
                const ChannelMapping chosen = entry.second;
                mapping.insert({type, chosen});
                return chosen.first;
            }
        }

        if (channel_count_ < max_channels_) {
            const midi::channel_t channel_idx = channel_count_++;
            mapping.insert({type, {channel_idx, program}});
            if (on_channel_added) {
                on_channel_added(channel_idx, program);
            }
            return channel_idx;
        }

        //! NOTE: channel budget exhausted; prefer reusing a channel that already has this program
        //! over folding onto fallbackChannel, which may carry an unrelated layer's program
        for (const auto &[other_layer_idx, other_mapping] : data_) {
            if (other_layer_idx == layer_idx) {
                continue;
            }

            for (const auto &entry : other_mapping) {
                if (entry.second.second == program) {
                    const ChannelMapping chosen = entry.second;
                    mapping.insert({type, chosen});
                    return chosen.first;
                }
            }
        }

        const midi::channel_t channel_idx = fallback_channel.value_or(0);
        const midi::Program actual_program = fallback_program.value_or(program);
        mapping.insert({type, {channel_idx, actual_program}});

        LOGW() << "Channel budget of " << max_channels_ << " exhausted: layer " << layer_idx << ", articulation " << static_cast<int>(type)
               << " reused channel " << channel_idx << " (wanted program " << program.bank << "/" << program.program << ", got "
               << actual_program.bank << "/" << actual_program.program << ")";

        return channel_idx;
    }

    LayerMappings data_;
    midi::channel_t channel_count_ = 0;
    midi::channel_t max_channels_ = k_fluid_channel_count;

    bool uses_staff_layers_ = false;
    loia::Optional<midi::Program> program_override_;
    midi::Programs standard_programs_;
    ArticulationMapping articulation_mapping_;
};
} // namespace muse::audio::synth

// === fluidsequencer ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

export namespace muse::audio::synth {
using engine::Buf;
using engine::CcKey;
using engine::CcKeyHash;
using engine::ChunkSlice;
using engine::is_dedup_eligible_cc;
using engine::MidiTimeline;
using engine::StoreLimit;
using engine::TimedMidiEvent;
using engine::TimelineStream;
using engine::try_checked_grow;
using engine::try_emplace_checked;
using engine::try_reserve_checked;

struct FluidSequencer {
    inline FluidSequencer() { seek_main_timeline(); }

    // Lowers one track of the flat MPE store; the sequencer keeps only a copy of its dynamics, and
    // nothing borrowed from the store outlives this call
    inline loia::Expected<void, StoreLimit> load(const mpe::TrackEvents &events) {
        OfflineCancellation::SequencerScope phase;
        invalidate_chunk_plan();
        const auto reset_all = [&] {
            dynamic_layers_.clear();
            dynamic_points_.clear();
            main_stream_events_.clear();
            seek_main_timeline();
        };
        const auto copy = [](auto &destination, const auto &source) -> loia::Expected<bool, StoreLimit> {
            destination.clear();
            if (const auto reserved = mpe::try_reserve_checked(destination, source.size()); !reserved) {
                return loia::Unexpected(reserved.error());
            }
            for (loia::usize i = 0; i < source.size(); ++i) {
                if (i % 4096 == 4095 && OfflineCancellation::requested()) return false;
                if (!mpe::try_emplace_checked(destination, source[i])) {
                    return loia::Unexpected(StoreLimit{});
                }
            }
            return true;
        };
        const auto copied_layers = copy(dynamic_layers_, events.dynamic_layers);
        if (!copied_layers.has_value()) {
            reset_all();
            return loia::Unexpected(copied_layers.error());
        }
        if (!*copied_layers) {
            reset_all();
            return {};
        }
        const auto copied_points = copy(dynamic_points_, events.dynamic_points);
        if (!copied_points.has_value()) {
            reset_all();
            return loia::Unexpected(copied_points.error());
        }
        if (!*copied_points) {
            reset_all();
            return {};
        }

        return update_main_stream_events(events);
    }

    inline void flush_offstream() { invalidate_chunk_plan(); }

    inline void set_active(const bool active) {
        if (is_active_ == active) {
            return;
        }

        is_active_ = active;
    }

    inline bool is_active() const { return is_active_; }

    inline void set_playback_position(const msecs_t new_playback_position) {
        invalidate_chunk_plan();
        playback_position_ = new_playback_position;
        seek_main_timeline();
    }

    inline msecs_t playback_position() const { return playback_position_; }

    using OnFlushedCallback = loia::UniqueFn<void() const>;

    inline void set_on_main_stream_flushed(OnFlushedCallback flushed) { on_main_stream_flushed_ = loia::move(flushed); }

    // Builds the slice plan for the next chunk from the stream active at the start of advance().
    // Each ChunkSlice records its originating stream. Any sequencer mutation (set_playback_position,
    // load, flush_offstream) invalidates chunk_plan_ so stale slices cannot index a mutated or cleared timeline.
    inline loia::Expected<void, StoreLimit> advance(const msecs_t next_msecs, Buf<ChunkSlice> &plan) {
        plan.clear();

        if (!is_active_) {
            if (!try_emplace_checked(plan, ChunkSlice{0, 0, 0, TimelineStream::OFF})) {
                return loia::Unexpected(StoreLimit{});
            }
            return {};
        }

        // Empty sequence means to continue the previous sequence
        if (!try_emplace_checked(plan, ChunkSlice{playback_position_.raw(), main_stream_events_.cursor, 0, TimelineStream::MAIN})) {
            return loia::Unexpected(StoreLimit{});
        }
        playback_position_ += next_msecs;

        if (main_stream_events_.cursor >= main_stream_events_.events.size()) {
            return {};
        }

        return collect_slices(main_stream_events_, TimelineStream::MAIN, playback_position_.raw(), plan);
    }

    inline loia::Expected<loia::Span<const ChunkSlice>, StoreLimit> move_playback_forward(const msecs_t next_msecs) {
        if (const auto res = advance(next_msecs, chunk_plan_); !res) {
            chunk_plan_valid_ = false;
            return loia::Unexpected(res.error());
        }
        chunk_plan_valid_ = true;
        return chunk_plan_.as_span();
    }

    inline loia::Expected<loia::Span<const TimedMidiEvent>, StoreLimit> slice_events(const ChunkSlice &slice) const {
        if (!chunk_plan_valid_) {
            return loia::Unexpected(StoreLimit{"slice plan was invalidated by a sequencer state transition"});
        }
        if (slice.stream == TimelineStream::OFF) {
            if (slice.first != 0 || slice.count != 0) {
                return loia::Unexpected(StoreLimit{"slice range exceeds timeline size"});
            }
            return loia::Span<const TimedMidiEvent>{};
        }
        const auto &events = main_stream_events_.events;
        const auto end = try_checked_grow<TimedMidiEvent>(slice.first, slice.count);
        if (!end) {
            return loia::Unexpected(end.error());
        }
        if (*end > events.size()) {
            return loia::Unexpected(StoreLimit{"slice range exceeds timeline size"});
        }
        return loia::Span<const TimedMidiEvent>{events.data() + slice.first, slice.count};
    }

protected:

    static constexpr loia::u32 k_sort_block_size = 8192;

    static constexpr loia::u32 next_sort_block_end(const loia::u32 offset, const loia::u32 total) noexcept {
        return offset + loia::min(total - offset, k_sort_block_size);
    }

    static inline loia::Expected<bool, StoreLimit> bounded_stable_sort(MidiTimeline &timeline) {
        const auto sorted = bounded_stable_sort_by(timeline.events, [](const TimedMidiEvent &entry) { return entry.timestamp; });
        if (!sorted.has_value() || !*sorted) {
            timeline.clear();
        }
        return sorted;
    }

    //! The bounded stable sort of design 4.4 over any trivially copyable buffer, ordered by key(entry): each
    //! k_sort_block_size block is stably sorted, then blocks are merged bottom-up with ties to the lower run,
    //! polling between blocks and every k_sort_block_size merge steps. Equals std::stable_sort. Returns false
    //! when cancelled, with the buffer in an unspecified order.
    template <class T, class Key>
    static loia::Expected<bool, StoreLimit> bounded_stable_sort_by(Buf<T> &events, Key &&key) {
        OfflineCancellation::SequencerScope phase;
        constexpr loia::u32 k_block_size = k_sort_block_size;
        if (OfflineCancellation::requested()) {
            return false;
        }
        const auto total = static_cast<loia::u32>(events.size());
        if (total <= 1) {
            return true;
        }

        const auto by_key = [&key](const T &lhs, const T &rhs) noexcept { return key(lhs) < key(rhs); };

        Buf<T> scratch;
        const loia::u32 initial_scratch = loia::min(total, k_block_size);
        if (const auto reserved = try_reserve_checked(scratch, total > k_block_size ? total : initial_scratch); !reserved) {
            return loia::Unexpected(reserved.error());
        }
        scratch.resize(initial_scratch);

        for (loia::u32 offset = 0; offset < total;) {
            if (offset > 0 && OfflineCancellation::requested()) {
                return false;
            }
            const loia::u32 block_end = next_sort_block_end(offset, total);
            loia::stable_sort(events.begin() + offset, events.begin() + block_end, scratch.begin(), by_key);
            offset = block_end;
        }

        if (OfflineCancellation::requested()) {
            return false;
        }
        if (total <= k_block_size) {
            return true;
        }

        loia::u32 merge_steps = 0;
        for (loia::u64 width = k_block_size; width < total; width *= 2) {
            scratch.clear();
            for (loia::u64 left = 0; left < total; left += 2 * width) {
                const auto mid = static_cast<loia::u32>(loia::min<loia::u64>(left + width, total));
                const auto right = static_cast<loia::u32>(loia::min<loia::u64>(left + 2 * width, total));
                auto i = static_cast<loia::u32>(left);
                loia::u32 j = mid;
                while (i < mid && j < right) {
                    if (++merge_steps >= k_block_size) {
                        merge_steps = 0;
                        if (OfflineCancellation::requested()) {
                            return false;
                        }
                    }
                    if (key(events[j]) < key(events[i])) {
                        if (!try_emplace_checked(scratch, events[j++])) {
                            return loia::Unexpected(StoreLimit{});
                        }
                    } else {
                        if (!try_emplace_checked(scratch, events[i++])) {
                            return loia::Unexpected(StoreLimit{});
                        }
                    }
                }
                while (i < mid) {
                    if (++merge_steps >= k_block_size) {
                        merge_steps = 0;
                        if (OfflineCancellation::requested()) {
                            return false;
                        }
                    }
                    if (!try_emplace_checked(scratch, events[i++])) {
                        return loia::Unexpected(StoreLimit{});
                    }
                }
                while (j < right) {
                    if (++merge_steps >= k_block_size) {
                        merge_steps = 0;
                        if (OfflineCancellation::requested()) {
                            return false;
                        }
                    }
                    if (!try_emplace_checked(scratch, events[j++])) {
                        return loia::Unexpected(StoreLimit{});
                    }
                }
            }
            loia::swap(events, scratch);
        }
        return true;
    }

    static inline bool dedup_timeline(MidiTimeline &timeline) {
        OfflineCancellation::SequencerScope phase;
        constexpr loia::u32 k_poll_stride = 4096;
        if (OfflineCancellation::requested()) {
            timeline.clear();
            return false;
        }
        auto &events = timeline.events;
        const auto total = static_cast<loia::u32>(events.size());
        if (total <= 1) {
            return true;
        }

        loia::HashSet<CcKey, CcKeyHash> seen;
        loia::u32 write = 0;
        loia::u32 work = 0;

        for (loia::u32 bucket_start = 0; bucket_start < total;) {
            const mpe::timestamp_t bucket_time = events[bucket_start].timestamp;
            seen.clear();

            loia::u32 i = bucket_start;
            for (; i < total && events[i].timestamp == bucket_time; ++i) {
                if (++work >= k_poll_stride) {
                    work = 0;
                    if (OfflineCancellation::requested()) {
                        timeline.clear();
                        return false;
                    }
                }
                const midi::Event &ev = events[i].event;
                if (is_dedup_eligible_cc(ev)) {
                    const CcKey key{ev.opcode(), ev.channel(), ev.index(), ev.data()};
                    if (!seen.insert(key).second) {
                        continue;
                    }
                }
                if (write != i) {
                    events[write] = events[i];
                }
                ++write;
            }
            bucket_start = i;
        }

        events.resize(write);
        return true;
    }

    inline void invalidate_chunk_plan() {
        chunk_plan_.clear();
        chunk_plan_valid_ = false;
    }

    inline void seek_main_timeline() { main_stream_events_.seek(playback_position_.raw()); }

    static inline loia::Expected<void, StoreLimit> collect_slices(MidiTimeline &timeline, const TimelineStream stream,
                                                                  const mpe::timestamp_t limit, Buf<ChunkSlice> &plan) {
        const auto total = static_cast<loia::u32>(timeline.events.size());
        while (timeline.cursor < total && timeline.events[timeline.cursor].timestamp <= limit) {
            if (OfflineCancellation::requested()) return {};
            const mpe::timestamp_t at = timeline.events[timeline.cursor].timestamp;
            const loia::u32 first = timeline.cursor;
            while (timeline.cursor < total && timeline.events[timeline.cursor].timestamp == at) {
                if (OfflineCancellation::requested()) return {};
                ++timeline.cursor;
            }
            const loia::u32 count = timeline.cursor - first;
            if (plan.back().at == at) {
                if (plan.back().count == 0) {
                    plan.back().first = first;
                }
                const auto new_count = try_checked_grow<TimedMidiEvent>(plan.back().count, count);
                if (!new_count) {
                    return loia::Unexpected(new_count.error());
                }
                plan.back().count = *new_count;
                if (const auto end = try_checked_grow<TimedMidiEvent>(plan.back().first, plan.back().count); !end) {
                    return loia::Unexpected(end.error());
                }
            } else {
                if (const auto end = try_checked_grow<TimedMidiEvent>(first, count); !end) {
                    return loia::Unexpected(end.error());
                }
                if (!try_emplace_checked(plan, ChunkSlice{at, first, count, stream})) {
                    return loia::Unexpected(StoreLimit{});
                }
            }
        }
        return {};
    }

    mutable msecs_t playback_position_ = 0;

    MidiTimeline main_stream_events_;
    Buf<ChunkSlice> chunk_plan_;
    bool chunk_plan_valid_ = false;

    // Offline loading lowers MPE events once; only dynamics are needed by seeks (copied out of the flat store).
    Buf<mpe::DynamicLayer> dynamic_layers_; // ascending layer
    Buf<mpe::DynamicPoint> dynamic_points_;

    inline loia::Expected<loia::Span<const mpe::DynamicPoint>, StoreLimit> layer_points(const mpe::DynamicLayer &layer) const noexcept {
        return mpe::checked_span(dynamic_points_, layer.points);
    }

    bool is_active_ = false;

    OnFlushedCallback on_main_stream_flushed_;

public:
    void init(const mpe::PlaybackSetupData &setup_data, const loia::Optional<midi::Program> &program_override, bool use_dynamic_events,
              midi::channel_t max_channels);

    struct ChannelExpressionLevel {
        midi::channel_t channel = 0;
        int level = 0;
    };

    bool uses_dynamic_events() const;
    loia::Expected<loia::Vec<ChannelExpressionLevel>, StoreLimit> current_expression_levels() const;
    int natural_expression_level() const;

    const ChannelMap &channels() const;
    void set_on_channel_added(loia::UniqueFn<void(midi::channel_t, const midi::Program &) const> on_channel_added);
    int last_staff() const;

private:
    loia::Expected<void, StoreLimit> update_main_stream_events(const mpe::TrackEvents &events);

    using SostenutoTimeAndDurations = loia::Array<engine::Buf<mpe::TimestampAndDuration>, k_fluid_channel_count>;

    //! A note's position in (group, seq) order: its legacy group key and its index in TrackEvents::notes
    struct NoteOrder {
        mpe::timestamp_t group_timestamp = 0;
        loia::u32 index = 0;
    };

    loia::Expected<bool, StoreLimit> add_playback_events(engine::MidiTimeline &destination, const mpe::TrackEvents &events,
                                                         bool is_main_stream);
    loia::Expected<bool, StoreLimit> add_dynamic_events(engine::MidiTimeline &destination);
    loia::Expected<bool, StoreLimit> add_note_event(engine::MidiTimeline &destination, const mpe::TrackEvents &events,
                                                    const mpe::NoteRecord &note, SostenutoTimeAndDurations &sostenuto_time_and_durations,
                                                    bool is_main_stream);
    loia::Expected<void, StoreLimit> add_pedal_event(engine::MidiTimeline &destination, const mpe::ArticulationRecord &articulation,
                                                     midi::channel_t channel_idx);
    loia::Expected<void, StoreLimit> add_control_change(engine::MidiTimeline &destination, mpe::timestamp_t timestamp, int midi_control_idx,
                                                        midi::channel_t channel_idx, loia::u32 value);
    loia::Expected<bool, StoreLimit> add_pitch_curve(engine::MidiTimeline &destination, const mpe::NoteRecord &note,
                                                     loia::Span<const mpe::CurvePoint> pitch_curve,
                                                     const mpe::ArticulationRecord &articulation, midi::channel_t channel_idx);
    loia::Expected<void, StoreLimit> add_pitch_bend(engine::MidiTimeline &destination, mpe::timestamp_t timestamp,
                                                    midi::channel_t channel_idx, loia::u32 value);
    loia::Expected<bool, StoreLimit> add_sostenuto_events(engine::MidiTimeline &destination,
                                                          const SostenutoTimeAndDurations &sostenuto_time_and_durations);

    midi::note_idx_t note_index(mpe::pitch_level_t pitch_level) const;
    midi::tuning_t note_tuning(mpe::pitch_level_t nominal_pitch_level, int note_idx) const;
    midi::velocity_t note_velocity(const mpe::NoteRecord &note, loia::Span<const mpe::CurvePoint> expression_curve) const;
    int expression_level(mpe::dynamic_level_t dynamic_level) const;
    int pitch_bend_level(mpe::pitch_level_t pitch_level) const;

    mutable ChannelMap channels_;
    bool use_dynamic_events_ = false;
    int last_staff_ = -1;
};
} // namespace muse::audio::synth

// === fluidtrack ===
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

export namespace muse::audio::engine {
struct AudioResources;
} // namespace muse::audio::engine

export namespace muse::audio::synth {

struct Fluid;

// Installs the log sink and runs FluidSynth's lazy process-global setup (tables,
// dither) exactly once. Owner thread only, before any synth renders on another
// thread: FluidSynth is built with NO_THREADS, so its own one-time guard and log
// table are plain variables.
void initialize_fluid_globals();

struct FluidTrack {
#ifdef ENGRAVE_PLAYBACK_HARNESS
    static int live_instances();
#endif
    // The observer preserves legacy staff remapping. Resources outlive this per-track owner.
    FluidTrack(const audio::AudioSourceParams &params, const engine::OfflineRenderSettings &config, engine::MidiEventSink midi_event_sink,
               engine::AudioResources &resources);

    ~FluidTrack();
    FluidTrack(const FluidTrack &) = delete;
    FluidTrack &operator=(const FluidTrack &) = delete;
    loia::Expected<void, engine::StoreLimit> setup(const mpe::TrackEvents &events);

    inline ProcessMode mode() const { return mode_; }

    inline const OutputSpec &output_spec() const { return output_spec_; }

    inline const AudioInputParams &params() const { return params_; }

    void init(const OutputSpec &spec);

    bool add_sound_fonts(loia::Span<const loia::String> sfonts);
    void set_preset(const loia::Optional<midi::Program> &preset);

    loia::String name() const;
    AudioSourceType type() const;

    void setup_sound(const mpe::PlaybackSetupData &setup_data);
    loia::Expected<void, engine::StoreLimit> setup_events(const mpe::TrackEvents &events);

    void flush_sound(); // all channels

    TimePosition playback_position() const;
    void set_playback_position(const TimePosition &position);

    loia::Expected<samples_t, engine::StoreLimit> process(float *buffer, samples_t samples_per_channel);

    void set_mode(const ProcessMode mode);
    void set_output_spec(const OutputSpec &spec);

    bool is_valid() const;

private:
    struct KeyTuning {
        loia::Vec<int> keys;
        loia::Vec<double> pitches;

        inline void add(int key, double tuning) {
            keys.push_back(key);
            pitches.push_back((key * 100.0) + tuning);
        }

        inline int size() const { return static_cast<int>(keys.size()); }

        inline void reset() {
            keys.clear();
            pitches.clear();
        }

        inline bool is_empty() const { return keys.empty() && pitches.empty(); }
    };

    void create_fluid_instance();

    void do_flush_sound();

    bool process_sequence(loia::Span<const engine::TimedMidiEvent> sequence, samples_t samples, float *buffer);
    bool handle_event(const midi::Event &event);

    void update_expression_levels();

    int set_controller_value(int channel, int ctrl, int value);
    int set_pitch_bend(int channel, int pitch_bend);

    msecs_t samples_to_msecs(samples_t samples, samples_t rate) const;
    samples_t micro_secs_to_samples(msecs_t duration, samples_t rate) const;
    ProcessMode mode_ = ProcessMode::UNDEFINED;
    mpe::PlaybackSetupData setup_data_;
    AudioInputParams params_;
    engine::OfflineRenderSettings config_;
    engine::AudioResources &resources_;
    OutputSpec output_spec_;

    loia::Box<Fluid> fluid_;
    engine::MidiEventSink midi_event_sink_ = loia::nullopt;

    FluidSequencer sequencer_;
    loia::FlatSet<loia::String> sfont_paths_;
    loia::Optional<midi::Program> preset_;

    KeyTuning tuning_;

    bool flush_sound_requested_ = false;
};

} // namespace muse::audio::synth

// === fluidtracksource ===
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

export namespace muse::audio::engine {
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

// === offlinecontrol ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace muse::audio::engine {
struct OfflineControl {

    void set_playhead_position(const TimePosition *playhead_position);
    void set_volume(const AutomatableValue<volume_db_t> &volume);
    void set_pan(const AutomatableValue<balance_t> &pan);
    void set_muted(bool muted);
    void set_immediate(volume_db_t volume, balance_t pan, bool muted);
    bool muted() const;

    inline void set_output_spec(const OutputSpec &spec) {
        if (output_spec_ == spec) return;
        output_spec_ = spec;
        on_output_spec_changed(spec);
    }

    inline void process(float *buffer, samples_t frames) {
        if (enabled_) do_self_process(buffer, frames);
    }

private:
    OutputSpec output_spec_;
    bool enabled_ = true;

    secs_t current_pos() const;
    void update_channel_gains(secs_t pos);

    void on_output_spec_changed(const OutputSpec &spec);
    void do_self_process(float *buffer, samples_t samples_per_channel);

    // Borrowed position data; current offline callers pass null.
    const TimePosition *playhead_position_ = nullptr;
    AutomatableValue<volume_db_t> volume_;
    AutomatableValue<balance_t> pan_;
    loia::Vec<dsp::SmoothLinearValue<float>> channel_gains_;
    loia::Optional<secs_t> last_gains_pos_;
};

} // namespace muse::audio::engine

// === offlinesignal ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace muse::audio::engine {
struct OfflineSignal {

    bool is_silent() const;

    inline void set_output_spec(const OutputSpec &spec) {
        if (output_spec_ == spec) return;
        output_spec_ = spec;
        on_output_spec_changed(spec);
    }

    inline void process(float *buffer, samples_t frames) { do_self_process(buffer, frames); }

private:
    OutputSpec output_spec_;

    void on_output_spec_changed(const OutputSpec &spec);

    void do_self_process(float *buffer, samples_t samples_per_channel);

    loia::Vec<float> channel_peaks_;
    bool is_silent_ = true;
};

} // namespace muse::audio::engine

// === offlinerendersession ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace muse::audio::engine {
struct WorkerPool;

// All state belongs to this export; borrowed resources outlive it; render settings are owned values.
// Each track's synth, effects and buffer are touched by one thread per block; summing, the reverb
// and the master stages run on the calling thread in track order, so output is independent of the
// thread count.
//
// When synthesis fans out, process() can also start synthesizing the next block while it mixes the
// current one. Each track then alternates between two output slots: workers write only the next
// block's slot and the track's synth/DSP/signal state, while the mix reads only the current slot
// (its buffer and the silence flag snapshotted after synthesis) and the immutable sends, and writes
// only the reverb and master stages.
struct OfflineRenderSession {
    OfflineRenderSession(const OutputSpec &, AudioResources &, const OfflineRenderSettings &,
                         loia::UniqueFn<void(const midi::Event &) const>);
    ~OfflineRenderSession();
    OfflineRenderSession(const OfflineRenderSession &) = delete;
    OfflineRenderSession &operator=(const OfflineRenderSession &) = delete;
    loia::Expected<void, loia::String> add_track(loia::StrView, const mpe::TrackEvents &, const TrackParams &);
    loia::Expected<void, loia::String> add_aux_track(loia::StrView, const TrackParams &);
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Fail with N published tracks plus a fully constructed unpublished track.
    static thread_local int fail_after_tracks;
#endif
    void reset_sources();
    // Leaving PLAYING_OFFLINE first abandons a prefetched block.
    void set_mode(ProcessMode);
    // Renders `frames` into `out`. A non-zero `next_frames` lets a fanned-out session synthesize the
    // following block of that size on the pool while this one is mixed; the next call must then ask
    // for exactly `next_frames`.
    loia::Expected<void, loia::String> process(float *out, samples_t frames, samples_t next_frames = 0);
    // Stops a prefetched block and waits for its workers. Its tracks are left mid-block, so a session
    // that abandoned a block must not render again.
    void cancel_prefetch() noexcept;
    // Synthesizes tracks on up to `threads` pool threads; null or 1 keeps every track on the caller.
    // Serial regardless while playback-harness capture or fault injection is active.
    void set_parallelism(WorkerPool *, loia::usize threads);
    // True while playback-harness capture or fault injection requires a single-threaded render.
    static bool serial_only();

    inline OfflineControl &master_control() { return outer_master_; }

    inline loia::usize track_count() const noexcept { return tracks_.size(); }

    inline const loia::Optional<StoreLimit> &store_limit() const noexcept { return store_limit_; }
private:
    struct Slot {
        loia::Vec<float> buffer;
        bool processed = false;
        bool silent = true;
    };

    struct Track {
        loia::Optional<loia::Box<FluidTrackSource>> source;
        loia::Vec<loia::Box<fx::ReverbProcessor>> effects;
        OfflineControl control;
        OfflineSignal signal;
        AuxSendsParams sends;
        Slot slots[2];
        loia::Optional<StoreLimit> limit_error;
        // Measured when fanning out or with ENGRAVE_AUDIO_TIMING.
        double synth_seconds = 0, last_seconds = 0;
    };

    loia::usize active_tracks() const;
    loia::usize synthesis_threads() const;
    // Synthesizes into slots[slot]. With `async`, returns once the block has started on the pool
    // (false when it could not start); otherwise returns after synthesis.
    loia::Expected<bool, loia::String> synthesize(samples_t, int slot, bool async);
    loia::Expected<void, loia::String> render_track(Track &, samples_t, int slot, bool measure);
    loia::Expected<void, loia::String> mix(float *, samples_t, int slot);
    loia::Expected<void, loia::String> initialize(Track &, const TrackParams &);
    static loia::Expected<void, loia::String> process_track(Track &, float *buffer, samples_t);
    void collect_track_store_limits() noexcept;
    AudioResources &resources_;
    OfflineRenderSettings config_;
    loia::UniqueFn<void(const midi::Event &) const> sink_;
    OutputSpec spec_;
    loia::Vec<Track> tracks_;
    Track reverb_;
    // Aux 2 has no input, effects or sends; retain its cancellation checkpoint.
    bool has_reverb_ = false;
    bool has_aux2_ = false;
    OfflineControl session_master_, outer_master_;
    OfflineSignal session_signal_, outer_signal_;
    WorkerPool *pool_ = nullptr;
    loia::usize threads_ = 1;
    loia::Optional<loia::usize> granted_workers_;
    loia::Vec<loia::usize> order_;
    // The slot the next process() mixes.
    int slot_ = 0;
    // Parameters of the block on the pool. Set before a block starts and read by its tasks.
    samples_t block_frames_ = 0;
    int block_slot_ = 0;
    bool block_measure_ = false;
    ScopedDenormalGuard::Mode block_fp_mode_;

    struct BlockTask {
        OfflineRenderSession *self;
        loia::Expected<void, loia::String> operator()(loia::usize index) const;
    };

    const BlockTask block_task_{this};
    // Non-zero while a prefetched block of that size has started and not been finished.
    samples_t prefetched_frames_ = 0;
    loia::TimePoint prefetch_start_{};
    loia::Optional<StoreLimit> store_limit_;
};
} // namespace muse::audio::engine

// === soundtrackwriter ===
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

export namespace muse::audio::soundtrack {
// Renders and encodes on the calling thread, or, given `encoder_stop`, hands
// rendered blocks through a bounded ring to an encoder thread that creates,
// begins, feeds and ends the encoder; that thread and the device then observe
// cancellation only through `*encoder_stop`, which the writer raises. Either
// way `cancelled` and `block_completed` run on the calling thread, the latter
// once per encoded block in order, and write() returns only after the encoder
// thread has joined and any prefetched synthesis has been drained.
struct SoundTrackWriter {

    SoundTrackWriter(
        io::IODevice &dst_device, const SoundTrackFormat &format, const secs_t total_duration, engine::OfflineRenderSession *source,
        loia::UniqueFn<void(loia::u64) const> block_completed = {},
        loia::Optional<loia::FnRef<encode::AudioEncoder(const SoundTrackFormat &, io::IODevice &) const>> encoder_factory = loia::nullopt,
        loia::UniqueFn<bool() const> cancelled = {}, loia::Atomic<bool> *encoder_stop = nullptr);
    ~SoundTrackWriter();

    loia::Expected<void, loia::String> write();
    void abort();

private:
    struct SerialSink;
    struct AsyncEncoder;

    template <class Sink>
    loia::Expected<void, loia::String> write_streaming(Sink &);
    // Empty when no encoder thread could start.
    loia::Optional<loia::Expected<void, loia::String>> write_async();
    bool make_encoder(encode::AudioEncoder &) const;
    // Creates and begins the calling thread's encoder; leaves it empty on failure or cancellation.
    void create_encoder();
    bool poll_cancellation();
    loia::UniqueFn<bool() const> cancelled_;

    engine::OfflineRenderSession *source_;
    loia::UniqueFn<void(loia::u64) const> block_completed_;

    io::IODevice *dst_device_ = nullptr;
    SoundTrackFormat format_;
    loia::Optional<loia::FnRef<encode::AudioEncoder(const SoundTrackFormat &, io::IODevice &) const>> encoder_factory_;
    loia::Atomic<bool> *encoder_stop_ = nullptr;

    // Zero-filled while encoding asynchronously, where it serves every silent block.
    loia::Vec<float> interm_buffer_;
    samples_t render_step_ = 0;
    samples_t leading_silence_samples_ = 0;
    samples_t data_samples_ = 0;
    samples_t total_samples_ = 0;

    encode::AudioEncoder encoder_ptr_;

    loia::Atomic<bool> is_aborted_{false};
};
} // namespace muse::audio::soundtrack
