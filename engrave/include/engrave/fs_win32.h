#pragma once

#ifdef _WIN32

#include <string>
#include <string_view>

#include <base/str_view.h>
#include <base/string.h>

#include <engrave/fs.h>

namespace engrave::fs {

// Strict UTF-8 <-> UTF-16 conversions rejecting embedded NUL and unpaired surrogates.
Result<std::wstring> to_wide(base::StrView utf8);
Result<base::String> from_wide(std::wstring_view wide);
// Converts UTF-8 to a Win32-ready wide path ('\' separators, normalizing and applying the
// '\\?\' / '\\?\UNC\' extended-length prefix for paths >= 248 UTF-16 code units, while
// preserving explicitly supplied '\\?\' and '\\.\' device paths).
Result<std::wstring> to_native_wide(base::StrView utf8);

} // namespace engrave::fs

#endif
