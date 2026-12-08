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
#include "paint.h"

#include <loia/algo.h>
#include <loia/fmt.h>
#include <loia/hash_map.h>
#include <loia/math.h>
#include <loia/types.h>

#include "dom/accidental.h"
#include "dom/chord.h"
#include "dom/chordrest.h"
#include "dom/engravingitem.h"
#include "dom/glissando.h"
#include "dom/guitarbend.h"
#include "dom/hammeronpulloff.h"
#include "dom/line.h"
#include "dom/lyrics.h"
#include "dom/measure.h"
#include "dom/note.h"
#include "dom/page.h"
#include "dom/rest.h"
#include "dom/score.h"
#include "dom/slurtie.h"
#include "dom/staff.h"
#include "dom/system.h"
#include "dom/tapping.h"
#include "dom/trill.h"
#include "dom/vibrato.h"
#include "draw/painter.h"
#include "log.h"
#include "tdraw.h"

using namespace muse::draw;
using namespace mu::engraving;
using namespace mu::engraving::rendering::score;

void Paint::paint_score(Painter *painter, Score *score, const ScoreRenderer::ScorePaintOptions &opt) {
    if (!painter || !score || painter->has_error()) {
        return;
    }

    const loia::Vec<Page *> &pages = score->pages();
    if (pages.empty()) {
        return;
    }

    //! NOTE This is DPI of paint device,  ex screen, image, printer and etc.
    //! Should be set, but if not set, we will use our default DPI.
    const int device_dpi = opt.device_dpi > 0 ? opt.device_dpi : mu::engraving::dpi;

    //! NOTE Depending on the view mode,
    //! if the view mode is PAGE, then this is one page size (ex A4),
    //! if someone a continuous mode, then this is the size of the entire score.
    SizeF page_size = page_size_inch(score);

    painter->set_antialiasing(true);
    painter->set_viewport(RectF(0.0, 0.0, loia::lrint(page_size.width() * device_dpi), loia::lrint(page_size.height() * device_dpi)));
    painter->set_window(RectF(0.0, 0.0, loia::lrint(page_size.width() * engraving::dpi), loia::lrint(page_size.height() * engraving::dpi)));
    if (painter->has_error()) {
        return;
    }

    int from_page = opt.from_page >= 0 ? opt.from_page : 0;
    int to_page = (opt.to_page >= 0 && opt.to_page < int(pages.size())) ? opt.to_page : (int(pages.size()) - 1);

    bool first_page = true;
    for (int pi = from_page; pi <= to_page; ++pi) {
        if (painter->has_error()) {
            break;
        }
        Page *page = pages[pi];

        PointF page_pos = page->pos();
        RectF page_rect = page->ldata()->bbox();
        RectF page_abs_rect = page_rect.translated(page_pos);

        if (!first_page && opt.on_new_page) {
            if (!opt.on_new_page()) {
                break;
            }
        }
        first_page = false;
        if (painter->has_error()) {
            break;
        }

        painter->begin_object(loia::format("page_{}", pi));

        if (painter->has_clipping()) {
            // Prevent elements from being drawn off the edge of the page (e.g. too many staves).
            painter->set_clip_rect(page_abs_rect);
        }

        if (opt.print_page_background) {
            painter->fill_rect(page_rect, Color::white);
        }

        bool disable_clipping = false;

        if (!painter->has_clipping()) {
            painter->set_clipping(true);
            painter->set_clip_rect(page_rect);
            disable_clipping = true;
        }

        loia::Vec<PaintSortEntry> entries = collect_paint_entries(page, page_rect);
        paint_items(*painter, entries);

        if (disable_clipping) {
            painter->set_clipping(false);
        }

        painter->end_object();
    }
}

