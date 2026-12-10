/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/box.h>
#include <loia/optional.h>

namespace mu::engraving {
struct MasterScore;

struct ScoreCheckpoint {
    struct Data;

    ScoreCheckpoint() noexcept;
    ScoreCheckpoint(ScoreCheckpoint &&) noexcept;
    ScoreCheckpoint &operator=(ScoreCheckpoint &&) noexcept;
    ~ScoreCheckpoint() noexcept;

    ScoreCheckpoint(const ScoreCheckpoint &) = delete;
    ScoreCheckpoint &operator=(const ScoreCheckpoint &) = delete;

    inline explicit operator bool() const noexcept { return data_.has_value(); }

    static ScoreCheckpoint capture(MasterScore &master);
    void rollback(MasterScore &master) &&;

private:
    explicit ScoreCheckpoint(loia::Box<Data> data) noexcept;

    loia::Optional<loia::Box<Data>> data_;
};

} // namespace mu::engraving
