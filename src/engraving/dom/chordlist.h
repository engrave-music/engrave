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

#pragma once

#include <loia/box.h>
#include <loia/btree.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "../types/types.h"

namespace muse::io {
struct IODevice;
} // namespace muse::io

namespace mu::engraving::compat {
struct ReadChordListHook;
} // namespace mu::engraving::compat

namespace mu::engraving::write {
struct Write470Features;
} // namespace mu::engraving::write

namespace mu::engraving {
struct ChordList;
struct MStyle;
struct Score;
struct XmlWriter;
struct XmlReader;

//---------------------------------------------------------
//   class HDegree
//---------------------------------------------------------

enum class HDegreeType : char { UNDEF, ADD, ALTER, SUBTRACT };

struct HDegree {
    HDegree() = default;

    inline HDegree(int v, int a, HDegreeType t) {
        value_ = v;
        alter_ = a;
        type_ = t;
    }

    inline int value() const { return value_; }

    inline int alter() const { return alter_; }

    inline HDegreeType type() const { return type_; }

    loia::String text() const;

private:
    int value_ = 0;
    int alter_ = 0; // -1, 0, 1  (b - - #)
    HDegreeType type_ = HDegreeType::UNDEF;
};

//---------------------------------------------------------
//   HChord
//---------------------------------------------------------

struct HChord {
    HChord() = default;

    inline HChord(int k) { keys_ = k; }

    HChord(int a, int b, int c = -1, int d = -1, int e = -1, int f = -1, int g = -1, int h = -1, int i = -1, int k = -1, int l = -1);
    HChord(const loia::String &);

    void rotate(int semi_tones);

    inline bool contains(int key) const // key in chord?
    {
        return (1 << (key % 12)) & keys_;
    }

    inline HChord &operator+=(int key) {
        keys_ |= (1 << (key % 12));
        return *this;
    }

    inline HChord &operator-=(int key) {
        keys_ &= ~(1 << (key % 12));
        return *this;
    }

    inline bool operator==(const HChord &o) const noexcept { return keys_ == o.keys_; }

    inline int get_keys() const { return keys_; }

    void print() const;

    loia::String name(int tpc) const;
    loia::String voicing() const;
    void add(const loia::Vec<HDegree> &degree_list);

protected:
    int keys_ = 0;

private:
    loia::String str_;
};

//---------------------------------------------------------
//   RenderAction
//    Render commands to be passed to and executed by Harmony
//---------------------------------------------------------

struct RenderActionSet {
    RenderActionSet() noexcept = default;

    inline RenderActionSet(loia::String s, bool render_text = true) noexcept : text_(loia::move(s)), render_text_(render_text) {}

    inline const loia::String &text() const noexcept { return text_; }

    inline bool render_text() const noexcept { return render_text_; }

    bool operator==(const RenderActionSet &) const noexcept = default;

private:
    loia::String text_;
    bool render_text_ = true;
};

struct RenderActionMove {
    RenderActionMove() noexcept = default;

    inline RenderActionMove(double movex, double movey, bool scaled = false) noexcept : vec_(PointF(movex, movey)), scaled_(scaled) {}

    inline double x() const noexcept { return vec_.x(); }

    inline double y() const noexcept { return vec_.y(); }

    inline PointF vec() const noexcept { return vec_; }

    inline bool scaled() const noexcept { return scaled_; }

    inline bool operator==(const RenderActionMove &o) const noexcept { return vec_ == o.vec_ && scaled_ == o.scaled_; }

private:
    PointF vec_ = PointF(0.0, 0.0);
    bool scaled_ = false;
};

struct RenderActionMoveXHeight {
    RenderActionMoveXHeight() noexcept = default;

    inline RenderActionMoveXHeight(bool up, bool scaled = false) noexcept : up_(up), scaled_(scaled) {}

    inline bool up() const noexcept { return up_; }

    inline bool scaled() const noexcept { return scaled_; }

    bool operator==(const RenderActionMoveXHeight &) const noexcept = default;

private:
    bool up_ = true;
    bool scaled_ = false;
};

struct RenderActionPush {
    bool operator==(const RenderActionPush &) const noexcept = default;
};

struct RenderActionPop {
    RenderActionPop() noexcept = default;

    inline RenderActionPop(bool popx, bool popy) noexcept : popx_(popx), popy_(popy) {}

    inline bool pop_x() const noexcept { return popx_; }

    inline bool pop_y() const noexcept { return popy_; }

