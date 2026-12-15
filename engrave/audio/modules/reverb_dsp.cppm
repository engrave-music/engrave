// SPDX-License-Identifier: GPL-3.0-only
module;

#include "engrave/base/macros/global.h"

module engrave.audio:reverb_dsp;

import :smooth;
import :reverb;
import loia;
import engrave.base;

//
// This header is provided for convenience, to easily wrap vector operations around
// their platform-specific optimised libraries (e.g. IPP, vDSP), if desired.
// This can be done by adding #if defined(...) compile-time branches to each function
// and calling the corresponding library function, e.g. ippsAdd_32f or vDSP_vadd
// inside add().
//

namespace engrave::base::audio::fx { namespace vo {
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
}} // namespace engrave::base::audio::fx::vo

/*
 * Utility buffer class for delay-based effects
 * Allocates a 2^n size buffer for branchless write and read using a bitmask
 * It can read and write to past and future samples, but does not check for overlaps
 */

namespace engrave::base::audio::fx {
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
        ENGRAVE_DEBUG_ASSERT(n <= allocated_size_);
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
} // namespace engrave::base::audio::fx

namespace engrave::base::audio::fx {
template <typename SampleT, int MaxNumChannels>
struct SampleDelay {
    SampleDelay() {}

    ~SampleDelay() {}

    void allocate_for_max_delay_samples(int max_delay_samples) {
        for (auto ch = 0; ch < MaxNumChannels; ++ch) {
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
        for (auto ch = 0; ch < MaxNumChannels; ++ch) {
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
        ENGRAVE_DEBUG_ASSERT(num_ch <= MaxNumChannels);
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
    CircularSampleBuffer<SampleT> buffer_[MaxNumChannels];
    int delay_samples_ = 0;
};
} // namespace engrave::base::audio::fx

namespace engrave::base::audio::fx {
struct SparseFirFilter {
    inline SparseFirFilter() {}

    inline void reset() { buffer_.reset(); }

    inline void set_format(int max_block_size, int max_impulse_offset) {
        buffer_.set_size(max_block_size + max_impulse_offset + 1);
        block_size_ = max_block_size;
        max_allowed_offset_ = max_impulse_offset;
    }

    inline void process_block(const float *signal_in, float *signal_out, int n) {
        ENGRAVE_DEBUG_ASSERT(n <= block_size_);
        ENGRAVE_DEBUG_ASSERT(impulses_.size() > 0);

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
        ENGRAVE_DEBUG_ASSERT(offset >= 0 && offset <= max_allowed_offset_);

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
} // namespace engrave::base::audio::fx

namespace engrave::base::audio::fx {
struct ImprovedVelvetNoiseDecorrelation {
    inline void configure(int sequence_number, double samplerate, int max_block_size) {
        ENGRAVE_DEBUG_ASSERT(sequence_number >= 0 && sequence_number < 64);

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
} // namespace engrave::base::audio::fx

/**
 * Biquad filter routines with per-sample processing
 * and not containing any allocation/deallocation
 */

namespace engrave::base::audio::fx { namespace IirBiquadFilter {
template <typename T>
T inline sq(T x) {
    return x * x;
}

/// all 2p filter types have similar poles. Calculate a1 and a2 from the analog poles using matched-Z transform
template <typename CoeffT>
inline void matched_zpole_coeffs(CoeffT normf, CoeffT Q, CoeffT &a1, CoeffT &a2) {
    auto q = 1 / (2 * Q);
    auto w0 = normf * 6.28318530717958647692;

    auto ex = loia::exp(-q * w0);
    a1 = -2 * ex;
    if (q <= 1.0) {
        a1 *= loia::cos(loia::sqrt(1 - sq(q)) * w0);
    } else {
        const auto x = loia::sqrt(sq(q) - 1) * w0;
        a1 *= CoeffT(0.5) * (loia::exp(x) + loia::exp(-x));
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
template <typename CoeffT>
struct DF1Processor {
    DF1Processor() {
        set_smoothing_steps(32);
        reset();
    }

    void process(float **signal, int num_channels, int n) {
        ENGRAVE_DEBUG_ASSERT(num_channels <= 2);
        int smooth_samples = loia::min(smooth_n, n);
        if (smooth_samples > 0) {
            for (int ch = 0; ch < num_channels; ++ch) {
                process_block_delta_d_f1(signal[ch], smooth_samples, coeffs_value, coeffs_delta, state_value[ch]);
            }

            coeffs_value += CoeffT(smooth_samples) * coeffs_delta;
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

    void set_target_coefficients(const Coeffs<CoeffT> &cf) {
        if (cf != coeffs_target) {
            coeffs_target = cf;
            coeffs_delta = (CoeffT(1) / CoeffT(smoothing_steps)) * (coeffs_target - coeffs_value);
            smooth_n = smoothing_steps;
        }
    }

private:
    DF1State<CoeffT> state_value[2]; // max 2 channels for now
    Coeffs<CoeffT> coeffs_target, coeffs_value, coeffs_delta;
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
template <typename CoeffT>
inline Coeffs<CoeffT> create_gain_filter(CoeffT gain_fact) {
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
template <typename CoeffT>
inline Coeffs<CoeffT> create_low_pass1_p_matched(CoeffT cut_off_frequency, CoeffT sample_rate) {
    // adrian's method similar to simple Vicanek, but for 1 pole.
    auto normf = cut_off_frequency / sample_rate;

    Coeffs<CoeffT> cf;
    CoeffT w0 = normf * 6.28318530717958647692;
    cf.a1 = -loia::exp(-w0);
    cf.a2 = 0;

    CoeffT normf_sq = sq(normf);
    CoeffT gn = loia::sqrt(normf_sq / (CoeffT(0.25) + normf_sq));
    // 1. gain 1 at DC
    // 2. match gain at nyquist
    cf.b0 = CoeffT(0.5) * (gn * (1 - cf.a1) + 1 + cf.a1);
    cf.b1 = CoeffT(1) + cf.a1 - cf.b0;
    cf.b2 = CoeffT(0);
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
template <typename CoeffT>
inline Coeffs<CoeffT> create_high_pass1_p_matched(CoeffT cut_off_frequency, CoeffT sample_rate) {
    // adrian's method similar to simple Vicanek, but for 1 pole.
    auto normf = cut_off_frequency / sample_rate;

    Coeffs<CoeffT> cf;
    CoeffT w0 = normf * 6.28318530717958647692;
    cf.a1 = -loia::exp(-w0);
    cf.a2 = 0;

    CoeffT gn = loia::sqrt(0.25 / (0.25 + sq(normf))); // analog gain at nyquist
    // 1. gain 0 at DC
    // 2. match gain at nyquist
    cf.b0 = CoeffT(0.5) * (gn * (1 - cf.a1));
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
}} // namespace engrave::base::audio::fx::IirBiquadFilter

namespace engrave::base::audio::fx {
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
} // namespace engrave::base::audio::fx

namespace engrave::base::audio::fx {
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
} // namespace engrave::base::audio::fx

namespace engrave::base::audio::fx::reverbfilters {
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
} // namespace engrave::base::audio::fx::reverbfilters

namespace engrave::base::audio::fx { namespace reverb_matrices {
template <int n>
inline void hadamard([[maybe_unused]] const float i[n], [[maybe_unused]] float o[n]) {

    // Hadamard matrix not defined for this size
    ENGRAVE_DEBUG_ASSERT(false);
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
}} // namespace engrave::base::audio::fx::reverb_matrices

namespace engrave::base::audio::fx {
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
} // namespace engrave::base::audio::fx
