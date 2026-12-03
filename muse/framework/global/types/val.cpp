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
#include "val.h"

#include <cctype>
#include <string_view>

#include <loia/charconv.h>
#include <loia/limits.h>
#include <loia/utility.h>

#include "log.h"

using namespace muse;

static const std::string val_true("true");
static const std::string val_false("false");

ValMapBox::ValMapBox() : ptr(loia::make_box<ValMap>()) {}

ValMapBox ValMapBox::from_map(const ValMap &map) {
    ValMapBox box;
    **box.ptr = map;
    return box;
}

ValMapBox::ValMapBox(const ValMapBox &other) : ptr(other.ptr ? loia::make_box<ValMap>(**other.ptr) : loia::make_box<ValMap>()) {}

ValMapBox::ValMapBox(ValMapBox &&) noexcept = default;

ValMapBox &ValMapBox::operator=(const ValMapBox &other) {
    if (this != &other) {
        ptr = other.ptr ? loia::make_box<ValMap>(**other.ptr) : loia::make_box<ValMap>();
    }
    return *this;
}

ValMapBox &ValMapBox::operator=(ValMapBox &&) noexcept = default;

ValMapBox::~ValMapBox() = default;

const ValMap &ValMapBox::get() const noexcept {
    static const ValMap empty;
    return ptr ? **ptr : empty;
}

bool ValMapBox::operator==(const ValMapBox &other) const noexcept { return get() == other.get(); }

bool ValMapBox::operator<(const ValMapBox &other) const noexcept { return get() < other.get(); }

Val::Val(bool val) : val_(val), type_(Type::BOOL) {}

Val::Val(int val) : val_(val), type_(Type::INT) {}

Val::Val(int64_t val) : val_(val), type_(Type::INT64) {}

Val::Val(double val) : val_(val), type_(Type::DOUBLE) {}

Val::Val(const std::string &str) : val_(str), type_(Type::STRING) {}

Val::Val(const char *str) : val_(std::string(str)), type_(Type::STRING) {}

Val::Val(const io::PathT &path) : val_(path.to_std_string()), type_(Type::STRING) {}

Val::Val(const ValList &list) : val_(list), type_(Type::LIST) {}

Val::Val(const ValMap &map) : val_(ValMapBox::from_map(map)), type_(Type::MAP) {}

Val::Type Val::value_type() const {
    // loia::Monostate, bool, int, int64_t, double, std::string, ValList, ValMap
    switch (val_.index()) {
        case 0: return Type::UNDEFINED;
        case 1: return Type::BOOL;
        case 2: return Type::INT;
        case 3: return Type::INT64;
        case 4: return Type::DOUBLE;
        case 5: return Type::STRING;
        case 6: return Type::LIST;
        case 7: return Type::MAP;
    }
    return Type::UNDEFINED;
}

void Val::set_type(Type t) { type_ = t; }

Val::Type Val::type() const { return type_; }

bool Val::is_null() const { return val_.index() == 0; }

loia::Optional<bool> Val::do_to_bool() const {
    switch (value_type()) {
        case Type::BOOL: return loia::get<bool>(val_);
        case Type::INT: return muse::is_zero(loia::get<int>(val_)) ? false : true;
        case Type::INT64: return muse::is_zero(loia::get<int64_t>(val_)) ? false : true;
        case Type::DOUBLE: return muse::is_zero(loia::get<double>(val_)) ? false : true;
        case Type::STRING: {
            std::string str = loia::get<std::string>(val_);
            return !str.empty() && str != ::val_false && str != "0" && str != "0.0";
        }
        case Type::LIST: return loia::get<ValList>(val_).size() > 0;
        case Type::MAP: return !loia::get<ValMapBox>(val_).get().empty();
        default: break;
    }
    return loia::nullopt;
}

bool Val::to_bool() const { return do_to_bool().value_or(false); }

