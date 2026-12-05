#include "partialtie.h"

#include "chord.h"
#include "measure.h"
#include "note.h"
#include "score.h"
#include "staff.h"

namespace mu::engraving {
PartialTie::PartialTie(DummyParentOr<Note> parent) : Tie(ElementType::PARTIAL_TIE, parent) {}

PartialTie::PartialTie(const PartialTie &pt)
    : Tie(ElementType::PARTIAL_TIE, pt), partial_spanner_direction_value(pt.partial_spanner_direction_value) {}

mu::engraving::PropertyValue mu::engraving::PartialTie::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: return partial_spanner_direction();
        default: return Tie::get_property_impl(property_id);
    }
}

PropertyValue PartialTie::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: return PartialSpannerDirection::OUTGOING;
        default: return Tie::property_default_impl(property_id);
    }
}

bool PartialTie::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: set_partial_spanner_direction(v.value<PartialSpannerDirection>()); break;
        default: return Tie::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

SlurTieSegment *PartialTie::new_slur_tie_segment_impl() {
    PartialTieSegment *seg = new PartialTieSegment(this);
    seg->set_track(track());
    return seg;
}

void PartialTie::set_start_note_impl(Note *note) {
    set_partial_spanner_direction(PartialSpannerDirection::OUTGOING);
    Tie::set_start_note_impl(note);
    Tie::set_end_note_impl(nullptr);
}

void PartialTie::set_end_note_impl(Note *note) {
    set_partial_spanner_direction(PartialSpannerDirection::INCOMING);
    Tie::set_start_note_impl(nullptr);
    Tie::set_end_note_impl(note);
    set_ownership_parent(note);
}

bool PartialTie::all_jump_points_inactive_impl() const {
    if (!is_outgoing()) {
        return false;
    }
    return Tie::all_jump_points_inactive_impl();
}

TieJumpPointList *PartialTie::tie_jump_points_impl() {
    if (!is_outgoing()) {
        return nullptr;
    }

    return Tie::tie_jump_points_impl();
}

const TieJumpPointList *PartialTie::tie_jump_points_impl() const {
    if (!is_outgoing()) {
        return nullptr;
    }

    return Tie::tie_jump_points_impl();
}

Note *PartialTie::start_note_impl() const {
    if (is_outgoing()) {
        return Tie::start_note_impl();
    }
    return start_tie() ? start_tie()->start_note() : nullptr;
}

PartialTieSegment::PartialTieSegment(PartialTie *sp) : TieSegment(ElementType::PARTIAL_TIE_SEGMENT, sp) {}

PartialTieSegment::PartialTieSegment(const PartialTieSegment &s) : TieSegment(ElementType::PARTIAL_TIE_SEGMENT, s) {}
} // namespace mu::engraving
