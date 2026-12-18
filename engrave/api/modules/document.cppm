export module engrave:document;

import :audio;
import :edit;
import :error;
import :fn;
import :handle;
import :layout;
import :music;
import :music_text;
import :ops;
import :lint;
import :output;
import :query;
import loia.containers.seq;
import loia.core;
import loia.mem;
import loia.text;

export namespace engrave {

struct Engine;
struct DocumentAccess;

// NOLINTNEXTLINE(readability-identifier-naming) -- Preserve the public EditMode spelling.
enum struct EditMode { Atomic, Prefix };

inline constexpr loia::usize max_document_parts = 64;
inline constexpr loia::usize max_document_staves = 128;
inline constexpr loia::usize max_document_measures = 4096;
inline constexpr loia::i32 max_batch_insertions = 1024;

struct EditOptions {
    loia::Optional<loia::u64> expected_revision;
    EditMode mode = EditMode::Atomic;
    // Polled on the document's thread during preparation and execution. Cancellation rolls back even in Prefix mode.
    // The callable target must outlive the call and must not reenter the engine.
    loia::Optional<FnRef<bool()>> cancelled = loia::nullopt;
};

// One open score. A Document keeps the engine runtime alive and remains usable
// after the Engine is destroyed. Calls and destruction must still occur on
// the thread that created the Engine.
struct Document {
    ~Document();
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;

    // 1 after open or create; source edits and checkpoint restores advance it. Exports do not,
    // although the writer assigns element ids.
    loia::u64 revision() const;

    // Problems found while opening or creating the score.
    const loia::Vec<Diagnostic> &diagnostics() const;

    // Unsupported for a format the engine does not write (see Capabilities).
    // Score selection errors are the same as outline(). Excerpts are standalone
    // scores in every supported format, including MSCX and compressed MusicXML.
    // With capture limits, the output buffer is capped while it grows and
    // intermediate XML buffers, MIDI playback/event buffers, and archive
    // compression are charged against the cumulative working allowance. A
    // conservative estimate for those buffers is three times that allowance
    // plus twice max_bytes and 16 KiB, assuming vector capacity does not
    // exceed twice its requested size and an old allocation may coexist with
    // a new one. This excludes layout/repeat lists, archive metadata, encoder
    // internals, and temporary strings used by the writer, so it is not a
    // total-process memory bound. Cancellation is polled in the writer and
    // during MIDI playback-store construction, but cannot interrupt layout or
    // an in-progress deflate call. Returns ENGINE_FAILURE if the engine's
    // writer fails. The restricted 4.70 writer also charges 64 times its
    // intermediate score and style XML sizes before parsing; this can reject
    // a capture whose final bytes would fit. Parsing itself cannot be
    // interrupted by the cancellation callback.
    Result<loia::Vec<loia::u8>> export_score(const ExportOptions &options);

    // Returns warnings along with the bytes. The compatibility writer refuses
    // content it cannot convert, returning Unsupported with export_warnings on
    // the Error. ExportOptions::fail_on_loss also refuses documented
    // degradations before serialization. The byte-only overload always sets
    // fail_on_loss, so a caller cannot accidentally discard warnings.
    Result<ExportOutput> export_score_with_warnings(const ExportOptions &options);

    // Exact legacy measurePositions / segmentPositions data, including expanded
    // repeat event times. Selection errors are the same as outline().
    // Ensures layout before reading; does not edit revision.
    Result<Positions> positions(PositionKind kind, const ScoreSel &score = {});
    // Bounded capture of the dynamic element/event payload. A counting pass
    // checks the limit before allocating the result; its second pass uses an
    // additional pointer-plus-size_t index for each element. Reserve at most
    // position_capture_index_bound(max_bytes)
    // bytes for that index, plus fixed vector/allocator overhead. This assumes
    // the platform's pointer and size_t have the same alignment and that vector
    // reserve allocates the requested count; it is not a bound on layout, the
    // repeat list, or general process memory. Cancellation is checked at each
    // position and event, but cannot interrupt layout or repeat-list creation.
    Result<Positions> positions(PositionKind kind, const ScoreSel &score, const CaptureOptions &capture);

