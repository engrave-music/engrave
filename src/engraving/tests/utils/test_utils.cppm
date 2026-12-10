// SPDX-License-Identifier: GPL-3.0-only
export module engrave.engraving.test_utils;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;

// --- src/engraving/tests/utils/scorecomp.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

export namespace mu::engraving {
struct ScoreComp {
    static loia::Vec<loia::u8> canonical_ids(loia::Span<const loia::u8> xml);
    static bool save_compare_score(Score *, const loia::String &save_name, const loia::String &compare_with_local_path);
    static bool compare_files(const loia::String &full_path1, const loia::String &full_path2);
};
} // namespace mu::engraving

// --- src/engraving/tests/utils/scorerw.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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

export namespace mu::engraving {
struct ScoreRW {
    ScoreRW() = default;

    static void set_root_path(const loia::String &path);
    static loia::String root_path();

    // The engine services the test scores are built with; the test environment
    // sets them for the lifetime of its engine context.
    static void set_services(const EngravingServices *services);
    static const EngravingServices &services();

    using ImportFunc = Err (*)(MasterScore *score, loia::StrView path);

    static MasterScore *read_score(const loia::String &path, bool is_absolute_path = false, ImportFunc import_func = nullptr);
    // Save names are file names, not paths: a relative name resolves into a private
    // scratch directory (created on first use, removed by clear_scratch()) so tests
    // never write into the working directory. An absolute name is used as given.
    static bool save_score(Score *score, const loia::String &name);
    // Explicit source-snapshot serialization: deliberately does not request geometry.
    static bool save_source_score(Score *score, const loia::String &name);

    // The path a save name resolves to; callers that read a saved file back use this.
    static loia::String scratch_path(const loia::String &name);
    // Removes the scratch directory and everything under it; the next save recreates it.
    static void clear_scratch();

private:
    static loia::String root_path_;
    static const EngravingServices *services_;
};
} // namespace mu::engraving

// --- src/engraving/tests/utils/testutils.h ---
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

export namespace mu::engraving {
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