SizeF Paint::page_size_inch(const Score *score) {
    if (!score) {
        return SizeF();
    }

    //! NOTE If now it is not PAGE view mode,
    //! then the page sizes will differ from the standard sizes (in PAGE view mode)
    if (score->npages() > 0) {
        const Page *page = score->pages().front();
        return SizeF(page->ldata()->bbox().width() / mu::engraving::dpi, page->ldata()->bbox().height() / mu::engraving::dpi);
    }

    return SizeF(score->style().style_d(Sid::PAGE_WIDTH), score->style().style_d(Sid::PAGE_HEIGHT));
}

namespace {
bool paint_entry_less(const PaintSortEntry &a, const PaintSortEntry &b) noexcept {
    if (a.z != b.z) return a.z < b.z;
    return a.track < b.track;
}

PointF jianpu_duration_line_page_pos(const ChordRest *cr, const ChordRest::JianpuDurationLineData &line) {
    const Measure *measure = cr->measure();
    const System *system = measure ? measure->system() : nullptr;
    const staff_idx_t staff_idx = track2staff(line.track);
    if (system && staff_idx != muse::nidx && system->staves().size() > staff_idx) {
        return PointF(cr->page_x() + line.pos.x(), line.pos.y() + system->staff_ypage(staff_idx));
    }
    return cr->layout_parent() ? cr->page_pos() + line.pos : line.pos;
}

void append_jianpu_duration_lines(const ChordRest *cr, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const auto &lines = cr->jianpu_duration_lines();
    if (lines.empty()) {
        return;
    }
    const int z = default_z(ElementType::JIANPU_DURATION_LINE);
    for (loia::u32 i = 0; i < static_cast<loia::u32>(lines.size()); ++i) {
        const ChordRest::JianpuDurationLineData &line = lines[i];
        if (!line.visible) {
            continue;
        }
        const PointF page_pos = jianpu_duration_line_page_pos(cr, line);
        if (!line.bbox.translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = cr,
            .kind = ElementType::JIANPU_DURATION_LINE,
            .sub_index = i,
            .z = z,
            .track = line.track,
            .page_pos = page_pos,
        });
    }
}

void append_ledger_lines(const Chord *chord, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const Staff *st = chord->staff();
    if (st && !st->show_ledger_lines(chord->tick())) {
        return;
    }
    const auto &lines = chord->ledger_lines();
    if (lines.empty()) {
        return;
    }
    const PointF chord_page_pos = chord->page_pos();
    const int z = default_z(ElementType::LEDGER_LINE);
    for (loia::u32 i = 0; i < static_cast<loia::u32>(lines.size()); ++i) {
        const Chord::LedgerLineData &ll = lines[i];
        if (!ll.visible) {
            continue;
        }
        const PointF page_pos = chord_page_pos + ll.pos;
        if (!ll.bbox.translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = chord,
            .kind = ElementType::LEDGER_LINE,
            .sub_index = i,
            .z = z,
            .track = ll.track,
            .page_pos = page_pos,
        });
    }
}

void append_note_dots(const EngravingItem *owner, const loia::Vec<NoteDotData> &dots, const RectF &rect,
                      loia::Vec<PaintSortEntry> &entries) {
    if (dots.empty()) {
        return;
    }
    const PointF owner_page_pos = owner->page_pos();
    for (loia::u32 i = 0; i < static_cast<loia::u32>(dots.size()); ++i) {
        const NoteDotData &dot = dots[i];
        if (!dot.visible) {
            continue;
        }
        const PointF page_pos = owner_page_pos + dot.effective_pos();
        if (!dot.bbox.translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = owner,
            .kind = ElementType::NOTEDOT,
            .sub_index = i,
            .z = dot.z,
            .track = dot.track,
            .page_pos = page_pos,
        });
    }
}

void append_tab_duration_symbol(const ChordRest *cr, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const ChordRest::TabDurationData *td = cr->tab_dur();
    if (!td || !td->visible) {
        return;
    }
    const PointF page_pos = cr->page_pos() + td->pos;
    if (!td->bbox.translated(page_pos).intersects(rect)) {
        return;
    }
    entries.push_back(PaintSortEntry{
        .item = cr,
        .kind = ElementType::TAB_DURATION_SYMBOL,
        .sub_index = 0,
        .z = default_z(ElementType::TAB_DURATION_SYMBOL),
        .track = muse::nidx,
        .page_pos = page_pos,
    });
}

