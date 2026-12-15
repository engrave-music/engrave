module;
#include <loia/macros/assert.h>

module engrave.io.mscx;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :write_internal;

extern "C++" {
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

using namespace engrave::score;
using namespace engrave::score::write;

void MeasureWrite::write_measure(const Measure *measure, XmlWriter &xml, WriteContext &ctx, staff_idx_t staff, bool write_system_elements,
                                 bool force_time_sig) {
    if (xml.has_error()) return;
    if (MScore::debug_mode) {
        const int mno = measure->measure_number() + 1;
        xml.comment(engrave::base::text_ops::arg("Measure %1", mno));
    }
    if (measure->ticks() != measure->timesig()) {
        // this is an irregular measure
        xml.start_element(measure, {{"len", measure->ticks().to_string()}});
    } else {
        xml.start_element(measure);
    }

    ctx.set_cur_tick(measure->tick());
    ctx.set_cur_track(staff * ::engrave::score::voices);

    if (write_system_elements) {
        TWrite::write_item_eid(measure, xml);

        if (measure->repeat_start()) {
            xml.tag("startRepeat");
        }
        if (measure->repeat_end()) {
            xml.tag("endRepeat", measure->repeat_count());
        }
        TWrite::write_property(measure, xml, Pid::EXCLUDE_FROM_NUMBERING);
        TWrite::write_property(measure, xml, Pid::BREAK_MMR);
        TWrite::write_property(measure, xml, Pid::USER_STRETCH);
        TWrite::write_property(measure, xml, Pid::MEASURE_NUMBER_OFFSET);
        TWrite::write_property(measure, xml, Pid::MEASURE_NUMBER_MODE);
    }
    const MStaff &mstaff = measure->mstaves()[staff];
    if (mstaff.measure_number() && !mstaff.measure_number()->generated()) {
        TWrite::write(mstaff.measure_number(), xml, ctx);
    }

    if (mstaff.mm_range_text() && !mstaff.mm_range_text()->generated()) {
        TWrite::write(mstaff.mm_range_text(), xml, ctx);
    }

    if (!ctx.omits(Feature470Id::MMREST_DECORATION))
        for (const auto &record : mstaff.decorations) TWrite::write_decoration(*measure, record, xml, ctx);
    if (mstaff.vspacer_up()) {
        xml.tag("vspacerUp", mstaff.vspacer_up()->gap().val());
    }
    if (mstaff.vspacer_down()) {
        if (mstaff.vspacer_down()->spacer_type() == SpacerType::FIXED) {
            xml.tag("vspacerFixed", mstaff.vspacer_down()->gap().val());
        } else {
            xml.tag("vspacerDown", mstaff.vspacer_down()->gap().val());
        }
    }
    if (!mstaff.visible()) {
        xml.tag("visible", mstaff.visible());
    }
    if (mstaff.stemless()) {
        xml.tag("stemless", mstaff.stemless());
    }
    if (mstaff.hide_if_empty() != AutoOnOff::AUTO) {
        xml.tag("hideIfEmpty", TConv::to_xml(mstaff.hide_if_empty()));
    }
    if (mstaff.measure_repeat_count()) {
        xml.tag("measureRepeatCount", mstaff.measure_repeat_count());
    }

    track_idx_t strack = staff * ::engrave::score::voices;
    track_idx_t etrack = strack + ::engrave::score::voices;
    for (const EngravingItem *e : measure->el()) {
        if (xml.has_error()) return;
        if (e->generated()) {
            continue;
        }

        bool write_system = write_system_elements;
        if (e->system_flag()) {
            ElementType et = e->type();
            if ((et == ElementType::REHEARSAL_MARK) || (et == ElementType::SYSTEM_TEXT) || (et == ElementType::TRIPLET_FEEL) ||
                (et == ElementType::PLAYTECH_ANNOTATION) || (et == ElementType::JUMP) || (et == ElementType::MARKER) ||
                (et == ElementType::TEMPO_TEXT) || is_system_text_line(e)) {
                write_system = (e->staff_idx() == staff); // always show these on appropriate staves
            }
        }

        if (e->staff_idx() != staff) {
            if (!e->system_flag() || (e->system_flag() && !write_system)) {
                continue;
            }
        }

        TWrite::write_item(e, xml, ctx);
    }
    if (xml.has_error()) return;
    LOIA_DEBUG_ASSERT(measure->first());
    LOIA_DEBUG_ASSERT(measure->last());
    if (measure->first() && measure->last()) {
        TWrite::write_segments(xml, ctx, strack, etrack, segments_to_write(measure), write_system_elements, force_time_sig);
    }

    xml.end_element();
}

loia::Vec<Segment *> MeasureWrite::segments_to_write(const Measure *measure) {
    loia::Vec<Segment *> segments;
    for (Segment *segment = measure->first(); segment; segment = segment->next()) segments.push_back(segment);
    return segments;
}
} // extern "C++"
