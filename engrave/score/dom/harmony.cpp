module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.render;
import engrave.score.editing;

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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace engrave::score {
static const char *fallback_symboltext_font = "Bravura Text";

//---------------------------------------------------------
//   descr
//    look up id in chord list
//    return chord description if found, or null
//---------------------------------------------------------

const ChordDescription *HarmonyInfo::descr() const {
    if (!chord_list()) {
        return nullptr;
    }
    return chord_list()->description(id());
}

//---------------------------------------------------------
//   descr
//    look up name in chord list
//    optionally look up by parsed chord as fallback
//    return chord description if found, or null
//---------------------------------------------------------

const ChordList *HarmonyInfo::chord_list() const { return score_ ? static_cast<const Score *>(score_)->chord_list() : nullptr; }

const ChordDescription *HarmonyInfo::descr(const loia::String &name, const ParsedChord *pc) const {
    const ChordDescription *match = nullptr;
    if (!chord_list()) {
        return nullptr;
    }
    for (const auto &p : *chord_list()) {
        const ChordDescription &cd = *p.second;
        for (const loia::String &s : cd.names) {
            if (s == name) {
                return &cd;
            }
            if (!pc) {
                continue;
            }
            for (const ParsedChord &s_parsed : cd.parsed_chords) {
                if (s_parsed == *pc) {
                    match = &cd;
                }
            }
        }
    }
    // exact match failed, so fall back on parsed match if one was found
    return match;
}

//---------------------------------------------------------
//   getDescription
//    look up id in chord list
//    return chord description if found
//    if not found, and chord is parseable,
//    generate a new chord description
//    and add to chord list
//---------------------------------------------------------

const ChordDescription *HarmonyInfo::get_description() {
    const ChordDescription *cd = descr();
    if (cd && !cd->names.empty()) {
        text_name_ = cd->names.front();
    } else if (!text_name_.empty()) {
        cd = generate_description();
        id_ = cd->id;
    }
    return cd;
}

//---------------------------------------------------------
//   getDescription
//    same but lookup by name and optionally parsed chord
//---------------------------------------------------------

const ChordDescription *HarmonyInfo::get_description(const loia::String &name, const ParsedChord *pc) {
    const ChordDescription *cd = descr(name, pc);
    if (cd) {
        id_ = cd->id;
    } else {
        cd = generate_description();
        id_ = cd->id;
    }
    return cd;
}

//---------------------------------------------------------
//   generateDescription
//    generate new chord description from _textName
//    add to chord list using private id
//---------------------------------------------------------

const ChordDescription *HarmonyInfo::generate_description() {
    ChordDescription cd(text_name_, score_->chord_list()->take_private_id());
    cd.complete(get_parsed_chord(), chord_list());
    // remove parsed chord from description
    // so we will only match it literally in the future
    cd.parsed_chords.clear();
    const int id = cd.id;
    return score_->chord_list()->emplace(id, loia::make_box<ChordDescription>(loia::move(cd))).first->second.get();
}

ParsedChord *HarmonyInfo::get_parsed_chord() {
    if (!parsed_chord_) {
        parsed_chord_ = new ParsedChord();
        parsed_chord_->parse(text_name_, chord_list(), false);
    }
    return parsed_chord_;
}

bool HarmonyInfo::has_modifiers() const { return parsed_chord_ ? parsed_chord_->modifiers().size() > 0 : false; }

loia::String Harmony::display_text() const {
    const Staff *display_staff = staff();
    return is_layout_copy() && display_staff ? harmony_display_name(*this, display_staff->rendered_key(tick())) : display_name();
}

//---------------------------------------------------------
//   harmonyName
//---------------------------------------------------------

loia::String Harmony::harmony_name() const {
    loia::String name;

    if (left_paren()) {
        name = "(";
    }

    for (loia::usize i = 0; i < chords_.size(); i++) {
        const HarmonyInfo *info = chords_[i];
        HChord hc = info->descr() ? info->descr()->chord : HChord();
        loia::String s, r, e, b;

        if (i != 0) {
            name += "|";
        }

        if (harmony_type_ == HarmonyType::STANDARD && tpc_is_valid(info->root_tpc())) {
            NoteSpellingType spelling = style().style_v(Sid::CHORD_SYMBOL_SPELLING).value<NoteSpellingType>();
            r = tpc2name(info->root_tpc(), spelling, root_case_);
        } else if (harmony_type_ == HarmonyType::NASHVILLE && tpc_is_valid(info->root_tpc())) {
            const Staff *st = staff();
            Key key = st ? st->key(tick()) : Key::INVALID;
            r = tpc2_function(info->root_tpc(), key);
        }

        if (!info->text_name().empty()) {
            e = info->text_name();
            if (harmony_type_ != HarmonyType::ROMAN) {
                engrave::base::text_ops::remove_first_char(e, U'=');
            }
        } else if (!degree_list_.empty()) {
            hc.add(degree_list_);
            // try to find the chord in chordList
            const ChordDescription *new_extension = nullptr;
            const ChordList *cl = static_cast<const Score *>(score())->chord_list();
            for (const auto &p : *cl) {
                const ChordDescription &cd = *p.second;
                if (cd.chord == hc && !cd.names.empty()) {
                    new_extension = &cd;
                    break;
                }
            }
            // now determine the chord name
            if (new_extension) {
                e = new_extension->names.front();
            } else {
                // not in table, fallback to using HChord.name()
                r = hc.name(info->root_tpc());
                e = "";
            }
        }

        if (tpc_is_valid(info->bass_tpc())) {
            NoteSpellingType spelling = style().style_v(Sid::CHORD_SYMBOL_SPELLING).value<NoteSpellingType>();
            b = "/" + tpc2name(info->bass_tpc(), spelling, bass_case_);
        }

        s += r + e + b;

        name += s;
    }

    if (right_paren()) {
        name += ")";
    }

    return name;
}

bool Harmony::is_realizable() const {
    if (chords_.empty()) {
        return false;
    }
    for (const HarmonyInfo *info : chords_) {
        if (!tpc_is_valid(info->root_tpc())) {
            return false;
        }
    }
    return true;
}

int Harmony::bass_tpc() const {
    if (chords_.empty()) {
        return Tpc::TPC_INVALID;
    }
    return chords_.front()->bass_tpc();
}

int Harmony::root_tpc() const {
    if (chords_.empty()) {
        return Tpc::TPC_INVALID;
    }
    return chords_.front()->root_tpc();
}

bool Harmony::is_in_fret_box() const {
    EngravingObject *parent = ownership_parent();
    if (!parent) {
        return false;
    }

    if (parent->is_fret_diagram()) {
        return to_fret_diagram(parent)->is_in_fret_box();
    }

    return parent->is_f_box();
}

//---------------------------------------------------------
//   chordSymbolStyle
//---------------------------------------------------------

const ElementStyle chord_symbol_style = ElementStyle::of(
    StyledProperty{Sid::HARMONY_PLACEMENT, Pid::PLACEMENT}, StyledProperty{Sid::MIN_HARMONY_DISTANCE, Pid::MIN_DISTANCE},
    StyledProperty{Sid::CHORD_BASS_NOTE_SCALE, Pid::HARMONY_BASS_SCALE},
    StyledProperty{Sid::HARMONY_VOICE_LITERAL, Pid::HARMONY_VOICE_LITERAL}, StyledProperty{Sid::HARMONY_VOICING, Pid::HARMONY_VOICING},
    StyledProperty{Sid::HARMONY_DURATION, Pid::HARMONY_DURATION});

//---------------------------------------------------------
//   Harmony
//---------------------------------------------------------

Harmony::Harmony(EngravingObject *parent) : TextBase(ElementType::HARMONY, parent, TextStyleType::HARMONY_A, ElementFlag::ON_STAFF) {
    LOIA_DEBUG_ASSERT(!parent || parent->is_segment() || parent->is_fret_diagram() || parent->is_type(ElementType::DUMMY));

    root_case_ = NoteCaseType::CAPITAL;
    bass_case_ = NoteCaseType::CAPITAL;
    harmony_type_ = HarmonyType::STANDARD;
    play_ = true;
    realized_harmony_ = RealizedHarmony(this);
    init_element_style(&::engrave::score::chord_symbol_style);
}

Harmony::Harmony(const Harmony &h) : TextBase(h) {
    root_case_ = h.root_case_;
    bass_case_ = h.bass_case_;
    bass_scale_ = h.bass_scale_;
    degree_list_ = h.degree_list_;
    harmony_type_ = h.harmony_type_;
    play_ = h.play_;
    if (is_checkpoint_copy_active()) {
        is_misspelled_ = h.is_misspelled_;
        do_not_stack_modifiers_ = h.do_not_stack_modifiers_;
    }
    realized_harmony_ = h.realized_harmony_;
    realized_harmony_.set_harmony(is_checkpoint_copy_active() ? nullptr : this);
    for (const HarmonyInfo *hi : h.chords_) {
        HarmonyInfo *new_info = new HarmonyInfo(*hi);
        chords_.push_back(new_info);
    }

    font_family_ = h.font_family_;
    font_style_ = h.font_style_;
    font_size_ = h.font_size_;
}

//---------------------------------------------------------
//   ~Harmony
//---------------------------------------------------------

void HarmonyRenderItems::clear() noexcept { items_.clear(); }

void HarmonyRenderItems::push(HarmonyRenderItem item) { items_.push_back(loia::move(item)); }

void HarmonyRenderItems::append(HarmonyRenderItems &&source) {
    if (&source == this) return;
    items_.reserve(items_.size() + source.items_.size());
    for (auto &item : source.items_) items_.push_back(loia::move(item));
    source.clear();
}

Harmony::~Harmony() {
    for (const HarmonyInfo *info : chords_) {
        delete info;
    }
}

int Harmony::id() const {
    if (chords_.empty()) {
        return -1;
    }
    return chords_.front()->id();
}

//---------------------------------------------------------
//   getParentSeg
///   gets the parent segment of this harmony
//---------------------------------------------------------

Segment *Harmony::get_parent_seg() const {
    Segment *seg = nullptr;
    if (!ownership_parent()) {
        return nullptr;
    }

    if (ownership_parent()->is_fret_diagram()) {
        // When this harmony is the child of a fret diagram, we need to go up twice
        // to get to the parent seg.
        seg = to_fret_diagram(ownership_parent())->segment();
    } else {
        seg = to_segment(ownership_parent());
    }
    return seg;
}

FretDiagram *Harmony::get_parent_fret_diagram() const {
    if (ownership_parent() && ownership_parent()->is_fret_diagram()) {
        return to_fret_diagram(ownership_parent());
    }

    return nullptr;
}

void Harmony::after_read() {
    // TODO: now that we can render arbitrary chords,
    // we could try to construct a full representation from a degree list.
    // These will typically only exist for chords imported from MusicXML prior to MuseScore 2.0
    // or constructed in the Chord Symbol Properties dialog.

    for (HarmonyInfo *info : chords_) {
        if (tpc_is_valid(info->root_tpc())) {
            if (info->id() > 0) {
                // positive id will happen only for scores that were created with explicit chord lists
                // lookup id in chord list and generate new description if necessary
                info->get_description();
            } else {
                // default case: look up by name
                // description will be found for any chord already read in this score
                // and we will generate a new one if necessary
                info->get_description(info->text_name());
            }
        } else if (info->text_name().empty()) {
            // unrecognized chords prior to 2.0 were stored as text with markup
            // we need to strip away the markup
            // this removes any user-applied formatting,
            // but we no longer support user-applied formatting for chord symbols anyhow
            // with any luck, the resulting text will be parseable now, so give it a shot
            create_blocks();
            loia::String s = plain_text();
            if (!s.empty()) {
                set_harmony(s);
                return;
            }
            // empty text could also indicate a root-less slash chord ("/E")
            // we'll fall through and render it normally
        }
    }

    // render chord from description (or _textName)
    TextBase::set_plain_text_impl(PlainText{harmony_name()});
}

bool Harmony::has_modifiers() const {
    for (const HarmonyInfo *info : chords_) {
        if (info->has_modifiers()) {
            return true;
        }
    }

    return false;
}

//---------------------------------------------------------
//   parseHarmony
//    determine root and bass tpc & case
//    compare body of chordname against chord list
//    return true if chord is recognized
//---------------------------------------------------------

const loia::Vec<const ChordDescription *> Harmony::parse_harmony(const loia::String &ss, bool syntax_only) {
    // pre-process for parentheses
    loia::String s = ss;
    if (s.starts_with('(')) {
        set_parentheses_mode(right_paren() ? ParenthesesMode::BOTH : ParenthesesMode::LEFT, true, false);
        engrave::base::text_ops::remove_range(s, 0, 1);
    } else {
        set_parentheses_mode(right_paren() ? ParenthesesMode::RIGHT : ParenthesesMode::NONE, true, false);
    }

    if (s.ends_with(')') && engrave::base::text_ops::count(s, U'(') < engrave::base::text_ops::count(s, U')')) {
        set_parentheses_mode(left_paren() ? ParenthesesMode::BOTH : ParenthesesMode::RIGHT, true, false);
        s.pop_back();
    } else {
        set_parentheses_mode(left_paren() ? ParenthesesMode::LEFT : ParenthesesMode::NONE, true, false);
    }

    engrave::base::delete_all(chords_);
    chords_.clear();

    loia::Vec<const ChordDescription *> descriptions;
    if (s.empty()) {
        return descriptions;
    }

    loia::Vec<loia::String> chords = engrave::base::text_ops::split_strings(s, '|');

    for (const loia::String &sub_chord : chords) {
        if (sub_chord.empty()) {
            continue;
        }
        HarmonyInfo *info = new HarmonyInfo(score());
        const ChordDescription *cd = parse_single_harmony(sub_chord, info, syntax_only);
        descriptions.push_back(cd);
        chords_.push_back(info);
    }

    return descriptions;
}

const ChordDescription *Harmony::parse_single_harmony(const loia::String &ss, HarmonyInfo *info, bool syntax_only) {
    loia::String s = ss;

    if (harmony_type_ == HarmonyType::ROMAN) {
        info->set_text_name(s);
        info->set_root_tpc(Tpc::TPC_INVALID);
        info->set_bass_tpc(Tpc::TPC_INVALID);
        return nullptr;
    }

    bool use_literal = false;
    if (ss.ends_with(' ')) {
        use_literal = true;
    }

    // pre-process for lower case minor chords
    bool prefer_minor;
    if (style().style_b(Sid::LOWER_CASE_MINOR_CHORDS) &&
        engrave::base::text_ops::is_lower_char(engrave::base::text_ops::first_codepoint(s))) {
        prefer_minor = true;
    } else {
        prefer_minor = false;
    }

    loia::usize idx = 0;
    const Staff *st = staff();
    Key key = st ? st->key(tick()) : Key::INVALID;
    NoteSpellingType spelling = style().style_v(Sid::CHORD_SYMBOL_SPELLING).value<NoteSpellingType>();

    int r = Tpc::TPC_INVALID;
    if (harmony_type_ == HarmonyType::STANDARD) {
        r = convert_note(s, spelling, root_case_, idx);
    } else if (harmony_type_ == HarmonyType::NASHVILLE) {
        r = function2_tpc(s, key, idx);
    }
    if (!tpc_is_valid(r)) {
        if (engrave::base::text_ops::first_codepoint(s) == U'/') {
            idx = 0;
        } else {
            LOGD("failed <%s>", ss.c_str());
            info->set_text_name(s);
            return 0;
        }
    }
    info->set_root_tpc(r);
    info->set_bass_tpc(Tpc::TPC_INVALID);
    if (const auto slash = s.rfind('/')) {
        loia::String bs(engrave::base::text_ops::mid(s, *slash + 1));
        s = loia::String(engrave::base::text_ops::mid(s, idx, *slash - idx));
        loia::usize idx2 = 0;
        if (harmony_type_ == HarmonyType::STANDARD) {
            info->set_bass_tpc(convert_note(bs, spelling, bass_case_, idx2));
        } else if (harmony_type_ == HarmonyType::NASHVILLE) {
            info->set_bass_tpc(function2_tpc(bs, key, idx2));
        }

        if (idx2 != bs.size()) {
            info->set_bass_tpc(Tpc::TPC_INVALID);
        }
        if (!tpc_is_valid(info->bass_tpc())) {
            // if what follows after slash is not (just) a TPC
            // then reassemble chord and try to parse with the slash
            s = s + "/" + bs;
        }
    } else {
        s = loia::String(engrave::base::text_ops::mid(s, idx)); // don't simplify; keep leading space before extension if present
    }

    const ChordList *cl = static_cast<const Score *>(score())->chord_list();
    const ChordDescription *cd = 0;
    if (use_literal) {
        cd = info->descr(s);
    } else {
        ParsedChord *pc = new ParsedChord();
        pc->parse(s, cl, syntax_only, prefer_minor);
        // parser prepends "=" to name of implied minor chords
        // use this here as well
        if (prefer_minor) {
            s = pc->name();
        }
        // look up to see if we already have a descriptor (chord has been used before)
        cd = info->descr(s, pc);
        info->set_parsed_chord(pc);
    }
    if (cd) {
        // descriptor found; use its information
        info->set_id(cd->id);
        if (!cd->names.empty()) {
            info->set_text_name(cd->names.front());
        }
    } else {
        // no descriptor yet; just set textname
        // we will generate descriptor later if necessary (when we are done editing this chord)
        info->set_text_name(s);
    }
    return cd;
}

NoteCaseType Harmony::root_render_case(HarmonyInfo *info) const {
    // case
    // always use case as typed if automatic capitalization is off
    NoteCaseType note_case = root_case_;
    if (!style().style_b(Sid::AUTOMATIC_CAPITALIZATION)) {
        return note_case;
    }

    // set default
    if (style().style_b(Sid::ALL_CAPS_NOTE_NAMES)) {
        note_case = NoteCaseType::UPPER;
    } else {
        note_case = NoteCaseType::CAPITAL;
    }

    // override for minor chords
    if (style().style_b(Sid::LOWER_CASE_MINOR_CHORDS)) {
        const ChordDescription *cd = info->descr();
        loia::String quality;
        if (cd) {
            // use chord description if possible
            // this is the usual case
            quality = cd->quality();
        } else if (info->parsed_chord()) {
            quality = info->parsed_chord()->quality();
        } else {
            ParsedChord parsed;
            parsed.parse(info->text_name(), info->chord_list(), false);
            quality = parsed.quality();
        }
        if (quality == "minor" || quality == "diminished" || quality == "half-diminished") {
            note_case = NoteCaseType::LOWER;
        }
    }

    return note_case;
}

NoteCaseType Harmony::bass_render_case() const {
    // case
    // always use case as typed if automatic capitalization is off
    NoteCaseType note_case = bass_case_;
    if (!style().style_b(Sid::AUTOMATIC_CAPITALIZATION)) {
        return note_case;
    }

    // set default
    if (style().style_b(Sid::ALL_CAPS_NOTE_NAMES)) {
        note_case = NoteCaseType::UPPER;
    } else {
        note_case = NoteCaseType::CAPITAL;
    }

    // override for bass note
    if (style().style_b(Sid::LOWER_CASE_BASS_NOTES)) {
        note_case = NoteCaseType::LOWER;
    }

    return note_case;
}

//---------------------------------------------------------
//   endEdit
//---------------------------------------------------------

bool Harmony::is_playable_impl() const { return !is_in_fret_box(); }

//---------------------------------------------------------
//   setHarmony
//---------------------------------------------------------

void Harmony::set_harmony(const loia::String &s) {
    realized_harmony_.set_dirty(true);

    loia::Vec<const ChordDescription *> descriptions = parse_harmony(s);
    for (loia::usize i = 0; i < chords_.size(); i++) {
        HarmonyInfo *info = chords_[i];
        const ChordDescription *cd = i < descriptions.size() ? descriptions[i] : nullptr;

        if (!cd && info->get_parsed_chord()->parseable()) {
            // our first time encountering this chord
            // generate a descriptor and use it
            cd = info->generate_description();
            info->set_id(cd->id);
        }
        if (!cd) {
            // unparseable chord or roman numeral, render as plain text
            info->set_root_tpc(Tpc::TPC_INVALID);
            info->set_bass_tpc(Tpc::TPC_INVALID);
            info->set_id(-1);
        }
    }
}

//---------------------------------------------------------
//   baseLine
//---------------------------------------------------------

double Harmony::base_line_impl() const {
    if (ldata()->render_item_list().empty() || !ldata()->baseline.has_value()) {
        return TextBase::base_line_impl();
    }

    return ldata()->baseline.value();
}

//---------------------------------------------------------
//   text
//---------------------------------------------------------

loia::String HDegree::text() const {
    if (type_ == HDegreeType::UNDEF) {
        return loia::String();
    }
    loia::String degree;
    switch (type_) {
        case HDegreeType::UNDEF: break;
        case HDegreeType::ADD: degree = "add"; break;
        case HDegreeType::ALTER: degree = "alt"; break;
        case HDegreeType::SUBTRACT: degree = "sub"; break;
    }

    switch (alter_) {
        case -1: degree += "b"; break;
        case 1: degree += "#"; break;
        default: break;
    }
    loia::String s = engrave::base::text_ops::number(value_);
    loia::String ss = degree + s;
    return ss;
}

//---------------------------------------------------------
//   findInSeg
///   find a Harmony in a given segment on the same track as this harmony.
///
///   returns 0 if there is none
//---------------------------------------------------------

Harmony *Harmony::find_in_seg(Segment *seg) const {
    // Find harmony as parent of fret diagram on same track
    EngravingItem *fde = seg->find_annotation(ElementType::FRET_DIAGRAM, track(), track());
    if (fde) {
        FretDiagram *fd = to_fret_diagram(fde);
        if (fd->harmony()) {
            return to_harmony(fd->harmony());
        }
    }

    // Find harmony on same track
    EngravingItem *e = seg->find_annotation(ElementType::HARMONY, track(), track());
    if (e) {
        return to_harmony(e);
    }
    return nullptr;
}

//---------------------------------------------------------
//   findNext
///   find the next Harmony in the score
///
///   returns 0 if there is none
//---------------------------------------------------------

Harmony *Harmony::find_next() const {
    const Segment *segment = get_parent_seg();
    Segment *cur = segment ? segment->next1() : nullptr;
    while (cur) {
        Harmony *h = find_in_seg(cur);
        if (h) {
            return h;
        }
        cur = cur->next1();
    }
    return nullptr;
}

//---------------------------------------------------------
//   findPrev
///   find the previous Harmony in the score
///
///   returns 0 if there is none
//---------------------------------------------------------

Harmony *Harmony::find_prev() const {
    const Segment *segment = get_parent_seg();
    Segment *cur = segment ? segment->prev1() : nullptr;
    while (cur) {
        Harmony *h = find_in_seg(cur);
        if (h) {
            return h;
        }
        cur = cur->prev1();
    }
    return nullptr;
}

//---------------------------------------------------------
//   ticksTillNext
///   finds ticks until the next chord symbol or end of score
///
///   utick is our current playback position to start from
///
///   stopAtMeasureEnd being set to true will have the loop
///   stop at measure end.
//---------------------------------------------------------
Fraction Harmony::ticks_till_next(int utick, bool stop_at_measure_end) const {
    const Segment *seg = get_parent_seg();
    if (!seg) {
        return Fraction(-1, 1);
    }

    Fraction duration = seg->ticks();

    const RepeatList &repeats = score()->repeat_list();
    auto rs_it = repeats.find_repeat_segment_from_u_tick(utick);
    if (rs_it == repeats.end()) {
        return duration;
    }

    Segment *cur = seg->next();
    Measure const *current_measure = seg->measure();
    Measure const *end_measure = (stop_at_measure_end) ? current_measure : (*rs_it)->last_measure();
    Harmony const *next_harmony = nullptr;

    do {
        // Loop over segments of this measure
        while (cur) {
            //find harmony on same track
            EngravingItem *e = cur->find_annotation(ElementType::HARMONY, track(), track());
            if (e) {
                next_harmony = to_harmony(e);
            } else {
                // no harmony; look for fret diagram
                e = cur->find_annotation(ElementType::FRET_DIAGRAM, track(), track());
                if (e) {
                    next_harmony = to_fret_diagram(e)->harmony();
                }
            }
            if (next_harmony != nullptr) {
                //we have found the next chord symbol
                break;
            }
            //keep adding the duration of the current segment
            //in case we are not able to find a next
            //chord symbol
            duration += cur->ticks();
            cur = cur->next();
        }
        // Move segment reference to next measure
        if (current_measure != end_measure) {
            current_measure = current_measure->next_measure();
            if (current_measure && current_measure->mm_rest()) {
                duration += current_measure->mm_rest()->ticks();
                current_measure = current_measure->mm_rest()->next_measure();
            }
            cur = (current_measure) ? current_measure->first() : nullptr;
        } else {
            // End of repeatSegment or search boundary reached
            if (stop_at_measure_end) {
                break;
            } else if (!next_harmony) {
                // move to next RepeatSegment
                if (++rs_it != repeats.end()) {
                    current_measure = (*rs_it)->first_measure();
                    end_measure = (*rs_it)->last_measure();
                    cur = current_measure->first();
                }
            }
        }
    } while ((next_harmony == nullptr) && (cur != nullptr));

    if (next_harmony && rs_it != repeats.end()) {
        int tick_offset = (*rs_it)->utick - (*rs_it)->tick;
        int next_harmony_utick = next_harmony->tick().ticks() + tick_offset;
        duration = Fraction::from_ticks(next_harmony_utick - utick);
    }

    return duration;
}

//---------------------------------------------------------
//   getRealizedHarmony
//    get realized harmony or create one for the current symbol
//    also updates the realized harmony and accounts for
//    transposition. RealizedHarmony objects cannot be cached
//    since the notes generated depends on context rather than
//    just root, bass, chord symbol, and voicing.
//---------------------------------------------------------

RealizedHarmony Harmony::get_realized_harmony() const {
    const Staff *st = staff();
    IF_ASSERT_FAILED(st) { return realized_harmony_; }

    const Fraction tick = this->tick();
    const CapoParams &capo = st->capo(tick);

    int offset = 0;
    if (capo.active && CapoParams::TransposeMode::TAB_ONLY != capo.transpose_mode) {
        offset = capo.fret_position;
    }

    Interval interval = origin_part()->instrument(tick)->transpose();
    if (!style().style_b(Sid::CONCERT_PITCH)) {
        offset += interval.chromatic;
    }

    HarmonyInfo *info = chords_.empty() ? nullptr : chords_.front();
    int root = info ? info->root_tpc() : Tpc::TPC_INVALID;
    int bass = info ? info->bass_tpc() : Tpc::TPC_INVALID;

    RealizedHarmony realized = realized_harmony_;
    realized.update(root, bass, offset);
    return realized;
}

//---------------------------------------------------------
//   realizedHarmony
//    get realized harmony or create one for the current symbol
//    without updating the realized harmony
//---------------------------------------------------------

RealizedHarmony &Harmony::realized_harmony() { return realized_harmony_; }

const ParsedChord *Harmony::parsed_form() const {
    if (chords_.empty()) {
        return nullptr;
    }
    return chords_.front()->get_parsed_chord();
}

void Harmony::set_color_impl(const Color &color) { EngravingItem::set_color_impl(color); }

//---------------------------------------------------------
//   width
//---------------------------------------------------------

double TextSegment::width() const { return FontMetrics::width(font_, text_); }

double TextSegment::cap_height() const { return FontMetrics::cap_height(font_); }

RectF TextSegment::tight_bounding_rect() const { return FontMetrics::tight_bounding_rect(font_, text_); }

RectF TextSegment::bounding_rect() const { return FontMetrics::bounding_rect(font_, text_); }

void TextSegment::set_font(const engrave::base::draw::Font &f) {
    font_ = f;
    if (f.type() != Font::Type::MUSIC_SYMBOL_TEXT) {
        return;
    }

    // Check all symbols in string are available in this font
    FontMetrics fm(f);
    bool fail = false;
    for (const auto step : loia::utf8::codepoints(text_.view())) {
        if (!fm.in_font(step.cp)) {
            fail = true;
            break;
        }
    }
    // Fallback to default musical text font
    if (fail) {
        font_.set_family(engrave::base::text_ops::from_utf8(fallback_symboltext_font), Font::Type::MUSIC_SYMBOL_TEXT);
    }
}

//---------------------------------------------------------
//   spatiumChanged
//---------------------------------------------------------

void Harmony::spatium_changed_impl(double old_value, double new_value) { TextBase::spatium_changed_impl(old_value, new_value); }

//---------------------------------------------------------
//   localSpatiumChanged
//---------------------------------------------------------

void Harmony::local_spatium_changed_impl(double old_value, double new_value) { TextBase::local_spatium_changed_impl(old_value, new_value); }

//---------------------------------------------------------
//   addDegree
//---------------------------------------------------------

void Harmony::add_degree(const HDegree &d) { degree_list_.push_back(d); }

//---------------------------------------------------------
//   degreeList
//---------------------------------------------------------

const loia::Vec<HDegree> &Harmony::degree_list() const { return degree_list_; }

//---------------------------------------------------------
//   setHarmonyType
//---------------------------------------------------------

void Harmony::set_harmony_type(HarmonyType val) {
    harmony_type_ = val;
    set_placement(property_default(Pid::PLACEMENT).value<PlacementV>());
    switch (harmony_type_) {
        case HarmonyType::STANDARD: init_text_style_type(TextStyleType::HARMONY_A); break;
        case HarmonyType::ROMAN: init_text_style_type(TextStyleType::HARMONY_ROMAN); break;
        case HarmonyType::NASHVILLE: init_text_style_type(TextStyleType::HARMONY_NASHVILLE); break;
    }
    // TODO: convert text
}

//---------------------------------------------------------
//   drop
//---------------------------------------------------------

void Harmony::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    if (id == Pid::FONT_STYLE || id == Pid::FONT_FACE || id == Pid::FONT_SIZE) {
        EngravingItem::change_property_impl(id, v, ps);
    } else if (id == Pid::EXCLUDE_VERTICAL_ALIGN) {
        TextBase::change_property_impl(id, v, ps);

        bool val = v.to_bool();
        FretDiagram *fd = get_parent_fret_diagram();
        if (fd && fd->exclude_vertical_align() != val) {
            fd->change_property(Pid::EXCLUDE_VERTICAL_ALIGN, val, ps);
        }
        Segment *parent_seg = get_parent_seg();
        if (!parent_seg) {
            return;
        }
        for (EngravingItem *item : parent_seg->annotations()) {
            if ((!item->is_fret_diagram() && !item->is_harmony()) || item == this || track2staff(item->track()) != staff_idx()) {
                continue;
            }

            if (item->exclude_vertical_align() != val) {
                item->change_property(Pid::EXCLUDE_VERTICAL_ALIGN, val, ps);
            }
        }
        return;
    }

    TextBase::change_property_impl(id, v, ps);
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Harmony::get_property_impl(Pid pid) const {
    switch (pid) {
        case Pid::PLAY: return PropertyValue(play_);
        case Pid::HARMONY_TYPE: return PropertyValue(int(harmony_type_));
        case Pid::HARMONY_BASS_SCALE: return bass_scale_;
        case Pid::HARMONY_VOICE_LITERAL: return realized_harmony_.literal();
        case Pid::HARMONY_VOICING: return int(realized_harmony_.voicing());
        case Pid::HARMONY_DURATION: return int(realized_harmony_.duration());
        case Pid::HARMONY_DO_NOT_STACK_MODIFIERS: return do_not_stack_modifiers_;
        case Pid::FONT_SIZE: return font_size_;
        case Pid::FONT_STYLE: return static_cast<int>(font_style_);
        case Pid::FONT_FACE: return font_family_;
        default: return TextBase::get_property_impl(pid);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

void Harmony::set_plain_text_impl(PlainText text) {
    const loia::String cur_text = xml_text();
    TextBase::set_plain_text_impl(text);
    set_harmony(loia::String(text.value));
    if (xml_text() != cur_text) {
        FretDiagram *fret_diagram =
            ownership_parent() && ownership_parent()->is_fret_diagram() ? to_fret_diagram(ownership_parent()) : nullptr;
        if (fret_diagram && !fret_diagram->is_custom(cur_text) && configuration()->auto_update_fretboard_diagrams()) {
            fret_diagram->update_diagram(plain_text());
        }
        score()->rebuild_fret_box();
    }
}

bool Harmony::set_property_impl(Pid pid, const PropertyValue &v) {
    switch (pid) {
        case Pid::PLAY: play_ = v.to_bool(); break;
        case Pid::HARMONY_TYPE: set_harmony_type(HarmonyType(v.to_int())); break;
        case Pid::HARMONY_BASS_SCALE: set_bass_scale(v.to_double()); break;
        case Pid::HARMONY_VOICE_LITERAL: realized_harmony_.set_literal(v.to_bool()); break;
        case Pid::HARMONY_VOICING: realized_harmony_.set_voicing(Voicing(v.to_int())); break;
        case Pid::HARMONY_DURATION: realized_harmony_.set_duration(HDuration(v.to_int())); break;
        case Pid::EXCLUDE_VERTICAL_ALIGN: {
            set_exclude_vertical_align(v.to_bool());
            break;
        }
        case Pid::HARMONY_DO_NOT_STACK_MODIFIERS: do_not_stack_modifiers_ = v.to_bool(); break;
        case Pid::TEXT: {
            loia::String cur_text = xml_text();
            TextBase::set_property_impl(pid, v);
            set_harmony(plain_text());
            loia::String new_text = xml_text();
            if (new_text != cur_text) {
                FretDiagram *fret_diagram =
                    ownership_parent() && ownership_parent()->is_fret_diagram() ? to_fret_diagram(ownership_parent()) : nullptr;
                if (fret_diagram && !fret_diagram->is_custom(cur_text) && configuration()->auto_update_fretboard_diagrams()) {
                    fret_diagram->update_diagram(plain_text());
                }
                score()->rebuild_fret_box();
            }
            break;
        }
        default: return TextBase::set_property_impl(pid, v);
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Harmony::property_default_impl(Pid id) const {
    PropertyValue v;
    switch (id) {
        case Pid::HARMONY_TYPE: v = int(HarmonyType::STANDARD); break;
        case Pid::TEXT_STYLE: {
            switch (harmony_type_) {
                case HarmonyType::STANDARD: v = TextStyleType::HARMONY_A; break;
                case HarmonyType::ROMAN: v = TextStyleType::HARMONY_ROMAN; break;
                case HarmonyType::NASHVILLE: v = TextStyleType::HARMONY_NASHVILLE; break;
            }
        } break;
        case Pid::HARMONY_BASS_SCALE: v = style().style_v(Sid::CHORD_BASS_NOTE_SCALE).to_double(); break;
        case Pid::HARMONY_DO_NOT_STACK_MODIFIERS: return false;
        case Pid::PLAY: v = true; break;
        // fall-through
        default: v = TextBase::property_default_impl(id); break;
    }
    return v;
}

//---------------------------------------------------------
//   getPropertyStyle
//---------------------------------------------------------

Sid Harmony::get_property_style_impl(Pid pid) const {
    if (pid == Pid::PLACEMENT) {
        switch (harmony_type_) {
            case HarmonyType::STANDARD: return Sid::HARMONY_PLACEMENT;
            case HarmonyType::ROMAN: return Sid::ROMAN_NUMERAL_PLACEMENT;
            case HarmonyType::NASHVILLE: return Sid::NASHVILLE_NUMBER_PLACEMENT;
        }
    }
    return TextBase::get_property_style_impl(pid);
}

double Harmony::mag_impl() const { return EngravingItem::mag_impl(); }

HarmonyInfo::HarmonyInfo(const HarmonyInfo &h) {
    id_ = h.id_;
    bass_tpc_ = h.bass_tpc_;
    root_tpc_ = h.root_tpc_;
    text_name_ = h.text_name_;
    score_ = h.score_;
    parsed_chord_ = h.parsed_chord_ ? new ParsedChord(*h.parsed_chord_) : 0;
}

HarmonyInfo::~HarmonyInfo() {
    if (parsed_chord_) {
        delete parsed_chord_;
    }
}
} // namespace engrave::score
