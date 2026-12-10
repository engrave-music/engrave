// SPDX-License-Identifier: GPL-3.0-only
export module engrave.internal;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave;
import engrave.fs;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rendering;
import engrave.engraving.editing;
import engrave.engraving.rw;
import engrave.engraving.playback;
import engrave.iex.musicxml;
import engrave.audio.internal;

extern "C" {
struct _cairo_surface;
void *engrave_internal_document_state(const void *doc) noexcept;
void engrave_internal_box_document(void *out_doc_box, void *in_state_box);
void *engrave_internal_engine_impl_state(const void *engine_impl) noexcept;
}

// --- engrave/src/score/export_options.h ---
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

} // namespace music

// --- engrave/src/score/json.h ---
// SPDX-License-Identifier: GPL-3.0-only
// The engine's JSON DOM and text serialization.

export namespace music {
// Inline sub-namespace isolates engine-internal JSON helpers from host
// music::host_json helpers at the ABI/ODR level (both alias loia::Json).
inline namespace engine_json {

using Json = loia::Json;
using JsonRef = loia::JsonRef;
using JsonArray = loia::JsonArray;
using JsonObject = loia::JsonObject;

[[nodiscard]] inline Json make_array() noexcept { return Json::array(); }

// Insertion-ordered object (semantic dump and harness evidence).
[[nodiscard]] inline Json make_object() noexcept { return Json::object(); }

// Lexicographically sorted object (metadata and positions).
[[nodiscard]] inline Json make_sorted_object() noexcept { return Json::sorted_object(); }

[[nodiscard]] inline Json json_obj() noexcept { return Json::object(); }

[[nodiscard]] inline Json json_obj(loia::Span<const loia::Pair<loia::StrView, Json>> entries) {
    if (entries.empty()) return Json::object();
    loia::JsonObject obj = loia::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.insert_or_assign(key, value);
    }
    return Json(loia::move(obj));
}

template <loia::usize N>
[[nodiscard]] inline Json json_obj(const loia::Pair<loia::StrView, Json> (&entries)[N]) {
    return json_obj(loia::Span<const loia::Pair<loia::StrView, Json>>(entries, N));
}

[[nodiscard]] inline Json sorted_json_obj() noexcept { return Json::sorted_object(); }

[[nodiscard]] inline Json sorted_json_obj(loia::Span<const loia::Pair<loia::StrView, Json>> entries) {
    if (entries.empty()) return Json::sorted_object();
    loia::JsonObject obj = loia::JsonObject::unsorted();
    obj.reserve(entries.size());
    for (const auto &[key, value] : entries) {
        obj.push_back(loia::String(key), value);
    }
    obj.sort_keys();
    return Json(loia::move(obj));
}

template <loia::usize N>
[[nodiscard]] inline Json sorted_json_obj(const loia::Pair<loia::StrView, Json> (&entries)[N]) {
    return sorted_json_obj(loia::Span<const loia::Pair<loia::StrView, Json>>(entries, N));
}

template <class... V>
[[nodiscard]] inline Json json_array_of(V &&...values) {
    if constexpr (sizeof...(V) == 0) {
        return Json::array();
    } else {
        loia::JsonArray arr;
        arr.reserve(sizeof...(V));
        (arr.push_back(Json(loia::forward<V>(values))), ...);
        return Json(loia::move(arr));
    }
}

template <class V>
inline bool array_push(Json &array, V &&value) {
    if (loia::JsonArray *arr = array.try_array()) {
        arr->push_back(Json(loia::forward<V>(value)));
        return true;
    }
    return false;
}

inline void erase_key(Json &object, loia::StrView key) {
    if (loia::JsonObject *obj = object.try_object()) obj->erase(key);
}

template <class T>
[[nodiscard]] inline T json_value(JsonRef object, loia::StrView key, T fallback) {
    const Json *found = object.find(key);
    if (!found) return fallback;
    if constexpr (loia::SameAs<T, Json>) {
        return *found;
    } else if constexpr (loia::SameAs<T, bool>) {
        return found->try_bool().value_or(fallback);
    } else if constexpr (loia::SameAs<T, loia::StrView>) {
        return found->try_str().value_or(fallback);
    } else if constexpr (loia::SameAs<T, loia::String>) {
        if (const auto *v = found->try_string()) return *v;
        return fallback;
    } else if constexpr (loia::FloatingPoint<T>) {
        if (const auto v = found->try_f64()) return static_cast<T>(*v);
        return fallback;
    } else if constexpr (loia::Integral<T>) {
        return found->try_int<T>().value_or(fallback);
    } else {
        static_assert(!loia::SameAs<T, T>, "unsupported json_value<T> target type");
    }
}

template <class T>
[[nodiscard]] inline T json_value(const Json &object, loia::StrView key, T fallback) {
    return json_value<T>(object.ref(), key, loia::move(fallback));
}

// Object merge in source order: existing keys keep their position, new keys are appended.
inline void merge_object(loia::JsonObject &target, const loia::JsonObject &source) {
    for (const auto &[key, value] : source) {
        target.set(key.view(), value);
    }
}

inline void merge_object(Json &target, const Json &source) {
    auto *dst = target.try_object();
    const auto *src = source.try_object();
    if (!dst || !src) return;
    merge_object(*dst, *src);
}

[[nodiscard]] inline loia::Expected<Json, loia::JsonError> parse_json_expected(loia::StrView text, bool sorted_objects = false) {
    return loia::parse_json(text, {.sort_keys = sorted_objects});
}

[[nodiscard]] inline loia::Optional<Json> parse_json(loia::StrView text) {
    auto parsed = loia::parse_json(text);
    if (!parsed) return loia::nullopt;
    return loia::Optional<Json>(loia::move(*parsed));
}

[[nodiscard]] inline loia::Optional<Json> parse_sorted_json(loia::StrView text) {
    auto parsed = loia::parse_json(text, {.sort_keys = true});
    if (!parsed) return loia::nullopt;
    return loia::Optional<Json>(loia::move(*parsed));
}

// Deep equality; insertion-ordered objects compare members in position, while
// two sorted objects have already ordered their keys so pairwise equality matches.
[[nodiscard]] inline bool json_equal(const Json &left, const Json &right) noexcept { return loia::json_equal(left, right, true); }

[[nodiscard]] inline loia::String dump_json(const Json &value, int indent = -1) { return loia::dump_json(value, {.indent = indent}); }

[[nodiscard]] inline loia::String dump_sorted_json(const Json &value, int indent = -1) {
    return loia::dump_json(value, {.indent = indent, .sort_keys = true});
}

} // namespace engine_json
} // namespace music

