module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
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

// #define DEBUG_CLEFS

using namespace engrave::score;

#ifdef DEBUG_CLEFS
#define DUMP_CLEFS(s) dump_clefs(s)
#else
#define DUMP_CLEFS(s)
#endif

namespace engrave::score {
Staff::Staff(Part *parent) : EngravingItem(ElementType::STAFF, parent) {
    color_ = configuration()->default_color();
    init_from_staff_type(0);
}

//   copy ctor

Staff::Staff(const Staff &staff) : EngravingItem(staff) {
    if (is_tx_snapshot_active()) {
        id_ = staff.id_;
        part_ = staff.part_;
        clefs_ = staff.clefs_;
        default_clef_type_ = staff.default_clef_type_;
        keys_ = staff.keys_;
        timesigs_ = staff.timesigs_;
        bar_line_span_ = staff.bar_line_span_;
        bar_line_from_ = staff.bar_line_from_;
        bar_line_to_ = staff.bar_line_to_;
        cutaway_ = staff.cutaway_;
        show_if_entire_system_empty_ = staff.show_if_entire_system_empty_;
        hide_system_bar_line_ = staff.hide_system_bar_line_;
        merge_matching_rests_ = staff.merge_matching_rests_;
        hide_when_empty_ = staff.hide_when_empty_;
        color_ = staff.color_;
        user_dist_ = staff.user_dist_;
        *staff_type_list_ = *staff.staff_type_list_;
        for (loia::usize v = 0; v < ::engrave::score::voices; ++v) {
            channel_list_[v] = staff.channel_list_[v];
            playback_voice_[v] = staff.playback_voice_[v];
        }
        swing_map_ = staff.swing_map_;
        capo_map_ = staff.capo_map_;
        pitch_offset_map_ = staff.pitch_offset_map_;
        visibility_voices_ = staff.visibility_voices_;
        reflect_transposition_in_linked_tab_ = staff.reflect_transposition_in_linked_tab_;
        show_measure_numbers_ = staff.show_measure_numbers_;
        return;
    }

    init(&staff);
    part_ = staff.part_;
}

Staff::~Staff() {
    if (Part *p = part()) {
        p->detach_staff(this);
        part_ = {};
    }
}

Part *Staff::part() const { return resolve(part_); }

void Staff::set_part(Part *p) {
    before_write();
    LOIA_DEBUG_ASSERT(!p || !p->dom_id().is_null());
    part_ = EngravingObject::dom_handle(p);
    if (score() && Score::is_alive(score()) && !score()->spanner_map().empty()) {
        const auto index = idx();
        if (index < score()->nstaves()) score()->spanner_map().change_staff_parts(index, index);
    }
}

staff_idx_t Staff::idx() const { return engrave::base::index_of(score()->staff_ids(), dom_handle<Staff>()); }

Part *Staff::origin_part(const Fraction &tick) const {
    // Hides EngravingItem::originPart, whose track and tick are meaningless for a staff
    // Always returns part of voice 0
    Part *p = part();
    if (!p || !p->is_shared_part()) {
        return p;
    }

    return p->origin_part(staff2track(idx(), 0), tick);
}

void Staff::trigger_layout_impl() { score()->set_layout_all(idx(), this); }

void Staff::trigger_layout(const Fraction &tick) { score()->set_layout(tick, idx()); }

Staff *Staff::find_linked_in_score_impl(const Score *target_score) {
    if (!target_score || !score()) return nullptr;
    Score *mut_target = nullptr;
    for (Score *s : score()->master_score()->score_list()) {
        if (s == target_score) {
            mut_target = s;
            break;
        }
    }
    if (!mut_target) return nullptr;
    for (Staff *staff : mut_target->staves()) {
        if (staff->id() == id()) {
            return staff;
        }
    }
    return nullptr;
}

const Staff *Staff::find_linked_in_score_impl(const Score *score) const {
    if (!score) return nullptr;
    for (const Staff *staff : score->staves()) {
        if (staff->id() == id()) {
            return staff;
        }
    }

    return nullptr;
}

track_idx_t Staff::get_linked_track_in_staff(const Staff *linked_staff, const track_idx_t original_track) const {
    IF_ASSERT_FAILED(linked_staff && original_track != engrave::base::nidx) { return engrave::base::nidx; }

    const Score *this_score = score();
    const Score *linked_staff_score = linked_staff->score();
    staff_idx_t linked_staff_idx = linked_staff->idx();

    if (this_score == linked_staff_score) {
        // For staves linked within the same score, voices are always mapped 1 to 1
        voice_idx_t voice = track2voice(original_track);
        return staff2track(linked_staff_idx, voice);
    }

    // NOTE 1: if linkedStaff has a different id than *this, it means that there isn't direct voice mapping between
    // the two. Example: if we have guitar+TAB in the score, with corresponding guitar+TAB in the part, *this
    // may be the notation-staff of the score and linkedStaff may be the TAB-staff of the part. In that case, the
    // correct voice mapping must be obtained by looking for the staff with same id in thisScore.

    track_idx_t ref_track = original_track;
    if (linked_staff->id() != id()) {
        const Staff *corresponding_staff_in_this_score = linked_staff->find_linked_in_score(this_score);
        if (!corresponding_staff_in_this_score) {
            return engrave::base::nidx;
        }
        voice_idx_t original_voice = track2voice(original_track);
        ref_track = staff2track(corresponding_staff_in_this_score->idx(), original_voice);
    }

    // NOTE 2: TracksMap is a map from a track in the *score* to track(s) in the *part*.
    // If we are in the master score, refTrack corresponds to one of the keys in the map, so we can retrieve
    // the linked tracks by simply querying the map by key. However, if we are in a part, we need to search for
    // refTrack among the *values* of the map, and the corresponding key gives us the linked track in the score.
    // If linkedStaff is *also* in a part, we need to do it in two steps: first find the linked track in the score,
    // then use it to find the linked track in linkeStaff's part.

    if (this_score->is_master()) {
        const TracksMap &tracks_map = linked_staff_score->excerpt()->compute_tracks_mapping();
        loia::Vec<track_idx_t> linked_tracks = engrave::base::values(tracks_map, ref_track);
        for (track_idx_t track : linked_tracks) {
            if (track2staff(track) == linked_staff_idx) {
                return track;
            }
        }

        return engrave::base::nidx;
    }

    const TracksMap &this_tracks_map = this_score->excerpt()->compute_tracks_mapping();
    track_idx_t linked_track_in_score = engrave::base::nidx;
    for (auto pair : this_tracks_map) {
        track_idx_t track_in_score = pair.first;
        loia::Vec<track_idx_t> tracks_in_part = engrave::base::values(this_tracks_map, track_in_score);
        for (track_idx_t track_in_part : tracks_in_part) {
            if (track_in_part == ref_track) {
                linked_track_in_score = track_in_score;
                break;
            }
        }
        if (linked_track_in_score != engrave::base::nidx) {
            break;
        }
    }

    if (linked_staff_score->is_master() || linked_track_in_score == engrave::base::nidx) {
        return linked_track_in_score;
    }

    const TracksMap &linked_tracks_map = linked_staff_score->excerpt()->compute_tracks_mapping();
    loia::Vec<track_idx_t> linked_tracks = engrave::base::values(linked_tracks_map, linked_track_in_score);
    for (track_idx_t track : linked_tracks) {
        if (track2staff(track) == linked_staff_idx) {
            return track;
        }
    }

    return engrave::base::nidx;
}

bool Staff::track_has_links_in_voice_zero(track_idx_t track) const {
    for (const Staff *linked_staff : staff_list()) {
        track_idx_t linked_track = get_linked_track_in_staff(linked_staff, track);
        if (linked_track != engrave::base::nidx && track2voice(linked_track) == 0) {
            return true;
        }
    }

    return false;
}

bool Staff::should_show_measure_numbers() const {
    MeasureNumberPlacement placement_mode = style().style_v(Sid::MEASURE_NUMBER_PLACEMENT_MODE).value<MeasureNumberPlacement>();
    switch (placement_mode) {
        case MeasureNumberPlacement::ABOVE_SYSTEM: return score()->staves().front() == this;
        case MeasureNumberPlacement::BELOW_SYSTEM: return score()->staves().back() == this;
        case MeasureNumberPlacement::ON_SYSTEM_OBJECT_STAVES: {
            bool is_top_stave = score()->staves().front() == this;
            return (is_top_stave && show_measure_numbers_ != AutoOnOff::OFF) ||
                   (is_system_object_staff() && show_measure_numbers_ == AutoOnOff::ON);
        }
        case MeasureNumberPlacement::ON_ALL_STAVES: return show();
    }

    return false;
}

bool Staff::is_last_of_score() const { return score()->staves().empty() ? false : score()->staves().back() == this; }

bool Staff::is_system_object_staff() const {
    return score() && engrave::base::contains(score()->system_object_staff_ids(), dom_handle<Staff>());
}

bool Staff::has_system_objects_below_bottom_staff() const {
    return is_system_object_staff() && is_last_of_score() && style().style_b(Sid::SYSTEM_OBJECTS_BELOW_BOTTOM_STAFF);
}

loia::String Staff::individual_staff_name_long(const Fraction &tick) const {
    IF_ASSERT_FAILED(part()) { return loia::String(); }

    return staff_type(tick)->long_name();
}

loia::String Staff::individual_staff_name_short(const Fraction &tick) const {
    IF_ASSERT_FAILED(part()) { return loia::String(); }

    return staff_type(tick)->short_name();
}

bool Staff::playback_voice(int voice) const { return playback_voice_[voice]; }

void Staff::set_playback_voice(int voice, bool val) {
    before_write();
    playback_voice_[voice] = val;
}

const loia::Array<bool, voices> &Staff::visibility_voices() const { return visibility_voices_; }

bool Staff::is_voice_visible(voice_idx_t voice) const {
    if (voice >= ::engrave::score::voices) {
        return false;
    }

    return visibility_voices_[voice];
}

void Staff::set_voice_visible(voice_idx_t voice, bool visible) {
    before_write();
    if (voice >= ::engrave::score::voices) {
        return;
    }

    visibility_voices_[voice] = visible;
}

bool Staff::can_disable_voice() const {
    auto voices = visibility_voices();
    int count_of_visible_voices = 0;
    for (loia::usize i = 0; i < voices.size(); ++i) {
        if (voices[i]) {
            count_of_visible_voices++;
        }
    }

    return count_of_visible_voices > 1;
}

void Staff::update_visibility_voices(const Staff *master_staff, const TracksMap &tracks) {
    before_write();
    if (tracks.empty()) {
        visibility_voices_ = {true, true, true, true};
        return;
    }

    loia::Array<bool, ::engrave::score::voices> voices{false, false, false, false};

    staff_idx_t master_staff_idx = master_staff->idx();
    staff_idx_t staff_idx = idx();

    voice_idx_t voice_index = 0;
    for (voice_idx_t voice = 0; voice < ::engrave::score::voices; voice++) {
        loia::Vec<track_idx_t> master_staff_tracks =
            engrave::base::values(tracks, master_staff_idx * ::engrave::score::voices + voice % ::engrave::score::voices);
        bool is_voice_visible =
            engrave::base::contains(master_staff_tracks, staff_idx * ::engrave::score::voices + voice_index % ::engrave::score::voices);
        if (is_voice_visible) {
            voices[voice] = true;
            voice_index++;
        }
    }

    visibility_voices_ = voices;
}

bool Staff::reflect_transposition_in_linked_tab() const { return reflect_transposition_in_linked_tab_; }

void Staff::set_reflect_transposition_in_linked_tab(bool reflect) {
    before_write();
    reflect_transposition_in_linked_tab_ = reflect;
}

loia::String Staff::part_name() const { return part()->part_name(); }

//   Staff::clefType

ClefTypeList Staff::rendered_clef_type(const Fraction &tick) const {
    Part *p = part();
    if (p && p->is_shared_part()) {
        if (const auto *origin = to_shared_part(p)->origin_part_for_staff(idx(), tick); origin && !origin->staves().empty())
            return origin->staves().front()->clef_type(tick);
    }
    return clef_type(tick);
}

ClefTypeList Staff::clef_type(const Fraction &tick) const {

    ClefTypeList ct = clefs_.clef(tick.ticks());
    if (ct.concert_clef == ClefType::INVALID) {
        // Clef compatibility based on instrument (override StaffGroup)
        StaffGroup staff_group = staff_type(tick)->group();
        if (staff_group != StaffGroup::TAB) {
            staff_group = origin_part(tick)->instrument(tick)->use_drumset() ? StaffGroup::PERCUSSION : StaffGroup::STANDARD;
        }

        switch (staff_group) {
            case StaffGroup::TAB: {
                ClefType sct = ClefType(style().style_i(Sid::TAB_CLEF));
                ct = staff_type(tick)->lines() <= 4 ? ClefTypeList(sct == ClefType::TAB ? ClefType::TAB4 : ClefType::TAB4_SERIF) :
                                                      ClefTypeList(sct == ClefType::TAB ? ClefType::TAB : ClefType::TAB_SERIF);
            } break;
            case StaffGroup::STANDARD:
            case StaffGroup::JIANPU: ct = default_clef_type(); break;
            case StaffGroup::PERCUSSION: ct = ClefTypeList(ClefType::PERC); break;
        }
    }
    return ct;
}

//   Staff::clef

ClefType Staff::clef(const Fraction &tick) const {
    ClefTypeList c = clef_type(tick);
    return style().style_b(Sid::CONCERT_PITCH) ? c.concert_clef : c.transposing_clef;
}

//   Staff::nextClefTick
//
//    return the tick of next clef after tick
//    return last tick of score if not found

Fraction Staff::next_clef_tick(const Fraction &tick) const {
    Fraction t = Fraction::from_ticks(clefs_.next_clef_tick(tick.ticks()));
    return t != Fraction(-1, 1) ? t : score()->end_tick();
}

//   Staff::currentClefTick
//
//    return the tick position of the clef currently
//    in effect at tick
//    return 0, if no such clef

Fraction Staff::current_clef_tick(const Fraction &tick) const { return Fraction::from_ticks(clefs_.current_clef_tick(tick.ticks())); }

#ifndef NDEBUG
void Staff::dump_clefs(const char *title) const {
    LOGD("(%zd): %s", clefs_.size(), title);
    for (auto &i : clefs_) {
        LOGD("  %d: %d %d", i.first, int(i.second.concert_clef), int(i.second.transposing_clef));
    }
}

void Staff::dump_keys(const char *title) const {
    LOGD("(%zd): %s", keys_.size(), title);
    for (auto &i : keys_) {
        LOGD("  %d: %d", i.first, int(i.second.key()));
    }
}

void Staff::dump_time_sigs(const char *title) const {
    LOGD("size (%zd) staffIdx %zu: %s", timesigs_.size(), idx(), title);
    for (const auto &i : timesigs_) {
        if (const TimeSig *ts = resolve(i.second)) {
            LOGD("  %d: %d/%d", i.first, ts->sig().numerator(), ts->sig().denominator());
        }
    }
}

#endif

void Staff::set_clef(Clef *clef) {
    before_write();
    if (clef->generated()) {
        return;
    }
    Fraction tick = clef->segment()->tick();
    for (Segment *s = clef->segment()->next1(); s && s->tick() == tick; s = s->next1()) {
        if ((s->segment_type() == SegmentType::CLEF || s->segment_type() == SegmentType::HEADER_CLEF) && s->element(clef->track()) &&
            !s->element(clef->track())->generated()) {
            // adding this clef has no effect on the clefs list
            return;
        }
    }
    clefs_.set_clef(clef->segment()->tick().ticks(), clef->clef_type_list());
    DUMP_CLEFS("setClef");
}

void Staff::remove_clef(const Clef *clef) {
    before_write();
    if (clef->generated()) {
        return;
    }
    Fraction tick = clef->segment()->tick();
    for (Segment *s = clef->segment()->next1(); s && s->tick() == tick; s = s->next1()) {
        if ((s->segment_type() == SegmentType::CLEF || s->segment_type() == SegmentType::HEADER_CLEF) && s->element(clef->track()) &&
            !s->element(clef->track())->generated()) {
            // removal of this clef has no effect on the clefs list
            return;
        }
    }
    clefs_.erase(clef->segment()->tick().ticks());
    for (Segment *s = clef->segment()->prev1(); s && s->tick() == tick; s = s->prev1()) {
        if ((s->segment_type() == SegmentType::CLEF || s->segment_type() == SegmentType::HEADER_CLEF) && s->element(clef->track()) &&
            !s->element(clef->track())->generated()) {
            // a previous clef at the same tick position gets valid
            clefs_.set_clef(tick.ticks(), to_clef(s->element(clef->track()))->clef_type_list());
            break;
        }
    }
    DUMP_CLEFS("removeClef");
}

Fraction Staff::time_stretch(const Fraction &tick) const {
    TimeSig *timesig = time_sig(tick);
    return timesig ? timesig->stretch() : Fraction(1, 1);
}

//    lookup time signature before or at tick

TimeSig *Staff::rendered_time_sig(const Fraction &tick) const {
    Part *p = part();
    if (p && p->is_shared_part()) {
        if (const auto *origin = to_shared_part(p)->origin_part_for_staff(idx(), tick); origin && !origin->staves().empty())
            return origin->staves().front()->time_sig(tick);
    }
    return time_sig(tick);
}

TimeSig *Staff::time_sig(const Fraction &tick) const {

    auto i = timesigs_.upper_bound(tick.ticks());
    if (i != timesigs_.begin()) {
        --i;
    }
    if (i == timesigs_.end()) {
        return nullptr;
    } else if (tick < Fraction::from_ticks(i->first)) {
        return nullptr;
    }
    return resolve(i->second);
}

//    lookup time signature at tick or after

TimeSig *Staff::next_time_sig(const Fraction &tick) const {
    auto i = timesigs_.lower_bound(tick.ticks());
    return (i == timesigs_.end()) ? nullptr : resolve(i->second);
}

//
//    return the tick position of the time sig currently
//    in effect at tick

Fraction Staff::current_time_sig_tick(const Fraction &tick) const {
    if (timesigs_.empty()) {
        return Fraction(0, 1);
    }
    auto i = timesigs_.upper_bound(tick.ticks());
    if (i == timesigs_.begin()) {
        return Fraction(0, 1);
    }
    --i;
    return Fraction::from_ticks(i->first);
}

const Groups &Staff::group(const Fraction &tick) const {
    TimeSig *ts = time_sig(tick);
    if (ts) {
        if (!ts->groups().empty()) {
            return ts->groups();
        }
        return Groups::endings(ts->sig());
    }
    const Measure *m = score()->tick2measure(tick);
    return Groups::endings(m ? m->timesig() : Fraction(4, 4));
}

void Staff::add_time_sig(TimeSig *timesig) {
    before_write();
    if (timesig->is_layout_copy() || timesig->segment()->segment_type() != SegmentType::TIME_SIG) return;
    const int key = timesig->tick().ticks();
    const Fraction prev_stretch = time_stretch(Fraction::from_ticks(key));
    const bool new_key = timesigs_.find(key) == timesigs_.end();
    if (!prev_stretch.identical(timesig->stretch()) || (new_key && !prev_stretch.identical(Fraction(1, 1)))) {
        record_rhythm_write(*timesig);
    }
    timesigs_[key] = EngravingObject::dom_handle(timesig);
}

void Staff::remove_time_sig(TimeSig *timesig) {
    before_write();
    if (!timesig || timesig->is_layout_copy()) return;
    record_rhythm_write(*timesig);
    const TimeSigId target = EngravingObject::dom_handle(timesig);
    if (Segment *seg = timesig->segment()) {
        if (seg->segment_type() != SegmentType::TIME_SIG) return;
        const auto found = timesigs_.find(timesig->tick().ticks());
        if (found != timesigs_.end() && found->second == target) timesigs_.erase(found);
        return;
    }
    for (auto it = timesigs_.begin(); it != timesigs_.end(); ++it) {
        if (it->second == target) {
            timesigs_.erase(it);
            return;
        }
    }
}

void Staff::clear_time_sig() {
    before_write();
    // Full anchor normalization rebuilds this map. Replacing a sequence
    // of identity stretches cannot affect any duration reader.
    for (const auto &[tick, id] : timesigs_) {
        if (const auto *sig = resolve(id); !sig || !sig->stretch().identical(Fraction(1, 1))) {
            record_rhythm_write(*this);
            break;
        }
    }
    timesigs_.clear();
}

//   Staff::transpose
//
//    actual staff transposioton at tick
//    (taking key into account)

Interval Staff::transpose(const Fraction &tick) const {
    // get real transposition

    const Part *p = origin_part(tick);
    Interval v = p->instrument(tick)->transpose();
    if (v.is_zero()) {
        return v;
    }
    Key c_key = concert_key(tick);
    v.flip();
    Key t_key = Transpose::transpose_key(c_key, v, p->prefer_sharp_flat());
    v.flip();

    int chromatic = (7 * (static_cast<int>(c_key) - static_cast<int>(t_key))) % 12;
    if (chromatic < 0) {
        chromatic += 12;
    }
    int diatonic = (4 * (static_cast<int>(c_key) - static_cast<int>(t_key))) % 7;
    if (diatonic < 0) {
        diatonic += 7;
    }

    if (v.chromatic < 0 || v.diatonic < 0) {
        chromatic -= 12;
        diatonic -= 7;
    }

    v.chromatic = v.chromatic - (v.chromatic % 12) + (chromatic % 12);
    v.diatonic = v.diatonic - (v.diatonic % 7) + (diatonic % 7);

    return v;
}

//   Staff::keySigEvent
//
//    locates the key sig currently in effect at tick

KeySigEvent Staff::rendered_key_sig_event(const Fraction &tick) const {
    Part *p = part();
    if (p && p->is_shared_part()) {
        if (const auto *origin = to_shared_part(p)->origin_part_for_staff(idx(), tick); origin && !origin->staves().empty())
            return origin->staves().front()->key_sig_event(tick);
    }
    return key_sig_event(tick);
}

KeySigEvent Staff::key_sig_event(const Fraction &tick) const {

    auto event = keys_.key(tick.ticks());
    if (keys_.upper_bound(tick.ticks()) == keys_.begin() && part() && part()->instrument(tick) &&
        !score()->style().style_b(Sid::CONCERT_PITCH)) {
        auto interval = part()->instrument(tick)->transpose();
        interval.flip();
        event.set_key(Transpose::transpose_key(Key::C, interval, part()->prefer_sharp_flat()));
    }
    return event;
}

void Staff::set_key(const Fraction &tick, KeySigEvent k) {
    before_write();
    keys_.set_key(tick.ticks(), k);
}

void Staff::remove_key(const Fraction &tick) {
    before_write();
    keys_.erase(tick.ticks());
}

KeySigEvent Staff::prev_key(const Fraction &tick) const { return keys_.prev_key(tick.ticks()); }

//   Staff::nextKeyTick
//
//    return the tick at which the key sig after tick is located
//    return 0, if no such a key sig

Fraction Staff::next_key_tick(const Fraction &tick) const {
    Fraction t = Fraction::from_ticks(keys_.next_key_tick(tick.ticks()));
    return t != Fraction(-1, 1) ? t : score()->end_tick();
}

//   Staff::currentKeyTick
//
//    return the tick position of the key currently
//    in effect at tick
//    return 0, if no such a key sig

Fraction Staff::current_key_tick(const Fraction &tick) const { return Fraction::from_ticks(keys_.current_key_tick(tick.ticks())); }

double Staff::staff_height() const { return staff_height(Fraction(0, 1)); }

// A staff without lines (Jianpu) is as high as a one-line staff, not one line distance below zero.
double Staff::staff_height(const Fraction &tick) const {
    return loia::max(lines(tick) - 1, 0) * spatium(tick) * staff_type(tick)->line_distance().val();
}

double Staff::spatium(const Fraction &tick) const { return style().spatium() * staff_mag(tick); }

double Staff::spatium(const EngravingItem *e) const { return style().spatium() * staff_mag(e); }

double Staff::staff_mag(const StaffType *stt) const {
    return (stt->is_small() ? style().style_d(Sid::SMALL_STAFF_MAG) : 1.0) * stt->user_mag();
}

double Staff::staff_mag(const Fraction &tick) const { return staff_mag(staff_type(tick)); }

double Staff::staff_mag(const EngravingItem *element) const { return staff_mag(staff_type_for_element(element)); }

SwingParameters Staff::swing(const Fraction &tick) const {
    SwingParameters sp;
    int swing_unit = 0;
    DurationType unit = TConv::from_xml(style().style_st(Sid::SWING_UNIT).view(), DurationType::V_INVALID);
    int swing_ratio = style().style_i(Sid::SWING_RATIO);
    if (unit == DurationType::V_EIGHTH) {
        swing_unit = Constants::division / 2;
    } else if (unit == DurationType::V_16TH) {
        swing_unit = Constants::division / 4;
    } else if (unit == DurationType::V_ZERO) {
        swing_unit = 0;
    }
    sp.swing_ratio = swing_ratio;
    sp.swing_unit = swing_unit;
    if (swing_map_.empty()) {
        return sp;
    }

    auto it = engrave::base::find_less_or_equal(swing_map_, tick.ticks());
    return it == swing_map_.cend() ? sp : it->second;
}

const CapoParams &Staff::capo(const Fraction &tick) const {
    static const CapoParams dummy;
    if (capo_map_.empty()) {
        return dummy;
    }

    auto it = engrave::base::find_less_or_equal(capo_map_, tick.ticks());
    return it == capo_map_.cend() ? dummy : it->second;
}

void Staff::insert_capo_params(const Fraction &tick, const CapoParams &params, bool ignore_notation_update) {
    before_write();
    if (ignore_notation_update) {
        capo_map_.insert_or_assign(tick.ticks(), params);
        return;
    }
    const CapoParams new_params = params;
    auto is_need_update = [](const CapoParams &old_params, const CapoParams &next_params) -> bool {
        return !(old_params.active == next_params.active && old_params.transpose_mode == next_params.transpose_mode &&
                 old_params.fret_position == next_params.fret_position && old_params.ignored_strings == next_params.ignored_strings);
    };

    int start_tick = tick.ticks();
    int end_tick = -1;

    if (auto it = capo_map_.find(start_tick); it == capo_map_.end()) {
        auto result = capo_map_.insert({start_tick, new_params});
        auto next_it = result.first;
        if (++next_it != capo_map_.end()) {
            end_tick = next_it->first;
        }
        if (result.first != capo_map_.begin()) {
            auto prev_it = result.first;
            --prev_it;
            CapoParams old_params = prev_it->second;
            // We don't need to apply any changes if the previous capo is inactive
            if (old_params.active) {
                EditCapo::update_notation_for_capo_change(old_params, new_params, this, start_tick, end_tick);
            }
            // This is an undo action
        } else if (CapoParams::TransposeMode::PLAYBACK_ONLY != new_params.transpose_mode && new_params.active) {
            CapoParams old_params;
            old_params.transpose_mode = CapoParams::TransposeMode::PLAYBACK_ONLY;
            old_params.fret_position = new_params.fret_position;
            old_params.active = new_params.active;
            old_params.ignored_strings = new_params.ignored_strings;
            EditCapo::update_notation_for_capo_change(old_params, new_params, this, start_tick, end_tick);
        }
    } else {
        CapoParams old_params = it->second;
        if (!is_need_update(old_params, new_params)) {
            return;
        }
        it->second = new_params;
        auto next_it = it;
        if (++next_it != capo_map_.end()) {
            end_tick = next_it->first;
        }
        EditCapo::update_notation_for_capo_change(old_params, new_params, this, start_tick, end_tick);
    }
}

void Staff::remove_capo_params(const engrave::score::Fraction &tick) {
    before_write();
    const int start_tick = tick.ticks();

    const auto it = capo_map_.find(start_tick);
    IF_ASSERT_FAILED(it != capo_map_.end()) {
        LOGE() << "Key must exist in capo map!";
        return;
    }

    auto next_capo_it = it;
    ++next_capo_it;
    const int end_tick = next_capo_it == capo_map_.end() ? -1 : next_capo_it->first;

    CapoParams revert_params;
    revert_params.fret_position = it->second.fret_position;

    CapoParams old_params = it->second;
    // If this capo is inactive, it is treated as PLAYBACK_ONLY mode capo
    if (!old_params.active) {
        old_params.transpose_mode = CapoParams::TransposeMode::PLAYBACK_ONLY;
    }

    if (it != capo_map_.begin()) {
        auto prev_it = it;
        --prev_it;
        revert_params = prev_it->second;
        // If not active, treat as PLAYBACK_ONLY
        if (!revert_params.active) {
            revert_params.transpose_mode = CapoParams::TransposeMode::PLAYBACK_ONLY;
        }
    }
    EditCapo::update_notation_for_capo_change(old_params, revert_params, this, start_tick, end_tick);

    capo_map_.erase(start_tick);
}

bool Staff::should_merge_matching_rests() const {
    return merge_matching_rests() == AutoOnOff::ON ||
           (merge_matching_rests() == AutoOnOff::AUTO && style().value(Sid::MERGE_MATCHING_RESTS).to_bool());
}

int Staff::channel(const Fraction &tick, voice_idx_t voice) const {
    const loia::BTreeMap<int, int> &map = channel_list_[voice];
    if (map.empty()) {
        return 0;
    }

    auto it = engrave::base::find_less_or_equal(map, tick.ticks());
    return it == map.cend() ? 0 : it->second;
}

//    returns logical line number of middle staff line

int Staff::middle_line(const Fraction &tick) const { return staff_type(tick)->middle_line(); }

//    returns logical line number of bottom staff line

int Staff::bottom_line(const Fraction &tick) const { return staff_type(tick)->bottom_line(); }

bool Staff::stemless(const Fraction &tick) const { return staff_type(tick)->stemless(); }

void Staff::set_slash_style(const Fraction &tick, bool val) {
    before_write();
    staff_type(tick)->set_stemless(val);
}

///   if there are linked staves, the primary staff is
///   the one who is played back and it's not a tab staff
///   because we don't have enough information  to play
///   e.g ornaments. NOTE: it's not necessarily the top staff!

bool Staff::is_primary_staff() const {
    if (!has_links()) {
        return true;
    }

    loia::Vec<const Staff *> linked_staves_in_this_score;
    loia::Vec<const Staff *> linked_non_tab_staves_in_this_score;

    for (const EngravingObject *linked : link_list()) {
        const Staff *staff = to_staff(linked);

        if (staff->score() == score()) {
            linked_staves_in_this_score.push_back(staff);

            if (!staff->is_tab_staff(Fraction(0, 1))) {
                linked_non_tab_staves_in_this_score.push_back(staff);
            }
        }
    }

    IF_ASSERT_FAILED(!linked_staves_in_this_score.empty()) { return true; }

    if (!linked_non_tab_staves_in_this_score.empty()) {
        return linked_non_tab_staves_in_this_score.front() == this;
    }

    return linked_staves_in_this_score.front() == this;
}

const StaffType *Staff::staff_type(const Fraction &tick) const { return &staff_type_list_->staff_type(tick); }

const StaffType *Staff::const_staff_type(const Fraction &tick) const { return &staff_type_list_->staff_type(tick); }

StaffType *Staff::staff_type(const Fraction &tick) { return &staff_type_list_->staff_type(tick); }

const StaffType *Staff::staff_type_for_element(const EngravingItem *e) const {
    if (staff_type_list_->unique_staff_type()) {
        // if one staff type spans for the entire staff, optimize by omitting a call to `tick()`
        return &staff_type_list_->staff_type({0, 1});
    }
    // Handle items at the last tick of measures as StaffTypeList::staffType rounds up
    const Measure *measure = e->find_measure();
    const Fraction tick = measure ? measure->tick() : e->tick();
    return &staff_type_list_->staff_type(tick);
}

bool Staff::is_staff_type_start_from(const Fraction &tick) const { return staff_type_list_->is_staff_type_start_from(tick); }

void Staff::move_staff_type(const Fraction &from, const Fraction &to) {
    staff_type_list_->move_staff_type(from, to);
    staff_type_list_changed(from);
}

loia::Pair<int, int> Staff::staff_type_range(const Fraction &tick) const { return staff_type_list_->staff_type_range(tick); }

//    Signal that the staffTypeList has changed at
//    position tick. Update layout range.

void Staff::staff_type_list_changed(const Fraction &tick) {
    loia::Pair<int, int> range = staff_type_list_->staff_type_range(tick);

    if (range.first < 0) {
        trigger_layout(Fraction(0, 1));
    } else {
        trigger_layout(Fraction::from_ticks(range.first));
    }

    if (range.second < 0) {
        // When reading a score and there is a Staff Change on the first
        // measure, there are no measures yet and nothing to layout.
        if (score()->last_measure()) {
            trigger_layout(score()->last_measure()->end_tick());
        }
    } else {
        trigger_layout(Fraction::from_ticks(range.second));
    }
}

StaffType *Staff::set_staff_type(const Fraction &tick, const StaffType &nst) {
    before_write();
    StaffType *stt = staff_type_list_->set_staff_type(tick, nst);
    stt->set_score(score());
    return stt;
}

void Staff::remove_staff_type(const Fraction &tick) {
    before_write();
    double old = spatium(tick);
    const bool removed = staff_type_list_->remove_staff_type(tick);
    if (!removed) {
        return;
    }
    set_local_spatium(old, spatium(tick), tick);
    staff_type_list_changed(tick);
}

void Staff::init(const InstrumentTemplate *t, const StaffType *staff_type, staff_idx_t template_staff_idx) {
    // Initialises a staff from an InstrumentTemplate and StaffType. The staff MUST be added to the score already.
    LOIA_DEBUG_ASSERT(idx() != engrave::base::nidx);
    // set staff-type-independent parameters
    const StaffType *pst = staff_type ? staff_type : t->staff_type_preset;
    if (!pst) {
        pst = StaffType::get_default_preset(t->staff_group);
    }

    const staff_idx_t staff_idx = idx() != engrave::base::nidx ? idx() : score()->nstaves();

    StaffType *stt = set_staff_type(Fraction(0, 1), *pst);
    if (template_staff_idx >= ::engrave::score::max_staves) {
        stt->set_small(false);
    } else {
        stt->set_small(t->small_staff[template_staff_idx]);
        EditStaffBrackets::set_bracket_type(score(), staff_idx, 0, t->bracket[template_staff_idx]);
        EditStaffBrackets::set_bracket_span(score(), staff_idx, 0, t->bracket_span[template_staff_idx]);
        set_bar_line_span(t->barline_span[template_staff_idx]);
    }
    set_default_clef_type(t->clef_type(template_staff_idx));
}

void Staff::init(const Staff *s) {
    before_write();
    id_ = s->id_;

    set_staff_type(Fraction(0, 1), s->staff_type_list_->staff_type(Fraction(0, 1)));
    for (const auto &st_pair : s->staff_type_list_->staff_type_changes()) {
        const StaffType &st = st_pair.second.value;
        StaffType new_staff_type(st);
        set_staff_type(Fraction::from_ticks(st_pair.first), new_staff_type);
    }

    set_default_clef_type(s->default_clef_type());
    bar_line_from_ = s->bar_line_from_;
    bar_line_to_ = s->bar_line_to_;
    hide_when_empty_ = s->hide_when_empty_;
    cutaway_ = s->cutaway_;
    show_if_entire_system_empty_ = s->show_if_entire_system_empty_;
    hide_system_bar_line_ = s->hide_system_bar_line_;
    merge_matching_rests_ = s->merge_matching_rests_;
    color_ = s->color_;
    user_dist_ = s->user_dist_;
    visibility_voices_ = s->visibility_voices_;
    capo_map_ = s->capo_map_;
}

const ID &Staff::id() const { return id_; }

void Staff::set_id(const ID &id) {
    before_write();
    id_ = id;
}

void Staff::init_from_staff_type(const StaffType *staff_type) {
    // get staff type if given (if none, get default preset for default staff group)
    if (!staff_type) {
        staff_type = StaffType::get_default_preset(StaffGroup::STANDARD);
    }

    // use selected staff type
    set_staff_type(Fraction(0, 1), *staff_type);
}

bool Staff::show() const { return part()->show() && visible(); }

bool Staff::layout_show() const { return part()->layout_show() && visible(); }

bool Staff::gen_key_sig() {
    if (const_staff_type(Fraction(0, 1))->group() == StaffGroup::TAB) {
        return false;
    } else {
        return const_staff_type(Fraction(0, 1))->gen_keysig();
    }
}

bool Staff::show_ledger_lines(const Fraction &tick) const { return staff_type(tick)->show_ledger_lines(); }

Color Staff::color(const Fraction &tick) const { return staff_type(tick)->color(); }

void Staff::set_color(const Fraction &tick, const Color &val) {
    before_write();
    staff_type(tick)->set_color(val);
}

void Staff::update_ottava() {
    before_write();
    staff_idx_t staff_idx = idx();
    pitch_offset_map_.clear();

    struct Span {
        int start;
        int end;
        int shift;
    };

    loia::Vec<Span> spans;
    loia::Vec<int> points;
    for (auto i : score()->spanner()) {
        const Spanner *s = i.second;
        if (s->is_ottava() && s->staff_idx() == staff_idx && s->play_spanner()) {
            const Ottava *o = to_ottava(s);
            const int start = o->tick().ticks();
            const int end = o->tick2().ticks();
            if (start >= end) continue;
            spans.push_back({start, end, o->pitch_shift()});
            points.push_back(start);
            points.push_back(end);
        }
    }
    if (spans.empty()) return;
    loia::sort(points.begin(), points.end());
    points.erase(loia::unique(points.begin(), points.end()), points.end());
    for (int tick : points) {
        int shift = 0;
        int best_start = -1;
        for (const Span &span : spans) {
            if (span.start <= tick && tick < span.end && span.start >= best_start) {
                best_start = span.start;
                shift = span.shift;
            }
        }
        pitch_offset_map_[tick] = shift;
    }
}

int Staff::pitch_offset(const Fraction &tick) const {
    if (pitch_offset_map_.empty()) {
        return 0;
    }

    const auto it = engrave::base::find_less_or_equal(pitch_offset_map_, tick.ticks());
    return it == pitch_offset_map_.cend() ? 0 : it->second;
}

void Staff::insert_time(const Fraction &tick, const Fraction &len) {
    before_write();
    if (len.is_zero()) {
        return;
    }

    // move all keys and clefs >= tick

    if (len < Fraction(0, 1)) {
        // remove entries between tickpos >= tick and tickpos < (tick+len)
        keys_.erase(keys_.lower_bound(tick.ticks()), keys_.lower_bound((tick - len).ticks()));
        clefs_.erase(clefs_.lower_bound(tick.ticks()), clefs_.lower_bound((tick - len).ticks()));
    }

    KeyList kl2;
    const auto first_key = keys_.lower_bound(tick.ticks());
    auto key = first_key;
    for (; key != keys_.end(); ++key) {
        const Fraction shifted = Fraction::from_ticks(key->first) + len;
        if (shifted >= score()->end_tick()) break;
        kl2.emplace(shifted.ticks(), key->second);
    }
    keys_.erase(first_key, key);
    keys_.insert(kl2.begin(), kl2.end());

    // check if there is a clef at the end of measure
    // before tick
    Clef *clef = 0;
    Measure *m = score()->tick2measure(tick);
    if (m && (m->tick() == tick) && (m->prev_measure())) {
        m = m->prev_measure();
        Segment *s = m->find_segment(SegmentType::CLEF, tick);
        if (s) {
            track_idx_t track = idx() * ::engrave::score::voices;
            clef = to_clef(s->element(track));
        }
    }

    ClefList cl2;
    auto first_clef = clefs_.lower_bound(tick.ticks());
    if (clef && first_clef != clefs_.end() && tick == Fraction::from_ticks(first_clef->first)) ++first_clef;
    for (auto it = first_clef; it != clefs_.end(); ++it) {
        cl2.set_clef((Fraction::from_ticks(it->first) + len).ticks(), it->second);
    }
    clefs_.erase(first_clef, clefs_.end());
    clefs_.insert(cl2.begin(), cl2.end());

    // check if there is a clef at the end of measure
    // before tick: do not remove from clefs list

    if (clef) {
        set_clef(clef);
    }

    update_ottava();
    DUMP_CLEFS("  insertTime");
}

//    return list of linked staves

template <typename T>
static loia::Vec<T *> linked_staves(T *staff) {
    const auto links = staff->link_list();
    loia::Vec<T *> result;
    result.reserve(links.size());
    for (auto *e : links) result.push_back(to_staff(e));
    return result;
}

loia::Vec<Staff *> Staff::staff_list() { return linked_staves(this); }

loia::Vec<const Staff *> Staff::staff_list() const { return linked_staves(this); }

const Staff *Staff::primary_staff() const {
    if (!has_links()) {
        return nullptr;
    }

    for (auto linked_element : link_list()) {
        const Staff *staff = to_staff(linked_element);
        if (staff && staff->is_primary_staff()) {
            return staff;
        }
    }

    return nullptr;
}

staff_idx_t Staff::rstaff() const { return engrave::base::index_of(part()->staff_ids(), dom_handle<Staff>()); }

bool Staff::is_top() const {
    const Part *p = part();
    if (p->staff_ids().empty()) {
        return false;
    }

    return p->staff_ids().front() == dom_handle<Staff>();
}

PropertyValue Staff::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::SMALL: return staff_type(Fraction(0, 1))->is_small();
        case Pid::MAG: return staff_type(Fraction(0, 1))->user_mag();
        case Pid::LINE_DISTANCE: return staff_type(Fraction(0, 1))->line_distance();
        case Pid::STAFF_INVISIBLE: return staff_type(Fraction(0, 1))->invisible();
        case Pid::HIDE_WHEN_EMPTY: return hide_when_empty_;
        case Pid::STAFF_COLOR: return PropertyValue::from_value(staff_type(Fraction(0, 1))->color());
        case Pid::PLAYBACK_VOICE1: return playback_voice(0);
        case Pid::PLAYBACK_VOICE2: return playback_voice(1);
        case Pid::PLAYBACK_VOICE3: return playback_voice(2);
        case Pid::PLAYBACK_VOICE4: return playback_voice(3);
        case Pid::STAFF_BARLINE_SPAN: return bar_line_span();
        case Pid::STAFF_BARLINE_SPAN_FROM: return bar_line_from();
        case Pid::STAFF_BARLINE_SPAN_TO: return bar_line_to();
        case Pid::STAFF_USERDIST: return user_dist();
        case Pid::GENERATED: return false;
        case Pid::SHOW_MEASURE_NUMBERS: return show_measure_numbers_;
        case Pid::SHOW_IF_ENTIRE_SYSTEM_EMPTY: return show_if_entire_system_empty_;
        case Pid::VISIBLE: return visible();
        case Pid::STAFF_CUTAWAY: return cutaway();
        case Pid::STAFF_HIDE_SYSTEM_BARLINE: return hide_system_bar_line();
        case Pid::STAFF_MERGE_MATCHING_RESTS: return int(merge_matching_rests());
        case Pid::STAFF_REFLECT_TRANSPOSITION: return reflect_transposition_in_linked_tab();
        default: LOGD("unhandled id <%s>", property_name(id)); return PropertyValue();
    }
}

