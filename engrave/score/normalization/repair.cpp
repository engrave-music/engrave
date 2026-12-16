// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

using namespace engrave::score;

namespace {

void normalize_grace_tracks(Measure *measure, const Score &dom) {
    for (staff_idx_t staff_idx = 0; staff_idx < dom.nstaves(); ++staff_idx) {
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

                if (cr->is_chord()) {
                    Chord *chord = to_chord(cr);
                    loia::usize grace_index = 0;
                    for (Chord *c : chord->grace_notes()) {
                        c->set_grace_index(grace_index++);
                        c->set_track(t);
                    }
                }
            }
        }
    }
}

void remove_and_add_begin_segments(Measure *measure) {
    // Avoid removing and reinserting an already ordered prefix. Besides
    // invalidating geometry, these would be real signature membership writes.
    bool ordered = true;
    const Segment *previous = nullptr;
    for (const Segment &seg : measure->segments()) {
        if (!seg.rtick().is_zero()) break;
        if (previous &&
            (seg.goes_before(previous) || (seg.segment_type() == previous->segment_type() && seg.is_type(SegmentType::BAR_LINE_TYPES)))) {
            ordered = false;
            break;
        }
        previous = &seg;
    }
    if (ordered) return;

    loia::Vec<Segment *> segs_to_sort;
    for (Segment &seg : measure->segments()) {
        if (seg.rtick() != Fraction(0, 1) || seg.is_chord_rest_type() || seg.is_end_bar_line_type()) {
            continue;
        }

        segs_to_sort.push_back(&seg);
    }

    // Re-add the segments. They will be placed in their correct positions
    for (Segment *seg : segs_to_sort) {
        measure->segments().remove(seg);
    }
    for (Segment *seg : segs_to_sort) {
        measure->add(seg);
    }
}

void normalize_segments(Measure *measure, Score &score) {
    auto *next_mb = measure ? measure->next() : nullptr;
    if (!next_mb || !next_mb->is_measure()) return;
    auto *next_measure = to_measure(next_mb);
    const auto moves = boundary_segment_moves(*measure, *next_measure, false);

    for (const Segment *seg : moves.remove) {
        // Don't add duplicate segs to a measure
        score.remove_element_tracked(score.resolve(SegmentId{seg->dom_id()}));
    }

    for (const Segment *seg : moves.to_next) {
        Segment *mut_seg = score.resolve(SegmentId{seg->dom_id()});
        mutate_segment_end_of_measure_change(*mut_seg, false);
        mutate_reparent_segment(mut_seg, next_measure, Fraction(0, 1));
    }

    for (const Segment *seg : moves.to_current) {
        Segment *mut_seg = score.resolve(SegmentId{seg->dom_id()});
        mutate_segment_end_of_measure_change(*mut_seg, true);
        mutate_reparent_segment(mut_seg, measure, measure->ticks());
    }

    // Check end of measure changes for top and underlying measures
    measure->check_end_of_measure_change();

    // Sort segments at start of next measure
    remove_and_add_begin_segments(next_measure);

    // Sort segments at start of first measure
    Measure *prev_measure = measure->prev_measure();
    if (prev_measure && prev_measure == score.first_measure()) {
        remove_and_add_begin_segments(prev_measure);
    }
}

} // namespace

