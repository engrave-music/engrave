// Test helpers: SHA-256 and a PNG reader, so a render can be compared with the
// hashes the render goldens recorded (scripts/golden.py: sha256 over the RGBA bytes
// PIL decodes, and sha256 over the SVG text).

#pragma once

#include <base/optional.h>
#include <base/span.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/vec.h>

namespace music::test {

base::String sha256_hex(base::Span<const base::u8> data);

struct Image {
    base::u32 width = 0;
    base::u32 height = 0;
    base::Vec<base::u8> rgba; // 8-bit RGBA, row-major, no row padding
};

// A PNG cairo writes: 8-bit RGBA, no interlacing.
base::Optional<Image> decode_png(base::Span<const base::u8> file, base::String &error);

} // namespace music::test
