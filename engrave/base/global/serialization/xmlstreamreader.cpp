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

module;

#include "engrave/base/macros/global.h"

module engrave.base;

import loia;
import loia.xml;

using namespace engrave::base;
using namespace engrave::base::io;

struct XmlStreamReader::Xml {
    loia::Optional<loia::Arc<loia::XmlDocument>> doc;
    loia::XmlNode node{};
    loia::XmlError result{};
    loia::String custom_err;
};

XmlStreamReader::XmlStreamReader() : xml_(loia::make_box<Xml>()) {}

XmlStreamReader::XmlStreamReader(IODevice *device) : xml_(loia::make_box<Xml>()) {
    // Memory-backed devices already expose a stable synchronous input view.
    // loia.xml copies it before returning; do not copy a Buffer's entire payload.
    if (device->is_readable()) {
        if (const loia::u8 *bytes = device->read_data()) {
            const loia::usize end = device->size();
            set_data(loia::StrView(reinterpret_cast<const char *>(bytes + device->pos()), end - device->pos()));
            device->seek(end);
            return;
        }
    }
    loia::Vec<loia::u8> data = device->read_all();
    set_data(data);
}

XmlStreamReader::XmlStreamReader(loia::Span<const loia::u8> data) : xml_(loia::make_box<Xml>()) { set_data(data); }

XmlStreamReader::XmlStreamReader(loia::StrView data) : XmlStreamReader() { set_data(data); }

XmlStreamReader::~XmlStreamReader() = default;

void XmlStreamReader::set_data(loia::Span<const loia::u8> data) {
    set_data(loia::StrView(reinterpret_cast<const char *>(data.data()), data.size()));
}

void XmlStreamReader::set_data(loia::StrView input_data) {

    xml_->doc.reset();
    entities_.clear();
    xml_->node = loia::XmlNode();
    xml_->custom_err.clear();
    token_ = TokenType::INVALID;

    if (input_data.size() < 4) {
        xml_->result = loia::XmlError{};
        xml_->result.status = loia::XmlParseStatus::NoDocumentElement;
        xml_->custom_err = loia::String("empty document");
        LOGE() << xml_->custom_err;
        return;
    }

    text_ops::XmlEncoding enc = text_ops::xml_encoding(input_data);
    if (enc == text_ops::XmlEncoding::UNKNOWN) {
        xml_->result = loia::XmlError{};
        xml_->result.status = loia::XmlParseStatus::InternalError;
        xml_->custom_err = loia::String("unknown encoding");
        LOGE() << xml_->custom_err;
        return;
    }

    loia::String converted;
    loia::StrView data = input_data;
    if (enc == text_ops::XmlEncoding::UTF_16LE || enc == text_ops::XmlEncoding::UTF_16BE) {
        converted = enc == text_ops::XmlEncoding::UTF_16LE ? text_ops::utf16le_to_utf8(input_data) : text_ops::utf16be_to_utf8(input_data);
        data = converted.view();
    } else if (!loia::utf8::is_valid(input_data)) {
        converted = loia::utf8::replace_invalid(input_data);
        data = converted.view();
    }

    // Explicit flags to surface declaration/doctype/comments as nodes
    const loia::u32 flags =
        loia::xml_parse::default_flags | loia::xml_parse::declaration | loia::xml_parse::doctype | loia::xml_parse::comments;
    xml_->doc = loia::make_arc<loia::XmlDocument>();
    const auto parsed =
        (*xml_->doc)->load(data, flags, enc == text_ops::XmlEncoding::UTF_8 ? loia::XmlEncoding::Auto : loia::XmlEncoding::Utf8);

    if (parsed) {
        xml_->result = loia::XmlError{loia::XmlParseStatus::Ok, 0, *parsed};
        token_ = TokenType::NO_TOKEN;
    } else {
        xml_->result = parsed.error();
        LOGE() << text_ops::from_utf8(xml_->result.message());
    }
}

void XmlStreamReader::share_document(const XmlStreamReader &parsed) {
    xml_->doc = parsed.xml_->doc;
    entities_.clear();
    xml_->node = loia::XmlNode();
    xml_->result = parsed.xml_->result;
    if (xml_->result.status == loia::XmlParseStatus::Ok)
        xml_->custom_err.clear();
    else
        xml_->custom_err = parsed.xml_->custom_err;
    token_ = xml_->result.status == loia::XmlParseStatus::Ok ? TokenType::NO_TOKEN : TokenType::INVALID;
}

