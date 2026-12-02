#include "resource_filesystem.h"

#include <ctime>
#include <limits>
#include <new>
#include <string>
#include <system_error>
#include <vector>

#include <loia/algo.h>
#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/sync.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "io/ioretcodes.h"
#include <engrave/fs.h>

using namespace muse;
using namespace muse::io;
using muse::io::NativeFileSystem;
namespace efs = engrave::fs;

namespace {
constexpr loia::u64 k_max_read_file_size = 256ull * 1024ull * 1024ull;

std::string to_std(loia::StrView sv) { return std::string(sv.data(), sv.size()); }

bool has_embedded_nul(loia::StrView value) { return value.contains('\0'); }

Ret failure(io::Err code, loia::StrView text) { return Ret(static_cast<int>(code), to_std(text)); }

Ret fs_failure(io::Err code, const char *operation, loia::StrView path, const efs::Error &err) {
    loia::String text = loia::format("{}: {}", operation, path);
    if (!err.message.empty()) {
        text += ": ";
        text += err.message;
    }
    return failure(code, text);
}

Ret read_only_failure(io::Err code, const char *operation, const io::PathT &path) {
    return failure(code, loia::format("{}: protected by the read-only resource root: {}", operation, path.to_std_string()));
}

char ascii_lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

loia::StrView strip_trailing_slash(loia::StrView path) noexcept {
    if (!path.empty() && path.back() == '/') {
        return efs::parent_path(path);
    }
    return path;
}

bool is_strict_path_prefix(loia::StrView prefix, loia::StrView path) {
    return efs::is_path_prefix(prefix, path) && !efs::path_equal(prefix, path);
}

loia::String absolute_normalized(loia::StrView path) {
    auto abs = efs::absolute(path);
    return efs::lexically_normal(abs ? abs->view() : path);
}

io::PathT append_name(const io::PathT &directory, loia::StrView name) {
    loia::String path(directory.to_std_string());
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
    return io::PathT(to_std(path));
}

// Uses '/' separators and drops redundant separators and '.', with
// '..' resolved lexically (never above the root, drive or UNC share), symlinks
// untouched, no trailing separator. Resource paths keep their ":/" form.
loia::String clean_path_string(loia::StrView raw_path) {
    loia::String path(raw_path);
#ifdef _WIN32
    for (char &c : path) {
        if (c == '\\') {
            c = '/';
        }
    }
#endif
    // Resource marker (":/x") or drive ("C:/x") prefix, kept verbatim.
    loia::StrView body = path.view();
    loia::StrView drive;
    if (!body.empty() && body[0] == ':') {
        drive = body.substr(0, 1);
        body.remove_prefix(1);
    } else if (body.size() >= 2 && body[1] == ':') {
        drive = body.substr(0, 2);
        body.remove_prefix(2);
    }

    loia::usize index = 0;
    loia::usize leading_slashes = 0;
    while (index < body.size() && body[index] == '/') {
        ++index;
        ++leading_slashes;
    }
    const bool absolute = leading_slashes > 0;
    // A UNC root ("//host/share") keeps two slashes and cannot be cancelled by "..".
    const bool unc = absolute && leading_slashes > 1 && drive.empty();

    loia::Vec<loia::StrView> components;
    for (loia::usize split = index; split <= body.size();) {
        const auto slash = body.find('/', split);
        const loia::StrView component = slash ? body.substr(split, *slash - split) : body.substr(split);
        if (component.empty() || component == ".") {
            // Redundant separator or current directory.
        } else if (component == "..") {
            const loia::usize protected_count = unc ? 2 : 0;
            if (components.size() > protected_count && components.back() != "..") {
                components.pop_back();
            } else if (!absolute) {
                components.push_back(component);
            }
        } else {
            components.push_back(component);
        }
        if (!slash) {
            break;
        }
        split = *slash + 1;
    }

    loia::String result(drive);
    result += unc ? "//" : (absolute ? "/" : "");
    for (loia::usize i = 0; i < components.size(); ++i) {
        if (!result.empty() && result.back() != '/' && (absolute || i > 0)) {
            result.push_back('/');
        }
        result += components[i];
    }
    return result;
}

bool unsafe_virtual_component(loia::StrView component) {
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

bool glob_char_equal(char lhs, char rhs) {
#ifdef _WIN32
    return ascii_lower(lhs) == ascii_lower(rhs);
#else
    return lhs == rhs;
#endif
}

bool glob_match(loia::StrView name, loia::StrView pattern) {
    loia::usize name_index = 0;
    loia::usize pattern_index = 0;
    loia::Optional<loia::usize> star_index;
    loia::usize star_name_index = 0;

    while (name_index < name.size()) {
        if (pattern_index < pattern.size() && pattern[pattern_index] == '*') {
            star_index = pattern_index++;
            star_name_index = name_index;
        } else if (pattern_index < pattern.size() &&
                   (pattern[pattern_index] == '?' || glob_char_equal(pattern[pattern_index], name[name_index]))) {
            ++pattern_index;
            ++name_index;
        } else if (star_index) {
            pattern_index = *star_index + 1;
            name_index = ++star_name_index;
        } else {
            return false;
        }
    }

    while (pattern_index < pattern.size() && pattern[pattern_index] == '*') {
        ++pattern_index;
    }
    return pattern_index == pattern.size();
}

bool matches_any_filter(loia::StrView name, const std::vector<std::string> &filters) {
    if (filters.empty()) {
        return true;
    }
    for (const std::string &filter : filters) {
        if (glob_match(name, filter)) {
            return true;
        }
    }
    return false;
}

DateTime date_time_from_unix_sec(loia::i64 unix_sec) {
    const std::time_t seconds = static_cast<std::time_t>(unix_sec);
    std::tm tm = {};
#ifdef _WIN32
    if (localtime_s(&tm, &seconds) != 0) {
        return {};
    }
#else
    if (localtime_r(&seconds, &tm) == nullptr) {
        return {};
    }
#endif
    return DateTime(Date(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday), Time(tm.tm_hour, tm.tm_min, tm.tm_sec));
}

Ret copy_entry(loia::StrView source, loia::StrView destination) {
    auto source_status = efs::symlink_status(source);
    if (!source_status) {
        return fs_failure(io::Err::FS_COPY_ERROR, "Failed to stat copy source", source, source_status.error());
    }

    switch (source_status->type) {
        case efs::FileType::REGULAR: {
            auto copied = efs::copy_file(source, destination, false);
            if (!copied) return fs_failure(io::Err::FS_COPY_ERROR, "Failed to copy", source, copied.error());
            return make_ok();
        }
        case efs::FileType::DIRECTORY: {
            auto created = efs::create_directories(destination);
            if (!created.is_ok())
                return fs_failure(io::Err::FS_COPY_ERROR, "Failed to create copy destination", destination, created.error());
            if (!efs::is_directory(destination)) {
                return failure(io::Err::FS_COPY_ERROR, loia::format("Copy destination is not a directory: {}", destination));
            }
            auto entries = efs::list_directory(source);
            if (!entries) return fs_failure(io::Err::FS_COPY_ERROR, "Failed to list copy source", source, entries.error());
            for (const auto &entry : *entries) {
                const Ret ret = copy_entry(entry.path, efs::join(destination, entry.name));
                if (!ret) return ret;
            }
            return make_ok();
        }
        case efs::FileType::SYMLINK: {
            auto target = efs::read_symlink(source);
            if (!target) return fs_failure(io::Err::FS_COPY_ERROR, "Failed to read symlink", source, target.error());
            auto linked = efs::create_symlink(*target, destination, efs::is_directory(source));
            if (!linked) return fs_failure(io::Err::FS_COPY_ERROR, "Failed to copy symlink", source, linked.error());
            return make_ok();
        }
        case efs::FileType::NOT_FOUND: return failure(io::Err::FS_NOT_EXIST, loia::format("Copy source does not exist: {}", source));
        default: return failure(io::Err::FS_COPY_ERROR, loia::format("Unsupported copy source type: {}", source));
    }
}

void scan_directory(loia::StrView directory, const io::PathT &output_directory, bool recursive, bool want_files, bool want_folders,
                    const std::vector<std::string> &filters, io::paths_t &output, Ret &result) {
    auto entries = efs::list_directory(directory);
    if (!entries) {
        result = fs_failure(io::Err::FS_READ_ERROR, "Failed to list directory", directory, entries.error());
        return;
    }

    for (const auto &entry : *entries) {
        const bool is_link = entry.symlink_type == efs::FileType::SYMLINK;
        efs::FileType effective_type = entry.symlink_type;
        if (is_link) {
            auto followed = efs::status(entry.path);
            if (!followed || !followed->exists()) {
                continue; // dangling symlink
            }
            effective_type = followed->type;
        }

        const bool matched = matches_any_filter(entry.name, filters);
        if (effective_type == efs::FileType::DIRECTORY) {
            if (want_folders && matched) {
                output.push_back(append_name(output_directory, entry.name));
            }
            if (recursive && !is_link) {
                scan_directory(entry.path, append_name(output_directory, entry.name), true, want_files, false, filters, output, result);
                if (!result) return;
            }
        } else if (effective_type == efs::FileType::REGULAR && want_files && matched) {
            output.push_back(append_name(output_directory, entry.name));
        }
    }
}

loia::String resolved_path(loia::StrView path) {
    auto canonical = efs::weakly_canonical(path);
    return canonical ? efs::lexically_normal(*canonical) : absolute_normalized(path);
}

bool paths_overlap(loia::StrView lhs, loia::StrView rhs) {
    const loia::String first = resolved_path(lhs);
    const loia::String second = resolved_path(rhs);
    return efs::is_path_prefix(first, second) || efs::is_path_prefix(second, first);
}

efs::Result<void> remove_once_with_retry(loia::StrView path) {
    auto removed = efs::remove(path);
    if (removed.is_ok()) return {};
    if (removed.error().code != std::errc::permission_denied) {
        return loia::Unexpected(loia::move(removed.error()));
    }
    // Windows read-only attribute (and some POSIX ACLs) prevent deletion; match upstream retry.
    if (auto perm = efs::set_read_only(path, false); !perm) {
        return loia::Unexpected(loia::move(removed.error()));
    }
    auto retried = efs::remove(path);
    if (!retried.is_ok()) return loia::Unexpected(loia::move(retried.error()));
    return {};
}

efs::Result<void> remove_tree(loia::StrView path) {
    auto entries = efs::list_directory(path);
    if (!entries) return loia::Unexpected(loia::move(entries.error()));
    for (const auto &entry : *entries) {
        if (entry.symlink_type == efs::FileType::DIRECTORY) {
            if (auto sub = remove_tree(entry.path); !sub) return sub;
        } else {
            if (auto del = remove_once_with_retry(entry.path); !del) return del;
        }
    }
    return remove_once_with_retry(path);
}

} // namespace

struct NativeFileSystem::Stream {
    efs::File file;
};

NativeFileSystem::StreamTable::StreamTable() = default;
NativeFileSystem::StreamTable::~StreamTable() = default;

NativeFileSystem::NativeFileSystem(loia::StrView resource_root) {
    if (resource_root.empty()) {
        return;
    }

    auto abs = efs::absolute(resource_root);
    loia::String candidate = abs ? loia::move(*abs) : loia::String(resource_root);
    if (auto canonical = efs::weakly_canonical(candidate)) {
        candidate = loia::move(*canonical);
    }
    resource_root_ = efs::lexically_normal(candidate);
    if (!efs::is_absolute(resource_root_)) {
        resource_root_.clear();
        return;
    }
    has_resource_root_ = true;
}

NativeFileSystem::~NativeFileSystem() {
    auto table = streams_.lock();
    for (auto &item : table->map) {
        if (item.second->file.is_open()) {
            loia::ignore = item.second->file.close();
        }
    }
    table->map.clear();
}

NativeFileSystem::Target NativeFileSystem::resolve(const io::PathT &path) const {
    Target target;
    const std::string &raw = path.to_std_string();
    const loia::StrView raw_sv(raw);
    if (has_embedded_nul(raw_sv)) {
        return target;
    }

    if (raw_sv.size() >= 2 && raw_sv[0] == ':' && raw_sv[1] == '/') {
        if (!has_resource_root_) {
            return target;
        }

        // ":/" and "://" name the same resource root. Fret diagrams use "://data/...".
        const auto start = raw_sv.find_first_not_of('/', 1);
        const loia::StrView rel_raw = start ? raw_sv.substr(*start) : loia::StrView{};
        if (efs::is_absolute(rel_raw) || efs::has_root_name(rel_raw) || efs::has_root_directory(rel_raw)) {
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
            if (unsafe_virtual_component(comp) || efs::has_root_name(comp) || efs::has_root_directory(comp)) {
                return target;
            }
            i = j;
        }

        loia::String relative = rel_raw.empty() ? loia::String() : efs::lexically_normal(rel_raw);
        if (relative == ".") {
            relative.clear();
        }
        target.path = efs::lexically_normal(relative.empty() ? resource_root_.view() : loia::StrView(efs::join(resource_root_, relative)));
        if (!efs::is_path_prefix(resource_root_, target.path)) {
            return target;
        }
        target.virtual_rel = loia::move(relative);
        target.valid = true;
        target.resource = true;
        target.virtual_path = true;
        return target;
    }

    target.path = efs::to_generic(raw_sv);
    target.valid = true;
    target.resource = is_protected_path(target.path);
    return target;
}

bool NativeFileSystem::is_inside_resource_root(loia::StrView path) const {
    if (!has_resource_root_) {
        return false;
    }
    if (efs::is_path_prefix(resource_root_, absolute_normalized(path))) {
        return true;
    }
    auto canonical = efs::weakly_canonical(path);
    return canonical && efs::is_path_prefix(resource_root_, efs::lexically_normal(*canonical));
}

bool NativeFileSystem::is_protected_path(loia::StrView path) const {
    if (is_inside_resource_root(path)) {
        return true;
    }

    // weakly_canonical cannot resolve a dangling final symlink, so follow it explicitly.
    loia::String current(strip_trailing_slash(path));
    for (int depth = 0; depth < 16; ++depth) {
        auto st = efs::symlink_status(current);
        if (!st || !st->is_symlink()) {
            return false;
        }
        auto target = efs::read_symlink(current);
        if (!target) {
            return false;
        }
        if (!efs::is_absolute(*target)) {
            *target = efs::join(efs::parent_path(current), *target);
        }
        current = efs::lexically_normal(*target);
        if (is_inside_resource_root(current)) {
            return true;
        }
    }
    return false;
}

bool NativeFileSystem::is_resource_ancestor(loia::StrView path) const {
    if (!has_resource_root_) {
        return false;
    }
    if (is_strict_path_prefix(absolute_normalized(path), resource_root_)) {
        return true;
    }
    auto canonical = efs::weakly_canonical(path);
    return canonical && is_strict_path_prefix(efs::lexically_normal(*canonical), resource_root_);
}

Ret NativeFileSystem::exists(const io::PathT &path) const {
    const Target target = resolve(path);
    if (!target.valid) {
        return failure(io::Err::FS_NOT_EXIST, loia::format("Invalid path: {}", path.to_std_string()));
    }

    auto st = efs::status(target.path);
    if (!st) {
        return fs_failure(io::Err::FS_NOT_EXIST, "Failed to stat", target.path, st.error());
    }
    if (st->exists()) {
        return make_ok();
    }
    return make_ret(io::Err::FS_NOT_EXIST);
}

Ret NativeFileSystem::remove(const io::PathT &path, bool only_if_empty) {
    const Target target = resolve(path);
    if (!target.valid) {
        return failure(io::Err::FS_REMOVE_ERROR, loia::format("Invalid path: {}", path.to_std_string()));
    }
    if (target.resource || is_resource_ancestor(target.path)) {
        return read_only_failure(io::Err::FS_REMOVE_ERROR, "Cannot remove", path);
    }

    const loia::StrView target_path = strip_trailing_slash(target.path);
    auto st = efs::symlink_status(target_path);
    if (!st) {
        return fs_failure(io::Err::FS_REMOVE_ERROR, "Failed to stat", target_path, st.error());
    }
    if (!st->exists()) {
        return make_ok();
    }

    efs::Result<void> res;
    if (st->is_directory()) {
        if (only_if_empty) {
            auto empty = efs::is_empty_directory(target_path);
            if (!empty.is_ok()) {
                return fs_failure(io::Err::FS_REMOVE_ERROR, "Failed to inspect directory", target_path, empty.error());
            }
            if (!*empty) {
                return make_ret(io::Err::FS_DIR_NOT_EMPTY_ERROR);
            }
            res = remove_once_with_retry(target_path);
        } else {
            res = remove_tree(target_path);
        }
    } else {
        res = remove_once_with_retry(target_path);
    }

    if (!res) {
        return fs_failure(io::Err::FS_REMOVE_ERROR, "Failed to remove", target_path, res.error());
    }
    return make_ok();
}

Ret NativeFileSystem::clear(const io::PathT &path) {
    const Target target = resolve(path);
    if (!target.valid) {
        return failure(io::Err::FS_CLEAR_ERROR, loia::format("Invalid path: {}", path.to_std_string()));
    }
    if (target.resource || is_resource_ancestor(target.path)) {
        return read_only_failure(io::Err::FS_CLEAR_ERROR, "Cannot clear", path);
    }

    const loia::StrView target_path = strip_trailing_slash(target.path);
    auto st = efs::symlink_status(target_path);
    if (!st) {
        return fs_failure(io::Err::FS_CLEAR_ERROR, "Failed to stat", target_path, st.error());
    }
    if (!st->exists()) {
        return make_ok();
    }
    if (st->is_symlink()) {
        return failure(io::Err::FS_CLEAR_ERROR, loia::format("Refusing to clear a symlinked directory: {}", target_path));
    }
    if (!st->is_directory()) {
        return failure(io::Err::FS_CLEAR_ERROR, loia::format("Not a directory: {}", target_path));
    }

    auto entries = efs::list_directory(target_path);
    if (!entries) {
        return fs_failure(io::Err::FS_CLEAR_ERROR, "Failed to list directory", target_path, entries.error());
    }

    for (const auto &entry : *entries) {
        auto removed = (entry.symlink_type == efs::FileType::DIRECTORY) ? remove_tree(entry.path) : remove_once_with_retry(entry.path);
        if (!removed) {
            return fs_failure(io::Err::FS_CLEAR_ERROR, "Failed to remove directory entry", entry.path, removed.error());
        }
    }
    return make_ok();
}

Ret NativeFileSystem::copy(const io::PathT &src, const io::PathT &dst, bool replace) {
    const Target source = resolve(src);
    const Target destination = resolve(dst);
    if (!source.valid) {
        return failure(io::Err::FS_NOT_EXIST, loia::format("Invalid copy source: {}", src.to_std_string()));
    }
    if (!destination.valid) {
        return failure(io::Err::FS_COPY_ERROR, loia::format("Invalid copy destination: {}", dst.to_std_string()));
    }
    if (destination.resource || (replace && is_resource_ancestor(destination.path))) {
        return read_only_failure(io::Err::FS_COPY_ERROR, "Cannot copy to", dst);
    }

    auto src_status = efs::status(source.path);
    if (!src_status) {
        return fs_failure(io::Err::FS_COPY_ERROR, "Failed to stat copy source", source.path, src_status.error());
    }
    if (!src_status->exists()) {
        return make_ret(io::Err::FS_NOT_EXIST);
    }

    const bool destination_exists = efs::exists(destination.path);
    if (destination_exists && !replace) {
        return make_ret(io::Err::FS_ALREADY_EXISTS);
    }
    if (paths_overlap(source.path, destination.path)) {
        return failure(io::Err::FS_COPY_ERROR,
                       loia::format("Copy source and destination overlap: {} -> {}", src.to_std_string(), dst.to_std_string()));
    }
    if (destination_exists) {
        const Ret removed = remove(dst);
        if (!removed) return removed;
    }

    return copy_entry(source.path, destination.path);
}

Ret NativeFileSystem::move(const io::PathT &src, const io::PathT &dst, bool replace) {
    const Target source = resolve(src);
    const Target destination = resolve(dst);
    if (!source.valid) {
        return failure(io::Err::FS_NOT_EXIST, loia::format("Invalid move source: {}", src.to_std_string()));
    }
    if (!destination.valid) {
        return failure(io::Err::FS_MOVE_ERRORS, loia::format("Invalid move destination: {}", dst.to_std_string()));
    }
    if (source.resource || is_resource_ancestor(source.path)) {
        return read_only_failure(io::Err::FS_MOVE_ERRORS, "Cannot move", src);
    }
    if (destination.resource || (replace && is_resource_ancestor(destination.path))) {
        return read_only_failure(io::Err::FS_MOVE_ERRORS, "Cannot move to", dst);
    }

    auto src_status = efs::status(source.path);
    if (!src_status) {
        return fs_failure(io::Err::FS_MOVE_ERRORS, "Failed to stat move source", source.path, src_status.error());
    }
    if (!src_status->exists()) {
        return make_ret(io::Err::FS_NOT_EXIST);
    }

    const bool destination_exists = efs::exists(destination.path);
    if (destination_exists && !replace) {
        return make_ret(io::Err::FS_ALREADY_EXISTS);
    }
    if (paths_overlap(source.path, destination.path)) {
        return failure(io::Err::FS_MOVE_ERRORS,
                       loia::format("Move source and destination overlap: {} -> {}", src.to_std_string(), dst.to_std_string()));
    }
    if (destination_exists) {
        const Ret removed = remove(dst);
        if (!removed) return removed;
    }

    auto moved = efs::rename(source.path, destination.path);
    if (!moved) {
        return fs_failure(io::Err::FS_MOVE_ERRORS, "Failed to move", source.path, moved.error());
    }
    return make_ok();
}

Ret NativeFileSystem::make_path(const io::PathT &path) const {
    const Target target = resolve(path);
    if (!target.valid || target.path.empty()) {
        return failure(io::Err::FS_MAKING_ERROR, loia::format("Invalid path: {}", path.to_std_string()));
    }
    if (target.resource) {
        return read_only_failure(io::Err::FS_MAKING_ERROR, "Cannot create resource path", path);
    }

    auto created = efs::create_directories(target.path);
    if (!created.is_ok()) {
        return fs_failure(io::Err::FS_MAKING_ERROR, "Failed to create directory", target.path, created.error());
    }
    if (!efs::is_directory(target.path)) {
        return failure(io::Err::FS_MAKING_ERROR, loia::format("Not a directory: {}", target.path));
    }
    return make_ok();
}

Ret NativeFileSystem::make_link(const io::PathT &target_path, const io::PathT &link_path) const {
    const Target target = resolve(target_path);
    const Target link = resolve(link_path);
    if (!target.valid) {
        return failure(io::Err::FS_MAKING_ERROR, loia::format("Invalid link target: {}", target_path.to_std_string()));
    }
    if (!link.valid || link.path.empty()) {
        return failure(io::Err::FS_MAKING_ERROR, loia::format("Invalid link path: {}", link_path.to_std_string()));
    }
    if (link.resource) {
        return read_only_failure(io::Err::FS_MAKING_ERROR, "Cannot create link in", link_path);
    }

    const loia::String link_target = efs::lexically_normal(target.path);
    auto st = efs::status(link_target);
    if (!st) {
        return fs_failure(io::Err::FS_MAKING_ERROR, "Failed to inspect link target", link_target, st.error());
    }
    auto linked = efs::create_symlink(link_target, link.path, st->is_directory());
    if (!linked) {
        return fs_failure(io::Err::FS_MAKING_ERROR, "Failed to create link", link.path, linked.error());
    }
    return make_ok();
}

EntryType NativeFileSystem::entry_type(const io::PathT &path) const {
    const Target target = resolve(path);
    if (!target.valid) {
        return EntryType::UNDEFINED;
    }

    auto st = efs::status(target.path);
    if (!st) return EntryType::UNDEFINED;
    if (st->is_regular_file()) return EntryType::FILE;
    if (st->is_directory()) return EntryType::DIR;
    return EntryType::UNDEFINED;
}

RetVal<loia::u64> NativeFileSystem::file_size(const io::PathT &path) const {
    RetVal<loia::u64> result;
    const Target target = resolve(path);
    if (!target.valid) {
        result.ret = failure(io::Err::FS_NOT_EXIST, loia::format("Invalid path: {}", path.to_std_string()));
        return result;
    }

    const Ret exists_ret = exists(path);
    if (!exists_ret) {
        result.ret = exists_ret;
        return result;
    }

    auto size = efs::file_size(target.path);
    if (!size) {
        result.ret = fs_failure(io::Err::FS_READ_ERROR, "Failed to get file size", target.path, size.error());
        return result;
    }
    result.ret = make_ok();
    result.val = *size;
    return result;
}

RetVal<loia::u64> NativeFileSystem::available_space(const io::PathT &path) const {
    RetVal<loia::u64> result;
    const Target target = resolve(path);
    if (!target.valid) {
        result.ret = failure(io::Err::FS_NOT_EXIST, loia::format("Invalid path: {}", path.to_std_string()));
        return result;
    }

    auto space = efs::available_space(target.path);
    if (!space) {
        result.ret = fs_failure(io::Err::FS_NOT_EXIST, "Failed to query available space", target.path, space.error());
        return result;
    }
    result.ret = make_ok();
    result.val = *space;
    return result;
}

RetVal<io::paths_t> NativeFileSystem::scan_files(const io::PathT &root_dir, const std::vector<std::string> &filters, ScanMode mode) const {
    RetVal<io::paths_t> result;
    const Target root = resolve(root_dir);
    if (!root.valid) {
        result.ret = failure(io::Err::FS_NOT_EXIST, loia::format("Invalid path: {}", root_dir.to_std_string()));
        return result;
    }

    const Ret exists_ret = exists(root_dir);
    if (!exists_ret) {
        result.ret = exists_ret;
        return result;
    }

    auto st = efs::status(root.path);
    if (!st) {
        result.ret = fs_failure(io::Err::FS_READ_ERROR, "Failed to stat directory", root.path, st.error());
        return result;
    }
    if (!st->is_directory()) {
        result.ret = make_ok();
        return result;
    }

    bool want_files = false;
    bool want_folders = false;
    bool recursive = false;
    switch (mode) {
        case ScanMode::FILES_IN_CURRENT_DIR: want_files = true; break;
        case ScanMode::FOLDERS_IN_CURRENT_DIR: want_folders = true; break;
        case ScanMode::FILES_AND_FOLDERS_IN_CURRENT_DIR:
            want_files = true;
            want_folders = true;
            break;
        case ScanMode::FILES_IN_CURRENT_DIR_AND_SUBDIRS:
            want_files = true;
            recursive = true;
            break;
    }

    const io::PathT output_root = root.virtual_path ?
                                      io::PathT(root.virtual_rel.empty() ? std::string(":/") : to_std(":/" + root.virtual_rel)) :
                                      io::PathT(to_std(root.path));
    result.ret = make_ok();
    scan_directory(root.path, output_root, recursive, want_files, want_folders, filters, result.val, result.ret);
    if (!result.ret) {
        result.val.clear();
        return result;
    }
    loia::sort(result.val.begin(), result.val.end());
    return result;
}

void NativeFileSystem::set_attribute(const io::PathT &, io::NativeFileSystem::Attribute) const {
    // Hidden attributes have no portable equivalent, so this is a no-op.
}

bool NativeFileSystem::set_permissions_allowed_for_all(const io::PathT &path) const {
    const Target target = resolve(path);
    if (!target.valid || target.resource) {
        return false;
    }
    return efs::set_permissions_all(target.path).has_value();
}

Ret NativeFileSystem::read_file(const io::PathT &file_path, ByteArray &data) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return failure(io::Err::FS_READ_ERROR, loia::format("Invalid path: {}", file_path.to_std_string()));
    }

    auto file = efs::File::open(target.path, efs::OpenMode::READ);
    if (!file) {
        return failure(io::Err::FS_READ_ERROR, loia::format("Failed to open file: {}", target.path));
    }

    auto size = efs::file_size(target.path);
    if (!size) {
        return fs_failure(io::Err::FS_READ_ERROR, "Failed to get file size", target.path, size.error());
    }
    if (*size > ::k_max_read_file_size) {
        return failure(io::Err::FS_READ_ERROR, loia::format("File exceeds the 256 MiB read limit: {}", target.path));
    }

    ByteArray buffer;
    try {
        buffer = ByteArray(static_cast<loia::usize>(*size));
    } catch (const std::bad_alloc &) {
        return failure(io::Err::FS_READ_ERROR, loia::format("Out of memory reading file: {}", target.path));
    }
    if (*size > 0) {
        loia::usize total = 0;
        while (total < *size) {
            const loia::Span<loia::u8> slice(buffer.data() + total, static_cast<loia::usize>(*size) - total);
            auto n = file->read(slice);
            if (!n || *n == 0) {
                return failure(io::Err::FS_READ_ERROR, loia::format("Unexpected end of file: {}", target.path));
            }
            total += *n;
        }
    }
    data = loia::move(buffer);
    return make_ok();
}

