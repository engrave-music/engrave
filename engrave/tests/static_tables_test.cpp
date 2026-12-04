// SPDX-License-Identifier: GPL-3.0-only
#include <stdexcept>

#include <gtest/gtest.h>
#include <loia/str_view.h>
#include <loia/string.h>

#include "engraving/automation/dynamicvalues.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"
#include "global/types/text_ops.h"
#include "global/types/translatablestring.h"

using namespace mu::engraving;
using loia::String;
using muse::TranslatableString;

TEST(TranslatableString, FormatsIntegersStringsAndNestedArguments) {
    const TranslatableString verse("test", "Verse %1");
    const auto third_verse = verse.arg(3);
    EXPECT_EQ(third_verse.translated(), String("Verse 3"));
    EXPECT_EQ(verse.translated(), String("Verse %1"));
    EXPECT_EQ(TranslatableString::untranslatable("%1 section").arg(String("Brass")).translated(), String("Brass section"));

    const TranslatableString locator("test", "%2: %1", "rehearsal mark", 2);
    const auto location = locator.arg(third_verse, String("Rehearsal"));
    EXPECT_EQ(location.translated(), String("Rehearsal: Verse 3"));
    EXPECT_EQ(location.translated(4), String("Rehearsal: Verse 3"));
    EXPECT_TRUE(location.is_translatable());
    EXPECT_STREQ(location.disambiguation, "rehearsal mark");
    EXPECT_EQ(location.default_n, 2);
    EXPECT_EQ(locator.arg(String("Verse 3")).arg(String("Rehearsal")), location);
    EXPECT_NE(locator.arg(verse.arg(4), String("Rehearsal")), location);
}

TEST(TranslatableString, PreservesEmptyKeysAndLiteralArgumentText) {
    EXPECT_TRUE(TranslatableString().arg(3).is_empty());

    const TranslatableString label("test", "%1");
    const auto blank = label.arg(String());
    EXPECT_FALSE(blank.is_empty());
    EXPECT_TRUE(blank.translated().empty());

    const String literal(loia::StrView("A\0B", 3));
    const auto formatted = label.arg(literal);
    EXPECT_EQ(formatted.translated(), literal);
    EXPECT_NE(formatted, TranslatableString("test", literal));
}

TEST(StaticTables, ElementTags) {
    EXPECT_TRUE(TConv::to_xml(ElementType::BAR_LINE) == "BarLine");
    EXPECT_TRUE(TConv::to_xml(ElementType::HOOK) == "Hook");
    EXPECT_TRUE(TConv::to_xml(ElementType::DUMMY) == "Dummy");
    EXPECT_EQ(TConv::from_xml("BarLine", ElementType::INVALID), ElementType::BAR_LINE);
    EXPECT_EQ(TConv::from_xml("barline", ElementType::NOTE, true), ElementType::NOTE);
#ifdef NDEBUG
    EXPECT_TRUE(TConv::to_xml(static_cast<ElementType>(255)).empty());
#endif
}

TEST(StaticTables, NoteHeadsAndClefsKeepNumericAliases) {
    EXPECT_TRUE(TConv::to_xml(NoteHeadGroup::HEAD_CROSS) == "cross");
    EXPECT_EQ(TConv::from_xml("cross", NoteHeadGroup::HEAD_NORMAL), NoteHeadGroup::HEAD_CROSS);
    EXPECT_EQ(TConv::from_xml("1", NoteHeadGroup::HEAD_NORMAL), NoteHeadGroup::HEAD_CROSS);
    EXPECT_EQ(TConv::from_xml("CROSS", NoteHeadGroup::HEAD_PLUS), NoteHeadGroup::HEAD_PLUS);

    EXPECT_TRUE(TConv::to_xml(ClefType::G15_MB) == "G15mb");
    EXPECT_EQ(TConv::from_xml("G15mb", ClefType::INVALID), ClefType::G15_MB);
    EXPECT_EQ(TConv::from_xml("1", ClefType::INVALID), ClefType::G15_MB);
    EXPECT_EQ(TConv::from_xml("unknown", ClefType::F), ClefType::F);
}

