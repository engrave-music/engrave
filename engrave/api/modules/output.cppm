export module engrave:output;

import :export_warning;
import :fn;
import :handle;
import loia.containers.seq;
import loia.core;
import loia.text;

export namespace engrave {

// Score file formats. Capabilities lists which of them the engine reads and
// which it writes.
enum struct Format {
    MSCZ,       // MuseScore archive
    MSCX,       // uncompressed MuseScore XML
    MUSIC_XML,  // uncompressed MusicXML
    MXL,        // compressed MusicXML
    MIDI,       // Standard MIDI File, including karaoke (.kar)
    GUITAR_PRO, // Guitar Pro 1-7 and Power Tab
    MNX,        // MNX JSON, schema 27; import only (.mnx or recognised JSON content)
};

loia::StrView to_string(Format format) noexcept;

// Default cumulative score-writer allowance when max_bytes is set without an
// explicit max_working_bytes. Saturates instead of wrapping on large inputs.
inline constexpr loia::u64 default_score_capture_working_bytes(loia::u64 max_bytes) noexcept {
    constexpr loia::u64 base_bytes = 1024 * 1024;
    constexpr loia::u64 maximum = ~loia::u64{0};
    return max_bytes > (maximum - base_bytes) / 128 ? maximum : base_bytes + max_bytes * 128;
}

// Limits for a capture. max_bytes counts the returned score bytes or the
// element/event payload of Positions; an empty optional imposes no limit.
// The callback returns true to stop and is called on the document's thread;
// its target must outlive the call and must not call back into the engine.
struct CaptureOptions {
    loia::Optional<loia::u64> max_bytes;
    loia::Optional<FnRef<bool()>> cancelled = loia::nullopt;
    // Optional cumulative working-buffer allowance for score exports. When a
    // score byte limit is set and this is unset, the default is 1 MiB plus 128
    // times that limit (saturated at UINT64_MAX). It may reject an export whose
    // final compressed bytes would fit. See Document::export_score for what is
    // and is not covered by the workspace estimate.
    loia::Optional<loia::u64> max_working_bytes;
};

// Where the score export running on this thread is. Meaningful only inside a
// CaptureOptions::cancelled callback; only the 4.70 compatibility writer
// reports stages, so other exports and calls outside a capture see NONE.
// Diagnostic only: reading it never changes what the export writes.
struct ExportProgress {
    enum struct Stage {
        NONE,
        CONVERTING,  // building the 4.70 conversion plan
        SERIALIZING, // writing the converted score
    };
    Stage stage = Stage::NONE;
    loia::u64 units = 0;         // work units completed in this stage; zero outside one
    loia::u64 working_bytes = 0; // working-buffer bytes charged so far by this capture
};

ExportProgress export_progress() noexcept;

struct ExportOptions {
    Format format = Format::MSCZ;
    bool midi_expand_repeats = true;
    bool midi_rpns = true;
    // Master by default; an excerpt is exported as an independent score.
    ScoreSel score;
    CaptureOptions capture;
    // Native MSCX/MSCZ only. 5.00 is the current writer; 4.70 requests the
    // restricted compatibility writer. Unknown versions are Unsupported.
    loia::String native_version = "5.00";
    // 4.70 only. When set, any documented degradation warning refuses the export
    // before serialization (ErrorCode::UNSUPPORTED, Error::export_warnings, no
    // bytes). Unsupported features and invalid ties refuse regardless.
    bool fail_on_loss = false;
};

enum struct ArchiveAction : loia::u8 { PRESERVED, PATCHED, REGENERATED, DROPPED_STALE, DROPPED_ORPHAN };

struct ArchiveMemberReport {
    loia::String path;
    ArchiveAction action;
    loia::Optional<loia::String> reason;
};

struct ExportOutput {
    loia::Vec<loia::u8> bytes;
    loia::Vec<ExportWarning> warnings;
    loia::Vec<ArchiveMemberReport> archive;
};

// Exact position export in raw 1200-DPI layout units. Coordinates are page-local;
// y and height span the system for measures, and height spans it for segments.
// Segment x/y preserve the legacy truncation to integer units. IDs are local to
// this result, unrelated to ElementId. Page indices are zero-based.
enum struct PositionKind { MEASURE, SEGMENT };

struct PositionElement {
    loia::i32 id = 0;
    double x = 0, y = 0, sx = 0, sy = 0;
    loia::i32 page = 0;
};

struct PositionEvent {
    loia::i32 elid = 0;
    // Repeat-expanded playback time in milliseconds, rounded as the legacy writer.
    loia::i32 position = 0;
};

struct Positions {
    // Size of the first page, matching the legacy pageSize field.
    double page_width = 0, page_height = 0;
    loia::Vec<PositionElement> elements;
    loia::Vec<PositionEvent> events;
};

// Dynamic result payload (not allocator overhead or the fixed Positions
// object). The same accounting is used by CaptureOptions::max_bytes.
inline loia::u64 position_payload_bytes(const Positions &positions) noexcept {
    return static_cast<loia::u64>(positions.elements.size()) * sizeof(PositionElement) +
           static_cast<loia::u64>(positions.events.size()) * sizeof(PositionEvent);
}

// Index storage used by a bounded position capture; see Document::positions
// for the platform and allocator assumptions behind this estimate.
inline constexpr loia::u64 position_capture_index_bound(loia::u64 max_bytes) noexcept {
    return (max_bytes / sizeof(PositionElement)) * (sizeof(void *) + sizeof(loia::usize));
}

// Zero-based inclusive physical measure ranges, including measures folded into multi-measure rests.
struct SystemRange {
    loia::i32 first_measure;
    loia::i32 last_measure;
};

struct PageLayout {
    loia::Vec<SystemRange> systems;
};

// What render() draws.
enum struct RenderFormat {
    PDF, // one document holding the requested pages
    PNG, // one image per page
    SVG, // one drawing per page
};

loia::StrView to_string(RenderFormat format) noexcept;

// The renderer's own bounds, the same ones the host enforced: PNG takes 36 to
// 1200 dpi, no page side may exceed 32767 pixels and no page more than 64e6
// pixels. A page beyond them is a ResourceLimit.
inline constexpr loia::i32 min_render_dpi = 36;
inline constexpr loia::i32 max_render_dpi = 1200;
inline constexpr loia::i64 max_render_pixels = 64'000'000;

struct RenderOptions {
    ScoreSel score;
    RenderFormat format = RenderFormat::PDF;
    // Inclusive, 0-based page range. Any negative last_page means the last page.
    loia::i32 first_page = 0;
    loia::i32 last_page = -1;
    // PNG: 36 to 1200 dpi. PDF and SVG draw at 72 dpi and accept only the
    // default 144 sentinel (which is ignored).
    loia::i32 dpi = 144;
    // Draw the page's own background (its colour from the score's style) in PNG
    // and SVG; a PDF always prints it. Off by default, like the export.
    bool background = false;
    // PNG only: leave a transparent page transparent instead of painting white
    // behind it.
    bool transparent = true;
    // Same callback contract as CaptureOptions. Polled before drawing, between
    // pages, before encoding, and after encoding. Cancellation returns no output.
    loia::Optional<FnRef<bool()>> cancelled = loia::nullopt;
    // Optional cumulative encoded byte cap across all output in this render()
    // call. When exceeded, render() stops without keeping excess pages and
    // returns RESOURCE_LIMIT.
    loia::Optional<loia::u64> max_bytes;
};

// What render() produced: exactly one of the two is filled, according to the
// requested format.
struct RenderOutput {
    loia::Vec<loia::u8> document;         // Pdf: the whole document
    loia::Vec<loia::Vec<loia::u8>> pages; // Png, Svg: one per page, in page order
};

} // namespace engrave
