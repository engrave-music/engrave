// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/array.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>

#include "sid.h"

namespace mu::engraving {
struct MStyle;
struct Score;

namespace write {
struct Write470Features;
} // namespace write

enum class Style470Disposition : loia::u8 {
    LEGACY,
    DROP_ALWAYS,
    CHECK_IF_JIANPU,
    CHECK_IF_NAMES,
    CHECK_IF_DASHED_BARS,
    CHECK_IF_LYRICS_AND_DYNAMICS,
    CHECK_IF_LYRICS_AND_GRAND_STAFF,
    CHECK_IF_LYRICS_AND_VOCAL_STAVES,
    CHECK_IF_DYNAMICS_AND_VOCAL_STAVES,
    CHECK_IF_SLURS_EXPLICIT,
    CHECK_IF_TIES_EXPLICIT,
};

inline constexpr loia::usize style470_expected_sid_count = 2079;
inline constexpr loia::usize style470_five_only_count = 107;
inline constexpr loia::usize style470_legacy_count = style470_expected_sid_count - style470_five_only_count;

// Any Sid addition or reordering must update the 4.70 disposition table before bumping this count.
static_assert(static_cast<loia::usize>(Sid::STYLES) == style470_expected_sid_count,
              "Classify new Sid entries for 4.70 export in style470.h before updating style470_expected_sid_count.");
static_assert(static_cast<loia::usize>(Sid::JIANPU_DURATION_LINE_THICKNESS) + 1 == static_cast<loia::usize>(Sid::STYLES),
              "Appended Sid detected: classify its 4.70 disposition in style470.h.");

namespace detail {
consteval loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> build_style470_dispositions() {
    loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> table{};
    loia::usize five_only = 0;

    const auto set = [&](Sid sid, Style470Disposition disposition) {
        const auto idx = static_cast<loia::usize>(sid);
        if (idx >= table.size() || disposition == Style470Disposition::LEGACY || table[idx] != Style470Disposition::LEGACY) {
            loia::consteval_fail("invalid or duplicate 4.70 style disposition entry");
        }
        table[idx] = disposition;
        ++five_only;
    };

    // Styles already projected by part, bracket, and label conversions (71).
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_FORMAT_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_FORMAT_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NAMES_ALIGN_INCLUDE_GROUP_BRACKETS, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_MULTIPLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_ORIENTATION, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_VERTICAL_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HORIZONTAL_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_ENABLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::INSTRUMENT_NUMERALS_HYPHEN_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::TEXT_FOR_UNISON_LABEL, Style470Disposition::DROP_ALWAYS);
    set(Sid::UNISON_LABEL_RESTATE_ON_NEW_SYSTEM, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_FOLLOW_INSTRUMENT_NUMERALS, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_SINGLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_TRAILING_DOT_MULTIPLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_ENABLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::SHARED_ON_STAFF_NUMERALS_HYPHEN_THRESHOLD, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_INSTR_CHANGE_PLAYER_NUM, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_CHANGE_MIN_DISTANCE, Style470Disposition::DROP_ALWAYS);
    set(Sid::WINDS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::VOCALS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::STRINGS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::OTHERS_NAME_BY_GROUP, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_LINE_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_HOOK_LEN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_TEXT_ORIENTATION, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_TEXT_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_HANG_TEXT_INTO_MARGIN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_NAMES, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_DISTANCE_TO_GROUP_BRACKET, Style470Disposition::DROP_ALWAYS);
    set(Sid::ENABLE_STAVE_SHARING, Style470Disposition::DROP_ALWAYS);
    set(Sid::ALLOW_VOICE_CROSSING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_FACE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_SIZE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_LINE_SPACING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_SPATIUM_DEPENDENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FONT_STYLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_OFFSET, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_PADDING, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_ROUND, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_FG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_FRAME_BG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_POSITION, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_FACE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_SIZE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_LINE_SPACING, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_SPATIUM_DEPENDENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FONT_STYLE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_ALIGN, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_OFFSET_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_PLACEMENT, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POS_ABOVE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POS_BELOW, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_MIN_DISTANCE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_TYPE, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_PADDING, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_WIDTH, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_ROUND, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_FG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_FRAME_BG_COLOR, Style470Disposition::DROP_ALWAYS);
    set(Sid::STAVE_SHARING_LABEL_POSITION, Style470Disposition::DROP_ALWAYS);
    set(Sid::GROUP_BRACKET_MUSICAL_SYMBOL_SIZE, Style470Disposition::DROP_ALWAYS);

