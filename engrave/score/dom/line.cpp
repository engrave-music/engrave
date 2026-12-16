module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;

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
double LineSegmentDataBase::mag_s(const Score *score) const noexcept {
    return score ? mag * (score->style().spatium() / score->style().default_spatium()) : mag;
}

staff_idx_t LineSegmentDataBase::effective_staff_idx(const SLine *owner) const {
    if (system_flag && owner && system && !system->vbox()) {
        return owner->effective_staff_idx_on_system(system);
    }
    return staff_idx();
}

PointF LineSegmentDataBase::page_pos(const SLine *owner) const {
    PointF p = effective_pos();
    if (!system) {
        return p;
    }
    if (on_staff) {
        p.rx() += system->page_x();
        staff_idx_t idx = effective_staff_idx(owner);
        if (idx == engrave::base::nidx) {
            idx = staff_idx();
        }
        if (idx != engrave::base::nidx && idx < system->staves().size()) {
            p.ry() += system->staff_ypage(idx);
        }
    } else if (system->page()) {
        p += system->page_pos();
    }
    return p;
}

void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill) {
    const double w = seg.pos2().x();
    const double mag = seg.mag_s(score);
    const EngravingFontPtr f = score->engraving_font();

    seg.symbols.clear();
    seg.symbols.push_back(start);
    const double w1 = f->advance(start, mag);
    const double w2 = f->advance(fill, mag);
    const int n = loia::lrint((w - w1) / w2);
    for (int i = 0; i < n; ++i) {
        seg.symbols.push_back(fill);
    }
    seg.bbox = f->bbox(seg.symbols, mag);
}

void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill, SymId end) {
    const double w = seg.pos2().x();
    const double mag = seg.mag_s(score);
    const EngravingFontPtr f = score->engraving_font();

    seg.symbols.clear();
    seg.symbols.push_back(start);
    const double w1 = f->advance(start, mag);
    const double w2 = f->advance(fill, mag);
    const double w3 = f->advance(end, mag);
    const int n = loia::lrint((w - w1 - w3) / w2);
    for (int i = 0; i < n; ++i) {
        seg.symbols.push_back(fill);
    }
    seg.symbols.push_back(end);
    seg.bbox = f->bbox(seg.symbols, mag);
}

