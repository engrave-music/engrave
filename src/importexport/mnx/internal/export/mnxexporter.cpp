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
#include "mnxexporter.h"

#include <stdexcept>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/score.h"
#include "global/log.h"
#include "global/translation.h"
#include "internal/shared/mnxtypesconv.h"

using namespace mu::engraving;

namespace mu::iex::mnxio {

EID MnxExporter::get_or_assign_eid(EngravingObject *item) {
    EID eid = item->eid();
    if (!eid.is_valid()) {
        eid = item->assign_new_eid();
    }
    return eid;
}

loia::String MnxExporter::eid_to_string(const EID &eid) {
    char buf[EID::max_str_size];
    const char *last = eid.to_chars(buf, buf + sizeof(buf));
    return loia::String(buf, static_cast<loia::usize>(last - buf));
}

model::Event *MnxExporter::mnx_event_from_cr(const engraving::ChordRest *cr) {
    const auto it = cr_to_mnx_event_.find(cr);
    if (it == cr_to_mnx_event_.end()) {
        return nullptr;
    }
    const auto event = events_by_id_.find(it->second);
    return event == events_by_id_.end() ? nullptr : event->second;
}

loia::usize MnxExporter::mnx_measure_index_from_measure(const engraving::Measure *measure) const {
    IF_ASSERT_FAILED(measure) { throw std::logic_error("Measure is null while resolving MNX measure index."); }
    const loia::usize result = muse::value(meas_to_mnx_meas_, measure, muse::nidx);
    IF_ASSERT_FAILED(result != muse::nidx) { throw std::logic_error("Measure is not mapped to an MNX measure index."); }
    return result;
}

loia::Pair<loia::usize, int> MnxExporter::mnx_part_staff_from_staff_idx(engraving::staff_idx_t staff_idx) const {
    const auto it = staff_to_part_staff_.find(staff_idx);
    IF_ASSERT_FAILED(it != staff_to_part_staff_.end()) { throw std::logic_error("Staff index is not mapped to an MNX part/staff."); }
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

muse::Ret MnxExporter::export_mnx() {
    LOGI() << "MNX export started: schema version=" << root_.mnx.version;
    if (export_beams_) {
        ensure(root_.mnx.support).use_beams = true;
    }

    create_global();
    if (!create_parts()) {
        const String msg =
            muse::TranslatableString("importexport/mnx",
                                     "MNX export skipped because the score contains no exportable parts. (Tablature is not supported yet).")
                .str;
        return muse::make_ret(muse::Ret::Code::NOT_SUPPORTED, msg.to_std_string());
    }
    create_layout(exported_staves_, "full-score");
    /// @todo Creation of all layouts and scores, including excerpts. (Deferred to a future dev cycle.)
    return muse::make_ok();
}
} // namespace mu::iex::mnxio
