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
#include "mscreader.h"

#include "engrave/src/runtime/resource_filesystem.h"
#include "engraving/engravingerrors.h"
#include "io/buffer.h"
#include "log.h"
#include "serialization/xmlstreamreader.h"
#include "serialization/zipreader.h"

//! NOTE The current implementation resolves files by extension.
//! This will probably be changed in the future.

using namespace muse;
using namespace muse::io;
using namespace mu;
using namespace mu::engraving;

MscReader::MscReader(const Params &params) : params_(params) {}

MscReader::~MscReader() { close(); }

void MscReader::set_params(const Params &params) {
    IF_ASSERT_FAILED(!is_opened()) { return; }

    if (reader_) {
        delete reader_;
        reader_ = nullptr;
    }

    params_ = params;
}

const MscReader::Params &MscReader::params() const { return params_; }

EngravingResult<void> MscReader::open() { return reader()->open(params_.device, params_.file_path); }

void MscReader::close() {
    if (reader_) {
        reader_->close();

        delete reader_;
        reader_ = nullptr;
    }
}

bool MscReader::is_opened() const { return reader_ ? reader_->is_opened() : false; }

bool MscReader::is_container() const { return reader_ ? reader_->is_container() : false; }

bool MscReader::has_error() const {
    const auto *zip = reader_ ? loia::get_if<ZipFileReader>(&reader_->implementation) : nullptr;
    return zip && zip->has_error();
}

MscReader::Reader *MscReader::reader() const {
    if (!reader_) {
        switch (params_.mode) {
            case MscIoMode::ZIP: reader_ = new Reader(loia::in_place_type<ZipFileReader>); break;
            case MscIoMode::DIR: reader_ = new Reader(loia::in_place_type<DirReader>); break;
            case MscIoMode::XML_FILE: reader_ = new Reader(loia::in_place_type<XmlFileReader>); break;
            case MscIoMode::MEMORY: reader_ = new Reader(loia::in_place_type<MemoryReader>, params_.memory); break;
            case MscIoMode::UNKNOWN: UNREACHABLE; break;
        }
    }

    return reader_;
}

bool MscReader::file_exists(const String &file_name) const { return reader()->file_exists(file_name); }

ByteArray MscReader::file_data(const String &file_name) const { return reader()->file_data(file_name); }

ByteArray MscReader::read_style_file() const {
    if (!file_exists(u"score_style.mss")) {
        return ByteArray();
    }
    return file_data(u"score_style.mss");
}

String MscReader::main_file_name() const {
    if (!params_.main_file_name.is_empty()) {
        return params_.main_file_name;
    }

    String name = u"score.mscx";
    if (params_.file_path.empty()) {
        return name;
    }

    String complete_base_name = String::from_utf8(loia::path::stem(params_.file_path));
    if (complete_base_name.is_empty()) {
        return name;
    }

    return complete_base_name + u".mscx";
}

ByteArray MscReader::read_score_file() const {
    const String mscx_file_name = main_file_name();
    ByteArray data = file_data(mscx_file_name);
    if (data.empty() && !has_error() && reader()->is_container()) {
        StringList files = reader()->file_list();
        for (const String &name : files) {
            // mscx file in the root dir
            if (!name.contains(u'/') && name.ends_with(u".mscx", muse::CASE_INSENSITIVE)) {
                if (name != mscx_file_name) return file_data(name);
                break;
            }
        }
    }

    return data;
}

std::vector<String> MscReader::excerpt_file_names() const {
    if (!reader()->is_container()) {
        MUSE_NOT_SUPPORTED << " not container";
        return std::vector<String>();
    }

    std::vector<String> names;
    StringList files = reader()->file_list();
    for (const String &file_path : files) {
        if (file_path.starts_with(u"Excerpts/") && file_path.ends_with(u".mscx", muse::CASE_INSENSITIVE)) {
            names.push_back(String::from_utf8(loia::path::stem(file_path.to_loia_string())));
        }
    }
    return names;
}

ByteArray MscReader::read_excerpt_style_file(const String &excerpt_file_name) const {
    String file_name = excerpt_file_name + u".mss";
    return file_data(u"Excerpts/" + excerpt_file_name + u"/" + file_name);
}

ByteArray MscReader::read_excerpt_file(const String &excerpt_file_name) const {
    String file_name = excerpt_file_name + u".mscx";
    return file_data(u"Excerpts/" + excerpt_file_name + u"/" + file_name);
}

