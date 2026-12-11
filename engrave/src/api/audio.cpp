// The audio API: audio_tracks(), prepare_audio() with PreparedAudio::run(),
// and render_audio(). The tracks and the default mix come from the score code
// in engrave/src/audio/ (score_audio), the mix and the render from the engine
// driver there (engine_audio).
//
// The driver encodes to a file. PreparedAudio::run writes the caller's file;
// render_audio hands the encoded stream to a sink. The WAV and FLAC encoders
// patch their headers when the stream ends (the WAV chunk sizes, FLAC's
// STREAMINFO), so a truly streaming destination cannot work: render_audio runs
// into one temporary file in the engine's cache directory, which is then read
// back in chunks and removed.

module engrave;

import loia;
import engrave.fs;
import engrave.engraving.dom;
import engrave.audio.internal;
import engrave.internal;

namespace engrave {
namespace {

using mu::engraving::MasterScore;

constexpr loia::usize audio_chunk_bytes = 1 << 20;

loia::Optional<music::EngineAudioFormat> engine_format(AudioFormat format) {
    switch (format) {
        case AudioFormat::WAV: return music::EngineAudioFormat::WAV;
        case AudioFormat::FLAC: return music::EngineAudioFormat::FLAC;
        case AudioFormat::OPUS: return music::EngineAudioFormat::OGG;
        case AudioFormat::MP3: return music::EngineAudioFormat::MP3;
    }
    return loia::nullopt;
}

const char *file_extension(AudioFormat format) {
    switch (format) {
        case AudioFormat::WAV: return ".wav";
        case AudioFormat::FLAC: return ".flac";
        case AudioFormat::OPUS: return ".ogg";
        case AudioFormat::MP3: return ".mp3";
    }
    return ".audio";
}

bool is_lossy(AudioFormat format) { return format == AudioFormat::OPUS || format == AudioFormat::MP3; }

AudioMix to_mix(const music::AudioOutputParams &output) { return {output.volume_db, output.balance, output.muted, output.solo}; }

// A mix value the engine accepts; the ranges are the ones the host enforced.
loia::Optional<Error> mix_error(loia::Optional<double> volume_db, loia::Optional<double> balance, loia::StrView label) {
    if (volume_db && (!loia::is_finite(*volume_db) || *volume_db < -120.0 || *volume_db > 24.0))
        return Error{ErrorCode::INVALID_ARGUMENT, loia::format("{} volume_db must be finite and in [-120, 24]", label)};
    if (balance && (!loia::is_finite(*balance) || *balance < -1.0 || *balance > 1.0))
        return Error{ErrorCode::INVALID_ARGUMENT, loia::format("{} balance must be finite and in [-1, 1]", label)};
    return loia::nullopt;
}

// The index of the SoundFont a track plays: the default (the first) unless the
// track names one by index or by name. A name is the source path, file name or
// stem the caller registered, so it means the same after Engine::create and
// Engine::set_soundfonts; the loaded path listed by capabilities() (a retained
// copy after set_soundfonts) matches too. Exact paths win over file names and
// stems, then the earliest SoundFont wins.
Result<int> soundfont_index(const SoundFontSelection &selection, const loia::Vec<EngineSoundFont> &fonts) {
    if (loia::holds_alternative<loia::Monostate>(selection)) return 0;
    if (const auto *index = loia::get_if<loia::i32>(&selection)) {
        if (*index < 0 || static_cast<loia::usize>(*index) >= fonts.size())
            return fail(ErrorCode::INVALID_ARGUMENT, loia::format("no SoundFont {} of {}", *index, fonts.size()));
        return *index;
    }
    const loia::String &name = loia::get<loia::String>(selection);
    for (loia::usize index = 0; index < fonts.size(); ++index) {
        if (fonts[index].source == name || fonts[index].path == name) return static_cast<int>(index);
    }
    for (loia::usize index = 0; index < fonts.size(); ++index) {
        const EngineSoundFont &font = fonts[index];
        if (fs::filename(font.source) == name || fs::stem(font.source) == name || fs::stem(font.path) == name)
            return static_cast<int>(index);
    }
    loia::String available;
    for (const auto &font : fonts) {
        if (!available.empty()) available += ", ";
        available.append(fs::stem(font.source));
    }
    return fail(ErrorCode::NOT_FOUND, loia::format("no SoundFont named '{}' (available: {})", name, available));
}

struct TempFile {
    loia::String path;
    bool armed = true;

