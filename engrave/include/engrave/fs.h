#pragma once

#include <cstdio>
#include <system_error>

#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace engrave::fs {

struct Error {
    std::error_code code;
    loia::String message;
};

template <typename T>
using Result = loia::Expected<T, Error>;

enum struct FileType : loia::u8 {
    NONE,
    NOT_FOUND,
    REGULAR,
    DIRECTORY,
    SYMLINK,
    OTHER,
};

struct FileStatus {
    FileType type = FileType::NONE;
    // POSIX mode bits (st_mode & 0777u); synthetic 0444/0666 (or 0555/0777 for dirs) on Windows.
    loia::u32 perms = 0;

    constexpr bool exists() const noexcept { return type != FileType::NONE && type != FileType::NOT_FOUND; }

    constexpr bool is_regular_file() const noexcept { return type == FileType::REGULAR; }

    constexpr bool is_directory() const noexcept { return type == FileType::DIRECTORY; }

    constexpr bool is_symlink() const noexcept { return type == FileType::SYMLINK; }

    constexpr bool is_writable_perm() const noexcept { return (perms & 0222u) != 0; }
};

struct DirEntry {
    loia::String name;
    loia::String path;
    FileType symlink_type = FileType::NONE;
};

enum struct OpenMode : loia::u8 {
    READ,
    WRITE_TRUNCATE,
    WRITE_APPEND,
};

struct File {
    File() noexcept = default;
    ~File() noexcept;
    File(File &&other) noexcept;
    File &operator=(File &&other) noexcept;
    File(const File &) = delete;
    File &operator=(const File &) = delete;

    static Result<File> open(loia::StrView path, OpenMode mode);

    bool is_open() const noexcept { return handle_ != nullptr; }

    explicit operator bool() const noexcept { return is_open(); }

    // Returns bytes read (0 on EOF); fails on I/O error.
    Result<loia::usize> read(loia::Span<loia::u8> buffer);
    Result<void> write_all(loia::Span<const loia::u8> data);
    Result<void> seek(loia::u64 offset);
    Result<loia::u64> tell() const;
    Result<void> flush();
    Result<void> close();

private:
    explicit File(std::FILE *handle) noexcept : handle_(handle) {}

    std::FILE *handle_ = nullptr;
};

bool is_valid_utf8(loia::StrView text) noexcept;

// Pure lexical UTF-8 path operations (outputs use '/' generic separators).
loia::String to_generic(loia::StrView path);
bool is_absolute(loia::StrView path) noexcept;
bool has_root_name(loia::StrView path) noexcept;
bool has_root_directory(loia::StrView path) noexcept;

loia::String join(loia::StrView base, loia::StrView child);
loia::String join(loia::StrView a, loia::StrView b, loia::StrView c);

// Zero-allocation lexical slices (root fixpoint on parent_path; empty filename on trailing separator).
loia::StrView parent_path(loia::StrView path) noexcept;
loia::StrView filename(loia::StrView path) noexcept;
loia::StrView extension(loia::StrView path) noexcept;
loia::StrView stem(loia::StrView path) noexcept;

// Collapses '.' / '..' / duplicate separators and strips trailing '/' except root.
loia::String lexically_normal(loia::StrView path);
loia::String lexically_relative(loia::StrView path, loia::StrView base);

// Component-wise comparison (ASCII case-insensitive on Windows, exact on POSIX).
bool path_equal(loia::StrView lhs, loia::StrView rhs) noexcept;
bool is_path_prefix(loia::StrView prefix, loia::StrView path) noexcept;

// Path resolution (all returned paths are UTF-8 with '/' separators).
Result<loia::String> current_path();
Result<loia::String> temp_directory_path();
Result<loia::String> absolute(loia::StrView path);
Result<loia::String> canonical(loia::StrView path);
Result<loia::String> weakly_canonical(loia::StrView path);
Result<loia::String> relative(loia::StrView path, loia::StrView base);

// Metadata queries. Missing paths return FileStatus{FileType::NOT_FOUND, 0}.
// On POSIX, traversing a non-directory component returns Error with std::errc::not_a_directory;
// on Windows, Win32 reports ERROR_PATH_NOT_FOUND so such paths return FileType::NOT_FOUND.
Result<FileStatus> status(loia::StrView path);
Result<FileStatus> symlink_status(loia::StrView path);

bool exists(loia::StrView path) noexcept;
bool is_regular_file(loia::StrView path) noexcept;
bool is_directory(loia::StrView path) noexcept;
bool is_symlink(loia::StrView path) noexcept;

Result<loia::u64> file_size(loia::StrView path);
Result<loia::u64> available_space(loia::StrView path);
Result<loia::i64> last_write_time_sec(loia::StrView path);
Result<loia::String> read_symlink(loia::StrView path);
Result<bool> is_empty_directory(loia::StrView path);
Result<loia::Vec<DirEntry>> list_directory(loia::StrView path);

// Filesystem mutations.
// create_directory returns true if newly created, false if already an existing directory.
Result<bool> create_directory(loia::StrView path);
Result<bool> create_directories(loia::StrView path);
Result<void> create_symlink(loia::StrView target, loia::StrView link_path, bool target_is_directory = false);
// remove returns false (not an error) if path did not exist.
// On Windows, read-only attributes are not cleared automatically (call set_read_only(path, false) first if needed).
Result<bool> remove(loia::StrView path);
// remove_all never follows symlinks (even with a trailing separator); returns removed entry count (0 if missing).
// On Windows, read-only attributes are not cleared automatically.
Result<loia::u64> remove_all(loia::StrView path);
Result<void> rename(loia::StrView from, loia::StrView to);
Result<void> copy_file(loia::StrView from, loia::StrView to, bool overwrite = false);
Result<void> resize_file(loia::StrView path, loia::u64 size);
Result<void> set_read_only(loia::StrView path, bool read_only);
Result<void> set_permissions_all(loia::StrView path);

// Whole-file binary I/O helpers.
Result<loia::String> read_file_string(loia::StrView path, loia::Optional<loia::u64> max_bytes = loia::nullopt);
Result<loia::Vec<loia::u8>> read_file_bytes(loia::StrView path, loia::Optional<loia::u64> max_bytes = loia::nullopt);
Result<void> write_file_bytes(loia::StrView path, loia::Span<const loia::u8> data);
Result<void> write_file_string(loia::StrView path, loia::StrView data);

} // namespace engrave::fs
