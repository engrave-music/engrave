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

#include <loia/box.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/types.h>

namespace muse {
namespace io {
struct IODevice;
} // namespace io

struct ZipWriter {
    enum class Compression { DEFLATE, STORE };

    explicit ZipWriter(io::IODevice *device, Compression compression = Compression::DEFLATE);
    ~ZipWriter();

    ZipWriter(const ZipWriter &) = delete;
    ZipWriter &operator=(const ZipWriter &) = delete;

    void close();
    bool has_error() const;

    void add_file(loia::StrView file_name, loia::Span<const loia::u8> data);

private:

    void flush();

    struct Impl;
    loia::Box<Impl> impl_;
    io::IODevice *device_ = nullptr;
};
} // namespace muse
