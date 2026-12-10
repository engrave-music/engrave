module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"
#include "muse/macros/global.h"

export module engrave.engraving.dom:base;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
export import loia.new_ops;
import :infra;

// --- src/engraving/dom/engravingobject.h ---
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

export namespace mu::engraving {
struct DummyParent;
struct EngravingItem;
struct EngravingObject;
struct MasterScore;
struct MStyle;
struct Score;

struct LinkGroupPool;
struct CheckpointAccess;

struct CheckpointCopyTag {};

struct ScopedCheckpointCopy {
    ScopedCheckpointCopy() noexcept;
    ~ScopedCheckpointCopy() noexcept;
    ScopedCheckpointCopy(const ScopedCheckpointCopy &) = delete;
    ScopedCheckpointCopy &operator=(const ScopedCheckpointCopy &) = delete;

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
    using PoolKind = DomPoolKind;

    EngravingObject(const ElementType &type, EngravingObject *parent);
    EngravingObject(const EngravingObject &se);
    EngravingObject &operator=(const EngravingObject &) = delete;

    ~EngravingObject();

    static bool is_checkpoint_copy_active() noexcept;
    void clear_dom_links_for_rollback() noexcept;

    static void operator delete(EngravingObject *ptr, loia::DestroyingDeleteT) noexcept;

    static inline void operator delete(void *ptr) noexcept { ::operator delete(ptr); }

    static inline void operator delete(void *ptr, loia::usize sz) noexcept {
#if defined(__cpp_sized_deallocation) && __cpp_sized_deallocation >= 201309L
        ::operator delete(ptr, sz);
#else
        (void) sz;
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
    bool set_eid(EID id) const;
    EID assign_new_eid() const;

    SourceHandle source_handle() const;

    //! The raw tree link: the ownership parent if there is one, otherwise the
    //! dummy the object is parked on. Prefer ownership_parent(), which reports
    //! "not attached to anything" as null.
    inline EngravingObject *parent() const noexcept { return resolve_dom_handle(score_, parent_); }

    inline ObjectId parent_id() const noexcept { return parent_; }

    void set_ownership_parent(EngravingObject *p);

    //! The parent this object is attached to. Null while it is parked on the dummy,
    //! i.e. not attached to anything.
    inline EngravingObject *ownership_parent() const noexcept {
        return (parent_.is_null() || parent_.type() == ElementType::DUMMY) ? nullptr : resolve_dom_handle(score_, parent_);
    }

    void move_to_dummy();

    loia::Vec<EngravingItem *> get_children(bool include_invisible = true) const;

    void scan_elements(loia::FnRef<void(EngravingItem *)> func);

    inline void scan_elements_impl(loia::FnRef<void(EngravingItem *)>) {}

    // context
    void set_score(Score *s);
    void set_score_impl(Score *s);

    inline Score *score() const noexcept { return score_; }

    MasterScore *master_score() const;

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

    inline void set_property_flags_at(loia::usize index, PropertyFlags flags) noexcept { property_flags_.set(index, flags); }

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

    SmallLinkList link_list() const;

    inline SmallLinkList link_list_for_read() const { return link_list(); }

    inline SmallLinkList link_list_for_edit() const { return link_list(); }

    void link_to(EngravingObject *);
    void unlink();
    bool is_linked(EngravingObject *se = nullptr) const;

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
        property_flags_.reset(count, fill);
        element_style_ = style;
    }

    const ElementStyle *element_style_{nullptr};
    PropertyFlagsStorage property_flags_;
    Score *score_ = nullptr;

private:
    friend struct CheckpointAccess;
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

    enum class ParentListKind : loia::u8 {
        NONE,
        DUMMY,
        SCORE,
        MEASURE_TUPLET,
    };

    void init_parent(EngravingObject *p);
    void do_set_parent(EngravingObject *p);
    void attach_to_parent_list(EngravingObject *p, bool allow_measure_tuplet);
    void do_set_score(Score *sc);

    ObjectId parent_{};
    DomId dom_id_{};
    loia::u32 link_group_id_ = 0;
    const ElementType type_ = ElementType::INVALID;
    bool layout_owned_ = false;
    ParentListKind parent_list_kind_ = ParentListKind::NONE;
    PoolKind pool_kind_ = PoolKind::Heap;

public:

    SmallLinkList link_list_for_property_propagation() const;

    inline SmallLinkList link_list_for_property_propagation_impl() const { return link_list(); }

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
} // namespace mu::engraving

// --- src/engraving/dom/dummyparent.h ---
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

export namespace mu::engraving {

struct Score;

//! The parent an object has while it is not attached to anything. It is not part of
//! the score and nothing is laid out in it - it is not even an item; it only keeps
//! unattached objects reachable.
struct DummyParent : EngravingObject {
public:
    DummyParent(Score *score);
    ~DummyParent();

    inline void clear_dom_links_for_rollback() noexcept {
        owned_.clear();
        EngravingObject::clear_dom_links_for_rollback();
    }

    inline DomHandleRange<EngravingObject> owned() const noexcept { return DomHandleRange<EngravingObject>(score(), owned_.as_span()); }

    inline const loia::Vec<ObjectId> &owned_ids() const noexcept { return owned_; }

    inline PropertyValue get_property_impl(Pid) const { return PropertyValue(); }

    inline bool set_property_impl(Pid, const PropertyValue &) { return false; }

private:
    friend struct EngravingObject;
    void add_owned(EngravingObject *o);
    void remove_owned(ObjectId id);

    loia::Vec<ObjectId> owned_;
};
} // namespace mu::engraving

// --- src/engraving/dom/engravingitem.h ---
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

export namespace mu::engraving::rendering::score {
struct LayoutDataStore;
} // namespace mu::engraving::rendering::score

export namespace mu::engraving {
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

export namespace loia {
template <>
struct Hash<mu::engraving::SnapNode> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const mu::engraving::SnapNode &node) const noexcept {
        return hash_combine(hash_u64(reinterpret_cast<uptr>(node.item)), hash_u64(node.seg_idx));
    }
};
} // namespace loia

// --- src/engraving/editing/cmd.h ---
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

export namespace mu::engraving {
struct ScoreChanges {
    int tick_from = -1;
    int tick_to = -1;
    staff_idx_t staff_idx_from = muse::nidx;
    staff_idx_t staff_idx_to = muse::nidx;

    bool is_text_editing = false;

    loia::HashSet<EngravingObject *> changed_objects;
    ElementTypeSet changed_types;
    PropertyIdSet changed_property_id_set;

    inline bool is_valid_boundary() const {
        bool tick_range_valid = (tick_from != -1 && tick_to != -1);
        bool staff_range_valid = (staff_idx_from != muse::nidx && staff_idx_to != muse::nidx);

        return tick_range_valid && staff_range_valid;
    }

    inline bool is_valid() const { return is_valid_boundary() || !changed_types.empty(); }

    inline void clear() { *this = ScoreChanges(); }
};

extern "C++" {
bool note_change(EngravingObject *object);
loia::Vec<EngravingObject *> compound_objects(EngravingObject *object);
}

//
//    the following variables are reset on startCmd()
//    modified during cmd processing and used in endCmd() to
//    determine what to layout and what to repaint:

struct CmdState {
    ScoreChanges changes;
    loia::usize mutation_count = 0;
    LayoutFlags layout_flags;

    bool excerpts_changed = false;
    bool instruments_changed = false;
    MsError error = MsError::MS_NO_ERROR;
    bool error_is_warning = false;

    inline void set_error(MsError err, bool is_warning = false) {
        error = err;
        error_is_warning = is_warning;
    }

    inline void clear_error() { set_error(MsError::MS_NO_ERROR, false); }

    void reset();

    void set_update_mode(UpdateMode m);
    void assign_update_mode(UpdateMode m);

    inline bool layout_range() const { return update_mode_ == UpdateMode::LAYOUT; }

    void set_tick(const Fraction &t);
    void set_staff(staff_idx_t staff);
    void set_element(const EngravingItem *e);
    void unset_element(const EngravingItem *e);

    inline Fraction start_tick() const { return start_tick_; }

    inline Fraction end_tick() const { return end_tick_; }

    inline staff_idx_t start_staff() const { return start_staff_; }

    inline staff_idx_t end_staff() const { return end_staff_; }

    void delete_later(EngravingObject *e);
    loia::Vec<EngravingObject *> take_postponed_deletions();
    void flush_postponed_deletions();

    inline bool locked() const { return locked_; }

    inline void lock() { locked_ = true; }

    inline void unlock() { locked_ = false; }

private:
    void set_measure_base(const MeasureBase *mb);

    UpdateMode update_mode_ = UpdateMode::DO_NOTHING;
    Fraction start_tick_{-1, 1}; // start tick for mode LayoutTick
    Fraction end_tick_{-1, 1};   // end tick for mode LayoutTick
    staff_idx_t start_staff_ = muse::nidx;
    staff_idx_t end_staff_ = muse::nidx;
    const EngravingItem *el_ = nullptr;
    const MeasureBase *mb_ = nullptr;
    bool one_element_ = true;
    bool one_measure_base_ = true;
    loia::Vec<EngravingObject *> postponed_deletions_;

    bool locked_ = false;
};
} // namespace mu::engraving

// --- src/engraving/dom/beambase.h ---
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

export namespace mu::engraving {
struct Beam;
struct TremoloTwoChord;

enum class BeamType : unsigned char { INVALID, BEAM, TREMOLO };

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

enum class ChordBeamAnchorType : unsigned char { START, END, MIDDLE };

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
    EngravingItem *parent_element = nullptr;

    BeamSegment() noexcept = default;
    BeamSegment(EngravingItem *b);
};

struct BeamBase : EngravingItem {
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

    bool user_modified() const;
    void set_user_modified(bool val);

    inline DirectionV direction() const { return direction_; }

    inline void do_set_direction(DirectionV val) { direction_ = val; }

    void set_direction(DirectionV v);

    inline int direction_idx() const { return (direction_ == DirectionV::AUTO || direction_ == DirectionV::DOWN) ? 0 : 1; }

    inline const loia::Vec<BeamSegment> &beam_segments() const { return ldata()->beam_segments; }

    inline loia::Vec<BeamSegment> &beam_segments() { return mutldata()->beam_segments; }

    void clear_beam_segments();
    void clear_beam_segments_impl();

    inline const PointF &start_anchor() const { return start_anchor_; }

    inline PointF &start_anchor() { return start_anchor_; }

    inline void set_start_anchor(const PointF &p) { start_anchor_ = p; }

    inline const PointF &end_anchor() const { return end_anchor_; }

    inline PointF &end_anchor() { return end_anchor_; }

