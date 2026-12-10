/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

#include <loia/box.h>
#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "../../dom/domid.h"
#include "../../dom/mscore.h"
#include "../../style/style.h"
#include "../../types/fraction.h"
#include "../../types/types.h"
#include "../layoutoptions.h"
#include "engraving/internal/engravingfont.h"

#define LAYOUT_CALL_CLEAR()
#define LAYOUT_CALL_BEGIN(name, info)
#define LAYOUT_CALL_END()
#define LAYOUT_CALL() \
    if (0) muse::logger::Stream()
#define LAYOUT_ITEM_INFO(item) ""
#define LAYOUT_CALL_PRINT()

namespace mu::engraving {
struct Chord;
struct GraceNotesGroup;
struct EngravingObject;
struct DummyParent;
struct EngravingItem;
struct MeasureBase;
struct Part;
struct Page;
struct Score;
struct Spanner;
struct SpannerMap;
struct System;
struct RangeLocks;
struct Staff;
struct Measure;
struct ChordRest;
struct Segment;
struct BracketItem;
struct PaddingTable;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct LayoutContext;
struct LayoutDataStore;

struct LayoutConfiguration {
    LayoutConfiguration(LayoutContext *s);

    // Native files retain their view mode; engraving always uses page geometry.
    inline LayoutMode view_mode() const { return LayoutMode::PAGE; }

    inline bool is_mode(LayoutMode m) const { return m == LayoutMode::PAGE; }

    inline bool is_line_mode() const { return is_mode(LayoutMode::LINE); }

    inline bool is_linear_mode() const { return false; }

    inline bool is_float_mode() const { return is_mode(LayoutMode::FLOAT); }

    inline bool is_show_v_box() const { return options().is_show_v_box; }

    inline double note_head_width() const { return options().note_head_width; }

    int page_number_offset() const;
    bool is_vertical_spread_enabled() const;
    double max_system_distance() const;

    const EngravingFont *engraving_font() const;

    const MStyle &style() const;

    inline const PropertyValue &style_v(Sid idx) const { return style().style_v(idx); }

    inline Spatium style_s(Sid idx) const { return style().style_s(idx); }

    inline double style_absolute(Sid idx) const { return style().style_absolute(idx); }

    inline loia::String style_st(Sid idx) const { return style().style_st(idx); }

    inline bool style_b(Sid idx) const { return style().style_b(idx); }

    inline double style_d(Sid idx) const { return style().style_d(idx); }

    inline int style_i(Sid idx) const { return style().style_i(idx); }

    inline double spatium() const { return style_d(Sid::SPATIUM); }

    inline double default_spatium() const { return style().default_spatium(); }

    inline double point(const Spatium sp) const { return sp.val() * spatium(); }

    inline double mag_s(double mag) const { return mag * (spatium() / default_spatium()); }

    inline double lo_width() const { return style_d(Sid::PAGE_WIDTH) * ::mu::engraving::dpi; }

    inline double lo_height() const { return style_d(Sid::PAGE_HEIGHT) * ::mu::engraving::dpi; }

    inline bool first_system_indent() const { return style_b(Sid::ENABLE_INDENTATION_ON_FIRST_SYSTEM); }

private:
    const Score *score() const;
    const LayoutOptions &options() const;

    LayoutContext *get_score_ = nullptr;
};

struct DomAccessor {

    DomAccessor(LayoutContext *s);

    // Const access
    DomHandleRange<Part> parts() const;
    loia::usize visible_part_count() const;
    loia::Vec<Part *> visible_parts() const;

    loia::usize npages() const;
    const loia::Vec<Page *> &pages() const;

    const loia::Vec<System *> &systems() const;

    loia::usize nstaves() const;
    loia::usize visible_staff_count() const;
    DomHandleRange<Staff> staves() const;
    const Staff *staff(staff_idx_t idx) const;
    bool all_staves_invisible() const;

    loia::usize ntracks() const;

    loia::usize nmeasures() const;

