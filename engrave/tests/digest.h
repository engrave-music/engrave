// Test helpers: SHA-256 and a PNG reader, so a render can be compared with the
// hashes the render goldens recorded (scripts/golden.py: sha256 over the RGBA bytes
// PIL decodes, and sha256 over the SVG text).

#pragma once

#include <loia/optional.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/vec.h>

namespace music::test {

loia::String sha256_hex(loia::Span<const loia::u8> data);

struct Image {
    loia::u32 width = 0;
    loia::u32 height = 0;
    loia::Vec<loia::u8> rgba; // 8-bit RGBA, row-major, no row padding
};

// A PNG cairo writes: 8-bit RGBA, no interlacing.
loia::Optional<Image> decode_png(loia::Span<const loia::u8> file, loia::String &error);

} // namespace music::test
