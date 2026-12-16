module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import :system;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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

using namespace engrave::score::rendering::score;

void ModifyDom::create_stems(const Measure *measure, LayoutContext &ctx) {
    const DomAccessor &dom = ctx.dom();
    for (staff_idx_t staff_idx = 0; staff_idx < dom.nstaves(); ++staff_idx) {
        const Staff *staff = dom.staff(staff_idx);
        if (!staff->layout_show()) {
            continue;
        }

        track_idx_t start_track = staff_idx * ::engrave::score::voices;
        track_idx_t end_track = start_track + ::engrave::score::voices;

        for (const Segment &segment : measure->segments()) {
            if (!segment.is_just_type(SegmentType::CHORD_REST)) {
                continue;
            }

            for (track_idx_t t = start_track; t < end_track; ++t) {
                ChordRest *cr = segment.cr(t);
                if (!cr) {
                    continue;
                }

                auto create_stems = [&ctx](Chord *chord) {
                    if (!chord->should_have_stem()) {
                        const bool had_artifacts = chord->stem() || chord->hook() || chord->stem_slash();
                        if (chord->has_layout_data()) {
                            ctx.mut_ldata(chord)->stem.reset();
                            ctx.mut_ldata(chord)->hook.reset();
                            ctx.mut_ldata(chord)->stem_slash.reset();
                        }
                        if (had_artifacts) {
                            ChordLayout::refresh_shape(ctx.mut_layout_data(), chord);
                        }
                        return;
                    }

                    if (!chord->stem()) {
                        auto &stem = ctx.mut_ldata(chord)->stem.emplace();
                        stem.track = chord->track();
                        apply_stem_overrides(*chord, stem);
                    }
                };

                if (cr->is_chord()) {
                    Chord *chord = to_chord(cr);

                    for (Chord *c : chord->grace_notes()) {
                        create_stems(c);
                    }

                    create_stems(chord); // create stems needed to calculate spacing
                    // stem direction can change later during beam processing
                }
            }
        }
    }
}

void ModifyDom::sort_measure_segments(Measure *measure, LayoutContext &ctx) {
    measure = measure->covering_mm_rest_or_this();

    auto *next_mb = measure ? measure->next_mm() : nullptr;
    if (!next_mb || !next_mb->is_measure()) return;
    auto *next_measure = to_measure(next_mb);
    const auto moves = boundary_segment_moves(*measure, *next_measure, true);

    const auto suppress = [&ctx](Segment *segment) {
        ctx.mut_ldata(segment)->suppressed = true;
        segment->set_enabled(false);
    };
    const auto relocate = [&](Segment *segment, Measure *destination, const Fraction &tick) {
        auto *target = destination->get_rendered_segment_r(segment->segment_type(), tick);
        for (auto *item : segment->effective_elements()) {
            if (!item) continue;
            // MMR copies map back to the authored item, never to another clone.
            const EngravingItem *source = item;
            if (item->is_layout_copy()) {
                auto *underlying = segment->rtick().is_zero() ? segment->measure()->mm_rest_first() : segment->measure()->mm_rest_last();
                if (underlying) {
                    auto *original = underlying->find_segment_r(segment->segment_type(),
                                                                segment->rtick().is_zero() ? Fraction(0, 1) : underlying->ticks());
                    if (original && original->element(item->track())) source = original->element(item->track());
                }
            }
            target->add_display_copy(*source);
        }
        suppress(segment);
    };
    for (auto *segment : moves.remove) suppress(segment);
    for (auto *segment : moves.to_next) relocate(segment, next_measure, Fraction(0, 1));
    for (auto *segment : moves.to_current) relocate(segment, measure, measure->ticks());
    measure->rebuild_rendered_segments();
    next_measure->rebuild_rendered_segments();
}
