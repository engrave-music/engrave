#include <atomic>
#include <cstdio>
#include <exception>
#include <limits>

#include <base/algo.h>
#include <base/expected.h>
#include <base/fmt.h>
#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/sync.h>
#include <base/thread.h>
#include <base/time.h>
#include <base/traits.h>
#include <base/utility.h>
#include <base/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/state.h"
#include "engrave/src/render/score_render.h"
#include "engrave/src/runtime/worker_threads.h"
#include "engrave/src/score/export_options.h"
#include "engrave/src/score/score_positions.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/score.h"
#include "engraving/engravingproject.h"
#include "global/pollwait.h"
#include <engrave/document.h>

namespace engrave {
namespace {

base::Unexpected<Error> fail(ErrorCode code, base::String message) { return base::Unexpected(Error{code, base::move(message)}); }

base::Vec<base::u8> bytes_of(base::StrView data) {
    const auto *first = reinterpret_cast<const base::u8 *>(data.data());
    return base::Vec<base::u8>(first, first + data.size());
}

const char *backend_name(RenderFormat format) {
    switch (format) {
        case RenderFormat::PDF: return "pdf";
        case RenderFormat::PNG: return "png";
        case RenderFormat::SVG: return "svg";
    }
    return nullptr;
}

// Raw ARGB32 surfaces handed to encoders at once, beyond the page being drawn;
// a single page larger than this still encodes alone.
constexpr base::usize k_max_queued_png_bytes = 256u << 20;

// Deflate threads for one multi-page PNG render. Pages are drawn in order on
// the calling thread, which alone polls cancellation; workers only encode the
// surfaces handed to them and see the stop flag. The destructor stops and joins
// the workers and frees every surface not yet encoded.
struct PngEncodersShared {
    // Written under shared while workers run; read after the workers have joined.
    base::Vec<base::Vec<base::u8>> encoded;
    base::Vec<double> encode_seconds;
    // in_flight counts surfaces queued or being encoded.
    base::Vec<music::PngRaster> queue;
    base::usize in_flight = 0, in_flight_bytes = 0;
    bool closed = false;
    bool limit_exceeded = false;
    std::exception_ptr error;
};

struct PngEncoders {
    using Shared = PngEncodersShared;

    explicit PngEncoders(base::usize pages, base::Optional<base::u64> max_bytes) : max_bytes(max_bytes) {
        auto &s = shared.get_mut();
        s.encoded = base::Vec<base::Vec<base::u8>>(pages);
        s.encode_seconds = base::Vec<double>(pages);
    }

    ~PngEncoders() { stop_and_join(); }

    PngEncoders(const PngEncoders &) = delete;
    PngEncoders &operator=(const PngEncoders &) = delete;

    base::usize start(base::usize count, int first) {
        for (base::usize i = 0; i < count; ++i) {
            auto thread = base::Thread::try_spawn([this, first] { loop(first); });
            if (!thread) break;
            threads.push_back(base::move(*thread));
        }
        return threads.size();
    }

    void stop_and_join() {
        stop.store(true, std::memory_order_relaxed);
        shared.lock().unlock();
        work.notify_all();
        for (auto &thread : threads) thread.join();
        threads.clear();
        shared.get_mut().queue.clear();
    }

