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
#include "symnames.h"

#include <algorithm>
#include <compare>
#include <cstdint>
#include <stdexcept>

#include <loia/array.h>
#include <loia/limits.h>
#include <loia/str_view.h>
#include <loia/utility.h>

using namespace muse;
using namespace mu::engraving;

namespace {
constexpr auto symbol_count = static_cast<size_t>(SymId::LAST_SYM) + 1;
static_assert(symbol_count - 1 <= loia::max_value<uint16_t>());

constexpr std::strong_ordering compare_names(loia::StrView left, loia::StrView right) noexcept {
    // Length-first ordering so binary search avoids memcmp on mismatched lengths.
    const auto lengths = left.size() <=> right.size();
    if (lengths != 0 || left.empty()) {
        return lengths;
    }
    return __builtin_memcmp(left.data(), right.data(), left.size()) <=> 0;
}

template <typename T, loia::usize N, loia::usize... Is>
constexpr loia::Array<T, N> to_loia_array_impl(T (&&a)[N], loia::IndexSeq<Is...>) {
    return {{loia::move(a[Is])...}};
}

template <typename T, loia::usize N>
constexpr loia::Array<T, N> to_loia_array(T (&&a)[N]) {
    return to_loia_array_impl(loia::move(a), loia::MakeIndexSeq<N>{});
}

// must be in sync with SymId in symid_p.h

constexpr loia::Array<loia::StrView, symbol_count> symbol_names{
    {"noSym",

     // DO NOT edit the SMuFL standard symbol names (see below) manually!
     // They are generated from tools/fonttools/smufl2sym.{bat,sh} and then
     // copied into this file!

     // SMuFL standard symbol names {{{
     "4stringTabClef", "6stringTabClef", "accSagittal11LargeDiesisDown", "accSagittal11LargeDiesisUp", "accSagittal11MediumDiesisDown",
     "accSagittal11MediumDiesisUp", "accSagittal11v19LargeDiesisDown", "accSagittal11v19LargeDiesisUp", "accSagittal11v19MediumDiesisDown",
     "accSagittal11v19MediumDiesisUp", "accSagittal11v49CommaDown", "accSagittal11v49CommaUp", "accSagittal143CommaDown",
     "accSagittal143CommaUp", "accSagittal17CommaDown", "accSagittal17CommaUp", "accSagittal17KleismaDown", "accSagittal17KleismaUp",
     "accSagittal19CommaDown", "accSagittal19CommaUp", "accSagittal19SchismaDown", "accSagittal19SchismaUp", "accSagittal1MinaDown",
     "accSagittal1MinaUp", "accSagittal1TinaDown", "accSagittal1TinaUp", "accSagittal23CommaDown", "accSagittal23CommaUp",
     "accSagittal23SmallDiesisDown", "accSagittal23SmallDiesisUp", "accSagittal25SmallDiesisDown", "accSagittal25SmallDiesisUp",
     "accSagittal2MinasDown", "accSagittal2MinasUp", "accSagittal2TinasDown", "accSagittal2TinasUp", "accSagittal35LargeDiesisDown",
     "accSagittal35LargeDiesisUp", "accSagittal35MediumDiesisDown", "accSagittal35MediumDiesisUp", "accSagittal3TinasDown",
     "accSagittal3TinasUp", "accSagittal49LargeDiesisDown", "accSagittal49LargeDiesisUp", "accSagittal49MediumDiesisDown",
     "accSagittal49MediumDiesisUp", "accSagittal49SmallDiesisDown", "accSagittal49SmallDiesisUp", "accSagittal4TinasDown",
     "accSagittal4TinasUp", "accSagittal55CommaDown", "accSagittal55CommaUp", "accSagittal5CommaDown", "accSagittal5CommaUp",
     "accSagittal5TinasDown", "accSagittal5TinasUp", "accSagittal5v11SmallDiesisDown", "accSagittal5v11SmallDiesisUp",
     "accSagittal5v13LargeDiesisDown", "accSagittal5v13LargeDiesisUp", "accSagittal5v13MediumDiesisDown", "accSagittal5v13MediumDiesisUp",
     "accSagittal5v19CommaDown", "accSagittal5v19CommaUp", "accSagittal5v23SmallDiesisDown", "accSagittal5v23SmallDiesisUp",
     "accSagittal5v49MediumDiesisDown", "accSagittal5v49MediumDiesisUp", "accSagittal5v7KleismaDown", "accSagittal5v7KleismaUp",
     "accSagittal6TinasDown", "accSagittal6TinasUp", "accSagittal7CommaDown", "accSagittal7CommaUp", "accSagittal7TinasDown",
     "accSagittal7TinasUp", "accSagittal7v11CommaDown", "accSagittal7v11CommaUp", "accSagittal7v11KleismaDown", "accSagittal7v11KleismaUp",
     "accSagittal7v19CommaDown", "accSagittal7v19CommaUp", "accSagittal8TinasDown", "accSagittal8TinasUp", "accSagittal9TinasDown",
     "accSagittal9TinasUp", "accSagittalAcute", "accSagittalDoubleFlat", "accSagittalDoubleFlat11v49CUp", "accSagittalDoubleFlat143CUp",
     "accSagittalDoubleFlat17CUp", "accSagittalDoubleFlat17kUp", "accSagittalDoubleFlat19CUp", "accSagittalDoubleFlat19sUp",
     "accSagittalDoubleFlat23CUp", "accSagittalDoubleFlat23SUp", "accSagittalDoubleFlat25SUp", "accSagittalDoubleFlat49SUp",
     "accSagittalDoubleFlat55CUp", "accSagittalDoubleFlat5CUp", "accSagittalDoubleFlat5v11SUp", "accSagittalDoubleFlat5v19CUp",
     "accSagittalDoubleFlat5v23SUp", "accSagittalDoubleFlat5v7kUp", "accSagittalDoubleFlat7CUp", "accSagittalDoubleFlat7v11CUp",
     "accSagittalDoubleFlat7v11kUp", "accSagittalDoubleFlat7v19CUp", "accSagittalDoubleSharp", "accSagittalDoubleSharp11v49CDown",
     "accSagittalDoubleSharp143CDown", "accSagittalDoubleSharp17CDown", "accSagittalDoubleSharp17kDown", "accSagittalDoubleSharp19CDown",
     "accSagittalDoubleSharp19sDown", "accSagittalDoubleSharp23CDown", "accSagittalDoubleSharp23SDown", "accSagittalDoubleSharp25SDown",
     "accSagittalDoubleSharp49SDown", "accSagittalDoubleSharp55CDown", "accSagittalDoubleSharp5CDown", "accSagittalDoubleSharp5v11SDown",
     "accSagittalDoubleSharp5v19CDown", "accSagittalDoubleSharp5v23SDown", "accSagittalDoubleSharp5v7kDown", "accSagittalDoubleSharp7CDown",
     "accSagittalDoubleSharp7v11CDown", "accSagittalDoubleSharp7v11kDown", "accSagittalDoubleSharp7v19CDown", "accSagittalFlat",
     "accSagittalFlat11LDown", "accSagittalFlat11MDown", "accSagittalFlat11v19LDown", "accSagittalFlat11v19MDown",
     "accSagittalFlat11v49CDown", "accSagittalFlat11v49CUp", "accSagittalFlat143CDown", "accSagittalFlat143CUp", "accSagittalFlat17CDown",
     "accSagittalFlat17CUp", "accSagittalFlat17kDown", "accSagittalFlat17kUp", "accSagittalFlat19CDown", "accSagittalFlat19CUp",
     "accSagittalFlat19sDown", "accSagittalFlat19sUp", "accSagittalFlat23CDown", "accSagittalFlat23CUp", "accSagittalFlat23SDown",
     "accSagittalFlat23SUp", "accSagittalFlat25SDown", "accSagittalFlat25SUp", "accSagittalFlat35LDown", "accSagittalFlat35MDown",
     "accSagittalFlat49LDown", "accSagittalFlat49MDown", "accSagittalFlat49SDown", "accSagittalFlat49SUp", "accSagittalFlat55CDown",
     "accSagittalFlat55CUp", "accSagittalFlat5CDown", "accSagittalFlat5CUp", "accSagittalFlat5v11SDown", "accSagittalFlat5v11SUp",
     "accSagittalFlat5v13LDown", "accSagittalFlat5v13MDown", "accSagittalFlat5v19CDown", "accSagittalFlat5v19CUp",
     "accSagittalFlat5v23SDown", "accSagittalFlat5v23SUp", "accSagittalFlat5v49MDown", "accSagittalFlat5v7kDown", "accSagittalFlat5v7kUp",
     "accSagittalFlat7CDown", "accSagittalFlat7CUp", "accSagittalFlat7v11CDown", "accSagittalFlat7v11CUp", "accSagittalFlat7v11kDown",
     "accSagittalFlat7v11kUp", "accSagittalFlat7v19CDown", "accSagittalFlat7v19CUp", "accSagittalFractionalTinaDown",
     "accSagittalFractionalTinaUp", "accSagittalGrave", "accSagittalShaftDown", "accSagittalShaftUp", "accSagittalSharp",
     "accSagittalSharp11LUp", "accSagittalSharp11MUp", "accSagittalSharp11v19LUp", "accSagittalSharp11v19MUp", "accSagittalSharp11v49CDown",
     "accSagittalSharp11v49CUp", "accSagittalSharp143CDown", "accSagittalSharp143CUp", "accSagittalSharp17CDown", "accSagittalSharp17CUp",
     "accSagittalSharp17kDown", "accSagittalSharp17kUp", "accSagittalSharp19CDown", "accSagittalSharp19CUp", "accSagittalSharp19sDown",
     "accSagittalSharp19sUp", "accSagittalSharp23CDown", "accSagittalSharp23CUp", "accSagittalSharp23SDown", "accSagittalSharp23SUp",
     "accSagittalSharp25SDown", "accSagittalSharp25SUp", "accSagittalSharp35LUp", "accSagittalSharp35MUp", "accSagittalSharp49LUp",
     "accSagittalSharp49MUp", "accSagittalSharp49SDown", "accSagittalSharp49SUp", "accSagittalSharp55CDown", "accSagittalSharp55CUp",
     "accSagittalSharp5CDown", "accSagittalSharp5CUp", "accSagittalSharp5v11SDown", "accSagittalSharp5v11SUp", "accSagittalSharp5v13LUp",
     "accSagittalSharp5v13MUp", "accSagittalSharp5v19CDown", "accSagittalSharp5v19CUp", "accSagittalSharp5v23SDown",
     "accSagittalSharp5v23SUp", "accSagittalSharp5v49MUp", "accSagittalSharp5v7kDown", "accSagittalSharp5v7kUp", "accSagittalSharp7CDown",
     "accSagittalSharp7CUp", "accSagittalSharp7v11CDown", "accSagittalSharp7v11CUp", "accSagittalSharp7v11kDown", "accSagittalSharp7v11kUp",
     "accSagittalSharp7v19CDown", "accSagittalSharp7v19CUp", "accSagittalUnused1", "accSagittalUnused2", "accSagittalUnused3",
     "accSagittalUnused4", "accdnCombDot", "accdnCombLH2RanksEmpty", "accdnCombLH3RanksEmptySquare", "accdnCombRH3RanksEmpty",
     "accdnCombRH4RanksEmpty", "accdnDiatonicClef", "accdnLH2Ranks16Round", "accdnLH2Ranks8Plus16Round", "accdnLH2Ranks8Round",
     "accdnLH2RanksFullMasterRound", "accdnLH2RanksMasterPlus16Round", "accdnLH2RanksMasterRound", "accdnLH3Ranks2Plus8Square",
     "accdnLH3Ranks2Square", "accdnLH3Ranks8Square", "accdnLH3RanksDouble8Square", "accdnLH3RanksTuttiSquare", "accdnPull", "accdnPush",
     "accdnRH3RanksAccordion", "accdnRH3RanksAuthenticMusette", "accdnRH3RanksBandoneon", "accdnRH3RanksBassoon", "accdnRH3RanksClarinet",
     "accdnRH3RanksDoubleTremoloLower8ve", "accdnRH3RanksDoubleTremoloUpper8ve", "accdnRH3RanksFullFactory", "accdnRH3RanksHarmonium",
     "accdnRH3RanksImitationMusette", "accdnRH3RanksLowerTremolo8", "accdnRH3RanksMaster", "accdnRH3RanksOboe", "accdnRH3RanksOrgan",
     "accdnRH3RanksPiccolo", "accdnRH3RanksTremoloLower8ve", "accdnRH3RanksTremoloUpper8ve", "accdnRH3RanksTwoChoirs",
     "accdnRH3RanksUpperTremolo8", "accdnRH3RanksViolin", "accdnRH4RanksAlto", "accdnRH4RanksBassAlto", "accdnRH4RanksMaster",
     "accdnRH4RanksSoftBass", "accdnRH4RanksSoftTenor", "accdnRH4RanksSoprano", "accdnRH4RanksTenor", "accdnRicochet2", "accdnRicochet3",
     "accdnRicochet4", "accdnRicochet5", "accdnRicochet6", "accdnRicochetStem2", "accdnRicochetStem3", "accdnRicochetStem4",
     "accdnRicochetStem5", "accdnRicochetStem6", "accidental1CommaFlat", "accidental1CommaSharp", "accidental2CommaFlat",
     "accidental2CommaSharp", "accidental3CommaFlat", "accidental3CommaSharp", "accidental4CommaFlat", "accidental5CommaSharp",
     "accidentalArrowDown", "accidentalArrowUp", "accidentalBakiyeFlat", "accidentalBakiyeSharp", "accidentalBracketLeft",
     "accidentalBracketRight", "accidentalBuyukMucennebFlat", "accidentalBuyukMucennebSharp", "accidentalCombiningCloseCurlyBrace",
     "accidentalCombiningLower17Schisma", "accidentalCombiningLower19Schisma", "accidentalCombiningLower23Limit29LimitComma",
     "accidentalCombiningLower29LimitComma", "accidentalCombiningLower31Schisma", "accidentalCombiningLower37Quartertone",
     "accidentalCombiningLower41Comma", "accidentalCombiningLower43Comma", "accidentalCombiningLower47Quartertone",
     "accidentalCombiningLower53LimitComma", "accidentalCombiningOpenCurlyBrace", "accidentalCombiningRaise17Schisma",
     "accidentalCombiningRaise19Schisma", "accidentalCombiningRaise23Limit29LimitComma", "accidentalCombiningRaise29LimitComma",
     "accidentalCombiningRaise31Schisma", "accidentalCombiningRaise37Quartertone", "accidentalCombiningRaise41Comma",
     "accidentalCombiningRaise43Comma", "accidentalCombiningRaise47Quartertone", "accidentalCombiningRaise53LimitComma",
     "accidentalCommaSlashDown", "accidentalCommaSlashUp", "accidentalDoubleFlat", "accidentalDoubleFlatArabic",
     "accidentalDoubleFlatEqualTempered", "accidentalDoubleFlatOneArrowDown", "accidentalDoubleFlatOneArrowUp",
     "accidentalDoubleFlatReversed", "accidentalDoubleFlatThreeArrowsDown", "accidentalDoubleFlatThreeArrowsUp",
     "accidentalDoubleFlatTurned", "accidentalDoubleFlatTwoArrowsDown", "accidentalDoubleFlatTwoArrowsUp", "accidentalDoubleSharp",
     "accidentalDoubleSharpArabic", "accidentalDoubleSharpEqualTempered", "accidentalDoubleSharpOneArrowDown",
     "accidentalDoubleSharpOneArrowUp", "accidentalDoubleSharpThreeArrowsDown", "accidentalDoubleSharpThreeArrowsUp",
     "accidentalDoubleSharpTwoArrowsDown", "accidentalDoubleSharpTwoArrowsUp", "accidentalEnharmonicAlmostEqualTo",
     "accidentalEnharmonicEquals", "accidentalEnharmonicTilde", "accidentalFilledReversedFlatAndFlat",
     "accidentalFilledReversedFlatAndFlatArrowDown", "accidentalFilledReversedFlatAndFlatArrowUp", "accidentalFilledReversedFlatArrowDown",
     "accidentalFilledReversedFlatArrowUp", "accidentalFiveQuarterTonesFlatArrowDown", "accidentalFiveQuarterTonesSharpArrowUp",
     "accidentalFlat", "accidentalFlatArabic", "accidentalFlatEqualTempered", "accidentalFlatLoweredStockhausen",
     "accidentalFlatOneArrowDown", "accidentalFlatOneArrowUp", "accidentalFlatRaisedStockhausen", "accidentalFlatRepeatedLineStockhausen",
     "accidentalFlatRepeatedSpaceStockhausen", "accidentalFlatThreeArrowsDown", "accidentalFlatThreeArrowsUp", "accidentalFlatTurned",
     "accidentalFlatTwoArrowsDown", "accidentalFlatTwoArrowsUp", "accidentalHabaFlatQuarterToneHigher",
     "accidentalHabaFlatThreeQuarterTonesLower", "accidentalHabaQuarterToneHigher", "accidentalHabaQuarterToneLower",
     "accidentalHabaSharpQuarterToneLower", "accidentalHabaSharpThreeQuarterTonesHigher", "accidentalHalfSharpArrowDown",
     "accidentalHalfSharpArrowUp", "accidentalJohnston13", "accidentalJohnston31", "accidentalJohnstonDown", "accidentalJohnstonEl",
     "accidentalJohnstonMinus", "accidentalJohnstonPlus", "accidentalJohnstonSeven", "accidentalJohnstonUp", "accidentalKomaFlat",
     "accidentalKomaSharp", "accidentalKoron", "accidentalKucukMucennebFlat", "accidentalKucukMucennebSharp", "accidentalLargeDoubleSharp",
     "accidentalLowerOneSeptimalComma", "accidentalLowerOneTridecimalQuartertone", "accidentalLowerOneUndecimalQuartertone",
     "accidentalLowerTwoSeptimalCommas", "accidentalLoweredStockhausen", "accidentalNarrowReversedFlat",
     "accidentalNarrowReversedFlatAndFlat", "accidentalNatural", "accidentalNaturalArabic", "accidentalNaturalEqualTempered",
     "accidentalNaturalFlat", "accidentalNaturalLoweredStockhausen", "accidentalNaturalOneArrowDown", "accidentalNaturalOneArrowUp",
     "accidentalNaturalRaisedStockhausen", "accidentalNaturalReversed", "accidentalNaturalSharp", "accidentalNaturalThreeArrowsDown",
     "accidentalNaturalThreeArrowsUp", "accidentalNaturalTwoArrowsDown", "accidentalNaturalTwoArrowsUp",
     "accidentalOneAndAHalfSharpsArrowDown", "accidentalOneAndAHalfSharpsArrowUp", "accidentalOneQuarterToneFlatFerneyhough",
     "accidentalOneQuarterToneFlatStockhausen", "accidentalOneQuarterToneSharpFerneyhough", "accidentalOneQuarterToneSharpStockhausen",
     "accidentalOneThirdToneFlatFerneyhough", "accidentalOneThirdToneSharpFerneyhough", "accidentalParensLeft", "accidentalParensRight",
     "accidentalQuarterFlatEqualTempered", "accidentalQuarterSharpEqualTempered", "accidentalQuarterToneFlat4",
     "accidentalQuarterToneFlatArabic", "accidentalQuarterToneFlatArrowUp", "accidentalQuarterToneFlatFilledReversed",
     "accidentalQuarterToneFlatNaturalArrowDown", "accidentalQuarterToneFlatPenderecki", "accidentalQuarterToneFlatStein",
     "accidentalQuarterToneFlatVanBlankenburg", "accidentalQuarterToneSharp4", "accidentalQuarterToneSharpArabic",
     "accidentalQuarterToneSharpArrowDown", "accidentalQuarterToneSharpBusotti", "accidentalQuarterToneSharpNaturalArrowUp",
     "accidentalQuarterToneSharpStein", "accidentalQuarterToneSharpWiggle", "accidentalRaiseOneSeptimalComma",
     "accidentalRaiseOneTridecimalQuartertone", "accidentalRaiseOneUndecimalQuartertone", "accidentalRaiseTwoSeptimalCommas",
     "accidentalRaisedStockhausen", "accidentalReversedFlatAndFlatArrowDown", "accidentalReversedFlatAndFlatArrowUp",
     "accidentalReversedFlatArrowDown", "accidentalReversedFlatArrowUp", "accidentalSharp", "accidentalSharpArabic",
     "accidentalSharpEqualTempered", "accidentalSharpLoweredStockhausen", "accidentalSharpOneArrowDown", "accidentalSharpOneArrowUp",
     "accidentalSharpOneHorizontalStroke", "accidentalSharpRaisedStockhausen", "accidentalSharpRepeatedLineStockhausen",
     "accidentalSharpRepeatedSpaceStockhausen", "accidentalSharpReversed", "accidentalSharpSharp", "accidentalSharpThreeArrowsDown",
     "accidentalSharpThreeArrowsUp", "accidentalSharpTwoArrowsDown", "accidentalSharpTwoArrowsUp", "accidentalSims12Down",
     "accidentalSims12Up", "accidentalSims4Down", "accidentalSims4Up", "accidentalSims6Down", "accidentalSims6Up", "accidentalSori",
     "accidentalTavenerFlat", "accidentalTavenerSharp", "accidentalThreeQuarterTonesFlatArabic", "accidentalThreeQuarterTonesFlatArrowDown",
     "accidentalThreeQuarterTonesFlatArrowUp", "accidentalThreeQuarterTonesFlatCouper", "accidentalThreeQuarterTonesFlatGrisey",
     "accidentalThreeQuarterTonesFlatTartini", "accidentalThreeQuarterTonesFlatZimmermann", "accidentalThreeQuarterTonesSharpArabic",
     "accidentalThreeQuarterTonesSharpArrowDown", "accidentalThreeQuarterTonesSharpArrowUp", "accidentalThreeQuarterTonesSharpBusotti",
     "accidentalThreeQuarterTonesSharpStein", "accidentalThreeQuarterTonesSharpStockhausen", "accidentalTripleFlat",
     "accidentalTripleSharp", "accidentalTwoThirdTonesFlatFerneyhough", "accidentalTwoThirdTonesSharpFerneyhough",
     "accidentalUpsAndDownsDown", "accidentalUpsAndDownsLess", "accidentalUpsAndDownsMore", "accidentalUpsAndDownsUp",
     "accidentalWilsonMinus", "accidentalWilsonPlus", "accidentalWyschnegradsky10TwelfthsFlat", "accidentalWyschnegradsky10TwelfthsSharp",
     "accidentalWyschnegradsky11TwelfthsFlat", "accidentalWyschnegradsky11TwelfthsSharp", "accidentalWyschnegradsky1TwelfthsFlat",
     "accidentalWyschnegradsky1TwelfthsSharp", "accidentalWyschnegradsky2TwelfthsFlat", "accidentalWyschnegradsky2TwelfthsSharp",
     "accidentalWyschnegradsky3TwelfthsFlat", "accidentalWyschnegradsky3TwelfthsSharp", "accidentalWyschnegradsky4TwelfthsFlat",
     "accidentalWyschnegradsky4TwelfthsSharp", "accidentalWyschnegradsky5TwelfthsFlat", "accidentalWyschnegradsky5TwelfthsSharp",
     "accidentalWyschnegradsky6TwelfthsFlat", "accidentalWyschnegradsky6TwelfthsSharp", "accidentalWyschnegradsky7TwelfthsFlat",
     "accidentalWyschnegradsky7TwelfthsSharp", "accidentalWyschnegradsky8TwelfthsFlat", "accidentalWyschnegradsky8TwelfthsSharp",
     "accidentalWyschnegradsky9TwelfthsFlat", "accidentalWyschnegradsky9TwelfthsSharp", "accidentalXenakisOneThirdToneSharp",
     "accidentalXenakisTwoThirdTonesSharp", "analyticsChoralmelodie", "analyticsEndStimme", "analyticsHauptrhythmus",
     "analyticsHauptstimme", "analyticsInversion1", "analyticsNebenstimme", "analyticsStartStimme", "analyticsTheme", "analyticsTheme1",
     "analyticsThemeInversion", "analyticsThemeRetrograde", "analyticsThemeRetrogradeInversion", "arpeggiato", "arpeggiatoDown",
     "arpeggiatoUp", "arrowBlackDown", "arrowBlackDownLeft", "arrowBlackDownRight", "arrowBlackLeft", "arrowBlackRight", "arrowBlackUp",
     "arrowBlackUpLeft", "arrowBlackUpRight", "arrowOpenDown", "arrowOpenDownLeft", "arrowOpenDownRight", "arrowOpenLeft", "arrowOpenRight",
     "arrowOpenUp", "arrowOpenUpLeft", "arrowOpenUpRight", "arrowWhiteDown", "arrowWhiteDownLeft", "arrowWhiteDownRight", "arrowWhiteLeft",
     "arrowWhiteRight", "arrowWhiteUp", "arrowWhiteUpLeft", "arrowWhiteUpRight", "arrowheadBlackDown", "arrowheadBlackDownLeft",
     "arrowheadBlackDownRight", "arrowheadBlackLeft", "arrowheadBlackRight", "arrowheadBlackUp", "arrowheadBlackUpLeft",
     "arrowheadBlackUpRight", "arrowheadOpenDown", "arrowheadOpenDownLeft", "arrowheadOpenDownRight", "arrowheadOpenLeft",
     "arrowheadOpenRight", "arrowheadOpenUp", "arrowheadOpenUpLeft", "arrowheadOpenUpRight", "arrowheadWhiteDown", "arrowheadWhiteDownLeft",
     "arrowheadWhiteDownRight", "arrowheadWhiteLeft", "arrowheadWhiteRight", "arrowheadWhiteUp", "arrowheadWhiteUpLeft",
     "arrowheadWhiteUpRight", "articAccentAbove", "articAccentBelow", "articAccentStaccatoAbove", "articAccentStaccatoBelow",
     "articLaissezVibrerAbove", "articLaissezVibrerBelow", "articMarcatoAbove", "articMarcatoBelow", "articMarcatoStaccatoAbove",
     "articMarcatoStaccatoBelow", "articMarcatoTenutoAbove", "articMarcatoTenutoBelow", "articSoftAccentAbove", "articSoftAccentBelow",
     "articSoftAccentStaccatoAbove", "articSoftAccentStaccatoBelow", "articSoftAccentTenutoAbove", "articSoftAccentTenutoBelow",
     "articSoftAccentTenutoStaccatoAbove", "articSoftAccentTenutoStaccatoBelow", "articStaccatissimoAbove", "articStaccatissimoBelow",
     "articStaccatissimoStrokeAbove", "articStaccatissimoStrokeBelow", "articStaccatissimoWedgeAbove", "articStaccatissimoWedgeBelow",
     "articStaccatoAbove", "articStaccatoBelow", "articStressAbove", "articStressBelow", "articTenutoAbove", "articTenutoAccentAbove",
     "articTenutoAccentBelow", "articTenutoBelow", "articTenutoStaccatoAbove", "articTenutoStaccatoBelow", "articUnstressAbove",
     "articUnstressBelow", "augmentationDot", "barlineDashed", "barlineDotted", "barlineDouble", "barlineFinal", "barlineHeavy",
     "barlineHeavyHeavy", "barlineReverseFinal", "barlineShort", "barlineSingle", "barlineTick", "beamAccelRit1", "beamAccelRit10",
     "beamAccelRit11", "beamAccelRit12", "beamAccelRit13", "beamAccelRit14", "beamAccelRit15", "beamAccelRit2", "beamAccelRit3",
     "beamAccelRit4", "beamAccelRit5", "beamAccelRit6", "beamAccelRit7", "beamAccelRit8", "beamAccelRit9", "beamAccelRitFinal", "brace",
     "bracket", "bracketBottom", "bracketTop", "brassBend", "brassDoitLong", "brassDoitMedium", "brassDoitShort", "brassFallLipLong",
     "brassFallLipMedium", "brassFallLipShort", "brassFallRoughLong", "brassFallRoughMedium", "brassFallRoughShort", "brassFallSmoothLong",
     "brassFallSmoothMedium", "brassFallSmoothShort", "brassFlip", "brassHarmonMuteClosed", "brassHarmonMuteStemHalfLeft",
     "brassHarmonMuteStemHalfRight", "brassHarmonMuteStemOpen", "brassJazzTurn", "brassLiftLong", "brassLiftMedium", "brassLiftShort",
     "brassLiftSmoothLong", "brassLiftSmoothMedium", "brassLiftSmoothShort", "brassMuteClosed", "brassMuteHalfClosed", "brassMuteOpen",
     "brassPlop", "brassScoop", "brassSmear", "brassValveTrill", "breathMarkComma", "breathMarkSalzedo", "breathMarkTick",
     "breathMarkUpbow", "bridgeClef", "buzzRoll", "cClef", "cClef8vb", "cClefArrowDown", "cClefArrowUp", "cClefChange", "cClefCombining",
     "cClefReversed", "cClefSquare", "caesura", "caesuraCurved", "caesuraShort", "caesuraSingleStroke", "caesuraThick",
     "chantAccentusAbove", "chantAccentusBelow", "chantAuctumAsc", "chantAuctumDesc", "chantAugmentum", "chantCaesura", "chantCclef",
     "chantCirculusAbove", "chantCirculusBelow", "chantConnectingLineAsc2nd", "chantConnectingLineAsc3rd", "chantConnectingLineAsc4th",
     "chantConnectingLineAsc5th", "chantConnectingLineAsc6th", "chantCustosStemDownPosHigh", "chantCustosStemDownPosHighest",
     "chantCustosStemDownPosMiddle", "chantCustosStemUpPosLow", "chantCustosStemUpPosLowest", "chantCustosStemUpPosMiddle",
     "chantDeminutumLower", "chantDeminutumUpper", "chantDivisioFinalis", "chantDivisioMaior", "chantDivisioMaxima", "chantDivisioMinima",
     "chantEntryLineAsc2nd", "chantEntryLineAsc3rd", "chantEntryLineAsc4th", "chantEntryLineAsc5th", "chantEntryLineAsc6th", "chantEpisema",
     "chantFclef", "chantIctusAbove", "chantIctusBelow", "chantLigaturaDesc2nd", "chantLigaturaDesc3rd", "chantLigaturaDesc4th",
     "chantLigaturaDesc5th", "chantOriscusAscending", "chantOriscusDescending", "chantOriscusLiquescens", "chantPodatusLower",
     "chantPodatusUpper", "chantPunctum", "chantPunctumCavum", "chantPunctumDeminutum", "chantPunctumInclinatum",
     "chantPunctumInclinatumAuctum", "chantPunctumInclinatumDeminutum", "chantPunctumLinea", "chantPunctumLineaCavum", "chantPunctumVirga",
     "chantPunctumVirgaReversed", "chantQuilisma", "chantSemicirculusAbove", "chantSemicirculusBelow", "chantStaff", "chantStaffNarrow",
     "chantStaffWide", "chantStrophicus", "chantStrophicusAuctus", "chantStrophicusLiquescens2nd", "chantStrophicusLiquescens3rd",
     "chantStrophicusLiquescens4th", "chantStrophicusLiquescens5th", "chantVirgula", "clef15", "clef8", "clefChangeCombining", "coda",
     "codaSquare", "conductorBeat2Compound", "conductorBeat2Simple", "conductorBeat3Compound", "conductorBeat3Simple",
     "conductorBeat4Compound", "conductorBeat4Simple", "conductorLeftBeat", "conductorRightBeat", "conductorStrongBeat",
     "conductorUnconducted", "conductorWeakBeat", "controlBeginBeam", "controlBeginPhrase", "controlBeginSlur", "controlBeginTie",
     "controlEndBeam", "controlEndPhrase", "controlEndSlur", "controlEndTie", "csymAccidentalDoubleFlat", "csymAccidentalDoubleSharp",
     "csymAccidentalFlat", "csymAccidentalNatural", "csymAccidentalSharp", "csymAccidentalTripleFlat", "csymAccidentalTripleSharp",
     "csymAlteredBassSlash", "csymAugmented", "csymBracketLeftTall", "csymBracketRightTall", "csymDiagonalArrangementSlash",
     "csymDiminished", "csymHalfDiminished", "csymMajorSeventh", "csymMinor", "csymParensLeftTall", "csymParensLeftVeryTall",
     "csymParensRightTall", "csymParensRightVeryTall", "curlewSign", "daCapo", "dalSegno", "daseianExcellentes1", "daseianExcellentes2",
     "daseianExcellentes3", "daseianExcellentes4", "daseianFinales1", "daseianFinales2", "daseianFinales3", "daseianFinales4",
     "daseianGraves1", "daseianGraves2", "daseianGraves3", "daseianGraves4", "daseianResidua1", "daseianResidua2", "daseianSuperiores1",
     "daseianSuperiores2", "daseianSuperiores3", "daseianSuperiores4", "doubleLateralRollStevens", "doubleTongueAbove", "doubleTongueBelow",
     "dynamicCombinedSeparatorColon", "dynamicCombinedSeparatorHyphen", "dynamicCombinedSeparatorSlash", "dynamicCombinedSeparatorSpace",
     "dynamicCrescendoHairpin", "dynamicDiminuendoHairpin", "dynamicFF", "dynamicFFF", "dynamicFFFF", "dynamicFFFFF", "dynamicFFFFFF",
     "dynamicForte", "dynamicFortePiano", "dynamicForzando", "dynamicHairpinBracketLeft", "dynamicHairpinBracketRight",
     "dynamicHairpinParenthesisLeft", "dynamicHairpinParenthesisRight", "dynamicMF", "dynamicMP", "dynamicMessaDiVoce", "dynamicMezzo",
     "dynamicNiente", "dynamicNienteForHairpin", "dynamicPF", "dynamicPP", "dynamicPPP", "dynamicPPPP", "dynamicPPPPP", "dynamicPPPPPP",
     "dynamicPiano", "dynamicRinforzando", "dynamicRinforzando1", "dynamicRinforzando2", "dynamicSforzando", "dynamicSforzando1",
     "dynamicSforzandoPianissimo", "dynamicSforzandoPiano", "dynamicSforzato", "dynamicSforzatoFF", "dynamicSforzatoPiano", "dynamicZ",
     "elecAudioChannelsEight", "elecAudioChannelsFive", "elecAudioChannelsFour", "elecAudioChannelsOne", "elecAudioChannelsSeven",
     "elecAudioChannelsSix", "elecAudioChannelsThreeFrontal", "elecAudioChannelsThreeSurround", "elecAudioChannelsTwo", "elecAudioIn",
     "elecAudioMono", "elecAudioOut", "elecAudioStereo", "elecCamera", "elecDataIn", "elecDataOut", "elecDisc", "elecDownload", "elecEject",
     "elecFastForward", "elecHeadphones", "elecHeadset", "elecLineIn", "elecLineOut", "elecLoop", "elecLoudspeaker", "elecMIDIController0",
     "elecMIDIController100", "elecMIDIController20", "elecMIDIController40", "elecMIDIController60", "elecMIDIController80", "elecMIDIIn",
     "elecMIDIOut", "elecMicrophone", "elecMicrophoneMute", "elecMicrophoneUnmute", "elecMixingConsole", "elecMonitor", "elecMute",
     "elecPause", "elecPlay", "elecPowerOnOff", "elecProjector", "elecReplay", "elecRewind", "elecShuffle", "elecSkipBackwards",
     "elecSkipForwards", "elecStop", "elecTape", "elecUSB", "elecUnmute", "elecUpload", "elecVideoCamera", "elecVideoIn", "elecVideoOut",
     "elecVolumeFader", "elecVolumeFaderThumb", "elecVolumeLevel0", "elecVolumeLevel100", "elecVolumeLevel20", "elecVolumeLevel40",
     "elecVolumeLevel60", "elecVolumeLevel80", "fClef", "fClef15ma", "fClef15mb", "fClef8va", "fClef8vb", "fClefArrowDown", "fClefArrowUp",
     "fClefChange", "fClefReversed", "fClefTurned", "fermataAbove", "fermataBelow", "fermataLongAbove", "fermataLongBelow",
     "fermataLongHenzeAbove", "fermataLongHenzeBelow", "fermataShortAbove", "fermataShortBelow", "fermataShortHenzeAbove",
     "fermataShortHenzeBelow", "fermataVeryLongAbove", "fermataVeryLongBelow", "fermataVeryShortAbove", "fermataVeryShortBelow", "figbass0",
     "figbass1", "figbass2", "figbass2Raised", "figbass3", "figbass4", "figbass4Raised", "figbass5", "figbass5Raised1", "figbass5Raised2",
     "figbass5Raised3", "figbass6", "figbass6Raised", "figbass6Raised2", "figbass7", "figbass7Diminished", "figbass7Raised1",
     "figbass7Raised2", "figbass8", "figbass9", "figbass9Raised", "figbassBracketLeft", "figbassBracketRight", "figbassCombiningLowering",
     "figbassCombiningRaising", "figbassDoubleFlat", "figbassDoubleSharp", "figbassFlat", "figbassNatural", "figbassParensLeft",
     "figbassParensRight", "figbassPlus", "figbassSharp", "figbassTripleFlat", "figbassTripleSharp", "fingering0", "fingering0Italic",
     "fingering1", "fingering1Italic", "fingering2", "fingering2Italic", "fingering3", "fingering3Italic", "fingering4", "fingering4Italic",
     "fingering5", "fingering5Italic", "fingering6", "fingering6Italic", "fingering7", "fingering7Italic", "fingering8", "fingering8Italic",
     "fingering9", "fingering9Italic", "fingeringALower", "fingeringCLower", "fingeringELower", "fingeringILower", "fingeringLeftBracket",
     "fingeringLeftBracketItalic", "fingeringLeftParenthesis", "fingeringLeftParenthesisItalic", "fingeringMLower",
     "fingeringMultipleNotes", "fingeringOLower", "fingeringPLower", "fingeringQLower", "fingeringRightBracket",
     "fingeringRightBracketItalic", "fingeringRightParenthesis", "fingeringRightParenthesisItalic", "fingeringSLower",
     "fingeringSeparatorMiddleDot", "fingeringSeparatorMiddleDotWhite", "fingeringSeparatorSlash", "fingeringSubstitutionAbove",
     "fingeringSubstitutionBelow", "fingeringSubstitutionDash", "fingeringTLower", "fingeringTUpper", "fingeringXLower", "flag1024thDown",
     "flag1024thUp", "flag128thDown", "flag128thUp", "flag16thDown", "flag16thUp", "flag256thDown", "flag256thUp", "flag32ndDown",
     "flag32ndUp", "flag512thDown", "flag512thUp", "flag64thDown", "flag64thUp", "flag8thDown", "flag8thUp", "flagInternalDown",
     "flagInternalUp", "fretboard3String", "fretboard3StringNut", "fretboard4String", "fretboard4StringNut", "fretboard5String",
     "fretboard5StringNut", "fretboard6String", "fretboard6StringNut", "fretboardFilledCircle", "fretboardO", "fretboardX",
     "functionAngleLeft", "functionAngleRight", "functionBracketLeft", "functionBracketRight", "functionDD", "functionDLower",
     "functionDUpper", "functionEight", "functionFUpper", "functionFive", "functionFour", "functionGLower", "functionGUpper",
     "functionGreaterThan", "functionILower", "functionIUpper", "functionKLower", "functionKUpper", "functionLLower", "functionLUpper",
     "functionLessThan", "functionMLower", "functionMUpper", "functionMinus", "functionNLower", "functionNUpper",
     "functionNUpperSuperscript", "functionNine", "functionOne", "functionPLower", "functionPUpper", "functionParensLeft",
     "functionParensRight", "functionPlus", "functionRLower", "functionRepetition1", "functionRepetition2", "functionRing",
     "functionSLower", "functionSSLower", "functionSSUpper", "functionSUpper", "functionSeven", "functionSix", "functionSlashedDD",
     "functionTLower", "functionTUpper", "functionThree", "functionTwo", "functionVLower", "functionVUpper", "functionZero", "gClef",
     "gClef15ma", "gClef15mb", "gClef8va", "gClef8vb", "gClef8vbCClef", "gClef8vbOld", "gClef8vbParens", "gClefArrowDown", "gClefArrowUp",
     "gClefChange", "gClefLigatedNumberAbove", "gClefLigatedNumberBelow", "gClefReversed", "gClefTurned", "glissandoDown", "glissandoUp",
     "graceNoteAcciaccaturaStemDown", "graceNoteAcciaccaturaStemUp", "graceNoteAppoggiaturaStemDown", "graceNoteAppoggiaturaStemUp",
     "graceNoteSlashStemDown", "graceNoteSlashStemUp", "guitarBarreFull", "guitarBarreHalf", "guitarClosePedal", "guitarFadeIn",
     "guitarFadeOut", "guitarGolpe", "guitarHalfOpenPedal", "guitarLeftHandTapping", "guitarOpenPedal", "guitarRightHandTapping",
     "guitarShake", "guitarString0", "guitarString1", "guitarString10", "guitarString11", "guitarString12", "guitarString13",
     "guitarString2", "guitarString3", "guitarString4", "guitarString5", "guitarString6", "guitarString7", "guitarString8", "guitarString9",
     "guitarStrumDown", "guitarStrumUp", "guitarVibratoBarDip", "guitarVibratoBarScoop", "guitarVibratoStroke", "guitarVolumeSwell",
     "guitarWideVibratoStroke", "handbellsBelltree", "handbellsDamp3", "handbellsEcho1", "handbellsEcho2", "handbellsGyro",
     "handbellsHandMartellato", "handbellsMalletBellOnTable", "handbellsMalletBellSuspended", "handbellsMalletLft", "handbellsMartellato",
     "handbellsMartellatoLift", "handbellsMutedMartellato", "handbellsPluckLift", "handbellsSwing", "handbellsSwingDown",
     "handbellsSwingUp", "handbellsTablePairBells", "handbellsTableSingleBell", "harpMetalRod", "harpPedalCentered", "harpPedalDivider",
     "harpPedalLowered", "harpPedalRaised", "harpSalzedoAeolianAscending", "harpSalzedoAeolianDescending", "harpSalzedoDampAbove",
     "harpSalzedoDampBelow", "harpSalzedoDampBothHands", "harpSalzedoDampLowStrings", "harpSalzedoFluidicSoundsLeft",
     "harpSalzedoFluidicSoundsRight", "harpSalzedoIsolatedSounds", "harpSalzedoMetallicSounds", "harpSalzedoMetallicSoundsOneString",
     "harpSalzedoMuffleTotally", "harpSalzedoOboicFlux", "harpSalzedoPlayUpperEnd", "harpSalzedoSlideWithSuppleness",
     "harpSalzedoSnareDrum", "harpSalzedoTamTamSounds", "harpSalzedoThunderEffect", "harpSalzedoTimpanicSounds",
     "harpSalzedoWhistlingSounds", "harpStringNoiseStem", "harpTuningKey", "harpTuningKeyGlissando", "harpTuningKeyHandle",
     "harpTuningKeyShank", "indianDrumClef", "kahnBackChug", "kahnBackFlap", "kahnBackRiff", "kahnBackRip", "kahnBallChange", "kahnBallDig",
     "kahnBrushBackward", "kahnBrushForward", "kahnChug", "kahnClap", "kahnDoubleSnap", "kahnDoubleWing", "kahnDrawStep", "kahnDrawTap",
     "kahnFlam", "kahnFlap", "kahnFlapStep", "kahnFlat", "kahnFleaHop", "kahnFleaTap", "kahnGraceTap", "kahnGraceTapChange",
     "kahnGraceTapHop", "kahnGraceTapStamp", "kahnHeel", "kahnHeelChange", "kahnHeelClick", "kahnHeelDrop", "kahnHeelStep", "kahnHeelTap",
     "kahnHop", "kahnJumpApart", "kahnJumpTogether", "kahnKneeInward", "kahnKneeOutward", "kahnLeap", "kahnLeapFlatFoot",
     "kahnLeapHeelClick", "kahnLeftCatch", "kahnLeftCross", "kahnLeftFoot", "kahnLeftToeStrike", "kahnLeftTurn", "kahnOverTheTop",
     "kahnOverTheTopTap", "kahnPull", "kahnPush", "kahnRiff", "kahnRiffle", "kahnRightCatch", "kahnRightCross", "kahnRightFoot",
     "kahnRightToeStrike", "kahnRightTurn", "kahnRip", "kahnRipple", "kahnScrape", "kahnScuff", "kahnScuffle", "kahnShuffle", "kahnSlam",
     "kahnSlap", "kahnSlideStep", "kahnSlideTap", "kahnSnap", "kahnStamp", "kahnStampStamp", "kahnStep", "kahnStepStamp", "kahnStomp",
     "kahnStompBrush", "kahnTap", "kahnToe", "kahnToeClick", "kahnToeDrop", "kahnToeStep", "kahnToeTap", "kahnTrench", "kahnWing",
     "kahnWingChange", "kahnZank", "kahnZink", "keyboardBebung2DotsAbove", "keyboardBebung2DotsBelow", "keyboardBebung3DotsAbove",
     "keyboardBebung3DotsBelow", "keyboardBebung4DotsAbove", "keyboardBebung4DotsBelow", "keyboardLeftPedalPictogram",
     "keyboardMiddlePedalPictogram", "keyboardPedalD", "keyboardPedalDot", "keyboardPedalE", "keyboardPedalHalf", "keyboardPedalHalf2",
     "keyboardPedalHalf3", "keyboardPedalHeel1", "keyboardPedalHeel2", "keyboardPedalHeel3", "keyboardPedalHeelToToe",
     "keyboardPedalHeelToe", "keyboardPedalHookEnd", "keyboardPedalHookStart", "keyboardPedalHyphen", "keyboardPedalP",
     "keyboardPedalParensLeft", "keyboardPedalParensRight", "keyboardPedalPed", "keyboardPedalS", "keyboardPedalSost", "keyboardPedalToe1",
     "keyboardPedalToe2", "keyboardPedalToeToHeel", "keyboardPedalUp", "keyboardPedalUpNotch", "keyboardPedalUpSpecial",
     "keyboardPlayWithLH", "keyboardPlayWithLHEnd", "keyboardPlayWithRH", "keyboardPlayWithRHEnd", "keyboardPluckInside",
     "keyboardRightPedalPictogram", "kievanAccidentalFlat", "kievanAccidentalSharp", "kievanAugmentationDot", "kievanCClef",
     "kievanEndingSymbol", "kievanNote8thStemDown", "kievanNote8thStemUp", "kievanNoteBeam", "kievanNoteHalfStaffLine",
     "kievanNoteHalfStaffSpace", "kievanNoteQuarterStemDown", "kievanNoteQuarterStemUp", "kievanNoteReciting", "kievanNoteWhole",
     "kievanNoteWholeFinal", "kodalyHandDo", "kodalyHandFa", "kodalyHandLa", "kodalyHandMi", "kodalyHandRe", "kodalyHandSo", "kodalyHandTi",
     "leftRepeatSmall", "legerLine", "legerLineNarrow", "legerLineWide", "luteBarlineEndRepeat", "luteBarlineFinal",
     "luteBarlineStartRepeat", "luteDuration16th", "luteDuration32nd", "luteDuration8th", "luteDurationDoubleWhole", "luteDurationHalf",
     "luteDurationQuarter", "luteDurationWhole", "luteFingeringRHFirst", "luteFingeringRHSecond", "luteFingeringRHThird",
     "luteFingeringRHThumb", "luteFrench10thCourse", "luteFrench7thCourse", "luteFrench8thCourse", "luteFrench9thCourse",
     "luteFrenchAppoggiaturaAbove", "luteFrenchAppoggiaturaBelow", "luteFrenchFretA", "luteFrenchFretB", "luteFrenchFretC",
     "luteFrenchFretD", "luteFrenchFretE", "luteFrenchFretF", "luteFrenchFretG", "luteFrenchFretH", "luteFrenchFretI", "luteFrenchFretK",
     "luteFrenchFretL", "luteFrenchFretM", "luteFrenchFretN", "luteFrenchMordentInverted", "luteFrenchMordentLower",
     "luteFrenchMordentUpper", "luteGermanALower", "luteGermanAUpper", "luteGermanBLower", "luteGermanBUpper", "luteGermanCLower",
     "luteGermanCUpper", "luteGermanDLower", "luteGermanDUpper", "luteGermanELower", "luteGermanEUpper", "luteGermanFLower",
     "luteGermanFUpper", "luteGermanGLower", "luteGermanGUpper", "luteGermanHLower", "luteGermanHUpper", "luteGermanILower",
     "luteGermanIUpper", "luteGermanKLower", "luteGermanKUpper", "luteGermanLLower", "luteGermanLUpper", "luteGermanMLower",
     "luteGermanMUpper", "luteGermanNLower", "luteGermanNUpper", "luteGermanOLower", "luteGermanPLower", "luteGermanQLower",
     "luteGermanRLower", "luteGermanSLower", "luteGermanTLower", "luteGermanVLower", "luteGermanXLower", "luteGermanYLower",
     "luteGermanZLower", "luteItalianClefCSolFaUt", "luteItalianClefFFaUt", "luteItalianFret0", "luteItalianFret1", "luteItalianFret2",
     "luteItalianFret3", "luteItalianFret4", "luteItalianFret5", "luteItalianFret6", "luteItalianFret7", "luteItalianFret8",
     "luteItalianFret9", "luteItalianHoldFinger", "luteItalianHoldNote", "luteItalianReleaseFinger", "luteItalianTempoFast",
     "luteItalianTempoNeitherFastNorSlow", "luteItalianTempoSlow", "luteItalianTempoSomewhatFast", "luteItalianTempoVerySlow",
     "luteItalianTimeTriple", "luteItalianTremolo", "luteItalianVibrato", "luteStaff6Lines", "luteStaff6LinesNarrow", "luteStaff6LinesWide",
     "lyricsElision", "lyricsElisionNarrow", "lyricsElisionWide", "lyricsHyphenBaseline", "lyricsHyphenBaselineNonBreaking",
     "lyricsTextRepeat", "medRenFlatHardB", "medRenFlatSoftB", "medRenFlatWithDot", "medRenGClefCMN", "medRenLiquescenceCMN",
     "medRenLiquescentAscCMN", "medRenLiquescentDescCMN", "medRenNatural", "medRenNaturalWithCross", "medRenOriscusCMN", "medRenPlicaCMN",
     "medRenPunctumCMN", "medRenQuilismaCMN", "medRenSharpCroix", "medRenStrophicusCMN", "mensuralAlterationSign", "mensuralBlackBrevis",
     "mensuralBlackBrevisVoid", "mensuralBlackDragma", "mensuralBlackLonga", "mensuralBlackMaxima", "mensuralBlackMinima",
     "mensuralBlackMinimaVoid", "mensuralBlackSemibrevis", "mensuralBlackSemibrevisCaudata", "mensuralBlackSemibrevisOblique",
     "mensuralBlackSemibrevisVoid", "mensuralBlackSemiminima", "mensuralCclef", "mensuralCclefPetrucciPosHigh",
     "mensuralCclefPetrucciPosHighest", "mensuralCclefPetrucciPosLow", "mensuralCclefPetrucciPosLowest", "mensuralCclefPetrucciPosMiddle",
     "mensuralColorationEndRound", "mensuralColorationEndSquare", "mensuralColorationStartRound", "mensuralColorationStartSquare",
     "mensuralCombStemDiagonal", "mensuralCombStemDown", "mensuralCombStemDownFlagExtended", "mensuralCombStemDownFlagFlared",
     "mensuralCombStemDownFlagFusa", "mensuralCombStemDownFlagLeft", "mensuralCombStemDownFlagRight", "mensuralCombStemDownFlagSemiminima",
     "mensuralCombStemUp", "mensuralCombStemUpFlagExtended", "mensuralCombStemUpFlagFlared", "mensuralCombStemUpFlagFusa",
     "mensuralCombStemUpFlagLeft", "mensuralCombStemUpFlagRight", "mensuralCombStemUpFlagSemiminima", "mensuralCustosCheckmark",
     "mensuralCustosDown", "mensuralCustosTurn", "mensuralCustosUp", "mensuralFclef", "mensuralFclefPetrucci", "mensuralGclef",
     "mensuralGclefPetrucci", "mensuralModusImperfectumVert", "mensuralModusPerfectumVert", "mensuralNoteheadLongaBlack",
     "mensuralNoteheadLongaBlackVoid", "mensuralNoteheadLongaVoid", "mensuralNoteheadLongaWhite", "mensuralNoteheadMaximaBlack",
     "mensuralNoteheadMaximaBlackVoid", "mensuralNoteheadMaximaVoid", "mensuralNoteheadMaximaWhite", "mensuralNoteheadMinimaWhite",
     "mensuralNoteheadSemibrevisBlack", "mensuralNoteheadSemibrevisBlackVoid", "mensuralNoteheadSemibrevisBlackVoidTurned",
     "mensuralNoteheadSemibrevisVoid", "mensuralNoteheadSemiminimaWhite", "mensuralObliqueAsc2ndBlack", "mensuralObliqueAsc2ndBlackVoid",
     "mensuralObliqueAsc2ndVoid", "mensuralObliqueAsc2ndWhite", "mensuralObliqueAsc3rdBlack", "mensuralObliqueAsc3rdBlackVoid",
     "mensuralObliqueAsc3rdVoid", "mensuralObliqueAsc3rdWhite", "mensuralObliqueAsc4thBlack", "mensuralObliqueAsc4thBlackVoid",
     "mensuralObliqueAsc4thVoid", "mensuralObliqueAsc4thWhite", "mensuralObliqueAsc5thBlack", "mensuralObliqueAsc5thBlackVoid",
     "mensuralObliqueAsc5thVoid", "mensuralObliqueAsc5thWhite", "mensuralObliqueDesc2ndBlack", "mensuralObliqueDesc2ndBlackVoid",
     "mensuralObliqueDesc2ndVoid", "mensuralObliqueDesc2ndWhite", "mensuralObliqueDesc3rdBlack", "mensuralObliqueDesc3rdBlackVoid",
     "mensuralObliqueDesc3rdVoid", "mensuralObliqueDesc3rdWhite", "mensuralObliqueDesc4thBlack", "mensuralObliqueDesc4thBlackVoid",
     "mensuralObliqueDesc4thVoid", "mensuralObliqueDesc4thWhite", "mensuralObliqueDesc5thBlack", "mensuralObliqueDesc5thBlackVoid",
     "mensuralObliqueDesc5thVoid", "mensuralObliqueDesc5thWhite", "mensuralProlation1", "mensuralProlation10", "mensuralProlation11",
     "mensuralProlation2", "mensuralProlation3", "mensuralProlation4", "mensuralProlation5", "mensuralProlation6", "mensuralProlation7",
     "mensuralProlation8", "mensuralProlation9", "mensuralProlationCombiningDot", "mensuralProlationCombiningDotVoid",
     "mensuralProlationCombiningStroke", "mensuralProlationCombiningThreeDots", "mensuralProlationCombiningThreeDotsTri",
     "mensuralProlationCombiningTwoDots", "mensuralProportion1", "mensuralProportion2", "mensuralProportion3", "mensuralProportion4",
     "mensuralProportion5", "mensuralProportion6", "mensuralProportion7", "mensuralProportion8", "mensuralProportion9",
     "mensuralProportionMajor", "mensuralProportionMinor", "mensuralProportionProportioDupla1", "mensuralProportionProportioDupla2",
     "mensuralProportionProportioQuadrupla", "mensuralProportionProportioTripla", "mensuralProportionTempusPerfectum", "mensuralRestBrevis",
     "mensuralRestFusa", "mensuralRestLongaImperfecta", "mensuralRestLongaPerfecta", "mensuralRestMaxima", "mensuralRestMinima",
     "mensuralRestSemibrevis", "mensuralRestSemifusa", "mensuralRestSemiminima", "mensuralSignumDown", "mensuralSignumUp",
     "mensuralTempusImperfectumHoriz", "mensuralTempusPerfectumHoriz", "mensuralWhiteBrevis", "mensuralWhiteFusa", "mensuralWhiteLonga",
     "mensuralWhiteMaxima", "mensuralWhiteMinima", "mensuralWhiteSemibrevis", "mensuralWhiteSemiminima", "metAugmentationDot",
     "metNote1024thDown", "metNote1024thUp", "metNote128thDown", "metNote128thUp", "metNote16thDown", "metNote16thUp", "metNote256thDown",
     "metNote256thUp", "metNote32ndDown", "metNote32ndUp", "metNote512thDown", "metNote512thUp", "metNote64thDown", "metNote64thUp",
     "metNote8thDown", "metNote8thUp", "metNoteDoubleWhole", "metNoteDoubleWholeSquare", "metNoteHalfDown", "metNoteHalfUp",
     "metNoteQuarterDown", "metNoteQuarterUp", "metNoteWhole", "metricModulationArrowLeft", "metricModulationArrowRight", "miscDoNotCopy",
     "miscDoNotPhotocopy", "miscEyeglasses", "note1024thDown", "note1024thUp", "note128thDown", "note128thUp", "note16thDown", "note16thUp",
     "note256thDown", "note256thUp", "note32ndDown", "note32ndUp", "note512thDown", "note512thUp", "note64thDown", "note64thUp",
     "note8thDown", "note8thUp", "noteABlack", "noteAFlatBlack", "noteAFlatHalf", "noteAFlatWhole", "noteAHalf", "noteASharpBlack",
     "noteASharpHalf", "noteASharpWhole", "noteAWhole", "noteBBlack", "noteBFlatBlack", "noteBFlatHalf", "noteBFlatWhole", "noteBHalf",
     "noteBSharpBlack", "noteBSharpHalf", "noteBSharpWhole", "noteBWhole", "noteCBlack", "noteCFlatBlack", "noteCFlatHalf",
     "noteCFlatWhole", "noteCHalf", "noteCSharpBlack", "noteCSharpHalf", "noteCSharpWhole", "noteCWhole", "noteDBlack", "noteDFlatBlack",
     "noteDFlatHalf", "noteDFlatWhole", "noteDHalf", "noteDSharpBlack", "noteDSharpHalf", "noteDSharpWhole", "noteDWhole", "noteDiBlack",
     "noteDiHalf", "noteDiWhole", "noteDoBlack", "noteDoHalf", "noteDoWhole", "noteDoubleWhole", "noteDoubleWholeSquare", "noteEBlack",
     "noteEFlatBlack", "noteEFlatHalf", "noteEFlatWhole", "noteEHalf", "noteESharpBlack", "noteESharpHalf", "noteESharpWhole", "noteEWhole",
     "noteEmptyBlack", "noteEmptyHalf", "noteEmptyWhole", "noteFBlack", "noteFFlatBlack", "noteFFlatHalf", "noteFFlatWhole", "noteFHalf",
     "noteFSharpBlack", "noteFSharpHalf", "noteFSharpWhole", "noteFWhole", "noteFaBlack", "noteFaHalf", "noteFaWhole", "noteFiBlack",
     "noteFiHalf", "noteFiWhole", "noteGBlack", "noteGFlatBlack", "noteGFlatHalf", "noteGFlatWhole", "noteGHalf", "noteGSharpBlack",
     "noteGSharpHalf", "noteGSharpWhole", "noteGWhole", "noteHBlack", "noteHHalf", "noteHSharpBlack", "noteHSharpHalf", "noteHSharpWhole",
     "noteHWhole", "noteHalfDown", "noteHalfUp", "noteLaBlack", "noteLaHalf", "noteLaWhole", "noteLeBlack", "noteLeHalf", "noteLeWhole",
     "noteLiBlack", "noteLiHalf", "noteLiWhole", "noteMeBlack", "noteMeHalf", "noteMeWhole", "noteMiBlack", "noteMiHalf", "noteMiWhole",
     "noteQuarterDown", "noteQuarterUp", "noteRaBlack", "noteRaHalf", "noteRaWhole", "noteReBlack", "noteReHalf", "noteReWhole",
     "noteRiBlack", "noteRiHalf", "noteRiWhole", "noteSeBlack", "noteSeHalf", "noteSeWhole", "noteShapeArrowheadLeftBlack",
     "noteShapeArrowheadLeftDoubleWhole", "noteShapeArrowheadLeftWhite", "noteShapeDiamondBlack", "noteShapeDiamondDoubleWhole",
     "noteShapeDiamondWhite", "noteShapeIsoscelesTriangleBlack", "noteShapeIsoscelesTriangleDoubleWhole", "noteShapeIsoscelesTriangleWhite",
     "noteShapeKeystoneBlack", "noteShapeKeystoneDoubleWhole", "noteShapeKeystoneWhite", "noteShapeMoonBlack", "noteShapeMoonDoubleWhole",
     "noteShapeMoonLeftBlack", "noteShapeMoonLeftDoubleWhole", "noteShapeMoonLeftWhite", "noteShapeMoonWhite", "noteShapeQuarterMoonBlack",
     "noteShapeQuarterMoonDoubleWhole", "noteShapeQuarterMoonWhite", "noteShapeRoundBlack", "noteShapeRoundDoubleWhole",
     "noteShapeRoundWhite", "noteShapeSquareBlack", "noteShapeSquareDoubleWhole", "noteShapeSquareWhite", "noteShapeTriangleLeftBlack",
     "noteShapeTriangleLeftDoubleWhole", "noteShapeTriangleLeftWhite", "noteShapeTriangleRightBlack", "noteShapeTriangleRightDoubleWhole",
     "noteShapeTriangleRightWhite", "noteShapeTriangleRoundBlack", "noteShapeTriangleRoundDoubleWhole", "noteShapeTriangleRoundLeftBlack",
     "noteShapeTriangleRoundLeftDoubleWhole", "noteShapeTriangleRoundLeftWhite", "noteShapeTriangleRoundWhite", "noteShapeTriangleUpBlack",
     "noteShapeTriangleUpDoubleWhole", "noteShapeTriangleUpWhite", "noteSiBlack", "noteSiHalf", "noteSiWhole", "noteSoBlack", "noteSoHalf",
     "noteSoWhole", "noteTeBlack", "noteTeHalf", "noteTeWhole", "noteTiBlack", "noteTiHalf", "noteTiWhole", "noteWhole", "noteheadBlack",
     "noteheadCircleSlash", "noteheadCircleX", "noteheadCircleXDoubleWhole", "noteheadCircleXHalf", "noteheadCircleXWhole",
     "noteheadCircledBlack", "noteheadCircledBlackLarge", "noteheadCircledDoubleWhole", "noteheadCircledDoubleWholeLarge",
     "noteheadCircledHalf", "noteheadCircledHalfLarge", "noteheadCircledWhole", "noteheadCircledWholeLarge", "noteheadCircledXLarge",
     "noteheadClusterDoubleWhole2nd", "noteheadClusterDoubleWhole3rd", "noteheadClusterDoubleWholeBottom",
     "noteheadClusterDoubleWholeMiddle", "noteheadClusterDoubleWholeTop", "noteheadClusterHalf2nd", "noteheadClusterHalf3rd",
     "noteheadClusterHalfBottom", "noteheadClusterHalfMiddle", "noteheadClusterHalfTop", "noteheadClusterQuarter2nd",
     "noteheadClusterQuarter3rd", "noteheadClusterQuarterBottom", "noteheadClusterQuarterMiddle", "noteheadClusterQuarterTop",
     "noteheadClusterRoundBlack", "noteheadClusterRoundWhite", "noteheadClusterSquareBlack", "noteheadClusterSquareWhite",
     "noteheadClusterWhole2nd", "noteheadClusterWhole3rd", "noteheadClusterWholeBottom", "noteheadClusterWholeMiddle",
     "noteheadClusterWholeTop", "noteheadCowellEleventhNoteSeriesHalf", "noteheadCowellEleventhNoteSeriesWhole",
     "noteheadCowellEleventhSeriesBlack", "noteheadCowellFifteenthNoteSeriesBlack", "noteheadCowellFifteenthNoteSeriesHalf",
     "noteheadCowellFifteenthNoteSeriesWhole", "noteheadCowellFifthNoteSeriesBlack", "noteheadCowellFifthNoteSeriesHalf",
     "noteheadCowellFifthNoteSeriesWhole", "noteheadCowellNinthNoteSeriesBlack", "noteheadCowellNinthNoteSeriesHalf",
     "noteheadCowellNinthNoteSeriesWhole", "noteheadCowellSeventhNoteSeriesBlack", "noteheadCowellSeventhNoteSeriesHalf",
     "noteheadCowellSeventhNoteSeriesWhole", "noteheadCowellThirdNoteSeriesBlack", "noteheadCowellThirdNoteSeriesHalf",
     "noteheadCowellThirdNoteSeriesWhole", "noteheadCowellThirteenthNoteSeriesBlack", "noteheadCowellThirteenthNoteSeriesHalf",
     "noteheadCowellThirteenthNoteSeriesWhole", "noteheadDiamondBlack", "noteheadDiamondBlackOld", "noteheadDiamondBlackWide",
     "noteheadDiamondClusterBlack2nd", "noteheadDiamondClusterBlack3rd", "noteheadDiamondClusterBlackBottom",
     "noteheadDiamondClusterBlackMiddle", "noteheadDiamondClusterBlackTop", "noteheadDiamondClusterWhite2nd",
     "noteheadDiamondClusterWhite3rd", "noteheadDiamondClusterWhiteBottom", "noteheadDiamondClusterWhiteMiddle",
     "noteheadDiamondClusterWhiteTop", "noteheadDiamondDoubleWhole", "noteheadDiamondDoubleWholeOld", "noteheadDiamondHalf",
     "noteheadDiamondHalfFilled", "noteheadDiamondHalfOld", "noteheadDiamondHalfWide", "noteheadDiamondOpen", "noteheadDiamondWhite",
     "noteheadDiamondWhiteWide", "noteheadDiamondWhole", "noteheadDiamondWholeOld", "noteheadDoubleWhole", "noteheadDoubleWholeSquare",
     "noteheadDoubleWholeWithX", "noteheadHalf", "noteheadHalfFilled", "noteheadHalfWithX", "noteheadHeavyX", "noteheadHeavyXHat",
     "noteheadLargeArrowDownBlack", "noteheadLargeArrowDownDoubleWhole", "noteheadLargeArrowDownHalf", "noteheadLargeArrowDownWhole",
     "noteheadLargeArrowUpBlack", "noteheadLargeArrowUpDoubleWhole", "noteheadLargeArrowUpHalf", "noteheadLargeArrowUpWhole",
     "noteheadMoonBlack", "noteheadMoonWhite", "noteheadNancarrowSine", "noteheadNull", "noteheadParenthesis", "noteheadParenthesisLeft",
     "noteheadParenthesisRight", "noteheadPlusBlack", "noteheadPlusDoubleWhole", "noteheadPlusHalf", "noteheadPlusWhole",
     "noteheadRectangularClusterBlackBottom", "noteheadRectangularClusterBlackMiddle", "noteheadRectangularClusterBlackTop",
     "noteheadRectangularClusterWhiteBottom", "noteheadRectangularClusterWhiteMiddle", "noteheadRectangularClusterWhiteTop",
     "noteheadRoundBlack", "noteheadRoundBlackDoubleSlashed", "noteheadRoundBlackLarge", "noteheadRoundBlackSlashed",
     "noteheadRoundBlackSlashedLarge", "noteheadRoundWhite", "noteheadRoundWhiteDoubleSlashed", "noteheadRoundWhiteLarge",
     "noteheadRoundWhiteSlashed", "noteheadRoundWhiteSlashedLarge", "noteheadRoundWhiteWithDot", "noteheadRoundWhiteWithDotLarge",
     "noteheadSlashDiamondWhite", "noteheadSlashHorizontalEnds", "noteheadSlashHorizontalEndsMuted", "noteheadSlashVerticalEnds",
     "noteheadSlashVerticalEndsMuted", "noteheadSlashVerticalEndsSmall", "noteheadSlashWhiteDoubleWhole", "noteheadSlashWhiteHalf",
     "noteheadSlashWhiteMuted", "noteheadSlashWhiteWhole", "noteheadSlashX", "noteheadSlashedBlack1", "noteheadSlashedBlack2",
     "noteheadSlashedDoubleWhole1", "noteheadSlashedDoubleWhole2", "noteheadSlashedHalf1", "noteheadSlashedHalf2", "noteheadSlashedWhole1",
     "noteheadSlashedWhole2", "noteheadSquareBlack", "noteheadSquareBlackLarge", "noteheadSquareBlackWhite", "noteheadSquareWhite",
     "noteheadTriangleDownBlack", "noteheadTriangleDownDoubleWhole", "noteheadTriangleDownHalf", "noteheadTriangleDownWhite",
     "noteheadTriangleDownWhole", "noteheadTriangleLeftBlack", "noteheadTriangleLeftWhite", "noteheadTriangleRightBlack",
     "noteheadTriangleRightWhite", "noteheadTriangleRoundDownBlack", "noteheadTriangleRoundDownWhite", "noteheadTriangleUpBlack",
     "noteheadTriangleUpDoubleWhole", "noteheadTriangleUpHalf", "noteheadTriangleUpRightBlack", "noteheadTriangleUpRightWhite",
     "noteheadTriangleUpWhite", "noteheadTriangleUpWhole", "noteheadVoidWithX", "noteheadWhole", "noteheadWholeFilled",
     "noteheadWholeWithX", "noteheadXBlack", "noteheadXDoubleWhole", "noteheadXHalf", "noteheadXOrnate", "noteheadXOrnateEllipse",
     "noteheadXWhole", "octaveBaselineA", "octaveBaselineB", "octaveBaselineM", "octaveBaselineV", "octaveBassa", "octaveLoco",
     "octaveParensLeft", "octaveParensRight", "octaveSuperscriptA", "octaveSuperscriptB", "octaveSuperscriptM", "octaveSuperscriptV",
     "oneHandedRollStevens", "organGerman2Fusae", "organGerman2Minimae", "organGerman2OctaveUp", "organGerman2Semifusae",
     "organGerman2Semiminimae", "organGerman3Fusae", "organGerman3Minimae", "organGerman3Semifusae", "organGerman3Semiminimae",
     "organGerman4Fusae", "organGerman4Minimae", "organGerman4Semifusae", "organGerman4Semiminimae", "organGerman5Fusae",
     "organGerman5Minimae", "organGerman5Semifusae", "organGerman5Semiminimae", "organGerman6Fusae", "organGerman6Minimae",
     "organGerman6Semifusae", "organGerman6Semiminimae", "organGermanALower", "organGermanAUpper", "organGermanAugmentationDot",
     "organGermanBLower", "organGermanBUpper", "organGermanBuxheimerBrevis2", "organGermanBuxheimerBrevis3",
     "organGermanBuxheimerMinimaRest", "organGermanBuxheimerSemibrevis", "organGermanBuxheimerSemibrevisRest", "organGermanCLower",
     "organGermanCUpper", "organGermanCisLower", "organGermanCisUpper", "organGermanDLower", "organGermanDUpper", "organGermanDisLower",
     "organGermanDisUpper", "organGermanELower", "organGermanEUpper", "organGermanFLower", "organGermanFUpper", "organGermanFisLower",
     "organGermanFisUpper", "organGermanFusa", "organGermanFusaRest", "organGermanGLower", "organGermanGUpper", "organGermanGisLower",
     "organGermanGisUpper", "organGermanHLower", "organGermanHUpper", "organGermanMinima", "organGermanMinimaRest", "organGermanOctaveDown",
     "organGermanOctaveUp", "organGermanSemibrevis", "organGermanSemibrevisRest", "organGermanSemifusa", "organGermanSemifusaRest",
     "organGermanSemiminima", "organGermanSemiminimaRest", "organGermanTie", "ornamentBottomLeftConcaveStroke",
     "ornamentBottomLeftConcaveStrokeLarge", "ornamentBottomLeftConvexStroke", "ornamentBottomRightConcaveStroke",
     "ornamentBottomRightConvexStroke", "ornamentComma", "ornamentDoubleObliqueLinesAfterNote", "ornamentDoubleObliqueLinesBeforeNote",
     "ornamentDownCurve", "ornamentHaydn", "ornamentHighLeftConcaveStroke", "ornamentHighLeftConvexStroke",
     "ornamentHighRightConcaveStroke", "ornamentHighRightConvexStroke", "ornamentHookAfterNote", "ornamentHookBeforeNote",
     "ornamentLeftFacingHalfCircle", "ornamentLeftFacingHook", "ornamentLeftPlus", "ornamentLeftShakeT", "ornamentLeftVerticalStroke",
     "ornamentLeftVerticalStrokeWithCross", "ornamentLowLeftConcaveStroke", "ornamentLowLeftConvexStroke", "ornamentLowRightConcaveStroke",
     "ornamentLowRightConvexStroke", "ornamentMiddleVerticalStroke", "ornamentMordent", "ornamentObliqueLineAfterNote",
     "ornamentObliqueLineBeforeNote", "ornamentObliqueLineHorizAfterNote", "ornamentObliqueLineHorizBeforeNote", "ornamentOriscus",
     "ornamentPinceCouperin", "ornamentPortDeVoixV", "ornamentPrecompAppoggTrill", "ornamentPrecompAppoggTrillSuffix",
     "ornamentPrecompCadence", "ornamentPrecompCadenceUpperPrefix", "ornamentPrecompCadenceUpperPrefixTurn",
     "ornamentPrecompCadenceWithTurn", "ornamentPrecompDescendingSlide", "ornamentPrecompDoubleCadenceLowerPrefix",
     "ornamentPrecompDoubleCadenceUpperPrefix", "ornamentPrecompDoubleCadenceUpperPrefixTurn", "ornamentPrecompInvertedMordentUpperPrefix",
     "ornamentPrecompMordentRelease", "ornamentPrecompMordentUpperPrefix", "ornamentPrecompPortDeVoixMordent", "ornamentPrecompSlide",
     "ornamentPrecompSlideTrillBach", "ornamentPrecompSlideTrillDAnglebert", "ornamentPrecompSlideTrillMarpurg",
     "ornamentPrecompSlideTrillMuffat", "ornamentPrecompSlideTrillSuffixMuffat", "ornamentPrecompTrillLowerSuffix",
     "ornamentPrecompTrillSuffixDandrieu", "ornamentPrecompTrillWithMordent", "ornamentPrecompTurnTrillBach",
     "ornamentPrecompTurnTrillDAnglebert", "ornamentQuilisma", "ornamentRightFacingHalfCircle", "ornamentRightFacingHook",
     "ornamentRightVerticalStroke", "ornamentSchleifer", "ornamentShake3", "ornamentShakeMuffat1", "ornamentShortObliqueLineAfterNote",
     "ornamentShortObliqueLineBeforeNote", "ornamentShortTrill", "ornamentTopLeftConcaveStroke", "ornamentTopLeftConvexStroke",
     "ornamentTopRightConcaveStroke", "ornamentTopRightConvexStroke", "ornamentTremblement", "ornamentTremblementCouperin", "ornamentTrill",
     "ornamentTurn", "ornamentTurnInverted", "ornamentTurnSlash", "ornamentTurnUp", "ornamentTurnUpS", "ornamentUpCurve",
     "ornamentVerticalLine", "ornamentZigZagLineNoRightEnd", "ornamentZigZagLineWithRightEnd", "ottava", "ottavaAlta", "ottavaBassa",
     "ottavaBassaBa", "ottavaBassaVb", "pendereckiTremolo", "pictAgogo", "pictAlmglocken", "pictAnvil", "pictBambooChimes",
     "pictBambooScraper", "pictBassDrum", "pictBassDrumOnSide", "pictBeaterBow", "pictBeaterBox", "pictBeaterBrassMalletsDown",
     "pictBeaterBrassMalletsLeft", "pictBeaterBrassMalletsRight", "pictBeaterBrassMalletsUp", "pictBeaterCombiningDashedCircle",
     "pictBeaterCombiningParentheses", "pictBeaterDoubleBassDrumDown", "pictBeaterDoubleBassDrumUp", "pictBeaterFinger",
     "pictBeaterFingernails", "pictBeaterFist", "pictBeaterGuiroScraper", "pictBeaterHammer", "pictBeaterHammerMetalDown",
     "pictBeaterHammerMetalUp", "pictBeaterHammerPlasticDown", "pictBeaterHammerPlasticUp", "pictBeaterHammerWoodDown",
     "pictBeaterHammerWoodUp", "pictBeaterHand", "pictBeaterHardBassDrumDown", "pictBeaterHardBassDrumUp", "pictBeaterHardGlockenspielDown",
     "pictBeaterHardGlockenspielLeft", "pictBeaterHardGlockenspielRight", "pictBeaterHardGlockenspielUp", "pictBeaterHardTimpaniDown",
     "pictBeaterHardTimpaniLeft", "pictBeaterHardTimpaniRight", "pictBeaterHardTimpaniUp", "pictBeaterHardXylophoneDown",
     "pictBeaterHardXylophoneLeft", "pictBeaterHardXylophoneRight", "pictBeaterHardXylophoneUp", "pictBeaterHardYarnDown",
     "pictBeaterHardYarnLeft", "pictBeaterHardYarnRight", "pictBeaterHardYarnUp", "pictBeaterJazzSticksDown", "pictBeaterJazzSticksUp",
     "pictBeaterKnittingNeedle", "pictBeaterMallet", "pictBeaterMalletDown", "pictBeaterMediumBassDrumDown", "pictBeaterMediumBassDrumUp",
     "pictBeaterMediumTimpaniDown", "pictBeaterMediumTimpaniLeft", "pictBeaterMediumTimpaniRight", "pictBeaterMediumTimpaniUp",
     "pictBeaterMediumXylophoneDown", "pictBeaterMediumXylophoneLeft", "pictBeaterMediumXylophoneRight", "pictBeaterMediumXylophoneUp",
     "pictBeaterMediumYarnDown", "pictBeaterMediumYarnLeft", "pictBeaterMediumYarnRight", "pictBeaterMediumYarnUp",
     "pictBeaterMetalBassDrumDown", "pictBeaterMetalBassDrumUp", "pictBeaterMetalDown", "pictBeaterMetalHammer", "pictBeaterMetalLeft",
     "pictBeaterMetalRight", "pictBeaterMetalUp", "pictBeaterSnareSticksDown", "pictBeaterSnareSticksUp", "pictBeaterSoftBassDrumDown",
     "pictBeaterSoftBassDrumUp", "pictBeaterSoftGlockenspielDown", "pictBeaterSoftGlockenspielLeft", "pictBeaterSoftGlockenspielRight",
     "pictBeaterSoftGlockenspielUp", "pictBeaterSoftTimpaniDown", "pictBeaterSoftTimpaniLeft", "pictBeaterSoftTimpaniRight",
     "pictBeaterSoftTimpaniUp", "pictBeaterSoftXylophone", "pictBeaterSoftXylophoneDown", "pictBeaterSoftXylophoneLeft",
     "pictBeaterSoftXylophoneRight", "pictBeaterSoftXylophoneUp", "pictBeaterSoftYarnDown", "pictBeaterSoftYarnLeft",
     "pictBeaterSoftYarnRight", "pictBeaterSoftYarnUp", "pictBeaterSpoonWoodenMallet", "pictBeaterSuperballDown", "pictBeaterSuperballLeft",
     "pictBeaterSuperballRight", "pictBeaterSuperballUp", "pictBeaterTriangleDown", "pictBeaterTrianglePlain", "pictBeaterTriangleUp",
     "pictBeaterWireBrushesDown", "pictBeaterWireBrushesUp", "pictBeaterWoodTimpaniDown", "pictBeaterWoodTimpaniLeft",
     "pictBeaterWoodTimpaniRight", "pictBeaterWoodTimpaniUp", "pictBeaterWoodXylophoneDown", "pictBeaterWoodXylophoneLeft",
     "pictBeaterWoodXylophoneRight", "pictBeaterWoodXylophoneUp", "pictBell", "pictBellOfCymbal", "pictBellPlate", "pictBellTree",
     "pictBirdWhistle", "pictBoardClapper", "pictBongos", "pictBrakeDrum", "pictCabasa", "pictCannon", "pictCarHorn", "pictCastanets",
     "pictCastanetsWithHandle", "pictCelesta", "pictCencerro", "pictCenter1", "pictCenter2", "pictCenter3", "pictChainRattle", "pictChimes",
     "pictChineseCymbal", "pictChokeCymbal", "pictClaves", "pictCoins", "pictConga", "pictCowBell", "pictCrashCymbals", "pictCrotales",
     "pictCrushStem", "pictCuica", "pictCymbalTongs", "pictDamp1", "pictDamp2", "pictDamp3", "pictDamp4", "pictDeadNoteStem",
     "pictDrumStick", "pictDuckCall", "pictEdgeOfCymbal", "pictEmptyTrap", "pictFingerCymbals", "pictFlexatone", "pictFootballRatchet",
     "pictGlassHarmonica", "pictGlassHarp", "pictGlassPlateChimes", "pictGlassTubeChimes", "pictGlsp", "pictGlspSmithBrindle",
     "pictGobletDrum", "pictGong", "pictGongWithButton", "pictGuiro", "pictGumHardDown", "pictGumHardLeft", "pictGumHardRight",
     "pictGumHardUp", "pictGumMediumDown", "pictGumMediumLeft", "pictGumMediumRight", "pictGumMediumUp", "pictGumSoftDown",
     "pictGumSoftLeft", "pictGumSoftRight", "pictGumSoftUp", "pictHalfOpen1", "pictHalfOpen2", "pictHandbell", "pictHiHat",
     "pictHiHatOnStand", "pictJawHarp", "pictJingleBells", "pictKlaxonHorn", "pictLeftHandCircle", "pictLionsRoar", "pictLithophone",
     "pictLogDrum", "pictLotusFlute", "pictMar", "pictMarSmithBrindle", "pictMaraca", "pictMaracas", "pictMegaphone",
     "pictMetalPlateChimes", "pictMetalTubeChimes", "pictMusicalSaw", "pictNormalPosition", "pictOnRim", "pictOpen", "pictOpenRimShot",
     "pictPistolShot", "pictPoliceWhistle", "pictQuijada", "pictRainstick", "pictRatchet", "pictRecoReco", "pictRightHandSquare",
     "pictRim1", "pictRim2", "pictRim3", "pictRimShotOnStem", "pictSandpaperBlocks", "pictScrapeAroundRim", "pictScrapeAroundRimClockwise",
     "pictScrapeCenterToEdge", "pictScrapeEdgeToCenter", "pictShellBells", "pictShellChimes", "pictSiren", "pictSistrum",
     "pictSizzleCymbal", "pictSleighBell", "pictSlideBrushOnGong", "pictSlideWhistle", "pictSlitDrum", "pictSnareDrum",
     "pictSnareDrumMilitary", "pictSnareDrumSnaresOff", "pictSteelDrums", "pictStickShot", "pictSuperball", "pictSuspendedCymbal",
     "pictSwishStem", "pictTabla", "pictTamTam", "pictTamTamWithBeater", "pictTambourine", "pictTempleBlocks", "pictTenorDrum",
     "pictThundersheet", "pictTimbales", "pictTimpani", "pictTomTom", "pictTomTomChinese", "pictTomTomIndoAmerican", "pictTomTomJapanese",
     "pictTriangle", "pictTubaphone", "pictTubularBells", "pictTurnLeftStem", "pictTurnRightLeftStem", "pictTurnRightStem", "pictVib",
     "pictVibMotorOff", "pictVibSmithBrindle", "pictVibraslap", "pictVietnameseHat", "pictWhip", "pictWindChimesGlass", "pictWindMachine",
     "pictWindWhistle", "pictWoodBlock", "pictWoundHardDown", "pictWoundHardLeft", "pictWoundHardRight", "pictWoundHardUp",
     "pictWoundSoftDown", "pictWoundSoftLeft", "pictWoundSoftRight", "pictWoundSoftUp", "pictXyl", "pictXylBass", "pictXylSmithBrindle",
     "pictXylTenor", "pictXylTenorTrough", "pictXylTrough", "pluckedBuzzPizzicato", "pluckedDamp", "pluckedDampAll", "pluckedDampOnStem",
     "pluckedFingernailFlick", "pluckedLeftHandPizzicato", "pluckedPlectrum", "pluckedSnapPizzicatoAbove", "pluckedSnapPizzicatoBelow",
     "pluckedWithFingernails", "quindicesima", "quindicesimaAlta", "quindicesimaBassa", "quindicesimaBassaMb", "repeat1Bar", "repeat2Bars",
     "repeat4Bars", "repeatBarLowerDot", "repeatBarSlash", "repeatBarUpperDot", "repeatDot", "repeatDots", "repeatLeft", "repeatRight",
     "repeatRightLeft", "rest1024th", "rest128th", "rest16th", "rest256th", "rest32nd", "rest512th", "rest64th", "rest8th",
     "restDoubleWhole", "restDoubleWholeLegerLine", "restHBar", "restHBarLeft", "restHBarMiddle", "restHBarRight", "restHalf",
     "restHalfLegerLine", "restLonga", "restMaxima", "restQuarter", "restQuarterOld", "restQuarterZ", "restWhole", "restWholeLegerLine",
     "reversedBrace", "reversedBracketBottom", "reversedBracketTop", "rightRepeatSmall", "scaleDegree1", "scaleDegree2", "scaleDegree3",
     "scaleDegree4", "scaleDegree5", "scaleDegree6", "scaleDegree7", "scaleDegree8", "scaleDegree9", "schaefferClef",
     "schaefferFClefToGClef", "schaefferGClefToFClef", "schaefferPreviousClef", "segno", "segnoSerpent1", "segnoSerpent2",
     "semipitchedPercussionClef1", "semipitchedPercussionClef2", "smnFlat", "smnFlatWhite", "smnHistoryDoubleFlat", "smnHistoryDoubleSharp",
     "smnHistoryFlat", "smnHistorySharp", "smnNatural", "smnSharp", "smnSharpDown", "smnSharpWhite", "smnSharpWhiteDown", "splitBarDivider",
     "staff1Line", "staff1LineNarrow", "staff1LineWide", "staff2Lines", "staff2LinesNarrow", "staff2LinesWide", "staff3Lines",
     "staff3LinesNarrow", "staff3LinesWide", "staff4Lines", "staff4LinesNarrow", "staff4LinesWide", "staff5Lines", "staff5LinesNarrow",
     "staff5LinesWide", "staff6Lines", "staff6LinesNarrow", "staff6LinesWide", "staffDivideArrowDown", "staffDivideArrowUp",
     "staffDivideArrowUpDown", "staffPosLower1", "staffPosLower2", "staffPosLower3", "staffPosLower4", "staffPosLower5", "staffPosLower6",
     "staffPosLower7", "staffPosLower8", "staffPosRaise1", "staffPosRaise2", "staffPosRaise3", "staffPosRaise4", "staffPosRaise5",
     "staffPosRaise6", "staffPosRaise7", "staffPosRaise8", "stem", "stemBowOnBridge", "stemBowOnTailpiece", "stemBuzzRoll", "stemDamp",
     "stemHarpStringNoise", "stemMultiphonicsBlack", "stemMultiphonicsBlackWhite", "stemMultiphonicsWhite", "stemPendereckiTremolo",
     "stemRimShot", "stemSprechgesang", "stemSulPonticello", "stemSussurando", "stemSwished", "stemVibratoPulse", "stockhausenTremolo",
     "stringsBowBehindBridge", "stringsBowBehindBridgeFourStrings", "stringsBowBehindBridgeOneString", "stringsBowBehindBridgeThreeStrings",
     "stringsBowBehindBridgeTwoStrings", "stringsBowOnBridge", "stringsBowOnTailpiece", "stringsChangeBowDirection", "stringsDownBow",
     "stringsDownBowAwayFromBody", "stringsDownBowBeyondBridge", "stringsDownBowTowardsBody", "stringsDownBowTurned", "stringsFouette",
     "stringsHalfHarmonic", "stringsHarmonic", "stringsJeteAbove", "stringsJeteBelow", "stringsMuteOff", "stringsMuteOn",
     "stringsOverpressureDownBow", "stringsOverpressureNoDirection", "stringsOverpressurePossibileDownBow",
     "stringsOverpressurePossibileUpBow", "stringsOverpressureUpBow", "stringsScrapeCircularClockwise",
     "stringsScrapeCircularCounterclockwise", "stringsScrapeParallelInward", "stringsScrapeParallelOutward", "stringsThumbPosition",
     "stringsThumbPositionTurned", "stringsTripleChopInward", "stringsTripleChopOutward", "stringsUpBow", "stringsUpBowAwayFromBody",
     "stringsUpBowBeyondBridge", "stringsUpBowTowardsBody", "stringsUpBowTurned", "stringsVibratoPulse",
     "swissRudimentsNoteheadBlackDouble", "swissRudimentsNoteheadBlackFlam", "swissRudimentsNoteheadHalfDouble",
     "swissRudimentsNoteheadHalfFlam", "systemDivider", "systemDividerExtraLong", "systemDividerLong", "textAugmentationDot",
     "textBlackNoteFrac16thLongStem", "textBlackNoteFrac16thShortStem", "textBlackNoteFrac32ndLongStem", "textBlackNoteFrac8thLongStem",
     "textBlackNoteFrac8thShortStem", "textBlackNoteLongStem", "textBlackNoteShortStem", "textCont16thBeamLongStem",
     "textCont16thBeamShortStem", "textCont32ndBeamLongStem", "textCont8thBeamLongStem", "textCont8thBeamShortStem",
     "textHeadlessBlackNoteFrac16thLongStem", "textHeadlessBlackNoteFrac16thShortStem", "textHeadlessBlackNoteFrac32ndLongStem",
     "textHeadlessBlackNoteFrac8thLongStem", "textHeadlessBlackNoteFrac8thShortStem", "textHeadlessBlackNoteLongStem",
     "textHeadlessBlackNoteShortStem", "textTie", "textTuplet3LongStem", "textTuplet3ShortStem", "textTupletBracketEndLongStem",
     "textTupletBracketEndShortStem", "textTupletBracketStartLongStem", "textTupletBracketStartShortStem", "timeSig0", "timeSig0Reversed",
     "timeSig0Turned", "timeSig1", "timeSig1Reversed", "timeSig1Turned", "timeSig2", "timeSig2Reversed", "timeSig2Turned", "timeSig3",
     "timeSig3Reversed", "timeSig3Turned", "timeSig4", "timeSig4Reversed", "timeSig4Turned", "timeSig5", "timeSig5Reversed",
     "timeSig5Turned", "timeSig6", "timeSig6Reversed", "timeSig6Turned", "timeSig7", "timeSig7Reversed", "timeSig7Turned", "timeSig8",
     "timeSig8Reversed", "timeSig8Turned", "timeSig9", "timeSig9Reversed", "timeSig9Turned", "timeSigBracketLeft",
     "timeSigBracketLeftSmall", "timeSigBracketRight", "timeSigBracketRightSmall", "timeSigCombDenominator", "timeSigCombNumerator",
     "timeSigComma", "timeSigCommon", "timeSigCommonReversed", "timeSigCommonTurned", "timeSigCut2", "timeSigCut3", "timeSigCutCommon",
     "timeSigCutCommonReversed", "timeSigCutCommonTurned", "timeSigEquals", "timeSigFractionHalf", "timeSigFractionOneThird",
     "timeSigFractionQuarter", "timeSigFractionThreeQuarters", "timeSigFractionTwoThirds", "timeSigFractionalSlash", "timeSigMinus",
     "timeSigMultiply", "timeSigOpenPenderecki", "timeSigParensLeft", "timeSigParensLeftSmall", "timeSigParensRight",
     "timeSigParensRightSmall", "timeSigPlus", "timeSigPlusSmall", "timeSigSlash", "timeSigX", "tremolo1", "tremolo2", "tremolo3",
     "tremolo4", "tremolo5", "tremoloDivisiDots2", "tremoloDivisiDots3", "tremoloDivisiDots4", "tremoloDivisiDots6", "tremoloFingered1",
     "tremoloFingered2", "tremoloFingered3", "tremoloFingered4", "tremoloFingered5", "tripleTongueAbove", "tripleTongueBelow", "tuplet0",
     "tuplet1", "tuplet2", "tuplet3", "tuplet4", "tuplet5", "tuplet6", "tuplet7", "tuplet8", "tuplet9", "tupletColon", "unmeasuredTremolo",
     "unmeasuredTremoloSimple", "unpitchedPercussionClef1", "unpitchedPercussionClef2", "ventiduesima", "ventiduesimaAlta",
     "ventiduesimaBassa", "ventiduesimaBassaMb", "vocalFingerClickStockhausen", "vocalHalbGesungen", "vocalMouthClosed", "vocalMouthOpen",
     "vocalMouthPursed", "vocalMouthSlightlyOpen", "vocalMouthWideOpen", "vocalNasalVoice", "vocalSprechgesang",
     "vocalTongueClickStockhausen", "vocalTongueFingerClickStockhausen", "vocalsSussurando", "wiggleArpeggiatoDown",
     "wiggleArpeggiatoDownArrow", "wiggleArpeggiatoDownSwash", "wiggleArpeggiatoUp", "wiggleArpeggiatoUpArrow", "wiggleArpeggiatoUpSwash",
     "wiggleCircular", "wiggleCircularConstant", "wiggleCircularConstantFlipped", "wiggleCircularConstantFlippedLarge",
     "wiggleCircularConstantLarge", "wiggleCircularEnd", "wiggleCircularLarge", "wiggleCircularLarger", "wiggleCircularLargerStill",
     "wiggleCircularLargest", "wiggleCircularSmall", "wiggleCircularStart", "wiggleGlissando", "wiggleGlissandoGroup1",
     "wiggleGlissandoGroup2", "wiggleGlissandoGroup3", "wiggleRandom1", "wiggleRandom2", "wiggleRandom3", "wiggleRandom4", "wiggleSawtooth",
     "wiggleSawtoothNarrow", "wiggleSawtoothWide", "wiggleSquareWave", "wiggleSquareWaveNarrow", "wiggleSquareWaveWide", "wiggleTrill",
     "wiggleTrillFast", "wiggleTrillFaster", "wiggleTrillFasterStill", "wiggleTrillFastest", "wiggleTrillSlow", "wiggleTrillSlower",
     "wiggleTrillSlowerStill", "wiggleTrillSlowest", "wiggleVIbratoLargestSlower", "wiggleVIbratoMediumSlower", "wiggleVibrato",
     "wiggleVibratoLargeFast", "wiggleVibratoLargeFaster", "wiggleVibratoLargeFasterStill", "wiggleVibratoLargeFastest",
     "wiggleVibratoLargeSlow", "wiggleVibratoLargeSlower", "wiggleVibratoLargeSlowest", "wiggleVibratoLargestFast",
     "wiggleVibratoLargestFaster", "wiggleVibratoLargestFasterStill", "wiggleVibratoLargestFastest", "wiggleVibratoLargestSlow",
     "wiggleVibratoLargestSlowest", "wiggleVibratoMediumFast", "wiggleVibratoMediumFaster", "wiggleVibratoMediumFasterStill",
     "wiggleVibratoMediumFastest", "wiggleVibratoMediumSlow", "wiggleVibratoMediumSlowest", "wiggleVibratoSmallFast",
     "wiggleVibratoSmallFaster", "wiggleVibratoSmallFasterStill", "wiggleVibratoSmallFastest", "wiggleVibratoSmallSlow",
     "wiggleVibratoSmallSlower", "wiggleVibratoSmallSlowest", "wiggleVibratoSmallestFast", "wiggleVibratoSmallestFaster",
     "wiggleVibratoSmallestFasterStill", "wiggleVibratoSmallestFastest", "wiggleVibratoSmallestSlow", "wiggleVibratoSmallestSlower",
     "wiggleVibratoSmallestSlowest", "wiggleVibratoStart", "wiggleVibratoWide", "wiggleWavy", "wiggleWavyNarrow", "wiggleWavyWide",
     "windClosedHole", "windFlatEmbouchure", "windHalfClosedHole1", "windHalfClosedHole2", "windHalfClosedHole3",
     "windLessRelaxedEmbouchure", "windLessTightEmbouchure", "windMouthpiecePop", "windMultiphonicsBlackStem",
     "windMultiphonicsBlackWhiteStem", "windMultiphonicsWhiteStem", "windOpenHole", "windReedPositionIn", "windReedPositionNormal",
     "windReedPositionOut", "windRelaxedEmbouchure", "windRimOnly", "windSharpEmbouchure", "windStrongAirPressure",
     "windThreeQuartersClosedHole", "windTightEmbouchure", "windTrillKey", "windVeryTightEmbouchure", "windWeakAirPressure",
     // SMuFL standard symbol names }}}

     //EXTENSIONS
     //SMuFL stylistic alternates which we need to access directly

     "noteheadDoubleWholeAlt", // double whole with double side bars
     "4stringTabClefSerif",    // TAB clef in script style
     "6stringTabClefSerif",    // TAB clef in script style
     "cClefFrench", "cClefFrench20C", "fClefFrench", "fClef19thCentury", "braceSmall", "braceLarge", "braceLarger",

     "flag1024thDownStraight", "flag1024thUpStraight", "flag128thDownStraight", "flag128thUpStraight", "flag16thDownStraight",
     "flag16thUpStraight", "flag256thDownStraight", "flag256thUpStraight", "flag32ndDownStraight", "flag32ndUpStraight",
     "flag512thDownStraight", "flag512thUpStraight", "flag64thDownStraight", "flag64thUpStraight", "flag8thDownStraight",
     "flag8thUpStraight",

     "timeSig0Large", "timeSig0Small", "timeSig0Narrow", "timeSig1Large", "timeSig1Small", "timeSig1Narrow", "timeSig2Large",
     "timeSig2Small", "timeSig2Narrow", "timeSig3Large", "timeSig3Small", "timeSig3Narrow", "timeSig4Large", "timeSig4Small",
     "timeSig4Narrow", "timeSig5Large", "timeSig5Small", "timeSig5Narrow", "timeSig6Large", "timeSig6Small", "timeSig6Narrow",
     "timeSig7Large", "timeSig7Small", "timeSig7Narrow", "timeSig8Large", "timeSig8Small", "timeSig8Narrow", "timeSig9Large",
     "timeSig9Small", "timeSig9Narrow", "timeSigBracketLeftSmallLarge", "timeSigBracketLeftSmallNarrow", "timeSigBracketRightSmallLarge",
     "timeSigBracketRightSmallNarrow", "timeSigBracketLeftLarge", "timeSigBracketLeftNarrow", "timeSigBracketRightLarge",
     "timeSigBracketRightNarrow", "timeSigCommonLarge", "timeSigCommonNarrow", "timeSigCutCommonLarge", "timeSigCutCommonNarrow",
     "timeSigPlusLarge", "timeSigPlusNarrow", "timeSigPlusSmallLarge", "timeSigPlusSmallNarrow", "timeSigFractionalSlashLarge",
     "timeSigFractionalSlashNarrow", "timeSigEqualsLarge", "timeSigEqualsNarrow", "timeSigMinusLarge", "timeSigMinusNarrow",
     "timeSigMultiplyLarge", "timeSigMultiplyNarrow", "timeSigParensLeftSmallLarge", "timeSigParensLeftSmallNarrow",
     "timeSigParensRightSmallLarge", "timeSigParensRightSmallNarrow", "timeSigParensLeftLarge", "timeSigParensLeftNarrow",
     "timeSigParensRightLarge", "timeSigParensRightNarrow", "timeSigCommaEqualsLarge", "timeSigCommaEqualsNarrow",
     "timeSigFractionQuarterLarge", "timeSigFractionQuarterNarrow", "timeSigFractionHalfLarge", "timeSigFractionHalfNarrow",
     "timeSigFractionThreeQuartersLarge", "timeSigFractionThreeQuartersNarrow", "timeSigFractionOneThirdLarge",
     "timeSigFractionOneThirdNarrow", "timeSigFractionTwoThirdsLarge", "timeSigFractionTwoThirdsNarrow", "timeSigXLarge", "timeSigXNarrow",
     "timeSigOpenPendereckiLarge", "timeSigOpenPendereckiNarrow", "timeSigCut2Large", "timeSigCut2Narrow", "timeSigCut3Large",
     "timeSigCut3Narrow",

     //MuseScore-local symbols, precomposed symbols to mimic some Emmentaler glyphs

     "ornamentPrallMordent", // ornamentPrecompTrillWithMordent ?
     "ornamentUpPrall",      // ornamentPrecompSlideTrillDAnglebert ?
     "ornamentUpMordent",    // ornamentPrecompSlideTrillBach ?
     "ornamentPrallDown",    // ornamentPrecompTrillLowerSuffix ?
     //  "ornamentDownPrall",        // -> SymId::ornamentPrecompMordentUpperPrefix },
     "ornamentDownMordent", // ornamentPrecompTurnTrillBach ?
     "ornamentPrallUp",     // ornamentPrecompTrillSuffixDandrieu ?
     "ornamentLinePrall",   // ornamentPRecompAppoggTrill ?

     //additional symbols
     "accidentalDoubleFlatParens", "accidentalFlatParens", "accidentalNaturalParens", "accidentalSharpParens",
     "accidentalDoubleSharpParens",

     "noteLongaUp", "noteLongaDown", "noteLongaSquareUp", "noteLongaSquareDown", "space"}};

constexpr auto canonical_index = [] {
    constexpr auto longest = std::max_element(symbol_names.begin(), symbol_names.end(), [](auto left, auto right) {
                                 return left.size() < right.size();
                             })->size();

    // Group by length before sorting so constexpr evaluation stays within Clang's step limit.
    loia::Array<size_t, longest + 1> ends{};
    for (const auto name : symbol_names) {
        ++ends[name.size()];
    }
    size_t offset = 0;
    for (auto &end : ends) {
        const auto count = end;
        end = offset;
        offset += count;
    }

    loia::Array<uint16_t, symbol_count> index{};
    for (size_t i = 0; i < symbol_names.size(); ++i) {
        index[ends[symbol_names[i].size()]++] = static_cast<uint16_t>(i);
    }

    auto start = index.begin();
    for (const auto end : ends) {
        auto stop = index.begin() + end;
        std::sort(start, stop, [](uint16_t left, uint16_t right) noexcept {
            const auto a = symbol_names[left];
            const auto b = symbol_names[right];
            const int order = a.empty() ? 0 : __builtin_memcmp(a.data(), b.data(), a.size());
            // The first enum value wins when two symbols have the same name.
            return order == 0 ? left < right : order < 0;
        });
        start = stop;
    }
    return index;
}();

struct LegacyAlias {
    loia::StrView name;
    SymId id;
};

//! Conversion table of old symbol names (1.3)
//! The mapping corresponds to fonts/mscore/glyphnames.json and must be in sync with it
constexpr auto legacy_aliases = [] {
    auto aliases = to_loia_array<LegacyAlias>({
        //{ "ornamentDownPrall",         SymId::ornamentPrecompMordentUpperPrefix },
        {"clef eight", SymId::CLEF8},
        //{ "clef one"                    SymId::},
        //{ "clef five"                   SymId::},
        {"whole rest", SymId::REST_WHOLE},                    // rests.0
        {"half rest", SymId::REST_HALF},                      // rests.1
        {"outside whole rest", SymId::REST_WHOLE_LEGER_LINE}, // rests.0o
        {"outside half rest", SymId::REST_HALF_LEGER_LINE},   // rests.1o
        {"rest M3", SymId::REST_MAXIMA},                      // rests.M3
        {"breve rest", SymId::REST_DOUBLE_WHOLE},             // rests.M1
        {"longa rest", SymId::REST_LONGA},                    // rests.M2
        {"quart rest", SymId::REST_QUARTER},                  // rests.2
        {"clas quart rest", SymId::REST_QUARTER_OLD},         // rests.2classical
        {"eight rest", SymId::REST8TH},                       // rests.3
        {"16' rest", SymId::REST16TH},                        // rests.4
        {"32' rest", SymId::REST32ND},                        // rests.5
        {"64' rest", SymId::REST64TH},                        // rests.6
        {"128' rest", SymId::REST128TH},                      // rests.7
        //{ "256' rest",                 SymId::rest256th },            // rests.8
        //{ "512' rest",                 SymId::rest512th },            // rests.9
        //{ "1024' rest",                SymId::rest1024th },           // rests.10

        {"sharp", SymId::ACCIDENTAL_SHARP},                                       // accidentals.sharp
        {"sharp arrow up", SymId::ACCIDENTAL_THREE_QUARTER_TONES_SHARP_ARROW_UP}, // accidentals.sharp.arrowup - typo in 1.3
        {"sharp arrow both", SymId::ACCIDENTAL_QUARTER_TONE_SHARP_ARROW_DOWN},    // accidentals.sharp.arrowdown
        //{ "sharp arrow both",          SymId::noSym },         // accidentals.sharp.arrowboth sharp with both arrows missing in SMuFL
        {"sharp slash", SymId::ACCIDENTAL_QUARTER_TONE_SHARP_STEIN},                    // accidentals.sharp.slashslash.stem
        {"sharp slash2", SymId::ACCIDENTAL_BUYUK_MUCENNEB_SHARP},                       // accidentals.sharp.slashslashslash.stemstem
        {"sharp slash3", SymId::ACCIDENTAL_KOMA_SHARP},                                 // accidentals.sharp.slashslashslash.stem
        {"sharp slash4", SymId::ACCIDENTAL_THREE_QUARTER_TONES_SHARP_STEIN},            // accidentals.sharp.slashslash.stemstemstem
        {"natural", SymId::ACCIDENTAL_NATURAL},                                         // accidentals.natural
        {"natural arrow up", SymId::ACCIDENTAL_QUARTER_TONE_SHARP_NATURAL_ARROW_UP},    // accidentals.natural.arrowup
        {"natural arrow down", SymId::ACCIDENTAL_QUARTER_TONE_FLAT_NATURAL_ARROW_DOWN}, // accidentals.natural.arrowdown
        //{ "natural arrow both",        SymId::noSym },         // accidentals.natural.arrowboth natural with both arrows missing in SMuFL
        {"flat", SymId::ACCIDENTAL_FLAT},                                           // accidentals.flat
        {"flat arrow up", SymId::ACCIDENTAL_QUARTER_TONE_FLAT_ARROW_UP},            // accidentals.flat.arrowup
        {"flat arrow both", SymId::ACCIDENTAL_THREE_QUARTER_TONES_FLAT_ARROW_DOWN}, // accidentals.flat.arrowdown  - typo in 1.3
        //{ "flat arrow both",           SymId::noSym },         // accidentals.flat.arrowboth flat with both arrows missing in SMuFL
        {"flat slash", SymId::ACCIDENTAL_BAKIYE_FLAT},                             // accidentals.flat.slash
        {"flat slash2", SymId::ACCIDENTAL_BUYUK_MUCENNEB_FLAT},                    // accidentals.flat.slashslash
        {"mirrored flat2", SymId::ACCIDENTAL_THREE_QUARTER_TONES_FLAT_ZIMMERMANN}, // accidentals.mirroredflat.flat
        {"mirrored flat",
         SymId::ACCIDENTAL_QUARTER_TONE_FLAT_STEIN}, // accidentals.mirroredflat more than one candidate in SMuFL: first occurring chosen
        //{ "mirrored flat slash",       SymId::noSym },                     // accidentals.mirroredflat.backslash - mirrored-slashed flat missing in SMuFL
        {"flat flat", SymId::ACCIDENTAL_DOUBLE_FLAT}, // accidentals.flatflat
        //{ "flat flat slash",           SymId::noSym },                     // slashes double flat missing in SMuFL
        {"sharp sharp", SymId::ACCIDENTAL_DOUBLE_SHARP},          // accidentals.doublesharp
        {"sori", SymId::ACCIDENTAL_SORI},                         // accidentals.sori
        {"koron", SymId::ACCIDENTAL_KORON},                       // accidentals.koron
        {"right parenthesis", SymId::NOTEHEAD_PARENTHESIS_RIGHT}, // accidentals.rightparen SMULF parenth. for noteheads used instead
        {"left parenthesis", SymId::NOTEHEAD_PARENTHESIS_LEFT},   // accidentals.leftparen

        {"arrowheads.open.01", SymId::ARROWHEAD_WHITE_RIGHT},  // arrowheads.open.01 similar, not identical in SMuFL
        {"arrowheads.open.0M1", SymId::ARROWHEAD_WHITE_LEFT},  // arrowheads.open.0M1
        {"arrowheads.open.11", SymId::ARROWHEAD_WHITE_UP},     // arrowheads.open.11
        {"arrowheads.open.1M1", SymId::ARROWHEAD_WHITE_DOWN},  // arrowheads.open.1M1
        {"arrowheads.close.01", SymId::ARROWHEAD_BLACK_RIGHT}, // arrowheads.close.01
        {"arrowheads.close.0M1", SymId::ARROWHEAD_BLACK_LEFT}, // arrowheads.close.0M1
        {"arrowheads.close.11", SymId::ARROWHEAD_BLACK_UP},    // arrowheads.close.11
        {"arrowheads.close.1M1", SymId::ARROWHEAD_BLACK_DOWN}, // arrowheads.close.1M1

        {"dot", SymId::AUGMENTATION_DOT},                                  // dots.dot
        {"longa up", SymId::NOTE_LONGA_UP},                                // noteheads.uM2
        {"longa down", SymId::NOTE_LONGA_DOWN},                            // noteheads.dM2
        {"brevis head", SymId::NOTEHEAD_DOUBLE_WHOLE},                     // noteheads.sM1
        {"brevis double head", SymId::NO_SYM},                             // noteheads.sM1double, stylistic alternate in SMuFL
        {"whole head", SymId::NOTEHEAD_WHOLE},                             // noteheads.s0
        {"half head", SymId::NOTEHEAD_HALF},                               // noteheads.s1
        {"quart head", SymId::NOTEHEAD_BLACK},                             // noteheads.s2
        {"whole diamond head", SymId::NOTEHEAD_DIAMOND_WHOLE},             // noteheads.s0diamond
        {"half diamond head", SymId::NOTEHEAD_DIAMOND_HALF},               // noteheads.s1diamond
        {"diamond head", SymId::NOTEHEAD_DIAMOND_BLACK},                   // noteheads.s2diamond
        {"whole triangle head", SymId::NOTEHEAD_TRIANGLE_DOWN_WHOLE},      // noteheads.s0triangle
        {"down half triangle head", SymId::NOTEHEAD_TRIANGLE_DOWN_HALF},   // noteheads.d1triangle
        {"up half triangle head", SymId::NOTEHEAD_TRIANGLE_DOWN_HALF},     // noteheads.u1triangle
        {"up quart triangle head", SymId::NOTEHEAD_TRIANGLE_DOWN_BLACK},   // noteheads.u2triangle
        {"down quart triangle head", SymId::NOTEHEAD_TRIANGLE_DOWN_BLACK}, // noteheads.d2triangle
        {"whole slash head", SymId::NOTEHEAD_SLASH_WHITE_WHOLE},           // noteheads.s0slash
        {"half slash head", SymId::NOTEHEAD_SLASH_WHITE_HALF},             // noteheads.s1slash
        {"quart slash head", SymId::NOTEHEAD_SLASH_HORIZONTAL_ENDS},       // noteheads.s2slash
        {"whole cross head", SymId::NOTEHEAD_X_WHOLE},                     // noteheads.s0cross
        {"half cross head", SymId::NOTEHEAD_X_HALF},                       // noteheads.s1cross
        {"cross head", SymId::NOTEHEAD_X_BLACK},                           // noteheads.s2cross
        {"x circle head", SymId::NOTEHEAD_CIRCLE_X},                       // noteheads.s2xcircle
        //{ "s0do head",                 SymId::noSym },         // noteheads.s0do Whole DO triangle up missing in SMuFL
        {"d1do head", SymId::NOTE_SHAPE_TRIANGLE_UP_WHITE}, // noteheads.d1do
        {"u1do head", SymId::NOTE_SHAPE_TRIANGLE_UP_WHITE}, // noteheads.u1do
        {"d2do head", SymId::NOTE_SHAPE_TRIANGLE_UP_BLACK}, // noteheads.d2do
        {"u2do head", SymId::NOTE_SHAPE_TRIANGLE_UP_BLACK}, // noteheads.u2do
        //{ "s0re head",                 SymId::noSym },         // noteheads.s0re Whole moon-shaped RE missing in SMuFL
        {"u1re head", SymId::NOTE_SHAPE_MOON_WHITE}, // noteheads.u1re
        {"d1re head", SymId::NOTE_SHAPE_MOON_WHITE}, // noteheads.d1re
        {"u2re head", SymId::NOTE_SHAPE_MOON_BLACK}, // noteheads.u2re
        {"d2re head", SymId::NOTE_SHAPE_MOON_BLACK}, // noteheads.d2re
        //{ "s0mi head",                 SymId::noSym },         // noteheads.s0mi Whole diamond-shaped MI missing in SMuFL
        {"s1mi head", SymId::NOTE_SHAPE_DIAMOND_WHITE}, // noteheads.s1mi
        {"s2mi head", SymId::NOTE_SHAPE_DIAMOND_BLACK}, // noteheads.s2mi
        //{ "u0fa head",                 SymId::noSym },         // noteheads.u0fa Whole triangle-left shaped (up) FA missing in SMuFL
        //{ "d0fa head",                 SymId::noSym },         // noteheads.d0fa Whole triangle-left shaped (dn) FA missing in SMuFL
        {"u1fa head", SymId::NOTEHEAD_TRIANGLE_UP_RIGHT_WHITE}, // noteheads.u1fa
        {"d1fa head", SymId::NOTE_SHAPE_TRIANGLE_RIGHT_WHITE},  // noteheads.d1fa
        {"u2fa head", SymId::NOTEHEAD_TRIANGLE_UP_RIGHT_BLACK}, // noteheads.u2fa
        {"d2fa head", SymId::NOTEHEAD_TRIANGLE_LEFT_BLACK},     // noteheads.d2fa
        //{ "s0la head",                 SymId::noSym },         // noteheads.s0la Whole rectangle shaped LA missing in SMuFL
        {"s1la head", SymId::NOTE_SHAPE_SQUARE_WHITE}, // noteheads.s1la
        {"s2la head", SymId::NOTE_SHAPE_SQUARE_BLACK}, // noteheads.s2la
        //{ "s0ti head",                 SymId::noSym },         // Whole rounded-triangle shaped TI missing in SMuFL
        {"u1ti head", SymId::NOTE_SHAPE_TRIANGLE_ROUND_WHITE}, // noteheads.u1ti
        {"d1ti head", SymId::NOTE_SHAPE_TRIANGLE_ROUND_WHITE}, // noteheads.d1ti
        {"u2ti head", SymId::NOTE_SHAPE_TRIANGLE_ROUND_BLACK}, // noteheads.u2ti
        {"d2ti head", SymId::NOTE_SHAPE_TRIANGLE_ROUND_BLACK}, // noteheads.d2ti
        //{ "s0sol head",                SymId::noSym },         // noteheads.s0sol Whole rounded shaped SOL missing in SMuFL
        {"s1sol head", SymId::NOTE_SHAPE_ROUND_WHITE}, // noteheads.s1sol
        {"s2sol head", SymId::NOTE_SHAPE_ROUND_BLACK}, // noteheads.s2sol

        {"ufermata", SymId::FERMATA_ABOVE},                     // scripts.ufermata
        {"dfermata", SymId::FERMATA_BELOW},                     // scripts.dfermata
        {"snappizzicato", SymId::PLUCKED_SNAP_PIZZICATO_ABOVE}, // scripts.snappizzicato
        {"ushortfermata", SymId::FERMATA_SHORT_ABOVE},          // scripts.ushortfermata
        {"dshortfermata", SymId::FERMATA_SHORT_BELOW},          // scripts.dshortfermata
        {"ulongfermata", SymId::FERMATA_LONG_ABOVE},            // scripts.ulongfermata
        {"dlongfermata", SymId::FERMATA_LONG_BELOW},            // scripts.dlongfermata
        {"uverylongfermata", SymId::FERMATA_VERY_LONG_ABOVE},   // scripts.uverylongfermata
        {"dverylongfermata", SymId::FERMATA_VERY_LONG_BELOW},   // scripts.dverylongfermata
        {"thumb", SymId::STRINGS_THUMB_POSITION},               // scripts.thumb
        {"sforza to accent", SymId::ARTIC_ACCENT_ABOVE},        // scripts.sforzato
        //{ "espressivo",                SymId::noSym },         // scripts.espr <> 'espressivo' removed and not present in SMuFL
        {"staccato", SymId::ARTIC_STACCATO_ABOVE},                          // scripts.staccato
        {"ustaccatissimo", SymId::ARTIC_STACCATISSIMO_ABOVE},               // scripts.ustaccatissimo
        {"dstaccatissimo", SymId::ARTIC_STACCATISSIMO_BELOW},               // scripts.dstaccatissimo
        {"tenuto", SymId::ARTIC_TENUTO_ABOVE},                              // scripts.tenuto
        {"uportato", SymId::ARTIC_TENUTO_STACCATO_ABOVE},                   // scripts.uportato
        {"dportato", SymId::ARTIC_TENUTO_STACCATO_BELOW},                   // scripts.dportato
        {"umarcato", SymId::ARTIC_MARCATO_ABOVE},                           // scripts.umarcato
        {"dmarcato", SymId::ARTIC_MARCATO_BELOW},                           // scripts.dmarcato
        {"fadein", SymId::GUITAR_FADE_IN},                                  // scripts.fadein
        {"fadeout", SymId::GUITAR_FADE_OUT},                                // scripts.fadeout
        {"volumeswell", SymId::GUITAR_VOLUME_SWELL},                        // scripts.volumeswell
        {"wigglesawtooth", SymId::WIGGLE_SAWTOOTH},                         // scripts.wiggleSawtooth
        {"wigglesawtoothwide", SymId::WIGGLE_SAWTOOTH_WIDE},                // scripts.wiggleSawtoothWide
        {"wigglevibratolargefaster", SymId::WIGGLE_VIBRATO_LARGE_FASTER},   // scripts.wiggleVibratoLargeFaster
        {"wigglevibratolargeslowest", SymId::WIGGLE_VIBRATO_LARGE_SLOWEST}, // scripts.wiggleVibratoLargeSlowest
        {"ouvert", SymId::BRASS_MUTE_OPEN},                                 // scripts.open
        {"halfopen", SymId::BRASS_MUTE_HALF_CLOSED},                        // scripts.halfopen CHECK!!! pre 2.0 only
        {"plus stop", SymId::BRASS_MUTE_CLOSED},                            // scripts.stopped
        {"up bow", SymId::STRINGS_UP_BOW},                                  // scripts.upbow
        {"down bow", SymId::STRINGS_DOWN_BOW},                              // scripts.downbow
        {"reverse turn", SymId::ORNAMENT_TURN_INVERTED},                    // scripts.reverseturn
        {"turn", SymId::ORNAMENT_TURN},                                     // scripts.turn
        {"vertical turn", SymId::ORNAMENT_TURN_UP},                         // scripts.verticalturn
        {"reverse vertical turn", SymId::ORNAMENT_TURN_UP_S},               // scripts.reverseverticalturn
        {"trill", SymId::ORNAMENT_TRILL},                                   // scripts.trill
        {"upedal heel", SymId::KEYBOARD_PEDAL_HEEL1},                       // scripts.upedalheel
        {"dpedalheel", SymId::KEYBOARD_PEDAL_HEEL2},                        // scripts.dpedalheel
        {"upedal toe", SymId::KEYBOARD_PEDAL_TOE1},                         // scripts.upedaltoe
        {"dpedal toe", SymId::KEYBOARD_PEDAL_TOE2},                         // scripts.dpedaltoe
        {"flageolet", SymId::STRINGS_HARMONIC},                             // scripts.flageolet

        {"segno", SymId::SEGNO},                // scripts.segno
        {"varsegno", SymId::SEGNO_SERPENT1},    // not identical to SMuFL, but very similar
        {"coda", SymId::CODA},                  // scripts.coda
        {"varied coda", SymId::CODA_SQUARE},    // scripts.varcoda
        {"rcomma", SymId::BREATH_MARK_SALZEDO}, // scripts.rcomma
        //{ "lcomma",                    SymId::noSym },         // reversed breath missing in SMuFL
        //{ "rvarcomma",                 SymId::noSym },         // straight breath missing in SMuFL
        //{ "lvarcomma",                 SymId::noSym },         // reversed straight breath missing in SMuFL
        {"arpeggio", SymId::WIGGLE_ARPEGGIATO_UP},                    // scripts.arpeggio
        {"trillelement", SymId::WIGGLE_TRILL},                        // scripts.trill_element
        {"arpeggio arrow down", SymId::WIGGLE_ARPEGGIATO_DOWN_ARROW}, // scripts.arpeggio.arrow.M1
        {"arpeggio arrow up", SymId::WIGGLE_ARPEGGIATO_UP_ARROW},     // scripts.arpeggio.arrow.1
        {"trill element", SymId::WIGGLE_TRILL_FASTEST},               // scripts.trilelement
        {"prall", SymId::ORNAMENT_SHORT_TRILL},                       // scripts.prall
        {"mordent", SymId::ORNAMENT_MORDENT},                         // scripts.mordent
        {"prall prall", SymId::ORNAMENT_TREMBLEMENT},                 // scripts.prallprall

        {"prall mordent", SymId::ORNAMENT_PRALL_MORDENT}, // scripts.prallmordent
        {"up prall", SymId::ORNAMENT_UP_PRALL},           // scripts.upprall
        {"up mordent", SymId::ORNAMENT_UP_MORDENT},       // scripts.upmordent
        {"prall down", SymId::ORNAMENT_PRALL_DOWN},       // scripts.pralldown
        //{ "down prall",                SymId::ornamentDownPrall },        // scripts.downprall
        {"down mordent", SymId::ORNAMENT_DOWN_MORDENT}, // scripts.downmordent
        {"prall up", SymId::ORNAMENT_PRALL_UP},         // scripts.prallup
        {"line prall", SymId::ORNAMENT_LINE_PRALL},     // scripts.lineprall

        {"schleifer", SymId::ORNAMENT_PRECOMP_SLIDE}, // scripts.schleifer
        {"caesura straight", SymId::CAESURA},         // scripts.caesura.straight
        {"caesura curved", SymId::CAESURA_CURVED},    // scripts.caesura.curved

        {"eight flag", SymId::FLAG8TH_UP},         // flags.u3
        {"sixteenth flag", SymId::FLAG16TH_UP},    // flags.u4
        {"thirtysecond flag", SymId::FLAG32ND_UP}, // flags.u5
        {"sixtyfour flag", SymId::FLAG64TH_UP},    // flags.u6
        {"128flag", SymId::FLAG128TH_UP},          // flags.u7
        //{ "256flag",                   SymId::flag256thUp },              // flags.u8
        //{ "512flag",                   SymId::flag512thUp },              // flags.u9
        //{ "1024flag",                  SymId::flag1024thUp },             // flags.u10
        {"deight flag", SymId::FLAG8TH_DOWN},               // flags.d3
        {"grace dash", SymId::GRACE_NOTE_SLASH_STEM_UP},    // flags.ugrace
        {"dgrace dash", SymId::GRACE_NOTE_SLASH_STEM_DOWN}, // flags.dgrace
        {"dsixteenth flag", SymId::FLAG16TH_DOWN},          // flags.d4
        {"dthirtysecond flag", SymId::FLAG32ND_DOWN},       // flags.d5
        {"dsixtyfourth flag", SymId::FLAG16TH_DOWN},        // flags.d6
        {"d128flag", SymId::FLAG128TH_DOWN},                // flags.d7
        //{ "d256flag",                  SymId::flag256thDown },            // flags.d8
        //{ "d512flag",                  SymId::flag512thDown },            // flags.d9
        //{ "d1024flag",                 SymId::flag1024thDown },           // flags.d10

        {"alto clef", SymId::C_CLEF},                                 // clefs.C
        {"calto clef", SymId::C_CLEF_CHANGE},                         // clefs.C_change
        {"bass clef", SymId::F_CLEF},                                 // clefs.F
        {"cbass clef", SymId::F_CLEF_CHANGE},                         // clefs.F_change
        {"trebleclef", SymId::G_CLEF},                                // clefs.G
        {"ctrebleclef", SymId::G_CLEF_CHANGE},                        // clefs.G_change
        {"percussion clef", SymId::UNPITCHED_PERCUSSION_CLEF1},       // clefs.percussion
        {"cpercussion clef", SymId::UNPITCHED_PERCUSSION_CLEF1},      // clefs.percussion_change stylistic alternate in SMuFL
        {"tab clef", SymId::SIX_STRING_TAB_CLEF},                     // clefs.tab
        {"ctab clef", SymId::SIX_STRING_TAB_CLEF},                    // clefs.tab_change  stylistic alternate in SMuFL
        {"four four meter", SymId::TIME_SIG_COMMON},                  // timesig.C44
        {"allabreve", SymId::TIME_SIG_CUT_COMMON},                    // timesig.C22
        {"pedalasterisk", SymId::KEYBOARD_PEDAL_UP},                  // pedal.*
        {"pedaldash", SymId::KEYBOARD_PEDAL_HYPHEN},                  // pedal.M
        {"pedaldot", SymId::KEYBOARD_PEDAL_DOT},                      // pedal..
        {"pedalP", SymId::KEYBOARD_PEDAL_P},                          // pedal.P
        {"pedald", SymId::KEYBOARD_PEDAL_D},                          // pedal.d
        {"pedale", SymId::KEYBOARD_PEDAL_E},                          // pedal.e
        {"pedal ped", SymId::KEYBOARD_PEDAL_PED},                     // pedal.Ped
        {"bracket tips up", SymId::BRACKET_TOP},                      // brackettips.uright
        {"bracket tips down", SymId::BRACKET_BOTTOM},                 // brackettips.dright
        {"bracket tips left up", SymId::REVERSED_BRACKET_TOP},        // brackettips.uleft
        {"bracket tips left down", SymId::REVERSED_BRACKET_BOTTOM},   // brackettips.dleft
        {"acc dot", SymId::ACCDN_COMB_DOT},                           // accordion.accDot
        {"acc freebase", SymId::ACCDN_COMB_L_H2_RANKS_EMPTY},         // accordion.accFreebase
        {"acc stdbase", SymId::ACCDN_COMB_R_H4_RANKS_EMPTY},          // accordion.accStdbase
        {"acc bayanbase", SymId::ACCDN_COMB_L_H3_RANKS_EMPTY_SQUARE}, // accordion.accBayanbase
        //{ "acc old ee",                 SymId::noSym },                   // accordion.accOldEE   missing in SMuFL
        {"acc discant", SymId::ACCDN_COMB_R_H3_RANKS_EMPTY}, // accordion.accDiscant
        //{ "push",                       SymId::???? },                    // accordion.push
        //{ "pull",                       SymId::???? },                    // accordion.pull
        //{ "space",                      SymId::noSym },                   // space                punctuation missing in SMuFL?
        //{ "plus",                       SymId::noSym },                   // plus                   "
        //{ "comma",                      SymId::noSym },                   // comma                   "
        //{ "hyphen",                     SymId::noSym },                   // hyphen                  "
        //{ "period",                     SymId::noSym },                   // period                  "
        {"zero", SymId::TIME_SIG0},                               // zero
        {"one", SymId::TIME_SIG1},                                // one
        {"two", SymId::TIME_SIG2},                                // two
        {"three", SymId::TIME_SIG3},                              // three
        {"four", SymId::TIME_SIG4},                               // four
        {"five", SymId::TIME_SIG5},                               // five
        {"six", SymId::TIME_SIG6},                                // six
        {"seven", SymId::TIME_SIG7},                              // seven
        {"eight", SymId::TIME_SIG8},                              // eight
        {"nine", SymId::TIME_SIG9},                               // nine
        {"f", SymId::DYNAMIC_FORTE},                              // f
        {"m", SymId::DYNAMIC_MEZZO},                              // m
        {"p", SymId::DYNAMIC_PIANO},                              // p
        {"r", SymId::DYNAMIC_RINFORZANDO},                        // r
        {"s", SymId::DYNAMIC_SFORZANDO},                          // s
        {"z", SymId::DYNAMIC_Z},                                  // z
        {"longa up alt", SymId::NOTE_LONGA_SQUARE_UP},            // noteheads.uM2alt
        {"longa down alt", SymId::NOTE_LONGA_SQUARE_DOWN},        // noteheads.dM2alt
        {"brevis head alt", SymId::NOTEHEAD_DOUBLE_WHOLE_SQUARE}, // noteheads.sM1alt
        {"time sig C dot", SymId::MENSURAL_PROLATION5},           // timesig.Cdot
        {"time sig O", SymId::MENSURAL_PROLATION2},               // timesig.O
        {"time sig O cut", SymId::MENSURAL_PROLATION3},           // timesig.Ocut
        {"time sig O dot", SymId::MENSURAL_PROLATION1},           // timesig.Odot
        {"clefs.tab2", SymId::SIX_STRING_TAB_CLEF_SERIF},         // clefs.tab2  -- pre 2.0 only
    });
    std::sort(aliases.begin(), aliases.end(),
              [](const LegacyAlias &left, const LegacyAlias &right) noexcept { return compare_names(left.name, right.name) < 0; });
    return aliases;
}();
} // namespace

loia::StrView SymNames::name_for_sym_id(SymId id) {
    const auto idx = static_cast<loia::usize>(id);
    if (idx >= symbol_names.size()) {
        throw std::out_of_range("SymId out of range");
    }
    return symbol_names[idx];
}

SymId SymNames::sym_id_by_name(loia::StrView name, SymId def) {
    const auto it = std::lower_bound(canonical_index.begin(), canonical_index.end(), name,
                                     [](uint16_t id, loia::StrView key) noexcept { return compare_names(symbol_names[id], key) < 0; });
    return it != canonical_index.end() && symbol_names[*it] == name ? static_cast<SymId>(*it) : def;
}

SymId SymNames::sym_id_by_name(const String &name, SymId def) { return sym_id_by_name(name.view(), def); }

SymId SymNames::sym_id_by_old_name(loia::StrView old_name) {
    const auto it =
        std::lower_bound(legacy_aliases.begin(), legacy_aliases.end(), old_name,
                         [](const LegacyAlias &alias, loia::StrView key) noexcept { return compare_names(alias.name, key) < 0; });
    return it != legacy_aliases.end() && it->name == old_name ? it->id : SymId::NO_SYM;
}
