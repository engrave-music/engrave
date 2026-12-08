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

// Adapted for the native host from
// webmscore-4.7.5-1 src/converter/internal/compat/notationmeta.cpp
// (mu::converter::NotationMeta, Score* overload and helpers).
//
// The JSON field schema follows upstream. Untyped header text is recognized
// from source font size, alignment and order, without display positions.
// Track descriptions include every InstrumentTrackId and the chord-symbol
// pseudo track.

#include "score_metadata.h"

#include <loia/algo.h>
#include <loia/array.h>
#include <loia/flat_set.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/try.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/audio/score_audio.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/timesig.h"
#include "engraving/style/style.h"
#include "global/realfn.h"
#include "global/types/text_ops.h"

namespace music {
namespace {
using namespace mu::engraving;

loia::StrView bool_to_string(bool b) { return b ? "true" : "false"; }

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

loia::String title_string(const Score *score) {
    loia::String title;
    const Text *text = score->get_text(TextStyleType::TITLE);
    if (text) {
        title = text->plain_text();
    }

    if (title.empty()) {
        title = score->meta_tag("workTitle");
    }

    if (title.empty()) {
        title = recognize_title(score);
    }

    if (title.empty()) {
        title = score->name();
    }

    return title;
}

loia::String title(const Score *score) { return title_string(score); }

// Exactly the character set of the JS regex
// /[\s<>:{}"/\\|?*~.\0\cA-\cZ]+/g. The JS class includes NUL, the control range
// U+0001..U+001A (which also covers TAB/LF/VT/FF/CR), ASCII space, and the
// Unicode WhiteSpace/LineTerminator additions below. U+0085 and U+180E are not
// JS whitespace and are deliberately not matched.
bool is_filename_unsafe(char32_t c) {
    if (c <= 0x1A) {
        return true; // U+0000, U+0001..U+001A
    }

    switch (c) {
        case U' ':
        case U'<':
        case U'>':
        case U':':
        case U'{':
        case U'}':
        case U'"':
        case U'/':
        case U'\\':
        case U'|':
        case U'?':
        case U'*':
        case U'~':
        case U'.': return true;
        default: break;
    }

    if (c < 0x7F) {
        return false;
    }

    return c == 0x00A0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F ||
           c == 0x3000 || c == 0xFEFF;
}

loia::String subtitle(const Score *score) {
    loia::String subtitle;
    const Text *text = score->get_text(TextStyleType::SUBTITLE);
    if (text) {
        subtitle = text->plain_text();
    }

    return subtitle;
}

loia::String composer(const Score *score) {
    loia::String composer;
    const Text *text = score->get_text(TextStyleType::COMPOSER);
    if (text) {
        composer = text->plain_text();
    }

    if (composer.empty()) {
        composer = score->meta_tag("composer");
    }

    if (composer.empty()) {
        composer = recognize_composer(score);
    }

    return composer;
}

loia::String poet(const Score *score) {
    loia::String poet;
    const Text *text = score->get_text(TextStyleType::LYRICIST);
    if (text) {
        poet = text->plain_text();
    }

    if (poet.empty()) {
        poet = score->meta_tag("lyricist");
    }

    return poet;
}

loia::String timesig(const Score *score) {
    loia::usize staves = score->nstaves();
    loia::usize tracks = staves * ::mu::engraving::voices;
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

loia::Pair<int, loia::String> tempo(const Score *score) {
    int tempo = 0;
    loia::String tempo_text;
    for (const Segment *segment = score->first_segment(SegmentType::ALL); segment; segment = segment->next1()) {
        auto annotations = segment->annotations();
        for (const EngravingItem *annotation : annotations) {
            if (annotation && annotation->is_tempo_text()) {
                const TempoText *tt = to_tempo_text(annotation);
                tempo = static_cast<int>(loia::round(tt->tempo().to_bpm().val));
                tempo_text = tt->xml_text();
            }
        }
    }

    return {tempo, tempo_text};
}

bool parse_part_id(loia::StrView text, loia::u64 &value) {
    if (text.empty()) {
        return false;
    }

    loia::u64 parsed = 0;
    for (const char ch : text) {
        if (ch < '0' || ch > '9') {
            return false;
        }

        const loia::u64 digit = static_cast<loia::u64>(ch - '0');
        if (parsed > (loia::max_value<loia::u64>() - digit) / 10) {
            return false;
        }
        parsed = parsed * 10 + digit;
    }

    value = parsed;
    return true;
}

Json track_json(const InstrumentTrackId &id, const MetadataTrack &track) {
    loia::JsonObject json_track = loia::JsonObject::sorted();
    json_track.set("instrumentId", id.instrument_id.view());
    json_track.set("partId", id.part_id.to_string());
    json_track.set("type", track.type);

    // Upstream inserts vendor only for non-Fluid sources. The descriptor
    // carries the actual vendor value; the type check preserves the upstream
    // omission without inventing a vendor for Fluid.
    if (track.vendor && track.type != "fluid_soundfont") {
        json_track.set("vendor", *track.vendor);
    }

    json_track.set("name", track.name);

    // Upstream only adds these keys when they differ from the display name.
    if (track.sound_id && *track.sound_id != track.name) {
        json_track.set("soundId", *track.sound_id);
    }
    if (track.category && *track.category != track.name) {
        json_track.set("category", *track.category);
    }

    return Json(loia::move(json_track));
}

engrave::Result<Json> tracks_json_array(const Score *score, loia::Span<const MetadataTrack> tracks) {
    loia::JsonArray json_tracks_array;
    loia::FlatMap<InstrumentTrackId, Json> sorted_json_tracks;

    for (const MetadataTrack &track : tracks) {
        loia::u64 part_id_value = 0;
        if (!parse_part_id(track.part_id, part_id_value) || part_id_value == 0) {
            return loia::Unexpected(
                engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, loia::format("score_metadata: invalid part id '{}'", track.part_id)});
        }

        const Part *part = nullptr;
        for (const Part *candidate : score->parts()) {
            if (candidate && candidate->id().to_uint64() == part_id_value) {
                part = candidate;
                break;
            }
        }
        if (!part) {
            return loia::Unexpected(
                engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, loia::format("score_metadata: unknown part id '{}'", track.part_id)});
        }

        if (track.instrument_id.empty()) {
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT,
                                                   loia::format("score_metadata: empty instrument id for part '{}'", track.part_id)});
        }

