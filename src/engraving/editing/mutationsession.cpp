#include "mutationsession.h"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <utility>

#include <loia/limits.h>
#include <loia/utility.h>

#include "dom/beam.h"
#include "dom/bracketitem.h"
#include "dom/chord.h"
#include "dom/chordline.h"
#include "dom/excerpt.h"
#include "dom/factory.h"
#include "dom/fret.h"
#include "dom/harmony.h"
#include "dom/masterscore.h"
#include "dom/measure.h"
#include "dom/note.h"
#include "dom/sharedpart.h"
#include "dom/staff.h"
#include "dom/stringtunings.h"
#include "dom/textbase.h"
#include "dom/textline.h"
#include "dom/tremolotwochord.h"
#include "editing/addremoveelement.h"
#include "editing/editmeasures.h"
#include "editing/editstaffbrackets.h"
#include "editing/inserttime.h"
#include "rendering/score/layoutdatastore.h"

namespace mu::engraving {

loia::Vec<EngravingObject *> compound_objects(EngravingObject *object) {
    loia::Vec<EngravingObject *> objects;

    if (object->is_chord()) {
        const Chord *chord = to_chord(object);
        for (const Note *note : chord->notes()) {
            for (Note *compound_note : note->compound_notes()) {
                objects.push_back(compound_note);
            }
        }
    } else if (object->is_note()) {
        const Note *note = to_note(object);
        for (Note *compound_note : note->compound_notes()) {
            objects.push_back(compound_note);
        }
    } else if (object->is_fret_diagram()) {
        const FretDiagram *fret = to_fret_diagram(object);
        if (Harmony *harmony = fret->harmony()) {
            objects.push_back(harmony);
        }
    }

    objects.push_back(object);

    return objects;
}

void apply_property(EngravingObject &object, Pid id, const PropertyValue &value, PropertyFlags flags, bool reset_path) {
    if (reset_path && id == Pid::BEAM_POS && (object.is_beam() || object.type() == ElementType::TREMOLO_TWOCHORD)) {
        auto &owner = static_cast<EngravingItem &>(object);
        const auto direction =
            object.is_beam() ? static_cast<Beam &>(object).direction_idx() : static_cast<TremoloTwoChord &>(object).direction_idx();
        uint32_t ordinal = 0;
        for (const auto &entry : authored_override_table(&owner)->entries)
            if (entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == direction && entry.pid == id)
                ordinal = std::max(ordinal, entry.child.ordinal);
        reset_child_override(owner, {AuthoredChildRole::BEAM_FRAGMENT, ordinal, uint8_t(direction)}, id);
    } else if (reset_path && id == Pid::PATH &&
               (object.is_chord_line() &&
                (std::ranges::find(ChordLine::appearance_properties, id) != ChordLine::appearance_properties.end() ||
                 id == Pid::APPEARANCE_LINKED_TO_MASTER)))
        object.reset_property(id);
    else
        object.set_property(id, value);
    object.set_property_flags(id, flags);
}

void apply_text_line_property(EngravingObject &object, const PropertyValue &value) {
    apply_property(object, Pid::SYSTEM_FLAG, value, PropertyFlags::NOSTYLE, false);
    if (object.is_text_line()) to_text_line(&object)->init_style();
}

void apply_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags) {
    text.set_property_flags(id, flags);
    text.set_property(id, value);
}

void apply_part_membership(Part &part, size_t index, bool adding) {
    if (adding)
        part.score()->insert_part(&part, index);
    else
        part.score()->remove_part(&part);
}

void apply_part_label(Part &part, Fraction tick, const loia::String &value, bool long_name) {
    if (long_name)
        part.set_long_name(value, tick);
    else
        part.set_short_name(value, tick);
    part.score()->set_layout_all();
}

void apply_staff_membership(Staff &staff, staff_idx_t index, bool adding) {
    if (adding)
        staff.score()->insert_staff(&staff, index);
    else
        staff.score()->remove_staff(&staff);
}

void apply_staff_brackets(Staff &staff, size_t level, BracketType type, size_t span, bool adding) {
    EditStaffBrackets::set_bracket_type(staff.score(), staff.idx(), level, adding ? type : BracketType::NO_BRACKET);
    if (adding) EditStaffBrackets::set_bracket_span(staff.score(), staff.idx(), level, span);
    staff.trigger_layout();
}

void apply_staff_tracks(Measure &measure, staff_idx_t first, staff_idx_t last, bool adding) {
    if (adding)
        measure.insert_staves(first, last);
    else
        measure.remove_staves(first, last);
}

void mutate_property(EngravingObject *object, Pid id, const PropertyValue &value, PropertyFlags flags, bool reset_path) {
    if (note_change(object)) object->master_score()->cmd_state().changes.changed_property_id_set.insert(id);

    apply_property(*object, id, value, flags, reset_path);
}

