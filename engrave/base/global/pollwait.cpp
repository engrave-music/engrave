// SPDX-License-Identifier: GPL-3.0-only

module engrave.base;

import loia;

#ifdef _WIN32
namespace {
using BOOL = int;
using DWORD = unsigned long;
using HANDLE = void *;
using PTIMERAPCROUTINE = void(__stdcall *)(void *, DWORD, DWORD);
struct SECURITY_ATTRIBUTES;

union LARGE_INTEGER {
    long long QuadPart;
};

static_assert(sizeof(BOOL) == 4 && sizeof(DWORD) == 4 && sizeof(HANDLE) == 8 && sizeof(wchar_t) == 2);
static_assert(sizeof(LARGE_INTEGER) == 8 && alignof(LARGE_INTEGER) == 8 && __builtin_offsetof(LARGE_INTEGER, QuadPart) == 0);

constexpr DWORD CREATE_WAITABLE_TIMER_HIGH_RESOLUTION = 0x00000002;
constexpr DWORD TIMER_ALL_ACCESS = 0x001f0003;
constexpr DWORD INFINITE = 0xffffffff;

extern "C" {
__declspec(dllimport) HANDLE __stdcall CreateEventW(SECURITY_ATTRIBUTES *, BOOL, BOOL, const wchar_t *);
__declspec(dllimport) HANDLE __stdcall CreateWaitableTimerExW(SECURITY_ATTRIBUTES *, const wchar_t *, DWORD, DWORD);
__declspec(dllimport) BOOL __stdcall SetWaitableTimer(HANDLE, const LARGE_INTEGER *, long, PTIMERAPCROUTINE, void *, BOOL);
__declspec(dllimport) BOOL __stdcall SetEvent(HANDLE);
__declspec(dllimport) DWORD __stdcall WaitForSingleObject(HANDLE, DWORD);
__declspec(dllimport) DWORD __stdcall WaitForMultipleObjects(DWORD, const HANDLE *, BOOL, DWORD);
__declspec(dllimport) BOOL __stdcall CloseHandle(HANDLE);
}
} // namespace
#endif

using namespace engrave::base;

PollWait::PollWait() {
#ifdef _WIN32
    event_ = CreateEventW(nullptr, false, false, nullptr);
    timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!event_ || !timer_) {
        if (event_) CloseHandle(event_);
        if (timer_) CloseHandle(timer_);
        event_ = timer_ = nullptr;
    }
#endif
}

PollWait::~PollWait() {
#ifdef _WIN32
    if (event_) CloseHandle(event_);
    if (timer_) CloseHandle(timer_);
#endif
}

void PollWait::signal() {
#ifdef _WIN32
    if (event_) {
        SetEvent(event_);
        return;
    }
#endif
    cv_.notify_all();
}

#ifdef _WIN32
void PollWait::wait_win32_unlocked() {
    // Relative, in 100 ns units. The timer fires up to ~0.5 ms late, so ask for half the interval.
    const LARGE_INTEGER due{.QuadPart = -5'000};
    if (SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, false)) {
        const HANDLE handles[] = {event_, timer_};
        WaitForMultipleObjects(2, handles, false, INFINITE);
    } else {
        WaitForSingleObject(event_, 1);
    }
}
#endif
