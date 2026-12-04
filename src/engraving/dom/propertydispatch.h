/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include "../style/sid.h"
#include "../types/propertyvalue.h"

namespace mu::engraving {
struct EngravingObject;
enum class Pid : short;

struct PropertyDispatch {
    static EngravingObject *property_delegate(const EngravingObject &obj, Pid id);
    static PropertyValue get_property(const EngravingObject &obj, Pid id);
    static bool set_property(EngravingObject &obj, Pid id, const PropertyValue &v);
    static PropertyValue property_default(const EngravingObject &obj, Pid id);
    static Sid get_property_style(const EngravingObject &obj, Pid id);

private:
    struct Impl;
};
} // namespace mu::engraving
