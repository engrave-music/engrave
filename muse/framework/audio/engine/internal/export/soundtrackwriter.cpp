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

#include "soundtrackwriter.h"

#include <cstdint>
#include <exception>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/sync.h>
#include <loia/thread.h>
#include <loia/time.h>
#include <loia/traits.h>
#include <loia/utility.h>

#include "../denormalguard.h"
#include "../offlinecancellation.h"
#include "../offlinetiming.h"
#include "flacencoder.h"
#include "global/pollwait.h"
#include "log.h"
#include "mp3encoder.h"
#include "oggencoder.h"
#include "wavencoder.h"

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::soundtrack;

static encode::AudioEncoder create_default_encoder(const SoundTrackFormat &format, io::IODevice &dst_device) {
    switch (format.type) {
        case SoundTrackType::MP3: return loia::make_box<encode::Mp3Encoder>(format, dst_device);
        case SoundTrackType::OGG: return loia::make_box<encode::OggEncoder>(format, dst_device);
        case SoundTrackType::FLAC: return loia::make_box<encode::FlacEncoder>(format, dst_device);
        case SoundTrackType::WAV: return loia::make_box<encode::WavEncoder>(format, dst_device);
        case SoundTrackType::UNDEFINED: break;
    }

    UNREACHABLE;
    return loia::nullopt;
}

// Encodes each block on the calling thread as soon as it is rendered.
struct SoundTrackWriter::SerialSink {
    SoundTrackWriter &writer;

    float *acquire(bool) { return writer.interm_buffer_.data(); }

    bool commit(samples_t chunk, bool, samples_t frames_written) {
        const size_t encoded = [&] {
            OfflineTimer timer(OfflineTiming::current().encode);
            OfflineCancellation::EncodingScope phase;
            return (*writer.encoder_ptr_)->encode(chunk, writer.interm_buffer_.data());
        }();
        if (encoded == 0) return false;
        if (writer.block_completed_) writer.block_completed_(frames_written);
        return true;
    }
};

// A single-producer/single-consumer ring between the calling thread, which renders blocks into free
// slots, and an encoder thread that owns the encoder for its whole life. Silent blocks carry only a
// flag; the encoder reads them from the writer's zeroed buffer.
struct AsyncEncoderState {
    std::uint64_t produced = 0;
    std::uint64_t consumed = 0;
    bool closed = false;
    bool done = false;
};

struct SoundTrackWriter::AsyncEncoder {
    static constexpr std::size_t k_slots = 4;
    enum class Outcome { ABORTED, NO_ENCODER, ENCODE_FAILED, END_FAILED, OK };

    struct Slot {
        loia::Vec<float> samples;
        samples_t frames = 0;
        bool silent = false;
        // Calling thread only: the frame count block_completed reports for this block.
        samples_t frames_written = 0;
    };

    explicit AsyncEncoder(SoundTrackWriter &writer) : writer_(writer), stop_(*writer.encoder_stop_) {
        for (auto &slot : slots_) slot.samples.resize(writer.interm_buffer_.size());
    }

    ~AsyncEncoder() {
        if (!thread_.joinable()) return;
        request_stop();
        thread_.join();
    }

    AsyncEncoder(const AsyncEncoder &) = delete;
    AsyncEncoder &operator=(const AsyncEncoder &) = delete;

    bool start() {
        stop_.store(false, loia::MemoryOrder::Relaxed);
        // The encoder computes in the render's pinned FP mode, as it would on the calling thread.
        const ScopedDenormalGuard::Mode mode = ScopedDenormalGuard::capture_mode();
        auto spawned = loia::Thread::try_spawn([this, mode] { run(mode); });
        if (!spawned) return false;
        thread_ = loia::move(*spawned);
        return true;
    }

    // Null once the encoder thread has ended early or the caller cancelled.
    float *acquire(bool) {
        auto state = state_.lock();
        for (;;) {
            report(state);
            if (state->done) return nullptr;
            if (state->produced - state->consumed < k_slots) return slots_[state->produced % k_slots].samples.data();
            wait(state, [](const State &s) { return s.done || (s.produced - s.consumed < k_slots); });
            state.unlock();
            const bool cancelled = poll_encoding();
            state = state_.lock();
            if (cancelled) return nullptr;
        }
    }

    bool commit(samples_t chunk, bool silent, samples_t frames_written) {
        Slot &slot = slots_[next_produce_ % k_slots];
        slot.frames = chunk;
        slot.silent = silent;
        slot.frames_written = frames_written;
        ++next_produce_;
        {
            auto state = state_.lock();
            state->produced = next_produce_;
        }
        work_cv_.notify_one();
        return true;
    }

