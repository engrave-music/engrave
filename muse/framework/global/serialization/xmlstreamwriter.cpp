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
#include <loia/utf8.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "global/io/writebudget.h"
#include "global/log.h"
#include "textstream.h"

using namespace std::literals;
using namespace muse;

namespace {
size_t utf8_chunk_size(loia::StrView text) {
    if (text.size() <= 4096) return text.size();
    size_t count = 4096;
    while (count > 4093 && (static_cast<unsigned char>(text[count]) & 0xc0) == 0x80) --count;
    return count;
}
} // namespace

struct XmlStreamWriter::Impl {
    loia::Vec<std::string> stack;
    TextStream stream;
    bool indent = true;

    void put_level() {
        if (!indent) return;
        size_t level = stack.size();
        for (size_t i = 0; i < level * 2; ++i) {
            stream << ' ';
        }
    }
};

XmlStreamWriter::XmlStreamWriter() : impl_(loia::make_box<Impl>()) {}

XmlStreamWriter::XmlStreamWriter(io::IODevice *dev) : impl_(loia::make_box<Impl>()) { impl_->stream.set_device(dev); }

XmlStreamWriter::~XmlStreamWriter() { flush(); }

void XmlStreamWriter::set_indent(bool indent) { impl_->indent = indent; }

bool XmlStreamWriter::indent() const { return impl_->indent; }

void XmlStreamWriter::set_round_trip_doubles(bool round_trip_doubles) { impl_->stream.set_round_trip_doubles(round_trip_doubles); }

bool XmlStreamWriter::round_trip_doubles() const { return impl_->stream.round_trip_doubles(); }

void XmlStreamWriter::set_device(io::IODevice *dev) { impl_->stream.set_device(dev); }

void XmlStreamWriter::flush() { impl_->stream.flush(); }

