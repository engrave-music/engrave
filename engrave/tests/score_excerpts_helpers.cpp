// SPDX-License-Identifier: GPL-3.0-only
//
// Test-only native excerpt helpers, adapted from partitioncloud/webmscore
// (tag webmscore-4.7.5-1, commit 8ec6401a60deac5582403e6914595d12c384d9ae).

module engrave.test_score;

import loia;
import engrave.engraving.dom;

namespace engrave::runtime {
namespace {
using engrave::score::Excerpt;
using engrave::score::MasterScore;
using engrave::score::Part;
using engrave::score::Score;
} // namespace

engrave::Result<bool> generate_score_excerpts(MasterScore *score) {
    if (!score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "generate_score_excerpts: score is null"});
    }
    if (!score->excerpts().empty()) {
        return false;
    }

    // _generateExcerpts() documents that only visible parts get excerpts.
    loia::Vec<Part *> visible_parts;
    visible_parts.reserve(score->parts().size());
    for (Part *part : score->parts()) {
        if (part && part->is_visible()) {
            visible_parts.push_back(part);
        }
    }
    if (visible_parts.empty()) {
        return false;
    }

    // createExcerptsFromParts() hands back raw, unowned excerpts. Keep them
    // owned here until addExcerpt() transfers each one to the document.
    loia::Vec<Excerpt *> pending = Excerpt::create_excerpts_from_parts(visible_parts, score);
    loia::usize added_count = 0;
    auto rollback = loia::make_defer([&]() noexcept {
        // Entries before added_count were transferred to MasterScore, so
        // remove them before deleting. removeExcerpt() does not delete.
        // The entry in progress and all later entries are still owned here.
        for (loia::usize i = 0; i < pending.size(); ++i) {
            if (i < added_count) {
                score->remove_excerpt(pending[i]);
            }
            delete pending[i];
        }
    });
    for (; added_count < pending.size(); ++added_count) {
        Excerpt *excerpt = pending[added_count];
        if (!excerpt) {
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "createExcerptsFromParts returned a null excerpt"});
        }

        // initExcerpt() creates the excerpt score, enables
        // Sid::createMultiMeasureRests before Excerpt::createExcerpt()
        // lays it out, and marks the excerpt inited. addExcerpt() then
        // performs the single ownership transfer into the document.
        score->init_excerpt(excerpt);
        score->add_excerpt(excerpt);
    }
    rollback.dismiss();

    return !pending.empty();
}

engrave::Result<loia::Vec<ExcerptInfo>> list_score_excerpts(MasterScore *score) {
    if (!score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "list_score_excerpts: score is null"});
    }

    const auto &excerpts = score->excerpts();
    loia::Vec<ExcerptInfo> result;
    result.reserve(excerpts.size());
    for (loia::usize i = 0; i < excerpts.size(); ++i) {
        const Excerpt *excerpt = excerpts[i];
        if (!excerpt) {
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "list_score_excerpts: null excerpt entry"});
        }

        ExcerptInfo info;
        info.id = static_cast<int>(i);
        info.title = excerpt->name();
        info.part_ids.reserve(excerpt->parts().size());
        for (const Part *part : excerpt->parts()) {
            if (part) {
                info.part_ids.push_back(part->id().to_string());
            }
        }
        const Score *excerpt_score = excerpt->excerpt_score();
        info.pages = excerpt_score ? excerpt_score->npages() : 0;
        result.push_back(loia::move(info));
    }
    return result;
}
} // namespace engrave::runtime
