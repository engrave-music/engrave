module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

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

namespace engrave::score {
static_assert(!__is_polymorphic(EngravingObject));
static_assert(sizeof(EngravingObject) == 48, "EngravingObject size must not grow");

loia::u64 PropertyFlagsStorage::copy_heap(const loia::u64 *src) {
    const loia::usize count = static_cast<loia::usize>(src[0]);
    const loia::usize words = word_count_for(count);
    loia::u64 *dst = alloc_heap(count);
    for (loia::usize w = 0; w < words; ++w) {
        dst[1u + w] = src[1u + w];
    }
    return static_cast<loia::u64>(reinterpret_cast<loia::uptr>(dst));
}

void PropertyFlagsStorage::assign_from_heap(const PropertyFlagsStorage &other) {
    if (other.is_heap()) {
        const loia::u64 *src = other.heap_ptr();
        const loia::usize count = static_cast<loia::usize>(src[0]);
        const loia::usize words = word_count_for(count);
        loia::u64 *dst = nullptr;
        if (is_heap() && word_count_for(static_cast<loia::usize>(heap_ptr()[0])) == words) {
            dst = heap_ptr();
            dst[0] = static_cast<loia::u64>(count);
        } else {
            dst = alloc_heap(count);
            if (is_heap()) {
                free_heap(heap_ptr());
            }
        }
        for (loia::usize w = 0; w < words; ++w) {
            dst[1u + w] = src[1u + w];
        }
        raw_ = static_cast<loia::u64>(reinterpret_cast<loia::uptr>(dst));
    } else {
        if (is_heap()) {
            free_heap(heap_ptr());
        }
        raw_ = other.raw_;
    }
}

void PropertyFlagsStorage::reset_slow(loia::usize count, PropertyFlags fill) {
    const loia::u64 fill_bits = static_cast<loia::u64>(static_cast<loia::u8>(fill)) & loia::u64{3};
    const loia::u64 word_pattern = loia::u64{0x5555555555555555ULL} * fill_bits;
    if (count == 0) {
        if (is_heap()) {
            free_heap(heap_ptr());
        }
        raw_ = 0;
        return;
    }
    if (count <= inline_capacity) {
        if (is_heap()) {
            free_heap(heap_ptr());
        }
        const loia::u64 mask = (loia::u64{1} << (2u * count)) - loia::u64{1};
        raw_ = ((word_pattern & mask) << 1u) | loia::u64{1};
        return;
    }
    const loia::usize words = word_count_for(count);
    loia::u64 *data = nullptr;
    if (is_heap() && word_count_for(static_cast<loia::usize>(heap_ptr()[0])) == words) {
        data = heap_ptr();
        data[0] = static_cast<loia::u64>(count);
    } else {
        data = alloc_heap(count);
        if (is_heap()) {
            free_heap(heap_ptr());
        }
        raw_ = static_cast<loia::u64>(reinterpret_cast<loia::uptr>(data));
    }
    for (loia::usize w = 0; w < words; ++w) {
        data[1u + w] = word_pattern;
    }
    const loia::usize tail = count % flags_per_word;
    if (tail != 0) {
        data[words] &= (loia::u64{1} << (2u * tail)) - loia::u64{1};
    }
}

loia::u64 *PropertyFlagsStorage::alloc_heap(loia::usize count) {
    const loia::usize total_words = 1u + word_count_for(count);
    auto *data = static_cast<loia::u64 *>(loia::alloc_bytes(total_words * sizeof(loia::u64), alignof(loia::u64)));
    if (!data) {
        loia::oom_abort();
    }
    data[0] = static_cast<loia::u64>(count);
    return data;
}

void PropertyFlagsStorage::free_heap(loia::u64 *data) noexcept {
    const loia::usize total_words = 1u + word_count_for(static_cast<loia::usize>(data[0]));
    loia::free_bytes(data, total_words * sizeof(loia::u64), alignof(loia::u64));
}

MasterScore *EngravingObject::master_score() { return score_->master_score(); }

const MasterScore *EngravingObject::master_score() const { return score_->master_score(); }

const MStyle &EngravingObject::style() const { return score_->style(); }

bool EngravingObject::is_inherently_layout_owned(ElementType type, const EngravingObject *parent) noexcept {
    switch (type) {
        case ElementType::PAGE:
        case ElementType::SYSTEM:
        case ElementType::TAPPING_TEXT: return true;
        case ElementType::TEXT: return parent && (parent->is_system() || parent->is_page() || parent->is_articulation_family());
        case ElementType::INSTRUMENT_NAME: return parent && parent->is_system();
        default: return false;
    }
}

bool EngravingObject::is_layout_owned_at_birth(ElementType type, const EngravingObject *parent, const Score *sc) noexcept {
    if (is_inherently_layout_owned(type, parent)) {
        return true;
    }
    if (parent) {
        if (parent->is_layout_owned()) {
            return true;
        }
        if (!sc) {
            sc = parent->score();
        }
    }
    return sc && sc->is_layout_allocation_active();
}

const ElementStyle &EngravingObject::empty_style() {
    static const ElementStyle style;
    return style;
}

namespace {
struct PendingPoolSlot {
    const void *storage = nullptr;
    DomId id{};
    EngravingObject::PoolKind kind = EngravingObject::PoolKind::Heap;
};

thread_local PendingPoolSlot tls_pending_pool_identity{};
thread_local bool tls_tx_snapshot_active = false;
} // namespace

ScopedTxSnapshot::ScopedTxSnapshot() noexcept : previous_(tls_tx_snapshot_active) { tls_tx_snapshot_active = true; }

ScopedTxSnapshot::~ScopedTxSnapshot() noexcept { tls_tx_snapshot_active = previous_; }

bool EngravingObject::is_tx_snapshot_active() noexcept { return tls_tx_snapshot_active; }

#ifndef NDEBUG
void EngravingObject::debug_assert_writable_during_layout() const noexcept {
    LOIA_DEBUG_ASSERT(!score_ || !Score::is_alive(score_) || !score_->is_layout_locked() || is_layout_owned());
}
#endif

void EngravingObject::before_write_slow() noexcept {
    if (pool_kind_ != PoolKind::AuthoredPool || !score_) {
        // The Score base destructor also detaches after its owned store has died.
        if (score_ && is_score() && Score::is_alive(score_)) score_->capture_header();
        return;
    }
    auto *store = score_->dom_pool();
    if (!store || !store->recorder || store->get_object(dom_id_) != this) return;
    store->before_write(dom_id_);
}

void EngravingObject::clear_dom_links_for_tx() noexcept {
    score_ = nullptr;
    parent_ = {};
    link_group_id_ = 0;
    parent_list_kind_ = ParentListKind::NONE;
}

EngravingObject::ScopedPendingPoolIdentity::ScopedPendingPoolIdentity(const void *storage, DomId id, PoolKind kind) noexcept
    : previous_{tls_pending_pool_identity.storage, tls_pending_pool_identity.id, tls_pending_pool_identity.kind} {
    tls_pending_pool_identity = PendingPoolSlot{storage, id, kind};
}

EngravingObject::ScopedPendingPoolIdentity::~ScopedPendingPoolIdentity() noexcept {
    tls_pending_pool_identity = PendingPoolSlot{previous_.storage, previous_.id, previous_.kind};
}

EngravingObject::PendingPoolIdentity EngravingObject::consume_pending_pool_identity(const void *self) noexcept {
    if (tls_pending_pool_identity.storage == self) {
        const PendingPoolIdentity matched{tls_pending_pool_identity.storage, tls_pending_pool_identity.id, tls_pending_pool_identity.kind};
        tls_pending_pool_identity = {};
        return matched;
    }
    return {};
}

void EngravingObject::adopt_pending_pool_identity() noexcept {
    const PendingPoolIdentity identity = consume_pending_pool_identity(this);
    dom_id_ = identity.id;
    pool_kind_ = identity.kind;
}

EngravingObject::EngravingObject(const ElementType &type, EngravingObject *parent)
    : type_(type), layout_owned_(is_layout_owned_at_birth(type, parent)) {
    adopt_pending_pool_identity();
    IF_ASSERT_FAILED(this != parent) { return; }

    if (type != ElementType::SCORE) {
        LOIA_DEBUG_ASSERT(parent);
    }

    if (parent) {
        do_set_score(parent->score());
    }

    // The parent an object is constructed with is its parent: it is attached to it
    // right away. Passing the dummy means it is not attached to anything yet.
    init_parent(parent);
}

EngravingObject::EngravingObject(const EngravingObject &se) : EngravingObject(se.type_, se) {}

EngravingObject::EngravingObject(ElementType type, const EngravingObject &se)
    : element_style_(is_tx_snapshot_active() ? se.element_style_ : se.styled_properties()), property_flags_(se.property_flags_),
      score_(se.score_), type_(type),
      layout_owned_(is_tx_snapshot_active() ? se.layout_owned_ :
                                              (se.layout_owned_ || is_layout_owned_at_birth(type, se.parent(), se.score_))) {
    if (is_tx_snapshot_active()) {
        parent_ = se.parent_;
        dom_id_ = se.dom_id_;
        link_group_id_ = se.link_group_id_;
        parent_list_kind_ = se.parent_list_kind_;
        pool_kind_ = se.pool_kind_;
        return;
    }
    adopt_pending_pool_identity();
    init_parent(se.parent());
}

EngravingObject::~EngravingObject() {
    if (is_tx_snapshot_active()) {
        return;
    }
    if (score_ && Score::is_alive(score_)) {
        MasterScore *master = score_->master_score();
        if (master && Score::is_alive(master)) master->eid_register()->on_item_destroyed(this);
    }
    detach_from_parent_list();
    parent_ = {};

    if (link_group_id_ != 0) {
        const loia::u32 gid = link_group_id_;
        link_group_id_ = 0;
        if (LinkGroupPool *pool = score_ ? score_->link_pool() : nullptr) {
            pool->remove_member(gid, dom_id_);
        }
    }
}

void EngravingObject::operator delete(EngravingObject *ptr, loia::DestroyingDeleteT) noexcept { DestroyDispatch::destroy(ptr); }

void EngravingObject::attach_to_parent_list(EngravingObject *p, bool allow_measure_tuplet) {
    // Unpooled (stack/placement-new test) objects manage their own lifetime and have no DomId for pool-backed lists.
    if (!p || layout_owned_ || dom_id_.is_null()) {
        return;
    }
    before_write();
    if (p->is_type(ElementType::DUMMY)) {
        static_cast<DummyParent *>(p)->add_owned(this);
        parent_list_kind_ = ParentListKind::DUMMY;
    } else if (p->is_type(ElementType::SCORE)) {
        static_cast<Score *>(p)->add_owned_child(this);
        parent_list_kind_ = ParentListKind::SCORE;
    } else if (allow_measure_tuplet && type_ == ElementType::TUPLET && p->is_type(ElementType::MEASURE)) {
        to_measure(p)->add_owned_tuplet(to_tuplet(this));
        parent_list_kind_ = ParentListKind::MEASURE_TUPLET;
    }
}

void EngravingObject::attach_tuplet_to_measure() {
    before_write();
    if (parent_list_kind_ == ParentListKind::NONE && !parent_.is_null() && !layout_owned_ && type_ == ElementType::TUPLET &&
        parent_.type() == ElementType::MEASURE) {
        if (EngravingObject *p = resolve(parent_)) {
            to_measure(p)->add_owned_tuplet(to_tuplet(this));
            parent_list_kind_ = ParentListKind::MEASURE_TUPLET;
        }
    }
}

void EngravingObject::detach_from_parent_list() {
    before_write();
    switch (parent_list_kind_) {
        case ParentListKind::NONE: return;
        case ParentListKind::DUMMY:
            if (EngravingObject *p = resolve(parent_)) static_cast<DummyParent *>(p)->remove_owned(dom_handle());
            break;
        case ParentListKind::SCORE:
            if (EngravingObject *p = resolve(parent_)) static_cast<Score *>(p)->remove_owned_child(dom_handle());
            break;
        case ParentListKind::MEASURE_TUPLET:
            if (EngravingObject *p = resolve(parent_)) to_measure(p)->remove_owned_tuplet(dom_handle<Tuplet>());
            break;
    }
    parent_list_kind_ = ParentListKind::NONE;
}

void EngravingObject::init_parent(EngravingObject *p) {
    IF_ASSERT_FAILED(p != this) { return; }
    LOIA_DEBUG_ASSERT(!p || !p->dom_id().is_null());
    parent_ = dom_handle(p);
    LOIA_DEBUG_ASSERT(layout_owned_ || !is_inherently_layout_owned(type_, p));
    LOIA_DEBUG_ASSERT(layout_owned_ || !(p && p->is_layout_owned()));
    attach_to_parent_list(p, /*allow_measure_tuplet=*/false);
}

void EngravingObject::do_set_parent(EngravingObject *p) {
    const ObjectId next_parent = dom_handle(p);
    if (parent_ == next_parent) {
        return;
    }

    IF_ASSERT_FAILED(p != this) { return; }
    LOIA_DEBUG_ASSERT(!p || !p->dom_id().is_null());

    const bool rhythm = is_duration_element() || is_segment();
    if (rhythm) record_rhythm_write(*this);
    detach_from_parent_list();
    parent_ = next_parent;
    if (rhythm) record_rhythm_write(*this);
    LOIA_DEBUG_ASSERT(layout_owned_ || !is_inherently_layout_owned(type_, p));
    LOIA_DEBUG_ASSERT(layout_owned_ || !(p && p->is_layout_owned()));

    // Layout-owned children borrow parent context without entering root/orphan ownership lists.
    attach_to_parent_list(p, /*allow_measure_tuplet=*/true);
}

void EngravingObject::do_set_score(Score *sc, bool unpublished_clone) {
    if (score_ == sc) {
        return;
    }

    // Pool-owned objects cannot migrate across Score (LayoutPool) or MasterScore (AuthoredPool) boundaries.
    LOIA_DEBUG_ASSERT(!(pool_kind_ == PoolKind::LayoutPool && score_ != nullptr));
    LOIA_DEBUG_ASSERT(!(pool_kind_ == PoolKind::AuthoredPool && score_ != nullptr && (!sc || sc->dom_pool() != score_->dom_pool())));

    // Initial parent/score binding also runs in this base constructor, before
    // derived fields exist. Only a subsequent score change can transfer or recurse.
    const bool post_ctor_transfer = (score_ != nullptr);
    if (post_ctor_transfer && is_engraving_item() && !unpublished_clone) to_engraving_item(this)->transfer_layout_data(sc);

    if (score_ && Score::is_alive(score_)) {
        MasterScore *old_master = score_->master_score();
        MasterScore *new_master = sc ? sc->master_score() : nullptr;
        if (old_master && old_master != new_master && Score::is_alive(old_master)) old_master->eid_register()->on_item_destroyed(this);
    }
    score_ = sc;

    if (!post_ctor_transfer) {
        return;
    }

    if (is_engraving_item()) {
        for_each_owned_item_child(*to_engraving_item(this), [&](EngravingItem *ch) {
            if (ch) ch->do_set_score(sc);
        });
        if (type_ == ElementType::MEASURE) {
            Measure *m = to_measure(this);
            for (MStaff &ms : m->mstaves()) ms.sync_score(sc);
            m->segments_.set_score(sc);
        } else if (type_ == ElementType::CHORD) {
            to_chord(this)->sync_note_parentheses_score(sc);
        }
    } else if (is_part() || is_shared_part()) {
        Part *part = is_shared_part() ? static_cast<Part *>(to_shared_part(this)) : to_part(this);
        const ObjectId self_id = dom_handle();
        for (Staff *st : part->staves()) {
            if (st && st->parent_id() == self_id) st->do_set_score(sc);
        }
    } else if (is_type(ElementType::DUMMY)) {
        for (EngravingObject *ch : static_cast<DummyParent *>(this)->owned()) {
            if (ch) ch->do_set_score(sc);
        }
    }
}

void EngravingObject::move_to_dummy() {
    before_write();
    Score *sc = score();
    if (sc) {
        if (sc->dummy() && sc->dummy() != this) {
            set_ownership_parent(sc->dummy());
        }
    }
}

void EngravingObject::scan_elements(loia::FnRef<void(const EngravingItem *)> func) const { TreeDispatch::scan_elements(*this, func); }

void EngravingObject::set_score(Score *s) { TreeDispatch::set_score(*this, s); }

void EngravingObject::set_score_impl(Score *s) { rebind_score(s, false); }

void EngravingObject::rebind_score(Score *s, bool unpublished_clone) {
    before_write();
    EngravingObject *p = parent();
    if (p && p->score() != s && (p->is_type(ElementType::DUMMY) || p->is_type(ElementType::SCORE))) {
        detach_from_parent_list();
        parent_ = {};
    }
    do_set_score(s, unpublished_clone);

    if (!p || p->score() == s) {
        return;
    }

    if (p->is_type(ElementType::DUMMY)) {
        if (layout_owned_) {
            do_set_parent(s ? s->dummy() : nullptr);
        } else if (s) {
            move_to_dummy();
        }
    } else if (p->is_type(ElementType::SCORE)) {
        if (s) {
            set_ownership_parent(s);
        }
    }
}

void EngravingObject::set_layout_owner(const EngravingObject &owner) {
    before_write();
    LOIA_DEBUG_ASSERT(is_layout_owned() && on_same_score(&owner) && parent_list_kind_ == ParentListKind::NONE);
    parent_ = owner.dom_handle();
}

void EngravingObject::set_ownership_parent(EngravingObject *p) {
    before_write();
    IF_ASSERT_FAILED(this != p) { return; }

    if (!p) {
        move_to_dummy();
        return;
    }

    do_set_parent(p);
    do_set_score(p->score());
}

EngravingObject *EngravingObject::property_delegate(Pid id) const { return PropertyDispatch::property_delegate(*this, id); }

PropertyValue EngravingObject::get_property(Pid id) const { return PropertyDispatch::get_property(*this, id); }

bool EngravingObject::set_property(Pid id, const PropertyValue &v) {
    before_write();
    return PropertyDispatch::set_property(*this, id, v);
}

PropertyValue EngravingObject::property_default(Pid id) const { return PropertyDispatch::property_default(*this, id); }

Sid EngravingObject::get_property_style(Pid id) const { return PropertyDispatch::get_property_style(*this, id); }

PropertyValue EngravingObject::property_default_from_style(Pid pid, Sid sid) const {
    if (sid != Sid::NOSTYLE) {
        return style_value(pid, sid);
    }
    return PropertyValue();
}

PropertyValue EngravingObject::property_default_impl(Pid pid) const { return property_default_from_style(pid, get_property_style(pid)); }

bool EngravingObject::size_is_spatium_dependent() const {
    if (is_dynamic()) {
        return static_cast<const Dynamic *>(this)->size_is_spatium_dependent_impl();
    }
    if (is_engraving_item()) {
        return static_cast<const EngravingItem *>(this)->size_is_spatium_dependent_impl();
    }
    return true;
}

bool EngravingObject::offset_is_spatium_dependent() const {
    if (is_engraving_item()) {
        return static_cast<const EngravingItem *>(this)->offset_is_spatium_dependent_impl();
    }
    return true;
}

void EngravingObject::init_element_style(const ElementStyle *ss) {
    if (element_type_traits(type()).is_text_base) {
        static_cast<TextBase *>(this)->init_element_style_impl(ss);
        return;
    }
    if (is_time_sig()) {
        to_time_sig(this)->init_element_style_impl(ss);
        return;
    }
    init_element_style_impl(ss);
}

void EngravingObject::init_element_style_impl(const ElementStyle *ss) {
    reset_property_flags_storage(ss, ss ? ss->size() : 0, PropertyFlags::STYLED);
    for (const StyledProperty &spp : *styled_properties()) {
        set_property(spp.pid, style_value(spp.pid, get_property_style(spp.pid)));
    }
}

//---------------------------------------------------------
//   resetProperty
//---------------------------------------------------------

void EngravingObject::reset_property(Pid pid) {
    before_write();
    MutationDispatch::reset_property(*this, pid);
}

void EngravingObject::reset_property_impl(Pid pid) {
    before_write();
    PropertyValue v = property_default(pid);
    if (v.is_valid()) {
        set_property(pid, v);
        PropertyFlags p = property_flags(pid);
        if (p == PropertyFlags::UNSTYLED) {
            set_property_flags(pid, PropertyFlags::STYLED);
        }
    }
}

//---------------------------------------------------------
//   undoResetProperty
//---------------------------------------------------------

static void change_properties(EngravingObject *, Pid, const PropertyValue &, PropertyFlags, bool reset_path = false);

void EngravingObject::reset_property_linked(Pid id) {
    before_write();
    PropertyFlags f = property_flags(id);
    if (f == PropertyFlags::UNSTYLED) {
        f = PropertyFlags::STYLED;
    }
    if (id == Pid::PLACEMENT && is_engraving_item() && to_engraving_item(this)->has_voice_assignment_properties()) {
        // An edit of their placement sets DIRECTION (EngravingItem::change_property_impl),
        // so resetting it must return DIRECTION to automatic placement.
        reset_property_linked(Pid::DIRECTION);
        EngravingObject::change_property_impl(id, property_default(id), f);
        return;
    }
    if (id == Pid::BEAM_POS && (is_beam() || type() == ElementType::TREMOLO_TWOCHORD)) {
        // Erase the authored entry through the same propagation policy as an edit.
        change_properties(this, id, property_default(id), f, true);
        change_properties(this, Pid::GENERATED, false, PropertyFlags::NOSTYLE);
        return;
    }
    if (is_chord_line() && id == Pid::PATH) {
        if (to_chord_line(this)->has_default_path() && property_flags(id) == f) {
            return;
        }
        // A reset must run even when the layout cache is already empty.
        change_properties(this, id, property_default(id), f, true);
        change_properties(this, Pid::GENERATED, false, PropertyFlags::NOSTYLE);
        return;
    }
    if (is_note() && id == Pid::HEAD_GROUP) {
        change_properties(this, id, NoteHeadGroup::HEAD_INVALID, f, true);
        return;
    }
    change_property(id, property_default(id), f);
}

//---------------------------------------------------------
//   isStyled
//---------------------------------------------------------

bool EngravingObject::is_styled(Pid pid) const {
    PropertyFlags f = property_flags(pid);
    return f == PropertyFlags::STYLED;
}

//---------------------------------------------------------
//   changeProperty
//---------------------------------------------------------

static bool missing_beam_position_override(const EngravingObject &object, Pid pid) {
    if (pid != Pid::BEAM_POS || (!object.is_beam() && object.type() != ElementType::TREMOLO_TWOCHORD)) return false;
    const auto &item = static_cast<const EngravingItem &>(object);
    const auto direction =
        object.is_beam() ? static_cast<const Beam &>(item).direction_idx() : static_cast<const TremoloTwoChord &>(item).direction_idx();
    const auto &entries = authored_override_table(&item)->entries();
    return loia::none_of(entries.begin(), entries.end(), [direction](const auto &entry) noexcept {
        return entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == direction && entry.pid == Pid::BEAM_POS;
    });
}

static bool requests_spanner_relink(const EngravingObject &object, Pid id, const PropertyValue &value) {
    return object.is_spanner() && !object.score()->is_master() &&
           (id == Pid::POSITION_LINKED_TO_MASTER || id == Pid::APPEARANCE_LINKED_TO_MASTER) && value.to_bool();
}

static PropertyValue stored_property(const EngravingObject &object, Pid id) {
    if (id == Pid::PLACEMENT && object.is_engraving_item()) {
        const EngravingItem &item = *to_engraving_item(&object);
        if (item.has_voice_assignment_properties()) return item.EngravingItem::placement_impl();
    }
    return object.get_property(id);
}

static void change_property(EngravingObject *e, Pid t, const PropertyValue &st, PropertyFlags ps, bool reset_path = false) {
    const bool new_authored_entry = missing_beam_position_override(*e, t);
    if (reset_path || new_authored_entry || requests_spanner_relink(*e, t, st) ||
        (e->is_chord_line() && t == Pid::PATH && to_chord_line(e)->has_source_offsets()) || stored_property(*e, t) != st ||
        e->property_flags(t) != ps) {
        if (e->is_bracket_item()) {
            BracketItem *bi = to_bracket_item(e);
            mutate_bracket_property(*bi, t, st, ps);
        } else {
            mutate_property(e, t, st, ps, reset_path);
        }
    }
}

//---------------------------------------------------------
//   changeProperties
//---------------------------------------------------------

static void change_properties(EngravingObject *object, Pid property_id, const PropertyValue &property_value, PropertyFlags property_flag,
                              bool reset_path) {
    object->for_each_property_target(
        property_id, [&](EngravingObject *target) { change_property(target, property_id, property_value, property_flag, reset_path); });
}

void EngravingObject::for_each_property_target(Pid property_id, loia::FnRef<void(EngravingObject *)> apply) {
    const auto link_list = link_list_for_property_propagation();
    for (EngravingObject *linked_object : link_list) {
        if (linked_object == this) {
            apply(this);
            continue;
        }

        if (!is_engraving_item() || !linked_object->is_engraving_item()) {
            continue;
        }

        EngravingItem *item = to_engraving_item(this);
        EngravingItem *linked_item = to_engraving_item(linked_object);
        PropertyPropagation property_propagate = item->property_propagation(linked_item, property_id);
        switch (property_propagate) {
            case PropertyPropagation::NONE: break;
            case PropertyPropagation::PROPAGATE: apply(linked_object); break;
            case PropertyPropagation::UNLINK: item->unlink_property_from_master(property_id); break;
            default: break;
        }
    }

    if (!is_engraving_item() || property_group(property_id) == PropertyGroup::POSITION) {
        return;
    }

    EngravingItem *item = to_engraving_item(this);
    if (!item->is_layout_owned()) return;
    for (const EngravingItem *origin_item : item->origin_items()) {
        // This is a shared item: propagate to all origin items
        if (EngravingItem *mut = score_->resolve(ItemId{origin_item->dom_id()})) apply(mut);
    }
    if (EngravingItem *shared_item = item->shared_item(); shared_item && shared_item->origin_items().front() == item) {
        // This is the first origin item of the shared item: propagate to shared item
        apply(shared_item);
    }
}

//---------------------------------------------------------
//   undoChangeProperty
//---------------------------------------------------------

void EngravingObject::change_property(Pid id, const PropertyValue &v) {
    before_write();
    change_property(id, v, property_flags(id));
}

void EngravingObject::change_property(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    MutationDispatch::change_property(*this, id, v, ps);
}

void EngravingObject::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    const bool changes_chord_line_path_source = is_chord_line() && id == Pid::PATH && to_chord_line(this)->has_source_offsets();
    const bool new_authored_entry = missing_beam_position_override(*this, id);
    if ((stored_property(*this, id) == v) && (property_flags(id) == ps) && !changes_chord_line_path_source && !new_authored_entry &&
        !requests_spanner_relink(*this, id, v)) {
        return;
    }
    if (is_bracket_item()) {
        auto &item = *to_bracket_item(this);
        if (id != Pid::GENERATED && item.generated()) mutate_bracket_property(item, Pid::GENERATED, false, PropertyFlags::NOSTYLE);
        mutate_bracket_property(item, id, v, ps);
        // SYSTEM_BRACKET can delete this display item. Its source owner/slot
        // addresses the inverse; no propagation or generated-flag access follows.
        return;
    }
    if (id == Pid::TEXT_STYLE) {
        //
        // change a list of properties
        //
        auto l = text_style(v.value<TextStyleType>());
        // Change to ElementStyle defaults
        for (const auto &p : *l) {
            if (p.sid == Sid::NOSTYLE) {
                break;
            }
            change_properties(this, p.pid, style().style_v(p.sid), PropertyFlags::STYLED);
        }
    } else if (id == Pid::EXCLUDE_FROM_OTHER_PARTS) {
        if (is_engraving_item() && get_property(Pid::EXCLUDE_FROM_OTHER_PARTS) != v) {
            EngravingItem *delegate = to_engraving_item(property_delegate(id));
            if (delegate) {
                delegate->manage_exclusion_from_parts(v.to_bool());
            } else {
                to_engraving_item(this)->manage_exclusion_from_parts(v.to_bool());
            }
        }
    } else if (id == Pid::VOICE_ASSIGNMENT) {
        if (v.value<VoiceAssignment>() != VoiceAssignment::CURRENT_VOICE_ONLY) {
            change_properties(this, Pid::VOICE, voice_idx_t(0), ps);
        }
    }
    change_properties(this, id, v, ps);
    if (id != Pid::GENERATED) {
        change_properties(this, Pid::GENERATED, false, PropertyFlags::NOSTYLE);
    }
}