    inline void set_end_anchor(const PointF &p) { end_anchor_ = p; }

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

    enum class CrossStaffBeamPosition : signed char { INVALID, BETWEEN, ABOVE, BELOW };

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Vec<BeamSegment> beam_segments;
        BeamType beam_type = BeamType::INVALID;
        const Beam *beam = nullptr;
        const TremoloTwoChord *trem = nullptr;
        bool up = false;
        loia::Optional<bool> computed_up;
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
    PointF start_anchor_;
    PointF end_anchor_;

private:
    bool user_modified_[2]{false}; // 0: auto/down  1: up
    DirectionV direction_ = DirectionV::AUTO;
};
} // namespace mu::engraving

// --- src/engraving/dom/bsymbol.h ---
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

export namespace mu::engraving {
//---------------------------------------------------------
//   @@ BSymbol
///    base class for Symbol and Image
//---------------------------------------------------------

struct BSymbol : EngravingItem {
public:
    ~BSymbol();

    inline void clear_dom_links_for_rollback() noexcept {
        leafs_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    BSymbol &operator=(const BSymbol &) = delete;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline Align align() const { return align_; }

    inline void set_align(Align a) { align_ = a; }

    inline DomHandleRange<EngravingItem> leafs() const noexcept { return DomHandleRange<EngravingItem>(score(), leafs_.as_span()); }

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
} // namespace mu::engraving

// --- src/engraving/dom/durationelement.h ---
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

export namespace mu::engraving {
struct Beam;
struct Tuplet;

//---------------------------------------------------------
//   @@ DurationElement
///    Virtual base class for Chord, Rest and Tuplet.
//
//   @P duration       Fraction  duration (as written)
//   @P globalDuration Fraction  played duration
//---------------------------------------------------------

struct DurationElement : EngravingItem {
public:
    ~DurationElement();

    inline void clear_dom_links_for_rollback() noexcept {
        tuplet_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    Measure *measure() const;

    void read_add_tuplet(Tuplet *t);

    void set_tuplet(Tuplet *t);

    Tuplet *tuplet() const;

    inline TupletId tuplet_id() const noexcept { return tuplet_; }

    Tuplet *top_tuplet() const;

    Beam *beam() const;

    Fraction actual_ticks_at(const Fraction &tick) const;
    Fraction actual_ticks() const;

    inline Fraction end_tick() const { return tick() + actual_ticks(); }

    // Length expressed as a fraction of a whole note
    inline Fraction ticks() const {
        if (is_measure_repeat()) {
            return measure_repeat_ticks();
        }
        return duration_;
    }

    Fraction global_ticks() const;
    float time_stretch_factor() const;

    inline void set_ticks(const Fraction &f) { duration_ = f; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

protected:
    DurationElement(const ElementType &type, EngravingObject *parent = nullptr, ElementFlags = ElementFlag::ON_STAFF);
    DurationElement(const DurationElement &e, bool link = false);
    DurationElement(ElementType type, const DurationElement &e, bool link = false);

    inline Fraction raw_ticks() const { return duration_; }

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
} // namespace mu::engraving

// --- src/engraving/dom/fermata.h ---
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

export namespace mu::engraving {
struct ChordRest;
struct Factory;
struct Measure;
struct Page;
struct Segment;
struct System;

//---------------------------------------------------------
//    Fermata
//---------------------------------------------------------

struct Fermata final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::FERMATA)

public:

    Fermata(const Fermata &) = default;
    Fermata &operator=(const Fermata &) = delete;

    double mag_impl() const;

    inline SymId sym_id() const { return sym_id_; }

    inline void set_sym_id(SymId id) { sym_id_ = id; }

    void set_sym_id_and_time_stretch(SymId id);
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

    inline void set_time_stretch(double val) { time_stretch_ = val; }

    inline bool play() const { return play_; }

    inline void set_play(bool val) { play_ = val; }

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
} // namespace mu::engraving

// --- src/engraving/dom/measurebase.h ---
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

/**
 \file
 Definition of MeasureBase class.
*/

export namespace mu::engraving {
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

// --- src/engraving/dom/rootitem.h ---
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

export namespace mu::engraving {
struct Score;

//! Retained as the RootItem type in the public property catalogue.
struct RootItem : EngravingItem {
public:
    explicit RootItem(Score *score);

    inline PropertyValue get_property_impl(Pid) const { return PropertyValue(); }

    inline bool set_property_impl(Pid, const PropertyValue &) { return false; }
};
} // namespace mu::engraving

// --- src/engraving/dom/spanner.h ---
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

export namespace mu::engraving {
struct Spanner;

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
public:
    AuthoredOverrideTable authored_overrides;

    struct LayoutData : EngravingItem::LayoutData {};
    DECLARE_LAYOUTDATA_METHODS(Spanner)

    enum class Anchor : unsigned char { SEGMENT, MEASURE, CHORDREST, NOTE };

    ~Spanner();

    inline void clear_dom_links_for_rollback() noexcept {
        start_element_ = {};
        end_element_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    double mag_impl() const;

    void set_score_impl(Score *s);

    inline Fraction tick_impl() const { return tick_; }

    inline Fraction tick2() const { return tick_ + ticks_; }

    inline Fraction ticks() const { return ticks_; }

    void set_tick(const Fraction &);
    void set_tick2(const Fraction &);
    void set_ticks(const Fraction &);

    bool is_voice_specific() const;
    track_idx_t track2() const;
    void set_track2(track_idx_t v);
    track_idx_t effective_track2() const;
    bool can_be_cross_staff() const;

    inline bool play_spanner() const { return play_spanner_; }

    inline void set_play_spanner(bool p) { play_spanner_ = p; }

    inline Anchor anchor() const { return static_cast<Anchor>(element_type_traits(type()).spanner_anchor); }

    loia::usize nsegments() const;

    inline bool segments_empty() const { return nsegments() == 0; }

    void erase_spanner_segments();
    void erase_detached_segments();
    void detach_all_segments();
    bool either_end_visible() const;

    void trigger_layout_impl() const;
    void removed_impl();

    inline void scan_elements_impl(loia::FnRef<void(EngravingItem *)>) {}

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

    Chord *start_chord();
    Chord *end_chord();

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

    bool is_user_modified_impl() const;

protected:

    Spanner(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    Spanner(const Spanner &);
    Spanner(ElementType type, const Spanner &);

    void do_compute_start_element();
    void do_compute_end_element();

    inline bool is_in_spanner_map() const { return element_type_traits(type()).is_in_spanner_map; }

private:
    void reset_segment_overrides(PropertyGroup group);

    ItemId start_element_{};
    ItemId end_element_{};

    bool play_spanner_ = true;

    Fraction tick_ = Fraction(-1, 1);
    Fraction ticks_ = Fraction(0, 1);
    track_idx_t track2_ = muse::nidx;
};

inline Spanner *to_spanner(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spanner());
    return static_cast<Spanner *>(e);
}

inline const Spanner *to_spanner(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_spanner());
    return static_cast<const Spanner *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/textbase.h ---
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

export namespace mu::engraving {
struct TextBase;
struct TextBlock;
struct ValueTextFontParams;

inline constexpr double subscript_size = 0.6;
inline constexpr double subscript_offset = 0.5;    // of x-height
inline constexpr double superscript_offset = -0.9; // of x-height

enum class FrameType : char { NO_FRAME, RECTANGLE, CIRCLE };

enum class VerticalAlignment : signed char { ALIGN_UNDEFINED = -1, ALIGN_NORMAL, ALIGN_SUPER_SCRIPT, ALIGN_SUB_SCRIPT };

enum class FormatId : char { BOLD, ITALIC, UNDERLINE, STRIKE, VALIGN, FONT_SIZE, FONT_FAMILY };

using FormatValue = loia::Variant<loia::Monostate, bool, int, double, loia::String>;

struct CharFormat {
    CharFormat() = default;
    CharFormat(const CharFormat &) = default;
    CharFormat &operator=(const CharFormat &) = default;
    CharFormat(CharFormat &&) noexcept = default;
    CharFormat &operator=(CharFormat &&) noexcept = default;

    bool operator==(const CharFormat &cf) const;

    inline FontStyle style() const { return style_; }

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
    double font_size_ = 12.0;
    loia::String font_family_;
};

struct TextFragment {

public:
    mutable CharFormat format;
    PointF pos; // y is relative to TextBlock->y()
    mutable loia::String text;

    TextFragment() = default;
    TextFragment(const loia::String &s);
    TextFragment(const CharFormat &format, const loia::String &s);
    TextFragment(const TextFragment &) = default;
    TextFragment &operator=(const TextFragment &) = default;
    TextFragment(TextFragment &&) noexcept = default;
    TextFragment &operator=(TextFragment &&) noexcept = default;

    bool operator==(const TextFragment &f) const noexcept;

    TextFragment split(int column);
    muse::draw::Font font(const TextBase *) const;
    muse::draw::Font font(const ValueTextFontParams &params) const;
    double calculated_font_size(const TextBase *) const;
    double calculated_font_size(const ValueTextFontParams &params) const;
    int columns() const;
    void change_format(FormatId id, const FormatValue &data);

private:
    void resolve_fallback(muse::draw::Font::Type font_type, const muse::draw::FontMetrics &fm, loia::String &family) const;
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

struct TextBase : EngravingItem {
private:

    M_PROPERTY2(bool, is_text_linked_to_master, set_text_linked_to_master, true)

public:

    ~TextBase();

    Text &operator=(const Text &) = delete;

    inline Align align() const { return align_; }

    inline void set_align(Align a) { align_ = a; }

    inline AlignH position() const { return position_; }

    inline void set_position(AlignH val) { position_ = val; }

    static inline loia::String plain_to_xml_text(const loia::String &s) { return muse::text_ops::xml_escape(s); }

    inline void set_plain_text(const loia::String &t) { set_xml_text(plain_to_xml_text(t)); }

    void set_xml_text(const loia::String &);
    void set_xml_text_impl(const loia::String &);

    inline void set_xml_text(const char *str) { set_xml_text(muse::text_ops::from_utf8(str)); }

    void check_custom_formatting(const loia::String &);
    loia::String xml_text() const;
    const loia::String &xml_text(loia::String &generated) const;
    loia::String plain_text() const;

    double line_spacing() const;
    double line_height() const;
    double base_line_impl() const;

    inline bool empty() const { return xml_text().empty(); }

    inline void clear() { set_xml_text(loia::String()); }

    FontStyle font_style() const;
    loia::String family() const;
    double size() const;

    void set_output_format(FormatId id, const FormatValue &value);

    void set_font_style(const FontStyle &val);
    void set_family(const loia::String &val);
    void set_size(const double &val);

