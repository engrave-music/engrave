// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave.base;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.render;
import engrave.score.editing;
import engrave.api.internal.audio;

namespace engrave {

void check(bool condition, loia::StrView message) noexcept {
    if (condition) [[likely]]
        return;
    loia::eprintln("engrave: contract violation: {}", message);
    __builtin_abort();
}

loia::Mutex<loia::Weak<EngineState>> &active_engine_mutex() noexcept {
    // Immortal singleton: global Engine/Document objects may run EngineState::release
    // during __cxa_atexit teardown after function-local statics would be destroyed.
    using ActiveMutex = loia::Mutex<loia::Weak<EngineState>>;
    alignas(ActiveMutex) static unsigned char storage[sizeof(ActiveMutex)];
    static loia::OnceFlag once;
    static ActiveMutex *mutex = nullptr;
    loia::call_once(once, [] { mutex = loia::construct_at(reinterpret_cast<ActiveMutex *>(storage)); });
    return *mutex;
}

void EngineState::release(loia::Arc<EngineState> state) noexcept {
    // The weak slot expires before teardown starts. Keep startup excluded until
    // the final owner's reset finishes cleaning up process globals.
    auto active = active_engine_mutex().lock();
    if (state.use_count() == 1) {
        check(!state->audio_job_active.load(loia::MemoryOrder::Acquire), "Engine destroyed while a PreparedAudio is still active");
        *active = {};
    }
    { auto doomed = loia::move(state); }
}

namespace api {
loia::UniqueFn<void() const> &on_png_encoders_joined_for_test() {
    thread_local loia::UniqueFn<void() const> hook;
    return hook;
}
} // namespace api

DocumentState::DocumentState(loia::Arc<EngineState> eng, loia::Box<engrave::score::MasterScore> score) noexcept
    : engine(loia::move(eng)), master(loia::move(score)) {}

DocumentState::~DocumentState() = default;

engrave::score::rendering::score::LayoutDataStore &DocumentState::adopt_layout_output(engrave::score::Score &score,
                                                                                      LayoutOutputs &outputs) {
    using engrave::score::rendering::score::LayoutDataStore;
    auto *existing = score.layout_data_store();
    if (loia::any_of(outputs.begin(), outputs.end(), [existing](const auto &output) { return output.get() == existing; })) return *existing;
    for (loia::usize i = outputs.size(); i > 0; --i) {
        if (outputs[i - 1]->score() == nullptr) outputs.erase(outputs.begin() + (i - 1));
    }
    // reserve can fail; ownership and all live borrowers must be unchanged then.
    outputs.reserve(outputs.size() + 1);
    if (auto output = score.renderer()->take_layout_data_store(score)) {
        outputs.push_back(loia::move(*output));
        return *existing;
    }
    auto output = loia::make_box<LayoutDataStore>(score);
    auto *result = output.get();
    outputs.push_back(loia::move(output));
    score.bind_layout_data_store(result);
    return *result;
}

Result<int> excerpt_id_of(engrave::score::MasterScore &master, const ScoreSel &selection) {
    const Result<engrave::score::Score *> selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    if ((*selected)->is_master()) return -1;
    const auto &excerpts = master.excerpts();
    for (loia::usize index = 0; index < excerpts.size(); ++index) {
        if (excerpts[index] && excerpts[index]->excerpt_score() == *selected) return static_cast<int>(index);
    }
    return loia::Unexpected(Error{ErrorCode::STALE_HANDLE, "the selected excerpt is not part of the document"});
}

loia::Box<Document> DocumentState::make(const loia::Arc<EngineState> &engine, loia::Box<engrave::score::MasterScore> master,
                                        engrave::runtime::ScoreAudioMixDefaults audio_defaults, loia::Vec<Diagnostic> diagnostics) {
    auto state = loia::make_box<DocumentState>(engine, loia::move(master));
    state->master->invalidate_repeat_list();
    state->master->init_automation();
    state->bind_layout_boundary(*state->master, state->layout_outputs);
    for (auto *score : state->master->score_list()) {
        score->layout_state.font_generation = engine->font_generation;
        score->layout_state.revision = state->revision;
    }
    state->audio_defaults = loia::move(audio_defaults);
    state->diagnostics = loia::move(diagnostics);
    // Every path that produces a document (open, create, and later a restore) hands
    // out ids here, so that an element always has one before a caller can name it.
    assign_missing_ids(*state->master);
    return DocAccess::make_document(loia::move(state));
}

void DocumentState::bind_layout_boundary(engrave::score::MasterScore &master, LayoutOutputs &outputs) {
    for (auto *score : master.score_list())
        if (score->layout_data_store()) adopt_layout_output(*score, outputs);
    master.layout_boundaries = loia::make_box<engrave::score::LayoutBoundaries>();
    (*master.layout_boundaries)->layout = [this](engrave::score::Score &score) { ensure_layout(score); };
    (*master.layout_boundaries)->store = [this](engrave::score::Score &score) -> auto & { return adopt_layout_output(score); };
}

void DocumentState::ensure_layout(engrave::score::Score &score) {
    adopt_layout_output(score);
    if (score.layout_state.revision != revision && !score.layout_state.dirty)
        score.invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
    if (score.layout_state.font_generation != engine->font_generation) {
        // Justified fragments retain font-dependent splits, not only geometry.
        score.scan_elements([](engrave::score::EngravingItem *item) {
            if (item->is_text_base()) engrave::score::to_text_base(item)->mutldata()->layout_invalid = true;
        });
        score.invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
        score.layout_if_dirty();
        score.layout_state.font_generation = engine->font_generation;
    } else {
        score.layout_if_dirty();
    }
    score.layout_state.revision = revision;
}

void DocumentState::discard_layout_output(engrave::score::Score &score) {
    if (auto *output = score.layout_data_store())
        output->clear();
    else
        score.invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
}

Result<DocumentState::Snapshot> DocumentState::capture_snapshot(loia::Optional<loia::FnRef<bool()>> cancelled, loia::usize byte_limit,
                                                                loia::Optional<loia::usize> checkpoint_name_size) const {
    engrave::base::io::WriteBudget budget;
    const auto poll = [&]() -> bool { return (*cancelled)(); };
    if (cancelled) budget.cancelled = loia::FnRef<bool() const>(poll);
    engrave::base::io::WriteBudgetScope scope(budget);
    const auto stopped = [&]() -> loia::Unexpected<Error> {
        if (budget.failure == engrave::base::io::WriteBudget::Failure::CANCELLED)
            return loia::Unexpected(Error{ErrorCode::CANCELLED, "snapshot capture cancelled"});
        return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "snapshot capture byte limit exceeded"});
    };
    if (!budget.poll()) return stopped();
    auto &score_master = *master;
    auto remaining = byte_limit;
    const auto reserve = [&](loia::usize count, loia::usize width = 1) {
        if (count > remaining / width) return false;
        remaining -= count * width;
        return true;
    };
    if (!reserve(checkpoint_name_size ? sizeof(Checkpoint) : sizeof(Snapshot)) || !reserve(1) ||
        (checkpoint_name_size && (!reserve(*checkpoint_name_size) || !reserve(1))))
        return stopped();
    if (const auto *timeline = score_master.tempo_timeline_override()) {
        constexpr auto pause_bytes = sizeof(engrave::score::PausesMap::value_type) + 4 * sizeof(void *);
        if (!reserve(timeline->points().size(), sizeof(engrave::score::TempoTimePoint)) || !reserve(timeline->pauses().size(), pause_bytes))
            return stopped();
    }
    const auto scores = score_master.score_list();
    if (!reserve(scores.size(), sizeof(Snapshot::Versions))) return stopped();
    for (const auto *score : scores) {
        if (!budget.poll() || !reserve(score->mscore_version().size()) || !reserve(1)) return stopped();
    }
    if (!reserve(mixes.size(), sizeof(ScoreMix))) return stopped();
    for (const auto &entry : mixes) {
        if (!reserve(entry.mix.tracks.size(), sizeof(TrackMix))) return stopped();
        for (const auto &track : entry.mix.tracks)
            if (!reserve(track.track.instrument_id.size() + 1)) return stopped();
    }
    budget.output = remaining;
    budget.archive_entry = loia::min<loia::usize>(remaining, max_uncompressed_file_bytes);
    // XML escaping and temporary entry buffers also consume working memory.
    budget.working = 16 * static_cast<loia::u64>(remaining);
    Snapshot snapshot;
    auto exported =
        engrave::runtime::export_native_score(**engine->context, score_master, Format::MSCZ,
                                              engrave::runtime::ScoreWriteOptions{.transaction_snapshot = true, .compress = false});
    if (budget.failed() || !budget.poll()) return stopped();
    if (!exported) return loia::Unexpected(Error{ErrorCode::IO, loia::format("cannot capture the snapshot: {}", exported.error().message)});
    snapshot.bytes = loia::move(*exported);
    // Restore reads each snapshot entry at most once, so the central directory
    // bounds its decompression budget without inflating any entry.
    engrave::base::io::ByteView buffer(snapshot.bytes);
    buffer.open(engrave::base::io::IODevice::READ_ONLY);
    engrave::base::ZipReader zip(&buffer);
    if (zip.file_info_list().empty() || zip.has_error())
        return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "the snapshot exceeds the native ZIP reader limits"});
    if (!budget.poll()) return stopped();
    snapshot.meta.mixes = mixes;
    snapshot.meta.runtime_tempo = score_master.runtime_tempo_state();
    snapshot.meta.source_revision = score_master.source_revision();
    snapshot.meta.saved_revision = score_master.saved_revision();
    snapshot.meta.revision = revision;
    snapshot.meta.versions.reserve(scores.size());
    for (const auto *score : scores) {
        if (!budget.poll()) return stopped();
        snapshot.meta.versions.push_back({score->mscore_version(), score->mscore_revision(), score->msc_version()});
    }
    snapshot.byte_count = byte_limit - remaining + snapshot.bytes.size();
    if (!budget.poll()) return stopped();
    return snapshot;
}