    void loop(int first) {
        for (;;) {
            music::PngRaster raster;
            {
                auto guard = shared.lock();
                work.wait(guard, [&](const Shared &s) { return stop.load(std::memory_order_relaxed) || s.closed || !s.queue.empty(); });
                if (stop.load(std::memory_order_relaxed) || guard->queue.empty()) return;
                raster = base::move(guard->queue.front());
                guard->queue.erase(guard->queue.begin());
            }
            const base::usize bytes = raster.bytes();
            const auto index = static_cast<base::usize>(raster.page - first);
            base::Vec<base::u8> page_bytes;
            auto status = music::PngRaster::EncodeStatus::OK;
            double seconds = 0.0;
            std::exception_ptr failure;
            try {
                auto result = raster.encode(max_bytes, &encoded_bytes, &stop);
                status = result.status;
                if (status == music::PngRaster::EncodeStatus::OK) {
                    page_bytes = bytes_of(result.bytes);
                    seconds = raster.encode_seconds;
                }
            } catch (...) {
                failure = std::current_exception();
            }
            {
                auto guard = shared.lock();
                --guard->in_flight;
                guard->in_flight_bytes -= bytes;
                if (failure) {
                    if (!guard->error) guard->error = base::move(failure);
                    stop.store(true, std::memory_order_relaxed);
                } else if (status == music::PngRaster::EncodeStatus::LIMIT_EXCEEDED) {
                    guard->limit_exceeded = true;
                    stop.store(true, std::memory_order_relaxed);
                } else if (status == music::PngRaster::EncodeStatus::OK && !stop.load(std::memory_order_relaxed)) {
                    guard->encoded[index] = base::move(page_bytes);
                    guard->encode_seconds[index] = seconds;
                }
            }
            progress.signal();
        }
    }

