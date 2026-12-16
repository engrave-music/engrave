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
#include "engrave/score/macros.h"

export module engrave.score.dom:object;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;

export namespace engrave::score {
struct LayoutReadBarrier {
    LayoutReadBarrier();
    ~LayoutReadBarrier();
    static bool active() noexcept;
    LayoutReadBarrier(const LayoutReadBarrier &) = delete;
    LayoutReadBarrier &operator=(const LayoutReadBarrier &) = delete;
};

struct TxCopyTag {};

struct ScopedTxSnapshot {
    ScopedTxSnapshot() noexcept;
    ~ScopedTxSnapshot() noexcept;
    ScopedTxSnapshot(const ScopedTxSnapshot &) = delete;
    ScopedTxSnapshot &operator=(const ScopedTxSnapshot &) = delete;

private:
    bool previous_ = false;
};

using EngravingObjectList = loia::Vec<EngravingObject *>;
using EngravingItemList = loia::Vec<EngravingItem *>;

//! Parameter type for a parent that is either a real parent of one of the given types,
//! or the dummy, i.e. no parent at all. It holds nothing but the pointer and makes no
//! difference at runtime; the point is that "not attached to anything" has to be said
//! rather than slipped in as a pointer of the wrong kind.
//!
//! Best-effort only: it narrows what a call site can pass, it does not prove anything.
template <typename... ParentTypes>
struct DummyParentOr {
    template <typename T, loia::enable_if_t<loia::is_same_v<T, DummyParent> || (loia::is_base_of_v<ParentTypes, T> || ...), int> = 0>
    DummyParentOr(T *parent) : parent_(parent) {}

    operator EngravingObject *() const { return parent_; }

    //! The parent as one of the accepted types, or null when it is the dummy - i.e.
    //! when there is no parent to speak to yet.
    template <typename T>
    T *as() const;

private:
    EngravingObject *parent_ = nullptr;
};

//! The given parent if there is one, the dummy otherwise.
template <typename T>
DummyParentOr<T> parent_or_dummy(T *parent, DummyParent *dummy) {
    return parent ? DummyParentOr<T>(parent) : DummyParentOr<T>(dummy);
}

// Compact 8-byte storage for 2-bit PropertyFlags arrays.
// Bit 0 discriminates representation (8-byte-aligned heap pointers always have LSB == 0):
//   raw_ == 0                  : empty (0 slots, no allocation)
//   (raw_ & 1) == 1            : inline mode, up to 31 2-bit flags packed in bits [1..62]
//   raw_ != 0 && (raw_ & 1)==0 : heap array of (1 + ceil(count / 32)) u64 words; data[0] == count
struct PropertyFlagsStorage {
    static constexpr loia::usize inline_capacity = 31;
    static constexpr loia::usize flags_per_word = 32;

    static_assert(sizeof(void *) == sizeof(loia::u64), "PropertyFlagsStorage requires 64-bit pointers");
    static_assert(sizeof(loia::uptr) == sizeof(loia::u64), "PropertyFlagsStorage requires 64-bit loia::uptr");
    static_assert(static_cast<loia::u8>(PropertyFlags::NOSTYLE) == 0u);
    static_assert(static_cast<loia::u8>(PropertyFlags::UNSTYLED) <= 3u);
    static_assert(static_cast<loia::u8>(PropertyFlags::STYLED) <= 3u);

    constexpr PropertyFlagsStorage() noexcept = default;

    inline PropertyFlagsStorage(const PropertyFlagsStorage &other) {
        if (other.is_heap()) [[unlikely]] {
            raw_ = copy_heap(other.heap_ptr());
        } else {
            raw_ = other.raw_;
        }
    }

    inline PropertyFlagsStorage(PropertyFlagsStorage &&other) noexcept : raw_(other.raw_) { other.raw_ = 0; }

    inline PropertyFlagsStorage &operator=(const PropertyFlagsStorage &other) {
        if (this == &other) {
            return *this;
        }
        if (other.is_heap() || is_heap()) [[unlikely]] {
            assign_from_heap(other);
        } else {
            raw_ = other.raw_;
        }
        return *this;
    }

    inline PropertyFlagsStorage &operator=(PropertyFlagsStorage &&other) noexcept {
        if (this == &other) {
            return *this;
        }
        if (is_heap()) [[unlikely]] {
            free_heap(heap_ptr());
        }
        raw_ = other.raw_;
        other.raw_ = 0;
        return *this;
    }

    inline ~PropertyFlagsStorage() noexcept {
        if (is_heap()) [[unlikely]] {
            free_heap(heap_ptr());
        }
    }

    inline bool is_heap() const noexcept { return raw_ != 0 && (raw_ & loia::u64{1}) == 0; }

    inline bool is_inline() const noexcept { return (raw_ & loia::u64{1}) != 0; }

    inline bool empty() const noexcept { return raw_ == 0; }

    inline void reset(loia::usize count, PropertyFlags fill = PropertyFlags::STYLED) {
        if (count <= inline_capacity && !is_heap()) [[likely]] {
            if (count == 0) {
                raw_ = 0;
                return;
            }
            const loia::u64 fill_bits = static_cast<loia::u64>(static_cast<loia::u8>(fill)) & loia::u64{3};
            const loia::u64 word_pattern = loia::u64{0x5555555555555555ULL} * fill_bits;
            const loia::u64 mask = (loia::u64{1} << (2u * count)) - loia::u64{1};
            raw_ = ((word_pattern & mask) << 1u) | loia::u64{1};
            return;
        }
        reset_slow(count, fill);
    }

