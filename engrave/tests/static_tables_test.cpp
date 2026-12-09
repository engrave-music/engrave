// SPDX-License-Identifier: GPL-3.0-only
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/utility.h>

#include "engraving/automation/dynamicvalues.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"
#include "global/types/text_ops.h"

using namespace mu::engraving;
using loia::String;

TEST("StaticTables/LegacyAliasesAndCaseSensitivity") {
    CHECK(TConv::from_xml("barline", ElementType::NOTE, true) == ElementType::NOTE);
    CHECK(TConv::from_xml("1", NoteHeadGroup::HEAD_NORMAL) == NoteHeadGroup::HEAD_CROSS);
    CHECK(TConv::from_xml("CROSS", NoteHeadGroup::HEAD_PLUS) == NoteHeadGroup::HEAD_PLUS);
    CHECK(TConv::from_xml("1", ClefType::INVALID) == ClefType::G15_MB);
    CHECK(TConv::from_xml("unknown", ClefType::F) == ClefType::F);

    CHECK(TConv::from_xml("poet", TextStyleType::DEFAULT) == TextStyleType::LYRICIST);
    CHECK(TConv::from_xml("Lyricist", TextStyleType::DEFAULT) == TextStyleType::LYRICIST);
    CHECK(TConv::from_xml("Technique", TextStyleType::DEFAULT) == TextStyleType::EXPRESSION);
    CHECK(TConv::from_xml("12", TextStyleType::DEFAULT) == TextStyleType::DYNAMICS);
    CHECK(TConv::from_xml("2", TextPlace::AUTO) == TextPlace::BELOW);

    CHECK(TConv::from_xml("2", ChordLineType::NOTYPE) == ChordLineType::DOIT);
    CHECK(TConv::from_xml("5", ChordLineType::FALL) == ChordLineType::FALL);
    CHECK(TConv::from_xml("TD", ArticulationTextType::NO_TEXT) == ArticulationTextType::TD);
    CHECK(TConv::from_xml("td", ArticulationTextType::SLAP) == ArticulationTextType::SLAP);
    CHECK(TConv::to_xml(ArticulationTextType::NO_TEXT).empty());
    CHECK(TConv::text(ArticulationTextType::NO_TEXT).empty());

    CHECK(TConv::sym_id(DynamicType::PF) == SymId::NO_SYM);
    CHECK(TConv::dynamic_type(SymId::DYNAMIC_NIENTE) == DynamicType::N);
    CHECK(TConv::dynamic_valid("sfz"));
    CHECK(!TConv::dynamic_valid("SFZ"));
#ifdef NDEBUG
    CHECK(TConv::to_xml(static_cast<ElementType>(255)).empty());
    CHECK(TConv::from_xml("unknown", TextStyleType::TITLE) == TextStyleType::TITLE);
    CHECK(TConv::from_xml("unknown", TextPlace::ABOVE) == TextPlace::ABOVE);
#endif
}

TEST("StaticTables/EmbellishmentOrdinalsAndNoteSequences") {
    constexpr auto double_grace = static_cast<EmbellishmentType>(9);
    CHECK(TConv::to_xml(double_grace) == String("9"));
    CHECK(TConv::from_xml("9", static_cast<EmbellishmentType>(0)) == double_grace);
    CHECK(TConv::from_xml("unknown", double_grace) == double_grace);
    auto notes = TConv::embellishment_notes(double_grace);
    REQUIRE(notes.size() == 2u);
    CHECK(notes[0] == String("D"));
    CHECK(notes[1] == String("LG"));
    CHECK(TConv::embellishments_count() == 214u);
    CHECK_DEATH(loia::ignore = TConv::embellishment_notes(static_cast<EmbellishmentType>(255)), "EmbellishmentType out of range");
}

TEST("StaticTables/SymbolLookupsAndFallbacks") {
    CHECK(SymNames::sym_id_by_name(loia::StrView("accidentalSharp")) == SymId::ACCIDENTAL_SHARP);
    CHECK(SymNames::sym_id_by_name(String("accidentalSh\u00e4rp"), SymId::SPACE) == SymId::SPACE);
    CHECK(SymNames::sym_id_by_name(loia::StrView("AccidentalSharp"), SymId::SPACE) == SymId::SPACE);
    CHECK(SymNames::sym_id_by_name(loia::StrView("accidentalSharpX", 15)) == SymId::ACCIDENTAL_SHARP);
    CHECK(SymNames::sym_id_by_old_name("outside whole rest") == SymId::REST_WHOLE_LEGER_LINE);
    CHECK(SymNames::sym_id_by_old_name("Outside whole rest") == SymId::NO_SYM);
    CHECK(SymNames::sym_id_by_old_name("clefs.tab2") == SymId::SIX_STRING_TAB_CLEF_SERIF);

    constexpr auto bad_id = static_cast<SymId>(-1);
    CHECK_DEATH(loia::ignore = SymNames::name_for_sym_id(bad_id), "SymId out of range");
    CHECK(SymNames::name_for_sym_id(SymId::LAST_SYM).empty());
}

