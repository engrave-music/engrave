module engrave.score.dom:impl_partialtie;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :slurs;

namespace engrave::score {
PartialTie::PartialTie(DummyParentOr<Note> parent) : Tie(ElementType::PARTIAL_TIE, parent) {}

PartialTie::PartialTie(const PartialTie &pt)
    : Tie(ElementType::PARTIAL_TIE, pt), partial_spanner_direction_value(pt.partial_spanner_direction_value) {}

engrave::score::PropertyValue engrave::score::PartialTie::get_property_impl(Pid property_id) const {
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
    before_write();
    switch (property_id) {
        case Pid::PARTIAL_SPANNER_DIRECTION: set_partial_spanner_direction(v.value<PartialSpannerDirection>()); break;
        default: return Tie::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

void PartialTie::set_start_note_impl(Note *note) {
    before_write();
    set_partial_spanner_direction(PartialSpannerDirection::OUTGOING);
    Tie::set_start_note_impl(note);
    Tie::set_end_note_impl(nullptr);
}

void PartialTie::set_end_note_impl(Note *note) {
    before_write();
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
} // namespace engrave::score
