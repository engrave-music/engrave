module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

using namespace engrave::score;

loia::String EditRehearsalMark::create_rehearsal_mark_text(const Score *score, RehearsalMark *current) {
    Fraction tick = current->segment()->tick();
    RehearsalMark *before = 0;
    RehearsalMark *after = 0;
    for (const Segment *s = score->first_segment(SegmentType::ALL); s; s = s->next1()) {
        for (EngravingItem *e : s->annotations()) {
            if (e && e->is_rehearsal_mark()) {
                if (s->tick() < tick) {
                    before = to_rehearsal_mark(e);
                } else if (s->tick() > tick) {
                    after = to_rehearsal_mark(e);
                    break;
                }
            }
        }
        if (after) {
            break;
        }
    }
    loia::String s = "A";
    loia::String s1 = before ? before->plain_text() : "";
    loia::String s2 = after ? after->plain_text() : "";
    if (s1.empty()) {
        return s;
    }
    s = next_rehearsal_mark_text(before, current); // try to sequence
    if (s == current->plain_text()) {
        // no sequence detected (or current happens to be correct)
        return s;
    } else if (s == s2) {
        // next in sequence already present
        const auto step0 = engrave::base::text_ops::decode_at(s1, 0);
        const char32_t ch0 = step0.cp;
        if (engrave::base::text_ops::is_unicode_letter(ch0)) {
            if (engrave::base::text_ops::codepoint_count(s1) == 2) {
                const char32_t ch1 = engrave::base::text_ops::decode_at(s1, step0.len).cp;
                s = engrave::base::text_ops::from_ucs4(ch0) + engrave::base::text_ops::from_ucs4(static_cast<unsigned char>(
                                                                  engrave::base::text_ops::to_ascii_char(ch1) + 1)); // BB, BC, CC
            } else {
                s = s1 + '1'; // B, B1, C
            }
        } else {
            s = s1 + 'A'; // 2, 2A, 3
        }
    }
    return s;
}

//    finds next rehearsal in sequence established by previous
//     Alphabetic sequences:
//      A, B, ..., Y, Z, AA, BB, ..., YY, ZZ
//      a, b, ..., y, z, aa, bb, ..., yy, zz
//     Numeric sequences:
//      1, 2, 3, ...
//      If number of previous rehearsal mark matches measure number, assume use of measure numbers throughout

loia::String EditRehearsalMark::next_rehearsal_mark_text(const RehearsalMark *previous, const RehearsalMark *current) {
    loia::String previous_text = previous->plain_text();
    loia::String fallback = current ? current->plain_text() : previous_text + "'";

    const loia::usize cp_count = engrave::base::text_ops::codepoint_count(previous_text);
    const auto step0 = engrave::base::text_ops::decode_at(previous_text, 0);
    const char32_t ch0 = step0.cp;
    const char32_t ch1 = cp_count == 2 ? engrave::base::text_ops::decode_at(previous_text, step0.len).cp : U'\0';
    if (cp_count == 1 && engrave::base::text_ops::is_unicode_letter(ch0)) {
        // single letter sequence
        if (previous_text == "Z") {
            return "AA";
        } else if (previous_text == "z") {
            return "aa";
        } else {
            return engrave::base::text_ops::from_ucs4(static_cast<unsigned char>(engrave::base::text_ops::to_ascii_char(ch0) + 1));
        }
    } else if (cp_count == 2 && engrave::base::text_ops::is_unicode_letter(ch0) && engrave::base::text_ops::is_unicode_letter(ch1)) {
        // double letter sequence
        if (ch0 == ch1) {
            // repeated letter sequence
            if (engrave::base::text_ops::to_upper(previous_text) != "ZZ") {
                loia::String c =
                    engrave::base::text_ops::from_ucs4(static_cast<unsigned char>(engrave::base::text_ops::to_ascii_char(ch0) + 1));
                return c + c;
            } else {
                return fallback;
            }
        } else {
            return fallback;
        }
    } else {
        // try to interpret as number
        bool ok;
        int n = engrave::base::text_ops::to_int(previous_text, &ok);
        if (!ok) {
            return fallback;
        } else if (current && n == previous->segment()->measure()->measure_number() + 1) {
            // use measure number
            n = current->segment()->measure()->measure_number() + 1;
            return engrave::base::text_ops::number(n);
        } else {
            // use number sequence
            n = engrave::base::text_ops::to_int(previous_text) + 1;
            return engrave::base::text_ops::number(n);
        }
    }
}