RetVal<ByteArray> NativeFileSystem::read_file(const io::PathT &file_path) const {
    RetVal<ByteArray> result;
    const Ret exists_ret = exists(file_path);
    if (!exists_ret) {
        result.ret = exists_ret;
        return result;
    }

    ByteArray data;
    const Ret read_ret = read_file(file_path, data);
    result.ret = read_ret;
    if (read_ret) {
        result.val = loia::move(data);
    }
    return result;
}

Ret NativeFileSystem::write_file(const io::PathT &file_path, const ByteArray &data) {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return failure(io::Err::FS_WRITE_ERROR, loia::format("Invalid path: {}", file_path.to_std_string()));
    }
    if (target.resource) {
        return read_only_failure(io::Err::FS_WRITE_ERROR, "Cannot write", file_path);
    }

    const loia::Span<const loia::u8> bytes(data.const_data(), data.size());
    if (auto written = efs::write_file_bytes(target.path, bytes); !written) {
        return fs_failure(io::Err::FS_WRITE_ERROR, "Failed to write file", target.path, written.error());
    }
    return make_ok();
}

RetVal<StreamId> NativeFileSystem::open_stream(const io::PathT &file_path, OpenMode mode) {
    RetVal<StreamId> result;
    const Target target = resolve(file_path);
    if (!target.valid) {
        result.ret = failure(io::Err::FS_WRITE_ERROR, loia::format("Invalid path: {}", file_path.to_std_string()));
        return result;
    }
    if (target.resource) {
        result.ret = read_only_failure(io::Err::FS_WRITE_ERROR, "Cannot write", file_path);
        return result;
    }

    const efs::OpenMode fs_mode = (mode == OpenMode::APPEND) ? efs::OpenMode::WRITE_APPEND : efs::OpenMode::WRITE_TRUNCATE;
    auto opened = efs::File::open(target.path, fs_mode);
    if (!opened) {
        result.ret = failure(io::Err::FS_WRITE_ERROR, loia::format("Failed to open stream: {}", target.path));
        return result;
    }

    auto stream = loia::make_box<Stream>();
    stream->file = loia::move(*opened);

    auto table = streams_.lock();
    while (table->map.find(table->next_id) != table->map.end()) {
        if (table->next_id == std::numeric_limits<StreamId>::max()) {
            table->next_id = 0;
        } else {
            ++table->next_id;
        }
    }

    const StreamId id = table->next_id;
    if (table->next_id == std::numeric_limits<StreamId>::max()) {
        table->next_id = 0;
    } else {
        ++table->next_id;
    }
    table->map.emplace(id, loia::move(stream));

    result.ret = make_ok();
    result.val = id;
    return result;
}

