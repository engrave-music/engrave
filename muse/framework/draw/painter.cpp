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

module;

#include <cairo/cairo-ft.h>
#include <cairo/cairo.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "muse/macros/global.h"

module muse.draw;

import loia;
import muse.draw.harfbuzz;
import muse.global;

#include "internal/fontfaceutils.inc"

namespace muse::draw {
namespace {

bool is_finite(double v) { return loia::is_finite(v); }

bool finite_rect(const RectF &r) { return is_finite(r.x()) && is_finite(r.y()) && is_finite(r.width()) && is_finite(r.height()); }

bool finite_point(const PointF &p) { return is_finite(p.x()) && is_finite(p.y()); }

bool finite_transform(const Transform &t) {
    return is_finite(t.m11()) && is_finite(t.m12()) && is_finite(t.m13()) && is_finite(t.m21()) && is_finite(t.m22()) &&
           is_finite(t.m23()) && is_finite(t.m31()) && is_finite(t.m32()) && is_finite(t.m33());
}

bool is_space_char(char32_t c) { return muse::text_ops::is_unicode_space(c); }

void unique_coordinates(loia::Vec<double> &values) {
    loia::sort(values.begin(), values.end());
    if (values.empty()) return;
    loia::usize write = 1;
    for (loia::usize read = 1; read < values.size(); ++read) {
        const double a = values[write - 1];
        const double b = values[read];
        if (loia::abs(a - b) > 1e-9 * loia::max(1.0, loia::max(loia::abs(a), loia::abs(b)))) {
            values[write++] = b;
        }
    }
    values.resize(write);
}

// Exact (floating-point) rectangle subtraction on a rectilinear grid. The
// result is a set of disjoint rectangles representing background minus the
// union of masks, keeping PDF/SVG clipping vector-accurate instead of snapping
// to integer device pixels.
loia::Vec<cairo_rectangle_t> subtract_rects(const cairo_rectangle_t &background, loia::Span<const cairo_rectangle_t> masks) {
    loia::Vec<cairo_rectangle_t> result;
    if (!(background.width > 0.0) || !(background.height > 0.0)) {
        return result;
    }

    const double background_top = background.y;
    const double background_bottom = background.y + background.height;

    loia::Vec<double> ys;
    ys.push_back(background_top);
    ys.push_back(background_bottom);
    for (const cairo_rectangle_t &mask : masks) {
        if (!(mask.width > 0.0) || !(mask.height > 0.0)) {
            continue;
        }
        const double top = loia::max(background_top, mask.y);
        const double bottom = loia::min(background_bottom, mask.y + mask.height);
        if (bottom > top) {
            ys.push_back(top);
            ys.push_back(bottom);
        }
    }
    unique_coordinates(ys);
    if (ys.size() < 2) {
        return result;
    }

    const double background_left = background.x;
    const double background_right = background.x + background.width;

    loia::FlatMap<loia::Pair<double, double>, loia::usize> previous_spans;
    for (loia::usize yi = 0; yi + 1 < ys.size(); ++yi) {
        const double y0 = ys[yi];
        const double y1 = ys[yi + 1];
        if (!(y1 > y0)) {
            continue;
        }

        const double cy = (y0 + y1) / 2.0;
        loia::Vec<loia::Pair<double, double>> blocked;
        for (const cairo_rectangle_t &mask : masks) {
            if (mask.width <= 0.0 || mask.height <= 0.0) {
                continue;
            }
            if (cy >= mask.y && cy <= mask.y + mask.height) {
                blocked.push_back({mask.x, mask.x + mask.width});
            }
        }
        loia::sort(blocked.begin(), blocked.end());

        loia::Vec<loia::Pair<double, double>> merged;
        for (const loia::Pair<double, double> &interval : blocked) {
            if (merged.empty() || interval.first > merged.back().second) {
                merged.push_back(interval);
            } else {
                merged.back().second = loia::max(merged.back().second, interval.second);
            }
        }

        loia::FlatMap<loia::Pair<double, double>, loia::usize> current_spans;
        auto emit_run = [&](double x0, double x1) {
            if (!(x1 > x0)) {
                return;
            }
            const loia::Pair<double, double> span{x0, x1};
            auto previous = previous_spans.find(span);
            if (previous != previous_spans.end()) {
                cairo_rectangle_t &rect = result[previous->second];
                if (loia::abs(rect.y + rect.height - y0) <= 1e-9 * loia::max(1.0, loia::abs(y0))) {
                    rect.height = y1 - rect.y;
                    current_spans[span] = previous->second;
                    return;
                }
            }
            cairo_rectangle_t rect;
            rect.x = x0;
            rect.y = y0;
            rect.width = x1 - x0;
            rect.height = y1 - y0;
            result.push_back(rect);
            current_spans[span] = result.size() - 1;
        };

        double cursor = background_left;
        for (const loia::Pair<double, double> &interval : merged) {
            if (interval.second <= cursor) {
                continue;
            }
            if (interval.first > cursor) {
                emit_run(cursor, loia::min(interval.first, background_right));
            }
            cursor = loia::max(cursor, interval.second);
            if (cursor >= background_right) {
                break;
            }
        }
        if (cursor < background_right) {
            emit_run(cursor, background_right);
        }

        previous_spans = loia::move(current_spans);
    }

    return result;
}

loia::String normalize_text(loia::StrView in, bool expand_tabs) {
    loia::String out;
    out.reserve(in.size());
    for (loia::usize i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c == '\r') {
            if (i + 1 < in.size() && in[i + 1] == '\n') {
                ++i;
            }
            out.push_back('\n');
        } else if (c == '\t' && expand_tabs) {
            out.append_repeated(' ', 8);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

loia::Vec<loia::String> split_paragraphs(loia::StrView text) {
    loia::Vec<loia::String> out;
    loia::usize start = 0;
    for (loia::usize i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            out.push_back(loia::String(text.substr(start, i - start)));
            start = i + 1;
        }
    }
    out.push_back(loia::String(text.substr(start)));
    return out;
}

loia::String join_with_spaces(loia::Span<const loia::String> paragraphs) {
    loia::String out;
    for (loia::usize i = 0; i < paragraphs.size(); ++i) {
        if (i > 0) {
            out.push_back(' ');
        }
        out += paragraphs[i];
    }
    return out;
}

loia::u64 fnv1a(const loia::u8 *data, loia::usize size) {
    loia::u64 h = 1469598103934665603ull;
    for (loia::usize i = 0; i < size; ++i) {
        h ^= static_cast<loia::u64>(data[i]);
        h *= 1099511628211ull;
    }
    return h;
}

struct PngReadClosure {
    const loia::u8 *data = nullptr;
    loia::usize size = 0;
    loia::usize pos = 0;
};

cairo_status_t read_png_stream(void *closure, unsigned char *data, unsigned int length) {
    PngReadClosure *c = static_cast<PngReadClosure *>(closure);
    if (!c || !data) {
        return CAIRO_STATUS_READ_ERROR;
    }
    if (length > c->size - c->pos) {
        return CAIRO_STATUS_READ_ERROR;
    }
    loia::mem_copy(data, c->data + c->pos, length);
    c->pos += length;
    return CAIRO_STATUS_SUCCESS;
}

struct CairoStateGuard {
    explicit CairoStateGuard(cairo_t *context) : cr(context) { cairo_save(cr); }

    ~CairoStateGuard() { cairo_restore(cr); }

    CairoStateGuard(const CairoStateGuard &) = delete;
    CairoStateGuard &operator=(const CairoStateGuard &) = delete;

    cairo_t *cr;
};

struct FtLibrary {
    FT_Library raw = nullptr;

    explicit FtLibrary(FT_Library lib) noexcept : raw(lib) {}

    ~FtLibrary() {
        if (raw) FT_Done_FreeType(raw);
    }

    FtLibrary(const FtLibrary &) = delete;
    FtLibrary &operator=(const FtLibrary &) = delete;
};

struct FtFaceEntry {
    loia::Optional<loia::Arc<FtLibrary>> library;
    FontDataKey key;
    loia::Span<const loia::u8> data;
    loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> resource_owner;
    loia::Vec<loia::u8> owned_bytes;
    FT_Face ft = nullptr;
    hb_face_t *hb = nullptr;
    unsigned int ft_upem = 1000;
    unsigned int hb_upem = 1000;
    int ascender = 0;
    int descender = 0;
    int height = 0;
    int underline_position_value = 0;
    int underline_thickness_value = 0;
    loia::Array<FT_Face, 4> variant_faces{};

    ~FtFaceEntry() {
        for (FT_Face variant : variant_faces) {
            if (variant) FT_Done_Face(variant);
        }
        if (hb) {
            hb_face_destroy(hb);
            hb = nullptr;
        }
        if (ft) {
            FT_Done_Face(ft);
            ft = nullptr;
        }
    }
};

struct CachedFont {
    CachedFont() = default;
    CachedFont(const CachedFont &) = delete;
    CachedFont &operator=(const CachedFont &) = delete;

    loia::Arc<FtFaceEntry> entry = loia::make_arc<FtFaceEntry>();
    mutable loia::Array<cairo_font_face_t *, 4> cairo_faces{};

    ~CachedFont() {
        for (cairo_font_face_t *face : cairo_faces) {
            if (face) cairo_font_face_destroy(face);
        }
    }

    loia::Expected<cairo_font_face_t *, loia::String> cairo_face(bool synth_bold, bool synth_italic) const {
        const loia::usize index = (synth_bold ? 1u : 0u) | (synth_italic ? 2u : 0u);
        cairo_font_face_t *&slot = cairo_faces[index];
        if (slot) {
            return slot;
        }

        // Cairo can reuse a face for the same FT_Face; synthesis flags must not
        // mutate the face used by a previously rendered plain style.
        FT_Face &variant = entry->variant_faces[index];
        if (!variant && FT_New_Memory_Face((*entry->library)->raw, entry->data.data(), static_cast<FT_Long>(entry->data.size()),
                                           entry->ft->face_index, &variant) != 0) {
            return loia::err(loia::String("Painter: cannot create independent font style face"));
        }
        auto owner = loia::make_box<loia::Arc<FtFaceEntry>>(entry);
        cairo_font_face_t *face = cairo_ft_font_face_create_for_ft_face(variant, 0);
        cairo_status_t status = cairo_font_face_status(face);
        if (status != CAIRO_STATUS_SUCCESS) {
            cairo_font_face_destroy(face);
            return loia::err(loia::format("Painter: cannot create Cairo FT font face: {}", cairo_status_to_string(status)));
        }

        if (synth_bold || synth_italic) {
            unsigned int flags = 0;
            if (synth_bold) {
                flags |= CAIRO_FT_SYNTHESIZE_BOLD;
            }
            if (synth_italic) {
                flags |= CAIRO_FT_SYNTHESIZE_OBLIQUE;
            }
            cairo_ft_font_face_set_synthesize(face, flags);
            status = cairo_font_face_status(face);
            if (status != CAIRO_STATUS_SUCCESS) {
                cairo_font_face_destroy(face);
                return loia::err(loia::format("Painter: cannot configure synthesized font face: {}", cairo_status_to_string(status)));
            }
        }

        // Scaled fonts can keep the Cairo face alive after the cache drops its
        // reference. The user data holds the FT resources without a cycle.
        static cairo_user_data_key_t key;
        status = cairo_font_face_set_user_data(face, &key, owner.get(), [](void *data) {
            loia::ignore = loia::Box<loia::Arc<FtFaceEntry>>::from_raw(static_cast<loia::Arc<FtFaceEntry> *>(data));
        });
        if (status != CAIRO_STATUS_SUCCESS) {
            cairo_font_face_destroy(face);
            return loia::err(loia::format("Painter: cannot retain FT font resources: {}", cairo_status_to_string(status)));
        }
        loia::ignore = loia::move(owner).into_raw();
        slot = face;
        return slot;
    }
};

} // namespace

struct CairoFontCache::Impl {
    explicit Impl(const music::RuntimeFontsDatabase &fonts) : db(fonts) {}

