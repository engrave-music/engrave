#include <engrave/fs.h>
#ifdef _WIN32
#include <engrave/fs_win32.h>
#endif

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

#include <loia/array.h>
#include <loia/fmt.h>
#include <loia/utility.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif

namespace engrave::fs {
namespace {

constexpr bool is_sep(char c) noexcept {
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

constexpr bool is_ascii_alpha(char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

constexpr char ascii_lower(char c) noexcept { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool has_nul(loia::StrView s) noexcept { return s.contains('\0'); }

loia::Unexpected<Error> make_errc(std::errc ec, loia::String message = {}) {
    const std::error_code code = std::make_error_code(ec);
    if (message.empty()) {
        const std::string std_msg = code.message();
        message = loia::String(std_msg.data(), std_msg.size());
    }
    return loia::Unexpected(Error{code, loia::move(message)});
}

loia::Unexpected<Error> make_errno_error(int err, loia::StrView context = {}) {
    const std::error_code code(err, std::generic_category());
    const std::string std_msg = code.message();
    loia::String msg(std_msg.data(), std_msg.size());
    if (!context.empty()) {
        msg = loia::format("{}: {}", context, msg);
    }
    return loia::Unexpected(Error{code, loia::move(msg)});
}

// Root geometry of a path slice:
//   [0, root_name_end)        = root_name ("C:" or "//server")
//   [root_name_end, root_end) = root_directory ("/" or "\\")
struct RootSpan {
    loia::usize root_name_end = 0;
    loia::usize root_end = 0;
    bool is_unc = false;
    bool has_unc_share = false;
};

RootSpan parse_root(loia::StrView path) noexcept {
    RootSpan r;
#ifdef _WIN32
    if (path.size() >= 2 && is_ascii_alpha(path[0]) && path[1] == ':') {
        r.root_name_end = 2;
        r.root_end = 2;
        if (path.size() > 2 && is_sep(path[2])) {
            r.root_end = 3;
            while (r.root_end < path.size() && is_sep(path[r.root_end])) ++r.root_end;
        }
        return r;
    }
    if (path.size() >= 2 && is_sep(path[0]) && is_sep(path[1]) && (path.size() == 2 || !is_sep(path[2]))) {
        // UNC root name: "//server/share" (or "\\server\\share"), followed by optional root directory "/".
        loia::usize i = 2;
        while (i < path.size() && !is_sep(path[i])) ++i;
        r.is_unc = true;
        loia::usize after_server_sep = i;
        while (after_server_sep < path.size() && is_sep(path[after_server_sep])) ++after_server_sep;
        if (i > 2 && after_server_sep > i && after_server_sep < path.size()) {
            loia::usize share_end = after_server_sep;
            while (share_end < path.size() && !is_sep(path[share_end])) ++share_end;
            r.root_name_end = share_end;
            r.root_end = share_end;
            r.has_unc_share = true;
            if (share_end < path.size() && is_sep(path[share_end])) {
                r.root_end = share_end + 1;
                while (r.root_end < path.size() && is_sep(path[r.root_end])) ++r.root_end;
            }
        } else {
            r.root_name_end = i;
            r.root_end = after_server_sep;
        }
        return r;
    }
    if (!path.empty() && is_sep(path[0])) {
        r.root_end = 1;
        while (r.root_end < path.size() && is_sep(path[r.root_end])) ++r.root_end;
        return r;
    }
#else
    if (!path.empty() && path[0] == '/') {
        r.root_end = 1;
        while (r.root_end < path.size() && path[r.root_end] == '/') ++r.root_end;
    }
#endif
    return r;
}

// Strips trailing separators from non-root paths so symlink-sensitive APIs
// operate on the link itself rather than following ".../dir_link/" into its target.
loia::StrView strip_non_root_trailing_seps(loia::StrView path) noexcept {
    const RootSpan r = parse_root(path);
    while (path.size() > r.root_end && is_sep(path.back())) {
        path.remove_suffix(1);
    }
    return path;
}

bool component_equal(loia::StrView a, loia::StrView b) noexcept {
#ifdef _WIN32
    if (a.size() != b.size()) return false;
    for (loia::usize i = 0; i < a.size(); ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return false;
    }
    return true;
#else
    return a == b;
#endif
}

bool roots_equal(loia::StrView p1, const RootSpan &r1, loia::StrView p2, const RootSpan &r2) noexcept {
    if (r1.is_unc != r2.is_unc) return false;
    if (r1.is_unc) {
        if (r1.has_unc_share != r2.has_unc_share) return false;
        const auto split_unc = [](loia::StrView s) noexcept -> loia::Pair<loia::StrView, loia::StrView> {
            loia::usize i = 2;
            while (i < s.size() && !is_sep(s[i])) ++i;
            const loia::StrView server = s.substr(2, i - 2);
            while (i < s.size() && is_sep(s[i])) ++i;
            return {server, s.substr(i)};
        };
        const auto [s1, sh1] = split_unc(p1.substr(0, r1.root_name_end));
        const auto [s2, sh2] = split_unc(p2.substr(0, r2.root_name_end));
        return component_equal(s1, s2) && component_equal(sh1, sh2);
    }
    const loia::StrView rn1 = p1.substr(0, r1.root_name_end);
    const loia::StrView rn2 = p2.substr(0, r2.root_name_end);
    const bool rd1 = r1.root_end > r1.root_name_end;
    const bool rd2 = r2.root_end > r2.root_name_end;
    return component_equal(rn1, rn2) && rd1 == rd2;
}

loia::Vec<loia::StrView> split_components(loia::StrView path, RootSpan &root) {
    root = parse_root(path);
    loia::Vec<loia::StrView> parts;
    loia::usize i = root.root_end;
    while (i < path.size()) {
        while (i < path.size() && is_sep(path[i])) ++i;
        if (i >= path.size()) break;
        loia::usize j = i;
        while (j < path.size() && !is_sep(path[j])) ++j;
        parts.push_back(path.substr(i, j - i));
        i = j;
    }
    return parts;
}

#ifdef _WIN32

struct Win32ErrorCategory final : std::error_category {
    const char *name() const noexcept override { return "engrave.win32"; }

    std::string message(int ev) const override {
        wchar_t *buf = nullptr;
        const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
        const DWORD len = FormatMessageW(flags, nullptr, static_cast<DWORD>(ev), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                         reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
        if (len == 0 || !buf) {
            const loia::String msg = loia::format("Win32 error {}", static_cast<unsigned long>(static_cast<DWORD>(ev)));
            return std::string(msg.data(), msg.size());
        }
        std::wstring_view wide(buf, len);
        while (!wide.empty() && (wide.back() == L'\r' || wide.back() == L'\n' || wide.back() == L' ')) {
            wide.remove_suffix(1);
        }
        std::string out;
        if (auto converted = from_wide(wide)) {
            out.assign(converted->data(), converted->size());
        } else {
            const loia::String msg = loia::format("Win32 error {}", static_cast<unsigned long>(static_cast<DWORD>(ev)));
            out.assign(msg.data(), msg.size());
        }
        LocalFree(buf);
        return out;
    }

    std::error_condition default_error_condition(int ev) const noexcept override {
        switch (static_cast<DWORD>(ev)) {
            case ERROR_FILE_NOT_FOUND:
            case ERROR_PATH_NOT_FOUND:
            case ERROR_INVALID_DRIVE:
            case ERROR_BAD_NETPATH:
            case ERROR_BAD_NET_NAME: return std::errc::no_such_file_or_directory;
            case ERROR_DIRECTORY: return std::errc::not_a_directory;
            case ERROR_ACCESS_DENIED:
            case ERROR_SHARING_VIOLATION:
            case ERROR_LOCK_VIOLATION:
            case ERROR_PRIVILEGE_NOT_HELD:
            case ERROR_WRITE_PROTECT: return std::errc::permission_denied;
            case ERROR_ALREADY_EXISTS:
            case ERROR_FILE_EXISTS: return std::errc::file_exists;
            case ERROR_DIR_NOT_EMPTY: return std::errc::directory_not_empty;
            case ERROR_INVALID_NAME:
            case ERROR_INVALID_PARAMETER:
            case ERROR_BAD_PATHNAME:
            case ERROR_FILENAME_EXCED_RANGE: return std::errc::invalid_argument;
            case ERROR_NO_UNICODE_TRANSLATION: return std::errc::illegal_byte_sequence;
            case ERROR_NOT_SAME_DEVICE: return std::errc::cross_device_link;
            case ERROR_DISK_FULL:
            case ERROR_HANDLE_DISK_FULL: return std::errc::no_space_on_device;
            case ERROR_TOO_MANY_OPEN_FILES: return std::errc::too_many_files_open;
            case ERROR_CANT_RESOLVE_FILENAME: return std::errc::too_many_symbolic_link_levels;
            case ERROR_NOT_ENOUGH_MEMORY:
            case ERROR_OUTOFMEMORY: return std::errc::not_enough_memory;
            default: return std::system_category().default_error_condition(ev);
        }
    }
};

const std::error_category &win32_category() noexcept {
    static const Win32ErrorCategory category;
    return category;
}

loia::Unexpected<Error> make_win32_error(DWORD err, loia::StrView context = {}) {
    const std::error_code code(static_cast<int>(err), win32_category());
    const std::string std_msg = code.message();
    loia::String msg(std_msg.data(), std_msg.size());
    if (!context.empty()) {
        msg = loia::format("{}: {}", context, msg);
    }
    return loia::Unexpected(Error{code, loia::move(msg)});
}

bool is_win32_not_found(DWORD err) noexcept {
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND || err == ERROR_INVALID_DRIVE || err == ERROR_BAD_NETPATH ||
           err == ERROR_BAD_NET_NAME;
}

struct WinHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit WinHandle(HANDLE h) noexcept : value(h) {}

    ~WinHandle() noexcept {
        if (value != INVALID_HANDLE_VALUE && value != nullptr) CloseHandle(value);
    }

    WinHandle(const WinHandle &) = delete;
    WinHandle &operator=(const WinHandle &) = delete;
};

struct FindHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit FindHandle(HANDLE h) noexcept : value(h) {}

    ~FindHandle() noexcept {
        if (value != INVALID_HANDLE_VALUE) FindClose(value);
    }

    FindHandle(const FindHandle &) = delete;
    FindHandle &operator=(const FindHandle &) = delete;
};

Result<std::wstring> to_win32_path(loia::StrView utf8) { return to_native_wide(utf8); }

std::wstring strip_trailing_sep_for_find(std::wstring path) {
    while (path.size() > 1 && path.back() == L'\\') {
        if (path.size() == 3 && path[1] == L':') break; // "C:\"
        path.pop_back();
    }
    return path;
}

bool is_reparse_symlink_tag(DWORD tag) noexcept { return tag == IO_REPARSE_TAG_SYMLINK || tag == IO_REPARSE_TAG_MOUNT_POINT; }

bool is_reparse_symlink_path(const std::wstring &wpath) noexcept {
    const std::wstring probe = strip_trailing_sep_for_find(wpath);
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileExW(probe.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_tag(fd.dwReserved0);
}

loia::u32 perms_from_win32_attrs(DWORD attrs) noexcept {
    const bool dir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool ro = (attrs & FILE_ATTRIBUTE_READONLY) != 0;
    if (dir) return ro ? 0555u : 0777u;
    return ro ? 0444u : 0666u;
}

loia::i64 filetime_to_unix_sec(const FILETIME &ft) noexcept {
    ULARGE_INTEGER ui{};
    ui.LowPart = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;
    constexpr loia::u64 k_epoch_diff = 116444736000000000ULL;
    if (ui.QuadPart >= k_epoch_diff) {
        return static_cast<loia::i64>((ui.QuadPart - k_epoch_diff) / 10000000ULL);
    }
    return -static_cast<loia::i64>((k_epoch_diff - ui.QuadPart + 9999999ULL) / 10000000ULL);
}

std::wstring strip_win32_device_prefix(std::wstring_view path) {
    if (path.starts_with(L"\\\\?\\UNC\\") || path.starts_with(L"\\??\\UNC\\")) {
        std::wstring result = L"\\\\";
        result.append(path.substr(8));
        return result;
    }
    if (path.starts_with(L"\\\\?\\") || path.starts_with(L"\\??\\")) {
        return std::wstring(path.substr(4));
    }
    return std::wstring(path);
}

// Mirrors the documented Windows REPARSE_DATA_BUFFER layout without requiring DDK headers.
struct ReparseDataBuffer {
    ULONG reparse_tag;
    USHORT reparse_data_length;
    USHORT reserved;

    union {
        struct {
            USHORT substitute_name_offset;
            USHORT substitute_name_length;
            USHORT print_name_offset;
            USHORT print_name_length;
            ULONG flags;
            WCHAR path_buffer[1];
        } symbolic_link_reparse_buffer;

        struct {
            USHORT substitute_name_offset;
            USHORT substitute_name_length;
            USHORT print_name_offset;
            USHORT print_name_length;
            WCHAR path_buffer[1];
        } mount_point_reparse_buffer;
    };
};

#else

FileStatus status_from_stat(const struct stat &st) noexcept {
    FileStatus out;
    out.perms = static_cast<loia::u32>(st.st_mode & 0777u);
    if (S_ISREG(st.st_mode)) {
        out.type = FileType::REGULAR;
    } else if (S_ISDIR(st.st_mode)) {
        out.type = FileType::DIRECTORY;
    } else if (S_ISLNK(st.st_mode)) {
        out.type = FileType::SYMLINK;
    } else {
        out.type = FileType::OTHER;
    }
    return out;
}

#endif

} // namespace

// ---------------------------------------------------------------------------
// UTF-8 validation & Windows wide bridge
// ---------------------------------------------------------------------------

bool is_valid_utf8(loia::StrView text) noexcept {
    const auto *data = reinterpret_cast<const unsigned char *>(text.data());
    const loia::usize n = text.size();
    for (loia::usize i = 0; i < n;) {
        const unsigned char b0 = data[i];
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        if (b0 >= 0xC2u && b0 <= 0xDFu) {
            if (i + 1 >= n || (data[i + 1] & 0xC0u) != 0x80u) return false;
            i += 2;
            continue;
        }
        if (b0 >= 0xE0u && b0 <= 0xEFu) {
            if (i + 2 >= n) return false;
            const unsigned char b1 = data[i + 1];
            const unsigned char b2 = data[i + 2];
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return false;
            if (b0 == 0xE0u && b1 < 0xA0u) return false;  // overlong
            if (b0 == 0xEDu && b1 >= 0xA0u) return false; // UTF-16 surrogates
            i += 3;
            continue;
        }
        if (b0 >= 0xF0u && b0 <= 0xF4u) {
            if (i + 3 >= n) return false;
            const unsigned char b1 = data[i + 1];
            const unsigned char b2 = data[i + 2];
            const unsigned char b3 = data[i + 3];
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return false;
            if (b0 == 0xF0u && b1 < 0x90u) return false; // overlong
            if (b0 == 0xF4u && b1 > 0x8Fu) return false; // > U+10FFFF
            i += 4;
            continue;
        }
        return false;
    }
    return true;
}

#ifdef _WIN32

Result<std::wstring> to_wide(loia::StrView utf8) {
    if (has_nul(utf8)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    if (utf8.empty()) return std::wstring{};
    if (utf8.size() > static_cast<loia::usize>(std::numeric_limits<int>::max())) {
        return make_errc(std::errc::invalid_argument, "path exceeds maximum length");
    }
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return make_win32_error(GetLastError(), "invalid UTF-8 path");
    std::wstring result(static_cast<loia::usize>(needed), L'\0');
    const int written =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), result.data(), needed);
    if (written <= 0) return make_win32_error(GetLastError(), "invalid UTF-8 path");
    return result;
}

Result<loia::String> from_wide(std::wstring_view wide) {
    if (wide.find(L'\0') != std::wstring_view::npos) {
        return make_errc(std::errc::invalid_argument, "wide path contains NUL character");
    }
    if (wide.empty()) return loia::String{};
    if (wide.size() > static_cast<loia::usize>(std::numeric_limits<int>::max())) {
        return make_errc(std::errc::invalid_argument, "wide path exceeds maximum length");
    }
    const int needed =
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return make_win32_error(GetLastError(), "path contains invalid UTF-16");
    loia::String result = loia::String::repeated('\0', static_cast<loia::usize>(needed));
    const int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), result.data(),
                                            needed, nullptr, nullptr);
    if (written <= 0) return make_win32_error(GetLastError(), "path contains invalid UTF-16");
    return result;
}

Result<std::wstring> to_native_wide(loia::StrView utf8) {
    auto wide = to_wide(utf8);
    if (!wide) return loia::Unexpected(loia::move(wide.error()));
    if (wide->empty()) return wide;
    if (wide->starts_with(L"\\\\?\\") || wide->starts_with(L"\\\\.\\")) {
        return wide;
    }
    for (wchar_t &c : *wide) {
        if (c == L'/') c = L'\\';
    }
    if (wide->size() >= 248) {
        // Win32 disables lexical normalization once '\\?\' is prepended, so resolve
        // relative segments / '.' / '..' / duplicate separators first via GetFullPathNameW.
        const DWORD needed = GetFullPathNameW(wide->c_str(), 0, nullptr, nullptr);
        if (needed > 0) {
            std::wstring full(static_cast<loia::usize>(needed), L'\0');
            const DWORD written = GetFullPathNameW(wide->c_str(), needed, full.data(), nullptr);
            if (written > 0 && written < needed) {
                full.resize(static_cast<loia::usize>(written));
                *wide = loia::move(full);
            }
        }
        if (wide->size() >= 248 && !wide->starts_with(L"\\\\?\\") && !wide->starts_with(L"\\\\.\\")) {
            if (wide->size() >= 3 && ((wide->at(0) >= L'A' && wide->at(0) <= L'Z') || (wide->at(0) >= L'a' && wide->at(0) <= L'z')) &&
                wide->at(1) == L':' && wide->at(2) == L'\\') {
                wide->insert(0, L"\\\\?\\");
            } else if (wide->starts_with(L"\\\\")) {
                wide->erase(0, 2);
                wide->insert(0, L"\\\\?\\UNC\\");
            }
        }
    }
    return wide;
}

#endif

// ---------------------------------------------------------------------------
// Pure lexical path operations
// ---------------------------------------------------------------------------

loia::String to_generic(loia::StrView path) {
    loia::String result(path);
#ifdef _WIN32
    for (char &c : result) {
        if (c == '\\') c = '/';
    }
#endif
    return result;
}

bool is_absolute(loia::StrView path) noexcept {
    const RootSpan r = parse_root(path);
#ifdef _WIN32
    return r.is_unc ? r.has_unc_share : (r.root_name_end > 0 && r.root_end > r.root_name_end);
#else
    return r.root_end > 0;
#endif
}

bool has_root_name(loia::StrView path) noexcept { return parse_root(path).root_name_end > 0; }

bool has_root_directory(loia::StrView path) noexcept {
    const RootSpan r = parse_root(path);
    return r.root_end > r.root_name_end;
}

loia::String join(loia::StrView base_dir, loia::StrView child) {
    if (child.empty()) return loia::String(base_dir);
    if (base_dir.empty() || is_absolute(child)) return loia::String(child);
#ifdef _WIN32
    if (has_root_name(child)) return loia::String(child);
    if (has_root_directory(child)) {
        const RootSpan base_root = parse_root(base_dir);
        if (base_root.root_name_end > 0) {
            loia::String result(base_dir.substr(0, base_root.root_name_end));
            result.append(child);
            return result;
        }
        return loia::String(child);
    }
#endif
    loia::String result;
    result.reserve(base_dir.size() + 1 + child.size());
    result.append(base_dir);
#ifdef _WIN32
    const bool needs_sep = !is_sep(result.back()) && !(result.size() == 2 && is_ascii_alpha(result[0]) && result[1] == ':');
#else
    const bool needs_sep = !is_sep(result.back());
#endif
    if (needs_sep) result.push_back('/');
    result.append(child);
    return result;
}

loia::String join(loia::StrView a, loia::StrView b, loia::StrView c) { return join(join(a, b), c); }

loia::StrView parent_path(loia::StrView path) noexcept {
    if (path.empty()) return {};
    const RootSpan r = parse_root(path);
    if (r.root_end == path.size()) return path; // Root fixpoint ("/", "C:/", "C:", "//server/").
    loia::usize end = path.size();
    if (is_sep(path[end - 1])) {
        // Trailing separator: strip the trailing separators (matches std::filesystem::path::parent_path).
        while (end > r.root_end && is_sep(path[end - 1])) --end;
        return path.substr(0, end);
    }
    // Strip final filename component.
    while (end > r.root_end && !is_sep(path[end - 1])) --end;
    if (end == r.root_end) {
        return path.substr(0, r.root_end);
    }
    // Strip separator(s) preceding the removed filename.
    while (end > r.root_end && is_sep(path[end - 1])) --end;
    return path.substr(0, end);
}

loia::StrView filename(loia::StrView path) noexcept {
    if (path.empty()) return {};
    const RootSpan r = parse_root(path);
    if (r.root_end == path.size()) return {};
    if (is_sep(path.back())) return {};
    loia::usize pos = path.size();
    while (pos > r.root_end && !is_sep(path[pos - 1])) --pos;
    return path.substr(pos);
}

loia::StrView extension(loia::StrView path) noexcept {
    const loia::StrView fn = filename(path);
    if (fn.empty() || fn == "." || fn == "..") return {};
    const auto dot = fn.rfind('.');
    if (!dot || *dot == 0) return {};
    return fn.substr(*dot);
}

loia::StrView stem(loia::StrView path) noexcept {
    const loia::StrView fn = filename(path);
    const loia::StrView ext = extension(path);
    return fn.substr(0, fn.size() - ext.size());
}

loia::String lexically_normal(loia::StrView path) {
    if (path.empty()) return {};
    const loia::String generic = to_generic(path);
    const RootSpan r = parse_root(generic);
    const loia::StrView root_name = generic.view().substr(0, r.root_name_end);
    const bool has_root_dir = r.root_end > r.root_name_end;

    loia::Vec<loia::StrView> components;
    loia::usize i = r.root_end;
    while (i < generic.size()) {
        while (i < generic.size() && generic[i] == '/') ++i;
        if (i >= generic.size()) break;
        loia::usize j = i;
        while (j < generic.size() && generic[j] != '/') ++j;
        const loia::StrView part = generic.view().substr(i, j - i);
        i = j;
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (!components.empty() && components.back() != "..") {
                components.pop_back();
            } else if (!has_root_dir && !r.is_unc) {
                components.push_back(part);
            }
        } else {
            components.push_back(part);
        }
    }

