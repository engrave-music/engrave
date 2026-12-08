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
#include "dynamic.h"

#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/types.h>

#include "../types/typesconv.h"
#include "engraving/style/styletypes.h"
#include "expression.h"
#include "global/types/text_ops.h"
#include "hairpin.h"
#include "log.h"
#include "measure.h"
#include "score.h"
#include "segment.h"
#include "staff.h"
#include "system.h"

using namespace muse::draw;
using namespace mu::engraving;

namespace mu::engraving {
//    see: http://en.wikipedia.org/wiki/File:Dynamic's_Note_Velocity.svg

// variant with ligatures, works for both emmentaler and bravura:
const loia::Vec<Dyn> Dynamic::dyn_list = loia::Vec<Dyn>::of(
    // dynamic:
    Dyn{DynamicType::OTHER, -1, 0, true, ""},
    Dyn{DynamicType::PPPPPP, 1, 0, false,
        "<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</"
        "sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::PPPPP, 5, 0, false,
        "<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::PPPP, 10, 0, false, "<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::PPP, 16, 0, false, "<sym>dynamicPiano</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::PP, 33, 0, false, "<sym>dynamicPiano</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::P, 49, 0, false, "<sym>dynamicPiano</sym>"},

    Dyn{DynamicType::MP, 64, 0, false, "<sym>dynamicMezzo</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::MF, 80, 0, false, "<sym>dynamicMezzo</sym><sym>dynamicForte</sym>"},

    Dyn{DynamicType::F, 96, 0, false, "<sym>dynamicForte</sym>"},
    Dyn{DynamicType::FF, 112, 0, false, "<sym>dynamicForte</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::FFF, 126, 0, false, "<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::FFFF, 127, 0, false, "<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::FFFFF, 127, 0, false,
        "<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::FFFFFF, 127, 0, false,
        "<sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</"
        "sym><sym>dynamicForte</sym>"},

    Dyn{DynamicType::FP, 96, -47, true, "<sym>dynamicForte</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::PF, 49, 47, true, "<sym>dynamicPiano</sym><sym>dynamicForte</sym>"},

    Dyn{DynamicType::SF, 112, -18, true, "<sym>dynamicSforzando</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::SFZ, 112, -18, true, "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>"},
    Dyn{DynamicType::SFF, 126, -18, true, "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::SFFZ, 126, -18, true, "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>"},
    Dyn{DynamicType::SFFF, 127, -18, true,
        "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::SFFFZ, 127, -18, true,
        "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>"},
    Dyn{DynamicType::SFP, 112, -47, true, "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym>"},
    Dyn{DynamicType::SFPP, 112, -79, true,
        "<sym>dynamicSforzando</sym><sym>dynamicForte</sym><sym>dynamicPiano</sym><sym>dynamicPiano</sym>"},

    Dyn{DynamicType::RFZ, 112, -18, true, "<sym>dynamicRinforzando</sym><sym>dynamicForte</sym><sym>dynamicZ</sym>"},
    Dyn{DynamicType::RF, 112, -18, true, "<sym>dynamicRinforzando</sym><sym>dynamicForte</sym>"},
    Dyn{DynamicType::FZ, 112, -18, true, "<sym>dynamicForte</sym><sym>dynamicZ</sym>"},

    Dyn{DynamicType::M, 96, -16, true, "<sym>dynamicMezzo</sym>"}, Dyn{DynamicType::R, 112, -18, true, "<sym>dynamicRinforzando</sym>"},
    Dyn{DynamicType::S, 112, -18, true, "<sym>dynamicSforzando</sym>"}, Dyn{DynamicType::Z, 80, 0, true, "<sym>dynamicZ</sym>"},
    Dyn{DynamicType::N, 49, -48, true, "<sym>dynamicNiente</sym>"});

static const ElementStyle dynamics_style = ElementStyle::of(StyledProperty{Sid::DYNAMICS_MIN_DISTANCE, Pid::MIN_DISTANCE},
                                                            StyledProperty{Sid::AVOID_BAR_LINES, Pid::AVOID_BARLINES},
                                                            StyledProperty{Sid::CENTER_ON_NOTEHEAD, Pid::CENTER_ON_NOTEHEAD});

Dynamic::Dynamic(DummyParentOr<Segment> parent) : TextBase(ElementType::DYNAMIC, parent, TextStyleType::DYNAMICS, ElementFlag::ON_STAFF) {
    velocity_ = -1;
    dynamic_type_ = DynamicType::OTHER;
    change_in_velocity_ = 128;
    vel_change_speed_ = DynamicSpeed::NORMAL;
    init_element_style(&::mu::engraving::dynamics_style);
}

Dynamic::Dynamic(const Dynamic &d) : TextBase(d) {
    dynamic_type_ = d.dynamic_type_;
    velocity_ = d.velocity_;
    change_in_velocity_ = d.change_in_velocity_;
    vel_change_speed_ = d.vel_change_speed_;
    avoid_bar_lines_value = d.avoid_bar_lines_value;
    center_on_notehead_value = d.center_on_notehead_value;
    if (is_checkpoint_copy_active()) {
        play_dynamic_ = d.play_dynamic_;
        drag_offset_ = d.drag_offset_;
        left_drag_offset_ = d.left_drag_offset_;
        right_drag_offset_ = d.right_drag_offset_;
    }
}

int Dynamic::velocity() const { return velocity_ <= 0 ? ::mu::engraving::Dynamic::dyn_list[int(dynamic_type())].velocity : velocity_; }

int Dynamic::change_in_velocity() const {
    return change_in_velocity_ >= 128 ? ::mu::engraving::Dynamic::dyn_list[int(dynamic_type())].change_in_velocity : change_in_velocity_;
}

void Dynamic::set_change_in_velocity(int val) {
    if (::mu::engraving::Dynamic::dyn_list[int(dynamic_type())].change_in_velocity == val) {
        change_in_velocity_ = 128;
    } else {
        change_in_velocity_ = val;
    }
}

//    the time over which the velocity change occurs

Fraction Dynamic::velocity_change_length(BeatsPerSecond tempo) const {
    if (change_in_velocity() == 0) {
        return Fraction::from_ticks(0);
    }

    double ratio = tempo.val / Constants::default_tempo.val;
    double speed_mult;
    switch (vel_change_speed()) {
        case DynamicSpeed::SLOW: speed_mult = 1.3; break;
        case DynamicSpeed::FAST: speed_mult = 0.5; break;
        case DynamicSpeed::NORMAL:
        default: speed_mult = 0.8; break;
    }

    return Fraction::from_ticks(int(ratio * (speed_mult * double(Constants::division))));
}

bool Dynamic::is_velocity_change_available() const {
    switch (dynamic_type()) {
        case DynamicType::FP:
        case DynamicType::SF:
        case DynamicType::SFZ:
        case DynamicType::SFF:
        case DynamicType::SFFZ:
        case DynamicType::SFFF:
        case DynamicType::SFFFZ:
        case DynamicType::SFP:
        case DynamicType::SFPP:
        case DynamicType::RFZ:
        case DynamicType::RF:
        case DynamicType::FZ:
        case DynamicType::M:
        case DynamicType::R:
        case DynamicType::S: return true;
        default: return false;
    }
}

void Dynamic::set_dynamic_type(const loia::String &tag) {
    const auto dynamic_info = parse_dynamic_text(tag);

    if (dynamic_info.first == DynamicType::OTHER) {
        LOGD("setDynamicType: other <%s>", tag.c_str());
    }

    set_dynamic_type(dynamic_info.first);
    set_xml_text(dynamic_info.second);
}

loia::Pair<DynamicType, loia::String> Dynamic::parse_dynamic_text(const loia::String &tag) const {
    const loia::StrView text = tag.view();
    constexpr loia::StrView symbols = "fmnprsz";
    constexpr loia::StrView open = "<sym>";
    constexpr loia::StrView close = "</sym>";

    loia::usize line_end = 0;
    loia::Optional<loia::usize> last_close;
    for (loia::usize start = 0; start < text.size();) {
        if (start >= line_end) {
            line_end = text.find_first_of("\r\n", start).value_or(text.size());
            const loia::StrView line = text.substr(start, line_end - start);
            const auto last = line.rfind(close);
            last_close = last ? loia::Optional<loia::usize>(start + *last) : loia::nullopt;
            if (start == line_end) {
                ++start;
                continue;
            }
        }
        loia::usize end = start;
        while (last_close && end + open.size() <= *last_close && text.substr(end).starts_with(open)) {
            const auto close_pos = text.find(close, end + open.size());
            if (!close_pos) break;
            end = *close_pos + close.size();
        }
        if (end == start && symbols.contains(text[start]) &&
            (start == 0 || !muse::text_ops::is_word_char(static_cast<unsigned char>(text[start - 1])))) {
            end = text.find_first_not_of(symbols, start).value_or(text.size());
            if (end < text.size() && (text[end] == '>' || muse::text_ops::is_word_char(static_cast<unsigned char>(text[end])))) {
                start = end;
                continue;
            }
        }
        if (end == start) {
            ++start;
            continue;
        }

        const loia::StrView candidate = text.substr(start, end - start);
        for (loia::usize i = 0; i < dyn_list.size(); ++i) {
            if (TConv::to_xml(DynamicType(i)) == candidate || dyn_list[i].text == candidate) {
                const loia::StrView replacement(dyn_list[i].text);
                loia::String replaced;
                replaced.reserve(text.size() - (end - start) + replacement.size());
                replaced.append(text.substr(0, start));
                replaced.append(replacement);
                replaced.append(text.substr(end));
                return {DynamicType(i), loia::move(replaced)};
            }
        }
        start = end;
    }
    return {DynamicType::OTHER, tag};
}

loia::String Dynamic::dynamic_text(DynamicType t) { return muse::text_ops::from_utf8(::mu::engraving::Dynamic::dyn_list[int(t)].text); }

Expression *Dynamic::snapped_expression() const {
    const SnapNode sa = ldata()->snapped_after();
    return sa.item && !sa.is_segment() && sa.item->is_expression() ? to_expression(sa.item) : nullptr;
}

SnapNode Dynamic::find_snap_before_hairpin_across_system_break() const {
    /* Normally it is the hairpin which looks for a snappable dynamic. Except if this dynamic
     * is on the first beat of next system, in which case it needs to look back for a hairpin. */
    Segment *seg = segment();
    Measure *measure = seg ? seg->measure() : nullptr;
    System *system = measure ? measure->system() : nullptr;
    bool is_on_first_beat_of_system = system && system->first_measure() == measure && seg->rtick().is_zero();
    if (!is_on_first_beat_of_system) {
        return {};
    }

    Measure *prev_measure = measure->prev_measure();
    System *prev_system = prev_measure ? prev_measure->system() : nullptr;
    if (!prev_system) {
        return {};
    }

    for (const System::SpannerSegmentRef &ref : prev_system->segment_refs()) {
        if (!ref.spanner || !ref.spanner->is_hairpin()) {
            continue;
        }
        Hairpin *hp = to_hairpin(ref.spanner);
        const TextLineBaseSegmentData *hp_seg = hp->text_line_segment_at(ref.seg_idx);
        if (!hp_seg || hp_seg->track != track() || hp->tick2() != tick()) {
            continue;
        }
        if (hp->find_element_to_snap_after(hp_seg->placement).item == this) {
            return SnapNode{hp, ref.seg_idx};
        }
    }

    return {};
}

int Dynamic::dynamic_velocity(DynamicType t) { return ::mu::engraving::Dynamic::dyn_list[int(t)].velocity; }

void Dynamic::reset_impl() {
    reset_property_linked(Pid::DIRECTION);
    reset_property_linked(Pid::CENTER_BETWEEN_STAVES);
    TextBase::reset_impl();
    Expression *snapped_exp = snapped_expression();
    if (snapped_exp && !snapped_exp->offset().is_null()) {
        snapped_exp->reset();
    }
}

PropertyValue Dynamic::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::DYNAMIC_TYPE: return dynamic_type_;
        case Pid::VELOCITY: return velocity();
        case Pid::VELO_CHANGE:
            if (is_velocity_change_available()) {
                return change_in_velocity();
            } else {
                return PropertyValue();
            }
        case Pid::VELO_CHANGE_SPEED: return vel_change_speed_;
        case Pid::AVOID_BARLINES: return avoid_bar_lines();
        case Pid::CENTER_ON_NOTEHEAD: return center_on_notehead_value;
        case Pid::PLAY: return play_dynamic();
        case Pid::ANCHOR_TO_END_OF_PREVIOUS: return anchor_to_end_of_previous();
        default: return TextBase::get_property_impl(property_id);
    }
}

bool Dynamic::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::DYNAMIC_TYPE:
            if (v.type() == PType::DYNAMIC_TYPE) {
                set_dynamic_type(v.value<DynamicType>());
                break;
            }
            set_dynamic_type(v.value<loia::String>());
            break;
        case Pid::VELOCITY: velocity_ = v.to_int(); break;
        case Pid::VELO_CHANGE:
            if (is_velocity_change_available()) {
                set_change_in_velocity(v.to_int());
            }
            break;
        case Pid::VELO_CHANGE_SPEED: vel_change_speed_ = v.value<DynamicSpeed>(); break;
        case Pid::AVOID_BARLINES: set_avoid_bar_lines(v.to_bool()); break;
        case Pid::CENTER_ON_NOTEHEAD: center_on_notehead_value = v.to_bool(); break;
        case Pid::PLAY: set_play_dynamic(v.to_bool()); break;
        case Pid::ANCHOR_TO_END_OF_PREVIOUS: set_anchor_to_end_of_previous(v.to_bool()); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

PropertyValue Dynamic::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::DYNAMICS;
        case Pid::VELOCITY: return -1;
        case Pid::VELO_CHANGE:
            if (is_velocity_change_available()) {
                return ::mu::engraving::Dynamic::dyn_list[int(dynamic_type())].change_in_velocity;
            } else {
                return PropertyValue();
            }
        case Pid::VELO_CHANGE_SPEED: return DynamicSpeed::NORMAL;
        case Pid::PLAY: return true;
        case Pid::ANCHOR_TO_END_OF_PREVIOUS: return false;
        default: return TextBase::property_default_impl(id);
    }
}

Sid Dynamic::get_property_style_impl(Pid pid) const {
    switch (pid) {
        case Pid::PLACEMENT: return Sid::DYNAMICS_PLACEMENT;
        default: return TextBase::get_property_style_impl(pid);
    }
}

} // namespace mu::engraving

