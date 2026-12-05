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

/**
 \file
 Implementation of most part of class Measure.
*/

#include "measure.h"

#include <loia/btree.h>
#include <loia/utility.h>

#include "../editing/editclef.h"
#include "../editing/editkeysig.h"
#include "../editing/editmeasurerepeat.h"
#include "../editing/editmeasures.h"
#include "../editing/editstaffbrackets.h"
#include "../editing/editsystemlocks.h"
#include "../editing/edittimesig.h"
#include "../editing/inserttime.h"
#include "../editing/mutationsession.h"
#include "accidental.h"
#include "anchors.h"
#include "barline.h"
#include "beam.h"
#include "bracketitem.h"
#include "chord.h"
#include "clef.h"
#include "durationelement.h"
#include "engraving/dom/dummyparent.h"
#include "factory.h"
#include "key.h"
#include "keysig.h"
#include "log.h"
#include "marker.h"
#include "masterscore.h"
#include "measure.h"
#include "measurenumber.h"
#include "measurerepeat.h"
#include "mmrestrange.h"
#include "note.h"
#include "page.h"
#include "part.h"
#include "pitchspelling.h"
#include "playcounttext.h"
#include "rendering/score/layoutdatastore.h"
#include "rest.h"
#include "score.h"
#include "segment.h"
#include "sig.h"
#include "spacer.h"
#include "staff.h"
#include "stafftype.h"
#include "stafftypechange.h"
#include "system.h"
#include "tie.h"
#include "tiemap.h"
#include "timesig.h"
#include "tremolosinglechord.h"
#include "tremolotwochord.h"
#include "tuplet.h"
#include "tupletmap.h"
#include "utils.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
///   Per staff values of measure.

MStaff::~MStaff() noexcept {
    MeasureNumber *mn = resolve_dom_handle(score_, loia::exchange(measure_number_, {}));
    MMRestRange *mmr = resolve_dom_handle(score_, loia::exchange(mm_range_text_, {}));
    Spacer *up = resolve_dom_handle(score_, loia::exchange(vspacer_up_, {}));
    Spacer *down = resolve_dom_handle(score_, loia::exchange(vspacer_down_, {}));
    delete mn;
    delete mmr;
    delete up;
    delete down;
}

MStaff::MStaff(const MStaff &m) : score_(EngravingObject::is_checkpoint_copy_active() ? nullptr : m.score_) {
    if (EngravingObject::is_checkpoint_copy_active()) {
        measure_number_ = m.measure_number_;
        mm_range_text_ = m.mm_range_text_;
        vspacer_up_ = m.vspacer_up_;
        vspacer_down_ = m.vspacer_down_;
        has_voices_ = m.has_voices_;
        visible_ = m.visible_;
        stemless_ = m.stemless_;
        hide_if_empty_ = m.hide_if_empty_;
        corrupted_ = m.corrupted_;
        measure_repeat_count_ = m.measure_repeat_count_;
        return;
    }
    has_voices_ = m.has_voices_;
    hide_if_empty_ = m.hide_if_empty_;
    visible_ = m.visible_;
    stemless_ = m.stemless_;
#ifndef NDEBUG
    corrupted_ = m.corrupted_;
#endif
    measure_repeat_count_ = 0;
}

MStaff::MStaff(MStaff &&other) noexcept
    : score_(other.score_), measure_number_(loia::exchange(other.measure_number_, {})),
      mm_range_text_(loia::exchange(other.mm_range_text_, {})), vspacer_up_(loia::exchange(other.vspacer_up_, {})),
      vspacer_down_(loia::exchange(other.vspacer_down_, {})), has_voices_(other.has_voices_), visible_(other.visible_),
      stemless_(other.stemless_), hide_if_empty_(other.hide_if_empty_), corrupted_(other.corrupted_),
      measure_repeat_count_(other.measure_repeat_count_) {}

MStaff &MStaff::operator=(MStaff &&other) noexcept {
    if (this == &other) {
        return *this;
    }
    Score *old_score = score_;
    const MeasureNumberId old_mn_id = loia::exchange(measure_number_, loia::exchange(other.measure_number_, {}));
    const MMRestRangeId old_mmr_id = loia::exchange(mm_range_text_, loia::exchange(other.mm_range_text_, {}));
    const SpacerId old_up_id = loia::exchange(vspacer_up_, loia::exchange(other.vspacer_up_, {}));
    const SpacerId old_down_id = loia::exchange(vspacer_down_, loia::exchange(other.vspacer_down_, {}));
    score_ = other.score_;
    has_voices_ = other.has_voices_;
    visible_ = other.visible_;
    stemless_ = other.stemless_;
    hide_if_empty_ = other.hide_if_empty_;
    corrupted_ = other.corrupted_;
    measure_repeat_count_ = other.measure_repeat_count_;
    delete resolve_dom_handle(old_score, old_mn_id);
    delete resolve_dom_handle(old_score, old_mmr_id);
    delete resolve_dom_handle(old_score, old_up_id);
    delete resolve_dom_handle(old_score, old_down_id);
    return *this;
}

MeasureNumber *MStaff::measure_number() const noexcept { return resolve_dom_handle(score_, measure_number_); }

void MStaff::set_measure_number(MeasureNumber *t) noexcept {
    assert(!t || !t->dom_id().is_null());
    if (t && !score_) score_ = t->score();
    measure_number_ = EngravingObject::dom_handle(t);
}

MMRestRange *MStaff::mm_range_text() const noexcept { return resolve_dom_handle(score_, mm_range_text_); }

void MStaff::set_mm_range_text(MMRestRange *r) noexcept {
    assert(!r || !r->dom_id().is_null());
    if (r && !score_) score_ = r->score();
    mm_range_text_ = EngravingObject::dom_handle(r);
}

Spacer *MStaff::vspacer_up() const noexcept { return resolve_dom_handle(score_, vspacer_up_); }

void MStaff::set_vspacer_up(Spacer *s) noexcept {
    assert(!s || !s->dom_id().is_null());
    if (s && !score_) score_ = s->score();
    vspacer_up_ = EngravingObject::dom_handle(s);
}

Spacer *MStaff::vspacer_down() const noexcept { return resolve_dom_handle(score_, vspacer_down_); }

void MStaff::set_vspacer_down(Spacer *s) noexcept {
    assert(!s || !s->dom_id().is_null());
    if (s && !score_) score_ = s->score();
    vspacer_down_ = EngravingObject::dom_handle(s);
}

//   MStaff::setScore

void MStaff::set_score(Score *score) {
    Score *resolver = score_ ? score_ : score;
    if (Spacer *up = resolve_dom_handle(resolver, vspacer_up_)) {
        up->set_score(score);
    }
    if (Spacer *down = resolve_dom_handle(resolver, vspacer_down_)) {
        down->set_score(score);
    }
    if (MeasureNumber *mn = resolve_dom_handle(resolver, measure_number_)) {
        mn->set_score(score);
    }
    if (MMRestRange *mmr = resolve_dom_handle(resolver, mm_range_text_)) {
        mmr->set_score(score);
    }
    score_ = score;
}

void MStaff::set_track(track_idx_t track) {
    if (Spacer *up = vspacer_up()) {
        up->set_track(track);
    }
    if (Spacer *down = vspacer_down()) {
        down->set_track(track);
    }
    if (MeasureNumber *mn = measure_number()) {
        mn->set_track(track);
    }
    if (MMRestRange *mmr = mm_range_text()) {
        mmr->set_track(track);
    }
}

Measure::Measure(Score *parent) : MeasureBase(ElementType::MEASURE, parent), timesig_(4, 4) {
    set_ticks(Fraction(4, 4));
    repeat_count_ = 2;

    size_t n = score()->nstaves();
    mstaves_.reserve(n);
    for (staff_idx_t staff_idx = 0; staff_idx < n; ++staff_idx) {
        mstaves_.emplace_back(score());
    }
    set_exclude_from_numbering(false);
    measure_number_mode_ = MeasureNumberMode::AUTO;
    user_stretch_ = 1.0;
    break_multi_measure_rest_ = false;
    mm_rest_count_ = 0;
}

Measure::Measure(const Measure &m) : MeasureBase(m) {
    if (is_checkpoint_copy_active()) {
        segments_ = m.segments_;
        tuplets_ = m.tuplets_;
        mstaves_.reserve(m.mstaves_.size());
        for (const MStaff &ms : m.mstaves_) {
            mstaves_.push_back(ms);
        }
        user_stretch_ = m.user_stretch_;
        timesig_ = m.timesig_;
        mm_rest_count_ = m.mm_rest_count_;
        playback_count_ = m.playback_count_;
        repeat_count_ = m.repeat_count_;
        measure_number_ = m.measure_number_;
        measure_number_offset_ = m.measure_number_offset_;
        measure_number_mode_ = m.measure_number_mode_;
        break_multi_measure_rest_ = m.break_multi_measure_rest_;
        return;
    }

    segments_ = m.segments_.clone();
    segments_.set_source_owner(this);
    timesig_ = m.timesig_;
    len_ = m.len_;
    repeat_count_ = m.repeat_count_;
    measure_number_ = m.measure_number_;
    measure_number_offset_ = m.measure_number_offset_;
    measure_number_mode_ = m.measure_number_mode_;
    user_stretch_ = m.user_stretch_;

    mstaves_.reserve(m.mstaves_.size());
    for (const MStaff &ms : m.mstaves_) {
        mstaves_.push_back(ms);
    }

    break_multi_measure_rest_ = m.break_multi_measure_rest_;
    mm_rest_count_ = m.mm_rest_count_;
    playback_count_ = m.playback_count_;
}

void Measure::create_staves(staff_idx_t staff_idx) {
    for (staff_idx_t n = mstaves_.size(); n <= staff_idx; ++n) {
        mstaves_.emplace_back(score());
    }
}

void Measure::set_score_impl(Score *score) {
    Score *old_score = this->score();
    MeasureBase::set_score_impl(score);
    for (MStaff &ms : mstaves_) {
        if (!ms.score() && old_score) ms.sync_score(old_score);
        ms.set_score(score);
    }
    segments_.set_score(score ? score : old_score);
    for (Segment *s = first(); s; s = s->next()) {
        s->set_score(score);
    }
    segments_.set_score(score);
}

MStaff *Measure::mstaff(staff_idx_t staff_index) { return staff_index < mstaves_.size() ? &mstaves_[staff_index] : nullptr; }

const MStaff *Measure::mstaff(staff_idx_t staff_index) const { return staff_index < mstaves_.size() ? &mstaves_[staff_index] : nullptr; }

bool Measure::has_voices(staff_idx_t staff_idx) const {
    const MStaff *staff = mstaff(staff_idx);
    return staff ? staff->has_voices() : false;
}

bool Measure::has_rendered_voices(staff_idx_t staff_idx) const {
    const auto *staff = score()->staff(staff_idx);
    if (staff && staff->part()->is_shared_part()) return has_rendered_voices(staff_idx, tick(), ticks());
    return has_voices(staff_idx);
}

void Measure::set_has_voices(staff_idx_t staff_idx, bool v) {
    MStaff *staff = mstaff(staff_idx);

    if (staff) {
        staff->set_has_voices(v);
    }
}

const Measure::StaffLinesData *Measure::staff_lines(staff_idx_t staff_idx) const {
    if (!has_layout_data()) {
        return nullptr;
    }
    const auto &lines = ldata()->staff_lines;
    return staff_idx < lines.size() ? &lines[staff_idx] : nullptr;
}

double Measure::staff_lines_y(staff_idx_t staff_idx) const {
    const StaffLinesData *sl = staff_lines(staff_idx);
    return sl ? sl->pos.y() : 0.0;
}

