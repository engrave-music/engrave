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

#include <loia/limits.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "chordlist.h"
#include "draw/types/font.h"
#include "ownedptr.h"
#include "parenthesis.h"
#include "pitchspelling.h"
#include "realizedharmony.h"
#include "score.h"
#include "textbase.h"

namespace mu::engraving {
struct ChordDescription;
struct FretDiagram;
struct ParsedChord;
struct Score;

enum class HarmonyType : unsigned char { STANDARD, ROMAN, NASHVILLE };

enum class HarmonyRenderItemType : unsigned char { TEXT, PAREN };

struct HarmonyRenderItemCommon {
    HarmonyRenderItemCommon() noexcept = default;

    inline HarmonyRenderItemCommon(bool align, double input_x, double input_y) noexcept : h_align_(align), pos_(input_x, input_y) {}

    inline PointF pos() const noexcept { return pos_ + offset_; }

    inline double x() const noexcept { return pos_.x(); }

    inline double y() const noexcept { return pos_.y(); }

    inline void movex(double v) noexcept { pos_.rx() += v; }

    inline void movey(double v) noexcept { pos_.ry() += v; }

    inline void setx(double v) noexcept { pos_.rx() = v; }

    inline void sety(double v) noexcept { pos_.ry() = v; }

    inline void set_offset(const PointF &p) noexcept { offset_ = p; }

    inline bool align() const noexcept { return h_align_; }

private:
    bool h_align_ = true;
    PointF offset_; // Offset for placing within the TextBase.
    PointF pos_;    // Position of segments relative to Harmony position
};

struct ChordSymbolParen : HarmonyRenderItemCommon {
    inline ChordSymbolParen(DirectionH dir, bool h_align, double input_x, double input_y) noexcept
        : HarmonyRenderItemCommon(h_align, input_x, input_y) {
        paren.direction = dir;
        paren.generated = true;
    }

    ChordSymbolParen(const ChordSymbolParen &) = default;
    ChordSymbolParen &operator=(const ChordSymbolParen &) = default;
    ChordSymbolParen(ChordSymbolParen &&) noexcept = default;
    ChordSymbolParen &operator=(ChordSymbolParen &&) noexcept = default;
    ~ChordSymbolParen() noexcept = default;

    inline RectF bounding_rect() const { return paren.bbox(); }

    inline RectF tight_bounding_rect() const { return paren.bbox(); }

    double top = loia::max_value<double>();
    double bottom = -loia::max_value<double>();
    double closing_paren_pos = -loia::max_value<double>();

    ParenthesisData paren;

    inline double height() const { return paren.bbox().height(); }

    inline double left_padding() const noexcept { return paren.direction == DirectionH::LEFT ? outer_padding : inner_padding; }

    inline double right_padding() const noexcept { return paren.direction == DirectionH::LEFT ? inner_padding : outer_padding; }

    inline HarmonyRenderItemType type() const noexcept { return HarmonyRenderItemType::PAREN; }

private:
    static constexpr double inner_padding = 0.05;
    static constexpr double outer_padding = 0.1;
};

struct TextSegment : HarmonyRenderItemCommon {
    double width() const;
    double cap_height() const;
    RectF bounding_rect() const;
    RectF tight_bounding_rect() const;

    inline void set_text(const loia::String &t) { text_ = t; }

    inline const loia::String &text() const noexcept { return text_; }

    inline const muse::draw::Font &font() const noexcept { return font_; }

    void set_font(const muse::draw::Font &f);

    inline double left_padding() const noexcept { return 0.0; }

    inline double right_padding() const noexcept { return 0.0; }

    inline double height() const { return tight_bounding_rect().height(); }

    inline HarmonyRenderItemType type() const noexcept { return HarmonyRenderItemType::TEXT; }

    inline TextSegment(const loia::String &s, const muse::draw::Font &f, double input_x, double input_y, bool align)
        : HarmonyRenderItemCommon(align, input_x, input_y) {
        set_text(s);
        set_font(f);
    }

private:
    muse::draw::Font font_;
    loia::String text_;
};

struct HarmonyRenderItem {
    using trivially_relocatable_self = HarmonyRenderItem;
    using Payload = loia::Variant<TextSegment, ChordSymbolParen>;

