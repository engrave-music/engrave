module;
#include <loia/macros/assert.h>

#include "muse/macros/global.h"

export module engrave.engraving.dom:infra;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;

export extern "C++" {

    namespace mu::engraving {
    struct PaddingTables;
    struct MutationSession;
    struct ScoreAutomationController;
    struct XmlReader;
    struct XmlWriter;
    struct MscLoader;
    } // namespace mu::engraving

    namespace mu::engraving::rendering::score {
    struct ScoreRenderer;
    } // namespace mu::engraving::rendering::score

    namespace mu::engraving::rw {
    struct ReadInOutData;
    struct Reader;
    } // namespace mu::engraving::rw

    namespace mu::engraving::write {
    struct Writer;
    struct WriteContext;
    struct Write470Features;
    struct MeasureWrite;
    } // namespace mu::engraving::write

    namespace mu::engraving::compat {
    struct ReadChordListHook;
    } // namespace mu::engraving::compat

} // extern "C++"

export namespace mu::engraving {
// Map from origin track to shared track
using SharedTrackMap = loia::BTreeMap<track_idx_t, track_idx_t>;

struct RenderedStaveSharingState {
    SharedTrackMap shared_track_map;
    bool is_user_map_valid = false;
    bool capacity_exhausted = false;
    bool operator==(const RenderedStaveSharingState &) const noexcept = default;
};

using RenderedStaveSharingStates = loia::FlatMap<Fraction, RenderedStaveSharingState>;
} // namespace mu::engraving

// --- src/engraving/dom/authoredoverride.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct Chord;
struct ChordHookData;
struct ChordStemData;
struct ChordStemSlashData;
struct EngravingItem;
struct EngravingObject;
struct GuitarBend;
struct GuitarBendHoldSegmentData;
struct GuitarBendSegmentData;
struct LineSegmentDataBase;
struct NoteDotData;
struct NoteParenthesisInfo;
struct ParenthesisData;
struct SLine;
struct SlurTieSegmentData;
struct Tapping;
struct TappingHalfSlurData;
struct TDuration;
struct ValueTextData;
class EIDRegister;

enum class AuthoredChildRole : loia::u8 {
    NONE,
    STEM,
    HOOK,
    STEM_SLASH,
    DOT,
    PAREN_LEFT,
    PAREN_RIGHT,
    TUPLET_NUMBER,
    BEAM_FRAGMENT,
    SPANNER_SEGMENT,
    SEGMENT_TEXT,
    // Nested spanners use subordinal 0 for the parent, 1 for segment ordinals.
    HOLD_LINE,
    TAPPING_SLUR_ABOVE,
    TAPPING_SLUR_BELOW
};

// Direction qualifies the legacy fragment ordinal; it is not a system/page key.
struct AuthoredChildKey {
    AuthoredChildRole role = AuthoredChildRole::NONE;
    loia::u8 direction = 0;
    loia::u32 ordinal = 0;
    loia::u32 subordinal = 0;
    AuthoredChildKey() = default;

    inline AuthoredChildKey(AuthoredChildRole role, loia::u32 ordinal = 0, loia::u8 direction = 0, loia::u32 subordinal = 0)
        : role(role), direction(direction), ordinal(ordinal), subordinal(subordinal) {}

    bool operator==(const AuthoredChildKey &) const noexcept = default;

    inline loia::StrongOrdering operator<=>(const AuthoredChildKey &other) const noexcept {
        if (auto c = role <=> other.role; c != 0) return c;
        if (auto c = ordinal <=> other.ordinal; c != 0) return c;
        if (auto c = subordinal <=> other.subordinal; c != 0) return c;
        return direction <=> other.direction;
    }
};

enum class AuthoredOverrideUnit : loia::u8 { NATIVE, SPATIUM, MILLIMETRE };

struct AuthoredOverrideEntry {
    AuthoredChildKey child;
    Pid pid = Pid::END;
    PropertyValue value;
    PropertyFlags flags = PropertyFlags::NOSTYLE;
    AuthoredOverrideUnit unit = AuthoredOverrideUnit::NATIVE;
};

struct AuthoredOverrideCarrier {
    AuthoredChildKey child;
    ElementType type = ElementType::INVALID;
    EID legacy_eid = EID::invalid();
    track_idx_t track = muse::nidx;
};

struct AuthoredOverrideTable {
    loia::Vec<AuthoredOverrideEntry> entries;
    loia::Vec<AuthoredOverrideCarrier> carriers;

    const AuthoredOverrideEntry *find(AuthoredChildKey child, Pid pid) const;
    void set(AuthoredOverrideEntry entry);
    void erase(AuthoredChildKey child, Pid pid);
    const AuthoredOverrideCarrier *carrier(AuthoredChildKey child) const;
    void set_carrier(AuthoredOverrideCarrier carrier);
    void erase_carrier(AuthoredChildKey child);
    bool has_entries(AuthoredChildKey child) const;
};

bool nested_spanner_role(AuthoredChildRole role);
AuthoredOverrideTable *authored_override_table(EngravingItem *owner);
const AuthoredOverrideTable *authored_override_table(const EngravingItem *owner);
// Values use engine property units; the table retains normalized wire coordinates.
loia::Optional<PropertyValue> child_override(const EngravingItem &owner, AuthoredChildKey key, Pid pid);
bool set_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags);
bool reset_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid);
void apply_dot_overrides(const EngravingItem &owner, loia::u32 ordinal, NoteDotData &dot);
void apply_stem_overrides(const Chord &chord, ChordStemData &stem);
void apply_hook_overrides(const Chord &chord, ChordHookData &hook);
void apply_stem_slash_overrides(const Chord &chord, ChordStemSlashData &slash);
void apply_chord_parenthesis_overrides(const Chord &chord, loia::u32 group_idx, bool is_left, const NoteParenthesisInfo &info,
                                       ParenthesisData &paren);
void apply_value_text_overrides(const EngravingItem &owner, AuthoredChildKey key, ValueTextData &text);
void apply_slur_tie_segment_overrides(const EngravingItem &owner, AuthoredChildKey key, SlurTieSegmentData &seg);
void apply_tapping_half_slur_overrides(const Tapping &tapping, AuthoredChildRole role, bool tab_staff, TappingHalfSlurData &slur);
void apply_line_segment_overrides(const SLine &owner, AuthoredChildKey key, LineSegmentDataBase &seg);
void apply_guitar_bend_segment_overrides(const GuitarBend &owner, AuthoredChildKey key, GuitarBendSegmentData &seg);
void apply_guitar_bend_hold_overrides(const GuitarBend &bend);
void apply_guitar_bend_hold_segment_overrides(const GuitarBend &bend, loia::u32 seg_idx, GuitarBendHoldSegmentData &seg);
void clone_authored_overrides(AuthoredOverrideTable &destination, const AuthoredOverrideTable &source, EIDRegister &registry);

} // namespace mu::engraving

// --- src/engraving/dom/chordlist.h ---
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

export namespace mu::engraving {
struct ChordList;
struct MStyle;
struct Score;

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

// --- src/engraving/dom/clonedispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingItem;

struct CloneDispatch {
    static EngravingItem *clone(const EngravingItem &item);

private:
    struct Impl;
};
} // namespace mu::engraving

// --- src/engraving/dom/destroydispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingObject;

struct DestroyDispatch {
    static void destroy(EngravingObject *o) noexcept;

private:
    struct Impl;
};
} // namespace mu::engraving

// --- src/engraving/dom/domid.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

struct Accidental;
struct Arpeggio;
struct Articulation;
struct BSymbol;
struct Beam;
struct BracketItem;
struct Chord;
struct ChordRest;
struct DeadSlapped;
struct DummyParent;
struct DurationElement;
struct EngravingItem;
struct EngravingObject;
struct FiguredBassItem;
struct Hairpin;
struct Harmony;
struct HarpPedalDiagram;
struct Lyrics;
struct LyricsLine;
struct MMRestRange;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct MeasureNumber;
struct Note;
struct Ornament;
struct Parenthesis;
struct Part;
struct Rest;
struct Score;
struct Segment;
struct SharedPart;
struct Slur;
struct SoundFlag;
struct Spacer;
struct Spanner;
struct Staff;
struct StringTunings;
struct SystemDivider;
struct Text;
struct Tie;
struct TimeSig;
struct TremoloSingleChord;
struct TremoloTwoChord;
struct Tuplet;

static_assert(tot_element_types <= 255, "ElementType must fit in the 8-bit DomId type tag");

enum class DomPoolKind : loia::u8 {
    Heap = 0,
    AuthoredPool = 1,
    LayoutPool = 2,
};

struct DomId {
    static constexpr loia::u32 layout_pool_bit = 0x80000000u;
    static constexpr loia::u32 slot_mask = 0x7FFFFFFFu;
    static constexpr loia::u32 gen_mask = 0x00FFFFFFu;
    static constexpr loia::u32 max_generation = 0x00FFFFFFu;
    static constexpr loia::u32 type_shift = 24u;

    loia::u32 slot = 0;
    loia::u32 gen_type = 0;

    constexpr bool is_null() const noexcept { return (slot & slot_mask) == 0; }

    explicit constexpr operator bool() const noexcept { return !is_null(); }

    constexpr bool is_layout_pool() const noexcept { return (slot & layout_pool_bit) != 0; }

    constexpr loia::u32 index() const noexcept {
        LOIA_DEBUG_ASSERT(!is_null());
        return (slot & slot_mask) - 1u;
    }

    constexpr loia::u32 generation() const noexcept { return gen_type & gen_mask; }

    constexpr ElementType type() const noexcept { return static_cast<ElementType>(gen_type >> type_shift); }

    static constexpr DomId make(loia::u32 slot1, loia::u32 gen, ElementType type, bool layout_pool = false) noexcept {
        LOIA_DEBUG_ASSERT(slot1 != 0 && (slot1 & layout_pool_bit) == 0);
        LOIA_DEBUG_ASSERT(gen >= 1u && gen <= max_generation);
        return DomId{
            slot1 | (layout_pool ? layout_pool_bit : 0u),
            (static_cast<loia::u32>(static_cast<unsigned char>(type)) << type_shift) | (gen & gen_mask),
        };
    }

    constexpr auto operator<=>(const DomId &) const noexcept = default;
};

static_assert(sizeof(DomId) == 8 && alignof(DomId) == 4);

template <typename T>
struct DomHandle {
    DomId id{};

    constexpr DomHandle() noexcept = default;

    explicit constexpr DomHandle(DomId raw) noexcept : id(raw) {}

    template <typename U, loia::enable_if_t<!loia::is_same_v<T, U> && loia::is_base_of_v<T, U>, int> = 0>
    constexpr DomHandle(DomHandle<U> other) noexcept : id(other.id) {}

    template <typename Derived>
    constexpr DomHandle<Derived> as() const noexcept {
        static_assert(loia::is_base_of_v<T, Derived>);
        return DomHandle<Derived>{id};
    }

    constexpr bool is_null() const noexcept { return id.is_null(); }

    constexpr bool is_layout_pool() const noexcept { return id.is_layout_pool(); }

    explicit constexpr operator bool() const noexcept { return static_cast<bool>(id); }

    constexpr loia::u32 index() const noexcept { return id.index(); }

    constexpr loia::u32 generation() const noexcept { return id.generation(); }

    constexpr ElementType type() const noexcept { return id.type(); }

    constexpr auto operator<=>(const DomHandle &) const noexcept = default;
};

using ObjectId = DomHandle<EngravingObject>;
using ItemId = DomHandle<EngravingItem>;
using ScoreId = DomHandle<Score>;
using MasterScoreId = DomHandle<MasterScore>;
using DummyParentId = DomHandle<DummyParent>;
using NoteId = DomHandle<Note>;
using ChordId = DomHandle<Chord>;
using RestId = DomHandle<Rest>;
using ChordRestId = DomHandle<ChordRest>;
using DurationElementId = DomHandle<DurationElement>;
using SegmentId = DomHandle<Segment>;
using MeasureId = DomHandle<Measure>;
using MeasureBaseId = DomHandle<MeasureBase>;
using MeasureNumberId = DomHandle<MeasureNumber>;
using MMRestRangeId = DomHandle<MMRestRange>;
using SpacerId = DomHandle<Spacer>;
using TextId = DomHandle<Text>;
using BracketItemId = DomHandle<BracketItem>;
using SystemDividerId = DomHandle<SystemDivider>;
using SpannerId = DomHandle<Spanner>;
using TupletId = DomHandle<Tuplet>;
using BeamId = DomHandle<Beam>;
using ArpeggioId = DomHandle<Arpeggio>;
using ArticulationId = DomHandle<Articulation>;
using AccidentalId = DomHandle<Accidental>;
using BSymbolId = DomHandle<BSymbol>;
using DeadSlappedId = DomHandle<DeadSlapped>;
using FiguredBassItemId = DomHandle<FiguredBassItem>;
using HarmonyId = DomHandle<Harmony>;
using LyricsLineId = DomHandle<LyricsLine>;
using OrnamentId = DomHandle<Ornament>;
using ParenthesisId = DomHandle<Parenthesis>;
using SoundFlagId = DomHandle<SoundFlag>;
using TremoloSingleChordId = DomHandle<TremoloSingleChord>;
using TremoloTwoChordId = DomHandle<TremoloTwoChord>;
using StaffId = DomHandle<Staff>;
using PartId = DomHandle<Part>;
using SharedPartId = DomHandle<SharedPart>;
using TieId = DomHandle<Tie>;
using SlurId = DomHandle<Slur>;
using LyricsId = DomHandle<Lyrics>;
using HairpinId = DomHandle<Hairpin>;
using HarpPedalDiagramId = DomHandle<HarpPedalDiagram>;
using StringTuningsId = DomHandle<StringTunings>;
using TimeSigId = DomHandle<TimeSig>;

static_assert(sizeof(ObjectId) == 8 && alignof(ObjectId) == 4);
static_assert(sizeof(NoteId) == 8 && alignof(NoteId) == 4);

template <typename T>
T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept;

template <typename T>
struct DomHandleRange {
    using value_type = T *;
    using size_type = loia::usize;
    using difference_type = loia::isize;

    struct Iterator {
        using value_type = T *;
        using difference_type = loia::isize;
        using pointer = void;
        using reference = T *;

        constexpr Iterator() noexcept = default;

        constexpr Iterator(const Score *score, const DomHandle<T> *ptr) noexcept : score_(score), ptr_(ptr) {}

        T *operator*() const noexcept { return resolve_dom_handle(score_, *ptr_); }

        T *operator[](difference_type n) const noexcept { return resolve_dom_handle(score_, ptr_[n]); }

        constexpr Iterator &operator++() noexcept {
            ++ptr_;
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator tmp = *this;
            ++ptr_;
            return tmp;
        }

        constexpr Iterator &operator--() noexcept {
            --ptr_;
            return *this;
        }

        constexpr Iterator operator--(int) noexcept {
            Iterator tmp = *this;
            --ptr_;
            return tmp;
        }

        constexpr Iterator &operator+=(difference_type n) noexcept {
            ptr_ += n;
            return *this;
        }

        constexpr Iterator &operator-=(difference_type n) noexcept {
            ptr_ -= n;
            return *this;
        }

        friend constexpr Iterator operator+(Iterator it, difference_type n) noexcept { return it += n; }

        friend constexpr Iterator operator+(difference_type n, Iterator it) noexcept { return it += n; }

        friend constexpr Iterator operator-(Iterator it, difference_type n) noexcept { return it -= n; }

        friend constexpr difference_type operator-(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ - b.ptr_; }

        friend constexpr bool operator==(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ == b.ptr_; }

        friend constexpr loia::StrongOrdering operator<=>(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ <=> b.ptr_; }

    private:
        const Score *score_ = nullptr;
        const DomHandle<T> *ptr_ = nullptr;
    };

    constexpr DomHandleRange() noexcept = default;

    constexpr DomHandleRange(const Score *score, loia::Span<const DomHandle<T>> handles) noexcept : score_(score), handles_(handles) {}

    constexpr Iterator begin() const noexcept { return Iterator(score_, handles_.data()); }

    constexpr Iterator end() const noexcept { return Iterator(score_, handles_.data() + handles_.size()); }

    constexpr Iterator cbegin() const noexcept { return begin(); }

    constexpr Iterator cend() const noexcept { return end(); }

    constexpr loia::usize size() const noexcept { return handles_.size(); }

    constexpr bool empty() const noexcept { return handles_.empty(); }

    T *operator[](loia::usize idx) const noexcept { return resolve_dom_handle(score_, handles_[idx]); }

    T *front() const noexcept { return resolve_dom_handle(score_, handles_.front()); }

    T *back() const noexcept { return resolve_dom_handle(score_, handles_.back()); }

    constexpr loia::Span<const DomHandle<T>> handles() const noexcept { return handles_; }

    loia::Vec<T *> to_vec() const {
        loia::Vec<T *> out;
        out.reserve(handles_.size());
        for (DomHandle<T> h : handles_) {
            out.push_back(resolve_dom_handle(score_, h));
        }
        return out;
    }

private:
    const Score *score_ = nullptr;
    loia::Span<const DomHandle<T>> handles_{};
};

} // namespace mu::engraving

export namespace loia {
template <>
struct Hash<mu::engraving::DomId> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const mu::engraving::DomId &id) const noexcept {
        const u64 packed = (static_cast<u64>(id.gen_type) << 32) | static_cast<u64>(id.slot);
        return hash_u64(packed);
    }
};

template <typename T>
struct Hash<mu::engraving::DomHandle<T>> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const mu::engraving::DomHandle<T> &h) const noexcept { return Hash<mu::engraving::DomId>{}(h.id); }
};
} // namespace loia

// --- src/engraving/dom/elementmap.h ---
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

export namespace mu::engraving {
struct EngravingItem;

//---------------------------------------------------------
//   ElementMap
//---------------------------------------------------------

struct ElementMap : loia::HashMap<EngravingItem *, EngravingItem *> {
public:
    inline ElementMap() {}

    EngravingItem *find_new(EngravingItem *o) const;
    void add(EngravingItem *o, EngravingItem *n);
};
} // namespace mu::engraving

// --- src/engraving/dom/elementtypetraits.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

struct ElementTypeTraits {
    bool is_engraving_item = true;
    bool is_text_base = false;
    bool allow_time_anchor = false;
    bool position_relative_to_notehead_rest = false;
    bool is_in_spanner_map = true;
    bool can_be_excluded_from_other_parts = false;
    bool has_voice_assignment_properties = false;
    unsigned char spanner_anchor = 0; // matches Spanner::Anchor (0=SEGMENT, 1=MEASURE, 2=CHORDREST, 3=NOTE)
    Sid default_pos_above = Sid::NOSTYLE;
    Sid default_pos_below = Sid::NOSTYLE;
};

extern constinit const loia::Array<ElementTypeTraits, 256> g_element_type_traits;

inline const ElementTypeTraits &element_type_traits(ElementType type) noexcept {
    return g_element_type_traits[static_cast<unsigned char>(type)];
}

} // namespace mu::engraving

// --- src/engraving/dom/flat_interval_index.h ---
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

export namespace mu::engraving {

template <typename Value, typename Scalar = int>
struct FlatInterval {
    Scalar start{};
    Scalar stop{};
    Value value{};

    constexpr FlatInterval() = default;

    constexpr FlatInterval(const Scalar &s, const Scalar &e, Value v)
        : start(loia::min(s, e)), stop(loia::max(s, e)), value(loia::move(v)) {}

    friend constexpr bool operator==(const FlatInterval &, const FlatInterval &) = default;
};

// Flat sorted-vector interval index augmented with a blocked range-max binary
// tree over `stop` endpoints. Eliminates per-node heap allocations and recursive
// tree nodes while preserving closed-endpoint [start, stop] semantics and
// deterministic (start, stop) output order.
template <typename Value, typename Scalar = int>
class FlatIntervalIndex {
public:
    using Interval = FlatInterval<Value, Scalar>;
    using IntervalList = loia::Vec<Interval>;

    static constexpr loia::usize kBlockSize = 16;

    FlatIntervalIndex() = default;

    explicit FlatIntervalIndex(IntervalList &&items) { build(loia::move(items)); }

    void build(IntervalList &&items) {
        items_ = loia::move(items);
        tree_.clear();
        cap_ = 0;
        max_trim_ = 0;

        if (items_.empty()) {
            return;
        }

        for (const Interval &iv : items_) {
            if (iv.stop < iv.start) {
                const loia::u64 gap = static_cast<loia::u64>(iv.start) - static_cast<loia::u64>(iv.stop);
                if (gap > max_trim_) {
                    max_trim_ = gap;
                }
            }
        }

        const auto less_iv = [](const Interval &a, const Interval &b) noexcept {
            return a.start < b.start || (a.start == b.start && a.stop < b.stop);
        };
        const loia::usize n = items_.size();
        constexpr loia::usize kRun = 16;
        for (loia::usize offset = 0; offset < n; offset += kRun) {
            loia::insertion_sort(items_.begin() + offset, items_.begin() + loia::min(offset + kRun, n), less_iv);
        }
        if (n > kRun) {
            IntervalList scratch;
            scratch.reserve(n);
            for (loia::usize width = kRun; width < n; width *= 2) {
                scratch.clear();
                for (loia::usize left = 0; left < n; left += 2 * width) {
                    const loia::usize mid = loia::min(left + width, n);
                    const loia::usize right = loia::min(left + 2 * width, n);
                    loia::usize i = left;
                    loia::usize j = mid;
                    while (i < mid && j < right) {
                        if (less_iv(items_[j], items_[i])) {
                            scratch.push_back(loia::move(items_[j++]));
                        } else {
                            scratch.push_back(loia::move(items_[i++]));
                        }
                    }
                    while (i < mid) scratch.push_back(loia::move(items_[i++]));
                    while (j < right) scratch.push_back(loia::move(items_[j++]));
                }
                loia::swap(items_, scratch);
            }
        }

        if (n <= kBlockSize) {
            return;
        }

        const loia::usize num_blocks = (n + kBlockSize - 1) / kBlockSize;
        cap_ = next_pow2(num_blocks);
        tree_.clear();
        tree_.resize(2 * cap_, loia::lowest_value<Scalar>());

        for (loia::usize b = 0; b < num_blocks; ++b) {
            const loia::usize begin = b * kBlockSize;
            const loia::usize end = loia::min(begin + kBlockSize, n);
            Scalar block_max = items_[begin].stop;
            for (loia::usize i = begin + 1; i < end; ++i) {
                block_max = loia::max(block_max, items_[i].stop);
            }
            tree_[cap_ + b] = block_max;
        }

        for (loia::usize idx = cap_ - 1; idx >= 1; --idx) {
            tree_[idx] = loia::max(tree_[idx << 1], tree_[(idx << 1) | 1]);
        }
    }

    void clear() noexcept {
        items_.clear();
        tree_.clear();
        cap_ = 0;
        max_trim_ = 0;
    }

    bool empty() const noexcept { return items_.empty(); }

    loia::usize size() const noexcept { return items_.size(); }

    const IntervalList &intervals() const noexcept { return items_; }

    void find_overlapping(Scalar start, Scalar stop, IntervalList &out) const {
        out.clear();
        if (items_.empty()) {
            return;
        }

        const auto upper =
            loia::upper_bound(items_.begin(), items_.end(), stop, [](Scalar s, const Interval &iv) noexcept { return s < iv.start; });
        const loia::usize end_idx = static_cast<loia::usize>(upper - items_.begin());
        if (end_idx == 0) {
            return;
        }

        if (tree_.empty() || end_idx <= kBlockSize) {
            for (loia::usize i = 0; i < end_idx; ++i) {
                if (items_[i].stop >= start) {
                    out.push_back(items_[i]);
                }
            }
            return;
        }

        if (tree_[1] < start) {
            return;
        }

        struct Frame {
            loia::usize node;
            loia::usize begin;
            loia::usize span;
        };

        loia::Array<Frame, 64> stack{};
        loia::usize sp = 0;
        stack[sp++] = {1, 0, cap_ * kBlockSize};

        while (sp > 0) {
            const Frame f = stack[--sp];
            if (f.node >= cap_) {
                const loia::usize limit = loia::min(f.begin + kBlockSize, end_idx);
                for (loia::usize i = f.begin; i < limit; ++i) {
                    if (items_[i].stop >= start) {
                        out.push_back(items_[i]);
                    }
                }
                continue;
            }

            const loia::usize half = f.span >> 1;
            const loia::usize right_begin = f.begin + half;
            const loia::usize left_node = f.node << 1;
            const loia::usize right_node = left_node | 1;

            // Push right before left so left is popped first, preserving sorted order.
            if (right_begin < end_idx && tree_[right_node] >= start) {
                stack[sp++] = {right_node, right_begin, half};
            }
            if (tree_[left_node] >= start) {
                stack[sp++] = {left_node, f.begin, half};
            }
        }
    }

    void find_contained(Scalar start, Scalar stop, IntervalList &out) const {
        out.clear();
        if (items_.empty()) {
            return;
        }

        Scalar upper_start = stop;
        if (max_trim_ > 0) {
            constexpr Scalar max_scalar = loia::max_value<Scalar>();
            const loia::u64 headroom = static_cast<loia::u64>(max_scalar) - static_cast<loia::u64>(stop);
            upper_start = max_trim_ >= headroom ? max_scalar : static_cast<Scalar>(static_cast<loia::u64>(stop) + max_trim_);
        }

        const auto lo =
            loia::lower_bound(items_.begin(), items_.end(), start, [](const Interval &iv, Scalar s) noexcept { return iv.start < s; });
        for (auto it = lo; it != items_.end() && it->start <= upper_start; ++it) {
            if (it->stop <= stop) {
                out.push_back(*it);
            }
        }
    }

    IntervalList find_overlapping(Scalar start, Scalar stop) const {
        IntervalList out;
        find_overlapping(start, stop, out);
        return out;
    }

    IntervalList find_contained(Scalar start, Scalar stop) const {
        IntervalList out;
        find_contained(start, stop, out);
        return out;
    }

private:
    static constexpr loia::usize next_pow2(loia::usize n) noexcept {
        if (n <= 1) return 1;
        const int bits = static_cast<int>(sizeof(unsigned long long) * 8) - __builtin_clzll(static_cast<unsigned long long>(n - 1));
        return loia::usize{1} << bits;
    }

    IntervalList items_;
    loia::Vec<Scalar> tree_;
    loia::usize cap_ = 0;
    loia::u64 max_trim_ = 0;
};

} // namespace mu::engraving

// --- src/engraving/dom/geometrydispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingItem;

struct GeometryDispatch {
    static double mag(const EngravingItem &item);
    static void trigger_layout(const EngravingItem &item);
    static staff_idx_t v_staff_idx(const EngravingItem &item);
    static Fraction tick(const EngravingItem &item);
    static Fraction rtick(const EngravingItem &item);
    static EngravingItem *layout_parent(const EngravingItem &item);
    static PointF page_pos(const EngravingItem &item);
    static PointF canvas_pos(const EngravingItem &item);
    static PlacementV placement(const EngravingItem &item);
    static EngravingItem *element_base(const EngravingItem &item);
    static Color color(const EngravingItem &item);
    static Color cur_color(const EngravingItem &item);
    static bool collect_for_drawing(const EngravingItem &item);
    static double base_line(const EngravingItem &item);

private:
    struct Impl;
};
} // namespace mu::engraving

// --- src/engraving/dom/imageStore.h ---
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

export namespace mu::engraving {
struct Image;
struct Score;

//---------------------------------------------------------
//   ImageStoreItem
//---------------------------------------------------------

struct ImageStoreItem {
    ImageStoreItem(loia::StrView p);
    void dereference(Image *);
    void reference(Image *);

    inline loia::Vec<loia::u8> &buffer() { return buffer_; }

    inline const loia::Vec<loia::u8> &buffer() const { return buffer_; }

    inline bool loaded() const { return !buffer_.empty(); }

    bool is_used(Score *) const;

    inline bool is_used() const { return !references_.empty(); }

    loia::String hash_name() const;

    inline const loia::Vec<loia::u8> &hash() const { return hash_; }

    inline const loia::String &type() const { return type_; }

    inline void set(loia::Span<const loia::u8> b, loia::Span<const loia::u8> h) {
        buffer_.assign(b);
        hash_.assign(h);
    }

private:

    loia::Vec<Image *> references_;
    loia::String type_; // image type (file extension)
    loia::Vec<loia::u8> buffer_;
    loia::Vec<loia::u8> hash_; // 16 byte content key of buffer_
};

//---------------------------------------------------------
//   ImageStore
//---------------------------------------------------------

struct ImageStore {
    ImageStore();
    ImageStore(const ImageStore &) = delete;
    ImageStore &operator=(const ImageStore &) = delete;
    ~ImageStore();

    ImageStoreItem *get_image(loia::StrView name) const;
    ImageStoreItem *add(loia::StrView name, loia::Span<const loia::u8>);
    void clear_unused();

    typedef loia::Vec<ImageStoreItem *> ItemList;
    typedef ItemList::iterator iterator;
    typedef ItemList::const_iterator const_iterator;

    inline iterator begin() { return items_.begin(); }

    inline const_iterator begin() const { return items_.begin(); }

    inline iterator end() { return items_.end(); }

    inline const_iterator end() const { return items_.end(); }

private:

    ItemList items_;
};

ImageStore &image_store();
} // namespace mu::engraving

// --- src/engraving/dom/interval.h ---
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

export namespace mu::engraving {

struct Interval {
    loia::i8 diatonic = 0;
    loia::i8 chromatic = 0;

    Interval() = default;
    Interval(int diatonic, int chromatic);
    Interval(int chromatic);

    void flip();
    void reduce();
    Interval reduced();
    bool is_zero() const;

    inline bool operator==(const Interval &a) const { return diatonic == a.diatonic && chromatic == a.chromatic; }

    static Interval from_ornament_interval(OrnamentInterval orn_int);

    /// An array of all supported interval sorted by size.
    ///
    /// Because intervals can be spelled differently, this array
    /// tracks all the different valid intervals. They are arranged
    /// in diatonic then chromatic order.
    static const loia::Array<Interval, 26> all_intervals;

    /// Finds the most likely diatonic interval for a semitone distance. Uses
    /// the most common diatonic intervals.
    /// @param semitones The number of semitones in the chromatic interval.
    /// Negative semitones will simply be made positive.
    /// @return The number of diatonic steps in the interval.
    static int chromatic2diatonic(int semitones);
};
} // namespace mu::engraving

// --- src/engraving/dom/key.h ---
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

export namespace mu::engraving {
struct Score;

//---------------------------------------------------------
//   KeySym
//    position of one symbol in KeySig
//---------------------------------------------------------

struct KeySym {
    SymId sym = SymId::NO_SYM;
    int line = 0;           // relative line position (first staffline: line == 0, first gap: line == 1, ...)
    Spatium x_pos = 0.0_sp; // x position in staff spatium units
};

//---------------------------------------------------------
//   CustDef
//    definition of one symbol in Custom KeySig
//---------------------------------------------------------

struct CustDef {
    int degree = 0; // scale degree
    SymId sym = SymId::NO_SYM;
    Spatium x_alt = 0.0_sp; // x position alteration in spatium units (default symbol position is based on index)
    int oct_alt = 0;        // octave alteration
};

//---------------------------------------------------------
//   KeySigEvent
//---------------------------------------------------------

struct KeySigEvent {
    KeySigEvent() = default;

    bool operator==(const KeySigEvent &e) const;

    void set_concert_key(Key v);
    void set_key(Key v);
    void set_custom(bool val);
    void print() const;

    inline Key concert_key() const { return concert_key_; }

    inline Key key() const { return key_; }

    inline KeyMode mode() const { return mode_; }

    inline void set_mode(KeyMode m) { mode_ = m; }

    inline bool custom() const { return custom_; }

    // Per key signature override of the Jianpu digit and mode mapping.
    inline JianpuNumbering jianpu_numbering() const { return jianpu_numbering_; }

    inline void set_jianpu_numbering(JianpuNumbering v) { jianpu_numbering_ = v; }

    inline Key jianpu_tonic_key() const { return jianpu_tonic_key_; }

    inline void set_jianpu_tonic_key(Key v) { jianpu_tonic_key_ = v; }

    inline KeyMode jianpu_tonic_mode() const { return jianpu_tonic_mode_; }

