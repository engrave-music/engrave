// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2026 MuseScore Limited and others
module engrave.iex.mnx:internal;

import loia;
import engrave.mnx.model;
import engrave.engraving.types;
import engrave.engraving.dom;

namespace mu::iex::mnxio {

// Sets an optional property, leaving it absent when the value is its default.
template <class T>
void set_unless_default(loia::Optional<T> &field, const T &value, const T &default_value) {
    if (value == default_value) {
        field.reset();
    } else {
        field = value;
    }
}

// The value of an optional property, created if absent.
template <class T>
T &ensure(loia::Optional<T> &field) {
    if (!field) {
        field.emplace();
    }
    return *field;
}

/// How a MuseScore DynamicType is expressed in MNX.
///
/// MNX spells an accent out as accentPrefix + value + accentSuffix + residualValue, so a
/// single MuseScore dynamic type may need up to four MNX properties to describe it.
struct MnxDynamicMapping {
    loia::Optional<model::DynamicValue> value;                       ///< the dynamic, or the initial attack of an accent
    loia::Optional<model::DynamicValue> residual_value;              ///< the value remaining after an accent's attack (accents only)
    bool is_accent = false;                                          ///< whether MNX models this as a `DynamicAccent`
    model::DynamicPrefix accent_prefix = model::DynamicPrefix::NONE; ///< meaningful only when is_accent is true
    model::DynamicSuffix accent_suffix = model::DynamicSuffix::NONE; ///< meaningful only when is_accent is true
};

// MNX values -> MuseScore values
engraving::ArticulationAnchor to_muse_score_articulation_anchor(model::Orientation orient);
engraving::BarLineType to_muse_score_bar_line_type(model::BarlineType blt);
engraving::BeamMode to_muse_score_beam_mode(int lowest_beam_start);
engraving::BracketType to_muse_score_bracket_type(model::StaffSymbol lys);
engraving::SymId to_muse_score_breath_mark_sym(const loia::Optional<loia::String> &br_sym);
engraving::ClefType to_muse_score_clef_type(const model::Clef &mnx_clef);
loia::Vec<loia::String> to_muse_score_dynamic_glyph_names(model::DynamicValue value);
loia::StrView to_muse_score_dynamic_glyph_name(model::DynamicPrefix prefix);
loia::StrView to_muse_score_dynamic_glyph_name(model::DynamicSuffix suffix);
engraving::DurationType to_muse_score_duration_type(model::NoteValueBase nvb);
engraving::TDuration to_muse_score_duration(const model::NoteValue &nv);
engraving::SymId to_muse_score_fermata_sym_id(const model::FermataSymbol fermata_symbol);
engraving::Fraction to_muse_score_fraction(const model::Rational &fraction);
loia::Optional<engraving::JumpType> to_muse_score_jump_type(model::JumpType jt);
engraving::Key to_muse_score_key(int fifths);
engraving::LyricsSyllabic to_muse_score_lyrics_syllabic(model::EventLyricLineType llt);
engraving::NoteVal to_muse_score_note_val(const model::SpelledPitch &pitch, engraving::Key key, int octave_shift);
engraving::OttavaType to_muse_score_ottava_type(model::OttavaAmount ottava_amount);
engraving::PreferSharpFlat to_muse_score_prefer_sharp_flat(int key_fifths_flip_at);
engraving::PlacementV to_muse_score_placement_v(const model::Orientation orient, const engraving::EngravingItem *item);
engraving::Fraction to_muse_score_r_tick(const model::RhythmicPosition &position);
engraving::SlurStyleType to_muse_score_slur_style_type(model::LineType line_type);
engraving::TimeSigType to_muse_score_time_sig_type(loia::Optional<model::TimeSignatureDisplay> display);
engraving::TremoloType to_muse_score_tremolo_type(int number_of_beams);
engraving::TupletBracketType to_muse_score_tuplet_bracket_type(model::YesNoAuto bracket_option);
engraving::TupletNumberType to_muse_score_tuplet_number_type(model::TupletDisplaySetting number_style);

// MuseScore values -> MNX values
model::BarlineType to_mnx_bar_line_type(engraving::BarLineType blt);
loia::Optional<loia::String> to_mnx_breath_mark_sym(engraving::SymId sym);
loia::Optional<model::Clef> to_mnx_clef(engraving::ClefType clef_type);
MnxDynamicMapping to_mnx_dynamic_type(engraving::DynamicType type);
/// Recovers an MNX dynamic from the letters that spell it, for dynamics MuseScore renders but
/// has no DynamicType for. Takes arbitrary text rather than pre-validated letters, and returns
/// loia::nullopt unless the whole of it is a dynamic spelling MNX can describe.
loia::Optional<MnxDynamicMapping> to_mnx_dynamic_from_letters(loia::StrView dynamic_letters);
/// to_mnx_dynamic_from_letters for text set in a music font. Decomposes each glyph into the letters
/// it spells, so ligatures such as dynamicFFF are read as "fff". Returns loia::nullopt if any
/// glyph is not one MuseScore spells a dynamic with.
loia::Optional<MnxDynamicMapping> to_mnx_dynamic_from_sym_ids(loia::Span<const engraving::SymId> sym_ids);
/// The inverse of to_mnx_dynamic_type. Returns loia::nullopt when MuseScore has no type that
/// means exactly what the mapping describes, in which case the dynamic is unclassifiable
/// and belongs in DynamicType::OTHER.
loia::Optional<engraving::DynamicType> to_muse_score_dynamic_type(const MnxDynamicMapping &mapping);
model::FermataDuration to_mnx_fermata_duration(engraving::FermataType fermata_type);
model::FermataSymbol to_mnx_fermata_symbol(engraving::SymId sym);
model::Fraction to_mnx_fraction(const engraving::Fraction &fraction);
loia::Optional<model::JumpType> to_mnx_jump_type(engraving::JumpType jt);
int to_mnx_key_fifths_flip_value(engraving::PreferSharpFlat prefer, const engraving::Interval &key_transposition);
model::StaffSymbol to_mnx_layout_symbol(engraving::BracketType bracket_type);
model::EventLyricLineType to_mnx_lyric_line_type(engraving::LyricsSyllabic ls);
model::Orientation to_mnx_orientation(engraving::ArticulationAnchor anchor);
model::Orientation to_mnx_orientation(engraving::PlacementV placement);
model::LineType to_mnx_slur_line_type(engraving::SlurStyleType sst);
loia::Optional<model::NoteValue> to_mnx_note_value(const engraving::TDuration &duration);
loia::Optional<model::OttavaAmount> to_mnx_ottava_amount(engraving::OttavaType ottava_type);
loia::Optional<model::Pitch> to_mnx_pitch(const engraving::Note *note);
loia::Optional<model::TimeSignatureDisplay> to_mnx_time_signature_display(engraving::TimeSigType type);
loia::Optional<model::TimeSignatureUnit> to_mnx_time_signature_unit(int denominator);
loia::Optional<int> to_mnx_tremolo_marks(engraving::TremoloType tt);
model::YesNoAuto to_mnx_tuplet_bracket_type(engraving::TupletBracketType bracket_option);
model::TupletDisplaySetting to_mnx_tuplet_number_type(engraving::TupletNumberType number_style);

// MuseScore -> MuseScore
engraving::NoteType dura_type_to_grace_note_type(engraving::DurationType type, bool use_left);

// utilities
loia::String make_mnx_voice_id_from_track(int mnx_part_staff_num, engraving::track_idx_t cur_track_idx);

} // namespace mu::iex::mnxio
