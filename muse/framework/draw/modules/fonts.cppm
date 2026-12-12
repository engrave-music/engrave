// SPDX-License-Identifier: GPL-3.0-only
export module muse.draw:fonts;

import :types;
import loia;
import muse.global;

// === fontfacetypes ===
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

export namespace muse::draw {
using f26dot6_t = long; // A signed 26.6 fixed-point type used for vectorial pixel coordinates.

inline long to_f26d6(float v) { return static_cast<long>(v * 64); }

inline double from_f26d6(f26dot6_t v) { return static_cast<double>(v) / 64.0; }

using FBBox = RectX<f26dot6_t>;

struct ShapedGlyph {
    glyph_idx_t idx = 0;
    f26dot6_t x_advance = 0.;
    loia::u32 cluster = 0;
};

} // namespace muse::draw

// === fontfaceft ===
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

export namespace muse::draw {
struct FData;
struct GlyphMetrics;
struct SymbolMetrics;

struct FontFaceFT {
    FontFaceFT(const FontFaceFT &) = delete;
    FontFaceFT &operator=(const FontFaceFT &) = delete;

    FontFaceFT();
    ~FontFaceFT();

    bool load(const FaceKey &key, FontData font_data, bool is_symbol_mode);

    const FaceKey &key() const;
    bool is_symbol_mode() const;

    f26dot6_t leading() const;
    f26dot6_t ascent() const;
    f26dot6_t descent() const;
    f26dot6_t x_height() const;
    f26dot6_t cap_height() const;

    f26dot6_t underline_pos() const;
    f26dot6_t line_width() const;

    loia::Vec<ShapedGlyph> glyphs(const char32_t *text, int text_length) const;
    glyph_idx_t glyph_index(char32_t ucs4) const;

    FBBox glyph_bbox(glyph_idx_t idx) const;
    f26dot6_t glyph_advance(glyph_idx_t idx) const;

private:

    GlyphMetrics *glyph_metrics(glyph_idx_t idx) const;
    SymbolMetrics *symbol_metrics(glyph_idx_t idx) const;

    FaceKey key_;
    bool is_symbol_mode_ = false;
    loia::Box<FData> data_;
};
} // namespace muse::draw

// === fontsdatabase ===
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

export namespace muse::draw {
struct FontsDatabase {
    FontsDatabase() = default;

    void set_default_font(Font::Type type, const FontDataKey &key);
    void insert_substitution(loia::StrView f1, loia::StrView substitute_name);
    void remove_substitutions(loia::StrView f1, loia::Span<const loia::String> substitute_names);

    int add_font(const FontDataKey &key, loia::StrView path);
    int add_font(const FontDataKey &key, io::IODevice &device);
    void remove_font(const FontDataKey &key);

    FontDataKey actual_font(const FontDataKey &require_key, Font::Type type) const;
    loia::Vec<FontDataKey> substitution_fonts(const FontDataKey &require_key) const;
    FontData font_data(const FontDataKey &require_key, Font::Type type) const;
    loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> font_bytes(const FontDataKey &key) const;

    loia::u64 revision() const;

private:

    struct FontInfo {
        int id = -1;
        FontDataKey key;
        loia::Span<const loia::u8> bytes;
        loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> owner;

        inline bool valid() const { return id > -1; }
    };

    int add_font_bytes(const FontDataKey &key, loia::Vec<loia::u8> data);
    const FontDataKey &default_font(Font::Type type) const;
    const FontInfo &font_info(const FontDataKey &key) const;
    void release(const FontInfo &fi);

    loia::SegmentedHashMap<Font::Type, FontDataKey> defaults_;
    loia::HashMap<FontDataKey, loia::Vec<FontDataKey>, FontDataKeyHash> family_substitutions_;
    loia::HashMap<FontDataKey, FontInfo, FontDataKeyHash> fonts_;
    // Stable resource storage, including retired versions borrowed by old faces.
    // Every FontsEngine/FontFaceFT using this database must be destroyed first.
    loia::Vec<loia::Arc<const loia::Vec<loia::u8>>> font_bytes_;
    loia::u64 revision_ = 0;
    int font_id_ = -1;
};
} // namespace muse::draw

// === runtime_assets ===
// SPDX-License-Identifier: GPL-3.0-only
// Native runtime font services and retained asset storage.

