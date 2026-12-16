module engrave.score.dom:impl_chordline;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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
import :chord_note;
import :score;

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
//   ChordLine
//---------------------------------------------------------

ChordLine::ChordLine(DummyParentOr<Chord> parent) : EngravingItem(ElementType::CHORDLINE, parent, ElementFlag::NOTHING) {}

ChordLine::ChordLine(const ChordLine &cl) : EngravingItem(cl) {
    modified_ = cl.modified_;
    has_source_offsets_ = cl.has_source_offsets_;
    source_offsets_ = cl.source_offsets_;
    chord_line_type_ = cl.chord_line_type_;
    straight_ = cl.straight_;
    wavy_ = cl.wavy_;
    length_x_ = cl.length_x_;
    length_y_ = cl.length_y_;
    play_chord_line_ = cl.play_chord_line_;
    note_ = cl.note_;

    legacy_path_ = cl.legacy_path_;
    if (legacy_path_ && !is_checkpoint_copy_active()) {
        mutldata()->path = legacy_path_->path;
    }
}

//---------------------------------------------------------
//   setChordLineType
//---------------------------------------------------------

void ChordLine::set_chord_line_type(ChordLineType st) {
    before_write();
    chord_line_type_ = st;
}

//---------------------------------------------------------
//   slideType
//---------------------------------------------------------

static Note::SlideType slide_type(ChordLineType type) {
    static constexpr loia::Pair<ChordLineType, Note::SlideType> slide_type_vals[] = {
        {ChordLineType::FALL, Note::SlideType::DOWN_FROM_NOTE},
        {ChordLineType::DOIT, Note::SlideType::UP_FROM_NOTE},
        {ChordLineType::SCOOP, Note::SlideType::UP_TO_NOTE},
        {ChordLineType::PLOP, Note::SlideType::DOWN_TO_NOTE},
    };
    static const loia::HashMap<ChordLineType, Note::SlideType> chord_line_to_slide_types =
        loia::HashMap<ChordLineType, Note::SlideType>::from_span(slide_type_vals);

    auto it = chord_line_to_slide_types.find(type);
    if (it != chord_line_to_slide_types.end()) {
        return it->second;
    }

    return Note::SlideType::UNDEFINED;
}

//---------------------------------------------------------
//   setNote
//---------------------------------------------------------

void ChordLine::set_note(Note *note) {
    before_write();
    note_ = EngravingObject::dom_handle(note);

    if (note) {
        note->attach_slide(slide_type(chord_line_type_));
    }
}

Note *ChordLine::note() const { return resolve(note_); }

namespace {
constexpr double chord_line_coordinate_limit = 1000000.0;

loia::Expected<void, loia::StrView> check_chord_line_coordinate(double value) noexcept {
    if (!loia::is_finite(value) || loia::abs(value) > ::engrave::score::chord_line_coordinate_limit) {
        return loia::Unexpected(loia::StrView("ChordLine coordinate exceeds supported geometry range (+/-1000000 drawing units)"));
    }
    return {};
}

loia::Expected<double, loia::StrView> chord_line_product(double value, double factor) noexcept {
    const double result = value * factor;
    if (auto ok = check_chord_line_coordinate(result); !ok) {
        return loia::Unexpected(ok.error());
    }
    if (value != 0.0 && result == 0.0) {
        return loia::Unexpected(loia::StrView("ChordLine coordinate underflows"));
    }
    return result;
}

loia::Expected<void, loia::StrView> check_chord_line_scale(double scale) noexcept {
    if (!loia::is_finite(scale) || scale <= 0.0) {
        return loia::Unexpected(loia::StrView("ChordLine requires positive finite scale"));
    }
    return {};
}

double clamp_chord_line_coordinate(double value) noexcept {
    if (!loia::is_finite(value)) {
        return 0.0;
    }
    if (value > ::engrave::score::chord_line_coordinate_limit) {
        return ::engrave::score::chord_line_coordinate_limit;
    }
    if (value < -::engrave::score::chord_line_coordinate_limit) {
        return -::engrave::score::chord_line_coordinate_limit;
    }
    return value;
}

} // namespace