void EngravingObject::notify_property_change(Pid id) {
    if (note_change(this, id)) master_score()->cmd_state().changes.changed_property_id_set.insert(id);
}

//---------------------------------------------------------
//   reset
//---------------------------------------------------------

void EngravingObject::reset() {
    before_write();
    MutationDispatch::reset(*this);
}

void EngravingObject::reset_impl() {
    before_write();
    for (const StyledProperty &spp : *styled_properties()) {
        reset_property_linked(spp.pid);
    }
}

void EngravingObject::link_to(EngravingObject *element) {
    before_write();
    LOIA_DEBUG_ASSERT(element != this);
    LOIA_DEBUG_ASSERT(link_group_id_ == 0);
    LOIA_DEBUG_ASSERT(pool_kind_ == PoolKind::AuthoredPool && !dom_id_.is_null());
    LOIA_DEBUG_ASSERT(element->pool_kind_ == PoolKind::AuthoredPool && !element->dom_id_.is_null());
    LOIA_DEBUG_ASSERT(score_ && element->score_ && score_->link_pool() == element->score_->link_pool());

    LinkGroupPool *pool = score_->link_pool();
    LOIA_DEBUG_ASSERT(pool != nullptr);
    if (element->link_group_id_ != 0) {
        link_group_id_ = element->link_group_id_;
        LOIA_DEBUG_ASSERT(pool->contains(link_group_id_, element->dom_id_));
        LOIA_DEBUG_ASSERT(!pool->contains(link_group_id_, dom_id_));
        pool->add_member(link_group_id_, dom_id_);
    } else {
        const loia::u32 gid = pool->create_group(element->dom_id_, dom_id_);
        element->before_write();
        element->link_group_id_ = gid;
        link_group_id_ = gid;
    }
    // Every newly linked pair includes this member. Refresh both adjacent edges.
    if (is_spanner()) score_->spanner_map().change_group_or_links(SpannerId{dom_id_});
}