export namespace muse::draw {
struct CairoFontCache;
struct FontProvider;
} // namespace muse::draw

export namespace music {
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
    loia::u64 id = 0;
    loia::u64 content_id = 0; // shared only after exact byte comparison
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

    // One owner-thread batch at a time. Pending files count against the
    // limits when budgeted, and cannot be selected until the caller finishes validation.
    loia::Expected<RuntimeSoundFontInfo, loia::String> stage_sound_font(loia::StrView source_path, bool managed,
                                                                        bool enforce_limits = true);
    void publish_sound_fonts();
    void discard_sound_fonts();
    // Mark all managed files outside the current selection for retirement.
    void select_sound_fonts(loia::FnRef<bool(loia::u64)> selected);
    void drain_sound_fonts(loia::FnRef<bool(loia::u64, loia::StrView)> evict);

    // Copies and validates a SoundFont. The immutable retained path remains valid
    // until shutdown and the last lease. Owner-thread only.
    loia::Expected<RuntimeSoundFontInfo, loia::String> freeze_sound_font(loia::StrView source_path);

private:
    struct Impl;
    loia::Box<Impl> impl_;
};

} // namespace music

// === fonts_database ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace music {
struct FontRecord {
    RuntimeFontInfo info;
    muse::draw::FontDataKey key;
    loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> bytes;
};

using ActiveTable = loia::Vec<FontRecord>;

inline const FontRecord *find_record(const ActiveTable &table, const muse::draw::FontDataKey &key) {
    for (const FontRecord &record : table) {
        // FontDataKey equality: case-insensitive family, exact bold/italic.
        if (record.key == key) {
            return &record;
        }
    }
    return nullptr;
}

inline const FontRecord *find_regular_family_fallback(const ActiveTable &table, const muse::draw::FontDataKey &key) {
    // Families such as Ubuntu ship a Medium face that FreeType flags as bold,
    // so a regular query has no exact record. Upstream/desktop resolves by
    // family and the closest available style; choose an upright face of the
    // requested family when the exact regular style is absent. Bold/italic
    // queries keep exact-key semantics (no synthetic styling is invented).
    if (key.bold() || key.italic()) {
        return nullptr;
    }
    const FontRecord *italic = nullptr;
    for (const FontRecord &record : table) {
        if (record.key.family() != key.family()) {
            continue;
        }
        if (!record.key.italic()) {
            return &record;
        }
        if (!italic) {
            italic = &record;
        }
    }
    return italic;
}

struct RuntimeFontsDatabase {
    using Font = muse::draw::Font;
    using FontDataKey = muse::draw::FontDataKey;

    inline void set_default_font(Font::Type type, const FontDataKey &key) { return database_->set_default_font(type, key); }

    inline void insert_substitution(loia::StrView f1, loia::StrView substitute_name) {
        return database_->insert_substitution(f1, substitute_name);
    }

    inline void remove_substitutions(loia::StrView f1, loia::Span<const loia::String> substitute_names) {
        return database_->remove_substitutions(f1, substitute_names);
    }

    inline int add_font(const FontDataKey &key, loia::StrView path) { return database_->add_font(key, path); }

    inline int add_font(const FontDataKey &key, muse::io::IODevice &device) { return database_->add_font(key, device); }

    inline void remove_font(const FontDataKey &key) { return database_->remove_font(key); }

    inline loia::u64 revision() const { return database_->revision(); }

    inline explicit RuntimeFontsDatabase(loia::Arc<const ActiveTable> active) : active_(loia::move(active)) {}

    ~RuntimeFontsDatabase() = default;

    inline void publish(loia::Arc<const ActiveTable> active) noexcept { active_.swap(active); }

    inline loia::Arc<const ActiveTable> active_table() const { return active_; }

    inline muse::draw::FontDataKey actual_font(const muse::draw::FontDataKey &require_key, muse::draw::Font::Type type) const {
        if (const FontRecord *exact = find_record(*active_, require_key)) {
            return exact->key;
        }

        const muse::draw::FontDataKey base_key = database_->actual_font(require_key, type);
        if (const FontRecord *overridden = find_record(*active_, base_key)) {
            return overridden->key;
        }

        // Built-in families keep priority; only a family the upstream database
        // cannot provide at all falls back to its registered runtime face.
        // FontsEngine normalises Undefined/Unknown to Text before querying, so
        // this fallback must not apply to symbol/music faces.
        if (type == muse::draw::Font::Type::TEXT && base_key.family() != require_key.family()) {
            if (const FontRecord *fallback = find_regular_family_fallback(*active_, require_key)) {
                return fallback->key;
            }
        }

        // Only the upstream database's own default fallback is accepted here
        // when no registered face can represent the requested family.
        return base_key;
    }

