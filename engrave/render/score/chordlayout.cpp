module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import :spacing;
import :items;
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

using namespace engrave::base;
using namespace engrave::score;
using namespace engrave::score::rendering::score;

static constexpr Spatium stafftype_tab_defaultdotdist_x = 0.75_sp;

static double jianpu_beam_offset(const Chord *chord, PlacementV placement, const LayoutContext &ctx) {
    const Beam *beam = chord->beam();
    if (!beam || ctx.conf().style_v(Sid::JIANPU_DIMINUTION_BEAM_PLACEMENT).value<PlacementV>() != placement) {
        return 0.0;
    }

    const int lines = BeamTremoloLayout::stroke_count(beam->ldata(), chord);
    // style_absolute already scales by the spatium, so only the magnification remains.
    const double distance = ctx.conf().style_absolute(Sid::JIANPU_DIMINUTION_BEAM_DISTANCE);
    return (distance * lines) * chord->mag();
}

// The marks of a digit show only with it; an overlapping note that TDraw hides draws none.
static bool jianpu_digit_drawn(const Note *note) { return note->display_visible() && !note->hidden(); }

// The duration lines and residual dots follow the topmost drawn digit: a hidden digit
// above it leaves an empty slot. notes() runs from low to high; layout_pitched stacks
// the highest on top. A chord with no digit drawn has none.
static const Note *jianpu_duration_note(const Chord *chord) {
    const auto notes = chord->notes();
    for (loia::usize i = notes.size(); i-- > 0;) {
        if (jianpu_digit_drawn(notes[i])) {
            return notes[i];
        }
    }
    return nullptr;
}

static void clear_jianpu_octave_dots(LayoutDataStore &store, const Chord *chord) {
    for (const Note *note : chord->notes()) {
        if (!note->jianpu_octave_dots().empty()) store.mut_data(*note)->jianpu.ensure().jianpu_octave_dots.clear();
    }
}

void ChordLayout::layout(const Chord *item, LayoutContext &ctx) {
    if (item->notes().empty()) {
        return;
    }

    if (item->on_tab_staff()) {
        layout_tablature(item, ctx);
    } else {
        layout_pitched(item, ctx);
    }
}

void ChordLayout::layout_note_lines(LayoutDataStore &store, const Chord *chord) {
    for (const Chord *grace : chord->grace_notes()) layout_note_lines(store, grace);
    const Staff *staff = chord->score()->staff(chord->v_staff_idx());
    if (!staff) return;
    const StaffType *type = staff->staff_type_for_element(chord);
    if (type->is_tab_staff() || chord->origin_part()->instrument(chord->tick())->use_drumset()) return;
    // Jianpu digits stack from the chord origin instead of sitting on staff lines.
    const bool jianpu = staff->is_jianpu_staff(chord->tick());
    for (const Note *note : chord->notes()) {
        store.mut_data(*note)->set_pos_y(jianpu ? 0.0 :
                                                  (note->get_property(Pid::LINE).to_int() + type->step_offset() * 2.0) * note->spatium() *
                                                      .5 * type->line_distance().val());
    }
}

void ChordLayout::layout_pitched(const Chord *item, LayoutContext &ctx) {
    layout_note_lines(ctx.mut_layout_data(), item);
    for (const Chord *c : item->grace_notes()) {
        layout_pitched(c, ctx);
    }

    double mag_value = item->staff() ? item->staff()->staff_mag(item) : 1.0; // palette elements do not have a staff
    double dot_note_distance = ctx.conf().style_absolute(Sid::DOT_NOTE_DISTANCE) * mag_value;

    double chord_x = (item->note_type() == NoteType::NORMAL) ? item->ldata()->pos().x() : 0.0;

    double lll = 0.0;   // space to leave at left of chord
    double rrr = 0.0;   // space to leave at right of chord
    double lhead = 0.0; // amount of notehead to left of chord origin
    const Note *upnote = item->up_note();
    const Note *downnote = item->down_note();
    const Note *left_note = nullptr;

    ctx.mut_ldata(item)->tab_dur.reset(); // no TAB? no duration symbol! (may happen when converting a TAB into PITCHED)

    //-----------------------------------------
    //  process notes
    //-----------------------------------------

    // Keeps track if there are any accidentals in this chord.
    // Used to remove excess space in front of arpeggios.
    // See GitHub issue #8970 for more details.
    // https://github.com/musescore/MuseScore/issues/8970
    loia::Vec<const Accidental *> chord_accidentals;

    const bool is_jianpu_staff = item->on_jianpu_staff();

    loia::Vec<const Note *> notes;
    notes.reserve(item->notes().size());
    for (const Note *n : item->notes()) {
        notes.push_back(n);
    }
    if (is_jianpu_staff) {
        loia::reverse(notes.begin(), notes.end()); // highest pitch on top
    }

    // The Jianpu y origin is the centre of the digit, which starts half a spatium
    // above the middle of the measure.
    double jianpu_offset_y = upnote ? -upnote->spatium() * .5 * mag_value : 0.0;

    // Grace digits sit above the main digit. The staff scale (not the grace scale)
    // keeps the gap equal to a normal digit's box height, which is in default-spatium units.
    if (is_jianpu_staff && item->is_grace() && item->staff()) {
        const double staff_mag_s = mag_value * item->style().spatium() / item->default_spatium();
        jianpu_offset_y -= item->staff()->staff_type_for_element(item)->jianpu_box_h() * staff_mag_s;
    }

    const double item_mag = item->mag();
    for (const Note *note : notes) {
        Note::LayoutData *note_ldata = ctx.mut_ldata(note);
        TLayout::layout_note(note, note_ldata);

        if (is_jianpu_staff) {
            const loia::Vec<Note::JianpuOctaveDotData> &dots = note->jianpu_octave_dots();
            // Dot to digit and beam to digit distances run from the dot or beam centre
            // line to the digit box; dot and beam pitches are centre to centre.
            const double dot_distance = ctx.conf().style_absolute(Sid::JIANPU_OCTAVE_DOT_DISTANCE) * item_mag;

            if (note != upnote && !dots.empty() && dots.back().above) {
                jianpu_offset_y += dots.size() * dot_distance;
            }

            // The digits of one chord stack vertically.
            note_ldata->move_y(jianpu_offset_y);

            if (!dots.empty() && !dots.back().above) {
                jianpu_offset_y += dots.size() * dot_distance;
            }

            if (note == upnote) {
                jianpu_offset_y += jianpu_beam_offset(item, PlacementV::BELOW, ctx);
            }

            // The digit alone: the bbox may already cover marks the offsets above count.
            jianpu_offset_y += note_ldata->jianpu.read().jianpu_digit_box.height();
            jianpu_offset_y += ctx.conf().style_absolute(Sid::JIANPU_NUMBER_VERTICAL_DISTANCE) * item_mag;
        }

        double x1 = note->pos().x() + chord_x;
        double x2 = x1 + note->head_width();
        lll = loia::max(lll, -x1);
        rrr = loia::max(rrr, x2);
        // track amount of space due to notehead only
        lhead = loia::max(lhead, -x1);
        if (!left_note || note->x() < left_note->x()) {
            left_note = note;
        }

        const Accidental *accidental = note->accidental();
        if (accidental && accidental->visible()) {
            chord_accidentals.push_back(accidental);
        }
        if (accidental && accidental->add_to_skyline() && !note->fixed()) {
            // convert x position of accidental to segment coordinate system
            double x = accidental->pos().x() + note->pos().x() + chord_x;
            // distance from accidental to note already taken into account
            // but here perhaps we create more padding in *front* of accidental?
            x -= ctx.conf().style_absolute(Sid::ACCIDENTAL_DISTANCE) * mag_value;
            lll = loia::max(lll, -x);
        }

        // clear layout for note-based fingerings
        for (const EngravingItem *e : note->el()) {
            if (e->is_fingering()) {
                const Fingering *f = to_fingering(e);
                if (f->layout_type() == ElementType::NOTE) {
                    ctx.mut_ldata(f)->set_pos(PointF());
                    ctx.mut_ldata(f)->set_bbox(RectF());
                }
            }
        }
    }

    // The lines sit beside the stacked digits; the chord shape below takes them in.
    if (!item->is_grace()) {
        layout_jianpu_duration_lines(item, ctx);
        // The dots the lines leave follow the last line, as on a Jianpu rest, rather than
        // the digit layout_chords3 placed them after.
        if (item->dots() && !item->jianpu_duration_lines().empty()) {
            const ChordRest::JianpuDurationLineData &last = item->jianpu_duration_lines().back();
            ctx.mut_ldata(item)->dot_pos_x = chord_x + last.pos.x() + last.bbox.right();
        }
    }

    // A chord can have its own arpeggio and also be part of another arpeggio's span.  We need to lay out both of these arpeggios properly
    const Arpeggio *old_span_arp = item->span_arpeggio();
    const Arpeggio *new_span_arp = nullptr;

    // If item has an arpeggio: mark chords which are part of the arpeggio
    if (item->arpeggio()) {
        item->arpeggio()->find_and_attach_to_rendered_chords(ctx.mut_layout_data());
        ctx.mut_ldata(item->arpeggio())->max_chord_pad = 0.0;
        ctx.mut_ldata(item->arpeggio())->min_chord_x = loia::max_value<double>();
        TLayout::layout_item(item->arpeggio(), ctx);
    }

    if (item->span_arpeggio() != old_span_arp) {
        new_span_arp = item->span_arpeggio();
    }
    // If item is within arpeggio span, keep track of largest space needed between glissando and chord across staves
    double lll_max = lll;
    for (const Arpeggio *span_arp : loia::Array{old_span_arp, new_span_arp}) {
        if (!span_arp || !span_arp->chord()) {
            continue;
        }

        Arpeggio::LayoutData *arpldata = ctx.mut_ldata(span_arp);

        const Segment *seg = span_arp->chord()->segment();
        const EngravingItem *end_item = seg->effective_element(span_arp->end_track());
        const Chord *end_chord = item;
        if (end_item && end_item->is_chord()) {
            end_chord = to_chord(end_item);
        }

        // If a note is covered in the voice span but located outside the visual span of the arpeggio calculate accidental offset later
        bool above_start =
            loia::Pair{item->v_staff_idx(), item->down_line()} < loia::Pair{span_arp->v_staff_idx(), span_arp->chord()->up_line()};
        bool below_end = loia::Pair{item->v_staff_idx(), item->up_line()} > loia::Pair{end_chord->v_staff_idx(), end_chord->down_line()};

        if (!(above_start || below_end)) {
            ElementType el_type = span_arp->type();
            const PaddingTable &padding_table = item->score()->padding_tables().horizontal_padding_table();
            double arpeggio_note_distance = padding_table.at(el_type).at(ElementType::NOTE) * mag_value;
            double arpeggio_ledger_distance = padding_table.at(el_type).at(ElementType::LEDGER_LINE) * mag_value;
            int first_ledger_below = item->staff()->lines(item->down_note()->tick()) * 2 - 1;
            int first_ledger_above = -1;

            double gap_size = arpeggio_note_distance;

            if (left_note && engrave::base::real_is_null(left_note->x())) {
                if (downnote->line() > first_ledger_below || upnote->line() < first_ledger_above) {
                    gap_size = arpeggio_ledger_distance + ctx.conf().style_s(Sid::LEDGER_LINE_LENGTH).val() * item->spatium();
                }
            } else if (left_note && (left_note->line() > first_ledger_below || left_note->line() < first_ledger_above)) {
                gap_size = arpeggio_ledger_distance + ctx.conf().style_s(Sid::LEDGER_LINE_LENGTH).val() * item->spatium();
            }

            double arp_chord_x = loia::min(chord_x, 0.0);

            if (!chord_accidentals.empty()) {
                double arpeggio_accidental_distance = padding_table.at(el_type).at(ElementType::ACCIDENTAL) * mag_value;
                double accidental_distance = ctx.conf().style_absolute(Sid::ACCIDENTAL_DISTANCE) * mag_value;
                gap_size = arpeggio_accidental_distance - accidental_distance;
                gap_size -= ArpeggioLayout::inset_distance(span_arp, ctx, mag_value, item, chord_accidentals);
            }

            double extra_x = span_arp->width() + gap_size;

            // Track leftmost chord position, as we we always want the arpeggio to be to the left of this
            arpldata->min_chord_x = loia::min(arpldata->min_chord_x, arp_chord_x);

            // Save this to arpeggio if largest
            arpldata->max_chord_pad = loia::max(arpldata->max_chord_pad, lll + extra_x);

            // If first chord in arpeggio set y
            if (item->arpeggio() && item->arpeggio() == span_arp) {
                double y1 = upnote->pos().y() - upnote->head_height() * .5;
                ctx.mut_ldata(item->arpeggio())->set_pos_y(y1);
            }

            const Note *end_down_note = end_chord->down_note();

            // If last chord in arpeggio, set x
            if (end_down_note->track() == item->track()) {
                // Amount to move arpeggio from it's parent chord to factor in chords further to the left
                double first_chord_x = span_arp->chord()->ldata()->pos().x();
                double x_diff = first_chord_x - arpldata->min_chord_x;

                double offset = -(x_diff + arpldata->max_chord_pad);
                ctx.mut_ldata(span_arp)->set_pos_x(offset);
                if (span_arp->visible()) {
                    lll_max = loia::max(lll_max, offset);
                }
            }
        }
    }

    lll = lll_max;

    if (item->dots()) {
        double x =
            item->dot_pos_x() + dot_note_distance + double(item->dots() - 1) * ctx.conf().style_absolute(Sid::DOT_DOT_DISTANCE) * mag_value;
        x += item->sym_width(SymId::AUGMENTATION_DOT);
        rrr = loia::max(rrr, x);
    }

    if (Chord::HookData *hook = item->mut_hook(ctx.mut_layout_data())) {
        if (item->beam()) {
            ctx.mut_ldata(item)->hook.reset();
        } else {
            apply_hook_overrides(*item, *hook);
            TLayout::layout_hook(item, *hook);
            if (item->up() && item->stem()) {
                // hook position is not set yet
                double x = hook->bbox.right() + item->stem_flag_position().x() + chord_x;
                rrr = loia::max(rrr, x);
            }
        }
    }

    ctx.mut_ldata(item)->space_lw = lll;
    ctx.mut_ldata(item)->space_rw = rrr;

    for (const Note *note : item->notes()) {
        layout_note2(note, ctx);
    }

    for (const EngravingItem *e : item->el()) {
        // Cannot layout slurs as chord positions are not fixed
        // Chord brackets should be the outermost element
        if (e->is_slur() || e->is_chord_bracket()) {
            continue;
        }
        TLayout::layout_item(e, ctx);
        if (e->is_chord_line()) {
            RectF tbbox = e->ldata()->bbox().translated(e->pos());
            double lx = tbbox.left() + chord_x;
            double rx = tbbox.right() + chord_x;
            if (-lx > item->space_lw()) {
                ctx.mut_ldata(item)->space_lw = item->space_lw() - lx;
            }
            if (rx > item->space_rw()) {
                ctx.mut_ldata(item)->space_rw = rx;
            }
        }
    }

    // align note-based fingerings
    loia::Vec<const Fingering *> align_note;
    double x_note = loia::max_value<double>();
    for (const Note *note : item->notes()) {
        bool left_found = false;
        for (const EngravingItem *e : note->el()) {
            if (e->is_fingering() && e->autoplace()) {
                const Fingering *f = to_fingering(e);
                if (f->layout_type() == ElementType::NOTE && f->text_style_type() == TextStyleType::LH_GUITAR_FINGERING) {
                    align_note.push_back(f);
                    if (!left_found) {
                        left_found = true;
                        double xf = f->ldata()->pos().x();
                        x_note = loia::min(x_note, xf);
                    }
                }
            }
        }
    }
    for (const Fingering *f : align_note) {
        ctx.mut_ldata(f)->set_pos_x(x_note);
    }

    fill_shape(item, ctx.mut_ldata(item), ctx.conf());
    layout_lv_articulation(item, ctx);

    create_paren_groups(ctx.mut_layout_data(), item);
    ParenthesisLayout::layout_chord_parentheses(item, ctx.mut_ldata(item));

    refresh_shape(ctx.mut_layout_data(), item);
}

