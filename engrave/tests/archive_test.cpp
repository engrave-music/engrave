// SPDX-License-Identifier: GPL-3.0-only

import loia;
import engrave.base;
import engrave.fs;
import engrave.test_json;

int main(int argc, char **argv) {
    auto fail = [](const char *msg) -> int {
        loia::eprintln("{}", msg);
        return 1;
    };
    if (argc != 4) return fail("Usage: archive_test ARCHIVE MEMBER OUTPUT");
    auto raw = engrave::fs::read_file_bytes(argv[1]);
    if (!raw) return fail("Cannot open test archive");
    loia::Vec<loia::u8> bytes = loia::move(*raw);
    engrave::base::io::Buffer buffer(&bytes);
    if (!buffer.open(engrave::base::io::IODevice::READ_ONLY)) return fail("Cannot open buffer");
    engrave::base::ZipReader reader(&buffer);
    const bool exists = reader.file_exists(argv[2]);
    const auto extracted = reader.file_data(argv[2]);
    const bool error = reader.has_error();
    if (!engrave::fs::write_file_bytes(argv[3], extracted)) return fail("Cannot write extracted test result");
    loia::println("{}", engrave::runtime::dump_json(engrave::runtime::sorted_json_obj(
                            {{"exists", exists}, {"error", error}, {"size", extracted.size()}, {"buffer_size", buffer.size()}})));
    return 0;
}