TEST(StaticTables, TextStyleNamesKeepLegacyAliases) {
    EXPECT_TRUE(TConv::to_xml(TextStyleType::LYRICIST) == "poet");
    EXPECT_EQ(TConv::from_xml("poet", TextStyleType::DEFAULT), TextStyleType::LYRICIST);
    EXPECT_EQ(TConv::from_xml("Lyricist", TextStyleType::DEFAULT), TextStyleType::LYRICIST);
    EXPECT_EQ(TConv::from_xml("Technique", TextStyleType::DEFAULT), TextStyleType::EXPRESSION);
    EXPECT_EQ(TConv::from_xml("12", TextStyleType::DEFAULT), TextStyleType::DYNAMICS);
#ifdef NDEBUG
    EXPECT_EQ(TConv::from_xml("unknown", TextStyleType::TITLE), TextStyleType::TITLE);
#endif
}

TEST(StaticTables, TremoloTagsAndLegacyTextPlacement) {
    EXPECT_TRUE(TConv::to_xml(TremoloType::R16) == "r16");
    EXPECT_EQ(TConv::from_xml("r16", TremoloType::INVALID_TREMOLO), TremoloType::R16);
    EXPECT_EQ(TConv::from_xml("buzzroll", TremoloType::INVALID_TREMOLO), TremoloType::BUZZ_ROLL);

    EXPECT_TRUE(TConv::to_xml(TextPlace::BELOW) == "below");
    EXPECT_EQ(TConv::from_xml("2", TextPlace::AUTO), TextPlace::BELOW);
#ifdef NDEBUG
    EXPECT_EQ(TConv::from_xml("unknown", TextPlace::ABOVE), TextPlace::ABOVE);
#endif
}

TEST(StaticTables, EmbellishmentOrdinalsAndNoteSequences) {
    constexpr auto double_grace = static_cast<EmbellishmentType>(9);
    EXPECT_EQ(TConv::to_xml(double_grace), String("9"));
    EXPECT_EQ(TConv::from_xml("9", static_cast<EmbellishmentType>(0)), double_grace);
    EXPECT_EQ(TConv::from_xml("unknown", double_grace), double_grace);
    auto notes = TConv::embellishment_notes(double_grace);
    ASSERT_EQ(notes.size(), 2u);
    EXPECT_EQ(notes[0], String("D"));
    EXPECT_EQ(notes[1], String("LG"));
    EXPECT_EQ(TConv::embellishments_count(), 214u);
    EXPECT_THROW(TConv::embellishment_notes(static_cast<EmbellishmentType>(255)), std::out_of_range);
}

TEST(StaticTables, SymbolLookupsAndFallbacks) {
    EXPECT_TRUE(SymNames::name_for_sym_id(SymId::ACCIDENTAL_SHARP) == "accidentalSharp");
    EXPECT_EQ(SymNames::sym_id_by_name(loia::StrView("accidentalSharp")), SymId::ACCIDENTAL_SHARP);
    EXPECT_EQ(SymNames::sym_id_by_name(String("accidentalSharp")), SymId::ACCIDENTAL_SHARP);
    EXPECT_EQ(SymNames::sym_id_by_name(String("accidentalSh\u00e4rp"), SymId::SPACE), SymId::SPACE);
    EXPECT_EQ(SymNames::sym_id_by_name(loia::StrView("AccidentalSharp"), SymId::SPACE), SymId::SPACE);
    EXPECT_EQ(SymNames::sym_id_by_name(loia::StrView("accidentalSharpX", 15)), SymId::ACCIDENTAL_SHARP);
    EXPECT_EQ(SymNames::sym_id_by_old_name("outside whole rest"), SymId::REST_WHOLE_LEGER_LINE);
    EXPECT_EQ(SymNames::sym_id_by_old_name("Outside whole rest"), SymId::NO_SYM);
    EXPECT_EQ(SymNames::sym_id_by_old_name("clefs.tab2"), SymId::SIX_STRING_TAB_CLEF_SERIF);

    constexpr auto bad_id = static_cast<SymId>(-1);
    EXPECT_THROW(SymNames::name_for_sym_id(bad_id), std::out_of_range);
    EXPECT_TRUE(SymNames::name_for_sym_id(SymId::LAST_SYM).empty());
}