bool XmlStreamReader::read_next_start_element() {
    while (read_next() != INVALID) {
        if (is_end_element()) {
            return false;
        } else if (is_start_element()) {
            return true;
        }
    }
    return false;
}

bool XmlStreamReader::at_end() const { return token_ == TokenType::END_DOCUMENT || token_ == TokenType::INVALID; }

static XmlStreamReader::TokenType resolve_token(loia::XmlNode n, bool is_start_element) {
    switch (n.type()) {
        case loia::XmlNodeType::Element:
            return is_start_element ? XmlStreamReader::TokenType::START_ELEMENT : XmlStreamReader::TokenType::END_ELEMENT;

        case loia::XmlNodeType::Pcdata:
        case loia::XmlNodeType::Cdata: return XmlStreamReader::TokenType::CHARACTERS;

        case loia::XmlNodeType::Comment: return XmlStreamReader::TokenType::COMMENT;

        case loia::XmlNodeType::Declaration: // <?xml ... ?>
            return XmlStreamReader::TokenType::START_DOCUMENT;

        case loia::XmlNodeType::Document: // the document node
            return XmlStreamReader::TokenType::END_DOCUMENT;

        case loia::XmlNodeType::Doctype: // <!DOCTYPE ...>
            return XmlStreamReader::TokenType::DTD;

        default: // includes Pi, Null, etc.
            return XmlStreamReader::TokenType::UNKNOWN;
    }
}

static loia::Pair<loia::XmlNode, XmlStreamReader::TokenType> resolve_node(loia::XmlNode current_node,
                                                                          XmlStreamReader::TokenType current_token) {
    if (current_token == XmlStreamReader::TokenType::START_ELEMENT) {
        loia::XmlNode child = current_node.first_child();
        if (child) {
            return {child, resolve_token(child, /*isStartElement=*/true)};
        }

        loia::XmlNode sibling = current_node.next_sibling();
        if (!sibling || sibling.type() == loia::XmlNodeType::Element || sibling.type() == loia::XmlNodeType::Pcdata ||
            sibling.type() == loia::XmlNodeType::Cdata || sibling.type() == loia::XmlNodeType::Comment) {
            // Mirror tiny: close the element before stepping to "content" siblings
            return {current_node, XmlStreamReader::TokenType::END_ELEMENT};
        }
        // else: fall through to handle non-content siblings (doctype, declaration, etc.)
    }

    loia::XmlNode sibling = current_node.next_sibling();
    if (sibling) {
        return {sibling, resolve_token(sibling, /*isStartElement=*/true)};
    }

    loia::XmlNode parent = current_node.parent();
    if (parent) {
        return {parent, resolve_token(parent, /*isStartElement=*/false)};
    }

    return {loia::XmlNode(), XmlStreamReader::TokenType::END_DOCUMENT};
}

XmlStreamReader::TokenType XmlStreamReader::read_next() {
    if (token_ == TokenType::INVALID) {
        return token_;
    }

    if (xml_->result.status != loia::XmlParseStatus::Ok || token_ == TokenType::END_DOCUMENT) {
        xml_->node = loia::XmlNode();
        token_ = TokenType::INVALID;
        return token_;
    }

    if (!xml_->node) {
        xml_->node = xml_->doc ? (*xml_->doc)->first_child() : loia::XmlNode{};
        if (!xml_->node) {
            // Empty doc — treat as end
            token_ = TokenType::END_DOCUMENT;
            return token_;
        }
        token_ = (xml_->node.type() == loia::XmlNodeType::Declaration) ? TokenType::START_DOCUMENT :
                                                                         resolve_token(xml_->node, /*isStartElement=*/true);
        return token_;
    }

    loia::Pair<loia::XmlNode, XmlStreamReader::TokenType> p = resolve_node(xml_->node, token_);

    xml_->node = p.first;
    token_ = p.second;

    if (token_ == TokenType::DTD) {
        try_parse_entity(xml_.get());
    }

    return token_;
}

