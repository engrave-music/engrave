#pragma once

#include <base/box.h>
#include <base/optional.h>
#include <base/span.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/vec.h>

#include <engrave/describe.h>
#include <engrave/document.h>
#include <engrave/error.h>
#include <engrave/output.h>

namespace engrave {

struct EngineOptions {
    // Runtime assets: engraving/, fonts/, mpe/ and templates/ (UTF-8 path).
    base::String resources;
    // Parent of the engine's cache directory; empty means the system
    // temporary directory (UTF-8 path).
    base::String cache_dir;
    // Extra text fonts, added in order (UTF-8 paths).
    base::Vec<base::String> fonts;
    // SoundFonts the audio renderer may use, in order; the first is the default
    // one every track plays unless its AudioOptions name another. The audio
    // engine itself starts on the first render_audio, because it is
    // process-global and costs a synthesizer per font (UTF-8 paths).
    base::Vec<base::String> soundfonts;
    // The audio sample rate, in Hz. Fixed for the Engine: its audio context is
    // created with it, so AudioOptions::sample_rate must agree.
    base::i32 audio_sample_rate = 44100;
    // Sequential element ids instead of random ones, so that two opens of the same
    // file agree.  Only for tests that never round-trip a score: the sequence
    // collides with the ids a read-back score already has, and the reader then
    // renumbers them.  It also changes what the writer stores, so leave it off
    // otherwise.
    bool deterministic_ids = false;
    // Threads that synthesize a render's active tracks concurrently; the mix is
    // bit-identical for every value. 0 picks hardware_concurrency - 1, clamped
    // to 1..8; 1 synthesizes on the calling thread; larger values are used as
    // given, capped at 64. Negative values are INVALID_ARGUMENT. A positive
    // integer in the ENGRAVE_AUDIO_THREADS environment variable overrides it.
    // Above 1, an audio render also encodes on its own thread and a multi-page
    // PNG render deflates pages on up to this many threads, again with
    // identical bytes. Synchronous callbacks run on the Engine's thread
    // (PreparedAudio::run invokes its cancellation callback on the thread
    // calling run()), and a render with one active track never fans out its
    // synthesis.
    base::i32 audio_threads = 0;
};

struct Capabilities {
    base::String engine_version; // written into saved scores, e.g. "5.0.0"
    base::Vec<Format> import_formats;
    base::Vec<Format> export_formats;
    // Render formats and audio encoders this build has.
    base::Vec<RenderFormat> render_formats;
    base::Vec<AudioFormat> audio_formats;
    base::Vec<base::String> soundfonts; // current ordered selection (UTF-8 paths)
    base::i32 audio_sample_rate = 0;
};

// An active runtime text font, as registered by EngineOptions::fonts or add_font.
// id identifies the retained copy within this Engine; it is reused when the
// same bytes are registered again and must not be compared across Engines.
struct RuntimeFontInfo {
    int id = 0;
    base::String family;
    bool bold = false;
    bool italic = false;
    // Absolute UTF-8 path to the engine-owned copy, not the caller's source file.
    // Treat it as read-only. It remains available until the Engine and its
    // Documents are destroyed, even if another font replaces this entry.
    // A snapshot does not extend that lifetime.
    base::String path;
    // crc32:<8 lowercase hex>:<byte size>; non-cryptographic and may collide.
    base::String content_fingerprint;
};

struct TemplateInfo {
    base::String id;       // e.g. "Treble_Clef"
    base::String title;    // e.g. "Treble Clef"
    base::String category; // e.g. "General"
    base::String path;     // UTF-8 path to the template's .mscx
};

struct DrumInfo {
    int key = 0;
    int line = 0;
    int default_voice = 0;
    base::String name;
};

struct InstrumentInfo {
    base::String id;
    base::String name;
    base::String group_id;
    int staff_count = 0;
    Transposition transpose;
    bool uses_drumset = false;
    base::Vec<DrumInfo> drums;
};

// Byte inputs and file paths other than uncompressed score XML use this limit.
inline constexpr base::usize max_input_bytes = 8 * 1024 * 1024;
inline constexpr base::usize max_uncompressed_file_bytes = 64 * 1024 * 1024;

struct OpenOptions {
    // Unset: detect the format from the content, then from the extension of
    // filename_hint.
    base::Optional<Format> format;
    // Only its extension is used. open(path) defaults it to the path.
    base::String filename_hint;
    // Reject a score whose element ids are malformed or duplicated. By default
    // such a score opens, the affected elements get fresh ids, and a warning
    // diagnostic says how many were repaired.
    bool strict_ids = false;
};

// Exactly one of template_id and template_path must be set. Parts, measures,
// key and tempo come from the template.
struct CreateOptions {
    base::String template_id;   // a TemplateInfo::id
    base::String template_path; // UTF-8 path to an .mscx in an MSCX directory
    base::String title;
    base::String subtitle;
    base::String composer;
    base::String lyricist;
};

// A process can use one engine runtime at a time. Every call on an Engine
// or its Documents, including destruction, must come from the thread
// that created the Engine. Calling from another thread aborts.
struct Engine {
    // Validates options before checking whether an Engine or its Documents
    // still hold the runtime. In that case create returns Unsupported.
    // A failed initialization releases the runtime for retry.
    static Result<base::Box<Engine>> create(const EngineOptions &options);

    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    Capabilities capabilities() const;

