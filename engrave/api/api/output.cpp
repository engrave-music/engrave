module;

#include <loia/macros/try.h>

module engrave;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.api.internal;

namespace engrave {

ExportProgress export_progress() noexcept {
    const auto *budget = engrave::base::io::active_write_budget;
    if (!budget) return {};
    ExportProgress progress;
    switch (budget->stage) {
        case engrave::base::io::WriteBudget::Stage::NONE: break;
        case engrave::base::io::WriteBudget::Stage::CONVERTING: progress.stage = ExportProgress::Stage::CONVERTING; break;
        case engrave::base::io::WriteBudget::Stage::SERIALIZING: progress.stage = ExportProgress::Stage::SERIALIZING; break;
    }
    if (progress.stage != ExportProgress::Stage::NONE) progress.units = budget->stage_units;
    progress.working_bytes = budget->charged;
    return progress;
}

namespace {

// Raw ARGB32 surfaces handed to encoders at once, beyond the page being drawn;
// a single page larger than this still encodes alone.
constexpr loia::usize k_max_queued_png_bytes = 256u << 20;

// Deflate threads for one multi-page PNG render. Pages are drawn in order on
// the calling thread, which alone polls cancellation; workers only encode the
// surfaces handed to them and see the stop flag. The destructor stops and joins
// the workers and frees every surface not yet encoded.
struct PngEncodersShared {
    // Written under shared while workers run; read after the workers have joined.
    loia::Vec<loia::Vec<loia::u8>> encoded;
    loia::Vec<double> encode_seconds;
    // in_flight counts surfaces queued or being encoded.
    loia::Vec<engrave::runtime::PngRaster> queue;
    loia::usize in_flight = 0, in_flight_bytes = 0;
    bool closed = false;
    bool limit_exceeded = false;
    loia::Optional<Error> error;
};

struct PngEncoders {
    using Shared = PngEncodersShared;

    explicit PngEncoders(loia::usize pages, loia::Optional<loia::u64> max_bytes) : max_bytes(max_bytes) {
        auto &s = shared.get_mut();
        s.encoded = loia::Vec<loia::Vec<loia::u8>>(pages);
        s.encode_seconds = loia::Vec<double>(pages);
    }

    ~PngEncoders() { stop_and_join(); }

    PngEncoders(const PngEncoders &) = delete;
    PngEncoders &operator=(const PngEncoders &) = delete;

    loia::usize start(loia::usize count, int first) {
        for (loia::usize i = 0; i < count; ++i) {
            auto thread = loia::Thread::try_spawn([this, first] { loop(first); });
            if (!thread) break;
            threads.push_back(loia::move(*thread));
        }
        return threads.size();
    }

    void stop_and_join() {
        stop.store(true, loia::MemoryOrder::Relaxed);
        shared.lock().unlock();
        work.notify_all();
        for (auto &thread : threads) thread.join();
        threads.clear();
        shared.get_mut().queue.clear();
    }

    void loop(int first) {
        for (;;) {
            engrave::runtime::PngRaster raster;
            {
                auto guard = shared.lock();
                work.wait(guard, [&](const Shared &s) { return stop.load(loia::MemoryOrder::Relaxed) || s.closed || !s.queue.empty(); });
                if (stop.load(loia::MemoryOrder::Relaxed) || guard->queue.empty()) return;
                raster = loia::move(guard->queue.front());
                guard->queue.erase(guard->queue.begin());
            }
            const loia::usize bytes = raster.bytes();
            const auto index = static_cast<loia::usize>(raster.page - first);
            auto result = raster.encode(max_bytes, &encoded_bytes, &stop);
            loia::Vec<loia::u8> page_bytes;
            auto status = engrave::runtime::PngRaster::EncodeStatus::OK;
            double seconds = 0.0;
            loia::Optional<Error> failure;
            if (!result) {
                failure = loia::move(result.error());
            } else {
                status = result->status;
                if (status == engrave::runtime::PngRaster::EncodeStatus::OK) {
                    page_bytes = loia::move(result->bytes);
                    seconds = raster.encode_seconds;
                }
            }
            {
                auto guard = shared.lock();
                --guard->in_flight;
                guard->in_flight_bytes -= bytes;
                if (failure) {
                    if (!guard->error) guard->error = loia::move(failure);
                    stop.store(true, loia::MemoryOrder::Relaxed);
                } else if (status == engrave::runtime::PngRaster::EncodeStatus::LIMIT_EXCEEDED) {
                    guard->limit_exceeded = true;
                    stop.store(true, loia::MemoryOrder::Relaxed);
                } else if (status == engrave::runtime::PngRaster::EncodeStatus::OK && !stop.load(loia::MemoryOrder::Relaxed)) {
                    guard->encoded[index] = loia::move(page_bytes);
                    guard->encode_seconds[index] = seconds;
                }
            }
            progress.signal();
        }
    }

