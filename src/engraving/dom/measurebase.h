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
 Definition of MeasureBase class.
*/

#include <loia/fn.h>
#include <loia/span.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engravingitem.h"

namespace mu::engraving {
struct Box;
struct LayoutBreak;
struct Measure;
struct Page;
struct RangeLock;
struct Score;
struct System;

enum class Repeat : char { NONE = 0, END = 1, START = 2, MEASURE = 4, JUMP = 8 };

constexpr Repeat operator|(Repeat t1, Repeat t2) { return static_cast<Repeat>(static_cast<int>(t1) | static_cast<int>(t2)); }

constexpr bool operator&(Repeat t1, Repeat t2) { return static_cast<int>(t1) & static_cast<int>(t2); }

///    Virtual base class for Measure, HBox and VBox
//
//   @P lineBreak       bool        true if a system break is positioned on this measure
//   @P nextMeasure     Measure     the next Measure (read-only)
//   @P nextMeasureMM   Measure     the next multi-measure rest Measure (read-only)
//   @P pageBreak       bool        true if a page break is positioned on this measure
//   @P prevMeasure     Measure     the previous Measure (read-only)
//   @P prevMeasureMM   Measure     the previous multi-measure rest Measure (read-only)

struct MeasureBase : EngravingItem {

public:

    ~MeasureBase();

    //! The system this measure is currently laid out on; null if not placed.
    inline System *system() const { return ldata()->system; }

    inline void set_system(System *s) {
        if (s || has_layout_data()) mutldata()->system = s;
    }

    EngravingItem *layout_parent_impl() const;

    //! A measure or frame is owned by its score, or by the frame it is nested in.
    //! A system merely places it; see setSystem(). These overloads hide
    //! EngravingItem::setOwnershipParent, so that no other parent can be set by accident.
    void set_ownership_parent(Score *score);
    void set_ownership_parent(Box *box);

    System *prev_non_v_box_system() const;
    System *next_non_v_box_system() const;
    Page *page() const;
    Page *prev_page() const;
    Page *next_page() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void set_score_impl(Score *s);

    static constexpr loia::u32 invalid_list_index = ~loia::u32{0};

    inline loia::u32 list_index() const noexcept { return list_index_; }

    MeasureBase *next() const;

    MeasureBase *next_mm() const;

    MeasureBase *prev() const;

    MeasureBase *prev_mm() const;

    MeasureBase *top() const;

    MeasureBase *get_in_score(Score *score, bool use_next_measure_fallback = false) const;

    Measure *next_measure() const;
    Measure *prev_measure() const;
    Measure *next_measure_mm() const;
    Measure *prev_measure_mm() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    void add_layout_element(EngravingItem *e);
    bool remove_layout_element(EngravingItem *e);

    const MeasureBase *mb_with_preceding_section_break() const;
    LayoutBreak *section_break_element() const;

    void sync_break_flags(bool section_changed = false);
    // Change elements through undo so every intermediate flag state follows el().
    void change_break(bool v, LayoutBreakType type);

    inline void change_no_break(bool v) { change_break(v, LayoutBreakType::NOBREAK); }

    void cleanup_layout_breaks(bool undo);

    void move_ticks(const Fraction &diff);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    Fraction tick_impl() const;
    void set_tick(const Fraction &f);

    inline Fraction ticks() const { return len_; }

    inline void set_ticks(const Fraction &f) { len_ = f; }

    inline Fraction end_tick() const { return tick_ + len_; }

    void trigger_layout_impl() const;

    double pause() const;

    void clear_elements();
    ElementList take_elements();

    inline bool line_break() const { return flag(ElementFlag::LINE_BREAK); }

    inline void set_line_break(bool v) { set_flag(ElementFlag::LINE_BREAK, v); }

    inline bool page_break() const { return flag(ElementFlag::PAGE_BREAK); }

    inline void set_page_break(bool v) { set_flag(ElementFlag::PAGE_BREAK, v); }

    inline bool section_break() const { return flag(ElementFlag::SECTION_BREAK); }

    inline void set_section_break(bool v) { set_flag(ElementFlag::SECTION_BREAK, v); }

    inline bool no_break() const { return flag(ElementFlag::NO_BREAK); }

    inline void set_no_break(bool v) { set_flag(ElementFlag::NO_BREAK, v); }

    void compute_min_width();

    int index() const;
    int measure_index() const;

    using EngravingItem::is_before;
    bool is_before_impl(const EngravingItem *other) const;
    bool is_before(const MeasureBase *other) const;

    inline bool is_before_or_equal(const MeasureBase *other) const { return other == this || is_before(other); }

    inline bool is_after(const MeasureBase *other) const { return !is_before_or_equal(other); }

    inline bool is_after_or_equal(const MeasureBase *other) const { return !is_before(other); }

    const RangeLock *system_lock() const;
    bool is_start_of_system_lock() const;
    bool is_end_of_system_lock() const;

    const RangeLock *page_lock() const;
    bool is_start_of_page_lock() const;
    bool is_end_of_page_lock() const;

    inline void clear_dom_links_for_rollback() noexcept {
        el_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    struct LayoutData : EngravingItem::LayoutData {
        // A range reset retains placement until System explicitly unlinks it.
        System *system = nullptr;
    };
    DECLARE_LAYOUTDATA_METHODS(MeasureBase)

protected:
    MeasureBase(const ElementType &type, Score *parent);
    MeasureBase(const MeasureBase &);
    MeasureBase(ElementType type, const MeasureBase &);

    Fraction len_{Fraction(0, 1)}; // actual length of measure

    loia::Vec<ItemId> el_; // Measure(/tick) relative -elements: with defined start time
                           // but outside the staff
private:
    friend struct MeasureBaseList;

    loia::u32 list_index_ = invalid_list_index;

    Fraction tick_ = Fraction(0, 1);
};

inline MeasureBase *to_measure_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_base());
    return static_cast<MeasureBase *>(e);
}

inline const MeasureBase *to_measure_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure_base());
    return static_cast<const MeasureBase *>(e);
}

struct MeasureBaseList {
    explicit MeasureBaseList(Score *owner = nullptr);

    inline MeasureBase *first() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(owner_, items_.front()); }

    inline MeasureBase *last() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(owner_, items_.back()); }

    inline DomHandleRange<MeasureBase> items() const noexcept { return DomHandleRange<MeasureBase>(owner_, items_.as_span()); }

    inline const loia::Vec<MeasureBaseId> &item_ids() const noexcept { return items_; }

    inline MeasureBase *at(loia::usize idx) const noexcept {
        return idx < items_.size() ? resolve_dom_handle(owner_, items_[idx]) : nullptr;
    }

    void clear();
    loia::Vec<MeasureBase *> take_all();
    void push_front(MeasureBase *m);
    void append(MeasureBase *m);
    void insert_before(MeasureBase *before, MeasureBase *m);
    void insert_before(MeasureBase *before, loia::Span<MeasureBase *const> chain);
    void remove(MeasureBase *m);
    void remove(MeasureBase *fm, MeasureBase *lm);

    inline int size() const { return static_cast<int>(items_.size()); }

    inline bool empty() const { return items_.empty(); }

    void sync_tick(loia::u32 idx, int tick);
    void update_tick_index();

    Measure *measure_by_tick(int tick) const;
    MeasureBase *first_measure_base_at_tick(int tick) const;

private:
    friend struct CheckpointAccess;
    void reindex_from(loia::usize start_idx);

    Score *owner_ = nullptr;
    loia::Vec<MeasureBaseId> items_;
    loia::Vec<int> ticks_;
};
} // namespace mu::engraving
