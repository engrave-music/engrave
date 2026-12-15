// SPDX-License-Identifier: GPL-3.0-only

module;

#include <loia/macros/try.h>

#include "engrave/base/macros/global.h"

module engrave.audio;

import :reverb;
import loia;
import engrave.base;
import engrave.mpe;

using namespace engrave::base;
using namespace engrave::base::audio;
using namespace engrave::base::audio::engine;

void OfflineRenderSession::Levels::observe(loia::Span<float> samples) {
    for (float &sample : samples) {
        if (!loia::is_finite(sample)) {
            ++nonfinite_samples;
            ++clipped_samples;
            sample = 0.f; // Never pass invalid samples to integer encoders.
            continue;
        }
        const float magnitude = loia::fabs(sample);
        peak_sample = loia::max(peak_sample, magnitude);
        clipped_samples += magnitude > 1.f;
    }
}

OfflineRenderSession::Track::Track() = default;
OfflineRenderSession::Track::~Track() = default;
OfflineRenderSession::Track::Track(Track &&) noexcept = default;
OfflineRenderSession::Track &OfflineRenderSession::Track::operator=(Track &&) noexcept = default;

#ifdef ENGRAVE_PLAYBACK_HARNESS
thread_local int OfflineRenderSession::fail_after_tracks = -1;
#endif

OfflineRenderSession::OfflineRenderSession(const OutputSpec &spec, AudioResources &resources, const OfflineRenderSettings &config,
                                           loia::UniqueFn<void(const midi::Event &) const> sink)
    : resources_(resources), config_(config), sink_(loia::move(sink)), spec_(spec) {
    session_master_.set_playhead_position(nullptr);
    session_master_.set_output_spec(spec);
    outer_master_.set_output_spec(spec);
    session_signal_.set_output_spec(spec);
    outer_signal_.set_output_spec(spec);
}

OfflineRenderSession::~OfflineRenderSession() {
    cancel_prefetch();
    if (OfflineTiming::enabled()) {
        auto &timing = OfflineTiming::current();
        for (const auto &track : tracks_) {
            timing.synth_total += track.synth_seconds;
            timing.synth_max_track = loia::max(timing.synth_max_track, track.synth_seconds);
        }
        timing.synth_threads = synthesis_threads();
        timing.synth_tracks = tracks_.size();
    }
    OfflineTimer timer(OfflineTiming::current().teardown);
    set_mode(ProcessMode::IDLE);
    tracks_.clear();
    // Account for the aux DSP teardown in the same phase as the former graph.
    reverb_.effects.clear();
    reverb_.slots[0].buffer = {};
}

loia::Expected<void, loia::String> OfflineRenderSession::initialize(Track &track, const TrackParams &params) {
    const loia::usize buf_size = static_cast<loia::usize>(spec_.samples_per_channel) * spec_.audio_channel_count;
    if (!track.slots[0].buffer.try_reserve(buf_size)) {
        return loia::err(loia::String("track buffer allocation failed"));
    }
    track.slots[0].buffer.resize(buf_size);
    track.control.set_playhead_position(nullptr);
    track.control.set_output_spec(spec_);
    track.signal.set_output_spec(spec_);
    for (const auto &entry : params.fx_chain) {
        const auto &fx = entry.second;
        if (!fx.is_valid() || fx.resource_meta.id != muse_reverb_id) continue;
        auto effect = loia::make_box<fx::ReverbProcessor>(fx);
        LOIA_TRY_VOID(effect->init(spec_));
        LOIA_TRY_VOID(effect->set_output_spec(spec_));
        effect->set_mode(ProcessMode::IDLE);
        track.effects.push_back(loia::move(effect));
    }
    track.control.set_volume(params.control.volume);
    track.control.set_pan(params.control.balance);
    track.control.set_muted(params.control.muted);
    track.sends = params.aux_sends;
    return {};
}

