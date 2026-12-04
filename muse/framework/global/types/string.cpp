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
#include "string.h"

#include <loia/array.h>
#include <loia/utf8.h>
#include <loia/utility.h>

#include "log.h"
#include "text_ops.h"

using namespace muse;

char Char::to_ascii(char32_t c, bool *ok) noexcept { return text_ops::to_ascii_char(c, ok); }

bool Char::is_letter(char32_t c) noexcept { return text_ops::is_unicode_letter(c); }

bool Char::is_space(char32_t c) noexcept { return text_ops::is_unicode_space(c); }

bool Char::is_digit(char32_t c) noexcept { return text_ops::is_unicode_digit(c); }

int Char::digit_value() const noexcept { return text_ops::digit_value(ch_); }

bool Char::is_punct(char32_t ch) noexcept { return text_ops::is_unicode_punct(ch); }

char32_t Char::to_lower(char32_t ch) noexcept { return text_ops::to_lower_char(ch); }

char32_t Char::to_upper(char32_t ch) noexcept { return text_ops::to_upper_char(ch); }

UtfCodec::Encoding UtfCodec::xml_encoding(loia::StrView data) noexcept {
    switch (text_ops::xml_encoding(data)) {
        case text_ops::XmlEncoding::UTF_8: return Encoding::UTF_8;
        case text_ops::XmlEncoding::UTF_16LE: return Encoding::UTF_16LE;
        case text_ops::XmlEncoding::UTF_16BE: return Encoding::UTF_16BE;
        case text_ops::XmlEncoding::UNKNOWN: break;
    }
    return Encoding::UNKNOWN;
}

loia::String UtfCodec::utf16le_to_utf8(loia::StrView data) noexcept { return text_ops::utf16le_to_utf8(data); }

loia::String UtfCodec::utf16be_to_utf8(loia::StrView data) noexcept { return text_ops::utf16be_to_utf8(data); }

bool UtfCodec::is_valid_utf8(loia::StrView src) { return text_ops::is_valid_utf8(src); }

bool String::is_equal_ignore_case(const String &s) const noexcept { return text_ops::equals_ignore_case(view(), s.view()); }

String &String::append(Char ch) {
    text_ops::append_char(data_, ch.unicode());
    return *this;
}

String &String::append(loia::StrView s) {
    data_.append(s);
    return *this;
}

String &String::prepend(Char ch) {
    text_ops::prepend_char(data_, ch.unicode());
    return *this;
}

String &String::prepend(loia::StrView s) {
    text_ops::prepend(data_, s);
    return *this;
}

String String::from_utf8(const char *str) { return String(text_ops::from_utf8(str)); }

String String::from_utf8(loia::StrView str) { return String(text_ops::from_utf8(str)); }

String String::from_utf8(loia::Span<const loia::u8> data) { return String(text_ops::from_utf8(data)); }

loia::Vec<loia::u8> String::to_utf8() const { return text_ops::to_utf8_bytes(view()); }

String String::from_ascii(const char *str, size_t size) { return String(text_ops::from_ascii(str, size)); }

String String::from_ascii(loia::StrView bytes) { return String(text_ops::from_ascii(bytes)); }

loia::Vec<loia::u8> String::to_ascii(bool *ok) const { return text_ops::to_ascii_bytes(view(), ok); }

String String::from_std_string(const std::string &str) { return String(loia::StrView(str)); }

std::string String::to_std_string() const { return std::string(data(), size()); }

loia::String String::to_loia_string() const { return data_; }

std::u16string String::to_std_u16_string() const {
    const auto u16 = text_ops::to_u16_vec(view());
    return std::u16string(u16.data(), u16.size());
}

String String::from_ucs4(const char32_t *str, size_t size) { return String(text_ops::from_ucs4(str, size)); }

String String::from_ucs4(char32_t chr) { return String(text_ops::from_ucs4(chr)); }