void ChordLayout::layout_tablature(const Chord *item, LayoutContext &ctx) {
    double spatium_value = item->spatium();
    double mag_value = item->staff() ? item->staff()->staff_mag(item) : 1.0; // palette elements do not have a staff
    double dot_note_distance = ctx.conf().style_absolute(Sid::DOT_NOTE_DISTANCE) * mag_value;
    double min_note_distance = ctx.conf().style_absolute(Sid::MIN_NOTE_DISTANCE) * mag_value;
    double min_tie_length = ctx.conf().style_absolute(Sid::MIN_TIE_LENGTH) * mag_value;

    // Layout data outlives a change from a Jianpu staff type, and tablature lays out no Jianpu marks.
    clear_jianpu_octave_dots(ctx.mut_layout_data(), item);
    if (!item->jianpu_duration_lines().empty()) {
        ctx.mut_ldata(item)->jianpu_duration_lines.reset();
    }

    for (const Chord *c : item->grace_notes()) {
        layout_tablature(c, ctx);
    }

    double lll = 0.0; // space to leave at left of chord
    double rrr = 0.0; // space to leave at right of chord
    const Note *upnote = item->up_note();
    double head_width = item->sym_width(SymId::NOTEHEAD_BLACK);
    const Staff *st = item->staff();
    const StaffType *tab = st->staff_type_for_element(item);
    double line_dist_value = tab->line_distance().val() * spatium_value;
    double stem_x = 0.5 * head_width;
    int ledger_lines = 0;
    double ll_y = 0.0;

    loia::usize num_of_notes = item->notes().size();
    double min_y = 1000.0; // just a very large value
    for (loia::usize i = 0; i < num_of_notes; ++i) {
        const Note *note = item->notes()[i];
        ChordLayout::set_dot_relative_line(note, 0, ctx);
        TLayout::layout_note(note, ctx.mut_ldata(note));
        // set headWidth to max fret text width
        double fret_width = note->ldata()->bbox().width();
        if (head_width < fret_width) {
            head_width = fret_width;
        }
        // centre fret string on stem
        double x = stem_x - fret_width * 0.5;
        double y =
            note->fixed() ? note->line() * line_dist_value / 2 : tab->phys_string_to_y_offset(note->string()).to_absolute(spatium_value);
        ctx.mut_ldata(note)->set_pos(x, y);
        if (y < min_y) {
            min_y = y;
        }
        int curr_ledger_lines = tab->num_of_tab_ledger_lines(note->string());
        if (curr_ledger_lines > ledger_lines) {
            ledger_lines = curr_ledger_lines;
            ll_y = y;
        }

        // allow extra space for shortened ties; this code must be kept synchronized
        // with the tie positioning code in Tie::slurPos()
        // but the allocation of space needs to be performed here
        const Tie *tie = note->tie_back();
        if (tie && tie->add_to_skyline()) {
            SlurTieLayout::calculate_direction(tie, ctx);
            double overlap = 0.0;     // how much tie can overlap start and end notes
            bool short_start = false; // whether tie should clear start note or not
            const Note *start_note = tie->start_note();
            const Chord *start_chord = start_note ? start_note->chord() : nullptr;
            if (start_chord && start_chord->measure() == item->measure() && start_chord == Navigation::prev_chord_rest(item)) {
                double start_note_width = start_note->width();
                // overlap into start chord?
                // if in start chord, there are several notes or stem and tie in same direction
                if (start_chord->notes().size() > 1 || (start_chord->stem() && start_chord->up() == tie->up())) {
                    // clear start note (1/8 of fret mark width)
                    short_start = true;
                    overlap -= start_note_width * 0.125;
                } else { // overlap start note (by ca. 1/3 of fret mark width)
                    overlap += start_note_width * 0.35;
                }
                // overlap into end chord (this)?
                // if several notes or neither stem or tie are up
                if (item->notes().size() > 1 || (item->stem() && !item->up() && !tie->up())) {
                    // for positive offset:
                    //    use available space
                    // for negative x offset:
                    //    space is allocated elsewhere, so don't re-allocate here
                    if (!real_is_null(note->ldata()->pos().x())) {      // this probably does not work for TAB, as
                        overlap += loia::abs(note->ldata()->pos().x()); // _pos is used to centre the fret on the stem
                    } else {
                        overlap -= fret_width * 0.125;
                    }
                } else {
                    if (short_start) {
                        overlap += fret_width * 0.15;
                    } else {
                        overlap += fret_width * 0.35;
                    }
                }
                double d = loia::max(min_tie_length - overlap, 0.0);
                lll = loia::max(lll, d);
            }
        }
    }

    // create ledger lines, if required (in some historic styles)
    if (ledger_lines > 0) {
        item->resize_ledger_lines_to(ledger_lines, ctx.mut_layout_data());
        double extra_len = 0;
        double ll_x = stem_x - (head_width + extra_len) * 0.5;
        auto &lines = ctx.mut_ldata(item)->ledger_lines;
        for (int i = 0; i < ledger_lines; i++) {
            Chord::LedgerLineData &ldg_lin = lines[i];
            ldg_lin = Chord::LedgerLineData{
                .pos = PointF(ll_x, ll_y),
                .len = head_width + extra_len,
                .track = item->track(),
                .visible = item->visible(),
            };
            TLayout::layout_ledger_line(item, ldg_lin, ctx);
            ll_y += line_dist_value / ledger_lines;
        }
        head_width += extra_len; // include ledger lines extra width in chord width
    }

    // horiz. spacing: leave half width at each side of the (potential) stem
    double half_head_width = head_width * 0.5;
    if (lll < stem_x - half_head_width) {
        lll = stem_x - half_head_width;
    }
    if (rrr < stem_x + half_head_width) {
        rrr = stem_x + half_head_width;
    }
    // align dots to the widest fret mark (not needed in all TAB styles, but harmless anyway)
    ctx.mut_ldata(item)->dot_pos_x = head_width;

    if (item->should_have_stem()) {
        // if stem is required but missing, add it;
        // set stem position (stem length is set in Chord:layoutStem() )
        if (!item->stem()) {
            auto &stem = ctx.mut_ldata(item)->stem.emplace();
            stem.track = item->track();
            apply_stem_overrides(*item, stem);
        }
        item->mut_stem(ctx.mut_layout_data())->pos = StemLayout::tab_stem_pos(item, tab) * spatium_value;
        if (Chord::HookData *hook = item->mut_hook(ctx.mut_layout_data())) {
            if (item->beam()) {
                ctx.mut_ldata(item)->hook.reset();
            } else {
                if (rrr < stem_x + hook->width()) {
                    rrr = stem_x + hook->width();
                }

                hook->pos = item->stem_flag_position();
            }
        }
    } else {
        ctx.mut_ldata(item)->stem.reset();
        ctx.mut_ldata(item)->stem_slash.reset();
        ctx.mut_ldata(item)->hook.reset();
        if (auto *beam = item->beam()) {
            const auto members = beam->rendered_elements().to_vec();
            for (const ChordRest *member : members) BeamLayout::detach_beam_for_layout(ctx.mut_layout_data(), member, false);
        }
    }

    if (!tab->gen_durations()                          // if tab is not set for duration symbols
        || track2voice(item->track())                  // or not in first voice
        || (item->is_grace()                           // no tab duration symbols if grace notes
            && item->beam_mode() == BeamMode::AUTO)) { // and beammode == AUTO
        //
        ctx.mut_ldata(item)->tab_dur.reset(); // clear an existing duration symbol
    } else {
        //
        // tab duration symbols
        //
        // if no previous CR
        // OR symbol repeat set to ALWAYS
        // OR symbol repeat condition is triggered
        // OR duration type and/or number of dots is different from current CR
        // OR chord beam mode not AUTO
        // OR previous CR is a rest
        // AND no not-stem
        // set a duration symbol (trying to re-use existing symbols where existing to minimize
        // symbol creation and deletion)
        bool need_tab_dur = false;
        bool repeat = false;
        if (!item->no_stem()) {
            // check duration of prev. CR segm
            const ChordRest *prev_cr = Navigation::prev_chord_rest(item);
            if (prev_cr == 0) {
                need_tab_dur = true;
            } else if (item->beam_mode() != BeamMode::AUTO || prev_cr->duration_type().type() != item->duration_type().type() ||
                       prev_cr->dots() != item->dots() || prev_cr->tuplet() != item->tuplet() || prev_cr->is_rest()) {
                need_tab_dur = true;
            } else if (tab->sym_repeat() == TablatureSymbolRepeat::ALWAYS ||
                       ((tab->sym_repeat() == TablatureSymbolRepeat::MEASURE || tab->sym_repeat() == TablatureSymbolRepeat::SYSTEM) &&
                        item->measure() != prev_cr->measure())) {
                need_tab_dur = true;
                repeat = true;
            }
        }
        if (need_tab_dur) {
            ChordRest::TabDurationData &td = ctx.mut_ldata(item)->tab_dur.emplace();
            td.tab = tab;
            td.text = tab->duration_string(item->duration_type().type(), item->dots());
            td.repeat = repeat;
            TLayout::layout_tab_duration_symbol(item, td);
            if (min_y < 0) {          // if some fret extends above tab body (like bass strings)
                td.pos.ry() += min_y; // raise duration symbol
                td.bbox = td.bbox.translated(0, min_y);
            }
        } else {
            ctx.mut_ldata(item)->tab_dur.reset();
        }
    } // end of if(duration_symbols)

    if (item->arpeggio()) {
        item->arpeggio()->find_and_attach_to_rendered_chords(ctx.mut_layout_data());
        double y = upnote->pos().y() - upnote->head_height() * .5;
        TLayout::layout_arpeggio(item->arpeggio(), ctx.mut_ldata(item->arpeggio()), ctx.conf());
        lll += item->arpeggio()->width() + spatium_value * .5;
        ctx.mut_ldata(item->arpeggio())->set_pos(-lll, y);

        // handle the special case of _arpeggio->span() > 1
        // in layoutArpeggio2() after page layout has done so we
        // know the y position of the next staves
    }

    // allocate enough room for glissandi
    if (item->ends_note_anchored_line()) {
        if (!item->rtick().is_zero()) { // if not at beginning of measure
            lll += spatium_value * 0.5 + min_tie_length;
        }
        // special case of system-initial glissando final note is handled in Glissando::layout() itself
    }

    if (Chord::HookData *hook = item->mut_hook(ctx.mut_layout_data())) {
        if (item->beam()) {
            ctx.mut_ldata(item)->hook.reset();
        } else if (tab == 0) {
            apply_hook_overrides(*item, *hook);
            TLayout::layout_hook(item, *hook);
            if (item->up()) {
                // hook position is not set yet
                double x = hook->bbox.right() + item->stem_flag_position().x();
                rrr = loia::max(rrr, x);
            }
        }
    }

    if (item->dots()) {
        double x = 0.0;
        // if stems are beside staff, dots are placed near to stem
        if (!tab->stem_through()) {
            // if there is an unbeamed hook, dots should start after the hook
            if (item->hook() && !item->beam()) {
                x = item->hook()->width() + dot_note_distance;
            }
            // if not, dots should start at a fixed distance right after the stem
            else {
                x = ::stafftype_tab_defaultdotdist_x.to_absolute(spatium_value);
            }
            ctx.mut_ldata(item)->dot_pos_x = x;
        }
        // if stems are through staff, use dot position computed above on fret mark widths
        else {
            x = item->dot_pos_x() + dot_note_distance +
                (item->dots() - 1) * ctx.conf().style_s(Sid::DOT_DOT_DISTANCE).val() * spatium_value;
        }
        x += item->sym_width(SymId::AUGMENTATION_DOT);
        rrr = loia::max(rrr, x);
    }

    ctx.mut_ldata(item)->space_lw = lll;
    ctx.mut_ldata(item)->space_rw = rrr;

    double grace_mag = ctx.conf().style_d(Sid::GRACE_NOTE_MAG);

    const auto grace_notes_before = item->Chord::grace_notes_before();
    loia::usize nb = grace_notes_before.size();
    if (nb) {
        double xl = -(item->space_lw() + min_note_distance);
        for (int i = static_cast<int>(nb) - 1; i >= 0; --i) {
            const Chord *c = grace_notes_before[i];
            xl -= c->space_rw() /* * 1.2*/;
            ctx.mut_ldata(c)->set_pos(xl, 0);
            xl -= c->space_lw() + min_note_distance * grace_mag;
        }
        if (-xl > item->space_lw()) {
            ctx.mut_ldata(item)->space_lw = item->space_lw() - xl;
        }
    }
    const auto gna = item->grace_notes_after();
    loia::usize na = gna.size();
    if (na) {
        // get factor for start distance after main note. Values found by testing.
        double fc;
        switch (item->duration_type().type()) {
            case DurationType::V_LONG: fc = 3.8; break;
            case DurationType::V_BREVE: fc = 3.8; break;
            case DurationType::V_WHOLE: fc = 3.8; break;
            case DurationType::V_HALF: fc = 3.6; break;
            case DurationType::V_QUARTER: fc = 2.1; break;
            case DurationType::V_EIGHTH: fc = 1.4; break;
            case DurationType::V_16TH: fc = 1.2; break;
            default: fc = 1;
        }
        double xr = fc * (item->space_rw() + min_note_distance);
        for (int i = 0; i <= static_cast<int>(na) - 1; i++) {
            const Chord *c = gna[i];
            xr += c->space_lw() * (i == 0 ? 1.3 : 1);
            ctx.mut_ldata(c)->set_pos(xr, 0);
            xr += c->space_rw() + min_note_distance * grace_mag;
        }
        if (xr > item->space_rw()) {
            ctx.mut_ldata(item)->space_rw = xr;
        }
    }
    for (const EngravingItem *e : item->el()) {
        TLayout::layout_item(e, ctx);
        if (e->is_chord_line()) {
            RectF tbbox = e->ldata()->bbox().translated(e->pos());
            double lx = tbbox.left();
            double rx = tbbox.right();
            if (-lx > item->space_lw()) {
                ctx.mut_ldata(item)->space_lw = item->space_lw() - lx;
            }
            if (rx > item->space_rw()) {
                ctx.mut_ldata(item)->space_rw = rx;
            }
        }
    }

    for (loia::usize i = 0; i < num_of_notes; ++i) {
        layout_note2(item->notes()[i], ctx);
    }

    if (Chord::StemSlashData *slash = item->mut_stem_slash(ctx.mut_layout_data())) {
        apply_stem_slash_overrides(*item, *slash);
        TLayout::layout_stem_slash(item, *slash, ctx.conf());
    }

    fill_shape(item, ctx.mut_ldata(item), ctx.conf());
    layout_lv_articulation(item, ctx);

    create_paren_groups(ctx.mut_layout_data(), item);
    ParenthesisLayout::layout_chord_parentheses(item, ctx.mut_ldata(item));

    refresh_shape(ctx.mut_layout_data(), item);
}

void ChordLayout::layout_lv_articulation(const Chord *item, LayoutContext &ctx) {
    // Laissez vib ties must be layed out with the rest of the note, as they need to be taken into account for horizontal spacing
    for (const Articulation *a : item->articulations()) {
        if (a->is_laissez_vib()) {
            // Must set direction before laying out
            if (item->measure()->rendered().has_voices(a->staff_idx(), item->tick(), item->actual_ticks()) &&
                a->anchor() == ArticulationAnchor::AUTO) {
                a->set_up(item->up(), ctx.mut_layout_data()); // if there are voices place articulation at stem
            } else if (a->anchor() == ArticulationAnchor::AUTO) {
                a->set_up(!item->up(), ctx.mut_layout_data()); // place articulation at note head
            } else {
                a->set_up(a->anchor() == ArticulationAnchor::TOP, ctx.mut_layout_data());
            }

            TLayout::layout_item(a, ctx);

            const Articulation::LayoutData *ldata = a->ldata();
            const double sp = a->spatium();
            const Note *note = ldata->up() ? item->up_note() : item->down_note();
            const int up_dir = ldata->up() ? -1 : 1;
            const double note_height = note->height();

            PointF result = note->pos() + item->pos();
            double center = SlurTieLayout::note_optical_center_for_tie(note, ldata->up);
            Spatium visual_inset_sp = 0.0_sp;
            if (note->head_group() == NoteHeadGroup::HEAD_SLASH || note->should_hide_fret()) {
                visual_inset_sp = 0.2_sp;
            } else if (item->up() && ldata->up) {
                visual_inset_sp = 0.7_sp;
            } else {
                visual_inset_sp = 0.1_sp;
            }
            double visual_inset = visual_inset_sp.to_absolute(sp);

            result.rx() += center + visual_inset - ldata->bbox().left();
            result.ry() += (note_height / 2 + 0.2 * sp) * up_dir;

            ctx.mut_ldata(a)->set_pos(result);
        }
    }
}

//---------------------------------------------------------
//   layoutNotesSpanners
//---------------------------------------------------------

void ChordLayout::layout_spanners(const Chord *item, LayoutContext &ctx) {
    for (const Note *n : item->notes()) {
        const Tie *tie = n->tie_for();
        if (tie) {
            TLayout::layout_tie(tie, ctx);
        }
        for (const Spanner *sp : n->spanner_back()) {
            TLayout::layout_spanner(sp, ctx);
        }
        for (const Spanner *sp : n->spanner_for()) {
            if ((sp->is_glissando() || sp->is_guitar_bend()) && sp->tick2() >= ctx.state().page()->end_tick()) {
                TLayout::layout_spanner(sp, ctx);
            }
        }
    }
}

//---------------------------------------------------------
//   layoutArticulations
//    layout tenuto and staccato
//    called before layouting slurs
//---------------------------------------------------------

void ChordLayout::layout_articulations(const Chord *item, LayoutContext &ctx) {
    for (const Chord *gc : item->grace_notes()) {
        layout_articulations(gc, ctx);
    }

    if (item->articulations().empty()) {
        return;
    }
    const Staff *st = item->staff();
    const StaffType *staff_type = st->staff_type_for_element(item);
    double mag = (staff_type->is_small() ? ctx.conf().style_d(Sid::SMALL_STAFF_MAG) : 1.0) * staff_type->user_mag();
    double spatium_value = ctx.conf().spatium() * mag;
    double line_dist_value = spatium_value * staff_type->line_distance().val() / 2;
    const double min_dist = ctx.conf().style_absolute(Sid::ARTICULATION_MIN_DISTANCE) * mag;
    const ArticulationStemSideAlign articulation_h_align =
        static_cast<ArticulationStemSideAlign>(ctx.conf().style_v(Sid::ARTICULATION_STEM_H_ALIGN).to_int());
    const bool keep_artics_together = ctx.conf().style_b(Sid::ARTICULATION_KEEP_TOGETHER);
    const double stem_side_distance = ctx.conf().style_absolute(Sid::PROPERTY_DISTANCE_STEM) * mag;
    const double head_side_distance = ctx.conf().style_absolute(Sid::PROPERTY_DISTANCE_HEAD) * mag;
    const double tenuto_additional_tie_distance = 0.6 * spatium_value;
    const double staccato_additional_tie_distance = 0.4 * spatium_value;

    int num_close_artics = 0;
    bool has_staff_artics_up = false;
    bool has_staff_artics_down = false;
    if (keep_artics_together) {
        // find out how many close-to-note artics there are, and whether there is a staff-anchored artic to align to
        for (const Articulation *a : item->articulations()) {
            if (!a->visible()) {
                continue;
            }
            if (a->layout_close_to_note()) {
                ++num_close_artics;
            } else {
                if (a->up()) {
                    has_staff_artics_up = true;
                } else {
                    has_staff_artics_down = true;
                }
                if (has_staff_artics_down && has_staff_artics_up) {
                    break; // nothing more to be learned now
                }
            }
        }
    }

    //
    //    determine direction
    //    place tenuto and staccato
    //

    const Articulation *prev_visible_articulation = nullptr;
    for (const Articulation *a : item->articulations()) {
        if (item->measure()->rendered().has_voices(a->staff_idx(), item->tick(), item->actual_ticks()) &&
            a->anchor() == ArticulationAnchor::AUTO) {
            a->set_up(item->up(), ctx.mut_layout_data()); // if there are voices place articulation at stem
        } else if (a->anchor() == ArticulationAnchor::AUTO) {
            if (a->is_ornament()) {
                bool odd_voice = item->track() % 2;
                a->set_up(!odd_voice, ctx.mut_layout_data());
            } else if (a->sym_id() >= SymId::ARTIC_MARCATO_ABOVE && a->sym_id() <= SymId::ARTIC_MARCATO_TENUTO_BELOW) {
                a->set_up(true, ctx.mut_layout_data()); // Gould, p. 117: strong accents above staff
            } else {
                a->set_up(!item->up(), ctx.mut_layout_data()); // place articulation at note head
            }
        } else {
            a->set_up(a->anchor() == ArticulationAnchor::TOP, ctx.mut_layout_data());
        }

        if (!a->layout_close_to_note()) {
            continue;
        }

        bool bottom = !a->up();       // true: articulation is below chord;  false: articulation is above chord
        TLayout::layout_item(a, ctx); // must be done after assigning direction, or else symId is not reliable
        bool leave_tie_space = leave_space_for_tie(a);

        bool head_side = bottom == item->up();
        double y = 0.0;
        double x;
        if ((!head_side || !a->is_basic_articulation()) && item->stem()) {
            switch (articulation_h_align) {
                case ArticulationStemSideAlign::STEM: x = item->stem()->width() * .5; break;
                case ArticulationStemSideAlign::NOTEHEAD: x = item->up() ? item->down_note()->notehead_center_x() : center_x(item); break;
                case ArticulationStemSideAlign::AVERAGE:
                default:
                    x = item->up() ? (item->stem()->width() * .5 + item->down_note()->notehead_center_x()) * .5 :
                                     (item->stem()->width() * .5 + center_x(item)) * .5;
                    break;
            }
            if (item->up()) {
                x = item->down_note()->pos().x() + item->down_note()->bbox_right_pos() - x;
            }
        } else {
            x = center_x(item);
        }

        if (bottom) {
            if (!head_side && item->stem()) {
                double stem_bottom = item->stem()->bbox.translated(item->stem()->effective_pos()).bottom();
                // Check if there's a hook, because the tip of the hook always extends slightly past the end of the stem
                if (const Chord::HookData *hook = item->hook()) {
                    y = hook->bbox.translated(hook->effective_pos()).bottom();
                } else {
                    y = stem_bottom;
                }
                int line = loia::round((y + line_dist_value) / line_dist_value);
                int lines = 2 * (staff_type->lines() - 1);
                if (line < lines && !(line % 2)) {
                    line += 1;
                }
                double dist = (line * line_dist_value) - stem_bottom;
                bool has_beam = item->beam() || (item->tremolo_two_chord());
                if (line < lines && has_beam && dist < stem_side_distance) {
                    // beams can give stems weird unpredictable lengths, so we should enforce min
                    // distance even inside the staff

                    // adjust downwards a space but stop at the bottom of the staff
                    line = loia::min(line + 2, lines);
                }
                if (line < lines) { // align between staff lines
                    y = line * line_dist_value;
                    y -= a->height() * .5;
                } else if (line == lines) {
                    y = stem_side_distance + (lines * line_dist_value);
                } else {
                    y += stem_side_distance;
                }
            } else {
                x = center_x(item);
                int lines = (staff_type->lines() - 1) * 2;
                int line = loia::max(item->down_line(), -1);
                bool adjust_artic = (a->up() && has_staff_artics_up) || (!a->up() && has_staff_artics_down);
                if (keep_artics_together && adjust_artic && num_close_artics > 0) {
                    line = loia::max(line, lines - (1 + (num_close_artics * 2)));
                }
                if (line < lines - 1) {
                    if (leave_tie_space && line % 2) {
                        line += 1;
                    }
                    y = ((line & ~1) + 3) * line_dist_value;
                    y -= a->height() * .5;
                } else {
                    y = item->down_pos() + 0.5 * item->down_note()->head_height() + head_side_distance;
                    if (leave_tie_space) {
                        y += a->is_staccato() ? staccato_additional_tie_distance : tenuto_additional_tie_distance;
                    }
                }
            }
            if (prev_visible_articulation && (prev_visible_articulation->up() == a->up())) {
                int staff_bottom = (staff_type->lines() - 2) * 2;
                if ((head_side && item->down_line() < staff_bottom) ||
                    (!head_side && !engrave::base::real_is_equal_or_more(y, (staff_bottom + 1) * line_dist_value))) {
                    y += spatium_value;
                } else {
                    y += prev_visible_articulation->height() + min_dist;
                }
            }
            // center symbol
        } else { // topside
            if (!head_side && item->stem()) {
                double stem_top = item->stem()->bbox.translated(item->stem()->effective_pos()).top();
                // Check if there's a hook, because the tip of the hook always extends slightly past the end of the stem
                if (const Chord::HookData *hook = item->hook()) {
                    y = hook->bbox.translated(hook->effective_pos()).top();
                } else {
                    y = stem_top;
                }
                int line = loia::round((y - line_dist_value) / line_dist_value);
                if (line > 0 && !(line % 2)) {
                    line -= 1;
                }
                double dist = stem_top - (line * line_dist_value);
                bool has_beam = item->beam() || item->tremolo_two_chord();
                if (line > 0 && has_beam && dist < stem_side_distance) {
                    // beams can give stems weird unpredictable lengths, so we should enforce min
                    // distance even inside the staff

                    // adjust upwards a space but stop at the top of the staff
                    line = loia::max(line - 2, 0);
                }

                if (line > 0) { // align between staff lines
                    y = line * line_dist_value;
                    y += a->height() * .5;
                } else if (line == 0) {
                    y = -stem_side_distance;
                } else {
                    y -= stem_side_distance;
                }
            } else {
                x = center_x(item);
                int lines = (staff_type->lines() - 1) * 2;
                int line = loia::min(item->up_line(), lines + 1);
                bool adjust_artic = (a->up() && has_staff_artics_up) || (!a->up() && has_staff_artics_down);
                if (keep_artics_together && adjust_artic && num_close_artics > 0) {
                    line = loia::min(line, 1 + (num_close_artics * 2));
                }
                if (line > 1) {
                    if (leave_tie_space && line % 2) {
                        line -= 1;
                    }
                    y = (((line + 1) & ~1) - 3) * line_dist_value;
                    y += a->height() * .5;
                } else {
                    y = item->up_pos() - 0.5 * item->down_note()->head_height() - head_side_distance;
                    if (leave_tie_space) {
                        y -= a->is_staccato() ? staccato_additional_tie_distance : tenuto_additional_tie_distance;
                    }
                }
            }
            if (prev_visible_articulation && (prev_visible_articulation->up() == a->up())) {
                if ((head_side && item->up_line() > 2) || (!head_side && !engrave::base::real_is_equal_or_less(y, 0.0))) {
                    y -= item->spatium();
                } else {
                    y -= prev_visible_articulation->height() + min_dist;
                }
            }
        }
        x -= a->ldata()->optical_center();
        ctx.mut_ldata(a)->set_pos(x, y);
        if (a->visible()) {
            prev_visible_articulation = a;
        }
        //            measure()->system()->staff(a->staffIdx())->skyline().add(a->shape().translated(a->pos() + segment()->pos() + measure()->pos()));
    }
}

