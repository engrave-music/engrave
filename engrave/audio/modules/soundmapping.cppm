// SPDX-License-Identifier: GPL-3.0-only
export module engrave.audio:soundmapping;

import :midi;
import loia;
import loia.initializer_list;
import engrave.mpe;

export namespace engrave::base::audio::synth {
struct SoundMappingKey {
    using SubCategories = mpe::SoundSubCategories;

    mpe::SoundId id = mpe::SoundId::UNDEFINED;
    SubCategories sub_categories;

    SoundMappingKey() = default;

    inline SoundMappingKey(const mpe::SoundId sound_id, loia::InitList<mpe::SoundSubCategory> categories)
        : id(sound_id), sub_categories(categories.begin(), categories.end()) {}

    inline SoundMappingKey(const mpe::SoundId sound_id, SubCategories categories) : id(sound_id), sub_categories(loia::move(categories)) {}

    inline bool operator<(const SoundMappingKey &other) const noexcept {
        if (id < other.id) {
            return true;
        }

        if (id > other.id) {
            return false;
        }

        return sub_categories < other.sub_categories;
    }

    bool operator==(const SoundMappingKey &other) const noexcept = default;
};

using ArticulationMapping = loia::FlatMap<mpe::ArticulationType, midi::Program>;
using ProgramMapping = loia::FlatMap<SoundMappingKey, midi::Programs>;

static_assert(loia::is_trivially_copyable_v<ArticulationMapping::value_type>);
static_assert(loia::is_trivially_relocatable_v<ProgramMapping>);

const ProgramMapping &mapping_by_category(mpe::SoundCategory category);
const midi::Programs &find_programs(const mpe::PlaybackSetupData &setup_data);
const ArticulationMapping &articulation_sounds(const mpe::PlaybackSetupData &setup_data);

inline const mpe::ArticulationTypeSet sustain_pedal_cc_supported_types{mpe::ArticulationType::PEDAL};

inline const mpe::ArticulationTypeSet sostenuto_pedal_cc_supported_types{
    mpe::ArticulationType::LAISSEZ_VIBRER,
};

inline const mpe::ArticulationTypeSet bend_supported_types = {
    mpe::ArticulationType::BRASS_BEND,     mpe::ArticulationType::MULTIBEND,
    mpe::ArticulationType::SLIDE_OUT_UP,   mpe::ArticulationType::CONTINUOUS_GLISSANDO,
    mpe::ArticulationType::FALL,           mpe::ArticulationType::QUICK_FALL,
    mpe::ArticulationType::DOIT,           mpe::ArticulationType::PLOP,
    mpe::ArticulationType::SCOOP,          mpe::ArticulationType::SLIDE_OUT_DOWN,
    mpe::ArticulationType::SLIDE_IN_ABOVE, mpe::ArticulationType::SLIDE_IN_BELOW};

//! Program precedence when several mapped articulations apply to one note: technique over timbre, then
//! ascending ArticulationType for everything unlisted
inline constexpr loia::Array<mpe::ArticulationType, 10> program_articulation_precedence{
    mpe::ArticulationType::SNAP_PIZZICATO, mpe::ArticulationType::PIZZICATO, mpe::ArticulationType::SLAP, mpe::ArticulationType::POP,
    mpe::ArticulationType::HARMONIC,       mpe::ArticulationType::PALM_MUTE, mpe::ArticulationType::MUTE, mpe::ArticulationType::JAZZ_TONE,
    mpe::ArticulationType::DISTORTION,     mpe::ArticulationType::OVERDRIVE,
};

inline constexpr midi::channel_t k_fluid_channel_count = 16;

inline void check_fluid_channel_limit(const midi::channel_t max_channels) {
    if (max_channels > k_fluid_channel_count) {
        loia::panic("ChannelMap exceeds FluidSynth channel limit");
    }
}

struct ChannelMap {
    using ChannelMapping = loia::Pair<midi::channel_t, midi::Program>;
    using VoiceMappings = loia::FlatMap<mpe::ArticulationType, ChannelMapping>;
    using LayerMappings = loia::FlatMap<mpe::layer_idx_t, VoiceMappings>;

    static_assert(loia::is_trivially_copyable_v<ChannelMapping>);
    static_assert(loia::is_trivially_copyable_v<VoiceMappings::value_type>);
    static_assert(loia::is_trivially_relocatable_v<LayerMappings::value_type>);

    void init(const mpe::PlaybackSetupData &setup_data, const loia::Optional<midi::Program> &program_override,
              midi::channel_t max_channels);

    //! The flat-record form: the note's layers and its articulations in ascending ArticulationType
    inline midi::channel_t resolve_channel_for_event(const mpe::NoteRecord &note, loia::Span<const mpe::ArticulationRecord> articulations) {
        return resolve_channel_for_note(note.staff_layer, note.voice_layer, articulations);
    }

    //! The mapped articulation that selects the program of a multi-articulation note, or UNDEFINED if none is mapped
    template <class Articulations>
    mpe::ArticulationType select_program_articulation(const Articulations &articulations) const {
        return mpe::select_articulation(articulations, program_articulation_precedence,
                                        [this](const mpe::ArticulationType type) { return articulation_mapping_.contains(type); });
    }

    inline midi::channel_t channel_count() const { return channel_count_; }

    inline const LayerMappings &data() const { return data_; }

    // Called when a new channel is mapped, before its first event; the
    // synthesizer that owns the mapping programs the channel.
    loia::UniqueFn<void(midi::channel_t, const midi::Program &) const> on_channel_added;

private:
    static inline bool has_standard_articulation(loia::Span<const mpe::ArticulationRecord> articulations) {
        return mpe::contains_articulation(articulations, mpe::ArticulationType::STANDARD);
    }

    midi::channel_t resolve_channel_for_note(mpe::staff_layer_idx_t staff_layer, mpe::voice_layer_idx_t voice_layer,
                                             loia::Span<const mpe::ArticulationRecord> articulations);

    //! Resolves the channel for a (layer, articulation) pair. Same-program articulations share a channel;
    //! once maxChannels_ is exhausted, new ones fold onto the layer's own channel (fallbackChannel/fallbackProgram)
    midi::channel_t resolve_channel(mpe::layer_idx_t layer_idx, mpe::ArticulationType type, const midi::Program &program,
                                    const loia::Optional<midi::channel_t> &fallback_channel = loia::nullopt,
                                    const loia::Optional<midi::Program> &fallback_program = loia::nullopt);

    LayerMappings data_;
    midi::channel_t channel_count_ = 0;
    midi::channel_t max_channels_ = k_fluid_channel_count;

    bool uses_staff_layers_ = false;
    loia::Optional<midi::Program> program_override_;
    midi::Programs standard_programs_;
    ArticulationMapping articulation_mapping_;
};
} // namespace engrave::base::audio::synth
