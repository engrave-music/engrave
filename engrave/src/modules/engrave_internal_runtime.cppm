// SPDX-License-Identifier: GPL-3.0-only
export module engrave.internal:runtime;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave;
import engrave.fs;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.iex.musicxml;
import engrave.audio.internal;

extern "C" {
struct _cairo_surface;
}

export namespace music {

struct ExportOptions {
    int page = 0;
    // PDF only: the pages the document holds, both ends inclusive. A negative
    // last_page means the score's last page.
    int first_page = 0;
    int last_page = -1;
    int excerpt_id = -1;
    // Public score export: write an independent score, with no links to the
    // source master and with an inline style for uncompressed master MSCX.
    bool standalone_score = false;
    // Internal checkpoints preserve native numeric values without refreshing
    // fonts or geometry.
    bool transaction_snapshot = false;
    bool compress = true;
    int png_dpi = 144;
    bool draw_page_background = false;
    bool transparent = true;
    loia::UniqueFn<bool() const> cancelled;
    loia::Optional<loia::u64> max_bytes;
    bool midi_expand_repeats = true;
    bool midi_export_rpns = true;
};

// These are private core helpers, not a public API. They take raw pointers to
// document-owned objects and must be called on the MasterScore's owner thread.
// A returned Score* is non-owning and is valid only while the MasterScore that
// owns it is alive.
// Returns the full score for excerpt_id == -1, otherwise the excerpt score at
// that index. Selection only validates ownership; geometry consumers prepare layout.
// Returns INVALID_ARGUMENT when score is null or excerpt_id < -1, NOT_FOUND for
// an out-of-range id, and ENGINE_FAILURE when the excerpt has no usable,
// document-owned score.
engrave::Result<mu::engraving::Score *> select_score(mu::engraving::MasterScore *score, int excerpt_id = -1);

// Scalar header fields of score metadata (title/composer fallbacks use source
// font size, alignment, and header order).
struct ScoreSummary {
    loia::String title;
    loia::String subtitle;
    loia::String composer;
    loia::String poet;
    loia::String timesig;
    loia::String mscore_version;
    int file_version = 0;
    int measures = 0;
    int keysig = 0;
    int duration = 0; // seconds, repeats expanded
};

ScoreSummary score_summary(const mu::engraving::Score &score);

// Adapted from partitioncloud/webmscore web/importexport/positionjsonwriter.cpp.
// Layout coordinates use the upstream 1200-DPI units; event times are milliseconds.
// Requires a laid-out score and execution on its owner thread. IDs are local to this result.
struct PositionVisitor {
    loia::FnRef<bool(int, double, double, double, double, int)> element;
    loia::FnRef<bool(int, int)> event;
};

// The counting pass does not build an id index. The emitting pass can reserve
// the exact count before the shared traversal begins.
// Returns Err on invalid/unlaid-out score, Ok(nullopt) when the visitor stops
// early, and Ok(page_size) on completion.
engrave::Result<loia::Optional<loia::Pair<double, double>>> visit_score_positions(mu::engraving::Score *score, bool segments,
                                                                                  const PositionVisitor &visitor, bool resolve_ids,
                                                                                  loia::usize element_count = 0);

// Implemented alongside the application metadata; no generated headers leak out.
const char *engine_version();

inline constexpr loia::usize k_max_worker_threads = 64;

// Threads for one render's parallel work (audio synthesis and encoding, PNG
// deflate), from EngineOptions::audio_threads: 0 picks one thread per spare
// core, at most 8. ENGRAVE_AUDIO_THREADS, when a positive integer, overrides
// the configured value.
loia::usize render_worker_threads(int configured);

// The engine's services, owned in a fixed initialisation order and destroyed in
// the reverse order (see notes/cleanup/c5/DESIGN.md in the superproject). One
// context per process, created and destroyed on the owner thread; every
// document of the engine must be destroyed first.
struct EngineContext {
    struct PrivateTag {
        explicit PrivateTag() = default;
    };

    // assets is the UTF-8 path of the resource directory; cache_root the UTF-8
    // parent of the runtime cache directory (empty: the system temporary
    // directory). Returns INVALID_ARGUMENT when the resources are missing,
    // before any process state changes; ENGINE_FAILURE for a second context
    // in the process or a failed initialisation. Failed initialisation tears
    // down the partial context so another attempt can proceed.
    static engrave::Result<loia::Box<EngineContext>> create(loia::StrView assets, loia::StrView cache_root = {});
    explicit EngineContext(PrivateTag);
    ~EngineContext();

    EngineContext(const EngineContext &) = delete;
    EngineContext &operator=(const EngineContext &) = delete;

    muse::io::NativeFileSystem &file_system() const;
    RuntimeAssets &assets() const;
    EngineAudio &audio() const;

    inline EngineAudio *existing_audio() const { return audio_; }

