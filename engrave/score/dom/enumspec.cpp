// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.dom;

import loia;
import engrave.score.types;

namespace engrave::score {
namespace {

loia::String to_token_string(loia::StrView text) { return loia::String(text); }

loia::String to_token_string(loia::String text) { return text; }

template <typename E>
const EnumSpec *closed_enum_spec(PType type) noexcept {
    static const EnumSpec spec{
        .type = type,
        .tokens = TConv::xml_tokens<E>(),
        .open = false,
        .parse = [](loia::StrView token) -> loia::Optional<PropertyValue> {
            if (auto parsed = TConv::try_from_xml<E>(token)) return PropertyValue(*parsed);
            return loia::nullopt;
        },
        .print = [](const PropertyValue &v) -> loia::String { return to_token_string(TConv::to_xml(v.value<E>())); },
    };
    return &spec;
}

template <typename E>
const EnumSpec *open_enum_spec(PType type) noexcept {
    static const EnumSpec spec{
        .type = type,
        .tokens = {},
        .open = true,
        .parse = [](loia::StrView token) -> loia::Optional<PropertyValue> {
            if (auto parsed = TConv::try_from_xml<E>(token)) return PropertyValue(*parsed);
            return loia::nullopt;
        },
        .print = [](const PropertyValue &v) -> loia::String { return to_token_string(TConv::to_xml(v.value<E>())); },
    };
    return &spec;
}

const EnumSpec *key_enum_spec() noexcept {
    // TConv names the engine's unset sentinel "invalid"; it is not a key a caller can pick.
    static const EnumSpec spec{
        .type = PType::KEY,
        .tokens = TConv::xml_tokens<Key>(),
        .open = false,
        .parse = [](loia::StrView token) -> loia::Optional<PropertyValue> {
            if (auto parsed = TConv::try_from_xml<Key>(token); parsed && *parsed != Key::INVALID) return PropertyValue(*parsed);
            return loia::nullopt;
        },
        .print = [](const PropertyValue &v) -> loia::String { return to_token_string(TConv::to_xml(v.value<Key>())); },
    };
    return &spec;
}

} // namespace

const EnumSpec *enum_spec(PType type) noexcept {
    switch (type) {
        case PType::ALIGN_H: return closed_enum_spec<AlignH>(type);
        case PType::AUTO_CUSTOM_HIDE: return closed_enum_spec<AutoCustomHide>(type);
        case PType::AUTO_ON_OFF: return closed_enum_spec<AutoOnOff>(type);
        case PType::BARLINE_TYPE: return closed_enum_spec<BarLineType>(type);
        case PType::BEAM_MODE: return closed_enum_spec<BeamMode>(type);
        case PType::CAPO_TRANSPOSE_MODE: return closed_enum_spec<CapoParams::TransposeMode>(type);
        case PType::CHANGE_METHOD: return closed_enum_spec<ChangeMethod>(type);
        case PType::CHORD_PRESET_TYPE: return closed_enum_spec<ChordStylePreset>(type);
        case PType::CLEF_TYPE: return closed_enum_spec<ClefType>(type);
        case PType::DIRECTION_H: return closed_enum_spec<DirectionH>(type);
        case PType::DIRECTION_V: return closed_enum_spec<DirectionV>(type);
        case PType::DYNAMIC_SPEED: return closed_enum_spec<DynamicSpeed>(type);
        case PType::DYNAMIC_TYPE: return closed_enum_spec<DynamicType>(type);
        case PType::GLISS_STYLE: return closed_enum_spec<GlissandoStyle>(type);
        case PType::GLISS_TYPE: return closed_enum_spec<GlissandoType>(type);
        case PType::INSTRUMENT_LABEL_VISIBILITY: return closed_enum_spec<InstrumentLabelVisibility>(type);
        case PType::INSTRUMENT_NAMES_ALIGN: return closed_enum_spec<InstrumentNamesAlign>(type);
        case PType::INSTRUMENT_NAMES_FORMAT: return closed_enum_spec<InstrumentNamesFormat>(type);
        case PType::JIANPU_NUMBERING: return closed_enum_spec<JianpuNumbering>(type);
        case PType::KEY: return key_enum_spec();
        case PType::KEY_MODE: return closed_enum_spec<KeyMode>(type);
        case PType::LAYOUTBREAK_TYPE: return closed_enum_spec<LayoutBreakType>(type);
        case PType::LH_TAPPING_SYMBOL: return closed_enum_spec<LHTappingSymbol>(type);
        case PType::LINE_TYPE: return closed_enum_spec<LineType>(type);
        case PType::LYRICS_DASH_SYSTEM_START_TYPE: return closed_enum_spec<LyricsDashSystemStart>(type);
        case PType::MARKER_TYPE: return closed_enum_spec<MarkerType>(type);
        case PType::MEASURE_NUMBER_PLACEMENT: return closed_enum_spec<MeasureNumberPlacement>(type);
        case PType::NOTEHEAD_GROUP: return closed_enum_spec<NoteHeadGroup>(type);
        case PType::NOTEHEAD_SCHEME: return closed_enum_spec<NoteHeadScheme>(type);
        case PType::NOTEHEAD_TYPE: return closed_enum_spec<NoteHeadType>(type);
        case PType::NOTE_SPELLING_TYPE: return closed_enum_spec<NoteSpellingType>(type);
        case PType::ORIENTATION: return closed_enum_spec<Orientation>(type);
        case PType::ORNAMENT_STYLE: return closed_enum_spec<OrnamentStyle>(type);
        case PType::PARENTHESES_MODE: return closed_enum_spec<ParenthesesMode>(type);
        case PType::PARTIAL_SPANNER_DIRECTION: return closed_enum_spec<PartialSpannerDirection>(type);
        case PType::PLACEMENT_H: return closed_enum_spec<PlacementH>(type);
        case PType::PLACEMENT_V: return closed_enum_spec<PlacementV>(type);
        case PType::PLAYTECH_TYPE: return closed_enum_spec<PlayingTechniqueType>(type);
        case PType::PLAY_COUNT_PRESET: return closed_enum_spec<RepeatPlayCountPreset>(type);
        case PType::RH_TAPPING_SYMBOL: return closed_enum_spec<RHTappingSymbol>(type);
        case PType::SHARED_LABEL_ORIENTATION: return closed_enum_spec<SharedLabelOrientation>(type);
        case PType::TEMPOCHANGE_TYPE: return closed_enum_spec<GradualTempoChangeType>(type);
        case PType::TEXT_PLACE: return closed_enum_spec<TextPlace>(type);
        case PType::TEXT_STYLE: return closed_enum_spec<TextStyleType>(type);
        case PType::TIE_DOTS_PLACEMENT: return closed_enum_spec<TieDotsPlacement>(type);
        case PType::TIE_PLACEMENT: return closed_enum_spec<TiePlacement>(type);
        case PType::TIMESIG_MARGIN: return closed_enum_spec<TimeSigVSMargin>(type);
        case PType::TIMESIG_PLACEMENT: return closed_enum_spec<TimeSigPlacement>(type);
        case PType::TIMESIG_STYLE: return closed_enum_spec<TimeSigStyle>(type);
        case PType::VELO_TYPE: return closed_enum_spec<VeloType>(type);
        case PType::VIBRATO_LINE_TYPE: return closed_enum_spec<VibratoType>(type);
        case PType::VOICE_ASSIGNMENT: return closed_enum_spec<VoiceAssignment>(type);

        case PType::SYMID: return open_enum_spec<SymId>(type);
        case PType::ORNAMENT_INTERVAL: return open_enum_spec<OrnamentInterval>(type);
        case PType::ALIGN: return open_enum_spec<Align>(type);
        case PType::ACCIDENTAL_ROLE: return open_enum_spec<AccidentalRole>(type);
        case PType::HOOK_TYPE: return open_enum_spec<HookType>(type);

        default: return nullptr;
    }
}

} // namespace engrave::score