    inline void set_jianpu_tonic_mode(KeyMode v) { jianpu_tonic_mode_ = v; }

    inline bool is_valid() const { return key_ != Key::INVALID; }

    inline bool is_atonal() const { return mode_ == KeyMode::NONE; }

    inline void set_for_instrument_change(bool for_instrument_change) { for_instrument_change_ = for_instrument_change; }

    inline bool for_instrument_change() const { return for_instrument_change_; }

    void init_from_subtype(int);      // for backward compatibility
    int deg_in_key(int degree) const; // return "absolute degree"
    SymId sym_in_key(SymId sym, int degree) const;

    inline loia::Vec<CustDef> &custom_key_defs() { return custom_key_defs_; }

    inline const loia::Vec<CustDef> &custom_key_defs() const { return custom_key_defs_; }

private:

    void enforce_limits(bool transposing = false); // if true, enforce only trnasposing, otherways both

    Key concert_key_ = Key::INVALID; // -7 -> +7
    Key key_ = Key::INVALID;         // actual key, depends on staff transposition
    KeyMode mode_ = KeyMode::UNKNOWN;
    bool custom_ = false;
    bool for_instrument_change_ = false;
    loia::Vec<CustDef> custom_key_defs_;

    JianpuNumbering jianpu_numbering_ = JianpuNumbering::FOLLOW_SCORE_KEY;
    Key jianpu_tonic_key_ = Key::C;
    KeyMode jianpu_tonic_mode_ = KeyMode::MAJOR;
};

//---------------------------------------------------------
//   AccidentalState
///   Contains a state for every absolute staff line.
//---------------------------------------------------------

inline const int tie_context_constant = 0x10;
inline const int min_acc_state = 0;
inline const int max_acc_state = 75;

struct AccidentalState {
    inline AccidentalState() {}

    void init(Key key);
    void init(const KeySigEvent &);
    AccidentalVal accidental_val(int line, bool &error) const;
    AccidentalVal accidental_val(int line) const;
    bool force_restate_accidental(int line) const;
    bool tie_context(int line) const;
    void set_accidental_val(int line, AccidentalVal val, bool input_tie_context = false);
    void set_force_restate_accidental(int line, bool force_restate);

private:

    loia::u8 state_[::mu::engraving::max_acc_state] = {}; // (0 -- 4) | TIE_CONTEXT
    loia::Array<bool, ::mu::engraving::max_acc_state> force_restate_accidental_;
};

struct Interval;

extern Interval calculate_interval(Key key1, Key key2);
} // namespace mu::engraving

// --- src/engraving/dom/location.h ---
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

export namespace mu::engraving {
struct EngravingItem;

//---------------------------------------------------------
//   Location
//---------------------------------------------------------

struct Location {
    constexpr Location(int staff, int voice, int measure, Fraction frac, int grace_index, int note, bool rel)
        : staff_(staff), voice_(voice), measure_(measure), frac_(frac), grace_index_(grace_index), note_(note), rel_(rel) {}

    static constexpr Location absolute() {
        constexpr int int_min = loia::min_value<int>();
        return Location(int_min, int_min, int_min, Fraction(int_min, 1), int_min, int_min, false);
    }

    static constexpr Location relative() { return Location(0, 0, 0, Fraction(0, 1), loia::min_value<int>(), 0, true); }

    void to_absolute(const Location &ref);
    void to_relative(const Location &ref);

    inline bool is_absolute() const { return !rel_; }

    inline bool is_relative() const { return rel_; }

    inline int staff() const { return staff_; }

    inline void set_staff(int staff) { staff_ = staff; }

    inline int voice() const { return voice_; }

    inline void set_voice(int voice) { voice_ = voice; }

    int track() const;
    void set_track(int track);

    inline int measure() const { return measure_; }

    inline void set_measure(int measure) { measure_ = measure; }

    inline Fraction frac() const { return frac_; }

    inline void set_frac(Fraction frac) { frac_ = frac; }

    inline int grace_index() const { return grace_index_; }

    inline void set_grace_index(int index) { grace_index_ = index; }

    inline int note() const { return note_; }

    inline void set_note(int note) { note_ = note; }

    void fill_for_element(const EngravingItem *e, bool absfrac = true);
    void fill_position_for_element(const EngravingItem *e, bool absfrac = true);
    static Location for_element(const EngravingItem *e, bool absfrac = true);
    static Location position_for_element(const EngravingItem *e, bool absfrac = true);
    static PropertyValue get_location_property(Pid pid, const EngravingItem *start, const EngravingItem *end);

    inline void set_is_time_tick(bool v) { is_time_tick_ = v; }

    inline bool is_time_tick() const { return is_time_tick_; }

    bool operator==(const Location &other) const;

private:

    static int track(const EngravingItem *e);
    static int measure(const EngravingItem *e);
    static int grace_index(const EngravingItem *e);
    static int note(const EngravingItem *e);

    int staff_ = 0;
    int voice_ = 0;
    int measure_ = 0;
    Fraction frac_;
    int grace_index_ = 0;
    int note_ = 0;
    bool rel_ = false;
    bool is_time_tick_ = false;
};
} // namespace mu::engraving

// --- src/engraving/dom/mscore.h ---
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

export namespace mu::engraving {
inline constexpr loia::usize voices = 4;

inline constexpr track_idx_t staff2track(staff_idx_t staff_idx, voice_idx_t voice_idx = 0) {
    return staff_idx != muse::nidx ? staff_idx * ::mu::engraving::voices + voice_idx : muse::nidx;
}

inline constexpr staff_idx_t track2staff(track_idx_t track) { return track != muse::nidx ? track / ::mu::engraving::voices : muse::nidx; }

inline constexpr voice_idx_t track2voice(track_idx_t track) { return track != muse::nidx ? track % ::mu::engraving::voices : muse::nidx; }

inline constexpr track_idx_t track_zero_voice(track_idx_t track) {
    return track != muse::nidx ? (track / ::mu::engraving::voices) * ::mu::engraving::voices : muse::nidx;
}

inline constexpr bool is_up_voice(voice_idx_t voice_idx) { return !(voice_idx & 1); }

inline constexpr bool is_down_voice(voice_idx_t voice_idx) { return voice_idx & 1; }

inline constexpr int max_headers = 3;
inline constexpr int max_footers = 3;

// UNIVERSAL UNITS
inline constexpr double inch = 25.4; // millimitres per inch
inline constexpr double ppi = 72.0;  // typographical points per inch

// INTERNAL DRAWING UNITS
inline constexpr double dpi = 1200;
inline constexpr double dpmm = ::mu::engraving::dpi / ::mu::engraving::inch;

inline constexpr int max_staves = 4;

inline constexpr int invalid_string_index = -1; // no ordinal for a physical string (0 = topmost in instrument)
inline constexpr int invalid_fret_index = -1;   // no ordinal for a fret

inline constexpr muse::ID invalid_id = 0;

//---------------------------------------------------------
//   TransposeDirection
//---------------------------------------------------------

enum class TransposeDirection : char { UP, DOWN, CLOSEST, UNKNOWN };

//---------------------------------------------------------
//   TransposeMode
//---------------------------------------------------------

enum class TransposeMode : char { TO_KEY, BY_INTERVAL, DIATONICALLY, UNKNOWN };

//---------------------------------------------------------
//   OffsetType
//---------------------------------------------------------

enum class OffsetType : unsigned char {
    ABS,    ///< offset in point units
    SPATIUM ///< offset in staff space units
};

//---------------------------------------------------------
//   MScoreError
//---------------------------------------------------------

enum class MsError : unsigned char {
    MS_NO_ERROR,
    CANNOT_INSERT_TUPLET,
    CANNOT_SPLIT_TUPLET,
    CANNOT_SPLIT_MEASURE_FIRST_BEAT,
    CANNOT_SPLIT_MEASURE_TUPLET,
    INSUFFICIENT_MEASURES,
    CANNOT_SPLIT_MEASURE_REPEAT,
    CANNOT_SPLIT_MEASURE_TOO_SHORT,
    CANNOT_REMOVE_TIME_TUPLET,
    CANNOT_REMOVE_TIME_MEASURE_REPEAT,
    NO_DEST,
    SOURCE_PARTIAL_TUPLET,
    DEST_TUPLET,
    TUPLET_CROSSES_BAR,
    DEST_LOCAL_TIME_SIGNATURE,
    SOURCE_PARTIAL_TREMOLO,
    DEST_TREMOLO,
    NO_MIME,
    DEST_NO_CR,
    CANNOT_CHANGE_LOCAL_TIMESIG_MEASURE_NOT_EMPTY,
    CANNOT_CHANGE_LOCAL_TIMESIG_HAS_EXCERPTS,
    CORRUPTED_MEASURE,
    CANNOT_REMOVE_KEY_SIG,
    CANNOT_JOIN_MEASURE_STAFFTYPE_CHANGE,
    TRANSPOSE_NO_FRET_DIAGRAM,
    CANNOT_EXPLODE_IMPLODE_LOCAL_TIMESIG,
};

/// \cond PLUGIN_API \private \endcond
struct MScoreError {
    MsError no;
    const char *group;
    const char *txt;
};

//---------------------------------------------------------
//   MScore
//    MuseScore application object
//---------------------------------------------------------

struct MScore {
    static constexpr bool vertical_orientation() { return false; }

    static constexpr int pedal_events_min_ticks = 1;

    static constexpr bool no_horizontal_stretch = false;
    static constexpr bool no_vertical_stretch = false;
    static constexpr bool use_fallback_font = true;
    static constexpr bool debug_mode = false;
    static bool test_mode;
    static constexpr bool test_write_style_to_score = true;

    static constexpr bool save_template_mode = false;

    static constexpr bool no_images = false;

    static constexpr double vertical_page_gap = 0.35 * ::mu::engraving::dpmm;
    static constexpr double horizontal_page_gap_even = 0.07 * ::mu::engraving::dpmm;
    static constexpr double horizontal_page_gap_odd = 3.5 * ::mu::engraving::dpmm;

    static loia::StrView error_to_string(MsError err);
};
} // namespace mu::engraving

// --- src/engraving/dom/mutationdispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingItem;
struct EngravingObject;

struct MutationDispatch {
    static void reset(EngravingObject &obj);
    static void change_property(EngravingObject &obj, Pid id, const PropertyValue &v, PropertyFlags ps);
    static void style_changed(EngravingObject &obj);
    static void reset_property(EngravingObject &obj, Pid id);

    static void spatium_changed(EngravingItem &item, double old_value, double new_value);
    static void local_spatium_changed(EngravingItem &item, double old_value, double new_value);
    static bool is_user_modified(const EngravingItem &item);
    static EngravingItem *linked_clone(EngravingItem &item);
    static void set_visible(EngravingItem &item, bool f);
    static void set_color(EngravingItem &item, const Color &c);

private:
    struct Impl;
};
} // namespace mu::engraving

// --- src/engraving/dom/notedotdata.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct NoteDotData {
    PointF pos;    // base layout position (without authored offset)
    PointF offset; // authored Pid::OFFSET override (in physical units)
    RectF bbox;    // sym_bbox(AUGMENTATION_DOT) scaled by dot mag_s
    double mag = 1.0;
    Color color;
    int z = 11300;
    track_idx_t track = muse::nidx;
    loia::u32 authored_ordinal = 0; // preserves Jianpu residual dot index
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};
} // namespace mu::engraving

// --- src/engraving/dom/noteevent.h ---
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

export namespace mu::engraving {
//---------------------------------------------------------
//    NoteEvent
//---------------------------------------------------------

struct NoteEvent {
    constexpr static int note_length = 1000;
    constexpr static double ghost_velocity_multiplier = 0.6;
    constexpr static double default_velocity_multiplier = 1.0;
    constexpr static int slide_amount = 3;

    inline NoteEvent() {}

    inline NoteEvent(int a, int b, int c, double d = 1.0, double play = true, int offset = 0)
        : pitch_(a), ontime_(b), len_(c), velocity_multiplier_(d), play_(play), offset_(offset) {}

    inline int pitch() const { return pitch_; }

    inline int ontime() const { return ontime_; }

    inline int offtime() const { return ontime_ + len_; }

    inline int len() const { return len_; }

    inline double velocity_multiplier() const { return velocity_multiplier_; }

    inline bool play() const { return play_; }

    inline int offset() const { return offset_; }

    inline bool slide() const { return slide_; }

    inline void set_pitch(int v) { pitch_ = v; }

    inline void set_ontime(int v) { ontime_ = v; }

    inline void set_len(int v) { len_ = v; }

    inline void set_velocity_multiplier(double velocity_multiplier) { velocity_multiplier_ = velocity_multiplier; }

    inline void set_offset(int v) { offset_ = v; }

    inline void set_slide(bool slide) { slide_ = slide; }

    bool operator==(const NoteEvent &) const noexcept;

private:
    int pitch_ = 0;                                                                        // relative pitch to note pitch
    int ontime_ = 0;                                                                       // one unit is 1/1000 of nominal note len
    int len_ = ::mu::engraving::NoteEvent::note_length;                                    // one unit is 1/1000 of nominal note len
    double velocity_multiplier_ = ::mu::engraving::NoteEvent::default_velocity_multiplier; // can be used to lower sound (0-1)
    bool play_ = true; // when 'false', note event is used only for length calculation
    int offset_ = 0;
    bool slide_ = false; // event is slide or glissando
};

//---------------------------------------------------------
//   NoteEventList
//---------------------------------------------------------

struct NoteEventList : loia::Vec<NoteEvent> {
public:
    NoteEventList();

    inline int offtime() {
        if (empty()) {
            return 0;
        }
        int max_offtime = front().offtime();
        for (loia::usize i = 1; i < size(); ++i) {
            if ((*this)[i].offtime() > max_offtime) {
                max_offtime = (*this)[i].offtime();
            }
        }
        return max_offtime;
    }
};
} // namespace mu::engraving

// --- src/engraving/dom/notifier.h ---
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

export namespace mu::engraving {
template <typename Data>
struct Notifier;

//---------------------------------------------------------
//   Listener
//---------------------------------------------------------

template <typename Data>
struct Listener {

public:
    Listener() = default;

    Listener(Notifier<Data> *n) : notifier_(n) {}

    // do not copy notifier attachment
    Listener(const Listener<Data> &) {}

    Listener(Listener<Data> &&);

    Listener &operator=(const Listener<Data> &) { return *this; }

    Listener &operator=(Listener &&);
    virtual ~Listener();

    void set_notifier(Notifier<Data> *n);

    void detach_notifier(Notifier<Data> *n) {
        if (notifier_ == n) {
            set_notifier(nullptr);
        }
    }

    Notifier<Data> *notifier() { return notifier_; }

    const Notifier<Data> *notifier() const { return notifier_; }

    virtual void receive(Data d) = 0;

    template <typename T>
    friend void swap(Listener<T> &l1, Listener<T> &l2);

private:
    Notifier<Data> *notifier_ = nullptr;
};

//---------------------------------------------------------
//   Notifier
//---------------------------------------------------------

template <typename Data>
struct Notifier {
    Notifier() noexcept = default;

    // do not copy listeners list
    Notifier(const Notifier<Data> &) noexcept {}

    Notifier &operator=(const Notifier<Data> &) noexcept { return *this; }

    Notifier(Notifier<Data> &&) noexcept {}

    Notifier &operator=(Notifier<Data> &&) noexcept { return *this; }

    ~Notifier() noexcept {
        at_change_ = true; // we don't need to update listeners list anymore
        for (Listener<Data> *l : listeners_) {
            l->detach_notifier(this);
        }
    }

    void add_listener(Listener<Data> *l) {
        if (at_change_ || !l) {
            return;
        }
        at_change_ = true;
        listeners_.push_back(l);
        l->set_notifier(this);
        at_change_ = false;
    }

    void remove_listener(Listener<Data> *l) {
        if (at_change_ || !l) {
            return;
        }
        at_change_ = true;
        listeners_.erase_if([l](Listener<Data> *item) noexcept { return item == l; });
        l->detach_notifier(this);
        at_change_ = false;
    }

    void notify(Data d) const {
        for (Listener<Data> *l : listeners_) {
            l->receive(d);
        }
    }

private:

    loia::Vec<Listener<Data> *> listeners_;
    bool at_change_ = false;
};

template <typename Data>
Listener<Data>::Listener(Listener<Data> &&other) {
    if (Notifier<Data> *n = other.notifier()) {
        n->remove_listener(other);
        set_notifier(n);
    }
}

template <typename Data>
Listener<Data> &Listener<Data>::operator=(Listener<Data> &&other) {
    if (Notifier<Data> *n = other.notifier()) {
        n->remove_listener(other);
        set_notifier(n);
    } else {
        set_notifier(nullptr);
    }

    return *this;
}

template <typename Data>
Listener<Data>::~Listener() {
    if (notifier_) {
        notifier_->remove_listener(this);
    }
}

template <typename Data>
void Listener<Data>::set_notifier(Notifier<Data> *n) {
    if (n == notifier_) {
        return;
    }
    Notifier<Data> *old_notifier = notifier_;
    notifier_ = n;
    if (old_notifier) {
        old_notifier->remove_listener(this);
    }
    if (notifier_) {
        notifier_->add_listener(this);
    }
}

template <typename Data>
void swap(Listener<Data> &l1, Listener<Data> &l2) {
    Notifier<Data> *n1 = l1.notifier();
    Notifier<Data> *n2 = l2.notifier();
    l1.set_notifier(n2);
    l2.set_notifier(n1);
}
} // namespace mu::engraving

// --- src/engraving/dom/ownedptr.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingObject;

// Move-only pointer owning an object allocated with `new` (e.g. Factory / clone).
// Uses `delete` rather than `loia::free_bytes` so allocator pairing stays exact,
// and automatically routes through EngravingObject's destroying delete.
template <typename T>
struct OwnedPtr {
    using trivially_relocatable_self = OwnedPtr;

    constexpr OwnedPtr() noexcept = default;

    constexpr OwnedPtr(loia::nullptr_t) noexcept {}

    explicit constexpr OwnedPtr(T *ptr) noexcept : ptr_(ptr) {}

    OwnedPtr(const OwnedPtr &) = delete;
    OwnedPtr &operator=(const OwnedPtr &) = delete;

    constexpr OwnedPtr(OwnedPtr &&other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

    template <typename U>
        requires(loia::is_convertible_v<U *, T *> && (loia::is_same_v<loia::remove_cv_t<U>, loia::remove_cv_t<T>> ||
                                                      loia::is_base_of_v<EngravingObject, T> || __is_polymorphic(T)))
    constexpr OwnedPtr(OwnedPtr<U> &&other) noexcept : ptr_(other.release()) {}

    OwnedPtr &operator=(OwnedPtr &&other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    template <typename U>
        requires(loia::is_convertible_v<U *, T *> && (loia::is_same_v<loia::remove_cv_t<U>, loia::remove_cv_t<T>> ||
                                                      loia::is_base_of_v<EngravingObject, T> || __is_polymorphic(T)))
    OwnedPtr &operator=(OwnedPtr<U> &&other) noexcept {
        reset(other.release());
        return *this;
    }

    OwnedPtr &operator=(loia::nullptr_t) noexcept {
        reset();
        return *this;
    }

    ~OwnedPtr() noexcept { delete ptr_; }

    void reset(T *ptr = nullptr) noexcept {
        T *old = ptr_;
        ptr_ = ptr;
        delete old;
    }

    [[nodiscard]] T *release() noexcept {
        T *old = ptr_;
        ptr_ = nullptr;
        return old;
    }

    constexpr T *get() const noexcept { return ptr_; }

    constexpr T &operator*() const noexcept { return *ptr_; }

    constexpr T *operator->() const noexcept { return ptr_; }

    explicit constexpr operator bool() const noexcept { return ptr_ != nullptr; }

    friend constexpr bool operator==(const OwnedPtr &a, const OwnedPtr &b) noexcept { return a.ptr_ == b.ptr_; }

    friend constexpr bool operator==(const OwnedPtr &a, loia::nullptr_t) noexcept { return a.ptr_ == nullptr; }

private:
    T *ptr_ = nullptr;
};

template <typename T, typename... Args>
[[nodiscard]] OwnedPtr<T> make_owned(Args &&...args) {
    return OwnedPtr<T>(new T(static_cast<Args &&>(args)...));
}
} // namespace mu::engraving

// --- src/engraving/dom/pitchspelling.h ---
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

export namespace mu::engraving {
struct KeySigEvent;
struct MidiNote;
struct Note;

inline constexpr int invalid_pitch = -1;
inline constexpr int min_pitch = 0;
inline constexpr int max_pitch = 127;

// a list of tpc's, with legal ranges, not really an enum, so no way to convert into a class
enum Tpc : signed char {
    TPC_INVALID = -9,
    TPC_F_BBB,
    TPC_C_BBB,
    TPC_G_BBB,
    TPC_D_BBB,
    TPC_A_BBB,
    TPC_E_BBB,
    TPC_B_BBB,
    TPC_F_BB,
    TPC_C_BB,
    TPC_G_BB,
    TPC_D_BB,
    TPC_A_BB,
    TPC_E_BB,
    TPC_B_BB,
    TPC_F_B,
    TPC_C_B,
    TPC_G_B,
    TPC_D_B,
    TPC_A_B,
    TPC_E_B,
    TPC_B_B,
    TPC_F,
    TPC_C,
    TPC_G,
    TPC_D,
    TPC_A,
    TPC_E,
    TPC_B,
    TPC_F_S,
    TPC_C_S,
    TPC_G_S,
    TPC_D_S,
    TPC_A_S,
    TPC_E_S,
    TPC_B_S,
    TPC_F_SS,
    TPC_C_SS,
    TPC_G_SS,
    TPC_D_SS,
    TPC_A_SS,
    TPC_E_SS,
    TPC_B_SS,
    TPC_F_SSS,
    TPC_C_SSS,
    TPC_G_SSS,
    TPC_D_SSS,
    TPC_A_SSS,
    TPC_E_SSS,
    TPC_B_SSS,
    TPC_MIN = TPC_F_BBB,
    TPC_MAX = TPC_B_SSS
};

inline constexpr int tpc_delta_semitone = 7;    // the delta in tpc value to go 1 semitone up or down
inline constexpr int tpc_delta_enharmonic = 12; // the delta in tpc value to reach the next (or prev) enharmonic spelling
//static constexpr int TPC_FIRST_STEP       = 3;  // the step of the first valid tpc (= F = step 3)
inline constexpr int pitch_delta_octave = 12; // the delta in pitch value to go 1 octave up or down
inline constexpr int step_delta_octave = 7;   // the number of steps in an octave
//static constexpr int STEP_DELTA_TPC       = 4;  // the number of steps in a tpc step (= a fifth = 4 steps)
inline constexpr int tpcs_per_step = (Tpc::TPC_MAX - Tpc::TPC_MIN + 1) / ::mu::engraving::step_delta_octave;
inline constexpr int min_step = ::mu::engraving::min_pitch * ::mu::engraving::step_delta_octave / ::mu::engraving::pitch_delta_octave;
inline constexpr int max_step = ::mu::engraving::max_pitch * ::mu::engraving::step_delta_octave / ::mu::engraving::pitch_delta_octave;
inline constexpr int key_to_tpc_offset = (int) Tpc::TPC_C - (int) Key::C;

//---------------------------------------------------------
//   pitch2tpc
//    muse::Returns a default tpc for a given midi pitch.
//    Midi pitch 60 is middle C.
//---------------------------------------------------------

// pitch2tpc(pitch) replaced by pitch2tpc(pitch, Key::C, Prefer::NEAREST)

enum class Prefer : char { FLATS = 8, NEAREST = 11, SHARPS = 13 };
enum class NoteCaseType : signed char { AUTO = -1, CAPITAL = 0, LOWER, UPPER };

extern int pitch2tpc(int pitch, Key, Prefer prefer);

extern loia::String tpc2name(int tpc, NoteSpellingType spelling, NoteCaseType note_case, bool explicit_accidental = false,
                             bool full = false);
extern void tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, loia::String &s, loia::String &acc,
                     bool explicit_accidental = false, bool full = false);
extern void tpc2name(int tpc, NoteSpellingType note_spelling, NoteCaseType note_case, loia::String &s, AccidentalVal &acc);
extern loia::String tpc_user_name(int tpc, int pitch, bool explicit_accidental = false, bool full = false);
extern int step2tpc(const loia::String &step_name, AccidentalVal alter);
extern int step2tpc(int step);
extern int step2tpc(int step, AccidentalVal alter);
extern int step2tpc_by_key(int step, Key);
extern int tpc2pitch(int tpc);
extern int tpc2step(int tpc);
extern int tpc2step_by_key(int tpc, Key, int &alter);
extern int tpc2alter_by_key(int tpc, Key);
extern int pitch2abs_step_by_key(int pitch, int tpc, Key, int &alter);
extern int abs_step2pitch_by_key(int step, Key);
extern int tpc2degree(int tpc, Key key);

// The digit ("1".."7") and ASCII accidental ("#", "bb", ...) of a tpc relative to a
// Jianpu tonic in a mode.
struct JianpuSpelling {
    loia::String step_name;
    loia::String accidental;
};

struct JianpuKeyMapping {
    KeyMode mode = KeyMode::MAJOR;
    int tonic_tpc = Tpc::TPC_C;

    bool operator==(const JianpuKeyMapping &) const = default;
};

extern int jianpu_tonic_tpc(Key relative_major_key, KeyMode mode);
extern JianpuSpelling tpc2_jianpu(int tpc, int tonic_tpc, KeyMode mode);
// Octave dots of a pitch: positive above, negative below the digit.
extern int pitch2_jianpu_octave(int pitch, int tpc, int tonic_tpc, KeyMode mode);
extern int pitch2_jianpu_octave(int pitch, int tpc, Key key, KeyMode mode);
extern JianpuKeyMapping jianpu_key_mapping(const KeySigEvent &ks);
extern loia::String jianpu_key_label(const KeySigEvent &ks);
extern loia::String jianpu_accidental_mark(const loia::String &acc_name);
extern int tpc_interval(int start_tpc, int interval, int alter);
extern int step2pitch_interval(int step, int alter);
extern loia::String tpc2_function(int tpc, Key key);
extern void tpc2_function(int tpc, Key key, loia::String &acc_name, loia::String &step_name);
extern int function2_tpc(const loia::String &s, Key key);
extern int function2_tpc(const loia::String &s, Key key, loia::usize &idx);
extern int convert_note(const loia::String &s, NoteSpellingType note_spelling, NoteCaseType &note_case, loia::usize &idx);
extern int clamp_enharmonic(int tpc, bool use_double_sharps_flats = true);
extern int clamp_pitch(int pitch);
extern int clamp_pitch_octaved(int pitch);
extern Key clamp_key(Key key, PreferSharpFlat prefer = PreferSharpFlat::NONE);
extern int key2_tpc(Key key);
extern Key tpc2_key(int tpc);

//---------------------------------------------------------
//   tpc2alter
//---------------------------------------------------------

inline AccidentalVal tpc2alter(int tpc) {
    return AccidentalVal(((tpc - Tpc::TPC_MIN) / ::mu::engraving::tpc_delta_semitone) + int(AccidentalVal::MIN));
}

inline int playing_octave(int pitch, int tpc) {
    return ((pitch - static_cast<int>(tpc2alter(tpc))) / ::mu::engraving::pitch_delta_octave) - 1;
}

extern char tpc2step_name(int tpc);
extern bool tpc_is_valid(int val);

inline bool pitch_is_valid(int pitch) { return pitch >= ::mu::engraving::min_pitch && pitch <= ::mu::engraving::max_pitch; }
} // namespace mu::engraving

// --- src/engraving/dom/propertydispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingObject;

struct PropertyDispatch {
    static EngravingObject *property_delegate(const EngravingObject &obj, Pid id);
    static PropertyValue get_property(const EngravingObject &obj, Pid id);
    static bool set_property(EngravingObject &obj, Pid id, const PropertyValue &v);
    static PropertyValue property_default(const EngravingObject &obj, Pid id);
    static Sid get_property_style(const EngravingObject &obj, Pid id);

private:
    struct Impl;
};
} // namespace mu::engraving

// --- src/engraving/dom/realizedharmony.h ---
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

export namespace mu::engraving {
struct Harmony;

//voicing modes to use
enum class Voicing : signed char { INVALID = -1, AUTO = 0, ROOT_ONLY, CLOSE, DROP_2, SIX_NOTE, FOUR_NOTE, THREE_NOTE };

//duration to realize notes for
enum class HDuration : signed char {
    INVALID = -1,
    UNTIL_NEXT_CHORD_SYMBOL = 0, //lasts until the next chord symbol or end of the schore
    STOP_AT_MEASURE_END,         //lasts until next chord symbol or measure end
    SEGMENT_DURATION             //lasts for the duration of the segment
};

//-----------------------------------------
//    Realized Harmony
///     holds information and functions
///     to assist in the realization of chord
///     symbols. This is what is used to
///     allow for chord symbol playback
//-----------------------------------------
struct RealizedHarmony {
    using PitchMap = loia::BTreeMultiMap<int, int>; //map from pitch to tpc

    inline RealizedHarmony() : harmony_(0), notes_(PitchMap()), dirty_(1) {}

    inline RealizedHarmony(Harmony *h) : harmony_(h), notes_(PitchMap()), dirty_(1) {}

    void set_voicing(Voicing);
    void set_duration(HDuration);
    void set_literal(bool);

    inline void set_dirty(bool dirty) { cascade_dirty(dirty); } //set dirty flag and cascade

    inline void set_harmony(Harmony *h) { harmony_ = h; }

    inline Voicing voicing() const { return voicing_; }

    inline HDuration duration() const { return duration_; }

    inline bool literal() const { return literal_; }

    inline Harmony *harmony() { return harmony_; }

    inline bool valid() const { return !dirty_ && harmony_; }

    const PitchMap &notes() const;
    const PitchMap generate_notes(int root_tpc, int bass_tpc, bool literal, Voicing voicing, int transpose_offset) const;

    void update(int root_tpc, int bass_tpc, int transpose_offset = 0); //updates the notes map

    Fraction get_actual_duration(int utick, HDuration duration_type = HDuration::INVALID) const;

private:
    PitchMap get_intervals(int root_tpc, bool literal = true) const;
    PitchMap normalize_note_map(const PitchMap &intervals, int root_tpc, int root_pitch, loia::usize max = 128,
                                bool enforce_max_as_goal = false) const;
    void cascade_dirty(bool dirty);

    Harmony *harmony_ = nullptr;

    PitchMap notes_;

    Voicing voicing_ = Voicing::AUTO;
    HDuration duration_ = HDuration::INVALID;

    // Cached notes must be regenerated when the harmony changes.
    bool dirty_ = false;
    bool literal_ = false; //use all notes when possible and do not add any notes
};
} // namespace mu::engraving

// --- src/engraving/dom/repeatlist.h ---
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

export namespace mu::engraving {
struct Score;
struct Measure;
struct Volta;
struct Jump;
struct RepeatListElement;
using RepeatListElementList = loia::Vec<loia::Box<RepeatListElement>>;

//---------------------------------------------------------
//   RepeatSegment
//---------------------------------------------------------

struct RepeatSegment {
public:
    int tick; // start tick
    int utick;
    double pause;
    int playback_count;

    RepeatSegment(int playback_count);

    void add_measure(Measure const *const);
    void add_measures(Measure const *const);
    bool contains_measure(Measure const *const) const;
    bool ends_with_measure(Measure const *const) const;
    bool starts_with_measure(Measure const *const) const;
    bool is_empty() const;
    int len() const;
    int end_tick() const;
    void pop_measure();

    inline Measure const *first_measure() const { return measure_list_.empty() ? nullptr : measure_list_.front(); }

    inline Measure const *last_measure() const { return measure_list_.empty() ? nullptr : measure_list_.back(); }

    const loia::Vec<const Measure *> &measure_list() const;

    friend bool operator==(const RepeatSegment &lhs, const RepeatSegment &rhs) noexcept;

    friend struct RepeatList;
private:
    loia::Vec<const Measure *> measure_list_;
};

struct RepeatSegmentInfo {
    int tick = 0;
    int end_tick = 0;
    int utick = 0;
};

//---------------------------------------------------------
//   RepeatList
//---------------------------------------------------------

struct RepeatList : loia::Vec<RepeatSegment *> {

public:
    RepeatList(Score *s);
    RepeatList(const RepeatList &) = delete;
    RepeatList &operator=(const RepeatList &) = delete;
    ~RepeatList();