Hairpin *Dynamic::left_hairpin() const { return has_layout_data() ? resolve(ldata()->left_hairpin) : nullptr; }

Hairpin *Dynamic::right_hairpin() const { return has_layout_data() ? resolve(ldata()->right_hairpin) : nullptr; }

HairpinId Dynamic::left_hairpin_id() const { return has_layout_data() ? ldata()->left_hairpin : HairpinId{}; }

HairpinId Dynamic::right_hairpin_id() const { return has_layout_data() ? ldata()->right_hairpin : HairpinId{}; }

bool Dynamic::has_left_grip() const {
    if (segment()->tick().is_zero()) {
        return false; // Don't show the left grip for the leftmost dynamic with tick zero
    }
    return left_hairpin() == nullptr;
}

bool Dynamic::has_right_grip() const { return right_hairpin() == nullptr; }

void Dynamic::find_adjacent_hairpins() {
    LayoutData *ld = mutldata();
    ld->left_hairpin = {};
    ld->right_hairpin = {};

    const Fraction tick = segment()->tick();
    const int int_tick = tick.ticks();

    const auto &spanners = score()->spanner_map().find_overlapping(int_tick - 1, int_tick + 1);
    for (auto i : spanners) {
        Spanner *sp = i.value;
        if (sp->track() == track() && sp->is_hairpin()) {
            Hairpin *hp = to_hairpin(sp);
            if (hp->tick() == tick) {
                ld->right_hairpin = EngravingObject::dom_handle(hp);
            } else if (hp->tick2() == tick) {
                ld->left_hairpin = EngravingObject::dom_handle(hp);
            }
        }
    }
}

Shape Dynamic::sym_shape_with_cutouts_impl(SymId id) const {
    Staff *stf = staff();
    double staff_mag = stf ? stf->staff_mag(tick()) : 1.0;
    Shape shape = score()->engraving_font()->shape_with_cutouts(id, mag_s() * staff_mag * symbol_scale());
    for (ShapeElement &element : shape.elements()) {
        element.set_item(this);
    }

    return shape;
}

Dyn Dynamic::dyn_info(DynamicType type) { return ::mu::engraving::Dynamic::dyn_list[static_cast<int>(type)]; }