void mutate_style_values(Score &score, loia::Span<const StyleValue> values) {
    bool changed = false;
    for (const auto &entry : values) changed |= score.style().style_v(entry.id) != entry.value;
    if (!changed) return;
    note_change(&score);

    apply_style_values(score, values);
}

void mutate_replace_style(Score &score, const MStyle &style, bool overlap) {
    note_change(&score);

    apply_style_replacement(score, style, overlap);
}

void mutate_insert_time(Score &score, Fraction tick, Fraction length, bool unmanaged) {
    note_change(&score);

    apply_time_insertion(score, tick, length, unmanaged);
}

void mutate_measures(MeasureBase *first, MeasureBase *last, bool adding, bool move_staff_type_changes) {
    note_change(first);
    note_change(last);
    if (!adding) {
        for (auto *item = first; item; item = item->next()) {
            defer_root(*item, item->master_score()->eid_register()->enroll(*item));
            if (item == last) break;
        }
    }

    if (adding)
        insert_measure_chain(first, last, move_staff_type_changes);
    else
        remove_measure_chain(first, last, move_staff_type_changes);
}

void mutate_measure_repeat_count(Measure *measure, int count, staff_idx_t staff) {
    note_change(measure);

    apply_measure_repeat_count(measure, count, staff);
}

void mutate_change_mstaff(Measure *measure, MStaff *row, staff_idx_t index, bool adding) {
    note_change(measure);
    if (adding)
        measure->insert_m_staff(row, index);
    else {
        defer_root(*measure, row);
        measure->remove_m_staff(row, index);
    }
}

void mutate_add_mstaff(Measure *measure, OwnedPtr<MStaff> row, staff_idx_t index) {
    note_change(measure);

    struct MStaffGuard {
        Measure *measure;
        OwnedPtr<MStaff> &row;
        bool committed = false;

        ~MStaffGuard() noexcept {
            if (!committed && muse::contains(measure->mstaves(), row.get())) loia::ignore = row.release();
        }
    } guard{measure, row};

    measure->insert_m_staff(row.get(), index);
    guard.committed = true;
    loia::ignore = row.release();
}

void mutate_staff_tracks(Measure *measure, staff_idx_t first, staff_idx_t last, bool adding) {
    note_change(measure);

    apply_staff_tracks(*measure, first, last, adding);
}

void mutate_staff_brackets(Staff *staff, size_t level, BracketType type, size_t span, bool adding) {
    note_change(staff);

    apply_staff_brackets(*staff, level, type, span, adding);
}

void mutate_staff_membership(Staff *staff, staff_idx_t index, bool adding) {
    note_change(staff);
    if (!adding) defer_root(*staff, staff->master_score()->eid_register()->enroll(*staff));

    apply_staff_membership(*staff, index, adding);
}

void mutate_part_membership(Part *part, size_t index, bool adding) {
    note_change(part);
    if (!adding) defer_root(*part, part->master_score()->eid_register()->enroll(*part));

    apply_part_membership(*part, index, adding);
}

void mutate_part_label(Fraction tick, Part *part, const loia::String &value, bool long_name) {
    note_change(part);

    apply_part_label(*part, tick, value, long_name);
}

void mutate_shared_origin(SharedPart *shared, Part *origin, bool connecting) {
    note_change(shared);

    if (connecting)
        shared->add_origin_part(origin);
    else
        shared->remove_origin_part(origin);
}

void mutate_stave_sharing_state(SharedPart &part, const Fraction &tick, const AuthoredStaveSharingState *state) {
    const auto *old = part.exact_authored_state(tick);
    if (state ? old && *old == *state : !old) return;

    note_change(&part);
    if (state) {
        part.set_authored_state(tick, *state);
    } else {
        part.remove_authored_state(tick);
    }

    const auto &states = part.authored_states();
    const auto next =
        std::upper_bound(states.begin(), states.end(), tick, [](const Fraction &value, const auto &entry) { return value < entry.first; });
    const auto end = next == states.end() ? part.score()->end_tick() : next->first;
    const auto range = part.track_range();
    if (range.start_track < range.end_track) {
        part.score()->set_layout(tick, end, track2staff(range.start_track), track2staff(range.end_track - 1));
    }
}

void mutate_excerpt_membership(Excerpt *excerpt, bool adding) {
    auto &master = *excerpt->master_score();
    note_change(&master);
    if (adding)
        master.add_excerpt(excerpt);
    else {
        defer_root(master, excerpt);
        master.remove_excerpt(excerpt);
    }
}

void mutate_add_element(EngravingItem *item) {
    validate_element_add(*item);
    note_change(item);

    apply_element_add(*item);
}

void mutate_remove_element(EngravingItem *item) {
    note_change(item);
    defer_root(*item, item->master_score()->eid_register()->enroll(*item));
    prepare_element_removal(*item);

    apply_element_remove(*item);
}

