// SPDX-License-Identifier: GPL-3.0-only
export module engrave.api.internal:runtime;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.io.musicxml;
import engrave.api.internal.audio;

extern "C" {
struct _cairo_surface;
}

export namespace engrave::runtime {

struct ScoreWriteOptions {
    int excerpt_id = -1;
    // Public score export: write an independent score, with no links to the
    // source master and with an inline style for uncompressed master MSCX.
    bool standalone_score = false;
    // Internal checkpoints preserve native numeric values without refreshing
    // fonts or geometry.
    bool transaction_snapshot = false;
    bool compress = true;
    bool midi_expand_repeats = true;
    bool midi_export_rpns = true;
    loia::Optional<loia::FnRef<bool(engrave::score::MscWriter &)>> archive;
};

struct RenderRequest {
    int page = 0;
    // PDF only: the pages the document holds, both ends inclusive. A negative
    // last_page means the score's last page.
    int first_page = 0;
    int last_page = -1;
    int png_dpi = 144;
    bool draw_page_background = false;
    bool transparent = true;
    loia::UniqueFn<bool() const> cancelled;
    loia::Optional<loia::u64> max_bytes;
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
engrave::Result<engrave::score::Score *> select_score(engrave::score::MasterScore *score, int excerpt_id = -1);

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

ScoreSummary score_summary(const engrave::score::Score &score);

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
engrave::Result<loia::Optional<loia::Pair<double, double>>> visit_score_positions(engrave::score::Score *score, bool segments,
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

struct RuntimeResourceLease;

struct RuntimeFontInfo {
    int id = 0;
    loia::String family;
    bool bold = false;
    bool italic = false;
    loia::String path;
    // crc32:<8 lowercase hex>:<byte size>; identity only, not a security hash.
    loia::String content_hash;
};

struct RuntimeSoundFontInfo {
    loia::String path;
    // Same non-cryptographic identity format as RuntimeFontInfo.
    loia::String content_hash;
    loia::u64 id = 0;
    loia::u64 content_id = 0; // shared only after exact byte comparison
};

// The engine's font registry/engine and its retained runtime fonts and
// SoundFonts. EngineContext owns the only instance. Construction binds it to the
// calling thread; every later call, including the draw-engine calls, must come
// from that owner thread.
struct RuntimeAssets {
    // cache_root is the parent directory of the runtime cache directory; empty
    // selects the system temporary directory.
    explicit RuntimeAssets(loia::StrView cache_root = {});
    ~RuntimeAssets();

    RuntimeAssets(const RuntimeAssets &) = delete;
    RuntimeAssets &operator=(const RuntimeAssets &) = delete;

    engrave::base::draw::FontRegistry &fonts_database();
    engrave::base::draw::FontEngine &font_engine();
    engrave::base::draw::CairoFontCache &cairo_fonts();

    // Owner-thread final shutdown, after scores and background jobs have been
    // destroyed. Releases cached faces; retained files survive outstanding leases.
    // The destructor shuts down when this was not called.
    loia::Expected<void, loia::String> shutdown();

    // Keeps immutable files alive for an audio session that outlives the core.
    // Acquire and release on the owner thread; the last lease performs deferred
    // cleanup after shutdown. The token contains no engraving pointers.
    loia::Optional<loia::Arc<const RuntimeResourceLease>> retain();

    // Adds a font file and selects it for its exact family/bold/italic key.
    // A family whose only faces are not regular (e.g. a Medium face that FreeType
    // flags bold) also satisfies regular lookups when built-ins have no such family.
    // The score layer owns relayout.
    loia::Expected<RuntimeFontInfo, loia::String> add_font(loia::StrView source_path);

    loia::Expected<loia::Vec<RuntimeFontInfo>, loia::String> add_fonts(loia::Span<const loia::String> files);
    // Returns an immutable snapshot of the currently selected fonts.
    loia::Vec<RuntimeFontInfo> fonts() const;

    // One owner-thread batch at a time. Pending files count against the
    // limits when budgeted, and cannot be selected until the caller finishes validation.
    loia::Expected<RuntimeSoundFontInfo, loia::String> stage_sound_font(loia::StrView source_path, bool managed,
                                                                        bool enforce_limits = true);
    void publish_sound_fonts();
    void discard_sound_fonts();
    // Mark all managed files outside the current selection for retirement.
    void select_sound_fonts(loia::FnRef<bool(loia::u64)> selected);
    void drain_sound_fonts(loia::FnRef<bool(loia::u64, loia::StrView)> evict);

    // Copies and validates a SoundFont. The immutable retained path remains valid
    // until shutdown and the last lease. Owner-thread only.
    loia::Expected<RuntimeSoundFontInfo, loia::String> freeze_sound_font(loia::StrView source_path);

private:
    loia::Expected<RuntimeFontInfo, loia::String> stage_font(loia::StrView source_path);
    struct Impl;
    loia::Box<Impl> impl_;
};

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

    engrave::base::io::NativeFileSystem &file_system();
    RuntimeAssets &assets();
    EngineAudio &audio();

    inline EngineAudio *existing_audio() const { return audio_; }

    engrave::base::draw::FontRegistry &fonts_database();
    // The services every score of this engine is built with. Tests may replace
    // a service before they create scores.
    engrave::score::EngravingServices &engraving();
    engrave::base::mpe::ArticulationProfilesRepository &articulation_profiles();
    engrave::io::musicxml::MusicXmlConfiguration &music_xml();
    const engrave::io::musicxml::MusicXmlConfiguration &music_xml() const;

private:
    // Created by audio(), which lives in engrave_audio_internal with the deleter it
    // installs. A loia::Box<EngineAudio> member would make ~EngineContext (core)
    // reference ~EngineAudio and pull the audio services into every core-only binary.
    EngineAudio *audio_ = nullptr;
    void (*audio_deleter_)(EngineAudio *) = nullptr;
    struct Impl;
    loia::Box<Impl> impl_;
};

engrave::Result<loia::Box<engrave::score::MasterScore>> load_native_score(EngineContext &context, loia::StrView bytes, loia::StrView format,
                                                                          bool transaction_snapshot = false,
                                                                          loia::Vec<loia::String> *consumed = nullptr);

inline engrave::Result<loia::Box<engrave::score::MasterScore>> load_native_score(EngineContext &context, loia::Span<const loia::u8> bytes,
                                                                                 loia::StrView format, bool transaction_snapshot = false) {
    return load_native_score(context, loia::StrView(reinterpret_cast<const char *>(bytes.data()), bytes.size()), format,
                             transaction_snapshot);
}

// Loads the .mscx of an MSCX directory (score_style.mss and META-INF/ beside
// it, the layout of the score templates) with load_native_score's post-load steps.
engrave::Result<loia::Box<engrave::score::MasterScore>>
load_native_score_dir(EngineContext &context, loia::StrView mscx_path,
                      loia::Optional<loia::FnRef<void(engrave::score::MasterScore &)>> before_finish = loia::nullopt);
engrave::Result<loia::Vec<loia::u8>> export_native_score(EngineContext &context, engrave::score::MasterScore &master,
                                                         engrave::Format format, const ScoreWriteOptions &options = {});
// fail_on_loss refuses any degradation warning after planning, before a byte is serialized.
engrave::Result<loia::Vec<loia::u8>> export_native_score_470(engrave::score::Score &selected, engrave::Format format, bool fail_on_loss,
                                                             const ScoreWriteOptions &options, loia::Vec<engrave::ExportWarning> &warnings);

engrave::Result<loia::Vec<loia::u8>> render_score(EngineContext &engine, engrave::score::Score *score, engrave::RenderFormat format,
                                                  const RenderRequest &request = {});

// One page drawn for PNG and not yet deflated. It owns its image surface
// alone, so encode() may run on any one thread while the engine draws on.
struct PngRaster {
    PngRaster() = default;
    PngRaster(PngRaster &&other) noexcept;
    PngRaster &operator=(PngRaster &&other) noexcept;
    ~PngRaster();

    enum struct EncodeStatus { OK, LIMIT_EXCEEDED, STOPPED };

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
    friend engrave::Result<PngRaster> rasterize_png(EngineContext &, engrave::score::Score *, const RenderRequest &);
    _cairo_surface *surface_ = nullptr;
};

// Draws request.page exactly as render_score(..., RenderFormat::PNG, request) does, polling
// request.cancelled the same way, but stops before encoding.
engrave::Result<PngRaster> rasterize_png(EngineContext &engine, engrave::score::Score *score, const RenderRequest &request);
bool render_timing_enabled();

} // namespace engrave::runtime

export namespace engrave {

bool looks_like_xml(loia::StrView data);
// The format the content identifies itself as, in this order: a zip whose
// META-INF/container.xml lists an .mscx (MSCZ) or a MusicXML rootfile (MXL),
// or that holds Content/score.gpif (GP7); a MIDI header; an XML document whose
// root is <museScore> (MSCX) or <score-partwise>/<score-timewise> (MusicXML);
// the Guitar Pro and Power Tab magics.
loia::Optional<Format> sniff_format(loia::StrView data);
loia::Optional<Format> format_from_extension(loia::StrView name);

} // namespace engrave
