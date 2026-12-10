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

/**
 \file
 Definition of classes SysStaff and System
*/

#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "bracketitem.h"
#include "draw/types/painterpath.h"
#include "engravingitem.h"
#include "instrumentname.h"
#include "ownedptr.h"
#include "systemdivider.h"
#include "text.h"

namespace mu::engraving {
struct Box;
struct EngravingFont;
struct InstrumentName;
struct Measure;
struct MeasureBase;
struct Page;
struct Spanner;

///  One staff in a System.

struct SysStaff {
    inline SysStaff() {}

    ~SysStaff();

    inline const loia::FlatMap<InstrumentNameRole, InstrumentName *> &instrument_names() const { return instrument_names_; }

    InstrumentName *name(InstrumentNameRole role) const;
    void add_instrument_name(InstrumentName *n);
    void remove_instrument_name(InstrumentNameRole role);

    inline const RectF &bbox() const { return bbox_; }

    inline RectF &bbox() { return bbox_; }

    inline void setbbox(const RectF &r) { bbox_ = r; }

    inline void setbbox(double x, double y, double w, double h) { bbox_.set_rect(x, y, w, h); }

    inline double y() const { return bbox_.y() + y_off_; }

    inline void set_y_off(double offset) { y_off_ = offset; }

    inline double y_offset() const { return y_off_; }

    double y_bottom() const;

    void save_layout();
    void restore_layout();

    inline double continuous_dist() const { return continuous_dist_; }

    inline void set_continuous_dist(double val) { continuous_dist_ = val; }

    inline bool show() const { return show_; }

    inline void set_show(bool v) { show_ = v; }

    inline const Skyline &skyline() const { return skyline_; }

    inline Skyline &skyline() { return skyline_; }

private:
    loia::FlatMap<InstrumentNameRole, InstrumentName *> instrument_names_;

    RectF bbox_; // Bbox of StaffLines.
    Skyline skyline_;
    double y_off_ = 0.0;            // offset of top staff line within bbox
    double y_pos_ = 0.0;            // y position of bbox after System::layout2
    double height_ = 0.0;           // height of bbox after System::layout2
    double continuous_dist_ = -1.0; // distance for continuous mode
    bool show_ = true;              // derived from Staff or false if empty
                                    // staff is hidden
};

///    One row of measures for all instruments;
///    a complete piece of the timeline.

struct System final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SYSTEM)