// --- engrave/src/score/score_excerpts.h ---
// SPDX-License-Identifier: GPL-3.0-only
//
// Native excerpt helpers for the host, adapted from
// partitioncloud/webmscore (tag webmscore-4.7.5-1, commit
// 8ec6401a60deac5582403e6914595d12c384d9ae):
//   - web/main.cpp, _generateExcerpts()
//   - src/engraving/dom/excerpt.cpp, Excerpt::createExcerptsFromParts()
//     and Excerpt::createExcerpt()
//   - src/engraving/dom/excerpt.cpp, MasterScore::initExcerpt()
//   - src/engraving/dom/masterscore.cpp, addExcerpt() and removeExcerpt()
//   - web/score.cpp, MainScore::maybeUseExcerpt()
// The pinned engine revision is the vendor/musescore submodule (docs/dev/fork.md).
//
// These are private core helpers, not a public API. They take raw pointers to
// document-owned objects and must be called on the MasterScore's owner thread.
// A returned Score* is non-owning and is valid only while the MasterScore that
// owns it is alive.

export namespace music {
struct ExcerptInfo {
    int id = 0;
    loia::String title;
    loia::Vec<loia::String> part_ids;
    loia::usize pages = 0;
};

// Adds one excerpt per visible part when the score has no excerpts yet.
// Returns true only when excerpts were added. Existing excerpts, including
// excerpts loaded from a file, are left untouched, so repeated calls are
// idempotent. Returns INVALID_ARGUMENT when score is null.
engrave::Result<bool> generate_score_excerpts(mu::engraving::MasterScore *score);

// Lists excerpts in MasterScore::excerpts() order. "pages" is the excerpt
// score's current layout page count (0 when that score has no layout). This
// never generates excerpts. Returns INVALID_ARGUMENT when score is null.
engrave::Result<loia::Vec<ExcerptInfo>> list_score_excerpts(mu::engraving::MasterScore *score);

// Returns the full score for excerpt_id == -1, otherwise the excerpt score at
// that index. Selection only validates ownership; geometry consumers prepare layout.
// Returns INVALID_ARGUMENT when score is null or excerpt_id < -1, NOT_FOUND for
// an out-of-range id, and ENGINE_FAILURE when the excerpt has no usable,
// document-owned score.
engrave::Result<mu::engraving::Score *> select_score(mu::engraving::MasterScore *score, int excerpt_id = -1);
} // namespace music

// --- engrave/src/score/score_metadata.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

// native adaptation of the Score* overload in
// webmscore-4.7.5-1 src/converter/internal/compat/notationmeta.cpp
// (mu::converter::NotationMeta). The JSON field schema and the
// title/composer fallbacks use source font size, alignment and header order.