    inline PropertyFlags get(loia::usize index) const noexcept {
        if (is_heap()) {
            const loia::u64 *data = heap_ptr();
            if (index >= static_cast<loia::usize>(data[0])) {
                return PropertyFlags::NOSTYLE;
            }
            const loia::usize word_idx = index / flags_per_word;
            const loia::usize shift = 2u * (index % flags_per_word);
            return static_cast<PropertyFlags>((data[1u + word_idx] >> shift) & loia::u64{3});
        }
        if (!is_inline() || index >= inline_capacity) {
            return PropertyFlags::NOSTYLE;
        }
        const loia::usize shift = 1u + 2u * index;
        return static_cast<PropertyFlags>((raw_ >> shift) & loia::u64{3});
    }

    inline void set(loia::usize index, PropertyFlags flags) noexcept {
        const loia::u64 bits = static_cast<loia::u64>(static_cast<loia::u8>(flags)) & loia::u64{3};
        if (is_heap()) {
            loia::u64 *data = heap_ptr();
            if (index >= static_cast<loia::usize>(data[0])) {
                return;
            }
            const loia::usize word_idx = index / flags_per_word;
            const loia::usize shift = 2u * (index % flags_per_word);
            data[1u + word_idx] = (data[1u + word_idx] & ~(loia::u64{3} << shift)) | (bits << shift);
            return;
        }
        if (!is_inline() || index >= inline_capacity) {
            return;
        }
        const loia::usize shift = 1u + 2u * index;
        raw_ = (raw_ & ~(loia::u64{3} << shift)) | (bits << shift);
    }

private:
    static constexpr loia::usize word_count_for(loia::usize count) noexcept { return (count + flags_per_word - 1u) / flags_per_word; }

    static loia::u64 copy_heap(const loia::u64 *src);
    void assign_from_heap(const PropertyFlagsStorage &other);
    void reset_slow(loia::usize count, PropertyFlags fill);
    static loia::u64 *alloc_heap(loia::usize count);
    static void free_heap(loia::u64 *data) noexcept;

    inline loia::u64 *heap_ptr() const noexcept { return reinterpret_cast<loia::u64 *>(static_cast<loia::uptr>(raw_)); }

    loia::u64 raw_ = 0;
};

static_assert(sizeof(PropertyFlagsStorage) == sizeof(void *));
static_assert(alignof(PropertyFlagsStorage) == alignof(void *));

struct EngravingObject {
    friend struct TxTraits<EngravingObject>;
protected:
    EngravingObject(EngravingObject &&) noexcept = default;
public:

    using PoolKind = DomPoolKind;

    inline void before_write() noexcept {
#ifndef NDEBUG
        if (score_ && !layout_owned_) debug_assert_writable_during_layout();
#endif
        if (TransactionJournal::active_count) [[unlikely]]
            before_write_slow();
    }
private:
#ifndef NDEBUG
    void debug_assert_writable_during_layout() const noexcept;
#endif
    void before_write_slow() noexcept;
public:

    EngravingObject(const ElementType &type, EngravingObject *parent);
    EngravingObject(const EngravingObject &se);
    EngravingObject &operator=(const EngravingObject &) = delete;

    ~EngravingObject();

    static bool is_tx_snapshot_active() noexcept;
    void clear_dom_links_for_tx() noexcept;

    static void operator delete(EngravingObject *ptr, loia::DestroyingDeleteT) noexcept;

    static inline void operator delete(void *ptr) noexcept { ::operator delete(ptr); }

    static inline void operator delete(void *ptr, [[maybe_unused]] loia::usize sz) noexcept {
#if defined(__cpp_sized_deallocation) && __cpp_sized_deallocation >= 201309L
        ::operator delete(ptr, sz);
#else
        ::operator delete(ptr);
#endif
    }

    static inline void operator delete(void *ptr, void *place) noexcept { ::operator delete(ptr, place); }

    inline ElementType type() const { return type_; }

    inline bool is_layout_owned() const noexcept { return layout_owned_; }

    inline DomId dom_id() const noexcept { return dom_id_; }

    template <typename T = EngravingObject>
    DomHandle<T> dom_handle() const noexcept {
        return DomHandle<T>{dom_id_};
    }

    template <typename T>
    static DomHandle<T> dom_handle(const T *obj) noexcept {
        return obj ? DomHandle<T>{obj->dom_id()} : DomHandle<T>{};
    }

    template <typename T>
    T *resolve(DomHandle<T> h) const noexcept;

    inline PoolKind pool_kind() const noexcept { return pool_kind_; }

    static bool is_inherently_layout_owned(ElementType type, const EngravingObject *parent) noexcept;
    static bool is_layout_owned_at_birth(ElementType type, const EngravingObject *parent, const Score *sc = nullptr) noexcept;

    inline bool is_type(ElementType t) const { return t == type_; }

    const char *type_name() const;

    EID eid() const;
    bool set_eid(EID id);
    EID assign_new_eid();

    SourceHandle source_handle() const;

    //! The raw tree link: the ownership parent if there is one, otherwise the
    //! dummy the object is parked on. Prefer ownership_parent(), which reports
    //! "not attached to anything" as null.
    inline EngravingObject *parent() const noexcept { return resolve_dom_handle(score_, parent_); }

    inline ObjectId parent_id() const noexcept { return parent_; }

    void set_ownership_parent(EngravingObject *p);
    void set_layout_owner(const EngravingObject &owner);

    //! The parent this object is attached to. Null while it is parked on the dummy,
    //! i.e. not attached to anything.
    inline EngravingObject *ownership_parent() const noexcept {
        return (parent_.is_null() || parent_.type() == ElementType::DUMMY) ? nullptr : resolve_dom_handle(score_, parent_);
    }

    void move_to_dummy();

    void scan_elements(loia::FnRef<void(const EngravingItem *)> func) const;

    inline void scan_elements_impl(loia::FnRef<void(const EngravingItem *)>) const {}

    // context
    void set_score(Score *s);
    void set_score_impl(Score *s);

    inline Score *score() noexcept { return score_; }

    inline const Score *score() const noexcept { return score_; }

