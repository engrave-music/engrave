module engrave.score.dom:impl_harppedaldiagram;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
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
import :slurs;
import :notation;
import :parts;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

// Position of separator character in diagram
static constexpr loia::usize separator_idx = 3;

static loia::String harp_string_type_to_string(HarpStringType type) {
    switch (type) {
        case HarpStringType::A: return loia::String("A");
        case HarpStringType::B: return loia::String("B");
        case HarpStringType::C: return loia::String("C");
        case HarpStringType::D: return loia::String("D");
        case HarpStringType::E: return loia::String("E");
        case HarpStringType::F: return loia::String("F");
        case HarpStringType::G: return loia::String("G");
    }
    return loia::String();
}

static const ElementStyle harp_pedal_diagram_style =
    ElementStyle::of(StyledProperty{Sid::HARP_PEDAL_DIAGRAM_PLACEMENT, Pid::PLACEMENT},
                     StyledProperty{Sid::HARP_PEDAL_DIAGRAM_MIN_DISTANCE, Pid::MIN_DISTANCE});

static const ElementStyle harp_pedal_text_diagram_style =
    ElementStyle::of(StyledProperty{Sid::HARP_PEDAL_TEXT_DIAGRAM_PLACEMENT, Pid::PLACEMENT},
                     StyledProperty{Sid::HARP_PEDAL_TEXT_DIAGRAM_MIN_DISTANCE, Pid::MIN_DISTANCE});

static int harp_string_to_step(HarpStringType type) {
    switch (type) {
        case HarpStringType::C: return 0;
        case HarpStringType::D: return 1;
        case HarpStringType::E: return 2;
        case HarpStringType::F: return 3;
        case HarpStringType::G: return 4;
        case HarpStringType::A: return 5;
        case HarpStringType::B: return 6;
    }
    return -1;
}

static bool pedal_position_to_accidental(PedalPosition pos, AccidentalVal &out) {
    switch (pos) {
        case PedalPosition::FLAT: out = AccidentalVal::FLAT; return true;
        case PedalPosition::NATURAL: out = AccidentalVal::NATURAL; return true;
        case PedalPosition::SHARP: out = AccidentalVal::SHARP; return true;
        case PedalPosition::UNSET: return false;
    }
    return false;
}

void HarpPedalDiagram::set_playable_tpcs() {
    before_write();
    loia::FlatSet<int> playable_tpcs;
    for (loia::usize i = 0; i < pedal_state_.size(); i++) {
        const int string_step = harp_string_to_step(HarpStringType(i));
        AccidentalVal accidental_val = AccidentalVal::NATURAL;
        if (string_step < 0 || !pedal_position_to_accidental(pedal_state_[i], accidental_val)) {
            continue;
        }
        int res_tpc = step2tpc(string_step, accidental_val);
        playable_tpcs.insert(res_tpc);
    }

    playable_tpcs_ = playable_tpcs;
}

HarpPedalDiagram::HarpPedalDiagram(DummyParentOr<Segment> parent)
    : TextBase(ElementType::HARP_DIAGRAM, parent, TextStyleType::HARP_PEDAL_DIAGRAM, ElementFlag::ON_STAFF) {
    init_element_style(&::harp_pedal_diagram_style);
    pedal_state_ = loia::Array<PedalPosition, ::engrave::score::harp_string_no>{
        PedalPosition::NATURAL, PedalPosition::NATURAL, PedalPosition::NATURAL, PedalPosition::NATURAL,
        PedalPosition::NATURAL, PedalPosition::NATURAL, PedalPosition::NATURAL};
    set_playable_tpcs();
}

HarpPedalDiagram::HarpPedalDiagram(const HarpPedalDiagram &h) : TextBase(h) {
    pedal_state_ = h.pedal_state_;
    is_diagram_ = h.is_diagram_;
    if (is_checkpoint_copy_active()) {
        playable_tpcs_ = h.playable_tpcs_;
    } else {
        set_playable_tpcs();
    }
}

void HarpPedalDiagram::set_pedal_state(loia::Array<PedalPosition, ::engrave::score::harp_string_no> state) {
    before_write();
    pedal_state_ = state;
    set_playable_tpcs();
}

void HarpPedalDiagram::set_is_diagram(bool diagram) {
    before_write();
    is_diagram_ = diagram;
    const ElementStyle &style_map = is_diagram_ ? ::harp_pedal_diagram_style : ::harp_pedal_text_diagram_style;

    if (is_diagram_) {
        set_text_style_type(TextStyleType::HARP_PEDAL_DIAGRAM);
    } else {
        set_text_style_type(TextStyleType::HARP_PEDAL_TEXT_DIAGRAM);
    }

    init_element_style(&style_map);
}

