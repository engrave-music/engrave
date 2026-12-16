module;
#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

module engrave.render;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;
import :text;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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
using namespace engrave::score;
using namespace engrave::base::draw;

void TextLayout::layout_base_text_base(const TextBase *item, TextBase::LayoutData *ldata) {
    IF_ASSERT_FAILED(item->ownership_parent()) { return; }

    ldata->set_pos(PointF());

    if (item->place_below()) {
        ldata->set_pos_y(item->staff() ? item->staff()->staff_height(item->tick()) : 0.0);
    }

    layout_base_text_base1(item, ldata);
}

void TextLayout::layout_base_text_base(const TextBase *item, LayoutContext &ctx) { layout_base_text_base(item, ctx.mut_ldata(item)); }

void TextLayout::layout_base_text_base1(const TextBase *item, TextBase::LayoutData *ldata) {

    if (item->is_string_tunings()) {
        const auto display = to_string_tunings(item)->generate_text();
        item->create_blocks(ldata, false, &display);
    } else if (item->is_harp_pedal_diagram()) {
        const auto display = to_harp_pedal_diagram(item)->diagram_content();
        item->create_blocks(ldata, false, &display);
    } else if (item->is_measure_number() && item->ownership_parent() && item->ownership_parent()->is_measure()) {
        const StyledText display(engrave::base::text_ops::number(to_measure(item->ownership_parent())->measure_number() + 1));
        item->create_blocks(ldata, false, &display);
    } else if (item->is_capo() && (to_capo(item)->should_automatically_generate_text() || item->empty()) && item->origin_part() &&
               item->staff()) {
        const auto *strings = item->origin_part()->string_data(item->tick(), item->staff()->idx());
        const auto display = strings ? StyledText(to_capo(item)->generate_text(strings->strings())) : item->styled_text();
        item->create_blocks(ldata, false, &display);
    } else if (ldata->layout_invalid || item->is_capo()) {
        item->create_blocks(ldata);
    }

    double y = 0.0;

    double max_block_width = loia::lowest_value<double>();
    // adjust the bounding box for the text item
    for (loia::usize i = 0; i < ldata->blocks.size(); ++i) {
        TextBlock &t = ldata->blocks[i];
        layout_text_block(&t, item);
        y += t.line_spacing();
        t.set_y(y);
        max_block_width = loia::max(max_block_width, t.bounding_rect().width());
    }

    Shape shape;
    text_horizontal_layout(item, shape, max_block_width, ldata);

    RectF bb = shape.bbox();

    ldata->vertical_align.reset();
    double yoff = 0;
    double h = 0;
    const EngravingItem *parent = item->layout_parent();
    if (parent) {
        if (item->layout_to_parent_width()) {
            if (parent->is_t_box()) {
                ldata->vertical_align = AlignV::TOP;
            } else if (parent->is_box()) {
                // consider inner margins of frame
                const Box *b = to_box(parent);
                yoff = b->top_margin() * ::engrave::score::dpmm;

                // MusicXML credits can be measured before their frame has dimensions.
                const double height = b->ldata()->is_set_bbox() ? b->height() : 0.0;
                if (height < bb.bottom()) {
                    h = height / 2 + bb.height();
                } else {
                    h = height - yoff - b->bottom_margin() * ::engrave::score::dpmm;
                }
            } else if (parent->is_page()) {
                const Page *p = to_page(parent);
                h = p->height() - p->tm() - p->bm();
                yoff = p->tm();
            } else if (parent->is_measure()) {
            } else {
                h = parent->height();
            }
        }
    } else {
        ldata->set_pos(PointF());
    }

    const AlignV vertical_align = ldata->vertical_align.value_or(item->align().vertical);
    if (vertical_align == AlignV::BOTTOM) {
        yoff += h - bb.bottom();
    } else if (vertical_align == AlignV::VCENTER) {
        yoff += (h - (bb.top() + bb.bottom())) * .5;
    } else if (vertical_align == AlignV::BASELINE) {
        yoff += h * .5 - ldata->blocks.front().line_spacing();
    } else {
        yoff += -bb.top();
    }

    for (TextBlock &t : ldata->blocks) {
        t.set_y(t.y() + yoff);
    }

    shape.translate_y(yoff);
    ldata->set_shape(shape);

    if (item->has_frame()) {
        item->layout_frame(ldata);
    }

    if (!item->is_dynamic() && !(parent && parent->is_box())) {
        compute_text_high_res_shape(item, ldata);
    }

    if (!engrave::base::real_is_null(item->text_angle())) {
        Transform t;
        t.rotate(item->text_angle());
        ldata->set_shape(shape.transform(t));
        ldata->high_res_shape.mut_value().transform(t);
    }

    PointF default_pos = item->default_pos();
    ldata->move(default_pos);
}

