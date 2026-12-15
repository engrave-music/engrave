// SPDX-License-Identifier: GPL-3.0-only
// Test-only JSON positions builder adapted from partitioncloud/webmscore
// web/importexport/positionjsonwriter.cpp.

module;

#include <loia/macros/try.h>

module engrave.test_score;

import loia;
import engrave.score.dom;
import engrave.api.internal;
import engrave.test_json;

namespace engrave::runtime {

engrave::Result<Json> score_positions(engrave::score::Score *score, bool segments) {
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
} // namespace engrave::runtime