//---------------------------------------------------------
//   layoutArticulations2
//    Called after layouting systems
//    Tentatively layout all articulations
//    To be finished after laying out slurs
//---------------------------------------------------------

void ChordLayout::layout_articulations2(const Chord *item, LayoutContext &ctx, bool layout_on_cross_beam_side) {
    ArticulationStemSideAlign articulation_h_align =
        static_cast<ArticulationStemSideAlign>(ctx.conf().style_v(Sid::ARTICULATION_STEM_H_ALIGN).to_int());
    for (const Chord *gc : item->grace_notes()) {
        layout_articulations2(gc, ctx);
    }

    if (item->articulations().empty()) {
        return;
    }
    double head_side_x = center_x(item);
    double stem_side_x = head_side_x;
    if (item->stem()) {
        switch (articulation_h_align) {
            case ArticulationStemSideAlign::STEM: stem_side_x = item->stem()->width() * .5; break;
            case ArticulationStemSideAlign::NOTEHEAD:
                stem_side_x = item->up() ? item->down_note()->notehead_center_x() : center_x(item);
                break;
            case ArticulationStemSideAlign::AVERAGE:
            default:
                stem_side_x = item->up() ? (item->stem()->width() * .5 + item->down_note()->notehead_center_x()) * .5 :
                                           (item->stem()->width() * .5 + center_x(item)) * .5;
                break;
        }
        if (item->up()) {
            stem_side_x = item->down_note()->pos().x() + item->down_note()->bbox_right_pos() - stem_side_x;
        }
    }

    double stac_accent_kern = 0.2 * item->spatium();
    double mag = item->mag();
    double min_dist = ctx.conf().style_absolute(Sid::ARTICULATION_MIN_DISTANCE) * mag;
    double staff_dist = ctx.conf().style_absolute(Sid::PROPERTY_DISTANCE) * mag;
    double stem_dist = ctx.conf().style_absolute(Sid::PROPERTY_DISTANCE_STEM) * mag;
    double note_dist = ctx.conf().style_absolute(Sid::PROPERTY_DISTANCE_HEAD) * mag;
    double y_offset = item->staff_offset_y();

    double chord_top_y = item->up_pos() - 0.5 * item->up_note()->head_height() + y_offset;   // note position of highest note
    double chord_bot_y = item->down_pos() + 0.5 * item->up_note()->head_height() + y_offset; // note position of lowest note

    double staff_top_y = -staff_dist + y_offset;
    double staff_bot_y = item->staff()->staff_height(item->tick()) + staff_dist + y_offset;

    // avoid collisions of staff articulations with chord notes:
    // gap between note and staff articulation is distance0 + 0.5 spatium

    if (item->stem()) {
        // Check if there's a hook, because the tip of the hook always extends slightly past the end of the stem
        if (item->up()) {
            double tip = item->hook() ? item->hook()->bbox.translated(item->hook()->effective_pos()).top() :
                                        item->stem()->bbox.translated(item->stem()->effective_pos()).top();

            chord_top_y = tip + y_offset;
        } else {
            double tip = item->hook() ? item->hook()->bbox.translated(item->hook()->effective_pos()).bottom() :
                                        item->stem()->bbox.translated(item->stem()->effective_pos()).bottom();

            chord_bot_y = tip + y_offset;
        }
    }

    //
    //    place all articulations with anchor at chord/rest
    //
    chord_top_y -= item->up() ? stem_dist : note_dist;
    chord_bot_y += item->up() ? note_dist : stem_dist;
    // add space for staccato and tenuto marks which may have been previously laid out
    for (const Articulation *a : item->articulations()) {
        ArticulationAnchor aa = a->anchor();
        if (a->layout_close_to_note() && a->visible() && aa == ArticulationAnchor::AUTO) {
            if (a->up()) {
                chord_top_y = a->y() - a->height() - min_dist + y_offset;
            } else {
                chord_bot_y = a->y() + a->height() + min_dist + y_offset;
            }
        }
    }

    for (const Articulation *a : item->articulations()) {
        if (layout_on_cross_beam_side && !a->is_on_cross_beam_side()) {
            continue;
        }
        if (!a->layout_close_to_note()) {
            continue;
        }
        if (a->up()) {
            if (a->visible()) {
                chord_top_y = a->y() - a->height() - min_dist + y_offset;
            }
        } else {
            if (a->visible()) {
                chord_bot_y = a->y() + a->height() + min_dist + y_offset;
            }
        }
    }
    //
    //    now place all articulations with staff top or bottom anchor, or chord anchor for artics that don't layout close to note
    //
    staff_top_y = loia::min(staff_top_y, chord_top_y);
    staff_bot_y = loia::max(staff_bot_y, chord_bot_y);
    const Articulation *stacc = nullptr;
    for (const Articulation *a : item->articulations()) {
        double kearn_height = 0.0;
        if ((layout_on_cross_beam_side && !a->is_on_cross_beam_side()) || a->is_laissez_vib()) {
            continue;
        }

        if (a->is_staccato()) {
            stacc = a;
        } else if (stacc && a->is_accent() && stacc->up() == a->up() &&
                   (engrave::base::real_is_equal_or_less(stacc->ldata()->pos().y(), 0.0) ||
                    engrave::base::real_is_equal_or_more(stacc->ldata()->pos().y(), item->staff()->staff_height(item->tick())))) {
            // obviously, the accent doesn't have a cutout, so this value just artificially moves the stacc
            // and accent closer to each other to simulate some kind of kerning. Looks great using all musescore fonts,
            // though there is a possibility that a different font which has vertically-asymmetrical accents
            // could make this look bad.
            kearn_height = stac_accent_kern;
            stacc = nullptr;
        } else {
            stacc = nullptr;
        }

        if (!a->layout_close_to_note()) {
            TLayout::layout_item(a, ctx);
            if (a->up()) {
                ctx.mut_ldata(a)->set_pos(!item->up() || !a->is_basic_articulation() ? head_side_x : stem_side_x,
                                          staff_top_y + kearn_height - y_offset);
                if (a->visible()) {
                    staff_top_y = a->y() - a->height() - min_dist + y_offset;
                }
            } else {
                ctx.mut_ldata(a)->set_pos(item->up() || !a->is_basic_articulation() ? head_side_x : stem_side_x,
                                          staff_bot_y - kearn_height - y_offset);
                if (a->visible()) {
                    staff_bot_y = a->y() + a->height() + min_dist + y_offset;
                }
            }
            ctx.mut_ldata(a)->move_x(-a->ldata()->optical_center());
        }

        if (!a->is_on_cross_beam_side()) {
            if (a->layout_close_to_note()) {
                const Measure *meas = a->measure();
                System *sys = meas->system();
                if (sys) {
                    sys->staff(a->v_staff_idx())->skyline().add(a->shape().translate(a->system_pos() + item->staff_offset()));
                }
            } else {
                Autoplace::autoplace_segment_element(a, ctx.mut_ldata(a), a->up(), true);
            }
            if (a->add_to_skyline()) {
                a->segment()
                    ->staff_shape(a->v_staff_idx(), ctx.mut_layout_data())
                    .add(a->shape().translated(a->pos() + item->pos() + item->staff_offset()));
            }
        }
    }
}

//---------------------------------------------------------
//   layoutArticulations3
//    Called after layouting slurs
//    Fix up articulations that need to go outside the slur
//---------------------------------------------------------

void ChordLayout::layout_articulations3(const Chord *item, const Slur *slur, LayoutContext &ctx) {
    const SlurTieSegmentData *ss;
    if (item == slur->start_cr()) {
        ss = slur->front_slur_segment();
    } else if (item == slur->end_cr()) {
        ss = slur->back_slur_segment();
    } else {
        return;
    }
    if (!ss) {
        return;
    }
    const Segment *s = item->segment();
    const Measure *m = item->measure();
    SysStaff *item_staff = m->system() ? m->system()->staff(item->v_staff_idx()) : nullptr;
    SysStaff *slur_staff = m->system() ? m->system()->staff(ss->v_staff_idx()) : nullptr;
    PointF item_staff_pos = item_staff ? PointF(0.0, item_staff->y()) : PointF();
    PointF slur_staff_pos = item_staff ? PointF(0.0, slur_staff->y()) : PointF();
    for (auto iter = item->articulations().begin(); iter != item->articulations().end(); ++iter) {
        const Articulation *a = *iter;
        if (a->layout_close_to_note() || !a->autoplace() || !slur->add_to_skyline()) {
            continue;
        }
        Shape a_shape = a->shape().translate(a->pos() + item->pos() + s->pos() + m->pos() + item->staff_offset() + item_staff_pos);
        Shape s_shape = ss->shape.translated(ss->effective_pos() + slur_staff_pos);
        static const auto ignored_types = [] {
            constexpr ElementType entries[] = {ElementType::HAMMER_ON_PULL_OFF_TEXT};
            return loia::FlatSet<ElementType>::from_span(entries);
        }();
        s_shape.remove_types(ignored_types);
        double min_dist = ctx.conf().style_absolute(Sid::ARTICULATION_MIN_DISTANCE);
        bool slur_below_articulation = a->up() && !(ss->v_staff_idx() < item->v_staff_idx());
        double vert_clearance = slur_below_articulation ? a_shape.vertical_clearance(s_shape) : s_shape.vertical_clearance(a_shape);
        if (vert_clearance < min_dist) {
            min_dist += slur->up() ? loia::max(a_shape.min_vertical_distance(s_shape), 0.0) :
                                     loia::max(s_shape.min_vertical_distance(a_shape), 0.0);
            min_dist *= slur->up() ? -1 : 1;
            for (auto iter2 = iter; iter2 != item->articulations().end(); ++iter2) {
                const Articulation *aa = *iter2;
                ctx.mut_ldata(aa)->move_y(min_dist);
                if (item_staff && aa->add_to_skyline()) {
                    SystemLayout::update_skyline_for_element(aa, m->system(), min_dist);
                    for (ShapeElement &sh : s->staff_shape(item->v_staff_idx(), ctx.mut_layout_data()).elements()) {
                        if (sh.item() == aa) {
                            sh.translate(0.0, min_dist);
                        }
                    }
                }
            }
        }
    }
}

void ChordLayout::refresh_shape(LayoutDataStore &store, const Chord *item) {
    if (!item->ldata()->is_set_shape()) return;
    fill_shape(item, store.mut_data(*item));
    const Chord *owner = item->is_grace() ? to_chord(item->ownership_parent()) : item;
    auto refresh_segment = [&](const Segment *segment) {
        if (!segment) return;
        const auto count = segment->shapes().size();
        const auto refresh_staff = [&](staff_idx_t staff) {
            if (staff < count && !segment->staff_shape(staff).empty()) segment->create_shape(staff, store);
        };

        // A pre-appended grace group can write to other staff shapes and its rectangles
        // outlive the LayoutContext attachment. Keep the ordered sweep for those segments
        // and for spanning arpeggios.
        if (segment->has_pre_appended_items() || segment->has_pre_appended_shapes() || item->span_arpeggio() ||
            (item->arpeggio() && item->arpeggio()->cross_staff())) {
            segment->clear_pre_appended_shapes(store);
            for (staff_idx_t staff = 0; staff < count; ++staff) refresh_staff(staff);
            return;
        }

        const auto authored = owner->staff_idx();
        const auto visual = owner->v_staff_idx();
        refresh_staff(loia::min(authored, visual));
        if (visual != authored) refresh_staff(loia::max(authored, visual));
    };
    refresh_segment(item->segment());
    if (item->is_grace_after()) refresh_segment(grace_notes_after_segment(owner));
}

//! May be called again when the chord is added to or removed from a beam.
void ChordLayout::layout_stem(const Chord *item, const LayoutContext &ctx) {

    if (Chord::StemData *stem = item->mut_stem(ctx.mut_layout_data())) apply_stem_overrides(*item, *stem);

    // Stem needs to know hook's bbox and SMuFL anchors.
    // This is done before calcDefaultStemLength because the presence or absence of a hook affects stem length
    if (Chord::HookData *hook = item->mut_hook(ctx.mut_layout_data())) {
        hook->set_hook_type(item->up() ? item->duration_type().hooks() : -item->duration_type().hooks(),
                            item->style().style_b(Sid::USE_STRAIGHT_NOTE_FLAGS));
        apply_hook_overrides(*item, *hook);
        TLayout::layout_hook(item, *hook);
    }

    // we should calculate default stem length for this chord even if it doesn't have a stem
    // because this length is used for tremolos or other things that attach to where the stem WOULD be
    ctx.mut_ldata(item)->default_stem_length = StemLayout::calc_default_stem_length(item, ctx);

    Chord::StemData *stem = item->mut_stem(ctx.mut_layout_data());
    if (!stem) {
        ctx.mut_ldata(item)->stem_slash.reset();
        refresh_shape(ctx.mut_layout_data(), item);
        return;
    }

    stem->pos.set_x(StemLayout::stem_pos_x(item));

    stem->set_base_length(Spatium::from_absolute(item->default_stem_length(), item->spatium()));
    apply_stem_overrides(*item, *stem);
    TLayout::layout_stem(item, *stem, ctx.conf());

    // And now we need to set the position of the flag.
    if (Chord::HookData *hook = item->mut_hook(ctx.mut_layout_data())) {
        hook->pos = item->stem_flag_position();
    }

    // Add Stem slash
    if ((item->show_stem_slash()) && !(item->beam() && item->beam()->rendered_elements().front() != item)) {
        if (!item->stem_slash()) {
            auto &slash = ctx.mut_ldata(item)->stem_slash.emplace();
            slash.track = item->track();
        }
        Chord::StemSlashData *slash = item->mut_stem_slash(ctx.mut_layout_data());
        apply_stem_slash_overrides(*item, *slash);
        TLayout::layout_stem_slash(item, *slash, ctx.conf());
    } else if (item->stem_slash()) {
        ctx.mut_ldata(item)->stem_slash.reset();
    }
    refresh_shape(ctx.mut_layout_data(), item);
}

bool ChordLayout::compute_up_beam_case(const Chord *item, const Beam *beam) {
    if (beam->cross()) {
        return item->is_below_cross_beam(beam);
    } else if (beam->has_manual_beam_position()) {
        return is_chord_pos_below_beam(item, beam);
    }

    return beam->up();
}

void ChordLayout::update_ledger_lines(const Chord *item, LayoutContext &ctx) {
    // initialize for palette
    track_idx_t track = 0; // the track lines belong to
    // the line pos corresponding to the bottom line of the staff
    int line_below = 8; // assuming 5-lined "staff"
    double line_distance = 1;
    bool staff_visible = true;
    int step_offset = 0; // for staff type changes with a step offset
    bool is_jianpu = false;

    const Segment *segment = item->segment();

    if (segment) { //not palette
        Fraction tick = segment->tick();
        staff_idx_t idx = item->staff_idx() + item->staff_move();
        track = staff2track(idx);
        const Staff *st = ctx.dom().staff(idx);
        line_below = (st->lines(tick) - 1) * 2;
        line_distance = st->line_distance(tick);
        staff_visible = !st->is_lines_invisible(tick);
        step_offset = st->staff_type(tick)->step_offset();
        is_jianpu = st->is_jianpu_staff(tick);
    }

    // need ledger lines?
    if (is_jianpu || (item->down_line() + step_offset <= line_below + 1 && item->up_line() + step_offset >= -1)) {
        item->resize_ledger_lines_to(0, ctx.mut_layout_data());
        return;
    }

    // the extra length of a ledger line to be added on each side of the notehead
    const double extra_len = ctx.conf().style().style_absolute(Sid::LEDGER_LINE_LENGTH);

    bool visible = false;

    struct LedgerLineSpec {
        int line;
        double min_x, max_x;
        bool visible;
        bool accidental;
    };

    loia::Vec<LedgerLineSpec> ledger_line_data;

    // scan chord notes, collecting visibility and x and y extrema
    // NOTE: notes are sorted from bottom to top (line no. decreasing)
    // notes are scanned twice from outside (bottom or top) toward the staff
    // each pass stops at the first note without ledger lines
    int n = static_cast<int>(item->notes().size());

    for (const bool top_to_bottom : loia::Array{false, true}) {
        const int from = top_to_bottom ? n - 1 : 0;
        const int delta = top_to_bottom ? -1 : 1;
        loia::Vec<LedgerLineSpec> vec_lines;
        double hw = 0.0;
        double min_x = loia::max_value<double>();
        double max_x = loia::min_positive<double>();
        int min_line = 0;
        int max_line = line_below;

        for (int i = from; i < n && i >= 0; i += delta) {
            const Note *note = item->notes()[i];
            int l = note->line() + step_offset;

            // if 1st pass and note not below staff or 2nd pass and note not above staff
            if ((!top_to_bottom && l <= line_below + 1) || (top_to_bottom && l >= -1)) {
                break; // stop this pass
            }
            // round line number to even number toward 0
            if (l < 0) {
                l = (l + 1) & ~1;
            } else {
                l = l & ~1;
            }

            if (note->display_visible()) { // if one note is visible,
                visible = true;            // all lines between it and the staff are visible
            }
            hw = loia::max(hw, note->head_width());

            // Experimental:
            // shorten ledger line to avoid collisions with accidentals
            // TODO: do something with the following `accid` flag
            //
            // bool accid = (note->accidental() && note->line() >= (l-1) && note->line() <= (l+1) );

            // ledger lines need the leftmost point of the notehead with a respect of bbox
            const double x = note->pos().x() + note->bbox_x_shift();
            if (x - extra_len * note->mag() < min_x) {
                min_x = x - extra_len * note->mag();
                // increase width of all lines between this one and the staff
                for (auto &d : vec_lines) {
                    if (!d.accidental && ((l < 0 && d.line >= l) || (l > 0 && d.line <= l))) {
                        d.min_x = min_x;
                    }
                }
            }
            // same for left side
            if (x + hw + extra_len * note->mag() > max_x) {
                max_x = x + hw + extra_len * note->mag();
                for (auto &d : vec_lines) {
                    if ((l < 0 && d.line >= l) || (l > 0 && d.line <= l)) {
                        d.max_x = max_x;
                    }
                }
            }

            // check if note vert. pos. is outside current range
            // and, if so, add data for new line(s)
            if (l < min_line) {
                for (int i1 = l; i1 < min_line; i1 += 2) {
                    vec_lines.emplace_back(LedgerLineSpec{/*line=*/i1,
                                                          /*minX=*/min_x,
                                                          /*maxX=*/max_x,
                                                          /*visible=*/visible,
                                                          /*accidental=*/false});
                }
                min_line = l;
            }
            if (l > max_line) {
                for (int i1 = max_line + 2; i1 <= l; i1 += 2) {
                    vec_lines.emplace_back(LedgerLineSpec{/*line=*/i1,
                                                          /*minX=*/min_x,
                                                          /*maxX=*/max_x,
                                                          /*visible=*/visible,
                                                          /*accidental=*/false});
                }
                max_line = l;
            }
        }
        if (min_line < 0 || max_line > line_below) {
            ledger_line_data.append_range(vec_lines.as_span());
        }
    }

    double spatium_value = item->spatium();
    double step_distance = line_distance * 0.5;
    item->resize_ledger_lines_to(ledger_line_data.size(), ctx.mut_layout_data());
    auto &lines = ctx.mut_ldata(item)->ledger_lines;
    for (loia::usize i = 0; i < ledger_line_data.size(); ++i) {
        const LedgerLineSpec &lld = ledger_line_data[i];
        Chord::LedgerLineData &h = lines[i];
        h = Chord::LedgerLineData{
            .pos = PointF(lld.min_x, lld.line * spatium_value * step_distance),
            .len = lld.max_x - lld.min_x,
            .track = track,
            .visible = lld.visible && staff_visible,
        };
    }

    for (Chord::LedgerLineData &ll : lines) {
        TLayout::layout_ledger_line(item, ll, ctx);
    }
}