export namespace music {
// One audio/instrument track descriptor supplied by the caller. IDs must name
// an existing InstrumentTrackId in the score; this layer never derives names
// or resource metadata from the score's Parts.
struct MetadataTrack {
    loia::String part_id;
    loia::String instrument_id;
    loia::String type;
    loia::String name;
    loia::Optional<loia::String> sound_id;
    loia::Optional<loia::String> category;
    loia::Optional<loia::String> vendor;
};

// Audio stem descriptor and mix state for metadata track export.
// Fields match upstream TrackAudioOutputParams; volumeDb is the upstream
// volume_db_t value in decibels [-120..24].
struct ScoreMetadataTrack {
    loia::i64 track_id = 0;
    loia::String part_id;
    loia::String instrument_id;
    // Part name and instrument/track name; a chord-symbol pseudo track has
    // chord_symbols == true and its mixer title as name.
    loia::String part_name;
    loia::String name;
    bool chord_symbols = false;
    double volume_db = 0.0;
    double balance = 0.0;
    bool solo = false;
    bool muted = false;
    bool force_mute = false;
};

// Emits score metadata with "tracks" populated from the score's actual tracks
// (via score_audio_track_info) in deterministic score order. The base overload
// has no audiosettings.json context, so it reports neutral output values and
// marks chord-symbol pseudo tracks muted. Returns an empty object when score
// is null.
Json score_metadata(mu::engraving::Score *score);

// Emits score metadata with "tracks" populated from explicit track descriptors and
// mix parameters. Returns an empty object when score is null.
Json score_metadata(mu::engraving::Score *score, loia::Span<const ScoreMetadataTrack> tracks);

// Same JSON as score_metadata(score), with "tracks" built from the supplied
// descriptors. Every descriptor must reference an existing part in score and
// an instrument ID owned by that part; duplicate (part, instrument) pairs are
// rejected. Tracks are emitted sorted by numeric part ID and then instrument
// ID, using mu::engraving::InstrumentTrackId ordering.
//
// soundId and category are omitted when absent and also when they equal name,
// matching upstream. vendor is emitted only when supplied and type is not
// "fluid_soundfont"; the Fluid type omits it even if one was supplied, as
// upstream does. Values are copied from the descriptors, never synthesized.
//
// Returns INVALID_ARGUMENT for a malformed/unknown part ID, an unknown
// instrument ID, a duplicate pair, or non-empty tracks with a null score.
// Excerpts are handled as documented for the base overload.
engrave::Result<Json> score_metadata(mu::engraving::Score *score, loia::Span<const MetadataTrack> tracks);

// Upstream webmscore titleFilenameSafe(), converted to UTF-8 loia::String:
//   title.replace(/[\s<>:{}"/\\|?*~.\0\cA-\cZ]+/g, '_')
// Runs of matching characters become one '_'. JS whitespace covers ASCII
// whitespace plus U+00A0, U+1680, U+2000..U+200A, U+2028, U+2029, U+202F,
// U+205F, U+3000 and U+FEFF. Matching is by Unicode code point, not UTF-8
// byte. Returns an empty string when score is null.
loia::String score_title_filename_safe(const mu::engraving::Score *score);

// Upstream NotationMeta::title(), converted to loia::String. Returns an empty
// string when score is null.
loia::String score_title(const mu::engraving::Score *score);
} // namespace music

// --- engrave/src/score/score_positions.h ---
// SPDX-License-Identifier: GPL-3.0-only
// Adapted from partitioncloud/webmscore web/importexport/positionjsonwriter.cpp.
// The pinned engine revision is the vendor/musescore submodule (docs/dev/fork.md).

export namespace music {
// Layout coordinates use the upstream 1200-DPI units; event times are milliseconds.
// Requires a laid-out score and execution on its owner thread. IDs are local to this result.
engrave::Result<Json> score_positions(mu::engraving::Score *score, bool segments);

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
} // namespace music

// --- engrave/src/score/score_semantic.h ---
// SPDX-License-Identifier: GPL-3.0-only
// Format-independent semantic dump of a score (musical content).

export namespace music {

// Walks the in-memory DOM, not a serialized file, so the dump stays comparable
// across MSCX format versions (4.70 inline spanners vs 5.00 SpannerMap). It
// records musical content only: no layout, positions, styles or EIDs. Staff
// and track numbers are zero-based and score-global. Elements flagged
// generated (layout-created header clefs, courtesy signatures) are skipped.
// Requires the owner thread; the score is not modified, except that
// repeatList() is rebuilt with repeats expanded.
Json semantic_dump(mu::engraving::MasterScore *score);

} // namespace music

// --- engrave/src/runtime/version.h ---
export namespace music {
// Implemented alongside the application metadata; no generated headers leak out.
const char *engine_version();
} // namespace music