TEST(StaticTables, DynamicTagsAndSymbols) {
    EXPECT_TRUE(TConv::to_xml(DynamicType::SFPP) == "sfpp");
    EXPECT_TRUE(TConv::to_xml(DynamicType::OTHER) == "other-dynamics");
    EXPECT_EQ(TConv::from_xml("mf", DynamicType::OTHER), DynamicType::MF);
    EXPECT_EQ(TConv::sym_id(DynamicType::P), SymId::DYNAMIC_PIANO);
    EXPECT_EQ(TConv::sym_id(DynamicType::PF), SymId::NO_SYM);
    EXPECT_EQ(TConv::dynamic_type(SymId::DYNAMIC_NIENTE), DynamicType::N);
    EXPECT_TRUE(TConv::dynamic_valid("sfz"));
    EXPECT_FALSE(TConv::dynamic_valid("SFZ"));
}

TEST(StaticTables, ChordLinesAndArticulationText) {
    EXPECT_TRUE(TConv::to_xml(ChordLineType::NOTYPE) == "0");
    EXPECT_TRUE(TConv::to_xml(ChordLineType::SCOOP) == "4");
    EXPECT_EQ(TConv::from_xml("2", ChordLineType::NOTYPE), ChordLineType::DOIT);
    EXPECT_EQ(TConv::from_xml("5", ChordLineType::FALL), ChordLineType::FALL);

    EXPECT_TRUE(TConv::to_xml(ArticulationTextType::PL) == "PL");
    EXPECT_EQ(TConv::text(ArticulationTextType::PL), String("Pl"));
    EXPECT_EQ(TConv::text(ArticulationTextType::VIB), String("vib."));
    EXPECT_EQ(TConv::from_xml("TD", ArticulationTextType::NO_TEXT), ArticulationTextType::TD);
    EXPECT_EQ(TConv::from_xml("td", ArticulationTextType::SLAP), ArticulationTextType::SLAP);
    EXPECT_TRUE(TConv::to_xml(ArticulationTextType::NO_TEXT).empty());
    EXPECT_TRUE(TConv::text(ArticulationTextType::NO_TEXT).empty());
}

TEST(StaticTables, LabelsThatReachScoreOutput) {
    EXPECT_TRUE(TConv::to_xml(PlayingTechniqueType::SUL_PONTICELLO) == "sul_ponticello");
    EXPECT_EQ(TConv::from_xml("sul_ponticello", PlayingTechniqueType::UNDEFINED), PlayingTechniqueType::SUL_PONTICELLO);
    const auto technique = TConv::user_name(PlayingTechniqueType::SUL_PONTICELLO);
    EXPECT_EQ(technique.str, String("Sul ponticello"));
    EXPECT_STREQ(technique.context, "engraving/playtechtype");
    EXPECT_EQ(technique.translated(), String("Sul ponticello"));
    EXPECT_EQ(TConv::user_name(PlayingTechniqueType::DETACHE).translated(), String("D\u00e9tach\u00e9"));
    const auto undefined = TConv::user_name(PlayingTechniqueType::UNDEFINED);
    EXPECT_EQ(undefined.context, nullptr);
    EXPECT_EQ(undefined.translated(), String("Undefined"));

    EXPECT_TRUE(TConv::to_xml(RepeatPlayCountPreset::PLAY_N_TIMES) == "playntimes");
    EXPECT_EQ(TConv::from_xml("nx", RepeatPlayCountPreset::X_N), RepeatPlayCountPreset::N_X);
    EXPECT_EQ(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::X_N), 3), String("x3"));
    EXPECT_EQ(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::N_X), 3), String("3x"));
    EXPECT_EQ(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::PLAY_N_TIMES), 3), String("Play 3 times"));
    EXPECT_EQ(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::N_REPEATS), 3), String("3 repeats"));

    EXPECT_EQ(TConv::user_name(static_cast<DrumNum>(38)), String("Acoustic Snare"));
    EXPECT_EQ(TConv::user_name(static_cast<DrumNum>(73)), String("Short G\u00fciro"));
    EXPECT_EQ(TConv::user_name(static_cast<DrumNum>(102)), String("Cowbell High"));
