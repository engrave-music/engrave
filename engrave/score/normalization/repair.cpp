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
    auto change_applies_to_repeat_and_continuation = [&](const Segment &seg) -> bool {
        // Check if the change applies to the beginning of the repeat section as well as the continuation
        const loia::Vec<Measure *> measures = find_following_repeat_measures(measure, false);
        for (const Measure *repeat_measure : measures) {
            if (repeat_measure == measure->next_measure()) {
                continue;
            }
            const Fraction start_tick = repeat_measure->tick();
            // Key and time signatures are decided by the first staff; a clef change on any staff counts.
            for (staff_idx_t staff_idx = 0; staff_idx < score.nstaves(); ++staff_idx) {
                const Staff *staff = score.staff(staff_idx);

                if (seg.is_key_sig_type()) {
                    const Key continuation_key = staff->key(seg.tick());
                    const Key repeat_key = staff->key(start_tick);
                    const Key key_before_continuation = staff->key(seg.tick() - Fraction::eps());
                    return key_before_continuation != continuation_key && continuation_key == repeat_key;
                }

                if (seg.is_time_sig_type()) {
                    const TimeSig *continuation_time_sig = staff->time_sig(seg.tick());
                    const TimeSig *repeat_time_sig = staff->time_sig(start_tick);
                    const TimeSig *time_sig_before_continuation = staff->time_sig(seg.tick() - Fraction::eps());
                    return continuation_time_sig && repeat_time_sig && time_sig_before_continuation &&
                           time_sig_before_continuation->sig() != continuation_time_sig->sig() &&
                           continuation_time_sig->sig() == repeat_time_sig->sig();
                }

                if (seg.is_clef_type()) {
                    const ClefType continuation_clef = staff->clef(seg.tick());
                    const ClefType repeat_clef = staff->clef(start_tick);
                    const ClefType clef_before_continuation = staff->clef(seg.tick() - Fraction::eps());
                    if (clef_before_continuation != continuation_clef && continuation_clef == repeat_clef) {
                        return true;
                    }
                }
            }
        }
        return false;
    };

    auto clef_seg_barline_position = [&](const Segment &seg) -> ClefToBarlinePosition {
        for (EngravingItem *el : seg.elist()) {
            if (!el || !el->is_clef()) {
                continue;
            }
            const Clef *clef = to_clef(el);
            if (clef->clef_to_barline_position() != ClefToBarlinePosition::AUTO) {
                return clef->clef_to_barline_position();
            }
        }
        return ClefToBarlinePosition::AUTO;
    };

    MeasureBase *next_mb = measure ? measure->next() : nullptr;

    if (!next_mb || !next_mb->is_measure()) {
        return;
    }

    Measure *next_measure = to_measure(next_mb);

    const bool sigs_should_be_in_this_measure =
        ((measure->repeat_end() && score.style().style_b(Sid::CHANGES_BEFORE_BARLINE_REPEATS)) ||
         (measure->repeat_jump() && score.style().style_b(Sid::CHANGES_BEFORE_BARLINE_OTHER_JUMPS)));
    // An AUTO clef at an end repeat goes before the barline when clefs are placed before
    // repeats, or when changes go before the barline and the clef also applies to the
    // repeat. Both directions use this one rule, so another pass never moves it back.
    auto clef_before_repeat_barline = [&](const Segment &seg) -> bool {
        return score.style().style_b(Sid::PLACE_CLEFS_BEFORE_REPEATS) ||
               (sigs_should_be_in_this_measure && change_applies_to_repeat_and_continuation(seg));
    };
    loia::Vec<Segment *> segs_to_remove;

    loia::Vec<Segment *> segs_to_move_to_next_measure;
    for (Segment &seg : measure->segments()) {
        if (seg.tick() != measure->end_tick() || seg.is_chord_rest_type()) {
            continue;
        }

        // Move clefs at the end of this measure into the next measure
        if (seg.is_clef_type()) {
            ClefToBarlinePosition pos = clef_seg_barline_position(seg);
            // Clef position explicitly set by user
            if (pos == ClefToBarlinePosition::BEFORE) {
                continue;
            } else if (pos == ClefToBarlinePosition::AFTER) {
                segs_to_move_to_next_measure.push_back(&seg);
                continue;
            }

            // AUTO on normal barline
            if (!measure->repeat_end()) {
                continue;
            }

            // Otherwise, pos is AUTO
            if (!clef_before_repeat_barline(seg)) {
                segs_to_move_to_next_measure.push_back(&seg);
                continue;
            }
        }

        // Move key sigs and time sigs at the end of this measure into the next measure
        if ((seg.is_key_sig_type() || seg.is_time_sig_type()) &&
            (!sigs_should_be_in_this_measure || !change_applies_to_repeat_and_continuation(seg))) {
            if (next_measure && next_measure->find_segment_r(seg.segment_type(), Fraction(0, 1))) {
                segs_to_remove.push_back(&seg);
                continue;
            }
            segs_to_move_to_next_measure.push_back(&seg);
        }
    }

    // No next measure, so these segments are useless
    if (!next_measure) {
        for (Segment *seg : segs_to_move_to_next_measure) {
            score.remove_element_tracked(seg);
        }
        return;
    }

    loia::Vec<Segment *> segs_to_move_to_this_measure;
    for (Segment &seg : next_measure->segments()) {
        if (seg.tick() != next_measure->tick() || seg.is_chord_rest_type()) {
            continue;
        }

        // Move clefs at the beginning of the next measure into this measure
        if (seg.is_clef_type()) {
            ClefToBarlinePosition pos = clef_seg_barline_position(seg);
            // Clef position explicitly set by user
            if (pos == ClefToBarlinePosition::BEFORE) {
                segs_to_move_to_this_measure.push_back(&seg);
                continue;
            } else if (pos == ClefToBarlinePosition::AFTER) {
                continue;
            }

            if (!measure->repeat_end()) {
                segs_to_move_to_this_measure.push_back(&seg);
                continue;
            }

            // Otherwise, pos is AUTO
            if (clef_before_repeat_barline(seg)) {
                segs_to_move_to_this_measure.push_back(&seg);
            }
        }

        // Move key sigs and time sigs at the start of the next measure to the end of this measure
        if ((seg.is_time_sig_type() || seg.is_key_sig_type()) && sigs_should_be_in_this_measure &&
            change_applies_to_repeat_and_continuation(seg)) {
            if (measure->find_segment_r(seg.segment_type(), measure->ticks())) {
                segs_to_remove.push_back(&seg);
                continue;
            }
            segs_to_move_to_this_measure.push_back(&seg);
        }
    }

    for (Segment *seg : segs_to_remove) {
        // Don't add duplicate segs to a measure
        score.remove_element_tracked(seg);
    }

    for (Segment *seg : segs_to_move_to_next_measure) {
        seg->change_property(Pid::END_OF_MEASURE_CHANGE, false);
        mutate_reparent_segment(seg, next_measure, Fraction(0, 1));
    }

    for (Segment *seg : segs_to_move_to_this_measure) {
        seg->change_property(Pid::END_OF_MEASURE_CHANGE, true);
        mutate_reparent_segment(seg, measure, measure->ticks());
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

void normalize_glissando_style(Glissando &glissando) {
    const bool harp = glissando.staff()->part()->instrument_id(glissando.tick()) == "harp";
    const auto previous = glissando.is_harp_gliss();
    glissando.set_is_harp_gliss(harp);

    // Preserve the source's styled/explicit choice when an instrument changes.
    if (previous.has_value() && previous != harp && glissando.is_styled(Pid::GLISS_STYLE)) {
        glissando.change_property(Pid::GLISS_STYLE, glissando.property_default(Pid::GLISS_STYLE), PropertyFlags::STYLED);
    }
    if (harp && glissando.glissando_style() != GlissandoStyle::DIATONIC && glissando.glissando_style() != GlissandoStyle::CHROMATIC) {
        glissando.change_property(Pid::GLISS_STYLE, GlissandoStyle::DIATONIC, glissando.property_flags(Pid::GLISS_STYLE));
    }
}

void repair_note_spanner(Spanner &spanner) {
    if (spanner.is_glissando() && spanner.staff()) normalize_glissando_style(*to_glissando(&spanner));
    if (spanner.is_guitar_bend() && spanner.start_element() && spanner.end_element()) {
        auto &bend = *to_guitar_bend(&spanner);
        Note *start = bend.start_note();
        Note *end = bend.end_note();
        const auto type = bend.bend_type();
        const bool tab = bend.staff_type()->is_tab_staff();
        const auto &parens = start->chord()->note_parentheses();
        const bool parenthesized =
            start->parentheses_mode() != ParenthesesMode::NONE ||
            loia::any_of(parens.begin(), parens.end(), [&](const NoteParenthesisInfo &group) noexcept { return group.contains(start); });
        // These derived rules apply per staff; generic property propagation would
        // overwrite linked TAB notes with the standard staff's display convention.
        if (!tab && (type == GuitarBendType::PRE_BEND || type == GuitarBendType::PRE_DIVE) && !parenthesized && !start->ghost())
            mutate_property(start, Pid::GHOST, true);
        if (tab && !bend.is_dive() && type != GuitarBendType::SLIGHT_BEND && bend.is_release_bend() && !end->ghost())
            mutate_property(end, Pid::GHOST, true);
    }
}

void repair_chord_anchors(Chord &chord) {
    for (Chord *grace : chord.grace_notes()) repair_chord_anchors(*grace);
    for (Note *note : chord.notes()) {
        const auto repair_lines = [](const auto &lines) {
            for (Spanner *spanner : lines) {
                if (spanner->is_glissando() || spanner->is_guitar_bend() || spanner->is_note_line()) repair_note_spanner(*spanner);
            }
        };
        repair_lines(note->spanner_for());
        repair_lines(note->spanner_back());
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
                    item->change_property(Pid::LYRIC_TICKS, Fraction::from_ticks(0));
                } else {
                    item->change_property(Pid::LYRIC_TICKS, ps->tick() - start_tick);
                }
            } else {
                item->change_property(Pid::LYRIC_TICKS, ps->tick() - start_tick);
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

void engrave::score::detail::repair_measure_anchors(Score &score, Measure *measure, const NormalizeOptions &options) {
    normalize_grace_tracks(measure, score);
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (item && item->is_chord() && (options.include_hidden_staves || item->staff()->show())) {
                repair_chord_anchors(*to_chord(item));
            }
        }
    }
}

