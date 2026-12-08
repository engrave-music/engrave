// SPDX-License-Identifier: GPL-3.0-only
#include <array>
#include <type_traits>

#include <gtest/gtest.h>
#include <loia/io.h>
#include <loia/span.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "global/io/buffer.h"
#include "global/serialization/internal/zipcontainer.h"
#include "global/serialization/textstream.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/serialization/xmlstreamwriter.h"
#include "io/byteview.h"

static_assert(!std::is_polymorphic_v<muse::TextStream>);
static_assert(!std::is_polymorphic_v<muse::XmlStreamReader>);
static_assert(!std::is_polymorphic_v<muse::XmlStreamWriter>);

TEST(ByteView, BorrowsBytesAndPreservesSeekBounds) {
    const std::array<uint8_t, 5> data{0, 0xff, 3, 4, 5};
    muse::io::ByteView view(data);
    ASSERT_TRUE(view.open());
    EXPECT_EQ(view.read_data(), data.data());
    EXPECT_EQ(view.size(), data.size());
    ASSERT_TRUE(view.seek(1));
    uint8_t read[8]{};
    EXPECT_EQ(view.read(read, 8), 4u);
    EXPECT_EQ(read[0], 0xff);
    EXPECT_FALSE(view.seek(6));
    EXPECT_EQ(view.pos(), 5u);
    EXPECT_TRUE(view.seek(0));
    EXPECT_EQ(view.read_all().size(), data.size());
    view.close();
    EXPECT_FALSE(view.open(muse::io::IODevice::WRITE_ONLY));
    EXPECT_FALSE(view.open(muse::io::IODevice::READ_WRITE));
    ASSERT_TRUE(view.open());
    EXPECT_EQ(view.pos(), 0u);
}

TEST(ByteView, EmptyInput) {
    muse::io::ByteView view(loia::Span<const uint8_t>{});
    ASSERT_TRUE(view.open());
    EXPECT_TRUE(view.seek(0));
    EXPECT_FALSE(view.seek(1));
    EXPECT_TRUE(view.read_all().empty());
}

#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/utility.h>

#include "io/streamfile.h"
#include <engrave/fs.h>

TEST(StreamingFile, UnicodePathAndHeaderSeek) {
    const auto temp = engrave::fs::temp_directory_path();
    ASSERT_TRUE(temp) << temp.error().message.c_str();
    const loia::String path = engrave::fs::join(*temp, loia::String("engrave-\xE9\x9F\xB3\xF0\x9D\x84\x9E-\xF0\x9F\x98\x80-") +
                                                           std::to_string(loia::SteadyClock::now().since_epoch().as_ns()));

    struct Cleanup {
        loia::String p;

        ~Cleanup() { loia::ignore = engrave::fs::remove(p); }
    } cleanup{path};

    muse::io::StreamingFileDevice out(std::string(path.data(), path.size()));
    ASSERT_TRUE(out.open(muse::io::IODevice::WRITE_ONLY));
    const uint8_t data[]{1, 2, 3, 4};
    ASSERT_EQ(out.write(data, 4), 4u);
    ASSERT_TRUE(out.seek(0));
    ASSERT_EQ(out.write(data + 3, 1), 1u);
    out.close();
    ASSERT_FALSE(out.has_error()) << out.error_string().c_str();
    const auto result = engrave::fs::read_file_string(path);
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_EQ(*result, loia::StrView("\x04\x02\x03\x04", 4));
}

TEST(StreamingFile, LimitsApplyBeforeWritesAndCountRewrites) {
    const auto temp = engrave::fs::temp_directory_path();
    ASSERT_TRUE(temp) << temp.error().message.c_str();
    const loia::String path =
        engrave::fs::join(*temp, loia::String("engrave-stream-limit-") + std::to_string(loia::SteadyClock::now().since_epoch().as_ns()));

    struct Cleanup {
        loia::String p;

        ~Cleanup() { loia::ignore = engrave::fs::remove(p); }
    } cleanup{path};

    const uint8_t data[]{1, 2, 3, 4};
    {
        muse::io::StreamingFileDevice out(std::string(path.data(), path.size()), 4);
        ASSERT_TRUE(out.open(muse::io::IODevice::WRITE_ONLY));
        ASSERT_EQ(out.write(data, 4), 4u);
        EXPECT_EQ(out.write(data, 1), 0u);
        EXPECT_TRUE(out.limit_exceeded());
        out.close();
        EXPECT_EQ(engrave::fs::file_size(path).value_or(0), 4u);
    }
    {
        muse::io::StreamingFileDevice out(std::string(path.data(), path.size()), 4, 5);
        ASSERT_TRUE(out.open(muse::io::IODevice::WRITE_ONLY));
        ASSERT_EQ(out.write(data, 4), 4u);
        ASSERT_TRUE(out.seek(0));
        EXPECT_EQ(out.write(data, 2), 0u);
        EXPECT_TRUE(out.limit_exceeded());
        out.close();
        EXPECT_EQ(engrave::fs::file_size(path).value_or(0), 4u);
    }
}