namespace {
template <typename Fn>
decltype(auto) visit_value_line_segments(const SLine *line, rendering::score::LayoutDataStore &store, Fn &&fn) {
    switch (line->type()) {
        case ElementType::LYRICSLINE:
        case ElementType::PARTIAL_LYRICSLINE: return fn(store.mut_data(*static_cast<const LyricsLine *>(line))->segments);
        case ElementType::TRILL: return fn(store.mut_data(*static_cast<const Trill *>(line))->segments);
        case ElementType::VIBRATO: return fn(store.mut_data(*static_cast<const Vibrato *>(line))->segments);
        case ElementType::GLISSANDO: return fn(store.mut_data(*static_cast<const Glissando *>(line))->segments);
        case ElementType::GUITAR_BEND: return fn(store.mut_data(*static_cast<const GuitarBend *>(line))->bend_segments);
        default:
            if (line->is_text_line_base()) {
                return fn(store.mut_data(*static_cast<const TextLineBase *>(line))->segments);
            }
            ASSERT_X("SLine::visit_value_line_segments: unexpected type");
            loia::panic("SLine::visit_value_line_segments: unexpected type");
    }
}

template <typename Fn>
decltype(auto) visit_value_line_segments_const(const SLine *line, Fn &&fn) {
    switch (line->type()) {
        case ElementType::LYRICSLINE:
        case ElementType::PARTIAL_LYRICSLINE: return fn(static_cast<const LyricsLine *>(line)->lyrics_segments());
        case ElementType::TRILL: return fn(static_cast<const Trill *>(line)->trill_segments());
        case ElementType::VIBRATO: return fn(static_cast<const Vibrato *>(line)->vibrato_segments());
        case ElementType::GLISSANDO: return fn(static_cast<const Glissando *>(line)->glissando_segments());
        case ElementType::GUITAR_BEND: return fn(static_cast<const GuitarBend *>(line)->bend_segments());
        default:
            if (line->is_text_line_base()) {
                return fn(static_cast<const TextLineBase *>(line)->text_line_segments());
            }
            ASSERT_X("SLine::visit_value_line_segments_const: unexpected type");
            loia::panic("SLine::visit_value_line_segments_const: unexpected type");
    }
}

template <typename Fn>
decltype(auto) visit_raw_value_line_segments_const(const SLine *line, Fn &&fn) {
    // Teardown may run behind the source read barrier. Inspect only existing payloads.
    const auto *store = line->score()->layout_data_store();
    switch (line->type()) {
        case ElementType::LYRICSLINE:
        case ElementType::PARTIAL_LYRICSLINE: return fn(store->find(static_cast<const LyricsLine &>(*line))->segments);
        case ElementType::TRILL: return fn(store->find(static_cast<const Trill &>(*line))->segments);
        case ElementType::VIBRATO: return fn(store->find(static_cast<const Vibrato &>(*line))->segments);
        case ElementType::GLISSANDO: return fn(store->find(static_cast<const Glissando &>(*line))->segments);
        case ElementType::GUITAR_BEND: return fn(store->find(static_cast<const GuitarBend &>(*line))->bend_segments);
        default:
            if (line->is_text_line_base()) {
                return fn(store->find(static_cast<const TextLineBase &>(*line))->segments);
            }
            ASSERT_X("SLine::visit_raw_value_line_segments_const: unexpected type");
            loia::panic("SLine::visit_raw_value_line_segments_const: unexpected type");
    }
}

template <typename Seg>
void clear_segment_snap_links([[maybe_unused]] const SLine *line, [[maybe_unused]] loia::u32 idx, [[maybe_unused]] Seg &seg) noexcept {
    if constexpr (loia::is_same_v<Seg, TextLineBaseSegmentData>) {
        clear_snap_peer_links(SnapNode{line, idx}, seg.snapped_before, seg.snapped_after);
    }
}

template <typename Seg>
void remap_segment_snap_links([[maybe_unused]] const SLine *line, [[maybe_unused]] loia::u32 old_idx, [[maybe_unused]] loia::u32 new_idx,
                              [[maybe_unused]] Seg &seg) noexcept {
    if constexpr (loia::is_same_v<Seg, TextLineBaseSegmentData>) {
        remap_snap_peer_links(SnapNode{line, old_idx}, SnapNode{line, new_idx}, seg.snapped_before, seg.snapped_after);
    }
}
} // namespace

SLine::SLine(const ElementType &type, EngravingObject *parent, ElementFlags f) : Spanner(type, parent, f) {
    // Direct assignment avoids dispatching into unconstructed derived classes (e.g. Trill::ornament_).
    track_ = 0;
    line_color_ = configuration()->default_color();
    line_width_ = 0.15_sp;
}

SLine::SLine(const SLine &s) : SLine(s.type(), s) {}

SLine::SLine(ElementType type, const SLine &s) : Spanner(type, s) {
    diagonal_ = s.diagonal_;
    line_width_ = s.line_width_;
    line_color_ = s.line_color_;
    line_style_ = s.line_style_;
    dash_line_len_ = s.dash_line_len_;
    dash_gap_len_ = s.dash_gap_len_;
}

loia::usize SLine::value_line_segment_count() const {
    if (!is_layout_data_current()) return 0;
    return visit_value_line_segments_const(this, [](const auto &segs) { return segs.size(); });
}

LineSegmentDataBase *SLine::value_line_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const {
    if (!is_layout_data_current()) return nullptr;
    return visit_value_line_segments(this, store,
                                     [idx](auto &segs) -> LineSegmentDataBase * { return idx < segs.size() ? &segs[idx] : nullptr; });
}

LineSegmentDataBase *SLine::value_line_segment_at(loia::usize idx) {
    if (!is_layout_data_current()) return nullptr;
    return value_line_segment_at(idx, ensure_layout_store());
}

const LineSegmentDataBase *SLine::value_line_segment_at(loia::usize idx) const {
    if (!is_layout_data_current()) return nullptr;
    return visit_value_line_segments_const(
        this, [idx](const auto &segs) -> const LineSegmentDataBase * { return idx < segs.size() ? &segs[idx] : nullptr; });
}