// --- engrave/src/runtime/worker_threads.h ---
export namespace music {
inline constexpr loia::usize k_max_worker_threads = 64;

// Threads for one render's parallel work (audio synthesis and encoding, PNG
// deflate), from EngineOptions::audio_threads: 0 picks one thread per spare
// core, at most 8. ENGRAVE_AUDIO_THREADS, when a positive integer, overrides
// the configured value.
inline loia::usize render_worker_threads(int configured) {
    if (const auto text = loia::env::get("ENGRAVE_AUDIO_THREADS")) {
        const auto value = loia::from_chars<loia::i64>(loia::StrView(*text));
        if (value && *value > 0) configured = static_cast<int>(loia::min<loia::i64>(*value, static_cast<loia::i64>(k_max_worker_threads)));
    }
    if (configured > 0) return loia::min<loia::usize>(static_cast<loia::usize>(configured), k_max_worker_threads);
    const loia::u32 cores = loia::Thread::hardware_concurrency();
    return loia::clamp<loia::usize>(cores > 1 ? cores - 1 : 1, 1, 8);
}
} // namespace music

// --- engrave/src/runtime/engine_context.h ---
export namespace music {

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
    music::RuntimeFontsDatabase &fonts_database() const;
    // The services every score of this engine is built with. Tests may replace
    // a service before they create scores.
    mu::engraving::EngravingServices &engraving() const;
    const muse::mpe::ArticulationProfilesRepository &articulation_profiles() const;
    const mu::iex::musicxml::MusicXmlConfiguration &music_xml() const;

private:
    mutable EngineAudio *audio_ = nullptr;
    mutable void (*audio_deleter_)(EngineAudio *) = nullptr;
    struct Impl;
    mutable loia::Box<Impl> impl_;
};
} // namespace music

// --- engrave/src/runtime/score_io.h ---
export namespace music {
struct EngineContext;

using ScoreProject = loia::Arc<mu::engraving::EngravingProject>;
engrave::Result<ScoreProject> load_native_score(const EngineContext &context, loia::StrView bytes, loia::StrView format,
                                                bool transaction_snapshot = false);
// Loads the .mscx of an MSCX directory (score_style.mss and META-INF/ beside
// it, the layout of the score templates) with load_native_score's post-load steps.
engrave::Result<ScoreProject> load_native_score_dir(const EngineContext &context, loia::StrView mscx_path);
engrave::Result<loia::String> export_native_score(const EngineContext &context, const ScoreProject &project, loia::StrView format,
                                                  int page);
engrave::Result<loia::String> export_native_score(const EngineContext &context, const ScoreProject &project, loia::StrView format,
                                                  const ExportOptions &options);
engrave::Result<engrave::ExportOutput> export_native_score_470(mu::engraving::Score &selected, loia::StrView format);
} // namespace music

// --- engrave/src/render/score_render.h ---
export namespace music {
struct EngineContext;

engrave::Result<loia::String> render_score(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format, int page);
engrave::Result<loia::String> render_score(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format,
                                           const ExportOptions &options);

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
        loia::String bytes;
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

// Draws options.page exactly as render_score(..., "png", options) does, polling
// options.cancelled the same way, but stops before encoding.
engrave::Result<PngRaster> rasterize_png(const EngineContext &engine, mu::engraving::Score *score, const ExportOptions &options);

bool render_timing_enabled();
} // namespace music

// --- engrave/src/io/score_imports.h ---
export namespace music {

// Imports Guitar Pro 3/4/5/6/7 (.gp3/.gp4/.gp5/.gpx/.gp) and Power Tab (.ptb)
// bytes into an already-created master score. The caller owns layout setup.
engrave::Result<void> import_guitarpro_score(mu::engraving::MasterScore *score, loia::StrView bytes);

} // namespace music

// --- engrave/src/api/handles.h ---
// Element handles: what an id is worth, who gets one, and how a client finds the
// element it names. The public types are in <engrave/handle.h>; this is the
// library's own use of them (open, create, restore, commit, the edit batch).
//
// Two facts drive the design:
//   - an id is assigned by the writer, so only what the writer stores survives a
//     save, a reopen or a snapshot restore;
//   - the register lives on the master score, so it is the only place an id can be
//     looked up, and an entry that is not reachable from the document is stale.

