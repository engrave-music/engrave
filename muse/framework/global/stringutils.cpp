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
#include "stringutils.h"

#include <cctype>

#include <base/algo.h>
#include <base/vec.h>

bool muse::strings::replace(std::string &str, const std::string &from, const std::string &to) {
    size_t start_pos = str.find(from);
    if (start_pos == std::string::npos) {
        return false;
    }
    str.replace(start_pos, from.length(), to);
    return true;
}

namespace {
void split_simple(const std::string &str, std::vector<std::string> &out, const std::string &delim) {
    if (delim.empty()) {
        out.push_back(str);
        return;
    }

    std::size_t current, previous = 0;
    current = str.find(delim);
    std::size_t delim_len = delim.length();

    while (current != std::string::npos) {
        out.push_back(str.substr(previous, current - previous));
        previous = current + delim_len;
        current = str.find(delim, previous);
    }
    out.push_back(str.substr(previous, current - previous));
}

//! Split that handles an escape character, which causes the following escape or separator to be emitted verbatim.
void split_handle_escape(const std::string &str, std::vector<std::string> &out, const std::string &delim, const std::string &esc) {
    const size_t delim_len = delim.size();
    const size_t esc_len = esc.size();
    std::string current;

    for (size_t i = 0; i < str.size();) {
        if (esc_len > 0 && str.compare(i, esc_len, esc) == 0) {
            // Escaped sequence: drop the escape, then emit the following escape
            // or separator token literally (mirrors what join() produced). Any
            // other (or dangling) escape consumes a single following character.
            i += esc_len;
            if (str.compare(i, esc_len, esc) == 0) {
                current += esc;
                i += esc_len;
            } else if (str.compare(i, delim_len, delim) == 0) {
                current += delim;
                i += delim_len;
            } else if (i < str.size()) {
                current += str[i];
                ++i;
            }
        } else if (delim_len > 0 && str.compare(i, delim_len, delim) == 0) {
            out.push_back(current);
            current.clear();
            i += delim_len;
        } else {
            current += str[i];
            ++i;
        }
    }
    out.push_back(current);
}
} // namespace

void muse::strings::split(const std::string &str, std::vector<std::string> &out, const std::string &delim, const std::string &esc) {
    if (esc.empty()) {
        split_simple(str, out, delim);
    } else {
        split_handle_escape(str, out, delim, esc);
    }
}

namespace {
std::string join_simple(const std::vector<std::string> &strs, const std::string &sep) {
    std::string str;
    bool first = true;
    for (const std::string &s : strs) {
        if (!first) {
            str += sep;
        }
        first = false;
        str += s;
    }
    return str;
}

//! Join that prefixes any separator or escape characters in the input with the escape string.
std::string join_handle_escape(const std::vector<std::string> &strs, const std::string &sep, const std::string &esc) {
    std::string str;
    bool first = true;
    for (const std::string &s : strs) {
        if (!first) {
            str += sep;
        }
        first = false;
        for (size_t i = 0; i < s.size(); ++i) {
            if (esc.size() > 0 && s.compare(i, esc.size(), esc) == 0) {
                str += esc;
                str += esc;
                i += esc.size() - 1;
            } else if (!sep.empty() && s.compare(i, sep.size(), sep) == 0) {
                str += esc;
                str += sep;
                i += sep.size() - 1;
            } else {
                str += s[i];
            }
        }
    }
    return str;
}
} // namespace

std::string muse::strings::join(const std::vector<std::string> &strs, const std::string &sep, const std::string &esc) {
    if (esc.empty()) {
        return join_simple(strs, sep);
    } else {
        return join_handle_escape(strs, sep, esc);
    }
}

void muse::strings::ltrim(std::string &s) {
    s.erase(s.begin(), base::find_if(s.begin(), s.end(), [](unsigned char ch) { return !std::isspace(ch); }));
}

void muse::strings::rtrim(std::string &s) {
    s.erase(base::find_if(s.rbegin(), s.rend(), [](int ch) { return !std::isspace(ch); }).base(), s.end());
}

void muse::strings::trim(std::string &s) {
    ltrim(s);
    rtrim(s);
}

std::string muse::strings::to_lower(const std::string &source) {
    std::string str = source;
    for (char &c : str) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return str;
}

std::string muse::strings::to_upper(const std::string &source) {
    std::string str = source;
    for (char &c : str) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return str;
}

bool muse::strings::starts_with(const std::string &str, const std::string &start) {
    if (str.size() < start.size()) {
        return false;
    }

    for (size_t i = 0; i < start.size(); ++i) {
        if (str.at(i) != start.at(i)) {
            return false;
        }
    }

    return true;
}

bool muse::strings::starts_with(const std::string &str, const std::string_view &start) {
    if (str.size() < start.size()) {
        return false;
    }

    for (size_t i = 0; i < start.size(); ++i) {
        if (str.at(i) != start.at(i)) {
            return false;
        }
    }

    return true;
}

bool muse::strings::starts_with(const std::string &str, const char *start) { return starts_with(str, std::string_view(start)); }

bool muse::strings::ends_with(const std::string &str, const std::string &ending) {
    if (ending.size() > str.size()) {
        return false;
    }
    std::string ss = str.substr(str.size() - ending.size());
    return ss == ending;
}

bool muse::strings::ends_with(const std::string &str, const std::string_view &ending) {
    if (ending.size() > str.size()) {
        return false;
    }
    std::string ss = str.substr(str.size() - ending.size());
    return ss == ending;
}

bool muse::strings::ends_with(const std::string &str, const char *end) { return ends_with(str, std::string_view(end)); }

std::string muse::strings::left_justified(const std::string &val, size_t width) {
    std::string str;
    str.resize(width, ' ');
    size_t length = width < val.size() ? width : val.size();
    for (size_t i = 0; i < length; ++i) {
        str[i] = val[i];
    }
    return str;
}

bool muse::strings::less_than_case_insensitive(const std::string &lhs, const std::string &rhs) {
    int cmp = to_lower(lhs).compare(to_lower(rhs));
    if (cmp == 0) {
        return lhs < rhs;
    }

    return cmp < 0;
}

bool muse::strings::less_than_case_insensitive(const String &lhs, const String &rhs) {
    String lhs_lower = lhs.to_lower(), rhs_lower = rhs.to_lower();
    if (lhs_lower == rhs_lower) {
        return lhs < rhs;
    }

    return lhs_lower < rhs_lower;
}

size_t muse::strings::levenshtein_distance(const std::string &s1, const std::string &s2) {
    size_t N1 = s1.length();
    size_t N2 = s2.length();
    size_t i, j;
    base::Vec<size_t> V;
    V.resize(N2 + 1);

    for (i = 0; i <= N2; i++) {
        V[i] = i;
    }

    for (i = 0; i < N1; i++) {
        V[0] = i + 1;
        size_t corner = i;
        for (j = 0; j < N2; j++) {
            size_t upper = V[j + 1];
            if (s1[i] == s2[j]) {
                V[j + 1] = corner;
            } else {
                V[j + 1] = base::min(V[j], base::min(upper, corner)) + 1;
            }
            corner = upper;
        }
    }
    return V[N2];
}