    loia::String result;
    result.reserve(generic.size());
    if (r.is_unc && r.has_unc_share) {
        loia::usize s_end = 2;
        while (s_end < r.root_name_end && generic[s_end] != '/') ++s_end;
        loia::usize sh_start = s_end;
        while (sh_start < r.root_name_end && generic[sh_start] == '/') ++sh_start;
        result.append("//");
        result.append(generic.view().substr(2, s_end - 2));
        result.push_back('/');
        result.append(generic.view().substr(sh_start, r.root_name_end - sh_start));
        if (!components.empty()) result.push_back('/');
    } else {
        result.append(root_name);
        if (has_root_dir) result.push_back('/');
    }
    for (loia::usize k = 0; k < components.size(); ++k) {
        if (k > 0) result.push_back('/');
        result.append(components[k]);
    }
    if (result.empty()) return ".";
    return result;
}

loia::String lexically_relative(loia::StrView path, loia::StrView base_dir) {
    const loia::String norm_p = lexically_normal(path);
    const loia::String norm_b = lexically_normal(base_dir);
    RootSpan rp{}, rb{};
    const auto cp = split_components(norm_p, rp);
    const auto cb = split_components(norm_b, rb);
    if (!roots_equal(norm_p, rp, norm_b, rb)) return {};

    loia::usize common = 0;
    while (common < cp.size() && common < cb.size() && component_equal(cp[common], cb[common])) {
        ++common;
    }

    // Check for unresolvable ".." in remaining base.
    int up = 0;
    for (loia::usize i = common; i < cb.size(); ++i) {
        if (cb[i] == "..") {
            --up;
        } else if (cb[i] != ".") {
            ++up;
        }
    }
    if (up < 0) return {};

    loia::String result;
    for (int k = 0; k < up; ++k) {
        if (!result.empty()) result.push_back('/');
        result.append("..");
    }
    for (loia::usize i = common; i < cp.size(); ++i) {
        if (cp[i] == ".") continue;
        if (!result.empty()) result.push_back('/');
        result.append(cp[i]);
    }
    if (result.empty()) return ".";
    return result;
}

