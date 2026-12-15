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

module;

#include "engrave/base/macros/global.h"

module engrave.io.mnx;

import :internal;
import loia;
import engrave.base;
import engrave.score.dom;

using namespace engrave::score;

namespace engrave::io::mnx {

MnxExporter::MnxExporter(const engrave::score::Score *s, bool export_beams, bool export_rest_positions)
    : score_(s), export_beams_(export_beams), export_rest_positions_(export_rest_positions) {
    if (s) last_export_id_ = s->master_score()->eid_register()->max_sequential_val();
    root_.mnx.version = model::schema_version;
}

MnxExporter::~MnxExporter() = default;

EID MnxExporter::get_or_assign_eid(const EngravingObject *item) {
    if (const EID eid = item->eid(); eid.is_valid()) return eid;
    if (auto it = export_ids_.find(item); it != export_ids_.end()) return it->second;

    // Keep references stable across export passes without enrolling objects in the score.
    const auto *registry = score_->master_score()->eid_register();
    EID eid = EID::new_unique_sequential(last_export_id_);
    while (!eid.is_valid() || registry->item_from_eid(eid)) eid = EID::new_unique_sequential(last_export_id_);
    export_ids_.emplace(item, eid);
    return eid;
}

loia::String MnxExporter::eid_to_string(const EID &eid) {
    char buf[EID::max_str_size];
    const char *last = eid.to_chars(buf, buf + sizeof(buf));
    return loia::String(buf, static_cast<loia::usize>(last - buf));
}

model::Event *MnxExporter::mnx_event_from_cr(const engrave::score::ChordRest *cr) {
    const auto it = cr_to_mnx_event_.find(cr);
    if (it == cr_to_mnx_event_.end()) {
        return nullptr;
    }
    const auto event = events_by_id_.find(it->second);
    return event == events_by_id_.end() ? nullptr : event->second;
}

loia::usize MnxExporter::mnx_measure_index_from_measure(const engrave::score::Measure *measure) const {
    IF_ASSERT_FAILED(measure) { loia::panic("Measure is null while resolving MNX measure index."); }
    const loia::usize result = engrave::base::value(meas_to_mnx_meas_, measure, engrave::base::nidx);
    IF_ASSERT_FAILED(result != engrave::base::nidx) { loia::panic("Measure is not mapped to an MNX measure index."); }
    return result;
}

loia::Pair<loia::usize, int> MnxExporter::mnx_part_staff_from_staff_idx(engrave::score::staff_idx_t staff_idx) const {
    const auto it = staff_to_part_staff_.find(staff_idx);
    IF_ASSERT_FAILED(it != staff_to_part_staff_.end()) { loia::panic("Staff index is not mapped to an MNX part/staff."); }
    return it->second;
}

model::Fermata MnxExporter::mnx_fermata_from_fermata(const Fermata *fermata) {
    model::Fermata result;
    set_unless_default(result.duration, to_mnx_fermata_duration(fermata->fermata_type()), model::FermataDuration::AUTO);
    set_unless_default(result.symbol, to_mnx_fermata_symbol(fermata->sym_id()), model::FermataSymbol::NORMAL);
    set_unless_default(result.orient, to_mnx_orientation(fermata->placement()), model::Orientation::AUTO);
    return result;
}

loia::Optional<MnxChordTargetPosition> MnxExporter::mnx_chord_target_position(const Chord *chord, const Measure *measure) {
    IF_ASSERT_FAILED(chord && measure) { return loia::nullopt; }

    auto position_from_tick = [measure](const Fraction &tick) {
        return MnxChordTargetPosition{to_mnx_fraction((tick - measure->tick()).reduced()), loia::nullopt};
    };

    if (!chord->is_grace()) {
        MnxChordTargetPosition position = position_from_tick(chord->tick());
        if (!chord->grace_notes().empty()) {
            position.grace_index = 0;
        }
        return position;
    }

    EngravingObject *parent = chord->ownership_parent();
    if (!parent || !parent->is_chord()) {
        LOGW() << "Skipping grace-note target with missing main chord.";
        return loia::nullopt;
    }

    const Chord *main_chord = to_chord(parent);
    const auto grace_notes = chord->is_grace_after() ? main_chord->grace_notes_after() : main_chord->grace_notes_before();
    loia::Optional<loia::usize> grace_index;
    for (loia::usize i = 0; i < grace_notes.size(); ++i) {
        if (grace_notes[i] == chord) {
            grace_index = i;
            break;
        }
    }
    if (!grace_index) {
        LOGW() << "Skipping grace-note target whose grace index could not be resolved.";
        return loia::nullopt;
    }

    MnxChordTargetPosition position =
        position_from_tick(chord->is_grace_after() ? main_chord->tick() + main_chord->ticks() : main_chord->tick());
    position.grace_index = static_cast<unsigned>(grace_notes.size() - *grace_index);
    return position;
}

loia::Expected<void, loia::String> MnxExporter::export_mnx() {
    LOGI() << "MNX export started: schema version=" << root_.mnx.version;
    if (export_beams_) {
        ensure(root_.mnx.support).use_beams = true;
    }

    create_global();
    if (!create_parts()) {
        return loia::Unexpected(
            loia::String("MNX export skipped because the score contains no exportable parts. (Tablature is not supported yet)."));
    }
    create_layout(exported_staves_, "full-score");
    /// @todo Creation of all layouts and scores, including excerpts. (Deferred to a future dev cycle.)
    return {};
}
} // namespace engrave::io::mnx