        const InstrumentTrackIdSet ids = part->instrument_track_id_set();
        const auto match = loia::find_if(ids.begin(), ids.end(),
                                         [&track](const InstrumentTrackId &id) { return id.instrument_id == track.instrument_id; });
        if (match == ids.end()) {
            return loia::Unexpected(engrave::Error{
                engrave::ErrorCode::INVALID_ARGUMENT,
                loia::format("score_metadata: unknown instrument id '{}' for part '{}'", track.instrument_id, track.part_id)});
        }

        const auto inserted = sorted_json_tracks.emplace(*match, make_sorted_object());
        if (!inserted.second) {
            return loia::Unexpected(engrave::Error{
                engrave::ErrorCode::INVALID_ARGUMENT,
                loia::format("score_metadata: duplicate track for part '{}' and instrument '{}'", track.part_id, track.instrument_id)});
        }
        inserted.first->second = track_json(*match, track);
    }

    for (auto &entry : sorted_json_tracks) {
        json_tracks_array.push_back(loia::move(entry.second));
    }

    return Json(loia::move(json_tracks_array));
}

Json parts_json_array(const Score *score) {
    loia::JsonArray json_parts_array;
    for (const Part *part : score->parts()) {
        loia::JsonObject json_part = loia::JsonObject::sorted();
        json_part.set("id", part->id().to_string());
        loia::String name = part->long_name();
        muse::text_ops::replace_in_place(name, "\n", "");
        json_part.set("name", name.view());
        int midi_program = part->midi_program();
        json_part.set("program", midi_program);
        json_part.set("instrumentId", part->instrument_id().view());
        json_part.set("instrumentName", part->instrument_name().view());
        json_part.set("lyricCount", part->lyric_count());
        json_part.set("harmonyCount", part->harmony_count());
        json_part.set("hasPitchedStaff", bool_to_string(part->has_pitched_staff()));
        json_part.set("hasTabStaff", bool_to_string(part->has_tab_staff()));
        json_part.set("hasDrumStaff", bool_to_string(part->has_drum_staff()));
        json_part.set("isVisible", bool_to_string(part->show()));
        json_parts_array.push_back(loia::move(json_part));
    }

    return Json(loia::move(json_parts_array));
}

