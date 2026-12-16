module;
#include "engrave/base/macros/global.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :system;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited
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

double SystemHeaderLayout::layout_brackets(System *system, LayoutContext &ctx) {
    loia::usize nstaves = system->staves().size();
    loia::usize columns = system->get_brackets_columns_count();

    loia::Vec<double> bracket_width = loia::Vec<double>::filled(columns, 0.0);

    loia::Vec<System::BracketData> bl;
    bl.swap(system->brackets());

    for (loia::usize staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        for (loia::usize i = 0; i < columns; ++i) {
            for (const BracketItem *bi : ctx.dom().brackets(staff_idx)) {
                if (bi->column() != i || bi->bracket_type() == BracketType::NO_BRACKET) {
                    continue;
                }
                System::BracketData *b = create_bracket(system, ctx, bi, i, static_cast<int>(staff_idx), bl, system->first_measure());
                if (b != nullptr) {
                    b->bracket_height = 3.5 * b->spatium(system->score()) * 2; // dummy
                    b->has_bracket_height = true;
                    TLayout::layout_bracket(system, *b, ctx.conf());
                    if (bi->bracket_type() != BracketType::GROUP) { // Because Group brackets always stay outside
                        bracket_width[i] = loia::max(bracket_width[i], b->bracket_width);
                    }
                }
            }
        }
    }

    double total_bracket_width = 0.0;

    if (!system->brackets().empty()) {
        for (double w : bracket_width) {
            total_bracket_width += w;
        }
    }

    return total_bracket_width;
}

System::BracketData *SystemHeaderLayout::create_bracket(System *system, LayoutContext &ctx, const BracketItem *bi, loia::usize column,
                                                        staff_idx_t staff_idx, loia::Vec<System::BracketData> &bl, const Measure *measure) {
    if (!measure) {
        return nullptr;
    }

    loia::usize nstaves = system->staves().size();
    staff_idx_t first_staff = staff_idx;
    staff_idx_t last_staff = staff_idx + bi->bracket_span() - 1;
    if (last_staff >= nstaves) {
        last_staff = nstaves - 1;
    }

    for (; first_staff <= last_staff; ++first_staff) {
        if (system->staff(first_staff)->show()) {
            break;
        }
    }
    for (; last_staff >= first_staff; --last_staff) {
        if (system->staff(last_staff)->show()) {
            break;
        }
    }
    loia::usize span = last_staff - first_staff + 1;
    //
    // do not show bracket if it only spans one
    // system due to some invisible staves
    //
    if (span > 1 || (bi->bracket_span() == span) ||
        (span == 1 && ctx.conf().style_b(Sid::ALWAYS_SHOW_BRACKETS_WHEN_EMPTY_STAVES_ARE_HIDDEN) &&
         bi->bracket_type() != BracketType::SQUARE) ||
        (span == 1 && ctx.conf().style_b(Sid::ALWAYS_SHOW_SQUARE_BRACKETS_WHEN_EMPTY_STAVES_ARE_HIDDEN) &&
         bi->bracket_type() == BracketType::SQUARE)) {
        //
        // this bracket is visible
        //
        System::BracketData b;
        bool reused = false;
        track_idx_t track = staff_idx * ::engrave::score::voices;
        for (loia::usize k = 0; k < bl.size(); ++k) {
            if (bl[k].track == track && bl[k].column() == column && bl[k].bracket_type() == bi->bracket_type() &&
                bl[k].measure == measure) {
                b = loia::move(bl[k]);
                bl.erase(bl.begin() + static_cast<loia::isize>(k));
                reused = true;
                break;
            }
        }
        if (!reused) {
            b.bi = bi;
            b.track = track;
            b.measure = measure;
        }

        b.set_staff_span(system, system->style(), first_staff, last_staff);

        InstrumentLabelVisibility visibility =
            resolve_instrument_label_visibility(ctx.dom().staff(first_staff), measure->tick(), ctx, ctx.state().first_system());
        b.label_type = resolve_instrument_name_type(visibility);

        system->brackets().push_back(loia::move(b));
        return &system->brackets().back();
    }

    return nullptr;
}

void SystemHeaderLayout::add_brackets(System *system, const Measure *measure, LayoutContext &ctx) {
    if (system->staves().empty()) { // ignore vbox
        return;
    }

    loia::usize nstaves = system->staves().size();

    //---------------------------------------------------
    //  find x position of staves
    //    create brackets
    //---------------------------------------------------

    loia::usize columns = system->get_brackets_columns_count();

    loia::Vec<System::BracketData> bl;
    bl.swap(system->brackets());

    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        for (loia::usize i = 0; i < columns; ++i) {
            for (const BracketItem *bi : ctx.dom().brackets(staff_idx)) {
                if (bi->column() != i || bi->bracket_type() == BracketType::NO_BRACKET) {
                    continue;
                }
                create_bracket(system, ctx, bi, i, staff_idx, bl, measure);
            }
        }
        if (!system->staff(staff_idx)->show()) {
            continue;
        }
    }

    //---------------------------------------------------
    //  layout brackets
    //---------------------------------------------------
    layout_brackets_vertical(system, ctx);

    set_brackets_x_position(system, measure->x());

    for (System::BracketData &b : bl) {
        system->brackets().push_back(loia::move(b));
    }
}

double SystemHeaderLayout::total_bracket_offset(LayoutContext &ctx) {
    if (ctx.state().total_brackets_width() >= 0) {
        return ctx.state().total_brackets_width();
    }

    loia::usize columns = 0;
    for (const Staff *staff : ctx.dom().staves()) {
        for (const BracketItem *bi : ctx.dom().brackets(staff->idx())) {
            columns = loia::max(columns, bi->column() + 1);
        }
    }

    loia::usize nstaves = ctx.dom().nstaves();
    loia::Vec<double> bracket_width = loia::Vec<double>::filled(nstaves, 0.0);
    for (staff_idx_t staff_idx = 0; staff_idx < nstaves; ++staff_idx) {
        for (const BracketItem *bi : ctx.dom().brackets(staff_idx)) {
            if (bi->bracket_type() == BracketType::NO_BRACKET || !bi->visible() || bi->bracket_type() == BracketType::GROUP) {
                continue;
            }

            //! This logic is partially copied from System::createBracket.
            //! Of course, we don't need to worry about invisible staves,
            //! but we do need to worry about brackets that span past the
            //! last staff.
            staff_idx_t first_staff = staff_idx;
            staff_idx_t last_staff = staff_idx + bi->bracket_span() - 1;
            if (last_staff >= nstaves) {
                last_staff = nstaves - 1;
            }

            for (; first_staff <= last_staff; ++first_staff) {
                if (ctx.dom().staff(first_staff)->layout_show()) {
                    break;
                }
            }
            for (; last_staff >= first_staff; --last_staff) {
                if (ctx.dom().staff(last_staff)->layout_show()) {
                    break;
                }
            }

            loia::usize span = last_staff - first_staff + 1;
            if (span > 1 || (bi->bracket_span() == span) ||
                (span == 1 && ctx.conf().style_b(Sid::ALWAYS_SHOW_BRACKETS_WHEN_EMPTY_STAVES_ARE_HIDDEN))) {
                const Score *score = ctx.dom().score();
                System::BracketData dummy_br;
                dummy_br.bi = bi;
                dummy_br.set_staff_span(nullptr, score->style(), first_staff, last_staff);
                dummy_br.bracket_height = 3.5 * dummy_br.spatium(score) * 2; // default
                dummy_br.has_bracket_height = true;
                TLayout::layout_bracket(nullptr, score, dummy_br, ctx.conf());
                for (staff_idx_t stf_idx = first_staff; stf_idx <= last_staff; ++stf_idx) {
                    bracket_width[stf_idx] += dummy_br.bracket_width;
                }
            }
        }
    }

    double total_brackets_width = 0.0;
    for (double w : bracket_width) {
        total_brackets_width = loia::max(total_brackets_width, w);
    }
    ctx.mut_state().set_total_brackets_width(total_brackets_width);

    return total_brackets_width;
}

void SystemHeaderLayout::set_brackets_x_position(System *system, double x_position) {
    loia::Vec<System::BracketData> &brackets = system->brackets();
    for (System::BracketData &b1 : brackets) {
        BracketType bracket_type = b1.bracket_type();
        // For brackets that are drawn, we must correct for half line width
        double line_width_correction = 0.0;
        if (bracket_type == BracketType::NORMAL || bracket_type == BracketType::LINE) {
            line_width_correction = system->style().style_absolute(Sid::BRACKET_WIDTH) / 2;
        }
        // Compute offset cause by other stacked brackets
        double x_offset = 0;
        for (const System::BracketData &b2 : brackets) {
            if (!b2.bi->visible() || b2.bracket_type() == BracketType::GROUP) {
                continue;
            }
            if (b1.column() > b2.column() && b1.intersects(b2)) {
                x_offset += b2.bracket_width;
            }
        }
        // Set position
        double x = x_position - x_offset - b1.bracket_width + line_width_correction;
        b1.pos.rx() = x;
        b1.sync_text_pos();
    }
}

