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

#include <loia/optional.h>
#include <loia/small_vec.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "draw/fontmetrics.h"
#include "engraving/internal/engravingfontsprovider.h"
#include "engravingitem.h"
#include "global/types/text_ops.h"
#include "property.h"

namespace mu::engraving {
struct TextBase;
struct TextBlock;
struct ValueTextFontParams;

inline constexpr double subscript_size = 0.6;
inline constexpr double subscript_offset = 0.5;    // of x-height
inline constexpr double superscript_offset = -0.9; // of x-height

enum class FrameType : char { NO_FRAME, RECTANGLE, CIRCLE };

enum class VerticalAlignment : signed char { ALIGN_UNDEFINED = -1, ALIGN_NORMAL, ALIGN_SUPER_SCRIPT, ALIGN_SUB_SCRIPT };

enum class FormatId : char { BOLD, ITALIC, UNDERLINE, STRIKE, VALIGN, FONT_SIZE, FONT_FAMILY };

using FormatValue = loia::Variant<loia::Monostate, bool, int, double, loia::String>;

struct CharFormat {
    CharFormat() = default;
    CharFormat(const CharFormat &) = default;
    CharFormat &operator=(const CharFormat &) = default;
    CharFormat(CharFormat &&) noexcept = default;
    CharFormat &operator=(CharFormat &&) noexcept = default;

    bool operator==(const CharFormat &cf) const;

    inline FontStyle style() const { return style_; }

    inline void set_style(FontStyle s) { style_ = s; }

    inline bool bold() const { return style_ & FontStyle::BOLD; }

    inline bool italic() const { return style_ & FontStyle::ITALIC; }

    inline bool underline() const { return style_ & FontStyle::UNDERLINE; }

    inline bool strike() const { return style_ & FontStyle::STRIKE; }

    inline void set_bold(bool val) { style_ = val ? style_ + FontStyle::BOLD : style_ - FontStyle::BOLD; }

    inline void set_italic(bool val) { style_ = val ? style_ + FontStyle::ITALIC : style_ - FontStyle::ITALIC; }

    inline void set_underline(bool val) { style_ = val ? style_ + FontStyle::UNDERLINE : style_ - FontStyle::UNDERLINE; }

    inline void set_strike(bool val) { style_ = val ? style_ + FontStyle::STRIKE : style_ - FontStyle::STRIKE; }

    inline VerticalAlignment valign() const { return valign_; }

    inline double font_size() const { return font_size_; }

    inline const loia::String &font_family() const { return font_family_; }

    inline void set_valign(VerticalAlignment val) { valign_ = val; }

    inline void set_font_size(double val) { font_size_ = val; }

    inline void set_font_family(const loia::String &val) { font_family_ = val; }

    FormatValue format_value(FormatId) const;
    void set_format_value(FormatId, const FormatValue &val);

private:

    FontStyle style_ = FontStyle::NORMAL;
    VerticalAlignment valign_ = VerticalAlignment::ALIGN_NORMAL;
    double font_size_ = 12.0;
    loia::String font_family_;
};

struct TextFragment {

public:
    mutable CharFormat format;
    PointF pos; // y is relative to TextBlock->y()
    mutable loia::String text;

    TextFragment() = default;
    TextFragment(const loia::String &s);
    TextFragment(const CharFormat &format, const loia::String &s);
    TextFragment(const TextFragment &) = default;
    TextFragment &operator=(const TextFragment &) = default;
    TextFragment(TextFragment &&) noexcept = default;
    TextFragment &operator=(TextFragment &&) noexcept = default;

    bool operator==(const TextFragment &f) const noexcept;

    TextFragment split(int column);
    muse::draw::Font font(const TextBase *) const;
    muse::draw::Font font(const ValueTextFontParams &params) const;
    double calculated_font_size(const TextBase *) const;
    double calculated_font_size(const ValueTextFontParams &params) const;
    int columns() const;
    void change_format(FormatId id, const FormatValue &data);

private:
    void resolve_fallback(muse::draw::Font::Type font_type, const muse::draw::FontMetrics &fm, loia::String &family) const;
};

using TextFragments = loia::SmallVec<TextFragment, 1>;

//    represents a block of formatted text

struct TextBlock {
    TextBlock() = default;

    inline bool operator==(const TextBlock &x) const noexcept { return fragments_ == x.fragments_; }

    inline const TextFragments &fragments() const { return fragments_; }

    inline TextFragments &fragments() { return fragments_; }

    inline const Shape &shape() const { return shape_; }

    inline Shape &shape() { return shape_; }

    inline RectF bounding_rect() const { return shape_.bbox(); }

    loia::usize columns() const;
    void insert(loia::usize column, const CharFormat &format, const loia::String &s);
    void append(const CharFormat &format, const loia::String &s);
    void insert_empty_fragment_if_needed(const CharFormat &format);
    void remove_empty_fragment();

    double xpos(loia::usize col, const TextBase *) const;
    const TextFragment *fragment(int col) const;
    TextFragments::iterator fragment(int column, int *rcol, int *ridx);

    inline double y() const { return y_; }

    inline void set_y(double val) { y_ = val; }