    // Register an immutable copy of a text font. NotFound for a missing file,
    // InvalidInput for an unusable font. Existing documents keep their revision;
    // their next layout-dependent call relays out all scores.
    Result<void> add_font(base::StrView file);

    // Snapshot of active runtime text fonts, excluding bundled fonts. Its size
    // is the registration count. A replacement for the same family and style
    // occupies the existing slot; the returned values are independent copies.
    base::Vec<RuntimeFontInfo> runtime_fonts() const;

    // Replace the ordered SoundFont list, validating and retaining file copies.
    // Empty disables audio. Validation does not start audio or refresh the live
    // SoundFont handles; existing documents use the list on their next render.
    // Layout, revision and mix defaults are unchanged. Indices refer to this list.
    // capabilities().soundfonts returns the retained paths usable in AudioOptions.
    // NotFound for missing files, InvalidInput for malformed files. Failure keeps
    // the previous selection (validated copies may remain cached until shutdown).
    Result<void> set_soundfonts(const base::Vec<base::String> &files);

    // The templates listed in resources/templates/categories.json, in that
    // file's order.
    base::Vec<TemplateInfo> templates() const;

    // Catalog order, with the first definition of each ID used by AddPart.
    base::Vec<InstrumentInfo> instruments() const;

    // Unsupported for MSCX/MSCZ written before MuseScore 4.6 (mscVersion < 460).
    Result<base::Box<Document>> open(base::Span<const base::u8> data, const OpenOptions &options = {});
    // Unsupported for MSCX/MSCZ written before MuseScore 4.6 (mscVersion < 460).
    Result<base::Box<Document>> open(base::StrView file, const OpenOptions &options = {});

    // A new score from a template, at revision 1.
    Result<base::Box<Document>> create_document(const CreateOptions &options);

    // The catalogue: every element type the engine recognises, sorted by name,
    // with the properties its class handles, and every style in style id order.
    // The tables are static; no score is read.  NotFound for a type name the
    // engine does not know.
    base::Vec<TypeInfo> describe() const;
    Result<TypeInfo> describe(base::StrView type) const;
    base::Vec<StyleInfo> describe_styles() const;

private:
    struct PrivateTag {
        explicit PrivateTag() = default;
    };
    struct Impl;

public:
    Engine(PrivateTag, base::Box<Impl> impl);

private:
    base::Box<Impl> impl_;
};

} // namespace engrave
