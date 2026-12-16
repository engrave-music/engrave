/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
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

module;
#include <loia/macros/assert.h>

#include "engrave/score/macros.h"

export module engrave.score.dom:page_layout;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :object;
import :item_bases;
import :measure;
import :staff;

export namespace engrave::score {

//---------------------------------------------------------
//   @@ Page
//   @P pagenumber int (read only)
//---------------------------------------------------------

struct Page final : EngravingItem {
    Page(const Page &) = default;

    friend struct TxTraits<Page>;
private:
    Page(Page &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::PAGE)

public:
    ~Page();

    inline void clear_dom_links_for_tx() noexcept {
        header_texts_.fill(nullptr);
        footer_texts_.fill(nullptr);
        systems_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    //! A page is owned by its score. This overload hides EngravingItem::setOwnershipParent,
    //! so that no other parent can be set by accident.
    void set_ownership_parent(Score *score);

    EngravingItem *layout_parent_impl() const;

    inline const loia::Vec<System *> &systems() const { return systems_; }

    inline loia::Vec<System *> &systems() { return systems_; }

    inline System *system(loia::usize idx) { return systems_[idx]; }

    inline const System *system(loia::usize idx) const {
        if (idx >= systems_.size()) {
            loia::panic("Page::system");
        }
        return systems_[idx];
    }

    const MeasureBase *first_measure_base() const;
    const MeasureBase *last_measure_base() const;

    void append_system(System *s);

    inline page_idx_t page_number() const { return page_number_; }

    inline void set_page_number(page_idx_t n) { page_number_ = n; }

    int get_display_page_number() const;
    bool is_odd() const;
    double tm() const; // margins in pixel
    double bm() const;
    double lm() const;
    double rm() const;

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    loia::Vec<const EngravingItem *> items(const RectF &r) const;

    inline PointF page_pos_impl() const { return PointF(); } ///< position in page coordinates

    loia::Vec<const EngravingItem *> elements() const; ///< list of visible elements
    RectF tbbox() const;                               // tight bounding box, excluding white space
    Fraction end_tick() const;
    const Measure *first_measure() const;

    inline Text *header_text(int index) const {
        if (index < 0 || static_cast<loia::usize>(index) >= header_texts_.size()) {
            loia::panic("Page::header_text");
        }
        return header_texts_[static_cast<loia::usize>(index)];
    }

    inline Text *footer_text(int index) const {
        if (index < 0 || static_cast<loia::usize>(index) >= footer_texts_.size()) {
            loia::panic("Page::footer_text");
        }
        return footer_texts_[static_cast<loia::usize>(index)];
    }

    inline void set_header_text(int index, Text *t) {
        if (index < 0 || static_cast<loia::usize>(index) >= header_texts_.size()) {
            loia::panic("Page::set_header_text");
        }
        header_texts_[static_cast<loia::usize>(index)] = t;
    }

    inline void set_footer_text(int index, Text *t) {
        if (index < 0 || static_cast<loia::usize>(index) >= footer_texts_.size()) {
            loia::panic("Page::set_footer_text");
        }
        footer_texts_[static_cast<loia::usize>(index)] = t;
    }

    const RangeLock *page_lock() const;

private:
    friend struct Factory;
    Page(Score *parent);

    loia::Vec<System *> systems_;
    page_idx_t page_number_ = 0;

    loia::Array<Text *, ::engrave::score::max_headers> header_texts_{};
    loia::Array<Text *, ::engrave::score::max_footers> footer_texts_{};
};

inline Page *to_page(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_page());
    return static_cast<Page *>(e);
}

inline const Page *to_page(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_page());
    return static_cast<const Page *>(e);
}
} // namespace engrave::score

/**
 \file
 Definition of classes SysStaff and System
*/

export namespace engrave::score {
//---------------------------------------------------------
//   SystemDivider
//---------------------------------------------------------
enum struct SystemDividerType : unsigned char { LEFT, RIGHT };

struct SystemDivider final : Symbol {
    friend struct TxTraits<SystemDivider>;
private:
    SystemDivider(SystemDivider &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::SYSTEM_DIVIDER)

public:
    SystemDivider(DummyParentOr<System> parent);
    SystemDivider(const SystemDivider &);
    ~SystemDivider();

