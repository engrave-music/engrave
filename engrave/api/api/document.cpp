// SPDX-License-Identifier: GPL-3.0-only
module engrave;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.editing;
import engrave.io.mscx;
import engrave.api.internal;
import engrave.api.internal.audio;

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

extern "C++" {
DocumentState &DocAccess::impl(Document &document) noexcept { return DocumentAccess::state(document); }

const DocumentState &DocAccess::impl(const Document &document) noexcept { return DocumentAccess::state(document); }

loia::Box<Document> DocAccess::make_document(loia::Box<DocumentState> state) { return DocumentAccess::make(loia::move(state)); }
} // extern "C++"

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
                                      .message = "restore a checkpoint or reopen the document before taking a checkpoint",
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
    for (const auto *score : st.master->score_list()) {
        if (!st.has_current_layout(*score)) continue;
        if (cancelled && (*cancelled)()) return fail(ErrorCode::CANCELLED, "snapshot capture cancelled");
        auto fingerprint = capture_layout_fingerprint(*score);
        if (!fingerprint) return loia::Unexpected(loia::move(fingerprint.error()));
        // estimated_bytes already includes the fingerprint object itself.
        const auto bytes = sizeof(CheckpointLayout) - sizeof(LayoutFingerprint) + fingerprint->estimated_bytes;
        if (bytes > available - saved.byte_count) return fail(ErrorCode::RESOURCE_LIMIT, "checkpoint byte limit exceeded");
        saved.byte_count += bytes;
        saved.layouts.push_back({selection_of(*score).excerpt, st.engine->font_generation, loia::move(*fingerprint)});
    }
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

loia::Vec<loia::String> Document::checkpoints() const {
    auto &st = *impl_->state;
    st.engine->check_thread();
    loia::Vec<loia::String> names;
    names.reserve(st.checkpoints.size());
    for (const auto &entry : st.checkpoints) names.push_back(entry.name);
    return names;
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
    ExportOptions strict = options;
    strict.fail_on_loss = true;
    auto result = export_score_with_warnings(strict);
    if (!result) return loia::Unexpected(loia::move(result.error()));
    return loia::move(result->bytes);
}

Result<ExportOutput> Document::export_score_with_warnings(const ExportOptions &options) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    const bool native = options.format == Format::MSCZ || options.format == Format::MSCX;
    if (native && st.poisoned)
        return loia::Unexpected(
            Error{.code = ErrorCode::POISONED, .message = "restore a checkpoint or reopen the document before saving", .poisoned = true});

    if (options.capture.cancelled && (*options.capture.cancelled)())
        return loia::Unexpected(Error{ErrorCode::CANCELLED, "score capture cancelled"});
    switch (options.format) {
        case Format::MSCZ:
        case Format::MSCX:
        case Format::MUSIC_XML:
        case Format::MXL:
        case Format::MIDI: break;
        case Format::MNX:
        case Format::GUITAR_PRO:
        default:
            return loia::Unexpected(Error{ErrorCode::UNSUPPORTED, loia::format("the engine does not write {}", to_string(options.format))});
    }
    if (options.native_version != "5.00" && (!native || options.native_version != "4.70")) {
        const auto &target_feat = engrave::score::write::feature_470(engrave::score::write::Feature470Id::UNSUPPORTED_TARGET);
        Error error{ErrorCode::UNSUPPORTED,
                    loia::format("native score version '{}' is not supported for {}", options.native_version, to_string(options.format))};
        error.export_warnings.push_back({loia::String(target_feat.code), loia::String(target_feat.message),
                                         ExportWarningObject{loia::String(target_feat.object_kind), "version:" + options.native_version}});
        return loia::Unexpected(loia::move(error));
    }
    const auto excerpt = excerpt_id_of(*st.master, options.score);
    if (!excerpt) return loia::Unexpected(excerpt.error());
    const auto selected = select_score(*st.master, options.score);
    if (!selected) return loia::Unexpected(selected.error());
    if (!native && options.format != Format::MIDI) st.ensure_layout(**selected);
    engrave::runtime::ScoreWriteOptions backend;
    backend.excerpt_id = *excerpt;
    backend.standalone_score = true;
    backend.midi_expand_repeats = options.midi_expand_repeats;
    backend.midi_export_rpns = options.midi_rpns;
    ExportOutput output;
    const auto archive = [&](engrave::score::MscWriter &writer) { return st.write_extras(writer, output, options.score); };
    if (options.format == Format::MSCZ) backend.archive = loia::FnRef<bool(engrave::score::MscWriter &)>(archive);
    const auto serialize = [&]() -> Result<ExportOutput> {
        auto data =
            options.native_version == "4.70" ?
                engrave::runtime::export_native_score_470(**selected, options.format, options.fail_on_loss, backend, output.warnings) :
                engrave::runtime::export_native_score(**st.engine->context, *st.master, options.format, backend);
        if (!data) return loia::Unexpected(loia::move(data.error()));
        output.bytes = loia::move(*data);
        return loia::move(output);
    };
    if (!options.capture.max_bytes && !options.capture.max_working_bytes && !options.capture.cancelled) return serialize();
    const auto cancelled_poll = [&]() -> bool { return options.capture.cancelled && (*options.capture.cancelled)(); };
    engrave::base::io::WriteBudget budget;
    if (options.capture.max_bytes) budget.output = *options.capture.max_bytes;
    if (options.capture.max_working_bytes) budget.working = *options.capture.max_working_bytes;
    if (options.capture.cancelled) {
        budget.cancelled = loia::FnRef<bool() const>(cancelled_poll);
    }
    if (!budget.working && budget.output) {
        budget.working = default_score_capture_working_bytes(*budget.output);
    }
    engrave::base::io::WriteBudgetScope scope(budget);
    const auto stopped = [&]() -> loia::Unexpected<Error> {
        if (budget.failure == engrave::base::io::WriteBudget::Failure::CANCELLED)
            return loia::Unexpected(Error{ErrorCode::CANCELLED, "score capture cancelled"});
        return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "score capture byte limit exceeded"});
    };
    auto result = serialize();
    if (budget.failed() || !budget.poll()) return stopped();
    if (result && !budget.output_size(result->bytes.size())) return stopped();
    return result;
}

