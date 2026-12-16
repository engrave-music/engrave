module;
#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;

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

using namespace engrave::base::draw;
using namespace engrave::score;

namespace engrave::score {
//    see: http://en.wikipedia.org/wiki/File:Dynamic's_Note_Velocity.svg

// variant with ligatures, works for both emmentaler and bravura:
const loia::Vec<Dyn> Dynamic::dyn_list = loia::Vec<Dyn>::of(
    // dynamic:
    Dyn{DynamicType::OTHER, -1, 0, true}, Dyn{DynamicType::PPPPPP, 1, 0, false}, Dyn{DynamicType::PPPPP, 5, 0, false},
    Dyn{DynamicType::PPPP, 10, 0, false}, Dyn{DynamicType::PPP, 16, 0, false}, Dyn{DynamicType::PP, 33, 0, false},
    Dyn{DynamicType::P, 49, 0, false},

    Dyn{DynamicType::MP, 64, 0, false}, Dyn{DynamicType::MF, 80, 0, false},

    Dyn{DynamicType::F, 96, 0, false}, Dyn{DynamicType::FF, 112, 0, false}, Dyn{DynamicType::FFF, 126, 0, false},
    Dyn{DynamicType::FFFF, 127, 0, false}, Dyn{DynamicType::FFFFF, 127, 0, false}, Dyn{DynamicType::FFFFFF, 127, 0, false},

    Dyn{DynamicType::FP, 96, -47, true}, Dyn{DynamicType::PF, 49, 47, true},

    Dyn{DynamicType::SF, 112, -18, true}, Dyn{DynamicType::SFZ, 112, -18, true}, Dyn{DynamicType::SFF, 126, -18, true},
    Dyn{DynamicType::SFFZ, 126, -18, true}, Dyn{DynamicType::SFFF, 127, -18, true}, Dyn{DynamicType::SFFFZ, 127, -18, true},
    Dyn{DynamicType::SFP, 112, -47, true}, Dyn{DynamicType::SFPP, 112, -79, true},

    Dyn{DynamicType::RFZ, 112, -18, true}, Dyn{DynamicType::RF, 112, -18, true}, Dyn{DynamicType::FZ, 112, -18, true},

    Dyn{DynamicType::M, 96, -16, true}, Dyn{DynamicType::R, 112, -18, true}, Dyn{DynamicType::S, 112, -18, true},
    Dyn{DynamicType::Z, 80, 0, true}, Dyn{DynamicType::N, 49, -48, true});

static const ElementStyle dynamics_style = ElementStyle::of(StyledProperty{Sid::DYNAMICS_MIN_DISTANCE, Pid::MIN_DISTANCE},
                                                            StyledProperty{Sid::AVOID_BAR_LINES, Pid::AVOID_BARLINES},
                                                            StyledProperty{Sid::CENTER_ON_NOTEHEAD, Pid::CENTER_ON_NOTEHEAD});

Dynamic::Dynamic(DummyParentOr<Segment> parent) : TextBase(ElementType::DYNAMIC, parent, TextStyleType::DYNAMICS, ElementFlag::ON_STAFF) {
    velocity_ = -1;
    dynamic_type_ = DynamicType::OTHER;
    change_in_velocity_ = 128;
    vel_change_speed_ = DynamicSpeed::NORMAL;
    init_element_style(&::engrave::score::dynamics_style);
}

Dynamic::Dynamic(const Dynamic &d) : TextBase(d) {
    dynamic_type_ = d.dynamic_type_;
    velocity_ = d.velocity_;
    change_in_velocity_ = d.change_in_velocity_;
    vel_change_speed_ = d.vel_change_speed_;
    avoid_bar_lines_value = d.avoid_bar_lines_value;
    center_on_notehead_value = d.center_on_notehead_value;
    if (is_tx_snapshot_active()) {
        play_dynamic_ = d.play_dynamic_;
        left_drag_offset_ = d.left_drag_offset_;
        right_drag_offset_ = d.right_drag_offset_;
    }
}

int Dynamic::velocity() const { return velocity_ <= 0 ? ::engrave::score::Dynamic::dyn_list[int(dynamic_type())].velocity : velocity_; }

int Dynamic::change_in_velocity() const {
    return change_in_velocity_ >= 128 ? ::engrave::score::Dynamic::dyn_list[int(dynamic_type())].change_in_velocity : change_in_velocity_;
}

void Dynamic::set_change_in_velocity(int val) {
    before_write();
    if (::engrave::score::Dynamic::dyn_list[int(dynamic_type())].change_in_velocity == val) {
        change_in_velocity_ = 128;
    } else {
        change_in_velocity_ = val;
    }
}

//    the time over which the velocity change occurs

Fraction Dynamic::velocity_change_length(BeatsPerSecond tempo) const {
    if (change_in_velocity() == 0) {
        return Fraction::from_ticks(0);
    }

    double ratio = tempo.val / Constants::default_tempo.val;
    double speed_mult;
    switch (vel_change_speed()) {
        case DynamicSpeed::SLOW: speed_mult = 1.3; break;
        case DynamicSpeed::FAST: speed_mult = 0.5; break;
        case DynamicSpeed::NORMAL:
        default: speed_mult = 0.8; break;
    }

    return Fraction::from_ticks(int(ratio * (speed_mult * double(Constants::division))));
}

bool Dynamic::is_velocity_change_available() const {
    switch (dynamic_type()) {
        case DynamicType::FP:
        case DynamicType::SF:
        case DynamicType::SFZ:
        case DynamicType::SFF:
        case DynamicType::SFFZ:
        case DynamicType::SFFF:
        case DynamicType::SFFFZ:
        case DynamicType::SFP:
        case DynamicType::SFPP:
        case DynamicType::RFZ:
        case DynamicType::RF:
        case DynamicType::FZ:
        case DynamicType::M:
        case DynamicType::R:
        case DynamicType::S: return true;
        default: return false;
    }
}

static constexpr loia::Pair<char, SymId> dynamic_letters[] = {
    {'p', SymId::DYNAMIC_PIANO},     {'m', SymId::DYNAMIC_MEZZO}, {'f', SymId::DYNAMIC_FORTE}, {'r', SymId::DYNAMIC_RINFORZANDO},
    {'s', SymId::DYNAMIC_SFORZANDO}, {'z', SymId::DYNAMIC_Z},     {'n', SymId::DYNAMIC_NIENTE}};

SymId Dynamic::letter_symbol(char letter) {
    for (const auto &[ch, id] : dynamic_letters)
        if (letter == ch) return id;
    return SymId::NO_SYM;
}

char Dynamic::symbol_letter(SymId symbol) {
    for (const auto &[ch, id] : dynamic_letters)
        if (symbol == id) return ch;
    return 0;
}

StyledText Dynamic::dynamic_text(DynamicType type) {
    StyledText result;
    if (type != DynamicType::OTHER) {
        for (char ch : TConv::to_xml(type)) result.append_symbol(letter_symbol(ch));
    }
    return result;
}

void Dynamic::set_dynamic_type(const loia::String &tag) {
    before_write();
    set_dynamic_text(parse_rich_text_xml(tag.view()));
}

void Dynamic::set_dynamic_text(StyledText text) {
    before_write();
    set_dynamic_type(classify(text));
    set_styled_text(loia::move(text));
}

void Dynamic::set_plain_text_impl(PlainText text) {
    before_write();
    TextBase::set_plain_text_impl(text);
}

// Literal angle-bracket spans in MusicXML prose, including paired elements
// spanning across newline breaks, must never be interpreted as dynamic letters.
static bool has_closing_tag_after(loia::Span<const TextRun> runs, loia::usize run_idx, loia::usize pos, loia::StrView tag_name) {
    const loia::String needle = loia::String("</") + tag_name + ">";
    const auto matches_from = [&](loia::StrView text, loia::usize start) { return text.find(needle.view(), start).has_value(); };
    if (run_idx < runs.size() && runs[run_idx].kind == TextRunKind::TEXT && matches_from(runs[run_idx].text.view(), pos)) return true;
    for (loia::usize j = run_idx + 1; j < runs.size(); ++j) {
        if (runs[j].kind == TextRunKind::TEXT && matches_from(runs[j].text.view(), 0)) return true;
    }
    return false;
}

static bool has_closing_tag_after_plain(loia::StrView text, loia::usize pos, loia::StrView tag_name) {
    const loia::String needle = loia::String("</") + tag_name + ">";
    return text.find(needle.view(), pos).has_value();
}

static bool is_tag_name_start(char c) noexcept {
    const unsigned char uc = static_cast<unsigned char>(c);
    return (uc >= 'A' && uc <= 'Z') || (uc >= 'a' && uc <= 'z') || uc == '_';
}

static DynamicType classify_prose_run(StyledText &content, loia::usize index, loia::StrView text, loia::Vec<loia::String> &open,
                                      loia::Span<const TextRun> all_runs, bool plain_mode) {
    constexpr loia::StrView letters = "fmnprsz";
    const auto word = [](char c) { return engrave::base::text_ops::is_word_char(static_cast<unsigned char>(c)); };
    for (loia::usize i = 0; i < text.size();) {
        if (text[i] == '<') {
            if (auto end = text.find('>', i + 1)) {
                auto tag = text.substr(i + 1, *end - i - 1);
                const bool closing = tag.starts_with('/');
                if (closing) tag.remove_prefix(1);
                const auto name = tag.substr(0, tag.find_first_of(" /\t\r\n").value_or(tag.size()));
                if (!name.empty() && is_tag_name_start(name.front())) {
                    if (closing) {
                        if (!open.empty() && open.back().view() == name) open.pop_back();
                    } else if (!tag.ends_with('/')) {
                        const bool has_close = plain_mode ? has_closing_tag_after_plain(text, *end + 1, name) :
                                                            has_closing_tag_after(all_runs, index, *end + 1, name);
                        if (has_close) open.emplace_back(name);
                    }
                    i = *end + 1;
                    continue;
                }
            }
        }
        if (!open.empty() || !letters.contains(text[i]) || (i && word(text[i - 1]))) {
            ++i;
            continue;
        }
        const auto start = i;
        i = text.find_first_not_of(letters, start).value_or(text.size());
        const bool followed_by_angle = !plain_mode && index + 1 < all_runs.size() && all_runs[index + 1].kind == TextRunKind::TEXT &&
                                       all_runs[index + 1].text.starts_with('>');
        if (i < text.size() ? (word(text[i]) || text[i] == '>') : followed_by_angle) continue;
        const auto candidate = text.substr(start, i - start);
        const auto type = TConv::from_xml(candidate, DynamicType::OTHER);
        if (type == DynamicType::OTHER) continue;
        loia::Vec<SymId> symbols;
        for (char ch : candidate) symbols.push_back(Dynamic::letter_symbol(ch));
        content.replace_with_symbols(index, start, i - start, symbols.as_span());
        return type;
    }
    return DynamicType::OTHER;
}

// The first complete dynamic word or contiguous symbol group determines playback.
DynamicType Dynamic::classify(StyledText &text) {
    loia::Vec<loia::String> open;
    if (text.is_plain()) return classify_prose_run(text, 0, text.plain_view(), open, {}, true);
    const auto runs = text.runs();
    for (loia::usize i = 0; i < runs.size();) {
        if (runs[i].kind == TextRunKind::SYMBOL) {
            open.clear();
            loia::String letters;
            bool valid = true;
            while (i < runs.size() && runs[i].kind == TextRunKind::SYMBOL) {
                const char letter = symbol_letter(runs[i++].symbol);
                if (letter)
                    letters.push_back(letter);
                else if (valid && runs[i - 1].symbol == SymId::DYNAMIC_COMBINED_SEPARATOR_HYPHEN) {
                    // A range starts at the first dynamic's velocity, including when
                    // the separator is an explicit SMuFL glyph on re-import.
                    const auto type = TConv::from_xml(letters.view(), DynamicType::OTHER);
                    if (type != DynamicType::OTHER) return type;
                    valid = false;
                } else
                    valid = false;
            }
            if (valid) {
                const auto type = TConv::from_xml(letters.view(), DynamicType::OTHER);
                if (type != DynamicType::OTHER) return type;
            }
        } else {
            if (runs[i].kind == TextRunKind::TEXT) {
                const auto type = classify_prose_run(text, i, runs[i].text.view(), open, runs, false);
                if (type != DynamicType::OTHER) return type;
            }
            ++i;
        }
    }
    return DynamicType::OTHER;
}

Expression *Dynamic::snapped_expression() {
    const SnapNode sa = ldata()->snapped_after();
    return sa.item && !sa.is_segment() && sa.item->is_expression() ? to_expression(sa.resolve_for_edit(*score())) : nullptr;
}

SnapNode Dynamic::find_snap_before_hairpin_across_system_break() const {
    /* Normally it is the hairpin which looks for a snappable dynamic. Except if this dynamic
     * is on the first beat of next system, in which case it needs to look back for a hairpin. */
    Segment *seg = segment();
    Measure *measure = seg ? seg->measure() : nullptr;
    System *system = measure ? measure->system() : nullptr;
    bool is_on_first_beat_of_system = system && system->first_measure() == measure && seg->rtick().is_zero();
    if (!is_on_first_beat_of_system) {
        return {};
    }

    Measure *prev_measure = measure->prev_measure();
    System *prev_system = prev_measure ? prev_measure->system() : nullptr;
    if (!prev_system) {
        return {};
    }

    for (const System::SpannerSegmentRef &ref : prev_system->segment_refs()) {
        if (!ref.spanner || !ref.spanner->is_hairpin()) {
            continue;
        }
        const Hairpin *hp = to_hairpin(ref.spanner);
        const TextLineBaseSegmentData *hp_seg = hp->text_line_segment_at(ref.seg_idx);
        if (!hp_seg || hp_seg->track != track() || hp->tick2() != tick()) {
            continue;
        }
        if (hp->find_element_to_snap_after(hp_seg->placement).item == this) {
            return SnapNode{hp, ref.seg_idx};
        }
    }

    return {};
}

int Dynamic::dynamic_velocity(DynamicType t) { return ::engrave::score::Dynamic::dyn_list[int(t)].velocity; }

void Dynamic::reset_impl() {
    before_write();
    reset_property_linked(Pid::DIRECTION);
    reset_property_linked(Pid::CENTER_BETWEEN_STAVES);
    TextBase::reset_impl();
    Expression *snapped_exp = snapped_expression();
    if (snapped_exp && !snapped_exp->offset().is_null()) {
        snapped_exp->reset();
    }
}

PropertyValue Dynamic::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::DYNAMIC_TYPE: return dynamic_type_;
        case Pid::VELOCITY: return velocity();
        case Pid::VELO_CHANGE:
            if (is_velocity_change_available()) {
                return change_in_velocity();
            } else {
                return PropertyValue();
            }
        case Pid::VELO_CHANGE_SPEED: return vel_change_speed_;
        case Pid::AVOID_BARLINES: return avoid_bar_lines();
        case Pid::CENTER_ON_NOTEHEAD: return center_on_notehead_value;
        case Pid::PLAY: return play_dynamic();
        case Pid::ANCHOR_TO_END_OF_PREVIOUS: return anchor_to_end_of_previous();
        default: return TextBase::get_property_impl(property_id);
    }
}

