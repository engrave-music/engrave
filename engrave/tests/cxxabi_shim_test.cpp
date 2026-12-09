// SPDX-License-Identifier: GPL-3.0-only
#include <new>
#include <stdlib.h>

#include <loia/array.h>
#include <loia/atomic.h>
#include <loia/io.h>
#include <loia/sync.h>
#include <loia/test.h>
#include <loia/thread.h>
#include <loia/time.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#ifndef __has_feature
#define __has_feature(x) 0
#endif

#if defined(__linux__) && !__has_feature(address_sanitizer)
extern "C" __attribute__((weak)) int __cxa_thread_atexit_impl(void (*)(void *), void *, void *);
#endif

namespace {

struct GuardPayload {
    loia::u64 magic;
    loia::u32 sequence;
};

loia::Atomic<int> g_static_init_calls{0};

const GuardPayload &contended_static_local() {
    static const GuardPayload instance = [] {
        g_static_init_calls.fetch_add(1, loia::MemoryOrder::AcqRel);
        loia::this_thread::sleep_for(loia::Duration::ms(15));
        return GuardPayload{0xC0FFEE1234567890ULL, 42u};
    }();
    return instance;
}

TEST("CxxAbiShim/StaticLocalGuardConcurrentInitRunsOnce") {
    static constexpr int kThreads = 8;

    struct Rendezvous {
        loia::Mutex<int> remaining{kThreads};
        loia::CondVar cv;

        void arrive_and_wait() {
            auto guard = remaining.lock();
            if (--*guard == 0) {
                cv.notify_all();
            } else {
                cv.wait(guard, [](int count) { return count == 0; });
            }
        }
    };

    Rendezvous start_gate;
    loia::Array<const GuardPayload *, kThreads> observed_ptrs{};
    loia::Array<loia::u64, kThreads> observed_magic{};
    loia::Array<loia::u32, kThreads> observed_seq{};
    loia::Vec<loia::Thread> workers;
    workers.reserve(kThreads);

    for (int i = 0; i < kThreads; ++i) {
        workers.emplace_back([&, i] {
            start_gate.arrive_and_wait();
            const GuardPayload &payload = contended_static_local();
            observed_ptrs[static_cast<loia::usize>(i)] = &payload;
            observed_magic[static_cast<loia::usize>(i)] = payload.magic;
            observed_seq[static_cast<loia::usize>(i)] = payload.sequence;
        });
    }
    for (auto &worker : workers) worker.join();

    CHECK(g_static_init_calls.load(loia::MemoryOrder::Acquire) == 1);
    for (int i = 0; i < kThreads; ++i) {
        const auto idx = static_cast<loia::usize>(i);
        CHECK(observed_ptrs[idx] == observed_ptrs[0]);
        CHECK(observed_magic[idx] == 0xC0FFEE1234567890ULL);
        CHECK(observed_seq[idx] == 42u);
    }
}

struct TlsLog {
    loia::Mutex<loia::Vec<int>> events;

    void record(int tag) { events.lock()->push_back(tag); }
};

struct TlsRecorder {
    TlsLog *log = nullptr;
    int tag = 0;
    bool register_followup = false;

