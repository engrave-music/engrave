// SPDX-License-Identifier: GPL-3.0-only
// Minimal C++ ABI runtime shim allowing -nostdlib++ --unwindlib=none builds
// (zero STL headers, zero exceptions, zero RTTI, zero libunwind).

#ifndef __has_feature
#define __has_feature(x) 0
#endif

// Under ASan, xclang automatically links prebuilt asan/libc++.a + libclang_rt.asan*.
#if !__has_feature(address_sanitizer)

#include <stdlib.h>

#if defined(_WIN32)
#include <malloc.h>
#else
#include <pthread.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif
#endif

namespace std {
enum struct align_val_t : __SIZE_TYPE__ {};

struct nothrow_t {
    explicit nothrow_t() = default;
};

__attribute__((weak)) extern const nothrow_t nothrow{};
} // namespace std

namespace {

using usize = __SIZE_TYPE__;
using u8 = __UINT8_TYPE__;
using u32 = __UINT32_TYPE__;
using u64 = __UINT64_TYPE__;

static_assert(sizeof(void *) == 8, "cxxabi_shim assumes 64-bit Itanium ABI");
static_assert(sizeof(u64) == 8);
static_assert(sizeof(u32) == 4);
static_assert(sizeof(u8) == 1);

#if defined(_WIN32)
using BOOL = int;
using DWORD = unsigned long;
using HANDLE = void *;
struct OVERLAPPED;

struct SRWLOCK {
    void *Ptr;
};

struct CONDITION_VARIABLE {
    void *Ptr;
};

static_assert(sizeof(BOOL) == 4 && sizeof(DWORD) == 4);
static_assert(sizeof(SRWLOCK) == 8 && alignof(SRWLOCK) == 8 && __builtin_offsetof(SRWLOCK, Ptr) == 0);
static_assert(sizeof(CONDITION_VARIABLE) == 8 && alignof(CONDITION_VARIABLE) == 8 && __builtin_offsetof(CONDITION_VARIABLE, Ptr) == 0);

constexpr DWORD STD_ERROR_HANDLE = static_cast<DWORD>(-12);
constexpr DWORD INFINITE = 0xffffffff;

extern "C" {
__declspec(dllimport) HANDLE __stdcall GetStdHandle(DWORD);
__declspec(dllimport) BOOL __stdcall WriteFile(HANDLE, const void *, DWORD, DWORD *, OVERLAPPED *);
__declspec(dllimport) DWORD __stdcall GetCurrentThreadId();
__declspec(dllimport) void __stdcall AcquireSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) void __stdcall ReleaseSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) BOOL __stdcall SleepConditionVariableSRW(CONDITION_VARIABLE *, SRWLOCK *, DWORD, unsigned long);
__declspec(dllimport) void __stdcall WakeAllConditionVariable(CONDITION_VARIABLE *);
}
#endif

void write_stderr(const char *msg, usize len) noexcept {
#if defined(_WIN32)
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h && h != reinterpret_cast<HANDLE>(-1)) {
        DWORD written = 0;
        WriteFile(h, msg, static_cast<DWORD>(len), &written, nullptr);
    }
#else
    while (len > 0) {
        const auto n = ::write(2, msg, len);
        if (n <= 0) break;
        msg += static_cast<usize>(n);
        len -= static_cast<usize>(n);
    }
#endif
}

template <usize N>
void write_stderr_lit(const char (&lit)[N]) noexcept {
    write_stderr(lit, N - 1);
}

#if defined(__linux__)
extern "C" int __cxa_atexit(void (*func)(void *), void *arg, void *dso_handle);
extern "C" __attribute__((weak)) int __cxa_thread_atexit_impl(void (*dtor)(void *), void *obj, void *dso_symbol);

struct TlsDtorNode {
    void (*dtor)(void *);
    void *obj;
    TlsDtorNode *next;
};

pthread_once_t g_tls_key_once = PTHREAD_ONCE_INIT;
pthread_key_t g_tls_key;
int g_tls_key_rc = -1;
__thread TlsDtorNode *g_tls_dtor_head = nullptr;

void run_tls_dtors(void *) {
    while (TlsDtorNode *node = g_tls_dtor_head) {
        g_tls_dtor_head = node->next;
        void (*const dtor)(void *) = node->dtor;
        void *const obj = node->obj;
        ::free(node);
        dtor(obj);
    }
    if (g_tls_key_rc == 0) {
        pthread_setspecific(g_tls_key, nullptr);
    }
}

void init_tls_key() {
    g_tls_key_rc = pthread_key_create(&g_tls_key, run_tls_dtors);
    if (g_tls_key_rc == 0) {
        __cxa_atexit(run_tls_dtors, nullptr, nullptr);
    }
}
#endif

#if !__has_feature(thread_sanitizer)