    inline void clear_dom_links_for_tx() noexcept { BSymbol::clear_dom_links_for_tx(); }

    inline SystemDividerType divider_type() const { return divider_type_; }

    void set_divider_type(SystemDividerType v);

    System *system() const;

    inline loia::Optional<SymId> authored_sym() const { return authored_sym_; }

    inline void set_authored_sym(SymId sym) {
        before_write();
        authored_sym_ = sym;
        set_sym(sym);
    }

    PropertyValue property_default_impl(Pid id) const;

    void style_changed_impl();
    Sid get_property_style_impl(Pid id) const;

    void reset_impl();

private:
    SystemDividerType divider_type_ = SystemDividerType::LEFT;
    loia::Optional<SymId> authored_sym_;
};

inline SystemDivider *to_system_divider(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_divider());
    return static_cast<SystemDivider *>(e);
}

inline const SystemDivider *to_system_divider(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_divider());
    return static_cast<const SystemDivider *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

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
    System(const System &) = delete;

    friend struct TxTraits<System>;
private:
    System(System &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::SYSTEM)

public:
    ~System();
    void detach_layout_refs(rendering::score::LayoutDataStore &store);

    inline void clear_dom_links_for_tx() noexcept {
        page_ = nullptr;
        segment_refs_.clear();
        ml_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void change_impl(EngravingItem *o, EngravingItem *n);

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void append_measure(const MeasureBase *);
    void remove_measure(const MeasureBase *);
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

    inline const loia::Vec<SysStaff *> &staves() const { return staves_; }

    double staff_ypage(staff_idx_t staff_idx) const;
    double staff_canvas_ypage(staff_idx_t staff_idx) const;
    SysStaff *staff(loia::usize staff_idx) const;

    bool page_break() const;

    SysStaff *insert_staff(int);
    void remove_staff(int);
    void adjust_staves_number(loia::usize nstaves);

    staff_idx_t search_staff(double y, staff_idx_t preferred_staff = engrave::base::nidx, double spacing_factor = 0.5) const;
    Fraction snap(const Fraction &tick, const PointF p) const;
    Fraction snap_note(const Fraction &tick, const PointF p, int staff) const;

    inline const loia::Vec<const MeasureBase *> &measures() const { return ml_; }

    inline loia::Vec<const MeasureBase *> &measures() { return ml_; }

    inline const MeasureBase *measure(int idx) const { return ml_[idx]; }

    inline const MeasureBase *first() const { return ml_.front(); }

    inline const MeasureBase *last() const { return ml_.back(); }

    const Measure *first_measure() const;
    const Measure *last_measure() const;
    Fraction end_tick() const;

    const MeasureBase *next_measure(const MeasureBase *) const;

    inline double left_margin() const { return left_margin_; }

    inline void set_left_margin(double val) { left_margin_ = val; }

    inline double system_height() const { return system_height_; }

    inline void set_system_height(double h) { system_height_ = h; }

    const Box *vbox() const;

    struct BracketData {
        BracketData() noexcept = default;
        BracketData(BracketData &&) noexcept = default;
        BracketData &operator=(BracketData &&) noexcept = default;
        ~BracketData() noexcept = default;

        const BracketItem *bi = nullptr;
        const Measure *measure = nullptr;
        loia::usize first_staff = 0;
        loia::usize last_staff = 0;
        InstrumentNameType label_type = InstrumentNameType::LONG;
        SymId brace_symbol = SymId::NO_SYM;
        SymId layout_brace_symbol = SymId::NO_SYM;
        double magx = 1.0;
        double bracket_height = 0.0;
        double bracket_width = 0.0;
        engrave::base::draw::PainterPath path;
        Shape shape;
        Shape mask;
        RectF bbox;
        PointF pos;
        PointF text_rel_pos;
        Color color;
        int z = default_z(ElementType::BRACKET);
        track_idx_t track = engrave::base::nidx;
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
        track_idx_t track = engrave::base::nidx;
        bool visible = true;

        inline PointF effective_pos() const noexcept { return pos + offset; }
    };

    inline const loia::Vec<BracketData> &brackets() const { return brackets_; }

    inline loia::Vec<BracketData> &brackets() { return brackets_; }

    struct SpannerSegmentRef {
        const Spanner *spanner = nullptr;
        loia::u32 seg_idx = 0;
        ElementType seg_type = ElementType::INVALID;

        bool operator==(const SpannerSegmentRef &) const noexcept = default;
    };

    inline const loia::Vec<SpannerSegmentRef> &segment_refs() const {
        static const loia::Vec<SpannerSegmentRef> empty;
        return is_layout_data_current() ? segment_refs_ : empty;
    }

    void add_segment_ref(const Spanner *spanner, loia::u32 seg_idx, ElementType seg_type = ElementType::INVALID);
    void remove_segment_ref(const Spanner *spanner, loia::u32 seg_idx, ElementType seg_type = ElementType::INVALID) noexcept;

    inline bool remove_spanner_refs(const loia::HashSet<const Spanner *> &retired) noexcept {
        return segment_refs_.erase_if([&](const SpannerSegmentRef &ref) noexcept { return retired.contains(ref.spanner); }) != 0;
    }

    void remove_spanner_refs(const Spanner *spanner) noexcept;
    void remove_spanner_refs(const Spanner *spanner, ElementType seg_type) noexcept;
    void remap_segment_ref(const Spanner *spanner, loia::u32 old_idx, loia::u32 new_idx,
                           ElementType seg_type = ElementType::INVALID) noexcept;

    inline const SystemDividerLayout *system_divider_left() const { return system_divider_left_ ? &*system_divider_left_ : nullptr; }

    inline const SystemDividerLayout *system_divider_right() const { return system_divider_right_ ? &*system_divider_right_ : nullptr; }

    inline loia::Optional<SystemDividerLayout> &mut_system_divider_left() { return system_divider_left_; }

    inline loia::Optional<SystemDividerLayout> &mut_system_divider_right() { return system_divider_right_; }

    double min_top() const;
    double min_bottom() const;
    double spacer_distance(bool up) const;
    const Spacer *up_spacer(staff_idx_t staff_idx, const Spacer *prev_down_spacer) const;
    const Spacer *down_spacer(staff_idx_t staff_idx) const;

    double first_note_rest_segment_x(bool leading = false) const;
    double ending_x_for_open_ended_lines() const;
    ChordRest *last_chord_rest(track_idx_t track) const;
    ChordRest *first_chord_rest(track_idx_t track) const;

    inline bool has_fixed_down_distance() const { return fixed_down_distance_; }

    inline void set_fixed_down_distance(bool val) { fixed_down_distance_ = val; }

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

        inline const loia::FlatMap<const Part *, InstrumentName *> &parts_with_group_name() const { return parts_with_group_name_; }

        inline InstrumentName *group_name_for_part(const Part *p) const {
            return parts_with_group_name_.count(p) ? parts_with_group_name_.at(p) : nullptr;
        }

        inline void add_part_with_group_names(const Part *p, InstrumentName *n) { parts_with_group_name_.emplace(p, n); }

        inline void clear_parts_with_group_names() { parts_with_group_name_.clear(); }

    private:
        bool use_long_names_ = false;
        double instrument_name_offset_ = 0.0;

        double first_column_width_ = 0.0;
        double second_column_width_ = 0.0;
        double total_names_width_ = 0.0;

        loia::FlatMap<staff_idx_t, double> group_brackets_width_;

        loia::FlatMap<const Part *, InstrumentName *> parts_with_group_name_;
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

    loia::Vec<const MeasureBase *> ml_;
    // staves_ must outlive staff_owners_ so teardown never visits freed pointers.
    loia::Vec<SysStaff *> staves_;
    // Stable staff addresses are borrowed by layout, including through a const System.
    loia::Vec<loia::Box<SysStaff>> staff_owners_;
    loia::Vec<BracketData> brackets_;
    loia::Vec<SpannerSegmentRef> segment_refs_;

    double left_margin_ = 0.0; // left margin for instrument name, brackets etc.
    bool fixed_down_distance_ = false;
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

using iSystem = loia::Vec<System *>::iterator;
using ciSystem = loia::Vec<System *>::const_iterator;
} // namespace engrave::score