bool ChordLayout::is_chord_pos_below_beam(const Chord *item, const Beam *beam) {
    PointF start_anchor = beam->start_anchor();
    PointF end_anchor = beam->end_anchor();

    if (beam->beam_fragments().empty() || start_anchor.is_null() || end_anchor.is_null()) {
        return beam->cross() ? item->is_below_cross_beam(beam) : beam->up();
    }

    const Note *base_note = item->up() ? item->down_note() : item->up_note();
    double note_y = base_note->page_pos().y();

    if (item == beam->rendered_elements().front()) {
        return note_y > start_anchor.y();
    }

    if (item == beam->rendered_elements().back()) {
        return note_y > end_anchor.y();
    }

    PointF note_anchor = BeamLayout::chord_beam_anchor(beam, item, ChordBeamAnchorType::MIDDLE);
    double note_x = note_anchor.x();

    double proportion_along_x = engrave::base::real_is_equal(start_anchor.x(), end_anchor.x()) ?
                                    0.0 :
                                    (note_x - start_anchor.x()) / (end_anchor.x() - start_anchor.x());
    double desired_y = proportion_along_x * (end_anchor.y() - start_anchor.y()) + start_anchor.y();
    return note_y > desired_y;
}

bool ChordLayout::is_chord_pos_below_trem(const Chord *item, const TremoloTwoChord *trem) {
    if (!item || !trem || !trem->ldata()->is_valid()) {
        return true;
    }
    const Note *base_note = item->up() ? item->down_note() : item->up_note();
    double note_y = base_note->page_pos().y();

    PointF start_anchor = trem->start_anchor();
    PointF end_anchor = trem->end_anchor();

    if (start_anchor.is_null() || end_anchor.is_null()) {
        return trem->cross_staff_beam_between() ? item->is_below_cross_beam(trem) : trem->up();
    }

    if (item == trem->chord1()) {
        return note_y > start_anchor.y();
    }

    return note_y > end_anchor.y();
}

bool ChordLayout::compute_up_tremolo_case(const Chord *item, const TremoloTwoChord *tremolo, const LayoutContext &ctx) {
    const Chord *c1 = tremolo->chord1();
    const Chord *c2 = tremolo->chord2();
    if (!c1 || !c2) {
        return true;
    }
    bool cross = c1->staff_move() != c2->staff_move();
    if (item == c1) {
        // we have to lay out the tremolo because it hasn't been laid out at all yet, and we need its direction
        TremoloLayout::layout(tremolo, ctx);
    }

    const Measure *measure = item->find_measure();
    if (!cross && !tremolo->has_manual_beam_position()) {
        return tremolo->up();
    }

    if (!measure->system()) {
        // this method will be called later (from Measure::layoutCrossStaff) after the
        // system is completely laid out.
        // this is necessary because otherwise there's no way to deal with cross-staff beams
        // because we don't know how far apart the staves actually are
        return item->ldata()->up;
    }

    if (tremolo->has_manual_beam_position()) {
        return ChordLayout::is_chord_pos_below_trem(item, tremolo);
    }

    // unmodified cross-staff trem, should be one note per staff
    if (item->staff_move() != 0) {
        return item->staff_move() > 0;
    }

    int other_staff_move = item->staff_move() == c1->staff_move() ? c2->staff_move() : c1->staff_move();
    return other_staff_move < 0;
}

void ChordLayout::compute_up(const Chord *item, ChordRest::LayoutData *ldata, const LayoutContext &ctx) {

    LOIA_DEBUG_ASSERT(!item->notes().empty());

    // Beams with one chord will be removed later, ignore
    const bool has_beam = item->beam() && item->beam()->rendered_elements().size() > 1;

    const StaffType *tab = item->staff() ? item->staff()->staff_type_for_element(item) : 0;
    bool is_tab_staff = tab && tab->is_tab_staff();
    if (is_tab_staff) {
        if (tab->stemless()) {
            ldata->up = false;
            return;
        }
        if (!tab->stem_through()) {
            bool staff_has_multiple_voices = item->measure()->rendered().has_voices(item->staff_idx(), item->tick(), item->actual_ticks());
            if (staff_has_multiple_voices) {
                bool is_track_even = item->track() % 2 == 0;
                ldata->up = is_track_even;
                return;
            }
            ldata->up = !tab->stems_down();
            return;
        }
    }

    if (item->stem_direction() != DirectionV::AUTO && !has_beam && !item->tremolo_two_chord()) {
        ldata->up = item->stem_direction() == DirectionV::UP;
        return;
    }

    if (has_beam) {
        ldata->up = compute_up_beam_case(item, item->beam());
        return;
    } else if (item->tremolo_two_chord()) {
        ldata->up = compute_up_tremolo_case(item, item->tremolo_two_chord(), ctx);
        return;
    }

    bool staff_has_multiple_voices = item->measure()->rendered().has_voices(item->staff_idx(), item->tick(), item->actual_ticks());
    if (staff_has_multiple_voices) {
        bool is_track_even = item->track() % 2 == 0;
        ldata->up = is_track_even;
        return;
    }

    bool is_grace_note = item->note_type() != NoteType::NORMAL;
    if (is_grace_note) {
        ldata->up = true;
        return;
    }

    bool chord_is_cross_staff = item->staff_move() != 0;
    if (chord_is_cross_staff) {
        ldata->up = item->staff_move() > 0;
        return;
    }

    loia::Vec<int> distances = item->note_distances();
    int direction = ChordLayout::compute_auto_stem_direction(distances);
    ldata->up = direction > 0;
}

void ChordLayout::compute_up(const ChordRest *item, const LayoutContext &ctx) {
    if (item->is_chord()) {
        const Chord *ch = item_cast<const Chord *>(item);
        compute_up(ch, ctx.mut_ldata(ch), ctx);
    } else {
        // base ChordRest
        // Beams with one chord will be removed later, ignore
        const bool has_beam = item->beam() && item->beam()->rendered_elements().size() > 1;
        if (has_beam) {
            ctx.mut_ldata(item)->up = item->beam()->up();
        } else {
            ctx.mut_ldata(item)->up = true;
        }
    }
}

// return 1 means up, 0 means in the middle, -1 means down
int ChordLayout::compute_auto_stem_direction(loia::Span<const int> note_distances) {
    int left = 0;
    int right = static_cast<int>(note_distances.size()) - 1;

    while (left <= right) {
        int left_note = note_distances[left];
        int right_note = note_distances[right];
        int net_directing = left_note + right_note;
        if (net_directing == 0) {
            left++;
            right--;
            continue;
        }
        return net_directing > 0 ? 1 : -1;
    }
    return 0;
}

void ChordLayout::layout_jianpu_duration_lines(const Chord *item, LayoutContext &ctx) {
    const Segment *segment = item->segment();
    if (!segment) {
        return;
    }
    const Fraction tick = segment->tick();
    const staff_idx_t idx = item->staff_idx() + item->staff_move();
    const Staff *staff = ctx.dom().staff(idx);
    const int lines = staff->is_jianpu_staff(tick) ? jianpu_augmentation_lines_for_duration(item->duration_type()) : 0;
    if (lines == 0) {
        if (!item->jianpu_duration_lines().empty()) ctx.mut_ldata(item)->jianpu_duration_lines.reset();
        return;
    }

    auto &line_data = ctx.mut_ldata(item)->jianpu_duration_lines.ensure();
    line_data.clear();

    if (item->notes().empty()) {
        return;
    }
    // Lines of a chord with no digit drawn keep the top digit's place, unseen.
    const Note *drawn = jianpu_duration_note(item);
    const Note *note = drawn ? drawn : item->up_note();

    const track_idx_t track = staff2track(idx);
    const bool visible = !staff->is_lines_invisible(tick) && item->visible() && drawn != nullptr;
    const double head_width = note->head_width();
    // The first line keeps a fifth of a head width clear of the digit box, or of the
    // digit itself where a large font draws it wider than the box.
    const double digit_right = loia::max(note->pos().x() + note->bbox_x_shift() + head_width,
                                         note->pos().x() + note->ldata()->jianpu.read().jianpu_ink_box.right());
    const double lengthening_y = note->pos().y();
    line_data.reserve(loia::usize(lines));
    for (int i = 0; i < lines; ++i) {
        ChordRest::JianpuDurationLineData line;
        line.track = track;
        line.visible = visible;
        line.len = head_width;
        line.pos = PointF(digit_right + head_width * (0.2 + 1.2 * i), lengthening_y);
        TLayout::layout_jianpu_duration_line(item, line, ctx);
        line_data.push_back(line);
    }
}

void ChordLayout::layout_jianpu_octave_dots(const Chord *item, LayoutContext &ctx) {
    const Segment *segment = item->segment();
    if (!segment) {
        return;
    }
    const Fraction tick = segment->tick();
    const staff_idx_t idx = item->staff_idx() + item->staff_move();
    const Staff *staff = ctx.dom().staff(idx);
    if (!staff->is_jianpu_staff(tick)) {
        clear_jianpu_octave_dots(ctx.mut_layout_data(), item);
        return;
    }

    const track_idx_t track = staff2track(idx);
    const bool staff_visible = !staff->is_lines_invisible(tick);
    const double box_h = staff->staff_type_for_element(item)->jianpu_box_h();
    // As in layout_pitched, which stacks the digits by this distance.
    const double distance = ctx.conf().style_absolute(Sid::JIANPU_OCTAVE_DOT_DISTANCE) * item->mag();

    for (const Note *note : item->notes()) {
        // The digit box of this note, as TLayout::layout_note sized it.
        const double height = box_h * note->mag_s();
        const JianpuKeyMapping mapping = jianpu_key_mapping(TLayout::jianpu_key_sig_event(*note));
        const int octave = pitch2_jianpu_octave(note->epitch(), note->tpc(), mapping.tonic_tpc, mapping.mode);
        if (octave == 0) {
            if (!note->jianpu_octave_dots().empty()) ctx.mut_ldata(note)->jianpu.ensure().jianpu_octave_dots.clear();
            continue;
        }

        const int dots = loia::abs(octave);
        double offset_y = 0.0;
        if (octave > 0) {
            offset_y = -(height * .5 + dots * distance);
        } else {
            offset_y = height * .5 + distance;
            if (note == item->up_note()) {
                // Dots below the up note go under the diminution beam.
                offset_y += jianpu_beam_offset(item, PlacementV::BELOW, ctx);
            }
        }

        const double min_x = note->bbox_x_shift();
        const double max_x = min_x + note->head_width();

        auto &dot_data = ctx.mut_ldata(note)->jianpu.ensure().jianpu_octave_dots;
        dot_data.clear();
        dot_data.reserve(loia::usize(dots));
        const bool visible = staff_visible && jianpu_digit_drawn(note);
        for (int i = 0; i < dots; ++i) {
            Note::JianpuOctaveDotData dot;
            dot.track = track;
            dot.visible = visible;
            dot.above = octave > 0;
            dot.len = max_x - min_x;
            dot.pos = PointF(min_x, offset_y + i * distance);
            TLayout::layout_jianpu_octave_dot(note, dot, ctx);
            dot_data.push_back(dot);
        }
    }
}

// Jianpu separates voices by vertical bands (voice 1 on top) instead of stem
// directions. The bands span the system's Jianpu measures so their height stays
// consistent along the line.
void ChordLayout::layout_voice_offsets(System *system, staff_idx_t staff_idx, LayoutContext &ctx,
                                       loia::Span<const MeasureBase *const> relaid) {
    const Staff *staff = ctx.dom().staff(staff_idx);
    if (!staff || !staff->layout_show() || !system) {
        return;
    }
    // A staff type changes only at a measure start, so a measure is Jianpu or not as a whole.
    loia::Vec<const Measure *> jianpu_measures;
    for (const MeasureBase *mb : system->measures()) {
        if (mb->is_measure() && staff->is_jianpu_staff(mb->tick())) {
            jianpu_measures.push_back(to_measure(mb));
        }
    }
    if (jianpu_measures.empty()) {
        return;
    }

    // A voice aligns on the digits' own positions, not on dots or beams, so dots on
    // some notes do not shift the line.
    const auto baseline_top = [](const EngravingItem *e) -> double {
        if (e->is_chord()) {
            return to_chord(e)->up_note()->ldata()->pos().y();
        }
        return e->ldata()->pos().y();
    };
    // Slurs are laid out after this pass; estimate their reach as slur_pos and
    // compute_shoulder_height would.
    const auto cr_system_x = [system](const ChordRest *cr, bool is_start) -> double {
        if (cr->measure()->system() != system) {
            return is_start ? 0.0 : system->width();
        }
        return cr->x() + cr->segment()->x() + cr->measure()->x();
    };
    const auto include_slur_extents = [&ctx, &cr_system_x](const Chord *chord, double &top, double &bottom) {
        loia::Vec<const Slur *> slurs;
        const auto collect_slurs = [&slurs](const auto &spanners) {
            for (const Spanner *spanner : spanners) {
                if (spanner->is_slur() && !engrave::base::contains(slurs, to_slur(spanner))) {
                    slurs.push_back(to_slur(spanner));
                }
            }
        };
        collect_slurs(chord->starting_spanners());
        collect_slurs(chord->ending_spanners());

        const double sp = chord->spatium();
        for (const Slur *slur : slurs) {
            if (!slur->start_cr() || !slur->end_cr() || !slur->add_to_skyline()) {
                continue;
            }
            SlurTieLayout::compute_up(slur, ctx);
            const double length = loia::max(cr_system_x(slur->end_cr(), false) - cr_system_x(slur->start_cr(), true), 0.0);
            const double arc = 0.75 * loia::sqrt(length / sp / 4.0) * sp;
            const double reach = 0.9 * sp * chord->intrinsic_mag() + arc + ctx.conf().style_absolute(Sid::SLUR_MID_WIDTH);
            if (slur->up()) {
                top -= reach;
            } else {
                bottom += reach;
            }
        }
    };
    // The top of a chord's digits and upper octave dots, in the coordinates of a main chord
    // whose origin is y_offset above this chord's.
    const auto digits_top = [](const Chord *chord, double y_offset) -> double {
        double top = loia::max_value<double>();
        for (const Note *note : chord->notes()) {
            const double y = y_offset + note->ldata()->pos().y();
            top = loia::min(top, y + note->ldata()->bbox().top());
            for (const Note::JianpuOctaveDotData &dot : note->jianpu_octave_dots()) {
                if (dot.above) {
                    top = loia::min(top, y + dot.pos.y() + dot.bbox.top());
                }
            }
        }
        return top;
    };
    const auto extent_top = [&ctx, &digits_top, &include_slur_extents](const EngravingItem *e) -> double {
        if (!e->is_chord()) {
            return e->ldata()->pos().y() + e->ldata()->bbox().top();
        }
        const Chord *chord = to_chord(e);
        double top = digits_top(chord, 0.0);
        double bottom = loia::lowest_value<double>();
        include_slur_extents(chord, top, bottom);
        top -= jianpu_beam_offset(chord, PlacementV::ABOVE, ctx);
        // Grace digits stack above the main digit (layout_pitched), so they can reach higher.
        for (const Chord *grace : chord->grace_notes()) {
            top = loia::min(top, digits_top(grace, grace->ldata()->pos().y()) - jianpu_beam_offset(grace, PlacementV::ABOVE, ctx));
        }
        return top;
    };
    const auto extent_bottom = [&ctx, &include_slur_extents](const EngravingItem *e) -> double {
        if (!e->is_chord()) {
            return e->ldata()->pos().y() + e->ldata()->bbox().bottom();
        }
        const Chord *chord = to_chord(e);
        double bottom = loia::lowest_value<double>();
        double top = loia::max_value<double>();
        bool up_note_has_below_dot = false;
        for (const Note *note : chord->notes()) {
            const double y = note->ldata()->pos().y();
            bottom = loia::max(bottom, y + note->ldata()->bbox().bottom());
            for (const Note::JianpuOctaveDotData &dot : note->jianpu_octave_dots()) {
                if (!dot.above) {
                    bottom = loia::max(bottom, y + dot.pos.y() + dot.bbox.bottom());
                    up_note_has_below_dot |= note == chord->up_note();
                }
            }
        }
        include_slur_extents(chord, top, bottom);
        // A diminution beam below needs clearance, unless the up note's lower dot
        // already sits under it (see layout_jianpu_octave_dots).
        if (!up_note_has_below_dot) {
            bottom += jianpu_beam_offset(chord, PlacementV::BELOW, ctx);
        }
        return bottom;
    };
    loia::Vec<SlurTieSegmentData *> shifted_slur_segments;
    const auto shift_chord_slurs = [&ctx, system, &shifted_slur_segments](const Chord *chord, double dy) {
        const auto shift_list = [&ctx, system, &shifted_slur_segments, dy](const auto &spanners) {
            for (const Spanner *spanner : spanners) {
                if (!spanner->is_slur()) {
                    continue;
                }
                for (SlurTieSegmentData &segment : ctx.mut_ldata(to_slur(spanner))->slur_segments) {
                    if (segment.system == system && !engrave::base::contains(shifted_slur_segments, &segment)) {
                        shifted_slur_segments.push_back(&segment);
                        segment.pos.ry() += dy;
                    }
                }
            }
        };
        shift_list(chord->starting_spanners());
        shift_list(chord->ending_spanners());
    };
    // The system's slur segments were laid out against where the bands last put the digits.
    // A relaid measure's chords start off their bands again, so their slurs move only as far
    // as their band did; other chords take their slurs along.
    const auto settle_chord_slurs = [&ctx, relaid, &baseline_top, &shift_chord_slurs](const Chord *chord, double dy) {
        Chord::LayoutData *ldata = ctx.mut_ldata(chord);
        const double band_top = baseline_top(chord);
        double slur_dy = dy;
        if (loia::find(relaid.begin(), relaid.end(), static_cast<const MeasureBase *>(chord->measure())) != relaid.end()) {
            slur_dy = ldata->has_jianpu_band_top ? band_top - ldata->jianpu_band_top : 0.0;
        }
        ldata->has_jianpu_band_top = true;
        ldata->jianpu_band_top = band_top;
        if (engrave::base::real_is_null(slur_dy)) {
            return;
        }
        shift_chord_slurs(chord, slur_dy);
        for (const Chord *grace : chord->grace_notes()) {
            shift_chord_slurs(grace, slur_dy);
        }
    };
    const auto shift_item = [&ctx](const EngravingItem *e, double dy) {
        if (e->is_chord()) {
            const Chord *chord = to_chord(e);
            for (const Note *note : chord->notes()) {
                ctx.mut_ldata(note)->move_y(dy);
            }
            for (const Chord *grace : chord->grace_notes()) {
                for (const Note *note : grace->notes()) {
                    ctx.mut_ldata(note)->move_y(dy);
                }
                // slur_pos() later reads the grace chord's bbox, which comes from its shape.
                fill_shape(grace, ctx.mut_ldata(grace));
            }
            // Duration lines hang off the chord, not the note, so they do not follow the notes.
            if (auto &lines = ctx.mut_ldata(chord)->jianpu_duration_lines) {
                for (ChordRest::JianpuDurationLineData &line : *lines) {
                    line.pos.ry() += dy;
                }
            }
            fill_shape(chord, ctx.mut_ldata(chord));
        } else if (e->is_rest()) {
            const Rest *rest = to_rest(e);
            ctx.mut_ldata(rest)->move_y(dy);
            if (auto &lines = ctx.mut_ldata(rest)->jianpu_duration_lines) {
                for (ChordRest::JianpuDurationLineData &line : *lines) {
                    line.pos.ry() += dy;
                }
            }
        }
    };

    // Per voice, its chord rests grouped by segment, and how far its content reaches
    // above and below its baseline.
    constexpr loia::usize voice_count = ::engrave::score::voices;
    loia::Array<loia::Vec<loia::Vec<const EngravingItem *>>, voice_count> groups_by_voice;
    loia::Array<double, voice_count> max_above{};
    loia::Array<double, voice_count> max_below{};

    for (const Measure *measure : jianpu_measures) {
        for (const auto *segment : measure->rendered()) {
            if (!segment->is_chord_rest_type()) {
                continue;
            }

            loia::Array<loia::Vec<const EngravingItem *>, voice_count> items_by_voice_here;
            for (const EngravingItem *e : segment->effective_elements()) {
                if (e && e->is_chord_rest() && e->v_staff_idx() == staff_idx) {
                    items_by_voice_here[e->voice()].push_back(e);
                }
            }

            for (voice_idx_t voice = 0; voice < voice_count; ++voice) {
                loia::Vec<const EngravingItem *> &items = items_by_voice_here[voice];
                double baseline = loia::max_value<double>();
                double top = loia::max_value<double>();
                double bottom = loia::lowest_value<double>();
                for (const EngravingItem *e : items) {
                    baseline = loia::min(baseline, baseline_top(e));
                    top = loia::min(top, extent_top(e));
                    bottom = loia::max(bottom, extent_bottom(e));
                }
                if (baseline == loia::max_value<double>()) {
                    continue;
                }
                max_above[voice] = loia::max(max_above[voice], baseline - top);
                max_below[voice] = loia::max(max_below[voice], bottom - baseline);
                groups_by_voice[voice].push_back(loia::move(items));
            }
        }
    }

    const auto present = [&groups_by_voice](voice_idx_t voice) { return !groups_by_voice[voice].empty(); };
    voice_idx_t top_voice = 0;
    while (top_voice < voice_count && !present(top_voice)) ++top_voice;

    // A lone voice keeps the place layout gave it. Each further baseline clears the previous
    // voice's reach below and its own reach above, starting at the top voice's unshifted
    // baseline.
    loia::Array<loia::Optional<double>, voice_count> band_target_top{};
    if (loia::count_if(groups_by_voice.begin(), groups_by_voice.end(), [](const auto &groups) noexcept { return !groups.empty(); }) >= 2) {
        double next_baseline = loia::max_value<double>();
        for (const EngravingItem *e : groups_by_voice[top_voice].front()) {
            next_baseline = loia::min(next_baseline, baseline_top(e));
        }
        const double voice_distance =
            ctx.conf().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE) * staff->staff_mag(jianpu_measures.front()->tick());
        double previous_below = 0.0;
        for (voice_idx_t voice = top_voice; voice < voice_count; ++voice) {
            if (!present(voice)) {
                continue;
            }
            if (voice != top_voice) {
                next_baseline += previous_below + voice_distance + max_above[voice];
            }
            band_target_top[voice] = next_baseline;
            previous_below = max_below[voice];
        }
    }

    loia::Vec<const Segment *> shifted_segments;
    for (voice_idx_t voice = 0; voice < voice_count; ++voice) {
        const loia::Optional<double> target_top = band_target_top[voice];
        for (const loia::Vec<const EngravingItem *> &segment_items : groups_by_voice[voice]) {
            double top = loia::max_value<double>();
            for (const EngravingItem *e : segment_items) {
                top = loia::min(top, baseline_top(e));
            }
            const double dy = target_top ? *target_top - top : 0.0;
            for (const EngravingItem *e : segment_items) {
                if (!engrave::base::real_is_null(dy)) {
                    shift_item(e, dy);
                    const Segment *segment = to_chord_rest(e)->segment();
                    if (!engrave::base::contains(shifted_segments, segment)) shifted_segments.push_back(segment);
                }
                if (e->is_chord()) settle_chord_slurs(to_chord(e), dy);
            }
        }
    }

    // Slur collision avoidance and skylines read the segment staff shape.
    for (const Segment *segment : shifted_segments) {
        segment->create_shape(staff_idx, ctx.mut_layout_data());
    }
}

