// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2024 MuseScore Limited and others
export module engrave.iex.musicxml:text;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;

export namespace engrave::io::musicxml {
struct RepeatDirection {
    loia::StrView type;
    loia::StrView segno_name;
    loia::StrView segno_number;
    loia::StrView coda_number;
};

// Numeral extraction historically requires a parenthesis to follow immediately.
RepeatDirection parse_repeat_direction(loia::StrView text, bool allow_space_before_parenthesis = true);
bool matches_fingering(const loia::String &fingering);
loia::Pair<loia::String, loia::String> process_instr_name(const loia::String &name);
loia::Optional<double> substitute_tempo_note(loia::String &words, bool sibelius, const loia::String &font_family);
engrave::score::PlayingTechniqueType infer_playing_technique(const loia::String &words_text);
loia::String strip_formatting_tags(const loia::String &text);
bool is_likely_credit_text(const loia::String &text, const bool case_insensitive);
bool is_likely_subtitle_text(const loia::String &text, const bool case_insensitive);

//---------------------------------------------------------
//   MScoreTextToMXML
//---------------------------------------------------------

struct MScoreTextToMusicXml {
    MScoreTextToMusicXml(const loia::String &tag, const loia::String &attr, const engrave::score::CharFormat &def_fmt,
                         const loia::String &mtf);
    static loia::String to_plain_text(const loia::String &text);
    static loia::String to_plain_text_plus_symbols(const loia::Vec<engrave::score::TextFragment> &list);
    static bool split(const loia::Vec<engrave::score::TextFragment> &in, const int pos, const int len,
                      loia::Vec<engrave::score::TextFragment> &left, loia::Vec<engrave::score::TextFragment> &mid,
                      loia::Vec<engrave::score::TextFragment> &right);
    void write_text_fragments(const loia::Vec<engrave::score::TextFragment> &fr, engrave::score::XmlWriter &xml);

private:
    loia::String update_format();
    loia::String attribs;
    loia::String tagname;
    engrave::score::CharFormat old_format;
    engrave::score::CharFormat new_format;
    loia::String musical_text_font;
};
} // namespace engrave::io::musicxml
