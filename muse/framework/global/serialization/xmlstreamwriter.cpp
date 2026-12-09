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
#include "xmlstreamwriter.h"

#include <loia/algo.h>
#include <loia/limits.h>
#include <loia/span.h>
#include <loia/types.h>
#include <loia/utf8.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "global/io/writebudget.h"
#include "global/log.h"
#include "textstream.h"

using namespace muse;

namespace {
loia::usize utf8_chunk_size(loia::StrView text) {
    if (text.size() <= 4096) return text.size();
    loia::usize count = 4096;
    while (count > 4093 && (static_cast<unsigned char>(text[count]) & 0xc0) == 0x80) --count;
    return count;
}
} // namespace

struct XmlStreamWriter::Impl {
    loia::Vec<loia::String> stack;
    TextStream stream;
    bool indent = true;

    void put_level() {
        if (!indent) return;
        loia::usize level = stack.size();
        for (loia::usize i = 0; i < level * 2; ++i) {
            stream << ' ';
        }
    }
};

XmlStreamWriter::XmlStreamWriter() : impl_(loia::make_box<Impl>()) {}

XmlStreamWriter::XmlStreamWriter(io::IODevice *dev) : impl_(loia::make_box<Impl>()) { impl_->stream.set_device(dev); }

XmlStreamWriter::~XmlStreamWriter() {
    if (!has_error()) {
        flush();
    }
}

void XmlStreamWriter::set_indent(bool indent) { impl_->indent = indent; }

bool XmlStreamWriter::indent() const { return impl_->indent; }

void XmlStreamWriter::set_round_trip_doubles(bool round_trip_doubles) { impl_->stream.set_round_trip_doubles(round_trip_doubles); }

bool XmlStreamWriter::round_trip_doubles() const { return impl_->stream.round_trip_doubles(); }

void XmlStreamWriter::set_device(io::IODevice *dev) { impl_->stream.set_device(dev); }

void XmlStreamWriter::flush() { impl_->stream.flush(); }

bool XmlStreamWriter::has_error() const noexcept { return impl_->stream.has_error(); }

void XmlStreamWriter::set_error() noexcept { impl_->stream.set_error(); }

void XmlStreamWriter::start_document() {
    if (has_error()) [[unlikely]]
        return;
    impl_->stream << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
}

void XmlStreamWriter::write_doctype(loia::StrView type) {
    if (has_error()) [[unlikely]]
        return;
    impl_->stream << "<!DOCTYPE " << type << '>' << '\n';
}

loia::String XmlStreamWriter::escape_code_point(const char32_t c) {
    switch (c) {
        case U'<': return loia::String("&lt;");
        case U'>': return loia::String("&gt;");
        case U'&': return loia::String("&amp;");
        case U'\"': return loia::String("&quot;");
        default:
            // ignore invalid characters in xml 1.0
            if ((c < 0x20 && c != 0x09 && c != 0x0A && c != 0x0D)) {
                return loia::String();
            }
            char bytes[4];
            const auto count = loia::utf8::encode(loia::utf8::is_scalar(c) ? c : U'\uFFFD', bytes);
            return loia::String(bytes, count);
    }
}

loia::String XmlStreamWriter::escape_string(const loia::StrView str, bool compact) {
    // XML escaping can expand one input byte to six output bytes. Account for
    // each 4 KiB chunk before escaping it, and poll cooperatively.
    auto *budget = io::active_write_budget;
    if (budget && budget->failed()) return {};
    loia::String escaped;
    loia::usize next_poll = 0;
    for (loia::usize pos = 0; pos < str.size();) {
        if (pos >= next_poll) {
            if (budget) {
                const loia::usize chunk = loia::min<loia::usize>(4096, str.size() - pos);
                const auto max = loia::max_value<loia::u64>();
                const auto amount = chunk > max / 6 ? max : static_cast<loia::u64>(chunk) * 6;
                if (!budget->charge(amount)) return {};
            }
            next_poll = pos + 4096;
        }
        const auto step = loia::utf8::decode_next(str, pos);
        const char32_t c = step.cp;
        if (step.valid && step.len > 1) {
            escaped.append(str.data() + pos, step.len);
        } else if (compact && c >= U' ' && c < 0x80 && c != U'<' && c != U'>' && c != U'&' && c != U'"') {
            escaped.push_back(static_cast<char>(c));
        } else {
            escaped += escape_code_point(c);
        }
        pos += step.len;
    }

    return escaped;
}

