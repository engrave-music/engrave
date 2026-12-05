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

#include "engravingobject.h"

#include <algorithm>

#include "../editing/addremoveelement.h"
#include "beam.h"
#include "bracketitem.h"
#include "chord.h"
#include "chordline.h"
#include "destroydispatch.h"
#include "dummyparent.h"
#include "dynamic.h"
#include "editing/mutationsession.h"
#include "engraving/infrastructure/domchildren.h"
#include "engraving/style/styletypes.h"
#include "engravingitem.h"
#include "global/containers.h"
#include "hairpin.h"
#include "linkedobjects.h"
#include "log.h"
#include "masterscore.h"
#include "measure.h"
#include "mutationdispatch.h"
#include "part.h"
#include "propertydispatch.h"
#include "score.h"
#include "sharedpart.h"
#include "spanner.h"
#include "staff.h"
#include "style/textstyle.h"
#include "textbase.h"
#include "textlinebase.h"
#include "timesig.h"
#include "treedispatch.h"
#include "tremolotwochord.h"
#include "tuplet.h"
#include "types/typesconv.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
static_assert(!__is_polymorphic(EngravingObject));
static_assert(sizeof(EngravingObject) == 72, "EngravingObject size must not grow");

namespace {
bool is_inherently_layout_owned(ElementType type, const EngravingObject *parent) noexcept {
    switch (type) {
        case ElementType::NOTEDOT:
        case ElementType::JIANPU_OCTAVE_DOT:
        case ElementType::JIANPU_DURATION_LINE:
        case ElementType::STEM:
        case ElementType::HOOK:
        case ElementType::STEM_SLASH:
        case ElementType::LEDGER_LINE:
        case ElementType::TAB_DURATION_SYMBOL:
        case ElementType::GUITAR_BEND_HOLD:
        case ElementType::TAPPING_HALF_SLUR:
        case ElementType::GRACE_NOTES_GROUP:
        case ElementType::PAGE:
        case ElementType::SYSTEM:
        case ElementType::SLUR_SEGMENT:
        case ElementType::TIE_SEGMENT:
        case ElementType::LAISSEZ_VIB_SEGMENT:
        case ElementType::PARTIAL_TIE_SEGMENT:
        case ElementType::HAMMER_ON_PULL_OFF_SEGMENT:
        case ElementType::TAPPING_HALF_SLUR_SEGMENT:
        case ElementType::TRILL_SEGMENT:
        case ElementType::GLISSANDO_SEGMENT:
        case ElementType::VIBRATO_SEGMENT:
        case ElementType::GUITAR_BEND_SEGMENT:
        case ElementType::GUITAR_BEND_HOLD_SEGMENT:
        case ElementType::LYRICSLINE_SEGMENT:
        case ElementType::PARTIAL_LYRICSLINE_SEGMENT:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::LET_RING_SEGMENT:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::TEXTLINE_SEGMENT:
        case ElementType::OTTAVA_SEGMENT:
        case ElementType::PALM_MUTE_SEGMENT:
        case ElementType::PICK_SCRAPE_SEGMENT:
        case ElementType::WHAMMY_BAR_SEGMENT:
        case ElementType::RASGUEADO_SEGMENT:
        case ElementType::HARMONIC_MARK_SEGMENT:
        case ElementType::PEDAL_SEGMENT:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::NOTELINE_SEGMENT: return true;
        case ElementType::TEXT: return parent && parent->is_tuplet();
        case ElementType::PARENTHESIS: return parent && parent->is_chord();
        default: return false;
    }
}
} // namespace

const ElementStyle &EngravingObject::empty_style() {
    static const ElementStyle style;
    return style;
}

EngravingObject::EngravingObject(const ElementType &type, EngravingObject *parent)
    : type_(type), layout_owned_(is_inherently_layout_owned(type, parent)) {
    IF_ASSERT_FAILED(this != parent) { return; }

    if (type != ElementType::SCORE) {
        assert(parent);
    }

    // The parent an object is constructed with is its parent: it is attached to it
    // right away. Passing the dummy means it is not attached to anything yet.
    init_parent(parent);
    if (parent_) {
        do_set_score(parent_->score());
    }
}

EngravingObject::EngravingObject(const EngravingObject &se) : EngravingObject(se.type_, se) {}

EngravingObject::EngravingObject(ElementType type, const EngravingObject &se)
    : property_flags_(se.property_flags_), type_(type), layout_owned_(se.layout_owned_ || is_inherently_layout_owned(type, se.parent_)) {
    init_parent(se.parent_);
    score_ = se.score_;
    element_style_ = se.styled_properties();
    links_ = 0;
}