bool is_path_prefix(loia::StrView prefix, loia::StrView path) noexcept {
    RootSpan rp{}, rt{};
    const auto cp = split_components(prefix, rp);
    const auto ct = split_components(path, rt);
    if (!roots_equal(prefix, rp, path, rt)) return false;
    if (cp.size() > ct.size()) return false;
    for (loia::usize i = 0; i < cp.size(); ++i) {
        if (!component_equal(cp[i], ct[i])) return false;
    }
    return true;
}

bool path_equal(loia::StrView lhs, loia::StrView rhs) noexcept { return is_path_prefix(lhs, rhs) && is_path_prefix(rhs, lhs); }

// ---------------------------------------------------------------------------
// Path resolution
// ---------------------------------------------------------------------------

Result<loia::String> current_path() {
#ifdef _WIN32
    DWORD needed = GetCurrentDirectoryW(0, nullptr);
    if (needed == 0) return make_win32_error(GetLastError(), "GetCurrentDirectoryW failed");
    std::wstring buf(static_cast<loia::usize>(needed), L'\0');
    DWORD written = GetCurrentDirectoryW(needed, buf.data());
    if (written == 0 || written >= needed) return make_win32_error(GetLastError(), "GetCurrentDirectoryW failed");
    buf.resize(static_cast<loia::usize>(written));
    auto utf8 = from_wide(buf);
    if (!utf8) return loia::Unexpected(loia::move(utf8.error()));
    return to_generic(*utf8);
#else
    loia::Vec<char> buf(512);
    for (;;) {
        if (::getcwd(buf.data(), buf.size()) != nullptr) {
            return loia::String(buf.data());
        }
        if (errno != ERANGE) return make_errno_error(errno, "getcwd failed");
        if (buf.size() >= 1024u * 1024u) return make_errc(std::errc::filename_too_long, "current working directory path too long");
        buf.resize(buf.size() * 2);
    }
#endif
}

