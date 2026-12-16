module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;

namespace engrave::score {

bool source_object(const EngravingObject &item) {
    // Output remains outside membership even when it is parented to source.
    for (const EngravingObject *node = &item; node; node = node->ownership_parent()) {
        if (node->is_layout_owned()) return false;
        if (node->is_bracket_item()) return to_bracket_item(node)->bracket_type() != BracketType::NO_BRACKET;
        if ((node->is_measure_number() || node->is_mm_rest_range()) && to_engraving_item(node)->generated()) return false;
        switch (node->type()) {
            case ElementType::SYSTEM:
            case ElementType::PAGE:
            case ElementType::INSTRUMENT_NAME:
            case ElementType::FIGURED_BASS_ITEM:
            case ElementType::PARENTHESIS:
            case ElementType::ROOT_ITEM:
            case ElementType::DUMMY: return false;
            default: break;
        }
        if (node->is_segment()) {
            auto *owner = node->ownership_parent();
            if (!owner || !owner->is_measure()) return false;
        }
        if (node->is_measure() && to_measure(node)->is_mm_rest()) return false;
        if (node->is_engraving_item() && to_engraving_item(node)->is_layout_copy()) return false;
    }
    return true;
}

static EIDRegister *active_register(EngravingObject &owner) {
    Score *score = owner.score();
    if (!score || !Score::is_alive(score)) return nullptr;
    MasterScore *master = score->master_score();
    if (!master || !Score::is_alive(master)) return nullptr;
    auto *registry = master->eid_register();
    return registry->membership_ready() ? registry : nullptr;
}

// Copies and imports sometimes initialize owned fields directly. Adoption of a
// newly inserted subtree enrolls those actual fields.
static void set_subtree_live(EIDRegister &registry, EngravingObject &item, bool live, bool detaching_score = false);

static Part &as_part(EngravingObject &item) {
    if (item.is_shared_part()) return *to_shared_part(&item);
    return *to_part(&item);
}

template <typename Function>
static void for_each_source_child(EngravingObject &item, const Function &adopt, bool live) {
    if (item.is_score()) {
        auto &score = *to_score(&item);
        for (auto *part : score.parts()) adopt(part);
        for (staff_idx_t i = 0; i < score.nstaves(); ++i)
            for (auto *bracket : score.brackets(i)) adopt(bracket);
        for (auto *spanner : score.spanner_list()) adopt(spanner);
        for (auto *base : score.measure_bases_view()) adopt(base);
        return;
    }
    if (item.is_part() || item.is_shared_part()) {
        // Part copies briefly retain borrowed staff references before the clone
        // builder replaces them. Those references are not ownership transfers.
        for (auto *staff : as_part(item).staves())
            if (staff->part() == &item) adopt(staff);
        return;
    }
    if (item.is_measure_base()) {
        for_each_owned_item_child(*to_engraving_item(&item), adopt);
        if (item.is_measure()) {
            for (auto *segment : to_measure(&item)->segments_view()) {
                for (auto *element : segment->elist()) {
                    if (!element || !element->is_chord_rest()) continue;
                    for (auto *tuplet = to_chord_rest(element)->tuplet(); tuplet; tuplet = tuplet->tuplet()) adopt(tuplet);
                }
            }
        }
        return;
    }
    if (item.is_segment()) {
        for_each_owned_item_child(*to_engraving_item(&item), adopt);
        return;
    }
    if (item.is_chord_rest()) {
        auto &rest = *to_chord_rest(&item);
        for_each_owned_item_child(rest, adopt);
        if (auto *measure = rest.measure(); live && measure) {
            for (auto *tuplet = rest.tuplet(); tuplet; tuplet = tuplet->tuplet()) source_child_added(*measure, tuplet);
        }
        if (live && rest.authored_beam()) source_child_added(*rest.score(), rest.authored_beam());
        return;
    }
    if (item.is_note()) {
        auto &note = *to_note(&item);
        for_each_owned_item_child(note, adopt);
        if (auto *tie = note.tie_back(); tie && tie->is_partial_tie() && !tie->start_element()) adopt(tie);
        for (auto *spanner : note.spanner_for())
            if (spanner->anchor() == Spanner::Anchor::NOTE) adopt(spanner);
        return;
    }
    if (item.is_tuplet() || item.is_beam() || item.is_spanner()) return;
    // Remaining composites (e.g. fret-diagram harmonies and symbol leaves) have
    // an explicit child enumeration. This is scoped to the inserted subtree.
    if (item.is_engraving_item()) {
        item.scan_elements([&](const EngravingItem *child) {
            if (child == &item || !source_object(*child)) return;
            auto *owner = child->ownership_parent();
            if (!owner) return;
            for (auto *ancestor = owner; ancestor; ancestor = ancestor->ownership_parent()) {
                if (ancestor == &item) {
                    if (EngravingItem *mut = child->score() ? child->score()->resolve(ItemId{child->dom_id()}) : nullptr) adopt(mut);
                    break;
                }
            }
        });
    }
}

static void set_subtree_live(EIDRegister &registry, EngravingObject &item, bool live, bool detaching_score) {
    detaching_score |= !live && item.is_score();
    if (detaching_score && item.is_chord_rest()) {
        if (auto *beam = to_chord_rest(&item)->authored_beam()) registry.set_live(*beam, false);
    }
    registry.set_live(item, live);
    for_each_source_child(
        item,
        [&](EngravingObject *child) {
            if (child && source_object(*child)) set_subtree_live(registry, *child, live, detaching_score);
        },
        live);
}

static void record_membership(EngravingObject &item) {
    if ((item.is_part() || item.is_shared_part()) && item.score() && Score::is_alive(item.score()))
        item.score()->record_layout_effect(layout_effect::structure | layout_effect::mmrest);
    if (item.is_clef() || item.is_time_sig() || item.is_key_sig() ||
        (item.is_segment() && (to_segment(&item)->segment_type() &
                               (SegmentType::TIME_SIG | SegmentType::KEY_SIG | SegmentType::CLEF | SegmentType::HEADER_CLEF))))
        record_timeline_write(item);
    if (item.is_jump() || item.is_marker() || item.is_volta() || item.is_layout_break()) record_repeat_write(item);
    if (item.is_measure() || item.is_score() || item.is_staff()) record_rhythm_write(item);
    if (item.is_segment() && to_segment(&item)->is_chord_rest_type()) record_rhythm_write(item);
}

void source_child_added(EngravingObject &owner, EngravingObject *item) {
    if (!item || item == &owner) return;
    if (item->score() && owner.score() && item->score()->master_score() != owner.score()->master_score()) return;
    record_membership(*item);
    auto *registry = active_register(owner);
    if (!registry || !source_object(owner)) return;
    if (source_object(*item)) set_subtree_live(*registry, *item, registry->live_item(registry->handle_of(&owner)) != nullptr);
}

void source_child_removed(EngravingObject &owner, EngravingObject *item) {
    if (!item) return;
    record_membership(*item);
    if (auto *registry = active_register(owner); registry && source_object(owner) && source_object(*item))
        set_subtree_live(*registry, *item, false);
}

void touch_source_subtree(EngravingObject &item) {
    if (item.is_segment() && source_object(item)) {
        auto *measure = to_segment(&item)->measure();
        measure->mutldata()->rendered.clear();
        measure->mutldata()->segment_output_invalid = true;
        measure->mutldata()->set_need_layout(true);
        measure->score()->invalidate_layout(measure->tick(), measure->end_tick());
    }
    auto *registry = active_register(item);
    if (!registry || !registry->tracking_ids()) return;
    registry->touch(item);
    if (item.is_chord_rest()) {
        if (auto *beam = to_chord_rest(&item)->authored_beam()) registry->touch(*beam);
    }
    for_each_source_child(
        item,
        [](EngravingObject *child) {
            if (child && source_object(*child)) touch_source_subtree(*child);
        },
        false);
}

bool source_attached(EngravingObject &item) {
    auto *registry = active_register(item);
    if (registry && registry->live_item(registry->handle_of(&item))) return true;
    auto *owner = item.ownership_parent();
    if (!owner || !source_object(*owner)) return false;
    bool found = false;
    for_each_source_child(*owner, [&](EngravingObject *child) { found |= child == &item; }, false);
    return found;
}

void source_collection_cleared(EngravingObject &owner, SourceCollection collection) {
    if (!active_register(owner)) return;
    if (collection == SourceCollection::STAVES) {
        for (auto *staff : as_part(owner).staves())
            if (staff->part() == &owner) source_child_removed(owner, staff);
    } else if (collection == SourceCollection::SEGMENTS) {
        for (auto *segment : to_measure(&owner)->segments_view()) source_child_removed(owner, segment);
    } else {
        for (auto *base : to_score(&owner)->measure_bases_view()) source_child_removed(owner, base);
    }
}

} // namespace engrave::score
