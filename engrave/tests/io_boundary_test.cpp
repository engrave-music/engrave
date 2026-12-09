// SPDX-License-Identifier: GPL-3.0-only
#include <loia/array.h>
#include <loia/fmt.h>
#include <loia/io.h>
#include <loia/span.h>
#include <loia/test.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "global/io/buffer.h"
#include "global/serialization/internal/zipcontainer.h"
#include "global/serialization/textstream.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/serialization/xmlstreamwriter.h"
#include "io/byteview.h"

static_assert(!__is_polymorphic(muse::TextStream));
static_assert(!__is_polymorphic(muse::XmlStreamReader));
static_assert(!__is_polymorphic(muse::XmlStreamWriter));

TEST("ByteView/BorrowsBytesAndPreservesSeekBounds") {
    const loia::Array<loia::u8, 5> data{0, 0xff, 3, 4, 5};
    muse::io::ByteView view(data);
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
    CHECK(!view.open(muse::io::IODevice::WRITE_ONLY));
    CHECK(!view.open(muse::io::IODevice::READ_WRITE));
    REQUIRE(view.open());
    CHECK(view.pos() == 0u);
}

TEST("ByteView/EmptyInput") {
    muse::io::ByteView view(loia::Span<const loia::u8>{});
    REQUIRE(view.open());
    CHECK(view.seek(0));
    CHECK(!view.seek(1));
    CHECK(view.read_all().empty());
}

#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/utility.h>

#include "io/streamfile.h"
#include <engrave/fs.h>

TEST("StreamingFile/UnicodePathAndHeaderSeek") {
    const auto temp = engrave::fs::temp_directory_path();
    REQUIRE(temp, "{}", temp.error().message.c_str());
    const loia::String path = engrave::fs::join(*temp, loia::String("engrave-\xE9\x9F\xB3\xF0\x9D\x84\x9E-\xF0\x9F\x98\x80-") +
                                                           loia::format("{}", loia::SteadyClock::now().since_epoch().as_ns()));

    struct Cleanup {
        loia::String p;

        ~Cleanup() { loia::ignore = engrave::fs::remove(p); }
    } cleanup{path};

    muse::io::StreamingFileDevice out(path);
    REQUIRE(out.open(muse::io::IODevice::WRITE_ONLY));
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
        muse::io::StreamingFileDevice out(path, 4);
        REQUIRE(out.open(muse::io::IODevice::WRITE_ONLY));
        REQUIRE(out.write(data, 4) == 4u);
        CHECK(out.write(data, 1) == 0u);
        CHECK(out.limit_exceeded());
        out.close();
        CHECK(engrave::fs::file_size(path).value_or(0) == 4u);
    }
    {
        muse::io::StreamingFileDevice out(path, 4, 5);
        REQUIRE(out.open(muse::io::IODevice::WRITE_ONLY));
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
    muse::io::StreamingFileDevice out("/dev/full");
    REQUIRE(out.open(muse::io::IODevice::WRITE_ONLY));
    const loia::u8 value = 1;
    out.write(&value, 1);
    out.close();
    CHECK(out.has_error());
}
#endif

TEST("XmlBuffer/ParsesBorrowedBytesAtCurrentPositionWithoutReadAll") {
    struct BorrowOnlyBuffer : muse::io::Buffer {
        using Buffer::Buffer;

        loia::Vec<loia::u8> do_read_all() override {
            CHECK(false, "unexpected owning read");
            return {};
        }
    };

    const loia::StrView text("skip<root>value</root>");
    loia::Vec<loia::u8> bytes(reinterpret_cast<const loia::u8 *>(text.data()),
                              reinterpret_cast<const loia::u8 *>(text.data()) + text.size());
    const auto expected = bytes;
    BorrowOnlyBuffer device(&bytes);
    REQUIRE(device.open());
    REQUIRE(device.seek(4));
    muse::XmlStreamReader xml(&device);
    CHECK(device.pos() == device.size());
    REQUIRE(xml.read_next_start_element());
    CHECK(xml.name() == "root");
    CHECK(xml.read_text() == loia::String("value"));
    CHECK(bytes == expected);
}

TEST("ZipBuffer/StoredSelfAliasingEntrySurvivesHeaderWritesAndReallocation") {
    constexpr muse::ZipContainer::CompressionPolicy policies[] = {
        muse::ZipContainer::NEVER_COMPRESS,
        muse::ZipContainer::AUTO_COMPRESS,
    };
    constexpr const char *inputs[] = {"", "input bytes"};
    for (const auto policy : policies) {
        for (const auto input : inputs) {
            const loia::StrView text(input);
            loia::Vec<loia::u8> archive(reinterpret_cast<const loia::u8 *>(text.data()),
                                        reinterpret_cast<const loia::u8 *>(text.data()) + text.size());
            const auto expected = archive;
            muse::io::Buffer device(&archive);
            REQUIRE(device.open(muse::io::IODevice::READ_WRITE));
            {
                muse::ZipContainer writer(&device);
                writer.set_compression_policy(policy);
                writer.add_file("self", archive);
                writer.close();
                REQUIRE(writer.status() == muse::ZipContainer::NO_ERROR);
            }
            device.close();
            REQUIRE(device.open());
            muse::ZipContainer reader(&device);
            CHECK(reader.file_data("self") == expected);
            CHECK(reader.status() == muse::ZipContainer::NO_ERROR);
        }
    }
}

TEST("TextStream/ClosedAndNullDeviceLatchFailureAndClearBuffer") {
    // Null device: writing immediately latches failure.
    {
        muse::TextStream stream(nullptr);
        stream << "hello";
        CHECK(stream.has_error());
    }

    // Closed device: both small and multi-buffer writes latch failure without writing or buffering.
    {
        loia::Vec<loia::u8> bytes;
        muse::io::Buffer closed_buf(&bytes);
        REQUIRE(!closed_buf.is_open());

        muse::TextStream stream(&closed_buf);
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
        muse::io::Buffer buf(&bytes);
        REQUIRE(buf.open(muse::io::IODevice::WRITE_ONLY));

        muse::TextStream stream(&buf);
        stream << "pending";
        CHECK(!stream.has_error());

        buf.close();
        stream.flush();
        CHECK(stream.has_error());
        CHECK(bytes.empty());
    }
}