//---------------------------------------------------------
//   layoutSegmentElements
//---------------------------------------------------------

static void layout_segment_elements(const Segment *segment, track_idx_t start_track, track_idx_t end_track, staff_idx_t staff_idx,
                                    LayoutContext &ctx) {
    for (track_idx_t track = start_track; track < end_track; ++track) {
        if (const EngravingItem *e = segment->effective_element(track)) {
            if (e->v_staff_idx() == staff_idx) {
                TLayout::layout_item(e, ctx);
            }
        }
    }
}

void ChordLayout::skip_accidentals(LayoutDataStore &store, const Segment *segment, track_idx_t start_track, track_idx_t end_track) {
    for (track_idx_t track = start_track; track < end_track; ++track) {
        const EngravingItem *item = segment->effective_element(track);
        if (item && item->is_chord()) {
            for (const Note *note : to_chord(item)->notes()) {
                const Accidental *acc = note->accidental();
                if (acc) {
                    store.mut_data(*acc)->set_is_skip_draw(true);
                }
            }
        }
    }
}

ChordPosInfo ChordLayout::calculate_chord_pos_info(const Segment *segment, staff_idx_t staff_idx, track_idx_t part_start_track,
                                                   track_idx_t part_end_track, LayoutContext &ctx) {
    const Staff *staff = ctx.dom().staff(staff_idx);

    ChordPosInfo pos_info = ChordPosInfo();

    for (track_idx_t track = part_start_track; track < part_end_track; ++track) {
        const EngravingItem *e = segment->effective_element(track);
        const bool calc_chord_pos = e && e->is_chord() && to_chord(e)->v_staff_idx() == staff_idx;
        if (!calc_chord_pos) {
            continue;
        }

        const Chord *chord = to_chord(e);
        pos_info.chords.push_back(chord);
        bool has_grace_before = false;
        for (const Chord *c : chord->grace_notes()) {
            if (c->is_grace_before()) {
                has_grace_before = true;
            }
            loia::Vec<const Note *> grace_notes;
            grace_notes.reserve(c->notes().size());
            for (const Note *n : c->notes()) grace_notes.push_back(n);
            layout_chords2(grace_notes, c->up(), ctx); // layout grace note noteheads
            const Chord *const grace_chords[] = {c};
            layout_chords3(grace_chords, grace_notes, staff, ctx); // layout grace note chords
        }
        if (chord->up()) {
            ++pos_info.up_voices;
            for (const Note *n : chord->notes()) pos_info.up_stem_notes.push_back(n);
            pos_info.up_dots = loia::max(pos_info.up_dots, chord->dots());
            pos_info.max_up_mag = loia::max(pos_info.max_up_mag, chord->mag());
            if (!pos_info.up_hooks && !chord->beam()) {
                pos_info.up_hooks = chord->hook();
            }
            if (has_grace_before) {
                pos_info.up_grace = true;
            }
        } else {
            ++pos_info.down_voices;
            for (const Note *n : chord->notes()) pos_info.down_stem_notes.push_back(n);
            pos_info.down_dots = loia::max(pos_info.down_dots, chord->dots());
            pos_info.max_down_mag = loia::max(pos_info.max_down_mag, chord->mag());
            if (!pos_info.down_hooks && !chord->beam()) {
                pos_info.down_hooks = chord->hook();
            }
            if (has_grace_before) {
                pos_info.down_grace = true;
            }
        }
    }

    return pos_info;
}

void ChordLayout::calculate_max_note_widths(ChordPosInfo &pos_info, const Fraction &tick, const Staff *staff, LayoutContext &ctx) {
    double nominal_width = ctx.conf().note_head_width() * staff->staff_mag(tick);
    pos_info.max_up_width = nominal_width * pos_info.max_up_mag;
    pos_info.max_down_width = nominal_width * pos_info.max_down_mag;

    // layout upstem noteheads
    if (pos_info.up_voices > 1) {
        loia::sort(pos_info.up_stem_notes.begin(), pos_info.up_stem_notes.end(),
                   [](const Note *n1, const Note *n2) noexcept -> bool { return n1->string_or_line() > n2->string_or_line(); });
    }
    if (pos_info.up_voices) {
        double hw = layout_chords2(pos_info.up_stem_notes, true, ctx);
        pos_info.max_up_width = loia::max(pos_info.max_up_width, hw);
    }

    // layout downstem noteheads
    if (pos_info.down_voices > 1) {
        loia::sort(pos_info.down_stem_notes.begin(), pos_info.down_stem_notes.end(),
                   [](const Note *n1, const Note *n2) noexcept -> bool { return n1->string_or_line() > n2->string_or_line(); });
    }
    if (pos_info.down_voices) {
        double hw = layout_chords2(pos_info.down_stem_notes, false, ctx);
        pos_info.max_down_width = loia::max(pos_info.max_down_width, hw);
    }
}

void ChordLayout::apply_chord_offsets(const Segment *segment, staff_idx_t staff_idx, track_idx_t part_start_track,
                                      track_idx_t part_end_track, OffsetInfo &offset_info, const ChordPosInfo &pos_info,
                                      LayoutContext &ctx) {
    const Staff *staff = ctx.dom().staff(staff_idx);
    const bool is_tab = staff->is_tab_staff(segment->tick());

    // apply chord offsets
    for (track_idx_t track = part_start_track; track < part_end_track; ++track) {
        const EngravingItem *e = segment->effective_element(track);
        const bool layout_chord = e && e->is_chord() && to_chord(e)->v_staff_idx() == staff_idx;
        if (!layout_chord) {
            continue;
        }
        const Chord *chord = to_chord(e);
        Chord::LayoutData *chord_ldata = ctx.mut_ldata(chord);
        // only centre chords if we are separating voices and this voice has no collision
        const bool combine_voices = chord->should_combine_voice();
        if (!combine_voices && !engrave::base::contains(offset_info.tracks_to_adjust, track)) {
            if (chord->up()) {
                chord_ldata->move_x(offset_info.center_up);
            } else {
                chord_ldata->move_x(offset_info.center_down);
            }
            continue;
        }

        if (chord->up()) {
            if (!engrave::base::real_is_null(offset_info.up_offset)) {
                offset_info.oversize_up = is_tab ? offset_info.oversize_up / 2 : offset_info.oversize_up;
                chord_ldata->move_x(offset_info.up_offset + offset_info.center_adjust_up + offset_info.oversize_up);
                if (pos_info.down_dots && !pos_info.up_dots) {
                    chord_ldata->move_x(offset_info.dot_adjust);
                }
            } else {
                chord_ldata->move_x(offset_info.center_up);
            }
        } else {
            if (!engrave::base::real_is_null(offset_info.down_offset)) {
                chord_ldata->move_x(offset_info.down_offset + offset_info.center_adjust_down);
                if (pos_info.up_dots && !pos_info.down_dots) {
                    chord_ldata->move_x(offset_info.dot_adjust);
                }
            } else {
                chord_ldata->move_x(offset_info.center_down);
            }
        }
    }

    // layout chords
    loia::Vec<const Note *> notes;
    if (pos_info.up_voices) {
        notes.append_range(pos_info.up_stem_notes.as_span());
    }
    if (pos_info.down_voices) {
        notes.append_range(pos_info.down_stem_notes.as_span());
    }
    if (pos_info.up_voices + pos_info.down_voices > 1) {
        loia::sort(notes.begin(), notes.end(),
                   [](const Note *n1, const Note *n2) noexcept -> bool { return n1->string_or_line() > n2->string_or_line(); });
    }
    layout_chords3(pos_info.chords, notes, staff, ctx);
}

OffsetInfo ChordLayout::centre_chords(const Segment *segment, ChordPosInfo &pos_info, staff_idx_t staff_idx, const Fraction &tick,
                                      LayoutContext &ctx) {
    const Staff *staff = ctx.dom().staff(staff_idx);
    const bool is_tab = staff->is_tab_staff(segment->tick());

    OffsetInfo offset_info = OffsetInfo();
    // only center chords on standard staves.  This is a simpler process for TAB and done elsewhere
    if (is_tab) {
        return offset_info;
    }

    double sp = staff->spatium(tick);
    double nominal_width = ctx.conf().note_head_width() * staff->staff_mag(tick);

    // only center chords if they differ from nominal by at least this amount
    // this avoids unnecessary centering on differences due only to floating point roundoff
    // it also allows for the possibility of disabling centering
    // for notes only "slightly" larger than nominal, like half notes
    // but this will result in them not being aligned with each other between voices
    // unless you change to left alignment as described in the comments below
    double center_threshold = 0.01 * sp;

    // amount by which actual width exceeds nominal, adjusted for staff mag() only
    double head_diff = pos_info.max_up_width - nominal_width;
    // amount by which actual width exceeds nominal, adjusted for staff & chord/note mag()
    double head_diff2 = pos_info.max_up_width - nominal_width * (pos_info.max_up_mag / staff->staff_mag(tick));
    if (head_diff > center_threshold && !is_tab) {
        // larger than nominal
        offset_info.center_up = head_diff * -0.5;
        // maxUpWidth is true width, but we no longer will care about that
        // instead, we care only about portion to right of origin
        pos_info.max_up_width += offset_info.center_up;
        // to left align rather than center, delete both of the above
        if (head_diff2 > center_threshold) {
            // if max notehead is wider than nominal with chord/note mag() applied
            // then noteheads extend to left of origin
            // because stemPosX() is based on nominal width
            // so we need to correct for that too
            offset_info.center_up += head_diff2;
            offset_info.oversize_up = head_diff2;
        }
    } else if (-head_diff > center_threshold) {
        // smaller than nominal
        offset_info.center_up = -head_diff * 0.5;
        if (head_diff2 > center_threshold) {
            // max notehead is wider than nominal with chord/note mag() applied
            // perform same adjustment as above
            offset_info.center_up += head_diff2;
            offset_info.oversize_up = head_diff2;
        }
        offset_info.center_adjust_down = offset_info.center_up;
    }

    head_diff = pos_info.max_down_width - nominal_width;
    if (head_diff > center_threshold) {
        // larger than nominal
        offset_info.center_down = head_diff * -0.5;
        // to left align rather than center, change the above to
        //centerAdjustUp = headDiff;
        pos_info.max_down_width = nominal_width - offset_info.center_down;
    } else if (-head_diff > center_threshold && !is_tab) {
        // smaller than nominal
        offset_info.center_down = -head_diff * 0.5;
        offset_info.center_adjust_up = offset_info.center_down;
    }

    return offset_info;
}