loia::Expected<void, loia::String> OfflineRenderSession::add_track(loia::StrView, const mpe::TrackEvents &events,
                                                                   const TrackParams &params) {
    Track track;
    const MidiEventSink sink = sink_ ? MidiEventSink(sink_) : loia::nullopt;
    track.source = loia::make_box<FluidTrackSource>(resources_, config_, spec_, sink, events);
    (*track.source)->set_output_spec(spec_);
    if (const auto applied = (*track.source)->apply_input_params(params.source); !applied) {
        store_limit_ = applied.error();
        return loia::err(loia::String(loia::StrView(applied.error().message)));
    }
    if (!(*track.source)->initialized()) return loia::err(loia::String("invalid synth"));
    (*track.source)->set_mode(ProcessMode::IDLE);
    LOIA_TRY_VOID(initialize(track, params));
    (*track.source)->seek(TimePosition::zero(spec_.sample_rate));
#ifdef ENGRAVE_PLAYBACK_HARNESS
    if (fail_after_tracks == static_cast<int>(tracks_.size())) return loia::err(loia::String("injected allocation failure"));
#endif
    tracks_.push_back(loia::move(track));
    return {};
}

loia::Expected<void, loia::String> OfflineRenderSession::add_aux_track(loia::StrView, const TrackParams &params) {
    if (!has_reverb_) {
        LOIA_TRY_VOID(initialize(reverb_, params));
        has_reverb_ = true;
    } else {
        has_aux2_ = true;
    }
    return {};
}

void OfflineRenderSession::reset_sources() {
    for (auto &track : tracks_) (*track.source)->seek(TimePosition::zero(spec_.sample_rate));
}

void OfflineRenderSession::set_mode(ProcessMode mode) {
    if (mode != ProcessMode::PLAYING_OFFLINE) cancel_prefetch();
    for (auto &track : tracks_) (*track.source)->set_mode(mode);
}

void OfflineRenderSession::cancel_prefetch() noexcept {
    if (!prefetched_frames_) return;
    pool_->abandon();
    prefetched_frames_ = 0;
}

void OfflineRenderSession::set_parallelism(WorkerPool *pool, loia::usize threads) {
    pool_ = pool;
    threads_ = loia::max<loia::usize>(threads, 1);
    granted_workers_.reset();
}

bool OfflineRenderSession::serial_only() {
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Captures write shared streams in track order and phase-tagged allocation counts assume one thread.
    return test::PlaybackCapture::synth || test::PlaybackCapture::track || test::AllocationMetrics::enabled.load() ||
           fail_after_tracks >= 0;
#else
    return false;
#endif
}

loia::usize OfflineRenderSession::active_tracks() const {
    return static_cast<loia::usize>(
        loia::count_if(tracks_.begin(), tracks_.end(), [](const Track &track) { return !track.control.muted(); }));
}

loia::usize OfflineRenderSession::synthesis_threads() const {
    const loia::usize active = active_tracks();
    if (!pool_ || threads_ <= 1 || active <= 1 || serial_only()) return 1;
    loia::usize effective = loia::min(threads_, active);
    if (granted_workers_) {
        if (*granted_workers_ == 0) return 1;
        effective = loia::min(effective, *granted_workers_);
    }
    return effective;
}

void OfflineRenderSession::collect_track_store_limits() noexcept {
    if (store_limit_) return;
    for (const auto &track : tracks_) {
        if (track.limit_error) {
            store_limit_ = track.limit_error;
            return;
        }
    }
}

loia::Expected<void, loia::String> OfflineRenderSession::process_track(Track &track, float *buffer, samples_t frames) {
    if (!track.control.muted()) {
        if (track.source) {
            if (const auto res = (*track.source)->process(buffer, frames); !res) {
                track.limit_error = res.error();
                return loia::err(loia::String(loia::StrView(res.error().message)));
            }
        }
        for (auto &effect : track.effects) {
            if (effect->active()) {
                LOIA_TRY_VOID(effect->process(buffer, frames, 0));
            }
        }
        track.control.process(buffer, frames);
    }
    track.signal.process(buffer, frames);
    return {};
}

