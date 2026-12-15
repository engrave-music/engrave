// SPDX-License-Identifier: GPL-3.0-only
module engrave.io.mscx;

import loia;
import engrave.score.types;
import engrave.score.dom;

extern "C++" {
namespace engrave::score::write {
namespace {

inline constexpr loia::usize expected_sid_count = 2079;
inline constexpr loia::usize expected_five_only_sid_count = 107;
inline constexpr loia::usize expected_element_type_count = 149;

static_assert(static_cast<loia::usize>(Sid::STYLES) == expected_sid_count,
              "Classify new Sid entries in write470table.cpp before updating expected_sid_count.");
static_assert(static_cast<loia::usize>(Sid::JIANPU_DURATION_LINE_THICKNESS) + 1 == static_cast<loia::usize>(Sid::STYLES),
              "Appended Sid detected: classify its 4.70 disposition in write470table.cpp.");
static_assert(tot_element_types == expected_element_type_count,
              "Classify new ElementType entries in write470table.cpp before updating expected_element_type_count.");

consteval loia::Array<Feature470, static_cast<loia::usize>(Feature470Id::COUNT)> build_features_470() {
    loia::Array<Feature470, static_cast<loia::usize>(Feature470Id::COUNT)> table{};
    loia::Array<bool, static_cast<loia::usize>(Feature470Id::COUNT)> seen{};
    loia::usize count = 0;

    const auto set = [&](Feature470Id id, Disposition470 disp, loia::StrView code, loia::StrView message, loia::StrView object_kind) {
        const auto idx = static_cast<loia::usize>(id);
        if (idx >= table.size() || seen[idx]) {
            loia::consteval_fail("duplicate or out-of-range Feature470Id");
        }
        if (disp == Disposition470::OMIT_WITH_WARNING || disp == Disposition470::REJECT) {
            if (!code.starts_with("B470_") || message.empty()) {
                loia::consteval_fail("OMIT_WITH_WARNING and REJECT features require B470_ code and non-empty message");
            }
        }
        table[idx] = Feature470{id, disp, code, message, object_kind};
        seen[idx] = true;
        ++count;
    };

    constexpr loia::StrView unsupported_code = "B470_UNSUPPORTED_FEATURE";
    constexpr loia::StrView unsupported_msg = "Cannot write 4.70: the source feature has no defined downgrade.";

    set(Feature470Id::PRESERVED, Disposition470::PRESERVE, {}, {}, {});
    set(Feature470Id::UNSUPPORTED_TARGET, Disposition470::REJECT, "B470_UNSUPPORTED_TARGET", "Cannot write the requested score version.",
        "request");
    set(Feature470Id::INVALID_TIE, Disposition470::REJECT, "B470_INVALID_TIE", "Cannot write 4.70: tied notes have different pitches.",
        "tie");
    set(Feature470Id::UNSUPPORTED_FEATURE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});

    // OMIT_WITH_WARNING (frozen B470_* codes & messages — see docs/write470.md)
    set(Feature470Id::SHARED_PART, Disposition470::OMIT_WITH_WARNING, "B470_SHARED_PART_DROPPED",
        "Shared-part mapping was removed; its staves and content were retained as ordinary parts.", "shared_part");
    set(Feature470Id::STAVE_SHARING_LABEL, Disposition470::OMIT_WITH_WARNING, "B470_STAVE_SHARING_LABEL_DROPPED",
        "Stave-sharing label was removed.", "stave_sharing_label");
    set(Feature470Id::MASK_SLURS_STYLE, Disposition470::OMIT_WITH_WARNING, "B470_MASK_STYLE_DROPPED",
        "Score style maskSlurs was omitted. 4.70 draws without masking.", "score");
    set(Feature470Id::MASK_TIES_STYLE, Disposition470::OMIT_WITH_WARNING, "B470_MASK_STYLE_DROPPED",
        "Score style maskTies was omitted. 4.70 draws without masking.", "score");
    set(Feature470Id::LYRICS_STACKING_ORDER_STYLE, Disposition470::OMIT_WITH_WARNING, "B470_LYRICS_STACKING_STYLE_DROPPED",
        "Score style lyricsStackingOrder was omitted. 4.70 places lyrics after pedals.", "score");
    set(Feature470Id::PAGE_LOCK, Disposition470::OMIT_WITH_WARNING, "B470_PAGE_LOCK_DROPPED", "Page lock was removed.", "page_lock");
    set(Feature470Id::MMREST_DECORATION, Disposition470::OMIT_WITH_WARNING, "B470_MMREST_DECORATION_DROPPED",
        "Multi-measure rest decoration was removed.", "measure");
    set(Feature470Id::TEMPO_BEAT_UNIT, Disposition470::OMIT_WITH_WARNING, "B470_TEMPO_BEAT_UNIT_DROPPED",
        "Explicit tempo beat unit was omitted. Tempo and display text were retained.", "tempo");
    set(Feature470Id::GROUP_BRACKET, Disposition470::OMIT_WITH_WARNING, "B470_GROUP_BRACKET_DROPPED", "Group bracket was removed.",
        "group_bracket");
    set(Feature470Id::INSTRUMENT_GROUP_NAME, Disposition470::OMIT_WITH_WARNING, "B470_INSTRUMENT_GROUP_NAME_DROPPED",
        "Instrument group-name override was removed.", "part");

    // CONVERT (defined downgrade / legacy serialization)
    set(Feature470Id::LEGACY_INSTRUMENT_NAMES, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_BRACKET_ATTRIBUTES, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_SPANNER_CONNECTORS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NOTE_DISPLAY, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NOTE_PAREN_GROUP, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_HARMONY_CASE, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_GUITAR_BEND_TYPE, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_BEAM_FRAGMENT, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_SPANNER_SEGMENTS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_MEASURE_REPEAT_TICK, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_CHORDLINE_OFFSETS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_PART_TRACK_NAME, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_INLINE_EXCERPTS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_SPANNER_LINKS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_PARENTHESIS_LINKS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_LYRICS_LINE_TRACK, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NEUTRAL_MASK_OMIT, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NEUTRAL_EXCLUDE_V_ALIGN, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NEUTRAL_JIANPU_KEYSIG, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NEUTRAL_REPEAT_OFFSET, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_NEUTRAL_PARTIAL_LYRICS, Disposition470::CONVERT, {}, {}, {});
    set(Feature470Id::LEGACY_STAFF_LABEL_OMIT, Disposition470::CONVERT, {}, {}, {});

    // REJECT (specific 5.0-only constructs refused by planner)
    set(Feature470Id::JIANPU_STAFF_TYPE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::JIANPU_TEXT_STYLE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::JIANPU_KEYSIG_NUMBERING, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::ACTIVE_MASK_SLURTIE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::ACTIVE_SPANNER_TEXT_SPATIUM_DEP, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::ACTIVE_LYRICS_CENTER_BETWEEN_STAVES, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::ACTIVE_PARTIAL_LYRICS_CENTER, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_TREMOLO_SUBTYPE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_TREMOLO_STEM_DIRECTION, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_BEAM_FRAGMENT, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_SPANNER_SEGMENT_OVERRIDE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_CHORDLINE_OFFSET, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::ACTIVE_HARMONY_EXCLUDE_VERTICAL_ALIGN, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_HARMONY_CASE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::ACTIVE_MEASURE_REPEAT_NUMBER_OFFSET, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_GUITAR_BEND_TYPE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_STAFFTYPE_CHANGE_LABEL, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_BRACKET_TYPE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_STAFF_LABEL_POSITION, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::INVALID_INSTRUMENT_LABEL_XML, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_NOTE_PAREN_GROUP, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_SPANNER_ENDPOINT, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::AUTHORED_AUTOMATION, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_EXCERPT_INITIAL_PART_ID, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_EXCERPT_TRACKLIST, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_STYLE_VALUE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_CHORD_LIST, Disposition470::REJECT, unsupported_code, unsupported_msg, {});
    set(Feature470Id::UNSUPPORTED_ELEMENT_TYPE, Disposition470::REJECT, unsupported_code, unsupported_msg, {});

    if (count != table.size()) {
        loia::consteval_fail("unclassified Feature470Id entry");
    }
    return table;
}

inline constexpr auto features_table = build_features_470();

consteval loia::Array<Sid470Entry, static_cast<loia::usize>(Sid::STYLES)> build_sids_470() {
    loia::Array<Sid470Entry, static_cast<loia::usize>(Sid::STYLES)> table{};
    loia::Array<bool, static_cast<loia::usize>(Sid::STYLES)> seen{};
    loia::usize five_only = 0;

    const auto set = [&](Sid sid, Disposition470 disp, Sid470Gate gate, Feature470Id owner) {
        const auto idx = static_cast<loia::usize>(sid);
        if (idx >= table.size() || seen[idx] || disp == Disposition470::PRESERVE) {
            loia::consteval_fail("invalid or duplicate 4.70 Sid entry");
        }
        if (owner == Feature470Id::PRESERVED) {
            loia::consteval_fail("5.0-only Sid drop/rejection must reference its owning Feature470Id");
        }
        table[idx] = Sid470Entry{disp, gate, owner};
        seen[idx] = true;
        ++five_only;
    };

    // Styles projected by legacy instrument name conversion (14).
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NAMES_FORMAT_LONG, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NAMES_FORMAT_SHORT, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NAMES_ALIGN_INCLUDE_GROUP_BRACKETS, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_MULTIPLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NUMERALS_ORIENTATION, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NUMERALS_VERTICAL_THRESHOLD, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NUMERALS_HORIZONTAL_THRESHOLD, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_ENABLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_THRESHOLD, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::LEGACY_INSTRUMENT_NAMES);

    // Styles owned by SHARED_PART (10).
    set(Sid::TEXT_FOR_UNISON_LABEL, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::UNISON_LABEL_RESTATE_ON_NEW_SYSTEM, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::SHARED_ON_STAFF_NUMERALS_FOLLOW_INSTRUMENT_NUMERALS, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_SINGLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_MULTIPLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_ENABLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_THRESHOLD, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::STAVE_SHARING_INSTR_CHANGE_PLAYER_NUM, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::STAVE_SHARING_CHANGE_MIN_DISTANCE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::ENABLE_STAVE_SHARING, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);
    set(Sid::ALLOW_VOICE_CROSSING, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::SHARED_PART);

    // Styles owned by INSTRUMENT_GROUP_NAME (4).
    set(Sid::WINDS_NAME_BY_GROUP, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::INSTRUMENT_GROUP_NAME);
    set(Sid::VOCALS_NAME_BY_GROUP, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::INSTRUMENT_GROUP_NAME);
    set(Sid::STRINGS_NAME_BY_GROUP, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::INSTRUMENT_GROUP_NAME);
    set(Sid::OTHERS_NAME_BY_GROUP, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::INSTRUMENT_GROUP_NAME);

    // Styles owned by GROUP_BRACKET (23).
    set(Sid::GROUP_BRACKET_LINE_WIDTH, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_HOOK_LEN, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_TEXT_ORIENTATION, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_TEXT_ALIGN, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_HANG_TEXT_INTO_MARGIN, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_NAMES, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_GROUP_BRACKET, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FONT_FACE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FONT_SIZE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_LINE_SPACING, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FONT_SPATIUM_DEPENDENT, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FONT_STYLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_COLOR, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_ALIGN, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_OFFSET, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FRAME_TYPE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FRAME_PADDING, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FRAME_WIDTH, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FRAME_ROUND, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FRAME_FG_COLOR, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_FRAME_BG_COLOR, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_POSITION, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);
    set(Sid::GROUP_BRACKET_MUSICAL_SYMBOL_SIZE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::GROUP_BRACKET);

    // Styles owned by STAVE_SHARING_LABEL (19).
    set(Sid::STAVE_SHARING_LABEL_FONT_FACE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FONT_SIZE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_LINE_SPACING, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FONT_SPATIUM_DEPENDENT, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FONT_STYLE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_COLOR, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_ALIGN, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_OFFSET_TYPE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_PLACEMENT, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_POS_ABOVE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_POS_BELOW, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_MIN_DISTANCE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FRAME_TYPE, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FRAME_PADDING, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FRAME_WIDTH, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FRAME_ROUND, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FRAME_FG_COLOR, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_FRAME_BG_COLOR, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);
    set(Sid::STAVE_SHARING_LABEL_POSITION, Disposition470::CONVERT, Sid470Gate::NONE, Feature470Id::STAVE_SHARING_LABEL);

    // Feature-gated 5.0-only styles (36): 3 OMIT_WITH_WARNING + 33 REJECT.
    set(Sid::MASK_SLURS, Disposition470::OMIT_WITH_WARNING, Sid470Gate::SLURS_EXPLICIT, Feature470Id::MASK_SLURS_STYLE);
    set(Sid::MASK_TIES, Disposition470::OMIT_WITH_WARNING, Sid470Gate::TIES_EXPLICIT, Feature470Id::MASK_TIES_STYLE);
    set(Sid::LYRICS_STACKING_ORDER, Disposition470::OMIT_WITH_WARNING, Sid470Gate::LYRICS, Feature470Id::LYRICS_STACKING_ORDER_STYLE);

    set(Sid::INSTRUMENT_NAMES_ALIGN_LONG, Disposition470::REJECT, Sid470Gate::NAMES, Feature470Id::UNSUPPORTED_STYLE_VALUE);
    set(Sid::INSTRUMENT_NAMES_ALIGN_SHORT, Disposition470::REJECT, Sid470Gate::NAMES, Feature470Id::UNSUPPORTED_STYLE_VALUE);
    set(Sid::INSTRUMENT_NAMES_STACK_VERTICALLY, Disposition470::REJECT, Sid470Gate::NAMES, Feature470Id::UNSUPPORTED_STYLE_VALUE);

    set(Sid::DASH_BAR_WIDTH, Disposition470::REJECT, Sid470Gate::DASHED_BARS, Feature470Id::UNSUPPORTED_STYLE_VALUE);
    set(Sid::DASH_BAR_DASH, Disposition470::REJECT, Sid470Gate::DASHED_BARS, Feature470Id::UNSUPPORTED_STYLE_VALUE);
    set(Sid::DASH_BAR_GAP, Disposition470::REJECT, Sid470Gate::DASHED_BARS, Feature470Id::UNSUPPORTED_STYLE_VALUE);

    set(Sid::LYRICS_AUTO_CENTER_ON_GRAND_STAFF, Disposition470::REJECT, Sid470Gate::LYRICS_AND_GRAND_STAFF,
        Feature470Id::UNSUPPORTED_STYLE_VALUE);
    set(Sid::LYRICS_AUTO_CENTER_ON_VOCAL_STAVES, Disposition470::REJECT, Sid470Gate::LYRICS_AND_VOCAL_STAVES,
        Feature470Id::UNSUPPORTED_STYLE_VALUE);
    set(Sid::DYNAMICS_HAIRPINS_AUTO_CENTER_ON_VOCAL_STAVES, Disposition470::REJECT, Sid470Gate::DYNAMICS_AND_VOCAL_STAVES,
        Feature470Id::UNSUPPORTED_STYLE_VALUE);

    set(Sid::JIANPU_NUMBER_FONT_FACE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FONT_SIZE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_LINE_SPACING, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FONT_SPATIUM_DEPENDENT, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FONT_STYLE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_COLOR, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_ALIGN, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_OFFSET, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FRAME_TYPE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FRAME_PADDING, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FRAME_WIDTH, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FRAME_ROUND, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FRAME_FG_COLOR, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_FRAME_BG_COLOR, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_POSITION, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_MUSICAL_SYMBOL_SIZE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_NUMBER_VERTICAL_DISTANCE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_VOICE_VERTICAL_DISTANCE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_OCTAVE_DOT_RADIUS, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_OCTAVE_DOT_DISTANCE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_DIMINUTION_BEAM_THICKNESS, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_DIMINUTION_BEAM_DISTANCE, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);
    set(Sid::JIANPU_DURATION_LINE_THICKNESS, Disposition470::REJECT, Sid470Gate::JIANPU, Feature470Id::JIANPU_STAFF_TYPE);

    if (five_only != expected_five_only_sid_count) {
        loia::consteval_fail("4.70 five-only Sid count mismatch");
    }
    return table;
}

inline constexpr auto sids_table = build_sids_470();
inline constexpr loia::Array<Sid, 3> warning_sids_order{Sid::MASK_SLURS, Sid::MASK_TIES, Sid::LYRICS_STACKING_ORDER};

consteval bool verify_warning_sids_match_table() {
    loia::usize table_warn_count = 0;
    for (const auto &entry : sids_table) {
        if (entry.disposition == Disposition470::OMIT_WITH_WARNING) ++table_warn_count;
    }
    if (table_warn_count != warning_sids_order.size()) return false;
    for (Sid sid : warning_sids_order) {
        if (sids_table[static_cast<loia::usize>(sid)].disposition != Disposition470::OMIT_WITH_WARNING) return false;
    }
    return true;
}

static_assert(verify_warning_sids_match_table(), "warning_sids_order must exactly match OMIT_WITH_WARNING Sid entries");

consteval loia::Array<ElementType470Entry, tot_element_types> build_element_types_470() {
    loia::Array<ElementType470Entry, tot_element_types> table{};
    loia::Array<bool, tot_element_types> seen{};
    loia::usize count = 0;

    const auto set = [&](ElementType type, Disposition470 disp, Feature470Id feature, bool voice = false, bool voice_spanner = false) {
        const auto idx = static_cast<loia::usize>(type);
        if (idx >= table.size() || seen[idx]) {
            loia::consteval_fail("duplicate or out-of-range ElementType in 4.70 table");
        }
        if (features_table[static_cast<loia::usize>(feature)].disposition != disp) {
            loia::consteval_fail("ElementType disposition does not match its Feature470 row");
        }
        table[idx] = ElementType470Entry{disp, feature, voice, voice_spanner};
        seen[idx] = true;
        ++count;
    };

    const auto preserve = [&](ElementType type, bool voice = false, bool voice_spanner = false) {
        set(type, Disposition470::PRESERVE, Feature470Id::PRESERVED, voice, voice_spanner);
    };
    const auto convert = [&](ElementType type, Feature470Id feature, bool voice = false, bool voice_spanner = false) {
        set(type, Disposition470::CONVERT, feature, voice, voice_spanner);
    };
    const auto omit = [&](ElementType type, Feature470Id feature, bool voice = false) {
        set(type, Disposition470::OMIT_WITH_WARNING, feature, voice, false);
    };
    const auto reject = [&](ElementType type, Feature470Id feature = Feature470Id::UNSUPPORTED_ELEMENT_TYPE) {
        set(type, Disposition470::REJECT, feature, false, false);
    };

    // Invalid & structural containers
    reject(ElementType::INVALID);
    reject(ElementType::BRACKET_ITEM);
    reject(ElementType::PART);
    omit(ElementType::SHARED_PART, Feature470Id::SHARED_PART);
    reject(ElementType::STAFF);
    reject(ElementType::SCORE);
    reject(ElementType::MEASURE);
    reject(ElementType::SEGMENT);
    reject(ElementType::SYSTEM);
    reject(ElementType::PAGE);
    reject(ElementType::ROOT_ITEM);
    reject(ElementType::DUMMY);
    reject(ElementType::BRACKET);
    reject(ElementType::INSTRUMENT_NAME);
    reject(ElementType::STAFF_LINES);
    reject(ElementType::LEDGER_LINE);
    reject(ElementType::NOTEHEAD);
    reject(ElementType::TAB_DURATION_SYMBOL);
    reject(ElementType::GRACE_NOTES_GROUP);
    reject(ElementType::TIME_TICK_ANCHOR);
    reject(ElementType::MMREST);
    reject(ElementType::TEXTLINE_BASE);

    // Unsupported authored/5.0-only types
    reject(ElementType::IMAGE);
    reject(ElementType::TRIPLET_FEEL);
    reject(ElementType::GUITAR_BEND_HOLD);
    reject(ElementType::GUITAR_BEND_TEXT);
    reject(ElementType::HAMMER_ON_PULL_OFF_TEXT);
    reject(ElementType::TAPPING_HALF_SLUR);
    reject(ElementType::JIANPU_OCTAVE_DOT, Feature470Id::JIANPU_STAFF_TYPE);
    reject(ElementType::JIANPU_DURATION_LINE, Feature470Id::JIANPU_STAFF_TYPE);

    // Spanner segments (layout-generated, never directly inspected)
    reject(ElementType::SLUR_SEGMENT);
    reject(ElementType::TIE_SEGMENT);
    reject(ElementType::LAISSEZ_VIB_SEGMENT);
    reject(ElementType::PARTIAL_TIE_SEGMENT);
    reject(ElementType::VOLTA_SEGMENT);
    reject(ElementType::HAIRPIN_SEGMENT);
    reject(ElementType::OTTAVA_SEGMENT);
    reject(ElementType::TRILL_SEGMENT);
    reject(ElementType::LET_RING_SEGMENT);
    reject(ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT);
    reject(ElementType::VIBRATO_SEGMENT);
    reject(ElementType::PALM_MUTE_SEGMENT);
    reject(ElementType::WHAMMY_BAR_SEGMENT);
    reject(ElementType::RASGUEADO_SEGMENT);
    reject(ElementType::HARMONIC_MARK_SEGMENT);
    reject(ElementType::PICK_SCRAPE_SEGMENT);
    reject(ElementType::TEXTLINE_SEGMENT);
    reject(ElementType::PEDAL_SEGMENT);
    reject(ElementType::LYRICSLINE_SEGMENT);
    reject(ElementType::PARTIAL_LYRICSLINE_SEGMENT);
    reject(ElementType::GLISSANDO_SEGMENT);
    reject(ElementType::NOTELINE_SEGMENT);
    reject(ElementType::GUITAR_BEND_SEGMENT);
    reject(ElementType::GUITAR_BEND_HOLD_SEGMENT);
    reject(ElementType::HAMMER_ON_PULL_OFF_SEGMENT);
    reject(ElementType::TAPPING_HALF_SLUR_SEGMENT);

    // OMIT_WITH_WARNING notation item
    omit(ElementType::STAVE_SHARING_LABEL, Feature470Id::STAVE_SHARING_LABEL, /*voice=*/true);

    // Preserved & converted notation items (matches ScorePlanner::inspect + voice_item + voice_spanner)
    preserve(ElementType::ACCIDENTAL);
    preserve(ElementType::AMBITUS, /*voice=*/true);
    preserve(ElementType::ARPEGGIO, /*voice=*/true);
    preserve(ElementType::ARTICULATION, /*voice=*/true);
    preserve(ElementType::BAGPIPE_EMBELLISHMENT);
    preserve(ElementType::BAR_LINE, /*voice=*/true);
    convert(ElementType::BEAM, Feature470Id::LEGACY_BEAM_FRAGMENT, /*voice=*/true);
    preserve(ElementType::BEND, /*voice=*/true);
    preserve(ElementType::BREATH, /*voice=*/true);
    preserve(ElementType::CAPO, /*voice=*/true);
    convert(ElementType::CHORD, Feature470Id::LEGACY_NOTE_PAREN_GROUP, /*voice=*/true);
    preserve(ElementType::CHORD_BRACKET);
    convert(ElementType::CHORDLINE, Feature470Id::LEGACY_CHORDLINE_OFFSETS, /*voice=*/true);
    preserve(ElementType::CLEF, /*voice=*/true);
    preserve(ElementType::DEAD_SLAPPED);
    preserve(ElementType::DYNAMIC, /*voice=*/true);
    preserve(ElementType::EXPRESSION, /*voice=*/true);
    preserve(ElementType::FBOX);
    preserve(ElementType::FERMATA, /*voice=*/true);
    preserve(ElementType::FIGURED_BASS, /*voice=*/true);
    preserve(ElementType::FIGURED_BASS_ITEM);
    preserve(ElementType::FINGERING, /*voice=*/true);
    preserve(ElementType::FRET_DIAGRAM, /*voice=*/true);
    preserve(ElementType::FSYMBOL, /*voice=*/true);
    convert(ElementType::GLISSANDO, Feature470Id::LEGACY_SPANNER_CONNECTORS);
    convert(ElementType::GRADUAL_TEMPO_CHANGE, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::GUITAR_BEND, Feature470Id::LEGACY_GUITAR_BEND_TYPE);
    convert(ElementType::HAIRPIN, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::HAMMER_ON_PULL_OFF, Feature470Id::LEGACY_SPANNER_CONNECTORS);
    convert(ElementType::HARMONIC_MARK, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::HARMONY, Feature470Id::LEGACY_HARMONY_CASE, /*voice=*/true);
    preserve(ElementType::HARP_DIAGRAM, /*voice=*/true);
    preserve(ElementType::HBOX);
    preserve(ElementType::HOOK);
    convert(ElementType::INSTRUMENT_CHANGE, Feature470Id::LEGACY_INSTRUMENT_NAMES, /*voice=*/true);
    preserve(ElementType::JUMP, /*voice=*/true);
    convert(ElementType::KEYSIG, Feature470Id::LEGACY_NEUTRAL_JIANPU_KEYSIG, /*voice=*/true);
    preserve(ElementType::LAISSEZ_VIB);
    preserve(ElementType::LAYOUT_BREAK, /*voice=*/true);
    convert(ElementType::LET_RING, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    preserve(ElementType::LYRICS, /*voice=*/true);
    convert(ElementType::LYRICSLINE, Feature470Id::LEGACY_LYRICS_LINE_TRACK);
    preserve(ElementType::MARKER, /*voice=*/true);
    preserve(ElementType::MEASURE_NUMBER, /*voice=*/true);
    convert(ElementType::MEASURE_REPEAT, Feature470Id::LEGACY_MEASURE_REPEAT_TICK, /*voice=*/true);
    preserve(ElementType::MMREST_RANGE, /*voice=*/true);
    convert(ElementType::NOTE, Feature470Id::LEGACY_SPANNER_CONNECTORS);
    preserve(ElementType::NOTEDOT);
    convert(ElementType::NOTELINE, Feature470Id::LEGACY_SPANNER_CONNECTORS);
    preserve(ElementType::ORNAMENT, /*voice=*/true);
    convert(ElementType::OTTAVA, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::PALM_MUTE, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::PARENTHESIS, Feature470Id::LEGACY_PARENTHESIS_LINKS);
    convert(ElementType::PARTIAL_LYRICSLINE, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    preserve(ElementType::PARTIAL_TIE);
    convert(ElementType::PEDAL, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::PICK_SCRAPE, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    preserve(ElementType::PLAY_COUNT_TEXT, /*voice=*/true);
    preserve(ElementType::PLAYTECH_ANNOTATION, /*voice=*/true);
    convert(ElementType::RASGUEADO, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    preserve(ElementType::REHEARSAL_MARK, /*voice=*/true);
    convert(ElementType::REST, Feature470Id::LEGACY_SPANNER_CONNECTORS, /*voice=*/true);
    convert(ElementType::SLUR, Feature470Id::LEGACY_SPANNER_CONNECTORS);
    preserve(ElementType::SOUND_FLAG);
    preserve(ElementType::SPACER, /*voice=*/true);
    convert(ElementType::STAFF_STATE, Feature470Id::LEGACY_INSTRUMENT_NAMES, /*voice=*/true);
    preserve(ElementType::STAFF_TEXT, /*voice=*/true);
    convert(ElementType::STAFFTYPE_CHANGE, Feature470Id::LEGACY_STAFF_LABEL_OMIT, /*voice=*/true);
    preserve(ElementType::STEM);
    preserve(ElementType::STEM_SLASH);
    preserve(ElementType::STICKING, /*voice=*/true);
    preserve(ElementType::STRING_TUNINGS, /*voice=*/true);
    preserve(ElementType::SYMBOL, /*voice=*/true);
    preserve(ElementType::SYSTEM_DIVIDER);
    preserve(ElementType::SYSTEM_TEXT, /*voice=*/true);
    preserve(ElementType::TAPPING);
    preserve(ElementType::TAPPING_TEXT);
    preserve(ElementType::TBOX);
    preserve(ElementType::TEMPO_TEXT, /*voice=*/true);
    preserve(ElementType::TEXT, /*voice=*/true);
    convert(ElementType::TEXTLINE, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::TIE, Feature470Id::LEGACY_SPANNER_CONNECTORS);
    preserve(ElementType::TIMESIG, /*voice=*/true);
    preserve(ElementType::TREMOLOBAR, /*voice=*/true);
    preserve(ElementType::TREMOLO_SINGLECHORD);
    convert(ElementType::TREMOLO_TWOCHORD, Feature470Id::LEGACY_BEAM_FRAGMENT);
    convert(ElementType::TRILL, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    preserve(ElementType::TUPLET, /*voice=*/true);
    preserve(ElementType::VBOX);
    convert(ElementType::VIBRATO, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::VOLTA, Feature470Id::LEGACY_SPANNER_CONNECTORS, false, /*voice_spanner=*/true);
    convert(ElementType::WHAMMY_BAR, Feature470Id::LEGACY_SPANNER_CONNECTORS, /*voice=*/true, /*voice_spanner=*/true);

    if (count != table.size()) {
        loia::consteval_fail("unclassified ElementType entry in 4.70 table");
    }
    return table;
}

inline constexpr auto element_types_table = build_element_types_470();

inline constexpr loia::Array<Property470Entry, 17> property_rules_table{{
    {ElementType::SLUR, Pid::MASK_SLURTIE, Disposition470::REJECT, Feature470Id::ACTIVE_MASK_SLURTIE},
    {ElementType::TIE, Pid::MASK_SLURTIE, Disposition470::REJECT, Feature470Id::ACTIVE_MASK_SLURTIE},
    {ElementType::PARTIAL_TIE, Pid::MASK_SLURTIE, Disposition470::REJECT, Feature470Id::ACTIVE_MASK_SLURTIE},
    {ElementType::LAISSEZ_VIB, Pid::MASK_SLURTIE, Disposition470::REJECT, Feature470Id::ACTIVE_MASK_SLURTIE},
    {ElementType::HAMMER_ON_PULL_OFF, Pid::MASK_SLURTIE, Disposition470::REJECT, Feature470Id::ACTIVE_MASK_SLURTIE},
    {ElementType::HARMONY, Pid::EXCLUDE_VERTICAL_ALIGN, Disposition470::REJECT, Feature470Id::ACTIVE_HARMONY_EXCLUDE_VERTICAL_ALIGN},
    {ElementType::MEASURE_REPEAT, Pid::MEASURE_REPEAT_NUMBER_OFFSET, Disposition470::REJECT,
     Feature470Id::ACTIVE_MEASURE_REPEAT_NUMBER_OFFSET},
    {ElementType::LYRICS, Pid::CENTER_BETWEEN_STAVES, Disposition470::REJECT, Feature470Id::ACTIVE_LYRICS_CENTER_BETWEEN_STAVES},
    {ElementType::PARTIAL_LYRICSLINE, Pid::CENTER_BETWEEN_STAVES, Disposition470::REJECT, Feature470Id::ACTIVE_PARTIAL_LYRICS_CENTER},
    {ElementType::TREMOLO_SINGLECHORD, Pid::TREMOLO_TYPE, Disposition470::REJECT, Feature470Id::UNSUPPORTED_TREMOLO_SUBTYPE},
    {ElementType::TREMOLO_TWOCHORD, Pid::TREMOLO_TYPE, Disposition470::REJECT, Feature470Id::UNSUPPORTED_TREMOLO_SUBTYPE},
    {ElementType::TREMOLO_TWOCHORD, Pid::STEM_DIRECTION, Disposition470::REJECT, Feature470Id::UNSUPPORTED_TREMOLO_STEM_DIRECTION},
    {ElementType::KEYSIG, Pid::JIANPU_NUMBERING, Disposition470::REJECT, Feature470Id::JIANPU_KEYSIG_NUMBERING},
    {ElementType::KEYSIG, Pid::JIANPU_TONIC_KEY, Disposition470::CONVERT, Feature470Id::LEGACY_NEUTRAL_JIANPU_KEYSIG},
    {ElementType::KEYSIG, Pid::JIANPU_TONIC_MODE, Disposition470::CONVERT, Feature470Id::LEGACY_NEUTRAL_JIANPU_KEYSIG},
    {ElementType::GUITAR_BEND, Pid::BEND_TYPE, Disposition470::CONVERT, Feature470Id::LEGACY_GUITAR_BEND_TYPE},
    {ElementType::TEXTLINE, Pid::TEXT_SIZE_SPATIUM_DEPENDENT, Disposition470::REJECT, Feature470Id::ACTIVE_SPANNER_TEXT_SPATIUM_DEP},
}};

consteval bool verify_property_rules() {
    for (loia::usize i = 0; i < property_rules_table.size(); ++i) {
        const auto &a = property_rules_table[i];
        if (features_table[static_cast<loia::usize>(a.feature)].disposition != a.disposition) return false;
        for (loia::usize j = i + 1; j < property_rules_table.size(); ++j) {
            if (a.element_type == property_rules_table[j].element_type && a.pid == property_rules_table[j].pid) return false;
        }
    }
    return true;
}

static_assert(verify_property_rules(), "property_rules_table must be duplicate-free and match Feature470 dispositions");

} // namespace

const Feature470 &feature_470(Feature470Id id) noexcept {
    const auto idx = static_cast<loia::usize>(id);
    return idx < features_table.size() ? features_table[idx] : features_table[static_cast<loia::usize>(Feature470Id::UNSUPPORTED_FEATURE)];
}

loia::Span<const Feature470> all_features_470() noexcept { return features_table.as_span(); }

const Sid470Entry &sid_470(Sid sid) noexcept {
    static constexpr Sid470Entry legacy{Disposition470::PRESERVE, Sid470Gate::NONE, Feature470Id::PRESERVED};
    if (sid == Sid::NOSTYLE || static_cast<loia::usize>(sid) >= sids_table.size()) return legacy;
    return sids_table[static_cast<loia::usize>(sid)];
}

loia::Span<const Sid470Entry> all_sids_470() noexcept { return sids_table.as_span(); }

loia::Span<const Sid> omitted_warning_sids_470() noexcept { return warning_sids_order.as_span(); }

bool is_legacy_style_470(Sid sid) noexcept { return sid_470(sid).disposition == Disposition470::PRESERVE; }

const ElementType470Entry &element_type_470(ElementType type) noexcept {
    const auto idx = static_cast<loia::usize>(type);
    return idx < element_types_table.size() ? element_types_table[idx] : element_types_table[0];
}

loia::Span<const ElementType470Entry> all_element_types_470() noexcept { return element_types_table.as_span(); }

const Property470Entry *property_470(ElementType type, Pid pid) noexcept {
    for (const auto &entry : property_rules_table) {
        if (entry.element_type == type && entry.pid == pid) return &entry;
    }
    return nullptr;
}

loia::Span<const Property470Entry> all_property_rules_470() noexcept { return property_rules_table.as_span(); }

} // namespace engrave::score::write
} // extern "C++"