void ChordLayout::calculate_chord_offsets(const Segment *segment, staff_idx_t staff_idx, const Fraction &tick, OffsetInfo &offset_info,
                                          ChordPosInfo &pos_info, LayoutContext &ctx) {
    // handle conflict between upstem and downstem chords
    if (!pos_info.up_voices || !pos_info.down_voices) {
        return;
    }
    const Staff *staff = ctx.dom().staff(staff_idx);
    double sp = staff->spatium(tick);
    const bool is_tab = staff->is_tab_staff(segment->tick());

    const Note *bottom_up_note = pos_info.up_stem_notes.front();
    const Note *top_down_note = pos_info.down_stem_notes.back();
    int separation = top_down_note->string_or_line() - bottom_up_note->string_or_line();

    loia::Vec<const Note *> overlap_notes;
    overlap_notes.reserve(8);

    if (separation == 1) {
        // second
        if (pos_info.up_dots && !pos_info.down_dots) {
            offset_info.up_offset = pos_info.max_down_width + 0.1 * sp;
            offset_info.tracks_to_adjust.insert(bottom_up_note->track());
        } else {
            offset_info.down_offset = pos_info.max_up_width;
            // align stems if present
            if (top_down_note->chord()->stem() && bottom_up_note->chord()->stem()) {
                offset_info.down_offset -= top_down_note->chord()->stem_line_width_mag();
            } else if (top_down_note->chord()->duration_type().head_type() != NoteHeadType::HEAD_BREVIS &&
                       bottom_up_note->chord()->duration_type().head_type() != NoteHeadType::HEAD_BREVIS) {
                // stemless notes should be aligned as is they were stemmed
                // (except in case of brevis, cause the notehead has the side bars)
                offset_info.down_offset -= ctx.conf().style_absolute(Sid::STEM_WIDTH) * top_down_note->chord()->mag();
            }
            offset_info.tracks_to_adjust.insert(top_down_note->track());
        }
    } else if (separation < 1) {
        // overlap (possibly unison)

        // build list of overlapping notes
        for (loia::usize i = 0, n = pos_info.up_stem_notes.size(); i < n; ++i) {
            if (pos_info.up_stem_notes[i]->string_or_line() >= top_down_note->string_or_line() - 1) {
                overlap_notes.push_back(pos_info.up_stem_notes[i]);
            } else {
                break;
            }
        }
        for (loia::usize i = pos_info.down_stem_notes.size(); i > 0; --i) { // loop most probably needs to be in this reverse order
            if (pos_info.down_stem_notes[i - 1]->string_or_line() <= bottom_up_note->string_or_line() + 1) {
                overlap_notes.push_back(pos_info.down_stem_notes[i - 1]);
            } else {
                break;
            }
        }
        loia::sort(overlap_notes.begin(), overlap_notes.end(),
                   [](const Note *n1, const Note *n2) noexcept -> bool { return n1->string_or_line() > n2->string_or_line(); });

        // determine nature of overlap
        bool share_heads = true;                  // can all overlapping notes share heads?
        bool match_pending = false;               // looking for a unison match
        bool conflict_unison = false;             // unison found
        bool conflict_second_up_higher = false;   // second found
        bool conflict_second_down_higher = false; // second found
        int last_line = 1000;
        track_idx_t last_track = engrave::base::nidx;
        const Note *p = overlap_notes[0];
        for (loia::usize i = 0, count = overlap_notes.size(); i < count; ++i) {
            const Note *n = overlap_notes[i];
            NoteHeadType n_head_type;
            NoteHeadType p_head_type;
            const Chord *nchord = n->chord();
            const Chord *pchord = p->chord();
            if (n->ldata()->mirror()) {
                if (separation < 0) {
                    // don't try to share heads if there is any mirroring
                    share_heads = false;
                    // don't worry about conflicts involving mirrored notes
                    continue;
                }
            }
            track_idx_t track = n->track();
            int line = n->string_or_line();
            int d = last_line - line;
            switch (d) {
                case 0:
                    // unison
                    conflict_unison = true;
                    match_pending = false;
                    n_head_type = (n->head_type() == NoteHeadType::HEAD_AUTO) ? n->chord()->duration_type().head_type() : n->head_type();
                    p_head_type = (p->head_type() == NoteHeadType::HEAD_AUTO) ? p->chord()->duration_type().head_type() : p->head_type();
                    // the most important rules for sharing noteheads on unisons between voices are
                    // that notes must be one same line with same tpc
                    // noteheads must be unmirrored and of same group
                    // and chords must be same size if notehead is anything other than HEAD_QUARTER
                    if (n->head_group() != p->head_group() || n->tpc() != p->tpc() || n->ldata()->mirror() || p->ldata()->mirror() ||
                        (nchord->is_small() != pchord->is_small() &&
                         (n_head_type != NoteHeadType::HEAD_QUARTER || p_head_type != NoteHeadType::HEAD_QUARTER))) {
                        share_heads = false;
                    } else {
                        // noteheads are potentially shareable
                        // it is more subjective at this point
                        // current default is to require *either* of the following:
                        //    1) both chords have same number of dots, both have stems, and both noteheads are same type and are full size (automatic match)
                        // or 2) one or more of the noteheads is not of type AUTO, but is explicitly set to match the other (user-forced match)
                        // or 3) exactly one of the noteheads is invisible (user-forced match)
                        // thus user can force notes to be shared despite differing number of dots or either being stemless
                        // by setting one of the notehead types to match the other or by making one notehead invisible
                        // TODO: consider adding a style option, staff properties, or note property to control sharing
                        if ((nchord->dots() != pchord->dots() || !nchord->stem() || !pchord->stem() || n_head_type != p_head_type ||
                             n->is_small() || p->is_small()) &&
                            ((n->head_type() == NoteHeadType::HEAD_AUTO && p->head_type() == NoteHeadType::HEAD_AUTO) ||
                             n_head_type != p_head_type) &&
                            (n->visible() == p->visible())) {
                            share_heads = false;
                        }
                    }

                    break;
                case 1:
                    // second
                    // trust that this won't be a problem for single unison
                    if (separation < 0) {
                        if (n->chord()->up()) {
                            conflict_second_up_higher = true;
                        } else {
                            conflict_second_down_higher = true;
                        }
                        share_heads = false;
                    }
                    break;
                default:
                    // no conflict
                    if (match_pending) {
                        share_heads = false;
                    }
                    match_pending = true;
            }
            if (!share_heads) {
                offset_info.tracks_to_adjust.insert(track);
                offset_info.tracks_to_adjust.insert(last_track);
            }
            p = n;
            last_line = line;
            last_track = track;
        }
        if (match_pending) {
            share_heads = false;
        }

        bool conflict = conflict_unison || conflict_second_down_higher || conflict_second_up_higher;
        bool ledger_overlap_above = false;
        bool ledger_overlap_below = false;

        double ledger_gap = 0.15 * sp;
        double ledger_len = ctx.conf().style_s(Sid::LEDGER_LINE_LENGTH).val() * sp;
        int first_ledger_below = staff->lines(bottom_up_note->tick()) * 2;
        int top_down_stem_len = 0;
        if (!conflict_unison && top_down_note->chord()->stem()) {
            top_down_stem_len = loia::round(top_down_note->chord()->stem()->bbox.height() / sp * 2);
            if (bottom_up_note->string_or_line() > first_ledger_below - 1 &&
                top_down_note->string_or_line() < bottom_up_note->string_or_line() &&
                top_down_note->string_or_line() + top_down_stem_len >= first_ledger_below) {
                ledger_overlap_below = true;
            }
        }

        int first_ledger_above = -2;
        int bottom_up_stem_len = 0;
        if (!conflict_unison && bottom_up_note->chord()->stem()) {
            bottom_up_stem_len = loia::round(bottom_up_note->chord()->stem()->bbox.height() / sp * 2);
            if (top_down_note->string_or_line() < -1 && top_down_note->string_or_line() < bottom_up_note->string_or_line() &&
                bottom_up_note->string_or_line() - bottom_up_stem_len <= first_ledger_above) {
                ledger_overlap_above = true;
            }
        }

        // calculate offsets
        if (share_heads) {
            for (int i = static_cast<int>(overlap_notes.size()) - 1; i >= 1; i -= 2) {
                const Note *previous_note = overlap_notes[i - 1];
                const Note *n = overlap_notes[i];
                const bool skip_note = previous_note->chord()->is_nudged() || n->chord()->is_nudged();
                if (skip_note) {
                    continue;
                }
                const bool prev_chord_small = previous_note->chord()->is_small();
                const bool n_chord_small = n->chord()->is_small();
                if (previous_note->chord()->dots() == n->chord()->dots()) {
                    // hide one set of dots
                    // Hide the small augmentation dot if present
                    bool on_line = !(previous_note->line() & 1);
                    if (prev_chord_small) {
                        ctx.mut_ldata(previous_note)->dots_hidden = true;
                    } else if (n_chord_small) {
                        ctx.mut_ldata(n)->dots_hidden = true;
                    } else if (on_line) {
                        // hide dots for lower voice
                        if (previous_note->voice() & 1) {
                            ctx.mut_ldata(previous_note)->dots_hidden = true;
                        } else {
                            ctx.mut_ldata(n)->dots_hidden = true;
                        }
                    } else {
                        // hide dots for upper voice
                        if (!(previous_note->voice() & 1)) {
                            ctx.mut_ldata(previous_note)->dots_hidden = true;
                        } else {
                            ctx.mut_ldata(n)->dots_hidden = true;
                        }
                    }
                }
                // If either chord is small, adjust offset
                const Chord *small_chord = prev_chord_small ? previous_note->chord() : nullptr;
                small_chord = n_chord_small ? n->chord() : small_chord;
                if (small_chord && !(prev_chord_small && n_chord_small)) {
                    if (small_chord->up()) {
                        offset_info.center_up *= 2;
                    } else {
                        offset_info.center_down = 0;
                    }
                }
                // formerly we hid noteheads in an effort to fix playback
                // but this doesn't work for cases where noteheads cannot be shared
                // so better to solve the problem elsewhere
            }
        } else if (conflict && (pos_info.up_dots && !pos_info.down_dots)) {
            offset_info.up_offset = pos_info.max_down_width + 0.1 * sp;
        } else if (conflict_unison && separation == 0 && (!pos_info.down_grace || pos_info.up_grace)) {
            offset_info.down_offset = pos_info.max_up_width + 0.15 * sp;
        } else if (conflict_unison) {
            offset_info.up_offset = pos_info.max_down_width + 0.15 * sp;
        } else if (conflict_second_up_higher) {
            offset_info.up_offset = pos_info.max_down_width + 0.15 * sp;
        } else if ((pos_info.down_hooks && !pos_info.up_hooks) && !(pos_info.up_dots && !pos_info.down_dots)) {
            // Shift by ledger line length if ledger line conflict or just 0.3sp if no ledger lines
            double adj_space = (ledger_overlap_above || ledger_overlap_below) ? ledger_gap + ledger_len : 0.3 * sp;
            offset_info.down_offset = pos_info.max_up_width + adj_space;
        } else if (conflict_second_down_higher) {
            if (pos_info.down_dots && !pos_info.up_dots) {
                double adj_space = (ledger_overlap_above || ledger_overlap_below) ? ledger_gap + ledger_len : 0.2 * sp;
                offset_info.down_offset = pos_info.max_up_width + adj_space;
            } else {
                // Prevent ledger line & notehead collision
                double adj_space =
                    (top_down_note->string_or_line() <= first_ledger_above || bottom_up_note->string_or_line() >= first_ledger_below) ?
                        ledger_len - ledger_gap - 0.2 * sp :
                        -0.2 * sp;
                offset_info.up_offset = pos_info.max_down_width + adj_space;
                if (pos_info.down_hooks) {
                    bool needs_hook_space = (ledger_overlap_below || ledger_overlap_above);
                    const Chord::HookData *hook = top_down_note->chord()->hook();
                    double hook_space = hook ? hook->width() : 0.0;
                    offset_info.up_offset = needs_hook_space ? hook_space + ledger_len + ledger_gap : offset_info.up_offset + 0.3 * sp;
                }
            }
        } else {
            // no direct conflict, so parts can overlap (downstem on left)
            // just be sure that stems clear opposing noteheads and ledger lines
            // Stems are in the middle of fret marks on TAB staves
            double clear_left = is_tab ? StemLayout::stem_pos_x(bottom_up_note->chord()) : 0.0;
            double clear_right = is_tab ? StemLayout::stem_pos_x(bottom_up_note->chord()) : 0.0;
            double overlap_padding = (is_tab ? 0 : 0.3) * sp;
            if (top_down_note->chord()->stem()) {
                const double stem_width = top_down_note->chord()->stem_line_width_mag();
                if (ledger_overlap_below) {
                    // Create space between stem and ledger line below staff
                    clear_left += ledger_len + ledger_gap + stem_width;
                } else {
                    clear_left += stem_width + overlap_padding;
                }
            }
            if (bottom_up_note->chord()->stem()) {
                const double stem_width = bottom_up_note->chord()->stem_line_width_mag();
                if (ledger_overlap_above) {
                    // Create space between stem and ledger line above staff
                    clear_right += pos_info.max_down_width + ledger_len + ledger_gap - pos_info.max_up_width + stem_width;
                } else {
                    clear_right += stem_width + loia::max(pos_info.max_down_width - pos_info.max_up_width, 0.0) + overlap_padding;
                }
            } else {
                pos_info.down_dots = 0; // no need to adjust for dots in this case
            }
            offset_info.up_offset = loia::max(clear_left, clear_right);
            // Check if there's enough space to tuck under a flag
            const Note *top_up_note = pos_info.up_stem_notes.back();
            // Move notes out of the way of straight flags
            int pad = ctx.conf().style_b(Sid::USE_STRAIGHT_NOTE_FLAGS) ? 2 : 1;
            bool overlaps_flag = top_down_note->string_or_line() + top_down_stem_len + pad > top_up_note->string_or_line();
            if (pos_info.down_hooks && (ledger_overlap_below || overlaps_flag)) {
                // we will need more space to avoid collision with hook
                // but we won't need as much dot adjustment
                const Chord::HookData *hook = top_down_note->chord()->hook();
                double hook_width = hook ? hook->width() : 0.0;
                if (ledger_overlap_below) {
                    offset_info.up_offset = hook_width + ledger_len + ledger_gap;
                }
                if (is_tab) {
                    offset_info.up_offset = hook_width + pos_info.max_down_width;
                }
                offset_info.up_offset = loia::max(offset_info.up_offset, pos_info.max_down_width + 0.1 * sp);
                offset_info.dot_adjust_threshold = pos_info.max_up_width - 0.3 * sp;
            }
            // if downstem chord is small, don't center
            // and we might not need as much dot adjustment either
            if (offset_info.center_down > 0.0) {
                offset_info.center_down = 0.0;
                offset_info.center_adjust_up = 0.0;
                offset_info.dot_adjust_threshold = (offset_info.up_offset - pos_info.max_down_width) + pos_info.max_up_width - 0.3 * sp;
            }
        }
    }

    // adjust for dots
    if ((pos_info.up_dots && !pos_info.down_dots) || (pos_info.down_dots && !pos_info.up_dots)) {
        // only one sets of dots
        // place between chords
        int dots;
        double mag;
        if (pos_info.up_dots) {
            dots = pos_info.up_dots;
            mag = pos_info.max_up_mag;
        } else {
            dots = pos_info.down_dots;
            mag = pos_info.max_down_mag;
        }
        double dot_width = segment->sym_width(SymId::AUGMENTATION_DOT);
        // first dot
        offset_info.dot_adjust = ctx.conf().style_absolute(Sid::DOT_NOTE_DISTANCE) + dot_width;
        // additional dots
        if (dots > 1) {
            offset_info.dot_adjust += ctx.conf().style_absolute(Sid::DOT_DOT_DISTANCE) * (dots - 1);
        }
        offset_info.dot_adjust *= mag;
        // only by amount over threshold
        offset_info.dot_adjust = loia::max(offset_info.dot_adjust - offset_info.dot_adjust_threshold, 0.0);
    }
    if (separation == 1) {
        offset_info.dot_adjust += 0.1 * sp;
    }
}

//---------------------------------------------------------
//   layoutChords1
//    - layout upstem and downstem chords
//    - offset as necessary to avoid conflict
//---------------------------------------------------------

void ChordLayout::layout_chords1(LayoutContext &ctx, const Segment *segment, staff_idx_t staff_idx) {

    const Staff *staff = ctx.dom().staff(staff_idx);
    const bool is_tab = staff->is_tab_staff(segment->tick());
    const bool is_jianpu = staff->is_jianpu_staff(segment->tick());
    const track_idx_t start_track = staff_idx * ::engrave::score::voices;
    const track_idx_t end_track = start_track + ::engrave::score::voices;
    const Fraction tick = segment->tick();
    const StaffType *staff_type = staff->staff_type(segment->tick());

    // we need to check all the notes in all the staves of the part so that we don't get weird collisions
    // between accidentals etc with moved notes
    const Part *part = staff->part();
    const TrackRange part_track_range_or_default = part ? part->track_range() : TrackRange{start_track, end_track};
    const track_idx_t part_start_track = part_track_range_or_default.start_track;
    const track_idx_t part_end_track = part_track_range_or_default.end_track;

    if (is_tab || is_jianpu) {
        // A Jianpu digit carries its accidental in its label instead of an Accidental glyph.
        skip_accidentals(ctx.mut_layout_data(), segment, start_track, end_track);
    }

    const bool is_simple_tab =
        !staff->staff_type() || (!staff->staff_type()->stem_through() && !staff->staff_type()->is_common_tab_staff());
    if (staff && staff->is_tab_staff(tick) && is_simple_tab) {
        // Positions of notes should be reset in case we are changing from common or full tab with offsets to simple which should have none
        for (track_idx_t track = part_start_track; track < part_end_track; ++track) {
            const EngravingItem *e = segment->effective_element(track);
            if (e && e->is_chord() && to_chord(e)->v_staff_idx() == staff_idx) {
                const Chord *chord = to_chord(e);
                Chord::LayoutData *chord_ldata = ctx.mut_ldata(chord);
                chord_ldata->set_pos_x(0.0);
            }
        }

        layout_segment_elements(segment, start_track, end_track, staff_idx, ctx);
        return;
    }

    ChordPosInfo pos_info = calculate_chord_pos_info(segment, staff_idx, part_start_track, part_end_track, ctx);

    if (pos_info.up_voices + pos_info.down_voices && (staff_type->stem_through() || staff_type->is_common_tab_staff())) {
        // TODO: use track as secondary sort criteria?
        // otherwise there might be issues with unisons between voices
        // in some corner cases

        calculate_max_note_widths(pos_info, tick, staff, ctx);

        OffsetInfo offset_info = centre_chords(segment, pos_info, staff_idx, tick, ctx);

        calculate_chord_offsets(segment, staff_idx, tick, offset_info, pos_info, ctx);

        apply_chord_offsets(segment, staff_idx, part_start_track, part_end_track, offset_info, pos_info, ctx);
    }

    if (!is_tab) {
        layout_ledger_lines(pos_info.chords, ctx);
        AccidentalsLayout::layout_accidentals(pos_info.chords, ctx);
        for (const Chord *chord : pos_info.chords) {
            for (const Chord *grace : chord->grace_notes()) {
                AccidentalsLayout::layout_accidentals(loia::Vec<const Chord *>::of(grace), ctx);
                ChordLayout::layout_jianpu_octave_dots(grace, ctx);
            }
            ChordLayout::layout_jianpu_octave_dots(chord, ctx);
        }
    }

    layout_segment_elements(segment, part_start_track, part_end_track, staff_idx, ctx);

    for (const Chord *chord : pos_info.chords) {
        const Ornament *ornament = chord->find_ornament();
        if (ornament && ornament->show_cue_note()) {
            TLayout::layout_ornament_cue_note(ornament, ctx);
        }
    }
}

//---------------------------------------------------------
//   layoutChords2
//    - determine which notes need mirroring
//    - this is called once for each stem direction
//      eg, once for voices 1&3, once for 2&4
//      with all notes combined and sorted to resemble one chord
//    - return maximum non-mirrored notehead width
//---------------------------------------------------------

double ChordLayout::layout_chords2(loia::Vec<const Note *> &notes, bool up, LayoutContext &ctx) {
    int start_idx, end_idx, inc_idx;
    double max_width = 0.0;

    // loop in correct direction so that first encountered notehead wins conflict
    if (up) {
        // loop bottom up
        start_idx = 0;
        end_idx = int(notes.size());
        inc_idx = 1;
    } else {
        // loop top down
        start_idx = int(notes.size()) - 1;
        end_idx = -1;
        inc_idx = -1;
    }

    int prev_line = 1000;                           // line of previous notehead
                                                    // hack: start high so first note won't show as conflict
    bool prev_visible = false;                      // was last note visible?
    bool mirror = false;                            // should current notehead be mirrored?
                                                    // value is retained and may be used on next iteration
                                                    // to track mirror status of previous note
    bool is_left = notes[start_idx]->chord()->up(); // is notehead on left?
    const Chord *prev_chord = notes[start_idx]->chord();
    staff_idx_t prev_staff_idx = prev_chord->v_staff_idx(); // staff of last note (including staffMove)
    track_idx_t prev_track_idx = prev_chord->track();

    for (int idx = start_idx; idx != end_idx; idx += inc_idx) {
        const Note *note = notes[idx];           // current note
        const int line = note->string_or_line(); // line of current note
        const Chord *chord = note->chord();

        const staff_idx_t staff_idx = chord->v_staff_idx(); // staff of current note
        const track_idx_t track_idx = chord->track();
        const Staff *st = note->staff();
        const StaffType *tab = st->staff_type_for_element(note);
        const bool is_tab = note->staff() && note->staff()->is_tab_staff(note->chord()->tick());

        if (is_tab) {
            // TAB notes need to be laid out to set the fret string so we can calulate their width
            // Standard staves can get this information from the notehead symbol, so no need to lay out
            TLayout::layout_note(note, ctx.mut_ldata(note));
        }

        // there is a conflict
        // if this is same or adjacent line as previous note (and chords are on same staff!)
        // but no need to do anything about it if either note is invisible
        bool same_track = track_idx == prev_track_idx;

        bool conflict = (loia::abs(prev_line - line) < 2) && (prev_staff_idx == staff_idx) && note->display_visible() && prev_visible &&
                        (same_track || Chord::combine_voice(chord, prev_chord));

        // this note is on opposite side of stem as previous note
        // if there is a conflict
        // or if this the first note *after* a conflict
        if (conflict || (chord->up() != is_left)) {
            is_left = !is_left;
        }

        // determine if we would need to mirror current note
        // to get it to the correct side
        // this would be needed to get a note to left or downstem or right of upstem
        // whether or not we actually do this is determined later (based on user mirror property)
        bool nmirror = (chord->up() != is_left);

        // by default, notes and dots are not hidden
        // this may be changed later to allow unisons to share noteheads
        ctx.mut_ldata(note)->dots_hidden = false;

        // be sure chord position is initialized
        // chord may be moved to the right later
        // if there are conflicts between voices
        if (!chord->is_grace()) {
            ctx.mut_ldata(chord)->set_pos_x(0.0);
        }

        // let user mirror property override the default we calculated
        if (note->user_mirror() == DirectionH::AUTO) {
            mirror = nmirror;
        } else {
            mirror = note->chord()->up();
            if (note->user_mirror() == DirectionH::LEFT) {
                mirror = !mirror;
            }
        }
        ctx.mut_ldata(note)->mirror.set_value(mirror);
        if (Chord::StemData *stem = chord->mut_stem(ctx.mut_layout_data())) {
            stem->pos.set_x(StemLayout::stem_pos_x(chord));
            apply_stem_overrides(*chord, *stem);
            TLayout::layout_stem(chord, *stem, ctx.conf()); // needed because mirroring can cause stem position to change
        }

        // accumulate return value
        if (!mirror) {
            const double fret_background = ctx.conf().style_s(Sid::TAB_FRET_PADDING).val() * note->spatium();
            const double note_width = is_tab ? note->tab_head_width(tab) + 2 * fret_background : note->bbox_right_pos();
            max_width = loia::max(max_width, note_width);
        }

        // prepare for next iteration
        prev_chord = chord;
        prev_visible = note->display_visible();
        prev_staff_idx = staff_idx;
        prev_track_idx = track_idx;
        prev_line = line;
    }

    return max_width;
}

bool ChordLayout::chord_has_dots_all_invisible(const Chord *chord) {
    if (!chord->dots()) {
        return false;
    }

    for (const Note *note : chord->notes()) {
        for (const NoteDotData &dot : note->dots()) {
            if (dot.visible) {
                return false;
            }
        }
    }

    return true;
}

//---------------------------------------------------------
//   centerX
//    return x position for attributes
//---------------------------------------------------------

double ChordLayout::center_x(const Chord *chord) {
    // TAB 'notes' are always centered on the stem
    const Staff *st = chord->staff();
    const StaffType *stt = st->staff_type_for_element(chord);
    if (stt->is_tab_staff()) {
        return rendering::score::StemLayout::tab_stem_pos_x() * chord->spatium();
    }

    const Note *note = chord->up() ? chord->down_note() : chord->up_note();
    double x = note->pos().x() + note->notehead_center_x();
    return x;
}

//---------------------------------------------------------
//   placeDots
//---------------------------------------------------------

