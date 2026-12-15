// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.initializer_list;
import loia.test;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.iex.musicxml;
import engrave.engraving.test_utils;

using namespace engrave::score;

namespace mx = engrave::io::musicxml;

TEST("TextParsing/DecimalXmlEntities") {
    CHECK(engrave::base::text_ops::decode_xml_entities("é &#65;&#00066; &#65; &#9837;") == "é AB A ♭");
    CHECK(engrave::base::text_ops::decode_xml_entities("&#; &#x41; &amp; &#-1; &#65 &#１２;") == "&#; &#x41; &amp; &#-1; &#65 &#１２;");
    CHECK(engrave::base::text_ops::decode_xml_entities("&#2147483648;&#999999999999999999999;&#67;") ==
          "&#2147483648;&#999999999999999999999;C");
    CHECK(engrave::base::text_ops::decode_xml_entities("&#38;#68;") == "&#68;");
    CHECK(engrave::base::text_ops::decode_xml_entities("&#38;#68; &#68;") == "&#68; D");
    CHECK(engrave::base::text_ops::decode_xml_entities("&#119070; &#55296; &#1114112;") == "\U0001D11E &#55296; &#1114112;");
    const auto zero = engrave::base::text_ops::decode_xml_entities("a&#0;b");
    CHECK(zero.view() == loia::StrView("a\0b", 3));
}

TEST("TextParsing/TempoDurationUsesUtf8AndTablePriority") {
    int length = -1;
    TDuration duration;
    CHECK(TempoText::find_tempo_duration("\uECA5 Très 🎵 \uECA5 \t\uECB7", length, duration) == 15);
    CHECK(length == 8);
    CHECK(duration.type() == DurationType::V_QUARTER);
    CHECK(duration.dots() == 1);

    CHECK(TempoText::find_tempo_duration("♫ sans tempo", length, duration) == -1);
    CHECK(length == 0);
    CHECK(!duration.is_valid());
}

TEST("TextParsing/UnicodeMetronomeMarksKeepTheirText") {
    auto score = loia::make_box<MasterScore>(ScoreRW::services());
    const DeletePtr<TempoText> tempo(Factory::create_tempo_text(score->dummy()));
    constexpr loia::Pair<loia::StrView, double> cases[] = {
        {"♩ = 102", 1.7}, {"♪ = 120", 1.0}, {"𝅗𝅥 = 90", 3.0}, {"𝅝 = 60", 4.0}, {"𝅘𝅥𝅯 = 120", 0.5}, {"Allegro", 0.5},
    };
    for (const auto &[text, expected] : cases) {
        tempo->set_xml_text(loia::String(text));
        tempo->update_tempo();
        CHECK_NEAR(tempo->tempo().val, expected, 1e-9);
        CHECK(tempo->xml_text() == text);
        // API edits store real SMuFL runs while the read model stays legible.
        REQUIRE(tempo->set_property(Pid::TEXT, loia::String(text)));
        CHECK(tempo->readable_text() == text);
        if (text != "Allegro") CHECK(tempo->xml_text().starts_with("<sym>metNote"));
    }
}

TEST("TextParsing/TempoRepeatedEquations") {
    auto score = loia::make_box<MasterScore>(ScoreRW::services());
    const DeletePtr<TempoText> tempo(Factory::create_tempo_text(score->dummy()));
    tempo->set_xml_text("\uECA5 = \uECA3, \uECA5 = 90, \uECA5 = 75");
    tempo->update_tempo();
    CHECK(!tempo->is_relative());
    CHECK_NEAR(tempo->tempo().val, 1.5, 1e-9);
    CHECK_NEAR(tempo->tempo_bpm(), 90.0, 1e-9);

    tempo->set_xml_text("\uECA5 = \uECA7, \uECA5 = \uECA3");
    tempo->update_tempo();
    CHECK(tempo->is_relative());
    CHECK_NEAR(tempo->relative_value(), 2.0, 1e-9);
}

