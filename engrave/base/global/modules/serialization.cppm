// SPDX-License-Identifier: GPL-3.0-only
export module engrave.base:serialization;

import :base;
import :io;
import loia;

// === textstream ===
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

export namespace engrave::base {
namespace io {
struct IODevice;
struct WriteBudget;
} // namespace io

struct TextStream {
    TextStream();
    explicit TextStream(engrave::base::io::IODevice *device);
    ~TextStream();

    void set_device(engrave::base::io::IODevice *device);

    inline void set_round_trip_doubles(bool value) { round_trip_doubles_ = value; }

    inline bool round_trip_doubles() const { return round_trip_doubles_; }

    void flush();
    bool require_entry_space(loia::usize bytes);

    bool has_error() const noexcept;

    inline void set_error() noexcept { failed_ = true; }

    TextStream &operator<<(char ch);
    TextStream &operator<<(loia::i32);
    TextStream &operator<<(loia::u32);
    TextStream &operator<<(double);
    TextStream &operator<<(loia::i64);
    TextStream &operator<<(loia::u64);
    TextStream &operator<<(const char *s);
    TextStream &operator<<(loia::StrView);
    TextStream &operator<<(loia::Span<const loia::u8> b);

private:
    void write(const char *ch, loia::usize len);
    engrave::base::io::IODevice *device_ = nullptr;
    engrave::base::io::WriteBudget *budget_ = nullptr;
    loia::Vec<loia::u8> buf_;
    bool round_trip_doubles_ = false;
    bool failed_ = false;
};
} // namespace engrave::base

// === json_archive ===
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::base::json {

inline constexpr loia::JsonWriteOptions k_pretty_archive_opts{
    .indent = 2,
    .escape_slash = true,
    .escape_del = true,
    .repair_invalid_utf8 = true,
};

[[nodiscard]] inline loia::Optional<int> rounded_int(loia::JsonRef value) {
    const auto number = value.try_f64();
    if (!number) return loia::nullopt;
    const double rounded = loia::round(*number);
    if (rounded >= loia::min_value<int>() && rounded <= loia::max_value<int>()) {
        return static_cast<int>(rounded);
    }
    return loia::nullopt;
}

} // namespace engrave::base::json

// === xmlstreamreader ===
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

export namespace engrave::base {
struct XmlStreamReader {

    enum TokenType { NO_TOKEN = 0, INVALID, START_DOCUMENT, END_DOCUMENT, START_ELEMENT, END_ELEMENT, CHARACTERS, COMMENT, DTD, UNKNOWN };

    enum Error { NO_ERROR, UNEXPECTED_ELEMENT_ERROR, CUSTOM_ERROR, NOT_WELL_FORMED_ERROR, PREMATURE_END_OF_DOCUMENT_ERROR };

    struct Attribute {
        loia::StrView name;
        loia::String value;
    };

    XmlStreamReader();
    explicit XmlStreamReader(engrave::base::io::IODevice *device);
    explicit XmlStreamReader(loia::Span<const loia::u8> data);
    explicit XmlStreamReader(loia::StrView data);
    ~XmlStreamReader();

    XmlStreamReader(const XmlStreamReader &) = delete;
    XmlStreamReader &operator=(const XmlStreamReader &) = delete;

    void set_data(loia::Span<const loia::u8> data);
    void set_data(loia::StrView data);
    // Start a fresh cursor over the same parsed document. Each reader owns a
    // reference and can advance, raise errors or replace its input independently.
    void share_document(const XmlStreamReader &parsed);

    bool read_next_start_element();
    bool at_end() const;
    void skip_current_element();
    TokenType read_next();
    TokenType token_type() const;
    loia::StrView token_string() const;

    inline bool is_start_document() const { return token_type() == START_DOCUMENT; }

    inline bool is_end_document() const { return token_type() == END_DOCUMENT; }

    inline bool is_start_element() const { return token_type() == START_ELEMENT; }

    inline bool is_end_element() const { return token_type() == END_ELEMENT; }

    inline bool is_characters() const { return token_type() == CHARACTERS; }

    bool is_whitespace() const;

    loia::StrView name() const;

