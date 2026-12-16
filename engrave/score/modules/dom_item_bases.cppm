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

export module engrave.score.dom:item_bases;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :object;

export namespace engrave::score {
//---------------------------------------------------------
//   @@ BSymbol
///    base class for Symbol and Image
//---------------------------------------------------------

struct BSymbol : EngravingItem {
    friend struct TxTraits<BSymbol>;
protected:
    BSymbol(BSymbol &&) noexcept = default;
public:

public:
    ~BSymbol();

    inline void clear_dom_links_for_tx() noexcept {
        leafs_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    BSymbol &operator=(const BSymbol &) = delete;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline Align align() const { return align_; }

    inline void set_align(Align a) {
        before_write();
        align_ = a;
    }

    inline DomHandleRange<EngravingItem> leafs() const noexcept { return DomHandleRange<EngravingItem>(score_, leafs_.as_span()); }

    inline const loia::Vec<ItemId> &leaf_ids() const noexcept { return leafs_; }

    PointF page_pos_impl() const;
    PointF canvas_pos_impl() const;

protected:
    BSymbol(const ElementType &type, EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    BSymbol(const BSymbol &);
    BSymbol(ElementType type, const BSymbol &);

private:

    loia::Vec<ItemId> leafs_;
    Align align_ = {AlignH::LEFT, AlignV::BASELINE};
};

inline BSymbol *to_b_symbol(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_b_symbol());
    return static_cast<BSymbol *>(e);
}

inline const BSymbol *to_b_symbol(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_b_symbol());
    return static_cast<const BSymbol *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ Symbol
///    Symbol constructed from builtin symbol.
//
//   @P symbol       string       the SMuFL name of the symbol
//---------------------------------------------------------

struct Symbol : BSymbol {
    friend struct TxTraits<Symbol>;
protected:
    Symbol(Symbol &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::SYMBOL)

public:
    Symbol(const ElementType &type, EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    Symbol(EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    Symbol(const Symbol &);

    Symbol &operator=(const Symbol &) = delete;

    void set_sym(SymId s, EngravingFont *sf = nullptr);

    inline void set_score_font(EngravingFont *font) {
        before_write();
        score_font_ = font;
    }

    inline void set_symbols_size(double size) {
        before_write();
        symbols_size_ = size;
    }

    inline void set_sym_angle(double angle) {
        before_write();
        sym_angle_ = angle;
    }

    inline SymId sym() const { return sym_; }

    inline EngravingFont *score_font() const { return score_font_; }

    inline double symbols_size() const { return symbols_size_; }

    inline double sym_angle() const { return sym_angle_; }

    loia::StrView sym_name() const;

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline double base_line_impl() const { return 0.0; }

    inline Segment *segment() const { return is_system_divider() ? nullptr : (Segment *) ownership_parent(); }

    void reset_impl();

protected:
    Symbol(ElementType type, const Symbol &);

    SymId sym_ = SymId::NO_SYM;
    EngravingFont *score_font_ = nullptr;
    double symbols_size_ = 1.0;
    double sym_angle_ = 0.0;
};

inline Symbol *to_symbol(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_symbol());
    return static_cast<Symbol *>(e);
}

inline const Symbol *to_symbol(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_symbol());
    return static_cast<const Symbol *>(e);
}

//---------------------------------------------------------
//   @@ FSymbol
///    Symbol constructed from a font glyph (i.e. a text character or emoji).
//---------------------------------------------------------

struct FSymbol final : BSymbol {
    friend struct TxTraits<FSymbol>;
private:
    FSymbol(FSymbol &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::FSYMBOL)

public:
    FSymbol(DummyParentOr<EngravingItem> parent);
    FSymbol(const FSymbol &);

    loia::String to_string() const;

    inline double base_line_impl() const { return 0.0; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline const engrave::base::draw::Font &font() const { return font_; }

    inline char32_t code() const { return code_; }

    void set_font(const engrave::base::draw::Font &f);

    inline void set_code(char32_t val) {
        before_write();
        code_ = val;
    }

private:
    engrave::base::draw::Font font_;
    char32_t code_ = 0; // character code point (Unicode)
};

inline FSymbol *to_f_symbol(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_symbol());
    return static_cast<FSymbol *>(e);
}

inline const FSymbol *to_f_symbol(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_symbol());
    return static_cast<const FSymbol *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ DurationElement
///    Virtual base class for Chord, Rest and Tuplet.
//
//   @P duration       Fraction  duration (as written)
//   @P globalDuration Fraction  played duration
//---------------------------------------------------------

struct DurationElement : EngravingItem {
    friend struct TxTraits<DurationElement>;
protected:
    DurationElement(DurationElement &&) noexcept = default;
public:

public:
    ~DurationElement();

    inline void clear_dom_links_for_tx() noexcept {
        tuplet_ = {};
        EngravingItem::clear_dom_links_for_tx();
    }

    Measure *measure() const;

    void read_add_tuplet(Tuplet *t);

    void set_tuplet(Tuplet *t);

    Tuplet *tuplet() const;

    inline TupletId tuplet_id() const noexcept { return tuplet_; }

    Tuplet *top_tuplet() const;

    const Beam *beam() const;

    Fraction actual_ticks_at(const Fraction &tick) const;
    Fraction actual_ticks() const;

    inline Fraction end_tick() const { return tick() + actual_ticks(); }

    inline Fraction raw_ticks() const { return duration_; }

    // Length expressed as a fraction of a whole note
    inline Fraction ticks() const {
        if (is_measure_repeat()) {
            return measure_repeat_ticks();
        }
        return duration_;
    }

    Fraction global_ticks() const;
    float time_stretch_factor() const;

    inline void set_ticks(const Fraction &f) {
        before_write();
        record_rhythm_write(*this);
        duration_ = f;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

protected:
    DurationElement(const ElementType &type, EngravingObject *parent = nullptr, ElementFlags = ElementFlag::ON_STAFF);
    DurationElement(const DurationElement &e, bool link = false);
    DurationElement(ElementType type, const DurationElement &e, bool link = false);

private:
    Fraction measure_repeat_ticks() const;

    Fraction duration_;
    TupletId tuplet_{};
};

inline DurationElement *to_duration_element(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_duration_element());
    return static_cast<DurationElement *>(e);
}

inline const DurationElement *to_duration_element(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_duration_element());
    return static_cast<const DurationElement *>(e);
}
} // namespace engrave::score

/**
 \file
 Definition of MeasureBase class.
*/

export namespace engrave::score {

enum struct Repeat : char { NONE = 0, END = 1, START = 2, MEASURE = 4, JUMP = 8 };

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
    friend struct TxTraits<MeasureBase>;
protected:
    MeasureBase(MeasureBase &&) noexcept = default;
public:


public:

    ~MeasureBase();

    //! The system this measure is currently laid out on; null if not placed.
    inline System *system() const { return ldata()->system; }

    inline void set_system(System *s) {
        if (s || has_layout_data()) mutldata()->system = s;
    }