bool Staff::set_property_impl(Pid id, const PropertyValue &v) {
    before_write();
    switch (id) {
        case Pid::SMALL: {
            double spatium_value = spatium(Fraction(0, 1));
            staff_type(Fraction(0, 1))->set_small(v.to_bool());
            set_local_spatium(spatium_value, spatium(Fraction(0, 1)), Fraction(0, 1));
            break;
        }
        case Pid::MAG: {
            double spatium_value = spatium(Fraction(0, 1));
            staff_type(Fraction(0, 1))->set_user_mag(v.to_real());
            set_local_spatium(spatium_value, spatium(Fraction(0, 1)), Fraction(0, 1));
            break;
        }
        case Pid::LINE_DISTANCE: {
            staff_type(Fraction(0, 1))->set_line_distance(v.value<Spatium>());
            break;
        }
        case Pid::HIDE_WHEN_EMPTY: set_hide_when_empty(v.value<AutoOnOff>()); break;
        case Pid::STAFF_COLOR: set_color(Fraction(0, 1), v.value<Color>()); break;
        case Pid::PLAYBACK_VOICE1: set_playback_voice(0, v.to_bool()); break;
        case Pid::PLAYBACK_VOICE2: set_playback_voice(1, v.to_bool()); break;
        case Pid::PLAYBACK_VOICE3: set_playback_voice(2, v.to_bool()); break;
        case Pid::PLAYBACK_VOICE4: set_playback_voice(3, v.to_bool()); break;
        case Pid::STAFF_BARLINE_SPAN: {
            set_bar_line_span(v.to_bool());
            // update non-generated barlines
            track_idx_t track = idx() * ::engrave::score::voices;
            loia::Vec<EngravingItem *> bl_list;
            for (auto *m : score()->measures_view()) {
                Segment *s = m->get_segment_r(SegmentType::END_BAR_LINE, m->ticks());
                if (s && s->element(track)) {
                    bl_list.push_back(s->element(track));
                }
            }
            for (EngravingItem *e : bl_list) {
                if (e && e->is_bar_line() && !e->generated()) {
                    to_bar_line(e)->set_span_staff(bar_line_span());
                }
            }
        } break;
        case Pid::STAFF_BARLINE_SPAN_FROM: set_bar_line_from(v.to_int()); break;
        case Pid::STAFF_BARLINE_SPAN_TO: set_bar_line_to(v.to_int()); break;
        case Pid::STAFF_USERDIST: set_user_dist(v.value<Spatium>()); break;
        case Pid::SHOW_MEASURE_NUMBERS: show_measure_numbers_ = v.value<AutoOnOff>(); break;
        case Pid::SHOW_IF_ENTIRE_SYSTEM_EMPTY: show_if_entire_system_empty_ = v.to_bool(); break;
        case Pid::VISIBLE:
            if (visible() != v.to_bool()) touch_source_subtree(*score());
            set_visible(v.to_bool());
            master_score()->rebuild_midi_mapping();
            break;
        case Pid::STAFF_CUTAWAY:
            if (cutaway() != v.to_bool()) touch_source_subtree(*score());
            set_cutaway(v.to_bool());
            break;
        case Pid::STAFF_HIDE_SYSTEM_BARLINE: set_hide_system_bar_line(v.to_bool()); break;
        case Pid::STAFF_MERGE_MATCHING_RESTS: set_merge_matching_rests(AutoOnOff(v.to_int())); break;
        case Pid::STAFF_REFLECT_TRANSPOSITION: set_reflect_transposition_in_linked_tab(v.to_bool()); break;
        default: LOGD("unhandled id <%s>", property_name(id)); break;
    }
    trigger_layout();
    return true;
}

