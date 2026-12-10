/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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
#pragma once

#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace muse {
namespace io {
struct IODevice;
struct WriteBudget;
} // namespace io

struct TextStream {
    TextStream();
    explicit TextStream(io::IODevice *device);
    ~TextStream();

    void set_device(io::IODevice *device);

    inline void set_round_trip_doubles(bool value) { round_trip_doubles_ = value; }

    inline bool round_trip_doubles() const { return round_trip_doubles_; }

    void flush();
    bool require_entry_space(loia::usize bytes);

    bool has_error() const noexcept;

    inline void set_error() noexcept { failed_ = true; }

    TextStream &operator<<(char ch);
    TextStream &operator<<(loia::i32);
    TextStream &operator<<(loia::u32);
    TextStream &operator<<(double);
    TextStream &operator<<(loia::i64);
    TextStream &operator<<(loia::u64);
    TextStream &operator<<(const char *s);
    TextStream &operator<<(loia::StrView);
    TextStream &operator<<(loia::Span<const loia::u8> b);

private:
    void write(const char *ch, loia::usize len);
    io::IODevice *device_ = nullptr;
    io::WriteBudget *budget_ = nullptr;
    loia::Vec<loia::u8> buf_;
    bool round_trip_doubles_ = false;
    bool failed_ = false;
};
} // namespace muse
