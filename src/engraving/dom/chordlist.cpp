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

#include "chordlist.h"

#include <algorithm>
#include <stdexcept>

#include <loia/array.h>
#include <loia/charconv.h>
#include <loia/path.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "global/containers.h"
#include "global/io/buffer.h"
#include "global/io/writebudget.h"
#include "global/types/textscan.h"
#include "log.h"
#include "masterscore.h"
#include "mscore.h"
#include "pitchspelling.h"
#include "rw/compat/compatutils.h"
#include "rw/xmlreader.h"
#include "rw/xmlwriter.h"
#include "score.h"
#include "style/defaultstyle.h"
#include "style/style.h"
#include "types/constants.h"

using namespace mu;
using namespace muse;
using namespace muse::io;

namespace mu::engraving {
namespace {
RenderActionPtr copy_action(const RenderAction &action) {
    using Kind = RenderAction::RenderActionType;
    switch (action.action_type()) {
        case Kind::SET: return std::make_shared<RenderActionSet>(static_cast<const RenderActionSet &>(action));
        case Kind::MOVE: return std::make_shared<RenderActionMove>(static_cast<const RenderActionMove &>(action));
        case Kind::MOVEXHEIGHT: return std::make_shared<RenderActionMoveXHeight>(static_cast<const RenderActionMoveXHeight &>(action));
        case Kind::PUSH: return std::make_shared<RenderActionPush>(static_cast<const RenderActionPush &>(action));
        case Kind::POP: return std::make_shared<RenderActionPop>(static_cast<const RenderActionPop &>(action));
        case Kind::NOTE: return std::make_shared<RenderActionNote>(static_cast<const RenderActionNote &>(action));
        case Kind::ACCIDENTAL: return std::make_shared<RenderActionAccidental>(static_cast<const RenderActionAccidental &>(action));
        case Kind::STOPHALIGN: return std::make_shared<RenderActionStopHAlign>(static_cast<const RenderActionStopHAlign &>(action));
        case Kind::SCALE: return std::make_shared<RenderActionScale>(static_cast<const RenderActionScale &>(action));
        case Kind::PAREN:
            if (static_cast<const RenderActionParen &>(action).direction() == DirectionH::LEFT)
                return std::make_shared<RenderActionParenLeft>();
            return std::make_shared<RenderActionParenRight>();
    }
    throw std::logic_error("unknown chord render action in source snapshot");
}

void own_actions(std::vector<RenderActionPtr> &actions) {
    for (auto &action : actions)
        if (action) action = copy_action(*action);
}
} // namespace

ChordDescriptions::ChordDescriptions(const ChordDescriptions &other) {
    for (const auto &[id, description] : other) {
        emplace(id, loia::make_box<ChordDescription>(*description));
    }
}

ChordList ChordList::owned_copy() const {
    // Reuse the music-domain representation, including its configuration and
    // private IDs, but share no render-action objects with the live list.
    ChordList result = *this;
    own_actions(result.render_list_root);
    own_actions(result.render_list_function);
    own_actions(result.render_list_bass);
    own_actions(result.render_list_bass_offset);
    for (auto &token : result.chord_token_list) own_actions(token.render_list);
    for (auto &entry : result) {
        auto &description = *entry.second;
        own_actions(description.render_list);
        own_actions(description.render_list_stacked);
        for (auto &parsed : description.parsed_chords) {
            own_actions(parsed.render_list_);
            for (auto &token : parsed.token_list_) own_actions(token.render_list);
        }
    }
    return result;
}

//---------------------------------------------------------
//   HChord
//---------------------------------------------------------

HChord::HChord(const String &str) {
    static const char *const scale_names[2][12] = {{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"},
                                                   {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"}};
    keys_ = 0;
    loia::Vec<String> sl = str.split(' ', muse::SKIP_EMPTY_PARTS);
    for (const String &s : sl) {
        for (int i = 0; i < 12; ++i) {
            if (s == scale_names[0][i] || s == scale_names[1][i]) {
                operator+=(i);
                break;
            }
        }
    }
}

//---------------------------------------------------------
//   HChord
//---------------------------------------------------------

HChord::HChord(int a, int b, int c, int d, int e, int f, int g, int h, int i, int k, int l) {
    keys_ = 0;
    if (a >= 0) {
        operator+=(a);
    }
    if (b >= 0) {
        operator+=(b);
    }
    if (c >= 0) {
        operator+=(c);
    }
    if (d >= 0) {
        operator+=(d);
    }
    if (e >= 0) {
        operator+=(e);
    }
    if (f >= 0) {
        operator+=(f);
    }
    if (g >= 0) {
        operator+=(g);
    }
    if (h >= 0) {
        operator+=(h);
    }
    if (i >= 0) {
        operator+=(i);
    }
    if (k >= 0) {
        operator+=(k);
    }
    if (l >= 0) {
        operator+=(l);
    }
}

//---------------------------------------------------------
//   rotate
//    rotate 12 Bits
//---------------------------------------------------------

void HChord::rotate(int semi_tones) {
    while (semi_tones > 0) {
        if (keys_ & 0x800) {
            keys_ = ((keys_ & ~0x800) << 1) + 1;
        } else {
            keys_ <<= 1;
        }
        --semi_tones;
    }
    while (semi_tones < 0) {
        if (keys_ & 1) {
            keys_ = (keys_ >> 1) | 0x800;
        } else {
            keys_ >>= 1;
        }
        ++semi_tones;
    }
}

//---------------------------------------------------------
//   name
//---------------------------------------------------------

String HChord::name(int tpc) const {
    static const HChord C0(0, 3, 6, 9);
    static const HChord C1(0, 3);

    String buf = tpc2name(tpc, NoteSpellingType::STANDARD, NoteCaseType::AUTO, false);
    HChord c(*this);

    int key = tpc2pitch(tpc);

    c.rotate(-key); // transpose to C

    // special cases
    if (c == C0) {
        buf += "dim";
        return buf;
    }
    if (c == C1) {
        buf += "no5";
        return buf;
    }

    bool seven = false;
    bool sharp9 = false;
    bool nat11 = false;
    bool sharp11 = false;
    bool nat13 = false;
    bool flat13 = false;

    // minor?
    if (c.contains(3)) {
        if (!c.contains(4)) {
            buf += "m";
        } else {
            sharp9 = true;
        }
    }

    // 7
    if (c.contains(11)) {
        buf += "Maj7";
        seven = true;
    } else if (c.contains(10)) {
        buf += "7";
        seven = true;
    }

    // 4
    if (c.contains(5)) {
        if (!c.contains(4)) {
            buf += "sus4";
        } else {
            nat11 = true;
        }
    }

    // 5
    if (c.contains(7)) {
        if (c.contains(6)) {
            sharp11 = true;
        }
        if (c.contains(8)) {
            flat13 = true;
        }
    } else {
        if (c.contains(6)) {
            buf += "b5";
        }
        if (c.contains(8)) {
            buf += "#5";
        }
    }

    // 6
    if (c.contains(9)) {
        if (!seven) {
            buf += "6";
        } else {
            nat13 = true;
        }
    }

    // 9
    if (c.contains(1)) {
        buf += "b9";
    }
    if (c.contains(2)) {
        buf += "9";
    }
    if (sharp9) {
        buf += "#9";
    }

    // 11
    if (nat11) {
        buf += "11 ";
    }
    if (sharp11) {
        buf += "#11";
    }

    // 13
    if (flat13) {
        buf += "b13";
    }
    if (nat13) {
        if (c.contains(1) || c.contains(2) || sharp9 || nat11 || sharp11) {
            buf += "13";
        } else {
            buf += "add13";
        }
    }
    return buf;
}

//---------------------------------------------------------
//   voicing
//---------------------------------------------------------

String HChord::voicing() const {
    String s = "C";
    const char *names[] = {"C", " Db", " D", " Eb", " E", " F", " Gb", " G", " Ab", " A", " Bb", " B"};

    for (int i = 1; i < 12; i++) {
        if (contains(i)) {
            s += String::from_ascii(names[i]);
        }
    }
    return s;
}

//---------------------------------------------------------
//   print
//---------------------------------------------------------

void HChord::print() const {
    const char *names[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};

    for (int i = 0; i < 12; i++) {
        if (contains(i)) {
            LOGD(" %s", names[i]);
        }
    }
}

//---------------------------------------------------------
//   add
//---------------------------------------------------------

void HChord::add(const std::vector<HDegree> &degree_list) {
    // LOGD("HChord::add   ");print();
    // convert degrees to semitones
    static const int degree_table[] = {// 1  2  3  4  5  6   7
                                       // C  D  E  F  G  A   B
                                       0, 2, 4, 5, 7, 9, 11};
    // factor in the degrees
    for (const HDegree &d : degree_list) {
        int i = (d.value() - 1) % 7;
        if (i < 0) {
            continue; // ?
        }
        int dv = degree_table[i] + d.alter();
        int dv1 = degree_table[i];

        if (d.value() == 7 && d.alter() == 0) {
            dv -= 1;
        }

        if (d.type() == HDegreeType::ADD) {
            *this += dv;
        } else if (d.type() == HDegreeType::ALTER) {
            if (contains(dv1)) {
                *this -= dv1;
                *this += dv;
            } else {
                //                        LOGD("HDegreeType::ALTER: chord does not contain degree %d(%d):",
                //                           d.value(), d.alter());
                //                        print();
                *this += dv; // DEBUG: default to add
            }
        } else if (d.type() == HDegreeType::SUBTRACT) {
            if (contains(dv1)) {
                *this -= dv1;
            } else {
                LOGD("SUB: chord does not contain degree %d(%d):", d.value(), d.alter());
            }
        } else {
            LOGD("degree type %d not supported", static_cast<int>(d.type()));
        }

        // LOGD("  HCHord::added  "); print();
    }
}

//---------------------------------------------------------
//   readRenderList
//---------------------------------------------------------

static void read_render_list(String val, std::vector<RenderActionPtr> &render_list, int msc_version) {
    render_list.clear();
    loia::Vec<String> sl = val.split(' ', muse::SKIP_EMPTY_PARTS);
    for (const String &s : sl) {
        if (s.starts_with("m:")) {
            loia::Vec<String> ssl = s.split(':', muse::SKIP_EMPTY_PARTS);
            if (ssl.size() == 3) {
                // m:x:y
                double movex = ssl[1].to_double();
                double movey = ssl[2].to_double();

                if (msc_version < 460) {
                    movex = compat::CompatUtils::convert_chord_ext_mod_units(movex);
                    movey = compat::CompatUtils::convert_chord_ext_mod_units(movey);
                }

                render_list.emplace_back(new RenderActionMove(movex, movey));
            }
        } else if (s.starts_with("ms:")) {
            loia::Vec<String> ssl = s.split(':', muse::SKIP_EMPTY_PARTS);
            if (ssl.size() == 3) {
                // ms:x:y
                double movex = ssl[1].to_double();
                double movey = ssl[2].to_double();

                render_list.emplace_back(new RenderActionMoveScaled(movex, movey));
            }
        } else if (s == ":mx") {
            render_list.emplace_back(new RenderActionMoveXHeight(true));
        } else if (s == ":mxs") {
            render_list.emplace_back(new RenderActionMoveXHeightScaled(true));
        } else if (s.starts_with("sc:")) {
            loia::Vec<String> ssl = s.split(':', muse::SKIP_EMPTY_PARTS);
            if (ssl.size() == 2) {
                double scale = ssl[1].to_double();
                render_list.emplace_back(new RenderActionScale(scale));
            }
        } else if (s == ":push") {
            render_list.emplace_back(new RenderActionPush());
        } else if (s == ":pop") {
            render_list.emplace_back(new RenderActionPop());
        } else if (s == ":popx") {
            render_list.emplace_back(new RenderActionPopX());
        } else if (s == ":popy") {
            render_list.emplace_back(new RenderActionPopY());
        } else if (s == ":n") {
            render_list.emplace_back(new RenderActionNote());
        } else if (s == ":a") {
            render_list.emplace_back(new RenderActionAccidental());
        } else if (s == ":pl") {
            render_list.emplace_back(new RenderActionParenLeft());
        } else if (s == ":pr") {
            render_list.emplace_back(new RenderActionParenRight());
        } else {
            render_list.emplace_back(new RenderActionSet(s));
        }
    }
}

//---------------------------------------------------------
//   writeRenderList
//---------------------------------------------------------

static String render_program(const std::vector<RenderActionPtr> &al) {
    String s;

    for (const RenderActionPtr &a : al) {
        if (auto *budget = active_write_budget) {
            // Include the growing UTF-16 string and the writer's escaped and encoded copies.
            const auto units =
                a->action_type() == RenderAction::RenderActionType::SET ? static_cast<const RenderActionSet &>(*a).text().size() : 64;
            if (!budget->charge((static_cast<uint64_t>(units) + 1) * 32)) throw WriteBudgetStop{};
        }
        if (!s.is_empty()) {
            s += " ";
        }
        switch (a->action_type()) {
            case RenderAction::RenderActionType::SET: {
                const RenderActionSetPtr set = std::static_pointer_cast<RenderActionSet>(a);
                s += set->text();
                break;
            }
            case RenderAction::RenderActionType::MOVE: {
                const RenderActionMovePtr move = std::static_pointer_cast<RenderActionMove>(a);

                if (!real_is_null(move->x()) || !real_is_null(move->y())) {
                    String scaled = move->scaled() ? "s" : "";
                    s += String("m%1:%2:%3").arg(scaled).arg(move->x()).arg(move->y());
                }
                break;
            }
            case RenderAction::RenderActionType::MOVEXHEIGHT: {
                const RenderActionMoveXHeightPtr movex = std::static_pointer_cast<RenderActionMoveXHeight>(a);
                String scaled = movex->scaled() ? "s" : "";
                s += String(":mx%1").arg(scaled);
                break;
            }
            case RenderAction::RenderActionType::SCALE: {
                const RenderActionScalePtr scale = std::static_pointer_cast<RenderActionScale>(a);
                s += String("sc:%1").arg(scale->scale());
                break;
            }
            case RenderAction::RenderActionType::PUSH: s += ":push"; break;
            case RenderAction::RenderActionType::POP: {
                const RenderActionPopPtr pop = std::static_pointer_cast<RenderActionPop>(a);
                String coord = pop->pop_x() && pop->pop_y() ? "" : (pop->pop_x() ? "x" : "y");
                s += String(":pop%1").arg(coord);
                break;
            }
            case RenderAction::RenderActionType::NOTE: s += ":n"; break;
            case RenderAction::RenderActionType::ACCIDENTAL: s += ":a"; break;
            case RenderAction::RenderActionType::PAREN: {
                const RenderActionParenPtr paren = std::static_pointer_cast<RenderActionParen>(a);
                s += paren->direction() == DirectionH::LEFT ? ":pl" : ":pr";
                break;
            }
            case RenderAction::RenderActionType::STOPHALIGN:
                // Internal, skip
                break;
        }
    }
    return s;
}

static void write_render_list(XmlWriter &xml, const std::vector<RenderActionPtr> &al, loia::StrView name) {
    xml.tag(name, render_program(al));
}

//---------------------------------------------------------
//  read
//---------------------------------------------------------

void ChordToken::read(XmlReader &e, int msc_version) {
    String c = e.attribute("class");
    if (c == "quality") {
        token_class = ChordTokenClass::QUALITY;
    } else if (c == "extension") {
        token_class = ChordTokenClass::EXTENSION;
    } else if (c == "modifier") {
        token_class = ChordTokenClass::MODIFIER;
    } else if (c == "type") {
        token_class = ChordTokenClass::TYPE;
    } else if (c == "accidental") {
        token_class = ChordTokenClass::ACCIDENTAL;
    } else {
        token_class = ChordTokenClass::ALL;
    }
    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "name") {
            names.push_back(e.read_text());
        } else if (tag == "render") {
            read_render_list(e.read_text(), render_list, msc_version);
        }
    }
}

//---------------------------------------------------------
//  write
//---------------------------------------------------------

void ChordToken::write(XmlWriter &xml) const {
    XmlWriter::Attributes attrs;
    switch (token_class) {
        case ChordTokenClass::QUALITY: attrs.push_back({"class", "quality"}); break;
        case ChordTokenClass::EXTENSION: attrs.push_back({"class", "extension"}); break;
        case ChordTokenClass::MODIFIER: attrs.push_back({"class", "modifier"}); break;
        case ChordTokenClass::TYPE: attrs.push_back({"class", "type"}); break;
        case ChordTokenClass::ACCIDENTAL: attrs.push_back({"class", "accidental"}); break;
        default: break;
    }
    xml.start_element("token", attrs);
    for (const String &s : names) {
        xml.tag("name", s);
    }
    write_render_list(xml, render_list, "render");
    xml.end_element();
}

//---------------------------------------------------------
//  configure
//---------------------------------------------------------

void ParsedChord::configure(const ChordList *cl) {
    if (!cl) {
        return;
    }
    // TODO: allow this to be parameterized via chord list
    major_ = loia::Vec<String>::of("ma", "maj", "major", "t", "^");
    minor_ = loia::Vec<String>::of("mi", "min", "minor", "-", "=");
    diminished_ = loia::Vec<String>::of("dim", "dim.", "o");
    augmented_ = loia::Vec<String>::of("aug", "+");
    lower_ = loia::Vec<String>::of("b", "-", "dim");
    raise_ = loia::Vec<String>::of("#", "+", "aug");
    mod_ = loia::Vec<String>::of("sus", "add", "no", "omit", "^", "type");
    symbols_ = loia::Vec<String>::of("t", "^", "-", "+", "o", "0");
}

//---------------------------------------------------------
//  correctXmlText
//    remove digits from _xmlText, optionally replace with s
//    needed for m(Maj9) et al
//---------------------------------------------------------

static String without_digits(const String &text) {
    String result;
    result.reserve(text.size());
    for (const auto step : text.codepoints()) {
        if (!muse::textscan::is_digit(step.cp)) {
            result.append(Char(step.cp));
        }
    }
    return result;
}

void ParsedChord::correct_xml_text(const String &s) {
    String xml_text = without_digits(xml_text_);
    if (!s.empty()) {
        size_t pos = xml_text.last_index_of(')');
        if (pos == muse::nidx) {
            pos = xml_text.size();
        }
        xml_text.insert(pos, s);
    }
    xml_text_ = xml_text;
}

//---------------------------------------------------------
//  parse
//    returns true if chord was parseable
//---------------------------------------------------------

bool ParsedChord::parse(const String &s, const ChordList *cl, bool syntax_only, bool prefer_minor) {
    String tok1, tok1_l, tok2, tok2_l;
    String extension_digits = "123456789";
    String special = "()[],/\\ ";
    String leading = "([ ";
    String trailing = ")],/\\ ";
    String initial;
    bool take6 = false, take7 = false, take9 = false, take11 = false, take13 = false;
    size_t last_leading_token = 0;
    size_t len = s.size();
    size_t i = 0;
    int third_key = 0, seventh_key = 0;
    bool sus_chord = false;
    std::vector<HDegree> hdl;
    int key[] = {0, 0, 2, 4, 5, 7, 9, 11, 0, 2, 4, 5, 7, 9, 11};

    configure(cl);
    name_ = s;
    parseable_ = true;
    understandable_ = true;

    last_leading_token = token_list_.size();
    // get quality
    const size_t quality_start = i;
    size_t initial_end = i;
    for (tok1 = "", tok1_l = "", initial = ""; i < len;) {
        const auto step = s.decode_at(i);
        const Char ch(step.cp);
        // up to first (non-zero) digit, paren, or comma
        if (extension_digits.contains(ch) || special.contains(ch)) {
            break;
        }
        tok1.append(ch);
        tok1_l.append(ch.to_lower());
        i += step.len;
        if (tok1_l == "m" || muse::contains(major_, tok1_l) || muse::contains(minor_, tok1_l) || muse::contains(diminished_, tok1_l) ||
            muse::contains(augmented_, tok1_l)) {
            initial = tok1;
            initial_end = i;
        }
    }
    // special case for "madd", which needs to parse as m,add rather than ma,dd
    if (tok1_l.starts_with("madd")) {
        initial = String(tok1.first_codepoint());
        initial_end = quality_start + s.decode_at(quality_start).len;
    }
    // quality and first modifier ran together with no separation - eg, mima7, augadd
    // keep quality portion, reset index to read modifier portion later
    // Prevent greedy capture of first character as chord quality in the following cases
    static const loia::Array<String, 3> modifiers_starting_with_quality_characters{"tristan", "omit", "type"};
    if (!initial.empty() && initial != tok1 && !muse::contains(modifiers_starting_with_quality_characters, tok1_l)) {
        i = initial_end;
        tok1 = initial;
        tok1_l = initial.to_lower();
    }
    // determine quality
    if (tok1 == "M" || muse::contains(major_, tok1_l)) {
        quality_ = "major";
        take6 = true;
        take7 = true;
        take9 = true;
        take11 = true;
        take13 = true;
        if (!syntax_only) {
            chord_ = HChord("C E G");
        }
    } else if (tok1 == "m" || muse::contains(minor_, tok1_l)) {
        quality_ = "minor";
        take6 = true;
        take7 = true;
        take9 = true;
        take11 = true;
        take13 = true;
        if (!syntax_only) {
            chord_ = HChord("C Eb G");
        }
    } else if (muse::contains(diminished_, tok1_l)) {
        quality_ = "diminished";
        take7 = true;
        if (!syntax_only) {
            chord_ = HChord("C Eb Gb");
        }
    } else if (muse::contains(augmented_, tok1_l)) {
        quality_ = "augmented";
        take7 = true;
        if (!syntax_only) {
            chord_ = HChord("C E G#");
        }
    } else if (tok1_l == "0") {
        quality_ = "half-diminished";
        if (!syntax_only) {
            chord_ = HChord("C Eb Gb Bb");
        }
    } else if (tok1_l.empty()) {
        // empty quality - this will turn out to be major or dominant (or minor if preferMinor)
        quality_ = "";
        if (!syntax_only) {
            chord_ = prefer_minor ? HChord("C Eb G") : HChord("C E G");
        }
        if (prefer_minor) {
            name_ = "=" + name_;
        }
    } else {
        // anything else is not a quality after all, but a modifier
        // reset to read again as modifier
        quality_ = "";
        tok1 = "";
        tok1_l = "";
        i = static_cast<int>(last_leading_token);
        if (!syntax_only) {
            chord_ = HChord("C E G");
        }
    }
    if (tok1_l == "=") {
        tok1 = "";
        tok1_l = "";
    }
    if (!tok1.empty()) {
        add_token(tok1, ChordTokenClass::QUALITY);
    }
    if (!syntax_only) {
        xml_kind_ = quality_;
        xml_parens_ = "no";
        if (muse::contains(symbols_, tok1)) {
            xml_symbols_ = "yes";
            xml_text_ = "";
        } else {
            xml_symbols_ = "no";
            xml_text_ = tok1;
        }
    }
    // eat trailing parens and commas
    while (i < len) {
        const auto step = s.decode_at(i);
        const Char ch(step.cp);
        if (!trailing.contains(ch)) {
            break;
        }
        add_token(String(ch), ChordTokenClass::QUALITY);
        i += step.len;
    }

    size_t prev_idx = i;

    // Get type - either "typen" or "III"
    // Eat up to first number
    for (tok1 = ""; i < len;) {
        const auto step = s.decode_at(i);
        const Char ch(step.cp);
        if (ch.is_digit()) {
            break;
        }
        tok1.append(ch);
        i += step.len;
    }

    if (tok1 == "type") {
        add_token(tok1, ChordTokenClass::TYPE);
        // Read number
        for (tok1 = ""; i < len;) {
            const auto step = s.decode_at(i);
            const Char ch(step.cp);
            if (!ch.is_digit()) {
                break;
            }
            add_token(ch, ChordTokenClass::TYPE);
            i += step.len;
        }
    } else if (tok1.contains('I') || tok1.contains('V') || tok1.contains('X')) {
        // Get roman numerals
        for (const auto step : tok1.codepoints()) {
            add_token(Char(step.cp), ChordTokenClass::TYPE);
        }
    } else {
        i = prev_idx;
    }

    last_leading_token = token_list_.size();
    // get extension - up to first non-digit other than comma or slash
    for (tok1 = ""; i < len;) {
        const auto step = s.decode_at(i);
        const Char ch(step.cp);
        if (!ch.is_digit() && ch != ',' && ch != '/') {
            break;
        }
        tok1.append(ch);
        i += step.len;
    }
    extension_ = tok1;
    if (quality_.empty()) {
        if (extension_ == "7" || extension_ == "9" || extension_ == "11" || extension_ == "13") {
            quality_ = prefer_minor ? "minor" : "dominant";
            if (!syntax_only) {
                xml_kind_ = prefer_minor ? "minor" : "dominant";
            }
            take7 = true;
            take9 = true;
            take11 = true;
            take13 = true;
        } else {
            quality_ = prefer_minor ? "minor" : "major";
            if (!syntax_only) {
                xml_kind_ = prefer_minor ? "minor" : "major";
            }
            take6 = true;
            take7 = true;
            take9 = true;
            take11 = true;
            take13 = true;
        }
    }
    if (!tok1.empty()) {
        add_token(tok1, ChordTokenClass::EXTENSION);
    }
    if (!syntax_only) {
        if (quality_ == "minor") {
            third_key = 3;
        } else {
            third_key = 4;
        }
        if (quality_ == "major") {
            seventh_key = 11;
        } else if (quality_ == "diminished") {
            seventh_key = 9;
        } else {
            seventh_key = 10;
        }
        xml_text_ += extension_;
        loia::Vec<String> extl;
        if (tok1 == "2") {
            String d = "add" + tok1;
            xml_degrees_.push_back(d);
            xml_text_.remove(tok1);
            chord_ += 2;
        } else if (tok1 == "4") {
            String d = "add" + tok1;
            xml_degrees_.push_back(d);
            xml_text_.remove(tok1);
            chord_ += 5;
        } else if (tok1 == "5") {
            xml_kind_ = "power";
            chord_ -= third_key;
        } else if (tok1 == "6") {
            if (take6) {
                xml_kind_ += "-sixth";
            } else {
                extl.push_back("6");
            }
            chord_ += 9;
        } else if (tok1 == "7") {
            if (take7) {
                xml_kind_ += "-seventh";
            } else if (xml_kind_ != "half-diminished") {
                extl.push_back("7");
            }
            chord_ += seventh_key;
        } else if (tok1 == "9") {
            if (take9) {
                xml_kind_ += "-ninth";
            } else if (take7) {
                xml_kind_ += "-seventh";
                extl.push_back("9");
                correct_xml_text("7");
            } else if (xml_kind_ == "half-diminished") {
                extl.push_back("9");
                correct_xml_text();
            } else {
                extl.push_back("7");
                extl.push_back("9");
                correct_xml_text();
            }
            chord_ += seventh_key;
            chord_ += 2;
        } else if (tok1 == "11") {
            if (take11) {
                xml_kind_ += "-11th";
            } else if (take7) {
                xml_kind_ += "-seventh";
                extl.push_back("9");
                extl.push_back("11");
                correct_xml_text("7");
            } else if (xml_kind_ == "half-diminished") {
                extl.push_back("9");
                extl.push_back("11");
                correct_xml_text();
            } else {
                extl.push_back("7");
                extl.push_back("9");
                extl.push_back("11");
                correct_xml_text();
            }
            chord_ += seventh_key;
            chord_ += 2;
            chord_ += 5;
        } else if (tok1 == "13") {
            if (take13) {
                xml_kind_ += "-13th";
            } else if (take7) {
                xml_kind_ += "-seventh";
                extl.push_back("9");
                extl.push_back("11");
                extl.push_back("13");
                correct_xml_text("7");
            } else if (xml_kind_ == "half-diminished") {
                extl.push_back("9");
                extl.push_back("11");
                extl.push_back("13");
                correct_xml_text();
            } else {
                extl.push_back("7");
                extl.push_back("9");
                extl.push_back("11");
                extl.push_back("13");
                correct_xml_text();
            }
            chord_ += seventh_key;
            chord_ += 2;
            chord_ += 5;
            chord_ += 9;
        } else if (tok1 == "69" || tok1 == "6,9" || tok1 == "6/9") {
            if (take6) {
                xml_kind_ += "-sixth";
                extl.push_back("9");
                correct_xml_text("6");
            } else {
                extl.push_back("6");
                extl.push_back("9");
                correct_xml_text();
            }
            extension_ = "69";
            chord_ += 9;
            chord_ += 2;
        }
        for (const String &e : extl) {
            String d = "add" + e;
            xml_degrees_.push_back(d);
        }
        if (xml_kind_ == "dominant-seventh") {
            xml_kind_ = "dominant";
        }
    }
    // eat trailing parens and commas
    while (i < len) {
        const auto step = s.decode_at(i);
        const Char ch(step.cp);
        if (!trailing.contains(ch)) {
            break;
        }
        add_token(String(ch), ChordTokenClass::EXTENSION);
        i += step.len;
    }

    // get modifiers
    bool add_pending = false;
    bool sus_pending = false;
    modifier_list_.clear();
    while (i < len) {
        // eat leading parens
        while (i < len) {
            const auto step = s.decode_at(i);
            const Char ch(step.cp);
            if (!leading.contains(ch)) {
                break;
            }
            add_token(String(ch), ChordTokenClass::MODIFIER);
            xml_parens_ = "yes";
            i += step.len;
        }
        // get first token - up to first digit, paren, or comma
        size_t mod_initial_end = i;
        for (tok1 = "", tok1_l = "", initial = ""; i < len;) {
            const auto step = s.decode_at(i);
            const Char ch(step.cp);
            if (ch.is_digit() || special.contains(ch)) {
                break;
            }
            tok1.append(ch);
            tok1_l.append(ch.to_lower());
            i += step.len;
            if (muse::contains(mod_, tok1_l)) {
                initial = tok1;
                mod_initial_end = i;
            }
        }
        // if we reached the end of the string and never got a token,
        // then nothing to do, and no sense in looking for a second token
        if (i == len && tok1.empty()) {
            break;
        }
        if (!initial.empty() && initial != tok1) {
            // two modifiers ran together with no separation - eg, susb9
            // keep first, reset index to read second later
            i = mod_initial_end;
            tok1 = initial;
            tok1_l = initial.to_lower();
        }
        // for "add" and "sus", just add the token and then read argument as a separate modifier
        // this allows the argument to itself be a two-part string
        // thus allowing addb9 -> add;b,9
        if (tok1_l == "add") {
            add_token(tok1, ChordTokenClass::MODIFIER);
            add_pending = true;
            continue;
        }
        // When there are no numbers after, default to sus4 further down
        if (tok1_l == "sus" && i != len) {
            add_token(tok1, ChordTokenClass::MODIFIER);
            sus_pending = true;
            continue;
        }
        // eat spaces
        while (i < len) {
            const auto step = s.decode_at(i);
            if (step.cp != U' ') {
                break;
            }
            i += step.len;
        }
        // get second token - a number <= 13
        for (tok2 = ""; i < len;) {
            const auto step = s.decode_at(i);
            const Char ch(step.cp);
            if (!ch.is_digit()) {
                break;
            }
            if (tok2.size() == 1 && (tok2.first_codepoint() != '1' || ch > '3')) {
                break;
            }
            tok2.append(ch);
            i += step.len;
        }
        // check suffix - 'st', 'nd', 'rd', 'th'
        String suffix;
        const String rest = s.mid(i);
        if (rest.starts_with("st")) {
            suffix = "st";
            i += suffix.size();
        } else if (rest.starts_with("nd")) {
            suffix = "nd";
            i += suffix.size();
        } else if (rest.starts_with("rd")) {
            suffix = "rd";
            i += suffix.size();
        } else if (rest.starts_with("th")) {
            suffix = "th";
            i += suffix.size();
        }

        tok2_l = tok2.to_lower();
        // re-attach "add"
        if (add_pending) {
            if (muse::contains(raise_, tok1_l)) {
                tok1_l = "#";
            } else if (muse::contains(lower_, tok1_l)) {
                tok1_l = "b";
            } else if (tok1 == "M" || muse::contains(major_, tok1_l)) {
                tok1_l = "major";
            }
            tok2_l = tok1_l + tok2_l;
            tok1_l = "add";
        }
        // re-attach "sus"
        if (sus_pending) {
            if (muse::contains(raise_, tok1_l)) {
                tok1_l = "#";
            } else if (muse::contains(lower_, tok1_l)) {
                tok1_l = "b";
            } else if (tok1 == "M" || muse::contains(major_, tok1_l)) {
                tok1_l = "major";
            }
            tok2_l = tok1_l + tok2_l;
            tok1_l = "sus";
        }
        // standardize spelling
        if (tok1 == "M" || muse::contains(major_, tok1_l)) {
            tok1_l = "major";
        } else if (tok1_l == "omit") {
            tok1_l = "no";
        } else if (tok1_l == "sus" && tok2_l.empty()) {
            tok2_l = "4";
        } else if (muse::contains(augmented_, tok1_l) && tok2_l.empty()) {
            if (quality_ == "dominant" && extension_ == "7") {
                quality_ = "augmented";
                if (!syntax_only) {
                    xml_kind_ = "augmented-seventh";
                    xml_text_ = extension_ + tok1;
                    chord_ -= 7;
                    chord_ += 8;
                }
                tok1_l = "";
            } else {
                tok1_l = "#";
                tok2_l = "5";
            }
        } else if (muse::contains(diminished_, tok1)) {
            quality_ = "diminished";
            if (!syntax_only) {
                xml_kind_ = "diminished";
                xml_text_ = extension_ + tok1;
                chord_ -= 4;
                chord_ += 3;
                chord_ -= 7;
                chord_ += 6;
            }
            tok1_l = "";
        } else if ((muse::contains(lower_, tok1_l) || muse::contains(raise_, tok1_l)) && tok2_l.empty()) {
            // trailing alteration - treat as applying to extension (and convert to modifier)
            // this handles C5b, C9#, etc
            tok2_l = extension_;
            if (!syntax_only) {
                xml_kind_ = (quality_ == "dominant") ? "major" : quality_;
                xml_text_.remove(extension_);
                if (extension_ == "5") {
                    chord_ += third_key;
                } else {
                    chord_ -= seventh_key;
                }
            }
            if (quality_ == "dominant") {
                quality_ = "major";
            }
            extension_ = "";
            if (muse::contains(lower_, tok1_l)) {
                tok1_l = "b";
            } else {
                tok1_l = "#";
            }
        } else if (muse::contains(lower_, tok1_l)) {
            tok1_l = "b";
        } else if (muse::contains(raise_, tok1_l)) {
            tok1_l = "#";
        }
        String m = tok1_l + tok2_l + suffix;
        if (!m.empty()) {
            modifier_list_.push_back(m);
        }
        if (!tok1.empty()) {
            add_token(tok1, ChordTokenClass::MODIFIER);
        }
        if (!tok2.empty()) {
            add_token(tok2, ChordTokenClass::MODIFIER);
        }
        if (!suffix.empty()) {
            add_token(suffix, ChordTokenClass::MODIFIER);
        }
        if (!syntax_only) {
            int d;
            if (tok2_l.empty()) {
                d = 0;
            } else {
                d = tok2_l.to_int();
            }
            if (d > 13) {
                d = 13;
            }
            String degree;
            bool alter = false;
            if (tok1_l == "add") {
                if (d) {
                    hdl.push_back(HDegree(d, 0, HDegreeType::ADD));
                } else if (!tok2_l.empty()) {
                    // this was result of addPending
                    // alteration; tok1 = alter, tok2 = value
                    d = tok2.to_int();
                    if (muse::contains(raise_, tok1) || tok1 == "M" || muse::contains(major_, tok1.to_lower())) {
                        if (d == 7) {
                            chord_ += 11;
                            tok2_l = "#7";
                        } else if (muse::contains(raise_, tok1)) {
                            hdl.push_back(HDegree(d, 1, HDegreeType::ADD));
                        }
                    } else if (muse::contains(lower_, tok1)) {
                        if (d == 7) {
                            chord_ += 10;
                        } else {
                            hdl.push_back(HDegree(d, -1, HDegreeType::ADD));
                        }
                    } else if (d) {
                        hdl.push_back(HDegree(d, 0, HDegreeType::ADD));
                    }
                }
                degree = "add" + tok2_l;
            } else if (tok1_l == "no") {
                degree = "sub" + tok2_l;
                if (d) {
                    hdl.push_back(HDegree(d, 0, HDegreeType::SUBTRACT));
                }
            } else if (tok1_l == "sus") {
                // convert chords with sus into suspended "kind"
                // extension then becomes a series of degree adds
                if (tok2_l == "4") {
                    xml_kind_ = "suspended-fourth";
                } else if (tok2_l == "2") {
                    xml_kind_ = "suspended-second";
                }
                xml_text_ = tok1_l + tok2;
                if (extension_ == "7" || extension_ == "9" || extension_ == "11" || extension_ == "13") {
                    xml_degrees_.push_back((quality_ == "major") ? "add#7" : "add7");
                    // hack for programs that cannot assemble names well
                    // even though the kind is suspended, set text to also include the extension
                    // in export, we will set the degree text to null
                    xml_text_ = extension_ + xml_text_;
                    degree = "";
                } else if (!extension_.empty()) {
                    degree = "add" + extension_;
                }
                if (extension_ == "13") {
                    xml_degrees_.push_back("add9");
                    xml_degrees_.push_back("add11");
                    xml_degrees_.push_back("add13");
                } else if (extension_ == "11") {
                    xml_degrees_.push_back("add9");
                    xml_degrees_.push_back("add11");
                } else if (extension_ == "9") {
                    xml_degrees_.push_back("add9");
                }
                sus_chord = true;
                chord_ -= third_key;
                if (d) {
                    chord_ += key[d];
                }
            } else if (tok1_l == "major") {
                if (xml_kind_.starts_with("minor")) {
                    xml_kind_ = "major-minor";
                    if (extension_ == "9" || tok2_l == "9") {
                        xml_degrees_.push_back("add9");
                    }
                    if (extension_ == "11" || tok2_l == "11") {
                        xml_degrees_.push_back("add9");
                        xml_degrees_.push_back("add11");
                    }
                    if (extension_ == "13" || tok2_l == "13") {
                        xml_degrees_.push_back("add9");
                        xml_degrees_.push_back("add11");
                        xml_degrees_.push_back("add13");
                    }
                    xml_text_ += tok1 + tok2;
                    correct_xml_text("7");
                } else {
                    tok1_l = "add";
                }
                chord_ -= 10;
                chord_ += 11;
                if (d && d != 7) {
                    hdl.push_back(HDegree(d, 0, HDegreeType::ADD));
                }
            } else if (tok1_l == "alt") {
                xml_degrees_.push_back("altb5");
                xml_degrees_.push_back("add#5");
                xml_degrees_.push_back("addb9");
                xml_degrees_.push_back("add#9");
                chord_ -= 7;
                chord_ += 6;
                chord_ += 8;
                chord_ += 1;
                chord_ += 3;
            } else if (tok1_l == "blues") {
                // this isn't really well-defined, but it might as well mean something
                if (extension_ == "11" || extension_ == "13") {
                    xml_degrees_.push_back("alt#9");
                } else {
                    xml_degrees_.push_back("add#9");
                }
                chord_ += 3;
            } else if (tok1_l == "lyd") {
                if (extension_ == "13") {
                    xml_degrees_.push_back("alt#11");
                } else {
                    xml_degrees_.push_back("add#11");
                }
                chord_ += 6;
            } else if (tok1_l == "phryg") {
                if (!xml_kind_.starts_with("minor")) {
                    xml_kind_ = "minor-seventh";
                }
                if (extension_ == "11" || extension_ == "13") {
                    xml_degrees_.push_back("altb9");
                } else {
                    xml_degrees_.push_back("addb9");
                }
                xml_text_ += tok1;
                chord_ = HChord("C Db Eb G Bb");
            } else if (tok1_l == "tristan") {
                xml_kind_ = "Tristan";
                xml_text_ = tok1;
                chord_ = HChord("C F# A# D#");
            } else if (add_pending) {
                degree = "add" + tok1_l + tok2_l;
                if (muse::contains(raise_, tok1_l)) {
                    hdl.push_back(HDegree(d, 1, HDegreeType::ADD));
                } else if (muse::contains(lower_, tok1_l)) {
                    hdl.push_back(HDegree(d, -1, HDegreeType::ADD));
                } else {
                    hdl.push_back(HDegree(d, 0, HDegreeType::ADD));
                }
            } else if (sus_pending) {
                degree = "sus" + tok1_l + tok2_l;
                if (muse::contains(raise_, tok1_l)) {
                    hdl.push_back(HDegree(d, 1, HDegreeType::ADD));
                } else if (muse::contains(lower_, tok1_l)) {
                    hdl.push_back(HDegree(d, -1, HDegreeType::ADD));
                } else {
                    hdl.push_back(HDegree(d, 0, HDegreeType::ADD));
                }
            } else if (tok1_l.empty() && !tok2_l.empty()) {
                degree = "add" + tok2_l;
                hdl.push_back(HDegree(d, 0, HDegreeType::ADD));
            } else if (muse::contains(lower_, tok1_l)) {
                tok1_l = "b";
                alter = true;
            } else if (muse::contains(raise_, tok1_l)) {
                tok1_l = "#";
                alter = true;
            } else if (tok1_l.empty()) {
                // token was already handled fully
            } else {
                understandable_ = false;
                if (s.starts_with(tok1)) {
                    // unrecognized token right from very beginning
                    xml_kind_ = "other";
                    xml_text_ = tok1;
                }
            }
            if (alter) {
                if (tok2_l == "4" && xml_kind_ == "suspended-fourth") {
                    degree = "alt";
                } else if (tok2_l == "5") {
                    degree = "alt";
                } else if (tok2_l == "9" && (extension_ == "11" || extension_ == "13")) {
                    degree = "alt";
                } else if (tok2_l == "11" && extension_ == "13") {
                    degree = "alt";
                } else {
                    degree = "add";
                }
                degree += tok1_l + tok2_l;
                if (chord_.contains(key[d]) && !(sus_chord && (d == 11))) {
                    hdl.push_back(HDegree(d, 0, HDegreeType::SUBTRACT));
                }
                if (tok1_l == "#") {
                    if (d == 7) {
                        chord_ += 11;
                    } else {
                        hdl.push_back(HDegree(d, 1, HDegreeType::ADD));
                    }
                } else if (tok1_l == "b") {
                    if (d == 7) {
                        chord_ += 10;
                    } else {
                        hdl.push_back(HDegree(d, -1, HDegreeType::ADD));
                    }
                }
            }
            if (!degree.empty()) {
                xml_degrees_.push_back(degree);
            }
        }
        // eat trailing parens and commas
        while (i < len) {
            const auto step = s.decode_at(i);
            const Char ch(step.cp);
            if (!trailing.contains(ch)) {
                break;
            }
            add_token(String(ch), ChordTokenClass::MODIFIER);
            i += step.len;
        }
        add_pending = false;
        sus_pending = false;
    }
    if (!syntax_only) {
        chord_.add(hdl);
        // fix "add" / "alt" conflicts
        // so add9,altb9 -> addb9
        loia::Vec<String> alt_list;
        for (const String &deg : xml_degrees_) {
            if (deg.contains("alt")) {
                alt_list.push_back(deg);
            }
        }
        for (const String &d : alt_list) {
            String unalt(d);
            unalt.replace("altb", "add").replace("alt#", "add");
            if (muse::remove(xml_degrees_, unalt)) {
                String alt(d);
                alt.replace("alt", "add");
                size_t i1 = muse::index_of(xml_degrees_, d);
                if (i1 != muse::nidx) {
                    xml_degrees_[i1] = alt;
                }
            }
        }
    }

    // construct handle
    if (!modifier_list_.empty()) {
        loia::Vec<String> sorted_modifiers = modifier_list_;
        std::sort(sorted_modifiers.begin(), sorted_modifiers.end());
        modifiers_ = "<" + muse::join_strings(sorted_modifiers, loia::StrView("><")) + ">";
    }
    handle_ = "<" + quality_ + "><" + extension_ + ">" + modifiers_;

    // force <minor><7><b5> to export as half-diminished
    if (!syntax_only && handle_ == "<minor><7><b5>") {
        xml_kind_ = "half-diminished";
        xml_text_ = s;
        xml_degrees_.clear();
    }
    if (MScore::debug_mode) {
        LOGD("parse: source = <%s>, handle = %s", muPrintable(s), muPrintable(handle_));
        if (!syntax_only) {
            LOGD("parse: HChord = <%s> (%d)", muPrintable(chord_.voicing()), chord_.get_keys());
            LOGD("parse: xmlKind = <%s>, text = <%s>", muPrintable(xml_kind_), muPrintable(xml_text_));
            LOGD("parse: xmlSymbols = %s, xmlParens = %s", muPrintable(xml_symbols_), muPrintable(xml_parens_));
            LOGD("parse: xmlDegrees = <%s>", muPrintable(muse::join_strings(xml_degrees_, loia::StrView(","))));
        }
    }
    return parseable_;
}

//---------------------------------------------------------
//   fromXml
//---------------------------------------------------------

String ParsedChord::from_xml(const String &raw_kind, const String &raw_kind_text, const String &use_symbols, const String &use_parens,
                             const std::vector<HDegree> &dl, const ChordList *cl) {
    String kind = raw_kind;
    String kind_text = raw_kind_text;
    bool syms = (use_symbols == "yes");
    bool parens = (use_parens == "yes");
    bool implied = false;
    bool extend = false;
    int extension = 0;
    parseable_ = true;
    understandable_ = true;

    // get quality info from kind
    if (kind == "major-minor") {
        quality_ = "minor";
        modifier_list_.push_back("major7");
        extend = true;
    } else if (kind.contains("major")) {
        quality_ = "major";
        if (kind == "major" || kind == "major-sixth") {
            implied = true;
        }
    } else if (kind.contains("minor")) {
        quality_ = "minor";
    } else if (kind.contains("dominant")) {
        quality_ = "dominant";
        implied = true;
        extension = 7;
    } else if (kind == "augmented-seventh") {
        quality_ = "augmented";
        extension = 7;
        extend = true;
    } else if (kind == "augmented") {
        quality_ = "augmented";
    } else if (kind == "half-diminished") {
        quality_ = "half-diminished";
        if (syms) {
            extension = 7;
            extend = true;
        }
    } else if (kind == "diminished-seventh") {
        quality_ = "diminished";
        extension = 7;
    } else if (kind == "diminished") {
        quality_ = "diminished";
    } else if (kind == "suspended-fourth") {
        quality_ = "major";
        implied = true;
        modifier_list_.push_back("sus4");
    } else if (kind == "suspended-second") {
        quality_ = "major";
        implied = true;
        modifier_list_.push_back("sus2");
    } else if (kind == "power") {
        quality_ = "major";
        implied = true;
        extension = 5;
    } else if (kind == "pedal") {
        // Ignore, assume major
        quality_ = "major";
        implied = true;
    } else {
        quality_ = kind;
    }

    // get extension info from kind
    if (kind.contains("seventh")) {
        extension = 7;
    } else if (kind.contains("ninth")) {
        extension = 9;
    } else if (kind.contains("11th")) {
        extension = 11;
    } else if (kind.contains("13th")) {
        extension = 13;
    } else if (kind.contains("sixth")) {
        extension = 6;
    }

    // get modifier info from degree list
    for (const HDegree &d : dl) {
        String mod;
        int v = d.value();
        switch (d.type()) {
            case HDegreeType::ADD:
            case HDegreeType::ALTER:
                switch (d.alter()) {
                    case -1: mod = "b"; break;
                    case 1: mod = "#"; break;
                    case 0: mod = "add"; break;
                }
                break;
            case HDegreeType::SUBTRACT: mod = "no"; break;
            case HDegreeType::UNDEF:
            default: break;
        }
        mod += String::number(v);
        if (mod == "add7" && kind.contains("suspended")) {
            quality_ = "dominant";
            implied = true;
            extension = 7;
            extend = true;
            mod = "";
        } else if (mod == "add#7" && kind.contains("suspended")) {
            quality_ = "major";
            implied = false;
            extension = 7;
            extend = true;
            mod = "";
        } else if (mod == "add9" && extend) {
            if (extension < 9) {
                extension = 9;
            }
            mod = "";
        } else if (mod == "add11" && extend) {
            if (extension < 11) {
                extension = 11;
            }
            mod = "";
        } else if (mod == "add13" && extend) {
            extension = 13;
            mod = "";
        } else if (mod == "add9" && kind.contains("sixth")) {
            extension = 69;
            mod = "";
        }
        if (!mod.empty()) {
            modifier_list_.push_back(mod);
        }
    }
    // convert no3,add[42] into sus[42]
    size_t no3 = muse::index_of(modifier_list_, String("no3"));
    if (no3 != muse::nidx) {
        size_t addn = muse::index_of(modifier_list_, String("add4"));
        if (addn == muse::nidx) {
            addn = muse::index_of(modifier_list_, String("add2"));
        }
        if (addn != muse::nidx) {
            String &s = modifier_list_[addn];
            s.replace("add", "sus");
            modifier_list_.erase(modifier_list_.begin() + no3);
        }
    }
    // convert kind=minor-seventh, degree=altb5 to kind=half-diminished (suppression of degree=altb comes later)
    if (kind == "minor-seventh" && modifier_list_.size() == 1 && modifier_list_.front() == "b5") {
        kind = "half-diminished";
    }
    // force parens where necessary)
    if (!parens && extension == 0 && !modifier_list_.empty()) {
        String first_mod = modifier_list_.front();
        if (!first_mod.empty() && (first_mod.starts_with('#') || first_mod.starts_with('b'))) {
            parens = true;
        }
    }

    // record extension
    if (extension) {
        extension_ = String::number(extension);
    }

    // validate kindText
    if (!kind_text.empty() && kind != "none" && kind != "other") {
        ParsedChord validate;
        validate.parse(kind_text, cl, false);
        // kindText should parse to produce same kind, no degrees
        if (validate.xml_kind_ != kind || !validate.xml_degrees_.empty()) {
            kind_text = "";
        }
    }

    // construct name & handle
    name_ = "";
    if (!kind_text.empty()) {
        if (!extension_.empty() && kind.contains("suspended")) {
            name_ += extension_;
        }
        name_ += kind_text;
        if (extension == 69) {
            name_ += "9";
        }
    } else if (implied) {
        name_ = extension_;
    } else {
        if (quality_ == "major") {
            name_ = syms ? "^" : "maj";
        } else if (quality_ == "minor") {
            name_ = syms ? "-" : "m";
        } else if (quality_ == "augmented") {
            name_ = syms ? "+" : "aug";
        } else if (quality_ == "diminished") {
            name_ = syms ? "o" : "dim";
        } else if (quality_ == "half-diminished") {
            name_ = syms ? "0" : "m7b5";
        } else {
            name_ = quality_;
        }
        name_ += extension_;
    }
    if (parens) {
        name_ += "(";
    }
    for (String mod : modifier_list_) {
        mod.replace("major", "maj");
        if (!kind_text.empty() && kind.contains("suspended") && mod.starts_with("sus")) {
            continue;
        } else if (!kind_text.empty() && kind == "major-minor" && mod.starts_with("maj")) {
            continue;
        }
        name_ += mod;
    }
    if (parens) {
        name_ += ")";
    }

    // parse name to construct handle & tokenList
    parse(name_, cl, true);

    // record original MusicXML
    xml_kind_ = kind;
    xml_text_ = kind_text;
    xml_symbols_ = use_symbols;
    xml_parens_ = use_parens;
    for (const HDegree &d : dl) {
        if (kind == "half-diminished" && d.type() == HDegreeType::ALTER && d.alter() == -1 && d.value() == 5) {
            continue;
        }
        xml_degrees_.push_back(d.text());
    }

    return name_;
}

//---------------------------------------------------------
//   position
//---------------------------------------------------------

double ChordList::position(const loia::Vec<String> &names, bool stack_modifiers, bool super_script, ChordTokenClass ctc,
                           size_t modifier_idx, size_t nmodifiers) const {
    String name = names.empty() ? "" : names.front();
    switch (ctc) {
        case ChordTokenClass::EXTENSION: return eadjust_;
        case ChordTokenClass::MODIFIER: {
            double y_adj = 0.0;
            if (super_script) {
                // Fake superscript by aligning with capheight
                y_adj += 0.15;
            } else if (stack_modifiers && nmodifiers > 1) {
                static constexpr double line_spacing = 0.4;          // Space between modifiers in units of modiferHeight
                const double modifier_height = mmag_ * stackedmmag_; // Modifier height in units of root capheight
                const double stack_height =
                    (nmodifiers * modifier_height) + ((nmodifiers - 1) * modifier_height *
                                                      line_spacing); // Height of total modifier stack (bottom baseline to top capheight)
                const double base = stack_height / 2;                // Baseline of bottom modifier in the stack
                y_adj += base - modifier_idx * modifier_height * (1 + line_spacing);
            }

            if (!name.is_empty()) {
                y_adj += madjust_;
            }
            return y_adj;
        }
        default: return 0.0;
    }
}

//---------------------------------------------------------
//   renderList
//---------------------------------------------------------

const std::vector<RenderActionPtr> &ParsedChord::render_list(const ChordList *cl, bool stacked) {
    // generate anew on each call,
    // in case chord list has changed since last time
    if (!render_list_.empty()) {
        render_list_.clear();
    }

    if (token_list_.empty()) {
        return render_list_;
    }

    size_t mod_idx = 0;
    const size_t mod_list_size = modifier_list_.size();
    const size_t final_mod_idx = mod_list_size > 0 ? mod_list_size - 1 : 0;
    const bool stack_modifiers_enabled = modifier_list_.size() > 1 && stacked;
    const bool super_script_enabled = !stack_modifiers_enabled && cl->chord_preset() == ChordStylePreset::JAZZ;

    // Special stack layout if there is a single 'add' or 'sus' with multiple degrees
    // Standard stack layout if there is only one
    bool stack_sus_or_add = false;
    for (const String &mod : modifier_list_) {
        if (!(stack_modifiers_enabled || super_script_enabled) || !(mod.contains("sus") || mod.contains("add"))) {
            continue;
        }
        if (!stack_sus_or_add) {
            stack_sus_or_add = true;
        } else {
            stack_sus_or_add = false;
            break;
        }
    }

    bool adjust = cl ? cl->auto_adjust() : false;
    bool first_modifier_token = true;
    bool closing_paren_pending = false;
    for (auto tok_it = token_list_.begin(); tok_it != token_list_.end(); tok_it++) {
        const ChordToken &tok = *tok_it;
        const String n = tok.names.front();
        if ((n == "/" || n == "," || n == "\\" || n == " ") &&
            (stack_sus_or_add || (stack_modifiers_enabled && tok.token_class == ChordTokenClass::MODIFIER))) {
            continue;
        }

        const bool tok_is_sus_or_add = n == "sus" || n == "add";
        const bool stack_modifier = stack_modifiers_enabled && !(stack_sus_or_add && tok_is_sus_or_add);
        const bool super_script_modifier = super_script_enabled && !(stack_sus_or_add && tok_is_sus_or_add);
        String cur_mod = (modifier_list_.size() > 1 && mod_idx < modifier_list_.size()) ? modifier_list_[mod_idx] : "";
        if (stack_sus_or_add && stack_modifier && mod_idx == 0) {
            String degrees;
            degrees.reserve(cur_mod.size());
            for (size_t i = 0; i < cur_mod.size();) {
                const String tail = cur_mod.mid(i);
                if (tail.starts_with("sus") || tail.starts_with("add")) {
                    i += 3;
                } else {
                    const auto step = cur_mod.decode_at(i);
                    degrees.append(Char(step.cp));
                    i += step.len;
                }
            }
            cur_mod = degrees;
        }
        const bool modifier_end = cur_mod.ends_with(n) && mod_idx < final_mod_idx;

        std::vector<RenderActionPtr> rl;
        std::vector<ChordToken> defined_tokens;
        bool found = false;
        // potential definitions for token
        if (cl) {
            for (const ChordToken &ct : cl->chord_token_list) {
                for (const String &ctn : ct.names) {
                    if (ctn == n) {
                        defined_tokens.push_back(ct);
                    }
                }
            }
        }
        // find matching class, fallback on ChordTokenClass::ALL
        ChordTokenClass ctc = ChordTokenClass::ALL;
        for (const ChordToken &matching_tok : defined_tokens) {
            if (tok.token_class == matching_tok.token_class) {
                rl = matching_tok.render_list;
                ctc = tok.token_class;
                found = true;
                break;
            } else if (matching_tok.token_class == ChordTokenClass::ALL) {
                rl = matching_tok.render_list;
                found = true;
            }
        }

        // build render list
        // check for adjustments
        const size_t remaining_mods = final_mod_idx > mod_idx ? final_mod_idx - mod_idx : 0;
        double y_adjust = adjust ? cl->position(tok.names, stack_modifier, super_script_modifier, ctc, remaining_mods, mod_list_size) : 0.0;

        // Modifier behaviour
        if (tok.token_class == ChordTokenClass::MODIFIER) {
            // Stop adjusting when first non-adjusted modifier found
            if (real_is_null(y_adjust) && !(stack_sus_or_add && tok_is_sus_or_add)) {
                adjust = false;
            }

            // This is the first modifier. Discount subsequent items from horizontal alignment
            if (cl->exclude_mods_h_align() && mod_idx == 0) {
                render_list_.emplace_back(new RenderActionStopHAlign());
            }

            // Jazz superscript
            if (super_script_modifier) {
                // Set scale
                render_list_.emplace_back(new RenderActionScale(cl->stacked_modifier_mag()));
                // Move to x-height
                render_list_.emplace_back(new RenderActionPush());
                render_list_.emplace_back(new RenderActionMoveXHeight(true));
            }

            // Stacked modifiers
            if (stack_modifier) {
                // Pad modifier stack before
                if (first_modifier_token) {
                    render_list_.emplace_back(new RenderActionMove(0.15, 0));
                    first_modifier_token = false;
                }

                // Check if the next token is a closing paren
                // Delay starting a new line until after the paren
                // (parens are excluded from the modifier string)
                const auto &next_tok_it = std::next(tok_it);
                if (next_tok_it != token_list_.end() && modifier_end) {
                    const ChordToken &next_tok = *next_tok_it;
                    if (next_tok.names.front() == ")") {
                        closing_paren_pending = true;
                    }
                }

                auto starts_with_acc = [](const String &s) -> bool { return s.starts_with("b") || s.starts_with("#"); };
                auto starts_with_sus_or_add = [](const String &s) -> bool { return s.starts_with("sus") || s.starts_with("add"); };
                // Align vertically stacked modifier's x position by pushing it at the start of every modifier and popping at the end
                // Make sure degrees are aligned when there are accidentals
                // -- nextMod now searches to the end of modifierList to support stacks of 3+ modifiers
                auto it = std::find_if(modifier_list_.begin() + (mod_idx + 1), modifier_list_.end(),
                                       [&starts_with_acc](const String &s) { return starts_with_acc(s); });
                const String &next_mod = (it != modifier_list_.end()) ? *it : "";
                bool next_mod_starts_with_acc = (it != modifier_list_.end());
                bool cur_mod_starts_with_acc = starts_with_acc(cur_mod);
                bool n_is_acc = starts_with_acc(n);
                bool cur_mod_starts_with_sus_or_add = starts_with_sus_or_add(cur_mod);
                bool n_is_sus_or_add = starts_with_sus_or_add(n);
                bool n_is_paren = (n == "(") || (n == ")");

                if (cur_mod_starts_with_sus_or_add) { // Align sus or add left
                    if (n_is_sus_or_add) {
                        render_list_.emplace_back(new RenderActionPush());
                    }
                } else if (n_is_acc &&
                           next_mod_starts_with_acc) { // current line has accidental, next line has accidental -> push before accidental
                    render_list_.emplace_back(new RenderActionPush());
                } else if (!cur_mod_starts_with_acc &&
                           !next_mod_starts_with_acc) { // current line has no accidental, next line has no accidental -> push before degree
                    render_list_.emplace_back(new RenderActionPush());
                } else if (cur_mod_starts_with_acc && !next_mod_starts_with_acc &&
                           !n_is_acc) { // current line has accidental, next line has no accidental ->  push before degree
                    render_list_.emplace_back(new RenderActionPush());
                } else if (!cur_mod_starts_with_acc && next_mod_starts_with_acc &&
                           !n_is_paren) { // current line has no accidental, next line has accidental -> push before degree
                    render_list_.emplace_back(new RenderActionPush()); // and move by next line's accidental's width to align
                    String next_acc = without_digits(next_mod);
                    // Apply scaling and use renderList to match the behavior of standard accidental rendering
                    render_list_.emplace_back(new RenderActionScale(cl->stacked_modifier_mag()));
                    const ChordToken acc_tok = cl->token(next_acc, ChordTokenClass::MODIFIER);
                    if (acc_tok.is_valid()) {
                        for (const RenderActionPtr &a : acc_tok.render_list) {
                            if (a->action_type() == RenderAction::RenderActionType::SET) {
                                render_list_.emplace_back(new RenderActionMoveTextWidth("s" + next_acc));
                            } else {
                                render_list_.emplace_back(a);
                            }
                        }
                    }
                    render_list_.emplace_back(new RenderActionScale(1 / cl->stacked_modifier_mag()));
                }

                // Set scale
                render_list_.emplace_back(new RenderActionScale(cl->stacked_modifier_mag()));
                // Move to x-height
                render_list_.emplace_back(new RenderActionPush());
                render_list_.emplace_back(new RenderActionMoveXHeight(true));
            }
        }

        if (!real_is_null(y_adjust)) {
            render_list_.emplace_back(new RenderActionMove(0.0, y_adjust));
        }
        if (found) {
            render_list_.insert(render_list_.end(), rl.begin(), rl.end());
        } else {
            // no definition for token, so render as literal
            render_list_.emplace_back(new RenderActionSet(tok.names.front()));
        }
        // Reset adjust
        if (!real_is_null(y_adjust)) {
            render_list_.emplace_back(new RenderActionMove(0.0, -y_adjust));
        }

        if (tok.token_class == ChordTokenClass::MODIFIER && !n.empty() && super_script_modifier) {
            render_list_.emplace_back(new RenderActionPopY());
            render_list_.emplace_back(new RenderActionScale(1 / cl->stacked_modifier_mag()));
        }

        // Stacked modifiers
        if (tok.token_class == ChordTokenClass::MODIFIER && !n.empty() && stack_modifier) {
            // Reset move to x-height
            render_list_.emplace_back(new RenderActionPopY());
            // Reset scale
            render_list_.emplace_back(new RenderActionScale(1 / cl->stacked_modifier_mag()));
            if (modifier_end != closing_paren_pending) {
                mod_idx++;
                closing_paren_pending = false;

                // Restore x position
                render_list_.emplace_back(new RenderActionPopX());
            }
        }
    }

    return render_list_;
}

//---------------------------------------------------------
//   addToken
//---------------------------------------------------------

void ParsedChord::add_token(String s, ChordTokenClass tc) {
    if (s.empty()) {
        return;
    }
    ChordToken tok;
    tok.names.push_back(s);
    tok.token_class = tc;
    token_list_.push_back(tok);
}

//---------------------------------------------------------
//   ChordDescription
//    this form is used when reading from file
//    a private id is assigned for id = 0
//---------------------------------------------------------

ChordDescription::ChordDescription(int i) {
    if (!i) {
        //            i = --(cl->privateID);
        i = --ChordList::private_id;
    }
    id = i;
    generated = false;
    render_list_generated = false;
    export_ok = true;
}

//---------------------------------------------------------
//   ChordDescription
//    this form is used when generating from name
//    a private id is always assigned
//---------------------------------------------------------

ChordDescription::ChordDescription(const String &name) {
    id = --ChordList::private_id;
    generated = true;
    names.push_back(name);
    render_list_generated = false;
    export_ok = false;
}

//---------------------------------------------------------
//   complete
//    generate missing renderList and semantic (Xml) info
//---------------------------------------------------------

void ChordDescription::complete(ParsedChord *pc, const ChordList *cl) {
    ParsedChord temp_pc;
    if (!pc) {
        // generate parsed chord for its rendering & semantic (xml) info
        pc = &temp_pc;
        String n;
        if (!names.empty()) {
            n = names.front();
        }
        pc->parse(n, cl);
    }
    parsed_chords.push_back(*pc);
    if (render_list.empty() || render_list_stacked.empty() || render_list_generated) {
        render_list = pc->render_list(cl, false);
        render_list_stacked = pc->render_list(cl, true);
        render_list_generated = true;
    }
    if (xml_kind.empty()) {
        xml_kind = pc->xml_kind();
        xml_degrees = pc->xml_degrees();
    }
    // these fields are not read from chord description files
    // so get them from the parsed representation in all cases
    xml_text = pc->xml_text();
    xml_symbols = pc->xml_symbols();
    xml_parens = pc->xml_parens();
    if (chord.get_keys() == 0) {
        chord = HChord(pc->keys());
    }
    quality_ = pc->quality();
}

//---------------------------------------------------------
//   read
//---------------------------------------------------------

void ChordDescription::read(XmlReader &e, int msc_version) {
    int ni = 0;
    id = e.attribute("id").to_int();
    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "name") {
            String n = e.read_text();
            // stack names for this file on top of the list
            names.insert(names.begin() + ni++, n);
        } else if (tag == "xml") {
            xml_kind = e.read_text();
        } else if (tag == "degree") {
            xml_degrees.push_back(e.read_text());
        } else if (tag == "voicing") {
            chord = HChord(e.read_text());
        } else if (tag == "render") {
            read_render_list(e.read_text(), render_list, msc_version);
            render_list_generated = false;
        } else {
            e.unknown();
        }
    }
}

