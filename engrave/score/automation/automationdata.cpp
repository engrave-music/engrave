module engrave.score.types.automation;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

using namespace engrave::score;

static const AutomationCurve empty_curve;

const AutomationCurveMap &AutomationData::curves() const { return curve_map_; }

const AutomationCurve &AutomationData::curve(const AutomationCurveKey &key) const {
    auto curve_it = curve_map_.find(key);
    if (curve_it == curve_map_.end()) {
        return ::empty_curve;
    }

    return curve_it->second;
}

bool AutomationData::is_empty() const { return curve_map_.empty(); }

void AutomationData::set_curves(AutomationCurveMap curves) { curve_map_ = loia::move(curves); }

void AutomationData::replace_curves(AutomationCurveMap curves) {
    if (curve_map_.empty() && !curves.empty()) {
        curve_map_ = loia::move(curves);
        return;
    }

    for (auto &[key, new_curve] : curves) {
        const auto old_it = curve_map_.find(key);
        const bool existed = old_it != curve_map_.end();

        if (new_curve.empty()) {
            if (existed) {
                curve_map_.erase(old_it);
            }
        } else if (existed) {
            old_it->second = loia::move(new_curve);
        } else {
            curve_map_.emplace(key, loia::move(new_curve));
        }
    }
}

void AutomationData::edit_points(const AutomationCurveKey &key, const AutomationPointEdits &edits) {
    if (edits.empty()) {
        return;
    }

    const auto curve_it = curve_map_.try_emplace(key).first;
    AutomationCurve &curve = curve_it->second;

    for (const auto &edit : edits) {
        if (loia::holds_alternative<AutomationPointEdit::ErasePoint>(edit.change)) {
            curve.erase(edit.tick);
            continue;
        }

        const auto *move = loia::get_if<AutomationPointEdit::MovePoint>(&edit.change);
        if (move && move->from != edit.tick) {
            curve.erase(move->from);
        }

        const AutomationPoint &point = move ? move->point : loia::get<AutomationPointEdit::SetPoint>(edit.change).point;

        auto point_it = curve.lower_bound(edit.tick);
        if (point_it != curve.end() && point_it->first == edit.tick) {
            point_it->second = point;
        } else {
            curve.emplace_hint(point_it, edit.tick, point);
        }
    }

    if (curve.empty()) {
        curve_map_.erase(curve_it);
    }
}