TEST("StaticTables/LabelsThatReachScoreOutput") {
    CHECK(TConv::user_name(PlayingTechniqueType::DETACHE) == loia::StrView("D\u00e9tach\u00e9"));
    CHECK(TConv::user_name(PlayingTechniqueType::UNDEFINED) == loia::StrView("Undefined"));

    CHECK(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::X_N), 3) == String("x3"));
    CHECK(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::N_X), 3) == String("3x"));
    CHECK(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::PLAY_N_TIMES), 3) == String("Play 3 times"));
    CHECK(muse::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::N_REPEATS), 3) == String("3 repeats"));

    CHECK(TConv::user_name(static_cast<DrumNum>(38)) == String("Acoustic Snare"));
    CHECK(TConv::user_name(static_cast<DrumNum>(73)) == String("Short G\u00fciro"));
#ifdef NDEBUG
    CHECK(TConv::user_name(static_cast<DrumNum>(88)).empty());
    CHECK(TConv::user_name(static_cast<PlayingTechniqueType>(100)).empty());
    CHECK(TConv::translated_user_name(static_cast<RepeatPlayCountPreset>(100)).empty());
#endif
}

TEST("StaticTables/ExplicitAccidentalPitchNames") {
    const auto name = [](int tpc, bool full) { return tpc2name(tpc, NoteSpellingType::STANDARD, NoteCaseType::AUTO, true, full); };
    CHECK(name(Tpc::TPC_F_BBB, false) == String("F triple \u266d"));
    CHECK(name(Tpc::TPC_E_BB, false) == String("E double \u266d"));
    CHECK(name(Tpc::TPC_B_B, false) == String("B \u266d"));
    CHECK(name(Tpc::TPC_C, false) == String("C "));
    CHECK(name(Tpc::TPC_F_S, false) == String("F \u266f"));
    CHECK(name(Tpc::TPC_C_SS, false) == String("C double \u266f"));
    CHECK(name(Tpc::TPC_G_SSS, false) == String("G triple \u266f"));

    CHECK(name(Tpc::TPC_F_BBB, true) == String("F triple flat"));
    CHECK(name(Tpc::TPC_E_BB, true) == String("E double flat"));
    CHECK(name(Tpc::TPC_B_B, true) == String("B flat"));
    CHECK(name(Tpc::TPC_F_S, true) == String("F sharp"));
    CHECK(name(Tpc::TPC_C_SS, true) == String("C double sharp"));
    CHECK(name(Tpc::TPC_G_SSS, true) == String("G triple sharp"));

    CHECK(tpc_user_name(Tpc::TPC_B_B, 70, true) == String("B \u266d4"));
    CHECK(tpc_user_name(Tpc::TPC_B_B, 70) == String("B\u266d4"));
}

TEST("StaticTables/NormalizedDynamics") {
    CHECK(ordinary_dynamic_value(DynamicType::N).value().raw() == 0.000);
    CHECK(ordinary_dynamic_value(DynamicType::PPPPPP).value().raw() == 0.175);
    CHECK(ordinary_dynamic_value(DynamicType::MF).value().raw() == 0.525);
    CHECK(ordinary_dynamic_value(DynamicType::FFFFFF).value().raw() == 0.825);
    CHECK(!ordinary_dynamic_value(DynamicType::OTHER));
    CHECK(!ordinary_dynamic_value(DynamicType::FP));

    CHECK(single_note_dynamic_value(DynamicType::RFZ).value().raw() == 0.575);
    CHECK(single_note_dynamic_value(DynamicType::SFF).value().raw() == 0.625);
    CHECK(single_note_dynamic_value(DynamicType::SFFFZ).value().raw() == 0.675);
    CHECK(!single_note_dynamic_value(DynamicType::FZ));

    const auto fp = compound_dynamic_value(DynamicType::FP).value();
    CHECK(fp.first.raw() == 0.575);
    CHECK(fp.second.raw() == 0.425);
    const auto pf = compound_dynamic_value(DynamicType::PF).value();
    CHECK(pf.first.raw() == 0.425);
    CHECK(pf.second.raw() == 0.575);
    const auto sfpp = compound_dynamic_value(DynamicType::SFPP).value();
    CHECK(sfpp.first.raw() == 0.575);
    CHECK(sfpp.second.raw() == 0.375);
    CHECK(!compound_dynamic_value(DynamicType::SFZ));
}