    inline bool anchor_to_end_of_previous() const { return anchor_to_end_of_previous_; }

    inline void set_anchor_to_end_of_previous(bool v) { anchor_to_end_of_previous_ = v; }

    inline bool has_parent_segment() const { return ownership_parent() && parent()->is_segment(); }

    inline const Shape &high_res_shape() const { return ldata()->high_res_shape.value(); }

    friend struct TextBlock;
    friend struct TextFragment;

    static loia::String un_escape(loia::String s);
    static loia::String escape(loia::String s);

    loia::Vec<TextFragment> fragment_list() const; // for MusicXML formatted export

    muse::draw::Font font() const;
    muse::draw::FontMetrics font_metrics() const;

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

    inline void set_text_style_type(TextStyleType id) { text_style_type_ = id; }

    void init_text_style_type(TextStyleType id);
    void init_text_style_type(TextStyleType id, bool preserve_different);
    void init_element_style_impl(const ElementStyle *);

    static const loia::String undefined_font_family;
    static const double undefined_font_size;

    inline bool bold() const { return font_style() & FontStyle::BOLD; }

    inline bool italic() const { return font_style() & FontStyle::ITALIC; }

    inline bool underline() const { return font_style() & FontStyle::UNDERLINE; }

    inline bool strike() const { return font_style() & FontStyle::STRIKE; }

    inline void set_bold(bool val) { set_font_style(val ? font_style() + FontStyle::BOLD : font_style() - FontStyle::BOLD); }

    inline void set_italic(bool val) { set_font_style(val ? font_style() + FontStyle::ITALIC : font_style() - FontStyle::ITALIC); }

    inline void set_underline(bool val) { set_font_style(val ? font_style() + FontStyle::UNDERLINE : font_style() - FontStyle::UNDERLINE); }

    inline void set_strike(bool val) { set_font_style(val ? font_style() + FontStyle::STRIKE : font_style() - FontStyle::STRIKE); }

    bool has_custom_formatting() const;

    inline FrameType frame_type() const { return frame_type_; }

    inline void set_frame_type(FrameType val) { frame_type_ = val; }

    inline double text_line_spacing() const { return text_line_spacing_; }

    inline void set_text_line_spacing(double val) { text_line_spacing_ = val; }

    inline Color bg_color() const { return bg_color_; }

    inline void set_bg_color(const Color &val) { bg_color_ = val; }

    inline Color frame_color() const { return frame_color_; }

    inline void set_frame_color(const Color &val) { frame_color_ = val; }

    inline Spatium frame_width() const { return frame_width_; }

    inline void set_frame_width(Spatium val) { frame_width_ = val; }

    inline Spatium padding_width() const { return padding_width_; }

    inline void set_padding_width(Spatium val) { padding_width_ = val; }

    inline Spatium frame_round() const { return frame_round_; }

    inline void set_frame_round(Spatium val) { frame_round_ = val; }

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
    void create_blocks(LayoutData *ldata, bool source_only = false, const loia::String *display_text = nullptr) const;
    void layout_frame();
    void layout_frame(LayoutData *ldata) const;

    //! NOTE It can only be set for some types of text, see who has the setter.
    //! At the moment it's: Text, Jump, Marker
    inline bool layout_to_parent_width() const { return layout_to_parent_width_; }

    bool position_relative_to_notehead_rest() const;

    inline void set_voice_assignment(VoiceAssignment v) { voice_assignment_ = v; }

    inline VoiceAssignment voice_assignment() const { return voice_assignment_; }

    inline void set_direction(DirectionV v) { direction_ = v; }

    inline DirectionV direction() const { return direction_; }

    inline void set_center_between_staves(AutoOnOff v) { center_between_staves_ = v; }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    void gen_text();

    inline double symbol_size() const { return symbol_size_; }

    inline void set_symbol_size(double v) { symbol_size_ = v; }

    inline double symbol_scale() const { return symbol_scale_; }

    inline void set_symbol_scale(double v) { symbol_scale_ = v; }

    bool has_symbol_scale() const;

    inline bool has_symbol_size() const { return !has_symbol_scale(); }

    double spatium_scaling() const;

    inline double text_angle() const { return text_angle_; }

    inline void set_text_angle(double v) { text_angle_ = v; }

    PointF default_pos_impl() const;

protected:
    TextBase(const ElementType &type, EngravingObject *parent = 0, TextStyleType tid = TextStyleType::DEFAULT,
             ElementFlags = ElementFlag::NOTHING);
    TextBase(const ElementType &type, EngravingObject *parent, ElementFlags);
    TextBase(const TextBase &);
    TextBase(ElementType type, const TextBase &);

    bool prepare_format(const loia::String &token, CharFormat &format) const;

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
    loia::String gen_text(const LayoutData *ldata, bool source_only = false) const;

    loia::String strip_text(bool, bool, bool) const;

    void init_base_format();
    void set_format(FormatId id, const FormatValue &val);
    CharFormat fragments_format() const;

    Align align_;

    AlignH position_ = AlignH::LEFT;

    FrameType frame_type_ = FrameType::NO_FRAME;
    double text_line_spacing_ = 1.0;
    Color bg_color_;
    Color frame_color_;
    Spatium frame_width_;
    Spatium padding_width_;
    Spatium frame_round_;

    // there are two representations of text; only one
    // might be valid and the other can be constructed from it

    loia::String text_; // cached
    bool text_invalid_ = true;

    TextStyleType text_style_type_ = TextStyleType::DEFAULT; // text style id

    double symbol_size_ = 18.0;
    double symbol_scale_ = 1.0;

    CharFormat base_format_;

    VoiceAssignment voice_assignment_ = VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
    DirectionV direction_ = DirectionV::AUTO;
    AutoOnOff center_between_staves_ = AutoOnOff::AUTO;
    bool anchor_to_end_of_previous_ = false;

    double text_angle_ = 0.0;
};

inline TextBase *to_text_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_base());
    return static_cast<TextBase *>(e);
}

inline const TextBase *to_text_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_base());
    return static_cast<const TextBase *>(e);
}

} // namespace mu::engraving

// --- src/engraving/dom/symbol.h ---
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

export namespace mu::engraving {
struct Segment;
struct EngravingFont;

//---------------------------------------------------------
//   @@ Symbol
///    Symbol constructed from builtin symbol.
//
//   @P symbol       string       the SMuFL name of the symbol
//---------------------------------------------------------

struct Symbol : BSymbol {
private:
    DECLARE_CLASSOF(ElementType::SYMBOL)

public:
    Symbol(const ElementType &type, EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    Symbol(EngravingObject *parent, ElementFlags f = ElementFlag::NOTHING);
    Symbol(const Symbol &);

    Symbol &operator=(const Symbol &) = delete;

    void set_sym(SymId s, EngravingFont *sf = nullptr);

    inline void set_score_font(EngravingFont *font) { score_font_ = font; }

    inline void set_symbols_size(double size) { symbols_size_ = size; }

    inline void set_sym_angle(double angle) { sym_angle_ = angle; }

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
private:
    DECLARE_CLASSOF(ElementType::FSYMBOL)

public:
    FSymbol(DummyParentOr<EngravingItem> parent);
    FSymbol(const FSymbol &);

    loia::String to_string() const;

    inline double base_line_impl() const { return 0.0; }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline const muse::draw::Font &font() const { return font_; }

    inline char32_t code() const { return code_; }

    void set_font(const muse::draw::Font &f);

    inline void set_code(char32_t val) { code_ = val; }

private:
    muse::draw::Font font_;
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
} // namespace mu::engraving

// --- src/engraving/dom/chordrest.h ---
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

export namespace mu::engraving {
struct Breath;
enum class CrossMeasure : signed char { UNKNOWN = -1, NONE = 0, FIRST, SECOND };

struct Articulation;
struct BeamBase;
struct BeamSegment;

struct BeamletRef {
    BeamBase *beam = nullptr;
    loia::u32 index = 0;
};
struct Lyrics;
struct Measure;
struct Score;
struct Segment;
struct Slur;
struct StaffType;
enum class SegmentType;

enum class TabBeamGrid : char { NONE = 0, INITIAL, MEDIALFINAL, NUM_OF };

//    Base class for chords and rests, which can belong to a beam.

struct ChordRest : DurationElement {
private:
    DECLARE_CLASSOF(ElementType::INVALID) // dummy

public:
    ChordRest(const ElementType &type, DummyParentOr<Segment> parent);
    ChordRest(const ChordRest &, bool link = false);
    ChordRest(ElementType type, const ChordRest &, bool link = false);
    ChordRest &operator=(const ChordRest &) = delete;
    ~ChordRest();

    inline void clear_dom_links_for_rollback() noexcept {
        beam_ = {};
        lyrics_.clear();
        el_.clear();
        DurationElement::clear_dom_links_for_rollback();
    }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void unlink_tracked_impl();

    Segment *segment() const noexcept;

    inline void set_beam_mode(BeamMode m) { beam_mode_ = m; }

    inline BeamMode beam_mode() const { return beam_mode_; }

    void set_beam(Beam *b);
    void set_beamlet(loia::Optional<BeamletRef> ref);

    inline void clear_beamlet() { set_beamlet(loia::nullopt); }

    const BeamSegment *beamlet() const;

    Beam *beam() const;

    inline Beam *authored_beam() const noexcept { return resolve_dom_handle(score_, beam_); }

    inline BeamId authored_beam_id() const noexcept { return beam_; }

    inline int beams() const { return duration_type_.hooks(); }

    double up_pos() const;
    double down_pos() const;

    double right_edge() const;

    inline bool is_small() const { return is_small_; }

    inline void set_small(bool val) { is_small_ = val; }

    inline int staff_move() const { return staff_move_; }

    inline void set_staff_move(int val) { staff_move_ = val; }

    inline int stored_staff_move() const { return stored_staff_move_; }

    inline staff_idx_t v_staff_idx_impl() const { return staff_idx() + staff_move_; }

    void check_staff_move_validity();

    inline const TDuration duration_type() const { return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_ : duration_type_; }

    inline const TDuration actual_duration_type() const { return duration_type_; }

    void set_duration_type(DurationType t);
    void set_duration_type(const Fraction &ticks);
    void set_duration_type(TDuration v);

    inline void set_dots(int n) { duration_type_.set_dots(n); }

    inline int dots() const {
        return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_.dots() :
                                                       (cross_measure_ == CrossMeasure::SECOND ? 0 : duration_type_.dots());
    }

    inline int actual_dots() const { return duration_type_.dots(); }

    inline Fraction duration_type_ticks() const {
        return cross_measure_ == CrossMeasure::FIRST ? cross_measure_t_dur_.ticks() : duration_type_.ticks();
    }

