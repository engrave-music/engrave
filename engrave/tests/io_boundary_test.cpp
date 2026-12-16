// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.fs;

static_assert(!__is_polymorphic(engrave::base::io::IODevice));
static_assert(!__is_polymorphic(engrave::base::TextStream));
static_assert(!__is_polymorphic(engrave::base::XmlStreamReader));
static_assert(!__is_polymorphic(engrave::base::XmlStreamWriter));

TEST("Buffer/MovesPreserveOwnedAndBorrowedStorage") {
    using namespace engrave::base::io;
    auto owned = Buffer::opened(IODevice::READ_WRITE, loia::Vec<loia::u8>::of(1, 2, 3));
    REQUIRE(owned.seek(1));
    Buffer moved(loia::move(owned));
    IODevice &device = moved;
    CHECK(device.read_all() == loia::Vec<loia::u8>::of(2, 3));
    auto external = loia::Vec<loia::u8>::of(4, 5);
    moved = Buffer::opened(IODevice::APPEND, &external);
    const loia::u8 byte = 6;
    REQUIRE(device.write(&byte, 1) == 1u);
    CHECK(external == loia::Vec<loia::u8>::of(4, 5, 6));
    CHECK(device.read_data() == external.data());
}

TEST("ByteView/BorrowsBytesAndPreservesSeekBounds") {
    const loia::Array<loia::u8, 5> data{0, 0xff, 3, 4, 5};
    engrave::base::io::ByteView view(data);
    REQUIRE(view.open());
    CHECK(view.read_data() == data.data());
    CHECK(view.size() == data.size());
    REQUIRE(view.seek(1));
    loia::u8 read[8]{};
    CHECK(view.read(read, 8) == 4u);
    CHECK(read[0] == 0xff);
    CHECK(!view.seek(6));
    CHECK(view.pos() == 5u);
    CHECK(view.seek(0));
    CHECK(view.read_all().size() == data.size());
    view.close();
    CHECK(!view.open(engrave::base::io::IODevice::WRITE_ONLY));
    CHECK(!view.open(engrave::base::io::IODevice::READ_WRITE));
    REQUIRE(view.open());
    CHECK(view.pos() == 0u);
}

TEST("ByteView/EmptyInput") {
    engrave::base::io::ByteView view(loia::Span<const loia::u8>{});
    REQUIRE(view.open());
    CHECK(view.seek(0));
    CHECK(!view.seek(1));
    CHECK(view.read_all().empty());
}

TEST("StreamingFile/UnicodePathAndHeaderSeek") {
    const auto temp = engrave::fs::temp_directory_path();
    REQUIRE(temp, "{}", temp.error().message.c_str());
    const loia::String path = engrave::fs::join(*temp, loia::String("engrave-\xE9\x9F\xB3\xF0\x9D\x84\x9E-\xF0\x9F\x98\x80-") +
                                                           loia::format("{}", loia::SteadyClock::now().since_epoch().as_ns()));

    struct Cleanup {
        loia::String p;

        ~Cleanup() { loia::ignore = engrave::fs::remove(p); }
    } cleanup{path};

    engrave::base::io::StreamingFileDevice out(path);
    REQUIRE(out.open(engrave::base::io::IODevice::WRITE_ONLY));
    const loia::u8 data[]{1, 2, 3, 4};
    REQUIRE(out.write(data, 4) == 4u);
    REQUIRE(out.seek(0));
    REQUIRE(out.write(data + 3, 1) == 1u);
    out.close();
    REQUIRE(!out.has_error(), "{}", out.error_string().c_str());
    const auto result = engrave::fs::read_file_string(path);
    REQUIRE(result, "{}", result.error().message.c_str());
    CHECK(*result == loia::StrView("\x04\x02\x03\x04", 4));
}

TEST("StreamingFile/LimitsApplyBeforeWritesAndCountRewrites") {
    const auto temp = engrave::fs::temp_directory_path();
    REQUIRE(temp, "{}", temp.error().message.c_str());
    const loia::String path = engrave::fs::join(*temp, loia::String("engrave-stream-limit-") +
                                                           loia::format("{}", loia::SteadyClock::now().since_epoch().as_ns()));

    struct Cleanup {
        loia::String p;

        ~Cleanup() { loia::ignore = engrave::fs::remove(p); }
    } cleanup{path};

    const loia::u8 data[]{1, 2, 3, 4};
    {
        engrave::base::io::StreamingFileDevice out(path, 4);
        REQUIRE(out.open(engrave::base::io::IODevice::WRITE_ONLY));
        REQUIRE(out.write(data, 4) == 4u);
        CHECK(out.write(data, 1) == 0u);
        CHECK(out.limit_exceeded());
        out.close();
        CHECK(engrave::fs::file_size(path).value_or(0) == 4u);
    }
    {
        engrave::base::io::StreamingFileDevice out(path, 4, 5);
        REQUIRE(out.open(engrave::base::io::IODevice::WRITE_ONLY));
        REQUIRE(out.write(data, 4) == 4u);
        REQUIRE(out.seek(0));
        CHECK(out.write(data, 2) == 0u);
        CHECK(out.limit_exceeded());
        out.close();
        CHECK(engrave::fs::file_size(path).value_or(0) == 4u);
    }
}

#ifndef _WIN32
TEST("StreamingFile/FinalizationFailurePropagates") {
    engrave::base::io::StreamingFileDevice out("/dev/full");
    REQUIRE(out.open(engrave::base::io::IODevice::WRITE_ONLY));
    const loia::u8 value = 1;
    out.write(&value, 1);
    out.close();
    CHECK(out.has_error());
}
#endif

