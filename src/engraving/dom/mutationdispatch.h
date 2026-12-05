/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include "../types/propertyvalue.h"
#include "../types/types.h"

namespace mu::engraving {
struct EngravingItem;
struct EngravingObject;
enum class Pid : short;
enum class PropertyFlags : char;

struct MutationDispatch {
    static void reset(EngravingObject &obj);
    static void change_property(EngravingObject &obj, Pid id, const PropertyValue &v, PropertyFlags ps);
    static void style_changed(EngravingObject &obj);
    static void reset_property(EngravingObject &obj, Pid id);

    static void spatium_changed(EngravingItem &item, double old_value, double new_value);
    static void local_spatium_changed(EngravingItem &item, double old_value, double new_value);
    static bool is_user_modified(const EngravingItem &item);
    static EngravingItem *linked_clone(EngravingItem &item);
    static void set_visible(EngravingItem &item, bool f);
    static void set_color(EngravingItem &item, const Color &c);

private:
    struct Impl;
};
} // namespace mu::engraving