    void set_track_impl(track_idx_t val);

    inline DomHandleRange<Lyrics> lyrics() const noexcept { return DomHandleRange<Lyrics>(score(), lyrics_.as_span()); }

    inline const loia::Vec<LyricsId> &lyrics_ids() const noexcept { return lyrics_; }

    void delete_all_lyrics();
    loia::Vec<Lyrics *> take_lyrics();

    Lyrics *lyrics(int verse) const;
    Lyrics *lyrics(int verse, PlacementV) const;
    int last_verse(PlacementV) const;
    bool is_melisma_end() const;
    void set_melisma_end(bool v);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void remove_delete_beam(bool beamed);
    void replace_beam(Beam *new_beam);

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    //! TODO Look like a hack, see using
    inline void add_fermata(Fermata *f) { add_el(f); }

    inline void remove_fermata(Fermata *f) { remove_el(f); }

    //! --------------------------------

    Slur *slur(const ChordRest *second_chord_rest = nullptr) const;

    inline CrossMeasure cross_measure() const { return cross_measure_; }

    inline void set_cross_measure(CrossMeasure val) { cross_measure_ = val; }

    // the following two functions should not be used, unless absolutely necessary;
    // the cross-measure duration is best managed through setDuration() and crossMeasureSetup()
    inline TDuration cross_measure_duration_type() const { return cross_measure_t_dur_; }

    inline void set_cross_measure_duration_type(TDuration v) { cross_measure_t_dur_ = v; }

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps = PropertyFlags::NOSTYLE);
    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    bool is_grace() const;
    bool is_grace_before() const;
    bool is_grace_after() const;
    Breath *has_breath_mark() const;

    Segment *next_segment_after_cr(SegmentType types) const;

    void set_score_impl(Score *s);

    inline bool is_full_measure_rest() const { return duration_type_ == DurationType::V_MEASURE; }

    void remove_markings(bool keep_tremolo = false);

    bool is_before_impl(const EngravingItem *) const;

    double intrinsic_mag() const;

    struct TabDurationData {
        PointF pos;
        RectF bbox;
        const StaffType *tab = nullptr;
        loia::String text;
        double mag = 1.0;
        double beam_length = 0.0;
        int beam_level = 0;
        TabBeamGrid beam_grid = TabBeamGrid::NONE;
        bool repeat = false;
        bool visible = true;
    };

    inline const TabDurationData *tab_dur() const { return has_layout_data() && ldata()->tab_dur ? &*ldata()->tab_dur : nullptr; }

    struct JianpuDurationLineData {
        PointF pos;
        RectF bbox;
        double line_width = 0.0;
        double len = 0.0;
        Color color;
        track_idx_t track = muse::nidx;
        bool visible = true;
    };

    const loia::Vec<JianpuDurationLineData> &jianpu_duration_lines() const;

    bool is_below_cross_beam(const BeamBase *beam_base) const;

    bool has_following_jump_item() const;
    bool has_preceding_jump_item() const;

    struct LayoutData : public DurationElement::LayoutData {
        loia::Optional<TabDurationData> tab_dur;
        loia::Vec<JianpuDurationLineData> jianpu_duration_lines;
        bool melisma_end = false;
        loia::Optional<Beam *> rendered_beam;
        loia::Optional<BeamletRef> beamlet;
        ld_field<bool> up = {"[ChordRest] up", true}; // actual stem direction
    };
    DECLARE_LAYOUTDATA_METHODS(ChordRest)

    //! DEPRECATED ------
    inline void set_up(bool val) { mutldata()->up = val; }

    inline bool up() const { return ldata()->up; }

    //! -----------------

protected:

    void add_el(EngravingItem *e);
    bool remove_el(EngravingItem *e);
    void delete_all_els();

    loia::Vec<LyricsId> lyrics_;

    BeamId beam_{};
    BeamMode beam_mode_ = BeamMode::INVALID;
    bool is_small_ = false;

    // CrossMeasure: combine 2 tied notes if across a bar line and can be combined in a single duration
    CrossMeasure cross_measure_ = CrossMeasure::UNKNOWN; ///< 0: no cross-measure modification; 1: 1st note of a mod.; -1: 2nd note
    TDuration cross_measure_t_dur_;                      ///< the total Duration type of the combined notes

private:

    void process_siblings(loia::FnRef<void(EngravingItem *)> func);

    loia::Vec<ItemId> el_;
    TDuration duration_type_;
    int staff_move_ = 0;        // -1, 0, +1, used for crossbeaming
    int stored_staff_move_ = 0; // used to remember and re-apply staff move if needed
};

inline ChordRest *to_chord_rest(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_rest());
    return static_cast<ChordRest *>(e);
}

inline const ChordRest *to_chord_rest(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_rest());
    return static_cast<const ChordRest *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/segment.h ---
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

export namespace mu::engraving {
struct Factory;
struct GraceNotesGroup;
struct Measure;
struct Segment;
struct ChordRest;
struct Spanner;
struct System;

//
//    Type values determine the order of segments for a given tick

enum class SegmentType {
    ///.\{
    INVALID = 0x0,
    BEGIN_BAR_LINE = 0x1,
    HEADER_CLEF = 0x2,
    KEY_SIG = 0x4,
    AMBITUS = 0x8,
    BREATH = 0x10,
    TIME_SIG = 0x20,
    START_REPEAT_BAR_LINE = 0x40,
    CLEF_START_REPEAT_ANNOUNCE = 0x80,
    KEY_SIG_START_REPEAT_ANNOUNCE = 0x100,
    TIME_SIG_START_REPEAT_ANNOUNCE = 0x200,
    CLEF = 0x400,
    BAR_LINE = 0x800,
    //--
    TIME_TICK = 0x1000,
    CHORD_REST = 0x2000,
    //--
    CLEF_REPEAT_ANNOUNCE = 0x4000,
    KEY_SIG_REPEAT_ANNOUNCE = 0x8000,
    TIME_SIG_REPEAT_ANNOUNCE = 0x10000,
    //--
    END_BAR_LINE = 0x20000,
    KEY_SIG_ANNOUNCE = 0x40000,
    TIME_SIG_ANNOUNCE = 0x80000,
    //--
    ALL = -1, ///< Includes all barline types
    /// Alias for `BeginBarLine | StartRepeatBarLine | BarLine | EndBarLine`
    BAR_LINE_TYPES = BEGIN_BAR_LINE | START_REPEAT_BAR_LINE | BAR_LINE | END_BAR_LINE,
    COURTESY_TIME_SIG_TYPES = TIME_SIG_ANNOUNCE | TIME_SIG_REPEAT_ANNOUNCE | TIME_SIG_START_REPEAT_ANNOUNCE,
    COURTESY_KEY_SIG_TYPES = KEY_SIG_ANNOUNCE | KEY_SIG_REPEAT_ANNOUNCE | KEY_SIG_START_REPEAT_ANNOUNCE,
    COURTESY_CLEF_TYPES = CLEF_REPEAT_ANNOUNCE | CLEF_START_REPEAT_ANNOUNCE,
    TIME_SIG_TYPES = TIME_SIG | COURTESY_TIME_SIG_TYPES,
    KEY_SIG_TYPES = KEY_SIG | COURTESY_KEY_SIG_TYPES,
    CLEF_TYPES = CLEF | HEADER_CLEF | COURTESY_CLEF_TYPES,
    // Only types with non-null duration
    DURATION = TIME_TICK | CHORD_REST,
    ///\}
};

constexpr SegmentType operator|(const SegmentType t1, const SegmentType t2) {
    return static_cast<SegmentType>(static_cast<int>(t1) | static_cast<int>(t2));
}

constexpr bool operator&(const SegmentType t1, const SegmentType t2) { return static_cast<int>(t1) & static_cast<int>(t2); }

constexpr SegmentType operator~(const SegmentType &t) { return static_cast<SegmentType>(~static_cast<int>(t)); }

//    A segment holds all vertical aligned staff elements.
//    Segments are typed and contain only Elements of the same type.
//
//    All Elements in a segment start at the same tick. The Segment can store one EngravingItem for
//    each voice in each staff in the score.
//    Some elements (Clef, KeySig, TimeSig etc.) are assumed to always have voice zero
//    and can be found via element(staff_idx * VOICES);

//    Segments are children of Measures and store Clefs, KeySigs, TimeSigs,
//    BarLines and ChordRests.
//
//   @P annotations     array[EngravingItem]    the list of annotations (read only)
//   @P next            Segment           the next segment in the whole score; null at last score segment (read-only)
//   @P nextInMeasure   Segment           the next segment in measure; null at last measure segment (read-only)
//   @P prev            Segment           the previous segment in the whole score; null at first score segment (read-only)
//   @P prevInMeasure   Segment           the previous segment in measure; null at first measure segment (read-only)
//   @P segmentType     enum (Segment.All, .Ambitus, .BarLine, .Breath, .ChordRest, .Clef, .EndBarLine, .Invalid, .KeySig, .KeySigAnnounce, .StartRepeatBarLine, .TimeSig, .TimeSigAnnounce)
//   @P tick            int               midi tick position (read only)

struct Segment final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SEGMENT)

public:

    ~Segment();

    inline void clear_dom_links_for_rollback() noexcept {
        elist_mask_.clear();
        elist_.clear();
        annotations_.clear();
        pre_appended_items_.clear();
        pre_appended_count_ = 0;
        has_pre_appended_shapes_ = 0;
        EngravingItem::clear_dom_links_for_rollback();
    }

    void set_ownership_parent(DummyParentOr<Measure> parent);

    void set_score_impl(Score *);

    inline bool is_active() const { return !is_time_tick_type() && enabled() && visible(); }

    static constexpr loia::u32 invalid_seg_index = ~loia::u32{0};

    inline loia::u32 seg_index() const noexcept { return seg_index_; }

    Segment *next() const;

    Segment *next(SegmentType) const;
    Segment *next_active() const;
    Segment *next_enabled() const;
    Segment *next_in_staff(staff_idx_t staff_idx, SegmentType t = SegmentType::CHORD_REST) const;

    Segment *prev() const;

    Segment *prev(SegmentType) const;
    Segment *prev_with_elements_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev_active() const;
    Segment *prev_enabled() const;

    // don’t stop at measure boundary:
    Segment *next1() const;
    Segment *next1enabled() const;
    Segment *next1_mm() const;
    Segment *next1(SegmentType) const;
    Segment *next1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *next1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *next1_mm(SegmentType) const;

