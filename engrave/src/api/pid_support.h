#pragma once

#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/vec.h>

#include "engraving/dom/property.h"

namespace engrave::api {

// The catalogue's name of a property: its xml name, or its Pid name when the xml
// name is empty or already claimed by another Pid (see tools/gen_pid_support.py).
loia::StrView name_of(mu::engraving::Pid pid);

// The inverse; Pid::END for a name the catalogue does not know.
mu::engraving::Pid pid_of(loia::StrView name);

// Whether the catalogue lists this element type.
bool has_type(loia::StrView type);

// The properties of an element type, in the catalogue's order (sorted by name).
// Empty for a type the catalogue does not list.
loia::Vec<mu::engraving::Pid> pids_of(loia::StrView type);

// Whether an edit may set the property on an element of the type (its MSCX type
// name); nothing when the catalogue does not list it for the type.
loia::Optional<bool> settable(loia::StrView type, mu::engraving::Pid pid);

} // namespace engrave::api