    inline void set_system(System *s, rendering::score::LayoutDataStore &store) const {
        if (s || store.find(*this)) store.mut_data(*this)->system = s;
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

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void set_score_impl(Score *s);

    static constexpr loia::u32 invalid_list_index = ~loia::u32{0};

    inline loia::u32 list_index() const noexcept { return list_index_; }

    MeasureBase *next() const;

    MeasureBase *next_mm() const;

    MeasureBase *prev() const;

    MeasureBase *prev_mm() const;

    MeasureBase *top();
    const MeasureBase *top() const;

    MeasureBase *get_in_score(Score *score, bool use_next_measure_fallback = false);

    Measure *next_measure() const;
    Measure *prev_measure() const;
    Measure *next_measure_mm() const;
    Measure *prev_measure_mm() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score_, el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    void add_layout_element(EngravingItem *e);
    bool remove_layout_element(EngravingItem *e);

    const MeasureBase *mb_with_preceding_section_break() const;
    LayoutBreak *section_break_element() const;

    void sync_break_flags(bool section_changed = false);
    // Change elements through undo so every intermediate flag state follows el().
    void change_break(bool v, LayoutBreakType type);
    void move_break(MeasureBase &to, LayoutBreakType type);

    inline void change_no_break(bool v) {
        before_write();
        change_break(v, LayoutBreakType::NOBREAK);
    }

    void cleanup_layout_breaks(bool undo);

    void move_ticks(const Fraction &diff);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    Fraction tick_impl() const;
    void set_tick(const Fraction &f);

    inline Fraction ticks() const { return len_; }

    inline void set_ticks(const Fraction &f) {
        before_write();
        record_rhythm_write(*this);
        if (!len_.identical(f)) record_timeline_write(*this);
        len_ = f;
    }

    inline Fraction end_tick() const { return tick_ + len_; }

    void trigger_layout_impl();

    double pause() const;

    void clear_elements();
    ElementList take_elements();

    inline bool line_break() const { return flag(ElementFlag::LINE_BREAK); }

    inline void set_line_break(bool v) {
        before_write();
        if (line_break() != v) record_timeline_write(*this);
        set_flag(ElementFlag::LINE_BREAK, v);
    }

    inline bool page_break() const { return flag(ElementFlag::PAGE_BREAK); }

    inline void set_page_break(bool v) {
        before_write();
        if (page_break() != v) record_timeline_write(*this);
        set_flag(ElementFlag::PAGE_BREAK, v);
    }

    inline bool section_break() const { return flag(ElementFlag::SECTION_BREAK); }

    inline void set_section_break(bool v) {
        before_write();
        if (section_break() != v) record_timeline_write(*this);
        set_flag(ElementFlag::SECTION_BREAK, v);
    }

    inline bool no_break() const { return flag(ElementFlag::NO_BREAK); }

    inline void set_no_break(bool v) {
        before_write();
        if (no_break() != v) record_timeline_write(*this);
        set_flag(ElementFlag::NO_BREAK, v);
    }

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

    inline void clear_dom_links_for_tx() noexcept {
        el_.clear();
        EngravingItem::clear_dom_links_for_tx();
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

// Borrowed, half-open interval of storage indices. A null lookup skips the
// slot. Resolve the handle only once, even when filtering or iterating backwards.
// Structural changes to the underlying list invalidate the view.
template <typename Lookup>
struct IndexedView {
    Lookup lookup;
    loia::usize start;
    loia::usize stop;
    bool reverse = false;

    using Pointer = loia::invoke_result_t<Lookup, loia::usize>;

    struct Iterator {
        Lookup lookup;
        loia::usize start;
        loia::usize stop;
        bool reverse;
        Pointer current = nullptr;

        inline Iterator &operator++() {
            while (start < stop) {
                current = lookup(reverse ? --stop : start++);
                if (current) return *this;
            }
            current = nullptr;
            return *this;
        }

        inline Pointer operator*() const noexcept { return current; }

        inline bool operator!=(decltype(nullptr)) const noexcept { return current != nullptr; }
    };

    inline Iterator begin() const {
        Iterator it{lookup, start, stop, reverse};
        ++it;
        return it;
    }

    inline auto end() const noexcept { return nullptr; }

    inline Pointer first() const { return begin().current; }

    inline Pointer last() const { return reversed().first(); }

    inline bool empty() const { return !first(); }

    inline IndexedView reversed() const { return {lookup, start, stop, !reverse}; }

    inline IndexedView from(loia::usize index) const { return {lookup, loia::max(start, index), stop, reverse}; }

    inline IndexedView until(loia::usize index) const { return {lookup, start, loia::min(stop, index), reverse}; }

    inline loia::Vec<Pointer> to_vec() const {
        loia::Vec<Pointer> result;
        for (auto *p : *this) result.push_back(p);
        return result;
    }

    template <typename Predicate>
    inline auto where(Predicate accept) const {
        return ::engrave::score::IndexedView{[get = lookup, accept](loia::usize i) -> Pointer {
                                                 auto *value = get(i);
                                                 return value && accept(*value) ? value : nullptr;
                                             },
                                             start, stop, reverse};
    }
};

struct MeasureBaseList {
    explicit MeasureBaseList(Score *owner = nullptr);

    inline MeasureBase *first() noexcept { return items_.empty() ? nullptr : resolve_dom_handle(owner_, items_.front()); }

    inline const MeasureBase *first() const noexcept {
        return items_.empty() ? nullptr : resolve_dom_handle(static_cast<const Score *>(owner_), items_.front());
    }

    inline MeasureBase *last() noexcept { return items_.empty() ? nullptr : resolve_dom_handle(owner_, items_.back()); }

    inline const MeasureBase *last() const noexcept {
        return items_.empty() ? nullptr : resolve_dom_handle(static_cast<const Score *>(owner_), items_.back());
    }

    inline DomHandleRange<MeasureBase> items() noexcept { return DomHandleRange<MeasureBase>(owner_, items_.as_span()); }

    inline DomHandleRange<const MeasureBase> items() const noexcept {
        return DomHandleRange<const MeasureBase>(static_cast<const Score *>(owner_), items_.as_span());
    }

private:
    friend struct Score;
    friend struct MeasureBase;

    template <typename T>
    inline auto view() noexcept {
        return IndexedView{[score = owner_, ids = items_.as_span()](loia::usize i) -> T * {
                               const auto id = ids[i];
                               if constexpr (loia::is_same_v<loia::remove_cv_t<T>, Measure>) {
                                   if (id.type() != ElementType::MEASURE) return nullptr;
                                   return resolve_dom_handle(score, MeasureId{id.id});
                               } else {
                                   return resolve_dom_handle(score, id);
                               }
                           },
                           0u, items_.size()};
    }

    template <typename T>
        requires loia::is_const_v<T>
    inline auto view() const noexcept {
        return IndexedView{[score = static_cast<const Score *>(owner_), ids = items_.as_span()](loia::usize i) -> T * {
                               const auto id = ids[i];
                               if constexpr (loia::is_same_v<loia::remove_cv_t<T>, Measure>) {
                                   if (id.type() != ElementType::MEASURE) return nullptr;
                                   return resolve_dom_handle(score, MeasureId{id.id});
                               } else {
                                   return resolve_dom_handle(score, id);
                               }
                           },
                           0u, items_.size()};
    }

public:
    inline auto measures_view() noexcept { return view<Measure>(); }

    inline auto measures_view() const noexcept { return view<const Measure>(); }

    inline auto measure_bases_view() noexcept { return view<MeasureBase>(); }

    inline auto measure_bases_view() const noexcept { return view<const MeasureBase>(); }

    inline const loia::Vec<MeasureBaseId> &item_ids() const noexcept { return items_; }

    inline MeasureBase *at(loia::usize idx) noexcept { return idx < items_.size() ? resolve_dom_handle(owner_, items_[idx]) : nullptr; }

    inline const MeasureBase *at(loia::usize idx) const noexcept {
        return idx < items_.size() ? resolve_dom_handle(static_cast<const Score *>(owner_), items_[idx]) : nullptr;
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

    Measure *measure_by_tick(int tick);
    const Measure *measure_by_tick(int tick) const;
    MeasureBase *first_measure_base_at_tick(int tick);
    const MeasureBase *first_measure_base_at_tick(int tick) const;

private:
    friend struct TxAccess;
    void before_splice(loia::usize pos, loia::usize remove, loia::usize insert);
    void reindex_from(loia::usize start_idx);

    Score *owner_ = nullptr;
    loia::Vec<MeasureBaseId> items_;
    loia::Vec<int> ticks_;
};
} // namespace engrave::score

export namespace engrave::score {

constexpr ElementType spanner_segment_type(ElementType spanner_type) noexcept {
    switch (spanner_type) {
        case ElementType::SLUR: return ElementType::SLUR_SEGMENT;
        case ElementType::TIE: return ElementType::TIE_SEGMENT;
        case ElementType::LAISSEZ_VIB: return ElementType::LAISSEZ_VIB_SEGMENT;
        case ElementType::PARTIAL_TIE: return ElementType::PARTIAL_TIE_SEGMENT;
        case ElementType::HAMMER_ON_PULL_OFF: return ElementType::HAMMER_ON_PULL_OFF_SEGMENT;
        case ElementType::TAPPING_HALF_SLUR: return ElementType::TAPPING_HALF_SLUR_SEGMENT;
        case ElementType::LYRICSLINE: return ElementType::LYRICSLINE_SEGMENT;
        case ElementType::PARTIAL_LYRICSLINE: return ElementType::PARTIAL_LYRICSLINE_SEGMENT;
        case ElementType::TRILL: return ElementType::TRILL_SEGMENT;
        case ElementType::GLISSANDO: return ElementType::GLISSANDO_SEGMENT;
        case ElementType::VIBRATO: return ElementType::VIBRATO_SEGMENT;
        case ElementType::GUITAR_BEND: return ElementType::GUITAR_BEND_SEGMENT;
        case ElementType::GUITAR_BEND_HOLD: return ElementType::GUITAR_BEND_HOLD_SEGMENT;
        case ElementType::HAIRPIN: return ElementType::HAIRPIN_SEGMENT;
        case ElementType::LET_RING: return ElementType::LET_RING_SEGMENT;
        case ElementType::GRADUAL_TEMPO_CHANGE: return ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT;
        case ElementType::TEXTLINE: return ElementType::TEXTLINE_SEGMENT;
        case ElementType::OTTAVA: return ElementType::OTTAVA_SEGMENT;
        case ElementType::PALM_MUTE: return ElementType::PALM_MUTE_SEGMENT;
        case ElementType::PICK_SCRAPE: return ElementType::PICK_SCRAPE_SEGMENT;
        case ElementType::WHAMMY_BAR: return ElementType::WHAMMY_BAR_SEGMENT;
        case ElementType::RASGUEADO: return ElementType::RASGUEADO_SEGMENT;
        case ElementType::HARMONIC_MARK: return ElementType::HARMONIC_MARK_SEGMENT;
        case ElementType::PEDAL: return ElementType::PEDAL_SEGMENT;
        case ElementType::VOLTA: return ElementType::VOLTA_SEGMENT;
        case ElementType::NOTELINE: return ElementType::NOTELINE_SEGMENT;
        default: return ElementType::INVALID;
    }
}

Sid spanner_segment_min_distance_sid(ElementType segment_type, bool system_flag) noexcept;

///   Base class for slurs, ties, lines etc.

struct Spanner : EngravingItem {
    friend struct TxTraits<Spanner>;
protected:
    Spanner(Spanner &&) noexcept = default;
public:

public:
    AuthoredOverrideTable authored_overrides;

    struct LayoutData : EngravingItem::LayoutData {};
    DECLARE_LAYOUTDATA_METHODS(Spanner)

    enum struct Anchor : unsigned char { SEGMENT, MEASURE, CHORDREST, NOTE };

    ~Spanner();

    inline void clear_dom_links_for_tx() noexcept {
        start_element_ = {};
        end_element_ = {};
        EngravingItem::clear_dom_links_for_tx();
    }

    double mag_impl() const;

    void set_score_impl(Score *s);

    inline Fraction tick_impl() const { return tick_; }

    inline Fraction tick2() const { return tick_ + ticks_; }

    inline Fraction ticks() const { return ticks_; }

    void set_tick(const Fraction &);
    void apply_start_tick(Fraction tick);
    void apply_span(Fraction length);
    void set_tick2(const Fraction &);
    void set_ticks(const Fraction &);

    bool is_voice_specific() const;
    track_idx_t track2() const;
    void set_track2(track_idx_t v);
    track_idx_t effective_track2() const;
    bool can_be_cross_staff() const;

    inline bool play_spanner() const { return play_spanner_; }

    void set_play_spanner(bool p);

    inline Anchor anchor() const { return static_cast<Anchor>(element_type_traits(type()).spanner_anchor); }

    loia::usize nsegments() const;

    inline bool segments_empty() const { return nsegments() == 0; }

    void erase_spanner_segments();
    void erase_spanner_segments(rendering::score::LayoutDataStore &store) const;
    void erase_detached_segments();
    void erase_detached_segments(rendering::score::LayoutDataStore &store) const;
    void detach_all_segments();
    bool either_end_visible() const;

    void trigger_layout_impl();
    void removed_impl();

    inline void scan_elements_impl(loia::FnRef<void(const EngravingItem *)>) const {}

    bool remove_spanner_back();
    void remove_unmanaged();
    void remove_unmanaged_impl();
    void insert_time_unmanaged(const Fraction &tick, const Fraction &len);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid property_id) const;

    void compute_start_element();
    void compute_start_element_impl();
    void compute_end_element();
    void do_compute_end_element_impl();

    static Note *end_element_from_spanner(Spanner *sp, EngravingItem *new_start);
    static Note *start_element_from_spanner(Spanner *sp, EngravingItem *new_end);
    void set_note_span(Note *start_note, Note *end_note);

    inline EngravingItem *start_element() const noexcept { return resolve_dom_handle(score_, start_element_); }

    inline EngravingItem *end_element() const noexcept { return resolve_dom_handle(score_, end_element_); }

    inline ItemId start_element_id() const noexcept { return start_element_; }

    inline ItemId end_element_id() const noexcept { return end_element_; }

    Measure *start_measure() const;
    Measure *end_measure() const;

    Measure *find_start_measure() const;
    Measure *find_end_measure() const;

    void set_start_element(EngravingItem *e);
    void set_end_element(EngravingItem *e);
    void set_end_element_impl(EngravingItem *e);

    ChordRest *start_cr();
    ChordRest *end_cr();
    const ChordRest *start_cr() const;
    const ChordRest *end_cr() const;

    Chord *start_chord();
    Chord *end_chord();
    const Chord *start_chord() const;
    const Chord *end_chord() const;

    ChordRest *find_start_cr() const;
    ChordRest *find_end_cr() const;

    Chord *find_start_chord() const;
    Chord *find_end_chord() const;

    Segment *start_segment() const;
    Segment *end_segment() const;

    bool element_applies_to_track_impl(const track_idx_t ref_track) const;

    void set_visible_impl(bool f);
    void set_autoplace_impl(bool f);
    void set_color_impl(const Color &col);
    void set_z_impl(int val);

    using EngravingObject::change_property;

protected:

    Spanner(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    Spanner(const Spanner &);
    Spanner(ElementType type, const Spanner &);

    void do_compute_start_element();
    void do_compute_end_element();

    inline bool is_in_spanner_map() const { return element_type_traits(type()).is_in_spanner_map; }

private:
    void replace_endpoints(const Fraction &start, const Fraction &duration);
    void reset_segment_overrides(PropertyGroup group);

    ItemId start_element_{};
    ItemId end_element_{};

    bool play_spanner_ = true;

    Fraction tick_ = Fraction(-1, 1);
    Fraction ticks_ = Fraction(0, 1);
    track_idx_t track2_ = engrave::base::nidx;
};

inline Spanner *to_spanner(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spanner());
    return static_cast<Spanner *>(e);
}

inline const Spanner *to_spanner(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spanner());
    return static_cast<const Spanner *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

inline constexpr double subscript_size = 0.6;
inline constexpr double subscript_offset = 0.5;    // of x-height
inline constexpr double superscript_offset = -0.9; // of x-height

enum struct FrameType : char { NO_FRAME, RECTANGLE, CIRCLE };

enum struct VerticalAlignment : signed char { ALIGN_UNDEFINED = -1, ALIGN_NORMAL, ALIGN_SUPER_SCRIPT, ALIGN_SUB_SCRIPT };

enum struct FormatId : char { BOLD, ITALIC, UNDERLINE, STRIKE, VALIGN, FONT_SIZE, FONT_FAMILY };

using FormatValue = loia::Variant<loia::Monostate, bool, int, double, loia::String>;

struct CharFormat {
    CharFormat() = default;
    CharFormat(const CharFormat &) = default;
    CharFormat &operator=(const CharFormat &) = default;
    CharFormat(CharFormat &&) noexcept = default;
    CharFormat &operator=(CharFormat &&) noexcept = default;

    bool operator==(const CharFormat &cf) const;

    inline FontStyle style() const { return style_; }

    inline Color text_color() const { return has_color_ ? Color(red_, green_, blue_, alpha_) : Color(); }

    inline void set_text_color(const Color &value) {
        has_color_ = value.is_valid();
        red_ = value.red();
        green_ = value.green();
        blue_ = value.blue();
        alpha_ = value.alpha();
    }

    inline void set_style(FontStyle s) { style_ = s; }

    inline bool bold() const { return style_ & FontStyle::BOLD; }

    inline bool italic() const { return style_ & FontStyle::ITALIC; }

    inline bool underline() const { return style_ & FontStyle::UNDERLINE; }

    inline bool strike() const { return style_ & FontStyle::STRIKE; }

    inline void set_bold(bool val) { style_ = val ? style_ + FontStyle::BOLD : style_ - FontStyle::BOLD; }

    inline void set_italic(bool val) { style_ = val ? style_ + FontStyle::ITALIC : style_ - FontStyle::ITALIC; }

    inline void set_underline(bool val) { style_ = val ? style_ + FontStyle::UNDERLINE : style_ - FontStyle::UNDERLINE; }

    inline void set_strike(bool val) { style_ = val ? style_ + FontStyle::STRIKE : style_ - FontStyle::STRIKE; }

    inline VerticalAlignment valign() const { return valign_; }

    inline double font_size() const { return font_size_; }

    inline const loia::String &font_family() const { return font_family_; }

    inline void set_valign(VerticalAlignment val) { valign_ = val; }

    inline void set_font_size(double val) { font_size_ = val; }

    inline void set_font_family(const loia::String &val) { font_family_ = val; }

    FormatValue format_value(FormatId) const;
    void set_format_value(FormatId, const FormatValue &val);

private:

    FontStyle style_ = FontStyle::NORMAL;
    VerticalAlignment valign_ = VerticalAlignment::ALIGN_NORMAL;
    bool has_color_ = false;
    loia::u8 red_ = 0, green_ = 0, blue_ = 0, alpha_ = 0;
    double font_size_ = 12.0;
    loia::String font_family_;
};

struct TextFragment {

public:
    CharFormat format;
    PointF pos; // y is relative to TextBlock->y()
    loia::String text;

    TextFragment() = default;
    TextFragment(const loia::String &s);
    TextFragment(const CharFormat &format, const loia::String &s);
    TextFragment(const TextFragment &) = default;
    TextFragment &operator=(const TextFragment &) = default;
    TextFragment(TextFragment &&) noexcept = default;
    TextFragment &operator=(TextFragment &&) noexcept = default;

    bool operator==(const TextFragment &f) const noexcept;

    TextFragment split(int column);
    engrave::base::draw::Font font(const TextBase *) const;
    engrave::base::draw::Font font(const ValueTextFontParams &params) const;
    double calculated_font_size(const TextBase *) const;
    double calculated_font_size(const ValueTextFontParams &params) const;
    int columns() const;
    void change_format(FormatId id, const FormatValue &data);

private:
    void resolve_fallback(engrave::base::draw::Font::Type font_type, const engrave::base::draw::FontMetrics &fm,
                          loia::String &family) const;
};

using TextFragments = loia::SmallVec<TextFragment, 1>;

//    represents a block of formatted text

struct TextBlock {
    TextBlock() = default;

    inline bool operator==(const TextBlock &x) const noexcept { return fragments_ == x.fragments_; }

    inline const TextFragments &fragments() const { return fragments_; }

    inline TextFragments &fragments() { return fragments_; }

    inline const Shape &shape() const { return shape_; }

    inline Shape &shape() { return shape_; }

    inline RectF bounding_rect() const { return shape_.bbox(); }

    loia::usize columns() const;
    void insert(loia::usize column, const CharFormat &format, const loia::String &s);
    void append(const CharFormat &format, const loia::String &s);
    void insert_empty_fragment_if_needed(const CharFormat &format);
    void remove_empty_fragment();

    double xpos(loia::usize col, const TextBase *) const;
    const TextFragment *fragment(int col) const;
    TextFragments::iterator fragment(int column, int *rcol, int *ridx);

    inline double y() const { return y_; }

    inline void set_y(double val) { y_ = val; }

    inline double line_spacing() const { return line_spacing_; }

    inline void set_line_spacing(double val) { line_spacing_ = val; }

    inline bool eol() const { return eol_; }

    inline void set_eol(bool val) { eol_ = val; }

    void change_format(FormatId, const FormatValue &val, int start, int n);

private:
    TextFragments fragments_;
    double y_ = 0.0;
    double line_spacing_ = 0.0;
    Shape shape_;
    bool eol_ = false;
};

struct PlainText {
    loia::StrView value;
};

struct RichText {
    loia::StrView value;
};

loia::String rich_to_plain(loia::StrView rich, const Score *score = nullptr);

// A style transition is relative to the item's base format. Keeping it separate
// from glyph runs preserves empty spans and explicit resets of inherited styles.
struct TextRunStyle {
    FontStyle enabled = FontStyle::NORMAL;
    FontStyle specified = FontStyle::NORMAL;
    VerticalAlignment script = VerticalAlignment::ALIGN_UNDEFINED;
    loia::Optional<Color> color;
    loia::Optional<double> size;
    loia::Optional<loia::String> face;
    bool operator==(const TextRunStyle &) const = default;
    CharFormat resolve(const CharFormat &base) const;
};

enum struct TextRunKind : loia::u8 { TEXT, SYMBOL, BREAK, FORMAT, OPAQUE };

struct TextRun {
    loia::String text;
    SymId symbol = SymId::NO_SYM;
    TextRunKind kind = TextRunKind::TEXT;
    loia::u32 style = 0; // zero inherits the base format
    bool operator==(const TextRun &) const = default;
};

struct StyledText {
    StyledText() = default;
    explicit StyledText(loia::StrView plain);
    StyledText(const StyledText &);
    StyledText(StyledText &&) noexcept = default;
    StyledText &operator=(const StyledText &);
    StyledText &operator=(StyledText &&) noexcept = default;

    inline bool is_plain() const { return !rich_; }

    inline bool empty() const { return !rich_ && plain_.empty(); }

    inline loia::StrView plain_view() const { return plain_.view(); }

    inline loia::Span<const TextRun> runs() const {
        if (!rich_) return {};
        return (*rich_)->runs.as_span();
    }

    const TextRunStyle &style(const TextRun &) const;
    void append_text(loia::StrView);
    void append_symbol(SymId);
    void replace_with_symbols(loia::usize run, loia::usize start, loia::usize count, loia::Span<const SymId> symbols);
    void append(const StyledText &);
    bool operator==(const StyledText &) const;
    loia::String plain_text(const Score *, bool source_only = false) const;
    loia::usize size_hint() const;
    void create_blocks(const Score *, const CharFormat &, loia::Vec<TextBlock> &, bool source_only = false) const;

private:
    // Only exceptional spellings (e.g. numeric references) need lexical data.
    struct Spelling {
        loia::usize run;
        loia::String source;
        bool operator==(const Spelling &) const = default;
    };

    struct RichData {
        loia::Vec<TextRun> runs;
        loia::Vec<TextRunStyle> styles;
        loia::Vec<Spelling> spellings;
        bool operator==(const RichData &) const = default;
    };

    loia::String plain_;
    loia::Optional<loia::Box<RichData>> rich_;
    RichData &promote();
    void push(TextRun);
    friend struct TextBase;
    friend StyledText parse_rich_text_xml(loia::StrView);
    friend loia::String serialize_rich_text_xml(const StyledText &);
};

StyledText parse_rich_text_xml(loia::StrView);
loia::String serialize_rich_text_xml(const StyledText &);

struct TextBase : EngravingItem {
    friend struct TxTraits<TextBase>;
protected:
    TextBase(TextBase &&) noexcept = default;

private:

    M_PROPERTY2(bool, is_text_linked_to_master, set_text_linked_to_master, true)

public:

    ~TextBase();

    Text &operator=(const Text &) = delete;

    inline Align align() const { return align_; }

    inline void set_align(Align a) {
        before_write();
        align_ = a;
    }

    inline AlignH position() const { return position_; }

    inline void set_position(AlignH val) {
        before_write();
        position_ = val;
    }

    static inline loia::String plain_to_xml_text(loia::StrView s) { return engrave::base::text_ops::xml_escape(s); }

    void set_plain_text(PlainText text);
    void set_plain_text_impl(PlainText text);

    inline void set_plain_text(const loia::String &t) {
        before_write();
        set_plain_text(PlainText{t.view()});
    }

    engrave::Result<void> set_rich_text(RichText text);

    void set_xml_text(const loia::String &);

    inline void set_xml_text(const char *str) {
        before_write();
        set_xml_text(engrave::base::text_ops::from_utf8(str));
    }

    void check_custom_formatting();

    inline const StyledText &styled_text() const { return text_; }

    void set_styled_text(StyledText);

    inline loia::String xml_text() const { return serialize_rich_text_xml(text_); }

    loia::String plain_text() const;

    double line_spacing() const;
    double line_height() const;
    double base_line_impl() const;

    inline bool empty() const { return text_.empty(); }

    inline void clear() {
        before_write();
        set_styled_text({});
    }

    FontStyle font_style() const;
    loia::String family() const;
    double size() const;

    void set_output_format(FormatId id, const FormatValue &value);

    void set_font_style(const FontStyle &val);
    void set_family(const loia::String &val);
    void set_size(const double &val);

    inline bool anchor_to_end_of_previous() const { return anchor_to_end_of_previous_; }

    inline void set_anchor_to_end_of_previous(bool v) {
        before_write();
        anchor_to_end_of_previous_ = v;
    }

    inline bool has_parent_segment() const { return ownership_parent() && parent()->is_segment(); }

    inline const Shape &high_res_shape() const { return ldata()->high_res_shape.value(); }

    friend struct TextBlock;
    friend struct TextFragment;

    static loia::String un_escape(loia::String s);
    static loia::String escape(loia::String s);

    loia::Vec<TextFragment> fragment_list() const; // for MusicXML formatted export

    engrave::base::draw::Font font() const;
    engrave::base::draw::FontMetrics font_metrics() const;

    bool is_property_linked_to_master_impl(Pid id) const;
    bool is_unlinked_from_master_impl() const;
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;
    PropertyValue property_default_with_style(Pid id, Sid sid) const;
    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    Sid get_property_style_impl(Pid) const;
    int get_property_flags_idx_impl(Pid id) const;
    void style_changed_impl();

    // helper functions
    inline bool has_frame() const { return frame_type_ != FrameType::NO_FRAME; }

    inline bool circle() const { return frame_type_ == FrameType::CIRCLE; }

    inline bool rectangle() const { return frame_type_ == FrameType::RECTANGLE; }

    inline TextStyleType text_style_type() const { return text_style_type_; }

    inline void set_text_style_type(TextStyleType id) {
        before_write();
        text_style_type_ = id;
    }

    void init_text_style_type(TextStyleType id);
    void init_text_style_type(TextStyleType id, bool preserve_different);
    void init_element_style_impl(const ElementStyle *);

    static const loia::String undefined_font_family;
    static const double undefined_font_size;

    inline bool bold() const { return font_style() & FontStyle::BOLD; }

    inline bool italic() const { return font_style() & FontStyle::ITALIC; }

    inline bool underline() const { return font_style() & FontStyle::UNDERLINE; }

    inline bool strike() const { return font_style() & FontStyle::STRIKE; }

    inline void set_bold(bool val) {
        before_write();
        set_font_style(val ? font_style() + FontStyle::BOLD : font_style() - FontStyle::BOLD);
    }

    inline void set_italic(bool val) {
        before_write();
        set_font_style(val ? font_style() + FontStyle::ITALIC : font_style() - FontStyle::ITALIC);
    }

    inline void set_underline(bool val) {
        before_write();
        set_font_style(val ? font_style() + FontStyle::UNDERLINE : font_style() - FontStyle::UNDERLINE);
    }

    inline void set_strike(bool val) {
        before_write();
        set_font_style(val ? font_style() + FontStyle::STRIKE : font_style() - FontStyle::STRIKE);
    }

    bool has_custom_formatting() const;

    inline FrameType frame_type() const { return frame_type_; }

    inline void set_frame_type(FrameType val) {
        before_write();
        frame_type_ = val;
    }

    inline double text_line_spacing() const { return text_line_spacing_; }

    inline void set_text_line_spacing(double val) {
        before_write();
        text_line_spacing_ = val;
    }

    inline Color bg_color() const { return bg_color_; }

    inline void set_bg_color(const Color &val) {
        before_write();
        bg_color_ = val;
    }

    inline Color frame_color() const { return frame_color_; }

    inline void set_frame_color(const Color &val) {
        before_write();
        frame_color_ = val;
    }

    inline Spatium frame_width() const { return frame_width_; }

    inline void set_frame_width(Spatium val) {
        before_write();
        frame_width_ = val;
    }

    inline Spatium padding_width() const { return padding_width_; }

    inline void set_padding_width(Spatium val) {
        before_write();
        padding_width_ = val;
    }

    inline Spatium frame_round() const { return frame_round_; }

    inline void set_frame_round(Spatium val) {
        before_write();
        frame_round_ = val;
    }

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Vec<TextBlock> blocks;
        bool layout_invalid = true;
        loia::Optional<AlignH> position;
        loia::Optional<AlignV> vertical_align;

        RectF frame;

        inline loia::usize rows() const { return blocks.size(); }

        inline const TextBlock &text_block(loia::usize i) const { return blocks[i]; }

        inline TextBlock &text_block(loia::usize i) { return blocks[i]; }

        ld_field<Shape> high_res_shape = {"[TextBase] highResShape", Shape()};
    };
    DECLARE_LAYOUTDATA_METHODS(TextBase)

    void create_blocks();
    // Source-only runs retain symbol IDs without loading or measuring glyphs.
    void create_blocks(LayoutData *ldata, bool source_only = false, const StyledText *display_text = nullptr) const;
    void layout_frame();
    void layout_frame(LayoutData *ldata) const;

    //! NOTE It can only be set for some types of text, see who has the setter.
    //! At the moment it's: Text, Jump, Marker
    inline bool layout_to_parent_width() const { return layout_to_parent_width_; }

    bool position_relative_to_notehead_rest() const;

    inline void set_voice_assignment(VoiceAssignment v) {
        before_write();
        voice_assignment_ = v;
    }

    inline VoiceAssignment voice_assignment() const { return voice_assignment_; }

    inline void set_direction(DirectionV v) {
        before_write();
        direction_ = v;
    }

    inline DirectionV direction() const { return direction_; }

    inline void set_center_between_staves(AutoOnOff v) {
        before_write();
        center_between_staves_ = v;
    }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    void set_display_blocks(const LayoutData &);

    inline double symbol_size() const { return symbol_size_; }

    inline void set_symbol_size(double v) {
        before_write();
        symbol_size_ = v;
    }

    inline double symbol_scale() const { return symbol_scale_; }

    inline void set_symbol_scale(double v) {
        before_write();
        symbol_scale_ = v;
    }

    bool has_symbol_scale() const;

    inline bool has_symbol_size() const { return !has_symbol_scale(); }

    double spatium_scaling() const;

    inline double text_angle() const { return text_angle_; }

    inline void set_text_angle(double v) {
        before_write();
        text_angle_ = v;
    }

    PointF default_pos_impl() const;

protected:
    TextBase(const ElementType &type, EngravingObject *parent = 0, TextStyleType tid = TextStyleType::DEFAULT,
             ElementFlags = ElementFlag::NOTHING);
    TextBase(const ElementType &type, EngravingObject *parent, ElementFlags);
    TextBase(const TextBase &);
    TextBase(ElementType type, const TextBase &);

    template <typename Self>
    PropertyValue property_default_as(Pid id) const {
        const auto *self = static_cast<const Self *>(this);
        return self->Self::property_default_with_style(id, self->Self::get_property_style_impl(id));
    }

    template <typename Self>
    void reset_property_as(Pid pid) {
        reset_property_to_value_as<Self>(pid, property_default_as<Self>(pid));
    }

    template <typename Self>
    void init_element_style_as(const ElementStyle *ss) {
        init_text_element_style_with(
            ss, +[](TextBase &self, Pid pid, const PropertyValue &v) { return static_cast<Self &>(self).Self::set_property_impl(pid, v); });
    }

    bool layout_to_parent_width_ = false;

private:
    void init_text_element_style_with(const ElementStyle *ss, bool (*setter)(TextBase &, Pid, const PropertyValue &));
    StyledText formatted_text(const LayoutData &, CharFormat base, bool strip_style = false, bool strip_size = false,
                              bool strip_face = false) const;

    void init_base_format();
    void set_format(FormatId id, const FormatValue &val);
    CharFormat fragments_format() const;

    VoiceAssignment voice_assignment_ = VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
    DirectionV direction_ = DirectionV::AUTO;
    AutoOnOff center_between_staves_ = AutoOnOff::AUTO;
    TextStyleType text_style_type_ = TextStyleType::DEFAULT; // text style id
    bool anchor_to_end_of_previous_ = false;

    Align align_;

    AlignH position_ = AlignH::LEFT;

    FrameType frame_type_ = FrameType::NO_FRAME;
    double text_line_spacing_ = 1.0;
    Color bg_color_;
    Color frame_color_;
    Spatium frame_width_;
    Spatium padding_width_;
    Spatium frame_round_;

    StyledText text_;

    double symbol_size_ = 18.0;
    double symbol_scale_ = 1.0;

    CharFormat base_format_;

    double text_angle_ = 0.0;
};

static_assert(sizeof(TextBase) <= 272);

inline TextBase *to_text_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_base());
    return static_cast<TextBase *>(e);
}

