#include "resource_filesystem.h"

#include <new>

#include <loia/algo.h>
#include <loia/fmt.h>
#include <loia/fs.h>
#include <loia/path.h>
#include <loia/utility.h>

using namespace muse;
using namespace muse::io;
using muse::io::NativeFileSystem;

namespace {
constexpr loia::u64 k_max_read_file_size = 256ull * 1024ull * 1024ull;

NativeFileSystem *s_file_system = nullptr;

bool has_embedded_nul(loia::StrView value) noexcept { return value.contains('\0'); }

loia::IoError make_error(loia::IoErrorCode code, loia::String message, loia::i32 os_error = 0) {
    return loia::IoError{code, os_error, loia::move(message)};
}

loia::IoError fs_error(const char *operation, loia::StrView path, const loia::IoError &err) {
    loia::String text = loia::format("{}: {}", operation, path);
    if (!err.message.empty()) {
        text += ": ";
        text += err.message;
    }
    return loia::IoError{err.code, err.os_error, loia::move(text)};
}

loia::IoError read_only_error(const char *operation, loia::StrView path) {
    return make_error(loia::IoErrorCode::PermissionDenied,
                      loia::format("{}: protected by the read-only resource root: {}", operation, path));
}

loia::StrView strip_trailing_slash(loia::StrView path) noexcept {
    if (!path.empty() && path.back() == '/') {
        return loia::path::parent(path);
    }
    return path;
}

bool is_strict_path_prefix(loia::StrView prefix, loia::StrView path) noexcept {
    return loia::path::is_prefix(prefix, path) && !loia::path::equal(prefix, path);
}

loia::String absolute_normalized(loia::StrView path) noexcept {
    auto abs = loia::fs::absolute(path);
    return loia::path::lexically_normal(abs ? abs->view() : path);
}

loia::String append_name(loia::StrView directory, loia::StrView name) {
    loia::String path(directory);
    while (path.size() > 1 && (path.back() == '/' || path.back() == '\\')) {
        path.pop_back();
    }
    if (path.empty()) {
        path = ".";
    }
    if (path.back() != '/') {
        path.push_back('/');
    }
    path.append(name);
    return path;
}

bool unsafe_virtual_component(loia::StrView component) noexcept {
    if (component.empty()) {
        return false;
    }
#ifdef _WIN32
    // Win32 strips trailing spaces/dots before resolving a component, so ".. " is also "..".
    const auto last = component.find_last_not_of(" .");
    if (!last) {
        return component != ".";
    }
    component = component.substr(0, *last + 1);
#endif
    return component == "..";
}

loia::IoResult<void> scan_directory(loia::StrView directory, loia::StrView output_directory, loia::Vec<loia::String> &output) {
    auto entries = loia::fs::list_directory(directory);
    if (!entries) {
        return loia::Unexpected(fs_error("Failed to list directory", directory, entries.error()));
    }

    for (const auto &entry : *entries) {
        const bool is_link = entry.symlink_type == loia::fs::FileType::Symlink;
        loia::fs::FileType effective_type = entry.symlink_type;
        if (is_link) {
            auto followed = loia::fs::status(entry.path);
            if (!followed || !followed->exists()) {
                continue; // dangling symlink
            }
            effective_type = followed->type;
        }

        if (effective_type == loia::fs::FileType::Directory) {
            if (!is_link) {
                const loia::String next_output = append_name(output_directory, entry.name);
                if (auto sub = scan_directory(entry.path, next_output, output); !sub) {
                    return sub;
                }
            }
        } else if (effective_type == loia::fs::FileType::Regular) {
            output.push_back(append_name(output_directory, entry.name));
        }
    }
    return {};
}

loia::IoResult<void> remove_once_with_retry(loia::StrView path) {
    auto removed = loia::fs::remove(path);
    if (removed.is_ok()) return {};
    if (removed.error().code != loia::IoErrorCode::PermissionDenied) {
        return loia::Unexpected(loia::move(removed.error()));
    }
    // Windows read-only attribute (and some POSIX ACLs) prevent deletion; match upstream retry.
    if (auto perm = loia::fs::set_read_only(path, false); !perm) {
        return loia::Unexpected(loia::move(removed.error()));
    }
    auto retried = loia::fs::remove(path);
    if (!retried.is_ok()) return loia::Unexpected(loia::move(retried.error()));
    return {};
}

loia::IoResult<void> remove_tree(loia::StrView path) {
    auto entries = loia::fs::list_directory(path);
    if (!entries) return loia::Unexpected(loia::move(entries.error()));
    for (const auto &entry : *entries) {
        if (entry.symlink_type == loia::fs::FileType::Directory) {
            if (auto sub = remove_tree(entry.path); !sub) return sub;
        } else {
            if (auto del = remove_once_with_retry(entry.path); !del) return del;
        }
    }
    return remove_once_with_retry(path);
}
} // namespace

NativeFileSystem *muse::io::file_system() { return s_file_system; }