void XmlStreamReader::try_parse_entity(Xml *xml) {
    const char *node_value = xml->node.value_cstr();

    if (!node_value || *node_value == '\0') {
        return;
    }

    const loia::StrView dtd(node_value);
    const char *scan_pos = node_value;
    while (true) {
        const auto pos = dtd.find("ENTITY", static_cast<loia::usize>(scan_pos - node_value));
        if (!pos) {
            break;
        }
        const char *entity_pos = node_value + *pos;

        const char *cur = entity_pos + 6; // after "ENTITY"

        // Skip whitespace
        while (*cur == ' ' || *cur == '\t' || *cur == '\r' || *cur == '\n') {
            ++cur;
        }

        // Optional leading '%' (parameter entity)
        if (*cur == '%') {
            ++cur;
            while (*cur == ' ' || *cur == '\t' || *cur == '\r' || *cur == '\n') {
                ++cur;
            }
        }

        // Name token: up to whitespace / quote / '>'
        const char *name_begin = cur;
        while (*cur && *cur != ' ' && *cur != '\t' && *cur != '\r' && *cur != '\n' && *cur != '"' && *cur != '\'' && *cur != '>') {
            ++cur;
        }
        const char *name_end = cur;

        // Handle a leading '%' glued to the name (parameter entity without a space)
        if (name_begin < name_end && *name_begin == '%') {
            ++name_begin;
            while (name_begin < name_end && (*name_begin == ' ' || *name_begin == '\t' || *name_begin == '\r' || *name_begin == '\n')) {
                ++name_begin;
            }
        }

        // Find first quote (either ' or ")
        while (*cur && *cur != '"' && *cur != '\'') {
            ++cur;
        }
        if (*cur != '"' && *cur != '\'') {
            scan_pos = entity_pos + 6;
            continue;
        }

        // Capture quoted value
        const char quote_char = *cur++;
        const char *value_begin = cur;
        while (*cur && *cur != quote_char) {
            ++cur;
        }
        if (*cur != quote_char) {
            scan_pos = entity_pos + 6;
            continue;
        }
        const char *value_end = cur;
        ++cur; // past closing quote

        // Build name/value:
        // - DO NOT remove "SYSTEM"/"PUBLIC" from the name
        // - Trim whitespace
        loia::String name(text_ops::trim_unicode(text_ops::from_utf8(loia::StrView(name_begin, name_end - name_begin))));

        loia::String value = text_ops::from_utf8(loia::StrView(value_begin, value_end - value_begin));

        if (!name.empty()) {
            entities_['&' + name + ';'] = value;
        } else {
            LOGW() << "Ignoring malformed ENTITY: " << node_value;
        }

        scan_pos = cur; // continue scanning for more ENTITY decls
    }
}

// emulate tinyxml2::XMLNode::Value
loia::String XmlStreamReader::node_value(const Xml *xml) const {
    const loia::XmlNode n = xml->node;

    loia::StrView raw;
    switch (n.type()) {
        case loia::XmlNodeType::Element:
        case loia::XmlNodeType::Pi:
        case loia::XmlNodeType::Declaration:
        case loia::XmlNodeType::Doctype:
        case loia::XmlNodeType::Document: // usually empty
            raw = n.name();
            break;

        case loia::XmlNodeType::Pcdata:
        case loia::XmlNodeType::Cdata:
        case loia::XmlNodeType::Comment: raw = n.value(); break;

        default: break;
    }

    loia::String str = text_ops::from_utf8(raw);
    if (!entities_.empty()) {
        for (const auto &p : entities_) {
            text_ops::replace_in_place(str, p.first, p.second);
        }
    }
    return str;
}

XmlStreamReader::TokenType XmlStreamReader::token_type() const { return token_; }

loia::StrView XmlStreamReader::token_string() const {
    switch (token_) {
        case TokenType::NO_TOKEN: return "NoToken";
        case TokenType::INVALID: return "Invalid";
        case TokenType::START_DOCUMENT: return "StartDocument";
        case TokenType::END_DOCUMENT: return "EndDocument";
        case TokenType::START_ELEMENT: return "StartElement";
        case TokenType::END_ELEMENT: return "EndElement";
        case TokenType::CHARACTERS: return "Characters";
        case TokenType::COMMENT: return "Comment";
        case TokenType::DTD: return "DTD";
        case TokenType::UNKNOWN: return "Unknown";
    }
    return {};
}

bool XmlStreamReader::is_whitespace() const { return false; }

void XmlStreamReader::skip_current_element() {
    int depth = 1;
    while (depth && read_next() != INVALID) {
        if (is_end_element()) {
            --depth;
        } else if (is_start_element()) {
            ++depth;
        }
    }
}

loia::StrView XmlStreamReader::name() const {
    return (xml_->node && xml_->node.type() == loia::XmlNodeType::Element) ? xml_->node.name() : loia::StrView();
}

