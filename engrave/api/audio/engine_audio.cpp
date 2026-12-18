// SPDX-License-Identifier: GPL-3.0-only
//
// Offline audio driver. See engine_audio.h for the lifetime/threading contract.

module;

#include <loia/macros/try.h>

module engrave.api.internal.audio;

import loia;
import engrave.base;
import engrave.mpe;
import engrave.audio;
import engrave.fs;
import engrave.score.dom;
import engrave.score.playback;
import engrave.api.internal;

using namespace engrave::base;
using namespace engrave::base::audio;
using namespace engrave::score;

namespace engrave::runtime {
using engrave::ErrorCode;
using engrave::fail;

namespace {
constexpr sample_rate_t k_default_sample_rate = 44100;
constexpr samples_t k_samples_per_channel = 4096;
constexpr audioch_t k_audio_channel_count = 2;
constexpr double k_playback_tail_secs = 3.0;
constexpr const char *k_reverb_track_name = "Reverb";
constexpr const char *k_aux_track_name = "Aux 2";
constexpr const char *k_metronome_track_name = "Metronome";
constexpr const char *k_chords_track_name_prefix = "Chords.";

// Stored MIDI observer. FluidTrack sends every event it handles (after
// the staff -> channel remap), which is the event stream later golden tests
// compare. The hook keeps the sink reusable by the probe and by tests.
// renderedFrames is the number of output frames already encoded: the writer
// reports completed frames after each chunk, so this is the start of the
// chunk currently being rendered.
struct MidiCapture {
    void send_event(const midi::Event &event) {
        if (hook) hook(event, rendered_frames);
    }

    EngineAudioMidiEventHook hook;
    loia::u64 rendered_frames = 0;
};

} // namespace

// Resources outlive services and every per-render graph.
struct EngineAudio::State {
    explicit State(engrave::base::mpe::ArticulationProfilesRepository &profiles) : profiles(profiles) {}