    // Returns whether the published repeat structure changed.
    bool update(bool expand);

    inline void set_score_changed() { score_changed_ = true; }

    void reset_for_rollback();

    inline const Score *score() const { return score_; }

    int utick2tick(int tick) const;
    int tick2utick(int tick) const;
    void update_uticks();
    int ticks() const;

    loia::Vec<RepeatSegment *>::const_iterator find_repeat_segment_from_u_tick(int utick) const;
    loia::Vec<RepeatSegmentInfo> segment_info_list() const;

private:
    void clear_segments();
    void collect_repeat_list_elements();
    loia::Pair<loia::Vec<RepeatListElementList>::const_iterator, RepeatListElementList::const_iterator>
    find_marker(loia::String label, loia::Vec<RepeatListElementList>::const_iterator reference_section_it,
                RepeatListElementList::const_iterator reference_repeat_list_element_it) const;

    void perform_jump(loia::Vec<RepeatListElementList>::const_iterator section_it,
                      RepeatListElementList::const_iterator repeat_list_element_target_it, bool with_repeats, int *const playback_count,
                      Volta const **const active_volta, RepeatListElement const **const start_repeat_reference) const;
    void unwind();
    void flatten();

    Score *score_ = nullptr;

    bool expanded_ = false;
    bool score_changed_ = true;

    loia::BTreeSet<loia::Pair<Jump const *, int>> jumps_taken_; // take the jumps only once, so track them during unwind
    loia::Vec<RepeatListElementList> rl_elements_;              // all elements of the score that influence the RepeatList
};
} // namespace mu::engraving

// --- src/engraving/dom/scoreorder.h ---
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

export namespace mu::engraving {
struct InstrumentTemplate;
struct Score;

//---------------------------------------------------------
//   ScoreGroup
//---------------------------------------------------------

struct ScoreGroup {
    loia::String family;
    loia::String section;
    loia::String unsorted;    // empty()  : equal to <unsorted/>
                              // !empty() : equal to <unsorted group="unsorted"/>
    bool not_unsorted = true; // not an unsorted group

    bool bracket = false;
    bool bar_line_span = true;
    bool thin_bracket = true;
};

//---------------------------------------------------------
//   InstrumentOverwrite
//---------------------------------------------------------

struct InstrumentOverwrite {
    loia::String id;
    loia::String name;
};

//---------------------------------------------------------
//   ScoreOrder
//---------------------------------------------------------

struct ScoreOrder {
    loia::String id;
    loia::String name;
    loia::BTreeMap<loia::String, InstrumentOverwrite> instrument_map;
    loia::Vec<ScoreGroup> groups;
    bool customized = false;

    ScoreOrder() = default;

    ScoreOrder clone() const;
    bool operator==(const ScoreOrder &order) const;

    bool read_bool_attribute(XmlReader &reader, const char *name, bool def_value);
    void read_instrument(XmlReader &reader);
    void read_soloists(XmlReader &reader, const loia::String section);
    void read_section(XmlReader &reader);
    bool has_group(const loia::String &id, const loia::String &group = loia::String()) const;

    bool is_valid() const;
    bool is_custom() const;
    loia::String get_name() const;
    loia::String get_family_name(const InstrumentTemplate *instr_template, bool soloist) const;
    ScoreGroup new_unsorted_group(const loia::String group, const loia::String section) const;
    ScoreGroup get_group(const loia::String family, const loia::String instrument_group) const;
    int instrument_sorting_index(const loia::String &instrument_id, bool is_soloist) const;
    bool is_score_order(const loia::Vec<int> &indices) const;
    bool is_score_order(const Score *score) const;

    void set_brackets_and_barlines(Score *score);

    void read(XmlReader &reader);
    void write(XmlWriter &xml) const;

    void update_instruments(const Score *score);
};
} // namespace mu::engraving

// --- src/engraving/dom/sig.h ---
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

export namespace mu::engraving {
int ticks_beat(int n);

//-------------------------------------------------------------------
//   BeatType
//-------------------------------------------------------------------

enum class BeatType : unsigned char {
    DOWNBEAT,            // 1st beat of measure (rtick == 0)
    COMPOUND_STRESSED,   // e.g. eighth-note number 7 in 12/8
    SIMPLE_STRESSED,     // e.g. beat 3 in 4/4
    COMPOUND_UNSTRESSED, // e.g. eighth-note numbers 4 or 10 in 12/8
    SIMPLE_UNSTRESSED,   // "offbeat" e.g. beat 2 and 4 in 4/4 (i.e. the denominator unit)
    COMPOUND_SUBBEAT,    // e.g. any other eighth-note in 12/8 (i.e. the denominator unit)
    SUBBEAT              // does not fall on a beat
};

//-------------------------------------------------------------------
//   Time Signature Fraction   (n/d - numerator/denominator)
//-------------------------------------------------------------------

struct TimeSigFrac : Fraction {
public:
    using Fraction::Fraction;

    constexpr TimeSigFrac(int n = 0, int d = 1) : Fraction(n, d) {}

    inline TimeSigFrac(const Fraction &f) : TimeSigFrac(f.numerator(), f.denominator()) {}

    // isCompound? Note: 3/8, 3/16, ... are NOT considered compound.
    inline bool is_compound() const { return numerator() > 3 /*&& denominator() >= 8*/ && numerator() % 3 == 0; }

    // isBeatedCompound? Note: Conductors will beat the simple unit at slow tempos (<60 compound units per minute)
    // However, the meter is still considered to be compound (at least for our purposes).
    inline bool is_beated_compound(double tempo) const { return tempo2beats_per_minute(tempo) >= 60.0; }

    int d_unit_ticks() const;

    inline int ticks_per_measure() const { return numerator() * d_unit_ticks(); }

    inline int d_units_per_beat() const { return is_compound() ? 3 : 1; }

    inline int beat_ticks() const { return d_unit_ticks() * d_units_per_beat(); }

    inline int beats_per_measure() const { return numerator() / d_units_per_beat(); }

    int subbeat_ticks(int level) const;
    int max_subbeat_level() const;

    inline bool is_triple() const { return beats_per_measure() % 3 == 0; }

    inline bool is_duple() const {
        LOIA_DEBUG_ASSERT(!is_triple());
        return beats_per_measure() % 2 == 0;
    } // note: always test isTriple() first

    // MuseScore stores tempos in quarter-notes-per-second, so conversions to conventional beats-per-minute format are provided here:
    inline double tempo2beats_per_minute(double tempo) const { return tempo * denominator() * 15.0 / d_units_per_beat(); }

    inline double beats_per_minute2tempo(double bpm) const { return bpm * d_units_per_beat() / (15.0 * denominator()); }

    BeatType rtick2beat_type(int rtick) const;
    int rtick2subbeat_level(int rtick) const; // returns negative value if not on a well-defined subbeat

    BeatType strongest_beat_in_range(int rtick1, int rtick2, int *d_units_crossed = 0, int *subbeat_tick = 0,
                                     bool save_last = false) const;                            // range is exclusive
    int strongest_subbeat_level_in_range(int rtick1, int rtick2, int *subbeat_tick = 0) const; // range is exclusive

    inline int ticks_past_d_unit(int rtick) const { return rtick % d_unit_ticks(); } // returns 0 if rtick is exactly on a dUnit

    inline int ticks_to_next_d_unit(int rtick) const {
        return d_unit_ticks() - ticks_past_d_unit(rtick);
    } // returns dUnitTicks() if rtick is on a dUnit

    inline int ticks_past_beat(int rtick) const { return rtick % beat_ticks(); } // returns 0 if rtick is exactly on a beat

    inline int ticks_to_next_beat(int rtick) const {
        return beat_ticks() - ticks_past_beat(rtick);
    } // returns beatTicks() if rtick is on a beat

    inline int ticks_past_subbeat(int rtick, int level) const { return rtick % subbeat_ticks(level); }

    inline int ticks_to_next_subbeat(int rtick, int level) const { return subbeat_ticks(level) - ticks_past_subbeat(rtick, level); }
};

//-------------------------------------------------------------------
//   Time Signature Event
//    Incomplete measures as for example pickup measures have
//    a nominal duration different from actual duration.
//-------------------------------------------------------------------

struct SigEvent {
    constexpr SigEvent() : bar_(0) {} ///< default SigEvent is invalid

    inline SigEvent(const Fraction &s, int bar = 0) : timesig_(s), nominal_(s), bar_(bar) {}

    inline SigEvent(const Fraction &s, const Fraction &ss, int bar = 0) : timesig_(s), nominal_(ss), bar_(bar) {}

    bool operator==(const SigEvent &e) const noexcept;

    inline bool valid() const { return timesig_.is_valid(); }

    inline loia::String print() const { return timesig_.to_string(); }

    inline TimeSigFrac timesig() const { return timesig_; }

    inline void set_timesig(const TimeSigFrac &f) { timesig_ = f; }

    inline TimeSigFrac nominal() const { return nominal_; }

    inline void set_nominal(const TimeSigFrac &f) { nominal_ = f; }

    inline int bar() const { return bar_; }

    inline void set_bar(int val) { bar_ = val; }

private:

    TimeSigFrac timesig_;
    TimeSigFrac nominal_;
    int bar_ = 0; ///< precomputed value
};

//---------------------------------------------------------
//   SigList
//---------------------------------------------------------

struct TimeSigMap : loia::FlatMap<int, SigEvent> {

public:
    inline TimeSigMap() {}

    static const TimeSigFrac default_time_signature;

    void add(int tick, const Fraction &);
    void add(int tick, const SigEvent &ev);

    void del(int tick);

    void clear_range(int tick1, int tick2);

    void dump() const;

    const SigEvent &timesig(int tick) const;

    inline const SigEvent &timesig(const Fraction &f) const { return timesig(f.ticks()); }

    void tick_values(int t, int *bar, int *beat, int *tick) const;
    int bar2tick(int bar, int beat) const;
    loia::String pos(int t) const;

    unsigned raster(unsigned tick, int raster) const;
    unsigned raster1(unsigned tick, int raster) const; // round down
    unsigned raster2(unsigned tick, int raster) const; // round up
    int raster_step(unsigned tick, int raster) const;

    void normalize();
};
} // namespace mu::engraving

// --- src/engraving/dom/smalllinklist.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::engraving {
struct EngravingObject;

struct SmallLinkList {
    static constexpr loia::usize inline_capacity = 8;

    using value_type = EngravingObject *;
    using iterator = EngravingObject **;
    using const_iterator = EngravingObject *const *;

    SmallLinkList() = default;
    SmallLinkList(const SmallLinkList &) = default;
    SmallLinkList &operator=(const SmallLinkList &) = default;

    inline SmallLinkList(SmallLinkList &&other) noexcept
        : inline_(other.inline_), overflow_(loia::move(other.overflow_)), size_(other.size_) {
        other.overflow_.clear();
        other.size_ = 0;
    }

    inline SmallLinkList &operator=(SmallLinkList &&other) noexcept {
        if (this == &other) {
            return *this;
        }
        inline_ = other.inline_;
        overflow_ = loia::move(other.overflow_);
        size_ = other.size_;
        other.overflow_.clear();
        other.size_ = 0;
        return *this;
    }

    template <typename It>
    SmallLinkList(It first, It last) {
        for (; first != last; ++first) {
            push_back(*first);
        }
    }

    inline void push_back(EngravingObject *item) {
        if (!overflow_.empty()) {
            overflow_.push_back(item);
            size_ = overflow_.size();
            return;
        }
        if (size_ < inline_capacity) {
            inline_[size_++] = item;
            return;
        }
        overflow_.reserve(inline_capacity * 2);
        overflow_.assign(inline_.begin(), inline_.end());
        overflow_.push_back(item);
        size_ = overflow_.size();
    }

    inline EngravingObject **data() noexcept { return overflow_.empty() ? inline_.data() : overflow_.data(); }

    inline EngravingObject *const *data() const noexcept { return overflow_.empty() ? inline_.data() : overflow_.data(); }

    inline iterator begin() noexcept { return data(); }

    inline iterator end() noexcept { return data() + size_; }

    inline const_iterator begin() const noexcept { return data(); }

    inline const_iterator end() const noexcept { return data() + size_; }

    inline const_iterator cbegin() const noexcept { return begin(); }

    inline const_iterator cend() const noexcept { return end(); }

    inline loia::usize size() const noexcept { return size_; }

    inline bool empty() const noexcept { return size_ == 0; }

    inline EngravingObject *&front() noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[0];
    }

    inline EngravingObject *front() const noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[0];
    }

    inline EngravingObject *&back() noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[size_ - 1];
    }

    inline EngravingObject *back() const noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[size_ - 1];
    }

    inline EngravingObject *&operator[](loia::usize index) noexcept {
        LOIA_DEBUG_ASSERT(index < size_);
        return data()[index];
    }

    inline EngravingObject *operator[](loia::usize index) const noexcept {
        LOIA_DEBUG_ASSERT(index < size_);
        return data()[index];
    }

    inline const_iterator find(const EngravingObject *item) const noexcept { return loia::find(begin(), end(), item); }

    inline bool contains(const EngravingObject *item) const noexcept { return find(item) != end(); }

private:
    loia::Array<EngravingObject *, inline_capacity> inline_{};
    loia::Vec<EngravingObject *> overflow_;
    loia::usize size_ = 0;
};
} // namespace mu::engraving

// --- src/engraving/dom/stafflabel.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited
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

export namespace mu::engraving {
struct StaffLabel {
    StaffLabel() = default;

    inline StaffLabel(const loia::String &long_name, const loia::String &short_name) : long_name_(long_name), short_name_(short_name) {}

    inline bool operator==(const StaffLabel &i) const { return long_name_ == i.long_name_ && short_name_ == i.short_name_; }

    inline const loia::String &long_name() const { return long_name_; }

    inline const loia::String &short_name() const { return short_name_; }

    inline void set_long_name(const loia::String &s) { long_name_ = s; }

    inline void set_short_name(const loia::String &s) { short_name_ = s; }

    inline bool empty() const { return long_name_.empty() && short_name_.empty(); }

private:
    loia::String long_name_;
    loia::String short_name_;
};

struct InstrumentLabel : StaffLabel {
    bool operator==(const InstrumentLabel &i) const;

    inline int number() const { return number_; }

    inline void set_number(int v) { number_ = v; }

    inline const loia::String &transposition() const { return transposition_; }

    inline void set_transposition(const loia::String &s) { transposition_ = s; }

    inline bool show_number_long() const { return show_number_long_; }

    inline void set_show_number_long(bool v) { show_number_long_ = v; }

    inline bool show_number_short() const { return show_number_short_; }

    inline void set_show_number_short(bool v) { show_number_short_ = v; }

    inline bool show_transposition_long() const { return show_transposition_long_; }

    inline void set_show_transposition_long(bool v) { show_transposition_long_ = v; }

    inline bool show_transposition_short() const { return show_transposition_short_; }

    inline void set_show_transposition_short(bool v) { show_transposition_short_ = v; }

    inline bool use_custom_name() const { return use_custom_name_; }

    inline void set_use_custom_name(bool v) { use_custom_name_ = v; }

    inline loia::String custom_name_long() const { return custom_name_long_; }

    inline void set_custom_name_long(const loia::String &v) { custom_name_long_ = v; }

    inline loia::String custom_name_short() const { return custom_name_short_; }

    inline void set_custom_name_short(const loia::String &v) { custom_name_short_ = v; }

    inline bool allow_group_name() const { return allow_group_name_; }

    inline void set_allow_group_name(bool v) { allow_group_name_ = v; }

    inline loia::String custom_name_long_group() const { return custom_name_long_group_; }

    inline void set_custom_name_long_group(const loia::String &v) { custom_name_long_group_ = v; }

    inline loia::String custom_name_short_group() const { return custom_name_short_group_; }

    inline void set_custom_name_short_group(const loia::String &v) { custom_name_short_group_ = v; }

    inline bool use_custom_group_name() const { return use_custom_group_name_; }

    inline void set_use_custom_group_name(bool v) { use_custom_group_name_ = v; }

    inline loia::String custom_name_long_individual() const { return custom_name_long_individual_; }

    inline void set_custom_name_long_individual(const loia::String &v) { custom_name_long_individual_ = v; }

    inline loia::String custom_name_short_individual() const { return custom_name_short_individual_; }

    inline void set_custom_name_short_individual(const loia::String &v) { custom_name_short_individual_ = v; }

    inline bool use_custom_individual_name() const { return use_custom_individual_name_; }

    inline void set_use_custom_individual_name(bool v) { use_custom_individual_name_ = v; }

    bool empty() const;

private:
    int number_ = 0;
    bool show_number_long_ = true;
    bool show_number_short_ = true;

    loia::String transposition_;
    bool show_transposition_long_ = true;
    bool show_transposition_short_ = true;

    bool use_custom_name_ = false;
    loia::String custom_name_long_;
    loia::String custom_name_short_;

    bool allow_group_name_ = true;

    loia::String custom_name_long_group_;
    loia::String custom_name_short_group_;
    bool use_custom_group_name_ = false;

    loia::String custom_name_long_individual_;
    loia::String custom_name_short_individual_;
    bool use_custom_individual_name_ = false;
};

inline bool InstrumentLabel::operator==(const InstrumentLabel &i) const {
    return StaffLabel::operator==(i) && number_ == i.number_ && transposition_ == i.transposition_ &&
           show_number_long_ == i.show_number_long_ && show_number_short_ == i.show_number_short_ &&
           use_custom_name_ == i.use_custom_name_ && custom_name_long_ == i.custom_name_long_ &&
           custom_name_short_ == i.custom_name_short_ && show_transposition_long_ == i.show_transposition_long_ &&
           show_transposition_short_ == i.show_transposition_short_ && allow_group_name_ == i.allow_group_name_ &&
           custom_name_long_group_ == i.custom_name_long_group_ && custom_name_short_group_ == i.custom_name_short_group_ &&
           use_custom_group_name_ == i.use_custom_group_name_ && custom_name_long_individual_ == i.custom_name_long_individual_ &&
           custom_name_short_individual_ == i.custom_name_short_individual_ && use_custom_individual_name_ == i.use_custom_individual_name_;
}

inline bool InstrumentLabel::empty() const {
    static const InstrumentLabel empty_label = InstrumentLabel();

    return *this == empty_label;
}
} // namespace mu::engraving

// --- src/engraving/dom/stringdata.h ---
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

export namespace mu::engraving {
struct Chord;
struct Note;

struct Staff;

//---------------------------------------------------------
//   StringData
//---------------------------------------------------------

// defines the string of an instrument
struct InstrString {
    inline InstrString(int p = 0, bool o = false, int s = 0) : pitch(p), open(o), start_fret(s) {}

    int pitch = 0;      // the pitch of the string
    bool open = false;  // true: string is open | false: string is fretted
    int start_fret = 0; // banjo 5th string starts on 5th fret
    bool use_flat = false;

    inline bool operator==(const InstrString &d) const noexcept { return d.pitch == pitch && d.open == open; }
};

struct StringData {
    inline StringData() {}

    StringData(int num_frets, int num_strings, int strings[], bool use_flats = false);
    StringData(int num_frets, loia::Vec<InstrString> &strings);

    bool is_null() const;

    void set(const StringData &src);
    bool convert_pitch(int pitch, int pitch_offset, int *string, int *fret, const CapoParams &capo = {}) const;
    bool convert_pitch(int pitch, const Staff *staff, int *string, int *fret) const;
    bool convert_pitch(int pitch, const Staff *staff, const Fraction &tick, int *string, int *fret) const;
    int fret(int pitch, int string, const Staff *staff) const;
    int fret(int pitch, int string, const Staff *staff, const Fraction &tick) const;
    void fret_chords(Chord *chord) const;
    int get_pitch(int string, int fret, int pitch_offset) const;
    int get_pitch(int string, int fret, const Staff *staff) const;
    int get_pitch(int string, int fret, const Staff *staff, const Fraction &tick) const;
    static int pitch_offset_at(const Staff *staff);
    static int pitch_offset_at(const Staff *staff, const Fraction &tick);
    static int pitch_offset_at(const Staff *staff, const Fraction &tick, int string);

    inline loia::usize strings() const { return string_table_.size(); }

    int fretted_strings() const;

    inline const loia::Vec<InstrString> &string_list() const { return string_table_; }

    inline loia::Vec<InstrString> &string_list() { return string_table_; }

    inline int frets() const { return frets_; }

    inline void set_frets(int val) { frets_ = val; }

    inline bool operator==(const StringData &d) const noexcept { return d.frets_ == frets_ && d.string_table_ == string_table_; }

    void config_banjo5th_string();
    int adjust_banjo5th_fret(int fret) const;
    bool is_five_string_banjo() const;

    inline bool use_flats() const { return use_flats_; }

private:

    int fret(int pitch, int string, int pitch_offset) const;
    void sort_chord_notes(loia::FlatMap<int, Note *> &sorted_notes, const Chord *chord, int *count) const;
    void sort_chord_notes_use_same_string(const Chord *chord) const;
    bool has_pending_pitch_change(const Chord *chord) const;
    void update_frets_on_same_strings(const Chord *chord) const;
    void prefer_bass_string_for_negative_fret(const Chord *chord) const;
    void reassign_negative_fret_notes(const Chord *chord) const;
    bool try_resolve_string_conflict_with_out_of_range_fret(const Note *note, int num_strings, loia::Vec<int> &b_used, int &n_new_string,
                                                            int &n_new_fret) const;

    loia::Vec<InstrString> string_table_; // no strings by default
    int frets_ = 0;

    static bool b_fretting;
    bool use_flats_ = false;
};
} // namespace mu::engraving

// --- src/engraving/dom/swing.h ---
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

export namespace mu::engraving {
struct Chord;

struct Swing {
    struct ChordDurationAdjustment {
        double remaining_duration_multiplier = 0.;
        double duration_multiplier = 0.;

        bool is_null() const;
    };

    static ChordDurationAdjustment apply_swing(const Chord *chord, const SwingParameters &params);
    static void swing_adjust_params(const Chord *chord, const SwingParameters &params, int &on_time, int &gate_time);
};
} // namespace mu::engraving

// --- src/engraving/dom/synthesizerstate.h ---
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

export namespace mu::engraving {
struct SynthesizerState;

//---------------------------------------------------------
//   IdValue
//---------------------------------------------------------

struct IdValue {
    int id = 0;
    loia::String data;

    inline IdValue() {}

    inline IdValue(int input_id, const loia::String &input_data) : id(input_id), data(input_data) {}
};

//---------------------------------------------------------
//   SynthesizerGroup
//---------------------------------------------------------

struct SynthesizerGroup : loia::Vec<IdValue> {

public:
    inline const loia::String &name() const { return name_; }

    inline void set_name(const loia::String &s) { name_ = s; }

    inline SynthesizerGroup() : loia::Vec<IdValue>() {}

    inline SynthesizerGroup(const char *n, loia::Vec<IdValue> l) : loia::Vec<IdValue>(loia::move(l)), name_(muse::text_ops::from_utf8(n)) {}

private:
    loia::String name_;
};

//---------------------------------------------------------
//   SynthesizerState
//---------------------------------------------------------

struct SynthesizerState : loia::Vec<SynthesizerGroup> {

public:
    inline SynthesizerState() : loia::Vec<SynthesizerGroup>() {}

    void write(XmlWriter &, bool force = false) const;
    void read(XmlReader &);
    SynthesizerGroup group(const loia::String &name) const;
    bool is_default_synth_soundfont();
    int cc_to_use() const;
    int method() const;

    inline bool is_default() const { return is_default_; }

    inline void set_is_default(bool val) { is_default_ = val; }

private:

    bool is_default_ = true;
};
} // namespace mu::engraving

// --- src/engraving/dom/tempotimeline.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::engraving {
using PausesMap = loia::BTreeMap<int, double>;          // utick -> held seconds
using TempoValues = loia::Vec<loia::Pair<int, double>>; // utick -> bps, sorted by utick, no duplicate uticks

struct TempoTimePoint {
    int utick = 0;
    double time = 0.0;  // cumulative nominal elapsed time at utick, pauses already included
    double bps = 0.0;   // tempo held flat from utick until the next point (or indefinitely, for the last one)
    double pause = 0.0; // seconds held at utick before "time" was reached, if this point is a pause
};

struct TempoTimeline {
    void rebuild(const AutomationCurve &tempo_curve, const PausesMap &pauses);
    void rebuild(const TempoValues &tempo_values, const PausesMap &pauses);

    double utick2utime(int utick) const;
    int utime2utick(double time) const;
    BeatsPerSecond tempo(int utick) const;

    inline const PausesMap &pauses() const { return pauses_; }

    inline const loia::Vec<TempoTimePoint> &points() const { return points_; }

    inline const BeatsPerSecond &tempo_multiplier() const { return tempo_multiplier_; }

    void set_tempo_multiplier(const BeatsPerSecond &bps);

private:
    loia::Vec<TempoTimePoint> points_; // sorted by utick for O(logN) lookup
    PausesMap pauses_;
    BeatsPerSecond tempo_multiplier_ = 1.0;
};

// Runtime playback options are independent of serialized authored tempo curves.
struct RuntimeTempoState {
    BeatsPerSecond multiplier = 1.0;
    loia::Optional<TempoTimeline> override_timeline;
};
} // namespace mu::engraving

// --- src/engraving/dom/treedispatch.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingItem;
struct EngravingObject;
struct Score;

struct TreeDispatch {
    static void scan_elements(EngravingObject &obj, loia::FnRef<void(EngravingItem *)> func);
    static void set_score(EngravingObject &obj, Score *s);
    static void unlink_tracked(EngravingObject &obj);

    static void add(EngravingItem &item, EngravingItem *e);
    static void remove(EngravingItem &item, EngravingItem *e);
    static void set_track(EngravingItem &item, track_idx_t val);
    static void added(EngravingItem &item);
    static void removed(EngravingItem &item);

private:
    struct Impl;
};
} // namespace mu::engraving

// --- src/engraving/dom/tupletmap.h ---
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

export namespace mu::engraving {
struct Tuplet;

//---------------------------------------------------------
//   Tuplet2
//---------------------------------------------------------

struct Tuplet2 {
    Tuplet *o = nullptr;
    Tuplet *n = nullptr;

    inline Tuplet2(Tuplet *input_o, Tuplet *input_n) : o(input_o), n(input_n) {}
};

//---------------------------------------------------------
//   TupletMap
//---------------------------------------------------------

struct TupletMap {
    inline TupletMap() {}

    Tuplet *find_new(Tuplet *o);

    inline void add(Tuplet *input_o, Tuplet *input_n) { map_.emplace_back(input_o, input_n); }

private:
    loia::Vec<Tuplet2> map_;
};
} // namespace mu::engraving

// --- src/engraving/engravingservices.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 */

