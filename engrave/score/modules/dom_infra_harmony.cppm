/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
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

export module engrave.score.dom:infra_harmony;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_rhythm;

export namespace engrave::score {

//---------------------------------------------------------
//   class HDegree
//---------------------------------------------------------

enum struct HDegreeType : char { UNDEF, ADD, ALTER, SUBTRACT };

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
    enum struct RenderActionType : char { SET, MOVE, MOVEXHEIGHT, PUSH, POP, NOTE, ACCIDENTAL, STOPHALIGN, SCALE, PAREN };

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

enum struct ChordTokenClass : char { ALL, QUALITY, EXTENSION, MODIFIER, TYPE, ACCIDENTAL };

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
    ChordDescription(const loia::String &name, int private_id);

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

    // Ids for descriptions without a file id (read without one, or generated from a harmony name).
    // Each list counts down on its own, so ids never depend on other documents in the process; a
    // copy continues from the original's position and unload() keeps counting to avoid reuse.
    inline int take_private_id() { return --last_private_id_; }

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
    bool read(engrave::base::io::IODevice *device);
    bool write(const loia::String &) const;
    bool write(engrave::base::io::IODevice *device, bool transaction_snapshot = false) const;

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
    int last_private_id_ = -1000;
};

// Callable as write::Write470Validator. An MSCZ export keeps the selected score's list in chordlist.xml;
// every other list is written inline and must agree with its preset.
struct ChordList470Validator {
    const Score *selected = nullptr;
    bool sidecar = false;

    loia::Optional<loia::String> operator()(const Score &score, const write::Write470Features &features) const;
};
} // namespace engrave::score

export namespace engrave::score {
struct NoteDotData {
    PointF pos;    // base layout position (without authored offset)
    PointF offset; // authored Pid::OFFSET override (in physical units)
    RectF bbox;    // sym_bbox(AUGMENTATION_DOT) scaled by dot mag_s
    double mag = 1.0;
    Color color;
    int z = 11300;
    track_idx_t track = engrave::base::nidx;
    loia::u32 authored_ordinal = 0; // preserves Jianpu residual dot index
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//    NoteEvent
//---------------------------------------------------------

struct NoteEvent {
    constexpr static int note_length = 1000;
    constexpr static double ghost_velocity_multiplier = 0.6;
    constexpr static double default_velocity_multiplier = 1.0;
    constexpr static int slide_amount = 3;

    inline NoteEvent() = default;

    inline bool is_default() const noexcept {
        return pitch_ == 0 && ontime_ == 0 && len_ == note_length && velocity_multiplier_ == default_velocity_multiplier && play_ &&
               offset_ == 0 && !slide_;
    }

    inline NoteEvent(int a, int b, int c, double d = 1.0, double play = true, int offset = 0)
        : pitch_(a), ontime_(b), len_(c), offset_(offset), velocity_multiplier_(d), play_(play) {}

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
    int pitch_ = 0;                                      // relative pitch to note pitch
    int ontime_ = 0;                                     // one unit is 1/1000 of nominal note len
    int len_ = ::engrave::score::NoteEvent::note_length; // one unit is 1/1000 of nominal note len
    int offset_ = 0;
    double velocity_multiplier_ = ::engrave::score::NoteEvent::default_velocity_multiplier; // can be used to lower sound (0-1)
    bool play_ = true;   // when 'false', note event is used only for length calculation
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
} // namespace engrave::score

export namespace engrave::score {

//voicing modes to use
enum struct Voicing : signed char { INVALID = -1, AUTO = 0, ROOT_ONLY, CLOSE, DROP_2, SIX_NOTE, FOUR_NOTE, THREE_NOTE };

//duration to realize notes for
enum struct HDuration : signed char {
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
} // namespace engrave::score

export namespace engrave::score {

// Items of TieJumpPointList
// Stores information about an endpoint
struct JumpPointRef {
    NoteId list_owner;
    loia::String id;
    loia::u64 serial;
};

struct TieJumpPoint {
    inline loia::u64 serial() const noexcept { return serial_; }