    // Feature-gated 5.0-only styles (36).
    set(Sid::INSTRUMENT_NAMES_ALIGN_LONG, Style470Disposition::CHECK_IF_NAMES);
    set(Sid::INSTRUMENT_NAMES_ALIGN_SHORT, Style470Disposition::CHECK_IF_NAMES);
    set(Sid::INSTRUMENT_NAMES_STACK_VERTICALLY, Style470Disposition::CHECK_IF_NAMES);

    set(Sid::DASH_BAR_WIDTH, Style470Disposition::CHECK_IF_DASHED_BARS);
    set(Sid::DASH_BAR_DASH, Style470Disposition::CHECK_IF_DASHED_BARS);
    set(Sid::DASH_BAR_GAP, Style470Disposition::CHECK_IF_DASHED_BARS);

    set(Sid::LYRICS_AUTO_CENTER_ON_GRAND_STAFF, Style470Disposition::CHECK_IF_LYRICS_AND_GRAND_STAFF);
    set(Sid::LYRICS_AUTO_CENTER_ON_VOCAL_STAVES, Style470Disposition::CHECK_IF_LYRICS_AND_VOCAL_STAVES);
    set(Sid::LYRICS_STACKING_ORDER, Style470Disposition::CHECK_IF_LYRICS_AND_DYNAMICS);
    set(Sid::DYNAMICS_HAIRPINS_AUTO_CENTER_ON_VOCAL_STAVES, Style470Disposition::CHECK_IF_DYNAMICS_AND_VOCAL_STAVES);

    set(Sid::MASK_SLURS, Style470Disposition::CHECK_IF_SLURS_EXPLICIT);
    set(Sid::MASK_TIES, Style470Disposition::CHECK_IF_TIES_EXPLICIT);

    set(Sid::JIANPU_NUMBER_FONT_FACE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_SIZE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_LINE_SPACING, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_SPATIUM_DEPENDENT, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FONT_STYLE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_ALIGN, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_OFFSET, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_TYPE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_PADDING, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_WIDTH, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_ROUND, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_FG_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_FRAME_BG_COLOR, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_POSITION, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_MUSICAL_SYMBOL_SIZE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_NUMBER_VERTICAL_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_VOICE_VERTICAL_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_OCTAVE_DOT_RADIUS, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_OCTAVE_DOT_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_THICKNESS, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_DISTANCE, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT, Style470Disposition::CHECK_IF_JIANPU);
    set(Sid::JIANPU_DURATION_LINE_THICKNESS, Style470Disposition::CHECK_IF_JIANPU);

    if (five_only != style470_five_only_count) {
        loia::consteval_fail("4.70 five-only style count mismatch");
    }
    return table;
}
} // namespace detail

inline constexpr loia::Array<Style470Disposition, static_cast<loia::usize>(Sid::STYLES)> style470_dispositions =
    detail::build_style470_dispositions();

static_assert(style470_dispositions.size() == static_cast<loia::usize>(Sid::STYLES));

[[nodiscard]] constexpr Style470Disposition style470_disposition(Sid sid) noexcept {
    if (sid == Sid::NOSTYLE || static_cast<loia::usize>(sid) >= style470_dispositions.size()) {
        return Style470Disposition::LEGACY;
    }
    return style470_dispositions[static_cast<loia::usize>(sid)];
}

[[nodiscard]] constexpr bool is_legacy_style_470(Sid sid) noexcept { return style470_disposition(sid) == Style470Disposition::LEGACY; }

bool style_sid_is_470_compatible(const MStyle &style, Sid sid, const write::Write470Features &features);
bool is_style_470_compatible(const MStyle &style, const write::Write470Features &features);
loia::Optional<loia::String> validate_style_470(const Score &score, const write::Write470Features &features);

} // namespace mu::engraving