export namespace mu::engraving {
struct EngravingConfiguration;
struct EngravingFontsProvider;

// The engine services a score uses. The engine context owns the only instance
// and outlives every score built with it; scores keep a reference.
struct EngravingServices {
    // Borrowed from the context; null only during initialization or teardown.
    EngravingConfiguration *configuration = nullptr;
    EngravingFontsProvider *engraving_fonts = nullptr;
    rendering::score::ScoreRenderer *renderer = nullptr;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/ld_access.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving {
//! NOTE Enum for detect layoutdata bad access errors
enum class LdAccess : unsigned char {
    CHECK = 0,       // should be correct; assert if still not
    BAD,             // known to be bad; don’t assert, we’ll fix it later
    MAYBE_NOTINITED, // in this case it’s okay if we access it before it’s been inited
    PASS             // for debug
};

namespace detail {
template <typename T, bool Scalar = loia::is_scalar_v<T>>
struct LdFieldDefault {
    constexpr LdFieldDefault(const T &def) noexcept : def_(def) {}

    constexpr T default_value() const noexcept { return def_; }

private:
    T def_;
};

// Non-scalar layout fields always default-construct; EBO avoids storing a second Shape/vector.
template <typename T>
struct LdFieldDefault<T, false> {
    constexpr LdFieldDefault(const T &) noexcept {}

    T default_value() const { return T{}; }
};
} // namespace detail

template <typename T>
struct LdField : private detail::LdFieldDefault<T> {
    LdField([[maybe_unused]] const char *name = nullptr, T def = T())
        : detail::LdFieldDefault<T>(def),
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
          name_(name),
#endif
          val_(loia::move(def)) {
    }

    LdField(const LdField &) = default;
    LdField(LdField &&) = default;
    LdField &operator=(const LdField &) = default;
    LdField &operator=(LdField &&) = default;

    inline void reset() {
        val_ = this->default_value();
        has_value_ = false;
    }

    inline bool has_value() const noexcept { return has_value_; }

    inline const T &value([[maybe_unused]] LdAccess mode = LdAccess::CHECK) const {
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
        if (!has_value_ && mode == LdAccess::CHECK) {
            LOGE_T("LD_ACCESS")() << "BAD ACCESS to: " << name_;
        }
#endif
        return val_;
    }

    inline const T &operator()() const { return value(); }

    operator T() const { return value(); }

    inline T &mut_value() noexcept {
        has_value_ = true;
        return val_;
    }

    inline void set_value(const T &v) {
        val_ = v;
        has_value_ = true;
    }

    inline void set_value(T &&v) {
        val_ = loia::move(v);
        has_value_ = true;
    }

    LdField &operator=(const T &v) {
        val_ = v;
        has_value_ = true;
        return *this;
    }

    LdField &operator=(T &&v) {
        val_ = loia::move(v);
        has_value_ = true;
        return *this;
    }

private:
#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
    const char *name_ = nullptr;
#endif
    T val_;
    bool has_value_ = false;
};

template <typename T>
using ld_field = LdField<T>;
} // namespace mu::engraving

// --- src/engraving/infrastructure/mscio.h ---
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

export namespace mu::engraving {
//! NOTE The main format is MuseScore, is a zip archive with a specific structure
inline constexpr loia::StrView mscz = "mscz";

//! NOTE This is the automatically generated backup file.
inline constexpr loia::StrView mscz_backup = "mscz~";

//! NOTE Before MuseScore 4, MuseScore could save data in one xml file (excluding binary) with `.mscx` extension.
//! Starting from MuseScore 4, only the score domain model store to the `.mscx` file,
//! and other data, such as styles, chordlist, synthesizer settings, etc. are stored in separate files.
//! We can choose to save a `.mscx` file, in this case a folder with the same structure
//! as a zip container will be created (i.e. an unpacked zip container)
//! We can select `.mscx` to open, in this case it is now expected that it is in a folder
//! in which there are also other data, structured as in a zip container.
inline constexpr loia::StrView mscx = "mscx";

//! NOTE For testing purposes and some workflows of work with score, there is a need to store all data in one text file.
//! Therefore, a new file type has been introduced for this.
//! This is a XML file that stores all files from the ZIP container by concatenation (excluding binaries)
inline constexpr loia::StrView mscs = "mscs";

inline bool is_muse_score_file(loia::StrView suffix) {
    return suffix == ::mu::engraving::mscz || suffix == ::mu::engraving::mscx || suffix == ::mu::engraving::mscs ||
           suffix == ::mu::engraving::mscz_backup;
}

enum class MscIoMode : unsigned char { UNKNOWN = 0, ZIP, DIR, XML_FILE };

inline MscIoMode msc_io_mode_by_suffix(loia::StrView suffix) {
    if (suffix == ::mu::engraving::mscz || suffix == ::mu::engraving::mscz_backup) {
        return MscIoMode::ZIP;
    } else if (suffix == ::mu::engraving::mscx) {
        return MscIoMode::DIR;
    } else if (suffix == ::mu::engraving::mscs) {
        return MscIoMode::XML_FILE;
    }
    return MscIoMode::UNKNOWN;
}

inline loia::String suffix_lower(loia::StrView path) {
    const auto extension = loia::path::extension(path);
    if (extension.empty()) return {};
    loia::String suffix(extension.substr(1));
    for (char &c : suffix) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return suffix;
}

inline loia::String container_path(loia::StrView path) {
    if (suffix_lower(path) != mscx) return loia::String(path);
    const auto absolute = loia::fs::absolute(path);
    if (!absolute) return {};
    return loia::String(loia::path::parent(loia::path::lexically_normal(*absolute)));
}
} // namespace mu::engraving

// --- src/engraving/infrastructure/rtti.h ---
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

export namespace mu::engraving {
void report_bad_cast(const char *from, const char *to, const char *file, int line);

template <typename T>
constexpr const char *type_name() noexcept {
    return __PRETTY_FUNCTION__;
}

struct Arpeggio;
struct Articulation;
struct BeamBase;
struct ChordRest;
struct LyricsLine;
struct MeasureBase;
struct Part;
struct Rest;
struct SLine;
struct Slur;
struct Spanner;
struct StaffTextBase;
struct Symbol;
struct SystemText;
struct TextBase;
struct TextLineBase;
struct Tie;
struct VBox;

// An inherited classof still tests the declaring class's exact tag.
template <typename T>
concept DeclaresItemType = requires(const T &item) {
    requires loia::is_same_v<decltype(&T::declared_item_type), decltype(item.declared_item_type()) (T::*)() const noexcept>;
};

template <typename Tag>
constexpr bool is_text_line_base_concrete_type(Tag type) noexcept {
    switch (type) {
        case Tag::HAIRPIN:
        case Tag::LET_RING:
        case Tag::GRADUAL_TEMPO_CHANGE:
        case Tag::TEXTLINE:
        case Tag::OTTAVA:
        case Tag::PALM_MUTE:
        case Tag::PICK_SCRAPE:
        case Tag::WHAMMY_BAR:
        case Tag::RASGUEADO:
        case Tag::HARMONIC_MARK:
        case Tag::PEDAL:
        case Tag::VOLTA:
        case Tag::NOTELINE: return true;
        default: return false;
    }
}

template <typename Tag>
constexpr bool is_s_line_concrete_type(Tag type) noexcept {
    switch (type) {
        case Tag::TRILL:
        case Tag::GLISSANDO:
        case Tag::VIBRATO:
        case Tag::GUITAR_BEND:
        case Tag::LYRICSLINE:
        case Tag::PARTIAL_LYRICSLINE: return true;
        default: return is_text_line_base_concrete_type(type);
    }
}

template <typename Tag>
constexpr bool is_text_base_concrete_type(Tag type) noexcept {
    switch (type) {
        case Tag::TEXT:
        case Tag::LYRICS:
        case Tag::DYNAMIC:
        case Tag::EXPRESSION:
        case Tag::FINGERING:
        case Tag::HARMONY:
        case Tag::MARKER:
        case Tag::JUMP:
        case Tag::STAFF_TEXT:
        case Tag::STAVE_SHARING_LABEL:
        case Tag::SYSTEM_TEXT:
        case Tag::TRIPLET_FEEL:
        case Tag::PLAY_COUNT_TEXT:
        case Tag::PLAYTECH_ANNOTATION:
        case Tag::CAPO:
        case Tag::STRING_TUNINGS:
        case Tag::REHEARSAL_MARK:
        case Tag::INSTRUMENT_CHANGE:
        case Tag::FIGURED_BASS:
        case Tag::TEMPO_TEXT:
        case Tag::INSTRUMENT_NAME:
        case Tag::MEASURE_NUMBER:
        case Tag::MMREST_RANGE:
        case Tag::STICKING:
        case Tag::HARP_DIAGRAM:
        case Tag::TAPPING_TEXT: return true;
        default: return false;
    }
}

template <typename T, typename From>
    requires DeclaresItemType<T> || loia::is_same_v<T, ChordRest> || loia::is_same_v<T, MeasureBase> || loia::is_same_v<T, SLine> ||
             loia::is_same_v<T, Spanner> || loia::is_same_v<T, StaffTextBase> || loia::is_same_v<T, TextBase> ||
             loia::is_same_v<T, TextLineBase>
bool item_type_allows(const From *item) noexcept {
    const auto type = item->type();
    using Tag = decltype(type);
    if constexpr (loia::is_same_v<T, Arpeggio>) {
        return type == Tag::ARPEGGIO || type == Tag::CHORD_BRACKET;
    } else if constexpr (loia::is_same_v<T, Articulation>) {
        return type == Tag::ARTICULATION || type == Tag::ORNAMENT || type == Tag::TAPPING;
    } else if constexpr (loia::is_same_v<T, BeamBase>) {
        return type == Tag::BEAM || type == Tag::TREMOLO_TWOCHORD;
    } else if constexpr (loia::is_same_v<T, ChordRest>) {
        return type == Tag::CHORD || type == Tag::REST || type == Tag::MMREST || type == Tag::MEASURE_REPEAT;
    } else if constexpr (loia::is_same_v<T, LyricsLine>) {
        return type == Tag::LYRICSLINE || type == Tag::PARTIAL_LYRICSLINE;
    } else if constexpr (loia::is_same_v<T, MeasureBase>) {
        return type == Tag::MEASURE || type == Tag::HBOX || type == Tag::VBOX || type == Tag::TBOX || type == Tag::FBOX;
    } else if constexpr (loia::is_same_v<T, Part>) {
        return type == Tag::PART || type == Tag::SHARED_PART;
    } else if constexpr (loia::is_same_v<T, Rest>) {
        return type == Tag::REST || type == Tag::MMREST || type == Tag::MEASURE_REPEAT;
    } else if constexpr (loia::is_same_v<T, SLine>) {
        return is_s_line_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, Slur>) {
        return type == Tag::SLUR || type == Tag::HAMMER_ON_PULL_OFF;
    } else if constexpr (loia::is_same_v<T, Spanner>) {
        return type == Tag::SLUR || type == Tag::HAMMER_ON_PULL_OFF || type == Tag::TIE || type == Tag::LAISSEZ_VIB ||
               type == Tag::PARTIAL_TIE || is_s_line_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, StaffTextBase>) {
        return type == Tag::STAFF_TEXT || type == Tag::STAVE_SHARING_LABEL || type == Tag::SYSTEM_TEXT || type == Tag::TRIPLET_FEEL ||
               type == Tag::PLAYTECH_ANNOTATION || type == Tag::CAPO || type == Tag::STRING_TUNINGS;
    } else if constexpr (loia::is_same_v<T, Symbol>) {
        return type == Tag::SYMBOL || type == Tag::HOOK || type == Tag::NOTEHEAD || type == Tag::SYSTEM_DIVIDER;
    } else if constexpr (loia::is_same_v<T, SystemText>) {
        return type == Tag::SYSTEM_TEXT || type == Tag::TRIPLET_FEEL;
    } else if constexpr (loia::is_same_v<T, TextBase>) {
        return is_text_base_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, TextLineBase>) {
        return is_text_line_base_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, Tie>) {
        return type == Tag::TIE || type == Tag::LAISSEZ_VIB || type == Tag::PARTIAL_TIE;
    } else if constexpr (loia::is_same_v<T, VBox>) {
        return type == Tag::VBOX || type == Tag::TBOX || type == Tag::FBOX;
    } else {
        return T::classof(type);
    }
}

template <typename To, typename From>
bool is_classof(From *p) noexcept {
    using ResultType = loia::remove_pointer_t<To>;
    return p ? ResultType::classof(p) : false;
}

enum class CastMode {
    CHECK = 0, // should be correct; assert if still not
    BAD,       // known to be bad; don’t assert, we’ll fix it later
    MAYBE_BAD  // in this case it’s okay if type mismatch
};

template <typename To, typename From>
To item_cast(From from, CastMode mode = CastMode::CHECK) noexcept {
    if constexpr (loia::is_convertible_v<From, To>) {
        return static_cast<To>(from);
    } else {
        using Target = loia::remove_cv_t<loia::remove_pointer_t<To>>;
        To casted;
        if constexpr (requires {
                          static_cast<To>(from);
                          item_type_allows<Target>(from);
                      }) {
            const bool matches = from && item_type_allows<Target>(from);
            casted = matches ? static_cast<To>(from) : nullptr;
        } else {
            static_assert(loia::is_same_v<To, void>, "item_cast target must satisfy item_type_allows");
        }
        if (mode == CastMode::CHECK) {
            if (!(casted || !from)) {
                report_bad_cast(type_name<From>(), type_name<To>(), __FILE__, __LINE__);
            }
            LOIA_DEBUG_ASSERT(casted || !from);
        }
        return casted;
    }
}
} // namespace mu::engraving

export namespace mu::engraving::rtti {
/* ===============================================
This visitor to foreaching the list of given types
How to use:
1. Make types list:
using SomeTypeList = TypeList<ItemA, ItemB>;

2. Create subclass like this, and implement the `doVisit` method:
class FooVisitor : public rtti::Visitor<FooVisitor>
{
public:
    template<typename T>
    static bool doVisit(EngravingItem* item, ...)
    {
        if (T::classof(item)) {
            ...
            return true;
        }
        return false;
    }
};

3. Call the `visit` method:

FooVisitor::visit(SomeTypeList {}, item, ...);

*/

template <typename... Types>
struct TypeList {};

template <typename Impl>
struct Visitor {
    enum Policy { MAY_BE_NOT_FOUND = 0, SHOULD_BE_FOUND };

    template <typename... Types, typename... Args>
    static bool visit(TypeList<Types...> types, Args &&...args) {
        return visit(Policy::MAY_BE_NOT_FOUND, types, loia::forward<Args>(args)...);
    }

    template <typename... Types, typename... Args>
    static bool visit(Policy policy, TypeList<Types...> types, Args &&...args) {
        bool found = visit_helper(types, loia::forward<Args>(args)...);
        if (policy == Policy::SHOULD_BE_FOUND) {
            DO_ASSERT(found);
        }
        return found;
    }

private:
    template <typename... Args>
    static bool visit_helper(TypeList<>, Args &&...) {
        return false;
    }

    template <class Head, class... Tail, typename... Args>
    static bool visit_helper(TypeList<Head, Tail...>, Args &&...args) {
        bool found = Impl::template do_visit<Head>(args...);
        if (!found) {
            found = visit_helper(TypeList<Tail...>{}, loia::forward<Args>(args)...);
        }
        return found;
    }
};
} // namespace mu::engraving::rtti

// --- src/engraving/infrastructure/scorecheckpoint.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct MasterScore;

struct ScoreCheckpoint {
    struct Data;

    ScoreCheckpoint() noexcept;
    ScoreCheckpoint(ScoreCheckpoint &&) noexcept;
    ScoreCheckpoint &operator=(ScoreCheckpoint &&) noexcept;
    ~ScoreCheckpoint() noexcept;

    ScoreCheckpoint(const ScoreCheckpoint &) = delete;
    ScoreCheckpoint &operator=(const ScoreCheckpoint &) = delete;

    inline explicit operator bool() const noexcept { return data_.has_value(); }

    static ScoreCheckpoint capture(MasterScore &master);
    void rollback(MasterScore &master) &&;

private:
    explicit ScoreCheckpoint(loia::Box<Data> data) noexcept;

    loia::Optional<loia::Box<Data>> data_;
};

} // namespace mu::engraving

// --- src/engraving/infrastructure/shape.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving {
struct EngravingItem;

//---------------------------------------------------------
//   ShapeElement
//---------------------------------------------------------

struct ShapeElement : public RectF {
public:

    inline ShapeElement(const RectF &f, const EngravingItem *p, ElementType type, bool ignore_for_layout = false,
                        bool visible = true) noexcept
        : RectF(f), item_(p), type_(type), ignore_for_layout_(ignore_for_layout), visible_(visible), has_explicit_visible_(true) {}

    ShapeElement(const RectF &f, const EngravingItem *p, bool ignore_for_layout) noexcept;

    ShapeElement(const RectF &f, const EngravingItem *p) noexcept;

    inline ShapeElement(const RectF &f) noexcept : RectF(f) {}

    inline const EngravingItem *item() const noexcept { return item_; }

    void set_item(const EngravingItem *item) noexcept;

    inline ElementType type() const noexcept { return type_; }

    bool visible() const noexcept;

    inline bool is_type(ElementType t) const noexcept { return type() == t; }

    inline bool ignore_for_layout() const noexcept { return ignore_for_layout_; }

private:
    const EngravingItem *item_ = nullptr;
    ElementType type_ = ElementType::INVALID;
    bool ignore_for_layout_ = false;
    bool visible_ = true;
    bool has_explicit_visible_ = false;
};

static_assert(sizeof(ShapeElement) == 48);

//---------------------------------------------------------
//   Shape
//---------------------------------------------------------

struct Shape {

    enum class Type : unsigned char {
        FIXED,    // fixed size, like just bbox
                  //        FixedX,     // not implemented (reserved)
                  //        FixedY,     // not implemented (reserved)
        COMPOSITE // composed of other shapes
    };

    inline Shape(Type t = Type::FIXED) : type_(t) {}

    inline Shape(const RectF &r, const EngravingItem *p = nullptr, Type t = Type::FIXED) : type_(t) { set_b_box(r, p); }

    Shape(const loia::Vec<RectF> &rects, const EngravingItem *p = nullptr);

    inline Type type() const { return type_; }

    inline bool is_composite() const { return type_ == Type::COMPOSITE; }

    inline loia::usize size() const { return elements_.size(); }

    inline bool empty() const { return elements_.empty(); }

    inline void clear() { elements_.clear(); }

    inline void clear(Type type) {
        clear();
        type_ = type;
    }

    inline bool equal(const Shape &sh) const {
        if (type_ != sh.type_) {
            return false;
        }

        switch (type_) {
            case Type::FIXED: return this->bbox() == sh.bbox();
            case Type::COMPOSITE: return this->elements_ == sh.elements_;
        }

        return true;
    }

    // Fixed
    void set_b_box(const RectF &r, const EngravingItem *p = nullptr);
    void add_b_box(const RectF &r);

    // Composite
    void add(const Shape &s);
    void add_translated(const Shape &other, const PointF &offset);
    void add(const ShapeElement &shape_el);

    inline void add(const RectF &r, const EngravingItem *p, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, p, type, ignore_for_layout, visible));
    }

    inline void add(const RectF &r, const EngravingItem *p, bool ignore_for_layout) { add(ShapeElement(r, p, ignore_for_layout)); }

    inline void add(const RectF &r, const EngravingItem *p) { add(ShapeElement(r, p)); }

    inline void add(const RectF &r) { add(ShapeElement(r)); }

    void remove(const RectF &);
    void remove(const Shape &);

    template <typename Predicate>
    inline bool remove_if(Predicate p) {
        return elements_.erase_if(p) > 0;
    }

    // ---

    inline const loia::Vec<ShapeElement> &elements() const { return elements_; }

    inline loia::Vec<ShapeElement> &elements() { return elements_; }

    loia::Vec<RectF> to_rects() const;

    loia::Optional<ShapeElement> find_if(loia::FnRef<bool(const ShapeElement &)> func) const;
    loia::Optional<ShapeElement> find_first(ElementType type) const;
    loia::Optional<ShapeElement> get_first() const;

    void remove_invisibles();
    void remove_types(const loia::FlatSet<ElementType> &types);

    void add_horizontal_spacing(EngravingItem *item, double left, double right);

    Shape &translate(const PointF &);
    void translate_x(double);
    void translate_y(double);
    Shape translated(const PointF &) const;
    Shape &scale(const SizeF &);
    Shape scaled(const SizeF &) const;
    Shape &adjust(double xp1, double yp1, double xp2, double yp2);
    Shape adjusted(double xp1, double yp1, double xp2, double yp2) const;
    Shape &pad(double p);
    Shape padded(double p) const;
    Shape &transform(const muse::draw::Transform &t);
    Shape transformed(const muse::draw::Transform &t);

    RectF bbox() const;
    double min_vertical_distance(const Shape &, double min_horizontal_clearance = 0.0) const;
    double vertical_clearance(const Shape &, double min_horizontal_distance = 0.0) const;
    double top_distance(const PointF &) const;
    double bottom_distance(const PointF &) const;
    double left() const;
    double right() const;
    double top() const;
    double bottom() const;
    double width() const;
    double height() const;
    double top_at_x(double x) const;
    double bottom_at_x(double x) const;
    double right_most_edge_at_height(double y_above, double y_below) const;
    double left_most_edge_at_height(double y_above, double y_below) const;
    double left_most_edge_at_top() const;

    bool contains(const PointF &) const;
    bool intersects(const RectF &rr) const;
    bool intersects(const Shape &other) const;
    bool intersects_translated(const PointF &offset, const Shape &other, const PointF &other_offset) const;
    bool clears_vertically(const Shape &a) const;

private:

    Type type_ = Type::FIXED;
    loia::Vec<ShapeElement> elements_;
};

void dump(const ShapeElement &sh, loia::String &out);
void dump(const Shape &sh, loia::String &out);
loia::String dump(const Shape &sh);

//---------------------------------------------------------
//   intersects
//---------------------------------------------------------

inline bool intersects(double a, double b, double c, double d, double min_clearance = 0.0) {
    if (a == b || c == d) {
        return false;
    }
    return (b + min_clearance > c) && (a < d + min_clearance);
}
} // namespace mu::engraving

// --- src/engraving/infrastructure/smufl.h ---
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

export namespace mu::engraving {
struct Smufl {

    static bool init();

    struct Code {
        char32_t smufl_code = 0;
        char32_t music_sym_block_code = 0;

        inline bool is_valid() const { return smufl_code != 0 || music_sym_block_code != 0; }
    };

    static const Code code(SymId id);
    static char32_t smufl_code(SymId id);

private:

    static bool load_glyph_names_json();

    static loia::Array<Code, loia::usize(SymId::LAST_SYM) + 1> s_sym_id_codes;
};
} // namespace mu::engraving

// --- src/engraving/internal/engravingconfiguration.h ---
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

export namespace mu::engraving {
struct EngravingConfiguration {
    bool read_external_images = false;

    EngravingConfiguration();

    void init();

    loia::String default_style_file_path() const;
    loia::String part_style_file_path() const;

    SizeF default_page_size() const;

    Color default_color() const;
    Color note_background_color() const;

    bool dynamics_apply_to_all_voices() const;
    bool auto_update_fretboard_diagrams() const;

    bool allow_reading_images_from_outside_mscz() const;

    bool guitar_pro_import_experimental() const;
    bool negative_frets_allowed() const;
    void set_guitar_pro_multivoice_enabled(bool multi_voice);
    bool guitar_pro_multivoice_enabled() const;
    bool specific_slurs_layout_workaround() const;
    bool prefer_same_string_for_transpose() const;
    bool keep_dead_notes_unchanged_on_transpose() const;

private:
    bool multi_voice_ = false;
};
} // namespace mu::engraving

// --- src/engraving/style/pagestyle.h ---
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

export namespace mu::engraving {
const loia::Vec<Sid> &page_styles();

struct MStyle;

struct PageSizeGetAccessor {
    PageSizeGetAccessor(const MStyle &style);

    double width() const;
    double height() const;
    double printable_width() const;
    double even_top_margin() const;
    double even_bottom_margin() const;
    double even_left_margin() const;
    double odd_top_margin() const;
    double odd_bottom_margin() const;
    double odd_left_margin() const;
    double twosided() const;
    double spatium() const;

private:
    const MStyle &style_;
};

struct PageSizeSetAccessor {
    PageSizeSetAccessor(MStyle &style);

    double width() const;
    double height() const;
    double printable_width() const;
    double even_top_margin() const;
    double even_bottom_margin() const;
    double even_left_margin() const;
    double odd_top_margin() const;
    double odd_bottom_margin() const;
    double odd_left_margin() const;
    double twosided() const;
    double spatium() const;

    void set_width(double v);
    void set_height(double v);
    void set_printable_width(double v);
    void set_even_top_margin(double v);
    void set_even_bottom_margin(double v);
    void set_even_left_margin(double v);
    void set_odd_top_margin(double v);
    void set_odd_bottom_margin(double v);
    void set_odd_left_margin(double v);
    void set_twosided(double v);
    void set_spatium(double v);

private:
    MStyle &style_;
};
} // namespace mu::engraving

// --- src/engraving/style/style.h ---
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

export namespace mu::engraving {
struct Score;

struct MStyle {
    MStyle() = default;

    inline const PropertyValue &style_v(Sid idx) const { return value(idx); }

    inline Spatium style_s(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::SPATIUM);
        return value(idx).value<Spatium>();
    }

    inline double style_absolute(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::SPATIUM);
        return value_absolute(idx);
    }

    inline loia::String style_st(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::STRING);
        return value(idx).value<loia::String>();
    }

    inline bool style_b(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::BOOL);
        return value(idx).to_bool();
    }

    inline double style_d(Sid idx) const {
        LOIA_DEBUG_ASSERT(MStyle::value_type(idx) == PType::REAL);
        return value(idx).to_real();
    }

    inline int style_i(Sid idx) const { /* can be int or enum, so no assert */ return value(idx).to_int(); }

    const PropertyValue &value(Sid idx) const;
    double value_absolute(Sid idx) const;

    void set(Sid idx, const PropertyValue &v);
    void clear(Sid idx);

    inline double spatium() const { return style_d(Sid::SPATIUM); }

    inline void set_spatium(double v) { set(Sid::SPATIUM, v); }

    double default_spatium() const;

    bool is_default(Sid idx) const;

    inline bool has_explicit_value(Sid idx) const { return idx != Sid::NOSTYLE && values_[loia::usize(idx)].is_valid(); }

    void set_default_style_version(const int defaults_version);
    int default_style_version() const;

    bool read(muse::io::IODevice *device, bool ign = false);
    void read(XmlReader &e, compat::ReadChordListHook *read_chord_list_hook, int msc_version);
    bool write(muse::io::IODevice *device, bool transaction_snapshot = false);
    void save(XmlWriter &xml, bool optimize);
    void save_470(XmlWriter &xml, const write::Write470Features &features, bool force_show_one_instrument,
                  loia::Optional<loia::FnRef<void(XmlWriter &)>> write_inline_chord_list = loia::nullopt) const;
    static bool is_valid(muse::io::IODevice *device);

    void precompute_values();

    static PType value_type(const Sid);
    static const char *value_name(const Sid);
    static Sid style_idx(loia::StrView name);

private:
    bool read_properties(XmlReader &);

    void apply_compat_style_vals(int msc_version);

    loia::Array<PropertyValue, loia::usize(Sid::STYLES)> values_;
    loia::Array<double, loia::usize(Sid::STYLES)> precomputed_values_;
};

loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);
} // namespace mu::engraving

// --- src/engraving/style/style470.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
struct MStyle;
struct Score;

enum class Style470Disposition : loia::u8 {
    LEGACY,
    DROP_ALWAYS,
    CHECK_IF_JIANPU,
    CHECK_IF_NAMES,
    CHECK_IF_DASHED_BARS,
    CHECK_IF_LYRICS_AND_DYNAMICS,
    CHECK_IF_LYRICS_AND_GRAND_STAFF,
    CHECK_IF_LYRICS_AND_VOCAL_STAVES,
    CHECK_IF_DYNAMICS_AND_VOCAL_STAVES,
    CHECK_IF_SLURS_EXPLICIT,
    CHECK_IF_TIES_EXPLICIT,
};

inline constexpr loia::usize style470_expected_sid_count = 2079;
inline constexpr loia::usize style470_five_only_count = 107;
inline constexpr loia::usize style470_legacy_count = style470_expected_sid_count - style470_five_only_count;

// Any Sid addition or reordering must update the 4.70 disposition table before bumping this count.
static_assert(static_cast<loia::usize>(Sid::STYLES) == style470_expected_sid_count,
              "Classify new Sid entries for 4.70 export in style470.h before updating style470_expected_sid_count.");
static_assert(static_cast<loia::usize>(Sid::JIANPU_DURATION_LINE_THICKNESS) + 1 == static_cast<loia::usize>(Sid::STYLES),
              "Appended Sid detected: classify its 4.70 disposition in style470.h.");

namespace detail {
consteval loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> build_style470_dispositions() {
    loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> table{};
    loia::usize five_only = 0;

    const auto set = [&](Sid sid, Style470Disposition disposition) {
        const auto idx = static_cast<loia::usize>(sid);
        if (idx >= table.size() || disposition == Style470Disposition::LEGACY || table[idx] != Style470Disposition::LEGACY) {
            loia::consteval_fail("invalid or duplicate 4.70 style disposition entry");
        }
        table[idx] = disposition;
        ++five_only;
    };

    // Styles already projected by part, bracket, and label conversions (71).
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_FORMAT_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_FORMAT_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_ALIGN_INCLUDE_GROUP_BRACKETS, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_MULTIPLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_ORIENTATION, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_VERTICAL_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HORIZONTAL_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_ENABLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::TEXT_FOR_UNISON_LABEL, Style470Disposition::DROP_ALWAYS);
    set(Sid::UNISON_LABEL_RESTATE_ON_NEW_SYSTEM, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_FOLLOW_INSTRUMENT_NUMERALS, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_SINGLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_MULTIPLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_ENABLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_INSTR_CHANGE_PLAYER_NUM, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_CHANGE_MIN_DISTANCE, Style470Disposition::DROP_ALWAYS);
    set(Sid::WINDS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::VOCALS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::STRINGS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::OTHERS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_LINE_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_HOOK_LEN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_TEXT_ORIENTATION, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_TEXT_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_HANG_TEXT_INTO_MARGIN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_NAMES, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_GROUP_BRACKET, Style470Disposition::DROP_ALWAYS);
    set(Sid::ENABLE_STAVE_SHARING, Style470Disposition::DROP_ALWAYS);
    set(Sid::ALLOW_VOICE_CROSSING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_FACE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_SIZE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_LINE_SPACING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_SPATIUM_DEPENDENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_STYLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_OFFSET, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_PADDING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_ROUND, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_FG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_BG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_POSITION, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_FACE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_SIZE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_LINE_SPACING, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_SPATIUM_DEPENDENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_STYLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_OFFSET_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_PLACEMENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POS_ABOVE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POS_BELOW, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_MIN_DISTANCE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_PADDING, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_ROUND, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_FG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_BG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POSITION, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_MUSICAL_SYMBOL_SIZE, Style470Disposition::DROP_ALWAYS);

    // Feature-gated 5.0-only styles (36).
    set(Sid::INSTRUMENT_NAMES_ALIGN_LONG, Style470Disposition::CHECK_IF_NAMES);
    set(Sid::INSTRUMENT_NAMES_ALIGN_SHORT, Style470Disposition::CHECK_IF_NAMES);
    set(Sid::INSTRUMENT_NAMES_STACK_VERTICALLY, Style470Disposition::CHECK_IF_NAMES);

    set(Sid::DASH_BAR_WIDTH, Style470Disposition::CHECK_IF_DASHED_BARS);
    set(Sid::DASH_BAR_DASH, Style470Disposition::CHECK_IF_DASHED_BARS);
    set(Sid::DASH_BAR_GAP, Style470Disposition::CHECK_IF_DASHED_BARS);

    set(Sid::LYRICS_AUTO_CENTER_ON_GRAND_STAFF, Style470Disposition::CHECK_IF_LYRICS_AND_GRAND_STAFF);
    set(Sid::LYRICS_AUTO_CENTER_ON_VOCAL_STAVES, Style470Disposition::CHECK_IF_LYRICS_AND_VOCAL_STAVES);
    set(Sid::LYRICS_STACKING_ORDER, Style470Disposition::CHECK_IF_LYRICS_AND_DYNAMICS);
    set(Sid::DYNAMICS_HAIRPINS_AUTO_CENTER_ON_VOCAL_STAVES, Style470Disposition::CHECK_IF_DYNAMICS_AND_VOCAL_STAVES);

    set(Sid::MASK_SLURS, Style470Disposition::CHECK_IF_SLURS_EXPLICIT);
    set(Sid::MASK_TIES, Style470Disposition::CHECK_IF_TIES_EXPLICIT);

    set(Sid::JIANPU_NUMBER_FONT_FACE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_SIZE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_LINE_SPACING, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_SPATIUM_DEPENDENT, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_STYLE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_ALIGN, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_OFFSET, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_TYPE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_PADDING, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_WIDTH, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_ROUND, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_FG_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_BG_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_POSITION, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_MUSICAL_SYMBOL_SIZE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_VERTICAL_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_VOICE_VERTICAL_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_OCTAVE_DOT_RADIUS, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_OCTAVE_DOT_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_THICKNESS, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DURATION_LINE_THICKNESS, Style470Disposition::CHECK_IF_JIANPU);

    if (five_only != style470_five_only_count) {
        loia::consteval_fail("4.70 five-only style count mismatch");
    }
    return table;
}
} // namespace detail

inline constexpr loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> style470_dispositions =
    detail::build_style470_dispositions();

static_assert(style470_dispositions.size() == static_cast<loia::usize>(Sid::STYLES));

[[nodiscard]] constexpr Style470Disposition style470_disposition(Sid sid) noexcept {
    if (sid == Sid::NOSTYLE || static_cast<loia::usize>(sid) >= style470_dispositions.size()) {
        return Style470Disposition::LEGACY;
    }
    return style470_dispositions[static_cast<loia::usize>(sid)];
}

[[nodiscard]] constexpr bool is_legacy_style_470(Sid sid) noexcept { return style470_disposition(sid) == Style470Disposition::LEGACY; }

bool style_sid_is_470_compatible(const MStyle &style, Sid sid, const write::Write470Features &features);
bool is_style_470_compatible(const MStyle &style, const write::Write470Features &features);
loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);

} // namespace mu::engraving

// --- src/engraving/style/styledef.h ---

// --- src/engraving/style/textstyle.h ---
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

export namespace mu::engraving {

struct OffsetSids {
    Sid above = Sid::NOSTYLE;
    Sid below = Sid::NOSTYLE;
};

enum class TextStylePropertyType : char {
    UNDEFINED = 0,
    FONT_FACE,
    FONT_SIZE,
    LINE_SPACING,
    SIZE_SPATIUM_DEPENDENT,
    FONT_STYLE,
    COLOR,
    TEXT_ALIGN,
    OFFSET,
    FRAME_TYPE,
    FRAME_PADDING,
    FRAME_WIDTH,
    FRAME_ROUND,
    FRAME_BORDER_COLOR,
    FRAME_FILL_COLOR,
    MUSICAL_SYMBOLS_SCALE,
    MUSICAL_SYMBOLS_SIZE,
    POSITION
};

struct TextStyleProperty {
    TextStylePropertyType type;
    Sid sid;
    Pid pid;
};

inline constexpr loia::usize text_style_size = 16;

struct TextStyle {
    loia::Array<TextStyleProperty, ::mu::engraving::text_style_size> properties;
    OffsetSids offset_sids;

    inline auto begin() { return properties.begin(); }

    inline auto end() { return properties.end(); }

    inline auto begin() const { return properties.begin(); }

    inline auto end() const { return properties.end(); }

    inline auto size() const { return properties.size(); }

    inline auto &operator[](loia::usize i) { return properties[i]; }

    inline const auto &operator[](loia::usize i) const { return properties[i]; }

    inline auto &at(loia::usize i) {
        if (i >= properties.size()) {
            loia::panic("TextStyle::at");
        }
        return properties[i];
    }

    inline const auto &at(loia::usize i) const {
        if (i >= properties.size()) {
            loia::panic("TextStyle::at");
        }
        return properties[i];
    }
};

const TextStyle *text_style(TextStyleType);
const loia::Vec<TextStyleType> &all_text_styles();
const loia::Vec<TextStyleType> &editable_text_styles();
const loia::Vec<TextStyleType> &primary_text_styles();
} // namespace mu::engraving

// --- src/engraving/dom/excerpt.h ---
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

export namespace mu::engraving {
struct MasterScore;
struct Measure;
struct Part;
struct Score;
struct Staff;
struct Spanner;
struct TieMap;

struct Excerpt {
    inline Excerpt(MasterScore *master_score = nullptr) { master_score_ = master_score; }

    Excerpt(const Excerpt &ex, bool copy_contents = true);
    Excerpt &operator=(const Excerpt &) = delete;

    ~Excerpt();

    bool inited() const;

    bool custom() const;
    void mark_as_custom();

    const ID &initial_part_id() const;
    void set_initial_part_id(const ID &id);

    inline MasterScore *master_score() const { return master_score_; }

    inline Score *excerpt_score() const { return excerpt_score_; }

    void set_excerpt_score(Score *s);

    const loia::String &name() const;
    void set_name(const loia::String &name, bool save_and_notify = true);

    // The name used to store this excerpt in the msc file/folder.
    // When reading/writing, the engraving module sets this value, so that other
    // modules can also read/write data about this excerpt using the correct name.
    bool has_file_name() const;
    const loia::String &file_name() const;
    void set_file_name(const loia::String &file_name);
    void update_file_name(loia::usize index = muse::nidx);