void HarpPedalDiagram::set_pedal(HarpStringType harp_string, PedalPosition pedal) {
    before_write();
    const loia::usize idx = static_cast<loia::usize>(harp_string);
    if (idx >= pedal_state_.size() || (pedal != PedalPosition::FLAT && pedal != PedalPosition::NATURAL && pedal != PedalPosition::SHARP)) {
        return;
    }
    pedal_state_[idx] = pedal;
    set_playable_tpcs();
}

StyledText HarpPedalDiagram::diagram_content() const {
    StyledText diagram;
    if (is_diagram_) {
        for (loia::usize idx = 0; idx < pedal_state_.size(); idx++) {
            if (idx == ::separator_idx) {
                // insert separator
                diagram.append_symbol(SymId::HARP_PEDAL_DIVIDER);
            }
            switch (pedal_state_[idx]) {
                case PedalPosition::FLAT: diagram.append_symbol(SymId::HARP_PEDAL_RAISED); break;
                case PedalPosition::NATURAL: diagram.append_symbol(SymId::HARP_PEDAL_CENTERED); break;
                case PedalPosition::SHARP: diagram.append_symbol(SymId::HARP_PEDAL_LOWERED); break;
                case PedalPosition::UNSET: break;
            }
        }
    } else {
        // find difference between pedal state of previous diagram and this one
        // if no previous, the pedals are "unset" meaning the whole diagram will be displayed

        constexpr loia::Array<PedalPosition, ::engrave::score::harp_string_no> init_state = {
            PedalPosition::UNSET, PedalPosition::UNSET, PedalPosition::UNSET, PedalPosition::UNSET,
            PedalPosition::UNSET, PedalPosition::UNSET, PedalPosition::UNSET};
        loia::Array<PedalPosition, ::engrave::score::harp_string_no> prev_state;
        HarpPedalDiagram *prev_diagram = nullptr;
        if (origin_part() && segment()) {
            prev_diagram = origin_part()->prev_harp_diagram(segment()->tick());
        }

        if (prev_diagram != nullptr) {
            // If states are the same work backwards until we find the first difference then calculate from there
            // This ensures the diagram is identical to the previous one
            prev_state = prev_diagram->get_pedal_state();
            while (prev_state == pedal_state_) {
                // if states are the same but previous is a diagram write whole config out
                if (prev_diagram->is_diagram()) {
                    prev_state = init_state;
                    break;
                }
                // Check if there's a diagram before.  If not, start of score and use init state
                prev_diagram = origin_part()->prev_harp_diagram(prev_diagram->segment()->tick());
                if (prev_diagram != nullptr) {
                    prev_state = prev_diagram->get_pedal_state();
                } else {
                    // set to init state and break loop
                    prev_state = init_state;
                    break;
                }
            }
        } else {
            prev_state = init_state;
        }

        StyledText top_line, bottom_line;

        for (loia::usize idx = 0; idx < pedal_state_.size(); idx++) {
            if (pedal_state_[idx] != prev_state[idx]) {
                auto &line = idx < ::separator_idx ? bottom_line : top_line;
                line.append_text(harp_string_type_to_string(HarpStringType(idx)));
                switch (pedal_state_[idx]) {
                    case PedalPosition::FLAT:
                        line.append_symbol(SymId::CSYM_ACCIDENTAL_FLAT);
                        line.append_text(" ");
                        break;
                    case PedalPosition::NATURAL:
                        line.append_symbol(SymId::CSYM_ACCIDENTAL_NATURAL);
                        line.append_text(" ");
                        break;
                    case PedalPosition::SHARP:
                        line.append_symbol(SymId::CSYM_ACCIDENTAL_SHARP);
                        line.append_text(" ");
                        break;
                    case PedalPosition::UNSET: break;
                }
            }
        }
        if (!top_line.empty()) {
            diagram.append(top_line);
            diagram.append_text("\n");
        }
        diagram.append(bottom_line);
    }

    return diagram;
}

void HarpPedalDiagram::update_diagram_text() { change_property(Pid::TEXT, create_diagram_text(), PropertyFlags::STYLED); }

bool HarpPedalDiagram::is_tpc_playable(int tpc) { return playable_tpcs_.find(tpc) != playable_tpcs_.cend(); }

PropertyValue HarpPedalDiagram::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::HARP_IS_DIAGRAM: return is_diagram_;
        default: return TextBase::get_property_impl(property_id);
    }
}

bool HarpPedalDiagram::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::HARP_IS_DIAGRAM: set_is_diagram(v.to_bool()); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
    }
    return true;
}

PropertyValue HarpPedalDiagram::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::HARP_PEDAL_DIAGRAM;
        case Pid::HARP_IS_DIAGRAM: return true;
        default: return TextBase::property_default_impl(id);
    }
}