double Measure::staff_lines_y1(staff_idx_t staff_idx) const {
    System *s = system();
    return s->staff(staff_idx)->y() + staff_lines_y(staff_idx);
}

PointF Measure::staff_lines_page_pos(staff_idx_t staff_idx) const {
    System *s = system();
    return PointF(x() + s->x(), s->staff(staff_idx)->y() + s->y());
}

Spacer *Measure::vspacer_down(staff_idx_t staff_idx) const {
    const MStaff *staff = mstaff(staff_idx);

    return staff ? staff->vspacer_down() : nullptr;
}

Spacer *Measure::vspacer_up(staff_idx_t staff_idx) const {
    const MStaff *staff = mstaff(staff_idx);

    return staff ? staff->vspacer_up() : nullptr;
}

void Measure::set_staff_visible(staff_idx_t staff_idx, bool visible) {
    MStaff *staff = mstaff(staff_idx);

    if (staff) {
        if (staff->visible() != visible) touch_source_subtree(*this);
        staff->set_visible(visible);
    }
}

void Measure::set_staff_stemless(staff_idx_t staff_idx, bool stemless) {
    MStaff *staff = mstaff(staff_idx);

    if (staff) {
        staff->set_stemless(stemless);
    }
}

AutoOnOff Measure::hide_staff_if_empty(staff_idx_t staff_idx) const {
    const MStaff *staff = mstaff(staff_idx);

    return staff ? staff->hide_if_empty() : AutoOnOff::AUTO;
}

void Measure::set_hide_staff_if_empty(staff_idx_t staff_idx, AutoOnOff hide_if_empty) {
    MStaff *staff = mstaff(staff_idx);
    IF_ASSERT_FAILED(staff) { return; }

    staff->set_hide_if_empty(hide_if_empty);
}

void Measure::set_mm_range_text(staff_idx_t staff_idx, MMRestRange *t) { mstaves_[staff_idx].set_mm_range_text(t); }

MMRestRange *Measure::mm_range_text(staff_idx_t staff_idx) const { return mstaves_[staff_idx].mm_range_text(); }

void Measure::set_mm_rest(Measure *measure) {
    auto *old = ldata()->mm_rest;
    if (old == measure) return;
    if (old) {
        if (auto *store = score()->layout_data_store()) store->retire_measure_borrowers(*old);
        score()->clear_layout_copies(*old);
    }
    mutldata()->mm_rest = measure;
    if (measure) {
        assert(measure->is_layout_owned());
        measure->mutldata()->mm_rest_first = this;
    }
    delete old;
}

Measure::~Measure() {
    if (score()) {
        if (is_mm_rest()) score()->clear_layout_copies(*this);
        if (auto *store = score()->layout_data_store()) store->retire_measure_borrowers(*this);
    }
    // Tear down layout-owned segments and mm-rest while MeasureBase is still alive.
    release_layout_data();
    auto owned = segments_.take_all();
    muse::delete_all(owned);
    while (!tuplets_.empty()) {
        const TupletId id = tuplets_.back();
        tuplets_.pop_back();
        delete resolve(id);
    }
    mstaves_.clear();
}

void Measure::add_owned_tuplet(Tuplet *t) {
    assert(t && !t->is_layout_owned() && !t->dom_id().is_null());
    tuplets_.push_back(EngravingObject::dom_handle(t));
}

void Measure::remove_owned_tuplet(TupletId id) {
    for (loia::usize i = tuplets_.size(); i-- > 0;) {
        if (tuplets_[i] == id) {
            tuplets_.erase(tuplets_.begin() + i);
            return;
        }
    }
}

///   return current accidental value at note position

AccidentalVal Measure::find_accidental(const Note *note) const {
    const Chord *chord = note->chord();
    const Staff *v_staff = chord->score()->staff(chord->v_staff_idx());
    AccidentalState tversatz; // state of already set accidentals for this measure
    tversatz.init(v_staff->key_sig_event(tick()));

    const TrackRange track_range = v_staff->part()->track_range();
    track_idx_t main_track = chord->v_staff_idx() * ::mu::engraving::voices;

    for (const Segment *segment = first(); segment; segment = segment->next()) {
        if (segment->is_key_sig_type()) {
            const KeySig *ks = to_key_sig(segment->element(main_track));
            if (!ks) {
                continue;
            }
            tversatz.init(v_staff->key_sig_event(segment->tick()));
        } else if (segment->segment_type() == SegmentType::CHORD_REST) {
            for (track_idx_t track = track_range.start_track; track < track_range.end_track; ++track) {
                const EngravingItem *e = segment->element(track);
                if (!e || !e->is_chord()) {
                    continue;
                }
                const Chord *crd = to_chord(e);
                for (const Chord *chord1 : crd->grace_notes()) {
                    if (chord1->v_staff_idx() != chord->v_staff_idx()) {
                        continue;
                    }
                    for (const Note *note1 : chord1->notes()) {
                        if (note1->tie_back() && !note1->accidental()) {
                            continue;
                        }
                        //
                        // compute accidental
                        //
                        int tpc = note1->tpc();
                        int line = abs_step(tpc, note1->epitch());

                        if (note == note1) {
                            return tversatz.accidental_val(line);
                        }
                        tversatz.set_accidental_val(line, tpc2alter(tpc));
                    }
                }
                if (crd->v_staff_idx() != chord->v_staff_idx()) {
                    continue;
                }
                for (const Note *note1 : crd->notes()) {
                    if (note1->tie_back() && !note1->accidental()) {
                        continue;
                    }
                    //
                    // compute accidental
                    //
                    int tpc = note1->tpc();
                    int line = abs_step(tpc, note1->epitch());

                    if (note == note1) {
                        return tversatz.accidental_val(line);
                    }
                    tversatz.set_accidental_val(line, tpc2alter(tpc));
                }
            }
        }
    }
    LOGD() << "Measure::findAccidental: note not found";
    return AccidentalVal::NATURAL;
}

///   Compute accidental state at segment/staffIdx for
///   relative staff line.

AccidentalVal Measure::find_accidental(const Segment *s, staff_idx_t staff_idx, int line, bool &error) const {
    AccidentalState tversatz; // state of already set accidentals for this measure
    const Staff *staff = score()->staff(staff_idx);
    tversatz.init(staff->key_sig_event(tick()));

    SegmentType st = SegmentType::CHORD_REST;
    const TrackRange track_range = staff->part()->track_range();
    for (const Segment *segment = first(st); segment; segment = segment->next(st)) {
        if (segment == s && staff->is_pitched_staff(tick())) {
            ClefType clef = staff->clef(s->tick());
            int l = rel_step(line, clef);
            return tversatz.accidental_val(l, error);
        }
        for (track_idx_t track = track_range.start_track; track < track_range.end_track; ++track) {
            const EngravingItem *e = segment->element(track);
            if (!e || !e->is_chord()) {
                continue;
            }
            const Chord *chord = to_chord(e);
            for (const Chord *chord1 : chord->grace_notes()) {
                if (chord1->v_staff_idx() != staff_idx) {
                    continue;
                }
                for (const Note *note : chord1->notes()) {
                    if (note->tie_back() && !note->accidental()) {
                        continue;
                    }
                    int tpc = note->tpc();
                    int l = abs_step(tpc, note->epitch());
                    tversatz.set_accidental_val(l, tpc2alter(tpc));
                }
            }
            if (chord->v_staff_idx() != staff_idx) {
                continue;
            }
            for (const Note *note : chord->notes()) {
                if (note->tie_back() && !note->accidental()) {
                    continue;
                }
                int tpc = note->tpc();
                int l = abs_step(tpc, note->epitch());
                tversatz.set_accidental_val(l, tpc2alter(tpc));
            }
        }
    }
    LOGD() << "segment not found";
    return AccidentalVal::NATURAL;
}

///    return x position for tick relative to System

double Measure::tick2pos(Fraction tck) const {
    tck -= ticks();
    if (is_mm_rest()) {
        Segment *s = rendered_first(SegmentType::CHORD_REST);
        double x1 = s->x();
        double w = width() - x1;
        return x1 + (tck.ticks() * w) / (ticks().ticks() * mm_rest_count());
    }

    Segment *s;
    double x1 = 0;
    double x2 = 0;
    Fraction tick1 = Fraction(0, 1);
    Fraction tick2 = Fraction(0, 1);
    for (s = rendered_first(SegmentType::CHORD_REST); s; s = s->rendered_next(SegmentType::CHORD_REST)) {
        x2 = s->x();
        tick2 = s->rtick();
        if (tck == tick2) {
            return x2 + pos().x();
        }
        if (tck <= tick2) {
            break;
        }
        x1 = x2;
        tick1 = tick2;
    }
    if (s == 0) {
        x2 = width();
        tick2 = ticks();
    }
    double dx = x2 - x1;
    Fraction dt = tick2 - tick1;
    x1 += dt.is_zero() ? 0.0 : (dx * (tck.ticks() - tick1.ticks()) / dt.ticks());
    return x1 + pos().x();
}

///    Whether the measure will show measure number(s) when MeasureNumberMode is set to AUTO

bool Measure::show_measure_number_in_auto_mode() const {
    // Check whether any measure number should be shown
    if (!style().style_b(Sid::SHOW_MEASURE_NUMBER)) {
        return false;
    }

    // Measure numbers should not be shown on measures excluded from numbering.
    if (exclude_from_numbering()) {
        return false;
    }

    int interval = style().style_i(Sid::MEASURE_NUMBER_INTERVAL);
    Measure *prev_measure = this->prev_measure();

    // Measure numbers should not show on first measure unless specified with Sid::showMeasureNumberOne
    // except, when showing numbers on each measure, and first measure is after anacrusis - then show always
    if (is_first_in_section() || (prev_measure->exclude_from_numbering() && prev_measure->is_first_in_section() && interval != 1)) {
        return style().style_b(Sid::SHOW_MEASURE_NUMBER_ONE);
    }

    if (style().style_b(Sid::MEASURE_NUMBER_SYSTEM)) {
        // Show either if
        //   1) This is the first measure of the system OR
        //   2) The previous measure in the system is the first, and is excluded from numbering.
        return (system() && is_first_in_system()) ||
               (prev_measure && prev_measure->exclude_from_numbering() && prev_measure->system() && prev_measure->is_first_in_system());
    } else {
        // In the case of an interval, we should show the measure number either if:
        //   1) We should show them every measure
        if (interval == 1) {
            return true;
        }

        //   2) (measureNumber + 1) % interval == 0 (or 1 if measure number one is numbered.)
        // If measure number 1 is numbered, and the interval is let's say 5, then we should number #1, 6, 11, 16, etc.
        // If measure number 1 is not numbered, with the same interval (5), then we should number #5, 10, 15, 20, etc.
        return ((measure_number() + 1) % interval) == (style().style_b(Sid::SHOW_MEASURE_NUMBER_ONE) ? 1 : 0);
    }
}

bool Measure::show_measure_number_on_staff(staff_idx_t staff_idx) const {
    IF_ASSERT_FAILED(staff_idx < score()->nstaves()) { return false; }

    return show_measure_number() && score()->staff(staff_idx)->should_show_measure_numbers() && !score()->all_staves_invisible();
}

///     Whether the Measure shows a MeasureNumber

bool Measure::show_measure_number() const {
    switch (measure_number_mode_) {
        case MeasureNumberMode::AUTO: return show_measure_number_in_auto_mode();
        case MeasureNumberMode::SHOW: return true;
        case MeasureNumberMode::HIDE: break;
    }
    return false;
}

///   Search for chord at position \a tick in \a track