void XmlStreamWriter::write_escaped(loia::StrView value) {
    if (has_error()) [[unlikely]]
        return;
    const bool compact = !impl_->indent;
    if (const auto *budget = io::active_write_budget; budget && budget->archive_entry) {
        while (value.size() > 4096) {
            const loia::usize length = utf8_chunk_size(value);
            const loia::String escaped = escape_string(value.substr(0, length), compact);
            if (has_error()) [[unlikely]] {
                impl_->stream.set_error();
                return;
            }
            impl_->stream << escaped.view();
            if (has_error()) [[unlikely]]
                return;
            value.remove_prefix(length);
        }
    }
    const loia::String escaped = escape_string(value, compact);
    if (has_error()) [[unlikely]] {
        impl_->stream.set_error();
        return;
    }
    impl_->stream << escaped.view();
}

void XmlStreamWriter::write_value(const Value &v) {
    if (has_error()) [[unlikely]]
        return;
    // loia::Monostate, int, unsigned int, signed long int, unsigned long int, signed long long, unsigned long long,
    // double, const char*, loia::StrView, String
    switch (v.index()) {
        case 0: break;
        case 1: impl_->stream << loia::i32{loia::get<int>(v)}; break;
        case 2: impl_->stream << loia::u32{loia::get<unsigned int>(v)}; break;
        case 3: impl_->stream << loia::i64{loia::get<signed long int>(v)}; break;
        case 4: impl_->stream << loia::u64{loia::get<unsigned long int>(v)}; break;
        case 5: impl_->stream << loia::i64{loia::get<signed long long>(v)}; break;
        case 6: impl_->stream << loia::u64{loia::get<unsigned long long>(v)}; break;
        case 7: impl_->stream << loia::get<double>(v); break;
        case 8: write_escaped(loia::get<const char *>(v)); break;
        case 9: write_escaped(loia::get<loia::StrView>(v)); break;
        case 10: {
            const auto &value = loia::get<loia::String>(v);
            if (value.size() > 4096 && !impl_->stream.require_entry_space(value.size())) return;
            write_escaped(value.view());
            break;
        }
        default:
            LOGI() << "index: " << v.index();
            UNREACHABLE;
            break;
    }
}

void XmlStreamWriter::start_element(loia::StrView name, loia::Span<const Attribute> attrs) {
    if (has_error()) [[unlikely]]
        return;
    IF_ASSERT_FAILED(!name.contains(' ')) {}

    impl_->put_level();
    impl_->stream << '<' << name;
    for (const Attribute &a : attrs) {
        if (has_error()) [[unlikely]]
            return;
        impl_->stream << ' ' << a.first << '=' << '\"';
        write_value(a.second);
        impl_->stream << '\"';
    }
    impl_->stream << '>' << '\n';
    impl_->stack.emplace_back(name.data(), name.size());
}

void XmlStreamWriter::start_element_raw(loia::StrView name) {
    if (has_error()) [[unlikely]]
        return;
    impl_->put_level();
    impl_->stream << '<' << name << '>' << '\n';
    const auto sp = name.find(' ');
    impl_->stack.emplace_back(sp ? name.substr(0, *sp) : name);
}

void XmlStreamWriter::end_element() {
    if (has_error()) [[unlikely]]
        return;
    if (impl_->stack.empty()) return;
    impl_->put_level();
    loia::String tag = loia::move(impl_->stack.back());
    impl_->stack.pop_back();
    impl_->stream << "</" << tag.view() << '>' << '\n';
}

