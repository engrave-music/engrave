// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.base;
import engrave.fs;
import engrave.io.mscx;
import engrave.score.types;
import engrave.score.dom;
import engrave.test_source;

using namespace engrave::score;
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

    CHECK(engrave::base::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::X_N), 3) == String("x3"));
    CHECK(engrave::base::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::N_X), 3) == String("3x"));
    CHECK(engrave::base::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::PLAY_N_TIMES), 3) == String("Play 3 times"));
    CHECK(engrave::base::text_ops::arg(TConv::translated_user_name(RepeatPlayCountPreset::N_REPEATS), 3) == String("3 repeats"));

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

TEST("StaticTables/Write470DispositionTableExhaustivenessAndConsistency") {
    using namespace engrave::score::write;

    // 1. Every Feature470 row has matching id, and OMIT_WITH_WARNING/REJECT carry B470_ codes & messages.
    const auto features = all_features_470();
    REQUIRE(features.size() == static_cast<loia::usize>(Feature470Id::COUNT));
    for (loia::usize i = 0; i < features.size(); ++i) {
        const auto &f = features[i];
        CHECK(static_cast<loia::usize>(f.id) == i);
        if (f.disposition == Disposition470::OMIT_WITH_WARNING || f.disposition == Disposition470::REJECT) {
            CHECK(f.code.starts_with("B470_"), "feature {} missing B470_ code", i);
            CHECK(!f.message.empty(), "feature {} missing message", i);
        } else {
            CHECK(f.code.empty(), "preserved/converted feature {} should not carry warning code", i);
        }
    }

    // 2. Every Sid is covered; non-PRESERVE entries point to a valid owning Feature470Id.
    const auto sids = all_sids_470();
    REQUIRE(sids.size() == static_cast<loia::usize>(Sid::STYLES));
    loia::usize warn_sid_count = 0;
    for (loia::usize i = 0; i < sids.size(); ++i) {
        const auto &entry = sids[i];
        if (entry.disposition == Disposition470::PRESERVE) {
            CHECK(entry.owner == Feature470Id::PRESERVED);
            CHECK(is_legacy_style_470(static_cast<Sid>(i)));
        } else {
            CHECK(entry.owner != Feature470Id::PRESERVED, "Sid {} drop/reject must name owning feature", i);
            CHECK(!is_legacy_style_470(static_cast<Sid>(i)));
            if (entry.disposition == Disposition470::OMIT_WITH_WARNING) {
                ++warn_sid_count;
                CHECK(feature_470(entry.owner).disposition == Disposition470::OMIT_WITH_WARNING);
            }
        }
    }
    CHECK(warn_sid_count == omitted_warning_sids_470().size());

    // 3. Every ElementType is covered and matches its Feature470 disposition.
    const auto elem_types = all_element_types_470();
    REQUIRE(elem_types.size() == tot_element_types);
    for (loia::usize i = 0; i < elem_types.size(); ++i) {
        const auto &entry = elem_types[i];
        CHECK(feature_470(entry.feature).disposition == entry.disposition, "ElementType {} mismatch", i);
    }

    // 4. Every (ElementType, Pid) rule resolves via property_470 and matches its feature disposition.
    const auto props = all_property_rules_470();
    CHECK(!props.empty());
    for (const auto &rule : props) {
        CHECK(rule.element_type != ElementType::INVALID);
        CHECK(rule.pid != Pid::END);
        const auto *found = property_470(rule.element_type, rule.pid);
        REQUIRE(found != nullptr);
        CHECK(found->feature == rule.feature);
        CHECK(feature_470(rule.feature).disposition == rule.disposition);
    }

    // 5. Public export_warning_code::* B470 constants match write470table.cpp rows.
    namespace codes = engrave::export_warning_code;
    CHECK(feature_470(Feature470Id::MASK_SLURS_STYLE).code == codes::mask_style_dropped);
    CHECK(feature_470(Feature470Id::MASK_TIES_STYLE).code == codes::mask_style_dropped);
    CHECK(feature_470(Feature470Id::LYRICS_STACKING_ORDER_STYLE).code == codes::lyrics_stacking_style_dropped);
    CHECK(feature_470(Feature470Id::SHARED_PART).code == codes::shared_part);
    CHECK(feature_470(Feature470Id::STAVE_SHARING_LABEL).code == codes::stave_sharing_label);
    CHECK(feature_470(Feature470Id::TEMPO_BEAT_UNIT).code == codes::tempo_beat_unit);
    CHECK(feature_470(Feature470Id::MMREST_DECORATION).code == codes::mmrest_decoration);
    CHECK(feature_470(Feature470Id::PAGE_LOCK).code == codes::page_lock);
    CHECK(feature_470(Feature470Id::GROUP_BRACKET).code == codes::group_bracket);
    CHECK(feature_470(Feature470Id::INSTRUMENT_GROUP_NAME).code == codes::instrument_group_name);
    CHECK(feature_470(Feature470Id::INVALID_TIE).code == codes::invalid_tie);
    CHECK(feature_470(Feature470Id::UNSUPPORTED_FEATURE).code == codes::unsupported_construct);
    CHECK(feature_470(Feature470Id::UNSUPPORTED_TARGET).code == codes::unsupported_target);

    // 6. Consistency with docs/write470.md Frozen Warning Codes table.
    const auto doc_path = engrave::fs::join(engrave::test::source_root(), "docs/write470.md");
    REQUIRE(engrave::fs::exists(doc_path));
    const auto doc_bytes = engrave::fs::read_file_bytes(doc_path);
    REQUIRE(doc_bytes);
    const loia::StrView doc_text(reinterpret_cast<const char *>(doc_bytes->data()), doc_bytes->size());
    loia::usize doc_rows = 0;
    loia::usize pos = 0;
    while (pos < doc_text.size()) {
        const auto nl = doc_text.find('\n', pos);
        const loia::StrView line = nl ? doc_text.substr(pos, *nl - pos) : doc_text.substr(pos);
        pos = nl ? *nl + 1 : doc_text.size();
        if (!line.starts_with("| `B470_")) continue;
        const auto code_end = line.find('`', 3);
        REQUIRE(code_end.has_value());
        const loia::StrView code = line.substr(3, *code_end - 3);
        const auto bar1 = line.find('|', *code_end);
        REQUIRE(bar1.has_value());
        const auto bar2 = line.find('|', *bar1 + 1);
        REQUIRE(bar2.has_value());
        loia::StrView msg = line.substr(*bar1 + 1, *bar2 - *bar1 - 1);
        while (!msg.empty() && (msg.front() == ' ' || msg.front() == '\t')) msg.remove_prefix(1);
        while (!msg.empty() && (msg.back() == ' ' || msg.back() == '\t' || msg.back() == '\r')) msg.remove_suffix(1);
        const bool matched = loia::any_of(features.begin(), features.end(),
                                          [&](const Feature470 &f) noexcept { return f.code == code && f.message == msg; });
        CHECK(matched, "docs/write470.md row ({}, {}) missing from write470table.cpp", code, msg);
        ++doc_rows;
    }
    CHECK(doc_rows == 13u);
    for (const auto &f : features) {
        if (f.code.empty()) continue;
        CHECK(doc_text.contains(f.code), "table code {} missing from docs/write470.md", f.code);
        CHECK(doc_text.contains(f.message), "table message '{}' missing from docs/write470.md", f.message);
    }
}