Result<loia::String> temp_directory_path() {
#ifdef _WIN32
    std::wstring buf(MAX_PATH + 2, L'\0');
    for (;;) {
        const DWORD len = GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
        if (len == 0) return make_win32_error(GetLastError(), "GetTempPathW failed");
        if (len < buf.size()) {
            buf.resize(static_cast<loia::usize>(len));
            break;
        }
        buf.resize(static_cast<loia::usize>(len) + 1);
    }
    auto utf8 = from_wide(buf);
    if (!utf8) return loia::Unexpected(loia::move(utf8.error()));
    loia::String result = to_generic(*utf8);
    while (result.size() > 1 && result.back() == '/') {
        if (result.size() == 3 && result[1] == ':') break;
        result.pop_back();
    }
    return result;
#else
    for (const char *var : {"TMPDIR", "TMP", "TEMP", "TEMPDIR"}) {
        if (const char *val = std::getenv(var); val && *val) {
            loia::String candidate(val);
            while (candidate.size() > 1 && candidate.back() == '/') candidate.pop_back();
            if (is_directory(candidate)) return candidate;
        }
    }
    if (is_directory("/tmp")) return loia::String("/tmp");
    return make_errc(std::errc::no_such_file_or_directory, "cannot locate temporary directory");
#endif
}

Result<loia::String> absolute(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_wide(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    DWORD needed = GetFullPathNameW(wpath->c_str(), 0, nullptr, nullptr);
    if (needed == 0) return make_win32_error(GetLastError(), "GetFullPathNameW failed");
    std::wstring buf(static_cast<loia::usize>(needed), L'\0');
    DWORD written = GetFullPathNameW(wpath->c_str(), needed, buf.data(), nullptr);
    if (written == 0 || written >= needed) return make_win32_error(GetLastError(), "GetFullPathNameW failed");
    buf.resize(static_cast<loia::usize>(written));
    auto utf8 = from_wide(buf);
    if (!utf8) return loia::Unexpected(loia::move(utf8.error()));
    return to_generic(*utf8);
#else
    if (is_absolute(path)) return loia::String(path);
    auto cwd = current_path();
    if (!cwd) return loia::Unexpected(loia::move(cwd.error()));
    return join(*cwd, path);
#endif
}

Result<loia::String> canonical(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::no_such_file_or_directory, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) {
        return make_win32_error(GetLastError(), "canonical failed");
    }
    DWORD needed = GetFinalPathNameByHandleW(handle.value, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (needed == 0) return make_win32_error(GetLastError(), "GetFinalPathNameByHandleW failed");
    std::wstring buf(static_cast<loia::usize>(needed), L'\0');
    DWORD written = GetFinalPathNameByHandleW(handle.value, buf.data(), needed, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (written == 0 || written >= needed) return make_win32_error(GetLastError(), "GetFinalPathNameByHandleW failed");
    buf.resize(static_cast<loia::usize>(written));
    const std::wstring stripped = strip_win32_device_prefix(buf);
    auto utf8 = from_wide(stripped);
    if (!utf8) return loia::Unexpected(loia::move(utf8.error()));
    return to_generic(*utf8);
#else
    const loia::String input(path);
    char *resolved = ::realpath(input.c_str(), nullptr);
    if (!resolved) return make_errno_error(errno, "realpath failed");
    loia::String out(resolved);
    std::free(resolved);
    return out;
#endif
}

Result<loia::String> weakly_canonical(loia::StrView path) {
    if (path.empty()) return loia::String{};
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");

    // Build an un-normalized absolute path so symlinks are expanded before collapsing "..".
    loia::String unnormalized;
#ifdef _WIN32
    if (is_absolute(path)) {
        unnormalized = to_generic(path);
    } else if (has_root_name(path)) {
        const RootSpan r = parse_root(path);
        const loia::String drive_dot = loia::String(path.substr(0, r.root_name_end)) + ".";
        auto drive_cwd = absolute(drive_dot);
        if (!drive_cwd) return loia::Unexpected(loia::move(drive_cwd.error()));
        unnormalized = join(*drive_cwd, to_generic(path.substr(r.root_end)));
    } else if (has_root_directory(path)) {
        auto cwd = current_path();
        if (!cwd) return loia::Unexpected(loia::move(cwd.error()));
        const RootSpan cwd_root = parse_root(*cwd);
        unnormalized = loia::String(cwd->view().substr(0, cwd_root.root_name_end)) + to_generic(path);
    } else {
        auto cwd = current_path();
        if (!cwd) return loia::Unexpected(loia::move(cwd.error()));
        unnormalized = join(*cwd, to_generic(path));
    }
#else
    if (is_absolute(path)) {
        unnormalized.assign(path);
    } else {
        auto cwd = current_path();
        if (!cwd) return loia::Unexpected(loia::move(cwd.error()));
        unnormalized = join(*cwd, path);
    }
#endif

    RootSpan root{};
    const auto parts = split_components(unnormalized, root);
    bool has_dotdot = false;
    for (loia::StrView comp : parts) {
        if (comp == "..") {
            has_dotdot = true;
            break;
        }
    }
#ifdef _WIN32
    // Win32 CreateFileW collapses ".." lexically before following symlinks, so skip the direct fast path when ".." is present.
    const bool allow_direct = !has_dotdot;
#else
    loia::ignore = has_dotdot;
    const bool allow_direct = true;
#endif
    if (allow_direct) {
        if (auto direct = canonical(unnormalized)) {
            return direct;
        } else if (direct.error().code != std::errc::no_such_file_or_directory && direct.error().code != std::errc::not_a_directory) {
            return loia::Unexpected(loia::move(direct.error()));
        }
    }

    // Resolve existing components left-to-right so symlinks expand before any following "..".
    loia::String result(unnormalized.view().substr(0, root.root_end));
    if (root.is_unc && root.has_unc_share && !result.ends_with('/')) {
        result.push_back('/');
    }
    bool scanning = true;
    if (auto canon_root = canonical(result)) {
        result = loia::move(*canon_root);
    } else if (canon_root.error().code == std::errc::no_such_file_or_directory || canon_root.error().code == std::errc::not_a_directory) {
        scanning = false;
    } else {
        return loia::Unexpected(loia::move(canon_root.error()));
    }

    loia::Vec<loia::StrView> tail;
    for (loia::StrView comp : parts) {
        if (scanning) {
            if (comp == ".") continue;
            if (comp == "..") {
                result = loia::String(parent_path(result));
                continue;
            }
            const loia::String candidate = join(result, comp);
            auto resolved = canonical(candidate);
            if (resolved) {
                result = loia::move(*resolved);
                continue;
            }
            if (resolved.error().code != std::errc::no_such_file_or_directory && resolved.error().code != std::errc::not_a_directory) {
                return loia::Unexpected(loia::move(resolved.error()));
            }
            scanning = false;
        }
        tail.push_back(comp);
    }

    for (loia::StrView comp : tail) {
        result = join(result, comp);
    }
    return lexically_normal(result);
}

Result<loia::String> relative(loia::StrView path, loia::StrView base_dir) {
    auto cp = weakly_canonical(path);
    if (!cp) return loia::Unexpected(loia::move(cp.error()));
    auto cb = weakly_canonical(base_dir);
    if (!cb) return loia::Unexpected(loia::move(cb.error()));
    return lexically_relative(*cp, *cb);
}

// ---------------------------------------------------------------------------
// Metadata & directory listing
// ---------------------------------------------------------------------------

Result<FileStatus> symlink_status(loia::StrView path) {
    if (path.empty()) return FileStatus{FileType::NOT_FOUND, 0};
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return FileStatus{FileType::NOT_FOUND, 0};
        return make_win32_error(err, "GetFileAttributesExW failed");
    }
    const loia::u32 perms = perms_from_win32_attrs(info.dwFileAttributes);
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        return FileStatus{FileType::SYMLINK, perms};
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return FileStatus{FileType::DIRECTORY, perms};
    }
    return FileStatus{FileType::REGULAR, perms};
#else
    const loia::String input(path);
    struct stat st{};
    if (::lstat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return FileStatus{FileType::NOT_FOUND, 0};
        return make_errno_error(errno, "lstat failed");
    }
    return status_from_stat(st);
#endif
}

