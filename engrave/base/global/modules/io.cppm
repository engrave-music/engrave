// SPDX-License-Identifier: GPL-3.0-only
export module engrave.base:io;

import :base;
import engrave.fs;
import loia;

// === iodevice ===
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

export namespace engrave::base::io {
struct IODevice {

    enum OpenMode { UNKNOWN, READ_ONLY, WRITE_ONLY, READ_WRITE, APPEND };

    bool open(OpenMode m = READ_ONLY);
    void close();

    bool is_open() const;
    OpenMode open_mode() const;
    bool is_readable() const;
    bool is_writeable() const;

    loia::usize size() const;
    loia::usize pos() const;

    bool seek(loia::usize pos);

    loia::usize read(loia::u8 *data, loia::usize len);
    loia::Vec<loia::u8> read(loia::usize count);
    loia::Vec<loia::u8> read_all();

    const loia::u8 *read_data();

    loia::usize write(const loia::u8 *data, loia::usize len);
    loia::usize write(loia::Span<const loia::u8> ba);

    bool has_error() const;
    int error() const;
    const loia::String &error_string() const;

protected:

    // The concrete owner supplies its type once. Dispatch always uses the current
    // device address, including after a Buffer has been moved.
    template <typename Device>
    inline explicit IODevice(Device *) : ops_(&operations<Device>) {}

    IODevice(const IODevice &) = default;
    IODevice(IODevice &&) = default;
    IODevice &operator=(const IODevice &) = default;
    IODevice &operator=(IODevice &&) = default;
    ~IODevice() = default;

    inline void do_close() {}

    loia::Vec<loia::u8> do_read_all();

    bool is_open_mode_readable() const;
    bool is_open_mode_writeable() const;

    void set_error(int error, loia::StrView error_string);

private:

    struct Ops {
        bool (*open)(IODevice &, OpenMode);
        void (*close)(IODevice &);
        loia::Vec<loia::u8> (*read_all)(IODevice &);
        loia::usize (*size)(const IODevice &);
        const loia::u8 *(*data)(const IODevice &);
        bool (*resize)(IODevice &, loia::usize);
        loia::usize (*write)(IODevice &, const loia::u8 *, loia::usize);
    };

    template <typename Device>
    static constexpr Ops operations{
        [](IODevice &d, OpenMode mode) { return static_cast<Device &>(d).do_open(mode); },
        [](IODevice &d) { static_cast<Device &>(d).do_close(); },
        [](IODevice &d) { return static_cast<Device &>(d).do_read_all(); },
        [](const IODevice &d) { return static_cast<const Device &>(d).data_size(); },
        [](const IODevice &d) { return static_cast<const Device &>(d).raw_data(); },
        [](IODevice &d, loia::usize size) { return static_cast<Device &>(d).resize_data(size); },
        [](IODevice &d, const loia::u8 *data, loia::usize len) { return static_cast<Device &>(d).write_data(data, len); },
    };

    const Ops *ops_;
    const loia::u8 *cdata_offsetted() const;

    OpenMode mode_ = OpenMode::UNKNOWN;
    loia::usize pos_ = 0;

    int error_ = 0;
    loia::String error_string_;
};
} // namespace engrave::base::io

// === buffer ===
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

export namespace engrave::base::io {
struct Buffer final : IODevice {
    enum struct Limit : loia::u8 { WORKING, OUTPUT, ARCHIVE_ENTRY };

    static Buffer opened(OpenMode, loia::Vec<loia::u8> * = nullptr);
    static Buffer opened(OpenMode, loia::Vec<loia::u8> &&);

    Buffer();
    Buffer(loia::usize size);
    Buffer(const loia::u8 *data, loia::usize size);
    Buffer(loia::Vec<loia::u8> *ba, Limit limit = Limit::WORKING);
    Buffer(loia::Vec<loia::u8> &&ba);