    Segment *prev1() const;
    Segment *prev1_with_elems_on_staff(staff_idx_t staff_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev1_with_elems_on_track(track_idx_t track_idx, SegmentType seg_type = SegmentType::CHORD_REST) const;
    Segment *prev1enabled() const;
    Segment *prev1_mm() const;
    Segment *prev1(SegmentType) const;
    Segment *prev1_mm(SegmentType) const;

    Segment *next_cr(track_idx_t track = muse::nidx, bool same_staff = false) const;

    ChordRest *next_chord_rest(track_idx_t track, bool backwards = false, bool stop_at_measure_boundary = false) const;

    Segment *rendered_next() const;
    Segment *rendered_next(SegmentType types) const;
    Segment *rendered_prev() const;
    Segment *rendered_prev(SegmentType types) const;
    Segment *rendered_next1() const;
    Segment *rendered_prev1() const;
    Segment *rendered_prev1(SegmentType types) const;
    Segment *rendered_prev1_mm() const;
    bool rendered_is_before(const Segment *other) const;
    Segment *rendered_next_cr(track_idx_t track, bool same_staff) const;
    Segment *rendered_next1_enabled() const;
    Segment *rendered_prev1_enabled() const;
    Segment *rendered_prev1_mm_enabled() const;
    Segment *rendered_next_active() const;
    Segment *rendered_prev_active() const;
    Segment *rendered_next_enabled() const;
    Segment *rendered_prev_enabled() const;
    Segment *rendered_next_in_staff(staff_idx_t staff, SegmentType type) const;
    Segment *rendered_next1_with_elems_on_staff(staff_idx_t staff, SegmentType type) const;

    bool has_effective_elements() const;
    bool has_effective_elements(staff_idx_t staff) const;
    bool has_effective_elements(track_idx_t first, track_idx_t last) const;
    EngravingItem *effective_element(track_idx_t track) const;
    loia::Vec<EngravingItem *> effective_elements() const;
    void add_display_copy(const EngravingItem &source);
    void add_display_item(EngravingItem *item);
    void remove_display_item(EngravingItem *item);
    loia::Vec<EngravingItem *> rendered_annotations() const;
    void add_generated(EngravingItem *item);
    void remove_generated(EngravingItem *item);
    bool owns_generated(const EngravingItem *item) const;

    inline bool enabled() const { return ldata()->enabled; }

    inline void set_enabled(bool value) { mutldata()->enabled = value; }

    inline bool header() const { return ldata()->header; }

    inline void set_header(bool value) { mutldata()->header = value; }

    inline bool trailer() const { return ldata()->trailer; }

    inline void set_trailer(bool value) { mutldata()->trailer = value; }

    struct LayoutData : EngravingItem::LayoutData {
        ~LayoutData();
        loia::Vec<EngravingItem *> display_copies;
        loia::Vec<EngravingItem *> display_annotations;
        loia::Vec<bool> suppressed_source_tracks;
        loia::Vec<EngravingItem *> suppressed_annotations;
        bool suppressed = false;
        loia::Vec<EngravingItem *> generated;
        bool enabled = true;
        bool header = false;
        bool trailer = false;
        static constexpr loia::u32 invalid_rendered_index = ~loia::u32{0};
        loia::u32 rendered_index = invalid_rendered_index;
    };
    DECLARE_LAYOUTDATA_METHODS(Segment)

    template <typename Fn>
    bool any_effective_element(Fn &&fn) const {
        const auto *ld = ldata();
        if (ld->suppressed) return false;
        if (ld->suppressed_source_tracks.empty() && ld->display_copies.empty() && ld->generated.empty()) {
            for (auto *item : elist())
                if (fn(item)) return true;
        } else {
            for (track_idx_t track = 0; track < ntracks_; ++track)
                if (auto *item = resolve_effective_element(*ld, track); item && fn(item)) return true;
        }
        return false;
    }

    template <typename Fn>
    void for_each_effective_element(Fn &&fn) const {
        any_effective_element([&](EngravingItem *item) {
            fn(item);
            return false;
        });
    }

    template <typename Fn>
    void for_each_rendered_annotation(Fn &&fn) const {
        const auto *ld = ldata();
        if (ld->suppressed_annotations.empty()) {
            for (auto *item : annotations()) fn(item);
        } else {
            for (auto *item : annotations())
                if (!muse::contains(ld->suppressed_annotations, item)) fn(item);
        }
        for (auto *item : ld->display_annotations) fn(item);
    }

    inline EngravingItem *element(track_idx_t track) const noexcept {
        if (track >= ntracks_) {
            return nullptr;
        }
        const loia::usize word = track >> 6;
        const loia::u64 bit = loia::u64{1} << (track & 63);
        if ((elist_mask_[word] & bit) == 0) {
            return nullptr;
        }
        return resolve_dom_handle(score_, elist_[element_rank(track)]);
    }

    inline track_idx_t ntracks() const noexcept { return ntracks_; }

    inline DomHandleRange<EngravingItem> elist() const noexcept { return DomHandleRange<EngravingItem>(score(), elist_.as_span()); }

    inline const loia::SmallVec<ItemId, 4> &elist_ids() const noexcept { return elist_; }

    void remove_element(track_idx_t track);
    void set_element(track_idx_t track, EngravingItem *el);
    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    inline Measure *measure() const noexcept {
        const ObjectId p = parent_id();
        return p.type() == ElementType::MEASURE ? resolve_dom_handle(score_, DomHandle<Measure>{p.id}) : nullptr;
    }

    System *system() const;

    void insert_staff(staff_idx_t staff);
    void remove_staff(staff_idx_t staff);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void swap_elements(track_idx_t i1, track_idx_t i2);

    void sort_staves(loia::Vec<staff_idx_t> &dst);
    const char *sub_type_name() const;

    static const char *sub_type_name(SegmentType);
    static SegmentType segment_type(ElementType type);

    inline SegmentType segment_type() const { return segment_type_; }

    void set_segment_type(SegmentType t);

    inline bool empty() const { return flag(ElementFlag::EMPTY); }

    inline bool end_of_measure_change() const {
        return flag(ElementFlag::END_OF_MEASURE_CHANGE);
    } // Key/time sigs which should be placed at the end of the measure

    inline void set_end_of_measure_change(bool val) const { set_flag(ElementFlag::END_OF_MEASURE_CHANGE, val); }

    void fix_staff_idx();

    inline double stretch() const { return stretch_; }

    inline void set_stretch(double v) { stretch_ = v; }

    inline Fraction rtick_impl() const { return tick_; }

    void set_rtick(const Fraction &v);

    Fraction tick_impl() const;

    inline Fraction ticks() const { return ticks_; }

    inline void set_ticks(const Fraction &v) { ticks_ = v; }

    double width_in_staff(staff_idx_t staff_idx, SegmentType next_seg_type = SegmentType::CHORD_REST) const;
    Fraction ticks_in_staff(staff_idx_t staff_idx) const;

    bool splits_tuplet() const;

    inline DomHandleRange<EngravingItem> annotations() const noexcept {
        return DomHandleRange<EngravingItem>(score(), annotations_.as_span());
    }

    inline const loia::Vec<ItemId> &annotation_ids() const noexcept { return annotations_; }

    // Display-only storage operations: no staff/instrument cache registration.
    void add_layout_annotation(EngravingItem *item);
    void remove_layout_copy(EngravingItem *item);
    void clear_annotations();
    void remove_annotation(EngravingItem *e);
    bool has_annotation_or_element(ElementType type, track_idx_t min_track, track_idx_t max_track) const;
    bool has_annotation_or_element(staff_idx_t staff_idx) const;
    EngravingItem *find_annotation(ElementType type, track_idx_t min_track, track_idx_t max_track) const;
    loia::Vec<EngravingItem *> find_annotations(ElementType type, track_idx_t min_track, track_idx_t max_track) const;

    inline bool has_elements() const noexcept { return !elist_.empty(); }

    bool has_elements(track_idx_t min_track, track_idx_t max_track) const;

    inline bool has_elements(staff_idx_t staff_idx) const {
        static_assert(::mu::engraving::voices == 4);
        if (staff_idx >= (static_cast<loia::usize>(ntracks_) + ::mu::engraving::voices - 1) / ::mu::engraving::voices) {
            return false;
        }
        const track_idx_t start_track = staff_idx * ::mu::engraving::voices;
        const loia::usize word = start_track >> 6;
        const unsigned shift = static_cast<unsigned>(start_track & 63);
        return (elist_mask_[word] & (loia::u64{0xF} << shift)) != 0;
    }

    bool all_elements_invisible() const;

    inline Spatium extra_leading_space() const { return extra_leading_space_; }

    inline void set_extra_leading_space(Spatium v) { extra_leading_space_ = v; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool operator<(const Segment &) const;
    bool operator>(const Segment &) const;

    EngravingItem *first_element_of_segment(staff_idx_t active_staff) const;
    EngravingItem *next_element_of_segment(EngravingItem *e, staff_idx_t active_staff) const;

    EngravingItem *first_element(staff_idx_t staff_idx) const;

    inline loia::Vec<Shape> shapes() { return shapes_; }

    inline const loia::Vec<Shape> &shapes() const { return shapes_; }

    inline const Shape &staff_shape(staff_idx_t staff_idx) const { return shapes_[staff_idx]; }

    inline Shape &staff_shape(staff_idx_t staff_idx) { return shapes_[staff_idx]; }

    inline void clear_shapes() {
        for (auto &shape : shapes_) shape.clear();
        has_pre_appended_shapes_ = 0;
    }

    void create_shapes();
    void create_shape(staff_idx_t staff_idx);
    double min_right() const;
    double min_left() const;

    inline double width_offset() const { return width_offset_; }

    inline void clear_width_offset() { width_offset_ = 0.0; }

    inline void add_width_offset(double w) { width_offset_ += w; }

    inline void set_width_offset(double w) { width_offset_ = w; }

    double elements_top_offset_from_skyline(staff_idx_t staff_index) const;
    double elements_bottom_offset_from_skyline(staff_idx_t staff_index) const;

    //! spacing is additional width of segment, for example accidental needs this spacing to avoid overlapping
    void set_spacing(double);
    double spacing() const;

    // some helper function
    inline ChordRest *cr(track_idx_t track) const { return to_chord_rest(element(track)); }

    inline bool is_type(const SegmentType t) const { return int(segment_type_) & int(t); }

    inline bool is_just_type(const SegmentType t) const { return segment_type_ == t; }

    inline bool is_begin_bar_line_type() const { return segment_type_ == SegmentType::BEGIN_BAR_LINE; }

    inline bool is_clef_type() const { return segment_type_ == SegmentType::CLEF; }

    inline bool is_header_clef_type() const { return segment_type_ == SegmentType::HEADER_CLEF; }

    inline bool is_key_sig_type() const { return segment_type_ == SegmentType::KEY_SIG; }

    inline bool is_ambitus_type() const { return segment_type_ == SegmentType::AMBITUS; }

    inline bool is_time_sig_type() const { return segment_type_ == SegmentType::TIME_SIG; }

    bool has_time_sig_above_staves() const;
    bool make_space_for_time_sig_above_staves() const;
    bool has_time_sig_across_staves() const;

    inline bool is_start_repeat_bar_line_type() const { return segment_type_ == SegmentType::START_REPEAT_BAR_LINE; }

    inline bool is_bar_line_type() const { return segment_type_ == SegmentType::BAR_LINE; }

    inline bool is_breath_type() const { return segment_type_ == SegmentType::BREATH; }

    inline bool is_chord_rest_type() const { return segment_type_ == SegmentType::CHORD_REST; }

    inline bool is_clef_repeat_announce_type() const { return segment_type_ == SegmentType::CLEF_REPEAT_ANNOUNCE; }

    inline bool is_key_sig_repeat_announce_type() const { return segment_type_ == SegmentType::KEY_SIG_REPEAT_ANNOUNCE; }

    inline bool is_time_sig_repeat_announce_type() const { return segment_type_ == SegmentType::TIME_SIG_REPEAT_ANNOUNCE; }

    inline bool is_end_bar_line_type() const { return segment_type_ == SegmentType::END_BAR_LINE; }

    inline bool is_key_sig_announce_type() const { return segment_type_ == SegmentType::KEY_SIG_ANNOUNCE; }

    inline bool is_time_sig_announce_type() const { return segment_type_ == SegmentType::TIME_SIG_ANNOUNCE; }

    inline bool is_courtesy_segment() const {
        return segment_type_ &
               (SegmentType::COURTESY_TIME_SIG_TYPES | SegmentType::COURTESY_KEY_SIG_TYPES | SegmentType::COURTESY_CLEF_TYPES);
    }

    inline bool is_time_tick_type() const { return segment_type_ == SegmentType::TIME_TICK; }

    inline bool is_right_aligned() const { return is_clef_type() || is_breath_type(); }

    inline bool is_mm_rest_segment() const {
        if (!is_chord_rest_type()) return false;
        EngravingItem *first = element(0);
        return first && first->is_mm_rest();
    }

    bool can_write_spanner_start_end(track_idx_t track, const Spanner *spanner) const;

    Fraction shortest_chord_rest() const;

    bool has_accidentals() const;

    inline const loia::Vec<GraceNotesGroup *> &pre_appended_items() const { return pre_appended_items_; }

    inline GraceNotesGroup *pre_appended_item(track_idx_t track) const {
        return track < pre_appended_items_.size() ? pre_appended_items_[track] : nullptr;
    }

    inline bool has_pre_appended_items() const { return pre_appended_count_ != 0; }

    inline bool has_pre_appended_shapes() const { return has_pre_appended_shapes_ != 0; }

    inline void mark_pre_appended_shapes() { has_pre_appended_shapes_ = 1; }

    inline void clear_pre_appended_shapes() { has_pre_appended_shapes_ = 0; }

    inline void pre_append(GraceNotesGroup *item, track_idx_t track) {
        if (!item) {
            clear_pre_appended(track);
            return;
        }
        LOIA_DEBUG_ASSERT(track < ntracks_);
        if (track >= ntracks_) {
            return;
        }
        if (pre_appended_items_.empty()) {
            pre_appended_items_ = loia::Vec<GraceNotesGroup *>::filled(ntracks_, nullptr);
        }
        auto *&slot = pre_appended_items_[track];
        pre_appended_count_ += static_cast<loia::u32>(slot == nullptr);
        slot = item;
    }

    inline void clear_pre_appended(track_idx_t track) {
        if (track >= pre_appended_items_.size()) {
            return;
        }
        auto *&slot = pre_appended_items_[track];
        if (!slot) {
            return;
        }
        slot = nullptr;
        --pre_appended_count_;
        if (pre_appended_count_ == 0) {
            pre_appended_items_ = {};
        }
    }

    bool goes_before(const Segment *next_segment, bool rendered = false) const;

    void check_empty() const;

    double x_pos_in_system_coords() const;
    void set_x_pos_in_system_coords(double x);

    bool is_tuplet_subdivision_on_staff(staff_idx_t staff_idx) const;
    bool is_inside_tuplet_on_staff(staff_idx_t staff_idx) const;

private:

    void add_articulations_to_shape(const Chord *chord, Shape &shape);

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    friend struct SegmentList;
    Segment(DummyParentOr<Measure> m);
    Segment(DummyParentOr<Measure>, SegmentType, const Fraction &);
    Segment(const Segment &);

    void init();
    void check_element(EngravingItem *, track_idx_t track);

    inline void set_empty(bool val) const { set_flag(ElementFlag::EMPTY, val); }

    SegmentType segment_type_ = SegmentType::INVALID;
    loia::u32 seg_index_ = invalid_seg_index;
    Fraction tick_;  // { Fraction(0, 1) };
    Fraction ticks_; // { Fraction(0, 1) };
    Spatium extra_leading_space_;
    double stretch_ = 1.0;
    double width_offset_ = 0.0; // part of the segment width that will not be stretched during system justification

    loia::Vec<ItemId> annotations_;

    inline EngravingItem *resolve_effective_element(const LayoutData &ld, track_idx_t track) const {
        const auto &suppressed = ld.suppressed_source_tracks;
        if (EngravingItem *el = element(track); el && !(track < suppressed.size() && suppressed[track])) return el;
        if (track < ld.display_copies.size() && ld.display_copies[track]) return ld.display_copies[track];
        return track < ld.generated.size() ? ld.generated[track] : nullptr;
    }

    static constexpr loia::usize mask_words_for(loia::usize tracks) noexcept { return (tracks + 63) / 64; }

    inline loia::usize element_rank(track_idx_t track) const noexcept {
        const loia::usize word = track >> 6;
        const unsigned bit = static_cast<unsigned>(track & 63);
        loia::usize rank = 0;
        for (loia::usize w = 0; w < word; ++w) {
            rank += static_cast<loia::usize>(loia::popcount(elist_mask_[w]));
        }
        const loia::u64 below_mask = (loia::u64{1} << bit) - 1;
        rank += static_cast<loia::usize>(loia::popcount(elist_mask_[word] & below_mask));
        return rank;
    }

    void store_element(track_idx_t track, EngravingItem *el);

    loia::u32 ntracks_ = 0;
    loia::u32 pre_appended_count_ : 31 = 0;
    loia::u32 has_pre_appended_shapes_ : 1 = 0;
    loia::SmallVec<loia::u64, 1> elist_mask_;         // 1 bit per track; inline word covers up to 16 staves (64 tracks).
    loia::SmallVec<ItemId, 4> elist_;                 // Packed non-null items in ascending track order.
    loia::Vec<GraceNotesGroup *> pre_appended_items_; // Lazily allocated to ntracks_ only while pre_appended_count_ > 0.
    loia::Vec<Shape> shapes_;                         // size = staves
    double spacing_ = 0;
};

inline Segment *to_segment(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_segment());
    return static_cast<Segment *>(e);
}

inline const Segment *to_segment(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_segment());
    return static_cast<const Segment *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/segmentlist.h ---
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

export namespace mu::engraving {
struct Segment;

struct SegmentKey {
    Fraction rtick;
    SegmentType type = SegmentType::INVALID;
};

struct SegmentList {
    explicit SegmentList(Measure *owner = nullptr);

