// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/span.h>
#include <loia/types.h>

#include "iodevice.h"

namespace muse::io {
// A synchronous reader over caller-owned bytes. The span must outlive the
// device and every consumer. Writes are rejected; no mutable alias is exposed.
struct ByteView final : IODevice {
    explicit ByteView(loia::Span<const loia::u8> bytes) : bytes_(bytes) {}

protected:
    bool do_open(OpenMode mode) override { return mode == READ_ONLY; }

    loia::usize data_size() const override { return bytes_.size(); }

    const loia::u8 *raw_data() const override { return bytes_.data(); }

    bool resize_data(loia::usize) override { return false; }

    loia::usize write_data(const loia::u8 *, loia::usize) override { return 0; }

private:
    loia::Span<const loia::u8> bytes_;
};
} // namespace muse::io