    loia::Expected<loia::Arc<CachedFont>, loia::String> get(const Font &font) {
        const FontDataKey requested = data_key_for_font(font);
        if (!requested.valid()) {
            return loia::err(loia::String("Painter: text drawing requires a non-empty font family"));
        }

        // Match FontsEngine's interpretation of ordinary score text before
        // resolving a registered family's regular-style fallback.
        const Font::Type type = font.type() == Font::Type::UNDEFINED || font.type() == Font::Type::UNKNOWN ? Font::Type::TEXT : font.type();
        const CacheKey request_key{requested, type};

        const auto active = db.active_table();
        if (!active_ || active != *active_) {
            // A published registry can change both fallback resolution and the
            // bytes selected for an existing family/style. Only request aliases
            // expire; resolved faces remain alive for Cairo surfaces using them.
            by_request_.clear();
            active_ = active;
        }
        auto request_it = by_request_.find(request_key);
        if (request_it != by_request_.end()) {
            return request_it->second;
        }

        FontData font_data = db.font_data(requested, type);
        bool from_effect = false;
        if (!font_data.valid()) {
            const OnMissingFont::Request req{
                .family = requested.family().id().view(),
                .type = type,
                .bold = requested.bold(),
                .italic = requested.italic(),
            };
            if (auto fallback = loia::try_perform<OnMissingFont>(req); fallback && fallback->has_value() && (*fallback)->valid()) {
                font_data = **fallback;
                from_effect = true;
            } else {
                return loia::err(loia::format("Painter: music::RuntimeFontsDatabase returned no font data for family '{}'",
                                              requested.family().id().view()));
            }
        }

        const music::FontRecord *record = music::find_record(*active, font_data.key);
        const ActualKey actual_key{font_data.key, type, record ? record->bytes : loia::nullopt};
        if (!from_effect) {
            auto actual_it = by_actual_.find(actual_key);
            if (actual_it != by_actual_.end()) {
                by_request_.insert_or_assign(request_key, actual_it->second);
                return actual_it->second;
            }
        }

        if (!ft_library_) {
            FT_Library library = nullptr;
            if (FT_Init_FreeType(&library) != 0) {
                return loia::err(loia::String("Painter: FT_Init_FreeType failed"));
            }
            ft_library_ = loia::make_arc<FtLibrary>(library);
        }

        if (font_data.data.size() > static_cast<loia::usize>(loia::max_value<FT_Long>())) {
            return loia::err(loia::String("Painter: font file is too large for FreeType"));
        }

        auto cached = loia::make_arc<CachedFont>();
        auto &entry = cached->entry;
        entry->library = *ft_library_;
        entry->key = font_data.key;
        if (from_effect) {
            entry->owned_bytes = loia::Vec<loia::u8>::from_span(font_data.data);
            entry->data = loia::Span<const loia::u8>(entry->owned_bytes.data(), entry->owned_bytes.size());
        } else {
            entry->resource_owner = db.retain_font(font_data.key);
            entry->data = font_data.data;
        }
        if (entry->data.empty()) {
            return loia::err(loia::String("Painter: empty font file"));
        }

        FT_Error ft_error = new_matching_memory_face((*ft_library_)->raw, entry->data.data(), static_cast<FT_Long>(entry->data.size()),
                                                     font_data.key, &entry->ft);
        if (ft_error != 0 || !entry->ft) {
            return loia::err(loia::format("Painter: FT_New_Memory_Face failed for family '{}'", font_data.key.family().id().view()));
        }

        entry->ft_upem = entry->ft->units_per_EM ? static_cast<unsigned int>(entry->ft->units_per_EM) : 1000u;
        entry->ascender = static_cast<int>(entry->ft->ascender);
        entry->descender = static_cast<int>(entry->ft->descender);
        entry->height = static_cast<int>(entry->ft->height);
        entry->underline_position_value = static_cast<int>(entry->ft->underline_position);
        entry->underline_thickness_value = static_cast<int>(entry->ft->underline_thickness);

        entry->hb = hb_ft_face_create_referenced(entry->ft);
        if (!entry->hb) {
            return loia::err(loia::String("Painter: hb_ft_face_create_referenced failed"));
        }
        entry->hb_upem = hb_face_get_upem(entry->hb);
        if (!entry->hb_upem) {
            entry->hb_upem = entry->ft_upem;
        }

        if (!from_effect) {
            by_actual_.insert_or_assign(actual_key, cached);
            by_request_.insert_or_assign(request_key, cached);
        }
        return cached;
    }

private:
    using CacheKey = loia::Pair<FontDataKey, Font::Type>;

    // Retain immutable runtime byte identity so replacements get new faces,
    // reactivation reuses old faces, and an identity can never be recycled.
    struct ActualKey {
        FontDataKey key;
        Font::Type type;
        loia::Optional<loia::Arc<const loia::Vec<loia::u8>>> bytes;

        friend bool operator<(const ActualKey &a, const ActualKey &b) noexcept {
            if (a.key < b.key) return true;
            if (b.key < a.key) return false;
            if (a.type != b.type) return a.type < b.type;
            const auto *pa = a.bytes ? a.bytes->get() : nullptr;
            const auto *pb = b.bytes ? b.bytes->get() : nullptr;
            return reinterpret_cast<loia::uptr>(pa) < reinterpret_cast<loia::uptr>(pb);
        }
    };

    const music::RuntimeFontsDatabase &db;
    loia::Optional<loia::Arc<const music::ActiveTable>> active_;
    loia::Optional<loia::Arc<FtLibrary>> ft_library_;
    loia::FlatMap<ActualKey, loia::Arc<CachedFont>> by_actual_;
    loia::FlatMap<CacheKey, loia::Arc<CachedFont>> by_request_;
};

CairoFontCache::CairoFontCache(const music::RuntimeFontsDatabase &fonts) : impl_(loia::make_box<Impl>(fonts)) {}

CairoFontCache::~CairoFontCache() = default;

namespace {

struct ShapedLine {
    loia::String text;
    loia::Vec<cairo_glyph_t> glyphs;
    loia::Vec<unsigned int> clusters;
    double width = 0.0;
};

double ascent_for(const FtFaceEntry &entry, double pixel_size) {
    return loia::max(0.0, double(entry.ascender) * pixel_size / double(entry.ft_upem));
}

double descent_for(const FtFaceEntry &entry, double pixel_size) {
    return loia::max(0.0, -double(entry.descender) * pixel_size / double(entry.ft_upem));
}

double line_height_for(const FtFaceEntry &entry, double pixel_size) {
    const double asc = ascent_for(entry, pixel_size);
    const double desc = descent_for(entry, pixel_size);
    double height = double(entry.height) * pixel_size / double(entry.ft_upem);
    height = loia::max(height, asc + desc);
    if (!(height > 0.0)) {
        height = pixel_size;
    }
    return height;
}

} // namespace

struct Painter::Impl {
    struct State {
        Font font;
        Pen pen;
        Brush brush = Brush(BrushStyle::NO_BRUSH);
        RectF window;
        RectF viewport;
        bool is_vx_f = false;
        Transform view_transform;
        bool is_wx_f = true;
        Transform world_transform;
        Transform transform;
        bool antialiasing = false;
        CompositionMode composition = CompositionMode::SOURCE_OVER;
        bool clipping_enabled = true;
        bool has_user_clip = false;
        loia::Vec<cairo_rectangle_t> user_clip_rects;
    };

    struct CachedSurface {
        loia::usize size = 0;
        loia::u64 hash = 0;
        cairo_surface_t *surface = nullptr;
    };

    cairo_t *cr = nullptr;
    CairoFontCache &fonts;
    double dpi = 1200.0;
    bool active = true;
    State state;
    loia::Vec<State> stack;
    loia::Vec<cairo_rectangle_t> base_clip;
    // PDF/SVG surfaces may report CLIP_NOT_REPRESENTABLE even for an unclipped
    // context; in that case we conservatively assume the surface bounds.
    bool base_clip_known = true;
    loia::HashMap<unsigned int, CachedSurface> surfaces;
    PainterError error;

    // HarfBuzz output for one shaped code point, in font units (the shaping scale is
    // the face's units per em, so it does not depend on the font size).
    struct SymbolGlyph {
        unsigned int index = 0;
        int x_offset = 0;
        int y_offset = 0;
        int x_advance = 0;
        int y_advance = 0;
    };

    // Shaped code points of one face. The entry is held so its address, the key,
    // cannot be reused by another face while this painter lives.
    struct SymbolFace {
        loia::Arc<FtFaceEntry> entry;
        loia::HashMap<loia::u32, loia::Vec<SymbolGlyph>> shaped;
    };

    loia::Vec<SymbolFace> symbol_faces;
    // Font options by antialiasing state, created once and copied into the context.
    loia::Array<cairo_font_options_t *, 2> font_options{};

