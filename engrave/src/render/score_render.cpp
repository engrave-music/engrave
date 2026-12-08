#include "score_render.h"

#include <cairo/cairo-pdf.h>
#include <cairo/cairo-svg.h>
#include <cairo/cairo.h>
#include <loia/algo.h>
#include <loia/atomic.h>
#include <loia/env.h>
#include <loia/io.h>
#include <loia/math.h>
#include <loia/time.h>
#include <loia/utility.h>

#include "draw/painter.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/runtime_assets.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/score.h"
#include "engraving/rendering/score/scorerenderer.h"

namespace music {
namespace {
struct BoundedStream {
    loia::String bytes;
    loia::Optional<loia::u64> max_bytes;
    loia::Atomic<loia::u64> *shared_bytes = nullptr;
    const loia::Atomic<bool> *shared_stop = nullptr;
    bool limit_exceeded = false;
    bool stopped = false;
};

cairo_status_t append_bytes(void *context, const unsigned char *bytes, unsigned length) noexcept {
    auto &stream = *static_cast<BoundedStream *>(context);
    if (stream.shared_stop && stream.shared_stop->load(loia::MemoryOrder::Relaxed)) {
        stream.stopped = true;
        return CAIRO_STATUS_WRITE_ERROR;
    }
    if (stream.max_bytes) {
        if (stream.shared_bytes) {
            loia::u64 used = stream.shared_bytes->load(loia::MemoryOrder::Relaxed);
            for (;;) {
                if (length > *stream.max_bytes || used > *stream.max_bytes - length) {
                    stream.limit_exceeded = true;
                    return CAIRO_STATUS_WRITE_ERROR;
                }
                if (stream.shared_bytes->compare_exchange_weak(used, used + length, loia::MemoryOrder::Relaxed)) break;
            }
        } else if (length > *stream.max_bytes || stream.bytes.size() > *stream.max_bytes - length) {
            stream.limit_exceeded = true;
            return CAIRO_STATUS_WRITE_ERROR;
        }
    }
    if (length > loia::String::max_size() - stream.bytes.size() || !stream.bytes.try_reserve(stream.bytes.size() + length)) {
        return CAIRO_STATUS_WRITE_ERROR;
    }
    stream.bytes.append(reinterpret_cast<const char *>(bytes), length);
    return CAIRO_STATUS_SUCCESS;
}

engrave::Error cairo_error(cairo_status_t status) {
    return engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, loia::String(cairo_status_to_string(status))};
}

engrave::Error painter_error_to_engrave(const muse::draw::PainterError &err) {
    switch (err.kind) {
        case muse::draw::PainterError::Kind::InvalidArgument: return engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, err.message};
        case muse::draw::PainterError::Kind::Cancelled:
            return engrave::Error{engrave::ErrorCode::CANCELLED, err.message.empty() ? loia::String("render cancelled") : err.message};
        case muse::draw::PainterError::Kind::Limit:
            return engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT,
                                  err.message.empty() ? loia::String("render exceeds output byte limit") : err.message};
        case muse::draw::PainterError::Kind::Runtime:
        case muse::draw::PainterError::Kind::None:
            return engrave::Error{engrave::ErrorCode::ENGINE_FAILURE,
                                  err.message.empty() ? loia::String("Painter did not finish") : err.message};
    }
    return engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, err.message};
}

// ENGRAVE_RENDER_TIMING splits a successful export into drawing (surface setup
// and painting) and encoding (PNG deflate, or Cairo page emission and surface
// finish across the exported page or PDF range), one stderr line per export.
struct RenderTiming {
    static bool enabled() {
        static const bool value = loia::env::has("ENGRAVE_RENDER_TIMING");
        return value;
    }

    loia::TimePoint start = enabled() ? loia::SteadyClock::now() : loia::TimePoint{};
    double encode_seconds = 0;

    loia::TimePoint begin_encode() const { return enabled() ? loia::SteadyClock::now() : loia::TimePoint{}; }

