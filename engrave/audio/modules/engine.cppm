// SPDX-License-Identifier: GPL-3.0-only
export module engrave.audio:engine;

import :midi;
import :types;
import :runtime;
import :resources;
import :sequencer;
import :smooth;
import loia;
import engrave.base;
import engrave.mpe;

namespace engrave::base::audio::fx {
struct ReverbProcessor;
} // namespace engrave::base::audio::fx

export namespace engrave::base::audio::synth {

struct Fluid;

struct PresetSubstitution {
    midi::Program requested;
    loia::Optional<midi::Program> actual;
    bool operator==(const PresetSubstitution &) const = default;
};

// Installs the log sink and runs FluidSynth's lazy process-global setup (tables,
// dither) exactly once. Owner thread only, before any synth renders on another
// thread: FluidSynth is built with NO_THREADS, so its own one-time guard and log
// table are plain variables.
void initialize_fluid_globals();

struct FluidTrack {
#ifdef ENGRAVE_PLAYBACK_HARNESS
    static int live_instances();
#endif
    // The observer preserves legacy staff remapping. Resources outlive this per-track owner.
    FluidTrack(const audio::AudioSourceParams &params, const engine::OfflineRenderSettings &config, engine::MidiEventSink midi_event_sink,
               engine::AudioResources &resources);

    ~FluidTrack();
    FluidTrack(const FluidTrack &) = delete;
    FluidTrack &operator=(const FluidTrack &) = delete;
    loia::Expected<void, engine::StoreLimit> setup(const mpe::TrackEvents &events);

    inline ProcessMode mode() const { return mode_; }

    inline const OutputSpec &output_spec() const { return output_spec_; }

    inline const AudioInputParams &params() const { return params_; }

    void init(const OutputSpec &spec);

    bool add_sound_fonts(loia::Span<const loia::String> sfonts);
    void set_preset(const loia::Optional<midi::Program> &preset);

    loia::String name() const;
    AudioSourceType type() const;

    void setup_sound(const mpe::PlaybackSetupData &setup_data);
    loia::Expected<void, engine::StoreLimit> setup_events(const mpe::TrackEvents &events);

    void flush_sound(); // all channels

    TimePosition playback_position() const;
    void set_playback_position(const TimePosition &position);

    loia::Expected<samples_t, engine::StoreLimit> process(float *buffer, samples_t samples_per_channel);

    void set_mode(const ProcessMode mode);
    void set_output_spec(const OutputSpec &spec);

    bool is_valid() const;

    inline const loia::Vec<PresetSubstitution> &preset_substitutions() const noexcept { return preset_substitutions_; }

private:
    struct KeyTuning {
        loia::Vec<int> keys;
        loia::Vec<double> pitches;

        inline void add(int key, double tuning) {
            keys.push_back(key);
            pitches.push_back((key * 100.0) + tuning);
        }

        inline int size() const { return static_cast<int>(keys.size()); }

        inline void reset() {
            keys.clear();
            pitches.clear();
        }

        inline bool is_empty() const { return keys.empty() && pitches.empty(); }
    };

    void create_fluid_instance();

    void do_flush_sound();

    bool process_sequence(loia::Span<const engine::TimedMidiEvent> sequence, samples_t samples, float *buffer);
    bool handle_event(const midi::Event &event);

    void update_expression_levels();

    int set_controller_value(int channel, int ctrl, int value);
    int set_pitch_bend(int channel, int pitch_bend);

    msecs_t samples_to_msecs(samples_t samples, samples_t rate) const;
    samples_t micro_secs_to_samples(msecs_t duration, samples_t rate) const;
    ProcessMode mode_ = ProcessMode::UNDEFINED;
    mpe::PlaybackSetupData setup_data_;
    AudioInputParams params_;
    engine::OfflineRenderSettings config_;
    engine::AudioResources &resources_;
    OutputSpec output_spec_;

    loia::Box<Fluid> fluid_;
    engine::MidiEventSink midi_event_sink_ = loia::nullopt;

    FluidSequencer sequencer_;
    loia::FlatSet<loia::String> sfont_paths_;
    loia::Optional<midi::Program> preset_;
    loia::Vec<PresetSubstitution> preset_substitutions_;

    KeyTuning tuning_;

    bool flush_sound_requested_ = false;
};

} // namespace engrave::base::audio::synth

export namespace engrave::base::audio::engine {
struct FluidTrackSource {
    // Resources outlive this concrete per-track owner.
    FluidTrackSource(AudioResources &resources, const OfflineRenderSettings &config, const OutputSpec &spec, MidiEventSink sink,
                     const mpe::TrackEvents &events);

    void seek(const TimePosition &position, const bool flush_sound = true);
    void flush();

    loia::Expected<void, StoreLimit> apply_input_params(const AudioInputParams &required_params);

    inline bool initialized() const { return synth_.has_value(); }

    inline loia::Span<const synth::PresetSubstitution> preset_substitutions() const noexcept {
        return synth_ ? (*synth_)->preset_substitutions().as_span() : loia::Span<const synth::PresetSubstitution>{};
    }

