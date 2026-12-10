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

#include <loia/assert.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "../types/symid.h"
#include "../types/types.h"
#include "global/logstream.h"
#include "global/types/text_ops.h"

namespace mu::engraving {
struct Groups;
struct TDuration;

enum class PType : unsigned char {
    UNDEFINED = 0,
    // Base
    BOOL,
    INT,
    INT_VEC, // loia::Vec<int>
    SIZE_T,  // size_t
    REAL,
    STRING,

    // Geometry
    POINT, // point units, value saved as absolute or spatium depending on EngravingItem->sizeIsSpatiumDependent()
    SIZE,
    DRAW_PATH,
    SCALE,
    SPATIUM,
    ABSOLUTE,
    PAIR_REAL,

    // Draw
    SYMID,
    COLOR,
    ORNAMENT_STYLE,
    ORNAMENT_INTERVAL,
    ORNAMENT_SHOW_ACCIDENTAL,
    GLISS_STYLE,
    GLISS_TYPE,

    // Layout
    ALIGN,
    ALIGN_H,
    PLACEMENT_V,
    PLACEMENT_H,
    TEXT_PLACE,
    DIRECTION_V,
    DIRECTION_H,
    ORIENTATION,
    SHARED_LABEL_ORIENTATION,
    BEAM_MODE,
    ACCIDENTAL_ROLE,
    TIE_PLACEMENT,
    TIE_DOTS_PLACEMENT,

    TIMESIG_PLACEMENT,
    TIMESIG_STYLE,
    TIMESIG_MARGIN,
    NOTE_SPELLING_TYPE,
    CHORD_PRESET_TYPE,
    PARENTHESES_MODE,
    PLAY_COUNT_PRESET,

    // Sound
    FRACTION,
    DURATION_TYPE_WITH_DOTS,
    CHANGE_METHOD,
    PITCH_VALUES,
    TEMPO,

    // Types
    LAYOUTBREAK_TYPE,
    VELO_TYPE,
    BARLINE_TYPE,
    NOTEHEAD_TYPE,
    NOTEHEAD_SCHEME,
    NOTEHEAD_GROUP,
    CLEF_TYPE,
    CLEF_TO_BARLINE_POS,
    DYNAMIC_TYPE,
    DYNAMIC_SPEED,
    LINE_TYPE,
    HOOK_TYPE,
    KEY_MODE,
    KEY,
    JIANPU_NUMBERING,
    TEXT_STYLE,
    PLAYTECH_TYPE,
    TEMPOCHANGE_TYPE,
    SLUR_STYLE_TYPE,
    NOTELINE_PLACEMENT_TYPE,
    LYRICS_DASH_SYSTEM_START_TYPE,
    PARTIAL_SPANNER_DIRECTION,
    MARKER_TYPE,

    LH_TAPPING_SYMBOL,
    RH_TAPPING_SYMBOL,
    VIBRATO_LINE_TYPE,

    VOICE_ASSIGNMENT,
    AUTO_ON_OFF,

    AUTO_CUSTOM_HIDE,

    MEASURE_NUMBER_PLACEMENT,
    CAPO_TRANSPOSE_MODE,

    INSTRUMENT_NAMES_ALIGN,
    INSTRUMENT_NAMES_FORMAT,
    INSTRUMENT_LABEL_VISIBILITY,

    // Other
    GROUPS,
};

struct PropertyValue {
    PropertyValue() noexcept = default;

    PropertyValue(const PropertyValue &) = default;

    inline PropertyValue &operator=(const PropertyValue &v) {
        if (this != &v) {
            PropertyValue copy(v);
            *this = loia::move(copy);
        }
        return *this;
    }

    inline PropertyValue(PropertyValue &&v) noexcept : type_(v.type_), data_(loia::move(v.data_)) { v.type_ = PType::UNDEFINED; }

    inline PropertyValue &operator=(PropertyValue &&v) noexcept {
        if (this != &v) {
            data_ = loia::move(v.data_);
            type_ = v.type_;
            v.type_ = PType::UNDEFINED;
        }
        return *this;
    }

