module;
#include "engrave/base/macros/global.h"

module engrave.engraving.playback;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :metaparsers;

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
using namespace engrave::base;
using namespace engrave::base::mpe;

namespace {
engrave::base::mpe::ArticulationType articulation_from_play_tech_type(const PlayingTechniqueType technique) {
    switch (technique) {
        case PlayingTechniqueType::NATURAL: return engrave::base::mpe::ArticulationType::STANDARD;
        case PlayingTechniqueType::PIZZICATO: return engrave::base::mpe::ArticulationType::PIZZICATO;
        case PlayingTechniqueType::OPEN: return engrave::base::mpe::ArticulationType::OPEN;
        case PlayingTechniqueType::MUTE: return engrave::base::mpe::ArticulationType::MUTE;
        case PlayingTechniqueType::TREMOLO: return engrave::base::mpe::ArticulationType::TREMOLO64TH;
        case PlayingTechniqueType::DETACHE: return engrave::base::mpe::ArticulationType::DETACHE;
        case PlayingTechniqueType::MARTELE: return engrave::base::mpe::ArticulationType::MARTELE;
        case PlayingTechniqueType::COL_LEGNO: return engrave::base::mpe::ArticulationType::COL_LEGNO;
        case PlayingTechniqueType::SUL_PONTICELLO: return engrave::base::mpe::ArticulationType::SUL_PONT;
        case PlayingTechniqueType::SUL_TASTO: return engrave::base::mpe::ArticulationType::SUL_TASTO;
        case PlayingTechniqueType::DISTORTION: return engrave::base::mpe::ArticulationType::DISTORTION;
        case PlayingTechniqueType::OVERDRIVE: return engrave::base::mpe::ArticulationType::OVERDRIVE;
        case PlayingTechniqueType::HARMONICS: return engrave::base::mpe::ArticulationType::HARMONIC;
        case PlayingTechniqueType::JAZZ_TONE: return engrave::base::mpe::ArticulationType::JAZZ_TONE;
        case PlayingTechniqueType::VIBRATO: return engrave::base::mpe::ArticulationType::VIBRATO;
        case PlayingTechniqueType::LEGATO: return engrave::base::mpe::ArticulationType::LEGATO;
        case PlayingTechniqueType::HANDBELLS_SWING: return engrave::base::mpe::ArticulationType::SWING;
        case PlayingTechniqueType::HANDBELLS_SWING_UP: return engrave::base::mpe::ArticulationType::SWING;
        case PlayingTechniqueType::HANDBELLS_SWING_DOWN: return engrave::base::mpe::ArticulationType::SWING;
        case PlayingTechniqueType::HANDBELLS_ECHO1: return engrave::base::mpe::ArticulationType::ECHO;
        case PlayingTechniqueType::HANDBELLS_ECHO2: return engrave::base::mpe::ArticulationType::ECHO;
        case PlayingTechniqueType::HANDBELLS_LV: return engrave::base::mpe::ArticulationType::PEDAL;
        case PlayingTechniqueType::HANDBELLS_DAMP: return engrave::base::mpe::ArticulationType::STANDARD;
        case PlayingTechniqueType::HANDBELLS_R: return engrave::base::mpe::ArticulationType::RING;
        case PlayingTechniqueType::UNDEFINED: return engrave::base::mpe::ArticulationType::UNDEFINED;
    }

    return engrave::base::mpe::ArticulationType::UNDEFINED;
}
} // namespace

void NoteArticulationsParser::build_note_articulation_map(const Note *note, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    if (!note || !ctx.is_valid()) {
        LOGE() << "Unable to render playback events of invalid note";
        return;
    }

    parse(note, ctx, result);

    if (result.empty()) {
        append_articulation_data({mpe::ArticulationType::STANDARD, (*ctx.profile)->pattern_ptr(mpe::ArticulationType::STANDARD),
                                  ctx.nominal_timestamp, ctx.nominal_duration, 0, 0},
                                 result);
    }

    result.pre_calculate_average_data();
}

