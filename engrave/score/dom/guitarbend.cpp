module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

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

namespace engrave::score {
/****************************************
 *              GuitarBend
 * **************************************/

GuitarBend::GuitarBend(EngravingObject *parent) : SLine(ElementType::GUITAR_BEND, parent, ElementFlag::NOTHING) {}

GuitarBend::GuitarBend(const GuitarBend &g) : SLine(g) {
    direction_value = g.direction_value;
    bend_amount_in_quarter_tones_value = g.bend_amount_in_quarter_tones_value;
    show_hold_line_value = g.show_hold_line_value;
    start_time_factor_value = g.start_time_factor_value;
    end_time_factor_value = g.end_time_factor_value;
    bend_type_ = g.bend_type_;
    is_invalid_ = g.is_invalid_;
    is_borderline_unplayable_ = g.is_borderline_unplayable_;
    dive_tab_pos_ = g.dive_tab_pos_;
    dip_vibrato_type_ = g.dip_vibrato_type_;
    is_slack_ = g.is_slack_;
    target_time_factor_ = g.target_time_factor_;
}

GuitarBend::~GuitarBend() = default;

GuitarBend::LayoutData::~LayoutData() noexcept {
    if (item_) {
        const auto *owner = static_cast<const Spanner *>(item_);
        for (GuitarBendSegmentData &seg : bend_segments) {
            if (seg.system) {
                seg.system->remove_spanner_refs(owner);
                seg.system = nullptr;
            }
        }
        for (GuitarBendHoldSegmentData &seg : hold_segments) {
            if (seg.system) {
                seg.system->remove_spanner_refs(owner);
                seg.system = nullptr;
            }
        }
    }
}

const loia::Vec<GuitarBendSegmentData> &GuitarBend::bend_segments() const {
    static const loia::Vec<GuitarBendSegmentData> empty;
    return is_layout_data_current() ? ldata()->bend_segments : empty;
}

GuitarBendSegmentData *GuitarBend::bend_segment_at(loia::usize idx) {
    if (!is_layout_data_current()) return nullptr;
    return bend_segment_at(idx, ensure_layout_store());
}

const GuitarBendSegmentData *GuitarBend::bend_segment_at(loia::usize idx) const {
    const auto &segs = bend_segments();
    return idx < segs.size() ? &segs[idx] : nullptr;
}

GuitarBendSegmentData *GuitarBend::bend_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
    auto &segs = store.mut_data(*this)->bend_segments;
    return idx < segs.size() ? &segs[idx] : nullptr;
}

GuitarBendSegmentData *GuitarBend::front_bend_segment() { return bend_segment_at(0); }

const GuitarBendSegmentData *GuitarBend::front_bend_segment() const { return bend_segment_at(0); }

GuitarBendSegmentData *GuitarBend::front_bend_segment(rendering::score::LayoutDataStore &store) const { return bend_segment_at(0, store); }

GuitarBendSegmentData *GuitarBend::back_bend_segment() {
    if (!is_layout_data_current()) return nullptr;
    return back_bend_segment(ensure_layout_store());
}

const GuitarBendSegmentData *GuitarBend::back_bend_segment() const {
    const auto &segs = bend_segments();
    return segs.empty() ? nullptr : &segs.back();
}

GuitarBendSegmentData *GuitarBend::back_bend_segment(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
    auto &segs = store.mut_data(*this)->bend_segments;
    return segs.empty() ? nullptr : &segs.back();
}

const loia::Vec<GuitarBendHoldSegmentData> &GuitarBend::hold_segments() const {
    static const loia::Vec<GuitarBendHoldSegmentData> empty;
    return is_layout_data_current() ? ldata()->hold_segments : empty;
}

GuitarBendHoldSegmentData *GuitarBend::hold_segment_at(loia::usize idx) {
    if (!is_layout_data_current()) return nullptr;
    return hold_segment_at(idx, ensure_layout_store());
}

const GuitarBendHoldSegmentData *GuitarBend::hold_segment_at(loia::usize idx) const {
    const auto &segs = hold_segments();
    return idx < segs.size() ? &segs[idx] : nullptr;
}

GuitarBendHoldSegmentData *GuitarBend::hold_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
    auto &segs = store.mut_data(*this)->hold_segments;
    return idx < segs.size() ? &segs[idx] : nullptr;
}

GuitarBendHoldSegmentData *GuitarBend::front_hold_segment() { return hold_segment_at(0); }

const GuitarBendHoldSegmentData *GuitarBend::front_hold_segment() const { return hold_segment_at(0); }

GuitarBendHoldSegmentData *GuitarBend::front_hold_segment(rendering::score::LayoutDataStore &store) const {
    return hold_segment_at(0, store);
}

GuitarBendHoldSegmentData *GuitarBend::back_hold_segment() {
    if (!is_layout_data_current()) return nullptr;
    return back_hold_segment(ensure_layout_store());
}