    loia::Optional<loia::u64> max_bytes;
    loia::Mutex<Shared> shared;
    loia::CondVar work;
    engrave::base::PollWait progress;
    loia::Vec<loia::Thread> threads;
    loia::Atomic<bool> stop{false};
    loia::Atomic<loia::u64> encoded_bytes{0};
};

// Empty when no worker thread could start.
loia::Optional<Result<RenderOutput>> render_png_pages(engrave::runtime::EngineContext &context, engrave::score::Score &score,
                                                      engrave::runtime::RenderRequest &backend, loia::i32 first, loia::i32 last,
                                                      loia::usize workers, loia::Optional<loia::u64> max_bytes) {
    const auto count = static_cast<loia::usize>(last - first + 1);
    PngEncoders encoders(count, max_bytes);
    workers = encoders.start(workers, first);
    if (workers == 0) return loia::nullopt;
    const auto poll = [&] { return backend.cancelled && backend.cancelled(); };
    const auto cancelled = [] { return fail(ErrorCode::CANCELLED, "render cancelled"); };
    loia::Vec<double> raster_seconds(count);
    loia::Vec<int> dpis(count);
    // Waits, polling cancellation, until `ready` holds or an encoder stopped;
    // false when the render was cancelled.
    const auto wait_until = [&](loia::MutexGuard<PngEncoders::Shared> &guard, const auto &ready) {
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
    for (loia::i32 page = first; page <= last; ++page) {
        if (encoders.stop.load(loia::MemoryOrder::Relaxed)) break;
        backend.page = page;
        auto raster = engrave::runtime::rasterize_png(context, &score, backend);
        if (!raster) return loia::Unexpected(loia::move(raster.error()));
        const auto index = static_cast<loia::usize>(page - first);
        raster_seconds[index] = raster->raster_seconds;
        dpis[index] = raster->dpi;
        const loia::usize bytes = raster->bytes();
        auto guard = encoders.shared.lock();
        const bool proceed = wait_until(guard, [&](const PngEncoders::Shared &s) {
            return s.in_flight < workers && (s.in_flight == 0 || s.in_flight_bytes + bytes <= k_max_queued_png_bytes);
        });
        if (!proceed) return cancelled();
        if (guard->error || guard->limit_exceeded) break;
        ++guard->in_flight;
        guard->in_flight_bytes += bytes;
        guard->queue.push_back(loia::move(*raster));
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
    if (state.error) return loia::Unexpected(loia::move(*state.error));
    if (state.limit_exceeded) return fail(ErrorCode::RESOURCE_LIMIT, "render exceeds output byte limit");
    RenderOutput output;
    output.pages = loia::move(state.encoded);
    if (engrave::runtime::render_timing_enabled()) {
        for (loia::usize i = 0; i < count; ++i)
            loia::eprintln("render_seconds format=png page={} dpi={} raster={:.9f} encode={:.9f} bytes={}", first + static_cast<int>(i),
                           dpis[i], raster_seconds[i], state.encode_seconds[i], output.pages[i].size());
    }
    return output;
}

} // namespace

Result<loia::i32> Document::page_count(const ScoreSel &selection) {
    auto &document = DocAccess::impl(*this);
    document.engine->check_thread();
    const auto &master = *document.master;
    const auto selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    document.ensure_layout(**selected);
    return static_cast<loia::i32>((*selected)->npages());
}

Result<loia::Vec<PageLayout>> Document::layout(const ScoreSel &selection) {
    auto &document = DocAccess::impl(*this);
    document.engine->check_thread();
    const auto &master = *document.master;
    LOIA_TRY_LET(const auto *score, select_score(master, selection));
    document.ensure_layout(*score);
    loia::Vec<PageLayout> pages;
    loia::i32 next_measure = 0;
    for (const auto *page : score->pages()) {
        PageLayout layout;
        for (const auto *system : page->systems()) {
            const auto first = next_measure;
            for (const auto *item : system->measures()) {
                if (!item->is_measure()) continue;
                const auto *measure = engrave::score::to_measure(item);
                next_measure += measure->is_mm_rest() ? measure->mm_rest_count() : 1;
            }
            // Title frames also occupy systems, but contain no bars.
            if (next_measure != first) layout.systems.push_back({first, next_measure - 1});
        }
        pages.push_back(loia::move(layout));
    }
    return pages;
}

Result<RenderOutput> Document::render(const RenderOptions &options) {
    DocAccess::impl(*this).engine->check_thread();
    if (options.format != RenderFormat::PDF && options.format != RenderFormat::PNG && options.format != RenderFormat::SVG)
        return fail(ErrorCode::INVALID_ARGUMENT, "Unsupported render format");
    const Result<engrave::score::Score *> selected = select_score(*DocAccess::impl(*this).master, options.score);
    if (!selected) return loia::Unexpected(selected.error());
    engrave::score::Score &score = **selected;

    if (options.dpi < min_render_dpi || options.dpi > max_render_dpi) {
        return fail(ErrorCode::INVALID_ARGUMENT,
                    loia::format("the dpi must be between {} and {}, not {}", min_render_dpi, max_render_dpi, options.dpi));
    }
    // the other renderers draw at 72 dpi (PDF points, SVG units) and take no dpi.
    if (options.format != RenderFormat::PNG && options.dpi != RenderOptions{}.dpi) {
        return fail(ErrorCode::INVALID_ARGUMENT, loia::format("dpi applies to PNG, not to {}", to_string(options.format)));
    }
    // The page range is checked against the laid-out page count, so it follows layout.
    DocAccess::impl(*this).ensure_layout(score);
    const auto npages = static_cast<loia::i32>(score.npages());
    if (npages == 0) return fail(ErrorCode::INVALID_ARGUMENT, "the score has no pages");
    const loia::i32 first = options.first_page;
    const loia::i32 last = options.last_page < 0 ? npages - 1 : options.last_page;
    if (first < 0 || last < first || last >= npages) {
        return loia::Unexpected(Error{
            .code = ErrorCode::INVALID_ARGUMENT,
            .message = "the page range is outside the score",
            .reason = Reason::INDEX_OUT_OF_RANGE,
            .range = IndexRange{IndexRange::Kind::PAGE, first < 0 || first >= npages ? first : last, static_cast<loia::usize>(npages)}});
    }

    engrave::runtime::RenderRequest backend;
    backend.png_dpi = options.dpi;
    backend.draw_page_background = options.background;
    backend.transparent = options.transparent;
    if (options.cancelled) backend.cancelled = [cancelled = *options.cancelled] { return cancelled(); };
    backend.first_page = first;
    backend.last_page = last;
    RenderOutput output;
    if (options.format == RenderFormat::PDF) {
        backend.max_bytes = options.max_bytes;
        auto data = engrave::runtime::render_score(**DocAccess::impl(*this).engine->context, &score, options.format, backend);
        if (!data) return loia::Unexpected(loia::move(data.error()));
        output.document = loia::move(*data);
        return output;
    }
    const auto started = loia::SteadyClock::now();
    loia::usize workers = 1;
    const auto report_wall = [&] {
        if (options.format != RenderFormat::PNG || last == first || !engrave::runtime::render_timing_enabled()) return;
        loia::eprintln("render_wall format=png pages={}-{} dpi={} workers={} seconds={:.9f}", first, last, options.dpi, workers,
                       (loia::SteadyClock::now() - started).as_s_f64());
    };
    if (options.format == RenderFormat::PNG && last > first) {
        workers = loia::min(engrave::runtime::render_worker_threads(DocAccess::impl(*this).engine->audio_threads),
                            static_cast<loia::usize>(last - first + 1));
        if (workers > 1) {
            if (auto encoded =
                    render_png_pages(**DocAccess::impl(*this).engine->context, score, backend, first, last, workers, options.max_bytes)) {
                if (*encoded) report_wall();
                return loia::move(*encoded);
            }
            workers = 1;
        }
    }
    output.pages.reserve(static_cast<loia::usize>(last - first + 1));
    loia::u64 total_bytes = 0;
    for (loia::i32 page = first; page <= last; ++page) {
        backend.page = page;
        if (options.max_bytes) backend.max_bytes = *options.max_bytes - total_bytes;
        auto data = engrave::runtime::render_score(**DocAccess::impl(*this).engine->context, &score, options.format, backend);
        if (!data) return loia::Unexpected(loia::move(data.error()));
        total_bytes += data->size();
        output.pages.push_back(loia::move(*data));
    }
    report_wall();
    return output;
}

Result<Positions> Document::positions(PositionKind kind, const ScoreSel &selection) { return positions(kind, selection, {}); }

Result<Positions> Document::positions(PositionKind kind, const ScoreSel &selection, const CaptureOptions &capture) {
    DocAccess::impl(*this).engine->check_thread();
    if (kind != PositionKind::MEASURE && kind != PositionKind::SEGMENT) return fail(ErrorCode::INVALID_ARGUMENT, "unknown position kind");
    const auto cancelled = [&] { return capture.cancelled && (*capture.cancelled)(); };
    if (cancelled()) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    const auto selected = select_score(*DocAccess::impl(*this).master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    DocAccess::impl(*this).ensure_layout(**selected);
    if ((*selected)->npages() == 0) return fail(ErrorCode::INVALID_ARGUMENT, "the score has no pages");

    if (cancelled()) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    const bool segments = kind == PositionKind::SEGMENT;
    Positions result;
    loia::usize element_count = 0;
    // Bounded and cancellable captures preflight the traversal before allocating.
    if (capture.max_bytes || capture.cancelled) {
        loia::usize event_count = 0;
        loia::u64 bytes = 0;
        bool limit_exceeded = false;
        const auto count = [&](loia::usize amount, loia::usize &items) {
            if (cancelled()) return false;
            const auto limit = capture.max_bytes.value_or(loia::max_value<loia::u64>());
            if (bytes > limit || amount > limit - bytes) {
                limit_exceeded = true;
                return false;
            }
            bytes += amount;
            ++items;
            return true;
        };
        LOIA_TRY_LET(const auto size,
                     engrave::runtime::visit_score_positions(
                         *selected, segments,
                         {[&](int, double, double, double, double, int) { return count(sizeof(PositionElement), element_count); },
                          [&](int, int) { return count(sizeof(PositionEvent), event_count); }},
                         false));
        if (limit_exceeded) return fail(ErrorCode::RESOURCE_LIMIT, "position capture byte limit exceeded");
        if (!size) return fail(ErrorCode::CANCELLED, "position capture cancelled");
        result.elements.reserve(element_count);
        result.events.reserve(event_count);
    }
    LOIA_TRY_LET(const auto emitted,
                 engrave::runtime::visit_score_positions(*selected, segments,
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
                                                         true, element_count));
    if (!emitted || cancelled()) return fail(ErrorCode::CANCELLED, "position capture cancelled");
    result.page_width = emitted->first;
    result.page_height = emitted->second;
    return result;
}

} // namespace engrave
