#pragma once

#include <base/fn.h>

namespace engrave {

using base::FnRef;
using base::nontype;
using base::NontypeT;

template <auto V>
using nontype_t = base::NontypeT<V>;

} // namespace engrave
