#include <engrave/fs.h>

#include <loia/array.h>
#include <loia/fmt.h>
#include <loia/rng.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#ifndef _WIN32
#include <unistd.h>
#endif

#include <loia/test.h>

namespace {
namespace efs = engrave::fs;

struct TempDir {
    loia::String path;

    TempDir() {
        auto temp = efs::temp_directory_path();
        CHECK(temp, "{}", (temp ? "" : temp.error().message.c_str()));
        auto rng = loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(reinterpret_cast<loia::usize>(this)));
        for (int i = 0; i < 32; ++i) {
            const loia::String candidate = efs::join(*temp, loia::format("engrave-fs-test-{}-{}", rng.next_u32(), rng.next_u32()));
            auto created = efs::create_directory(candidate);
            if (created.is_ok() && *created) {
                path = candidate;
                return;
            }
        }
        CHECK(false, "failed to allocate temp test directory");
    }

    ~TempDir() {
        if (!path.empty()) {
            loia::ignore = efs::remove_all(path);
        }
    }

    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
};

TEST("EngraveFs/Utf8Validation") {
    CHECK(efs::is_valid_utf8(""));
    CHECK(efs::is_valid_utf8("ascii/path.mscz"));
    CHECK(efs::is_valid_utf8("score-\xE9\x9F\xB3\xE6\xA5\xBD-\xF0\x9D\x84\x9E.mscx"));
    CHECK(!efs::is_valid_utf8("\x80"));
    CHECK(!efs::is_valid_utf8("\xC0\xAF"));         // overlong '/'
    CHECK(!efs::is_valid_utf8("\xED\xA0\x80"));     // UTF-16 high surrogate
    CHECK(!efs::is_valid_utf8("\xF4\x90\x80\x80")); // > U+10FFFF
    CHECK(!efs::is_valid_utf8("\xE2\x82"));         // truncated 3-byte
}

#ifdef _WIN32
bool wide_eq(const efs::WideString &lhs, const wchar_t *rhs) {
    loia::usize n = 0;
    while (rhs[n] != L'\0') ++n;
    if (lhs.size() != n) return false;
    for (loia::usize i = 0; i < n; ++i) {
        if (lhs[i] != rhs[i]) return false;
    }
    return true;
}

bool wide_starts_with(const efs::WideString &haystack, const wchar_t *prefix) {
    loia::usize n = 0;
    while (prefix[n] != L'\0') ++n;
    if (haystack.size() < n) return false;
    for (loia::usize i = 0; i < n; ++i) {
        if (haystack[i] != prefix[i]) return false;
    }
    return true;
}