void TextLayout::layout_base_text_base1(const TextBase *item, const LayoutContext &ctx) {
    layout_base_text_base1(item, ctx.mut_ldata(item));
}

namespace {
ValueTextFontParams font_params_for(const TextBase *t) {
    ValueTextFontParams params;
    params.score = t->score();
    params.spatium_scaling = t->spatium_scaling();
    params.mag = t->mag();
    params.has_symbol_scale = t->has_symbol_scale();
    params.size_spatium_dependent = t->size_is_spatium_dependent();
    if (params.has_symbol_scale) {
        params.symbol_scale = t->get_property(Pid::MUSICAL_SYMBOLS_SCALE).to_double();
    } else {
        params.symbol_size = t->get_property(Pid::MUSIC_SYMBOL_SIZE).to_double();
    }
    return params;
}

void layout_value_text_block(TextBlock &block, const ValueTextFontParams &params, const Font &base_font, double line_spacing_factor,
                             const EngravingItem *ctx_owner, ElementType element_type, bool visible) {
    TextFragments &fragments = block.fragments();
    Shape &shape = block.shape();
    shape.clear();
    double x = 0.0;
    double line_spacing = 0.0;

    if (fragments.empty()) {
        FontMetrics fm(base_font);
        shape.add(RectF(0.0, -fm.ascent(), 1.0, fm.ascent()), ctx_owner, element_type, false, visible);
        line_spacing = fm.line_spacing();
    } else if (fragments.size() == 1 && fragments.front().text.empty()) {
        TextFragment &f = fragments.front();
        f.pos.set_x(x);
        Font font = f.font(params);
        TextLayout::substitute_music_font(font, f.calculated_font_size(params));
        FontMetrics fm(font);
        if (f.format.valign() != VerticalAlignment::ALIGN_NORMAL) {
            double voffset = fm.x_height() / ::engrave::score::subscript_size;
            if (f.format.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT) {
                voffset *= ::engrave::score::subscript_offset;
            } else {
                voffset *= ::engrave::score::superscript_offset;
            }
            f.pos.set_y(voffset);
        } else {
            f.pos.set_y(0.0);
        }
        shape.add(RectF(0.0, -fm.ascent(), 1.0, fm.ascent()), ctx_owner, element_type, false, visible);
        line_spacing = loia::max(line_spacing, fm.line_spacing());
    } else {
        for (loia::usize idx = 0; idx < fragments.size(); ++idx) {
            TextFragment &f = fragments[idx];
            f.pos.set_x(x);
            Font fragment_font = f.font(params);
            FontMetrics fm(fragment_font);
            if (f.format.valign() != VerticalAlignment::ALIGN_NORMAL) {
                double voffset = fm.x_height() / ::engrave::score::subscript_size;
                if (f.format.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT) {
                    voffset *= ::engrave::score::subscript_offset;
                } else {
                    voffset *= ::engrave::score::superscript_offset;
                }
                f.pos.set_y(voffset);
            } else {
                f.pos.set_y(0.0);
            }

            if (idx + 1 < fragments.size()) {
                x += fm.width(f.text);
            }

            RectF text_b_rect = fm.tight_bounding_rect(f.text).translated(f.pos);
            shape.add(text_b_rect, ctx_owner, element_type, false, visible);
            if (fragment_font.type() == Font::Type::MUSIC_SYMBOL || fragment_font.type() == Font::Type::MUSIC_SYMBOL_TEXT) {
                line_spacing = loia::max(line_spacing, 1.25 * (shape.bbox().height() - shape.bbox().bottom()));
            } else {
                line_spacing = loia::max(line_spacing, fm.line_spacing());
            }
        }
    }

    line_spacing *= line_spacing_factor;
    block.set_line_spacing(line_spacing);
}
} // namespace

