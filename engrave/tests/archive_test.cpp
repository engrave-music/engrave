// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>
#include <stdexcept>

#include "engrave/src/score/json.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"
#include <engrave/fs.h>

int main(int argc, char **argv) {
    try {
        if (argc != 4) throw std::invalid_argument("Usage: archive_test ARCHIVE MEMBER OUTPUT");
        const auto raw = engrave::fs::read_file_bytes(argv[1]);
        if (!raw) throw std::runtime_error("Cannot open test archive");
        muse::ByteArray bytes(raw->data(), raw->size());
        muse::io::Buffer buffer(&bytes);
        if (!buffer.open(muse::io::IODevice::READ_ONLY)) throw std::runtime_error("Cannot open buffer");
        muse::ZipReader reader(&buffer);
        const bool exists = reader.file_exists(argv[2]);
        const auto extracted = reader.file_data(argv[2]);
        const bool error = reader.has_error();
        if (!engrave::fs::write_file_bytes(
                argv[3], loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(extracted.const_data()), extracted.size())))
            throw std::runtime_error("Cannot write extracted test result");
        std::cout << music::dump_json(
                         music::sorted_json_obj(
                             {{"exists", exists}, {"error", error}, {"size", extracted.size()}, {"buffer_size", buffer.size()}}))
                         .c_str()
                  << '\n';
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