bool XmlStreamReader::has_attribute(loia::StrView name) const {
    if (token_ != TokenType::START_ELEMENT) {
        return false;
    }

    if (!xml_->node || xml_->node.type() != loia::XmlNodeType::Element) {
        return false;
    }

    return static_cast<bool>(xml_->node.attribute(name));
}

loia::String XmlStreamReader::attribute(loia::StrView name) const {
    if (token_ != TokenType::START_ELEMENT) {
        return {};
    }

    if (!xml_->node || xml_->node.type() != loia::XmlNodeType::Element) {
        return {};
    }

    const loia::XmlAttribute attr = xml_->node.attribute(name);
    if (!attr) {
        return {};
    }

    return text_ops::from_utf8(attr.value());
}

loia::String XmlStreamReader::attribute(loia::StrView name, const loia::String &def) const {
    return has_attribute(name) ? attribute(name) : def;
}

loia::StrView XmlStreamReader::ascii_attribute(loia::StrView name) const {
    if (token_ != TokenType::START_ELEMENT) {
        return {};
    }

    if (!xml_->node || xml_->node.type() != loia::XmlNodeType::Element) {
        return {};
    }

    const loia::XmlAttribute attr = xml_->node.attribute(name);
    return attr ? attr.value() : loia::StrView();
}

loia::StrView XmlStreamReader::ascii_attribute(loia::StrView name, loia::StrView def) const {
    return has_attribute(name) ? ascii_attribute(name) : def;
}

int XmlStreamReader::int_attribute(loia::StrView name) const { return text_ops::to_int(ascii_attribute(name)); }

int XmlStreamReader::int_attribute(loia::StrView name, int def) const { return has_attribute(name) ? int_attribute(name) : def; }

double XmlStreamReader::double_attribute(loia::StrView name) const { return text_ops::to_double(ascii_attribute(name)); }

double XmlStreamReader::double_attribute(loia::StrView name, double def) const {
    return has_attribute(name) ? double_attribute(name) : def;
}

loia::Vec<XmlStreamReader::Attribute> XmlStreamReader::attributes() const {
    loia::Vec<Attribute> attrs;
    if (token_ != TokenType::START_ELEMENT) {
        return attrs;
    }

    if (!xml_->node || xml_->node.type() != loia::XmlNodeType::Element) {
        return attrs;
    }

    for (loia::XmlAttribute xa = xml_->node.first_attribute(); xa; xa = xa.next_attribute()) {
        Attribute a;
        a.name = xa.name();
        a.value = text_ops::from_utf8(xa.value());
        attrs.push_back(loia::move(a));
    }

    return attrs;
}

bool XmlStreamReader::no_children() const { return xml_->node ? !xml_->node.first_child() && !xml_->node.last_child() : false; }

loia::String XmlStreamReader::read_body() const {
    if (!xml_->node) {
        return {};
    }

    loia::StrBuf out;
    loia::XmlStrBufWriter writer(out);

    for (loia::XmlNode child = xml_->node.first_child(); child; child = child.next_sibling()) {
        if (child.type() == loia::XmlNodeType::Element) {
            // Match tinyxml2::XMLPrinter default (no indentation/line breaks)
            child.print(writer, "", loia::xml_format::raw);
        }
    }

    return out.take();
}

loia::String XmlStreamReader::text() const {
    if (xml_->node) {
        loia::XmlNodeType t = xml_->node.type();
        if (t == loia::XmlNodeType::Pcdata || t == loia::XmlNodeType::Cdata || t == loia::XmlNodeType::Comment) {
            return node_value(xml_.get());
        }
    }
    return {};
}

loia::StrView XmlStreamReader::ascii_text() const {
    if (xml_->node) {
        loia::XmlNodeType t = xml_->node.type();
        if (t == loia::XmlNodeType::Pcdata || t == loia::XmlNodeType::Cdata || t == loia::XmlNodeType::Comment) {
            return xml_->node.value();
        }
    }
    return {};
}

loia::String XmlStreamReader::read_text() {
    if (is_start_element()) {
        loia::String result;
        while (1) {
            switch (read_next()) {
                case CHARACTERS: result = node_value(xml_.get()); break;
                case END_ELEMENT: return result;
                case COMMENT: break;
                case START_ELEMENT: break;
                default: break;
            }
        }
    }
    return {};
}

loia::StrView XmlStreamReader::read_ascii_text() {
    if (is_start_element()) {
        loia::StrView result;
        while (1) {
            switch (read_next()) {
                case CHARACTERS: result = loia::StrView(xml_->node.value()); break;
                case END_ELEMENT: return result;
                case COMMENT: break;
                case START_ELEMENT: break;
                default: break;
            }
        }
    }
    return {};
}

