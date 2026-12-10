// SPDX-License-Identifier: GPL-3.0-only
module engrave;

import loia;
import muse.global;
import engrave.engraving.dom;
import engrave.engraving.editing;
import engrave.internal;

namespace engrave {

struct Document::Impl {
    loia::Box<DocumentState> state;

    explicit Impl(loia::Box<DocumentState> st) noexcept : state(loia::move(st)) {}
};

struct DocumentAccess {
    static inline DocumentState &state(Document &document) noexcept { return *document.impl_->state; }

    static inline const DocumentState &state(const Document &document) noexcept { return *document.impl_->state; }

    static inline loia::Box<Document> make(loia::Box<DocumentState> st) {
        return loia::make_box<Document>(Document::PrivateTag{}, loia::make_box<Document::Impl>(loia::move(st)));
    }
};

extern "C" void *engrave_internal_document_state(const void *doc) noexcept {
    return const_cast<DocumentState *>(&DocumentAccess::state(*static_cast<const Document *>(doc)));
}

extern "C" void engrave_internal_box_document(void *out_doc_box, void *in_state_box) {
    auto &out = *static_cast<loia::Optional<loia::Box<Document>> *>(out_doc_box);
    auto &st = *static_cast<loia::Box<DocumentState> *>(in_state_box);
    out = DocumentAccess::make(loia::move(st));
}

Document::Document(PrivateTag, loia::Box<Impl> impl) : impl_(loia::move(impl)) {}

Document::~Document() {
    auto &st = *impl_->state;
    st.engine->check_thread();
    auto engine = st.engine;
    { auto doomed = loia::move(impl_); }
    EngineState::release(loia::move(engine));
}

Result<void> Document::checkpoint(loia::StrView name, loia::Optional<loia::FnRef<bool()>> cancelled) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    if (st.poisoned)
        return loia::Unexpected(Error{.code = ErrorCode::POISONED,
                                      .message = "restore_checkpoint or reopen the document before taking a checkpoint",
                                      .poisoned = true});
    auto available = st.checkpoint_byte_limit;
    for (const auto &entry : st.checkpoints) {
        if (entry.name == name) continue;
        if (entry.byte_count > available) return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "checkpoint byte limit exceeded"});
        available -= entry.byte_count;
    }
    auto captured = st.capture_snapshot(cancelled, available, name.size());
    if (!captured) return loia::Unexpected(captured.error());
    const auto byte_count = captured->byte_count;
    DocumentState::Checkpoint saved{.name = loia::String(name), .snapshot = loia::move(*captured), .byte_count = byte_count};
    auto found =
        loia::find_if(st.checkpoints.begin(), st.checkpoints.end(), [name](const DocumentState::Checkpoint &c) { return c.name == name; });
    if (found == st.checkpoints.end())
        st.checkpoints.push_back(loia::move(saved));
    else
        *found = loia::move(saved);
    return {};
}

Result<void> Document::restore_checkpoint(loia::StrView name) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    const auto found =
        loia::find_if(st.checkpoints.begin(), st.checkpoints.end(), [name](const DocumentState::Checkpoint &c) { return c.name == name; });
    if (found == st.checkpoints.end()) return loia::Unexpected(Error{ErrorCode::NOT_FOUND, "checkpoint not found"});
    return st.restore_snapshot(found->snapshot, true);
}

Result<void> Document::drop_checkpoint(loia::StrView name) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    const auto found =
        loia::find_if(st.checkpoints.begin(), st.checkpoints.end(), [name](const DocumentState::Checkpoint &c) { return c.name == name; });
    if (found == st.checkpoints.end()) return loia::Unexpected(Error{ErrorCode::NOT_FOUND, "checkpoint not found"});
    st.checkpoints.erase(found);
    return {};
}

loia::u64 Document::revision() const {
    auto &st = *impl_->state;
    st.engine->check_thread();
    return st.revision;
}

const loia::Vec<Diagnostic> &Document::diagnostics() const {
    auto &st = *impl_->state;
    st.engine->check_thread();
    return st.diagnostics;
}

Result<loia::Vec<loia::u8>> Document::export_score(const ExportOptions &options) {
    auto result = export_score_with_warnings(options);
    if (!result) return loia::Unexpected(loia::move(result.error()));
    if (!result->warnings.empty()) {
        Error error{ErrorCode::UNSUPPORTED, "this export has warnings; use export_score_with_warnings"};
        error.export_warnings = loia::move(result->warnings);
        return loia::Unexpected(loia::move(error));
    }
    return loia::move(result->bytes);
}