void append_hook(const Chord *chord, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const Chord::HookData *hook = chord->hook();
    if (!hook || !hook->visible) {
        return;
    }
    const PointF page_pos = chord->page_pos() + hook->effective_pos();
    if (!hook->bbox.translated(page_pos).intersects(rect)) {
        return;
    }
    entries.push_back(PaintSortEntry{
        .item = chord,
        .kind = ElementType::HOOK,
        .sub_index = 0,
        .z = hook->z,
        .track = hook->track,
        .page_pos = page_pos,
    });
}

void append_stem(const Chord *chord, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const Chord::StemData *stem = chord->stem();
    if (!stem || !stem->visible) {
        return;
    }
    const PointF page_pos = chord->page_pos() + stem->effective_pos();
    if (!stem->bbox.translated(page_pos).intersects(rect)) {
        return;
    }
    entries.push_back(PaintSortEntry{
        .item = chord,
        .kind = ElementType::STEM,
        .sub_index = 0,
        .z = stem->z,
        .track = stem->track,
        .page_pos = page_pos,
    });
}

void append_stem_slash(const Chord *chord, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const Chord::StemSlashData *slash = chord->stem_slash();
    if (!slash || !slash->visible) {
        return;
    }
    const PointF page_pos = chord->page_pos() + slash->effective_pos();
    if (!slash->bbox.translated(page_pos).intersects(rect)) {
        return;
    }
    entries.push_back(PaintSortEntry{
        .item = chord,
        .kind = ElementType::STEM_SLASH,
        .sub_index = 0,
        .z = slash->z,
        .track = slash->track,
        .page_pos = page_pos,
    });
}

void append_chord_parentheses(const Chord *chord, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const auto &groups = chord->layout_parentheses();
    if (groups.empty()) {
        return;
    }
    const PointF chord_page_pos = chord->page_pos();
    for (loia::u32 g = 0; g < static_cast<loia::u32>(groups.size()); ++g) {
        for (loia::u32 side = 0; side < 2; ++side) {
            const ParenthesisData &paren = side == 0 ? groups[g].left : groups[g].right;
            if (!paren.visible) {
                continue;
            }
            const PointF page_pos = chord_page_pos + paren.effective_pos();
            if (!paren.bbox().translated(page_pos).intersects(rect)) {
                continue;
            }
            entries.push_back(PaintSortEntry{
                .item = chord,
                .kind = ElementType::PARENTHESIS,
                .sub_index = g * 2u + side,
                .z = paren.z,
                .track = paren.track,
                .page_pos = page_pos,
            });
        }
    }
}

void append_staff_lines(const Measure *m, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    if (!m->has_layout_data()) {
        return;
    }
    const auto &lines = m->ldata()->staff_lines;
    const loia::usize nstaves = loia::min(m->score()->nstaves(), lines.size());
    const int z = default_z(ElementType::STAFF_LINES);
    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        const Staff *staff = m->score()->staff(staff_idx);
        if (!staff || !staff->layout_show()) {
            continue;
        }
        if (!m->visible(staff_idx) && !m->is_cutaway_clef(staff_idx)) {
            continue;
        }
        const Measure::StaffLinesData &sl = lines[staff_idx];
        if (!sl.visible) {
            continue;
        }
        const PointF page_pos = m->staff_lines_page_pos(staff_idx);
        if (!sl.bbox.translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = m,
            .kind = ElementType::STAFF_LINES,
            .sub_index = static_cast<loia::u32>(staff_idx),
            .z = z,
            .track = sl.track,
            .page_pos = page_pos,
        });
    }
}

