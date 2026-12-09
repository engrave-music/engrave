// SPDX-License-Identifier: GPL-3.0-only
// Verifies that partial replacement of only the 4 base global operator new/delete overloads
// preserves exact 1:1 allocator pairing across all array, sized, and nothrow overloads provided
// as weak defaults by cxxabi_shim.cpp.

#include <new>
#include <stdlib.h>

#if defined(_WIN32)
#include <malloc.h>
#endif

#include <loia/alloc.h>
#include <loia/atomic.h>
#include <loia/test.h>
#include <loia/types.h>

#ifndef __has_feature
#define __has_feature(x) 0
#endif

namespace {

thread_local bool g_counting = false;
loia::Atomic<loia::u64> g_unaligned_allocs{0};
loia::Atomic<loia::u64> g_unaligned_frees{0};
loia::Atomic<loia::u64> g_aligned_allocs{0};
loia::Atomic<loia::u64> g_aligned_frees{0};

struct alignas(64) OverAligned64 {
    loia::u64 words[8];
};

template <class T>
T *prevent_elision(T *p) noexcept {
    asm volatile("" : "+r"(p) : : "memory");
    return p;
}

} // namespace

#if !__has_feature(address_sanitizer) && !__has_feature(thread_sanitizer)

void *operator new(loia::usize size) {
    if (g_counting) g_unaligned_allocs.fetch_add(1, loia::MemoryOrder::Relaxed);
    if (void *p = ::malloc(size ? size : 1)) return p;
    loia::oom_abort();
}

void operator delete(void *ptr) noexcept {
    if (g_counting && ptr != nullptr) g_unaligned_frees.fetch_add(1, loia::MemoryOrder::Relaxed);
    ::free(ptr);
}

void *operator new(loia::usize size, std::align_val_t align) {
    if (g_counting) g_aligned_allocs.fetch_add(1, loia::MemoryOrder::Relaxed);
    const auto a = static_cast<loia::usize>(align);
    const loia::usize n = size ? size : 1;
#if defined(_WIN32)
    if (void *p = _aligned_malloc(n, a)) return p;
#else
    const loia::usize eff_align = a < sizeof(void *) ? sizeof(void *) : a;
    void *p = nullptr;
    if (::posix_memalign(&p, eff_align, n) == 0 && p != nullptr) return p;
#endif
    loia::oom_abort();
}

void operator delete(void *ptr, std::align_val_t) noexcept {
    if (g_counting && ptr != nullptr) g_aligned_frees.fetch_add(1, loia::MemoryOrder::Relaxed);
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    ::free(ptr);
#endif
}

#endif // !__has_feature(address_sanitizer) && !__has_feature(thread_sanitizer)

TEST("CxxAbiShim/PartialOverridePreservesPairingAcrossAllOverloads") {
    g_unaligned_allocs.store(0, loia::MemoryOrder::Relaxed);
    g_unaligned_frees.store(0, loia::MemoryOrder::Relaxed);
    g_aligned_allocs.store(0, loia::MemoryOrder::Relaxed);
    g_aligned_frees.store(0, loia::MemoryOrder::Relaxed);

    auto check_counts = [](loia::u64 ua, loia::u64 uf, loia::u64 aa, loia::u64 af) {
#if !__has_feature(address_sanitizer) && !__has_feature(thread_sanitizer)
        CHECK(g_unaligned_allocs.load(loia::MemoryOrder::Relaxed) == ua);
        CHECK(g_unaligned_frees.load(loia::MemoryOrder::Relaxed) == uf);
        CHECK(g_aligned_allocs.load(loia::MemoryOrder::Relaxed) == aa);
        CHECK(g_aligned_frees.load(loia::MemoryOrder::Relaxed) == af);
#else
        loia::ignore = ua;
        loia::ignore = uf;
        loia::ignore = aa;
        loia::ignore = af;
#endif
    };

    // 1. Unaligned scalar new / delete
    g_counting = true;
    int *p1 = prevent_elision(new int(11));
    delete p1;
    g_counting = false;
    check_counts(1, 1, 0, 0);

    // 2. Unaligned array new[] / delete[]
    g_counting = true;
    int *p2 = prevent_elision(new int[8]{});
    delete[] p2;
    g_counting = false;
    check_counts(2, 2, 0, 0);

    // 3. Unaligned nothrow scalar new / delete
    g_counting = true;
    int *p3 = prevent_elision(new (std::nothrow) int(33));
    delete p3;
    g_counting = false;
    check_counts(3, 3, 0, 0);

    // 4. Unaligned nothrow array new[] / delete[]
    g_counting = true;
    int *p4 = prevent_elision(new (std::nothrow) int[8]{});
    delete[] p4;
    g_counting = false;
    check_counts(4, 4, 0, 0);

    // 5. Aligned scalar new / delete
    g_counting = true;
    auto *a1 = prevent_elision(new OverAligned64{});
    const bool a1_aligned = (reinterpret_cast<loia::usize>(a1) % 64u) == 0u;
    delete a1;
    g_counting = false;
    CHECK(a1_aligned);
    check_counts(4, 4, 1, 1);

    // 6. Aligned array new[] / delete[]
    g_counting = true;
    auto *a2 = prevent_elision(new OverAligned64[3]{});
    const bool a2_aligned = (reinterpret_cast<loia::usize>(a2) % 64u) == 0u;
    delete[] a2;
    g_counting = false;
    CHECK(a2_aligned);
    check_counts(4, 4, 2, 2);

    // 7. Aligned nothrow scalar new / delete
    g_counting = true;
    auto *a3 = prevent_elision(new (std::nothrow) OverAligned64{});
    const bool a3_aligned = (reinterpret_cast<loia::usize>(a3) % 64u) == 0u;
    delete a3;
    g_counting = false;
    CHECK(a3_aligned);
    check_counts(4, 4, 3, 3);

    // 8. Aligned nothrow array new[] / delete[]
    g_counting = true;
    auto *a4 = prevent_elision(new (std::nothrow) OverAligned64[3]{});
    const bool a4_aligned = (reinterpret_cast<loia::usize>(a4) % 64u) == 0u;
    delete[] a4;
    g_counting = false;
    CHECK(a4_aligned);
    check_counts(4, 4, 4, 4);
}
