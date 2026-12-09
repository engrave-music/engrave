// SPDX-License-Identifier: GPL-3.0-only
// Windows counting probe only: patch the executable's UCRT import slots. Static
// engine and codec objects are covered; allocations internal to external DLLs
// (cairo, system libraries, CRT internals) are outside this accounting boundary.
#include <new> // std::align_val_t / std::nothrow_t in the global operator new overloads
#include <stdlib.h>

#include <windows.h>
#include <loia/algo.h>
#include <loia/alloc.h>
#include <loia/array.h>
#include <loia/fmt.h>
#include <loia/fs.h>
#include <loia/io.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <malloc.h>

#include <engrave/engrave.h>
#include <engrave/fs.h>

struct Metrics {
    enum { OP_NEW, OP_DELETE, OP_MALLOC, OP_REALLOC, OP_FREE, OP_CALLOC, OP_ALIGNED_NEW };

    static inline thread_local bool enabled = false;
    static inline loia::u64 counts[1][7]{};
    static inline loia::u64 bytes = 0;

    static void count(int op) {
        if (enabled) ++counts[0][op];
    }

    static void allocated(loia::usize n) {
        if (enabled) bytes += n;
    }
};

#ifndef ENGRAVE_PROBE_NO_HOOKS
namespace {
auto original_malloc = &::malloc;
auto original_realloc = &::realloc;
auto original_free = &::free;
auto original_calloc = &::calloc;

void *count_malloc(loia::usize n) {
    Metrics::count(Metrics::OP_MALLOC);
    Metrics::allocated(n);
    return original_malloc(n);
}

void *count_realloc(void *p, loia::usize n) {
    Metrics::count(Metrics::OP_REALLOC);
    Metrics::allocated(n);
    return original_realloc(p, n);
}

void count_free(void *p) {
    if (p) Metrics::count(Metrics::OP_FREE);
    original_free(p);
}

void *count_calloc(loia::usize n, loia::usize s) {
    Metrics::count(Metrics::OP_CALLOC);
    Metrics::allocated(n * s);

    return original_calloc(n, s);
}
} // namespace

void install_allocation_hooks() {
    auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
    auto *dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
    auto *nt = reinterpret_cast<IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    auto *desc =
        reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    unsigned installed = 0;
    for (; desc->Name; ++desc) {
        if (!desc->OriginalFirstThunk) continue;
        auto *names = reinterpret_cast<IMAGE_THUNK_DATA *>(base + desc->OriginalFirstThunk);
        auto *slots = reinterpret_cast<IMAGE_THUNK_DATA *>(base + desc->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto *entry = reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData);
            const loia::StrView name(reinterpret_cast<const char *>(entry->Name));
            ULONG_PTR replacement = 0;
            if (name == "malloc") {
                original_malloc = reinterpret_cast<decltype(original_malloc)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_malloc);
                installed |= 1;
            }
            if (name == "realloc") {
                original_realloc = reinterpret_cast<decltype(original_realloc)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_realloc);
                installed |= 2;
            }
            if (name == "free") {
                original_free = reinterpret_cast<decltype(original_free)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_free);
                installed |= 4;
            }
            if (name == "calloc") {
                original_calloc = reinterpret_cast<decltype(original_calloc)>(slots->u1.Function);
                replacement = reinterpret_cast<ULONG_PTR>(&count_calloc);
                installed |= 8;
            }
            if (!replacement) continue;
            DWORD previous = 0, ignored = 0;
            if (!VirtualProtect(&slots->u1.Function, sizeof(ULONG_PTR), PAGE_READWRITE, &previous))
                loia::panic("IAT VirtualProtect failed");
            slots->u1.Function = replacement;
            if (!VirtualProtect(&slots->u1.Function, sizeof(ULONG_PTR), previous, &ignored)) loia::panic("IAT protection restore failed");
        }
    }
    if (installed != 15) loia::panic("malloc/realloc/free/calloc imports not all hooked");
    const loia::u64 bytes_before = Metrics::bytes;
    Metrics::enabled = true;
    auto volatile malloc_entry = &::malloc;
    auto volatile realloc_entry = &::realloc;
    auto volatile calloc_entry = &::calloc;
    auto volatile free_entry = &::free;
    auto *p = malloc_entry(16);
    if (!p) loia::oom_abort();
    auto *q = realloc_entry(p, 32);
    if (!q) {
        count_free(p);
        loia::oom_abort();
    }
    free_entry(q);
    auto *zeroed = calloc_entry(2, 16);
    if (!zeroed) loia::oom_abort();
    free_entry(zeroed);
    auto *object = ::operator new(16);
    ::operator delete(object);
    auto *aligned = ::operator new(64, std::align_val_t{64});
    ::operator delete(aligned, std::align_val_t{64});
    Metrics::enabled = false;
    // Exact counts and bytes: malloc(16) and new(16) reach count_malloc, realloc(32),
    // calloc(2, 16), aligned new(64); free, the calloc free and delete reach count_free.
    if (Metrics::counts[0][Metrics::OP_NEW] != 2 || Metrics::counts[0][Metrics::OP_DELETE] != 2 ||
        Metrics::counts[0][Metrics::OP_MALLOC] != 2 || Metrics::counts[0][Metrics::OP_REALLOC] != 1 ||
        Metrics::counts[0][Metrics::OP_FREE] != 3 || Metrics::counts[0][Metrics::OP_CALLOC] != 1 ||
        Metrics::counts[0][Metrics::OP_ALIGNED_NEW] != 1 || Metrics::bytes - bytes_before != 160)
        loia::panic("allocation hook self-check failed");
    for (auto &phase : Metrics::counts)
        for (auto &count : phase) count = 0;
    Metrics::bytes = 0;
}