    Impl(cairo_t *context, CairoFontCache &font_cache, double device_dpi);
    ~Impl();

    [[nodiscard]] bool failed() const noexcept { return error.kind != PainterError::Kind::None; }

    void set_error(PainterError::Kind kind, loia::StrView message) noexcept {
        if (kind == PainterError::Kind::None || failed()) {
            return;
        }
        error.kind = kind;
        error.message = message;
    }

    bool end_draw();

    void set_antialiasing(bool arg);
    void set_composition_mode(CompositionMode mode);
    void set_font(const Font &font);
    void set_pen(const Pen &pen);
    void set_no_pen();
    void set_brush(const Brush &brush);

    void set_world_transform(const Transform &matrix, bool combine);
    void scale(double sx, double sy);
    void rotate(double angle);
    void translate(double dx, double dy);
    void set_window(const RectF &window);
    void set_viewport(const RectF &viewport);

    void save();
    void restore();

    void draw_path(const PainterPath &path);
    void draw_polygon(const PointF *points, loia::usize point_count, PolygonMode mode);
    void draw_text(const PointF &point, loia::StrView text);
    void draw_text(const RectF &rect, Alignment alignment, TextFlags text_flags, loia::StrView text);
    void draw_symbol(const PointF &point, char32_t ucs4_code);
    void draw_pixmap(const PointF &point, const Pixmap &pm);

    bool has_clipping() const;
    void set_clip_rect(const RectF &rect);
    void set_mask(const RectF &background, loia::Span<const RectF> mask_rects);
    void set_clipping(bool enable);

private:
    bool ensure_ok(const char *what);
    bool validate_affine(const Transform &transform);
    void apply_transform();
    void update_view_transform();
    void update_matrix();
    void set_source_color(const Color &color);
    loia::Optional<double> font_size_pixels(const Font &font);
    loia::Optional<loia::Arc<CachedFont>> face_for(const Font &font);

    void build_path(const PainterPath &path);
    bool apply_pen();
    bool apply_brush_source();

    loia::Optional<loia::Vec<RectF>> copy_clip_rects();
    loia::Optional<cairo_rectangle_t> device_bounds(const RectF &rect);
    bool reset_to_base_clip();
    bool apply_device_clip_rects(loia::Span<const cairo_rectangle_t> rects);
    void clear_user_clip();

    template <typename Emit>
    bool with_shaped_glyphs(const FtFaceEntry &entry, loia::StrView text, Emit emit);
    loia::Optional<ShapedLine> shape_text(const FtFaceEntry &entry, const Font &font, loia::StrView text);
    loia::Optional<double> measure_text(const FtFaceEntry &entry, const Font &font, loia::StrView text);
    loia::Vec<loia::String> wrap_paragraph(const FtFaceEntry &entry, const Font &font, loia::StrView paragraph, double max_width,
                                           bool anywhere);
    loia::Vec<ShapedLine> layout_lines(const FtFaceEntry &entry, const Font &font, loia::StrView text, const RectF &rect,
                                       TextFlags text_flags);
    bool apply_font_state(const CachedFont &cached, const Font &font, double pixel_size);
    const loia::Vec<SymbolGlyph> *shape_symbol(const CachedFont &cached, char32_t ucs4_code);
    void draw_symbol_glyphs(const CachedFont &cached, const Font &font, const PointF &point, char32_t ucs4_code);
    void draw_text_decorations(const FtFaceEntry &entry, const Font &font, double pixel_size, double x, double baseline, double width);
    void draw_shaped_line(const CachedFont &cached, const Font &font, const ShapedLine &line, double x, double baseline, bool justify,
                          double target_width);
    void draw_text_at_point(const Font &font, const PointF &point, loia::StrView text);
    void draw_text_in_rect(const Font &font, const RectF &rect, Alignment alignment, TextFlags text_flags, loia::StrView text);

    cairo_surface_t *pixmap_surface(const Pixmap &pm);
};

Painter::Impl::Impl(cairo_t *context, CairoFontCache &font_cache, double device_dpi) : cr(context), fonts(font_cache), dpi(device_dpi) {
    if (!cr) {
        set_error(PainterError::Kind::InvalidArgument, "Painter: cairo_t context must not be null");
        active = false;
        return;
    }
    if (!is_finite(dpi) || dpi <= 0.0) {
        set_error(PainterError::Kind::InvalidArgument, "Painter: device DPI must be a positive finite number");
        active = false;
        return;
    }

    const cairo_status_t status = cairo_status(cr);
    if (status != CAIRO_STATUS_SUCCESS) {
        set_error(PainterError::Kind::Runtime,
                  loia::format("Painter: cairo context is in error state: {}", cairo_status_to_string(status)));
        active = false;
        return;
    }

    state.font = Font();
    state.pen = Pen();
    state.brush = Brush(BrushStyle::NO_BRUSH);

    // Preserve the caller's existing transform on the supplied Cairo context.
    cairo_matrix_t initial_matrix;
    cairo_get_matrix(cr, &initial_matrix);
    const bool identity_matrix = initial_matrix.xx == 1.0 && initial_matrix.yx == 0.0 && initial_matrix.xy == 0.0 &&
                                 initial_matrix.yy == 1.0 && initial_matrix.x0 == 0.0 && initial_matrix.y0 == 0.0;
    if (!identity_matrix) {
        state.transform =
            Transform(initial_matrix.xx, initial_matrix.yx, initial_matrix.xy, initial_matrix.yy, initial_matrix.x0, initial_matrix.y0);
        state.world_transform = state.transform;
    }

    if (auto rects = copy_clip_rects()) {
        base_clip.reserve(rects->size());
        for (const RectF &r : *rects) {
            base_clip.push_back(cairo_rectangle_t{r.x(), r.y(), r.width(), r.height()});
        }
        base_clip_known = true;
    } else {
        // Some vector backends (PDF/SVG) do not expose their clip as a
        // rectangle list. A fresh cairo_t's only clip is the surface bounds.
        base_clip.clear();
        base_clip_known = false;
    }

    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    ensure_ok("initialize");
}

Painter::Impl::~Impl() {
    for (auto &item : surfaces) {
        if (item.second.surface) {
            cairo_surface_destroy(item.second.surface);
            item.second.surface = nullptr;
        }
    }
    for (cairo_font_options_t *options : font_options) {
        if (options) cairo_font_options_destroy(options);
    }
}

bool Painter::Impl::ensure_ok(const char *what) {
    if (failed()) [[unlikely]] {
        return false;
    }
    const cairo_status_t status = cairo_status(cr);
    if (status != CAIRO_STATUS_SUCCESS) {
        set_error(PainterError::Kind::Runtime, loia::format("Painter: {}: {}", what, cairo_status_to_string(status)));
        return false;
    }
    return true;
}

bool Painter::Impl::end_draw() {
    if (failed()) [[unlikely]] {
        active = false;
        return false;
    }
    if (!active) {
        return true;
    }
    active = false;
    return ensure_ok("endDraw");
}

bool Painter::Impl::validate_affine(const Transform &transform) {
    if (!finite_transform(transform)) {
        set_error(PainterError::Kind::Runtime, "Painter: non-finite transform");
        return false;
    }
    if (loia::abs(transform.m13()) > 1e-12 || loia::abs(transform.m23()) > 1e-12 || loia::abs(transform.m33() - 1.0) > 1e-12) {
        set_error(PainterError::Kind::Runtime, "Painter: projective transforms are not supported by Cairo");
        return false;
    }
    return true;
}

void Painter::Impl::apply_transform() {
    if (failed()) [[unlikely]] {
        return;
    }
    if (!validate_affine(state.transform)) {
        return;
    }

    cairo_matrix_t matrix;
    matrix.xx = state.transform.m11();
    matrix.yx = state.transform.m12();
    matrix.xy = state.transform.m21();
    matrix.yy = state.transform.m22();
    matrix.x0 = state.transform.dx();
    matrix.y0 = state.transform.dy();

    cairo_set_matrix(cr, &matrix);
    ensure_ok("setTransform");
}

void Painter::Impl::update_view_transform() {
    if (state.window.is_null()) {
        state.view_transform = Transform();
        update_matrix();
        return;
    }

    const double scale_w = double(state.viewport.width()) / double(state.window.width());
    const double scale_h = double(state.viewport.height()) / double(state.window.height());
    state.view_transform = Transform(scale_w, 0.0, 0.0, scale_h, state.viewport.x() - state.window.x() * scale_w,
                                     state.viewport.y() - state.window.y() * scale_h);
    update_matrix();
}

void Painter::Impl::update_matrix() {
    state.transform = state.is_wx_f ? state.world_transform : Transform();
    if (state.is_vx_f) {
        state.transform *= state.view_transform;
    }

    // Ignore intermediate non-finite transforms (e.g. viewport set before a valid window).
    if (!active || !finite_transform(state.transform)) {
        return;
    }
    apply_transform();
}

void Painter::Impl::set_world_transform(const Transform &matrix, bool combine) {
    if (failed()) [[unlikely]] {
        return;
    }
    if (combine) {
        state.world_transform = matrix * state.world_transform;
    } else {
        state.world_transform = matrix;
    }
    state.is_wx_f = true;
    update_matrix();
}

void Painter::Impl::scale(double sx, double sy) {
    if (failed()) [[unlikely]] {
        return;
    }
    state.world_transform.scale(sx, sy);
    state.is_wx_f = true;
    update_matrix();
}

void Painter::Impl::rotate(double angle) {
    if (failed()) [[unlikely]] {
        return;
    }
    state.world_transform.rotate(angle);
    state.is_wx_f = true;
    update_matrix();
}

void Painter::Impl::translate(double dx, double dy) {
    if (failed()) [[unlikely]] {
        return;
    }
    state.world_transform.translate(dx, dy);
    state.is_wx_f = true;
    update_matrix();
}

void Painter::Impl::set_window(const RectF &window) {
    if (failed()) [[unlikely]] {
        return;
    }
    state.window = window;
    state.is_vx_f = true;
    update_view_transform();
}

void Painter::Impl::set_viewport(const RectF &viewport) {
    if (failed()) [[unlikely]] {
        return;
    }
    state.viewport = viewport;
    state.is_vx_f = true;
    update_view_transform();
}

void Painter::Impl::set_antialiasing(bool arg) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    state.antialiasing = arg;
    cairo_set_antialias(cr, arg ? CAIRO_ANTIALIAS_GRAY : CAIRO_ANTIALIAS_NONE);
    ensure_ok("setAntialiasing");
}

void Painter::Impl::set_composition_mode(CompositionMode mode) {
    if (failed() || !active) [[unlikely]] {
        return;
    }

    cairo_operator_t op;
    switch (mode) {
        case CompositionMode::SOURCE_OVER: op = CAIRO_OPERATOR_OVER; break;
        case CompositionMode::HARD_LIGHT: op = CAIRO_OPERATOR_HARD_LIGHT; break;
        default:
            set_error(PainterError::Kind::Runtime, loia::format("Painter: unsupported composition mode {}", static_cast<int>(mode)));
            return;
    }

    state.composition = mode;
    cairo_set_operator(cr, op);
    ensure_ok("setCompositionMode");
}

void Painter::Impl::set_font(const Font &font) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    state.font = font;
}