    loia::Vec<Part *> parts() const;

    inline const loia::Vec<PartId> &part_ids() const noexcept { return parts_; }

    void set_parts(const loia::Vec<Part *> &parts);
    void append_part(Part *part);
    void remove_part(const Part *part);

    bool contains_part(const Part *part) const;

    void remove_part(const ID &id);

    loia::usize nstaves() const;
    bool is_empty() const;

    TracksMap compute_tracks_mapping() const;
    const TracksMap &tracks_mapping();
    void set_tracks_mapping(const TracksMap &tracks_mapping);

    void set_voice_visible(Staff *staff, voice_idx_t voice_index, bool visible);

    static loia::Vec<Excerpt *> create_excerpts_from_parts(const loia::Vec<Part *> &parts, MasterScore *score);

    static void create_excerpt(Excerpt *);
    static void clone_staves(Score *source_score, Score *dst_score, const loia::Vec<staff_idx_t> &source_staves_indexes,
                             const TracksMap &all_tracks);
    static void clone_measures(Score *oscore, Score *score);
    static void link_measures(Score *excerpt_score, Score *master_score);
    static void clone_staff(Staff *ostaff, Staff *nstaff, bool clone_spanners = true);
    static void clone_staff2(Staff *ostaff, Staff *nstaff, const Fraction &start_tick, const Fraction &end_tick);
    static void clone_spanner(Spanner *s, Score *score, track_idx_t dst_track, track_idx_t dst_track2);
    static void create_linked_tabs(MasterScore *score);

private:
    friend struct CheckpointAccess;
    friend struct MasterScore;

    static void promote_gap_rests_to_real_rests(const Measure *measure, staff_idx_t staff_idx);

    void set_inited(bool inited);
    void write_name_to_meta_tags();

    void update_tracks_mapping();
    void sync_voice_visibility();

    MasterScore *master_score_ = nullptr;
    Score *excerpt_score_ = nullptr;
    loia::String name_;
    loia::String file_name_;
    loia::Vec<PartId> parts_;
    TracksMap tracks_mapping_;
    bool inited_ = false;
    ID initial_part_id_;
};
} // namespace mu::engraving

// --- src/engraving/dom/tiejumppointlist.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
struct Note;
struct Score;
struct Tie;
struct TieJumpPointList;

// Items of TieJumpPointList
// Stores information about an endpoint
struct TieJumpPoint {
    TieJumpPoint(Note *note, bool active, int idx, bool following_note);

    inline TieJumpPoint() {}

    Note *note() const;

    inline NoteId note_id() const noexcept { return note_; }

    Tie *end_tie() const;

    inline bool following_note() const { return following_note_; }

    inline const loia::String &id() const { return id_; }

    inline bool active() const { return active_; }

    inline void set_active(bool v) { active_ = v; }

    void change_active(bool v);

    // Stores the list that this end point belongs to. This is needed to find the start tie from an endpoint
    inline void set_jump_point_list(TieJumpPointList *jump_point_list) { jump_point_list_ = jump_point_list; }

    inline TieJumpPointList *jump_point_list() { return jump_point_list_; }

private:
    NoteId note_{};
    Score *score_ = nullptr;
    bool active_ = false;
    loia::String id_;
    TieJumpPointList *jump_point_list_ = nullptr;
    bool following_note_ = false;
};

// Created & deleted by Note
// Manages adding and removing ties from endpoints
struct TieJumpPointList {
    inline TieJumpPointList(Note *note) : note_(note) {}

    ~TieJumpPointList();

    inline Note *note() const noexcept { return note_; }

    inline void set_note(Note *note) noexcept { note_ = note; }

    inline void copy_from_for_checkpoint(const TieJumpPointList &other, Note *owner) {
        note_ = owner;
        jump_points_.reserve(other.jump_points_.size());
        for (const TieJumpPoint *jp : other.jump_points_) {
            auto *copy = new TieJumpPoint(*jp);
            copy->set_jump_point_list(this);
            jump_points_.push_back(copy);
        }
    }

    inline void rebind_owner(Note *owner) noexcept {
        note_ = owner;
        for (TieJumpPoint *jp : jump_points_) {
            jp->set_jump_point_list(this);
        }
    }

    void add(TieJumpPoint *item);
    void clear();

    inline loia::usize size() const { return jump_points_.size(); }

    inline bool empty() const { return jump_points_.empty(); }

    Tie *start_tie() const;
    Score *owner_score() const;

    TieJumpPoint *find_jump_point(const loia::String &id);
    void toggle_jump_point(const loia::String &id);

    void add_tie_to_score(TieJumpPoint *jump_point);
    void remove_tie_from_score(TieJumpPoint *jump_point);

    inline loia::Vec<TieJumpPoint *>::iterator begin() { return jump_points_.begin(); }

    inline loia::Vec<TieJumpPoint *>::const_iterator begin() const { return jump_points_.begin(); }

    inline loia::Vec<TieJumpPoint *>::iterator end() { return jump_points_.end(); }

    inline loia::Vec<TieJumpPoint *>::const_iterator end() const { return jump_points_.end(); }

private:
    loia::Vec<TieJumpPoint *> jump_points_;
    Note *note_ = nullptr;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/poollookupview.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

// Compact 16-byte type-erased lookup descriptor into a TypedDomPool<T, ChunkSize>.
// Kept synchronized in DomPoolStore::views_[] so hot DOM handle resolution inlines
// without pulling in all 105 concrete DOM headers or doing indirect function calls.
struct alignas(16) PoolLookupView {
    const void *chunks = nullptr;       // Points to TypedDomPool::chunks_.data() (array of Chunk*)
    loia::u32 next_fresh = 0;           // Upper bound on allocated slot indices
    loia::u16 slot_stride = 0;          // sizeof(TypedDomPool::SlotStorage)
    loia::u8 storage_offset_qwords = 0; // offsetof(Chunk, storage) >> 3
    loia::u8 chunk_shift = 0;           // log2(ChunkSize) in [3..6]

    inline void *lookup_raw(DomId id) const noexcept {
        const loia::u32 idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        const loia::u8 shift = chunk_shift;
        const loia::u8 *chunk = nullptr;
        loia::mem_copy(&chunk, static_cast<const loia::u8 *>(chunks) + static_cast<loia::usize>(idx >> shift) * sizeof(void *),
                       sizeof(chunk));
        const loia::u32 local = idx & ((loia::u32{1} << shift) - 1u);
        loia::u64 live_mask = 0;
        loia::mem_copy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (loia::u64{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        loia::u32 gen = 0;
        loia::mem_copy(&gen, chunk + 16u + static_cast<loia::usize>(local) * sizeof(loia::u32), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) +
                                static_cast<loia::usize>(local) * static_cast<loia::usize>(slot_stride);
        return const_cast<loia::u8 *>(chunk + off);
    }

    template <loia::usize ChunkSize>
    void *lookup_raw_fixed(DomId id) const noexcept {
        static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                      "PoolLookupView ChunkSize must be a power of 2 in [8, 64]");
        const loia::u32 idx = id.index();
        if (idx >= next_fresh) [[unlikely]] {
            return nullptr;
        }
        constexpr loia::usize mask = ChunkSize - 1u;
        const loia::u8 *chunk = nullptr;
        loia::mem_copy(&chunk, static_cast<const loia::u8 *>(chunks) + static_cast<loia::usize>(idx / ChunkSize) * sizeof(void *),
                       sizeof(chunk));
        const loia::usize local = idx & mask;
        loia::u64 live_mask = 0;
        loia::mem_copy(&live_mask, chunk, sizeof(live_mask));
        if ((live_mask & (loia::u64{1} << local)) == 0) [[unlikely]] {
            return nullptr;
        }
        loia::u32 gen = 0;
        loia::mem_copy(&gen, chunk + 16u + local * sizeof(loia::u32), sizeof(gen));
        if (gen != id.generation()) [[unlikely]] {
            return nullptr;
        }
        const loia::usize off = (static_cast<loia::usize>(storage_offset_qwords) << 3) + local * static_cast<loia::usize>(slot_stride);
        return const_cast<loia::u8 *>(chunk + off);
    }
};

static_assert(sizeof(PoolLookupView) == 16 && alignof(PoolLookupView) == 16);

} // namespace mu::engraving

// --- src/engraving/infrastructure/sourcehandle.h ---
export namespace mu::engraving {

struct EngravingObject;
enum struct SourceCollection { SEGMENTS, MEASURES, STAVES };

// Runtime identity only. EIDs, not these handles, are stored in score files.
struct SourceHandle {
    loia::u64 document = 0;
    DomId id{};

    constexpr bool is_valid() const noexcept { return document != 0 && !id.is_null() && id.generation() != 0; }

    constexpr bool valid() const noexcept { return is_valid(); }

    explicit constexpr operator bool() const noexcept { return is_valid(); }

    friend constexpr auto operator<=>(const SourceHandle &, const SourceHandle &) noexcept = default;
};

static_assert(sizeof(SourceHandle) == 16 && alignof(SourceHandle) == 8);

// Actual collection membership, distinct from constructor parentage.
void source_child_added(EngravingObject &owner, EngravingObject *item);
void source_child_removed(EngravingObject &owner, EngravingObject *item);
void touch_source_subtree(EngravingObject &item);
bool source_attached(EngravingObject &item);
bool source_object(const EngravingObject &item);
void source_collection_cleared(EngravingObject &owner, SourceCollection collection);

} // namespace mu::engraving

export namespace loia {
template <>
struct Hash<mu::engraving::SourceHandle> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const mu::engraving::SourceHandle &h) const noexcept {
        return hash_combine(hash_u64(h.document), Hash<mu::engraving::DomId>{}(h.id));
    }
};
} // namespace loia

// --- src/engraving/dom/tiemap.h ---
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

export namespace mu::engraving {
struct Tie;

//---------------------------------------------------------
//   TieMap
//---------------------------------------------------------

struct TieMap : ElementMap {
public:
    inline TieMap() {}

    inline Tie *find_new(Tie *o) const { return (Tie *) (ElementMap::find_new((EngravingItem *) o)); }

    inline void add(Tie *input_o, Tie *n) { ElementMap::add((EngravingItem *) input_o, (EngravingItem *) n); }
};
} // namespace mu::engraving

// --- src/engraving/dom/spannermap.h ---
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

export namespace mu::engraving {
struct Score;
struct Spanner;

//---------------------------------------------------------
//   SpannerMap
//---------------------------------------------------------

struct SpannerMap {
    using StorageMap = loia::BTreeMultiMap<int, SpannerId>;
    using Interval = FlatInterval<Spanner *>;
    using IntervalList = FlatIntervalIndex<Spanner *>::IntervalList;
    using IdInterval = FlatInterval<SpannerId>;
    using IdIntervalList = FlatIntervalIndex<SpannerId>::IntervalList;

    struct ConstIterator {
        using value_type = loia::Pair<int, Spanner *>;
        using difference_type = loia::isize;
        using reference = value_type;

        struct ArrowProxy {
            value_type value;

            inline const value_type *operator->() const noexcept { return &value; }
        };

        using pointer = ArrowProxy;

        ConstIterator() noexcept = default;

        inline ConstIterator(StorageMap::const_iterator it, StorageMap::const_iterator end, const Score *score) noexcept
            : it_(it), end_(end), score_(score) {
            skip_dead();
        }

        inline value_type operator*() const noexcept { return {it_->first, resolve_spanner(score_, it_->second)}; }

        inline ArrowProxy operator->() const noexcept { return ArrowProxy{**this}; }

        inline ConstIterator &operator++() noexcept {
            ++it_;
            skip_dead();
            return *this;
        }

        inline ConstIterator operator++(int) noexcept {
            ConstIterator prev = *this;
            ++*this;
            return prev;
        }

        inline bool operator==(const ConstIterator &other) const noexcept { return it_ == other.it_; }

    private:
        inline void skip_dead() noexcept {
            while (it_ != end_ && !resolve_spanner(score_, it_->second)) {
                ++it_;
            }
        }

        StorageMap::const_iterator it_{};
        StorageMap::const_iterator end_{};
        const Score *score_ = nullptr;
    };

    struct MapView {
        const StorageMap *storage = nullptr;
        const Score *score = nullptr;

        inline ConstIterator begin() const noexcept {
            return storage ? ConstIterator(storage->cbegin(), storage->cend(), score) : ConstIterator{};
        }

        inline ConstIterator end() const noexcept {
            return storage ? ConstIterator(storage->cend(), storage->cend(), score) : ConstIterator{};
        }

        inline ConstIterator cbegin() const noexcept { return begin(); }

        inline ConstIterator cend() const noexcept { return end(); }

        inline ConstIterator find(int tick) const noexcept {
            if (!storage) return {};
            auto it = storage->find(tick);
            while (it != storage->cend() && it->first == tick && !resolve_spanner(score, it->second)) {
                ++it;
            }
            if (it == storage->cend() || it->first != tick) {
                return end();
            }
            return ConstIterator(it, storage->cend(), score);
        }

        inline ConstIterator lower_bound(int tick) const noexcept {
            return storage ? ConstIterator(storage->lower_bound(tick), storage->cend(), score) : ConstIterator{};
        }

        inline ConstIterator upper_bound(int tick) const noexcept {
            return storage ? ConstIterator(storage->upper_bound(tick), storage->cend(), score) : ConstIterator{};
        }

        inline loia::usize size() const noexcept { return storage ? storage->size() : 0; }

        inline bool empty() const noexcept { return !storage || storage->empty(); }
    };

    using Map = MapView;

    inline explicit SpannerMap(const Score *score = nullptr) noexcept : score_(score) {}

    const IntervalList &find_contained(int start, int stop, bool exclude_collisions = false) const;
    const IntervalList &find_overlapping(int start, int stop, bool exclude_collisions = false) const;

    inline MapView map() const noexcept { return MapView{&map_, score_}; }

    inline const StorageMap &id_map() const noexcept { return map_; }

    void collect_intervals(IdIntervalList &regular_intervals, IdIntervalList &collision_free_intervals) const;

    inline ConstIterator begin() const noexcept { return map().begin(); }

    inline ConstIterator end() const noexcept { return map().end(); }

    inline ConstIterator cbegin() const noexcept { return map().cbegin(); }

    inline ConstIterator cend() const noexcept { return map().cend(); }

    inline bool empty() const noexcept { return map_.empty(); }

    inline loia::usize size() const noexcept { return map_.size(); }

    void add_spanner(Spanner *s);
    bool remove_spanner(Spanner *s);

    inline void clear() {
        map_.clear();
        index_.clear();
        collision_free_index_.clear();
        id_results_.clear();
        results_.clear();
        dirty_ = true;
    }

    void update() const;

    inline void set_dirty() const noexcept { dirty_ = true; } // must be called if a spanner changes start/length
#ifndef NDEBUG
    void dump() const;
#endif

private:
    friend struct CheckpointAccess;
    static Spanner *resolve_spanner(const Score *score, SpannerId id) noexcept;
    void populate_results() const;

    const Score *score_ = nullptr;
    StorageMap map_;
    mutable bool dirty_ = true;
    mutable FlatIntervalIndex<SpannerId> index_;
    mutable FlatIntervalIndex<SpannerId> collision_free_index_;
    mutable IdIntervalList id_results_;
    mutable IntervalList results_;
};
} // namespace mu::engraving

// --- src/engraving/dom/utils.h ---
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

export namespace mu::engraving {
struct Chord;
struct ChordRest;
struct Drumset;
struct EngravingItem;
struct KeySig;
struct Lyrics;
struct Measure;
struct Note;
struct PartialLyricsLine;
struct Rest;
struct Score;
struct Score;
struct Segment;
struct Selection;
struct Spanner;
struct Staff;
struct System;
struct Tuplet;
struct Volta;
struct NoteVal;

extern RectF handle_rect(const PointF &pos);

extern int pitch_key_adjust(int note, Key);
extern int line2pitch(int line, ClefType clef, Key);
extern int y2pitch(double y, ClefType clef, double spatium);

extern loia::String pitch2string(int v, bool use_flats = false);
extern int string2pitch(const loia::String &s);
extern loia::String convert_pitch_string_flats_and_sharps_to_unicode(const loia::String &str);

extern Note *next_chord_note(Note *note);
extern Note *prev_chord_note(Note *note);

extern Note *search_tie_note(const Note *note, const Segment *next_segment = nullptr, const bool disable_over_repeats = true);

extern int abs_step(int pitch);
extern int abs_step(int tpc, int pitch);

extern int abs_step(int line, ClefType clef);
extern int rel_step(int line, ClefType clef);
extern int rel_step(int pitch, int tpc, ClefType clef);
extern int pitch2step(int pitch);
extern int step2pitch(int step);
int chromatic_pitch_steps(const Note *note_l, const Note *note_r, const int nominal_diatonic_steps);
extern int note_val_to_line(const NoteVal &nval, const Staff *staff, const Fraction &tick);
extern AccidentalVal note_val_to_accidental_val(const NoteVal &nval, const Staff *staff, const Fraction &tick);
extern int compare_notes_pos(const Note *n1, const Note *n2);

extern Segment *skip_tuplet(Tuplet *tuplet);
extern SymIdList time_sig_sym_ids_from_string(const loia::String &, TimeSigStyle time_sig_style = TimeSigStyle::NORMAL);
extern Fraction actual_ticks(Fraction duration, Tuplet *tuplet, Fraction time_stretch);

extern Segment *segment_or_chord_rest_segment_at_same_tick(Segment *segment);

extern double y_staff_difference(const System *system1, const System *system2, staff_idx_t staff_idx1);

extern bool allow_remove_when_removing_staves(EngravingItem *item, staff_idx_t start_staff, staff_idx_t end_staff = 0);
extern bool move_down_when_adding_staves(EngravingItem *item, staff_idx_t start_staff, staff_idx_t end_staff = 0);

extern void collect_chords_and_rest(Segment *segment, staff_idx_t staff_idx, loia::Vec<Chord *> &chords, loia::Vec<Rest *> &rests);
extern void collect_chords_overlapping_rests(Segment *segment, staff_idx_t staff_idx, loia::Vec<Chord *> &chords);
extern loia::Vec<EngravingItem *> collect_system_objects(const Score *score, const loia::Vec<Staff *> &staves = {});
extern loia::HashSet<EngravingItem *> collect_elements_anchored_to_chord_rest(const ChordRest *cr);
extern loia::HashSet<EngravingItem *> collect_elements_anchored_to_note(const Note *cr, bool include_forward_ties_spanners,
                                                                        bool include_backward_ties_spanners);

extern MeasureBeat find_beat(const Score *score, int tick);

extern bool note_anchored_spanner_is_in_range(const Spanner *, const Fraction &range_start, const Fraction &range_end);

extern Interval ornament_interval_to_general_interval(OrnamentInterval interval);

extern loia::String format_unique_excerpt_name(const loia::String &base_name, const loia::Vec<loia::String> &all_excerpt_lower_names);
extern loia::String escape_file_name(const loia::String &fn);

extern bool is_first_system_key_sig(const KeySig *ks);

extern loia::String bend_amount_to_string(int fulls, int quarts, bool use_fractions = true);

extern InstrumentTrackId make_instrument_track_id(const EngravingItem *item);

extern loia::Vec<Measure *> find_following_repeat_measures(const Measure *measure, bool use_mm_rests = true);
extern loia::Vec<Measure *> find_previous_repeat_measures(const Measure *measure);
extern bool repeat_has_partial_lyric_line(const Measure *end_repeat_measure);
extern bool segments_are_adjacent(const Segment *first_seg, const Segment *second_seg);
extern bool segments_are_in_different_repeat_segments(const Segment *first_seg, const Segment *second_seg);
extern bool is_valid_bar_line_for_repeat_section(const Segment *first_seg, const Segment *second_seg);

extern PartialLyricsLine *find_prev_partial_lyrics_line_dash(Lyrics *lyrics);

extern bool is_element_in_fret_box(const EngravingItem *item);

extern Lyrics *search_next_lyrics(Segment *s, staff_idx_t staff_idx, int verse, PlacementV p);
extern bool note_is_before(const Note *n1, const Note *n2) noexcept;
extern void update_percussion_notes(Chord *c, const Drumset *drumset);

// Jianpu duration marks: augmentation lines after the digit, diminution beams under it.
extern int jianpu_augmentation_lines_for_duration(const TDuration &duration);
extern int jianpu_diminution_lines_for_duration(const TDuration &duration);
// The augmentation dots of a duration that its augmentation lines do not already show.
extern int jianpu_residual_dots(DurationType type, int dots);
} // namespace mu::engraving

// --- src/engraving/dom/keylist.h ---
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

export namespace mu::engraving {
//---------------------------------------------------------
//   KeyList
//    this list is instantiated for every staff
//    to keep track of key signature changes
//---------------------------------------------------------

struct KeyList : loia::BTreeMap<int, KeySigEvent> {
public:
    inline KeyList() {}

    KeySigEvent key(int tick) const;
    KeySigEvent prev_key(int tick) const;
    void set_key(int tick, KeySigEvent);
    int next_key_tick(int tick) const;
    int current_key_tick(int tick) const;
};
} // namespace mu::engraving

// --- src/engraving/dom/connector.h ---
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

export namespace mu::engraving {
struct EngravingItem;
struct EngravingObject;
struct Score;

//---------------------------------------------------------
//   @@ ConnectorInfo
///    Stores a general information on various connecting
///    elements (currently only spanners) including their
///    endpoints locations.
///    Base class of helper classes used to read and write
///    such elements.
//---------------------------------------------------------

struct ConnectorInfo {

public:
    ConnectorInfo(const EngravingItem *current, int track = -1, Fraction = {-1, 1});
    ConnectorInfo(const Score *score, const Location &current_location);
    virtual ~ConnectorInfo() = default;

    inline ConnectorInfo *prev() const { return prev_; }

    inline ConnectorInfo *next() const { return next_; }

    ConnectorInfo *start();
    ConnectorInfo *end();

    inline ElementType type() const { return type_; }

    inline const Location &location() const { return current_loc_; }

    bool connect(ConnectorInfo *other);
    bool finished() const;

    // for reconnection of broken connectors
    int connection_distance(const ConnectorInfo &c2) const;
    void force_connect(ConnectorInfo *c2);

    inline bool has_previous() const { return prev_loc_.measure() != loia::min_value<int>(); }

    inline bool has_next() const { return next_loc_.measure() != loia::min_value<int>(); }

    inline bool is_start() const { return !has_previous() && has_next(); }

    inline bool is_middle() const { return has_previous() && has_next(); }

    inline bool is_end() const { return has_previous() && !has_next(); }

protected:

    void update_location(const EngravingItem *e, Location &i, bool clipboardmode);
    void update_current_info(bool clipboardmode);

    inline bool current_updated() const { return current_updated_; }

    inline void set_current_updated(bool v) { current_updated_ = v; }

    ConnectorInfo *find_first();
    const ConnectorInfo *find_first() const;
    ConnectorInfo *find_last();
    const ConnectorInfo *find_last() const;

    ElementType type_ = ElementType::INVALID;
    Location current_loc_;
    Location prev_loc_ = Location::absolute();
    Location next_loc_ = Location::absolute();

    ConnectorInfo *prev_ = nullptr;
    ConnectorInfo *next_ = nullptr;

private:
    bool finished_left() const;
    bool finished_right() const;

    static int ordered_connection_distance(const ConnectorInfo &c1, const ConnectorInfo &c2);

    const EngravingItem *current_ = nullptr;
    bool current_updated_ = false;
    const Score *score_ = nullptr;
};
} // namespace mu::engraving

// --- src/engraving/dom/drumset.h ---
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

export namespace mu::engraving {
struct Articulation;

struct DrumInstrumentVariant {
    int pitch = ::mu::engraving::invalid_pitch;
    TremoloType tremolo = TremoloType::INVALID_TREMOLO;
    loia::String articulation_name;

    inline bool operator==(const DrumInstrumentVariant &other) const noexcept {
        return pitch == other.pitch && tremolo == other.tremolo && articulation_name == other.articulation_name;
    }
};

//---------------------------------------------------------
//   DrumInstrument
//---------------------------------------------------------

struct DrumInstrument {
    loia::String name;

    // if notehead = HEAD_CUSTOM, custom, use noteheads
    NoteHeadGroup notehead = NoteHeadGroup::HEAD_INVALID; ///< notehead symbol set
    loia::Array<SymId, int(NoteHeadType::HEAD_TYPES)> noteheads = {SymId::NOTEHEAD_WHOLE, SymId::NOTEHEAD_HALF, SymId::NOTEHEAD_BLACK,
                                                                   SymId::NOTEHEAD_DOUBLE_WHOLE};

    int line = 0; ///< place notehead onto this line
    DirectionV stem_direction = DirectionV::AUTO;

    int panel_row = -1;
    int panel_column = -1;

    int voice = 0;
    loia::String shortcut;
    loia::Vec<DrumInstrumentVariant> variants;

    inline DrumInstrument() {}

    inline DrumInstrument(const loia::String &n, NoteHeadGroup nh, int l, DirectionV d, int pr = -1, int pc = -1, int v = 0,
                          loia::String sc = loia::String())
        : name(n), notehead(nh), line(l), stem_direction(d), panel_row(pr), panel_column(pc), voice(v), shortcut(sc) {}

    inline void add_variant(DrumInstrumentVariant v) { variants.push_back(v); }

    inline bool operator==(const DrumInstrument &other) const noexcept {
        return name == other.name && notehead == other.notehead && noteheads == other.noteheads && line == other.line &&
               stem_direction == other.stem_direction && voice == other.voice && shortcut == other.shortcut && variants == other.variants &&
               panel_row == other.panel_row && panel_column == other.panel_column;
    }
};

inline const int drum_instruments = 128;

//---------------------------------------------------------
//   Drumset
//    defines noteheads and line position for all
//    possible midi notes in a drumset
//---------------------------------------------------------

struct Drumset {
    bool is_valid(int pitch) const;

    inline NoteHeadGroup note_head(int pitch) const { return drums_[pitch].notehead; }

    inline SymId note_heads(int pitch, NoteHeadType t) const { return drums_[pitch].noteheads[int(t)]; }

    inline int line(int pitch) const { return drums_[pitch].line; }

    inline int voice(int pitch) const { return drums_[pitch].voice; }

    inline DirectionV stem_direction(int pitch) const { return drums_[pitch].stem_direction; }

    inline const loia::String &name(int pitch) const { return drums_[pitch].name; }

    loia::String translated_name(int pitch) const;

    inline loia::String shortcut(int pitch) const { return drums_[pitch].shortcut; }

    inline const loia::Vec<DrumInstrumentVariant> &variants(int pitch) const { return drums_[pitch].variants; }

    inline int panel_row(int pitch) const { return drums_[pitch].panel_row; }

    inline int panel_column(int pitch) const { return drums_[pitch].panel_column; }

    inline loia::usize percussion_panel_columns() const { return percussion_panel_columns_; }

    inline void set_percussion_panel_columns(loia::usize columns) { percussion_panel_columns_ = columns; }

    int pitch_for_shortcut(const loia::String &shortcut) const;

    // defaultPitchForLine tries to find the pitch of a normal notehead at "line". If a normal notehead can't be found it will
    // instead return the "first valid pitch" (i.e. the lowest used midi note)
    int default_pitch_for_line(int line) const;

    void save(XmlWriter &) const;
    void load_drum(XmlReader &);
    bool read_drum_properties(XmlReader &, int);
    void clear();
    int next_pitch(int) const;
    int prev_pitch(int) const;

    inline DrumInstrument &drum(int i) { return drums_[i]; }

    inline const DrumInstrument &drum(int i) const { return drums_[i]; }

    inline void set_drum(int pitch, const DrumInstrument &di) { drums_[pitch] = di; }

    DrumInstrumentVariant find_variant(int pitch, DomHandleRange<Articulation> articulations, TremoloType trem_type) const;

    static void init_drumset();

    inline bool operator==(const Drumset &other) const {
        for (int pitch = 0; pitch < ::mu::engraving::drum_instruments; ++pitch) {
            if (drums_[pitch] == other.drums_[pitch]) {
                continue;
            }
            return false;
        }
        return percussion_panel_columns_ == other.percussion_panel_columns_;
    }

private:
    DrumInstrument drums_[::mu::engraving::drum_instruments];
    loia::usize percussion_panel_columns_ = 8;
};

extern Drumset *sm_drumset;
} // namespace mu::engraving

// --- src/engraving/dom/noteval.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
//---------------------------------------------------------
//   NoteVal
///    helper structure
///   \cond PLUGIN_API \private \endcond
//---------------------------------------------------------
struct NoteVal {
    int pitch = -1;
    int velocity_override = 0;
    int tpc1 = Tpc::TPC_INVALID;
    int tpc2 = Tpc::TPC_INVALID;
    int fret = ::mu::engraving::invalid_fret_index;
    int string = ::mu::engraving::invalid_string_index;
    NoteHeadGroup head_group = NoteHeadGroup::HEAD_NORMAL;

    inline NoteVal() {}

    inline NoteVal(int p) : pitch(p) {}

    inline bool operator==(const NoteVal &v) const noexcept {
        return pitch == v.pitch && velocity_override == v.velocity_override && tpc1 == v.tpc1 && tpc2 == v.tpc2 && fret == v.fret &&
               string == v.string && head_group == v.head_group;
    }

    inline int tpc(bool concert_pitch) const { return concert_pitch ? tpc1 : tpc2; }

    inline bool is_rest() const { return pitch == -1; }
};

using NoteValList = loia::Vec<NoteVal>;
} // namespace mu::engraving

// --- src/engraving/dom/durationtype.h ---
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

export namespace mu::engraving {

//---------------------------------------------------------
//   TDuration
//---------------------------------------------------------

struct TDuration {
    inline TDuration() : val_(DurationType::V_INVALID), dots_(0) {}

    TDuration(const Fraction &l, bool truncate = false, int max_dots = 4, DurationType max_type = DurationType::V_LONG);

    inline TDuration(DurationType t) : val_(t), dots_(0) {}

    inline TDuration(DurationTypeWithDots t) : val_(t.type), dots_(t.dots) {}

    inline DurationType type() const { return val_; }

    inline DurationTypeWithDots type_with_dots() const { return DurationTypeWithDots(val_, dots_); }

    inline bool is_valid() const { return val_ != DurationType::V_INVALID; }

    inline bool is_zero() const { return val_ == DurationType::V_ZERO; }

    inline bool is_measure() const { return val_ == DurationType::V_MEASURE; }

    void set_val(int tick);
    void set_type(DurationType t);

    Fraction ticks() const;

    bool operator==(const TDuration &t) const noexcept = default;

    inline bool operator==(const DurationType &t) const noexcept { return t == val_; }

    inline loia::StrongOrdering operator<=>(const TDuration &t) const noexcept {
        if (auto c = t.val_ <=> val_; c != 0) return c;
        return dots_ <=> t.dots_;
    }

    TDuration &operator-=(const TDuration &t);

    inline TDuration operator-(const TDuration &t) const { return TDuration(*this) -= t; }

    TDuration &operator+=(const TDuration &t);

    inline TDuration operator+(const TDuration &t) const { return TDuration(*this) += t; }

    NoteHeadType head_type() const;
    int hooks() const;
    bool has_stem() const;

    inline TDuration shift(int n_steps) const {
        TDuration d(type());
        d.shift_type(n_steps);
        return d;
    } // dots are not retained

    inline TDuration shift_retain_dots(int n_steps, bool step_dotted = false) const {
        TDuration d(type());
        d.set_dots(dots_);
        d.shift_type(n_steps, step_dotted);
        return d;
    }

    inline int dots() const { return dots_; }

    void set_dots(int v);
    Fraction fraction() const;
    static bool is_valid(Fraction f);

private:
    void shift_type(int n_steps, bool step_dotted = false);
    void truncate_to_fraction(const Fraction &l, int max_dots);
    bool set_dots_to_fit_fraction(const Fraction &l, int max_dots);