void ChordLayout::place_dots(loia::Span<const Chord *const> chords, loia::Span<const Note *const> notes, LayoutContext &ctx) {
    const Chord *chord = nullptr;
    for (const Chord *c : chords) {
        if (c->dots() > 0) {
            chord = c;
            break;
        } else {
            for (const Note *note : c->notes()) {
                ChordLayout::set_dot_relative_line(note, 0, ctx); // this manages the deletion of dots
            }
        }
    }

    const Staff *staff = chord ? chord->staff() : nullptr;
    if (!staff || (staff->is_tab_staff(chord->tick()) && !staff->staff_type(chord->tick())->stem_through())) {
        return;
    }
    loia::Vec<const Note *> top_down_notes;
    loia::Vec<const Note *> bottom_up_notes;
    loia::Vec<int> anchored_dots;
    // construct combined chords using the notes from overlapping chords
    get_note_list_for_dots(chord, top_down_notes, bottom_up_notes, anchored_dots);

    for (const Note *note : notes) {
        bool on_line = !(note->line() & 1) && !staff->is_jianpu_staff(chord->tick());
        if (on_line) {
            loia::HashMap<int, const Note *> already_added;
            bool finished = false;
            for (const Note *other_note : bottom_up_notes) {
                // Make sure invisible dots have no effect on visible dots, but are still layed out sensibly
                if (other_note->display_visible() != note->display_visible()) {
                    continue;
                }
                int dot_move = other_note->dot_position() == DirectionV::UP ? -1 : 1;
                int other_dot_loc = other_note->line() + dot_move;
                bool added = already_added.count(other_dot_loc);
                if (!added && engrave::base::contains(anchored_dots, other_dot_loc)) {
                    dot_move = -dot_move; // if the desired space is taken, adjust opposite
                } else if (added && already_added[other_dot_loc] != other_note) {
                    dot_move = -dot_move;
                }
                // set y for this note
                if (note == other_note) {
                    ChordLayout::set_dot_relative_line(note, dot_move, ctx);
                    finished = true;
                    anchored_dots.push_back(note->line() + dot_move);
                    already_added[other_note->line() + dot_move] = other_note;
                    break;
                }
            }
            if (!finished) {
                already_added.clear();
                for (const Note *other_note : top_down_notes) {
                    if (other_note->display_visible() != note->display_visible()) {
                        continue;
                    }
                    int dot_move = other_note->dot_position() == DirectionV::DOWN ? 1 : -1;
                    int other_dot_loc = other_note->line() + dot_move;
                    bool added = already_added.count(other_dot_loc);
                    if (!added && engrave::base::contains(anchored_dots, other_dot_loc)) {
                        dot_move = -dot_move;
                    } else if (added && already_added[other_dot_loc] != other_note) {
                        dot_move = -dot_move;
                    }
                    // set y for this note
                    if (note == other_note) {
                        ChordLayout::set_dot_relative_line(note, dot_move, ctx);
                        finished = true;
                        anchored_dots.push_back(note->line() + dot_move);
                        break;
                    }
                    if (!added) {
                        already_added[other_note->line() + dot_move] = other_note;
                    }
                }
            }
            IF_ASSERT_FAILED(finished) {
                // this should never happen
                // the note is on a line and topDownNotes and bottomUpNotes are all of the lined notes
                ChordLayout::set_dot_relative_line(note, 0, ctx);
            }
        } else {
            // on a space; usually this means the dot is on this same line, but there is an exception
            // for a unison within the same chord.
            for (const Note *other_note : note->chord()->notes()) {
                if (note == other_note) {
                    ChordLayout::set_dot_relative_line(note, 0, ctx); // same space as notehead
                    break;
                }
                if (note->line() == other_note->line()) {
                    bool adjust_down = (note->chord()->voice() & 1) && !note->chord()->up();
                    ChordLayout::set_dot_relative_line(note, adjust_down ? 2 : -2, ctx);
                    break;
                }
            }
        }
    }
}

void ChordLayout::set_dot_relative_line(const Note *note, int dot_move, LayoutContext &ctx) {
    double y = dot_move / 2.0;
    if (note->staff()->is_tab_staff(note->chord()->tick())) {
        // with TAB's, dotPosX is not set:
        // get dot X from width of fret text and use TAB default spacing
        const Staff *st = note->staff();
        const StaffType *tab = st->staff_type_for_element(note);
        if (tab->stem_through()) {
            // if fret mark on lines, use standard processing
            if (!tab->on_lines()) {
                // if fret marks above lines, raise the dots by half line distance
                y = -0.5;
            } else if (dot_move == 0) {
                bool odd_voice = note->voice() & 1;
                y = odd_voice ? 0.5 : -0.5;
            } else {
                y = 0.5;
            }
        }
        // if stems beside staff, do nothing
        else {
            return;
        }
    }
    y *= note->spatium() * note->staff()->line_distance(note->tick());

    // apply to dots

    const int raw_dots = static_cast<int>(note->chord()->dots());
    int cdots = raw_dots;

    if (note->staff()->is_jianpu_staff(note->chord()->tick())) {
        // Only the digit with the duration lines shows the dots that the lines leave.
        cdots = jianpu_duration_note(note->chord()) == note ? jianpu_residual_dots(note->chord()->duration_type().type(), cdots) : 0;
    }

    auto &dots = ctx.mut_ldata(note)->dots;
    dots.resize(static_cast<loia::usize>(loia::max(cdots, 0)));

    const loia::usize authored = loia::usize(loia::max(raw_dots, 0));
    const loia::usize first = authored > dots.size() && note->on_jianpu_staff() ? authored - dots.size() : 0;
    const double dot_mag = note->mag() * ctx.conf().style_d(Sid::DOT_MAG);
    const double dot_mag_s = dot_mag * (note->style().spatium() / note->default_spatium());
    const RectF dot_bbox = note->score()->engraving_font()->bbox(SymId::AUGMENTATION_DOT, dot_mag_s);
    for (loia::usize i = 0; i < dots.size(); ++i) {
        NoteDotData &dot = dots[i];
        dot.track = note->track();
        dot.mag = dot_mag;
        dot.bbox = dot_bbox;
        apply_dot_overrides(*note, static_cast<loia::u32>(first + i), dot);
        dot.pos.set_y(y);
    }
}

void ChordLayout::set_dot_x(LayoutDataStore &store, loia::Span<const Chord *const> chords,
                            const loia::Array<double, 3 * ::engrave::score::voices> &dot_pos, const Staff *staff, const double up_dot_pos_x,
                            const double down_dot_pos_x) {
    // Look for conflicts in up-stem and down-stemmed chords. If conflicts, all dots are aligned
    // to the same vertical line. If no conflicts, each chords aligns the dots individually.
    // Also check for conflicts between similarly stemmed voices where at least one voice is laid out independently
    loia::HashSet<track_idx_t> combine_chord_conflicts;
    loia::HashSet<track_idx_t> separate_chord_conflicts;
    for (const Chord *chord1 : chords) {
        for (const Chord *chord2 : chords) {
            if ((chord1 != chord2) &&
                ((chord1->up() && !chord2->up() && chord2->up_note()->line() - chord1->down_note()->line() < 2) ||
                 (!chord1->up() && chord2->up() && chord1->up_note()->line() - chord2->down_note()->line() < 2)) &&
                Chord::combine_voice(chord1, chord2)) {
                combine_chord_conflicts.insert(chord1->track());
                combine_chord_conflicts.insert(chord2->track());
            } else if ((chord1 != chord2) &&
                       ((chord1->up() && chord2->up() && chord1->up_note()->line() - chord2->down_note()->line() < 2) ||
                        (!chord1->up() && !chord2->up() && chord1->up_note()->line() - chord2->down_note()->line() < 2)) &&
                       !Chord::combine_voice(chord1, chord2)) {
                separate_chord_conflicts.insert(chord1->track());
                separate_chord_conflicts.insert(chord2->track());
            }
        }
    }

    const double max_pos_x = loia::max(up_dot_pos_x, down_dot_pos_x);
    for (const Chord *chord : chords) {
        if (chord_has_dots_all_invisible(chord)) {
            continue;
        }
        const bool combine_voices = chord->should_combine_voice();
        const loia::usize idx = (::engrave::score::voices * (chord->staff_idx() - staff->idx() + 1)) + chord->voice();
        if (!combine_chord_conflicts.empty()) {
            // There are conflicts
            if (engrave::base::contains(combine_chord_conflicts, chord->track())) {
                // In this voice
                store.mut_data(*chord)->dot_pos_x = max_pos_x;
            } else {
                // Elsewhere
                // If combining voices, set to max pos, if separating set to own dot pos
                store.mut_data(*chord)->dot_pos_x = combine_voices ? max_pos_x : dot_pos[idx];
            }
        } else {
            // There are no conflicts
            if (combine_voices) {
                if (engrave::base::contains(separate_chord_conflicts, chord->track())) {
                    // Set to own dot pos if this is conflicting with a chord set to lay out independently
                    store.mut_data(*chord)->dot_pos_x = dot_pos[idx];
                } else {
                    // Combine with other voices
                    if (chord->up()) {
                        store.mut_data(*chord)->dot_pos_x = up_dot_pos_x;
                    } else {
                        store.mut_data(*chord)->dot_pos_x = down_dot_pos_x;
                    }
                }
            } else {
                // Separate
                store.mut_data(*chord)->dot_pos_x = dot_pos[idx];
            }
        }
    }
}

//---------------------------------------------------------
//   layoutChords3
//    - calculate positions of dots
//---------------------------------------------------------

void ChordLayout::layout_chords3(loia::Span<const Chord *const> chords, loia::Span<const Note *const> notes, const Staff *staff,
                                 LayoutContext &ctx) {
    Fraction tick = notes.front()->chord()->segment()->tick();
    const MStyle &style = ctx.conf().style();
    double sp = staff->spatium(tick);
    double step_distance = sp * staff->line_distance(tick) * .5;
    int step_offset = staff->staff_type(tick)->step_offset();

    double up_dot_pos_x = 0.0;
    double down_dot_pos_x = 0.0;
    // Track dot position of voices on this stave and possible cross voices from above & below
    loia::Array<double, 3 * ::engrave::score::voices> dot_pos{};

    const bool is_jianpu = staff->is_jianpu_staff(tick);

    int n_notes = int(notes.size());

    for (int i = n_notes - 1; i >= 0; --i) {
        const Note *note = notes[i];
        DirectionV dot_position = note->user_dot_position();
        const Chord *chord = note->chord();
        if (chord->dots()) {
            if (dot_position == DirectionV::AUTO && n_notes > 1 && note->display_visible() && !note->dots_hidden()) {
                // resolve dot conflicts
                int line = is_jianpu ? 0 : note->line();
                const Note *above = (i < n_notes - 1) ? notes[i + 1] : nullptr;
                if (above && (!above->visible() || above->dots_hidden() || above->chord()->dots() == 0 ||
                              !Chord::combine_voice(chord, above->chord()))) {
                    above = nullptr;
                }
                int interval_above = above ? line - above->line() : 1000;
                const Note *below = (i > 0) ? notes[i - 1] : nullptr;
                if (below && (!below->visible() || below->dots_hidden() || below->chord()->dots() == 0 ||
                              !Chord::combine_voice(chord, below->chord()))) {
                    below = nullptr;
                }
                int interval_below = below ? below->line() - line : 1000;
                if ((line & 1) == 0) {
                    // line
                    if (interval_above == 1 && interval_below != 1) {
                        dot_position = DirectionV::DOWN;
                    } else if (interval_below == 1 && interval_above != 1) {
                        dot_position = DirectionV::UP;
                    } else if (interval_above == 0 || interval_below == 0) {
                        // unison
                        dot_position = DirectionV::AUTO; // unison conflicts taken care of later
                    }
                } else {
                    // space
                    if (interval_above == 0 && above->chord()->dots()) {
                        // unison
                        if (!(note->voice() & 1)) {
                            dot_position = DirectionV::UP; // space, doesn't matter
                        } else {
                            if (!(above->voice() & 1)) {
                                ctx.mut_ldata(above)->dot_position = DirectionV::UP;
                            } else {
                                dot_position = DirectionV::DOWN;
                            }
                        }
                    }
                }
            }
        }
        if (dot_position == DirectionV::AUTO) {
            dot_position = note->voice() & 1 ? DirectionV::DOWN : DirectionV::UP;
        }
        ctx.mut_ldata(note)->dot_position = dot_position;
    }

    // Now, we can resolve note conflicts as a superchord
    place_dots(chords, notes, ctx);

    // Calculate the chords' dotPosX, and find the leftmost point for accidental layout
    for (const Chord *chord : chords) {
        bool up_value = chord->up();

        if (Chord::StemSlashData *slash = chord->mut_stem_slash(ctx.mut_layout_data())) {
            apply_stem_slash_overrides(*chord, *slash);
            TLayout::layout_stem_slash(chord, *slash, ctx.conf());
        }

        double overlap_mirror;
        Chord::StemData *stem = chord->mut_stem(ctx.mut_layout_data());
        if (stem) {
            overlap_mirror = chord->stem_line_width_mag();
        } else if (chord->duration_type().head_type() == NoteHeadType::HEAD_WHOLE) {
            overlap_mirror = style.style_absolute(Sid::STEM_WIDTH) * chord->mag();
        } else {
            overlap_mirror = 0.0;
        }

        double min_dot_pos_x = 0.0;

        loia::Vec<const Note *> chord_notes;
        chord_notes.reserve(chord->notes().size());
        for (const Note *n : chord->notes()) chord_notes.push_back(n);
        loia::sort(chord_notes.begin(), chord_notes.end(),
                   [](const Note *n1, const Note *n2) noexcept -> bool { return n1->line() < n2->line(); });
        for (const Note *note : chord_notes) {
            double note_x = 0.0;
            // Jianpu digits are neither mirrored nor offset to a stem side.
            if (!is_jianpu) {
                if (note->ldata()->mirror()) {
                    if (up_value) {
                        note_x = StemLayout::stem_pos_x(chord) - overlap_mirror;
                    } else {
                        note_x = -note->head_body_width() + overlap_mirror;
                    }
                } else if (up_value) {
                    note_x = chord->note_head_width() - note->head_body_width();
                }
            }

            double ny = is_jianpu ? 0.0 : (note->line() + step_offset) * step_distance;
            if (note->ldata()->pos().y() != ny) {
                ctx.mut_ldata(note)->set_pos_y(ny);
                if (stem) {
                    apply_stem_overrides(*chord, *stem);
                    TLayout::layout_stem(chord, *stem, ctx.conf());
                    if (Chord::HookData *hook = chord->mut_hook(ctx.mut_layout_data())) {
                        hook->pos.set_y(chord->stem_flag_position().y());
                    }
                }
            }

            const double dot_x = note_x + note->head_body_width() + chord->pos().x();
            if (chord->dots()) {
                const loia::usize idx = (::engrave::score::voices * (chord->staff_idx() - staff->idx() + 1)) + chord->voice();
                dot_pos[idx] = loia::max(dot_pos[idx], dot_x);
            }

            ctx.mut_ldata(note)->set_pos_x(note_x);
            min_dot_pos_x = loia::max(min_dot_pos_x, dot_x);
        }

        //---------------------------------------------------
        //    layout dots simply
        //     we will check for conflicts after all the notes have been processed
        //---------------------------------------------------

        if (chord->dots()) {
            if (chord_has_dots_all_invisible(chord)) {
                ctx.mut_ldata(chord)->dot_pos_x = min_dot_pos_x;
            } else if (chord->up()) {
                up_dot_pos_x = loia::max(up_dot_pos_x, min_dot_pos_x);
            } else {
                down_dot_pos_x = loia::max(down_dot_pos_x, min_dot_pos_x);
            }
        }
    }

    set_dot_x(ctx.mut_layout_data(), chords, dot_pos, staff, up_dot_pos_x, down_dot_pos_x);
}

void ChordLayout::layout_ledger_lines(loia::Span<const Chord *const> chords, LayoutContext &ctx) {
    for (const Chord *item : chords) {
        update_ledger_lines(item, ctx);
        refresh_shape(ctx.mut_layout_data(), item);
        for (const Chord *grace : item->grace_notes()) {
            update_ledger_lines(grace, ctx);
            refresh_shape(ctx.mut_layout_data(), grace);
        }
    }
}

//---------------------------------------------------------
//   getNoteListForDots
//      This method populates three lists: one for chord notes that need to be checked from the top down,
//      one for chords from the bottom up, and one for spaces (where the dot will be in that space)
//---------------------------------------------------------

void ChordLayout::get_note_list_for_dots(const Chord *c, loia::Vec<const Note *> &top_down_notes, loia::Vec<const Note *> &bottom_up_notes,
                                         loia::Vec<int> &anchored_dots) {
    const Measure *measure = c->measure();
    const auto chord_at_track = [&](track_idx_t track) -> const Chord * {
        if (c->is_layout_copy() && c->segment()) {
            const auto *item = c->segment()->effective_element(track);
            return item && item->is_chord() ? to_chord(item) : nullptr;
        }
        return measure->find_chord(c->tick(), track);
    };
    bool has_voices = measure->rendered().has_voices(c->v_staff_idx(), c->tick(), c->ticks(), true);
    bool has_upper_cross_notes = false;
    bool has_lower_cross_notes = false;
    const TrackRange part_track_range = c->part()->track_range();
    staff_idx_t part_top_staff = track2staff(part_track_range.start_track);
    staff_idx_t part_bottom_staff = track2staff(part_track_range.end_track);
    track_idx_t start_voice = c->track() - c->voice();
    // Get the last track we need to check for cross staff notes.
    // Either 1 stave away from the stave we are laying out or the bottom staff of the part
    track_idx_t last_voice = loia::min(c->v_staff_idx() + 2, part_bottom_staff) * ::engrave::score::voices;

    // Check for cross staff notes on staff above without dots
    if (part_top_staff != c->v_staff_idx()) {
        for (loia::usize i = part_top_staff * ::engrave::score::voices; i < (part_top_staff + 1) * ::engrave::score::voices; ++i) {
            if (const Chord *voice_chord = chord_at_track(i)) {
                if (voice_chord->v_staff_idx() == c->v_staff_idx()) {
                    has_upper_cross_notes = true;
                    start_voice = i;
                    break;
                }
            }
        }
    }

    // Check for cross staff notes on stave below
    if (part_bottom_staff != c->v_staff_idx()) {
        for (loia::usize i = (c->v_staff_idx() + 1) * ::engrave::score::voices; i < last_voice; ++i) {
            if (const Chord *voice_chord = chord_at_track(i)) {
                if (voice_chord->v_staff_idx() == c->v_staff_idx()) {
                    has_lower_cross_notes = true;
                    break;
                }
            }
        }
    }

    if (!has_voices && !(has_upper_cross_notes || has_lower_cross_notes)) {
        // only this voice, so topDownNotes is just the notes in the chord
        for (const Note *note : c->notes()) {
            if (note->line() & 1) {
                int new_offset = 0;
                bool adjust_down = (c->voice() & 1) && !c->up();
                if (!anchored_dots.empty() && anchored_dots.back() == note->line()) {
                    if (anchored_dots.size() >= 2 && anchored_dots[anchored_dots.size() - 2] == note->line() + (adjust_down ? 2 : -2)) {
                        new_offset = adjust_down ? -2 : 2;
                    } else {
                        new_offset = adjust_down ? 2 : -2;
                    }
                }
                anchored_dots.push_back(note->line() + new_offset);
            } else {
                top_down_notes.push_back(note);
            }
        }
    } else {
        // Get a list of notes in this staff that adjust dots from top down,
        // bottom up, and also start our locked-in dot list by adding all lines where dots are
        // guaranteed
        last_voice = has_lower_cross_notes ? last_voice : (c->v_staff_idx() + 1) * ::engrave::score::voices;
        // Check staves above and below for moved chords (If staff below is available)
        for (loia::usize i = start_voice; i < last_voice; ++i) {
            if (const Chord *voice_chord = chord_at_track(i)) {
                // Skip chords on adjacent staves which have not been moved to this staff
                if (voice_chord->v_staff_idx() != c->v_staff_idx()) {
                    continue;
                }
                bool start_from_top = !((voice_chord->voice() & 1) && !voice_chord->up()) && voice_chord->staff_move() != -1;
                if (start_from_top) {
                    for (const Note *note : voice_chord->notes()) {
                        if (note->line() & 1) {
                            anchored_dots.push_back(note->line());
                        } else {
                            top_down_notes.push_back(note);
                        }
                    }
                } else {
                    for (const Note *note : voice_chord->notes()) {
                        if (note->line() & 1) {
                            anchored_dots.push_back(note->line());
                        } else {
                            bottom_up_notes.push_back(note);
                        }
                    }
                }
            }
        }
    }
    // our two lists now contain only notes that are on lines
    loia::sort(top_down_notes.begin(), top_down_notes.end(),
               [](const Note *n1, const Note *n2) noexcept { return n1->line() < n2->line(); });
    loia::sort(bottom_up_notes.begin(), bottom_up_notes.end(),
               [](const Note *n1, const Note *n2) noexcept { return n1->line() > n2->line(); });
}

void ChordLayout::append_grace_notes(const Chord *chord, LayoutContext &ctx) {
    const Segment *segment = chord->segment();
    track_idx_t track = chord->track();
    GraceNotesGroup &gnb = ctx.update_grace_group(chord, false);
    GraceNotesGroup &gna = ctx.update_grace_group(chord, true);

    //Attach graceNotesBefore of this chord to *this* segment
    if (!gnb.empty()) {
        // If this segment already contains grace notes in the same voice (could happen if a
        // previous chord has appended grace-notes-after here) put them in the same vector.
        if (GraceNotesGroup *gng = segment->pre_appended_item(track)) {
            for (auto *c : gnb) {
                gng->push_back(c);
            }
        } else {
            gnb.set_appended_segment(segment);
            segment->pre_append(&gnb, track, ctx.mut_layout_data());
        }
    }

    //Attach graceNotesAfter of this chord to the *following* segment
    if (!gna.empty()) {
        const Segment *following_seg = grace_notes_after_segment(chord);
        if (following_seg) {
            gna.set_appended_segment(following_seg);
            following_seg->pre_append(&gna, track, ctx.mut_layout_data());
        }
    }
}

const Segment *ChordLayout::grace_notes_after_segment(const Chord *chord) {
    if (chord->grace_notes_after().empty()) {
        return nullptr;
    }
    const Measure *measure = chord->measure();
    staff_idx_t staff_idx = chord->staff_idx();
    const Segment *segment = measure->rendered().find_segment(SegmentType::ALL, chord->end_tick());
    while (segment &&
           (!segment->has_effective_elements(staff2track(staff_idx), staff2track(staff_idx + 1) - 1) || segment->is_time_tick_type())) {
        segment = rendered_after(*segment).first();
    }
    return segment;
}

