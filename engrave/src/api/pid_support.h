#pragma once

#include <base/optional.h>
#include <base/str_view.h>
#include <base/vec.h>

#include "engraving/dom/property.h"

namespace engrave::api {

// The catalogue's name of a property: its xml name, or its Pid name when the xml
// name is empty or already claimed by another Pid (see tools/gen_pid_support.py).
base::StrView name_of(mu::engraving::Pid pid);

// The inverse; Pid::END for a name the catalogue does not know.
mu::engraving::Pid pid_of(base::StrView name);

// Whether the catalogue lists this element type.
bool has_type(base::StrView type);

// The properties of an element type, in the catalogue's order (sorted by name).
// Empty for a type the catalogue does not list.
base::Vec<mu::engraving::Pid> pids_of(base::StrView type);

// Whether an edit may set the property on an element of the type (its MSCX type
// name); nothing when the catalogue does not list it for the type.
base::Optional<bool> settable(base::StrView type, mu::engraving::Pid pid);

} // namespace engrave::api
