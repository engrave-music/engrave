module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score::rendering::score {
const EngravingItem::LayoutData &empty_layout_data(ElementType type) {
    return LayoutDataTypes::dispatch(type, []<typename Data>() -> const EngravingItem::LayoutData & {
        static const Data empty;
        return empty;
    });
}
} // namespace engrave::score::rendering::score