    engrave::base::mpe::ArticulationProfilesRepository &profiles;
    MidiCapture midi_out_port;
    engine::AudioResources resources;
    loia::Optional<loia::Box<engine::AudioServices>> services;
    bool services_initialized = false;
    int sample_rate_value = ::engrave::runtime::k_default_sample_rate;
    int audio_threads = 0;
    loia::Vec<loia::String> soundfont_display_names;
    // Started by the first render that fans out; idle between renders.
    loia::Optional<loia::Box<engine::WorkerPool>> synthesis_pool;
    // Held from prepare_score_audio() until its render session is gone. The
    // release store publishes the teardown (FluidSynth sample unloads, shared
    // SoundFont reference counts, the pool) to the next acquirer.
    loia::Atomic<bool> render_active{false};
};

OfflineRenderJob::OfflineRenderJob() noexcept = default;

OfflineRenderJob::OfflineRenderJob(OfflineRenderJob &&other) noexcept
    : state_(loia::exchange(other.state_, nullptr)), owns_lane_(loia::exchange(other.owns_lane_, false)), session_(other.session_.take()),
      format_(other.format_), soundtrack_format_(loia::move(other.soundtrack_format_)), render_secs_(other.render_secs_),
      total_frames_(other.total_frames_), play_time_(other.play_time_), duration_secs_(other.duration_secs_), max_bytes_(other.max_bytes_),
      max_write_bytes_(other.max_write_bytes_), async_encode_(other.async_encode_), timing_(other.timing_),
      warnings_(loia::move(other.warnings_)) {}

OfflineRenderJob &OfflineRenderJob::operator=(OfflineRenderJob &&other) noexcept {
    if (this == &other) return *this;
    session_.reset();
    if (owns_lane_ && state_) state_->render_active.store(false, loia::MemoryOrder::Release);
    state_ = loia::exchange(other.state_, nullptr);
    owns_lane_ = loia::exchange(other.owns_lane_, false);
    session_ = other.session_.take();
    format_ = other.format_;
    soundtrack_format_ = loia::move(other.soundtrack_format_);
    render_secs_ = other.render_secs_;
    total_frames_ = other.total_frames_;
    play_time_ = other.play_time_;
    duration_secs_ = other.duration_secs_;
    max_bytes_ = other.max_bytes_;
    max_write_bytes_ = other.max_write_bytes_;
    async_encode_ = other.async_encode_;
    timing_ = other.timing_;
    warnings_ = loia::move(other.warnings_);
    return *this;
}

OfflineRenderJob::~OfflineRenderJob() {
    session_.reset();
    if (owns_lane_ && state_) state_->render_active.store(false, loia::MemoryOrder::Release);
}

bool OfflineRenderJob::ready() const noexcept { return session_.has_value(); }

loia::usize OfflineRenderJob::synth_track_count() const noexcept { return session_ ? (*session_)->track_count() : 0; }

double OfflineRenderJob::play_time_secs() const noexcept { return play_time_; }

void OfflineRenderJob::append_warning(engrave::ExportWarning warning) { warnings_.push_back(loia::move(warning)); }

EngineAudio::EngineAudio(engrave::base::mpe::ArticulationProfilesRepository &profiles) : state_(loia::make_box<State>(profiles)) {}

EngineAudio::~EngineAudio() = default;

namespace {
OutputSpec output_spec(int input_sample_rate) {
    OutputSpec spec;
    spec.sample_rate = input_sample_rate;
    spec.samples_per_channel = ::engrave::runtime::k_samples_per_channel;
    spec.audio_channel_count = ::engrave::runtime::k_audio_channel_count;
    return spec;
}

// Mirrors playbackcontroller.cpp:63-73 (makeReverbOutputParams). 4.7.6 wrapped
// the chain in an AudioOutputParams because the engine took output params;
// 5.0's TrackParams carries the fx chain directly.
AudioFxChain make_reverb_fx_chain() {
    AudioFxParams reverb_params;
    reverb_params.resource_meta = make_reverb_meta();
    reverb_params.categories.insert(AudioFxCategory::FX_REVERB);
    reverb_params.chain_order = 0;
    reverb_params.active = true;

    AudioFxChain chain;
    chain.emplace(reverb_params.chain_order, loia::move(reverb_params));
    return chain;
}

SoundTrackFormat make_soundtrack_format(const engrave::AudioOptions &options, const OutputSpec &spec) {
    SoundTrackFormat result;
    result.output_spec = spec;

    switch (options.format) {
        case engrave::AudioFormat::WAV:
            result.type = SoundTrackType::WAV;
            result.sample_format = AudioSampleFormat::FLOAT32;
            result.bit_rate = 0;
            break;
        case engrave::AudioFormat::FLAC:
            result.type = SoundTrackType::FLAC;
            result.sample_format = AudioSampleFormat::INT16;
            result.bit_rate = 0;
            break;
        case engrave::AudioFormat::OPUS:
            // Desktop OggWriter hard-codes 128 kbps (oggwriter.cpp:42).
            result.type = SoundTrackType::OGG;
            result.sample_format = AudioSampleFormat::UNDEFINED;
            result.bit_rate = 128;
            break;
        case engrave::AudioFormat::MP3:
            // Desktop default exportMp3Bitrate is 128
            // (audioexportconfiguration.cpp:44).
            result.type = SoundTrackType::MP3;
            result.sample_format = AudioSampleFormat::UNDEFINED;
            result.bit_rate = 128;
            break;
    }

    // Caller overrides; the API validates them against the format.
    if (options.bitrate_kbps > 0) result.bit_rate = options.bitrate_kbps;
    if (options.bit_depth == 16)
        result.sample_format = AudioSampleFormat::INT16;
    else if (options.bit_depth == 24)
        result.sample_format = AudioSampleFormat::INT24;
    else if (options.bit_depth == 32)
        result.sample_format = AudioSampleFormat::FLOAT32;

    return result;
}

const char *audio_format_name(engrave::AudioFormat format) {
    switch (format) {
        case engrave::AudioFormat::WAV: return "WAV";
        case engrave::AudioFormat::FLAC: return "FLAC";
        case engrave::AudioFormat::OPUS: return "Ogg";
        case engrave::AudioFormat::MP3: return "MP3";
    }
    return "audio";
}

// Mirrors the desktop mixer title rules in playbackcontroller.cpp:1155-1186
// (addTrack) and resolveAuxTrackTitle() (:77-89). Translation is not available
// in the native host, so the English labels are used verbatim.
loia::String track_name(const MasterScore *master, const InstrumentTrackId &id) {
    if (id == playback_metronome_track_id()) {
        return loia::String(::engrave::runtime::k_metronome_track_name);
    }

    const Part *part = master->part_by_id(id.part_id);
    if (!part) {
        return id.instrument_id;
    }

    if (is_playback_chord_symbols_track(id)) {
        return loia::String(::engrave::runtime::k_chords_track_name_prefix) + part->part_name().view();
    }

    const Instrument *primary = part->instrument();
    if (primary && primary->id() == id.instrument_id) {
        return part->part_name();
    }

    if (const Instrument *instrument = part->instrument_by_id(id.instrument_id)) {
        return "(" + instrument->track_name() + ")";
    }

    return id.instrument_id;
}

// 4.7.6 filled AudioOutputParams. 5.0 splits it: ControlParams carries only
// volume/balance/mute (audiotypes.h:435-447); solo is a desktop UI concept
// that PlaybackController folds into `muted` before it reaches the engine
// (playbackcontroller.cpp:1811-1824) and `forceMute` does not exist at all.
void set_track_control(ControlParams &control, const engrave::AudioMix &mix) {
    control.volume = volume_db_t(static_cast<float>(mix.volume_db));
    control.balance = balance_t(static_cast<float>(mix.balance));
    control.muted = mix.mute;
}

void configure_master(engine::OfflineRenderSession &context, double master_volume_db, double master_balance) {
    // Smoothing from centre would leak the first samples into a channel silenced by the master pan.
    context.master_control().set_immediate(volume_db_t(static_cast<float>(master_volume_db)), balance_t(static_cast<float>(master_balance)),
                                           false);
}

static_assert(::engrave::runtime::k_max_worker_threads == engine::WorkerPool::k_max_workers);
} // namespace

void set_engine_audio_midi_event_hook(EngineAudio &audio, EngineAudioMidiEventHook hook) {
    audio.state().midi_out_port.hook = loia::move(hook);
}

void ValidatedSoundFontSet::remember(SoundFontMetadataCache &cache) const {
    for (loia::usize i = 0; i < assets.size(); ++i) {
        if (assets[i].id) cache.insert_or_assign(assets[i].id, ParsedSoundFont{assets[i].content_id, metadata[i]});
    }
}

engrave::Result<ValidatedSoundFontSet> validate_engine_soundfonts(loia::Vec<SoundFontAsset> assets, const SoundFontMetadataCache &cache) {
    if (assets.empty()) {
        return fail(ErrorCode::INVALID_INPUT, "no SoundFont was given (one .sf2 or .sf3 file is needed)");
    }
    for (const auto &asset : assets) {
        if (asset.path.empty() || !synth::is_sound_font(asset.path)) {
            return fail(ErrorCode::INVALID_INPUT, loia::format("SoundFont must be an existing .sf2 or .sf3 file: {}", asset.path));
        }
    }
    if (!engrave::base::io::file_system()) {
        return fail(ErrorCode::INVALID_INPUT, "native runtime (NativeFileSystem) is not initialised; create the EngineContext first");
    }
    synth::initialize_fluid_globals();

    // Work only with immutable metadata, never with the live render's repository.
    // Asset ids identify files, content ids identify byte-verified duplicates.
    ValidatedSoundFontSet result;
    loia::FlatMap<loia::String, loia::String> names;
    auto available = cache;
    for (const auto &asset : assets) {
        const auto &path = asset.path;
        const auto name = asset.managed ? loia::format("sf_{}", asset.id) : loia::String(engrave::fs::stem(path));
        const auto [it, inserted] = names.emplace(name, path);
        if (!inserted && it->second != path)
            return fail(ErrorCode::INVALID_INPUT, loia::format("SoundFonts have the same resource name: {}", name));

        if (const auto found = available.find(asset.id); found != available.end()) {
            result.metadata.push_back(found->second.meta);
            continue;
        }
        const synth::SoundFontMeta *shared = nullptr;
        for (const auto &[id, entry] : available) {
            if (entry.content_id == asset.content_id) {
                shared = entry.meta.get();
                break;
            }
        }
        if (shared) {
            result.metadata.push_back(loia::make_arc<const synth::SoundFontMeta>(synth::SoundFontMeta{name, path, shared->presets}));
        } else {
            auto parsed = synth::FluidSoundFontParser::parse_sound_font(path, name);
            if (!parsed) return fail(ErrorCode::INVALID_INPUT, loia::format("failed to load SoundFont '{}'", path));
            result.metadata.push_back(loia::make_arc<const synth::SoundFontMeta>(loia::move(*parsed)));
        }
        if (asset.id) available.emplace(asset.id, ParsedSoundFont{asset.content_id, result.metadata.back()});
    }
    result.assets = loia::move(assets);
    return result;
}

bool evict_engine_soundfont(EngineAudio &audio, loia::StrView path) {
    return !engine_audio_render_active(audio) && audio.state().resources.evict_sound_font(path);
}

engrave::Result<void> initialize_engine_audio(EngineAudio &audio, const EngineAudioSetup &setup) {
    EngineAudio::State &state = audio.state();
    const auto &paths = setup.soundfonts;
    // A live render session borrows the repository, its cached fonts and the configuration.
    if (state.render_active.load(loia::MemoryOrder::Acquire))
        return fail(ErrorCode::INVALID_INPUT, "cannot change the audio setup while an audio render is active");
    if (setup.audio_threads < 0)
        return fail(ErrorCode::INVALID_INPUT, loia::format("audio thread count must not be negative: {}", setup.audio_threads));
    auto resolve_display_names = [&] {
        loia::Vec<loia::String> names;
        names.reserve(paths.size());
        for (loia::usize i = 0; i < paths.size(); ++i) {
            if (i < setup.soundfont_display_names.size() && !setup.soundfont_display_names[i].empty()) {
                names.push_back(setup.soundfont_display_names[i]);
            } else {
                const loia::StrView fname = engrave::fs::filename(paths[i]);
                names.push_back(fname.empty() ? paths[i] : loia::String(fname));
            }
        }
        return names;
    };
    if (state.services_initialized) {
        if (!state.resources.soundfont_id.empty() && state.resources.soundfont_paths_value == paths &&
            state.sample_rate_value == setup.sample_rate) {
            state.audio_threads = setup.audio_threads;
            state.soundfont_display_names = resolve_display_names();
            return {};
        }
        if (state.sample_rate_value != setup.sample_rate) return fail(ErrorCode::INVALID_INPUT, "audio sample rate is fixed");
    }
    if (setup.sample_rate < 8000 || setup.sample_rate > 192000)
        return fail(ErrorCode::INVALID_INPUT, loia::format("audio sample rate must be between 8000 and 192000 Hz: {}", setup.sample_rate));
    ValidatedSoundFontSet local;
    const auto *validated = setup.validated;
    if (!validated) {
        loia::Vec<SoundFontAsset> borrowed;
        for (const auto &path : setup.soundfonts) borrowed.push_back({path, path});
        LOIA_TRY_ASSIGN(local, validate_engine_soundfonts(loia::move(borrowed)));
        validated = &local;
    }
    synth::SoundFontsMap fonts;
    for (const auto &meta : validated->metadata) {
        fonts.emplace(synth::soundfont_uri_from_local_file(meta->path), meta);
    }

    if (!state.services_initialized) {
        // Configuration and effects services live with the engine; each render
        // creates concrete tracks borrowing its AudioResources.
        state.services = loia::make_box<engine::AudioServices>();
        state.services_initialized = true;
        AudioEngineConfig config;
        config.use_sound_font_low_pass_filter = true;
        state.sample_rate_value = setup.sample_rate;
        engine::AudioEngineConfiguration &configuration = (*state.services)->configuration();
        configuration.set_config(config);
    }
    auto *repository = &state.resources.repository;
    auto previous = repository->install_sound_fonts(loia::move(fonts));
    const auto restore = [&] { repository->install_sound_fonts(loia::move(previous)); };

    // 6. Explicit source resource for every track, taken from the engine's own
    // resource list (refresh_audio_resources). Without
    // it a track would resolve to the engine default ("MS Basic",
    // audioengineconfiguration.cpp:35-41, 103-109), which is absent from this
    // process, and the track would be silent.
    const AudioResourceMetaList resources = engine::audio_resource_list(state.resources);
    loia::Vec<AudioInputParams> inputs;
    loia::String default_id, default_uri;
    for (loia::usize index = 0; index < paths.size(); ++index) {
        const loia::String &path = paths[index];
        const synth::SoundFontUri uri = synth::soundfont_uri_from_local_file(path);
        const synth::SoundFontsMap &soundfonts = repository->sound_fonts();
        auto it = soundfonts.find(uri);
        if (it == soundfonts.end()) {
            restore();
            return fail(ErrorCode::INVALID_INPUT, loia::format("failed to load SoundFont '{}'", path));
        }

        const AudioResourceMeta *found = nullptr;
        for (const AudioResourceMeta &meta : resources) {
            if (meta.id == it->second->name && is_resource_type(meta, AudioResourceType::FLUID_SOUNDFONT)) {
                found = &meta;
                break;
            }
        }
        if (!found) {
            restore();
            return fail(ErrorCode::INVALID_INPUT, loia::format("SoundFont '{}' is not available as an audio input resource", path));
        }

        AudioInputParams input;
        input.resource_meta = *found;
        inputs.push_back(input);
        if (index == 0) {
            default_uri.assign(uri.data(), uri.size());
            default_id = it->second->name;
        }
    }

    state.resources.font_inputs = loia::move(inputs);
    state.resources.soundfont_paths_value = paths;
    state.resources.soundfont_uri = loia::move(default_uri);
    state.resources.soundfont_id = loia::move(default_id);
    state.audio_threads = setup.audio_threads;
    state.soundfont_display_names = resolve_display_names();

    return {};
}

engrave::Result<void> initialize_engine_audio(EngineAudio &audio, loia::StrView soundfont_path) {
    EngineAudioSetup setup;
    setup.soundfonts.push_back(loia::String(soundfont_path));
    setup.sample_rate = ::engrave::runtime::k_default_sample_rate;
    return initialize_engine_audio(audio, setup);
}

bool engine_audio_initialized(const EngineAudio &audio) {
    const EngineAudio::State &state = audio.state();
    return state.services_initialized && !state.resources.soundfont_id.empty();
}

bool engine_audio_render_active(const EngineAudio &audio) { return audio.state().render_active.load(loia::MemoryOrder::Acquire); }

loia::usize engine_audio_worker_threads(EngineAudio &audio) {
    auto &pool = audio.state().synthesis_pool;
    return pool ? (*pool)->started_threads() : 0;
}

loia::String engine_soundfont_resource_id(const EngineAudio &audio) { return audio.state().resources.soundfont_id; }

loia::String engine_soundfont_uri(const EngineAudio &audio) { return audio.state().resources.soundfont_uri; }

namespace {
using AudioTrackPlan = loia::FlatMap<InstrumentTrackId, ResolvedTrackMix>;

engrave::Result<AudioTrackPlan> resolve_audio_tracks(MasterScore *master, int excerpt_id, loia::Span<const ResolvedTrackMix> track_mixes,
                                                     loia::usize font_count) {
    LOIA_TRY_LET(const auto tracks, engine_audio_tracks(master, excerpt_id));
    // Solo is a property of the complete public mix, even for hidden or chord-symbol
    // tracks. Validate every source before removing anything from that mix.
    AudioTrackPlan plan;
    bool has_solo = false;
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        const auto &id = tracks[i].id;
        const auto resolved = i < track_mixes.size() ? track_mixes[i] : ResolvedTrackMix{};
        if (resolved.soundfont < 0 || static_cast<loia::usize>(resolved.soundfont) >= font_count) {
            return fail(ErrorCode::ENGINE_FAILURE, "track names an unknown SoundFont");
        }
        if (id != playback_metronome_track_id() && resolved.mix.solo) has_solo = true;
        plan.emplace(id, resolved);
    }

