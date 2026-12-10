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

#include <loia/array.h>
#include <loia/assert.h>
#include <loia/fn.h>
#include <loia/io.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engravingitem.h"
#include "mscore.h"
#include "text.h"

namespace mu::engraving {
struct Factory;
struct System;
struct Text;
struct Measure;
struct RangeLock;

struct Score;
struct MeasureBase;

//---------------------------------------------------------
//   @@ Page
//   @P pagenumber int (read only)
//---------------------------------------------------------

struct Page final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::PAGE)

public:
    ~Page();

    inline void clear_dom_links_for_rollback() noexcept {
        header_texts_.fill(nullptr);
        footer_texts_.fill(nullptr);
        systems_.clear();
        EngravingItem::clear_dom_links_for_rollback();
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

    MeasureBase *first_measure_base() const;
    MeasureBase *last_measure_base() const;

    void append_system(System *s);

    inline page_idx_t page_number() const { return page_number_; }

    inline void set_page_number(page_idx_t n) { page_number_ = n; }

    int get_display_page_number() const;
    bool is_odd() const;
    double tm() const; // margins in pixel
    double bm() const;
    double lm() const;
    double rm() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    loia::Vec<EngravingItem *> items(const RectF &r);

    inline PointF page_pos_impl() const { return PointF(); } ///< position in page coordinates

    loia::Vec<EngravingItem *> elements() const; ///< list of visible elements
    RectF tbbox() const;                         // tight bounding box, excluding white space
    Fraction end_tick() const;
    Measure *first_measure() const;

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

    loia::Array<Text *, ::mu::engraving::max_headers> header_texts_{};
    loia::Array<Text *, ::mu::engraving::max_footers> footer_texts_{};
};

inline Page *to_page(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_page());
    return static_cast<Page *>(e);
}

inline const Page *to_page(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_page());
    return static_cast<const Page *>(e);
}
} // namespace mu::engraving
