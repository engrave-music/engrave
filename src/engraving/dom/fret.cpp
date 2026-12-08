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

#include "fret.h"

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../editing/addremoveelement.h"
#include "../editing/mutationsession.h"
#include "anchors.h"
#include "chord.h"
#include "engrave/src/runtime/resource_filesystem.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/style/styletypes.h"
#include "factory.h"
#include "global/types/text_ops.h"
#include "harmony.h"
#include "log.h"
#include "measure.h"
#include "note.h"
#include "pitchspelling.h"
#include "rw/harmonytodiagramreader.h"
#include "rw/read/tread.h"
#include "score.h"
#include "segment.h"
#include "staff.h"
#include "stringdata.h"
#include "system.h"

using namespace mu;
using namespace muse::draw;
using namespace mu::engraving;

namespace mu::engraving {
//    parent() is Segment or Box
//

static const ElementStyle fret_style =
    ElementStyle::of(StyledProperty{Sid::FRET_NUM_POS, Pid::FRET_NUM_POS}, StyledProperty{Sid::FRET_MAG, Pid::MAG},
                     StyledProperty{Sid::FRET_PLACEMENT, Pid::PLACEMENT}, StyledProperty{Sid::FRET_STRINGS, Pid::FRET_STRINGS},
                     StyledProperty{Sid::FRET_FRETS, Pid::FRET_FRETS}, StyledProperty{Sid::FRET_NUT, Pid::FRET_NUT},
                     StyledProperty{Sid::FRET_MIN_DISTANCE, Pid::MIN_DISTANCE}, StyledProperty{Sid::FRET_ORIENTATION, Pid::ORIENTATION},
                     StyledProperty{Sid::FRET_SHOW_FINGERINGS, Pid::FRET_SHOW_FINGERINGS});

struct HarmonyMapKey {
    HarmonyMapKey() {}

    HarmonyMapKey(int k, int r, int b) : keys(k), root_tpc(r), bass_tpc(b) {}

    int keys = 0;
    int root_tpc = Tpc::TPC_INVALID;
    int bass_tpc = Tpc::TPC_INVALID;

    bool operator<(const HarmonyMapKey &other) const noexcept {
        if (keys != other.keys) return keys < other.keys;
        if (root_tpc != other.root_tpc) return root_tpc < other.root_tpc;
        return bass_tpc < other.bass_tpc;
    }