    // Base
    inline PropertyValue(bool v) : type_(PType::BOOL), data_(make_data<bool>(v)) {}

    inline PropertyValue(int v) : type_(PType::INT), data_(make_data<int>(v)) {}

    inline PropertyValue(const loia::Vec<int> &v) : type_(PType::INT_VEC), data_(make_data<loia::Vec<int>>(v)) {}

    inline PropertyValue(loia::usize v) : type_(PType::SIZE_T), data_(make_data<loia::usize>(v)) {}

    inline PropertyValue(double v) : type_(PType::REAL), data_(make_data<double>(v)) {}

    inline PropertyValue(const char *v) : type_(PType::STRING), data_(make_data<loia::String>(muse::text_ops::from_utf8(v))) {}

    inline PropertyValue(const loia::String &v) : type_(PType::STRING), data_(make_data<loia::String>(v)) {}

    // Geometry
    inline PropertyValue(const PointF &v) : type_(PType::POINT), data_(make_data<PointF>(v)) {}

    inline PropertyValue(const PairF &v) : type_(PType::PAIR_REAL), data_(make_data<PairF>(v)) {}

    inline PropertyValue(const SizeF &v) : type_(PType::SIZE), data_(make_data<SizeF>(v)) {}

    inline PropertyValue(const PainterPath &v) : type_(PType::DRAW_PATH), data_(make_data<PainterPath>(v)) {}

    inline PropertyValue(const ScaleF &v) : type_(PType::SCALE), data_(make_data<ScaleF>(v)) {}

    inline PropertyValue(const Spatium &v) : type_(PType::SPATIUM), data_(make_data<Spatium>(v)) {}

    // Draw
    inline PropertyValue(SymId v) : type_(PType::SYMID), data_(make_data<SymId>(v)) {}

    inline PropertyValue(const Color &v) : type_(PType::COLOR), data_(make_data<Color>(v)) {}

    inline PropertyValue(OrnamentStyle v) : type_(PType::ORNAMENT_STYLE), data_(make_data<OrnamentStyle>(v)) {}

    inline PropertyValue(GlissandoStyle v) : type_(PType::GLISS_STYLE), data_(make_data<GlissandoStyle>(v)) {}

    inline PropertyValue(GlissandoType v) : type_(PType::GLISS_TYPE), data_(make_data<GlissandoType>(v)) {}

    // Layout
    inline PropertyValue(Align v) : type_(PType::ALIGN), data_(make_data<Align>(v)) {}

    inline PropertyValue(AlignH v) : type_(PType::ALIGN_H), data_(make_data<AlignH>(v)) {}

    inline PropertyValue(PlacementV v) : type_(PType::PLACEMENT_V), data_(make_data<PlacementV>(v)) {}

    inline PropertyValue(PlacementH v) : type_(PType::PLACEMENT_H), data_(make_data<PlacementH>(v)) {}

    inline PropertyValue(TextPlace v) : type_(PType::TEXT_PLACE), data_(make_data<TextPlace>(v)) {}

    inline PropertyValue(DirectionV v) : type_(PType::DIRECTION_V), data_(make_data<DirectionV>(v)) {}

    inline PropertyValue(DirectionH v) : type_(PType::DIRECTION_H), data_(make_data<DirectionH>(v)) {}

    inline PropertyValue(Orientation v) : type_(PType::ORIENTATION), data_(make_data<Orientation>(v)) {}

    inline PropertyValue(SharedLabelOrientation v) : type_(PType::SHARED_LABEL_ORIENTATION), data_(make_data<SharedLabelOrientation>(v)) {}

    inline PropertyValue(BeamMode v) : type_(PType::BEAM_MODE), data_(make_data<BeamMode>(v)) {}

    inline PropertyValue(const AccidentalRole &v) : type_(PType::ACCIDENTAL_ROLE), data_(make_data<AccidentalRole>(v)) {}

    inline PropertyValue(TiePlacement v) : type_(PType::TIE_PLACEMENT), data_(make_data<TiePlacement>(v)) {}