    inline double line_spacing() const { return line_spacing_; }

    inline void set_line_spacing(double val) { line_spacing_ = val; }

    inline bool eol() const { return eol_; }

    inline void set_eol(bool val) { eol_ = val; }

    void change_format(FormatId, const FormatValue &val, int start, int n);

private:
    TextFragments fragments_;
    double y_ = 0.0;
    double line_spacing_ = 0.0;
    Shape shape_;
    bool eol_ = false;
};

struct TextBase : EngravingItem {
private:

    M_PROPERTY2(bool, is_text_linked_to_master, set_text_linked_to_master, true)

public:

    ~TextBase();

    Text &operator=(const Text &) = delete;

    inline Align align() const { return align_; }

    inline void set_align(Align a) { align_ = a; }

    inline AlignH position() const { return position_; }

    inline void set_position(AlignH val) { position_ = val; }

    static inline loia::String plain_to_xml_text(const loia::String &s) { return muse::text_ops::xml_escape(s); }

    inline void set_plain_text(const loia::String &t) { set_xml_text(plain_to_xml_text(t)); }

    void set_xml_text(const loia::String &);
    void set_xml_text_impl(const loia::String &);

    inline void set_xml_text(const char *str) { set_xml_text(muse::text_ops::from_utf8(str)); }

    void check_custom_formatting(const loia::String &);
    loia::String xml_text() const;
    const loia::String &xml_text(loia::String &generated) const;
    loia::String plain_text() const;

    double line_spacing() const;
    double line_height() const;
    double base_line_impl() const;

    inline bool empty() const { return xml_text().empty(); }

    inline void clear() { set_xml_text(loia::String()); }

    FontStyle font_style() const;
    loia::String family() const;
    double size() const;

    void set_output_format(FormatId id, const FormatValue &value);

    void set_font_style(const FontStyle &val);
    void set_family(const loia::String &val);
    void set_size(const double &val);

    inline bool anchor_to_end_of_previous() const { return anchor_to_end_of_previous_; }

    inline void set_anchor_to_end_of_previous(bool v) { anchor_to_end_of_previous_ = v; }

    inline bool has_parent_segment() const { return ownership_parent() && parent()->is_segment(); }

    inline const Shape &high_res_shape() const { return ldata()->high_res_shape.value(); }

    friend struct TextBlock;
    friend struct TextFragment;

    static loia::String un_escape(loia::String s);
    static loia::String escape(loia::String s);

    loia::Vec<TextFragment> fragment_list() const; // for MusicXML formatted export

    muse::draw::Font font() const;
    muse::draw::FontMetrics font_metrics() const;

    bool is_property_linked_to_master_impl(Pid id) const;
    bool is_unlinked_from_master_impl() const;
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;
    PropertyValue property_default_with_style(Pid id, Sid sid) const;
    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    Sid get_property_style_impl(Pid) const;
    int get_property_flags_idx_impl(Pid id) const;
    void style_changed_impl();

    // helper functions
    inline bool has_frame() const { return frame_type_ != FrameType::NO_FRAME; }

    inline bool circle() const { return frame_type_ == FrameType::CIRCLE; }

    inline bool rectangle() const { return frame_type_ == FrameType::RECTANGLE; }

    inline TextStyleType text_style_type() const { return text_style_type_; }

    inline void set_text_style_type(TextStyleType id) { text_style_type_ = id; }

    void init_text_style_type(TextStyleType id);
    void init_text_style_type(TextStyleType id, bool preserve_different);
    void init_element_style_impl(const ElementStyle *);

    static const loia::String undefined_font_family;
    static const double undefined_font_size;

    inline bool bold() const { return font_style() & FontStyle::BOLD; }

    inline bool italic() const { return font_style() & FontStyle::ITALIC; }

    inline bool underline() const { return font_style() & FontStyle::UNDERLINE; }

    inline bool strike() const { return font_style() & FontStyle::STRIKE; }

    inline void set_bold(bool val) { set_font_style(val ? font_style() + FontStyle::BOLD : font_style() - FontStyle::BOLD); }

    inline void set_italic(bool val) { set_font_style(val ? font_style() + FontStyle::ITALIC : font_style() - FontStyle::ITALIC); }

    inline void set_underline(bool val) { set_font_style(val ? font_style() + FontStyle::UNDERLINE : font_style() - FontStyle::UNDERLINE); }

    inline void set_strike(bool val) { set_font_style(val ? font_style() + FontStyle::STRIKE : font_style() - FontStyle::STRIKE); }

    bool has_custom_formatting() const;

    inline FrameType frame_type() const { return frame_type_; }

    inline void set_frame_type(FrameType val) { frame_type_ = val; }

    inline double text_line_spacing() const { return text_line_spacing_; }

    inline void set_text_line_spacing(double val) { text_line_spacing_ = val; }

    inline Color bg_color() const { return bg_color_; }

    inline void set_bg_color(const Color &val) { bg_color_ = val; }

    inline Color frame_color() const { return frame_color_; }

    inline void set_frame_color(const Color &val) { frame_color_ = val; }

    inline Spatium frame_width() const { return frame_width_; }