//---------------------------------------------------------
//   write
//---------------------------------------------------------

void ChordDescription::write(XmlWriter &xml) const {
    if (generated && !export_ok) {
        return;
    }
    if (id > 0) {
        xml.start_element("chord", {{"id", id}});
    } else {
        xml.start_element("chord");
    }
    for (const String &s : names) {
        xml.tag("name", s);
    }
    xml.tag("xml", xml_kind);
    xml.tag("voicing", chord.voicing());
    for (const String &s : xml_degrees) {
        xml.tag("degree", s);
    }
    write_render_list(xml, render_list, "render");
    xml.end_element();
}

//---------------------------------------------------------
//   ChordList
//---------------------------------------------------------

int ChordList::private_id = -1000;

//---------------------------------------------------------
//   configureAutoAdjust
//---------------------------------------------------------

void ChordList::configure_auto_adjust(double emag, double eadjust, double mmag, double madjust, double stackedmmag, bool stack_modifiers,
                                      bool exclude_mods_h_align, String symbol_font, const ChordStylePreset &preset) {
    stack_modifiers_ = stack_modifiers;
    exclude_mods_h_align_ = exclude_mods_h_align;
    emag_ = emag;
    eadjust_ = eadjust;
    mmag_ = mmag;
    stackedmmag_ = stackedmmag;
    madjust_ = madjust;
    symbol_text_font_ = symbol_font;
    chord_preset_ = preset;
}

