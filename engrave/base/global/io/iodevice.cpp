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

module;

#include "engrave/base/macros/global.h"

module engrave.base;

import loia;

using namespace engrave::base;
using namespace engrave::base::io;

bool IODevice::open(IODevice::OpenMode mode) {
    if (is_open()) {
        return true;
    }

    bool ok = ops_->open(*this, mode);
    if (ok) {
        mode_ = mode;
        pos_ = mode == APPEND ? ops_->size(*this) : 0;
    }

    return ok;
}

void IODevice::close() {
    ops_->close(*this);
    mode_ = UNKNOWN;
}

bool IODevice::is_open() const { return mode_ != OpenMode::UNKNOWN; }

IODevice::OpenMode IODevice::open_mode() const { return mode_; }

bool IODevice::is_open_mode_readable() const { return mode_ == OpenMode::READ_ONLY || mode_ == OpenMode::READ_WRITE; }

bool IODevice::is_readable() const { return is_open_mode_readable() && pos_ < size(); }

bool IODevice::is_open_mode_writeable() const {
    return mode_ == OpenMode::WRITE_ONLY || mode_ == OpenMode::READ_WRITE || mode_ == OpenMode::APPEND;
}

void IODevice::set_error(int error, loia::StrView error_string) {
    error_ = error;
    error_string_ = error_string;
}

bool IODevice::is_writeable() const { return is_open_mode_writeable(); }

loia::usize IODevice::size() const {
    IF_ASSERT_FAILED(is_open()) { return 0; }

    return ops_->size(*this);
}

loia::usize IODevice::pos() const { return pos_; }

bool IODevice::seek(loia::usize pos) {
    IF_ASSERT_FAILED(is_open()) { return false; }

    if (pos <= size()) {
        pos_ = pos;
        return true;
    }

    if (!is_open_mode_writeable()) {
        return false;
    }

    bool ok = ops_->resize(*this, pos);
    if (ok) {
        pos_ = pos;
    }

    return ok;
}

loia::usize IODevice::read(loia::u8 *data, loia::usize len) {
    IF_ASSERT_FAILED(is_open_mode_readable()) { return 0; }

    IF_ASSERT_FAILED(pos_ <= size()) { return 0; }

    if (pos_ == size()) {
        if (len > 0) loia::mem_set(data, 0, len);
        return 0;
    }

    loia::usize left = size() - pos_;
    if (left < len) {
        len = left;
    }

    if (len > 0) {
        const loia::u8 *src = cdata_offsetted();
        if (!src) return 0;
        loia::mem_copy(data, src, len);
    }

    pos_ += len;
    return len;
}

loia::Vec<loia::u8> IODevice::read(loia::usize len) {
    IF_ASSERT_FAILED(is_open_mode_readable()) { return {}; }

    IF_ASSERT_FAILED(pos_ <= size()) { return {}; }

    if (pos_ == size() || len == 0) {
        return {};
    }

    loia::usize left = size() - pos_;
    if (left < len) {
        len = left;
    }

    const loia::u8 *src = cdata_offsetted();
    if (!src) {
        return {};
    }
    auto result = loia::Vec<loia::u8>::from_span({src, len});

    pos_ += len;

    return result;
}

const loia::u8 *IODevice::cdata_offsetted() const {
    const loia::u8 *d = ops_->data(*this);
    IF_ASSERT_FAILED(d) { return nullptr; }
    return d + pos_;
}

loia::Vec<loia::u8> IODevice::read_all() { return ops_->read_all(*this); }

loia::Vec<loia::u8> IODevice::do_read_all() { return read(size()); }

const loia::u8 *IODevice::read_data() {
    IF_ASSERT_FAILED(is_open()) { return nullptr; }
    return ops_->data(*this);
}

loia::usize IODevice::write(const loia::u8 *data, loia::usize len) {
    IF_ASSERT_FAILED(is_open_mode_writeable()) { return 0; }

    loia::usize left = size() - pos_;
    if (left < len) {
        bool ok = ops_->resize(*this, pos_ + len);
        if (!ok) {
            LOGE() << "failed resize data";
            return 0;
        }
    }

    len = ops_->write(*this, data, len);
    pos_ += len;

    return len;
}

loia::usize IODevice::write(loia::Span<const loia::u8> ba) { return write(ba.data(), ba.size()); }

bool IODevice::has_error() const { return error_ != 0; }

int IODevice::error() const { return error_; }

const loia::String &IODevice::error_string() const { return error_string_; }
