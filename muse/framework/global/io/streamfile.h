// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/algo.h>
#include <loia/io_error.h>
#include <loia/limits.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/unique_fn.h>
#include <loia/utility.h>

#include "iodevice.h"
#include <engrave/fs.h>

namespace muse::io {
struct StreamingFileDevice final : IODevice {
    inline explicit StreamingFileDevice(loia::StrView path, loia::Optional<loia::u64> max_bytes = {},
                                        loia::Optional<loia::u64> max_write_bytes = {}, loia::UniqueFn<bool() const> cancelled = {})
        : path_(path), max_bytes_(max_bytes), max_write_bytes_(max_write_bytes), cancelled_(loia::move(cancelled)) {}

    inline ~StreamingFileDevice() override { close(); }

    inline bool limit_exceeded() const { return limit_exceeded_; }

protected:
    inline bool do_open(OpenMode mode) override {
        if (mode != WRITE_ONLY) {
            set_error(static_cast<int>(loia::IoErrorCode::Io), "audio output is write-only");
            return false;
        }

        auto opened = engrave::fs::File::open(path_, engrave::fs::OpenMode::WriteTruncate);
        if (!opened) {
            set_error(static_cast<int>(loia::IoErrorCode::Io), "cannot open audio output for writing");
            return false;
        }
        file_ = loia::move(*opened);

        size_ = 0;
        stream_pos_ = 0;
        written_ = 0;
        limit_exceeded_ = false;
        return true;
    }

    inline void do_close() override {
        if (file_.is_open()) {
            if (auto closed = file_.close(); !closed) {
                set_error(static_cast<int>(loia::IoErrorCode::Io), "cannot finalize audio output");
            }
        }
    }

    inline loia::usize data_size() const override { return size_; }

    inline const loia::u8 *raw_data() const override { return nullptr; }

    inline bool resize_data(loia::usize size) override {
        if (limit_exceeded_ || (max_bytes_ && size > *max_bytes_)) {
            limit_exceeded_ = true;
            return false;
        }
        if (size > static_cast<loia::usize>(loia::max_value<loia::i64>())) return false;
        size_ = loia::max(size_, size);
        return true;
    }

    inline loia::usize write_data(const loia::u8 *data, loia::usize len) override {
        if (cancelled_ && cancelled_()) return 0;
        // IODevice can overwrite already allocated space without resizeData.
        // Check both limits before touching the file, including final header
        // rewrites and writes after a previously rejected operation.
        if (limit_exceeded_ || (max_bytes_ && (pos() > *max_bytes_ || len > *max_bytes_ - pos())) ||
            (max_write_bytes_ && (written_ > *max_write_bytes_ || len > *max_write_bytes_ - written_))) {
            limit_exceeded_ = true;
            return 0;
        }
        if (!file_.is_open()) {
            set_error(static_cast<int>(loia::IoErrorCode::Io), "invalid stream write");
            return 0;
        }

        // Only seek for non-sequential writes (such as WAV/FLAC header patches)
        // so sequential writes avoid redundant seek syscalls.
        if (stream_pos_ != pos()) {
            if (auto sought = file_.seek(static_cast<loia::u64>(pos())); !sought) {
                set_error(static_cast<int>(loia::IoErrorCode::Io), "cannot seek output");
                return 0;
            }
        }

        // Bound each file write, including writes issued inside codec flushes.
        for (loia::usize offset = 0; offset < len;) {
            if (offset && cancelled_ && cancelled_()) return 0;
            const loia::usize count = loia::min<loia::usize>(4096, len - offset);
            const loia::Span<const loia::u8> slice(data + offset, count);
            if (auto wrote = file_.write_all(slice); !wrote) {
                set_error(static_cast<int>(loia::IoErrorCode::Io), "cannot write output");
                return 0;
            }
            offset += count;
        }

        stream_pos_ = pos() + len;
        written_ = len > loia::max_value<loia::u64>() - written_ ? loia::max_value<loia::u64>() : written_ + len;
        return len;
    }

private:
    loia::String path_;
    engrave::fs::File file_;
    loia::usize size_ = 0;
    loia::usize stream_pos_ = 0;
    loia::Optional<loia::u64> max_bytes_;
    loia::Optional<loia::u64> max_write_bytes_;
    loia::u64 written_ = 0;
    bool limit_exceeded_ = false;
    loia::UniqueFn<bool() const> cancelled_;
};
} // namespace muse::io
