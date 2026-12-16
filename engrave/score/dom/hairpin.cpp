module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;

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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace engrave::score {
//---------------------------------------------------------
//   hairpinStyle
//---------------------------------------------------------

static const ElementStyle hairpin_style = ElementStyle::of(
    StyledProperty{Sid::HAIRPIN_FONT_FACE, Pid::BEGIN_FONT_FACE}, StyledProperty{Sid::HAIRPIN_FONT_SIZE, Pid::BEGIN_FONT_SIZE},
    StyledProperty{Sid::HAIRPIN_FONT_STYLE, Pid::BEGIN_FONT_STYLE}, StyledProperty{Sid::HAIRPIN_TEXT, Pid::BEGIN_TEXT},
    StyledProperty{Sid::HAIRPIN_TEXT_ALIGN, Pid::BEGIN_TEXT_ALIGN}, StyledProperty{Sid::HAIRPIN_POSITION, Pid::BEGIN_TEXT_POSITION},
    StyledProperty{Sid::HAIRPIN_FONT_FACE, Pid::CONTINUE_FONT_FACE}, StyledProperty{Sid::HAIRPIN_FONT_SIZE, Pid::CONTINUE_FONT_SIZE},
    StyledProperty{Sid::HAIRPIN_FONT_STYLE, Pid::CONTINUE_FONT_STYLE}, StyledProperty{Sid::HAIRPIN_TEXT, Pid::CONTINUE_TEXT},
    StyledProperty{Sid::HAIRPIN_TEXT_ALIGN, Pid::CONTINUE_TEXT_ALIGN}, StyledProperty{Sid::HAIRPIN_POSITION, Pid::CONTINUE_TEXT_POSITION},
    StyledProperty{Sid::HAIRPIN_FONT_FACE, Pid::END_FONT_FACE}, StyledProperty{Sid::HAIRPIN_FONT_SIZE, Pid::END_FONT_SIZE},
    StyledProperty{Sid::HAIRPIN_FONT_STYLE, Pid::END_FONT_STYLE}, StyledProperty{Sid::HAIRPIN_TEXT_ALIGN, Pid::END_TEXT_ALIGN},
    StyledProperty{Sid::HAIRPIN_POSITION, Pid::END_TEXT_POSITION}, StyledProperty{Sid::HAIRPIN_LINE_WIDTH, Pid::LINE_WIDTH},
    StyledProperty{Sid::HAIRPIN_HEIGHT, Pid::HAIRPIN_HEIGHT}, StyledProperty{Sid::HAIRPIN_CONT_HEIGHT, Pid::HAIRPIN_CONT_HEIGHT},
    StyledProperty{Sid::HAIRPIN_LINE_STYLE, Pid::LINE_STYLE}, StyledProperty{Sid::HAIRPIN_LINE_DASH_LINE_LEN, Pid::DASH_LINE_LEN},
    StyledProperty{Sid::HAIRPIN_LINE_DASH_GAP_LEN, Pid::DASH_GAP_LEN},
    StyledProperty{Sid::HAIRPIN_FONT_SPATIUM_DEPENDENT, Pid::TEXT_SIZE_SPATIUM_DEPENDENT},
    StyledProperty{Sid::HAIRPIN_END_LINE_ARROW_HEIGHT, Pid::END_LINE_ARROW_HEIGHT},
    StyledProperty{Sid::HAIRPIN_END_LINE_ARROW_WIDTH, Pid::END_LINE_ARROW_WIDTH},
    StyledProperty{Sid::HAIRPIN_BEGIN_LINE_ARROW_HEIGHT, Pid::BEGIN_LINE_ARROW_HEIGHT},
    StyledProperty{Sid::HAIRPIN_BEGIN_LINE_ARROW_WIDTH, Pid::BEGIN_LINE_ARROW_WIDTH},
    StyledProperty{Sid::HAIRPIN_END_FILLED_ARROW_HEIGHT, Pid::END_FILLED_ARROW_HEIGHT},
    StyledProperty{Sid::HAIRPIN_END_FILLED_ARROW_WIDTH, Pid::END_FILLED_ARROW_WIDTH},
    StyledProperty{Sid::HAIRPIN_BEGIN_FILLED_ARROW_HEIGHT, Pid::BEGIN_FILLED_ARROW_HEIGHT},
    StyledProperty{Sid::HAIRPIN_BEGIN_FILLED_ARROW_WIDTH, Pid::BEGIN_FILLED_ARROW_WIDTH},
    StyledProperty{Sid::HAIRPIN_MUSICAL_SYMBOL_SIZE, Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::HAIRPIN_MUSICAL_SYMBOL_SIZE, Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::HAIRPIN_MUSICAL_SYMBOL_SIZE, Pid::END_TEXT_MUSIC_SYMBOLS_SIZE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE},
    StyledProperty{Sid::DUMMY_MUSICAL_SYMBOLS_SCALE, Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE});

SnapNode Hairpin::find_element_to_snap_before(PlacementV seg_placement, bool ignore_invisible) const {
    TextBase *start_dyn_or_expr = find_start_dynamic_or_expression(seg_placement, ignore_invisible);
    if (start_dyn_or_expr) {
        return SnapNode{start_dyn_or_expr};
    }

    Fraction start_tick = tick();

    loia::Vec<const Spanner *> candidates;
    if (auto *store = score()->layout_data_store())
        candidates = store->rendered_spanners(start_tick.ticks(), start_tick.ticks());
    else
        for (auto interval : score()->spanner_map().find_overlapping(start_tick.ticks(), start_tick.ticks()))
            candidates.push_back(interval.value);
    for (const auto *spanner : candidates) {
        bool is_valid_hairpin =
            spanner->is_hairpin() && !spanner->segments_empty() && spanner != this && (spanner->add_to_skyline() || !ignore_invisible);
        if (!is_valid_hairpin) {
            continue;
        }
        const Hairpin *preceding_hairpin = to_hairpin(spanner);
        bool ends_match = preceding_hairpin->track() == track() && preceding_hairpin->tick2() == start_tick &&
                          preceding_hairpin->place_above() == place_above() && preceding_hairpin->voice_assignment() == voice_assignment();
        if (ends_match && preceding_hairpin->snap_to_item_after()) {
            const loia::u32 back_idx = static_cast<loia::u32>(preceding_hairpin->text_line_segments().size() - 1);
            return SnapNode{preceding_hairpin, back_idx};
        }
    }

    return {};
}

SnapNode Hairpin::find_element_to_snap_after(PlacementV seg_placement, bool ignore_invisible, bool require_playable) const {
    // Note: we don't need to look for a hairpin after.
    // It is the next hairpin which looks for a hairpin before.
    TextBase *end_dyn_or_expr = find_end_dynamic_or_expression(seg_placement, ignore_invisible, require_playable);
    return end_dyn_or_expr ? SnapNode{end_dyn_or_expr} : SnapNode{};
}

TextBase *Hairpin::find_start_dynamic_or_expression(PlacementV seg_placement, bool ignore_invisible) const {
    Fraction ref_tick = tick();
    const Measure *measure = score()->tick2measure(ref_tick);
    if (!measure) {
        return nullptr;
    }

    loia::Vec<TextBase *> dynamics_and_expr;
    dynamics_and_expr.reserve(2);

    for (const Segment *segment = measure->rendered().last(); segment; segment = rendered_prev1(*segment)) {
        Fraction segment_tick = segment->tick();
        if (segment_tick > ref_tick) {
            continue;
        }
        if (segment_tick < ref_tick) {
            break;
        }
        for (EngravingItem *item : segment->effective_annotations()) {
            if (!item->is_dynamic() && !item->is_expression()) {
                continue;
            }
            if (ignore_invisible && !item->add_to_skyline()) {
                continue;
            }
            bool ends_match = item->track() == track() && item->placement() == seg_placement &&
                              item->get_property(Pid::VOICE_ASSIGNMENT) == get_property(Pid::VOICE_ASSIGNMENT);
            if (ends_match) {
                dynamics_and_expr.push_back(to_text_base(item));
            }
        }
        if (dynamics_and_expr.size() > 0) {
            break;
        }
    }

    if (dynamics_and_expr.size() == 0) {
        return nullptr;
    }

    if (dynamics_and_expr.size() > 1) {
        loia::sort(dynamics_and_expr.begin(), dynamics_and_expr.end(), [](TextBase *item1, TextBase *item2) noexcept {
            bool dynamic_before_expression = item1->is_dynamic() && item2->is_expression();
            bool one_is_anchor_to_previous = item1->is_dynamic() && to_dynamic(item1)->anchor_to_end_of_previous() && item2->is_dynamic() &&
                                             !to_dynamic(item2)->anchor_to_end_of_previous();
            return dynamic_before_expression || one_is_anchor_to_previous;
        });
    }

    return dynamics_and_expr.back();
}

TextBase *Hairpin::find_end_dynamic_or_expression(PlacementV placement_value, bool ignore_invisible, bool require_playable) const {
    Fraction ref_tick = tick2();
    const Measure *measure = score()->tick2measure(ref_tick - Fraction::eps());
    if (!measure) {
        return nullptr;
    }

    loia::Vec<TextBase *> dynamics_and_expr;
    dynamics_and_expr.reserve(2);

    for (const Segment *segment = is_layout_copy() ? measure->rendered().first() : static_cast<const Segment *>(measure->first()); segment;
         segment = is_layout_copy() ? rendered_next1(*segment) : static_cast<const Segment *>(segment->next1())) {
        Fraction segment_tick = segment->tick();
        if (segment_tick < ref_tick) {
            continue;
        }
        if (segment_tick > ref_tick) {
            break;
        }
        auto collect_item = [&](EngravingItem *item) {
            if (!item->is_dynamic() && !item->is_expression()) {
                return;
            }
            if (ignore_invisible && !item->add_to_skyline()) {
                return;
            }
            if (require_playable && (!item->is_dynamic() || !to_dynamic(item)->play_dynamic())) {
                return;
            }
            const auto placement = require_playable ? item->directed_placement() : item->placement();
            bool ends_match = item->track() == track() && placement == placement_value &&
                              item->get_property(Pid::VOICE_ASSIGNMENT) == get_property(Pid::VOICE_ASSIGNMENT);
            if (ends_match) {
                dynamics_and_expr.push_back(to_text_base(item));
            }
        };
        if (is_layout_copy()) {
            for (EngravingItem *item : segment->effective_annotations()) collect_item(item);
        } else {
            for (EngravingItem *item : segment->annotations()) collect_item(item);
        }
        if (dynamics_and_expr.size() > 0) {
            break;
        }
    }

    if (dynamics_and_expr.size() == 0) {
        return nullptr;
    }

    if (dynamics_and_expr.size() > 1) {
        loia::sort(dynamics_and_expr.begin(), dynamics_and_expr.end(), [](TextBase *item1, TextBase *item2) noexcept {
            bool dynamic_before_expression = item1->is_dynamic() && item2->is_expression();
            bool one_is_anchor_to_previous = item1->is_dynamic() && to_dynamic(item1)->anchor_to_end_of_previous() && item2->is_dynamic() &&
                                             !to_dynamic(item2)->anchor_to_end_of_previous();
            return dynamic_before_expression || one_is_anchor_to_previous;
        });
    }

    return dynamics_and_expr.front();
}

Sid Hairpin::get_property_style_impl(Pid pid) const {
    switch (pid) {
        case Pid::BEGIN_TEXT:
            switch (hairpin_type()) {
                default: return Sid::HAIRPIN_TEXT;
                case HairpinType::CRESC_LINE: return Sid::HAIRPIN_CRESC_TEXT;
                case HairpinType::DIM_LINE: return Sid::HAIRPIN_DECRESC_TEXT;
            }
            break;
        case Pid::CONTINUE_TEXT:
            switch (hairpin_type()) {
                default: return Sid::HAIRPIN_TEXT;
                case HairpinType::CRESC_LINE: return Sid::HAIRPIN_CRESC_CONT_TEXT;
                case HairpinType::DIM_LINE: return Sid::HAIRPIN_DECRESC_CONT_TEXT;
            }
            break;
        case Pid::LINE_STYLE: return is_line_type() ? Sid::HAIRPIN_LINE_LINE_STYLE : Sid::HAIRPIN_LINE_STYLE;
        case Pid::DASH_LINE_LEN: return is_line_type() ? Sid::HAIRPIN_LINE_DASH_LINE_LEN : Sid::HAIRPIN_DASH_LINE_LEN;
        case Pid::DASH_GAP_LEN: return is_line_type() ? Sid::HAIRPIN_LINE_DASH_GAP_LEN : Sid::HAIRPIN_DASH_GAP_LEN;
        case Pid::PLACEMENT: return Sid::HAIRPIN_PLACEMENT;
        default: break;
    }
    return TextLineBase::get_property_style_impl(pid);
}

//---------------------------------------------------------
//   Hairpin
//---------------------------------------------------------

Hairpin::Hairpin(DummyParentOr<EngravingItem> parent) : TextLineBase(ElementType::HAIRPIN, parent) {
    init_element_style(&::engrave::score::hairpin_style);

    reset_property(Pid::BEGIN_TEXT_PLACE);
    reset_property(Pid::END_TEXT_PLACE);
    reset_property(Pid::CONTINUE_TEXT_PLACE);
    reset_property(Pid::BEGIN_HOOK_HEIGHT);
    reset_property(Pid::END_HOOK_HEIGHT);
    reset_property(Pid::HAIRPIN_TYPE);
    reset_property(Pid::LINE_VISIBLE);

    hairpin_circled_tip_ = false;
    velo_change_ = 0;
    single_note_dynamics_ = true;
    velo_change_method_ = ChangeMethod::NORMAL;
}

static DynamicType hairpin_dynamic(const StyledText &text) {
    loia::String letters;
    for (const auto &run : text.runs()) {
        const auto letter = Dynamic::symbol_letter(run.symbol);
        if (!letter) return DynamicType::OTHER;
        letters.push_back(letter);
    }
    return TConv::from_xml(letters.view(), DynamicType::OTHER);
}

DynamicType Hairpin::dynamic_type_from() const {
    if (hairpin_type_ == HairpinType::CRESC_HAIRPIN && hairpin_circled_tip()) {
        return DynamicType::N;
    }

    return hairpin_dynamic(begin_content());
}

DynamicType Hairpin::dynamic_type_to() const {
    if (hairpin_type_ == HairpinType::DIM_HAIRPIN && hairpin_circled_tip()) {
        return DynamicType::N;
    }

    return hairpin_dynamic(end_content());
}

const Dynamic *Hairpin::dynamic_snapped_before() const {
    const TextLineBaseSegmentData *seg = front_text_line_segment();
    if (!seg) {
        return nullptr;
    }

    const SnapNode sb = seg->snapped_before;
    if (!sb.item || sb.is_segment() || !sb.item->is_dynamic()) {
        return nullptr;
    }

    return to_dynamic(sb.item);
}

const Dynamic *Hairpin::dynamic_snapped_after() const {
    const TextLineBaseSegmentData *seg = back_text_line_segment();
    if (!seg) {
        return nullptr;
    }

    const SnapNode sa = seg->snapped_after;
    if (!sa.item || sa.is_segment() || !sa.item->is_dynamic()) {
        return nullptr;
    }

    return to_dynamic(sa.item);
}

void Hairpin::set_hairpin_type(HairpinType val) {
    before_write();
    if (hairpin_type_ == val) {
        return;
    }
    hairpin_type_ = val;
    style_changed();
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Hairpin::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::HAIRPIN_CIRCLEDTIP: return hairpin_circled_tip_;
        case Pid::HAIRPIN_TYPE: return int(hairpin_type_);
        case Pid::VELO_CHANGE: return velo_change_;
        case Pid::HAIRPIN_HEIGHT: return hairpin_height_;
        case Pid::HAIRPIN_CONT_HEIGHT: return hairpin_cont_height_;
        case Pid::SINGLE_NOTE_DYNAMICS: return single_note_dynamics_;
        case Pid::VELO_CHANGE_METHOD: return velo_change_method_;
        case Pid::VOICE_ASSIGNMENT: return voice_assignment();
        case Pid::CENTER_BETWEEN_STAVES: return center_between_staves();
        case Pid::DIRECTION: return direction();
        case Pid::SNAP_BEFORE: return snap_to_item_before();
        case Pid::SNAP_AFTER: return snap_to_item_after();

        default: return TextLineBase::get_property_impl(id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Hairpin::set_property_impl(Pid id, const PropertyValue &v) {
    before_write();
    switch (id) {
        case Pid::HAIRPIN_CIRCLEDTIP: hairpin_circled_tip_ = v.to_bool(); break;
        case Pid::HAIRPIN_TYPE: set_hairpin_type(HairpinType(v.to_int())); break;
        case Pid::VELO_CHANGE: velo_change_ = v.to_int(); break;
        case Pid::HAIRPIN_HEIGHT: hairpin_height_ = v.value<Spatium>(); break;
        case Pid::HAIRPIN_CONT_HEIGHT: hairpin_cont_height_ = v.value<Spatium>(); break;
        case Pid::SINGLE_NOTE_DYNAMICS: single_note_dynamics_ = v.to_bool(); break;
        case Pid::VELO_CHANGE_METHOD: velo_change_method_ = v.value<ChangeMethod>(); break;
        case Pid::VOICE_ASSIGNMENT: set_voice_assignment(v.value<VoiceAssignment>()); break;
        case Pid::CENTER_BETWEEN_STAVES: set_center_between_staves(v.value<AutoOnOff>()); break;
        case Pid::DIRECTION: set_direction(v.value<DirectionV>()); break;
        case Pid::SNAP_BEFORE: set_snap_to_item_before(v.to_bool()); break;
        case Pid::SNAP_AFTER: set_snap_to_item_after(v.to_bool()); break;
        default: return TextLineBase::set_property_impl(id, v);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Hairpin::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::HAIRPIN_CIRCLEDTIP: return false;

        case Pid::VELO_CHANGE: return 0;

        case Pid::BEGIN_TEXT:
            if (hairpin_type_ == HairpinType::CRESC_LINE) {
                return style().style_v(Sid::HAIRPIN_CRESC_TEXT);
            }
            if (hairpin_type_ == HairpinType::DIM_LINE) {
                return style().style_v(Sid::HAIRPIN_DECRESC_TEXT);
            }
            return loia::String();

        case Pid::CONTINUE_TEXT:
            if (hairpin_type_ == HairpinType::CRESC_LINE) {
                return style().style_v(Sid::HAIRPIN_CRESC_CONT_TEXT);
            }
            if (hairpin_type_ == HairpinType::DIM_LINE) {
                return style().style_v(Sid::HAIRPIN_DECRESC_CONT_TEXT);
            }
            return loia::String();

        case Pid::END_TEXT: return loia::String();

        case Pid::BEGIN_TEXT_PLACE:
        case Pid::CONTINUE_TEXT_PLACE:
        case Pid::END_TEXT_PLACE: return TextPlace::LEFT;

        case Pid::BEGIN_TEXT_OFFSET:
        case Pid::CONTINUE_TEXT_OFFSET:
        case Pid::END_TEXT_OFFSET: return PropertyValue::from_value(PointF());

        case Pid::BEGIN_HOOK_TYPE:
        case Pid::END_HOOK_TYPE: return HookType::NONE;

        case Pid::BEGIN_HOOK_HEIGHT:
        case Pid::END_HOOK_HEIGHT: return 1.9_sp;

        case Pid::LINE_VISIBLE: return true;

        case Pid::HAIRPIN_TYPE: return int(HairpinType::CRESC_HAIRPIN);

        case Pid::SINGLE_NOTE_DYNAMICS: return true;

        case Pid::VELO_CHANGE_METHOD: return ChangeMethod::NORMAL;

        case Pid::PLACEMENT: return style().style_v(Sid::HAIRPIN_PLACEMENT);

        case Pid::VOICE_ASSIGNMENT: return VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;

        case Pid::CENTER_BETWEEN_STAVES: return AutoOnOff::AUTO;

        case Pid::DIRECTION: return DirectionV::AUTO;

        case Pid::SNAP_BEFORE: return true;
        case Pid::SNAP_AFTER: return true;

        case Pid::TEXT_STYLE: return TextStyleType::HAIRPIN;

        default: return TextLineBase::property_default_impl(id);
    }
}

PointF Hairpin::line_pos_impl(Grip grip, System **system) const {
    bool start = grip == Grip::START;

    const Segment *segment = start ? start_segment() : end_segment();
    if (!segment) {
        return PointF();
    }

    if (!start) {
        Fraction cur_tick = segment->tick();
        const Segment *prev_seg = rendered_prev1(*segment, SegmentType::END_BAR_LINE);
        if (prev_seg && prev_seg->tick() == cur_tick) {
            segment = prev_seg;
        }
    }

    *system = segment->measure()->system();
    double x = segment->x() + segment->measure()->x();
    if (!start) {
        x -= spatium();
    }

    return PointF(x, 0.0);
}

void Hairpin::reset_impl() {
    before_write();
    reset_property_linked(Pid::DIRECTION);
    reset_property_linked(Pid::CENTER_BETWEEN_STAVES);
    TextLineBase::reset_impl();
}
} // namespace engrave::score
