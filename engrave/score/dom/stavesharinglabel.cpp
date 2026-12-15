module engrave.engraving.dom:impl_stavesharinglabel;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :text;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

namespace engrave::score {
static const ElementStyle stave_sharing_label_element_style =
    ElementStyle::of(StyledProperty{Sid::STAVE_SHARING_LABEL_PLACEMENT, Pid::PLACEMENT},
                     StyledProperty{Sid::STAVE_SHARING_LABEL_MIN_DISTANCE, Pid::MIN_DISTANCE});

StaveSharingLabel::StaveSharingLabel(DummyParentOr<Segment> parent, TextStyleType tid)
    : StaffTextBase(ElementType::STAVE_SHARING_LABEL, parent, tid, ElementFlag::ON_STAFF) {
    init_element_style(&::engrave::score::stave_sharing_label_element_style);
}
} // namespace engrave::score
