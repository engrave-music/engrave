module engrave.score.dom:impl_tempotext;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :text;
import :score;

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

using namespace engrave::score;

namespace engrave::score {
//TODO: textChanged() needs to be called during/after editing

//---------------------------------------------------------
//   tempoStyle
//---------------------------------------------------------

static const ElementStyle tempo_style =
    ElementStyle::of(StyledProperty{Sid::TEMPO_SYSTEM_FLAG, Pid::SYSTEM_FLAG}, StyledProperty{Sid::TEMPO_PLACEMENT, Pid::PLACEMENT},
                     StyledProperty{Sid::TEMPO_MIN_DISTANCE, Pid::MIN_DISTANCE});

//---------------------------------------------------------
//   TempoText
//---------------------------------------------------------

TempoText::TempoText(DummyParentOr<Segment> parent)
    : TextBase(ElementType::TEMPO_TEXT, parent, TextStyleType::TEMPO, ElementFlag::SYSTEM | ElementFlag::ON_STAFF) {
    init_element_style(&::engrave::score::tempo_style);
    tempo_text_type_ = TempoTextType::NORMAL;
    tempo_ = 2.0; // propertyDefault(P_TEMPO).toDouble();
    follow_text_ = false;
    relative_ = 1.0;
    is_relative_ = false;

    reset_property(Pid::MUSIC_SYMBOL_SIZE);
}

void TempoText::set_tempo_text_type(TempoTextType ttt) { tempo_text_type_ = ttt; }

static loia::StrView tempo_number(loia::StrView text) {
    loia::usize size = engrave::base::text_ops::digit_count(text);
    if (size != 0 && size < text.size() && text[size] == '.') {
        size += 1 + engrave::base::text_ops::digit_count(text.substr(size + 1));
    }
    return text.substr(0, size);
}

double TempoText::tempo_bpm() const {
    const loia::String xml = xml_text();
    const auto text = xml.view();
    for (auto eq = text.find('='); eq; eq = text.find('=', *eq + 1)) {
        const auto number = tempo_number(engrave::base::text_ops::trim_ascii_start(text.substr(*eq + 1)));
        if (!number.empty()) {
            return engrave::base::text_ops::to_double(number);
        }
    }
    return 0;
}

//---------------------------------------------------------
//   TempoPattern
//---------------------------------------------------------

struct TempoPattern {
    static constexpr loia::StrView dot_glyph = "\uECB7";

    loia::StrView glyph;
    double factor;
    TDuration duration;

    TempoPattern(loia::StrView glyph, double factor, DurationType type, int dots = 0) : glyph(glyph), factor(factor), duration(type) {
        duration.set_dots(dots);
    }