    inline loia::Vec<muse::draw::FontDataKey> substitution_fonts(const muse::draw::FontDataKey &require_key) const {
        loia::Vec<muse::draw::FontDataKey> result = database_->substitution_fonts(require_key);
        // 5.0 keys the substitution list by family instead of by font type, so
        // the 4.7.6 rule "every registered runtime face is a text fallback" has
        // no type to gate on. Keep the registered faces as extra glyph-fallback
        // candidates: the primary face is always tried first, so this only
        // changes codepoints it cannot render (for example CJK text in a score
        // that names a Latin-only family).
        result.reserve(result.size() + active_->size());
        for (const FontRecord &record : *active_) {
            if (loia::find(result.begin(), result.end(), record.key) == result.end()) {
                result.push_back(record.key);
            }
        }
        return result;
    }

    inline muse::draw::FontData font_data(const muse::draw::FontDataKey &require_key, muse::draw::Font::Type type) const {
        const muse::draw::FontDataKey actual_key = actual_font(require_key, type);
        if (const FontRecord *record = find_record(*active_, actual_key)) {
            muse::draw::FontData data;
            data.key = record->key;
            data.data = {(*record->bytes)->data(), (*record->bytes)->size()};
            return data;
        }
        return database_->font_data(require_key, type);
    }

    // Cairo surfaces/cache entries can outlive the engine registry. Their spans
    // retain only the individual font bytes, without copying or holding the
    // entire built-in font database alive.
    inline loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> retain_font(const FontDataKey &key) const {
        if (const FontRecord *record = find_record(*active_, key)) return record->bytes;
        return database_->font_bytes(key);
    }

private:
    loia::Box<muse::draw::FontsDatabase> database_ = loia::make_box<muse::draw::FontsDatabase>();
    loia::Arc<const ActiveTable> active_;
};
} // namespace music

// === fontsengine ===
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

export namespace muse::draw {
struct FontFaceFT;

struct FontsEngine {
private:
    music::RuntimeFontsDatabase &database_;
    mutable loia::u64 database_revision_ = 0;

public:
    explicit FontsEngine(music::RuntimeFontsDatabase &database);

    ~FontsEngine();

    void clear_loaded_faces();

    double line_spacing(const Font &f) const;
    double x_height(const Font &f) const;
    double height(const Font &f) const;
    double cap_height(const Font &f) const;
    double ascent(const Font &f) const;
    double descent(const Font &f) const;

    double underline_pos(const Font &f) const;
    double line_width(const Font &f) const;
    double strike_out_pos(const Font &f) const;

    bool in_font(const Font &f, char32_t ucs4) const;

    double horizontal_advance(const Font &f, const char32_t &ch) const;
    double horizontal_advance(const Font &f, loia::Span<const char32_t> text) const;

    RectF bounding_rect(const Font &f, const char32_t &ch) const;
    RectF bounding_rect(const Font &f, loia::Span<const char32_t> text) const;
    RectF tight_bounding_rect(const Font &f, loia::Span<const char32_t> text) const;

private:

    struct TextBlock {
        const char32_t *text = nullptr;
        int lenght = 0;
    };

    struct FontFaceTextBlock {
        TextBlock text;
        const FontFaceFT *face = nullptr;
    };

    struct RequireFace {
        FontFaceFT *face = nullptr; // real loaded face
        loia::Vec<FontFaceFT *> subtitution_faces;
        FaceKey require_key;         // require face
        FontDataKey actual_data_key; // resolved face

        bool is_symbol_mode() const;
        double pixel_scale() const;
        double pixel_scale_for(const FontFaceFT *loaded_face) const;
    };

    RequireFace *font_face(const Font &f, bool is_symbol_mode = false) const;
    FontFaceFT *font_face_by_actual_data_key(const FontDataKey &actual_data_key, Font::Type type, int loaded_pixel_size,
                                             bool is_symbol_mode) const;

    loia::Vec<FontFaceTextBlock> split_text_by_font_faces(const RequireFace *rf, const TextBlock &text) const;