const GuitarBendHoldSegmentData *GuitarBend::back_hold_segment() const {
    const auto &segs = hold_segments();
    return segs.empty() ? nullptr : &segs.back();
}

GuitarBendHoldSegmentData *GuitarBend::back_hold_segment(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this) || (store.layout_state.dirty && !store.is_layout_locked())) return nullptr;
    auto &segs = store.mut_data(*this)->hold_segments;
    return segs.empty() ? nullptr : &segs.back();
}

void GuitarBend::move_hold_segment_to_system(loia::u32 seg_idx, System *s, rendering::score::LayoutDataStore &store) const {
    auto &segs = store.mut_data(*this)->hold_segments;
    IF_ASSERT_FAILED(seg_idx < segs.size()) { return; }
    GuitarBendHoldSegmentData &seg = segs[seg_idx];
    if (s) {
        seg.authored_ordinal = seg_idx;
        apply_guitar_bend_hold_segment_overrides(*this, seg_idx, seg);
    }
    if (seg.system == s) {
        return;
    }
    if (seg.system) {
        seg.system->remove_segment_ref(this, seg_idx, ElementType::GUITAR_BEND_HOLD_SEGMENT);
    }
    seg.system = s;
    if (s) {
        s->add_segment_ref(this, seg_idx, ElementType::GUITAR_BEND_HOLD_SEGMENT);
    }
}

void GuitarBend::move_hold_segment_to_system(loia::u32 seg_idx, System *s) {
    move_hold_segment_to_system(seg_idx, s, ensure_layout_store());
}

void GuitarBend::fixup_hold_segments(loia::u32 target_number, rendering::score::LayoutDataStore &store) const {
    auto &segs = store.mut_data(*this)->hold_segments;
    while (segs.size() > target_number) {
        const loia::u32 idx = static_cast<loia::u32>(segs.size() - 1);
        if (segs.back().system) {
            segs.back().system->remove_segment_ref(this, idx, ElementType::GUITAR_BEND_HOLD_SEGMENT);
            segs.back().system = nullptr;
        }
        segs.pop_back();
    }
    while (segs.size() < target_number) {
        segs.emplace_back();
    }
    for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
        segs[i].authored_ordinal = i;
        apply_guitar_bend_hold_segment_overrides(*this, i, segs[i]);
    }
}

void GuitarBend::fixup_hold_segments(loia::u32 target_number) { fixup_hold_segments(target_number, ensure_layout_store()); }

void GuitarBend::erase_hold_segments(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return;
    auto &segs = store.mut_data(*this)->hold_segments;
    for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
        if (segs[i].system) {
            segs[i].system->remove_segment_ref(this, i, ElementType::GUITAR_BEND_HOLD_SEGMENT);
            segs[i].system = nullptr;
        }
    }
    segs.clear();
}

void GuitarBend::erase_hold_segments() {
    if (!has_layout_data()) return;
    erase_hold_segments(ensure_layout_store());
}

void GuitarBend::detach_hold_segments() {
    before_write();
    if (!has_layout_data()) return;
    auto &segs = mutldata()->hold_segments;
    for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
        move_hold_segment_to_system(i, nullptr);
    }
}

bool GuitarBend::hold_either_end_visible() const {
    if (!score()->staff(staff_idx())->layout_show()) {
        return false;
    }
    const auto is_visible_note = [](const Note *n) {
        if (!n) return true;
        const Chord *c = n->chord();
        return !c || !c->measure() || c->measure()->visible(c->staff_idx());
    };
    return is_visible_note(ldata()->hold_start_note) || is_visible_note(ldata()->hold_end_note);
}

double GuitarBend::hold_line_width() const { return ldata()->hold_line_width.to_absolute(spatium()); }

Note *GuitarBend::start_note() const {
    EngravingItem *start_el = start_element();
    IF_ASSERT_FAILED(start_el && start_el->is_note()) { return nullptr; }
    return to_note(start_el);
}

Note *GuitarBend::start_note_of_chain() const {
    Note *start_of_chain = start_note();
    GuitarBend *prev_bend = find_preceding_bend();
    while (start_of_chain && prev_bend) {
        start_of_chain = prev_bend->start_note();
        prev_bend = prev_bend->find_preceding_bend();
    }

    return start_of_chain;
}

Note *GuitarBend::end_note() const {
    EngravingItem *end_el = end_element();
    IF_ASSERT_FAILED(end_el && end_el->is_note()) { return nullptr; }
    return to_note(end_el);
}