void append_brackets(const System *system, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const auto &brackets = system->brackets();
    if (brackets.empty()) {
        return;
    }
    const PointF system_page_pos = system->page_pos();
    for (loia::u32 i = 0; i < static_cast<loia::u32>(brackets.size()); ++i) {
        const System::BracketData &b = brackets[i];
        if (!b.visible) {
            continue;
        }
        const PointF page_pos = system_page_pos + b.pos;
        if (!b.bbox.translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = system,
            .kind = ElementType::BRACKET,
            .sub_index = i,
            .z = b.z,
            .track = b.track,
            .page_pos = page_pos,
        });
    }
}

void append_system_dividers(const System *system, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const PointF system_page_pos = system->page_pos();
    for (loia::u32 side = 0; side < 2; ++side) {
        const System::SystemDividerLayout *div = side == 0 ? system->system_divider_left() : system->system_divider_right();
        if (!div || !div->visible) {
            continue;
        }
        const PointF page_pos = system_page_pos + div->effective_pos();
        if (!div->bbox.translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = system,
            .kind = ElementType::SYSTEM_DIVIDER,
            .sub_index = side,
            .z = div->z,
            .track = div->track,
            .page_pos = page_pos,
        });
    }
}

void append_item_and_layout_artifacts(const EngravingItem *item, const RectF &rect, loia::Vec<PaintSortEntry> &entries,
                                      loia::HashSet<const EngravingItem *> &seen);