Result<void> DocumentState::apply_restored_score(loia::Box<engrave::score::MasterScore> restored, const SnapshotMeta &meta,
                                                 bool advance_revision) {
    LayoutOutputs restored_outputs;
    auto &score_master = *restored;
    const auto scores = score_master.score_list();
    if (scores.size() != meta.versions.size())
        return loia::Unexpected(Error{ErrorCode::IO, "the restored snapshot has a different number of linked scores"});
    auto versions = meta.versions.begin();
    for (auto *score : scores) {
        score->set_mscore_version(engrave::base::text_ops::from_utf8(versions->version));
        score->set_mscore_revision(versions->revision);
        score->set_msc_version(versions->msc_version);
        engrave::score::invalidate_normalization(*score);
        ++versions;
    }
    engrave::score::normalize_document(score_master, {.mode = engrave::score::NormalizeMode::LOAD});
    score_master.invalidate_repeat_list();
    score_master.init_automation();
    score_master.restore_runtime_tempo_state(meta.runtime_tempo);
    score_master.restore_source_revisions(meta.source_revision, meta.saved_revision);
    assign_missing_ids(score_master);
    bind_layout_boundary(score_master, restored_outputs);
    const auto restored_revision = advance_revision ? revision + 1 : meta.revision;
    for (auto *score : scores) {
        score->layout_state.revision = restored_revision;
        score->layout_state.font_generation = engine->font_generation;
        score->invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
    }
    // The old master needs its layout stores throughout DOM teardown.
    master = loia::move(restored);
    layout_outputs.swap(restored_outputs);
    mixes = meta.mixes;
    revision = restored_revision;
    poisoned = false;
    return {};
}