loia::Optional<int> Val::do_to_int() const {
    switch (value_type()) {
        case Type::BOOL: return loia::get<bool>(val_) ? 1 : 0;
        case Type::INT: return loia::get<int>(val_);
        case Type::INT64: return static_cast<int>(loia::get<int64_t>(val_));
        case Type::DOUBLE: return static_cast<int>(loia::get<double>(val_));
        case Type::STRING: {
            std::string str = loia::get<std::string>(val_);
            if (str == ::val_true) {
                return 1;
            }
            try {
                return std::stoi(str);
            } catch (const std::exception &e) {
                return loia::nullopt;
            }
        }
        default: break;
    }
    return loia::nullopt;
}

int Val::to_int() const { return do_to_int().value_or(0); }

loia::Optional<int64_t> Val::do_to_int64() const {
    switch (value_type()) {
        case Type::BOOL: return loia::get<bool>(val_) ? 1 : 0;
        case Type::INT: return loia::get<int>(val_);
        case Type::INT64: return loia::get<int64_t>(val_);
        case Type::DOUBLE: return static_cast<int64_t>(loia::get<double>(val_));
        case Type::STRING: {
            std::string str = loia::get<std::string>(val_);
            if (str == ::val_true) {
                return 1LL;
            }
            try {
                return std::stoll(str);
            } catch (const std::exception &e) {
                return loia::nullopt;
            }
        }
        default: break;
    }
    return loia::nullopt;
}

int64_t Val::to_int64() const { return do_to_int64().value_or(0); }

loia::Optional<double> Val::do_to_double() const {
    switch (value_type()) {
        case Type::BOOL: return loia::get<bool>(val_) ? 1.0 : 0.0;
        case Type::INT: return static_cast<double>(loia::get<int>(val_));
        case Type::INT64: return static_cast<double>(loia::get<int64_t>(val_));
        case Type::DOUBLE: return loia::get<double>(val_);
        case Type::STRING: {
            std::string str = loia::get<std::string>(val_);
            if (str == ::val_true) {
                return 1.0;
            }
            try {
                return std::stod(str);
            } catch (const std::exception &e) {
                return loia::nullopt;
            }
        }
        default: break;
    }
    return loia::nullopt;
}

double Val::to_double() const { return do_to_double().value_or(0.0); }

float Val::to_float() const { return static_cast<float>(to_double()); }

static std::string integer_to_string(loia::i64 n) {
    loia::StrBuf out;
    loia::append_chars(out, n);
    return std::string(out.view().data(), out.view().size());
}

static std::string double_to_string(double n, int prec = 6) {
    if (prec < 0) {
        return {};
    }
    loia::StrBuf out;
    loia::append_chars(out, n, loia::FloatFormat::Fixed, prec);
    loia::StrView s = out.view();
    if (s.empty()) {
        return {};
    }

    // remove extra '0'
    if (s.contains('.') && s.back() == '0') {
        while (s.size() > 1 && s.back() == '0') {
            s.remove_suffix(1);
        }
    }
    if (s.size() > 1 && s.back() == '.') {
        s.remove_suffix(1);
    }

    return std::string(s.data(), s.size());
}

loia::Optional<std::string> Val::do_to_string() const {
    switch (value_type()) {
        case Type::BOOL: return to_bool() ? ::val_true : ::val_false;
        case Type::INT: return integer_to_string(loia::get<int>(val_));
        case Type::INT64: return integer_to_string(loia::get<int64_t>(val_));
        case Type::DOUBLE: return double_to_string(loia::get<double>(val_));
        case Type::STRING: return loia::get<std::string>(val_);
        case Type::LIST: {
            std::string str;
            if (!ValJson::to_string(loia::get<ValList>(val_), str)) {
                return loia::nullopt;
            }
            return str;
        }
        case Type::MAP: {
            std::string str;
            if (!ValJson::to_string(loia::get<ValMapBox>(val_).get(), str)) {
                return loia::nullopt;
            }
            return str;
        }
        default: break;
    }
    return loia::nullopt;
}

