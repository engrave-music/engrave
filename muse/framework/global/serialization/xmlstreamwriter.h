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

#include <initializer_list>

#include <loia/box.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "global/io/iodevice.h"
#include "global/types/string.h"

namespace muse {
struct TextStream;

struct XmlStreamWriter {
    XmlStreamWriter();
    explicit XmlStreamWriter(io::IODevice *dev);
    ~XmlStreamWriter();

    XmlStreamWriter(const XmlStreamWriter &) = delete;
    XmlStreamWriter &operator=(const XmlStreamWriter &) = delete;

    void set_indent(bool indent);
    bool indent() const;
    void set_round_trip_doubles(bool round_trip_doubles);
    bool round_trip_doubles() const;

    using Value = loia::Variant<loia::Monostate, int, unsigned int, signed long int, unsigned long int, signed long long,
                                unsigned long long, double, const char *, loia::StrView, String>;
    using Attribute = loia::Pair<loia::StrView, Value>;

    struct Attributes : loia::Vec<Attribute> {
        using trivially_relocatable_self = Attributes;
        using loia::Vec<Attribute>::Vec;
        Attributes() noexcept = default;

        Attributes(std::initializer_list<Attribute> init) : loia::Vec<Attribute>(init.begin(), init.end()) {}
    };

    void set_device(io::IODevice *dev);
    void flush();

    void start_document();
    void write_doctype(const String &type);

    void start_element(loia::StrView name, const Attributes &attrs = {});
    void start_element(const String &name, const Attributes &attrs = {});

    void start_element(const char *name, const Attributes &attrs = {}) { start_element(loia::StrView(name), attrs); }

    void end_element();

    void element(loia::StrView name, const Attributes &attrs = {});               // <element attr="value" />
    void element(loia::StrView name, const Value &body);                          // <element>body</element>
    void element(loia::StrView name, const Attributes &attrs, const Value &body); // <element attr="value" >body</element>

    void comment(const String &text);

    static loia::String escape_code_point(char32_t);
    static loia::String escape_string(loia::StrView, bool compact = false);

protected:
    void start_element_raw(const String &name);
    void element_raw(const String &name_with_attributes, const Value &body);
    void element_string_raw(const String &name_with_attributes, const String &body);
    void element_text_raw(const String &name, loia::StrView body, bool line_breaks);

private:

    void write_escaped(loia::StrView value);
    void write_value(const Value &v);

    struct Impl;
    loia::Box<Impl> impl_;
};
} // namespace muse
