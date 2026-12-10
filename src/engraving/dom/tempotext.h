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

#include <loia/string.h>

#include "durationtype.h"
#include "measure.h"
#include "segment.h"
#include "textbase.h"

namespace mu::engraving {
enum class TempoTextType : signed char {
    NORMAL,
    A_TEMPO,
    TEMPO_PRIMO,
};

//-------------------------------------------------------------------
//   @@ TempoText
///    Tempo marker which determines the midi tempo.
//
//   @P tempo       float     tempo in quarter notes (crochets) per second
//   @P followText  bool      determine tempo from text
//-------------------------------------------------------------------

struct TempoText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::TEMPO_TEXT)

public:
    TempoText(DummyParentOr<Segment> parent);

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    inline Measure *measure() const { return to_measure(ownership_parent()->ownership_parent()); }

    inline TempoTextType tempo_text_type() const { return tempo_text_type_; }

    void set_tempo_text_type(TempoTextType);

    BeatsPerSecond tempo() const;
    double tempo_bpm() const;
    void set_tempo(BeatsPerSecond v);

    inline bool is_relative() const { return is_relative_; }

    inline void set_relative(double v) {
        is_relative_ = true;
        relative_ = v;
    }

    inline double relative_value() const { return relative_; }

    inline bool is_normal() const { return tempo_text_type_ == TempoTextType::NORMAL; }

    inline void set_normal() { set_tempo_text_type(TempoTextType::NORMAL); }

    inline bool is_a_tempo() const { return tempo_text_type_ == TempoTextType::A_TEMPO; }

    inline void set_a_tempo() { set_tempo_text_type(TempoTextType::A_TEMPO); }

    inline bool is_tempo_primo() const { return tempo_text_type_ == TempoTextType::TEMPO_PRIMO; }

    inline void set_tempo_primo() { set_tempo_text_type(TempoTextType::TEMPO_PRIMO); }

    inline bool play_tempo_text() const { return play_tempo_text_; }

    inline void set_play_tempo_text(bool v) { play_tempo_text_ = v; }

    inline bool follow_text() const { return follow_text_; }

    inline void set_follow_text(bool v) { follow_text_ = v; }

    void update_tempo();

    TDuration duration() const;

    static int find_tempo_duration(loia::StrView text, int &len, TDuration &dur);
    static loia::String duration2tempo_text_string(const TDuration dur);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);

    static constexpr double default_sym_size_ratio = 5.0 / 3.0;

protected:

    TempoTextType tempo_text_type_;
    BeatsPerSecond tempo_;     // beats per second
    bool follow_text_ = false; // parse text to determine tempo
    bool play_tempo_text_ = true;
    double relative_ = 0.0;
    bool is_relative_ = false;
    bool align_right_of_rehearsal_mark_ = true;
};

inline TempoText *to_tempo_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tempo_text());
    return static_cast<TempoText *>(e);
}

inline const TempoText *to_tempo_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tempo_text());
    return static_cast<const TempoText *>(e);
}
} // namespace mu::engraving
