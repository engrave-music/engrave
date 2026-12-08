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
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engraving/dom/guitarbend.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/tremolobar.h"
#include "types.h"

namespace mu::engraving {
struct TConv {
    TConv() = default;

    static loia::String to_xml(const loia::Vec<int> &v);
    static loia::Vec<int> from_xml(loia::StrView tag, const loia::Vec<int> &def);

    static loia::String to_xml(const loia::Vec<string_idx_t> &v);
    static loia::Vec<string_idx_t> from_xml(loia::StrView tag, const loia::Vec<string_idx_t> &def);

    static loia::StrView to_xml(ElementType v);
    static ElementType from_xml(loia::StrView tag, ElementType def, bool silent = false);

    static loia::String to_xml(AlignH v);
    static loia::String to_xml(AlignV v);
    static loia::String to_xml(Align v);
    static Align from_xml(loia::StrView str, Align def);
    static AlignH from_xml(loia::StrView str, AlignH def);
    static AlignV from_xml(loia::StrView str, AlignV def);

    static loia::String to_xml(OrnamentInterval interval);
    static OrnamentInterval from_xml(loia::StrView str, OrnamentInterval def);
    static IntervalStep from_xml(loia::StrView tag, IntervalStep def);
    static IntervalType from_xml(loia::StrView tag, IntervalType def);

    static loia::StrView to_xml(SymId v);
    static SymId from_xml(loia::StrView tag, SymId def);

    static loia::StrView to_xml(Orientation v);
    static Orientation from_xml(loia::StrView tag, Orientation def);

    static loia::StrView to_xml(SharedLabelOrientation v);
    static SharedLabelOrientation from_xml(loia::StrView tag, SharedLabelOrientation def);

    static loia::StrView to_xml(NoteHeadType v);
    static NoteHeadType from_xml(loia::StrView tag, NoteHeadType def);
    static loia::StrView to_xml(NoteHeadScheme v);
    static NoteHeadScheme from_xml(loia::StrView tag, NoteHeadScheme def);
    static loia::StrView to_xml(InstrumentLabelVisibility v);
    static InstrumentLabelVisibility from_xml(loia::StrView tag, InstrumentLabelVisibility def);
    static loia::StrView to_xml(NoteHeadGroup v);
    static NoteHeadGroup from_xml(loia::StrView tag, NoteHeadGroup def);

    static loia::StrView to_xml(ClefType v);
    static ClefType from_xml(loia::StrView tag, ClefType def);

    static SymId sym_id(DynamicType v);
    static DynamicType dynamic_type(SymId v);
    static DynamicType dynamic_type(loia::StrView string);
    static bool dynamic_valid(loia::StrView tag);
    static loia::StrView to_xml(DynamicType v);
    static DynamicType from_xml(loia::StrView tag, DynamicType def);
    static loia::StrView to_xml(DynamicSpeed v);
    static DynamicSpeed from_xml(loia::StrView tag, DynamicSpeed def);

    static loia::String to_xml(HookType v);
    static HookType from_xml(loia::StrView tag, HookType def);

    static loia::StrView to_xml(LineType v);
    static LineType from_xml(loia::StrView tag, LineType def);

    static loia::StrView to_xml(KeyMode v);
    static KeyMode from_xml(loia::StrView tag, KeyMode def);

    static loia::StrView to_xml(JianpuNumbering v);
    static JianpuNumbering from_xml(loia::StrView tag, JianpuNumbering def);

    static loia::StrView to_xml(Key v);
    static Key from_xml(loia::StrView tag, Key def);

    static loia::StrView to_xml(TextStyleType v);
    static TextStyleType from_xml(loia::StrView tag, TextStyleType def);

    static loia::StrView to_xml(ChangeMethod v);
    static ChangeMethod from_xml(loia::StrView tag, ChangeMethod def);
    static loia::FlatMap<int /*positionTick*/, int> easing_value_curve(const int ticks_duration, const int steps_count, const int amplitude,
                                                                       const ChangeMethod method);
    static loia::FlatMap<int /*positionTick*/, double> easing_value_curve(const int ticks_duration, const int steps_count,
                                                                          const double amplitude, const ChangeMethod method);

