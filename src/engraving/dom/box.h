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
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "measurebase.h"
#include "property.h"

namespace mu::engraving {
struct FretDiagram;
//   virtual base class for frames "boxes"

struct Box : MeasureBase {

public:
    Box(const ElementType &type, Score *parent);
    Box(const Box &);

    void add_impl(EngravingItem *e);
    double absolute_from_spatium_impl(const Spatium &val) const;

    RectF content_rect() const;

    inline Spatium box_width() const { return box_width_; }

    inline void set_box_width(Spatium val) { box_width_ = val; }

    inline Spatium box_height() const { return box_height_; }

    inline void set_box_height(Spatium val) { box_height_ = val; }

    inline double left_margin() const { return left_margin_; }

    inline double right_margin() const { return right_margin_; }

    inline double top_margin() const { return top_margin_; }

    inline double bottom_margin() const { return bottom_margin_; }

    inline void set_left_margin(double val) { left_margin_ = val; }

    inline void set_right_margin(double val) { right_margin_ = val; }

    inline void set_top_margin(double val) { top_margin_ = val; }

    inline void set_bottom_margin(double val) { bottom_margin_ = val; }

    inline Spatium top_gap() const { return top_gap_; }

    inline void set_top_gap(Spatium val) { top_gap_ = val; }

    inline Spatium bottom_gap() const { return bottom_gap_; }

    inline void set_bottom_gap(Spatium val) { bottom_gap_ = val; }

    inline bool is_auto_size_enabled() const { return is_auto_size_enabled_; }

    inline void set_auto_size_enabled(const bool val) { is_auto_size_enabled_ = val; }

    void copy_values(Box *origin);
    bool is_title_frame() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    // TODO: add a grip for moving the entire box
    // overridden in descendants

    void manage_exclusion_from_parts_impl(bool exclude);

protected:
    Box(ElementType type, const Box &);

private:
    Spatium box_width_;  // only valid for HBox
    Spatium box_height_; // only valid for VBox
    Spatium top_gap_;    // distance from previous system (left border for hbox)
                         // initialized with Sid::systemFrameDistance
    Spatium bottom_gap_; // distance to next system (right border for hbox)
                         // initialized with Sid::frameSystemDistance
    double left_margin_ = 0.0;
    double right_margin_ = 0.0; // inner margins in metric mm
    double top_margin_ = 0.0;
    double bottom_margin_ = 0.0;
    bool is_auto_size_enabled_ = true;
};

inline Box *to_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_box());
    return static_cast<Box *>(e);
}

inline const Box *to_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_box());
    return static_cast<const Box *>(e);
}

//   horizontal frame

struct HBox final : Box {
private:
    DECLARE_CLASSOF(ElementType::HBOX)

public:
    HBox(Score *parent);

    void compute_min_width_impl();

    inline bool create_system_header() const { return create_system_header_; }

    inline void set_create_system_header(bool val) { create_system_header_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:
    bool create_system_header_ = true;
};

inline HBox *to_h_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_h_box());
    return static_cast<HBox *>(e);
}

inline const HBox *to_h_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_h_box());
    return static_cast<const HBox *>(e);
}

//   vertical frame

struct VBox : Box {
private:
    DECLARE_CLASSOF(ElementType::VBOX)

public:
    VBox(Score *parent);
    VBox(const VBox &);

    void add_impl(EngravingItem *e);

    double min_height() const;
    double max_height() const;

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

    inline Spatium padding_to_notation_above() const { return padding_to_notation_above_; }

    inline Spatium padding_to_notation_below() const { return padding_to_notation_below_; }

protected:
    VBox(const ElementType &type, Score *parent);
    VBox(ElementType type, const VBox &);

private:
    Spatium padding_to_notation_above_;
    Spatium padding_to_notation_below_;
};

inline VBox *to_v_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_v_box());
    return static_cast<VBox *>(e);
}

inline const VBox *to_v_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_v_box());
    return static_cast<const VBox *>(e);
}

//   frame containing fret diagrams

struct FBox : VBox {
private:
    DECLARE_CLASSOF(ElementType::FBOX)

public:
    FBox(Score *parent);
    FBox(const FBox &);

    void init();

    void add_impl(EngravingItem *);
    void add_at_idx(FretDiagram *fret_diagram, loia::usize idx);

    inline double text_scale() const { return text_scale_; }

    inline double diagram_scale() const { return diagram_scale_; }

    inline Spatium column_gap() const { return column_gap_; }

    inline Spatium row_gap() const { return row_gap_; }

    inline int chords_per_row() const { return chords_per_row_; }

    inline AlignH content_horizontal_alignment() const { return content_alignment_h_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &val);
    PropertyValue property_default_impl(Pid property_id) const;

    void reorder_elements(const loia::Vec<loia::String> &new_order);
    loia::Vec<loia::String> diagrams_order() const;

    inline bool needs_rebuild() const { return needs_rebuild_; }

    inline void set_needs_rebuild(bool v) { needs_rebuild_ = v; }

private:

    void update_invisible_diagrams(const loia::Vec<loia::String> &current_diagrams);
    loia::usize compute_insertion_idx(const loia::String &name_of_diagram_before_this);

    double text_scale_ = 0.0;
    double diagram_scale_ = 0.0;
    Spatium column_gap_;
    Spatium row_gap_;
    int chords_per_row_ = 0;

    bool needs_rebuild_ = false;

    AlignH content_alignment_h_ = AlignH::HCENTER;

    loia::Vec<loia::String> diagrams_order_in_score_;
};

inline FBox *to_f_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_box());
    return static_cast<FBox *>(e);
}

inline const FBox *to_f_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_box());
    return static_cast<const FBox *>(e);
}

//   Text frame.

struct Text;

struct TBox : VBox {
private:
    DECLARE_CLASSOF(ElementType::TBOX)

public:
    TBox(Score *parent);
    TBox(const TBox &);
    ~TBox();

    inline void clear_dom_links_for_rollback() noexcept {
        text_ = {};
        MeasureBase::clear_dom_links_for_rollback();
    }

    Text *text() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void add_impl(EngravingItem *e);
    void remove_impl(EngravingItem *el);

    PropertyValue property_default_impl(Pid) const;

private:
    TextId text_{};
};

inline TBox *to_t_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_t_box());
    return static_cast<TBox *>(e);
}

inline const TBox *to_t_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_t_box());
    return static_cast<const TBox *>(e);
}
} // namespace mu::engraving