    // How many pages the selected score has. NotFound, StaleHandle and
    // InvalidArgument as outline() reports them; an excerpt that has never been
    // laid out is laid out first.
    Result<loia::i32> page_count(const ScoreSel &score = {});
    Result<loia::Vec<PageLayout>> layout(const ScoreSel &score = {});

    // Compare current geometry with a named checkpoint. Missing checkpoints
    // return NOT_FOUND. Checkpoint the same name again to rebase.
    Result<LayoutDrift> layout_drift(loia::StrView checkpoint_name, const ScoreSel &score = {});

    // Const overloads of preview_lock_systems, lint, query and get accept source-only
    // requests. Requests that prepare geometry require a non-const Document.
    // Previews conflicts that LockSystems would encounter without mutating the score.
    // Mode::CURRENT_LAYOUT prepares geometry; Mode::EXPLICIT and unlock stay layout-free.
    Result<loia::Vec<LockConflict>> preview_lock_systems(const LockSystems &op) const;
    Result<loia::Vec<LockConflict>> preview_lock_systems(const LockSystems &op);

    // Enabled by default. Disable for whole-layout differential comparisons.
    void set_incremental_layout(bool enabled);
    bool incremental_layout() const;
    Result<LayoutStats> layout_stats(const ScoreSel &score = {}) const;

    // Draws pages of the selected score. InvalidArgument for an unknown format, a
    // page range outside the score, a PNG dpi outside 36..1200 or a non-default
    // dpi for PDF/SVG; ResourceLimit for a page the renderer's size limit rejects.
    // Returns ENGINE_FAILURE if the engine's renderer fails.
    Result<RenderOutput> render(const RenderOptions &options);

    // The score's playback tracks and the document's default mix, in the same
    // order a render uses.
    Result<AudioTracks> audio_tracks(const ScoreSel &score = {}) const;
    Result<DocumentMix> audio_mix(const ScoreSel &score = {}) const;
    Result<EditResult> set_audio_mix(const SetAudioMix &mix, const EditOptions &options = {});
    Result<LintReport> lint(const LintOptions &options = {}) const;
    Result<LintReport> lint(const LintOptions &options = {});

    // Renders the selected score's audio and hands the encoded stream to the sink
    // in chunks. Unsupported when the current SoundFont selection is empty, for
    // a sample rate other than the Engine's, and for a preset; NotFound for an
    // unknown SoundFont name or path; InvalidArgument for an invalid SoundFont
    // index, encoder setting, mix value or track; ResourceLimit when the projected
    // output exceeds the 1 GiB cap or a caller-supplied audio byte limit.
    // Returns ENGINE_FAILURE if the engine's
    // audio graph or encoder fails.
    // ResourceLimit while a PreparedAudio of this Engine holds a render.
    Result<AudioRenderResult> render_audio(const AudioOptions &options, ByteSink sink);

    // The setup half of render_audio, with the same errors (except the sink's):
    // validates the options, refreshes the Engine's SoundFonts, walks the score
    // and loads every track, polling options.cancelled. The returned render
    // holds no reference to this Document; PreparedAudio::run synthesizes it on
    // any thread, with its own cancellation callback. ResourceLimit while another
    // PreparedAudio of this Engine holds a render. Destroy the PreparedAudio
    // before the Engine and all of its Documents are gone.
    Result<PreparedAudio> prepare_audio(const AudioOptions &options);

    // Snapshot all plans on the owner thread under one exclusive audio reservation.
    // Repeated run() calls consume the plans in order, one at a time.
    Result<PreparedAudio> prepare_audio_batch(loia::Span<const AudioOptions> options);