loia::usize SLine::raw_value_line_segment_count() const {
    if (!has_layout_data()) return 0;
    return visit_raw_value_line_segments_const(this, [](const auto &segs) { return segs.size(); });
}

LineSegmentDataBase *SLine::raw_value_line_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return nullptr;
    return visit_value_line_segments(this, store,
                                     [idx](auto &segs) -> LineSegmentDataBase * { return idx < segs.size() ? &segs[idx] : nullptr; });
}

LineSegmentDataBase *SLine::raw_value_line_segment_at(loia::usize idx) {
    if (!has_layout_data()) return nullptr;
    return raw_value_line_segment_at(idx, ensure_layout_store());
}

const LineSegmentDataBase *SLine::raw_value_line_segment_at(loia::usize idx) const {
    if (!has_layout_data()) return nullptr;
    return visit_raw_value_line_segments_const(
        this, [idx](const auto &segs) -> const LineSegmentDataBase * { return idx < segs.size() ? &segs[idx] : nullptr; });
}

LineSegmentDataBase *SLine::front_value_line_segment(rendering::score::LayoutDataStore &store) const {
    return value_line_segment_at(0, store);
}

LineSegmentDataBase *SLine::front_value_line_segment() { return value_line_segment_at(0); }

const LineSegmentDataBase *SLine::front_value_line_segment() const { return value_line_segment_at(0); }

LineSegmentDataBase *SLine::back_value_line_segment(rendering::score::LayoutDataStore &store) const {
    const loia::usize n = value_line_segment_count();
    return n > 0 ? value_line_segment_at(n - 1, store) : nullptr;
}

LineSegmentDataBase *SLine::back_value_line_segment() {
    const loia::usize n = value_line_segment_count();
    return n > 0 ? value_line_segment_at(n - 1) : nullptr;
}

const LineSegmentDataBase *SLine::back_value_line_segment() const {
    const loia::usize n = value_line_segment_count();
    return n > 0 ? value_line_segment_at(n - 1) : nullptr;
}

void SLine::move_value_line_segment_to_system(loia::u32 seg_idx, System *s, rendering::score::LayoutDataStore &store) const {
    const ElementType seg_type = spanner_segment_type(type());
    visit_value_line_segments(this, store, [&](auto &segs) {
        IF_ASSERT_FAILED(seg_idx < segs.size()) { return; }
        auto &seg = segs[seg_idx];
        if (s) {
            seg.authored_ordinal = seg_idx;
            if constexpr (loia::is_same_v<loia::remove_cvref_t<decltype(seg)>, GuitarBendSegmentData>) {
                apply_guitar_bend_segment_overrides(*static_cast<const GuitarBend *>(this), {AuthoredChildRole::SPANNER_SEGMENT, seg_idx},
                                                    seg);
            } else {
                apply_line_segment_overrides(*this, {AuthoredChildRole::SPANNER_SEGMENT, seg_idx}, seg);
            }
        } else {
            clear_segment_snap_links(this, seg_idx, seg);
        }
        if (seg.system == s) {
            return;
        }
        if (seg.system) {
            seg.system->remove_segment_ref(this, seg_idx, seg_type);
        }
        seg.system = s;
        if (s) {
            s->add_segment_ref(this, seg_idx, seg_type);
        }
    });
}

void SLine::move_value_line_segment_to_system(loia::u32 seg_idx, System *s) {
    move_value_line_segment_to_system(seg_idx, s, ensure_layout_store());
}

loia::u32 SLine::get_next_value_line_segment(System *system, rendering::score::LayoutDataStore &store) const {
    loia::u32 found = loia::max_value<loia::u32>();
    visit_value_line_segments(this, store, [&](auto &segs) {
        loia::u32 detached = loia::max_value<loia::u32>();
        for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
            if (segs[i].system == system) {
                found = i;
                break;
            }
            if (detached == loia::max_value<loia::u32>() && !segs[i].system) {
                detached = i;
            }
        }
        if (found == loia::max_value<loia::u32>()) {
            found = detached;
        }
        if (found == loia::max_value<loia::u32>()) {
            found = static_cast<loia::u32>(segs.size());
            segs.emplace_back();
        }
    });
    move_value_line_segment_to_system(found, system, store);
    return found;
}