export namespace engrave::score {
//   virtual base class for frames "boxes"

struct Box : MeasureBase {
    friend struct TxTraits<Box>;
protected:
    Box(Box &&) noexcept = default;
public:


public:
    Box(const ElementType &type, Score *parent);
    Box(const Box &);

    void add_impl(EngravingItem *e);
    double absolute_from_spatium_impl(const Spatium &val) const;

    RectF content_rect() const;

    inline Spatium box_width() const { return box_width_; }

    inline void set_box_width(Spatium val) {
        before_write();
        box_width_ = val;
    }

    inline Spatium box_height() const { return box_height_; }

    inline void set_box_height(Spatium val) {
        before_write();
        box_height_ = val;
    }

    inline double left_margin() const { return left_margin_; }

    inline double right_margin() const { return right_margin_; }

    inline double top_margin() const { return top_margin_; }

    inline double bottom_margin() const { return bottom_margin_; }

    inline void set_left_margin(double val) {
        before_write();
        left_margin_ = val;
    }

    inline void set_right_margin(double val) {
        before_write();
        right_margin_ = val;
    }

    inline void set_top_margin(double val) {
        before_write();
        top_margin_ = val;
    }

    inline void set_bottom_margin(double val) {
        before_write();
        bottom_margin_ = val;
    }