    const Measure *tick2measure(const Fraction &tick) const;
    const Measure *tick2measure_mm(const Fraction &tick) const;
    const Measure *first_measure() const;
    const Measure *last_measure() const;
    const Measure *last_measure_mm() const;

    const SpannerMap &spanner_map() const;

    const Segment *last_segment() const;

    const ChordRest *find_cr(Fraction tick, track_idx_t track) const;

    const RangeLocks *system_locks() const;
    const RangeLocks *page_locks() const;

    const PaddingTable &padding_table() const;

    DomHandleRange<BracketItem> brackets(staff_idx_t staff_idx) const;

    // Mutable access
    loia::Vec<Page *> &pages();
    loia::Vec<System *> &systems();

    MeasureBase *first();
    Measure *first_measure();
    Measure *last_measure();
    Measure *last_measure_mm();
    Measure *tick2measure(const Fraction &tick);
    Measure *tick2measure_mm(const Fraction &tick);

    ChordRest *find_cr(Fraction tick, track_idx_t track);

    // Create/Remove
    const Score *score() const;
    Score *score();
    DummyParent *dummy_parent() const;
    void add_element_tracked(EngravingItem *);
    void add_element_linked(EngravingItem *item, bool add_to_linked_staves = true, bool ctrl_modifier = false);
    void remove_element_tracked(EngravingItem *item);
    void remove_element_linked(EngravingItem *item);
    void add_element(EngravingItem *item);
    void remove_element(EngravingItem *item);
    void update_locks_on_create_mm_rest(Measure *first, Measure *last);
    void change_parent(EngravingItem *element, EngravingItem *parent, staff_idx_t staff, bool change_links_parents = true);

    void add_unmanaged_spanner(Spanner *s);
    loia::Vec<Spanner *> unmanaged_spanners() const;

private:
    LayoutContext *get_score_ = nullptr;
};

struct LayoutState {

    // Const
    inline bool first_system() const { return first_system_; }

    inline bool first_system_indent() const { return first_system_indent_; }

    inline bool start_with_long_names() const { return start_with_long_names_; }

    inline const Fraction &tick() const { return tick_; }

    inline const Fraction &start_tick() const { return start_tick_; }

    inline const Fraction &end_tick() const { return end_tick_; }

    inline bool is_layout_all() const { return is_layout_all_; }

    inline const Page *page() const { return page_; }

    inline page_idx_t page_idx() const { return page_idx_; }

    inline const loia::Vec<System *> &system_list() const { return system_list_; }

    inline const System *prev_system() const { return prev_system_; }

    inline const System *cur_system() const { return cur_system_; }

    inline const MeasureBase *prev_measure() const { return prev_measure_; }

    inline const MeasureBase *cur_measure() const { return cur_measure_; }

    inline const MeasureBase *next_measure() const { return next_measure_; }

    inline const MeasureBase *system_old_measure() const { return system_old_measure_; }

    inline const MeasureBase *page_old_measure() const { return page_old_measure_; }

    inline int measure_number() const { return measure_number_; }

    inline bool range_done() const { return range_done_; }

    inline const loia::HashSet<System *> &systems_needing_centering() const { return systems_needing_centering_; }

    inline bool must_recompute_headers_footers() const { return must_recompute_headers_footers_; }

    inline double total_brackets_width() const { return total_brackets_width_; }

    // Mutable
    inline void set_first_system(bool val) { first_system_ = val; }

    inline void set_first_system_indent(bool val) { first_system_indent_ = val; }

    inline void set_start_with_long_names(bool val) { start_with_long_names_ = val; }

    inline void set_tick(const Fraction &t) { tick_ = t; }

    inline void set_start_tick(const Fraction &t) { start_tick_ = t; }

    inline void set_end_tick(const Fraction &t) { end_tick_ = t; }

    inline void set_is_layout_all(bool v) { is_layout_all_ = v; }

    inline Page *page() { return page_; }

    inline void set_page(Page *p) { page_ = p; }

    inline void set_page_idx(page_idx_t idx) { page_idx_ = idx; }

    inline loia::Vec<System *> &system_list() { return system_list_; }

