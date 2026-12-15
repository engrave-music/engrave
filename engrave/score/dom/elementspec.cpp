// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.dom;

import loia;
import engrave.score.types;

namespace engrave::score {
namespace {

using MC = MutationClass;

template <loia::usize MaxN>
struct SpecBuilder {
    loia::Array<ElementPropertySpec, MaxN> data{};
    loia::usize size = 0;

    constexpr void add_one(ElementPropertySpec spec) {
        for (loia::usize i = 0; i < size; ++i) {
            if (data[i].pid == spec.pid) {
                if (spec.override_.has_value()) data[i].override_ = spec.override_;
                return;
            }
        }
        data[size++] = spec;
    }

    constexpr void add_span(loia::Span<const ElementPropertySpec> span) {
        for (const auto &spec : span) add_one(spec);
    }

    constexpr void sort_by_pid() {
        for (loia::usize i = 1; i < size; ++i) {
            const auto key = data[i];
            loia::usize j = i;
            while (j > 0 && static_cast<int>(key.pid) < static_cast<int>(data[j - 1].pid)) {
                data[j] = data[j - 1];
                --j;
            }
            data[j] = key;
        }
    }
};

template <typename... Spans>
consteval loia::usize merged_size(const Spans &...spans) {
    SpecBuilder<128> b;
    (b.add_span(loia::Span<const ElementPropertySpec>(spans)), ...);
    return b.size;
}

template <loia::usize N, typename... Spans>
consteval loia::Array<ElementPropertySpec, N> compose_props(const Spans &...spans) {
    SpecBuilder<128> b;
    (b.add_span(loia::Span<const ElementPropertySpec>(spans)), ...);
    b.sort_by_pid();
    loia::Array<ElementPropertySpec, N> out{};
    for (loia::usize i = 0; i < N; ++i) out[i] = b.data[i];
    return out;
}

static constexpr ElementPropertySpec k_engraving_item[] = {
    {Pid::APPEARANCE_LINKED_TO_MASTER, loia::nullopt},
    {Pid::AUTOPLACE, loia::nullopt},
    {Pid::COLOR, loia::nullopt},
    {Pid::EXCLUDE_FROM_OTHER_PARTS, loia::nullopt},
    {Pid::EXCLUDE_VERTICAL_ALIGN, loia::nullopt},
    {Pid::GENERATED, loia::nullopt},
    {Pid::HAS_PARENTHESES, loia::nullopt},
    {Pid::MIN_DISTANCE, loia::nullopt},
    {Pid::OFFSET, loia::nullopt},
    {Pid::PLACEMENT, loia::nullopt},
    {Pid::POSITION_LINKED_TO_MASTER, loia::nullopt},
    {Pid::SIZE_SPATIUM_DEPENDENT, loia::nullopt},
    {Pid::SYSTEM_FLAG, loia::nullopt},
    {Pid::TICK, loia::nullopt},
    {Pid::TRACK, loia::nullopt},
    {Pid::VISIBLE, loia::nullopt},
    {Pid::VOICE, loia::nullopt},
    {Pid::Z, loia::nullopt},
};

static constexpr ElementPropertySpec k_spanner[] = {
    {Pid::LOCATION_FRACTIONS, loia::nullopt},
    {Pid::LOCATION_GRACE, loia::nullopt},
    {Pid::LOCATION_MEASURES, loia::nullopt},
    {Pid::LOCATION_NOTE, loia::nullopt},
    {Pid::LOCATION_STAVES, loia::nullopt},
    {Pid::LOCATION_VOICES, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
    {Pid::SPANNER_TICK, loia::nullopt},
    {Pid::SPANNER_TICKS, loia::nullopt},
    {Pid::SPANNER_TRACK2, loia::nullopt},
};

static constexpr ElementPropertySpec k_sline[] = {
    {Pid::DASH_GAP_LEN, loia::nullopt}, {Pid::DASH_LINE_LEN, loia::nullopt}, {Pid::DIAGONAL, loia::nullopt},
    {Pid::LINE_STYLE, loia::nullopt},   {Pid::LINE_WIDTH, loia::nullopt},
};

static constexpr ElementPropertySpec k_text_line_base[] = {
    {Pid::ALIGN, MC::INDEPENDENT},
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, loia::nullopt},
    {Pid::BEGIN_FILLED_ARROW_WIDTH, loia::nullopt},
    {Pid::BEGIN_FONT_FACE, loia::nullopt},
    {Pid::BEGIN_FONT_SIZE, loia::nullopt},
    {Pid::BEGIN_FONT_STYLE, loia::nullopt},
    {Pid::BEGIN_HOOK_HEIGHT, loia::nullopt},
    {Pid::BEGIN_HOOK_TYPE, loia::nullopt},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, loia::nullopt},
    {Pid::BEGIN_LINE_ARROW_WIDTH, loia::nullopt},
    {Pid::BEGIN_TEXT, loia::nullopt},
    {Pid::BEGIN_TEXT_ALIGN, loia::nullopt},
    {Pid::BEGIN_TEXT_MUSICAL_SYMBOLS_SCALE, loia::nullopt},
    {Pid::BEGIN_TEXT_MUSIC_SYMBOLS_SIZE, loia::nullopt},
    {Pid::BEGIN_TEXT_OFFSET, loia::nullopt},
    {Pid::BEGIN_TEXT_PLACE, loia::nullopt},
    {Pid::BEGIN_TEXT_POSITION, loia::nullopt},
    {Pid::CONTINUE_FONT_FACE, loia::nullopt},
    {Pid::CONTINUE_FONT_SIZE, loia::nullopt},
    {Pid::CONTINUE_FONT_STYLE, loia::nullopt},
    {Pid::CONTINUE_TEXT, loia::nullopt},
    {Pid::CONTINUE_TEXT_ALIGN, loia::nullopt},
    {Pid::CONTINUE_TEXT_MUSICAL_SYMBOLS_SCALE, loia::nullopt},
    {Pid::CONTINUE_TEXT_MUSIC_SYMBOLS_SIZE, loia::nullopt},
    {Pid::CONTINUE_TEXT_OFFSET, loia::nullopt},
    {Pid::CONTINUE_TEXT_PLACE, loia::nullopt},
    {Pid::CONTINUE_TEXT_POSITION, loia::nullopt},
    {Pid::END_FILLED_ARROW_HEIGHT, loia::nullopt},
    {Pid::END_FILLED_ARROW_WIDTH, loia::nullopt},
    {Pid::END_FONT_FACE, loia::nullopt},
    {Pid::END_FONT_SIZE, loia::nullopt},
    {Pid::END_FONT_STYLE, loia::nullopt},
    {Pid::END_HOOK_HEIGHT, loia::nullopt},
    {Pid::END_HOOK_TYPE, loia::nullopt},
    {Pid::END_LINE_ARROW_HEIGHT, loia::nullopt},
    {Pid::END_LINE_ARROW_WIDTH, loia::nullopt},
    {Pid::END_TEXT, loia::nullopt},
    {Pid::END_TEXT_ALIGN, loia::nullopt},
    {Pid::END_TEXT_MUSICAL_SYMBOLS_SCALE, loia::nullopt},
    {Pid::END_TEXT_MUSIC_SYMBOLS_SIZE, loia::nullopt},
    {Pid::END_TEXT_OFFSET, loia::nullopt},
    {Pid::END_TEXT_PLACE, loia::nullopt},
    {Pid::END_TEXT_POSITION, loia::nullopt},
    {Pid::FONT_FACE, MC::INDEPENDENT},
    {Pid::FONT_SIZE, MC::INDEPENDENT},
    {Pid::FONT_STYLE, MC::INDEPENDENT},
    {Pid::GAP_BETWEEN_TEXT_AND_LINE, loia::nullopt},
    {Pid::LINE_VISIBLE, loia::nullopt},
    {Pid::MUSICAL_SYMBOLS_SCALE, MC::INDEPENDENT},
    {Pid::MUSIC_SYMBOL_SIZE, MC::INDEPENDENT},
    {Pid::POSITION, MC::INDEPENDENT},
    {Pid::TEXT_SIZE_SPATIUM_DEPENDENT, loia::nullopt},
    {Pid::PLACEMENT, MC::STYLE_OVERRIDE},
};

static constexpr ElementPropertySpec k_slur_tie[] = {
    {Pid::MASK_SLURTIE, loia::nullopt},
    {Pid::PARTIAL_SPANNER_DIRECTION, loia::nullopt},
    {Pid::SLUR_DIRECTION, loia::nullopt},
    {Pid::SLUR_STYLE_TYPE, loia::nullopt},
};

static constexpr ElementPropertySpec k_text_base[] = {
    {Pid::ALIGN, loia::nullopt},
    {Pid::CENTER_BETWEEN_STAVES, loia::nullopt},
    {Pid::DIRECTION, loia::nullopt},
    {Pid::FONT_FACE, loia::nullopt},
    {Pid::FONT_SIZE, loia::nullopt},
    {Pid::FONT_STYLE, loia::nullopt},
    {Pid::FRAME_BG_COLOR, loia::nullopt},
    {Pid::FRAME_FG_COLOR, loia::nullopt},
    {Pid::FRAME_PADDING, loia::nullopt},
    {Pid::FRAME_ROUND, loia::nullopt},
    {Pid::FRAME_TYPE, loia::nullopt},
    {Pid::FRAME_WIDTH, loia::nullopt},
    {Pid::MUSICAL_SYMBOLS_SCALE, loia::nullopt},
    {Pid::MUSIC_SYMBOL_SIZE, loia::nullopt},
    {Pid::POSITION, loia::nullopt},
    {Pid::TEXT, loia::nullopt},
    {Pid::TEXT_LINE_SPACING, loia::nullopt},
    {Pid::TEXT_LINKED_TO_MASTER, loia::nullopt},
    {Pid::TEXT_SCRIPT_ALIGN, loia::nullopt},
    {Pid::TEXT_STYLE, loia::nullopt},
    {Pid::VOICE_ASSIGNMENT, loia::nullopt},
    {Pid::COLOR, MC::STYLE_OVERRIDE},
    {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
    {Pid::PLACEMENT, MC::STYLE_OVERRIDE},
    {Pid::SIZE_SPATIUM_DEPENDENT, MC::STYLE_OVERRIDE},
};

static constexpr ElementPropertySpec k_chord_rest[] = {
    {Pid::BEAM_MODE, loia::nullopt}, {Pid::DURATION, loia::nullopt},   {Pid::DURATION_TYPE_WITH_DOTS, loia::nullopt},
    {Pid::SMALL, loia::nullopt},     {Pid::STAFF_MOVE, loia::nullopt},
};

static constexpr ElementPropertySpec k_box[] = {
    {Pid::BOTTOM_GAP, loia::nullopt},   {Pid::BOTTOM_MARGIN, loia::nullopt}, {Pid::BOX_AUTOSIZE, loia::nullopt},
    {Pid::BOX_HEIGHT, loia::nullopt},   {Pid::BOX_WIDTH, loia::nullopt},     {Pid::LEFT_MARGIN, loia::nullopt},
    {Pid::RIGHT_MARGIN, loia::nullopt}, {Pid::TOP_GAP, loia::nullopt},       {Pid::TOP_MARGIN, loia::nullopt},
};

static constexpr ElementPropertySpec k_bsymbol[] = {
    {Pid::SCORE_FONT, loia::nullopt},
    {Pid::SYMBOL, loia::nullopt},
    {Pid::SYMBOLS_SIZE, loia::nullopt},
    {Pid::SYMBOL_ANGLE, loia::nullopt},
};

static constexpr ElementPropertySpec k_articulation[] = {
    {Pid::ARTICULATION_ANCHOR, loia::nullopt},
    {Pid::DIRECTION, loia::nullopt},
    {Pid::ORNAMENT_STYLE, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
    {Pid::SYMBOL, loia::nullopt},
};

static constexpr ElementPropertySpec k_own_accidental[] = {
    {Pid::ACCIDENTAL_BRACKET, loia::nullopt}, {Pid::ACCIDENTAL_ROLE, loia::nullopt}, {Pid::ACCIDENTAL_STACKING_ORDER_OFFSET, loia::nullopt},
    {Pid::ACCIDENTAL_TYPE, loia::nullopt},    {Pid::SMALL, loia::nullopt},
};
static constexpr auto k_props_accidental =
    compose_props<merged_size(k_engraving_item, k_own_accidental)>(k_engraving_item, k_own_accidental);
static constexpr ElementPropertySpec k_own_ambitus[] = {
    {Pid::FBPARENTHESIS1, loia::nullopt}, {Pid::FBPARENTHESIS2, loia::nullopt}, {Pid::FBPARENTHESIS3, loia::nullopt},
    {Pid::FBPARENTHESIS4, loia::nullopt}, {Pid::GHOST, loia::nullopt},          {Pid::HEAD_GROUP, loia::nullopt},
    {Pid::HEAD_TYPE, loia::nullopt},      {Pid::LINE_WIDTH, MC::INDEPENDENT},   {Pid::MIRROR_HEAD, loia::nullopt},
    {Pid::PITCH, loia::nullopt},          {Pid::TPC1, loia::nullopt},
};
static constexpr auto k_props_ambitus = compose_props<merged_size(k_engraving_item, k_own_ambitus)>(k_engraving_item, k_own_ambitus);
static constexpr ElementPropertySpec k_own_arpeggio[] = {
    {Pid::ARPEGGIO_SPAN, loia::nullopt}, {Pid::ARPEGGIO_TYPE, loia::nullopt}, {Pid::ARP_USER_LEN1, loia::nullopt},
    {Pid::ARP_USER_LEN2, loia::nullopt}, {Pid::PLAY, loia::nullopt},          {Pid::TIME_STRETCH, loia::nullopt},
};
static constexpr auto k_props_arpeggio = compose_props<merged_size(k_engraving_item, k_own_arpeggio)>(k_engraving_item, k_own_arpeggio);
static constexpr ElementPropertySpec k_own_articulation[] = {
    {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_articulation =
    compose_props<merged_size(k_engraving_item, k_articulation, k_own_articulation)>(k_engraving_item, k_articulation, k_own_articulation);
static constexpr auto k_props_bagpipe_embellishment = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_bar_line[] = {
    {Pid::BARLINE_SHOW_TIPS, loia::nullopt}, {Pid::BARLINE_SPAN, loia::nullopt}, {Pid::BARLINE_SPAN_FROM, loia::nullopt},
    {Pid::BARLINE_SPAN_TO, loia::nullopt},   {Pid::BARLINE_TYPE, loia::nullopt},
};
static constexpr auto k_props_bar_line = compose_props<merged_size(k_engraving_item, k_own_bar_line)>(k_engraving_item, k_own_bar_line);
static constexpr ElementPropertySpec k_own_beam[] = {
    {Pid::BEAM_CROSS_STAFF_MOVE, loia::nullopt},
    {Pid::BEAM_NO_SLOPE, loia::nullopt},
    {Pid::BEAM_POS, loia::nullopt},
    {Pid::GROW_LEFT, loia::nullopt},
    {Pid::GROW_RIGHT, loia::nullopt},
    {Pid::STEM_DIRECTION, loia::nullopt},
    {Pid::USER_MODIFIED, loia::nullopt},
};
static constexpr auto k_props_beam = compose_props<merged_size(k_engraving_item, k_own_beam)>(k_engraving_item, k_own_beam);
static constexpr ElementPropertySpec k_own_bend[] = {
    {Pid::BEND_CURVE, loia::nullopt}, {Pid::BEND_TYPE, loia::nullopt},  {Pid::FONT_FACE, loia::nullopt}, {Pid::FONT_SIZE, loia::nullopt},
    {Pid::FONT_STYLE, loia::nullopt}, {Pid::LINE_WIDTH, loia::nullopt}, {Pid::PLAY, loia::nullopt},
};
static constexpr auto k_props_bend = compose_props<merged_size(k_engraving_item, k_own_bend)>(k_engraving_item, k_own_bend);
static constexpr ElementPropertySpec k_own_bracket_item[] = {
    {Pid::BRACKET_COLUMN, loia::nullopt},          {Pid::BRACKET_SPAN, loia::nullopt},    {Pid::GROUP_BRACKET_SHOW_BRACKET, loia::nullopt},
    {Pid::GROUP_BRACKET_SHOW_TEXT, loia::nullopt}, {Pid::STAFF_LONG_NAME, loia::nullopt}, {Pid::STAFF_SHORT_NAME, loia::nullopt},
    {Pid::SYSTEM_BRACKET, loia::nullopt},
};
static constexpr auto k_props_bracket_item =
    compose_props<merged_size(k_engraving_item, k_own_bracket_item)>(k_engraving_item, k_own_bracket_item);
static constexpr ElementPropertySpec k_own_breath[] = {
    {Pid::PAUSE, MC::INDEPENDENT},
    {Pid::SYMBOL, loia::nullopt},
};
static constexpr auto k_props_breath = compose_props<merged_size(k_engraving_item, k_own_breath)>(k_engraving_item, k_own_breath);
static constexpr auto k_props_capo = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_chord[] = {
    {Pid::COMBINE_VOICE, loia::nullopt},   {Pid::NO_STEM, loia::nullopt},        {Pid::PLAY, loia::nullopt},
    {Pid::SHOW_STEM_SLASH, loia::nullopt}, {Pid::STEM_DIRECTION, loia::nullopt},
};
static constexpr auto k_props_chord =
    compose_props<merged_size(k_engraving_item, k_chord_rest, k_own_chord)>(k_engraving_item, k_chord_rest, k_own_chord);
static constexpr ElementPropertySpec k_own_chord_bracket[] = {
    {Pid::ARPEGGIO_SPAN, loia::nullopt},      {Pid::ARPEGGIO_TYPE, loia::nullopt},
    {Pid::ARP_USER_LEN1, loia::nullopt},      {Pid::ARP_USER_LEN2, loia::nullopt},
    {Pid::BRACKET_HOOK_LEN, loia::nullopt},   {Pid::BRACKET_HOOK_POS, loia::nullopt},
    {Pid::BRACKET_RIGHT_SIDE, loia::nullopt}, {Pid::PLAY, loia::nullopt},
    {Pid::TIME_STRETCH, loia::nullopt},
};
static constexpr auto k_props_chord_bracket =
    compose_props<merged_size(k_engraving_item, k_own_chord_bracket)>(k_engraving_item, k_own_chord_bracket);
static constexpr ElementPropertySpec k_own_chordline[] = {
    {Pid::CHORD_LINE_STRAIGHT, loia::nullopt},
    {Pid::CHORD_LINE_TYPE, loia::nullopt},
    {Pid::CHORD_LINE_WAVY, loia::nullopt},
    {Pid::PATH, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
};
static constexpr auto k_props_chordline = compose_props<merged_size(k_engraving_item, k_own_chordline)>(k_engraving_item, k_own_chordline);
static constexpr ElementPropertySpec k_own_clef[] = {
    {Pid::CLEF_TO_BARLINE_POS, loia::nullopt}, {Pid::CLEF_TYPE_CONCERT, loia::nullopt}, {Pid::CLEF_TYPE_TRANSPOSING, loia::nullopt},
    {Pid::IS_COURTESY, loia::nullopt},         {Pid::SHOW_COURTESY, loia::nullopt},     {Pid::SMALL, MC::DERIVED},
};
static constexpr auto k_props_clef = compose_props<merged_size(k_engraving_item, k_own_clef)>(k_engraving_item, k_own_clef);
static constexpr auto k_props_dead_slapped = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_dynamic[] = {
    {Pid::ANCHOR_TO_END_OF_PREVIOUS, loia::nullopt},
    {Pid::AVOID_BARLINES, loia::nullopt},
    {Pid::CENTER_ON_NOTEHEAD, loia::nullopt},
    {Pid::DYNAMIC_TYPE, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
    {Pid::VELOCITY, loia::nullopt},
    {Pid::VELO_CHANGE, loia::nullopt},
    {Pid::VELO_CHANGE_SPEED, loia::nullopt},
};
static constexpr auto k_props_dynamic =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_dynamic)>(k_engraving_item, k_text_base, k_own_dynamic);
static constexpr ElementPropertySpec k_own_expression[] = {
    {Pid::SNAP_TO_DYNAMICS, loia::nullopt},
};
static constexpr auto k_props_expression =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_expression)>(k_engraving_item, k_text_base, k_own_expression);
static constexpr ElementPropertySpec k_own_fbox[] = {
    {Pid::FRET_FRAME_CHORDS_PER_ROW, loia::nullopt}, {Pid::FRET_FRAME_COLUMN_GAP, loia::nullopt},
    {Pid::FRET_FRAME_DIAGRAMS_ORDER, loia::nullopt}, {Pid::FRET_FRAME_DIAGRAM_SCALE, loia::nullopt},
    {Pid::FRET_FRAME_H_ALIGN, loia::nullopt},        {Pid::FRET_FRAME_ROW_GAP, loia::nullopt},
    {Pid::FRET_FRAME_TEXT_SCALE, loia::nullopt},     {Pid::PADDING_TO_NOTATION_ABOVE, loia::nullopt},
    {Pid::PADDING_TO_NOTATION_BELOW, loia::nullopt},
};
static constexpr auto k_props_fbox = compose_props<merged_size(k_engraving_item, k_box, k_own_fbox)>(k_engraving_item, k_box, k_own_fbox);
static constexpr auto k_props_fsymbol = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_fermata[] = {
    {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
    {Pid::PLAY, loia::nullopt},
    {Pid::SYMBOL, loia::nullopt},
    {Pid::TIME_STRETCH, loia::nullopt},
};
static constexpr auto k_props_fermata = compose_props<merged_size(k_engraving_item, k_own_fermata)>(k_engraving_item, k_own_fermata);
static constexpr ElementPropertySpec k_own_figured_bass[] = {
    {Pid::ALIGN, MC::INDEPENDENT},
    {Pid::COLOR, MC::INDEPENDENT},
    {Pid::FRAME_BG_COLOR, MC::INDEPENDENT},
    {Pid::FRAME_FG_COLOR, MC::INDEPENDENT},
    {Pid::FRAME_PADDING, MC::INDEPENDENT},
    {Pid::FRAME_ROUND, MC::INDEPENDENT},
    {Pid::FRAME_TYPE, MC::INDEPENDENT},
    {Pid::FRAME_WIDTH, MC::INDEPENDENT},
    {Pid::MUSICAL_SYMBOLS_SCALE, MC::INDEPENDENT},
    {Pid::MUSIC_SYMBOL_SIZE, MC::INDEPENDENT},
    {Pid::PLACEMENT, MC::INDEPENDENT},
    {Pid::POSITION, MC::INDEPENDENT},
    {Pid::SIZE_SPATIUM_DEPENDENT, MC::INDEPENDENT},
    {Pid::TEXT_LINE_SPACING, MC::INDEPENDENT},
};
static constexpr auto k_props_figured_bass =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_figured_bass)>(k_engraving_item, k_text_base, k_own_figured_bass);
static constexpr ElementPropertySpec k_own_figured_bass_item[] = {
    {Pid::FBCONTINUATIONLINE, loia::nullopt}, {Pid::FBDIGIT, loia::nullopt},        {Pid::FBPARENTHESIS1, loia::nullopt},
    {Pid::FBPARENTHESIS2, loia::nullopt},     {Pid::FBPARENTHESIS3, loia::nullopt}, {Pid::FBPARENTHESIS4, loia::nullopt},
    {Pid::FBPARENTHESIS5, loia::nullopt},     {Pid::FBPREFIX, loia::nullopt},       {Pid::FBSUFFIX, loia::nullopt},
};
static constexpr auto k_props_figured_bass_item =
    compose_props<merged_size(k_engraving_item, k_own_figured_bass_item)>(k_engraving_item, k_own_figured_bass_item);
static constexpr auto k_props_fingering = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_fret_diagram[] = {
    {Pid::FRET_FINGERING, loia::nullopt}, {Pid::FRET_FRETS, loia::nullopt},     {Pid::FRET_NUM_POS, loia::nullopt},
    {Pid::FRET_NUT, loia::nullopt},       {Pid::FRET_OFFSET, loia::nullopt},    {Pid::FRET_SHOW_FINGERINGS, loia::nullopt},
    {Pid::FRET_STRINGS, loia::nullopt},   {Pid::MAG, MC::STYLE_OVERRIDE},       {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
    {Pid::ORIENTATION, loia::nullopt},    {Pid::PLACEMENT, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_fret_diagram =
    compose_props<merged_size(k_engraving_item, k_own_fret_diagram)>(k_engraving_item, k_own_fret_diagram);
static constexpr ElementPropertySpec k_own_glissando[] = {
    {Pid::FONT_FACE, loia::nullopt},       {Pid::FONT_SIZE, loia::nullopt},     {Pid::FONT_STYLE, loia::nullopt},
    {Pid::GLISS_EASEIN, loia::nullopt},    {Pid::GLISS_EASEOUT, loia::nullopt}, {Pid::GLISS_SHIFT, loia::nullopt},
    {Pid::GLISS_SHOW_TEXT, loia::nullopt}, {Pid::GLISS_STYLE, loia::nullopt},   {Pid::GLISS_TEXT, loia::nullopt},
    {Pid::GLISS_TYPE, loia::nullopt},
};
static constexpr auto k_props_glissando = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_own_glissando)>(
    k_engraving_item, k_spanner, k_sline, k_own_glissando);
static constexpr ElementPropertySpec k_own_gradual_tempo_change[] = {
    {Pid::BEGIN_HOOK_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_TEXT, MC::STYLE_OVERRIDE},
    {Pid::COLOR, MC::STYLE_OVERRIDE},
    {Pid::END_HOOK_HEIGHT, MC::INDEPENDENT},
    {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
    {Pid::SIZE_SPATIUM_DEPENDENT, MC::STYLE_OVERRIDE},
    {Pid::SNAP_AFTER, loia::nullopt},
    {Pid::SYSTEM_FLAG, MC::STYLE_OVERRIDE},
    {Pid::TEMPO_ALIGN_RIGHT_OF_REHEARSAL_MARK, loia::nullopt},
    {Pid::TEMPO_CHANGE_FACTOR, loia::nullopt},
    {Pid::TEMPO_CHANGE_TYPE, loia::nullopt},
    {Pid::TEMPO_EASING_METHOD, loia::nullopt},
};
static constexpr auto k_props_gradual_tempo_change =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_gradual_tempo_change)>(
        k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_gradual_tempo_change);
static constexpr ElementPropertySpec k_own_guitar_bend[] = {
    {Pid::BEND_END_TIME_FACTOR, loia::nullopt},
    {Pid::BEND_SHOW_HOLD_LINE, loia::nullopt},
    {Pid::BEND_START_TIME_FACTOR, loia::nullopt},
    {Pid::BEND_TARGET_TIME_FACTOR, loia::nullopt},
    {Pid::DASH_GAP_LEN, MC::INDEPENDENT},
    {Pid::DASH_LINE_LEN, MC::INDEPENDENT},
    {Pid::DIRECTION, loia::nullopt},
    {Pid::GUITAR_BEND_AMOUNT, loia::nullopt},
    {Pid::GUITAR_DIVE_IS_SLACK, loia::nullopt},
    {Pid::GUITAR_DIVE_TAB_POS, loia::nullopt},
    {Pid::LINE_STYLE, MC::INDEPENDENT},
    {Pid::LINE_WIDTH, MC::INDEPENDENT},
    {Pid::VIBRATO_LINE_TYPE, loia::nullopt},
};
static constexpr auto k_props_guitar_bend = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_own_guitar_bend)>(
    k_engraving_item, k_spanner, k_sline, k_own_guitar_bend);
static constexpr ElementPropertySpec k_own_hbox[] = {
    {Pid::BOTTOM_GAP, MC::INDEPENDENT},
    {Pid::CREATE_SYSTEM_HEADER, loia::nullopt},
    {Pid::TOP_GAP, MC::INDEPENDENT},
};
static constexpr auto k_props_hbox = compose_props<merged_size(k_engraving_item, k_box, k_own_hbox)>(k_engraving_item, k_box, k_own_hbox);
static constexpr ElementPropertySpec k_own_hairpin[] = {
    {Pid::BEGIN_HOOK_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_TEXT, MC::STYLE_OVERRIDE},
    {Pid::CENTER_BETWEEN_STAVES, loia::nullopt},
    {Pid::CONTINUE_TEXT, MC::STYLE_OVERRIDE},
    {Pid::DIRECTION, loia::nullopt},
    {Pid::END_HOOK_HEIGHT, MC::INDEPENDENT},
    {Pid::HAIRPIN_CIRCLEDTIP, loia::nullopt},
    {Pid::HAIRPIN_CONT_HEIGHT, loia::nullopt},
    {Pid::HAIRPIN_HEIGHT, loia::nullopt},
    {Pid::HAIRPIN_TYPE, loia::nullopt},
    {Pid::SINGLE_NOTE_DYNAMICS, loia::nullopt},
    {Pid::SNAP_AFTER, loia::nullopt},
    {Pid::SNAP_BEFORE, loia::nullopt},
    {Pid::VELO_CHANGE, loia::nullopt},
    {Pid::VELO_CHANGE_METHOD, loia::nullopt},
    {Pid::VOICE_ASSIGNMENT, loia::nullopt},
};
static constexpr auto k_props_hairpin = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_hairpin)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_hairpin);
static constexpr auto k_props_hammer_on_pull_off =
    compose_props<merged_size(k_engraving_item, k_spanner, k_slur_tie)>(k_engraving_item, k_spanner, k_slur_tie);
static constexpr ElementPropertySpec k_own_harmonic_mark[] = {
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, MC::INDEPENDENT}, {Pid::BEGIN_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, MC::INDEPENDENT},   {Pid::BEGIN_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},   {Pid::END_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_HOOK_TYPE, MC::STYLE_OVERRIDE},          {Pid::END_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_WIDTH, MC::INDEPENDENT},
};
static constexpr auto k_props_harmonic_mark =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_harmonic_mark)>(
        k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_harmonic_mark);
static constexpr ElementPropertySpec k_own_harmony[] = {
    {Pid::HARMONY_BASS_SCALE, loia::nullopt},
    {Pid::HARMONY_DO_NOT_STACK_MODIFIERS, loia::nullopt},
    {Pid::HARMONY_DURATION, loia::nullopt},
    {Pid::HARMONY_TYPE, loia::nullopt},
    {Pid::HARMONY_VOICE_LITERAL, loia::nullopt},
    {Pid::HARMONY_VOICING, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
};
static constexpr auto k_props_harmony =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_harmony)>(k_engraving_item, k_text_base, k_own_harmony);
static constexpr ElementPropertySpec k_own_harp_diagram[] = {
    {Pid::HARP_IS_DIAGRAM, loia::nullopt},
};
static constexpr auto k_props_harp_diagram =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_harp_diagram)>(k_engraving_item, k_text_base, k_own_harp_diagram);
static constexpr ElementPropertySpec k_own_image[] = {
    {Pid::AUTOSCALE, loia::nullopt},       {Pid::IMAGE_FRAMED, loia::nullopt},      {Pid::IMAGE_HEIGHT, loia::nullopt},
    {Pid::IMAGE_WIDTH, loia::nullopt},     {Pid::LOCK_ASPECT_RATIO, loia::nullopt}, {Pid::SIZE, loia::nullopt},
    {Pid::SIZE_IS_SPATIUM, loia::nullopt},
};
static constexpr auto k_props_image = compose_props<merged_size(k_engraving_item, k_own_image)>(k_engraving_item, k_own_image);
static constexpr auto k_props_instrument_change = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_instrument_name[] = {
    {Pid::MIN_DISTANCE, MC::INDEPENDENT},
    {Pid::PLACEMENT, MC::INDEPENDENT},
};
static constexpr auto k_props_instrument_name =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_instrument_name)>(k_engraving_item, k_text_base, k_own_instrument_name);
static constexpr ElementPropertySpec k_own_jump[] = {
    {Pid::CONTINUE_AT, loia::nullopt},
    {Pid::JUMP_TO, loia::nullopt},
    {Pid::PLAY_REPEATS, loia::nullopt},
    {Pid::PLAY_UNTIL, loia::nullopt},
};
static constexpr auto k_props_jump =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_jump)>(k_engraving_item, k_text_base, k_own_jump);
static constexpr ElementPropertySpec k_own_keysig[] = {
    {Pid::IS_COURTESY, loia::nullopt},
    {Pid::JIANPU_NUMBERING, loia::nullopt},
    {Pid::JIANPU_TONIC_KEY, loia::nullopt},
    {Pid::JIANPU_TONIC_MODE, loia::nullopt},
    {Pid::KEY, loia::nullopt},
    {Pid::KEYSIG_MODE, loia::nullopt},
    {Pid::KEY_CONCERT, loia::nullopt},
    {Pid::SHOW_COURTESY, loia::nullopt},
};
static constexpr auto k_props_keysig = compose_props<merged_size(k_engraving_item, k_own_keysig)>(k_engraving_item, k_own_keysig);
static constexpr ElementPropertySpec k_own_laissez_vib[] = {
    {Pid::MASK_SLURTIE, loia::nullopt},    {Pid::MIN_LENGTH, loia::nullopt},    {Pid::SLUR_DIRECTION, loia::nullopt},
    {Pid::SLUR_STYLE_TYPE, loia::nullopt}, {Pid::TIE_PLACEMENT, loia::nullopt},
};
static constexpr auto k_props_laissez_vib =
    compose_props<merged_size(k_engraving_item, k_spanner, k_own_laissez_vib)>(k_engraving_item, k_spanner, k_own_laissez_vib);
