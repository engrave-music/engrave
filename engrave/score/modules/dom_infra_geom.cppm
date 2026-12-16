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

#include "engrave/base/macros/global.h"

export module engrave.score.dom:infra_geom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;

export namespace engrave::score {

struct CloneDispatch {
    static EngravingItem *clone(Score *sc, const EngravingItem &item);

private:
    struct Impl;
};
} // namespace engrave::score

export namespace engrave::score {

struct DestroyDispatch {
    static void destroy(EngravingObject *o) noexcept;

private:
    struct Impl;
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   ElementMap
//---------------------------------------------------------

struct ElementMap : loia::HashMap<EngravingItem *, EngravingItem *> {
public:
    inline ElementMap() {}

    EngravingItem *find_new(EngravingItem *o) const;
    void add(EngravingItem *o, EngravingItem *n);
};
} // namespace engrave::score

export namespace engrave::score {

template <typename Value, typename Scalar = int>
struct FlatInterval {
    Scalar start{};
    Scalar stop{};
    Value value{};

    constexpr FlatInterval() = default;

    constexpr FlatInterval(const Scalar &s, const Scalar &e, Value v)
        : start(loia::min(s, e)), stop(loia::max(s, e)), value(loia::move(v)) {}

    friend constexpr bool operator==(const FlatInterval &, const FlatInterval &) = default;
};

// Flat sorted-vector interval index augmented with a blocked range-max binary
// tree over `stop` endpoints. Eliminates per-node heap allocations and recursive
// tree nodes while preserving closed-endpoint [start, stop] semantics and
// deterministic (start, stop) output order.
template <typename Value, typename Scalar = int>
struct FlatIntervalIndex {
    using Interval = FlatInterval<Value, Scalar>;
    using IntervalList = loia::Vec<Interval>;

    static constexpr loia::usize kBlockSize = 16;

    FlatIntervalIndex() = default;

    explicit FlatIntervalIndex(IntervalList &&items) { build(loia::move(items)); }

    void build(IntervalList &&items) {
        items_ = loia::move(items);
        tree_.clear();
        cap_ = 0;
        max_trim_ = 0;

        if (items_.empty()) {
            return;
        }

        for (const Interval &iv : items_) {
            if (iv.stop < iv.start) {
                const loia::u64 gap = static_cast<loia::u64>(iv.start) - static_cast<loia::u64>(iv.stop);
                if (gap > max_trim_) {
                    max_trim_ = gap;
                }
            }
        }

        const auto less_iv = [](const Interval &a, const Interval &b) noexcept {
            return a.start < b.start || (a.start == b.start && a.stop < b.stop);
        };
        const loia::usize n = items_.size();
        constexpr loia::usize kRun = 16;
        for (loia::usize offset = 0; offset < n; offset += kRun) {
            loia::insertion_sort(items_.begin() + offset, items_.begin() + loia::min(offset + kRun, n), less_iv);
        }
        if (n > kRun) {
            IntervalList scratch;
            scratch.reserve(n);
            for (loia::usize width = kRun; width < n; width *= 2) {
                scratch.clear();
                for (loia::usize left = 0; left < n; left += 2 * width) {
                    const loia::usize mid = loia::min(left + width, n);
                    const loia::usize right = loia::min(left + 2 * width, n);
                    loia::usize i = left;
                    loia::usize j = mid;
                    while (i < mid && j < right) {
                        if (less_iv(items_[j], items_[i])) {
                            scratch.push_back(loia::move(items_[j++]));
                        } else {
                            scratch.push_back(loia::move(items_[i++]));
                        }
                    }
                    while (i < mid) scratch.push_back(loia::move(items_[i++]));
                    while (j < right) scratch.push_back(loia::move(items_[j++]));
                }
                loia::swap(items_, scratch);
            }
        }

        if (n <= kBlockSize) {
            return;
        }

        const loia::usize num_blocks = (n + kBlockSize - 1) / kBlockSize;
        cap_ = next_pow2(num_blocks);
        tree_.clear();
        tree_.resize(2 * cap_, loia::lowest_value<Scalar>());

        for (loia::usize b = 0; b < num_blocks; ++b) {
            const loia::usize begin = b * kBlockSize;
            const loia::usize end = loia::min(begin + kBlockSize, n);
            Scalar block_max = items_[begin].stop;
            for (loia::usize i = begin + 1; i < end; ++i) {
                block_max = loia::max(block_max, items_[i].stop);
            }
            tree_[cap_ + b] = block_max;
        }

        for (loia::usize idx = cap_ - 1; idx >= 1; --idx) {
            tree_[idx] = loia::max(tree_[idx << 1], tree_[(idx << 1) | 1]);
        }
    }