inline const TextBase *to_text_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_base());
    return static_cast<const TextBase *>(e);
}

} // namespace engrave::score

export namespace engrave::score {

enum struct BeamType : unsigned char { INVALID, BEAM, TREMOLO };

//---------------------------------------------------------
//   BeamFragment
//    position of primary beam
//    idx 0 - DirectionV::AUTO or DirectionV::DOWN
//        1 - DirectionV::UP
//---------------------------------------------------------

struct BeamFragment {
    double py1[2]{};
    double py2[2]{};
};

enum struct ChordBeamAnchorType : unsigned char { START, END, MIDDLE };

struct BeamSegment {
public:
    LineF line;
    int level = 0;
    bool above = false; // above level 0 or below? (meaningless for level 0)
    Fraction start_tick;
    Fraction end_tick;
    bool is_beamlet = false;
    bool is_before = false;

    Shape shape() const;
    const EngravingItem *parent_element = nullptr;

    BeamSegment() noexcept = default;
    BeamSegment(const EngravingItem *b);
};

struct BeamBase : EngravingItem {
    friend struct TxTraits<BeamBase>;
protected:
    BeamBase(BeamBase &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::INVALID) // dummy

    M_PROPERTY2(int, cross_staff_move, set_cross_staff_move, 0)

public:

    int max_cr_move() const;
    int min_cr_move() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    int cross_staff_idx() const;
    int default_cross_staff_idx() const;
    bool accept_cross_staff_move(int move) const;

    inline bool up() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->computed_up.value_or(direction() != DirectionV::DOWN) : direction() != DirectionV::DOWN;
    }

    inline void set_up(bool v) { mutldata()->computed_up = v; }

    bool has_manual_beam_position() const;
    void set_manual_beam_position(bool val);

    inline DirectionV direction() const { return direction_; }

    inline DirectionV effective_direction() const {
        return is_layout_data_current() ? ldata()->computed_direction.value_or(direction_) : direction_;
    }

    inline void do_set_direction(DirectionV val) {
        before_write();
        direction_ = val;
        if (has_layout_data()) {
            mutldata()->computed_direction.reset();
        }
    }

    void set_direction(DirectionV v);

    inline int direction_idx() const { return (direction_ == DirectionV::AUTO || direction_ == DirectionV::DOWN) ? 0 : 1; }

    inline int effective_direction_idx() const {
        const DirectionV dir = effective_direction();
        return (dir == DirectionV::AUTO || dir == DirectionV::DOWN) ? 0 : 1;
    }

    inline const loia::Vec<BeamSegment> &beam_segments() const { return ldata()->beam_segments; }