void EngravingObject::unlink() {
    before_write();
    if (link_group_id_ == 0) {
        return;
    }
    const loia::u32 gid = link_group_id_;
    link_group_id_ = 0;
    if (LinkGroupPool *pool = score_ ? score_->link_pool() : nullptr) {
        pool->remove_member(gid, dom_id_);
    }
    if (score_ && is_spanner()) score_->spanner_map().change_group_or_links(SpannerId{dom_id_});
}

bool EngravingObject::is_linked(const EngravingObject *se) const {
    if (se == this || link_group_id_ == 0) {
        return false;
    }

    if (se == nullptr) {
        const LinkGroupPool *pool = score_ ? score_->link_pool() : nullptr;
        return pool && pool->group_size(link_group_id_) > 0 && pool->main_element(link_group_id_) != this;
    }

    return link_group_id_ == se->link_group_id_ && score_ && se->score_ && score_->link_pool() == se->score_->link_pool();
}

loia::usize EngravingObject::link_count() const {
    if (link_group_id_ == 0) {
        return 0;
    }
    const LinkGroupPool *pool = score_ ? score_->link_pool() : nullptr;
    return pool ? pool->group_size(link_group_id_) : 0;
}

EngravingObject *EngravingObject::main_linked_element() const {
    if (link_group_id_ == 0) {
        return nullptr;
    }
    LinkGroupPool *pool = score_ ? score_->link_pool() : nullptr;
    return pool ? pool->main_element(link_group_id_) : nullptr;
}