void *operator new(loia::usize n) {
    Metrics::count(Metrics::OP_NEW);
    if (auto *p = count_malloc(n ? n : 1)) return p;
    loia::oom_abort();
}

void *operator new[](loia::usize n) { return ::operator new(n); }

void operator delete(void *p) noexcept {
    if (p) Metrics::count(Metrics::OP_DELETE);
    ::free(p);
}

void operator delete[](void *p) noexcept { ::operator delete(p); }

void operator delete(void *p, loia::usize) noexcept { ::operator delete(p); }

void operator delete[](void *p, loia::usize) noexcept { ::operator delete(p); }

void *operator new(loia::usize n, std::align_val_t a) {
    Metrics::count(Metrics::OP_NEW);
    Metrics::count(Metrics::OP_ALIGNED_NEW);
    Metrics::allocated(n);
    if (auto *p = _aligned_malloc(n ? n : 1, static_cast<loia::usize>(a))) return p;
    loia::oom_abort();
}

void *operator new[](loia::usize n, std::align_val_t a) { return ::operator new(n, a); }

void operator delete(void *p, std::align_val_t) noexcept {
    if (p) Metrics::count(Metrics::OP_DELETE);
    _aligned_free(p);
}

void operator delete[](void *p, std::align_val_t a) noexcept { ::operator delete(p, a); }

void operator delete(void *p, loia::usize, std::align_val_t a) noexcept { ::operator delete(p, a); }

void operator delete[](void *p, loia::usize, std::align_val_t a) noexcept { ::operator delete(p, a); }

void *operator new(loia::usize n, const std::nothrow_t &) noexcept {
    Metrics::count(Metrics::OP_NEW);
    return count_malloc(n ? n : 1);
}

void *operator new[](loia::usize n, const std::nothrow_t &tag) noexcept { return ::operator new(n, tag); }

void operator delete(void *p, const std::nothrow_t &) noexcept { ::operator delete(p); }

void operator delete[](void *p, const std::nothrow_t &) noexcept { ::operator delete(p); }

void *operator new(loia::usize n, std::align_val_t a, const std::nothrow_t &) noexcept {
    Metrics::count(Metrics::OP_NEW);
    Metrics::count(Metrics::OP_ALIGNED_NEW);
    Metrics::allocated(n);
    return _aligned_malloc(n ? n : 1, static_cast<loia::usize>(a));
}

void *operator new[](loia::usize n, std::align_val_t a, const std::nothrow_t &tag) noexcept { return ::operator new(n, a, tag); }