    inline loia::Vec<BeamSegment> &beam_segments() { return mutldata()->beam_segments; }

    void clear_beam_segments();
    void clear_beam_segments_impl();

    inline const PointF &start_anchor() const { return ldata()->start_anchor; }

    inline PointF &start_anchor() { return mutldata()->start_anchor; }

    inline void set_start_anchor(const PointF &p) { mutldata()->start_anchor = p; }

    inline const PointF &end_anchor() const { return ldata()->end_anchor; }

    inline PointF &end_anchor() { return mutldata()->end_anchor; }

    inline void set_end_anchor(const PointF &p) { mutldata()->end_anchor = p; }

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps = PropertyFlags::NOSTYLE);

    struct NotePosition {
        int line;
        staff_idx_t staff;

        inline NotePosition(int note, staff_idx_t staff) : line(note), staff(staff) {}

        inline NotePosition() : line(0), staff(0) {}

        bool operator==(const NotePosition &) const noexcept = default;

        inline loia::StrongOrdering operator<=>(const NotePosition &other) const noexcept {
            if (auto c = staff <=> other.staff; c != 0) return c;
            return line <=> other.line;
        }
    };

    enum struct CrossStaffBeamPosition : signed char { INVALID, BETWEEN, ABOVE, BELOW };

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Vec<BeamSegment> beam_segments;
        BeamType beam_type = BeamType::INVALID;
        const Beam *beam = nullptr;
        const TremoloTwoChord *trem = nullptr;
        bool up = false;
        loia::Optional<bool> computed_up;
        loia::Optional<DirectionV> computed_direction;
        loia::Optional<int> effective_cross_staff_move;
        Fraction tick = Fraction(0, 1);
        double spatium = 0.;
        PointF start_anchor;
        PointF end_anchor;
        double slope = 0.;
        bool is_grace = false;
        int beam_spacing = 0;
        double beam_dist = 0.0;
        double beam_width = 0.0;
        loia::Vec<ChordRest *> elements;
        loia::Vec<NotePosition> note_positions;
        const StaffType *tab = nullptr;
        bool is_beside_tab_staff = false;
        CrossStaffBeamPosition cross_staff_beam_pos = CrossStaffBeamPosition::INVALID;
        const Chord *limiting_chord_above = nullptr; // <-
        const Chord *limiting_chord_below = nullptr; // <- For cross-staff spacing and centering

        inline void set_anchors(PointF start_a, PointF end_a) {
            start_anchor = start_a;
            end_anchor = end_a;
        }

        inline bool is_valid() const { return !(beam_type == BeamType::INVALID); }
    };
    DECLARE_LAYOUTDATA_METHODS(BeamBase)

