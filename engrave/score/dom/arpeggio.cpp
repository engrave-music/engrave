module engrave.score.dom:impl_arpeggio;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :slurs;
import :staff;
import :parts;
import :score;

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

Arpeggio::Arpeggio(DummyParentOr<Chord> parent, ElementType type) : EngravingItem(type, parent, ElementFlag::NOTHING) {
    arpeggio_type_ = ArpeggioType::NORMAL;
    span_ = 1;
    user_len1_ = 0.0;
    user_len2_ = 0.0;
    play_arpeggio_ = true;
    stretch_ = 1.0;

    EngravingObject *p = parent;
    if (type == ElementType::ARPEGGIO && p->is_chord()) {
        to_chord(p)->set_span_arpeggio(this);
    }
}

Arpeggio::Arpeggio(const Arpeggio &a) : Arpeggio(ElementType::ARPEGGIO, a) {}

Arpeggio::Arpeggio(ElementType type, const Arpeggio &a)
    : EngravingItem(type, a), arpeggio_type_(a.arpeggio_type_), user_len1_(a.user_len1_), user_len2_(a.user_len2_), span_(a.span_),
      play_arpeggio_(a.play_arpeggio_), stretch_(a.stretch_) {}

namespace {
// Both ends are exclusive. The segment stores non-empty tracks compactly,
// so its element count cannot bound a cross-staff span.
struct ArpeggioBounds {
    track_idx_t end;
    track_idx_t limit;
};

loia::Optional<ArpeggioBounds> arpeggio_bounds(const Arpeggio &arp, int requested_span) {
    const auto *chord = arp.chord();
    if (!chord || !chord->segment() || !chord->part()) return loia::nullopt;
    const auto range = chord->part()->track_range();
    const auto limit = loia::min(range.end_track, chord->segment()->ntracks());
    const auto start = arp.track();
    if (start < range.start_track || start >= limit) return loia::nullopt;
    // A span counts tracks, including the start. Bound the count before doing
    // unsigned arithmetic, even for malformed scores or after staff removal.
    const auto count = loia::min(static_cast<track_idx_t>(loia::max(1, requested_span)), limit - start);
    return ArpeggioBounds{start + count, limit};
}
} // namespace

int Arpeggio::span() const {
    if (!LayoutReadBarrier::active() && is_layout_data_current()) {
        if (const auto *ld = ldata(); ld->span.has_value()) {
            return *ld->span;
        }
    }
    return span_;
}

Arpeggio::~Arpeggio() {
    // Remove reference to this arpeggio in any chords it may have spanned
    Chord *chord_value = chord();
    if (!chord_value || !chord_value->segment()) {
        return;
    }
    const auto limit = chord_value->segment()->ntracks();
    const ArpeggioId self_id = EngravingObject::dom_handle(this);
    for (track_idx_t track_value = track(); track_value < limit && track_value - track() < static_cast<track_idx_t>(span_); ++track_value) {
        EngravingItem *e = chord_value->segment()->element(track_value);
        if (e && e->is_chord() && to_chord(e)->span_arpeggio_id() == self_id) {
            to_chord(e)->set_span_arpeggio(nullptr);
        }
    }
}

void Arpeggio::find_and_attach_to_chords() {
    const track_idx_t strack = track();
    const Chord *chord_value = chord();
    const auto bounds = arpeggio_bounds(*this, span_);
    if (!bounds) return;
    track_idx_t last_track = strack;
    for (track_idx_t track = strack; track < bounds->end; ++track) {
        EngravingItem *e = chord_value->segment()->element(track);
        if (e && e->is_chord()) {
            to_chord(e)->change_span_arpeggio(this);
            last_track = track;
        }
    }

    const int new_span = static_cast<int>(last_track - strack + 1);
    if (new_span != span_) {
        change_property(Pid::ARPEGGIO_SPAN, new_span);
    }
    if (!LayoutReadBarrier::active() && has_layout_data()) {
        mutldata()->span.reset();
    }
}