void append_spanner_segment_refs(const System *system, const RectF &rect, loia::Vec<PaintSortEntry> &entries,
                                 loia::HashSet<const EngravingItem *> &seen) {
    const Score *score = system->score();
    if (!score) {
        return;
    }
    const auto spanner_visible_on_system = [&](const Spanner *spanner, staff_idx_t staff_idx, bool sys_flag) {
        if (staff_idx == muse::nidx) {
            staff_idx = 0;
        }
        bool v = true;
        if (spanner->anchor() == Spanner::Anchor::SEGMENT || spanner->anchor() == Spanner::Anchor::CHORDREST) {
            const EngravingItem *se = spanner->start_element();
            const EngravingItem *ee = spanner->end_element();
            bool v1 = true;
            if (se && se->is_chord_rest()) {
                const ChordRest *cr = to_chord_rest(se);
                v1 = cr->measure()->visible(cr->staff_idx());
            }
            bool v2 = true;
            if (!v1 && ee && ee->is_chord_rest()) {
                const ChordRest *cr = to_chord_rest(ee);
                v2 = cr->measure()->visible(cr->staff_idx());
            }
            v = v1 || v2;
        }
        return (score->staff(staff_idx)->layout_show() && system->staff(staff_idx)->show() && v) || sys_flag;
    };

    for (const System::SpannerSegmentRef &ref : system->segment_refs()) {
        if (!ref.spanner) {
            continue;
        }
        if (ref.spanner->is_slur_tie()) {
            const SlurTie *slur_tie = to_slur_tie(ref.spanner);
            const SlurTieSegmentData *seg = slur_tie->slur_segment_at(ref.seg_idx);
            if (!seg || seg->system != system) {
                continue;
            }
            if (!spanner_visible_on_system(slur_tie, slur_tie->staff_idx(), slur_tie->system_flag())) {
                continue;
            }

            const PointF seg_page_pos = seg->page_pos();
            if (slur_tie->is_hammer_on_pull_off()) {
                for (loia::u32 text_idx = 0; text_idx < static_cast<loia::u32>(seg->hopo_texts.size()); ++text_idx) {
                    const HopoTextData &ht = seg->hopo_texts[text_idx];
                    if (!ht.text.visible) {
                        continue;
                    }
                    const PointF ht_page_pos = seg_page_pos + ht.text.effective_pos();
                    if (!ht.text.bbox.translated(ht_page_pos).intersects(rect)) {
                        continue;
                    }
                    entries.push_back(PaintSortEntry{
                        .item = slur_tie,
                        .kind = ElementType::HAMMER_ON_PULL_OFF_TEXT,
                        .sub_index = (ref.seg_idx << 16) | text_idx,
                        .z = ht.text.z,
                        .track = ht.text.track,
                        .page_pos = ht_page_pos,
                    });
                }
            }

            if (!seg->visible || seg->skip_draw || !(slur_tie->either_end_visible() || slur_tie->system_flag())) {
                continue;
            }
            if (!seg->bbox().translated(seg_page_pos).intersects(rect)) {
                continue;
            }
            entries.push_back(PaintSortEntry{
                .item = slur_tie,
                .kind = spanner_segment_type(slur_tie->type()),
                .sub_index = ref.seg_idx,
                .z = seg->z,
                .track = seg->track,
                .page_pos = seg_page_pos,
            });
            continue;
        }

        if (ref.seg_type == ElementType::GUITAR_BEND_HOLD_SEGMENT && ref.spanner->is_guitar_bend()) {
            const GuitarBend *bend = to_guitar_bend(ref.spanner);
            const GuitarBendHoldSegmentData *seg = bend->hold_segment_at(ref.seg_idx);
            if (!seg || seg->system != system) {
                continue;
            }
            staff_idx_t staff_idx = seg->staff_idx();
            if (staff_idx == muse::nidx) {
                staff_idx = 0;
            }
            if (!((score->staff(staff_idx)->layout_show() && system->staff(staff_idx)->show()) || seg->system_flag)) {
                continue;
            }
            if (!seg->visible || seg->skip_draw || !(bend->hold_either_end_visible() || seg->system_flag)) {
                continue;
            }
            const PointF seg_page_pos = seg->page_pos();
            if (!seg->bbox.translated(seg_page_pos).intersects(rect)) {
                continue;
            }
            entries.push_back(PaintSortEntry{
                .item = bend,
                .kind = ElementType::GUITAR_BEND_HOLD_SEGMENT,
                .sub_index = ref.seg_idx,
                .z = seg->z,
                .track = seg->track,
                .page_pos = seg_page_pos,
            });
            continue;
        }

        const SLine *line = static_cast<const SLine *>(ref.spanner);
        const LineSegmentDataBase *seg = line->value_line_segment_at(ref.seg_idx);
        if (!seg || seg->system != system) {
            continue;
        }
        if (!spanner_visible_on_system(line, seg->staff_idx(), seg->system_flag)) {
            continue;
        }

        const PointF seg_page_pos = seg->page_pos(line);
        if (line->is_guitar_bend()) {
            const GuitarBendSegmentData *bseg = static_cast<const GuitarBendSegmentData *>(seg);
            if (bseg->bend_text && bseg->bend_text->visible && !bseg->bend_text->blocks.empty()) {
                const ValueTextData &bt = *bseg->bend_text;
                const PointF bt_page_pos = seg_page_pos + bt.effective_pos();
                if (bt.bbox.translated(bt_page_pos).intersects(rect)) {
                    entries.push_back(PaintSortEntry{
                        .item = line,
                        .kind = ElementType::GUITAR_BEND_TEXT,
                        .sub_index = ref.seg_idx,
                        .z = bt.z,
                        .track = bt.track,
                        .page_pos = bt_page_pos,
                    });
                }
            }
        }

        if (seg->visible && !seg->skip_draw && (line->either_end_visible() || seg->system_flag) &&
            seg->bbox.translated(seg_page_pos).intersects(rect)) {
            entries.push_back(PaintSortEntry{
                .item = line,
                .kind = spanner_segment_type(line->type()),
                .sub_index = ref.seg_idx,
                .z = seg->z,
                .track = seg->track,
                .page_pos = seg_page_pos,
            });
        }

        if (line->is_trill() && seg->is_single_begin_type()) {
            const Trill *trill = to_trill(line);
            if (Accidental *a = trill->accidental(); a && seen.insert(a).second) {
                const PointF a_page_pos = seg_page_pos + a->pos();
                if (a->collect_for_drawing() && a->ldata()->bbox().translated(a_page_pos).intersects(rect) && a->display_visible() &&
                    !a->ldata()->is_skip_draw()) {
                    entries.push_back(PaintSortEntry{
                        .item = a,
                        .kind = a->type(),
                        .sub_index = 0,
                        .z = a->z(),
                        .track = a->track(),
                        .page_pos = a_page_pos,
                    });
                }
            }
            if (Chord *cue = trill->cue_note_chord()) {
                cue->scan_elements([&](EngravingItem *child) {
                    if (seen.insert(child).second) {
                        append_item_and_layout_artifacts(child, rect, entries, seen);
                    }
                });
            }
        }
    }
}

