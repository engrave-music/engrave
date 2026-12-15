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

module engrave.api.internal;

import loia;
import engrave.score.dom;

// Adapted for the native host from
// webmscore-4.7.5-1 src/converter/internal/compat/notationmeta.cpp
// (mu::converter::NotationMeta, Score* overload and helpers).
//
// Untyped header text is recognized from source font size, alignment and order,
// without display positions.

using namespace engrave::score;

namespace engrave::runtime {
namespace {

bool should_try_recognize_text(const Text *text) {
    const TextStyleType type = text->text_style_type();
    if (type == TextStyleType::DEFAULT || type == TextStyleType::FRAME) {
        return true;
    }

    return static_cast<int>(type) >= static_cast<int>(TextStyleType::USER1) &&
           static_cast<int>(type) <= static_cast<int>(TextStyleType::USER12);
}

loia::String recognize_title(const Score *score) {
    const MeasureBase *mb = score->first();
    if (!mb || !mb->is_v_box()) {
        return {};
    }

    const Text *title_text = nullptr;
    double max_font_size = loia::min_positive<double>();

    for (const EngravingItem *item : mb->el()) {
        if (!item || !item->is_text()) {
            continue;
        }

        const Text *text = to_text(item);
        if (!should_try_recognize_text(text)) {
            continue;
        }

        // Equal-size candidates keep the first source header entry.
        if (text->size() <= max_font_size) continue;

        title_text = text;
        max_font_size = text->size();
    }

    return title_text ? title_text->plain_text() : loia::String();
}

loia::String recognize_composer(const Score *score) {
    const MeasureBase *mb = score->first();
    if (!mb || !mb->is_v_box()) {
        return {};
    }

    // Explicit style and metadata tags take priority. For untyped header text,
    // use the first right-aligned source entry rather than rendered X/bbox.
    for (const EngravingItem *item : mb->el()) {
        if (!item || !item->is_text()) continue;
        const Text *text = to_text(item);
        if (should_try_recognize_text(text) && text->align().horizontal == AlignH::RIGHT) return text->plain_text();
    }
    return {};
}

loia::String title(const Score *score) {
    loia::String value;
    const Text *text = score->get_text(TextStyleType::TITLE);
    if (text) {
        value = text->plain_text();
    }

    if (value.empty()) {
        value = score->meta_tag("workTitle");
    }

    if (value.empty()) {
        value = recognize_title(score);
    }

    if (value.empty()) {
        value = score->name();
    }

    return value;
}

loia::String subtitle(const Score *score) {
    loia::String value;
    const Text *text = score->get_text(TextStyleType::SUBTITLE);
    if (text) {
        value = text->plain_text();
    }

    return value;
}

loia::String composer(const Score *score) {
    loia::String value;
    const Text *text = score->get_text(TextStyleType::COMPOSER);
    if (text) {
        value = text->plain_text();
    }

    if (value.empty()) {
        value = score->meta_tag("composer");
    }

    if (value.empty()) {
        value = recognize_composer(score);
    }

    return value;
}

loia::String poet(const Score *score) {
    loia::String value;
    const Text *text = score->get_text(TextStyleType::LYRICIST);
    if (text) {
        value = text->plain_text();
    }

    if (value.empty()) {
        value = score->meta_tag("lyricist");
    }

    return value;
}

loia::String timesig(const Score *score) {
    loia::usize staves = score->nstaves();
    loia::usize tracks = staves * ::engrave::score::voices;
    const Segment *time_sig_segment = score->first_segment(SegmentType::TIME_SIG);
    if (!time_sig_segment) {
        return {};
    }

    loia::String time_sig;
    const EngravingItem *element = nullptr;
    for (loia::usize track = 0; track < tracks; ++track) {
        element = time_sig_segment->element(track);
        if (element) {
            break;
        }
    }

    if (element && element->is_time_sig()) {
        const TimeSig *ts = to_time_sig(element);
        time_sig = loia::format("{}/{}", ts->numerator(), ts->denominator());
    }

    return time_sig;
}
} // namespace

ScoreSummary score_summary(const engrave::score::Score &score) {
    return ScoreSummary{
        .title = title(&score),
        .subtitle = subtitle(&score),
        .composer = composer(&score),
        .poet = poet(&score),
        .timesig = timesig(&score),
        .mscore_version = score.mscore_version(),
        .file_version = score.msc_version(),
        .measures = static_cast<int>(score.nmeasures()),
        .keysig = score.keysig(),
        .duration = score.duration(),
    };
}
} // namespace engrave::runtime