Fraction engrave::score::normalize_lyric_ticks(Lyrics &lyrics) {
    // Cleanup must see the original melisma duration before tick repair can
    // clear it; it also converts BEGIN/MIDDLE syllables to SINGLE/END.
    if (lyrics.need_remove_invalid_segments()) lyrics.remove_invalid_segments();
    Lyrics *item = &lyrics;
    auto is_end_melisma = [item]() { return item->ticks().is_not_zero(); };

    Fraction lyrics_line_ticks = Lyrics::temp_melisma_ticks;

    // Update the end tick
    if (is_end_melisma()) {
        const track_idx_t track = item->track();

        const Segment *const start_segment = item->segment();
        const Fraction start_tick = start_segment->tick();

        // if lyrics has a temporary one-chord melisma, interpret as 0 ticks (just its own chord)
        Fraction item_end_tick = item->ticks() == Lyrics::temp_melisma_ticks ? start_tick : item->end_tick();
        Fraction end_tick = item_end_tick;

        const Segment *end_segment = start_segment;
        while (end_segment && end_segment->tick() < end_tick) {
            end_segment = end_segment->next_cr(track, true);
        }
        if (!end_segment) {
            // user probably deleted measures at end of score, leaving this melisma too long
            // set endSegment to last segment and reset lyricsEndTick to trigger FIXUP code below
            end_segment = item->score()->last_segment();
            end_tick = Fraction(-1, 1);
        }

        if (!end_segment) return Fraction(0, 1);
        EngravingItem *end_segment_element = end_segment->element(track);
        if (end_segment->tick() == end_tick && end_segment_element && end_segment_element->is_chord()) {
            // everything is OK if we have reached a chord at right tick on right track
            // advance to next CR after duration of note, or last segment if no next CR
            const Segment *end_chord_seg = end_segment;
            const Chord *end_chord = to_chord(end_segment_element);

            end_segment = end_chord_seg->next_cr(track, false);

            if (!end_segment || end_segment->tick() > end_chord->end_tick()) {
                end_segment = end_chord_seg;
                while (end_segment && end_segment->tick() < end_chord->end_tick()) {
                    end_segment = end_segment->next_cr(engrave::base::nidx, true);
                }
            }
        } else {
            // FIXUP - lyrics tick count not valid
            // this happens if edits to score have removed the original end segment
            // so let's fix it here
            // endSegment is already pointing to segment past endTick (or to last segment)
            // we should shorten the lyrics tick count to make this work
            const Segment *ns = end_segment;
            const Segment *ps = end_segment->prev1(SegmentType::CHORD_REST);
            while (ps && ps != start_segment) {
                EngravingItem *pe = ps->element(track);
                // we're looking for an actual chord on this track
                if (pe && pe->is_chord()) {
                    break;
                }
                end_segment = ps;
                ps = ps->prev1(SegmentType::CHORD_REST);
            }

            if (!ps || ps == start_segment) {
                // either there is no valid previous CR, or the previous CR is the one the lyric starts on
                // we don't want to make the melisma longer arbitrarily, but there is a possibility that the next
                // CR won't extend the melisma, so let's check it
                ps = ns;
                end_segment = ps->next_cr(track, false);
                EngravingItem *e = end_segment ? end_segment->element(track) : nullptr;

                // check to make sure we have a chord
                if (!e || !e->is_chord() || ps->tick() > item_end_tick) {
                    // nope, nothing to do but set ticks to 0
                    // this will result in no melisma
                    mutate_lyric_ticks(*item, Fraction::from_ticks(0));
                } else {
                    mutate_lyric_ticks(*item, ps->tick() - start_tick);
                }
            } else {
                mutate_lyric_ticks(*item, ps->tick() - start_tick);
            }
        }

        if (end_segment) {
            // Lyrics::_ticks points to the beginning of the last spanned segment,
            // but the line shall include it:
            // include the duration of this last segment in the melisma duration
            lyrics_line_ticks = end_segment->tick() - start_tick;
        } else {
            lyrics_line_ticks = item->score()->end_tick() - start_tick;
        }
    }

    return lyrics_line_ticks;
}

void engrave::score::detail::repair_measure_anchors(Score &score, Measure *measure, const NormalizeOptions &) {
    normalize_grace_tracks(measure, score);
}

void engrave::score::detail::repair_fret_boxes(Score &score, NormalizeStats &stats) {
    const auto descriptions = [](Harmony *harmony) {
        if (harmony && harmony->harmony_type() != HarmonyType::ROMAN)
            for (auto &info : harmony->chords()) info->get_description();
    };
    for (auto *measure : score.measures_view()) {
        ++stats.measure_visits;
        for (const Segment &segment : measure->segments()) {
            for (auto *item : segment.annotations()) {
                if (item->is_harmony())
                    descriptions(to_harmony(item));
                else if (item->is_fret_diagram())
                    descriptions(to_fret_diagram(item)->harmony());
            }
        }
    }
    for (auto *base : score.measure_bases_view()) {
        if (!base->is_f_box()) continue;
        FBox *box = to_f_box(base);
        for (auto *child : box->el()) descriptions(to_fret_diagram(child)->harmony());
        box->init();
        box->set_needs_rebuild(false);
    }
}

bool engrave::score::detail::repair_measure_content(Score &score, Measure *measure, const NormalizeOptions &options) {
    normalize_segments(measure, score);
    bool melisma = false;
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (!item || !item->is_chord_rest()) continue;
            for (Lyrics *lyrics : to_chord_rest(item)->lyrics()) {
                melisma |= lyrics->ticks().is_not_zero();
                if (options.include_hidden_staves || item->staff()->show()) normalize_lyric_ticks(*lyrics);
            }
        }
    }
    return melisma;
}

void engrave::score::detail::repair_tie_jumps(MasterScore &master, const NormalizeOptions &options) {
    // Tie-jump cleanup can mark lyrics for repair or remove partial slurs.
    // Do it before content normalization, in the same mutation session.
    if (options.mode == NormalizeMode::TRANSACTION && master.mutation_session()->is_active()) {
        master.update_repeat_list(true);
    }
}