    inline PropertyValue(TieDotsPlacement v) : type_(PType::TIE_DOTS_PLACEMENT), data_(make_data<TieDotsPlacement>(v)) {}

    inline PropertyValue(TimeSigPlacement v) : type_(PType::TIMESIG_PLACEMENT), data_(make_data<TimeSigPlacement>(v)) {}

    inline PropertyValue(TimeSigStyle v) : type_(PType::TIMESIG_STYLE), data_(make_data<TimeSigStyle>(v)) {}

    inline PropertyValue(TimeSigVSMargin v) : type_(PType::TIMESIG_MARGIN), data_(make_data<TimeSigVSMargin>(v)) {}

    inline PropertyValue(NoteSpellingType v) : type_(PType::NOTE_SPELLING_TYPE), data_(make_data<NoteSpellingType>(v)) {}

    inline PropertyValue(const ChordStylePreset &v) : type_(PType::CHORD_PRESET_TYPE), data_(make_data<ChordStylePreset>(v)) {}

    inline PropertyValue(const ParenthesesMode &v) : type_(PType::PARENTHESES_MODE), data_(make_data<ParenthesesMode>(v)) {}

    inline PropertyValue(const RepeatPlayCountPreset &v) : type_(PType::PLAY_COUNT_PRESET), data_(make_data<RepeatPlayCountPreset>(v)) {}

    // Sound
    inline PropertyValue(const Fraction &v) : type_(PType::FRACTION), data_(make_data<Fraction>(v)) {}

    inline PropertyValue(const DurationTypeWithDots &v)
        : type_(PType::DURATION_TYPE_WITH_DOTS), data_(make_data<DurationTypeWithDots>(v)) {}

    inline PropertyValue(ChangeMethod v) : type_(PType::CHANGE_METHOD), data_(make_data<ChangeMethod>(v)) {}

    inline PropertyValue(const PitchValues &v) : type_(PType::PITCH_VALUES), data_(make_data<PitchValues>(v)) {}

    inline PropertyValue(const BeatsPerSecond &v) : type_(PType::TEMPO), data_(make_data<BeatsPerSecond>(v)) {}

    // Types
    inline PropertyValue(LayoutBreakType v) : type_(PType::LAYOUTBREAK_TYPE), data_(make_data<LayoutBreakType>(v)) {}

    inline PropertyValue(VeloType v) : type_(PType::VELO_TYPE), data_(make_data<VeloType>(v)) {}

    inline PropertyValue(BarLineType v) : type_(PType::BARLINE_TYPE), data_(make_data<BarLineType>(v)) {}

    inline PropertyValue(NoteHeadType v) : type_(PType::NOTEHEAD_TYPE), data_(make_data<NoteHeadType>(v)) {}

    inline PropertyValue(NoteHeadScheme v) : type_(PType::NOTEHEAD_SCHEME), data_(make_data<NoteHeadScheme>(v)) {}

    inline PropertyValue(NoteHeadGroup v) : type_(PType::NOTEHEAD_GROUP), data_(make_data<NoteHeadGroup>(v)) {}

    inline PropertyValue(ClefType v) : type_(PType::CLEF_TYPE), data_(make_data<ClefType>(v)) {}

    inline PropertyValue(ClefToBarlinePosition v) : type_(PType::CLEF_TO_BARLINE_POS), data_(make_data<ClefToBarlinePosition>(v)) {}

    inline PropertyValue(DynamicType v) : type_(PType::DYNAMIC_TYPE), data_(make_data<DynamicType>(v)) {}

    inline PropertyValue(DynamicSpeed v) : type_(PType::DYNAMIC_SPEED), data_(make_data<DynamicSpeed>(v)) {}

    inline PropertyValue(LineType v) : type_(PType::LINE_TYPE), data_(make_data<LineType>(v)) {}

    inline PropertyValue(HookType v) : type_(PType::HOOK_TYPE), data_(make_data<HookType>(v)) {}

    inline PropertyValue(KeyMode v) : type_(PType::KEY_MODE), data_(make_data<KeyMode>(v)) {}