export namespace engrave {

// What an element's id is worth after the score is saved and reopened.
enum struct IdClass {
    PERSISTED, // written into the score and restored on open; the walk hands it out
    LAYOUT,    // created by layout; it has no id in the file and none is handed out
    ADDRESS,   // no id at all; reached through an Address
    SESSION,   // the file may carry an id, but layout or a read rebuilds the object,
               // so the walk never hands one out
};

IdClass id_class(const mu::engraving::EngravingObject &object);
// Whether the walk gives this object an id: a persisted type that the writer
// stores, and that layout does not rebuild.
bool takes_id(const mu::engraving::EngravingObject &object);

mu::engraving::EID to_engine(const ElementId &id);
ElementId from_engine(const mu::engraving::EID &id);

// Gives every live object an id where one is due and missing, and drops the id of every
// object that is no longer part of the document. It preserves the revision, so it
// runs after open, create, restore and commit alike.
void assign_missing_ids(mu::engraving::MasterScore &score);

// Where an element sits: the score it belongs to, its tick and its track. An
// operation that recreates an element leaves all three as they were, which is what
// separates a replacement from a removal.
using Placement = mu::engraving::IdPlacement;

struct LiveId {
    ElementId id;
    mu::engraving::EngravingObject *object = nullptr;
    Placement placement;
};

// The objects of the document that carry an id of their own, sorted by id.
loia::Vec<LiveId> live_ids(mu::engraving::MasterScore &score);
// Every object of the document, in one stable order: per score (master first, then
// the excerpts) the score, its parts, its staves, then the elements. Layout objects
// and segments are included; each object appears once.
loia::Vec<mu::engraving::EngravingObject *> document_objects(mu::engraving::MasterScore &score);

// The score a selection names: the master, or one of its excerpts. NotFound when no
// excerpt has the id, InvalidArgument when the id names something else.
Result<mu::engraving::Score *> select_score(mu::engraving::MasterScore &master, const ScoreSel &selection);
// The selection that names a score of the document: unset for the master, the score's
// id for an excerpt.
ScoreSel selection_of(const mu::engraving::Score &score);

// The ids an edit created, dropped, and dropped in place of a new one.
struct IdDiff {
    loia::Vec<ElementId> created;
    loia::Vec<ElementId> removed;  // gone, with nothing new where it was
    loia::Vec<ElementId> replaced; // gone, and a new id sits at the same place
};

IdDiff batch_id_diff(mu::engraving::MasterScore &score);
IdDiff diff_ids(loia::Span<const LiveId> before, loia::Span<const LiveId> after);

// The object an id or an address names, and whether it may be edited. Pages,
// systems and spanner segments may not: layout rebuilds them.
struct Resolved {
    mu::engraving::EngravingObject *object = nullptr;
    bool writable = true;
};

struct ResolvedSpannerSegment {
    mu::engraving::Spanner *spanner = nullptr;
    loia::u32 index = 0;
    mu::engraving::ElementType segment_type = mu::engraving::ElementType::INVALID;
};

// NotFound when no element has the id, StaleHandle when one has it but is no
// longer part of the document. A segment address resolves to the segment; staff
// and voice select the element inside it. ID lookup checks the document's handle
// table; it does not enumerate or repair source objects.
Result<Resolved> resolve(mu::engraving::MasterScore &score, const ElementId &id);
Result<Resolved> resolve(mu::engraving::MasterScore &score, const Address &address);
Result<ResolvedSpannerSegment> resolve_spanner_segment(mu::engraving::MasterScore &score, const SpannerSegmentAddress &address);

loia::Optional<mu::engraving::Fraction> to_reduced_engine_fraction(Fraction value);
Result<void> validate_segment_address(const SegmentAddress &address);
Result<mu::engraving::Measure *> segment_measure(mu::engraving::MasterScore &master, const SegmentAddress &address);
mu::engraving::Segment *find_segment(mu::engraving::Measure &measure, const SegmentAddress &address, bool *ambiguous = nullptr);
Error missing_segment(const SegmentAddress &address);

// Whether an object still hangs off one of the document's scores. Weaker than
// resolve(): an element on a hidden staff is in the score but outside the walk that
// assign_missing_ids uses. Detached objects stay alive until batch cleanup.
bool in_score(mu::engraving::MasterScore &score, const mu::engraving::EngravingObject *object);

// The id or the address that names this object, when it has one.
loia::Optional<Address> address_of(const mu::engraving::EngravingObject &object);

// The warnings the reader's id repairs deserve: a malformed id was ignored, or a
// duplicate was given a fresh one. Empty when the input had neither.
loia::Vec<Diagnostic> id_repairs(mu::engraving::MasterScore &score);

} // namespace engrave

// --- engrave/src/api/mnx.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave {
// Imports an MNX document. Malformed input (invalid JSON, a schema violation or a semantic
// error) is returned as an unexpected error message.
loia::Expected<music::ScoreProject, loia::String> open_mnx(music::EngineContext &context, loia::StrView bytes);
} // namespace engrave

