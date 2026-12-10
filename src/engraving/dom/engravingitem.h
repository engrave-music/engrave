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
#include <loia/math.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../infrastructure/ld_access.h"
#include "../infrastructure/shape.h"
#include "../infrastructure/skyline.h"
#include "../types/fraction.h"
#include "../types/symid.h"
#include "../types/types.h"
#include "authoredoverride.h"
#include "draw/types/color.h"
#include "draw/types/geometry.h"
#include "engravingobject.h"

namespace muse::draw {
struct Painter;
} // namespace muse::draw

#define DECLARE_LAYOUTDATA_METHODS(Class)                                                                             \
    inline const LayoutData *ldata() const { return static_cast<const Class::LayoutData *>(EngravingItem::ldata()); } \
    inline LayoutData *mutldata() { return static_cast<Class::LayoutData *>(EngravingItem::mutldata()); }

namespace mu::engraving::rendering::score {
struct ScoreRenderer;
struct LayoutDataStore;
} // namespace mu::engraving::rendering::score

namespace mu::engraving {
struct EngravingConfiguration;
struct System;

template <typename T>
inline void dump(const ld_field<T> &f, loia::String &out) {
    if (f.has_value()) {
        dump(f.value(), out);
    } else {
        out += "no value";
    }
}

struct Factory;
struct XmlReader;

enum class Pid : short;
struct StaffType;

enum class ElementFlag {
    NOTHING = 0x00000000,
    COMPOSITION = 0x00000008, // true if element is part of another element
    ON_STAFF = 0x00000010,
    GENERATED = 0x00000040,
    INVISIBLE = 0x00000080,
    NO_AUTOPLACE = 0x00000100,
    SYSTEM = 0x00000200,
    PLACE_ABOVE = 0x00000400,
    SIZE_SPATIUM_DEPENDENT = 0x00000800,

    // measure flags
    REPEAT_END = 0x00001000,
    REPEAT_START = 0x00002000,
    REPEAT_JUMP = 0x00004000,
    EXCLUDE_FROM_NUMBERING = 0x00008000,
    LINE_BREAK = 0x00010000,
    PAGE_BREAK = 0x00020000,
    SECTION_BREAK = 0x00040000,
    NO_BREAK = 0x00080000,
    HEADER = 0x00100000,
    TRAILER = 0x00200000, // also used in segment
    COURTESY_KEYSIG = 0x00400000,
    COURTESY_TIMESIG = 0x00800000,
    COURTESY_CLEF = 0x01000000,

    // segment flags
    ENABLED = 0x02000000, // used for segments
    EMPTY = 0x04000000,
    END_OF_MEASURE_CHANGE = 0x10000000,
    LAYOUT_COPY = 0x20000000,
};

typedef muse::Flags<ElementFlag> ElementFlags;
DECLARE_OPERATORS_FOR_FLAGS(ElementFlags)

enum class KerningType : unsigned char {
    KERNING,
    NON_KERNING,
    KERN_UNTIL_LEFT_EDGE,
    KERN_UNTIL_CENTER,
    KERN_UNTIL_RIGHT_EDGE,
    SAME_VOICE_LIMIT,
    ALLOW_COLLISION,
};

// The default stacking order of an element type. Saved scores store z only when it
// differs from this default, so the value is pinned to the ElementType ordinals of
// ea2b00ee48 (times 100) and must not move when enumerators are added or deleted.
int default_z(ElementType type);

struct SnapNode {
    static constexpr loia::u32 no_segment = ~loia::u32{0};

    EngravingItem *item = nullptr;
    loia::u32 seg_idx = no_segment;

    inline bool is_segment() const noexcept { return seg_idx != no_segment; }

    inline explicit operator bool() const noexcept { return item != nullptr; }