    static loia::String to_xml(const PitchValue &v);

    static loia::String to_xml(AccidentalRole v);
    static AccidentalRole from_xml(loia::StrView tag, AccidentalRole def);

    static loia::String to_xml(BeatsPerSecond v, int precision);
    static BeatsPerSecond from_xml(loia::StrView tag, BeatsPerSecond def);

    static loia::StrView to_xml(DurationType v);
    static DurationType from_xml(loia::StrView tag, DurationType def);

    static loia::StrView user_name(PlayingTechniqueType v);
    static loia::StrView to_xml(PlayingTechniqueType v);
    static PlayingTechniqueType from_xml(loia::StrView tag, PlayingTechniqueType def);

    static loia::StrView to_xml(GradualTempoChangeType v);
    static GradualTempoChangeType from_xml(loia::StrView tag, GradualTempoChangeType def);

    static loia::StrView to_xml(OrnamentStyle v);
    static OrnamentStyle from_xml(loia::StrView str, OrnamentStyle def);

    static loia::StrView to_xml(PlacementV v);
    static PlacementV from_xml(loia::StrView str, PlacementV def);
    static loia::StrView to_xml(PlacementH v);
    static PlacementH from_xml(loia::StrView str, PlacementH def);

    static loia::StrView to_xml(TextPlace v);
    static TextPlace from_xml(loia::StrView str, TextPlace def);

    static loia::StrView to_xml(DirectionV v);
    static DirectionV from_xml(loia::StrView str, DirectionV def);
    static loia::StrView to_xml(DirectionH v);
    static DirectionH from_xml(loia::StrView str, DirectionH def);

    static loia::StrView to_xml(LayoutBreakType v);
    static LayoutBreakType from_xml(loia::StrView str, LayoutBreakType def);

    static loia::StrView to_xml(VeloType v);
    static VeloType from_xml(loia::StrView str, VeloType def);

    static loia::StrView to_xml(BeamMode v);
    static BeamMode from_xml(loia::StrView str, BeamMode def);

    static loia::StrView to_xml(GlissandoStyle v);
    static GlissandoStyle from_xml(loia::StrView str, GlissandoStyle def);

    static loia::StrView to_xml(BarLineType v);
    static BarLineType from_xml(loia::StrView str, BarLineType def);

    static loia::StrView to_xml(TremoloType v);
    static TremoloType from_xml(loia::StrView str, TremoloType def);

    static loia::StrView to_xml(TremoloBarType v);
    static TremoloBarType from_xml(loia::StrView str, TremoloBarType def);

    static loia::StrView to_xml(BracketType v);
    static BracketType from_xml(loia::StrView str, BracketType def);

    static loia::StrView to_xml(ArpeggioType v);
    static ArpeggioType from_xml(loia::StrView tag, ArpeggioType def);

    static loia::String to_xml(EmbellishmentType v);
    static EmbellishmentType from_xml(loia::StrView tag, EmbellishmentType def);
    static loia::Vec<loia::String> embellishment_notes(EmbellishmentType v);
    static loia::usize embellishments_count();

    static loia::StrView to_xml(ChordLineType v);
    static ChordLineType from_xml(loia::StrView tag, ChordLineType def);

    static loia::StrView to_xml(GuitarBendType v);
    static GuitarBendType from_xml(loia::StrView tag, GuitarBendType def);

    static loia::StrView to_xml(NoteCaseType v);
    static NoteCaseType from_xml(loia::StrView tag, NoteCaseType def);

    static const loia::String &user_name(DrumNum v);

    static loia::StrView to_xml(GlissandoType v);
    static GlissandoType from_xml(loia::StrView tag, GlissandoType def);

    static loia::StrView to_xml(MarkerType v);
    static MarkerType from_xml(loia::StrView tag, MarkerType def);

    static loia::StrView to_xml(StaffGroup v);
    static StaffGroup from_xml(loia::StrView tag, StaffGroup def);

    static loia::StrView to_xml(StaffTypes v);
    static StaffTypes from_xml(loia::StrView tag, StaffTypes def);

