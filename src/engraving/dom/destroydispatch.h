/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

namespace mu::engraving {
struct EngravingObject;

struct DestroyDispatch {
    static void destroy(EngravingObject *o) noexcept;

private:
    struct Impl;
};
} // namespace mu::engraving