Ret NativeFileSystem::write_to_stream(StreamId file_id, loia::Span<const loia::u8> data, loia::u64 offset) {
    auto table = streams_.lock();
    auto it = table->map.find(file_id);
    if (it == table->map.end()) {
        return failure(io::Err::FS_WRITE_ERROR, "Invalid stream id");
    }

    efs::File &file = it->second->file;
    if (offset != ::muse::io::stream_pos_current) {
        if (auto sought = file.seek(offset); !sought) {
            return failure(io::Err::FS_WRITE_ERROR, "Failed to seek stream");
        }
    }

    if (!data.empty()) {
        if (auto wrote = file.write_all(data); !wrote) {
            return failure(io::Err::FS_WRITE_ERROR, "Failed to write stream");
        }
    }
    return make_ok();
}

Ret NativeFileSystem::close_stream(StreamId file_id) {
    loia::Optional<loia::Box<Stream>> stream;
    {
        auto table = streams_.lock();
        auto it = table->map.find(file_id);
        if (it == table->map.end()) {
            return failure(io::Err::FS_WRITE_ERROR, "Invalid stream id");
        }
        stream = loia::move(it->second);
        table->map.erase(it);
    }

    if (auto closed = (*stream)->file.close(); !closed) {
        return failure(io::Err::FS_WRITE_ERROR, "Failed to flush or close stream");
    }
    return make_ok();
}

