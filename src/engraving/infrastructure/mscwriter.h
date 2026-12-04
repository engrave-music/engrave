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
#pragma once
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engraving/engravingerrors.h"
#include "io/iodevice.h"
#include "mscio.h"

namespace muse {
struct ZipWriter;
struct TextStream;
} // namespace muse

namespace mu::engraving {
struct MscWriter {

    struct Params {
        muse::io::IODevice *device = nullptr;
        loia::String file_path;
        loia::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
        bool compress = true;
        MscMemoryArchive *memory = nullptr;
    };

    MscWriter() = default;
    MscWriter(const Params &params);
    ~MscWriter();

    void set_params(const Params &params);
    const Params &params() const;

    EngravingResult<void> open();
    void close();
    bool is_opened() const;
    bool has_error() const;

    void write_style_file(loia::Span<const loia::u8> data);
    void write_score_file(loia::Span<const loia::u8> data);
    void add_excerpt_style_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data);
    void add_excerpt_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data);
    void write_chord_list_file(loia::Span<const loia::u8> data);
    void add_image_file(const loia::String &file_name, loia::Span<const loia::u8> data);
    void write_automation_json_file(loia::Span<const loia::u8> data);

private:

    struct ZipFileWriter {
        explicit ZipFileWriter(bool compress) : compress_(compress) {}

        ~ZipFileWriter();
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    private:
        muse::io::IODevice *device_ = nullptr;
        muse::ZipWriter *zip_ = nullptr;
        bool compress_;
    };

    struct DirWriter {
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        loia::String root_path_;
        bool has_error_ = false;
    };

    struct XmlFileWriter {
        ~XmlFileWriter();
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        muse::io::IODevice *device_ = nullptr;
        muse::TextStream *stream_ = nullptr;
    };

    struct MemoryWriter {
        explicit MemoryWriter(MscMemoryArchive *archive) : archive_(archive) {}

        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        MscMemoryArchive *archive_ = nullptr;
        bool opened_ = false;
    };

    struct Meta {
        loia::Vec<loia::String> files;
        bool is_written = false;

        bool contains(const loia::String &file) const;
        void add_file(const loia::String &file);
    };

    struct Writer {
        template <typename T, typename... Args>
        explicit Writer(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, loia::forward<Args>(args)...) {}

        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path) {
            return loia::visit([&](auto &backend) -> EngravingResult<void> { return backend.open(device, file_path); }, implementation);
        }

        void close() {
            return loia::visit([&](auto &backend) -> void { return backend.close(); }, implementation);
        }

        bool is_opened() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_opened(); }, implementation);
        }

        bool has_error() const {
            return loia::visit([&](auto &backend) -> bool { return backend.has_error(); }, implementation);
        }

        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
            return loia::visit([&](auto &backend) -> bool { return backend.add_file_data(file_name, data); }, implementation);
        }

        loia::Variant<ZipFileWriter, DirWriter, XmlFileWriter, MemoryWriter> implementation;
    };

    Writer *writer() const;

    bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    void write_meta();
    void write_container(const loia::Vec<loia::String> &paths);

    loia::String main_file_name() const;

    Params params_;
    mutable Writer *writer_ = nullptr;
    Meta meta_;
    bool had_error_ = false;
};
} // namespace mu::engraving
