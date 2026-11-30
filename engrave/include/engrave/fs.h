#pragma once

#include <cstdio>
#include <system_error>

#include <base/expected.h>
#include <base/optional.h>
#include <base/span.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/vec.h>

namespace engrave::fs {

struct Error {
    std::error_code code;
    base::String message;
};

template <typename T>
using Result = base::Expected<T, Error>;

enum class FileType : base::u8 {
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
    base::u32 perms = 0;

    constexpr bool exists() const noexcept { return type != FileType::NONE && type != FileType::NOT_FOUND; }

    constexpr bool is_regular_file() const noexcept { return type == FileType::REGULAR; }

    constexpr bool is_directory() const noexcept { return type == FileType::DIRECTORY; }

    constexpr bool is_symlink() const noexcept { return type == FileType::SYMLINK; }

    constexpr bool is_writable_perm() const noexcept { return (perms & 0222u) != 0; }
};

struct DirEntry {
    base::String name;
    base::String path;
    FileType symlink_type = FileType::NONE;
};

enum class OpenMode : base::u8 {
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

    static Result<File> open(base::StrView path, OpenMode mode);

    bool is_open() const noexcept { return handle_ != nullptr; }

    explicit operator bool() const noexcept { return is_open(); }

    // Returns bytes read (0 on EOF); fails on I/O error.
    Result<base::usize> read(base::Span<base::u8> buffer);
    Result<void> write_all(base::Span<const base::u8> data);
    Result<void> seek(base::u64 offset);
    Result<base::u64> tell() const;
    Result<void> flush();
    Result<void> close();

private:
    explicit File(std::FILE *handle) noexcept : handle_(handle) {}

    std::FILE *handle_ = nullptr;
};

bool is_valid_utf8(base::StrView text) noexcept;

// Pure lexical UTF-8 path operations (outputs use '/' generic separators).
base::String to_generic(base::StrView path);
bool is_absolute(base::StrView path) noexcept;
bool has_root_name(base::StrView path) noexcept;
bool has_root_directory(base::StrView path) noexcept;

base::String join(base::StrView base, base::StrView child);
base::String join(base::StrView a, base::StrView b, base::StrView c);

// Zero-allocation lexical slices (root fixpoint on parent_path; empty filename on trailing separator).
base::StrView parent_path(base::StrView path) noexcept;
base::StrView filename(base::StrView path) noexcept;
base::StrView extension(base::StrView path) noexcept;
base::StrView stem(base::StrView path) noexcept;

// Collapses '.' / '..' / duplicate separators and strips trailing '/' except root.
base::String lexically_normal(base::StrView path);
base::String lexically_relative(base::StrView path, base::StrView base);

// Component-wise comparison (ASCII case-insensitive on Windows, exact on POSIX).
bool path_equal(base::StrView lhs, base::StrView rhs) noexcept;
bool is_path_prefix(base::StrView prefix, base::StrView path) noexcept;

// Path resolution (all returned paths are UTF-8 with '/' separators).
Result<base::String> current_path();
Result<base::String> temp_directory_path();
Result<base::String> absolute(base::StrView path);
Result<base::String> canonical(base::StrView path);
Result<base::String> weakly_canonical(base::StrView path);
Result<base::String> relative(base::StrView path, base::StrView base);

// Metadata queries. Missing paths return FileStatus{FileType::NOT_FOUND, 0}.
// On POSIX, traversing a non-directory component returns Error with std::errc::not_a_directory;
// on Windows, Win32 reports ERROR_PATH_NOT_FOUND so such paths return FileType::NOT_FOUND.
Result<FileStatus> status(base::StrView path);
Result<FileStatus> symlink_status(base::StrView path);

bool exists(base::StrView path) noexcept;
bool is_regular_file(base::StrView path) noexcept;
bool is_directory(base::StrView path) noexcept;
bool is_symlink(base::StrView path) noexcept;

Result<base::u64> file_size(base::StrView path);
Result<base::u64> available_space(base::StrView path);
Result<base::i64> last_write_time_sec(base::StrView path);
Result<base::String> read_symlink(base::StrView path);
Result<bool> is_empty_directory(base::StrView path);
Result<base::Vec<DirEntry>> list_directory(base::StrView path);

// Filesystem mutations.
// create_directory returns true if newly created, false if already an existing directory.
Result<bool> create_directory(base::StrView path);
Result<bool> create_directories(base::StrView path);
Result<void> create_symlink(base::StrView target, base::StrView link_path, bool target_is_directory = false);
// remove returns false (not an error) if path did not exist.
// On Windows, read-only attributes are not cleared automatically (call set_read_only(path, false) first if needed).
Result<bool> remove(base::StrView path);
// remove_all never follows symlinks (even with a trailing separator); returns removed entry count (0 if missing).
// On Windows, read-only attributes are not cleared automatically.
Result<base::u64> remove_all(base::StrView path);
Result<void> rename(base::StrView from, base::StrView to);
Result<void> copy_file(base::StrView from, base::StrView to, bool overwrite = false);
Result<void> resize_file(base::StrView path, base::u64 size);
Result<void> set_read_only(base::StrView path, bool read_only);
Result<void> set_permissions_all(base::StrView path);

// Whole-file binary I/O helpers.
Result<base::String> read_file_string(base::StrView path, base::Optional<base::u64> max_bytes = base::nullopt);
Result<base::Vec<base::u8>> read_file_bytes(base::StrView path, base::Optional<base::u64> max_bytes = base::nullopt);
Result<void> write_file_bytes(base::StrView path, base::Span<const base::u8> data);
Result<void> write_file_string(base::StrView path, base::StrView data);

} // namespace engrave::fs
