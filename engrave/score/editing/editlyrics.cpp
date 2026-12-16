// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {

engrave::Result<Lyrics *> EditLyrics::insert(ChordRest &cr, const LyricSpec &spec) {
    auto verse = select_verse(cr, spec);
    if (!verse) return loia::Unexpected(loia::move(verse.error()));
    return insert_at(cr, spec, *verse);
}

engrave::Result<int> EditLyrics::select_verse(ChordRest &cr, const LyricSpec &spec) {
    if (spec.xml_text.empty()) return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "a lyric needs text"});
    if (spec.verse && (*spec.verse < 0 || *spec.verse >= max_verses))
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "lyric verse must be in 1..64 (0..63 internally)"});
    if (spec.melisma.numerator64() < 0 || spec.melisma.denominator64() <= 0)
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "melisma must be a nonnegative fraction"});
    if (cr.is_grace())
        return loia::Unexpected(
            engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "lyrics must be anchored to a principal chord or rest, not a grace chord"});

    loia::Array<bool, max_verses> occupied{};
    for (const auto *link : cr.link_list()) {
        if (!link->is_chord_rest()) continue;
        for (const auto *existing : to_chord_rest(link)->lyrics()) {
            const int number = existing->verse();
            if (number >= 0 && number < max_verses) occupied[number] = true;
        }
    }
    int number = spec.verse.value_or(0);
    if (spec.verse && occupied[number])
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "the lyric verse is already occupied"});
    while (number < max_verses && occupied[number]) ++number;
    if (number == max_verses)
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "all 64 lyric verses are occupied"});

    return number;
}

Lyrics *EditLyrics::insert_at(ChordRest &cr, const LyricSpec &spec, int number) {
    auto *lyric = Factory::create_lyrics(&cr);
    lyric->set_track(cr.track());
    lyric->set_property(Pid::VERSE, number);
    lyric->set_property(Pid::SYLLABIC, int(spec.syllabic));
    // A fresh lyric already has zero ticks. Setting the property schedules melisma cleanup.
    if (spec.melisma.is_not_zero()) lyric->set_property(Pid::LYRIC_TICKS, spec.melisma);
    lyric->set_xml_text(engrave::base::text_ops::from_utf8(spec.xml_text));
    for (const auto &setting : spec.props) {
        if (setting.pid == Pid::VERSE) continue;
        const PropertyFlags flags = lyric->property_flags(setting.pid);
        lyric->set_property(setting.pid, setting.value);
        lyric->set_property_flags(setting.pid, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
    }
    cr.score()->add_element_linked(lyric);
    return lyric;
}

} // namespace engrave::score
