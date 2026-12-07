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
#pragma once

#include <loia/box.h>
#include <loia/flat_set.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "io/iodevice.h"

namespace muse {
struct XmlStreamReader {

    enum TokenType { NO_TOKEN = 0, INVALID, START_DOCUMENT, END_DOCUMENT, START_ELEMENT, END_ELEMENT, CHARACTERS, COMMENT, DTD, UNKNOWN };

    enum Error { NO_ERROR, UNEXPECTED_ELEMENT_ERROR, CUSTOM_ERROR, NOT_WELL_FORMED_ERROR, PREMATURE_END_OF_DOCUMENT_ERROR };

    struct Attribute {
        loia::StrView name;
        loia::String value;
    };

    XmlStreamReader();
    explicit XmlStreamReader(io::IODevice *device);
    explicit XmlStreamReader(loia::Span<const loia::u8> data);
    explicit XmlStreamReader(loia::StrView data);
    ~XmlStreamReader();

    XmlStreamReader(const XmlStreamReader &) = delete;
    XmlStreamReader &operator=(const XmlStreamReader &) = delete;

    void set_data(loia::Span<const loia::u8> data);
    void set_data(loia::StrView data);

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
} // namespace muse