    inline void set_output_spec(const OutputSpec &spec) {
        if (synth_) {
            if ((*synth_)->output_spec() != spec) on_output_spec_changed(spec);
        } else {
            default_spec_ = spec;
        }
    }

    inline loia::Expected<void, StoreLimit> process(float *buffer, samples_t frames) { return do_self_process(buffer, frames); }

    inline void set_mode(ProcessMode mode) {
        if (!synth_ || (*synth_)->mode() == mode) return;
        on_mode_changed(mode);
    }

private:

    void on_mode_changed(const ProcessMode mode);
    void on_output_spec_changed(const OutputSpec &spec);

    loia::Expected<void, StoreLimit> do_self_process(float *buffer, samples_t samples_per_channel);

    AudioResources &resources_;
    OfflineRenderSettings config_;
    OutputSpec default_spec_;
    MidiEventSink sink_;
    // Borrowed only until initial setup. The export flat store outlives that call.
    const mpe::TrackEvents *initial_data_;
    loia::Optional<loia::Box<synth::FluidTrack>> synth_;
};

} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::engine {
struct OfflineControl {

    void set_playhead_position(const TimePosition *playhead_position);
    void set_volume(const AutomatableValue<volume_db_t> &volume);
    void set_pan(const AutomatableValue<balance_t> &pan);
    void set_muted(bool muted);
    void set_immediate(volume_db_t volume, balance_t pan, bool muted);
    bool muted() const;

    inline void set_output_spec(const OutputSpec &spec) {
        if (output_spec_ == spec) return;
        output_spec_ = spec;
        on_output_spec_changed(spec);
    }

    inline void process(float *buffer, samples_t frames) {
        if (enabled_) do_self_process(buffer, frames);
    }

private:
    OutputSpec output_spec_;
    bool enabled_ = true;

    secs_t current_pos() const;
    void update_channel_gains(secs_t pos);

    void on_output_spec_changed(const OutputSpec &spec);
    void do_self_process(float *buffer, samples_t samples_per_channel);

    // Borrowed position data; current offline callers pass null.
    const TimePosition *playhead_position_ = nullptr;
    AutomatableValue<volume_db_t> volume_;
    AutomatableValue<balance_t> pan_;
    loia::Vec<dsp::SmoothLinearValue<float>> channel_gains_;
    loia::Optional<secs_t> last_gains_pos_;
};

} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::engine {
struct OfflineSignal {

    bool is_silent() const;

    inline void set_output_spec(const OutputSpec &spec) {
        if (output_spec_ == spec) return;
        output_spec_ = spec;
        on_output_spec_changed(spec);
    }

    inline void process(float *buffer, samples_t frames) { do_self_process(buffer, frames); }

private:
    OutputSpec output_spec_;

    void on_output_spec_changed(const OutputSpec &spec);

    void do_self_process(float *buffer, samples_t samples_per_channel);

    loia::Vec<float> channel_peaks_;
    bool is_silent_ = true;
};

} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::engine {
// All state belongs to this export; borrowed resources outlive it; render settings are owned values.
// Each track's synth, effects and buffer are touched by one thread per block; summing, the reverb
// and the master stages run on the calling thread in track order, so output is independent of the
// thread count.
//
// When synthesis fans out, process() can also start synthesizing the next block while it mixes the
// current one. Each track then alternates between two output slots: workers write only the next
// block's slot and the track's synth/DSP/signal state, while the mix reads only the current slot
// (its buffer and the silence flag snapshotted after synthesis) and the immutable sends, and writes
// only the reverb and master stages.
struct OfflineRenderSession {
    struct Levels {
        float peak_sample = 0.f;
        loia::u64 clipped_samples = 0;
        loia::u64 nonfinite_samples = 0;
        void observe(loia::Span<float> samples);
    };

    OfflineRenderSession(const OutputSpec &, AudioResources &, const OfflineRenderSettings &,
                         loia::UniqueFn<void(const midi::Event &) const>);
    ~OfflineRenderSession();
    OfflineRenderSession(const OfflineRenderSession &) = delete;
    OfflineRenderSession &operator=(const OfflineRenderSession &) = delete;
    loia::Expected<void, loia::String> add_track(loia::StrView, const mpe::TrackEvents &, const TrackParams &);
    loia::Expected<void, loia::String> add_aux_track(loia::StrView, const TrackParams &);
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Fail with N published tracks plus a fully constructed unpublished track.
    static thread_local int fail_after_tracks;
#endif
    void reset_sources();
    // Leaving PLAYING_OFFLINE first abandons a prefetched block.
    void set_mode(ProcessMode);
    // Renders `frames` into `out`. A non-zero `next_frames` lets a fanned-out session synthesize the
    // following block of that size on the pool while this one is mixed; the next call must then ask
    // for exactly `next_frames`.
    loia::Expected<void, loia::String> process(float *out, samples_t frames, samples_t next_frames = 0);
    // Stops a prefetched block and waits for its workers. Its tracks are left mid-block, so a session
    // that abandoned a block must not render again.
    void cancel_prefetch() noexcept;
    // Synthesizes tracks on up to `threads` pool threads; null or 1 keeps every track on the caller.
    // Serial regardless while playback-harness capture or fault injection is active.
    void set_parallelism(WorkerPool *, loia::usize threads);
    // True while playback-harness capture or fault injection requires a single-threaded render.
    static bool serial_only();

    inline const Levels &levels() const noexcept { return levels_; }

    inline OfflineControl &master_control() { return outer_master_; }

    inline loia::usize track_count() const noexcept { return tracks_.size(); }

    inline const loia::Optional<StoreLimit> &store_limit() const noexcept { return store_limit_; }

    inline loia::Span<const synth::PresetSubstitution> last_track_preset_substitutions() const noexcept {
        return !tracks_.empty() && tracks_.back().source ? (*tracks_.back().source)->preset_substitutions() :
                                                           loia::Span<const synth::PresetSubstitution>{};
    }
private:
    Levels levels_;

    struct Slot {
        loia::Vec<float> buffer;
        bool processed = false;
        bool silent = true;
    };

    struct Track {
        Track();
        ~Track();
        Track(Track &&) noexcept;
        Track &operator=(Track &&) noexcept;
        Track(const Track &) = delete;
        Track &operator=(const Track &) = delete;

        loia::Optional<loia::Box<FluidTrackSource>> source;
        loia::Vec<loia::Box<fx::ReverbProcessor>> effects;
        OfflineControl control;
        OfflineSignal signal;
        AuxSendsParams sends;
        Slot slots[2];
        loia::Optional<StoreLimit> limit_error;
        // Measured when fanning out or with ENGRAVE_AUDIO_TIMING.
        double synth_seconds = 0, last_seconds = 0;
    };

    loia::usize active_tracks() const;
    loia::usize synthesis_threads() const;
    // Synthesizes into slots[slot]. With `async`, returns once the block has started on the pool
    // (false when it could not start); otherwise returns after synthesis.
    loia::Expected<bool, loia::String> synthesize(samples_t, int slot, bool async);
    loia::Expected<void, loia::String> render_track(Track &, samples_t, int slot, bool measure);
    loia::Expected<void, loia::String> mix(float *, samples_t, int slot);
    loia::Expected<void, loia::String> initialize(Track &, const TrackParams &);
    static loia::Expected<void, loia::String> process_track(Track &, float *buffer, samples_t);
    void collect_track_store_limits() noexcept;
    AudioResources &resources_;
    OfflineRenderSettings config_;
    loia::UniqueFn<void(const midi::Event &) const> sink_;
    OutputSpec spec_;
    loia::Vec<Track> tracks_;
    Track reverb_;
    // Aux 2 has no input, effects or sends; retain its cancellation checkpoint.
    bool has_reverb_ = false;
    bool has_aux2_ = false;
    OfflineControl session_master_, outer_master_;
    OfflineSignal session_signal_, outer_signal_;
    WorkerPool *pool_ = nullptr;
    loia::usize threads_ = 1;
    loia::Optional<loia::usize> granted_workers_;
    loia::Vec<loia::usize> order_;
    // The slot the next process() mixes.
    int slot_ = 0;
    // Parameters of the block on the pool. Set before a block starts and read by its tasks.
    samples_t block_frames_ = 0;
    int block_slot_ = 0;
    bool block_measure_ = false;
    ScopedDenormalGuard::Mode block_fp_mode_;

    struct BlockTask {
        OfflineRenderSession *self;
        loia::Expected<void, loia::String> operator()(loia::usize index) const;
    };

    const BlockTask block_task_{this};
    // Non-zero while a prefetched block of that size has started and not been finished.
    samples_t prefetched_frames_ = 0;
    loia::TimePoint prefetch_start_{};
    loia::Optional<StoreLimit> store_limit_;
};
} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::soundtrack {
// Renders and encodes on the calling thread, or, given `encoder_stop`, hands
// rendered blocks through a bounded ring to an encoder thread that creates,
// begins, feeds and ends the encoder; that thread and the device then observe
// cancellation only through `*encoder_stop`, which the writer raises. Either
// way `cancelled` and `block_completed` run on the calling thread, the latter
// once per encoded block in order, and write() returns only after the encoder
// thread has joined and any prefetched synthesis has been drained.
struct SoundTrackWriter {

    SoundTrackWriter(engrave::base::io::IODevice &dst_device, const SoundTrackFormat &format, const secs_t total_duration,
                     engine::OfflineRenderSession *source, loia::UniqueFn<void(loia::u64) const> block_completed = {},
                     loia::Optional<loia::FnRef<encode::AudioEncoder(const SoundTrackFormat &, engrave::base::io::IODevice &) const>>
                         encoder_factory = loia::nullopt,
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

    engrave::base::io::IODevice *dst_device_ = nullptr;
    SoundTrackFormat format_;
    loia::Optional<loia::FnRef<encode::AudioEncoder(const SoundTrackFormat &, engrave::base::io::IODevice &) const>> encoder_factory_;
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
} // namespace engrave::base::audio::soundtrack