//---------------------------------------------------------
//   read
//---------------------------------------------------------

void ChordList::read(XmlReader &e, int msc_version) {
    int font_idx = static_cast<int>(fonts.size());
    auto_adjust_ = false;
    while (e.read_next_start_element()) {
        const loia::StrView tag(e.name());
        if (tag == "font") {
            ChordFont f;
            f.family = e.attribute("family", "default");
            if (f.family == "MuseJazz") {
                f.family = "MuseJazz Text";
            } else if (f.family == "ScoreText") {
                f.family = symbol_text_font_;
                f.music_symbol_text = true;
            }
            f.mag = 1.0;
            f.font_class = e.attribute("class");
            while (e.read_next_start_element()) {
                if (e.name() == "sym") {
                    ChordSymbol cs;
                    cs.font_idx = font_idx;
                    cs.name = e.attribute("name");
                    cs.value = e.attribute("value");
                    String code = e.attribute("code");
                    String sym_class = e.attribute("class");
                    if (!code.empty()) {
                        bool ok = true;
                        char32_t val = code.to_u_int(&ok, 0);
                        if (!ok && msc_version >= 400 && msc_version < 440) {
                            val = code.to_u_int(&ok, 16);
                        }
                        if (!ok) {
                            cs.code = Char();
                            cs.value = code;
                        } else if (val >= 0x10000) {
                            cs.code = Char();
                            cs.value = String::from_ucs4(val);
                        } else {
                            cs.code = val;
                            cs.value = String(cs.code);
                        }
                    } else {
                        cs.code = Char();
                    }
                    if (cs.value.empty()) {
                        cs.value = cs.name;
                    }
                    cs.name = sym_class + cs.name;
                    symbols_.insert({cs.name, cs});
                    e.read_next();
                } else if (e.name() == "mag") {
                    f.mag = e.read_double();
                } else {
                    e.unknown();
                }
            }
            if (auto_adjust_) {
                if (f.font_class == "extension") {
                    f.mag *= emag_;
                } else if (f.font_class == "modifier") {
                    f.mag *= mmag_;
                }
            }
            fonts.push_back(f);
            ++font_idx;
        } else if (tag == "autoAdjust") {
            String nmag = e.attribute("mag");
            if (!nmag.empty()) {
                nmag_ = nmag.to_double();
            }
            String nadjust = e.attribute("adjust");
            if (!nadjust.empty()) {
                nadjust_ = nadjust.to_double();
            }
            auto_adjust_ = e.read_bool();
        } else if (tag == "token") {
            ChordToken t;
            t.read(e, msc_version);
            chord_token_list.push_back(t);
        } else if (tag == "chord") {
            int id = e.int_attribute("id");
            // if no id attribute (id == 0), then assign it a private id
            // user chords that match these ChordDescriptions will be treated as normal recognized chords
            // except that the id will not be written to the score file
            ChordDescription cd(id);
            if (id) {
                if (auto it = find(id); it != end()) {
                    cd = loia::move(*it->second);
                    erase(it);
                }
            }

            // record updated id
            id = cd.id;
            // read rest of description
            cd.read(e, msc_version);
            // restore updated id
            cd.id = id;
            // throw away previously parsed chords
            cd.parsed_chords.clear();
            // generate any missing info (including new parsed chords)
            cd.complete(0, this);
            // add to list
            emplace(id, loia::make_box<ChordDescription>(loia::move(cd)));
        } else if (tag == "renderRoot") {
            read_render_list(e.read_text(), render_list_root, msc_version);
        } else if (tag == "renderFunction") {
            read_render_list(e.read_text(), render_list_function, msc_version);
        } else if ((tag == "renderBase" && msc_version < 460) || tag == "renderBass") {
            read_render_list(e.read_text(), render_list_bass, msc_version);
        } else if (tag == "renderBassOffset") {
            read_render_list(e.read_text(), render_list_bass_offset, msc_version);
        } else {
            e.unknown();
        }
    }
}

