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

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/charconv.h>
#include <loia/span.h>
#include <loia/types.h>

#include "global/io/iodevice.h"
#include "global/io/writebudget.h"
#include "global/log.h"

using namespace muse;

static constexpr loia::usize textstream_buffersize = 16384;

TextStream::TextStream() : budget_(io::active_write_budget) {}

TextStream::TextStream(io::IODevice *device) : device_(device), budget_(io::active_write_budget) { buf_.reserve(::textstream_buffersize); }

TextStream::~TextStream() {
    if (!failed_) {
        flush();
    }
}

void TextStream::set_device(io::IODevice *device) {
    device_ = device;
    budget_ = io::active_write_budget;
}

bool TextStream::has_error() const noexcept { return failed_ || (budget_ && budget_->failed()) || (device_ && device_->has_error()); }

void TextStream::flush() {
    if (failed_) [[unlikely]] {
        buf_.clear();
        return;
    }
    if (!device_ || !device_->is_open()) {
        if (!buf_.empty() || (budget_ && !budget_->poll())) {
            failed_ = true;
            buf_.clear();
        }
        return;
    }
    if (budget_) {
        if (budget_->archive_entry && !budget_->entry_size(device_->pos() + buf_.size())) {
            failed_ = true;
            buf_.clear();
            return;
        }
        if (!budget_->charge(buf_.size())) {
            failed_ = true;
            buf_.clear();
            return;
        }
    }
    if (!buf_.empty()) {
        const loia::usize expected = buf_.size();
        const loia::usize written = device_->write(buf_.data(), expected);
        buf_.clear();
        if (written != expected || device_->has_error() || (budget_ && budget_->failed())) {
            failed_ = true;
        }
    }
}

bool TextStream::require_entry_space(loia::usize bytes) {
    if (failed_) [[unlikely]]
        return false;
    if (budget_) {
        if (budget_->failed()) {
            failed_ = true;
            return false;
        }
        if (budget_->archive_entry && (!budget_->poll() || !budget_->entry_size((device_ ? device_->pos() : 0) + buf_.size() + bytes))) {
            failed_ = true;
            return false;
        }
    }
    return true;
}

TextStream &TextStream::operator<<(char ch) {
    write(&ch, 1);
    return *this;
}

TextStream &TextStream::operator<<(const loia::i32 val) {
    // ceil(log_10(2^31)) = 10 (+ sign)
    loia::Array<char, 11> buf{};
    const auto written = loia::to_chars(buf.span(), val);
    IF_ASSERT_FAILED(written.has_value()) { return *this; }

    write(written->data(), written->size());

    return *this;
}

TextStream &TextStream::operator<<(const loia::u32 val) {
    // ceil(log_10(2^32)) = 10
    loia::Array<char, 10> buf{};
    const auto written = loia::to_chars(buf.span(), val);
    IF_ASSERT_FAILED(written.has_value()) { return *this; }

    write(written->data(), written->size());
    return *this;
}

TextStream &TextStream::operator<<(double val) {
    loia::Array<char, loia::kMaxFloatChars> buf{};

    // emulate std::stringstream default behavior
    constexpr int precision = 6;
    const auto written =
        round_trip_doubles_ ? loia::to_chars(buf.span(), val) : loia::to_chars(buf.span(), val, loia::FloatFormat::General, precision);
    IF_ASSERT_FAILED(written.has_value()) { return *this; }
    write(written->data(), written->size());

    return *this;
}

TextStream &TextStream::operator<<(const loia::i64 val) {
    // ceil(log_10(2^63)) = 20 (+ sign)
    loia::Array<char, 21> buf{};
    const auto written = loia::to_chars(buf.span(), val);
    IF_ASSERT_FAILED(written.has_value()) { return *this; }

    write(written->data(), written->size());

    return *this;
}

TextStream &TextStream::operator<<(const loia::u64 val) {
    // ceil(log_10(2^64)) = 20
    loia::Array<char, 20> buf{};
    const auto written = loia::to_chars(buf.span(), val);
    IF_ASSERT_FAILED(written.has_value()) { return *this; }

    write(written->data(), written->size());

    return *this;
}

TextStream &TextStream::operator<<(const char *s) { return operator<<(loia::StrView{s}); }

TextStream &TextStream::operator<<(const loia::StrView str) {
    write(str.data(), str.size());
    return *this;
}

TextStream &TextStream::operator<<(loia::Span<const loia::u8> b) {
    write(reinterpret_cast<const char *>(b.data()), b.size());
    return *this;
}

void TextStream::write(const char *ch, loia::usize len) {
    if (failed_) [[unlikely]]
        return;
    if (len == 0) return;
    if (!device_ || !device_->is_open()) {
        failed_ = true;
        buf_.clear();
        return;
    }

    if (len < ::textstream_buffersize && buf_.size() < ::textstream_buffersize - len) {
        buf_.append_range(loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(ch), len));
        return;
    }

    while (len > 0) {
        const loia::usize avail = buf_.size() < ::textstream_buffersize ? ::textstream_buffersize - buf_.size() : 0;
        const loia::usize take = avail > 0 ? loia::min(len, avail) : loia::min(len, ::textstream_buffersize);
        buf_.append_range(loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(ch), take));
        ch += take;
        len -= take;
        if (device_ && buf_.size() >= ::textstream_buffersize) {
            flush();
            if (failed_) [[unlikely]]
                return;
        }
    }
}