io::PathT NativeFileSystem::canonical_file_path(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return {};
    }
    auto canonical = efs::canonical(target.path);
    if (!canonical) {
        return {};
    }
    return io::PathT(to_std(*canonical));
}

io::PathT NativeFileSystem::absolute_path(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return {};
    }
    auto abs = efs::absolute(target.path);
    if (!abs) {
        return {};
    }
    const loia::String normalized = efs::lexically_normal(*abs);
    return io::PathT(to_std(efs::parent_path(normalized)));
}

io::PathT NativeFileSystem::absolute_file_path(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return {};
    }
    auto abs = efs::absolute(target.path);
    if (!abs) {
        return {};
    }
    return io::PathT(to_std(efs::lexically_normal(*abs)));
}

io::PathT NativeFileSystem::clean_path(const io::PathT &file_path) const {
    // Lexical cleanup also works for invalid paths and paths that do not exist.
    return io::PathT(to_std(clean_path_string(file_path.to_std_string())));
}

bool NativeFileSystem::is_sym_link(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return false;
    }
    return efs::is_symlink(target.path);
}

io::PathT NativeFileSystem::sym_link_target(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return {};
    }
    auto link = efs::read_symlink(target.path);
    if (!link) {
        return {};
    }
    if (!efs::is_absolute(*link)) {
        *link = efs::join(efs::parent_path(target.path), *link);
    }
    return io::PathT(to_std(efs::lexically_normal(*link)));
}

