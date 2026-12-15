// SPDX-License-Identifier: GPL-3.0-only
//
// Native excerpt selection helper, adapted from partitioncloud/webmscore
// (tag webmscore-4.7.5-1, web/score.cpp, MainScore::maybeUseExcerpt()).

module engrave.api.internal;

import loia;
import engrave.score.dom;

namespace engrave::runtime {
namespace {
using engrave::score::Excerpt;
using engrave::score::MasterScore;
using engrave::score::Score;
} // namespace

engrave::Result<Score *> select_score(MasterScore *score, int excerpt_id) {
    if (!score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "select_score: score is null"});
    }
    if (excerpt_id < -1) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "select_score: invalid excerpt id"});
    }
    if (excerpt_id == -1) return score;

    const auto &excerpts = score->excerpts();
    if (static_cast<loia::usize>(excerpt_id) >= excerpts.size()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::NOT_FOUND, "select_score: excerpt id is out of range"});
    }

    const Excerpt *excerpt = excerpts[static_cast<loia::usize>(excerpt_id)];
    if (!excerpt) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "select_score: null excerpt entry"});
    }
    if (excerpt->master_score() != score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "select_score: excerpt is not owned by the score"});
    }

    // The 4.7.5 loaders leave Excerpt::inited() false for excerpts read from a
    // file, so a usable excerpt score is the validation here; requiring
    // inited() would reject every existing loaded excerpt.
    Score *selected = excerpt->excerpt_score();
    if (!selected || selected->master_score() != score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "select_score: excerpt has no initialized score"});
    }

    return selected;
}
} // namespace engrave::runtime
