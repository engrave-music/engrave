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
#include "zipreader.h"

#include <loia/optional.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "global/io/buffer.h"
#include "internal/zipcontainer.h"

using namespace muse;
using namespace muse::io;

struct ZipReader::Impl {
    // owned_device precedes zip so zip tears down before an owned Buffer closes.
    loia::Optional<loia::Box<Buffer>> owned_device;
    IODevice *device = nullptr;
    loia::Box<ZipContainer> zip;

    explicit Impl(loia::StrView file_path)
        : owned_device(load_buffer(file_path)), device(owned_device->get()), zip(loia::make_box<ZipContainer>(device)) {}

    explicit Impl(IODevice *dev) : device(dev), zip(loia::make_box<ZipContainer>(device)) {}

    static loia::Box<Buffer> load_buffer(loia::StrView file_path) {
        loia::Vec<loia::u8> bytes;
        bool loaded = false;
        if (auto *fs = muse::io::file_system()) {
            if (auto data = fs->read_file(file_path)) {
                bytes = loia::move(*data);
                loaded = true;
            }
        }
        auto buf = loia::make_box<Buffer>(loia::move(bytes));
        if (loaded) {
            loia::ignore = buf->open(IODevice::READ_ONLY);
        }
        return buf;
    }
};

bool ZipReader::starts_with_entry(loia::Span<const loia::u8> data, loia::Span<const loia::u8> name) {
    return ZipContainer::starts_with_entry(data.data(), data.size(), name);
}

ZipReader::ZipReader(loia::StrView file_path) : impl_(loia::make_box<Impl>(file_path)), file_path_(file_path) {}

ZipReader::ZipReader(IODevice *device) : impl_(loia::make_box<Impl>(device)) {}

ZipReader::~ZipReader() { close(); }

bool ZipReader::exists() const {
    if (!file_path_.empty()) {
        auto *fs = muse::io::file_system();
        return fs && fs->exists(file_path_);
    }

    return true;
}

void ZipReader::close() { impl_->zip->close(); }

bool ZipReader::has_error() const { return impl_->zip->status() != ZipContainer::NO_ERROR; }

std::vector<ZipReader::FileInfo> ZipReader::file_info_list() const {
    std::vector<FileInfo> ret;
    const loia::Vec<ZipContainer::FileInfo> fis = impl_->zip->file_info_list();
    ret.reserve(fis.size());
    for (const ZipContainer::FileInfo &qfi : fis) {
        FileInfo fi;
        fi.file_path = loia::String(qfi.file_path.data(), qfi.file_path.size());
        fi.is_dir = qfi.is_dir;
        fi.is_file = qfi.is_file;
        fi.is_sym_link = qfi.is_sym_link;
        fi.size = qfi.size;

        ret.push_back(loia::move(fi));
    }

    return ret;
}

bool ZipReader::file_exists(const std::string &file_name) const { return impl_->zip->file_exists(file_name); }

loia::Vec<loia::u8> ZipReader::file_data(const std::string &file_name) const { return impl_->zip->file_data(file_name); }