Result<FileStatus> status(loia::StrView path) {
    if (path.empty()) return FileStatus{FileType::NOT_FOUND, 0};
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return FileStatus{FileType::NOT_FOUND, 0};
        return make_win32_error(err, "GetFileAttributesExW failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) {
            const DWORD err = GetLastError();
            if (is_win32_not_found(err) || err == ERROR_CANT_RESOLVE_FILENAME) {
                return FileStatus{FileType::NOT_FOUND, 0};
            }
            return make_win32_error(err, "status symlink follow failed");
        }
        BY_HANDLE_FILE_INFORMATION bhfi{};
        if (!GetFileInformationByHandle(handle.value, &bhfi)) {
            return make_win32_error(GetLastError(), "GetFileInformationByHandle failed");
        }
        const loia::u32 perms = perms_from_win32_attrs(bhfi.dwFileAttributes);
        return FileStatus{(bhfi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? FileType::DIRECTORY : FileType::REGULAR, perms};
    }
    const loia::u32 perms = perms_from_win32_attrs(info.dwFileAttributes);
    return FileStatus{(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? FileType::DIRECTORY : FileType::REGULAR, perms};
#else
    const loia::String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return FileStatus{FileType::NOT_FOUND, 0};
        return make_errno_error(errno, "stat failed");
    }
    return status_from_stat(st);
#endif
}

bool exists(loia::StrView path) noexcept {
    const auto st = status(path);
    return st && st->exists();
}

bool is_regular_file(loia::StrView path) noexcept {
    const auto st = status(path);
    return st && st->is_regular_file();
}

bool is_directory(loia::StrView path) noexcept {
    const auto st = status(path);
    return st && st->is_directory();
}

bool is_symlink(loia::StrView path) noexcept {
    const auto st = symlink_status(path);
    return st && st->is_symlink();
}