Result<EditResult> Document::edit(const Batch &batch, loia::Optional<loia::u64> expected_revision) {
    return edit(batch, EditOptions{.expected_revision = expected_revision});
}

Result<EditResult> Document::edit(const Batch &batch, const EditOptions &options) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    loia::Optional<engrave::score::ScopedTransaction> transaction;
    const auto saved_revision = st.revision;
    bool executing = false;
    const auto output_count = st.layout_outputs.size();
    const auto attempt = [&]() -> Result<EditResult> {
        api::BatchGuard guard(*this, options.cancelled);
        if (auto admitted = guard.admit(options.expected_revision); !admitted) return loia::Unexpected(admitted.error());
        const bool pure_mix = !batch.ops.empty() && loia::all_of(batch.ops.begin(), batch.ops.end(),
                                                                 [](const auto &op) { return loia::holds_alternative<SetAudioMix>(op); });
        if (!batch.ops.empty() && !pure_mix && (options.mode == EditMode::Atomic || options.cancelled)) {
            auto &master = *st.master;
            if (st.revision == loia::max_value<loia::u64>())
                return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "document revision exhausted"});
            if (master.source_revision() == loia::max_value<loia::u64>())
                return loia::Unexpected(
                    Error{ErrorCode::EDIT_REJECTED, "the engine refused to commit the batch: source revision exhausted"});
            transaction.emplace(master);
        }
        auto steps = guard.prepare_batch(batch);
        if (!steps) return loia::Unexpected(steps.error());
        if (options.cancelled && (*options.cancelled)()) return loia::Unexpected(Error{ErrorCode::CANCELLED, "edit cancelled"});
        if (pure_mix) return guard.execute_mix(loia::move(*steps), options.mode);
        executing = true;
        return guard.execute(steps->as_span(), options.mode);
    };
    // Let steps, target caches and the ID diff release all borrowed objects first.
    auto result = attempt();
    if (!transaction) return result;
    // Prefix edits retain their usual failure semantics except on cancellation.
    if (result || (options.mode == EditMode::Prefix && result.error().code != ErrorCode::CANCELLED)) {
        transaction->commit();
        return result;
    }
    transaction.reset();
    while (st.layout_outputs.size() > output_count && !st.layout_outputs.back()->score()) st.layout_outputs.pop_back();
    st.revision = saved_revision;
    auto error = loia::move(result.error());
    error.poisoned = false;
    error.applied_ops.clear();
    if (error.code == ErrorCode::CANCELLED || !executing || !error.op_index) return loia::Unexpected(loia::move(error));
    return EditResult{.rejection = BatchRejection{*error.op_index, loia::move(error)}, .revision = st.revision};
}