    // With `drain`, lets the encoder finish the queued blocks and end the stream, polling
    // cancellation at least once as the calling thread would while encoding; otherwise stops it.
    // Returns once the encoder thread has joined.
    void finish(bool drain) {
        if (drain) {
            {
                auto state = state_.lock();
                state->closed = true;
            }
            work_cv_.notify_one();
        } else {
            request_stop();
        }
        auto state = state_.lock();
        for (;;) {
            report(state);
            if (!stop_.load(loia::MemoryOrder::Relaxed)) {
                state.unlock();
                if (poll_encoding()) request_stop();
                state = state_.lock();
            }
            if (state->done) break;
            wait(state, [this](const State &s) { return s.done || reported_ < s.consumed; });
        }
        state.unlock();
        thread_.join();
        if (OfflineTiming::enabled()) {
            auto &timing = OfflineTiming::current();
            timing.encode += encode_seconds_;
            timing.flush += flush_seconds_;
        }
    }

    // Valid after finish().
    Outcome outcome() const { return outcome_; }

    const loia::Expected<void, loia::String> &end_ret() const { return end_ret_; }

    std::exception_ptr error() const { return error_; }
private:
    using State = AsyncEncoderState;

    // Waiting on the encoder is this thread's share of encoding.
    bool poll_encoding() {
        OfflineCancellation::EncodingScope phase;
        return writer_.poll_cancellation();
    }

    void request_stop() {
        stop_.store(true, loia::MemoryOrder::Relaxed);
        { const auto guard = state_.lock(); }
        work_cv_.notify_all();
    }

    template <class Pred>
    void wait(loia::MutexGuard<State> &state, Pred &&pred) {
        const loia::TimePoint start = OfflineTiming::enabled() ? loia::SteadyClock::now() : loia::TimePoint{};
        progress_.wait(state_, state, loia::forward<Pred>(pred));
        if (OfflineTiming::enabled()) OfflineTiming::current().encode_wait += (loia::SteadyClock::now() - start).as_s_f64();
    }

    // Reports newly encoded blocks in order, outside the lock.
    void report(loia::MutexGuard<State> &state) {
        while (reported_ < state->consumed) {
            const samples_t frames = slots_[reported_ % k_slots].frames_written;
            ++reported_;
            if (!writer_.block_completed_) continue;
            state.unlock();
            writer_.block_completed_(frames);
            state = state_.lock();
        }
    }

    void run(const ScopedDenormalGuard::Mode mode) {
        const ScopedDenormalGuard::WorkerScope fp_guard(mode);
        const auto stopping = [this] { return stop_.load(loia::MemoryOrder::Relaxed); };
        OfflineCancellation cancellation(stopping);
        OfflineCancellation::EncodingScope phase;
        Outcome outcome = Outcome::ABORTED;
        loia::Expected<void, loia::String> end_ret;
        std::exception_ptr error;
        try {
            outcome = encode_all(end_ret);
        } catch (...) {
            error = std::current_exception();
        }
        {
            auto state = state_.lock();
            outcome_ = outcome;
            end_ret_ = loia::move(end_ret);
            error_ = loia::move(error);
            encode_seconds_ = OfflineTiming::current().encode;
            flush_seconds_ = OfflineTiming::current().flush;
            state->done = true;
        }
        progress_.signal();
    }

    Outcome encode_all(loia::Expected<void, loia::String> &end_ret) {
        auto &timing = OfflineTiming::current();
        encode::AudioEncoder encoder;
        {
            OfflineTimer timer(timing.encode);
            if (!writer_.make_encoder(encoder)) return Outcome::NO_ENCODER;
            if (stop_.load(loia::MemoryOrder::Relaxed)) return Outcome::ABORTED;
            if (!(*encoder)->begin(writer_.total_samples_)) return Outcome::NO_ENCODER;
        }
        for (;;) {
            const Slot *slot = nullptr;
            {
                auto state = state_.lock();
                work_cv_.wait(state, [this](const State &s) {
                    return s.produced != s.consumed || s.closed || stop_.load(loia::MemoryOrder::Relaxed);
                });
                if (stop_.load(loia::MemoryOrder::Relaxed)) return Outcome::ABORTED;
                if (state->produced == state->consumed) break;
                slot = &slots_[state->consumed % k_slots];
            }
            const float *input = slot->silent ? writer_.interm_buffer_.data() : slot->samples.data();
            // As on the calling thread, a failed or throwing stream is still ended unless cancelled;
            // keep the primary encode failure or exception if finalization itself throws.
            const auto end_failed_stream = [&] {
                if (stop_.load(loia::MemoryOrder::Relaxed)) return;
                try {
                    OfflineTimer timer(timing.encode);
                    loia::ignore = (*encoder)->end();
                } catch (...) {}
            };

            struct FailedStreamGuard {
                const decltype(end_failed_stream) &fn;
                bool ok = false;

                ~FailedStreamGuard() noexcept {
                    if (!ok) fn();
                }
            } guard{end_failed_stream};

            size_t encoded = 0;
            {
                OfflineTimer timer(timing.encode);
                encoded = (*encoder)->encode(slot->frames, input);
            }
            if (encoded == 0) {
                return Outcome::ENCODE_FAILED;
            }
            guard.ok = true;
            {
                auto state = state_.lock();
                ++state->consumed;
            }
            progress_.signal();
        }
        OfflineTimer timer(timing.encode);
        OfflineTimer flush_timer(timing.flush);
        end_ret = (*encoder)->end();
        return end_ret ? Outcome::OK : Outcome::END_FAILED;
    }