//---------------------------------------------------------
//   write
//---------------------------------------------------------

void ChordList::write(XmlWriter &xml) const {
    using SymbolBucket = std::vector<const ChordSymbol *>;
    auto *budget = active_write_budget;
    if (budget && !budget->charge(static_cast<uint64_t>(fonts.size()) * sizeof(SymbolBucket))) throw WriteBudgetStop{};
    std::vector<SymbolBucket> symbols_by_font(fonts.size());
    for (const auto &[name, symbol] : symbols_) {
        if (budget && !budget->charge(2 * sizeof(const ChordSymbol *))) throw WriteBudgetStop{};
        const auto font_idx = static_cast<std::size_t>(symbol.font_idx);
        if (font_idx < fonts.size()) symbols_by_font[font_idx].push_back(&symbol);
    }
    for (std::size_t font_idx = 0; font_idx < fonts.size(); ++font_idx) {
        if (budget && !budget->poll()) throw WriteBudgetStop{};
        const auto &f = fonts[font_idx];
        xml.start_element("font", {{"id", font_idx}, {"family", f.family}});
        xml.tag("mag", f.mag);
        for (const auto *entry : symbols_by_font[font_idx]) {
            if (budget && !budget->poll()) throw WriteBudgetStop{};
            const auto &s = *entry;
            if (s.code.is_null()) {
                xml.tag("sym", {{"name", s.name}, {"value", s.value}});
            } else {
                xml.tag("sym", {{"name", s.name}, {"code", "0x" + String::number(static_cast<int>(s.code.unicode()), 16)}});
            }
        }
        xml.end_element();
    }
    if (auto_adjust_) {
        xml.tag("autoAdjust", {{"mag", nmag_}, {"adjust", nadjust_}});
    }
    for (const ChordToken &t : chord_token_list) {
        if (budget && !budget->poll()) throw WriteBudgetStop{};
        t.write(xml);
    }
    if (!render_list_root.empty()) {
        write_render_list(xml, render_list_root, "renderRoot");
    }
    if (!render_list_function.empty()) {
        write_render_list(xml, render_list_function, "renderFunction");
    }
    if (!render_list_bass.empty()) {
        write_render_list(xml, render_list_bass, "renderBass");
    }
    if (!render_list_bass_offset.empty()) {
        write_render_list(xml, render_list_bass_offset, "renderBassOffset");
    }
    for (const auto &p : *this) {
        if (budget && !budget->poll()) throw WriteBudgetStop{};
        const ChordDescription &cd = *p.second;
        cd.write(xml);
    }
}

