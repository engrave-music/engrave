module engrave.score.dom:impl_chordbracket;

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

namespace engrave::score {
static const ElementStyle chord_bracket_style = ElementStyle::of(StyledProperty{Sid::CHORD_BRACKET_HOOK_LEN, Pid::BRACKET_HOOK_LEN});

ChordBracket::ChordBracket(DummyParentOr<Chord> parent) : Arpeggio(parent, ElementType::CHORD_BRACKET) {
    set_arpeggio_type(ArpeggioType::BRACKET);

    init_element_style(&::engrave::score::chord_bracket_style);
}

ChordBracket::ChordBracket(const ChordBracket &cb)
    : Arpeggio(ElementType::CHORD_BRACKET, cb), hook_length_(cb.hook_length_), hook_pos_(cb.hook_pos_), right_side_(cb.right_side_) {}

PropertyValue ChordBracket::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BRACKET_HOOK_LEN: return hook_length_;
        case Pid::BRACKET_HOOK_POS: return hook_pos_;
        case Pid::BRACKET_RIGHT_SIDE: return right_side_;
        default: break;
    }
    return Arpeggio::get_property_impl(property_id);
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool ChordBracket::set_property_impl(Pid property_id, const PropertyValue &val) {
    before_write();
    switch (property_id) {
        case Pid::BRACKET_HOOK_LEN: hook_length_ = val.value<Spatium>(); break;
        case Pid::BRACKET_HOOK_POS: hook_pos_ = val.value<DirectionV>(); break;
        case Pid::BRACKET_RIGHT_SIDE: right_side_ = val.to_bool(); break;
        default:
            if (!Arpeggio::set_property_impl(property_id, val)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue ChordBracket::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::BRACKET_HOOK_LEN: return style().style_s(Sid::CHORD_BRACKET_HOOK_LEN);
        case Pid::BRACKET_HOOK_POS: return DirectionV::AUTO; // Both
        case Pid::BRACKET_RIGHT_SIDE: return false;
        default: break;
    }
    return Arpeggio::property_default_impl(property_id);
}

void ChordBracket::reset_impl() {
    before_write();
    reset_property(Pid::BRACKET_HOOK_LEN);
    reset_property(Pid::BRACKET_HOOK_POS);
    reset_property(Pid::BRACKET_RIGHT_SIDE);

    Arpeggio::reset_impl();
}
} // namespace engrave::score