std::string Val::to_string() const { return do_to_string().value_or(std::string()); }

loia::Optional<io::PathT> Val::do_to_path() const {
    if (value_type() == Type::STRING) {
        return loia::get<std::string>(val_);
    }
    return loia::nullopt;
}

io::PathT Val::to_path() const { return do_to_path().value_or(io::PathT()); }

loia::Optional<ValList> Val::do_to_list() const {
    switch (value_type()) {
        case Type::LIST: return loia::get<ValList>(val_);
        case Type::STRING: {
            ValList list;
            if (!ValJson::from_string(loia::get<std::string>(val_), list)) {
                return loia::nullopt;
            }
            return list;
        }
        default: break;
    }

    return loia::nullopt;
}

ValList Val::to_list() const { return do_to_list().value_or(ValList()); }

loia::Optional<ValMap> Val::do_to_map() const {
    switch (value_type()) {
        case Type::MAP: return loia::get<ValMapBox>(val_).get();
        case Type::STRING: {
            ValMap map;
            if (!ValJson::from_string(loia::get<std::string>(val_), map)) {
                return loia::nullopt;
            }
            return map;
        }
        default: break;
    }
    return loia::nullopt;
}

ValMap Val::to_map() const { return do_to_map().value_or(ValMap()); }

bool Val::operator==(const Val &v) const noexcept {
    if (v.type_ != type_ || val_.index() != v.val_.index()) {
        return false;
    }
    return val_.visit([&](const auto &lhs) noexcept {
        using T = loia::remove_cvref_t<decltype(lhs)>;
        return lhs == loia::get<T>(v.val_);
    });
}

bool Val::operator<(const Val &v) const noexcept {
    if (val_.index() != v.val_.index()) {
        return false;
    }
    return val_.visit([&](const auto &lhs) noexcept {
        using T = loia::remove_cvref_t<decltype(lhs)>;
        return lhs < loia::get<T>(v.val_);
    });
}

