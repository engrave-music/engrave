/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

#ifndef MUSE_MPE_PLAYBACKSETUPDATA_H
#define MUSE_MPE_PLAYBACKSETUPDATA_H

#include <initializer_list>

#include <loia/algo.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "global/types/text_ops.h"
#include "soundid.h"

namespace muse::mpe {
struct PlaybackSetupData {
    loia::String id;
    loia::Vec<loia::String> sub_categories;

    loia::Optional<loia::String> score_id;
    loia::Optional<loia::String> music_xml_sound_id;

    SoundCategory category = SoundCategory::UNDEFINED;

    bool supports_single_note_dynamics = false;

    PlaybackSetupData() = default;

    PlaybackSetupData(SoundId id, SoundCategory category, SoundSubCategories &&sound_sub_categories = {}, bool supports_snd = false)
        : id(sound_id_to_string(id)), category(category), supports_single_note_dynamics(supports_snd) {
        for (SoundSubCategory sub_category : sound_sub_categories) {
            sub_categories.push_back(sound_sub_category_to_string(sub_category));
        }
    }

    PlaybackSetupData(SoundId id, SoundCategory category, std::initializer_list<SoundSubCategory> sound_sub_categories,
                      bool supports_snd = false)
        : PlaybackSetupData(id, category, SoundSubCategories(sound_sub_categories.begin(), sound_sub_categories.end()), supports_snd) {}

    PlaybackSetupData(loia::String id, SoundCategory category, loia::Vec<loia::String> &&sub_categories = {})
        : id(loia::move(id)), sub_categories(loia::move(sub_categories)), category(category) {}

    SoundId sound_id() const { return sound_id_from_string(id); }

    SoundSubCategories sound_sub_categories() const {
        SoundSubCategories result;
        for (const loia::String &sub_category : sub_categories) {
            result.insert(sound_sub_category_from_string(sub_category));
        }

        return result;
    }

    bool is_known_sound() const {
        if (sound_id_from_string(id) == SoundId::UNKNOWN) {
            return false;
        }

        for (const loia::String &sub_category : sub_categories) {
            if (sound_sub_category_from_string(sub_category) == SoundSubCategory::UNKNOWN) {
                return false;
            }
        }

        return true;
    }

    bool contains(const SoundSubCategory subcategory) const {
        return loia::contains(sub_categories.span(), sound_sub_category_to_string(subcategory));
    }

    void add(const SoundSubCategory subcategory) {
        auto insert_pos = loia::find_if(sub_categories.cbegin(), sub_categories.cend(), [subcategory](const loia::String &str) {
            SoundSubCategory existing_sub_category = sound_sub_category_from_string(str);
            return subcategory < existing_sub_category;
        });

        sub_categories.insert(insert_pos, sound_sub_category_to_string(subcategory));
    }

    bool operator==(const PlaybackSetupData &other) const {
        return id == other.id && category == other.category && sub_categories == other.sub_categories &&
               supports_single_note_dynamics == other.supports_single_note_dynamics;
    }

    bool operator<(const PlaybackSetupData &other) const {
        if (other.id > id) {
            return true;
        } else if (other.id == id) {
            if (other.category > category) {
                return true;
            } else if (other.category == category) {
                return other.sub_categories > sub_categories;
            }
        }

        return false;
    }

    bool is_valid() const {
        if (category == SoundCategory::UNDEFINED) {
            return false;
        }

        if (id.empty()) {
            return false;
        }

        if (id == sound_id_to_string(SoundId::UNDEFINED)) {
            return false;
        }

        return true;
    }

    loia::String to_string() const {
        loia::String result;

        if (!sub_categories.empty()) {
            result = text_ops::arg("%1.%2.%3", sound_category_to_string(category), id, text_ops::join(sub_categories.span(), ":"));
        } else {
            result = text_ops::arg("%1.%2", sound_category_to_string(category), id);
        }

        return result;
    }

    static PlaybackSetupData from_string(loia::StrView str) {
        if (str.empty()) {
            return PlaybackSetupData();
        }

        loia::Vec<loia::String> sub_str_list = text_ops::split_strings(str, ".");

        if (sub_str_list.size() < 2) {
            return PlaybackSetupData();
        }

        loia::Vec<loia::String> sub_categories;
        if (sub_str_list.size() == 3) {
            sub_categories = text_ops::split_strings(sub_str_list[2], ":");
        }

        PlaybackSetupData result = {sub_str_list[1], sound_category_from_string(sub_str_list[0]), loia::move(sub_categories)};

        return result;
    }
};

inline const PlaybackSetupData &generic_setup_data() {
    static const PlaybackSetupData data = {SoundId::LAST, SoundCategory::LAST, {SoundSubCategory::LAST}};
    return data;
}

inline const loia::String generic_setup_data_string("last.last.last");
} // namespace muse::mpe

#endif // MUSE_MPE_PLAYBACKSETUPDATA_H