void XmlStreamWriter::start_document() { impl_->stream << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"; }

void XmlStreamWriter::write_doctype(const String &type) { impl_->stream << "<!DOCTYPE " << type << '>' << '\n'; }

std::string XmlStreamWriter::escape_code_point(const char32_t c) {
    switch (c) {
        case U'<': return "&lt;"s;
        case U'>': return "&gt;"s;
        case U'&': return "&amp;"s;
        case U'\"': return "&quot;"s;
        default:
            // ignore invalid characters in xml 1.0
            if ((c < 0x20 && c != 0x09 && c != 0x0A && c != 0x0D)) {
                return std::string();
            }
            char bytes[4];
            const auto count = loia::utf8::encode(loia::utf8::is_scalar(c) ? c : U'\uFFFD', bytes);
            return std::string(bytes, count);
    }
}

std::string XmlStreamWriter::escape_string(const loia::StrView str, bool compact) {
    // XML escaping can expand one input byte to six output bytes. Account for
    // that temporary before constructing it, and poll inside a large value.
    auto *budget = io::active_write_budget;
    if (budget) {
        const auto max = loia::max_value<std::uint64_t>();
        const auto amount = str.size() > max / 6 ? max : static_cast<std::uint64_t>(str.size()) * 6;
        if (!budget->charge(amount)) throw io::WriteBudgetStop{};
    }
    std::string escaped;
    size_t next_poll = 0;
    for (size_t pos = 0; pos < str.size();) {
        if (pos >= next_poll) {
            if (budget && !budget->poll()) throw io::WriteBudgetStop{};
            next_poll = pos + 4093;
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
    const bool compact = !impl_->indent;
    if (const auto *budget = io::active_write_budget; budget && budget->archive_entry) {
        while (value.size() > 4096) {
            const size_t length = utf8_chunk_size(value);
            impl_->stream << escape_string(value.substr(0, length), compact);
            value.remove_prefix(length);
        }
    }
    impl_->stream << escape_string(value, compact);
}

void XmlStreamWriter::write_value(const Value &v) {
    // loia::Monostate, int, unsigned int, signed long int, unsigned long int, signed long long, unsigned long long,
    // double, const char*, std::string_view, String
    switch (v.index()) {
        case 0: break;
        case 1: impl_->stream << int32_t{loia::get<int>(v)}; break;
        case 2: impl_->stream << uint32_t{loia::get<unsigned int>(v)}; break;
        case 3: impl_->stream << int64_t{loia::get<signed long int>(v)}; break;
        case 4: impl_->stream << uint64_t{loia::get<unsigned long int>(v)}; break;
        case 5: impl_->stream << int64_t{loia::get<signed long long>(v)}; break;
        case 6: impl_->stream << uint64_t{loia::get<unsigned long long>(v)}; break;
        case 7: impl_->stream << loia::get<double>(v); break;
        case 8: write_escaped(loia::get<const char *>(v)); break;
        case 9: write_escaped(loia::get<std::string_view>(v)); break;
        case 10: {
            const auto &value = loia::get<String>(v);
            if (value.size() > 4096) impl_->stream.require_entry_space(value.size());
            write_escaped(value.view());
            break;
        }
        default:
            LOGI() << "index: " << v.index();
            UNREACHABLE;
            break;
    }
}

void XmlStreamWriter::start_element(const std::string_view &name, const Attributes &attrs) {
    IF_ASSERT_FAILED(name.find(' ') == std::string_view::npos) {}

    impl_->put_level();
    impl_->stream << '<' << name;
    for (const Attribute &a : attrs) {
        impl_->stream << ' ' << a.first << '=' << '\"';
        write_value(a.second);
        impl_->stream << '\"';
    }
    impl_->stream << '>' << '\n';
    impl_->stack.emplace_back(name);
}

void XmlStreamWriter::start_element(const String &name, const Attributes &attrs) {
    ByteArray ba = name.to_ascii();
    start_element(AsciiStringView(ba.const_char(), ba.size()), attrs);
}

void XmlStreamWriter::start_element_raw(const String &name) {
    impl_->put_level();
    impl_->stream << '<' << name << '>' << '\n';
    impl_->stack.push_back(name.split(' ')[0].to_std_string());
}

void XmlStreamWriter::end_element() {
    impl_->put_level();
    std::string tag = loia::move(impl_->stack.back());
    impl_->stack.pop_back();
    impl_->stream << "</" << tag << '>' << '\n';
}

// <element attr="value" />
void XmlStreamWriter::element(const std::string_view &name, const Attributes &attrs) {
    IF_ASSERT_FAILED(name.find(' ') == std::string_view::npos) {}

    impl_->put_level();
    impl_->stream << '<' << name;
    for (const Attribute &a : attrs) {
        impl_->stream << ' ' << a.first << '=' << '\"';
        write_value(a.second);
        impl_->stream << '\"';
    }
    impl_->stream << "/>\n";
}

void XmlStreamWriter::element(const std::string_view &name, const Value &body) {
    IF_ASSERT_FAILED(name.find(' ') == std::string_view::npos) {}

    impl_->put_level();
    impl_->stream << '<' << name << '>';
    write_value(body);
    impl_->stream << "</" << name << '>' << '\n';
}

void XmlStreamWriter::element(const std::string_view &name, const Attributes &attrs, const Value &body) {
    IF_ASSERT_FAILED(name.find(' ') == std::string_view::npos) {}

    impl_->put_level();
    impl_->stream << '<' << name;
    for (const Attribute &a : attrs) {
        impl_->stream << ' ' << a.first << '=' << '\"';
        write_value(a.second);
        impl_->stream << '\"';
    }
    impl_->stream << ">";
    write_value(body);
    impl_->stream << "</" << name << '>' << '\n';
}

void XmlStreamWriter::element_raw(const String &name_with_attributes, const Value &body) {
    impl_->put_level();
    if (body.index() == 0) {
        impl_->stream << '<' << name_with_attributes << "/>\n";
    } else {
        String ename(String(name_with_attributes).split(' ')[0]);
        impl_->stream << '<' << name_with_attributes << '>';
        write_value(body);
        impl_->stream << "</" << ename << '>' << '\n';
    }
}

void XmlStreamWriter::element_string_raw(const String &name_with_attributes, const String &body) {
    impl_->put_level();
    if (body.is_empty()) {
        impl_->stream << '<' << name_with_attributes << "/>\n";
    } else {
        String ename(String(name_with_attributes).split(' ')[0]);
        impl_->stream << '<' << name_with_attributes << '>';
        impl_->stream << body;
        impl_->stream << "</" << ename << '>' << '\n';
    }
}

void XmlStreamWriter::element_text_raw(const String &name, loia::StrView body, bool line_breaks) {
    impl_->stream.require_entry_space(body.size());
    impl_->put_level();
    impl_->stream << '<' << name;
    if (body.empty()) {
        impl_->stream << "/>\n";
        return;
    }
    impl_->stream << '>';
    loia::String chunk;
    while (!body.empty()) {
        impl_->stream.require_entry_space(body.size());
        const size_t count = utf8_chunk_size(body);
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

void XmlStreamWriter::comment(const String &text) {
    impl_->put_level();
    impl_->stream << "<!-- " << text << " -->\n";
}
