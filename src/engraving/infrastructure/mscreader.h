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

#include <loia/box.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engraving/engravingerrors.h"
#include "io/buffer.h"
#include "mscio.h"

namespace muse {
struct ZipReader;
} // namespace muse

namespace mu::engraving {
struct MscReader {

    struct Params {
        muse::io::IODevice *device = nullptr;
        loia::String file_path;
        loia::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
        const MscMemoryArchive *memory = nullptr;
    };

    MscReader() = default;
    MscReader(const Params &params);
    ~MscReader();

    void set_params(const Params &params);
    const Params &params() const;

    EngravingResult<void> open();
    void close();
    bool is_opened() const;
    bool is_container() const;
    bool has_error() const;

    loia::Vec<loia::u8> read_style_file() const;
    loia::Vec<loia::u8> read_score_file() const;

    loia::Vec<loia::String> excerpt_file_names() const;
    loia::Vec<loia::u8> read_excerpt_style_file(const loia::String &excerpt_file_name) const;
    loia::Vec<loia::u8> read_excerpt_file(const loia::String &excerpt_file_name) const;

    loia::Vec<loia::u8> read_chord_list_file() const;

    loia::Vec<loia::String> image_file_names() const;
    loia::Vec<loia::u8> read_image_file(const loia::String &file_name) const;

    loia::Vec<loia::u8> read_automation_json_file() const;

private:

    struct ZipFileReader {
        ~ZipFileReader();
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        bool has_error() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        muse::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<muse::io::Buffer>> owned_device_;
        muse::ZipReader *zip_ = nullptr;
    };

    struct DirReader {
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        loia::String root_path_;
    };

    struct XmlFileReader {
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        muse::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<muse::io::Buffer>> owned_device_;
    };

    struct MemoryReader {
        explicit MemoryReader(const MscMemoryArchive *archive) : archive_(archive) {}

        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        const MscMemoryArchive *archive_ = nullptr;
        bool opened_ = false;
    };

    struct Reader {
        template <typename T, typename... Args>
        explicit Reader(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, loia::forward<Args>(args)...) {}

        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path) {
            return loia::visit([&](auto &backend) -> EngravingResult<void> { return backend.open(device, file_path); }, implementation);
        }

        void close() {
            return loia::visit([&](auto &backend) -> void { return backend.close(); }, implementation);
        }

        bool is_opened() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_opened(); }, implementation);
        }

        bool is_container() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_container(); }, implementation);
        }

        loia::Vec<loia::String> file_list() const {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::String> { return backend.file_list(); }, implementation);
        }

        bool file_exists(const loia::String &file_name) const {
            return loia::visit([&](auto &backend) -> bool { return backend.file_exists(file_name); }, implementation);
        }

        loia::Vec<loia::u8> file_data(const loia::String &file_name) const {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::u8> { return backend.file_data(file_name); }, implementation);
        }

        loia::Variant<ZipFileReader, DirReader, XmlFileReader, MemoryReader> implementation;
    };

    Reader *reader() const;
    bool file_exists(const loia::String &file_name) const;
    loia::Vec<loia::u8> file_data(const loia::String &file_name) const;

    loia::String main_file_name() const;

    Params params_;
    mutable Reader *reader_ = nullptr;
};
} // namespace mu::engraving
