#pragma once

#include <loia/atomic.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>

#include "engrave/src/score/export_options.h"
#include <engrave/error.h>

struct _cairo_surface;

namespace mu::engraving {
struct Score;
} // namespace mu::engraving

namespace music {
struct EngineContext;

engrave::Result<loia::String> render_score(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format, int page);
engrave::Result<loia::String> render_score(const EngineContext &engine, mu::engraving::Score *score, loia::StrView format,
                                           const ExportOptions &options);

// One page drawn for PNG and not yet deflated. It owns its image surface
// alone, so encode() may run on any one thread while the engine draws on.
struct PngRaster {
    PngRaster() = default;
    PngRaster(PngRaster &&other) noexcept;
    PngRaster &operator=(PngRaster &&other) noexcept;
    ~PngRaster();

    enum class EncodeStatus { OK, LIMIT_EXCEEDED, STOPPED };

    struct EncodedPage {
        EncodeStatus status = EncodeStatus::OK;
        loia::String bytes;
    };

    // Raw pixel memory; bounds how many pages may wait to be encoded.
    loia::usize bytes() const noexcept;
    // Deflates the page and releases the surface; stops when shared_bytes + chunk
    // exceeds max_bytes or shared_stop becomes true, and returns an error on a
    // Cairo failure.
    engrave::Result<EncodedPage> encode(loia::Optional<loia::u64> max_bytes = {}, loia::Atomic<loia::u64> *shared_bytes = nullptr,
                                        const loia::Atomic<bool> *shared_stop = nullptr);

    int page = 0, dpi = 0;
    double raster_seconds = 0, encode_seconds = 0;

private:
    friend engrave::Result<PngRaster> rasterize_png(const EngineContext &, mu::engraving::Score *, const ExportOptions &);
    _cairo_surface *surface_ = nullptr;
};

// Draws options.page exactly as render_score(..., "png", options) does, polling
// options.cancelled the same way, but stops before encoding.
engrave::Result<PngRaster> rasterize_png(const EngineContext &engine, mu::engraving::Score *score, const ExportOptions &options);

bool render_timing_enabled();
} // namespace music