void EngravingObject::unlink_tracked() {
    before_write();
    TreeDispatch::unlink_tracked(*this);
}

void EngravingObject::unlink_tracked_impl() {
    before_write();
    if (link_group_id_ != 0) {
        mutate_unlink_object(this);
    }
}

LinkGroupPool *EngravingObject::linked_pool() noexcept { return link_group_id_ && score_ ? score_->link_pool() : nullptr; }

const LinkGroupPool *EngravingObject::linked_pool() const noexcept { return link_group_id_ && score_ ? score_->link_pool() : nullptr; }

SmallLinkList EngravingObject::link_list() {
    SmallLinkList result;
    for_each_linked([&](EngravingObject *object) { result.push_back(object); });
    return result;
}

ConstLinkList EngravingObject::link_list() const {
    ConstLinkList result;
    for_each_linked([&](const EngravingObject *object) { result.push_back(object); });
    return result;
}

SmallLinkList EngravingObject::link_list_for_property_propagation() { return link_list_for_property_propagation_impl(); }

int EngravingObject::get_property_flags_idx(Pid id) const {
    if (element_type_traits(type()).is_text_base) {
        return static_cast<const TextBase *>(this)->get_property_flags_idx_impl(id);
    }
    return get_property_flags_idx_impl(id);
}

