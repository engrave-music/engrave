/* SPDX-License-Identifier: GPL-3.0-only */
#include <loia/array.h>
#include <loia/box.h>
#include <loia/hash_map.h>
#include <loia/optional.h>

#include "dom/chord.h"
#include "dom/dummyparent.h"
#include "dom/score.h"
#include "dom/segment.h"
#include "infrastructure/domchildren.h"
#include "rendering/score/layoutcontext.h"

using namespace mu::engraving;
using namespace mu::engraving::rendering::score;

struct LayoutContext::GraceGroups {
    using Groups = loia::Array<loia::Optional<loia::Box<GraceNotesGroup>>, 2>;
    loia::HashMap<const Chord *, Groups> chords;
};

LayoutContext::LayoutContext(Score *score) : score_(score), configuration_(this), dom_(this) {
    if (score) {
        state_.set_first_system_indent(score->style().style_b(Sid::ENABLE_INDENTATION_ON_FIRST_SYSTEM));
    }
}

LayoutContext::~LayoutContext() {
    if (grace_groups_) {
        clear_grace_attachments(score_);
    }
}

GraceNotesGroup &LayoutContext::update_grace_group(Chord *chord, bool after) {
    if (!grace_groups_) {
        grace_groups_ = loia::make_box<GraceGroups>();
    }
    auto &group = (*grace_groups_)->chords[chord][after ? 1 : 0];
    if (!group) {
        group = loia::make_box<GraceNotesGroup>(chord);
    }
    const auto notes = after ? chord->grace_notes_after() : chord->grace_notes_before();
    (*group)->clear();
    for (Chord *grace : notes) {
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

void LayoutContext::clear_grace_attachments(EngravingObject *object) const {
    if (!object) {
        return;
    }
    if (object->is_segment()) {
        Segment *segment = to_segment(object);
        for (track_idx_t track = 0; track < segment->pre_appended_items().size(); ++track) {
            EngravingItem *item = segment->pre_appended_item(track);
            if (!item || !item->is_grace_notes_group()) {
                continue;
            }
            const GraceNotesGroup *group = to_grace_notes_group(item);
            if (grace_group(group->parent(), false) == group || grace_group(group->parent(), true) == group) {
                segment->clear_pre_appended(track);
            }
        }
    }
    if (object->is_score()) {
        Score *sc = to_score(object);
        for (MeasureBase *mb = sc->first(); mb; mb = mb->next()) {
            if (mb->parent() != sc) clear_grace_attachments(mb);
        }
        for (EngravingObject *child : sc->owned_children()) {
            clear_grace_attachments(child);
        }
        return;
    }
    if (object->is_type(ElementType::DUMMY)) {
        for (EngravingObject *child : static_cast<DummyParent *>(object)->owned()) {
            clear_grace_attachments(child);
        }
        return;
    }
    if (object->is_engraving_item()) {
        auto *item = to_engraving_item(object);
        if (item->has_layout_data()) {
            for_each_layout_payload_child(*item, *item->ldata(), [&](EngravingItem *child) {
                if (child) clear_grace_attachments(child);
            });
        }
        for_each_owned_item_child(*item, [&](EngravingItem *child) {
            if (child) clear_grace_attachments(child);
        });
    }
}