void muse::io::set_file_system(NativeFileSystem *file_system) { s_file_system = file_system; }

NativeFileSystem::NativeFileSystem(loia::StrView resource_root) {
    if (resource_root.empty()) {
        return;
    }

    auto abs = loia::fs::absolute(resource_root);
    loia::String candidate = abs ? loia::move(*abs) : loia::String(resource_root);
    if (auto canonical = loia::fs::weakly_canonical(candidate)) {
        candidate = loia::move(*canonical);
    }
    resource_root_ = loia::path::lexically_normal(candidate);
    if (!loia::path::is_absolute(resource_root_)) {
        resource_root_.clear();
        return;
    }
    has_resource_root_ = true;
}

NativeFileSystem::~NativeFileSystem() = default;

NativeFileSystem::Target NativeFileSystem::resolve(loia::StrView path) const noexcept {
    Target target;
    if (has_embedded_nul(path)) {
        return target;
    }

    if (path.size() >= 2 && path[0] == ':' && path[1] == '/') {
        if (!has_resource_root_) {
            return target;
        }

        // ":/" and "://" name the same resource root. Fret diagrams use "://data/...".
        const auto start = path.find_first_not_of('/', 1);
        const loia::StrView rel_raw = start ? path.substr(*start) : loia::StrView{};
        if (loia::path::is_absolute(rel_raw) || loia::path::has_root_name(rel_raw) || loia::path::has_root_directory(rel_raw)) {
            return target;
        }

        // Validate every lexical component before normalizing so ".." cannot escape resource_root_.
        loia::usize i = 0;
        while (i < rel_raw.size()) {
            while (i < rel_raw.size() && (rel_raw[i] == '/'
#ifdef _WIN32
                                          || rel_raw[i] == '\\'
#endif
                                          )) {
                ++i;
            }
            if (i >= rel_raw.size()) break;
            loia::usize j = i;
            while (j < rel_raw.size() && rel_raw[j] != '/'
#ifdef _WIN32
                   && rel_raw[j] != '\\'
#endif
            ) {
                ++j;
            }
            const loia::StrView comp = rel_raw.substr(i, j - i);
            if (unsafe_virtual_component(comp) || loia::path::has_root_name(comp) || loia::path::has_root_directory(comp)) {
                return target;
            }
            i = j;
        }

        loia::String relative = rel_raw.empty() ? loia::String() : loia::path::lexically_normal(rel_raw);
        if (relative == ".") {
            relative.clear();
        }
        target.path = relative.empty() ? resource_root_ : loia::path::lexically_normal(loia::path::join(resource_root_, relative));
        if (!loia::path::is_prefix(resource_root_, target.path)) {
            return target;
        }
        target.virtual_rel = loia::move(relative);
        target.valid = true;
        target.resource = true;
        target.virtual_path = true;
        return target;
    }

    target.path = loia::path::to_generic(path);
    target.valid = true;
    target.resource = is_protected_path(target.path);
    return target;
}

bool NativeFileSystem::is_inside_resource_root(loia::StrView path) const noexcept {
    if (!has_resource_root_) {
        return false;
    }
    if (loia::path::is_prefix(resource_root_, absolute_normalized(path))) {
        return true;
    }
    auto canonical = loia::fs::weakly_canonical(path);
    return canonical && loia::path::is_prefix(resource_root_, loia::path::lexically_normal(*canonical));
}

bool NativeFileSystem::is_protected_path(loia::StrView path) const noexcept {
    if (is_inside_resource_root(path)) {
        return true;
    }

    // weakly_canonical cannot resolve a dangling final symlink, so follow it explicitly.
    loia::String current(strip_trailing_slash(path));
    for (int depth = 0; depth < 16; ++depth) {
        auto st = loia::fs::symlink_status(current);
        if (!st || !st->is_symlink()) {
            return false;
        }
        auto target = loia::fs::read_symlink(current);
        if (!target) {
            return false;
        }
        if (!loia::path::is_absolute(*target)) {
            *target = loia::path::join(loia::path::parent(current), *target);
        }
        current = loia::path::lexically_normal(*target);
        if (is_inside_resource_root(current)) {
            return true;
        }
    }
    return false;
}

bool NativeFileSystem::is_resource_ancestor(loia::StrView path) const noexcept {
    if (!has_resource_root_) {
        return false;
    }
    if (is_strict_path_prefix(absolute_normalized(path), resource_root_)) {
        return true;
    }
    auto canonical = loia::fs::weakly_canonical(path);
    return canonical && is_strict_path_prefix(loia::path::lexically_normal(*canonical), resource_root_);
}

bool NativeFileSystem::exists(loia::StrView path) const noexcept {
    const Target target = resolve(path);
    if (!target.valid) {
        return false;
    }

    auto st = loia::fs::status(target.path);
    return st && st->exists();
}