//---------------------------------------------------------
//   read
//    read Chord List, return false on error
//---------------------------------------------------------

bool ChordList::read(const String &name) {
    if (name.is_empty()) {
        return false;
    }

    const loia::String name_utf8 = name.to_loia_string();
    loia::String path;
    if (loia::path::is_absolute(name_utf8) || name_utf8.view().starts_with(":/")) {
        path = name_utf8;
    } else {
        path = ":/engraving/styles/";
        path.append(name_utf8);
    }

    // default to chords_std.xml
    if (!muse::io::file_system()->exists(path)) {
        path = ":/engraving/styles/chords_std.xml";
    }

    auto data = muse::io::file_system()->read_file(path);
    if (!data) {
        LOGE() << "Cannot open chord description: " << path << ": " << data.error().message;
        return false;
    }

    auto buf = Buffer::opened(IODevice::READ_ONLY, loia::move(*data));
    return read(&buf);
}

bool ChordList::read(IODevice *device) {
    XmlReader e(device);

    while (e.read_next_start_element()) {
        if (e.name() == "museScore") {
            const String version = e.attribute("version");
            const loia::Vec<String> sl = version.split('.');
            const int msc_version = sl.size() == 2 ? sl[0].to_int() * 100 + sl[1].to_int() : 0;
            read(e, msc_version);
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------
//   writeChordList
//---------------------------------------------------------

bool ChordList::write(const String &name) const {
    loia::String path = name.to_loia_string();
    if (loia::path::extension(path).empty()) {
        path.append(".xml");
    }

    auto out_buf = Buffer::opened(IODevice::WRITE_ONLY);
    write(&out_buf);
    out_buf.close();

    const loia::Vec<loia::u8> &bytes = out_buf.data();
    auto res = muse::io::file_system()->write_file(path, bytes);
    if (!res) {
        LOGE() << "failed to write chord list: " << res.error().message;
        return false;
    }

    return true;
}

bool ChordList::write(IODevice *device, bool transaction_snapshot) const {
    XmlWriter xml(device);
    if (transaction_snapshot) {
        xml.set_indent(false);
        xml.set_round_trip_doubles(true);
    }
    xml.start_document();
    xml.start_element("museScore", {{"version", Constants::msc_version_str}});

    write(xml);

    xml.end_element();

    return true;
}

namespace {
void poll_write_budget() {
    if (auto *budget = active_write_budget; budget && !budget->poll()) throw WriteBudgetStop{};
}

void charge_write_budget(std::uint64_t bytes) {
    if (auto *budget = active_write_budget; budget && !budget->charge(bytes)) throw WriteBudgetStop{};
}

// A render program has no spelling for width-only text, a downward x-height move, or an alignment stop.
bool legacy_chord_action(const RenderAction &action) {
    using Type = RenderAction::RenderActionType;
    switch (action.action_type()) {
        case Type::SET: return static_cast<const RenderActionSet &>(action).render_text();
        case Type::MOVEXHEIGHT: return static_cast<const RenderActionMoveXHeight &>(action).up();
        case Type::MOVE:
        case Type::PUSH:
        case Type::POP:
        case Type::NOTE:
        case Type::ACCIDENTAL:
        case Type::SCALE:
        case Type::PAREN: return true;
        case Type::STOPHALIGN: return false;
    }
    return false;
}

bool legacy_chord_actions(const std::vector<RenderActionPtr> &actions) {
    for (const RenderActionPtr &action : actions) {
        poll_write_budget();
        if (!legacy_chord_action(*action)) return false;
    }
    return true;
}

bool legacy_chord_list(const ChordList &list) {
    // Without a root program the legacy loader can replace this list with a preset.
    if (!list.loaded()) return false;
    for (const auto *actions : {&list.render_list_root, &list.render_list_function, &list.render_list_bass, &list.render_list_bass_offset})
        if (!legacy_chord_actions(*actions)) return false;
    for (const ChordToken &token : list.chord_token_list) {
        poll_write_budget();
        if (!legacy_chord_actions(token.render_list)) return false;
    }
    for (const auto &[id, description] : list) {
        poll_write_budget();
        if ((!description->generated || description->export_ok) && !legacy_chord_actions(description->render_list)) return false;
    }
    return true;
}

// The legacy reader sees a magnification at the six significant digits the writer emits.
bool same_written_mag(double left, double right) {
    if (left == right) return true;
    loia::Array<char, loia::kMaxFloatChars> left_buf{};
    loia::Array<char, loia::kMaxFloatChars> right_buf{};
    const auto left_text = loia::to_chars(left_buf.span(), left, loia::FloatFormat::General, 6);
    const auto right_text = loia::to_chars(right_buf.span(), right, loia::FloatFormat::General, 6);
    return left_text && right_text && *left_text == *right_text;
}

bool same_written_font(const ChordFont &left, const ChordFont &right) {
    return left.family == right.family && left.font_class == right.font_class && same_written_mag(left.mag, right.mag);
}

// Callers compare symbols of one name. A coded symbol is written without its value.
bool same_written_symbol(const ChordSymbol &left, const ChordSymbol &right) {
    if (left.code.is_null() || right.code.is_null()) return left.code.is_null() && right.code.is_null() && left.value == right.value;
    return left.code == right.code;
}

// Render lists are compared as programs because distinct action lists can spell the same program.
bool same_written_token(const ChordToken &left, const ChordToken &right) {
    return left.token_class == right.token_class && left.names == right.names &&
           render_program(left.render_list) == render_program(right.render_list);
}

struct Font470 {
    loia::Vec<const ChordSymbol *> symbols;
    bool written = true;
    // The inline reader resolves this family to the musical text font of the style that owns the preset.
    bool score_text = false;
};
} // namespace

struct ChordList::Plan470 {
    // Parallel to ChordList::fonts.
    loia::Vec<Font470> fonts;
    loia::Vec<const ChordToken *> tokens;
    // Programs the preset defines and this list leaves empty.
    bool clear_function = false;
    bool clear_bass = false;
    bool clear_bass_offset = false;
};

bool ChordList::has_470_content() const {
    return custom_chord_list_ && !(empty() && fonts.empty() && symbols_.empty() && chord_token_list.empty() && !loaded() &&
                                   render_list_function.empty() && render_list_bass.empty() && render_list_bass_offset.empty());
}

bool ChordList::plan_470(Plan470 &plan, bool inline_preset_diff, const Score *embedded_excerpt) const {
    if (!legacy_chord_list(*this)) return false;

    charge_write_budget(static_cast<std::uint64_t>(fonts.size()) * sizeof(Font470) +
                        static_cast<std::uint64_t>(chord_token_list.size()) * sizeof(const ChordToken *));
    plan.fonts.resize(fonts.size());
    for (const auto &[name, symbol] : symbols_) {
        charge_write_budget(2 * sizeof(const ChordSymbol *));
        const auto font_idx = static_cast<std::size_t>(symbol.font_idx);
        if (font_idx < fonts.size()) plan.fonts[font_idx].symbols.push_back(&symbol);
    }
    plan.tokens.reserve(chord_token_list.size());
    for (const ChordToken &token : chord_token_list) plan.tokens.push_back(&token);

    return !inline_preset_diff || subtract_470_preset(plan, embedded_excerpt);
}

bool ChordList::subtract_470_preset(Plan470 &plan, const Score *embedded_excerpt) const {
    // The inline reader clears descriptions only. It retains the preset that was loaded before the master
    // Style tag or at excerpt construction.
    const bool embedded = embedded_excerpt && !embedded_excerpt->is_master();
    const MStyle &style = embedded ? embedded_excerpt->master_score()->style() : DefaultStyle::default_style();
    const String file = style.style_st(Sid::CHORD_DESCRIPTION_FILE);
    if (file != "chords_std.xml" && file != "chords_legacy.xml" && file != "chords_jazz.xml") return false;
    const String symbol_font = style.style_st(Sid::MUSICAL_TEXT_FONT);
    ChordList preset;
    preset.check_chord_list(style);

    // A symbol whose font index is out of range is never written, on either side.
    const auto preset_symbol = [&preset](const String &name) -> const ChordSymbol * {
        const auto found = preset.symbols_.find(name);
        if (found == preset.symbols_.end() || static_cast<std::size_t>(found->second.font_idx) >= preset.fonts.size()) return nullptr;
        return &found->second;
    };
    std::size_t missing_symbols = 0;
    for (const auto &[name, symbol] : preset.symbols_) {
        poll_write_budget();
        if (static_cast<std::size_t>(symbol.font_idx) < preset.fonts.size()) ++missing_symbols;
    }

    auto unclaimed_fonts = loia::Vec<bool>::filled(preset.fonts.size(), true);
    std::size_t missing_fonts = preset.fonts.size();
    for (std::size_t font_idx = 0; font_idx < fonts.size(); ++font_idx) {
        const ChordFont &font = fonts[font_idx];
        auto &entry = plan.fonts[font_idx];
        std::size_t added_symbols = 0;
        for (const ChordSymbol *symbol : entry.symbols) {
            poll_write_budget();
            const ChordSymbol *stock = preset_symbol(symbol->name);
            if (!stock) {
                entry.symbols[added_symbols++] = symbol;
                continue;
            }
            if (!same_written_symbol(*symbol, *stock) || !same_written_font(font, preset.fonts[stock->font_idx])) return false;
            --missing_symbols;
        }
        entry.symbols.resize(added_symbols);

        // The reader appends every inline font, so each preset font can stand in for one identical font only.
        std::size_t inherited = 0;
        while (inherited < preset.fonts.size() && !(unclaimed_fonts[inherited] && same_written_font(font, preset.fonts[inherited]))) {
            poll_write_budget();
            ++inherited;
        }
        const bool inherited_font = inherited < preset.fonts.size();
        if (inherited_font) {
            unclaimed_fonts[inherited] = false;
            --missing_fonts;
        }
        if (inherited_font && entry.symbols.empty()) {
            entry.written = false;
        } else {
            entry.score_text = font.music_symbol_text && font.family == symbol_font;
        }
    }

    auto unclaimed_tokens = loia::Vec<bool>::filled(preset.chord_token_list.size(), true);
    std::size_t missing_tokens = preset.chord_token_list.size();
    std::size_t added_tokens = 0;
    for (const ChordToken *token : plan.tokens) {
        bool inherited = false;
        for (const String &name : token->names) {
            bool shadowed = false;
            for (std::size_t stock_idx = 0; stock_idx < preset.chord_token_list.size(); ++stock_idx) {
                poll_write_budget();
                const ChordToken &stock = preset.chord_token_list[stock_idx];
                if (!muse::contains(stock.names, name)) continue;
                if (!same_written_token(*token, stock)) {
                    shadowed |= token->token_class == stock.token_class || token->token_class == ChordTokenClass::ALL ||
                                stock.token_class == ChordTokenClass::ALL;
                    continue;
                }
                inherited = true;
                // A repeated token stays inherited after an earlier copy claimed its preset twin.
                if (!unclaimed_tokens[stock_idx]) continue;
                unclaimed_tokens[stock_idx] = false;
                --missing_tokens;
                break;
            }
            if (inherited) break;
            // A preset token keeps answering for a name unless the inline token has a distinct class.
            if (shadowed) return false;
        }
        if (!inherited) plan.tokens[added_tokens++] = token;
    }
    plan.tokens.resize(added_tokens);

    // Omitted entries would reappear from the preloaded preset.
    if (missing_symbols != 0 || missing_fonts != 0 || missing_tokens != 0) return false;
    plan.clear_function = render_list_function.empty() && !preset.render_list_function.empty();
    plan.clear_bass = render_list_bass.empty() && !preset.render_list_bass.empty();
    plan.clear_bass_offset = render_list_bass_offset.empty() && !preset.render_list_bass_offset.empty();
    return true;
}

loia::Optional<loia::String> ChordList::validate_470(bool inline_preset_diff, const Score *embedded_excerpt) const {
    if (!has_470_content()) return loia::nullopt;
    if (!legacy_chord_list(*this)) return loia::String("custom chord list render actions or missing root program");
    if (!inline_preset_diff) return loia::nullopt;
    Plan470 plan;
    if (!plan_470(plan, true, embedded_excerpt)) return loia::String("inline custom chord list conflicting with the 4.7.6 preset");
    return loia::nullopt;
}

bool ChordList::valid_470(bool inline_preset_diff, const Score *embedded_excerpt) const {
    return !validate_470(inline_preset_diff, embedded_excerpt).has_value();
}

bool ChordList::write_470(XmlWriter &xml, bool inline_preset_diff, const Score *embedded_excerpt) const {
    if (!has_470_content()) return true;
    Plan470 plan;
    if (!plan_470(plan, inline_preset_diff, embedded_excerpt)) return false;

    if (inline_preset_diff) {
        xml.start_element("ChordList");
    } else {
        xml.start_document();
        xml.start_element("museScore", {{"version", "4.70"}});
    }
    for (std::size_t font_idx = 0; font_idx < fonts.size(); ++font_idx) {
        poll_write_budget();
        const auto &entry = plan.fonts[font_idx];
        if (!entry.written) continue;
        const ChordFont &font = fonts[font_idx];
        // The archive loader reads its sidecar before configuring the ScoreText alias, so only inline fonts use it.
        XmlWriter::Attributes attrs{{"id", font_idx}, {"family", entry.score_text ? String("ScoreText") : font.family}};
        if (!font.font_class.empty()) attrs.push_back({"class", font.font_class});
        xml.start_element("font", attrs);
        xml.tag("mag", font.mag);
        for (const ChordSymbol *symbol : entry.symbols) {
            poll_write_budget();
            if (symbol->code.is_null()) {
                xml.tag("sym", {{"name", symbol->name}, {"value", symbol->value}});
            } else {
                xml.tag("sym", {{"name", symbol->name}, {"code", "0x" + String::number(static_cast<int>(symbol->code.unicode()), 16)}});
            }
        }
        xml.end_element();
    }
    if (auto_adjust_) {
        // The legacy reader takes the flag from the element text. It scales only fonts that follow this
        // element, and the magnifications above are already adjusted.
        const XmlWriter::Attributes attrs{{"mag", nmag_}, {"adjust", nadjust_}};
        xml.tag("autoAdjust", attrs, 1);
    }
    for (const ChordToken *token : plan.tokens) {
        poll_write_budget();
        token->write(xml);
    }
    if (!render_list_root.empty()) write_render_list(xml, render_list_root, "renderRoot");
    if (!render_list_function.empty()) write_render_list(xml, render_list_function, "renderFunction");
    if (!render_list_bass.empty()) write_render_list(xml, render_list_bass, "renderBass");
    if (!render_list_bass_offset.empty()) write_render_list(xml, render_list_bass_offset, "renderBassOffset");
    for (const auto &[id, description] : *this) {
        poll_write_budget();
        description->write(xml);
    }
    // An empty element overrides a program the reader kept from the preset.
    if (plan.clear_function) xml.tag("renderFunction");
    if (plan.clear_bass) xml.tag("renderBass");
    if (plan.clear_bass_offset) xml.tag("renderBassOffset");
    xml.end_element();
    return true;
}

loia::Optional<loia::String> ChordList470Validator::operator()(const Score &score, const write::Write470Features &) const {
    const bool top_level = &score == selected;
    return score.chord_list()->validate_470(!(top_level && sidecar), top_level ? nullptr : &score);
}

//---------------------------------------------------------
//   loaded
//---------------------------------------------------------

bool ChordList::loaded() const {
    // track whether a description file has been loaded
    // since chords.xml really doesn't load enough to stand alone,
    // we need a way to track when a "real" chord list has been loaded
    // for lack of anything better, key off renderListRoot
    return !render_list_root.empty();
}

//---------------------------------------------------------
//   unload
//---------------------------------------------------------

void ChordList::unload() {
    clear();
    symbols_.clear();
    fonts.clear();
    render_list_root.clear();
    render_list_bass.clear();
    chord_token_list.clear();
    auto_adjust_ = false;
}

const ChordDescription *ChordList::description(int id) const {
    auto it = this->find(id);
    if (it == this->end()) {
        return nullptr;
    }
    return it->second.get();
}

ChordSymbol ChordList::symbol(const String &s) const { return muse::value(symbols_, s); }

ChordToken ChordList::token(const String &s, ChordTokenClass type) const {
    for (const ChordToken &tok : chord_token_list) {
        if (tok.token_class != type || !muse::contains(tok.names, s)) {
            continue;
        }

        return tok;
    }

    return ChordToken();
}

void ChordList::check_chord_list(const MStyle &style) {
    // make sure we have a chordlist
    if (!loaded()) {
        double emag = style.style_d(Sid::CHORD_EXTENSION_MAG);
        double eadjust = style.style_d(Sid::CHORD_EXTENSION_ADJUST);
        double mmag = style.style_d(Sid::CHORD_MODIFIER_MAG);
        double madjust = style.style_d(Sid::CHORD_MODIFIER_ADJUST);
        double stackedmmag = style.style_d(Sid::CHORD_STACKED_MODIFIER_MAG);
        bool stack_modifiers = style.style_b(Sid::VERTICALLY_STACK_MODIFIERS);
        bool exclude_mods_h_align = style.style_b(Sid::CHORD_ALIGNMENT_EXCLUDE_MODIFIERS);
        String symbol_font = style.style_st(Sid::MUSICAL_TEXT_FONT);
        ChordStylePreset preset = style.style_v(Sid::CHORD_STYLE).value<ChordStylePreset>();
        configure_auto_adjust(emag, eadjust, mmag, madjust, stackedmmag, stack_modifiers, exclude_mods_h_align, symbol_font, preset);

        if (style.value(Sid::CHORDS_XML_FILE).to_bool()) {
            read("chords.xml");
        }

        read(style.value(Sid::CHORD_DESCRIPTION_FILE).value<String>());
    }
}

//---------------------------------------------------------
//   print
//    only for debugging
//---------------------------------------------------------

void RenderAction::print(RenderActionType type, const String &info) const {
    static const char *names[] = {"SET", "MOVE", "MOVEXHEIGHT", "PUSH", "POP", "NOTE", "ACCIDENTAL", "STOPHALIGN", "SCALE", "PAREN"};
    LOGD("%10s %s", names[int(type)], muPrintable(info));
}

void RenderActionMove::print() const {
    String info = String("%1 %2").arg(vec_.x(), vec_.y());
    RenderAction::print(action_type(), info);
}

void RenderActionSet::print() const {
    String info = String("<%1>").arg(text_);
    RenderAction::print(action_type(), info);
}

void RenderActionPop::print() const {
    String info = String("pop x: %1 pop y: %2").arg(popx_, popy_);
    RenderAction::print(action_type(), info);
}

void RenderActionScale::print() const {
    String info = String("%1").arg(scale_);
    RenderAction::print(action_type(), info);
}

void RenderActionMoveScaled::print() const {
    String info = String("SCALED %1 %2").arg(x(), y());
    RenderAction::print(action_type(), info);
}

void RenderActionMoveXHeight::print() const {
    String info = String("up: %1").arg(up_);
    RenderAction::print(action_type(), info);
}

void RenderActionParen::print() const {
    String info = String("direction: %1").arg(direction() == DirectionH::LEFT ? "left" : "right");
    RenderAction::print(action_type(), info);
}
} // namespace mu::engraving
