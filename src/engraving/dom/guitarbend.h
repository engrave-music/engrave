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

#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>

#include "draw/types/painterpath.h"
#include "engravingitem.h"
#include "line.h"
#include "property.h"
#include "valuetext.h"

namespace mu::engraving {
struct Note;
struct WhammyBar;

enum class GuitarBendType : unsigned char {
    BEND,
    PRE_BEND,
    GRACE_NOTE_BEND,
    SLIGHT_BEND,

    DIVE,
    PRE_DIVE,
    DIP,
    SCOOP,
};

enum class GuitarBendShowHoldLine : unsigned char {
    AUTO,
    SHOW,
    HIDE,
};

struct GuitarBendSegmentData : LineSegmentDataBase {
    PointF vertex_point;
    PointF vertex_point_off;
    muse::draw::PainterPath path;
    PolygonF arrow;
    loia::Optional<ValueTextData> bend_text;
};

struct GuitarBendHoldSegmentData : LineSegmentDataBase {
    static constexpr loia::u32 no_bend_segment = ~loia::u32{0};
    SymIdList sym_ids;
    double dash_length = 3.0;
    loia::u32 start_bend_seg_idx = no_bend_segment;
    loia::u32 end_bend_seg_idx = no_bend_segment;
};

struct GuitarBend final : SLine {
private:
    DECLARE_CLASSOF(ElementType::GUITAR_BEND)

    M_PROPERTY2(DirectionV, direction, set_direction, DirectionV::AUTO)
    M_PROPERTY2(int, bend_amount_in_quarter_tones, set_bend_amount_in_quarter_tones, 4)
    M_PROPERTY2(GuitarBendShowHoldLine, show_hold_line, set_show_hold_line, GuitarBendShowHoldLine::AUTO)
    M_PROPERTY2(float, start_time_factor, set_start_time_factor, 0.f)
    M_PROPERTY2(float, end_time_factor, set_end_time_factor, 1.f)

public:
    GuitarBend(EngravingObject *parent);
    GuitarBend(const GuitarBend &);
    ~GuitarBend();

    Note *start_note() const;
    Note *start_note_of_chain() const;

    Note *end_note() const;
    void change_bend_amount(int bend_amount, int start_bend_amount);
    void set_end_note_pitch(int pitch, int quarter_tone_offset);

    bool is_release_bend() const;
    bool is_full_release() const;
    bool angled_pre_bend() const;
    bool is_dive() const;
    bool is_full_release_dive() const;

    static void fix_notes_fretting_for_grace_bend(Note *grace, Note *main);
    static void fix_notes_fretting_for_standard_bend(Note *start_note, Note *end_note);
    static Note *create_end_note(Note *start_note, GuitarBendType bend_type = GuitarBendType::BEND);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    static constexpr int slack_bend_amount = -33;
    // Semantic normalization suppresses the display text/geometry refresh.
    void compute_bend_amount(bool display = true);
    int tot_bend_amount_including_preceding_bends() const;
    void compute_bend_text();
    void compute_is_invalid_or_needs_warning();

    inline bool is_invalid() const { return is_invalid_; }

    inline bool is_borderline_unplayable() const { return is_borderline_unplayable_; }

    GuitarBend *overlapping_bend_or_dive() const;

    GuitarBend *find_preceding_bend() const;
    GuitarBend *find_following_pre_bend_or_dive() const;
    WhammyBar *find_overlapping_whammy_bar(Fraction start_tick, Fraction end_tick) const;

    void update_hold_line();

    inline bool has_hold_line() const { return is_layout_data_current() && ldata()->has_hold_line; }

    double line_width() const;
    double hold_line_width() const;

    const loia::Vec<GuitarBendSegmentData> &bend_segments() const;
    GuitarBendSegmentData *bend_segment_at(loia::usize idx);
    const GuitarBendSegmentData *bend_segment_at(loia::usize idx) const;
    GuitarBendSegmentData *front_bend_segment();
    const GuitarBendSegmentData *front_bend_segment() const;
    GuitarBendSegmentData *back_bend_segment();
    const GuitarBendSegmentData *back_bend_segment() const;