int EngravingObject::get_property_flags_idx_impl(Pid id) const {
    int i = 0;
    for (const StyledProperty &p : *styled_properties()) {
        if (p.pid == id) {
            return i;
        }
        ++i;
    }
    return -1;
}

PropertyFlags EngravingObject::property_flags(Pid id) const {
    if (is_text_line_base()) {
        return to_text_line_base(this)->property_flags_impl(id);
    }
    return property_flags_impl(id);
}

PropertyFlags EngravingObject::property_flags_impl(Pid id) const {
    if (EngravingObject *e = property_delegate(id)) {
        return e->property_flags(id);
    }

    int i = get_property_flags_idx(id);
    if (i == -1) {
        return PropertyFlags::NOSTYLE;
    }
    return property_flags_at(static_cast<loia::usize>(i));
}

void EngravingObject::set_property_flags(Pid id, PropertyFlags f) {
    before_write();
    if (is_text_line_base()) {
        to_text_line_base(this)->set_property_flags_impl(id, f);
        return;
    }
    set_property_flags_impl(id, f);
}

void EngravingObject::set_property_flags_impl(Pid id, PropertyFlags f) {
    before_write();
    if (EngravingObject *e = property_delegate(id)) {
        e->set_property_flags(id, f);
        return;
    }

    int i = get_property_flags_idx(id);
    if (i == -1) {
        return;
    }
    set_property_flags_at(static_cast<loia::usize>(i), f);
}

