/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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
#include <loia/algo.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/dom/barline.h"
#include "engraving/dom/bracketitem.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/staff.h"
#include "internal/shared/mnxtypesconv.h"
#include "log.h"
#include "mnxexporter.h"
#include "model/layout.h"

using namespace mu::engraving;

namespace mu::iex::mnxio {
namespace {
struct LayoutGroupSpan {
    loia::usize start{};
    loia::usize end{};
    loia::usize column{};
    BracketType type{BracketType::NO_BRACKET};
};

struct LayoutGroupNode {
    LayoutGroupSpan span;
    loia::Vec<loia::usize> children;
};

struct LayoutBuildContext {
    MnxExporter *exporter{};
    const loia::Vec<Staff *> *staves{};
    loia::usize staff_count{};
    const loia::Vec<LayoutGroupNode> *nodes{};
};
} // namespace

static bool contains_span(const LayoutGroupSpan &parent, const LayoutGroupSpan &child) {
    return parent.start <= child.start && parent.end >= child.end;
}

static void sort_child_indices(loia::Vec<loia::usize> &child_idxs, const loia::Vec<LayoutGroupNode> &nodes) {
    loia::sort(child_idxs.begin(), child_idxs.end(), [&](loia::usize lhs, loia::usize rhs) noexcept {
        const LayoutGroupSpan &a = nodes[lhs].span;
        const LayoutGroupSpan &b = nodes[rhs].span;
        if (a.start != b.start) {
            return a.start < b.start;
        }
        if (a.end != b.end) {
            return a.end > b.end;
        }
        return a.column < b.column;
    });
}

static loia::Vec<LayoutGroupSpan> build_group_spans(const loia::Vec<Staff *> &staves, loia::usize staff_count) {
    loia::Vec<LayoutGroupSpan> groups;
    groups.reserve(staff_count);

    for (loia::usize staff_idx = 0; staff_idx < staff_count; ++staff_idx) {
        const Staff *staff = staves[staff_idx];
        if (!staff) {
            continue;
        }
        for (const BracketItem *bracket : staff->score()->brackets(staff->idx())) {
            if (!bracket) {
                continue;
            }
            const loia::usize span = bracket->bracket_span();
            if (span == 0) {
                continue;
            }
            loia::usize end = staff_idx + span - 1;
            if (end >= staff_count) {
                LOGW() << "Bracket span exceeds staff count; clamping span. Start=" << staff_idx << " span=" << span
                       << " staves=" << staff_count;
                end = staff_count - 1;
                if (end < staff_idx) {
                    continue;
                }
            }
            if (bracket->bracket_type() == BracketType::NO_BRACKET) {
                if (span <= 1) {
                    continue;
                }
                bool has_barline_grouping = false;
                for (loia::usize idx = staff_idx; idx < end; ++idx) {
                    const Staff *grouped_staff = staves[idx];
                    if (grouped_staff && grouped_staff->bar_line_span()) {
                        has_barline_grouping = true;
                        break;
                    }
                }
                if (!has_barline_grouping) {
                    continue;
                }
            }
            groups.push_back({staff_idx, end, bracket->column(), bracket->bracket_type()});
        }
    }

    loia::sort(groups.begin(), groups.end(), [](const LayoutGroupSpan &a, const LayoutGroupSpan &b) noexcept {
        if (a.start != b.start) {
            return a.start < b.start;
        }
        if (a.end != b.end) {
            return a.end > b.end;
        }
        return a.column < b.column;
    });

    return groups;
}

static void build_group_nodes(const loia::Vec<LayoutGroupSpan> &groups, loia::Vec<LayoutGroupNode> &nodes,
                              loia::Vec<loia::usize> &root_children) {
    nodes.clear();
    root_children.clear();
    nodes.reserve(groups.size());

    for (const LayoutGroupSpan &group : groups) {
        const loia::usize node_idx = nodes.size();
        nodes.push_back({group, {}});

        loia::Optional<loia::usize> parent_idx;
        for (loia::usize candidate = 0; candidate < node_idx; ++candidate) {
            const LayoutGroupSpan &parent_span = nodes[candidate].span;
            if (!contains_span(parent_span, group) || parent_span.column >= group.column) {
                continue;
            }
            if (!parent_idx) {
                parent_idx = candidate;
                continue;
            }
            const LayoutGroupSpan &best_span = nodes[*parent_idx].span;
            if (parent_span.column > best_span.column) {
                parent_idx = candidate;
                continue;
            }
            const loia::usize parent_span_size = parent_span.end - parent_span.start;
            const loia::usize best_span_size = best_span.end - best_span.start;
            if (parent_span.column == best_span.column && parent_span_size < best_span_size) {
                parent_idx = candidate;
            }
        }

        if (parent_idx) {
            nodes[*parent_idx].children.push_back(node_idx);
        } else {
            root_children.push_back(node_idx);
        }
    }

    for (auto &node : nodes) {
        sort_child_indices(node.children, nodes);
    }
    sort_child_indices(root_children, nodes);
}

static void append_layout_staff(LayoutBuildContext &ctx, model::RecursiveVec<model::SystemLayoutItem> &content, loia::usize staff_idx) {
    Staff *staff = (*ctx.staves)[staff_idx];
    if (!staff) {
        LOGW() << "Skipping layout staff " << staff_idx << " with null staff.";
        return;
    }
    const staff_idx_t score_staff_idx = staff->idx();
    const auto &staff_to_part_staff = ctx.exporter->staff_to_part_staff();
    const auto it = staff_to_part_staff.find(score_staff_idx);
    if (it == staff_to_part_staff.end()) {
        LOGW() << "Skipping layout staff " << staff_idx << " with no part/staff mapping.";
        return;
    }
    const auto [part_index, staff_num] = it->second;
    loia::String part_id;
    const model::Root &document = ctx.exporter->document();
    if (part_index < document.parts.size()) {
        if (const auto &id = document.parts[part_index].id) {
            part_id = id->str();
        }
    }
    if (part_id.empty()) {
        Part *part = staff ? staff->part() : nullptr;
        if (part) {
            part_id = MnxExporter::eid_to_string(ctx.exporter->get_or_assign_eid(part));
        }
    }
    if (part_id.empty()) {
        LOGW() << "Skipping layout staff " << staff_idx << " with no part id.";
        return;
    }
    model::Staff mnx_staff;
    mnx_staff.sources.push_back(model::StaffSource{.part = model::Id(loia::move(part_id)), .staff = staff_num});
    content.emplace_back(loia::move(mnx_staff));
}

static int mensur_striche_span_from(const Staff *staff) {
    IF_ASSERT_FAILED(staff) { return 0; }
    const int lines = staff->lines(Fraction(0, 1)) - 1;
    return lines <= 0 ? ::mu::engraving::barline_span_1_linestaff_to : 2 * lines;
}

static bool is_single_part_group(const LayoutBuildContext &ctx, const LayoutGroupSpan &span) {
    if (span.start >= ctx.staff_count || span.end >= ctx.staff_count) {
        return false;
    }

    const Staff *first_staff = (*ctx.staves)[span.start];
    const Part *first_part = first_staff ? first_staff->part() : nullptr;
    if (!first_part) {
        return false;
    }

    for (loia::usize idx = span.start + 1; idx <= span.end; ++idx) {
        const Staff *staff = (*ctx.staves)[idx];
        if (!staff || staff->part() != first_part) {
            return false;
        }
    }
    return true;
}

static model::BarlineOverride calc_group_barline_override(const LayoutBuildContext &ctx, const LayoutGroupSpan &span) {
    if (span.end <= span.start || span.end >= ctx.staff_count) {
        return model::BarlineOverride::NONE;
    }

    bool all_connected = true;
    bool all_mensurstrich = true;

    for (loia::usize idx = span.start; idx < span.end; ++idx) {
        const Staff *staff = (*ctx.staves)[idx];
        if (!staff || !staff->bar_line_span()) {
            all_connected = false;
            break;
        }

        const bool has_mensur_span = (staff->bar_line_to() == 0) && (staff->bar_line_from() == mensur_striche_span_from(staff));
        all_mensurstrich = all_mensurstrich && has_mensur_span;
    }

    if (!all_connected) {
        return model::BarlineOverride::NONE;
    }
    if (all_mensurstrich) {
        return model::BarlineOverride::MENSURSTRICH;
    }
    return model::BarlineOverride::UNIFIED;
}

static void build_content(LayoutBuildContext &ctx, model::RecursiveVec<model::SystemLayoutItem> &content, loia::usize start,
                          loia::usize end, const loia::Vec<loia::usize> &children) {
    loia::usize staff_idx = start;
    loia::usize child_pos = 0;
    const auto &nodes = *ctx.nodes;
    while (staff_idx <= end && staff_idx < ctx.staff_count) {
        while (child_pos < children.size() && nodes[children[child_pos]].span.end < staff_idx) {
            ++child_pos;
        }
        if (child_pos < children.size() && nodes[children[child_pos]].span.start == staff_idx) {
            const LayoutGroupNode &node = nodes[children[child_pos]];
            model::StaffGroup mnx_group;
            model::StaffGroupBarlineStyle style = model::StaffGroupBarlineStyle::INDIVIDUAL;
            switch (calc_group_barline_override(ctx, node.span)) {
                case model::BarlineOverride::NONE: style = model::StaffGroupBarlineStyle::INDIVIDUAL; break;
                case model::BarlineOverride::UNIFIED:
                    style = is_single_part_group(ctx, node.span) ? model::StaffGroupBarlineStyle::INSTRUMENT :
                                                                   model::StaffGroupBarlineStyle::UNIFIED;
                    break;
                case model::BarlineOverride::MENSURSTRICH: style = model::StaffGroupBarlineStyle::MENSURSTRICH; break;
            }
            set_unless_default(mnx_group.barline_style, style, model::StaffGroupBarlineStyle::INSTRUMENT);
            const model::StaffSymbol symbol = to_mnx_layout_symbol(node.span.type);
            if (symbol != model::StaffSymbol::NO_SYMBOL) {
                mnx_group.symbol = symbol;
            }
            build_content(ctx, mnx_group.content, node.span.start, node.span.end, node.children);
            content.emplace_back(loia::move(mnx_group));
            staff_idx = node.span.end + 1;
            ++child_pos;
        } else {
            append_layout_staff(ctx, content, staff_idx);
            ++staff_idx;
        }
    }
}

void MnxExporter::create_layout(const loia::Vec<Staff *> &staves, loia::StrView layout_id) {
    auto &mnx_layout = ensure(root_.layouts).emplace_back();
    if (!layout_id.empty()) {
        mnx_layout.id = model::Id(layout_id);
    }

    const loia::usize staff_count = staves.size();
    if (staff_count == 0) {
        return;
    }

    loia::Vec<LayoutGroupSpan> groups = build_group_spans(staves, staff_count);

    loia::Vec<LayoutGroupNode> nodes;
    loia::Vec<loia::usize> root_children;
    build_group_nodes(groups, nodes, root_children);

    LayoutBuildContext ctx;
    ctx.exporter = this;
    ctx.staves = &staves;
    ctx.staff_count = staff_count;
    ctx.nodes = &nodes;

    build_content(ctx, mnx_layout.content, 0, staff_count - 1, root_children);
}
} // namespace mu::iex::mnxio