    void clear() noexcept {
        items_.clear();
        tree_.clear();
        cap_ = 0;
        max_trim_ = 0;
    }

    bool empty() const noexcept { return items_.empty(); }

    loia::usize size() const noexcept { return items_.size(); }

    const IntervalList &intervals() const noexcept { return items_; }

    void find_overlapping(Scalar start, Scalar stop, IntervalList &out) const {
        out.clear();
        for_each_overlapping(start, stop, [&](const Interval &iv) { out.push_back(iv); });
    }

    template <typename Visit>
    void for_each_overlapping(Scalar start, Scalar stop, Visit &&visit) const {
        if (items_.empty()) return;
        const auto upper =
            loia::upper_bound(items_.begin(), items_.end(), stop, [](Scalar s, const Interval &iv) noexcept { return s < iv.start; });
        const loia::usize end_idx = static_cast<loia::usize>(upper - items_.begin());
        if (end_idx == 0) {
            return;
        }

        if (tree_.empty() || end_idx <= kBlockSize) {
            for (loia::usize i = 0; i < end_idx; ++i) {
                if (items_[i].stop >= start) {
                    visit(items_[i]);
                }
            }
            return;
        }

        if (tree_[1] < start) {
            return;
        }

        struct Frame {
            loia::usize node;
            loia::usize begin;
            loia::usize span;
        };

        loia::Array<Frame, 64> stack{};
        loia::usize sp = 0;
        stack[sp++] = {1, 0, cap_ * kBlockSize};

        while (sp > 0) {
            const Frame f = stack[--sp];
            if (f.node >= cap_) {
                const loia::usize limit = loia::min(f.begin + kBlockSize, end_idx);
                for (loia::usize i = f.begin; i < limit; ++i) {
                    if (items_[i].stop >= start) {
                        visit(items_[i]);
                    }
                }
                continue;
            }

            const loia::usize half = f.span >> 1;
            const loia::usize right_begin = f.begin + half;
            const loia::usize left_node = f.node << 1;
            const loia::usize right_node = left_node | 1;

            // Push right before left so left is popped first, preserving sorted order.
            if (right_begin < end_idx && tree_[right_node] >= start) {
                stack[sp++] = {right_node, right_begin, half};
            }
            if (tree_[left_node] >= start) {
                stack[sp++] = {left_node, f.begin, half};
            }
        }
    }

    void find_contained(Scalar start, Scalar stop, IntervalList &out) const {
        out.clear();
        if (items_.empty()) {
            return;
        }

        Scalar upper_start = stop;
        if (max_trim_ > 0) {
            constexpr Scalar max_scalar = loia::max_value<Scalar>();
            const loia::u64 headroom = static_cast<loia::u64>(max_scalar) - static_cast<loia::u64>(stop);
            upper_start = max_trim_ >= headroom ? max_scalar : static_cast<Scalar>(static_cast<loia::u64>(stop) + max_trim_);
        }

        const auto lo =
            loia::lower_bound(items_.begin(), items_.end(), start, [](const Interval &iv, Scalar s) noexcept { return iv.start < s; });
        for (auto it = lo; it != items_.end() && it->start <= upper_start; ++it) {
            if (it->stop <= stop) {
                out.push_back(*it);
            }
        }
    }

    IntervalList find_overlapping(Scalar start, Scalar stop) const {
        IntervalList out;
        find_overlapping(start, stop, out);
        return out;
    }

