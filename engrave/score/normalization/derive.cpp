// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

using namespace engrave::score;

void engrave::score::normalize_measure_notes(Measure &value, bool include_hidden_staves) {
    Measure *measure = &value;
    Score &dom = *measure->score();
    for (staff_idx_t staff_idx = 0; staff_idx < dom.nstaves(); ++staff_idx) {
        const Staff *staff = dom.staff(staff_idx);
        if (!include_hidden_staves && !staff->show()) {
            continue;
        }

        AccidentalState as; // list of already set accidentals for this measure
        // initAccidentalState
        {
            as.init(staff->key_sig_event(measure->tick()));

            // Trills may carry an accidental into this measure that requires a force-restate
            int ticks = measure->tick().ticks();
            auto spanners = dom.spanner_map().find_overlapping(ticks, ticks, true);
            for (auto iter : spanners) {
                Spanner *spanner = iter.value;
                if (spanner->staff_idx() != staff_idx || !spanner->is_trill() || spanner->tick() == measure->tick() ||
                    spanner->tick2() == measure->tick()) {
                    continue;
                }
                Ornament *ornament = to_trill(spanner)->ornament();
                Note *trill_note = ornament ? ornament->note_above() : nullptr;
                if (trill_note && trill_note->accidental() && ornament->show_accidental() == OrnamentShowAccidental::DEFAULT) {
                    int line = abs_step(trill_note->tpc(), trill_note->epitch());
                    as.set_force_restate_accidental(line, true);
                }
            }
        }

        const TrackRange track_range = staff->part()->track_range();
        track_idx_t main_track = staff_idx * ::engrave::score::voices;

        for (const Segment &segment : measure->segments()) {
            if (segment.is_just_type(SegmentType::KEY_SIG)) {
                KeySig *ks = item_cast<KeySig *>(segment.element(main_track));
                if (ks) {
                    Fraction tick = segment.tick();
                    as.init(staff->key_sig_event(tick));
                }
            } else if (segment.is_just_type(SegmentType::CHORD_REST)) {
                for (track_idx_t t = track_range.start_track; t < track_range.end_track; ++t) {
                    Chord *chord = item_cast<Chord *>(segment.element(t), CastMode::MAYBE_BAD); // maybe Rest
                    if (chord) {
                        chord->cmd_update_notes(&as, staff_idx);
                    }
                }
            }
        }
    }
}

int engrave::score::normalize_measure_number(Measure &value, int measure_number) {
    Measure *m = &value;
    measure_number += m->measure_number_offset();
    m->set_measure_number(measure_number);
    if (!m->exclude_from_numbering()) {
        ++measure_number;
    }

    const LayoutBreak *layout_break = m->section_break_element();
    if (layout_break && layout_break->start_with_measure_one()) {
        measure_number = 0;
    }

    return measure_number;
}

namespace {

void derive_note_spanner(Spanner &spanner) {
    if (!spanner.start_element()) spanner.compute_start_element();
    if (!spanner.end_element()) spanner.compute_end_element();
    if (spanner.start_element()) spanner.set_tick(spanner.start_element()->tick());
    if (spanner.end_element()) spanner.set_tick2(spanner.end_element()->tick());
    if (spanner.is_guitar_bend() && spanner.start_element() && spanner.end_element()) {
        to_guitar_bend(&spanner)->compute_bend_amount(false);
    }
}

void derive_chord_anchors(Chord &chord) {
    for (Chord *grace : chord.grace_notes()) derive_chord_anchors(*grace);
    for (Note *note : chord.notes()) {
        if (auto *tie = note->tie_for()) tie->set_tick(chord.tick());
        // Note-owned lines do not live in Score::spanner_map(). Include incoming
        // lines too: a partial line may have only its end note in this score.
        const auto derive_lines = [](const auto &lines) {
            for (Spanner *spanner : lines) {
                if (spanner->is_glissando() || spanner->is_guitar_bend() || spanner->is_note_line()) derive_note_spanner(*spanner);
            }
        };
        derive_lines(note->spanner_for());
        derive_lines(note->spanner_back());
    }
}

void derive_tab_fretting(Chord &chord) {
    for (Chord *grace : chord.grace_notes()) derive_tab_fretting(*grace);
    if (chord.staff()->is_tab_staff(chord.tick())) {
        for (Note *note : chord.notes()) note->update_fretting_for_ties_and_bends();
    }
}

} // namespace

