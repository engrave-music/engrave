/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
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

#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../dom/property.h"
#include "io/iodevice.h"
#include "serialization/xmlstreamwriter.h"

namespace mu::engraving {
struct EngravingObject;

struct XmlWriter : muse::XmlStreamWriter {
    XmlWriter() = default;
    XmlWriter(muse::io::IODevice *dev);
    ~XmlWriter();

    inline const loia::Vec<loia::Pair<const EngravingObject *, loia::StrView>> &elements() const { return elements_value; }

    inline void set_record_elements(bool record) { record_elements = record; }

    void start_element_raw(const loia::String &name);
    void start_element(loia::StrView name, loia::Span<const Attribute> attrs = {});

    template <loia::usize N>
    void start_element(loia::StrView name, const Attribute (&attrs)[N]) {
        start_element(name, loia::Span<const Attribute>(attrs, N));
    }

    void start_element(const EngravingObject *se, loia::Span<const Attribute> attrs = {});

    template <loia::usize N>
    void start_element(const EngravingObject *se, const Attribute (&attrs)[N]) {
        start_element(se, loia::Span<const Attribute>(attrs, N));
    }

    void start_element(loia::StrView name, const EngravingObject *se, loia::Span<const Attribute> attrs = {});

    template <loia::usize N>
    void start_element(loia::StrView name, const EngravingObject *se, const Attribute (&attrs)[N]) {
        start_element(name, se, loia::Span<const Attribute>(attrs, N));
    }

    void tag(loia::StrView name, loia::Span<const Attribute> attrs = {});

    template <loia::usize N>
    void tag(loia::StrView name, const Attribute (&attrs)[N]) {
        tag(name, loia::Span<const Attribute>(attrs, N));
    }

    void tag(loia::StrView name, const Value &body);
    void tag(loia::StrView name, const Value &val, const Value &def);
    void tag(loia::StrView name, loia::Span<const Attribute> attrs, const Value &body);

    template <loia::usize N>
    void tag(loia::StrView name, const Attribute (&attrs)[N], const Value &body) {
        tag(name, loia::Span<const Attribute>(attrs, N), body);
    }

    void tag_raw(const loia::String &element_with_attrs, const Value &body = Value());

    void tag_property(Pid id, const PropertyValue &data, const PropertyValue &def = PropertyValue());
    void tag_property(loia::StrView name, const PropertyValue &data, const PropertyValue &def = PropertyValue());

    void tag_fraction(loia::StrView name, const Fraction &v, const Fraction &def = Fraction());
    void tag_point(loia::StrView name, const PointF &v);

    void write_xml(const loia::String &name, const loia::String &text, bool line_breaks = false);
    void write_xml(const loia::String &name, loia::Span<const Attribute> attrs, const loia::String &text, bool line_breaks = false);

    template <loia::usize N>
    void write_xml(const loia::String &name, const Attribute (&attrs)[N], const loia::String &text, bool line_breaks = false) {
        write_xml(name, loia::Span<const Attribute>(attrs, N), text, line_breaks);
    }

    void comment(const loia::String &text);

    void fail(loia::String message);

    inline const loia::String &error_string() const noexcept { return error_string_; }

    static loia::String xml_string(const loia::String &);

private:
    void tag_property(loia::StrView name, PType type, const PropertyValue &data);

    loia::Vec<loia::Pair<const EngravingObject *, loia::StrView>> elements_value;
    loia::String error_string_;
    bool record_elements = false;
};
} // namespace mu::engraving
