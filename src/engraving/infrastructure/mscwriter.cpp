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
#include "mscwriter.h"

#include <algorithm>
#include <exception>

#include "engrave/src/runtime/resource_filesystem.h"
#include "global/types/text_ops.h"
#include "io/buffer.h"
#include "io/writebudget.h"
#include "log.h"
#include "serialization/textstream.h"
#include "serialization/xmlstreamwriter.h"
#include "serialization/zipwriter.h"

using namespace mu;
using namespace muse;
using namespace muse::io;
using namespace mu::engraving;

MscWriter::MscWriter(const Params &params) : params_(params) {}

MscWriter::~MscWriter() { close(); }

void MscWriter::set_params(const Params &params) {
    IF_ASSERT_FAILED(!is_opened()) { return; }

    if (writer_) {
        had_error_ = writer_->has_error();
        delete writer_;
        writer_ = nullptr;
    }

    params_ = params;
}

const MscWriter::Params &MscWriter::params() const { return params_; }

EngravingResult<void> MscWriter::open() { return writer()->open(params_.device, params_.file_path); }

void MscWriter::close() {
    if (writer_) {
        if (writer_->is_opened()) {
            // A failed bounded write may unwind through this destructor. Do
            // not build archive metadata while an exception or budget failure
            // is already in flight: its text writer can interrupt as well.
            if (params_.mode != MscIoMode::MEMORY && std::uncaught_exceptions() == 0 &&
                (!active_write_budget || active_write_budget->failure == WriteBudget::Failure::NONE)) {
                write_meta();
            }
            writer_->close();
        }

        had_error_ = writer_->has_error();
        delete writer_;
        writer_ = nullptr;
    }
}

bool MscWriter::is_opened() const { return writer_ ? writer_->is_opened() : false; }

bool MscWriter::has_error() const { return writer_ ? writer_->has_error() : had_error_; }

MscWriter::Writer *MscWriter::writer() const {
    if (!writer_) {
        switch (params_.mode) {
            case MscIoMode::ZIP: writer_ = new Writer(loia::in_place_type<ZipFileWriter>, params_.compress); break;
            case MscIoMode::DIR: writer_ = new Writer(loia::in_place_type<DirWriter>); break;
            case MscIoMode::XML_FILE: writer_ = new Writer(loia::in_place_type<XmlFileWriter>); break;
            case MscIoMode::MEMORY: writer_ = new Writer(loia::in_place_type<MemoryWriter>, params_.memory); break;
            case MscIoMode::UNKNOWN: UNREACHABLE; break;
        }
    }

    return writer_;
}

bool MscWriter::add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
    if (active_write_budget && !active_write_budget->entry_size(data.size())) throw WriteBudgetStop{};
    if (!writer()->add_file_data(file_name, data)) {
        LOGE() << "failed write file: " << file_name;
        return false;
    }

    meta_.add_file(file_name);

    return true;
}

void MscWriter::write_style_file(loia::Span<const loia::u8> data) { add_file_data("score_style.mss", data); }

loia::String MscWriter::main_file_name() const {
    if (!params_.main_file_name.empty()) {
        return params_.main_file_name;
    }

    loia::String name = "score.mscx";
    if (params_.file_path.empty()) {
        return name;
    }

    loia::String complete_base_name = text_ops::from_utf8(loia::path::stem(params_.file_path));
    if (complete_base_name.empty()) {
        return name;
    }

    return complete_base_name + ".mscx";
}

void MscWriter::write_score_file(loia::Span<const loia::u8> data) { add_file_data(main_file_name(), data); }

void MscWriter::add_excerpt_style_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data) {
    loia::String file_name = excerpt_file_name + ".mss";
    add_file_data("Excerpts/" + excerpt_file_name + "/" + file_name, data);
}

void MscWriter::add_excerpt_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data) {
    loia::String file_name = excerpt_file_name + ".mscx";
    add_file_data("Excerpts/" + excerpt_file_name + "/" + file_name, data);
}

void MscWriter::write_chord_list_file(loia::Span<const loia::u8> data) { add_file_data("chordlist.xml", data); }

void MscWriter::add_image_file(const loia::String &file_name, loia::Span<const loia::u8> data) {
    add_file_data("Pictures/" + file_name, data);
}

void MscWriter::write_automation_json_file(loia::Span<const loia::u8> data) { add_file_data("automation.json", data); }

void MscWriter::write_meta() {
    if (meta_.is_written) {
        return;
    }

    write_container(meta_.files);

    meta_.is_written = true;
}

void MscWriter::write_container(const loia::Vec<loia::String> &paths) {
    loia::Vec<loia::u8> data;
    auto buf = Buffer::opened(IODevice::WRITE_ONLY, &data);
    XmlStreamWriter xml(&buf);
    xml.start_document();
    xml.start_element("container");
    xml.start_element("rootfiles");

    for (const loia::String &f : paths) {
        xml.element("rootfile", {{"full-path", f}});
    }

    xml.end_element();
    xml.end_element();
    xml.flush();

    add_file_data("META-INF/container.xml", data);
}

bool MscWriter::Meta::contains(const loia::String &file) const {
    if (std::find(files.begin(), files.end(), file) != files.end()) {
        return true;
    }
    return false;
}

void MscWriter::Meta::add_file(const loia::String &file) {
    if (!contains(file)) {
        files.push_back(file);
    }
}

// =======================================================================
// Writers
// =======================================================================

MscWriter::ZipFileWriter::~ZipFileWriter() { delete zip_; }