Chord *Measure::find_chord(Fraction t, track_idx_t track) const {
    t -= tick();
    for (Segment *seg = last(); seg; seg = seg->prev()) {
        if (seg->rtick() < t) {
            return 0;
        }
        if (seg->rtick() == t) {
            EngravingItem *el = seg->element(track);
            if (el && el->is_chord()) {
                return to_chord(el);
            }
        }
    }
    return 0;
}

///   Search for chord or rest at position \a tick at \a staff in \a voice.

ChordRest *Measure::find_chord_rest(Fraction t, track_idx_t track) const {
    t -= tick();
    for (const Segment &seg : segments_) {
        if (seg.rtick() > t) {
            return 0;
        }
        if (seg.rtick() == t) {
            EngravingItem *el = seg.element(track);
            if (el && el->is_chord_rest()) {
                return to_chord_rest(el);
            }
        }
    }
    return 0;
}

Segment *Measure::tick2segment(const Fraction &input_t, SegmentType st) {
    const Fraction t = input_t - tick();
    const auto &keys = segments_.keys();
    const size_t n = keys.size();
    for (size_t i = 0; i < n; ++i) {
        if (keys[i].rtick == t) {
            if (keys[i].type & st) {
                return segments_.items()[i];
            }
        } else if (keys[i].rtick > t) {
            break;
        }
    }
    return nullptr;
}

//    Search for a segment of type st at measure relative
//    position t.

Measure::LayoutData::~LayoutData() {
    delete mm_rest;
    muse::delete_all(segments);
}

bool Measure::owns_output_segment(const Segment *segment) const {
    const auto &owned = ldata()->segments;
    return std::find(owned.begin(), owned.end(), segment) != owned.end();
}

void Measure::rebuild_rendered_segments() {
    auto &rendered = mutldata()->rendered;
    rendered.clear();
    const auto insert = [&](Segment *s) {
        auto position = rendered.begin();
        while (position != rendered.end() && (*position)->rtick() < s->rtick()) ++position;
        while (position != rendered.end() && (*position)->rtick() == s->rtick() && !s->goes_before(*position, true)) ++position;
        rendered.insert(position, s);
    };
    for (auto *s : segments_.items()) insert(s);
    for (auto *s : ldata()->segments) {
        if (!find_segment_r(s->segment_type(), s->rtick())) insert(s);
    }
    for (size_t i = 0; i < rendered.size(); ++i) {
        rendered[i]->mutldata()->rendered_index = static_cast<std::uint32_t>(i);
    }
}

void Measure::reconcile_output_segments() {
    const bool resized = ldata()->segment_output_invalid || (ldata()->output_ticks >= Fraction(0, 1) && ldata()->output_ticks != ticks());
    for (auto *source = first(); source; source = source->next()) {
        if (resized) {
            source->mutldata()->suppressed = false;
            source->mutldata()->suppressed_source_tracks.clear();
            source->mutldata()->suppressed_annotations.clear();
            muse::delete_all(source->mutldata()->display_annotations);
            source->mutldata()->display_annotations.clear();
            for (auto *copy : source->ldata()->display_copies)
                if (copy && score()->layout_data_store()) score()->layout_data_store()->retire_layout_copy(*copy);
            muse::delete_all(source->mutldata()->display_copies);
            source->mutldata()->display_copies.clear();
            source->set_enabled(true);
            source->set_header(source->is_header_clef_type());
            source->set_trailer(source->is_time_sig_announce_type() || source->is_key_sig_announce_type());
        }
        auto &generated = source->mutldata()->generated;
        if (!generated.empty() && (resized || generated.size() != score()->ntracks())) {
            muse::delete_all(generated);
            generated.clear();
        }
    }
    auto &owned = mutldata()->segments;
    for (auto it = owned.begin(); it != owned.end();) {
        auto *segment = *it;
        if (resized || find_segment_r(segment->segment_type(), segment->rtick()) || segment->ntracks() != score()->ntracks()) {
            it = owned.erase(it);
            delete segment;
        } else
            ++it;
    }
    mutldata()->output_ticks = ticks();
    mutldata()->segment_output_invalid = false;
    rebuild_rendered_segments();
}

void Measure::add_output_segment(Segment *segment) {
    assert(segment && segment->is_layout_owned());
    segment->set_ownership_parent(this);
    mutldata()->segments.push_back(segment);
    rebuild_rendered_segments();
}

Segment *Measure::get_rendered_segment_r(SegmentType type, const Fraction &rtick) {
    if (auto *s = find_rendered_segment_r(type, rtick)) return s;
    for (auto *s : ldata()->segments) {
        if (s->segment_type() == type && s->rtick() == rtick) {
            rebuild_rendered_segments();
            return s;
        }
    }
    Segment *s = nullptr;
    {
        ScopedLayoutAllocation layout_alloc(score());
        s = Factory::create_segment(this, type, rtick);
    }
    add_output_segment(s);
    return s;
}

Segment *Measure::rendered_first() const { return ldata()->rendered.empty() ? first() : ldata()->rendered.front(); }

Segment *Measure::rendered_last() const { return ldata()->rendered.empty() ? last() : ldata()->rendered.back(); }

Segment *Measure::rendered_first_enabled() const {
    auto *s = rendered_first();
    return s && !s->enabled() ? s->rendered_next_enabled() : s;
}

Segment *Measure::rendered_last_enabled() const {
    auto *s = rendered_last();
    return s && !s->enabled() ? s->rendered_prev_enabled() : s;
}

Segment *Measure::rendered_first(SegmentType type) const {
    auto *s = rendered_first();
    return s && !(s->segment_type() & type) ? s->rendered_next(type) : s;
}

Segment *Measure::rendered_last(SegmentType type) const {
    auto *s = rendered_last();
    return s && !(s->segment_type() & type) ? s->rendered_prev(type) : s;
}

Segment *Measure::find_rendered_segment_r(SegmentType type, const Fraction &rtick) const {
    for (auto *s = rendered_first(); s; s = s->rendered_next()) {
        if (s->rtick() == rtick && (s->segment_type() & type)) return s;
    }
    return nullptr;
}

Segment *Measure::find_rendered_first_r(SegmentType type, const Fraction &rtick) const {
    for (auto *s = rendered_first(); s && s->rtick() <= rtick; s = s->rendered_next()) {
        if (s->segment_type() & type) return s;
    }
    return nullptr;
}

Segment *Measure::find_rendered_segment(SegmentType type, const Fraction &tick) const {
    return find_rendered_segment_r(type, tick - this->tick());
}

Segment *Measure::find_segment_r(SegmentType st, const Fraction &t) const {
    const auto &keys = segments_.keys();
    const size_t n = keys.size();
    if (n == 0) {
        return nullptr;
    }
    size_t i = 0;
    if (t > (ticks() * Fraction(1, 2))) {
        i = n;
        while (i > 0 && keys[i - 1].rtick > t) {
            --i;
        }
        if (i == 0) {
            return nullptr;
        }
        --i;
        while (i > 0 && keys[i - 1].rtick == t) {
            --i;
        }
    } else {
        while (i < n && keys[i].rtick < t) {
            ++i;
        }
    }
    for (; i < n && keys[i].rtick == t; ++i) {
        if (keys[i].type & st) {
            return segments_.items()[i];
        }
    }
    return nullptr;
}

Segment *Measure::ensure_segment_r(SegmentType type, const Fraction &t) {
    Segment *s = find_segment_r(type, t);
    if (s == 0) {
        s = Factory::create_segment(this, type, t);
        score()->add_element_linked(s);
    }
    return s;
}

//    return first segment of type st at relative
//    position t.

Segment *Measure::find_first_r(SegmentType st, const Fraction &t) const {
    const auto &keys = segments_.keys();
    const size_t n = keys.size();
    for (size_t i = 0; i < n && keys[i].rtick <= t; ++i) {
        if (keys[i].type & st) {
            return segments_.items()[i];
        }
    }
    return nullptr;
}

Segment *Measure::get_chord_rest_or_time_tick_segment(const Fraction &f) {
    Segment *seg = find_segment(SegmentType::CHORD_REST, f);
    if (!seg) {
        seg = find_segment(SegmentType::TIME_TICK, f);
    }
    if (!seg) {
        if (f - tick() == ticks()) { // end of measure
            seg = get_segment(SegmentType::TIME_TICK, f);
        } else {
            seg = get_segment(SegmentType::CHORD_REST, f);
        }
    }

    return seg;
}

///   Get a segment of type st at relative tick position t.
///   If the segment does not exist, it is created.

Segment *Measure::get_segment_r(SegmentType st, const Fraction &t) {
    Segment *s = find_segment_r(st, t);
    if (!s) {
        s = Factory::create_segment(this, st, t);
        add(s);
    }
    return s;
}

///   Add new EngravingItem \a el to Measure.

void Measure::add_impl(EngravingItem *e) {
    if (e->ownership_parent() != this) {
        e->set_ownership_parent(this);
    }

    ElementType type = e->type();

    switch (type) {
        case ElementType::SEGMENT: {
            Segment *seg = to_segment(e);
            Fraction t = seg->rtick();
            const auto &keys = segments_.keys();
            size_t idx = 0;
            while (idx < keys.size() && keys[idx].rtick < t) {
                ++idx;
            }
            Segment *s = idx < segments_.items().size() ? segments_.items()[idx] : nullptr;
            while (s && s->rtick() == t) {
                if (!seg->is_chord_rest_type() && (seg->segment_type() == s->segment_type())) {
                    if (seg->is_type(SegmentType::BAR_LINE_TYPES)) {
                        // Barline segments are regenerated every layout
                        // We need to remove the regenerated segment when undoing to ensure the original element is added back to the score
                        Segment *next = s->next();
                        segments_.remove(s);
                        s = next;
                        continue;
                    }
                    /// HACK: REMOVED to prevent crash in 4.4.3.
                    /// Adding multiple identical segments may cause problems, so we should resolve this properly
                    // return;
                }
                if (seg->goes_before(s)) {
                    break;
                }
                s = s->next();
            }
            seg->set_ownership_parent(this);
            segments_.insert(seg, s);
            //
            // update measure flags
            //
            if (seg->header()) {
                seg->measure()->set_header(true);
            }
            if (seg->trailer()) {
                seg->measure()->set_trailer(true);
            }
        } break;

        case ElementType::MEASURE_NUMBER:
            if (e->staff_idx() < mstaves_.size()) {
                mstaves_[e->staff_idx()].set_measure_number(to_measure_number(e));
            }
            break;

        case ElementType::MMREST_RANGE:
            if (e->staff_idx() < mstaves_.size()) {
                mstaves_[e->staff_idx()].set_mm_range_text(to_mm_rest_range(e));
            }
            break;

        case ElementType::SPACER: {
            Spacer *sp = to_spacer(e);
            switch (sp->spacer_type()) {
                case SpacerType::UP: mstaves_[e->staff_idx()].set_vspacer_up(sp); break;
                case SpacerType::DOWN:
                case SpacerType::FIXED: mstaves_[e->staff_idx()].set_vspacer_down(sp); break;
            }
            sp->set_gap(sp->gap()); // trigger relayout
        } break;
        case ElementType::JUMP:
        case ElementType::MARKER:
            if (e && (e->is_jump() || (e->is_marker() && to_marker(e)->is_right_marker()))) {
                // "To coda" markings act like jumps
                set_property(Pid::REPEAT_JUMP, true);
            }
            assert(e && !e->dom_id().is_null());
            el_.push_back(EngravingObject::dom_handle(e));
            break;

        case ElementType::HBOX:
            if (e->staff()) {
                e->mutldata()->set_mag(e->staff()->staff_mag(tick())); // ?!
            }
            assert(!e->dom_id().is_null());
            el_.push_back(EngravingObject::dom_handle(e));
            break;

        case ElementType::MEASURE: set_mm_rest(to_measure(e)); break;

        case ElementType::STAFFTYPE_CHANGE: {
            StaffTypeChange *staff_type_change = to_staff_type_change(e);
            const StaffType *template_staff_type = staff_type_change->staff_type();

            Staff *staff = staff_type_change->staff();

            // This will need to point to the stafftype element within the stafftypelist for the staff
            StaffType *new_staff_type = nullptr;

            if (template_staff_type) {
                // executed on read, undo/redo, clone
                // setStaffType adds a copy to stafftypelist and returns a pointer to that element within stafftypelist
                new_staff_type = staff->set_staff_type(tick(), *template_staff_type);
            } else {
                // executed on add from palette
                // staffType returns a pointer to the current stafftype element in the list
                // setStaffType will make a copy and return a pointer to that element within list
                template_staff_type = staff->staff_type(tick());
                new_staff_type = staff->set_staff_type(tick(), *template_staff_type);
            }

            staff->staff_type_list_changed(tick());
            staff_type_change->set_staff_type(new_staff_type, false);

            MeasureBase::add_impl(e);
        }
            return;

        default: MeasureBase::add_impl(e); return;
    }

    source_child_added(*this, e);

    e->added();
}

