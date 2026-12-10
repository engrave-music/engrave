/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace muse::io {
struct IODevice {

    enum OpenMode { UNKNOWN, READ_ONLY, WRITE_ONLY, READ_WRITE, APPEND };

    IODevice() = default;
    virtual ~IODevice() = default;

    bool open(OpenMode m = READ_ONLY);
    void close();

    bool is_open() const;
    OpenMode open_mode() const;
    bool is_readable() const;
    bool is_writeable() const;

    loia::usize size() const;
    loia::usize pos() const;

    bool seek(loia::usize pos);

    loia::usize read(loia::u8 *data, loia::usize len);
    loia::Vec<loia::u8> read(loia::usize count);
    loia::Vec<loia::u8> read_all();

    const loia::u8 *read_data();

    loia::usize write(const loia::u8 *data, loia::usize len);
    loia::usize write(loia::Span<const loia::u8> ba);

    bool has_error() const;
    int error() const;
    const loia::String &error_string() const;

protected:

    virtual bool do_open(OpenMode m) = 0;

    virtual inline void do_close() {}

    virtual loia::Vec<loia::u8> do_read_all();
    virtual loia::usize data_size() const = 0;
    virtual const loia::u8 *raw_data() const = 0;
    virtual bool resize_data(loia::usize size) = 0;
    virtual loia::usize write_data(const loia::u8 *data, loia::usize len) = 0;

    bool is_open_mode_readable() const;
    bool is_open_mode_writeable() const;

    void set_error(int error, loia::StrView error_string);

private:

    const loia::u8 *cdata_offsetted() const;

    OpenMode mode_ = OpenMode::UNKNOWN;
    loia::usize pos_ = 0;

    int error_ = 0;
    loia::String error_string_;
};
} // namespace muse::io