loia::IoResult<ByteArray> NativeFileSystem::read_file(loia::StrView file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return loia::Unexpected(make_error(loia::IoErrorCode::InvalidInput, loia::format("Invalid path: {}", file_path)));
    }

    auto file = loia::fs::File::open(target.path, loia::fs::OpenMode::Read);
    if (!file) {
        return loia::Unexpected(fs_error("Failed to open file", target.path, file.error()));
    }

    auto size = file->size();
    if (!size) {
        return loia::Unexpected(fs_error("Failed to get file size", target.path, size.error()));
    }
    if (*size > ::k_max_read_file_size) {
        return loia::Unexpected(
            make_error(loia::IoErrorCode::FileTooLarge, loia::format("File exceeds the 256 MiB read limit: {}", target.path)));
    }

    ByteArray buffer;
    try {
        buffer = ByteArray(static_cast<loia::usize>(*size));
    } catch (const std::bad_alloc &) {
        return loia::Unexpected(make_error(loia::IoErrorCode::OutOfMemory, loia::format("Out of memory reading file: {}", target.path)));
    }
    if (*size > 0) {
        loia::usize total = 0;
        while (total < *size) {
            const loia::Span<loia::u8> slice(buffer.data() + total, static_cast<loia::usize>(*size) - total);
            auto n = file->read(slice);
            if (!n) {
                return loia::Unexpected(fs_error("Failed to read file", target.path, n.error()));
            }
            if (*n == 0) {
                return loia::Unexpected(make_error(loia::IoErrorCode::Io, loia::format("Unexpected end of file: {}", target.path)));
            }
            total += *n;
        }
    }
    return buffer;
}

loia::IoResult<void> NativeFileSystem::write_file(loia::StrView file_path, loia::Span<const loia::u8> data) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return loia::Unexpected(make_error(loia::IoErrorCode::InvalidInput, loia::format("Invalid path: {}", file_path)));
    }
    if (target.resource) {
        return loia::Unexpected(read_only_error("Cannot write", file_path));
    }

    if (auto written = loia::fs::write_file_bytes(target.path, data); !written) {
        return loia::Unexpected(fs_error("Failed to write file", target.path, written.error()));
    }
    return {};
}

loia::IoResult<void> NativeFileSystem::make_path(loia::StrView path) const {
    const Target target = resolve(path);
    if (!target.valid || target.path.empty()) {
        return loia::Unexpected(make_error(loia::IoErrorCode::InvalidInput, loia::format("Invalid path: {}", path)));
    }
    if (target.resource) {
        return loia::Unexpected(read_only_error("Cannot create resource path", path));
    }

    auto created = loia::fs::create_directories(target.path);
    if (!created.is_ok()) {
        return loia::Unexpected(fs_error("Failed to create directory", target.path, created.error()));
    }
    if (!loia::fs::is_directory(target.path)) {
        return loia::Unexpected(make_error(loia::IoErrorCode::NotADirectory, loia::format("Not a directory: {}", target.path)));
    }
    return {};
}

loia::IoResult<void> NativeFileSystem::remove(loia::StrView path) const {
    const Target target = resolve(path);
    if (!target.valid) {
        return loia::Unexpected(make_error(loia::IoErrorCode::InvalidInput, loia::format("Invalid path: {}", path)));
    }
    if (target.resource || is_resource_ancestor(target.path)) {
        return loia::Unexpected(read_only_error("Cannot remove", path));
    }

    const loia::StrView target_path = strip_trailing_slash(target.path);
    auto st = loia::fs::symlink_status(target_path);
    if (!st) {
        return loia::Unexpected(fs_error("Failed to stat", target_path, st.error()));
    }
    if (!st->exists()) {
        return {};
    }

    loia::IoResult<void> res = st->is_directory() ? remove_tree(target_path) : remove_once_with_retry(target_path);
    if (!res) {
        return loia::Unexpected(fs_error("Failed to remove", target_path, res.error()));
    }
    return {};
}

loia::IoResult<loia::Vec<loia::String>> NativeFileSystem::scan_files(loia::StrView root_dir) const {
    const Target root = resolve(root_dir);
    if (!root.valid) {
        return loia::Unexpected(make_error(loia::IoErrorCode::InvalidInput, loia::format("Invalid path: {}", root_dir)));
    }

    auto st = loia::fs::status(root.path);
    if (!st) {
        return loia::Unexpected(fs_error("Failed to stat directory", root.path, st.error()));
    }
    if (!st->exists()) {
        return loia::Unexpected(make_error(loia::IoErrorCode::NotFound, loia::format("Directory does not exist: {}", root_dir)));
    }
    if (!st->is_directory()) {
        return loia::Vec<loia::String>{};
    }

    loia::String output_root;
    if (root.virtual_path) {
        output_root = root.virtual_rel.empty() ? loia::String(":/") : loia::format(":/{}", root.virtual_rel);
    } else {
        output_root = root.path;
    }

    loia::Vec<loia::String> output;
    if (auto scanned = scan_directory(root.path, output_root, output); !scanned) {
        return loia::Unexpected(loia::move(scanned.error()));
    }
    loia::sort(output.begin(), output.end());
    return output;
}