///   Remove EngravingItem \a el from Measure.

void Measure::remove_impl(EngravingItem *e) {
    assert(e->ownership_parent() == this);
    assert(e->score() == score());

    switch (e->type()) {
        case ElementType::SEGMENT: {
            Segment *s = to_segment(e);
            segments_.remove(s);
            //
            // update measure flags
            //
            if (s->header()) {
                s->measure()->check_header();
            }
            if (s->trailer()) {
                s->measure()->check_trailer();
            }
        } break;

        case ElementType::MEASURE_NUMBER: mstaves_[e->staff_idx()].set_measure_number(nullptr); break;

        case ElementType::MMREST_RANGE: mstaves_[e->staff_idx()].set_mm_range_text(nullptr); break;

        case ElementType::SPACER:
            switch (to_spacer(e)->spacer_type()) {
                case SpacerType::DOWN:
                case SpacerType::FIXED: mstaves_[e->staff_idx()].set_vspacer_down(0); break;
                case SpacerType::UP: mstaves_[e->staff_idx()].set_vspacer_up(0); break;
            }
            break;

        case ElementType::JUMP:
        case ElementType::MARKER:
            if (e->is_jump() || (e->is_marker() && to_marker(e)->is_right_marker())) {
                set_property(Pid::REPEAT_JUMP, false);
            }
            [[fallthrough]];
        case ElementType::HBOX:
            if (!e || e->dom_id().is_null() || !muse::remove(el_, EngravingObject::dom_handle(e))) {
                LOGD("Measure(%p)::remove(%s,%p) not found", this, e->type_name(), e);
            }
            break;

        case ElementType::CLEF:
        case ElementType::CHORD:
        case ElementType::REST:
        case ElementType::MMREST:
        case ElementType::TIMESIG:
            for (Segment *segment = first(); segment; segment = segment->next()) {
                size_t staves = score()->nstaves();
                size_t tracks = staves * ::mu::engraving::voices;
                for (track_idx_t track = 0; track < tracks; ++track) {
                    EngravingItem *ee = segment->element(track);
                    if (ee == e) {
                        segment->set_element(track, nullptr);
                        source_child_removed(*this, e);
                        e->removed();
                        return;
                    }
                }
            }
            LOGD("Measure::remove: %s %p not found", e->type_name(), e);
            break;

        case ElementType::MEASURE:
            score()->clear_layout_copies(*to_measure(e));
            mutldata()->mm_rest = nullptr;
            break;

        case ElementType::STAFFTYPE_CHANGE: {
            StaffTypeChange *stc = to_staff_type_change(e);
            Staff *staff = stc->staff();
            if (staff) {
                // st currently points to an list element that is about to be removed
                // make a copy now to use on undo/redo
                StaffType *st = new StaffType(*stc->staff_type());
                if (!tick().is_zero()) {
                    staff->remove_staff_type(tick());
                }
                stc->set_staff_type(st, true);
            }
            MeasureBase::remove_impl(e);
        }
            return;

        default: MeasureBase::remove_impl(e); return;
    }

    source_child_removed(*this, e);

    e->removed();
}

void Measure::change_impl(EngravingItem *o, EngravingItem *n) {
    if (o->is_tuplet()) {
        Tuplet *t = to_tuplet(n);
        for (DurationElement *e : t->elements()) {
            e->set_tuplet(t);
        }
    } else {
        remove(o);
        add(n);
    }
}

void Measure::spatium_changed_impl(double /*oldValue*/, double /*newValue*/) {}

//    Also adjust endBarLine if measure len has changed. For this
//    diff == 0 cannot be optimized away

void Measure::move_ticks_impl(const Fraction &diff) {
    // This part must be run also for diff = 0
    for (Segment *segment = last(); segment; segment = segment->prev()) {
        if (segment->segment_type() & (SegmentType::END_BAR_LINE | SegmentType::TIME_SIG_ANNOUNCE)) {
            segment->set_rtick(ticks());
        }
    }
    if (diff.numerator() == 0) {
        return;
    }
    loia::BTreeSet<Tuplet *> tuplets;
    set_tick(tick() + diff);
    for (Segment *segment = last(); segment; segment = segment->prev()) {
        if (segment->is_chord_rest_type()) {
            // Tuplet ticks are stored as absolute ticks, so they must be adjusted,
            // outer tuplets of nested ones too. But each tuplet must only be adjusted once.
            for (EngravingItem *e : segment->elist()) {
                if (e) {
                    ChordRest *cr = to_chord_rest(e);
                    for (Tuplet *tuplet = cr->tuplet(); tuplet && tuplets.insert(tuplet).second; tuplet = tuplet->tuplet()) {
                        tuplet->set_tick(tuplet->tick() + diff);
                    }
                }
            }
        }
    }
    tuplets.clear();
}

void Measure::remove_staves(staff_idx_t s_staff, staff_idx_t e_staff) {
    for (Segment *s = first(); s; s = s->next()) {
        for (int staff = static_cast<int>(e_staff) - 1; staff >= static_cast<int>(s_staff); --staff) {
            s->remove_staff(staff);
        }
    }
    for (EngravingItem *e : el()) {
        if (e->track() == muse::nidx) {
            continue;
        }
        voice_idx_t voice = e->voice();
        staff_idx_t staff_idx = e->staff_idx();
        if (staff_idx >= e_staff) {
            staff_idx -= e_staff - s_staff;
            e->set_track(staff_idx * ::mu::engraving::voices + voice);
        }
    }
}

void Measure::insert_staves(staff_idx_t s_staff, staff_idx_t e_staff) {
    for (EngravingItem *e : el()) {
        if (e->track() == muse::nidx) {
            continue;
        }
        staff_idx_t staff_idx = e->staff_idx();
        if (move_down_when_adding_staves(e, s_staff, e_staff)) {
            voice_idx_t voice = e->voice();
            staff_idx += e_staff - s_staff;
            e->set_track(staff_idx * ::mu::engraving::voices + voice);
        }
    }
    for (Segment *s = first(); s; s = s->next()) {
        for (staff_idx_t staff = s_staff; staff < e_staff; ++staff) {
            s->insert_staff(staff);
        }
    }
}

void Measure::cmd_remove_staves(staff_idx_t s_staff, staff_idx_t e_staff) {
    track_idx_t s_track = s_staff * ::mu::engraving::voices;
    track_idx_t e_track = e_staff * ::mu::engraving::voices;

    for (Segment *s = first(); s; s = s->next()) {
        for (int track = static_cast<int>(e_track) - 1; track >= static_cast<int>(s_track); --track) {
            EngravingItem *el = s->element(track);
            if (el) {
                el->unlink_tracked();
                score()->remove_element_tracked(el);
            }
        }

        // Create copy, because s->annotations() will be modified during the loop
        loia::Vec<EngravingItem *> annotations = s->annotations().to_vec();
        for (EngravingItem *e : annotations) {
            if (allow_remove_when_removing_staves(e, s_staff, e_staff)) {
                e->unlink_tracked();
                score()->remove_element_tracked(e);
            }
        }
    }

    for (EngravingItem *e : el().to_vec()) {
        if (e->track() == muse::nidx) {
            continue;
        }

        if (allow_remove_when_removing_staves(e, s_staff, e_staff)) {
            e->unlink_tracked();
            score()->remove_element_tracked(e);
        }
    }

    mutate_staff_tracks(this, s_staff, e_staff, false);

    for (int i = static_cast<int>(e_staff) - 1; i >= static_cast<int>(s_staff); --i) {
        mutate_remove_mstaff(this, static_cast<staff_idx_t>(i));
    }
    score()->update_play_count_text(this);
}

void Measure::cmd_add_staves(staff_idx_t s_staff, staff_idx_t e_staff, bool create_rest) {
    mutate_staff_tracks(this, s_staff, e_staff, true);

    Segment *ts = find_segment(SegmentType::TIME_SIG, tick());
    Segment *bs = find_segment_r(SegmentType::END_BAR_LINE, ticks());

    for (staff_idx_t i = s_staff; i < e_staff; ++i) {
        mutate_add_mstaff(this, i);
    }

    if (!create_rest && !ts) {
        return;
    }

    // collect unique staves (only one instance for linked staves):

    loia::Vec<staff_idx_t> sl;
    for (staff_idx_t staff_idx = s_staff; staff_idx < e_staff; ++staff_idx) {
        Staff *s = score()->staff(staff_idx);
        if (s->has_links()) {
            bool already_in_list = false;
            for (staff_idx_t idx : sl) {
                if (s->is_linked(score()->staff(idx))) {
                    already_in_list = true;
                    break;
                }
            }
            if (already_in_list) {
                continue;
            }
        }
        sl.push_back(staff_idx);
    }

    for (staff_idx_t staff_idx : sl) {
        if (create_rest) {
            score()->set_rest(tick(), staff_idx * ::mu::engraving::voices, ticks(), false, 0, timesig_ == ticks());
        }

        // replicate time signature
        if (ts) {
            TimeSig *ots = 0;
            bool constructed = false;
            for (track_idx_t track = 0; track < mstaves_.size() * ::mu::engraving::voices; ++track) {
                if (ts->element(track)) {
                    ots = to_time_sig(ts->element(track));
                    break;
                }
            }
            if (!ots) {
                // no time signature found; use measure timesig to construct one
                ots = Factory::create_time_sig(score()->dummy());
                ots->set_sig(timesig());
                constructed = true;
            }
            // do no replicate local time signatures
            if (ots && !ots->is_local()) {
                TimeSig *timesig = Factory::copy_time_sig(*ots);
                timesig->set_track(staff_idx * ::mu::engraving::voices);
                timesig->set_ownership_parent(ts);
                timesig->set_sig(ots->sig(), ots->time_sig_type());
                score()->add_element_linked(timesig);
                if (constructed) {
                    delete ots;
                }
            }
        }

        // replicate barline
        if (bs) {
            BarLine *obl = nullptr;
            for (track_idx_t track = 0; track < mstaves_.size() * ::mu::engraving::voices; ++track) {
                EngravingItem *e = bs->element(track);
                if (e && !e->generated()) {
                    obl = to_bar_line(e);
                    break;
                }
            }
            if (obl) {
                BarLine *barline = Factory::copy_bar_line(*obl);
                barline->set_span_staff(score()->staff(staff_idx)->bar_line_span());
                barline->set_track(staff_idx * ::mu::engraving::voices);
                barline->set_ownership_parent(bs);
                barline->set_generated(false);
                score()->add_element_linked(barline);
            }
        }
    }
}

