// SPDX-License-Identifier: GPL-3.0-only
module engrave.audio:dsp;

import :types;
import loia;
import engrave.base;

namespace engrave::base::audio::dsp {
inline float balance_gain(const balance_t balance, const int audio_channel_number) {
    return (audio_channel_number * 2 - 1) * balance + 1.f;
}

inline float samples_root_mean_square(const float squared_sum, const samples_t sample_count) {
    return loia::sqrt(squared_sum / sample_count);
}

inline float sample_attack_time_coefficient(const unsigned int sample_rate, const float attack_time_in_secs) {
    return loia::exp(-loia::log(9) / (sample_rate * attack_time_in_secs));
}

inline float sample_release_time_coefficient(const unsigned int sample_rate, const float release_time_in_secs) {
    return loia::exp(-loia::log(9) / (sample_rate * release_time_in_secs));
}

inline void multiply_samples(float *buffer, const audioch_t &audio_channels_count, const audioch_t &audio_channel_number,
                             const samples_t &samples_per_channel, const float &multiplier) {
    for (samples_t i = 0; i < samples_per_channel; ++i) {
        int idx = i * audio_channels_count + audio_channel_number;

        buffer[idx] *= multiplier;
    }
}

template <typename T>
constexpr T convert_float_samples(const float value, const int bits) {
    const loia::i64 max_val = (1LL << (bits - 1)) - 1LL;
    const float clamped_value = loia::clamp(value, -1.0f, 1.0f);
    const float scaled_value = clamped_value * max_val;
    return static_cast<T>(loia::round(scaled_value));
}
} // namespace engrave::base::audio::dsp

namespace engrave::base::audio::dsp {
struct EnvelopeFilterConfig {
    inline explicit EnvelopeFilterConfig(
        const unsigned int sample_rate, const float ratio = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_ratio,
        const volume_db_t logarithmic_threshold = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_threshold_db,
        const volume_db_t knee_width = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_knee_width,
        const float attack_time = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_attack_time,
        const float release_time = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_release_time,
        const volume_db_t minimum_operable_level = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_minimum_operable_level,
        const volume_db_t make_up_gain = ::engrave::base::audio::dsp::EnvelopeFilterConfig::default_make_up_gain) {
        sample_rate_ = sample_rate;
        ratio_ = ratio;
        knee_width_ = knee_width;
        logarithmic_threshold_ = logarithmic_threshold;
        attack_time_ = attack_time;
        release_time_ = release_time;

        attack_time_coefficient_ = sample_attack_time_coefficient(sample_rate, attack_time);
        release_time_coefficient_ = sample_release_time_coefficient(sample_rate, release_time);

        minimum_operable_level_ = minimum_operable_level;

        soft_threshold_lower_ = logarithmic_threshold_ - (knee_width_ / 2.f);
        soft_threshold_upper_ = logarithmic_threshold_ + (knee_width_ / 2.f);

        make_up_gain_ = make_up_gain;
    }

    static constexpr float default_knee_width = 6.f; // [0, 20.f]
    static constexpr float default_ratio = 4.f;      // [1, 50.f]
    static constexpr volume_db_t default_threshold_db = volume_dbfs_t::make(-10.f);
    static constexpr float default_attack_time = 0.005f; // [0, 4.f]
    static constexpr float default_release_time = 0.02f; // [0, 4.f]
    static constexpr volume_db_t default_minimum_operable_level = volume_dbfs_t::make(-60.f);
    static constexpr volume_db_t default_make_up_gain = volume_dbfs_t::make(-10.f); // [-10.f, 12.f]

    inline unsigned int sample_rate() const { return sample_rate_; }

    /// Compression ratio is the input/output ratio for signals that overshoot the operation threshold.
    inline float ratio() const { return ratio_; }

    inline volume_db_t knee_width() const { return knee_width_; }

    /// Operation threshold is the level above which gain is applied to the input signal.
    inline volume_db_t logarithmic_threshold() const { return logarithmic_threshold_; }

    inline float attack_time_coefficient() const { return attack_time_coefficient_; }

    inline float release_time_coefficient() const { return release_time_coefficient_; }

    inline volume_db_t minimum_operable_level() const { return minimum_operable_level_; }

    inline volume_db_t soft_threshold_upper() const { return soft_threshold_upper_; }

    inline volume_db_t soft_threshold_lower() const { return soft_threshold_lower_; }