protected:
    BeamBase(const ElementType &type, EngravingObject *parent, ElementFlags flags = ElementFlag::ON_STAFF);
    BeamBase(const BeamBase &);

private:
    bool manual_beam_position_[2]{false}; // 0: auto/down  1: up
    DirectionV direction_ = DirectionV::AUTO;
};
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   ChannelActions
//---------------------------------------------------------

struct ChannelActions {
    int channel = 0;
    loia::Vec<loia::String> midi_action_names;
};

//---------------------------------------------------------
//   StaffTextBase
//---------------------------------------------------------

struct StaffTextBase : TextBase {
    friend struct TxTraits<StaffTextBase>;
protected:
    StaffTextBase(StaffTextBase &&) noexcept = default;
public:


public:
    StaffTextBase(const ElementType &type, DummyParentOr<Segment> parent, TextStyleType tid, ElementFlags = ElementFlag::ON_STAFF);
    StaffTextBase(const StaffTextBase &st);

    void clear();

    Segment *segment() const;

    inline loia::String channel_name(voice_idx_t voice) const { return channel_names_[voice]; }

    inline void set_channel_name(voice_idx_t v, const loia::String &s) {
        before_write();
        channel_names_[v] = s;
    }

    inline void set_swing_parameters(int unit, int ratio) {
        before_write();
        swing_parameters_.swing_unit = unit;
        swing_parameters_.swing_ratio = ratio;
    }