TEST("TextParsing/DynamicSymbolsAndWordBoundaries") {
    auto score = loia::make_box<MasterScore>(ScoreRW::services());
    const DeletePtr<Dynamic> dynamic(Factory::create_dynamic(score->dummy()));

    const loia::String forte_piano = "Léger <sym>dynamicForte</sym><sym>dynamicPiano</sym> pp";
    dynamic->set_dynamic_type(forte_piano);
    CHECK(dynamic->dynamic_type() == DynamicType::FP);
    CHECK(dynamic->xml_text() == forte_piano);

    dynamic->set_dynamic_type("_ff mf2 p> en mp");
    CHECK(dynamic->dynamic_type() == DynamicType::MP);
    CHECK(dynamic->xml_text() == "_ff mf2 p> en <sym>dynamicMezzo</sym><sym>dynamicPiano</sym>");

    dynamic->set_dynamic_type("<sym>unknown</sym><sym>dynamicPiano</sym> zzz ff");
    CHECK(dynamic->dynamic_type() == DynamicType::FF);
    dynamic->set_dynamic_type("<sym>unfinished\nf");
    CHECK(dynamic->dynamic_type() == DynamicType::F);
}

TEST("TextParsing/MusicXmlRepeatDirections") {
    CHECK(mx::parse_repeat_direction("d.c.al fine").type == "daCapoAlFine");
    CHECK(mx::parse_repeat_direction("da capo al codaiii").type == "daCapoAlCoda");
    CHECK(mx::parse_repeat_direction("da capoal fine").type.empty());
    CHECK(mx::parse_repeat_direction("del segno. ii (note) al fine").type == "dalSegnoAlFine");
    CHECK(mx::parse_repeat_direction("segno segno ii").type == "segno");
    CHECK(mx::parse_repeat_direction("to coda coda").type == "toCoda");
    CHECK(mx::parse_repeat_direction("dal segno.").type.empty());
    CHECK(mx::parse_repeat_direction("coda iiii").type.empty());

    const auto strict = mx::parse_repeat_direction("d.s.s. ii(note) al coda iii", false);
    CHECK(strict.type == "dalSegnoAlCoda");
    CHECK(strict.segno_name == "s.s.");
    CHECK(strict.segno_number == "ii");
    CHECK(strict.coda_number == "iii");
    CHECK(mx::parse_repeat_direction("d.s. ii (note) al coda iii").type == "dalSegnoAlCoda");
    CHECK(mx::parse_repeat_direction("d.s. ii (note) al coda iii", false).type.empty());
}

TEST("TextParsing/MusicXmlFingeringLines") {
    CHECK(mx::matches_fingering("\t– 1-3\n\u00A0p\nm–a "));
    CHECK(mx::matches_fingering("4\n\n5"));
    CHECK(!mx::matches_fingering("1 2"));
    CHECK(!mx::matches_fingering("1 \n2"));
    CHECK(!mx::matches_fingering("1\n  2"));
    CHECK(!mx::matches_fingering("6"));
    CHECK(!mx::matches_fingering("\t\u00A0"));
}

TEST("TextParsing/MusicXmlTranspositionCleanup") {
    const auto [track, trait] = mx::process_instr_name("Bari Sax in\u00A0E♭ (1, 2). / doubled");
    CHECK(track == "Baritone Saxophone ");
    CHECK(trait == "E♭");
    const auto [clarinet, no_trait] = mx::process_instr_name("Clarinet (3) in G");
    CHECK(clarinet == "Clarinet  G");
    CHECK(no_trait.empty());
}

TEST("TextParsing/MusicXmlFormattingTags") {
    CHECK(mx::strip_formatting_tags("é<i>one</i><b>two</b><x<y>three") == "éonetwothree");
    CHECK(mx::strip_formatting_tags("a<unfinished\nb<i>c</i>\r<d") == "a<unfinished\nbc\r<d");
    CHECK(mx::strip_formatting_tags("<>\n>") == "\n>");
}

TEST("TextParsing/MusicXmlCreditsAndSubtitles") {
    CHECK(mx::is_likely_credit_text("Music, &amp; Words by Ada Byrd", false));
    CHECK(!mx::is_likely_credit_text("MUSIC BY Ada Byrd", false));
    CHECK(mx::is_likely_credit_text("MUSIC BY Ada Byrd", true));
    CHECK(!mx::is_likely_credit_text("by ", true));
    CHECK(mx::is_likely_subtitle_text("Title (From the opera)", false));
    CHECK(!mx::is_likely_subtitle_text("Title (FROM the opera)", false));
    CHECK(mx::is_likely_subtitle_text("Title (FROM the opera)", true));
    CHECK(mx::is_likely_subtitle_text("Sonata Op. 19", false));
    CHECK(!mx::is_likely_subtitle_text("Sonata Op.  19", false));
}

