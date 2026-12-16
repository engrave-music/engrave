// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {

const EngravingObject *resolve_source(const Score &score, SourceHandle handle) {
    const auto *item = score.master_score()->eid_register()->live_item(handle);
    return item && item->score() == &score ? item : nullptr;
}

EngravingObject *resolve_source(Score &score, SourceHandle handle) {
    auto *item = score.master_score()->eid_register()->live_item(handle);
    return item && item->score() == &score ? item : nullptr;
}

const Measure *measure_of(const Score &score, SourceHandle handle) {
    const auto *object = resolve_source(score, handle);
    return object && object->is_measure() ? to_measure(object) : nullptr;
}

Measure *measure_of(Score &score, SourceHandle handle) {
    auto *object = resolve_source(score, handle);
    return object && object->is_measure() ? to_measure(object) : nullptr;
}

const Beam *group_owner(loia::Span<const ChordRest *const> group, const ChordRest &member) {
    const Beam *beam = nullptr;
    for (const auto *cr : group) {
        if (cr->authored_beam()) beam = cr->authored_beam();
        if (cr == &member && beam) return beam;
        if (beam && cr->tick() > member.tick()) return beam;
    }
    return beam;
}

Beam *group_owner(const loia::Vec<ChordRest *> &group, ChordRest &member) {
    Beam *beam = nullptr;
    for (auto *cr : group) {
        if (cr->authored_beam()) beam = cr->authored_beam();
        if (cr == &member && beam) return beam;
        if (beam && cr->tick() > member.tick()) return beam;
    }
    return beam;
}

const EngravingItem *const_child_owner(const Score &score, const ChildOverride &target) {
    const auto *object = resolve_source(score, target.owner);
    if (!object || !object->is_engraving_item()) return nullptr;
    const auto *item = to_engraving_item(object);
    if (target.key.role != AuthoredChildRole::BEAM_FRAGMENT || !item->is_chord_rest()) return item;
    const auto &member = *to_chord_rest(item);
    if (const auto *beam = member.authored_beam()) return beam;
    const auto group = compute_beam_group(member);
    return group_owner(group, member);
}

bool starts_system(const Measure &measure) {
    auto *prev = measure.prev_measure();
    return !prev || prev->line_break() || prev->page_break() || prev->section_break() ||
           measure.score()->system_locks()->lock_starting_at(&measure);
}

loia::usize source_system_index(const Measure &start) {
    loia::usize index = 0;
    for (auto *m = start.prev_measure(); m; m = m->prev_measure())
        if (starts_system(*m)) ++index;
    return index;
}

const EngravingItem *const_decoration_item(const Score &score, const AuthoredTarget &target) {
    if (const auto *bracket = loia::get_if<StaffBracket>(&target)) {
        const auto *staff = resolve_source(score, bracket->staff);
        if (!staff || !staff->is_staff()) return nullptr;
        for (const auto *item : score.brackets(to_staff(staff)->idx()))
            if (item->column() == bracket->column && item->bracket_type() != BracketType::NO_BRACKET) return item;
    }
    if (const auto *system = loia::get_if<SystemDecoration>(&target)) {
        const auto *start = measure_of(score, system->start_measure);
        if (!start || !starts_system(*start)) return nullptr;
        const auto idx = source_system_index(*start);
        const auto type = system->slot == SystemDecorationSlot::DividerLeft ? SystemDividerType::LEFT : SystemDividerType::RIGHT;
        return score.system_divider(idx, type);
    }
    const auto *label = loia::get_if<MeasureDecoration>(&target);
    if (!label) return nullptr;
    const auto *measure = measure_of(score, label->measure);
    if (!measure || label->staff >= measure->mstaves().size()) return nullptr;
    const auto &row = measure->mstaves()[label->staff];
    const EngravingItem *item = nullptr;
    switch (label->slot) {
        case MeasureDecorationSlot::MeasureNumber: item = row.measure_number(); break;
        case MeasureDecorationSlot::MMRestRange: item = row.mm_range_text(); break;
        case MeasureDecorationSlot::SpacerUp: item = row.vspacer_up(); break;
        case MeasureDecorationSlot::SpacerDown: item = row.vspacer_down(); break;
    }
    return item && !item->generated() ? item : nullptr;
}