int XmlStreamReader::read_int(bool *ok, int base) {
    loia::StrView s = read_ascii_text();
    return text_ops::to_int(s, ok, base);
}

double XmlStreamReader::read_double(bool *ok) {
    loia::StrView s = read_ascii_text();
    return text_ops::to_double(s, ok);
}

loia::i64 XmlStreamReader::byte_offset() const {
    if (!xml_->node) {
        return 0;
    }

    // Use byte offset from start of document as a temporary proxy for line number
    return static_cast<loia::i64>(xml_->node.offset_debug());
}

XmlStreamReader::Error XmlStreamReader::error() const {
    if (!xml_->custom_err.empty()) {
        return CUSTOM_ERROR;
    }

    if (xml_->result.status == loia::XmlParseStatus::Ok) {
        return NO_ERROR;
    }

    return NOT_WELL_FORMED_ERROR;
}

bool XmlStreamReader::is_error() const { return error() != NO_ERROR; }

loia::String XmlStreamReader::error_string() const {
    if (!xml_->custom_err.empty()) {
        return xml_->custom_err;
    }
    return text_ops::from_utf8(xml_->result.message());
}

void XmlStreamReader::raise_error(const loia::String &message) { xml_->custom_err = message; }

namespace {

bool valid_xml_entity(loia::StrView text, loia::usize amp) noexcept {
    const auto semi = text.find(';', amp + 1);
    if (!semi || *semi == amp + 1) return false;
    const loia::StrView ref = text.substr(amp + 1, *semi - amp - 1);
    if (ref == "amp" || ref == "lt" || ref == "gt" || ref == "quot" || ref == "apos") return true;
    if (ref.size() >= 2 && ref[0] == '#') {
        const bool hex = ref[1] == 'x' || ref[1] == 'X';
        const loia::usize start = hex ? 2 : 1;
        if (start == ref.size()) return false;
        loia::u32 cp = 0;
        for (loia::usize i = start; i < ref.size(); ++i) {
            const char c = ref[i];
            loia::u32 digit = 0;
            if (c >= '0' && c <= '9')
                digit = static_cast<loia::u32>(c - '0');
            else if (hex && c >= 'a' && c <= 'f')
                digit = static_cast<loia::u32>(10 + (c - 'a'));
            else if (hex && c >= 'A' && c <= 'F')
                digit = static_cast<loia::u32>(10 + (c - 'A'));
            else
                return false;
            cp = cp * (hex ? 16u : 10u) + digit;
            if (cp > 0x10FFFFu) return false;
        }
        if (cp == 0 || (cp < 0x20u && cp != 0x09u && cp != 0x0Au && cp != 0x0Du)) return false;
        if (cp >= 0xD800u && cp <= 0xDFFFu) return false;
        return true;
    }
    return false;
}

} // namespace

bool engrave::base::is_valid_xml_fragment(loia::StrView fragment, loia::FnRef<bool()> poll) {
    if (fragment.find("]]>").has_value()) return false;
    // loia.xml (pugixml core) accepts bare '&' under parse_default; validate entity syntax explicitly.
    for (loia::usize i = 0; i < fragment.size(); ++i) {
        if (fragment[i] == '&' && !valid_xml_entity(fragment, i)) return false;
    }
    loia::String wrapped;
    wrapped.reserve(fragment.size() + 7);
    wrapped.append("<n>");
    wrapped.append(fragment);
    wrapped.append("</n>");
    XmlStreamReader reader(wrapped.view());
    if (reader.is_error()) return false;
    if (reader.read_next() != XmlStreamReader::START_ELEMENT || reader.name() != "n") return false;
    int depth = 1;
    while (depth > 0) {
        if (!poll()) return false;
        const auto tok = reader.read_next();
        if (reader.is_error()) return false;
        switch (tok) {
            case XmlStreamReader::START_ELEMENT: ++depth; break;
            case XmlStreamReader::END_ELEMENT: --depth; break;
            case XmlStreamReader::CHARACTERS:
            case XmlStreamReader::COMMENT: break;
            default: return false;
        }
    }
    return reader.read_next() == XmlStreamReader::END_DOCUMENT && !reader.is_error();
}

bool engrave::base::is_valid_xml_fragment(loia::StrView fragment) {
    return is_valid_xml_fragment(fragment, []() noexcept { return true; });
}