    bool operator==(const HarmonyMapKey &other) const noexcept {
        return keys == other.keys && root_tpc == other.root_tpc && bass_tpc == other.bass_tpc;
    }
};

static loia::BTreeMap<HarmonyMapKey /*key*/, loia::Vec<DiagramInfo>> s_harmony_to_diagram_map;
static loia::HashMap<loia::String /*pattern*/, loia::Vec<loia::String /*harmonyName*/>> s_diagram_pattern_to_harmonies_map;

void FretDiagram::clear_harmony_caches() {
    s_harmony_to_diagram_map.clear();
    s_diagram_pattern_to_harmonies_map.clear();
}

static constexpr loia::StrView harmony_to_diagram_file_path = ":/data/harmony_to_diagram.xml";

static int canonical_enharmonic_tpc(int tpc) {
    // Normalize to one canonical TPC per pitch class
    int mod = (tpc - Tpc::TPC_G_B) % ::mu::engraving::tpc_delta_enharmonic;
    return Tpc::TPC_G_B + (mod < 0 ? mod + ::mu::engraving::tpc_delta_enharmonic : mod);
}

static HarmonyMapKey create_harmony_map_key(const loia::String &harmony, const NoteSpellingType &spelling_type, const ChordList *cl) {
    loia::String s = harmony;
    NoteCaseType note_case;
    loia::usize idx;
    int root_tpc = convert_note(s, spelling_type, note_case, idx);

    int bass_tpc = Tpc::TPC_INVALID;
    if (const auto slash = s.rfind('/')) {
        loia::String bs(muse::text_ops::mid(s, *slash + 1));
        s = loia::String(muse::text_ops::mid(s, idx, *slash - idx));
        loia::usize idx2 = 0;
        bass_tpc = convert_note(bs, spelling_type, note_case, idx2);

        if (!tpc_is_valid(bass_tpc)) {
            // if what follows after slash is not (just) a TPC
            // then reassemble chord and try to parse with the slash
            s = s + "/" + bs;
        }
    } else {
        s = loia::String(muse::text_ops::mid(s, idx));
    }

    ParsedChord chord;
    if (!chord.parse(s, cl)) {
        LOGE() << "Error parse " << harmony;
    }

    int keys = chord.keys();

    return HarmonyMapKey(keys, root_tpc, bass_tpc);
}

static bool is_simpler_harmony_name(const loia::String &a, const loia::String &b) noexcept {
    if (a.size() != b.size()) {
        return a.size() < b.size();
    }

    return a < b;
}

static DiagramInfo resolve_diagram(const loia::Vec<DiagramInfo> &diagrams) {
    DiagramInfo result = diagrams.front();
    for (loia::usize i = 1; i < diagrams.size(); ++i) {
        if (is_simpler_harmony_name(diagrams[i].harmony_name, result.harmony_name)) {
            result = diagrams[i];
        }
    }

    return result;
}

FretDiagram::FretDiagram(DummyParentOr<Segment> parent) : EngravingItem(ElementType::FRET_DIAGRAM, parent, ElementFlag::ON_STAFF) {
    init_default_values();

    init_element_style(&::mu::engraving::fret_style);
}

FretDiagram::FretDiagram(const FretDiagram &f) : EngravingItem(f) {
    strings_ = f.strings_;
    frets_ = f.frets_;
    fret_offset_ = f.fret_offset_;
    max_frets_ = f.max_frets_;
    user_mag_ = f.user_mag_;
    dots_ = f.dots_;
    markers_ = f.markers_;
    barres_ = f.barres_;
    show_nut_ = f.show_nut_;
    orientation_ = f.orientation_;
    show_fingering_ = f.show_fingering_;
    fingering_ = f.fingering_;

    if (is_checkpoint_copy_active()) {
        harmony_ = f.harmony_;
        return;
    }

    if (Harmony *src_h = f.harmony()) {
        Harmony *h = src_h->clone();
        add(h);
    }
}

void FretDiagram::init_default_values() {
    strings_ = 6;
    frets_ = 4;
    fret_offset_ = 0;
    max_frets_ = 24;
    show_nut_ = true;
    orientation_ = Orientation::VERTICAL;

    user_mag_ = 1.0;

    show_fingering_ = false;
    fingering_ = loia::Vec<int>::filled(strings_, 0);
}

FretDiagram::~FretDiagram() {
    Harmony *h = resolve(harmony_);
    harmony_ = {};
    delete h;
}

Harmony *FretDiagram::harmony() const { return resolve(harmony_); }

EngravingItem *FretDiagram::linked_clone_impl() {
    FretDiagram *e = clone();
    e->set_autoplace(true);
    if (Harmony *h = harmony()) {
        EngravingItem *new_harmony = h->linked_clone();
        e->add(new_harmony);
    }
    mutate_link_objects(e, this);
    return e;
}

Segment *FretDiagram::segment() const {
    EngravingObject *parent = ownership_parent();
    if (!parent || !parent->is_segment()) {
        return nullptr;
    }

    return to_segment(ownership_parent());
}

void FretDiagram::update_diagram(const loia::String &harmony_name) {
    loia::Vec<DiagramInfo> available_diagrams = patterns_from_harmony(harmony_name);
    if (available_diagrams.empty()) {
        return;
    }

    loia::String diagram_xml = resolve_diagram(available_diagrams).diagram_xml;

    if (diagram_xml.empty()) {
        return;
    }

    clear();

    read::ReadContext ctx(score(), /* format_version = */ 470);
    XmlReader reader(diagram_xml.view());

    read::TRead::read(this, reader, ctx);

    trigger_layout();
    return;
}

double FretDiagram::main_width() const {
    double main_width = 0.0;
    if (orientation() == Orientation::VERTICAL) {
        main_width = ldata()->string_dist * (strings() - 1);
    } else if (orientation() == Orientation::HORIZONTAL) {
        main_width = ldata()->fret_dist * frets();
    }
    return main_width;
}

void FretDiagram::set_strings(int n) {
    int difference = n - strings_;
    if (difference == 0 || n <= 0) {
        return;
    }

    // Move all dots, makers, barres to the RIGHT, so we add strings to the left
    // This is more useful - few instruments need strings added to the right.
    DotMap temp_dots;
    MarkerMap temp_markers;

    for (int string = 0; string < strings_; ++string) {
        if (string + difference < 0) {
            continue;
        }

        for (auto const &d : dot(string)) {
            if (d.exists()) {
                temp_dots[string + difference].push_back(FretItem::Dot(d));
            }
        }

        if (marker(string).exists()) {
            temp_markers[string + difference] = marker(string);
        }
    }

    dots_ = temp_dots;
    markers_ = temp_markers;

    for (int fret = 1; fret <= frets_; ++fret) {
        if (barre(fret).exists()) {
            if (barres_[fret].start_string + difference <= 0) {
                remove_barre(fret);
                continue;
            }

            barres_[fret].start_string = loia::max(0, barres_[fret].start_string + difference);
            barres_[fret].end_string = barres_[fret].end_string == -1 ? -1 : barres_[fret].end_string + difference;
        }
    }

    if (difference > 0) {
        for (int i = 0; i < difference; ++i) {
            fingering_.push_back(0);
        }
    } else {
        fingering_.erase(fingering_.end() + difference, fingering_.end());
    }

    strings_ = n;
}

void FretDiagram::init(StringData *string_data, Chord *chord) {
    if (!string_data) {
        set_strings(6);
    } else {
        set_strings(static_cast<int>(string_data->strings()));
    }
    if (string_data) {
        for (int string = 0; string < strings_; ++string) {
            set_marker(string, FretMarkerType::CROSS);
        }
        for (const Note *note : chord->notes()) {
            int string;
            int fret;
            if (string_data->convert_pitch(note->pitch(), chord->staff(), &string, &fret)) {
                set_dot(string, fret);
            }
        }
        frets_ = string_data->frets();
    } else {
        max_frets_ = 6;
    }
}

//    take a fret value of 0 to mean remove the dot, except with add
//    where we actually need to pass a fret val.

void FretDiagram::set_dot(int string, int fret, bool add /*= false*/, FretDotType dtype /*= FretDotType::NORMAL*/) {
    if (fret == 0) {
        remove_dot(string, fret);
    } else if (string >= 0 && string < strings_) {
        // Special case - with add, if there is a dot in the position, remove it
        // If not, add it.
        if (add) {
            if (dot(string, fret)[0].exists()) {
                remove_dot(string, fret);
                return; // We are done here, all we needed to do was remove a single dot
            }
        } else {
            dots_[string].clear();
        }

        dots_[string].push_back(FretItem::Dot(fret, dtype));
        if (!add) {
            set_marker(string, FretMarkerType::NONE);
        }
    }
}

void FretDiagram::add_dot_for_dot_style_barre(int string, int fret) {
    if (dots_[string].empty()) {
        dots_[string].push_back(FretItem::Dot(fret, FretDotType::NORMAL, /*isPartOfSlurBarre*/ true));
    }
}

void FretDiagram::remove_dot_for_dot_style_barre(int string, int fret) { remove_dot(string, fret); }

//    Removal of dots and barres if "Multiple dots" is inactive
//    is handled in FretCanvas::mousePressEvent()

void FretDiagram::set_marker(int string, FretMarkerType mtype) {
    if (string >= 0 && string < strings_) {
        markers_[string] = FretItem::Marker(mtype);
        if (mtype != FretMarkerType::NONE) {
            remove_dot(string);
            remove_barres(string);
        }
    }
}

//    We'll accept a value of -1 for the end string, to denote
//    that the barre goes as far right as possible.
//    Take a start string value of -1 to mean 'remove this barre'

void FretDiagram::set_barre(int start_string, int end_string, int fret) {
    if (start_string == -1) {
        remove_barre(fret);
    } else if (start_string >= 0 && end_string >= -1 && start_string < strings_ && end_string < strings_) {
        barres_[fret] = FretItem::Barre(start_string, end_string);
    }
}

//    This version is for clicks on a dot with shift.
//    If there is no barre at fret, then add one with the string as the start.
//    If there is a barre with a -1 end string, set the end string to string.
//    If there is a barre with a set start and end, remove it.
//    Add may be used in the future if we decide to add dots as default with barres.

void FretDiagram::set_barre(int string, int fret, [[maybe_unused]] bool add /*= false*/) {

    FretItem::Barre b = barre(fret);
    if (!b.exists()) {
        if (string < strings_ - 1) {
            barres_[fret] = FretItem::Barre(string, -1);
            remove_dots_markers(string, -1, fret);
        }
    } else if (b.end_string == -1 && b.start_string < string) {
        barres_[fret].end_string = string;
    } else {
        remove_dots_markers(b.start_string, b.end_string, fret);
        remove_barre(fret);
    }
}

//    Remove a barre on a given fret.

void FretDiagram::remove_barre(int f) { barres_.erase(f); }

//    Remove barres crossing a certain point. Fret of 0 means any point along
//    the string.

void FretDiagram::remove_barres(int string, int fret /*= 0*/) {
    auto iter = barres_.begin();
    while (iter != barres_.end()) {
        int bfret = iter->first;
        FretItem::Barre b = iter->second;

        if (b.exists() && b.start_string <= string && (b.end_string >= string || b.end_string == -1)) {
            if (fret > 0 && fret != bfret) {
                ++iter;
            } else {
                iter = barres_.erase(iter);
            }
        } else {
            ++iter;
        }
    }
}

void FretDiagram::remove_marker(int s) { markers_.erase(s); }

//    take a fret value of 0 to mean remove all dots

void FretDiagram::remove_dot(int s, int f /*= 0*/) {
    if (f > 0) {
        loia::Vec<FretItem::Dot> temp_dots;
        for (auto const &d : dot(s)) {
            if (d.exists() && d.fret != f) {
                temp_dots.push_back(FretItem::Dot(d));
            }
        }

        dots_[s] = temp_dots;
    } else {
        dots_[s].clear();
    }

    if (dots_[s].size() == 0) {
        auto it = dots_.find(s);
        dots_.erase(it);
    }
}

//    removes all markers between [ss, es] and dots between [ss, es],
//    where the dots have a fret of fret.

void FretDiagram::remove_dots_markers(int ss, int es, int fret) {
    if (ss == -1) {
        return;
    }

    int end = es == -1 ? strings_ : es;
    for (int string = ss; string <= end; ++string) {
        remove_dot(string, fret);

        if (marker(string).exists()) {
            remove_marker(string);
        }
    }
}

loia::String FretDiagram::pattern_from_diagram() const {
    const int diagram_strings = strings();
    const int offset = fret_offset();

    loia::Vec<loia::String> pattern_parts;
    const DotMap &dots_map = dots();

    for (int i = 0; i < diagram_strings; ++i) {
        const FretItem::Marker fret_marker = marker(i);

        if (fret_marker.mtype == FretMarkerType::CROSS) {
            pattern_parts.push_back("X");
            continue;
        } else if (fret_marker.mtype == FretMarkerType::CIRCLE) {
            pattern_parts.push_back("O");
            continue;
        }

        const auto it = dots_map.find(i);
        loia::Vec<FretItem::Dot> dot_list;
        if (it != dots_map.end()) {
            const loia::Vec<FretItem::Dot> &dots = it->second;
            for (const FretItem::Dot &dot : dots) {
                if (!dot.is_part_of_slur_barre) { // Don't write dot if part of slur barré
                    dot_list.push_back(dot);
                }
            }
        }

        if (!dot_list.empty()) {
            const auto &dot_list2 = it->second;
            loia::Vec<loia::String> dot_descriptions;
            for (const auto &dot : dot_list2) {
                if (dot.is_part_of_slur_barre) {
                    continue;
                }

                int actual_fret = dot.fret + offset;
                char type_char = 'O';

                switch (dot.dtype) {
                    case FretDotType::NORMAL: type_char = 'O'; break;
                    case FretDotType::CROSS: type_char = 'X'; break;
                    case FretDotType::SQUARE: type_char = 'S'; break;
                    case FretDotType::TRIANGLE: type_char = 'T'; break;
                    default: break;
                }

                dot_descriptions.push_back(muse::text_ops::number(actual_fret) + '-' + type_char);
            }

            pattern_parts.push_back('[' + muse::text_ops::join(dot_descriptions, loia::StrView(",")) + ']');
        } else {
            pattern_parts.push_back("-");
        }
    }

    loia::String pattern = muse::text_ops::join(pattern_parts, loia::StrView(""));

    const BarreMap &barres_value = barres();
    loia::Vec<loia::String> barre_parts;
    for (const auto &[fret, b] : barres_value) {
        if (!b.exists()) {
            continue;
        }

        int adjusted_fret = fret + offset;
        int start = b.start_string;
        int end = (b.end_string != -1) ? b.end_string : diagram_strings - 1;

        barre_parts.push_back('B' + muse::text_ops::number(adjusted_fret) + '[' + muse::text_ops::number(start) + '-' +
                              muse::text_ops::number(end) + ']');
    }

    if (!barre_parts.empty()) {
        pattern += ';' + muse::text_ops::join(barre_parts, loia::StrView(";"));
    }

    return pattern;
}

loia::Vec<loia::String> FretDiagram::harmonies_from_pattern(const loia::String &pattern) const {
    if (s_diagram_pattern_to_harmonies_map.empty()) {
        read_harmony_to_diagram_file(::mu::engraving::harmony_to_diagram_file_path);
    }
    return muse::value(s_diagram_pattern_to_harmonies_map, pattern);
}

loia::Vec<DiagramInfo> FretDiagram::patterns_from_harmony(const loia::String &harmony_name) {
    if (s_harmony_to_diagram_map.empty()) {
        read_harmony_to_diagram_file(::mu::engraving::harmony_to_diagram_file_path);
    }

    NoteSpellingType spelling_type = style().style_v(Sid::CHORD_SYMBOL_SPELLING).value<NoteSpellingType>();
    HarmonyMapKey key = create_harmony_map_key(harmony_name, spelling_type, score()->chord_list());

    if (tpc_is_valid(key.root_tpc)) {
        key.root_tpc = canonical_enharmonic_tpc(key.root_tpc);
    }
    if (tpc_is_valid(key.bass_tpc)) {
        key.bass_tpc = canonical_enharmonic_tpc(key.bass_tpc);
    }

    return muse::value(s_harmony_to_diagram_map, key);
}

void FretDiagram::clear() {
    barres_.clear();
    dots_.clear();
    markers_.clear();
    fret_offset_ = 0;
}

bool FretDiagram::is_clear() const { return barres_.empty() && dots_.empty() && markers_.empty(); }

int FretDiagram::num_pos() const { return style().style_i(Sid::FRET_NUM_POS); }

//    take fret value of zero to mean all dots

loia::Vec<FretItem::Dot> FretDiagram::dot(int s, int f /*= 0*/) const {
    if (dots_.find(s) != dots_.end()) {
        if (f != 0) {
            for (auto const &d : dots_.at(s)) {
                if (d.fret == f) {
                    return loia::Vec<FretItem::Dot>::of(FretItem::Dot(d));
                }
            }
        } else {
            return dots_.at(s);
        }
    }
    return loia::Vec<FretItem::Dot>::of(FretItem::Dot(0));
}

FretItem::Marker FretDiagram::marker(int s) const {
    if (markers_.find(s) != markers_.end()) {
        return markers_.at(s);
    }
    return FretItem::Marker(FretMarkerType::NONE);
}

FretItem::Barre FretDiagram::barre(int f) const {
    if (barres_.find(f) != barres_.end()) {
        return barres_.at(f);
    }
    return FretItem::Barre(-1, -1);
}

Font FretDiagram::fret_num_font() const {
    const MStyle &st = style();
    Font f(st.style_st(Sid::FRET_DIAGRAM_FRET_NUMBER_FONT_FACE), Font::Type::TEXT);
    f.set_point_size_f(st.style_d(Sid::FRET_DIAGRAM_FRET_NUMBER_FONT_SIZE) * display_mag());
    FontStyle f_style = st.style_v(Sid::FRET_DIAGRAM_FRET_NUMBER_FONT_STYLE).value<FontStyle>();
    f.set_bold(f_style & FontStyle::BOLD);
    f.set_italic(f_style & FontStyle::ITALIC);
    f.set_underline(f_style & FontStyle::UNDERLINE);
    f.set_strike(f_style & FontStyle::STRIKE);
    return f;
}

Font FretDiagram::fingering_font() const {
    const MStyle &st = style();
    Font f(st.style_st(Sid::FRET_DIAGRAM_FINGERING_FONT_FACE), Font::Type::TEXT);
    f.set_point_size_f(st.style_d(Sid::FRET_DIAGRAM_FINGERING_FONT_SIZE) * display_mag());
    FontStyle f_style = st.style_v(Sid::FRET_DIAGRAM_FINGERING_FONT_STYLE).value<FontStyle>();
    f.set_bold(f_style & FontStyle::BOLD);
    f.set_italic(f_style & FontStyle::ITALIC);
    f.set_underline(f_style & FontStyle::UNDERLINE);
    f.set_strike(f_style & FontStyle::STRIKE);
    return f;
}

loia::String FretDiagram::harmony_plain_text() const {
    Harmony *h = harmony();
    return h ? h->plain_text() : loia::String();
}

loia::String FretDiagram::harmony_display_text() const {
    Harmony *h = harmony();
    return h ? h->display_name() : loia::String();
}

///   if this is being done by the user, use undoSetHarmony instead

void FretDiagram::set_harmony(loia::String harmony_text) {
    Harmony *h = harmony();
    if (!h) {
        h = Factory::create_harmony(this);
        add(h);
    }

    h->set_harmony(harmony_text);
    h->set_xml_text(h->harmony_name());
    trigger_layout();
}

void FretDiagram::add_impl(EngravingItem *e) {
    e->set_ownership_parent(this);
    if (e->is_harmony()) {
        Harmony *h = to_harmony(e);
        harmony_ = EngravingObject::dom_handle(h);

        h->set_track(track());

        if (h->harmony_name().empty()) {
            if (s_diagram_pattern_to_harmonies_map.empty()) {
                read_harmony_to_diagram_file(::mu::engraving::harmony_to_diagram_file_path);
            }

            loia::String pattern = pattern_from_diagram();
            if (!pattern.empty()) {
                loia::Vec<loia::String> matched_harmonies = muse::value(s_diagram_pattern_to_harmonies_map, pattern);
                if (!matched_harmonies.empty()) {
                    h->set_harmony(matched_harmonies.front());
                }
            }
        }

        source_child_added(*this, e);

        e->added();
    } else {
        LOGW("FretDiagram: cannot add <%s>\n", e->type_name());
    }
}

void FretDiagram::remove_impl(EngravingItem *e) {
    if (e && e->dom_id() == harmony_.id) {
        harmony_ = {};
        source_child_removed(*this, e);
        e->removed();
    } else {
        LOGW("FretDiagram: cannot remove <%s>\n", e ? e->type_name() : "null");
    }
}

void FretDiagram::scan_elements_impl(loia::FnRef<void(EngravingItem *)> func) {
    func(this);

    // don't display harmony in palette
    if (Harmony *h = harmony()) {
        func(h);
    }
}

void FretDiagram::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    if (id == Pid::EXCLUDE_VERTICAL_ALIGN) {
        EngravingItem::change_property_impl(id, v, ps);

        bool val = v.to_bool();
        Harmony *h = harmony();
        if (h && h->exclude_vertical_align() != val) {
            h->change_property(Pid::EXCLUDE_VERTICAL_ALIGN, val, ps);
        }
        Segment *parent_seg = segment();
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

    EngravingItem::change_property_impl(id, v, ps);
}

PropertyValue FretDiagram::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::MAG: return user_mag();
        case Pid::FRET_STRINGS: return strings();
        case Pid::FRET_FRETS: return frets();
        case Pid::FRET_NUT: return show_nut();
        case Pid::FRET_OFFSET: return fret_offset();
        case Pid::ORIENTATION: return orientation_;
        case Pid::FRET_SHOW_FINGERINGS: return show_fingering_;
        case Pid::FRET_FINGERING: return fingering_;
        default: return EngravingItem::get_property_impl(property_id);
    }
}