const MMRestDecoration *const_range_record(const Score &score, const MMRestDecorationTarget &target) {
    const auto *first = measure_of(score, target.first);
    const auto *last = measure_of(score, target.last);
    if (!first || !last || first->is_after(last) || target.staff >= first->mstaves().size()) return nullptr;
    const auto &row = first->mstaves()[target.staff];
    return row.decoration(EngravingObject::dom_handle(last));
}

EngravingItem *child_owner(Score &score, const ChildOverride &target, bool promote) {
    auto *object = resolve_source(score, target.owner);
    if (!object || !object->is_engraving_item()) return nullptr;
    auto *item = to_engraving_item(object);
    if (target.key.role != AuthoredChildRole::BEAM_FRAGMENT || !item->is_chord_rest()) return item;
    auto &member = *to_chord_rest(item);
    if (auto *beam = member.authored_beam()) return beam;
    const auto group = compute_beam_group(member);
    if (auto *beam = group_owner(group, member)) return beam;
    if (!promote || target.key.direction > 1 || target.key.subordinal || target.key.ordinal >= beam_fragment_bound(group)) return nullptr;
    return EditBeam::promote_group(member);
}

EngravingItem *decoration_item(Score &score, const AuthoredTarget &target, bool create) {
    if (const auto *bracket = loia::get_if<StaffBracket>(&target)) {
        auto *staff = resolve_source(score, bracket->staff);
        if (!staff || !staff->is_staff()) return nullptr;
        for (auto *item : score.brackets(to_staff(staff)->idx()))
            if (item->column() == bracket->column && item->bracket_type() != BracketType::NO_BRACKET) return item;
    }
    if (const auto *system = loia::get_if<SystemDecoration>(&target)) {
        auto *start = measure_of(score, system->start_measure);
        if (!start || !starts_system(*start)) return nullptr;
        const auto idx = source_system_index(*start);
        const auto type = system->slot == SystemDecorationSlot::DividerLeft ? SystemDividerType::LEFT : SystemDividerType::RIGHT;
        if (create && !score.system_divider(idx, type)) {
            OwnedPtr<SystemDivider> divider(Factory::create_system_divider(score.dummy()));
            divider->set_divider_type(type);
            score.add_system_divider(idx, loia::move(divider));
        }
        return score.system_divider(idx, type);
    }
    const auto *label = loia::get_if<MeasureDecoration>(&target);
    if (!label) return nullptr;
    auto *measure = measure_of(score, label->measure);
    if (!measure || label->staff >= measure->mstaves().size()) return nullptr;
    auto &row = measure->mstaves()[label->staff];
    EngravingItem *item = nullptr;
    switch (label->slot) {
        case MeasureDecorationSlot::MeasureNumber: item = row.measure_number(); break;
        case MeasureDecorationSlot::MMRestRange: item = row.mm_range_text(); break;
        case MeasureDecorationSlot::SpacerUp: item = row.vspacer_up(); break;
        case MeasureDecorationSlot::SpacerDown: item = row.vspacer_down(); break;
    }
    if (item && !item->generated()) return item;
    if (!create) return nullptr;
    measure->before_write();
    if (item) score.remove_element_tracked(item);
    if (label->slot == MeasureDecorationSlot::MeasureNumber)
        item = Factory::create_measure_number(measure);
    else if (label->slot == MeasureDecorationSlot::MMRestRange)
        item = Factory::create_mm_rest_range(measure);
    else {
        auto *spacer = Factory::create_spacer(measure);
        spacer->set_spacer_type(label->slot == MeasureDecorationSlot::SpacerUp ? SpacerType::UP : SpacerType::DOWN);
        item = spacer;
    }
    item->set_track(staff2track(label->staff));
    if (!item->eid().is_valid()) item->assign_new_eid();
    score.add_element_tracked(item);
    return item;
}

MMRestDecoration *range_record(Score &score, const MMRestDecorationTarget &target, bool create) {
    auto *first = measure_of(score, target.first);
    auto *last = measure_of(score, target.last);
    if (!first || !last || first->is_after(last) || target.staff >= first->mstaves().size()) return nullptr;
    auto &row = first->mstaves()[target.staff];
    const auto id = EngravingObject::dom_handle(last);
    auto *record = row.decoration(id);
    if (!record && create) {
        record = &row.decorations.emplace_back();
        record->last = id;
    }
    return record;
}

