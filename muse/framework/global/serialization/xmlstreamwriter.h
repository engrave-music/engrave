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
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "global/io/iodevice.h"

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

    void set_device(io::IODevice *dev);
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
} // namespace muse