    inline void set_frame_width(Spatium val) { frame_width_ = val; }

    inline Spatium padding_width() const { return padding_width_; }

    inline void set_padding_width(Spatium val) { padding_width_ = val; }

    inline Spatium frame_round() const { return frame_round_; }

    inline void set_frame_round(Spatium val) { frame_round_ = val; }

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Vec<TextBlock> blocks;
        bool layout_invalid = true;
        loia::Optional<AlignH> position;
        loia::Optional<AlignV> vertical_align;

        RectF frame;

        inline loia::usize rows() const { return blocks.size(); }

        inline const TextBlock &text_block(loia::usize i) const { return blocks[i]; }

        inline TextBlock &text_block(loia::usize i) { return blocks[i]; }

        ld_field<Shape> high_res_shape = {"[TextBase] highResShape", Shape()};
    };
    DECLARE_LAYOUTDATA_METHODS(TextBase)

    void create_blocks();
    // Source-only runs retain symbol IDs without loading or measuring glyphs.
    void create_blocks(LayoutData *ldata, bool source_only = false, const loia::String *display_text = nullptr) const;
    void layout_frame();
    void layout_frame(LayoutData *ldata) const;

    //! NOTE It can only be set for some types of text, see who has the setter.
    //! At the moment it's: Text, Jump, Marker
    inline bool layout_to_parent_width() const { return layout_to_parent_width_; }

    bool position_relative_to_notehead_rest() const;

    inline void set_voice_assignment(VoiceAssignment v) { voice_assignment_ = v; }

    inline VoiceAssignment voice_assignment() const { return voice_assignment_; }

    inline void set_direction(DirectionV v) { direction_ = v; }

    inline DirectionV direction() const { return direction_; }

    inline void set_center_between_staves(AutoOnOff v) { center_between_staves_ = v; }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    void gen_text();

    inline double symbol_size() const { return symbol_size_; }

    inline void set_symbol_size(double v) { symbol_size_ = v; }

    inline double symbol_scale() const { return symbol_scale_; }

    inline void set_symbol_scale(double v) { symbol_scale_ = v; }

    bool has_symbol_scale() const;

    inline bool has_symbol_size() const { return !has_symbol_scale(); }

    double spatium_scaling() const;

    inline double text_angle() const { return text_angle_; }

    inline void set_text_angle(double v) { text_angle_ = v; }

    PointF default_pos_impl() const;

protected:
    TextBase(const ElementType &type, EngravingObject *parent = 0, TextStyleType tid = TextStyleType::DEFAULT,
             ElementFlags = ElementFlag::NOTHING);
    TextBase(const ElementType &type, EngravingObject *parent, ElementFlags);
    TextBase(const TextBase &);
    TextBase(ElementType type, const TextBase &);

    bool prepare_format(const loia::String &token, CharFormat &format) const;

    template <typename Self>
    PropertyValue property_default_as(Pid id) const {
        const auto *self = static_cast<const Self *>(this);
        return self->Self::property_default_with_style(id, self->Self::get_property_style_impl(id));
    }

    template <typename Self>
    void reset_property_as(Pid pid) {
        reset_property_to_value_as<Self>(pid, property_default_as<Self>(pid));
    }

    template <typename Self>
    void init_element_style_as(const ElementStyle *ss) {
        init_text_element_style_with(
            ss, +[](TextBase &self, Pid pid, const PropertyValue &v) { return static_cast<Self &>(self).Self::set_property_impl(pid, v); });
    }

    bool layout_to_parent_width_ = false;

private:
    void init_text_element_style_with(const ElementStyle *ss, bool (*setter)(TextBase &, Pid, const PropertyValue &));
    loia::String gen_text(const LayoutData *ldata, bool source_only = false) const;

    loia::String strip_text(bool, bool, bool) const;

    void init_base_format();
    void set_format(FormatId id, const FormatValue &val);
    CharFormat fragments_format() const;

    Align align_;

    AlignH position_ = AlignH::LEFT;

    FrameType frame_type_ = FrameType::NO_FRAME;
    double text_line_spacing_ = 1.0;
    Color bg_color_;
    Color frame_color_;
    Spatium frame_width_;
    Spatium padding_width_;
    Spatium frame_round_;

    // there are two representations of text; only one
    // might be valid and the other can be constructed from it

    loia::String text_; // cached
    bool text_invalid_ = true;

    TextStyleType text_style_type_ = TextStyleType::DEFAULT; // text style id

    double symbol_size_ = 18.0;
    double symbol_scale_ = 1.0;

    CharFormat base_format_;

    VoiceAssignment voice_assignment_ = VoiceAssignment::ALL_VOICE_IN_INSTRUMENT;
    DirectionV direction_ = DirectionV::AUTO;
    AutoOnOff center_between_staves_ = AutoOnOff::AUTO;
    bool anchor_to_end_of_previous_ = false;

    double text_angle_ = 0.0;
};

inline TextBase *to_text_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_base());
    return static_cast<TextBase *>(e);
}

inline const TextBase *to_text_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text_base());
    return static_cast<const TextBase *>(e);
}

} // namespace mu::engraving