    TempFile(loia::String p, bool a = true) noexcept : path(loia::move(p)), armed(a) {}

    TempFile(const TempFile &) = delete;
    TempFile &operator=(const TempFile &) = delete;

    TempFile(TempFile &&other) noexcept : path(loia::move(other.path)), armed(loia::exchange(other.armed, false)) {}

    TempFile &operator=(TempFile &&other) noexcept {
        if (this == &other) return *this;
        if (armed && !path.empty()) {
            loia::ignore = fs::remove(path);
        }
        path = loia::move(other.path);
        armed = loia::exchange(other.armed, false);
        return *this;
    }

    ~TempFile() noexcept {
        if (!armed || path.empty()) return;
        loia::ignore = fs::remove(path);
    }
};

// The tracks of the selected score and its default mix, from the audiosettings
// the document was opened with (Document::Impl::audio_defaults).
struct MixContext {
    loia::Vec<music::ScoreAudioTrackInfo> tracks;
    music::AudioMix defaults;
};

Result<MixContext> resolve_mix(const music::ScoreAudioMixDefaults &audio_defaults, int excerpt_id, mu::engraving::Score &selected,
                               loia::StrView excerpt_name) {
    MixContext context;
    context.tracks = music::score_audio_track_info(&selected);
    context.defaults = music::score_audio_default_mix(audio_defaults, context.tracks.as_span(), excerpt_id, excerpt_name);
    return context;
}

loia::String excerpt_name_of(const music::ScoreProject &project, int excerpt_id) {
    if (excerpt_id < 0) return {};
    const auto &excerpts = project->master_score()->excerpts();
    if (static_cast<loia::usize>(excerpt_id) < excerpts.size() && excerpts[excerpt_id]) return excerpts[excerpt_id]->name();
    return {};
}

} // namespace

Result<AudioTracks> Document::audio_tracks(const ScoreSel &selection) {
    DocAccess::impl(*this).engine->check_thread();
    MasterScore &master = *DocAccess::impl(*this).project->master_score();
    const Result<int> excerpt_id = excerpt_id_of(master, selection);
    if (!excerpt_id) return loia::Unexpected(excerpt_id.error());
    const Result<mu::engraving::Score *> selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    const Result<MixContext> context = resolve_mix(DocAccess::impl(*this).audio_defaults, *excerpt_id, **selected,
                                                   excerpt_name_of(DocAccess::impl(*this).project, *excerpt_id));
    if (!context) return loia::Unexpected(context.error());

    AudioTracks result;
    result.master = to_mix(context->defaults.master);
    result.tracks.reserve(context->tracks.size());
    for (loia::usize index = 0; index < context->tracks.size(); ++index) {
        const music::ScoreAudioTrackInfo &track = context->tracks[index];
        AudioTrackInfo info;
        info.track = static_cast<loia::i32>(index);
        info.part_id = track.part_id;
        info.instrument_id = track.instrument_id;
        info.part_name = track.part_name;
        info.instrument_name = track.instrument_name;
        info.chord_symbols = track.chord_symbols;
        info.mix = to_mix(context->defaults.tracks[index].output);
        result.tracks.push_back(loia::move(info));
    }
    return result;
}

namespace {

// The public error for a failed prepare or run.
loia::Unexpected<Error> render_failure(const music::AudioRenderResult &rendered) {
    switch (rendered.failure) {
        case music::AudioRenderResult::Failure::CANCELLED: return fail(ErrorCode::CANCELLED, rendered.error);
        case music::AudioRenderResult::Failure::RESOURCE_LIMIT: return fail(ErrorCode::RESOURCE_LIMIT, rendered.error);
        case music::AudioRenderResult::Failure::INVALID_SCORE: return fail(ErrorCode::INVALID_ARGUMENT, rendered.error);
        case music::AudioRenderResult::Failure::IO: return fail(ErrorCode::IO, rendered.error);
        case music::AudioRenderResult::Failure::ENGINE_FAILURE:
        case music::AudioRenderResult::Failure::NONE: break;
    }
    return fail(ErrorCode::ENGINE_FAILURE, rendered.error);
}

} // namespace

struct PreparedAudio::Impl {
    Impl(loia::Atomic<bool> &job_active, music::PreparedAudioRender render, loia::u64 revision) noexcept
        : job_active(job_active), render(loia::move(render)), revision(revision) {
        // Published only after allocation succeeds so allocation failure never poisons the lane.
        job_active.store(true, loia::MemoryOrder::Release);
    }