void append_tapping_half_slurs(const Tapping *tapping, const RectF &rect, loia::Vec<PaintSortEntry> &entries) {
    const Chord *chord = tapping->parent() && tapping->parent()->is_chord() ? to_chord(tapping->parent()) : nullptr;
    if (chord && !chord->visible()) {
        return;
    }
    const Measure *measure = tapping->find_measure();
    const System *system = measure ? measure->system() : nullptr;
    if (!system) {
        return;
    }
    for (loia::u32 side = 0; side < 2; ++side) {
        const TappingHalfSlurData *hs = side == 0 ? tapping->half_slur_above() : tapping->half_slur_below();
        if (!hs || !hs->seg.visible || hs->seg.skip_draw) {
            continue;
        }
        PointF page_pos = hs->seg.effective_pos();
        page_pos.rx() += system->page_x();
        const staff_idx_t idx = hs->seg.v_staff_idx();
        if (idx != muse::nidx && idx < system->staves().size()) {
            page_pos.ry() += system->staff_ypage(idx);
        }
        if (!hs->seg.bbox().translated(page_pos).intersects(rect)) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = tapping,
            .kind = ElementType::TAPPING_HALF_SLUR_SEGMENT,
            .sub_index = side,
            .z = hs->seg.z,
            .track = hs->seg.track,
            .page_pos = page_pos,
        });
    }
}

void append_item_and_layout_artifacts(const EngravingItem *item, const RectF &rect, loia::Vec<PaintSortEntry> &entries,
                                      loia::HashSet<const EngravingItem *> &seen) {
    // Chord::scan_elements_impl omits the Chord itself, so emit its layout artifacts on first note visit
    // in legacy scan order: hook -> stem -> stem_slash -> ledger_lines -> notes.
    if (item->type() == ElementType::NOTE) {
        if (const Chord *chord = to_note(item)->chord(); chord && seen.insert(chord).second) {
            append_hook(chord, rect, entries);
            append_stem(chord, rect, entries);
            append_stem_slash(chord, rect, entries);
            append_ledger_lines(chord, rect, entries);
            append_jianpu_duration_lines(chord, rect, entries);
            append_tab_duration_symbol(chord, rect, entries);
            append_chord_parentheses(chord, rect, entries);
        }
    }

    if (item->collect_for_drawing() && item->page_bounding_rect().intersects(rect) && item->display_visible() &&
        !item->ldata()->is_skip_draw()) {
        entries.push_back(PaintSortEntry{
            .item = item,
            .kind = item->type(),
            .sub_index = 0,
            .z = item->z(),
            .track = item->track(),
            .page_pos = item->page_pos(),
        });
    }

    switch (item->type()) {
        case ElementType::NOTE: {
            const Note *note = to_note(item);
            if (!note->dots_hidden()) {
                const Staff *st = note->staff();
                const Fraction tick = note->chord()->tick();
                if (!st || !st->is_tab_staff(tick) || st->staff_type(tick)->stem_through()) {
                    append_note_dots(note, note->dots(), rect, entries);
                }
            }
            const auto &dots = note->jianpu_octave_dots();
            if (!dots.empty()) {
                const PointF note_page_pos = note->page_pos();
                const int z = default_z(ElementType::JIANPU_OCTAVE_DOT);
                for (loia::u32 i = 0; i < static_cast<loia::u32>(dots.size()); ++i) {
                    const Note::JianpuOctaveDotData &dot = dots[i];
                    if (!dot.visible) {
                        continue;
                    }
                    const PointF page_pos = note_page_pos + dot.pos;
                    if (!dot.bbox.translated(page_pos).intersects(rect)) {
                        continue;
                    }
                    entries.push_back(PaintSortEntry{
                        .item = note,
                        .kind = ElementType::JIANPU_OCTAVE_DOT,
                        .sub_index = i,
                        .z = z,
                        .track = dot.track,
                        .page_pos = page_pos,
                    });
                }
            }
            break;
        }
        case ElementType::CHORD: {
            const Chord *chord = to_chord(item);
            append_hook(chord, rect, entries);
            append_stem(chord, rect, entries);
            append_stem_slash(chord, rect, entries);
            append_ledger_lines(chord, rect, entries);
            append_jianpu_duration_lines(chord, rect, entries);
            append_tab_duration_symbol(chord, rect, entries);
            append_chord_parentheses(chord, rect, entries);
            break;
        }
        case ElementType::REST:
        case ElementType::MMREST:
        case ElementType::MEASURE_REPEAT: {
            const Rest *rest = to_rest(item);
            if (!rest->is_gap()) {
                const Staff *st = rest->staff();
                const Fraction tick = rest->tick();
                if (!st || !st->is_tab_staff(tick) || st->staff_type(tick)->show_rests()) {
                    append_note_dots(rest, rest->dot_list(), rect, entries);
                }
            }
            append_jianpu_duration_lines(rest, rect, entries);
            append_tab_duration_symbol(rest, rect, entries);
            break;
        }
        case ElementType::TAPPING: {
            append_tapping_half_slurs(to_tapping(item), rect, entries);
            break;
        }
        default: break;
    }
}
} // namespace