    loia::usize match(loia::StrView text) const {
        if (!text.starts_with(glyph)) {
            return 0;
        }
        auto tail = text;
        tail.remove_prefix(glyph.size());
        for (int i = 0; i < duration.dots(); ++i) {
            tail = engrave::base::text_ops::trim_ascii_start(tail);
            if (!tail.starts_with(dot_glyph)) {
                return 0;
            }
            tail.remove_prefix(dot_glyph.size());
        }
        return text.size() - tail.size();
    }
};

// Dotted patterns precede undotted patterns so a match includes the dots.
static const TempoPattern tempo_patterns[] = {
    TempoPattern("\uECA5", 1.75 / 60.0, DurationType::V_QUARTER, 2), // double dotted 1/4
    TempoPattern("\uECA5", 1.5 / 60.0, DurationType::V_QUARTER, 1),  // dotted 1/4
    TempoPattern("\uECA5", 1.0 / 60.0, DurationType::V_QUARTER),     // 1/4
    TempoPattern("\uECA3", 1.75 / 30.0, DurationType::V_HALF, 2),    // double dotted 1/2
    TempoPattern("\uECA3", 1.5 / 30.0, DurationType::V_HALF, 1),     // dotted 1/2
    TempoPattern("\uECA3", 1.0 / 30.0, DurationType::V_HALF),        // 1/2
    TempoPattern("\uECA7", 1.75 / 120.0, DurationType::V_EIGHTH, 2), // double dotted 1/8
    TempoPattern("\uECA7", 1.5 / 120.0, DurationType::V_EIGHTH, 1),  // dotted 1/8
    TempoPattern("\uECA7", 1.0 / 120.0, DurationType::V_EIGHTH),     // 1/8
    TempoPattern("\uECA2", 1.5 / 15.0, DurationType::V_WHOLE, 1),    // dotted whole
    TempoPattern("\uECA2", 1.0 / 15.0, DurationType::V_WHOLE),       // whole
    TempoPattern("\uECA9", 1.5 / 240.0, DurationType::V_16TH, 1),    // dotted 1/16
    TempoPattern("\uECA9", 1.0 / 240.0, DurationType::V_16TH),       // 1/16
    TempoPattern("\uECAB", 1.5 / 480.0, DurationType::V_32ND, 1),    // dotted 1/32
    TempoPattern("\uECAB", 1.0 / 480.0, DurationType::V_32ND),       // 1/32
    TempoPattern("\uECA1", 1.0 / 7.5, DurationType::V_BREVE),        // longa
    TempoPattern("\uECA0", 1.0 / 7.5, DurationType::V_BREVE),        // double whole
    TempoPattern("\uECAD", 1.0 / 960.0, DurationType::V_64TH),       // 1/64
    TempoPattern("\uECAF", 1.0 / 1920.0, DurationType::V_128TH),     // 1/128
    TempoPattern("\uECB1", 1.0 / 3840.0, DurationType::V_256TH),     // 1/256
    TempoPattern("\uECB3", 1.0 / 7680.0, DurationType::V_512TH),     // 1/512
    TempoPattern("\uECB5", 1.0 / 15360.0, DurationType::V_1024TH),   // 1/1024
};

//---------------------------------------------------------
//   findTempoDuration
//    find the duration part (note + dot) of a tempo text in string s
//    return the match position or -1 if not found
//    set len to the match length and dur to the duration value
//---------------------------------------------------------

int TempoText::find_tempo_duration(loia::StrView text, int &len, TDuration &dur) {
    len = 0;
    dur = TDuration();
    for (const auto &pattern : tempo_patterns) {
        for (auto pos = text.find(pattern.glyph); pos; pos = text.find(pattern.glyph, *pos + pattern.glyph.size())) {
            if (const loia::usize size = pattern.match(text.substr(*pos))) {
                len = static_cast<int>(size);
                dur = pattern.duration;
                return static_cast<int>(*pos);
            }
        }
    }
    return -1;
}

TDuration TempoText::duration() const { return beat_duration_ ? *beat_duration_ : display_beat(); }

TDuration TempoText::display_beat() const {
    int dummy = 0;
    TDuration result;

    find_tempo_duration(rich_to_plain(xml_text().view(), score()).view(), dummy, result);

    return result;
}

struct TempoMarkup {
    loia::StrView text;
    TDuration duration;

