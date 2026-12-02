// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <amc/flatset.hpp>
#include <loia/algo.h>

namespace muse {

template <class Key, class Compare = loia::Less>
using FlatSet = amc::FlatSet<Key, Compare>;

} // namespace muse
