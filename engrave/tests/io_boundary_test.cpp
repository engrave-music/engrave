// SPDX-License-Identifier: GPL-3.0-only
#include <array>
#include <type_traits>

#include <gtest/gtest.h>
#include <loia/span.h>

#include "global/io/buffer.h"
#include "global/serialization/internal/zipcontainer.h"
#include "global/serialization/textstream.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/serialization/xmlstreamwriter.h"
#include "global/types/bytearray.h"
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
    ASSERT_FALSE(out.has_error()) << out.error_string();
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

TEST(ByteArray, CopiesOwnBytesEvenWhenMutablePointerWasLentBeforeCopy) {
    muse::ByteArray original("abc");
    uint8_t *borrowed = original.data();
    muse::ByteArray copy = original;
    ASSERT_NE(original.const_data(), copy.const_data());
    borrowed[0] = 'x';
    EXPECT_EQ(copy, muse::ByteArray("abc"));
    copy[1] = 'y';
    EXPECT_EQ(original, muse::ByteArray("xbc"));
    EXPECT_EQ(copy.const_data()[copy.size()], 0);
}

TEST(ByteArray, BinarySlicesAndSelfAppendPreserveBytesAcrossReallocation) {
    const uint8_t bytes[]{0, 0xff, 1, 2};
    muse::ByteArray value(bytes, 4);
    value.push_back(value);
    EXPECT_EQ(value.size(), 8u);
    EXPECT_EQ(value.left(4), value.right(4));
    const auto slice = value.const_data() + 1;
    value.push_back(slice, 3);
    EXPECT_EQ(value.right(3), muse::ByteArray(bytes + 1, 3));
    EXPECT_EQ(value.const_data()[value.size()], 0);
    EXPECT_EQ(value.left(100), value);
    EXPECT_EQ(value.right(100), value);
}

TEST(ByteArray, EmptyAndMovedFromValuesRemainReadableAndReusable) {
    muse::ByteArray empty;
    EXPECT_EQ(empty.const_data()[0], 0);
    empty.reserve(100);
    EXPECT_TRUE(empty.empty());
    muse::ByteArray value("abc");
    muse::ByteArray moved(std::move(value));
    EXPECT_EQ(moved, muse::ByteArray("abc"));
    value.clear();
    EXPECT_EQ(value.const_data()[0], 0);
    value.push_back('z');
    EXPECT_EQ(value, muse::ByteArray("z"));
    value.resize(4);
    EXPECT_EQ(value.const_data()[4], 0);
    EXPECT_EQ(value[1], 0);
}

TEST(XmlBuffer, ParsesBorrowedBytesAtCurrentPositionWithoutReadAll) {
    struct BorrowOnlyBuffer : muse::io::Buffer {
        using Buffer::Buffer;

        muse::ByteArray do_read_all() override { throw std::runtime_error("unexpected owning read"); }
    };

    muse::ByteArray bytes("skip<root>value</root>");
    const auto expected = bytes;
    BorrowOnlyBuffer device(&bytes);
    ASSERT_TRUE(device.open());
    ASSERT_TRUE(device.seek(4));
    muse::XmlStreamReader xml(&device);
    EXPECT_EQ(device.pos(), device.size());
    ASSERT_TRUE(xml.read_next_start_element());
    EXPECT_EQ(xml.name(), "root");
    EXPECT_EQ(xml.read_text(), muse::String("value"));
    EXPECT_EQ(bytes, expected);
}

TEST(ZipBuffer, StoredSelfAliasingEntrySurvivesHeaderWritesAndReallocation) {
    for (const auto policy : {muse::ZipContainer::NEVER_COMPRESS, muse::ZipContainer::AUTO_COMPRESS}) {
        for (const auto input : {"", "input bytes"}) {
            muse::ByteArray archive(input);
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