void mutate_replace_element(EngravingItem *before, EngravingItem *after) {
    note_change(before);
    note_change(after);
    defer_root(*before, before->master_score()->eid_register()->enroll(*before));

    apply_element_replace(*before, *after);
}

void mutate_reparent_element(EngravingItem *item, EngravingItem *parent, staff_idx_t staff) {
    note_change(item);
    note_change(parent);

    apply_element_reparent(*item, *parent, staff * voices + item->voice());
}

void mutate_reparent_segment(Segment *item, Measure *parent, Fraction tick) {
    note_change(item);

    apply_segment_reparent(*item, *parent, tick);
}

void mutate_link_objects(EngravingObject *item, EngravingObject *peer) {
    note_change(item);

    item->link_to(peer);
}

void mutate_unlink_object(EngravingObject *item) {
    note_change(item);

    item->unlink();
}

void mutate_bracket_property(BracketItem &item, Pid id, const PropertyValue &value, PropertyFlags flags) {
    if (note_change(item.score())) item.master_score()->cmd_state().changes.changed_property_id_set.insert(id);

    // Immediate edits still avoid writing flags through a deleted bracket.
    item.set_property_flags(id, flags);
    item.set_property(id, value);
}

void mutate_text_line_property(EngravingObject &object, const PropertyValue &value) {
    if (note_change(&object)) object.master_score()->cmd_state().changes.changed_property_id_set.insert(Pid::SYSTEM_FLAG);

    apply_text_line_property(object, value);
}

void mutate_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags) {
    note_change(&text);

    apply_text_format(text, id, value, flags);
}

void Score::apply_element_add(EngravingItem *item) { mutate_add_element(item); }

void Score::apply_element_remove(EngravingItem *item) { mutate_remove_element(item); }

void Score::apply_element_replace(EngravingItem *before, EngravingItem *after) { mutate_replace_element(before, after); }

void Score::apply_parent_change(EngravingItem *item, EngravingItem *parent, staff_idx_t staff) {
    mutate_reparent_element(item, parent, staff);
}

void Score::apply_segment_parent_change(Segment *item, Measure *parent, Fraction tick) { mutate_reparent_segment(item, parent, tick); }

void Score::apply_link(EngravingObject *item, EngravingObject *peer) { mutate_link_objects(item, peer); }

void Score::apply_unlink(EngravingObject *item) { mutate_unlink_object(item); }

void Score::apply_mstaff(Measure *measure, MStaff *row, staff_idx_t index, bool adding) {
    mutate_change_mstaff(measure, row, index, adding);
}

void Score::apply_mstaff_add(Measure *measure, OwnedPtr<MStaff> row, staff_idx_t index) {
    mutate_add_mstaff(measure, loia::move(row), index);
}

void Score::apply_staff_tracks(Measure *measure, staff_idx_t first, staff_idx_t last, bool adding) {
    mutate_staff_tracks(measure, first, last, adding);
}

void Score::apply_part_membership(Part *part, size_t index, bool adding) { mutate_part_membership(part, index, adding); }

void Score::apply_excerpt(Excerpt *excerpt, bool adding) { mutate_excerpt_membership(excerpt, adding); }

void Score::apply_bracket_add(Staff *staff, size_t level, BracketType type, size_t span) {
    mutate_staff_brackets(staff, level, type, span, true);
}

void Score::apply_bracket_remove(Staff *staff, size_t level) { mutate_staff_brackets(staff, level, BracketType::NO_BRACKET, 0, false); }

void Score::apply_staff_membership(Staff *staff, staff_idx_t index, bool adding) { mutate_staff_membership(staff, index, adding); }

void Score::apply_time_insertion(Score *target, Fraction tick, Fraction length, bool unmanaged) {
    mutate_insert_time(*target, tick, length, unmanaged);
}

void Score::apply_measures(MeasureBase *first, MeasureBase *last, bool adding, bool move_staff_type_changes) {
    mutate_measures(first, last, adding, move_staff_type_changes);
}

void Score::apply_measure_repeat_count(Measure *measure, int count, staff_idx_t staff) {
    mutate_measure_repeat_count(measure, count, staff);
}

bool note_change(EngravingObject *object) {
    if (!object) return false;
    auto *master = object->master_score();
    if (!master || !master->mutation_session()->is_active() || master->cmd_state().locked()) return false;
    auto &state = master->cmd_state();
    master->eid_register()->touch(*object);
    ++state.mutation_count;
    for (auto *changed : compound_objects(object)) {
        state.changes.changed_types.insert(changed->type());
        state.changes.changed_objects.insert(changed);
    }
    return true;
}