void engrave::score::detail::repair_anchors(Score &score, bool include_hidden_staves) {
    if (!include_hidden_staves && score.all_staves_invisible()) return;
    loia::Vec<Spanner *> spanners;
    for (const auto &[tick, spanner] : score.spanner_map().map()) spanners.push_back(spanner);
    for (Spanner *spanner : spanners) {
        if (!include_hidden_staves && spanner->staff() && !spanner->staff()->show()) continue;
        if (spanner->is_glissando() || spanner->is_guitar_bend() || spanner->is_note_line()) {
            repair_note_spanner(*spanner);
        }
    }
}

void engrave::score::detail::repair_fret_boxes(Score &score, NormalizeStats &stats) {
    const auto descriptions = [](Harmony *harmony) {
        if (harmony && harmony->harmony_type() != HarmonyType::ROMAN)
            for (auto *info : harmony->chords()) info->get_description();
    };
    for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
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
    for (MeasureBase *base = score.first(); base; base = base->next()) {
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

void engrave::score::detail::repair_tie_jumps(MasterScore &master, const loia::Vec<Score *> &work, const NormalizeOptions &options) {
    // Tie-jump cleanup can mark lyrics for repair or remove partial slurs.
    // Do it before content normalization, in the same mutation session.
    if (options.mode == NormalizeMode::TRANSACTION && master.mutation_session()->is_active()) {
        master.update_repeat_list(true);
        for (auto *score : work) score->spanner_map().update();
    }
}