// --- engrave/src/api/pid_support.h ---
export namespace engrave::api {

// The catalogue's name of a property: its xml name, or its Pid name when the xml
// name is empty or already claimed by another Pid (see tools/gen_pid_support.py).
loia::StrView name_of(mu::engraving::Pid pid);

// The inverse; Pid::END for a name the catalogue does not know.
mu::engraving::Pid pid_of(loia::StrView name);

// Whether the catalogue lists this element type.
bool has_type(loia::StrView type);

// The properties of an element type, in the catalogue's order (sorted by name).
// Empty for a type the catalogue does not list.
loia::Vec<mu::engraving::Pid> pids_of(loia::StrView type);

// Whether an edit may set the property on an element of the type (its MSCX type
// name); nothing when the catalogue does not list it for the type.
loia::Optional<bool> settable(loia::StrView type, mu::engraving::Pid pid);

loia::Vec<TypeInfo> describe_all();
Result<TypeInfo> describe_type(loia::StrView type);
loia::Vec<StyleInfo> describe_styles();

} // namespace engrave::api

// --- engrave/src/api/sniff.h ---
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

// --- engrave/src/api/value_codec.h ---
// The internal value codec of the API: the one place that knows how a property
// value type maps to engrave::Value.
export namespace engrave::api {

using mu::engraving::PType;
using mu::engraving::PropertyValue;

ValueKind kind_of(PType type) noexcept;
Unit unit_of(PType type) noexcept;

// The MSCX tokens of an enum type, in TConv's order.  Empty for the types that
// are not enum, for SYMID (its token set is open: any SMuFL name) and for the
// composite ALIGN and ORNAMENT_INTERVAL tokens.
loia::Span<const loia::StrView> enum_tokens(PType type) noexcept;

// Mirrors TRead::readPropertyValue and XmlWriter::tagProperty: the switch is over
// the property value type, not over the type the value happens to be stored as.
Value to_value(PType type, const PropertyValue &value);

// The inverse.  InvalidArgument when value does not fit the type; a bad enum
// token is InvalidArgument too, never a silent default.
Result<PropertyValue> from_value(PType type, const Value &value);

} // namespace engrave::api

// --- engrave/src/api/batch.h ---
export namespace engrave::api {

enum struct Selector { NONE, MEASURE, STAFF, POSITION };

// Only EIDs can supply a preflight object. The other references depend on
// what preceding operations leave in the score.
struct Target {
    loia::Variant<ElementId, OpRef, SegmentAddress, MeasureIndex, StaffIndex, RelativePosition> ref;
    loia::StrView field;
    mu::engraving::EngravingObject *object = nullptr;
    loia::usize epoch = 0;
    mu::engraving::SourceHandle handle;

    inline bool is_position() const {
        return loia::holds_alternative<SegmentAddress>(ref) || loia::holds_alternative<RelativePosition>(ref);
    }
};

struct Position {
    SegmentAddress address;
    mu::engraving::Measure *measure;
};

struct SegmentTrack {
    mu::engraving::Segment *segment;
    mu::engraving::track_idx_t track;
};

struct BatchGuard;

bool can_defer_note_entry(const mu::engraving::MasterScore &master, const Batch &batch);

struct EditContext {
    inline explicit EditContext(mu::engraving::MasterScore &master) : master_(master) {}

    inline mu::engraving::MasterScore &master() const { return master_; }

    // The operation being prepared or run.
    inline loia::usize op() const { return op_; }

    Result<Target> target(const Ref &ref, loia::StrView field, Selector selector = Selector::NONE) const;
    Result<Target> position_target(const EditAddress &at, bool chord_rest_only) const;
    Result<Target> position_target(const EntryAddress &at) const;
    Result<Position> position(const Target &target) const;
    Result<mu::engraving::Segment *> segment(const Position &position, const Target &target, bool allow_missing = false) const;
    Result<SegmentTrack> segment_track(const Target &target) const;
    Result<mu::engraving::ChordRest *> chord_rest_at(const Target &target) const;
    // While running: the live element. A target is resolved again when an earlier
    // operation changed more than properties, since it may have removed it.
    Result<mu::engraving::EngravingObject *> object(const Target &target) const;
    Result<ScoreSel> style_selection(const loia::Optional<ScoreSel> &selection) const;
    Result<mu::engraving::Score *> score(const ScoreSel &selection) const;

    // Records an element the running operation created, for OpRef and OpResult.
    void created(mu::engraving::EngravingObject *object);
    // Records a note whose pitch the running operation changed; its ties are
    // checked when the batch commits.
    void repitched(mu::engraving::EngravingObject &note);
    // Explicit semantic dependency barrier. Invalidates cached targets.
    void prepare_semantics();

private:
    friend struct BatchGuard;