bool FretDiagram::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::MAG: set_user_mag(v.to_double()); break;
        case Pid::FRET_STRINGS: set_strings(v.to_int()); break;
        case Pid::FRET_FRETS: set_frets(v.to_int()); break;
        case Pid::FRET_NUT: set_show_nut(v.to_bool()); break;
        case Pid::FRET_OFFSET: set_fret_offset(v.to_int()); break;
        case Pid::ORIENTATION: orientation_ = v.value<Orientation>(); break;
        case Pid::FRET_SHOW_FINGERINGS: set_show_fingering(v.to_bool()); break;
        case Pid::FRET_FINGERING: set_fingering(v.value<loia::Vec<int>>()); break;
        case Pid::EXCLUDE_VERTICAL_ALIGN: {
            set_exclude_vertical_align(v.to_bool());
            break;
        }
        default: return EngravingItem::set_property_impl(property_id, v);
    }
    trigger_layout();
    return true;
}

PropertyValue FretDiagram::property_default_impl(Pid pid) const {
    // We shouldn't style the fret offset
    if (pid == Pid::FRET_OFFSET) {
        return PropertyValue(0);
    } else if (pid == Pid::FRET_FINGERING) {
        return loia::Vec<int>::filled(strings_, 0);
    }

    for (const StyledProperty &p : *styled_properties()) {
        if (p.pid == pid) {
            if (property_type(pid) == PType::ABSOLUTE) {
                return style().style_absolute(p.sid);
            }
            return style().style_v(p.sid);
        }
    }
    return EngravingItem::property_default_impl(pid);
}

