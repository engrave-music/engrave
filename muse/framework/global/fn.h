// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <base/fn.h>

namespace muse {

using base::FnRef;
using base::nontype;
using base::NontypeT;

template <auto V>
using nontype_t = base::NontypeT<V>;

namespace detail {

using base::detail::invoke_r_or_void;
using base::detail::is_fn_ref_v;
using base::detail::NullableCallable;
using base::detail::valid_callable_return;

} // namespace detail

} // namespace muse