void GuitarBend::change_bend_amount(int end_bend_amount, int start_bend_amount) {
    before_write();
    if (end_bend_amount == ::engrave::score::GuitarBend::slack_bend_amount) {
        change_property(Pid::GUITAR_DIVE_IS_SLACK, true);
        if (end_note()) {
            end_note()->change_property(Pid::HEAD_GROUP, NoteHeadGroup::HEAD_CROSS);
        }
        return;
    } else if (is_slack()) {
        reset_property_linked(Pid::GUITAR_DIVE_IS_SLACK);
        if (end_note()) {
            end_note()->reset_property_linked(Pid::HEAD_GROUP);
        }
    }

    if (bend_type() == GuitarBendType::DIP) {
        // Dips and slack have no end note so set bend amount directly
        change_property(Pid::GUITAR_BEND_AMOUNT, end_bend_amount);
        return;
    }

    if (GuitarBend *overlapping = overlapping_bend_or_dive()) {
        int cur_total_bend_amount = bend_amount_in_quarter_tones() + overlapping->bend_amount_in_quarter_tones();
        int new_bend_amount_for_this = end_bend_amount - start_bend_amount;
        if (is_dive()) {
            change_property(Pid::GUITAR_BEND_AMOUNT, new_bend_amount_for_this);
        } else {
            overlapping->change_property(Pid::GUITAR_BEND_AMOUNT, cur_total_bend_amount - new_bend_amount_for_this);
        }
        return;
    }

    // All other bends: set bend amount by transposing end note appropriately
    int pitch = end_bend_amount / 2 + start_note_of_chain()->pitch();
    int quarter_off = end_bend_amount % 2;
    if (pitch == start_note()->pitch() && quarter_off == 1) {
        // Because a flat second is more readable than a sharp unison
        pitch += 1;
        quarter_off = -1;
    }

    set_end_note_pitch(pitch, quarter_off);
}

void GuitarBend::set_end_note_pitch(int pitch, int quarter_tone_offset) {
    before_write();
    Note *note = end_note();
    IF_ASSERT_FAILED(note) { return; }

    Fraction tick = note->tick();
    Staff *staff = note->staff();

    Key key = staff->key(tick);
    Interval interval = staff->transpose(tick);
    interval.flip();

    int target_tpc1 = pitch2tpc(pitch, key, Prefer::NEAREST);
    int target_tpc2 = Transpose::transpose_tpc(target_tpc1, interval, true);

    auto do_change_end_note_pitch = [&]() {
        EditNote::change_pitch(score(), note, pitch, target_tpc1, target_tpc2);
        Note *tied_note = note->tie_for() ? note->tie_for()->end_note() : nullptr;
        while (tied_note) {
            EditNote::change_pitch(score(), tied_note, pitch, target_tpc1, target_tpc2);
            tied_note = tied_note->tie_for() ? tied_note->tie_for()->end_note() : nullptr;
        }
    };

    Note *linked_note_on_notation_staff = nullptr;
    for (EngravingObject *linked : note->link_list()) {
        if (!to_note(linked)->staff_type()->is_tab_staff()) {
            linked_note_on_notation_staff = to_note(linked);
            break;
        }
    }

    if (linked_note_on_notation_staff) {
        // Manage microtonal by setting appropriate microtonal accidentals, which will propagate to TAB staff too
        AccidentalType accidental_type = Accidental::value2_microtonal_subtype(tpc2alter(target_tpc1), quarter_tone_offset);
        if (Accidental::is_microtonal(accidental_type)) {
            do_change_end_note_pitch();
            linked_note_on_notation_staff->update_line();
            EditNote::change_accidental(score(), linked_note_on_notation_staff, accidental_type);
        } else {
            linked_note_on_notation_staff->update_line();
            EditNote::change_accidental(score(), linked_note_on_notation_staff, accidental_type);
            do_change_end_note_pitch();
        }
    } else {
        // Accidental logic doesn't work on TAB, so set cents offset directly
        do_change_end_note_pitch();
        note->change_property(Pid::CENT_OFFSET, quarter_tone_offset * 50.0);
    }

    compute_bend_amount();

    trigger_layout();
}

bool GuitarBend::is_release_bend() const { return bend_amount_in_quarter_tones() < 0; }

bool GuitarBend::is_full_release() const { return is_release_bend() && tot_bend_amount_including_preceding_bends() == 0; }

bool GuitarBend::angled_pre_bend() const {
    Note *end_n = end_note();
    Chord *end_chord = end_note()->chord();
    return bend_type() == GuitarBendType::PRE_BEND && end_n->string() > end_chord->up_string();
}

bool GuitarBend::is_dive() const {
    switch (bend_type()) {
        case GuitarBendType::DIVE:
        case GuitarBendType::PRE_DIVE:
        case GuitarBendType::DIP:
        case GuitarBendType::SCOOP: return true;
        default: return false;
    }
}

bool GuitarBend::is_full_release_dive() const { return is_dive() && tot_bend_amount_including_preceding_bends() == 0; }