    SoundTrackWriter &writer_;
    loia::Atomic<bool> &stop_;
    loia::Thread thread_;
    loia::Mutex<State> state_;
    loia::CondVar work_cv_;
    muse::PollWait progress_;
    loia::Array<Slot, k_slots> slots_;
    // Written once by the encoder thread before setting done, read after thread_.join().
    Outcome outcome_ = Outcome::ABORTED;
    loia::Expected<void, loia::String> end_ret_;
    std::exception_ptr error_;
    double encode_seconds_ = 0, flush_seconds_ = 0;
    // Calling thread only.
    std::uint64_t next_produce_ = 0;
    std::uint64_t reported_ = 0;
};

SoundTrackWriter::SoundTrackWriter(
    io::IODevice &dst_device, const SoundTrackFormat &format, const secs_t total_duration, engine::OfflineRenderSession *source,
    loia::UniqueFn<void(uint64_t) const> block_completed,
    loia::Optional<loia::FnRef<encode::AudioEncoder(const SoundTrackFormat &, io::IODevice &) const>> encoder_factory,
    loia::UniqueFn<bool() const> cancelled, loia::Atomic<bool> *encoder_stop)
    : cancelled_(loia::move(cancelled)), source_(source), block_completed_(loia::move(block_completed)), dst_device_(&dst_device),
      format_(format), encoder_factory_(encoder_factory) {
    if (!source_) {
        return;
    }
    IF_ASSERT_FAILED(format.is_valid()) { return; }

    const OutputSpec &output_spec = format.output_spec;

    auto duration_to_samples = [&](const secs_t &duration) {
        const double sec = loia::max(0.0, duration.raw());
        return static_cast<samples_t>(loia::llround(sec * static_cast<double>(output_spec.sample_rate)));
    };

    data_samples_ = duration_to_samples(total_duration);
    leading_silence_samples_ = duration_to_samples(format.leading_silence_duration);
    const samples_t trailing_silence_samples = duration_to_samples(format.trailing_silence_duration);
    total_samples_ = leading_silence_samples_ + data_samples_ + trailing_silence_samples;

    const samples_t intermediate_samples_number = output_spec.samples_per_channel * output_spec.audio_channel_count;
    interm_buffer_.resize(intermediate_samples_number);
    render_step_ = output_spec.samples_per_channel;

    // The encoder thread creates its own encoder in write().
    if (encoder_stop && total_samples_ > 0) {
        encoder_stop_ = encoder_stop;
        return;
    }
    create_encoder();
}

SoundTrackWriter::~SoundTrackWriter() = default;

bool SoundTrackWriter::make_encoder(encode::AudioEncoder &encoder) const {
    encoder = encoder_factory_ ? (*encoder_factory_)(format_, *dst_device_) : create_default_encoder(format_, *dst_device_);
    return encoder.has_value();
}

void SoundTrackWriter::create_encoder() {
    OfflineTimer timer(OfflineTiming::current().encode);
    if (!make_encoder(encoder_ptr_)) return;
    if (poll_cancellation() || !(*encoder_ptr_)->begin(total_samples_)) {
        encoder_ptr_.reset();
    }
}

loia::Expected<void, loia::String> SoundTrackWriter::write() {

    if (poll_cancellation()) return loia::Unexpected(loia::String("cancelled"));
    if (!source_) {
        return loia::Unexpected(loia::String("no audio source"));
    }
    if (encoder_stop_) {
        if (loia::Optional<loia::Expected<void, loia::String>> ret = write_async()) return loia::move(*ret);
        // No encoder thread could start: encode here instead.
        encoder_stop_ = nullptr;
        create_encoder();
    }
    if (!encoder_ptr_) {
        return loia::Unexpected(loia::String("failed to create encoder"));
    }

    source_->set_mode(ProcessMode::PLAYING_OFFLINE);

    bool finalized = false;
    const auto finish_offline = loia::make_defer([&] {
        source_->cancel_prefetch();
        // Keep cleanup on an exception without terminating if finalization throws.
        if (!is_aborted_ && !finalized) {
            try {
                OfflineTimer timer(OfflineTiming::current().encode);
                loia::ignore = (*encoder_ptr_)->end();
            } catch (...) {}
        }

        is_aborted_ = false;
    });

    SerialSink sink{*this};
    loia::Expected<void, loia::String> ret = write_streaming(sink);
    if (poll_cancellation()) return loia::Unexpected(loia::String("cancelled"));
    if (!is_aborted_) {
        finalized = true;
        OfflineTimer timer(OfflineTiming::current().encode);
        OfflineTimer flush_timer(OfflineTiming::current().flush);
        loia::Expected<void, loia::String> final_ret;
        if (!ret) {
            try {
                final_ret = (*encoder_ptr_)->end();
            } catch (...) {
                // Encoding already failed; preserve that first error.
            }
        } else {
            final_ret = (*encoder_ptr_)->end();
        }
        if (poll_cancellation()) return loia::Unexpected(loia::String("cancelled"));
        // Encoding may already have failed; preserve that first error.
        if (ret && !final_ret) return final_ret;
    }
    return ret;
}