const PainterPath &ChordLine::legacy_absolute_path() const {
    static const PainterPath empty;
    return legacy_path_ ? legacy_path_->path : empty;
}

void ChordLine::read_legacy_absolute_path(const PainterPath &path) {
    before_write();
    legacy_path_ = LegacyAbsolutePath{path};
    has_source_offsets_ = false;
    source_offsets_ = {};
    modified_ = true;
    mutldata()->path = path;
}

loia::Expected<void, loia::StrView> ChordLine::read_source_offsets(const loia::Array<PointF, 4> &xml, double unit) {
    // No chord tick or local staff lookup here: it may still have a dummy parent.
    if (auto ok = check_chord_line_scale(unit); !ok) {
        return loia::Unexpected(ok.error());
    }
    auto physical = xml;
    for (PointF &point : physical) {
        auto x = chord_line_product(point.x(), unit);
        if (!x) return loia::Unexpected(x.error());
        auto y = chord_line_product(point.y(), unit);
        if (!y) return loia::Unexpected(y.error());
        point = PointF(*x, *y);
    }
    legacy_path_.reset();
    source_offsets_ = physical;
    has_source_offsets_ = true;
    return {};
}

loia::Expected<loia::Array<PointF, 4>, loia::StrView> ChordLine::xml_source_offsets() const {
    const double unit = offset_is_spatium_dependent() ? style().spatium() : ::engrave::score::dpmm;
    if (auto ok = check_chord_line_scale(unit); !ok) {
        return loia::Unexpected(ok.error());
    }
    auto xml = source_offsets_;
    for (PointF &point : xml) {
        const PointF converted = point / unit;
        if (!loia::is_finite(converted.x()) || !loia::is_finite(converted.y()) || (point.x() != 0.0 && converted.x() == 0.0) ||
            (point.y() != 0.0 && converted.y() == 0.0)) {
            return loia::Unexpected(loia::StrView("ChordLine cannot encode its coordinates in the selected file unit"));
        }
        point = converted;
    }
    return xml;
}

loia::Array<PointF, 4> ChordLine::offset_points(const loia::Array<PointF, 4> &offsets, double sp, double mag) const {
    if (!check_chord_line_scale(sp)) {
        sp = 1.0;
    }
    if (!check_chord_line_scale(mag)) {
        mag = 1.0;
    }
    const double x = is_to_the_left() ? -1.2 : 1.2;
    const double y = is_below() ? 1.0 : -1.0;
    loia::Array<PointF, 4> points = is_to_the_left() ?
                                        loia::Array<PointF, 4>{PointF(), PointF(0.0, y / 2), PointF(x / 2, y), PointF(x, y)} :
                                        loia::Array<PointF, 4>{PointF(), PointF(x / 2, 0.0), PointF(x, y / 2), PointF(x, y)};
    for (loia::usize i = 0; i < points.size(); ++i) {
        const PointF clamped_offset(clamp_chord_line_coordinate(offsets[i].x()), clamp_chord_line_coordinate(offsets[i].y()));
        const PointF computed = (points[i] * sp + clamped_offset) * mag;
        points[i] = PointF(clamp_chord_line_coordinate(computed.x()), clamp_chord_line_coordinate(computed.y()));
    }
    return points;
}

void ChordLine::scale_offsets(double old_value, double new_value) {
    if (!has_source_offsets_) {
        return;
    }
    for (PointF &point : source_offsets_) {
        point *= new_value / old_value;
    }
}

void ChordLine::spatium_changed_impl(double old_value, double new_value) {
    EngravingItem::spatium_changed_impl(old_value, new_value);
    scale_offsets(old_value, new_value); // upstream also scales mm-mode controls
}

void ChordLine::local_spatium_changed_impl(double old_value, double new_value) {
    EngravingItem::local_spatium_changed_impl(old_value, new_value);
    scale_offsets(old_value, new_value);
}

PainterPath ChordLine::source_offset_path(double sp, double mag) const {
    const auto points = offset_points(source_offsets_, sp, mag);
    PainterPath path;
    if (chord_line_type_ == ChordLineType::NOTYPE || wavy_) {
        return path;
    }
    path.move_to(points[0]);
    if (straight_) {
        path.line_to(points[3]);
    } else {
        path.cubic_to(points[1], points[2], points[3]);
    }
    return path;
}

