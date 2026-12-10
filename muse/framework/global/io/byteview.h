// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/span.h>
#include <loia/types.h>

#include "iodevice.h"

namespace muse::io {
// A synchronous reader over caller-owned bytes. The span must outlive the
// device and every consumer. Writes are rejected; no mutable alias is exposed.
struct ByteView final : IODevice {
    inline explicit ByteView(loia::Span<const loia::u8> bytes) : bytes_(bytes) {}

protected:
    inline bool do_open(OpenMode mode) override { return mode == READ_ONLY; }

    inline loia::usize data_size() const override { return bytes_.size(); }

    inline const loia::u8 *raw_data() const override { return bytes_.data(); }

    inline bool resize_data(loia::usize) override { return false; }

    inline loia::usize write_data(const loia::u8 *, loia::usize) override { return 0; }

private:
    loia::Span<const loia::u8> bytes_;
};
} // namespace muse::io