    MasterScore *master_score();
    const MasterScore *master_score() const;

    inline bool on_same_score(const EngravingObject *other) const noexcept { return score_ == other->score_; }

    const MStyle &style() const;

    EngravingObject *property_delegate(Pid id) const;
    PropertyValue get_property(Pid id) const;
    bool set_property(Pid id, const PropertyValue &v);
    PropertyValue property_default(Pid id) const;

    inline EngravingObject *property_delegate_impl(Pid) const { return nullptr; }

    inline PropertyValue get_property_impl(Pid) const { return PropertyValue(); }

    inline bool set_property_impl(Pid, const PropertyValue &) { return false; }

    PropertyValue property_default_impl(Pid) const;
    Sid get_property_style_impl(Pid) const;

    void reset_property(Pid id);
    void reset_property_impl(Pid id);

    bool size_is_spatium_dependent() const;

    bool offset_is_spatium_dependent() const;

    void reset(); // reset all properties & position to default
    void reset_impl();

    void init_element_style(const ElementStyle *);
    void init_element_style_impl(const ElementStyle *);

    inline const ElementStyle *styled_properties() const { return element_style_ ? element_style_ : &empty_style(); }

    inline PropertyFlags property_flags_at(loia::usize index) const noexcept { return property_flags_.get(index); }

    inline void set_property_flags_at(loia::usize index, PropertyFlags flags) noexcept {
        before_write();
        property_flags_.set(index, flags);
    }

    PropertyFlags property_flags(Pid) const;
    PropertyFlags property_flags_impl(Pid) const;
    bool is_styled(Pid pid) const;
    PropertyValue style_value(Pid, Sid) const;

    void set_property_flags(Pid, PropertyFlags);
    void set_property_flags_impl(Pid, PropertyFlags);

    int get_property_flags_idx(Pid id) const;
    int get_property_flags_idx_impl(Pid id) const;

    Sid get_property_style(Pid id) const;

    void style_changed();
    void style_changed_impl();

    void change_property(Pid id, const PropertyValue &, PropertyFlags ps);
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    void change_property(Pid id, const PropertyValue &);
    void reset_property_linked(Pid id);

    void notify_property_change(Pid);

    // The visitor must leave this link group intact. Mutating callers need a snapshot.
    LinkGroupPool *linked_pool() noexcept;
    const LinkGroupPool *linked_pool() const noexcept;

    template <typename Visit>
    inline void for_each_linked(Visit &&visit) {
        if (auto *pool = linked_pool())
            pool->for_each_member(link_group_id_, visit);
        else
            visit(this);
    }

    template <typename Visit>
    inline void for_each_linked(Visit &&visit) const {
        if (const auto *pool = linked_pool()) {
            pool->for_each_member(link_group_id_, [&](const EngravingObject *object) { visit(object); });
        } else
            visit(this);
    }

    SmallLinkList link_list();
    ConstLinkList link_list() const;

    inline ConstLinkList link_list_for_read() const { return link_list(); }

    inline SmallLinkList link_list_for_edit() { return link_list(); }

    void link_to(EngravingObject *);
    void unlink();
    bool is_linked(const EngravingObject *se = nullptr) const;

    inline bool has_links() const noexcept { return link_group_id_ != 0; }

    inline loia::u32 link_group_id() const noexcept { return link_group_id_; }

    loia::usize link_count() const;
    EngravingObject *main_linked_element() const;

    void unlink_tracked();
    void unlink_tracked_impl();

protected:
    EngravingObject(ElementType type, const EngravingObject &se);

    PropertyValue property_default_from_style(Pid pid, Sid sid) const;

    // Constructor-safe helpers that invoke Self::*_impl directly without
    // routing through PropertyDispatch (which downcasts to the most-derived type_).
    template <typename Self>
    PropertyFlags property_flags_as(Pid id) const {
        if (EngravingObject *e = static_cast<const Self *>(this)->Self::property_delegate_impl(id)) {
            return e->property_flags(id);
        }
        const int i = static_cast<const Self *>(this)->Self::get_property_flags_idx_impl(id);
        if (i == -1) {
            return PropertyFlags::NOSTYLE;
        }
        return property_flags_at(static_cast<loia::usize>(i));
    }

    template <typename Self>
    void set_property_flags_as(Pid id, PropertyFlags f) {
        if (EngravingObject *e = static_cast<const Self *>(this)->Self::property_delegate_impl(id)) {
            e->set_property_flags(id, f);
            return;
        }
        const int i = static_cast<const Self *>(this)->Self::get_property_flags_idx_impl(id);
        if (i == -1) {
            return;
        }
        set_property_flags_at(static_cast<loia::usize>(i), f);
    }

    template <typename Self>
    PropertyValue property_default_as(Pid id) const {
        const auto *self = static_cast<const Self *>(this);
        if constexpr (loia::is_same_v<Self, EngravingObject>) {
            return property_default_from_style(id, self->EngravingObject::get_property_style_impl(id));
        } else {
            return self->Self::property_default_impl(id);
        }
    }

    template <typename Self>
    void reset_property_to_value_as(Pid pid, const PropertyValue &v) {
        if (v.is_valid()) {
            static_cast<Self *>(this)->Self::set_property_impl(pid, v);
            const PropertyFlags p = property_flags_as<Self>(pid);
            if (p == PropertyFlags::UNSTYLED) {
                set_property_flags_as<Self>(pid, PropertyFlags::STYLED);
            }
        }
    }

    template <typename Self>
    void reset_property_as(Pid pid) {
        reset_property_to_value_as<Self>(pid, property_default_as<Self>(pid));
    }