SymId ChordLine::wave_sym() const {
    if (chord_line_type_ == ChordLineType::FALL || chord_line_type_ == ChordLineType::PLOP) {
        return SymId::BRASS_FALL_ROUGH_SHORT;
    }

    return SymId::BRASS_LIFT_SHORT;
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue ChordLine::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PATH: return PropertyValue::from_value(legacy_absolute_path());
        case Pid::CHORD_LINE_TYPE: return int(chord_line_type_);
        case Pid::CHORD_LINE_STRAIGHT: return straight_;
        case Pid::CHORD_LINE_WAVY: return wavy_;
        case Pid::PLAY: return play_chord_line_;
        default: break;
    }
    return EngravingItem::get_property_impl(property_id);
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

ChordLine::AppearanceState ChordLine::appearance_state() const {
    AppearanceState state;
    for (loia::usize i = 0; i < ::engrave::score::ChordLine::appearance_properties.size(); ++i) {
        state.values[i] = get_property(::engrave::score::ChordLine::appearance_properties[i]);
        state.flags[i] = property_flags(::engrave::score::ChordLine::appearance_properties[i]);
    }
    state.linked = is_appearance_linked_to_master();
    state.offsets = has_source_offsets_;
    state.controls = source_offsets_;
    state.legacy_path = legacy_path_.has_value();
    state.modified = modified_;
    state.length_x = length_x_;
    state.length_y = length_y_;
    return state;
}

void ChordLine::restore_appearance(const AppearanceState &state) {
    for (loia::usize i = 0; i < ::engrave::score::ChordLine::appearance_properties.size(); ++i) {
        set_property(::engrave::score::ChordLine::appearance_properties[i], state.values[i]);
        set_property_flags(::engrave::score::ChordLine::appearance_properties[i], state.flags[i]);
    }
    set_appearance_linked_to_master(state.linked);
    has_source_offsets_ = state.offsets;
    source_offsets_ = state.controls;
    if (!state.legacy_path) {
        legacy_path_.reset();
    }
    modified_ = state.modified;
    length_x_ = state.length_x;
    length_y_ = state.length_y;
    trigger_layout();
}

bool ChordLine::set_property_impl(Pid property_id, const PropertyValue &val) {
    before_write();
    switch (property_id) {
        case Pid::APPEARANCE_LINKED_TO_MASTER:
            if (val.to_bool() && !is_appearance_linked_to_master()) {
                for (EngravingObject *object : link_list_for_property_propagation()) {
                    if (object->is_chord_line() && object->score()->is_master()) {
                        restore_appearance(to_chord_line(object)->appearance_state());
                        break;
                    }
                }
            }
            set_appearance_linked_to_master(val.to_bool());
            trigger_layout();
            return true;
        case Pid::PATH: read_legacy_absolute_path(val.value<PainterPath>()); break;
        case Pid::CHORD_LINE_TYPE: set_chord_line_type(ChordLineType(val.to_int())); break;
        case Pid::CHORD_LINE_STRAIGHT: set_straight(val.to_bool()); break;
        case Pid::CHORD_LINE_WAVY: set_wavy(val.to_bool()); break;
        case Pid::PLAY: set_play_chord_line(val.to_bool()); break;
        default: return EngravingItem::set_property_impl(property_id, val);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

void ChordLine::reset_property_impl(Pid pid) {
    before_write();
    if (pid != Pid::PATH) {
        EngravingItem::reset_property_impl(pid);
        return;
    }
    // Keep the source representation; both kinds return to their default shape.
    source_offsets_ = {};
    legacy_path_.reset();
    modified_ = false;
    mutldata()->path = PainterPath();
    trigger_layout();
}

PropertyValue ChordLine::property_default_impl(Pid pid) const {
    switch (pid) {
        case Pid::PATH: return PropertyValue::from_value(PainterPath());
        case Pid::CHORD_LINE_STRAIGHT: return false;
        case Pid::CHORD_LINE_WAVY: return false;
        case Pid::PLAY: return true;
        default: break;
    }
    return EngravingItem::property_default_impl(pid);
}
} // namespace engrave::score