void Measure::insert_m_staff(MStaff &&staff, staff_idx_t idx) {
    if (!staff.score()) staff.set_score(score());
    mstaves_.insert(mstaves_.begin() + idx, loia::move(staff));
    for (staff_idx_t staff_idx = 0; staff_idx < mstaves_.size(); ++staff_idx) {
        mstaves_[staff_idx].set_track(staff_idx * ::mu::engraving::voices);
    }
    source_child_added(*this, mstaves_[idx].vspacer_up());
    source_child_added(*this, mstaves_[idx].vspacer_down());
}

MStaff Measure::remove_m_staff(staff_idx_t idx) {
    assert(idx < mstaves_.size());
    MStaff removed = loia::move(mstaves_[idx]);
    mstaves_.erase(mstaves_.begin() + idx);
    source_child_removed(*this, removed.vspacer_up());
    source_child_removed(*this, removed.vspacer_down());
    for (staff_idx_t staff_idx = 0; staff_idx < mstaves_.size(); ++staff_idx) {
        mstaves_[staff_idx].set_track(staff_idx * ::mu::engraving::voices);
    }
    return removed;
}

void Measure::insert_staff(Staff * /*staff*/, staff_idx_t staff_idx) {
    for (Segment *s = first(); s; s = s->next()) {
        s->insert_staff(staff_idx);
    }

    insert_m_staff(MStaff(score()), staff_idx);
}

RectF Measure::staff_page_bounding_rect(staff_idx_t staff_idx) const {
    System *s = system();
    IF_ASSERT_FAILED(s) { return RectF(); }
    RectF sys_staff_page_bbox = s->staff(staff_idx)->bbox().translated(s->page_pos());
    RectF measure_page_bbox = page_bounding_rect();
    return RectF(measure_page_bbox.x(), sys_staff_page_bbox.y(), measure_page_bbox.width(), sys_staff_page_bbox.height());
}

bool Measure::visible(staff_idx_t staff_idx) const {
    if (staff_idx >= score()->staves().size()) {
        LOGD("Measure::visible: bad staffIdx: %zu", staff_idx);
        return false;
    }
    if (system() && (system()->staves().empty() || !system()->staff(staff_idx)->show())) {
        return false;
    }
    if (score()->staff(staff_idx)->cutaway() && is_empty(staff_idx)) {
        return false;
    }
    return score()->staff(staff_idx)->layout_show() && mstaves_[staff_idx].visible();
}

bool Measure::stemless(staff_idx_t staff_idx) const {
    const Staff *staff = score()->staff(staff_idx);
    if (!staff) {
        return false;
    }

    return staff->stemless(tick()) || mstaves_[staff_idx].stemless() || staff->staff_type(tick())->stemless();
}

//    returns true if this measure is final actual measure of a section
//    takes into consideration fact that subsequent measures base objects
//    may have section break before encountering next actual measure

bool Measure::is_final_measure_of_section() const {
    const MeasureBase *mb = static_cast<const MeasureBase *>(this);

    do {
        if (mb->section_break()) {
            return true;
        }

        mb = mb->next();
    } while (mb && !mb->is_measure()); // loop until reach next actual measure or end of score

    return false;
}

LayoutBreak *Measure::section_break_element(bool include_next_frames) const {
    const MeasureBase *mb = static_cast<const MeasureBase *>(this);

    do {
        if (LayoutBreak *section_break = mb->section_break_element()) {
            return section_break;
        }

        mb = mb->next();
    } while (include_next_frames && mb && !mb->is_measure()); // loop until reach next actual measure or end of score

    return nullptr;
}

bool Measure::is_anacrusis() const {
    const MeasureBase *pm = prev();

    if (exclude_from_numbering() || !pm || pm->is_box() || pm->line_break() || pm->page_break() || pm->section_break()) {
        if (timesig() - ticks() > Fraction(0, 1)) {
            return true;
        }
    }
    return false;
}

bool Measure::is_first_in_system() const {
    IF_ASSERT_FAILED(system()) { return false; }
    return system()->first_measure() == this;
}

bool Measure::is_last_in_system() const {
    IF_ASSERT_FAILED(system()) { return false; }
    return system()->last_measure() == this;
}

bool Measure::is_first_in_section() const {
    for (MeasureBase *m = prev(); m; m = m->prev()) {
        if (m->section_break()) {
            return true;
        } else if (m->is_measure()) {
            return false;
        }
    }
    return true;
}

void Measure::scan_elements_impl(loia::FnRef<void(EngravingItem *)> func) {
    size_t nstaves = score()->nstaves();
    if (nstaves == 0) {
        return;
    }

    MeasureBase::scan_elements_impl(func);

    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        const MStaff &ms = mstaves_[staff_idx];
        MeasureNumber *measure_number = ms.measure_number();
        if (measure_number && measure_number->system_flag() && show_measure_number_on_staff(staff_idx)) {
            func(measure_number);
        }

        if (!(visible(staff_idx) && score()->staff(staff_idx)->layout_show()) && !is_cutaway_clef(staff_idx)) {
            continue;
        }

        if (measure_number && !measure_number->system_flag()) {
            func(measure_number);
        }

        if (ms.vspacer_up()) {
            func(ms.vspacer_up());
        }
        if (ms.vspacer_down()) {
            func(ms.vspacer_down());
        }

        if (is_mm_rest() && ms.mm_range_text()) {
            func(ms.mm_range_text());
        }
    }

    for (Segment *s = rendered_first(); s; s = s->rendered_next()) {
        if (!s->enabled()) {
            continue;
        }
        s->scan_elements(func);
    }
}

///   Connect two-notes tremolo and update duration types
///   for the involved chords.

void Measure::connect_tremolo() {
    const size_t ntracks = score()->ntracks();
    constexpr SegmentType st = SegmentType::CHORD_REST;
    for (Segment *s = first(st); s; s = s->next(st)) {
        for (track_idx_t i = 0; i < ntracks; ++i) {
            EngravingItem *e = s->element(i);
            if (!e || !e->is_chord()) {
                continue;
            }

            Chord *c = to_chord(e);
            TremoloTwoChord *tremolo = c->tremolo_two_chord();
            if (tremolo) {
                // Ensure correct duration type for chord
                c->set_duration_type(tremolo->duration_type());

                // If it is the first tremolo's chord, find the second
                // chord for tremolo, if needed.
                if (!tremolo->chord1()) {
                    tremolo->set_chords(c, tremolo->chord2());
                } else if (tremolo->chord1() != c || tremolo->chord2()) {
                    continue;
                }

                for (Segment *ls = s->next(st); ls; ls = ls->next(st)) {
                    if (EngravingItem *element = ls->element(i)) {
                        if (!element->is_chord()) {
                            LOGD("cannot connect tremolo");
                            continue;
                        }
                        Chord *nc = to_chord(element);
                        tremolo->set_chords(c, nc);
                        nc->set_tremolo_two_chord(tremolo);
                        break;
                    }
                }

                if (!tremolo->chord2()) {
                    // this is an invalid tremolo! a continued tremolo was started on one note without a valid next note in that measure
                    // remove the tremolo entirely
                    c->set_tremolo_two_chord(nullptr);
                    score()->remove_element(tremolo);
                }
            }
        }
    }
}

//    Create a voice on demand by filling the measure
//    with a whole measure rest.
//    Check if there are any chord/rests in track; if
//    not create a whole measure rest

void Measure::create_voice(int track) {
    for (Segment *s = first(); s; s = s->next()) {
        if (s->segment_type() != SegmentType::CHORD_REST) {
            continue;
        }
        if (s->element(track) == 0) {
            score()->set_rest(s->tick(), track, ticks(), true, 0);
        }
        break;
    }
}

void Measure::sort_staves(loia::Vec<staff_idx_t> &dst) {
    loia::Vec<MStaff> ms;
    ms.reserve(dst.size());
    for (staff_idx_t idx : dst) {
        ms.push_back(loia::move(mstaves_[idx]));
    }
    mstaves_ = loia::move(ms);

    for (Segment &s : segments_) {
        s.sort_staves(dst);
    }

    for (EngravingItem *e : el()) {
        if (e->track() == muse::nidx || e->is_top_system_object()) {
            continue;
        }
        voice_idx_t voice = e->voice();
        staff_idx_t staff_idx = e->staff_idx();
        staff_idx_t idx = muse::index_of(dst, staff_idx);
        e->set_track(idx * ::mu::engraving::voices + voice);
    }

    score()->update_play_count_text(this);
}

///   Check for more than on voice in this measure and staff and
///   set MStaff->hasVoices

void Measure::check_multi_voices(staff_idx_t staff_idx) {
    if (has_voices(staff_idx, tick(), ticks())) {
        mstaves_[staff_idx].set_has_voices(true);
    } else {
        mstaves_[staff_idx].set_has_voices(false);
    }
}