    inline HarmonyRenderItem(TextSegment seg) noexcept : payload_(loia::move(seg)) {}

    inline HarmonyRenderItem(ChordSymbolParen paren) noexcept : payload_(loia::move(paren)) {}

    HarmonyRenderItem(const HarmonyRenderItem &) = delete;
    HarmonyRenderItem &operator=(const HarmonyRenderItem &) = delete;
    HarmonyRenderItem(HarmonyRenderItem &&) noexcept = default;
    HarmonyRenderItem &operator=(HarmonyRenderItem &&) noexcept = default;
    ~HarmonyRenderItem() noexcept = default;

    inline PointF pos() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.pos(); }, payload_);
    }

    inline double x() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.x(); }, payload_);
    }

    inline double y() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.y(); }, payload_);
    }

    inline void movex(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.movex(v); }, payload_);
    }

    inline void movey(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.movey(v); }, payload_);
    }

    inline void setx(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.setx(v); }, payload_);
    }

    inline void sety(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.sety(v); }, payload_);
    }

    inline void set_offset(const PointF &p) noexcept {
        loia::visit([&p](auto &item) noexcept { item.set_offset(p); }, payload_);
    }

    inline bool align() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.align(); }, payload_);
    }

    inline double height() const {
        return loia::visit([](const auto &item) { return item.height(); }, payload_);
    }

    inline RectF bounding_rect() const {
        return loia::visit([](const auto &item) { return item.bounding_rect(); }, payload_);
    }

    inline RectF tight_bounding_rect() const {
        return loia::visit([](const auto &item) { return item.tight_bounding_rect(); }, payload_);
    }

    inline double left_padding() const {
        return loia::visit([](const auto &item) { return item.left_padding(); }, payload_);
    }

    inline double right_padding() const {
        return loia::visit([](const auto &item) { return item.right_padding(); }, payload_);
    }

    inline HarmonyRenderItemType type() const noexcept { return static_cast<HarmonyRenderItemType>(payload_.index()); }

    inline TextSegment *as_text() noexcept { return loia::get_if<TextSegment>(&payload_); }

    inline const TextSegment *as_text() const noexcept { return loia::get_if<TextSegment>(&payload_); }

    inline ChordSymbolParen *as_paren() noexcept { return loia::get_if<ChordSymbolParen>(&payload_); }

    inline const ChordSymbolParen *as_paren() const noexcept { return loia::get_if<ChordSymbolParen>(&payload_); }

    inline Payload &payload() noexcept { return payload_; }

    inline const Payload &payload() const noexcept { return payload_; }

private:
    Payload payload_;
};

struct HarmonyRenderItems {
    using trivially_relocatable_self = HarmonyRenderItems;

    HarmonyRenderItems() noexcept = default;
    HarmonyRenderItems(const HarmonyRenderItems &) = delete;
    HarmonyRenderItems &operator=(const HarmonyRenderItems &) = delete;
    HarmonyRenderItems(HarmonyRenderItems &&) noexcept = default;
    HarmonyRenderItems &operator=(HarmonyRenderItems &&) noexcept = default;
    ~HarmonyRenderItems() noexcept = default;

    inline const loia::Vec<HarmonyRenderItem> &value() const noexcept { return items_; }

    inline loia::Vec<HarmonyRenderItem> &mut_value() noexcept { return items_; }

    inline const loia::Vec<HarmonyRenderItem> &operator()() const noexcept { return items_; }

    inline bool empty() const noexcept { return items_.empty(); }

    inline loia::usize size() const noexcept { return items_.size(); }

    inline HarmonyRenderItem &front() noexcept { return items_.front(); }

    inline const HarmonyRenderItem &front() const noexcept { return items_.front(); }

    inline HarmonyRenderItem &back() noexcept { return items_.back(); }

    inline const HarmonyRenderItem &back() const noexcept { return items_.back(); }

    inline HarmonyRenderItem &operator[](loia::usize i) noexcept { return items_[i]; }

    inline const HarmonyRenderItem &operator[](loia::usize i) const noexcept { return items_[i]; }

    inline auto begin() noexcept { return items_.begin(); }

    inline auto end() noexcept { return items_.end(); }

    inline auto begin() const noexcept { return items_.begin(); }

    inline auto end() const noexcept { return items_.end(); }