void FretDiagram::set_track_impl(track_idx_t val) {
    EngravingItem::set_track_impl(val);

    if (Harmony *h = harmony()) {
        h->set_track(val);
    }
}

void FretDiagram::set_fingering(loia::Vec<int> v) { fingering_ = loia::move(v); }

FretDiagram *FretDiagram::make_from_harmony_or_fret_diagram(const EngravingItem *harmony_or_fret_diagram) {
    IF_ASSERT_FAILED(!harmony_or_fret_diagram || !harmony_or_fret_diagram->is_harmony() || !harmony_or_fret_diagram->is_fret_diagram()) {
        return nullptr;
    }

    FretDiagram *fret_diagram = nullptr;

    if (harmony_or_fret_diagram->is_harmony() && !harmony_or_fret_diagram->ownership_parent()->is_fret_diagram()) {
        Harmony *harmony = to_harmony(harmony_or_fret_diagram)->clone();

        fret_diagram = Factory::create_fret_diagram(harmony_or_fret_diagram->score()->dummy());

        fret_diagram->update_diagram(harmony->plain_text());

        harmony->reset_property(Pid::OFFSET);
        harmony->set_property(Pid::ALIGN, Align(AlignH::HCENTER, AlignV::BASELINE));
        harmony->set_property_flags(Pid::ALIGN, PropertyFlags::UNSTYLED);

        fret_diagram->add(harmony);
    } else if (harmony_or_fret_diagram->is_harmony() && harmony_or_fret_diagram->ownership_parent()->is_fret_diagram()) {
        fret_diagram = to_fret_diagram(harmony_or_fret_diagram->ownership_parent())->clone();
    } else if (harmony_or_fret_diagram->is_fret_diagram()) {
        fret_diagram = to_fret_diagram(harmony_or_fret_diagram)->clone();
        fret_diagram->set_offset(PointF());
        if (!fret_diagram->harmony()) {
            //! generate from diagram and add harmony
            fret_diagram->add(Factory::create_harmony(fret_diagram));
        }
    }

    return fret_diagram;
}

