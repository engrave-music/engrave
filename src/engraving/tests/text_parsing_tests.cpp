// SPDX-License-Identifier: GPL-3.0-only

#include <memory>

#include <gtest/gtest.h>
#include <loia/str_view.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engraving/dom/dummyparent.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/tempotext.h"
#include "global/types/text_ops.h"
#include "importexport/musicxml/internal/import/importmusicxmlpass1.h"
#include "importexport/musicxml/internal/import/importmusicxmltext.h"
#include "importexport/musicxml/internal/shared/musicxmlsupport.h"
#include "utils/scorecomp.h"
#include "utils/scorerw.h"

using namespace mu::engraving;

namespace mx = mu::iex::musicxml;

TEST(TextParsing, DecimalXmlEntities) {
    EXPECT_EQ(muse::text_ops::decode_xml_entities("é &#65;&#00066; &#65; &#9837;"), "é AB A ♭");
    EXPECT_EQ(muse::text_ops::decode_xml_entities("&#; &#x41; &amp; &#-1; &#65 &#１２;"), "&#; &#x41; &amp; &#-1; &#65 &#１２;");
    EXPECT_EQ(muse::text_ops::decode_xml_entities("&#2147483648;&#999999999999999999999;&#67;"), "&#2147483648;&#999999999999999999999;C");
    EXPECT_EQ(muse::text_ops::decode_xml_entities("&#38;#68;"), "&#68;");
    EXPECT_EQ(muse::text_ops::decode_xml_entities("&#38;#68; &#68;"), "&#68; D");
    EXPECT_EQ(muse::text_ops::decode_xml_entities("&#119070; &#55296; &#1114112;"), "\U0001D11E &#55296; &#1114112;");
    const auto zero = muse::text_ops::decode_xml_entities("a&#0;b");
    EXPECT_EQ(zero.view(), loia::StrView("a\0b", 3));
}

TEST(TextParsing, TempoDurationUsesUtf8AndTablePriority) {
    int length = -1;
    TDuration duration;
    EXPECT_EQ(TempoText::find_tempo_duration("\uECA5 Très 🎵 \uECA5 \t\uECB7", length, duration), 15);
    EXPECT_EQ(length, 8);
    EXPECT_EQ(duration.type(), DurationType::V_QUARTER);
    EXPECT_EQ(duration.dots(), 1);

    EXPECT_EQ(TempoText::find_tempo_duration("♫ sans tempo", length, duration), -1);
    EXPECT_EQ(length, 0);
    EXPECT_FALSE(duration.is_valid());
}

TEST(TextParsing, TempoRepeatedEquations) {
    const auto score = std::make_unique<MasterScore>(ScoreRW::services());
    const std::unique_ptr<TempoText> tempo(Factory::create_tempo_text(score->dummy()));
    tempo->set_xml_text("\uECA5 = \uECA3, \uECA5 = 90, \uECA5 = 75");
    tempo->update_tempo();
    EXPECT_FALSE(tempo->is_relative());
    EXPECT_DOUBLE_EQ(tempo->tempo().val, 1.5);
    EXPECT_DOUBLE_EQ(tempo->tempo_bpm(), 90.0);

    tempo->set_xml_text("\uECA5 = \uECA7, \uECA5 = \uECA3");
    tempo->update_tempo();
    EXPECT_TRUE(tempo->is_relative());
    EXPECT_DOUBLE_EQ(tempo->relative_value(), 2.0);
}

TEST(TextParsing, DynamicSymbolsAndWordBoundaries) {
    const auto score = std::make_unique<MasterScore>(ScoreRW::services());
    const std::unique_ptr<Dynamic> dynamic(Factory::create_dynamic(score->dummy()));

    const loia::String forte_piano = "Léger <sym>dynamicForte</sym><sym>dynamicPiano</sym> pp";
    dynamic->set_dynamic_type(forte_piano);
    EXPECT_EQ(dynamic->dynamic_type(), DynamicType::FP);
    EXPECT_EQ(dynamic->xml_text(), forte_piano);

    dynamic->set_dynamic_type("_ff mf2 p> en mp");
    EXPECT_EQ(dynamic->dynamic_type(), DynamicType::MP);
    EXPECT_EQ(dynamic->xml_text(), "_ff mf2 p> en <sym>dynamicMezzo</sym><sym>dynamicPiano</sym>");

    dynamic->set_dynamic_type("<sym>unknown</sym><sym>dynamicPiano</sym> zzz ff");
    EXPECT_EQ(dynamic->dynamic_type(), DynamicType::FF);
    dynamic->set_dynamic_type("<sym>unfinished\nf");
    EXPECT_EQ(dynamic->dynamic_type(), DynamicType::F);
}

