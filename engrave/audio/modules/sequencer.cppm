// SPDX-License-Identifier: GPL-3.0-only
export module engrave.audio:sequencer;

import :midi;
import :types;
import :soundmapping;
import loia;
import engrave.base;
import engrave.mpe;

export namespace engrave::base::audio::engine {
// The checked uint32 buffer helpers are shared with the flat MPE store
using mpe::Buf;
using mpe::StoreLimit;
using mpe::try_checked_grow;
using mpe::try_emplace_checked;
using mpe::try_reserve_checked;

struct TimedMidiEvent {
    mpe::timestamp_t timestamp = 0;
    midi::Event event;
};

static_assert(loia::is_trivially_copyable_v<TimedMidiEvent>);
static_assert(sizeof(TimedMidiEvent) == 24);

struct CcKey {
    midi::Event::Opcode opcode = midi::Event::Opcode::CONTROL_CHANGE;
    midi::channel_t channel = 0;
    loia::u8 controller = 0;
    loia::u32 value = 0;

    bool operator==(const CcKey &other) const noexcept = default;
};

struct CcKeyHash {
    using is_avalanching = void;

    inline loia::u64 operator()(const CcKey &key) const noexcept {
        const loia::u64 packed = (static_cast<loia::u64>(key.opcode) << 48) | (static_cast<loia::u64>(key.channel) << 40) |
                                 (static_cast<loia::u64>(key.controller) << 32) | static_cast<loia::u64>(key.value);
        return loia::Hash<loia::u64>{}(packed);
    }
};

inline bool is_dedup_eligible_cc(const midi::Event &event) {
    return event.is_channel_voice() && event.opcode() == midi::Event::Opcode::CONTROL_CHANGE &&
           event.index() != static_cast<loia::u8>(midi::expression_controller);
}

enum class TimelineStream : loia::u8 {
    MAIN = 0,
    OFF = 1,
};

struct ChunkSlice {
    mpe::timestamp_t at = 0;
    loia::u32 first = 0;
    loia::u32 count = 0;
    TimelineStream stream = TimelineStream::MAIN;
};

static_assert(loia::is_trivially_copyable_v<ChunkSlice>);

struct MidiTimeline {
    Buf<TimedMidiEvent> events;
    loia::u32 cursor = 0;

    inline void clear() {
        events.clear();
        cursor = 0;
    }

    inline bool empty() const { return events.empty(); }

    inline void seek(const mpe::timestamp_t position) {
        const auto it =
            loia::lower_bound(events.cbegin(), events.cend(), position,
                              [](const TimedMidiEvent &entry, const mpe::timestamp_t target) noexcept { return entry.timestamp < target; });
        cursor = static_cast<loia::u32>(it - events.cbegin());
    }
};

} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::synth {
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
    inline FluidSequencer() { seek_main_timeline(); }

    // Lowers one track of the flat MPE store; the sequencer keeps only a copy of its dynamics, and
    // nothing borrowed from the store outlives this call
    loia::Expected<void, StoreLimit> load(const mpe::TrackEvents &events);

    inline void flush_offstream() { invalidate_chunk_plan(); }

    inline void set_active(const bool active) {
        if (is_active_ == active) {
            return;
        }
        is_active_ = active;
    }

    inline bool is_active() const { return is_active_; }

    inline void set_playback_position(const msecs_t new_playback_position) {
        invalidate_chunk_plan();
        playback_position_ = new_playback_position;
        seek_main_timeline();
    }

    inline msecs_t playback_position() const { return playback_position_; }

    using OnFlushedCallback = loia::UniqueFn<void() const>;

    inline void set_on_main_stream_flushed(OnFlushedCallback flushed) { on_main_stream_flushed_ = loia::move(flushed); }

    // Builds the slice plan for the next chunk from the stream active at the start of advance().
    // Each ChunkSlice records its originating stream. Any sequencer mutation (set_playback_position,
    // load, flush_offstream) invalidates chunk_plan_ so stale slices cannot index a mutated or cleared timeline.
    loia::Expected<void, StoreLimit> advance(msecs_t next_msecs, Buf<ChunkSlice> &plan);
    loia::Expected<loia::Span<const ChunkSlice>, StoreLimit> move_playback_forward(msecs_t next_msecs);
    loia::Expected<loia::Span<const TimedMidiEvent>, StoreLimit> slice_events(const ChunkSlice &slice) const;

protected:
    static constexpr loia::u32 k_sort_block_size = 8192;

    static constexpr loia::u32 next_sort_block_end(const loia::u32 offset, const loia::u32 total) noexcept {
        return offset + loia::min(total - offset, k_sort_block_size);
    }

    static loia::Expected<bool, StoreLimit> bounded_stable_sort(MidiTimeline &timeline);
    template <class T, class Key>
    static loia::Expected<bool, StoreLimit> bounded_stable_sort_by(Buf<T> &events, Key &&key);
    static bool dedup_timeline(MidiTimeline &timeline);

    inline void invalidate_chunk_plan() {
        chunk_plan_.clear();
        chunk_plan_valid_ = false;
    }

    inline void seek_main_timeline() { main_stream_events_.seek(playback_position_.raw()); }

    static loia::Expected<void, StoreLimit> collect_slices(MidiTimeline &timeline, TimelineStream stream, mpe::timestamp_t limit,
                                                           Buf<ChunkSlice> &plan);

    mutable msecs_t playback_position_ = 0;

    MidiTimeline main_stream_events_;
    Buf<ChunkSlice> chunk_plan_;
    bool chunk_plan_valid_ = false;

    // Offline loading lowers MPE events once; only dynamics are needed by seeks (copied out of the flat store).
    Buf<mpe::DynamicLayer> dynamic_layers_; // ascending layer
    Buf<mpe::DynamicPoint> dynamic_points_;

    inline loia::Expected<loia::Span<const mpe::DynamicPoint>, StoreLimit> layer_points(const mpe::DynamicLayer &layer) const noexcept {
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
        loia::u32 index = 0;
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
                                                        midi::channel_t channel_idx, loia::u32 value);
    loia::Expected<bool, StoreLimit> add_pitch_curve(engine::MidiTimeline &destination, const mpe::NoteRecord &note,
                                                     loia::Span<const mpe::CurvePoint> pitch_curve,
                                                     const mpe::ArticulationRecord &articulation, midi::channel_t channel_idx);
    loia::Expected<void, StoreLimit> add_pitch_bend(engine::MidiTimeline &destination, mpe::timestamp_t timestamp,
                                                    midi::channel_t channel_idx, loia::u32 value);
    loia::Expected<bool, StoreLimit> add_sostenuto_events(engine::MidiTimeline &destination,
                                                          const SostenutoTimeAndDurations &sostenuto_time_and_durations);

    midi::note_idx_t note_index(mpe::pitch_level_t pitch_level) const;
    midi::tuning_t note_tuning(mpe::pitch_level_t nominal_pitch_level, int note_idx) const;
    loia::u8 note_velocity(const mpe::NoteRecord &note, loia::Span<const mpe::CurvePoint> expression_curve) const;
    int expression_level(mpe::dynamic_level_t dynamic_level) const;
    int pitch_bend_level(mpe::pitch_level_t pitch_level) const;

    mutable ChannelMap channels_;
    bool use_dynamic_events_ = false;
    int last_staff_ = -1;
};
} // namespace engrave::base::audio::synth