#ifdef NDEBUG
    EXPECT_TRUE(TConv::user_name(static_cast<DrumNum>(88)).empty());
    EXPECT_TRUE(TConv::user_name(static_cast<PlayingTechniqueType>(100)).is_empty());
    EXPECT_TRUE(TConv::translated_user_name(static_cast<RepeatPlayCountPreset>(100)).empty());
#endif
}

TEST(StaticTables, ExplicitAccidentalPitchNames) {
    const auto name = [](int tpc, bool full) { return tpc2name(tpc, NoteSpellingType::STANDARD, NoteCaseType::AUTO, true, full); };
    EXPECT_EQ(name(Tpc::TPC_F_BBB, false), String("F triple \u266d"));
    EXPECT_EQ(name(Tpc::TPC_E_BB, false), String("E double \u266d"));
    EXPECT_EQ(name(Tpc::TPC_B_B, false), String("B \u266d"));
    EXPECT_EQ(name(Tpc::TPC_C, false), String("C "));
    EXPECT_EQ(name(Tpc::TPC_F_S, false), String("F \u266f"));
    EXPECT_EQ(name(Tpc::TPC_C_SS, false), String("C double \u266f"));
    EXPECT_EQ(name(Tpc::TPC_G_SSS, false), String("G triple \u266f"));

    EXPECT_EQ(name(Tpc::TPC_F_BBB, true), String("F triple flat"));
    EXPECT_EQ(name(Tpc::TPC_E_BB, true), String("E double flat"));
    EXPECT_EQ(name(Tpc::TPC_B_B, true), String("B flat"));
    EXPECT_EQ(name(Tpc::TPC_F_S, true), String("F sharp"));
    EXPECT_EQ(name(Tpc::TPC_C_SS, true), String("C double sharp"));
    EXPECT_EQ(name(Tpc::TPC_G_SSS, true), String("G triple sharp"));

    EXPECT_EQ(tpc_user_name(Tpc::TPC_B_B, 70, true), String("B \u266d4"));
    EXPECT_EQ(tpc_user_name(Tpc::TPC_B_B, 70), String("B\u266d4"));
}

TEST(StaticTables, NormalizedDynamics) {
    EXPECT_EQ(ordinary_dynamic_value(DynamicType::N).value().raw(), 0.000);
    EXPECT_EQ(ordinary_dynamic_value(DynamicType::PPPPPP).value().raw(), 0.175);
    EXPECT_EQ(ordinary_dynamic_value(DynamicType::MF).value().raw(), 0.525);
    EXPECT_EQ(ordinary_dynamic_value(DynamicType::FFFFFF).value().raw(), 0.825);
    EXPECT_FALSE(ordinary_dynamic_value(DynamicType::OTHER));
    EXPECT_FALSE(ordinary_dynamic_value(DynamicType::FP));

    EXPECT_EQ(single_note_dynamic_value(DynamicType::RFZ).value().raw(), 0.575);
    EXPECT_EQ(single_note_dynamic_value(DynamicType::SFF).value().raw(), 0.625);
    EXPECT_EQ(single_note_dynamic_value(DynamicType::SFFFZ).value().raw(), 0.675);
    EXPECT_FALSE(single_note_dynamic_value(DynamicType::FZ));

    const auto fp = compound_dynamic_value(DynamicType::FP).value();
    EXPECT_EQ(fp.first.raw(), 0.575);
    EXPECT_EQ(fp.second.raw(), 0.425);
    const auto pf = compound_dynamic_value(DynamicType::PF).value();
    EXPECT_EQ(pf.first.raw(), 0.425);
    EXPECT_EQ(pf.second.raw(), 0.575);
    const auto sfpp = compound_dynamic_value(DynamicType::SFPP).value();
    EXPECT_EQ(sfpp.first.raw(), 0.575);
    EXPECT_EQ(sfpp.second.raw(), 0.375);
    EXPECT_FALSE(compound_dynamic_value(DynamicType::SFZ));
}
