module;
#include <loia/macros/assert.h>

module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

void engrave::score::PropertySetting::apply_initial(EngravingItem &item) const {
    const auto flags = item.property_flags(pid);
    apply_property(item, pid, value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags, false);
}

extern "C++" {
namespace engrave::score {
void CmdState::reset() {
    changes.clear();
    mutation_count = 0;
    excerpts_changed = false;
    instruments_changed = false;
    layout_flags = LayoutFlag::NO_FLAGS;
    update_mode_ = UpdateMode::DO_NOTHING;
    start_tick_ = Fraction(-1, 1);
    end_tick_ = Fraction(-1, 1);

    start_staff_ = engrave::base::nidx;
    end_staff_ = engrave::base::nidx;
}

void CmdState::set_tick(const Fraction &t) {

    if (start_tick_ == Fraction(-1, 1) || t < start_tick_) {
        start_tick_ = t;
    }
    if (end_tick_ == Fraction(-1, 1) || t > end_tick_) {
        end_tick_ = t;
    }
    set_update_mode(UpdateMode::LAYOUT);
}

void CmdState::set_staff(staff_idx_t st) {
    if (st == engrave::base::nidx) {
        return;
    }

    if (start_staff_ == engrave::base::nidx || st < start_staff_) {
        start_staff_ = st;
    }
    if (end_staff_ == engrave::base::nidx || st > end_staff_) {
        end_staff_ = st;
    }
}

void CmdState::set_update_mode(UpdateMode m) {
    if (int(m) > int(update_mode_)) {
        update_mode_ = m;
    }
}

static void visit_compound_objects(EngravingObject *object, auto &&visit) {
    if (object->is_chord()) {
        const Chord *chord = to_chord(object);
        for (Note *note : chord->notes()) {
            for (Note *compound_note : note->compound_notes()) {
                visit(compound_note);
            }
        }
    } else if (object->is_note()) {
        Note *note = to_note(object);
        for (Note *compound_note : note->compound_notes()) {
            visit(compound_note);
        }
    } else if (object->is_fret_diagram()) {
        const FretDiagram *fret = to_fret_diagram(object);
        if (Harmony *harmony = fret->harmony()) {
            visit(harmony);
        }
    }

    visit(object);
}

loia::Vec<EngravingObject *> compound_objects(EngravingObject *object) {
    loia::Vec<EngravingObject *> objects;
    visit_compound_objects(object, [&](auto *changed) { objects.push_back(changed); });
    return objects;
}

bool MutationSession::mutate_authored(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags,
                                      bool reset) {
    LayoutReadBarrier barrier;
    if (!valid_child_key(owner, key) || owner.is_layout_owned() || owner.master_score() != master_score_) return false;
    const auto apply = [&](EngravingItem &item) {
        item.before_write();
        const bool applied = reset ? reset_child_override(item, key, pid) : set_child_override(item, key, pid, value, flags);
        if (applied && note_change(&item, pid)) master_score_->cmd_state().changes.changed_property_id_set.insert(pid);
        return applied;
    };
    if (!apply(owner)) return false;
    const auto link_pid = property_group(pid) == PropertyGroup::POSITION ? Pid::POSITION_LINKED_TO_MASTER :
                          property_group(pid) == PropertyGroup::TEXT     ? Pid::TEXT_LINKED_TO_MASTER :
                                                                           Pid::APPEARANCE_LINKED_TO_MASTER;
    for (auto *object : owner.link_list_for_property_propagation()) {
        if (object == &owner || object->type() != owner.type()) continue;
        auto *linked = to_engraving_item(object);
        const auto propagation = owner.property_propagation(linked, pid);
        if (propagation == PropertyPropagation::UNLINK && pid != link_pid && key.role != AuthoredChildRole::BEAM_FRAGMENT) {
            set_child_override(owner, key, link_pid, false, PropertyFlags::NOSTYLE);
        }
        if (propagation != PropertyPropagation::PROPAGATE || !valid_child_key(*linked, key)) continue;
        const auto *link = authored_override_table(linked)->find(key, link_pid);
        if (!link || link->value.to_bool()) apply(*linked);
    }
    return true;
}

void apply_property(EngravingObject &object, Pid id, const PropertyValue &value, PropertyFlags flags, bool reset_path) {
    object.before_write();
    if (reset_path && id == Pid::PATH &&
        (object.is_chord_line() && (loia::find(ChordLine::appearance_properties.begin(), ChordLine::appearance_properties.end(), id) !=
                                        ChordLine::appearance_properties.end() ||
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

void apply_part_membership(Part &part, loia::usize index, bool adding) {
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

void apply_staff_brackets(Staff &staff, loia::usize level, BracketType type, loia::usize span, bool adding) {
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
    if (id == Pid::BEAM_POS && (object->is_beam() || object->type() == ElementType::TREMOLO_TWOCHORD)) {
        auto &owner = static_cast<EngravingItem &>(*object);
        const auto direction =
            object->is_beam() ? static_cast<Beam &>(*object).direction_idx() : static_cast<TremoloTwoChord &>(*object).direction_idx();
        loia::u32 ordinal = 0;
        for (const auto &entry : authored_override_table(&owner)->entries())
            if (entry.child.role == AuthoredChildRole::BEAM_FRAGMENT && entry.child.direction == direction && entry.pid == id)
                ordinal = loia::max(ordinal, entry.child.ordinal);
        owner.master_score()->mutation_session()->mutate_authored(owner, {AuthoredChildRole::BEAM_FRAGMENT, ordinal, loia::u8(direction)},
                                                                  id, value, flags, reset_path);
        object->set_property_flags(id, flags);
        return;
    }
    if (note_change(object, id)) object->master_score()->cmd_state().changes.changed_property_id_set.insert(id);

    auto *cr = id == Pid::DURATION_TYPE_WITH_DOTS && object->is_chord_rest() ? to_chord_rest(object) : nullptr;
    const int old_dots = cr ? cr->actual_dots() : 0;
    apply_property(*object, id, value, flags, reset_path);
    if (cr && cr->actual_dots() < old_dots) cr->master_score()->mutation_session()->carry(*cr, *cr);
}

void mutate_style_values(Score &score, loia::Span<const StyleValue> values) {
    bool changed = false;
    for (const auto &entry : values) changed |= score.style().style_v(entry.id) != entry.value;
    if (!changed) return;
    note_change(&score);
    score.record_layout_effect(layout_effect::style | layout_effect::mmrest);

    apply_style_values(score, values);
}

void mutate_replace_style(Score &score, const MStyle &style, bool overlap) {
    note_change(&score);
    score.record_layout_effect(layout_effect::style | layout_effect::mmrest);

    apply_style_replacement(score, style, overlap);
}

void mutate_insert_time(Score &score, Fraction tick, Fraction length, bool unmanaged) {
    note_change(&score);

    apply_time_insertion(score, tick, length, unmanaged);
}

void mutate_insert_measures(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain, bool move_staff_type_changes) {
    if (chain.empty()) return;
    note_change(chain.front());
    if (chain.size() > 1) note_change(chain.back());

    insert_measure_chain(score, before, chain, move_staff_type_changes);
}

void mutate_remove_measures(MeasureBase *first, MeasureBase *last, bool move_staff_type_changes) {
    note_change(first);
    note_change(last);
    for (auto *item = first; item; item = item->next()) {
        auto *master = item->master_score();
        master->mutation_session()->retire_source(*item);
        if (item == last) break;
    }

    remove_measure_chain(first, last, move_staff_type_changes);
}

void mutate_measure_repeat_count(Measure *measure, int count, staff_idx_t staff) {
    note_change(measure);

    apply_measure_repeat_count(measure, count, staff);
}

void mutate_add_mstaff(Measure *measure, staff_idx_t index) {
    note_change(measure);
    measure->insert_m_staff(MStaff(measure->score()), index);
}

void mutate_remove_mstaff(Measure *measure, staff_idx_t index) {
    note_change(measure);
    measure->master_score()->mutation_session()->detached().retire_mstaff(measure->remove_m_staff(index));
}

void mutate_staff_tracks(Measure *measure, staff_idx_t first, staff_idx_t last, bool adding) {
    note_change(measure);

    apply_staff_tracks(*measure, first, last, adding);
}

void mutate_staff_brackets(Staff *staff, loia::usize level, BracketType type, loia::usize span, bool adding) {
    note_change(staff);

    apply_staff_brackets(*staff, level, type, span, adding);
}

void mutate_staff_membership(Staff *staff, staff_idx_t index, bool adding) {
    note_change(staff);
    if (!adding) {
        auto *master = staff->master_score();
        master->mutation_session()->retire_source(*staff);
    }

    apply_staff_membership(*staff, index, adding);
}

void mutate_part_membership(Part *part, loia::usize index, bool adding) {
    note_change(part);
    if (!adding) {
        auto *master = part->master_score();
        master->mutation_session()->retire_source(*part);
    }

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
    const auto next = loia::upper_bound(states.begin(), states.end(), tick,
                                        [](const Fraction &value, const auto &entry) noexcept { return value < entry.first; });
    const auto end = next == states.end() ? part.score()->end_tick() : next->first;
    const auto range = part.track_range();
    if (range.start_track < range.end_track) {
        part.score()->set_layout(tick, end, track2staff(range.start_track), track2staff(range.end_track - 1));
    }
}

void mutate_remove_excerpt(Excerpt *excerpt) {
    auto &master = *excerpt->master_score();
    note_change(&master);
    master.mutation_session()->detached().excerpts().push_back(master.remove_excerpt(excerpt));
}

void mutate_add_element(EngravingItem *item) {
    validate_element_add(*item);
    note_change(item, Pid::END, true);

    apply_element_add(*item);
}

void mutate_remove_element(EngravingItem *item) {
    note_change(item);
    auto *master = item->master_score();
    master->mutation_session()->retire_source(*item);
    prepare_element_removal(*item);

    auto *beam = item->is_chord_rest() ? to_chord_rest(item)->authored_beam() : nullptr;
    apply_element_remove(*item);
    // A rhythm successor can reclaim this anchor before detached objects are flushed.
    if (beam && beam->empty()) master->mutation_session()->retire_source(*beam);
}

void mutate_replace_element(EngravingItem *before, EngravingItem *after) {
    note_change(before);
    note_change(after);
    auto *master = before->master_score();
    master->mutation_session()->carry(*before, *after);
    master->mutation_session()->retire_source(*before);

    apply_element_replace(*before, *after);
}

void mutate_reparent_element(EngravingItem *item, EngravingItem *parent, staff_idx_t staff) {
    note_change(item);
    note_change(parent);

    apply_element_reparent(*item, *parent, staff * voices + item->voice());
}

void mutate_reparent_segment(Segment *item, Measure *parent, Fraction tick) {
    // The destination measure changes too; normalization scoping must see it.
    if (note_change(item)) item->master_score()->mutation_session()->record_write(*parent);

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

void record_timeline_write(EngravingObject &object) {
    if (!object.score() || object.is_layout_owned() || object.dom_id().is_layout_pool() || !Score::is_alive(object.score())) return;
    object.score()->record_layout_effect(layout_effect::timeline | layout_effect::mmrest);
}

void record_repeat_write(EngravingObject &object) {
    if (object.is_layout_owned() || !object.score() || !Score::is_alive(object.score())) return;
    auto *master = object.master_score();
    if (!master || !Score::is_alive(master) || !master->mutation_session()) return;
    record_timeline_write(object);
    master->invalidate_repeat_list();
    if (auto *session = master->mutation_session(); session->is_active()) {
        ++master->document_epoch;
        session->impact.merge(EditScope::MeterOrTime, edit_effect::repeats | edit_effect::tie_jumps | edit_effect::signatures);
    }
}

// A direct setter outside a session retires the certificate. During a
// session capture the input before the owner or its old neighbors disappear.
void record_rhythm_write(EngravingObject &object) {
    if (object.is_layout_owned() || object.dom_id().is_layout_pool() || !object.score() || !Score::is_alive(object.score())) return;
    auto *master = object.master_score();
    if (!master || !Score::is_alive(master) || !master->mutation_session()) return;
    auto *session = master->mutation_session();
    if (object.is_score()) object.score()->record_layout_effect(layout_effect::structure | layout_effect::mmrest);
    if (object.is_measure()) {
        auto *bar = to_measure(&object);
        // Destruction of a detached bar can clear its segment list after
        // publication. It no longer contributes to the source or repeat list.
        if (bar->score()->measures()->at(bar->list_index()) != bar && !session->is_active()) return;
        master->invalidate_repeat_list();
    }
    ++master->document_epoch;
    if (session->is_active()) session->record_row(object);
}

void MutationSession::record_row(EngravingObject &object) {
    using namespace edit_effect;
    if (impact.scope >= EditScope::PartTopology) return;
    if (object.is_score() || object.is_staff()) {
        impact.merge(EditScope::PartTopology, all);
        return;
    }
    if (object.is_time_sig()) {
        impact.merge(EditScope::MeterOrTime, rhythm | timeline);
        return;
    }
    impact.merge(EditScope::MeasureLocal, rhythm | anchors | note_derivation | layout);
    const auto &readers = master_score_->rhythm_baseline.readers;
    if (auto it = readers.find(object.dom_id()); it != readers.end())
        for (auto row : it->second) impact.rows.insert(row);
    auto *at = &object;
    while (at && !at->is_measure() && !at->is_score()) at = at->parent();
    // New unattached objects are accounted for by the collection insertion.
    if (!at || !at->is_measure() || !at->dom_id()) return;
    auto *bar = to_measure(at);
    const auto score_id = bar->score()->dom_id();
    impact.rows.insert(RhythmRowId{score_id, bar->dom_id()});
    if (object.is_measure()) {
        impact.merge(EditScope::MeterOrTime, ticks | numbering | repeats | tie_jumps);
        if (bar->score()->measures()->at(bar->list_index()) == bar)
            if (const auto *prev = bar->prev_measure()) impact.rows.insert(RhythmRowId{score_id, prev->dom_id()});
    }
}

static void record_layout_write(EditImpact &impact, EngravingObject &object, Pid property) {
    auto *score = object.score();
    if (!score || object.is_layout_owned()) return;
    auto &dirty = impact.layouts[score->dom_id()];
    using namespace layout_effect;
    const bool visual = property != Pid::END && property_group(property) == PropertyGroup::APPEARANCE;
    dirty.effects |= visual ? appearance : content | spacing;
    if (object.is_score()) {
        dirty.effects |= unknown;
        if (score->is_master()) {
            for (auto *excerpt : score->master_score()->excerpts()) {
                if (auto *ex_score = excerpt ? excerpt->excerpt_score() : nullptr) {
                    impact.layouts[ex_score->dom_id()].effects |= unknown;
                }
            }
        }
        return;
    }
    if (object.is_staff() || object.is_part() || object.is_shared_part()) {
        dirty.effects |= structure | sharing;
        return;
    }
    if (object.is_layout_break() || object.is_measure_base() || object.is_time_sig() || object.is_clef() || object.is_key_sig() ||
        object.is_staff_type_change() || object.is_bar_line() || object.is_measure_repeat() || object.is_volta() || object.is_jump() ||
        object.is_marker()) {
        dirty.effects |= timeline;
        return;
    }
    if (!object.is_engraving_item()) {
        dirty.effects |= unknown;
        return;
    }
    // Changes to rests, annotations or line endpoints may split or join a
    // collapsed run even when the old plan had no run at the edit point.
    if (!object.is_note() && !object.is_accidental() && score->style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS))
        score->record_layout_effect(mmrest);
    const auto *item = to_engraving_item(&object);
    if (object.is_lyrics()) {
        const auto *lyric = to_lyrics(item);
        if (!lyric->ticks().is_zero() || lyric->syllabic() != LyricsSyllabic::SINGLE || property == Pid::LYRIC_TICKS ||
            property == Pid::SYLLABIC) {
            dirty.effects |= unknown;
            return;
        }
    }
    if (object.is_spanner()) {
        const auto *line = to_spanner(item);
        dirty.include(line->tick(), line->tick2(), item->staff_idx());
        if (line->effective_track2() != item->track()) dirty.include(line->tick(), line->tick2(), track2staff(line->effective_track2()));
        return;
    }
    for (auto *at = object.parent(); at; at = at->parent()) {
        if (!at->is_measure()) continue;
        const auto *bar = to_measure(at);
        if (bar->score() != score || bar->is_mm_rest()) break;
        dirty.include(bar->tick(), bar->end_tick(), item->staff_idx());
        return;
    }
    dirty.effects |= unknown;
}

void MutationSession::record_write(EngravingObject &object, Pid property, bool adding) {
    record_layout_write(impact, object, property);
    impact.automation.record(object.type(), property);
    record_normalize_change(object, adding);
    using namespace edit_effect;
    ++master_score_->document_epoch;
    if (property != Pid::END && property_group(property) == PropertyGroup::APPEARANCE) {
        impact.merge(EditScope::TrackLocal, layout | note_derivation);
        return;
    }
    if (object.is_note() || object.is_accidental()) {
        impact.merge(EditScope::PitchOnly, anchors | note_derivation | layout);
    } else if (object.is_measure_repeat() || object.is_time_sig()) {
        impact.merge(EditScope::MeterOrTime, rhythm | timeline | layout);
    } else if (object.is_duration_element() || object.is_segment() || object.is_measure()) {
        record_row(object);
    } else if (object.is_staff() || object.is_part()) {
        impact.merge(EditScope::PartTopology, all);
    } else if (object.is_volta() || object.is_jump() || object.is_marker() || object.is_bar_line()) {
        impact.merge(EditScope::MeterOrTime, repeats | tie_jumps | signatures | layout | automation);
    } else if (object.is_clef() || object.is_key_sig()) {
        impact.merge(EditScope::MeterOrTime, signatures | note_derivation | layout);
    } else if (object.is_spanner() || object.is_articulation_or_fermata() || object.is_fingering() || object.is_text_base() ||
               object.is_symbol() || object.is_fret_diagram() || object.type() == ElementType::NOTEDOT ||
               object.type() == ElementType::HOOK || object.type() == ElementType::STEM) {
        const auto deps = object.is_spanner() ? anchors : note_derivation;
        impact.merge(EditScope::TrackLocal, deps | layout | automation);
    } else {
        impact.merge(EditScope::FullScore, all);
        if (object.score()) impact.layouts[object.score()->dom_id()].effects |= layout_effect::unknown;
    }
}

bool note_change(EngravingObject *object, Pid property, bool adding) {
    if (!object) return false;
    auto *master = object->master_score();
    if (!master || !master->mutation_session()->is_active() || master->is_layout_locked()) return false;
    auto &state = master->cmd_state();
    object->before_write();
    master->eid_register()->touch(*object);
    ++state.mutation_count;
    visit_compound_objects(object, [&](EngravingObject *changed) {
        state.changes.changed_types.insert(changed->type());
        state.changes.changed_objects.insert(changed);
        master->mutation_session()->record_write(*changed, property, adding && changed == object);
    });
    return true;
}

void DetachedStore::retire_source(EngravingObject &owner) {
    const auto handle = owner.master_score()->eid_register()->enroll(owner);
    if (source_ids_.insert(handle.id).second) sources_.push_back(handle);
}

void DetachedStore::retire_layout(EngravingItem *item) {
    if (!item) return;
    LOIA_DEBUG_ASSERT(item->pool_kind() != DomPoolKind::AuthoredPool);
    layout_items_.push_back(item);
}

void DetachedStore::retire_mstaff(MStaff &&mstaff) { mstaves_.push_back(loia::move(mstaff)); }

namespace {
// Detached roots may span a master and several excerpt stores. Keep their
// retirement scopes alive across recursive deletion, but never across score disposal.
struct DetachedBorrowers {
    using Store = rendering::score::LayoutDataStore;
    loia::HashMap<Store *, loia::Box<Store::RetirementBatch>> batches;

    void add(EngravingObject &object) {
        if (!object.is_spanner() && !object.is_measure()) return;
        auto *score = object.score();
        if (!score || !Score::is_alive(score)) return;
        auto *store = score->layout_data_store();
        if (!store) return;
        auto it = batches.find(store);
        if (it == batches.end()) it = batches.emplace(store, loia::make_box<Store::RetirementBatch>(*store)).first;
        auto &batch = it->second;
        if (object.is_spanner())
            batch->add_live(*to_spanner(&object));
        else
            batch->add_live(*to_measure(&object));
    }

    void flush() {
        for (auto &[_, batch] : batches) batch->flush_before_destroy();
    }
};
} // namespace

void DetachedStore::flush_layout() {
    while (!layout_items_.empty()) {
        auto batch = loia::move(layout_items_);
        layout_items_.clear();
        DetachedBorrowers borrowers;
        for (EngravingItem *item : batch) borrowers.add(*item);
        borrowers.flush();
        for (EngravingItem *item : batch) {
            delete item;
        }
    }
}

void DetachedStore::flush_all(MasterScore &master) {
    flush_layout();
    auto mstaves = loia::move(mstaves_);
    mstaves_.clear();
    auto &registry = *master.eid_register();
    // Non-DOM records borrow children of their source owner until disposal.
    mstaves.clear();
    while (has_sources()) {
        auto roots = loia::move(sources_);
        sources_.clear();
        source_ids_.clear();
        auto excerpts = loia::move(excerpts_);
        excerpts_.clear();
        {
            DetachedBorrowers borrowers;
            loia::Vec<SourceHandle> to_delete;
            to_delete.reserve(roots.size());
            for (const auto &handle : roots) {
                if (auto *object = registry.item_from_handle(handle); object && !source_attached(*object)) {
                    borrowers.add(*object);
                    to_delete.push_back(handle);
                }
            }
            borrowers.flush();
            for (const SourceHandle &handle : to_delete) {
                if (auto *object = registry.item_from_handle(handle)) {
                    delete object;
                }
            }
        }
        // Excerpt scores own layout stores borrowed by the retired DOM roots.
        excerpts.clear();
    }
    flush_layout();
}

void DetachedStore::discard_sources_for_rollback() {
    sources_.clear();
    source_ids_.clear();
    excerpts_.clear();
    for (MStaff &mstaff : mstaves_) {
        mstaff.clear_handles_for_rollback();
    }
    mstaves_.clear();
}

MutationSession::~MutationSession() { cleanup_detached(); }

void MutationSession::retire_source(EngravingObject &owner) { detached_.retire_source(owner); }

void MutationSession::retire_layout(EngravingItem *item) { detached_.retire_layout(item); }

void MutationSession::flush_layout() { detached_.flush_layout(); }

void MutationSession::cleanup_detached() {
    detached_.flush_layout();
    if (defer_cleanup_depth_ > 0) return;
    detached_.flush_all(*master_score_);
}

void MutationSession::run(loia::FnRef<void()> func) {
    if (active_) {
        func();
        return;
    }
    begin();
    func();
    end(false);
}

void MutationSession::begin() {
    if (active_) return;
    cleanup_detached();
    master_score_->cmd_state().reset();
    dropped_overrides.clear();
    discard_rhythm();
    ensure_baseline();
    active_ = true;
}

loia::Expected<void, loia::String> MutationSession::prepare_commit() {
    if (!active_) return loia::Unexpected(loia::String("no active mutation batch"));
    if (master_score_->read_only()) return loia::Unexpected(loia::String("the engine rejected the mutation batch"));
    if (master_score_->source_revision() == loia::max_value<loia::u64>())
        return loia::Unexpected(loia::String("source revision exhausted"));
    if (master_score_->dom_pool()->recorder) journal.phase = TransactionJournal::Phase::PREPARING;
    normalize_commit();
    if (auto verified = stage_rhythm(); !verified) return verified;
    prepare_changes();
    return {};
}

void MutationSession::prepare_rhythm_neutral_commit() {
    LOIA_DEBUG_ASSERT(active_ && !master_score_->read_only() && !prepared_epoch_);
    normalize_commit();
    // No chord/rest onset, duration, tuplet, time stretch, measure or score
    // membership can change in this write set. begin() certified the input.
    // The generic impact classifier also treats appearance on a measure and
    // style notifications as potential rhythm edits. Check that conservative
    // classification against the regular verifier in debug builds without
    // mutating stats or applying debug-only baseline patches.
#ifndef NDEBUG
    {
        const auto same_defects = [](const loia::Vec<RhythmDefect> &a, const loia::Vec<RhythmDefect> &b) noexcept {
            if (a.size() != b.size()) return false;
            for (loia::usize i = 0; i < a.size(); ++i) {
                if (a[i].key != b[i].key || a[i].count != b[i].count) return false;
            }
            return true;
        };
        const auto saved_stats = master_score_->normalize_tracking.stats;
        const auto verified = stage_rhythm();
        LOIA_DEBUG_ASSERT(verified.has_value());
        const auto &baseline = master_score_->rhythm_baseline;
        if (replacement_) {
            LOIA_DEBUG_ASSERT(replacement_->multiplicity == baseline.multiplicity);
            LOIA_DEBUG_ASSERT(replacement_->nonempty.size() == baseline.nonempty.size());
            for (const auto &[row, defs] : replacement_->nonempty) {
                const auto it = baseline.nonempty.find(row);
                LOIA_DEBUG_ASSERT(it != baseline.nonempty.end() && same_defects(it->second, defs));
            }
        } else {
            for (const auto &patch : patches_) {
                const auto it = baseline.nonempty.find(patch.row);
                if (patch.defects.empty()) {
                    LOIA_DEBUG_ASSERT(it == baseline.nonempty.end());
                } else {
                    LOIA_DEBUG_ASSERT(it != baseline.nonempty.end() && same_defects(it->second, patch.defects));
                }
            }
        }
        patches_.clear();
        replacement_.reset();
        master_score_->normalize_tracking.stats = saved_stats;
    }
#endif
    prepared_epoch_ = master_score_->document_epoch;
    prepare_changes();
}

void MutationSession::normalize_pending() {
    flush_layout();
    normalize_document(*master_score_);
    const auto &state = master_score_->cmd_state();
    if (!active_ && state.layout_range()) master_score_->invalidate_layouts(state.start_tick(), state.end_tick());
    if (master_score_->need_update_ticks_and_time_sig_map()) master_score_->update_ticks_and_time_sig_map(false);
}

void MutationSession::normalize_commit() {
    normalize_pending();
    if (master_score_->normalize_tracking.force_full || (impact.effects & edit_effect::repeats)) master_score_->invalidate_repeat_list();
    // Both lists cheaply check their stale bit. Pending tie cleanup is independent.
    master_score_->update_repeat_list(true);
}

void MutationSession::prepare_changes() {
    auto &state = master_score_->cmd_state();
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
    changes.automation = impact.automation;
    master_score_->update_automation(changes);
}

loia::Expected<void, loia::String> MutationSession::commit_prepared() {
    if (!active_ || !prepared_epoch_) return loia::Unexpected(loia::String("no prepared mutation batch"));
    if (prepared_epoch_ != master_score_->document_epoch) {
        if (auto result = prepare_commit(); !result) return result;
        if (prepared_epoch_ != master_score_->document_epoch)
            return loia::Unexpected(loia::String("score changed during commit preparation"));
    }
    publish_prepared();
    return {};
}

void MutationSession::publish_prepared() {
    LOIA_DEBUG_ASSERT(active_ && prepared_epoch_ == master_score_->document_epoch);
    const auto &state = master_score_->cmd_state();
    const bool changed = state.mutation_count != 0;
    if (changed) {
        master_score_->advance_source_revision();
        const auto &boundary = master_score_->layout_boundaries;
        if (boundary && (*boundary)->committed) (*boundary)->committed(impact);
    }
    active_ = false;
    publish_rhythm();
    cleanup_detached();
    master_score_->cmd_state().reset();
}

void MutationSession::end(bool failed) {
    if (!active_) {
        cleanup_detached();
        return;
    }
    if (!failed) {
        if (auto prepared = prepare_commit(); prepared) {
            if (auto committed = commit_prepared(); committed) return;
        }
    }
    if (master_score_->cmd_state().mutation_count != 0) master_score_->advance_source_revision();
    active_ = false;
    ++master_score_->document_epoch;
    discard_rhythm();
    cleanup_detached();
    master_score_->cmd_state().reset();
}

void MutationSession::end_for_rollback() {
    if (!active_) return;
    active_ = false;
    ++master_score_->document_epoch;
    discard_rhythm();
    master_score_->cmd_state().reset();
}
} // namespace engrave::score
} // extern "C++"