    IntervalList find_contained(Scalar start, Scalar stop) const {
        IntervalList out;
        find_contained(start, stop, out);
        return out;
    }

private:
    static constexpr loia::usize next_pow2(loia::usize n) noexcept {
        if (n <= 1) return 1;
        const int bits = static_cast<int>(sizeof(unsigned long long) * 8) - __builtin_clzll(static_cast<unsigned long long>(n - 1));
        return loia::usize{1} << bits;
    }

    IntervalList items_;
    loia::Vec<Scalar> tree_;
    loia::usize cap_ = 0;
    loia::u64 max_trim_ = 0;
};

} // namespace engrave::score

export namespace engrave::score {

struct GeometryDispatch {
    static double mag(const EngravingItem &item);
    static void trigger_layout(EngravingItem &item);
    static staff_idx_t v_staff_idx(const EngravingItem &item);
    static Fraction tick(const EngravingItem &item);
    static Fraction rtick(const EngravingItem &item);
    static EngravingItem *layout_parent(const EngravingItem &item);
    static PointF page_pos(const EngravingItem &item);
    static PointF canvas_pos(const EngravingItem &item);
    static PlacementV placement(const EngravingItem &item);
    static const EngravingItem *element_base(const EngravingItem &item);
    static Color color(const EngravingItem &item);
    static Color cur_color(const EngravingItem &item);
    static bool collect_for_drawing(const EngravingItem &item);
    static double base_line(const EngravingItem &item);

private:
    struct Impl;
};
} // namespace engrave::score

export namespace engrave::score {

struct MutationDispatch {
    static void reset(EngravingObject &obj);
    static void change_property(EngravingObject &obj, Pid id, const PropertyValue &v, PropertyFlags ps);
    static void style_changed(EngravingObject &obj);
    static void reset_property(EngravingObject &obj, Pid id);

    static void spatium_changed(EngravingItem &item, double old_value, double new_value);
    static void local_spatium_changed(EngravingItem &item, double old_value, double new_value);
    static EngravingItem *linked_clone(EngravingItem &item);
    static void set_visible(EngravingItem &item, bool f);
    static void set_color(EngravingItem &item, const Color &c);

private:
    struct Impl;
};
} // namespace engrave::score

export namespace engrave::score {

struct PropertyDispatch {
    static EngravingObject *property_delegate(const EngravingObject &obj, Pid id);
    static PropertyValue get_property(const EngravingObject &obj, Pid id);
    static bool set_property(EngravingObject &obj, Pid id, const PropertyValue &v);
    static PropertyValue property_default(const EngravingObject &obj, Pid id);
    static Sid get_property_style(const EngravingObject &obj, Pid id);

private:
    struct Impl;
};

struct EnumSpec {
    PType type = PType::UNDEFINED;
    loia::Span<const loia::StrView> tokens;
    bool open = false;
    loia::Optional<PropertyValue> (*parse)(loia::StrView) = nullptr;
    loia::String (*print)(const PropertyValue &) = nullptr;
};

const EnumSpec *enum_spec(PType type) noexcept;

struct ElementPropertySpec {
    Pid pid = Pid::END;
    loia::Optional<MutationClass> override_;
};

struct ElementSpec {
    ElementType type = ElementType::INVALID;
    loia::StrView xml_name;
    loia::Span<const ElementPropertySpec> properties;
};

loia::Span<const ElementSpec> element_specs() noexcept;
const ElementSpec *element_spec(ElementType type) noexcept;
const ElementSpec *element_spec(loia::StrView xml_name) noexcept;
loia::Optional<MutationClass> element_property_mutation(ElementType type, Pid pid) noexcept;
} // namespace engrave::score

export namespace engrave::score {

struct TreeDispatch {
    static void scan_elements(EngravingObject &obj, loia::FnRef<void(EngravingItem *)> func);
    static void set_score(EngravingObject &obj, Score *s);
    static void unlink_tracked(EngravingObject &obj);

