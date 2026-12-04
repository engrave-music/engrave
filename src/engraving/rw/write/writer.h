/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

#include <memory>
#include <vector>

#include <loia/traits.h>
#include <loia/variant.h>

#include "engraving/rw/xmlwriter.h"
#include "global/io/iodevice.h"
#include "global/types/bytearray.h"
#include "writecontext.h"

namespace mu::engraving {
struct Score;
struct EngravingItem;
struct Segment;
} // namespace mu::engraving

namespace mu::engraving::write {
struct Write470Plan;
struct WriteContext;
} // namespace mu::engraving::write

namespace mu::engraving::rw {
struct WriteInOutData;
} // namespace mu::engraving::rw

namespace mu::engraving::write {

struct Writer {
    using Supported = loia::Variant<loia::Monostate>;

    template <typename T>
    static void check_supported_static(T item) {
        if constexpr (loia::is_same_v<T, const EngravingItem *> || loia::is_same_v<T, EngravingItem *>) {
            // supported
        } else {
            [[maybe_unused]] Supported check(item);
        }
    }

    template <typename T>
    void write_item(const T item, XmlWriter &xml) {
#ifndef NDEBUG
        check_supported_static(item);
#endif
        do_write_item(static_cast<const EngravingItem *>(item), xml);
    }

    Writer();

    bool write_score(Score *score, muse::io::IODevice *device, rw::WriteInOutData *out = nullptr);
    bool write_score_470(Score *score, muse::io::IODevice *device, const Write470Plan &plan, bool inline_master_chord_list,
                         const rw::WriteInOutData *inout = nullptr);

    static void write(Score *score, XmlWriter &xml, WriteContext &ctx);

private:
    static void write(Score *score, XmlWriter &xml, WriteContext &ctx, bool inline_chord_list);
    void do_write_item(const EngravingItem *item, XmlWriter &xml);
};
} // namespace mu::engraving::write