    DurationType val_ = DurationType::V_INVALID;
    int dots_ = 0;
};

loia::Vec<TDuration> to_duration_list(Fraction l, bool use_dots, int max_dots = 4, bool print_rest_remains = true);
loia::Vec<TDuration> to_rhythmic_duration_list(const Fraction &l, bool is_rest, Fraction rtick_start, const TimeSigFrac &nominal,
                                               Measure *msr, int max_dots, const Fraction &time_stretch = Fraction(1, 1));

bool force_rhythmic_split(bool is_rest, BeatType start_beat, BeatType end_beat, int beats_crossed, BeatType strongest_beat_crossed,
                          const TimeSigFrac &nominal);
bool force_rhythmic_split_simple(bool is_rest, BeatType start_beat, BeatType end_beat, int beats_crossed,
                                 BeatType strongest_beat_crossed);
bool force_rhythmic_split_compound(bool is_rest, BeatType start_beat, BeatType end_beat, int beats_crossed,
                                   BeatType strongest_beat_crossed);

void populate_rhythmic_list(loia::Vec<TDuration> *d_list, const Fraction &l, bool is_rest, const Fraction &rtick_start,
                            const TimeSigFrac &nominal, int max_dots);
void split_compound_beats_for_list(loia::Vec<TDuration> *d_list, const Fraction &l, bool is_rest, const Fraction &rtick_start,
                                   const TimeSigFrac &nominal, int max_dots);
} // namespace mu::engraving

// --- src/engraving/infrastructure/linkgrouppool.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

struct DomPoolStore;
struct EngravingObject;

struct LinkGroup {
    loia::SmallVec<DomId, 2> members;
    loia::u32 next_free = 0;
};

static_assert(loia::is_nothrow_move_constructible_v<LinkGroup>);
static_assert(loia::is_nothrow_move_assignable_v<LinkGroup>);
static_assert(loia::is_nothrow_destructible_v<LinkGroup>);

struct LinkGroupPool {
    explicit LinkGroupPool(const DomPoolStore *dom_pool = nullptr);
    ~LinkGroupPool() noexcept;
    LinkGroupPool(const LinkGroupPool &) = delete;
    LinkGroupPool &operator=(const LinkGroupPool &) = delete;

    // 1-based group id; 0 means unlinked.
    loia::u32 create_group(DomId first, DomId second);
    void add_member(loia::u32 group_id, DomId member);
    void remove_member(loia::u32 group_id, DomId member) noexcept;
    loia::u32 merge_groups(loia::u32 dst_group_id, loia::u32 src_group_id);

    loia::usize group_size(loia::u32 group_id) const noexcept;
    bool contains(loia::u32 group_id, DomId member) const noexcept;
    SmallLinkList members(loia::u32 group_id) const;
    EngravingObject *main_element(loia::u32 group_id) const;

    inline loia::u32 live_group_count() const noexcept { return live_group_count_; }

private:
    friend struct CheckpointAccess;
    loia::u32 allocate_group();
    void free_group(loia::u32 group_id) noexcept;
    EngravingObject *resolve(DomId id) const noexcept;

    const DomPoolStore *dom_pool_ = nullptr;
    loia::Vec<LinkGroup> groups_; // index 0 is unused sentinel (group_id == 0 is unlinked)
    loia::u32 free_head_ = 0;
    loia::u32 live_group_count_ = 0;
};

} // namespace mu::engraving

// --- src/engraving/dom/stafftype.h ---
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

export namespace mu::engraving {
struct Chord;
struct ChordRest;
struct MStyle;
struct Score;
struct Staff;

//---------------------------------------------------------
//   TablatureFont
//---------------------------------------------------------

inline constexpr int num_of_digitfrets = 100;       // the max fret number which can be rendered with numbers
inline constexpr int num_of_letterfrets = 17;       // the max fret number which can be rendered with letters
inline constexpr int num_of_bassstring_slashes = 5; // the max number of slashes supported for French bass strings notation
                                                    // (currently, only 3 slashes are used at most; another two are
                                                    // foreseen for future customizability)

// default values for 'grid'-like beaming to use with value symbols in stemless TAB
inline constexpr Spatium grid_beam_def_width = 0.25_sp; // all values in sp
inline constexpr Spatium grid_stem_def_height = 1.75_sp;
inline constexpr Spatium grid_stem_def_width = 0.125_sp;

struct TablatureFretFont {
    TablatureFretFont();

    loia::String family;                                                              // the family of the physical font to use
    loia::String display_name;                                                        // the name to display to the user
    double def_size = 9.0;                                                            // the default size of the font
    double def_y_offset = 0.0;                                                        // the default Y displacement
    char32_t x_char = U'X';                                                           // the char to use for 'x'
    loia::Array<loia::String, ::mu::engraving::num_of_bassstring_slashes> slash_char; // the char used to draw one or more '/' symbols
    loia::Array<loia::String, ::mu::engraving::num_of_digitfrets> display_digit;      // the string to draw for digit frets
    loia::Array<char32_t, ::mu::engraving::num_of_letterfrets> display_letter;        // the char to use for letter frets
};

enum class TabVal : char {
    VAL_LONGA = 0,
    VAL_BREVIS,
    VAL_SEMIBREVIS,
    VAL_MINIMA,
    VAL_SEMIMINIMA,
    VAL_FUSA,
    VAL_SEMIFUSA,
    VAL_32,
    VAL_64,
    VAL_128,
    VAL_256,
    VAL_512,
    VAL_1024,
    NUM_OF
};

enum class TablatureMinimStyle : char {
    NONE = 0, // do not draw half notes at all
    SHORTER,  // draw half notes with a shorter stem
    SLASHED   // draw half notes with stem with two slashes
};

enum class TablatureSymbolRepeat : char {
    NEVER = 0, // never repeat the same duration symbol
    SYSTEM,    // repeat at the beginning of a new system
    MEASURE,   // repeat at the beginning of a new measure
    ALWAYS     // always repeat
};

struct TablatureDurationFont {
    TablatureDurationFont();

    loia::String family;                                              // the family of the physical font to use
    loia::String display_name;                                        // the name to display to the user
    double def_size = 15.0;                                           // the default size of the font
    double def_y_offset = 0.0;                                        // the default Y displacement
    Spatium grid_beam_width = ::mu::engraving::grid_beam_def_width;   // the width of the 'grid'-style beam (in sp)
    Spatium grid_stem_height = ::mu::engraving::grid_stem_def_height; // the height of the 'grid'-style stem (in sp)
    Spatium grid_stem_width = ::mu::engraving::grid_stem_def_width;   // the width of the 'grid'-style stem (in sp)
    // the note value with no beaming in 'grid'-style beaming
    DurationType zero_beam_level = DurationType::V_QUARTER;
    char32_t display_dot = U'l';                 // the char to use to draw a dot
    char32_t display_value[int(TabVal::NUM_OF)]; // the char to use to draw a duration value
};

enum class ShowTiedFret : unsigned char {
    TIE_AND_FRET,
    TIE,
    NONE,
};

enum class ParenthesizeTiedFret : unsigned char {
    START_OF_SYSTEM,
    START_OF_MEASURE,
    NEVER,
};

//---------------------------------------------------------
//   StaffType
//---------------------------------------------------------

struct StaffType {
private:
    // The default color of a new staff type, set by initStaffTypes().
    static Color s_default_color;

public:
    StaffType();

    StaffType(StaffGroup sg, StaffTypes staff_type, int lines, int stp_off, double line_dist, bool gen_clef, bool show_bar_lines,
              bool stemless, bool gen_time_sig, bool gen_key_sig, bool show_ledger_liness, bool invisible, const Color &color);

    StaffType(StaffGroup sg, StaffTypes staff_type, int lines, int stp_off, double line_dist, bool gen_clef, bool show_bar_lines,
              bool stemless, bool gen_timesig, bool invisible, const Color &color, const loia::String &dur_font_name, double gen_dur,
              bool fret_font_use_text_style, const loia::String &fret_font_name, TablatureSymbolRepeat sym_repeat, bool lines_through,
              TablatureMinimStyle minim_style, bool on_lines, bool show_rests, bool stems_down, bool stem_through, bool upside_down,
              bool show_tab_fingering, bool use_numbers, bool show_back_tied);

    StaffType(const StaffType &) = default;
    StaffType &operator=(const StaffType &) = default;
    StaffType(StaffType &&) noexcept = default;
    StaffType &operator=(StaffType &&) noexcept = default;
    ~StaffType() = default;

    bool operator==(const StaffType &) const;

    const MStyle &style() const;

    inline const Score *score() const { return score_; }

    inline StaffGroup group() const { return group_; }

    inline void set_group(StaffGroup g) { group_ = g; }

    StaffTypes type() const;

    inline void set_type(StaffTypes type) { staff_type_ = type; }

    loia::String xml_name() const;

    inline const StaffLabel &staff_label() const { return staff_label_; }

    inline StaffLabel &staff_label() { return staff_label_; }

    inline const loia::String &long_name() const { return staff_label_.long_name(); }

    inline const loia::String &short_name() const { return staff_label_.short_name(); }

    inline void set_long_name(const loia::String &s) { staff_label_.set_long_name(s); }

    inline void set_short_name(const loia::String &s) { staff_label_.set_short_name(s); }

    inline void set_lines(int val) { lines_ = val; }

    inline int lines() const { return lines_; }

    int middle_line() const;
    int bottom_line() const;

    inline void set_step_offset(int v) { step_offset_ = v; }

    inline int step_offset() const { return step_offset_; }

    inline void set_line_distance(const Spatium &val) { line_distance_ = val; }

    inline Spatium line_distance() const { return line_distance_; }

    inline void set_gen_clef(bool val) { gen_clef_ = val; }

    inline bool gen_clef() const { return gen_clef_; }

    inline void set_show_barlines(bool val) { show_barlines_ = val; }

    inline bool show_barlines() const { return show_barlines_; }

    inline double user_mag() const { return user_mag_; }

    inline bool is_small() const { return small_; }

    inline bool invisible() const { return invisible_; }

    inline const Color &color() const { return color_; }

    inline void set_user_mag(double val) { user_mag_ = val; }

    inline void set_small(bool val) { small_ = val; }

    inline void set_invisible(bool val) { invisible_ = val; }

    inline void set_color(const Color &val) { color_ = val; }

    inline Spatium yoffset() const { return yoffset_; }

    inline void set_yoffset(Spatium val) { yoffset_ = val; }

    double spatium() const;

    inline void set_stemless(bool val) { stemless_ = val; }

    inline bool stemless() const { return stemless_; }

    inline bool gen_timesig() const { return gen_timesig_; }

    inline void set_gen_timesig(bool val) { gen_timesig_ = val; }

    // static function to deal with presets
    static const StaffType *get_default_preset(StaffGroup grp);
    static const StaffType *preset(StaffTypes idx);
    static const StaffType *preset_from_xml_name(const loia::String &xml_name);

    inline void set_gen_keysig(bool val) { gen_keysig_ = val; }

    inline bool gen_keysig() const { return gen_keysig_; }

    inline void set_show_ledger_lines(bool val) { show_ledger_lines_ = val; }

    inline bool show_ledger_lines() const { return show_ledger_lines_; }

    inline void set_note_head_scheme(NoteHeadScheme s) { note_head_scheme_ = s; }

    inline NoteHeadScheme note_head_scheme() const { return note_head_scheme_; }

    inline void set_instrument_label_visibility(InstrumentLabelVisibility v) { instrument_label_visibility_ = v; }

    inline InstrumentLabelVisibility instrument_label_visibility() const { return instrument_label_visibility_; }

    loia::String fret_string(int fret, int string, bool dead_note) const; // returns a string with the text for fret
    loia::String duration_string(DurationType type, int dots) const;

    // functions to cope with historic TAB's peculiarities, like upside-down, bass string notations
    int phys_string_to_visual(int strg) const;       // return the string in visual order from physical string
    int visual_string_to_phys(int line) const;       // return the string in physical order from visual string
    Spatium phys_string_to_y_offset(int strg) const; // return the string Y offset (in sp, chord-relative)
    loia::String tab_bass_string_prefix(int strg,
                                        bool *has_fret) const; // return a string with the prefix, if any, identifying a bass string
    int num_of_tab_ledger_lines(int string) const;

    // properties getters (some getters require updated metrics)
    double duration_box_h() const;
    double duration_box_y() const;

    inline const muse::draw::Font &duration_font() const { return duration_font_; }

    inline const TablatureDurationFont &tab_duration_font() const { return duration_fonts_[duration_font_idx_]; }

    inline const loia::String &duration_font_name() const { return duration_fonts_[duration_font_idx_].display_name; }

    inline double duration_font_size() const { return duration_font_size_; }

    inline double duration_font_user_y() const { return duration_font_user_y_; }

    double duration_font_y_offset() const;

    inline double duration_grid_y_offset() const { return duration_grid_y_offset_; }

    inline double fret_box_h() const { return fret_box_h_; }

    inline double dead_fret_box_h() const { return dead_fret_box_h_; }

    double fret_box_y() const;
    double dead_fret_box_y() const;

    // 2 methods to return the size of a box masking lines under a fret mark
    double fret_mask_h() const;
    double fret_mask_y() const;

    inline const muse::draw::Font &fret_font() const { return fret_font_; }

    inline const loia::String fret_font_name() const { return fret_font_info_.display_name; }

    inline double fret_font_size() const { return fret_font_size_; }

    inline double fret_font_user_y() const { return fret_font_user_y_; }

    double fret_font_y_offset() const;

    inline bool gen_durations() const { return gen_durations_; }

    inline bool lines_through() const { return lines_through_; }

    inline TablatureMinimStyle minim_style() const { return minim_style_; }

    inline TablatureSymbolRepeat sym_repeat() const { return sym_repeat_; }

    inline bool on_lines() const { return on_lines_; }

    inline bool show_rests() const { return show_rests_; }

    inline bool stems_down() const { return stems_down_; }

    inline bool stem_through() const { return stems_through_; }

    inline bool upside_down() const { return upside_down_; }

    inline bool show_tab_fingering() const { return show_tab_fingering_; }

    inline bool use_numbers() const { return use_numbers_; }

    inline bool show_back_tied() const { return show_back_tied_; }

    inline bool fret_use_text_style() const { return fret_use_text_style_; }

    inline TextStyleType fret_text_style() const { return fret_text_style_; }

    inline loia::usize fret_preset_idx() const { return fret_preset_idx_; }

    // properties setters (setting some props invalidates metrics)
    void set_duration_font_name(const loia::String &);
    void set_duration_font_size(double);

    inline void set_duration_font_user_y(double val) { duration_font_user_y_ = val; }

    void set_fret_font_size(double);

    inline void set_fret_font_user_y(double val) { fret_font_user_y_ = val; }

    inline void set_gen_durations(bool val) { gen_durations_ = val; }

    inline void set_lines_through(bool val) { lines_through_ = val; }

    inline void set_minim_style(TablatureMinimStyle val) { minim_style_ = val; }

    inline void set_symbol_repeat(TablatureSymbolRepeat val) { sym_repeat_ = val; }

    void set_on_lines(bool);

    inline void set_show_rests(bool val) { show_rests_ = val; }

    inline void set_stems_down(bool val) { stems_down_ = val; }

    inline void set_stems_through(bool val) { stems_through_ = val; }

    inline void set_upside_down(bool val) { upside_down_ = val; }

    inline void set_show_tab_fingering(bool val) { show_tab_fingering_ = val; }

    void set_use_numbers(bool val);

    inline void set_show_back_tied(bool val) { show_back_tied_ = val; }

    void set_score(Score *score);

    inline void set_fret_use_text_style(bool val) { fret_use_text_style_ = val; }

    void set_fret_text_style(const TextStyleType &val);
    void set_fret_preset_idx(loia::usize idx);
    void set_fret_preset(const loia::String &str);
    void set_jianpu_text_style(const TextStyleType &val);
    void set_jianpu_font_size(double val);

    inline TextStyleType jianpu_text_style() const { return jianpu_text_style_; }

    inline const muse::draw::Font &jianpu_font() const { return jianpu_font_; }

    inline double jianpu_font_size() const { return jianpu_font_size_; }

    inline double jianpu_box_h() const { return jianpu_box_h_; }

    inline bool is_tab_staff() const { return group_ == StaffGroup::TAB; }

    inline bool is_jianpu_staff() const { return group_ == StaffGroup::JIANPU; }

    inline bool is_drum_staff() const { return group_ == StaffGroup::PERCUSSION; }

    bool is_simple_tab_staff() const;
    bool is_common_tab_staff() const;
    bool is_hidden_element_on_tab(Sid common_tab_style, Sid simple_tab_style) const;

    void style_changed();

    // static functions for font config files
    static loia::Vec<loia::String> tab_font_names(bool b_duration);
    static bool tab_font_data(bool b_duration, loia::usize n_idx, double &p_size, double &p_y_off);

    static void init_staff_types(const Color &default_color);

    static inline const loia::Vec<StaffType> &presets() { return presets_; }

private:

    Score *score_ = nullptr;

    double default_spatium() const;
    void set_duration_metrics();
    void set_fret_metrics();
    void set_jianpu_metrics();

    static void init_tab_fonts();

    StaffGroup group_ = StaffGroup::STANDARD;

    StaffTypes staff_type_ = StaffTypes::STANDARD;

    StaffLabel staff_label_;

    double user_mag_ = 1.0; // allowed 0.1 - 10.0
    Spatium yoffset_;
    bool small_ = false;
    bool invisible_ = false;
    Color color_;

    int lines_ = 5;
    int step_offset_ = 0;
    Spatium line_distance_ = 1_sp;

    bool show_barlines_ = true;
    bool show_ledger_lines_ = true;
    bool stemless_ = false; // do not show stems

    bool gen_clef_ = true;    // create clef at beginning of system
    bool gen_timesig_ = true; // whether time signature is shown or not
    bool gen_keysig_ = true;  // create key signature at beginning of system

    // Standard: configurable properties
    NoteHeadScheme note_head_scheme_ = NoteHeadScheme::HEAD_NORMAL;
    InstrumentLabelVisibility instrument_label_visibility_ = InstrumentLabelVisibility::AUTO;

    // TAB: configurable propertiesm
    double duration_font_size_ = 15.0;  // the size (in points) for the duration symbol font
    double duration_font_user_y_ = 0.0; // the vertical offset (spatium units) for the duration symb. font
    // user configurable
    double fret_font_size_ = 10.0;  // the size (in points) for the fret marks font
    double fret_font_user_y_ = 0.0; // additional vert. offset of fret marks with respect to
    // the string line (spatium unit); user configurable
    bool gen_durations_ = false;                                  // whether duration symbols are drawn or not
    bool lines_through_ = false;                                  // whether lines for strings and stems may pass through fret marks or not
    TablatureMinimStyle minim_style_ = TablatureMinimStyle::NONE; // how to draw minim stems (stem-and-beam durations only)
    TablatureSymbolRepeat sym_repeat_ = TablatureSymbolRepeat::NEVER; // if and when to repeat the same duration symbol
    bool on_lines_ = true;                                            // whether fret marks are drawn on the string lines or between them
    bool show_rests_ = false;                                         // whether to draw rests or not
    bool stems_down_ = true;                                          // stems are drawn downward (stem-and-beam durations only)
    bool stems_through_ = true;       // stems are drawn through the staff rather than beside it (stem-and-beam durations only)
    bool upside_down_ = false;        // whether lines are drawn with highest string at top (false) or at bottom (true)
    bool show_tab_fingering_ = false; // Allow fingering in tablature staff (true) or not (false)
    bool use_numbers_ = true;         // true: use numbers ('0' - ...) for frets | false: use letters ('a' - ...)
    bool show_back_tied_ = true;      // whether back-tied notes are shown or not

    // TAB: internally managed variables
    // Note: values in RASTER UNITS are independent from score scaling and
    //    must be multiplied by magS() to be used in contexts using sp units
    double duration_box_h_ = 0.0;
    double duration_box_y_ = 0.0;       // the height and the y rect.coord. (relative to staff top line)
                                        // of a box bounding all duration symbols (raster units) internally computed:
                                        // depends upon _onString and the metrics of the duration font
    muse::draw::Font duration_font_;    // font used to draw dur. symbols; cached for efficiency
    loia::usize duration_font_idx_ = 0; // the index of current dur. font in dur. font array
    double duration_y_offset_ = 0.0;    // the vertical offset to draw duration symbols with respect to the
    // string lines (raster units); internally computed: depends upon _onString and duration font
    double duration_grid_y_offset_ = 0.0; // the vertical offset to draw the bottom of duration grid with respect to the
    // string lines (raster units); internally computed: depends upon _onstring and duration font
    double fret_box_h_ = 0.0;
    double fret_box_y_ = 0.0; // the height and the y rect.coord. (relative to staff line)
    double dead_fret_box_h_ = 0.0;
    double dead_fret_box_y_ = 0.0;
    // of a box bounding all fret characters (raster units) internally computed:
    // depends upon _onString, _useNumbers and the metrics of the fret font
    bool fret_use_text_style_ = false;
    TextStyleType fret_text_style_ = TextStyleType::TAB_FRET_NUMBER;

    // JIANPU: font and digit box height, derived from the text style once a score supplies the style.
    TextStyleType jianpu_text_style_ = TextStyleType::JIANPU_NUMBER;
    muse::draw::Font jianpu_font_;
    double jianpu_font_size_ = 9.0; // points
    double jianpu_box_h_ = 0.0;     // raster units
    muse::draw::Font fret_font_;    // font used to draw fret marks; cached for efficiency
    TablatureFretFont fret_font_info_;
    loia::usize fret_preset_idx_ = 0; // the index of current fret font in fret font array
    double fret_y_offset_ = 0.0;      // the vertical offset to draw fret marks with respect to the string lines;
    double dead_fret_y_offset_ = 0.0;
    // (raster units); internally computed: depends upon _onString, _useNumbers
    // and the metrics of the fret font

    // the array of configured fonts
    static loia::Vec<TablatureFretFont> fret_fonts_;
    static loia::Vec<TablatureDurationFont> duration_fonts_;
    static loia::Vec<StaffType> presets_;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/mscreader.h ---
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

export namespace mu::engraving {
struct MscReader {

    struct Params {
        muse::io::IODevice *device = nullptr;
        loia::String file_path;
        loia::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
    };

    MscReader() = default;
    MscReader(const Params &params);
    ~MscReader();

    void set_params(const Params &params);
    const Params &params() const;

    EngravingResult<void> open();
    void close();
    bool is_opened() const;
    bool is_container() const;
    bool has_error() const;

    loia::Vec<loia::u8> read_style_file() const;
    loia::Vec<loia::u8> read_score_file() const;

    loia::Vec<loia::String> excerpt_file_names() const;
    loia::Vec<loia::u8> read_excerpt_style_file(const loia::String &excerpt_file_name) const;
    loia::Vec<loia::u8> read_excerpt_file(const loia::String &excerpt_file_name) const;

    loia::Vec<loia::u8> read_chord_list_file() const;

    loia::Vec<loia::String> image_file_names() const;
    loia::Vec<loia::u8> read_image_file(const loia::String &file_name) const;

    loia::Vec<loia::u8> read_automation_json_file() const;

private:

    struct ZipFileReader {
        ~ZipFileReader();
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        bool has_error() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        muse::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<muse::io::Buffer>> owned_device_;
        muse::ZipReader *zip_ = nullptr;
    };

    struct DirReader {
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        loia::String root_path_;
    };

    struct XmlFileReader {
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool is_container() const;
        loia::Vec<loia::String> file_list() const;
        bool file_exists(const loia::String &file_name) const;
        loia::Vec<loia::u8> file_data(const loia::String &file_name) const;
    private:
        muse::io::IODevice *device_ = nullptr;
        loia::Optional<loia::Box<muse::io::Buffer>> owned_device_;
    };

    struct Reader {
        template <typename T, typename... Args>
        explicit Reader(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, loia::forward<Args>(args)...) {}

        inline EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path) {
            return loia::visit([&](auto &backend) -> EngravingResult<void> { return backend.open(device, file_path); }, implementation);
        }

        inline void close() {
            return loia::visit([&](auto &backend) -> void { return backend.close(); }, implementation);
        }

        inline bool is_opened() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_opened(); }, implementation);
        }

        inline bool is_container() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_container(); }, implementation);
        }

        inline loia::Vec<loia::String> file_list() const {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::String> { return backend.file_list(); }, implementation);
        }

        inline bool file_exists(const loia::String &file_name) const {
            return loia::visit([&](auto &backend) -> bool { return backend.file_exists(file_name); }, implementation);
        }

        inline loia::Vec<loia::u8> file_data(const loia::String &file_name) const {
            return loia::visit([&](auto &backend) -> loia::Vec<loia::u8> { return backend.file_data(file_name); }, implementation);
        }

        loia::Variant<ZipFileReader, DirReader, XmlFileReader> implementation;
    };

    Reader *reader() const;
    bool file_exists(const loia::String &file_name) const;
    loia::Vec<loia::u8> file_data(const loia::String &file_name) const;

    loia::String main_file_name() const;

    Params params_;
    mutable Reader *reader_ = nullptr;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/mscwriter.h ---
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

export namespace mu::engraving {
struct MscWriter {

    struct Params {
        muse::io::IODevice *device = nullptr;
        loia::String file_path;
        loia::String main_file_name;
        MscIoMode mode = MscIoMode::ZIP;
        bool compress = true;
    };

    MscWriter() = default;
    MscWriter(const Params &params);
    ~MscWriter();

    void set_params(const Params &params);
    const Params &params() const;

    EngravingResult<void> open();
    void close();
    bool is_opened() const;
    bool has_error() const noexcept;
    void set_error() noexcept;

    void write_style_file(loia::Span<const loia::u8> data);
    void write_score_file(loia::Span<const loia::u8> data);
    void add_excerpt_style_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data);
    void add_excerpt_file(const loia::String &excerpt_file_name, loia::Span<const loia::u8> data);
    void write_chord_list_file(loia::Span<const loia::u8> data);
    void add_image_file(const loia::String &file_name, loia::Span<const loia::u8> data);
    void write_automation_json_file(loia::Span<const loia::u8> data);

private:

    struct ZipFileWriter {
        inline explicit ZipFileWriter(bool compress) : compress_(compress) {}

        ~ZipFileWriter();
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    private:
        muse::io::IODevice *device_ = nullptr;
        muse::ZipWriter *zip_ = nullptr;
        bool compress_;
    };

    struct DirWriter {
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        loia::String root_path_;
        bool has_error_ = false;
    };

    struct XmlFileWriter {
        ~XmlFileWriter();
        EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path);
        void close();
        bool is_opened() const;
        bool has_error() const;
        bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);
    private:
        muse::io::IODevice *device_ = nullptr;
        muse::TextStream *stream_ = nullptr;
    };

    struct Meta {
        loia::Vec<loia::String> files;
        bool is_written = false;

        bool contains(const loia::String &file) const;
        void add_file(const loia::String &file);
    };

    struct Writer {
        template <typename T, typename... Args>
        explicit Writer(loia::InPlaceTypeT<T> type, Args &&...args) : implementation(type, loia::forward<Args>(args)...) {}

        inline EngravingResult<void> open(muse::io::IODevice *device, loia::StrView file_path) {
            return loia::visit([&](auto &backend) -> EngravingResult<void> { return backend.open(device, file_path); }, implementation);
        }

        inline void close() {
            return loia::visit([&](auto &backend) -> void { return backend.close(); }, implementation);
        }

        inline bool is_opened() const {
            return loia::visit([&](auto &backend) -> bool { return backend.is_opened(); }, implementation);
        }

        inline bool has_error() const {
            return loia::visit([&](auto &backend) -> bool { return backend.has_error(); }, implementation);
        }

        inline bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data) {
            return loia::visit([&](auto &backend) -> bool { return backend.add_file_data(file_name, data); }, implementation);
        }

        loia::Variant<ZipFileWriter, DirWriter, XmlFileWriter> implementation;
    };

    Writer *writer() const;

    bool add_file_data(const loia::String &file_name, loia::Span<const loia::u8> data);

    void write_meta();
    void write_container(const loia::Vec<loia::String> &paths);

    loia::String main_file_name() const;

    Params params_;
    mutable Writer *writer_ = nullptr;
    Meta meta_;
    bool had_error_ = false;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/skyline.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

export namespace mu::engraving {
struct Segment;

//---------------------------------------------------------
//   SkylineLine
//---------------------------------------------------------

struct SkylineLine {
    inline SkylineLine(bool n) : is_north_(n) {}

    void add(const ShapeElement &r);

    inline void add(const RectF &r, EngravingItem *item) { add(ShapeElement(r, item)); }

    inline void add(const RectF &r, const EngravingItem *item, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, item, type, ignore_for_layout, visible));
    }

    void add(const Shape &s);

    template <typename Predicate>
    inline bool remove_if(Predicate p) {
        return shape_.remove_if(p);
    }

    SkylineLine get_filtered_copy(loia::FnRef<bool(const ShapeElement &)> filter_out) const;

    void clear();
    // TODO: avoid passing down minHorizontalClearance (in future it must be done
    // item-by-item similar to what we do for horizontal spacing)
    double min_distance(const SkylineLine &, double min_horizontal_clearance = 0.0) const;
    double min_distance_to_shape_above(const Shape &, double min_horizontal_clearance = 0.0) const;
    double min_distance_to_shape_below(const Shape &, double min_horizontal_clearance = 0.0) const;
    double vertical_clearance_above(const Shape &shape_above) const;
    double vertical_clearance_below(const Shape &shape_below) const;
    double max() const;
    bool valid() const;

    SkylineLine &translate_y(double y);

    double top(double start_x = -loia::max_value<double>(), double end_x = loia::max_value<double>());
    double bottom(double start_x = -loia::max_value<double>(), double end_x = loia::max_value<double>());

    inline bool is_north() const { return is_north_; }

    inline const loia::Vec<ShapeElement> &elements() const { return shape_.elements(); }

    inline loia::Vec<ShapeElement> &elements() { return shape_.elements(); }

private:
    double staff_lines_top_at_x(double x) const;
    double staff_lines_bottom_at_x(double x) const;

private:
    const bool is_north_;
    Shape shape_;

    struct StaffLineEdge {
        double top = 0.0;
        double bottom = 0.0;

        inline StaffLineEdge(double t, double b) : top(t), bottom(b) {}
    };

    loia::BTreeMap<double, StaffLineEdge> staff_line_edges_;

    inline bool has_valid_staff_line_edges() const { return !staff_line_edges_.empty(); }
};

//---------------------------------------------------------
//   Skyline
//---------------------------------------------------------

struct Skyline {
private:
    SkylineLine north_value;
    SkylineLine south_value;

public:
    inline Skyline() : north_value(true), south_value(false) {}

    void clear();
    void add(const Shape &s);
    void add(const ShapeElement &r);

    inline void add(const RectF &r, EngravingItem *item) { add(ShapeElement(r, item)); }

    inline void add(const RectF &r, const EngravingItem *item, ElementType type, bool ignore_for_layout = false, bool visible = true) {
        add(ShapeElement(r, item, type, ignore_for_layout, visible));
    }

    // TODO: avoid passing down minHorizontalClearance (in future it must be done
    // item-by-item similar to what we do for horizontal spacing)
    double min_distance(const Skyline &, double min_horizontal_clearance = 0.0) const;

    inline SkylineLine &north() { return north_value; }

    inline SkylineLine &south() { return south_value; }

    inline const SkylineLine &north() const { return north_value; }

    inline const SkylineLine &south() const { return south_value; }
};
} // namespace mu::engraving

// --- src/engraving/internal/engravingfont.h ---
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

export namespace mu::engraving {
struct Shape;
struct EngravingFontsProvider;
struct EngravingFont;
using EngravingFontPtr = EngravingFont *;

struct EngravingFont {