    inline void set_system_list(const loia::Vec<System *> &l) { system_list_ = l; }

    inline System *prev_system() { return prev_system_; }

    inline void set_prev_system(System *s) { prev_system_ = s; }

    inline System *cur_system() { return cur_system_; }

    inline void set_cur_system(System *s) { cur_system_ = s; }

    inline MeasureBase *prev_measure() { return prev_measure_; }

    inline void set_prev_measure(MeasureBase *m) { prev_measure_ = m; }

    inline MeasureBase *cur_measure() { return cur_measure_; }

    inline void set_cur_measure(MeasureBase *m) { cur_measure_ = m; }

    inline MeasureBase *next_measure() { return next_measure_; }

    inline void set_next_measure(MeasureBase *m) { next_measure_ = m; }

    inline void set_system_old_measure(MeasureBase *m) { system_old_measure_ = m; }

    inline void set_page_old_measure(MeasureBase *m) { page_old_measure_ = m; }

    inline void set_measure_number(int n) { measure_number_ = n; }

    inline void set_range_done(bool val) { range_done_ = val; }

    inline void add_system_needing_centering(System *s) { systems_needing_centering_.insert(s); }

    inline void remove_system_needing_centering(System *s) { systems_needing_centering_.erase(s); }

    inline void clear_systems_needing_centering() { systems_needing_centering_.clear(); }

    inline void set_must_recompute_headers_footers(bool val) { must_recompute_headers_footers_ = val; }

    inline void set_total_brackets_width(double val) { total_brackets_width_ = val; }

private:

    bool first_system_ = true;
    bool first_system_indent_ = true;
    bool start_with_long_names_ = true;

    Fraction tick_{0, 1};
    Fraction start_tick_;
    Fraction end_tick_;
    bool is_layout_all_ = false;

    Page *page_ = nullptr;
    page_idx_t page_idx_ = 0; // index in Score->page()s

    loia::Vec<System *> system_list_; // reusable systems
    System *prev_system_ = nullptr;   // used during page layout
    System *cur_system_ = nullptr;

    MeasureBase *prev_measure_ = nullptr;
    MeasureBase *cur_measure_ = nullptr;
    MeasureBase *next_measure_ = nullptr;
    MeasureBase *system_old_measure_ = nullptr;
    MeasureBase *page_old_measure_ = nullptr;
    int measure_number_ = 0;

    bool range_done_ = false;

    loia::HashSet<System *>
        systems_needing_centering_; // systems which have been laid out and still need SystemLayout::centerElementsBetweenStaves

    bool must_recompute_headers_footers_ =
        false; // we may need to re-compute headers/footers after laying out all pages if they contained a page count

    // cache
    double total_brackets_width_ = -1.0;
};

struct LayoutContext {
    LayoutContext(Score *s);
    ~LayoutContext();

    LayoutContext(const LayoutContext &) = delete;
    LayoutContext &operator=(const LayoutContext &) = delete;

    bool is_valid() const;
    LayoutDataStore &mut_layout_data();

    // Conf
    EngravingFontPtr engraving_font() const;

    inline const LayoutConfiguration &conf() const { return configuration_; }

    // Dom access
    const DomAccessor &dom() const;
    DomAccessor &mut_dom();

    // State
    const LayoutState &state() const;
    LayoutState &mut_state();

    // Groups and segment borrows exist only for this layout run.
    GraceNotesGroup &update_grace_group(Chord *chord, bool after);
    const GraceNotesGroup *grace_group(const Chord *chord, bool after) const;

private:

    friend struct LayoutConfiguration;
    friend struct DomAccessor;

    inline Score *score() { return score_; }

    Score *score_ = nullptr;

    LayoutConfiguration configuration_;
    DomAccessor dom_;
    LayoutState state_;
    // Keep SIMD implementation headers from changing global math overloads in layout clients.
    struct GraceGroups;
    loia::Optional<loia::Box<GraceGroups>> grace_groups_;
    void clear_grace_attachments(EngravingObject *object) const;
};
} // namespace mu::engraving::rendering::score