void SystemHeaderLayout::layout_brackets_vertical(System *system, LayoutContext &ctx) {
    for (System::BracketData &b : system->brackets()) {
        const int max_staff_idx = static_cast<int>(system->staves().size()) - 1;
        int staff_idx1 = static_cast<int>(b.first_staff);
        int staff_idx2 = loia::min(static_cast<int>(b.last_staff), max_staff_idx);
        if (staff_idx1 < 0 || staff_idx1 > staff_idx2) {
            continue;
        }
        double sy = 0; // assume bracket not visible
        double ey = 0;
        // if start staff not visible, try next staff
        while (staff_idx1 <= staff_idx2 && !system->staves()[staff_idx1]->show()) {
            ++staff_idx1;
        }
        // if end staff not visible, try prev staff
        while (staff_idx1 <= staff_idx2 && !system->staves()[staff_idx2]->show()) {
            --staff_idx2;
        }
        // if the score doesn't have "alwaysShowBracketsWhenEmptyStavesAreHidden" as true,
        // the bracket will be shown IF:
        // it spans at least 2 visible staves (staffIdx1 < staffIdx2) OR
        // it spans just one visible staff (staffIdx1 == staffIdx2) but it is required to do so
        // (the second case happens at least when the bracket is initially dropped)
        bool not_hidden = ctx.conf().style_b(Sid::ALWAYS_SHOW_BRACKETS_WHEN_EMPTY_STAVES_ARE_HIDDEN) ?
                              (staff_idx1 <= staff_idx2) :
                              (staff_idx1 < staff_idx2) || (b.span() == 1 && staff_idx1 == staff_idx2);
        if (not_hidden) { // set vert. pos. and height to visible spanned staves
            sy = system->staves()[staff_idx1]->bbox().top();
            ey = system->staves()[staff_idx2]->bbox().bottom();
        }

        b.pos.ry() = sy;
        b.bracket_height = ey - sy;
        b.has_bracket_height = true;
        TLayout::layout_bracket(system, b, ctx.conf());
    }
}

bool SystemHeaderLayout::stack_labels_vertically(const System *system) {
    const MStyle &style = system->style();
    // Ignore long/short overrides
    bool long_name = system->ldata()->use_long_names();
    InstrumentNamesAlign align =
        style.style_v(long_name ? Sid::INSTRUMENT_NAMES_ALIGN_LONG : Sid::INSTRUMENT_NAMES_ALIGN_SHORT).value<InstrumentNamesAlign>();
    return align == InstrumentNamesAlign::CENTER_CENTER ||
           (align == InstrumentNamesAlign::RIGHT_RIGHT && style.style_b(Sid::INSTRUMENT_NAMES_STACK_VERTICALLY));
}

void SystemHeaderLayout::compute_instrument_name_offset(System *system, LayoutContext &ctx) {
    // Get standard instrument name distance
    double instrument_name_offset = ctx.conf().style_absolute(Sid::INSTRUMENT_NAME_OFFSET);
    // Now scale it depending on the text size (which also may not follow staff scaling)
    double text_size_scaling = 1.0;
    double actual_size = 0.0;
    double default_size = 0.0;
    bool follow_staff_size = true;
    if (ctx.state().start_with_long_names()) {
        actual_size = ctx.conf().style_d(Sid::LONG_INSTRUMENT_FONT_SIZE);
        default_size = DefaultStyle::default_style().value(Sid::LONG_INSTRUMENT_FONT_SIZE).to_double();
        follow_staff_size = ctx.conf().style_b(Sid::LONG_INSTRUMENT_FONT_SPATIUM_DEPENDENT);
    } else {
        actual_size = ctx.conf().style_d(Sid::SHORT_INSTRUMENT_FONT_SIZE);
        default_size = DefaultStyle::default_style().value(Sid::SHORT_INSTRUMENT_FONT_SIZE).to_double();
        follow_staff_size = ctx.conf().style_b(Sid::SHORT_INSTRUMENT_FONT_SPATIUM_DEPENDENT);
    }
    text_size_scaling = actual_size / default_size;
    if (!follow_staff_size) {
        text_size_scaling *= DefaultStyle::default_style().value(Sid::SPATIUM).to_double() / ctx.conf().style_d(Sid::SPATIUM);
    }
    text_size_scaling = loia::max(text_size_scaling, 1.0);
    instrument_name_offset *= text_size_scaling;

    ctx.mut_ldata(system)->set_instrument_name_offset(instrument_name_offset);
}

void SystemHeaderLayout::compute_group_brackets_widths(System *system, LayoutContext &ctx) {
    System::LayoutData *ldata = ctx.mut_ldata(system);
    ldata->clear_group_brackets_width();

    loia::Vec<const System::BracketData *> group_brackets;
    for (const System::BracketData &bracket : system->brackets()) {
        if (bracket.bracket_type() == BracketType::GROUP) {
            group_brackets.push_back(&bracket);
        }
    }

    if (group_brackets.empty()) {
        return;
    }

    loia::sort(group_brackets.begin(), group_brackets.end(),
               [](const System::BracketData *b1, const System::BracketData *b2) noexcept { return b1->column() < b2->column(); });

    bool hang_into_margin = ctx.conf().style_b(Sid::GROUP_BRACKET_HANG_TEXT_INTO_MARGIN) &&
                            ctx.conf().style_v(Sid::GROUP_BRACKET_TEXT_ORIENTATION).value<Orientation>() == Orientation::VERTICAL;
    double bracket_dist_to_names = ctx.conf().style_absolute(Sid::GROUP_BRACKET_DISTANCE_TO_NAMES);

    for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
        const System::BracketData *first_bracket_on_this_staff = nullptr;
        for (const System::BracketData *b : group_brackets) {
            if (b->contains(staff_idx)) {
                first_bracket_on_this_staff = b;
                break;
            }
        }

        if (!first_bracket_on_this_staff) {
            continue;
        }

        loia::Vec<const System::BracketData *> stack;
        double bracket_width = 0.0;
        compute_stacked_brackets_width(system, first_bracket_on_this_staff, group_brackets, bracket_width, stack);
        if (hang_into_margin) {
            bracket_width += stack.back()->bbox.left();
        }

        ldata->set_group_brackets_width_at_staff_idx(staff_idx, bracket_width + bracket_dist_to_names);
    }

    if (!ctx.conf().style_b(Sid::INSTRUMENT_NAMES_ALIGN_INCLUDE_GROUP_BRACKETS)) {
        double max_group_bracket_width = 0.0;
        for (const auto &pair : ldata->group_brackets_width()) {
            max_group_bracket_width = loia::max(max_group_bracket_width, pair.second);
        }
        for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
            ldata->set_group_brackets_width_at_staff_idx(staff_idx, max_group_bracket_width);
        }
    }
}

void SystemHeaderLayout::compute_stacked_brackets_width(const System *system, const System::BracketData *first,
                                                        const loia::Vec<const System::BracketData *> &all_group_brackets_ordered_by_column,
                                                        double &width, loia::Vec<const System::BracketData *> &stack) {
    stack.push_back(first);

    width += first->bbox.width();
    double bracket_dist = system->style().style_absolute(Sid::GROUP_BRACKET_DISTANCE_TO_GROUP_BRACKET);

    for (const System::BracketData *b2 : all_group_brackets_ordered_by_column) {
        if (engrave::base::contains(stack, b2)) {
            continue;
        }
        if (b2->column() > first->column() && b2->intersects(*first)) {
            stack.push_back(b2);
            compute_stacked_brackets_width(system, b2, all_group_brackets_ordered_by_column, width, stack);
            width += bracket_dist;
        }
    }
}

double SystemHeaderLayout::name_width_including_group_brackets(const InstrumentName *name, const System *system) {
    const System::LayoutData *ldata = system->ldata();
    double group_brackets_width = ldata->group_brackets_width_at_staff_idx(name->effective_staff_idx());
    double result = name->width();
    if (!engrave::base::real_is_null(group_brackets_width)) {
        result += group_brackets_width;
    }
    return result;
}