loia::Expected<void, loia::String> OfflineRenderSession::render_track(Track &track, samples_t frames, int slot, bool measure) {
    Slot &out = track.slots[slot];
    loia::fill(out.buffer.begin(), out.buffer.begin() + frames * spec_.audio_channel_count, 0.f);
    const loia::TimePoint start = measure ? loia::SteadyClock::now() : loia::TimePoint{};
    LOIA_TRY_VOID(process_track(track, out.buffer.data(), frames));
    if (measure) {
        track.last_seconds = (loia::SteadyClock::now() - start).as_s_f64();
        track.synth_seconds += track.last_seconds;
    }
    out.silent = track.signal.is_silent();
    out.processed = true;
    return {};
}

loia::Expected<void, loia::String> OfflineRenderSession::BlockTask::operator()(loia::usize index) const {
    const ScopedDenormalGuard::WorkerScope fp_guard(self->block_fp_mode_);
    const auto stopping = [pool = self->pool_] { return pool->stopping(); };
    OfflineCancellation cancellation(stopping);
    return self->render_track(self->tracks_[self->order_[index]], self->block_frames_, self->block_slot_, self->block_measure_);
}

loia::Expected<bool, loia::String> OfflineRenderSession::synthesize(samples_t frames, int slot, bool async) {
    loia::usize threads = synthesis_threads();
    // If the OS grants fewer workers than requested (or none), record the actual
    // count; 0 falls back to the ordinary serial loop so the caller's live
    // cancellation scope stays active inside each track.
    if (threads > 1 && !granted_workers_) {
        granted_workers_ = pool_->ensure_workers(threads);
        threads = synthesis_threads();
    }
    // Check prefetch eligibility before sizing the alternate slot so serial
    // renders never allocate unused second buffers.
    if (async && threads <= 1) return false;
    const loia::usize size = frames * spec_.audio_channel_count;
    // Growing a buffer allocates; keep that on the calling thread.
    for (auto &track : tracks_) {
        Slot &out = track.slots[slot];
        out.processed = false;
        if (out.buffer.size() < size) {
            if (!out.buffer.try_reserve(size)) {
                return loia::err(loia::String("track synthesis buffer allocation failed"));
            }
            out.buffer.resize(size);
        }
    }
    const bool measure = threads > 1 || OfflineTiming::enabled();
    loia::Optional<OfflineTimer> timer;
    if (!async) timer.emplace(OfflineTiming::current().synth);
    if (threads <= 1) {
        for (auto &track : tracks_) {
            if (OfflineCancellation::requested()) return true;
            if (auto res = render_track(track, frames, slot, measure); !res) {
                collect_track_store_limits();
                return loia::Unexpected(loia::move(res.error()));
            }
        }
        return true;
    }
    if (!async && OfflineCancellation::requested()) return true;
    // A block lasts as long as its slowest active track, so start the active tracks that were
    // slowest in the previous block first. Muted tracks only clear their signal state and stay
    // on the calling thread. Order affects scheduling only: each track still renders alone.
    order_.clear();
    order_.reserve(tracks_.size());
    for (loia::usize i = 0; i < tracks_.size(); ++i) {
        if (tracks_[i].control.muted()) {
            if (auto res = render_track(tracks_[i], frames, slot, measure); !res) {
                collect_track_store_limits();
                return loia::Unexpected(loia::move(res.error()));
            }
        } else {
            order_.push_back(i);
        }
    }
    loia::sort(order_.begin(), order_.end(), [&](loia::usize a, loia::usize b) noexcept {
        return tracks_[a].last_seconds != tracks_[b].last_seconds ? tracks_[a].last_seconds > tracks_[b].last_seconds : a < b;
    });
    block_frames_ = frames;
    block_slot_ = slot;
    block_measure_ = measure;
    // Capture the coordinator's active FP mode (including rounding mode) for this block so
    // persistent workers match serial synthesis bit-for-bit regardless of pool history.
    block_fp_mode_ = ScopedDenormalGuard::capture_mode();
    if (async) {
        if (OfflineTiming::enabled()) prefetch_start_ = loia::SteadyClock::now();
        if (!pool_->start(threads, order_.size(), block_task_)) return false;
        prefetched_frames_ = frames;
        return true;
    }
    // The caller keeps polling the owner's cancellation while it waits; tasks see only the pool's flag.
    OfflineCancellation::SynthesisScope phase;
    const auto poll = [] { return OfflineCancellation::requested(); };
    WorkerPoolResult pool_res = pool_->run(threads, order_.size(), block_task_, poll);
    if (pool_res.failed()) {
        collect_track_store_limits();
        return loia::err(loia::move(pool_res.error));
    }
    return true;
}