void NoteArticulationsParser::do_parse(const EngravingItem *item, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    IF_ASSERT_FAILED(item->is_note()) { return; }

    const Note *note = to_note(item);

    if (!note || !note->play()) {
        return;
    }

    parse_playing_technique(ctx, note->track(), result);
    parse_ghost_note(note, ctx, result);
    parse_note_head(note, ctx, result);
    parse_symbols(note, ctx, result);
    parse_laissez_vibrer(note, ctx, result);
    parse_spanners(note, ctx, result);
}

ArticulationType NoteArticulationsParser::articulation_type_by_notehead_group(const NoteHeadGroup notehead_group) {
    switch (notehead_group) {
        case NoteHeadGroup::HEAD_CROSS: return mpe::ArticulationType::CROSS_NOTE;

        case NoteHeadGroup::HEAD_CIRCLED_LARGE:
        case NoteHeadGroup::HEAD_CIRCLED: return mpe::ArticulationType::CIRCLE_NOTE;

        case NoteHeadGroup::HEAD_XCIRCLE: return mpe::ArticulationType::CIRCLE_CROSS_NOTE;

        case NoteHeadGroup::HEAD_TRIANGLE_DOWN: return mpe::ArticulationType::TRIANGLE_DOWN_NOTE;
        case NoteHeadGroup::HEAD_TRIANGLE_UP: return mpe::ArticulationType::TRIANGLE_UP_NOTE;

        case NoteHeadGroup::HEAD_DIAMOND:
        case NoteHeadGroup::HEAD_DIAMOND_OLD: return mpe::ArticulationType::DIAMOND_NOTE;

        case NoteHeadGroup::HEAD_PLUS: return mpe::ArticulationType::PLUS_NOTE;

        case NoteHeadGroup::HEAD_SLASH: return mpe::ArticulationType::SLASH_NOTE;

        case NoteHeadGroup::HEAD_SLASHED1: return mpe::ArticulationType::SLASHED_FORWARDS_NOTE;

        case NoteHeadGroup::HEAD_SLASHED2: return mpe::ArticulationType::SLASHED_BACKWARDS_NOTE;

        case NoteHeadGroup::HEAD_DO: return mpe::ArticulationType::TRIANGLE_UP_NOTE;

        case NoteHeadGroup::HEAD_RE: return mpe::ArticulationType::MOON_NOTE;

        case NoteHeadGroup::HEAD_FA: return mpe::ArticulationType::TRIANGLE_RIGHT_NOTE;

        case NoteHeadGroup::HEAD_LA: return mpe::ArticulationType::SQUARE_NOTE;

        case NoteHeadGroup::HEAD_TI: return mpe::ArticulationType::TRIANGLE_ROUND_DOWN_NOTE;

        default: return mpe::ArticulationType::UNDEFINED;
    }
}

void NoteArticulationsParser::parse_playing_technique(const RenderingContext &ctx, const track_idx_t track_idx,
                                                      mpe::ArticulationMap &result, bool sustain_allowed) {
    const int chord_pos_tick_with_offset = ctx.nominal_position_start_tick + ctx.position_tick_offset;
    const loia::Pair<timestamp_t, PlayingTechniqueType> tech =
        (*ctx.playback_ctx)->playing_technique(track_idx, chord_pos_tick_with_offset);
    if (tech.second == PlayingTechniqueType::HANDBELLS_LV && !sustain_allowed) {
        return;
    }

    const mpe::ArticulationType articulation_type = articulation_from_play_tech_type(tech.second);
    if (articulation_type == ArticulationType::STANDARD || articulation_type == ArticulationType::UNDEFINED) {
        return;
    }

    const auto &pattern = (*ctx.profile)->pattern_ptr(articulation_type);
    if (!pattern || (*pattern)->empty()) {
        return;
    }

    timestamp_t timestamp = ctx.nominal_timestamp;
    duration_t duration = ctx.nominal_duration;

    if (tech.second == PlayingTechniqueType::HANDBELLS_LV) {
        const timestamp_t damp_time =
            (*ctx.playback_ctx)
                ->find_playing_technique_timestamp(track_idx, PlayingTechniqueType::HANDBELLS_DAMP, chord_pos_tick_with_offset);
        timestamp = tech.first;
        duration = damp_time > 0 ? damp_time - timestamp : mpe::infinite_duration;
    }

    append_articulation_data({articulation_type, pattern, timestamp, duration, 0, 0}, result);
}