void TextLayout::layout_value_text(const EngravingItem *ctx_owner, ValueTextData &text, bool apply_default_pos) {
    IF_ASSERT_FAILED(ctx_owner) { return; }

    text.pos = PointF();
    if (text.place_below()) {
        const Staff *st = (ctx_owner->score() && text.track != engrave::base::nidx) ? ctx_owner->score()->staff(track2staff(text.track)) :
                                                                                      ctx_owner->staff();
        text.pos.set_y(st ? st->staff_height(ctx_owner->tick()) : 0.0);
    }

    const ValueTextFontParams params = text.font_params(ctx_owner);
    const Font base_font = text.base_font(ctx_owner);
    text.content.create_blocks(ctx_owner->score(), text.base_format(), text.blocks);

    double y = 0.0;
    double max_block_width = loia::lowest_value<double>();
    for (TextBlock &block : text.blocks) {
        layout_value_text_block(block, params, base_font, text.line_spacing_factor, ctx_owner, text.element_type, text.visible);
        y += block.line_spacing();
        block.set_y(y);
        max_block_width = loia::max(max_block_width, block.bounding_rect().width());
    }

    Shape shape;
    for (loia::usize i = 0; i < text.blocks.size(); ++i) {
        TextBlock &block = text.blocks[i];
        double x_adj = -block.bounding_rect().left();
        if (text.position == AlignH::HCENTER) {
            x_adj += -max_block_width * 0.5;
        } else if (text.position == AlignH::RIGHT) {
            x_adj += -max_block_width;
        }

        double diff = max_block_width - block.bounding_rect().width();
        if (!engrave::base::real_is_null(diff)) {
            if (text.align.horizontal == AlignH::HCENTER) {
                x_adj += diff * 0.5;
            } else if (text.align.horizontal == AlignH::RIGHT) {
                x_adj += diff;
            } else if (text.align.horizontal == AlignH::JUSTIFY && i != text.blocks.size() - 1) {
                justify_line(params, &block, max_block_width);
            }
        }

        for (TextFragment &fragment : block.fragments()) {
            fragment.pos.rx() += x_adj;
        }
        block.shape().translate(PointF(x_adj, 0.0));
        shape.add(block.shape().translated(PointF(0.0, block.y())));
    }

    RectF bb = shape.bbox();
    double yoff = 0.0;
    if (text.align.vertical == AlignV::BOTTOM) {
        yoff = -bb.bottom();
    } else if (text.align.vertical == AlignV::VCENTER) {
        yoff = -(bb.top() + bb.bottom()) * 0.5;
    } else if (text.align.vertical == AlignV::BASELINE) {
        yoff = -text.blocks.front().line_spacing();
    } else {
        yoff = -bb.top();
    }

    for (TextBlock &block : text.blocks) {
        block.set_y(block.y() + yoff);
    }

    shape.translate_y(yoff);
    text.shape = shape;
    text.bbox = shape.bbox();

    const double spatium_value = text.resolved_spatium(ctx_owner);
    if (text.has_frame()) {
        layout_text_frame(base_font, text.frame_type, text.frame_width, text.frame_padding, spatium_value, text.blocks.size(), text.bbox,
                          text.frame, text.bbox);
        Shape framed_shape;
        framed_shape.add(text.bbox, ctx_owner, text.element_type, false, text.visible);
        text.shape = loia::move(framed_shape);
    } else {
        text.frame = RectF();
    }

    if (!engrave::base::real_is_null(text.text_angle)) {
        Transform t;
        t.rotate(text.text_angle);
        text.shape.transform(t);
        text.bbox = text.shape.bbox();
    }

    if (apply_default_pos) {
        const OffsetSids offsets = text_style(text.text_style_type)->offset_sids;
        const Sid offset_sid = text.place_above() ? offsets.above : offsets.below;
        if (offset_sid != Sid::NOSTYLE) {
            PointF default_pos = ctx_owner->style().value(offset_sid).value<PointF>();
            default_pos *= text.size_spatium_dependent ? spatium_value : ::engrave::score::dpmm;
            text.pos += default_pos;
        }
    }
}