TEST("XmlBuffer/ParsesBorrowedBytesAtCurrentPositionWithoutReadAll") {
    struct BorrowOnlyBuffer final : engrave::base::io::IODevice {
        explicit BorrowOnlyBuffer(loia::Span<const loia::u8> bytes) : IODevice(this), bytes(bytes) {}

        loia::Span<const loia::u8> bytes;

        bool do_open(OpenMode mode) { return mode == READ_ONLY; }

        loia::usize data_size() const { return bytes.size(); }

        const loia::u8 *raw_data() const { return bytes.data(); }

        bool resize_data(loia::usize) { return false; }

        loia::usize write_data(const loia::u8 *, loia::usize) { return 0; }

        loia::Vec<loia::u8> do_read_all() {
            CHECK(false, "unexpected owning read");
            return {};
        }
    };

    const loia::StrView text("skip<root>value</root>");
    loia::Vec<loia::u8> bytes(reinterpret_cast<const loia::u8 *>(text.data()),
                              reinterpret_cast<const loia::u8 *>(text.data()) + text.size());
    const auto expected = bytes;
    BorrowOnlyBuffer device(bytes);
    REQUIRE(device.open());
    REQUIRE(device.seek(4));
    engrave::base::XmlStreamReader xml(&device);
    CHECK(device.pos() == device.size());
    REQUIRE(xml.read_next_start_element());
    CHECK(xml.name() == "root");
    CHECK(xml.read_text() == loia::String("value"));
    CHECK(bytes == expected);
}

TEST("ZipBuffer/IncompressibleEntriesAreStoredAndIndexedByNormalizedName") {
    const loia::Vec<loia::u8> small = loia::Vec<loia::u8>::of(0x80, 0xff, 0, 1);
    const loia::Vec<loia::u8> repeated(512);
    loia::Vec<loia::u8> archive;
    auto out = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY, &archive);
    engrave::base::ZipWriter writer(&out);
    writer.add_file("./dir/first", small);
    writer.add_file("dir/first", repeated);
    writer.add_file("last", repeated);
    writer.close();
    REQUIRE(!writer.has_error());
    REQUIRE(archive.size() > 30u);
    CHECK(archive[8] == 0);
    CHECK(archive[9] == 0);
    engrave::base::io::ByteView input(archive);
    REQUIRE(input.open());
    engrave::base::ZipReader reader(&input);
    CHECK(!reader.file_exists("absent"));
    CHECK(reader.file_data("missing").empty());
    CHECK(reader.file_exists("last"));
    CHECK(reader.file_data("last") == repeated);
    CHECK(reader.file_exists("dir/first"));
    CHECK(reader.file_data("dir/first") == small);
    CHECK(!reader.has_error());
}

TEST("ZipBuffer/StoredSelfAliasingEntrySurvivesHeaderWritesAndReallocation") {
    constexpr engrave::base::ZipContainer::CompressionPolicy policies[] = {
        engrave::base::ZipContainer::NEVER_COMPRESS,
        engrave::base::ZipContainer::AUTO_COMPRESS,
        engrave::base::ZipContainer::ALWAYS_COMPRESS,
    };
    constexpr const char *inputs[] = {"", "input bytes"};
    for (const auto policy : policies) {
        for (const auto input : inputs) {
            const loia::StrView text(input);
            loia::Vec<loia::u8> archive(reinterpret_cast<const loia::u8 *>(text.data()),
                                        reinterpret_cast<const loia::u8 *>(text.data()) + text.size());
            const auto expected = archive;
            engrave::base::io::Buffer device(&archive);
            REQUIRE(device.open(engrave::base::io::IODevice::READ_WRITE));
            {
                engrave::base::ZipContainer writer(&device);
                writer.set_compression_policy(policy);
                writer.add_file("self", archive);
                writer.close();
                REQUIRE(writer.status() == engrave::base::ZipContainer::NO_ERROR);
            }
            device.close();
            REQUIRE(device.open());
            engrave::base::ZipContainer reader(&device);
            CHECK(reader.file_data("self") == expected);
            CHECK(reader.status() == engrave::base::ZipContainer::NO_ERROR);
        }
    }
}

TEST("TextStream/ClosedAndNullDeviceLatchFailureAndClearBuffer") {
    // Null device: writing immediately latches failure.
    {
        engrave::base::TextStream stream(nullptr);
        stream << "hello";
        CHECK(stream.has_error());
    }

    // Closed device: both small and multi-buffer writes latch failure without writing or buffering.
    {
        loia::Vec<loia::u8> bytes;
        engrave::base::io::Buffer closed_buf(&bytes);
        REQUIRE(!closed_buf.is_open());

        engrave::base::TextStream stream(&closed_buf);
        stream << "small";
        CHECK(stream.has_error());

        loia::Vec<loia::u8> big;
        big.resize(32768, static_cast<loia::u8>('x'));
        stream << loia::Span<const loia::u8>(big.data(), big.size());
        stream.flush();
        CHECK(stream.has_error());
        CHECK(bytes.empty());
    }

    // Device closed after buffering but before flush: flush latches failure and clears pending data.
    {
        loia::Vec<loia::u8> bytes;
        engrave::base::io::Buffer buf(&bytes);
        REQUIRE(buf.open(engrave::base::io::IODevice::WRITE_ONLY));

        engrave::base::TextStream stream(&buf);
        stream << "pending";
        CHECK(!stream.has_error());

        buf.close();
        stream.flush();
        CHECK(stream.has_error());
        CHECK(bytes.empty());
    }
}
