// SPDX-License-Identifier: GPL-3.0-only
// Native runtime font services and retained asset storage.
#pragma once

#include <loia/arc.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

namespace muse::draw {
struct CairoFontCache;
struct FontProvider;
} // namespace muse::draw

namespace music {
struct RuntimeCacheStore;
struct RuntimeResourceLease;
struct RuntimeFontsDatabase;
struct RuntimeFontsEngine;

struct RuntimeFontInfo {
    int id = 0;
    loia::String family;
    bool bold = false;
    bool italic = false;
    loia::String path;
    // crc32:<8 lowercase hex>:<byte size>; identity only, not a security hash.
    loia::String content_hash;
};

struct RuntimeSoundFontInfo {
    loia::String path;
    // Same non-cryptographic identity format as RuntimeFontInfo.
    loia::String content_hash;
};

// The engine's font database/engine/provider and its retained runtime fonts and
// SoundFonts. EngineContext owns the only instance. Construction binds it to the
// calling thread; every later call, including the draw-engine calls, must come
// from that owner thread.
struct RuntimeAssets {
    // cacheRoot is the parent directory of the runtime cache directory; empty
    // selects the system temporary directory.
    explicit RuntimeAssets(loia::StrView cache_root = {});
    ~RuntimeAssets();

    RuntimeAssets(const RuntimeAssets &) = delete;
    RuntimeAssets &operator=(const RuntimeAssets &) = delete;

    music::RuntimeFontsDatabase &fonts_database();
    RuntimeFontsEngine &fonts_engine();
    muse::draw::FontProvider &font_provider();
    muse::draw::CairoFontCache &cairo_fonts();

    // Owner-thread final shutdown, after scores and background jobs have been
    // destroyed. Releases cached faces; retained files survive outstanding leases.
    // The destructor shuts down when this was not called.
    loia::Expected<void, loia::String> shutdown();

    // Keeps immutable files alive for an audio session that outlives the core.
    // Acquire and release on the owner thread; the last lease performs deferred
    // cleanup after shutdown. The token contains no engraving pointers.
    loia::Optional<loia::Arc<const RuntimeResourceLease>> retain();

    // Adds a font file and selects it for its exact family/bold/italic key.
    // A family whose only faces are not regular (e.g. a Medium face that FreeType
    // flags bold) also satisfies regular lookups when upstream has no such family.
    // The score layer owns relayout.
    loia::Expected<RuntimeFontInfo, loia::String> add_font(loia::StrView source_path);

    // Returns an immutable snapshot of the currently selected fonts.
    loia::Vec<RuntimeFontInfo> fonts() const;

    // Copies and validates a SoundFont. The immutable retained path remains valid
    // until shutdown and the last lease. Owner-thread only.
    loia::Expected<RuntimeSoundFontInfo, loia::String> freeze_sound_font(loia::StrView source_path);

private:
    struct Impl;
    loia::Box<Impl> impl_;
};

} // namespace music
