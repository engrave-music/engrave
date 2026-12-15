// SPDX-License-Identifier: GPL-3.0-only
export module engrave.audio:resources;

import :midi;
import :types;
import loia;
import engrave.base;

export namespace engrave::base::audio::synth {
struct FluidSoundFontParser {
    static loia::Expected<SoundFontMeta, loia::String> parse_sound_font(loia::StrView path, loia::StrView resource_id = {});
    static loia::u64 parse_count();
};
} // namespace engrave::base::audio::synth

export namespace engrave::base::audio::synth {
struct SoundFontRepository {
    SoundFontsMap install_sound_fonts(SoundFontsMap fonts);
    void load_sound_fonts(loia::Span<const SoundFontUri> uris);
    void add_sound_font(const SoundFontUri &uri);
    void add_sound_font_data(const SoundFontUri &uri, loia::Span<const loia::u8> data);

    bool is_sound_font_loaded(loia::StrView name) const;
    bool is_loading_sound_fonts() const;

    const SoundFontsMap &sound_fonts() const;

    // Called synchronously after the SoundFonts changed, where upstream sent
    // soundFontsChanged; the audio services refresh the synth resolvers here.
    void set_on_sound_fonts_changed(loia::UniqueFn<void() const> on_sound_fonts_changed);

private:
    void notify_sound_fonts_changed();

    void do_add_sound_font(const SoundFontUri &uri, const SoundFontsMap *cache = nullptr,
                           loia::Optional<loia::FnRef<void()>> on_finished = loia::nullopt);

    SoundFontsMap sound_fonts_;

    loia::usize loading_sound_font_count_ = 0;
    loia::UniqueFn<void() const> on_sound_fonts_changed_;
};
} // namespace engrave::base::audio::synth

namespace engrave::base::audio::synth {
struct SoundFontCache;
} // namespace engrave::base::audio::synth

export namespace engrave::base::audio::engine {
// One owner per engine. Services and all render sessions must die before this owner.
struct AudioResources {
    AudioResources();
    ~AudioResources();
    bool evict_sound_font(loia::StrView path);
    AudioResources(const AudioResources &) = delete;
    AudioResources &operator=(const AudioResources &) = delete;

    struct SoundFontResource {
        loia::String path;
        loia::Optional<midi::Program> preset = loia::nullopt;
        AudioResourceMeta meta;
    };

    synth::SoundFontRepository repository;
    loia::FlatMap<AudioResourceId, SoundFontResource> resources;
    // Committed setup order; index zero is the default, independent of map order.
    loia::Vec<loia::String> soundfont_paths_value;
    loia::Vec<AudioInputParams> font_inputs;
    loia::String soundfont_uri;
    loia::String soundfont_id;
    loia::Optional<loia::Box<synth::SoundFontCache>> cache;
    synth::SoundFontCache *previous_file_cache_bridge_ = nullptr;
};

void refresh_audio_resources(AudioResources &resources);
AudioResourceMetaList audio_resource_list(const AudioResources &resources);
} // namespace engrave::base::audio::engine

export namespace engrave::base::audio::engine {
struct AudioServices {
    AudioServices();
    ~AudioServices();
    AudioServices(const AudioServices &) = delete;
    AudioServices &operator=(const AudioServices &) = delete;

    inline AudioEngineConfiguration &configuration() { return configuration_; }

private:
    AudioEngineConfiguration configuration_;
};
} // namespace engrave::base::audio::engine