Result<DocumentMix> Document::audio_mix(const ScoreSel &selection) const {
    const auto &state = DocAccess::impl(*this);
    state.engine->check_thread();
    return state.mix_for(selection, state.mixes.as_span());
}

Result<AudioTracks> Document::audio_tracks(const ScoreSel &selection) const {
    auto mix = audio_mix(selection);
    if (!mix) return loia::Unexpected(mix.error());
    auto selected = select_score(*DocAccess::impl(*this).master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    const auto tracks = runtime::score_audio_track_info(*selected);
    const auto &engine = *DocAccess::impl(*this).engine;
    const loia::Optional<loia::String> default_soundfont =
        !engine.soundfonts().empty() ? loia::Optional<loia::String>(engine.soundfont_display_name(0)) : loia::nullopt;
    AudioTracks result;
    result.master = mix->master;
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        const auto &track = tracks[i];
        const auto &m = mix->tracks[i];
        loia::Optional<loia::String> resolved_sf = (m.soundfont && !m.soundfont->empty()) ? m.soundfont : default_soundfont;
        result.tracks.push_back({m.track,
                                 static_cast<loia::i32>(i),
                                 static_cast<loia::i32>(track.part_index),
                                 track.part_id,
                                 track.instrument_id,
                                 track.part_name,
                                 track.instrument_name,
                                 track.chord_symbols,
                                 {m.gain_db, m.pan, m.mute, m.solo},
                                 loia::move(resolved_sf),
                                 m.bank,
                                 m.program});
    }
    return result;
}

Result<EditResult> Document::set_audio_mix(const SetAudioMix &mix, const EditOptions &options) {
    Batch batch;
    batch.ops.emplace_back(mix);
    return edit(batch, options);
}

Result<EditResult> Document::write_phrase(const Phrase &phrase, const EditOptions &options) {
    Batch batch;
    batch.ops.emplace_back(WritePhrase{phrase});
    return edit(batch, options);
}

Result<LayoutDrift> Document::layout_drift(loia::StrView checkpoint_name, const ScoreSel &selection) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    const auto &checkpoints = st.checkpoints;
    const auto checkpoint =
        loia::find_if(checkpoints.begin(), checkpoints.end(), [&](const auto &entry) { return entry.name == checkpoint_name; });
    if (checkpoint == checkpoints.end()) return fail(ErrorCode::NOT_FOUND, "checkpoint not found");
    const auto &master = *st.master;
    auto selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());

    const auto &layouts = checkpoint->layouts;
    const auto saved = loia::find_if(layouts.begin(), layouts.end(), [&](const CheckpointLayout &entry) {
        return entry.excerpt == selection.excerpt && entry.font_generation == st.engine->font_generation;
    });
    const auto compare = [&](const LayoutFingerprint &baseline) -> Result<LayoutDrift> {
        st.ensure_layout(**selected);
        auto current = capture_layout_fingerprint(**selected);
        if (!current) return loia::Unexpected(loia::move(current.error()));
        return LayoutDrift{.baseline_revision = checkpoint->snapshot.meta.revision,
                           .current_revision = st.revision,
                           .items = diff_layout_fingerprints(baseline, *current)};
    };
    if (saved != layouts.end()) return compare(saved->fingerprint);
    auto baseline = st.snapshot_layout(checkpoint->snapshot, selection);
    if (!baseline) return loia::Unexpected(loia::move(baseline.error()));
    return compare(*baseline);
}

Result<loia::Vec<LockConflict>> Document::preview_lock_systems(const LockSystems &op) {
    return api::preview_lock_systems(DocumentRead{*impl_->state}, op);
}

Result<loia::Vec<LockConflict>> Document::preview_lock_systems(const LockSystems &op) const {
    return api::preview_lock_systems(DocumentRead{*impl_->state}, op);
}

void Document::set_incremental_layout(bool enabled) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    st.enable_incremental_layout = enabled;
    if (enabled)
        st.refresh_incremental_baselines();
    else
        st.reset_incremental_states();
}

bool Document::incremental_layout() const {
    const auto &st = *impl_->state;
    st.engine->check_thread();
    return st.enable_incremental_layout;
}

Result<LayoutStats> Document::layout_stats(const ScoreSel &selection) const {
    const auto &st = *impl_->state;
    st.engine->check_thread();
    engrave::score::LayoutReadBarrier barrier;
    auto selected = select_score(*st.master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    return LayoutStats{
        .whole_layout_count = (*selected)->layout_data_store()->layout_state.whole_count,
        .range_layout_count = (*selected)->layout_data_store()->layout_state.range_count,
    };
}

} // namespace engrave