TEST(TextParsing, MusicXmlRepeatDirections) {
    EXPECT_EQ(mx::parse_repeat_direction("d.c.al fine").type, "daCapoAlFine");
    EXPECT_EQ(mx::parse_repeat_direction("da capo al codaiii").type, "daCapoAlCoda");
    EXPECT_TRUE(mx::parse_repeat_direction("da capoal fine").type.empty());
    EXPECT_EQ(mx::parse_repeat_direction("del segno. ii (note) al fine").type, "dalSegnoAlFine");
    EXPECT_EQ(mx::parse_repeat_direction("segno segno ii").type, "segno");
    EXPECT_EQ(mx::parse_repeat_direction("to coda coda").type, "toCoda");
    EXPECT_TRUE(mx::parse_repeat_direction("dal segno.").type.empty());
    EXPECT_TRUE(mx::parse_repeat_direction("coda iiii").type.empty());

    const auto strict = mx::parse_repeat_direction("d.s.s. ii(note) al coda iii", false);
    EXPECT_EQ(strict.type, "dalSegnoAlCoda");
    EXPECT_EQ(strict.segno_name, "s.s.");
    EXPECT_EQ(strict.segno_number, "ii");
    EXPECT_EQ(strict.coda_number, "iii");
    EXPECT_EQ(mx::parse_repeat_direction("d.s. ii (note) al coda iii").type, "dalSegnoAlCoda");
    EXPECT_TRUE(mx::parse_repeat_direction("d.s. ii (note) al coda iii", false).type.empty());
}

TEST(TextParsing, MusicXmlFingeringLines) {
    EXPECT_TRUE(mx::matches_fingering("\t– 1-3\n\u00A0p\nm–a "));
    EXPECT_TRUE(mx::matches_fingering("4\n\n5"));
    EXPECT_FALSE(mx::matches_fingering("1 2"));
    EXPECT_FALSE(mx::matches_fingering("1 \n2"));
    EXPECT_FALSE(mx::matches_fingering("1\n  2"));
    EXPECT_FALSE(mx::matches_fingering("6"));
    EXPECT_FALSE(mx::matches_fingering("\t\u00A0"));
}

TEST(TextParsing, MusicXmlTranspositionCleanup) {
    const auto [track, trait] = mx::process_instr_name("Bari Sax in\u00A0E♭ (1, 2). / doubled");
    EXPECT_EQ(track, "Baritone Saxophone ");
    EXPECT_EQ(trait, "E♭");
    const auto [clarinet, no_trait] = mx::process_instr_name("Clarinet (3) in G");
    EXPECT_EQ(clarinet, "Clarinet  G");
    EXPECT_TRUE(no_trait.empty());
}

TEST(TextParsing, MusicXmlFormattingTags) {
    EXPECT_EQ(mx::strip_formatting_tags("é<i>one</i><b>two</b><x<y>three"), "éonetwothree");
    EXPECT_EQ(mx::strip_formatting_tags("a<unfinished\nb<i>c</i>\r<d"), "a<unfinished\nbc\r<d");
    EXPECT_EQ(mx::strip_formatting_tags("<>\n>"), "\n>");
}

TEST(TextParsing, MusicXmlCreditsAndSubtitles) {
    EXPECT_TRUE(mx::is_likely_credit_text("Music, &amp; Words by Ada Byrd", false));
    EXPECT_FALSE(mx::is_likely_credit_text("MUSIC BY Ada Byrd", false));
    EXPECT_TRUE(mx::is_likely_credit_text("MUSIC BY Ada Byrd", true));
    EXPECT_FALSE(mx::is_likely_credit_text("by ", true));
    EXPECT_TRUE(mx::is_likely_subtitle_text("Title (From the opera)", false));
    EXPECT_FALSE(mx::is_likely_subtitle_text("Title (FROM the opera)", false));
    EXPECT_TRUE(mx::is_likely_subtitle_text("Title (FROM the opera)", true));
    EXPECT_TRUE(mx::is_likely_subtitle_text("Sonata Op. 19", false));
    EXPECT_FALSE(mx::is_likely_subtitle_text("Sonata Op.  19", false));
}