    inline PropertyValue(Key v) : type_(PType::KEY), data_(make_data<Key>(v)) {}

    inline PropertyValue(JianpuNumbering v) : type_(PType::JIANPU_NUMBERING), data_(make_data<JianpuNumbering>(v)) {}

    inline PropertyValue(TextStyleType v) : type_(PType::TEXT_STYLE), data_(make_data<TextStyleType>(v)) {}

    inline PropertyValue(PlayingTechniqueType v) : type_(PType::PLAYTECH_TYPE), data_(make_data<PlayingTechniqueType>(v)) {}

    inline PropertyValue(GradualTempoChangeType v) : type_(PType::TEMPOCHANGE_TYPE), data_(make_data<GradualTempoChangeType>(v)) {}

    inline PropertyValue(SlurStyleType v) : type_(PType::SLUR_STYLE_TYPE), data_(make_data<SlurStyleType>(v)) {}

    inline PropertyValue(const NoteLineEndPlacement &v)
        : type_(PType::NOTELINE_PLACEMENT_TYPE), data_(make_data<NoteLineEndPlacement>(v)) {}

    // Other
    inline PropertyValue(const GroupNodes &v) : type_(PType::GROUPS), data_(make_data<GroupNodes>(v)) {}

    inline PropertyValue(const OrnamentInterval &v) : type_(PType::ORNAMENT_INTERVAL), data_(make_data<OrnamentInterval>(v)) {}

    inline PropertyValue(const OrnamentShowAccidental &v)
        : type_(PType::ORNAMENT_SHOW_ACCIDENTAL), data_(make_data<OrnamentShowAccidental>(v)) {}

    inline PropertyValue(const LyricsDashSystemStart &v)
        : type_(PType::LYRICS_DASH_SYSTEM_START_TYPE), data_(make_data<LyricsDashSystemStart>(v)) {}

    inline PropertyValue(const PartialSpannerDirection &v)
        : type_(PType::PARTIAL_SPANNER_DIRECTION), data_(make_data<PartialSpannerDirection>(v)) {}

    inline PropertyValue(const LHTappingSymbol &v) : type_(PType::LH_TAPPING_SYMBOL), data_(make_data<LHTappingSymbol>(v)) {}

    inline PropertyValue(const RHTappingSymbol &v) : type_(PType::RH_TAPPING_SYMBOL), data_(make_data<RHTappingSymbol>(v)) {}

    inline PropertyValue(const VibratoType &v) : type_(PType::VIBRATO_LINE_TYPE), data_(make_data<VibratoType>(v)) {}

    inline PropertyValue(const VoiceAssignment &v) : type_(PType::VOICE_ASSIGNMENT), data_(make_data<VoiceAssignment>(v)) {}

    inline PropertyValue(const AutoOnOff &v) : type_(PType::AUTO_ON_OFF), data_(make_data<AutoOnOff>(v)) {}

    inline PropertyValue(const AutoCustomHide &v) : type_(PType::AUTO_CUSTOM_HIDE), data_(make_data<AutoCustomHide>(v)) {}

    inline PropertyValue(const MarkerType &v) : type_(PType::MARKER_TYPE), data_(make_data<MarkerType>(v)) {}

    inline PropertyValue(const MeasureNumberPlacement &v)
        : type_(PType::MEASURE_NUMBER_PLACEMENT), data_(make_data<MeasureNumberPlacement>(v)) {}

    inline PropertyValue(const CapoParams::TransposeMode &v)
        : type_(PType::CAPO_TRANSPOSE_MODE), data_(make_data<CapoParams::TransposeMode>(v)) {}

    inline PropertyValue(const InstrumentNamesAlign &v) : type_(PType::INSTRUMENT_NAMES_ALIGN), data_(make_data<InstrumentNamesAlign>(v)) {}

    inline PropertyValue(const InstrumentNamesFormat &v)
        : type_(PType::INSTRUMENT_NAMES_FORMAT), data_(make_data<InstrumentNamesFormat>(v)) {}