void TextLayout::compute_text_high_res_shape(const TextBase *item, TextBase::LayoutData *ldata) {
    Shape &shape = ldata->high_res_shape.mut_value();
    shape.clear();
    shape.elements().reserve(item->styled_text().size_hint());

    for (const TextBlock &block : ldata->blocks) {
        double y = block.y();
        for (const TextFragment &fragment : block.fragments()) {
            FontMetrics font_metrics = FontMetrics(fragment.font(item));
            double x = fragment.pos.x();
            const loia::usize text_size = fragment.text.size();
            for (const auto step : loia::utf8::codepoints(fragment.text.view())) {
                const loia::String text = engrave::base::text_ops::from_ucs4(step.cp);
                RectF character_bounding_rect = font_metrics.tight_bounding_rect(text);
                character_bounding_rect.translate(x, y);
                shape.add(character_bounding_rect, item);
                if (step.pos + step.len < text_size) {
                    x += font_metrics.horizontal_advance(text);
                }
            }
        }
    }

    ldata->high_res_shape = shape;
}

Shape TextLayout::compute_value_text_high_res_shape(const EngravingItem *ctx_owner, const ValueTextData &text) {
    Shape shape;
    if (!ctx_owner) {
        return shape;
    }
    const ValueTextFontParams params = text.font_params(ctx_owner);
    shape.elements().reserve(text.content.size_hint());

    for (const TextBlock &block : text.blocks) {
        double y = block.y();
        for (const TextFragment &fragment : block.fragments()) {
            FontMetrics font_metrics = FontMetrics(fragment.font(params));
            double x = fragment.pos.x();
            const loia::usize text_size = fragment.text.size();
            for (const auto step : loia::utf8::codepoints(fragment.text.view())) {
                const loia::String ch = engrave::base::text_ops::from_ucs4(step.cp);
                RectF character_bounding_rect = font_metrics.tight_bounding_rect(ch);
                character_bounding_rect.translate(x, y);
                shape.add(character_bounding_rect, ctx_owner, text.element_type, false, text.visible);
                if (step.pos + step.len < text_size) {
                    x += font_metrics.horizontal_advance(ch);
                }
            }
        }
    }

    if (!engrave::base::real_is_null(text.text_angle)) {
        Transform t;
        t.rotate(text.text_angle);
        shape.transform(t);
    }

    return shape;
}

void TextLayout::text_horizontal_layout(const TextBase *item, Shape &shape, double max_block_width, TextBase::LayoutData *ldata) {
    double left_margin = 0.0;
    double layout_width = 0;
    const EngravingItem *parent = item->layout_parent();
    if (parent && item->layout_to_parent_width()) {
        layout_width = parent->ldata()->is_set_bbox() ? parent->width() : 0.0;
        switch (parent->type()) {
            case ElementType::HBOX:
            case ElementType::VBOX:
            case ElementType::TBOX: {
                const Box *b = to_box(parent);
                layout_width -= ((b->left_margin() + b->right_margin()) * ::engrave::score::dpmm);
                left_margin = b->left_margin() * ::engrave::score::dpmm;
            } break;
            case ElementType::PAGE: {
                const Page *p = to_page(parent);
                layout_width -= (p->lm() + p->rm());
                left_margin = p->lm();
            } break;
                break;
            default: ASSERT_X("Lay out to parent width only valid for items with page or frame as parent");
        }
    } else if (item->position_relative_to_notehead_rest()) {
        // For items aligned to notehead/rests
        double mag = item->staff() ? item->staff()->staff_mag(item) : 1.0;
        layout_width = item->sym_width(SymId::NOTEHEAD_BLACK) * mag;
    }

    // Position and alignment
    for (loia::usize i = 0; i < ldata->blocks.size(); ++i) {
        TextBlock &text_block = ldata->blocks[i];
        double x_adj = left_margin - text_block.bounding_rect().left();

        // Set position relative to reference point
        AlignH position = ldata->position.value_or(item->position());
        if (position == AlignH::HCENTER) {
            x_adj += (layout_width - max_block_width) * .5;
        } else if (position == AlignH::RIGHT) {
            x_adj += layout_width - max_block_width;
        }

        double diff = max_block_width - text_block.bounding_rect().width();
        if (engrave::base::real_is_null(diff)) {
            // This is the longest line, don't align
            for (TextFragment &f : text_block.fragments()) {
                f.pos.rx() += x_adj;
            }
            text_block.shape().translate(PointF(x_adj, 0.0));
            shape.add(text_block.shape().translated(PointF(0.0, text_block.y())));
            continue;
        }

        // Align relative to the longest line
        AlignH align_h = item->align().horizontal;
        if (align_h == AlignH::HCENTER) {
            x_adj += diff * 0.5;
        } else if (align_h == AlignH::RIGHT) {
            x_adj += diff;
        } else if (align_h == AlignH::JUSTIFY) {
            // Don't justify final line
            if (i != ldata->blocks.size() - 1) {
                justify_line(font_params_for(item), &text_block, max_block_width);
            }
        }

        for (TextFragment &fragment : text_block.fragments()) {
            fragment.pos.rx() += x_adj;
        }
        text_block.shape().translate(PointF(x_adj, 0.0));
        shape.add(text_block.shape().translated(PointF(0.0, text_block.y())));
    }
}