//---------------------------------------------------------
//   ~ScoreElement
//---------------------------------------------------------

EngravingObject::~EngravingObject() {
    if (source_handle_.is_valid() && score_ && Score::is_alive(score_)) {
        MasterScore *master = score_->master_score();
        if (master && Score::is_alive(master)) master->eid_register()->on_item_destroyed(this);
    }
    detach_from_parent_list();
    parent_ = nullptr;

    if (links_) {
        links_->remove(this);
        if (links_->empty()) {
            delete links_;
            links_ = 0;
        }
    }
}

void EngravingObject::operator delete(EngravingObject *ptr, std::destroying_delete_t) noexcept { DestroyDispatch::destroy(ptr); }

void EngravingObject::attach_to_parent_list(bool allow_measure_tuplet) {
    if (!parent_ || layout_owned_) {
        return;
    }
    if (parent_->is_type(ElementType::DUMMY)) {
        static_cast<DummyParent *>(parent_)->add_owned(this);
        parent_list_kind_ = ParentListKind::DUMMY;
    } else if (parent_->is_type(ElementType::SCORE)) {
        static_cast<Score *>(parent_)->add_owned_child(this);
        parent_list_kind_ = ParentListKind::SCORE;
    } else if (allow_measure_tuplet && type_ == ElementType::TUPLET && parent_->is_type(ElementType::MEASURE)) {
        to_measure(parent_)->add_owned_tuplet(to_tuplet(this));
        parent_list_kind_ = ParentListKind::MEASURE_TUPLET;
    }
}

void EngravingObject::attach_tuplet_to_measure() {
    if (parent_list_kind_ == ParentListKind::NONE && parent_ && !layout_owned_ && type_ == ElementType::TUPLET &&
        parent_->is_type(ElementType::MEASURE)) {
        to_measure(parent_)->add_owned_tuplet(to_tuplet(this));
        parent_list_kind_ = ParentListKind::MEASURE_TUPLET;
    }
}

void EngravingObject::detach_from_parent_list() {
    switch (parent_list_kind_) {
        case ParentListKind::NONE: return;
        case ParentListKind::DUMMY:
            if (parent_) static_cast<DummyParent *>(parent_)->remove_owned(this);
            break;
        case ParentListKind::SCORE:
            if (parent_) static_cast<Score *>(parent_)->remove_owned_child(this);
            break;
        case ParentListKind::MEASURE_TUPLET:
            if (parent_) to_measure(parent_)->remove_owned_tuplet(to_tuplet(this));
            break;
    }
    parent_list_kind_ = ParentListKind::NONE;
}

void EngravingObject::init_parent(EngravingObject *p) {
    IF_ASSERT_FAILED(p != this) { return; }
    parent_ = p;
    if (!layout_owned_ && is_inherently_layout_owned(type_, parent_)) {
        layout_owned_ = true;
    }
    attach_to_parent_list(/*allow_measure_tuplet=*/false);
}

void EngravingObject::set_layout_owned(bool v) {
    if (layout_owned_ == v) {
        return;
    }
    layout_owned_ = v;
    if (parent_) {
        if (v) {
            detach_from_parent_list();
        } else {
            attach_to_parent_list(/*allow_measure_tuplet=*/true);
        }
    }
}

void EngravingObject::do_set_parent(EngravingObject *p) {
    if (parent_ == p) {
        return;
    }

    IF_ASSERT_FAILED(p != this) { return; }

    detach_from_parent_list();
    parent_ = p;
    if (!layout_owned_ && is_inherently_layout_owned(type_, parent_)) {
        layout_owned_ = true;
    }

    // Layout-owned children borrow parent context without entering root/orphan ownership lists.
    attach_to_parent_list(/*allow_measure_tuplet=*/true);
}

void EngravingObject::do_set_score(Score *sc) {
    if (score_ == sc) {
        return;
    }

    // Initial parent/score binding also runs in this base constructor, before
    // derived fields exist. Only a subsequent score change can transfer or recurse.
    const bool post_ctor_transfer = (score_ != nullptr);
    if (post_ctor_transfer && is_engraving_item()) to_engraving_item(this)->transfer_layout_data(sc);

    if (source_handle_.is_valid() && score_ && Score::is_alive(score_)) {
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
    } else if (is_part() || is_shared_part()) {
        Part *part = is_shared_part() ? static_cast<Part *>(to_shared_part(this)) : to_part(this);
        for (Staff *st : part->staves()) {
            if (st && st->parent() == this) st->do_set_score(sc);
        }
    } else if (is_type(ElementType::DUMMY)) {
        for (EngravingObject *ch : static_cast<DummyParent *>(this)->owned()) {
            if (ch) ch->do_set_score(sc);
        }
    }
}

