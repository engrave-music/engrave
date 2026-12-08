/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

#ifndef MUSE_AUDIO_FLUIDSEQUENCER_H
#define MUSE_AUDIO_FLUIDSEQUENCER_H

#include <cstdint>

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/expected.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/unique_fn.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../../miditimeline.h"
#include "midi/midievent.h"
#include "mpe/events.h"
#include "soundmapping.h"

namespace muse::audio::synth {
using engine::Buf;
using engine::CcKey;
using engine::CcKeyHash;
using engine::ChunkSlice;
using engine::is_dedup_eligible_cc;
using engine::MidiTimeline;
using engine::StoreLimit;
using engine::TimedMidiEvent;
using engine::TimelineStream;
using engine::try_checked_grow;
using engine::try_emplace_checked;
using engine::try_reserve_checked;

struct FluidSequencer {
    FluidSequencer() { seek_main_timeline(); }

    // Lowers one track of the flat MPE store; the sequencer keeps only a copy of its dynamics, and
    // nothing borrowed from the store outlives this call
    loia::Expected<void, StoreLimit> load(const mpe::TrackEvents &events) {
        OfflineCancellation::SequencerScope phase;
        invalidate_chunk_plan();
        const auto reset_all = [&] {
            dynamic_layers_.clear();
            dynamic_points_.clear();
            main_stream_events_.clear();
            seek_main_timeline();
        };
        const auto copy = [](auto &destination, const auto &source) -> loia::Expected<bool, StoreLimit> {
            destination.clear();
            if (const auto reserved = mpe::try_reserve_checked(destination, source.size()); !reserved) {
                return loia::Unexpected(reserved.error());
            }
            for (std::size_t i = 0; i < source.size(); ++i) {
                if (i % 4096 == 4095 && OfflineCancellation::requested()) return false;
                if (!mpe::try_emplace_checked(destination, source[i])) {
                    return loia::Unexpected(StoreLimit{});
                }
            }
            return true;
        };
        const auto copied_layers = copy(dynamic_layers_, events.dynamic_layers);
        if (!copied_layers.has_value()) {
            reset_all();
            return loia::Unexpected(copied_layers.error());
        }
        if (!*copied_layers) {
            reset_all();
            return {};
        }
        const auto copied_points = copy(dynamic_points_, events.dynamic_points);
        if (!copied_points.has_value()) {
            reset_all();
            return loia::Unexpected(copied_points.error());
        }
        if (!*copied_points) {
            reset_all();
            return {};
        }

        return update_main_stream_events(events);
    }

    void flush_offstream() { invalidate_chunk_plan(); }

    void set_active(const bool active) {
        if (is_active_ == active) {
            return;
        }

        is_active_ = active;
    }

    bool is_active() const { return is_active_; }

    void set_playback_position(const msecs_t new_playback_position) {
        invalidate_chunk_plan();
        playback_position_ = new_playback_position;
        seek_main_timeline();
    }

    msecs_t playback_position() const { return playback_position_; }

    using OnFlushedCallback = loia::UniqueFn<void() const>;

    void set_on_main_stream_flushed(OnFlushedCallback flushed) { on_main_stream_flushed_ = loia::move(flushed); }

    // Builds the slice plan for the next chunk from the stream active at the start of advance().
    // Each ChunkSlice records its originating stream. Any sequencer mutation (set_playback_position,
    // load, flush_offstream) invalidates chunk_plan_ so stale slices cannot index a mutated or cleared timeline.
    loia::Expected<void, StoreLimit> advance(const msecs_t next_msecs, Buf<ChunkSlice> &plan) {
        plan.clear();

        if (!is_active_) {
            if (!try_emplace_checked(plan, ChunkSlice{0, 0, 0, TimelineStream::OFF})) {
                return loia::Unexpected(StoreLimit{});
            }
            return {};
        }

        // Empty sequence means to continue the previous sequence
        if (!try_emplace_checked(plan, ChunkSlice{playback_position_.raw(), main_stream_events_.cursor, 0, TimelineStream::MAIN})) {
            return loia::Unexpected(StoreLimit{});
        }
        playback_position_ += next_msecs;

        if (main_stream_events_.cursor >= main_stream_events_.events.size()) {
            return {};
        }

        return collect_slices(main_stream_events_, TimelineStream::MAIN, playback_position_.raw(), plan);
    }

