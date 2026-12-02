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
#include <utility>

#include <loia/variant.h>

#include "io/iodevice.h"
#include "io/path.h"
#include "mscio.h"
#include "types/ret.h"
#include "types/string.h"

namespace muse {
struct ZipReader;
} // namespace muse

namespace mu::engraving {
struct MscReader {

    struct Params {
        muse::io::IODevice *device = nullptr;
        muse::io::PathT file_path;
        muse::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
        const MscMemoryArchive *memory = nullptr;
    };

    MscReader() = default;
    MscReader(const Params &params);
    ~MscReader();

    void set_params(const Params &params);
    const Params &params() const;

    muse::Ret open();
    void close();
    bool is_opened() const;
    bool is_container() const;
    bool has_error() const;

    muse::ByteArray read_style_file() const;
    muse::ByteArray read_score_file() const;

    std::vector<muse::String> excerpt_file_names() const;
    muse::ByteArray read_excerpt_style_file(const muse::String &excerpt_file_name) const;
    muse::ByteArray read_excerpt_file(const muse::String &excerpt_file_name) const;

    muse::ByteArray read_chord_list_file() const;
    muse::ByteArray read_thumbnail_file() const;

    std::vector<muse::String> image_file_names() const;
    muse::ByteArray read_image_file(const muse::String &file_name) const;

    muse::ByteArray read_audio_settings_json_file(const muse::io::PathT &path_prefix = "") const;
    muse::ByteArray read_view_settings_json_file(const muse::io::PathT &path_prefix = "") const;
    muse::ByteArray read_automation_json_file() const;

private:

    struct ZipFileReader {
        ~ZipFileReader();
        muse::Ret open(muse::io::IODevice *device, const muse::io::PathT &file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        bool has_error() const;
        muse::StringList file_list() const;
        bool file_exists(const muse::String &file_name) const;
        muse::ByteArray file_data(const muse::String &file_name) const;
    private:
        muse::io::IODevice *device_ = nullptr;
        bool self_device_owner_ = false;
        muse::ZipReader *zip_ = nullptr;
    };

    struct DirReader {
        muse::Ret open(muse::io::IODevice *device, const muse::io::PathT &file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        muse::StringList file_list() const;
        bool file_exists(const muse::String &file_name) const;
        muse::ByteArray file_data(const muse::String &file_name) const;
    private:
        muse::io::PathT root_path_;
    };

    struct XmlFileReader {
        muse::Ret open(muse::io::IODevice *device, const muse::io::PathT &file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        muse::StringList file_list() const;
        bool file_exists(const muse::String &file_name) const;
        muse::ByteArray file_data(const muse::String &file_name) const;
    private:
        muse::io::IODevice *device_ = nullptr;
        bool self_device_owner_ = false;
    };

    struct MemoryReader {
        explicit MemoryReader(const MscMemoryArchive *archive) : archive_(archive) {}

        muse::Ret open(muse::io::IODevice *device, const muse::io::PathT &file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        muse::StringList file_list() const;
        bool file_exists(const muse::String &file_name) const;
        muse::ByteArray file_data(const muse::String &file_name) const;
    private:
        const MscMemoryArchive *archive_ = nullptr;
        bool opened_ = false;
    };

    struct Reader {
        template <typename T, typename... Args>
        explicit Reader(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, std::forward<Args>(args)...) {}

        muse::Ret open(muse::io::IODevice *device, const muse::io::PathT &file_path) {
            return loia::visit([&](auto &backend) -> muse::Ret { return backend.open(device, file_path); }, implementation);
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

        muse::StringList file_list() const {
            return loia::visit([&](auto &backend) -> muse::StringList { return backend.file_list(); }, implementation);
        }

        bool file_exists(const muse::String &file_name) const {
            return loia::visit([&](auto &backend) -> bool { return backend.file_exists(file_name); }, implementation);
        }

        muse::ByteArray file_data(const muse::String &file_name) const {
            return loia::visit([&](auto &backend) -> muse::ByteArray { return backend.file_data(file_name); }, implementation);
        }

        loia::Variant<ZipFileReader, DirReader, XmlFileReader, MemoryReader> implementation;
    };

    Reader *reader() const;
    bool file_exists(const muse::String &file_name) const;
    muse::ByteArray file_data(const muse::String &file_name) const;

    muse::String main_file_name() const;

    Params params_;
    mutable Reader *reader_ = nullptr;
};
} // namespace mu::engraving