Json page_format_json(const MStyle &style) {
    loia::JsonObject format = loia::JsonObject::sorted();
    // The metadata schema reports whole points rounded from the style dimensions.
    format.set("height", static_cast<int>(loia::round(style.style_d(Sid::PAGE_HEIGHT) * ::mu::engraving::inch)));
    format.set("width", static_cast<int>(loia::round(style.style_d(Sid::PAGE_WIDTH) * ::mu::engraving::inch)));
    format.set("twosided", bool_to_string(style.style_b(Sid::PAGE_TWOSIDED)));

    return Json(loia::move(format));
}

void find_text_by_type(TextStyleType text_style_type, loia::Vec<loia::String> &strings, EngravingItem *element) {
    if (!element || !element->is_text_base()) {
        return;
    }

    const TextBase *text = to_text_base(element);
    if (text->text_style_type() == text_style_type) {
        strings.push_back(text->plain_text());
    }
}

Json type_data_json(Score *score) {
    loia::JsonObject types_data = loia::JsonObject::sorted();
    static constexpr loia::Array<loia::Pair<const char *, TextStyleType>, 4> names_types_list{{
        {"titles", TextStyleType::TITLE},
        {"subtitles", TextStyleType::SUBTITLE},
        {"composers", TextStyleType::COMPOSER},
        {"poets", TextStyleType::LYRICIST},
    }};

    for (const auto &name_type : names_types_list) {
        loia::JsonArray type_data;
        loia::Vec<loia::String> type_text_strings;
        score->scan_elements([&](EngravingItem *item) { find_text_by_type(name_type.second, type_text_strings, item); });
        for (const auto &type_str : type_text_strings) {
            type_data.push_back(type_str.view());
        }
        types_data.set(name_type.first, loia::move(type_data));
    }

    return Json(loia::move(types_data));
}

Json excerpts_json_array(const Score *score) {
    loia::JsonArray json_excerpts_array;

    const MasterScore *master = score->master_score();
    if (!master) {
        return Json(loia::move(json_excerpts_array));
    }

    const auto &excerpts = master->excerpts();
    for (loia::usize i = 0; i < excerpts.size(); ++i) {
        const Excerpt *e = excerpts[i];
        if (!e) {
            continue;
        }

        // Loaders can leave an excerpt entry without an excerpt score. Skip it
        // instead of dereferencing null; the remaining entries keep their
        // original master-list index as "id".
        Score *part = e->excerpt_score();
        if (!part) {
            continue;
        }

        loia::JsonObject json_excerpt = loia::JsonObject::sorted();
        json_excerpt.set("id", static_cast<int>(i));
        json_excerpt.set("title", e->name().view());
        json_excerpt.set("parts", parts_json_array(part));

        json_excerpts_array.push_back(loia::move(json_excerpt));
    }

    return Json(loia::move(json_excerpts_array));
}

Json metadata_tracks_json_array(loia::Span<const ScoreMetadataTrack> tracks) {
    loia::JsonArray json_tracks_array;
    for (const ScoreMetadataTrack &track : tracks) {
        loia::JsonObject json_track = loia::JsonObject::sorted();
        json_track.set("trackId", track.track_id);
        json_track.set("partId", track.part_id);
        json_track.set("instrumentId", track.instrument_id);
        json_track.set("partName", track.part_name);
        json_track.set("name", track.name);
        json_track.set("chordSymbols", track.chord_symbols);
        json_track.set("volumeDb", track.volume_db);
        json_track.set("volume", track.volume_db);
        json_track.set("balance", track.balance);
        json_track.set("solo", track.solo);
        json_track.set("muted", track.muted);
        json_track.set("forceMute", track.force_mute);
        json_tracks_array.push_back(loia::move(json_track));
    }
    return Json(loia::move(json_tracks_array));
}

