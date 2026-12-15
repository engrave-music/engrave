module engrave.engraving.dom:impl_elementtypetraits;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score {
namespace {

static_assert(loia::is_same_v<loia::underlying_type_t<ElementType>, unsigned char>);
static_assert(static_cast<unsigned char>(Spanner::Anchor::SEGMENT) == 0);
static_assert(static_cast<unsigned char>(Spanner::Anchor::MEASURE) == 1);
static_assert(static_cast<unsigned char>(Spanner::Anchor::CHORDREST) == 2);
static_assert(static_cast<unsigned char>(Spanner::Anchor::NOTE) == 3);

constexpr unsigned char anchor_segment = 0;
constexpr unsigned char anchor_measure = 1;
constexpr unsigned char anchor_chordrest = 2;
constexpr unsigned char anchor_note = 3;

constexpr void bind(loia::Array<ElementTypeTraits, 256> &table, loia::Array<bool, 256> &seen, ElementType type,
                    ElementTypeTraits traits = {}) {
    const auto idx = static_cast<unsigned char>(type);
    if (idx >= tot_element_types) loia::consteval_fail("ElementType out of range in ElementTypeTraits");
    if (seen[idx]) loia::consteval_fail("duplicate ElementType in ElementTypeTraits");
    seen[idx] = true;
    table[idx] = traits;
}

constexpr loia::Array<ElementTypeTraits, 256> make_element_type_traits_table() {
    loia::Array<ElementTypeTraits, 256> result{};
    result.fill(ElementTypeTraits{.is_engraving_item = false});
    loia::Array<bool, 256> seen{};

    bind(result, seen, ElementType::INVALID, {.is_engraving_item = false});
    bind(result, seen, ElementType::BRACKET_ITEM);
    bind(result, seen, ElementType::PART, {.is_engraving_item = false});
    bind(result, seen, ElementType::SHARED_PART, {.is_engraving_item = false});
    bind(result, seen, ElementType::STAFF);
    bind(result, seen, ElementType::SCORE, {.is_engraving_item = false});
    bind(result, seen, ElementType::TEXT, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::LAYOUT_BREAK);
    bind(result, seen, ElementType::MEASURE_NUMBER, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::MMREST_RANGE, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::INSTRUMENT_NAME, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::BAR_LINE);
    bind(result, seen, ElementType::STAFF_LINES, {.is_engraving_item = false});
    bind(result, seen, ElementType::SYSTEM_DIVIDER);
    bind(result, seen, ElementType::SLUR, {.spanner_anchor = anchor_chordrest});
    bind(result, seen, ElementType::SLUR_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::TIE, {.is_in_spanner_map = false, .spanner_anchor = anchor_note});
    bind(result, seen, ElementType::TIE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::LAISSEZ_VIB, {.is_in_spanner_map = false, .spanner_anchor = anchor_note});
    bind(result, seen, ElementType::LAISSEZ_VIB_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::PARTIAL_TIE, {.is_in_spanner_map = false, .spanner_anchor = anchor_note});
    bind(result, seen, ElementType::PARTIAL_TIE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::STEM_SLASH, {.is_engraving_item = false});
    bind(result, seen, ElementType::ARPEGGIO);
    bind(result, seen, ElementType::CHORD_BRACKET);
    bind(result, seen, ElementType::ACCIDENTAL);
    bind(result, seen, ElementType::LEDGER_LINE, {.is_engraving_item = false});
    bind(result, seen, ElementType::STEM, {.is_engraving_item = false});
    bind(result, seen, ElementType::HOOK, {.is_engraving_item = false});
    bind(result, seen, ElementType::NOTE);
    bind(result, seen, ElementType::CLEF);
    bind(result, seen, ElementType::KEYSIG);
    bind(result, seen, ElementType::AMBITUS);
    bind(result, seen, ElementType::TIMESIG);
    bind(result, seen, ElementType::REST);
    bind(result, seen, ElementType::MMREST);
    bind(result, seen, ElementType::DEAD_SLAPPED);
    bind(result, seen, ElementType::SYMBOL);
    bind(result, seen, ElementType::BREATH);
    bind(result, seen, ElementType::MEASURE_REPEAT);
    bind(result, seen, ElementType::ARTICULATION);
    bind(result, seen, ElementType::ORNAMENT);
    bind(result, seen, ElementType::FERMATA, {.default_pos_above = Sid::FERMATA_POS_ABOVE, .default_pos_below = Sid::FERMATA_POS_BELOW});
    bind(result, seen, ElementType::CHORDLINE);
    bind(result, seen, ElementType::DYNAMIC,
         {.is_text_base = true,
          .allow_time_anchor = true,
          .position_relative_to_notehead_rest = true,
          .has_voice_assignment_properties = true});
    bind(result, seen, ElementType::EXPRESSION,
         {.is_text_base = true,
          .allow_time_anchor = true,
          .position_relative_to_notehead_rest = true,
          .has_voice_assignment_properties = true});
    bind(result, seen, ElementType::BEAM);
    bind(result, seen, ElementType::LYRICS, {.is_text_base = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::FIGURED_BASS,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::FIGURED_BASS_ITEM);
    bind(result, seen, ElementType::MARKER, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::JUMP, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::FINGERING, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::TUPLET);
    bind(result, seen, ElementType::TEMPO_TEXT,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::STAFF_TEXT,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::SYSTEM_TEXT,
         {.is_text_base = true,
          .allow_time_anchor = true,
          .position_relative_to_notehead_rest = true,
          .can_be_excluded_from_other_parts = true});
    bind(result, seen, ElementType::STAVE_SHARING_LABEL,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::SOUND_FLAG);
    bind(result, seen, ElementType::PLAY_COUNT_TEXT, {.is_text_base = true});
    bind(result, seen, ElementType::PLAYTECH_ANNOTATION,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::CAPO, {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::STRING_TUNINGS,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::TRIPLET_FEEL,
         {.is_text_base = true,
          .allow_time_anchor = true,
          .position_relative_to_notehead_rest = true,
          .can_be_excluded_from_other_parts = true});
    bind(result, seen, ElementType::REHEARSAL_MARK, {.is_text_base = true});
    bind(result, seen, ElementType::INSTRUMENT_CHANGE,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::STAFFTYPE_CHANGE);
    bind(result, seen, ElementType::FRET_DIAGRAM, {.allow_time_anchor = true});
    bind(result, seen, ElementType::HARMONY, {.is_text_base = true, .allow_time_anchor = true});
    bind(result, seen, ElementType::HARP_DIAGRAM,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::BEND);
    bind(result, seen, ElementType::TREMOLOBAR);
    bind(result, seen, ElementType::VOLTA,
         {.spanner_anchor = anchor_measure, .default_pos_above = Sid::VOLTA_POS_ABOVE, .default_pos_below = Sid::VOLTA_POS_ABOVE});
    bind(result, seen, ElementType::VOLTA_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::HAIRPIN,
         {.allow_time_anchor = true,
          .has_voice_assignment_properties = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::HAIRPIN_POS_ABOVE,
          .default_pos_below = Sid::HAIRPIN_POS_BELOW});
    bind(result, seen, ElementType::HAIRPIN_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::OTTAVA,
         {.spanner_anchor = anchor_segment, .default_pos_above = Sid::OTTAVA_POS_ABOVE, .default_pos_below = Sid::OTTAVA_POS_BELOW});
    bind(result, seen, ElementType::OTTAVA_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::TRILL,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::TRILL_POS_ABOVE,
          .default_pos_below = Sid::TRILL_POS_BELOW});
    bind(result, seen, ElementType::TRILL_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::LET_RING,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::LET_RING_POS_ABOVE,
          .default_pos_below = Sid::LET_RING_POS_BELOW});
    bind(result, seen, ElementType::LET_RING_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::GRADUAL_TEMPO_CHANGE,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::TEMPO_CHANGE_POS_ABOVE,
          .default_pos_below = Sid::TEMPO_CHANGE_POS_BELOW});
    bind(result, seen, ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::VIBRATO,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::VIBRATO_POS_ABOVE,
          .default_pos_below = Sid::VIBRATO_POS_BELOW});
    bind(result, seen, ElementType::VIBRATO_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::PALM_MUTE,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::PALM_MUTE_POS_ABOVE,
          .default_pos_below = Sid::PALM_MUTE_POS_BELOW});
    bind(result, seen, ElementType::PALM_MUTE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::WHAMMY_BAR,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::WHAMMY_BAR_POS_ABOVE,
          .default_pos_below = Sid::WHAMMY_BAR_POS_BELOW});
    bind(result, seen, ElementType::WHAMMY_BAR_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::RASGUEADO,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::LET_RING_POS_ABOVE,
          .default_pos_below = Sid::LET_RING_POS_BELOW});
    bind(result, seen, ElementType::RASGUEADO_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::HARMONIC_MARK,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::LET_RING_POS_ABOVE,
          .default_pos_below = Sid::LET_RING_POS_BELOW});
    bind(result, seen, ElementType::HARMONIC_MARK_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::PICK_SCRAPE,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::PALM_MUTE_POS_ABOVE,
          .default_pos_below = Sid::PALM_MUTE_POS_BELOW});
    bind(result, seen, ElementType::PICK_SCRAPE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::TEXTLINE,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::TEXT_LINE_POS_ABOVE,
          .default_pos_below = Sid::TEXT_LINE_POS_BELOW});
    bind(result, seen, ElementType::TEXTLINE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::PEDAL,
         {.allow_time_anchor = true,
          .spanner_anchor = anchor_segment,
          .default_pos_above = Sid::PEDAL_POS_ABOVE,
          .default_pos_below = Sid::PEDAL_POS_BELOW});
    bind(result, seen, ElementType::PEDAL_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::LYRICSLINE, {.allow_time_anchor = true, .is_in_spanner_map = false, .spanner_anchor = anchor_segment});
    bind(result, seen, ElementType::LYRICSLINE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::PARTIAL_LYRICSLINE,
         {.allow_time_anchor = true, .is_in_spanner_map = true, .spanner_anchor = anchor_segment});
    bind(result, seen, ElementType::PARTIAL_LYRICSLINE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::GLISSANDO, {.is_in_spanner_map = false, .spanner_anchor = anchor_note});
    bind(result, seen, ElementType::GLISSANDO_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::NOTELINE, {.is_in_spanner_map = false, .spanner_anchor = anchor_note});
    bind(result, seen, ElementType::NOTELINE_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::SPACER);
    bind(result, seen, ElementType::STAFF_STATE);
    bind(result, seen, ElementType::NOTEHEAD);
    bind(result, seen, ElementType::NOTEDOT, {.is_engraving_item = false});
    bind(result, seen, ElementType::IMAGE);
    bind(result, seen, ElementType::MEASURE);
    bind(result, seen, ElementType::TAB_DURATION_SYMBOL, {.is_engraving_item = false});
    bind(result, seen, ElementType::FSYMBOL);
    bind(result, seen, ElementType::PAGE);
    bind(result, seen, ElementType::TEXTLINE_BASE);
    bind(result, seen, ElementType::BRACKET, {.is_engraving_item = false});
    bind(result, seen, ElementType::SEGMENT);
    bind(result, seen, ElementType::SYSTEM);
    bind(result, seen, ElementType::CHORD);
    bind(result, seen, ElementType::HBOX, {.can_be_excluded_from_other_parts = true});
    bind(result, seen, ElementType::VBOX, {.can_be_excluded_from_other_parts = true});
    bind(result, seen, ElementType::TBOX, {.can_be_excluded_from_other_parts = true});
    bind(result, seen, ElementType::FBOX, {.can_be_excluded_from_other_parts = true});
    bind(result, seen, ElementType::BAGPIPE_EMBELLISHMENT);
    bind(result, seen, ElementType::STICKING,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::GRACE_NOTES_GROUP, {.is_engraving_item = false});
    bind(result, seen, ElementType::GUITAR_BEND, {.is_in_spanner_map = false, .spanner_anchor = anchor_note});
    bind(result, seen, ElementType::GUITAR_BEND_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::GUITAR_BEND_HOLD, {.is_engraving_item = false});
    bind(result, seen, ElementType::GUITAR_BEND_HOLD_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::GUITAR_BEND_TEXT, {.is_engraving_item = false});
    bind(result, seen, ElementType::TREMOLO_TWOCHORD);
    bind(result, seen, ElementType::TREMOLO_SINGLECHORD);
    bind(result, seen, ElementType::TIME_TICK_ANCHOR);
    bind(result, seen, ElementType::PARENTHESIS);
    bind(result, seen, ElementType::HAMMER_ON_PULL_OFF, {.spanner_anchor = anchor_chordrest});
    bind(result, seen, ElementType::HAMMER_ON_PULL_OFF_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::HAMMER_ON_PULL_OFF_TEXT, {.is_engraving_item = false});
    bind(result, seen, ElementType::TAPPING);
    bind(result, seen, ElementType::TAPPING_HALF_SLUR, {.is_engraving_item = false});
    bind(result, seen, ElementType::TAPPING_HALF_SLUR_SEGMENT, {.is_engraving_item = false});
    bind(result, seen, ElementType::TAPPING_TEXT,
         {.is_text_base = true, .allow_time_anchor = true, .position_relative_to_notehead_rest = true});
    bind(result, seen, ElementType::JIANPU_OCTAVE_DOT, {.is_engraving_item = false});
    bind(result, seen, ElementType::JIANPU_DURATION_LINE, {.is_engraving_item = false});
    bind(result, seen, ElementType::ROOT_ITEM);
    bind(result, seen, ElementType::DUMMY, {.is_engraving_item = false});

    for (loia::usize i = 0; i < tot_element_types; ++i) {
        if (!seen[i]) loia::consteval_fail("missing ElementType in ElementTypeTraits");
    }
    return result;
}

} // namespace

constinit const loia::Array<ElementTypeTraits, 256> g_element_type_traits = make_element_type_traits_table();

} // namespace engrave::score