loia::u32 SLine::get_next_value_line_segment(System *system) { return get_next_value_line_segment(system, ensure_layout_store()); }

void SLine::fixup_value_line_segments(loia::u32 target_number, rendering::score::LayoutDataStore &store) const {
    const ElementType seg_type = spanner_segment_type(type());
    visit_value_line_segments(this, store, [&](auto &segs) {
        while (segs.size() > target_number) {
            const loia::u32 idx = static_cast<loia::u32>(segs.size() - 1);
            clear_segment_snap_links(this, idx, segs.back());
            if (segs.back().system) {
                segs.back().system->remove_segment_ref(this, idx, seg_type);
                segs.back().system = nullptr;
            }
            segs.pop_back();
        }
        while (segs.size() < target_number) {
            segs.emplace_back();
        }
        for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
            segs[i].authored_ordinal = i;
            if constexpr (loia::is_same_v<loia::remove_cvref_t<decltype(segs[i])>, GuitarBendSegmentData>) {
                apply_guitar_bend_segment_overrides(*static_cast<const GuitarBend *>(this), {AuthoredChildRole::SPANNER_SEGMENT, i},
                                                    segs[i]);
            } else {
                apply_line_segment_overrides(*this, {AuthoredChildRole::SPANNER_SEGMENT, i}, segs[i]);
            }
        }
    });
}

void SLine::fixup_value_line_segments(loia::u32 target_number) { fixup_value_line_segments(target_number, ensure_layout_store()); }

void SLine::erase_value_line_segments(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return;
    const ElementType seg_type = spanner_segment_type(type());
    visit_value_line_segments(this, store, [&](auto &segs) {
        for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
            clear_segment_snap_links(this, i, segs[i]);
            if (segs[i].system) {
                segs[i].system->remove_segment_ref(this, i, seg_type);
                segs[i].system = nullptr;
            }
        }
        segs.clear();
    });
}

void SLine::erase_value_line_segments() {
    if (!has_layout_data()) return;
    erase_value_line_segments(ensure_layout_store());
}

void SLine::erase_detached_value_line_segments(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return;
    const ElementType seg_type = spanner_segment_type(type());
    visit_value_line_segments(this, store, [&](auto &segs) {
        loia::u32 write = 0;
        for (loia::u32 read = 0; read < static_cast<loia::u32>(segs.size()); ++read) {
            if (!segs[read].system) {
                clear_segment_snap_links(this, read, segs[read]);
                continue;
            }
            if (write != read) {
                segs[write] = loia::move(segs[read]);
                segs[write].authored_ordinal = write;
                remap_segment_snap_links(this, read, write, segs[write]);
                segs[write].system->remap_segment_ref(this, read, write, seg_type);
            }
            ++write;
        }
        segs.resize(write);
    });
}

void SLine::erase_detached_value_line_segments() {
    if (!has_layout_data()) return;
    erase_detached_value_line_segments(ensure_layout_store());
}

void SLine::sort_value_line_segments_by_system(rendering::score::LayoutDataStore &store) const {
    if (!store.find(*this)) return;
    const ElementType seg_type = spanner_segment_type(type());
    visit_value_line_segments(this, store, [&](auto &segs) {
        for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
            clear_segment_snap_links(this, i, segs[i]);
            if (segs[i].system) {
                segs[i].system->remove_spanner_refs(this, seg_type);
            }
        }
        loia::stable_sort(segs.begin(), segs.end(), [](const auto &lhs, const auto &rhs) noexcept {
            const Fraction l = lhs.system ? lhs.system->first_measure()->tick() : Fraction::max();
            const Fraction r = rhs.system ? rhs.system->first_measure()->tick() : Fraction::max();
            return l < r;
        });
        for (loia::u32 i = 0; i < static_cast<loia::u32>(segs.size()); ++i) {
            segs[i].authored_ordinal = i;
            if (segs[i].system) {
                segs[i].system->add_segment_ref(this, i, seg_type);
            }
        }
    });
}

void SLine::sort_value_line_segments_by_system() {
    before_write();
    if (!has_layout_data()) return;
    sort_value_line_segments_by_system(ensure_layout_store());
}