    void set_source_owner(Measure *owner);

    inline void set_score(Score *score) noexcept { score_ = score; }

    inline void clear_for_rollback() noexcept {
        owner_ = nullptr;
        score_ = nullptr;
        items_.clear();
        keys_.clear();
    }

    inline void set_owner_for_rollback(Measure *owner, Score *score) noexcept {
        owner_ = owner;
        score_ = score;
    }

    void clear();
    loia::Vec<Segment *> take_all();
#ifndef NDEBUG
    void check();
#else
    inline void check() {}
#endif
    SegmentList clone() const;

    inline int size() const { return static_cast<int>(items_.size()); }

    inline bool empty() const noexcept { return items_.empty(); }

    inline DomHandleRange<Segment> items() const noexcept { return DomHandleRange<Segment>(score_, items_.as_span()); }

    inline const loia::Vec<SegmentId> &item_ids() const noexcept { return items_; }

    inline const loia::Vec<SegmentKey> &keys() const noexcept { return keys_; }

    inline Segment *at(int index) const noexcept {
        if (index < 0 || static_cast<loia::usize>(index) >= items_.size()) {
            return nullptr;
        }
        return resolve_dom_handle(score_, items_[static_cast<loia::usize>(index)]);
    }

    inline Segment *first() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(score_, items_.front()); }

    Segment *first_active() const;
    Segment *first(SegmentType) const;
    Segment *first(ElementFlag) const;

    inline Segment *last() const noexcept { return items_.empty() ? nullptr : resolve_dom_handle(score_, items_.back()); }

    Segment *last(ElementFlag) const;
    Segment *last(SegmentType) const;
    Segment *first_cr_segment() const;
    void remove(Segment *);
    void push_back(Segment *);
    void push_front(Segment *);
    void insert(Segment *e, Segment *el); // insert e before el

    void sync_rtick(loia::u32 idx, const Segment *s, const Fraction &rtick) noexcept;
    void sync_type(loia::u32 idx, const Segment *s, SegmentType type) noexcept;

    struct Iterator {
    private:
        const Score *score_ = nullptr;
        const SegmentId *p_ = nullptr;
    public:
        constexpr Iterator() noexcept = default;

        constexpr Iterator(const Score *score, const SegmentId *p) noexcept : score_(score), p_(p) {}

        constexpr Iterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator i = *this;
            ++p_;
            return i;
        }

        constexpr bool operator==(const Iterator &i) const noexcept { return p_ == i.p_; }

        Segment &operator*() const noexcept;
        Segment *operator->() const noexcept;
    };

    struct ConstIterator {
    private:
        const Score *score_ = nullptr;
        const SegmentId *p_ = nullptr;
    public:
        constexpr ConstIterator() noexcept = default;

        constexpr ConstIterator(const Score *score, const SegmentId *p) noexcept : score_(score), p_(p) {}

        constexpr ConstIterator &operator++() noexcept {
            ++p_;
            return *this;
        }

        constexpr ConstIterator operator++(int) noexcept {
            ConstIterator i = *this;
            ++p_;
            return i;
        }

        constexpr bool operator==(const ConstIterator &i) const noexcept { return p_ == i.p_; }

        const Segment &operator*() const noexcept;
        const Segment *operator->() const noexcept;
    };