    ~TlsRecorder() {
        if (register_followup && log != nullptr) {
            // Register another thread_local during TLS teardown to exercise re-entrant __cxa_thread_atexit draining.
            thread_local TlsRecorder followup{};
            followup.log = log;
            followup.tag = tag * 10;
        }
        if (log != nullptr) log->record(tag);
    }
};

TEST("CxxAbiShim/ThreadLocalDestructorsRunLifoOnWorkerExit") {
    constexpr int kThreads = 4;
    loia::Array<TlsLog, kThreads> logs;
    loia::Vec<loia::Thread> workers;
    workers.reserve(kThreads);

    for (int i = 0; i < kThreads; ++i) {
        workers.emplace_back([&log = logs[static_cast<loia::usize>(i)]] {
            thread_local TlsRecorder first{};
            first.log = &log;
            first.tag = 1;
            thread_local TlsRecorder second{};
            second.log = &log;
            second.tag = 2;
            second.register_followup = true;
        });
    }
    for (auto &worker : workers) worker.join();

    for (int i = 0; i < kThreads; ++i) {
        auto guard = logs[static_cast<loia::usize>(i)].events.lock();
        REQUIRE(guard->size() == 3u);
        // second destructs first (registering followup=20), then followup runs before first (LIFO).
        CHECK((*guard)[0] == 2);
        CHECK((*guard)[1] == 20);
        CHECK((*guard)[2] == 1);
    }
}

struct alignas(64) OverAligned64 {
    loia::u64 words[8];
};

struct alignas(128) OverAligned128 {
    loia::u64 words[16];
};

TEST("CxxAbiShim/GlobalOperatorNewDeleteAndAlignedOverloads") {
    int *scalar = new int(12345);
    REQUIRE(scalar != nullptr);
    CHECK(*scalar == 12345);
    delete scalar;

    int *arr = new int[8]{1, 2, 3, 4, 5, 6, 7, 8};
    REQUIRE(arr != nullptr);
    CHECK(arr[0] == 1);
    CHECK(arr[7] == 8);
    delete[] arr;

    auto *aligned = new OverAligned64{};
    REQUIRE(aligned != nullptr);
    CHECK((reinterpret_cast<loia::usize>(aligned) % 64u) == 0u);
    aligned->words[0] = 0xAA55AA55ULL;
    aligned->words[7] = 0x55AA55AAULL;
    CHECK(aligned->words[0] == 0xAA55AA55ULL);
    CHECK(aligned->words[7] == 0x55AA55AAULL);
    delete aligned;

    auto *aligned_arr = new OverAligned64[3]{};
    REQUIRE(aligned_arr != nullptr);
    CHECK((reinterpret_cast<loia::usize>(aligned_arr) % 64u) == 0u);
    aligned_arr[2].words[4] = 99u;
    CHECK(aligned_arr[2].words[4] == 99u);
    delete[] aligned_arr;

    int *nt_scalar = new (std::nothrow) int(77);
    REQUIRE(nt_scalar != nullptr);
    CHECK(*nt_scalar == 77);
    delete nt_scalar;

    int *nt_arr = new (std::nothrow) int[4]{10, 20, 30, 40};
    REQUIRE(nt_arr != nullptr);
    CHECK(nt_arr[3] == 40);
    delete[] nt_arr;

    auto *nt_aligned = new (std::nothrow) OverAligned64{};
    REQUIRE(nt_aligned != nullptr);
    CHECK((reinterpret_cast<loia::usize>(nt_aligned) % 64u) == 0u);
    delete nt_aligned;

    auto *nt_aligned_arr = new (std::nothrow) OverAligned64[2]{};
    REQUIRE(nt_aligned_arr != nullptr);
    CHECK((reinterpret_cast<loia::usize>(nt_aligned_arr) % 64u) == 0u);
    delete[] nt_aligned_arr;

    auto *aligned128 = new OverAligned128{};
    REQUIRE(aligned128 != nullptr);
    CHECK((reinterpret_cast<loia::usize>(aligned128) % 128u) == 0u);
    aligned128->words[0] = 0x11223344ULL;
    aligned128->words[15] = 0x55667788ULL;
    CHECK(aligned128->words[0] == 0x11223344ULL);
    CHECK(aligned128->words[15] == 0x55667788ULL);
    delete aligned128;

    auto *nt_aligned128_arr = new (std::nothrow) OverAligned128[2]{};
    REQUIRE(nt_aligned128_arr != nullptr);
    CHECK((reinterpret_cast<loia::usize>(nt_aligned128_arr) % 128u) == 0u);
    delete[] nt_aligned128_arr;

    // Zero-size allocations must still return non-null freeable pointers.
    void *zero_raw = ::operator new(0);
    REQUIRE(zero_raw != nullptr);
    ::operator delete(zero_raw);

    void *zero_aligned = ::operator new(0, std::align_val_t{128}, std::nothrow);
    REQUIRE(zero_aligned != nullptr);
    CHECK((reinterpret_cast<loia::usize>(zero_aligned) % 128u) == 0u);
    ::operator delete(zero_aligned, std::align_val_t{128});
}

struct ExitOrderMarker {
    const char *label;

    ~ExitOrderMarker() { loia::eprintln("{}", label); }
};

[[noreturn]] void exit_with_main_tls_and_static() {
    thread_local ExitOrderMarker tls_marker{"tls_dtor"};
    static ExitOrderMarker static_marker{"static_dtor"};
    loia::ignore = &tls_marker;
    loia::ignore = &static_marker;
    ::exit(1);
}

TEST("CxxAbiShim/MainThreadTlsDestructsBeforeStaticLocal") {
#if defined(__linux__) && !__has_feature(address_sanitizer)
    // PIE on glibc >= 2.18 binds __cxa_thread_atexit_impl and destroys main-thread TLS before statics;
    // the glibc 2.17 / non-PIE fallback registers TLS cleanup via __cxa_atexit, so static_marker runs first.
    if (&__cxa_thread_atexit_impl == nullptr) {
        CHECK_DEATH(exit_with_main_tls_and_static(), "static_dtor\ntls_dtor\n");
        return;
    }
#endif
    CHECK_DEATH(exit_with_main_tls_and_static(), "tls_dtor\nstatic_dtor\n");
}

// TSan's runtime __cxa_guard_acquire spins on atomic CAS without recursive-init detection.
#if !__has_feature(thread_sanitizer)
int recursive_static_local(int depth) {
    if (depth > 4) return depth;
    static const int value = recursive_static_local(depth + 1);
    return value;
}

TEST("CxxAbiShim/RecursiveStaticLocalInitTraps") { CHECK_DEATH(loia::ignore = recursive_static_local(0), "recursive"); }
#endif

} // namespace