    loia::Expected<loia::Span<const ChunkSlice>, StoreLimit> move_playback_forward(const msecs_t next_msecs) {
        if (const auto res = advance(next_msecs, chunk_plan_); !res) {
            chunk_plan_valid_ = false;
            return loia::Unexpected(res.error());
        }
        chunk_plan_valid_ = true;
        return chunk_plan_.as_span();
    }

    loia::Expected<loia::Span<const TimedMidiEvent>, StoreLimit> slice_events(const ChunkSlice &slice) const {
        if (!chunk_plan_valid_) {
            return loia::Unexpected(StoreLimit{"slice plan was invalidated by a sequencer state transition"});
        }
        if (slice.stream == TimelineStream::OFF) {
            if (slice.first != 0 || slice.count != 0) {
                return loia::Unexpected(StoreLimit{"slice range exceeds timeline size"});
            }
            return loia::Span<const TimedMidiEvent>{};
        }
        const auto &events = main_stream_events_.events;
        const auto end = try_checked_grow<TimedMidiEvent>(slice.first, slice.count);
        if (!end) {
            return loia::Unexpected(end.error());
        }
        if (*end > events.size()) {
            return loia::Unexpected(StoreLimit{"slice range exceeds timeline size"});
        }
        return loia::Span<const TimedMidiEvent>{events.data() + slice.first, slice.count};
    }

protected:

    static constexpr std::uint32_t k_sort_block_size = 8192;

    static constexpr std::uint32_t next_sort_block_end(const std::uint32_t offset, const std::uint32_t total) noexcept {
        return offset + loia::min(total - offset, k_sort_block_size);
    }

    static loia::Expected<bool, StoreLimit> bounded_stable_sort(MidiTimeline &timeline) {
        const auto sorted = bounded_stable_sort_by(timeline.events, [](const TimedMidiEvent &entry) { return entry.timestamp; });
        if (!sorted.has_value() || !*sorted) {
            timeline.clear();
        }
        return sorted;
    }

    //! The bounded stable sort of design 4.4 over any trivially copyable buffer, ordered by key(entry): each
    //! k_sort_block_size block is stably sorted, then blocks are merged bottom-up with ties to the lower run,
    //! polling between blocks and every k_sort_block_size merge steps. Equals std::stable_sort. Returns false
    //! when cancelled, with the buffer in an unspecified order.
    template <class T, class Key>
    static loia::Expected<bool, StoreLimit> bounded_stable_sort_by(Buf<T> &events, Key &&key) {
        OfflineCancellation::SequencerScope phase;
        constexpr std::uint32_t k_block_size = k_sort_block_size;
        if (OfflineCancellation::requested()) {
            return false;
        }
        const auto total = static_cast<std::uint32_t>(events.size());
        if (total <= 1) {
            return true;
        }

        const auto by_key = [&key](const T &lhs, const T &rhs) noexcept { return key(lhs) < key(rhs); };

        Buf<T> scratch;
        const std::uint32_t initial_scratch = loia::min(total, k_block_size);
        if (const auto reserved = try_reserve_checked(scratch, total > k_block_size ? total : initial_scratch); !reserved) {
            return loia::Unexpected(reserved.error());
        }
        scratch.resize(initial_scratch);

        for (std::uint32_t offset = 0; offset < total;) {
            if (offset > 0 && OfflineCancellation::requested()) {
                return false;
            }
            const std::uint32_t block_end = next_sort_block_end(offset, total);
            loia::stable_sort(events.begin() + offset, events.begin() + block_end, scratch.begin(), by_key);
            offset = block_end;
        }

        if (OfflineCancellation::requested()) {
            return false;
        }
        if (total <= k_block_size) {
            return true;
        }

        std::uint32_t merge_steps = 0;
        for (std::uint64_t width = k_block_size; width < total; width *= 2) {
            scratch.clear();
            for (std::uint64_t left = 0; left < total; left += 2 * width) {
                const auto mid = static_cast<std::uint32_t>(loia::min<std::uint64_t>(left + width, total));
                const auto right = static_cast<std::uint32_t>(loia::min<std::uint64_t>(left + 2 * width, total));
                auto i = static_cast<std::uint32_t>(left);
                std::uint32_t j = mid;
                while (i < mid && j < right) {
                    if (++merge_steps >= k_block_size) {
                        merge_steps = 0;
                        if (OfflineCancellation::requested()) {
                            return false;
                        }
                    }
                    if (key(events[j]) < key(events[i])) {
                        if (!try_emplace_checked(scratch, events[j++])) {
                            return loia::Unexpected(StoreLimit{});
                        }
                    } else {
                        if (!try_emplace_checked(scratch, events[i++])) {
                            return loia::Unexpected(StoreLimit{});
                        }
                    }
                }
                while (i < mid) {
                    if (++merge_steps >= k_block_size) {
                        merge_steps = 0;
                        if (OfflineCancellation::requested()) {
                            return false;
                        }
                    }
                    if (!try_emplace_checked(scratch, events[i++])) {
                        return loia::Unexpected(StoreLimit{});
                    }
                }
                while (j < right) {
                    if (++merge_steps >= k_block_size) {
                        merge_steps = 0;
                        if (OfflineCancellation::requested()) {
                            return false;
                        }
                    }
                    if (!try_emplace_checked(scratch, events[j++])) {
                        return loia::Unexpected(StoreLimit{});
                    }
                }
            }
            loia::swap(events, scratch);
        }
        return true;
    }