    inline Iterator begin() noexcept { return Iterator(score_, items_.data()); }

    inline Iterator end() noexcept { return Iterator(score_, items_.data() + items_.size()); }

    inline ConstIterator begin() const noexcept { return ConstIterator(score_, items_.data()); }

    inline ConstIterator end() const noexcept { return ConstIterator(score_, items_.data() + items_.size()); }

private:
    void invalidate_owner();
    void reindex_from(loia::usize start_idx) noexcept;

    Measure *owner_ = nullptr;
    Score *score_ = nullptr;
    loia::Vec<SegmentId> items_;
    loia::Vec<SegmentKey> keys_;
};
} // namespace mu::engraving

// --- src/engraving/dom/measure.h ---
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

/**
 \file
 Definition of class Measure.
*/

export namespace mu::engraving {
struct AccidentalState;
struct BarLine;
struct Chord;
struct ChordRest;
struct MMRestRange;
struct MeasureNumber;
struct MeasureRepeat;
struct Note;
struct Part;
struct Score;
struct Spacer;
struct Staff;
struct System;
struct TieMap;
struct Tuplet;

enum class MeasureNumberMode : char {
    AUTO, // show measure number depending on style
    SHOW, // always show measure number
    HIDE  // don’t show measure number
};

///   Per staff values of measure.

struct MStaff {
    inline explicit MStaff(Score *score = nullptr) noexcept : score_(score) {}

    ~MStaff() noexcept;
    MStaff(const MStaff &);
    MStaff &operator=(const MStaff &) = delete;
    MStaff(MStaff &&other) noexcept;
    MStaff &operator=(MStaff &&other) noexcept;

    inline Score *score() const noexcept { return score_; }

    inline void sync_score(Score *score) noexcept { score_ = score; }

    inline void clear_handles_for_rollback() noexcept {
        score_ = nullptr;
        measure_number_ = {};
        mm_range_text_ = {};
        vspacer_up_ = {};
        vspacer_down_ = {};
    }

    void set_score(Score *);
    void set_track(track_idx_t);

    inline MeasureNumber *measure_number() const noexcept { return resolve_dom_handle(score_, measure_number_); }

    void set_measure_number(MeasureNumber *t) noexcept;

    inline MMRestRange *mm_range_text() const noexcept { return resolve_dom_handle(score_, mm_range_text_); }

    void set_mm_range_text(MMRestRange *r) noexcept;

    inline Spacer *vspacer_up() const noexcept { return resolve_dom_handle(score_, vspacer_up_); }

    void set_vspacer_up(Spacer *s) noexcept;

    inline Spacer *vspacer_down() const noexcept { return resolve_dom_handle(score_, vspacer_down_); }

    void set_vspacer_down(Spacer *s) noexcept;

    inline bool has_voices() const { return has_voices_; }

    inline void set_has_voices(bool val) { has_voices_ = val; }

    inline bool visible() const { return visible_; }

    inline void set_visible(bool val) { visible_ = val; }

    inline bool stemless() const { return stemless_; }

    inline void set_stemless(bool val) { stemless_ = val; }

    inline AutoOnOff hide_if_empty() const { return hide_if_empty_; }

    inline void set_hide_if_empty(AutoOnOff val) { hide_if_empty_ = val; }

    inline bool corrupted() const { return corrupted_; }

    inline void set_corrupted(bool val) { corrupted_ = val; }

    inline int measure_repeat_count() const { return measure_repeat_count_; }

    inline void set_measure_repeat_count(int n) { measure_repeat_count_ = n; }

private:
    Score *score_ = nullptr;
    MeasureNumberId measure_number_{}; // Measure number text object
    MMRestRangeId mm_range_text_{};    // Multi measure rest range text object
    SpacerId vspacer_up_{};
    SpacerId vspacer_down_{};
    bool has_voices_ = false; // indicates that MStaff contains more than one voice,
                              // this changes some layout rules

    bool visible_ = true;
    bool stemless_ = false;
    AutoOnOff hide_if_empty_ = AutoOnOff::AUTO; // whether this MStaff wants its staff to be hidden on its system
                                                // when the staff is empty on that system

    bool corrupted_ = false;
    int measure_repeat_count_ = 0;
};

///    one measure in a system
//
//   @P firstSegment    Segment       the first segment of the measure (read-only)
//   @P lastSegment     Segment       the last segment of the measure (read-only)

struct StaffLinesData {
    loia::Vec<LineF> lines;
    Shape mask;
    RectF bbox;
    PointF pos;
    Color color;
    double lw = 0.0;
    double spatium = 0.0;
    double mag = 1.0;
    track_idx_t track = muse::nidx;
    bool visible = true;
};

struct Measure final : MeasureBase {
private:
    DECLARE_CLASSOF(ElementType::MEASURE)

public:

    ~Measure();

    inline void clear_dom_links_for_rollback() noexcept {
        segments_.clear_for_rollback();
        tuplets_.clear();
        for (MStaff &ms : mstaves_) {
            ms.clear_handles_for_rollback();
        }
        MeasureBase::clear_dom_links_for_rollback();
    }

    inline void rebind_after_restore() noexcept {
        segments_.set_owner_for_rollback(this, score());
        for (MStaff &ms : mstaves_) {
            ms.sync_score(score());
        }
    }

    void set_score_impl(Score *s);
    Measure *clone_measure(Score *, const Fraction &tick, TieMap *);

    void check_measure(staff_idx_t idx, bool use_gap_rests = true);

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);
    void change_impl(EngravingItem *o, EngravingItem *n);
    void spatium_changed_impl(double old_value, double new_value);

    bool has_voices(staff_idx_t staff_idx, Fraction stick, Fraction len, bool consider_invisible = false, bool rendered = false) const;

    inline bool has_rendered_voices(staff_idx_t staff_idx, Fraction stick, Fraction len, bool consider_invisible = false) const {
        return has_voices(staff_idx, stick, len, consider_invisible, true);
    }

    bool has_rendered_voices(staff_idx_t staff_idx) const;
    bool has_voices(staff_idx_t staff_idx) const;
    void set_has_voices(staff_idx_t staff_idx, bool v);

    using StaffLinesData = ::mu::engraving::StaffLinesData;

    const StaffLinesData *staff_lines(staff_idx_t staff_idx) const;
    double staff_lines_y(staff_idx_t staff_idx) const;
    double staff_lines_y1(staff_idx_t staff_idx) const;
    PointF staff_lines_page_pos(staff_idx_t staff_idx) const;
    Spacer *vspacer_down(staff_idx_t staff_idx) const;
    Spacer *vspacer_up(staff_idx_t staff_idx) const;
    void set_staff_visible(staff_idx_t staff_idx, bool visible);
    void set_staff_stemless(staff_idx_t staff_idx, bool stemless);
    AutoOnOff hide_staff_if_empty(staff_idx_t staff_idx) const;
    void set_hide_staff_if_empty(staff_idx_t staff_idx, AutoOnOff hide_if_empty);

    inline bool corrupted(staff_idx_t staff_idx) const { return mstaves_[staff_idx].corrupted(); }

    inline void set_corrupted(staff_idx_t staff_idx, bool val) { mstaves_[staff_idx].set_corrupted(val); }

    inline MeasureNumber *measure_number(staff_idx_t staff_idx) const { return mstaves_[staff_idx].measure_number(); }

    inline void set_measure_number(staff_idx_t staff_idx, MeasureNumber *t) { mstaves_[staff_idx].set_measure_number(t); }

    inline const loia::Vec<MStaff> &mstaves() const { return mstaves_; }

    inline DomHandleRange<Tuplet> tuplets() const noexcept { return DomHandleRange<Tuplet>(score(), tuplets_.as_span()); }

    inline const loia::Vec<TupletId> &tuplet_ids() const noexcept { return tuplets_; }

    inline loia::Vec<MStaff> &mstaves() { return mstaves_; }

    void set_mm_range_text(staff_idx_t staff_idx, MMRestRange *);
    MMRestRange *mm_range_text(staff_idx_t staff_idx) const;

    void create_staves(staff_idx_t);

    inline Fraction timesig() const { return timesig_; }

    inline void set_timesig(const Fraction &f) { timesig_ = f; }

    Fraction stretched_len(const Staff *) const;

    inline bool is_irregular() const { return timesig_ != len_; }

    inline int measure_number() const { return measure_number_; }

    inline void set_measure_number(int n) { measure_number_ = n; }

    inline int measure_number_offset() const { return measure_number_offset_; }

    inline void set_measure_number_offset(int n) { measure_number_offset_ = n; }

    inline bool exclude_from_numbering() const { return flag(ElementFlag::EXCLUDE_FROM_NUMBERING); }

    inline void set_exclude_from_numbering(bool v) { set_flag(ElementFlag::EXCLUDE_FROM_NUMBERING, v); }

    inline MeasureNumberMode measure_number_mode() const { return measure_number_mode_; }

    inline void set_measure_number_mode(MeasureNumberMode v) { measure_number_mode_ = v; }

    inline bool repeat_end() const { return flag(ElementFlag::REPEAT_END); }

    inline void set_repeat_end(bool v) { set_flag(ElementFlag::REPEAT_END, v); }

    inline bool repeat_start() const { return flag(ElementFlag::REPEAT_START); }

    inline void set_repeat_start(bool v) { set_flag(ElementFlag::REPEAT_START, v); }

    inline bool repeat_jump() const { return flag(ElementFlag::REPEAT_JUMP); }

    inline void set_repeat_jump(bool v) { set_flag(ElementFlag::REPEAT_JUMP, v); }

    inline bool has_courtesy_key_sig() const { return ldata()->has_courtesy_key_sig; }

    inline void set_has_courtesy_key_sig(bool v) const { const_cast<Measure *>(this)->mutldata()->has_courtesy_key_sig = v; }

    inline bool has_courtesy_time_sig() const { return ldata()->has_courtesy_time_sig; }

    inline void set_has_courtesy_time_sig(bool v) const { const_cast<Measure *>(this)->mutldata()->has_courtesy_time_sig = v; }

    inline bool has_courtesy_clef() const { return ldata()->has_courtesy_clef; }

    inline void set_has_courtesy_clef(bool v) const { const_cast<Measure *>(this)->mutldata()->has_courtesy_clef = v; }

    inline bool end_of_measure_change() const { return flag(ElementFlag::END_OF_MEASURE_CHANGE); }

    inline void set_end_of_measure_change(bool val) const { set_flag(ElementFlag::END_OF_MEASURE_CHANGE, val); }

    inline Segment *first() const { return segments_.first(); }

    inline Segment *first(SegmentType t) const { return segments_.first(t); }

    inline Segment *first_enabled() const { return segments_.first(ElementFlag::ENABLED); }