void Arpeggio::find_and_attach_to_rendered_chords() { find_and_attach_to_rendered_chords(ensure_layout_store()); }

void Arpeggio::find_and_attach_to_rendered_chords(rendering::score::LayoutDataStore &store) const {
    const track_idx_t strack = track();
    const Chord *chord_value = chord();
    const auto bounds = arpeggio_bounds(*this, span_);
    if (!bounds) return;
    const auto *existing = store.find(*this);
    const int prev_span = existing ? existing->span.value_or(0) : 0;
    track_idx_t last_track = strack;
    for (track_idx_t track = strack; track < bounds->end; ++track) {
        const EngravingItem *e = chord_value->segment()->effective_element(track);
        if (e && e->is_chord()) {
            to_chord(e)->set_layout_span_arpeggio(this, store);
            last_track = track;
        }
    }

    const int new_span = static_cast<int>(last_track - strack + 1);
    if (prev_span > new_span) {
        const track_idx_t prev_end = strack + loia::min(static_cast<track_idx_t>(prev_span), bounds->limit - strack);
        for (track_idx_t track = last_track + 1; track < prev_end; ++track) {
            const EngravingItem *e = chord_value->segment()->effective_element(track);
            if (e && e->is_chord()) {
                to_chord(e)->clear_layout_span_arpeggio(this, store);
            }
        }
    }
    store.mut_data(*this)->span = new_span;
}

void Arpeggio::detach_from_chords(track_idx_t strack, track_idx_t etrack) {
    before_write();
    Chord *chord_value = chord();
    if (!chord_value || !chord_value->segment()) return;
    const auto limit = chord_value->segment()->ntracks();
    const ArpeggioId self_id = EngravingObject::dom_handle(this);
    for (track_idx_t track = strack; track < limit && track <= etrack; ++track) {
        EngravingItem *e = chord_value->segment()->element(track);
        if (e && e->is_chord() && to_chord(e)->span_arpeggio_id() == self_id) {
            to_chord(e)->change_span_arpeggio(nullptr);
        }
    }
}

void Arpeggio::rebase_start_anchor(AnchorRebaseDirection direction) {
    const auto bounds = arpeggio_bounds(*this, span_);
    if (!bounds) return;
    if (direction == AnchorRebaseDirection::UP) {
        // Move arpeggio to chord above
        Staff *s = staff();
        Part *part = s->part();
        track_idx_t top_track = part->track_range().start_track;
        if (track() > top_track) {
            // Loop through voices til we find a chord
            for (int cur_track = static_cast<int>(track()) - 1; cur_track >= static_cast<int>(top_track); cur_track--) {
                EngravingItem *e = chord()->segment()->element(cur_track);
                if (e && e->is_chord()) {
                    track_idx_t new_span = bounds->end - cur_track;
                    if (new_span != 0) {
                        change_property(Pid::ARPEGGIO_SPAN, new_span);
                        score()->change_parent(this, e, e->staff_idx());
                        break;
                    }
                }
            }
        }
    } else if (direction == AnchorRebaseDirection::DOWN) {
        // Move arpeggio to chord below
        for (track_idx_t cur_track = track() + 1; cur_track < bounds->end; cur_track++) {
            EngravingItem *e = chord()->segment()->element(cur_track);
            if (e && e->is_chord()) {
                track_idx_t new_span = bounds->end - cur_track;
                if (new_span != 0) {
                    chord()->change_span_arpeggio(nullptr);
                    change_property(Pid::ARPEGGIO_SPAN, new_span);
                    score()->change_parent(this, e, e->staff_idx());
                    break;
                }
            }
        }
    }
}

