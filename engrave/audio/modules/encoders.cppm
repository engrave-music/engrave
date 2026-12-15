// SPDX-License-Identifier: GPL-3.0-only
module engrave.audio:encoders;

import :types;
import loia;
import engrave.base;

namespace engrave::base::audio::encode {
struct WavEncoder {
    WavEncoder(const SoundTrackFormat &, engrave::base::io::IODevice &);
    WavEncoder(const WavEncoder &) = delete;
    WavEncoder &operator=(const WavEncoder &) = delete;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    bool write_placeholder_header();
    bool patch_header_sizes();

    engrave::base::io::IODevice *dst_device_ = nullptr;
    bool header_written_ = false;
    loia::usize pcm_start_pos_ = 0;
    loia::Vec<loia::u8> pcm_;
};
} // namespace engrave::base::audio::encode

namespace engrave::base::audio::encode {
struct FlacHandler;

struct FlacEncoder {
    FlacEncoder(const SoundTrackFormat &, engrave::base::io::IODevice &);
    FlacEncoder(const FlacEncoder &) = delete;
    FlacEncoder &operator=(const FlacEncoder &) = delete;

    ~FlacEncoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    loia::Box<FlacHandler> flac_;
};
} // namespace engrave::base::audio::encode

struct LameHandler;

namespace engrave::base::audio::encode {
struct Mp3Encoder {
    Mp3Encoder(const SoundTrackFormat &, engrave::base::io::IODevice &);
    Mp3Encoder(const Mp3Encoder &) = delete;
    Mp3Encoder &operator=(const Mp3Encoder &) = delete;

    ~Mp3Encoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    loia::Vec<loia::u8> output_buffer_;
    loia::Box<LameHandler> handler_;
    engrave::base::io::IODevice *dst_device_ = nullptr;
};
} // namespace engrave::base::audio::encode

extern "C" {
struct OggOpusEnc;
}

namespace engrave::base::audio::encode {
struct OggEncoder {
    OggEncoder(const SoundTrackFormat &, engrave::base::io::IODevice &);
    OggEncoder(const OggEncoder &) = delete;
    OggEncoder &operator=(const OggEncoder &) = delete;

    ~OggEncoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    OggOpusEnc *opus_encoder_ = nullptr;
    engrave::base::io::IODevice *dst_device_ = nullptr;
};
} // namespace engrave::base::audio::encode
