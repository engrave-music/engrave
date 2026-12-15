module;
#include "engrave/base/macros/global.h"

module engrave.engraving.dom;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.rendering;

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

namespace engrave::score {
loia::String dump(const SharedTrackMap &map) {
    loia::String out;
    loia::format_to(out, "SharedTrackMap size: {} {{", map.size());
    for (auto it = map.begin(); it != map.end(); ++it) {
        if (it != map.begin()) {
            out += ", ";
        }
        loia::format_to(out, "{}: {}", it->first, it->second);
    }
    out += "}";
    return out;
}

SharedPart::SharedPart(Score *score) : Part(score, ElementType::SHARED_PART) {}

loia::Vec<Part *> SharedPart::origin_parts() const {
    loia::Vec<Part *> result;
    result.reserve(origin_parts_.size());
    for (PartId id : origin_parts_) {
        if (Part *p = resolve(id)) {
            result.push_back(p);
        }
    }
    return result;
}

void SharedPart::add_origin_part(Part *p, loia::usize position) {
    const PartId p_id = EngravingObject::dom_handle(p);
    DO_ASSERT(p && p->type() == ElementType::PART && !engrave::base::contains(origin_parts_, p_id));

    const auto &part_ids = score()->part_ids();
    if (position != engrave::base::nidx) {
        origin_parts_.insert(origin_parts_.begin() + loia::min(position, origin_parts_.size()), p_id);
    } else if (engrave::base::contains(part_ids, p_id)) {
        loia::HashMap<PartId, loia::usize> order;
        for (loia::usize i = 0; i < part_ids.size(); ++i) {
            order[part_ids[i]] = i;
        }

        auto it = loia::lower_bound(origin_parts_.begin(), origin_parts_.end(), p_id, [&order](PartId part1, PartId part2) noexcept {
            const auto it1 = order.find(part1);
            const auto it2 = order.find(part2);
            const loia::usize o1 = it1 != order.end() ? it1->second : engrave::base::nidx;
            const loia::usize o2 = it2 != order.end() ? it2->second : engrave::base::nidx;
            return o1 < o2;
        });

        origin_parts_.insert(it, p_id);
    } else {
        // Can happen while reading files as p has not been added to the score yet
        origin_parts_.push_back(p_id);
    }

    p->set_shared_part(this);

    compute_is_same_instruments();
}

void SharedPart::remove_origin_part(Part *p) {
    DO_ASSERT(engrave::base::remove(origin_parts_, EngravingObject::dom_handle(p)));

    p->set_shared_part(nullptr);

    compute_is_same_instruments();
}

Part *SharedPart::mapped_origin_part(track_idx_t shared_track, const Fraction &tick) const {
    const SharedTrackMap &track_map = track_map_at_tick(tick.negative() ? Fraction(0, 1) : tick);

    track_idx_t origin_track = engrave::base::key(track_map, shared_track, engrave::base::nidx);

    const Staff *origin_staff = origin_track != engrave::base::nidx ? score()->staff(track2staff(origin_track)) : nullptr;
    return origin_staff ? origin_staff->part() : nullptr;
}

const Part *SharedPart::origin_part_impl(track_idx_t shared_track, const Fraction &tick) const {
    if (shared_track != engrave::base::nidx) {
        if (const Part *p = mapped_origin_part(shared_track, tick)) {
            return p;
        }
    }

    const loia::Vec<Part *> origins = origin_parts();
    return origins.empty() ? this : origins.front();
}

Part *SharedPart::origin_part_for_staff(staff_idx_t shared_staff_idx, const Fraction &tick) const {
    return mapped_origin_part(staff2track(shared_staff_idx, 0), tick);
}

const SharedTrackMap &SharedPart::track_map_at_tick(const Fraction &tick) const {
    static const SharedTrackMap empty;
    const auto *state = rendered_state_at_tick(loia::max(tick, Fraction(0, 1)));
    return state ? state->shared_track_map : empty;
}

const RenderedStaveSharingStates &SharedPart::rendered_states() const {
    static const RenderedStaveSharingStates empty;
    const auto *store = score()->layout_data_store();
    if (!store) return empty;
    const auto &by_part = store->score_output().stave_sharing_states;
    const auto found = by_part.find(this);
    return found == by_part.end() ? empty : found->second;
}

const RenderedStaveSharingState *SharedPart::rendered_state_at_tick(const Fraction &tick) const {
    const auto &states = rendered_states();
    auto next = states.upper_bound(tick);
    if (next == states.begin()) return nullptr;
    --next;
    return &next->second;
}

void SharedPart::set_rendered_state(const Fraction &tick, RenderedStaveSharingState state) {
    auto &states = score()->renderer()->layout_data_store(*score()).score_output().stave_sharing_states[this];
    states.insert_or_assign(tick, loia::move(state));
}

void SharedPart::remove_rendered_states(const Fraction &start_tick, const Fraction &end_tick) {
    auto &states = score()->renderer()->layout_data_store(*score()).score_output().stave_sharing_states[this];
    states.erase(states.lower_bound(start_tick), states.lower_bound(end_tick));
}

const AuthoredStaveSharingState *SharedPart::exact_authored_state(const Fraction &tick) const {
    const auto it = loia::lower_bound(authored_states_.begin(), authored_states_.end(), tick,
                                      [](const auto &entry, const Fraction &t) noexcept { return entry.first < t; });
    return it != authored_states_.end() && it->first == tick ? &it->second : nullptr;
}

void SharedPart::set_authored_state(const Fraction &tick, AuthoredStaveSharingState state) {
    const auto it = loia::lower_bound(authored_states_.begin(), authored_states_.end(), tick,
                                      [](const auto &entry, const Fraction &t) noexcept { return entry.first < t; });
    if (it != authored_states_.end() && it->first == tick) {
        it->second = loia::move(state);
    } else {
        authored_states_.insert(it, {tick, loia::move(state)});
    }
}

void SharedPart::remove_authored_state(const Fraction &tick) {
    const auto it = loia::lower_bound(authored_states_.begin(), authored_states_.end(), tick,
                                      [](const auto &entry, const Fraction &t) noexcept { return entry.first < t; });
    if (it != authored_states_.end() && it->first == tick) authored_states_.erase(it);
}

void SharedPart::insert_time_shared(const Fraction &tick, const Fraction &len) {
    const auto first = loia::lower_bound(authored_states_.begin(), authored_states_.end(), tick,
                                         [](const auto &entry, const Fraction &t) noexcept { return entry.first < t; });
    auto shift_from = first;
    if (len.negative()) {
        const auto last = loia::lower_bound(authored_states_.begin(), authored_states_.end(), tick - len,
                                            [](const auto &entry, const Fraction &t) noexcept { return entry.first < t; });
        shift_from = authored_states_.erase(first, last);
    }
    for (auto it = shift_from; it != authored_states_.end(); ++it) it->first += len;
}

bool SharedPart::is_same_instruments_at_tick(const Fraction &tick) {
    const loia::Vec<Part *> origins = origin_parts();
    if (origins.empty()) {
        return false;
    }

    const Instrument *instr = origins.front()->instrument(tick);
    for (Part *p : origins) {
        if (p->instrument(tick)->id() != instr->id()) {
            return false;
        }
    }

    return true;
}

void SharedPart::compute_is_same_instruments() { is_same_instruments_ = is_same_instruments_at_tick(Fraction(0, 1)); }

loia::String SharedPart::part_name_impl() const {
    const Instrument *i = instrument();
    loia::String full_name = plain_part_name(i);

    const loia::String &transp = i->transposition();
    if (!transp.empty()) {
        full_name.append(" in ");
        full_name.append(transp);
    }

    int first_number = 10000;
    int last_number = 0;

    for (const Part *origin_part : origin_parts()) {
        int number = origin_part->instrument()->number();
        first_number = loia::min(first_number, number);
        last_number = loia::max(last_number, number);
    }

    if (first_number == last_number) {
        return full_name;
    }

    full_name += " " + engrave::base::text_ops::number(first_number) + "-" + engrave::base::text_ops::number(last_number);

    return full_name;
}

PropertyValue SharedPart::get_property_impl(Pid pid) const {
    switch (pid) {
        case Pid::SHARED_PART_ENABLED: return enabled_;
        default: return Part::get_property_impl(pid);
    }
}

PropertyValue SharedPart::property_default_impl(Pid pid) const {
    switch (pid) {
        case Pid::SHARED_PART_ENABLED: return true;
        default: return Part::property_default_impl(pid);
    }
}

bool SharedPart::set_property_impl(Pid pid, const PropertyValue &v) {
    switch (pid) {
        case Pid::SHARED_PART_ENABLED: enabled_ = v.to_bool(); break;
        default: return Part::set_property_impl(pid, v);
    }

    score()->set_layout_all();
    return true;
}

bool SharedPart::enabled() const { return enabled_ && style().style_b(Sid::ENABLE_STAVE_SHARING); }

bool SharedPart::show_impl() const { return show_ && enabled(); }
} // namespace engrave::score
