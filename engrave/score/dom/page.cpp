module engrave.score.dom:impl_page;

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
import :text;
import :staff;
import :parts;
import :page_layout;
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

//---------------------------------------------------------
//   Page
//---------------------------------------------------------

Page::Page(Score *parent) : EngravingItem(ElementType::PAGE, parent) {}

void Page::set_ownership_parent(Score *score) { EngravingItem::set_ownership_parent(score); }

EngravingItem *Page::layout_parent_impl() const {
    // A page is the top of the visual hierarchy: it is not laid out inside anything.
    return nullptr;
}

Page::~Page() {
    engrave::base::delete_all(header_texts_);
    engrave::base::delete_all(footer_texts_);
    for (System *s : systems_) {
        if (s->page() == this) {
            s->set_page(nullptr);
        }
    }
}

const MeasureBase *Page::first_measure_base() const {
    if (systems_.empty()) {
        return nullptr;
    }
    System *first_sys = systems_.front();
    return first_sys ? first_sys->first() : nullptr;
}

const MeasureBase *Page::last_measure_base() const {
    if (systems_.empty()) {
        return nullptr;
    }
    System *last_sys = systems_.back();
    return last_sys ? last_sys->last() : nullptr;
}

//---------------------------------------------------------
//   items
//---------------------------------------------------------

loia::Vec<const EngravingItem *> Page::items(const RectF &rect) const {
    loia::Vec<const EngravingItem *> result;
    loia::HashSet<const EngravingItem *> seen;
    scan_elements([&](const EngravingItem *item) {
        if (item->collect_for_drawing() && item->page_bounding_rect().intersects(rect) && seen.insert(item).second) {
            result.push_back(item);
        }
    });
    return result;
}

//---------------------------------------------------------
//   appendSystem
//---------------------------------------------------------

void Page::append_system(System *s) {
    s->set_page(this);
    systems_.push_back(s);
}

//---------------------------------------------------------
//   scanElements
//---------------------------------------------------------

static void scan_page_elements(const Page &page, loia::FnRef<void(const EngravingItem *)> func) {
    for (const System *s : page.systems()) {
        for (const MeasureBase *m : s->measures()) {
            m->scan_elements(func);
        }
        s->scan_elements(func);
    }

    func(&page);

    for (int i = 0; i < ::engrave::score::max_headers; i++) {
        if (const Text *t = page.header_text(i)) {
            func(t);
        }
    }
    for (int i = 0; i < ::engrave::score::max_footers; i++) {
        if (const Text *t = page.footer_text(i)) {
            func(t);
        }
    }
}

void Page::scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const { scan_page_elements(*this, func); }

//---------------------------------------------------------
//   getDisplayPageNumber
//---------------------------------------------------------

int Page::get_display_page_number() const { return static_cast<int>(page_number_) + 1 + score()->page_number_offset(); }

//---------------------------------------------------------
//   isOdd
//---------------------------------------------------------

bool Page::is_odd() const { return get_display_page_number() & 1; }

//---------------------------------------------------------
//   elements
//---------------------------------------------------------

loia::Vec<const EngravingItem *> Page::elements() const {
    loia::Vec<const EngravingItem *> result;
    scan_page_elements(*this, [&](const EngravingItem *item) {
        if (item != this && item->visible()) result.push_back(item);
    });
    return result;
}

//---------------------------------------------------------
//   tm
//---------------------------------------------------------

double Page::tm() const {
    return ((!style().style_b(Sid::PAGE_TWOSIDED) || is_odd()) ? style().style_d(Sid::PAGE_ODD_TOP_MARGIN) :
                                                                 style().style_d(Sid::PAGE_EVEN_TOP_MARGIN)) *
           ::engrave::score::dpi;
}

//---------------------------------------------------------
//   bm
//---------------------------------------------------------

double Page::bm() const {
    return ((!style().style_b(Sid::PAGE_TWOSIDED) || is_odd()) ? style().style_d(Sid::PAGE_ODD_BOTTOM_MARGIN) :
                                                                 style().style_d(Sid::PAGE_EVEN_BOTTOM_MARGIN)) *
           ::engrave::score::dpi;
}

//---------------------------------------------------------
//   lm
//---------------------------------------------------------

double Page::lm() const {
    return ((!style().style_b(Sid::PAGE_TWOSIDED) || is_odd()) ? style().style_d(Sid::PAGE_ODD_LEFT_MARGIN) :
                                                                 style().style_d(Sid::PAGE_EVEN_LEFT_MARGIN)) *
           ::engrave::score::dpi;
}

//---------------------------------------------------------
//   rm
//---------------------------------------------------------

double Page::rm() const {
    return (style().style_d(Sid::PAGE_WIDTH) - style().style_d(Sid::PAGE_PRINTABLE_WIDTH)) * ::engrave::score::dpi - lm();
}

//---------------------------------------------------------
//   tbbox
//    calculates and returns smallest rectangle containing all (visible) page elements
//---------------------------------------------------------

RectF Page::tbbox() const {
    double x1 = width();
    double x2 = 0.0;
    double y1 = height();
    double y2 = 0.0;
    for (const EngravingItem *e : elements()) {
        if (e == this || !e->is_printable()) {
            continue;
        }
        RectF ebbox = e->page_bounding_rect();
        if (ebbox.left() < x1) {
            x1 = ebbox.left();
        }
        if (ebbox.right() > x2) {
            x2 = ebbox.right();
        }
        if (ebbox.top() < y1) {
            y1 = ebbox.top();
        }
        if (ebbox.bottom() > y2) {
            y2 = ebbox.bottom();
        }
    }
    if (x1 < x2 && y1 < y2) {
        return RectF(x1, y1, x2 - x1, y2 - y1);
    } else {
        return page_bounding_rect();
    }
}

//---------------------------------------------------------
//   endTick
//---------------------------------------------------------

Fraction Page::end_tick() const { return systems_.empty() ? Fraction(-1, 1) : systems_.back()->measures().back()->end_tick(); }

const Measure *Page::first_measure() const {
    for (System *s : systems_) {
        if (const Measure *m = s->first_measure()) {
            return m;
        }
    }

    return nullptr;
}

const RangeLock *Page::page_lock() const {
    const MeasureBase *first_measure = first_measure_base();
    return first_measure ? first_measure->page_lock() : nullptr;
}