bool Dynamic::set_property_impl(Pid property_id, const PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::DYNAMIC_TYPE:
            if (v.type() == PType::DYNAMIC_TYPE) {
                set_dynamic_type(v.value<DynamicType>());
                break;
            }
            set_dynamic_type(v.value<loia::String>());
            break;
        case Pid::VELOCITY: velocity_ = v.to_int(); break;
        case Pid::VELO_CHANGE:
            if (is_velocity_change_available()) {
                set_change_in_velocity(v.to_int());
            }
            break;
        case Pid::VELO_CHANGE_SPEED: vel_change_speed_ = v.value<DynamicSpeed>(); break;
        case Pid::AVOID_BARLINES: set_avoid_bar_lines(v.to_bool()); break;
        case Pid::CENTER_ON_NOTEHEAD: center_on_notehead_value = v.to_bool(); break;
        case Pid::PLAY: set_play_dynamic(v.to_bool()); break;
        case Pid::ANCHOR_TO_END_OF_PREVIOUS: set_anchor_to_end_of_previous(v.to_bool()); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

PropertyValue Dynamic::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return TextStyleType::DYNAMICS;
        case Pid::VELOCITY: return -1;
        case Pid::VELO_CHANGE:
            if (is_velocity_change_available()) {
                return ::engrave::score::Dynamic::dyn_list[int(dynamic_type())].change_in_velocity;
            } else {
                return PropertyValue();
            }
        case Pid::VELO_CHANGE_SPEED: return DynamicSpeed::NORMAL;
        case Pid::PLAY: return true;
        case Pid::ANCHOR_TO_END_OF_PREVIOUS: return false;
        default: return TextBase::property_default_impl(id);
    }
}