void EngravingObject::move_to_dummy() {
    Score *sc = score();
    if (sc) {
        if (sc->dummy() && sc->dummy() != this) {
            set_ownership_parent(sc->dummy());
        }
    }
}

EngravingItemList EngravingObject::get_children(bool include_invisible) const {
    EngravingItemList children_list;
    auto collect_children = [&](EngravingItem *item) {
        if (item != this && (include_invisible || item->visible())) {
            children_list.push_back(item);
        }
    };

    const_cast<EngravingObject *>(this)->scan_elements(collect_children);

    return children_list;
}

void EngravingObject::scan_elements(loia::FnRef<void(EngravingItem *)> func) { TreeDispatch::scan_elements(*this, func); }

void EngravingObject::set_score(Score *s) { TreeDispatch::set_score(*this, s); }

void EngravingObject::set_score_impl(Score *s) {
    do_set_score(s);

    if (!parent_) {
        return;
    }

    if (parent_->score() == s) {
        return;
    }

    if (parent_->is_type(ElementType::DUMMY)) {
        if (layout_owned_) {
            do_set_parent(s ? s->dummy() : nullptr);
        } else {
            move_to_dummy();
        }
    } else if (parent_->is_type(ElementType::SCORE)) {
        set_ownership_parent(s);
    }
}

EngravingObject *EngravingObject::parent() const { return parent_; }

EngravingObject *EngravingObject::ownership_parent() const {
    if (!parent_ || parent_->is_type(ElementType::DUMMY)) {
        return nullptr;
    }
    return parent_;
}

void EngravingObject::set_ownership_parent(EngravingObject *p) {
    IF_ASSERT_FAILED(this != p) { return; }

    if (!p) {
        move_to_dummy();
        return;
    }

    do_set_parent(p);
    if (parent_) {
        do_set_score(parent_->score());
    }
}

Score *EngravingObject::score() const { return score_; }

MasterScore *EngravingObject::master_score() const { return score()->master_score(); }

bool EngravingObject::on_same_score(const EngravingObject *other) const { return this->score() == other->score(); }

const MStyle &EngravingObject::style() const { return score()->style(); }

EngravingObject *EngravingObject::property_delegate(Pid id) const { return PropertyDispatch::property_delegate(*this, id); }

PropertyValue EngravingObject::get_property(Pid id) const { return PropertyDispatch::get_property(*this, id); }

bool EngravingObject::set_property(Pid id, const PropertyValue &v) { return PropertyDispatch::set_property(*this, id, v); }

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

void EngravingObject::reset_property(Pid pid) { MutationDispatch::reset_property(*this, pid); }