/* Grace-notes-after have the special property of belonging to
*  a segment but being pre-appended to another. This repositioning
*  is needed and must be called AFTER horizontal spacing is calculated. */
void ChordLayout::reposition_grace_notes_after(const Segment *segment, loia::usize tracks, LayoutContext &ctx) {
    for (track_idx_t track = 0; track < tracks; track++) {
        GraceNotesGroup *gng = segment->pre_appended_item(track);
        if (!gng) {
            continue;
        }
        for (const Chord *chord : *gng) {
            double offset = segment->ldata()->pos().x() - chord->layout_parent()->layout_parent()->ldata()->pos().x();
            // Difference between the segment they "belong" and the segment they are "appended" to.
            ctx.mut_ldata(chord)->set_pos(chord->ldata()->pos().x() + offset, 0.0);
        }
    }
}

void ChordLayout::clear_line_attach_points(const Measure *measure, LayoutDataStore &store) {
    for (const Segment &s : measure->segments()) {
        if (!s.is_chord_rest_type()) {
            continue;
        }
        for (const EngravingItem *e : s.effective_elements()) {
            if (!e || !e->is_chord()) {
                continue;
            }
            const Chord *c = to_chord(e);
            for (const Note *n : c->notes()) {
                n->line_attach_points(store).clear();
            }
            for (const Chord *ch : c->grace_notes()) {
                for (const Note *n : ch->notes()) {
                    n->line_attach_points(store).clear();
                }
            }
        }
    }
}

/* We perform a pre-layout of ties and glissandi to obtain the attach points and attach them to
 * the notes of the chord. Will be needed for spacing calculation, particularly to
 * enforce minTieLength. The true layout of ties and glissandi is done much later. */
void ChordLayout::update_line_attach_points(const Chord *chord, bool is_first_in_measure, LayoutContext &ctx) {
    if (chord->ends_note_anchored_line()) {
        for (const Note *note : chord->notes()) {
            for (const Spanner *sp : note->spanner_back()) {
                if (sp->is_glissando()) {
                    TLayout::layout_glissando(to_glissando(sp), ctx);
                } else if (sp->is_guitar_bend()) {
                    const StaffType *staff_type = chord->staff_type();
                    bool is_dive_on_tab = to_guitar_bend(sp)->is_dive() && staff_type && staff_type->is_tab_staff();
                    if (!is_dive_on_tab) {
                        TLayout::layout_guitar_bend(to_guitar_bend(sp), ctx);
                    }
                } else if (sp->is_note_line()) {
                    TLayout::layout_note_line(to_note_line(sp), ctx);
                }
            }
        }
    }
    if (is_first_in_measure) {
        for (const Note *note : chord->notes()) {
            const Tie *tie_back = note->tie_back();
            if (tie_back && (note->incoming_partial_tie() ||
                             (tie_back->start_note() && tie_back->start_note()->find_measure() != note->find_measure()))) {
                SlurTieLayout::layout_tie_back(tie_back, note->find_measure()->system(), ctx);
            }
        }
    }
    for (const Note *note : chord->notes()) {
        const Tie *tie = note->tie_for();
        if (tie) {
            if (tie->is_partial_tie()) {
                SlurTieLayout::layout_tie_for(tie, note->find_measure()->system(), ctx); // line attach points are updated here
            }

            const Note *end_note = tie->end_note();
            if (!end_note) {
                continue;
            }
            const Measure *end_note_measure = end_note->find_measure();
            const Measure *note_measure = note->find_measure();
            if (end_note_measure == note_measure || end_note_measure->system() != note_measure->system()) {
                SlurTieLayout::layout_tie_for(tie, note->find_measure()->system(), ctx); // line attach points are updated here
            }
        }
    }

    SlurTieLayout::layout_laissez_vib_chord(chord, ctx);
}

void ChordLayout::layout_chord_base_fingering(const Chord *chord, System *system, LayoutContext &ctx) {
    loia::BTreeSet<staff_idx_t> shapes_to_recreate;
    loia::Vec<const Note *> notes;
    const Segment *segment = chord->segment();
    for (const Chord *gc : chord->grace_notes()) {
        for (const Note *n : gc->notes()) {
            notes.push_back(n);
        }
    }
    for (const Note *n : chord->notes()) {
        notes.push_back(n);
    }
    loia::Vec<const Fingering *> fingerings;
    for (const Note *note : notes) {
        for (const EngravingItem *el : note->el()) {
            if (el->is_fingering()) {
                const Fingering *f = to_fingering(el);
                if (f->layout_type() == ElementType::CHORD && !f->is_on_cross_beam_side()) {
                    // Fingering on top of cross-staff beams must be laid out later
                    if (f->place_above()) {
                        fingerings.push_back(f);
                    } else {
                        fingerings.insert(fingerings.begin(), f);
                    }
                }
            }
        }
    }
    for (const Fingering *f : fingerings) {
        TLayout::layout_fingering(f, ctx.mut_ldata(f));
        if (f->add_to_skyline()) {
            const Note *n = f->note();
            RectF r = f->ldata()->bbox().translated(f->pos() + n->pos() + n->chord()->pos() + segment->pos() + segment->measure()->pos());
            system->staff(f->note()->chord()->v_staff_idx())->skyline().add(r, f);
        }
        shapes_to_recreate.insert(f->staff_idx());
    }
    for (staff_idx_t staff_idx : shapes_to_recreate) {
        segment->create_shape(staff_idx, ctx.mut_layout_data());
    }
}

// called after final position of note is set
void ChordLayout::layout_note2(const Note *item, LayoutContext &ctx) {
    const Chord *chord = item->chord();
    const Staff *staff = item->staff();
    if (!staff) {
        return;
    }

    Note::LayoutData *ldata = ctx.mut_ldata(item);
    const StaffType *staff_type = staff->staff_type_for_element(item);
    // for standard staves this is done in Score::layoutChords3()
    // so that the results are available there
    const bool is_tab_staff = staff_type && staff_type->is_tab_staff();
    // First, for tab staves that have show back-tied fret marks option, we add parentheses to the tied note if
    // the tie spans a system boundary. This can't be done in layout as the system of each note is not decided yet
    const ShowTiedFret show_tied_fret = static_cast<ShowTiedFret>(item->style().value(Sid::TAB_SHOW_TIED_FRET).to_int());
    const bool tie_back_paren = is_tab_staff && !item->fixed() && item->tie_back() &&
                                (show_tied_fret != ShowTiedFret::TIE_AND_FRET || item->is_continuation_of_bend()) &&
                                !item->should_hide_fret();
    bool use_parens = (tie_back_paren || item->display_ghost()) && !item->hide_generated_parens();

    if (item->harmonic() && item->display_fret() != Note::DisplayFretOption::NATURAL_HARMONIC) {
        use_parens = false;
    }

    if (use_parens) {
        ldata->has_generated_parens = true;
    } else if (!item->display_ghost() || item->should_hide_fret() || item->hide_generated_parens()) {
        ldata->has_generated_parens = false;
    }

    int dots = chord->dots();
    if (dots && !item->dots().empty()) {
        if (chord->slash() && !item->visible()) {
            ctx.mut_ldata(item)->dots_hidden = true;
        }
        // if chords have notes with different mag, dots must still  align
        double correct_mag = chord->notes().size() > 1 ? chord->mag() : item->mag();
        double d = ctx.conf().point(ctx.conf().style_s(Sid::DOT_NOTE_DISTANCE)) * correct_mag;
        double dd = ctx.conf().point(ctx.conf().style_s(Sid::DOT_DOT_DISTANCE)) * correct_mag;
        double x = is_tab_staff ? chord->dot_pos_x() - item->pos().x() : chord->dot_pos_x() - item->pos().x() - chord->pos().x();
        // in case of dots with different size, center-align them
        if (item->mag() != chord->mag() && chord->notes().size() > 1) {
            double relative_mag = item->mag() / chord->mag();
            double center_align_offset = item->dot(0)->bbox.width() * (1 / relative_mag - 1) / 2;
            x += center_align_offset;
        }
        // adjust dot distance for hooks
        const Chord::HookData *hook = chord->hook();
        if (chord->up() && hook && hook->visible) {
            const PointF hook_pos = hook->effective_pos();
            double hook_right = hook->width() + hook_pos.x() + chord->pos().x();
            double hook_bottom = hook->height() + hook_pos.y() + chord->pos().y() + (0.25 * item->spatium());
            // the top dot in the chord, not the dot for this particular note:
            double dot_y = chord->notes().back()->y() + chord->notes().back()->dots().front().effective_pos().y();
            if (chord->dot_pos_x() < hook_right && dot_y < hook_bottom) {
                d = hook->width();
            }
        }
        // if TAB and stems through staff
        if (is_tab_staff && staff_type->stem_through()) {
            // with TAB's, dot Y is not calculated during layoutChords3(),
            // as layoutChords3() is not even called for TAB's;
            // set_dot_relative_line() also populates NoteDotData entries
            ChordLayout::set_dot_relative_line(item, 0, ctx);

            // use TAB default note-to-dot spacing
            dd = ::stafftype_tab_defaultdotdist_x.to_absolute(item->spatium());
            d = dd * 0.5;
        }

        // apply to dots
        // Invisible dots are laid out separately,
        // with a distance of 0.1sp to distinguish from visible ones
        double visible_x = x + d;
        double invisible_x = x;

        for (NoteDotData &dot : ctx.mut_ldata(item)->dots) {
            if (dot.visible) {
                dot.pos.set_x(visible_x);
                visible_x += dd;
            } else {
                invisible_x += (0.1 * item->spatium());
                dot.pos.set_x(invisible_x);
                invisible_x += item->sym_width(SymId::AUGMENTATION_DOT) * dot.mag;
            }
        }
    }

    // layout elements attached to note
    for (const EngravingItem *e : item->el()) {
        if (e->is_symbol()) {
            ctx.mut_ldata(e)->set_mag(item->mag());
            TLayout::layout_item(e, ctx);
        } else if (e->is_fingering()) {
            // don't set mag; fingerings should not scale with note
            const Fingering *f = to_fingering(e);
            if (f->property_flags(Pid::PLACEMENT) == PropertyFlags::STYLED) {
                ctx.mut_ldata(f)->placed = f->calculate_placement();
            }
            // layout fingerings that are placed relative to notehead
            // fingerings placed relative to chord will be laid out later
            if (f->layout_type() == ElementType::NOTE) {
                TLayout::layout_fingering(f, ctx.mut_ldata(f));
            }
        } else {
            ctx.mut_ldata(e)->set_mag(item->mag());
            TLayout::layout_item(e, ctx);
        }
    }

    TLayout::fill_note_shape(item, ldata);
}

void ChordLayout::create_paren_groups(LayoutDataStore &store, const Chord *chord) {
    loia::Vec<NoteParenthesisInfo> groups = chord->note_parentheses();
    loia::Vec<Note *> generated;
    for (Note *note : chord->notes())
        if (note->ldata()->has_generated_parens() && !note->parenthesis_info()) generated.push_back(note);
    if (!generated.empty()) groups.emplace_back(loia::move(generated), true);

    auto &output = store.mut_data(*chord)->parentheses;
    auto shape = chord->shape();
    shape.remove_if([](const ShapeElement &element) { return element.is_type(ElementType::PARENTHESIS); });
    store.mut_data(*chord)->set_shape(shape);
    output.clear();
    output.reserve(groups.size());
    for (loia::usize i = 0; i < groups.size(); ++i) {
        auto &group = output.emplace_back(Chord::ParenthesisGroup{loia::move(groups[i]), {}, {}});
        const auto notes = group.info.notes();
        const bool any_visible =
            loia::any_of(notes.begin(), notes.end(), [](const Note *note) noexcept { return note->display_visible(); });
        for (bool left : loia::Array{true, false}) {
            ParenthesisData &paren = left ? group.left : group.right;
            paren.track = chord->track();
            paren.direction = left ? DirectionH::LEFT : DirectionH::RIGHT;
            paren.generated = group.info.generated();
            paren.visible = any_visible;
            paren.color = chord->color();
            paren.z = default_z(ElementType::PARENTHESIS);
        }
    }
}

void ChordLayout::check_start_end_slurs(const Chord *chord, LayoutContext &ctx) {
    chord->start_end_slurs(ctx.mut_layout_data()).reset();
    for (const Spanner *spanner : chord->starting_spanners()) {
        if (!spanner->is_slur()) {
            continue;
        }
        const Slur *slur = to_slur(spanner);
        SlurTieLayout::compute_up(slur, ctx);
        if (slur->up()) {
            chord->start_end_slurs(ctx.mut_layout_data()).start_up = true;
        } else {
            chord->start_end_slurs(ctx.mut_layout_data()).start_down = true;
        }
        // Check if end chord has been connected to this slur. If not, connect it in layout data.
        if (!slur->end_chord()) {
            continue;
        }
        slur->end_chord()->add_layout_ending_spanner(slur, ctx.mut_layout_data());
    }
    for (const Spanner *spanner : chord->ending_spanners()) {
        if (!spanner->is_slur()) {
            continue;
        }
        if (to_slur(spanner)->up()) {
            chord->start_end_slurs(ctx.mut_layout_data()).end_up = true;
        } else {
            chord->start_end_slurs(ctx.mut_layout_data()).end_down = true;
        }
    }
}

void ChordLayout::fill_shape(const ChordRest *item, ChordRest::LayoutData *ldata, const LayoutConfiguration &conf) {
    switch (item->type()) {
        case ElementType::CHORD: fill_shape(to_chord(item), static_cast<Chord::LayoutData *>(ldata)); break;
        case ElementType::MEASURE_REPEAT: fill_shape(to_measure_repeat(item), static_cast<MeasureRepeat::LayoutData *>(ldata), conf); break;
        default: RestLayout::fill_shape(to_rest(item), static_cast<Rest::LayoutData *>(ldata), conf); break;
    }
}

Shape ChordLayout::chord_rest_shape(const ChordRest *item) {
    Shape shape;
    {
        for (const Lyrics *l : item->lyrics()) {
            if (!l || !l->add_to_skyline() || l->empty()) {
                continue;
            }
            RectF bbox = l->ldata()->bbox().translated(l->pos());
            shape.add_horizontal_spacing(l, bbox.left(), bbox.right());
        }
    }

    return shape;
}

bool ChordLayout::leave_space_for_tie(const Articulation *item) {
    if (!item->ownership_parent() || !item->ownership_parent()->is_chord()) {
        return false;
    }

    const Chord *chord = to_chord(item->chord_rest());
    bool up = item->ldata()->up;
    const Note *note = up ? chord->up_note() : chord->down_note();
    const Tie *tie_for = note->tie_for();
    const Tie *tie_back = note->tie_back();

    if (!tie_for && !tie_back) {
        return false;
    }

    bool leave_space = (tie_for && tie_for->up() == up && tie_for->is_outer_tie_of_chord(Grip::START)) ||
                       (tie_back && tie_back->up() == up && tie_back->is_outer_tie_of_chord(Grip::END));

    return leave_space;
}

void ChordLayout::fill_shape(const Chord *item, ChordRest::LayoutData *ldata) {
    Shape &shape = ldata->reset_composite_shape();

    const Chord::HookData *hook = item->hook();

    const Chord::StemData *stem = item->stem();

    const Chord::StemSlashData *stem_slash = item->stem_slash();

    const TremoloSingleChord *tremolo = item->tremolo_single_chord();

    const Arpeggio *arpeggio = item->arpeggio();
    const Arpeggio *span_arpeggio = item->span_arpeggio();

    const BeamSegment *beamlet = item->beamlet();

    if (hook && hook->add_to_skyline()) {
        shape.add(hook->bbox.translated(hook->effective_pos()), item, ElementType::HOOK, false, hook->visible);
    }

    if (stem && stem->add_to_skyline()) {
        shape.add(stem->bbox.translated(stem->effective_pos()), item, ElementType::STEM, false, stem->visible);
    }

    if (stem_slash && stem_slash->add_to_skyline()) {
        shape.add(stem_slash->bbox.translated(stem_slash->effective_pos()), item, ElementType::STEM_SLASH, false, stem_slash->visible);
    }

    // A preliminary chord shape precedes stem and tremolo layout.
    if (tremolo && tremolo->add_to_skyline() && tremolo->ldata()->is_set_shape()) {
        tremolo->append_shape(shape, tremolo->pos());
    }

    if (arpeggio && arpeggio->add_to_skyline()) {
        arpeggio->append_shape(shape, arpeggio->pos());
    }

    if (span_arpeggio && !arpeggio && span_arpeggio->v_staff_idx() != item->v_staff_idx() && span_arpeggio->add_to_skyline()) {
        PointF span_arp_pos = span_arpeggio->pos() - (item->page_pos() - span_arpeggio->chord()->page_pos());
        span_arpeggio->append_shape(shape, span_arp_pos);
    }

    for (const Note *note : item->notes()) {
        note->append_shape(shape, note->pos());
    }

    if (const ChordRest::TabDurationData *td = item->tab_dur(); td && td->visible) {
        shape.add(td->bbox.translated(td->pos), item, ElementType::TAB_DURATION_SYMBOL, false, td->visible);
    }

    for (const auto &paren_info : item->layout_parentheses()) {
        if (paren_info.left.add_to_skyline()) {
            shape.add_translated(paren_info.left.shape, paren_info.left.effective_pos());
        }
        if (paren_info.right.add_to_skyline()) {
            shape.add_translated(paren_info.right.shape, paren_info.right.effective_pos());
        }
    }

    for (const EngravingItem *e : item->el()) {
        if (e->add_to_skyline()) {
            e->append_shape(shape, e->pos());
        }
    }

    shape.add(chord_rest_shape(item)); // add lyrics

    for (const Chord::LedgerLineData &ll : item->ledger_lines()) {
        shape.add(ll.bbox.translated(ll.pos), item, ElementType::LEDGER_LINE, false, ll.visible);
    }

    for (const ChordRest::JianpuDurationLineData &line : item->jianpu_duration_lines()) {
        shape.add(line.bbox.translated(line.pos), item, ElementType::JIANPU_DURATION_LINE, false, line.visible);
    }

    if (beamlet && stem) {
        double x_pos = beamlet->line.p1().x() - stem->pos.x();
        if (beamlet->is_before && !item->up()) {
            x_pos -= stem->width();
        } else if (!beamlet->is_before && item->up()) {
            x_pos += stem->width();
        }
        shape.add(beamlet->shape().translate(PointF(-x_pos, 0.0)));
    }

    for (const Articulation *a : item->articulations()) {
        // Only add lv to shape
        if (a->is_laissez_vib()) {
            a->append_shape(shape, a->pos());
        }
    }

    const Parenthesis *left_paren = item->left_paren();
    if (left_paren && left_paren->add_to_skyline()) {
        left_paren->append_shape(shape, left_paren->pos());
    }
    const Parenthesis *right_paren = item->right_paren();
    if (right_paren && right_paren->add_to_skyline()) {
        right_paren->append_shape(shape, right_paren->pos());
    }
}

void ChordLayout::fill_shape(const MeasureRepeat *item, MeasureRepeat::LayoutData *ldata, const LayoutConfiguration &) {
    Shape &shape = ldata->reset_composite_shape();

    shape.add(item->number_rect(), item);
    shape.add(item->sym_bbox(ldata->sym_id), item);
}

void ChordLayout::add_line_attach_points(const Spanner *spanner, LayoutDataStore &store) {
    LOIA_DEBUG_ASSERT(spanner->anchor() == Spanner::Anchor::NOTE);

    const Note *start_note = nullptr;
    const Note *end_note = nullptr;

    const EngravingItem *start_element = spanner->start_element();
    const EngravingItem *end_element = spanner->end_element();
    if (start_element && start_element->is_note()) {
        start_note = to_note(start_element);
    }
    if (end_element && end_element->is_note()) {
        end_note = to_note(end_element);
    }
    if (!start_note || !end_note) {
        return;
    }
    const SLine *line = static_cast<const SLine *>(spanner);
    const LineSegmentDataBase *front_seg = line->front_value_line_segment();
    const LineSegmentDataBase *back_seg = line->back_value_line_segment();
    if (!front_seg || !back_seg) {
        return;
    }
    const double start_x = front_seg->pos.x();
    const double end_x = back_seg->pos2().x() + back_seg->pos.x();
    // Here we don't pass y() because its value is unreliable during the first stages of layout.
    // The y() is irrelevant anyway for horizontal spacing.
    start_note->add_start_line_attach_point(PointF(start_x, 0.0), spanner, store);
    end_note->add_end_line_attach_point(PointF(end_x, 0.0), spanner, store);
}