PropertyValue Staff::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::SMALL: return false;
        case Pid::MAG: return 1.0;
        case Pid::HIDE_WHEN_EMPTY: return AutoOnOff::AUTO;
        case Pid::STAFF_COLOR: return PropertyValue::from_value(configuration()->default_color());
        case Pid::PLAYBACK_VOICE1:
        case Pid::PLAYBACK_VOICE2:
        case Pid::PLAYBACK_VOICE3:
        case Pid::PLAYBACK_VOICE4: return true;
        case Pid::STAFF_BARLINE_SPAN: return false;
        case Pid::STAFF_BARLINE_SPAN_FROM:
        case Pid::STAFF_BARLINE_SPAN_TO: return 0;
        case Pid::STAFF_USERDIST: return 0.0_sp;
        case Pid::SHOW_MEASURE_NUMBERS: return AutoOnOff::AUTO;
        case Pid::SHOW_IF_ENTIRE_SYSTEM_EMPTY: return false;
        case Pid::VISIBLE: return true;
        case Pid::STAFF_CUTAWAY: return false;
        case Pid::STAFF_HIDE_SYSTEM_BARLINE: return false;
        case Pid::STAFF_MERGE_MATCHING_RESTS: return int(AutoOnOff::AUTO);
        case Pid::STAFF_REFLECT_TRANSPOSITION: return true;
        default: LOGD("unhandled id <%s>", property_name(id)); return PropertyValue();
    }
}