    /// Make-up gain compensates for gain lost during limiting. It is applied at the output of the dynamic range limiter.
    inline volume_db_t make_up_gain() const { return make_up_gain_; }

private:
    unsigned int sample_rate_ = 0;
    float ratio_ = 0.f;
    volume_db_t knee_width_ = 0.f;
    volume_db_t logarithmic_threshold_ = 0.f;
    float attack_time_ = 0.f;
    float release_time_ = 0.f;
    float attack_time_coefficient_ = 0.f;
    float release_time_coefficient_ = 0.f;
    float minimum_operable_level_ = 0.f;

    volume_db_t soft_threshold_upper_ = 0.f;
    volume_db_t soft_threshold_lower_ = 0.f;
    volume_db_t make_up_gain_ = 0.f;
};
} // namespace engrave::base::audio::dsp

namespace engrave::base::audio::dsp {
struct Compressor {
    Compressor(const unsigned int sample_rate);

    bool is_active() const;
    void set_is_active(const bool active);

    void process(const float linear_rms, float *buffer, const audioch_t &audio_channels_count, const samples_t samples_per_channel);
private:
    float attack_time_coefficient() const;
    float release_time_coefficient() const;

    volume_db_t gain_smoothing(const float &new_gain_reduction) const;
    volume_db_t compute_gain(const volume_db_t &logarithm_sample) const;

    EnvelopeFilterConfig filter_config_;

    float soft_threshold_lower_ = 0.f;
    float soft_threshold_upper_ = 0.f;
    float previous_gain_reduction_ = 1.f;

    float feedback_gain_ = 0.f;
    float feedback_factor_ = 0.f;

    bool is_active_ = false;
};

using CompressorPtr = loia::Box<Compressor>;
} // namespace engrave::base::audio::dsp

namespace engrave::base::audio::dsp {
struct Limiter {
    Limiter(const unsigned int sample_rate);

    bool is_active() const;
    void set_is_active(const bool active);

    void process(const float &linear_rms, float *buffer, const audioch_t &audio_channels_count, const samples_t samples_per_channel);

private:
    volume_db_t gain_smoothing(const float new_gain_reduction) const;
    volume_db_t compute_gain(const volume_db_t &logarithm_sample) const;

    EnvelopeFilterConfig filter_config_;

    float previous_gain_reduction_ = 0.f;

    bool is_active_ = false;
};

using LimiterPtr = loia::Box<Limiter>;
} // namespace engrave::base::audio::dsp

namespace engrave::base::audio::engine {
struct SampleRateConvertor {
    enum Method { SINC, FIR };

    explicit SampleRateConvertor(const loia::Vec<float> &data, unsigned int channels_count, unsigned int sample_rate_in,
                                 unsigned int sample_rate_out);

    //! offline convert full data set
    loia::Vec<float> convert();

    //! online convert
    unsigned int convert(float *buffer, unsigned int from, unsigned int count);

    void set_channel_count(unsigned int count);
    void set_sample_rate_in(unsigned int sample_rate);
    void set_sample_rate_out(unsigned int sample_rate);

private:

    //! return value of sinc function (LPF) with consideration of used sampleRates
    double sinc(double value) const;

    //! output sample value
    float y(unsigned int sample, unsigned int channel) const;
    float y_sinc(unsigned int sample, unsigned int channel) const;
    float y_fir(unsigned int sample, unsigned int channel) const;

    //! return true if there are samples in input buffer for conversion
    bool available_samples(unsigned int sample) const;

    //! calculate window function values
    void init_window();

    const static unsigned int use_samples = 16; //!< this value defines the quality and complexity of SRC.
    const loia::Vec<float> &data_;

    //! values of window function for USE_SAMPLES
    const static unsigned int fir_length = 33;
    unsigned int m_ = 1, l_ = 1;
    loia::Vec<float> fir_;
    mutable loia::Vec<float> y_;

    unsigned int channels_count_ = 0;
    unsigned int sample_rate_in_ = 0;
    unsigned int sample_rate_out_ = 0;
    Method method_ = FIR;
};
} // namespace engrave::base::audio::engine

namespace engrave::base::audio::codec {
int decode_vorbis_memory(const unsigned char *mem, unsigned int len, short **output, unsigned int *channels, unsigned int *sample_rate);
} // namespace engrave::base::audio::codec