bool appearance(Pid pid) {
    return pid == Pid::COLOR || pid == Pid::VISIBLE || pid == Pid::OFFSET || pid == Pid::Z || pid == Pid::AUTOPLACE ||
           pid == Pid::PLACEMENT || pid == Pid::MIN_DISTANCE;
}

} // namespace

bool valid_authored_override(Score &score, const AuthoredTarget &target, Pid pid, const PropertyValue &value, bool reset) {
    LayoutReadBarrier barrier;
    if (pid < Pid::SUBTYPE || pid >= Pid::END || (!reset && (!value.is_valid() || value.type() != property_type(pid)))) return false;
    if (const auto *child = loia::get_if<ChildOverride>(&target)) {
        // Beam promotion requires a write and is resolved by the session.
        if (child->key.role == AuthoredChildRole::BEAM_FRAGMENT) return pid == Pid::BEAM_POS;
        auto *owner = child_owner(score, *child, false);
        return owner && !owner->is_layout_owned() && accepts_child_override(*owner, child->key, pid);
    }
    if (const auto *range = loia::get_if<MMRestDecorationTarget>(&target)) {
        return range->slot == MMRestDecorationSlot::Rest ?
                   appearance(pid) || pid == Pid::MMREST_NUMBER_OFFSET || pid == Pid::MMREST_NUMBER_VISIBLE || pid == Pid::SMALL :
                   pid == Pid::SPACE;
    }
    if (loia::holds_alternative<StaffBracket>(target))
        return pid == Pid::VISIBLE || pid == Pid::COLOR || pid == Pid::BRACKET_SPAN || pid == Pid::GROUP_BRACKET_SHOW_TEXT ||
               pid == Pid::GROUP_BRACKET_SHOW_BRACKET;
    if (const auto *label = loia::get_if<MeasureDecoration>(&target)) {
        auto *measure = measure_of(score, label->measure);
        if (!measure || label->staff >= measure->mstaves().size() || (reset && !decoration_item(score, target, false))) return false;
        if (label->slot == MeasureDecorationSlot::SpacerUp || label->slot == MeasureDecorationSlot::SpacerDown) return pid == Pid::SPACE;
        return appearance(pid) || pid == Pid::FONT_SIZE || pid == Pid::FONT_FACE || pid == Pid::FONT_STYLE;
    }
    return appearance(pid);
}

extern "C++" bool MutationSession::mutate_authored(Score &score, const AuthoredTarget &target, Pid pid, const PropertyValue &value,
                                                   PropertyFlags flags, bool reset) {
    LayoutReadBarrier barrier;
    if (!valid_authored_override(score, target, pid, value, reset)) return false;
    if (auto *child = loia::get_if<ChildOverride>(&target)) {
        auto *owner = child_owner(score, *child, !reset);
        return owner && mutate_authored(*owner, child->key, pid, value, flags, reset);
    }
    if (auto *range = loia::get_if<MMRestDecorationTarget>(&target)) {
        using Slot = MMRestDecorationSlot;
        const bool rest = range->slot == Slot::Rest;
        if (auto *measure = measure_of(score, range->first)) measure->before_write();
        auto *record = range_record(score, *range, !reset);
        if (!record) return false;
        if (rest) {
            if (reset && !record->authored.find({}, pid)) return false;
            if (reset)
                record->authored.erase({}, pid);
            else {
                AuthoredOverrideEntry entry{{}, pid, value, flags};
                if (pid == Pid::OFFSET) {
                    entry.value = value.value<PointF>() / score.style().spatium();
                    entry.unit = AuthoredOverrideUnit::SPATIUM;
                }
                record->authored.set(loia::move(entry));
            }
        } else {
            auto &gap = range->slot == Slot::SpacerUp ? record->up : record->down;
            if (reset && (!gap || (range->slot != Slot::SpacerUp && record->fixed != (range->slot == Slot::SpacerFixed)))) return false;
            if (reset)
                gap.reset();
            else {
                gap = value.value<Spatium>();
                if (range->slot != Slot::SpacerUp) record->fixed = range->slot == Slot::SpacerFixed;
            }
        }
        auto *first = measure_of(score, range->first);
        if (note_change(first)) score.master_score()->cmd_state().changes.changed_property_id_set.insert(pid);
        first->trigger_layout();
        return true;
    }
    auto *item = decoration_item(score, target, !reset);
    if (!item) return false;
    if (reset)
        item->reset_property_linked(pid);
    else
        item->change_property(pid, value, flags);
    return true;
}