    mutable loia::Vec<loia::Box<FontFaceFT>> loaded_faces_;
    mutable loia::Vec<loia::Box<RequireFace>> required_faces_;
};
} // namespace muse::draw

// === fonts_engine_proxy ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace music {
struct RuntimeCacheStore;

struct RuntimeFontsOwner {
    loia::ThreadId owner = loia::this_thread::id();
    bool installed = true;

    inline void check() const noexcept {
        if (!installed) {
            loia::panic("Runtime font services are not installed");
        }
        if (loia::this_thread::id() != owner) {
            loia::panic("Runtime font services called from a non-owner thread");
        }
    }
};

struct RuntimeFontsEngine {
    inline RuntimeFontsEngine(const RuntimeFontsOwner &owner, loia::Arc<RuntimeCacheStore> cache_store,
                              loia::Box<muse::draw::FontsEngine> engine)
        : owner_(owner), cache_store_(loia::move(cache_store)), engine_(loia::move(engine)) {}

    inline ~RuntimeFontsEngine() {
        engine_.reset();
        cache_store_.reset();
    }

    // The caller has already checked ownership and prepared the new engine.
    // Replacing the engine drops every upstream cached face, so replacements
    // and reactivations cannot keep using the old face.
    inline void set_engine(loia::Optional<loia::Box<muse::draw::FontsEngine>> engine) noexcept { engine_ = loia::move(engine); }

    inline void clear_loaded_faces() {
        owner_.check();
        if (engine_) {
            (*engine_)->clear_loaded_faces();
        }
    }

    inline double line_spacing(const muse::draw::Font &f) const { return engine()->line_spacing(f); }

    inline double x_height(const muse::draw::Font &f) const { return engine()->x_height(f); }

    inline double height(const muse::draw::Font &f) const { return engine()->height(f); }

    inline double cap_height(const muse::draw::Font &f) const { return engine()->cap_height(f); }

    inline double ascent(const muse::draw::Font &f) const { return engine()->ascent(f); }

    inline double descent(const muse::draw::Font &f) const { return engine()->descent(f); }

    inline double underline_pos(const muse::draw::Font &f) const { return engine()->underline_pos(f); }

    inline double line_width(const muse::draw::Font &f) const { return engine()->line_width(f); }

    inline double strike_out_pos(const muse::draw::Font &f) const { return engine()->strike_out_pos(f); }

    inline bool in_font(const muse::draw::Font &f, char32_t ucs4) const { return engine()->in_font(f, ucs4); }

    inline double horizontal_advance(const muse::draw::Font &f, const char32_t &ch) const { return engine()->horizontal_advance(f, ch); }

    inline double horizontal_advance(const muse::draw::Font &f, loia::Span<const char32_t> text) const {
        return engine()->horizontal_advance(f, text);
    }

    inline muse::RectF bounding_rect(const muse::draw::Font &f, const char32_t &ch) const { return engine()->bounding_rect(f, ch); }

    inline muse::RectF bounding_rect(const muse::draw::Font &f, loia::Span<const char32_t> text) const {
        return engine()->bounding_rect(f, text);
    }

    inline muse::RectF tight_bounding_rect(const muse::draw::Font &f, loia::Span<const char32_t> text) const {
        return engine()->tight_bounding_rect(f, text);
    }

private:
    inline const muse::draw::FontsEngine *engine() const {
        owner_.check();
        if (!engine_) {
            loia::panic("Runtime font engine is not initialized");
        }
        return engine_->get();
    }

    const RuntimeFontsOwner &owner_;
    loia::Optional<loia::Arc<RuntimeCacheStore>> cache_store_;
    loia::Optional<loia::Box<muse::draw::FontsEngine>> engine_;
};
} // namespace music

// === fontprovider ===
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

export namespace muse::draw {
struct FontProvider {

private:
    music::RuntimeFontsDatabase &database_;
    music::RuntimeFontsEngine &engine_;

public:
    inline FontProvider(music::RuntimeFontsDatabase &database, music::RuntimeFontsEngine &engine) : database_(database), engine_(engine) {}

    int add_symbol_font(loia::StrView family, loia::StrView path);
    int add_symbol_font(loia::StrView family, io::IODevice &device);

    double line_spacing(const Font &f) const;
    double x_height(const Font &f) const;
    double height(const Font &f) const;
    double cap_height(const Font &f) const;
    double ascent(const Font &f) const;
    double descent(const Font &f) const;

