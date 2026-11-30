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
#include "textstream.h"

#include <charconv>

#include <base/array.h>
#include <base/span.h>

#include "global/io/iodevice.h"
#include "global/io/writebudget.h"
#include "global/log.h"
#include "global/types/bytearray.h"
#include "global/types/string.h"

using namespace muse;

static constexpr int textstream_buffersize = 16384;

TextStream::TextStream(io::IODevice *device) : device_(device) { buf_.reserve(::textstream_buffersize); }

TextStream::~TextStream() { flush(); }

void TextStream::set_device(io::IODevice *device) { device_ = device; }

void TextStream::flush() {
    if (device_ && device_->is_open()) {
        device_->write(buf_.data(), buf_.size());
        buf_.clear();
    }
}

void TextStream::require_entry_space(size_t bytes) const {
    auto *budget = io::active_write_budget;
    if (budget && budget->archive_entry && (!budget->poll() || !budget->entry_size((device_ ? device_->pos() : 0) + buf_.size() + bytes)))
        throw io::WriteBudgetStop{};
}

TextStream &TextStream::operator<<(char ch) {
    write(&ch, 1);
    return *this;
}

TextStream &TextStream::operator<<(const int32_t val) {
    // ceil(log_10(2^31)) = 10 (+ sign)
    base::Array<char, 11> buf{};
    const auto [last, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), val);
    IF_ASSERT_FAILED(ec == std::errc{}) { return *this; }

    write(buf.data(), static_cast<size_t>(last - buf.data()));

    return *this;
}

TextStream &TextStream::operator<<(const uint32_t val) {
    // ceil(log_10(2^32)) = 10
    base::Array<char, 10> buf{};
    const auto [last, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), val);
    IF_ASSERT_FAILED(ec == std::errc{}) { return *this; }

    write(buf.data(), static_cast<size_t>(last - buf.data()));
    return *this;
}

TextStream &TextStream::operator<<(double val) {
    base::Array<char, 24> buf{};

    // emulate std::stringstream default behavior
    constexpr auto format = std::chars_format::general;
    constexpr int precision = 6;
    const auto [last, ec] = round_trip_doubles_ ? std::to_chars(buf.data(), buf.data() + buf.size(), val) :
                                                  std::to_chars(buf.data(), buf.data() + buf.size(), val, format, precision);
    IF_ASSERT_FAILED(ec == std::errc{}) { return *this; }
    write(buf.data(), static_cast<size_t>(last - buf.data()));

    return *this;
}

TextStream &TextStream::operator<<(const int64_t val) {
    // ceil(log_10(2^63)) = 20 (+ sign)
    base::Array<char, 21> buf{};
    const auto [last, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), val);
    IF_ASSERT_FAILED(ec == std::errc{}) { return *this; }

    write(buf.data(), static_cast<size_t>(last - buf.data()));

    return *this;
}

TextStream &TextStream::operator<<(const uint64_t val) {
    // ceil(log_10(2^64)) = 20
    base::Array<char, 20> buf{};
    const auto [last, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), val);
    IF_ASSERT_FAILED(ec == std::errc{}) { return *this; }

    write(buf.data(), static_cast<size_t>(last - buf.data()));

    return *this;
}

TextStream &TextStream::operator<<(const char *s) { return operator<<(base::StrView{s}); }

TextStream &TextStream::operator<<(const base::StrView str) {
    write(str.data(), str.size());
    return *this;
}

TextStream &TextStream::operator<<(const ByteArray &b) {
    write(reinterpret_cast<const char *>(b.const_data()), b.size());
    return *this;
}

TextStream &TextStream::operator<<(const String &s) {
    if (auto *budget = io::active_write_budget; budget && budget->archive_entry && s.size() > 4096 &&
                                                (!budget->entry_size(s.size()) || !budget->charge(static_cast<uint64_t>(s.size()) * 3)))
        throw io::WriteBudgetStop{};
    ByteArray b = s.to_utf8();
    write(reinterpret_cast<const char *>(b.const_data()), b.size());
    return *this;
}

void TextStream::write(const char *ch, size_t len) {
    auto *budget = io::active_write_budget;
    require_entry_space(len);
    if (budget && !budget->charge(len)) throw io::WriteBudgetStop{};
    while (budget && budget->cancelled && len > 4096) {
        const auto *first = reinterpret_cast<const uint8_t *>(ch);
        buf_.append_range(base::Span<const uint8_t>(first, 4096));
        if (device_ && buf_.size() > ::textstream_buffersize) flush();
        if (!budget->poll()) throw io::WriteBudgetStop{};
        ch += 4096;
        len -= 4096;
    }
    buf_.append_range(base::Span<const uint8_t>(reinterpret_cast<const uint8_t *>(ch), len));
    if (device_ && buf_.size() > ::textstream_buffersize) {
        flush();
        if (budget && !budget->poll()) throw io::WriteBudgetStop{};
    }
}