    template <typename Self>
    void init_element_style_as(const ElementStyle *ss) {
        reset_property_flags_storage(ss, ss ? ss->size() : 0, PropertyFlags::STYLED);
        auto *self = static_cast<Self *>(this);
        for (const StyledProperty &spp : *styled_properties()) {
            self->Self::set_property_impl(spp.pid, style_value(spp.pid, self->Self::get_property_style_impl(spp.pid)));
        }
    }

    void attach_tuplet_to_measure();
    void detach_from_parent_list();

    inline void reset_property_flags_storage(const ElementStyle *style, loia::usize count, PropertyFlags fill = PropertyFlags::STYLED) {
        before_write();
        property_flags_.reset(count, fill);
        element_style_ = style;
    }

    const ElementStyle *element_style_{nullptr};
    PropertyFlagsStorage property_flags_;
    Score *score_ = nullptr;

private:
    friend struct TxAccess;
    friend struct DomPoolStore;
    friend struct EIDRegister;
    friend struct Factory;
    friend struct LinkGroupPool;
    friend struct Score;

    // Binds dom_id_ and pool_kind_ before T's constructor body runs so copy constructors
    // that link or enroll `this` (e.g. Chord/Note linked clones) observe valid pool identity.
    struct PendingPoolIdentity {
        const void *storage = nullptr;
        DomId id{};
        PoolKind kind = PoolKind::Heap;
    };

    struct ScopedPendingPoolIdentity {
        ScopedPendingPoolIdentity(const void *storage, DomId id, PoolKind kind) noexcept;
        ~ScopedPendingPoolIdentity() noexcept;
        ScopedPendingPoolIdentity(const ScopedPendingPoolIdentity &) = delete;
        ScopedPendingPoolIdentity &operator=(const ScopedPendingPoolIdentity &) = delete;

    private:
        PendingPoolIdentity previous_;
    };

    static PendingPoolIdentity consume_pending_pool_identity(const void *self) noexcept;
    void adopt_pending_pool_identity() noexcept;

    static const ElementStyle &empty_style();

    enum struct ParentListKind : loia::u8 {
        NONE,
        DUMMY,
        SCORE,
        MEASURE_TUPLET,
    };

    void init_parent(EngravingObject *p);
    void do_set_parent(EngravingObject *p);
    void attach_to_parent_list(EngravingObject *p, bool allow_measure_tuplet);
    void rebind_score(Score *sc, bool unpublished_clone);
    void do_set_score(Score *sc, bool unpublished_clone = false);

    ObjectId parent_{};
    DomId dom_id_{};
    loia::u32 link_group_id_ = 0;
    const ElementType type_ = ElementType::INVALID;
    bool layout_owned_ = false;
    ParentListKind parent_list_kind_ = ParentListKind::NONE;
    PoolKind pool_kind_ = PoolKind::Heap;

public:

    SmallLinkList link_list_for_property_propagation();
    void for_each_property_target(Pid id, loia::FnRef<void(EngravingObject *)> apply);

    inline ConstLinkList link_list_for_property_propagation() const { return link_list(); }

    inline SmallLinkList link_list_for_property_propagation_impl() { return link_list(); }

    inline bool is_note() const { return type() == ElementType::NOTE; }

    inline bool is_rest() const { return type() == ElementType::REST; }

    inline bool is_mm_rest() const { return type() == ElementType::MMREST; }

    inline bool is_dead_slapped() const { return type() == ElementType::DEAD_SLAPPED; }

    inline bool is_chord() const { return type() == ElementType::CHORD; }

    inline bool is_bar_line() const { return type() == ElementType::BAR_LINE; }

    inline bool is_articulation() const { return type() == ElementType::ARTICULATION; }

    inline bool is_ornament() const { return type() == ElementType::ORNAMENT; }

    inline bool is_fermata() const { return type() == ElementType::FERMATA; }

    inline bool is_marker() const { return type() == ElementType::MARKER; }

    inline bool is_clef() const { return type() == ElementType::CLEF; }

    inline bool is_key_sig() const { return type() == ElementType::KEYSIG; }

    inline bool is_time_sig() const { return type() == ElementType::TIMESIG; }

    inline bool is_measure() const { return type() == ElementType::MEASURE; }

    inline bool is_tempo_text() const { return type() == ElementType::TEMPO_TEXT; }

    inline bool is_breath() const { return type() == ElementType::BREATH; }

    inline bool is_h_box() const { return type() == ElementType::HBOX; }

    inline bool is_v_box() const { return type() == ElementType::VBOX; }

    inline bool is_t_box() const { return type() == ElementType::TBOX; }

    inline bool is_f_box() const { return type() == ElementType::FBOX; }

    inline bool is_glissando() const { return type() == ElementType::GLISSANDO; }

    inline bool is_guitar_bend() const { return type() == ElementType::GUITAR_BEND; }

    inline bool is_system_divider() const { return type() == ElementType::SYSTEM_DIVIDER; }

    inline bool is_rehearsal_mark() const { return type() == ElementType::REHEARSAL_MARK; }

    inline bool is_triplet_feel() const { return type() == ElementType::TRIPLET_FEEL; }

    inline bool is_harmony() const { return type() == ElementType::HARMONY; }

    inline bool is_volta() const { return type() == ElementType::VOLTA; }

    inline bool is_jump() const { return type() == ElementType::JUMP; }

    inline bool is_ottava() const { return type() == ElementType::OTTAVA; }

    inline bool is_layout_break() const { return type() == ElementType::LAYOUT_BREAK; }

    inline bool is_segment() const { return type() == ElementType::SEGMENT; }

    inline bool is_system() const { return type() == ElementType::SYSTEM; }

    inline bool is_lyrics() const { return type() == ElementType::LYRICS; }

    inline bool is_beam() const { return type() == ElementType::BEAM; }

    inline bool is_laissez_vib() const { return type() == ElementType::LAISSEZ_VIB; }

    inline bool is_partial_tie() const { return type() == ElementType::PARTIAL_TIE; }