void GuitarBend::fix_notes_fretting_for_standard_bend(Note *start_note, Note *end_note) {
    Staff *cur_staff = start_note->staff();
    Part *cur_part = start_note->origin_part();
    if (!cur_staff || !cur_part) {
        return;
    }

    const StringData *string_data = cur_part->string_data(start_note->tick(), cur_staff->idx());
    int start_fret = start_note->fret();
    int start_string = start_note->string();
    if (start_fret == 0) {
        // Bend can't start from empty string
        start_string += 1;
        start_fret = string_data->fret(start_note->pitch() + cur_staff->pitch_offset(start_note->tick()), start_string, cur_staff);
        start_note->change_property(Pid::STRING, start_string);
        start_note->change_property(Pid::FRET, start_fret);
    }

    if (end_note->string() != start_string) {
        end_note->change_property(Pid::STRING, start_string);
        int end_fret = string_data->fret(end_note->pitch() + cur_staff->pitch_offset(end_note->tick()), start_string, cur_staff);
        end_note->change_property(Pid::FRET, end_fret);
    }
}

Note *GuitarBend::create_end_note(Note *start_note, GuitarBendType bend_type) {
    track_idx_t track = start_note->track();
    Chord *start_chord = start_note->chord();
    Segment *start_segment = start_chord->segment();

    Segment *end_segment = start_segment->next_cr(track);
    if (!end_segment) {
        return nullptr;
    }

    EngravingItem *item = end_segment->element(track);
    if (!item) {
        return nullptr;
    }

    Score *score = start_note->score();
    NoteVal note_val = start_note->note_val();
    Note *end_note = nullptr;
    loia::Vec<Note *> transpose_notes;

    if (item->is_rest()) {
        Rest *rest = to_rest(item);
        Fraction duration = loia::min(start_chord->ticks(), rest->ticks());

        auto plan = plan_rhythm({.score = score,
                                 .track = track,
                                 .tick = rest->tick(),
                                 .duration = {duration},
                                 .notes = loia::Vec<NoteVal>::of(note_val),
                                 .attachments = AttachmentPolicy::CARRY_COMPATIBLE,
                                 .may_cross_barline = false});
        if (!plan) return nullptr;
        auto *session = score->mutation_session();
        session->run([&] {
            auto applied = apply_rhythm(*plan, *session);
            if (applied && !applied->notes.empty()) {
                end_note = applied->notes.front();
                transpose_notes = loia::move(applied->notes);
            }
        });
    } else if (item->is_chord()) {
        Chord *chord = to_chord(item);
        end_note = NoteInput::add_note_to_chord(score, chord, note_val);
        if (end_note) transpose_notes.push_back(end_note);
    }

    const int step = bend_type == GuitarBendType::BEND ? 1 : -1;
    for (Note *note : transpose_notes) {
        note->transpose_diatonic(step, true, false);
    }

    return end_note;
}

void GuitarBend::fix_notes_fretting_for_grace_bend(Note *grace, Note *main) {
    // The start grace-note of bend must be on the same string as the main note
    int main_string = main->string();
    const StringData *string_data = main->origin_part()->string_data(main->tick(), main->staff()->idx());
    int staff_pitch_offset = main->staff()->pitch_offset(main->tick());
    int grace_fret = string_data->fret(grace->pitch() + staff_pitch_offset, main_string, main->staff());
    if (grace_fret > 0) {
        // There is valid fretting
        grace->change_property(Pid::STRING, main_string);
        grace->change_property(Pid::FRET, grace_fret);
    } else {
        // No valid fretting on this string, so it must be played on the lower string
        main_string += 1;
        main->change_property(Pid::STRING, main_string);
        int main_fret = string_data->fret(main->pitch() + staff_pitch_offset, main_string, main->staff());
        main->change_property(Pid::FRET, main_fret);

        grace->change_property(Pid::STRING, main_string);
        grace_fret = string_data->fret(grace->pitch() + staff_pitch_offset, main_string, main->staff());
        grace->change_property(Pid::FRET, grace_fret);
    }
}

PropertyValue GuitarBend::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::DIRECTION: return direction();
        case Pid::BEND_SHOW_HOLD_LINE: return static_cast<int>(show_hold_line());
        case Pid::BEND_START_TIME_FACTOR: return start_time_factor();
        case Pid::BEND_TARGET_TIME_FACTOR: return target_time_factor_.has_value() ? target_time_factor_.value() : PropertyValue();
        case Pid::BEND_END_TIME_FACTOR: return end_time_factor();
        case Pid::GUITAR_DIVE_TAB_POS: return is_dive() ? dive_tab_pos_ : DirectionV::AUTO;
        case Pid::GUITAR_BEND_AMOUNT: return bend_amount_in_quarter_tones();
        case Pid::VIBRATO_LINE_TYPE: return dip_vibrato_type();
        case Pid::GUITAR_DIVE_IS_SLACK: return is_slack();
        default: return SLine::get_property_impl(id);
    }
}