    inline PropertyValue(InstrumentLabelVisibility v)
        : type_(PType::INSTRUMENT_LABEL_VISIBILITY), data_(make_data<InstrumentLabelVisibility>(v)) {}

    bool is_valid() const noexcept;

    PType type() const noexcept;

    inline bool is_enum() const noexcept { return type_ != PType::UNDEFINED && loia::holds_alternative<EnumValue>(data_); }

    inline const loia::String *string_value() const noexcept { return loia::get_if<loia::String>(&data_); }

    template <typename T>
    T value() const {
        if (type_ == PType::UNDEFINED) {
            return T();
        }

        if constexpr (loia::is_enum_v<T>) {
            if constexpr (requires { enum_type(T{}); }) {
                if (type_ == enum_type(T{})) return static_cast<T>(loia::get<EnumValue>(data_).value);
            }
        }
        const T *at = get<T>();
        if (!at) {
            //! HACK Temporary hack for int to enum
            if constexpr (loia::is_enum_v<T>) {
                if (PType::INT == type_) {
                    return static_cast<T>(value<int>());
                }
            }

            //! HACK Temporary hack for enum to int
            if constexpr (loia::is_same_v<T, int>) {
                if (is_enum()) {
                    return loia::get<EnumValue>(data_).value;
                }
            }

            //! HACK Temporary hack for bool to int
            if constexpr (loia::is_same_v<T, int>) {
                if (PType::BOOL == type_) {
                    return value<bool>();
                }
            }

            //! HACK Temporary hack for int to bool
            if constexpr (loia::is_same_v<T, bool>) {
                return value<int>();
            }

            //! HACK Temporary hack for int to size_t
            if constexpr (loia::is_same_v<T, int>) {
                if (PType::SIZE_T == type_) {
                    return static_cast<int>(value<loia::usize>());
                }
            }

            //! HACK Temporary hack for real to Spatium
            if constexpr (loia::is_same_v<T, Spatium>) {
                if (PType::REAL == type_) {
                    const double *srv = get<double>();
                    LOIA_DEBUG_ASSERT(srv);
                    return srv ? Spatium(*srv) : Spatium();
                }
            }

            //! HACK Temporary hack for Spatium to real
            if constexpr (loia::is_same_v<T, double>) {
                if (PType::SPATIUM == type_) {
                    return value<Spatium>().val();
                }
            }

            //! HACK Temporary hack for Spatium to real
            if constexpr (loia::is_same_v<T, double>) {
                if (PType::ABSOLUTE == type_) {
                    return value<double>();
                }
            }

            if constexpr (loia::is_same_v<T, loia::String>) {
                //! HACK Temporary hack for Fraction to String
                if (PType::FRACTION == type_) {
                    return value<Fraction>().to_string();
                }
            }
        }

        LOIA_DEBUG_ASSERT(at);
        if (!at) {
            return T();
        }
        return *at;
    }

    inline bool to_bool() const { return value<bool>(); }

    inline int to_int() const { return value<int>(); }

    inline double to_real() const { return value<double>(); }

    inline double to_double() const { return value<double>(); }

    bool operator==(const PropertyValue &v) const noexcept;

    template <typename T>
    static PropertyValue from_value(const T &v) {
        return PropertyValue(v);
    }


private:
    // Only the path exceeds the inline budget. Copies own independent paths.
    struct PathValue {
        loia::Optional<loia::Box<PainterPath>> value;

        inline explicit PathValue(const PainterPath &v) : value(loia::make_box<PainterPath>(v)) {}

        inline PathValue(const PathValue &v)
            : value(v.value ? loia::Optional<loia::Box<PainterPath>>(loia::make_box<PainterPath>(**v.value)) : loia::nullopt) {}

        PathValue(PathValue &&) noexcept = default;

        inline PathValue &operator=(const PathValue &v) {
            if (this != &v) {
                auto copy = PathValue(v);
                value.swap(copy.value);
            }
            return *this;
        }

        PathValue &operator=(PathValue &&) noexcept = default;