    inline bool is_spacer() const { return type() == ElementType::SPACER; }

    inline bool is_ambitus() const { return type() == ElementType::AMBITUS; }

    inline bool is_instrument_change() const { return type() == ElementType::INSTRUMENT_CHANGE; }

    inline bool is_staff_type_change() const { return type() == ElementType::STAFFTYPE_CHANGE; }

    inline bool is_hairpin() const { return type() == ElementType::HAIRPIN; }

    inline bool is_bend() const { return type() == ElementType::BEND; }

    inline bool is_tremolo_bar() const { return type() == ElementType::TREMOLOBAR; }

    inline bool is_measure_repeat() const { return type() == ElementType::MEASURE_REPEAT; }

    inline bool is_tuplet() const { return type() == ElementType::TUPLET; }

    inline bool is_dynamic() const { return type() == ElementType::DYNAMIC; }

    inline bool is_expression() const { return type() == ElementType::EXPRESSION; }

    inline bool is_instrument_name() const { return type() == ElementType::INSTRUMENT_NAME; }

    inline bool is_accidental() const { return type() == ElementType::ACCIDENTAL; }

    inline bool is_text_line() const { return type() == ElementType::TEXTLINE; }

    inline bool is_pedal() const { return type() == ElementType::PEDAL; }

    inline bool is_note_line() const { return type() == ElementType::NOTELINE; }

    inline bool is_trill() const { return type() == ElementType::TRILL; }

    inline bool is_let_ring() const { return type() == ElementType::LET_RING; }

    inline bool is_gradual_tempo_change() const { return type() == ElementType::GRADUAL_TEMPO_CHANGE; }

    inline bool is_vibrato() const { return type() == ElementType::VIBRATO; }

    inline bool is_palm_mute() const { return type() == ElementType::PALM_MUTE; }

    inline bool is_whammy_bar() const { return type() == ElementType::WHAMMY_BAR; }

    inline bool is_rasgueado() const { return type() == ElementType::RASGUEADO; }

    inline bool is_harmonic_mark() const { return type() == ElementType::HARMONIC_MARK; }

    inline bool is_pick_scrape() const { return type() == ElementType::PICK_SCRAPE; }

    inline bool is_symbol() const { return type() == ElementType::SYMBOL; }

    inline bool is_f_symbol() const { return type() == ElementType::FSYMBOL; }

    inline bool is_fingering() const { return type() == ElementType::FINGERING; }

    inline bool is_note_head() const { return type() == ElementType::NOTEHEAD; }

    inline bool is_partial_lyrics_line() const { return type() == ElementType::PARTIAL_LYRICSLINE; }

    inline bool is_figured_bass() const { return type() == ElementType::FIGURED_BASS; }

    inline bool is_figured_bass_item() const { return type() == ElementType::FIGURED_BASS_ITEM; }

    inline bool is_staff_state() const { return type() == ElementType::STAFF_STATE; }

    inline bool is_arpeggio() const { return type() == ElementType::ARPEGGIO; }

    inline bool is_chord_bracket() const { return type() == ElementType::CHORD_BRACKET; }

    inline bool is_image() const { return type() == ElementType::IMAGE; }

    inline bool is_chord_line() const { return type() == ElementType::CHORDLINE; }

    inline bool is_fret_diagram() const { return type() == ElementType::FRET_DIAGRAM; }

    inline bool is_harp_pedal_diagram() const { return type() == ElementType::HARP_DIAGRAM; }

    inline bool is_page() const { return type() == ElementType::PAGE; }

    inline bool is_text() const { return type() == ElementType::TEXT; }

    inline bool is_measure_number() const { return type() == ElementType::MEASURE_NUMBER; }

    inline bool is_mm_rest_range() const { return type() == ElementType::MMREST_RANGE; }

    inline bool is_staff_text() const { return type() == ElementType::STAFF_TEXT; }

    inline bool is_stave_sharing_label() const { return type() == ElementType::STAVE_SHARING_LABEL; }

    inline bool is_system_text() const { return type() == ElementType::SYSTEM_TEXT; }

    inline bool is_sound_flag() const { return type() == ElementType::SOUND_FLAG; }

    inline bool is_play_count_text() const { return type() == ElementType::PLAY_COUNT_TEXT; }

    inline bool is_play_tech_annotation() const { return type() == ElementType::PLAYTECH_ANNOTATION; }

    inline bool is_capo() const { return type() == ElementType::CAPO; }

    inline bool is_bracket_item() const { return type() == ElementType::BRACKET_ITEM; }

    inline bool is_score() const { return type() == ElementType::SCORE; }

    inline bool is_staff() const { return type() == ElementType::STAFF; }

    inline bool is_part() const { return type() == ElementType::PART; }

    inline bool is_shared_part() const { return type() == ElementType::SHARED_PART; }

    inline bool is_bagpipe_embellishment() const { return type() == ElementType::BAGPIPE_EMBELLISHMENT; }

    inline bool is_sticking() const { return type() == ElementType::STICKING; }

    inline bool is_string_tunings() const { return type() == ElementType::STRING_TUNINGS; }

    inline bool is_time_tick_anchor() const { return type() == ElementType::TIME_TICK_ANCHOR; }

    inline bool is_parenthesis() const { return type() == ElementType::PARENTHESIS; }

    inline bool is_tapping_text() const { return type() == ElementType::TAPPING_TEXT; }

    inline bool is_hammer_on_pull_off() const { return type() == ElementType::HAMMER_ON_PULL_OFF; }

    inline bool is_tapping() const { return type() == ElementType::TAPPING; }

    inline bool is_engraving_item() const noexcept { return element_type_traits(type_).is_engraving_item; }

    inline bool is_rest_family() const { return is_rest() || is_mm_rest() || is_measure_repeat(); }

    inline bool is_chord_rest() const { return is_rest_family() || is_chord(); }