static constexpr ElementPropertySpec k_own_layout_break[] = {
    {Pid::FIRST_SYSTEM_INDENTATION, loia::nullopt},
    {Pid::LAYOUT_BREAK, loia::nullopt},
    {Pid::PAUSE, loia::nullopt},
    {Pid::SHOW_COURTESY, loia::nullopt},
    {Pid::START_WITH_LONG_NAMES, loia::nullopt},
    {Pid::START_WITH_MEASURE_ONE, loia::nullopt},
};
static constexpr auto k_props_layout_break =
    compose_props<merged_size(k_engraving_item, k_own_layout_break)>(k_engraving_item, k_own_layout_break);
static constexpr ElementPropertySpec k_own_let_ring[] = {
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_TEXT, MC::STYLE_OVERRIDE},
    {Pid::END_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_HOOK_TYPE, MC::STYLE_OVERRIDE},
    {Pid::END_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_WIDTH, MC::INDEPENDENT},
};
static constexpr auto k_props_let_ring = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_let_ring)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_let_ring);
static constexpr ElementPropertySpec k_own_lyrics[] = {
    {Pid::AVOID_BARLINES, loia::nullopt}, {Pid::LYRIC_TICKS, loia::nullopt}, {Pid::MIN_DISTANCE, MC::INDEPENDENT},
    {Pid::SYLLABIC, loia::nullopt},       {Pid::VERSE, loia::nullopt},
};
static constexpr auto k_props_lyrics =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_lyrics)>(k_engraving_item, k_text_base, k_own_lyrics);
static constexpr ElementPropertySpec k_own_lyricsline[] = {
    {Pid::DASH_GAP_LEN, MC::INDEPENDENT},
    {Pid::DASH_LINE_LEN, MC::INDEPENDENT},
    {Pid::LINE_STYLE, MC::INDEPENDENT},
};
static constexpr auto k_props_lyricsline = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_own_lyricsline)>(
    k_engraving_item, k_spanner, k_sline, k_own_lyricsline);
