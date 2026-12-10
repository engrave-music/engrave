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

#pragma once

#include <loia/fn.h>
#include <loia/optional.h>

#include "engravingitem.h"
#include "measure.h"
#include "segment.h"

namespace mu::engraving {
struct Factory;
struct PlayCountText;

inline constexpr int min_barline_fromto_dist = 2;
inline constexpr int min_barline_span_fromto = -2;

// bar line span for 1-line staves is special: goes from 2sp above the line to 2sp below the line;
inline constexpr int barline_span_1_linestaff_from = -4;
inline constexpr int barline_span_1_linestaff_to = 4;

// data for some preset bar line span types
inline constexpr int barline_span_tic_k1_from = -1;
inline constexpr int barline_span_tic_k1_to = -7;
inline constexpr int barline_span_tic_k2_from = -2;
inline constexpr int barline_span_tic_k2_to = -6;
inline constexpr int barline_span_shor_t1_from = 2;
inline constexpr int barline_span_shor_t1_to = -2;
inline constexpr int barline_span_shor_t2_from = 1;
inline constexpr int barline_span_shor_t2_to = -1;

//
//   @P barLineType  enum  (BarLineType.NORMAL, .DOUBLE, .START_REPEAT, .END_REPEAT, .BROKEN, .END, .END_START_REPEAT, .DOTTED)

struct BarLine final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::BAR_LINE)

public:
    ~BarLine();

    inline void clear_dom_links_for_rollback() noexcept {
        el_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    BarLine &operator=(const BarLine &) = delete;

    void set_ownership_parent(DummyParentOr<Segment> parent);

    PointF canvas_pos_impl() const; ///< position in canvas coordinates
    PointF page_pos_impl() const;   ///< position in page coordinates

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t t);
    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    inline Measure *measure() const { return ownership_parent() ? to_measure(ownership_parent()->ownership_parent()) : nullptr; }

    inline void set_span_staff(const bool val) { span_staff_ = val; }

    inline void set_span_from(int val) { span_from_ = val; }

    inline void set_span_to(int val) { span_to_ = val; }

    void set_show_tips(bool val);

    inline bool span_staff() const { return span_staff_; }

    inline int span_from() const { return span_from_; }

    inline int span_to() const { return span_to_; }

    bool show_tips() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    inline void set_bar_line_type(BarLineType i) { bar_line_type_ = i; }

    inline BarLineType bar_line_type() const { return bar_line_type_; }

    inline BarLineType display_bar_line_type() const { return ldata()->bar_line_type.value_or(bar_line_type_); }

    bool is_top() const;
    bool is_bottom() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    EngravingObject *property_delegate_impl(Pid) const;

    inline void set_play_count(int play_count) { play_count_ = play_count; }

    inline int play_count() const { return play_count_; }

    PlayCountText *play_count_text() const;

    void style_changed_impl();

    void calc_y();

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Optional<BarLineType> bar_line_type;
        double y1 = 0.0;
        double y2 = 0.0;
    };

    DECLARE_LAYOUTDATA_METHODS(BarLine)

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    BarLine(DummyParentOr<Segment> parent);
    BarLine(const BarLine &);

    bool span_staff_ = false; // span barline to next staff if true
    int span_from_ = 0;       // line number on start and end staves
    int span_to_ = 0;
    BarLineType bar_line_type_ = BarLineType::NORMAL;

    loia::Vec<ItemId> el_; ///< fermata or other articulations

    int play_count_ = -1; // For use during copy & paste
};

inline BarLine *to_bar_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bar_line());
    return static_cast<BarLine *>(e);
}

inline const BarLine *to_bar_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bar_line());
    return static_cast<const BarLine *>(e);
}
} // namespace mu::engraving