    inline bool is_duration_element() const { return is_chord_rest() || is_tuplet(); }

    inline bool is_slur_tie() const { return is_slur() || is_tie(); }

    inline bool is_box() const { return is_v_box() || is_h_box() || is_t_box() || is_f_box(); }

    inline bool is_v_box_base() const { return is_v_box() || is_t_box() || is_f_box(); }

    inline bool is_measure_base() const { return is_measure() || is_box(); }

    inline bool is_text_base() const noexcept { return element_type_traits(type_).is_text_base; }

    inline bool is_slur() const { return type() == ElementType::SLUR || type() == ElementType::HAMMER_ON_PULL_OFF; }

    inline bool is_tie() const {
        return type() == ElementType::TIE || type() == ElementType::LAISSEZ_VIB || type() == ElementType::PARTIAL_TIE;
    }

    inline bool is_b_symbol() const { return is_image() || is_symbol(); }

    inline bool is_text_line_base() const {
        return is_hairpin() || is_let_ring() || is_gradual_tempo_change() || is_text_line() || is_ottava() || is_palm_mute() ||
               is_pick_scrape() || is_whammy_bar() || is_rasgueado() || is_harmonic_mark() || is_pedal() || is_volta() || is_note_line();
    }

    inline bool is_lyrics_line() const { return type() == ElementType::LYRICSLINE || type() == ElementType::PARTIAL_LYRICSLINE; }

    inline bool is_s_line() const { return is_text_line_base() || is_trill() || is_glissando() || is_vibrato() || is_guitar_bend(); }

    inline bool is_spanner() const { return is_slur() || is_tie() || is_lyrics_line() || is_s_line(); }

    inline bool is_staff_text_base() const {
        return is_staff_text() || is_stave_sharing_label() || is_system_text() || is_triplet_feel() || is_play_tech_annotation() ||
               is_capo() || is_string_tunings();
    }

    inline bool is_articulation_family() const { return is_articulation() || is_ornament() || is_tapping(); }

    inline bool is_articulation_or_fermata() const { return is_articulation_family() || is_fermata(); }
};

template <typename T>
T *EngravingObject::resolve(DomHandle<T> h) const noexcept {
    return resolve_dom_handle(score_, h);
}

template <typename... ParentTypes>
template <typename T>
T *DummyParentOr<ParentTypes...>::as() const {
    return parent_ && !parent_->is_type(ElementType::DUMMY) ? static_cast<T *>(parent_) : nullptr;
}
} // namespace engrave::score

export namespace engrave::score {

//! The parent an object has while it is not attached to anything. It is not part of
//! the score and nothing is laid out in it - it is not even an item; it only keeps
//! unattached objects reachable.
struct DummyParent : EngravingObject {
    DummyParent(const DummyParent &) = default;

    friend struct TxTraits<DummyParent>;
protected:
    DummyParent(DummyParent &&) noexcept = default;
public:

public:
    DummyParent(Score *score);
    ~DummyParent();

    inline void clear_dom_links_for_tx() noexcept {
        owned_.clear();
        EngravingObject::clear_dom_links_for_tx();
    }

    inline DomHandleRange<EngravingObject> owned() const noexcept { return DomHandleRange<EngravingObject>(score_, owned_.as_span()); }

    inline const loia::Vec<ObjectId> &owned_ids() const noexcept { return owned_; }

    inline PropertyValue get_property_impl(Pid) const { return PropertyValue(); }

    inline bool set_property_impl(Pid, const PropertyValue &) { return false; }

private:
    friend struct EngravingObject;
    void add_owned(EngravingObject *o);
    void remove_owned(ObjectId id);

    loia::Vec<ObjectId> owned_;
};
} // namespace engrave::score

export namespace engrave::score::rendering::score {
struct LayoutDataStore;
} // namespace engrave::score::rendering::score

export namespace engrave::score {

template <typename T>
inline void dump(const ld_field<T> &f, loia::String &out) {
    if (f.has_value()) {
        dump(f.value(), out);
    } else {
        out += "no value";
    }
}

enum struct ElementFlag {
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

using ElementFlags = engrave::base::Flags<ElementFlag>;
DECLARE_OPERATORS_FOR_FLAGS(ElementFlags)

enum struct KerningType : unsigned char {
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

    const EngravingItem *item = nullptr;
    loia::u32 seg_idx = no_segment;

    ItemLayoutData *mut_layout_data() const;
    EngravingItem *resolve_for_edit(Score &score) const;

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
        loia::Vec<const EngravingItem *> origin_items;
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
        needs_completion_ = true;
    }

    // Set by every write through EngravingItem::mutldata() and every shape
    // retirement; a range pass completes composite shapes only around these.
    inline bool needs_completion() const noexcept { return needs_completion_; }

    inline void mark_needs_completion() noexcept { needs_completion_ = true; }

    inline void mark_completed() noexcept { needs_completion_ = false; }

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
    friend struct rendering::score::LayoutDirectory;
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
    bool needs_completion_ : 1 = true;
    loia::u16 snapped_before_seg_ = k_no_snap_seg;
    loia::u16 snapped_after_seg_ = k_no_snap_seg;
    double mag_ = 1.0; // standard magnification (derived value)
    PointF pos_;       // Reference position, relative to _parent, set by autoplace
    Shape shape_;
    loia::Vec<RectF> mask_;