        inline bool operator==(const PathValue &v) const noexcept {
            return value && v.value ? **value == **v.value : bool(value) == bool(v.value);
        }
    };

    struct EnumValue {
        int value;
        bool operator==(const EnumValue &) const = default;
    };

    using Storage = loia::Variant<loia::Monostate, EnumValue, bool, int, loia::Vec<int>, loia::usize, double, loia::String, PointF, PairF,
                                  SizeF, PathValue, ScaleF, Spatium, Color, Align, Fraction, DurationTypeWithDots, PitchValues,
                                  BeatsPerSecond, GroupNodes, OrnamentInterval>;

    static constexpr PType enum_type(SymId) { return PType::SYMID; }

    static constexpr PType enum_type(OrnamentStyle) { return PType::ORNAMENT_STYLE; }

    static constexpr PType enum_type(GlissandoStyle) { return PType::GLISS_STYLE; }

    static constexpr PType enum_type(GlissandoType) { return PType::GLISS_TYPE; }

    static constexpr PType enum_type(AlignH) { return PType::ALIGN_H; }

    static constexpr PType enum_type(PlacementV) { return PType::PLACEMENT_V; }

    static constexpr PType enum_type(PlacementH) { return PType::PLACEMENT_H; }

    static constexpr PType enum_type(TextPlace) { return PType::TEXT_PLACE; }

    static constexpr PType enum_type(DirectionV) { return PType::DIRECTION_V; }

    static constexpr PType enum_type(DirectionH) { return PType::DIRECTION_H; }

    static constexpr PType enum_type(Orientation) { return PType::ORIENTATION; }

    static constexpr PType enum_type(SharedLabelOrientation) { return PType::SHARED_LABEL_ORIENTATION; }

    static constexpr PType enum_type(BeamMode) { return PType::BEAM_MODE; }

    static constexpr PType enum_type(AccidentalRole) { return PType::ACCIDENTAL_ROLE; }

    static constexpr PType enum_type(TiePlacement) { return PType::TIE_PLACEMENT; }

    static constexpr PType enum_type(TieDotsPlacement) { return PType::TIE_DOTS_PLACEMENT; }

    static constexpr PType enum_type(TimeSigPlacement) { return PType::TIMESIG_PLACEMENT; }

    static constexpr PType enum_type(TimeSigStyle) { return PType::TIMESIG_STYLE; }

    static constexpr PType enum_type(TimeSigVSMargin) { return PType::TIMESIG_MARGIN; }

    static constexpr PType enum_type(NoteSpellingType) { return PType::NOTE_SPELLING_TYPE; }

    static constexpr PType enum_type(ChordStylePreset) { return PType::CHORD_PRESET_TYPE; }

    static constexpr PType enum_type(ParenthesesMode) { return PType::PARENTHESES_MODE; }

    static constexpr PType enum_type(RepeatPlayCountPreset) { return PType::PLAY_COUNT_PRESET; }

    static constexpr PType enum_type(ChangeMethod) { return PType::CHANGE_METHOD; }

    static constexpr PType enum_type(LayoutBreakType) { return PType::LAYOUTBREAK_TYPE; }

    static constexpr PType enum_type(VeloType) { return PType::VELO_TYPE; }

    static constexpr PType enum_type(BarLineType) { return PType::BARLINE_TYPE; }

    static constexpr PType enum_type(NoteHeadType) { return PType::NOTEHEAD_TYPE; }

    static constexpr PType enum_type(NoteHeadScheme) { return PType::NOTEHEAD_SCHEME; }

    static constexpr PType enum_type(NoteHeadGroup) { return PType::NOTEHEAD_GROUP; }

    static constexpr PType enum_type(ClefType) { return PType::CLEF_TYPE; }

    static constexpr PType enum_type(ClefToBarlinePosition) { return PType::CLEF_TO_BARLINE_POS; }

    static constexpr PType enum_type(DynamicType) { return PType::DYNAMIC_TYPE; }

    static constexpr PType enum_type(DynamicSpeed) { return PType::DYNAMIC_SPEED; }

    static constexpr PType enum_type(LineType) { return PType::LINE_TYPE; }

