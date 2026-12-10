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

#include <loia/array.h>
#include <loia/expected.h>
#include <loia/optional.h>
#include <loia/str_view.h>

#include "../types/types.h"
#include "draw/types/painterpath.h"
#include "engravingitem.h"

namespace mu::engraving {
struct Factory;

struct Chord;
struct Note;

//---------------------------------------------------------
//   @@ ChordLine
///    bezier line attached to top note of a chord
///    implements fall, doit, plop, bend
//---------------------------------------------------------

struct ChordLine final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::CHORDLINE)

public:

    inline Chord *chord() const { return (Chord *) (ownership_parent()); }

    void set_chord_line_type(ChordLineType);

    inline ChordLineType chord_line_type() const { return chord_line_type_; }

    inline bool is_straight() const { return straight_; }

    inline void set_straight(bool straight) { straight_ = straight; }

    inline bool is_wavy() const { return wavy_; }

    inline void set_wavy(bool wavy) { wavy_ = wavy; }

    inline void set_length_x(double length) { length_x_ = length; }

    inline double length_x() const { return length_x_; }

    inline void set_length_y(double length) { length_y_ = length; }

    inline double length_y() const { return length_y_; }

    inline void set_modified(bool m) { modified_ = m; }

    inline bool modified() const { return modified_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid);

    inline bool is_to_the_left() const { return chord_line_type_ == ChordLineType::PLOP || chord_line_type_ == ChordLineType::SCOOP; }

    inline bool is_below() const { return chord_line_type_ == ChordLineType::SCOOP || chord_line_type_ == ChordLineType::FALL; }

    inline bool play_chord_line() const { return play_chord_line_; }

    inline void set_play_chord_line(bool val) { play_chord_line_ = val; }

    void set_note(Note *note);

    Note *note() const;

    inline NoteId note_id() const noexcept { return note_; }

    SymId wave_sym() const;

    struct LegacyAbsolutePath {
        PainterPath path;
    };

    const PainterPath &legacy_absolute_path() const;
    void read_legacy_absolute_path(const PainterPath &);

    // Physical drawing-unit sources, independent of the derived layout cache.
    inline bool has_source_offsets() const { return has_source_offsets_; }

    inline bool has_default_path() const { return !modified_ && (!has_source_offsets_ || source_offsets_ == loia::Array<PointF, 4>{}); }

    inline const loia::Array<PointF, 4> &source_offsets() const { return source_offsets_; }

    loia::Expected<void, loia::StrView> read_source_offsets(const loia::Array<PointF, 4> &xml, double unit);
    loia::Expected<loia::Array<PointF, 4>, loia::StrView> xml_source_offsets() const;
    PainterPath source_offset_path(double spatium, double mag) const;
    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);

    static constexpr loia::Array<Pid, 8> appearance_properties{
        Pid::COLOR,           Pid::VISIBLE, Pid::Z, Pid::SIZE_SPATIUM_DEPENDENT, Pid::CHORD_LINE_TYPE, Pid::CHORD_LINE_STRAIGHT,
        Pid::CHORD_LINE_WAVY, Pid::PATH};

    struct AppearanceState {
        loia::Array<PropertyValue, 8> values;
        loia::Array<PropertyFlags, 8> flags;
        bool linked;
        bool offsets;
        bool modified;
        double length_x;
        double length_y;
        loia::Array<PointF, 4> controls;
        bool legacy_path;
    };

    AppearanceState appearance_state() const;
    void restore_appearance(const AppearanceState &);

    struct LayoutData : public EngravingItem::LayoutData {
        muse::draw::PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(ChordLine)

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    ChordLine(DummyParentOr<Chord> parent);
    ChordLine(const ChordLine &);

    loia::Array<PointF, 4> offset_points(const loia::Array<PointF, 4> &, double spatium, double mag) const;
    void scale_offsets(double old_value, double new_value);
    bool has_source_offsets_ = false;
    loia::Array<PointF, 4> source_offsets_{};

    loia::Optional<LegacyAbsolutePath> legacy_path_;

    bool straight_ = false;
    bool wavy_ = false;

    ChordLineType chord_line_type_ = ChordLineType::NOTYPE;
    bool modified_ = false;
    double length_x_ = 0.0;
    double length_y_ = 0.0;
    bool play_chord_line_ = true;
    NoteId note_{};
};

inline ChordLine *to_chord_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_line());
    return static_cast<ChordLine *>(e);
}

inline const ChordLine *to_chord_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_line());
    return static_cast<const ChordLine *>(e);
}
} // namespace mu::engraving