Json make_score_metadata_json(Score *score, Json json_tracks) {
    loia::JsonObject json = loia::JsonObject::sorted();

    json.set("title", title(score));
    json.set("subtitle", subtitle(score));
    json.set("composer", composer(score));
    json.set("poet", poet(score));
    json.set("mscoreVersion", score->mscore_version().view());
    json.set("fileVersion", score->msc_version());
    json.set("pages", static_cast<int>(score->npages()));
    json.set("measures", static_cast<int>(score->nmeasures()));
    json.set("hasLyrics", bool_to_string(score->has_lyrics()));
    json.set("hasHarmonies", bool_to_string(score->has_harmonies()));
    json.set("keysig", score->keysig());
    json.set("previousSource", score->meta_tag("source").view());
    json.set("timesig", timesig(score));
    json.set("duration", score->duration());
    json.set("lyrics", score->extract_lyrics().view());

    auto tempo_value = tempo(score);
    json.set("tempo", tempo_value.first);
    json.set("tempoText", tempo_value.second);

    json.set("parts", parts_json_array(score));
    json.set("pageFormat", page_format_json(score->style()));
    json.set("textFramesData", type_data_json(score));
    json.set("tracks", loia::move(json_tracks));
    json.set("excerpts", excerpts_json_array(score));

    return Json(loia::move(json));
}
} // namespace

Json score_metadata(mu::engraving::Score *score, loia::Span<const ScoreMetadataTrack> tracks) {
    if (!score) {
        return make_sorted_object();
    }
    return make_score_metadata_json(score, metadata_tracks_json_array(tracks));
}

engrave::Result<Json> score_metadata(mu::engraving::Score *score, loia::Span<const MetadataTrack> tracks) {
    if (!score) {
        if (!tracks.empty()) {
            return loia::Unexpected(
                engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "score_metadata: cannot validate tracks without a score"});
        }
        return make_sorted_object();
    }

    // Validate and build the tracks before doing any other work, so an invalid
    // descriptor cannot produce a partially populated result.
    LOIA_TRY_LET(Json json_tracks, tracks_json_array(score, tracks));
    return make_score_metadata_json(score, loia::move(json_tracks));
}

Json score_metadata(mu::engraving::Score *score) {
    if (!score) {
        return make_sorted_object();
    }
    loia::Vec<ScoreMetadataTrack> tracks;
    const auto infos = score_audio_track_info(score);
    tracks.reserve(infos.size());
    for (loia::usize index = 0; index < infos.size(); ++index) {
        const auto &info = infos[index];
        ScoreMetadataTrack t;
        t.track_id = static_cast<loia::i64>(index);
        t.part_id = info.part_id;
        t.instrument_id = info.instrument_id;
        t.part_name = info.part_name;
        t.name = info.instrument_name;
        t.chord_symbols = info.chord_symbols;
        // No export mix is available here; chord playback is still off.
        t.muted = info.chord_symbols;
        t.force_mute = info.chord_symbols;
        tracks.push_back(loia::move(t));
    }
    return score_metadata(score, loia::Span<const ScoreMetadataTrack>(tracks));
}

loia::String score_title_filename_safe(const mu::engraving::Score *score) {
    if (!score) {
        return loia::String();
    }

    // Work on Unicode code points. UTF-8 is not a fixed-width encoding, so a
    // byte-wise character class would corrupt multibyte text (and would also
    // be unable to match U+FEFF, U+2028, etc. correctly).
    const loia::String input = title_string(score);
    loia::String output;
    output.reserve(input.size());

    bool in_replacement_run = false;
    for (const auto step : loia::utf8::codepoints(input.view())) {
        if (is_filename_unsafe(step.cp)) {
            if (!in_replacement_run) {
                output.push_back('_');
                in_replacement_run = true;
            }
        } else {
            loia::utf8::append(output, step.cp);
            in_replacement_run = false;
        }
    }

    if (output.empty()) {
        return loia::String();
    }

    return output;
}

loia::String score_title(const mu::engraving::Score *score) {
    if (!score) {
        return loia::String();
    }

    return title_string(score);
}
} // namespace music