    inline Spatium top_gap() const { return top_gap_; }

    inline void set_top_gap(Spatium val) {
        before_write();
        top_gap_ = val;
    }

    inline Spatium bottom_gap() const { return bottom_gap_; }

    inline void set_bottom_gap(Spatium val) {
        before_write();
        bottom_gap_ = val;
    }

    inline bool is_auto_size_enabled() const { return is_auto_size_enabled_; }

    inline void set_auto_size_enabled(const bool val) {
        before_write();
        is_auto_size_enabled_ = val;
    }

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

    inline void set_create_system_header(bool val) {
        before_write();
        create_system_header_ = val;
    }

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
    friend struct TxTraits<VBox>;
protected:
    VBox(VBox &&) noexcept = default;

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
    friend struct TxTraits<FBox>;
protected:
    FBox(FBox &&) noexcept = default;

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

    inline void set_needs_rebuild(bool v) {
        before_write();
        needs_rebuild_ = v;
    }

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

struct TBox : VBox {
    friend struct TxTraits<TBox>;
protected:
    TBox(TBox &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::TBOX)

public:
    TBox(Score *parent);
    TBox(const TBox &);
    ~TBox();

    inline void clear_dom_links_for_tx() noexcept {
        text_ = {};
        MeasureBase::clear_dom_links_for_tx();
    }

    Text *text() const;

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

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
} // namespace engrave::score

export namespace engrave::score {

enum struct ImageType : char { NONE, RASTER, SVG };

//---------------------------------------------------------
//   @@ Image
//---------------------------------------------------------

struct Image final : BSymbol {
    friend struct TxTraits<Image>;
private:
    Image(Image &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::IMAGE)

public:
    Image(DummyParentOr<EngravingItem> parent);
    Image(const Image &);
    ~Image();

    inline void clear_dom_links_for_tx() noexcept {
        if (tx_snapshot_reference_) {
            store_item_->release_tx_snapshot();
            store_item_ = nullptr;
            tx_snapshot_reference_ = false;
        }
        BSymbol::clear_dom_links_for_tx();
    }

    inline void release_moved_image() noexcept {
        store_item_ = nullptr;
        tx_snapshot_reference_ = false;
    }

    inline void rebind_store_item_after_restore() {
        if (!tx_snapshot_reference_) return;
        store_item_->reference(this);
        store_item_->release_tx_snapshot();
        tx_snapshot_reference_ = false;
    }

    bool load_from_store(loia::StrView store_path);
    bool load_from_file(loia::StrView path);
    bool load_from_data(loia::StrView suffix, loia::Span<const loia::u8>);

    void init();

    bool is_image_framed() const;
    double image_aspect_ratio() const;

    inline void set_size(const SizeF &s) {
        before_write();
        size_ = s;
    }

    inline SizeF size() const { return size_.is_null() ? pixel2size(image_size()) : size_; }

    SizeF source_size(double spatium) const;

    void update_image_height(const double &height);
    void update_image_width(const double &width);
    double image_height() const;
    double image_width() const;

