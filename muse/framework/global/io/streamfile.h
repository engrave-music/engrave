// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>

#include <base/algo.h>
#include <base/utility.h>

#include "global/unique_fn.h"
#include "iodevice.h"
#include "ioretcodes.h"
#include <engrave/fs.h>

namespace muse::io {
struct StreamingFileDevice final : IODevice {
    explicit StreamingFileDevice(std::string path, std::optional<std::uint64_t> max_bytes = {},
                                 std::optional<std::uint64_t> max_write_bytes = {}, muse::UniqueFn<bool() const> cancelled = {})
        : path_(base::move(path)), max_bytes_(max_bytes), max_write_bytes_(max_write_bytes), cancelled_(base::move(cancelled)) {}

    ~StreamingFileDevice() override { close(); }

    bool limit_exceeded() const { return limit_exceeded_; }

protected:
    bool do_open(OpenMode mode) override {
        if (mode != WRITE_ONLY) {
            set_error(static_cast<int>(io::Err::FS_WRITE_ERROR), "audio output is write-only");
            return false;
        }

        auto opened = engrave::fs::File::open(path_, engrave::fs::OpenMode::WRITE_TRUNCATE);
        if (!opened) {
            set_error(static_cast<int>(io::Err::FS_WRITE_ERROR), "cannot open audio output for writing");
            return false;
        }
        file_ = base::move(*opened);

        size_ = 0;
        stream_pos_ = 0;
        written_ = 0;
        limit_exceeded_ = false;
        return true;
    }

    void do_close() override {
        if (file_.is_open()) {
            if (auto closed = file_.close(); !closed) {
                set_error(static_cast<int>(io::Err::FS_WRITE_ERROR), "cannot finalize audio output");
            }
        }
    }

    size_t data_size() const override { return size_; }

    const uint8_t *raw_data() const override { return nullptr; }

    bool resize_data(size_t size) override {
        if (limit_exceeded_ || (max_bytes_ && size > *max_bytes_)) {
            limit_exceeded_ = true;
            return false;
        }
        if (size > static_cast<size_t>(std::numeric_limits<std::int64_t>::max())) return false;
        size_ = base::max(size_, size);
        return true;
    }

    size_t write_data(const uint8_t *data, size_t len) override {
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
            set_error(static_cast<int>(io::Err::FS_WRITE_ERROR), "invalid stream write");
            return 0;
        }

        // Only seek for non-sequential writes (such as WAV/FLAC header patches)
        // so sequential writes stay buffered in stdio.
        if (stream_pos_ != pos()) {
            if (auto sought = file_.seek(static_cast<std::uint64_t>(pos())); !sought) {
                set_error(static_cast<int>(io::Err::FS_WRITE_ERROR), "cannot seek output");
                return 0;
            }
        }

        // Bound each file write, including writes issued inside codec flushes.
        for (size_t offset = 0; offset < len;) {
            if (offset && cancelled_ && cancelled_()) return 0;
            const size_t count = base::min<size_t>(4096, len - offset);
            const std::span<const std::byte> slice(reinterpret_cast<const std::byte *>(data + offset), count);
            if (auto wrote = file_.write_all(slice); !wrote) {
                set_error(static_cast<int>(io::Err::FS_WRITE_ERROR), "cannot write output");
                return 0;
            }
            offset += count;
        }

        stream_pos_ = pos() + len;
        written_ = len > std::numeric_limits<std::uint64_t>::max() - written_ ? std::numeric_limits<std::uint64_t>::max() : written_ + len;
        return len;
    }

private:
    std::string path_;
    engrave::fs::File file_;
    size_t size_ = 0;
    size_t stream_pos_ = 0;
    std::optional<std::uint64_t> max_bytes_;
    std::optional<std::uint64_t> max_write_bytes_;
    std::uint64_t written_ = 0;
    bool limit_exceeded_ = false;
    muse::UniqueFn<bool() const> cancelled_;
};
} // namespace muse::io