    bool operator==(const SnapNode &) const noexcept = default;
};

SnapNode snap_node_before(const SnapNode &node);
SnapNode snap_node_after(const SnapNode &node);
const System *snap_node_system(const SnapNode &node);
void connect_snap_nodes(SnapNode before, SnapNode after);
void disconnect_snap_before(SnapNode node);
void disconnect_snap_after(SnapNode node);
void disconnect_snap_node(SnapNode node);
void clear_snap_peer_links(SnapNode self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
void remap_snap_peer_links(SnapNode old_self, SnapNode new_self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
void scan_connected_snap_chain(SnapNode start, const System *system, loia::FnRef<void(SnapNode)> func);

struct ItemLayoutData {

    struct SharingLinks {
        EngravingItem *shared_item = nullptr;
        loia::Vec<EngravingItem *> origin_items;
    };

    SharingLinks sharing_links;
    ~ItemLayoutData() = default;

    // Non-virtual: Articulation::LayoutData shadows reset() for ARTICULATION, ORNAMENT, and TAPPING.
    // Generic EngravingItem* callers must dispatch explicitly (see passresetlayoutdata.cpp).
    inline void reset() {
        clear_shape();
        clear_mask();
        //! NOTE Temporary removed, have problems, need investigation
        //pos_.reset();
    }

    // Non-virtual: shadowed by Accidental::LayoutData and BeamBase::LayoutData (BEAM, TREMOLO_TWOCHORD).
    // Generic EngravingItem* callers must dispatch explicitly (see measurelayout.cpp).
    inline bool is_valid() const { return has_shape_ && shape_.bbox().is_valid(); }

    inline bool is_skip_draw() const { return is_skip_draw_; }

    inline void set_is_skip_draw(bool val) { is_skip_draw_ = val; }

    inline double mag() const { return mag_; }

    inline void set_mag(double val) { mag_ = val; }

    inline bool is_set_pos() const { return has_pos_; }

    inline const PointF &pos([[maybe_unused]] LdAccess mode = LdAccess::CHECK) const { return pos_; }

    inline void set_pos(const PointF &p) { do_set_pos(p.x(), p.y()); }

    inline void set_pos(double x, double y) { do_set_pos(x, y); }

    inline void set_pos_x(double x) { do_set_pos(x, pos(LdAccess::MAYBE_NOTINITED).y()); }

    inline void set_pos_y(double y) { do_set_pos(pos(LdAccess::MAYBE_NOTINITED).x(), y); }

    inline void move(const PointF &p) {
        do_set_pos(pos(LdAccess::MAYBE_NOTINITED).x() + p.x(), pos(LdAccess::MAYBE_NOTINITED).y() + p.y());
    }

    inline void move_x(double x) { do_set_pos(pos(LdAccess::MAYBE_NOTINITED).x() + x, pos(LdAccess::MAYBE_NOTINITED).y()); }

    inline void move_y(double y) { do_set_pos(pos(LdAccess::MAYBE_NOTINITED).x(), pos(LdAccess::MAYBE_NOTINITED).y() + y); }

    inline bool is_set_bbox() const { return has_shape_; }

    inline void clear_bbox() { clear_shape(); }

    RectF bbox(LdAccess mode = LdAccess::CHECK) const;

    inline bool is_set_shape() const { return has_shape_; }

    inline void clear_shape() {
        shape_ = Shape();
        has_shape_ = false;
    }

    Shape shape(LdAccess mode = LdAccess::CHECK) const;
    void append_shape(Shape &dst, const PointF &offset) const;
    bool intersects_shape_translated(const PointF &offset, const ItemLayoutData &other, const PointF &other_offset) const;

    Shape &reset_composite_shape();

    void set_shape(const Shape &sh);

    void set_bbox(const RectF &r);

    inline void set_bbox(double x, double y, double w, double h) { set_bbox(RectF(x, y, w, h)); }

    inline void add_bbox(const RectF &r) {
        DO_ASSERT(!loia::is_nan(r.x()) && !loia::is_inf(r.x()));
        DO_ASSERT(!loia::is_nan(r.y()) && !loia::is_inf(r.y()));
        DO_ASSERT(!loia::is_nan(r.width()) && !loia::is_inf(r.width()));
        DO_ASSERT(!loia::is_nan(r.height()) && !loia::is_inf(r.height()));

        //DO_ASSERT(!isShapeComposite());
        mut_shape().add_b_box(r);
    }

    inline void set_height(double v) {
        RectF r = bbox();
        r.set_height(v);
        set_bbox(r);
    }

    inline void set_width(double v) {
#ifndef NDEBUG
        set_width_debug_hook(v);
#endif
        RectF r = bbox();
        r.set_width(v);
        set_bbox(r);
    }

    inline bool is_set_mask() const { return has_mask_; }

    inline void clear_mask() {
        mask_.clear();
        has_mask_ = false;
    }

    inline void set_mask(loia::Vec<RectF> m) {
        mask_ = loia::move(m);
        has_mask_ = true;
    }

    inline const loia::Vec<RectF> &mask() const { return mask_; }

    void connect_snapped_before(SnapNode before);
    void disconnect_snapped_before();
    void connect_snapped_after(SnapNode after);
    void disconnect_snapped_after();

    inline void disconnect_snapped_items() {
        disconnect_snapped_before();
        disconnect_snapped_after();
    }

    inline SnapNode snapped_before() const noexcept { return {snapped_before_item_, decode_snap_seg(snapped_before_seg_)}; }

    inline SnapNode snapped_after() const noexcept { return {snapped_after_item_, decode_snap_seg(snapped_after_seg_)}; }

    void dump(loia::String &out) const;

protected:

    inline void sup_dump([[maybe_unused]] loia::String &out) const {}

#ifndef NDEBUG
    void do_set_pos_debug_hook(double x, double y);
    void set_width_debug_hook(double w);
#endif

    inline void do_set_pos(double x, double y) {
#ifndef NDEBUG
        do_set_pos_debug_hook(x, y);
#endif
        pos_.set_x(x);
        pos_.set_y(y);
        has_pos_ = true;
    }

    Shape &mut_shape();

    inline loia::Vec<RectF> &mut_mask() {
        has_mask_ = true;
        return mask_;
    }

    inline bool is_shape_composite() const { return has_shape_ && shape_.is_composite(); }

private:

    struct ShapeOffset {
        const PointF &position;
        const ShapeOffset *outer = nullptr;
    };

    LdAccess shape_access() const;
    void append_shape(Shape &dst, const ShapeOffset &offset) const;
    bool has_shape_parentheses() const;

protected:

    friend struct EngravingItem;
    friend struct rendering::score::LayoutDataStore;
    friend void set_snap_before_raw(SnapNode node, SnapNode value);
    friend void set_snap_after_raw(SnapNode node, SnapNode value);
    friend void clear_snap_peer_links(SnapNode self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
    friend void remap_snap_peer_links(SnapNode old_self, SnapNode new_self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;

    static constexpr loia::u16 k_no_snap_seg = static_cast<loia::u16>(~loia::u16{0});

    static constexpr loia::u32 decode_snap_seg(loia::u16 v) noexcept {
        return v == k_no_snap_seg ? SnapNode::no_segment : static_cast<loia::u32>(v);
    }

    static constexpr loia::u16 encode_snap_seg(loia::u32 v) noexcept {
        return v == SnapNode::no_segment ? k_no_snap_seg : static_cast<loia::u16>(v);
    }

    inline void set_snapped_before_raw(SnapNode v) noexcept {
        snapped_before_item_ = v.item;
        snapped_before_seg_ = encode_snap_seg(v.seg_idx);
    }

    inline void set_snapped_after_raw(SnapNode v) noexcept {
        snapped_after_item_ = v.item;
        snapped_after_seg_ = encode_snap_seg(v.seg_idx);
    }

    void note_shape_written() noexcept;

    const EngravingItem *item_ = nullptr;
    bool is_skip_draw_ : 1 = false;
    bool has_pos_ : 1 = false;
    bool has_shape_ : 1 = false;
    bool has_mask_ : 1 = false;
    loia::u16 snapped_before_seg_ = k_no_snap_seg;
    loia::u16 snapped_after_seg_ = k_no_snap_seg;
    double mag_ = 1.0; // standard magnification (derived value)
    PointF pos_;       // Reference position, relative to _parent, set by autoplace
    Shape shape_;
    loia::Vec<RectF> mask_;

    EngravingItem *snapped_before_item_ = nullptr;
    EngravingItem *snapped_after_item_ = nullptr;
};

static_assert(!__is_polymorphic(ItemLayoutData));
static_assert(sizeof(void *) != 8 || sizeof(loia::Vec<int>) != 24 || sizeof(ItemLayoutData) <= 144);

///     \brief Base class of score layout elements
///
///     The EngravingItem class is the base class of all
///     score layout elements.

struct EngravingItem : EngravingObject {
private:
    M_PROPERTY2(bool, is_position_linked_to_master, set_position_linked_to_master, true)
    M_PROPERTY2(bool, is_appearance_linked_to_master, set_appearance_linked_to_master, true)
    M_PROPERTY2(bool, exclude_from_other_parts, set_exclude_from_other_parts, false)
    bool exclude_vertical_align_ = false;
    static constexpr loia::u32 invalid_layout_slot = ~loia::u32{0};
    loia::u32 layout_slot_ = invalid_layout_slot;

public:
    using LayoutData = ItemLayoutData;
    using SharingLinks = LayoutData::SharingLinks;

    ~EngravingItem();

    void clear_dom_links_for_rollback() noexcept;

    EngravingItem &operator=(const EngravingItem &) = delete;

    EngravingItem *clone_item() const;
    EngravingItem *clone_layout_item() const;

    template <typename Self>
    auto clone(this const Self &self) -> loia::remove_cvref_t<Self> * {
        return static_cast<loia::remove_cvref_t<Self> *>(self.clone_item());
    }

    template <typename Self>
    auto clone_layout(this const Self &self) -> loia::remove_cvref_t<Self> * {
        return static_cast<loia::remove_cvref_t<Self> *>(self.clone_layout_item());
    }

    EngravingItem *linked_clone();
    EngravingItem *linked_clone_impl();

    void delete_later();

    //! Item-typed variant of ownershipParent(); additionally null when the
    //! owner is not an item.
    inline EngravingItem *ownership_parent_item() const noexcept {
        EngravingObject *p = ownership_parent();
        return (p && p->is_engraving_item()) ? static_cast<EngravingItem *>(p) : nullptr;
    }

    //! The parent in the visual hierarchy, which positions are relative to.
    //! Defaults to the owner; overridden where placement differs from ownership
    //! (e.g. measures are placed on systems, but not owned by them).
    EngravingItem *layout_parent() const;
    EngravingItem *layout_parent_impl() const;
    static void notify_layout_parent_observer(const EngravingItem *item) noexcept;

    // A display-only clone; it never owns source identity or semantic caches.
    inline bool is_layout_copy() const { return flag(ElementFlag::LAYOUT_COPY); }

    inline void set_layout_copy(bool value) {
        if (value) LOIA_DEBUG_ASSERT(is_layout_owned());
        set_flag(ElementFlag::LAYOUT_COPY, value);
    }

    EngravingConfiguration *configuration() const;
    rendering::score::ScoreRenderer *renderer() const;

    EngravingItem *find_ancestor(ElementType t);
    const EngravingItem *find_ancestor(ElementType t) const;

    Measure *find_measure();
    const Measure *find_measure() const;
    MeasureBase *find_measure_base();
    const MeasureBase *find_measure_base() const;

    //!Note muse::Returns basic representative for the current element.
    //!     For example: notes->chord, chords->beam, etc.
    EngravingItem *element_base() const;

    inline EngravingItem *element_base_impl() const { return const_cast<EngravingItem *>(this); }

    double spatium() const;
    double default_spatium() const;

    inline void set_flag(ElementFlag f, bool v) {
        if (v) {
            flags_ |= f;
        } else {
            flags_ &= ~ElementFlags(f);
        }
    }

    inline void set_flag(ElementFlag f, bool v) const {
        if (v) {
            flags_ |= f;
        } else {
            flags_ &= ~ElementFlags(f);
        }
    }

    inline bool flag(ElementFlag f) const { return flags_ & f; }

    inline bool visible() const { return !flag(ElementFlag::INVISIBLE); }

    void set_visible(bool f);
    void set_visible_impl(bool f);
    bool display_visible() const;

    inline bool size_is_spatium_dependent_impl() const { return !flag(ElementFlag::SIZE_SPATIUM_DEPENDENT); }

    inline void set_size_is_spatium_dependent(bool v) { set_flag(ElementFlag::SIZE_SPATIUM_DEPENDENT, !v); }

    bool offset_is_spatium_dependent_impl() const;

    PointF default_pos() const;
    PointF default_pos_impl() const;
    Sid default_pos_sid() const;

    PlacementV placement() const;
    PlacementV placement_impl() const;

    inline void set_placement(PlacementV val) { set_flag(ElementFlag::PLACE_ABOVE, !bool(val)); }

    inline bool place_above() const { return placement() == PlacementV::ABOVE; }

    inline bool place_below() const { return placement() == PlacementV::BELOW; }

    bool place_multiple() const;

    inline bool generated() const { return flag(ElementFlag::GENERATED); }

    inline void set_generated(bool val) { set_flag(ElementFlag::GENERATED, val); }

    inline Spatium min_distance() const { return min_distance_; }

    inline void set_min_distance(Spatium v) { min_distance_ = v; }

    PointF system_pos() const;
    PointF page_pos() const; ///< position in page coordinates
    PointF page_pos_impl() const;
    PointF canvas_pos() const; ///< position in canvas coordinates
    PointF canvas_pos_impl() const;
    double page_x() const;
    double canvas_x() const;

    inline PointF map_from_canvas(const PointF &p) const { return p - canvas_pos(); }

    inline PointF map_to_canvas(const PointF &p) const { return p + canvas_pos(); }

    inline const PointF &offset() const { return offset_; }

    void set_offset(const PointF &o);

    inline void set_offset_impl(const PointF &o) { offset_ = o; }

    inline void set_offset(double x, double y) { offset_.set_x(x), offset_.set_y(y); }

    inline PointF &roffset() { return offset_; }

    inline real_t &rxoffset() { return offset_.rx(); }

    inline real_t &ryoffset() { return offset_.ry(); }

    Fraction tick() const;
    Fraction tick_impl() const;
    Fraction rtick() const;
    Fraction rtick_impl() const;

    Fraction beat() const;

    inline bool is_nudged() const { return !offset_.is_null(); }

    bool intersects(const RectF &r) const;

    track_idx_t track() const;
    void set_track(track_idx_t val);
    void set_track_impl(track_idx_t val);

    int z() const;
    void set_z(int val);

    inline void set_z_impl(int val) { z_ = val; }

    staff_idx_t staff_idx() const;
    void set_staff_idx(staff_idx_t val);
    staff_idx_t effective_staff_idx() const; // for system objects migrating
    staff_idx_t effective_staff_idx_impl() const;
    staff_idx_t effective_staff_idx_on_system(const System *system) const;
    bool is_top_system_object() const;
    staff_idx_t v_staff_idx() const;
    staff_idx_t v_staff_idx_impl() const;
    voice_idx_t voice() const;
    void set_voice(voice_idx_t v);
    Staff *staff() const noexcept;

    inline bool has_staff() const noexcept { return track_ != muse::nidx; }

    const StaffType *staff_type() const;
    bool on_tab_staff() const;
    bool on_jianpu_staff() const;
    Part *part() const;
    Part *origin_part() const; // Delegates to an origin part for items in shared parts

    void add(EngravingItem *);
    void add_impl(EngravingItem *);
    void remove(EngravingItem *);
    void remove_impl(EngravingItem *);

    void added();

    inline void added_impl() {}

    void removed();

    inline void removed_impl() {}

    void change(EngravingItem *o, EngravingItem *n);
    void change_impl(EngravingItem *o, EngravingItem *n);

    void spatium_changed(double old_value, double new_value);
    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);
    void local_spatium_changed(double old_value, double new_value);
    void local_spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    // debug functions
    void dump() const;
    void dump_impl() const;

    void set_color(const Color &c);
    void set_color_impl(const Color &c);
    Color color() const;
    Color color_impl() const;
    Color cur_color() const;
    Color cur_color_impl() const;

    void add_element_linked(EngravingItem *element, bool add_to_linked_staves = true);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    bool collect_for_drawing() const;
    bool collect_for_drawing_impl() const;

    void reset_impl(); // reset all properties & position to default

    double mag_s() const;

    bool is_printable() const;
    bool is_playable() const;
    bool is_playable_impl() const;

    double absolute_from_spatium(const Spatium &sp) const;

    inline double absolute_from_spatium_impl(const Spatium &sp) const { return sp.val() * spatium(); }

    bool system_flag() const;

    inline bool system_flag_impl() const { return flag(ElementFlag::SYSTEM); }

    inline void set_system_flag(bool v) const { set_flag(ElementFlag::SYSTEM, v); }

    bool is_system_object_below_bottom_staff() const;
    bool is_system_object_below_bottom_staff_impl() const;

    inline bool header() const { return flag(ElementFlag::HEADER); }

    inline void set_header(bool v) { set_flag(ElementFlag::HEADER, v); }

    inline bool trailer() const { return flag(ElementFlag::TRAILER); }

    inline void set_trailer(bool val) { set_flag(ElementFlag::TRAILER, val); }

    inline bool composition() const { return flag(ElementFlag::COMPOSITION); }

    inline void set_composition(bool v) const { set_flag(ElementFlag::COMPOSITION, v); }

    inline bool enabled() const { return flag(ElementFlag::ENABLED); }

    inline void set_enabled(bool val) { set_flag(ElementFlag::ENABLED, val); }

    bool autoplace() const;

    void set_autoplace(bool v);

    inline void set_autoplace_impl(bool v) { set_flag(ElementFlag::NO_AUTOPLACE, !v); }

    inline bool add_to_skyline() const {
        return !(flags_ & (ElementFlag::INVISIBLE | ElementFlag::NO_AUTOPLACE)) && !ldata()->is_skip_draw();
    }

    inline bool exclude_vertical_align() const { return exclude_vertical_align_; }

    inline void set_exclude_vertical_align(bool v) { exclude_vertical_align_ = v; }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    PropertyValue property_default_impl(Pid) const;
    PropertyValue property_default_with_style(Pid pid, Sid sid) const;

    bool custom(Pid) const;
    bool is_user_modified() const;
    bool is_user_modified_impl() const;

    void draw_symbol(SymId id, muse::draw::Painter *p, const PointF &o = PointF(), double scale = 1.0) const;
    void draw_symbols(const SymIdList &, muse::draw::Painter *p, const PointF &o = PointF(), double scale = 1.0) const;
    void draw_symbols(const SymIdList &, muse::draw::Painter *p, const PointF &o, const SizeF &scale) const;
    double sym_height(SymId id) const;
    double sym_width(SymId id) const;
    double sym_width(const SymIdList &) const;
    RectF sym_bbox(SymId id) const;
    RectF sym_bbox(const SymIdList &) const;
    Shape sym_shape_with_cutouts(SymId id) const;
    Shape sym_shape_with_cutouts_impl(SymId id) const;

    PointF sym_smufl_anchor(SymId sym_id, SmuflAnchorId anchor_id) const;

    double sym_advance(SymId id) const;
    bool sym_is_valid(SymId id) const;

    bool concert_pitch() const;

    void trigger_layout() const;
    void trigger_layout_impl() const;
    void trigger_layout_all() const;
    void trigger_layout_to_end() const;

    double style_p(Sid idx) const;

    void set_parentheses_mode(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);
    void set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);
    ParenthesesMode parentheses_mode() const;

    Parenthesis *paren(const DirectionH &dir) const;

    inline Parenthesis *left_paren() const noexcept { return resolve_dom_handle(score_, left_parenthesis_); }

    inline Parenthesis *right_paren() const noexcept { return resolve_dom_handle(score_, right_parenthesis_); }

    inline ParenthesisId left_paren_id() const noexcept { return left_parenthesis_; }

    inline ParenthesisId right_paren_id() const noexcept { return right_parenthesis_; }

    void set_left_paren(Parenthesis *paren);

    void set_right_paren(Parenthesis *paren);

    struct BarBeat {
        int bar = 0;
        int displayed_bar = 0;
        double beat = 0.0;
    };

    BarBeat barbeat() const;

    EngravingItem *find_linked_in_score(const Score *score) const;
    EngravingItem *find_linked_in_score_impl(const Score *score) const;
    EngravingItem *find_linked_in_staff(const Staff *staff) const;

    const LayoutData *ldata() const;
    LayoutData *mutldata();

    double mag() const;
    double mag_impl() const;

    // Storage belongs only to elements explicitly touched by layout/mutators.
    inline bool has_layout_data() const { return layout_data_ != nullptr; }

    bool is_layout_data_current() const;

    void scan_connected_items_in_snapping_chain(const System *system, loia::FnRef<void(SnapNode)> func) const;

    inline Shape shape(LdAccess mode = LdAccess::CHECK) const { return ldata()->shape(mode); }

    inline void append_shape(Shape &dst, const PointF &offset) const { ldata()->append_shape(dst, offset); }

    double base_line() const;

    inline double base_line_impl() const { return -height(); }

    inline RectF page_bounding_rect(LdAccess mode = LdAccess::CHECK) const { return ldata()->bbox(mode).translated(page_pos()); }

    inline RectF canvas_bounding_rect(LdAccess mode = LdAccess::CHECK) const { return ldata()->bbox(mode).translated(canvas_pos()); }

    PointF staff_offset() const;
    PointF staff_offset_impl() const;

    inline double staff_offset_y() const { return staff_offset().y(); }

    bool is_property_linked_to_master(Pid id) const;
    bool is_property_linked_to_master_impl(Pid id) const;
    bool is_unlinked_from_master() const;
    bool is_unlinked_from_master_impl() const;
    void unlink_property_from_master(Pid id);
    void relink_properties_to_master(PropertyGroup prop_group);
    void relink_property_to_master(Pid property_id);
    PropertyPropagation property_propagation(const EngravingItem *destination_item, Pid property_id) const;

    bool can_be_excluded_from_other_parts() const;

    void manage_exclusion_from_parts(bool exclude);
    void manage_exclusion_from_parts_impl(bool exclude);

    EngravingItem *shared_item() const;
    const loia::Vec<EngravingItem *> &origin_items() const;
    static void connect_shared_item(EngravingItem *shared_item, EngravingItem *origin_item);
    static void disconnect_shared_item(EngravingItem *shared_item, EngravingItem *origin_item);
    static void disconnect_all_origin_items(EngravingItem *shared_item);
    static void disconnect_shared_tree(EngravingItem *item);

    bool is_before(const EngravingItem *item) const;
    bool is_before_impl(const EngravingItem *item) const;

    /** The staff this item would be centered against if it were centered between staves, or
     * nullptr if there is none. `system` limits the search to the staves visible on that
     * system; if null, the system this item is laid out on is used.
     */
    const Staff *staff_to_center_against(bool above, const System *system = nullptr) const;

    //! --- Old Interface ---
    inline void setbbox(const RectF &r) { mutldata()->set_bbox(r); }

    inline double height() const { return ldata()->bbox().height(); }

    inline void set_height(double v) { mutldata()->set_height(v); }

    inline double width(LdAccess mode = LdAccess::CHECK) const { return ldata()->bbox(mode).width(); }

    inline void set_width(double v) { mutldata()->set_width(v); }

    inline const PointF pos() const { return ldata()->pos() + offset_; }

    inline double x() const {
        const double layout_x = ldata()->pos().x();
        return is_segment() ? layout_x : layout_x + offset_.x();
    }

    inline double y() const { return ldata()->pos().y() + offset_.y(); }

    inline void set_pos(double x, double y) { mutldata()->set_pos(x, y); }

    inline void set_pos(const PointF &p) { set_pos(p.x(), p.y()); }

    void move(const PointF &s);

    inline void move_impl(const PointF &s) { mutldata()->move(s); }

    bool allow_time_anchor() const;

    bool has_voice_assignment_properties() const;

    bool applies_to_all_voices_in_instrument() const;
    void set_initial_track_and_voice_assignment(track_idx_t track, bool cur_voice_only_override);
    void check_voice_assignment_compatible_with_track();
    bool element_applies_to_track(const track_idx_t ref_track) const;
    bool element_applies_to_track_impl(const track_idx_t ref_track) const;
    void set_placement_based_on_voice_assignment(DirectionV styled_direction);
    PlacementV placement_based_on_voice_assignment(DirectionV styled_direction) const;
    PlacementV directed_placement() const;
    //! ---------------------

protected:
    EngravingItem(const ElementType &type, EngravingObject *parent = nullptr, ElementFlags = ElementFlag::NOTHING);
    EngravingItem(const EngravingItem &, bool link = false);
    EngravingItem(ElementType type, const EngravingItem &, bool link = false);
    void release_layout_data();

    inline rendering::score::LayoutDataStore *bound_layout_store() const noexcept { return layout_store_; }

    int z_ = 0;
    Color color_; // element color attribute

private:
    mutable ElementFlags flags_;

protected:
    track_idx_t track_ = muse::nidx; // staffIdx * VOICES + voice

    static bool element_applies_to_track(const track_idx_t element_track, const track_idx_t ref_track,
                                         const VoiceAssignment voice_assignment, const Part *part);

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct ItemLayoutData;
    friend struct rendering::score::LayoutDataStore;
    friend struct EngravingObject;
    friend void clear_snap_peer_links(SnapNode self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
    friend void remap_snap_peer_links(SnapNode old_self, SnapNode new_self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
    void transfer_layout_data(Score *destination);

    SharingLinks &mut_sharing_links();

    PointF offset_; // offset from reference position, set by autoplace or user

    Spatium min_distance_; // autoplace min distance

    LayoutData *layout_data_ = nullptr;
    rendering::score::LayoutDataStore *layout_store_ = nullptr; // borrowed; runtime owns payloads

    ParenthesisId left_parenthesis_{};
    ParenthesisId right_parenthesis_{};
    void set_has_left_parenthesis(bool v, bool add_to_linked = true, bool generated = false);
    void set_has_right_parenthesis(bool v, bool add_to_linked = true, bool generated = false);
};

inline EngravingItem *to_engraving_item(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_engraving_item());
    return static_cast<EngravingItem *>(e);
}

inline const EngravingItem *to_engraving_item(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_engraving_item());
    return static_cast<const EngravingItem *>(e);
}

static_assert(!__is_polymorphic(EngravingItem));
static_assert(sizeof(void *) != 8 || sizeof(EngravingItem) <= 136);

using LayoutParentObserver = void (*)(const EngravingItem *);

struct ScopedLayoutParentObserver {
    explicit ScopedLayoutParentObserver(LayoutParentObserver observer, const EngravingItem *target = nullptr) noexcept;
    ~ScopedLayoutParentObserver() noexcept;
    ScopedLayoutParentObserver(const ScopedLayoutParentObserver &) = delete;
    ScopedLayoutParentObserver &operator=(const ScopedLayoutParentObserver &) = delete;

private:
    LayoutParentObserver previous_observer_ = nullptr;
    const EngravingItem *previous_target_ = nullptr;
};

struct ElementList : loia::Vec<EngravingItem *> {
public:
    inline ElementList() {}

    bool remove(EngravingItem *);
    void replace(EngravingItem *old, EngravingItem *n);
};

extern bool element_less_than(const EngravingItem *const, const EngravingItem *const);
} // namespace mu::engraving

namespace loia {
template <>
struct Hash<mu::engraving::SnapNode> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const mu::engraving::SnapNode &node) const noexcept {
        return hash_combine(hash_u64(reinterpret_cast<uptr>(node.item)), hash_u64(node.seg_idx));
    }
};
} // namespace loia