bool FretDiagram::is_in_fret_box() const {
    EngravingObject *parent = ownership_parent();
    return parent ? parent->is_f_box() : false;
}

bool FretDiagram::is_custom(const loia::String &harmony_name_for_compare) const {
    if (harmony_name_for_compare.empty()) {
        return false;
    }

    static constexpr loia::Array props{Pid::FRET_STRINGS, Pid::FRET_FRETS, Pid::FRET_NUT, Pid::FRET_FINGERING};

    for (const Pid &pid : props) {
        if (pid == Pid::FRET_FINGERING) {
            if (custom(Pid::FRET_SHOW_FINGERINGS)) {
                return true;
            }
        } else if (custom(pid)) {
            return true;
        }
    }

    if (s_harmony_to_diagram_map.empty()) {
        read_harmony_to_diagram_file(::mu::engraving::harmony_to_diagram_file_path);
    }

    NoteSpellingType spelling_type = style().style_v(Sid::CHORD_SYMBOL_SPELLING).value<NoteSpellingType>();
    HarmonyMapKey key = create_harmony_map_key(harmony_name_for_compare, spelling_type, score()->chord_list());

    if (tpc_is_valid(key.root_tpc)) {
        key.root_tpc = canonical_enharmonic_tpc(key.root_tpc);
    }
    if (tpc_is_valid(key.bass_tpc)) {
        key.bass_tpc = canonical_enharmonic_tpc(key.bass_tpc);
    }

    loia::Vec<DiagramInfo> available_diagrams = muse::value(s_harmony_to_diagram_map, key);
    if (available_diagrams.empty()) {
        return true;
    }

    loia::String current_pattern = pattern_from_diagram();

    for (const DiagramInfo &diagram : available_diagrams) {
        if (diagram.diagram_pattern == current_pattern) {
            return false;
        }
    }

    return true;
}