    static loia::StrView to_xml(TrillType v);
    static TrillType from_xml(loia::StrView tag, TrillType def);

    static loia::StrView to_xml(VibratoType v);
    static VibratoType from_xml(loia::StrView tag, VibratoType def);

    static loia::String text(ArticulationTextType v);
    static loia::StrView to_xml(ArticulationTextType v);
    static ArticulationTextType from_xml(loia::StrView tag, ArticulationTextType def);

    static loia::StrView to_xml(LyricsSyllabic v);
    static LyricsSyllabic from_xml(loia::StrView tag, LyricsSyllabic def);

    static loia::StrView to_xml(LyricsDashSystemStart v);
    static LyricsDashSystemStart from_xml(loia::StrView tag, LyricsDashSystemStart def);

    static loia::StrView to_xml(TiePlacement interval);
    static TiePlacement from_xml(loia::StrView str, TiePlacement def);

    static loia::StrView to_xml(TieDotsPlacement placement);
    static TieDotsPlacement from_xml(loia::StrView str, TieDotsPlacement def);

    static loia::StrView to_xml(VoiceAssignment voice_appl);
    static VoiceAssignment from_xml(loia::StrView str, VoiceAssignment def);

    static loia::StrView to_xml(AutoOnOff auto_on_off);
    static AutoOnOff from_xml(loia::StrView str, AutoOnOff def);

    static loia::StrView to_xml(CapoParams::TransposeMode auto_on_off);
    static CapoParams::TransposeMode from_xml(loia::StrView str, CapoParams::TransposeMode def);

    static loia::StrView to_xml(PartialSpannerDirection v);
    static PartialSpannerDirection from_xml(loia::StrView str, PartialSpannerDirection def);

    static loia::StrView to_xml(TimeSigPlacement time_sig_pos);
    static TimeSigPlacement from_xml(loia::StrView str, TimeSigPlacement def);

    static loia::StrView to_xml(TimeSigStyle time_sig_style);
    static TimeSigStyle from_xml(loia::StrView str, TimeSigStyle def);

    static loia::StrView to_xml(TimeSigVSMargin time_sig_vs_margin);
    static TimeSigVSMargin from_xml(loia::StrView str, TimeSigVSMargin def);

    static loia::StrView to_xml(NoteSpellingType note_spelling_type);
    static NoteSpellingType from_xml(loia::StrView str, NoteSpellingType def);

    static loia::StrView to_xml(ChordStylePreset chord_style_preset);
    static ChordStylePreset from_xml(loia::StrView str, ChordStylePreset def);

    static loia::StrView to_xml(TappingHand tapping_hand);
    static TappingHand from_xml(loia::StrView str, TappingHand def);

    static loia::StrView to_xml(LHTappingSymbol lh);
    static LHTappingSymbol from_xml(loia::StrView str, LHTappingSymbol def);

    static loia::StrView to_xml(RHTappingSymbol rh);
    static RHTappingSymbol from_xml(loia::StrView str, RHTappingSymbol def);

    static loia::StrView to_xml(ParenthesesMode pm);
    static ParenthesesMode from_xml(loia::StrView str, ParenthesesMode def);

    static loia::String translated_user_name(RepeatPlayCountPreset v);
    static loia::StrView to_xml(RepeatPlayCountPreset repeat_preset);
    static RepeatPlayCountPreset from_xml(loia::StrView str, RepeatPlayCountPreset def);

    static loia::StrView to_xml(AutoCustomHide auto_on_off);
    static AutoCustomHide from_xml(loia::StrView str, AutoCustomHide def);

    static loia::StrView to_xml(MeasureNumberPlacement v);
    static MeasureNumberPlacement from_xml(loia::StrView str, MeasureNumberPlacement def);

    static loia::StrView to_xml(InstrumentNamesAlign v);
    static InstrumentNamesAlign from_xml(loia::StrView str, InstrumentNamesAlign def);

    static loia::StrView to_xml(InstrumentNamesFormat v);
    static InstrumentNamesFormat from_xml(loia::StrView str, InstrumentNamesFormat def);
};
} // namespace mu::engraving