    bool operator==(const RenderActionPop &) const noexcept = default;

private:
    bool popx_ = true;
    bool popy_ = true;
};

struct RenderActionNote {
    bool operator==(const RenderActionNote &) const noexcept = default;
};

struct RenderActionAccidental {
    bool operator==(const RenderActionAccidental &) const noexcept = default;
};

struct RenderActionStopHAlign {
    bool operator==(const RenderActionStopHAlign &) const noexcept = default;
};

struct RenderActionScale {
    RenderActionScale() noexcept = default;

    inline RenderActionScale(double scale) noexcept : scale_(scale) {}

    inline double scale() const noexcept { return scale_; }

    bool operator==(const RenderActionScale &) const noexcept = default;

private:
    double scale_ = 1.0;
};

struct RenderActionParen {
    RenderActionParen() noexcept = default;

    inline explicit RenderActionParen(DirectionH direction) noexcept : direction_(direction) {}

    inline DirectionH direction() const noexcept { return direction_; }

    bool operator==(const RenderActionParen &) const noexcept = default;

private:
    DirectionH direction_ = DirectionH::LEFT;
};

struct RenderAction {
    enum class RenderActionType : char { SET, MOVE, MOVEXHEIGHT, PUSH, POP, NOTE, ACCIDENTAL, STOPHALIGN, SCALE, PAREN };

    using Payload = loia::Variant<RenderActionSet, RenderActionMove, RenderActionMoveXHeight, RenderActionPush, RenderActionPop,
                                  RenderActionNote, RenderActionAccidental, RenderActionStopHAlign, RenderActionScale, RenderActionParen>;

    RenderAction() noexcept = default;

    inline RenderAction(RenderActionSet a) noexcept : payload_(loia::move(a)) {}

    inline RenderAction(RenderActionMove a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionMoveXHeight a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionPush a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionPop a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionNote a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionAccidental a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionStopHAlign a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionScale a) noexcept : payload_(a) {}

    inline RenderAction(RenderActionParen a) noexcept : payload_(a) {}

    static inline RenderAction set(loia::String s) noexcept { return RenderActionSet(loia::move(s), true); }

    static inline RenderAction move_text_width(loia::String s) noexcept { return RenderActionSet(loia::move(s), false); }

    static inline RenderAction move(double movex, double movey) noexcept { return RenderActionMove(movex, movey, false); }

    static inline RenderAction move_scaled(double movex, double movey) noexcept { return RenderActionMove(movex, movey, true); }

    static inline RenderAction move_x_height(bool up) noexcept { return RenderActionMoveXHeight(up, false); }

    static inline RenderAction move_x_height_scaled(bool up) noexcept { return RenderActionMoveXHeight(up, true); }

    static inline RenderAction push() noexcept { return RenderActionPush{}; }

    static inline RenderAction pop() noexcept { return RenderActionPop(true, true); }

    static inline RenderAction pop_x() noexcept { return RenderActionPop(true, false); }

    static inline RenderAction pop_y() noexcept { return RenderActionPop(false, true); }

    static inline RenderAction note() noexcept { return RenderActionNote{}; }

    static inline RenderAction accidental() noexcept { return RenderActionAccidental{}; }

    static inline RenderAction stop_h_align() noexcept { return RenderActionStopHAlign{}; }

    static inline RenderAction scale(double s) noexcept { return RenderActionScale(s); }

    static inline RenderAction paren_left() noexcept { return RenderActionParen(DirectionH::LEFT); }

    static inline RenderAction paren_right() noexcept { return RenderActionParen(DirectionH::RIGHT); }

    inline RenderActionType action_type() const noexcept { return static_cast<RenderActionType>(payload_.index()); }

    inline const Payload &payload() const noexcept { return payload_; }

    inline Payload &payload() noexcept { return payload_; }

    template <typename T>
    const T *get_if() const noexcept {
        return loia::get_if<T>(&payload_);
    }

    template <typename T>
    T *get_if() noexcept {
        return loia::get_if<T>(&payload_);
    }

    template <typename T>
    const T &as() const {
        return loia::get<T>(payload_);
    }

    void print() const;

    inline bool operator==(const RenderAction &o) const noexcept { return payload_ == o.payload_; }

private:
    static void print(RenderActionType type, const loia::String &info);

    Payload payload_;
};

//---------------------------------------------------------
//   ChordToken
//    Reads/represents the <token> tag in chord XML files
//---------------------------------------------------------

enum class ChordTokenClass : char { ALL, QUALITY, EXTENSION, MODIFIER, TYPE, ACCIDENTAL };

struct ChordToken {
    ChordTokenClass token_class;
    loia::Vec<loia::String> names;
    loia::Vec<RenderAction> render_list;
    void read(XmlReader &);
    void write(XmlWriter &) const;