    static void add(EngravingItem &item, EngravingItem *e);
    static void remove(EngravingItem &item, EngravingItem *e);
    static void set_track(EngravingItem &item, track_idx_t val);
    static void added(EngravingItem &item);
    static void removed(EngravingItem &item);

private:
    struct Impl;
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   Tuplet2
//---------------------------------------------------------

struct Tuplet2 {
    Tuplet *o = nullptr;
    Tuplet *n = nullptr;

    inline Tuplet2(Tuplet *input_o, Tuplet *input_n) : o(input_o), n(input_n) {}
};

//---------------------------------------------------------
//   TupletMap
//---------------------------------------------------------

struct TupletMap {
    inline TupletMap() {}

    Tuplet *find_new(Tuplet *o);

    inline void add(Tuplet *input_o, Tuplet *input_n) { map_.emplace_back(input_o, input_n); }

private:
    loia::Vec<Tuplet2> map_;
};
} // namespace engrave::score

export namespace engrave::score {
//! NOTE Enum for detect layoutdata bad access errors
enum struct LdAccess : unsigned char {
    CHECK = 0,       // should be correct; assert if still not
    BAD,             // known to be bad; don’t assert, we’ll fix it later
    MAYBE_NOTINITED, // in this case it’s okay if we access it before it’s been inited
    PASS             // for debug
};

namespace detail {
template <typename T, bool Scalar = loia::is_scalar_v<T>>
struct LdFieldDefault {
    constexpr LdFieldDefault(const T &def) noexcept : def_(def) {}

    constexpr T default_value() const noexcept { return def_; }

private:
    T def_;
};

// Non-scalar layout fields always default-construct; EBO avoids storing a second Shape/vector.
template <typename T>
struct LdFieldDefault<T, false> {
    constexpr LdFieldDefault(const T &) noexcept {}

    T default_value() const { return T{}; }
};
} // namespace detail

template <typename T>
struct LdField : private detail::LdFieldDefault<T> {
    LdField([[maybe_unused]] const char *name = nullptr, T def = T())
        : detail::LdFieldDefault<T>(def),
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
          name_(name),
#endif
          val_(loia::move(def)) {
    }

    LdField(const LdField &) = default;
    LdField(LdField &&) = default;
    LdField &operator=(const LdField &) = default;
    LdField &operator=(LdField &&) = default;

    inline void reset() {
        val_ = this->default_value();
        has_value_ = false;
    }

    inline bool has_value() const noexcept { return has_value_; }

    inline const T &value([[maybe_unused]] LdAccess mode = LdAccess::CHECK) const {
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
        if (!has_value_ && mode == LdAccess::CHECK) {
            LOGE_T("LD_ACCESS")() << "BAD ACCESS to: " << name_;
        }
#endif
        return val_;
    }

    inline const T &operator()() const { return value(); }

    operator T() const { return value(); }

    inline T &mut_value() noexcept {
        has_value_ = true;
        return val_;
    }

    inline void set_value(const T &v) {
        val_ = v;
        has_value_ = true;
    }

    inline void set_value(T &&v) {
        val_ = loia::move(v);
        has_value_ = true;
    }

    LdField &operator=(const T &v) {
        val_ = v;
        has_value_ = true;
        return *this;
    }

    LdField &operator=(T &&v) {
        val_ = loia::move(v);
        has_value_ = true;
        return *this;
    }

private:
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
    const char *name_ = nullptr;
#endif
    T val_;
    bool has_value_ = false;
};

template <typename T>
using ld_field = LdField<T>;
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   ShapeElement
//---------------------------------------------------------

struct ShapeElement : public RectF {
public:

    inline ShapeElement(const RectF &f, const EngravingItem *p, ElementType type, bool ignore_for_layout = false,
                        bool visible = true) noexcept
        : RectF(f), item_(p), type_(type), ignore_for_layout_(ignore_for_layout), visible_(visible), has_explicit_visible_(true) {}

    ShapeElement(const RectF &f, const EngravingItem *p, bool ignore_for_layout) noexcept;

    ShapeElement(const RectF &f, const EngravingItem *p) noexcept;

    inline ShapeElement(const RectF &f) noexcept : RectF(f) {}

    inline const EngravingItem *item() const noexcept { return item_; }

