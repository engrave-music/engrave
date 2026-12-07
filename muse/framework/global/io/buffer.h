/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <loia/types.h>
#include <loia/vec.h>

#include "iodevice.h"

namespace muse::io {
struct Buffer : IODevice {
    static Buffer opened(OpenMode, loia::Vec<loia::u8> * = nullptr);
    static Buffer opened(OpenMode, loia::Vec<loia::u8> &&);

    Buffer();
    Buffer(loia::usize size);
    Buffer(const loia::u8 *data, loia::usize size);
    Buffer(loia::Vec<loia::u8> *ba);
    Buffer(loia::Vec<loia::u8> &&ba);

    const loia::Vec<loia::u8> &data() const;

protected:

    bool do_open(OpenMode m) override;
    loia::Vec<loia::u8> do_read_all() override;
    loia::usize data_size() const override;
    const loia::u8 *raw_data() const override;
    bool resize_data(loia::usize size) override;
    loia::usize write_data(const loia::u8 *data, loia::usize len) override;

private:

    loia::Vec<loia::u8> *ref_ = nullptr;
    loia::Vec<loia::u8> ba_;
};
} // namespace muse::io
