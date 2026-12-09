/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <loia/types.h>

#include "engraving/dom/score.h"

namespace mu::engraving {
template <typename T>
class DeletePtr {
public:
    constexpr DeletePtr() noexcept = default;

    constexpr DeletePtr(decltype(nullptr)) noexcept {}

    explicit DeletePtr(T *ptr) noexcept : ptr_(ptr) {}

    ~DeletePtr() { delete ptr_; }

    DeletePtr(const DeletePtr &) = delete;
    DeletePtr &operator=(const DeletePtr &) = delete;

    DeletePtr(DeletePtr &&other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

    DeletePtr &operator=(DeletePtr &&other) noexcept {
        if (this != &other) {
            delete ptr_;
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }

    DeletePtr &operator=(decltype(nullptr)) noexcept {
        reset();
        return *this;
    }

    T *get() const noexcept { return ptr_; }

    T *operator->() const noexcept { return ptr_; }

    T &operator*() const noexcept { return *ptr_; }

    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    void reset(T *ptr = nullptr) noexcept {
        if (ptr_ != ptr) {
            delete ptr_;
            ptr_ = ptr;
        }
    }

    T *release() noexcept {
        T *p = ptr_;
        ptr_ = nullptr;
        return p;
    }

    friend bool operator==(const DeletePtr &a, decltype(nullptr)) noexcept { return a.ptr_ == nullptr; }

private:
    T *ptr_ = nullptr;
};

struct TestUtils {
    static Score *create_part(MasterScore *master_score, loia::usize part_number = 0);
    static Score *create_empty_part(MasterScore *master_score);
    static void create_parts(MasterScore *master_score, loia::usize number_of_parts);
};
} // namespace mu::engraving