    inline const loia::Vec<ChannelActions> &channel_actions() const { return channel_actions_; }

    inline loia::Vec<ChannelActions> &channel_actions() { return channel_actions_; }

    inline const SwingParameters &swing_parameters() const { return swing_parameters_; }

    void clear_aeolus_stops();
    void set_aeolus_stop(int group, int idx, bool val);
    void set_aeolus_stop(int group, int val);
    bool get_aeolus_stop(int group, int idx) const;
    int aeolus_stop(int group) const;

    inline void set_set_aeolus_stops(bool val) {
        before_write();
        set_aeolus_stops_ = val;
    }

    inline void set_swing(bool checked) {
        before_write();
        swing_ = checked;
    }

    inline void set_capo(int fret_id) {
        before_write();
        capo_ = fret_id;
    }

    inline bool set_aeolus_stops() const { return set_aeolus_stops_; }

    inline bool swing() const { return swing_; }

    inline int capo() const { return capo_; }

    void added_impl();
    void removed_impl();

protected:
    StaffTextBase(ElementType type, const StaffTextBase &st);

private:
    loia::String channel_names_[4];
    loia::Vec<ChannelActions> channel_actions_;
    SwingParameters swing_parameters_;
    bool set_aeolus_stops_ = false;
    int aeolus_stops_[4]{0, 0, 0, 0};
    bool swing_ = false;
    int capo_ = 0;
};

inline StaffTextBase *to_staff_text_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text_base());
    return static_cast<StaffTextBase *>(e);
}

inline const StaffTextBase *to_staff_text_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text_base());
    return static_cast<const StaffTextBase *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct LineSegmentDataBase {
    System *system = nullptr;
    SpannerSegmentType segment_type = SpannerSegmentType::SINGLE;
    loia::u32 authored_ordinal = 0;
    PointF pos;
    PointF offset;
    PointF p2;
    PointF offset2;
    Shape shape;
    RectF bbox;
    double mag = 1.0;
    Color color;
    Spatium min_distance = 0.5_sp;
    PlacementV placement = PlacementV::ABOVE;
    track_idx_t track = engrave::base::nidx;
    int z = 0;
    bool visible = true;
    bool autoplace = true;
    bool skip_draw = false;
    bool system_flag = false;
    bool size_spatium_dependent = true;
    bool on_staff = true;

    inline PointF pos2() const noexcept { return p2 + offset2; }

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    inline bool is_single_type() const noexcept { return segment_type == SpannerSegmentType::SINGLE; }

    inline bool is_begin_type() const noexcept { return segment_type == SpannerSegmentType::BEGIN; }

    inline bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    inline bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    inline bool is_middle_type() const noexcept { return segment_type == SpannerSegmentType::MIDDLE; }

    inline bool is_end_type() const noexcept { return segment_type == SpannerSegmentType::END; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    double mag_s(const Score *score) const noexcept;
    staff_idx_t effective_staff_idx(const SLine *owner) const;
    PointF page_pos(const SLine *owner = nullptr) const;
};

struct SymbolLineSegmentData : LineSegmentDataBase {
    SymIdList symbols;
};

void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill);
void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill, SymId end);

///    Base class for Hairpin, Trill and TextLine