void SystemHeaderLayout::compute_instrument_names_width(System *system, LayoutContext &ctx) {
    compute_group_brackets_widths(system, ctx);

    System::LayoutData *ldata = ctx.mut_ldata(system);
    ldata->set_first_column_width(0.0);
    ldata->set_second_column_width(0.0);
    ldata->set_total_names_width(0.0);

    loia::HashSet<const Part *> parts_with_individual_staff_names;
    loia::HashSet<const Part *> parts_with_group_names;

    loia::Vec<InstrumentName *> group_names;
    loia::Vec<InstrumentName *> instrument_names;
    loia::Vec<InstrumentName *> shared_stave_names;

    for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
        const SysStaff *sys_staff = system->staff(staff_idx);
        const Staff *staff = ctx.dom().staff(staff_idx);

        if (InstrumentName *group_name = sys_staff->name(InstrumentNameRole::GROUP)) {
            if (group_name->instrument_name_type() == InstrumentNameType::LONG &&
                group_name->effective_staff_idx() == engrave::base::nidx) {
                // NOTE: We can only do this for long-name systems because they don't need to have
                // the left barline aligned with the other systems across the page.
                ctx.mut_ldata(group_name)->set_is_skip_draw(true);
                continue;
            }
            ctx.mut_ldata(group_name)->set_is_skip_draw(false);

            group_names.push_back(group_name);
            ctx.mut_ldata(group_name)->set_column(1);
            for (staff_idx_t group_idx = group_name->staff_idx(); group_idx < group_name->ldata()->end_idx_of_group(); ++group_idx) {
                parts_with_group_names.insert(ctx.dom().staff(group_idx)->part());
            }
            ldata->set_second_column_width(
                loia::max(ldata->second_column_width(), name_width_including_group_brackets(group_name, system)));
            ldata->set_total_names_width(loia::max(ldata->total_names_width(), name_width_including_group_brackets(group_name, system)));
        }

        if (!staff->layout_show()) {
            // We know that the staff is hidden in the entire score so safe to skip
            continue;
        }

        if (InstrumentName *name = sys_staff->name(InstrumentNameRole::STAFF)) {
            if (name->instrument_name_type() == InstrumentNameType::LONG && !sys_staff->show()) {
                // NOTE: We can only do this for long-name systems because they don't need to have
                // the left barline aligned with the other systems across the page.
                ctx.mut_ldata(name)->set_is_skip_draw(true);
                continue;
            }
            ctx.mut_ldata(name)->set_is_skip_draw(false);

            ctx.mut_ldata(name)->set_column(0);
            parts_with_individual_staff_names.insert(ctx.dom().staff(staff_idx)->part());
            ldata->set_first_column_width(loia::max(ldata->first_column_width(), name->width()));
            ldata->set_total_names_width(loia::max(ldata->total_names_width(), name_width_including_group_brackets(name, system)));
        }
    }

    for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
        const SysStaff *sys_staff = system->staff(staff_idx);
        const Staff *staff = ctx.dom().staff(staff_idx);
        const Part *part = staff->part();

        if (!part->layout_show() || part->layout_visible_staves_count() == 0) {
            // We know that the part is hidden in the entire score so safe to skip
            continue;
        }

        InstrumentName *instr_name = sys_staff->name(InstrumentNameRole::PART);
        if (!instr_name) {
            instr_name = sys_staff->name(InstrumentNameRole::SHARED_STAFF);
        }
        if (!instr_name) {
            continue;
        }

        if (instr_name->instrument_name_type() == InstrumentNameType::LONG && instr_name->effective_staff_idx() == engrave::base::nidx) {
            // NOTE: We can only do this for long-name systems because they don't need to have
            // the left barline aligned with the other systems across the page.
            ctx.mut_ldata(instr_name)->set_is_skip_draw(true);
            continue;
        }
        ctx.mut_ldata(instr_name)->set_is_skip_draw(false);

        if (instr_name->instrument_name_role() == InstrumentNameRole::PART) {
            instrument_names.push_back(instr_name);
        } else {
            shared_stave_names.push_back(instr_name);
        }

        ldata->set_total_names_width(loia::max(ldata->total_names_width(), name_width_including_group_brackets(instr_name, system)));

        if (parts_with_group_names.count(part)) {
            ctx.mut_ldata(instr_name)->set_column(0);
            ldata->set_first_column_width(loia::max(ldata->first_column_width(), instr_name->width()));
        } else {
            ctx.mut_ldata(instr_name)->set_column(1);
            ldata->set_second_column_width(
                loia::max(ldata->second_column_width(), name_width_including_group_brackets(instr_name, system)));
        }
    }

    auto sum_width = [&](InstrumentName *outer_name, InstrumentName *inner_name) {
        AlignH staff_name_align = inner_name->position();
        if (staff_name_align == AlignH::LEFT || staff_name_align == AlignH::JUSTIFY) {
            return ldata->first_column_width() + name_width_including_group_brackets(outer_name, system) + ldata->instrument_name_offset();
        } else if (staff_name_align == AlignH::HCENTER) {
            double sum_width =
                inner_name->width() + name_width_including_group_brackets(outer_name, system) + ldata->instrument_name_offset();
            double move = 0.5 * (ldata->first_column_width() - inner_name->width());
            return sum_width + move;
        } else {
            return inner_name->width() + ldata->instrument_name_offset() + name_width_including_group_brackets(outer_name, system);
        }
    };

    for (InstrumentName *shared_staff_name : shared_stave_names) {
        if (shared_staff_name->ldata()->column() == 0) {
            continue;
        }
        const Part *part = ctx.dom().staff(shared_staff_name->staff_idx())->part();
        for (staff_idx_t idx : part->stave_idx_list()) {
            if (InstrumentName *n = system->staff(idx)->name(InstrumentNameRole::STAFF); n && !n->ldata()->is_skip_draw()) {
                ldata->set_total_names_width(loia::max(ldata->total_names_width(), sum_width(shared_staff_name, n)));
            }
        }
    }

    if (stack_labels_vertically(system)) {
        return;
    }

    for (InstrumentName *group_name : group_names) {
        staff_idx_t start_staff = group_name->staff_idx();
        staff_idx_t end_staff = group_name->ldata()->end_idx_of_group();
        if (group_name->instrument_name_type() == InstrumentNameType::LONG &&
            system->visible_parts_of_group(start_staff, end_staff).size() % 2 == 0) {
            continue;
        }
        for (staff_idx_t idx = start_staff; idx < end_staff; ++idx) {
            if (InstrumentName *n = system->staff(idx)->name(InstrumentNameRole::STAFF); n && !n->ldata()->is_skip_draw()) {
                ldata->set_total_names_width(loia::max(ldata->total_names_width(), sum_width(group_name, n)));
            }
            if (InstrumentName *n = system->staff(idx)->name(InstrumentNameRole::PART); n && !n->ldata()->is_skip_draw()) {
                ldata->set_total_names_width(loia::max(ldata->total_names_width(), sum_width(group_name, n)));
            }
        }
    }

    for (InstrumentName *instr_name : instrument_names) {
        if (instr_name->ldata()->column() == 0) {
            continue;
        }
        const Part *part = ctx.dom().staff(instr_name->staff_idx())->part();
        if (instr_name->instrument_name_type() == InstrumentNameType::LONG && system->visible_staves_of_part(part).size() % 2 == 0) {
            continue;
        }
        for (staff_idx_t idx : part->stave_idx_list()) {
            if (InstrumentName *n = system->staff(idx)->name(InstrumentNameRole::STAFF); n && !n->ldata()->is_skip_draw()) {
                ldata->set_total_names_width(loia::max(ldata->total_names_width(), sum_width(instr_name, n)));
            }
        }
    }
}

