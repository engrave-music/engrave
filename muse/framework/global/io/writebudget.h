// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/types.h>

namespace muse::io {

// Scoped to one owner-thread capture. The working counter is cumulative and
// deliberately conservative; a stopped budget never invokes a callback again.
struct WriteBudget {
    enum class Failure { NONE, LIMIT, CANCELLED };
    loia::Optional<loia::u64> output;
    loia::Optional<loia::u64> working;
    loia::Optional<loia::u64> archive_entry;
    loia::u64 archive_written = 0;
    loia::Optional<loia::FnRef<bool() const>> cancelled = loia::nullopt;
    loia::u64 charged = 0;
    Failure failure = Failure::NONE;

    bool ok() const noexcept { return failure == Failure::NONE; }

    bool failed() const noexcept { return failure != Failure::NONE; }

    void fail(Failure reason) noexcept {
        if (failure == Failure::NONE && reason != Failure::NONE) {
            failure = reason;
        }
    }

    bool poll() {
        if (failure != Failure::NONE) return false;
        if (cancelled && (*cancelled)()) failure = Failure::CANCELLED;
        return failure == Failure::NONE;
    }

    bool charge(loia::u64 bytes) {
        if (!poll()) return false;
        if (working && (charged > *working || bytes > *working - charged)) {
            failure = Failure::LIMIT;
            return false;
        }
        if (working) charged += bytes;
        return true;
    }

    bool output_size(loia::u64 bytes) {
        if (!poll()) return false;
        if (output && bytes > *output) {
            failure = Failure::LIMIT;
            return false;
        }
        return true;
    }

    bool entry_size(loia::u64 bytes) {
        if (archive_entry && (bytes > *archive_entry || (output && (archive_written > *output || bytes > *output - archive_written)))) {
            if (failure == Failure::NONE) failure = Failure::LIMIT;
            return false;
        }
        return failure == Failure::NONE;
    }
};

inline thread_local WriteBudget *active_write_budget = nullptr;

struct WriteBudgetScope {
    explicit WriteBudgetScope(WriteBudget &budget) : previous(active_write_budget) { active_write_budget = &budget; }

    ~WriteBudgetScope() { active_write_budget = previous; }

    WriteBudgetScope(const WriteBudgetScope &) = delete;
    WriteBudgetScope &operator=(const WriteBudgetScope &) = delete;
    WriteBudget *previous;
};

// Thrown only from the normal writer body, never from a cleanup flush.
struct WriteBudgetStop {};

} // namespace muse::io