    Result<mu::engraving::Measure *> measure_at(MeasureIndex index) const;
    Result<void> check_scope(const mu::engraving::EngravingObject &object) const;

    mu::engraving::MasterScore &master_;
    loia::Optional<ScoreSel> scope_;
    mu::engraving::Score *scoped_score_ = nullptr;
    loia::usize op_ = 0;
    loia::usize epoch_ = 0; // advanced by every operation that changed more than properties
    loia::Vec<loia::Vec<mu::engraving::SourceHandle>> created_;
    loia::Vec<mu::engraving::SourceHandle> repitched_;
};

// Applies an operation after all independent inputs have been prepared.
struct Step {
    template <class F>
        requires(!loia::SameAs<loia::remove_cvref_t<F>, Step> && loia::Invocable<F &, EditContext &>)
    Step(F &&fn) : apply_(loia::forward<F>(fn)) {}

    inline Result<void> operator()(EditContext &context) { return apply_(context); }

private:
    loia::UniqueFn<Result<void>(EditContext &)> apply_;
};

Result<Step> prepare(EditContext &context, const SetProperty &op);
Result<Step> prepare(EditContext &context, const ResetProperty &op);
Result<Step> prepare(EditContext &context, const SetStyle &op);
Result<Step> prepare(EditContext &context, const EnterNotes &op);
Result<Step> prepare(EditContext &context, const AddGraceChord &op);
Result<Step> prepare(EditContext &context, const EnterDrums &op);
Result<Step> prepare(EditContext &context, const SetPitch &op);
Result<Step> prepare(EditContext &context, const SetDuration &op);
Result<Step> prepare(EditContext &context, const Remove &op);
Result<Step> prepare(EditContext &context, const InsertMeasures &op);
Result<Step> prepare(EditContext &context, const RemoveMeasures &op);
Result<Step> prepare(EditContext &context, const SetTimeSig &op);
Result<Step> prepare(EditContext &context, const SetKeySig &op);
Result<Step> prepare(EditContext &context, const InsertClef &op);
Result<Step> prepare(EditContext &context, const SetLayoutBreak &op);
Result<Step> prepare(EditContext &context, const AddPart &op);
Result<Step> prepare(EditContext &context, const RemovePart &op);
Result<Step> prepare(EditContext &context, const AddStaff &op);
Result<Step> prepare(EditContext &context, const RemoveStaff &op);
Result<Step> prepare(EditContext &context, const GenerateExcerpts &op);
Result<Step> prepare(EditContext &context, const AddSpanner &op);
Result<Step> prepare(EditContext &context, const AddSpannerToBarEnd &op);
Result<Step> prepare(EditContext &context, const AddVolta &op);
Result<Step> prepare(EditContext &context, const SetRepeatBarlines &op);
Result<Step> prepare(EditContext &context, const AddTie &op);
Result<Step> prepare(EditContext &context, const AddTuplet &op);
Result<Step> prepare(EditContext &context, const AddText &op);
Result<Step> prepare(EditContext &context, const Add &op);

// Owns references to the current score throughout a single edit transaction.
struct BatchGuard {
    explicit BatchGuard(Document &document);

    Result<EditResult> run(loia::Vec<Step> steps);

private:
    friend struct ::engrave::Document;

    Result<void> admit(loia::Optional<loia::u64> expected_revision) const;
    Result<loia::Vec<Step>> prepare_batch(const Batch &batch);
    Result<EditResult> execute(loia::Vec<Step> steps, EditMode mode);

    Document &document_;
    EditContext context_;
    bool defer_note_entry_ = false;
};

} // namespace engrave::api

// --- engrave/src/api/state.h (modularized) ---
export namespace engrave {

// Contract checks stay on in release builds: they guard process-global engine
// state that a violation would corrupt.
void check(bool condition, loia::StrView message) noexcept;

inline loia::Unexpected<Error> fail(ErrorCode code, loia::String message, loia::Optional<loia::usize> op_index = loia::nullopt) {
    Error error{code, loia::move(message), op_index};
    error.poisoned = code == ErrorCode::POISONED;
    return loia::Unexpected(loia::move(error));
}

struct EngineState {
    loia::ThreadId owner = loia::this_thread::id();
    loia::String resources;
    // Where a render_audio writes its temporary file. Set by Engine::create.
    loia::String cache_dir;
    loia::Vec<loia::String> soundfonts;
    loia::i32 audio_sample_rate = 44100;
    loia::i32 audio_threads = 0;
    loia::u64 font_generation = 0;
    unsigned audio_render_index = 0;
    // Set by prepare_audio and cleared, possibly on another thread, by the
    // PreparedAudio once its render graph is gone. A PreparedAudio borrows
    // this state without owning it, so the final release must find it clear.
    loia::Atomic<bool> audio_job_active{false};
    loia::Optional<loia::Box<music::EngineContext>> context;