bool wide_contains(const efs::WideString &haystack, const wchar_t *needle) {
    loia::usize n = 0;
    while (needle[n] != L'\0') ++n;
    if (n == 0) return true;
    if (haystack.size() < n) return false;
    for (loia::usize i = 0; i + n <= haystack.size(); ++i) {
        bool match = true;
        for (loia::usize j = 0; j < n; ++j) {
            if (haystack[i + j] != needle[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

TEST("EngraveFs/WindowsWideRoundTripAndSurrogateRejection") {
    const loia::String utf8 = "C:/dir/\xE9\x9F\xB3\xF0\x9D\x84\x9E/test.mscz";
    auto w = efs::to_wide(utf8);
    REQUIRE(w, "{}", w.error().message.c_str());
    auto back = efs::from_wide(w->view());
    REQUIRE(back, "{}", back.error().message.c_str());
    CHECK(*back == utf8);
    auto back_z = efs::from_wide_z(w->c_str());
    REQUIRE(back_z, "{}", back_z.error().message.c_str());
    CHECK(*back_z == utf8);

    // Embedded NUL and invalid UTF-8 rejected.
    CHECK(!efs::to_wide(loia::StrView("a\0b", 3)));
    CHECK(!efs::to_wide("\xFF\xFE"));
    const wchar_t embedded_nul[3] = {L'a', L'\0', L'b'};
    auto nul_wide = efs::from_wide(loia::Span<const wchar_t>(embedded_nul, 3));
    REQUIRE(!nul_wide);
    CHECK(nul_wide.error().code == efs::ErrorCode::InvalidInput);

    // Unpaired UTF-16 surrogates rejected with InvalidUtf8.
    const wchar_t bad_high[3] = {L'a', static_cast<wchar_t>(0xD800), L'b'};
    const wchar_t bad_low[4] = {L'a', static_cast<wchar_t>(0xDC00), L'b', L'\0'};
    auto r1 = efs::from_wide(loia::Span<const wchar_t>(bad_high, 3));
    REQUIRE(!r1);
    CHECK(r1.error().code == efs::ErrorCode::InvalidUtf8);
    auto r2 = efs::from_wide_z(bad_low);
    REQUIRE(!r2);
    CHECK(r2.error().code == efs::ErrorCode::InvalidUtf8);

    // to_native_wide normalizes long paths before adding \\?\ and preserves explicit device paths.
    const loia::String long_seg = loia::String::repeated('a', 130);
    const loia::String long_drive = "C:/" + long_seg + "/skip/../" + long_seg + "//file.txt";
    auto native_drive = efs::to_native_wide(long_drive);
    REQUIRE(native_drive, "{}", native_drive.error().message.c_str());
    CHECK(wide_starts_with(*native_drive, L"\\\\?\\C:\\"));
    CHECK(!wide_contains(*native_drive, L".."));
    CHECK(!wide_contains(*native_drive, L"skip"));
    CHECK(!wide_contains(*native_drive, L"/"));

    const loia::String long_unc = "//server/share/" + long_seg + "/skip/../" + long_seg + "/file.txt";
    auto native_unc = efs::to_native_wide(long_unc);
    REQUIRE(native_unc, "{}", native_unc.error().message.c_str());
    CHECK(wide_starts_with(*native_unc, L"\\\\?\\UNC\\server\\share\\"));
    CHECK(!wide_contains(*native_unc, L".."));
    CHECK(!wide_contains(*native_unc, L"skip"));

    const loia::String verbatim = R"(\\?\C:\keep\..\verbatim)";
    auto native_verbatim = efs::to_native_wide(verbatim);
    REQUIRE(native_verbatim, "{}", native_verbatim.error().message.c_str());
    CHECK(wide_eq(*native_verbatim, L"\\\\?\\C:\\keep\\..\\verbatim"));
}
#endif

TEST("EngraveFs/LexicalSlicesAndNormalization") {
    CHECK(efs::filename("/a/b/file.mscx") == "file.mscx");
    CHECK(efs::filename("/a/b/") == "");
    CHECK(efs::filename("/") == "");
    CHECK(efs::filename("file.mscx") == "file.mscx");
    CHECK(efs::filename(".") == ".");
    CHECK(efs::filename("..") == "..");

    CHECK(efs::extension("a/b/score.tar.mscz") == ".mscz");
    CHECK(efs::extension("a/b/.hidden") == "");
    CHECK(efs::extension("a/b/..") == "");
    CHECK(efs::extension("a/b/") == "");
    CHECK(efs::stem("a/b/score.tar.mscz") == "score.tar");
    CHECK(efs::stem("a/b/.hidden") == ".hidden");
    CHECK(efs::stem("a/b/") == "");

    CHECK(efs::parent_path("/a/b/c") == "/a/b");
    CHECK(efs::parent_path("/a/b/") == "/a/b");
    CHECK(efs::parent_path("/a") == "/");
    CHECK(efs::parent_path("/") == "/");
    CHECK(efs::parent_path("a") == "");
    CHECK(efs::parent_path("") == "");

    CHECK(efs::lexically_normal("") == "");
    CHECK(efs::lexically_normal(".") == ".");
    CHECK(efs::lexically_normal("a/b/../c/./d/") == "a/c/d");
    CHECK(efs::lexically_normal("a/..") == ".");
    CHECK(efs::lexically_normal("a/../..") == "..");
    CHECK(efs::lexically_normal("/../..") == "/");
    CHECK(efs::lexically_normal("/a//b/./../c/") == "/a/c");

    CHECK(efs::lexically_relative("/a/b/c", "/a/d") == "../b/c");
    CHECK(efs::lexically_relative("/a/b", "/a/b") == ".");
    CHECK(efs::lexically_relative("/a/b/c", "/a/b") == "c");

    CHECK(efs::join("/a/b", "c") == "/a/b/c");
    CHECK(efs::join("/a/b/", "c") == "/a/b/c");
    CHECK(efs::join("/a/b", "") == "/a/b");
    CHECK(efs::join("", "c") == "c");

#ifdef _WIN32
    CHECK(efs::is_absolute("C:/foo"));
    CHECK(efs::is_absolute("C:\\foo"));
    CHECK(efs::is_absolute("//server/share"));
    CHECK(efs::is_absolute("//server/share/file"));
    CHECK(!efs::is_absolute("//server"));
    CHECK(!efs::is_absolute("/foo"));
    CHECK(!efs::is_absolute("C:foo"));

    CHECK(efs::parent_path("C:/a") == "C:/");
    CHECK(efs::parent_path("C:/") == "C:/");
    CHECK(efs::parent_path("C:a") == "C:");
    CHECK(efs::parent_path("C:") == "C:");
    CHECK(efs::parent_path("//server/share/a") == "//server/share/");
    CHECK(efs::parent_path("//server/share/") == "//server/share/");
    CHECK(efs::parent_path("//server/share") == "//server/share");
    CHECK(efs::filename("C:/") == "");
    CHECK(efs::filename("C:\\foo\\bar\\") == "");
    CHECK(efs::filename("//server/share") == "");
    CHECK(efs::filename("//server/share/") == "");

    CHECK(efs::lexically_normal("C:\\a\\b\\..\\c\\") == "C:/a/c");
    CHECK(efs::lexically_normal("C:\\..\\..") == "C:/");
    CHECK(efs::lexically_normal("\\\\server\\share\\a\\..\\b") == "//server/share/b");
    CHECK(efs::lexically_normal("\\\\server\\share\\..\\..") == "//server/share");
    CHECK(efs::lexically_relative("//server/share/a/b", "//server/share") == "a/b");
    CHECK(efs::lexically_relative("//server/share1/a", "//server/share2/a") == "");

    CHECK(efs::path_equal("C:/Foo/Bar", "c:\\foo\\bar"));
    CHECK(efs::path_equal("//SERVER/SHARE", "//server/share/"));
    CHECK(efs::is_path_prefix("C:/Foo", "c:/foo/bar/baz"));
    CHECK(!efs::is_path_prefix("C:/Foo", "c:/foobar"));
    CHECK(efs::is_path_prefix("//server/share", "//server/share/a/b"));
    CHECK(!efs::is_path_prefix("//server/share", "//server/share2/a"));
#else
    CHECK(efs::is_absolute("/foo"));
    CHECK(!efs::is_absolute("foo"));
    CHECK(!efs::path_equal("/Foo", "/foo"));
    CHECK(efs::is_path_prefix("/foo", "/foo/bar"));
    CHECK(!efs::is_path_prefix("/foo", "/foobar"));
#endif
}

TEST("EngraveFs/UnicodeFilesDirectoriesAndMetadata") {
    TempDir root;
    const loia::String sub = efs::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD", "nested-\xF0\x9D\x84\x9E");
    auto created = efs::create_directories(sub);
    REQUIRE(created.is_ok(), "{}", created.error().message.c_str());
    CHECK(*created);
    CHECK(efs::is_directory(sub));
    CHECK(!efs::is_regular_file(sub));

    // Second create_directory returns false (not an error) for an existing directory.
    auto dup = efs::create_directory(sub);
    REQUIRE(dup.is_ok(), "{}", dup.error().message.c_str());
    CHECK(!*dup);

    const loia::String file_path = efs::join(sub, "score-\xC3\xA9-\xF0\x9F\x8E\xBC.bin");
    const loia::String payload("hello\0world\xFF", 12);
    REQUIRE(efs::write_file_string(file_path, payload));
    CHECK(efs::exists(file_path));
    CHECK(efs::is_regular_file(file_path));

    auto sz = efs::file_size(file_path);
    REQUIRE(sz, "{}", sz.error().message.c_str());
    CHECK(*sz == payload.size());

    auto read_back = efs::read_file_string(file_path);
    REQUIRE(read_back, "{}", read_back.error().message.c_str());
    CHECK(*read_back == payload);

    // Max-bytes cap rejects oversized files.
    auto capped = efs::read_file_string(file_path, 4);
    CHECK(!capped);

    // Status of missing file returns NotFound (not an error); child of file returns error or NotFound cleanly.
    auto missing = efs::status(efs::join(sub, "does-not-exist"));
    REQUIRE(missing, "{}", missing.error().message.c_str());
    CHECK(missing->type == efs::FileType::NotFound);
    CHECK(!missing->exists());

    // create_directory over a regular file fails with AlreadyExists.
    auto over_file = efs::create_directory(file_path);
    REQUIRE(!over_file.is_ok());
    CHECK(over_file.error().code == efs::ErrorCode::AlreadyExists);

    // last_write_time_sec & available_space succeed.
    auto mtime = efs::last_write_time_sec(file_path);
    REQUIRE(mtime, "{}", mtime.error().message.c_str());
    CHECK(*mtime > 1500000000);
    auto space = efs::available_space(file_path);
    REQUIRE(space, "{}", space.error().message.c_str());
    CHECK(*space > 0u);

    // copy_file with overwrite=false rejects existing destination; overwrite=true succeeds.
    const loia::String copy_path = efs::join(sub, "copy.bin");
    REQUIRE(efs::copy_file(file_path, copy_path, false));
    auto dup_copy = efs::copy_file(file_path, copy_path, false);
    REQUIRE(!dup_copy);
    CHECK(dup_copy.error().code == efs::ErrorCode::AlreadyExists);
    REQUIRE(efs::copy_file(file_path, copy_path, true));

    // resize_file truncates and extends.
    REQUIRE(efs::resize_file(copy_path, 5));
    CHECK(efs::file_size(copy_path).value_or(0) == 5u);
    REQUIRE(efs::resize_file(copy_path, 32));
    CHECK(efs::file_size(copy_path).value_or(0) == 32u);

    // list_directory and is_empty_directory.
    auto empty = efs::is_empty_directory(sub);
    REQUIRE(empty.is_ok());
    CHECK(!*empty);
    auto entries = efs::list_directory(sub);
    REQUIRE(entries, "{}", entries.error().message.c_str());
    CHECK(entries->size() == 2u);

    // rename replaces destination.
    const loia::String moved_path = efs::join(sub, "moved.bin");
    REQUIRE(efs::rename(copy_path, moved_path));
    CHECK(!efs::exists(copy_path));
    CHECK(efs::is_regular_file(moved_path));

    // Read-only toggle & clear before removal.
    REQUIRE(efs::set_read_only(moved_path, true));
    auto ro_st = efs::status(moved_path);
    REQUIRE(ro_st);
    CHECK(!ro_st->is_writable_perm());
    REQUIRE(efs::set_read_only(moved_path, false));
    auto rw_st = efs::status(moved_path);
    REQUIRE(rw_st);
    CHECK(rw_st->is_writable_perm());

    auto removed = efs::remove(moved_path);
    REQUIRE(removed.is_ok());
    CHECK(*removed);
    auto removed_again = efs::remove(moved_path);
    REQUIRE(removed_again.is_ok());
    CHECK(!*removed_again);
}

TEST("EngraveFs/CanonicalWeaklyCanonicalAndRelative") {
    TempDir root;
    const loia::String sub = efs::join(root.path, "alpha", "beta");
    REQUIRE(efs::create_directories(sub).is_ok());

    auto canon_root = efs::canonical(root.path);
    REQUIRE(canon_root, "{}", canon_root.error().message.c_str());
    CHECK(efs::is_absolute(*canon_root));

    const loia::String messy = efs::join(root.path, "alpha/./beta/../beta");
    auto canon_sub = efs::canonical(messy);
    REQUIRE(canon_sub, "{}", canon_sub.error().message.c_str());
    CHECK(*canon_sub == efs::join(*canon_root, "alpha", "beta"));

    // Missing tail preserves normalized suffix over canonicalized existing prefix.
    const loia::String missing = efs::join(root.path, "alpha/missing/../target.pdf");
    auto weak = efs::weakly_canonical(missing);
    REQUIRE(weak, "{}", weak.error().message.c_str());
    CHECK(*weak == efs::join(*canon_root, "alpha", "target.pdf"));

    auto rel = efs::relative(missing, sub);
    REQUIRE(rel, "{}", rel.error().message.c_str());
    CHECK(*rel == "../target.pdf");
}

TEST("EngraveFs/FileStreamingReadWriteSeekAndClose") {
    TempDir root;
    const loia::String path = efs::join(root.path, "stream.bin");

    {
        auto f = efs::File::open(path, efs::OpenMode::WriteTruncate);
        REQUIRE(f, "{}", f.error().message.c_str());
        const loia::Array<loia::u8, 6> initial = {loia::u8{1}, loia::u8{2}, loia::u8{3}, loia::u8{4}, loia::u8{5}, loia::u8{6}};
        REQUIRE(f->write_all(initial));
        CHECK(f->tell().value_or(0) == 6u);
        REQUIRE(f->seek(2));
        const loia::Array<loia::u8, 2> patch = {loia::u8{99}, loia::u8{100}};
        REQUIRE(f->write_all(patch));
        REQUIRE(f->close());
    }

    {
        auto f = efs::File::open(path, efs::OpenMode::Read);
        REQUIRE(f, "{}", f.error().message.c_str());
        loia::Array<loia::u8, 4> buf{};
        loia::Vec<loia::u8> all;
        for (;;) {
            auto n = f->read(buf);
            REQUIRE(n, "{}", n.error().message.c_str());
            if (*n == 0) break;
            all.append_range(loia::Span<const loia::u8>(buf.data(), *n));
        }
        REQUIRE(all.size() == 6u);
        CHECK(all[0] == loia::u8{1});
        CHECK(all[1] == loia::u8{2});
        CHECK(all[2] == loia::u8{99});
        CHECK(all[3] == loia::u8{100});
        CHECK(all[4] == loia::u8{5});
        CHECK(all[5] == loia::u8{6});
    }
}

TEST("EngraveFs/SymlinksAndRemoveAllDoesNotFollow") {
    TempDir root;
    const loia::String target_dir = efs::join(root.path, "real_dir");
    const loia::String sentinel = efs::join(target_dir, "keep.txt");
    REQUIRE(efs::create_directory(target_dir).is_ok());
    REQUIRE(efs::write_file_string(sentinel, "precious"));

    const loia::String link_parent = efs::join(root.path, "holder");
    REQUIRE(efs::create_directory(link_parent).is_ok());
    const loia::String link_path = efs::join(link_parent, "dir_link");

    auto linked = efs::create_symlink(target_dir, link_path, true);
    if (!linked) {
        // Unprivileged Windows environments without Developer Mode may disallow symlink creation.
        SKIP("symlink creation unavailable: {}", linked.error().message.c_str());
    }

    CHECK(efs::is_symlink(link_path));
    auto lst = efs::symlink_status(link_path);
    REQUIRE(lst);
    CHECK(lst->type == efs::FileType::Symlink);
    auto fst = efs::status(link_path);
    REQUIRE(fst);
    CHECK(fst->type == efs::FileType::Directory);

    auto target_read = efs::read_symlink(link_path);
    REQUIRE(target_read, "{}", target_read.error().message.c_str());
    CHECK(!target_read->empty());

    // Trailing separator on directory symlink must still be recognized as a symlink and never descend into target_dir.
    const loia::String link_with_slash = link_path + "/";
    CHECK(efs::is_symlink(link_with_slash));
    auto lst_slash = efs::symlink_status(link_with_slash);
    REQUIRE(lst_slash, "{}", lst_slash.error().message.c_str());
    CHECK(lst_slash->type == efs::FileType::Symlink);
    auto target_read_slash = efs::read_symlink(link_with_slash);
    REQUIRE(target_read_slash, "{}", target_read_slash.error().message.c_str());

    auto removed_slash = efs::remove_all(link_with_slash);
    REQUIRE(removed_slash, "{}", removed_slash.error().message.c_str());
    CHECK(*removed_slash == 1u);
    CHECK(!efs::exists(link_path));
    CHECK(efs::is_regular_file(sentinel));
    CHECK(efs::read_file_string(sentinel).value_or(loia::String("")) == "precious");

    // Same invariant for direct remove(".../dir_link/") and remove_all on parent directory.
    REQUIRE(efs::create_symlink(target_dir, link_path, true));
    auto removed_single = efs::remove(link_with_slash);
    REQUIRE(removed_single.is_ok(), "{}", removed_single.error().message.c_str());
    CHECK(*removed_single);
    CHECK(!efs::exists(link_path));
    CHECK(efs::is_regular_file(sentinel));

    REQUIRE(efs::create_symlink(target_dir, link_path, true));
    auto removed = efs::remove_all(link_parent);
    REQUIRE(removed, "{}", removed.error().message.c_str());
    CHECK(!efs::exists(link_parent));
    CHECK(efs::is_regular_file(sentinel));
}

TEST("EngraveFs/WeaklyCanonicalResolvesSymlinkBeforeDotDot") {
    TempDir root;
    const loia::String real_dir = efs::join(root.path, "real");
    const loia::String real_sub = efs::join(real_dir, "sub");
    REQUIRE(efs::create_directories(real_sub).is_ok());
    const loia::String sibling = efs::join(real_dir, "sibling.txt");
    REQUIRE(efs::write_file_string(sibling, "ok"));

    const loia::String link_path = efs::join(root.path, "link");
    auto linked = efs::create_symlink(real_sub, link_path, true);
    if (!linked) {
        SKIP("symlink creation unavailable: {}", linked.error().message.c_str());
    }

    auto canon_real = efs::canonical(real_dir);
    REQUIRE(canon_real, "{}", canon_real.error().message.c_str());

    auto missing = efs::weakly_canonical(efs::join(root.path, "link/../missing.txt"));
    REQUIRE(missing, "{}", missing.error().message.c_str());
    CHECK(*missing == efs::join(*canon_real, "missing.txt"));

    auto existing = efs::weakly_canonical(efs::join(root.path, "link/../sibling.txt"));
    REQUIRE(existing, "{}", existing.error().message.c_str());
    CHECK(*existing == efs::join(*canon_real, "sibling.txt"));
}

TEST("EngraveFs/CopyFileRejectsSelfCopyWithoutTruncating") {
    TempDir root;
    const loia::String file = efs::join(root.path, "original.txt");
    REQUIRE(efs::write_file_string(file, "keep-intact"));

    auto self_copy = efs::copy_file(file, file, true);
    CHECK(!self_copy);
    auto content = efs::read_file_string(file);
    REQUIRE(content, "{}", content.error().message.c_str());
    CHECK(*content == "keep-intact");

#ifndef _WIN32
    const loia::String hardlink = efs::join(root.path, "hardlink.txt");
    REQUIRE(::link(file.c_str(), hardlink.c_str()) == 0);
    auto hardlink_copy = efs::copy_file(file, hardlink, true);
    CHECK(!hardlink_copy);
    auto after_hardlink = efs::read_file_string(file);
    REQUIRE(after_hardlink, "{}", after_hardlink.error().message.c_str());
    CHECK(*after_hardlink == "keep-intact");
#endif
}

} // namespace
