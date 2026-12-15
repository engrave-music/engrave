// SPDX-License-Identifier: GPL-3.0-only
export module engrave.draw:fonts;

import :types;
import loia;
import engrave.base;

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

export namespace engrave::base::draw {
using f26dot6_t = long; // A signed 26.6 fixed-point type used for vectorial pixel coordinates.

inline long to_f26d6(float v) { return static_cast<long>(v * 64); }

inline double from_f26d6(f26dot6_t v) { return static_cast<double>(v) / 64.0; }

using FBBox = RectX<f26dot6_t>;

struct ShapedGlyph {
    glyph_idx_t idx = 0;
    f26dot6_t x_advance = 0.;
    loia::u32 cluster = 0;
};

} // namespace engrave::base::draw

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

export namespace engrave::base::draw {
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
} // namespace engrave::base::draw

// === fontregistry ===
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

export namespace engrave::base::draw {
struct ParsedFontMeta {
    loia::String family;
    bool bold = false;
    bool italic = false;
};

loia::Expected<ParsedFontMeta, loia::String> inspect_font_bytes(loia::Span<const loia::u8> bytes, loia::StrView source_path);

struct FontRegistry {
    FontRegistry() = default;

    void set_default_font(Font::Type type, const FontDataKey &key);
    void insert_substitution(loia::StrView f1, loia::StrView substitute_name);
    void remove_substitutions(loia::StrView f1, loia::Span<const loia::String> substitute_names);

    int add_font(const FontDataKey &key, loia::StrView path);
    int add_font(const FontDataKey &key, engrave::base::io::IODevice &device);
    void remove_font(const FontDataKey &key);

    // Inserts or replaces the runtime override for exact `key` and bumps `revision_`.
    void set_runtime_font(const FontDataKey &key, loia::Arc<const loia::Vec<loia::u8>> bytes);

    FontDataKey actual_font(const FontDataKey &require_key, Font::Type type) const;
    loia::Vec<FontDataKey> substitution_fonts(const FontDataKey &require_key) const;
    FontData font_data(const FontDataKey &require_key, Font::Type type) const;
    // Cairo surfaces/cache entries can outlive the engine registry. Their spans
    // retain only the individual font bytes, without copying or holding the
    // entire built-in font registry alive.
    loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> retain_font(const FontDataKey &key) const;

    loia::u64 revision() const;

private:
    struct FontInfo {
        int id = -1;
        FontDataKey key;
        loia::Span<const loia::u8> bytes;
        loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> owner;

        inline bool valid() const { return id > -1; }
    };

    struct RuntimeEntry {
        FontDataKey key;
        loia::Arc<const loia::Vec<loia::u8>> bytes;
    };

    int add_font_bytes(const FontDataKey &key, loia::Vec<loia::u8> data);
    const FontDataKey &default_font(Font::Type type) const;
    const FontInfo &font_info(const FontDataKey &key) const;
    FontDataKey builtin_actual_font(const FontDataKey &require_key, Font::Type type) const;
    const RuntimeEntry *find_runtime(const FontDataKey &key) const;
    const RuntimeEntry *find_regular_family_fallback(const FontDataKey &key) const;

    loia::SegmentedHashMap<Font::Type, FontDataKey> defaults_;
    loia::HashMap<FontDataKey, loia::Vec<FontDataKey>, FontDataKeyHash> family_substitutions_;
    loia::HashMap<FontDataKey, FontInfo, FontDataKeyHash> fonts_;
    loia::Vec<RuntimeEntry> runtime_fonts_;
    // Stable resource storage, including retired versions borrowed by old faces.
    // Every FontEngine/FontFaceFT using this registry must be destroyed first.
    loia::Vec<loia::Arc<const loia::Vec<loia::u8>>> font_bytes_;
    loia::u64 revision_ = 0;
    int font_id_ = -1;
};
} // namespace engrave::base::draw

// === fontengine ===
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

export namespace engrave::base::draw {
struct FontFaceFT;

struct FontEngine {
    explicit FontEngine(FontRegistry &registry);
    ~FontEngine();

    FontEngine(const FontEngine &) = delete;
    FontEngine &operator=(const FontEngine &) = delete;

    int add_symbol_font(loia::StrView family, loia::StrView path);
    int add_symbol_font(loia::StrView family, engrave::base::io::IODevice &device);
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

    // Text
    double horizontal_advance(const Font &f, loia::StrView string) const;
    // The string overload for text already in code points: shaped, with fallback faces.
    double horizontal_advance(const Font &f, loia::Span<const char32_t> text) const;
    // The nominal glyph advance in the primary face only.
    double horizontal_advance(const Font &f, char32_t ucs4) const;

    RectF bounding_rect(const Font &f, loia::StrView string) const;
    RectF bounding_rect(const Font &f, loia::Span<const char32_t> text) const;
    RectF bounding_rect(const Font &f, char32_t ucs4) const;

    RectF tight_bounding_rect(const Font &f, loia::StrView string) const;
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

    void check_owner_thread() const noexcept;
    RequireFace *font_face(const Font &f, bool is_symbol_mode = false) const;
    FontFaceFT *font_face_by_actual_data_key(const FontDataKey &actual_data_key, Font::Type type, int loaded_pixel_size,
                                             bool is_symbol_mode) const;

    loia::Vec<FontFaceTextBlock> split_text_by_font_faces(const RequireFace *rf, const TextBlock &text) const;

    FontRegistry &registry_;
    loia::ThreadId owner_thread_ = loia::this_thread::id();
    mutable loia::u64 database_revision_ = 0;
    mutable loia::Vec<loia::Box<FontFaceFT>> loaded_faces_;
    mutable loia::Vec<loia::Box<RequireFace>> required_faces_;
};
} // namespace engrave::base::draw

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

export namespace engrave::base::draw {
struct FontMetrics {
    FontMetrics(const Font &font);

    // FontMetrics is a value type constructed throughout layout without an owner
    // to carry an engine, so EngineContext binds its font engine here for its
    // lifetime; null outside it.
    static void set_provider(FontEngine *provider);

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
    static FontEngine *font_provider();

    Font font_;
};
} // namespace engrave::base::draw

// === cairo_font_cache ===
export namespace engrave::base::draw {

// Used by painters on the runtime's owner thread.
struct CairoFontCache {
    explicit CairoFontCache(const FontRegistry &fonts);
    ~CairoFontCache();

    CairoFontCache(const CairoFontCache &) = delete;
    CairoFontCache &operator=(const CairoFontCache &) = delete;

private:
    friend struct Painter;
    struct Impl;
    loia::Box<Impl> impl_;
};

} // namespace engrave::base::draw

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

export namespace engrave::base::draw {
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
} // namespace engrave::base::draw