    inline bool is_valid() const { return !names.empty(); }
};

//---------------------------------------------------------
//   ParsedChord
//    Extracts quality, extension & modifiers from a string eg. "m7#11"
//    Generates a list of render instructions to lay this chord out
//---------------------------------------------------------

struct ParsedChord {
    friend struct ChordList;
    ParsedChord() = default;

    bool parse(const loia::String &, const ChordList *, bool syntax_only = false, bool prefer_minor = false);
    loia::String from_xml(const loia::String &, const loia::String &, const loia::String &, const loia::String &,
                          const loia::Vec<HDegree> &, const ChordList *);
    const loia::Vec<RenderAction> &render_list(const ChordList *cl, bool stacked);

    inline bool parseable() const { return parseable_; }

    inline bool understandable() const { return understandable_; }

    inline const loia::String &name() const { return name_; }

    inline const loia::String &quality() const { return quality_; }

    inline const loia::String &extension() const { return extension_; }

    inline const loia::String &modifiers() const { return modifiers_; }

    inline const loia::Vec<loia::String> &modifier_list() const { return modifier_list_; }

    inline const loia::String &xml_kind() const { return xml_kind_; }

    inline const loia::String &xml_text() const { return xml_text_; }

    inline const loia::String &xml_symbols() const { return xml_symbols_; }

    inline const loia::String &xml_parens() const { return xml_parens_; }

    inline const loia::Vec<loia::String> &xml_degrees() const { return xml_degrees_; }

    inline int keys() const { return chord_.get_keys(); }

    inline const loia::String &handle() const { return handle_; }

    inline operator loia::String() const { return handle_; }

    inline bool operator==(const ParsedChord &c) const noexcept { return this->handle_ == c.handle_; }

private:
    void configure(const ChordList *);
    void correct_xml_text(const loia::String &s = loia::String());
    void add_token(loia::String, ChordTokenClass);

    loia::String name_;
    loia::String handle_;
    loia::String quality_;
    loia::String extension_;
    loia::String modifiers_;
    loia::Vec<loia::String> modifier_list_;
    loia::Vec<ChordToken> token_list_;
    loia::Vec<RenderAction> render_list_;
    loia::String xml_kind_;
    loia::String xml_text_;
    loia::String xml_symbols_;
    loia::String xml_parens_;
    loia::Vec<loia::String> xml_degrees_;
    loia::Vec<loia::String> major_, minor_, diminished_, augmented_, lower_, raise_, mod_, symbols_;
    HChord chord_;
    bool parseable_ = false;
    bool understandable_ = false;
};

//---------------------------------------------------------
//   ChordDescription
//    Describes chord quality, extensions and modifiers. eg. m7#11
//---------------------------------------------------------

struct ChordDescription {
    int id = 0;                    // Chord id number (Band In A Box Chord Number)
    loia::Vec<loia::String> names; // list of alternative chord names
                                   // that will by recognized from keyboard entry (without root/base)
    loia::Vec<ParsedChord> parsed_chords;
    // parsed forms of primary name (optionally also include parsed forms of other names)
    loia::String xml_kind;               // MusicXML: kind
    loia::String xml_text;               // MusicXML: kind text=
    loia::String xml_symbols;            // MusicXML: kind use-symbols=
    loia::String xml_parens;             // MusicXML: kind parentheses-degrees=
    loia::Vec<loia::String> xml_degrees; // MusicXML: list of degrees (if any)
    HChord chord;                        // C based chord
    loia::Vec<RenderAction> render_list;
    loia::Vec<RenderAction> render_list_stacked;
    bool generated = false;
    bool render_list_generated = false;
    bool export_ok = false;

    inline ChordDescription() {}

    ChordDescription(int);
    ChordDescription(const loia::String &);

    inline loia::String quality() const { return quality_; }

    void complete(ParsedChord *pc, const ChordList *);
    void read(XmlReader &);
    void write(XmlWriter &) const;

private:
    loia::String quality_;
};

//---------------------------------------------------------
//   ChordSymbol
//    Represents the <sym> tag in chord XML files
//---------------------------------------------------------

struct ChordSymbol {
    int font_idx = -1;
    loia::String name;
    loia::String value;
    char32_t code = 0;

    inline bool is_valid() const { return font_idx != -1; }
};

//---------------------------------------------------------
//   ChordFont
//    Represents the <font> tag in chord XML files
//---------------------------------------------------------

struct ChordFont {
    loia::String family;
    loia::String font_class;
    double mag = 1.0;
    bool music_symbol_text = false;
};

//---------------------------------------------------------
//   ChordList
//    Reads chord XML files and stores the list of known chords
//---------------------------------------------------------

// Parsing a later harmony can insert a chord while earlier descriptions are still referenced.
struct ChordDescriptions : loia::BTreeMap<int, loia::Box<ChordDescription>> {
    ChordDescriptions() = default;
    ChordDescriptions(const ChordDescriptions &);
    ChordDescriptions(ChordDescriptions &&) = default;