ByteArray MscReader::read_chord_list_file() const {
    if (!file_exists(u"chordlist.xml")) {
        return ByteArray();
    }
    return file_data(u"chordlist.xml");
}

ByteArray MscReader::read_image_file(const String &file_name) const { return file_data(u"Pictures/" + file_name); }

std::vector<String> MscReader::image_file_names() const {
    if (!reader()->is_container()) {
        // NOT_SUPPORTED << " not container";
        return std::vector<String>();
    }

    std::vector<String> names;
    StringList files = reader()->file_list();
    for (const String &file_path : files) {
        if (file_path.starts_with(u"Pictures/")) {
            names.push_back(String::from_utf8(loia::path::filename(file_path.to_loia_string())));
        }
    }
    return names;
}

muse::ByteArray MscReader::read_automation_json_file() const {
    if (!file_exists(u"automation.json")) {
        return ByteArray();
    }

    return file_data(u"automation.json");
}

static EngravingResult<void> open_read_device(IODevice *&device, std::unique_ptr<IODevice> &owned_device, loia::StrView file_path) {
    if (!device) {
        auto bytes = muse::io::file_system()->read_file(file_path);
        if (!bytes) {
            const auto code = bytes.error().code == loia::IoErrorCode::NotFound ? Err::FILE_NOT_FOUND : Err::FILE_OPEN_ERROR;
            return loia::Unexpected(make_error(code, file_path));
        }
        owned_device = std::make_unique<Buffer>(loia::move(*bytes));
        device = owned_device.get();
    }
    if (!device->is_open() && !device->open(IODevice::READ_ONLY)) {
        return loia::Unexpected(make_error(Err::FILE_OPEN_ERROR, file_path));
    }
    return {};
}

MscReader::ZipFileReader::~ZipFileReader() { delete zip_; }

EngravingResult<void> MscReader::ZipFileReader::open(IODevice *device, loia::StrView file_path) {
    device_ = device;
    auto result = open_read_device(device_, owned_device_, file_path);
    if (!result) return result;
    zip_ = new ZipReader(device_);
    return {};
}

void MscReader::ZipFileReader::close() {
    if (zip_) {
        zip_->close();
    }

    if (device_) {
        device_->close();
    }
}

bool MscReader::ZipFileReader::is_opened() const { return device_ ? device_->is_open() : false; }

bool MscReader::ZipFileReader::is_container() const { return true; }

bool MscReader::ZipFileReader::has_error() const { return zip_ && zip_->has_error(); }

StringList MscReader::ZipFileReader::file_list() const {
    IF_ASSERT_FAILED(zip_) { return StringList(); }

    StringList files;
    std::vector<ZipReader::FileInfo> file_info_list = zip_->file_info_list();
    if (zip_->has_error()) {
        LOGE() << "failed read meta";
    }

    for (const ZipReader::FileInfo &fi : file_info_list) {
        if (fi.is_file) {
            files << String::from_utf8(fi.file_path);
        }
    }

    return files;
}

bool MscReader::ZipFileReader::file_exists(const String &file_name) const {
    IF_ASSERT_FAILED(zip_) { return false; }

    return zip_->file_exists(file_name.to_std_string());
}

ByteArray MscReader::ZipFileReader::file_data(const String &file_name) const {
    IF_ASSERT_FAILED(zip_) { return ByteArray(); }

    ByteArray data = zip_->file_data(file_name.to_std_string());
    if (zip_->has_error()) {
        LOGE() << "failed read data for filename " << file_name;
        return ByteArray();
    }
    return data;
}

EngravingResult<void> MscReader::DirReader::open(IODevice *device, loia::StrView file_path) {
    if (device) {
        MUSE_NOT_SUPPORTED;
        return loia::Unexpected(make_error(Err::FILE_OPEN_ERROR, file_path));
    }

    if (!muse::io::file_system()->exists(file_path)) {
        LOGE() << "path does not exist: " << file_path;
        return loia::Unexpected(make_error(Err::FILE_NOT_FOUND, file_path));
    }

    root_path_ = container_path(file_path);
    if (root_path_.empty()) return loia::Unexpected(make_error(Err::FILE_OPEN_ERROR, file_path));

    return {};
}

void MscReader::DirReader::close() {
    // noop
}

bool MscReader::DirReader::is_opened() const { return !root_path_.empty() && muse::io::file_system()->exists(root_path_); }

bool MscReader::DirReader::is_container() const {
    //! NOTE We will assume that if there is `/META-INF/container.xml` in the root directory,
    //! then we read from the container (a directory with a certain structure)
    return muse::io::file_system()->exists(loia::path::join(root_path_, "META-INF/container.xml"));
}