void Staff::set_local_spatium(double old_val, double new_val, Fraction tick) {
    before_write();
    const int int_end_tick = staff_type_list_->staff_type_range(tick).second;
    const Fraction etick = (int_end_tick == -1) ? score()->last_measure()->end_tick() : Fraction::from_ticks(int_end_tick);

    staff_idx_t staff_idx = idx();
    track_idx_t start_track = staff_idx * ::engrave::score::voices;
    track_idx_t end_track = start_track + ::engrave::score::voices;
    for (Segment *s = score()->tick2right_segment(tick); s && s->tick() < etick; s = s->next1()) {
        for (EngravingItem *e : s->annotations()) {
            if (e->track() >= start_track && e->track() < end_track) {
                e->local_spatium_changed(old_val, new_val);
            }
        }
        for (track_idx_t track = start_track; track < end_track; ++track) {
            if (s->element(track)) {
                s->element(track)->local_spatium_changed(old_val, new_val);
            }
        }
    }
    auto spanners = score()->spanner_map().find_contained(tick.ticks(), etick.ticks());
    for (auto interval : spanners) {
        Spanner *spanner = interval.value;
        if (spanner->staff_idx() == staff_idx && spanner->is_s_line()) {
            auto *line = static_cast<SLine *>(spanner);
            const double scale = new_val / old_val;
            const loia::usize n = line->value_line_segment_count();
            for (loia::usize i = 0; i < n; ++i) {
                LineSegmentDataBase *seg = line->value_line_segment_at(i);
                seg->offset *= scale;
                seg->offset2 *= scale;
            }
        }
    }
}