    TieJumpPoint(Note *note, bool active, int idx, bool following_note);

    inline TieJumpPoint() {}

    Note *note() const;

    inline NoteId note_id() const noexcept { return note_; }

    Tie *end_tie() const;

    inline bool following_note() const { return following_note_; }

    inline const loia::String &id() const { return id_; }

    inline bool active() const { return active_; }

    void set_active(bool v);

    void change_active(bool v);

    // Stores the list that this end point belongs to. This is needed to find the start tie from an endpoint
    inline void set_jump_point_list(TieJumpPointList *jump_point_list) { jump_point_list_ = jump_point_list; }

    inline TieJumpPointList *jump_point_list() { return jump_point_list_; }

private:
    friend struct TieJumpPointList;
    loia::u64 serial_ = 0;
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

    inline Note *note() const noexcept { return note_; }

    inline void set_note(Note *note) noexcept { note_ = note; }

    inline void copy_from_for_tx(const TieJumpPointList &other, Note *owner) {
        note_ = owner;
        jump_points_.reserve(other.jump_points_.size());
        for (const auto &jp : other.jump_points_) {
            auto copy = loia::make_box<TieJumpPoint>(*jp);
            copy->set_jump_point_list(this);
            jump_points_.push_back(loia::move(copy));
        }
    }

    inline void rebind_owner(Note *owner) noexcept {
        note_ = owner;
        for (auto &jp : jump_points_) {
            jp->set_jump_point_list(this);
        }
    }

    TieJumpPoint *add(Note *target, bool active, int index, bool following);
    void clear();

    inline loia::usize size() const { return jump_points_.size(); }

    inline bool empty() const { return jump_points_.empty(); }

    Tie *start_tie() const;
    Score *owner_score() const;

    TieJumpPoint *find_jump_point(const loia::String &id);

    inline TieJumpPoint *resolve_point(const JumpPointRef &ref) {
        // Append-only until clear. The ordered point vector is its own serial index.
        loia::usize first = 0, end = jump_points_.size();
        while (first < end) {
            const auto mid = first + (end - first) / 2;
            auto *point = jump_points_[mid].get();
            if (point->serial() == ref.serial) return point->id() == ref.id ? point : nullptr;
            if (point->serial() < ref.serial)
                first = mid + 1;
            else
                end = mid;
        }
        return nullptr;
    }

    void toggle_jump_point(const loia::String &id);

    void add_tie_to_score(TieJumpPoint *jump_point);
    void remove_tie_from_score(TieJumpPoint *jump_point);

    inline loia::Vec<loia::Box<TieJumpPoint>>::iterator begin() { return jump_points_.begin(); }

    inline loia::Vec<loia::Box<TieJumpPoint>>::const_iterator begin() const { return jump_points_.begin(); }

    inline loia::Vec<loia::Box<TieJumpPoint>>::iterator end() { return jump_points_.end(); }

    inline loia::Vec<loia::Box<TieJumpPoint>>::const_iterator end() const { return jump_points_.end(); }

private:
    loia::Vec<loia::Box<TieJumpPoint>> jump_points_;
    Note *note_ = nullptr;
};
} // namespace engrave::score

export namespace engrave::score {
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

struct BoundarySegmentMoves {
    loia::Vec<const Segment *> remove;
    loia::Vec<const Segment *> to_next;
    loia::Vec<const Segment *> to_current;
};

BoundarySegmentMoves boundary_segment_moves(const Measure &measure, const Measure &next, bool rendered);

extern loia::Vec<const Measure *> find_following_repeat_measures(const Measure *measure, bool use_mm_rests = true);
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
} // namespace engrave::score

export namespace engrave::score {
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
    int fret = ::engrave::score::invalid_fret_index;
    int string = ::engrave::score::invalid_string_index;
    NoteHeadGroup head_group = NoteHeadGroup::HEAD_INVALID;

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
} // namespace engrave::score