TEST("TextParsing/MusicXmlTempoSubstitutionUsesCurrentFont") {
    for (const bool met_first : {false, true}) {
        const auto check_met_times = [] {
            loia::String words = "Ó. = c. 30";
            const auto tempo = mx::substitute_tempo_note(words, false, "MetTimes Plain");
            REQUIRE(tempo);
            CHECK_NEAR(*tempo, 90.0, 1e-9);
            CHECK(words == "<sym>metNoteHalfUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = c. 30");
        };
        if (met_first) {
            check_met_times();
        }
        loia::String words = "q = 90, e = 160";
        const auto tempo = mx::substitute_tempo_note(words, true, "");
        REQUIRE(tempo);
        CHECK_NEAR(*tempo, 80.0, 1e-9);
        CHECK(words == "q = 90, <sym>metNote8thUp</sym> = 160");
        if (!met_first) {
            check_met_times();
        }
    }
    loia::String multiline = "q = 60\ne = 120";
    const auto tempo = mx::substitute_tempo_note(multiline, true, "");
    REQUIRE(tempo);
    CHECK_NEAR(*tempo, 60.0, 1e-9);
    CHECK(multiline == "<sym>metNoteQuarterUp</sym> = 60\n<sym>metNote8thUp</sym> = 120");

    loia::String dotted_multiline = "q = 60\ne. = 120";
    const auto dotted_tempo = mx::substitute_tempo_note(dotted_multiline, true, "");
    REQUIRE(dotted_tempo);
    CHECK_NEAR(*dotted_tempo, 60.0, 1e-9);
    CHECK(dotted_multiline ==
          "<sym>metNoteQuarterUp</sym> = 60\n<sym>metNote8thUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 120");

    loia::String incomplete_line = "q =\ne = 120";
    const auto incomplete_line_tempo = mx::substitute_tempo_note(incomplete_line, true, "");
    REQUIRE(incomplete_line_tempo);
    CHECK_NEAR(*incomplete_line_tempo, 60.0, 1e-9);
    CHECK(incomplete_line == "q =\n<sym>metNote8thUp</sym> = 120");

    loia::String words = "q = 120";
    CHECK(!mx::substitute_tempo_note(words, false, "MetTimes Plain"));
    CHECK(words == "q = 120");
}

TEST("TextParsing/ScoreComparisonCanonicalizesDefinedIdentities") {
    const auto bytes = [](loia::StrView sv) {
        return loia::Vec<loia::u8>::from_span({reinterpret_cast<const loia::u8 *>(sv.data()), sv.size()});
    };
    const loia::Vec<loia::u8> xml = bytes("<linkedTo>A+_z/</linkedTo><eid>Q_1</eid><eid>A+_z/</eid><sharedPart>Q_1</sharedPart>"
                                          "<endElement>X_Y</endElement><eid>X_Y</NoteEID><eid>A_Z_Z</eid><eid>_Z</eid>"
                                          "<eid attr='a'>Q_1</eid><id>Q_1</id>");
    const loia::Vec<loia::u8> expected = bytes("<linkedTo>id0</linkedTo><eid>id1</eid><eid>id0</eid><sharedPart>id1</sharedPart>"
                                               "<endElement>X_Y</endElement><eid>X_Y</NoteEID><eid>A_Z_Z</eid><eid>_Z</eid>"
                                               "<eid attr='a'>Q_1</eid><id>Q_1</id>");
    CHECK(ScoreComp::canonical_ids(xml) == expected);
}

TEST("TextParsing/MusicXmlPlayingTechniqueStripsAllPunctuation") {
    CHECK(mx::infer_playing_technique("p.i.z.z.") == PlayingTechniqueType::PIZZICATO);
    CHECK(mx::infer_playing_technique("<i>p.i.z.z.</i>") == PlayingTechniqueType::PIZZICATO);
    CHECK(mx::infer_playing_technique("c.o.n., s;o:r.d.") == PlayingTechniqueType::MUTE);
    CHECK(mx::infer_playing_technique("without, mute...") == PlayingTechniqueType::OPEN);
    CHECK(mx::infer_playing_technique("palm.mute;") == PlayingTechniqueType::UNDEFINED);
}
