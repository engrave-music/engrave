// SPDX-License-Identifier: GPL-3.0-only
module engrave;

import loia;
import engrave.api.internal;

namespace engrave {

loia::Vec<TypeInfo> Engine::describe() const {
    DocAccess::engine_state(*this).check_thread();
    return api::describe_all();
}

Result<TypeInfo> Engine::describe(loia::StrView type) const {
    DocAccess::engine_state(*this).check_thread();
    return api::describe_type(type);
}

loia::Vec<StyleInfo> Engine::describe_styles() const {
    DocAccess::engine_state(*this).check_thread();
    return api::describe_styles();
}

} // namespace engrave