static constexpr ElementPropertySpec k_own_mmrest[] = {
    {Pid::ALIGN_WITH_OTHER_RESTS, loia::nullopt},
    {Pid::GAP, loia::nullopt},
    {Pid::MMREST_NUMBER_OFFSET, loia::nullopt},
    {Pid::MMREST_NUMBER_VISIBLE, loia::nullopt},
};
static constexpr auto k_props_mmrest =
    compose_props<merged_size(k_engraving_item, k_chord_rest, k_own_mmrest)>(k_engraving_item, k_chord_rest, k_own_mmrest);
static constexpr ElementPropertySpec k_own_mmrest_range[] = {
    {Pid::HPLACEMENT, loia::nullopt},
    {Pid::MMREST_RANGE_BRACKET_TYPE, loia::nullopt},
    {Pid::TEXT_LINE_SPACING, MC::INDEPENDENT},
    {Pid::TEXT_STYLE, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_mmrest_range =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_mmrest_range)>(k_engraving_item, k_text_base, k_own_mmrest_range);
static constexpr ElementPropertySpec k_own_marker[] = {
    {Pid::LABEL, loia::nullopt},
    {Pid::MARKER_CENTER_ON_SYMBOL, loia::nullopt},
    {Pid::MARKER_TYPE, loia::nullopt},
};
static constexpr auto k_props_marker =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_marker)>(k_engraving_item, k_text_base, k_own_marker);
static constexpr ElementPropertySpec k_own_measure[] = {
    {Pid::BREAK_MMR, loia::nullopt},           {Pid::EXCLUDE_FROM_NUMBERING, loia::nullopt},
    {Pid::MEASURE_NUMBER_MODE, loia::nullopt}, {Pid::MEASURE_NUMBER_OFFSET, loia::nullopt},
    {Pid::REPEAT_COUNT, loia::nullopt},        {Pid::REPEAT_END, loia::nullopt},
    {Pid::REPEAT_JUMP, loia::nullopt},         {Pid::REPEAT_START, loia::nullopt},
    {Pid::TIMESIG_ACTUAL, loia::nullopt},      {Pid::TIMESIG_NOMINAL, loia::nullopt},
    {Pid::USER_STRETCH, loia::nullopt},
};
static constexpr auto k_props_measure = compose_props<merged_size(k_engraving_item, k_own_measure)>(k_engraving_item, k_own_measure);
static constexpr ElementPropertySpec k_own_measure_number[] = {
    {Pid::TEXT_STYLE, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_measure_number =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_measure_number)>(k_engraving_item, k_text_base, k_own_measure_number);
static constexpr ElementPropertySpec k_own_measure_repeat[] = {
    {Pid::ALIGN_WITH_OTHER_RESTS, loia::nullopt},
    {Pid::GAP, loia::nullopt},
    {Pid::MEASURE_REPEAT_NUMBER_OFFSET, loia::nullopt},
    {Pid::SUBTYPE, MC::STRUCTURAL},
};
static constexpr auto k_props_measure_repeat =
    compose_props<merged_size(k_engraving_item, k_chord_rest, k_own_measure_repeat)>(k_engraving_item, k_chord_rest, k_own_measure_repeat);
static constexpr ElementPropertySpec k_own_note[] = {
    {Pid::CENT_OFFSET, loia::nullopt},
    {Pid::DEAD, loia::nullopt},
    {Pid::DOT_POSITION, loia::nullopt},
    {Pid::FIXED, loia::nullopt},
    {Pid::FIXED_LINE, loia::nullopt},
    {Pid::FRET, loia::nullopt},
    {Pid::GHOST, loia::nullopt},
    {Pid::HEAD_GROUP, loia::nullopt},
    {Pid::HEAD_SCHEME, loia::nullopt},
    {Pid::HEAD_TYPE, loia::nullopt},
    {Pid::HIDE_GENERATED_PARENTHESES, loia::nullopt},
    {Pid::LINE, loia::nullopt},
    {Pid::MIRROR_HEAD, loia::nullopt},
    {Pid::PITCH, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
    {Pid::SMALL, loia::nullopt},
    {Pid::STRING, loia::nullopt},
    {Pid::TPC1, loia::nullopt},
    {Pid::TPC2, loia::nullopt},
    {Pid::TUNING, loia::nullopt},
    {Pid::USER_VELOCITY, loia::nullopt},
    {Pid::VELO_TYPE, loia::nullopt},
};
static constexpr auto k_props_note = compose_props<merged_size(k_engraving_item, k_own_note)>(k_engraving_item, k_own_note);
static constexpr auto k_props_notehead = compose_props<merged_size(k_engraving_item, k_bsymbol)>(k_engraving_item, k_bsymbol);
static constexpr ElementPropertySpec k_own_noteline[] = {
    {Pid::BEGIN_HOOK_HEIGHT, MC::INDEPENDENT},
    {Pid::END_HOOK_HEIGHT, MC::INDEPENDENT},
    {Pid::NOTELINE_PLACEMENT, loia::nullopt},
};
static constexpr auto k_props_noteline = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_noteline)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_noteline);
static constexpr ElementPropertySpec k_own_ornament[] = {
    {Pid::INTERVAL_ABOVE, loia::nullopt},           {Pid::INTERVAL_BELOW, loia::nullopt},         {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
    {Pid::ORNAMENT_SHOW_ACCIDENTAL, loia::nullopt}, {Pid::ORNAMENT_SHOW_CUE_NOTE, loia::nullopt}, {Pid::START_ON_UPPER_NOTE, loia::nullopt},
};
static constexpr auto k_props_ornament =
    compose_props<merged_size(k_engraving_item, k_articulation, k_own_ornament)>(k_engraving_item, k_articulation, k_own_ornament);
static constexpr ElementPropertySpec k_own_ottava[] = {
    {Pid::BEGIN_HOOK_HEIGHT, MC::INDEPENDENT}, {Pid::BEGIN_TEXT, MC::STYLE_OVERRIDE}, {Pid::CONTINUE_TEXT, MC::STYLE_OVERRIDE},
    {Pid::NUMBERS_ONLY, loia::nullopt},        {Pid::OTTAVA_TYPE, loia::nullopt},
};
static constexpr auto k_props_ottava = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_ottava)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_ottava);
static constexpr auto k_props_page = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_palm_mute[] = {
    {Pid::END_HOOK_TYPE, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_palm_mute =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_palm_mute)>(
        k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_palm_mute);
static constexpr ElementPropertySpec k_own_parenthesis[] = {
    {Pid::HORIZONTAL_DIRECTION, loia::nullopt},
};
static constexpr auto k_props_parenthesis =
    compose_props<merged_size(k_engraving_item, k_own_parenthesis)>(k_engraving_item, k_own_parenthesis);
static constexpr ElementPropertySpec k_own_part[] = {
    {Pid::HIDE_STAVES_WHEN_INDIVIDUALLY_EMPTY, loia::nullopt},
    {Pid::HIDE_WHEN_EMPTY, loia::nullopt},
    {Pid::PREFER_SHARP_FLAT, loia::nullopt},
    {Pid::USE_DRUMSET, loia::nullopt},
    {Pid::VISIBLE, loia::nullopt},
};
static constexpr auto k_props_part = compose_props<merged_size(k_own_part)>(k_own_part);
static constexpr ElementPropertySpec k_own_partial_lyricsline[] = {
    {Pid::CENTER_BETWEEN_STAVES, loia::nullopt}, {Pid::DASH_GAP_LEN, MC::INDEPENDENT}, {Pid::DASH_LINE_LEN, MC::INDEPENDENT},
    {Pid::LINE_STYLE, MC::INDEPENDENT},          {Pid::PLACEMENT, MC::STYLE_OVERRIDE}, {Pid::VERSE, loia::nullopt},
};
static constexpr auto k_props_partial_lyricsline =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_own_partial_lyricsline)>(k_engraving_item, k_spanner, k_sline,
                                                                                               k_own_partial_lyricsline);