void TextLayout::justify_line(const ValueTextFontParams &params, TextBlock *text_block, double max_block_width) {
    struct SubFragment {
        loia::String text;
        CharFormat format;
        double width;
    };

    loia::Vec<SubFragment> subfrags;
    for (const TextFragment &f : text_block->fragments()) {
        loia::String current;
        FontMetrics fm(f.font(params));
        for (const auto step : loia::utf8::codepoints(f.text.view())) {
            engrave::base::text_ops::append_char(current, step.cp);
            if (engrave::base::text_ops::is_unicode_space(step.cp)) {
                double w = fm.width(current);
                subfrags.push_back({current, f.format, w});
                current.clear();
            }
        }
        if (!current.empty()) {
            double w = fm.width(current);
            subfrags.push_back({current, f.format, w});
        }
    }

    int num_spaces = 0;
    double text_width = 0;
    for (const SubFragment &sf : subfrags) {
        num_spaces++;
        text_width += sf.width; // accumulate text width
    }
    num_spaces--;
    double space_to_fill = max_block_width - text_width;
    if (num_spaces > 0 && space_to_fill > 0) {
        text_block->fragments().clear();
        double extra_spacing = space_to_fill / num_spaces;
        double x = 0.0;
        for (const SubFragment &sf : subfrags) {
            TextFragment frag;
            frag.text = sf.text;
            frag.format = sf.format;
            frag.pos.rx() = x;
            text_block->fragments().push_back(frag);
            x += sf.width + extra_spacing;
        }
    }
}