    loia::FlatSet<ID> visible_parts;
    if (excerpt_id >= 0) {
        // engine_audio_tracks validated this excerpt and its ownership. An instrument
        // change present only on a visible master part keeps the old neutral mix.
        const auto *excerpt = master->excerpts()[excerpt_id]->excerpt_score();
        for (const Part *part : excerpt->parts()) {
            if (!part || !part->is_visible()) continue;
            visible_parts.insert(part->id());
            if (const Part *source = master->part_by_id(part->id())) {
                for (const auto &id : source->instrument_track_id_list()) {
                    if (id.is_valid()) plan.emplace(id, ResolvedTrackMix{});
                }
            }
        }
    }

    plan.erase_if([&](const auto &entry) {
        const auto &[id, resolved] = entry;
        return resolved.mix.mute || (has_solo && !resolved.mix.solo) || is_playback_chord_symbols_track(id) ||
               id == playback_metronome_track_id() || (excerpt_id >= 0 && !visible_parts.contains(id.part_id));
    });
    return plan;
}
} // namespace

engrave::Result<OfflineRenderJob> prepare_score_audio(EngineAudio &audio, MasterScore *master, const engrave::AudioOptions &options,
                                                      loia::Span<const ResolvedTrackMix> tracks, int excerpt_id,
                                                      const engrave::AudioMix &master_mix, const AudioRenderDebugHooks &hooks,
                                                      const OfflineRenderJob *batch_owner) {
    ScopedDenormalGuard denormal_guard;
    // Setup timings start from zero here and travel with the render to the run's report.
    OfflineTiming::current() = {};
    EngineAudio::State &state = audio.state();
    if (!state.services_initialized || state.resources.soundfont_id.empty()) {
        return fail(ErrorCode::ENGINE_FAILURE, "audio engine is not initialised");
    }
    if (!master) {
        return fail(ErrorCode::ENGINE_FAILURE, "score is null");
    }
    // Declared first so a failed setup releases the lane only after the partial session is gone.
    OfflineRenderJob job;
    job.state_ = &state;
    if (batch_owner) {
        // Only siblings of the unconsumed first plan can borrow its reservation.
        if (!batch_owner->owns_lane_ || batch_owner->state_ != &state || !batch_owner->ready())
            return fail(ErrorCode::INVALID_ARGUMENT, "invalid audio batch reservation");
    } else {
        job.owns_lane_ = !state.render_active.exchange(true, loia::MemoryOrder::Acquire);
        if (!job.owns_lane_) return fail(ErrorCode::RESOURCE_LIMIT, "another audio render is already active");
    }

    bool cancelled = false;
    const auto poll = [&] {
        if (!cancelled && options.cancelled) {
            const ScopedDenormalGuard::Suspend suspend(denormal_guard);
            cancelled = (*options.cancelled)();
        }
        return cancelled;
    };
    OfflineCancellation cancellation_scope(poll);
    const auto abort_setup = [&]() { return fail(ErrorCode::CANCELLED, "audio render cancelled during setup"); };
    if (poll()) return abort_setup();

    loia::Optional<OfflineTimer> setup_timer(loia::in_place, OfflineTiming::current().setup);
    LOIA_TRY_LET(const auto plan, resolve_audio_tracks(master, excerpt_id, tracks, state.resources.font_inputs.size()));
    loia::Optional<PlaybackScope> scope;
    if (!hooks.full_playback) {
        scope.emplace();
        for (const auto &[id, resolved] : plan) scope->insert(id);
    }

    // The export's flat MPE store, one track per walk track in id order. Sources borrow it only while
    // loading their MIDI sequences; it is released after the track loop (design 4.4).
    PlaybackScore playback;
    const auto release_playback = loia::make_defer([&] { loia::ignore = playback.release(); });

    const auto checkpoint = [&]() -> bool { return poll(); };
    {
        OfflineTimer timer(OfflineTiming::current().model);

        OfflineCancellation::ModelScope phase;
        engrave::base::mpe::ArticulationProfileBundle profiles;
        profiles.repository = &state.profiles;
        PlaybackScoreBuilder builder{loia::move(profiles)};
        builder.play_repeats = options.use_repeats;
        builder.metronome_enabled = false;
#ifdef ENGRAVE_PLAYBACK_HARNESS
        if (FlatPlaybackCapture::dump_note) {
            builder.dump_note = [](const engrave::base::mpe::TrackEvents &track, const engrave::base::mpe::NoteRecord &note,
                                   const engrave::base::mpe::ArticulationMap &articulations) {
                return FlatPlaybackCapture::dump_note(track, note, articulations);
            };
        }
#endif
        auto built = builder.build(master, loia::FnRef<bool()>(checkpoint), loia::nullopt, scope);
        if (!built) {
            if (built.error().kind == PlaybackBuildError::Kind::Cancelled) {
                return abort_setup();
            }
            return fail(ErrorCode::RESOURCE_LIMIT, loia::String(loia::StrView(built.error().message)));
        }
        playback = loia::move(*built);
    }
    if (poll()) return abort_setup();

    if (playback.tracks.empty()) {
        return fail(ErrorCode::INVALID_ARGUMENT, "score has no playable tracks");
    }

    // Repeat-expanded play time plus the upstream 3 s tail
    // (notationplayback.cpp:235-252). The tail contains reverb/note decay; the
    // writer truncates everything after it (soundtrackwriter.cpp:149-204).
    //
    // 4.7.6 derived the duration with secsToMilisecs(), which truncates the
    // double towards zero (4.7.6 audio/common/audiotypes.h:49). 5.0 replaced it
    // with muse::secs_to_msecs(), which rounds (global/types/secs.h:33), so the
    // conversion is spelled out here: the truncation is what fixes the render
    // length in whole milliseconds, and therefore the exact frame count.
    const int last_utick = master->repeat_list(options.use_repeats).ticks();
    const double play_time = master->utick2utime(last_utick);
    const msecs_t total_duration_ms = msecs_t(static_cast<loia::i64>((play_time + ::engrave::runtime::k_playback_tail_secs) * 1000.0));
    // Compare the raw value: msecs_t is a number_t<int64_t> since 5.0 and its
    // operator<=(T) / operator<=(number_t<T>) overloads are equally viable for an
    // int literal (C2666). The meaning is unchanged - a non-positive millisecond
    // duration means the score has nothing to play.
    if (total_duration_ms.raw() <= 0) {
        return fail(ErrorCode::INVALID_ARGUMENT, "score has no audio duration");
    }

    // 4.7.6 wrote (msecs * 1000 * rate) / 1000000 output frames. The writer
    // derives its frame count from a secs_t duration with llround()
    // (soundtrackwriter.cpp:66-72), so hand it the frame count converted back
    // to time: the render then has exactly the same length as before.
    const loia::u64 total_frames = static_cast<loia::u64>(total_duration_ms) * 1000ULL * state.sample_rate_value / 1000000ULL;
    const secs_t render_secs = secs_t(static_cast<double>(total_frames) / static_cast<double>(state.sample_rate_value));

    // Refuse an oversized render before the encoder creates the file. The
    // parent applies the same projection before spawning a worker; this guard
    // also covers direct callers (engine_audio_probe, tests).
    const double duration_secs_value = static_cast<double>(total_duration_ms) / 1000.0;
    const loia::u64 projected_bytes = projected_audio_bytes(options.format, duration_secs_value, state.sample_rate_value);
    if (projected_bytes > ::engrave::runtime::k_audio_output_limit) {
        return fail(ErrorCode::RESOURCE_LIMIT, loia::format("projected {} output of {} min (~{} MiB) exceeds the 1 GiB audio export limit",
                                                            audio_format_name(options.format), static_cast<int>(duration_secs_value / 60.0),
                                                            projected_bytes / (1024 * 1024)));
    }

    // Destroyed before `playback` on a failed setup, as the graph always was.
    auto session = loia::make_box<engine::OfflineRenderSession>(
        output_spec(state.sample_rate_value), state.resources, (*state.services)->configuration().render_settings(),
        [&state](const midi::Event &event) { state.midi_out_port.send_event(event); });
    configure_master(*session, options.master_volume_db.value_or(master_mix.volume_db),
                     options.master_balance.value_or(master_mix.balance));
    // A MIDI hook observes events in track order on this thread, and reads the frames encoded so far,
    // so it keeps synthesis and encoding serial.
    const loia::usize threads = state.midi_out_port.hook ? 1 : render_worker_threads(state.audio_threads);
    if (threads > 1) {
        if (!state.synthesis_pool) state.synthesis_pool = loia::make_box<engine::WorkerPool>();
        session->set_parallelism(state.synthesis_pool->get(), threads);
    }

    if (hooks.inspect_playback) hooks.inspect_playback(playback);
    // Deterministic track order: upstream iterates the unordered track set, but
    // deterministic ids/mix order are needed for byte-identical exports. The
    // store is sorted by id.
#ifdef ENGRAVE_PLAYBACK_HARNESS
    if (test::PlaybackCapture::synth) {
        loia::StrBuf out;
        for (const auto &[id, events] : playback.tracks) {
            loia::format_to(out, "track {} {}\n", id.part_id.to_uint64(), id.instrument_id.c_str());
            if (test::PlaybackCapture::track) test::PlaybackCapture::track(id.part_id.to_uint64(), id.instrument_id, events);
        }
        loia::format_to(out, "total_frames {}\n", total_frames);
        test::PlaybackCapture::synth(out.view());
    } else {
        for (const auto &[id, events] : playback.tracks) {
            if (test::PlaybackCapture::track) test::PlaybackCapture::track(id.part_id.to_uint64(), id.instrument_id, events);
        }
    }
    if (FlatPlaybackCapture::projection) FlatPlaybackCapture::projection(playback);
#endif
    loia::Optional<OfflineTimer> tracks_timer(loia::in_place, OfflineTiming::current().tracks);
    for (const auto &[track_id, events] : playback.tracks) {
        if (poll()) return abort_setup();
        // A full diagnostic model can also contain muted tracks. A note-free
        // track produces neither a FluidSynth voice nor a MIDI observer event.
        const auto entry = plan.find(track_id);
        if (entry == plan.end() || !events.setup.is_valid() || events.notes.empty()) continue;
        const auto &resolved = entry->second;

        TrackParams params;
        params.source = state.resources.font_inputs[static_cast<loia::usize>(resolved.soundfont)];
        set_track_control(params.control, resolved.mix);
        params.control.muted = false;
        // Desktop adds the two Fluid default sends only for non-metronome
        // tracks (playbackcontroller.cpp:1220-1227; defaultAuxSendValue is
        // 0.30 for both, playbackconfiguration.cpp:272-289). Mixer index 0
        // feeds the first aux track (engrave/audio/engine/internal/
        // mixer.cpp:283-309), which is the reverb added below. With the
        // reverb off the first send stays at zero, so the master is the dry
        // mix; the aux tracks are still added, so the graph keeps its shape.
        //
        // The second send must stay at zero: 5.0 always gives an aux track
        // an FxChain (AudioContext::onFxChainParamsChanged builds one even
        // for an empty AudioFxChain, audiocontext.cpp:355-369) and the
        // mixer only skips an aux whose chain *pointer* is null
        // (mixer.cpp:275-277, 291-293), so the empty "Aux 2" track is a
        // pass-through that would add 0.30 x the track signal - i.e. 1.3x
        // dry, +2.28 dB - to the master. 4.7.6 skipped an aux whose fx
        // chain *params* were empty (4.7.6 mixer.cpp:507-509, 527-529), so
        // that send was discarded there; keeping it zero reproduces the
        // 4.7.6 mix bit-exactly.
        const double send = options.reverb.value_or(true) ? options.reverb_send.value_or(0.30) : 0.0;
        params.aux_sends = loia::Vec<AuxSendParams>::of(AuxSendParams{static_cast<gain_t>(send), true}, AuxSendParams{0.0f, true});

        const loia::String name = track_name(master, track_id);
        const loia::Expected<void, loia::String> added = session->add_track(name, events, params);
        if (poll()) return abort_setup();
        if (!added) {
            if (const auto &limit = session->store_limit()) {
                return fail(ErrorCode::RESOURCE_LIMIT, loia::String(loia::StrView(limit->message)));
            }
            return fail(ErrorCode::ENGINE_FAILURE, loia::format("addTrack failed: {}", added.error()));
        }
        const auto sf_idx = static_cast<loia::usize>(resolved.soundfont);
        const loia::StrView sf_name = sf_idx < state.soundfont_display_names.size() ? loia::StrView(state.soundfont_display_names[sf_idx]) :
                                                                                      loia::StrView(params.source.resource_meta.id);
        for (const auto &sub : session->last_track_preset_substitutions()) {
            loia::String msg = sub.actual ? loia::format("Track '{}' ({}) in SoundFont '{}': bank {} program {} was not found and was "
                                                         "substituted with bank {} program {}.",
                                                         name, track_id.instrument_id, sf_name, sub.requested.bank, sub.requested.program,
                                                         sub.actual->bank, sub.actual->program) :
                                            loia::format("Track '{}' ({}) in SoundFont '{}': bank {} program {} was not found (no fallback "
                                                         "preset available).",
                                                         name, track_id.instrument_id, sf_name, sub.requested.bank, sub.requested.program);
            job.warnings_.emplace_back(loia::String(engrave::export_warning_code::audio_preset_substituted), loia::move(msg),
                                       engrave::ExportWarningObject{"track", track_id.instrument_id});
        }
    }

    {
        // Every sequencer has lowered its track and keeps its own copy of the dynamics, so the flat store
        // is released before synthesis. Drain cold owners and the retained context in polled strides,
        // then free the flat buffers. From here on the render holds no reference to the score.
        OfflineCancellation::EventReleaseScope phase;
        if (poll()) return abort_setup();
        if (!playback.release(loia::FnRef<bool()>(checkpoint)) || poll()) {
            return abort_setup();
        }
    }

    // Aux 0 is the Muse Reverb send target; aux 1 is empty (desktop adds
    // AUX_CHANNEL_NUM aux tracks, playbackcontroller.cpp:1717-1719, in
    // addAuxTrack (:1304-1360)).
    tracks_timer.reset();
    loia::Optional<OfflineTimer> aux_timer(loia::in_place, OfflineTiming::current().aux);
    TrackParams reverb_params;
    reverb_params.fx_chain = make_reverb_fx_chain();
    if (const auto aux = session->add_aux_track(::engrave::runtime::k_reverb_track_name, reverb_params); !aux) {
        return fail(ErrorCode::ENGINE_FAILURE, loia::format("addAuxTrack failed: {}", aux.error()));
    }
    if (const auto aux = session->add_aux_track(::engrave::runtime::k_aux_track_name, TrackParams()); !aux) {
        return fail(ErrorCode::ENGINE_FAILURE, loia::format("addAuxTrack failed: {}", aux.error()));
    }

    aux_timer.reset();
    if (poll()) return abort_setup();
    session->reset_sources();
    if (poll()) return abort_setup();
    setup_timer.reset();

    job.session_ = loia::move(session);
    job.format_ = options.format;
    job.soundtrack_format_ = make_soundtrack_format(options, output_spec(state.sample_rate_value));
    job.render_secs_ = render_secs;
    job.total_frames_ = total_frames;
    job.play_time_ = play_time;
    job.duration_secs_ = duration_secs_value;
    job.max_bytes_ = options.max_bytes;
    job.max_write_bytes_ = options.max_write_bytes;
    job.async_encode_ = threads > 1 && !engine::OfflineRenderSession::serial_only();
    job.timing_ = OfflineTiming::current();
    return job;
}

