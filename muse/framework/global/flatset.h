// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <amc/flatset.hpp>
#include <base/algo.h>

namespace muse {

template <class Key, class Compare = base::Less>
using FlatSet = amc::FlatSet<Key, Compare>;

} // namespace muse
