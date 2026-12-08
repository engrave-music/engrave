/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

#include "stringtunings.h"

#include <loia/math.h>
#include <loia/types.h>

#include "../editing/editpart.h"
#include "containers.h"
#include "engraving/style/styletypes.h"
#include "global/types/text_ops.h"
#include "log.h"
#include "part.h"
#include "score.h"
#include "segment.h"
#include "staff.h"
#include "types/typesconv.h"
#include "utils.h"

using namespace mu;
using namespace mu::engraving;

static const ElementStyle string_tunings_style = ElementStyle::of(StyledProperty{Sid::STAFF_TEXT_PLACEMENT, Pid::PLACEMENT},
                                                                  StyledProperty{Sid::STAFF_TEXT_MIN_DISTANCE, Pid::MIN_DISTANCE});

StringTunings::StringTunings(DummyParentOr<Segment> parent, TextStyleType text_style_type)
    : StaffTextBase(ElementType::STRING_TUNINGS, parent, text_style_type, ElementFlag::ON_STAFF) {
    init_element_style(&::string_tunings_style);
}

StringTunings::StringTunings(const StringTunings &s) : StaffTextBase(s) {
    preset_ = s.preset_;
    visible_strings_ = s.visible_strings_;
    string_data_ = s.string_data_;

    no_string_visible_ = s.no_string_visible_;
    strings_number_ = s.strings_number_;
}

PropertyValue StringTunings::get_property_impl(Pid id) const {
    if (id == Pid::STRINGTUNINGS_STRINGS_COUNT) {
        Fraction tick = this->tick();
        if (staff()->is_tab_staff(tick)) {
            return staff()->lines(tick);
        } else {
            for (const Staff *staff_value : staff()->staff_list()) {
                if (staff_value == staff()) {
                    continue;
                }

                if (staff_value->score() == staff()->score() && staff_value->is_tab_staff(tick)) {
                    return staff_value->lines(tick);
                }
            }
        }

        if (strings_number_.has_value()) {
            return strings_number_.value();
        }

        return string_data()->strings();
    } else if (id == Pid::STRINGTUNINGS_PRESET) {
        return preset_;
    } else if (id == Pid::STRINGTUNINGS_VISIBLE_STRINGS) {
        loia::Vec<int> visible_strings;
        for (string_idx_t string : visible_strings_) {
            visible_strings.emplace_back(static_cast<int>(string));
        }

        return visible_strings;
    }

    return StaffTextBase::get_property_impl(id);
}

PropertyValue StringTunings::property_default_impl(Pid id) const {
    if (id == Pid::STRINGTUNINGS_STRINGS_COUNT) {
        return string_data()->strings();
    } else if (id == Pid::STRINGTUNINGS_PRESET) {
        return loia::String();
    } else if (id == Pid::STRINGTUNINGS_VISIBLE_STRINGS) {
        return {};
    }

    return StaffTextBase::property_default_impl(id);
}

bool StringTunings::set_property_impl(Pid id, const PropertyValue &val) {
    if (id == Pid::STRINGTUNINGS_STRINGS_COUNT) {
        Fraction tick = this->tick();
        if (staff()->is_tab_staff(tick)) {
            staff()->staff_type(tick)->set_lines(val.to_int());
        } else {
            for (Staff *staff_value : staff()->staff_list()) {
                if (staff_value == staff()) {
                    continue;
                }

                if (staff_value->score() == staff()->score() && staff_value->is_tab_staff(tick)) {
                    staff_value->staff_type(tick)->set_lines(val.to_int());
                }
            }
        }

        strings_number_ = val.to_int();
    } else if (id == Pid::STRINGTUNINGS_PRESET) {
        preset_ = val.value<loia::String>();
    } else if (id == Pid::STRINGTUNINGS_VISIBLE_STRINGS) {
        visible_strings_.clear();
        loia::Vec<int> ignored_strings = val.value<loia::Vec<int>>();
        for (int string : ignored_strings) {
            visible_strings_.emplace_back(static_cast<string_idx_t>(string));
        }
    } else {
        return StaffTextBase::set_property_impl(id, val);
    }

    trigger_layout();
    return true;
}