void Painter::Impl::set_pen(const Pen &pen) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    state.pen = pen;
}

void Painter::Impl::set_no_pen() {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    state.pen = Pen(PenStyle::NO_PEN);
}

void Painter::Impl::set_brush(const Brush &brush) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    state.brush = brush;
}

void Painter::Impl::save() {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    stack.push_back(state);
    cairo_save(cr);
    ensure_ok("save");
}

void Painter::Impl::restore() {
    if (failed() || !active || stack.empty()) [[unlikely]] {
        return;
    }
    cairo_restore(cr);
    if (!ensure_ok("restore")) {
        return;
    }
    state = loia::move(stack.back());
    stack.pop_back();
}

void Painter::Impl::set_source_color(const Color &color) {
    const Color c = color.is_valid() ? color : Color::black;
    const double alpha = loia::clamp(c.alpha(), 0, 255) / 255.0;
    const double red = loia::clamp(c.red(), 0, 255) / 255.0;
    const double green = loia::clamp(c.green(), 0, 255) / 255.0;
    const double blue = loia::clamp(c.blue(), 0, 255) / 255.0;
    cairo_set_source_rgba(cr, red, green, blue, alpha);
}

loia::Optional<double> Painter::Impl::font_size_pixels(const Font &font) {
    if (font.pixel_size() > 0) {
        return double(font.pixel_size());
    }
    if (font.point_size_f() > 0.0) {
        const double pixel_size = font.point_size_f() * dpi / 72.0;
        if (is_finite(pixel_size) && pixel_size > 0.0) {
            return pixel_size;
        }
    }
    set_error(PainterError::Kind::Runtime, "Painter: font has neither a point size nor a pixel size");
    return loia::nullopt;
}

loia::Optional<loia::Arc<CachedFont>> Painter::Impl::face_for(const Font &font) {
    auto res = fonts.impl_->get(font);
    if (!res) {
        set_error(PainterError::Kind::Runtime, res.error());
        return loia::nullopt;
    }
    return loia::move(*res);
}

bool Painter::Impl::apply_pen() {
    if (state.pen.style() == PenStyle::NO_PEN) {
        return true;
    }

    set_source_color(state.pen.color());

    double width = state.pen.width_f();
    if (!is_finite(width) || width < 0.0) {
        width = 0.0;
    }
    cairo_set_line_width(cr, width);

    switch (state.pen.cap_style()) {
        case PenCapStyle::FLAT_CAP: cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT); break;
        case PenCapStyle::SQUARE_CAP: cairo_set_line_cap(cr, CAIRO_LINE_CAP_SQUARE); break;
        case PenCapStyle::ROUND_CAP: cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND); break;
        default: set_error(PainterError::Kind::Runtime, "Painter: unsupported pen cap style"); return false;
    }

    switch (state.pen.join_style()) {
        case PenJoinStyle::MITER_JOIN: cairo_set_line_join(cr, CAIRO_LINE_JOIN_MITER); break;
        case PenJoinStyle::BEVEL_JOIN: cairo_set_line_join(cr, CAIRO_LINE_JOIN_BEVEL); break;
        case PenJoinStyle::ROUND_JOIN: cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND); break;
        default: set_error(PainterError::Kind::Runtime, "Painter: unsupported pen join style"); return false;
    }
    // The score uses a tighter miter limit than Cairo's default.
    cairo_set_miter_limit(cr, 2.0);

    switch (state.pen.style()) {
        case PenStyle::NO_PEN: break;
        case PenStyle::SOLID_LINE: cairo_set_dash(cr, nullptr, 0, 0.0); break;
        case PenStyle::DASH_LINE:
        case PenStyle::DOT_LINE:
        case PenStyle::DASH_DOT_LINE:
        case PenStyle::DASH_DOT_DOT_LINE:
        case PenStyle::CUSTOM_DASH_LINE: {
            const auto pattern = state.pen.dash_pattern();
            if (pattern.empty()) {
                cairo_set_dash(cr, nullptr, 0, 0.0);
                break;
            }

            // Dash lengths are in pen-width units. Convert them to user-space
            // lengths for Cairo. For a zero-width pen, convert device pixels
            // using the current transformation scale.
            double unit = width;
            if (!(unit > 0.0)) {
                cairo_matrix_t ctm;
                cairo_get_matrix(cr, &ctm);
                const double scale_x = loia::hypot(ctm.xx, ctm.yx);
                const double scale_y = loia::hypot(ctm.xy, ctm.yy);
                const double scale = (scale_x + scale_y) / 2.0;
                unit = (is_finite(scale) && scale > 0.0) ? 1.0 / scale : 1.0;
            }
            loia::Vec<double> dashes;
            dashes.reserve(pattern.size());
            bool all_zero = true;
            for (double value : pattern) {
                double dash = value * unit;
                if (!is_finite(dash) || dash < 0.0) {
                    dash = 0.0;
                }
                if (dash > 0.0) {
                    all_zero = false;
                }
                dashes.push_back(dash);
            }

            if (all_zero || dashes.size() > static_cast<loia::usize>(loia::max_value<int>())) {
                cairo_set_dash(cr, nullptr, 0, 0.0);
            } else {
                cairo_set_dash(cr, dashes.data(), static_cast<int>(dashes.size()), 0.0);
            }
        } break;
        default:
            set_error(PainterError::Kind::Runtime, loia::format("Painter: unsupported pen style {}", static_cast<int>(state.pen.style())));
            return false;
    }

    return ensure_ok("pen");
}

bool Painter::Impl::apply_brush_source() {
    switch (state.brush.style()) {
        case BrushStyle::NO_BRUSH: return true;
        case BrushStyle::SOLID_PATTERN: set_source_color(state.brush.color()); return true;
        default:
            set_error(PainterError::Kind::Runtime,
                      loia::format("Painter: unsupported brush style {}", static_cast<int>(state.brush.style())));
            return false;
    }
}

loia::Optional<loia::Vec<RectF>> Painter::Impl::copy_clip_rects() {
    cairo_rectangle_list_t *list = cairo_copy_clip_rectangle_list(cr);
    auto list_guard = loia::make_defer([list] {
        if (list) cairo_rectangle_list_destroy(list);
    });
    if (!list) {
        return loia::nullopt;
    }

    if (list->status != CAIRO_STATUS_SUCCESS) {
        return loia::nullopt;
    }
    if (list->num_rectangles > 0 && !list->rectangles) {
        return loia::nullopt;
    }

    // cairo_copy_clip_rectangle_list() reports rectangles in the current user
    // space; convert them to device space for re-application under identity.
    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);

    loia::Vec<RectF> rects;
    rects.reserve(list->num_rectangles > 0 ? static_cast<loia::usize>(list->num_rectangles) : 0u);
    for (int i = 0; i < list->num_rectangles; ++i) {
        const cairo_rectangle_t &user_rect = list->rectangles[i];
        double min_x = loia::max_value<double>();
        double min_y = loia::max_value<double>();
        double max_x = loia::lowest_value<double>();
        double max_y = loia::lowest_value<double>();

        const double xs[2] = {user_rect.x, user_rect.x + user_rect.width};
        const double ys[2] = {user_rect.y, user_rect.y + user_rect.height};
        for (double x : xs) {
            for (double y : ys) {
                double px = x;
                double py = y;
                cairo_matrix_transform_point(&ctm, &px, &py);
                if (!is_finite(px) || !is_finite(py)) {
                    return loia::nullopt;
                }
                min_x = loia::min(min_x, px);
                min_y = loia::min(min_y, py);
                max_x = loia::max(max_x, px);
                max_y = loia::max(max_y, py);
            }
        }

        rects.push_back(RectF(min_x, min_y, max_x - min_x, max_y - min_y));
    }

    return rects;
}

loia::Optional<cairo_rectangle_t> Painter::Impl::device_bounds(const RectF &rect) {
    cairo_matrix_t ctm;
    cairo_get_matrix(cr, &ctm);

    double min_x = loia::max_value<double>();
    double min_y = loia::max_value<double>();
    double max_x = loia::lowest_value<double>();
    double max_y = loia::lowest_value<double>();

    const double xs[2] = {rect.left(), rect.right()};
    const double ys[2] = {rect.top(), rect.bottom()};
    for (double x : xs) {
        for (double y : ys) {
            double px = x;
            double py = y;
            cairo_matrix_transform_point(&ctm, &px, &py);
            if (!is_finite(px) || !is_finite(py)) {
                set_error(PainterError::Kind::Runtime, "Painter: clip rectangle maps to non-finite device coordinates");
                return loia::nullopt;
            }
            min_x = loia::min(min_x, px);
            min_y = loia::min(min_y, py);
            max_x = loia::max(max_x, px);
            max_y = loia::max(max_y, py);
        }
    }

    cairo_rectangle_t out;
    out.x = min_x;
    out.y = min_y;
    out.width = max_x - min_x;
    out.height = max_y - min_y;
    return out;
}

bool Painter::Impl::reset_to_base_clip() {
    cairo_matrix_t saved;
    cairo_get_matrix(cr, &saved);

    cairo_matrix_t identity;
    cairo_matrix_init_identity(&identity);
    cairo_set_matrix(cr, &identity);
    cairo_reset_clip(cr);
    cairo_new_path(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);

    if (base_clip_known) {
        if (base_clip.empty()) {
            // A degenerate rectangle produces an empty clip region: nothing draws.
            cairo_rectangle(cr, 0.0, 0.0, 0.0, 0.0);
        } else {
            for (const cairo_rectangle_t &rect : base_clip) {
                cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
            }
        }
        cairo_clip(cr);
    }

    cairo_set_matrix(cr, &saved);
    return ensure_ok("reset clip");
}

