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
#include <loia/new.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../infrastructure/dompoolstore.h"
#include "../infrastructure/eid.h"
#include "../infrastructure/rtti.h" // IWYU pragma: export
#include "../infrastructure/sourcehandle.h"
#include "../style/sid.h"
#include "../style/styletypes.h"
#include "../types/propertyvalue.h"
#include "../types/types.h"
#include "domid.h"
#include "elementtypetraits.h"
#include "smalllinklist.h"

namespace mu::engraving {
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

enum class Pid : short;
enum class PropertyFlags : char;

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