    static void release(loia::Arc<EngineState> state) noexcept;

    inline void check_thread() const noexcept {
        check(loia::this_thread::id() == owner, "engrave called from a thread other than the Engine's");
    }
};

loia::Mutex<loia::Weak<EngineState>> &active_engine_mutex() noexcept;

struct DocumentState {
    struct SnapshotMeta {
        struct Versions {
            loia::String version;
            int revision = 0;
            int msc_version = 0;
        };

        loia::Vec<Versions> versions;
        mu::engraving::RuntimeTempoState runtime_tempo;
        loia::u64 source_revision = 0;
        loia::u64 saved_revision = 0;
        loia::u64 revision = 0;
    };

    struct Snapshot {
        using Versions = SnapshotMeta::Versions;

        loia::String bytes;
        SnapshotMeta meta;
        loia::usize byte_count = 0;
    };

    struct Checkpoint {
        loia::String name;
        Snapshot snapshot;
        loia::usize byte_count = 0;
    };

    Result<Snapshot> capture_snapshot(loia::Optional<loia::FnRef<bool()>> cancelled = loia::nullopt,
                                      loia::usize byte_limit = 128 * 1024 * 1024,
                                      loia::Optional<loia::usize> checkpoint_name_size = {}) const;
    Result<void> restore_snapshot(const Snapshot &snapshot, bool advance_revision);
    void rollback_score_checkpoint(mu::engraving::ScoreCheckpoint checkpoint, loia::u64 saved_revision);
    Result<void> apply_restored_project(music::ScoreProject restored, const SnapshotMeta &meta, bool advance_revision);

    explicit DocumentState(loia::Arc<EngineState> eng, music::ScoreProject proj) noexcept;

    loia::Vec<Checkpoint> checkpoints;
    loia::usize checkpoint_byte_limit = 64 * 1024 * 1024;
    ~DocumentState();
    loia::Arc<EngineState> engine;
    // Declared before project: payloads remain available throughout DOM teardown.
    using LayoutOutputs = loia::Vec<loia::Box<mu::engraving::rendering::score::LayoutDataStore>>;
    LayoutOutputs layout_outputs;
    music::ScoreProject project;
    // The source MSCZ's audiosettings.json, read before the DOM exists; a
    // document from any other format, or from a template, has neutral values.
    music::ScoreAudioMixDefaults audio_defaults;
    loia::u64 revision = 1;
    loia::Vec<Diagnostic> diagnostics;
    // Source mutation failed after writing; reads remain available.
    bool poisoned = false;
    void bind_layout_boundary(mu::engraving::MasterScore &master, LayoutOutputs &outputs);

    inline mu::engraving::rendering::score::LayoutDataStore &adopt_layout_output(mu::engraving::Score &score) {
        return adopt_layout_output(score, layout_outputs);
    }

    static mu::engraving::rendering::score::LayoutDataStore &adopt_layout_output(mu::engraving::Score &score, LayoutOutputs &outputs);
    void ensure_layout(mu::engraving::Score &score);
    void discard_layout_output(mu::engraving::Score &score);

    static loia::Box<Document> make(const loia::Arc<EngineState> &engine, music::ScoreProject project,
                                    music::ScoreAudioMixDefaults audio_defaults, loia::Vec<Diagnostic> diagnostics);
};

// Internal access for engine integration and tests.
namespace api {
loia::UniqueFn<void() const> &on_png_encoders_joined_for_test();
} // namespace api

struct DocAccess {
    static inline DocumentState &impl(Document &document) noexcept {
        return *static_cast<DocumentState *>(engrave_internal_document_state(&document));
    }

    static inline const DocumentState &impl(const Document &document) noexcept {
        return *static_cast<const DocumentState *>(engrave_internal_document_state(&document));
    }

    static inline EngineState &engine_state_from_impl(const void *engine_impl) noexcept {
        return *static_cast<EngineState *>(engrave_internal_engine_impl_state(engine_impl));
    }

    static inline mu::engraving::MasterScore *master_score(Document &document) noexcept { return impl(document).project->master_score(); }

    static inline music::ScoreProject &project(Document &document) noexcept { return impl(document).project; }

    static inline music::EngineContext &context(Document &document) noexcept { return **impl(document).engine->context; }
};

// The index of the excerpt the selection names, or -1 for the master score, as
// the audio driver names it. NotFound, StaleHandle and InvalidArgument as
// select_score reports them.
Result<int> excerpt_id_of(mu::engraving::MasterScore &master, const ScoreSel &selection);

} // namespace engrave
