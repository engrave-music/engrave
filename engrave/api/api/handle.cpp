module engrave;

import engrave.engraving.types;
import engrave.engraving.dom;

namespace engrave {

loia::String to_string(const ElementId &id) { return engrave::score::EID::from_parts(id.hi, id.lo).to_string(); }

loia::Optional<ElementId> element_id_from_string(loia::StrView text) {
    const engrave::score::EID eid = engrave::score::EID::from_string(text);
    if (!eid.is_valid()) return loia::nullopt;
    return ElementId{eid.first(), eid.second()};
}

} // namespace engrave