const StringData *StringTunings::string_data() const { return &string_data_; }

void StringTunings::set_string_data(const StringData &string_data) {
    string_data_.set(string_data);
    trigger_layout();
}

const loia::String &StringTunings::preset() const { return preset_; }

void StringTunings::set_preset(const loia::String &preset) { preset_ = preset; }

const loia::Vec<string_idx_t> &StringTunings::visible_strings() const { return visible_strings_; }

void StringTunings::set_visible_strings(const loia::Vec<string_idx_t> &visible_strings) { visible_strings_ = visible_strings; }

void StringTunings::update_text() {
    loia::String updated_text = generate_text();
    change_property(Pid::TEXT, updated_text, PropertyFlags::STYLED);

    if (updated_text.empty()) {
        no_string_visible_ = true;
    } else {
        no_string_visible_ = false;
    }
}

bool StringTunings::no_string_visible() const { return no_string_visible_; }

void StringTunings::trigger_layout_impl() const {
    if (!part()) {
        return StaffTextBase::trigger_layout_impl();
    }

    Fraction start_tick = tick();

    StringTunings *next_string_tuning = origin_part()->next_string_tuning(start_tick);

    Fraction end_tick = next_string_tuning ? next_string_tuning->tick() : score()->end_tick();

    score()->set_layout(start_tick, end_tick, staff_idx(), staff_idx(), this);
}

loia::String StringTunings::generate_text() const {
    const StringData *string_data = this->string_data();
    if (!string_data || string_data->is_null()) {
        return "";
    }

    auto guitar_string_symbol = [](int i) { return loia::String("<sym>guitarString") + muse::text_ops::number(i) + "</sym>"; };

    const loia::Vec<InstrString> &string_list = string_data->string_list();
    loia::Vec<loia::String> visible_string_list;
    int num_of_strings = static_cast<int>(string_list.size());
    for (int i = 0; i < num_of_strings; ++i) {
        string_idx_t index = num_of_strings - i - 1;
        if (muse::contains(visible_strings_, index)) {
            const InstrString str = string_list[index];
            loia::String pitch_str = pitch2string(str.pitch, str.use_flat);
            if (pitch_str.empty()) {
                LOGE() << "Invalid get pitch name for " << str.pitch;
                continue;
            }

            const auto step0 = muse::text_ops::decode_at(pitch_str, 0);
            char32_t accidental = 0;
            if (step0.len < pitch_str.size()) {
                const char32_t sym = muse::text_ops::decode_at(pitch_str, step0.len).cp;
                if (!muse::text_ops::is_unicode_digit(sym)) {
                    accidental = sym;
                }
            }

            visible_string_list.emplace_back(guitar_string_symbol(i + 1) + " \u2013 " +
                                             muse::text_ops::to_upper(muse::text_ops::from_ucs4(step0.cp)) +
                                             muse::text_ops::from_ucs4(accidental) + "  ");
        }
    }

    if (visible_string_list.empty()) {
        return "";
    }

    loia::usize column_count = 0;
    loia::usize row_count = 0;

    if (visible_string_list.size() < 4) {
        row_count = visible_string_list.size();
        column_count = 1;
    } else {
        row_count = loia::ceil(static_cast<double>(visible_string_list.size()) / 2);
        column_count = 2;
    }

    loia::String result;
    for (loia::usize i = 0; i < row_count; ++i) {
        for (loia::usize j = 0; j < column_count; ++j) {
            loia::usize index = i + j * row_count;
            if (index < visible_string_list.size()) {
                result += visible_string_list[index];
            }
            result += "\t";
        }
        result += "\n";
    }

    return result;
}