    // The render graph is gone before the Engine may start another render or be released.
    ~Impl() {
        render = {};
        job_active.store(false, loia::MemoryOrder::Release);
    }

    Impl(const Impl &) = delete;
    Impl &operator=(const Impl &) = delete;

    loia::Atomic<bool> &job_active;
    music::PreparedAudioRender render;
    loia::u64 revision = 0;
};

PreparedAudio::PreparedAudio(loia::Box<Impl> impl) noexcept : impl_(loia::move(impl)) {}

PreparedAudio::PreparedAudio(PreparedAudio &&) noexcept = default;
PreparedAudio &PreparedAudio::operator=(PreparedAudio &&) noexcept = default;
PreparedAudio::~PreparedAudio() = default;

loia::u64 PreparedAudio::source_revision() const noexcept { return impl_ ? (*impl_)->revision : 0; }

Result<AudioRenderResult> PreparedAudio::run(loia::StrView output_path, loia::Optional<loia::FnRef<bool()>> cancelled) {
    if (!impl_ || !(*impl_)->render.ready())
        return fail(ErrorCode::INVALID_ARGUMENT, "the prepared audio has already run or was moved from");
    if (output_path.empty()) return fail(ErrorCode::INVALID_ARGUMENT, "the audio output path is empty");
    const loia::String path = fs::to_generic(output_path);
    loia::UniqueFn<bool() const> poll;
    // run_prepared_audio runs synchronously and destroys its file device before returning.
    if (cancelled) poll = [fn = *cancelled] { return fn(); };
    const music::AudioRenderResult rendered = music::run_prepared_audio((*impl_)->render, path, loia::move(poll));
    if (rendered.ok) return AudioRenderResult{rendered.bytes, rendered.frames, rendered.duration_secs};
    return render_failure(rendered);
}

Result<PreparedAudio> Document::prepare_audio(const AudioOptions &options) {
    DocAccess::impl(*this).engine->check_thread();
    const auto format = engine_format(options.format);
    if (!format) return fail(ErrorCode::INVALID_ARGUMENT, "unrecognized audio format");
    if (options.cancelled && (*options.cancelled)()) return fail(ErrorCode::CANCELLED, "audio render cancelled");
    EngineState &engine = *DocAccess::impl(*this).engine;
    if (engine.audio_job_active.load(loia::MemoryOrder::Acquire))
        return fail(ErrorCode::RESOURCE_LIMIT, "another audio render is already active");
    MasterScore &master = *DocAccess::impl(*this).project->master_score();
    const Result<int> excerpt_id = excerpt_id_of(master, options.score);
    if (!excerpt_id) return loia::Unexpected(excerpt_id.error());
    const Result<mu::engraving::Score *> selected = select_score(master, options.score);
    if (!selected) return loia::Unexpected(selected.error());

    if (engine.soundfonts.empty()) return fail(ErrorCode::UNSUPPORTED, "no SoundFont is selected (an empty list disables audio)");
    if (options.sample_rate != 0 && options.sample_rate != engine.audio_sample_rate) {
        return fail(ErrorCode::UNSUPPORTED,
                    loia::format("the Engine renders at {} Hz, not {}", engine.audio_sample_rate, options.sample_rate));
    }
    if (options.bit_depth != 0) {
        if (is_lossy(options.format)) return fail(ErrorCode::INVALID_ARGUMENT, "bit_depth applies to WAV and FLAC, not to a lossy format");
        const bool allowed = options.format == AudioFormat::WAV ?
                                 options.bit_depth == 16 || options.bit_depth == 24 || options.bit_depth == 32 :
                                 options.bit_depth == 16 || options.bit_depth == 24;
        if (!allowed)
            return fail(ErrorCode::INVALID_ARGUMENT,
                        loia::format("{} does not take a bit depth of {}", to_string(options.format), options.bit_depth));
    }
    if (options.bitrate_kbps != 0) {
        if (!is_lossy(options.format))
            return fail(ErrorCode::INVALID_ARGUMENT, "bitrate_kbps applies to Opus and MP3, not to a lossless format");
        if (options.bitrate_kbps < 32 || options.bitrate_kbps > 512)
            return fail(ErrorCode::INVALID_ARGUMENT, loia::format("bitrate_kbps must be between 32 and 512, not {}", options.bitrate_kbps));
    }
    if (!loia::is_finite(options.reverb_send) || options.reverb_send < 0.0 || options.reverb_send > 1.0)
        return fail(ErrorCode::INVALID_ARGUMENT, "reverb_send must be in [0, 1]");
    if (const auto error = mix_error(options.master_volume_db, options.master_balance, "master")) return loia::Unexpected(*error);

    const Result<MixContext> context = resolve_mix(DocAccess::impl(*this).audio_defaults, *excerpt_id, **selected,
                                                   excerpt_name_of(DocAccess::impl(*this).project, *excerpt_id));
    if (!context) return loia::Unexpected(context.error());

    auto by_track = loia::Vec<const AudioTrackOptions *>::filled(context->tracks.size(), nullptr);
    for (const AudioTrackOptions &track : options.tracks) {
        if (track.track < 0 || static_cast<loia::usize>(track.track) >= context->tracks.size())
            return fail(ErrorCode::INVALID_ARGUMENT, loia::format("no track {} of {}", track.track, context->tracks.size()));
        if (by_track[static_cast<loia::usize>(track.track)])
            return fail(ErrorCode::INVALID_ARGUMENT, loia::format("track {} is named twice", track.track));
        if (!track.preset.empty()) return fail(ErrorCode::UNSUPPORTED, "choosing a preset is not supported");
        if (const auto error = mix_error(track.volume_db, track.balance, loia::format("track {}", track.track))) {
            return loia::Unexpected(*error);
        }
        by_track[static_cast<loia::usize>(track.track)] = &track;
    }

    music::AudioRenderRequest request;
    request.format = *format;
    request.excerpt_id = *excerpt_id;
    request.use_repeats = options.use_repeats;
    request.master_volume_db = options.master_volume_db.value_or(context->defaults.master.volume_db);
    request.master_balance = options.master_balance.value_or(context->defaults.master.balance);
    request.bit_rate = options.bitrate_kbps;
    request.bit_depth = options.bit_depth;
    request.max_bytes = options.max_bytes;
    request.max_write_bytes = options.max_write_bytes;
    // Preserve stateful mutable predicates across setup and run in synchronous render_audio.
    if (options.cancelled) request.cancelled = [cancelled = *options.cancelled] { return cancelled(); };
    request.reverb = options.reverb;
    request.reverb_send = options.reverb_send;
    request.tracks.resize(context->tracks.size());
    for (loia::usize index = 0; index < context->tracks.size(); ++index) {
        const music::AudioOutputParams &defaults = context->defaults.tracks[index].output;
        music::EngineAudioTrackParams &track = request.tracks[index];
        track.volume_db = defaults.volume_db;
        track.balance = defaults.balance;
        track.muted = defaults.muted;
        track.solo = defaults.solo;
        if (const AudioTrackOptions *override = by_track[index]) {
            track.volume_db = override->volume_db.value_or(track.volume_db);
            track.balance = override->balance.value_or(track.balance);
            track.muted = override->mute.value_or(track.muted);
            track.solo = override->solo.value_or(track.solo);
            const Result<int> font = soundfont_index(override->soundfont, engine.soundfonts);
            if (!font) return loia::Unexpected(font.error());
            track.soundfont = *font;
        }
    }

    // The audio engine is process-global and starts on first use, never at
    // Engine::create: a caller that only reads or draws pages pays nothing.
    music::EngineAudioSetup setup;
    setup.sample_rate = engine.audio_sample_rate;
    setup.audio_threads = engine.audio_threads;
    setup.soundfonts = engine.soundfont_paths();
    loia::String error;
    // This is also a cheap no-op for an unchanged selection; a replacement is
    // refreshed here rather than by set_soundfonts().
    if (!music::initialize_engine_audio((*engine.context)->audio(), setup, &error)) return fail(ErrorCode::INVALID_INPUT, error);

    auto prepared = music::prepare_score_audio((*engine.context)->audio(), &master, request);
    if (!prepared) return render_failure(prepared.error());
    return PreparedAudio(
        loia::make_box<PreparedAudio::Impl>(engine.audio_job_active, loia::move(*prepared), DocAccess::impl(*this).revision));
}

Result<AudioRenderResult> Document::render_audio(const AudioOptions &options, ByteSink sink) {
    EngineState &engine = *DocAccess::impl(*this).engine;
    engine.check_thread();
    loia::Optional<TempFile> file;
    loia::Optional<Result<AudioRenderResult>> rendered;
    {
        Result<PreparedAudio> prepared = prepare_audio(options);
        if (!prepared) return loia::Unexpected(prepared.error());

        loia::ignore = fs::create_directories(engine.cache_dir);
        if (!fs::is_directory(engine.cache_dir))
            return fail(ErrorCode::IO, "cannot use the cache directory '" + engine.cache_dir + "' for the render");
        const loia::u64 process = loia::env::current_pid();
        file.emplace(TempFile{
            fs::join(engine.cache_dir,
                     loia::format("engrave-audio-{}-{}{}", process, ++engine.audio_render_index, file_extension(options.format))),
            false,
        });

        // run_prepared_audio removes the file on any post-open failure,
        // so arm TempFile cleanup only after run() succeeds to avoid double removal.
        rendered.emplace(prepared->run(file->path, options.cancelled));
        if (*rendered) file->armed = true;
    }
    // Release the prepared render graph and audio lane before calling the synchronous sink.
    if (!*rendered) return loia::Unexpected(rendered->error());

    // Publication starts only after the whole encoded file has succeeded.
    if (options.cancelled && (*options.cancelled)()) return fail(ErrorCode::CANCELLED, "audio render cancelled");
    auto in = fs::File::open(file->path, fs::OpenMode::Read);
    if (!in) return fail(ErrorCode::IO, "cannot read the rendered audio '" + file->path + "'");
    loia::u64 bytes = 0;
    loia::Vec<loia::u8> chunk(audio_chunk_bytes);
    for (;;) {
        if (options.cancelled && (*options.cancelled)()) return fail(ErrorCode::CANCELLED, "audio render cancelled");
        auto count = in->read(chunk.as_span());
        if (!count) return fail(ErrorCode::IO, "cannot read the rendered audio '" + file->path + "'");
        if (*count == 0) break;
        sink(loia::Span<const loia::u8>(chunk.data(), *count));
        bytes += static_cast<loia::u64>(*count);
    }
    return AudioRenderResult{bytes, (*rendered)->frames, (*rendered)->seconds};
}

} // namespace engrave