bool Staff::is_pitched_staff(const Fraction &tick) const {
    //return staffType(tick)->group() == StaffGroup::STANDARD;
    return staff_type(tick)->group() != StaffGroup::TAB && !origin_part(tick)->instrument(tick)->use_drumset();
}

bool Staff::is_tab_staff(const Fraction &tick) const { return staff_type(tick)->group() == StaffGroup::TAB; }

bool Staff::is_drum_staff(const Fraction &tick) const {
    //check for instrument instead of staffType (for pitched to unpitched instr. changes)
    return origin_part(tick)->instrument(tick)->use_drumset();
}

bool Staff::is_jianpu_staff(const Fraction &tick) const { return staff_type(tick)->is_jianpu_staff(); }

int Staff::lines(const Fraction &tick) const { return staff_type(tick)->lines(); }

void Staff::set_lines(const Fraction &tick, int val) {
    before_write();
    staff_type(tick)->set_lines(val);
}

//    distance between staff lines

double Staff::line_distance(const Fraction &tick) const { return staff_type(tick)->line_distance().val(); }

bool Staff::is_lines_invisible(const Fraction &tick) const { return staff_type(tick)->invisible(); }

void Staff::set_is_lines_invisible(const Fraction &tick, bool val) {
    before_write();
    staff_type(tick)->set_invisible(val);
}
} // namespace engrave::score

ClefType Staff::rendered_clef(const Fraction &tick) const {
    const auto clefs = rendered_clef_type(tick);
    return style().style_b(Sid::CONCERT_PITCH) ? clefs.concert_clef : clefs.transposing_clef;
}

Fraction Staff::rendered_time_stretch(const Fraction &tick) const {
    const auto *signature = rendered_time_sig(tick);
    return signature ? signature->stretch() : Fraction(1, 1);
}
