// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <base/fn.h>

namespace muse {

using base::FnRef;
using base::nontype;
using base::NontypeT;

template <auto V>
using nontype_t = base::NontypeT<V>;

} // namespace muse
