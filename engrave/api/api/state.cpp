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
    : engine(loia::move(eng)), master(loia::move(score)), enable_incremental_layout(engine->enable_incremental_layout) {}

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

Result<int> excerpt_id_of(const engrave::score::MasterScore &master, const ScoreSel &selection) {
    const auto selected = select_score(master, selection);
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
        score->layout_data_store()->layout_state.font_generation = engine->font_generation;
        score->layout_data_store()->layout_state.revision = state->geometry_generation;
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
    (*master.layout_boundaries)->layout = [this](const engrave::score::Score &score, auto &store) { ensure_layout(score, store); };
    (*master.layout_boundaries)->store = [this](engrave::score::Score &score) -> auto & { return adopt_layout_output(score); };
}

namespace {

constexpr loia::u64 k_fnv_offset = 14695981039346656037ull;
constexpr loia::u64 k_fnv_prime = 1099511628211ull;

inline void hash_u64(loia::u64 &h, loia::u64 v) noexcept {
    h ^= v;
    h *= k_fnv_prime;
}

inline void hash_double(loia::u64 &h, double v) noexcept { hash_u64(h, loia::bit_cast<loia::u64>(v)); }

LayoutRangeSignature compute_layout_range_signature(const engrave::score::Score &score, const EngineState &engine) {
    using namespace engrave::score;
    LayoutReadBarrier barrier;
    LayoutRangeSignature sig;
    sig.measure_count = score.nmeasures();
    sig.part_count = score.parts().size();
    sig.staff_count = score.nstaves();
    sig.excerpt_count = score.master_score() ? score.master_score()->excerpts().size() : 0;
    sig.font_generation = engine.font_generation;

    loia::u64 sh = k_fnv_offset;
    const auto &st = score.style();
    hash_double(sh, st.spatium());
    hash_double(sh, st.style_d(Sid::PAGE_WIDTH));
    hash_double(sh, st.style_d(Sid::PAGE_HEIGHT));
    hash_double(sh, st.style_d(Sid::MEASURE_SPACING));
    hash_u64(sh, st.style_b(Sid::CREATE_MULTI_MEASURE_RESTS) ? 1u : 0u);
    hash_u64(sh, st.style_b(Sid::HIDE_EMPTY_STAVES) ? 1u : 0u);
    hash_u64(sh, st.style_b(Sid::ENABLE_INDENTATION_ON_FIRST_SYSTEM) ? 1u : 0u);
    hash_u64(sh, st.style_b(Sid::AUTOPLACE_ENABLED) ? 1u : 0u);
    sig.style_hash = sh;

    loia::u64 th = k_fnv_offset;
    for (const MeasureBase *mb = score.first(); mb; mb = mb->next()) {
        hash_u64(th, static_cast<loia::u64>(mb->type()));
        hash_u64(th, static_cast<loia::u64>(mb->tick().ticks()));
        hash_u64(th, static_cast<loia::u64>(mb->ticks().ticks()));
        const loia::u64 flags =
            (mb->line_break() ? 1u : 0u) | (mb->page_break() ? 2u : 0u) | (mb->section_break() ? 4u : 0u) | (mb->no_break() ? 8u : 0u);
        hash_u64(th, flags);
        if (!mb->is_measure()) continue;
        const Measure *m = to_measure(mb);
        hash_u64(th, static_cast<loia::u64>(m->timesig().numerator64()));
        hash_u64(th, static_cast<loia::u64>(m->timesig().denominator64()));
        hash_u64(th, m->is_irregular() ? 1u : 0u);
        for (const Segment *seg = m->first(); seg; seg = seg->next()) {
            const auto stype = seg->segment_type();
            if (!(stype & (SegmentType::TIME_SIG | SegmentType::KEY_SIG | SegmentType::CLEF | SegmentType::HEADER_CLEF))) continue;
            hash_u64(th, static_cast<loia::u64>(stype));
            hash_u64(th, static_cast<loia::u64>(seg->tick().ticks()));
            for (const EngravingItem *el : seg->elist()) {
                if (!el) continue;
                hash_u64(th, static_cast<loia::u64>(el->type()));
                hash_u64(th, static_cast<loia::u64>(el->track()));
                if (el->is_time_sig()) {
                    const auto *ts = to_time_sig(el);
                    hash_u64(th, static_cast<loia::u64>(ts->sig().numerator64()));
                    hash_u64(th, static_cast<loia::u64>(ts->sig().denominator64()));
                } else if (el->is_key_sig()) {
                    hash_u64(th, static_cast<loia::u64>(static_cast<int>(to_key_sig(el)->concert_key())));
                } else if (el->is_clef()) {
                    hash_u64(th, static_cast<loia::u64>(static_cast<int>(to_clef(el)->clef_type())));
                }
            }
        }
    }
    for (const auto &lock : score.system_locks()->all_locks()) {
        hash_u64(th, lock.start_mb() ? static_cast<loia::u64>(lock.start_mb()->tick().ticks()) : 0u);
        hash_u64(th, lock.end_mb() ? static_cast<loia::u64>(lock.end_mb()->tick().ticks()) : 0u);
    }
    for (const auto &lock : score.page_locks()->all_locks()) {
        hash_u64(th, lock.start_mb() ? static_cast<loia::u64>(lock.start_mb()->tick().ticks()) : 0u);
        hash_u64(th, lock.end_mb() ? static_cast<loia::u64>(lock.end_mb()->tick().ticks()) : 0u);
    }
    if (st.style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
        for (const auto &run : mm_rest_plan(score, st)) {
            hash_u64(th, run.first ? static_cast<loia::u64>(run.first->tick().ticks()) : 0u);
            hash_u64(th, run.last ? static_cast<loia::u64>(run.last->tick().ticks()) : 0u);
            hash_u64(th, static_cast<loia::u64>(run.count));
        }
    }
    sig.structure_hash = th;
    sig.valid = true;
    return sig;
}

bool can_use_range_layout(const engrave::score::Score &score, const ScoreIncrementalState &inc, const EngineState &engine,
                          engrave::score::Fraction &out_start, engrave::score::Fraction &out_end) {
    using namespace engrave::score;
    using engrave::score::Fraction;
    const auto *store = score.layout_data_store();
    if (!store || score.pages().empty()) return false;
    const auto &layout = store->layout_state;
    // Predicate 1: incremental layout enabled, clean prior full layout, non-structural footprint.
    if (layout.whole_count == 0) return false;
    if (!inc.baseline_sig.valid || !inc.footprint.active || inc.footprint.structural) return false;
    if (inc.footprint.start < Fraction(0, 1) || inc.footprint.end < inc.footprint.start) return false;
    // If engine internals already invalidated the whole score, fall back conservatively.
    if (layout.dirty && (layout.end < Fraction(0, 1) || layout.end == Fraction::max())) return false;

    // Predicate 3: measure count, signatures, parts/excerpts, style, breaks, locks, MMRest plan, font gen unchanged.
    const auto current_sig = compute_layout_range_signature(score, engine);
    if (current_sig != inc.baseline_sig) return false;

    // Predicate 5 (score-level): no stave sharing.
    if (score.has_shared_parts()) return false;

    Fraction start = inc.footprint.start;
    Fraction end = inc.footprint.end;
    if (layout.dirty) {
        if (layout.start >= Fraction(0, 1)) start = loia::min(start, layout.start);
        if (layout.end >= Fraction(0, 1)) end = loia::max(end, layout.end);
    }

    const Measure *m_start = score.tick2measure(start);
    const Measure *m_end = score.tick2measure(end);
    if (!m_end && score.last_measure() && end >= score.last_measure()->tick() && end <= score.last_measure()->end_tick()) {
        m_end = score.last_measure();
    } else if (m_end && end > start && m_end->tick() == end && m_end->prev_measure()) {
        m_end = m_end->prev_measure();
    }
    if (!m_start || !m_end) return false;
    const Fraction range_start = m_start->tick();
    const Fraction range_end = m_end->end_tick();
    if (range_start < Fraction(0, 1) || range_end < range_start) return false;

    // Predicate 4 & 5 (range-level): no MMRest overlap, no cross-staff notation, no spanner crossing range boundary.
    const bool check_mmr = score.style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
    for (const Measure *m = m_start; m && m->tick() < range_end; m = m->next_measure()) {
        if (check_mmr && (m->mm_rest() != nullptr || m->mm_rest_count() != 0)) return false;
        for (const Segment *seg = m->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
            for (const EngravingItem *el : seg->elist()) {
                if (!el || !el->is_chord_rest()) continue;
                const ChordRest *cr = to_chord_rest(el);
                if (cr->staff_move() != 0 || cr->stored_staff_move() != 0) return false;
                if (const Beam *b = cr->beam(); b && b->cross()) return false;
                if (const Tuplet *t = cr->tuplet(); t && t->cross()) return false;
                if (!cr->is_chord()) continue;
                const Chord *chord = to_chord(cr);
                for (const Note *note : chord->notes()) {
                    for (const Tie *tie : loia::Array{note->tie_for(), note->tie_back()}) {
                        if (tie && (tie->tick() < range_start || tie->tick2() > range_end)) return false;
                    }
                    for (const Spanner *sp : note->spanner_for()) {
                        if (sp && (sp->tick() < range_start || sp->tick2() > range_end)) return false;
                    }
                    for (const Spanner *sp : note->spanner_back()) {
                        if (sp && (sp->tick() < range_start || sp->tick2() > range_end)) return false;
                    }
                }
            }
        }
    }

    const auto overlapping = score.spanner_map().find_overlapping(range_start.ticks(), range_end.ticks());
    for (const auto &interval : overlapping) {
        const Spanner *sp = interval.value;
        if (!sp) continue;
        if (sp->tick() < range_start || sp->tick2() > range_end) return false;
    }

    out_start = range_start;
    out_end = range_end;
    return true;
}

} // namespace

