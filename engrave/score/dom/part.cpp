module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.io.mscx;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

namespace engrave::score {
const Fraction Part::main_instrument_tick = Fraction(-1, 1);
//---------------------------------------------------------
//   Part
//---------------------------------------------------------

Part::Part(Score *s, ElementType type) : EngravingObject(type, s) {
    show_ = true;
    soloist_ = false;
    set_instrument(loia::make_box<Instrument>());
    prefer_sharp_flat_ = PreferSharpFlat::AUTO;
}

Part::Part(TxCopyTag, const Part &other)
    : EngravingObject(other.type(), other),
      primary_instrument_(other.primary_instrument_ ?
                              loia::Optional<loia::Box<Instrument>>(loia::make_box<Instrument>(**other.primary_instrument_)) :
                              loia::nullopt),
      instruments_(other.instruments_), staves_(other.staves_), id_(other.id_), show_(other.show_), soloist_(other.soloist_),
      hide_when_empty_(other.hide_when_empty_), hide_staves_when_individually_empty_(other.hide_staves_when_individually_empty_),
      prefer_sharp_flat_(other.prefer_sharp_flat_), harp_diagrams_(other.harp_diagrams_), string_tunings_(other.string_tunings_),
      shared_part_(other.shared_part_) {}

Part::~Part() {
    const ObjectId self_id = dom_handle();
    const PartId self_part_id = dom_handle<Part>();
    for (StaffId sid : staves_) {
        if (Staff *s = resolve(sid)) {
            if (s->part_id() == self_part_id) s->set_part(nullptr);
            if (s->parent_id() == self_id) s->move_to_dummy();
        }
    }
    // A part is not an item, so nothing else unregisters its id. The register lives
    // on the master score, which outlives the part unless the whole document is
    // going away; a leftover entry would hand the id to whatever is allocated at the
    // same address next.
    MasterScore *master = score() ? score()->master_score() : nullptr;
    if (master && Score::is_alive(master)) {
        master->eid_register()->on_item_destroyed(this);
    }
}

//---------------------------------------------------------
//   initFromInstrTemplate
//---------------------------------------------------------

void Part::init_from_instr_template(const InstrumentTemplate *t) { set_instrument(Instrument::from_template(t)); }

const ID &Part::id() const { return id_; }

void Part::set_id(const ID &id) {
    if (id_ == id) return;
    before_write();
    id_ = id;
    if (!score() || score()->spanner_map().empty()) return;
    for (loia::usize i = 0; i < score()->nstaves(); ++i) {
        if (auto *st = score()->staff(i); st && st->part() == this) score()->spanner_map().change_staff_parts(i, i);
    }
}

//---------------------------------------------------------
//   staff
//---------------------------------------------------------

Staff *Part::staff(staff_idx_t idx) {
    if (idx >= staves_.size()) {
        return nullptr;
    }

    return resolve(staves_[idx]);
}

const Staff *Part::staff(staff_idx_t idx) const {
    if (idx >= staves_.size()) {
        return nullptr;
    }

    return resolve(staves_[idx]);
}

//---------------------------------------------------------
//   family
//---------------------------------------------------------

loia::String Part::family_id() const {
    if (instruments_.at_tick.empty()) {
        return loia::String();
    }

    InstrumentIndex ii = search_template_index_for_id(instrument_id());
    return ii.instr_template && ii.instr_template->family ? ii.instr_template->family->id : loia::String();
}

//---------------------------------------------------------
//   Part::masterPart
//---------------------------------------------------------

template <typename P>
static P *find_master_part(P *part) {
    if (part->score()->is_master() || !part->nstaves()) return part;
    Staff *staff = part->staves().front();
    if (!staff || !staff->has_links()) return part;
    for (auto *linked : staff->link_list()) {
        if (linked->is_staff() && linked->score()->is_master()) {
            if (Part *master = to_staff(linked)->part()) return master;
        }
    }
    return part;
}

const Part *Part::master_part() const { return find_master_part(this); }

Part *Part::master_part() { return find_master_part(this); }

void Part::set_shared_part(SharedPart *p) {
    before_write();
    shared_part_ = EngravingObject::dom_handle(p);
}

template <typename P>
static P *find_origin_part(P *part, track_idx_t track, const Fraction &tick) {
    if (part->is_shared_part()) {
        if (auto *origin = static_cast<const SharedPart *>(part)->mapped_or_first_origin(track, tick)) return origin;
    }
    return part;
}

const Part *Part::origin_part(track_idx_t track, const Fraction &tick) const { return find_origin_part(this, track, tick); }

Part *Part::origin_part(track_idx_t track, const Fraction &tick) { return find_origin_part(this, track, tick); }

loia::usize Part::nstaves() const { return staves_.size(); }

loia::usize Part::visible_staves_count() const {
    loia::usize result = 0;
    for (const Staff *staff : staves()) {
        if (staff->show()) {
            ++result;
        }
    }

    return result;
}

loia::usize Part::layout_visible_staves_count() const {
    const auto s = staves();
    return static_cast<loia::usize>(loia::count_if(s.begin(), s.end(), [](const Staff *staff) noexcept { return staff->layout_show(); }));
}

DomHandleRange<Staff> Part::staves() const noexcept { return DomHandleRange<Staff>(score_, staves_.as_span()); }

loia::FlatSet<staff_idx_t> Part::stave_idx_list() const {
    loia::FlatSet<staff_idx_t> result;

    for (const Staff *stave : staves()) {
        if (!stave) {
            continue;
        }

        result.insert(stave->idx());
    }

    return result;
}

void Part::append_staff(Staff *staff) {
    before_write();
    LOIA_DEBUG_ASSERT(staff && !staff->dom_id().is_null());
    staves_.push_back(EngravingObject::dom_handle(staff));
    source_child_added(*this, staff);
}

void Part::detach_staff(Staff *staff) {
    before_write();
    if (staff && !staff->dom_id().is_null()) {
        engrave::base::remove(staves_, EngravingObject::dom_handle(staff));
    }
}

void Part::clear_staves() {
    before_write();
    source_collection_cleared(*this, SourceCollection::STAVES);
    staves_.clear();
}

//---------------------------------------------------------
//   setStaves
//---------------------------------------------------------

void Part::set_staves(int n) {
    before_write();
    int ns = static_cast<int>(staves_.size());
    if (n < ns) {
        LOGD("Part::setStaves(): remove staves not implemented!");
        return;
    }

    int staff_idx = static_cast<int>(score()->staff_idx(this)) + ns;
    for (int i = ns; i < n; ++i) {
        Staff *staff = Factory::create_staff(this);
        score()->insert_staff(staff, i);

        for (auto *m : score()->measures_view()) {
            m->insert_staff(staff, staff_idx);
            if (m->has_mm_rest()) {
                m->mm_rest()->insert_staff(staff, staff_idx);
            }
        }
        ++staff_idx;
    }
}

//---------------------------------------------------------
//   insertStaff
//---------------------------------------------------------

void Part::insert_staff(Staff *staff, staff_idx_t idx) {
    before_write();
    LOIA_DEBUG_ASSERT(staff && !staff->dom_id().is_null());
    if (idx >= staves_.size()) {
        idx = staves_.size();
    }
    staves_.insert(staves_.begin() + idx, EngravingObject::dom_handle(staff));
    staff->set_part(this);
    source_child_added(*this, staff);
}

//---------------------------------------------------------
//   removeStaff
//---------------------------------------------------------

void Part::remove_staff(Staff *staff) {
    before_write();
    if (!staff || staff->dom_id().is_null() || !engrave::base::remove(staves_, EngravingObject::dom_handle(staff))) {
        LOGD("Part::removeStaff: not found %p", staff);
        return;
    }
    source_child_removed(*this, staff);
}

bool Part::show() const {
    if (is_shared_part()) {
        return static_cast<const SharedPart *>(this)->show_impl();
    }
    bool shared_part_enabled = shared_part() && shared_part()->enabled();
    return show_ && !shared_part_enabled;
}

bool Part::layout_show() const {
    const auto *store = score()->layout_data_store();
    const auto *sharing = is_shared_part() ? to_shared_part(this) : shared_part();
    if (store && sharing) {
        const auto &suspended = store->score_output().suspended_shared_parts;
        if (loia::find(suspended.begin(), suspended.end(), sharing) != suspended.end()) {
            return !is_shared_part() && show_;
        }
    }
    return show();
}

//---------------------------------------------------------
//   setMidiProgram
//---------------------------------------------------------

void Part::set_midi_program(int program, int bank) {
    before_write();
    InstrChannel *c = instrument()->channel(0);
    c->set_program(program);
    c->set_bank(bank);
}

//---------------------------------------------------------
//   midiProgram
//---------------------------------------------------------

int Part::midi_program() const { return instrument()->playback_channel(0, master_score())->program(); }

//---------------------------------------------------------
//   midiChannel
//---------------------------------------------------------

int Part::midi_channel() const { return master_score()->midi_channel(instrument()->channel(0)->channel()); }

//---------------------------------------------------------
//   midiPort
//---------------------------------------------------------

int Part::midi_port() const { return master_score()->midi_port(instrument()->channel(0)->channel()); }

//---------------------------------------------------------
//   setMidiChannel
//   Called from importmusicxml, importMidi and importGtp*.
//   Specify tick to set MIDI channel to an InstrumentChange element.
//   Usage:
//   setMidiChannel(channel)       to set channel
//   setMidiChannel(-1, port)      to set port
//   setMidiChannel(channel, port) to set both
//---------------------------------------------------------

void Part::set_midi_channel(int ch, int port, const Fraction &tick) {
    before_write();
    InstrChannel *channel = instrument(tick)->channel(0);
    if (channel->channel() == -1) {
        master_score()->add_midi_mapping(instrument(tick)->channel_ref(0), this, port, ch);
    } else {
        master_score()->update_midi_mapping(channel, this, port, ch);
    }
}

//---------------------------------------------------------
//   setInstrument
//---------------------------------------------------------

void Part::set_instrument(loia::Box<Instrument> instrument) {
    before_write();
    instruments_.at_tick[main_instrument_tick.ticks()] = {InstrumentOwnerKind::PRIMARY, dom_id()};
    instrument->assign_owner(*this, InstrumentOwnerKind::PRIMARY);
    if (auto *previous = primary_instrument()) {
        // A different instrument must not inherit the old playback endpoints,
        // even when both templates call their first channel "normal".
        if (previous->id() != instrument->id())
            previous->clear_channels();
        else
            instrument->channel_positions_ = previous->prepare_channels(instrument->channel_);
        previous->detach_from_master();
    }
    primary_instrument_ = loia::move(instrument);
    primary_instrument()->resume_channels();
}

void Part::set_instrument(const Instrument &instrument) {
    before_write();
    set_instrument(loia::make_box<Instrument>(instrument));
}

void Part::set_instrument_at(const InstrumentChange &change, const Fraction &tick) {
    before_write();
    instruments_.at_tick[tick.ticks()] = {InstrumentOwnerKind::INSTRUMENT_CHANGE, change.dom_id()};
}

void Part::set_instrument_at(const StaffState &state, const Fraction &tick) {
    before_write();
    instruments_.at_tick[tick.ticks()] = {InstrumentOwnerKind::STAFF_STATE, state.dom_id()};
}

//---------------------------------------------------------
//   removeInstrument
//---------------------------------------------------------

void Part::remove_instrument(Instrument *instr, const Fraction &tick) {
    before_write();
    auto i = instruments_.at_tick.find(tick.ticks());
    if (i == instruments_.at_tick.end()) {
        LOGD("Part::removeInstrument: not found at tick %d", tick.ticks());
        return;
    }
    if (resolve_instrument(i->second) != instr) {
        LOGD("Part::removeInstrument: item at tick %d (%p) != instr (%p)", tick.ticks(), resolve_instrument(i->second), instr);
        return;
    }
    instruments_.at_tick.erase(i);
}

//---------------------------------------------------------
//   instrument
//---------------------------------------------------------

Instrument *InstrumentOwnerRef::resolve(DomPoolStore &pool) const noexcept {
    switch (kind) {
        case InstrumentOwnerKind::PRIMARY: {
            auto *obj = pool.get_object(owner_id);
            if (!obj || (!obj->is_part() && !obj->is_shared_part())) return nullptr;
            return static_cast<Part *>(obj)->primary_instrument();
        }
        case InstrumentOwnerKind::INSTRUMENT_CHANGE: {
            auto *change = pool.get_concrete<InstrumentChange>(owner_id);
            return change ? change->instrument() : nullptr;
        }
        case InstrumentOwnerKind::STAFF_STATE: {
            auto *state = pool.get_concrete<StaffState>(owner_id);
            return state ? state->instrument() : nullptr;
        }
    }
    return nullptr;
}

const Instrument *InstrumentOwnerRef::resolve(const DomPoolStore &pool) const noexcept {
    switch (kind) {
        case InstrumentOwnerKind::PRIMARY: {
            const auto *obj = pool.get_object(owner_id);
            if (!obj || (!obj->is_part() && !obj->is_shared_part())) return nullptr;
            return static_cast<const Part *>(obj)->primary_instrument();
        }
        case InstrumentOwnerKind::INSTRUMENT_CHANGE: {
            const auto *change = pool.get_concrete<InstrumentChange>(owner_id);
            return change ? change->instrument() : nullptr;
        }
        case InstrumentOwnerKind::STAFF_STATE: {
            const auto *state = pool.get_concrete<StaffState>(owner_id);
            return state ? state->instrument() : nullptr;
        }
    }
    return nullptr;
}

Instrument *Part::resolve_instrument(InstrumentOwnerRef ref) {
    if (ref.kind == InstrumentOwnerKind::PRIMARY && ref.owner_id == dom_id()) return primary_instrument();
    return score() ? ref.resolve(*score()->dom_pool()) : nullptr;
}

const Instrument *Part::resolve_instrument(InstrumentOwnerRef ref) const {
    if (ref.kind == InstrumentOwnerKind::PRIMARY && ref.owner_id == dom_id()) {
        return primary_instrument_ ? primary_instrument_->get() : nullptr;
    }
    return score() ? ref.resolve(*score()->dom_pool()) : nullptr;
}

loia::Pair<int, const Instrument *> InstrumentView::Iterator::operator*() const {
    return {it->first, part->resolve_instrument(it->second)};
}

Instrument *Part::instrument(Fraction tick) {
    const auto *row = instruments_.at(tick.ticks());
    return row ? resolve_instrument(*row) : nullptr;
}

const Instrument *Part::instrument(Fraction tick) const {
    if (const auto *row = instruments_.at(tick.ticks())) return resolve_instrument(*row);
    static const Instrument fallback;
    return &fallback;
}

const Instrument *Part::instrument_by_id(const loia::String &id) const {
    for (const auto &pair : instruments()) {
        if (pair.second && pair.second->id() == id) {
            return pair.second;
        }
    }

    return nullptr;
}

//---------------------------------------------------------
//   instruments
//---------------------------------------------------------

void Part::update_instrument_ids() {
    for (const auto &[tick, ref] : instruments_.at_tick) {
        if (auto *value = resolve_instrument(ref)) value->update_instrument_id();
    }
}

loia::BTreeMap<int, StringTunings *> Part::string_tunings() const {
    loia::BTreeMap<int, StringTunings *> result;
    for (const auto &[tick, id] : string_tunings_) {
        if (StringTunings *st = resolve(id)) {
            result.emplace(tick, st);
        }
    }
    return result;
}

const StringData *Part::string_data(const Fraction &tick, staff_idx_t staff_idx) const {
    if (!score()) {
        return nullptr;
    }

    const Instrument *instrument = this->instrument(tick);
    if (!instrument) {
        return nullptr;
    }

    bool reflect_transposition_in_linked_tab = true;

    const Staff *staff = staff_idx != engrave::base::nidx ? score()->staff(staff_idx) : nullptr;
    if (staff && staff->is_tab_staff(tick)) {
        if (const Staff *primary_staff = staff->primary_staff()) {
            reflect_transposition_in_linked_tab = primary_staff->reflect_transposition_in_linked_tab();
        }
    }

    StringTunings *string_tunings = nullptr;

    if (reflect_transposition_in_linked_tab) {
        auto it = engrave::base::find_less_or_equal(string_tunings_, tick.ticks());
        if (it != string_tunings_.end()) {
            string_tunings = resolve(it->second);
        }
    }

    if (string_tunings) {
        //!NOTE: if there is string tunings element between current instrument and current tick,
        //! then return string data from string tunings element
        const Instrument *string_tunings_instrument = this->instrument(string_tunings->tick());
        if (instrument == string_tunings_instrument) {
            return string_tunings->string_data();
        }
    }

    return instrument->string_data();
}

void Part::add_string_tunings(StringTunings *string_tunings) {
    before_write();
    DO_ASSERT(!is_shared_part());
    string_tunings_[string_tunings->segment()->tick().ticks()] = EngravingObject::dom_handle(string_tunings);
}

void Part::remove_string_tunings(StringTunings *string_tunings) {
    before_write();
    int tick = string_tunings->segment()->tick().ticks();
    auto it = string_tunings_.find(tick);

    if (it != string_tunings_.end() && it->second == EngravingObject::dom_handle(string_tunings)) {
        string_tunings_.erase(it);
    }
}

StringTunings *Part::next_string_tuning(const Fraction &tick) const {
    auto i = string_tunings_.upper_bound(tick.ticks());
    return (i == string_tunings_.end()) ? nullptr : resolve(i->second);
}

//---------------------------------------------------------
//   instrumentId
//---------------------------------------------------------

loia::String Part::instrument_id(const Fraction &tick) const { return instrument(tick)->id(); }

//---------------------------------------------------------
//   longName
//---------------------------------------------------------

loia::String Part::long_name(const Fraction &tick) const { return instrument(tick)->long_name(); }

//---------------------------------------------------------
//   instrumentName
//---------------------------------------------------------

loia::String Part::instrument_name(const Fraction &tick) const { return instrument(tick)->track_name(); }

//---------------------------------------------------------
//   shortName
//---------------------------------------------------------

loia::String Part::short_name(const Fraction &tick) const { return instrument(tick)->short_name(); }

//---------------------------------------------------------
//   setLongName
//---------------------------------------------------------

void Part::set_long_name(const loia::String &s, const Fraction &tick) {
    before_write();
    instrument(tick)->set_long_name(s);
}

//---------------------------------------------------------
//   setShortName
//---------------------------------------------------------

void Part::set_short_name(const loia::String &s, const Fraction &tick) {
    before_write();
    instrument(tick)->set_short_name(s);
}

//---------------------------------------------------------
//   setLongNameAll
//---------------------------------------------------------

void Part::set_long_name_all(const loia::String &s) {
    before_write();
    for (const auto &[tick, ref] : instruments_.at_tick) {
        if (auto *value = resolve_instrument(ref)) value->set_long_name(s);
    }
}

//---------------------------------------------------------
//   setShortNameAll
//---------------------------------------------------------

void Part::set_short_name_all(const loia::String &s) {
    before_write();
    for (const auto &[tick, ref] : instruments_.at_tick) {
        if (auto *value = resolve_instrument(ref)) value->set_short_name(s);
    }
}

int Part::number(const Fraction &tick) const { return instrument(tick)->number(); }

void Part::set_number(int v, const Fraction &tick) {
    before_write();
    instrument(tick)->set_number(v);
}

loia::String Part::transposition(const Fraction &tick) const { return instrument(tick)->transposition(); }

void Part::set_transposition(const loia::String &s, const Fraction &tick) {
    before_write();
    instrument(tick)->set_transposition(s);
}

//---------------------------------------------------------
//   setPlainLongName
//---------------------------------------------------------

void Part::set_plain_long_name(const loia::String &s) {
    before_write();
    set_long_name(XmlWriter::xml_string(s));
}

//---------------------------------------------------------
//   setPlainShortName
//---------------------------------------------------------

void Part::set_plain_short_name(const loia::String &s) {
    before_write();
    set_short_name(XmlWriter::xml_string(s));
}

//---------------------------------------------------------
//   setPlainLongNameAll
//---------------------------------------------------------

void Part::set_plain_long_name_all(const loia::String &s) {
    before_write();
    set_long_name_all(XmlWriter::xml_string(s));
}

//---------------------------------------------------------
//   setPlainShortNameAll
//---------------------------------------------------------

void Part::set_plain_short_name_all(const loia::String &s) {
    before_write();
    set_short_name_all(XmlWriter::xml_string(s));
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Part::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::VISIBLE: return PropertyValue(show_);
        case Pid::HIDE_WHEN_EMPTY: return PropertyValue(hide_when_empty_);
        case Pid::HIDE_STAVES_WHEN_INDIVIDUALLY_EMPTY: return PropertyValue(hide_staves_when_individually_empty_);
        case Pid::USE_DRUMSET: return instrument()->use_drumset();
        case Pid::PREFER_SHARP_FLAT: return int(prefer_sharp_flat());
        default: return PropertyValue();
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Part::set_property_impl(Pid id, const PropertyValue &property) {
    before_write();
    switch (id) {
        case Pid::VISIBLE:
            if (show() != property.to_bool()) touch_source_subtree(*score());
            set_show(property.to_bool());
            break;
        case Pid::HIDE_WHEN_EMPTY: set_hide_when_empty(property.value<AutoOnOff>()); break;
        case Pid::HIDE_STAVES_WHEN_INDIVIDUALLY_EMPTY: set_hide_staves_when_individually_empty(property.to_bool()); break;
        case Pid::USE_DRUMSET: instrument()->set_use_drumset(property.to_bool()); break;
        case Pid::PREFER_SHARP_FLAT: set_prefer_sharp_flat(PreferSharpFlat(property.to_int())); break;
        default: LOGD("Part::setProperty: unknown id %d", int(id)); break;
    }
    score()->set_layout_all();
    return true;
}

TrackRange Part::track_range() const {
    IF_ASSERT_FAILED(!staves_.empty()) { return {}; }

    const track_idx_t start_track = resolve(staves_.front())->idx() * ::engrave::score::voices;
    return {start_track, start_track + staves_.size() * ::engrave::score::voices};
}

InstrumentTrackIdList Part::instrument_track_id_list() const {
    InstrumentTrackIdList result;
    loia::HashSet<loia::String> seen;

    for (const auto &pair : instruments()) {
        if (!pair.second) {
            continue;
        }
        const loia::String &instr_id = pair.second->id();
        if (seen.insert(instr_id).second) {
            result.push_back({id_, instr_id});
        }
    }

    return result;
}

InstrumentTrackIdSet Part::instrument_track_id_set() const {
    InstrumentTrackIdSet result;

    for (const auto &pair : instruments()) {
        if (!pair.second) {
            continue;
        }
        result.insert({id_, pair.second->id()});
    }

    return result;
}

//---------------------------------------------------------
//   insertTime
//---------------------------------------------------------

void Part::insert_time(const Fraction &tick, const Fraction &len) {
    before_write();
    if (len.is_zero()) {
        return;
    }

    // move all instruments

    if (len < Fraction(0, 1)) {
        // Drop timeline references in the removed range. Undo can reinsert their annotations.

        auto si = instruments_.at_tick.lower_bound(tick.ticks());
        auto ei = instruments_.at_tick.lower_bound((tick - len).ticks());
        instruments_.at_tick.erase(si, ei);

        // remove harp pedal diagrams between tickpo >= tick
        harp_diagrams_.erase(harp_diagrams_.lower_bound(tick.ticks()), harp_diagrams_.lower_bound((tick - len).ticks()));
    }

    InstrumentTimeline::Rows il;

    const auto first = instruments_.at_tick.lower_bound(tick.ticks());
    for (auto it = first; it != instruments_.at_tick.end(); ++it) {
        il[it->first + len.ticks()] = it->second;
    }
    instruments_.at_tick.erase(first, instruments_.at_tick.end());
    instruments_.at_tick.insert(il.begin(), il.end());

    loia::BTreeMap<int, HarpPedalDiagramId> hd2;
    for (auto h = harp_diagrams_.lower_bound(tick.ticks()); h != harp_diagrams_.end();) {
        HarpPedalDiagramId diagram = h->second;
        int t = h->first;
        h = harp_diagrams_.erase(h);
        hd2[t + len.ticks()] = diagram;
    }
    harp_diagrams_.insert(hd2.begin(), hd2.end());
}

loia::BTreeMap<int, HarpPedalDiagram *> Part::harp_diagrams() const {
    loia::BTreeMap<int, HarpPedalDiagram *> result;
    for (const auto &[tick, id] : harp_diagrams_) {
        if (HarpPedalDiagram *d = resolve(id)) {
            result.emplace(tick, d);
        }
    }
    return result;
}

//---------------------------------------------------------
//   addHarpDiagram
//---------------------------------------------------------

void Part::add_harp_diagram(HarpPedalDiagram *harp_diagram) {
    before_write();
    DO_ASSERT(!is_shared_part());
    harp_diagrams_[harp_diagram->segment()->tick().ticks()] = EngravingObject::dom_handle(harp_diagram);
}

//---------------------------------------------------------
//   removeHarpDiagram
//---------------------------------------------------------

void Part::remove_harp_diagram(HarpPedalDiagram *harp_diagram) {
    before_write();
    int tick = harp_diagram->segment()->tick().ticks();
    auto it = harp_diagrams_.find(tick);

    if (it != harp_diagrams_.end() && it->second == EngravingObject::dom_handle(harp_diagram)) {
        harp_diagrams_.erase(it);
    }
}

//---------------------------------------------------------
//   clearHarpDiagrams
//---------------------------------------------------------

void Part::clear_harp_diagrams() {
    before_write();
    harp_diagrams_.clear();
}

//---------------------------------------------------------
//   currentHarpDiagram
//---------------------------------------------------------

HarpPedalDiagram *Part::current_harp_diagram(const Fraction &tick) const {
    auto i = harp_diagrams_.upper_bound(tick.ticks());
    if (i != harp_diagrams_.begin()) {
        --i;
    }
    if (i == harp_diagrams_.end()) {
        return nullptr;
    } else if (tick < Fraction::from_ticks(i->first)) {
        return nullptr;
    }
    return resolve(i->second);
}

//---------------------------------------------------------
//   nextHarpDiagram
//---------------------------------------------------------

HarpPedalDiagram *Part::next_harp_diagram(const Fraction &tick) const {
    auto i = harp_diagrams_.upper_bound(tick.ticks());
    return (i == harp_diagrams_.end()) ? nullptr : resolve(i->second);
}

//---------------------------------------------------------
//   prevHarpDiagram
//---------------------------------------------------------

HarpPedalDiagram *Part::prev_harp_diagram(const Fraction &tick) const {
    auto i = harp_diagrams_.lower_bound(tick.ticks());
    if (i == harp_diagrams_.begin()) {
        return nullptr;
    }
    i--;
    return resolve(i->second);
}

//---------------------------------------------------------
//   currentHarpDiagramTick
//---------------------------------------------------------

Fraction Part::current_harp_diagram_tick(const Fraction &tick) const {
    if (harp_diagrams_.empty()) {
        return Fraction(0, 1);
    }
    auto i = harp_diagrams_.upper_bound(tick.ticks());
    if (i == harp_diagrams_.begin()) {
        return Fraction(0, 1);
    }
    --i;
    return Fraction::from_ticks(i->first);
}

//---------------------------------------------------------
//   plainPartName
//    Upstream 8bba2d2823 ("Group naming") replaced the plain-text
//    Part::partName_ with a name derived from the instrument label, whose
//    long name is rich text (<font>/<b>/<sym> markup). Every partName()
//    caller - mixer track titles, MIDI export, excerpt names,
//    accessibility - expects plain display text, and the MusicXML exporter
//    has always stripped such markup from part names
//    (MScoreTextToMusicXml::toPlainText, documented for MuseScore 1.3 part
//    names). Convert to plain text here, once, for all of them.
//    The same commit dropped the fallback to Instrument::trackName() that
//    the legacy readers applied when no part name was stored
//    ("if (partName.isEmpty()) partName = instrument()->trackName()"),
//    which loses the part name of scores without a <longName> element;
//    keep 4.7's fallback semantics.
//---------------------------------------------------------

loia::String Part::plain_part_name(const Instrument *i) {
    const loia::String rich_name = i->long_name();
    loia::String name;
    bool in_tag = false;
    for (const auto step : loia::utf8::codepoints(rich_name.view())) {
        if (step.cp == U'<') {
            in_tag = true;
        } else if (step.cp == U'>') {
            in_tag = false;
        } else if (!in_tag) {
            engrave::base::text_ops::append_char(name, step.cp);
        }
    }
    name = TextBase::un_escape(name);

    if (name.empty()) {
        // Legacy scores store the part name in the instrument track name.
        name = i->track_name();
    }

    return name;
}

loia::String Part::part_name() const {
    if (is_shared_part()) {
        return static_cast<const SharedPart *>(this)->part_name_impl();
    }
    const Instrument *i = instrument();
    loia::String full_name = plain_part_name(i);

    const loia::String &transp = i->transposition();
    if (!transp.empty()) {
        full_name.append(" in ");
        full_name.append(transp);
    }

    int n = number();
    if (n != 0) {
        full_name += " " + engrave::base::text_ops::number(n);
    }

    return full_name;
}

bool Part::is_visible() const { return show_; }

//---------------------------------------------------------
//   lyricCount
//---------------------------------------------------------

int Part::lyric_count() const {
    if (!score()) {
        return 0;
    }

    if (!score()->first_measure()) {
        return 0;
    }

    loia::usize count = 0;
    SegmentType st = SegmentType::CHORD_REST;
    const TrackRange range = track_range();
    for (Segment *seg = score()->first_measure()->first(st); seg; seg = seg->next1(st)) {
        for (track_idx_t i = range.start_track; i < range.end_track; ++i) {
            ChordRest *cr = to_chord_rest(seg->element(i));
            if (cr) {
                count += cr->lyrics().size();
            }
        }
    }
    return int(count);
}

//---------------------------------------------------------
//   harmonyCount
//---------------------------------------------------------

int Part::harmony_count() const {
    if (!score()) {
        return 0;
    }

    const Measure *first_m = score()->first_measure();
    if (!first_m) {
        return 0;
    }

    SegmentType st = SegmentType::CHORD_REST;
    int count = 0;
    const TrackRange range = track_range();
    for (const Segment *seg = first_m->first(st); seg; seg = seg->next1(st)) {
        for (const EngravingItem *e : seg->annotations()) {
            if ((e->is_harmony() || (e->is_fret_diagram() && to_fret_diagram(e)->harmony())) && e->track() >= range.start_track &&
                e->track() < range.end_track) {
                count++;
            }
        }
    }
    return count;
}

//---------------------------------------------------------
//   updateHarmonyChannels
///   update the harmony channel by creating a new channel
///   when appropriate or using the existing one
///
///   checkRemoval can be set to true to check to see if we
///   can remove the harmony channel
//---------------------------------------------------------
void Part::update_harmony_channels(bool is_do_on_instrument_changed, bool check_removal) {
    auto on_instrument_changed = [this]() {
        master_score()->rebuild_midi_mapping();
        master_score()->update_channel();
        score()->set_instruments_changed(true);
        score()->set_layout_all(); //do we need this?
    };

    // usage of harmony count is okay even if expensive since checking harmony channel will shortcircuit if existent
    // harmonyCount will only be called on loading of a score (where it will need to be scanned for harmony anyway)
    // or when the first harmony of a score is just added
    if (check_removal) {
        //may be a bit expensive since it gets called after every single delete or undo, but it should be okay for now
        //~OPTIM~
        if (harmony_count() == 0) {
            Instrument *instr = instrument();
            int h_ch_idx = instr->channel_idx(engrave::base::text_ops::from_utf8(InstrChannel::harmony_name));
            if (h_ch_idx != -1) {
                InstrChannel *h_chan = instr->channel(h_ch_idx);
                before_write();
                instr->remove_channel(h_chan);
                if (is_do_on_instrument_changed) {
                    on_instrument_changed();
                }
                return;
            }
        }
    }

    if (!harmony_channel() && harmony_count() > 0) {
        Instrument *instr = instrument();
        auto c = loia::make_box<InstrChannel>(*instr->channel(0));
        // default to program 0, which is piano in General MIDI
        c->set_program(0);
        if (c->bank() == 128) { // drumset?
            c->set_bank(0);
        }
        c->set_name(engrave::base::text_ops::from_utf8(InstrChannel::harmony_name));
        before_write();
        instr->append_channel(loia::move(c));
        on_instrument_changed();
    }
}

//---------------------------------------------------------
//   harmonyChannel
//---------------------------------------------------------

const InstrChannel *Part::harmony_channel() const {
    const Instrument *instr = instrument();
    if (!instr) {
        return nullptr;
    }

    int chan_idx = instr->channel_idx(engrave::base::text_ops::from_utf8(InstrChannel::harmony_name));
    if (chan_idx == -1) {
        return nullptr;
    }

    const InstrChannel *chan = instr->channel(chan_idx);
    LOIA_DEBUG_ASSERT(chan);
    return chan;
}

bool Part::has_chord_symbol() const { return harmony_channel() != nullptr; }

//---------------------------------------------------------
//   hasPitchedStaff
//---------------------------------------------------------

bool Part::has_pitched_staff() const {
    for (Staff *s : staves()) {
        if (s && s->is_pitched_staff(Fraction(0, 1))) {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   hasTabStaff
//---------------------------------------------------------

bool Part::has_tab_staff() const {
    for (Staff *s : staves()) {
        if (s && s->is_tab_staff(Fraction(0, 1))) {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   hasDrumStaff
//---------------------------------------------------------

bool Part::has_drum_staff() const {
    for (Staff *s : staves()) {
        if (s && s->is_drum_staff(Fraction(0, 1))) {
            return true;
        }
    }
    return false;
}

bool SharedPart::is_same_instruments_at_tick(const Fraction &tick) const {
    const loia::Vec<Part *> origins = origin_parts();
    if (origins.empty()) {
        return false;
    }

    const Instrument *instr = origins.front()->instrument(tick);
    for (const Part *p : origins) {
        if (p->instrument(tick)->id() != instr->id()) {
            return false;
        }
    }

    return true;
}
} // namespace engrave::score