Sid EngravingObject::get_property_style_impl(Pid id) const {
    for (const StyledProperty &p : *styled_properties()) {
        if (p.pid == id) {
            return p.sid;
        }
    }
    return Sid::NOSTYLE;
}

//---------------------------------------------------------
//   styleChanged
//---------------------------------------------------------

void EngravingObject::style_changed() { MutationDispatch::style_changed(*this); }

void EngravingObject::style_changed_impl() {
    for (const StyledProperty &spp : *styled_properties()) {
        PropertyFlags f = property_flags(spp.pid);
        if (f == PropertyFlags::STYLED) {
            set_property(spp.pid, style_value(spp.pid, get_property_style(spp.pid)));
        }
    }
}

const char *EngravingObject::type_name() const {
    const loia::StrView name = TConv::to_xml(type());
    return name.empty() ? "" : name.data();
}

EID EngravingObject::eid() const { return master_score()->eid_register()->eid_from_item(this); }

bool EngravingObject::set_eid(EID id) {
    before_write();
    return master_score()->eid_register()->register_item_eid(id, this);
}

EID EngravingObject::assign_new_eid() { return master_score()->eid_register()->new_eid_for_item(this); }

SourceHandle EngravingObject::source_handle() const {
    if (!score_ || !Score::is_alive(score_)) {
        return {};
    }
    MasterScore *master = score_->master_score();
    if (!master || !Score::is_alive(master)) {
        return {};
    }
    return master->eid_register()->handle_of(this);
}

//---------------------------------------------------------
//   isText
//---------------------------------------------------------

//---------------------------------------------------------
//   styleValue
//---------------------------------------------------------

PropertyValue EngravingObject::style_value(Pid pid, Sid sid) const {
    switch (property_type(pid)) {
        case PType::ABSOLUTE: return style().style_absolute(sid);
        case PType::POINT: {
            PointF val = style().style_v(sid).value<PointF>();
            if (offset_is_spatium_dependent()) {
                val *= style().spatium();
                if (is_engraving_item()) {
                    const EngravingItem *e = to_engraving_item(this);
                    if (e->staff() && !e->system_flag()) {
                        val *= e->staff()->staff_mag(e->tick());
                    }
                }
            } else {
                val *= ::engrave::score::dpmm;
            }
            return val;
        }
        case PType::ORIENTATION: {
            // fretOrientation is stored as an int, as MuseScore 4.70 writes it.
            const PropertyValue &v = style().style_v(sid);
            return v.type() == PType::INT ? PropertyValue(static_cast<Orientation>(v.to_int())) : v;
        }
        default: return style().style_v(sid);
    }
}
} // namespace engrave::score