    bool has_attribute(loia::StrView name) const;
    loia::String attribute(loia::StrView name) const;
    loia::String attribute(loia::StrView name, const loia::String &def) const;
    loia::StrView ascii_attribute(loia::StrView name) const;
    loia::StrView ascii_attribute(loia::StrView name, loia::StrView def) const;
    int int_attribute(loia::StrView name) const;
    int int_attribute(loia::StrView name, int def) const;
    double double_attribute(loia::StrView name) const;
    double double_attribute(loia::StrView name, double def) const;
    loia::Vec<Attribute> attributes() const;

    bool no_children() const;

    loia::String read_body() const;

    loia::String text() const;
    loia::StrView ascii_text() const;
    loia::String read_text();
    loia::StrView read_ascii_text();
    int read_int(bool *ok = nullptr, int base = 10);
    double read_double(bool *ok = nullptr);

    loia::i64 byte_offset() const;
    Error error() const;
    bool is_error() const;
    loia::String error_string() const;
    void raise_error(const loia::String &message);

private:
    struct Xml;

    void try_parse_entity(Xml *xml);
    loia::String node_value(const Xml *xml) const;

    loia::Box<Xml> xml_;
    TokenType token_ = TokenType::NO_TOKEN;

    loia::FlatMap<loia::String, loia::String> entities_;
};

bool is_valid_xml_fragment(loia::StrView fragment);
bool is_valid_xml_fragment(loia::StrView fragment, loia::FnRef<bool()> poll);
} // namespace engrave::base

// === xmlstreamwriter ===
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

export namespace engrave::base {
struct TextStream;

struct XmlStreamWriter {
    XmlStreamWriter();
    explicit XmlStreamWriter(engrave::base::io::IODevice *dev);
    ~XmlStreamWriter();

    XmlStreamWriter(const XmlStreamWriter &) = delete;
    XmlStreamWriter &operator=(const XmlStreamWriter &) = delete;

    void set_indent(bool indent);
    bool indent() const;
    void set_round_trip_doubles(bool round_trip_doubles);
    bool round_trip_doubles() const;

    using Value = loia::Variant<loia::Monostate, int, unsigned int, signed long int, unsigned long int, signed long long,
                                unsigned long long, double, const char *, loia::StrView, loia::String>;
    using Attribute = loia::Pair<loia::StrView, Value>;

    struct Attributes : loia::Vec<Attribute> {
        using trivially_relocatable_self = Attributes;
        using loia::Vec<Attribute>::Vec;
        Attributes() noexcept = default;

        template <loia::usize N>
        Attributes(const Attribute (&init)[N]) : loia::Vec<Attribute>(init, init + N) {}

        template <loia::usize N>
        Attributes &operator=(const Attribute (&init)[N]) {
            this->assign(loia::Span<const Attribute>(init, N));
            return *this;
        }
    };

    void set_device(engrave::base::io::IODevice *dev);
    void flush();
    bool has_error() const noexcept;
    void set_error() noexcept;

    void start_document();
    void write_doctype(loia::StrView type);

    void start_element(loia::StrView name, loia::Span<const Attribute> attrs = {});

    template <loia::usize N>
    void start_element(loia::StrView name, const Attribute (&attrs)[N]) {
        start_element(name, loia::Span<const Attribute>(attrs, N));
    }

    inline void start_element(const char *name, loia::Span<const Attribute> attrs = {}) { start_element(loia::StrView(name), attrs); }

    template <loia::usize N>
    void start_element(const char *name, const Attribute (&attrs)[N]) {
        start_element(loia::StrView(name), loia::Span<const Attribute>(attrs, N));
    }

    void end_element();

    void element(loia::StrView name, loia::Span<const Attribute> attrs = {}); // <element attr="value" />

    template <loia::usize N>
    void element(loia::StrView name, const Attribute (&attrs)[N]) {
        element(name, loia::Span<const Attribute>(attrs, N));
    }

    void element(loia::StrView name, const Value &body);                                    // <element>body</element>
    void element(loia::StrView name, loia::Span<const Attribute> attrs, const Value &body); // <element attr="value" >body</element>