    const EngravingItem *snapped_before_item_ = nullptr;
    const EngravingItem *snapped_after_item_ = nullptr;
};

static_assert(!__is_polymorphic(ItemLayoutData));
static_assert(sizeof(void *) != 8 || sizeof(loia::Vec<int>) != 24 || sizeof(ItemLayoutData) <= 144);

///     \brief Base class of score layout elements
///
///     The EngravingItem class is the base class of all
///     score layout elements.

struct EngravingItem : EngravingObject {
    friend struct TxTraits<EngravingItem>;
protected:
    EngravingItem(EngravingItem &&) noexcept = default;

private:
    M_PROPERTY2(bool, is_position_linked_to_master, set_position_linked_to_master, true)
    M_PROPERTY2(bool, is_appearance_linked_to_master, set_appearance_linked_to_master, true)
    M_PROPERTY2(bool, exclude_from_other_parts, set_exclude_from_other_parts, false)
    bool exclude_vertical_align_ = false;

public:
    using LayoutData = ItemLayoutData;
    using SharingLinks = LayoutData::SharingLinks;

    ~EngravingItem();

    void clear_dom_links_for_tx() noexcept;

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
    inline const EngravingItem *ownership_parent_item() const noexcept {
        const EngravingObject *p = ownership_parent();
        return (p && p->is_engraving_item()) ? static_cast<const EngravingItem *>(p) : nullptr;
    }

    inline EngravingItem *ownership_parent_item() noexcept {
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
    const EngravingItem *element_base() const;

    inline const EngravingItem *element_base_impl() const { return this; }

    double spatium() const;
    double default_spatium() const;

    inline void set_flag(ElementFlag f, bool v) {
        before_write();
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

    inline void set_size_is_spatium_dependent(bool v) {
        before_write();
        set_flag(ElementFlag::SIZE_SPATIUM_DEPENDENT, !v);
    }

    bool offset_is_spatium_dependent_impl() const;

    PointF default_pos() const;
    PointF default_pos_impl() const;
    Sid default_pos_sid() const;

    PlacementV placement() const;
    PlacementV placement_impl() const;

    inline void set_placement(PlacementV val) {
        before_write();
        set_flag(ElementFlag::PLACE_ABOVE, !bool(val));
    }

    inline bool place_above() const { return placement() == PlacementV::ABOVE; }

    inline bool place_below() const { return placement() == PlacementV::BELOW; }

    bool place_multiple() const;

    inline bool generated() const { return flag(ElementFlag::GENERATED); }

    inline void set_generated(bool val) {
        before_write();
        set_flag(ElementFlag::GENERATED, val);
    }

    inline Spatium min_distance() const { return min_distance_; }

    inline void set_min_distance(Spatium v) {
        before_write();
        min_distance_ = v;
    }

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

    inline void set_offset_impl(const PointF &o) {
        before_write();
        offset_ = o;
    }

    inline void set_offset(double x, double y) {
        before_write();
        offset_.set_x(x), offset_.set_y(y);
    }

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

    inline track_idx_t track() const { return has_staff() ? track_ : engrave::base::nidx; }

    void set_track(track_idx_t val);
    void set_track_impl(track_idx_t val);

    int z() const;
    void set_z(int val);

    inline void set_z_impl(int val) {
        before_write();
        z_ = val;
    }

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
    Staff *staff() noexcept;
    const Staff *staff() const noexcept;

    inline bool has_staff() const noexcept { return track_ != no_track; }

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

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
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

    inline void set_system_flag(bool v) {
        before_write();
        set_flag(ElementFlag::SYSTEM, v);
    }

    bool is_system_object_below_bottom_staff() const;
    bool is_system_object_below_bottom_staff_impl() const;

    bool header() const;

    inline void set_header(bool v) {
        before_write();
        set_flag(ElementFlag::HEADER, v);
    }

    bool trailer() const;

    inline void set_trailer(bool val) {
        before_write();
        set_flag(ElementFlag::TRAILER, val);
    }

    inline bool composition() const { return flag(ElementFlag::COMPOSITION); }

    inline void set_composition(bool v) {
        before_write();
        set_flag(ElementFlag::COMPOSITION, v);
    }

    inline bool enabled() const { return flag(ElementFlag::ENABLED); }

    inline void set_enabled(bool val) {
        before_write();
        set_flag(ElementFlag::ENABLED, val);
    }

    bool autoplace() const;

    void set_autoplace(bool v);

    inline void set_autoplace_impl(bool v) {
        before_write();
        set_flag(ElementFlag::NO_AUTOPLACE, !v);
    }

    inline bool add_to_skyline() const {
        return !(flags_ & (ElementFlag::INVISIBLE | ElementFlag::NO_AUTOPLACE)) && !ldata()->is_skip_draw();
    }

    inline bool exclude_vertical_align() const { return exclude_vertical_align_; }

    inline void set_exclude_vertical_align(bool v) {
        before_write();
        exclude_vertical_align_ = v;
    }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    PropertyValue property_default_impl(Pid) const;
    PropertyValue property_default_with_style(Pid pid, Sid sid) const;

    bool custom(Pid) const;

    void draw_symbol(SymId id, engrave::base::draw::Painter *p, const PointF &o = PointF(), double scale = 1.0) const;
    void draw_symbols(const SymIdList &, engrave::base::draw::Painter *p, const PointF &o = PointF(), double scale = 1.0) const;
    void draw_symbols(const SymIdList &, engrave::base::draw::Painter *p, const PointF &o, const SizeF &scale) const;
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

    void trigger_layout();
    void trigger_layout_impl();
    void trigger_layout_all();
    void trigger_layout_to_end();

    double style_p(Sid idx) const;

    void set_parentheses_mode(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);
    void set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);
    ParenthesesMode parentheses_mode() const;

    Parenthesis *paren(const DirectionH &dir) const;

    inline Parenthesis *authored_left_paren() const noexcept { return resolve_dom_handle(score_, left_parenthesis_); }

    inline Parenthesis *authored_right_paren() const noexcept { return resolve_dom_handle(score_, right_parenthesis_); }

    Parenthesis *layout_left_paren() const noexcept;
    Parenthesis *layout_right_paren() const noexcept;

    inline Parenthesis *left_paren() const noexcept {
        if (Parenthesis *p = resolve_dom_handle(score_, left_parenthesis_)) return p;
        return (is_clef() || is_key_sig() || is_time_sig()) ? layout_left_paren() : nullptr;
    }

    inline Parenthesis *right_paren() const noexcept {
        if (Parenthesis *p = resolve_dom_handle(score_, right_parenthesis_)) return p;
        return (is_clef() || is_key_sig() || is_time_sig()) ? layout_right_paren() : nullptr;
    }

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

    EngravingItem *find_linked_in_score(const Score *score);
    const EngravingItem *find_linked_in_score(const Score *score) const;
    EngravingItem *find_linked_in_staff(const Staff *staff);
    const EngravingItem *find_linked_in_staff(const Staff *staff) const;

    const LayoutData *ldata() const;
    LayoutData *mutldata();

    double mag() const;
    double mag_impl() const;

    // Storage belongs only to elements explicitly touched by layout/mutators.
    bool has_layout_data() const;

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
    const loia::Vec<const EngravingItem *> &origin_items() const;
    static void connect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item);
    static void connect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item, rendering::score::LayoutDataStore &store);
    static void disconnect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item);
    static void disconnect_shared_item(EngravingItem *shared_item, const EngravingItem *origin_item,
                                       rendering::score::LayoutDataStore &store);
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

    rendering::score::LayoutDataStore &ensure_layout_store() const;
    rendering::score::LayoutDataStore *bound_layout_store() const noexcept;

    int z_ = 0;
    Color color_; // element color attribute