bool Measure::has_voices(staff_idx_t staff_idx, Fraction stick, Fraction len, bool consider_invisible, bool rendered) const {
    Staff *st = score()->staff(staff_idx);
    rendered = rendered && st->part()->is_shared_part();
    if (st->is_tab_staff(stick)) {
        // TODO: tab staves use different rules for stem direction etc
        // see for example https://musescore.org/en/node/308371
        // we should consider coming up with a more comprehensive solution
        // but for now, we are forcing measures on tab staves to be consider as a whole -
        // either they have voices or not
        // (rather than checking tick ranges)
        stick = tick();
        len = stretched_len(st);
    }

    track_idx_t strack = staff_idx * ::mu::engraving::voices + 1;
    track_idx_t etrack = staff_idx * ::mu::engraving::voices + ::mu::engraving::voices;
    Fraction etick = stick + len;

    for (Segment *s = rendered ? rendered_first() : first(SegmentType::CHORD_REST); s;
         s = rendered ? s->rendered_next() : s->next(SegmentType::CHORD_REST)) {
        if (!s->is_chord_rest_type()) continue;
        if (s->tick() >= etick) {
            break;
        }
        for (track_idx_t track = strack; track < etrack; ++track) {
            ChordRest *cr = to_chord_rest(rendered ? s->effective_element(track) : s->element(track));
            if (cr) {
                if (cr->end_tick() <= stick) {
                    continue;
                }
                if (consider_invisible) {
                    return true;
                }
                bool v = false;
                if (cr->is_chord()) {
                    Chord *c = to_chord(cr);

                    // consider a chord visible if stem, hook(s) or beam(s) are visible
                    const auto visible = [&](AuthoredChildRole role) {
                        const auto *entry = c->authored_overrides.find({role}, Pid::VISIBLE);
                        return !entry || entry->value.to_bool();
                    };
                    if ((c->should_have_stem() && visible(AuthoredChildRole::STEM)) ||
                        (c->should_have_hook() && visible(AuthoredChildRole::HOOK)) || (c->beam() && c->beam()->visible())) {
                        v = true;
                    } else {
                        // or any of its notes
                        for (Note *n : c->notes()) {
                            if (n->visible()) {
                                v = true;
                                break;
                            }
                        }
                    }
                } else if (cr->is_rest()) {
                    v = cr->visible() && !to_rest(cr)->is_gap();
                }
                if (v) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool Measure::has_voice(track_idx_t track) const {
    if (track >= score()->ntracks()) {
        return false;
    }
    for (Segment *s = first(); s; s = s->next()) {
        if (s->segment_type() != SegmentType::CHORD_REST) {
            continue;
        }
        if (s->element(track)) {
            return true;
        }
    }
    return false;
}

///   Check if the measure is filled by a full-measure rest, or is
///   full of rests on this staff, that may have fermatas on them.
///   If staff is -1, then check for all staves.

bool Measure::is_empty(staff_idx_t staff_idx, bool rendered) const {
    rendered = rendered && staff_idx != muse::nidx && score()->staff(staff_idx)->part()->is_shared_part();
    if (is_mm_rest()) {
        return true;
    }
    track_idx_t strack = 0;
    track_idx_t etrack = 0;
    if (staff_idx == muse::nidx) {
        strack = 0;
        etrack = score()->nstaves() * ::mu::engraving::voices;
    } else {
        strack = staff_idx * ::mu::engraving::voices;
        etrack = strack + ::mu::engraving::voices;
    }
    if (is_measure_repeat_group(staff_idx)) {
        return false;
    }
    for (Segment *s = rendered ? rendered_first() : first(SegmentType::CHORD_REST); s;
         s = rendered ? s->rendered_next() : s->next(SegmentType::CHORD_REST)) {
        if (!s->is_chord_rest_type()) continue;
        for (track_idx_t track = strack; track < etrack; ++track) {
            EngravingItem *e = (rendered ? s->effective_element(track) : s->element(track));
            if (e && !e->is_rest()) {
                return false;
            }
            // Check for cross-staff chords
            bool has_staves = score()->staff(track / ::mu::engraving::voices)->part()->staves().size() > 1;
            if (has_staves) {
                if (strack >= ::mu::engraving::voices) {
                    e = (rendered ? s->effective_element(track - ::mu::engraving::voices) : s->element(track - ::mu::engraving::voices));
                    if (e && !e->is_rest() && e->v_staff_idx() == staff_idx) {
                        return false;
                    }
                }
                if (etrack < score()->nstaves() * ::mu::engraving::voices) {
                    e = (rendered ? s->effective_element(track + ::mu::engraving::voices) : s->element(track + ::mu::engraving::voices));
                    if (e && !e->is_rest() && e->v_staff_idx() == staff_idx) {
                        return false;
                    }
                }
            }
        }
        auto check_annotation = [&](EngravingItem *a) {
            if (a && staff_idx == muse::nidx) {
                return true;
            }
            if (!a || a->system_flag() || !a->visible() || a->is_fermata()) {
                return false;
            }
            size_t atrack = a->track();
            return atrack >= strack && atrack < etrack;
        };
        if (rendered) {
            for (EngravingItem *a : s->rendered_annotations()) {
                if (check_annotation(a)) {
                    return false;
                }
            }
        } else {
            for (EngravingItem *a : s->annotations()) {
                if (check_annotation(a)) {
                    return false;
                }
            }
        }
    }
    return true;
}

///    Check for empty measure with only
///    a Courtesy Clef before End Bar Line

bool Measure::is_cutaway_clef(staff_idx_t staff_idx) const {
    if (!score()->staff(staff_idx) || staff_idx >= mstaves_.size()) {
        return false;
    }
    bool empty = (score()->staff(staff_idx)->cutaway() && is_empty(staff_idx)) || !mstaves_[staff_idx].visible();
    if (!empty) {
        return false;
    }
    track_idx_t strack;
    track_idx_t etrack;
    if (staff_idx == muse::nidx) {
        strack = 0;
        etrack = score()->nstaves() * ::mu::engraving::voices;
    } else {
        strack = staff_idx * ::mu::engraving::voices;
        etrack = strack + ::mu::engraving::voices;
    }
    // find segment before EndBarLine
    Segment *s = nullptr;
    for (Segment *ls = rendered_last(); ls; ls = ls->rendered_prev()) {
        if (ls->segment_type() == SegmentType::END_BAR_LINE) {
            s = ls->rendered_prev();
            break;
        }
    }
    while (s && (s->is_time_tick_type() || s->is_breath_type())) {
        s = s->rendered_prev();
    }
    if (!s) {
        return false;
    }
    for (track_idx_t track = strack; track < etrack; ++track) {
        EngravingItem *e = s->effective_element(track);
        if (!e || !e->is_clef()) {
            continue;
        }
        if ((next_measure() && (next_measure()->system() == system())) || to_clef(e)->show_courtesy()) {
            return true;
        }
    }
    return false;
}

//    Check for an empty measure, filled with full measure
//    rests.

bool Measure::is_full_measure_rest() const {
    track_idx_t strack = 0;
    track_idx_t etrack = score()->nstaves() * ::mu::engraving::voices;

    Segment *s = first(SegmentType::CHORD_REST);
    for (track_idx_t track = strack; track < etrack; ++track) {
        EngravingItem *e = s->element(track);
        if (e) {
            if (!e->is_rest()) {
                return false;
            }
            Rest *rest = to_rest(e);
            if (rest->duration_type().type() != DurationType::V_MEASURE) {
                return false;
            }
        }
    }
    return true;
}

bool Measure::empty() const {
    if (exclude_from_numbering()) {
        return false;
    }
    int n = 0;
    track_idx_t tracks = mstaves_.size() * ::mu::engraving::voices;
    static const SegmentType st = SegmentType::CHORD_REST;
    for (const Segment *s = first(st); s; s = s->next(st)) {
        bool rest_found = false;
        for (track_idx_t track = 0; track < tracks; ++track) {
            if ((track % ::mu::engraving::voices) == 0 && !score()->staff(track / ::mu::engraving::voices)->layout_show()) {
                track += ::mu::engraving::voices - 1;
                continue;
            }
            if (s->element(track)) {
                if (!s->element(track)->is_rest()) {
                    return false;
                }
                rest_found = true;
            }
        }
        if (rest_found) {
            ++n;
        }
        // measure is not empty if there is more than one rest
        if (n > 1) {
            return false;
        }
    }
    return true;
}

bool Measure::is_only_rests(track_idx_t track) const {
    static const SegmentType st = SegmentType::CHORD_REST;
    for (const Segment *s = first(st); s; s = s->next(st)) {
        if (s->segment_type() != st || !s->element(track)) {
            continue;
        }
        if (!s->element(track)->is_rest()) {
            return false;
        }
    }
    return true;
}

bool Measure::is_only_gap_rests(track_idx_t track) const {
    static const SegmentType st{SegmentType::CHORD_REST};
    for (const Segment *s = first(st); s; s = s->next(st)) {
        if (s->segment_type() != st || !s->element(track)) {
            continue;
        }
        if (!s->element(track)->is_rest() || !to_rest(s->element(track))->is_gap()) {
            return false;
        }
    }
    return true;
}

Fraction Measure::stretched_len(const Staff *staff) const { return ticks() * staff->time_stretch(tick()); }

Measure *Measure::clone_measure(Score *sc, const Fraction &tick, TieMap *tie_map) {
    Measure *m = Factory::create_measure(sc);
    m->timesig_ = timesig_;
    m->len_ = len_;
    m->repeat_count_ = repeat_count_;

    assert(sc->staves().size() >=
           mstaves_.size()); // destination score we're cloning into must have at least as many staves as measure being cloned

    m->set_measure_number(measure_number());
    m->set_measure_number_offset(measure_number_offset());
    m->set_exclude_from_numbering(exclude_from_numbering());
    m->user_stretch_ = user_stretch_;
    m->break_multi_measure_rest_ = break_multi_measure_rest_;
    m->playback_count_ = playback_count_;

    m->set_tick(tick);
    m->set_line_break(line_break());
    m->set_page_break(page_break());
    m->set_section_break(section_break());

    m->set_header(header());
    m->set_trailer(trailer());

    size_t tracks = sc->nstaves() * ::mu::engraving::voices;
    TupletMap tuplet_map;

    for (Segment *oseg = first(); oseg; oseg = oseg->next()) {
        Segment *s = Factory::create_segment(m, oseg->segment_type(), oseg->rtick());
        s->set_visible(oseg->visible());

        m->segments_.push_back(s);
        for (track_idx_t track = 0; track < tracks; ++track) {
            EngravingItem *oe = oseg->element(track);
            for (EngravingItem *e : oseg->annotations()) {
                if (e->generated() || e->track() != track) {
                    continue;
                }
                EngravingItem *ne = e->clone();
                ne->set_track(track);
                ne->set_offset(e->offset());
                ne->set_score(sc);
                s->add(ne);
            }
            if (!oe) {
                continue;
            }
            EngravingItem *ne = oe->clone();
            if (oe->is_chord_rest()) {
                ChordRest *ocr = to_chord_rest(oe);
                ChordRest *ncr = to_chord_rest(ne);
                Tuplet *ot = ocr->tuplet();
                if (ot) {
                    Tuplet *nt = tuplet_map.find_new(ot);
                    if (nt == 0) {
                        nt = Factory::copy_tuplet(*ot);
                        nt->clear();
                        nt->set_track(track);
                        nt->set_score(sc);
                        nt->set_ownership_parent(m);
                        nt->set_tick(m->tick() + ot->rtick());
                        tuplet_map.add(ot, nt);
                    }
                    ncr->set_tuplet(nt);
                    nt->add(ncr);
                }
                if (oe->is_chord()) {
                    Chord *och = to_chord(ocr);
                    Chord *nch = to_chord(ncr);
                    size_t n = och->notes().size();
                    for (size_t i = 0; i < n; ++i) {
                        Note *on = och->notes()[i];
                        Note *nn = nch->notes()[i];
                        if (on->tie_for()) {
                            Tie *tie = on->tie_for()->clone();
                            tie->set_score(sc);
                            nn->set_tie_for(tie);
                            tie->set_start_note(nn);
                            tie_map->add(on->tie_for(), tie);
                        }
                        if (on->tie_back()) {
                            Tie *tie = tie_map->find_new(on->tie_back());
                            if (tie) {
                                nn->set_tie_back(tie);
                                tie->set_end_note(nn);
                            } else {
                                LOGD("cloneMeasure: cannot find tie, track %zu", track);
                            }
                        }
                    }
                }
            }
            ne->set_offset(oe->offset());
            ne->set_score(sc);
            s->add(ne);
        }
    }
    for (EngravingItem *e : el()) {
        EngravingItem *ne = e->clone();
        ne->set_score(sc);
        ne->set_offset(e->offset());
        m->add(ne);
    }
    return m;
}

Fraction Measure::snap(const Fraction &tick, const PointF p) const {
    Segment *s = first();
    for (; s->next(); s = s->next()) {
        double x = s->x();
        double dx = s->next()->x() - x;
        if (s->tick() == tick) {
            x += dx / 3.0 * 2.0;
        } else if (s->next()->tick() == tick) {
            x += dx / 3.0;
        } else {
            x += dx * .5;
        }
        if (p.x() < x) {
            break;
        }
    }
    return s->tick();
}

Fraction Measure::snap_note(const Fraction & /*tick*/, const PointF p, int staff) const {
    Segment *s = first();
    for (;;) {
        Segment *ns = s->next();
        while (ns && ns->element(staff) == 0) {
            ns = ns->next();
        }
        if (ns == 0) {
            break;
        }
        double x = s->x();
        double nx = x + (ns->x() - x) * .5;
        if (p.x() < nx) {
            break;
        }
        s = ns;
    }
    return s->tick();
}

///   Finds a segment which x position is most close to the
///   given \p x.
///   \param x The x coordinate in measure coordinates.
///   \param st Type of segments to search.
///   \param strack start of track range (strack included)
///   in which the found segment should contain elements.
///   \param etrack end of track range (etrack excluded)
///   in which the found segment should contain elements.
///   \param preferredSegment If not nullptr, will give
///   more space to the given segment when searching it by
///   coordinate.
///   \returns The segment that was found.

Segment *Measure::search_segment(double x, SegmentType st, track_idx_t strack, track_idx_t etrack, const Segment *preferred_segment,
                                 double spacing_factor) const {
    const track_idx_t last_track = etrack - 1;
    for (Segment *segment = first(st); segment; segment = segment->next(st)) {
        if (!segment->has_elements(strack, last_track)) {
            continue;
        }
        if (segment->is_time_tick_type() && segment->rtick() == ticks()) {
            continue;
        }
        Segment *ns = segment->next(st);
        for (; ns; ns = ns->next(st)) {
            if (ns->has_elements(strack, last_track)) {
                break;
            }
        }
        if (!ns) {
            return segment;
        }
        if (preferred_segment == segment) {
            if (x < (segment->x() + (ns->x() - segment->x()))) {
                return segment;
            }
        } else if (preferred_segment == ns) {
            if (x <= segment->x()) {
                return segment;
            }
        } else {
            if (x < (segment->x() + (ns->x() - segment->x()) * spacing_factor)) {
                return segment;
            }
        }
    }
    return nullptr;
}

PropertyValue Measure::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TIMESIG_NOMINAL: return PropertyValue::from_value(timesig_);
        case Pid::TIMESIG_ACTUAL: return PropertyValue::from_value(len_);
        case Pid::EXCLUDE_FROM_NUMBERING: return exclude_from_numbering();
        case Pid::MEASURE_NUMBER_OFFSET: return measure_number_offset();
        case Pid::MEASURE_NUMBER_MODE: return int(measure_number_mode());
        case Pid::BREAK_MMR: return break_multi_measure_rest();
        case Pid::REPEAT_COUNT: return repeat_count();
        case Pid::USER_STRETCH: return user_stretch();
        case Pid::REPEAT_END: return repeat_end();
        case Pid::REPEAT_START: return repeat_start();
        case Pid::REPEAT_JUMP: return repeat_jump();
        default: return MeasureBase::get_property_impl(property_id);
    }
}

bool Measure::set_property_impl(Pid property_id, const PropertyValue &value) {
    switch (property_id) {
        case Pid::TIMESIG_NOMINAL: timesig_ = value.value<Fraction>(); break;
        case Pid::TIMESIG_ACTUAL: len_ = value.value<Fraction>(); break;
        case Pid::EXCLUDE_FROM_NUMBERING:
            set_exclude_from_numbering(value.to_bool());
            trigger_layout_all();
            return true;
        case Pid::MEASURE_NUMBER_OFFSET:
            set_measure_number_offset(value.to_int());
            trigger_layout_all();
            return true;
        case Pid::MEASURE_NUMBER_MODE: set_measure_number_mode(MeasureNumberMode(value.to_int())); break;
        case Pid::BREAK_MMR: set_break_multi_measure_rest(value.to_bool()); break;
        case Pid::REPEAT_COUNT:
            set_repeat_count(value.to_int());
            score()->invalidate_repeat_list();
            score()->update_play_count_text(this);
            break;
        case Pid::USER_STRETCH: set_user_stretch(value.to_double()); break;
        case Pid::REPEAT_END:
            set_repeat_end(value.to_bool());
            score()->invalidate_repeat_list();
            break;
        case Pid::REPEAT_START:
            set_repeat_start(value.to_bool());
            score()->invalidate_repeat_list();
            break;
        case Pid::REPEAT_JUMP:
            set_repeat_jump(value.to_bool());
            score()->invalidate_repeat_list();
            break;
        default: return MeasureBase::set_property_impl(property_id, value);
    }
    trigger_layout();
    return true;
}

PropertyValue Measure::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::TIMESIG_NOMINAL:
        case Pid::TIMESIG_ACTUAL: return PropertyValue();
        case Pid::EXCLUDE_FROM_NUMBERING: return false;
        case Pid::MEASURE_NUMBER_OFFSET: return 0;
        case Pid::MEASURE_NUMBER_MODE: return int(MeasureNumberMode::AUTO);
        case Pid::BREAK_MMR: return false;
        case Pid::REPEAT_COUNT: return 2;
        case Pid::USER_STRETCH: return 1.0;
        case Pid::REPEAT_END:
        case Pid::REPEAT_START:
        case Pid::REPEAT_JUMP: return false;
        default: break;
    }
    return MeasureBase::property_default_impl(property_id);
}