bool Painter::Impl::apply_device_clip_rects(loia::Span<const cairo_rectangle_t> rects) {
    cairo_matrix_t saved;
    cairo_get_matrix(cr, &saved);

    cairo_identity_matrix(cr);
    cairo_new_path(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
    if (rects.empty()) {
        cairo_rectangle(cr, 0.0, 0.0, 0.0, 0.0);
    } else {
        for (const cairo_rectangle_t &rect : rects) {
            cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
        }
    }
    cairo_clip(cr);
    cairo_set_matrix(cr, &saved);
    return ensure_ok("apply clip");
}

void Painter::Impl::clear_user_clip() {
    if (!reset_to_base_clip()) {
        return;
    }
    state.has_user_clip = false;
    state.user_clip_rects.clear();
}

void Painter::Impl::set_clip_rect(const RectF &rect) {
    if (failed() || !active) [[unlikely]] {
        return;
    }

    const RectF r = rect.normalized();
    if (!finite_rect(r) || !r.is_valid()) {
        clear_user_clip();
        return;
    }

    // Compute the cached device-space bounds before mutating the clip so a
    // failure leaves the context unchanged.
    const auto device_rect = device_bounds(r);
    if (!device_rect) {
        return;
    }
    const bool clipping_enabled = state.clipping_enabled;

    if (!reset_to_base_clip()) {
        return;
    }
    cairo_new_path(cr);
    cairo_rectangle(cr, r.x(), r.y(), r.width(), r.height());
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
    cairo_clip(cr);

    if (!clipping_enabled && !reset_to_base_clip()) {
        return;
    }
    if (!ensure_ok("setClipRect")) {
        return;
    }

    state.user_clip_rects.clear();
    state.user_clip_rects.push_back(*device_rect);
    state.has_user_clip = true;
}

void Painter::Impl::set_mask(const RectF &background, loia::Span<const RectF> mask_rects) {
    if (failed() || !active) [[unlikely]] {
        return;
    }

    if (mask_rects.empty()) {
        clear_user_clip();
        return;
    }

    const RectF bg = background.normalized();
    if (!finite_rect(bg) || !bg.is_valid()) {
        clear_user_clip();
        return;
    }

    const auto background_device = device_bounds(bg);
    if (!background_device) {
        return;
    }
    loia::Vec<cairo_rectangle_t> mask_devices;
    mask_devices.reserve(mask_rects.size());
    for (const RectF &raw_rect : mask_rects) {
        const RectF rect = raw_rect.normalized();
        if (!finite_rect(rect) || !rect.is_valid()) {
            continue;
        }
        const auto mask_device = device_bounds(rect);
        if (!mask_device) {
            return;
        }
        if (mask_device->width > 0.0 && mask_device->height > 0.0) {
            mask_devices.push_back(*mask_device);
        }
    }

    loia::Vec<cairo_rectangle_t> clip_rects = subtract_rects(*background_device, mask_devices);
    const bool clipping_enabled = state.clipping_enabled;

    if (!reset_to_base_clip()) {
        return;
    }
    if (!apply_device_clip_rects(clip_rects)) {
        return;
    }
    if (!clipping_enabled && !reset_to_base_clip()) {
        return;
    }
    if (!ensure_ok("setMask")) {
        return;
    }

    state.user_clip_rects = loia::move(clip_rects);
    state.has_user_clip = true;
}

void Painter::Impl::set_clipping(bool enable) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    if (state.clipping_enabled == enable) {
        return;
    }

    if (enable && state.has_user_clip) {
        if (!reset_to_base_clip() || !apply_device_clip_rects(state.user_clip_rects)) {
            return;
        }
    } else if (!reset_to_base_clip()) {
        return;
    }
    if (!ensure_ok("setClipping")) {
        return;
    }
    state.clipping_enabled = enable;
}

bool Painter::Impl::has_clipping() const { return state.clipping_enabled && state.has_user_clip; }

void Painter::Impl::build_path(const PainterPath &path) {
    bool have_current = false;
    bool have_ctrl1 = false;
    bool have_ctrl2 = false;
    PointF ctrl1;
    PointF ctrl2;

    for (loia::usize i = 0; i < path.element_count(); ++i) {
        const PainterPath::Element e = path.element_at(i);
        switch (e.type) {
            case PainterPath::ElementType::MOVE_TO_ELEMENT:
                cairo_move_to(cr, e.x, e.y);
                have_current = true;
                have_ctrl1 = false;
                have_ctrl2 = false;
                break;
            case PainterPath::ElementType::LINE_TO_ELEMENT:
                if (!have_current) {
                    cairo_move_to(cr, e.x, e.y);
                    have_current = true;
                } else {
                    cairo_line_to(cr, e.x, e.y);
                }
                have_ctrl1 = false;
                have_ctrl2 = false;
                break;
            case PainterPath::ElementType::CURVE_TO_ELEMENT:
                ctrl1 = PointF(e.x, e.y);
                have_ctrl1 = true;
                have_ctrl2 = false;
                break;
            case PainterPath::ElementType::CURVE_TO_DATA_ELEMENT:
                if (!have_ctrl1) {
                    if (!have_current) {
                        cairo_move_to(cr, e.x, e.y);
                        have_current = true;
                    } else {
                        cairo_line_to(cr, e.x, e.y);
                    }
                } else if (!have_ctrl2) {
                    ctrl2 = PointF(e.x, e.y);
                    have_ctrl2 = true;
                } else {
                    if (!have_current) {
                        cairo_move_to(cr, ctrl1.x(), ctrl1.y());
                        have_current = true;
                    }
                    cairo_curve_to(cr, ctrl1.x(), ctrl1.y(), ctrl2.x(), ctrl2.y(), e.x, e.y);
                    have_ctrl1 = false;
                    have_ctrl2 = false;
                }
                break;
        }
    }
}

void Painter::Impl::draw_path(const PainterPath &path) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    if (!ensure_ok("drawPath")) {
        return;
    }
    if (path.is_empty()) {
        return;
    }

    const bool has_brush = state.brush.style() != BrushStyle::NO_BRUSH;
    const bool has_pen = state.pen.style() != PenStyle::NO_PEN;
    if (!has_brush && !has_pen) {
        return;
    }

    cairo_new_path(cr);
    build_path(path);

    if (has_brush) {
        cairo_set_fill_rule(cr,
                            path.fill_rule() == PainterPath::FillRule::WINDING_FILL ? CAIRO_FILL_RULE_WINDING : CAIRO_FILL_RULE_EVEN_ODD);
        if (!apply_brush_source()) {
            return;
        }
        if (has_pen) {
            cairo_fill_preserve(cr);
        } else {
            cairo_fill(cr);
        }
    }

    if (has_pen) {
        if (!apply_pen()) {
            return;
        }
        cairo_stroke(cr);
    }
    ensure_ok("drawPath");
}

void Painter::Impl::draw_polygon(const PointF *points, loia::usize point_count, PolygonMode mode) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    if (!ensure_ok("drawPolygon")) {
        return;
    }
    if (!points || point_count == 0) {
        return;
    }

    bool fill = true;
    cairo_fill_rule_t fill_rule = CAIRO_FILL_RULE_EVEN_ODD;
    switch (mode) {
        case PolygonMode::ODD_EVEN:
            fill = true;
            fill_rule = CAIRO_FILL_RULE_EVEN_ODD;
            break;
        case PolygonMode::WINDING:
            fill = true;
            fill_rule = CAIRO_FILL_RULE_WINDING;
            break;
        case PolygonMode::CONVEX:
            fill = true;
            fill_rule = CAIRO_FILL_RULE_WINDING;
            break;
        case PolygonMode::POLYLINE: fill = false; break;
        default:
            set_error(PainterError::Kind::Runtime, loia::format("Painter: unsupported polygon mode {}", static_cast<int>(mode)));
            return;
    }

    const bool has_brush = fill && state.brush.style() != BrushStyle::NO_BRUSH;
    const bool has_pen = state.pen.style() != PenStyle::NO_PEN;
    if (!has_brush && !has_pen) {
        return;
    }

    cairo_new_path(cr);
    cairo_move_to(cr, points[0].x(), points[0].y());
    for (loia::usize i = 1; i < point_count; ++i) {
        cairo_line_to(cr, points[i].x(), points[i].y());
    }
    if (fill) {
        cairo_close_path(cr);
    }

    if (has_brush) {
        cairo_set_fill_rule(cr, fill_rule);
        if (!apply_brush_source()) {
            return;
        }
        if (has_pen) {
            cairo_fill_preserve(cr);
        } else {
            cairo_fill(cr);
        }
    }
    if (has_pen) {
        if (!apply_pen()) {
            return;
        }
        cairo_stroke(cr);
    }
    ensure_ok("drawPolygon");
}

// Keep the font units and HarfBuzz features identical for text and cached symbols.
template <typename Emit>
bool Painter::Impl::with_shaped_glyphs(const FtFaceEntry &entry, loia::StrView text, Emit emit) {
    hb_font_t *hb_font = hb_font_create(entry.hb);
    if (!hb_font) {
        set_error(PainterError::Kind::Runtime, "Painter: hb_font_create failed");
        return false;
    }
    hb_font_set_scale(hb_font, static_cast<int>(entry.hb_upem), static_cast<int>(entry.hb_upem));

    hb_buffer_t *buffer = hb_buffer_create();
    if (!buffer) {
        hb_font_destroy(hb_font);
        set_error(PainterError::Kind::Runtime, "Painter: hb_buffer_create failed");
        return false;
    }

    hb_buffer_add_utf8(buffer, text.data(), static_cast<int>(text.size()), 0, static_cast<int>(text.size()));
    hb_buffer_guess_segment_properties(buffer);
    hb_shape(hb_font, buffer, nullptr, 0);

    unsigned int count = 0;
    const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buffer, &count);
    const hb_glyph_position_t *positions = hb_buffer_get_glyph_positions(buffer, nullptr);
    if (count > 0 && (!infos || !positions)) {
        hb_buffer_destroy(buffer);
        hb_font_destroy(hb_font);
        set_error(PainterError::Kind::Runtime, "Painter: HarfBuzz returned an incomplete glyph buffer");
        return false;
    }

    emit(count, infos, positions);
    hb_buffer_destroy(buffer);
    hb_font_destroy(hb_font);
    return true;
}