    double underline_pos(const Font &f) const;
    double line_width(const Font &f) const;
    double strike_out_pos(const Font &f) const;

    bool in_font(const Font &f, char32_t ucs4) const;

    // Text
    double horizontal_advance(const Font &f, loia::StrView string) const;
    // The string overload for text already in code points: shaped, with fallback faces.
    double horizontal_advance(const Font &f, loia::Span<const char32_t> text) const;
    // The nominal glyph advance in the primary face only.
    double horizontal_advance(const Font &f, char32_t ucs4) const;

    RectF bounding_rect(const Font &f, loia::StrView string) const;
    RectF bounding_rect(const Font &f, char32_t ucs4) const;

    RectF tight_bounding_rect(const Font &f, loia::StrView string) const;
};
} // namespace muse::draw

// === fontmetrics ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export namespace muse::draw {
struct FontMetrics {
    FontMetrics(const Font &font);

    // FontMetrics is a value type constructed throughout layout without an owner
    // to carry a provider, so EngineContext binds its font provider here for its
    // lifetime; null outside it.
    static void set_provider(FontProvider *provider);

    double line_spacing() const;
    double x_height() const;
    double height() const;
    double cap_height() const;
    double ascent() const;
    double descent() const;

    double underline_pos() const;
    double line_width() const;
    double strike_out_pos() const;

    double width(loia::StrView string) const;
    double width(char32_t ch) const;

    double horizontal_advance(loia::StrView string) const;
    double horizontal_advance(char32_t ucs4) const;

    RectF bounding_rect(loia::StrView string) const;
    RectF bounding_rect(char32_t ucs4) const;

    RectF tight_bounding_rect(loia::StrView string) const;
    RectF tight_bounding_rect(char32_t ch) const;

    bool in_font(char32_t ucs4) const;

    static double width(const Font &f, loia::StrView string);
    static RectF bounding_rect(const Font &f, loia::StrView string);
    static RectF tight_bounding_rect(const Font &f, loia::StrView string);
    static double ascent(const Font &f);
    static double cap_height(const Font &f);

private:
    static FontProvider *font_provider();

    Font font_;
};
} // namespace muse::draw

// === cairo_font_cache ===
export namespace music {
struct RuntimeFontsDatabase;
} // namespace music

export namespace muse::draw {

// Used by painters on the runtime's owner thread.
struct CairoFontCache {
    explicit CairoFontCache(const music::RuntimeFontsDatabase &fonts);
    ~CairoFontCache();

    CairoFontCache(const CairoFontCache &) = delete;
    CairoFontCache &operator=(const CairoFontCache &) = delete;

private:
    friend struct Painter;
    struct Impl;
    loia::Box<Impl> impl_;
};

} // namespace muse::draw

// === painter ===
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

export extern "C" {
    struct _cairo;
    typedef struct _cairo cairo_t;
}

export namespace muse::draw {
struct CairoFontCache;

struct PainterError {
    enum class Kind : loia::u8 { None, InvalidArgument, Runtime, Cancelled, Limit };
    Kind kind = Kind::None;
    loia::String message;

    [[nodiscard]] inline explicit operator bool() const noexcept { return kind != Kind::None; }
};

struct Painter {
    // Ownership of context stays with the caller; both context and fonts must
    // outlive this Painter. device_dpi is the logical DPI of the Cairo target
    // (1200 for MuseScore engraving coordinates).
    Painter(cairo_t *context, CairoFontCache &fonts, double device_dpi = 1200.0);
    ~Painter();

    Painter(const Painter &) = delete;
    Painter &operator=(const Painter &) = delete;

    cairo_t *cairo_context() const;

    bool is_active() const;
    bool end_draw();

    [[nodiscard]] bool has_error() const noexcept;
    [[nodiscard]] const PainterError &error() const noexcept;
    void set_error(PainterError::Kind kind, loia::StrView message) noexcept;

    void set_antialiasing(bool arg);
    void set_composition_mode(CompositionMode mode);

    void set_font(const Font &font);
    const Font &font() const;

    void set_pen(const Pen &pen);
    inline void set_pen(const Color &color);
    void set_no_pen();
    const Pen &pen() const;

    void set_brush(const Brush &brush);
    const Brush &brush() const;