void engrave::score::detail::prepare_timeline(Score &score) {
    int number = 0;
    for (MeasureBase *base = score.first(); base; base = base->next()) {
        if (base->is_measure())
            number = normalize_measure_number(*to_measure(base), number);
        else if (auto *section = base->section_break_element(); section && section->start_with_measure_one())
            number = 0;
    }
    score.update_ticks_and_time_sig_map(false);
    if (score.is_master() && score.normalize_state.rebuild_midi_mapping) {
        auto *master = score.master_score();
        master->check_midi_mapping();
    }
}

void engrave::score::detail::derive_measure_anchors(Score &, Measure *measure, const NormalizeOptions &options) {
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (!item || !item->is_chord_rest()) continue;
            auto *cr = to_chord_rest(item);
            if (cr->staff_move() || cr->stored_staff_move()) cr->check_staff_move_validity();
            if (item->is_chord() && (options.include_hidden_staves || item->staff()->show())) {
                derive_chord_anchors(*to_chord(item));
            }
        }
    }
}

void engrave::score::detail::derive_anchors(Score &score, bool include_hidden_staves) {
    if (!include_hidden_staves && score.all_staves_invisible()) return;
    // Temporal setters can reindex the registry, so retain a stable work list.
    loia::Vec<Spanner *> spanners;
    for (const auto &[tick, spanner] : score.spanner_map().map()) spanners.push_back(spanner);
    for (Spanner *spanner : spanners) {
        if (!include_hidden_staves && spanner->staff() && !spanner->staff()->show()) continue;
        if (spanner->is_slur()) {
            Slur *slur = to_slur(spanner);
            if (slur->track2() == engrave::base::nidx) slur->set_track2(slur->track());
            if (!slur->start_cr() || !slur->start_cr()->measure()) continue;
            if (slur->ticks().is_zero() && !slur->start_cr()->is_grace() && !(slur->end_cr() && slur->end_cr()->is_grace()) &&
                !slur->is_incoming() && !slur->is_outgoing())
                continue;
            if (!slur->end_cr()) {
                slur->set_end_element(slur->start_cr());
                slur->set_tick2(slur->tick());
            }
        } else if (spanner->is_glissando() || spanner->is_guitar_bend() || spanner->is_note_line()) {
            derive_note_spanner(*spanner);
        } else {
            spanner->compute_start_element();
            spanner->compute_end_element();
        }
    }
    loia::Vec<Spanner *> moved;
    for (const auto &[tick, spanner] : score.spanner_map().map()) {
        if (tick != spanner->tick().ticks()) moved.push_back(spanner);
    }
    for (Spanner *spanner : moved) {
        score.spanner_map().remove_spanner(spanner);
        score.spanner_map().add_spanner(spanner);
    }
    score.spanner_map().update();
}

void engrave::score::detail::derive_measure_content(Score &score, Measure *measure, const NormalizeOptions &options) {
    for (const Segment &segment : measure->segments()) {
        for (EngravingItem *item : segment.elist()) {
            if (item && item->is_chord() && (options.include_hidden_staves || item->staff()->show()))
                normalize_cross_measure(*to_chord(item), score.style().style_b(Sid::CROSS_MEASURE_VALUES));
        }
    }
    measure->connect_tremolo();
    normalize_measure_notes(*measure, options.include_hidden_staves);
    for (const Segment &segment : measure->segments()) {
        for (auto *item : segment.elist()) {
            if (item && item->is_chord() && (options.include_hidden_staves || item->staff()->show())) derive_tab_fretting(*to_chord(item));
        }
    }
}