void FretDiagram::read_harmony_to_diagram_file(loia::StrView file_path) const {
    auto data = muse::io::file_system()->read_file(file_path);
    if (!data) {
        LOGE() << data.error().message;
        return;
    }

    XmlReader reader(*data);

    auto harmony_to_diagram_map = rw::HarmonyToDiagramReader::read(reader);

    const ChordList *chord_list = score()->chord_list();
    const NoteSpellingType spelling_type = NoteSpellingType::STANDARD;

    for (auto &[key, value] : harmony_to_diagram_map) {
        HarmonyMapKey map_key = create_harmony_map_key(key, spelling_type, chord_list);

        if (tpc_is_valid(map_key.root_tpc)) {
            map_key.root_tpc = canonical_enharmonic_tpc(map_key.root_tpc);
        }
        if (tpc_is_valid(map_key.bass_tpc)) {
            map_key.bass_tpc = canonical_enharmonic_tpc(map_key.bass_tpc);
        }

        s_harmony_to_diagram_map[map_key].push_back({key, value.xml, value.pattern});
        s_diagram_pattern_to_harmonies_map[value.pattern].push_back(key);
    }

    // Keep pattern-to-harmony lookup independent of dense hash iteration order.
    for (auto &[pattern, harmonies] : s_diagram_pattern_to_harmonies_map) {
        loia::sort(harmonies.begin(), harmonies.end(), is_simpler_harmony_name);
    }
}