loia::Vec<PaintSortEntry> Paint::collect_paint_entries(Page *page, const RectF &rect) {
    loia::Vec<PaintSortEntry> entries;
    if (!page) {
        return entries;
    }
    loia::HashSet<const EngravingItem *> seen;
    for (System *s : page->systems()) {
        for (MeasureBase *mb : s->measures()) {
            if (mb->is_measure()) {
                append_staff_lines(to_measure(mb), rect, entries);
            }
        }
        if (!s->vbox()) {
            append_brackets(s, rect, entries);
            append_system_dividers(s, rect, entries);
            append_spanner_segment_refs(s, rect, entries, seen);
        }
    }
    page->scan_elements([&](EngravingItem *item) {
        if (!seen.insert(item).second) {
            return;
        }
        append_item_and_layout_artifacts(item, rect, entries, seen);
    });
    return entries;
}

void Paint::paint_items(Painter &painter, loia::Vec<PaintSortEntry> &entries) {
    // Preserve deterministic DOM scan order when (z, track) tie.
    loia::stable_sort(entries.begin(), entries.end(), paint_entry_less);

    for (const PaintSortEntry &entry : entries) {
        if (painter.has_error()) [[unlikely]] {
            break;
        }
        painter.translate(entry.page_pos);
        if (entry.kind == entry.item->type()) {
            TDraw::draw_item(entry.item, &painter);
        } else {
            TDraw::draw_layout_artifact(entry.kind, entry.item, entry.sub_index, &painter);
        }
        painter.translate(-entry.page_pos);
    }
}

void Paint::paint_items(Painter &painter, const loia::Vec<EngravingItem *> &items) {
    loia::Vec<PaintSortEntry> entries;
    entries.reserve(items.size());

    for (const EngravingItem *item : items) {
        if (!item->display_visible()) {
            continue;
        }
        if (item->ldata()->is_skip_draw()) {
            continue;
        }
        entries.push_back(PaintSortEntry{
            .item = item,
            .kind = item->type(),
            .sub_index = 0,
            .z = item->z(),
            .track = item->track(),
            .page_pos = item->page_pos(),
        });
    }

    paint_items(painter, entries);
}