loia::Optional<ShapedLine> Painter::Impl::shape_text(const FtFaceEntry &entry, const Font &font, loia::StrView text) {
    ShapedLine line;
    line.text = text;
    if (text.empty()) {
        return line;
    }
    if (text.size() > static_cast<loia::usize>(loia::max_value<int>())) {
        set_error(PainterError::Kind::Runtime, "Painter: text is too long");
        return loia::nullopt;
    }

    const auto pixel_size = font_size_pixels(font);
    if (!pixel_size) {
        return loia::nullopt;
    }
    const double scale = *pixel_size / double(entry.hb_upem ? entry.hb_upem : entry.ft_upem);

    const bool ok =
        with_shaped_glyphs(entry, text, [&](unsigned int count, const hb_glyph_info_t *infos, const hb_glyph_position_t *positions) {
            line.glyphs.reserve(count);
            line.clusters.reserve(count);

            double pen_x = 0.0;
            double pen_y = 0.0;
            for (unsigned int i = 0; i < count; ++i) {
                const double x_offset_value = double(positions[i].x_offset) * scale;
                const double y_offset_value = double(positions[i].y_offset) * scale;

                cairo_glyph_t glyph;
                glyph.index = static_cast<unsigned long>(infos[i].codepoint);
                glyph.x = pen_x + x_offset_value;
                glyph.y = pen_y - y_offset_value;
                line.glyphs.push_back(glyph);
                line.clusters.push_back(static_cast<unsigned int>(infos[i].cluster));

                pen_x += double(positions[i].x_advance) * scale;
                // HarfBuzz y advances point up; Cairo user space points down.
                pen_y -= double(positions[i].y_advance) * scale;
            }

            if (pen_x < 0.0) {
                // RTL shaping can produce a negative pen position; shift the visual
                // run so the line origin stays at zero.
                for (cairo_glyph_t &glyph : line.glyphs) {
                    glyph.x -= pen_x;
                }
                line.width = -pen_x;
            } else {
                line.width = pen_x;
            }
        });
    if (!ok) return loia::nullopt;
    return line;
}

loia::Optional<double> Painter::Impl::measure_text(const FtFaceEntry &entry, const Font &font, loia::StrView text) {
    const auto shaped = shape_text(entry, font, text);
    if (!shaped) {
        return loia::nullopt;
    }
    return shaped->width;
}

loia::Vec<loia::String> Painter::Impl::wrap_paragraph(const FtFaceEntry &entry, const Font &font, loia::StrView paragraph, double max_width,
                                                      bool anywhere) {
    loia::Vec<loia::String> lines;
    if (paragraph.empty()) {
        lines.push_back(loia::String());
        return lines;
    }

    loia::usize start = 0;
    while (start < paragraph.size()) {
        while (start < paragraph.size()) {
            const loia::utf8::Decoded d = loia::utf8::decode_next(paragraph, start);
            if (d.len == 0 || !is_space_char(d.cp)) {
                break;
            }
            start += d.len;
        }
        if (start >= paragraph.size()) {
            break;
        }

        loia::usize end = start;
        loia::Optional<loia::usize> last_space;
        while (end < paragraph.size()) {
            const loia::utf8::Decoded d = loia::utf8::decode_next(paragraph, end);
            if (d.len == 0) {
                break;
            }
            if (is_space_char(d.cp)) {
                last_space = end;
            }
            const loia::usize prev_end = end;
            end += d.len;

            const auto width = measure_text(entry, font, paragraph.substr(start, end - start));
            if (!width) {
                return {};
            }
            if (*width > max_width) {
                if (prev_end > start) {
                    end = prev_end;
                }
                break;
            }
        }

        if (end >= paragraph.size()) {
            lines.push_back(loia::String(paragraph.substr(start)));
            break;
        }

        loia::usize break_at = end;
        if (!anywhere && last_space.has_value() && *last_space > start) {
            break_at = *last_space;
        }
        if (break_at <= start) {
            const loia::utf8::Decoded first = loia::utf8::decode_next(paragraph, start);
            break_at = start + (first.len > 0 ? first.len : 1);
        }

        lines.push_back(loia::String(paragraph.substr(start, break_at - start)));
        start = break_at;
        while (start < paragraph.size()) {
            const loia::utf8::Decoded d = loia::utf8::decode_next(paragraph, start);
            if (d.len == 0 || !is_space_char(d.cp)) {
                break;
            }
            start += d.len;
        }
    }

    if (lines.empty()) {
        lines.push_back(loia::String());
    }
    return lines;
}

loia::Vec<ShapedLine> Painter::Impl::layout_lines(const FtFaceEntry &entry, const Font &font, loia::StrView text, const RectF &rect,
                                                  TextFlags text_flags) {
    bool wrap = text_flags.test_flag(TEXT_WORD_WRAP) || text_flags.test_flag(TEXT_WRAP_ANYWHERE);
    const bool anywhere = text_flags.test_flag(TEXT_WRAP_ANYWHERE);
    const double max_width = rect.width();

    loia::Vec<loia::String> paragraphs = split_paragraphs(text);
    if (text_flags.test_flag(TEXT_SINGLE_LINE)) {
        paragraphs = loia::Vec<loia::String>::of(join_with_spaces(paragraphs));
        wrap = false;
    }

    loia::Vec<ShapedLine> lines;
    for (const loia::String &paragraph : paragraphs) {
        if (wrap && max_width > 0.0) {
            const loia::Vec<loia::String> wrapped = wrap_paragraph(entry, font, paragraph, max_width, anywhere);
            if (failed()) {
                return {};
            }
            for (const loia::String &line : wrapped) {
                auto shaped = shape_text(entry, font, line);
                if (!shaped) {
                    return {};
                }
                lines.push_back(loia::move(*shaped));
            }
        } else {
            auto shaped = shape_text(entry, font, paragraph);
            if (!shaped) {
                return {};
            }
            lines.push_back(loia::move(*shaped));
        }
    }
    return lines;
}

bool Painter::Impl::apply_font_state(const CachedFont &cached, const Font &font, double pixel_size) {
    const FtFaceEntry &entry = *cached.entry;
    const bool face_bold = (entry.ft->style_flags & FT_STYLE_FLAG_BOLD) != 0;
    const bool face_italic = (entry.ft->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    const bool synth_bold = font.bold() && !entry.key.bold() && !face_bold;
    const bool synth_italic = font.italic() && !entry.key.italic() && !face_italic;

    auto face = cached.cairo_face(synth_bold, synth_italic);
    if (!face) {
        set_error(PainterError::Kind::Runtime, face.error());
        return false;
    }

    cairo_set_font_face(cr, *face);
    cairo_set_font_size(cr, pixel_size);

    cairo_font_options_t *&options = font_options[state.antialiasing ? 1u : 0u];
    if (!options) {
        cairo_font_options_t *created = cairo_font_options_create();
        cairo_font_options_set_antialias(created, state.antialiasing ? CAIRO_ANTIALIAS_GRAY : CAIRO_ANTIALIAS_NONE);
        cairo_font_options_set_hint_style(created, CAIRO_HINT_STYLE_NONE);
        cairo_font_options_set_hint_metrics(created, CAIRO_HINT_METRICS_OFF);
        if (cairo_font_options_status(created) != CAIRO_STATUS_SUCCESS) {
            // An allocation failure: apply it once (Cairo records the error) and do not keep it.
            cairo_set_font_options(cr, created);
            cairo_font_options_destroy(created);
            return ensure_ok("font");
        }
        options = created;
    }
    cairo_set_font_options(cr, options);

    return ensure_ok("font");
}

void Painter::Impl::draw_text_decorations(const FtFaceEntry &entry, const Font &font, double pixel_size, double x, double baseline,
                                          double width) {
    if (!font.underline() && !font.strike()) {
        return;
    }
    if (!(width > 0.0)) {
        return;
    }

    const double scale = pixel_size / double(entry.ft_upem);
    const double ascent = ascent_for(entry, pixel_size);
    double thickness = double(entry.underline_thickness_value) * scale;
    if (!(thickness > 0.0)) {
        thickness = loia::max(1.0, pixel_size * 0.05);
    }

    CairoStateGuard guard(cr);
    set_source_color(state.pen.color());
    cairo_set_dash(cr, nullptr, 0, 0.0);
    cairo_set_line_width(cr, thickness);
    cairo_new_path(cr);

    if (font.underline()) {
        const double y = baseline - double(entry.underline_position_value) * scale;
        cairo_move_to(cr, x, y);
        cairo_line_to(cr, x + width, y);
        cairo_stroke(cr);
    }

    if (font.strike()) {
        const double y = baseline - 0.3 * ascent;
        cairo_move_to(cr, x, y);
        cairo_line_to(cr, x + width, y);
        cairo_stroke(cr);
    }

    ensure_ok("text decoration");
}

void Painter::Impl::draw_shaped_line(const CachedFont &cached, const Font &font, const ShapedLine &line, double x, double baseline,
                                     bool justify, double target_width) {
    if (line.glyphs.empty()) {
        return;
    }
    if (line.glyphs.size() > static_cast<loia::usize>(loia::max_value<int>())) {
        set_error(PainterError::Kind::Runtime, "Painter: glyph run is too long");
        return;
    }

    const auto pixel_size = font_size_pixels(font);
    if (!pixel_size) {
        return;
    }
    if (!apply_font_state(cached, font, *pixel_size)) {
        return;
    }
    set_source_color(state.pen.color());

    auto is_space = loia::Vec<char>::filled(line.glyphs.size(), 0);
    loia::usize space_count = 0;
    for (loia::usize i = 0; i < line.glyphs.size(); ++i) {
        const loia::usize cluster = line.clusters[i];
        if (cluster < line.text.size()) {
            const loia::utf8::Decoded d = loia::utf8::decode_next(line.text, cluster);
            if (d.len > 0 && is_space_char(d.cp)) {
                is_space[i] = 1;
                ++space_count;
            }
        }
    }

    double extra = 0.0;
    if (justify && target_width > line.width && space_count > 0) {
        extra = (target_width - line.width) / double(space_count);
    }

    loia::Vec<cairo_glyph_t> glyphs = line.glyphs;
    double shift = 0.0;
    for (loia::usize i = 0; i < glyphs.size(); ++i) {
        glyphs[i].x += x + shift;
        glyphs[i].y += baseline;
        if (is_space[i]) {
            shift += extra;
        }
    }

    cairo_show_glyphs(cr, glyphs.data(), static_cast<int>(glyphs.size()));
    if (!ensure_ok("drawText")) {
        return;
    }

    const double drawn_width = line.width + extra * double(space_count);
    draw_text_decorations(*cached.entry, font, *pixel_size, x, baseline, drawn_width);
}

void Painter::Impl::draw_text_at_point(const Font &font, const PointF &point, loia::StrView text) {
    const auto cached = face_for(font);
    if (!cached) {
        return;
    }
    const auto &entry = (*cached)->entry;
    const auto pixel_size = font_size_pixels(font);
    if (!pixel_size) {
        return;
    }
    const double line_height = line_height_for(*entry, *pixel_size);

    const loia::String prepared = normalize_text(text, true);
    const loia::Vec<loia::String> paragraphs = split_paragraphs(prepared);

    double baseline = point.y();
    for (const loia::String &paragraph : paragraphs) {
        const auto line = shape_text(*entry, font, paragraph);
        if (!line) {
            return;
        }
        draw_shaped_line(**cached, font, *line, point.x(), baseline, false, 0.0);
        if (failed()) {
            return;
        }
        baseline += line_height;
    }
}

void Painter::Impl::draw_text_in_rect(const Font &font, const RectF &rect, Alignment alignment, TextFlags text_flags, loia::StrView text) {
    const auto cached = face_for(font);
    if (!cached) {
        return;
    }
    const auto &entry = (*cached)->entry;
    const auto pixel_size = font_size_pixels(font);
    if (!pixel_size) {
        return;
    }
    const loia::String prepared = normalize_text(text, true);
    loia::Vec<ShapedLine> lines = layout_lines(*entry, font, prepared, rect, text_flags);
    if (failed() || lines.empty()) {
        return;
    }

    const double ascent = ascent_for(*entry, *pixel_size);
    const double descent = descent_for(*entry, *pixel_size);
    const double line_height = line_height_for(*entry, *pixel_size);
    const int line_count = static_cast<int>(lines.size());

    double first_baseline;
    if (alignment.test_flag(ALIGN_TOP)) {
        first_baseline = rect.y() + ascent;
    } else if (alignment.test_flag(ALIGN_BOTTOM)) {
        first_baseline = rect.bottom() - descent - double(line_count - 1) * line_height;
    } else {
        const double block_height = double(line_count - 1) * line_height + ascent + descent;
        first_baseline = rect.y() + (rect.height() - block_height) / 2.0 + ascent;
    }

    loia::Optional<CairoStateGuard> clip_guard;
    if (!text_flags.test_flag(TEXT_DONT_CLIP) && rect.is_valid()) {
        clip_guard.emplace(cr);
        cairo_new_path(cr);
        cairo_rectangle(cr, rect.x(), rect.y(), rect.width(), rect.height());
        cairo_clip(cr);
    }

    for (int i = 0; i < line_count; ++i) {
        const ShapedLine &line = lines[static_cast<loia::usize>(i)];

        double x = rect.x();
        if (alignment.test_flag(ALIGN_RIGHT)) {
            x = rect.right() - line.width;
        } else if (alignment.test_flag(ALIGN_H_CENTER)) {
            x = rect.x() + (rect.width() - line.width) / 2.0;
        }

        const bool justify = alignment.test_flag(ALIGN_JUSTIFY) && (i + 1) < line_count &&
                             (text_flags.test_flag(TEXT_WORD_WRAP) || text_flags.test_flag(TEXT_WRAP_ANYWHERE));

        draw_shaped_line(**cached, font, line, x, first_baseline + double(i) * line_height, justify, rect.width());
        if (failed()) {
            return;
        }
    }
}

void Painter::Impl::draw_text(const PointF &point, loia::StrView text) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    if (!ensure_ok("drawText")) {
        return;
    }
    if (text.empty()) {
        return;
    }
    if (!finite_point(point)) {
        set_error(PainterError::Kind::InvalidArgument, "Painter: drawText point is not finite");
        return;
    }

    draw_text_at_point(state.font, point, text);
    ensure_ok("drawText");
}

