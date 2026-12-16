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

module;

#include "engrave/base/macros/global.h"

module engrave.base;

import loia;

using namespace engrave::base;
using namespace engrave::base::io;

Buffer Buffer::opened(const OpenMode mode, loia::Vec<loia::u8> *ba) {
    Buffer buf(ba);
    DO_ASSERT(buf.open(mode));

    return buf;
}

Buffer Buffer::opened(const OpenMode mode, loia::Vec<loia::u8> &&ba) {
    Buffer buf(loia::move(ba));
    DO_ASSERT(buf.open(mode));

    return buf;
}

Buffer::Buffer() : IODevice(this) {}

Buffer::Buffer(loia::usize size) : Buffer() { ba_.resize(size); }

Buffer::Buffer(const loia::u8 *data, loia::usize size) : Buffer() {
    if (size > 0) ba_ = loia::Vec<loia::u8>::from_span({data, size});
}

Buffer::Buffer(loia::Vec<loia::u8> *ba, Limit limit) : IODevice(this), limit_(limit), ref_(ba) {}

Buffer::Buffer(loia::Vec<loia::u8> &&ba) : IODevice(this), ba_(loia::move(ba)) {}

const loia::Vec<loia::u8> &Buffer::data() const { return ref_ ? *ref_ : ba_; }

loia::Vec<loia::u8> Buffer::do_read_all() {
    IF_ASSERT_FAILED(is_open_mode_readable()) { return {}; }

    if (pos() != 0) {
        return IODevice::do_read_all();
    }

    seek(size());
    return data();
}

bool Buffer::do_open(OpenMode) { return true; }

loia::usize Buffer::data_size() const { return data().size(); }

const loia::u8 *Buffer::raw_data() const { return data().data(); }

bool Buffer::resize_data(loia::usize size) {
    auto &bytes = storage();
    if (auto *budget = active_write_budget) {
        if (limit_ == Limit::OUTPUT && !budget->output_size(size)) return false;
        if (limit_ == Limit::ARCHIVE_ENTRY && !budget->entry_size(size)) return false;
        if (size > bytes.size() && !budget->charge(size - bytes.size())) return false;
    }
    bytes.resize(size);
    return true;
}

loia::usize Buffer::write_data(const loia::u8 *data, loia::usize len) {
    auto *budget = active_write_budget;
    if (budget && !budget->poll()) return 0;
    if (len == 0) return 0;
    auto *dest = storage().data() + pos();
    if (budget && budget->archive_entry && budget->cancelled) {
        for (loia::usize offset = 0; offset < len;) {
            const auto count = loia::min<loia::usize>(4096, len - offset);
            if (!budget->poll()) return 0;
            loia::mem_copy(dest + offset, data + offset, count);
            offset += count;
        }
    } else {
        loia::mem_copy(dest, data, len);
    }
    return len;
}
