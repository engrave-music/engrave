// SPDX-License-Identifier: GPL-3.0-only
module engrave.api.internal;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave::api {
namespace {

using engrave::score::EditSystemLocks;
using engrave::score::Measure;
using engrave::score::MeasureBase;
using engrave::score::MMRestRun;
using engrave::score::RangeLock;
using engrave::score::Score;
using engrave::score::Sid;

loia::Unexpected<Error> invalid(loia::String message) { return loia::Unexpected(Error{ErrorCode::INVALID_ARGUMENT, loia::move(message)}); }

loia::HashMap<const MeasureBase *, loia::i32> measure_index_map(const Score &score) {
    loia::HashMap<const MeasureBase *, loia::i32> indices;
    loia::i32 idx = 0;
    for (const auto *m : score.measures_view()) {
        indices.insert({m, idx++});
    }
    return indices;
}

engrave::Position position_of(const MeasureBase *mb, const loia::HashMap<const MeasureBase *, loia::i32> &indices) {
    engrave::Position pos;
    if (!mb) return pos;
    if (mb->eid().is_valid()) pos.measure = from_engine(mb->eid());
    if (const auto found = indices.find(mb); found != indices.end()) {
        pos.measure_index = found->second;
    } else if (const Measure *next = mb->next_measure()) {
        if (const auto nf = indices.find(next); nf != indices.end()) pos.measure_index = nf->second;
    }
    return pos;
}

Result<const Measure *> resolve_measure_ref(TargetContext &context, const Target &target, const Score &expected_score) {
    if (const auto *mi = loia::get_if<MeasureIndex>(&target.ref)) {
        auto measure = context.const_measure_at(*mi, &expected_score);
        if (!measure && measure.error().position) measure.error().position->field = target.field;
        return measure;
    }
    auto obj = context.const_object(target);
    if (!obj) return loia::Unexpected(obj.error());
    if (!(*obj)->is_measure()) return invalid(loia::format("a {} is not a measure", (*obj)->type_name()));
    const auto *m = engrave::score::to_measure(*obj);
    if (m->score() != &expected_score) return invalid("the measure does not belong to the selected score");
    return m;
}

Result<loia::Pair<const Measure *, const Measure *>>
resolve_bounds(const Score &score, TargetContext &context, const loia::Optional<Target> &first, const loia::Optional<Target> &last) {
    const Measure *first_m = score.first_measure();
    const Measure *last_m = score.last_measure();
    if (!first_m || !last_m) return loia::Pair<const Measure *, const Measure *>{nullptr, nullptr};
    if (first) {
        auto resolved = resolve_measure_ref(context, *first, score);
        if (!resolved) return loia::Unexpected(resolved.error());
        first_m = *resolved;
    }
    if (last) {
        auto resolved = resolve_measure_ref(context, *last, score);
        if (!resolved) return loia::Unexpected(resolved.error());
        last_m = *resolved;
    }
    if (last_m->is_before(first_m)) return invalid("the range ends before it starts");
    return loia::Pair<const Measure *, const Measure *>{first_m, last_m};
}

loia::Vec<loia::Pair<const Measure *, const Measure *>> current_layout_groups(const Score &score, const Measure *first_m,
                                                                              const Measure *last_m) {
    loia::Vec<loia::Pair<const Measure *, const Measure *>> groups;
    if (!first_m || !last_m) return groups;
    for (const auto *page : score.pages()) {
        for (const auto *system : page->systems()) {
            const Measure *sys_first = nullptr;
            const Measure *sys_last = nullptr;
            for (const MeasureBase *mb : system->measures()) {
                if (!mb || !mb->is_measure()) continue;
                const Measure *m = engrave::score::to_measure(mb);
                const Measure *m_first = m->is_mm_rest() ? m->mm_rest_first() : m;
                const Measure *m_last = m->is_mm_rest() ? m->mm_rest_last() : m;
                if (!m_first || !m_last) continue;
                if (!sys_first) sys_first = m_first;
                sys_last = m_last;
            }
            if (!sys_first || !sys_last) continue;
            if (sys_last->is_before(first_m) || sys_first->is_after(last_m)) continue;
            const Measure *g_first = sys_first->is_before(first_m) ? first_m : sys_first;
            const Measure *g_last = sys_last->is_after(last_m) ? last_m : sys_last;
            groups.emplace_back(g_first, g_last);
        }
    }
    return groups;
}

loia::Vec<LockConflict> collect_lock_conflicts(const Score &score, loia::Span<const loia::Pair<const Measure *, const Measure *>> groups) {
    engrave::score::LayoutReadBarrier barrier;
    loia::Vec<LockConflict> conflicts;
    if (groups.empty()) return conflicts;

    const auto indices = measure_index_map(score);
    const loia::Vec<MMRestRun> mm_runs = score.style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS) ?
                                             engrave::score::mm_rest_plan(score, score.style()) :
                                             loia::Vec<MMRestRun>{};
    const loia::Vec<RangeLock> existing_locks = score.system_locks()->all_locks();