void Painter::Impl::draw_text(const RectF &rect, Alignment alignment, TextFlags text_flags, loia::StrView text) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    if (!ensure_ok("drawText")) {
        return;
    }
    if (text.empty()) {
        return;
    }

    const RectF r = rect.normalized();
    if (!finite_rect(r)) {
        set_error(PainterError::Kind::InvalidArgument, "Painter: drawText rectangle is not finite");
        return;
    }
    if (!r.is_valid()) {
        return;
    }

    draw_text_in_rect(state.font, r, alignment, text_flags, text);
    ensure_ok("drawText");
}

const loia::Vec<Painter::Impl::SymbolGlyph> *Painter::Impl::shape_symbol(const CachedFont &cached, char32_t ucs4_code) {
    const FtFaceEntry &entry = *cached.entry;
    SymbolFace *face = nullptr;
    for (SymbolFace &candidate : symbol_faces) {
        if (candidate.entry.get() == &entry) {
            face = &candidate;
            break;
        }
    }
    if (!face) {
        symbol_faces.push_back(SymbolFace{cached.entry, {}});
        face = &symbol_faces.back();
    }
    const auto key = static_cast<loia::u32>(ucs4_code);
    if (const auto found = face->shaped.find(key); found != face->shaped.end()) {
        return &found->second;
    }

    // Shape exactly as shape_text() shapes the code point's UTF-8 text.
    const loia::String text = text_ops::from_ucs4(ucs4_code);
    loia::Vec<SymbolGlyph> glyphs;
    const bool ok =
        with_shaped_glyphs(entry, text, [&](unsigned int count, const hb_glyph_info_t *infos, const hb_glyph_position_t *positions) {
            glyphs.reserve(count);
            for (unsigned int i = 0; i < count; ++i) {
                glyphs.push_back(
                    {infos[i].codepoint, positions[i].x_offset, positions[i].y_offset, positions[i].x_advance, positions[i].y_advance});
            }
        });
    if (!ok) return nullptr;
    return &face->shaped.emplace(key, loia::move(glyphs)).first->second;
}

// draw_text_at_point() for a one-line, one-code-point text with its shaping cached:
// the same glyph positions, font state, colour and decorations, without the text,
// paragraph and HarfBuzz buffers of the general path.
void Painter::Impl::draw_symbol_glyphs(const CachedFont &cached, const Font &font, const PointF &point, char32_t ucs4_code) {
    const FtFaceEntry &entry = *cached.entry;
    const auto pixel_size = font_size_pixels(font);
    if (!pixel_size) {
        return;
    }
    const loia::Vec<SymbolGlyph> *shaped = shape_symbol(cached, ucs4_code);
    if (!shaped || shaped->empty()) {
        return;
    }
    const double scale = *pixel_size / double(entry.hb_upem ? entry.hb_upem : entry.ft_upem);

    constexpr loia::usize inline_glyphs = 4;
    loia::Array<cairo_glyph_t, inline_glyphs> local{};
    loia::Vec<cairo_glyph_t> spilled;
    cairo_glyph_t *glyphs = local.data();
    if (shaped->size() > inline_glyphs) {
        spilled.resize(shaped->size());
        glyphs = spilled.data();
    }
    double pen_x = 0.0;
    double pen_y = 0.0;
    for (loia::usize i = 0; i < shaped->size(); ++i) {
        const SymbolGlyph &source = (*shaped)[i];
        const double x_offset_value = double(source.x_offset) * scale;
        const double y_offset_value = double(source.y_offset) * scale;
        glyphs[i].index = static_cast<unsigned long>(source.index);
        glyphs[i].x = pen_x + x_offset_value;
        glyphs[i].y = pen_y - y_offset_value;
        pen_x += double(source.x_advance) * scale;
        pen_y -= double(source.y_advance) * scale;
    }
    double width = pen_x;
    if (pen_x < 0.0) {
        for (loia::usize i = 0; i < shaped->size(); ++i) glyphs[i].x -= pen_x;
        width = -pen_x;
    }

    if (!apply_font_state(cached, font, *pixel_size)) {
        return;
    }
    set_source_color(state.pen.color());
    const double x = point.x();
    const double baseline = point.y();
    for (loia::usize i = 0; i < shaped->size(); ++i) {
        glyphs[i].x += x;
        glyphs[i].y += baseline;
    }
    cairo_show_glyphs(cr, glyphs, static_cast<int>(shaped->size()));
    if (!ensure_ok("drawText")) {
        return;
    }
    draw_text_decorations(entry, font, *pixel_size, x, baseline, width);
}

void Painter::Impl::draw_symbol(const PointF &point, char32_t ucs4_code) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    // Text that normalization or paragraph splitting would change, and values that
    // are not Unicode scalars, take the general text path.
    const bool plain_scalar = ucs4_code != 0 && ucs4_code != U'\r' && ucs4_code != U'\n' && ucs4_code != U'\t' && ucs4_code <= 0x10FFFF &&
                              (ucs4_code < 0xD800 || ucs4_code > 0xDFFF);
    if (!plain_scalar) {
        draw_text(point, text_ops::from_ucs4(ucs4_code));
        return;
    }
    if (!ensure_ok("drawText")) {
        return;
    }
    if (!finite_point(point)) {
        set_error(PainterError::Kind::InvalidArgument, "Painter: drawText point is not finite");
        return;
    }
    const auto cached = face_for(state.font);
    if (!cached) {
        return;
    }
    draw_symbol_glyphs(**cached, state.font, point, ucs4_code);
    ensure_ok("drawText");
}

