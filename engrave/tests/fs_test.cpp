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

#include <gtest/gtest.h>

namespace {
namespace efs = engrave::fs;

struct TempDir {
    loia::String path;

    TempDir() {
        auto temp = efs::temp_directory_path();
        EXPECT_TRUE(temp) << (temp ? "" : temp.error().message.c_str());
        auto rng = loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(reinterpret_cast<loia::usize>(this)));
        for (int i = 0; i < 32; ++i) {
            const loia::String candidate = efs::join(*temp, loia::format("engrave-fs-test-{}-{}", rng.next_u32(), rng.next_u32()));
            auto created = efs::create_directory(candidate);
            if (created.is_ok() && *created) {
                path = candidate;
                return;
            }
        }
        ADD_FAILURE() << "failed to allocate temp test directory";
    }

    ~TempDir() {
        if (!path.empty()) {
            loia::ignore = efs::remove_all(path);
        }
    }

    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
};

TEST(EngraveFs, Utf8Validation) {
    EXPECT_TRUE(efs::is_valid_utf8(""));
    EXPECT_TRUE(efs::is_valid_utf8("ascii/path.mscz"));
    EXPECT_TRUE(efs::is_valid_utf8("score-\xE9\x9F\xB3\xE6\xA5\xBD-\xF0\x9D\x84\x9E.mscx"));
    EXPECT_FALSE(efs::is_valid_utf8("\x80"));
    EXPECT_FALSE(efs::is_valid_utf8("\xC0\xAF"));         // overlong '/'
    EXPECT_FALSE(efs::is_valid_utf8("\xED\xA0\x80"));     // UTF-16 high surrogate
    EXPECT_FALSE(efs::is_valid_utf8("\xF4\x90\x80\x80")); // > U+10FFFF
    EXPECT_FALSE(efs::is_valid_utf8("\xE2\x82"));         // truncated 3-byte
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

TEST(EngraveFs, WindowsWideRoundTripAndSurrogateRejection) {
    const loia::String utf8 = "C:/dir/\xE9\x9F\xB3\xF0\x9D\x84\x9E/test.mscz";
    auto w = efs::to_wide(utf8);
    ASSERT_TRUE(w) << w.error().message.c_str();
    auto back = efs::from_wide(w->view());
    ASSERT_TRUE(back) << back.error().message.c_str();
    EXPECT_EQ(*back, utf8);
    auto back_z = efs::from_wide_z(w->c_str());
    ASSERT_TRUE(back_z) << back_z.error().message.c_str();
    EXPECT_EQ(*back_z, utf8);

    // Embedded NUL and invalid UTF-8 rejected.
    EXPECT_FALSE(efs::to_wide(loia::StrView("a\0b", 3)));
    EXPECT_FALSE(efs::to_wide("\xFF\xFE"));
    const wchar_t embedded_nul[3] = {L'a', L'\0', L'b'};
    auto nul_wide = efs::from_wide(loia::Span<const wchar_t>(embedded_nul, 3));
    ASSERT_FALSE(nul_wide);
    EXPECT_EQ(nul_wide.error().code, efs::ErrorCode::InvalidInput);

    // Unpaired UTF-16 surrogates rejected with InvalidUtf8.
    const wchar_t bad_high[3] = {L'a', static_cast<wchar_t>(0xD800), L'b'};
    const wchar_t bad_low[4] = {L'a', static_cast<wchar_t>(0xDC00), L'b', L'\0'};
    auto r1 = efs::from_wide(loia::Span<const wchar_t>(bad_high, 3));
    ASSERT_FALSE(r1);
    EXPECT_EQ(r1.error().code, efs::ErrorCode::InvalidUtf8);
    auto r2 = efs::from_wide_z(bad_low);
    ASSERT_FALSE(r2);
    EXPECT_EQ(r2.error().code, efs::ErrorCode::InvalidUtf8);

    // to_native_wide normalizes long paths before adding \\?\ and preserves explicit device paths.
    const loia::String long_seg = loia::String::repeated('a', 130);
    const loia::String long_drive = "C:/" + long_seg + "/skip/../" + long_seg + "//file.txt";
    auto native_drive = efs::to_native_wide(long_drive);
    ASSERT_TRUE(native_drive) << native_drive.error().message.c_str();
    EXPECT_TRUE(wide_starts_with(*native_drive, L"\\\\?\\C:\\"));
    EXPECT_FALSE(wide_contains(*native_drive, L".."));
    EXPECT_FALSE(wide_contains(*native_drive, L"skip"));
    EXPECT_FALSE(wide_contains(*native_drive, L"/"));

    const loia::String long_unc = "//server/share/" + long_seg + "/skip/../" + long_seg + "/file.txt";
    auto native_unc = efs::to_native_wide(long_unc);
    ASSERT_TRUE(native_unc) << native_unc.error().message.c_str();
    EXPECT_TRUE(wide_starts_with(*native_unc, L"\\\\?\\UNC\\server\\share\\"));
    EXPECT_FALSE(wide_contains(*native_unc, L".."));
    EXPECT_FALSE(wide_contains(*native_unc, L"skip"));

    const loia::String verbatim = R"(\\?\C:\keep\..\verbatim)";
    auto native_verbatim = efs::to_native_wide(verbatim);
    ASSERT_TRUE(native_verbatim) << native_verbatim.error().message.c_str();
    EXPECT_TRUE(wide_eq(*native_verbatim, L"\\\\?\\C:\\keep\\..\\verbatim"));
}
#endif

TEST(EngraveFs, LexicalSlicesAndNormalization) {
    EXPECT_EQ(efs::filename("/a/b/file.mscx"), "file.mscx");
    EXPECT_EQ(efs::filename("/a/b/"), "");
    EXPECT_EQ(efs::filename("/"), "");
    EXPECT_EQ(efs::filename("file.mscx"), "file.mscx");
    EXPECT_EQ(efs::filename("."), ".");
    EXPECT_EQ(efs::filename(".."), "..");

    EXPECT_EQ(efs::extension("a/b/score.tar.mscz"), ".mscz");
    EXPECT_EQ(efs::extension("a/b/.hidden"), "");
    EXPECT_EQ(efs::extension("a/b/.."), "");
    EXPECT_EQ(efs::extension("a/b/"), "");
    EXPECT_EQ(efs::stem("a/b/score.tar.mscz"), "score.tar");
    EXPECT_EQ(efs::stem("a/b/.hidden"), ".hidden");
    EXPECT_EQ(efs::stem("a/b/"), "");

    EXPECT_EQ(efs::parent_path("/a/b/c"), "/a/b");
    EXPECT_EQ(efs::parent_path("/a/b/"), "/a/b");
    EXPECT_EQ(efs::parent_path("/a"), "/");
    EXPECT_EQ(efs::parent_path("/"), "/");
    EXPECT_EQ(efs::parent_path("a"), "");
    EXPECT_EQ(efs::parent_path(""), "");

    EXPECT_EQ(efs::lexically_normal(""), "");
    EXPECT_EQ(efs::lexically_normal("."), ".");
    EXPECT_EQ(efs::lexically_normal("a/b/../c/./d/"), "a/c/d");
    EXPECT_EQ(efs::lexically_normal("a/.."), ".");
    EXPECT_EQ(efs::lexically_normal("a/../.."), "..");
    EXPECT_EQ(efs::lexically_normal("/../.."), "/");
    EXPECT_EQ(efs::lexically_normal("/a//b/./../c/"), "/a/c");

    EXPECT_EQ(efs::lexically_relative("/a/b/c", "/a/d"), "../b/c");
    EXPECT_EQ(efs::lexically_relative("/a/b", "/a/b"), ".");
    EXPECT_EQ(efs::lexically_relative("/a/b/c", "/a/b"), "c");

    EXPECT_EQ(efs::join("/a/b", "c"), "/a/b/c");
    EXPECT_EQ(efs::join("/a/b/", "c"), "/a/b/c");
    EXPECT_EQ(efs::join("/a/b", ""), "/a/b");
    EXPECT_EQ(efs::join("", "c"), "c");

#ifdef _WIN32
    EXPECT_TRUE(efs::is_absolute("C:/foo"));
    EXPECT_TRUE(efs::is_absolute("C:\\foo"));
    EXPECT_TRUE(efs::is_absolute("//server/share"));
    EXPECT_TRUE(efs::is_absolute("//server/share/file"));
    EXPECT_FALSE(efs::is_absolute("//server"));
    EXPECT_FALSE(efs::is_absolute("/foo"));
    EXPECT_FALSE(efs::is_absolute("C:foo"));

    EXPECT_EQ(efs::parent_path("C:/a"), "C:/");
    EXPECT_EQ(efs::parent_path("C:/"), "C:/");
    EXPECT_EQ(efs::parent_path("C:a"), "C:");
    EXPECT_EQ(efs::parent_path("C:"), "C:");
    EXPECT_EQ(efs::parent_path("//server/share/a"), "//server/share/");
    EXPECT_EQ(efs::parent_path("//server/share/"), "//server/share/");
    EXPECT_EQ(efs::parent_path("//server/share"), "//server/share");
    EXPECT_EQ(efs::filename("C:/"), "");
    EXPECT_EQ(efs::filename("C:\\foo\\bar\\"), "");
    EXPECT_EQ(efs::filename("//server/share"), "");
    EXPECT_EQ(efs::filename("//server/share/"), "");

    EXPECT_EQ(efs::lexically_normal("C:\\a\\b\\..\\c\\"), "C:/a/c");
    EXPECT_EQ(efs::lexically_normal("C:\\..\\.."), "C:/");
    EXPECT_EQ(efs::lexically_normal("\\\\server\\share\\a\\..\\b"), "//server/share/b");
    EXPECT_EQ(efs::lexically_normal("\\\\server\\share\\..\\.."), "//server/share");
    EXPECT_EQ(efs::lexically_relative("//server/share/a/b", "//server/share"), "a/b");
    EXPECT_EQ(efs::lexically_relative("//server/share1/a", "//server/share2/a"), "");

    EXPECT_TRUE(efs::path_equal("C:/Foo/Bar", "c:\\foo\\bar"));
    EXPECT_TRUE(efs::path_equal("//SERVER/SHARE", "//server/share/"));
    EXPECT_TRUE(efs::is_path_prefix("C:/Foo", "c:/foo/bar/baz"));
    EXPECT_FALSE(efs::is_path_prefix("C:/Foo", "c:/foobar"));
    EXPECT_TRUE(efs::is_path_prefix("//server/share", "//server/share/a/b"));
    EXPECT_FALSE(efs::is_path_prefix("//server/share", "//server/share2/a"));
#else
    EXPECT_TRUE(efs::is_absolute("/foo"));
    EXPECT_FALSE(efs::is_absolute("foo"));
    EXPECT_FALSE(efs::path_equal("/Foo", "/foo"));
    EXPECT_TRUE(efs::is_path_prefix("/foo", "/foo/bar"));
    EXPECT_FALSE(efs::is_path_prefix("/foo", "/foobar"));
#endif
}

TEST(EngraveFs, UnicodeFilesDirectoriesAndMetadata) {
    TempDir root;
    const loia::String sub = efs::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD", "nested-\xF0\x9D\x84\x9E");
    auto created = efs::create_directories(sub);
    ASSERT_TRUE(created.is_ok()) << created.error().message.c_str();
    EXPECT_TRUE(*created);
    EXPECT_TRUE(efs::is_directory(sub));
    EXPECT_FALSE(efs::is_regular_file(sub));

    // Second create_directory returns false (not an error) for an existing directory.
    auto dup = efs::create_directory(sub);
    ASSERT_TRUE(dup.is_ok()) << dup.error().message.c_str();
    EXPECT_FALSE(*dup);

    const loia::String file_path = efs::join(sub, "score-\xC3\xA9-\xF0\x9F\x8E\xBC.bin");
    const loia::String payload("hello\0world\xFF", 12);
    ASSERT_TRUE(efs::write_file_string(file_path, payload));
    EXPECT_TRUE(efs::exists(file_path));
    EXPECT_TRUE(efs::is_regular_file(file_path));

    auto sz = efs::file_size(file_path);
    ASSERT_TRUE(sz) << sz.error().message.c_str();
    EXPECT_EQ(*sz, payload.size());

    auto read_back = efs::read_file_string(file_path);
    ASSERT_TRUE(read_back) << read_back.error().message.c_str();
    EXPECT_EQ(*read_back, payload);

    // Max-bytes cap rejects oversized files.
    auto capped = efs::read_file_string(file_path, 4);
    EXPECT_FALSE(capped);

    // Status of missing file returns NotFound (not an error); child of file returns error or NotFound cleanly.
    auto missing = efs::status(efs::join(sub, "does-not-exist"));
    ASSERT_TRUE(missing) << missing.error().message.c_str();
    EXPECT_EQ(missing->type, efs::FileType::NotFound);
    EXPECT_FALSE(missing->exists());

    // create_directory over a regular file fails with AlreadyExists.
    auto over_file = efs::create_directory(file_path);
    ASSERT_FALSE(over_file.is_ok());
    EXPECT_EQ(over_file.error().code, efs::ErrorCode::AlreadyExists);

    // last_write_time_sec & available_space succeed.
    auto mtime = efs::last_write_time_sec(file_path);
    ASSERT_TRUE(mtime) << mtime.error().message.c_str();
    EXPECT_GT(*mtime, 1500000000);
    auto space = efs::available_space(file_path);
    ASSERT_TRUE(space) << space.error().message.c_str();
    EXPECT_GT(*space, 0u);

    // copy_file with overwrite=false rejects existing destination; overwrite=true succeeds.
    const loia::String copy_path = efs::join(sub, "copy.bin");
    ASSERT_TRUE(efs::copy_file(file_path, copy_path, false));
    auto dup_copy = efs::copy_file(file_path, copy_path, false);
    ASSERT_FALSE(dup_copy);
    EXPECT_EQ(dup_copy.error().code, efs::ErrorCode::AlreadyExists);
    ASSERT_TRUE(efs::copy_file(file_path, copy_path, true));

    // resize_file truncates and extends.
    ASSERT_TRUE(efs::resize_file(copy_path, 5));
    EXPECT_EQ(efs::file_size(copy_path).value_or(0), 5u);
    ASSERT_TRUE(efs::resize_file(copy_path, 32));
    EXPECT_EQ(efs::file_size(copy_path).value_or(0), 32u);

    // list_directory and is_empty_directory.
    auto empty = efs::is_empty_directory(sub);
    ASSERT_TRUE(empty.is_ok());
    EXPECT_FALSE(*empty);
    auto entries = efs::list_directory(sub);
    ASSERT_TRUE(entries) << entries.error().message.c_str();
    EXPECT_EQ(entries->size(), 2u);

    // rename replaces destination.
    const loia::String moved_path = efs::join(sub, "moved.bin");
    ASSERT_TRUE(efs::rename(copy_path, moved_path));
    EXPECT_FALSE(efs::exists(copy_path));
    EXPECT_TRUE(efs::is_regular_file(moved_path));

    // Read-only toggle & clear before removal.
    ASSERT_TRUE(efs::set_read_only(moved_path, true));
    auto ro_st = efs::status(moved_path);
    ASSERT_TRUE(ro_st);
    EXPECT_FALSE(ro_st->is_writable_perm());
    ASSERT_TRUE(efs::set_read_only(moved_path, false));
    auto rw_st = efs::status(moved_path);
    ASSERT_TRUE(rw_st);
    EXPECT_TRUE(rw_st->is_writable_perm());

    auto removed = efs::remove(moved_path);
    ASSERT_TRUE(removed.is_ok());
    EXPECT_TRUE(*removed);
    auto removed_again = efs::remove(moved_path);
    ASSERT_TRUE(removed_again.is_ok());
    EXPECT_FALSE(*removed_again);
}

TEST(EngraveFs, CanonicalWeaklyCanonicalAndRelative) {
    TempDir root;
    const loia::String sub = efs::join(root.path, "alpha", "beta");
    ASSERT_TRUE(efs::create_directories(sub).is_ok());

    auto canon_root = efs::canonical(root.path);
    ASSERT_TRUE(canon_root) << canon_root.error().message.c_str();
    EXPECT_TRUE(efs::is_absolute(*canon_root));

    const loia::String messy = efs::join(root.path, "alpha/./beta/../beta");
    auto canon_sub = efs::canonical(messy);
    ASSERT_TRUE(canon_sub) << canon_sub.error().message.c_str();
    EXPECT_EQ(*canon_sub, efs::join(*canon_root, "alpha", "beta"));

    // Missing tail preserves normalized suffix over canonicalized existing prefix.
    const loia::String missing = efs::join(root.path, "alpha/missing/../target.pdf");
    auto weak = efs::weakly_canonical(missing);
    ASSERT_TRUE(weak) << weak.error().message.c_str();
    EXPECT_EQ(*weak, efs::join(*canon_root, "alpha", "target.pdf"));

    auto rel = efs::relative(missing, sub);
    ASSERT_TRUE(rel) << rel.error().message.c_str();
    EXPECT_EQ(*rel, "../target.pdf");
}

TEST(EngraveFs, FileStreamingReadWriteSeekAndClose) {
    TempDir root;
    const loia::String path = efs::join(root.path, "stream.bin");

    {
        auto f = efs::File::open(path, efs::OpenMode::WriteTruncate);
        ASSERT_TRUE(f) << f.error().message.c_str();
        const loia::Array<loia::u8, 6> initial = {loia::u8{1}, loia::u8{2}, loia::u8{3}, loia::u8{4}, loia::u8{5}, loia::u8{6}};
        ASSERT_TRUE(f->write_all(initial));
        EXPECT_EQ(f->tell().value_or(0), 6u);
        ASSERT_TRUE(f->seek(2));
        const loia::Array<loia::u8, 2> patch = {loia::u8{99}, loia::u8{100}};
        ASSERT_TRUE(f->write_all(patch));
        ASSERT_TRUE(f->close());
    }

    {
        auto f = efs::File::open(path, efs::OpenMode::Read);
        ASSERT_TRUE(f) << f.error().message.c_str();
        loia::Array<loia::u8, 4> buf{};
        loia::Vec<loia::u8> all;
        for (;;) {
            auto n = f->read(buf);
            ASSERT_TRUE(n) << n.error().message.c_str();
            if (*n == 0) break;
            all.append_range(loia::Span<const loia::u8>(buf.data(), *n));
        }
        ASSERT_EQ(all.size(), 6u);
        EXPECT_EQ(all[0], loia::u8{1});
        EXPECT_EQ(all[1], loia::u8{2});
        EXPECT_EQ(all[2], loia::u8{99});
        EXPECT_EQ(all[3], loia::u8{100});
        EXPECT_EQ(all[4], loia::u8{5});
        EXPECT_EQ(all[5], loia::u8{6});
    }
}

TEST(EngraveFs, SymlinksAndRemoveAllDoesNotFollow) {
    TempDir root;
    const loia::String target_dir = efs::join(root.path, "real_dir");
    const loia::String sentinel = efs::join(target_dir, "keep.txt");
    ASSERT_TRUE(efs::create_directory(target_dir).is_ok());
    ASSERT_TRUE(efs::write_file_string(sentinel, "precious"));

    const loia::String link_parent = efs::join(root.path, "holder");
    ASSERT_TRUE(efs::create_directory(link_parent).is_ok());
    const loia::String link_path = efs::join(link_parent, "dir_link");

    auto linked = efs::create_symlink(target_dir, link_path, true);
    if (!linked) {
        // Unprivileged Windows environments without Developer Mode may disallow symlink creation.
        GTEST_SKIP() << "symlink creation unavailable: " << linked.error().message.c_str();
    }

    EXPECT_TRUE(efs::is_symlink(link_path));
    auto lst = efs::symlink_status(link_path);
    ASSERT_TRUE(lst);
    EXPECT_EQ(lst->type, efs::FileType::Symlink);
    auto fst = efs::status(link_path);
    ASSERT_TRUE(fst);
    EXPECT_EQ(fst->type, efs::FileType::Directory);

    auto target_read = efs::read_symlink(link_path);
    ASSERT_TRUE(target_read) << target_read.error().message.c_str();
    EXPECT_FALSE(target_read->empty());

    // Trailing separator on directory symlink must still be recognized as a symlink and never descend into target_dir.
    const loia::String link_with_slash = link_path + "/";
    EXPECT_TRUE(efs::is_symlink(link_with_slash));
    auto lst_slash = efs::symlink_status(link_with_slash);
    ASSERT_TRUE(lst_slash) << lst_slash.error().message.c_str();
    EXPECT_EQ(lst_slash->type, efs::FileType::Symlink);
    auto target_read_slash = efs::read_symlink(link_with_slash);
    ASSERT_TRUE(target_read_slash) << target_read_slash.error().message.c_str();

    auto removed_slash = efs::remove_all(link_with_slash);
    ASSERT_TRUE(removed_slash) << removed_slash.error().message.c_str();
    EXPECT_EQ(*removed_slash, 1u);
    EXPECT_FALSE(efs::exists(link_path));
    EXPECT_TRUE(efs::is_regular_file(sentinel));
    EXPECT_EQ(efs::read_file_string(sentinel).value_or(loia::String("")), "precious");

    // Same invariant for direct remove(".../dir_link/") and remove_all on parent directory.
    ASSERT_TRUE(efs::create_symlink(target_dir, link_path, true));
    auto removed_single = efs::remove(link_with_slash);
    ASSERT_TRUE(removed_single.is_ok()) << removed_single.error().message.c_str();
    EXPECT_TRUE(*removed_single);
    EXPECT_FALSE(efs::exists(link_path));
    EXPECT_TRUE(efs::is_regular_file(sentinel));

    ASSERT_TRUE(efs::create_symlink(target_dir, link_path, true));
    auto removed = efs::remove_all(link_parent);
    ASSERT_TRUE(removed) << removed.error().message.c_str();
    EXPECT_FALSE(efs::exists(link_parent));
    EXPECT_TRUE(efs::is_regular_file(sentinel));
}

TEST(EngraveFs, WeaklyCanonicalResolvesSymlinkBeforeDotDot) {
    TempDir root;
    const loia::String real_dir = efs::join(root.path, "real");
    const loia::String real_sub = efs::join(real_dir, "sub");
    ASSERT_TRUE(efs::create_directories(real_sub).is_ok());
    const loia::String sibling = efs::join(real_dir, "sibling.txt");
    ASSERT_TRUE(efs::write_file_string(sibling, "ok"));

    const loia::String link_path = efs::join(root.path, "link");
    auto linked = efs::create_symlink(real_sub, link_path, true);
    if (!linked) {
        GTEST_SKIP() << "symlink creation unavailable: " << linked.error().message.c_str();
    }

    auto canon_real = efs::canonical(real_dir);
    ASSERT_TRUE(canon_real) << canon_real.error().message.c_str();

    auto missing = efs::weakly_canonical(efs::join(root.path, "link/../missing.txt"));
    ASSERT_TRUE(missing) << missing.error().message.c_str();
    EXPECT_EQ(*missing, efs::join(*canon_real, "missing.txt"));

    auto existing = efs::weakly_canonical(efs::join(root.path, "link/../sibling.txt"));
    ASSERT_TRUE(existing) << existing.error().message.c_str();
    EXPECT_EQ(*existing, efs::join(*canon_real, "sibling.txt"));
}

TEST(EngraveFs, CopyFileRejectsSelfCopyWithoutTruncating) {
    TempDir root;
    const loia::String file = efs::join(root.path, "original.txt");
    ASSERT_TRUE(efs::write_file_string(file, "keep-intact"));

    auto self_copy = efs::copy_file(file, file, true);
    EXPECT_FALSE(self_copy);
    auto content = efs::read_file_string(file);
    ASSERT_TRUE(content) << content.error().message.c_str();
    EXPECT_EQ(*content, "keep-intact");

#ifndef _WIN32
    const loia::String hardlink = efs::join(root.path, "hardlink.txt");
    ASSERT_EQ(::link(file.c_str(), hardlink.c_str()), 0);
    auto hardlink_copy = efs::copy_file(file, hardlink, true);
    EXPECT_FALSE(hardlink_copy);
    auto after_hardlink = efs::read_file_string(file);
    ASSERT_TRUE(after_hardlink) << after_hardlink.error().message.c_str();
    EXPECT_EQ(*after_hardlink, "keep-intact");
#endif
}

} // namespace