    static bool dedup_timeline(MidiTimeline &timeline) {
        OfflineCancellation::SequencerScope phase;
        constexpr std::uint32_t k_poll_stride = 4096;
        if (OfflineCancellation::requested()) {
            timeline.clear();
            return false;
        }
        auto &events = timeline.events;
        const auto total = static_cast<std::uint32_t>(events.size());
        if (total <= 1) {
            return true;
        }

        loia::HashSet<CcKey, CcKeyHash> seen;
        std::uint32_t write = 0;
        std::uint32_t work = 0;

        for (std::uint32_t bucket_start = 0; bucket_start < total;) {
            const mpe::timestamp_t bucket_time = events[bucket_start].timestamp;
            seen.clear();

            std::uint32_t i = bucket_start;
            for (; i < total && events[i].timestamp == bucket_time; ++i) {
                if (++work >= k_poll_stride) {
                    work = 0;
                    if (OfflineCancellation::requested()) {
                        timeline.clear();
                        return false;
                    }
                }
                const midi::Event &ev = events[i].event;
                if (is_dedup_eligible_cc(ev)) {
                    const CcKey key{ev.opcode(), ev.channel(), ev.index(), ev.data()};
                    if (!seen.insert(key).second) {
                        continue;
                    }
                }
                if (write != i) {
                    events[write] = events[i];
                }
                ++write;
            }
            bucket_start = i;
        }

        events.resize(write);
        return true;
    }

    void invalidate_chunk_plan() {
        chunk_plan_.clear();
        chunk_plan_valid_ = false;
    }

    void seek_main_timeline() { main_stream_events_.seek(playback_position_.raw()); }

    static loia::Expected<void, StoreLimit> collect_slices(MidiTimeline &timeline, const TimelineStream stream,
                                                           const mpe::timestamp_t limit, Buf<ChunkSlice> &plan) {
        const auto total = static_cast<std::uint32_t>(timeline.events.size());
        while (timeline.cursor < total && timeline.events[timeline.cursor].timestamp <= limit) {
            if (OfflineCancellation::requested()) return {};
            const mpe::timestamp_t at = timeline.events[timeline.cursor].timestamp;
            const std::uint32_t first = timeline.cursor;
            while (timeline.cursor < total && timeline.events[timeline.cursor].timestamp == at) {
                if (OfflineCancellation::requested()) return {};
                ++timeline.cursor;
            }
            const std::uint32_t count = timeline.cursor - first;
            if (plan.back().at == at) {
                if (plan.back().count == 0) {
                    plan.back().first = first;
                }
                const auto new_count = try_checked_grow<TimedMidiEvent>(plan.back().count, count);
                if (!new_count) {
                    return loia::Unexpected(new_count.error());
                }
                plan.back().count = *new_count;
                if (const auto end = try_checked_grow<TimedMidiEvent>(plan.back().first, plan.back().count); !end) {
                    return loia::Unexpected(end.error());
                }
            } else {
                if (const auto end = try_checked_grow<TimedMidiEvent>(first, count); !end) {
                    return loia::Unexpected(end.error());
                }
                if (!try_emplace_checked(plan, ChunkSlice{at, first, count, stream})) {
                    return loia::Unexpected(StoreLimit{});
                }
            }
        }
        return {};
    }