void Arpeggio::rebase_end_anchor(AnchorRebaseDirection direction) {
    const auto bounds = arpeggio_bounds(*this, span_);
    if (!bounds) return;
    if (direction == AnchorRebaseDirection::UP) {
        // Move end to chord above
        for (auto cur_track = bounds->end - 1; cur_track > track();) {
            --cur_track;
            EngravingItem *e = chord()->segment()->element(cur_track);
            if (e && e->is_chord()) {
                track_idx_t new_span = cur_track - track() + 1;
                if (new_span != 0) {
                    EngravingItem *old_end_chord = chord()->segment()->element(bounds->end - 1);
                    if (old_end_chord && old_end_chord->is_chord()) {
                        to_chord(old_end_chord)->change_span_arpeggio(nullptr);
                    }
                    change_property(Pid::ARPEGGIO_SPAN, new_span);
                }
                break;
            }
        }
    } else if (direction == AnchorRebaseDirection::DOWN) {
        // Move end to chord below
        if (bounds->end < bounds->limit) {
            // Loop through voices til we find a chord
            for (track_idx_t cur_track = bounds->end; cur_track < bounds->limit; cur_track++) {
                EngravingItem *e = chord()->segment()->element(cur_track);
                if (e && e->is_chord()) {
                    track_idx_t new_span = cur_track - track() + 1;
                    to_chord(e)->change_span_arpeggio(this);
                    change_property(Pid::ARPEGGIO_SPAN, new_span);
                    break;
                }
            }
        }
    }
}

//---------------------------------------------------------
//   spatiumChanged
//---------------------------------------------------------

void Arpeggio::spatium_changed_impl(double old_value, double new_value) {
    before_write();
    user_len1_ *= (new_value / old_value);
    user_len2_ *= (new_value / old_value);
}

//---------------------------------------------------------
//   reset
//---------------------------------------------------------

void Arpeggio::reset_impl() {
    before_write();
    change_property(Pid::ARP_USER_LEN1, 0.0);
    change_property(Pid::ARP_USER_LEN2, 0.0);
    EngravingItem::reset_impl();
}

bool Arpeggio::cross_staff() const { return (track() + span() - 1) / ::engrave::score::voices != v_staff_idx(); }

staff_idx_t Arpeggio::v_staff_idx_impl() const { return chord() ? chord()->v_staff_idx() : EngravingItem::v_staff_idx_impl(); }

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

engrave::score::PropertyValue Arpeggio::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::ARPEGGIO_TYPE: return int(arpeggio_type_);
        case Pid::TIME_STRETCH: return stretch();
        case Pid::ARP_USER_LEN1: return user_len1();
        case Pid::ARP_USER_LEN2: return user_len2();
        case Pid::PLAY: return play_arpeggio_;
        case Pid::ARPEGGIO_SPAN: return span_;
        default: break;
    }
    return EngravingItem::get_property_impl(property_id);
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Arpeggio::set_property_impl(Pid property_id, const engrave::score::PropertyValue &val) {
    before_write();
    switch (property_id) {
        case Pid::ARPEGGIO_TYPE: set_arpeggio_type(ArpeggioType(val.to_int())); break;
        case Pid::TIME_STRETCH: set_stretch(val.to_double()); break;
        case Pid::ARP_USER_LEN1: set_user_len1(val.to_double()); break;
        case Pid::ARP_USER_LEN2: set_user_len2(val.to_double()); break;
        case Pid::PLAY: set_play_arpeggio(val.to_bool()); break;
        case Pid::ARPEGGIO_SPAN: set_span(val.to_int()); break;
        default:
            if (!EngravingItem::set_property_impl(property_id, val)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

engrave::score::PropertyValue Arpeggio::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::ARP_USER_LEN1: return 0.0;
        case Pid::ARP_USER_LEN2: return 0.0;
        case Pid::TIME_STRETCH: return 1.0;
        case Pid::PLAY: return true;
        case Pid::ARPEGGIO_SPAN: return 1;
        default: break;
    }
    return EngravingItem::property_default_impl(property_id);
}
