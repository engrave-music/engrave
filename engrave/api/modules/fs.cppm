export module engrave.fs;

import loia.core;
import loia.text;
import loia.sys;

export namespace engrave::fs {

using ErrorCode = loia::IoErrorCode;
using Error = loia::IoError;

template <typename T>
using Result = loia::IoResult<T>;

using loia::fs::DirEntry;
using loia::fs::File;
using loia::fs::FileStatus;
using loia::fs::FileType;
using loia::fs::OpenMode;

// Lexical UTF-8 path operations.
using loia::path::extension;
using loia::path::filename;
using loia::path::has_root_directory;
using loia::path::has_root_name;
using loia::path::is_absolute;
using loia::path::is_valid_utf8;
using loia::path::join;
using loia::path::lexically_normal;
using loia::path::lexically_relative;
using loia::path::parent;
using loia::path::stem;
using loia::path::to_generic;

inline loia::StrView parent_path(loia::StrView path) noexcept { return loia::path::parent(path); }

inline bool path_equal(loia::StrView lhs, loia::StrView rhs) noexcept { return loia::path::equal(lhs, rhs); }

inline bool is_path_prefix(loia::StrView prefix, loia::StrView path) noexcept { return loia::path::is_prefix(prefix, path); }

// OS filesystem operations.
using loia::fs::absolute;
using loia::fs::available_space;
using loia::fs::canonical;
using loia::fs::copy_file;
using loia::fs::create_directories;
using loia::fs::create_directory;
using loia::fs::create_symlink;
using loia::fs::current_path;
using loia::fs::exists;
using loia::fs::file_size;
using loia::fs::is_directory;
using loia::fs::is_empty_directory;
using loia::fs::is_regular_file;
using loia::fs::is_symlink;
using loia::fs::last_write_time_sec;
using loia::fs::list_directory;
using loia::fs::read_file_bytes;
using loia::fs::read_file_string;
using loia::fs::read_symlink;
using loia::fs::relative;
using loia::fs::remove;
using loia::fs::remove_all;
using loia::fs::rename;
using loia::fs::resize_file;
using loia::fs::set_permissions_all;
using loia::fs::set_read_only;
using loia::fs::status;
using loia::fs::symlink_status;
using loia::fs::temp_directory_path;
using loia::fs::weakly_canonical;
using loia::fs::write_file_atomic;
using loia::fs::write_file_bytes;
using loia::fs::write_file_string;

#if defined(_WIN32)
using loia::fs::from_wide;
using loia::fs::from_wide_z;
using loia::fs::to_native_wide;
using loia::fs::to_wide;
using loia::fs::WideString;
#endif

} // namespace engrave::fs