void EngravingObject::reset_property_impl(Pid pid) {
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
    return std::ranges::none_of(authored_override_table(&item)->entries, [direction](const auto &entry) {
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
    const auto link_list = object->link_list_for_property_propagation();
    for (EngravingObject *linked_object : link_list) {
        if (linked_object == object) {
            change_property(object, property_id, property_value, property_flag, reset_path);
            continue;
        }

        if (!object->is_engraving_item() || !linked_object->is_engraving_item()) {
            continue;
        }

        EngravingItem *item = to_engraving_item(object);
        EngravingItem *linked_item = to_engraving_item(linked_object);
        PropertyPropagation property_propagate = item->property_propagation(linked_item, property_id);
        switch (property_propagate) {
            case PropertyPropagation::NONE: break;
            case PropertyPropagation::PROPAGATE:
                change_property(linked_object, property_id, property_value, property_flag, reset_path);
                break;
            case PropertyPropagation::UNLINK: item->unlink_property_from_master(property_id); break;
            default: break;
        }
    }

    if (!object->is_engraving_item() || property_group(property_id) == PropertyGroup::POSITION) {
        return;
    }

    EngravingItem *item = to_engraving_item(object);
    for (EngravingItem *origin_item : item->origin_items()) {
        // This is a shared item: propagate to all origin items
        change_property(origin_item, property_id, property_value, property_flag, reset_path);
    }
    if (EngravingItem *shared_item = item->shared_item(); shared_item && shared_item->origin_items().front() == item) {
        // This is the first origin item of the shared item: propagate to shared item
        change_property(shared_item, property_id, property_value, property_flag, reset_path);
    }
}

//---------------------------------------------------------
//   undoChangeProperty
//---------------------------------------------------------

void EngravingObject::change_property(Pid id, const PropertyValue &v) { change_property(id, v, property_flags(id)); }

void EngravingObject::change_property(Pid id, const PropertyValue &v, PropertyFlags ps) {
    MutationDispatch::change_property(*this, id, v, ps);
}

void EngravingObject::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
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
    if (note_change(this)) master_score()->cmd_state().changes.changed_property_id_set.insert(id);
}

//---------------------------------------------------------
//   reset
//---------------------------------------------------------

void EngravingObject::reset() { MutationDispatch::reset(*this); }

void EngravingObject::reset_impl() {
    for (const StyledProperty &spp : *styled_properties()) {
        reset_property_linked(spp.pid);
    }
}

//---------------------------------------------------------
//   linkTo
//    link this to element
//---------------------------------------------------------
void EngravingObject::link_to(EngravingObject *element) {
    assert(element != this);
    assert(!links_);

    if (element->links()) {
        set_links(element->links_);
        assert(links_->contains(element));
    } else {
        set_links(new LinkedObjects());
        links_->push_back(element);
        element->set_links(links_);
    }
    assert(!links_->contains(this));
    links_->push_back(this);
}

//---------------------------------------------------------
//   unlink
//---------------------------------------------------------

void EngravingObject::unlink() {
    if (!links_) {
        return;
    }

    assert(links_->contains(this));
    links_->remove(this);

    // if link list is empty, remove list
    if (links_->size() <= 1) {
        if (!links_->empty()) {
            links_->front()->links_ = nullptr;
        }
        delete links_;
    }
    links_ = 0; // this element is not linked anymore
}

//---------------------------------------------------------
//   isLinked
///  return true if se is different and
///  linked to this element
//---------------------------------------------------------

bool EngravingObject::is_linked(EngravingObject *se) const {
    if (se == this || !links_) {
        return false;
    }

    if (se == nullptr) {
        return !links_->empty() && links_->main_element() != this;
    }

    return links_->contains(se);
}

//---------------------------------------------------------
//   undoUnlink
//---------------------------------------------------------

void EngravingObject::unlink_tracked() { TreeDispatch::unlink_tracked(*this); }

void EngravingObject::unlink_tracked_impl() {
    if (links_) {
        mutate_unlink_object(this);
    }
}

void EngravingObject::set_links(LinkedObjects *le) { links_ = le; }

//---------------------------------------------------------
//   linkList
//---------------------------------------------------------

SmallLinkList EngravingObject::link_list() const {
    if (links_) {
        return SmallLinkList(links_->begin(), links_->end());
    }
    return {const_cast<EngravingObject *>(this)};
}

SmallLinkList EngravingObject::link_list_for_property_propagation() const {
    if (is_spanner_segment()) {
        return to_spanner_segment(this)->link_list_for_property_propagation_impl();
    }
    return link_list_for_property_propagation_impl();
}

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
    if (is_hairpin_segment()) {
        to_hairpin_segment(this)->set_property_flags_impl(id, f);
        return;
    }
    if (is_text_line_base()) {
        to_text_line_base(this)->set_property_flags_impl(id, f);
        return;
    }
    set_property_flags_impl(id, f);
}

void EngravingObject::set_property_flags_impl(Pid id, PropertyFlags f) {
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

bool EngravingObject::set_eid(EID id) const { return master_score()->eid_register()->register_item_eid(id, this); }

EID EngravingObject::assign_new_eid() const { return master_score()->eid_register()->new_eid_for_item(this); }

//---------------------------------------------------------
//   isSLineSegment
//---------------------------------------------------------

bool EngravingObject::is_s_line_segment() const {
    return is_hairpin_segment() || is_ottava_segment() || is_pedal_segment() || is_trill_segment() || is_volta_segment() ||
           is_text_line_segment() || is_glissando_segment() || is_let_ring_segment() || is_vibrato_segment() || is_palm_mute_segment() ||
           is_gradual_tempo_change_segment() || is_whammy_bar_segment();
}

//---------------------------------------------------------
//   isText
//---------------------------------------------------------

bool EngravingObject::is_text_base() const { return muse::contains(::mu::engraving::textbase_types, type()); }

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
                val *= ::mu::engraving::dpmm;
            }
            return val;
        }
        default: return style().style_v(sid);
    }
}
} // namespace mu::engraving