std::u32string String::to_std_u32_string() const {
    const auto u32 = text_ops::to_u32_vec(view());
    return std::u32string(u32.data(), u32.size());
}

size_t String::size() const noexcept { return data_.size(); }

bool String::empty() const noexcept { return data_.empty(); }

void String::clear() noexcept { data_.clear(); }

Char String::at(size_t i) const {
    IF_ASSERT_FAILED(i < size()) { return {}; }
    return Char(static_cast<unsigned char>(data_[i]));
}

CodePointStep String::decode_at(size_t offset) const noexcept { return text_ops::decode_at(view(), offset); }

CodePointStep String::decode_before(size_t end_offset) const noexcept { return text_ops::decode_before(view(), end_offset); }

Char String::first_codepoint() const noexcept { return Char(text_ops::first_codepoint(view())); }

size_t String::codepoint_count() const noexcept { return text_ops::codepoint_count(view()); }

size_t String::codepoint_count(size_t offset, size_t len) const noexcept { return text_ops::codepoint_count(view(), offset, len); }

size_t String::offset_for_codepoint(size_t cp_index) const noexcept { return text_ops::offset_for_codepoint(view(), cp_index); }

bool String::contains(const Char &ch) const { return text_ops::contains_char(view(), ch.unicode()); }

bool String::contains(const String &str, CaseSensitivity cs) const {
    return cs == CASE_SENSITIVE ? view().contains(str.view()) : text_ops::contains_ignore_case(view(), str.view());
}

int String::count(const Char &ch) const { return text_ops::count(view(), ch.unicode()); }

int String::count(const String &str) const { return text_ops::count(view(), str.view()); }

size_t String::index_of(const Char &ch, size_t from) const { return text_ops::find_char(view(), ch.unicode(), from).value_or(muse::nidx); }

size_t String::index_of(const String &str, size_t from) const { return view().find(str.view(), from).value_or(muse::nidx); }

size_t String::index_of(const char *str, size_t from) const { return view().find(str, from).value_or(muse::nidx); }

size_t String::last_index_of(const Char &ch, size_t from) const {
    return text_ops::rfind_char(view(), ch.unicode(), from).value_or(muse::nidx);
}

bool String::starts_with(const String &str, CaseSensitivity cs) const {
    return cs == CASE_SENSITIVE ? view().starts_with(str.view()) : text_ops::starts_with_ignore_case(view(), str.view());
}

bool String::starts_with(Char ch, CaseSensitivity cs) const {
    return text_ops::starts_with_char(view(), ch.unicode(), cs == CASE_INSENSITIVE);
}

bool String::ends_with(const String &str, CaseSensitivity cs) const {
    return cs == CASE_SENSITIVE ? view().ends_with(str.view()) : text_ops::ends_with_ignore_case(view(), str.view());
}

bool String::ends_with(Char ch, CaseSensitivity cs) const { return text_ops::ends_with_char(view(), ch.unicode(), cs == CASE_INSENSITIVE); }

loia::Vec<String> String::split(const Char &ch, SplitBehavior behavior) const {
    const auto parts = text_ops::split(view(), ch.unicode(), behavior == SKIP_EMPTY_PARTS);
    loia::Vec<String> out;
    out.reserve(parts.size());
    for (const loia::StrView part : parts) {
        out.emplace_back(part);
    }
    return out;
}

loia::Vec<String> String::split(const String &str, SplitBehavior behavior) const {
    const auto parts = text_ops::split(view(), str.view(), behavior == SKIP_EMPTY_PARTS);
    loia::Vec<String> out;
    out.reserve(parts.size());
    for (const loia::StrView part : parts) {
        out.emplace_back(part);
    }
    return out;
}

String &String::replace(const String &before, const String &after) {
    text_ops::replace_in_place(data_, before.view(), after.view());
    return *this;
}

String &String::replace(Char before, Char after) {
    text_ops::replace_char(data_, before.unicode(), after.unicode());
    return *this;
}