EngravingResult<void> MscWriter::ZipFileWriter::open(io::IODevice *device, loia::StrView) {
    IF_ASSERT_FAILED(device) { return make_error(Err::UNKNOWN_ERROR); }
    device_ = device;

    if (!device_->is_open()) {
        if (!device_->open(IODevice::WRITE_ONLY)) {
            LOGE() << "failed to open device for writing";
            return make_error(Err::FILE_OPEN_ERROR, device_->error_string());
        }
    }

    zip_ = new ZipWriter(device_, compress_ ? ZipWriter::Compression::DEFLATE : ZipWriter::Compression::STORE);

    return {};
}

void MscWriter::ZipFileWriter::close() {
    if (zip_) {
        zip_->close();
    }

    if (device_) {
        device_->close();
    }
}

bool MscWriter::ZipFileWriter::is_opened() const { return device_ ? device_->is_open() : false; }

bool MscWriter::ZipFileWriter::has_error() const { return (device_ ? device_->has_error() : false) || (zip_ ? zip_->has_error() : false); }

bool MscWriter::ZipFileWriter::add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
    IF_ASSERT_FAILED(zip_) { return false; }

    zip_->add_file(file_name.view(), data);
    if (zip_->has_error()) {
        LOGE() << "failed write files to zip";
        return false;
    }

    return true;
}

EngravingResult<void> MscWriter::DirWriter::open(io::IODevice *device, loia::StrView file_path) {
    IF_ASSERT_FAILED(!device) {
        has_error_ = true;
        return make_error(Err::UNKNOWN_ERROR);
    }

    auto root = container_path(file_path);
    if (root.empty()) {
        has_error_ = true;
        return make_error(Err::FILE_OPEN_ERROR, file_path);
    }

    auto *fs = muse::io::file_system();
    if (auto removed = fs->remove(root); !removed) {
        has_error_ = true;
        return make_error(Err::FILE_OPEN_ERROR, loia::move(removed.error().message));
    }
    if (auto created = fs->make_path(root); !created) {
        has_error_ = true;
        return make_error(Err::FILE_OPEN_ERROR, loia::move(created.error().message));
    }
    root_path_ = loia::move(root);
    return {};
}

void MscWriter::DirWriter::close() {
    // noop
}

bool MscWriter::DirWriter::is_opened() const { return !root_path_.empty() && muse::io::file_system()->exists(root_path_); }

bool MscWriter::DirWriter::has_error() const { return has_error_; }

bool MscWriter::DirWriter::add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
    const auto file_path = root_path_ + "/" + file_name;
    auto *fs = muse::io::file_system();
    if (!fs->make_path(loia::path::parent(file_path))) {
        LOGE() << "failed make path for " << file_path;
        has_error_ = true;
        return false;
    }
    if (!fs->write_file(file_path, data)) {
        LOGE() << "failed to write file: " << file_path;
        has_error_ = true;
        return false;
    }

    return true;
}

MscWriter::XmlFileWriter::~XmlFileWriter() { delete stream_; }

EngravingResult<void> MscWriter::XmlFileWriter::open(io::IODevice *device, loia::StrView) {
    IF_ASSERT_FAILED(device) { return make_error(Err::UNKNOWN_ERROR); }
    device_ = device;

    if (!device_->is_open()) {
        if (!device_->open(IODevice::WRITE_ONLY)) {
            LOGE() << "failed to open device for writing";
            return make_error(Err::FILE_OPEN_ERROR, device_->error_string());
        }
    }

    stream_ = new TextStream(device_);

    // Write header
    *stream_ << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    *stream_ << "<files>\n";

    return {};
}

void MscWriter::XmlFileWriter::close() {
    if (stream_) {
        *stream_ << "</files>\n";
        stream_->flush();
        device_->close();
    }
}

bool MscWriter::XmlFileWriter::is_opened() const { return device_ ? device_->is_open() : false; }

bool MscWriter::XmlFileWriter::has_error() const { return device_ ? device_->has_error() : false; }

bool MscWriter::XmlFileWriter::add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
    if (!stream_) {
        return false;
    }

    const auto ext = suffix_lower(file_name);
    if (ext != "mscx" && ext != "json" && ext != "mss") {
        MUSE_NOT_SUPPORTED << file_name;
        return true; // not error
    }

    TextStream &ts = *stream_;
    ts << "<file name=\"" << file_name << "\">\n";
    ts << "<![CDATA[";
    ts << loia::StrView(reinterpret_cast<const char *>(data.data()), data.size());
    ts << "]]>\n";
    ts << "</file>\n";

    return true;
}

EngravingResult<void> MscWriter::MemoryWriter::open(io::IODevice *, loia::StrView) {
    IF_ASSERT_FAILED(archive_) { return make_error(Err::UNKNOWN_ERROR); }
    archive_->entries.clear();
    opened_ = true;
    return {};
}

void MscWriter::MemoryWriter::close() { opened_ = false; }

bool MscWriter::MemoryWriter::is_opened() const { return opened_; }

bool MscWriter::MemoryWriter::has_error() const { return false; }

bool MscWriter::MemoryWriter::add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
    if (!opened_ || !archive_) {
        return false;
    }
    if (active_write_budget) {
        if (!active_write_budget->poll() || !active_write_budget->entry_size(data.size())) throw WriteBudgetStop{};
        active_write_budget->archive_written += data.size();
        if (!active_write_budget->output_size(active_write_budget->archive_written)) throw WriteBudgetStop{};
    }
    for (auto &entry : archive_->entries) {
        if (entry.name == file_name) {
            entry.data.assign(data);
            return true;
        }
    }
    archive_->entries.push_back({file_name, loia::Vec<loia::u8>::from_span(data)});
    return true;
}