cairo_surface_t *Painter::Impl::pixmap_surface(const Pixmap &pm) {
    if (pm.is_null()) {
        set_error(PainterError::Kind::Runtime, "Painter: cannot draw an empty Pixmap");
        return nullptr;
    }

    const loia::Vec<loia::u8> &data = pm.data();
    const loia::u64 hash = fnv1a(data.data(), data.size());
    const unsigned int key = pm.key();

    auto existing = surfaces.find(key);
    if (existing != surfaces.end()) {
        if (existing->second.size == data.size() && existing->second.hash == hash) {
            return existing->second.surface;
        }
        if (existing->second.surface) {
            cairo_surface_destroy(existing->second.surface);
        }
        surfaces.erase(existing);
    }

#if CAIRO_HAS_PNG_FUNCTIONS
    PngReadClosure closure;
    closure.data = data.data();
    closure.size = data.size();
    closure.pos = 0;

    cairo_surface_t *surface = cairo_image_surface_create_from_png_stream(&read_png_stream, &closure);
    if (!surface) {
        set_error(PainterError::Kind::Runtime, "Painter: cannot allocate a Cairo image surface for Pixmap");
        return nullptr;
    }
    const cairo_status_t status = cairo_surface_status(surface);
    if (status != CAIRO_STATUS_SUCCESS) {
        const loia::String message = loia::format("Painter: cannot decode PNG Pixmap: {}", cairo_status_to_string(status));
        cairo_surface_destroy(surface);
        set_error(PainterError::Kind::Runtime, message);
        return nullptr;
    }

    if (cairo_image_surface_get_width(surface) <= 0 || cairo_image_surface_get_height(surface) <= 0) {
        cairo_surface_destroy(surface);
        set_error(PainterError::Kind::Runtime, "Painter: decoded PNG has an empty image surface");
        return nullptr;
    }

    CachedSurface cached;
    cached.size = data.size();
    cached.hash = hash;
    cached.surface = surface;
    surfaces[key] = cached;
    return surface;
#else
    set_error(PainterError::Kind::Runtime, "Painter: this Cairo build has no PNG decoder; Pixmap drawing is unsupported");
    return nullptr;
#endif
}

void Painter::Impl::draw_pixmap(const PointF &point, const Pixmap &pm) {
    if (failed() || !active) [[unlikely]] {
        return;
    }
    if (!ensure_ok("drawPixmap")) {
        return;
    }
    if (!finite_point(point)) {
        set_error(PainterError::Kind::InvalidArgument, "Painter: drawPixmap point is not finite");
        return;
    }

    cairo_surface_t *surface = pixmap_surface(pm);
    if (!surface) {
        return;
    }
    const double surface_width = double(cairo_image_surface_get_width(surface));
    const double surface_height = double(cairo_image_surface_get_height(surface));
    if (!(surface_width > 0.0) || !(surface_height > 0.0)) {
        set_error(PainterError::Kind::Runtime, "Painter: invalid Pixmap image surface size");
        return;
    }

    const double draw_width = pm.width() > 0 ? double(pm.width()) : surface_width;
    const double draw_height = pm.height() > 0 ? double(pm.height()) : surface_height;
    const double scale_x = draw_width / surface_width;
    const double scale_y = draw_height / surface_height;

    CairoStateGuard guard(cr);
    cairo_translate(cr, point.x(), point.y());
    cairo_scale(cr, scale_x, scale_y);

    cairo_pattern_t *pattern = cairo_pattern_create_for_surface(surface);
    if (!pattern) {
        set_error(PainterError::Kind::Runtime, "Painter: cannot allocate a Cairo source pattern for Pixmap");
        return;
    }
    if (cairo_pattern_status(pattern) != CAIRO_STATUS_SUCCESS) {
        const loia::String message =
            loia::format("Painter: cannot create Pixmap source pattern: {}", cairo_status_to_string(cairo_pattern_status(pattern)));
        cairo_pattern_destroy(pattern);
        set_error(PainterError::Kind::Runtime, message);
        return;
    }
    cairo_pattern_set_filter(pattern, CAIRO_FILTER_GOOD);
    cairo_set_source(cr, pattern);
    cairo_pattern_destroy(pattern);

    cairo_new_path(cr);
    cairo_rectangle(cr, 0.0, 0.0, draw_width, draw_height);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
    cairo_fill(cr);
    ensure_ok("drawPixmap");
}

Painter::Painter(cairo_t *context, CairoFontCache &fonts, double device_dpi) : impl_(loia::make_box<Impl>(context, fonts, device_dpi)) {}

Painter::~Painter() = default;

cairo_t *Painter::cairo_context() const { return impl_->cr; }

bool Painter::is_active() const { return impl_->active && !impl_->failed(); }

bool Painter::end_draw() { return impl_->end_draw(); }

bool Painter::has_error() const noexcept { return impl_->failed(); }

const PainterError &Painter::error() const noexcept { return impl_->error; }

void Painter::set_error(PainterError::Kind kind, loia::StrView message) noexcept { impl_->set_error(kind, message); }

void Painter::begin_object(loia::StrView) {}

void Painter::end_object() {}

void Painter::set_antialiasing(bool arg) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_antialiasing(arg);
}

void Painter::set_composition_mode(CompositionMode mode) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_composition_mode(mode);
}

void Painter::set_font(const Font &font) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_font(font);
}

const Font &Painter::font() const { return impl_->state.font; }

void Painter::set_pen(const Pen &pen) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_pen(pen);
}

void Painter::set_no_pen() {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_no_pen();
}

const Pen &Painter::pen() const { return impl_->state.pen; }

void Painter::set_brush(const Brush &brush) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_brush(brush);
}

const Brush &Painter::brush() const { return impl_->state.brush; }

void Painter::save() {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->save();
}

void Painter::restore() {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->restore();
}

double Painter::device_logical_dpi() const { return impl_->dpi; }

void Painter::set_world_transform(const Transform &matrix, bool combine) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_world_transform(matrix, combine);
}

const Transform &Painter::world_transform() const { return impl_->state.world_transform; }

void Painter::scale(double sx, double sy) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->scale(sx, sy);
}

void Painter::rotate(double angle) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->rotate(angle);
}

void Painter::translate(double dx, double dy) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->translate(dx, dy);
}

RectF Painter::window() const { return impl_->state.window; }

void Painter::set_window(const RectF &window) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_window(window);
}

RectF Painter::viewport() const { return impl_->state.viewport; }

void Painter::set_viewport(const RectF &viewport) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_viewport(viewport);
}

void Painter::fill_path(const PainterPath &path, const Brush &brush) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    Pen old_pen = pen();
    Brush old_brush = this->brush();
    set_pen(Pen(PenStyle::NO_PEN));
    set_brush(brush);

    draw_path(path);

    set_pen(old_pen);
    set_brush(old_brush);
}

void Painter::stroke_path(const PainterPath &path, const Pen &pen) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    Pen old_pen = this->pen();
    Brush old_brush = brush();
    set_pen(pen);
    set_brush(BrushStyle::NO_BRUSH);

    draw_path(path);

    set_pen(old_pen);
    set_brush(old_brush);
}

void Painter::draw_path(const PainterPath &path) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->draw_path(path);
}

void Painter::draw_lines(const LineF *lines, loia::usize line_count) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    for (loia::usize i = 0; i < line_count; ++i) {
        if (impl_->failed()) [[unlikely]] {
            return;
        }
        PointF pts[2] = {lines[i].p1(), lines[i].p2()};
        if (pts[0] == pts[1]) {
            LOGE() << "draw point not implemented";
        }
        draw_polyline(pts, 2);
    }
}

void Painter::draw_lines(const PointF *point_pairs, loia::usize line_count) {
    static_assert(sizeof(LineF) == 2 * sizeof(PointF), "must be: sizeof(LineF) == 2 * sizeof(PointF)");
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    draw_lines((const LineF *) point_pairs, line_count);
}

void Painter::draw_rects(const RectF *rects, loia::usize rect_count) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    for (loia::usize i = 0; i < rect_count; ++i) {
        if (impl_->failed()) [[unlikely]] {
            return;
        }
        PainterPath path;
        path.add_rect(rects[i]);
        if (path.is_empty()) {
            continue;
        }
        draw_path(path);
    }
}

void Painter::draw_ellipse(const RectF &rect) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    PainterPath path;
    path.add_ellipse(rect);
    impl_->draw_path(path);
}

void Painter::draw_polyline(const PointF *points, loia::usize point_count) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->draw_polygon(points, point_count, PolygonMode::POLYLINE);
}

void Painter::draw_polygon(const PointF *points, loia::usize point_count, FillRule fill_rule) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    PolygonMode mode = (fill_rule == FillRule::ODD_EVEN_FILL) ? PolygonMode::ODD_EVEN : PolygonMode::WINDING;
    impl_->draw_polygon(points, point_count, mode);
}

void Painter::draw_convex_polygon(const PointF *points, loia::usize point_count) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->draw_polygon(points, point_count, PolygonMode::CONVEX);
}

void Painter::draw_arc(const RectF &r, int a, int alen) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    RectF rect = r.normalized();

    PainterPath path;
    path.arc_move_to(rect, a / 16.0);
    path.arc_to(rect, a / 16.0, alen / 16.0);
    stroke_path(path, pen());
}

void Painter::draw_rounded_rect(const RectF &rect, double x_radius, double y_radius) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    if (x_radius <= 0 || y_radius <= 0) {
        draw_rect(rect);
        return;
    }

    PainterPath path;
    path.add_rounded_rect(rect, x_radius, y_radius);
    draw_path(path);
}

void Painter::apply_font_size_scaling() {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    static constexpr double mu_engraving_dpi = 1200; // Same as mu::engraving::DPI.
    Font f = font();
    double scaled_point_size = f.point_size_f() * mu_engraving_dpi / device_logical_dpi();
    f.set_point_size_f(scaled_point_size);
    set_font(f);
}

void Painter::draw_text(const PointF &point, loia::StrView text) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    apply_font_size_scaling();
    impl_->draw_text(point, text);
}

void Painter::draw_text(const RectF &rect, Alignment alignment, TextFlags text_flags, loia::StrView text) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    apply_font_size_scaling();
    impl_->draw_text(rect, alignment, text_flags, text);
}

void Painter::draw_symbol(const PointF &point, char32_t ucs4_code) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    apply_font_size_scaling();
    impl_->draw_symbol(point, ucs4_code);
}

void Painter::fill_rect(const RectF &rect, const Brush &brush) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    Pen old_pen = pen();
    Brush old_brush = this->brush();
    set_pen(Pen(PenStyle::NO_PEN));
    set_brush(brush);

    draw_rect(rect);

    set_brush(old_brush);
    set_pen(old_pen);
}

void Painter::draw_pixmap(const PointF &point, const Pixmap &pm) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->draw_pixmap(point, pm);
}

bool Painter::has_clipping() const { return impl_->has_clipping(); }

void Painter::set_clip_rect(const RectF &rect) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_clip_rect(rect);
}

void Painter::set_mask(const RectF &background, loia::Span<const RectF> mask_rects) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_mask(background, mask_rects);
}

void Painter::set_clipping(bool enable) {
    if (impl_->failed()) [[unlikely]] {
        return;
    }
    impl_->set_clipping(enable);
}

} // namespace muse::draw
