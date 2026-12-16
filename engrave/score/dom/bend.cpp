module engrave.score.dom:impl_bend;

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
import :slurs;
import :notation;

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

//---------------------------------------------------------
//   label
//---------------------------------------------------------

const char *Bend::label[13] = {"", "1/4", "1/2", "3/4", "full", "1 1/4", "1 1/2", "1 3/4", "2", "2 1/4", "2 1/2", "2 3/4", "3"};

loia::String Bend::pitch_label(int pitch) {
    const loia::i64 p = pitch;
    if (p >= 0) {
        const loia::i64 idx = (p + 12) / 25;
        if (idx < static_cast<loia::i64>(sizeof(label) / sizeof(label[0]))) {
            return loia::String(label[idx]);
        }
    }
    const bool negative = p < 0;
    const loia::i64 mag = negative ? -p : p;
    const loia::i64 quarter_tones = (mag + 12) / 25;
    if (quarter_tones == 0) {
        return loia::String();
    }
    const loia::i64 whole = quarter_tones / 4;
    const loia::i64 rem = quarter_tones % 4;
    static constexpr const char *k_fracs[4] = {"", "1/4", "1/2", "3/4"};
    loia::String text;
    if (negative) {
        text.push_back('-');
    }
    if (whole == 1 && rem == 0) {
        text += "full";
    } else if (whole == 0) {
        text += k_fracs[rem];
    } else if (rem == 0) {
        loia::format_to(text, "{}", whole);
    } else {
        loia::format_to(text, "{} {}", whole, k_fracs[rem]);
    }
    return text;
}

static const ElementStyle bend_style =
    ElementStyle::of(StyledProperty{Sid::BEND_FONT_FACE, Pid::FONT_FACE}, StyledProperty{Sid::BEND_FONT_SIZE, Pid::FONT_SIZE},
                     StyledProperty{Sid::BEND_FONT_STYLE, Pid::FONT_STYLE}, StyledProperty{Sid::BEND_LINE_WIDTH, Pid::LINE_WIDTH});

static const PitchValues bend_curve = PitchValues::of(PitchValue(0, 0), PitchValue(15, 100), PitchValue(60, 100));

static const PitchValues bend_release_curve =
    PitchValues::of(PitchValue(0, 0), PitchValue(10, 100), PitchValue(20, 100), PitchValue(30, 0), PitchValue(60, 0));

static const PitchValues bend_release_bend_curve =
    PitchValues::of(PitchValue(0, 0), PitchValue(10, 100), PitchValue(20, 100), PitchValue(30, 0), PitchValue(40, 0), PitchValue(50, 100),
                    PitchValue(60, 100));

static const PitchValues prebend_curve = PitchValues::of(PitchValue(0, 100), PitchValue(60, 100));

static const PitchValues prebend_release_curve =
    PitchValues::of(PitchValue(0, 100), PitchValue(15, 100), PitchValue(30, 0), PitchValue(60, 0));

//---------------------------------------------------------
//   Bend
//---------------------------------------------------------

Bend::Bend(DummyParentOr<Note> parent) : EngravingItem(ElementType::BEND, parent, ElementFlag::NOTHING) {
    init_element_style(&::bend_style);
}

//---------------------------------------------------------
//   font
//---------------------------------------------------------

Font Bend::font(double sp) const {
    Font f(font_face_, Font::Type::UNKNOWN);
    f.set_bold(font_style_ & FontStyle::BOLD);
    f.set_italic(font_style_ & FontStyle::ITALIC);
    f.set_underline(font_style_ & FontStyle::UNDERLINE);
    f.set_strike(font_style_ & FontStyle::STRIKE);
    double m = font_size_;
    m *= sp / default_spatium();

    f.set_point_size_f(m);
    return f;
}

BendType Bend::parse_bend_type_from_curve() const {
    if (points_ == ::bend_curve) {
        return BendType::BEND;
    } else if (points_ == ::bend_release_curve) {
        return BendType::BEND_RELEASE;
    } else if (points_ == ::bend_release_bend_curve) {
        return BendType::BEND_RELEASE_BEND;
    } else if (points_ == ::prebend_curve) {
        return BendType::PREBEND;
    } else if (points_ == ::prebend_release_curve) {
        return BendType::PREBEND_RELEASE;
    } else {
        return BendType::CUSTOM;
    }
}

void Bend::update_points_by_bend_type(const BendType bend_type) {
    before_write();
    switch (bend_type) {
        case BendType::BEND: points_ = ::bend_curve; break;
        case BendType::BEND_RELEASE: points_ = ::bend_release_curve; break;
        case BendType::BEND_RELEASE_BEND: points_ = ::bend_release_bend_curve; break;
        case BendType::PREBEND: points_ = ::prebend_curve; break;
        case BendType::PREBEND_RELEASE: points_ = ::prebend_release_curve; break;
        default: break;
    }
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Bend::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::FONT_FACE: return font_face_;
        case Pid::FONT_SIZE: return font_size_;
        case Pid::FONT_STYLE: return int(font_style_);
        case Pid::PLAY: return play_bend();
        case Pid::LINE_WIDTH: return line_width_;
        case Pid::BEND_TYPE: return static_cast<int>(parse_bend_type_from_curve());
        case Pid::BEND_CURVE: return points_;
        default: return EngravingItem::get_property_impl(id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Bend::set_property_impl(Pid id, const PropertyValue &v) {
    before_write();
    switch (id) {
        case Pid::FONT_FACE: font_face_ = v.value<loia::String>(); break;
        case Pid::FONT_SIZE: font_size_ = v.to_real(); break;
        case Pid::FONT_STYLE: font_style_ = FontStyle(v.to_int()); break;
        case Pid::PLAY: set_play_bend(v.to_bool()); break;
        case Pid::LINE_WIDTH: line_width_ = v.value<Spatium>(); break;
        case Pid::BEND_TYPE: update_points_by_bend_type(static_cast<BendType>(v.to_int())); break;
        case Pid::BEND_CURVE: set_points(v.value<PitchValues>()); break;
        default: return EngravingItem::set_property_impl(id, v);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Bend::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::PLAY: return true;
        case Pid::BEND_TYPE: return static_cast<int>(BendType::BEND);
        case Pid::BEND_CURVE: return ::bend_curve;
        default: return EngravingItem::property_default_impl(id);
    }
}
