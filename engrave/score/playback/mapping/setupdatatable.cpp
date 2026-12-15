module engrave.engraving.playback;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :mapping;

// SPDX-License-Identifier: GPL-3.0-only

namespace engrave::score {
engrave::base::mpe::PlaybackSetupData resolve_setup_data(loia::Span<const SetupDataEntry> entries, loia::StrView id) {
    const auto it = loia::lower_bound(entries.begin(), entries.end(), id,
                                      [](const SetupDataEntry &entry, loia::StrView key) noexcept { return entry.id < key; });
    if (it == entries.end() || it->id != id) {
        return {};
    }

    const auto &data = it->data;
    const auto sub_categories = loia::Span(data.sub_categories.values).first(data.sub_categories.count);
    engrave::base::mpe::PlaybackSetupData result{data.sound_id, data.category};
    result.sub_categories.reserve(sub_categories.size());
    for (auto category : sub_categories) {
        result.sub_categories.push_back(engrave::base::mpe::sound_sub_category_to_string(category));
    }
    return result;
}
} // namespace engrave::score