    for (const auto &[start_m, end_m] : groups) {
        if (!start_m || !end_m) continue;
        for (const MeasureBase *mb = start_m; mb && mb->is_before_or_equal(end_m); mb = mb->next()) {
            if (mb->line_break()) {
                conflicts.push_back({LockConflictKind::LINE_BREAK_REMOVED, position_of(mb, indices),
                                     loia::String("locking this system removes an existing line break")});
            }
            if (mb != end_m) {
                if (mb->page_break()) {
                    conflicts.push_back({LockConflictKind::PAGE_BREAK_MOVED, position_of(mb, indices),
                                         loia::String("locking this system moves an interior page break to the end of the system")});
                }
                if (mb->section_break()) {
                    conflicts.push_back({LockConflictKind::SECTION_BREAK_MOVED, position_of(mb, indices),
                                         loia::String("locking this system moves an interior section break to the end of the system")});
                }
            } else if (mb->no_break()) {
                conflicts.push_back({LockConflictKind::NO_BREAK_REMOVED, position_of(mb, indices),
                                     loia::String("locking this system removes a no-break at the end of the system")});
            }
        }
        for (const auto &run : mm_runs) {
            if (run.count <= 1 || !run.first || !run.last) continue;
            const bool splits_start = run.first->is_before(start_m) && start_m->is_before_or_equal(run.last);
            const bool splits_end = run.first->is_before_or_equal(end_m) && end_m->is_before(run.last);
            if (splits_start || splits_end) {
                conflicts.push_back({LockConflictKind::MMREST_SPLIT, position_of(run.first, indices),
                                     loia::String("locking this system splits a multi-measure rest")});
            }
        }
        for (const auto &change : EditSystemLocks::page_lock_changes(start_m, end_m)) {
            conflicts.push_back({LockConflictKind::EXISTING_LOCK_OVERLAP, position_of(change.original.start_mb(), indices),
                                 loia::String(change.replacement ? "locking this system changes an existing page lock" :
                                                                   "locking this system removes an existing page lock")});
        }
        for (const auto &existing : existing_locks) {
            if (!existing.start_mb() || !existing.end_mb()) continue;
            if (existing.start_mb()->is_before_or_equal(end_m) && existing.end_mb()->is_after_or_equal(start_m)) {
                conflicts.push_back({LockConflictKind::EXISTING_LOCK_OVERLAP, position_of(existing.start_mb(), indices),
                                     loia::String("locking this system overlaps an existing system lock")});
            }
        }
    }
    return conflicts;
}

struct PreparedLockGroups {
    ScoreSel selection;
    loia::Optional<Target> first;
    loia::Optional<Target> last;
    loia::Vec<loia::Pair<Target, Target>> explicit_groups;
    LockSystems::Mode mode = LockSystems::Mode::CURRENT_LAYOUT;
    bool unlock = false;
    bool accept_conflicts = false;
};

Result<PreparedLockGroups> prepare_lock_request(const TargetContext &context, const LockSystems &op) {
    auto selection = context.style_selection(op.score);
    if (!selection) return loia::Unexpected(selection.error());
    auto selected = context.score(*selection);
    if (!selected) return loia::Unexpected(selected.error());

    PreparedLockGroups prepared;
    prepared.selection = *selection;
    prepared.mode = op.mode;
    prepared.unlock = op.unlock;
    prepared.accept_conflicts = op.accept_conflicts;

    if (op.unlock) {
        if (!op.groups.empty()) return invalid("groups are not accepted when unlocking systems");
        if (op.first) {
            auto t = context.target(*op.first, "first", Selector::MEASURE);
            if (!t) return loia::Unexpected(t.error());
            prepared.first = *t;
        }
        if (op.last) {
            auto t = context.target(*op.last, "last", Selector::MEASURE);
            if (!t) return loia::Unexpected(t.error());
            prepared.last = *t;
        }
        return prepared;
    }

    if (op.mode == LockSystems::Mode::EXPLICIT) {
        if (op.groups.empty()) return invalid("explicit mode requires at least one measure group");
        if (op.first || op.last) return invalid("first and last bounds are not accepted in explicit mode");
        prepared.explicit_groups.reserve(op.groups.size());
        for (const auto &group : op.groups) {
            auto g_first = context.target(group.first, "first", Selector::MEASURE);
            if (!g_first) return loia::Unexpected(g_first.error());
            auto g_last = context.target(group.last, "last", Selector::MEASURE);
            if (!g_last) return loia::Unexpected(g_last.error());
            if (g_first->object && !g_first->object->is_measure()) return invalid("group start must be a measure");
            if (g_last->object && !g_last->object->is_measure()) return invalid("group end must be a measure");
            prepared.explicit_groups.emplace_back(*g_first, *g_last);
        }
        return prepared;
    }

    if (!op.groups.empty()) return invalid("groups are only accepted in explicit mode");
    if (op.first) {
        auto t = context.target(*op.first, "first", Selector::MEASURE);
        if (!t) return loia::Unexpected(t.error());
        prepared.first = *t;
    }
    if (op.last) {
        auto t = context.target(*op.last, "last", Selector::MEASURE);
        if (!t) return loia::Unexpected(t.error());
        prepared.last = *t;
    }
    return prepared;
}

Result<loia::Vec<loia::Pair<const Measure *, const Measure *>>>
resolve_lock_groups(DocumentRead document, const Score &score, TargetContext &context, const PreparedLockGroups &prepared) {
    if (prepared.mode == LockSystems::Mode::EXPLICIT) {
        engrave::score::LayoutReadBarrier barrier;
        loia::Vec<loia::Pair<const Measure *, const Measure *>> groups;
        groups.reserve(prepared.explicit_groups.size());
        for (const auto &[g_first, g_last] : prepared.explicit_groups) {
            auto start_m = resolve_measure_ref(context, g_first, score);
            if (!start_m) return loia::Unexpected(start_m.error());
            auto end_m = resolve_measure_ref(context, g_last, score);
            if (!end_m) return loia::Unexpected(end_m.error());
            if ((*end_m)->is_before(*start_m)) return invalid("a lock group ends before it starts");
            groups.emplace_back(*start_m, *end_m);
        }
        loia::sort(groups.begin(), groups.end(), [](const auto &a, const auto &b) noexcept { return a.first->is_before(b.first); });
        for (loia::usize i = 1; i < groups.size(); ++i) {
            if (!groups[i - 1].second->is_before(groups[i].first)) {
                return invalid("requested system lock groups must not overlap");
            }
        }
        return groups;
    }

    // CURRENT_LAYOUT: explicit geometry operation — ensure layout before reading systems.
    auto bounds = resolve_bounds(score, context, prepared.first, prepared.last);
    if (!bounds) return loia::Unexpected(bounds.error());
    if (auto laid_out = document.ensure_layout(score); !laid_out) return loia::Unexpected(laid_out.error());
    return current_layout_groups(score, bounds->first, bounds->second);
}

} // namespace

