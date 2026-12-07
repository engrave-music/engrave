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

#include <ctime>

#include <loia/box.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "io/iodevice.h"

namespace muse {
struct ZipContainer {
    static bool starts_with_entry(const loia::u8 *data, loia::usize size, loia::Span<const loia::u8> name);

    explicit ZipContainer(io::IODevice *device);
    ~ZipContainer();

    ZipContainer(const ZipContainer &) = delete;
    ZipContainer &operator=(const ZipContainer &) = delete;

    enum Status { NO_ERROR, FILE_OPEN_ERROR, FILE_READ_ERROR, FILE_WRITE_ERROR, FILE_ERROR };

    struct FileInfo {
        loia::String file_path;
        bool is_dir = false;
        bool is_file = false;
        bool is_sym_link = false;
        unsigned int crc = 0;
        loia::i64 size = 0;
        std::tm last_modified;

        bool is_valid() const { return is_dir || is_file || is_sym_link; }
    };

    Status status() const;

    void close();

    // Read
    loia::Vec<FileInfo> file_info_list() const;
    int count() const;

    bool file_exists(loia::StrView file_name) const;
    loia::Vec<loia::u8> file_data(loia::StrView file_name) const;

    // Write
    enum CompressionPolicy { ALWAYS_COMPRESS, NEVER_COMPRESS, AUTO_COMPRESS };

    void set_compression_policy(CompressionPolicy policy);
    CompressionPolicy compression_policy() const;

    void add_file(loia::StrView file_name, loia::Span<const loia::u8> data);
    void add_directory(loia::StrView dir_name);

private:

    struct Impl;
    loia::Box<Impl> p;
};
} // namespace muse
