module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

/* SPDX-License-Identifier: GPL-3.0-only */

using namespace engrave::score;
using namespace engrave::score::rendering::score;

struct LayoutContext::GraceGroups {
    using Groups = loia::Array<loia::Optional<loia::Box<GraceNotesGroup>>, 2>;
    loia::HashMap<const Chord *, Groups> chords;
};

LayoutContext::LayoutContext(const Score &score, LayoutDataStore &store) : score_(score), store_(store), configuration_(this), dom_(this) {
    if (!is_valid()) loia::panic("layout context/store mismatch");
    state_.set_first_system_indent(score.style().style_b(Sid::ENABLE_INDENTATION_ON_FIRST_SYSTEM));
}

LayoutContext::~LayoutContext() {
    if (grace_groups_) {
        clear_grace_attachments(&score_);
    }
}

GraceNotesGroup &LayoutContext::update_grace_group(const Chord *chord, bool after) {
    if (!grace_groups_) {
        grace_groups_ = loia::make_box<GraceGroups>();
    }
    auto &group = (*grace_groups_)->chords[chord][after ? 1 : 0];
    if (!group) {
        group = loia::make_box<GraceNotesGroup>(chord);
    }
    const auto notes = after ? chord->grace_notes_after() : chord->grace_notes_before();
    (*group)->clear();
    for (auto *grace : notes) {
        (*group)->push_back(grace);
    }
    return **group;
}

const GraceNotesGroup *LayoutContext::grace_group(const Chord *chord, bool after) const {
    if (!grace_groups_) {
        return nullptr;
    }
    const auto it = (*grace_groups_)->chords.find(chord);
    if (it == (*grace_groups_)->chords.end()) {
        return nullptr;
    }
    const auto &group = it->second[after ? 1 : 0];
    return group ? group->get() : nullptr;
}

void LayoutContext::clear_grace_attachments(const EngravingObject *object) const {
    if (!object) {
        return;
    }
    if (object->is_segment()) {
        const Segment *segment = to_segment(object);
        for (track_idx_t track = 0; track < segment->pre_appended_items().size(); ++track) {
            const GraceNotesGroup *group = segment->pre_appended_item(track);
            if (!group) {
                continue;
            }
            if (grace_group(group->parent(), false) == group || grace_group(group->parent(), true) == group) {
                mut_ldata(segment)->clear_pre_appended(track);
            }
        }
    }
    if (object->is_score()) {
        const Score *sc = to_score(object);
        for (auto *mb : sc->measure_bases_view()) {
            if (mb->parent() != sc) clear_grace_attachments(mb);
        }
        for (const EngravingObject *child : sc->owned_children()) {
            clear_grace_attachments(child);
        }
        return;
    }
    if (object->is_type(ElementType::DUMMY)) {
        for (const EngravingObject *child : static_cast<const DummyParent *>(object)->owned()) {
            clear_grace_attachments(child);
        }
        return;
    }
    if (object->is_engraving_item()) {
        auto *item = to_engraving_item(object);
        if (item->has_layout_data()) {
            for_each_layout_payload_child(*item, *item->ldata(), [&](const EngravingItem *child) {
                if (child) clear_grace_attachments(child);
            });
        }
        for_each_owned_item_child(*item, [&](const EngravingItem *child) {
            if (child) clear_grace_attachments(child);
        });
    }
}