#if defined(_WIN32)
SRWLOCK g_guard_lock{};
CONDITION_VARIABLE g_guard_cv{};

void guard_lock() noexcept { AcquireSRWLockExclusive(&g_guard_lock); }

void guard_unlock() noexcept { ReleaseSRWLockExclusive(&g_guard_lock); }

void guard_wait() noexcept { SleepConditionVariableSRW(&g_guard_cv, &g_guard_lock, INFINITE, 0); }

void guard_broadcast() noexcept { WakeAllConditionVariable(&g_guard_cv); }

u32 current_thread_id() noexcept { return static_cast<u32>(GetCurrentThreadId()); }
#elif defined(__linux__)
pthread_mutex_t g_guard_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_guard_cv = PTHREAD_COND_INITIALIZER;

void guard_lock() noexcept { pthread_mutex_lock(&g_guard_lock); }

void guard_unlock() noexcept { pthread_mutex_unlock(&g_guard_lock); }

void guard_unlock_cleanup(void *) { pthread_mutex_unlock(&g_guard_lock); }

void guard_wait() noexcept {
    pthread_cleanup_push(&guard_unlock_cleanup, nullptr);
    pthread_cond_wait(&g_guard_cv, &g_guard_lock);
    pthread_cleanup_pop(0);
}

void guard_broadcast() noexcept { pthread_cond_broadcast(&g_guard_cv); }

u32 current_thread_id() noexcept { return static_cast<u32>(::syscall(SYS_gettid)); }
#else
#error "cxxabi_shim supports Windows and Linux only"
#endif

// Guard word byte layout (64-bit Itanium ABI):
//   byte 0:    0 = uninitialized, 1 = initialized (lock-free atomic acquire/release)
//   byte 1:    0 = idle, 1 = initialization in progress (guarded by g_guard_lock)
//   bytes 4-7: 32-bit owner thread ID while byte 1 == 1 (guarded by g_guard_lock)
u32 guard_read_tid(const u8 *guard_bytes) noexcept {
    u32 tid = 0;
    __builtin_memcpy(&tid, guard_bytes + 4, sizeof(tid));
    return tid;
}

void guard_write_tid(u8 *guard_bytes, u32 tid) noexcept { __builtin_memcpy(guard_bytes + 4, &tid, sizeof(tid)); }

void *alloc_aligned(usize size, usize align) noexcept {
    if (align == 0 || (align & (align - 1)) != 0) return nullptr;
    const usize n = size ? size : 1;
#if defined(_WIN32)
    return _aligned_malloc(n, align);
#else
    const usize eff_align = align < sizeof(void *) ? sizeof(void *) : align;
    void *ptr = nullptr;
    return ::posix_memalign(&ptr, eff_align, n) == 0 ? ptr : nullptr;
#endif
}

void free_aligned(void *ptr) noexcept {
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    ::free(ptr);
#endif
}

#endif // !__has_feature(thread_sanitizer)

} // namespace

extern "C" [[noreturn]] void __cxa_pure_virtual() {
    write_stderr_lit("engrave: pure virtual function called\n");
    __builtin_trap();
}

extern "C" [[noreturn]] void __cxa_deleted_virtual() {
    write_stderr_lit("engrave: deleted virtual function called\n");
    __builtin_trap();
}

// On Windows MinGW, libmingw32.a(tls_atexit.o) already defines __cxa_thread_atexit.
// On Linux, PIE builds resolve glibc 2.18+ __cxa_thread_atexit_impl at load time, preserving
// TLS-before-static exit order. The pthread_key_create + __cxa_atexit fallback exists only for
// glibc 2.17 / non-PIE static-executable builds (matching libc++abi's documented fallback limits:
// main-thread TLS destructors interleave with __cxa_atexit statics, and dso_symbol / DSO unload
// is not supported).
#if defined(__linux__)
extern "C" int __cxa_thread_atexit(void (*dtor)(void *), void *obj, void *dso_symbol) {
    if (&__cxa_thread_atexit_impl != nullptr) {
        return __cxa_thread_atexit_impl(dtor, obj, dso_symbol);
    }
    pthread_once(&g_tls_key_once, init_tls_key);
    if (g_tls_key_rc != 0) return -1;
    auto *node = static_cast<TlsDtorNode *>(::malloc(sizeof(TlsDtorNode)));
    if (!node) return -1;
    node->dtor = dtor;
    node->obj = obj;
    node->next = g_tls_dtor_head;
    g_tls_dtor_head = node;
    if (pthread_setspecific(g_tls_key, node) != 0) {
        g_tls_dtor_head = node->next;
        ::free(node);
        return -1;
    }
    return 0;
}
#endif

// Under TSan, libclang_rt.tsan*.a provides TSan-instrumented __cxa_guard_* and operator new/delete.
#if !__has_feature(thread_sanitizer)

