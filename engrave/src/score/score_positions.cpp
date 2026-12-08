// SPDX-License-Identifier: GPL-3.0-only
// Adapted from partitioncloud/webmscore web/importexport/positionjsonwriter.cpp.
// The pinned engine revision is the vendor/musescore submodule (docs/dev/fork.md).
#include "score_positions.h"

#include <loia/algo.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/try.h>
#include <loia/vec.h>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/page.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/system.h"

namespace music {
namespace {
using namespace mu::engraving;

engrave::Result<int> checked_int(double value) {
    if (!loia::is_finite(value) || value < loia::min_value<int>() || value > loia::max_value<int>()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Position value exceeds supported integer range"});
    }
    return static_cast<int>(value);
}

engrave::Result<System *> layout_system(Measure *measure) {
    if (!measure || !measure->system() || !measure->system()->page()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Score must be laid out before exporting positions"});
    }
    return measure->system();
}
} // namespace

engrave::Result<loia::Optional<loia::Pair<double, double>>> visit_score_positions(mu::engraving::Score *score, bool segments,
                                                                                  const PositionVisitor &visitor, bool resolve_ids,
                                                                                  loia::usize element_count) {
    if (!score || !score->master_score() || score->pages().empty() || !score->pages().front()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "A laid-out score with pages is required"});
    }

    // Cache once: repeated access can rebuild the list after upstream tie cleanup.
    // Explicit expansion leaves the master score's playback preference unchanged.
    const RepeatList &repeats = score->repeat_list(true);

    struct IdEntry {
        const void *item;
        loia::usize id;
    };

    loia::Vec<IdEntry> ids;
    if (resolve_ids) ids.reserve(element_count);
    loia::usize next_id = 0;
    const auto add_element = [&](const void *item, auto x, auto y, double width, double height, Page *page) -> engrave::Result<bool> {
        LOIA_TRY_LET(const int id, checked_int(static_cast<double>(next_id++)));
        const auto page_index = score->page_idx(page);
        if (page_index >= score->pages().size()) {
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Layout page is not in score"});
        }
        if (!visitor.element(id, x, y, width, height, static_cast<int>(page_index))) return false;
        if (resolve_ids) ids.push_back({item, static_cast<loia::usize>(id)});
        return true;
    };
    // Scale 1.0 preserves webmscore's raw layout units (1200 DPI), independent of PNG DPI.
    if (segments) {
        auto *first = score->first_measure_mm();
        while (first && !first->first(SegmentType::CHORD_REST)) first = first->next_measure_mm();
        for (auto *segment = first ? first->first(SegmentType::CHORD_REST) : nullptr; segment;
             segment = segment->next1_mm(SegmentType::CHORD_REST)) {
            LOIA_TRY_LET(auto *system, layout_system(segment->measure()));
            double width = 0;
            for (loia::usize track = 0; track < score->nstaves() * ::mu::engraving::voices; ++track) {
                auto *item = segment->element(static_cast<int>(track));
                // The pinned writer checks the obsolete item->bbox(), which is empty.
                if (item) {
                    const auto &box = item->ldata()->bbox(LdAccess::MAYBE_NOTINITED);
                    if (box.is_valid()) width = loia::max(width, box.width());
                }
            }
            // Preserve upstream truncation specifically for segment x/y coordinates.
            LOIA_TRY_LET(const int seg_x, checked_int(segment->page_pos().x()));
            LOIA_TRY_LET(const int seg_y, checked_int(segment->page_pos().y()));
            LOIA_TRY_LET(const bool cont, add_element(segment, seg_x, seg_y, width, system->height(), system->page()));
            if (!cont) return loia::Optional<loia::Pair<double, double>>(loia::nullopt);
        }
    } else {
        for (auto *measure = score->first_measure_mm(); measure; measure = measure->next_measure_mm()) {
            LOIA_TRY_LET(auto *system, layout_system(measure));
            LOIA_TRY_LET(const bool cont, add_element(measure, measure->page_pos().x(), system->page_pos().y(),
                                                      measure->ldata()->bbox().width(), system->height(), system->page()));
            if (!cont) return loia::Optional<loia::Pair<double, double>>(loia::nullopt);
        }
    }

    if (resolve_ids) {
        loia::sort(ids.begin(), ids.end(), [](const IdEntry &a, const IdEntry &b) noexcept { return loia::Less{}(a.item, b.item); });
    }
    const auto add_event = [&](const void *item, int tick) -> engrave::Result<bool> {
        int id = 0;
        if (resolve_ids) {
            const auto it = loia::lower_bound(ids.begin(), ids.end(), item,
                                              [](const IdEntry &a, const void *b) noexcept { return loia::Less{}(a.item, b); });
            if (it == ids.end() || it->item != item) {
                return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Playback element has no layout position"});
            }
            id = static_cast<int>(it->id);
        }
        LOIA_TRY_LET(const int time, checked_int(loia::nearbyint(score->utick2utime(tick) * 1000.0)));
        return visitor.event(id, time);
    };
    for (const auto *repeat : repeats) {
        if (repeat->len() <= 0) continue;
        const int end_tick = repeat->tick + repeat->len();
        const int offset = repeat->utick - repeat->tick;
        for (auto *measure = score->tick2measure_mm(Fraction::from_ticks(repeat->tick)); measure; measure = measure->next_measure_mm()) {
            if (segments) {
                for (auto *segment = measure->first(SegmentType::CHORD_REST); segment; segment = segment->next(SegmentType::CHORD_REST)) {
                    LOIA_TRY_LET(const bool cont, add_event(segment, segment->tick().ticks() + offset));
                    if (!cont) return loia::Optional<loia::Pair<double, double>>(loia::nullopt);
                }
            } else {
                LOIA_TRY_LET(const bool cont, add_event(measure, measure->tick().ticks() + offset));
                if (!cont) return loia::Optional<loia::Pair<double, double>>(loia::nullopt);
            }
            if (measure->end_tick().ticks() >= end_tick) break;
        }
    }
    const auto *page = score->pages().front();
    return loia::Optional<loia::Pair<double, double>>(loia::Pair{page->width(), page->height()});
}

engrave::Result<Json> score_positions(mu::engraving::Score *score, bool segments) {
    loia::JsonArray elements;
    loia::JsonArray events;

    LOIA_TRY_LET(const auto page_size,
                 visit_score_positions(score, segments,
                                       {[&](int id, double x, double y, double width, double height, int page) {
                                            if (segments) {
                                                elements.push_back(sorted_json_obj({{"id", id},
                                                                                    {"x", static_cast<int>(x)},
                                                                                    {"y", static_cast<int>(y)},
                                                                                    {"sx", width},
                                                                                    {"sy", height},
                                                                                    {"page", page}}));
                                            } else {
                                                elements.push_back(sorted_json_obj(
                                                    {{"id", id}, {"x", x}, {"y", y}, {"sx", width}, {"sy", height}, {"page", page}}));
                                            }
                                            return true;
                                        },
                                        [&](int id, int time) {
                                            events.push_back(sorted_json_obj({{"elid", id}, {"position", time}}));
                                            return true;
                                        }},
                                       true));
    if (!page_size) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Score positions traversal stopped unexpectedly"});
    }
    const auto [width, height] = *page_size;
    loia::JsonObject result = loia::JsonObject::sorted();
    result.set("pageSize", sorted_json_obj({{"width", width}, {"height", height}}));
    result.set("elements", loia::move(elements));
    result.set("events", loia::move(events));
    return Json(loia::move(result));
}
} // namespace music