void Measure::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    if ((get_property(id) == v) && (property_flags(id) == ps)) {
        return;
    }
    if (id == Pid::REPEAT_START || id == Pid::REPEAT_END) {
        // change also coresponding mmRestMeasure
        Measure *m = const_cast<Measure *>(to_measure(this)->covering_mm_rest_or_this());
        if (m != this) {
            m->change_property(id, v);
        }
    }
    EngravingObject::change_property_impl(id, v, ps);
}

//    this is a multi measure rest
//    returns first measure of replaced sequence of empty measures

Measure *Measure::mm_rest_first() const {
    assert(is_mm_rest());
    return ldata()->mm_rest_first;
}

//    this is a multi measure rest
//    returns last measure of replaced sequence of empty measures

Measure *Measure::mm_rest_last() const {
    assert(is_mm_rest());
    if (auto *last = ldata()->mm_rest_last) return last;
    auto *last = mm_rest_first();
    for (int i = 1; last && i < mm_rest_count() && last->next_measure(); ++i) last = last->next_measure();
    return last;
}

//    if multi-measure rests are enabled,
//        and this measure is covered by an MMRest,
//            return that MMRest.
//    otherwise, return the measure itself.

Measure *Measure::covering_mm_rest_or_this() {
    if (!style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS)) {
        return this;
    }

    if (mm_rest()) {
        return mm_rest();
    }

    if (is_mm_rest()) {
        return this;
    }

    const Measure *m = this;
    while (m && !m->mm_rest()) {
        m = m->prev_measure();
    }

    if (m && !m->mm_rest()->mm_rest_last()->is_before(this)) {
        return m->mm_rest();
    }

    return this;
}

const Measure *Measure::covering_mm_rest_or_this() const { return const_cast<Measure *>(this)->covering_mm_rest_or_this(); }

int Measure::measure_repeat_count(staff_idx_t staff_idx) const {
    if (staff_idx >= mstaves_.size()) {
        return 0;
    }

    return mstaves_[staff_idx].measure_repeat_count();
}

bool Measure::contains_measure_repeat(const staff_idx_t staff_idx_from, const staff_idx_t staff_idx_to) const {
    for (staff_idx_t idx = staff_idx_from; idx <= staff_idx_to; ++idx) {
        if (measure_repeat_count(idx) > 0) {
            return true;
        }
    }

    return false;
}

void Measure::set_measure_repeat_count(int n, staff_idx_t staff_idx) {
    if (staff_idx >= mstaves_.size()) {
        return;
    }

    mstaves_[staff_idx].set_measure_repeat_count(n);
}

bool Measure::is_measure_repeat_group(staff_idx_t staff_idx) const { return measure_repeat_count(staff_idx) > 0; }

//    true if this and next measure are part of same MeasureRepeat group

bool Measure::is_measure_repeat_group_with_next_m(staff_idx_t staff_idx) const {
    if (!is_measure_repeat_group(staff_idx) || !next_measure() || !next_measure()->is_measure_repeat_group(staff_idx)) {
        return false;
    }
    if (measure_repeat_count(staff_idx) == next_measure()->measure_repeat_count(staff_idx) - 1) {
        return true;
    }
    return false;
}

//    true if this and prev measure are part of same MeasureRepeat group

bool Measure::is_measure_repeat_group_with_prev_m(staff_idx_t staff_idx) const { return measure_repeat_count(staff_idx) > 1; }

//    for measures within group containing MeasureRepeat,
//    return the measure (possibly this) at start of group

Measure *Measure::first_of_measure_repeat_group(staff_idx_t staff_idx) const {
    if (!is_measure_repeat_group(staff_idx)) {
        return nullptr;
    }
    Measure *m = const_cast<Measure *>(this);
    for (int i = 1; i < measure_repeat_count(staff_idx); ++i) {
        m = m->prev_measure();
    }
    return m;
}

//    access MeasureRepeat element from anywhere in related group

MeasureRepeat *Measure::measure_repeat_element(staff_idx_t staff_idx) const {
    Measure *m = first_of_measure_repeat_group(staff_idx);
    if (!m) {
        return nullptr;
    }
    while (m && m->is_measure_repeat_group(staff_idx)) {
        track_idx_t strack = staff2track(staff_idx);
        track_idx_t etrack = staff2track(staff_idx + 1);
        for (track_idx_t track = strack; track < etrack; ++track) {
            // should only be in first track, but just in case
            for (Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
                // should only be in first segment, but just in case
                EngravingItem *e = s->element(track);
                if (e && e->is_measure_repeat()) {
                    return to_measure_repeat(e);
                }
            }
        }
        Measure *nm = m->next_measure();
        if (nm && nm->measure_repeat_count(staff_idx) == m->measure_repeat_count(staff_idx) + 1) {
            m = nm;
        } else {
            break;
        }
    }
    return nullptr;
}

int Measure::measure_repeat_num_measures(staff_idx_t staff_idx) const {
    MeasureRepeat *el = measure_repeat_element(staff_idx);
    if (!el) {
        return 0;
    }
    return el->num_measures();
}

bool Measure::is_one_measure_repeat(staff_idx_t staff_idx) const { return measure_repeat_num_measures(staff_idx) == 1; }

bool Measure::next_is_one_measure_repeat(staff_idx_t staff_idx) const {
    if (!next_measure()) {
        return false;
    }
    return next_measure()->is_one_measure_repeat(staff_idx);
}

bool Measure::prev_is_one_measure_repeat(staff_idx_t staff_idx) const {
    if (!prev_measure()) {
        return false;
    }
    return prev_measure()->is_one_measure_repeat(staff_idx);
}

ChordRest *Measure::last_chord_rest(track_idx_t track) const {
    for (const Segment *seg = last(); seg; seg = seg->prev()) {
        if (!seg->is_chord_rest_type()) {
            continue;
        }
        ChordRest *cr = seg->cr(track);
        if (!cr) {
            continue;
        }

        return cr;
    }
    return nullptr;
}

ChordRest *Measure::first_chord_rest(track_idx_t track) const {
    for (const Segment *seg = first(); seg; seg = seg->next()) {
        if (!seg->is_chord_rest_type()) {
            continue;
        }
        ChordRest *cr = seg->cr(track);
        if (!cr) {
            continue;
        }

        return cr;
    }
    return nullptr;
}

double Measure::user_stretch() const { return user_stretch_; }

double Measure::first_note_rest_segment_x(bool leading) const {
    const System *sys = system();
    double margin = style().style_absolute(Sid::HEADER_TO_LINE_START_DISTANCE);
    for (const Segment *seg = rendered_first(); seg; seg = seg->rendered_next()) {
        if (seg->is_chord_rest_type()) {
            double note_rest_pos = seg->measure()->pos().x() + seg->pos().x();
            if (!leading) {
                return note_rest_pos;
            }

            // first CR found; back up to previous segment
            seg = seg->rendered_prev_active();
            while (seg && (seg->all_elements_invisible() || seg->has_time_sig_above_staves())) {
                seg = seg->rendered_prev_active();
            }
            if (seg) {
                // find maximum width
                double width = 0.0;
                size_t n = score()->nstaves();
                for (staff_idx_t i = 0; i < n; ++i) {
                    if (!sys->staff(i)->show()) {
                        continue;
                    }
                    EngravingItem *e = seg->effective_element(i * ::mu::engraving::voices);
                    if (e && e->add_to_skyline()) {
                        width = std::max(width, e->pos().x() + e->ldata()->bbox().right());
                    }
                }
                if (seg->is_start_repeat_bar_line_type()) {
                    margin = style().style_absolute(Sid::LINE_END_TO_BARLINE_DISTANCE);
                }
                return std::min(seg->measure()->pos().x() + seg->pos().x() + width + margin, note_rest_pos);
            } else if (!is_first_in_system() && !is_first_in_section() && prev_measure()) {
                const BarLine *end_bl = prev_measure()->rendered_end_bar_line();
                const Segment *end_bl_seg = end_bl ? end_bl->segment() : nullptr;

                if (!end_bl_seg) {
                    return note_rest_pos;
                }

                double width = 0.0;
                if (end_bl && end_bl->add_to_skyline()) {
                    width = std::max(width, end_bl->pos().x() + end_bl->ldata()->bbox().right());
                }

                const double start_bl_margin = style().style_absolute(Sid::BARLINE_TO_LINE_START_DISTANCE);

                return std::min(end_bl_seg->measure()->pos().x() + end_bl_seg->pos().x() + width + start_bl_margin, note_rest_pos);
            } else {
                return note_rest_pos;
            }
        }
    }

    return margin;
}