StringList MscReader::DirReader::file_list() const {
    auto paths = muse::io::file_system()->scan_files(root_path_);
    if (!paths) {
        LOGE() << "failed scan dir: " << root_path_ << ", err: " << paths.error().message;
        return {};
    }
    StringList files;
    for (const loia::String &p : *paths) {
        files << String::from_utf8(loia::path::lexically_relative(p, root_path_));
    }
    return files;
}

bool MscReader::DirReader::file_exists(const String &file_name) const {
    return muse::io::file_system()->exists(root_path_ + "/" + file_name.to_loia_string());
}

ByteArray MscReader::DirReader::file_data(const String &file_name) const {
    const auto path = root_path_ + "/" + file_name.to_loia_string();
    auto bytes = muse::io::file_system()->read_file(path);
    if (!bytes) {
        LOGE() << "failed to read " << path << ": " << bytes.error().message;
        return {};
    }
    return loia::move(*bytes);
}

EngravingResult<void> MscReader::XmlFileReader::open(IODevice *device, loia::StrView file_path) {
    device_ = device;
    return open_read_device(device_, owned_device_, file_path);
}

void MscReader::XmlFileReader::close() {
    if (device_) {
        device_->close();
    }
}

bool MscReader::XmlFileReader::is_opened() const { return device_ ? device_->is_open() : false; }

bool MscReader::XmlFileReader::is_container() const { return true; }

StringList MscReader::XmlFileReader::file_list() const {
    if (!device_) {
        return StringList();
    }

    StringList files;

    device_->seek(0);
    XmlStreamReader xml(device_);
    while (xml.read_next_start_element()) {
        if (xml.name() != "files") {
            xml.skip_current_element();
            continue;
        }

        while (xml.read_next_start_element()) {
            if (xml.name() != "file") {
                xml.skip_current_element();
                continue;
            }

            String file_name = xml.attribute("name");
            files << file_name;
            xml.skip_current_element();
        }
    }

    return files;
}

bool MscReader::XmlFileReader::file_exists(const String &file_name) const {
    if (!device_) {
        return false;
    }

    device_->seek(0);
    XmlStreamReader xml(device_);
    while (xml.read_next_start_element()) {
        if ("files" != xml.name()) {
            xml.skip_current_element();
            continue;
        }

        while (xml.read_next_start_element()) {
            if ("file" != xml.name()) {
                xml.skip_current_element();
                continue;
            }

            if (file_name == xml.attribute("name")) {
                return true;
            }
        }
    }

    return false;
}

ByteArray MscReader::XmlFileReader::file_data(const String &file_name) const {
    if (!device_) {
        return ByteArray();
    }

    device_->seek(0);
    XmlStreamReader xml(device_);
    while (xml.read_next_start_element()) {
        if (xml.name() != "files") {
            xml.skip_current_element();
            continue;
        }

        while (xml.read_next_start_element()) {
            if (xml.name() != "file") {
                xml.skip_current_element();
                continue;
            }

            String file = xml.attribute("name");
            if (file != file_name) {
                xml.skip_current_element();
                continue;
            }

            String cdata = xml.read_text();
            ByteArray ba = cdata.trimmed().to_utf8();
            return ba;
        }
    }

    return ByteArray();
}

EngravingResult<void> MscReader::MemoryReader::open(IODevice *, loia::StrView) {
    IF_ASSERT_FAILED(archive_) { return loia::Unexpected(make_error(Err::UNKNOWN_ERROR)); }
    opened_ = true;
    return {};
}

void MscReader::MemoryReader::close() { opened_ = false; }

bool MscReader::MemoryReader::is_opened() const { return opened_; }

bool MscReader::MemoryReader::is_container() const { return true; }

StringList MscReader::MemoryReader::file_list() const {
    StringList files;
    if (!archive_) return files;
    files.reserve(archive_->entries.size());
    for (const auto &entry : archive_->entries) files << entry.name;
    return files;
}

bool MscReader::MemoryReader::file_exists(const String &file_name) const {
    if (!archive_) return false;
    for (const auto &entry : archive_->entries) {
        if (entry.name == file_name) return true;
    }
    return false;
}

ByteArray MscReader::MemoryReader::file_data(const String &file_name) const {
    if (!archive_) return ByteArray();
    for (const auto &entry : archive_->entries) {
        if (entry.name == file_name) return entry.data;
    }
    return ByteArray();
}