Beam *EditBeam::promote_group(ChordRest &member) {
    const auto group = compute_beam_group(member);
    if (group.empty()) return nullptr;
    if (auto *beam = group_owner(group, member)) return beam;
    auto create = [](ChordRest *first) {
        auto *beam = Factory::create_beam(first->score());
        beam->set_track(first->track());
        beam->assign_new_eid();
        first->before_write();
        beam->add(first);
        note_change(first);
        return beam;
    };
    auto *first = group.front();
    auto *beam = create(first);
    for (auto *object : first->link_list_for_property_propagation()) {
        if (object == first || !object->is_chord_rest()) continue;
        auto *linked = to_chord_rest(object);
        if (first->property_propagation(linked, Pid::BEAM_POS) != PropertyPropagation::PROPAGATE) continue;
        const auto peers = compute_beam_group(*linked);
        if (peers.empty() || group_owner(peers, *linked)) continue;
        mutate_link_objects(create(peers.front()), beam);
    }
    return beam;
}

loia::Optional<PropertyValue> get_authored(const Score &score, const AuthoredTarget &target, Pid pid) {
    LayoutReadBarrier barrier;
    if (pid < Pid::SUBTYPE || pid >= Pid::END) return loia::nullopt;
    if (auto *child = loia::get_if<ChildOverride>(&target)) {
        if (const auto *owner = const_child_owner(score, *child)) return child_override(*owner, child->key, pid);
    } else if (auto *range = loia::get_if<MMRestDecorationTarget>(&target)) {
        const auto *record = const_range_record(score, *range);
        if (!record) return loia::nullopt;
        if (range->slot == MMRestDecorationSlot::Rest) {
            if (auto *entry = record->authored.find({}, pid)) {
                if (entry->unit == AuthoredOverrideUnit::SPATIUM)
                    return PropertyValue(entry->value.value<PointF>() * score.style().spatium());
                return entry->value;
            }
        } else if (pid == Pid::SPACE) {
            const bool up = range->slot == MMRestDecorationSlot::SpacerUp;
            if (!up && record->fixed != (range->slot == MMRestDecorationSlot::SpacerFixed)) return loia::nullopt;
            const auto &gap = up ? record->up : record->down;
            if (gap) return PropertyValue(*gap);
        }
    } else if (const auto *item = const_decoration_item(score, target)) {
        auto value = item->get_property(pid);
        if (value.is_valid()) return value;
    }
    return loia::nullopt;
}

static bool change_authored(Score &score, const AuthoredTarget &target, Pid pid, const PropertyValue &value, PropertyFlags flags,
                            bool reset) {
    auto &master = *score.master_score();
    if (master.read_only()) return false;
    auto *session = master.mutation_session();
    const auto apply = [&] { return session->mutate_authored(score, target, pid, value, flags, reset); };
    if (session->is_active()) return apply();
    ScopedTransaction transaction(master);
    session->begin();
    if (!apply() || session->reject_after(RollbackPoint::AUTHORED) || !session->prepare_commit() || !session->commit_prepared())
        return false;
    transaction.commit();
    return true;
}

bool set_authored(Score &score, const AuthoredTarget &target, Pid pid, const PropertyValue &value, PropertyFlags flags) {
    return change_authored(score, target, pid, value, flags, false);
}

bool reset_authored(Score &score, const AuthoredTarget &target, Pid pid) {
    return change_authored(score, target, pid, {}, PropertyFlags::NOSTYLE, true);
}

