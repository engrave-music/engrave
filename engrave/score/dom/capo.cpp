module engrave.score.dom:impl_capo;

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
import :text;
import :staff;
import :parts;
import :page_layout;
import :score;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

static const ElementStyle capo_style = ElementStyle::of(StyledProperty{Sid::STAFF_TEXT_PLACEMENT, Pid::PLACEMENT},
                                                        StyledProperty{Sid::STAFF_TEXT_MIN_DISTANCE, Pid::MIN_DISTANCE});

Capo::Capo(DummyParentOr<Segment> parent, TextStyleType text_style_type)
    : StaffTextBase(ElementType::CAPO, parent, text_style_type, ElementFlag::ON_STAFF) {
    init_element_style(&::capo_style);

    params_.active = true;
    params_.fret_position = 1;
}

PropertyValue Capo::get_property_impl(Pid id) const {
    if (id == Pid::ACTIVE) {
        return params_.active;
    } else if (id == Pid::CAPO_FRET_POSITION) {
        return params_.fret_position;
    } else if (id == Pid::CAPO_IGNORED_STRINGS) {
        loia::Vec<int> ignored_strings;
        ignored_strings.reserve(params_.ignored_strings.size());
        for (string_idx_t string : params_.ignored_strings) {
            ignored_strings.push_back(static_cast<int>(string));
        }
        return ignored_strings;
    } else if (id == Pid::CAPO_GENERATE_TEXT) {
        return should_automatically_generate_text_;
    } else if (id == Pid::CAPO_TRANSPOSE_MODE) {
        return params_.transpose_mode;
    }

    return StaffTextBase::get_property_impl(id);
}

PropertyValue Capo::property_default_impl(Pid id) const {
    if (id == Pid::ACTIVE) {
        return true;
    } else if (id == Pid::CAPO_FRET_POSITION) {
        return 1;
    } else if (id == Pid::CAPO_IGNORED_STRINGS) {
        return loia::Vec<int>();
    } else if (id == Pid::CAPO_GENERATE_TEXT) {
        return true;
    } else if (id == Pid::CAPO_TRANSPOSE_MODE) {
        return CapoParams::TransposeMode::PLAYBACK_ONLY;
    }

    return StaffTextBase::property_default_impl(id);
}

bool Capo::set_property_impl(Pid id, const PropertyValue &val) {
    before_write();
    if (id == Pid::ACTIVE) {
        params_.active = val.to_bool();
    } else if (id == Pid::CAPO_FRET_POSITION) {
        params_.fret_position = val.to_int();
    } else if (id == Pid::CAPO_IGNORED_STRINGS) {
        params_.ignored_strings.clear();
        auto ignored_strings = val.value<loia::Vec<int>>();
        for (int string : ignored_strings) {
            params_.ignored_strings.insert(static_cast<string_idx_t>(string));
        }
    } else if (id == Pid::CAPO_GENERATE_TEXT) {
        should_automatically_generate_text_ = val.to_bool();

    } else if (id == Pid::CAPO_TRANSPOSE_MODE) {
        params_.transpose_mode = val.value<CapoParams::TransposeMode>();
    } else {
        return StaffTextBase::set_property_impl(id, val);
    }

    trigger_layout();

    if (Score *s = score()) {
        s->update_capo();
    }

    return true;
}

const CapoParams &Capo::params() const { return params_; }

void Capo::set_params(const CapoParams &params) {
    before_write();
    params_ = params;
}

bool Capo::should_automatically_generate_text() const { return should_automatically_generate_text_; }

loia::String Capo::generate_text(loia::usize string_count) const {
    if (!params_.active || params_.fret_position == 0) {
        return loia::String("No capo");
    }

    if (params_.ignored_strings.empty()) {
        return engrave::base::text_ops::arg("Capo %1", params_.fret_position);
    }

    loia::Vec<loia::String> strings_to_apply;

    for (string_idx_t idx = 0; idx < string_count; ++idx) {
        if (engrave::base::contains(params_.ignored_strings, idx)) {
            continue;
        }

        strings_to_apply.push_back(engrave::base::text_ops::number(idx + 1));
    }

    if (strings_to_apply.empty()) {
        return loia::String("No capo");
    }

    loia::String text = engrave::base::text_ops::arg("Partial capo:\nFret %1 on strings %2", params_.fret_position,
                                                     engrave::base::text_ops::join(strings_to_apply, loia::StrView(", ")));

    return text;
}

void Capo::added_impl() {
    StaffTextBase::added_impl();

    if (Score *s = score()) {
        s->update_capo();
    }
}

void Capo::removed_impl() {
    StaffTextBase::removed_impl();

    if (Score *s = score()) {
        s->update_capo();
    }
}
