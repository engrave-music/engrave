/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/traits.h>
#include <loia/types.h>

namespace mu::engraving {
struct EngravingObject;

// Move-only pointer owning an object allocated with `new` (e.g. Factory / clone).
// Uses `delete` rather than `loia::free_bytes` so allocator pairing stays exact,
// and automatically routes through EngravingObject's destroying delete.
template <typename T>
struct OwnedPtr {
    using trivially_relocatable_self = OwnedPtr;

    constexpr OwnedPtr() noexcept = default;

    constexpr OwnedPtr(loia::nullptr_t) noexcept {}

    explicit constexpr OwnedPtr(T *ptr) noexcept : ptr_(ptr) {}

    OwnedPtr(const OwnedPtr &) = delete;
    OwnedPtr &operator=(const OwnedPtr &) = delete;

    constexpr OwnedPtr(OwnedPtr &&other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

    template <typename U>
        requires(loia::is_convertible_v<U *, T *> && (loia::is_same_v<loia::remove_cv_t<U>, loia::remove_cv_t<T>> ||
                                                      loia::is_base_of_v<EngravingObject, T> || __is_polymorphic(T)))
    constexpr OwnedPtr(OwnedPtr<U> &&other) noexcept : ptr_(other.release()) {}

    OwnedPtr &operator=(OwnedPtr &&other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    template <typename U>
        requires(loia::is_convertible_v<U *, T *> && (loia::is_same_v<loia::remove_cv_t<U>, loia::remove_cv_t<T>> ||
                                                      loia::is_base_of_v<EngravingObject, T> || __is_polymorphic(T)))
    OwnedPtr &operator=(OwnedPtr<U> &&other) noexcept {
        reset(other.release());
        return *this;
    }

    OwnedPtr &operator=(loia::nullptr_t) noexcept {
        reset();
        return *this;
    }

    ~OwnedPtr() noexcept { delete ptr_; }

    void reset(T *ptr = nullptr) noexcept {
        T *old = ptr_;
        ptr_ = ptr;
        delete old;
    }

    [[nodiscard]] T *release() noexcept {
        T *old = ptr_;
        ptr_ = nullptr;
        return old;
    }

    constexpr T *get() const noexcept { return ptr_; }

    constexpr T &operator*() const noexcept { return *ptr_; }

    constexpr T *operator->() const noexcept { return ptr_; }

    explicit constexpr operator bool() const noexcept { return ptr_ != nullptr; }

    friend constexpr bool operator==(const OwnedPtr &a, const OwnedPtr &b) noexcept { return a.ptr_ == b.ptr_; }

    friend constexpr bool operator==(const OwnedPtr &a, loia::nullptr_t) noexcept { return a.ptr_ == nullptr; }

private:
    T *ptr_ = nullptr;
};

template <typename T, typename... Args>
[[nodiscard]] OwnedPtr<T> make_owned(Args &&...args) {
    return OwnedPtr<T>(new T(static_cast<Args &&>(args)...));
}
} // namespace mu::engraving
