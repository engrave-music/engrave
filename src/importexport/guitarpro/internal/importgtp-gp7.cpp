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

#include <loia/types.h>

#include "engraving/dom/bracketitem.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stringtunings.h"
#include "gtp/gp67dombuilder.h"
#include "importgtp.h"
#include "log.h"
#include "serialization/zipreader.h"

using namespace muse;
using namespace muse::io;
using namespace mu::engraving;

namespace mu::iex::guitarpro {
namespace {
constexpr loia::u64 g_p7_max_entry_bytes = 64ull * 1024 * 1024;
constexpr loia::u64 g_p7_max_total_bytes = 128ull * 1024 * 1024;
constexpr loia::usize g_p7_max_entries = 4096;
} // namespace

//---------------------------------------------------------
//   read
//---------------------------------------------------------

bool GuitarPro7::read(IODevice *io) {
    f = io;
    previous_tempo = -1;
    gpif_read_ = false;

    ZipReader zip(io);
    const auto entries = zip.file_info_list();
    if (zip.has_error() || entries.empty() || entries.size() > ::mu::iex::guitarpro::g_p7_max_entries) {
        LOGE() << "Invalid or oversized Guitar Pro 7 archive";
        return false;
    }

    loia::u64 total = 0;
    for (const auto &entry : entries) {
        if (entry.size > ::mu::iex::guitarpro::g_p7_max_entry_bytes || total > ::mu::iex::guitarpro::g_p7_max_total_bytes - entry.size) {
            LOGE() << "Guitar Pro 7 archive declares an unsafe uncompressed size";
            return false;
        }
        total += entry.size;
    }

    if (!zip.file_exists("Content/score.gpif")) {
        LOGE() << "Guitar Pro 7 archive has no Content/score.gpif";
        return false;
    }

    loia::Vec<loia::u8> file_data = zip.file_data("Content/score.gpif");
    if (zip.has_error() || file_data.empty() || file_data.size() > ::mu::iex::guitarpro::g_p7_max_entry_bytes) {
        LOGE() << "Invalid Content/score.gpif in Guitar Pro 7 archive";
        return false;
    }

    loia::Vec<loia::u8> parts_data;
    if (zip.file_exists("Content/PartConfiguration")) {
        parts_data = zip.file_data("Content/PartConfiguration");
        if (parts_data.size() > ::mu::iex::guitarpro::g_p7_max_entry_bytes) {
            LOGE() << "Oversized Content/PartConfiguration in Guitar Pro 7 archive";
            return false;
        }
    }
    zip.close();

    properties_ = read_properties(&parts_data);

    read_gpif(&file_data);
    return gpif_read_;
}

//---------------------------------------------------------
//   readProperties
//---------------------------------------------------------

GuitarPro::GPProperties GuitarPro7::read_properties(loia::Vec<loia::u8> *data) {
    GPProperties properties;
    loia::usize parts_info_size = data->size();
    const loia::usize num_instr_offset = 8;
    if (parts_info_size <= num_instr_offset) {
        LOGE() << "failed to read gp properties";
        return properties;
    }

    loia::usize number_of_instruments = static_cast<loia::usize>((*data)[num_instr_offset]);
    if (parts_info_size <= num_instr_offset + number_of_instruments) {
        LOGE() << "failed to read gp properties";
        return properties;
    }

    loia::Vec<TabImportOption> parts_import_opts = properties.parts_import_options;

    for (loia::usize i = num_instr_offset + 1; i <= num_instr_offset + number_of_instruments; i++) {
        parts_import_opts.push_back(static_cast<TabImportOption>((*data)[i]));
    }

    return properties;
}

loia::Optional<loia::Box<GP67DomBuilder>> GuitarPro7::create_gp_dom_builder() const {
    return loia::make_box<GP67DomBuilder>(GP67DomBuilder::Version::GP7);
}
} // namespace mu::iex::guitarpro