PointF SLine::line_pos(Grip grip, System **system) const {
    switch (type()) {
        case ElementType::HAIRPIN: return static_cast<const Hairpin *>(this)->line_pos_impl(grip, system);
        case ElementType::GRADUAL_TEMPO_CHANGE: return static_cast<const GradualTempoChange *>(this)->line_pos_impl(grip, system);
        case ElementType::VOLTA: return static_cast<const Volta *>(this)->line_pos_impl(grip, system);
        case ElementType::VIBRATO: return static_cast<const Vibrato *>(this)->line_pos_impl(grip, system);
        case ElementType::PEDAL: return static_cast<const Pedal *>(this)->line_pos_impl(grip, system);
        case ElementType::OTTAVA: return static_cast<const Ottava *>(this)->line_pos_impl(grip, system);
        case ElementType::TRILL: return static_cast<const Trill *>(this)->line_pos_impl(grip, system);
        default: return line_pos_impl(grip, system);
    }
}

PointF SLine::line_pos_impl(Grip grip, System **system) const {
    bool start = grip == Grip::START;
    bool mm_rest = style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);

    switch (anchor()) {
        case Spanner::Anchor::NOTE: {
            EngravingItem *item = start ? start_element() : end_element();
            Note *note = item && item->is_note() ? to_note(item) : nullptr;
            if (!note) {
                return PointF();
            }
            *system = note->chord()->segment()->measure()->system();
            if (!(*system)) {
                return PointF();
            }
            return note->page_pos() - (*system)->page_pos();
        }
        case Spanner::Anchor::CHORDREST:
        case Spanner::Anchor::SEGMENT: {
            const Segment *segment = start ? start_segment() : end_segment();
            if (!segment) {
                return PointF();
            }
            if (anchor() == Spanner::Anchor::CHORDREST && !segment->is_chord_rest_type()) {
                return PointF();
            }
            if (!start) {
                Fraction cur_tick = segment->tick();
                while (true) {
                    const Segment *prev_seg = rendered_prev1(*segment, mm_rest);
                    if (prev_seg && prev_seg->tick() == cur_tick) {
                        segment = prev_seg;
                    } else {
                        break;
                    }
                }
            }
            *system = segment->measure()->system();
            double x = segment->x() + segment->measure()->x() - (start ? 0.0 : spatium());
            return PointF(x, 0.0);
        }
        case Spanner::Anchor::MEASURE: {
            const Measure *measure = score()->tick2measure_mm(start ? tick() : tick2());
            if (!measure) {
                return PointF();
            }
            *system = measure->system();
            double x = measure->x();
            return PointF(x, 0.0);
        }
        default: return PointF();
    }
}

//    used to create an element suitable for palette

void SLine::set_len(double l) {
    before_write();
    if (value_line_segment_count() == 0) {
        fixup_value_line_segments(1);
    }
    if (LineSegmentDataBase *s = front_value_line_segment()) {
        s->pos = PointF();
        s->p2 = PointF(l, 0);
    }
}

PropertyValue SLine::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::DIAGONAL: return diagonal_;
        case Pid::COLOR: return PropertyValue::from_value(line_color_);
        case Pid::LINE_WIDTH: return line_width_;
        case Pid::LINE_STYLE: return line_style_;
        case Pid::DASH_LINE_LEN: return dash_line_len();
        case Pid::DASH_GAP_LEN: return dash_gap_len();
        default: return Spanner::get_property_impl(id);
    }
}