    EngravingFont(muse::draw::FontProvider &font_provider, const EngravingFontsProvider &engraving_fonts, loia::StrView name,
                  loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    EngravingFont(const EngravingFont &other);

    const loia::String &name() const;
    const loia::String &family() const;

    loia::HashMap<Sid, PropertyValue> engraving_defaults() const;
    double text_enclosure_thickness();

    char32_t sym_code(SymId id) const;
    SymId from_code(char32_t code) const;
    loia::String to_string(SymId id) const;

    bool is_valid(SymId id) const;

    RectF bbox(SymId id, double mag) const;
    RectF bbox(SymId id, const SizeF &) const;
    RectF bbox(const SymIdList &s, double mag) const;
    RectF bbox(const SymIdList &s, const SizeF &mag) const;
    Shape shape(const SymIdList &s, double mag) const;
    Shape shape(const SymIdList &s, const SizeF &mag) const;
    Shape shape_with_cutouts(SymId id, double mag);
    Shape shape_with_cutouts(SymId id, const SizeF &mag);

    double width(SymId id, double mag) const;
    double width(const SymIdList &, double mag) const;
    double height(SymId id, double mag) const;
    double advance(SymId id, double mag) const;

    PointF smufl_anchor(SymId sym_id, SmuflAnchorId anchor_id, double mag) const;

    // Draw
    void draw(SymId id, muse::draw::Painter *p, double mag, const PointF &pos, const double angle = 0) const;
    void draw(SymId id, muse::draw::Painter *p, const SizeF &mag, const PointF &pos, const double angle = 0) const;

    void draw(const SymIdList &ids, muse::draw::Painter *p, double mag, const PointF &pos, const double angle = 0) const;
    void draw(const SymIdList &ids, muse::draw::Painter *p, const SizeF &mag, const PointF &pos, const double angle = 0) const;

    void ensure_load();

private:

    friend struct SymbolFonts;

    struct Sym {
        char32_t code;
        RectF bbox;
        Shape shape_with_cutouts;
        double advance = 0.0;

        loia::FlatMap<SmuflAnchorId, PointF> smufl_anchors;
        SymIdList sub_symbol_ids;

        inline bool is_valid() const { return code != 0 && bbox.is_valid(); }

        inline bool is_compound() const { return !sub_symbol_ids.empty(); }
    };

    struct Metadata;
    void load_glyphs_with_anchors(const Metadata &metadata);
    void load_composed_glyphs();
    void load_stylistic_alternates(const Metadata &metadata);
    void load_engraving_defaults(const Metadata &metadata);
    void compute_metrics(Sym &sym, const Smufl::Code &code);

    void construct_shape_with_cutouts(Shape &shape, SymId id);

    Sym &sym(SymId id);
    const Sym &sym(SymId id) const;

    bool use_fallback_font(SymId id) const;

    inline muse::draw::FontProvider *font_provider() const { return font_provider_; }

    inline const EngravingFontsProvider *engraving_fonts() const { return engraving_fonts_; }

    muse::draw::FontProvider *font_provider_ = nullptr;
    const EngravingFontsProvider *engraving_fonts_ = nullptr;
    bool loaded_ = false;
    loia::Vec<Sym> symbols_;
    mutable muse::draw::Font font_;

    loia::String name_;
    loia::String family_;
    loia::String font_path_;
    loia::String metadata_path_;

    loia::HashMap<Sid, PropertyValue> engraving_defaults_;
    double text_enclosure_thickness_ = 0;
};
} // namespace mu::engraving

// --- src/engraving/style/defaultstyle.h ---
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

export namespace mu::engraving {
struct DefaultStyle {
    static DefaultStyle *instance();

    void init(loia::StrView default_style_file_path, loia::StrView part_style_file_path, const SizeF &default_page_size);

    static const MStyle &base_style();

    static const MStyle &default_style();
    static const MStyle *default_style_for_parts();

    static const MStyle &resolve_style_defaults(const int defaults_version);

private:
    DefaultStyle() = default;

    static bool do_load_style(MStyle *style, loia::StrView file_path);

    struct LegacyStyleCache {
        loia::Optional<loia::Box<MStyle>> style;
        bool attempted = false;
    };

    MStyle base_style_;    // builtin initial style
    MStyle default_style_; // builtin modified by preferences
    loia::Optional<loia::Box<MStyle>> default_style_for_parts_;
    LegacyStyleCache legacy_v450_;
    LegacyStyleCache legacy_v302_;
    LegacyStyleCache legacy_v3_;
    LegacyStyleCache legacy_v2_;
    LegacyStyleCache legacy_v1_;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/dompoolstore.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {

struct BSymbol;
struct Box;
struct DurationElement;
struct EngravingItem;
struct EngravingObject;
struct MasterScore;
struct Score;
struct SlurTie;

template <typename T, ElementType Tag, loia::usize ChunkSize, bool IsLeaf>
struct DomPoolEntry {
    using Type = T;
    static constexpr bool is_pooled = true;
    static constexpr bool is_leaf = IsLeaf;
    static constexpr ElementType type = Tag;
    static constexpr loia::usize chunk_size = ChunkSize;
};

template <typename T>
struct DomPoolTypeTag {};

template <typename Entry>
struct DomPoolEntryKey {
    static Entry entry_for(DomPoolTypeTag<typename Entry::Type>) noexcept;
};

template <typename... Entries>
struct DomPoolRegistry : DomPoolEntryKey<Entries>... {
    using DomPoolEntryKey<Entries>::entry_for...;

    static constexpr loia::usize size = sizeof...(Entries);
};

// Authoritative table of all concrete non-Score EngravingObject subclasses, in pool construction order.
// Each elaborated `struct T` also declares T, so handles to any pooled type resolve in TUs that never
// include that type's header.
// clang-format off
using PooledDomTypes = DomPoolRegistry<
    DomPoolEntry<struct BracketItem, ElementType::BRACKET_ITEM, 16, true>,
    DomPoolEntry<struct Part, ElementType::PART, 16, false>,
    DomPoolEntry<struct SharedPart, ElementType::SHARED_PART, 8, true>,
    DomPoolEntry<struct Staff, ElementType::STAFF, 16, true>,
    DomPoolEntry<struct Text, ElementType::TEXT, 16, true>,
    DomPoolEntry<struct LayoutBreak, ElementType::LAYOUT_BREAK, 16, true>,
    DomPoolEntry<struct MeasureNumber, ElementType::MEASURE_NUMBER, 16, true>,
    DomPoolEntry<struct MMRestRange, ElementType::MMREST_RANGE, 16, true>,
    DomPoolEntry<struct InstrumentName, ElementType::INSTRUMENT_NAME, 16, true>,
    DomPoolEntry<struct BarLine, ElementType::BAR_LINE, 64, true>,
    DomPoolEntry<struct SystemDivider, ElementType::SYSTEM_DIVIDER, 16, true>,
    DomPoolEntry<struct Slur, ElementType::SLUR, 64, false>,
    DomPoolEntry<struct Tie, ElementType::TIE, 64, false>,
    DomPoolEntry<struct LaissezVib, ElementType::LAISSEZ_VIB, 8, true>,
    DomPoolEntry<struct PartialTie, ElementType::PARTIAL_TIE, 8, true>,
    DomPoolEntry<struct Arpeggio, ElementType::ARPEGGIO, 16, false>,
    DomPoolEntry<struct ChordBracket, ElementType::CHORD_BRACKET, 8, true>,
    DomPoolEntry<struct Accidental, ElementType::ACCIDENTAL, 64, true>,
    DomPoolEntry<struct Note, ElementType::NOTE, 64, true>,
    DomPoolEntry<struct Clef, ElementType::CLEF, 64, true>,
    DomPoolEntry<struct KeySig, ElementType::KEYSIG, 16, true>,
    DomPoolEntry<struct Ambitus, ElementType::AMBITUS, 8, true>,
    DomPoolEntry<struct TimeSig, ElementType::TIMESIG, 16, true>,
    DomPoolEntry<struct Rest, ElementType::REST, 64, false>,
    DomPoolEntry<struct MMRest, ElementType::MMREST, 16, true>,
    DomPoolEntry<struct DeadSlapped, ElementType::DEAD_SLAPPED, 8, true>,
    DomPoolEntry<struct Symbol, ElementType::SYMBOL, 8, false>,
    DomPoolEntry<struct Breath, ElementType::BREATH, 16, true>,
    DomPoolEntry<struct MeasureRepeat, ElementType::MEASURE_REPEAT, 16, true>,
    DomPoolEntry<struct Articulation, ElementType::ARTICULATION, 64, false>,
    DomPoolEntry<struct Ornament, ElementType::ORNAMENT, 16, true>,
    DomPoolEntry<struct Fermata, ElementType::FERMATA, 16, true>,
    DomPoolEntry<struct ChordLine, ElementType::CHORDLINE, 16, true>,
    DomPoolEntry<struct Dynamic, ElementType::DYNAMIC, 64, true>,
    DomPoolEntry<struct Expression, ElementType::EXPRESSION, 16, true>,
    DomPoolEntry<struct Beam, ElementType::BEAM, 16, true>,
    DomPoolEntry<struct Lyrics, ElementType::LYRICS, 64, true>,
    DomPoolEntry<struct FiguredBass, ElementType::FIGURED_BASS, 16, true>,
    DomPoolEntry<struct FiguredBassItem, ElementType::FIGURED_BASS_ITEM, 16, true>,
    DomPoolEntry<struct Marker, ElementType::MARKER, 8, true>,
    DomPoolEntry<struct Jump, ElementType::JUMP, 8, true>,
    DomPoolEntry<struct Fingering, ElementType::FINGERING, 64, true>,
    DomPoolEntry<struct Tuplet, ElementType::TUPLET, 16, true>,
    DomPoolEntry<struct TempoText, ElementType::TEMPO_TEXT, 16, true>,
    DomPoolEntry<struct StaffText, ElementType::STAFF_TEXT, 64, true>,
    DomPoolEntry<struct SystemText, ElementType::SYSTEM_TEXT, 16, false>,
    DomPoolEntry<struct StaveSharingLabel, ElementType::STAVE_SHARING_LABEL, 8, true>,
    DomPoolEntry<struct SoundFlag, ElementType::SOUND_FLAG, 8, true>,
    DomPoolEntry<struct PlayCountText, ElementType::PLAY_COUNT_TEXT, 8, true>,
    DomPoolEntry<struct PlayTechAnnotation, ElementType::PLAYTECH_ANNOTATION, 8, true>,
    DomPoolEntry<struct Capo, ElementType::CAPO, 8, true>,
    DomPoolEntry<struct StringTunings, ElementType::STRING_TUNINGS, 8, true>,
    DomPoolEntry<struct TripletFeel, ElementType::TRIPLET_FEEL, 8, true>,
    DomPoolEntry<struct RehearsalMark, ElementType::REHEARSAL_MARK, 16, true>,
    DomPoolEntry<struct InstrumentChange, ElementType::INSTRUMENT_CHANGE, 8, true>,
    DomPoolEntry<struct StaffTypeChange, ElementType::STAFFTYPE_CHANGE, 8, true>,
    DomPoolEntry<struct FretDiagram, ElementType::FRET_DIAGRAM, 16, true>,
    DomPoolEntry<struct Harmony, ElementType::HARMONY, 64, true>,
    DomPoolEntry<struct HarpPedalDiagram, ElementType::HARP_DIAGRAM, 8, true>,
    DomPoolEntry<struct Bend, ElementType::BEND, 8, true>,
    DomPoolEntry<struct TremoloBar, ElementType::TREMOLOBAR, 8, true>,
    DomPoolEntry<struct Volta, ElementType::VOLTA, 16, true>,
    DomPoolEntry<struct Hairpin, ElementType::HAIRPIN, 64, true>,
    DomPoolEntry<struct Ottava, ElementType::OTTAVA, 16, true>,
    DomPoolEntry<struct Trill, ElementType::TRILL, 16, true>,
    DomPoolEntry<struct LetRing, ElementType::LET_RING, 8, true>,
    DomPoolEntry<struct GradualTempoChange, ElementType::GRADUAL_TEMPO_CHANGE, 8, true>,
    DomPoolEntry<struct Vibrato, ElementType::VIBRATO, 8, true>,
    DomPoolEntry<struct PalmMute, ElementType::PALM_MUTE, 8, true>,
    DomPoolEntry<struct WhammyBar, ElementType::WHAMMY_BAR, 8, true>,
    DomPoolEntry<struct Rasgueado, ElementType::RASGUEADO, 8, true>,
    DomPoolEntry<struct HarmonicMark, ElementType::HARMONIC_MARK, 8, true>,
    DomPoolEntry<struct PickScrape, ElementType::PICK_SCRAPE, 8, true>,
    DomPoolEntry<struct TextLine, ElementType::TEXTLINE, 16, true>,
    DomPoolEntry<struct Pedal, ElementType::PEDAL, 16, true>,
    DomPoolEntry<struct LyricsLine, ElementType::LYRICSLINE, 8, false>,
    DomPoolEntry<struct PartialLyricsLine, ElementType::PARTIAL_LYRICSLINE, 8, true>,
    DomPoolEntry<struct Glissando, ElementType::GLISSANDO, 16, true>,
    DomPoolEntry<struct NoteLine, ElementType::NOTELINE, 8, true>,
    DomPoolEntry<struct Spacer, ElementType::SPACER, 16, true>,
    DomPoolEntry<struct StaffState, ElementType::STAFF_STATE, 8, true>,
    DomPoolEntry<struct NoteHead, ElementType::NOTEHEAD, 8, true>,
    DomPoolEntry<struct Image, ElementType::IMAGE, 8, true>,
    DomPoolEntry<struct Measure, ElementType::MEASURE, 64, true>,
    DomPoolEntry<struct FSymbol, ElementType::FSYMBOL, 8, true>,
    DomPoolEntry<struct Page, ElementType::PAGE, 16, true>,
    DomPoolEntry<struct Segment, ElementType::SEGMENT, 64, true>,
    DomPoolEntry<struct System, ElementType::SYSTEM, 16, true>,
    DomPoolEntry<struct Chord, ElementType::CHORD, 64, true>,
    DomPoolEntry<struct HBox, ElementType::HBOX, 8, true>,
    DomPoolEntry<struct VBox, ElementType::VBOX, 8, false>,
    DomPoolEntry<struct TBox, ElementType::TBOX, 8, true>,
    DomPoolEntry<struct FBox, ElementType::FBOX, 8, true>,
    DomPoolEntry<struct BagpipeEmbellishment, ElementType::BAGPIPE_EMBELLISHMENT, 8, true>,
    DomPoolEntry<struct Sticking, ElementType::STICKING, 16, true>,
    DomPoolEntry<struct GuitarBend, ElementType::GUITAR_BEND, 8, true>,
    DomPoolEntry<struct TremoloTwoChord, ElementType::TREMOLO_TWOCHORD, 16, true>,
    DomPoolEntry<struct TremoloSingleChord, ElementType::TREMOLO_SINGLECHORD, 16, true>,
    DomPoolEntry<struct TimeTickAnchor, ElementType::TIME_TICK_ANCHOR, 16, true>,
    DomPoolEntry<struct Parenthesis, ElementType::PARENTHESIS, 16, true>,
    DomPoolEntry<struct HammerOnPullOff, ElementType::HAMMER_ON_PULL_OFF, 8, true>,
    DomPoolEntry<struct Tapping, ElementType::TAPPING, 8, true>,
    DomPoolEntry<struct TappingText, ElementType::TAPPING_TEXT, 8, true>,
    DomPoolEntry<struct RootItem, ElementType::ROOT_ITEM, 8, true>,
    DomPoolEntry<struct DummyParent, ElementType::DUMMY, 8, true>
>;
// clang-format on

template <typename T>
struct DomPoolTypeTraits {
    static constexpr bool is_pooled = false;
    static constexpr bool is_leaf = false;
    static constexpr ElementType type = ElementType::INVALID;
    static constexpr loia::usize chunk_size = 0;
};

template <typename T>
    requires requires { PooledDomTypes::entry_for(DomPoolTypeTag<T>{}); }
struct DomPoolTypeTraits<T> : decltype(PooledDomTypes::entry_for(DomPoolTypeTag<T>{})){};

struct DomPoolStore;

struct DomPoolSnapshot {
    struct Data;

    DomPoolSnapshot() noexcept;
    explicit DomPoolSnapshot(loia::Box<Data> data) noexcept;
    DomPoolSnapshot(DomPoolSnapshot &&) noexcept;
    DomPoolSnapshot &operator=(DomPoolSnapshot &&) noexcept;
    ~DomPoolSnapshot() noexcept;

    DomPoolSnapshot(const DomPoolSnapshot &) = delete;
    DomPoolSnapshot &operator=(const DomPoolSnapshot &) = delete;

    inline explicit operator bool() const noexcept { return data_.has_value(); }

private:
    friend struct DomPoolStore;
    loia::Optional<loia::Box<Data>> data_;
};

struct DomPoolStore {
    struct Pools;

    explicit DomPoolStore(DomPoolKind kind = DomPoolKind::AuthoredPool);
    ~DomPoolStore() noexcept;
    DomPoolStore(const DomPoolStore &) = delete;
    DomPoolStore &operator=(const DomPoolStore &) = delete;

    inline DomPoolKind pool_kind() const noexcept { return pool_kind_; }

    inline bool is_layout_pool() const noexcept { return pool_kind_ == DomPoolKind::LayoutPool; }

    template <typename T, typename ConstructFn>
    T *alloc_with(ConstructFn &&construct_fn);

    template <typename T, typename... Args>
    T *alloc(Args &&...args);

    template <typename T>
    void destroy(T *ptr, loia::u32 slot_index) noexcept;

    template <typename T>
    T *get(DomHandle<T> h) const noexcept {
        if (h.is_null() || h.id.is_layout_pool() != is_layout_pool()) [[unlikely]]
            return nullptr;
        return get_unchecked(h);
    }

    // Caller must guarantee !h.is_null() && h.id.is_layout_pool() == is_layout_pool().
    template <typename T>
    T *get_unchecked(DomHandle<T> h) const noexcept;

    EngravingObject *get_object(DomId id) const noexcept;
    EngravingObject *get_object_unchecked(DomId id) const noexcept;
    loia::u64 total_live() const noexcept;
    void release_all_empty_chunks() noexcept;

    DomPoolSnapshot capture_snapshot() const;
    void restore_snapshot(DomPoolSnapshot &&snap);

    template <typename T, typename Fn>
    void for_each_live(Fn &&fn);

    template <typename T, typename Fn>
    void for_each_live(Fn &&fn) const;

    // Needs T complete; resolve_dom_handle() covers handles to leaf types whose header is not included.
    template <typename T>
    T *get_concrete(DomId id) const noexcept {
        using Traits = DomPoolTypeTraits<T>;
        static_assert(Traits::is_pooled, "Type is not registered in DomPoolStore");
        if (id.is_null() || id.is_layout_pool() != is_layout_pool() || id.type() != Traits::type) [[unlikely]] {
            return nullptr;
        }
        void *raw = views_[static_cast<unsigned char>(Traits::type)].template lookup_raw_fixed<Traits::chunk_size>(id);
        return raw ? __builtin_launder(reinterpret_cast<T *>(raw)) : nullptr;
    }

    template <typename T>
    const PoolLookupView &view_for() const noexcept {
        static_assert(DomPoolTypeTraits<T>::is_pooled, "Type is not registered in DomPoolStore");
        return views_[static_cast<unsigned char>(DomPoolTypeTraits<T>::type)];
    }

    inline const PoolLookupView *views() const noexcept { return views_.data(); }

private:
    inline Pools &pools() noexcept { return *pools_; }

    inline const Pools &pools() const noexcept { return *pools_; }

    // 256-entry direct table eliminates bounds checks on the 8-bit DomId::type() tag;
    // unbound/sentinel slots stay zero-initialized (next_fresh == 0 -> nullptr).
    loia::Array<PoolLookupView, 256> views_{};
    loia::Box<Pools> pools_;
    DomPoolKind pool_kind_;
};

// Obj stays a template parameter so EngravingObject only has to be complete where this is instantiated.
template <typename T, typename Obj>
T *narrow_dom_object(Obj *obj) noexcept {
    if (!obj) return nullptr;
    if constexpr (loia::is_same_v<T, EngravingObject>) {
        return obj;
    } else if constexpr (loia::is_same_v<T, EngravingItem>) {
        return obj->is_engraving_item() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, DurationElement>) {
        return obj->is_duration_element() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, Box>) {
        return obj->is_box() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, BSymbol>) {
        return obj->is_b_symbol() ? static_cast<T *>(obj) : nullptr;
    } else if constexpr (loia::is_same_v<T, SlurTie>) {
        return obj->is_slur_tie() ? static_cast<T *>(obj) : nullptr;
    } else {
        return item_cast<T *>(obj, CastMode::MAYBE_BAD);
    }
}

template <typename T>
T *DomPoolStore::get_unchecked(DomHandle<T> h) const noexcept {
    if constexpr (DomPoolTypeTraits<T>::is_leaf) {
        return get_concrete<T>(h.id);
    } else {
        return narrow_dom_object<T>(get_object_unchecked(h.id));
    }
}

// Defined in dompoolstore.cpp so that handle resolution needs neither Score nor a leaf type to be complete.
EngravingObject *resolve_dom_object(const Score *score, DomId id) noexcept;
Score *resolve_dom_score(const Score *score, DomId id) noexcept;
MasterScore *resolve_dom_master_score(const Score *score, DomId id) noexcept;

// Explicitly instantiated in dompoolstore.cpp for every leaf entry of PooledDomTypes.
template <typename T>
T *resolve_dom_leaf(const Score *score, DomId id) noexcept;

template <typename T>
T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept {
    if (!score || h.is_null()) [[unlikely]] {
        return nullptr;
    }
    if constexpr (loia::is_same_v<T, Score>) {
        return resolve_dom_score(score, h.id);
    } else if constexpr (loia::is_same_v<T, MasterScore>) {
        return resolve_dom_master_score(score, h.id);
    } else if constexpr (DomPoolTypeTraits<T>::is_leaf) {
        return resolve_dom_leaf<T>(score, h.id);
    } else {
        return narrow_dom_object<T>(resolve_dom_object(score, h.id));
    }
}

} // namespace mu::engraving

// --- src/engraving/infrastructure/typeddompool.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ENGRAVE_DOM_POOL_ASAN
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif

export namespace mu::engraving {

template <typename T, typename Enable = void>
struct DomPoolSnapshotTraits {
    static T *copy_construct(void *mem, const T &src) { return loia::construct_at(reinterpret_cast<T *>(mem), src); }

    static void before_destroy(T &obj) noexcept {
        if constexpr (requires { obj.clear_dom_links_for_rollback(); }) {
            obj.clear_dom_links_for_rollback();
        }
    }
};

template <typename T, loia::usize ChunkSize>
struct TypedDomPool {
    static_assert(ChunkSize >= 8 && ChunkSize <= 64 && (ChunkSize & (ChunkSize - 1)) == 0,
                  "TypedDomPool ChunkSize must be a power of 2 in [8, 64]");

    explicit TypedDomPool(ElementType type_tag = ElementType::INVALID, bool layout_pool = false) noexcept
        : type_tag_(type_tag), layout_pool_(layout_pool) {}

    TypedDomPool(const TypedDomPool &) = delete;
    TypedDomPool &operator=(const TypedDomPool &) = delete;

    ~TypedDomPool() noexcept {
        LOIA_DEBUG_ASSERT(live_count_ == 0 && in_flight_count_ == 0);
        if (lookup_view_) {
            lookup_view_->chunks = nullptr;
            lookup_view_->next_fresh = 0;
        }
        for (Chunk *chunk : chunks_) {
            LOIA_DEBUG_ASSERT((chunk->live_mask & ~chunk->destroying_mask) == 0);
            LOIA_DEBUG_ASSERT(chunk->live_mask == 0 && chunk->destroying_mask == 0);
            free_chunk(chunk);
        }
    }

    void bind_lookup_view(PoolLookupView *view) noexcept {
        lookup_view_ = view;
        if (!lookup_view_) return;
        static_assert(__builtin_offsetof(Chunk, live_mask) == 0, "PoolLookupView assumes Chunk::live_mask at offset 0");
        static_assert(__builtin_offsetof(Chunk, gen) == 16, "PoolLookupView assumes Chunk::gen at offset 16");
        static_assert(__builtin_offsetof(Chunk, storage) % 8 == 0, "PoolLookupView assumes Chunk::storage is 8-byte aligned");
        static_assert((__builtin_offsetof(Chunk, storage) >> 3) <= 255, "Chunk::storage offset exceeds PoolLookupView range");
        static_assert(sizeof(SlotStorage) <= 65535, "SlotStorage size exceeds PoolLookupView slot_stride range");
        lookup_view_->slot_stride = static_cast<loia::u16>(sizeof(SlotStorage));
        lookup_view_->storage_offset_qwords = static_cast<loia::u8>(__builtin_offsetof(Chunk, storage) >> 3);
        lookup_view_->chunk_shift = static_cast<loia::u8>(ctz64(ChunkSize));
        sync_lookup_view();
    }

    template <typename ConstructFn>
    loia::Pair<DomId, T *> emplace_with(ConstructFn &&construct_fn) {
        const loia::u32 slot = acquire_slot();
        auto &chunk = *chunks_[slot / ChunkSize];
        const loia::usize local = slot % ChunkSize;
        auto &storage = chunk.storage[local];
        unpoison(&storage, sizeof(storage));
        const InFlightGuard in_flight{in_flight_count_};

        struct ConstructGuard {
            TypedDomPool &pool;
            Chunk &chunk;
            loia::usize local;
            loia::u32 slot;
            SlotStorage &storage;
            bool constructed = false;

            ~ConstructGuard() noexcept {
                if (!constructed) {
                    chunk.live_mask &= ~bit(local);
                    --pool.live_count_;
                    poison(&storage, sizeof(storage));
                    if (pool.bump_gen(chunk, local)) {
                        pool.free_slot(chunk, local, slot);
                    }
                }
            }
        } guard{*this, chunk, local, slot, storage};

        // Mark slot live before running T's constructor so children constructed inside
        // T's ctor/copy-ctor can resolve parent_ == T's DomHandle immediately.
        chunk.live_mask |= bit(local);
        ++live_count_;

        const DomId pre_id =
            type_tag_ != ElementType::INVALID ? DomId::make(slot + 1u, chunk.gen[local], type_tag_, layout_pool_) : DomId{};
        T *ptr = [&]() {
            if constexpr (requires { construct_fn(static_cast<void *>(storage.bytes), pre_id); }) {
                return construct_fn(static_cast<void *>(storage.bytes), pre_id);
            } else {
                return construct_fn(static_cast<void *>(storage.bytes));
            }
        }();
        LOIA_DEBUG_ASSERT(ptr == reinterpret_cast<T *>(storage.bytes));
        guard.constructed = true;

        ElementType tag = type_tag_;
        if constexpr (requires(const T &obj) { obj.type(); }) {
            if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                tag = ptr->type();
                LOIA_DEBUG_ASSERT(type_tag_ == ElementType::INVALID || tag == type_tag_);
            }
        }
        const DomId id = DomId::make(slot + 1u, chunk.gen[local], tag, layout_pool_);
        return {id, ptr};
    }

    template <typename... Args>
    loia::Pair<DomId, T *> emplace(Args &&...args) {
        return emplace_with([&](void *mem) { return loia::construct_at(reinterpret_cast<T *>(mem), loia::forward<Args>(args)...); });
    }

    T *get(DomId id) const noexcept {
        if (id.is_null() || id.is_layout_pool() != layout_pool_) return nullptr;
        if (type_tag_ != ElementType::INVALID && id.type() != type_tag_) return nullptr;
        const loia::u32 idx = id.index();
        if (idx >= next_fresh_) return nullptr;
        const auto &chunk = *chunks_[idx / ChunkSize];
        const loia::usize local = idx % ChunkSize;
        if ((chunk.live_mask & bit(local)) == 0) return nullptr;
        if (chunk.gen[local] != id.generation()) return nullptr;
        return payload(chunk, local);
    }

    void destroy(T *ptr, loia::u32 slot_index) noexcept {
        LOIA_DEBUG_ASSERT(slot_index < next_fresh_);
        auto &chunk = *chunks_[slot_index / ChunkSize];
        const loia::usize local = slot_index % ChunkSize;
        LOIA_DEBUG_ASSERT((chunk.live_mask & bit(local)) != 0);
        LOIA_DEBUG_ASSERT((chunk.destroying_mask & bit(local)) == 0);
        LOIA_DEBUG_ASSERT(ptr == payload(chunk, local));

        // Keep live_mask set while ~T() runs so children tearing down inside ~T()
        // still resolve parent() while the parent's base subobject is alive.
        chunk.destroying_mask |= bit(local);
        ++in_flight_count_;
        loia::destroy_at(ptr);
        LOIA_DEBUG_ASSERT(in_flight_count_ > 0);
        --in_flight_count_;
        chunk.destroying_mask &= ~bit(local);
        chunk.live_mask &= ~bit(local);
        --live_count_;
        poison(&chunk.storage[local], sizeof(SlotStorage));

        // Saturate at 24-bit max generation: once reached, never recycle this slot.
        // Publish to the free list only after ~T() returns (a dtor may re-enter this pool).
        if (bump_gen(chunk, local)) {
            free_slot(chunk, local, slot_index);
        }
    }

    // Callback may mutate payloads, not pool membership.
    template <typename Fn>
    void for_each_live(Fn &&fn) {
        if (empty()) return;
        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            auto &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<loia::u32>(c * ChunkSize + local + 1u);
                    fn(DomId::make(slot1, chunk.gen[local], tag, layout_pool_), *ptr);
                } else {
                    fn(*ptr);
                }
            }
        }
    }