    void set_item(const EngravingItem *item) noexcept;

    inline ElementType type() const noexcept { return type_; }

    bool visible() const noexcept;

    inline bool is_type(ElementType t) const noexcept { return type() == t; }

    inline bool ignore_for_layout() const noexcept { return ignore_for_layout_; }

private:
    const EngravingItem *item_ = nullptr;
    ElementType type_ = ElementType::INVALID;
    bool ignore_for_layout_ = false;
    bool visible_ = true;
    bool has_explicit_visible_ = false;
};

static_assert(sizeof(ShapeElement) == 48);

//---------------------------------------------------------
//   Shape
//---------------------------------------------------------

struct Shape {

    enum struct Type : unsigned char {
        FIXED,    // fixed size, like just bbox
                  //        FixedX,     // not implemented (reserved)
                  //        FixedY,     // not implemented (reserved)
        COMPOSITE // composed of other shapes
    };

    inline Shape(Type t = Type::FIXED) : type_(t) {}

    inline Shape(const RectF &r, const EngravingItem *p = nullptr, Type t = Type::FIXED) : type_(t) { set_b_box(r, p); }

    Shape(const loia::Vec<RectF> &rects, const EngravingItem *p = nullptr);

    inline Type type() const { return type_; }

    inline bool is_composite() const { return type_ == Type::COMPOSITE; }

    inline loia::usize size() const { return elements_.size(); }

    inline bool empty() const { return elements_.empty(); }

    inline void clear() { elements_.clear(); }

    inline void clear(Type type) {
        clear();
        type_ = type;
    }

    inline bool equal(const Shape &sh) const {
        if (type_ != sh.type_) {
            return false;
        }

        switch (type_) {
            case Type::FIXED: return this->bbox() == sh.bbox();
            case Type::COMPOSITE: return this->elements_ == sh.elements_;
        }

        return true;
    }

    // Fixed
    void set_b_box(const RectF &r, const EngravingItem *p = nullptr);
    void add_b_box(const RectF &r);

    // Composite
    void add(const Shape &s);
    void add_translated(const Shape &other, const PointF &offset);
    void add(const ShapeElement &shape_el);

    inline void add(const RectF &r, const EngravingItem *p, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, p, type, ignore_for_layout, visible));
    }

    inline void add(const RectF &r, const EngravingItem *p, bool ignore_for_layout) { add(ShapeElement(r, p, ignore_for_layout)); }

    inline void add(const RectF &r, const EngravingItem *p) { add(ShapeElement(r, p)); }

    inline void add(const RectF &r) { add(ShapeElement(r)); }

    void remove(const RectF &);
    void remove(const Shape &);

    template <typename Predicate>
    inline bool remove_if(Predicate p) {
        return elements_.erase_if(p) > 0;
    }

    // ---

    inline const loia::Vec<ShapeElement> &elements() const { return elements_; }

    inline loia::Vec<ShapeElement> &elements() { return elements_; }

    loia::Vec<RectF> to_rects() const;

    loia::Optional<ShapeElement> find_if(loia::FnRef<bool(const ShapeElement &)> func) const;
    loia::Optional<ShapeElement> find_first(ElementType type) const;
    loia::Optional<ShapeElement> get_first() const;

    void remove_invisibles();
    void remove_types(const loia::FlatSet<ElementType> &types);

    void add_horizontal_spacing(EngravingItem *item, double left, double right);

    Shape &translate(const PointF &);
    void translate_x(double);
    void translate_y(double);
    Shape translated(const PointF &) const;
    Shape &scale(const SizeF &);
    Shape scaled(const SizeF &) const;
    Shape &adjust(double xp1, double yp1, double xp2, double yp2);
    Shape adjusted(double xp1, double yp1, double xp2, double yp2) const;
    Shape &pad(double p);
    Shape padded(double p) const;
    Shape &transform(const engrave::base::draw::Transform &t);
    Shape transformed(const engrave::base::draw::Transform &t);

