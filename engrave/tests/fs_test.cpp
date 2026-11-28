#include <engrave/fs.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

namespace {
namespace efs = engrave::fs;

struct TempDir {
    std::string path;

    TempDir() {
        auto temp = efs::temp_directory_path();
        EXPECT_TRUE(temp) << (temp ? "" : temp.error().message);
        std::random_device rd;
        for (int i = 0; i < 32; ++i) {
            const std::string candidate = efs::join(*temp, "engrave-fs-test-" + std::to_string(rd()) + "-" + std::to_string(rd()));
            auto created = efs::create_directory(candidate);
            if (created && *created) {
                path = candidate;
                return;
            }
        }
        ADD_FAILURE() << "failed to allocate temp test directory";
    }

    ~TempDir() {
        if (!path.empty()) {
            (void) efs::remove_all(path);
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
TEST(EngraveFs, WindowsWideRoundTripAndSurrogateRejection) {
    const std::string utf8 = "C:/dir/\xE9\x9F\xB3\xF0\x9D\x84\x9E/test.mscz";
    auto w = efs::to_wide(utf8);
    ASSERT_TRUE(w) << w.error().message;
    auto back = efs::from_wide(*w);
    ASSERT_TRUE(back) << back.error().message;
    EXPECT_EQ(*back, utf8);

    // Embedded NUL and invalid UTF-8 rejected.
    EXPECT_FALSE(efs::to_wide(std::string_view("a\0b", 3)));
    EXPECT_FALSE(efs::to_wide("\xFF\xFE"));

    // Unpaired UTF-16 surrogates rejected with illegal_byte_sequence.
    const std::wstring bad_high = {L'a', static_cast<wchar_t>(0xD800), L'b'};
    const std::wstring bad_low = {L'a', static_cast<wchar_t>(0xDC00), L'b'};
    auto r1 = efs::from_wide(bad_high);
    ASSERT_FALSE(r1);
    EXPECT_EQ(r1.error().code, std::errc::illegal_byte_sequence);
    auto r2 = efs::from_wide(bad_low);
    ASSERT_FALSE(r2);
    EXPECT_EQ(r2.error().code, std::errc::illegal_byte_sequence);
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
    EXPECT_TRUE(efs::is_absolute("//server/share/file"));
    EXPECT_FALSE(efs::is_absolute("/foo"));
    EXPECT_FALSE(efs::is_absolute("C:foo"));

    EXPECT_EQ(efs::parent_path("C:/a"), "C:/");
    EXPECT_EQ(efs::parent_path("C:/"), "C:/");
    EXPECT_EQ(efs::parent_path("C:a"), "C:");
    EXPECT_EQ(efs::parent_path("C:"), "C:");
    EXPECT_EQ(efs::filename("C:/"), "");
    EXPECT_EQ(efs::filename("C:\\foo\\bar\\"), "");

    EXPECT_EQ(efs::lexically_normal("C:\\a\\b\\..\\c\\"), "C:/a/c");
    EXPECT_EQ(efs::lexically_normal("C:\\..\\.."), "C:/");
    EXPECT_EQ(efs::lexically_normal("\\\\server\\share\\a\\..\\b"), "//server/share/b");
    EXPECT_EQ(efs::lexically_normal("\\\\server\\share\\..\\.."), "//server/share");

    EXPECT_TRUE(efs::path_equal("C:/Foo/Bar", "c:\\foo\\bar"));
    EXPECT_TRUE(efs::is_path_prefix("C:/Foo", "c:/foo/bar/baz"));
    EXPECT_FALSE(efs::is_path_prefix("C:/Foo", "c:/foobar"));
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
    const std::string sub = efs::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD", "nested-\xF0\x9D\x84\x9E");
    auto created = efs::create_directories(sub);
    ASSERT_TRUE(created) << created.error().message;
    EXPECT_TRUE(*created);
    EXPECT_TRUE(efs::is_directory(sub));
    EXPECT_FALSE(efs::is_regular_file(sub));

    // Second create_directory returns false (not an error) for an existing directory.
    auto dup = efs::create_directory(sub);
    ASSERT_TRUE(dup) << dup.error().message;
    EXPECT_FALSE(*dup);

    const std::string file_path = efs::join(sub, "score-\xC3\xA9-\xF0\x9F\x8E\xBC.bin");
    const std::string payload("hello\0world\xFF", 12);
    ASSERT_TRUE(efs::write_file_string(file_path, payload));
    EXPECT_TRUE(efs::exists(file_path));
    EXPECT_TRUE(efs::is_regular_file(file_path));

    auto sz = efs::file_size(file_path);
    ASSERT_TRUE(sz) << sz.error().message;
    EXPECT_EQ(*sz, payload.size());

    auto read_back = efs::read_file_string(file_path);
    ASSERT_TRUE(read_back) << read_back.error().message;
    EXPECT_EQ(*read_back, payload);

    // Max-bytes cap rejects oversized files.
    auto capped = efs::read_file_string(file_path, 4);
    EXPECT_FALSE(capped);

    // Status of missing file returns NOT_FOUND (not an error); child of file returns error or NOT_FOUND cleanly.
    auto missing = efs::status(efs::join(sub, "does-not-exist"));
    ASSERT_TRUE(missing) << missing.error().message;
    EXPECT_EQ(missing->type, efs::FileType::NOT_FOUND);
    EXPECT_FALSE(missing->exists());

    // create_directory over a regular file fails with file_exists.
    auto over_file = efs::create_directory(file_path);
    ASSERT_FALSE(over_file);
    EXPECT_EQ(over_file.error().code, std::errc::file_exists);

    // last_write_time_sec & available_space succeed.
    auto mtime = efs::last_write_time_sec(file_path);
    ASSERT_TRUE(mtime) << mtime.error().message;
    EXPECT_GT(*mtime, 1500000000);
    auto space = efs::available_space(file_path);
    ASSERT_TRUE(space) << space.error().message;
    EXPECT_GT(*space, 0u);

    // copy_file with overwrite=false rejects existing destination; overwrite=true succeeds.
    const std::string copy_path = efs::join(sub, "copy.bin");
    ASSERT_TRUE(efs::copy_file(file_path, copy_path, false));
    auto dup_copy = efs::copy_file(file_path, copy_path, false);
    ASSERT_FALSE(dup_copy);
    EXPECT_EQ(dup_copy.error().code, std::errc::file_exists);
    ASSERT_TRUE(efs::copy_file(file_path, copy_path, true));

    // resize_file truncates and extends.
    ASSERT_TRUE(efs::resize_file(copy_path, 5));
    EXPECT_EQ(efs::file_size(copy_path).value_or(0), 5u);
    ASSERT_TRUE(efs::resize_file(copy_path, 32));
    EXPECT_EQ(efs::file_size(copy_path).value_or(0), 32u);

    // list_directory and is_empty_directory.
    auto empty = efs::is_empty_directory(sub);
    ASSERT_TRUE(empty);
    EXPECT_FALSE(*empty);
    auto entries = efs::list_directory(sub);
    ASSERT_TRUE(entries) << entries.error().message;
    EXPECT_EQ(entries->size(), 2u);

    // rename replaces destination.
    const std::string moved_path = efs::join(sub, "moved.bin");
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
    ASSERT_TRUE(removed);
    EXPECT_TRUE(*removed);
    auto removed_again = efs::remove(moved_path);
    ASSERT_TRUE(removed_again);
    EXPECT_FALSE(*removed_again);
}

TEST(EngraveFs, CanonicalWeaklyCanonicalAndRelative) {
    TempDir root;
    const std::string sub = efs::join(root.path, "alpha", "beta");
    ASSERT_TRUE(efs::create_directories(sub));

    auto canon_root = efs::canonical(root.path);
    ASSERT_TRUE(canon_root) << canon_root.error().message;
    EXPECT_TRUE(efs::is_absolute(*canon_root));

    const std::string messy = efs::join(root.path, "alpha/./beta/../beta");
    auto canon_sub = efs::canonical(messy);
    ASSERT_TRUE(canon_sub) << canon_sub.error().message;
    EXPECT_EQ(*canon_sub, efs::join(*canon_root, "alpha", "beta"));

    // Missing tail preserves normalized suffix over canonicalized existing prefix.
    const std::string missing = efs::join(root.path, "alpha/missing/../target.pdf");
    auto weak = efs::weakly_canonical(missing);
    ASSERT_TRUE(weak) << weak.error().message;
    EXPECT_EQ(*weak, efs::join(*canon_root, "alpha", "target.pdf"));

    auto rel = efs::relative(missing, sub);
    ASSERT_TRUE(rel) << rel.error().message;
    EXPECT_EQ(*rel, "../target.pdf");
}

TEST(EngraveFs, FileStreamingReadWriteSeekAndClose) {
    TempDir root;
    const std::string path = efs::join(root.path, "stream.bin");

    {
        auto f = efs::File::open(path, efs::OpenMode::WRITE_TRUNCATE);
        ASSERT_TRUE(f) << f.error().message;
        const std::array<std::byte, 6> initial = {std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}, std::byte{5}, std::byte{6}};
        ASSERT_TRUE(f->write_all(initial));
        EXPECT_EQ(f->tell().value_or(0), 6u);
        ASSERT_TRUE(f->seek(2));
        const std::array<std::byte, 2> patch = {std::byte{99}, std::byte{100}};
        ASSERT_TRUE(f->write_all(patch));
        ASSERT_TRUE(f->close());
    }

    {
        auto f = efs::File::open(path, efs::OpenMode::READ);
        ASSERT_TRUE(f) << f.error().message;
        std::array<std::byte, 4> buf{};
        std::vector<std::byte> all;
        for (;;) {
            auto n = f->read(buf);
            ASSERT_TRUE(n) << n.error().message;
            if (*n == 0) break;
            all.insert(all.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(*n));
        }
        ASSERT_EQ(all.size(), 6u);
        EXPECT_EQ(all[0], std::byte{1});
        EXPECT_EQ(all[1], std::byte{2});
        EXPECT_EQ(all[2], std::byte{99});
        EXPECT_EQ(all[3], std::byte{100});
        EXPECT_EQ(all[4], std::byte{5});
        EXPECT_EQ(all[5], std::byte{6});
    }
}

TEST(EngraveFs, SymlinksAndRemoveAllDoesNotFollow) {
    TempDir root;
    const std::string target_dir = efs::join(root.path, "real_dir");
    const std::string sentinel = efs::join(target_dir, "keep.txt");
    ASSERT_TRUE(efs::create_directory(target_dir));
    ASSERT_TRUE(efs::write_file_string(sentinel, "precious"));

    const std::string link_parent = efs::join(root.path, "holder");
    ASSERT_TRUE(efs::create_directory(link_parent));
    const std::string link_path = efs::join(link_parent, "dir_link");

    auto linked = efs::create_symlink(target_dir, link_path, true);
    if (!linked) {
        // Unprivileged Windows environments without Developer Mode may disallow symlink creation.
        GTEST_SKIP() << "symlink creation unavailable: " << linked.error().message;
    }

    EXPECT_TRUE(efs::is_symlink(link_path));
    auto lst = efs::symlink_status(link_path);
    ASSERT_TRUE(lst);
    EXPECT_EQ(lst->type, efs::FileType::SYMLINK);
    auto fst = efs::status(link_path);
    ASSERT_TRUE(fst);
    EXPECT_EQ(fst->type, efs::FileType::DIRECTORY);

    auto target_read = efs::read_symlink(link_path);
    ASSERT_TRUE(target_read) << target_read.error().message;
    EXPECT_FALSE(target_read->empty());

    // remove_all on link_parent must remove the symlink itself without deleting target_dir contents!
    auto removed = efs::remove_all(link_parent);
    ASSERT_TRUE(removed) << removed.error().message;
    EXPECT_FALSE(efs::exists(link_parent));
    EXPECT_TRUE(efs::is_regular_file(sentinel));
}

} // namespace