public:
    ~System();

    inline void clear_dom_links_for_rollback() noexcept {
        page_ = nullptr;
        segment_refs_.clear();
        ml_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void change_impl(EngravingItem *o, EngravingItem *n);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void append_measure(MeasureBase *);
    void remove_measure(MeasureBase *);
    void remove_last_measure();

    //! The page this system is currently laid out on; null if not placed.
    inline Page *page() const { return page_; }

    inline void set_page(Page *p) { page_ = p; }

    EngravingItem *layout_parent_impl() const;

    //! A system is owned by its score; a page merely places it, see setPage().
    //! This overload hides EngravingItem::setOwnershipParent, so that no other
    //! parent can be set by accident.
    void set_ownership_parent(Score *score);

    void clear(); ///< Clear measure list.

    inline loia::Vec<SysStaff *> &staves() { return staves_; }

    inline const loia::Vec<SysStaff *> &staves() const { return staves_; }

    double staff_ypage(staff_idx_t staff_idx) const;
    double staff_canvas_ypage(staff_idx_t staff_idx) const;
    SysStaff *staff(loia::usize staff_idx) const;

    bool page_break() const;

    SysStaff *insert_staff(int);
    void remove_staff(int);
    void adjust_staves_number(loia::usize nstaves);

    staff_idx_t search_staff(double y, staff_idx_t preferred_staff = muse::nidx, double spacing_factor = 0.5) const;
    Fraction snap(const Fraction &tick, const PointF p) const;
    Fraction snap_note(const Fraction &tick, const PointF p, int staff) const;

    inline const loia::Vec<MeasureBase *> &measures() const { return ml_; }

    inline loia::Vec<MeasureBase *> &measures() { return ml_; }

    inline MeasureBase *measure(int idx) { return ml_[idx]; }

    inline MeasureBase *first() const { return ml_.front(); }

    inline MeasureBase *last() const { return ml_.back(); }

    Measure *first_measure() const;
    Measure *last_measure() const;
    Fraction end_tick() const;

    MeasureBase *next_measure(const MeasureBase *) const;

    inline double left_margin() const { return left_margin_; }

    inline void set_left_margin(double val) { left_margin_ = val; }

    inline double system_height() const { return system_height_; }

    inline void set_system_height(double h) { system_height_ = h; }

    Box *vbox() const;

    struct BracketData {
        BracketData() noexcept = default;
        BracketData(BracketData &&) noexcept = default;
        BracketData &operator=(BracketData &&) noexcept = default;
        ~BracketData() noexcept = default;

        BracketItem *bi = nullptr;
        Measure *measure = nullptr;
        loia::usize first_staff = 0;
        loia::usize last_staff = 0;
        InstrumentNameType label_type = InstrumentNameType::LONG;
        SymId brace_symbol = SymId::NO_SYM;
        SymId layout_brace_symbol = SymId::NO_SYM;
        double magx = 1.0;
        double bracket_height = 0.0;
        double bracket_width = 0.0;
        muse::draw::PainterPath path;
        Shape shape;
        Shape mask;
        RectF bbox;
        PointF pos;
        PointF text_rel_pos;
        Color color;
        int z = default_z(ElementType::BRACKET);
        track_idx_t track = muse::nidx;
        bool visible = true;
        bool has_bracket_height = false;
        OwnedPtr<Text> text;

        inline BracketType bracket_type() const { return bi->bracket_type(); }

        inline loia::usize column() const { return bi->column(); }

        inline loia::usize span() const { return bi->bracket_span(); }

        Fraction tick() const;
        double spatium(const Score *score) const;
        void set_staff_span(const System *system, const MStyle &style, loia::usize a, loia::usize b);
        void sync_text_pos() const;

        inline bool intersects(const BracketData &other) const noexcept {
            return first_staff <= other.last_staff && last_staff >= other.first_staff;
        }

        inline bool contains(staff_idx_t staff_idx) const noexcept { return staff_idx >= first_staff && staff_idx <= last_staff; }
    };

    struct SystemDividerLayout {
        SystemDividerType divider_type = SystemDividerType::LEFT;
        SymId sym = SymId::SYSTEM_DIVIDER;
        EngravingFont *score_font = nullptr;
        double symbols_size = 1.0;
        double sym_angle = 0.0;
        PointF pos;
        PointF offset;
        RectF bbox;
        Color color;
        int z = default_z(ElementType::SYSTEM_DIVIDER);
        track_idx_t track = muse::nidx;
        bool visible = true;

        inline PointF effective_pos() const noexcept { return pos + offset; }
    };

    inline const loia::Vec<BracketData> &brackets() const { return brackets_; }

    inline loia::Vec<BracketData> &brackets() { return brackets_; }

    struct SpannerSegmentRef {
        Spanner *spanner = nullptr;
        loia::u32 seg_idx = 0;
        ElementType seg_type = ElementType::INVALID;

        bool operator==(const SpannerSegmentRef &) const noexcept = default;
    };

    inline const loia::Vec<SpannerSegmentRef> &segment_refs() const {
        static const loia::Vec<SpannerSegmentRef> empty;
        return is_layout_data_current() ? segment_refs_ : empty;
    }

    void add_segment_ref(Spanner *spanner, loia::u32 seg_idx, ElementType seg_type = ElementType::INVALID);
    void remove_segment_ref(Spanner *spanner, loia::u32 seg_idx, ElementType seg_type = ElementType::INVALID) noexcept;
    void remove_spanner_refs(Spanner *spanner) noexcept;
    void remove_spanner_refs(Spanner *spanner, ElementType seg_type) noexcept;
    void remap_segment_ref(Spanner *spanner, loia::u32 old_idx, loia::u32 new_idx, ElementType seg_type = ElementType::INVALID) noexcept;

    inline const SystemDividerLayout *system_divider_left() const { return system_divider_left_ ? &*system_divider_left_ : nullptr; }

    inline const SystemDividerLayout *system_divider_right() const { return system_divider_right_ ? &*system_divider_right_ : nullptr; }

    inline loia::Optional<SystemDividerLayout> &mut_system_divider_left() { return system_divider_left_; }

    inline loia::Optional<SystemDividerLayout> &mut_system_divider_right() { return system_divider_right_; }

    double min_top() const;
    double min_bottom() const;
    double spacer_distance(bool up) const;
    Spacer *up_spacer(staff_idx_t staff_idx, Spacer *prev_down_spacer) const;
    Spacer *down_spacer(staff_idx_t staff_idx) const;

    double first_note_rest_segment_x(bool leading = false) const;
    double ending_x_for_open_ended_lines() const;
    ChordRest *last_chord_rest(track_idx_t track) const;
    ChordRest *first_chord_rest(track_idx_t track) const;

    inline bool has_fixed_down_distance() const { return fixed_down_distance_; }

    inline void set_fixed_down_distance(bool val) const { fixed_down_distance_ = val; }

    staff_idx_t first_visible_staff() const;
    staff_idx_t next_visible_staff(staff_idx_t) const;
    staff_idx_t prev_visible_staff(staff_idx_t) const;
    staff_idx_t last_visible_staff() const;

    inline double distance() const { return distance_; }

    inline void set_distance(double d) { distance_ = d; }

    staff_idx_t first_sys_staff_of_part(const Part *part) const;
    staff_idx_t first_visible_sys_staff_of_part(const Part *part) const;
    staff_idx_t first_visible_sys_staff_with_instrument(const loia::String &instrument_id, staff_idx_t start_from);
    staff_idx_t last_sys_staff_of_part(const Part *part) const;
    staff_idx_t last_visible_sys_staff_of_part(const Part *part) const;
    loia::Vec<staff_idx_t> visible_staves_of_part(const Part *part) const;
    loia::Vec<Part *> visible_parts_of_group(staff_idx_t start, staff_idx_t end) const;

    loia::usize get_brackets_columns_count() const;

    void reset_shortest_longest_chord_rest();

    struct LayoutData : public EngravingItem::LayoutData {
    public:
        inline bool use_long_names() const { return use_long_names_; }

        inline void set_use_long_names(bool v) { use_long_names_ = v; }

        inline double instrument_name_offset() const { return instrument_name_offset_; }

        inline void set_instrument_name_offset(double v) { instrument_name_offset_ = v; }

        inline double first_column_width() const { return first_column_width_; }

        inline void set_first_column_width(double v) { first_column_width_ = v; }

        inline double second_column_width() const { return second_column_width_; }

        inline void set_second_column_width(double v) { second_column_width_ = v; }

        inline double total_names_width() const { return total_names_width_; }

        inline void set_total_names_width(double v) { total_names_width_ = v; }

        inline const loia::FlatMap<staff_idx_t, double> &group_brackets_width() const { return group_brackets_width_; }

        inline void set_group_brackets_width_at_staff_idx(staff_idx_t i, double w) { group_brackets_width_[i] = w; }

        inline double group_brackets_width_at_staff_idx(staff_idx_t i) const {
            return group_brackets_width_.count(i) ? group_brackets_width_.at(i) : 0.0;
        }

        inline void clear_group_brackets_width() { group_brackets_width_.clear(); }

        inline const loia::FlatMap<Part *, InstrumentName *> &parts_with_group_name() const { return parts_with_group_name_; }

        inline void add_part_with_group_names(Part *p, InstrumentName *n) { parts_with_group_name_.emplace(p, n); }

        inline void clear_parts_with_group_names() { parts_with_group_name_.clear(); }

    private:
        bool use_long_names_ = false;
        double instrument_name_offset_ = 0.0;

        double first_column_width_ = 0.0;
        double second_column_width_ = 0.0;
        double total_names_width_ = 0.0;

        loia::FlatMap<staff_idx_t, double> group_brackets_width_;

        loia::FlatMap<Part *, InstrumentName *> parts_with_group_name_;
    };
    DECLARE_LAYOUTDATA_METHODS(System)

private:
    friend struct Factory;

    System(Score *parent);

    staff_idx_t first_visible_sys_staff() const;
    staff_idx_t last_visible_sys_staff() const;

    staff_idx_t first_visible_staff_from(staff_idx_t start_staff_idx) const;

    Page *page_ = nullptr; // current layout placement; not owned, not copied

    loia::Optional<SystemDividerLayout> system_divider_left_; // to the next system
    loia::Optional<SystemDividerLayout> system_divider_right_;

    loia::Vec<MeasureBase *> ml_;
    loia::Vec<SysStaff *> staves_;
    loia::Vec<BracketData> brackets_;
    loia::Vec<SpannerSegmentRef> segment_refs_;

    double left_margin_ = 0.0; // left margin for instrument name, brackets etc.
    mutable bool fixed_down_distance_ = false;
    double distance_ = 0.0; // temp. variable used during layout
    double system_height_ = 0.0;
};

inline System *to_system(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system());
    return static_cast<System *>(e);
}

inline const System *to_system(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system());
    return static_cast<const System *>(e);
}

typedef loia::Vec<System *>::iterator iSystem;
typedef loia::Vec<System *>::const_iterator ciSystem;
} // namespace mu::engraving