bool GuitarBend::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::DIRECTION: set_direction(v.value<DirectionV>()); break;
        case Pid::BEND_SHOW_HOLD_LINE: set_show_hold_line(static_cast<GuitarBendShowHoldLine>(v.to_int())); break;
        case Pid::BEND_START_TIME_FACTOR: set_start_time_factor(v.to_real()); break;
        case Pid::BEND_TARGET_TIME_FACTOR:
            if (v.is_valid()) {
                set_target_time_factor(v.to_real());
            } else {
                target_time_factor_ = loia::nullopt;
            }
            break;
        case Pid::BEND_END_TIME_FACTOR: set_end_time_factor(v.to_real()); break;
        case Pid::COLOR:
            set_color(v.value<Color>());
            set_line_color(v.value<Color>());
            break;
        case Pid::GUITAR_DIVE_TAB_POS: {
            IF_ASSERT_FAILED(is_dive()) { return false; }
            set_dive_tab_pos(v.value<DirectionV>());
            break;
        }
        case Pid::GUITAR_BEND_AMOUNT: set_bend_amount_in_quarter_tones(v.to_int()); break;
        case Pid::VIBRATO_LINE_TYPE: {
            IF_ASSERT_FAILED(bend_type() == GuitarBendType::DIP) { return false; }
            set_dip_vibrato_type(v.value<VibratoType>());
            break;
        }
        case Pid::GUITAR_DIVE_IS_SLACK: set_is_slack(v.to_bool()); break;
        default: return SLine::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue GuitarBend::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::DIRECTION: return DirectionV::AUTO;
        case Pid::BEND_SHOW_HOLD_LINE: return static_cast<int>(GuitarBendShowHoldLine::AUTO);
        case Pid::BEND_START_TIME_FACTOR: return 0.f;
        case Pid::BEND_TARGET_TIME_FACTOR:
            if (bend_type_ == GuitarBendType::DIP) {
                return 0.25f;
            }
            return {};
        case Pid::BEND_END_TIME_FACTOR:
            if (bend_type_ == GuitarBendType::GRACE_NOTE_BEND) {
                return 0.25f;
            }
            if (bend_type_ == GuitarBendType::SCOOP) {
                return 0.25f;
            }
            if (bend_type_ == GuitarBendType::DIP) {
                return 0.5f;
            }
            return 1.f;
        case Pid::GUITAR_DIVE_TAB_POS: return DirectionV::AUTO;
        case Pid::GUITAR_BEND_AMOUNT: return bend_type_ == GuitarBendType::DIP ? -2 : 0;
        case Pid::VIBRATO_LINE_TYPE: return VibratoType::NONE;
        case Pid::GUITAR_DIVE_IS_SLACK: return false;
        default: return SLine::property_default_impl(id);
    }
}

void GuitarBend::compute_bend_amount(bool display) {
    if (is_slack()) {
        int prev_amount = 0;
        if (GuitarBend *prev_bend = find_preceding_bend()) {
            prev_amount = prev_bend->tot_bend_amount_including_preceding_bends();
        }
        set_bend_amount_in_quarter_tones(::engrave::score::GuitarBend::slack_bend_amount - prev_amount);
        if (display) compute_bend_text();
        return;
    }

    if (bend_type() == GuitarBendType::DIP) {
        if (display) compute_bend_text();
        return;
    }

    if (bend_type() == GuitarBendType::SCOOP) {
        set_bend_amount_in_quarter_tones(-2);
        if (display) compute_bend_text();
        return;
    }

    if (bend_type() == GuitarBendType::SLIGHT_BEND) {
        set_bend_amount_in_quarter_tones(1);
        if (display) compute_bend_text();
        return;
    }

    if (is_dive() && overlapping_bend_or_dive()) {
        if (display) compute_bend_text();
        return;
    }

    GuitarBend *prev_bend = find_preceding_bend();
    GuitarBend *prev_slack = prev_bend && prev_bend->is_slack() ? prev_bend : nullptr;

    Note *start_n = prev_slack ? prev_slack->start_note() : start_note();
    Note *end_n = end_note();

    int start_pitch = start_n->pitch();
    int end_pitch = end_n->pitch();

    int pitch_diff_in_quarter_tones = 2 * (end_pitch - start_pitch);

    int start_off_in_quarter_tones = loia::round(start_n->cent_offset() / 50);
    int end_off_in_quarter_tones = loia::round(end_n->cent_offset() / 50);

    pitch_diff_in_quarter_tones += end_off_in_quarter_tones - start_off_in_quarter_tones;

    if (prev_slack) {
        pitch_diff_in_quarter_tones -= ::engrave::score::GuitarBend::slack_bend_amount;
    }

    GuitarBend *overlapping_dive = overlapping_bend_or_dive();
    if (overlapping_dive) {
        pitch_diff_in_quarter_tones -= overlapping_dive->bend_amount_in_quarter_tones();
    }

    set_bend_amount_in_quarter_tones(pitch_diff_in_quarter_tones);

    if (display) compute_bend_text();

    if (display) compute_is_invalid_or_needs_warning();
}