    // The score's structure, without layout: metadata, parts and staves, measures,
    // time, key and tempo changes, and excerpts. Page counts are unset while
    // geometry is absent/stale; page_count() explicitly prepares current geometry.
    // NotFound when nothing has the excerpt id,
    // StaleHandle when the score it names is gone, InvalidArgument when it names
    // something other than a score.
    Result<Outline> outline(const ScoreSel &score = {}) const;

    // The ids of the score's measures in score order, the same as outline().measures
    // reports them, without the metadata, parts, signatures or layout. Selection
    // errors are the same as outline().
    Result<loia::Vec<ElementId>> measure_ids(const ScoreSel &score = {}) const;

    // Read source notation in measure order without preparing layout. A window
    // that exceeds the capture budget returns ResourceLimit.
    Result<MusicWindow> read_music(const MusicRange &range) const;

    // Single-pass read + formatted window text. When print.max_bytes > 0, the
    // 128-measure cap is lifted and output stops on a bar boundary with
    // text.next_measure set to the first omitted zero-based measure index.
    Result<MusicReadPage> read_music(const MusicRange &range, const WindowPrintOptions &print) const;

    // A batch of one WritePhrase. Rejections identify the lane and item, and the
    // tuplet member when applicable.
    Result<EditResult> write_phrase(const Phrase &phrase, const EditOptions &options = {});

    // The elements that match, in a stable order. Only layout_boxes prepares
    // geometry. NotFound for a property name the
    // catalogue does not know, InvalidArgument for a type name it does not know and for
    // a filter that cannot be answered (an unknown staff or voice, a measure window out
    // of range or too wide, both forms of the window, a tick with a non-positive
    // denominator, a reversed tick range, a cursor
    // past the end, a limit of 0), ResourceLimit when more elements match than one query
    // may report.
    Result<QueryResult> query(const Query &request) const;
    Result<QueryResult> query(const Query &request);

    // Only PageAddress, SystemAddress and SpannerSegmentAddress prepare geometry.
    // Element property reads do not lay out.
    // The properties of one element. The default is every property the catalogue
    // lists for its type. NotFound for a property name the catalogue does not know
    // and for a reference nothing answers; InvalidArgument for a property the
    // element's type does not have, and for an OpRef, which only a batch can use.
    Result<loia::Vec<PropertyRead>> get(const Ref &target, const loia::Vec<loia::String> &props = {}) const;
    Result<loia::Vec<PropertyRead>> get(const Ref &target, const loia::Vec<loia::String> &props = {});

    // Read current style values of the selected score. When names is empty, returns non-default styles.
    Result<loia::Vec<StyleRead>> styles(const ScoreSel &score = {}, const loia::Vec<loia::String> &names = {}) const;

    // Validate independent inputs before writing, then apply operations in order.
    // Atomic edits restore pre-batch source on execution failure. An indexed
    // rejection reports zero applied operations and no ID changes. Prefix commits
    // completed steps, and a partial write in a failed step poisons the document.
    Result<EditResult> edit(const Batch &batch, const EditOptions &options = {});
    Result<EditResult> edit(const Batch &batch, loia::Optional<loia::u64> expected_revision);

    // Named native snapshots and any already-current layout fingerprints share a 64 MiB budget. Replacing a name
    // never evicts another checkpoint; ResourceLimit leaves existing snapshots intact.
    // The capture callback runs on the document's thread and must not reenter the engine.
    // Capture and restore do not lay out. Restore preserves public element ids,
    // advances the revision, dirties geometry and clears a failed edit's poison.
    Result<void> checkpoint(loia::StrView name, loia::Optional<FnRef<bool()>> cancelled = loia::nullopt);
    Result<void> restore_checkpoint(loia::StrView name);
    Result<void> drop_checkpoint(loia::StrView name);
    loia::Vec<loia::String> checkpoints() const;

private:
    friend struct Engine;
    friend struct DocumentAccess;

    struct PrivateTag {
        explicit PrivateTag() = default;
    };
    struct Impl;

public:
    Document(PrivateTag, loia::Box<Impl> impl);

private:
    loia::Box<Impl> impl_;
};

} // namespace engrave