// <element attr="value" />
void XmlStreamWriter::element(loia::StrView name, loia::Span<const Attribute> attrs) {
    if (has_error()) [[unlikely]]
        return;
    IF_ASSERT_FAILED(!name.contains(' ')) {}

    impl_->put_level();
    impl_->stream << '<' << name;
    for (const Attribute &a : attrs) {
        if (has_error()) [[unlikely]]
            return;
        impl_->stream << ' ' << a.first << '=' << '\"';
        write_value(a.second);
        impl_->stream << '\"';
    }
    impl_->stream << "/>\n";
}

void XmlStreamWriter::element(loia::StrView name, const Value &body) {
    if (has_error()) [[unlikely]]
        return;
    IF_ASSERT_FAILED(!name.contains(' ')) {}

    impl_->put_level();
    impl_->stream << '<' << name << '>';
    write_value(body);
    impl_->stream << "</" << name << '>' << '\n';
}

void XmlStreamWriter::element(loia::StrView name, loia::Span<const Attribute> attrs, const Value &body) {
    if (has_error()) [[unlikely]]
        return;
    IF_ASSERT_FAILED(!name.contains(' ')) {}

    impl_->put_level();
    impl_->stream << '<' << name;
    for (const Attribute &a : attrs) {
        if (has_error()) [[unlikely]]
            return;
        impl_->stream << ' ' << a.first << '=' << '\"';
        write_value(a.second);
        impl_->stream << '\"';
    }
    impl_->stream << ">";
    write_value(body);
    impl_->stream << "</" << name << '>' << '\n';
}

void XmlStreamWriter::element_raw(loia::StrView name_with_attributes, const Value &body) {
    if (has_error()) [[unlikely]]
        return;
    impl_->put_level();
    if (body.index() == 0) {
        impl_->stream << '<' << name_with_attributes << "/>\n";
    } else {
        const auto sp = name_with_attributes.find(' ');
        const loia::StrView ename = sp ? name_with_attributes.substr(0, *sp) : name_with_attributes;
        impl_->stream << '<' << name_with_attributes << '>';
        write_value(body);
        impl_->stream << "</" << ename << '>' << '\n';
    }
}

void XmlStreamWriter::element_string_raw(loia::StrView name_with_attributes, loia::StrView body) {
    if (has_error()) [[unlikely]]
        return;
    impl_->put_level();
    if (body.empty()) {
        impl_->stream << '<' << name_with_attributes << "/>\n";
    } else {
        const auto sp = name_with_attributes.find(' ');
        const loia::StrView ename = sp ? name_with_attributes.substr(0, *sp) : name_with_attributes;
        impl_->stream << '<' << name_with_attributes << '>';
        impl_->stream << body;
        impl_->stream << "</" << ename << '>' << '\n';
    }
}

void XmlStreamWriter::element_text_raw(loia::StrView name, loia::StrView body, bool line_breaks) {
    if (has_error()) [[unlikely]]
        return;
    if (!impl_->stream.require_entry_space(body.size())) return;
    impl_->put_level();
    impl_->stream << '<' << name;
    if (body.empty()) {
        impl_->stream << "/>\n";
        return;
    }
    impl_->stream << '>';
    loia::String chunk;
    while (!body.empty()) {
        if (has_error() || !impl_->stream.require_entry_space(body.size())) return;
        const loia::usize count = utf8_chunk_size(body);
        chunk.clear();
        for (char ch : body.substr(0, count)) {
            if (line_breaks && ch == '\n')
                chunk += "<br/>";
            else
                chunk.push_back(static_cast<unsigned char>(ch) < 0x20 && ch != '\t' && ch != '\n' && ch != '\r' ? '?' : ch);
        }
        impl_->stream << chunk.view();
        body.remove_prefix(count);
    }
    impl_->stream << "</" << name << ">\n";
}

void XmlStreamWriter::comment(loia::StrView text) {
    if (has_error()) [[unlikely]]
        return;
    impl_->put_level();
    impl_->stream << "<!-- " << text << " -->\n";
}
