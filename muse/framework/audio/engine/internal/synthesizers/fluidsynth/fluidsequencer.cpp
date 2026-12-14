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

module;

#include <loia/macros/try.h>

module muse.audio;

import loia;
import muse.global;
import muse.mpe;

using namespace muse;
using namespace muse::audio;
using namespace muse::audio::synth;
using namespace muse::midi;
using namespace muse::mpe;

static constexpr loia::u32 ctrl_on = 127;
static constexpr loia::u32 ctrl_off = 0;

loia::Expected<void, StoreLimit> FluidSequencer::load(const mpe::TrackEvents &events) {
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
        for (loia::usize i = 0; i < source.size(); ++i) {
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

loia::Expected<void, StoreLimit> FluidSequencer::advance(const msecs_t next_msecs, Buf<ChunkSlice> &plan) {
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

loia::Expected<loia::Span<const ChunkSlice>, StoreLimit> FluidSequencer::move_playback_forward(const msecs_t next_msecs) {
    if (const auto res = advance(next_msecs, chunk_plan_); !res) {
        chunk_plan_valid_ = false;
        return loia::Unexpected(res.error());
    }
    chunk_plan_valid_ = true;
    return chunk_plan_.as_span();
}

loia::Expected<loia::Span<const TimedMidiEvent>, StoreLimit> FluidSequencer::slice_events(const ChunkSlice &slice) const {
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

template <class T, class Key>
loia::Expected<bool, StoreLimit> FluidSequencer::bounded_stable_sort_by(Buf<T> &events, Key &&key) {
    OfflineCancellation::SequencerScope phase;
    constexpr loia::u32 k_block_size = k_sort_block_size;
    if (OfflineCancellation::requested()) {
        return false;
    }
    const auto total = static_cast<loia::u32>(events.size());
    if (total <= 1) {
        return true;
    }

    const auto by_key = [&key](const T &lhs, const T &rhs) noexcept { return key(lhs) < key(rhs); };

    Buf<T> scratch;
    const loia::u32 initial_scratch = loia::min(total, k_block_size);
    if (const auto reserved = try_reserve_checked(scratch, total > k_block_size ? total : initial_scratch); !reserved) {
        return loia::Unexpected(reserved.error());
    }
    scratch.resize(initial_scratch);

    for (loia::u32 offset = 0; offset < total;) {
        if (offset > 0 && OfflineCancellation::requested()) {
            return false;
        }
        const loia::u32 block_end = next_sort_block_end(offset, total);
        loia::stable_sort(events.begin() + offset, events.begin() + block_end, scratch.begin(), by_key);
        offset = block_end;
    }

    if (OfflineCancellation::requested()) {
        return false;
    }
    if (total <= k_block_size) {
        return true;
    }

    loia::u32 merge_steps = 0;
    for (loia::u64 width = k_block_size; width < total; width *= 2) {
        scratch.clear();
        for (loia::u64 left = 0; left < total; left += 2 * width) {
            const auto mid = static_cast<loia::u32>(loia::min<loia::u64>(left + width, total));
            const auto right = static_cast<loia::u32>(loia::min<loia::u64>(left + 2 * width, total));
            auto i = static_cast<loia::u32>(left);
            loia::u32 j = mid;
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

loia::Expected<bool, StoreLimit> FluidSequencer::bounded_stable_sort(MidiTimeline &timeline) {
    const auto sorted = bounded_stable_sort_by(timeline.events, [](const TimedMidiEvent &entry) { return entry.timestamp; });
    if (!sorted.has_value() || !*sorted) {
        timeline.clear();
    }
    return sorted;
}

bool FluidSequencer::dedup_timeline(MidiTimeline &timeline) {
    OfflineCancellation::SequencerScope phase;
    constexpr loia::u32 k_poll_stride = 4096;
    if (OfflineCancellation::requested()) {
        timeline.clear();
        return false;
    }
    auto &events = timeline.events;
    const auto total = static_cast<loia::u32>(events.size());
    if (total <= 1) {
        return true;
    }

    loia::HashSet<CcKey, CcKeyHash> seen;
    loia::u32 write = 0;
    loia::u32 work = 0;

    for (loia::u32 bucket_start = 0; bucket_start < total;) {
        const mpe::timestamp_t bucket_time = events[bucket_start].timestamp;
        seen.clear();

        loia::u32 i = bucket_start;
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

loia::Expected<void, StoreLimit> FluidSequencer::collect_slices(MidiTimeline &timeline, const TimelineStream stream,
                                                                const mpe::timestamp_t limit, Buf<ChunkSlice> &plan) {
    const auto total = static_cast<loia::u32>(timeline.events.size());
    while (timeline.cursor < total && timeline.events[timeline.cursor].timestamp <= limit) {
        if (OfflineCancellation::requested()) return {};
        const mpe::timestamp_t at = timeline.events[timeline.cursor].timestamp;
        const loia::u32 first = timeline.cursor;
        while (timeline.cursor < total && timeline.events[timeline.cursor].timestamp == at) {
            if (OfflineCancellation::requested()) return {};
            ++timeline.cursor;
        }
        const loia::u32 count = timeline.cursor - first;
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

void FluidSequencer::init(const PlaybackSetupData &setup_data, const loia::Optional<midi::Program> &program_override,
                          bool use_dynamic_events, const channel_t max_channels) {

    channels_.init(setup_data, program_override, max_channels);
    use_dynamic_events_ = use_dynamic_events;
}

bool FluidSequencer::uses_dynamic_events() const { return use_dynamic_events_; }

loia::Expected<loia::Vec<FluidSequencer::ChannelExpressionLevel>, StoreLimit> FluidSequencer::current_expression_levels() const {
    loia::Vec<ChannelExpressionLevel> result;

    if (!use_dynamic_events_) {
        return result;
    }

    for (const mpe::DynamicLayer &layer : dynamic_layers_) {
        LOIA_TRY_LET(const loia::Span<const mpe::DynamicPoint> curve, layer_points(layer));
        if (curve.empty()) {
            continue;
        }

        auto voice_it = channels_.data().find(layer.layer);
        if (voice_it == channels_.data().cend()) {
            continue;
        }

        const int level = expression_level(mpe::dynamic_level_from_normalized(mpe::evaluate_curve_at(curve, playback_position_)));
        for (const auto &[_, mapping] : voice_it->second) {
            result.push_back({mapping.first, level});
        }
    }

    return result;
}

int FluidSequencer::natural_expression_level() const {
    static const int natural_exp_lvl = expression_level(dynamic_level_from_type(DynamicType::NATURAL));
    return natural_exp_lvl;
}

loia::Expected<void, StoreLimit> FluidSequencer::update_main_stream_events(const mpe::TrackEvents &events) {
    main_stream_events_.clear();

    if (on_main_stream_flushed_) {
        on_main_stream_flushed_();
    }

    const auto clear_and_seek = [&] {
        main_stream_events_.clear();
        seek_main_timeline();
    };

    const auto added = add_playback_events(main_stream_events_, events, true /*isMainStream*/);
    if (!added.has_value()) {
        clear_and_seek();
        return loia::Unexpected(added.error());
    }
    if (!*added) {
        clear_and_seek();
        return {};
    }

    if (use_dynamic_events_) {
        const auto dyn = add_dynamic_events(main_stream_events_);
        if (!dyn.has_value()) {
            clear_and_seek();
            return loia::Unexpected(dyn.error());
        }
        if (!*dyn) {
            clear_and_seek();
            return {};
        }
    }

    const auto sorted = bounded_stable_sort(main_stream_events_);
    if (!sorted.has_value()) {
        clear_and_seek();
        return loia::Unexpected(sorted.error());
    }
    if (!*sorted || !dedup_timeline(main_stream_events_)) {
        clear_and_seek();
        return {};
    }

#ifdef ENGRAVE_PLAYBACK_HARNESS
    if (test::PlaybackCapture::synth) {
        loia::StrBuf out;
        loia::format_to(out, "timeline {}\n", test::PlaybackCapture::id(this));
        const auto &flat = main_stream_events_.events;
        const auto total = static_cast<loia::u32>(flat.size());
        for (loia::u32 i = 0; i < total;) {
            const mpe::timestamp_t at = flat[i].timestamp;
            loia::u32 j = i + 1;
            while (j < total && flat[j].timestamp == at) {
                ++j;
            }
            loia::format_to(out, "group {} {}\n", at, j - i);
            for (loia::u32 k = i; k < j; ++k) {
                const auto *words = flat[k].event.midi20_words();
                loia::format_to(out, "midi {} {} {} {}\n", words[0], words[1], words[2], words[3]);
            }
            i = j;
        }
        test::PlaybackCapture::synth(out.view());
    }
#endif
    seek_main_timeline();
    return {};
}

const ChannelMap &FluidSequencer::channels() const { return channels_; }

void FluidSequencer::set_on_channel_added(loia::UniqueFn<void(midi::channel_t, const midi::Program &) const> on_channel_added) {
    channels_.on_channel_added = loia::move(on_channel_added);
}

int FluidSequencer::last_staff() const { return last_staff_; }

loia::Expected<bool, StoreLimit> FluidSequencer::add_playback_events(engine::MidiTimeline &destination, const mpe::TrackEvents &events,
                                                                     const bool is_main_stream) {
    OfflineCancellation::SequencerScope phase;
    SostenutoTimeAndDurations sostenuto_time_and_durations;

    // The legacy map order is (group, seq). Notes are stored in emission (seq) order, so a stable order by
    // group is the map order; tracks whose groups were emitted in ascending order (the usual walk) need no
    // sort. Cold events and empty groups lower to no MIDI event and are skipped
    const auto total = static_cast<loia::u32>(events.notes.size());
    bool ascending = true;
    for (loia::u32 i = 1; i < total; ++i) {
        if (i % 4096 == 0 && OfflineCancellation::requested()) {
            destination.clear();
            return false;
        }
        if (events.notes[i].group_timestamp < events.notes[i - 1].group_timestamp) {
            ascending = false;
            break;
        }
    }

    engine::Buf<NoteOrder> order;
    if (!ascending) {
        if (const auto reserved = engine::try_reserve_checked(order, total); !reserved) {
            destination.clear();
            return loia::Unexpected(reserved.error());
        }
        for (loia::u32 i = 0; i < total; ++i) {
            if (i % 4096 == 4095 && OfflineCancellation::requested()) {
                destination.clear();
                return false;
            }
            if (!engine::try_emplace_checked(order, NoteOrder{events.notes[i].group_timestamp, i})) {
                destination.clear();
                return loia::Unexpected(StoreLimit{});
            }
        }
        const auto sorted = bounded_stable_sort_by(order, [](const NoteOrder &entry) { return entry.group_timestamp; });
        if (!sorted.has_value()) {
            destination.clear();
            return loia::Unexpected(sorted.error());
        }
        if (!*sorted) {
            destination.clear();
            return false;
        }
    }

    for (loia::u32 i = 0; i < total; ++i) {
        if (OfflineCancellation::requested()) {
            destination.clear();
            return false;
        }
        const mpe::NoteRecord &note = events.notes[ascending ? i : order[i].index];
        const auto note_res = add_note_event(destination, events, note, sostenuto_time_and_durations, is_main_stream);
        if (!note_res.has_value()) {
            destination.clear();
            return loia::Unexpected(note_res.error());
        }
        if (!*note_res) {
            destination.clear();
            return false;
        }
    }

    return add_sostenuto_events(destination, sostenuto_time_and_durations);
}

loia::Expected<bool, StoreLimit> FluidSequencer::add_dynamic_events(engine::MidiTimeline &destination) {
    OfflineCancellation::SequencerScope phase;
    constexpr mpe::timestamp_t step_interval_us = 30000;
    constexpr loia::u32 k_poll_stride = 4096;
    loia::u32 sample_steps = 0;
    bool cancelled = false;
    loia::Optional<StoreLimit> limit_error;

    for (const mpe::DynamicLayer &layer : dynamic_layers_) {
        if (OfflineCancellation::requested()) {
            destination.clear();
            return false;
        }
        const auto curve = layer_points(layer);
        if (!curve) {
            destination.clear();
            return loia::Unexpected(curve.error());
        }
        auto voice_it = channels_.data().find(layer.layer);
        if (voice_it == channels_.data().cend()) {
            continue;
        }

        loia::BitSet<k_fluid_channel_count> channels;
        for (const auto &[_, mapping] : voice_it->second) {
            if (mapping.first >= k_fluid_channel_count) {
                loia::panic("ChannelMap channel exceeds FluidSynth channel limit");
            }
            channels.set(mapping.first);
        }

        loia::Optional<int> last_level;

        mpe::resample_curve(*curve, step_interval_us, [&](mpe::timestamp_t t, muse::real_t normalized) -> bool {
            if (++sample_steps >= k_poll_stride) {
                sample_steps = 0;
                if (OfflineCancellation::requested()) {
                    cancelled = true;
                    return false;
                }
            }
            const int level = expression_level(mpe::dynamic_level_from_normalized(normalized));
            if (last_level == level) {
                return true;
            }
            last_level = level;

            for (channel_t channel_idx = 0; channel_idx < k_fluid_channel_count; ++channel_idx) {
                if (!channels.test(channel_idx)) {
                    continue;
                }
                midi::Event event(Event::Opcode::CONTROL_CHANGE, Event::MessageType::CHANNEL_VOICE10);
                event.set_channel(channel_idx);
                event.set_index(midi::expression_controller);
                event.set_data(level);
                if (!engine::try_emplace_checked(destination.events, engine::TimedMidiEvent{t, event})) {
                    limit_error = StoreLimit{};
                    return false;
                }
            }
            return true;
        });

        if (limit_error) {
            destination.clear();
            return loia::Unexpected(*limit_error);
        }
        if (cancelled) {
            destination.clear();
            return false;
        }
    }

    return true;
}

loia::Expected<bool, StoreLimit> FluidSequencer::add_note_event(engine::MidiTimeline &destination, const mpe::TrackEvents &events,
                                                                const mpe::NoteRecord &note,
                                                                SostenutoTimeAndDurations &sostenuto_time_and_durations,
                                                                const bool is_main_stream) {
    LOIA_TRY_LET(const loia::Span<const mpe::ArticulationRecord> articulations, events.note_articulations(note));
    LOIA_TRY_LET(const loia::Span<const mpe::CurvePoint> pitch_curve, events.pitch_curve(note));
    LOIA_TRY_LET(const loia::Span<const mpe::CurvePoint> expression_curve, events.expression_curve(note));
    const channel_t channel_idx = channels_.resolve_channel_for_event(note, articulations);
    const note_idx_t note_idx = note_index(note.nominal_pitch_level);
    const velocity_t velocity = note_velocity(note, expression_curve);
    const tuning_t tuning = note_tuning(note.nominal_pitch_level, note_idx);

    // Assumption: 1:1 mapping between staff and instrument and FluidSynth and FluidSequencer instances.
    // So staffLayerIndex is constant. It changes only when moving staffs.
    last_staff_ = note.staff_layer;

    const bool has_start = note.actual_duration > 0;
    const bool has_end = note.actual_duration != mpe::infinite_duration;

    if (has_start) {
        if (use_dynamic_events_ && !is_main_stream) {
            midi::Event expression_event(Event::Opcode::CONTROL_CHANGE, Event::MessageType::CHANNEL_VOICE10);
            expression_event.set_channel(channel_idx);
            expression_event.set_index(midi::expression_controller);
            expression_event.set_data(expression_level(note.nominal_dynamic_level));
            if (!engine::try_emplace_checked(destination.events, engine::TimedMidiEvent{note.actual_timestamp, expression_event})) {
                return loia::Unexpected(StoreLimit{});
            }
        }

        midi::Event note_on(Event::Opcode::NOTE_ON, Event::MessageType::CHANNEL_VOICE20);
        note_on.set_channel(channel_idx);
        note_on.set_note(note_idx);
        note_on.set_velocity16(velocity);
        note_on.set_pitch_note(note_idx, tuning);

        if (!engine::try_emplace_checked(destination.events, engine::TimedMidiEvent{note.actual_timestamp, note_on})) {
            return loia::Unexpected(StoreLimit{});
        }
    }

    if (has_end) {
        midi::Event note_off(Event::Opcode::NOTE_OFF, Event::MessageType::CHANNEL_VOICE20);
        note_off.set_channel(channel_idx);
        note_off.set_note(note_idx);
        note_off.set_pitch_note(note_idx, tuning);

        const timestamp_t timestamp_to = note.actual_timestamp + note.actual_duration;
        if (!engine::try_emplace_checked(destination.events, engine::TimedMidiEvent{timestamp_to, note_off})) {
            return loia::Unexpected(StoreLimit{});
        }
    }

    // The emitter validates the articulation key against its type.
    for (const mpe::ArticulationRecord &meta : articulations) {
        if (meta.type == ArticulationType::STANDARD) {
            continue;
        }

        if (!pitch_curve.empty() && muse::contains(::muse::audio::synth::bend_supported_types, meta.type)) {
            LOIA_TRY_LET(const bool pitch_ok, add_pitch_curve(destination, note, pitch_curve, meta, channel_idx));
            if (!pitch_ok) {
                return false;
            }
            continue;
        }

        if (muse::contains(::muse::audio::synth::sustain_pedal_cc_supported_types, meta.type)) {
            LOIA_TRY_VOID(add_pedal_event(destination, meta, channel_idx));
            continue;
        }

        if (muse::contains(::muse::audio::synth::sostenuto_pedal_cc_supported_types, meta.type)) {
            if (channel_idx >= k_fluid_channel_count) {
                loia::panic("ChannelMap channel exceeds FluidSynth channel limit");
            }
            const mpe::timestamp_t timestamp =
                note.actual_timestamp + note.actual_duration * 0.1; // add offset for Sostenuto to take effect
            if (!engine::try_emplace_checked(sostenuto_time_and_durations[channel_idx],
                                             TimestampAndDuration{timestamp, meta.overall_duration})) {
                return loia::Unexpected(StoreLimit{});
            }
            continue;
        }
    }

    return true;
}

loia::Expected<void, StoreLimit> FluidSequencer::add_pedal_event(engine::MidiTimeline &destination, const mpe::ArticulationRecord &meta,
                                                                 const channel_t channel_idx) {
    //! NOTE: Endless pedals are not currently supported by SND instrument
    //! Otherwise, we will get infinite sustain
    if (use_dynamic_events_ && meta.has_start() && !meta.has_end()) {
        return {};
    }

    if (meta.has_start()) {
        LOIA_TRY_VOID(add_control_change(destination, meta.timestamp, midi::sustain_pedal_controller, channel_idx, ::ctrl_on));
    }

    if (meta.has_end()) {
        LOIA_TRY_VOID(add_control_change(destination, meta.timestamp + meta.overall_duration, midi::sustain_pedal_controller, channel_idx,
                                         ::ctrl_off));
    }

    return {};
}

loia::Expected<void, StoreLimit> FluidSequencer::add_control_change(engine::MidiTimeline &destination, const mpe::timestamp_t timestamp,
                                                                    const int midi_control_idx, const channel_t channel_idx,
                                                                    const loia::u32 value) {
    midi::Event cc(Event::Opcode::CONTROL_CHANGE, Event::MessageType::CHANNEL_VOICE10);
    cc.set_index(midi_control_idx);
    cc.set_channel(channel_idx);
    cc.set_data(value);

    if (!engine::try_emplace_checked(destination.events, engine::TimedMidiEvent{timestamp, cc})) {
        return loia::Unexpected(StoreLimit{});
    }
    return {};
}

loia::Expected<bool, StoreLimit> FluidSequencer::add_pitch_curve(engine::MidiTimeline &destination, const mpe::NoteRecord &note,
                                                                 const loia::Span<const mpe::CurvePoint> pitch_curve,
                                                                 const mpe::ArticulationRecord &art_meta, const channel_t channel_idx) {
    constexpr loia::u32 k_poll_stride = 4096;
    loia::u32 work = 0;

    const timestamp_t note_timestamp_to = note.actual_timestamp + note.actual_duration;
    const timestamp_t pitch_bend_timestamp_to = loia::min(art_meta.timestamp + art_meta.overall_duration, note_timestamp_to);

    LOIA_TRY_VOID(add_pitch_bend(destination, pitch_bend_timestamp_to, channel_idx, 8192));

    auto curr_it = pitch_curve.begin();
    auto next_it = curr_it + 1;
    auto end_it = pitch_curve.end();

    int prev_bend_value = -1;

    for (; next_it != end_it; curr_it = next_it, next_it = curr_it + 1) {
        const int curr_value = pitch_bend_level(curr_it->value);
        const int next_value = pitch_bend_level(next_it->value);

        const timestamp_t curr_time = art_meta.timestamp + art_meta.overall_duration * percentage_to_factor(curr_it->at);
        const timestamp_t next_time = art_meta.timestamp + art_meta.overall_duration * percentage_to_factor(next_it->at);

        using namespace muse::interpolation;
        const Point curr_point{static_cast<double>(curr_time), static_cast<double>(curr_value)};
        const Point next_point{static_cast<double>(next_time), static_cast<double>(next_value)};

        //! NOTE: Increasing this number results in fewer points being interpolated
        constexpr mpe::pitch_level_t point_weight = mpe::pitch_level_step / 25;
        loia::usize point_count = loia::abs(next_it->value - curr_it->value) / point_weight;
        point_count = loia::max(point_count, loia::usize(1));

        const auto points = lerp(curr_point, next_point, point_count);

        for (const Point &point : points) {
            if (++work >= k_poll_stride) {
                work = 0;
                if (OfflineCancellation::requested()) {
                    destination.clear();
                    return false;
                }
            }
            const timestamp_t time = static_cast<timestamp_t>(loia::round(point.x));
            const int bend_value = static_cast<int>(loia::round(point.y));

            if (time < pitch_bend_timestamp_to && bend_value != prev_bend_value) {
                LOIA_TRY_VOID(add_pitch_bend(destination, time, channel_idx, bend_value));
            }

            prev_bend_value = bend_value;
        }
    }

    return true;
}

loia::Expected<void, StoreLimit> FluidSequencer::add_pitch_bend(engine::MidiTimeline &destination, const mpe::timestamp_t timestamp,
                                                                const midi::channel_t channel_idx, const loia::u32 value) {
    midi::Event event(Event::Opcode::PITCH_BEND, Event::MessageType::CHANNEL_VOICE10);
    event.set_channel(channel_idx);
    event.set_data(value);
    if (!engine::try_emplace_checked(destination.events, engine::TimedMidiEvent{timestamp, event})) {
        return loia::Unexpected(StoreLimit{});
    }
    return {};
}

loia::Expected<bool, StoreLimit> FluidSequencer::add_sostenuto_events(engine::MidiTimeline &destination,
                                                                      const SostenutoTimeAndDurations &sostenuto_time_and_durations) {
    constexpr loia::u32 k_poll_stride = 4096;
    loia::u32 work = 0;

    for (channel_t channel_idx = 0; channel_idx < k_fluid_channel_count; ++channel_idx) {
        const auto &channel_events = sostenuto_time_and_durations[channel_idx];
        if (channel_events.empty()) {
            continue;
        }
        if (OfflineCancellation::requested()) {
            destination.clear();
            return false;
        }
        for (loia::usize i = 0; i < channel_events.size(); ++i) {
            if (++work >= k_poll_stride) {
                work = 0;
                if (OfflineCancellation::requested()) {
                    destination.clear();
                    return false;
                }
            }
            const TimestampAndDuration &current_tn_d = channel_events[i];
            const timestamp_t timestamp_to = current_tn_d.timestamp + current_tn_d.duration;

            LOIA_TRY_VOID(
                add_control_change(destination, current_tn_d.timestamp, midi::sostenuto_pedal_controller, channel_idx, ::ctrl_on));

            if (i == channel_events.size() - 1) {
                LOIA_TRY_VOID(add_control_change(destination, timestamp_to, midi::sostenuto_pedal_controller, channel_idx, ::ctrl_off));
                continue;
            }

            const TimestampAndDuration &next_tn_d = channel_events[i + 1];
            if (timestamp_to <= next_tn_d.timestamp) { // handle potential overlap
                LOIA_TRY_VOID(add_control_change(destination, timestamp_to, midi::sostenuto_pedal_controller, channel_idx, ::ctrl_off));
            }
        }
    }

    return true;
}

note_idx_t FluidSequencer::note_index(const mpe::pitch_level_t pitch_level) const {
    float step_count = mpe::zero_pitch_level_midi_equivalent + pitch_level / static_cast<float>(mpe::pitch_level_step);

    return loia::clamp(step_count, 0.f, 127.f);
}

tuning_t FluidSequencer::note_tuning(const mpe::pitch_level_t nominal_pitch_level, const int note_idx) const {
    int semitones_count = note_idx - mpe::zero_pitch_level_midi_equivalent;

    mpe::pitch_level_t tuning_pitch_level = nominal_pitch_level - semitones_count * mpe::pitch_level_step;

    return tuning_pitch_level / static_cast<float>(mpe::pitch_level_step);
}

velocity_t FluidSequencer::note_velocity(const mpe::NoteRecord &note, const loia::Span<const mpe::CurvePoint> expression_curve) const {
    static constexpr midi::velocity_t max_supported_velocity = loia::max_value<midi::velocity_t>();

    if (note.velocity_override.has_value()) {
        velocity_t velocity = real_round(note.velocity_override.value() * max_supported_velocity, 0);
        return loia::clamp<velocity_t>(velocity, 0, max_supported_velocity);
    }

    if (use_dynamic_events_) {
        float fraction = expression_curve.empty() ? 0.5f : mpe::velocity_fraction(expression_curve);
        velocity_t result = real_round(fraction * max_supported_velocity * note.velocity_scale, 0);
        return loia::clamp<velocity_t>(result, 0, max_supported_velocity);
    }

    dynamic_level_t dynamic_level = expression_curve.empty() ? note.nominal_dynamic_level : mpe::max_amplitude_level(expression_curve);
    const int velocity = real_round(expression_level(dynamic_level) * note.velocity_scale, 0);
    return velocity << 9; // midi::Event::scaleUp(7,16)
}

int FluidSequencer::expression_level(const mpe::dynamic_level_t dynamic_level) const {
    static constexpr mpe::dynamic_level_t min_supported_dynamics_level = mpe::dynamic_level_from_type(DynamicType::PPP);
    static constexpr mpe::dynamic_level_t max_supported_dynamics_level = mpe::dynamic_level_from_type(DynamicType::FFF);
    static constexpr int min_supported_volume = 16;  // MIDI equivalent for PPP
    static constexpr int max_supported_volume = 127; // MIDI equivalent for FFF
    static constexpr int volume_step = 16;

    if (dynamic_level <= min_supported_dynamics_level) {
        return min_supported_volume;
    }

    if (dynamic_level >= max_supported_dynamics_level) {
        return max_supported_volume;
    }

    float step_count = ((dynamic_level - min_supported_dynamics_level) / static_cast<float>(mpe::dynamic_level_step));

    if (dynamic_level == mpe::dynamic_level_from_type(DynamicType::NATURAL)) {
        step_count -= 0.5;
    }

    dynamic_level_t result = real_round(min_supported_volume + (step_count * volume_step), 0);

    return loia::clamp((int) result, min_supported_volume, max_supported_volume);
}

int FluidSequencer::pitch_bend_level(const mpe::pitch_level_t pitch_level) const {
    static constexpr int pitch_bend_semitone_step = 4096 / 12;

    float pitch_level_steps = pitch_level / static_cast<float>(mpe::pitch_level_step);

    int offset = pitch_level_steps * pitch_bend_semitone_step;

    return loia::clamp(8192 + offset, 0, 16383);
}