int GuitarBend::tot_bend_amount_including_preceding_bends() const {
    int bend_amount = bend_amount_in_quarter_tones();
    if (bend_type() == GuitarBendType::PRE_DIVE || bend_type() == GuitarBendType::PRE_BEND || bend_type() == GuitarBendType::DIP ||
        bend_type() == GuitarBendType::SCOOP) {
        return bend_amount;
    }

    GuitarBend *prev_bend = find_preceding_bend();
    while (prev_bend) {
        bend_amount += prev_bend->bend_amount_in_quarter_tones();
        if (prev_bend->bend_type() == GuitarBendType::PRE_DIVE || prev_bend->bend_type() == GuitarBendType::PRE_BEND) {
            return bend_amount;
        }
        prev_bend = prev_bend->find_preceding_bend();
    }

    return bend_amount;
}

void GuitarBend::compute_bend_text() { compute_bend_text(ensure_layout_store()); }

void GuitarBend::compute_bend_text(rendering::score::LayoutDataStore &store) const {
    if (is_slack()) {
        store.mut_data(*this)->set_bend_digit(loia::String("slack"));
        return;
    }

    if (bend_type() == GuitarBendType::PRE_DIVE || bend_type() == GuitarBendType::PRE_BEND) {
        const GuitarBend *prev_bend = find_preceding_bend();
        if (prev_bend && prev_bend->has_hold_line()) {
            store.mut_data(*this)->set_bend_digit("");
            return;
        }
    }

    int quarters = tot_bend_amount_including_preceding_bends();

    int fulls = quarters / 4;
    int quarts = quarters % 4;
    if (fulls == 0 && quarters == 0) {
        store.mut_data(*this)->set_bend_digit(loia::String());
        return;
    }

    loia::String string = bend_amount_to_string(fulls, quarts, style().style_b(Sid::USE_FRACTION_CHARACTERS));

    if (is_dive()) {
        if (quarters > 0) {
            engrave::base::text_ops::prepend(string, "+");
        } else if (quarters < 0 && fulls == 0) {
            engrave::base::text_ops::prepend(string, "-");
        }
    }

    if (string == "1" && style().style_b(Sid::GUITAR_BEND_USE_FULL)) {
        string = loia::String("full");
    }

    store.mut_data(*this)->set_bend_digit(string);
}

void GuitarBend::compute_is_invalid_or_needs_warning() {
    before_write();
    int tot_bend_amount = tot_bend_amount_including_preceding_bends();
    static constexpr int unplayable_threshold = 14;
    static constexpr int warning_threshold = 8;
    static constexpr int dive_max = 16;
    static constexpr int dive_min = -32;

    if (is_dive()) {
        is_invalid_ = bend_amount_in_quarter_tones() == 0 || tot_bend_amount < dive_min || tot_bend_amount > dive_max;
        is_borderline_unplayable_ = false;
    } else {
        is_invalid_ = tot_bend_amount < 0 || tot_bend_amount > unplayable_threshold || bend_amount_in_quarter_tones() == 0;
        is_borderline_unplayable_ = tot_bend_amount > warning_threshold && tot_bend_amount <= unplayable_threshold;
    }
}

GuitarBend *GuitarBend::overlapping_bend_or_dive() const {
    GuitarBend *overlapping_bend_or_dive = is_dive() ? start_note()->bend_for() : start_note()->dive_for();

    if (overlapping_bend_or_dive && overlapping_bend_or_dive != this && overlapping_bend_or_dive->end_note() == end_note()) {
        return overlapping_bend_or_dive;
    }

    return nullptr;
}