void SystemHeaderLayout::set_instrument_names_vertical_pos(System *system, LayoutContext &ctx) {
    loia::HashSet<const Part *> parts_with_individual_staff_names;

    for (staff_idx_t staff_idx = 0; staff_idx < ctx.dom().nstaves(); ++staff_idx) {
        SysStaff *s = system->staff(staff_idx);
        for (InstrumentNameRole role : loia::Array{InstrumentNameRole::STAFF, InstrumentNameRole::SHARED_STAFF}) {
            if (InstrumentName *individual_name = s->name(role)) {
                const RectF &staff_b_box = s->bbox();
                const RectF &name_b_box = individual_name->ldata()->bbox();
                ctx.mut_ldata(individual_name)
                    ->set_pos_y(0.5 * (staff_b_box.top() + staff_b_box.bottom() - name_b_box.bottom() - name_b_box.top()));
                parts_with_individual_staff_names.insert(ctx.dom().staff(staff_idx)->part());
            }
        }
    }

    bool stack_vertically = stack_labels_vertically(system);

    staff_idx_t staff_idx = 0;
    for (const Part *p : ctx.dom().parts()) {
        loia::usize nstaves = p->nstaves();

        SysStaff *s = system->staff(staff_idx);

        InstrumentName *t = s->name(InstrumentNameRole::PART);
        if (!t || t->effective_staff_idx() == engrave::base::nidx) {
            staff_idx += nstaves;
            continue;
        }

        const RectF &bbox = t->ldata()->bbox();
        double y_center = 0.5 * (bbox.bottom() + bbox.top());

        loia::Vec<staff_idx_t> visible_staves_of_part = system->visible_staves_of_part(p);
        loia::usize visible_staves_count = visible_staves_of_part.size();
        DO_ASSERT(visible_staves_count > 0);

        double y1 = 0;
        double y2 = 0;

        if (!engrave::base::contains(parts_with_individual_staff_names, p)) {
            SysStaff *top_st = system->staff(visible_staves_of_part.front());
            SysStaff *bottom_st = system->staff(visible_staves_of_part.back());
            y1 = top_st->bbox().top();
            y2 = bottom_st->bbox().bottom();
            ctx.mut_ldata(t)->set_pos_y(0.5 * (y1 + y2) - y_center);

            staff_idx += nstaves;
            continue;
        }

        if (visible_staves_count % 2 == 0) {
            SysStaff *staff_above_mid = system->staff(visible_staves_of_part[visible_staves_count / 2 - 1]);
            SysStaff *staff_below_mid = system->staff(visible_staves_of_part[visible_staves_count / 2]);
            y1 = staff_above_mid->bbox().top();
            y2 = staff_below_mid->bbox().bottom();
            ctx.mut_ldata(t)->set_pos_y(0.5 * (y1 + y2) - y_center);

            staff_idx += nstaves;
            continue;
        }

        SysStaff *mid_staff = system->staff(visible_staves_of_part[visible_staves_count / 2]);
        y1 = mid_staff->bbox().top();
        y2 = mid_staff->bbox().bottom();
        if (InstrumentName *staff_name = mid_staff->name(InstrumentNameRole::STAFF)) {
            if (stack_vertically || t->ldata()->column() == 0) {
                double line_spacing = t->line_spacing();
                double instr_name_bottom = t->ldata()->blocks.back().y();
                double center_y = 0.5 * (mid_staff->bbox().top() + mid_staff->bbox().bottom());
                ctx.mut_ldata(t)->set_pos_y(center_y - instr_name_bottom - 0.25 * line_spacing);
                double staff_name_top = staff_name->ldata()->blocks.front().y();
                ctx.mut_ldata(staff_name)->set_pos_y(center_y - staff_name_top + 0.75 * line_spacing);
            } else if (staff_name->ldata()->rows() == 1 && t->ldata()->rows() == 1) {
                ctx.mut_ldata(t)->set_pos_y(staff_name->y());
            } else {
                ctx.mut_ldata(t)->set_pos_y(0.5 * (y1 + y2) - y_center);
            }
        }

        staff_idx += nstaves;
    }

    for (staff_idx_t idx = 0; idx < system->staves().size(); ++idx) {
        InstrumentName *group_name = system->staff(idx)->name(InstrumentNameRole::GROUP);
        if (!group_name || group_name->effective_staff_idx() == engrave::base::nidx) {
            continue;
        }

        const RectF &bbox = group_name->ldata()->bbox();
        double y_center = 0.5 * (bbox.bottom() + bbox.top());

        const auto visible_parts = system->visible_parts_of_group(idx, group_name->ldata()->end_idx_of_group());
        loia::usize visible_parts_count = visible_parts.size();
        DO_ASSERT(visible_parts_count > 0);

        double y1 = 0;
        double y2 = 0;

        if (visible_parts_count % 2 == 0) {
            const Part *part_above_mid = visible_parts[visible_parts_count / 2 - 1];
            staff_idx_t staff_idx_above_mid = system->last_visible_sys_staff_of_part(part_above_mid);
            DO_ASSERT(staff_idx_above_mid != engrave::base::nidx);
            SysStaff *staff_above_mid = system->staff(staff_idx_above_mid);

            const Part *part_below_mid = visible_parts[visible_parts_count / 2];
            staff_idx_t staff_idx_below_mid = system->first_visible_sys_staff_of_part(part_below_mid);
            DO_ASSERT(staff_idx_below_mid != engrave::base::nidx);
            SysStaff *staff_below_mid = system->staff(staff_idx_below_mid);

            y1 = staff_above_mid->bbox().top();
            y2 = staff_below_mid->bbox().bottom();
            ctx.mut_ldata(group_name)->set_pos_y(0.5 * (y1 + y2) - y_center);

            continue;
        }

        const Part *mid_part = visible_parts[visible_parts_count / 2];
        InstrumentName *instr_name = system->staff(*mid_part->stave_idx_list().begin())->name(InstrumentNameRole::PART);
        loia::Vec<staff_idx_t> visible_staves = system->visible_staves_of_part(mid_part);
        loia::usize visible_staves_count = visible_staves.size();

        if (visible_staves_count % 2) {
            SysStaff *mid_staff = system->staff(visible_staves[visible_staves_count / 2]);
            y1 = mid_staff->bbox().top();
            y2 = mid_staff->bbox().bottom();
        } else {
            SysStaff *staff_above_mid = system->staff(visible_staves[visible_staves_count / 2 - 1]);
            SysStaff *staff_below_mid = system->staff(visible_staves[visible_staves_count / 2]);
            y1 = staff_above_mid->bbox().top();
            y2 = staff_below_mid->bbox().bottom();
        }

        if (instr_name) {
            if (stack_vertically) {
                double line_spacing = group_name->line_spacing();
                double group_name_bottom = group_name->ldata()->blocks.back().y();
                if (visible_staves_count % 2 && system->staff(visible_staves[visible_staves_count / 2])->name(InstrumentNameRole::STAFF)) {
                    ctx.mut_ldata(group_name)->set_pos_y(instr_name->y() - group_name_bottom - line_spacing);
                } else {
                    double center_y = 0.5 * (y1 + y2);
                    ctx.mut_ldata(group_name)->set_pos_y(center_y - group_name_bottom - 0.25 * line_spacing);
                    double instr_name_top = instr_name->ldata()->blocks.front().y();
                    ctx.mut_ldata(instr_name)->set_pos_y(center_y - instr_name_top + 0.75 * line_spacing);
                }
            } else if (instr_name->ldata()->rows() == 1 && group_name->ldata()->rows() == 1) {
                ctx.mut_ldata(group_name)->set_pos_y(instr_name->y());
            } else {
                ctx.mut_ldata(group_name)->set_pos_y(0.5 * (y1 + y2) - y_center);
            }

            continue;
        }

        if (visible_staves_count % 2 == 0) {
            ctx.mut_ldata(group_name)->set_pos_y(0.5 * (y1 + y2) - y_center);
            continue;
        }

        SysStaff *mid_staff = system->staff(visible_staves[visible_staves_count / 2]);
        InstrumentName *staff_name = mid_staff->name(InstrumentNameRole::STAFF);
        if (!staff_name) {
            ctx.mut_ldata(group_name)->set_pos_y(0.5 * (y1 + y2) - y_center);
            continue;
        }

        if (stack_vertically) {
            double line_spacing = group_name->line_spacing();
            double group_name_bottom = group_name->ldata()->blocks.back().y();
            double center_y = 0.5 * (y1 + y2);
            ctx.mut_ldata(group_name)->set_pos_y(center_y - group_name_bottom - 0.25 * line_spacing);
            double staff_name_top = staff_name->ldata()->blocks.front().y();
            ctx.mut_ldata(staff_name)->set_pos_y(center_y - staff_name_top + 0.75 * line_spacing);
        } else if (staff_name->ldata()->rows() == 1 && group_name->ldata()->rows() == 1) {
            ctx.mut_ldata(group_name)->set_pos_y(staff_name->y());
        } else {
            ctx.mut_ldata(group_name)->set_pos_y(0.5 * (y1 + y2) - y_center);
        }
    }
}