Sid Dynamic::get_property_style_impl(Pid pid) const {
    switch (pid) {
        case Pid::PLACEMENT: return Sid::DYNAMICS_PLACEMENT;
        default: return TextBase::get_property_style_impl(pid);
    }
}

} // namespace engrave::score

Hairpin *Dynamic::left_hairpin() const { return has_layout_data() ? resolve(ldata()->left_hairpin) : nullptr; }

Hairpin *Dynamic::right_hairpin() const { return has_layout_data() ? resolve(ldata()->right_hairpin) : nullptr; }

HairpinId Dynamic::left_hairpin_id() const { return has_layout_data() ? ldata()->left_hairpin : HairpinId{}; }

HairpinId Dynamic::right_hairpin_id() const { return has_layout_data() ? ldata()->right_hairpin : HairpinId{}; }

bool Dynamic::has_left_grip() const {
    if (segment()->tick().is_zero()) {
        return false; // Don't show the left grip for the leftmost dynamic with tick zero
    }
    return left_hairpin() == nullptr;
}

bool Dynamic::has_right_grip() const { return right_hairpin() == nullptr; }

void Dynamic::find_adjacent_hairpins() {
    LayoutData *ld = mutldata();
    ld->left_hairpin = {};
    ld->right_hairpin = {};

    const Fraction tick = segment()->tick();
    const int int_tick = tick.ticks();

    const auto &spanners = score()->spanner_map().find_overlapping(int_tick - 1, int_tick + 1);
    for (auto i : spanners) {
        Spanner *sp = i.value;
        if (sp->track() == track() && sp->is_hairpin()) {
            Hairpin *hp = to_hairpin(sp);
            if (hp->tick() == tick) {
                ld->right_hairpin = EngravingObject::dom_handle(hp);
            } else if (hp->tick2() == tick) {
                ld->left_hairpin = EngravingObject::dom_handle(hp);
            }
        }
    }
}

Shape Dynamic::sym_shape_with_cutouts_impl(SymId id) const {
    const Staff *stf = staff();
    double staff_mag = stf ? stf->staff_mag(tick()) : 1.0;
    Shape shape = score()->engraving_font()->shape_with_cutouts(id, mag_s() * staff_mag * symbol_scale());
    for (ShapeElement &element : shape.elements()) {
        element.set_item(this);
    }

    return shape;
}

Dyn Dynamic::dyn_info(DynamicType type) { return ::engrave::score::Dynamic::dyn_list[static_cast<int>(type)]; }