GuitarBend *GuitarBend::find_preceding_bend() const {
    Note *start_n = start_note();
    while (start_n->tie_back() && start_n->tie_back()->start_note()) {
        start_n = start_n->tie_back()->start_note();
    }

    auto is_valid_type = [](GuitarBendType t) {
        switch (t) {
            case GuitarBendType::SLIGHT_BEND:
            case GuitarBendType::DIP:
            case GuitarBendType::SCOOP: return false;
            default: return true;
        }
    };

    // If this is a bend[dive], backtrack on the chain of previous dives[bends] as if they were ties
    GuitarBend *bend_or_dive_back = is_dive() ? start_n->bend_back() : start_n->dive_back();
    while (bend_or_dive_back && bend_or_dive_back->is_dive() != is_dive() && is_valid_type(bend_or_dive_back->bend_type()) &&
           !bend_or_dive_back->overlapping_bend_or_dive()) {
        start_n = bend_or_dive_back->start_note();
        bend_or_dive_back = is_dive() ? start_n->bend_back() : start_n->dive_back();
    }

    GuitarBend *preceding_bend = is_dive() ? start_n->dive_back() : start_n->bend_back();
    if (preceding_bend && preceding_bend->is_dive() == is_dive() && is_valid_type(preceding_bend->bend_type())) {
        return preceding_bend;
    }

    if (bend_type() == GuitarBendType::PRE_DIVE || bend_type() == GuitarBendType::PRE_BEND) {
        ChordRest *prev_cr = Navigation::prev_chord_rest(start_n->chord());
        if (prev_cr && prev_cr->is_rest() && is_dive()) {
            WhammyBar *whammy_bar = find_overlapping_whammy_bar(prev_cr->tick(), tick2());
            if (whammy_bar) {
                while (prev_cr && prev_cr->is_rest() && prev_cr->tick() > whammy_bar->tick()) {
                    prev_cr = Navigation::prev_chord_rest(prev_cr);
                }
            }
        }

        if (!prev_cr || !prev_cr->is_chord()) {
            return nullptr;
        }

        Chord *prev_chord = to_chord(prev_cr);
        for (Note *note : prev_chord->notes()) {
            while (note->tie_back() && note->tie_back()->start_note()) {
                note = note->tie_back()->start_note();
            }
            GuitarBend *prev_bend = note->bend_back();
            bool is_valid = false;
            if (prev_bend && prev_bend->is_dive() == is_dive() && is_valid_type(prev_bend->bend_type()) &&
                prev_bend->tot_bend_amount_including_preceding_bends() == bend_amount_in_quarter_tones()) {
                is_valid = true;
            }
            if (is_valid) {
                if (bend_type() == GuitarBendType::PRE_BEND) {
                    Note *sn = prev_bend->start_note();
                    is_valid &= sn->fret() == start_note()->fret() && sn->string() == start_note()->string();
                }
                if (is_valid) {
                    return prev_bend;
                }
            }
        }
    }

    return nullptr;
}

GuitarBend *GuitarBend::find_following_pre_bend_or_dive() const {
    Note *end_n = end_note();
    while (end_n->tie_for() && end_n->tie_for()->end_note()) {
        end_n = end_n->tie_for()->end_note();
    }

    ChordRest *next_cr = Navigation::next_chord_rest(end_n->chord());
    if (is_dive() && next_cr && next_cr->is_rest()) {
        WhammyBar *whammy_bar = find_overlapping_whammy_bar(tick(), next_cr->end_tick());
        if (whammy_bar) {
            while (next_cr && next_cr->is_rest() && next_cr->tick() < whammy_bar->tick2()) {
                next_cr = Navigation::next_chord_rest(next_cr);
            }
        }
    }

    if (!next_cr || !next_cr->is_chord()) {
        return nullptr;
    }

    Chord *next_chord = to_chord(next_cr);
    for (Note *note : next_chord->notes()) {
        while (note->tie_for() && note->tie_for()->end_note()) {
            note = note->tie_for()->end_note();
        }
        GuitarBend *bend = note->bend_for();
        bool is_valid = false;
        if (bend && bend->is_dive() == is_dive() &&
            (bend->bend_type() == GuitarBendType::PRE_DIVE || bend->bend_type() == GuitarBendType::PRE_BEND) &&
            bend->bend_amount_in_quarter_tones() == tot_bend_amount_including_preceding_bends()) {
            is_valid = true;
        }
        if (is_valid) {
            if (bend->bend_type() == GuitarBendType::PRE_BEND) {
                Note *start_n = bend->start_note();
                is_valid &= start_n->fret() == start_note()->fret() && start_n->string() == start_note()->string();
            }
            if (is_valid) {
                return bend;
            }
        }
    }

    return nullptr;
}

WhammyBar *GuitarBend::find_overlapping_whammy_bar(Fraction start_tick, Fraction end_tick) const {
    const auto &spanners = score()->spanner_map().find_overlapping(start_tick.ticks(), end_tick.ticks());
    for (const auto &item : spanners) {
        Spanner *spanner = item.value;
        if (spanner->is_whammy_bar() && spanner->tick() < start_tick && spanner->tick2() >= end_tick) {
            Staff *spanner_staff = spanner->staff();
            const Staff *this_staff = staff();
            if (spanner_staff == this_staff || spanner_staff->is_linked(this_staff)) {
                return to_whammy_bar(spanner);
            }
        }
    }

    return nullptr;
}

