module;
#include "engrave/base/macros/global.h"

module engrave.score.types.core;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;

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

using namespace engrave::score;

static constexpr char separator_constant = '_';

static char *to_base64_chars(char *const first, char *const last, loia::u64 n) {
    static constexpr char chars[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    IF_ASSERT_FAILED(static_cast<loia::usize>(last - first) >= EID::max_uin_t64_bas_e64_size) { return first; }

    char *it = first;
    do {
        *it++ = chars[n % 64];
        n = n / 64;
    } while (n != 0);

    return it;
}

static constexpr int char_to_int(char c) {
    switch (c) {
        case 'A': return 0;
        case 'B': return 1;
        case 'C': return 2;
        case 'D': return 3;
        case 'E': return 4;
        case 'F': return 5;
        case 'G': return 6;
        case 'H': return 7;
        case 'I': return 8;
        case 'J': return 9;
        case 'K': return 10;
        case 'L': return 11;
        case 'M': return 12;
        case 'N': return 13;
        case 'O': return 14;
        case 'P': return 15;
        case 'Q': return 16;
        case 'R': return 17;
        case 'S': return 18;
        case 'T': return 19;
        case 'U': return 20;
        case 'V': return 21;
        case 'W': return 22;
        case 'X': return 23;
        case 'Y': return 24;
        case 'Z': return 25;
        case 'a': return 26;
        case 'b': return 27;
        case 'c': return 28;
        case 'd': return 29;
        case 'e': return 30;
        case 'f': return 31;
        case 'g': return 32;
        case 'h': return 33;
        case 'i': return 34;
        case 'j': return 35;
        case 'k': return 36;
        case 'l': return 37;
        case 'm': return 38;
        case 'n': return 39;
        case 'o': return 40;
        case 'p': return 41;
        case 'q': return 42;
        case 'r': return 43;
        case 's': return 44;
        case 't': return 45;
        case 'u': return 46;
        case 'v': return 47;
        case 'w': return 48;
        case 'x': return 49;
        case 'y': return 50;
        case 'z': return 51;
        case '0': return 52;
        case '1': return 53;
        case '2': return 54;
        case '3': return 55;
        case '4': return 56;
        case '5': return 57;
        case '6': return 58;
        case '7': return 59;
        case '8': return 60;
        case '9': return 61;
        case '+': return 62;
        case '/': return 63;
        default: return -1;
    }
}

// The half a base64 string encodes; false when it is empty, longer than a uint64
// needs, or contains a character outside the alphabet.
static bool base64_str_to_int64(const loia::StrView s, loia::u64 &result) {
    if (s.empty() || s.size() > EID::max_uin_t64_bas_e64_size) {
        return false;
    }

    loia::u64 value = 0;
    for (loia::usize i = s.size(); i > 0; --i) {
        const int digit = char_to_int(s[i - 1]);
        if (digit < 0) {
            return false;
        }
        value = (value << 6) | static_cast<loia::u64>(digit);
    }

    result = value;
    return true;
}

char *EID::to_chars(char *const first, char *const last) const {
    IF_ASSERT_FAILED(static_cast<loia::usize>(last - first) >= ::engrave::score::EID::max_str_size) { return first; }

    char *it = to_base64_chars(first, last, first_);
    *it++ = ::separator_constant;
    it = to_base64_chars(it, last, second_);

    return it;
}

loia::String EID::to_string() const {
    char buf[::engrave::score::EID::max_str_size];
    const char *last = to_chars(buf, buf + sizeof(buf));
    return loia::String(buf, static_cast<loia::usize>(last - buf));
}

EID EID::from_string(const loia::StrView s) {
    const auto separator = s.find(::separator_constant);
    if (!separator || s.find(::separator_constant, *separator + 1).has_value()) {
        return EID::invalid();
    }

    loia::u64 first = 0;
    loia::u64 second = 0;
    if (!base64_str_to_int64(s.substr(0, *separator), first) || !base64_str_to_int64(s.substr(*separator + 1), second)) {
        return EID::invalid();
    }

    return EID(first, second);
}

EID EID::new_unique() {
    thread_local static loia::Xoshiro256 s_engine = []() {
        if (auto rng = loia::Xoshiro256::from_os()) {
            return *rng;
        }
        return loia::Xoshiro256(static_cast<loia::u64>(reinterpret_cast<loia::usize>(&s_engine)));
    }();

    return EID(s_engine.next_u64(), s_engine.next_u64());
}

// With MScore::deterministic_ids, EIDs are created sequentially instead of randomly
// so that two opens of the same file agree.

EID EID::new_unique_sequential(loia::u64 &max_val) {
    // The all-ones pair is reserved for EID::invalid().
    if (max_val >= invalid_value - 1) loia::panic("sequential EID space exhausted");
    ++max_val;
    return EID(max_val, max_val);
}

void EID::update_max_sequential_val(const EID &cur_eid, loia::u64 &max_val) {
    max_val = loia::max(max_val, cur_eid.first_);
    max_val = loia::max(max_val, cur_eid.second_);
}