    RectF bbox() const;
    double min_vertical_distance(const Shape &, double min_horizontal_clearance = 0.0) const;
    double vertical_clearance(const Shape &, double min_horizontal_distance = 0.0) const;
    double top_distance(const PointF &) const;
    double bottom_distance(const PointF &) const;
    double left() const;
    double right() const;
    double top() const;
    double bottom() const;
    double width() const;
    double height() const;
    double top_at_x(double x) const;
    double bottom_at_x(double x) const;
    double right_most_edge_at_height(double y_above, double y_below) const;
    double left_most_edge_at_height(double y_above, double y_below) const;
    double left_most_edge_at_top() const;

    bool contains(const PointF &) const;
    bool intersects(const RectF &rr) const;
    bool intersects(const Shape &other) const;
    bool intersects_translated(const PointF &offset, const Shape &other, const PointF &other_offset) const;
    bool clears_vertically(const Shape &a) const;

private:

    Type type_ = Type::FIXED;
    loia::Vec<ShapeElement> elements_;
};

void dump(const ShapeElement &sh, loia::String &out);
void dump(const Shape &sh, loia::String &out);
loia::String dump(const Shape &sh);

//---------------------------------------------------------
//   intersects
//---------------------------------------------------------

inline bool intersects(double a, double b, double c, double d, double min_clearance = 0.0) {
    if (a == b || c == d) {
        return false;
    }
    return (b + min_clearance > c) && (a < d + min_clearance);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   TieMap
//---------------------------------------------------------

struct TieMap : ElementMap {
public:
    inline TieMap() {}

    inline Tie *find_new(Tie *o) const { return (Tie *) (ElementMap::find_new((EngravingItem *) o)); }

    inline void add(Tie *input_o, Tie *n) { ElementMap::add((EngravingItem *) input_o, (EngravingItem *) n); }
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   SpannerMap
//---------------------------------------------------------

struct SpannerMap {
    using StorageMap = loia::BTreeMultiMap<int, SpannerId>;
    using Interval = FlatInterval<Spanner *>;
    using IntervalList = FlatIntervalIndex<Spanner *>::IntervalList;
    using IdInterval = FlatInterval<SpannerId>;
    using IdIntervalList = FlatIntervalIndex<SpannerId>::IntervalList;

    struct ConstIterator {
        using value_type = loia::Pair<int, Spanner *>;
        using difference_type = loia::isize;
        using reference = value_type;

        struct ArrowProxy {
            value_type value;

            inline const value_type *operator->() const noexcept { return &value; }
        };

        using pointer = ArrowProxy;

        ConstIterator() noexcept = default;

        inline ConstIterator(StorageMap::const_iterator it, StorageMap::const_iterator end, const Score *score) noexcept
            : it_(it), end_(end), score_(score) {
            skip_dead();
        }

        inline value_type operator*() const noexcept { return {it_->first, resolve_spanner(score_, it_->second)}; }

        inline ArrowProxy operator->() const noexcept { return ArrowProxy{**this}; }

        inline ConstIterator &operator++() noexcept {
            ++it_;
            skip_dead();
            return *this;
        }

        inline ConstIterator operator++(int) noexcept {
            ConstIterator prev = *this;
            ++*this;
            return prev;
        }

        inline bool operator==(const ConstIterator &other) const noexcept { return it_ == other.it_; }

    private:
        inline void skip_dead() noexcept {
            while (it_ != end_ && !resolve_spanner(score_, it_->second)) {
                ++it_;
            }
        }

        StorageMap::const_iterator it_{};
        StorageMap::const_iterator end_{};
        const Score *score_ = nullptr;
    };

    struct MapView {
        const StorageMap *storage = nullptr;
        const Score *score = nullptr;

        inline ConstIterator begin() const noexcept {
            return storage ? ConstIterator(storage->cbegin(), storage->cend(), score) : ConstIterator{};
        }

        inline ConstIterator end() const noexcept {
            return storage ? ConstIterator(storage->cend(), storage->cend(), score) : ConstIterator{};
        }

        inline ConstIterator cbegin() const noexcept { return begin(); }

        inline ConstIterator cend() const noexcept { return end(); }

        inline ConstIterator find(int tick) const noexcept {
            if (!storage) return {};
            auto it = storage->find(tick);
            while (it != storage->cend() && it->first == tick && !resolve_spanner(score, it->second)) {
                ++it;
            }
            if (it == storage->cend() || it->first != tick) {
                return end();
            }
            return ConstIterator(it, storage->cend(), score);
        }

        inline ConstIterator lower_bound(int tick) const noexcept {
            return storage ? ConstIterator(storage->lower_bound(tick), storage->cend(), score) : ConstIterator{};
        }

        inline ConstIterator upper_bound(int tick) const noexcept {
            return storage ? ConstIterator(storage->upper_bound(tick), storage->cend(), score) : ConstIterator{};
        }

        inline loia::usize size() const noexcept { return storage ? storage->size() : 0; }

        inline bool empty() const noexcept { return !storage || storage->empty(); }
    };

    using Map = MapView;

    inline explicit SpannerMap(const Score *score = nullptr) noexcept : score_(score) {}

    IntervalList find_contained(int start, int stop, bool exclude_collisions = false) const;
    IntervalList find_overlapping(int start, int stop, bool exclude_collisions = false) const;

    template <typename Visit>
    void for_each_overlapping(int start, int stop, Visit &&visit, bool exclude_collisions = false) const {
        LOIA_DEBUG_ASSERT(!dirty_);
        (exclude_collisions ? collision_free_index_ : index_).for_each_overlapping(start, stop, [&](const IdInterval &iv) {
            if (auto *sp = resolve_spanner(score_, iv.value)) {
                Interval resolved;
                resolved.start = iv.start;
                resolved.stop = iv.stop;
                resolved.value = sp;
                visit(resolved);
            }
        });
    }

    // Editing may need a snapshot before the outer publication boundary.
    inline IntervalList find_overlapping(int start, int stop, bool exclude_collisions = false) {
        publish_index();
        return static_cast<const SpannerMap &>(*this).find_overlapping(start, stop, exclude_collisions);
    }

    inline IntervalList find_contained(int start, int stop, bool exclude_collisions = false) {
        publish_index();
        return static_cast<const SpannerMap &>(*this).find_contained(start, stop, exclude_collisions);
    }

    inline MapView map() const noexcept { return MapView{&map_, score_}; }

    inline const StorageMap &id_map() const noexcept { return map_; }

    void collect_intervals(IdIntervalList &regular_intervals, IdIntervalList &collision_free_intervals) const;

    inline ConstIterator begin() const noexcept { return map().begin(); }

    inline ConstIterator end() const noexcept { return map().end(); }

    inline ConstIterator cbegin() const noexcept { return map().cbegin(); }

    inline ConstIterator cend() const noexcept { return map().cend(); }

    inline bool empty() const noexcept { return map_.empty(); }

    inline loia::usize size() const noexcept { return map_.size(); }

    inline bool contains(SpannerId id) const noexcept { return members_.contains(id); }

    inline loia::Optional<int> registered_tick(SpannerId id) const noexcept {
        const auto it = members_.find(id);
        if (it == members_.end()) return loia::nullopt;
        return it->second.first_tick;
    }

    void add_spanner(Spanner *s);
    bool remove_spanner(Spanner *s);

    inline void clear() {
        map_.clear();
        members_.clear();
        index_.clear();
        collision_free_index_.clear();
        dirty_ = false;
    }

    inline void update() {
        dirty_ = true;
        if (!defer_depth_) publish_index();
    }

    void publish_index();
#ifndef NDEBUG
    void dump() const;
#endif

private:
    friend struct CheckpointAccess;
    static Spanner *resolve_spanner(const Score *score, SpannerId id) noexcept;
    IntervalList resolve_intervals(const IdIntervalList &ids) const;

    const Score *score_ = nullptr;
    StorageMap map_;

    // Keep the stored key: set_tick can move a spanner before normalization rekeys it.
    struct Membership {
        int first_tick = 0;
        loia::usize count = 0;
    };

    loia::HashMap<SpannerId, Membership> members_;
    void index_member(SpannerId id, int tick);
    FlatIntervalIndex<SpannerId> index_;
    FlatIntervalIndex<SpannerId> collision_free_index_;
    friend struct SpannerMapBatchScope;
    loia::usize defer_depth_ = 0;
    bool dirty_ = false;
};

struct SpannerMapBatchScope {
    inline explicit SpannerMapBatchScope(SpannerMap &map) noexcept : map_(&map) { ++map_->defer_depth_; }

    SpannerMapBatchScope(const SpannerMapBatchScope &) = delete;
    SpannerMapBatchScope &operator=(const SpannerMapBatchScope &) = delete;

    inline SpannerMapBatchScope(SpannerMapBatchScope &&other) noexcept : map_(other.map_) { other.map_ = nullptr; }

    inline ~SpannerMapBatchScope() {
        if (map_ && --map_->defer_depth_ == 0) map_->publish_index();
    }
private:
    SpannerMap *map_;
};
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   SkylineLine
//---------------------------------------------------------

struct SkylineLine {
    inline SkylineLine(bool n) : is_north_(n) {}

    void add(const ShapeElement &r);

    inline void add(const RectF &r, const EngravingItem *item) { add(ShapeElement(r, item)); }

    inline void add(const RectF &r, const EngravingItem *item, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, item, type, ignore_for_layout, visible));
    }

    void add(const Shape &s);

    template <typename Predicate>
    inline bool remove_if(Predicate p) {
        return shape_.remove_if(p);
    }

    SkylineLine get_filtered_copy(loia::FnRef<bool(const ShapeElement &)> filter_out) const;

    void clear();
    // TODO: avoid passing down minHorizontalClearance (in future it must be done
    // item-by-item similar to what we do for horizontal spacing)
    double min_distance(const SkylineLine &, double min_horizontal_clearance = 0.0) const;
    double min_distance_to_shape_above(const Shape &, double min_horizontal_clearance = 0.0) const;
    double min_distance_to_shape_below(const Shape &, double min_horizontal_clearance = 0.0) const;
    double vertical_clearance_above(const Shape &shape_above) const;
    double vertical_clearance_below(const Shape &shape_below) const;
    double max() const;
    bool valid() const;

    SkylineLine &translate_y(double y);

    double top(double start_x = -loia::max_value<double>(), double end_x = loia::max_value<double>());
    double bottom(double start_x = -loia::max_value<double>(), double end_x = loia::max_value<double>());

    inline bool is_north() const { return is_north_; }

    inline const loia::Vec<ShapeElement> &elements() const { return shape_.elements(); }

    inline loia::Vec<ShapeElement> &elements() { return shape_.elements(); }

private:
    double staff_lines_top_at_x(double x) const;
    double staff_lines_bottom_at_x(double x) const;

private:
    const bool is_north_;
    Shape shape_;

    struct StaffLineEdge {
        double top = 0.0;
        double bottom = 0.0;

        inline StaffLineEdge(double t, double b) : top(t), bottom(b) {}
    };

    loia::BTreeMap<double, StaffLineEdge> staff_line_edges_;

    inline bool has_valid_staff_line_edges() const { return !staff_line_edges_.empty(); }
};

//---------------------------------------------------------
//   Skyline
//---------------------------------------------------------

struct Skyline {
private:
    SkylineLine north_value;
    SkylineLine south_value;

public:
    inline Skyline() : north_value(true), south_value(false) {}

    void clear();
    void add(const Shape &s);
    void add(const ShapeElement &r);

    inline void add(const RectF &r, const EngravingItem *item) { add(ShapeElement(r, item)); }

    inline void add(const RectF &r, const EngravingItem *item, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, item, type, ignore_for_layout, visible));
    }

    // TODO: avoid passing down minHorizontalClearance (in future it must be done
    // item-by-item similar to what we do for horizontal spacing)
    double min_distance(const Skyline &, double min_horizontal_clearance = 0.0) const;

    inline SkylineLine &north() { return north_value; }

    inline SkylineLine &south() { return south_value; }

    inline const SkylineLine &north() const { return north_value; }

    inline const SkylineLine &south() const { return south_value; }
};
} // namespace engrave::score
