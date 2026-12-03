#pragma once

#include <loia/expected.h>
#include <loia/io_error.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "global/types/bytearray.h"

namespace muse::io {
// Native filesystem with virtual ":/..." resource-root resolution. Paths under
// the resource root are read-only.
struct NativeFileSystem {
    explicit NativeFileSystem(loia::StrView resource_root);
    ~NativeFileSystem();

    bool exists(loia::StrView path) const noexcept;
    loia::IoResult<muse::ByteArray> read_file(loia::StrView file_path) const;
    loia::IoResult<void> write_file(loia::StrView file_path, loia::Span<const loia::u8> data) const;
    loia::IoResult<void> make_path(loia::StrView path) const;
    loia::IoResult<void> remove(loia::StrView path) const;
    loia::IoResult<loia::Vec<loia::String>> scan_files(loia::StrView root_dir) const;

private:
    struct Target {
        loia::String path;
        loia::String virtual_rel;
        bool valid = false;
        bool resource = false; // read-only: a ":/" path or resolves inside the resource root
        bool virtual_path = false;
    };

    Target resolve(loia::StrView path) const noexcept;
    bool is_inside_resource_root(loia::StrView path) const noexcept;
    bool is_protected_path(loia::StrView path) const noexcept;
    bool is_resource_ancestor(loia::StrView path) const noexcept;

    loia::String resource_root_;
    bool has_resource_root_ = false;
};

NativeFileSystem *file_system();
void set_file_system(NativeFileSystem *file_system);
} // namespace muse::io
