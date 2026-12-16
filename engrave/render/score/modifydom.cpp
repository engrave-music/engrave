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

using namespace engrave::score;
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
                const ChordRest *cr = segment.cr(t);
                if (!cr) {
                    continue;
                }

                auto create_stems = [&ctx](const Chord *chord) {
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
                    const Chord *chord = to_chord(cr);

                    for (const Chord *c : chord->grace_notes()) {
                        create_stems(c);
                    }

                    create_stems(chord); // create stems needed to calculate spacing
                    // stem direction can change later during beam processing
                }
            }
        }
    }
}

namespace {
struct RenderedBoundarySegmentMoves {
    loia::Vec<const Segment *> remove;
    loia::Vec<const Segment *> to_next;
    loia::Vec<const Segment *> to_current;
};

// Mirrors boundary_segment_moves(..., true) for const Measure until Wave 5 flips dom_infra_harmony.cppm.
RenderedBoundarySegmentMoves rendered_boundary_segment_moves(const Measure &measure, const Measure &next) {
    RenderedBoundarySegmentMoves moves;
    const auto &score = *measure.score();
    const auto &style = score.style();
    const bool before = (measure.repeat_end() && style.style_b(Sid::CHANGES_BEFORE_BARLINE_REPEATS)) ||
                        (measure.repeat_jump() && style.style_b(Sid::CHANGES_BEFORE_BARLINE_OTHER_JUMPS));
    const auto measures = before ? find_following_repeat_measures(&measure, true) : loia::Vec<Measure *>{};
    auto change_applies_to_repeat_and_continuation = [&](const Segment &seg) -> bool {
        for (const Measure *repeat_measure : measures) {
            if (repeat_measure == &next) {
                continue;
            }
            const Fraction start_tick = repeat_measure->tick();
            for (staff_idx_t staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
                const Staff *staff = score.staff(staff_idx);

                if (seg.is_key_sig_type()) {
                    const Key continuation_key = staff->rendered_key(seg.tick());
                    const Key repeat_key = staff->rendered_key(start_tick);
                    const Key key_before_continuation = staff->rendered_key(seg.tick() - Fraction::eps());
                    return key_before_continuation != continuation_key && continuation_key == repeat_key;
                }

                if (seg.is_time_sig_type()) {
                    const TimeSig *continuation_time_sig = staff->rendered_time_sig(seg.tick());
                    const TimeSig *repeat_time_sig = staff->rendered_time_sig(start_tick);
                    const TimeSig *time_sig_before_continuation = staff->rendered_time_sig(seg.tick() - Fraction::eps());
                    return continuation_time_sig && repeat_time_sig && time_sig_before_continuation &&
                           time_sig_before_continuation->sig() != continuation_time_sig->sig() &&
                           continuation_time_sig->sig() == repeat_time_sig->sig();
                }

                if (seg.is_clef_type()) {
                    const ClefType continuation_clef = staff->rendered_clef(seg.tick());
                    const ClefType repeat_clef = staff->rendered_clef(start_tick);
                    const ClefType clef_before_continuation = staff->rendered_clef(seg.tick() - Fraction::eps());
                    if (clef_before_continuation != continuation_clef && continuation_clef == repeat_clef) {
                        return true;
                    }
                }
            }
        }
        return false;
    };

    const auto clef_position = [](const auto &elements) {
        for (const auto *item : elements) {
            if (item && item->is_clef()) {
                const auto pos = to_clef(item)->clef_to_barline_position();
                if (pos != ClefToBarlinePosition::AUTO) return pos;
            }
        }
        return ClefToBarlinePosition::AUTO;
    };
    const auto inspect = [&](const Segment &seg, bool current) {
        if (seg.tick() != (current ? measure.end_tick() : next.tick())) return;
        const bool clef = seg.is_clef_type();
        bool belongs_here;
        if (clef) {
            const auto pos = clef_position(seg.effective_elements());
            belongs_here =
                pos == ClefToBarlinePosition::BEFORE ||
                (pos == ClefToBarlinePosition::AUTO && (!measure.repeat_end() || style.style_b(Sid::PLACE_CLEFS_BEFORE_REPEATS) ||
                                                        (before && change_applies_to_repeat_and_continuation(seg))));
        } else {
            if ((!seg.is_key_sig_type() && !seg.is_time_sig_type()) || seg.header() || seg.trailer()) return;
            belongs_here = before && change_applies_to_repeat_and_continuation(seg);
        }
        if (current == belongs_here) return;
        if (!clef) {
            const auto &target = current ? next : measure;
            const auto tick = current ? Fraction(0, 1) : measure.ticks();
            if (target.rendered().find_segment_r(seg.segment_type(), tick)) {
                moves.remove.push_back(&seg);
                return;
            }
        }
        (current ? moves.to_next : moves.to_current).push_back(&seg);
    };
    for (const auto *seg : measure.rendered()) inspect(*seg, true);
    for (const auto *seg : next.rendered()) inspect(*seg, false);
    return moves;
}
} // namespace

void ModifyDom::sort_measure_segments(const Measure *measure, LayoutContext &ctx) {
    measure = measure->covering_mm_rest_or_this();

    const auto *next_mb = measure ? measure->next_mm() : nullptr;
    if (!next_mb || !next_mb->is_measure()) return;
    const auto *next_measure = to_measure(next_mb);
    const auto moves = rendered_boundary_segment_moves(*measure, *next_measure);

    auto &store = ctx.mut_layout_data();
    const auto suppress = [&ctx, &store](const Segment *segment) {
        ctx.mut_ldata(segment)->suppressed = true;
        segment->set_enabled(false, store);
    };
    const auto relocate = [&](const Segment *segment, const Measure *destination, const Fraction &tick) {
        const auto *target = destination->get_rendered_segment_r(segment->segment_type(), tick, store);
        for (const auto *item : segment->effective_elements()) {
            if (!item) continue;
            // MMR copies map back to the authored item, never to another clone.
            const EngravingItem *source = item;
            if (item->is_layout_copy()) {
                const auto *underlying =
                    segment->rtick().is_zero() ? segment->measure()->mm_rest_first() : segment->measure()->mm_rest_last();
                if (underlying) {
                    const auto *original = underlying->find_segment_r(segment->segment_type(),
                                                                      segment->rtick().is_zero() ? Fraction(0, 1) : underlying->ticks());
                    if (original && original->element(item->track())) source = original->element(item->track());
                }
            }
            target->add_display_copy(*source, store);
        }
        suppress(segment);
    };
    for (const auto *segment : moves.remove) suppress(segment);
    for (const auto *segment : moves.to_next) relocate(segment, next_measure, Fraction(0, 1));
    for (const auto *segment : moves.to_current) relocate(segment, measure, measure->ticks());
    measure->rebuild_rendered_segments(store);
    next_measure->rebuild_rendered_segments(store);
}
