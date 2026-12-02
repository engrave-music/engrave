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

#include <base/optional.h>
#include <base/utility.h>
#include <base/vec.h>

#include "global/io/dir.h"
#include "global/io/file.h"
#include "internal/zipcontainer.h"

using namespace muse;
using namespace muse::io;

struct ZipReader::Impl {
    // owned_device precedes zip so zip tears down before an owned File closes.
    base::Optional<base::Box<File>> owned_device;
    IODevice *device = nullptr;
    base::Box<ZipContainer> zip;

    explicit Impl(const io::PathT &file_path)
        : owned_device(base::make_box<File>(file_path)), device(open_file(owned_device->get())), zip(base::make_box<ZipContainer>(device)) {
    }

    explicit Impl(IODevice *dev) : device(dev), zip(base::make_box<ZipContainer>(device)) {}

    static IODevice *open_file(File *file) {
        base::ignore = file->open(IODevice::READ_ONLY);
        return file;
    }
};

bool ZipReader::starts_with_entry(const ByteArray &data, base::Span<const uint8_t> name) {
    return ZipContainer::starts_with_entry(data.const_data(), data.size(), name);
}

ZipReader::ZipReader(const io::PathT &file_path) : impl_(base::make_box<Impl>(file_path)), file_path_(file_path) {}

ZipReader::ZipReader(IODevice *device) : impl_(base::make_box<Impl>(device)) {}

ZipReader::~ZipReader() { close(); }

bool ZipReader::exists() const {
    if (!file_path_.empty()) {
        return File::exists(file_path_);
    }

    return true;
}

void ZipReader::close() { impl_->zip->close(); }

bool ZipReader::has_error() const { return impl_->zip->status() != ZipContainer::NO_ERROR; }

std::vector<ZipReader::FileInfo> ZipReader::file_info_list() const {
    std::vector<FileInfo> ret;
    const base::Vec<ZipContainer::FileInfo> fis = impl_->zip->file_info_list();
    ret.reserve(fis.size());
    for (const ZipContainer::FileInfo &qfi : fis) {
        FileInfo fi;
        fi.file_path = qfi.file_path;
        fi.is_dir = qfi.is_dir;
        fi.is_file = qfi.is_file;
        fi.is_sym_link = qfi.is_sym_link;
        fi.size = qfi.size;

        ret.push_back(base::move(fi));
    }

    return ret;
}

bool ZipReader::file_exists(const std::string &file_name) const { return impl_->zip->file_exists(file_name); }

ByteArray ZipReader::file_data(const std::string &file_name) const { return impl_->zip->file_data(file_name); }

// ===========================
// ZipUnpack
// ===========================

Ret ZipUnpack::unpack(const io::PathT &zip_path, const io::PathT &dir_path) {
    Ret ret = io::Dir::mkpath(dir_path);
    if (!ret) {
        return ret;
    }

    ZipReader zip(zip_path);
    for (const ZipReader::FileInfo &fi : zip.file_info_list()) {
        const io::PathT file_path = dir_path + "/" + fi.file_path;

        if (fi.is_dir) {
            ret = io::Dir::mkpath(file_path);
        } else if (fi.is_file) {
            ret = io::Dir::mkpath(io::dirpath(file_path));

            if (ret) {
                const ByteArray data = zip.file_data(fi.file_path.to_std_string());
                ret = io::File::write_file(file_path, data);
            }
        }

        if (!ret) {
            break;
        }
    }

    return ret;
}