    base::Optional<base::u64> max_bytes;
    base::Mutex<Shared> shared;
    base::CondVar work;
    muse::PollWait progress;
    base::Vec<base::Thread> threads;
    std::atomic<bool> stop{false};
    std::atomic<base::u64> encoded_bytes{0};
};

// Empty when no worker thread could start.
base::Optional<Result<RenderOutput>> render_png_pages(const music::EngineContext &context, mu::engraving::Score &score,
                                                      music::ExportOptions &backend, base::i32 first, base::i32 last, base::usize workers,
                                                      base::Optional<base::u64> max_bytes) {
    const auto count = static_cast<base::usize>(last - first + 1);
    PngEncoders encoders(count, max_bytes);
    workers = encoders.start(workers, first);
    if (workers == 0) return base::nullopt;
    const auto poll = [&] { return backend.cancelled && backend.cancelled(); };
    const auto cancelled = [] { return fail(ErrorCode::CANCELLED, "render cancelled"); };
    base::Vec<double> raster_seconds(count);
    base::Vec<int> dpis(count);
    // Waits, polling cancellation, until `ready` holds or an encoder stopped;
    // false when the render was cancelled.
    const auto wait_until = [&](base::MutexGuard<PngEncoders::Shared> &guard, const auto &ready) {
        while (!guard->error && !guard->limit_exceeded && !ready(*guard)) {
            encoders.progress.wait(encoders.shared, guard,
                                   [&](const PngEncoders::Shared &s) { return s.error || s.limit_exceeded || ready(s); });
            if (guard->error || guard->limit_exceeded || ready(*guard)) break;
            guard.unlock();
            const bool stop = poll();
            guard = encoders.shared.lock();
            if (stop) return false;
        }
        return true;
    };
    for (base::i32 page = first; page <= last; ++page) {
        if (encoders.stop.load(std::memory_order_relaxed)) break;
        backend.page = page;
        auto raster = music::rasterize_png(context, &score, backend);
        if (!raster) return base::Unexpected(base::move(raster.error()));
        const auto index = static_cast<base::usize>(page - first);
        raster_seconds[index] = raster->raster_seconds;
        dpis[index] = raster->dpi;
        const base::usize bytes = raster->bytes();
        auto guard = encoders.shared.lock();
        const bool proceed = wait_until(guard, [&](const PngEncoders::Shared &s) {
            return s.in_flight < workers && (s.in_flight == 0 || s.in_flight_bytes + bytes <= k_max_queued_png_bytes);
        });
        if (!proceed) return cancelled();
        if (guard->error || guard->limit_exceeded) break;
        ++guard->in_flight;
        guard->in_flight_bytes += bytes;
        guard->queue.push_back(base::move(*raster));
        guard.unlock();
        encoders.work.notify_one();
    }
    {
        auto guard = encoders.shared.lock();
        guard->closed = true;
        guard.unlock();
        encoders.work.notify_all();
        guard = encoders.shared.lock();
        if (!wait_until(guard, [](const PngEncoders::Shared &s) { return s.in_flight == 0; })) return cancelled();
    }
    encoders.stop_and_join();
    if (const auto &hook = api::on_png_encoders_joined_for_test()) hook();
    if (poll()) return cancelled();
    auto &state = encoders.shared.get_mut();
    if (state.error) std::rethrow_exception(state.error);
    if (state.limit_exceeded) return fail(ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit");
    RenderOutput output;
    output.pages = base::move(state.encoded);
    if (music::render_timing_enabled()) {
        for (base::usize i = 0; i < count; ++i)
            std::fprintf(stderr, "render_seconds format=png page=%d dpi=%d raster=%.9f encode=%.9f bytes=%llu\n",
                         first + static_cast<int>(i), dpis[i], raster_seconds[i], state.encode_seconds[i],
                         static_cast<unsigned long long>(output.pages[i].size()));
    }
    return output;
}

} // namespace

namespace api {
muse::UniqueFn<void() const> &on_png_encoders_joined_for_test() {
    thread_local muse::UniqueFn<void() const> hook;
    return hook;
}
} // namespace api

Result<base::i32> Document::page_count(const ScoreSel &selection) {
    impl_->engine->check_thread();
    const Result<mu::engraving::Score *> selected = select_score(*impl_->project->master_score(), selection);
    if (!selected) return base::Unexpected(selected.error());
    impl_->ensure_layout(**selected);
    return static_cast<base::i32>((*selected)->npages());
}

Result<RenderOutput> Document::render(const RenderOptions &options) {
    impl_->engine->check_thread();
    const char *format_name = backend_name(options.format);
    if (!format_name) return fail(ErrorCode::INVALID_ARGUMENT, "Unsupported render format");
    const Result<mu::engraving::Score *> selected = select_score(*impl_->project->master_score(), options.score);
    if (!selected) return base::Unexpected(selected.error());
    mu::engraving::Score &score = **selected;
    impl_->ensure_layout(score);

    if (options.dpi < min_render_dpi || options.dpi > max_render_dpi) {
        return fail(ErrorCode::INVALID_ARGUMENT,
                    base::format("the dpi must be between {} and {}, not {}", min_render_dpi, max_render_dpi, options.dpi));
    }
    // the other renderers draw at 72 dpi (PDF points, SVG units) and take no dpi.
    if (options.format != RenderFormat::PNG && options.dpi != RenderOptions{}.dpi) {
        return fail(ErrorCode::INVALID_ARGUMENT, base::format("dpi applies to PNG, not to {}", to_string(options.format)));
    }
    const auto npages = static_cast<base::i32>(score.npages());
    if (npages == 0) return fail(ErrorCode::INVALID_ARGUMENT, "the score has no pages");
    const base::i32 first = options.first_page;
    const base::i32 last = options.last_page < 0 ? npages - 1 : options.last_page;
    if (first < 0 || last < first || last >= npages) {
        return fail(ErrorCode::INVALID_ARGUMENT,
                    base::format("the page range {}..{} is outside the score's 0..{}", first, last, npages - 1));
    }

    music::ExportOptions backend;
    backend.png_dpi = options.dpi;
    backend.draw_page_background = options.background;
    backend.transparent = options.transparent;
    if (options.cancelled) backend.cancelled = [cancelled = *options.cancelled] { return cancelled(); };
    backend.first_page = first;
    backend.last_page = last;
    const base::StrView format = format_name;
    RenderOutput output;
    if (options.format == RenderFormat::PDF) {
        backend.max_bytes = options.max_bytes;
        auto data = music::render_score(**impl_->engine->context, &score, format, backend);
        if (!data) return base::Unexpected(base::move(data.error()));
        output.document = bytes_of(*data);
        return output;
    }
    const auto started = base::SteadyClock::now();
    base::usize workers = 1;
    const auto report_wall = [&] {
        if (options.format != RenderFormat::PNG || last == first || !music::render_timing_enabled()) return;
        std::fprintf(stderr, "render_wall format=png pages=%d-%d dpi=%d workers=%llu seconds=%.9f\n", first, last, options.dpi,
                     static_cast<unsigned long long>(workers), (base::SteadyClock::now() - started).as_s_f64());
    };
    if (options.format == RenderFormat::PNG && last > first) {
        workers = base::min(music::render_worker_threads(impl_->engine->audio_threads), static_cast<base::usize>(last - first + 1));
        if (workers > 1) {
            if (auto encoded = render_png_pages(**impl_->engine->context, score, backend, first, last, workers, options.max_bytes)) {
                if (*encoded) report_wall();
                return base::move(*encoded);
            }
            workers = 1;
        }
    }
    output.pages.reserve(static_cast<base::usize>(last - first + 1));
    base::u64 total_bytes = 0;
    for (base::i32 page = first; page <= last; ++page) {
        backend.page = page;
        if (options.max_bytes) backend.max_bytes = *options.max_bytes - total_bytes;
        auto data = music::render_score(**impl_->engine->context, &score, format, backend);
        if (!data) return base::Unexpected(base::move(data.error()));
        total_bytes += data->size();
        output.pages.push_back(bytes_of(*data));
    }
    report_wall();
    return output;
}

Result<Positions> Document::positions(PositionKind kind, const ScoreSel &selection) { return positions(kind, selection, {}); }

Result<Positions> Document::positions(PositionKind kind, const ScoreSel &selection, const CaptureOptions &capture) {
    impl_->engine->check_thread();
    if (kind != PositionKind::MEASURE && kind != PositionKind::SEGMENT) return fail(ErrorCode::INVALID_ARGUMENT, "unknown position kind");
    const auto cancelled = [&] { return capture.cancelled && (*capture.cancelled)(); };
    if (cancelled()) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    const auto selected = select_score(*impl_->project->master_score(), selection);
    if (!selected) return base::Unexpected(selected.error());
    impl_->ensure_layout(**selected);
    if ((*selected)->npages() == 0) return fail(ErrorCode::INVALID_ARGUMENT, "the score has no pages");

    if (cancelled()) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    base::usize element_count = 0, event_count = 0;
    base::u64 bytes = 0;
    bool limit_exceeded = false;
    const auto count = [&](base::usize amount, base::usize &items) {
        if (cancelled()) return false;
        const auto limit = capture.max_bytes.value_or(std::numeric_limits<base::u64>::max());
        if (bytes > limit || amount > limit - bytes) {
            limit_exceeded = true;
            return false;
        }
        bytes += amount;
        ++items;
        return true;
    };
    const bool segments = kind == PositionKind::SEGMENT;
    const auto size = music::visit_score_positions(
        *selected, segments,
        {[&](int, double, double, double, double, int) { return count(sizeof(PositionElement), element_count); },
         [&](int, int) { return count(sizeof(PositionEvent), event_count); }},
        false);
    if (limit_exceeded) return fail(ErrorCode::RESOURCE_LIMIT, "position capture byte limit exceeded");
    if (!size) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    Positions result;
    result.page_width = size->first;
    result.page_height = size->second;
    result.elements.reserve(element_count);
    result.events.reserve(event_count);
    const auto emitted = music::visit_score_positions(*selected, segments,
                                                      {[&](int id, double x, double y, double sx, double sy, int page) {
                                                           if (cancelled()) return false;
                                                           result.elements.push_back({id, x, y, sx, sy, page});
                                                           return true;
                                                       },
                                                       [&](int id, int time) {
                                                           if (cancelled()) return false;
                                                           result.events.push_back({id, time});
                                                           return true;
                                                       }},
                                                      true, element_count);
    if (!emitted || cancelled()) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    return result;
}

} // namespace engrave
