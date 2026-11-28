#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace engrave::fs {

struct Error {
    std::error_code code;
    std::string message;
};

template <typename T>
using Result = std::expected<T, Error>;

enum class FileType : std::uint8_t {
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
    std::uint32_t perms = 0;

    constexpr bool exists() const noexcept { return type != FileType::NONE && type != FileType::NOT_FOUND; }

    constexpr bool is_regular_file() const noexcept { return type == FileType::REGULAR; }

    constexpr bool is_directory() const noexcept { return type == FileType::DIRECTORY; }

    constexpr bool is_symlink() const noexcept { return type == FileType::SYMLINK; }

    constexpr bool is_writable_perm() const noexcept { return (perms & 0222u) != 0; }
};

struct DirEntry {
    std::string name;
    std::string path;
    FileType symlink_type = FileType::NONE;
};

enum class OpenMode : std::uint8_t {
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

    static Result<File> open(std::string_view path, OpenMode mode);

    bool is_open() const noexcept { return handle_ != nullptr; }

    explicit operator bool() const noexcept { return is_open(); }

    // Returns bytes read (0 on EOF); fails on I/O error.
    Result<std::size_t> read(std::span<std::byte> buffer);
    Result<void> write_all(std::span<const std::byte> data);
    Result<void> seek(std::uint64_t offset);
    Result<std::uint64_t> tell() const;
    Result<void> flush();
    Result<void> close();

private:
    explicit File(std::FILE *handle) noexcept : handle_(handle) {}

    std::FILE *handle_ = nullptr;
};

bool is_valid_utf8(std::string_view text) noexcept;

#ifdef _WIN32
// Strict UTF-8 <-> UTF-16 conversions rejecting embedded NUL and unpaired surrogates.
Result<std::wstring> to_wide(std::string_view utf8);
Result<std::string> from_wide(std::wstring_view wide);
// Converts UTF-8 to a Win32-ready wide path ('\' separators, normalizing and applying the
// '\\?\' / '\\?\UNC\' extended-length prefix for paths >= 248 UTF-16 code units, while
// preserving explicitly supplied '\\?\' and '\\.\' device paths).
Result<std::wstring> to_native_wide(std::string_view utf8);
#endif

// Pure lexical UTF-8 path operations (outputs use '/' generic separators).
std::string to_generic(std::string_view path);
bool is_absolute(std::string_view path) noexcept;
bool has_root_name(std::string_view path) noexcept;
bool has_root_directory(std::string_view path) noexcept;

std::string join(std::string_view base, std::string_view child);
std::string join(std::string_view a, std::string_view b, std::string_view c);

// Zero-allocation lexical slices (root fixpoint on parent_path; empty filename on trailing separator).
std::string_view parent_path(std::string_view path) noexcept;
std::string_view filename(std::string_view path) noexcept;
std::string_view extension(std::string_view path) noexcept;
std::string_view stem(std::string_view path) noexcept;

// Collapses '.' / '..' / duplicate separators and strips trailing '/' except root.
std::string lexically_normal(std::string_view path);
std::string lexically_relative(std::string_view path, std::string_view base);

// Component-wise comparison (ASCII case-insensitive on Windows, exact on POSIX).
bool path_equal(std::string_view lhs, std::string_view rhs) noexcept;
bool is_path_prefix(std::string_view prefix, std::string_view path) noexcept;

// Path resolution (all returned paths are UTF-8 with '/' separators).
Result<std::string> current_path();
Result<std::string> temp_directory_path();
Result<std::string> absolute(std::string_view path);
Result<std::string> canonical(std::string_view path);
Result<std::string> weakly_canonical(std::string_view path);
Result<std::string> relative(std::string_view path, std::string_view base);

// Metadata queries. Missing paths return FileStatus{FileType::NOT_FOUND, 0}.
// On POSIX, traversing a non-directory component returns Error with std::errc::not_a_directory;
// on Windows, Win32 reports ERROR_PATH_NOT_FOUND so such paths return FileType::NOT_FOUND.
Result<FileStatus> status(std::string_view path);
Result<FileStatus> symlink_status(std::string_view path);

bool exists(std::string_view path) noexcept;
bool is_regular_file(std::string_view path) noexcept;
bool is_directory(std::string_view path) noexcept;
bool is_symlink(std::string_view path) noexcept;

Result<std::uint64_t> file_size(std::string_view path);
Result<std::uint64_t> available_space(std::string_view path);
Result<std::int64_t> last_write_time_sec(std::string_view path);
Result<std::string> read_symlink(std::string_view path);
Result<bool> is_empty_directory(std::string_view path);
Result<std::vector<DirEntry>> list_directory(std::string_view path);

// Filesystem mutations.
// create_directory returns true if newly created, false if already an existing directory.
Result<bool> create_directory(std::string_view path);
Result<bool> create_directories(std::string_view path);
Result<void> create_symlink(std::string_view target, std::string_view link_path, bool target_is_directory = false);
// remove returns false (not an error) if path did not exist.
// On Windows, read-only attributes are not cleared automatically (call set_read_only(path, false) first if needed).
Result<bool> remove(std::string_view path);
// remove_all never follows symlinks (even with a trailing separator); returns removed entry count (0 if missing).
// On Windows, read-only attributes are not cleared automatically.
Result<std::uint64_t> remove_all(std::string_view path);
Result<void> rename(std::string_view from, std::string_view to);
Result<void> copy_file(std::string_view from, std::string_view to, bool overwrite = false);
Result<void> resize_file(std::string_view path, std::uint64_t size);
Result<void> set_read_only(std::string_view path, bool read_only);
Result<void> set_permissions_all(std::string_view path);

// Whole-file binary I/O helpers.
Result<std::string> read_file_string(std::string_view path, std::optional<std::uint64_t> max_bytes = std::nullopt);
Result<std::vector<std::byte>> read_file_bytes(std::string_view path, std::optional<std::uint64_t> max_bytes = std::nullopt);
Result<void> write_file_bytes(std::string_view path, std::span<const std::byte> data);
Result<void> write_file_string(std::string_view path, std::string_view data);

} // namespace engrave::fs
