module engrave.engraving.dom:impl_valuetext;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :text;
import :staff;
import :parts;
import :page_layout;
import :score;

/* SPDX-License-Identifier: GPL-3.0-only */

using namespace engrave::base::draw;

namespace engrave::score {
CharFormat ValueTextData::base_format() const {
    CharFormat fmt;
    fmt.set_style(font_style);
    fmt.set_valign(valign);
    fmt.set_font_size(font_size);
    fmt.set_font_family(family);
    return fmt;
}

double ValueTextData::resolved_spatium(const EngravingItem *ctx_owner) const {
    if (!ctx_owner) {
        return 1.0;
    }
    if (ctx_owner->system_flag() || (track == engrave::base::nidx && element_type == ElementType::GUITAR_BEND_TEXT)) {
        return ctx_owner->style().spatium();
    }
    const Score *sc = ctx_owner->score();
    if (sc && track != engrave::base::nidx) {
        if (const Staff *st = sc->staff(track2staff(track))) {
            return st->spatium(ctx_owner->tick());
        }
    }
    return ctx_owner->spatium();
}

ValueTextFontParams ValueTextData::font_params(const EngravingItem *ctx_owner) const {
    const double sp = resolved_spatium(ctx_owner);
    const double def_sp = ctx_owner ? ctx_owner->default_spatium() : 1.0;
    return ValueTextFontParams{
        .score = ctx_owner ? ctx_owner->score() : nullptr,
        .spatium_scaling = def_sp > 0.0 ? (sp / def_sp) : 1.0,
        .mag = mag,
        .symbol_scale = symbol_scale,
        .symbol_size = symbol_size,
        .has_symbol_scale = has_symbol_scale,
        .size_spatium_dependent = size_spatium_dependent,
    };
}

Font ValueTextData::base_font(const EngravingItem *ctx_owner) const {
    double m = font_size;
    if (size_spatium_dependent && ctx_owner) {
        m *= resolved_spatium(ctx_owner) / ctx_owner->default_spatium();
    }
    Font f(family, Font::Type::UNKNOWN);
    f.set_point_size_f(m);
    f.set_bold(bool(font_style & FontStyle::BOLD));
    f.set_italic(bool(font_style & FontStyle::ITALIC));
    if (bool(font_style & FontStyle::UNDERLINE)) {
        f.set_underline(true);
    }
    if (bool(font_style & FontStyle::STRIKE)) {
        f.set_strike(true);
    }
    return f;
}
} // namespace engrave::score
