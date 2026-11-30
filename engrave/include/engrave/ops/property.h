#pragma once

#include <tuple>

#include <base/optional.h>
#include <base/string.h>

#include <engrave/handle.h>
#include <engrave/value.h>

namespace engrave {

// Sets one property of an element. property is the catalogue's name
// (PropInfo::name) and must be settable on the element's type; value must have
// the property's kind. Propagation to linked copies depends on the property and
// link state; a styled property stops following its style.
struct SetProperty {
    Ref target;
    base::String property;
    Value value;
};

// Returns a property to its default: the style's value for a styled property,
// which then follows the style again.
struct ResetProperty {
    Ref target;
    base::String property;
};

// Sets a style of the master score or of one excerpt. style is the style's
// name (StyleInfo::name) and value must have its kind.
struct SetStyle {
    base::Optional<ScoreSel> score; // unset inherits the batch scope, or the master for an unscoped batch
    base::String style;
    Value value;
};

using PropertyOps = std::tuple<SetProperty, ResetProperty, SetStyle>;

} // namespace engrave