    inline ChordDescriptions &operator=(ChordDescriptions other) {
        swap(other);
        return *this;
    }
};

struct ChordList : ChordDescriptions {

public:
    ChordList owned_copy() const;
    loia::Vec<ChordFont> fonts;
    loia::Vec<RenderAction> render_list_root;
    loia::Vec<RenderAction> render_list_function;
    loia::Vec<RenderAction> render_list_bass;
    loia::Vec<RenderAction> render_list_bass_offset;
    loia::Vec<ChordToken> chord_token_list;
    static int private_id;

    inline bool auto_adjust() const { return auto_adjust_; }

    inline double nominal_mag() const { return nmag_; }

    inline double nominal_adjust() const { return nadjust_; }

    inline bool stack_modifiers() const { return stack_modifiers_; }

    inline bool exclude_mods_h_align() const { return exclude_mods_h_align_; }

    inline double stacked_modifier_mag() const { return stackedmmag_; }

    inline const ChordStylePreset &chord_preset() const { return chord_preset_; }

    void configure_auto_adjust(double emag = 1.0, double eadjust = 0.0, double mmag = 1.0, double madjust = 0.0, double stackedmmag = 0.0,
                               bool stack_modifiers = false, bool exclude_mods_h_align = false, loia::String symbol_font = "",
                               const ChordStylePreset &preset = ChordStylePreset::STANDARD);
    double position(const loia::Vec<loia::String> &names, bool stack_modifiers, bool super_script, ChordTokenClass ctc,
                    loia::usize modifier_idx, loia::usize nmodifiers) const;

    void check_chord_list(const MStyle &style);
    bool read(const loia::String &name);
    bool read(muse::io::IODevice *device);
    bool write(const loia::String &) const;
    bool write(muse::io::IODevice *device, bool transaction_snapshot = false) const;

    // A 4.70 export carries only a custom list that defines something.
    bool has_470_content() const;
    // 4.7.6 reads an inline list on top of a preset it loaded earlier, so an inline list is valid only when
    // it restates or extends that preset. `embedded_excerpt` is the excerpt whose list is written inside its
    // master's file and whose preset follows the master style; null selects the default-style preset of a
    // top-level score, including an excerpt exported on its own.
    loia::Optional<loia::String> validate_470(bool inline_preset_diff, const Score *embedded_excerpt = nullptr) const;
    bool valid_470(bool inline_preset_diff, const Score *embedded_excerpt = nullptr) const;
    // Writes nothing and returns false when valid_470 fails. Without `inline_preset_diff` the output is a
    // complete chordlist.xml document; with it, a ChordList element holding only what the preset lacks.
    bool write_470(XmlWriter &xml, bool inline_preset_diff, const Score *embedded_excerpt = nullptr) const;

    bool loaded() const;

    inline bool has_symbols() const { return !symbols_.empty(); }

    void unload();

    const ChordDescription *description(int id) const;
    ChordSymbol symbol(const loia::String &s) const;
    ChordToken token(const loia::String &s, ChordTokenClass) const;

    inline void set_custom_chord_list(bool t) { custom_chord_list_ = t; }

    inline bool custom_chord_list() const { return custom_chord_list_; }

private:

    friend struct compat::ReadChordListHook;

    void read(XmlReader &xml);
    void write(XmlWriter &xml) const;

    struct Plan470;
    bool plan_470(Plan470 &plan, bool inline_preset_diff, const Score *embedded_excerpt) const;
    bool subtract_470_preset(Plan470 &plan, const Score *embedded_excerpt) const;

    loia::BTreeMap<loia::String, ChordSymbol> symbols_;
    bool auto_adjust_ = false;
    bool stack_modifiers_ = false;
    bool exclude_mods_h_align_ = false;
    ChordStylePreset chord_preset_ = ChordStylePreset::STANDARD;
    double nmag_ = 1.0, nadjust_ = 0.0; // adjust values are measured in percentage
    double emag_ = 1.0, eadjust_ = 0.0; // (which is then applied to the height of the font)
    double mmag_ = 1.0, madjust_ = 0.0, stackedmmag_ = 0.0;
    loia::String symbol_text_font_ = "";

    bool custom_chord_list_ = false; // if true, chordlist will be saved as part of score
};

// Callable as write::Write470Validator. An MSCZ export keeps the selected score's list in chordlist.xml;
// every other list is written inline and must agree with its preset.
struct ChordList470Validator {
    const Score *selected = nullptr;
    bool sidecar = false;

    loia::Optional<loia::String> operator()(const Score &score, const write::Write470Features &features) const;
};
} // namespace mu::engraving
