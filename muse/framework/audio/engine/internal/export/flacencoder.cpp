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

#include "flacencoder.h"

#include <stdlib.h>

#include "FLAC++/encoder.h"
#include <loia/algo.h>
#include <loia/array.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../dsp/audiomathutils.h"
#include "../offlinecancellation.h"
#include "global/io/iodevice.h"
#include "log.h"

namespace muse::audio::encode {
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

struct FlacHandler final {
    struct Stream final : FLAC::Encoder::Stream {
        explicit Stream(io::IODevice &out_dev) : out_dev_{&out_dev} { DO_ASSERT(out_dev_); }

    protected:
        FLAC__StreamEncoderWriteStatus write_callback(const FLAC__byte buffer[], const loia::usize bytes, loia::u32, loia::u32) override {
            if (out_dev_->write(buffer, bytes) != bytes) {
                return FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
            }

            return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
        }

        FLAC__StreamEncoderSeekStatus seek_callback(const FLAC__uint64 absolute_byte_offset) override {
            if (!out_dev_->seek(absolute_byte_offset)) {
                return FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
            }

            return FLAC__STREAM_ENCODER_SEEK_STATUS_OK;
        }

        FLAC__StreamEncoderTellStatus tell_callback(FLAC__uint64 *absolute_byte_offset) override {
            *absolute_byte_offset = out_dev_->pos();
            return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
        }

    private:
        io::IODevice *out_dev_;
    };

    explicit FlacHandler(io::IODevice &out_dev) : stream(out_dev) {}

    // Declared before stream so libFLAC finishes tearing down before metadata blocks are freed.
    FlacMetadataGuard metadata;
    Stream stream;
};

FlacEncoder::FlacEncoder(const SoundTrackFormat &format, io::IODevice &dst_device)
    : format_(format), flac_{loia::make_box<FlacHandler>(dst_device)} {}

FlacEncoder::~FlacEncoder() noexcept = default;

bool FlacEncoder::begin(const samples_t total_samples_number) {
    int bits_per_sample = 0;
    switch (format_.sample_format) {
        case AudioSampleFormat::INT16: bits_per_sample = 16; break;
        case AudioSampleFormat::INT24: bits_per_sample = 24; break;
        default: return false;
    }

    auto &stream = flac_->stream;
    if (!stream.set_verify(true) || !stream.set_compression_level(0) || !stream.set_channels(format_.output_spec.audio_channel_count) ||
        !stream.set_sample_rate(format_.output_spec.sample_rate) || !stream.set_bits_per_sample(bits_per_sample) ||
        !stream.set_total_samples_estimate(total_samples_number)) {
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
    if (!stream.set_metadata(metadata.data(), static_cast<loia::u32>(metadata.size()))) {
        flac_->metadata.clear();
        return false;
    }

    if (stream.init() != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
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

    const auto channels = format_.output_spec.audio_channel_count;
    if (channels == 0 || samples_per_channel == 0) {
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

        if (!flac_->stream.process_interleaved(block_buffer.data(), frames_count)) {
            return 0;
        }

        frame_start += frames_count;
    }

    return static_cast<loia::usize>(samples_per_channel) * channels;
}

loia::Expected<void, loia::String> FlacEncoder::end() {
    if (!flac_->stream.finish()) return loia::Unexpected(loia::String("FLAC finalization failed"));
    return {};
}
} // namespace muse::audio::encode