    inline Segment *first_active() const { return segments_.first_active(); }

    inline Segment *last() const { return segments_.last(); }

    inline Segment *last(SegmentType t) const { return segments_.last(t); }

    inline Segment *last_enabled() const { return segments_.last(ElementFlag::ENABLED); }

    Segment *rendered_first() const;
    Segment *rendered_last() const;
    Segment *rendered_first_enabled() const;
    Segment *rendered_last_enabled() const;
    Segment *rendered_first(SegmentType type) const;
    Segment *rendered_last(SegmentType type) const;
    Segment *find_rendered_segment_r(SegmentType type, const Fraction &rtick) const;
    Segment *find_rendered_first_r(SegmentType type, const Fraction &rtick) const;
    Segment *find_rendered_segment(SegmentType type, const Fraction &tick) const;
    Segment *get_rendered_segment_r(SegmentType type, const Fraction &rtick);
    void add_output_segment(Segment *segment);
    void rebuild_rendered_segments();
    void reconcile_output_segments();
    bool owns_output_segment(const Segment *segment) const;

    inline SegmentList &segments() { return segments_; }

    inline const SegmentList &segments() const { return segments_; }

    double user_stretch() const;

    inline void set_user_stretch(double v) { user_stretch_ = v; }

    void compute_ticks();

    void compute_rendered_ticks();

    Fraction anacrusis_offset() const;
    Fraction max_ticks() const;

    bool show_measure_number() const;
    bool show_measure_number_in_auto_mode() const;
    bool show_measure_number_on_staff(staff_idx_t staff_idx) const;

    Chord *find_chord(Fraction tick, track_idx_t track) const;
    ChordRest *find_chord_rest(Fraction tick, track_idx_t track) const;
    Fraction snap(const Fraction &tick, const PointF p) const;
    Fraction snap_note(const Fraction &tick, const PointF p, int staff) const;

    Segment *search_segment(double x, SegmentType st, track_idx_t strack, track_idx_t etrack, const Segment *preferred_segment = nullptr,
                            double spacing_factor = 0.5) const;

    void insert_staff(Staff *, staff_idx_t staff);
    void insert_m_staff(MStaff &&staff, staff_idx_t idx);
    MStaff remove_m_staff(staff_idx_t idx);

    void move_ticks_impl(const Fraction &diff);

    void cmd_remove_staves(staff_idx_t s, staff_idx_t e);
    void cmd_add_staves(staff_idx_t s, staff_idx_t e, bool create_rest);
    void remove_staves(staff_idx_t s, staff_idx_t e);
    void insert_staves(staff_idx_t s, staff_idx_t e);

    double tick2pos(Fraction) const;
    Segment *tick2segment(const Fraction &tick, SegmentType st = SegmentType::CHORD_REST);

    void sort_staves(loia::Vec<staff_idx_t> &dst);

    inline int repeat_count() const { return repeat_count_; }

    inline void set_repeat_count(int val) { repeat_count_ = val; }

    Segment *find_segment_r(SegmentType st, const Fraction &) const;
    Segment *ensure_segment_r(SegmentType st, const Fraction &f);
    Segment *get_segment_r(SegmentType st, const Fraction &f);
    Segment *find_first_r(SegmentType st, const Fraction &rtick) const;

    // segment routines with absolute tick values
    inline Segment *find_segment(SegmentType st, const Fraction &f) const { return find_segment_r(st, f - tick()); }

    inline Segment *ensure_segment(SegmentType st, const Fraction &f) { return ensure_segment_r(st, f - tick()); }

    inline Segment *get_segment(SegmentType st, const Fraction &f) { return get_segment_r(st, f - tick()); }

    Segment *get_chord_rest_or_time_tick_segment(const Fraction &f);

    void connect_tremolo();

    void set_end_bar_line_type(BarLineType val, track_idx_t track, bool visible = true, Color color = Color());

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void create_voice(int track);

    AccidentalVal find_accidental(const Note *) const;
    AccidentalVal find_accidental(const Segment *s, staff_idx_t staff_idx, int line, bool &error) const;
    void check_multi_voices(staff_idx_t staff_idx);
    bool has_voice(track_idx_t track) const;
    bool is_empty(staff_idx_t staff_idx, bool rendered = false) const;

    inline bool is_rendered_empty(staff_idx_t staff_idx) const { return is_empty(staff_idx, true); }

    bool is_cutaway_clef(staff_idx_t staff_idx) const;
    bool is_full_measure_rest() const;
    bool visible(staff_idx_t staff_idx) const;
    bool stemless(staff_idx_t staff_idx) const;
    bool is_final_measure_of_section() const;
    LayoutBreak *section_break_element(bool include_next_frames = true) const;
    bool is_anacrusis() const;
    bool is_first_in_system() const;
    bool is_last_in_system() const;
    bool is_first_in_section() const;

    inline bool break_multi_measure_rest() const { return break_multi_measure_rest_; }

    inline void set_break_multi_measure_rest(bool val) { break_multi_measure_rest_ = val; }

    bool empty() const;
    bool is_only_rests(track_idx_t track) const;
    bool is_only_gap_rests(track_idx_t track) const;

    inline int playback_count() const { return playback_count_; }

    inline void set_playback_count(int val) { playback_count_ = val; }

    RectF staff_page_bounding_rect(staff_idx_t staff_idx) const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps);

    inline bool has_mm_rest() const { return mm_rest() != nullptr; }

    inline bool is_mm_rest() const { return mm_rest_count_ > 0; }

    inline Measure *mm_rest() const { return ldata()->mm_rest; }

    Measure *covering_mm_rest_or_this();
    const Measure *covering_mm_rest_or_this() const;

    void set_mm_rest(Measure *m);

    inline int mm_rest_count() const { return mm_rest_count_; } // number of measures mmRest_ spans

    inline void set_mm_rest_count(int n) { mm_rest_count_ = n; }

    Measure *mm_rest_first() const;
    Measure *mm_rest_last() const;

    int measure_repeat_count(staff_idx_t staff_idx) const;
    bool contains_measure_repeat(const staff_idx_t staff_idx_from, const staff_idx_t staff_idx_to) const;
    void set_measure_repeat_count(int n, staff_idx_t staff_idx);
    bool is_measure_repeat_group(staff_idx_t staff_idx) const;
    bool is_measure_repeat_group_with_next_m(staff_idx_t staff_idx) const;
    bool is_measure_repeat_group_with_prev_m(staff_idx_t staff_idx) const;
    Measure *first_of_measure_repeat_group(staff_idx_t staff_idx) const; // used to find beginning of group
    MeasureRepeat *measure_repeat_element(staff_idx_t staff_idx) const;  // get measure repeat element from anywhere within group
    int measure_repeat_num_measures(staff_idx_t staff_idx) const;
    bool is_one_measure_repeat(staff_idx_t staff_idx) const;
    bool next_is_one_measure_repeat(staff_idx_t staffidx) const;
    bool prev_is_one_measure_repeat(staff_idx_t staff_idx) const;

    ChordRest *last_chord_rest(track_idx_t track) const;
    ChordRest *first_chord_rest(track_idx_t track) const;

    double first_note_rest_segment_x(bool leading = false) const;
    double ending_x_for_open_ended_lines() const;

    void style_changed_impl();

    BarLineType rendered_end_bar_line_type() const;

    bool rendered_end_bar_line_visible() const;

    const BarLine *rendered_end_bar_line() const;

    const BarLine *rendered_end_bar_line(staff_idx_t staff, bool first = false) const;

    const BarLine *rendered_start_bar_line() const;

    const BarLine *rendered_start_bar_line(staff_idx_t staff, bool first = false) const;

    const BarLine *end_bar_line() const;
    const BarLine *end_bar_line(staff_idx_t staff_idx, bool first = false) const;
    BarLineType end_bar_line_type() const;
    bool end_bar_line_visible() const;
    const BarLine *start_bar_line() const;
    const BarLine *start_bar_line(staff_idx_t staff_idx, bool first = false) const;
    using EngravingItem::trigger_layout;
    void trigger_layout_impl() const;
    void trigger_layout(staff_idx_t staff_idx) const;

    void check_header();
    void check_trailer();
    void check_end_of_measure_change();

    void respace_segments();

    bool can_add_string_tunings(staff_idx_t staff_idx) const;
    bool can_add_staff_type_change(staff_idx_t staff_idx) const;

    struct LayoutData : public MeasureBase::LayoutData {
        ~LayoutData();
        Measure *mm_rest = nullptr;
        Measure *mm_rest_first = nullptr;
        Measure *mm_rest_last = nullptr;
        loia::Vec<Segment *> segments;
        loia::Vec<Segment *> rendered;
        loia::Vec<StaffLinesData> staff_lines;
        Fraction output_ticks = Fraction(-1, 1);
        bool segment_output_invalid = false;
        bool has_courtesy_key_sig = false;
        bool has_courtesy_time_sig = false;
        bool has_courtesy_clef = false;
    private:
        bool need_layout_ = true;
    public:
        inline bool need_layout() const { return need_layout_; }

        inline void set_need_layout(bool v) { need_layout_ = v; }
    };
    DECLARE_LAYOUTDATA_METHODS(Measure)

private:

    friend struct CheckpointAccess;
    friend struct EngravingObject;
    friend struct Factory;
    friend struct CloneDispatch;

    void add_owned_tuplet(Tuplet *t);
    void remove_owned_tuplet(TupletId id);

    Measure(Score *parent);
    Measure(const Measure &);

    void push_back(Segment *e);
    void push_front(Segment *e);

    void fill_gap(const Fraction &pos, const Fraction &len, track_idx_t track, const Fraction &stretch, bool use_gap_rests = true);

    MStaff *mstaff(staff_idx_t staff_index);
    const MStaff *mstaff(staff_idx_t staff_index) const;

    loia::Vec<MStaff> mstaves_;
    loia::Vec<TupletId> tuplets_;
    SegmentList segments_{this};

    double user_stretch_ = 0.0;

    Fraction timesig_;

    int mm_rest_count_ = 0; // number of measures an mmrest spans

    int playback_count_ = 0; // temp. value used in RepeatList
                             // counts how many times this measure was already played

    int repeat_count_ = 0; // end repeat marker and repeat count

    int measure_number_ = 0; // counting from zero
    int measure_number_offset_ = 0;
    MeasureNumberMode measure_number_mode_ = MeasureNumberMode::AUTO;
    bool break_multi_measure_rest_ = false;
};

inline Measure *to_measure(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure());
    return static_cast<Measure *>(e);
}

inline const Measure *to_measure(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_measure());
    return static_cast<const Measure *>(e);
}
} // namespace mu::engraving
