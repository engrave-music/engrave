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

#include "engrave/base/macros/global.h"

module engrave.audio;

import :dsp;
import :encoders;
import loia;
import engrave.base;

namespace engrave::base::audio::encode {
namespace {
template <typename T>
bool write_tag_data(engrave::base::io::IODevice &out_dev, const T value, loia::usize offset = 0) {
    if (offset != 0 && !out_dev.seek(offset)) {
        return false;
    }

    // little endian
    return out_dev.write(reinterpret_cast<const loia::u8 *>(&value), sizeof(T)) == sizeof(T);
}

struct WavHeader {
    loia::u32 chunk_size = 0;
    loia::u16 audio_channels_number = 0;
    loia::u16 bits_per_sample = 0;
    loia::u32 samples_per_channel = 0;
    loia::u16 code = 0;
    loia::u32 sample_rate = 0;

    void write(engrave::base::io::IODevice &out_dev) {
        const loia::u32 bytes_per_sample = bits_per_sample / 8;
        const loia::u32 sample_data_length = audio_channels_number * samples_per_channel * bytes_per_sample;
        const loia::u32 header_length = 20 + chunk_size + 8;
        const loia::u32 file_length = header_length + sample_data_length;
        const loia::u32 overall_size = file_length - 8;
        const loia::u32 bytes_per_frame = audio_channels_number * bytes_per_sample;
        const loia::u32 bytes_per_sec = audio_channels_number * sample_rate * bytes_per_sample;

        out_dev.write(reinterpret_cast<const loia::u8 *>("RIFF"), 4); // chunk ID

        write_tag_data<loia::u32>(out_dev, overall_size);
        out_dev.write(reinterpret_cast<const loia::u8 *>("WAVE"), 4); // WAVEID
        out_dev.write(reinterpret_cast<const loia::u8 *>("fmt "), 4); // chunk ID

        write_tag_data<loia::u32>(out_dev, chunk_size);
        write_tag_data<loia::u16>(out_dev, code);
        write_tag_data<loia::u16>(out_dev, audio_channels_number);
        write_tag_data<loia::u32>(out_dev, sample_rate);
        write_tag_data<loia::u32>(out_dev, bytes_per_sec);
        write_tag_data<loia::u16>(out_dev, bytes_per_frame);
        write_tag_data<loia::u16>(out_dev, bits_per_sample);

        loia::u16 ext = 0;
        if (chunk_size > 16) {
            write_tag_data<loia::u16>(out_dev, ext); // cbSize (extension size)
        }
        out_dev.write(reinterpret_cast<const loia::u8 *>("data"), 4); // chunk ID

        write_tag_data<loia::u32>(out_dev, sample_data_length);
    }
};
} // namespace

WavEncoder::WavEncoder(const SoundTrackFormat &format, engrave::base::io::IODevice &dst_device)
    : format_(format), dst_device_{&dst_device} {
    DO_ASSERT(dst_device_);
}

bool WavEncoder::begin(const samples_t) {
    header_written_ = false;
    pcm_start_pos_ = 0;
    return true;
}

bool WavEncoder::write_placeholder_header() {
    WavHeader header;
    header.chunk_size = 18; // 18 is 2 bytes more to include cbsize field / extension size

    switch (format_.sample_format) {
        case AudioSampleFormat::INT16:
            header.bits_per_sample = 16;
            header.code = 1; // PCM
            break;
        case AudioSampleFormat::INT24:
            header.bits_per_sample = 24;
            header.code = 1; // PCM
            break;
        case AudioSampleFormat::FLOAT32:
            header.bits_per_sample = 32;
            header.code = 3; // IEEE_FLOAT
            break;
        case AudioSampleFormat::UNDEFINED:
        default: return false;
    }

    header.audio_channels_number = format_.output_spec.audio_channel_count;
    header.sample_rate = format_.output_spec.sample_rate;
    header.samples_per_channel = 0;

    header.write(*dst_device_);
    return true;
}

bool WavEncoder::patch_header_sizes() {
    const loia::usize end_pos = dst_device_->pos();
    if (end_pos < pcm_start_pos_ || end_pos < 8) {
        return false;
    }

    const loia::u64 data_bytes = end_pos - pcm_start_pos_;
    if (data_bytes > loia::max_value<loia::u32>() || end_pos - 8 > loia::max_value<loia::u32>()) {
        LOGE() << "WAV export: file size exceeds 32-bit chunk limits";
        return false;
    }

    const loia::u32 data_size = static_cast<loia::u32>(data_bytes);
    const loia::u32 riff_chunk_size = static_cast<loia::u32>(end_pos - 8);

    bool ok = write_tag_data<loia::u32>(*dst_device_, riff_chunk_size, 4); // RIFF chunk size at offset 4
    ok = write_tag_data<loia::u32>(*dst_device_, data_size, 42) && ok;     // data chunk size at offset 42
    return dst_device_->seek(end_pos) && ok;
}

loia::usize WavEncoder::encode(const samples_t samples_per_channel, const float *input) {
    if (!header_written_) {
        if (!write_placeholder_header()) {
            return 0;
        }
        pcm_start_pos_ = dst_device_->pos();
        header_written_ = true;
    }

    const loia::usize samples =
        static_cast<loia::usize>(samples_per_channel) * static_cast<loia::usize>(format_.output_spec.audio_channel_count);

    if (format_.sample_format == AudioSampleFormat::FLOAT32) {
        const loia::usize bytes = samples * sizeof(float);
        return dst_device_->write(reinterpret_cast<const loia::u8 *>(input), bytes) == bytes ? samples : 0;
    }

    int bits_per_sample = 0;
    switch (format_.sample_format) {
        case AudioSampleFormat::INT16: bits_per_sample = 16; break;
        case AudioSampleFormat::INT24: bits_per_sample = 24; break;
        default: return 0;
    }

    // The low bytes of the host (little-endian) int32 are the PCM sample.
    const loia::usize bytes_per_sample = static_cast<loia::usize>(bits_per_sample / 8);
    pcm_.resize(samples * bytes_per_sample);
    loia::u8 *out = pcm_.data();
    for (loia::usize i = 0; i < samples; ++i, out += bytes_per_sample) {
        const loia::i32 sample_int = dsp::convert_float_samples<loia::i32>(input[i], bits_per_sample);
        loia::mem_copy(out, &sample_int, bytes_per_sample);
    }
    return dst_device_->write(pcm_.data(), pcm_.size()) == pcm_.size() ? samples : 0;
}

loia::Expected<void, loia::String> WavEncoder::end() {
    if (header_written_ && !patch_header_sizes()) return loia::Unexpected(loia::String("WAV header finalization failed"));
    return {};
}
} // namespace engrave::base::audio::encode
