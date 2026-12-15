// SPDX-License-Identifier: GPL-3.0-only
module engrave.audio:internal_synth;

import loia;

namespace engrave::base::audio::synth {

struct SoundFontCache {
    SoundFontCache();
    ~SoundFontCache();
    SoundFontCache(const SoundFontCache &) = delete;
    SoundFontCache &operator=(const SoundFontCache &) = delete;

    bool evict(loia::StrView path);
    void clear_unused();

private:
    struct Impl;
    loia::Box<Impl> impl_;
    friend struct SoundFontCacheAccess;
};

SoundFontCache *swap_file_cache_bridge(SoundFontCache *next) noexcept;
void install_cached_sfloader(void *synth, void *settings, SoundFontCache *cache);

} // namespace engrave::base::audio::synth