    TempoMarkup(loia::StrView text, DurationType type, int dots = 0) : text(text), duration(type) { duration.set_dots(dots); }
};

static const TempoMarkup tempo_markups[] = {
    {"<sym>metNoteQuarterUp</sym><sym>space</sym><sym>metAugmentationDot</sym><sym>metAugmentationDot</sym>", DurationType::V_QUARTER, 2},
    {"<sym>metNoteQuarterUp</sym><sym>space</sym><sym>metAugmentationDot</sym>", DurationType::V_QUARTER, 1},
    {"<sym>metNoteQuarterUp</sym>", DurationType::V_QUARTER},
    {"<sym>metNoteHalfUp</sym><sym>space</sym><sym>metAugmentationDot</sym><sym>metAugmentationDot</sym>", DurationType::V_HALF, 2},
    {"<sym>metNoteHalfUp</sym><sym>space</sym><sym>metAugmentationDot</sym>", DurationType::V_HALF, 1},
    {"<sym>metNoteHalfUp</sym>", DurationType::V_HALF},
    {"<sym>metNote8thUp</sym><sym>space</sym><sym>metAugmentationDot</sym><sym>metAugmentationDot</sym>", DurationType::V_EIGHTH, 2},
    {"<sym>metNote8thUp</sym><sym>space</sym><sym>metAugmentationDot</sym>", DurationType::V_EIGHTH, 1},
    {"<sym>metNote8thUp</sym>", DurationType::V_EIGHTH},
    {"<sym>metNoteWhole</sym><sym>space</sym><sym>metAugmentationDot</sym>", DurationType::V_WHOLE, 1},
    {"<sym>metNoteWhole</sym>", DurationType::V_WHOLE},
    {"<sym>metNote16thUp</sym><sym>space</sym><sym>metAugmentationDot</sym>", DurationType::V_16TH, 1},
    {"<sym>metNote16thUp</sym>", DurationType::V_16TH},
    {"<sym>metNote32ndUp</sym><sym>space</sym><sym>metAugmentationDot</sym>", DurationType::V_32ND, 1},
    {"<sym>metNote32ndUp</sym>", DurationType::V_32ND},
    {"<sym>metNoteDoubleWholeSquare</sym>", DurationType::V_BREVE},
    {"<sym>metNoteDoubleWhole</sym>", DurationType::V_BREVE},
    {"<sym>metNote64thUp</sym>", DurationType::V_64TH},
    {"<sym>metNote128thUp</sym>", DurationType::V_128TH},
    {"<sym>metNote256thUp</sym>", DurationType::V_256TH},
    {"<sym>metNote512thUp</sym>", DurationType::V_512TH},
    {"<sym>metNote1024thUp</sym>", DurationType::V_1024TH},
};

//---------------------------------------------------------
//   duration2tempoTextString
//    find the tempoText string representation for duration
//---------------------------------------------------------

loia::String TempoText::duration2tempo_text_string(const TDuration dur) {
    for (const auto &markup : tempo_markups) {
        if (markup.duration == dur) {
            return loia::String(markup.text);
        }
    }
    return {};
}

//---------------------------------------------------------
// tempo
//---------------------------------------------------------

BeatsPerSecond TempoText::tempo() const {
    if (is_relative_) {
        const BeatsPerSecond tempo_before = score()->tempo(tick() - Fraction::eps());
        const BeatsPerSecond v = tempo_before * relative_;
        return BeatsPerSecond(loia::clamp(v.val, Constants::min_tempo.val, Constants::max_tempo.val));
    }
    return tempo_;
}

//---------------------------------------------------------
//   undoChangeProperty
//---------------------------------------------------------

void TempoText::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    EngravingObject::change_property_impl(id, v, ps);
    if (follow_text_ && (id == Pid::TEXT || id == Pid::TEMPO_FOLLOW_TEXT)) update_tempo();
}

struct MetronomeNote {
    loia::StrView unicode;
    loia::StrView glyph;
    loia::StrView markup;
};

static constexpr loia::Array<MetronomeNote, 5> metronome_notes = {{
    {"♩", "\uECA5", "<sym>metNoteQuarterUp</sym>"},
    {"♪", "\uECA7", "<sym>metNote8thUp</sym>"},
    {"𝅗𝅥", "\uECA3", "<sym>metNoteHalfUp</sym>"},
    {"𝅝", "\uECA2", "<sym>metNoteWhole</sym>"},
    {"𝅘𝅥𝅯", "\uECA9", "<sym>metNote16thUp</sym>"},
}};

static loia::String tempo_xml(loia::StrView text) {
    loia::String xml;
    xml.reserve(text.size());
    while (!text.empty()) {
        const auto *note =
            loia::find_if(metronome_notes.begin(), metronome_notes.end(), [&](const auto &n) { return text.starts_with(n.unicode); });
        if (note == metronome_notes.end()) {
            const char ch = text.front();
            text.remove_prefix(1);
            switch (ch) {
                case '<': xml += "&lt;"; break;
                case '>': xml += "&gt;"; break;
                case '&': xml += "&amp;"; break;
                case '"': xml += "&quot;"; break;
                default:
                    if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t' && ch != '\n' && ch != '\r') break;
                    xml.push_back(ch);
                    break;
            }
            continue;
        }
        xml += note->markup;
        text.remove_prefix(note->unicode.size());
        // Only consume dots attached to a note, preserving decimal BPM and prose.
        static constexpr loia::Array<loia::StrView, 3> dots{".", "·", "𝅭"};
        while (!text.empty()) {
            const auto dot = loia::find_if(dots.begin(), dots.end(), [&](auto symbol) { return text.starts_with(symbol); });
            if (dot == dots.end()) break;
            text.remove_prefix(dot->size());
            xml += "<sym>metAugmentationDot</sym>";
        }
    }
    return xml;
}