void SystemHeaderLayout::set_instrument_names_horizontal_pos(System *system, LayoutDataStore &store) {
    //---------------------------------------------------
    //  layout instrument names x position
    //     at this point it is not clear which staves will
    //     be hidden, so layout all instrument names
    //---------------------------------------------------

    System::LayoutData *ldata = store.mut_data(*system);
    double total_names_width = ldata->total_names_width();
    double first_column_width = ldata->first_column_width();
    // Ignore long/short overrides
    InstrumentNamesAlign align =
        system->style()
            .style_v(ldata->use_long_names() ? Sid::INSTRUMENT_NAMES_ALIGN_LONG : Sid::INSTRUMENT_NAMES_ALIGN_SHORT)
            .value<InstrumentNamesAlign>();

    auto place_first_column_name = [&](InstrumentName *name) {
        const RectF &bbox = name->ldata()->bbox();
        if (align == InstrumentNamesAlign::CENTER_CENTER) {
            double group_brackets_width = ldata->group_brackets_width_at_staff_idx(name->effective_staff_idx());
            store.mut_data(*name)->set_pos_x(0.5 * total_names_width - 0.5 * (bbox.right() + bbox.left()) + group_brackets_width);
        } else {
            switch (name->position()) {
                case AlignH::JUSTIFY:
                case AlignH::LEFT: store.mut_data(*name)->set_pos_x(total_names_width - first_column_width - bbox.left()); break;
                case AlignH::HCENTER:
                    store.mut_data(*name)->set_pos_x(total_names_width - 0.5 * first_column_width - 0.5 * (bbox.right() + bbox.left()));
                    break;
                case AlignH::RIGHT: store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
            }
        }
    };

    for (const SysStaff *s : system->staves()) {
        for (InstrumentNameRole role : loia::Array{InstrumentNameRole::STAFF, InstrumentNameRole::SHARED_STAFF, InstrumentNameRole::PART}) {
            InstrumentName *n = s->name(role);
            if (n && n->ldata()->column() == 0 && n->effective_staff_idx() != engrave::base::nidx) {
                place_first_column_name(n);
            }
        }
    }

    bool stack_vertically = stack_labels_vertically(system);

    auto place_second_column_name = [&](InstrumentName *name, staff_idx_t staff_idx) {
        bool do_stack_vertically = stack_vertically && name->instrument_name_role() != InstrumentNameRole::SHARED_STAFF;
        const RectF &bbox = name->ldata()->bbox();
        double group_brackets_width = ldata->group_brackets_width_at_staff_idx(name->effective_staff_idx());

        if (align == InstrumentNamesAlign::LEFT_RIGHT) {
            store.mut_data(*name)->set_pos_x(group_brackets_width - bbox.left());
            return;
        }

        if (align == InstrumentNamesAlign::CENTER_CENTER) {
            store.mut_data(*name)->set_pos_x(0.5 * total_names_width - 0.5 * (bbox.right() + bbox.left()) + 0.5 * group_brackets_width);
            return;
        }

        if (align == InstrumentNamesAlign::CENTER_RIGHT) {
            store.mut_data(*name)->set_pos_x(0.5 * ldata->second_column_width() - 0.5 * (bbox.right() + bbox.left()) +
                                             0.5 * group_brackets_width);
            return;
        }

        if (do_stack_vertically) {
            store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
            return;
        }

        if (name->instrument_name_role() == InstrumentNameRole::SHARED_STAFF) {
            if (InstrumentName *staff_name = system->staff(name->staff_idx())->name(InstrumentNameRole::STAFF)) {
                store.mut_data(*name)->set_pos_x(staff_name->x() + staff_name->ldata()->bbox().left() - bbox.right() -
                                                 ldata->instrument_name_offset());
            } else {
                store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
            }

            return;
        }

        if (name->instrument_name_role() == InstrumentNameRole::PART) {
            const Part *p = system->score()->staff(staff_idx)->part();
            loia::Vec<staff_idx_t> visible_staves_for_part = system->visible_staves_of_part(p);
            loia::usize visible_stave_count = visible_staves_for_part.size();
            if (visible_stave_count % 2 == 0) {
                store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
                return;
            }

            staff_idx_t center_staff = visible_staves_for_part[visible_stave_count / 2];
            if (InstrumentName *staff_name = system->staff(center_staff)->name(InstrumentNameRole::STAFF)) {
                store.mut_data(*name)->set_pos_x(staff_name->x() + staff_name->ldata()->bbox().left() - bbox.right() -
                                                 ldata->instrument_name_offset());
            } else {
                store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
            }

            return;
        }

        const auto visible_parts_of_group = system->visible_parts_of_group(staff_idx, name->ldata()->end_idx_of_group());
        loia::usize visible_parts_count = visible_parts_of_group.size();
        if (visible_parts_count % 2 == 0) {
            store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
            return;
        }

        const Part *center_part = visible_parts_of_group[visible_parts_count / 2];
        if (InstrumentName *instr_name = system->staff(*center_part->stave_idx_list().begin())->name(InstrumentNameRole::PART)) {
            store.mut_data(*name)->set_pos_x(instr_name->x() + instr_name->ldata()->bbox().left() - bbox.right() -
                                             ldata->instrument_name_offset());
            return;
        }

        loia::Vec<staff_idx_t> visible_staves_of_part = system->visible_staves_of_part(center_part);
        loia::usize visible_staves_count = visible_staves_of_part.size();
        if (visible_staves_count % 2 == 0) {
            store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
            return;
        }

        staff_idx_t center_staff = visible_staves_of_part[visible_staves_count / 2];
        if (InstrumentName *staff_name = system->staff(center_staff)->name(InstrumentNameRole::STAFF)) {
            store.mut_data(*name)->set_pos_x(staff_name->x() + staff_name->ldata()->bbox().left() - bbox.right() -
                                             ldata->instrument_name_offset());
        } else {
            store.mut_data(*name)->set_pos_x(total_names_width - bbox.right());
        }
    };

    for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
        const SysStaff *s = system->staff(staff_idx);
        InstrumentName *instr_name = s->name(InstrumentNameRole::PART);
        if (!instr_name) {
            instr_name = s->name(InstrumentNameRole::SHARED_STAFF);
        }
        if (!instr_name) {
            continue;
        }
        if (instr_name && instr_name->effective_staff_idx() != engrave::base::nidx && instr_name->ldata()->column() > 0) {
            place_second_column_name(instr_name, staff_idx);
        }
    }

    for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
        const SysStaff *s = system->staff(staff_idx);
        InstrumentName *group_name = s->name(InstrumentNameRole::GROUP);
        if (group_name && group_name->effective_staff_idx() != engrave::base::nidx) {
            place_second_column_name(group_name, staff_idx);
        }
    }
}

void SystemHeaderLayout::set_group_brackets_horizontal_pos(System *system) {
    loia::Vec<System::BracketData *> group_brackets;
    for (System::BracketData &b : system->brackets()) {
        if (b.bracket_type() == BracketType::GROUP) {
            group_brackets.push_back(&b);
        }
    }
    loia::sort(group_brackets.begin(), group_brackets.end(),
               [](const System::BracketData *b1, const System::BracketData *b2) noexcept { return b1->column() > b2->column(); });

    const MStyle &style = system->style();
    bool into_margin = style.style_b(Sid::GROUP_BRACKET_HANG_TEXT_INTO_MARGIN) &&
                       style.style_v(Sid::GROUP_BRACKET_TEXT_ORIENTATION).value<Orientation>() == Orientation::VERTICAL;
    double brackets_dist = style.style_absolute(Sid::GROUP_BRACKET_DISTANCE_TO_GROUP_BRACKET);

    for (System::BracketData *b : group_brackets) {
        b->pos.rx() = into_margin ? 0.0 : -b->bbox.left();
        for (const System::BracketData *bb : group_brackets) {
            if (bb == b) {
                break;
            }
            if (bb->column() > b->column() && bb->intersects(*b)) {
                b->pos.rx() = bb->pos.x() + bb->bbox.right() - b->bbox.left() + brackets_dist;
            }
        }
        b->sync_text_pos();
    }
}

InstrumentName *SystemHeaderLayout::update_name(System *system, staff_idx_t staff_idx, LayoutContext &ctx, const loia::String &name,
                                                InstrumentNameType type, InstrumentNameRole role) {
    SysStaff *sys_staff = system->staff(staff_idx);
    InstrumentName *iname = sys_staff->name(role);

    if (name.empty()) {
        if (iname) {
            system->remove(iname);
        }
        return nullptr;
    }

    if (!iname) {
        iname = Factory::create_instrument_name(system);
        iname->set_generated(true);
        iname->set_sys_staff(sys_staff);
        iname->set_track(staff_idx * ::engrave::score::voices);
        iname->set_instrument_name_role(role);
        system->add(iname);
    }

    iname->set_instrument_name_type(type);
    iname->set_align(Align(iname->align().horizontal, AlignV::BASELINE));
    iname->set_xml_text(name);

    ctx.mut_ldata(iname)->set_column(0); // Reset here, will be computed later
    TLayout::layout_instrument_name(iname, ctx.mut_ldata(iname));

    return iname;
}