static constexpr ElementPropertySpec k_own_partial_tie[] = {
    {Pid::TIE_PLACEMENT, loia::nullopt},
};
static constexpr auto k_props_partial_tie = compose_props<merged_size(k_engraving_item, k_spanner, k_slur_tie, k_own_partial_tie)>(
    k_engraving_item, k_spanner, k_slur_tie, k_own_partial_tie);
static constexpr ElementPropertySpec k_own_pedal[] = {
    {Pid::BEGIN_TEXT, MC::STYLE_OVERRIDE},
    {Pid::CONTINUE_TEXT, MC::STYLE_OVERRIDE},
    {Pid::END_TEXT, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_pedal = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_pedal)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_pedal);
static constexpr ElementPropertySpec k_own_pick_scrape[] = {
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, MC::INDEPENDENT}, {Pid::BEGIN_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, MC::INDEPENDENT},   {Pid::BEGIN_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},   {Pid::END_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_HOOK_TYPE, MC::STYLE_OVERRIDE},          {Pid::END_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_WIDTH, MC::INDEPENDENT},
};
static constexpr auto k_props_pick_scrape =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_pick_scrape)>(
        k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_pick_scrape);
static constexpr ElementPropertySpec k_own_play_count_text[] = {
    {Pid::PLAY_COUNT_TEXT, loia::nullopt},
    {Pid::PLAY_COUNT_TEXT_SETTING, loia::nullopt},
};
static constexpr auto k_props_play_count_text =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_play_count_text)>(k_engraving_item, k_text_base, k_own_play_count_text);
static constexpr ElementPropertySpec k_own_playtech_annotation[] = {
    {Pid::PLAY, loia::nullopt},
    {Pid::PLAY_TECH_TYPE, loia::nullopt},
};
static constexpr auto k_props_playtech_annotation = compose_props<merged_size(k_engraving_item, k_text_base, k_own_playtech_annotation)>(
    k_engraving_item, k_text_base, k_own_playtech_annotation);