engrave::Result<engrave::AudioRenderResult> run_prepared_audio(OfflineRenderJob &job, loia::StrView output_path,
                                                               loia::Optional<loia::FnRef<bool()>> cancel,
                                                               const AudioRenderDebugHooks &hooks) {
    ScopedDenormalGuard denormal_guard;
    OfflineTimingReport timing_report;
    if (!job.ready()) return fail(ErrorCode::ENGINE_FAILURE, "audio render was not prepared or has already run");
    if (output_path.empty()) return fail(ErrorCode::ENGINE_FAILURE, "output path is empty");
    EngineAudio::State &state = *job.state_;
    OfflineTiming::current() = job.timing_;
    // A render runs once: the session is torn down on this thread before the
    // report prints, and the EngineAudio stays held until `job` is destroyed.
    loia::Box<engine::OfflineRenderSession> session = *job.session_.take();

    bool cancelled = false;
    const auto poll = [&] {
        if (!cancelled && cancel) {
            const ScopedDenormalGuard::Suspend suspend(denormal_guard);
            cancelled = (*cancel)();
        }
        return cancelled;
    };
    OfflineCancellation cancellation_scope(poll);

    // The writer reports completed frames after each successfully encoded block.
    state.midi_out_port.rendered_frames = 0;

    // An encoder thread writes the file in an async render and must not run the user callback; it
    // sees only the stop flag that the writer raises from this thread.
    loia::Atomic<bool> encoder_stop{false};
    const auto caller = loia::this_thread::id();
    const auto device_cancelled = [&] {
        return loia::this_thread::id() == caller ? poll() : encoder_stop.load(loia::MemoryOrder::Relaxed);
    };
    const auto remove_output = [output_path]() -> loia::Optional<loia::String> {
        auto removed = engrave::fs::remove(output_path);
        if (!removed.is_ok()) return removed.error().message;
        return loia::nullopt;
    };
    engrave::base::io::StreamingFileDevice device(output_path, job.max_bytes_, job.max_write_bytes_, device_cancelled);

    if (!device.open(engrave::base::io::IODevice::WRITE_ONLY)) {
        return fail(ErrorCode::IO, loia::format("cannot write {} output: '{}'", audio_format_name(job.format_), output_path));
    }
    auto cleanup = loia::make_defer([&] {
        device.close();
        session->set_mode(ProcessMode::IDLE);
        remove_output();
    });

    loia::Optional<loia::FnRef<EncoderFactory>> encoder_factory;
    if (hooks.encoder_factory) encoder_factory.emplace(hooks.encoder_factory);

    // The writer owns the render loop: it sets the source to PlayingOffline,
    // renders in 4096-frame chunks, encodes them (on its encoder thread when
    // async) and reports the completed frame count after each one.
    loia::Expected<void, loia::String> write_ret;
    {
        const ScopedDenormalGuard::RenderModePin render_fp_pin(denormal_guard);
        soundtrack::SoundTrackWriter writer(
            device, job.soundtrack_format_, job.render_secs_, session.get(),
            [&state](loia::u64 frames) { state.midi_out_port.rendered_frames = frames; }, encoder_factory, poll,
            job.async_encode_ ? &encoder_stop : nullptr);
        write_ret = writer.write();
    }

    // Flush before the FileSystem size check below.
    device.close();

    // Leave the graph idle, like AudioContext::doSaveSoundTrack()
    // (audiocontext.cpp:934-940).
    session->set_mode(ProcessMode::IDLE);

    if (poll()) {
        cleanup.dismiss();
        if (const auto remove_error = remove_output())
            return fail(ErrorCode::IO, loia::format("cannot remove cancelled audio output: {}", *remove_error));
        return fail(ErrorCode::CANCELLED, "audio render cancelled");
    }

    if (const auto &limit = session->store_limit()) {
        cleanup.dismiss();
        if (const auto remove_error = remove_output()) {
            return fail(ErrorCode::IO, loia::format("cannot remove over-budget audio output: '{}': {}", output_path, *remove_error));
        }
        return fail(ErrorCode::RESOURCE_LIMIT, loia::String(loia::StrView(limit->message)));
    }

    if (device.limit_exceeded()) {
        cleanup.dismiss();
        if (const auto remove_error = remove_output()) {
            return fail(ErrorCode::IO, loia::format("cannot remove over-budget audio output: '{}': {}", output_path, *remove_error));
        }
        return fail(ErrorCode::RESOURCE_LIMIT, "audio intermediate byte limit exceeded");
    }

    if (!write_ret || device.has_error()) {
        cleanup.dismiss();
        if (hooks.remove_on_encoder_failure) {
            if (const auto remove_error = remove_output()) {
                return fail(ErrorCode::IO, loia::format("cannot remove failed audio output: '{}': {}", output_path, *remove_error));
            }
        }
        // SoundTrackWriter fails when an encoder could not be created or
        // stopped accepting data, e.g. the destination is not writable, and
        // its message has no context. Name the format and path as well.
        const loia::StrView detail = device.has_error() ? loia::StrView(device.error_string()) : loia::StrView(write_ret.error());
        return fail(device.has_error() ? ErrorCode::IO : ErrorCode::ENGINE_FAILURE,
                    loia::format("{} encoder failed ({}): '{}'", audio_format_name(job.format_), detail, output_path));
    }

    const auto size = engrave::fs::file_size(output_path);
    if (!size) {
        cleanup.dismiss();
        if (hooks.remove_on_encoder_failure) {
            if (const auto remove_error = remove_output()) {
                return fail(ErrorCode::IO,
                            loia::format("cannot remove audio output after size error: '{}': {}", output_path, *remove_error));
            }
        }
        return fail(ErrorCode::IO, loia::format("cannot determine audio output size: '{}': {}", output_path, size.error().message));
    }
    if (*size == 0) {
        cleanup.dismiss();
        if (hooks.remove_on_encoder_failure) {
            if (const auto remove_error = remove_output()) {
                return fail(ErrorCode::IO, loia::format("cannot remove empty audio output: '{}': {}", output_path, *remove_error));
            }
        }
        return fail(ErrorCode::ENGINE_FAILURE, "audio export reported success but wrote no data");
    }

    cleanup.dismiss();
    return engrave::AudioRenderResult{
        .bytes = *size,
        .frames = job.total_frames_,
        .seconds = job.duration_secs_,
        .peak_sample = session->levels().peak_sample,
        .clipped_samples = session->levels().clipped_samples,
        .nonfinite_samples = session->levels().nonfinite_samples,
        .float_wav = job.format_ == engrave::AudioFormat::WAV && job.soundtrack_format_.sample_format == AudioSampleFormat::FLOAT32,
        .warnings = loia::move(job.warnings_),
    };
}

