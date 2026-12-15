// SPDX-License-Identifier: GPL-3.0-only
module muse.audio:encoders;

import :types;
import loia;
import muse.global;

namespace muse::audio::encode {
struct WavEncoder {
    WavEncoder(const SoundTrackFormat &, io::IODevice &);
    WavEncoder(const WavEncoder &) = delete;
    WavEncoder &operator=(const WavEncoder &) = delete;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    bool write_placeholder_header();
    bool patch_header_sizes();

    muse::io::IODevice *dst_device_ = nullptr;
    bool header_written_ = false;
    loia::usize pcm_start_pos_ = 0;
    loia::Vec<loia::u8> pcm_;
};
} // namespace muse::audio::encode

namespace muse::audio::encode {
struct FlacHandler;

struct FlacEncoder {
    FlacEncoder(const SoundTrackFormat &, io::IODevice &);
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
} // namespace muse::audio::encode

struct LameHandler;

namespace muse::audio::encode {
struct Mp3Encoder {
    Mp3Encoder(const SoundTrackFormat &, io::IODevice &);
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
    io::IODevice *dst_device_ = nullptr;
};
} // namespace muse::audio::encode

extern "C" {
struct OggOpusEnc;
}

namespace muse::audio::encode {
struct OggEncoder {
    OggEncoder(const SoundTrackFormat &, io::IODevice &);
    OggEncoder(const OggEncoder &) = delete;
    OggEncoder &operator=(const OggEncoder &) = delete;

    ~OggEncoder() noexcept;

    bool begin(samples_t total_samples_number);
    loia::usize encode(samples_t samples_per_channel, const float *input);
    loia::Expected<void, loia::String> end();

private:
    SoundTrackFormat format_;
    OggOpusEnc *opus_encoder_ = nullptr;
    io::IODevice *dst_device_ = nullptr;
};
} // namespace muse::audio::encode