loia::String SystemHeaderLayout::formatted_instrument_name(const System *system, const Part *part, const Fraction &tick, bool long_names) {
    const Instrument *instr = part->instrument(tick);
    const InstrumentLabel &label = instr->instrument_label();

    const MStyle &style = system->style();
    bool trailing_dot = style.style_b(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE);

    const auto &parts_with_group = system->ldata()->parts_with_group_name();
    if (loia::any_of(parts_with_group.begin(), parts_with_group.end(),
                     [part](const auto &entry) noexcept { return entry.first == part; })) {
        if (label.use_custom_individual_name()) {
            return long_names ? label.custom_name_long_individual() : label.custom_name_short_individual();
        }

        int number = part->number(tick);
        loia::String result = number > 0 ? engrave::base::text_ops::number(number) : loia::String();
        if (!result.empty() && trailing_dot) {
            result += '.';
        }

        return result;
    }

    return formatted_instrument_name(*instr, style, long_names);
}

loia::String SystemHeaderLayout::formatted_instrument_name(const Instrument &instrument, const MStyle &style, bool long_names) {
    const auto &label = instrument.instrument_label();
    const bool trailing_dot = style.style_b(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE);
    if (label.use_custom_name()) {
        return long_names ? label.custom_name_long() : label.custom_name_short();
    }

    loia::String instr_name = long_names ? instrument.long_name() : instrument.short_name();

    bool show_transpo = long_names ? label.show_transposition_long() : label.show_transposition_short();
    show_transpo &=
        style.style_b(long_names ? Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG : Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT);
    loia::String transposition = show_transpo ? instrument.transposition() : loia::String();

    bool show_number = long_names ? label.show_number_long() : label.show_number_short();
    loia::String number = instrument.number() > 0 && show_number ? engrave::base::text_ops::number(instrument.number()) : loia::String();

    InstrumentNamesFormat name_format =
        style.style_v(long_names ? Sid::INSTRUMENT_NAMES_FORMAT_LONG : Sid::INSTRUMENT_NAMES_FORMAT_SHORT).value<InstrumentNamesFormat>();

    bool add_trailing_dot = trailing_dot && (transposition.empty() || name_format == InstrumentNamesFormat::NAME_IN_TRANSP_NUM ||
                                             name_format == InstrumentNamesFormat::TRANSP_NAME_NUM);
    if (add_trailing_dot) {
        number += '.';
    }

    if (transposition.empty()) {
        loia::String result = instr_name;
        if (!number.empty()) {
            result += " " + number;
        }
        return result;
    }

    switch (name_format) {
        case InstrumentNamesFormat::NAME_IN_TRANSP_NUM:
            return instr_name + " in " + transposition + (number.empty() ? loia::String() : " " + number);
        case InstrumentNamesFormat::NAME_NUM_IN_TRANSP:
            return instr_name + (number.empty() ? loia::String() : " " + number) + " in " + transposition;
        case InstrumentNamesFormat::TRANSP_NAME_NUM:
            return transposition + " " + instr_name + (number.empty() ? loia::String() : " " + number);
        default: {
            loia::String result =
                style.style_st(long_names ? Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG : Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT);
            return resolve_tokens(result, instr_name, transposition, number);
        }
    }
}

loia::String SystemHeaderLayout::formatted_group_name(const System *system, const Part *part, const Fraction &tick, bool long_names) {
    const MStyle &style = system->style();

    const Instrument *instr = part->instrument(tick);
    const InstrumentLabel &label = instr->instrument_label();

    if (label.use_custom_group_name()) {
        return long_names ? label.custom_name_long_group() : label.custom_name_short_group();
    }

    loia::String instr_name = long_names ? instr->long_name() : instr->short_name();

    bool show_transpo = long_names ? label.show_transposition_long() : label.show_transposition_short();
    show_transpo &=
        style.style_b(long_names ? Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_LONG : Sid::INSTRUMENT_NAMES_SHOW_TRANSPOSITION_SHORT);

    loia::String transposition = show_transpo ? instr->transposition() : loia::String();

    if (transposition.empty()) {
        return instr_name;
    }

    InstrumentNamesFormat name_format =
        style.style_v(long_names ? Sid::INSTRUMENT_NAMES_FORMAT_LONG : Sid::INSTRUMENT_NAMES_FORMAT_SHORT).value<InstrumentNamesFormat>();

    switch (name_format) {
        case InstrumentNamesFormat::NAME_IN_TRANSP_NUM: return instr_name + " in " + transposition;
        case InstrumentNamesFormat::NAME_NUM_IN_TRANSP: return instr_name + " in " + transposition;
        case InstrumentNamesFormat::TRANSP_NAME_NUM: return transposition + " " + instr_name;
        default: {
            loia::String result =
                style.style_st(long_names ? Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_LONG : Sid::INSTRUMENT_NAMES_CUSTOM_FORMAT_SHORT);
            return resolve_tokens(result, instr_name, transposition, /*number*/ loia::String());
        }
    }
}

loia::String SystemHeaderLayout::formatted_shared_staff_label(staff_idx_t staff_idx, const SharedTrackMap &track_map,
                                                              const SharedPart *shared_part) {
    if (!shared_part || shared_part->origin_part_ids().empty()) {
        return loia::String();
    }

    const Score *score = shared_part->score();
    const MStyle &style = score->style();
    bool trailing_dot_single = style.style_b(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_SINGLE);
    bool trailing_dot_multiple = style.style_b(Sid::INSTRUMENT_NUMERALS_TRAILING_DOT_MULTIPLE);
    SharedLabelOrientation orientation = style.style_v(Sid::INSTRUMENT_NUMERALS_ORIENTATION).value<SharedLabelOrientation>();
    int horizontal_limit = style.style_i(Sid::INSTRUMENT_NUMERALS_HORIZONTAL_THRESHOLD);
    int vertical_limit = style.style_i(Sid::INSTRUMENT_NUMERALS_VERTICAL_THRESHOLD);
    int hyphen_limit = style.style_b(Sid::INSTRUMENT_NUMERALS_HYPHEN_ENABLE) ? style.style_i(Sid::INSTRUMENT_NUMERALS_HYPHEN_THRESHOLD) :
                                                                               loia::max_value<int>();

    loia::Vec<const Instrument *> instruments_mapped_to_first_voice;
    loia::Vec<const Instrument *> instruments_mapped_to_second_voice;
    for (auto [origin_track, shared_track] : track_map) {
        if (track2staff(shared_track) == staff_idx) {
            if (track2voice(shared_track) == 0) {
                instruments_mapped_to_first_voice.push_back(score->staff(track2staff(origin_track))->part()->instrument());
            } else {
                instruments_mapped_to_second_voice.push_back(score->staff(track2staff(origin_track))->part()->instrument());
            }
        }
    }

    loia::usize tot_instrument_count = instruments_mapped_to_first_voice.size() + instruments_mapped_to_second_voice.size();

    SharedLabelOrientation actual_orientation;
    switch (orientation) {
        case SharedLabelOrientation::VOICE: actual_orientation = orientation; break;
        case SharedLabelOrientation::HORIZONTAL:
            actual_orientation = tot_instrument_count > loia::usize(horizontal_limit) ? SharedLabelOrientation::VOICE : orientation;
            break;
        case SharedLabelOrientation::VERTICAL:
            actual_orientation = tot_instrument_count > loia::usize(vertical_limit) ? SharedLabelOrientation::VOICE : orientation;
            break;
        default: // should not happen, but don't leave actualOrientation uninitialized
            ASSERT_X("Unexpected SharedLabelOrientation value: " << static_cast<int>(orientation));
            actual_orientation = SharedLabelOrientation::VOICE;
            break;
    }

    if (actual_orientation == SharedLabelOrientation::HORIZONTAL || actual_orientation == SharedLabelOrientation::VERTICAL) {
        // Put all instruments in single vector
        instruments_mapped_to_first_voice.append_range(instruments_mapped_to_second_voice.as_span());
        loia::sort(instruments_mapped_to_first_voice.begin(), instruments_mapped_to_first_voice.end(),
                   [](const Instrument *a, const Instrument *b) noexcept { return a->number() < b->number(); });

        loia::String result;

        if (actual_orientation == SharedLabelOrientation::HORIZONTAL) {
            result = format_shared_voice_label(instruments_mapped_to_first_voice, trailing_dot_single, trailing_dot_multiple, hyphen_limit);
        } else {
            result = format_vertical_shared_label(instruments_mapped_to_first_voice, trailing_dot_single);
        }

        return result;
    }

    loia::String result =
        format_shared_voice_label(instruments_mapped_to_first_voice, trailing_dot_single, trailing_dot_multiple, hyphen_limit);

    if (instruments_mapped_to_second_voice.empty()) {
        return result;
    }

    result +=
        '\n' + format_shared_voice_label(instruments_mapped_to_second_voice, trailing_dot_single, trailing_dot_multiple, hyphen_limit);

    return result;
}