#ifndef _WIN32
TEST(StreamingFile, FinalizationFailurePropagates) {
    muse::io::StreamingFileDevice out("/dev/full");
    ASSERT_TRUE(out.open(muse::io::IODevice::WRITE_ONLY));
    const uint8_t value = 1;
    out.write(&value, 1);
    out.close();
    EXPECT_TRUE(out.has_error());
}
#endif

TEST(XmlBuffer, ParsesBorrowedBytesAtCurrentPositionWithoutReadAll) {
    struct BorrowOnlyBuffer : muse::io::Buffer {
        using Buffer::Buffer;

        loia::Vec<loia::u8> do_read_all() override {
            ADD_FAILURE() << "unexpected owning read";
            return {};
        }
    };

    const loia::StrView text("skip<root>value</root>");
    loia::Vec<loia::u8> bytes(reinterpret_cast<const loia::u8 *>(text.data()),
                              reinterpret_cast<const loia::u8 *>(text.data()) + text.size());
    const auto expected = bytes;
    BorrowOnlyBuffer device(&bytes);
    ASSERT_TRUE(device.open());
    ASSERT_TRUE(device.seek(4));
    muse::XmlStreamReader xml(&device);
    EXPECT_EQ(device.pos(), device.size());
    ASSERT_TRUE(xml.read_next_start_element());
    EXPECT_EQ(xml.name(), "root");
    EXPECT_EQ(xml.read_text(), loia::String("value"));
    EXPECT_EQ(bytes, expected);
}

TEST(ZipBuffer, StoredSelfAliasingEntrySurvivesHeaderWritesAndReallocation) {
    for (const auto policy : {muse::ZipContainer::NEVER_COMPRESS, muse::ZipContainer::AUTO_COMPRESS}) {
        for (const auto input : {"", "input bytes"}) {
            const loia::StrView text(input);
            loia::Vec<loia::u8> archive(reinterpret_cast<const loia::u8 *>(text.data()),
                                        reinterpret_cast<const loia::u8 *>(text.data()) + text.size());
            const auto expected = archive;
            muse::io::Buffer device(&archive);
            ASSERT_TRUE(device.open(muse::io::IODevice::READ_WRITE));
            {
                muse::ZipContainer writer(&device);
                writer.set_compression_policy(policy);
                writer.add_file("self", archive);
                writer.close();
                ASSERT_EQ(writer.status(), muse::ZipContainer::NO_ERROR);
            }
            device.close();
            ASSERT_TRUE(device.open());
            muse::ZipContainer reader(&device);
            EXPECT_EQ(reader.file_data("self"), expected);
            EXPECT_EQ(reader.status(), muse::ZipContainer::NO_ERROR);
        }
    }
}

TEST(TextStream, ClosedAndNullDeviceLatchFailureAndClearBuffer) {
    // Null device: writing immediately latches failure.
    {
        muse::TextStream stream(nullptr);
        stream << "hello";
        EXPECT_TRUE(stream.has_error());
    }

    // Closed device: both small and multi-buffer writes latch failure without writing or buffering.
    {
        loia::Vec<loia::u8> bytes;
        muse::io::Buffer closed_buf(&bytes);
        ASSERT_FALSE(closed_buf.is_open());

        muse::TextStream stream(&closed_buf);
        stream << "small";
        EXPECT_TRUE(stream.has_error());

        loia::Vec<loia::u8> big;
        big.resize(32768, static_cast<loia::u8>('x'));
        stream << loia::Span<const loia::u8>(big.data(), big.size());
        stream.flush();
        EXPECT_TRUE(stream.has_error());
        EXPECT_TRUE(bytes.empty());
    }

    // Device closed after buffering but before flush: flush latches failure and clears pending data.
    {
        loia::Vec<loia::u8> bytes;
        muse::io::Buffer buf(&bytes);
        ASSERT_TRUE(buf.open(muse::io::IODevice::WRITE_ONLY));

        muse::TextStream stream(&buf);
        stream << "pending";
        EXPECT_FALSE(stream.has_error());

        buf.close();
        stream.flush();
        EXPECT_TRUE(stream.has_error());
        EXPECT_TRUE(bytes.empty());
    }
}