loia::Expected<void, loia::String> OfflineRenderSession::mix(float *out, samples_t frames, int slot) {
    const loia::usize size = frames * spec_.audio_channel_count;
    Slot &reverb = reverb_.slots[0];
    reverb.processed = false;
    if (has_reverb_) {
        if (!reverb.buffer.try_reserve(size)) {
            return loia::err(loia::String("reverb mix buffer allocation failed"));
        }
        reverb.buffer.resize(size);
        loia::fill(reverb.buffer.begin(), reverb.buffer.begin() + size, 0.f);
    }
    for (const auto &track : tracks_) {
        if (OfflineCancellation::requested()) return {};
        const Slot &in = track.slots[slot];
        if (!in.processed || in.silent) continue;
        for (loia::usize i = 0; i < size; ++i) out[i] += in.buffer[i];
        if (!has_reverb_ || track.sends.empty()) continue;
        const auto &send = track.sends[0];
        if (!send.active || engrave::base::is_zero(send.signal_amount)) continue;
        for (loia::usize i = 0; i < size; ++i) reverb.buffer[i] += in.buffer[i] * send.signal_amount;
        reverb.processed = true;
    }
    if (has_reverb_) {
        if (OfflineCancellation::requested()) return {};
        if (reverb.processed || !reverb_.signal.is_silent()) {
            LOIA_TRY_VOID(process_track(reverb_, reverb.buffer.data(), frames));
            if (!reverb_.signal.is_silent())
                for (loia::usize i = 0; i < size; ++i) out[i] += reverb.buffer[i];
        }
    }
    if (has_aux2_ && OfflineCancellation::requested()) return {};
    return {};
}

loia::Expected<void, loia::String> OfflineRenderSession::process(float *out, samples_t frames, samples_t next_frames) {
    bool cancelled = false;
    {
        OfflineCancellation::SynthesisScope phase;
        if (prefetched_frames_) {
            IF_ASSERT_FAILED(prefetched_frames_ == frames) {
                cancel_prefetch();
                return {};
            }
            prefetched_frames_ = 0;
            const auto poll = [] { return OfflineCancellation::requested(); };
            WorkerPoolResult pool_res = pool_->finish(poll);
            if (OfflineTiming::enabled()) OfflineTiming::current().synth += (loia::SteadyClock::now() - prefetch_start_).as_s_f64();
            if (pool_res.failed()) {
                collect_track_store_limits();
                return loia::err(loia::move(pool_res.error));
            }
        } else {
            LOIA_TRY_LET(const bool synth_ok, synthesize(frames, slot_, false));
            loia::ignore = synth_ok;
        }
        cancelled = OfflineCancellation::requested();
    }
    const int slot = slot_;
    if (!cancelled && next_frames) {
        LOIA_TRY_LET(const bool started, synthesize(next_frames, slot ^ 1, true));
        if (started) slot_ = slot ^ 1;
    }
    const loia::TimePoint mix_start = OfflineTiming::enabled() ? loia::SteadyClock::now() : loia::TimePoint{};
    if (!cancelled) {
        LOIA_TRY_VOID(mix(out, frames, slot));
    }
    // A cancelled mixer pull still passed through both master stages in the graph.
    session_master_.process(out, frames);
    session_signal_.process(out, frames);
    outer_master_.process(out, frames);
    outer_signal_.process(out, frames);
    // Count interleaved samples before the encoder can clamp or quantize them.
    const loia::usize size = frames * spec_.audio_channel_count;
    levels_.observe({out, size});
    if (OfflineTiming::enabled()) OfflineTiming::current().mix += (loia::SteadyClock::now() - mix_start).as_s_f64();
    return {};
}