bool TempoText::valid_bpm(double bpm, TDuration beat) {
    const double quarters = beat.fraction().to_double() * 4.0;
    return loia::is_finite(bpm) && bpm >= Constants::min_tempo.to_bpm().val / quarters &&
           bpm <= Constants::max_tempo.to_bpm().val / quarters;
}

static loia::String format_tempo_bpm(double bpm) {
    const double rounded = loia::round(bpm);
    if (loia::fabs(bpm - rounded) < 1e-6) {
        return loia::format("{:.0f}", rounded);
    }
    loia::String formatted = loia::format("{:.4f}", bpm);
    while (!formatted.empty() && formatted.back() == '0') formatted.pop_back();
    if (!formatted.empty() && formatted.back() == '.') formatted.pop_back();
    return formatted;
}

void TempoText::set_plain_text_impl(PlainText text) {
    beat_duration_.reset();
    set_xml_text(tempo_xml(text.value));
    if (follow_text_) update_tempo();
}

engrave::Result<void> TempoText::set_tempo_mark(const TempoMark &mark) {
    auto invalid = [](loia::String message) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, loia::move(message)});
    };
    if (mark.dots > max_dots || (mark.relative && mark.relative->dots > max_dots)) return invalid("invalid tempo dots");
    TDuration beat_dur(mark.beat_unit);
    beat_dur.set_dots(mark.dots);
    if (!beat_dur.is_valid() || beat_dur.fraction().is_zero()) return invalid("invalid tempo beat unit");
    if (mark.rate_bpm && mark.relative) return invalid("tempo mark cannot specify both rate_bpm and relative");
    if (mark.rate_bpm && !valid_bpm(*mark.rate_bpm, beat_dur)) return invalid("tempo bpm is out of range for the beat unit");
    TDuration rel_dur;
    if (mark.relative) {
        rel_dur = TDuration(mark.relative->beat_unit);
        rel_dur.set_dots(mark.relative->dots);
        if (!rel_dur.is_valid() || rel_dur.fraction().is_zero()) return invalid("invalid relative tempo beat unit");
    }
    if (mark.display && !engrave::base::is_valid_xml_fragment(mark.display->view()))
        return invalid("tempo display text must be a valid XML fragment");

    loia::String xml;
    if (mark.display) {
        xml = *mark.display;
    } else {
        xml = duration2tempo_text_string(beat_dur);
        if (xml.empty()) return invalid("unsupported tempo beat unit for generated display text");
        if (mark.rate_bpm) {
            xml += " = ";
            xml += format_tempo_bpm(*mark.rate_bpm);
        } else if (mark.relative) {
            const loia::String rel_xml = duration2tempo_text_string(rel_dur);
            if (rel_xml.empty()) return invalid("unsupported relative tempo beat unit for generated display text");
            xml += " = ";
            xml += rel_xml;
        }
    }

    follow_text_ = mark.follow_text;
    set_xml_text(xml);
    beat_duration_ = beat_dur;

    if (mark.rate_bpm) {
        const double factor = beat_dur.fraction().to_double() * 4.0 / 60.0;
        set_tempo(BeatsPerSecond(*mark.rate_bpm * factor));
    } else if (mark.relative) {
        set_relative(rel_dur.fraction().to_double() / beat_dur.fraction().to_double());
    } else if (follow_text_) {
        update_tempo();
    }

    trigger_layout();
    return {};
}

loia::String TempoText::readable_text() const {
    auto text = rich_to_plain(xml_text().view(), score());
    for (const auto &note : metronome_notes) engrave::base::text_ops::replace_in_place(text, note.glyph, note.unicode);
    engrave::base::text_ops::replace_in_place(text, TempoPattern::dot_glyph, ".");
    return text;
}