double Measure::ending_x_for_open_ended_lines() const {
    const System *sys = system();
    double margin = style().style_absolute(Sid::LINE_END_TO_BARLINE_DISTANCE);
    double system_end_x = sys->ldata()->bbox().width();

    Segment *last_seg = rendered_last();
    while (last_seg && !last_seg->is_type(SegmentType::BAR_LINE_TYPES)) {
        last_seg = last_seg->rendered_prev_enabled();
    }
    if (!last_seg) {
        return system_end_x - margin;
    }

    return last_seg->x() + x() - margin;
}

void Measure::style_changed_impl() {
    if (end_bar_line_type() == BarLineType::END_REPEAT) {
        score()->update_play_count_text(this);
    }
    MeasureBase::style_changed_impl();
}

//    set ticks for all segments
//       return minTick

void Measure::compute_ticks() {
    for (Segment *segment = first_active(); segment; segment = segment->next_active()) {
        Segment *next_segment = segment->next_active();
        Fraction next_tick = next_segment ? next_segment->rtick() : ticks();
        segment->set_ticks(next_tick - segment->rtick());
    }

    for (Segment *segment = first(SegmentType::TIME_TICK); segment; segment = segment->next(SegmentType::TIME_TICK)) {
        segment->set_ticks(Fraction(0, 1));
        Segment *next_segment = segment->next();
        while (next_segment) {
            Fraction tick_diff = next_segment->rtick() - segment->rtick();
            if (!tick_diff.is_zero()) {
                segment->set_ticks(tick_diff);
                break;
            }
            next_segment = next_segment->next();
        }
        if (segment->ticks().is_zero()) {
            segment->set_ticks(ticks() - segment->rtick());
        }
    }
}

//      determine if measure is anacrusis
//      and return tick offset relative to measure end

Fraction Measure::anacrusis_offset() const { return is_anacrusis() ? (timesig() - ticks()) : Fraction(0, 1); }

//      return the first one

const BarLine *Measure::end_bar_line() const { return end_bar_line(0, true); }

const BarLine *Measure::end_bar_line(staff_idx_t staff_idx, bool first) const {
    // search barline segment:
    Segment *s = last();
    while (s && !s->is_end_bar_line_type()) {
        s = s->prev();
    }

    if (s) {
        for (const EngravingItem *e : s->elist()) {
            // Return first barline or barline with matching staffIdx
            if (e && (e->staff_idx() == staff_idx || first)) {
                return to_bar_line(e);
            }
        }
    }
    return nullptr;
}

//    Assume all barlines have same type if there is more
//    than one.

BarLineType Measure::end_bar_line_type() const {
    const BarLine *bl = end_bar_line();
    return bl ? bl->bar_line_type() : BarLineType::NORMAL;
}

//    Assume all barlines have same visibility if there is more
//    than one.

bool Measure::end_bar_line_visible() const {
    const BarLine *bl = end_bar_line();
    return bl ? bl->visible() : true;
}

const BarLine *Measure::start_bar_line() const { return start_bar_line(0, true); }

const BarLine *Measure::start_bar_line(staff_idx_t staff_idx, bool first_staff) const {
    // search barline segment:
    Segment *s = first();
    while (s && !(s->is_start_repeat_bar_line_type() || s->is_begin_bar_line_type())) {
        s = s->next();
    }
    // search first element
    if (s) {
        for (const EngravingItem *e : s->elist()) {
            if (e && (e->staff_idx() == staff_idx || first_staff)) {
                return to_bar_line(e);
            }
        }
    }
    return nullptr;
}

void Measure::trigger_layout_impl() const {
    if (prev() || next()) { // avoid triggering layout before getting added to a score
        score()->set_layout(tick(), end_tick(), 0, score()->nstaves() - 1, this);
    }
}

void Measure::trigger_layout(staff_idx_t staff_idx) const { score()->set_layout(tick(), end_tick(), staff_idx, staff_idx, this); }

//     Create a *generated* barline with the given type and
//     properties if none exists. Modify if it exists.
//     Useful for import filters.

void Measure::set_end_bar_line_type(BarLineType val, track_idx_t track, bool visible, Color color) {
    Segment *seg = ensure_segment(SegmentType::END_BAR_LINE, end_tick());
    // get existing bar line for this staff, if any
    BarLine *bl = to_bar_line(seg->element(track));
    if (!bl) {
        // no suitable bar line: create a new one
        bl = Factory::create_bar_line(seg);
        bl->set_track(track);
        Part *part = score()->staff(track / ::mu::engraving::voices)->part();
        // by default, barlines for multi-staff parts should span across staves
        if (part && part->nstaves() > 1) {
            bl->set_span_staff(true);
        }
        score()->add_element(bl);
    }
    bl->set_generated(false);
    bl->set_bar_line_type(val);
    bl->set_visible(visible);
    if (color.is_valid()) {
        bl->set_color(color);
    }
}

void Measure::check_header() {
    for (Segment *seg = rendered_first(); seg; seg = seg->rendered_next()) {
        if (seg->enabled() && seg->header()) {
            set_header(seg->header());
            break;
        }
    }
}

void Measure::check_trailer() {
    for (Segment *seg = rendered_last(); seg != rendered_first(); seg = seg->rendered_prev()) {
        if (seg->enabled() && seg->trailer()) {
            set_trailer(seg->trailer());
            break;
        }
    }
}

void Measure::check_end_of_measure_change() {
    bool found = false;
    for (Segment *seg = last(); seg != first(); seg = seg->prev()) {
        if (seg->end_of_measure_change()) {
            set_end_of_measure_change(seg->end_of_measure_change());
            found = true;
            break;
        }
    }

    if (!found) {
        set_end_of_measure_change(false);
    }
}

bool Measure::can_add_string_tunings(staff_idx_t staff_idx) const {
    Staff *staff = score()->staff(staff_idx);
    if (!staff) {
        return false;
    }

    if (!staff->is_primary_staff()) {
        staff = staff->primary_staff();
        if (!staff) {
            return false;
        }

        staff_idx = staff->idx();
    }

    const StringData *string_data = staff->origin_part(tick())->instrument(tick())->string_data();
    if (!string_data || string_data->fretted_strings() == 0) {
        return false;
    }

    // already a string tunings element in this measure
    bool already_has_string_tunings = false;
    for (const Segment &segment : segments_) {
        for (EngravingItem *element : segment.annotations()) {
            if (element && element->is_string_tunings() && element->staff_idx() == staff_idx) {
                already_has_string_tunings = true;
                break;
            }
        }
    }

    return !already_has_string_tunings;
}

bool Measure::can_add_staff_type_change(staff_idx_t staff_idx) const {
    if (is_mm_rest()) {
        return false;
    }

    for (const EngravingObject *child : el()) {
        if (!child || !child->is_staff_type_change()) {
            continue;
        }

        const StaffTypeChange *stc = to_staff_type_change(child);
        if (stc->staff_idx() == staff_idx) {
            // Staff already has a StaffTypeChange at this measure...
            return false;
        }
    }

    return true;
}

Fraction Measure::max_ticks() const {
    Segment *s = first();
    Fraction maxticks = Fraction(0, 1);
    if (is_mm_rest()) {
        return timesig();
    }
    while (s) {
        if (s->enabled() && s->is_chord_rest_type()) {
            maxticks = std::max(maxticks, s->ticks());
        }
        s = s->next();
    }
    return maxticks;
}

void Measure::respace_segments() {
    double x = 0.0;
    // Find starting x position (i.e. position of first relevant segment)
    for (Segment *rendered = rendered_first(); rendered; rendered = rendered->rendered_next()) {
        Segment &s = *rendered;
        if (s.enabled() && s.visible() && !s.all_elements_invisible()) {
            x = s.x();
            break;
        }
    }
    // Start respacing segments
    for (Segment *rendered = rendered_first(); rendered; rendered = rendered->rendered_next()) {
        Segment &s = *rendered;
        if (s.is_time_tick_type()) {
            continue;
        }
        s.mutldata()->set_pos_x(x);
        if (s.enabled() && s.visible() && !s.all_elements_invisible()) {
            x += s.width(LdAccess::BAD);
        }
    }
    // Update measure width
    set_width(x);
}
} // namespace mu::engraving

void Measure::compute_rendered_ticks() {
    Segment *start = rendered_first_enabled();
    if (start && !start->is_active()) start = start->rendered_next_active();
    for (Segment *segment = start; segment; segment = segment->rendered_next_active()) {
        Segment *next_segment = segment->rendered_next_active();
        Fraction next_tick = next_segment ? next_segment->rtick() : ticks();
        segment->set_ticks(next_tick - segment->rtick());
    }

    for (Segment *segment = rendered_first(SegmentType::TIME_TICK); segment; segment = segment->rendered_next(SegmentType::TIME_TICK)) {
        segment->set_ticks(Fraction(0, 1));
        Segment *next_segment = segment->rendered_next();
        while (next_segment) {
            Fraction tick_diff = next_segment->rtick() - segment->rtick();
            if (!tick_diff.is_zero()) {
                segment->set_ticks(tick_diff);
                break;
            }
            next_segment = next_segment->rendered_next();
        }
        if (segment->ticks().is_zero()) {
            segment->set_ticks(ticks() - segment->rtick());
        }
    }
}

const BarLine *Measure::rendered_end_bar_line() const { return rendered_end_bar_line(0, true); }

const BarLine *Measure::rendered_end_bar_line(staff_idx_t staff_idx, bool first) const {
    Segment *s = rendered_last();
    while (s && !s->is_end_bar_line_type()) {
        s = s->rendered_prev();
    }

    if (s) {
        for (const EngravingItem *e : s->effective_elements()) {
            if (e && (e->staff_idx() == staff_idx || first)) {
                return to_bar_line(e);
            }
        }
    }
    return nullptr;
}

BarLineType Measure::rendered_end_bar_line_type() const {
    const BarLine *bl = rendered_end_bar_line();
    return bl ? bl->display_bar_line_type() : BarLineType::NORMAL;
}

bool Measure::rendered_end_bar_line_visible() const {
    const BarLine *bl = rendered_end_bar_line();
    return bl ? bl->visible() : true;
}

const BarLine *Measure::rendered_start_bar_line() const { return rendered_start_bar_line(0, true); }

const BarLine *Measure::rendered_start_bar_line(staff_idx_t staff_idx, bool first_staff) const {
    Segment *s = rendered_first();
    while (s && !(s->is_start_repeat_bar_line_type() || s->is_begin_bar_line_type())) {
        s = s->rendered_next();
    }
    if (s) {
        for (const EngravingItem *e : s->effective_elements()) {
            if (e && (e->staff_idx() == staff_idx || first_staff)) {
                return to_bar_line(e);
            }
        }
    }
    return nullptr;
}