Result<ExportOutput> Document::export_score_with_warnings(const ExportOptions &options) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    const bool native = options.format == Format::MSCZ || options.format == Format::MSCX;
    if (native && st.poisoned)
        return loia::Unexpected(
            Error{.code = ErrorCode::POISONED, .message = "restore_checkpoint or reopen the document before saving", .poisoned = true});

    if (options.capture.cancelled && (*options.capture.cancelled)())
        return loia::Unexpected(Error{ErrorCode::CANCELLED, "score capture cancelled"});
    const char *name = nullptr;
    switch (options.format) {
        case Format::MSCZ: name = "mscz"; break;
        case Format::MSCX: name = "mscx"; break;
        case Format::MUSIC_XML: name = "musicxml"; break;
        case Format::MXL: name = "mxl"; break;
        case Format::MIDI: name = "midi"; break;
        case Format::MNX:
        case Format::GUITAR_PRO:
        default:
            return loia::Unexpected(Error{ErrorCode::UNSUPPORTED, loia::format("the engine does not write {}", to_string(options.format))});
    }
    if (options.native_version != "5.00" && (!native || options.native_version != "4.70")) {
        Error error{ErrorCode::UNSUPPORTED,
                    loia::format("native score version '{}' is not supported for {}", options.native_version, to_string(options.format))};
        error.export_warnings.push_back({"B470_UNSUPPORTED_TARGET", "Cannot write the requested score version.",
                                         ExportWarningObject{"request", "version:" + options.native_version}});
        return loia::Unexpected(loia::move(error));
    }
    const auto excerpt = excerpt_id_of(*st.project->master_score(), options.score);
    if (!excerpt) return loia::Unexpected(excerpt.error());
    const auto selected = select_score(*st.project->master_score(), options.score);
    if (!selected) return loia::Unexpected(selected.error());
    if (!native && options.format != Format::MIDI) st.ensure_layout(**selected);
    music::ExportOptions backend;
    backend.excerpt_id = *excerpt;
    backend.standalone_score = true;
    backend.midi_expand_repeats = options.midi_expand_repeats;
    backend.midi_export_rpns = options.midi_rpns;
    if (!options.capture.max_bytes && !options.capture.max_working_bytes && !options.capture.cancelled) {
        if (options.native_version == "4.70") return music::export_native_score_470(**selected, name);
        auto data = music::export_native_score(**st.engine->context, st.project, name, backend);
        if (!data) return loia::Unexpected(loia::move(data.error()));
        const auto *bytes = reinterpret_cast<const loia::u8 *>(data->data());
        return ExportOutput{loia::Vec<loia::u8>(bytes, bytes + data->size()), {}};
    }
    const auto cancelled_poll = [&]() -> bool { return options.capture.cancelled && (*options.capture.cancelled)(); };
    muse::io::WriteBudget budget;
    if (options.capture.max_bytes) budget.output = *options.capture.max_bytes;
    if (options.capture.max_working_bytes) budget.working = *options.capture.max_working_bytes;
    if (options.capture.cancelled) {
        budget.cancelled = loia::FnRef<bool() const>(cancelled_poll);
    }
    if (!budget.working && budget.output) {
        budget.working = default_score_capture_working_bytes(*budget.output);
    }
    muse::io::WriteBudgetScope scope(budget);
    const auto stopped = [&]() -> loia::Unexpected<Error> {
        if (budget.failure == muse::io::WriteBudget::Failure::CANCELLED)
            return loia::Unexpected(Error{ErrorCode::CANCELLED, "score capture cancelled"});
        return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "score capture byte limit exceeded"});
    };
    if (options.native_version == "4.70") {
        auto result = music::export_native_score_470(**selected, name);
        if (budget.failed() || !budget.poll()) return stopped();
        if (result && !budget.output_size(result->bytes.size())) return stopped();
        return result;
    }
    auto data = music::export_native_score(**st.engine->context, st.project, name, backend);
    if (budget.failed() || !budget.poll()) return stopped();
    if (!data) return loia::Unexpected(loia::move(data.error()));
    if (!budget.output_size(data->size())) return stopped();
    const auto *bytes = reinterpret_cast<const loia::u8 *>(data->data());
    return ExportOutput{loia::Vec<loia::u8>(bytes, bytes + data->size()), {}};
}

Result<EditResult> Document::edit(const Batch &batch, loia::Optional<loia::u64> expected_revision) {
    return edit(batch, EditOptions{.expected_revision = expected_revision, .mode = EditMode::Prefix});
}

Result<EditResult> Document::edit(const Batch &batch, const EditOptions &options) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    loia::Optional<mu::engraving::ScoreCheckpoint> checkpoint;
    loia::Optional<mu::engraving::ScopedDeferCleanupDetached> defer_cleanup;
    loia::u64 saved_revision = st.revision;
    const auto attempt = [&]() -> Result<EditResult> {
        api::BatchGuard guard(*this);
        if (auto admitted = guard.admit(options.expected_revision); !admitted) return loia::Unexpected(admitted.error());
        auto steps = guard.prepare_batch(batch);
        if (!steps) return loia::Unexpected(steps.error());
        if (steps->empty() || options.mode == EditMode::Prefix) {
            if (options.cancelled && (*options.cancelled)()) return loia::Unexpected(Error{ErrorCode::CANCELLED, "edit cancelled"});
        } else if (options.mode == EditMode::Atomic) {
            if (st.revision == loia::max_value<loia::u64>())
                return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "document revision exhausted"});
            auto &master = *st.project->master_score();
            if (master.source_revision() == loia::max_value<loia::u64>())
                return loia::Unexpected(Error{ErrorCode::EDIT_REJECTED, "the engine failed: source revision exhausted"});
            if (options.cancelled && (*options.cancelled)()) return loia::Unexpected(Error{ErrorCode::CANCELLED, "edit cancelled"});
            saved_revision = st.revision;
            checkpoint.emplace(mu::engraving::ScoreCheckpoint::capture(master));
            defer_cleanup.emplace(master.mutation_session());
        }
        return guard.execute(loia::move(*steps), options.mode);
    };
    if (options.mode == EditMode::Prefix) return attempt();

    Result<EditResult> result = attempt();
    if (result || !checkpoint) {
        defer_cleanup.reset();
        if (result && checkpoint) {
            checkpoint.reset();
            st.project->master_score()->mutation_session()->cleanup_detached();
        }
        return result;
    }

    // The guard, its closures and the registry diff must be gone before rollback
    // restores the DOM they reference.
    auto error = loia::move(result.error());
    st.rollback_score_checkpoint(loia::move(*checkpoint), saved_revision);
    error.poisoned = false;
    error.applied_ops.clear();
    if (!error.op_index) return loia::Unexpected(loia::move(error));
    return EditResult{.rejection = BatchRejection{*error.op_index, loia::move(error)}, .revision = st.revision};
}

} // namespace engrave
