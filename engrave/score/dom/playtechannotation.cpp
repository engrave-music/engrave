module engrave.score.dom:impl_playtechannotation;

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

using namespace engrave::score;

static const ElementStyle annotation_style = ElementStyle::of(StyledProperty{Sid::STAFF_TEXT_PLACEMENT, Pid::PLACEMENT},
                                                              StyledProperty{Sid::STAFF_TEXT_MIN_DISTANCE, Pid::MIN_DISTANCE});

PlayTechAnnotation::PlayTechAnnotation(DummyParentOr<Segment> parent, PlayingTechniqueType technique_type, TextStyleType tid)
    : StaffTextBase(ElementType::PLAYTECH_ANNOTATION, parent, tid, ElementFlag::ON_STAFF), technique_type_(technique_type) {
    init_element_style(&::annotation_style);
}

PlayingTechniqueType PlayTechAnnotation::technique_type() const { return technique_type_; }

void PlayTechAnnotation::set_technique_type(const PlayingTechniqueType technique_type) {
    before_write();
    technique_type_ = technique_type;
    reset_property(Pid::TEXT_STYLE);
}

bool PlayTechAnnotation::is_handbells_symbol() const {
    return static_cast<int>(technique_type_) >= static_cast<int>(PlayingTechniqueType::HANDBELLS_SWING) &&
           static_cast<int>(technique_type_) <= static_cast<int>(PlayingTechniqueType::HANDBELLS_R);
}

PropertyValue PlayTechAnnotation::get_property_impl(Pid id) const {
    switch (id) {
        case Pid::PLAY_TECH_TYPE: return technique_type_;
        case Pid::PLAY: return play_play_tech_annotation_;
        default: return StaffTextBase::get_property_impl(id);
    }
}

bool PlayTechAnnotation::set_property_impl(Pid property_id, const PropertyValue &val) {
    before_write();
    switch (property_id) {
        case Pid::PLAY_TECH_TYPE: set_technique_type(val.value<PlayingTechniqueType>()); break;
        case Pid::PLAY: set_play_play_tech_annotation(val.to_bool()); break;
        default:
            if (!StaffTextBase::set_property_impl(property_id, val)) {
                return false;
            }
            break;
    }

    trigger_layout();
    return true;
}

PropertyValue PlayTechAnnotation::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return is_handbells_symbol() ? TextStyleType::ARTICULATION : TextStyleType::STAFF;
        case Pid::PLAY_TECH_TYPE: return PlayingTechniqueType::NATURAL;
        case Pid::PLAY: return true;
        default: return StaffTextBase::property_default_impl(id);
    }
}