    template <loia::usize N>
    void element(loia::StrView name, const Attribute (&attrs)[N], const Value &body) {
        element(name, loia::Span<const Attribute>(attrs, N), body);
    }

    void comment(loia::StrView text);

    static loia::String escape_code_point(char32_t);
    static loia::String escape_string(loia::StrView, bool compact = false);

protected:
    void start_element_raw(loia::StrView name);
    void element_raw(loia::StrView name_with_attributes, const Value &body);
    void element_string_raw(loia::StrView name_with_attributes, loia::StrView body);
    void element_text_raw(loia::StrView name, loia::StrView body, bool line_breaks);

private:

    void write_escaped(loia::StrView value);
    void write_value(const Value &v);

    struct Impl;
    loia::Box<Impl> impl_;
};
} // namespace engrave::base

// === zipcontainer ===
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

export namespace engrave::base {
struct ZipContainer {
    static bool starts_with_entry(const loia::u8 *data, loia::usize size, loia::Span<const loia::u8> name);

    explicit ZipContainer(engrave::base::io::IODevice *device);
    ~ZipContainer();

    ZipContainer(const ZipContainer &) = delete;
    ZipContainer &operator=(const ZipContainer &) = delete;

    enum Status { NO_ERROR, FILE_OPEN_ERROR, FILE_READ_ERROR, FILE_WRITE_ERROR, FILE_ERROR };

    struct FileInfo {
        loia::String file_path;
        bool is_dir = false;
        bool is_file = false;
        bool is_sym_link = false;
        unsigned int crc = 0;
        loia::i64 size = 0;

        inline bool is_valid() const { return is_dir || is_file || is_sym_link; }
    };

    Status status() const;

    void close();

    // Read
    loia::Vec<FileInfo> file_info_list() const;
    int count() const;

    bool file_exists(loia::StrView file_name) const;
    loia::Vec<loia::u8> file_data(loia::StrView file_name) const;

    // Write
    enum CompressionPolicy { ALWAYS_COMPRESS, NEVER_COMPRESS, AUTO_COMPRESS };

    void set_compression_policy(CompressionPolicy policy);
    CompressionPolicy compression_policy() const;

    void add_file(loia::StrView file_name, loia::Span<const loia::u8> data);
    void add_directory(loia::StrView dir_name);

private:

    struct Impl;
    loia::Box<Impl> p;
};
} // namespace engrave::base

// === zipreader ===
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

export namespace engrave::base {
struct ZipReader {

    struct FileInfo {
        loia::String file_path;
        bool is_dir = false;
        bool is_file = false;
        bool is_sym_link = false;
        loia::u64 size = 0;

        inline bool is_valid() const { return is_dir || is_file || is_sym_link; }
    };

    static bool starts_with_entry(loia::Span<const loia::u8> data, loia::Span<const loia::u8> name);

    explicit ZipReader(loia::StrView file_path);
    explicit ZipReader(engrave::base::io::IODevice *device);
    ~ZipReader();

    ZipReader(const ZipReader &) = delete;
    ZipReader &operator=(const ZipReader &) = delete;

    bool exists() const;
    void close();
    bool has_error() const;

    loia::Vec<FileInfo> file_info_list() const;
    bool file_exists(loia::StrView file_name) const;
    loia::Vec<loia::u8> file_data(loia::StrView file_name) const;

private:
    struct Impl;
    loia::Box<Impl> impl_;
    loia::String file_path_;
};
} // namespace engrave::base

// === zipwriter ===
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

export namespace engrave::base {
namespace io {
struct IODevice;
} // namespace io

struct ZipWriter {
    enum class Compression { DEFLATE, STORE };

    explicit ZipWriter(engrave::base::io::IODevice *device, Compression compression = Compression::DEFLATE);
    ~ZipWriter();

    ZipWriter(const ZipWriter &) = delete;
    ZipWriter &operator=(const ZipWriter &) = delete;

    void close();
    bool has_error() const;

    void add_file(loia::StrView file_name, loia::Span<const loia::u8> data);

private:

    void flush();

    struct Impl;
    loia::Box<Impl> impl_;
    engrave::base::io::IODevice *device_ = nullptr;
};
} // namespace engrave::base