Result<loia::Vec<LockConflict>> preview_lock_systems(DocumentRead document, const LockSystems &op) {
    TargetContext context(document.master);
    auto prepared = prepare_lock_request(context, op);
    if (!prepared) return loia::Unexpected(prepared.error());
    auto selected = context.score(prepared->selection);
    if (!selected) return loia::Unexpected(selected.error());
    const Score &score = **selected;

    if (prepared->unlock) {
        engrave::score::LayoutReadBarrier barrier;
        auto bounds = resolve_bounds(score, context, prepared->first, prepared->last);
        if (!bounds) return loia::Unexpected(bounds.error());
        return loia::Vec<LockConflict>{};
    }

    auto groups = resolve_lock_groups(document, score, context, *prepared);
    if (!groups) return loia::Unexpected(groups.error());
    return collect_lock_conflicts(score, groups->as_span());
}

Result<Step> prepare(EditContext &context, const LockSystems &op) {
    auto prepared = prepare_lock_request(context, op);
    if (!prepared) return loia::Unexpected(prepared.error());

    return [prepared = loia::move(*prepared)](EditContext &ctx) -> Result<void> {
        auto selected = ctx.score(prepared.selection);
        if (!selected) return loia::Unexpected(selected.error());
        Score &score = **selected;

        if (prepared.unlock) {
            engrave::score::LayoutReadBarrier barrier;
            auto bounds = resolve_bounds(score, ctx, prepared.first, prepared.last);
            if (!bounds) return loia::Unexpected(bounds.error());
            if (!bounds->first || !bounds->second) return {};
            const auto locks = score.system_locks()->all_locks();
            for (const auto &lock : locks) {
                if (!lock.start_mb() || !lock.end_mb()) continue;
                if (lock.start_mb()->is_before_or_equal(bounds->second) && lock.end_mb()->is_after_or_equal(bounds->first)) {
                    EditSystemLocks::remove_system_lock(lock);
                    if (score.mutation_session()->reject_after(engrave::score::RollbackPoint::UNLOCKED))
                        return fail(ErrorCode::EDIT_REJECTED, "rejected after unlock");
                }
            }
            return {};
        }

        auto *doc = ctx.document_state();
        if (!doc) return invalid("missing document state for system locking");
        auto groups = [&] {
            if (!score.dom_pool()->recorder || prepared.mode == LockSystems::Mode::EXPLICIT || doc->has_current_layout(score))
                return resolve_lock_groups(DocumentRead{*doc}, score, ctx, prepared);
            // Geometry produced from provisional source must not enter the committed store.
            using Store = engrave::score::rendering::score::LayoutDataStore;
            auto *committed = score.layout_data_store();
            score.capture_hot_header();
            Store scratch(score);
            score.bind_layout_data_store(&scratch);
            auto result = resolve_lock_groups(DocumentRead{*doc}, score, ctx, prepared);
            scratch.detach_score();
            score.bind_layout_data_store(committed);
            return result;
        }();
        if (!groups) return loia::Unexpected(groups.error());

        engrave::score::LayoutReadBarrier barrier;
        auto conflicts = collect_lock_conflicts(score, groups->as_span());
        if (!conflicts.empty() && !prepared.accept_conflicts) {
            Error error;
            error.code = ErrorCode::EDIT_REJECTED;
            error.message = loia::format("system locking found {} conflict(s); set accept_conflicts to proceed", conflicts.size());
            error.reason = Reason::LOCK_CONFLICT;
            error.at = conflicts.front().at;
            error.lock_conflicts = loia::move(conflicts);
            return loia::Unexpected(loia::move(error));
        }

        // Remove overlapping existing locks before adding new locks to keep RangeLocks disjoint.
        const auto existing = score.system_locks()->all_locks();
        for (const auto &lock : existing) {
            if (!lock.start_mb() || !lock.end_mb()) continue;
            const bool overlaps = loia::any_of(groups->begin(), groups->end(), [&](const auto &g) {
                return lock.start_mb()->is_before_or_equal(g.second) && lock.end_mb()->is_after_or_equal(g.first);
            });
            if (overlaps) EditSystemLocks::remove_system_lock(lock);
        }

        for (const auto &[start_m, end_m] : *groups) {
            Measure *mut_start = score.resolve(engrave::score::MeasureId{start_m->dom_id()});
            Measure *mut_end = score.resolve(engrave::score::MeasureId{end_m->dom_id()});
            if (!mut_start || !mut_end || !EditSystemLocks::add_system_lock(RangeLock(mut_start, mut_end)) ||
                score.mutation_session()->reject_after(engrave::score::RollbackPoint::LOCK_INSTALLED))
                return fail(ErrorCode::EDIT_REJECTED, "rejected during system locking");
        }
        return {};
    };
}

} // namespace engrave::api