char32_t FretItem::marker_to_char(FretMarkerType t) {
    switch (t) {
        case FretMarkerType::CIRCLE: return U'O';
        case FretMarkerType::CROSS: return U'X';
        case FretMarkerType::NONE:
        default: return 0;
    }
}

const loia::Vec<FretItem::MarkerTypeNameItem> FretItem::marker_type_name_map = loia::Vec<FretItem::MarkerTypeNameItem>::of(
    FretItem::MarkerTypeNameItem{FretMarkerType::CIRCLE, "circle"}, FretItem::MarkerTypeNameItem{FretMarkerType::CROSS, "cross"},
    FretItem::MarkerTypeNameItem{FretMarkerType::NONE, "none"});

loia::String FretItem::marker_type_to_name(FretMarkerType t) {
    for (auto i : FretItem::marker_type_name_map) {
        if (i.mtype == t) {
            return muse::text_ops::from_ascii(i.name);
        }
    }

    ASSERT_X("Unrecognised FretMarkerType!");
    return loia::String(); // prevent compiler warnings
}

FretMarkerType FretItem::name_to_marker_type(loia::String n) {
    for (auto i : FretItem::marker_type_name_map) {
        if (n == i.name) {
            return i.mtype;
        }
    }
    LOGW("Unrecognised marker name!");
    return FretMarkerType::NONE; // default
}

const loia::Vec<FretItem::DotTypeNameItem> FretItem::dot_type_name_map = loia::Vec<FretItem::DotTypeNameItem>::of(
    FretItem::DotTypeNameItem{FretDotType::NORMAL, "normal"}, FretItem::DotTypeNameItem{FretDotType::CROSS, "cross"},
    FretItem::DotTypeNameItem{FretDotType::SQUARE, "square"}, FretItem::DotTypeNameItem{FretDotType::TRIANGLE, "triangle"});

loia::String FretItem::dot_type_to_name(FretDotType t) {
    for (auto i : FretItem::dot_type_name_map) {
        if (i.dtype == t) {
            return muse::text_ops::from_ascii(i.name);
        }
    }

    ASSERT_X("Unrecognised FretDotType!");
    return loia::String(); // prevent compiler warnings
}

FretDotType FretItem::name_to_dot_type(loia::String n) {
    for (auto i : FretItem::dot_type_name_map) {
        if (n == i.name) {
            return i.dtype;
        }
    }
    LOGW("Unrecognised dot name!");
    return FretDotType::NORMAL; // default
}
} // namespace mu::engraving