void defer_root(EngravingObject &owner, decltype(DetachedRoot::object) object) {
    auto *master = owner.master_score();
    auto &roots = master->mutation_session()->detached_roots;
    auto handle = master->eid_register()->enroll(owner);
    if (std::ranges::none_of(roots, [&](const auto &root) { return root.owner == handle && root.object == object; }))
        roots.push_back({handle, object});
}

MutationSession::~MutationSession() { cleanup_detached(); }

void MutationSession::cleanup_detached() {
    auto roots = std::move(detached_roots);
    detached_roots.clear();
    auto &registry = *master_score_->eid_register();
    // Non-DOM records borrow children of their source owner until disposal.
    for (auto &root : roots) {
        auto *owner = registry.item_from_handle(root.owner);
        if (auto *row = loia::get_if<MStaff *>(&root.object)) {
            if (!owner || !muse::contains(to_measure(owner)->mstaves(), *row)) delete *row;
        } else if (auto *group = loia::get_if<NoteParenthesisInfo *>(&root.object)) {
            if (!owner || !muse::contains(to_chord(owner)->note_parentheses(), *group)) delete *group;
        } else if (auto *lock = loia::get_if<const RangeLock *>(&root.object)) {
            if (!owner || (to_score(owner)->system_locks()->lock_starting_at((*lock)->start_mb()) != *lock &&
                           to_score(owner)->page_locks()->lock_starting_at((*lock)->start_mb()) != *lock))
                delete *lock;
        }
    }
    loia::Vec<EngravingItem *> detached_items;
    detached_items.reserve(roots.size());
    for (auto &root : roots) {
        if (auto *handle = loia::get_if<SourceHandle>(&root.object)) {
            if (auto *object = registry.item_from_handle(*handle); object && object->is_engraving_item() && !source_attached(*object))
                detached_items.push_back(to_engraving_item(object));
        }
    }
    const auto retire_scopes = rendering::score::LayoutDataStore::retire_batch_for_disposal(detached_items);
    for (auto &root : roots) {
        if (auto *handle = loia::get_if<SourceHandle>(&root.object)) {
            auto *object = registry.item_from_handle(*handle);
            if (object && !source_attached(*object)) delete object;
        }
    }
    for (auto &root : roots)
        if (auto *excerpt = loia::get_if<Excerpt *>(&root.object))
            if (!muse::contains(master_score_->excerpts(), *excerpt)) delete *excerpt;
}

void MutationSession::run(loia::FnRef<void()> func) {
    if (active_) {
        func();
        return;
    }
    begin();
    std::exception_ptr error;
    try {
        func();
        end();
    } catch (...) {
        error = std::current_exception();
    }
    if (error) {
        end(true);
        std::rethrow_exception(error);
    }
}

void MutationSession::begin() {
    if (active_) return;
    cleanup_detached();
    master_score_->cmd_state().reset();
    active_ = true;
}

void MutationSession::prepare_commit() {
    if (!active_) throw std::logic_error("no active mutation batch");
    auto &state = master_score_->cmd_state();
    if (master_score_->read_only() || (state.error != MsError::MS_NO_ERROR && !state.error_is_warning))
        throw std::runtime_error("the engine rejected the mutation batch");
    if (master_score_->source_revision() == loia::max_value<uint64_t>()) throw std::overflow_error("source revision exhausted");
    master_score_->update(false, NormalizeMode::TRANSACTION);
    master_score_->invalidate_repeat_list();
    master_score_->update_repeat_list(true);
    auto &changes = state.changes;
    changes.tick_from = state.start_tick().ticks();
    changes.tick_to = state.end_tick().ticks();
    changes.staff_idx_from = state.start_staff();
    changes.staff_idx_to = state.end_staff();
    for (const auto *object : changes.changed_objects) {
        if (!object->is_engraving_item()) continue;
        const int tick = to_engraving_item(object)->tick().ticks();
        if (changes.tick_from == -1 || changes.tick_from > tick) changes.tick_from = tick;
        if (changes.tick_to == -1 || changes.tick_to < tick) changes.tick_to = tick;
    }
    master_score_->update_automation(changes);
}

void MutationSession::commit_prepared() {
    const auto &state = master_score_->cmd_state();
    const bool changed = state.mutation_count != 0;
    if (changed) {
        if (state.error != MsError::MS_NO_ERROR && !state.error_is_warning)
            throw std::runtime_error("the engine rejected batch finalization");
        master_score_->advance_source_revision();
    }
    active_ = false;
    cleanup_detached();
    master_score_->cmd_state().reset();
}

void MutationSession::end(bool failed) {
    if (!active_) {
        cleanup_detached();
        return;
    }
    if (!failed) {
        prepare_commit();
        commit_prepared();
        return;
    }
    if (master_score_->cmd_state().mutation_count != 0) master_score_->advance_source_revision();
    active_ = false;
    cleanup_detached();
    master_score_->cmd_state().reset();
}
} // namespace mu::engraving