loia::String SystemHeaderLayout::format_vertical_shared_label(const loia::Vec<const Instrument *> &instruments, bool trailing_dot_single) {
    loia::String result;

    for (const Instrument *instr : instruments) {
        if (!result.empty()) {
            result += '\n';
        }

        result += engrave::base::text_ops::number(instr->number());

        if (trailing_dot_single) {
            result += '.';
        }
    }

    return result;
}

loia::String SystemHeaderLayout::format_shared_voice_label(const loia::Vec<const Instrument *> &instruments, bool trailing_dot_single,
                                                           bool trailing_dot_multiple, int hyphen_limit) {
    loia::String result;

    loia::usize voice_count = instruments.size();
    bool put_trailing_dot = (voice_count <= 1 && trailing_dot_single) || (voice_count > 1 && trailing_dot_multiple);

    for (loia::usize i = 0; i < instruments.size(); ++i) {
        if (!result.empty() && result.back() != '\n') {
            result += '.';
        }

        const Instrument *instr = instruments[i];
        int start_number = instr->number();
        int cur_number = start_number;
        for (loia::usize j = i + 1; j < instruments.size(); ++j) {
            const Instrument *next_instr = instruments[j];
            int next_number = next_instr->number();
            if (next_number == cur_number + 1) {
                cur_number = next_number;
                if (next_number - start_number >= hyphen_limit) {
                    i = j;
                } else {
                    continue;
                }
            } else {
                break;
            }
        }

        if (cur_number - start_number >= hyphen_limit) {
            result += engrave::base::text_ops::number(start_number);

            if (put_trailing_dot) {
                result += '.';
            }

            result += "–" + engrave::base::text_ops::number(cur_number);
        } else {
            result += engrave::base::text_ops::number(start_number);
        }
    }

    if (!result.empty() && put_trailing_dot) {
        result += ".";
    }

    return result;
}

loia::String &SystemHeaderLayout::resolve_tokens(loia::String &str, const loia::String &name, const loia::String &transposition,
                                                 const loia::String &number) {
    static constexpr loia::StrView name_value = "$name";
    static constexpr loia::StrView transp = "$transposition";
    static constexpr loia::StrView number_value = "$number";

    engrave::base::text_ops::replace_in_place(str, name_value, name);
    engrave::base::text_ops::replace_in_place(str, transp, transposition);

    if (!number.empty()) {
        engrave::base::text_ops::replace_in_place(str, number_value, number);
    } else if (str.contains(" $number")) {
        engrave::base::text_ops::remove_all(str, " $number");
    } else if (str.contains("$number ")) {
        engrave::base::text_ops::remove_all(str, "$number ");
    } else if (str.contains("$number")) {
        engrave::base::text_ops::remove_all(str, "$number");
    }

    return str;
}

InstrumentLabelVisibility SystemHeaderLayout::resolve_instrument_label_visibility(const Staff *staff, const Fraction &tick,
                                                                                  LayoutContext &ctx, bool first_system) {
    const InstrumentLabelVisibility local = staff->staff_type(tick)->instrument_label_visibility();
    if (local != InstrumentLabelVisibility::AUTO) {
        return local;
    }

    if (ctx.conf().style_b(Sid::HIDE_INSTRUMENT_NAME_IF_ONE_INSTRUMENT) && ctx.dom().visible_part_count() <= 1) {
        const auto visible_parts = ctx.dom().visible_parts();
        if (visible_parts.size() == 0) {
            return InstrumentLabelVisibility::HIDE;
        }
        if (visible_parts.size() == 1 && !visible_parts.front()->is_shared_part()) {
            return InstrumentLabelVisibility::HIDE;
        }
    }

    const Sid sid = first_system ? Sid::FIRST_SYSTEM_INST_NAME_VISIBILITY : Sid::SUBS_SYSTEM_INST_NAME_VISIBILITY;
    const InstrumentLabelVisibility style_visibility = static_cast<InstrumentLabelVisibility>(ctx.conf().style_v(sid).to_int());
    if (first_system && style_visibility == InstrumentLabelVisibility::LONG && !ctx.state().start_with_long_names()) {
        return InstrumentLabelVisibility::SHORT;
    }
    return style_visibility;
}

InstrumentNameType SystemHeaderLayout::resolve_instrument_name_type(InstrumentLabelVisibility visibility) {
    return visibility == InstrumentLabelVisibility::LONG ? InstrumentNameType::LONG : InstrumentNameType::SHORT;
}

void SystemHeaderLayout::set_instrument_names(System *system, LayoutContext &ctx) {
    if (system->vbox()) {
        return;
    }

    const Measure *first_measure = system->first_measure();
    if (!first_measure) {
        return;
    }

    Fraction tick = first_measure->tick();

    bool subs_sys_long_name = static_cast<InstrumentLabelVisibility>(ctx.conf().style_v(Sid::SUBS_SYSTEM_INST_NAME_VISIBILITY).to_int()) ==
                              InstrumentLabelVisibility::LONG;
    bool long_name = ctx.mut_state().first_system() ? ctx.mut_state().start_with_long_names() : subs_sys_long_name;

    System::LayoutData *ldata = ctx.mut_ldata(system);
    ldata->set_use_long_names(long_name);

    update_group_names(system, ctx, tick);

    bool first_system = ctx.state().first_system();

    for (loia::usize staff_idx = 0; staff_idx < system->staves().size(); /*empty*/) {
        const Part *part = ctx.dom().staff(staff_idx)->part();
        loia::usize part_nstaves = part->nstaves();
        loia::usize visible_staves_count = part->layout_visible_staves_count();

        if (part->is_shared_part() && part->layout_show()) {
            set_shared_part_names(to_shared_part(part), staff_idx, system, ctx, tick);
            staff_idx += part_nstaves;
            continue;
        }

        for (loia::usize idx_in_part = 0; idx_in_part < part_nstaves; ++idx_in_part) {
            staff_idx_t global_idx = staff_idx + idx_in_part;
            const Staff *staff = ctx.dom().staff(global_idx);

            InstrumentLabelVisibility visibility = resolve_instrument_label_visibility(staff, tick, ctx, first_system);
            InstrumentNameType staff_name_type = resolve_instrument_name_type(visibility);
            bool hide = visibility == InstrumentLabelVisibility::HIDE;
            bool staff_long_name = staff_name_type == InstrumentNameType::LONG;

            loia::String instrument_name;
            if (idx_in_part == 0 && part->layout_show() && visible_staves_count > 0 && !hide) {
                instrument_name = formatted_instrument_name(system, part, tick, staff_long_name);
            }
            update_name(system, global_idx, ctx, instrument_name, staff_name_type, InstrumentNameRole::PART);

            loia::String staff_name;
            if (staff->layout_show() && !hide) {
                staff_name = staff_long_name ? staff->individual_staff_name_long(tick) : staff->individual_staff_name_short(tick);
            }
            update_name(system, global_idx, ctx, staff_name, staff_name_type, InstrumentNameRole::STAFF);
        }

        staff_idx += part_nstaves;
    }
}