    music::RuntimeFontsDatabase &fonts_database() const;
    // The services every score of this engine is built with. Tests may replace
    // a service before they create scores.
    mu::engraving::EngravingServices &engraving() const;
    const muse::mpe::ArticulationProfilesRepository &articulation_profiles() const;
    const mu::iex::musicxml::MusicXmlConfiguration &music_xml() const;

private:
    // Created by audio(), which lives in engrave_audio_internal with the deleter it
    // installs. A loia::Box<EngineAudio> member would make ~EngineContext (core)
    // reference ~EngineAudio and pull the audio services into every core-only binary.
    mutable EngineAudio *audio_ = nullptr;
    mutable void (*audio_deleter_)(EngineAudio *) = nullptr;
    struct Impl;
    mutable loia::Box<Impl> impl_;
};

using ScoreProject = loia::Arc<mu::engraving::EngravingProject>;
engrave::Result<ScoreProject> load_native_score(const EngineContext &context, loia::StrView bytes, loia::StrView format,
                                                bool transaction_snapshot = false);

inline engrave::Result<ScoreProject> load_native_score(const EngineContext &context, loia::Span<const loia::u8> bytes, loia::StrView format,
                                                       bool transaction_snapshot = false) {
    return load_native_score(context, loia::StrView(reinterpret_cast<const char *>(bytes.data()), bytes.size()), format,
                             transaction_snapshot);
}

// Loads the .mscx of an MSCX directory (score_style.mss and META-INF/ beside
// it, the layout of the score templates) with load_native_score's post-load steps.
engrave::Result<ScoreProject> load_native_score_dir(const EngineContext &context, loia::StrView mscx_path);
// The post-load steps every reader converges on: ties, MIDI wiring, master-score
// setup, playback programs, LOAD normalization and automation. ENGINE_FAILURE
// when the master score setup fails.
engrave::Result<void> finish_load(mu::engraving::EngravingProject &project);
engrave::Result<loia::Vec<loia::u8>> export_native_score(const EngineContext &context, const ScoreProject &project, engrave::Format format,
                                                         const ExportOptions &options = {});
// fail_on_loss refuses any degradation warning after planning, before a byte is serialized.
engrave::Result<engrave::ExportOutput> export_native_score_470(mu::engraving::Score &selected, engrave::Format format, bool fail_on_loss);

engrave::Result<loia::Vec<loia::u8>> render_score(const EngineContext &engine, mu::engraving::Score *score, engrave::RenderFormat format,
                                                  const ExportOptions &options = {});

// One page drawn for PNG and not yet deflated. It owns its image surface
// alone, so encode() may run on any one thread while the engine draws on.
struct PngRaster {
    PngRaster() = default;
    PngRaster(PngRaster &&other) noexcept;
    PngRaster &operator=(PngRaster &&other) noexcept;
    ~PngRaster();

    enum class EncodeStatus { OK, LIMIT_EXCEEDED, STOPPED };

    struct EncodedPage {
        EncodeStatus status = EncodeStatus::OK;
        loia::Vec<loia::u8> bytes;
    };

    // Raw pixel memory; bounds how many pages may wait to be encoded.
    loia::usize bytes() const noexcept;
    // Deflates the page and releases the surface; stops when shared_bytes + chunk
    // exceeds max_bytes or shared_stop becomes true, and returns an error on a
    // Cairo failure.
    engrave::Result<EncodedPage> encode(loia::Optional<loia::u64> max_bytes = {}, loia::Atomic<loia::u64> *shared_bytes = nullptr,
                                        const loia::Atomic<bool> *shared_stop = nullptr);

    int page = 0, dpi = 0;
    double raster_seconds = 0, encode_seconds = 0;

private:
    friend engrave::Result<PngRaster> rasterize_png(const EngineContext &, mu::engraving::Score *, const ExportOptions &);
    _cairo_surface *surface_ = nullptr;
};

// Draws options.page exactly as render_score(..., RenderFormat::PNG, options) does, polling
// options.cancelled the same way, but stops before encoding.
engrave::Result<PngRaster> rasterize_png(const EngineContext &engine, mu::engraving::Score *score, const ExportOptions &options);
bool render_timing_enabled();

// Imports Guitar Pro 3/4/5/6/7 (.gp3/.gp4/.gp5/.gpx/.gp) and Power Tab (.ptb)
// bytes into an already-created master score. The caller owns layout setup.
engrave::Result<void> import_guitarpro_score(mu::engraving::MasterScore *score, loia::StrView bytes);

} // namespace music

export namespace engrave {

// Imports an MNX document. Malformed input (invalid JSON, a schema violation or a semantic
// error) is INVALID_INPUT; a failed post-load setup is finish_load's ENGINE_FAILURE.
Result<music::ScoreProject> open_mnx(music::EngineContext &context, loia::StrView bytes);

bool looks_like_xml(loia::StrView data);
// The format the content identifies itself as, in this order: a zip whose
// META-INF/container.xml lists an .mscx (MSCZ) or a MusicXML rootfile (MXL),
// or that holds Content/score.gpif (GP7); a MIDI header; an XML document whose
// root is <museScore> (MSCX) or <score-partwise>/<score-timewise> (MusicXML);
// the Guitar Pro and Power Tab magics.
loia::Optional<Format> sniff_format(loia::StrView data);
loia::Optional<Format> format_from_extension(loia::StrView name);

} // namespace engrave