    mutable msecs_t playback_position_ = 0;

    MidiTimeline main_stream_events_;
    Buf<ChunkSlice> chunk_plan_;
    bool chunk_plan_valid_ = false;

    // Offline loading lowers MPE events once; only dynamics are needed by seeks (copied out of the flat store).
    Buf<mpe::DynamicLayer> dynamic_layers_; // ascending layer
    Buf<mpe::DynamicPoint> dynamic_points_;

    loia::Expected<loia::Span<const mpe::DynamicPoint>, StoreLimit> layer_points(const mpe::DynamicLayer &layer) const noexcept {
        return mpe::checked_span(dynamic_points_, layer.points);
    }

    bool is_active_ = false;

    OnFlushedCallback on_main_stream_flushed_;

public:
    void init(const mpe::PlaybackSetupData &setup_data, const loia::Optional<midi::Program> &program_override, bool use_dynamic_events,
              midi::channel_t max_channels);

    struct ChannelExpressionLevel {
        midi::channel_t channel = 0;
        int level = 0;
    };

    bool uses_dynamic_events() const;
    loia::Expected<loia::Vec<ChannelExpressionLevel>, StoreLimit> current_expression_levels() const;
    int natural_expression_level() const;

    const ChannelMap &channels() const;
    void set_on_channel_added(loia::UniqueFn<void(midi::channel_t, const midi::Program &) const> on_channel_added);
    int last_staff() const;

private:
    loia::Expected<void, StoreLimit> update_main_stream_events(const mpe::TrackEvents &events);

    using SostenutoTimeAndDurations = loia::Array<engine::Buf<mpe::TimestampAndDuration>, k_fluid_channel_count>;

    //! A note's position in (group, seq) order: its legacy group key and its index in TrackEvents::notes
    struct NoteOrder {
        mpe::timestamp_t group_timestamp = 0;
        std::uint32_t index = 0;
    };

    loia::Expected<bool, StoreLimit> add_playback_events(engine::MidiTimeline &destination, const mpe::TrackEvents &events,
                                                         bool is_main_stream);
    loia::Expected<bool, StoreLimit> add_dynamic_events(engine::MidiTimeline &destination);
    loia::Expected<bool, StoreLimit> add_note_event(engine::MidiTimeline &destination, const mpe::TrackEvents &events,
                                                    const mpe::NoteRecord &note, SostenutoTimeAndDurations &sostenuto_time_and_durations,
                                                    bool is_main_stream);
    loia::Expected<void, StoreLimit> add_pedal_event(engine::MidiTimeline &destination, const mpe::ArticulationRecord &articulation,
                                                     midi::channel_t channel_idx);
    loia::Expected<void, StoreLimit> add_control_change(engine::MidiTimeline &destination, mpe::timestamp_t timestamp, int midi_control_idx,
                                                        midi::channel_t channel_idx, std::uint32_t value);
    loia::Expected<bool, StoreLimit> add_pitch_curve(engine::MidiTimeline &destination, const mpe::NoteRecord &note,
                                                     loia::Span<const mpe::CurvePoint> pitch_curve,
                                                     const mpe::ArticulationRecord &articulation, midi::channel_t channel_idx);
    loia::Expected<void, StoreLimit> add_pitch_bend(engine::MidiTimeline &destination, mpe::timestamp_t timestamp,
                                                    midi::channel_t channel_idx, std::uint32_t value);
    loia::Expected<bool, StoreLimit> add_sostenuto_events(engine::MidiTimeline &destination,
                                                          const SostenutoTimeAndDurations &sostenuto_time_and_durations);

    midi::note_idx_t note_index(mpe::pitch_level_t pitch_level) const;
    midi::tuning_t note_tuning(mpe::pitch_level_t nominal_pitch_level, int note_idx) const;
    midi::velocity_t note_velocity(const mpe::NoteRecord &note, loia::Span<const mpe::CurvePoint> expression_curve) const;
    int expression_level(mpe::dynamic_level_t dynamic_level) const;
    int pitch_bend_level(mpe::pitch_level_t pitch_level) const;

    mutable ChannelMap channels_;
    bool use_dynamic_events_ = false;
    int last_staff_ = -1;
};
} // namespace muse::audio::synth

#endif // MUSE_AUDIO_FLUIDSEQUENCER_H