    void end_encode(loia::TimePoint since) {
        if (enabled()) encode_seconds += (loia::SteadyClock::now() - since).as_s_f64();
    }

    double elapsed() const { return enabled() ? (loia::SteadyClock::now() - start).as_s_f64() : 0.0; }

    void report(loia::StrView format, int first_page, int last_page, int dpi, loia::usize bytes) const {
        if (!enabled()) return;
        const double total = (loia::SteadyClock::now() - start).as_s_f64();
        const double raster = loia::max(0.0, total - encode_seconds);
        if (format == "pdf") {
            loia::eprintln("render_seconds format={} pages={}-{} dpi={} raster={:.9f} encode={:.9f} bytes={}", format, first_page,
                           last_page, dpi, raster, encode_seconds, bytes);
        } else {
            loia::eprintln("render_seconds format={} page={} dpi={} raster={:.9f} encode={:.9f} bytes={}", format, first_page, dpi, raster,
                           encode_seconds, bytes);
        }
    }
};

// A drawn PNG page handed out before encoding.
struct RasterOut {
    cairo_surface_t *surface = nullptr;
    int dpi = 0;
    double seconds = 0;
};

engrave::Result<loia::String> render_impl(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format,
                                          const ExportOptions &options, RasterOut *raster) {
    const auto poll = [&] { return options.cancelled && options.cancelled(); };
    if (poll()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
    using namespace mu::engraving;
    if (!score || !score->npages()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Score has no pages"});
    const int npages = static_cast<int>(score->npages());
    if (options.page < 0 || (format != "pdf" && options.page >= npages))
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Page out of range"});
    // A PDF holds a range of pages; PNG and SVG render options.page alone.
    const int first_page_value = options.first_page;
    const int last_page_value = options.last_page >= 0 ? options.last_page : npages - 1;
    if (format == "pdf" && (first_page_value < 0 || last_page_value < first_page_value || last_page_value >= npages))
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Page range out of range"});
    const auto &renderer = score->renderer();
    if (!renderer) return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Score renderer unavailable"});
    const auto inches = renderer->page_size_inch(score);
    int dpi = 72;
    if (format == "png") {
        if (options.png_dpi < 36 || options.png_dpi > 1200)
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "PNG DPI must be between 36 and 1200"});
        dpi = options.png_dpi;
    }
    const double width = inches.width() * dpi, height = inches.height() * dpi;
    if (!loia::is_finite(width) || !loia::is_finite(height) || width <= 0 || height <= 0 || width > 32767 || height > 32767 ||
        width * height > 64e6)
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "Page dimensions exceed rendering limit"});
    BoundedStream stream;
    stream.max_bytes = options.max_bytes;
    RenderTiming timing;
    cairo_surface_t *surface = nullptr;
    if (format == "pdf")
        surface = cairo_pdf_surface_create_for_stream(append_bytes, &stream, width, height);
    else if (format == "svg")
        surface = cairo_svg_surface_create_for_stream(append_bytes, &stream, width, height);
    else if (format == "png")
        surface =
            cairo_image_surface_create(CAIRO_FORMAT_ARGB32, static_cast<int>(loia::ceil(width)), static_cast<int>(loia::ceil(height)));
    else
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Unsupported render format"});
    auto surface_guard = loia::make_defer([surface] {
        if (surface) cairo_surface_destroy(surface);
    });
    if (stream.limit_exceeded) {
        if (poll()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit"});
    }
    if (const cairo_status_t status = cairo_surface_status(surface); status != CAIRO_STATUS_SUCCESS) {
        return loia::Unexpected(cairo_error(status));
    }
    cairo_t *context = cairo_create(surface);
    auto context_guard = loia::make_defer([context] {
        if (context) cairo_destroy(context);
    });
    if (const cairo_status_t status = cairo_status(context); status != CAIRO_STATUS_SUCCESS) {
        return loia::Unexpected(cairo_error(status));
    }
    // Vector surfaces start with an unbounded clip, which Cairo cannot enumerate.
    cairo_rectangle(context, 0, 0, loia::ceil(width), loia::ceil(height));
    cairo_clip(context);
    if (format == "png" && !options.transparent) {
        cairo_save(context);
        cairo_set_source_rgb(context, 1.0, 1.0, 1.0);
        cairo_paint(context);
        cairo_restore(context);
        if (const cairo_status_t status = cairo_status(context); status != CAIRO_STATUS_SUCCESS) {
            return loia::Unexpected(cairo_error(status));
        }
    }
    {
        muse::draw::Painter painter(context, engine.assets().cairo_fonts(), dpi);
        if (painter.has_error()) {
            return loia::Unexpected(painter_error_to_engrave(painter.error()));
        }
        rendering::score::ScoreRenderer::ScorePaintOptions paint_options;
        paint_options.device_dpi = dpi;
        paint_options.from_page = format == "pdf" ? first_page_value : options.page;
        paint_options.to_page = format == "pdf" ? last_page_value : options.page;
        bool page_cancelled = false;
        bool page_limit_exceeded = false;
        loia::Optional<engrave::Error> page_error;
        paint_options.on_new_page = [&]() -> bool {
            if (poll()) {
                page_cancelled = true;
                return false; // previous page drawn, before encoding it
            }
            const auto encode_start = timing.begin_encode();
            cairo_show_page(context);
            timing.end_encode(encode_start);
            if (stream.limit_exceeded) {
                page_limit_exceeded = true;
                return false;
            }
            if (const cairo_status_t status = cairo_status(context); status != CAIRO_STATUS_SUCCESS) {
                page_error = cairo_error(status);
                return false;
            }
            if (poll()) {
                page_cancelled = true;
                return false; // before drawing the next page
            }
            return true;
        };
        paint_options.print_page_background = format == "pdf" ? true : options.draw_page_background;
        renderer->paint_score(&painter, score, paint_options);
        if (page_cancelled) {
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
        }
        if (page_limit_exceeded || stream.limit_exceeded) {
            if (poll()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit"});
        }
        if (page_error) {
            return loia::Unexpected(loia::move(*page_error));
        }
        if (painter.has_error()) {
            return loia::Unexpected(painter_error_to_engrave(painter.error()));
        }
        if (!painter.end_draw()) {
            if (stream.limit_exceeded) {
                if (poll()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
                return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit"});
            }
            if (painter.has_error()) {
                return loia::Unexpected(painter_error_to_engrave(painter.error()));
            }
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Painter did not finish"});
        }
    }
    if (poll())
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"}); // final page drawn, before encoding
    if (stream.limit_exceeded)
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit"});
    if (const cairo_status_t status = cairo_status(context); status != CAIRO_STATUS_SUCCESS) {
        return loia::Unexpected(cairo_error(status));
    }
    if (raster) {
        cairo_surface_flush(surface);
        if (const cairo_status_t status = cairo_surface_status(surface); status != CAIRO_STATUS_SUCCESS) {
            return loia::Unexpected(cairo_error(status));
        }
        // The extra reference outlives this function's context and surface owners.
        raster->surface = cairo_surface_reference(surface);
        raster->dpi = dpi;
        raster->seconds = timing.elapsed();
        return loia::String();
    }
    const auto final_encode_start = timing.begin_encode();
    cairo_status_t write_status = CAIRO_STATUS_SUCCESS;
    if (format == "png")
        write_status = cairo_surface_write_to_png_stream(surface, append_bytes, &stream);
    else
        cairo_show_page(context);
    cairo_surface_finish(surface);
    timing.end_encode(final_encode_start);
    if (stream.limit_exceeded) {
        if (poll()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit"});
    }
    if (write_status != CAIRO_STATUS_SUCCESS) {
        return loia::Unexpected(cairo_error(write_status));
    }
    if (const cairo_status_t status = cairo_surface_status(surface); status != CAIRO_STATUS_SUCCESS) {
        return loia::Unexpected(cairo_error(status));
    }
    const int report_first = format == "pdf" ? first_page_value : options.page;
    const int report_last = format == "pdf" ? last_page_value : options.page;
    timing.report(format, report_first, report_last, dpi, stream.bytes.size());
    if (poll()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::CANCELLED, "render cancelled"});
    return loia::move(stream.bytes);
}
} // namespace

engrave::Result<loia::String> render_score(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format, int page) {
    ExportOptions options;
    options.page = page;
    return render_score(engine, score, format, options);
}

engrave::Result<loia::String> render_score(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format,
                                           const ExportOptions &options) {
    return render_impl(engine, score, format, options, nullptr);
}

engrave::Result<PngRaster> rasterize_png(const EngineContext &engine, mu::engraving::Score *score, const ExportOptions &options) {
    RasterOut out;
    auto drawn = render_impl(engine, score, "png", options, &out);
    if (!drawn) return loia::Unexpected(loia::move(drawn.error()));
    PngRaster raster;
    raster.surface_ = out.surface;
    raster.page = options.page;
    raster.dpi = out.dpi;
    raster.raster_seconds = out.seconds;
    return raster;
}

PngRaster::PngRaster(PngRaster &&other) noexcept
    : page(other.page), dpi(other.dpi), raster_seconds(other.raster_seconds), encode_seconds(other.encode_seconds),
      surface_(loia::exchange(other.surface_, nullptr)) {}

PngRaster &PngRaster::operator=(PngRaster &&other) noexcept {
    if (this != &other) {
        if (surface_) cairo_surface_destroy(surface_);
        surface_ = loia::exchange(other.surface_, nullptr);
        page = other.page;
        dpi = other.dpi;
        raster_seconds = other.raster_seconds;
        encode_seconds = other.encode_seconds;
    }
    return *this;
}

PngRaster::~PngRaster() {
    if (surface_) cairo_surface_destroy(surface_);
}

loia::usize PngRaster::bytes() const noexcept {
    if (!surface_) return 0;
    return static_cast<loia::usize>(cairo_image_surface_get_stride(surface_)) *
           static_cast<loia::usize>(cairo_image_surface_get_height(surface_));
}

engrave::Result<PngRaster::EncodedPage> PngRaster::encode(loia::Optional<loia::u64> max_bytes, loia::Atomic<loia::u64> *shared_bytes,
                                                          const loia::Atomic<bool> *shared_stop) {
    cairo_surface_t *surface = loia::exchange(surface_, nullptr);
    auto surface_guard = loia::make_defer([surface] {
        if (surface) cairo_surface_destroy(surface);
    });
    if (!surface) return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "PNG page has no surface"});
    const auto start = RenderTiming::enabled() ? loia::SteadyClock::now() : loia::TimePoint{};
    BoundedStream stream;
    stream.max_bytes = max_bytes;
    stream.shared_bytes = shared_bytes;
    stream.shared_stop = shared_stop;
    const cairo_status_t write_status = cairo_surface_write_to_png_stream(surface, append_bytes, &stream);
    cairo_surface_finish(surface);
    if (RenderTiming::enabled()) encode_seconds = (loia::SteadyClock::now() - start).as_s_f64();
    if (stream.limit_exceeded) return EncodedPage{EncodeStatus::LIMIT_EXCEEDED, {}};
    if (stream.stopped) return EncodedPage{EncodeStatus::STOPPED, {}};
    if (write_status != CAIRO_STATUS_SUCCESS) return loia::Unexpected(cairo_error(write_status));
    if (const cairo_status_t status = cairo_surface_status(surface); status != CAIRO_STATUS_SUCCESS) {
        return loia::Unexpected(cairo_error(status));
    }
    return EncodedPage{EncodeStatus::OK, loia::move(stream.bytes)};
}

bool render_timing_enabled() { return RenderTiming::enabled(); }
} // namespace music