loia::Optional<loia::Expected<void, loia::String>> SoundTrackWriter::write_async() {
    using WriteResult = loia::Expected<void, loia::String>;
    AsyncEncoder encoder(*this);
    if (!encoder.start()) return loia::nullopt;

    source_->set_mode(ProcessMode::PLAYING_OFFLINE);
    // Declared after the encoder, so unwinding drains prefetched synthesis before the encoder joins.
    const auto finish_offline = loia::make_defer([&] {
        source_->cancel_prefetch();
        is_aborted_ = false;
    });

    WriteResult ret = write_streaming(encoder);
    encoder.finish(static_cast<bool>(ret));
    if (poll_cancellation()) return WriteResult(loia::Unexpected(loia::String("cancelled")));
    if (const std::exception_ptr error = encoder.error()) std::rethrow_exception(error);
    switch (encoder.outcome()) {
        case AsyncEncoder::Outcome::NO_ENCODER: return WriteResult(loia::Unexpected(loia::String("failed to create encoder")));
        case AsyncEncoder::Outcome::ENCODE_FAILED: return WriteResult(loia::Unexpected(loia::String("audio encoding failed")));
        case AsyncEncoder::Outcome::END_FAILED: return encoder.end_ret();
        case AsyncEncoder::Outcome::ABORTED:
        case AsyncEncoder::Outcome::OK: break;
    }
    return ret;
}

bool SoundTrackWriter::poll_cancellation() {
    if (cancelled_ && cancelled_()) is_aborted_ = true;
    return is_aborted_;
}

void SoundTrackWriter::abort() { is_aborted_ = true; }

template <class Sink>
loia::Expected<void, loia::String> SoundTrackWriter::write_streaming(Sink &sink) {
    if (total_samples_ == 0) {
        LOGI() << "No audio to export";
        return loia::Unexpected(loia::String("no audio to export"));
    }

    samples_t frames_written = 0;
    const samples_t audio_end = leading_silence_samples_ + data_samples_;
    const size_t block_size = interm_buffer_.size();

    // Leading silence, the actual audio data, then trailing silence.
    const struct {
        samples_t end;
        bool silent;
    } phases[] = {{leading_silence_samples_, true}, {audio_end, false}, {total_samples_, true}};

    for (const auto &phase : phases) {
        while (frames_written < phase.end && !poll_cancellation()) {
            const samples_t chunk = static_cast<samples_t>(loia::min<uint64_t>(render_step_, phase.end - frames_written));

            float *buffer = sink.acquire(phase.silent);
            // The encoder ended early; the caller reports its outcome.
            if (!buffer)
                return poll_cancellation() ? loia::Unexpected(loia::String("cancelled")) :
                                             loia::Unexpected(loia::String("audio encoding failed"));

            if (!phase.silent || loia::is_same_v<Sink, SerialSink>) {
                //! NOTE The mixer mixes additively and relies on the caller to zero the output buffer
                //! (real time does this via AudioEngine::fillSilent), so clear it before each block.
                loia::fill(buffer, buffer + block_size, 0.f);
            }
            if (!phase.silent) {
                // Never prefetch past the audio data, so the final partial block keeps its size.
                const samples_t next_start = frames_written + chunk;
                const samples_t next = next_start < audio_end ? loia::min<samples_t>(render_step_, audio_end - next_start) : 0;
                OfflineTimer timer(OfflineTiming::current().render);
                source_->process(buffer, chunk, next);
            }

            if (poll_cancellation()) return loia::Unexpected(loia::String("cancelled"));
            if (!sink.commit(chunk, phase.silent, frames_written + chunk)) {
                return loia::Unexpected(loia::String("audio encoding failed"));
            }
            frames_written += chunk;
        }
    }

    if (is_aborted_) {
        return loia::Unexpected(loia::String("cancelled"));
    }

    return {};
}