void DocumentState::record_edit_footprint(engrave::score::Fraction start, engrave::score::Fraction end, bool structural) {
    for (const auto *score : master->score_list()) {
        auto &inc = incremental_states[score];
        if (!inc.footprint.active) {
            inc.footprint = {start, end, structural, true};
        } else {
            inc.footprint.structural |= structural;
            if (!inc.footprint.structural) {
                inc.footprint.start = loia::min(inc.footprint.start, start);
                inc.footprint.end = loia::max(inc.footprint.end, end);
            }
        }
    }
}

void DocumentState::refresh_incremental_baselines() {
    if (!enable_incremental_layout) return;
    for (const auto *score : master->score_list()) {
        auto &inc = incremental_states[score];
        if (has_current_layout(*score) && score->layout_data_store()->layout_state.whole_count > 0 && !score->pages().empty()) {
            inc.baseline_sig = compute_layout_range_signature(*score, *engine);
            inc.footprint = {};
        }
    }
}

void DocumentState::reset_incremental_states() { incremental_states.clear(); }

void DocumentState::ensure_layout(const engrave::score::Score &score, engrave::score::rendering::score::LayoutDataStore &store) {
    using namespace engrave::score;
    using engrave::score::Fraction;
    auto &state = store.layout_state;
    if (state.font_generation != engine->font_generation) {
        // Only existing text payloads can retain font-dependent line breaks.
        store.for_each_output([](const EngravingItem &item, ItemLayoutData &data) {
            if (item.is_text_base()) static_cast<TextBase::LayoutData &>(data).layout_invalid = true;
        });
        score.renderer()->layout_score(score, store, Fraction(0, 1), Fraction(-1, 1));
        state.font_generation = engine->font_generation;
    } else if (state.revision != geometry_generation) {
        Fraction start{0, 1};
        Fraction end{-1, 1};
        const auto inc_it = incremental_states.find(&score);
        if (enable_incremental_layout && inc_it != incremental_states.end() &&
            can_use_range_layout(score, inc_it->second, *engine, start, end)) {
            state.dirty = false;
            score.renderer()->layout_score(score, store, start, end);
        } else {
            score.renderer()->layout_score(score, store, Fraction(0, 1), Fraction(-1, 1));
        }
    } else if (state.dirty) {
        score.renderer()->layout_score(score, store, state.start, state.end);
    }
    state.revision = geometry_generation;
    if (enable_incremental_layout) {
        auto &inc = incremental_states[&score];
        inc.baseline_sig = compute_layout_range_signature(score, *engine);
        inc.footprint = {};
    } else if (const auto inc_it = incremental_states.find(&score); inc_it != incremental_states.end()) {
        inc_it->second.footprint = {};
    }
}