static void append_quoted(std::string &out, std::string_view text) {
    static const char *hex = "0123456789abcdef";
    out.push_back('"');
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(hex[c >> 4]);
                    out.push_back(hex[c & 0x0f]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

static bool append_value(std::string &out, const Val &value) {
    const loia::Optional<std::string> text = value.to_type<std::string>();
    if (!text) {
        return false;
    }
    if (value.type() == Val::Type::STRING) {
        append_quoted(out, *text);
        return true;
    }
    out += *text;
    return true;
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static loia::Optional<std::string> unquote(loia::StrView token) {
    if (token.size() < 2 || token.front() != '"') {
        return loia::nullopt;
    }

    std::string result;
    bool escaped = false;
    for (size_t i = 1; i < token.size(); ++i) {
        const char c = token[i];
        if (escaped) {
            switch (c) {
                case '"':
                case '\\':
                case '/': result.push_back(c); break;
                case 'b': result.push_back('\b'); break;
                case 'f': result.push_back('\f'); break;
                case 'n': result.push_back('\n'); break;
                case 'r': result.push_back('\r'); break;
                case 't': result.push_back('\t'); break;
                case 'u': {
                    if (i + 4 >= token.size()) {
                        return loia::nullopt;
                    }
                    int code = 0;
                    for (int h = 0; h < 4; ++h) {
                        const int digit = hex_digit(token[i + 1 + h]);
                        if (digit < 0) {
                            return loia::nullopt;
                        }
                        code = (code << 4) | digit;
                    }
                    if (code >= 0xd800 && code <= 0xdfff) {
                        return loia::nullopt;
                    }
                    if (code < 0x80) {
                        result.push_back(static_cast<char>(code));
                    } else if (code < 0x800) {
                        result.push_back(static_cast<char>(0xc0 | (code >> 6)));
                        result.push_back(static_cast<char>(0x80 | (code & 0x3f)));
                    } else {
                        result.push_back(static_cast<char>(0xe0 | (code >> 12)));
                        result.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
                        result.push_back(static_cast<char>(0x80 | (code & 0x3f)));
                    }
                    i += 4;
                    break;
                }
                default: return loia::nullopt;
            }
            escaped = false;
            continue;
        }
        if (c == '\\') {
            escaped = true;
            continue;
        }
        if (c == '"') {
            if (i != token.size() - 1) {
                return loia::nullopt;
            }
            return result;
        }
        result.push_back(c);
    }
    return loia::nullopt;
}

//! NOTE Quoted text is not structural: commas, colons and brackets inside it are data.
static bool skip_quoted(bool &in_string, bool &escaped, char c) {
    if (in_string) {
        if (escaped) {
            escaped = false;
            return true;
        }
        if (c == '\\') {
            escaped = true;
            return true;
        }
        if (c == '"') {
            in_string = false;
        }
        return true;
    }
    if (c == '"') {
        in_string = true;
        return true;
    }
    return false;
}

bool ValJson::to_string(const ValList &list, std::string &str) {
    std::string out;
    out.push_back('[');
    for (size_t i = 0; i < list.size(); ++i) {
        if (!append_value(out, list.at(i))) {
            return false;
        }
        if (i + 1 < list.size()) {
            out += ", ";
        }
    }
    out.push_back(']');
    str = loia::move(out);
    return true;
}

bool ValJson::to_string(const ValMap &map, std::string &str) {
    std::string out;
    out.push_back('{');
    std::string_view sep;
    for (const auto &item : map) {
        out += sep;
        append_quoted(out, item.first);
        out += ": ";
        if (!append_value(out, item.second)) {
            return false;
        }
        sep = ", ";
    }
    out.push_back('}');
    str = loia::move(out);
    return true;
}

bool ValJson::from_string(const std::string &str, ValList &list) { return parse_list(str, list); }

bool ValJson::from_string(const std::string &str, ValMap &map) { return parse_map(str, map); }

loia::StrView ValJson::trim(loia::StrView str) {
    while (!str.empty() && std::isspace(static_cast<unsigned char>(str.front()))) {
        str.remove_prefix(1);
    }
    while (!str.empty() && std::isspace(static_cast<unsigned char>(str.back()))) {
        str.remove_suffix(1);
    }
    return str;
}

bool ValJson::is_integer_token(loia::StrView str) {
    if (str.empty()) {
        return false;
    }
    size_t i = (str.front() == '-' || str.front() == '+') ? 1 : 0;
    if (i == str.size()) {
        return false;
    }
    for (; i < str.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(str[i]))) {
            return false;
        }
    }
    return true;
}

bool ValJson::is_double_token(loia::StrView str) {
    if (str.empty()) {
        return false;
    }
    size_t i = (str.front() == '-' || str.front() == '+') ? 1 : 0;
    bool has_dot = false;
    bool has_digit = false;
    for (; i < str.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(str[i]);
        if (std::isdigit(c)) {
            has_digit = true;
        } else if (str[i] == '.' && !has_dot) {
            has_dot = true;
        } else {
            return false;
        }
    }
    return has_dot && has_digit;
}

bool ValJson::split_top_level(loia::StrView str, loia::Vec<loia::StrView> &out) {
    out.clear();
    if (str.empty()) {
        return true;
    }

    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    size_t start = 0;
    for (size_t i = 0; i < str.size(); ++i) {
        const char c = str[i];
        if (skip_quoted(in_string, escaped, c)) {
            continue;
        }
        if (c == '[' || c == '{') {
            ++depth;
        } else if (c == ']' || c == '}') {
            if (depth == 0) {
                return false;
            }
            --depth;
        } else if (c == ',' && depth == 0) {
            out.push_back(str.substr(start, i - start));
            start = i + 1;
        }
    }

    if (in_string || escaped || depth != 0) {
        return false;
    }

    out.push_back(str.substr(start));
    return true;
}

loia::Optional<loia::usize> ValJson::top_level_colon(loia::StrView str) {
    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (loia::usize i = 0; i < str.size(); ++i) {
        const char c = str[i];
        if (skip_quoted(in_string, escaped, c)) {
            continue;
        }
        if (c == '[' || c == '{') {
            ++depth;
        } else if (c == ']' || c == '}') {
            if (depth == 0) {
                return loia::nullopt;
            }
            --depth;
        } else if (c == ':' && depth == 0) {
            return i;
        }
    }
    return loia::nullopt;
}

loia::Optional<Val> ValJson::parse_value(loia::StrView token) {
    token = trim(token);
    if (token.empty()) {
        return loia::nullopt;
    }

    if (token.front() == '"') {
        auto text = unquote(token);
        if (!text) {
            return loia::nullopt;
        }
        return Val(*text);
    }

    if (token.front() == '[') {
        ValList list;
        if (!parse_list(token, list)) {
            return loia::nullopt;
        }
        return Val(list);
    }

    if (token.front() == '{') {
        ValMap map;
        if (!parse_map(token, map)) {
            return loia::nullopt;
        }
        return Val(map);
    }

    if (token == ::val_true) {
        return Val(true);
    }
    if (token == ::val_false) {
        return Val(false);
    }

    const std::string text(token.data(), token.size());
    if (is_integer_token(token)) {
        try {
            size_t consumed = 0;
            const long long value = std::stoll(text, &consumed);
            if (consumed != text.size()) {
                return loia::nullopt;
            }
            if (value >= loia::min_value<int>() && value <= loia::max_value<int>()) {
                return Val(static_cast<int>(value));
            }
            return Val(static_cast<int64_t>(value));
        } catch (const std::exception &) {
            return Val(text);
        }
    }

    if (is_double_token(token)) {
        try {
            size_t consumed = 0;
            const double value = std::stod(text, &consumed);
            if (consumed != text.size()) {
                return loia::nullopt;
            }
            return Val(value);
        } catch (const std::exception &) {
            return Val(text);
        }
    }

    return Val(text);
}

bool ValJson::parse_list(loia::StrView str, ValList &list) {
    str = trim(str);
    if (str.size() < 2 || str.front() != '[' || str.back() != ']') {
        return false;
    }

    loia::Vec<loia::StrView> parts;
    if (!split_top_level(trim(str.substr(1, str.size() - 2)), parts)) {
        return false;
    }

    ValList result;
    result.reserve(parts.size());
    for (const loia::StrView part : parts) {
        auto value = parse_value(part);
        if (!value) {
            return false;
        }
        result.push_back(*value);
    }

    list = loia::move(result);
    return true;
}

bool ValJson::parse_map(loia::StrView str, ValMap &map) {
    str = trim(str);
    if (str.size() < 2 || str.front() != '{' || str.back() != '}') {
        return false;
    }

    loia::Vec<loia::StrView> parts;
    if (!split_top_level(trim(str.substr(1, str.size() - 2)), parts)) {
        return false;
    }

    ValMap result;
    for (const loia::StrView part : parts) {
        const loia::StrView entry = trim(part);
        const auto colon = top_level_colon(entry);
        if (!colon) {
            return false;
        }

        const loia::StrView raw_key = trim(entry.substr(0, *colon));
        if (raw_key.empty()) {
            return false;
        }
        std::string key;
        if (raw_key.front() == '"') {
            auto parsed_key = unquote(raw_key);
            if (!parsed_key) {
                return false;
            }
            key = loia::move(*parsed_key);
        } else {
            key.assign(raw_key.data(), raw_key.size());
        }

        auto value = parse_value(entry.substr(*colon + 1));
        if (!value) {
            return false;
        }
        result[loia::move(key)] = *value;
    }

    map = loia::move(result);
    return true;
}