static constexpr ElementPropertySpec k_own_rasgueado[] = {
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, MC::INDEPENDENT}, {Pid::BEGIN_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, MC::INDEPENDENT},   {Pid::BEGIN_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},   {Pid::END_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_HOOK_TYPE, MC::STYLE_OVERRIDE},          {Pid::END_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_WIDTH, MC::INDEPENDENT},
};
static constexpr auto k_props_rasgueado =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_rasgueado)>(
        k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_rasgueado);
static constexpr auto k_props_rehearsal_mark = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_rest[] = {
    {Pid::ALIGN_WITH_OTHER_RESTS, loia::nullopt},
    {Pid::GAP, loia::nullopt},
};
static constexpr auto k_props_rest =
    compose_props<merged_size(k_engraving_item, k_chord_rest, k_own_rest)>(k_engraving_item, k_chord_rest, k_own_rest);
static constexpr auto k_props_root_item = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_segment[] = {
    {Pid::END_OF_MEASURE_CHANGE, loia::nullopt},
    {Pid::LEADING_SPACE, loia::nullopt},
};
static constexpr auto k_props_segment = compose_props<merged_size(k_engraving_item, k_own_segment)>(k_engraving_item, k_own_segment);
static constexpr ElementPropertySpec k_own_shared_part[] = {
    {Pid::HIDE_STAVES_WHEN_INDIVIDUALLY_EMPTY, loia::nullopt},
    {Pid::HIDE_WHEN_EMPTY, loia::nullopt},
    {Pid::PREFER_SHARP_FLAT, loia::nullopt},
    {Pid::SHARED_PART_ENABLED, loia::nullopt},
    {Pid::USE_DRUMSET, loia::nullopt},
    {Pid::VISIBLE, loia::nullopt},
};
static constexpr auto k_props_shared_part = compose_props<merged_size(k_own_shared_part)>(k_own_shared_part);
static constexpr auto k_props_slur =
    compose_props<merged_size(k_engraving_item, k_spanner, k_slur_tie)>(k_engraving_item, k_spanner, k_slur_tie);
