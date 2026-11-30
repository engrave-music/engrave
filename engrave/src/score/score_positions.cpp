// SPDX-License-Identifier: GPL-3.0-only
// Adapted from partitioncloud/webmscore web/importexport/positionjsonwriter.cpp.
// The pinned engine revision is the vendor/musescore submodule (docs/dev/fork.md).
#include "score_positions.h"

#include <cmath>
#include <limits>
#include <stdexcept>

#include <base/algo.h>
#include <base/vec.h>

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

int checked_int(double value) {
    if (!std::isfinite(value) || value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
        throw std::runtime_error("Position value exceeds supported integer range");
    return static_cast<int>(value);
}

System *layout_system(Measure *measure) {
    if (!measure || !measure->system() || !measure->system()->page())
        throw std::runtime_error("Score must be laid out before exporting positions");
    return measure->system();
}
} // namespace

base::Optional<base::Pair<double, double>> visit_score_positions(mu::engraving::Score *score, bool segments, const PositionVisitor &visitor,
                                                                 bool resolve_ids, base::usize element_count) {
    if (!score || !score->master_score() || score->pages().empty() || !score->pages().front())
        throw std::invalid_argument("A laid-out score with pages is required");

    // Cache once: repeated access can rebuild the list after upstream tie cleanup.
    // Explicit expansion leaves the master score's playback preference unchanged.
    const RepeatList &repeats = score->repeat_list(true);

    struct IdEntry {
        const void *item;
        base::usize id;
    };

    base::Vec<IdEntry> ids;
    if (resolve_ids) ids.reserve(element_count);
    base::usize next_id = 0;
    const auto add_element = [&](const void *item, auto x, auto y, double width, double height, Page *page) {
        const auto id = checked_int(static_cast<double>(next_id++));
        const auto page_index = score->page_idx(page);
        if (page_index >= score->pages().size()) throw std::runtime_error("Layout page is not in score");
        if (!visitor.element(id, x, y, width, height, static_cast<int>(page_index))) return false;
        if (resolve_ids) ids.push_back({item, static_cast<base::usize>(id)});
        return true;
    };
    // Scale 1.0 preserves webmscore's raw layout units (1200 DPI), independent of PNG DPI.
    if (segments) {
        auto *first = score->first_measure_mm();
        while (first && !first->first(SegmentType::CHORD_REST)) first = first->next_measure_mm();
        for (auto *segment = first ? first->first(SegmentType::CHORD_REST) : nullptr; segment;
             segment = segment->next1_mm(SegmentType::CHORD_REST)) {
            auto *system = layout_system(segment->measure());
            double width = 0;
            for (base::usize track = 0; track < score->nstaves() * ::mu::engraving::voices; ++track) {
                auto *item = segment->element(static_cast<int>(track));
                // The pinned writer checks the obsolete item->bbox(), which is empty.
                if (item) {
                    const auto &box = item->ldata()->bbox(LdAccess::MAYBE_NOTINITED);
                    if (box.is_valid()) width = base::max(width, box.width());
                }
            }
            // Preserve upstream truncation specifically for segment x/y coordinates.
            if (!add_element(segment, checked_int(segment->page_pos().x()), checked_int(segment->page_pos().y()), width, system->height(),
                             system->page()))
                return base::nullopt;
        }
    } else {
        for (auto *measure = score->first_measure_mm(); measure; measure = measure->next_measure_mm()) {
            auto *system = layout_system(measure);
            if (!add_element(measure, measure->page_pos().x(), system->page_pos().y(), measure->ldata()->bbox().width(), system->height(),
                             system->page()))
                return base::nullopt;
        }
    }

    if (resolve_ids) {
        base::sort(ids.begin(), ids.end(), [](const IdEntry &a, const IdEntry &b) { return base::Less{}(a.item, b.item); });
    }
    const auto add_event = [&](const void *item, int tick) {
        int id = 0;
        if (resolve_ids) {
            const auto it =
                base::lower_bound(ids.begin(), ids.end(), item, [](const IdEntry &a, const void *b) { return base::Less{}(a.item, b); });
            if (it == ids.end() || it->item != item) throw std::runtime_error("Playback element has no layout position");
            id = static_cast<int>(it->id);
        }
        const auto time = checked_int(std::nearbyint(score->utick2utime(tick) * 1000.0));
        return visitor.event(id, time);
    };
    for (const auto *repeat : repeats) {
        if (repeat->len() <= 0) continue;
        const int end_tick = repeat->tick + repeat->len();
        const int offset = repeat->utick - repeat->tick;
        for (auto *measure = score->tick2measure_mm(Fraction::from_ticks(repeat->tick)); measure; measure = measure->next_measure_mm()) {
            if (segments) {
                for (auto *segment = measure->first(SegmentType::CHORD_REST); segment; segment = segment->next(SegmentType::CHORD_REST))
                    if (!add_event(segment, segment->tick().ticks() + offset)) return base::nullopt;
            } else {
                if (!add_event(measure, measure->tick().ticks() + offset)) return base::nullopt;
            }
            if (measure->end_tick().ticks() >= end_tick) break;
        }
    }
    const auto *page = score->pages().front();
    return base::Pair{page->width(), page->height()};
}

Json score_positions(mu::engraving::Score *score, bool segments) {
    Json elements = make_array();
    Json events = make_array();

    const auto [width, height] = *visit_score_positions(
        score, segments,
        {[&](int id, double x, double y, double width, double height, int page) {
             if (segments) {
                 array_push(elements, sorted_json_obj({{"id", id},
                                                       {"x", static_cast<int>(x)},
                                                       {"y", static_cast<int>(y)},
                                                       {"sx", width},
                                                       {"sy", height},
                                                       {"page", page}}));
             } else {
                 array_push(elements, sorted_json_obj({{"id", id}, {"x", x}, {"y", y}, {"sx", width}, {"sy", height}, {"page", page}}));
             }
             return true;
         },
         [&](int id, int time) {
             array_push(events, sorted_json_obj({{"elid", id}, {"position", time}}));
             return true;
         }},
        true);
    Json result = make_sorted_object();
    result["pageSize"] = sorted_json_obj({{"width", width}, {"height", height}});
    result["elements"] = base::move(elements);
    result["events"] = base::move(events);
    return result;
}
} // namespace music
