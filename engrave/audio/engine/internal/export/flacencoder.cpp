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

#include <stdlib.h>

#include <FLAC/metadata.h>
#include <FLAC/stream_encoder.h>

#include "engrave/base/macros/global.h"

module engrave.audio;

import :dsp;
import :encoders;
import loia;
import engrave.base;

namespace engrave::base::audio::encode {
struct FlacMetadataGuard {
    loia::Array<FLAC__StreamMetadata *, 2> blocks{};

    FlacMetadataGuard() = default;
    FlacMetadataGuard(const FlacMetadataGuard &) = delete;
    FlacMetadataGuard &operator=(const FlacMetadataGuard &) = delete;

    void clear() noexcept {
        for (FLAC__StreamMetadata *&block : blocks) {
            if (block) {
                FLAC__metadata_object_delete(block);
                block = nullptr;
            }
        }
    }

    ~FlacMetadataGuard() noexcept { clear(); }
};

struct FlacEncoderGuard {
    FLAC__StreamEncoder *handle = nullptr;

    FlacEncoderGuard() : handle(FLAC__stream_encoder_new()) {}

    FlacEncoderGuard(const FlacEncoderGuard &) = delete;
    FlacEncoderGuard &operator=(const FlacEncoderGuard &) = delete;

    ~FlacEncoderGuard() noexcept {
        if (handle) {
            FLAC__stream_encoder_delete(handle);
        }
    }
};

struct FlacHandler final {
    static FLAC__StreamEncoderWriteStatus write_callback(const FLAC__StreamEncoder *, const FLAC__byte buffer[], loia::usize bytes,
                                                         loia::u32, loia::u32, void *client_data) {
        auto *out_dev = static_cast<engrave::base::io::IODevice *>(client_data);
        if (out_dev->write(buffer, bytes) != bytes) {
            return FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
        }
        return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
    }

    static FLAC__StreamEncoderSeekStatus seek_callback(const FLAC__StreamEncoder *, FLAC__uint64 absolute_byte_offset, void *client_data) {
        auto *out_dev = static_cast<engrave::base::io::IODevice *>(client_data);
        if (!out_dev->seek(absolute_byte_offset)) {
            return FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
        }
        return FLAC__STREAM_ENCODER_SEEK_STATUS_OK;
    }

    static FLAC__StreamEncoderTellStatus tell_callback(const FLAC__StreamEncoder *, FLAC__uint64 *absolute_byte_offset, void *client_data) {
        auto *out_dev = static_cast<engrave::base::io::IODevice *>(client_data);
        *absolute_byte_offset = out_dev->pos();
        return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
    }

    explicit FlacHandler(engrave::base::io::IODevice &out_dev) : out_dev(&out_dev) { DO_ASSERT(this->out_dev); }

    engrave::base::io::IODevice *out_dev = nullptr;
    // Declared before encoder so libFLAC finishes tearing down before metadata blocks are freed.
    FlacMetadataGuard metadata;
    FlacEncoderGuard encoder;
};

FlacEncoder::FlacEncoder(const SoundTrackFormat &format, engrave::base::io::IODevice &dst_device)
    : format_(format), flac_{loia::make_box<FlacHandler>(dst_device)} {}

FlacEncoder::~FlacEncoder() noexcept = default;

bool FlacEncoder::begin(const samples_t total_samples_number) {
    int bits_per_sample = 0;
    switch (format_.sample_format) {
        case AudioSampleFormat::INT16: bits_per_sample = 16; break;
        case AudioSampleFormat::INT24: bits_per_sample = 24; break;
        default: return false;
    }

    FLAC__StreamEncoder *enc = flac_->encoder.handle;
    if (!enc) return false;
    if (!FLAC__stream_encoder_set_verify(enc, true) || !FLAC__stream_encoder_set_compression_level(enc, 0) ||
        !FLAC__stream_encoder_set_channels(enc, format_.output_spec.audio_channel_count) ||
        !FLAC__stream_encoder_set_sample_rate(enc, format_.output_spec.sample_rate) ||
        !FLAC__stream_encoder_set_bits_per_sample(enc, static_cast<loia::u32>(bits_per_sample)) ||
        !FLAC__stream_encoder_set_total_samples_estimate(enc, total_samples_number)) {
        return false;
    }

    flac_->metadata.clear();
    auto &metadata = flac_->metadata.blocks;
    metadata[0] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
    metadata[1] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING);
    if (!metadata[0] || !metadata[1]) {
        flac_->metadata.clear();
        return false;
    }

    auto append_comment = [&](const char *field_name, const char *field_value) {
        FLAC__StreamMetadata_VorbisComment_Entry entry{};
        if (!FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&entry, field_name, field_value)) {
            return false;
        }
        if (!FLAC__metadata_object_vorbiscomment_append_comment(metadata[0], entry, /*copy=*/false)) {
            free(entry.entry);
            return false;
        }
        return true;
    };
    if (!append_comment("ARTIST", "Some Artist") || !append_comment("YEAR", "1984")) {
        flac_->metadata.clear();
        return false;
    }

    metadata[1]->length = 1234; /* set the padding length */
    if (!FLAC__stream_encoder_set_metadata(enc, metadata.data(), static_cast<loia::u32>(metadata.size()))) {
        flac_->metadata.clear();
        return false;
    }

    if (FLAC__stream_encoder_init_stream(enc, FlacHandler::write_callback, FlacHandler::seek_callback, FlacHandler::tell_callback, nullptr,
                                         flac_->out_dev) != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
        flac_->metadata.clear();
        return false;
    }

    return true;
}

loia::usize FlacEncoder::encode(const samples_t samples_per_channel, const float *input) {
    int bits_per_sample = 0;
    switch (format_.sample_format) {
        case AudioSampleFormat::INT16: bits_per_sample = 16; break;
        case AudioSampleFormat::INT24: bits_per_sample = 24; break;
        default: return 0;
    }

    FLAC__StreamEncoder *enc = flac_->encoder.handle;
    const auto channels = format_.output_spec.audio_channel_count;
    if (!enc || channels == 0 || samples_per_channel == 0) {
        return 0;
    }

    constexpr loia::u32 block_frames = 1024;
    loia::Vec<FLAC__int32> block_buffer(static_cast<loia::usize>(block_frames) * channels);

    for (samples_t frame_start = 0; frame_start < samples_per_channel;) {
        if (OfflineCancellation::requested()) return 0;
        const loia::u32 frames_count = static_cast<loia::u32>(loia::min<samples_t>(block_frames, samples_per_channel - frame_start));

        for (loia::usize frame = 0; frame < frames_count; ++frame) {
            for (audioch_t c = 0; c < channels; ++c) {
                const loia::usize i = (static_cast<loia::usize>(frame_start) + frame) * channels + c;
                block_buffer[static_cast<loia::usize>(frame) * channels + c] =
                    dsp::convert_float_samples<FLAC__int32>(input[i], bits_per_sample);
            }
        }

        if (!FLAC__stream_encoder_process_interleaved(enc, block_buffer.data(), frames_count)) {
            return 0;
        }

        frame_start += frames_count;
    }

    return static_cast<loia::usize>(samples_per_channel) * channels;
}

loia::Expected<void, loia::String> FlacEncoder::end() {
    FLAC__StreamEncoder *enc = flac_->encoder.handle;
    if (!enc || !FLAC__stream_encoder_finish(enc)) return loia::Unexpected(loia::String("FLAC finalization failed"));
    return {};
}
} // namespace engrave::base::audio::encode