static constexpr ElementPropertySpec k_own_sound_flag[] = {
    {Pid::APPLY_TO_ALL_STAVES, loia::nullopt},
    {Pid::PLAY, loia::nullopt},
    {Pid::SMALL, loia::nullopt},
};
static constexpr auto k_props_sound_flag =
    compose_props<merged_size(k_engraving_item, k_own_sound_flag)>(k_engraving_item, k_own_sound_flag);
static constexpr ElementPropertySpec k_own_spacer[] = {
    {Pid::SPACE, loia::nullopt},
};
static constexpr auto k_props_spacer = compose_props<merged_size(k_engraving_item, k_own_spacer)>(k_engraving_item, k_own_spacer);
static constexpr ElementPropertySpec k_own_staff[] = {
    {Pid::GENERATED, loia::nullopt},
    {Pid::HIDE_WHEN_EMPTY, loia::nullopt},
    {Pid::LINE_DISTANCE, loia::nullopt},
    {Pid::MAG, loia::nullopt},
    {Pid::PLAYBACK_VOICE1, loia::nullopt},
    {Pid::PLAYBACK_VOICE2, loia::nullopt},
    {Pid::PLAYBACK_VOICE3, loia::nullopt},
    {Pid::PLAYBACK_VOICE4, loia::nullopt},
    {Pid::SHOW_IF_ENTIRE_SYSTEM_EMPTY, loia::nullopt},
    {Pid::SHOW_MEASURE_NUMBERS, loia::nullopt},
    {Pid::SMALL, loia::nullopt},
    {Pid::STAFF_BARLINE_SPAN, loia::nullopt},
    {Pid::STAFF_BARLINE_SPAN_FROM, loia::nullopt},
    {Pid::STAFF_BARLINE_SPAN_TO, loia::nullopt},
    {Pid::STAFF_COLOR, loia::nullopt},
    {Pid::STAFF_CUTAWAY, loia::nullopt},
    {Pid::STAFF_HIDE_SYSTEM_BARLINE, loia::nullopt},
    {Pid::STAFF_INVISIBLE, MC::DERIVED},
    {Pid::STAFF_MERGE_MATCHING_RESTS, loia::nullopt},
    {Pid::STAFF_REFLECT_TRANSPOSITION, loia::nullopt},
    {Pid::STAFF_USERDIST, loia::nullopt},
    {Pid::VISIBLE, loia::nullopt},
};
static constexpr auto k_props_staff = compose_props<merged_size(k_own_staff)>(k_own_staff);
static constexpr auto k_props_staff_state = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr auto k_props_staff_text = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_stafftype_change[] = {
    {Pid::HEAD_SCHEME, loia::nullopt},
    {Pid::LINE_DISTANCE, loia::nullopt},
    {Pid::MAG, loia::nullopt},
    {Pid::SMALL, loia::nullopt},
    {Pid::STAFF_COLOR, loia::nullopt},
    {Pid::STAFF_GEN_CLEF, loia::nullopt},
    {Pid::STAFF_GEN_KEYSIG, loia::nullopt},
    {Pid::STAFF_GEN_TIMESIG, loia::nullopt},
    {Pid::STAFF_INSTRUMENT_LABEL_VISIBILITY, loia::nullopt},
    {Pid::STAFF_INVISIBLE, loia::nullopt},
    {Pid::STAFF_LINES, loia::nullopt},
    {Pid::STAFF_LONG_NAME, loia::nullopt},
    {Pid::STAFF_SHORT_NAME, loia::nullopt},
    {Pid::STAFF_SHOW_BARLINES, loia::nullopt},
    {Pid::STAFF_SHOW_LEDGERLINES, loia::nullopt},
    {Pid::STAFF_STEMLESS, loia::nullopt},
    {Pid::STAFF_YOFFSET, loia::nullopt},
    {Pid::STEP_OFFSET, loia::nullopt},
};
static constexpr auto k_props_stafftype_change =
    compose_props<merged_size(k_engraving_item, k_own_stafftype_change)>(k_engraving_item, k_own_stafftype_change);
