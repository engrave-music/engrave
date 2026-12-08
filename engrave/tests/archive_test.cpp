// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>

#include <loia/io.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/score/json.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"
#include <engrave/fs.h>

int main(int argc, char **argv) {
    auto fail = [](const char *msg) -> int {
        loia::eprintln("{}", msg);
        return 1;
    };
    if (argc != 4) return fail("Usage: archive_test ARCHIVE MEMBER OUTPUT");
    auto raw = engrave::fs::read_file_bytes(argv[1]);
    if (!raw) return fail("Cannot open test archive");
    loia::Vec<loia::u8> bytes = loia::move(*raw);
    muse::io::Buffer buffer(&bytes);
    if (!buffer.open(muse::io::IODevice::READ_ONLY)) return fail("Cannot open buffer");
    muse::ZipReader reader(&buffer);
    const bool exists = reader.file_exists(argv[2]);
    const auto extracted = reader.file_data(argv[2]);
    const bool error = reader.has_error();
    if (!engrave::fs::write_file_bytes(argv[3], extracted)) return fail("Cannot write extracted test result");
    std::cout << music::dump_json(music::sorted_json_obj(
                                      {{"exists", exists}, {"error", error}, {"size", extracted.size()}, {"buffer_size", buffer.size()}}))
                     .c_str()
              << '\n';
    return 0;
}