void DocumentState::discard_layout_output(engrave::score::Score &score) {
    if (const auto inc_it = incremental_states.find(&score); inc_it != incremental_states.end()) {
        inc_it->second.baseline_sig.valid = false;
        inc_it->second.footprint = {};
    }
    if (auto *output = score.layout_data_store())
        output->clear();
    else
        score.invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
}

Result<DocumentState::Snapshot> DocumentState::capture_snapshot(loia::Optional<loia::FnRef<bool()>> cancelled, loia::usize byte_limit,
                                                                loia::Optional<loia::usize> checkpoint_name_size) {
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

Result<loia::Box<engrave::score::MasterScore>> DocumentState::load_snapshot(const Snapshot &snapshot) const {
    auto restored = engrave::runtime::load_native_score(**engine->context, snapshot.bytes, "mscz", true);
    if (!restored) return loia::Unexpected(Error{ErrorCode::IO, loia::format("cannot restore the snapshot: {}", restored.error().message)});
    auto &score_master = **restored;
    const auto &meta = snapshot.meta;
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
    return loia::move(*restored);
}

Result<LayoutFingerprint> DocumentState::snapshot_layout(const Snapshot &snapshot, const ScoreSel &selection) const {
    auto restored = load_snapshot(snapshot);
    if (!restored) return loia::Unexpected(loia::move(restored.error()));
    // Keep every layout callback and store local, including those for linked scores.
    DocumentState scratch(engine, loia::move(*restored));
    scratch.bind_layout_boundary(*scratch.master, scratch.layout_outputs);
    const auto &master_score = *scratch.master;
    auto selected = select_score(master_score, selection);
    if (!selected) return loia::Unexpected(selected.error());
    scratch.ensure_layout(**selected);
    return capture_layout_fingerprint(**selected);
}

Result<void> DocumentState::restore_snapshot(const Snapshot &snapshot, bool advance_revision) {
    if (advance_revision && revision == loia::max_value<loia::u64>())
        return loia::Unexpected(Error{ErrorCode::RESOURCE_LIMIT, "document revision exhausted"});
    LayoutOutputs restored_outputs;
    auto restored = load_snapshot(snapshot);
    if (!restored) return loia::Unexpected(loia::move(restored.error()));
    auto &score_master = **restored;
    const auto &meta = snapshot.meta;
    const auto scores = score_master.score_list();
    bind_layout_boundary(score_master, restored_outputs);
    ++geometry_generation;
    ++mix_generation;
    const auto restored_revision = advance_revision ? revision + 1 : meta.revision;
    for (auto *score : scores) {
        score->layout_data_store()->layout_state.revision = geometry_generation;
        score->layout_data_store()->layout_state.font_generation = engine->font_generation;
        score->invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
    }
    // The old master needs its layout stores throughout DOM teardown.
    master = loia::move(*restored);
    layout_outputs.swap(restored_outputs);
    mixes = meta.mixes;
    revision = restored_revision;
    poisoned = false;
    reset_incremental_states();
    return {};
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
    reset_incremental_states();
    score_master.eid_register()->end_id_diff();
    for (auto *score : live_scores) {
        score->layout_data_store()->layout_state.revision = geometry_generation;
        score->layout_data_store()->layout_state.font_generation = engine->font_generation;
        score->invalidate_layout(engrave::score::Fraction(0, 1), engrave::score::Fraction(-1, 1));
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