static constexpr auto k_props_stave_sharing_label =
    compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr auto k_props_sticking = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_string_tunings[] = {
    {Pid::POSITION, MC::INDEPENDENT},
};
static constexpr auto k_props_string_tunings =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_string_tunings)>(k_engraving_item, k_text_base, k_own_string_tunings);
static constexpr auto k_props_symbol = compose_props<merged_size(k_engraving_item, k_bsymbol)>(k_engraving_item, k_bsymbol);
static constexpr auto k_props_system = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_system_divider[] = {
    {Pid::SYMBOLS_SIZE, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_system_divider =
    compose_props<merged_size(k_engraving_item, k_bsymbol, k_own_system_divider)>(k_engraving_item, k_bsymbol, k_own_system_divider);
static constexpr auto k_props_system_text = compose_props<merged_size(k_engraving_item, k_text_base)>(k_engraving_item, k_text_base);
static constexpr ElementPropertySpec k_own_tbox[] = {
    {Pid::PADDING_TO_NOTATION_ABOVE, loia::nullopt},
    {Pid::PADDING_TO_NOTATION_BELOW, loia::nullopt},
};
static constexpr auto k_props_tbox = compose_props<merged_size(k_engraving_item, k_box, k_own_tbox)>(k_engraving_item, k_box, k_own_tbox);
static constexpr ElementPropertySpec k_own_tapping[] = {
    {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_tapping =
    compose_props<merged_size(k_engraving_item, k_articulation, k_own_tapping)>(k_engraving_item, k_articulation, k_own_tapping);
static constexpr ElementPropertySpec k_own_tapping_text[] = {
    {Pid::MIN_DISTANCE, MC::INDEPENDENT},
    {Pid::PLACEMENT, MC::INDEPENDENT},
    {Pid::POSITION, MC::INDEPENDENT},
};
static constexpr auto k_props_tapping_text =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_tapping_text)>(k_engraving_item, k_text_base, k_own_tapping_text);
static constexpr ElementPropertySpec k_own_tempo_text[] = {
    {Pid::PLAY, loia::nullopt},
    {Pid::SYSTEM_FLAG, MC::STYLE_OVERRIDE},
    {Pid::TEMPO, loia::nullopt},
    {Pid::TEMPO_ALIGN_RIGHT_OF_REHEARSAL_MARK, loia::nullopt},
    {Pid::TEMPO_FOLLOW_TEXT, loia::nullopt},
};
static constexpr auto k_props_tempo_text =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_tempo_text)>(k_engraving_item, k_text_base, k_own_tempo_text);
static constexpr ElementPropertySpec k_own_text[] = {
    {Pid::MIN_DISTANCE, MC::INDEPENDENT},
    {Pid::PLACEMENT, MC::INDEPENDENT},
    {Pid::SYSTEM_FLAG, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_text =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_text)>(k_engraving_item, k_text_base, k_own_text);
static constexpr auto k_props_textline = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base);
static constexpr ElementPropertySpec k_own_tie[] = {
    {Pid::MASK_SLURTIE, loia::nullopt},
    {Pid::SLUR_DIRECTION, loia::nullopt},
    {Pid::SLUR_STYLE_TYPE, loia::nullopt},
    {Pid::TIE_PLACEMENT, loia::nullopt},
};
static constexpr auto k_props_tie =
    compose_props<merged_size(k_engraving_item, k_spanner, k_own_tie)>(k_engraving_item, k_spanner, k_own_tie);
static constexpr ElementPropertySpec k_own_timesig[] = {
    {Pid::DENOMINATOR_STRING, loia::nullopt}, {Pid::GROUP_NODES, loia::nullopt}, {Pid::IS_COURTESY, loia::nullopt},
    {Pid::NUMERATOR_STRING, loia::nullopt},   {Pid::SCALE, loia::nullopt},       {Pid::SHOW_COURTESY, loia::nullopt},
    {Pid::SYSTEM_FLAG, MC::DERIVED},          {Pid::TIMESIG, loia::nullopt},     {Pid::TIMESIG_STRETCH, loia::nullopt},
    {Pid::TIMESIG_TYPE, loia::nullopt},
};
static constexpr auto k_props_timesig = compose_props<merged_size(k_engraving_item, k_own_timesig)>(k_engraving_item, k_own_timesig);
static constexpr auto k_props_time_tick_anchor = compose_props<merged_size(k_engraving_item)>(k_engraving_item);
static constexpr ElementPropertySpec k_own_tremolobar[] = {
    {Pid::LINE_WIDTH, loia::nullopt},      {Pid::MAG, loia::nullopt}, {Pid::PLAY, loia::nullopt}, {Pid::TREMOLOBAR_CURVE, loia::nullopt},
    {Pid::TREMOLOBAR_TYPE, loia::nullopt},
};
static constexpr auto k_props_tremolobar =
    compose_props<merged_size(k_engraving_item, k_own_tremolobar)>(k_engraving_item, k_own_tremolobar);
static constexpr ElementPropertySpec k_own_tremolo_singlechord[] = {
    {Pid::PLAY, loia::nullopt},
    {Pid::TREMOLO_TYPE, loia::nullopt},
};
static constexpr auto k_props_tremolo_singlechord =
    compose_props<merged_size(k_engraving_item, k_own_tremolo_singlechord)>(k_engraving_item, k_own_tremolo_singlechord);
static constexpr ElementPropertySpec k_own_tremolo_twochord[] = {
    {Pid::BEAM_CROSS_STAFF_MOVE, loia::nullopt}, {Pid::BEAM_POS, loia::nullopt},      {Pid::PLAY, loia::nullopt},
    {Pid::STEM_DIRECTION, loia::nullopt},        {Pid::TREMOLO_STYLE, loia::nullopt}, {Pid::TREMOLO_TYPE, loia::nullopt},
    {Pid::USER_MODIFIED, loia::nullopt},
};
static constexpr auto k_props_tremolo_twochord =
    compose_props<merged_size(k_engraving_item, k_own_tremolo_twochord)>(k_engraving_item, k_own_tremolo_twochord);
static constexpr ElementPropertySpec k_own_trill[] = {
    {Pid::DASH_GAP_LEN, MC::INDEPENDENT}, {Pid::DASH_LINE_LEN, MC::INDEPENDENT}, {Pid::LINE_STYLE, MC::INDEPENDENT},
    {Pid::LINE_WIDTH, MC::INDEPENDENT},   {Pid::ORNAMENT_STYLE, loia::nullopt},  {Pid::PLACEMENT, MC::STYLE_OVERRIDE},
    {Pid::TRILL_TYPE, loia::nullopt},
};
static constexpr auto k_props_trill =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_own_trill)>(k_engraving_item, k_spanner, k_sline, k_own_trill);
static constexpr ElementPropertySpec k_own_triplet_feel[] = {
    {Pid::MIN_DISTANCE, MC::INDEPENDENT},
    {Pid::PLACEMENT, MC::INDEPENDENT},
};
static constexpr auto k_props_triplet_feel =
    compose_props<merged_size(k_engraving_item, k_text_base, k_own_triplet_feel)>(k_engraving_item, k_text_base, k_own_triplet_feel);
static constexpr ElementPropertySpec k_own_tuplet[] = {
    {Pid::ACTUAL_NOTES, loia::nullopt}, {Pid::ALIGN, loia::nullopt},
    {Pid::BRACKET_TYPE, loia::nullopt}, {Pid::DIRECTION, MC::STYLE_OVERRIDE},
    {Pid::DURATION, loia::nullopt},     {Pid::FONT_FACE, loia::nullopt},
    {Pid::FONT_SIZE, loia::nullopt},    {Pid::FONT_STYLE, loia::nullopt},
    {Pid::LINE_WIDTH, loia::nullopt},   {Pid::MIN_DISTANCE, MC::STYLE_OVERRIDE},
    {Pid::NORMAL_NOTES, loia::nullopt}, {Pid::NUMBER_TYPE, loia::nullopt},
    {Pid::P1, loia::nullopt},           {Pid::P2, loia::nullopt},
    {Pid::POSITION, loia::nullopt},     {Pid::SIZE_SPATIUM_DEPENDENT, MC::STYLE_OVERRIDE},
};
static constexpr auto k_props_tuplet = compose_props<merged_size(k_engraving_item, k_own_tuplet)>(k_engraving_item, k_own_tuplet);
static constexpr ElementPropertySpec k_own_vbox[] = {
    {Pid::PADDING_TO_NOTATION_ABOVE, loia::nullopt},
    {Pid::PADDING_TO_NOTATION_BELOW, loia::nullopt},
};
static constexpr auto k_props_vbox = compose_props<merged_size(k_engraving_item, k_box, k_own_vbox)>(k_engraving_item, k_box, k_own_vbox);
static constexpr ElementPropertySpec k_own_vibrato[] = {
    {Pid::DASH_GAP_LEN, MC::INDEPENDENT}, {Pid::DASH_LINE_LEN, MC::INDEPENDENT}, {Pid::LINE_STYLE, MC::INDEPENDENT},
    {Pid::LINE_WIDTH, MC::INDEPENDENT},   {Pid::PLACEMENT, MC::STYLE_OVERRIDE},  {Pid::VIBRATO_TYPE, loia::nullopt},
};
static constexpr auto k_props_vibrato =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_own_vibrato)>(k_engraving_item, k_spanner, k_sline, k_own_vibrato);
static constexpr ElementPropertySpec k_own_volta[] = {
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_TEXT_OFFSET, MC::STYLE_OVERRIDE},
    {Pid::CONTINUE_TEXT_OFFSET, MC::STYLE_OVERRIDE},
    {Pid::END_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_TEXT_OFFSET, MC::STYLE_OVERRIDE},
    {Pid::PLACEMENT, MC::INDEPENDENT},
    {Pid::VOLTA_ENDING, loia::nullopt},
};
static constexpr auto k_props_volta = compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_volta)>(
    k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_volta);
static constexpr ElementPropertySpec k_own_whammy_bar[] = {
    {Pid::BEGIN_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::BEGIN_LINE_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::BEGIN_TEXT, MC::STYLE_OVERRIDE},
    {Pid::END_FILLED_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_FILLED_ARROW_WIDTH, MC::INDEPENDENT},
    {Pid::END_HOOK_TYPE, MC::STYLE_OVERRIDE},
    {Pid::END_LINE_ARROW_HEIGHT, MC::INDEPENDENT},
    {Pid::END_LINE_ARROW_WIDTH, MC::INDEPENDENT},
};
static constexpr auto k_props_whammy_bar =
    compose_props<merged_size(k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_whammy_bar)>(
        k_engraving_item, k_spanner, k_sline, k_text_line_base, k_own_whammy_bar);