bool TempoText::update_tempo() {
    auto s = rich_to_plain(xml_text().view(), score());
    // Imported scores can still contain literal Unicode marks.
    for (const auto &note : metronome_notes) engrave::base::text_ops::replace_in_place(s, note.unicode, note.glyph);
    engrave::base::text_ops::replace_in_place(s, ",", ".");
    engrave::base::text_ops::replace_in_place(s, "<sym>space</sym>", " ");
    engrave::base::text_ops::replace_in_place(s, "≒", "=");
    engrave::base::text_ops::replace_in_place(s, "≈", "=");
    engrave::base::text_ops::replace_in_place(s, "~", "=");
    engrave::base::text_ops::replace_in_place(s, "ca.", "");
    engrave::base::text_ops::replace_in_place(s, "c.", "");
    engrave::base::text_ops::replace_in_place(s, "approx.", "");
    const auto text = s.view();
    const TempoPattern *patterns_begin = tempo_patterns;
    const TempoPattern *patterns_end = tempo_patterns + (sizeof(tempo_patterns) / sizeof(tempo_patterns[0]));
    for (const TempoPattern &left : tempo_patterns) {
        const TempoPattern *relative_right = patterns_end;
        for (auto pos = text.find(left.glyph); pos; pos = text.find(left.glyph, *pos + left.glyph.size())) {
            const loia::usize length = left.match(text.substr(*pos));
            if (length == 0) {
                continue;
            }
            auto right = engrave::base::text_ops::trim_ascii_start(text.substr(*pos + length));
            if (right.empty() || right.front() != '=') {
                continue;
            }
            right = engrave::base::text_ops::trim_ascii_start(right.substr(1));
            if (const auto number = tempo_number(right); !number.empty()) {
                const BeatsPerSecond tempo(engrave::base::text_ops::to_double(number) * left.factor);
                if (is_relative_ || tempo != tempo_) {
                    change_property(Pid::TEMPO, PropertyValue(tempo), property_flags(Pid::TEMPO));
                    relative_ = 1.0;
                    is_relative_ = false;
                }
                return true;
            }
            for (const TempoPattern *pattern = patterns_begin; pattern < relative_right; ++pattern) {
                if (pattern->match(right)) {
                    relative_right = pattern;
                    break;
                }
            }
        }
        if (relative_right != patterns_end) {
            relative_ = relative_right->factor / left.factor;
            is_relative_ = true;
            return true;
        }
    }
    return false;
}

loia::Optional<engrave::Diagnostic> TempoText::update_tempo_with_diagnostic() {
    if (!follow_text_ || update_tempo()) return loia::nullopt;
    return engrave::Diagnostic{
        engrave::Severity::WARNING,
        loia::format("Tempo text '{}' could not be parsed as a metronome mark; keeping existing tempo", readable_text()),
    };
}

//---------------------------------------------------------
//   setTempo
//---------------------------------------------------------

void TempoText::set_tempo(BeatsPerSecond v) {
    if (v.val < Constants::min_tempo.val) {
        v = Constants::min_tempo;
    } else if (v.val > Constants::max_tempo.val) {
        v = Constants::max_tempo;
    }
    tempo_ = v;
    relative_ = 1.0;
    is_relative_ = false;
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue TempoText::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLAY: return play_tempo_text_;
        case Pid::TEMPO: return tempo_;
        case Pid::TEMPO_FOLLOW_TEXT: return follow_text_;
        case Pid::TEMPO_ALIGN_RIGHT_OF_REHEARSAL_MARK: return align_right_of_rehearsal_mark_;
        default: return TextBase::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool TempoText::set_property_impl(Pid property_id, const PropertyValue &v) {
    switch (property_id) {
        case Pid::TEXT:
            beat_duration_.reset();
            TextBase::set_property_impl(property_id, v);
            break;
        case Pid::PLAY: set_play_tempo_text(v.to_bool()); break;
        case Pid::TEMPO: set_tempo(v.value<BeatsPerSecond>()); break;
        case Pid::TEMPO_FOLLOW_TEXT: set_follow_text(v.to_bool()); break;
        case Pid::TEMPO_ALIGN_RIGHT_OF_REHEARSAL_MARK: align_right_of_rehearsal_mark_ = v.to_bool(); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue TempoText::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::PLAY: return true;
        case Pid::TEXT_STYLE: return TextStyleType::TEMPO;
        case Pid::TEMPO: return BeatsPerSecond(2.0);
        case Pid::TEMPO_FOLLOW_TEXT: return false;
        case Pid::TEMPO_ALIGN_RIGHT_OF_REHEARSAL_MARK: return true;
        default: return TextBase::property_default_impl(id);
    }
}

} // namespace engrave::score