    void clear() noexcept;
    void push(HarmonyRenderItem item);
    void append(HarmonyRenderItems &&source);

private:
    loia::Vec<HarmonyRenderItem> items_;
};

struct HDegree;

//---------------------------------------------------------
//   @@ HarmonyInfo
//      Contains all identifying information for a chord. The Harmony DOM class can have many of these
//      as polychords
//
//   @P bassTpc_       int             bass note as "tonal pitch class"
//   @P rootTpc_       int             root note as "tonal pitch class"
//   @P id_            int             harmony identifier
//   @P textName_      String          plaintext representation of chord
//   @P parsedChord_   ParsedChord*    parsed representation of the plaintext chord
//---------------------------------------------------------

struct HarmonyInfo {
    inline HarmonyInfo(int id, int root_tpc, int bass_tpc, loia::String text_name, ParsedChord *pc, Score *score)
        : id_(id), root_tpc_(root_tpc), bass_tpc_(bass_tpc), text_name_(text_name), parsed_chord_(pc), score_(score) {}

    inline HarmonyInfo(Score *score) : score_(score) {}

    HarmonyInfo(const HarmonyInfo &h);
    ~HarmonyInfo();

    inline int id() const { return id_; }

    inline void set_id(int v) { id_ = v; }

    inline int root_tpc() const { return root_tpc_; }

    inline void set_root_tpc(int v) { root_tpc_ = v; }

    inline int bass_tpc() const { return bass_tpc_; }

    inline void set_bass_tpc(int v) { bass_tpc_ = v; }

    inline loia::String text_name() const { return text_name_; }

    inline void set_text_name(const loia::String &v) { text_name_ = v; }

    inline ChordList *chord_list() const { return score_ ? score_->chord_list() : nullptr; }

    const ChordDescription *descr() const;
    const ChordDescription *descr(const loia::String &, const ParsedChord *pc = 0) const;
    const ChordDescription *get_description();
    const ChordDescription *get_description(const loia::String &, const ParsedChord *pc = 0);
    const ChordDescription *generate_description();

    inline void set_parsed_chord(ParsedChord *v) { parsed_chord_ = v; }

    inline ParsedChord *parsed_chord() const { return parsed_chord_; }

    ParsedChord *get_parsed_chord();

    bool has_modifiers() const;

private:
    int id_ = -1;                     // >0 = id of matched chord from chord list, if applicable
                                      // -1 = invalid chord
                                      // <-10000 = private id of generated chord or matched chord with no id
    int root_tpc_ = Tpc::TPC_INVALID; // root note for chord
    int bass_tpc_ = Tpc::TPC_INVALID; // bass note or chord bass; used for "slash" chords
                                      // or notation of bass note in chord

    loia::String text_name_;              // name recognized from chord list, read from score file, or constructed from imported source
                                          // Also stores the whole RNA string to be rendered
    ParsedChord *parsed_chord_ = nullptr; // parsed form of chord
    Score *score_ = nullptr;
};

//---------------------------------------------------------
//   @@ Harmony
//      This DOM class represents the chord symbol in the score. It contains the necessary information to
//      layout standard chords and polychords
//---------------------------------------------------------

struct Harmony final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::HARMONY)