void operator delete(void *p, std::align_val_t a, const std::nothrow_t &) noexcept { ::operator delete(p, a); }

void operator delete[](void *p, std::align_val_t a, const std::nothrow_t &) noexcept { ::operator delete(p, a); }

#endif // ENGRAVE_PROBE_NO_HOOKS

// Counts requested allocation bytes (realloc counts its full requested size),
// not live/peak heap size. External DLL allocations are excluded. Engine setup
// is outside each sample; render ensures layout and captures all SVG pages.
int main(int argc, char **argv) {
    if (argc != 4) {
        loia::eprintln("usage: score_allocations ASSETS INPUT_ROOT OUTPUT_JSON");
        return 2;
    }
    auto fail = [](const char *msg) -> int {
        Metrics::enabled = false;
        loia::eprintln("{}", msg);
        return 1;
    };
#ifndef ENGRAVE_PROBE_NO_HOOKS
    install_allocation_hooks();
#endif
    auto engine = engrave::Engine::create({.resources = argv[1]});
    if (!engine) return fail(engine.error().message.c_str());
    constexpr const char *files[] = {"golden/layout_elements.mscx",
                                     "golden/tab_grace_prebend.mscx",
                                     "golden/repeat_with_2_voltas.mscx",
                                     "golden/hairpins_and_repeats.mscx",
                                     "golden/custom_part_name.mscx",
                                     "golden/ghost_note.mscx",
                                     "golden/lyrics.mscx",
                                     "audio/mix_parts.mscz",
                                     "evening.musicxml",
                                     "golden/bend.gp"};
    auto out = loia::fs::File::open(argv[3], loia::fs::OpenMode::WriteTruncate);
    if (!out) return fail("cannot open output JSON");
    loia::String json = "{\"runs\":5,\"format\":\"SVG\",\"files\":[";
    loia::u64 total_count = 0, total_bytes = 0;
    double total_ms = 0;
    bool first = true;
    for (auto file : files) {
        loia::Array<loia::u64, 5> counts{}, bytes{};
        loia::Array<double, 5> times{};
        for (int run = 0; run < 5; ++run) {
            const auto path = engrave::fs::join(argv[2], file);
            for (auto &n : Metrics::counts[0]) n = 0;
            Metrics::bytes = 0;
            const auto start = loia::SteadyClock::now();
            Metrics::enabled = true;
            {
                auto doc = (*engine)->open(path);
                if (!doc) return fail(doc.error().message.c_str());
                auto rendered = (*doc)->render({.format = engrave::RenderFormat::SVG});
                if (!rendered) return fail(rendered.error().message.c_str());
            }
            Metrics::enabled = false;
            times[run] = (loia::SteadyClock::now() - start).as_s_f64() * 1000.0;
            counts[run] = Metrics::counts[0][Metrics::OP_MALLOC] + Metrics::counts[0][Metrics::OP_REALLOC] +
                          Metrics::counts[0][Metrics::OP_CALLOC] + Metrics::counts[0][Metrics::OP_ALIGNED_NEW];
            bytes[run] = Metrics::bytes;
        }
        loia::sort(counts.begin(), counts.end());
        loia::sort(bytes.begin(), bytes.end());
        loia::sort(times.begin(), times.end());
        if (!first) json.push_back(',');
        first = false;
        loia::format_to(json, "{{\"file\":\"{}\",\"allocations\":{},\"bytes\":{},\"ms\":{:.6g}}}", file, counts[2], bytes[2], times[2]);
        total_count += counts[2];
        total_bytes += bytes[2];
        total_ms += times[2];
    }
    loia::format_to(json, "],\"total\":{{\"allocations\":{},\"bytes\":{},\"ms\":{:.6g}}}}}\n", total_count, total_bytes, total_ms);
    if (!out->write_all(json.view().as_bytes()).is_ok() || !out->close().is_ok()) return fail("cannot write output JSON");
    // Echo the report back from disk, as the former stream copy did.
    if (auto report = loia::fs::read_file_string(argv[3])) loia::ignore = loia::io::write_stdout(report->view());
    return 0;
}