Result<void> DocumentState::restore_snapshot(const Snapshot &snapshot, bool advance_revision) {
    if (advance_revision && revision == loia::max_value<loia::u64>())
        return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "document revision exhausted"});
    auto restored = engrave::runtime::load_native_score(**engine->context, snapshot.bytes, "mscz", true);
    if (!restored) return loia::Unexpected(Error{ErrorCode::IO, loia::format("cannot restore the snapshot: {}", restored.error().message)});
    return apply_restored_score(loia::move(*restored), snapshot.meta, advance_revision);
}

void DocumentState::rollback_score_checkpoint(engrave::score::ScoreCheckpoint checkpoint, loia::u64 saved_revision) {
    auto &score_master = *master;
    score_master.mutation_session()->end_for_rollback();
    score_master.eid_register()->end_id_diff();
    for (auto &output : layout_outputs) {
        if (output->score()) output->clear();
    }
    loia::move(checkpoint).rollback(score_master);
    const auto live_scores = score_master.score_list();
    for (loia::usize i = layout_outputs.size(); i > 0; --i) {
        auto *store_score = layout_outputs[i - 1]->score();
        const bool alive = store_score != nullptr && loia::find(live_scores.begin(), live_scores.end(), store_score) != live_scores.end();
        if (!alive) layout_outputs.erase(layout_outputs.begin() + (i - 1));
    }
    revision = saved_revision;
    poisoned = false;
    score_master.eid_register()->end_id_diff();
    for (auto *score : live_scores) {
        score->layout_state.revision = saved_revision;
        score->layout_state.font_generation = engine->font_generation;
    }
}

} // namespace engrave

namespace engrave::runtime {

loia::usize render_worker_threads(int configured) {
    if (const auto text = loia::env::get("ENGRAVE_AUDIO_THREADS")) {
        const auto value = loia::from_chars<loia::i64>(loia::StrView(*text));
        if (value && *value > 0) configured = static_cast<int>(loia::min<loia::i64>(*value, static_cast<loia::i64>(k_max_worker_threads)));
    }
    if (configured > 0) return loia::min<loia::usize>(static_cast<loia::usize>(configured), k_max_worker_threads);
    const loia::u32 cores = loia::Thread::hardware_concurrency();
    return loia::clamp<loia::usize>(cores > 1 ? cores - 1 : 1, 1, 8);
}

} // namespace engrave::runtime
