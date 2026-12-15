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
    loia::Optional<engrave::score::ScoreCheckpoint> checkpoint;
    loia::Optional<engrave::score::ScopedDeferCleanupDetached> defer_cleanup;
    loia::u64 saved_revision = st.revision;
    const auto attempt = [&]() -> Result<EditResult> {
        api::BatchGuard guard(*this);
        if (auto admitted = guard.admit(options.expected_revision); !admitted) return loia::Unexpected(admitted.error());
        auto steps = guard.prepare_batch(batch);
        if (!steps) return loia::Unexpected(steps.error());
        if (options.cancelled && (*options.cancelled)()) return loia::Unexpected(Error{ErrorCode::CANCELLED, "edit cancelled"});
        if (!steps->empty() &&
            loia::all_of(batch.ops.begin(), batch.ops.end(), [](const auto &op) { return loia::holds_alternative<SetAudioMix>(op); }))
            return guard.execute_mix(loia::move(*steps), options.mode);
        if (!steps->empty() && options.mode == EditMode::Atomic) {
            if (st.revision == loia::max_value<loia::u64>())
                return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "document revision exhausted"});
            auto &master = *st.master;
            if (master.source_revision() == loia::max_value<loia::u64>())
                return loia::Unexpected(
                    Error{ErrorCode::EDIT_REJECTED, "the engine refused to commit the batch: source revision exhausted"});
            saved_revision = st.revision;
            checkpoint.emplace(engrave::score::ScoreCheckpoint::capture(master));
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
            st.master->mutation_session()->cleanup_detached();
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

Result<DocumentMix> Document::audio_mix(const ScoreSel &selection) const {
    const auto &state = DocAccess::impl(*this);
    state.engine->check_thread();
    return state.mix_for(selection, state.mixes.as_span());
}

Result<AudioTracks> Document::audio_tracks(const ScoreSel &selection) {
    auto mix = audio_mix(selection);
    if (!mix) return loia::Unexpected(mix.error());
    auto selected = select_score(*DocAccess::impl(*this).master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    const auto tracks = runtime::score_audio_track_info(*selected);
    AudioTracks result;
    result.master = mix->master;
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        const auto &track = tracks[i];
        const auto &m = mix->tracks[i];
        result.tracks.push_back({m.track,
                                 static_cast<loia::i32>(i),
                                 static_cast<loia::i32>(track.part_index),
                                 track.part_id,
                                 track.instrument_id,
                                 track.part_name,
                                 track.instrument_name,
                                 track.chord_symbols,
                                 {m.gain_db, m.pan, m.mute, m.solo}});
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

Result<void> Document::capture_layout_baseline(const ScoreSel &selection) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    auto selected = select_score(*st.master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    st.ensure_layout(**selected);
    auto fp = capture_layout_fingerprint(**selected);
    if (!fp) return loia::Unexpected(loia::move(fp.error()));

    const auto key = selection.excerpt;
    auto found = loia::find_if(st.layout_baselines.begin(), st.layout_baselines.end(),
                               [&](const LayoutBaselineSlot &slot) { return slot.excerpt == key; });
    LayoutBaselineSlot updated;
    updated.excerpt = key;
    updated.baseline_revision = st.revision;
    updated.baseline_font_generation = st.engine->font_generation;
    updated.baseline = loia::move(*fp);
    updated.cached_geometry_generation = st.geometry_generation;
    updated.cached_font_generation = st.engine->font_generation;
    if (found == st.layout_baselines.end())
        st.layout_baselines.push_back(loia::move(updated));
    else
        *found = loia::move(updated);
    return {};
}

Result<LayoutDrift> Document::layout_drift(const ScoreSel &selection, bool rebase) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    auto selected = select_score(*st.master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    auto &score = **selected;

    const auto key = selection.excerpt;
    auto found = loia::find_if(st.layout_baselines.begin(), st.layout_baselines.end(),
                               [&](const LayoutBaselineSlot &slot) { return slot.excerpt == key; });
    if (found == st.layout_baselines.end()) {
        if (rebase) {
            if (auto captured = capture_layout_baseline(selection); !captured) return loia::Unexpected(captured.error());
        }
        return LayoutDrift{.has_baseline = false, .baseline_revision = 0, .current_revision = st.revision};
    }

    if (!rebase && found->cached_geometry_generation && *found->cached_geometry_generation == st.geometry_generation &&
        found->cached_font_generation == st.engine->font_generation && !score.layout_data_store()->layout_state.dirty) {
        return LayoutDrift{
            .has_baseline = true,
            .baseline_revision = found->baseline_revision,
            .current_revision = st.revision,
            .items = found->cached_items,
        };
    }

    st.ensure_layout(score);
    auto current = capture_layout_fingerprint(score);
    if (!current) return loia::Unexpected(loia::move(current.error()));
    auto items = diff_layout_fingerprints(found->baseline, *current);
    const loia::u64 old_baseline_rev = found->baseline_revision;

    if (rebase) {
        found->baseline = loia::move(*current);
        found->baseline_revision = st.revision;
        found->baseline_font_generation = st.engine->font_generation;
        found->cached_geometry_generation = st.geometry_generation;
        found->cached_font_generation = st.engine->font_generation;
        found->cached_items.clear();
    } else {
        found->cached_geometry_generation = st.geometry_generation;
        found->cached_font_generation = st.engine->font_generation;
        found->cached_items = items;
    }
    return LayoutDrift{
        .has_baseline = true,
        .baseline_revision = old_baseline_rev,
        .current_revision = st.revision,
        .items = loia::move(items),
    };
}

Result<loia::Vec<LockConflict>> Document::preview_lock_systems(const LockSystems &op) {
    auto &st = *impl_->state;
    st.engine->check_thread();
    return api::preview_lock_systems(st, op);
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