private:
    ElementFlags flags_;

protected:
    // Segment track counts are 32-bit. Preserve the public nidx sentinel on expansion.
    static constexpr auto no_track = loia::max_value<loia::u32>();
    loia::u32 track_ = no_track;

    static bool element_applies_to_track(const track_idx_t element_track, const track_idx_t ref_track,
                                         const VoiceAssignment voice_assignment, const Part *part);

private:

    friend struct TxAccess;
    friend struct Factory;
    friend struct SnapNode;
    friend struct ItemLayoutData;
    friend struct rendering::score::LayoutDataStore;
    friend struct EngravingObject;
    friend void clear_snap_peer_links(SnapNode self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
    friend void remap_snap_peer_links(SnapNode old_self, SnapNode new_self, SnapNode &snapped_before, SnapNode &snapped_after) noexcept;
    void transfer_layout_data(Score *destination);

    SharingLinks &mut_sharing_links();

    PointF offset_; // offset from reference position, set by autoplace or user

    Spatium min_distance_; // autoplace min distance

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
static_assert(sizeof(void *) != 8 || sizeof(EngravingItem) == 112);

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
} // namespace engrave::score

export namespace loia {
template <>
struct Hash<engrave::score::SnapNode> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const engrave::score::SnapNode &node) const noexcept {
        return hash_combine(hash_u64(reinterpret_cast<uptr>(node.item)), hash_u64(node.seg_idx));
    }
};
} // namespace loia

export namespace engrave::score {

//! Retained as the RootItem type in the public property catalogue.
struct RootItem : EngravingItem {
public:
    explicit RootItem(Score *score);

    inline PropertyValue get_property_impl(Pid) const { return PropertyValue(); }

    inline bool set_property_impl(Pid, const PropertyValue &) { return false; }
};
} // namespace engrave::score

export namespace engrave::score {
struct AutomationImpact {
    bool dynamics = false;
    bool tempo = false;
    bool all_staves = false;
    void record(ElementType type, Pid property);
};

struct ScoreChanges {
    AutomationImpact automation;
    int tick_from = -1;
    int tick_to = -1;
    staff_idx_t staff_idx_from = engrave::base::nidx;
    staff_idx_t staff_idx_to = engrave::base::nidx;

    bool is_text_editing = false;

    loia::HashSet<const EngravingObject *> changed_objects;
    ElementTypeSet changed_types;
    PropertyIdSet changed_property_id_set;

    inline bool is_valid_boundary() const {
        bool tick_range_valid = (tick_from != -1 && tick_to != -1);
        bool staff_range_valid = (staff_idx_from != engrave::base::nidx && staff_idx_to != engrave::base::nidx);

        return tick_range_valid && staff_range_valid;
    }

    inline bool is_valid() const { return is_valid_boundary() || !changed_types.empty(); }

    inline void clear() { *this = ScoreChanges(); }
};

extern "C++" {
void record_timeline_write(EngravingObject &object);
void record_rhythm_write(EngravingObject &object);
void record_repeat_write(EngravingObject &object);
bool note_change(EngravingObject *object, Pid property = Pid::END, bool adding = false);
loia::Vec<EngravingObject *> compound_objects(EngravingObject *object);

// Accumulate changes and layout bounds until publication.
struct CmdState {
    ScoreChanges changes;
    loia::usize mutation_count = 0;
    LayoutFlags layout_flags;

    bool excerpts_changed = false;
    bool instruments_changed = false;

    void reset();

    void set_update_mode(UpdateMode m);

    inline bool layout_range() const { return update_mode_ == UpdateMode::LAYOUT; }

    void set_tick(const Fraction &t);
    void set_staff(staff_idx_t staff);

    inline Fraction start_tick() const { return start_tick_; }

    inline Fraction end_tick() const { return end_tick_; }

    inline staff_idx_t start_staff() const { return start_staff_; }

    inline staff_idx_t end_staff() const { return end_staff_; }

private:

    UpdateMode update_mode_ = UpdateMode::DO_NOTHING;
    Fraction start_tick_{-1, 1}; // start tick for mode LayoutTick
    Fraction end_tick_{-1, 1};   // end tick for mode LayoutTick
    staff_idx_t start_staff_ = engrave::base::nidx;
    staff_idx_t end_staff_ = engrave::base::nidx;
};
} // extern "C++"
} // namespace engrave::score