io::PathT NativeFileSystem::temporary_directory_path() const {
    auto dir = efs::temp_directory_path();
    if (!dir) {
        return {};
    }
    return io::PathT(to_std(*dir));
}

DateTime NativeFileSystem::birth_time([[maybe_unused]] const io::PathT &file_path) const {
    // Keep creation time unset for deterministic cross-platform header/footer rendering.
    return {};
}

DateTime NativeFileSystem::last_modified(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return {};
    }
    auto ts = efs::last_write_time_sec(target.path);
    if (!ts) {
        return {};
    }
    return date_time_from_unix_sec(*ts);
}

Ret NativeFileSystem::is_writable(const io::PathT &file_path) const {
    const Target target = resolve(file_path);
    if (!target.valid) {
        return failure(io::Err::FS_WRITE_ERROR, loia::format("Invalid path: {}", file_path.to_std_string()));
    }
    if (target.resource) {
        return read_only_failure(io::Err::FS_WRITE_ERROR, "Cannot write", file_path);
    }

    auto st = efs::status(target.path);
    if (!st) {
        return fs_failure(io::Err::FS_WRITE_ERROR, "Failed to stat", target.path, st.error());
    }
    const bool existed = st->exists();

    // A directory cannot be opened as a stream; match the upstream permission check.
    if (st->is_directory()) {
        if (st->is_writable_perm()) {
            return make_ok();
        }
        return failure(io::Err::FS_WRITE_ERROR, loia::format("Directory is not writable: {}", target.path));
    }

    auto opened = efs::File::open(target.path, efs::OpenMode::WRITE_APPEND);
    if (!opened) {
        return failure(io::Err::FS_WRITE_ERROR, loia::format("Path is not writable: {}", target.path));
    }
    auto closed = opened->close();

    if (!existed) {
        loia::ignore = efs::remove(target.path);
    }
    if (!closed) {
        return failure(io::Err::FS_WRITE_ERROR, loia::format("Failed to close file: {}", target.path));
    }
    return make_ok();
}