bool SLine::set_property_impl(Pid id, const PropertyValue &v) {
    before_write();
    switch (id) {
        case Pid::DIAGONAL: diagonal_ = v.to_bool(); break;
        case Pid::COLOR: set_line_color(v.value<Color>()); break;
        case Pid::LINE_WIDTH:
            // LINE_WIDTH is a SPATIUM property; no PropertyValue carries the ABSOLUTE type.
            if (v.type() == PType::SPATIUM) {
                line_width_ = v.value<Spatium>();
            }
            break;
        case Pid::LINE_STYLE: line_style_ = v.value<LineType>(); break;
        case Pid::DASH_LINE_LEN: set_dash_line_len(v.to_double()); break;
        case Pid::DASH_GAP_LEN: set_dash_gap_len(v.to_double()); break;
        default: return Spanner::set_property_impl(id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue SLine::property_default_impl(Pid pid) const {
    switch (pid) {
        case Pid::DIAGONAL: return false;
        case Pid::COLOR: return PropertyValue::from_value(configuration()->default_color());
        case Pid::LINE_WIDTH:
            if (property_flags(pid) != PropertyFlags::NOSTYLE) {
                return Spanner::property_default_impl(pid);
            }
            return 0.15_sp;
        case Pid::LINE_STYLE:
            if (property_flags(pid) != PropertyFlags::NOSTYLE) {
                return Spanner::property_default_impl(pid);
            }
            return LineType::SOLID;
        case Pid::DASH_LINE_LEN:
        case Pid::DASH_GAP_LEN:
            if (property_flags(pid) != PropertyFlags::NOSTYLE) {
                return Spanner::property_default_impl(pid);
            }
            return 5.0;
        default: return Spanner::property_default_impl(pid);
    }
}

void SLine::move_start(Fraction tick_diff) {
    Fraction new_tick = tick() + tick_diff;
    if (new_tick >= Fraction(0, 1)) {
        change_property(Pid::SPANNER_TICK, new_tick);
    }
    Fraction new_duration = ticks() - tick_diff;
    if (new_duration > Fraction(0, 1)) {
        change_property(Pid::SPANNER_TICKS, new_duration);
    }
}

void SLine::move_end(Fraction tick_diff) {
    Fraction new_duration = ticks() + tick_diff;
    if (new_duration > Fraction(0, 1)) {
        change_property(Pid::SPANNER_TICKS, new_duration);
    } else {
        Fraction new_tick = tick() + tick_diff;
        if (new_tick >= Fraction(0, 1)) {
            change_property(Pid::SPANNER_TICK, tick() + tick_diff);
        }
    }
}

Note *SLine::guess_final_note(Note *start_note) {
    Chord *chord = start_note->chord();
    if (chord->is_grace_before()) {
        Chord *parent_chord = to_chord(chord->parent());
        const auto graces_before = parent_chord->grace_notes_before();
        auto position_of_this = loia::find(graces_before.begin(), graces_before.end(), chord);
        if (position_of_this != graces_before.end()) {
            auto next_position = ++position_of_this;
            if (next_position != graces_before.end()) {
                return (*next_position)->up_note();
            }
        }
        return parent_chord->up_note();
    } else if (chord->is_grace_after()) {
        Chord *parent_chord = to_chord(chord->parent());
        const auto graces_after = parent_chord->grace_notes_after();
        auto position_of_this = loia::find(graces_after.begin(), graces_after.end(), chord);
        if (position_of_this != graces_after.end()) {
            auto next_position = ++position_of_this;
            if (next_position != graces_after.end()) {
                return (*next_position)->up_note();
            }
        }
        chord = to_chord(chord->parent());
    } else {
        const auto graces = chord->grace_notes_after();
        if (!graces.empty()) {
            return graces.front()->up_note();
        }
    }

    if (!chord->ownership_parent()->is_segment()) {
        return 0;
    }

    const Segment *segm = chord->score()->tick2right_segment(chord->end_tick());
    while (segm && !segm->is_chord_rest_type()) {
        segm = segm->next1();
    }

    if (!segm) {
        return nullptr;
    }

    track_idx_t chord_track = chord->track();
    Part *part = chord->part();

    Chord *target = nullptr;
    if (segm->element(chord_track) && segm->element(chord_track)->is_chord()) {
        target = to_chord(segm->element(chord_track));
    } else {
        for (EngravingItem *curr_chord : segm->elist()) {
            if (curr_chord && curr_chord->is_chord() && to_chord(curr_chord)->part() == part) {
                target = to_chord(curr_chord);
                break;
            }
        }
    }

    if (target && target->notes().size() > 0) {
        const auto graces = target->grace_notes_before();
        if (graces.size() > 0) {
            return graces.front()->up_note();
        }
        // normal case: try to return the note in the next chord that is in the
        // same position as the start note relative to the end chord
        loia::usize start_note_idx = engrave::base::index_of(chord->notes(), start_note);
        loia::usize end_note_idx = loia::min(start_note_idx, target->notes().size() - 1);
        return target->notes()[end_note_idx];
    }

    LOGD("no second note for note anchored line found");
    return nullptr;
}
} // namespace engrave::score