extern "C" int __cxa_guard_acquire(u64 *guard) {
    auto *bytes = reinterpret_cast<u8 *>(guard);
    if (__atomic_load_n(bytes, __ATOMIC_ACQUIRE) != 0) return 0;

    const u32 self = current_thread_id();
    guard_lock();
    for (;;) {
        if (__atomic_load_n(bytes, __ATOMIC_ACQUIRE) != 0) {
            guard_unlock();
            return 0;
        }
        if (bytes[1] == 0) {
            bytes[1] = 1;
            guard_write_tid(bytes, self);
            guard_unlock();
            return 1;
        }
        if (guard_read_tid(bytes) == self) {
            guard_unlock();
            write_stderr_lit("engrave: recursive static local initialization detected\n");
            __builtin_trap();
        }
        guard_wait();
    }
}

extern "C" void __cxa_guard_release(u64 *guard) {
    auto *bytes = reinterpret_cast<u8 *>(guard);
    guard_lock();
    bytes[1] = 0;
    guard_write_tid(bytes, 0);
    __atomic_store_n(bytes, static_cast<u8>(1), __ATOMIC_RELEASE);
    guard_broadcast();
    guard_unlock();
}

extern "C" void __cxa_guard_abort(u64 *guard) {
    auto *bytes = reinterpret_cast<u8 *>(guard);
    guard_lock();
    bytes[1] = 0;
    guard_write_tid(bytes, 0);
    guard_broadcast();
    guard_unlock();
}

// Under -fno-exceptions, nothrow operator new overloads delegate to the primary operator new
// overloads per [new.delete.single]/[new.delete.array] to preserve 1:1 allocator pairing when a
// binary overrides only the base unaligned/aligned operator new & delete. The default operator new
// traps on OOM; embedders needing custom nothrow OOM recovery replace the nothrow overloads too.
__attribute__((weak)) void *operator new(usize size) {
    if (void *p = ::malloc(size ? size : 1)) return p;
    write_stderr_lit("engrave: out of memory in operator new\n");
    __builtin_trap();
}

__attribute__((weak)) void *operator new[](usize size) { return ::operator new(size); }

__attribute__((weak)) void *operator new(usize size, const std::nothrow_t &) noexcept { return ::operator new(size); }

__attribute__((weak)) void *operator new[](usize size, const std::nothrow_t &) noexcept { return ::operator new[](size); }

__attribute__((weak)) void operator delete(void *ptr) noexcept { ::free(ptr); }

__attribute__((weak)) void operator delete[](void *ptr) noexcept { ::operator delete(ptr); }

__attribute__((weak)) void operator delete(void *ptr, usize) noexcept { ::operator delete(ptr); }

__attribute__((weak)) void operator delete[](void *ptr, usize) noexcept { ::operator delete[](ptr); }

__attribute__((weak)) void operator delete(void *ptr, const std::nothrow_t &) noexcept { ::operator delete(ptr); }

__attribute__((weak)) void operator delete[](void *ptr, const std::nothrow_t &) noexcept { ::operator delete[](ptr); }

__attribute__((weak)) void *operator new(usize size, std::align_val_t align) {
    if (void *p = alloc_aligned(size, static_cast<usize>(align))) return p;
    write_stderr_lit("engrave: out of memory in aligned operator new\n");
    __builtin_trap();
}

__attribute__((weak)) void *operator new[](usize size, std::align_val_t align) { return ::operator new(size, align); }

__attribute__((weak)) void *operator new(usize size, std::align_val_t align, const std::nothrow_t &) noexcept {
    return ::operator new(size, align);
}

__attribute__((weak)) void *operator new[](usize size, std::align_val_t align, const std::nothrow_t &) noexcept {
    return ::operator new[](size, align);
}

__attribute__((weak)) void operator delete(void *ptr, std::align_val_t) noexcept { free_aligned(ptr); }

__attribute__((weak)) void operator delete[](void *ptr, std::align_val_t align) noexcept { ::operator delete(ptr, align); }

__attribute__((weak)) void operator delete(void *ptr, usize, std::align_val_t align) noexcept { ::operator delete(ptr, align); }

__attribute__((weak)) void operator delete[](void *ptr, usize, std::align_val_t align) noexcept { ::operator delete[](ptr, align); }

__attribute__((weak)) void operator delete(void *ptr, std::align_val_t align, const std::nothrow_t &) noexcept {
    ::operator delete(ptr, align);
}

__attribute__((weak)) void operator delete[](void *ptr, std::align_val_t align, const std::nothrow_t &) noexcept {
    ::operator delete[](ptr, align);
}

#endif // !__has_feature(thread_sanitizer)

#endif // !__has_feature(address_sanitizer)