void GuitarBend::update_hold_line(rendering::score::LayoutDataStore &store) const {
    LayoutData *data = store.mut_data(*this);
    Note *start_of_hold = nullptr;
    Note *end_of_hold = nullptr;

    bool is_dip_with_vibrato = bend_type() == GuitarBendType::DIP && dip_vibrato_type() != VibratoType::NONE;
    bool can_have_hold_line = is_dip_with_vibrato || (staff_type()->is_tab_staff() && !is_full_release() &&
                                                      bend_type() != GuitarBendType::SCOOP && bend_type() != GuitarBendType::DIP);
    if (is_dive()) {
        can_have_hold_line &= start_note() && start_note() == start_note()->chord()->up_note();
    }

    bool needs_hold_line = false;
    if (can_have_hold_line) {
        start_of_hold = end_note();
        end_of_hold = start_of_hold;

        GuitarBend *following_pre_dive = find_following_pre_bend_or_dive();
        end_of_hold = following_pre_dive ? following_pre_dive->start_note() : start_of_hold;

        if (end_of_hold == start_of_hold) {
            while (end_of_hold->tie_for() && end_of_hold->tie_for()->end_note()) {
                end_of_hold = end_of_hold->tie_for()->end_note();
            }
        }

        if (is_dive()) {
            GuitarBend *bend_f = end_of_hold->bend_for();
            while (bend_f && !bend_f->is_dive() && !bend_f->overlapping_bend_or_dive() && bend_f->end_note() != end_of_hold) {
                end_of_hold = bend_f->end_note();
                bend_f = end_of_hold->bend_for();
            }
        } else {
            GuitarBend *dive_f = end_of_hold->dive_for();
            while (dive_f && !dive_f->overlapping_bend_or_dive() && dive_f->end_note() != end_of_hold) {
                end_of_hold = dive_f->end_note();
                dive_f = end_of_hold->dive_for();
            }
        }

        if (show_hold_line() == GuitarBendShowHoldLine::AUTO) {
            needs_hold_line = end_of_hold != start_of_hold;
        } else {
            needs_hold_line = show_hold_line() == GuitarBendShowHoldLine::SHOW;
        }
        needs_hold_line |= is_dip_with_vibrato;
    }

    if (!needs_hold_line) {
        erase_hold_segments(store);
        data->has_hold_line = false;
        data->hold_start_note = nullptr;
        data->hold_end_note = nullptr;
        data->hold_tick = Fraction(-1, 1);
        data->hold_ticks = Fraction(0, 1);
        return;
    }

    if (end_of_hold == start_of_hold) {
        Chord *guessed_end_chord = start_of_hold->chord()->next();
        if (guessed_end_chord) {
            for (Note *note : guessed_end_chord->notes()) {
                if (note->is_pre_bend_or_dive_start()) {
                    end_of_hold = note;
                    break;
                }
            }
        }
    }

    data->has_hold_line = true;
    data->hold_start_note = start_of_hold;
    data->hold_end_note = end_of_hold;
    data->hold_tick = start_of_hold->tick();
    data->hold_ticks = end_of_hold->tick() - start_of_hold->tick();
    apply_guitar_bend_hold_overrides(*this, store);
}

void GuitarBend::update_hold_line() { update_hold_line(ensure_layout_store()); }

double GuitarBend::line_width() const {
    if (is_dive()) {
        return (staff_type() && staff_type()->is_tab_staff()) ? style().style_absolute(Sid::GUITAR_DIVE_LINE_WIDTH_TAB) :
                                                                style().style_absolute(Sid::GUITAR_DIVE_LINE_WIDTH);
    }

    return (staff_type() && staff_type()->is_tab_staff()) ? style().style_absolute(Sid::GUITAR_BEND_LINE_WIDTH_TAB) :
                                                            style().style_absolute(Sid::GUITAR_BEND_LINE_WIDTH);
}

void GuitarBend::adapt_bends_from_tab_to_standard_staff(const Staff *staff) {
    // On tabs, bends force end notes to be invisible. When switching to
    // normal staff we need to turn all the end notes visible again.

    auto process_bends = [](Chord *chord) {
        for (Note *note : chord->notes()) {
            GuitarBend *bend = note->bend_for();
            if (!bend) {
                continue;
            }
            if (!bend->start_note()->override_bend_visibility_rules()) {
                bend->start_note()->set_visible(true);
            }
            if (!bend->end_note()->override_bend_visibility_rules()) {
                bend->end_note()->set_visible(true);
            }
        }
    };

    staff_idx_t staff_idx = staff->idx();
    track_idx_t start_track = staff2track(staff_idx);
    track_idx_t end_track = start_track + ::engrave::score::voices;
    for (Segment *segment = staff->score()->first_segment(SegmentType::CHORD_REST); segment; segment = segment->next1()) {
        if (!segment->is_chord_rest_type()) {
            continue;
        }
        for (track_idx_t track = start_track; track < end_track; ++track) {
            EngravingItem *item = segment->element(track);
            if (!item || !item->is_chord()) {
                continue;
            }
            Chord *chord = to_chord(item);
            process_bends(chord);
            for (Chord *grace : chord->grace_notes()) {
                process_bends(grace);
            }
        }
    }
}

void GuitarBend::set_bend_type(GuitarBendType t) {
    before_write();
    bend_type_ = t;

    reset_property(Pid::GUITAR_BEND_AMOUNT);
    reset_property(Pid::BEND_START_TIME_FACTOR);
    reset_property(Pid::BEND_END_TIME_FACTOR);
    reset_property(Pid::BEND_TARGET_TIME_FACTOR);
}

void GuitarBend::set_target_time_factor(float f) {
    before_write();
    IF_ASSERT_FAILED(engrave::base::real_is_equal_or_less(f, end_time_factor())) { return; }

    target_time_factor_ = f;
}
} // namespace engrave::score