    void set_world_transform(const Transform &matrix, bool combine = false);
    const Transform &world_transform() const;
    void scale(double sx, double sy);
    void rotate(double angle);
    void translate(double dx, double dy);
    inline void translate(const PointF &offset);

    RectF window() const;
    void set_window(const RectF &window);
    RectF viewport() const;
    void set_viewport(const RectF &viewport);

    void save();
    void restore();

    double device_logical_dpi() const;

    void fill_path(const PainterPath &path, const Brush &brush);
    void draw_path(const PainterPath &path);
    void stroke_path(const PainterPath &path, const Pen &pen);

    void draw_lines(const LineF *lines, loia::usize line_count);
    void draw_lines(const PointF *point_pairs, loia::usize line_count);
    inline void draw_line(const LineF &line);
    inline void draw_line(const PointF &p1, const PointF &p2);
    inline void draw_line(double x1, double y1, double x2, double y2);
    inline void draw_lines(loia::Span<const LineF> lines);

    inline void draw_rect(const RectF &rect);
    inline void draw_rect(double x1, double y1, double w, double h);

    void draw_rects(const RectF *rects, loia::usize rect_count);

    void draw_rounded_rect(const RectF &rect, double x_radius, double y_radius);

    void draw_ellipse(const RectF &rect);
    inline void draw_ellipse(const PointF &center, double rx, double ry);

    void draw_polyline(const PointF *points, loia::usize point_count);
    inline void draw_polyline(const PolygonF &polyline);

    void draw_polygon(const PointF *points, loia::usize point_count, FillRule fill_rule = FillRule::ODD_EVEN_FILL);
    inline void draw_polygon(const PolygonF &polygon, FillRule fill_rule = FillRule::ODD_EVEN_FILL);

    void draw_convex_polygon(const PointF *points, loia::usize point_count);
    inline void draw_convex_polygon(const PolygonF &polygon);

    void draw_arc(const RectF &rect, int a, int alen);

    void draw_text(const PointF &point, loia::StrView text);
    inline void draw_text(double x, double y, loia::StrView text);

    void draw_text(const RectF &rect, Alignment alignment, TextFlags text_flags, loia::StrView text);

    void draw_symbol(const PointF &point, char32_t ucs4_code);

    void fill_rect(const RectF &rect, const Brush &brush);

    void draw_pixmap(const PointF &point, const Pixmap &pm);

    bool has_clipping() const;

    void set_clip_rect(const RectF &rect);
    void set_mask(const RectF &background, loia::Span<const RectF> mask_rects);
    void set_clipping(bool enable);

private:
    void apply_font_size_scaling();

    struct Impl;
    loia::Box<Impl> impl_;
};

inline void Painter::set_pen(const Color &color) { set_pen(Pen(color.is_valid() ? color : Color::black)); }

inline void Painter::translate(const PointF &offset) { translate(offset.x(), offset.y()); }

inline void Painter::draw_line(const LineF &l) { draw_lines(&l, 1); }

inline void Painter::draw_line(const PointF &p1, const PointF &p2) { draw_line(LineF(p1, p2)); }

inline void Painter::draw_line(double x1, double y1, double x2, double y2) {
    LineF l(PointF(x1, y1), PointF(x2, y2));
    draw_lines(&l, 1);
}

inline void Painter::draw_lines(loia::Span<const LineF> lines) { draw_lines(lines.data(), lines.size()); }

inline void Painter::draw_rect(const RectF &rect) { draw_rects(&rect, 1); }

inline void Painter::draw_rect(double x, double y, double w, double h) {
    RectF r(x, y, w, h);
    draw_rects(&r, 1);
}

inline void Painter::draw_ellipse(const PointF &center, double rx, double ry) {
    draw_ellipse(RectF(center.x() - rx, center.y() - ry, 2 * rx, 2 * ry));
}

inline void Painter::draw_polyline(const PolygonF &polyline) { draw_polyline(polyline.data(), polyline.size()); }

inline void Painter::draw_polygon(const PolygonF &polygon, FillRule fill_rule) { draw_polygon(polygon.data(), polygon.size(), fill_rule); }

inline void Painter::draw_convex_polygon(const PolygonF &poly) { draw_convex_polygon(poly.data(), poly.size()); }

inline void Painter::draw_text(double x, double y, loia::StrView text) { draw_text(PointF(x, y), text); }
} // namespace muse::draw