static constexpr ElementSpec k_element_specs[] = {
    {ElementType::ACCIDENTAL, "Accidental", k_props_accidental},
    {ElementType::AMBITUS, "Ambitus", k_props_ambitus},
    {ElementType::ARPEGGIO, "Arpeggio", k_props_arpeggio},
    {ElementType::ARTICULATION, "Articulation", k_props_articulation},
    {ElementType::BAGPIPE_EMBELLISHMENT, "BagpipeEmbellishment", k_props_bagpipe_embellishment},
    {ElementType::BAR_LINE, "BarLine", k_props_bar_line},
    {ElementType::BEAM, "Beam", k_props_beam},
    {ElementType::BEND, "Bend", k_props_bend},
    {ElementType::BRACKET_ITEM, "BracketItem", k_props_bracket_item},
    {ElementType::BREATH, "Breath", k_props_breath},
    {ElementType::CAPO, "Capo", k_props_capo},
    {ElementType::CHORD, "Chord", k_props_chord},
    {ElementType::CHORD_BRACKET, "ChordBracket", k_props_chord_bracket},
    {ElementType::CHORDLINE, "ChordLine", k_props_chordline},
    {ElementType::CLEF, "Clef", k_props_clef},
    {ElementType::DEAD_SLAPPED, "DeadSlapped", k_props_dead_slapped},
    {ElementType::DYNAMIC, "Dynamic", k_props_dynamic},
    {ElementType::EXPRESSION, "Expression", k_props_expression},
    {ElementType::FBOX, "FBox", k_props_fbox},
    {ElementType::FSYMBOL, "FSymbol", k_props_fsymbol},
    {ElementType::FERMATA, "Fermata", k_props_fermata},
    {ElementType::FIGURED_BASS, "FiguredBass", k_props_figured_bass},
    {ElementType::FIGURED_BASS_ITEM, "FiguredBassItem", k_props_figured_bass_item},
    {ElementType::FINGERING, "Fingering", k_props_fingering},
    {ElementType::FRET_DIAGRAM, "FretDiagram", k_props_fret_diagram},
    {ElementType::GLISSANDO, "Glissando", k_props_glissando},
    {ElementType::GRADUAL_TEMPO_CHANGE, "GradualTempoChange", k_props_gradual_tempo_change},
    {ElementType::GUITAR_BEND, "GuitarBend", k_props_guitar_bend},
    {ElementType::HBOX, "HBox", k_props_hbox},
    {ElementType::HAIRPIN, "HairPin", k_props_hairpin},
    {ElementType::HAMMER_ON_PULL_OFF, "HammerOnPullOff", k_props_hammer_on_pull_off},
    {ElementType::HARMONIC_MARK, "HarmonicMark", k_props_harmonic_mark},
    {ElementType::HARMONY, "Harmony", k_props_harmony},
    {ElementType::HARP_DIAGRAM, "HarpPedalDiagram", k_props_harp_diagram},
    {ElementType::IMAGE, "Image", k_props_image},
    {ElementType::INSTRUMENT_CHANGE, "InstrumentChange", k_props_instrument_change},
    {ElementType::INSTRUMENT_NAME, "InstrumentName", k_props_instrument_name},
    {ElementType::JUMP, "Jump", k_props_jump},
    {ElementType::KEYSIG, "KeySig", k_props_keysig},
    {ElementType::LAISSEZ_VIB, "LaissezVib", k_props_laissez_vib},
    {ElementType::LAYOUT_BREAK, "LayoutBreak", k_props_layout_break},
    {ElementType::LET_RING, "LetRing", k_props_let_ring},
    {ElementType::LYRICS, "Lyrics", k_props_lyrics},
    {ElementType::LYRICSLINE, "LyricsLine", k_props_lyricsline},
    {ElementType::MMREST, "MMRest", k_props_mmrest},
    {ElementType::MMREST_RANGE, "MMRestRange", k_props_mmrest_range},
    {ElementType::MARKER, "Marker", k_props_marker},
    {ElementType::MEASURE, "Measure", k_props_measure},
    {ElementType::MEASURE_NUMBER, "MeasureNumber", k_props_measure_number},
    {ElementType::MEASURE_REPEAT, "MeasureRepeat", k_props_measure_repeat},
    {ElementType::NOTE, "Note", k_props_note},
    {ElementType::NOTEHEAD, "NoteHead", k_props_notehead},
    {ElementType::NOTELINE, "NoteLine", k_props_noteline},
    {ElementType::ORNAMENT, "Ornament", k_props_ornament},
    {ElementType::OTTAVA, "Ottava", k_props_ottava},
    {ElementType::PAGE, "Page", k_props_page},
    {ElementType::PALM_MUTE, "PalmMute", k_props_palm_mute},
    {ElementType::PARENTHESIS, "Parenthesis", k_props_parenthesis},
    {ElementType::PART, "Part", k_props_part},
    {ElementType::PARTIAL_LYRICSLINE, "PartialLyricsLine", k_props_partial_lyricsline},
    {ElementType::PARTIAL_TIE, "PartialTie", k_props_partial_tie},
    {ElementType::PEDAL, "Pedal", k_props_pedal},
    {ElementType::PICK_SCRAPE, "PickScrape", k_props_pick_scrape},
    {ElementType::PLAY_COUNT_TEXT, "PlayCountText", k_props_play_count_text},
    {ElementType::PLAYTECH_ANNOTATION, "PlayTechAnnotation", k_props_playtech_annotation},
    {ElementType::RASGUEADO, "Rasgueado", k_props_rasgueado},
    {ElementType::REHEARSAL_MARK, "RehearsalMark", k_props_rehearsal_mark},
    {ElementType::REST, "Rest", k_props_rest},
    {ElementType::ROOT_ITEM, "RootItem", k_props_root_item},
    {ElementType::SCORE, "Score", {}},
    {ElementType::SEGMENT, "Segment", k_props_segment},
    {ElementType::SHARED_PART, "SharedPart", k_props_shared_part},
    {ElementType::SLUR, "Slur", k_props_slur},
    {ElementType::SOUND_FLAG, "SoundFlag", k_props_sound_flag},
    {ElementType::SPACER, "Spacer", k_props_spacer},
    {ElementType::STAFF, "Staff", k_props_staff},
    {ElementType::STAFF_STATE, "StaffState", k_props_staff_state},
    {ElementType::STAFF_TEXT, "StaffText", k_props_staff_text},
    {ElementType::STAFFTYPE_CHANGE, "StaffTypeChange", k_props_stafftype_change},
    {ElementType::STAVE_SHARING_LABEL, "StaveSharingLabel", k_props_stave_sharing_label},
    {ElementType::STICKING, "Sticking", k_props_sticking},
    {ElementType::STRING_TUNINGS, "StringTunings", k_props_string_tunings},
    {ElementType::SYMBOL, "Symbol", k_props_symbol},
    {ElementType::SYSTEM, "System", k_props_system},
    {ElementType::SYSTEM_DIVIDER, "SystemDivider", k_props_system_divider},
    {ElementType::SYSTEM_TEXT, "SystemText", k_props_system_text},
    {ElementType::TBOX, "TBox", k_props_tbox},
    {ElementType::TAPPING, "Tapping", k_props_tapping},
    {ElementType::TAPPING_TEXT, "TappingText", k_props_tapping_text},
    {ElementType::TEMPO_TEXT, "Tempo", k_props_tempo_text},
    {ElementType::TEXT, "Text", k_props_text},
    {ElementType::TEXTLINE, "TextLine", k_props_textline},
    {ElementType::TIE, "Tie", k_props_tie},
    {ElementType::TIMESIG, "TimeSig", k_props_timesig},
    {ElementType::TIME_TICK_ANCHOR, "TimeTickAnchor", k_props_time_tick_anchor},
    {ElementType::TREMOLOBAR, "TremoloBar", k_props_tremolobar},
    {ElementType::TREMOLO_SINGLECHORD, "TremoloSingleChord", k_props_tremolo_singlechord},
    {ElementType::TREMOLO_TWOCHORD, "TremoloTwoChord", k_props_tremolo_twochord},
    {ElementType::TRILL, "Trill", k_props_trill},
    {ElementType::TRIPLET_FEEL, "TripletFeel", k_props_triplet_feel},
    {ElementType::TUPLET, "Tuplet", k_props_tuplet},
    {ElementType::VBOX, "VBox", k_props_vbox},
    {ElementType::VIBRATO, "Vibrato", k_props_vibrato},
    {ElementType::VOLTA, "Volta", k_props_volta},
    {ElementType::WHAMMY_BAR, "WhammyBar", k_props_whammy_bar},
};

static constexpr loia::usize k_element_spec_count = sizeof(k_element_specs) / sizeof(k_element_specs[0]);

consteval loia::Array<loia::i16, 256> make_type_index() {
    loia::Array<loia::i16, 256> idx{};
    idx.fill(-1);
    for (loia::usize i = 0; i < k_element_spec_count; ++i) {
        const auto &spec = k_element_specs[i];
        if (i > 0 && !(k_element_specs[i - 1].xml_name < spec.xml_name)) {
            loia::consteval_fail("k_element_specs must be strictly sorted by xml_name");
        }
        const auto key = static_cast<unsigned char>(spec.type);
        if (idx[key] != -1) loia::consteval_fail("duplicate ElementType in k_element_specs");
        idx[key] = static_cast<loia::i16>(i);
        for (loia::usize j = 1; j < spec.properties.size(); ++j) {
            if (!(static_cast<int>(spec.properties[j - 1].pid) < static_cast<int>(spec.properties[j].pid))) {
                loia::consteval_fail("ElementSpec::properties must be strictly sorted by Pid");
            }
        }
    }
    return idx;
}

static constexpr auto k_type_index = make_type_index();

} // namespace

loia::Span<const ElementSpec> element_specs() noexcept { return k_element_specs; }

const ElementSpec *element_spec(ElementType type) noexcept {
    const loia::i16 idx = k_type_index[static_cast<unsigned char>(type)];
    return idx >= 0 ? &k_element_specs[static_cast<loia::usize>(idx)] : nullptr;
}

const ElementSpec *element_spec(loia::StrView xml_name) noexcept {
    const auto *begin = k_element_specs;
    const auto *end = k_element_specs + k_element_spec_count;
    const auto *it =
        loia::lower_bound(begin, end, xml_name, [](const ElementSpec &s, loia::StrView key) noexcept { return s.xml_name < key; });
    return it != end && it->xml_name == xml_name ? it : nullptr;
}

loia::Optional<MutationClass> element_property_mutation(ElementType type, Pid pid) noexcept {
    const ElementSpec *spec = element_spec(type);
    if (!spec) return loia::nullopt;
    const auto *begin = spec->properties.begin();
    const auto *end = spec->properties.end();
    const auto *it = loia::lower_bound(
        begin, end, pid, [](const ElementPropertySpec &p, Pid key) noexcept { return static_cast<int>(p.pid) < static_cast<int>(key); });
    if (it == end || it->pid != pid) return loia::nullopt;
    return it->override_.value_or(property_spec(pid).mutation);
}

} // namespace engrave::score