    const loia::Vec<loia::u8> &data() const;

private:
    friend struct IODevice;
    bool do_open(OpenMode m);
    loia::Vec<loia::u8> do_read_all();
    loia::usize data_size() const;
    const loia::u8 *raw_data() const;
    bool resize_data(loia::usize size);
    loia::usize write_data(const loia::u8 *data, loia::usize len);

    inline loia::Vec<loia::u8> &storage() { return ref_ ? *ref_ : ba_; }

    Limit limit_ = Limit::WORKING;
    loia::Vec<loia::u8> *ref_ = nullptr;
    loia::Vec<loia::u8> ba_;
};
} // namespace engrave::base::io

// === byteview ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::io {
// A synchronous reader over caller-owned bytes. The span must outlive the
// device and every consumer. Writes are rejected; no mutable alias is exposed.
struct ByteView final : IODevice {
    inline explicit ByteView(loia::Span<const loia::u8> bytes) : IODevice(this), bytes_(bytes) {}

private:
    friend struct IODevice;

    inline bool do_open(OpenMode mode) { return mode == READ_ONLY; }

    inline loia::usize data_size() const { return bytes_.size(); }

    inline const loia::u8 *raw_data() const { return bytes_.data(); }

    inline bool resize_data(loia::usize) { return false; }

    inline loia::usize write_data(const loia::u8 *, loia::usize) { return 0; }

    loia::Span<const loia::u8> bytes_;
};
} // namespace engrave::base::io

// === streamfile ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::io {
struct StreamingFileDevice final : IODevice {
    inline explicit StreamingFileDevice(loia::StrView path, loia::Optional<loia::u64> max_bytes = {},
                                        loia::Optional<loia::u64> max_write_bytes = {}, loia::UniqueFn<bool() const> cancelled = {})
        : IODevice(this), path_(path), max_bytes_(max_bytes), max_write_bytes_(max_write_bytes), cancelled_(loia::move(cancelled)) {}

    inline ~StreamingFileDevice() { close(); }

    inline bool limit_exceeded() const { return limit_exceeded_; }

private:
    friend struct IODevice;