public:
    Harmony(EngravingObject *parent = 0); // Segment or FretDiagram
    Harmony(const Harmony &);
    ~Harmony();

    inline void clear_dom_links_for_rollback() noexcept {
        realized_harmony_.set_harmony(nullptr);
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline void rebind_realized_harmony_after_restore() noexcept { realized_harmony_.set_harmony(this); }

    int id() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED

    inline bool play() const { return play_; }

    inline void set_bass_case(NoteCaseType c) { bass_case_ = c; }

    inline NoteCaseType bass_case() const { return bass_case_; }

    inline void set_root_case(NoteCaseType c) { root_case_ = c; }

    inline NoteCaseType root_case() const { return root_case_; }

    Segment *get_parent_seg() const;
    FretDiagram *get_parent_fret_diagram() const;
    Harmony *find_next() const;
    Harmony *find_prev() const;
    Fraction ticks_till_next(int utick, bool stop_at_measure_end = false) const;

    RealizedHarmony &realized_harmony();
    const RealizedHarmony &get_realized_harmony() const;

    bool is_playable_impl() const;

    bool is_realizable() const;
    bool is_in_fret_box() const;

    int bass_tpc() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED
    int root_tpc() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED
    void add_degree(const HDegree &d);
    const loia::Vec<HDegree> &degree_list() const;

    inline HarmonyType harmony_type() const { return harmony_type_; }

    void set_harmony_type(HarmonyType val);

    const ParsedChord *parsed_form() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED

    void after_read();
    void render();

    inline bool is_polychord() const { return chords_.size() > 1; }

    inline const loia::Vec<HarmonyInfo *> chords() const { return chords_; }

    inline void add_chord(HarmonyInfo *info) { chords_.push_back(info); }

    bool has_modifiers() const;

    struct DisplayAction {
        enum class Kind { TEXT, SET, COMMAND, RESET, NOMINAL_ADJUST, PAREN };
        Kind kind = Kind::TEXT;
        RenderAction command;
        loia::String text;
        int font_idx = 0;
        double scale = 1.0;
        bool literal = false;
    };

    // Retain positioning commands for layout while deriving all text from source.
    loia::String display_name(loia::Vec<loia::Vec<DisplayAction>> *chords = nullptr) const;
    loia::String display_text() const;
    loia::String harmony_name() const;

    double base_line_impl() const;
    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);
    void set_harmony(const loia::String &s);

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    double mag_impl() const;

    inline double bass_scale() const { return bass_scale_; }

    inline void set_bass_scale(double v) { bass_scale_ = v; }

    void set_color_impl(const Color &color);

    inline bool do_not_stack_modifiers() const { return do_not_stack_modifiers_; }

    NoteCaseType root_render_case(HarmonyInfo *info) const;
    NoteCaseType bass_render_case() const;

    inline FontStyle font_style_impl() const { return font_style_; }

    inline loia::String family_impl() const { return font_family_; }

    inline double size_impl() const { return font_size_; }

    inline void set_font_style_impl(const FontStyle &val) { font_style_ = val; }

    inline void set_family_impl(const loia::String &val) { font_family_ = val; }

    inline void set_size_impl(const double &val) { font_size_ = val; }

    struct LayoutData : public TextBase::LayoutData {
        ld_field<double> harmony_height = {"[Harmony] harmonyHeight", 0.0}; // used for calculating the height is frame while editing.
        ld_field<loia::Vec<LineF>> polychord_divider_lines = {"[Harmony] polychordDividerLine", loia::Vec<LineF>()};
        ld_field<double> polychord_divider_offset = {"[Harmony] polychordDividerOffset", 0.0};
        ld_field<double> baseline = {"[Harmony] baseline", 0.0};
        ld_field<loia::Vec<muse::draw::Font>> font_list = "[Harmony] fontList"; // temp values used in render()
        HarmonyRenderItems render_item_list;
    };
    DECLARE_LAYOUTDATA_METHODS(Harmony)

private:
    friend struct PropertyDispatch;

    loia::Vec<HarmonyInfo *> chords_;

    const loia::Vec<const ChordDescription *> parse_harmony(const loia::String &s, bool syntax_only = false);
    const ChordDescription *parse_single_harmony(const loia::String &s, HarmonyInfo *info, bool syntax_only = false);

    Sid get_property_style_impl(Pid) const;

    Harmony *find_in_seg(Segment *seg) const;

    bool is_misspelled_ = false;                       // show spell check warning
    HarmonyType harmony_type_ = HarmonyType::STANDARD; // used to control rendering, transposition, export, etc.

    mutable RealizedHarmony realized_harmony_; // the realized harmony used for playback

    loia::Vec<HDegree> degree_list_;

    bool play_ = true; // whether or not to play back the harmony
    bool do_not_stack_modifiers_ = false;

    NoteCaseType root_case_ = NoteCaseType::AUTO;
    NoteCaseType bass_case_ = NoteCaseType::AUTO; // case as typed

    double bass_scale_ = 1.0;

    // Overridden textbase properties to apply to whole item
    double font_size_ = 10.0;
    loia::String font_family_ = "";
    FontStyle font_style_;
};

inline Harmony *to_harmony(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmony());
    return static_cast<Harmony *>(e);
}

inline const Harmony *to_harmony(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmony());
    return static_cast<const Harmony *>(e);
}
} // namespace mu::engraving