    const loia::Vec<GuitarBendHoldSegmentData> &hold_segments() const;
    GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx);
    const GuitarBendHoldSegmentData *hold_segment_at(loia::usize idx) const;
    GuitarBendHoldSegmentData *front_hold_segment();
    const GuitarBendHoldSegmentData *front_hold_segment() const;
    GuitarBendHoldSegmentData *back_hold_segment();
    const GuitarBendHoldSegmentData *back_hold_segment() const;

    void move_hold_segment_to_system(loia::u32 seg_idx, System *s);
    void fixup_hold_segments(loia::u32 target_number);
    void erase_hold_segments();
    void detach_hold_segments();
    bool hold_either_end_visible() const;

    inline DirectionV dive_tab_pos() const { return dive_tab_pos_; }

    inline void set_dive_tab_pos(DirectionV v) { dive_tab_pos_ = v; }

    static void adapt_bends_from_tab_to_standard_staff(const Staff *staff);

    inline GuitarBendType bend_type() const { return bend_type_; }

    void set_bend_type(GuitarBendType t);

    inline VibratoType dip_vibrato_type() const { return dip_vibrato_type_; }

    inline void set_dip_vibrato_type(VibratoType v) { dip_vibrato_type_ = v; }

    inline bool is_slack() const { return is_slack_; }

    inline void set_is_slack(bool v) { is_slack_ = v; }

    inline loia::Optional<float> target_time_factor() const { return target_time_factor_; }

    void set_target_time_factor(float v);

    struct LayoutData : public SLine::LayoutData {
    public:
        loia::Vec<GuitarBendSegmentData> bend_segments;

        bool has_hold_line = false;
        Fraction hold_tick = Fraction(-1, 1);
        Fraction hold_ticks = Fraction(0, 1);
        Note *hold_start_note = nullptr;
        Note *hold_end_note = nullptr;
        Color hold_color;
        Spatium hold_line_width = 0.15_sp;
        LineType hold_line_style = LineType::DASHED;
        double hold_dash_line_len = 5.0;
        double hold_dash_gap_len = 5.0;
        bool hold_visible = true;
        bool hold_autoplace = true;
        int hold_z = -1;
        loia::Vec<GuitarBendHoldSegmentData> hold_segments;

        ~LayoutData() noexcept;

        inline bool up() const { return up_; }

        inline void set_up(bool v) { up_ = v; }

        inline bool is_inside() const { return is_inside_; }

        inline void set_is_inside(bool v) { is_inside_ = v; }

        inline const loia::String &bend_digit() const { return bend_digit_; }

        inline void set_bend_digit(const loia::String &s) { bend_digit_ = s; }

        inline const loia::FlatSet<int> &dive_levels() const { return dive_levels_; }

        inline void reset_dive_levels() { dive_levels_.clear(); }

        inline void set_dive_levels(const loia::FlatSet<int> &v) { dive_levels_ = v; }

        inline bool above_staff() const { return above_staff_; }

        inline void set_above_staff(bool v) { above_staff_ = v; }

    private:
        bool up_ = true;
        bool is_inside_ = false;
        loia::String bend_digit_;
        loia::FlatSet<int> dive_levels_;
        bool above_staff_ = false;
    };
    DECLARE_LAYOUTDATA_METHODS(GuitarBend)

private:
    GuitarBendType bend_type_ = GuitarBendType::BEND;
    bool is_invalid_ = false;
    bool is_borderline_unplayable_ = false;
    DirectionV dive_tab_pos_ = DirectionV::AUTO;
    VibratoType dip_vibrato_type_ = VibratoType::NONE;
    bool is_slack_ = false;
    loia::Optional<float> target_time_factor_;
};

inline GuitarBend *to_guitar_bend(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_guitar_bend());
    return static_cast<GuitarBend *>(e);
}

inline const GuitarBend *to_guitar_bend(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_guitar_bend());
    return static_cast<const GuitarBend *>(e);
}
} // namespace mu::engraving