    inline bool lock_aspect_ratio() const { return lock_aspect_ratio_; }

    inline void set_lock_aspect_ratio(bool v) {
        before_write();
        lock_aspect_ratio_ = v;
    }

    inline bool auto_scale() const { return auto_scale_; }

    inline void set_auto_scale(bool v) {
        before_write();
        auto_scale_ = v;
    }

    inline ImageStoreItem *store_item() const { return store_item_; }

    inline bool size_is_spatium() const { return size_is_spatium_; }

    inline void set_size_is_spatium(bool val) {
        before_write();
        size_is_spatium_ = val;
    }

    inline const loia::String &store_path() const { return store_path_; }

    inline void set_store_path(loia::StrView p) {
        before_write();
        store_path_ = p;
    }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    SizeF image_size() const;

    void set_image_type(ImageType);

    inline ImageType image_type() const { return image_type_; }

    inline bool is_valid() const { return raster_doc_.has_value() || (image_type_ == ImageType::SVG && store_item_ != nullptr); }

    inline const engrave::base::draw::Pixmap *raster_image() const { return raster_doc_ ? raster_doc_->get() : nullptr; }

    SizeF pixel2size(const SizeF &s) const;
    SizeF size2pixel(const SizeF &s) const;

    inline const engrave::base::draw::Pixmap &buffer() const { return buffer_; }

    inline void set_buffer(const engrave::base::draw::Pixmap &p) {
        before_write();
        buffer_ = p;
    }

    inline bool dirty() const { return dirty_; }

    inline void set_dirty(bool val) {
        before_write();
        dirty_ = val;
    }

private:
    void set_store_item(ImageStoreItem *item);

    ImageStoreItem *store_item_ = nullptr;
    bool tx_snapshot_reference_ = false;
    loia::String store_path_;            // the path of the img in the ImageStore
    engrave::base::draw::Pixmap buffer_; // cached rendering
    SizeF size_;                         // in absolute or spatium units
    bool lock_aspect_ratio_ = false;
    bool auto_scale_ = false; // fill parent frame
    bool size_is_spatium_ = false;
    bool dirty_ = false;

    loia::Optional<loia::Box<engrave::base::draw::Pixmap>> raster_doc_;

    ImageType image_type_ = ImageType::NONE;
};

inline Image *to_image(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_image());
    return static_cast<Image *>(e);
}

inline const Image *to_image(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_image());
    return static_cast<const Image *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

constexpr bool breaks_coexist(LayoutBreakType a, LayoutBreakType b) {
    return (a == LayoutBreakType::PAGE && b == LayoutBreakType::SECTION) || (a == LayoutBreakType::SECTION && b == LayoutBreakType::PAGE);
}

//---------------------------------------------------------
//   @@ LayoutBreak
///    symbols for line break, page break etc.
//---------------------------------------------------------
struct LayoutBreak final : EngravingItem {
    friend struct TxTraits<LayoutBreak>;
private:
    LayoutBreak(LayoutBreak &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::LAYOUT_BREAK)

public:

    void set_ownership_parent(DummyParentOr<MeasureBase> parent);

    void set_layout_break_type(LayoutBreakType);

    inline LayoutBreakType layout_break_type() const { return layout_break_type_; }

    inline MeasureBase *measure() const { return (MeasureBase *) ownership_parent(); }

    inline double pause() const { return pause_; }

    inline void set_pause(double v) {
        before_write();
        pause_ = v;
    }

    inline bool start_with_long_names() const { return start_with_long_names_; }

    inline void set_start_with_long_names(bool v) {
        before_write();
        start_with_long_names_ = v;
    }

    inline bool start_with_measure_one() const { return start_with_measure_one_; }

    inline void set_start_with_measure_one(bool v) {
        before_write();
        start_with_measure_one_ = v;
    }

    inline bool first_system_indentation() const { return first_system_indentation_; }

    inline void set_first_system_indentation(bool v) {
        before_write();
        first_system_indentation_ = v;
    }

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) {
        before_write();
        show_courtesy_ = v;
    }

    inline bool is_page_break() const { return layout_break_type_ == LayoutBreakType::PAGE; }

    inline bool is_line_break() const { return layout_break_type_ == LayoutBreakType::LINE; }