void TextLayout::layout_text_block(TextBlock *item, const TextBase *t) {
    TextFragments &fragments = item->fragments();
    Shape &shape = item->shape();
    shape.clear();
    double x = 0.0;
    double line_spacing = 0.0;

    if (fragments.empty()) {
        FontMetrics fm = t->font_metrics();
        shape.add(RectF(0.0, -fm.ascent(), 1.0, fm.ascent()), t);
        line_spacing = fm.line_spacing();
    } else if (fragments.size() == 1 && fragments.front().text.empty()) {
        TextFragment &f = fragments.front();
        f.pos.set_x(x);
        Font font = f.font(t);
        substitute_music_font(font, f.calculated_font_size(t));
        FontMetrics fm(font);
        if (f.format.valign() != VerticalAlignment::ALIGN_NORMAL) {
            double voffset = fm.x_height() / ::engrave::score::subscript_size; // use original height
            if (f.format.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT) {
                voffset *= ::engrave::score::subscript_offset;
            } else {
                voffset *= ::engrave::score::superscript_offset;
            }

            f.pos.set_y(voffset);
        } else {
            f.pos.set_y(0.0);
        }

        RectF temp(0.0, -fm.ascent(), 1.0, fm.ascent());
        shape.add(temp, t);
        line_spacing = loia::max(line_spacing, fm.line_spacing());
    } else {
        for (loia::usize idx = 0; idx < fragments.size(); ++idx) {
            TextFragment &f = fragments[idx];
            f.pos.set_x(x);
            Font fragment_font = f.font(t);
            FontMetrics fm(fragment_font);
            if (f.format.valign() != VerticalAlignment::ALIGN_NORMAL) {
                double voffset = fm.x_height() / ::engrave::score::subscript_size; // use original height
                if (f.format.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT) {
                    voffset *= ::engrave::score::subscript_offset;
                } else {
                    voffset *= ::engrave::score::superscript_offset;
                }
                f.pos.set_y(voffset);
            } else {
                f.pos.set_y(0.0);
            }

            // Optimization: don't calculate character position
            // for the next fragment if there is no next fragment
            if (idx + 1 < fragments.size()) {
                const double w = fm.width(f.text);
                x += w;
            }

            double y_offset = music_symbol_base_line_adjust(item, t, f, idx);
            f.pos.ry() -= y_offset;

            RectF text_b_rect = fm.tight_bounding_rect(f.text).translated(f.pos);
            bool use_dynamic_sym_shape = fragment_font.type() == Font::Type::MUSIC_SYMBOL && t->is_dynamic();
            if (use_dynamic_sym_shape) {
                const Dynamic *dyn = to_dynamic(t);
                SymId sym_id = TConv::sym_id(dyn->dynamic_type());
                if (sym_id != SymId::NO_SYM) {
                    shape.add(dyn->sym_shape_with_cutouts(sym_id).translated(f.pos));
                } else {
                    shape.add(text_b_rect, t);
                }
            } else {
                shape.add(text_b_rect, t);
            }
            if (fragment_font.type() == Font::Type::MUSIC_SYMBOL || fragment_font.type() == Font::Type::MUSIC_SYMBOL_TEXT) {
                // SEMI-HACK: Music fonts can have huge linespacing because of tall symbols, so instead of using the
                // font linespacing value we just use the height of the individual fragment with some added margin

                line_spacing = loia::max(line_spacing, 1.25 * (shape.bbox().height() - shape.bbox().bottom()) + y_offset);
            } else {
                line_spacing = loia::max(line_spacing, fm.line_spacing());
            }
        }
    }

    // Apply style/custom line spacing
    line_spacing *= t->text_line_spacing();
    item->set_line_spacing(line_spacing);
}

void TextLayout::substitute_music_font(Font &font, double size) {
    if (font.type() == Font::Type::MUSIC_SYMBOL) {
        loia::String text_font_id(font.family().id() + loia::String(" Text"));
        font.set_family(text_font_id, Font::Type::MUSIC_SYMBOL_TEXT);
        font.set_point_size_f(size);
    } else if (font.type() == Font::Type::MUSIC_SYMBOL_TEXT) {
        font.set_point_size_f(size);
    }
}

double TextLayout::music_symbol_base_line_adjust(const TextBlock *block, const TextBase *t, const TextFragment &f, loia::usize idx) {
    Font fragment_font = f.font(t);
    FontMetrics fm(fragment_font);
    const bool adjust_symbol = fragment_font.type() == Font::Type::MUSIC_SYMBOL_TEXT && t->is_marker();
    if (!adjust_symbol) {
        return 0.0;
    }

    // Align the x-height of the coda symbol to half the x-height of the surrounding text
    Font ref_font;
    if (block->fragments().size() == 1) {
        ref_font = t->font();
    } else {
        const TextFragment &ref_fragment = idx > 0 ? block->fragments()[idx - 1] : block->fragments()[idx + 1];
        ref_font = ref_fragment.font(t);
    }
    FontMetrics ref_fm(ref_font);

    const double middle = (fm.tight_bounding_rect(f.text).height() / 2) - fm.tight_bounding_rect(f.text).bottom();
    const double ref_x_height = ref_fm.cap_height() / 2;
    return ref_x_height - middle;
}
