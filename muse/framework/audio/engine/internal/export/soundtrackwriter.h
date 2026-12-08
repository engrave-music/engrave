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

#pragma once

#include <loia/atomic.h>
#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/unique_fn.h>
#include <loia/vec.h>

#include "../offlinerendersession.h"
#include "audio/common/audiotypes.h"
#include "audioencoder.h"

namespace muse::io {
struct IODevice;
} // namespace muse::io

namespace muse::audio::soundtrack {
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
