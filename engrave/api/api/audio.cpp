// The audio API: audio_tracks(), prepare_audio() with PreparedAudio::run(),
// and render_audio(). The tracks and the default mix come from the score code
// in engrave/api/audio/ (score_audio), the mix and the render from the engine
// driver there (engine_audio).
//
// The driver encodes to a file. PreparedAudio::run writes the caller's file;
// render_audio hands the encoded stream to a sink. The WAV and FLAC encoders
// patch their headers when the stream ends (the WAV chunk sizes, FLAC's
// STREAMINFO), so a truly streaming destination cannot work: render_audio runs
// into one temporary file in the engine's cache directory, which is then read
// back in chunks and removed.

module;

#include <loia/macros/try.h>

module engrave;

import loia;
import engrave.fs;
import engrave.score.dom;
import engrave.api.internal.audio;
import engrave.api.internal;

namespace engrave {
namespace {

using engrave::score::MasterScore;

constexpr loia::usize audio_chunk_bytes = 1 << 20;

bool is_valid_audio_format(AudioFormat format) noexcept {
    switch (format) {
        case AudioFormat::WAV:
        case AudioFormat::FLAC:
        case AudioFormat::OPUS:
        case AudioFormat::MP3: return true;
    }
    return false;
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

// A mix value the engine accepts; the ranges are the ones the host enforced.
loia::Optional<Error> mix_error(loia::Optional<double> volume_db, loia::Optional<double> balance, loia::StrView label) {
    if (volume_db && (!loia::is_finite(*volume_db) || *volume_db < -120.0 || *volume_db > 24.0))
        return Error{ErrorCode::INVALID_ARGUMENT, loia::format("{} volume_db must be finite and in [-120, 24]", label)};
    if (balance && (!loia::is_finite(*balance) || *balance < -1.0 || *balance > 1.0))
        return Error{ErrorCode::INVALID_ARGUMENT, loia::format("{} balance must be finite and in [-1, 1]", label)};
    return loia::nullopt;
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

} // namespace

struct PreparedAudio::Impl {
    Impl(loia::Atomic<bool> &job_active, engrave::runtime::OfflineRenderJob job, loia::u64 revision) noexcept
        : job_active(job_active), job(loia::move(job)), revision(revision) {
        // Published only after allocation succeeds so allocation failure never poisons the lane.
        job_active.store(true, loia::MemoryOrder::Release);
    }

    // The render graph is gone before the Engine may start another render or be released.
    ~Impl() {
        following.clear();
        job = {};
        job_active.store(false, loia::MemoryOrder::Release);
    }

    Impl(const Impl &) = delete;
    Impl &operator=(const Impl &) = delete;

    loia::Atomic<bool> &job_active;
    engrave::runtime::OfflineRenderJob job;
    loia::u64 revision = 0;
    loia::Vec<runtime::OfflineRenderJob> following;
    loia::usize next = 0;
};

PreparedAudio::PreparedAudio(loia::Box<Impl> impl) noexcept : impl_(loia::move(impl)) {}

PreparedAudio::PreparedAudio(PreparedAudio &&) noexcept = default;
PreparedAudio &PreparedAudio::operator=(PreparedAudio &&) noexcept = default;
PreparedAudio::~PreparedAudio() = default;

loia::u64 PreparedAudio::source_revision() const noexcept { return impl_ ? (*impl_)->revision : 0; }

Result<AudioRenderResult> PreparedAudio::run(loia::StrView output_path, loia::Optional<loia::FnRef<bool()>> cancelled,
                                             loia::Optional<loia::u64> max_bytes) {
    if (!impl_ || (*impl_)->next > (*impl_)->following.size())
        return fail(ErrorCode::INVALID_ARGUMENT, "the prepared audio has already run or was moved from");
    if (output_path.empty()) return fail(ErrorCode::INVALID_ARGUMENT, "the audio output path is empty");
    const loia::String path = fs::to_generic(output_path);
    auto &batch = **impl_;
    auto &job = batch.next == 0 ? batch.job : batch.following[batch.next - 1];
    ++batch.next;
    if (max_bytes) job.limit_file_bytes(*max_bytes);
    return engrave::runtime::run_prepared_audio(job, path, cancelled);
}

static Result<runtime::OfflineRenderJob> prepare_audio_item(Document &document, AudioOptions options,
                                                            const runtime::OfflineRenderJob *owner) {
    if (!is_valid_audio_format(options.format)) return fail(ErrorCode::INVALID_ARGUMENT, "unrecognized audio format");
    if (options.cancelled && (*options.cancelled)()) return fail(ErrorCode::CANCELLED, "audio render cancelled");
    EngineState &engine = *DocAccess::impl(document).engine;
    if (!owner) {
        if (engine.audio_job_active.load(loia::MemoryOrder::Acquire))
            return fail(ErrorCode::RESOURCE_LIMIT, "another audio render is already active");
        engine.drain_soundfonts();
    }
    MasterScore &master = *DocAccess::impl(document).master;
    LOIA_TRY_LET(const auto excerpt_id, excerpt_id_of(master, options.score));
    LOIA_TRY_LET(auto mix, document.audio_mix(options.score));
    options.reverb = options.reverb.value_or(mix.reverb);
    options.reverb_send = options.reverb_send.value_or(mix.reverb_send);

    if (engine.soundfonts().empty()) return fail(ErrorCode::UNSUPPORTED, "no SoundFont is selected (an empty list disables audio)");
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
    if (!loia::is_finite(*options.reverb_send) || *options.reverb_send < 0.0 || *options.reverb_send > 1.0)
        return fail(ErrorCode::INVALID_ARGUMENT, "reverb_send must be in [0, 1]");
    if (const auto error = mix_error(options.master_volume_db, options.master_balance, "master")) return loia::Unexpected(*error);

    loia::Vec<runtime::ResolvedTrackMix> tracks(mix.tracks.size());
    loia::Vec<loia::Optional<ExportWarning>> fallback_warnings(mix.tracks.size());
    auto seen = loia::Vec<loia::u8>::filled(tracks.size(), 0);
    const loia::String default_sf_name = engine.soundfont_display_name(0);
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        const auto &m = mix.tracks[i];
        tracks[i].mix = {m.gain_db, m.pan, m.mute, m.solo};
        if (m.soundfont && !m.soundfont->empty()) {
            if (auto idx = engine.soundfont_index(AssetRef{*m.soundfont})) {
                tracks[i].soundfont = *idx;
            } else {
                fallback_warnings[i].emplace(loia::String(export_warning_code::audio_soundfont_fallback),
                                             loia::format("Track ({}): configured SoundFont '{}' is not loaded; falling back to '{}'.",
                                                          m.track.instrument_id, *m.soundfont, default_sf_name),
                                             ExportWarningObject{"track", m.track.instrument_id});
            }
        }
    }
    for (const auto &patch : options.tracks) {
        if (patch.part) return fail(ErrorCode::INVALID_ARGUMENT, "live part selectors apply only to mix edits");
        if (!patch.preset.empty()) return fail(ErrorCode::UNSUPPORTED, "choosing a preset is not supported");
        auto it = loia::find_if(mix.tracks.begin(), mix.tracks.end(), [&](const auto &t) { return t.track == patch.track; });
        if (it == mix.tracks.end()) return fail(ErrorCode::INVALID_ARGUMENT, "the selected track does not belong to this score");
        auto i = static_cast<loia::usize>(it - mix.tracks.begin());
        if (seen[i]++) return fail(ErrorCode::INVALID_ARGUMENT, "duplicate audio track");
        if (auto error = mix_error(patch.gain_db, patch.pan, "track")) return loia::Unexpected(*error);
        auto &track = tracks[i];
        track.mix = {patch.gain_db.value_or(it->gain_db), patch.pan.value_or(it->pan), patch.mute.value_or(it->mute),
                     patch.solo.value_or(it->solo)};
        if (patch.soundfont) {
            const auto *name = loia::get_if<loia::String>(&*patch.soundfont);
            if (name && name->empty()) {
                track.soundfont = 0;
            } else {
                LOIA_TRY_ASSIGN(track.soundfont, engine.soundfont_index(*patch.soundfont));
            }
            fallback_warnings[i].reset();
        }
    }
    if (mix.master.mute)
        for (auto &track : tracks) track.mix.mute = true;

    // The audio engine is process-global and starts on first use, never at
    // Engine::create: a caller that only reads or draws pages pays nothing.
    if (!owner) {
        engrave::runtime::EngineAudioSetup setup;
        setup.sample_rate = engine.audio_sample_rate;
        setup.audio_threads = engine.audio_threads;
        setup.soundfonts = engine.soundfont_paths();
        setup.soundfont_display_names.reserve(setup.soundfonts.size());
        for (loia::usize i = 0; i < setup.soundfonts.size(); ++i) setup.soundfont_display_names.push_back(engine.soundfont_display_name(i));
        if (!engine.validated_soundfonts) {
            LOIA_TRY_LET(auto validated, engrave::runtime::validate_engine_soundfonts(engine.soundfonts(), engine.soundfont_metadata));
            validated.remember(engine.soundfont_metadata);
            engine.validated_soundfonts = loia::move(validated);
        }
        if (engine.validated_soundfonts) setup.validated = &*engine.validated_soundfonts;
        // This is also a cheap no-op for an unchanged selection; a replacement is
        // refreshed here rather than by set_soundfonts().
        LOIA_TRY_VOID(engrave::runtime::initialize_engine_audio((*engine.context)->audio(), setup));
    }
    LOIA_TRY_LET(auto job, engrave::runtime::prepare_score_audio((*engine.context)->audio(), &master, options, tracks.as_span(), excerpt_id,
                                                                 mix.master, {}, owner));
    const bool has_solo = loia::any_of(tracks.begin(), tracks.end(), [](const auto &t) { return t.mix.solo; });
    for (loia::usize i = 0; i < fallback_warnings.size(); ++i) {
        if (!fallback_warnings[i]) continue;
        if (tracks[i].mix.mute || (has_solo && !tracks[i].mix.solo) || mix.tracks[i].track.chord_symbols) continue;
        job.append_warning(loia::move(*fallback_warnings[i]));
    }
    return job;
}

Result<PreparedAudio> Document::prepare_audio(const AudioOptions &input) {
    return prepare_audio_batch(loia::Span<const AudioOptions>(&input, 1));
}

Result<PreparedAudio> Document::prepare_audio_batch(loia::Span<const AudioOptions> options) {
    EngineState &engine = *DocAccess::impl(*this).engine;
    engine.check_thread();
    if (options.empty()) return fail(ErrorCode::INVALID_ARGUMENT, "empty audio batch");
    LOIA_TRY_LET(auto first, prepare_audio_item(*this, options[0], nullptr));
    auto batch = loia::make_box<PreparedAudio::Impl>(engine.audio_job_active, loia::move(first), DocAccess::impl(*this).revision);
    batch->following.reserve(options.size() - 1);
    for (loia::usize i = 1; i < options.size(); ++i) {
        LOIA_TRY_LET(auto job, prepare_audio_item(*this, options[i], &batch->job));
        batch->following.push_back(loia::move(job));
    }
    return PreparedAudio(loia::move(batch));
}

Result<AudioRenderResult> Document::render_audio(const AudioOptions &options, ByteSink sink) {
    EngineState &engine = *DocAccess::impl(*this).engine;
    engine.check_thread();
    const auto drain = loia::make_defer([&] { engine.drain_soundfonts(); });
    loia::Optional<TempFile> file;
    AudioRenderResult rendered;
    {
        LOIA_TRY_LET(auto prepared, prepare_audio(options));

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
        LOIA_TRY_ASSIGN(rendered, prepared.run(file->path, options.cancelled));
        file->armed = true;
    }
    // Release the prepared render graph and audio lane before calling the synchronous sink.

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
    rendered.bytes = bytes;
    return rendered;
}

} // namespace engrave