engrave::Result<engrave::AudioRenderResult> export_score_audio(EngineAudio &audio, MasterScore *master, loia::StrView output_path,
                                                               const engrave::AudioOptions &options,
                                                               loia::Span<const ResolvedTrackMix> tracks, int excerpt_id,
                                                               const engrave::AudioMix &master_mix, const AudioRenderDebugHooks &hooks,
                                                               double *play_time_secs) {
    if (output_path.empty()) return fail(ErrorCode::ENGINE_FAILURE, "output path is empty");
    LOIA_TRY_LET(auto job, prepare_score_audio(audio, master, options, tracks, excerpt_id, master_mix, hooks));
    const double play_time = job.play_time_secs();
    LOIA_TRY_LET(auto result, run_prepared_audio(job, output_path, options.cancelled, hooks));
    if (play_time_secs) *play_time_secs = play_time;
    return result;
}

engrave::Result<loia::Vec<ScoreAudioTrackInfo>> engine_audio_tracks(MasterScore *master, int excerpt_id) {
    if (!master) {
        return fail(ErrorCode::INVALID_ARGUMENT, "engine_audio_tracks: master score is null");
    }

    LOIA_TRY_LET(engrave::score::Score * selected, select_score(master, excerpt_id));

    return score_audio_track_info(selected);
}
} // namespace engrave::runtime