    inline bool do_open(OpenMode mode) {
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

    inline void do_close() {
        if (file_.is_open()) {
            if (auto closed = file_.close(); !closed) {
                set_error(static_cast<int>(loia::IoErrorCode::Io), "cannot finalize audio output");
            }
        }
    }

    inline loia::usize data_size() const { return size_; }

    inline const loia::u8 *raw_data() const { return nullptr; }

    inline bool resize_data(loia::usize size) {
        if (limit_exceeded_ || (max_bytes_ && size > *max_bytes_)) {
            limit_exceeded_ = true;
            return false;
        }
        if (size > static_cast<loia::usize>(loia::max_value<loia::i64>())) return false;
        size_ = loia::max(size_, size);
        return true;
    }

    inline loia::usize write_data(const loia::u8 *data, loia::usize len) {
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
} // namespace engrave::base::io

// === writebudget ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::io {

// Scoped to one owner-thread capture. The working counter is cumulative and
// deliberately conservative; a stopped budget never invokes a callback again.
// `stage` and `stage_units` report where a staged writer (the 4.70 export) is,
// for the cancellation callback; they never change what is written.
struct WriteBudget {
    enum struct Failure { NONE, LIMIT, CANCELLED };
    enum struct Stage : loia::u8 { NONE, CONVERTING, SERIALIZING };
    loia::Optional<loia::u64> output;
    loia::Optional<loia::u64> working;
    loia::Optional<loia::u64> archive_entry;
    loia::u64 archive_written = 0;
    loia::Optional<loia::FnRef<bool() const>> cancelled = loia::nullopt;
    loia::u64 charged = 0;
    Failure failure = Failure::NONE;
    Stage stage = Stage::NONE;
    loia::u64 stage_units = 0; // work units completed in `stage`

    inline bool ok() const noexcept { return failure == Failure::NONE; }

    inline bool failed() const noexcept { return failure != Failure::NONE; }

    inline void fail(Failure reason) noexcept {
        if (failure == Failure::NONE && reason != Failure::NONE) {
            failure = reason;
        }
    }

    inline bool poll() {
        if (failure != Failure::NONE) return false;
        if (cancelled && (*cancelled)()) failure = Failure::CANCELLED;
        return failure == Failure::NONE;
    }

    inline bool charge(loia::u64 bytes) {
        if (!poll()) return false;
        if (working && (charged > *working || bytes > *working - charged)) {
            failure = Failure::LIMIT;
            return false;
        }
        if (working) charged += bytes;
        return true;
    }

    inline bool output_size(loia::u64 bytes) {
        if (!poll()) return false;
        if (output && bytes > *output) {
            failure = Failure::LIMIT;
            return false;
        }
        return true;
    }

    inline bool entry_size(loia::u64 bytes) {
        if (archive_entry && (bytes > *archive_entry || (output && (archive_written > *output || bytes > *output - archive_written)))) {
            if (failure == Failure::NONE) failure = Failure::LIMIT;
            return false;
        }
        return failure == Failure::NONE;
    }
};

inline thread_local WriteBudget *active_write_budget = nullptr;

struct WriteBudgetScope {
    inline explicit WriteBudgetScope(WriteBudget &budget) : previous(active_write_budget) { active_write_budget = &budget; }

    inline ~WriteBudgetScope() { active_write_budget = previous; }

    WriteBudgetScope(const WriteBudgetScope &) = delete;
    WriteBudgetScope &operator=(const WriteBudgetScope &) = delete;
    WriteBudget *previous;
};

// Enters `stage` on the active budget, counting from zero, and restores the
// enclosing stage on exit. A no-op without an active budget.
struct WriteStageScope {
    inline explicit WriteStageScope(WriteBudget::Stage stage) : budget(active_write_budget) {
        if (!budget) return;
        saved_stage = budget->stage;
        saved_units = budget->stage_units;
        budget->stage = stage;
        budget->stage_units = 0;
    }

    inline ~WriteStageScope() {
        if (!budget) return;
        budget->stage = saved_stage;
        budget->stage_units = saved_units;
    }

    WriteStageScope(const WriteStageScope &) = delete;
    WriteStageScope &operator=(const WriteStageScope &) = delete;
    WriteBudget *budget;
    WriteBudget::Stage saved_stage = WriteBudget::Stage::NONE;
    loia::u64 saved_units = 0;
};

// Counts one unit of work in the active budget's current stage, if any.
inline void count_write_stage_unit() noexcept {
    if (auto *budget = active_write_budget; budget && budget->stage != WriteBudget::Stage::NONE) ++budget->stage_units;
}

} // namespace engrave::base::io

// === resource_filesystem ===
export namespace engrave::base::io {
// Native filesystem with virtual ":/..." resource-root resolution. Paths under
// the resource root are read-only.
struct NativeFileSystem {
    explicit NativeFileSystem(loia::StrView resource_root);
    ~NativeFileSystem();

    bool exists(loia::StrView path) const noexcept;
    loia::IoResult<loia::Vec<loia::u8>> read_file(loia::StrView file_path) const;
    loia::IoResult<void> write_file(loia::StrView file_path, loia::Span<const loia::u8> data) const;
    loia::IoResult<void> make_path(loia::StrView path) const;
    loia::IoResult<void> remove(loia::StrView path) const;
    loia::IoResult<loia::Vec<loia::String>> scan_files(loia::StrView root_dir) const;

private:
    struct Target {
        loia::String path;
        loia::String virtual_rel;
        bool valid = false;
        bool resource = false; // read-only: a ":/" path or resolves inside the resource root
        bool virtual_path = false;
    };

    Target resolve(loia::StrView path) const noexcept;
    bool is_inside_resource_root(loia::StrView path) const noexcept;
    bool is_protected_path(loia::StrView path) const noexcept;
    bool is_resource_ancestor(loia::StrView path) const noexcept;

    loia::String resource_root_;
    bool has_resource_root_ = false;
};

NativeFileSystem *file_system();
void set_file_system(NativeFileSystem *file_system);
} // namespace engrave::base::io