    inline bool is_section_break() const { return layout_break_type_ == LayoutBreakType::SECTION; }

    inline bool is_no_break() const { return layout_break_type_ == LayoutBreakType::NOBREAK; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:

    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    LayoutBreak(DummyParentOr<MeasureBase> parent);
    LayoutBreak(const LayoutBreak &);

    double pause_ = 0.0;
    bool start_with_long_names_ = false;
    bool start_with_measure_one_ = false;
    bool first_system_indentation_ = false;
    bool show_courtesy_ = false;
    LayoutBreakType layout_break_type_ = LayoutBreakType::NOBREAK;
};

inline LayoutBreak *to_layout_break(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_layout_break());
    return static_cast<LayoutBreak *>(e);
}

inline const LayoutBreak *to_layout_break(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_layout_break());
    return static_cast<const LayoutBreak *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   SpacerType
//---------------------------------------------------------

enum struct SpacerType : char { UP, DOWN, FIXED };

//-------------------------------------------------------------------
//   @@ Spacer
///    Vertical spacer element to adjust the distance of staves.
//-------------------------------------------------------------------

struct Spacer final : EngravingItem {
    friend struct TxTraits<Spacer>;
private:
    Spacer(Spacer &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::SPACER)

public:

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    inline SpacerType spacer_type() const { return spacer_type_; }

    inline void set_spacer_type(SpacerType t) {
        before_write();
        spacer_type_ = t;
    }

    void set_gap(Spatium sp);

    inline Spatium gap() const { return gap_; }

    inline double absolute_gap() const { return absolute_from_spatium(gap_); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    void trigger_layout_impl();

    struct LayoutData : public EngravingItem::LayoutData {
        PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(Spacer)

private:

    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Spacer(DummyParentOr<Measure> parent);
    Spacer(const Spacer &);

    SpacerType spacer_type_ = SpacerType::UP;
    Spatium gap_;
};

inline Spacer *to_spacer(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spacer());
    return static_cast<Spacer *>(e);
}

inline const Spacer *to_spacer(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spacer());
    return static_cast<const Spacer *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct RangeLock {
    RangeLock() noexcept = default;
    RangeLock(MeasureBase *start, MeasureBase *end);
    RangeLock(const RangeLock &) noexcept = default;
    RangeLock &operator=(const RangeLock &) noexcept = default;
    RangeLock(RangeLock &&) noexcept = default;
    RangeLock &operator=(RangeLock &&) noexcept = default;
    ~RangeLock() noexcept = default;

    bool operator==(const RangeLock &) const noexcept = default;

    MeasureBase *start_mb() const noexcept;

    MeasureBase *end_mb() const noexcept;

    inline MeasureBaseId start_mb_id() const noexcept { return start_mb_; }

    inline MeasureBaseId end_mb_id() const noexcept { return end_mb_; }

    inline const Score *score() const noexcept { return score_; }

    bool contains(const MeasureBase *mb) const;

private:
    Score *score_ = nullptr;
    MeasureBaseId start_mb_{};
    MeasureBaseId end_mb_{};
};

struct RangeLocks {
    struct Ordering {
        const Score *score = nullptr;

        bool operator()(MeasureBaseId a, MeasureBaseId b) const noexcept;
    };

    inline explicit RangeLocks(Score *score = nullptr) noexcept : score_(score), range_locks_(Ordering{score}) {}

    void add(const RangeLock &lock);
    void remove(const RangeLock &lock);

    void remove_lock_starting_at(const MeasureBase *mb);

    void clear();

    const RangeLock *lock_starting_at(const MeasureBase *mb) const;
    const RangeLock *lock_containing(const MeasureBase *mb) const;
    loia::Vec<RangeLock> locks_contained_in_range(const MeasureBase *start, const MeasureBase *end) const;

    loia::Vec<RangeLock> all_locks() const;

    inline const loia::BTreeMap<MeasureBaseId, RangeLock, Ordering> &entries() const { return range_locks_; }

private:
    friend struct TxAccess;
#ifndef NDEBUG
    void sanity_check();
    void dump() const;
#endif

    Score *score_;
    loia::BTreeMap<MeasureBaseId, RangeLock, Ordering> range_locks_;
};
} // namespace engrave::score