String &String::insert(size_t position, const String &str) {
    text_ops::insert_at(data_, position, str.view());
    return *this;
}

String &String::remove(const Char &ch) {
    text_ops::remove_first_char(data_, ch.unicode());
    return *this;
}

String &String::remove(size_t position, size_t n) {
    text_ops::remove_range(data_, position, n);
    return *this;
}

void String::chop(size_t n) { text_ops::chop(data_, n); }

void String::truncate(size_t position) { text_ops::truncate(data_, position); }

void String::do_args(loia::String &out, loia::Span<const loia::StrView> args) const { out = text_ops::do_args(view(), args); }

String String::arg(const String &val) const {
    const loia::Array<loia::StrView, 1> args{val.view()};
    return String(text_ops::do_args(view(), args));
}

String String::arg(const String &val1, const String &val2) const {
    const loia::Array<loia::StrView, 2> args{val1.view(), val2.view()};
    return String(text_ops::do_args(view(), args));
}

String String::arg(const String &val1, const String &val2, const String &val3) const {
    const loia::Array<loia::StrView, 3> args{val1.view(), val2.view(), val3.view()};
    return String(text_ops::do_args(view(), args));
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4) const {
    const loia::Array<loia::StrView, 4> args{val1.view(), val2.view(), val3.view(), val4.view()};
    return String(text_ops::do_args(view(), args));
}

String String::arg(const String &val1, const String &val2, const String &val3, const String &val4, const String &val5) const {
    const loia::Array<loia::StrView, 5> args{val1.view(), val2.view(), val3.view(), val4.view(), val5.view()};
    return String(text_ops::do_args(view(), args));
}

String String::mid(size_t pos, size_t count) const { return String(text_ops::mid(view(), pos, count)); }

String String::left(size_t n) const { return String(text_ops::left(view(), n)); }

String String::right(size_t n) const { return String(text_ops::right(view(), n)); }

String String::trimmed() const { return String(text_ops::trim_unicode(view())); }

String String::to_xml_escaped(Char ch) { return String(text_ops::xml_escape(ch.unicode())); }

String String::to_xml_escaped(const String &s) { return String(text_ops::xml_escape(s.view())); }

String String::to_xml_escaped() const { return String(text_ops::xml_escape(view())); }

String String::decode_xml_entities(const String &input_src) { return String(text_ops::decode_xml_entities(input_src.view())); }

String String::to_lower() const { return String(text_ops::to_lower(view())); }

String String::to_upper() const { return String(text_ops::to_upper(view())); }

int String::to_int(bool *ok, int base) const { return text_ops::to_int(view(), ok, base); }

unsigned int String::to_u_int(bool *ok, int base) const { return text_ops::to_u_int(view(), ok, base); }

String String::number(int n, int base) { return String(text_ops::number(n, base)); }

String String::number(int64_t n) { return String(text_ops::number(n)); }

String String::number(size_t n) { return String(text_ops::number(n)); }

String String::number(double n, int prec) { return String(text_ops::number(n, prec)); }

float String::to_float(bool *ok) const { return text_ops::to_float(view(), ok); }

double String::to_double(bool *ok) const { return text_ops::to_double(view(), ok); }

String muse::join_strings(loia::Span<const String> list, loia::StrView sep) {
    String res;
    if (list.empty()) {
        return res;
    }
    size_t total = sep.size() * (list.size() - 1);
    for (const String &s : list) {
        total += s.size();
    }
    res.reserve(total);
    for (size_t i = 0; i < list.size(); ++i) {
        if (i != 0) {
            res += sep;
        }
        res += list[i];
    }
    return res;
}

int muse::to_int(loia::StrView sv, bool *ok, int base) { return text_ops::to_int(sv, ok, base); }

unsigned int muse::to_u_int(loia::StrView sv, bool *ok, int base) { return text_ops::to_u_int(sv, ok, base); }

double muse::to_double(loia::StrView sv, bool *ok) { return text_ops::to_double(sv, ok); }