void NoteArticulationsParser::parse_ghost_note(const Note *note, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    // Explicit ghosts use NoteAttack across all instruments. Applying the
    // profile as well would attenuate them a second time on keyboards.
    if (note->ghost() || !note->parenthesis_info()) {
        return;
    }

    append_articulations({mpe::ArticulationType::GHOST_NOTE}, ctx, result);
}

void NoteArticulationsParser::parse_note_head(const Note *note, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    mpe::ArticulationType type_by_note_head_group = articulation_type_by_notehead_group(note->head_group());

    if (type_by_note_head_group != mpe::ArticulationType::UNDEFINED) {
        append_articulations({type_by_note_head_group}, ctx, result);
    } else {
        // Stem orientation is visual; playback uses the canonical source head.
        SymId sym_id = note->note_head(1);
        ArticulationTypeSet types = SymbolsMetaParser::symbol_to_articulations(sym_id);
        append_articulations(types, ctx, result);
    }
}

void NoteArticulationsParser::parse_symbols(const Note *note, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    for (const EngravingItem *item : note->el()) {
        if (item && item->is_symbol()) {
            ArticulationTypeSet types = SymbolsMetaParser::symbol_to_articulations(to_symbol(item)->sym());
            append_articulations(types, ctx, result);
        }
    }
}

void NoteArticulationsParser::parse_laissez_vibrer(const Note *note, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    const LaissezVib *laissez_vib = note->laissez_vib();
    if (!laissez_vib || !laissez_vib->play_spanner()) {
        return;
    }

    const auto &pattern = (*ctx.profile)->pattern_ptr(mpe::ArticulationType::LAISSEZ_VIBRER);
    if (!pattern || (*pattern)->empty()) {
        return;
    }

    const Measure *note_measure = note->find_measure();
    if (!note_measure) {
        return;
    }

    const Measure *next_measure = note_measure->next_measure();
    const Fraction end_tick = next_measure ? next_measure->end_tick() : note_measure->end_tick();
    const timestamp_t end_time = timestamp_from_ticks(ctx.score, end_tick.ticks() + ctx.position_tick_offset);

    append_articulation_data(
        mpe::ArticulationMeta(mpe::ArticulationType::LAISSEZ_VIBRER, pattern, ctx.nominal_timestamp, end_time - ctx.nominal_timestamp),
        result);
}

void NoteArticulationsParser::parse_spanners(const Note *note, const RenderingContext &ctx, mpe::ArticulationMap &result) {
    for (const Spanner *spanner : note->spanner_for()) {
        int spanner_from = spanner->tick().ticks();
        int spanner_to = spanner_from + loia::abs(spanner->ticks().ticks());
        int spanner_duration_ticks = spanner_to - spanner_from;

        if (spanner_duration_ticks == 0) {
            spanner_duration_ticks = ctx.nominal_duration_ticks;
        }

        auto spanner_tn_d =
            timestamp_and_duration_from_start_and_duration_ticks(ctx.score, spanner_from, spanner_duration_ticks, ctx.position_tick_offset);

        RenderingContext spanner_context = ctx;
        spanner_context.nominal_timestamp = spanner_tn_d.timestamp;
        spanner_context.nominal_duration = spanner_tn_d.duration;
        spanner_context.nominal_position_start_tick = spanner_from;
        spanner_context.nominal_duration_ticks = spanner_duration_ticks;

        SpannersMetaParser::parse(spanner, spanner_context, result);
    }
}

void NoteArticulationsParser::append_articulations(const mpe::ArticulationTypeSet &types, const RenderingContext &ctx,
                                                   mpe::ArticulationMap &result) {
    for (mpe::ArticulationType type : types) {
        if (type == mpe::ArticulationType::UNDEFINED) {
            continue;
        }

        const auto &pattern = (*ctx.profile)->pattern_ptr(type);
        if (!pattern || (*pattern)->empty()) {
            continue;
        }

        append_articulation_data(mpe::ArticulationMeta(type, pattern, ctx.nominal_timestamp, ctx.nominal_duration), result);
    }
}