loia::Vec<AuthoredTarget> enumerate_authored(Score &score) {
    LayoutReadBarrier barrier;
    loia::Vec<AuthoredTarget> result;
    loia::HashSet<EngravingItem *> seen;
    auto collect = [&](auto &&self, EngravingItem *item) -> void {
        if (!item || !seen.insert(item).second || !source_object(*item)) return;
        if (const auto *table = authored_override_table(item)) {
            AuthoredChildKey previous;
            for (const auto &entry : table->entries()) {
                if (entry.child != previous) result.push_back(ChildOverride{item->source_handle(), entry.child});
                previous = entry.child;
            }
            for (const auto &carrier : table->carriers())
                if (!table->has_entries(carrier.child)) result.push_back(ChildOverride{item->source_handle(), carrier.child});
        }
        if (item->is_chord_rest()) self(self, to_chord_rest(item)->authored_beam());
        if (item->is_note())
            for (auto *spanner : to_note(item)->spanner_for()) self(self, spanner);
        for_each_owned_item_child(*item, [&](EngravingItem *child) { self(self, child); });
    };
    for (auto *spanner : score.spanner_list()) collect(collect, spanner);
    for (auto *staff : score.staves())
        for (auto *bracket : score.brackets(staff->idx()))
            if (bracket->bracket_type() != BracketType::NO_BRACKET)
                result.push_back(StaffBracket{staff->source_handle(), loia::u32(bracket->column())});
    for (auto *measure : score.measures_view()) {
        collect(collect, measure);
        const auto first = measure->source_handle();
        for (staff_idx_t i = 0; i < measure->mstaves().size(); ++i) {
            const auto &row = measure->mstaves()[i];
            using Label = MeasureDecorationSlot;
            if (row.measure_number() && !row.measure_number()->generated())
                result.push_back(MeasureDecoration{first, i, Label::MeasureNumber});
            if (row.mm_range_text() && !row.mm_range_text()->generated()) result.push_back(MeasureDecoration{first, i, Label::MMRestRange});
            if (row.vspacer_up()) result.push_back(MeasureDecoration{first, i, Label::SpacerUp});
            if (row.vspacer_down()) result.push_back(MeasureDecoration{first, i, Label::SpacerDown});
            for (const auto &record : row.decorations) {
                auto *end = score.resolve(record.last);
                if (!end || record.empty()) continue;
                auto last = end->source_handle();
                using Slot = MMRestDecorationSlot;
                if (!record.authored.entries().empty() || !record.authored.carriers().empty() || !record.children.empty())
                    result.push_back(MMRestDecorationTarget{first, last, i, Slot::Rest});
                if (record.up) result.push_back(MMRestDecorationTarget{first, last, i, Slot::SpacerUp});
                if (record.down)
                    result.push_back(MMRestDecorationTarget{first, last, i, record.fixed ? Slot::SpacerFixed : Slot::SpacerDown});
            }
        }
        if (score.system_dividers().empty() || !starts_system(*measure)) continue;
        const auto idx = source_system_index(*measure);
        if (score.system_divider(idx, SystemDividerType::LEFT))
            result.push_back(SystemDecoration{first, SystemDecorationSlot::DividerLeft});
        if (score.system_divider(idx, SystemDividerType::RIGHT))
            result.push_back(SystemDecoration{first, SystemDecorationSlot::DividerRight});
    }
    return result;
}

loia::Optional<AuthoredTarget> rendered_target(Score &score, SourceHandle owner, AuthoredChildKey key, loia::u64 revision,
                                               loia::u64 layout_generation) {
    const auto &state = score.layout_data_store()->layout_state;
    if (state.dirty || revision != score.master_score()->source_revision() || layout_generation != state.whole_count + state.range_count)
        return loia::nullopt;
    ChildOverride target{owner, key};
    auto *item = child_owner(score, target, false);
    if (item && item->is_spanner() && key.ordinal >= to_spanner(item)->nsegments()) return loia::nullopt;
    if (item && valid_child_key(*item, key)) return AuthoredTarget{target};
    if (key.role == AuthoredChildRole::BEAM_FRAGMENT && !key.subordinal && key.direction <= 1) {
        auto *member = resolve_source(score, owner);
        if (member && member->is_chord_rest() && key.ordinal < beam_fragment_bound(compute_beam_group(*to_chord_rest(member))))
            return AuthoredTarget{target};
    }
    return loia::nullopt;
}

} // namespace engrave::score