    static constexpr PType enum_type(HookType) { return PType::HOOK_TYPE; }

    static constexpr PType enum_type(KeyMode) { return PType::KEY_MODE; }

    static constexpr PType enum_type(Key) { return PType::KEY; }

    static constexpr PType enum_type(JianpuNumbering) { return PType::JIANPU_NUMBERING; }

    static constexpr PType enum_type(TextStyleType) { return PType::TEXT_STYLE; }

    static constexpr PType enum_type(PlayingTechniqueType) { return PType::PLAYTECH_TYPE; }

    static constexpr PType enum_type(GradualTempoChangeType) { return PType::TEMPOCHANGE_TYPE; }

    static constexpr PType enum_type(SlurStyleType) { return PType::SLUR_STYLE_TYPE; }

    static constexpr PType enum_type(NoteLineEndPlacement) { return PType::NOTELINE_PLACEMENT_TYPE; }

    static constexpr PType enum_type(OrnamentShowAccidental) { return PType::ORNAMENT_SHOW_ACCIDENTAL; }

    static constexpr PType enum_type(LyricsDashSystemStart) { return PType::LYRICS_DASH_SYSTEM_START_TYPE; }

    static constexpr PType enum_type(PartialSpannerDirection) { return PType::PARTIAL_SPANNER_DIRECTION; }

    static constexpr PType enum_type(LHTappingSymbol) { return PType::LH_TAPPING_SYMBOL; }

    static constexpr PType enum_type(RHTappingSymbol) { return PType::RH_TAPPING_SYMBOL; }

    static constexpr PType enum_type(VibratoType) { return PType::VIBRATO_LINE_TYPE; }

    static constexpr PType enum_type(VoiceAssignment) { return PType::VOICE_ASSIGNMENT; }

    static constexpr PType enum_type(AutoOnOff) { return PType::AUTO_ON_OFF; }

    static constexpr PType enum_type(AutoCustomHide) { return PType::AUTO_CUSTOM_HIDE; }

    static constexpr PType enum_type(MarkerType) { return PType::MARKER_TYPE; }

    static constexpr PType enum_type(MeasureNumberPlacement) { return PType::MEASURE_NUMBER_PLACEMENT; }

    static constexpr PType enum_type(CapoParams::TransposeMode) { return PType::CAPO_TRANSPOSE_MODE; }

    static constexpr PType enum_type(InstrumentNamesAlign) { return PType::INSTRUMENT_NAMES_ALIGN; }

    static constexpr PType enum_type(InstrumentNamesFormat) { return PType::INSTRUMENT_NAMES_FORMAT; }

    static constexpr PType enum_type(InstrumentLabelVisibility) { return PType::INSTRUMENT_LABEL_VISIBILITY; }

    template <typename T>
    static Storage make_data(const T &v) {
        if constexpr (loia::is_enum_v<T>)
            return EnumValue{static_cast<int>(v)};
        else if constexpr (loia::is_same_v<T, PainterPath>)
            return PathValue(v);
        else
            return v;
    }

    template <typename T, typename... Ts>
    static constexpr bool stored_type(loia::Variant<Ts...> *) {
        return (loia::is_same_v<T, Ts> || ...);
    }

    template <typename T>
    const T *get() const noexcept {
        if constexpr (loia::is_same_v<T, PainterPath>) {
            const auto *path = loia::get_if<PathValue>(&data_);
            return path && path->value ? path->value->get() : nullptr;
        } else if constexpr (stored_type<T>(static_cast<Storage *>(nullptr))) {
            return loia::get_if<T>(&data_);
        } else {
            return nullptr;
        }
    }

    PType type_ = PType::UNDEFINED;
    Storage data_;
};

static_assert(sizeof(PropertyValue) <= 48, "Keep PropertyValue inline, including a future 32-byte String");
} // namespace mu::engraving

inline muse::logger::Stream &operator<<(muse::logger::Stream &s, const mu::engraving::PropertyValue &) {
    s << "property(not implemented log output)";
    return s;
}