TEST(TextParsing, MusicXmlTempoSubstitutionUsesCurrentFont) {
    for (const bool met_first : {false, true}) {
        const auto check_met_times = [] {
            loia::String words = "Ó. = c. 30";
            const auto tempo = mx::substitute_tempo_note(words, false, "MetTimes Plain");
            ASSERT_TRUE(tempo);
            EXPECT_DOUBLE_EQ(*tempo, 90.0);
            EXPECT_EQ(words, "<sym>metNoteHalfUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = c. 30");
        };
        if (met_first) {
            check_met_times();
        }
        loia::String words = "q = 90, e = 160";
        const auto tempo = mx::substitute_tempo_note(words, true, "");
        ASSERT_TRUE(tempo);
        EXPECT_DOUBLE_EQ(*tempo, 80.0);
        EXPECT_EQ(words, "q = 90, <sym>metNote8thUp</sym> = 160");
        if (!met_first) {
            check_met_times();
        }
    }
    loia::String multiline = "q = 60\ne = 120";
    const auto tempo = mx::substitute_tempo_note(multiline, true, "");
    ASSERT_TRUE(tempo);
    EXPECT_DOUBLE_EQ(*tempo, 60.0);
    EXPECT_EQ(multiline, "<sym>metNoteQuarterUp</sym> = 60\n<sym>metNote8thUp</sym> = 120");

    loia::String dotted_multiline = "q = 60\ne. = 120";
    const auto dotted_tempo = mx::substitute_tempo_note(dotted_multiline, true, "");
    ASSERT_TRUE(dotted_tempo);
    EXPECT_DOUBLE_EQ(*dotted_tempo, 60.0);
    EXPECT_EQ(dotted_multiline,
              "<sym>metNoteQuarterUp</sym> = 60\n<sym>metNote8thUp</sym><sym>space</sym><sym>metAugmentationDot</sym> = 120");

    loia::String incomplete_line = "q =\ne = 120";
    const auto incomplete_line_tempo = mx::substitute_tempo_note(incomplete_line, true, "");
    ASSERT_TRUE(incomplete_line_tempo);
    EXPECT_DOUBLE_EQ(*incomplete_line_tempo, 60.0);
    EXPECT_EQ(incomplete_line, "q =\n<sym>metNote8thUp</sym> = 120");

    loia::String words = "q = 120";
    EXPECT_FALSE(mx::substitute_tempo_note(words, false, "MetTimes Plain"));
    EXPECT_EQ(words, "q = 120");
}

TEST(TextParsing, ScoreComparisonCanonicalizesDefinedIdentities) {
    const auto bytes = [](loia::StrView sv) {
        return loia::Vec<loia::u8>::from_span({reinterpret_cast<const loia::u8 *>(sv.data()), sv.size()});
    };
    const loia::Vec<loia::u8> xml = bytes("<linkedTo>A+_z/</linkedTo><eid>Q_1</eid><eid>A+_z/</eid><sharedPart>Q_1</sharedPart>"
                                          "<endElement>X_Y</endElement><eid>X_Y</NoteEID><eid>A_Z_Z</eid><eid>_Z</eid>"
                                          "<eid attr='a'>Q_1</eid><id>Q_1</id>");
    const loia::Vec<loia::u8> expected = bytes("<linkedTo>id0</linkedTo><eid>id1</eid><eid>id0</eid><sharedPart>id1</sharedPart>"
                                               "<endElement>X_Y</endElement><eid>X_Y</NoteEID><eid>A_Z_Z</eid><eid>_Z</eid>"
                                               "<eid attr='a'>Q_1</eid><id>Q_1</id>");
    EXPECT_EQ(ScoreComp::canonical_ids(xml), expected);
}

TEST(TextParsing, MusicXmlPlayingTechniqueStripsAllPunctuation) {
    EXPECT_EQ(mx::infer_playing_technique("p.i.z.z."), PlayingTechniqueType::PIZZICATO);
    EXPECT_EQ(mx::infer_playing_technique("<i>p.i.z.z.</i>"), PlayingTechniqueType::PIZZICATO);
    EXPECT_EQ(mx::infer_playing_technique("c.o.n., s;o:r.d."), PlayingTechniqueType::MUTE);
    EXPECT_EQ(mx::infer_playing_technique("without, mute..."), PlayingTechniqueType::OPEN);
    EXPECT_EQ(mx::infer_playing_technique("palm.mute;"), PlayingTechniqueType::UNDEFINED);
}
