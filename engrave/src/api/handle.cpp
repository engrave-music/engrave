#include <engrave/handle.h>

#include "engraving/infrastructure/eid.h"

namespace engrave {

base::String to_string(const ElementId &id) { return base::String(mu::engraving::EID::from_parts(id.hi, id.lo).to_std_string()); }

base::Optional<ElementId> element_id_from_string(base::StrView text) {
    const mu::engraving::EID eid = mu::engraving::EID::from_std_string(text);
    if (!eid.is_valid()) return base::nullopt;
    return ElementId{eid.first(), eid.second()};
}

} // namespace engrave