struct SLine : Spanner {
    friend struct TxTraits<SLine>;
protected:
    SLine(SLine &&) noexcept = default;
public:


public:
    SLine(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    SLine(const SLine &);

protected:
    SLine(ElementType type, const SLine &);

public:

    void set_len(double l);

    inline bool diagonal() const { return diagonal_; }

    inline void set_diagonal(bool v) {
        before_write();
        diagonal_ = v;
    }

    inline Spatium line_width() const { return line_width_; }

    inline Color line_color() const { return line_color_; }

    inline LineType line_style() const { return line_style_; }

    inline void set_line_width(const Spatium &v) {
        before_write();
        line_width_ = v;
    }

    inline void set_line_color(const Color &v) {
        before_write();
        line_color_ = v;
    }

    inline void set_line_style(LineType v) {
        before_write();
        line_style_ = v;
    }

    inline double dash_line_len() const { return dash_line_len_; }

    inline void set_dash_line_len(double val) {
        before_write();
        dash_line_len_ = val;
    }

    inline double dash_gap_len() const { return dash_gap_len_; }

    inline void set_dash_gap_len(double val) {
        before_write();
        dash_gap_len_ = val;
    }

    loia::usize value_line_segment_count() const;
    LineSegmentDataBase *value_line_segment_at(loia::usize idx);
    LineSegmentDataBase *value_line_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const;
    const LineSegmentDataBase *value_line_segment_at(loia::usize idx) const;
    loia::usize raw_value_line_segment_count() const;
    LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx);
    LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx, rendering::score::LayoutDataStore &store) const;
    const LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx) const;
    LineSegmentDataBase *front_value_line_segment();
    LineSegmentDataBase *front_value_line_segment(rendering::score::LayoutDataStore &store) const;
    const LineSegmentDataBase *front_value_line_segment() const;
    LineSegmentDataBase *back_value_line_segment();
    LineSegmentDataBase *back_value_line_segment(rendering::score::LayoutDataStore &store) const;
    const LineSegmentDataBase *back_value_line_segment() const;
    void move_value_line_segment_to_system(loia::u32 seg_idx, System *s);
    void move_value_line_segment_to_system(loia::u32 seg_idx, System *s, rendering::score::LayoutDataStore &store) const;
    loia::u32 get_next_value_line_segment(System *system);
    loia::u32 get_next_value_line_segment(System *system, rendering::score::LayoutDataStore &store) const;
    void fixup_value_line_segments(loia::u32 target_number);
    void fixup_value_line_segments(loia::u32 target_number, rendering::score::LayoutDataStore &store) const;
    void erase_value_line_segments();
    void erase_value_line_segments(rendering::score::LayoutDataStore &store) const;
    void erase_detached_value_line_segments();
    void erase_detached_value_line_segments(rendering::score::LayoutDataStore &store) const;
    void sort_value_line_segments_by_system();
    void sort_value_line_segments_by_system(rendering::score::LayoutDataStore &store) const;

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    PointF line_pos(Grip grip, System **system) const;
    PointF line_pos_impl(Grip grip, System **system) const;

    void move_start(Fraction tick_diff);
    void move_end(Fraction tick_diff);

    static Note *guess_final_note(Note *start_note);

private:
    Spatium line_width_;
    Color line_color_;
    LineType line_style_ = LineType::SOLID;
    double dash_line_len_ = 5.0;
    double dash_gap_len_ = 5.0;
    bool diagonal_ = false;
};

inline SLine *to_s_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_s_line());
    return static_cast<SLine *>(e);
}

inline const SLine *to_s_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_s_line());
    return static_cast<const SLine *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct ValueTextFontParams {
    const Score *score = nullptr;
    double spatium_scaling = 1.0;
    double mag = 1.0;
    double symbol_scale = 1.0;
    double symbol_size = 18.0;
    bool has_symbol_scale = false;
    bool size_spatium_dependent = true;
};

struct ValueTextData {
    StyledText content;
    loia::Vec<TextBlock> blocks;
    Shape shape;
    RectF bbox;
    RectF frame;
    PointF pos;
    PointF offset;
    Color color;
    Align align;
    AlignH position = AlignH::LEFT;
    loia::String family;
    double font_size = 10.0;
    FontStyle font_style = FontStyle::NORMAL;
    VerticalAlignment valign = VerticalAlignment::ALIGN_NORMAL;
    double symbol_scale = 1.0;
    double symbol_size = 18.0;
    double mag = 1.0;
    double line_spacing_factor = 1.0;
    double text_angle = 0.0;
    FrameType frame_type = FrameType::NO_FRAME;
    Spatium frame_width = 0.0_sp;
    Spatium frame_padding = 0.0_sp;
    Spatium frame_round = 0.0_sp;
    Color frame_fg_color;
    Color frame_bg_color;
    PlacementV placement = PlacementV::ABOVE;
    TextStyleType text_style_type = TextStyleType::DEFAULT;
    ElementType element_type = ElementType::TEXT;
    bool has_symbol_scale = false;
    bool size_spatium_dependent = true;
    bool visible = true;
    bool autoplace = true;
    int z = -1;
    track_idx_t track = engrave::base::nidx;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool has_frame() const noexcept { return frame_type != FrameType::NO_FRAME; }

    inline bool circle() const noexcept { return frame_type == FrameType::CIRCLE; }

    inline bool rectangle() const noexcept { return frame_type == FrameType::RECTANGLE; }

    inline bool empty() const noexcept { return content.empty(); }

    inline bool place_above() const noexcept { return placement == PlacementV::ABOVE; }

    inline bool place_below() const noexcept { return placement == PlacementV::BELOW; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    CharFormat base_format() const;
    ValueTextFontParams font_params(const EngravingItem *ctx_owner) const;
    engrave::base::draw::Font base_font(const EngravingItem *ctx_owner) const;
    double resolved_spatium(const EngravingItem *ctx_owner) const;
};

void layout_text_frame(const engrave::base::draw::Font &base_font, FrameType frame_type, Spatium frame_width, Spatium padding_width,
                       double spatium_value, loia::usize rows, const RectF &content_bbox, RectF &frame_out, RectF &bbox_out);

} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//    Fermata
//---------------------------------------------------------

struct Fermata final : EngravingItem {
    friend struct TxTraits<Fermata>;
private:
    Fermata(Fermata &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::FERMATA)

public:

    Fermata(const Fermata &) = default;
    Fermata &operator=(const Fermata &) = delete;

    double mag_impl() const;

    inline SymId sym_id() const { return sym_id_; }

    inline void set_sym_id(SymId id) {
        before_write();
        sym_id_ = id;
    }

    void set_sym_id_and_time_stretch(SymId id);
    void apply_placement(PlacementV placement);
    FermataType fermata_type() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid id);

    Segment *segment() const;

    Measure *measure() const;
    System *system() const;
    Page *page() const;

    inline double time_stretch() const { return time_stretch_; }

    inline void set_time_stretch(double val) {
        before_write();
        time_stretch_ = val;
    }

    inline bool play() const { return play_; }

    inline void set_play(bool val) {
        before_write();
        play_ = val;
    }

    struct LayoutData : EngravingItem::LayoutData {
        SymId sym_id = SymId::NO_SYM;
    };
    DECLARE_LAYOUTDATA_METHODS(Fermata)

private:

    friend struct Factory;
    Fermata(EngravingObject *parent);

    SymId sym_id_ = SymId::NO_SYM;
    double time_stretch_ = -1.0;
    bool play_ = true;
};

inline Fermata *to_fermata(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fermata());
    return static_cast<Fermata *>(e);
}

inline const Fermata *to_fermata(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fermata());
    return static_cast<const Fermata *>(e);
}
} // namespace engrave::score