Result<loia::u64> file_size(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::no_such_file_or_directory, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        return make_win32_error(GetLastError(), "file_size failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) return make_win32_error(GetLastError(), "file_size failed");
        BY_HANDLE_FILE_INFORMATION bhfi{};
        if (!GetFileInformationByHandle(handle.value, &bhfi)) return make_win32_error(GetLastError(), "file_size failed");
        if ((bhfi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            return make_errc(std::errc::is_a_directory, "cannot query file_size of a directory");
        }
        return (static_cast<loia::u64>(bhfi.nFileSizeHigh) << 32) | bhfi.nFileSizeLow;
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return make_errc(std::errc::is_a_directory, "cannot query file_size of a directory");
    }
    return (static_cast<loia::u64>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
#else
    const loia::String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return make_errno_error(errno, "file_size failed");
    if (S_ISDIR(st.st_mode)) return make_errc(std::errc::is_a_directory, "cannot query file_size of a directory");
    if (!S_ISREG(st.st_mode)) return make_errc(std::errc::not_supported, "not a regular file");
    return static_cast<loia::u64>(st.st_size);
#endif
}

Result<loia::u64> available_space(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::no_such_file_or_directory, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto st = status(path);
    if (!st) return loia::Unexpected(loia::move(st.error()));
    if (!st->exists()) return make_errc(std::errc::no_such_file_or_directory, "path does not exist");
    loia::String target(path);
    if (!st->is_directory()) {
        auto abs = absolute(path);
        if (!abs) return loia::Unexpected(loia::move(abs.error()));
        target.assign(parent_path(*abs));
    }
    auto wpath = to_win32_path(target);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    ULARGE_INTEGER available{};
    if (!GetDiskFreeSpaceExW(wpath->c_str(), &available, nullptr, nullptr)) {
        return make_win32_error(GetLastError(), "GetDiskFreeSpaceExW failed");
    }
    return static_cast<loia::u64>(available.QuadPart);
#else
    const loia::String input(path);
    struct statvfs sv{};
    if (::statvfs(input.c_str(), &sv) != 0) return make_errno_error(errno, "statvfs failed");
    return static_cast<loia::u64>(sv.f_bavail) * static_cast<loia::u64>(sv.f_frsize);
#endif
}

Result<loia::i64> last_write_time_sec(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::no_such_file_or_directory, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        return make_win32_error(GetLastError(), "last_write_time_sec failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) return make_win32_error(GetLastError(), "last_write_time_sec failed");
        BY_HANDLE_FILE_INFORMATION bhfi{};
        if (!GetFileInformationByHandle(handle.value, &bhfi)) return make_win32_error(GetLastError(), "last_write_time_sec failed");
        return filetime_to_unix_sec(bhfi.ftLastWriteTime);
    }
    return filetime_to_unix_sec(info.ftLastWriteTime);
#else
    const loia::String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return make_errno_error(errno, "stat failed");
    return static_cast<loia::i64>(st.st_mtime);
#endif
}

Result<loia::String> read_symlink(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::no_such_file_or_directory, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) return make_win32_error(GetLastError(), "read_symlink failed");
    loia::Array<loia::u8, MAXIMUM_REPARSE_DATA_BUFFER_SIZE> raw{};
    DWORD bytes = 0;
    if (!DeviceIoControl(handle.value, FSCTL_GET_REPARSE_POINT, nullptr, 0, raw.data(), static_cast<DWORD>(raw.size()), &bytes, nullptr)) {
        return make_win32_error(GetLastError(), "FSCTL_GET_REPARSE_POINT failed");
    }
    const auto *rdb = reinterpret_cast<const ReparseDataBuffer *>(raw.data());
    std::wstring_view target_wide;
    if (rdb->reparse_tag == IO_REPARSE_TAG_SYMLINK) {
        const auto &sym = rdb->symbolic_link_reparse_buffer;
        if (sym.print_name_length > 0) {
            target_wide = std::wstring_view(sym.path_buffer + sym.print_name_offset / sizeof(WCHAR), sym.print_name_length / sizeof(WCHAR));
        } else {
            target_wide =
                std::wstring_view(sym.path_buffer + sym.substitute_name_offset / sizeof(WCHAR), sym.substitute_name_length / sizeof(WCHAR));
        }
    } else if (rdb->reparse_tag == IO_REPARSE_TAG_MOUNT_POINT) {
        const auto &mp = rdb->mount_point_reparse_buffer;
        if (mp.print_name_length > 0) {
            target_wide = std::wstring_view(mp.path_buffer + mp.print_name_offset / sizeof(WCHAR), mp.print_name_length / sizeof(WCHAR));
        } else {
            target_wide =
                std::wstring_view(mp.path_buffer + mp.substitute_name_offset / sizeof(WCHAR), mp.substitute_name_length / sizeof(WCHAR));
        }
    } else {
        return make_errc(std::errc::invalid_argument, "not a symbolic link");
    }
    const std::wstring stripped = strip_win32_device_prefix(target_wide);
    auto utf8 = from_wide(stripped);
    if (!utf8) return loia::Unexpected(loia::move(utf8.error()));
    return to_generic(*utf8);
#else
    const loia::String input(path);
    loia::Vec<char> buf(512);
    for (;;) {
        const ssize_t n = ::readlink(input.c_str(), buf.data(), buf.size());
        if (n < 0) return make_errno_error(errno, "readlink failed");
        if (static_cast<loia::usize>(n) < buf.size()) {
            return loia::String(buf.data(), static_cast<loia::usize>(n));
        }
        if (buf.size() >= 1024u * 1024u) return make_errc(std::errc::filename_too_long, "symlink target too long");
        buf.resize(buf.size() * 2);
    }
#endif
}

Result<loia::Vec<DirEntry>> list_directory(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::no_such_file_or_directory, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    const loia::String generic_dir = to_generic(path);
#ifdef _WIN32
    auto wdir = to_win32_path(path);
    if (!wdir) return loia::Unexpected(loia::move(wdir.error()));
    std::wstring pattern = *wdir;
    if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');

    WIN32_FIND_DATAW fd{};
    const FindHandle handle(FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0));
    if (handle.value == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND) return loia::Vec<DirEntry>{};
        return make_win32_error(err, "FindFirstFileExW failed");
    }

    loia::Vec<DirEntry> entries;
    for (;;) {
        const std::wstring_view wname(fd.cFileName);
        if (wname != L"." && wname != L"..") {
            auto name = from_wide(wname);
            if (!name) return loia::Unexpected(loia::move(name.error()));
            FileType type = FileType::REGULAR;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_tag(fd.dwReserved0)) {
                type = FileType::SYMLINK;
            } else if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                type = FileType::DIRECTORY;
            }
            DirEntry entry;
            entry.path = join(generic_dir, *name);
            entry.name = loia::move(*name);
            entry.symlink_type = type;
            entries.push_back(loia::move(entry));
        }
        if (!FindNextFileW(handle.value, &fd)) {
            const DWORD err = GetLastError();
            if (err == ERROR_NO_MORE_FILES) break;
            return make_win32_error(err, "FindNextFileW failed");
        }
    }
    return entries;
#else
    const loia::String input(path);
    DIR *dir = ::opendir(input.c_str());
    if (!dir) return make_errno_error(errno, "opendir failed");

    struct DirGuard {
        DIR *d;

        ~DirGuard() {
            if (d) ::closedir(d);
        }
    } guard{dir};

    loia::Vec<DirEntry> entries;
    for (;;) {
        errno = 0;
        const struct dirent *ent = ::readdir(dir);
        if (!ent) {
            if (errno != 0) return make_errno_error(errno, "readdir failed");
            break;
        }
        const loia::StrView name(ent->d_name);
        if (name == "." || name == "..") continue;
        DirEntry entry;
        entry.name.assign(name);
        entry.path = join(generic_dir, name);
#ifdef DT_UNKNOWN
        switch (ent->d_type) {
            case DT_REG: entry.symlink_type = FileType::REGULAR; break;
            case DT_DIR: entry.symlink_type = FileType::DIRECTORY; break;
            case DT_LNK: entry.symlink_type = FileType::SYMLINK; break;
            case DT_UNKNOWN: {
                auto st = symlink_status(entry.path);
                if (!st) return loia::Unexpected(loia::move(st.error()));
                entry.symlink_type = st->type;
                break;
            }
            default: entry.symlink_type = FileType::OTHER; break;
        }
#else
        auto st = symlink_status(entry.path);
        if (!st) return loia::Unexpected(loia::move(st.error()));
        entry.symlink_type = st->type;
#endif
        entries.push_back(loia::move(entry));
    }
    return entries;
#endif
}

Result<bool> is_empty_directory(loia::StrView path) {
    auto entries = list_directory(path);
    if (!entries) return loia::Unexpected(loia::move(entries.error()));
    return entries->empty();
}

// ---------------------------------------------------------------------------
// Filesystem mutations
// ---------------------------------------------------------------------------

Result<bool> create_directory(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    if (CreateDirectoryW(wpath->c_str(), nullptr)) return true;
    const DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS) {
        auto st = status(path);
        if (st && st->is_directory()) return false;
        return make_errc(std::errc::file_exists, "path already exists and is not a directory");
    }
    return make_win32_error(err, "CreateDirectoryW failed");
#else
    const loia::String input(path);
    if (::mkdir(input.c_str(), 0777) == 0) return true;
    if (errno == EEXIST) {
        auto st = status(path);
        if (st && st->is_directory()) return false;
        return make_errc(std::errc::file_exists, "path already exists and is not a directory");
    }
    return make_errno_error(errno, "mkdir failed");
#endif
}

Result<bool> create_directories(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");

    auto st = status(path);
    if (!st) return loia::Unexpected(loia::move(st.error()));
    if (st->is_directory()) return false;
    if (st->exists()) return make_errc(std::errc::file_exists, "path exists and is not a directory");

    // Trim trailing separators (except root) before recursing up parents.
    loia::String trimmed = to_generic(path);
    const RootSpan r = parse_root(trimmed);
    while (trimmed.size() > r.root_end && trimmed.back() == '/') trimmed.pop_back();
    if (trimmed.size() <= r.root_end) {
        // Root itself does not exist (e.g. nonexistent drive letter).
        return make_errc(std::errc::no_such_file_or_directory, "root directory does not exist");
    }

    const loia::StrView parent = parent_path(trimmed);
    if (!parent.empty() && parent != trimmed) {
        auto parent_res = create_directories(parent);
        if (!parent_res.is_ok()) return loia::Unexpected(loia::move(parent_res.error()));
    }
    return create_directory(trimmed);
}