    template <typename Fn>
    void for_each_live(Fn &&fn) const {
        if (empty()) return;
        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            const auto &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask & ~chunk.destroying_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                const T *ptr = payload(chunk, local);
                if constexpr (requires { fn(DomId{}, *ptr); }) {
                    ElementType tag = type_tag_;
                    if constexpr (requires(const T &obj) { obj.type(); }) {
                        if constexpr (loia::is_same_v<decltype(ptr->type()), ElementType>) {
                            tag = ptr->type();
                        }
                    }
                    const auto slot1 = static_cast<loia::u32>(c * ChunkSize + local + 1u);
                    fn(DomId::make(slot1, chunk.gen[local], tag, layout_pool_), *ptr);
                } else {
                    fn(*ptr);
                }
            }
        }
    }

    bool release_all_chunks() noexcept {
        if (!empty() || in_flight_count_ != 0) return false;
        if (!chunks_.empty()) {
            for (Chunk *chunk : chunks_) {
                free_chunk(chunk);
            }
            chunks_.clear();
            next_fresh_ = 0;
            free_head_ = invalid_slot;
            min_gen_ = (max_gen_ < DomId::max_generation) ? (max_gen_ + 1u) : DomId::max_generation;
            max_gen_ = min_gen_;
            sync_lookup_view();
        }
        return true;
    }

    loia::u32 live_count() const noexcept { return live_count_; }

    bool empty() const noexcept { return live_count_ == 0; }

    loia::usize chunk_count() const noexcept { return chunks_.size(); }

    struct ChunkMeta {
        loia::u64 live_mask = 0;
        loia::u32 gen[ChunkSize];
        loia::u32 next_free[ChunkSize];
    };

    // Match ASan's 8-byte shadow granularity so adjacent slots poison independently.
    static constexpr loia::usize slot_align = alignof(T) > 8 ? alignof(T) : 8;
    static constexpr loia::usize slot_size = (sizeof(T) + 7u) & ~loia::usize{7u};

    struct alignas(slot_align) SlotCopy {
        loia::u32 slot_idx = 0;
        alignas(slot_align) loia::u8 storage[slot_size];
    };

    struct PoolSnapshot {
        PoolSnapshot() noexcept = default;
        PoolSnapshot(const PoolSnapshot &) = delete;
        PoolSnapshot &operator=(const PoolSnapshot &) = delete;

        PoolSnapshot(PoolSnapshot &&other) noexcept
            : chunks(loia::move(other.chunks)), entries(loia::exchange(other.entries, nullptr)),
              capacity(loia::exchange(other.capacity, 0)), constructed(loia::exchange(other.constructed, 0)),
              live_count(loia::exchange(other.live_count, 0)), next_fresh(loia::exchange(other.next_fresh, 0)),
              free_head(loia::exchange(other.free_head, invalid_slot)), min_gen(loia::exchange(other.min_gen, 1u)),
              max_gen(loia::exchange(other.max_gen, 1u)) {}

        PoolSnapshot &operator=(PoolSnapshot &&other) noexcept {
            if (this == &other) return *this;
            reset();
            chunks = loia::move(other.chunks);
            entries = loia::exchange(other.entries, nullptr);
            capacity = loia::exchange(other.capacity, 0);
            constructed = loia::exchange(other.constructed, 0);
            live_count = loia::exchange(other.live_count, 0);
            next_fresh = loia::exchange(other.next_fresh, 0);
            free_head = loia::exchange(other.free_head, invalid_slot);
            min_gen = loia::exchange(other.min_gen, 1u);
            max_gen = loia::exchange(other.max_gen, 1u);
            return *this;
        }

        ~PoolSnapshot() noexcept { reset(); }

        void reset() noexcept {
            if (entries) {
                for (loia::usize i = 0; i < constructed; ++i) {
                    T *ptr = entry_ptr(i);
                    DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                    loia::destroy_at(ptr);
                }
                loia::free_bytes(entries, capacity * sizeof(SlotCopy), alignof(SlotCopy));
                entries = nullptr;
                capacity = 0;
                constructed = 0;
            }
            chunks.clear();
            live_count = 0;
            next_fresh = 0;
            free_head = invalid_slot;
            min_gen = 1u;
            max_gen = 1u;
        }

        T *entry_ptr(loia::usize i) noexcept { return __builtin_launder(reinterpret_cast<T *>(entries[i].storage)); }

        const T *entry_ptr(loia::usize i) const noexcept { return __builtin_launder(reinterpret_cast<const T *>(entries[i].storage)); }

        loia::Vec<ChunkMeta> chunks;
        SlotCopy *entries = nullptr;
        loia::usize capacity = 0;
        loia::usize constructed = 0;
        loia::u32 live_count = 0;
        loia::u32 next_fresh = 0;
        loia::u32 free_head = invalid_slot;
        loia::u32 min_gen = 1u;
        loia::u32 max_gen = 1u;
    };

    PoolSnapshot capture_snapshot() const {
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);
        PoolSnapshot snap;
        snap.live_count = live_count_;
        snap.next_fresh = next_fresh_;
        snap.free_head = free_head_;
        snap.min_gen = min_gen_;
        snap.max_gen = max_gen_;

        snap.chunks.reserve(chunks_.size());
        for (const auto &chunk_box : chunks_) {
            const Chunk &chunk = *chunk_box;
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            ChunkMeta meta{};
            meta.live_mask = chunk.live_mask;
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                meta.gen[i] = chunk.gen[i];
                meta.next_free[i] = chunk.next_free[i];
            }
            snap.chunks.push_back(meta);
        }

        if (live_count_ == 0) {
            return snap;
        }

        snap.entries = static_cast<SlotCopy *>(loia::alloc_bytes(live_count_ * sizeof(SlotCopy), alignof(SlotCopy)));
        if (!snap.entries) {
            loia::oom_abort();
        }
        snap.capacity = live_count_;

        for (loia::usize c = 0; c < chunks_.size(); ++c) {
            const Chunk &chunk = *chunks_[c];
            for (loia::u64 live = chunk.live_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                SlotCopy &dst = snap.entries[snap.constructed];
                dst.slot_idx = static_cast<loia::u32>(c * ChunkSize + local);
                DomPoolSnapshotTraits<T>::copy_construct(dst.storage, *payload(chunk, local));
                ++snap.constructed;
            }
        }
        LOIA_DEBUG_ASSERT(snap.constructed == live_count_);
        return snap;
    }

    void restore_snapshot(PoolSnapshot &&snap) {
        LOIA_DEBUG_ASSERT(in_flight_count_ == 0);

        const bool popped_extra_chunks = chunks_.size() > snap.chunks.size();

        // Tear down any chunks added beyond the snapshot's chunk count.
        for (loia::usize c = snap.chunks.size(); c < chunks_.size(); ++c) {
            Chunk &chunk = *chunks_[c];
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            for (loia::u64 live = chunk.live_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                T *ptr = payload(chunk, local);
                chunk.live_mask &= ~bit(local);
                --live_count_;
                DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                loia::destroy_at(ptr);
                bump_gen(chunk, local);
            }
            LOIA_DEBUG_ASSERT(chunk.live_mask == 0);
        }
        while (chunks_.size() > snap.chunks.size()) {
            free_chunk(chunks_.back());
            chunks_.pop_back();
        }
        if (next_fresh_ > chunks_.size() * ChunkSize) {
            next_fresh_ = static_cast<loia::u32>(chunks_.size() * ChunkSize);
        }
        sync_lookup_view();
        if (popped_extra_chunks && max_gen_ > min_gen_) {
            min_gen_ = max_gen_;
        }
        const loia::u32 init_chunk_gen = (min_gen_ > snap.min_gen) ? min_gen_ : snap.min_gen;
        if (chunks_.size() < snap.chunks.size()) {
            chunks_.reserve(snap.chunks.size());
            sync_lookup_view();
            while (chunks_.size() < snap.chunks.size()) {
                chunks_.push_back(alloc_chunk(init_chunk_gen));
            }
            sync_lookup_view();
        }

        loia::usize snap_cursor = 0;
        for (loia::usize c = 0; c < snap.chunks.size(); ++c) {
            Chunk &chunk = *chunks_[c];
            LOIA_DEBUG_ASSERT(chunk.destroying_mask == 0);
            const ChunkMeta &meta = snap.chunks[c];
            const loia::u64 cur_mask = chunk.live_mask;
            const loia::u64 snap_mask = meta.live_mask;

            // Case B: live now, dead in snapshot.
            for (loia::u64 dead = cur_mask & ~snap_mask; dead != 0; dead &= dead - 1) {
                const loia::usize local = ctz64(dead);
                T *ptr = payload(chunk, local);
                chunk.live_mask &= ~bit(local);
                --live_count_;
                DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                loia::destroy_at(ptr);
                poison(&chunk.storage[local], sizeof(SlotStorage));
                bump_gen(chunk, local);
            }

            // Cases C (live -> live) and D (dead -> live). Case A (dead -> dead) remains poisoned.
            for (loia::u64 live = snap_mask; live != 0; live &= live - 1) {
                const loia::usize local = ctz64(live);
                LOIA_DEBUG_ASSERT(snap_cursor < snap.constructed);
                LOIA_DEBUG_ASSERT(snap.entries[snap_cursor].slot_idx == static_cast<loia::u32>(c * ChunkSize + local));
                if ((cur_mask & bit(local)) != 0) {
                    T *ptr = payload(chunk, local);
                    chunk.live_mask &= ~bit(local);
                    --live_count_;
                    DomPoolSnapshotTraits<T>::before_destroy(*ptr);
                    loia::destroy_at(ptr);
                } else {
                    unpoison(&chunk.storage[local], sizeof(SlotStorage));
                }

                struct RestoreSlotGuard {
                    SlotStorage &storage;
                    bool constructed = false;

                    ~RestoreSlotGuard() noexcept {
                        if (!constructed) {
                            poison(&storage, sizeof(SlotStorage));
                        }
                    }
                } slot_guard{chunk.storage[local]};

                DomPoolSnapshotTraits<T>::copy_construct(chunk.storage[local].bytes, *snap.entry_ptr(snap_cursor));
                slot_guard.constructed = true;
                chunk.live_mask |= bit(local);
                ++live_count_;
                ++snap_cursor;
            }

            LOIA_DEBUG_ASSERT(chunk.live_mask == snap_mask);
            chunk.destroying_mask = 0;
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                if ((snap_mask & bit(i)) != 0) {
                    chunk.gen[i] = meta.gen[i];
                } else if (meta.gen[i] > chunk.gen[i]) {
                    chunk.gen[i] = meta.gen[i];
                }
                if (chunk.gen[i] > max_gen_) {
                    max_gen_ = chunk.gen[i];
                }
                chunk.next_free[i] = meta.next_free[i];
            }
        }
        LOIA_DEBUG_ASSERT(snap_cursor == snap.constructed);
        LOIA_DEBUG_ASSERT(live_count_ == snap.live_count);

        next_fresh_ = snap.next_fresh;
        free_head_ = snap.free_head;
        sync_lookup_view();
        if (snap.min_gen > min_gen_) {
            min_gen_ = snap.min_gen;
        }
        if (snap.max_gen > max_gen_) {
            max_gen_ = snap.max_gen;
        }
        if (min_gen_ > max_gen_) {
            max_gen_ = min_gen_;
        }

        snap.reset();
    }

    void set_generation_for_test(loia::u32 slot_index, loia::u32 gen) noexcept {
        LOIA_DEBUG_ASSERT(slot_index < next_fresh_);
        LOIA_DEBUG_ASSERT(gen >= 1u && gen <= DomId::max_generation);
        chunks_[slot_index / ChunkSize]->gen[slot_index % ChunkSize] = gen;
        if (gen > max_gen_) {
            max_gen_ = gen;
        }
    }

private:
    struct InFlightGuard {
        loia::u32 &count;

        explicit InFlightGuard(loia::u32 &c) noexcept : count(c) { ++count; }

        ~InFlightGuard() noexcept { --count; }
    };

    struct alignas(slot_align) SlotStorage {
        loia::u8 bytes[slot_size];
    };

    struct Chunk {
        explicit Chunk(loia::u32 initial_gen) noexcept {
            for (loia::usize i = 0; i < ChunkSize; ++i) {
                gen[i] = initial_gen;
                next_free[i] = invalid_slot;
            }
        }

        loia::u64 live_mask = 0;
        loia::u64 destroying_mask = 0;
        loia::u32 gen[ChunkSize];
        loia::u32 next_free[ChunkSize];
        SlotStorage storage[ChunkSize];
    };

    static constexpr loia::u32 invalid_slot = ~loia::u32{0};

    static constexpr loia::usize ctz64(loia::u64 mask) noexcept {
        return static_cast<loia::usize>(__builtin_ctzll(static_cast<unsigned long long>(mask)));
    }

    static constexpr loia::u64 bit(loia::usize local) noexcept { return loia::u64{1} << local; }

    static T *payload(Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(reinterpret_cast<T *>(chunk.storage[local].bytes));
    }

    static T *payload(const Chunk &chunk, loia::usize local) noexcept {
        return __builtin_launder(const_cast<T *>(reinterpret_cast<const T *>(chunk.storage[local].bytes)));
    }

    static void poison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
        __asan_poison_memory_region(address, size);
#endif
    }

    static void unpoison([[maybe_unused]] const void *address, [[maybe_unused]] loia::usize size) noexcept {
#if defined(__SANITIZE_ADDRESS__) || defined(ENGRAVE_DOM_POOL_ASAN)
        __asan_unpoison_memory_region(address, size);
#endif
    }

    loia::u32 acquire_slot() {
        if (free_head_ != invalid_slot) {
            const loia::u32 slot = free_head_;
            free_head_ = chunks_[slot / ChunkSize]->next_free[slot % ChunkSize];
            return slot;
        }
        if (next_fresh_ >= DomId::slot_mask) {
            loia::panic("typed dom pool slot limit");
        }
        if (next_fresh_ / ChunkSize == chunks_.size()) {
            Chunk *raw_chunk = alloc_chunk(min_gen_);
            if (!chunks_.try_reserve(chunks_.size() + 1u)) {
                free_chunk(raw_chunk);
                loia::oom_abort();
            }
            chunks_.push_back(raw_chunk);
        }
        const loia::u32 slot = next_fresh_++;
        sync_lookup_view();
        return slot;
    }

    bool bump_gen(Chunk &chunk, loia::usize local) noexcept {
        if (chunk.gen[local] >= DomId::max_generation) {
            return false;
        }
        ++chunk.gen[local];
        if (chunk.gen[local] > max_gen_) {
            max_gen_ = chunk.gen[local];
        }
        return true;
    }

    void free_slot(Chunk &chunk, loia::usize local, loia::u32 slot) noexcept {
        chunk.next_free[local] = free_head_;
        free_head_ = slot;
    }

    static Chunk *alloc_chunk(loia::u32 initial_gen) {
        auto *mem = static_cast<Chunk *>(loia::alloc_bytes(sizeof(Chunk), alignof(Chunk)));
        if (!mem) {
            loia::oom_abort();
        }
        Chunk *chunk = loia::construct_at(mem, initial_gen);
        poison(chunk->storage, sizeof(chunk->storage));
        return chunk;
    }

    static void free_chunk(Chunk *chunk) noexcept {
        unpoison(chunk->storage, sizeof(chunk->storage));
        loia::destroy_at(chunk);
        loia::free_bytes(chunk, sizeof(Chunk), alignof(Chunk));
    }

    void sync_lookup_view() noexcept {
        if (lookup_view_) {
            lookup_view_->chunks = chunks_.data();
            lookup_view_->next_fresh = next_fresh_;
        }
    }

    loia::Vec<Chunk *> chunks_;
    PoolLookupView *lookup_view_ = nullptr;
    loia::u32 live_count_ = 0;
    loia::u32 in_flight_count_ = 0;
    loia::u32 next_fresh_ = 0;
    loia::u32 free_head_ = invalid_slot;
    loia::u32 min_gen_ = 1u;
    loia::u32 max_gen_ = 1u;
    ElementType type_tag_ = ElementType::INVALID;
    bool layout_pool_ = false;
};

} // namespace mu::engraving

#undef ENGRAVE_DOM_POOL_ASAN

// --- src/engraving/dom/range.h ---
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

export namespace mu::engraving {
struct EngravingItem;
struct Measure;
struct Tuplet;
struct Segment;
enum class SegmentType;
struct Spanner;
struct ScoreRange;
struct ChordRest;
struct Chord;
struct Note;
struct Score;
struct Tie;
struct BarLine;
struct Spacer;
struct Marker;
struct Volta;

//---------------------------------------------------------
//   TrackList
//---------------------------------------------------------

struct TrackList : loia::Vec<EngravingItem *> {

public:
    struct WrittenChordSpan {
        Chord *first = nullptr;
        Chord *last = nullptr;
    };

    using WrittenChordMap = loia::HashMap<const Chord *, WrittenChordSpan>;

    inline TrackList(ScoreRange *r) { range_ = r; }

    ~TrackList();

    inline Fraction ticks() const { return duration_; }

    inline ScoreRange *range() const { return range_; }

    inline track_idx_t track() const { return track_; }

    inline void set_track(track_idx_t val) { track_ = val; }

    void read(const Segment *fs, const Segment *ls);
    bool write(Score *, const Fraction &, WrittenChordMap *written_chords = nullptr) const;

    void append_gap(const Fraction &, Score *score);
    bool truncate(const Fraction &);
    void dump() const;

private:

    Tuplet *write_tuplet(Tuplet *parent, Tuplet *tuplet, Measure *&measure, Fraction &rest,
                         WrittenChordMap *written_chords = nullptr) const;
    void append(EngravingItem *);
    void append_tuplet(Tuplet *src_tuplet, Tuplet *dst_tuplet);
    void combine_tuplet(Tuplet *dst, Tuplet *src);

    Fraction duration_;
    ScoreRange *range_ = nullptr;
    track_idx_t track_ = 0;
};

//---------------------------------------------------------
//   Annotation
//---------------------------------------------------------

struct Annotation {
    Fraction tick;
    SegmentType seg_type{};
    EngravingItem *e = nullptr;
};

//---------------------------------------------------------
//   ScoreRange
//---------------------------------------------------------

struct ScoreRange {
    inline ScoreRange() {}

    ~ScoreRange();
    void read(Segment *first, Segment *last, bool read_spanner = true);
    bool write(Score *, const Fraction &) const;
    Fraction ticks() const;

    inline Segment *first() const { return first_; }

    inline Segment *last() const { return last_; }

    void fill(const Fraction &);
    bool truncate(const Fraction &);

protected:
    loia::Vec<Spanner *> spanner_;
    mutable loia::Vec<Annotation> annotations_;

private:
    struct BarLinesBackup {
        Fraction s_position;
        bool former_measure_start_or_end;
        BarLine *bl = nullptr;
    };

    loia::Vec<BarLinesBackup> bar_lines_;

    void backup_bar_lines(Segment *first, Segment *last);
    bool insert_bar_line(Measure *m, const BarLinesBackup &bar_line) const;
    void restore_bar_lines(Score *score, const Fraction &tick) const;
    void delete_bar_lines();

    struct BreaksBackup {
        Fraction s_position;
        LayoutBreakType l_break_type;
    };

    loia::Vec<BreaksBackup> breaks_;

    void backup_breaks(Segment *first, Segment *last);
    void restore_breaks(Score *score, const Fraction &tick) const;

    struct StartEndRepeatBackup {
        Fraction s_position;
        bool is_start_repeat;
    };

    loia::Vec<StartEndRepeatBackup> start_end_repeats_;

    void backup_repeats(Segment *first, Segment *last);
    void restore_repeats(Score *score, const Fraction &tick) const;

    struct SpacerBackup {
        Fraction s_position;
        staff_idx_t staff_idx;
        Spacer *s = nullptr;
    };

    void backup_spacers(Segment *first, Segment *last);
    void restore_spacers(Score *score, const Fraction &tick) const;
    void delete_spacers();

    struct JumpsMarkersBackup {
        Fraction s_position;
        EngravingItem *e = nullptr;
    };

    bool end_of_measure_element(EngravingItem *e) const;
    void backup_jumps_and_markers(Segment *first, Segment *last);
    void restore_jumps_and_markers(Score *score, const Fraction &tick) const;
    void delete_jumps_and_markers();

    void restore_volta(Score *score, const Fraction &tick, Volta *v) const;

    struct NoteEndpointRef {
        const Chord *range_chord = nullptr;
        SourceHandle staff;
        bool is_grace = false;
        bool is_after_grace = false;
        loia::usize grace_index = 0;
        int pitch = 0;
        int string = 0;
        int tpc1 = 0;
        int tpc2 = 0;
        loia::usize note_ordinal = 0;
        loia::Optional<loia::usize> local_grace;

        bool matches(const Note &note) const;
        SourceHandle external_note;
    };

    struct NoteSpannerCopy {
        Spanner *spanner = nullptr;
        NoteEndpointRef start;
        NoteEndpointRef end;
        bool single_note = false;
    };

    struct NoteSpannerBackup {
        loia::Vec<NoteSpannerCopy> copies;
    };

    struct LocalGraceBackup {
        const Chord *source = nullptr;
        const Chord *range_chord = nullptr;
        SourceHandle staff;
        Chord *grace = nullptr;
        loia::usize split_grace_index = 0;
    };

    struct LocalGraceTieBackup {
        Tie *tie = nullptr;
        NoteEndpointRef start;
        NoteEndpointRef end;
    };

    void record_read_chord(const Chord *src, const Chord *dst);
    bool can_absorb_continuation(const Chord *range_chord, const Chord *continuation) const;
    loia::usize backup_local_grace(const Chord &chord, const Chord *range_chord, SourceHandle staff);
    bool make_note_endpoint_ref(Note *note, NoteEndpointRef &out);
    void backup_note_spanners(const Fraction &stick, const Fraction &etick);
    void restore_note_spanners(Score *score, const TrackList::WrittenChordMap &written_chords) const;
    void delete_note_spanners();

    friend struct TrackList;

    loia::Vec<TrackList *> tracks_;
    mutable loia::Vec<Tie *> start_ties_;
    loia::Vec<SpacerBackup> spacers_;
    loia::Vec<JumpsMarkersBackup> jumps_markers_;
    loia::HashMap<const Chord *, const Chord *> read_chords_;
    loia::HashSet<const Chord *> continuation_boundaries_;
    loia::Vec<NoteSpannerBackup> note_spanners_;
    loia::Vec<LocalGraceBackup> local_graces_;
    loia::Vec<LocalGraceTieBackup> local_grace_ties_;
    Segment *first_ = nullptr;
    Segment *last_ = nullptr;
};
} // namespace mu::engraving

// --- src/engraving/infrastructure/eidregister.h ---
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

export namespace mu::engraving {
struct DomPoolStore;
struct EngravingItem;
struct EngravingObject;

// EIDs in the input that could not be used as they were: the text was not a valid
// id, or another element already had it. The reader repairs both, so these count
// load-time repairs, not a live inconsistency.
struct EIDRepairCount {
    loia::usize malformed = 0;
    loia::usize duplicate = 0;

    inline bool any() const { return malformed > 0 || duplicate > 0; }
};

struct IdPlacement {
    int score = -1;
    int tick = -1;
    int track = -1;

    friend constexpr auto operator<=>(const IdPlacement &, const IdPlacement &) noexcept = default;
};

struct TouchedSlot {
    DomId id;
    EID eid;
    IdPlacement placement;
    bool published;
};

struct EIDRegister {
    explicit EIDRegister(const DomPoolStore *dom_pool = nullptr);

    inline loia::u64 document_id() const noexcept { return document_; }

    EID new_eid(bool sequential = true);
    EID new_eid_for_item(const EngravingObject *item);
    // False, and neither identity touched, when the EID already belongs to another
    // element; the caller gives the element a fresh EID instead.
    bool register_item_eid(const EID &eid, const EngravingObject *item);
    // Validate and resolve an authored child carrier EID without enrolling a DOM object.
    EID resolve_carrier_eid(const EID &eid);
    void remove_item(const EngravingObject *item);
    void on_item_destroyed(const EngravingObject *item);
    void reset_slot(DomId id);

    inline void note_malformed_eid() { ++repairs_.malformed; }

    EIDRepairCount repairs() const;

    EngravingObject *item_from_eid(const EID &eid) const;
    SourceHandle handle_from_eid(const EID &eid) const;
    EID eid_from_item(const EngravingObject *item) const;
    SourceHandle handle_of(const EngravingObject *item) const;
    EngravingObject *item_from_handle(SourceHandle handle) const;
    EngravingObject *live_item(SourceHandle handle) const;
    bool published(SourceHandle handle) const;

    SourceHandle enroll(EngravingObject &item);
    void set_live(EngravingObject &item, bool live);
    void publish(EngravingObject &item, bool published = true);
    void touch(const EngravingObject &item);
    void touch_destroying(const EngravingItem &item);

    inline bool tracking_ids() const { return tracking_; }

    inline void begin_id_diff() {
        touched_.clear();
        tracking_ = true;
    }

    inline void end_id_diff() {
        tracking_ = false;
        touched_.clear();
    }

    inline loia::Span<const TouchedSlot> touched_slots() const { return touched_; }

    TouchedSlot id_state(DomId id, bool destroying = false) const;

    inline bool membership_ready() const { return membership_ready_; }

    inline void begin_membership() { membership_ready_ = true; }

    // Every pair in the register, for the id bijection checks of the tests.
    loia::Vec<loia::Pair<EID, const EngravingObject *>> entries() const;
    loia::usize size() const;

private:
    friend struct CheckpointAccess;
    EIDRegister(const EIDRegister &) = delete;
    EIDRegister &operator=(const EIDRegister &) = delete;

    static constexpr loia::u8 flag_live = 1u << 0;
    static constexpr loia::u8 flag_published = 1u << 1;

    struct PoolSlotMeta {
        EID eid = EID::invalid();
        loia::u32 generation = 0; // 0 = unenrolled; matches DomId::generation() when enrolled
        loia::u8 flags = 0;
    };

    struct SideSlot {
        EngravingObject *item = nullptr;
        EID eid = EID::invalid();
        loia::u32 generation = 1;
        loia::u32 next_free = 0;
        loia::u8 flags = 0;
    };

    static constexpr bool is_side_id(DomId id) noexcept {
        const ElementType t = id.type();
        return t == ElementType::SCORE || t == ElementType::INVALID;
    }

    bool uses_dom_pool(const EngravingObject *item) const noexcept;
    const PoolSlotMeta *find_pool_meta(DomId id) const noexcept;
    PoolSlotMeta *find_pool_meta_mut(DomId id) noexcept;
    const SideSlot *find_side_slot(DomId id) const noexcept;
    SideSlot *find_side_slot_mut(DomId id) noexcept;
    DomId allocate_side_slot(EngravingObject *item);
    void retire_side_slot(DomId id) noexcept;
    EngravingObject *item_from_id(DomId id) const noexcept;
    TouchedSlot id_state_with_object(DomId id, const EngravingObject *obj_override, bool destroying) const;
    void touch(DomId id, const EngravingObject *obj_override = nullptr, bool destroying = false);

    loia::u64 document_ = 0;
    const DomPoolStore *dom_pool_ = nullptr;
    loia::Array<loia::Vec<PoolSlotMeta>, tot_element_types> pool_slots_;
    loia::Vec<SideSlot> side_slots_;
    loia::u32 free_side_slot_ = 0;
    loia::HashMap<const EngravingObject *, DomId> side_by_ptr_;
    loia::u32 non_score_side_count_ = 0;
    loia::HashMap<EID, DomId> eid_to_id_;
    bool membership_ready_ = false;
    bool tracking_ = false;
    loia::Vec<TouchedSlot> touched_;

    EIDRepairCount repairs_;

    loia::u64 max_val_test_mode_ = 0;
};
} // namespace mu::engraving

// --- src/engraving/dom/groups.h ---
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

export namespace mu::engraving {

//---------------------------------------------------------
//   @@ Groups
///    GroupNodes must be sorted by tick
//---------------------------------------------------------

struct Groups {
    inline Groups() {}

    inline Groups(const GroupNodes &nodes) : nodes_(nodes) {}

    inline const GroupNodes &nodes() const { return nodes_; }

    inline bool empty() const { return nodes_.empty(); }

    inline void add_node(const GroupNode &n) { nodes_.push_back(n); }

    BeamMode beam_mode(int tick, DurationType d) const;
    void add_stop(int pos, DurationType d, BeamMode bm);

    inline bool operator==(const Groups &g) const noexcept {
        if (g.nodes_.size() != nodes_.size()) {
            return false;
        }
        for (loia::usize i = 0; i < nodes_.size(); ++i) {
            if (!(g.nodes_[i] == nodes_[i])) {
                return false;
            }
        }
        return true;
    }

    void dump(const char *) const;

    static const Groups &endings(const Fraction &f);
    static BeamMode base_beam_mode(const ChordRest *cr, const ChordRest *prev = 0);
    static BeamMode base_beam_mode(const ChordRest *cr, const ChordRest *prev, TDuration duration);
    static BeamMode grace_beam_mode(const ChordRest *cr);
    static BeamMode actual_beam_mode(const ChordRest *cr, const ChordRest *prev);
    static BeamMode actual_beam_mode(const ChordRest *cr, const ChordRest *prev, const loia::HashMap<int, TDuration> *beat_subdivision);

private:
    GroupNodes nodes_;
};
} // namespace mu::engraving

// --- src/engraving/dom/stafftypelist.h ---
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

export namespace mu::engraving {
//---------------------------------------------------------
//   StaffTypeList
//    this list is instantiated for every staff
//    to keep track of staff type changes
//---------------------------------------------------------

struct StaffTypeList {
    StaffType &staff_type(const Fraction &);
    const StaffType &staff_type(const Fraction &f) const;
    StaffType *set_staff_type(const Fraction &, const StaffType &);
    bool remove_staff_type(const Fraction &);
    bool is_staff_type_start_from(const Fraction &) const;
    void move_staff_type(const Fraction &from, const Fraction &to);

    inline bool unique_staff_type() const { return staff_type_changes_.empty(); }

    loia::Pair<int, int> staff_type_range(const Fraction &) const;

    inline const loia::FlatMap<int, loia::Box<StaffType>> &staff_type_changes() const { return staff_type_changes_; }

    inline void copy_from_for_checkpoint(const StaffTypeList &other) {
        first_staff_type_ = other.first_staff_type_;
        staff_type_changes_.clear();
        for (const auto &[tick, st] : other.staff_type_changes_) {
            staff_type_changes_.emplace(tick, loia::make_box<StaffType>(*st));
        }
    }

private:
    StaffType first_staff_type_; // staff type at tick 0
    loia::FlatMap<int, loia::Box<StaffType>> staff_type_changes_;
};
} // namespace mu::engraving

// --- src/engraving/internal/engravingfontsprovider.h ---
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

export namespace mu::engraving {
struct EngravingFont;

struct EngravingFontsProvider {

    inline explicit EngravingFontsProvider(muse::draw::FontProvider &font_provider) : font_provider_(font_provider) {}

    void deinit();

    void add_internal_font(loia::StrView name, loia::StrView family, loia::StrView file_path);
    void add_external_font(loia::StrView name, loia::StrView family, loia::StrView file_path, loia::StrView metadata_path);
    EngravingFontPtr font_by_name(loia::StrView name) const;
    loia::Vec<EngravingFontPtr> fonts() const;

    void set_fallback_font(loia::StrView name);
    EngravingFontPtr fallback_font() const;
    bool is_fallback_font(const EngravingFont *f) const;

    void clear_external_fonts();

    void load_all_fonts();

private:
    EngravingFont *do_font_by_name(loia::StrView name) const;
    EngravingFont *do_fallback_font() const;

    struct Fallback {
        loia::String name;
        EngravingFont *font = nullptr;
    };

    muse::draw::FontProvider &font_provider_;
    mutable Fallback fallback_;
    loia::Vec<loia::Arc<EngravingFont>> symbol_fonts_;
    loia::HashMap<loia::String, loia::Arc<EngravingFont>> external_symbol_fonts_;
};
} // namespace mu::engraving

// --- src/engraving/rendering/score/layoutdatastore.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct Beam;
struct BeamBase;
struct EngravingItem;
struct ItemLayoutData;
struct Measure;
struct Page;
struct Score;
struct SharedPart;
struct Spanner;
struct System;
struct Tuplet;
} // namespace mu::engraving

export namespace mu::engraving::rendering::score {
struct LayoutDataStore {
    explicit LayoutDataStore(Score &score);
    ~LayoutDataStore();
    LayoutDataStore(const LayoutDataStore &) = delete;
    LayoutDataStore &operator=(const LayoutDataStore &) = delete;

    struct ScoreOutput {
        // LayoutState temporarily borrows a raw tail during range reuse.
        loia::Vec<Beam *> beams;
        loia::Vec<Page *> pages;
        loia::Vec<System *> systems;
        loia::Vec<Spanner *> shared_spanners;
        loia::Vec<const Spanner *> suppressed_shared_spanners;
        loia::Vec<Tuplet *> shared_tuplets;
        loia::FlatMap<const SharedPart *, RenderedStaveSharingStates> stave_sharing_states;
        loia::Vec<const SharedPart *> suspended_shared_parts;
    };

    inline Score *score() const { return score_; }

    inline DomPoolStore &dom_pool() noexcept { return *layout_dom_pool_; }

    inline const DomPoolStore &dom_pool() const noexcept { return *layout_dom_pool_; }

    inline const ScoreOutput &score_output() const { return output_; }

    inline ScoreOutput &score_output() { return output_; }

    void register_layout_copy(const EngravingItem &source, EngravingItem &display);
    const EngravingItem *layout_copy(const EngravingItem &source) const;
    void clear_layout_copies(const Measure &display);
    void retire_layout_copy(const EngravingItem &item);
    void discard_score_output();
    void retire_shared_auxiliary_output();
    loia::Vec<Spanner *> rendered_spanners(int first_tick, int last_tick) const;
    void retire_measure_borrowers(Measure &measure);
    void retire_spanner_refs(const Spanner &spanner);
    Beam *create_beam();
    void retire_beam_borrowers(const BeamBase &beam);
    void retire_destroyed_item(const EngravingItem &item);
    void note_shape_written() noexcept;
    void prune_spanner_segments();

    loia::usize size() const;
    const ItemLayoutData *find(const EngravingItem &item) const;
    ItemLayoutData *mut_data(EngravingItem &item);
    void erase(EngravingItem &item);
    // Invalidate geometry before retiring payloads and their generated children.
    // Call only after active layout borrowers have unwound.
    void clear();
    void detach_score();
    // Explicit producer pass. The callback may mutate payloads, not membership.
    void for_each_output(loia::FnRef<void(EngravingItem &, ItemLayoutData &)> complete);

private:
    void drain_records();
    bool has_borrower_containers() const;
    bool is_layout_locked() const;
    void clear_spanner_segment_skylines(const Spanner &spanner);
    void retire_all_shape_borrowers();

    struct Records;
    // Declared first so layout_dom_pool_ outlives output_ and records_.
    loia::Box<DomPoolStore> layout_dom_pool_;
    loia::Box<Records> records_;
    loia::usize total_size_ = 0;
    Score *score_;
    ScoreOutput output_;
    loia::HashMap<const EngravingItem *, EngravingItem *> layout_copies_;
    loia::HashMap<const EngravingItem *, loia::Vec<const EngravingItem *>> layout_copy_sources_;
    loia::HashSet<const Measure *> retired_measures_;
    bool clearing_ = false;
    bool all_shapes_cleared_ = false;
};
} // namespace mu::engraving::rendering::score

export namespace mu::engraving {
struct LayoutBoundaries {
    loia::UniqueFn<void(Score &)> layout;
    loia::UniqueFn<rendering::score::LayoutDataStore &(Score &)> store;
};
} // namespace mu::engraving