void SystemHeaderLayout::set_shared_part_names(const SharedPart *shared_part, staff_idx_t start_staff_idx, System *system,
                                               LayoutContext &ctx, const Fraction &tick) {
    InstrumentLabelVisibility visibility =
        resolve_instrument_label_visibility(ctx.dom().staff(start_staff_idx), tick, ctx, ctx.state().first_system());
    InstrumentNameType type = resolve_instrument_name_type(visibility);
    bool hide_start_staff = visibility == InstrumentLabelVisibility::HIDE;

    if (!shared_part->layout_show() || shared_part->layout_visible_staves_count() == 0) {
        for (loia::usize rel_staff_idx = 0; rel_staff_idx < shared_part->nstaves(); ++rel_staff_idx) {
            loia::usize global_staff_idx = start_staff_idx + rel_staff_idx;
            update_name(system, global_staff_idx, ctx, loia::String(), type, InstrumentNameRole::GROUP);
            update_name(system, global_staff_idx, ctx, loia::String(), type, InstrumentNameRole::PART);
            update_name(system, global_staff_idx, ctx, loia::String(), type, InstrumentNameRole::SHARED_STAFF);
            update_name(system, global_staff_idx, ctx, loia::String(), type, InstrumentNameRole::STAFF);
        }

        return;
    }

    if (!shared_part->is_same_instruments()) {
        // TODO
        return;
    }

    const Instrument *instr = shared_part->instrument();
    bool use_group = use_group_names(instr->group(), ctx) && shared_part->is_same_instruments_at_tick(tick);

    const SharedTrackMap &track_map = shared_part->track_map_at_tick(tick);

    // If using group names, assign normal PART name (one name covers all shared staves). Obtains the style
    //
    //      1.2
    // Horn
    //      3.4
    //
    // If not using group names, assign SHARED_STAFF name to each stave. Obtains the style
    //
    // Horn 1.2
    //
    // Horn 3.4

    for (loia::usize rel_staff_idx = 0; rel_staff_idx < shared_part->nstaves(); ++rel_staff_idx) {
        loia::usize global_staff_idx = start_staff_idx + rel_staff_idx;
        const Part *origin_part = shared_part->origin_part_for_staff(global_staff_idx, tick);

        InstrumentLabelVisibility part_visibility =
            resolve_instrument_label_visibility(ctx.dom().staff(global_staff_idx), tick, ctx, ctx.state().first_system());
        InstrumentNameType part_name_type = resolve_instrument_name_type(part_visibility);
        bool part_long_name = part_name_type == InstrumentNameType::LONG;
        bool hide_part_name = part_visibility == InstrumentLabelVisibility::HIDE;

        loia::String staff_group_name;
        if (!hide_part_name) {
            staff_group_name = formatted_group_name(system, origin_part ? origin_part : shared_part, tick, part_long_name);
        }

        if (use_group && !hide_start_staff) {
            if (rel_staff_idx == 0) {
                update_name(system, global_staff_idx, ctx, staff_group_name, part_name_type, InstrumentNameRole::PART);
            }

            update_name(system, global_staff_idx, ctx, loia::String(), part_name_type, InstrumentNameRole::SHARED_STAFF);
        } else {
            if (rel_staff_idx == 0) {
                update_name(system, global_staff_idx, ctx, loia::String(), type, InstrumentNameRole::PART);
            }
            update_name(system, global_staff_idx, ctx, staff_group_name, part_name_type, InstrumentNameRole::SHARED_STAFF);
        }

        loia::String staff_label;
        if (!hide_part_name) {
            staff_label = formatted_shared_staff_label(global_staff_idx, track_map, shared_part);
        }

        update_name(system, global_staff_idx, ctx, staff_label, part_name_type, InstrumentNameRole::STAFF);
    }
}

void SystemHeaderLayout::update_group_names(System *system, LayoutContext &ctx, const Fraction &tick) {
    bool first_system = ctx.state().first_system();

    System::LayoutData *ldata = ctx.mut_ldata(system);
    ldata->clear_parts_with_group_names();

    for (staff_idx_t start_of_group = 0; start_of_group < system->staves().size();) {
        const Part *cur_part = ctx.dom().staff(start_of_group)->part();
        const Instrument *cur_instrument = cur_part->instrument(tick);
        const InstrumentLabel &cur_label = cur_instrument->instrument_label();
        if (!cur_instrument->instrument_label().allow_group_name() || !cur_part->layout_show() || cur_part->is_shared_part()) {
            ++start_of_group;
            continue;
        }

        InstrumentLabelVisibility visibility =
            resolve_instrument_label_visibility(ctx.dom().staff(start_of_group), tick, ctx, first_system);
        InstrumentNameType type = resolve_instrument_name_type(visibility);
        bool hide = visibility == InstrumentLabelVisibility::HIDE;

        loia::Vec<Part *> parts_in_this_group;

        staff_idx_t end_of_group = start_of_group;
        while (end_of_group < system->staves().size()) {
            Part *next_part = ctx.dom().staff(end_of_group)->part();
            Instrument *next_instrument = next_part->instrument(tick);
            InstrumentLabel &next_label = next_instrument->instrument_label();
            if (next_part != cur_part &&
                (next_instrument->id() != cur_instrument->id() || !next_label.allow_group_name() || next_part->is_shared_part())) {
                break;
            }
            if (next_label.use_custom_group_name() && (next_label.custom_name_long_group() != cur_label.custom_name_long_group() ||
                                                       next_label.custom_name_short_group() != cur_label.custom_name_short_group())) {
                break;
            }

            if (type == InstrumentNameType::LONG && system->visible_staves_of_part(next_part).size() == 0) {
                // NOTE: We can only do this for long-name systems because they don't need to have
                // the left barline aligned with the other systems across the page.
                end_of_group += next_part->nstaves();
                continue;
            }

            if (next_part->layout_show() && next_part->layout_visible_staves_count() > 0) {
                parts_in_this_group.push_back(next_part);
                next_label.set_use_custom_group_name(cur_label.use_custom_group_name());
                next_label.set_custom_name_long_group(cur_label.custom_name_long_group());
                next_label.set_custom_name_short_group(cur_label.custom_name_short_group());
            }

            end_of_group += next_part->nstaves();
        }

        if (!hide && parts_in_this_group.size() > 1 && use_group_names(cur_instrument->group(), ctx)) {
            loia::String name = formatted_group_name(system, cur_part, tick, type == InstrumentNameType::LONG);
            InstrumentName *group_name = update_name(system, start_of_group, ctx, name, type, InstrumentNameRole::GROUP);

            if (group_name) {
                ctx.mut_ldata(group_name)->set_end_idx_of_group(end_of_group);

                for (Part *p : parts_in_this_group) {
                    ldata->add_part_with_group_names(p, group_name);
                }
            }

            for (staff_idx_t idx = start_of_group + 1; idx < end_of_group; ++idx) {
                update_name(system, idx, ctx, loia::String(), type, InstrumentNameRole::GROUP);
            }
        } else {
            for (staff_idx_t idx = start_of_group; idx < end_of_group; ++idx) {
                update_name(system, idx, ctx, loia::String(), type, InstrumentNameRole::GROUP);
            }
        }

        start_of_group = end_of_group;
    }

    for (staff_idx_t staff_idx = 0; staff_idx < system->staves().size(); ++staff_idx) {
        if (system->staff(staff_idx)->name(InstrumentNameRole::GROUP)) {
            const Part *part = ctx.dom().staff(staff_idx)->part();
            const auto &parts_with_group = ldata->parts_with_group_name();
            if (loia::none_of(parts_with_group.begin(), parts_with_group.end(),
                              [part](const auto &entry) noexcept { return entry.first == part; })) {
                // name is empty here, so the InstrumentNameType is unused (see updateName)
                update_name(system, staff_idx, ctx, loia::String(), InstrumentNameType::SHORT, InstrumentNameRole::GROUP);
            }
        }
    }
}

bool SystemHeaderLayout::use_group_names(const loia::String &instrument_group, LayoutContext &ctx) {
    const MStyle &style = ctx.conf().style();

    if (instrument_group == "woodwinds" || instrument_group == "brass") {
        return style.style_b(Sid::WINDS_NAME_BY_GROUP);
    }
    if (instrument_group == "vocals") {
        return style.style_b(Sid::VOCALS_NAME_BY_GROUP);
    }
    if (instrument_group == "strings") {
        return style.style_b(Sid::STRINGS_NAME_BY_GROUP);
    }

    return style.style_b(Sid::OTHERS_NAME_BY_GROUP);
}

void SystemHeaderLayout::update_system_header_width(System *system, LayoutContext &ctx) {
    if (system->staves().empty()) { // ignore vbox
        return;
    }

    SystemHeaderLayout::compute_instrument_name_offset(system, ctx);
    double instrument_name_offset = system->ldata()->instrument_name_offset();

    //---------------------------------------------------
    //  find x position of staves
    //---------------------------------------------------
    SystemHeaderLayout::layout_brackets(system, ctx);
    double max_brackets_width = SystemHeaderLayout::total_bracket_offset(ctx);

    SystemHeaderLayout::set_instrument_names(system, ctx);
    SystemHeaderLayout::compute_instrument_names_width(system, ctx);
    double max_names_width = system->ldata()->total_names_width();
    double indent = max_names_width > 0 ? max_names_width + instrument_name_offset : 0.0;
    if (ctx.state().first_system() && ctx.state().first_system_indent()) {
        indent = loia::max(indent, system->style_p(Sid::FIRST_SYSTEM_INDENTATION_VALUE) * system->mag() - max_brackets_width);
        max_names_width = indent - instrument_name_offset;
    }

    if (engrave::base::real_is_null(indent)) {
        if (ctx.conf().style_b(Sid::ALIGN_SYSTEM_TO_MARGIN)) {
            system->set_left_margin(0.0);
        } else {
            system->set_left_margin(max_brackets_width);
        }
    } else {
        system->set_left_margin(indent + max_brackets_width);
    }
}
