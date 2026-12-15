// SPDX-License-Identifier: GPL-3.0-only
module;
#include <loia/macros/assert.h>

module engrave.engraving.playback:mapping;

import loia;
import loia.initializer_list;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;

namespace engrave::score {

struct SetupSubCategories {
    loia::Array<engrave::base::mpe::SoundSubCategory, 7> values{};
    unsigned count = 0;

    constexpr SetupSubCategories() = default;

    consteval SetupSubCategories(loia::InitList<engrave::base::mpe::SoundSubCategory> categories) {
        const auto end = loia::copy(categories.begin(), categories.end(), values.begin());
        // Match SoundSubCategories' set ordering and uniqueness.
        loia::sort(values.begin(), end);
        auto out = values.begin();
        for (auto it = values.begin(); it != end; ++it) {
            if (out == values.begin() || *(out - 1) != *it) {
                *out++ = *it;
            }
        }
        count = static_cast<unsigned>(out - values.begin());
    }
};

struct SetupDataEntry {
    loia::StrView id;

    struct {
        engrave::base::mpe::SoundId sound_id;
        engrave::base::mpe::SoundCategory category;
        SetupSubCategories sub_categories{};
    } data;
};

template <loia::usize N>
consteval auto sorted_setup_data(const SetupDataEntry (&entries)[N]) {
    loia::Array<loia::usize, N> order{};
    for (loia::usize i = 0; i < N; ++i) {
        order[i] = i;
    }
    loia::sort(order.begin(), order.end(), [&entries](auto a, auto b) noexcept {
        // Lookup must prefer the first source entry when keys repeat.
        const int cmp = entries[a].id.compare(entries[b].id);
        return cmp == 0 ? a < b : cmp < 0;
    });

    loia::Array<SetupDataEntry, N> sorted{};
    for (loia::usize i = 0; i < N; ++i) {
        sorted[i] = entries[order[i]];
    }
    return sorted;
}

engrave::base::mpe::PlaybackSetupData resolve_setup_data(loia::Span<const SetupDataEntry> entries, loia::StrView id);

template <class T>
struct SetupDataResolverBase {
    static bool resolve(const Instrument *instrument, engrave::base::mpe::PlaybackSetupData &result) {
        LOIA_DEBUG_ASSERT(instrument);
        if (!instrument) {
            return false;
        }

        result = T::do_resolve(instrument);
        result.supports_single_note_dynamics = instrument->single_note_dynamics();
        result.music_xml_sound_id = loia::Optional(instrument->music_xml_id());

        return result.is_valid();
    }
};

struct KeyboardsSetupDataResolver : SetupDataResolverBase<KeyboardsSetupDataResolver> {
    static engrave::base::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};

struct PercussionsSetupDataResolver : SetupDataResolverBase<PercussionsSetupDataResolver> {
    static engrave::base::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};

struct StringsSetupDataResolver : SetupDataResolverBase<StringsSetupDataResolver> {
    static engrave::base::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};

struct VoicesSetupDataResolver : SetupDataResolverBase<VoicesSetupDataResolver> {
    static engrave::base::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};

struct WindsSetupDataResolver : SetupDataResolverBase<WindsSetupDataResolver> {
    static engrave::base::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};

struct PlaybackSetupDataResolver {
    void resolve_setup_data(const Instrument *instrument, engrave::base::mpe::PlaybackSetupData &result) const;
    void resolve_chord_symbols_setup_data(const Instrument *instrument, engrave::base::mpe::PlaybackSetupData &result) const;
    void resolve_metronome_setup_data(engrave::base::mpe::PlaybackSetupData &result) const;
};

} // namespace engrave::score
