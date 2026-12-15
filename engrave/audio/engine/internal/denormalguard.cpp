// SPDX-License-Identifier: GPL-3.0-only
module;

#include <fenv.h>
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#include <xmmintrin.h>
#endif

module engrave.audio;

import loia;

namespace engrave::base::audio {

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
ScopedDenormalGuard::Register ScopedDenormalGuard::read() noexcept { return _mm_getcsr(); }

void ScopedDenormalGuard::write(Register state) noexcept { _mm_setcsr(state); }
#elif defined(__aarch64__)
ScopedDenormalGuard::Register ScopedDenormalGuard::read() noexcept {
    Register fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    return fpcr;
}

void ScopedDenormalGuard::write(Register fpcr) noexcept { asm volatile("msr fpcr, %0" : : "r"(fpcr)); }
#endif

ScopedDenormalGuard::Mode ScopedDenormalGuard::capture_mode() noexcept {
    Mode mode;
    mode.rounding = fegetround();
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
    mode.hw_mode = read() & k_mode_mask;
#endif
    return mode;
}

void ScopedDenormalGuard::apply_mode(const Mode &target, bool force_denormals) noexcept {
    if (target.rounding >= 0 && fegetround() != target.rounding) fesetround(target.rounding);
#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
    const Register desired = force_denormals ? (target.hw_mode | k_denormal_mask) : target.hw_mode;
    const Register current = read();
    if ((current & k_mode_mask) != desired) write((current & ~k_mode_mask) | desired);
#else
    loia::ignore = force_denormals;
#endif
}

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || defined(__aarch64__)
void ScopedDenormalGuard::enable() noexcept {
    const auto current = read();
    if ((current & k_denormal_mask) != k_denormal_mask) write(current | k_denormal_mask);
}

void ScopedDenormalGuard::restore() const noexcept {
    const auto current = read();
    if ((current & k_denormal_mask) != entry_denormal_mode) write((current & ~k_denormal_mask) | entry_denormal_mode);
}

ScopedDenormalGuard::ScopedDenormalGuard() noexcept : entry_denormal_mode(read() & k_denormal_mask) { enable(); }

ScopedDenormalGuard::~ScopedDenormalGuard() { restore(); }
#endif

} // namespace engrave::base::audio