Result<void> create_symlink(loia::StrView target, loia::StrView link_path, bool target_is_directory) {
    if (target.empty() || link_path.empty()) return make_errc(std::errc::invalid_argument, "empty symlink path");
    if (has_nul(target) || has_nul(link_path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wtarget = is_absolute(target) ? to_native_wide(target) : to_wide(target);
    if (!wtarget) return loia::Unexpected(loia::move(wtarget.error()));
    if (!is_absolute(target)) {
        for (wchar_t &c : *wtarget) {
            if (c == L'/') c = L'\\';
        }
    }
    auto wlink = to_win32_path(link_path);
    if (!wlink) return loia::Unexpected(loia::move(wlink.error()));
    const DWORD base_flags = target_is_directory ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
    if (CreateSymbolicLinkW(wlink->c_str(), wtarget->c_str(), base_flags | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        return {};
    }
    const DWORD err = GetLastError();
    if (err == ERROR_INVALID_PARAMETER && CreateSymbolicLinkW(wlink->c_str(), wtarget->c_str(), base_flags)) {
        return {};
    }
    return make_win32_error(err, "CreateSymbolicLinkW failed");
#else
    loia::ignore = target_is_directory;
    const loia::String t(target);
    const loia::String l(link_path);
    if (::symlink(t.c_str(), l.c_str()) != 0) return make_errno_error(errno, "symlink failed");
    return {};
#endif
}

Result<bool> remove(loia::StrView path) {
    if (path.empty()) return false;
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return false;
        return make_win32_error(err, "remove failed");
    }
    const BOOL ok = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0 ? RemoveDirectoryW(wpath->c_str()) : DeleteFileW(wpath->c_str());
    if (ok) return true;
    const DWORD err = GetLastError();
    if (is_win32_not_found(err)) return false;
    return make_win32_error(err, "remove failed");
#else
    const loia::String input(path);
    if (::unlink(input.c_str()) == 0) return true;
    if (errno == ENOENT) return false;
    if (errno == EISDIR || errno == EPERM) {
        if (::rmdir(input.c_str()) == 0) return true;
        if (errno == ENOENT) return false;
    }
    return make_errno_error(errno, "remove failed");
#endif
}

Result<loia::u64> remove_all(loia::StrView path) {
    if (path.empty()) return 0;
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
    auto st = symlink_status(path);
    if (!st) return loia::Unexpected(loia::move(st.error()));
    if (!st->exists()) return 0;

    loia::u64 count = 0;
    if (st->is_directory()) {
        auto entries = list_directory(path);
        if (!entries) return loia::Unexpected(loia::move(entries.error()));
        for (const auto &entry : *entries) {
            if (entry.symlink_type == FileType::DIRECTORY) {
                auto sub = remove_all(entry.path);
                if (!sub) return loia::Unexpected(loia::move(sub.error()));
                count += *sub;
            } else {
                auto removed = remove(entry.path);
                if (!removed.is_ok()) return loia::Unexpected(loia::move(removed.error()));
                if (*removed) ++count;
            }
        }
    }
    auto removed_self = remove(path);
    if (!removed_self.is_ok()) return loia::Unexpected(loia::move(removed_self.error()));
    if (*removed_self) ++count;
    return count;
}

Result<void> rename(loia::StrView from, loia::StrView to) {
    if (from.empty() || to.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(from) || has_nul(to)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wfrom = to_win32_path(from);
    if (!wfrom) return loia::Unexpected(loia::move(wfrom.error()));
    auto wto = to_win32_path(to);
    if (!wto) return loia::Unexpected(loia::move(wto.error()));
    if (!MoveFileExW(wfrom->c_str(), wto->c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return make_win32_error(GetLastError(), "MoveFileExW failed");
    }
    return {};
#else
    const loia::String src(from);
    const loia::String dst(to);
    if (::rename(src.c_str(), dst.c_str()) != 0) return make_errno_error(errno, "rename failed");
    return {};
#endif
}

Result<void> copy_file(loia::StrView from, loia::StrView to, bool overwrite) {
    if (from.empty() || to.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(from) || has_nul(to)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wfrom = to_win32_path(from);
    if (!wfrom) return loia::Unexpected(loia::move(wfrom.error()));
    auto wto = to_win32_path(to);
    if (!wto) return loia::Unexpected(loia::move(wto.error()));
    if (!CopyFileW(wfrom->c_str(), wto->c_str(), overwrite ? FALSE : TRUE)) {
        return make_win32_error(GetLastError(), "CopyFileW failed");
    }
    return {};
#else
    const loia::String src(from);
    const loia::String dst(to);
    const int in_fd = ::open(src.c_str(), O_RDONLY | O_CLOEXEC);
    if (in_fd < 0) return make_errno_error(errno, "copy_file open source failed");

    struct FdGuard {
        int fd = -1;

        int close() noexcept {
            if (fd < 0) return 0;
            const int rc = ::close(fd);
            fd = -1;
            return rc;
        }

        ~FdGuard() { loia::ignore = close(); }
    } in_guard{in_fd};

    struct stat in_st{};
    if (::fstat(in_fd, &in_st) != 0) return make_errno_error(errno, "copy_file stat source failed");
    if (!S_ISREG(in_st.st_mode)) return make_errc(std::errc::not_supported, "copy_file source is not a regular file");

    // Open without O_TRUNC first so copying a file onto itself (or a hard link to itself)
    // cannot truncate the source before we verify distinct inodes.
    const int out_flags = O_WRONLY | O_CREAT | (overwrite ? 0 : O_EXCL) | O_CLOEXEC;
    const int out_fd = ::open(dst.c_str(), out_flags, in_st.st_mode & 0777u);
    if (out_fd < 0) return make_errno_error(errno, "copy_file open destination failed");
    FdGuard out_guard{out_fd};

    struct stat dst_st{};
    if (::fstat(out_fd, &dst_st) != 0) return make_errno_error(errno, "copy_file stat destination failed");
    if (in_st.st_dev == dst_st.st_dev && in_st.st_ino == dst_st.st_ino) {
        return make_errc(std::errc::file_exists, "copy_file source and destination are the same file");
    }
    if (overwrite && ::ftruncate(out_fd, 0) != 0) {
        return make_errno_error(errno, "copy_file truncate destination failed");
    }

    loia::Array<char, 65536> buf{};
    for (;;) {
        const ssize_t n = ::read(in_fd, buf.data(), buf.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            const int err = errno;
            loia::ignore = out_guard.close();
            ::unlink(dst.c_str());
            return make_errno_error(err, "copy_file read failed");
        }
        if (n == 0) break;
        loia::usize off = 0;
        while (off < static_cast<loia::usize>(n)) {
            const ssize_t w = ::write(out_fd, buf.data() + off, static_cast<loia::usize>(n) - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                const int err = errno;
                loia::ignore = out_guard.close();
                ::unlink(dst.c_str());
                return make_errno_error(err, "copy_file write failed");
            }
            off += static_cast<loia::usize>(w);
        }
    }
    if (out_guard.close() != 0) return make_errno_error(errno, "copy_file close failed");
    return {};
#endif
}

Result<void> resize_file(loia::StrView path, loia::u64 size) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
    if (size > static_cast<loia::u64>(std::numeric_limits<loia::i64>::max())) {
        return make_errc(std::errc::invalid_argument, "resize_file size out of range");
    }
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                       FILE_ATTRIBUTE_NORMAL, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) return make_win32_error(GetLastError(), "resize_file open failed");
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(size);
    if (!SetFilePointerEx(handle.value, pos, nullptr, FILE_BEGIN)) {
        return make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    if (!SetEndOfFile(handle.value)) {
        return make_win32_error(GetLastError(), "SetEndOfFile failed");
    }
    return {};
#else
    const loia::String input(path);
    if (::truncate(input.c_str(), static_cast<off_t>(size)) != 0) {
        return make_errno_error(errno, "truncate failed");
    }
    return {};
#endif
}

Result<void> set_read_only(loia::StrView path, bool read_only) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) return make_win32_error(GetLastError(), "GetFileAttributesW failed");
    const DWORD next = read_only ? (attrs | FILE_ATTRIBUTE_READONLY) : (attrs & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    if (next != attrs && !SetFileAttributesW(wpath->c_str(), next)) {
        return make_win32_error(GetLastError(), "SetFileAttributesW failed");
    }
    return {};
#else
    const loia::String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return make_errno_error(errno, "stat failed");
    mode_t mode = st.st_mode & 07777u;
    if (read_only) {
        mode &= ~static_cast<mode_t>(0222u);
    } else {
        mode |= static_cast<mode_t>(0200u);
    }
    if (::chmod(input.c_str(), mode) != 0) return make_errno_error(errno, "chmod failed");
    return {};
#endif
}

Result<void> set_permissions_all(loia::StrView path) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    return set_read_only(path, false);
#else
    const loia::String input(path);
    if (::chmod(input.c_str(), 0777) != 0) return make_errno_error(errno, "chmod failed");
    return {};
#endif
}

// ---------------------------------------------------------------------------
// Binary File I/O
// ---------------------------------------------------------------------------

File::~File() noexcept {
    if (handle_) {
        std::fclose(handle_);
        handle_ = nullptr;
    }
}

File::File(File &&other) noexcept : handle_(loia::exchange(other.handle_, nullptr)) {}

File &File::operator=(File &&other) noexcept {
    if (this != &other) {
        if (handle_) std::fclose(handle_);
        handle_ = loia::exchange(other.handle_, nullptr);
    }
    return *this;
}

Result<File> File::open(loia::StrView path, OpenMode mode) {
    if (path.empty()) return make_errc(std::errc::invalid_argument, "empty path");
    if (has_nul(path)) return make_errc(std::errc::invalid_argument, "path contains NUL byte");
#ifdef _WIN32
    auto wpath = to_win32_path(path);
    if (!wpath) return loia::Unexpected(loia::move(wpath.error()));
    const wchar_t *wmode = L"rbN";
    switch (mode) {
        case OpenMode::READ: wmode = L"rbN"; break;
        case OpenMode::WRITE_TRUNCATE: wmode = L"wbN"; break;
        case OpenMode::WRITE_APPEND: wmode = L"abN"; break;
    }
    errno = 0;
    std::FILE *fp = _wfopen(wpath->c_str(), wmode);
    if (!fp) return make_errno_error(errno != 0 ? errno : EIO, "cannot open file");
    return File(fp);
#else
    const loia::String input(path);
    int flags = O_CLOEXEC;
    const char *cmode = "rb";
    switch (mode) {
        case OpenMode::READ:
            flags |= O_RDONLY;
            cmode = "rb";
            break;
        case OpenMode::WRITE_TRUNCATE:
            flags |= O_WRONLY | O_CREAT | O_TRUNC;
            cmode = "wb";
            break;
        case OpenMode::WRITE_APPEND:
            flags |= O_WRONLY | O_CREAT | O_APPEND;
            cmode = "ab";
            break;
    }
    const int fd = ::open(input.c_str(), flags, 0666);
    if (fd < 0) return make_errno_error(errno, "cannot open file");
    std::FILE *fp = ::fdopen(fd, cmode);
    if (!fp) {
        const int err = errno;
        ::close(fd);
        return make_errno_error(err, "fdopen failed");
    }
    return File(fp);
#endif
}

Result<loia::usize> File::read(loia::Span<loia::u8> buffer) {
    if (!handle_) return make_errc(std::errc::bad_file_descriptor, "file is not open");
    if (buffer.empty()) return 0;
    errno = 0;
    const loia::usize n = std::fread(buffer.data(), 1, buffer.size(), handle_);
    if (n < buffer.size() && std::ferror(handle_)) {
        return make_errno_error(errno != 0 ? errno : EIO, "file read failed");
    }
    return n;
}

Result<void> File::write_all(loia::Span<const loia::u8> data) {
    if (!handle_) return make_errc(std::errc::bad_file_descriptor, "file is not open");
    if (data.empty()) return {};
    errno = 0;
    const loia::usize written = std::fwrite(data.data(), 1, data.size(), handle_);
    if (written != data.size()) {
        return make_errno_error(errno != 0 ? errno : EIO, "file write failed");
    }
    return {};
}

Result<void> File::seek(loia::u64 offset) {
    if (!handle_) return make_errc(std::errc::bad_file_descriptor, "file is not open");
    if (offset > static_cast<loia::u64>(std::numeric_limits<loia::i64>::max())) {
        return make_errc(std::errc::invalid_argument, "seek offset out of range");
    }
    errno = 0;
#ifdef _WIN32
    const int rc = _fseeki64(handle_, static_cast<__int64>(offset), SEEK_SET);
#else
    const int rc = ::fseeko(handle_, static_cast<off_t>(offset), SEEK_SET);
#endif
    if (rc != 0) return make_errno_error(errno != 0 ? errno : EIO, "file seek failed");
    return {};
}

Result<loia::u64> File::tell() const {
    if (!handle_) return make_errc(std::errc::bad_file_descriptor, "file is not open");
    errno = 0;
#ifdef _WIN32
    const __int64 pos = _ftelli64(handle_);
#else
    const off_t pos = ::ftello(handle_);
#endif
    if (pos < 0) return make_errno_error(errno != 0 ? errno : EIO, "file tell failed");
    return static_cast<loia::u64>(pos);
}

Result<void> File::flush() {
    if (!handle_) return make_errc(std::errc::bad_file_descriptor, "file is not open");
    errno = 0;
    if (std::fflush(handle_) != 0 || std::ferror(handle_)) {
        return make_errno_error(errno != 0 ? errno : EIO, "file flush failed");
    }
    return {};
}

Result<void> File::close() {
    if (!handle_) return {};
    std::FILE *fp = loia::exchange(handle_, nullptr);
    errno = 0;
    const bool flush_failed = std::fflush(fp) != 0;
    const int flush_err = flush_failed ? (errno != 0 ? errno : EIO) : 0;
    const bool had_error = std::ferror(fp) != 0;
    errno = 0;
    const int close_rc = std::fclose(fp);
    const int close_err = close_rc != 0 ? (errno != 0 ? errno : EIO) : 0;
    if (flush_failed) return make_errno_error(flush_err, "file flush failed");
    if (close_rc != 0) return make_errno_error(close_err, "file close failed");
    if (had_error) return make_errc(std::errc::io_error, "file I/O error");
    return {};
}

// ---------------------------------------------------------------------------
// Whole-file binary I/O helpers
// ---------------------------------------------------------------------------

Result<loia::String> read_file_string(loia::StrView path, loia::Optional<loia::u64> max_bytes) {
    auto file = File::open(path, OpenMode::READ);
    if (!file) return loia::Unexpected(loia::move(file.error()));
    loia::String result;
    if (auto sz = file_size(path)) {
        if (max_bytes && *sz > *max_bytes) {
            return make_errc(std::errc::file_too_large, "file exceeds maximum read limit");
        }
        if (*sz <= static_cast<loia::u64>(std::numeric_limits<loia::usize>::max())) {
            result.reserve(static_cast<loia::usize>(*sz));
        }
    }
    loia::Array<loia::u8, 65536> buf{};
    for (;;) {
        auto n = file->read(buf);
        if (!n) return loia::Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        if (max_bytes && (*n > *max_bytes || result.size() > *max_bytes - *n)) {
            return make_errc(std::errc::file_too_large, "file exceeds maximum read limit");
        }
        result.append(reinterpret_cast<const char *>(buf.data()), *n);
    }
    return result;
}

Result<loia::Vec<loia::u8>> read_file_bytes(loia::StrView path, loia::Optional<loia::u64> max_bytes) {
    auto file = File::open(path, OpenMode::READ);
    if (!file) return loia::Unexpected(loia::move(file.error()));
    loia::Vec<loia::u8> result;
    if (auto sz = file_size(path)) {
        if (max_bytes && *sz > *max_bytes) {
            return make_errc(std::errc::file_too_large, "file exceeds maximum read limit");
        }
        if (*sz <= static_cast<loia::u64>(std::numeric_limits<loia::usize>::max())) {
            result.reserve(static_cast<loia::usize>(*sz));
        }
    }
    loia::Array<loia::u8, 65536> buf{};
    for (;;) {
        auto n = file->read(buf);
        if (!n) return loia::Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        if (max_bytes && (*n > *max_bytes || result.size() > *max_bytes - *n)) {
            return make_errc(std::errc::file_too_large, "file exceeds maximum read limit");
        }
        result.append_range(loia::Span<const loia::u8>(buf.data(), *n));
    }
    return result;
}

Result<void> write_file_bytes(loia::StrView path, loia::Span<const loia::u8> data) {
    auto file = File::open(path, OpenMode::WRITE_TRUNCATE);
    if (!file) return loia::Unexpected(loia::move(file.error()));
    if (auto ok = file->write_all(data); !ok) return loia::Unexpected(loia::move(ok.error()));
    return file->close();
}

Result<void> write_file_string(loia::StrView path, loia::StrView data) {
    return write_file_bytes(path, loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(data.data()), data.size()));
}

} // namespace engrave::fs
