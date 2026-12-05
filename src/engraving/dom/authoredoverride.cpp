/* SPDX-License-Identifier: GPL-3.0-only */
#include "authoredoverride.h"

#include <loia/utility.h>

#include "beam.h"
#include "chord.h"
#include "engraving/internal/engravingconfiguration.h" // IWYU pragma: keep
#include "engraving/style/styletypes.h"
#include "engravingitem.h"
#include "guitarbend.h"
#include "hammeronpulloff.h"
#include "line.h"
#include "lyrics.h"
#include "masterscore.h"
#include "note.h"
#include "parenthesis.h"
#include "rest.h"
#include "slurtie.h"
#include "spanner.h"
#include "stafftype.h"
#include "style/style.h"
#include "style/textstyle.h"
#include "symbol.h"
#include "tapping.h"
#include "text.h"
#include "textlinebase.h"
#include "tremolotwochord.h"
#include "tuplet.h"
#include "valuetext.h"

namespace mu::engraving {
namespace {
auto entry_position(auto &entries, AuthoredChildKey key, Pid pid) {
    return std::lower_bound(entries.begin(), entries.end(), loia::Pair(key, pid), [](const auto &entry, const auto &value) {
        return entry.child < value.first || (entry.child == value.first && entry.pid < value.second);
    });
}

auto carrier_position(auto &carriers, AuthoredChildKey key) {
    return std::lower_bound(carriers.begin(), carriers.end(), key, [](const auto &entry, auto value) { return entry.child < value; });
}

bool number_style_property(Pid pid);

bool supported_property(AuthoredChildRole role, Pid pid) {
    if (role == AuthoredChildRole::NONE || pid == Pid::END) return false;
    if (role == AuthoredChildRole::TUPLET_NUMBER && number_style_property(pid)) return false;
    switch (pid) {
        case Pid::GENERATED:
        case Pid::TRACK:
        case Pid::VOICE:
        case Pid::TICK:
        case Pid::STEM_DIRECTION: return false;
        case Pid::SLUR_DIRECTION:
        case Pid::SLUR_STYLE_TYPE:
        case Pid::MASK_SLURTIE: return nested_spanner_role(role);
        case Pid::SPANNER_TICK:
        case Pid::SPANNER_TICKS:
        case Pid::SPANNER_TRACK2: return false;
        case Pid::PLAY: return nested_spanner_role(role);
        case Pid::EXCLUDE_FROM_OTHER_PARTS: return false;
        case Pid::USER_LEN: return role != AuthoredChildRole::STEM; // existing typed owner field
        default: return true;
    }
}

bool number_style_property(Pid pid) {
    switch (pid) {
        case Pid::FONT_FACE:
        case Pid::FONT_SIZE:
        case Pid::FONT_STYLE:
        case Pid::ALIGN:
        case Pid::POSITION:
        case Pid::SIZE_SPATIUM_DEPENDENT: return true;
        default: return false;
    }
}

AuthoredChildKey inferred_key(const EngravingItem &item) {
    auto *parent = item.ownership_parent();
    if (!parent) return {};
    if (parent->is_spanner() && item.is_spanner_segment()) {
        const auto &segments = static_cast<const Spanner *>(parent)->spanner_segments();
        for (size_t i = 0; i < segments.size(); ++i)
            if (segments[i] == &item) {
                const auto key = static_cast<const EngravingItem *>(parent)->authored_child;
                return nested_spanner_role(key.role) ? AuthoredChildKey{key.role, static_cast<uint32_t>(i), 0, 1} :
                                                       AuthoredChildKey{AuthoredChildRole::SPANNER_SEGMENT, static_cast<uint32_t>(i)};
            }
    }
    if (parent->is_tuplet() && static_cast<const Tuplet *>(parent)->number() == &item) return {AuthoredChildRole::TUPLET_NUMBER};

    return {};
}

bool fragment_owner(const EngravingItem &item) { return item.is_beam() || item.type() == ElementType::TREMOLO_TWOCHORD; }

PropertyFlags default_flags(const EngravingItem &item, Pid pid) {
    for (const auto &property : *item.styled_properties())
        if (property.pid == pid) return PropertyFlags::STYLED;
    if (item.is_text_base()) {
        for (const auto &property : *text_style(static_cast<const TextBase &>(item).text_style_type()))
            if (property.pid == pid) return PropertyFlags::STYLED;
    }
    return PropertyFlags::NOSTYLE;
}

bool fixed_spatium_property(Pid pid) {
    return pid == Pid::OFFSET2 || pid == Pid::SLUR_UOFF1 || pid == Pid::SLUR_UOFF2 || pid == Pid::SLUR_UOFF3 || pid == Pid::SLUR_UOFF4 ||
           pid == Pid::BEND_VERTEX_OFF;
}

PropertyValue output_default(const EngravingItem &item, Pid pid) {
    if (pid == Pid::TEXT_STYLE) {
        if (item.authored_child.role == AuthoredChildRole::TUPLET_NUMBER) return TextStyleType::TUPLET;
        if (item.type() == ElementType::GUITAR_BEND_TEXT) return TextStyleType::BEND;
    }
    if (item.is_spanner_segment() && (pid == Pid::AUTOPLACE || pid == Pid::PLACEMENT || pid == Pid::POSITION_LINKED_TO_MASTER ||
                                      pid == Pid::APPEARANCE_LINKED_TO_MASTER))
        return item.ownership_parent()->get_property(pid);
    return item.property_default(pid);
}

double unit_scale(const EngravingItem &item, const AuthoredOverrideEntry &entry) {
    return entry.unit == AuthoredOverrideUnit::SPATIUM    ? item.style().spatium() :
           entry.unit == AuthoredOverrideUnit::MILLIMETRE ? ::mu::engraving::dpmm :
                                                            1.0;
}

PropertyValue effective_value(const EngravingItem &item, const AuthoredOverrideEntry &entry) {
    if (entry.flags == PropertyFlags::STYLED) return item.property_default(entry.pid);
    if (entry.unit == AuthoredOverrideUnit::NATIVE) return entry.value;
    const double scale = unit_scale(item, entry);
    if (property_type(entry.pid) == PType::POINT) return entry.value.value<PointF>() * scale;
    return entry.value.to_double() * scale;
}

void output_flags(EngravingItem &item, Pid pid, PropertyFlags flags) {
    size_t index = 0;
    for (const auto &property : *item.styled_properties()) {
        if (property.pid == pid) {
            item.set_property_flags_at(index, flags);
            return;
        }
        ++index;
    }
    if (item.is_text_base()) {
        for (const auto &property : *text_style(static_cast<const TextBase &>(item).text_style_type())) {
            if (property.pid == pid) {
                item.set_property_flags_at(index, flags);
                return;
            }
            ++index;
        }
    }
}

} // namespace

bool nested_spanner_role(AuthoredChildRole role) {
    return role == AuthoredChildRole::HOLD_LINE || role == AuthoredChildRole::TAPPING_SLUR_ABOVE ||
           role == AuthoredChildRole::TAPPING_SLUR_BELOW;
}

const AuthoredOverrideEntry *AuthoredOverrideTable::find(AuthoredChildKey child, Pid pid) const {
    const auto it = entry_position(entries, child, pid);
    return it != entries.end() && it->child == child && it->pid == pid ? &*it : nullptr;
}

void AuthoredOverrideTable::set(AuthoredOverrideEntry entry) {
    auto it = entry_position(entries, entry.child, entry.pid);
    if (it != entries.end() && it->child == entry.child && it->pid == entry.pid)
        *it = std::move(entry);
    else
        entries.insert(it, std::move(entry));
}

void AuthoredOverrideTable::erase(AuthoredChildKey child, Pid pid) {
    auto it = entry_position(entries, child, pid);
    if (it != entries.end() && it->child == child && it->pid == pid) entries.erase(it);
}

const AuthoredOverrideCarrier *AuthoredOverrideTable::carrier(AuthoredChildKey child) const {
    const auto it = carrier_position(carriers, child);
    return it != carriers.end() && it->child == child ? &*it : nullptr;
}

void AuthoredOverrideTable::set_carrier(AuthoredOverrideCarrier carrier) {
    auto it = carrier_position(carriers, carrier.child);
    if (it != carriers.end() && it->child == carrier.child)
        *it = std::move(carrier);
    else
        carriers.insert(it, std::move(carrier));
}

void AuthoredOverrideTable::erase_carrier(AuthoredChildKey child) {
    auto it = carrier_position(carriers, child);
    if (it != carriers.end() && it->child == child) carriers.erase(it);
}

bool AuthoredOverrideTable::has_entries(AuthoredChildKey child) const {
    auto it = entry_position(entries, child, Pid::SUBTYPE);
    return it != entries.end() && it->child == child;
}

AuthoredOverrideTable *authored_override_table(EngravingItem *owner) {
    if (!owner) return nullptr;
    switch (owner->type()) {
        case ElementType::TAPPING: return &static_cast<Tapping *>(owner)->authored_overrides;
        case ElementType::CHORD: return &static_cast<Chord *>(owner)->authored_overrides;
        case ElementType::NOTE: return &static_cast<Note *>(owner)->authored_overrides;
        case ElementType::MMREST:
        case ElementType::REST: return &static_cast<Rest *>(owner)->authored_overrides;
        case ElementType::TUPLET: return &static_cast<Tuplet *>(owner)->authored_overrides;
        case ElementType::BEAM: return &static_cast<Beam *>(owner)->authored_overrides;
        case ElementType::TREMOLO_TWOCHORD: return &static_cast<TremoloTwoChord *>(owner)->authored_overrides;
        default: return owner->is_spanner() ? &static_cast<Spanner *>(owner)->authored_overrides : nullptr;
    }
}

const AuthoredOverrideTable *authored_override_table(const EngravingItem *owner) {
    return authored_override_table(const_cast<EngravingItem *>(owner));
}

EngravingItem *authored_override_owner(const EngravingItem &item) {
    if (fragment_owner(item) && item.authored_child.role == AuthoredChildRole::NONE) return const_cast<EngravingItem *>(&item);
    auto *parent = item.ownership_parent();
    if (!parent || !parent->is_engraving_item()) return nullptr;
    auto *owner = static_cast<EngravingItem *>(parent);
    if (item.is_spanner_segment() && nested_spanner_role(owner->authored_child.role)) {
        owner = owner->ownership_parent_item();
    } else if (item.authored_child.role == AuthoredChildRole::SEGMENT_TEXT && owner->is_spanner_segment()) {
        owner = static_cast<SpannerSegment *>(owner)->spanner();
    }
    return authored_override_table(owner) ? owner : nullptr;
}

namespace {
bool valid_child_key(const EngravingItem &owner, AuthoredChildKey key) {
    switch (key.role) {
        case AuthoredChildRole::STEM:
        case AuthoredChildRole::HOOK:
        case AuthoredChildRole::STEM_SLASH: return owner.is_chord();
        case AuthoredChildRole::DOT: return owner.is_note() || owner.is_rest();
        case AuthoredChildRole::PAREN_LEFT:
        case AuthoredChildRole::PAREN_RIGHT:
            return owner.is_chord() && key.subordinal == 1 &&
                   (key.ordinal < static_cast<const Chord &>(owner).note_parentheses().size() ||
                    (key.ordinal == UINT32_MAX && authored_override_table(&owner)->carrier(key)));
        case AuthoredChildRole::TUPLET_NUMBER: return owner.is_tuplet();
        case AuthoredChildRole::BEAM_FRAGMENT: return owner.is_beam() || owner.type() == ElementType::TREMOLO_TWOCHORD;
        case AuthoredChildRole::SPANNER_SEGMENT: return owner.is_spanner();
        case AuthoredChildRole::SEGMENT_TEXT: return owner.is_guitar_bend() || owner.is_hammer_on_pull_off();
        case AuthoredChildRole::HOLD_LINE: return owner.is_guitar_bend();
        case AuthoredChildRole::TAPPING_SLUR_ABOVE:
        case AuthoredChildRole::TAPPING_SLUR_BELOW: return owner.is_tapping();
        default: return false;
    }
}

EngravingObject *routed_owner(EngravingItem &owner, AuthoredChildKey key, Pid pid) {
    if (key.role == AuthoredChildRole::STEM && pid == Pid::USER_LEN && owner.is_chord()) return &owner;
    if (key.role == AuthoredChildRole::TUPLET_NUMBER && number_style_property(pid) && owner.is_tuplet()) return &owner;
    if (key.role == AuthoredChildRole::SPANNER_SEGMENT && owner.is_spanner()) {
        const auto &properties = TextLineBase::text_line_base_property_ids();
        if (pid == Pid::TEXT_STYLE || std::find(properties.begin(), properties.end(), pid) != properties.end()) return &owner;
    }
    return nullptr;
}

bool child_spatium_dependent(const EngravingItem &owner, AuthoredChildKey key) {
    if (key.role == AuthoredChildRole::TUPLET_NUMBER && owner.is_tuplet()) return owner.get_property(Pid::SIZE_SPATIUM_DEPENDENT).to_bool();
    if (const auto *table = authored_override_table(&owner))
        if (const auto *entry = table->find(key, Pid::SIZE_SPATIUM_DEPENDENT)) return entry->value.to_bool();
    if (key.role == AuthoredChildRole::SEGMENT_TEXT) {
        const auto *table = authored_override_table(&owner);
        const auto *carrier = table ? table->carrier(key) : nullptr;
        const auto *style = table ? table->find(key, Pid::TEXT_STYLE) : nullptr;
        const auto type = style                                                            ? style->value.value<TextStyleType>() :
                          carrier && carrier->type == ElementType::HAMMER_ON_PULL_OFF_TEXT ? TextStyleType::HAMMER_ON_PULL_OFF :
                                                                                             TextStyleType::BEND;
        for (const auto &property : *text_style(type))
            if (property.pid == Pid::SIZE_SPATIUM_DEPENDENT) return owner.style().style_b(property.sid);
    }
    return true;
}

ElementType carrier_type(const EngravingItem &owner, AuthoredChildKey key) {
    switch (key.role) {
        case AuthoredChildRole::STEM: return ElementType::STEM;
        case AuthoredChildRole::HOOK: return ElementType::HOOK;
        case AuthoredChildRole::STEM_SLASH: return ElementType::STEM_SLASH;
        case AuthoredChildRole::DOT: return ElementType::NOTEDOT;
        case AuthoredChildRole::PAREN_LEFT:
        case AuthoredChildRole::PAREN_RIGHT: return ElementType::PARENTHESIS;
        case AuthoredChildRole::TUPLET_NUMBER: return ElementType::TEXT;
        case AuthoredChildRole::SEGMENT_TEXT:
            return owner.is_guitar_bend() ? ElementType::GUITAR_BEND_TEXT : ElementType::HAMMER_ON_PULL_OFF_TEXT;
        case AuthoredChildRole::HOLD_LINE: return key.subordinal ? ElementType::GUITAR_BEND_HOLD_SEGMENT : ElementType::GUITAR_BEND_HOLD;
        case AuthoredChildRole::TAPPING_SLUR_ABOVE:
        case AuthoredChildRole::TAPPING_SLUR_BELOW:
            return key.subordinal ? ElementType::TAPPING_HALF_SLUR_SEGMENT : ElementType::TAPPING_HALF_SLUR;
        case AuthoredChildRole::SPANNER_SEGMENT: return spanner_segment_type(owner.type());
        default: return ElementType::INVALID;
    }
}

void ensure_source_carrier(EngravingItem &owner, AuthoredOverrideTable &table, AuthoredChildKey key) {
    if (key.role == AuthoredChildRole::BEAM_FRAGMENT) return;
    if (key.role == AuthoredChildRole::SEGMENT_TEXT) ensure_source_carrier(owner, table, {AuthoredChildRole::SPANNER_SEGMENT, key.ordinal});
    if (nested_spanner_role(key.role) && key.subordinal == 1) ensure_source_carrier(owner, table, {key.role});
    if (table.carrier(key)) return;
    if (key.role == AuthoredChildRole::DOT)
        for (uint32_t i = 0; i < key.ordinal; ++i) ensure_source_carrier(owner, table, {AuthoredChildRole::DOT, i});
    table.set_carrier({key, carrier_type(owner, key), owner.master_score()->eid_register()->new_eid(false)});
}
} // namespace

loia::Optional<PropertyValue> child_override(const EngravingItem &owner, AuthoredChildKey key, Pid pid) {
    if (!valid_child_key(owner, key)) return loia::nullopt;
    if (key.role == AuthoredChildRole::STEM && pid == Pid::USER_LEN && owner.is_chord())
        return static_cast<const Chord &>(owner).stem_user_length();
    if (auto *routed = routed_owner(const_cast<EngravingItem &>(owner), key, pid)) return routed->get_property(pid);
    const auto *table = authored_override_table(&owner);
    const auto *entry = table ? table->find(key, pid) : nullptr;
    return entry ? loia::Optional(effective_value(owner, *entry)) : loia::nullopt;
}

bool set_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags) {
    if (!valid_child_key(owner, key)) return false;
    if (key.role == AuthoredChildRole::STEM && pid == Pid::USER_LEN && owner.is_chord()) {
        static_cast<Chord &>(owner).set_stem_user_length(value.value<Spatium>());
        ensure_source_carrier(owner, *authored_override_table(&owner), key);
        owner.trigger_layout();
        return true;
    }
    if (auto *routed = routed_owner(owner, key, pid)) {
        const bool result = routed->set_property(pid, value);
        routed->set_property_flags(pid, flags);
        return result;
    }
    auto *table = authored_override_table(&owner);
    if ((key.role == AuthoredChildRole::PAREN_LEFT || key.role == AuthoredChildRole::PAREN_RIGHT) && key.subordinal != 1) return false;
    if (!table || !supported_property(key.role, pid)) return false;
    if ((key.role == AuthoredChildRole::PAREN_LEFT || key.role == AuthoredChildRole::PAREN_RIGHT) && key.subordinal == 1 &&
        owner.is_chord() && key.ordinal >= static_cast<Chord &>(owner).note_parentheses().size() && !table->carrier(key))
        return false;
    ensure_source_carrier(owner, *table, key);
    AuthoredOverrideEntry entry{key, pid, value, flags};
    if (property_type(pid) == PType::POINT || property_type(pid) == PType::ABSOLUTE) {
        entry.unit = property_type(pid) == PType::ABSOLUTE || fixed_spatium_property(pid) || child_spatium_dependent(owner, key) ?
                         AuthoredOverrideUnit::SPATIUM :
                         AuthoredOverrideUnit::MILLIMETRE;
        const double scale = unit_scale(owner, entry);
        if (value.is_valid())
            entry.value = property_type(pid) == PType::POINT ? PropertyValue(value.value<PointF>() / scale) :
                                                               PropertyValue(value.to_double() / scale);
    }
    table->set(std::move(entry));
    if (pid == Pid::SIZE_SPATIUM_DEPENDENT) {
        for (auto &point : table->entries) {
            if (point.child != key || property_type(point.pid) != PType::POINT || fixed_spatium_property(point.pid)) continue;
            const auto physical = effective_value(owner, point).value<PointF>();
            point.unit = value.to_bool() ? AuthoredOverrideUnit::SPATIUM : AuthoredOverrideUnit::MILLIMETRE;
            point.value = physical / unit_scale(owner, point);
        }
    }
    owner.trigger_layout();
    return true;
}

bool reset_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid) {
    if (!valid_child_key(owner, key)) return false;
    if (key.role == AuthoredChildRole::STEM && pid == Pid::USER_LEN && owner.is_chord()) {
        static_cast<Chord &>(owner).set_stem_user_length(0.0_sp);
    } else if (auto *routed = routed_owner(owner, key, pid)) {
        routed->reset_property(pid);
        return true;
    } else {
        auto *table = authored_override_table(&owner);
        if (!table || !supported_property(key.role, pid)) return false;
        // Carrier identity and dormant legacy ordinal survive a property reset.
        table->erase(key, pid);
    }
    owner.trigger_layout();
    return true;
}

void set_layout_child_key(EngravingItem &item, AuthoredChildKey key) {
    if (item.is_spanner_segment()) {
        const auto parent_key = static_cast<const EngravingItem *>(item.ownership_parent())->authored_child;
        if (nested_spanner_role(parent_key.role)) key = {parent_key.role, key.ordinal, 0, 1};
    }
    item.authored_child = key;
    apply_authored_overrides(item);
}

void set_child_output_property(EngravingItem &item, Pid pid, const PropertyValue &value, PropertyFlags flags) {
    if (!value.is_valid() || pid == Pid::SUBTYPE) return;
    auto *text = item.is_text_base() ? static_cast<TextBase *>(&item) : nullptr;
    auto *line = item.is_s_line() ? static_cast<SLine *>(&item) : nullptr;
    auto *slur = item.is_slur_tie() ? static_cast<SlurTie *>(&item) : nullptr;
    auto *symbol = item.is_symbol() ? static_cast<Symbol *>(&item) : nullptr;
    switch (pid) {
        case Pid::COLOR:
            if (line)
                line->set_line_color(value.value<Color>());
            else
                item.EngravingItem::set_color_impl(value.value<Color>());
            break;
        case Pid::VISIBLE: item.EngravingItem::set_visible_impl(value.to_bool()); break;
        case Pid::Z: item.set_z_impl(value.to_int()); break;
        case Pid::OFFSET: item.set_offset(value.value<PointF>()); break;
        case Pid::MIN_DISTANCE: item.set_min_distance(value.value<Spatium>()); break;
        case Pid::AUTOPLACE: item.set_autoplace_impl(value.to_bool()); break;
        case Pid::PLACEMENT: item.set_placement(value.value<PlacementV>()); break;
        case Pid::SIZE_SPATIUM_DEPENDENT: item.set_size_is_spatium_dependent(value.to_bool()); break;
        case Pid::POSITION_LINKED_TO_MASTER: item.set_position_linked_to_master(value.to_bool()); break;
        case Pid::APPEARANCE_LINKED_TO_MASTER: item.set_appearance_linked_to_master(value.to_bool()); break;
        case Pid::HORIZONTAL_DIRECTION:
            if (item.is_parenthesis()) static_cast<Parenthesis &>(item).set_direction(value.value<DirectionH>());
            break;
        case Pid::OFFSET2:
            if (item.is_spanner_segment()) static_cast<SpannerSegment &>(item).set_user_off2(value.value<PointF>());
            break;
        case Pid::LINE_WIDTH:
            if (line)
                line->set_line_width(value.type() == PType::SPATIUM ? value.value<Spatium>() :
                                                                      Spatium::from_absolute(value.to_double(), item.spatium()));
            break;
        case Pid::LINE_STYLE:
            if (line) line->set_line_style(value.value<LineType>());
            break;
        case Pid::DIAGONAL:
            if (line) line->set_diagonal(value.to_bool());
            break;
        case Pid::DASH_LINE_LEN:
            if (line) line->set_dash_line_len(value.to_double());
            break;
        case Pid::DASH_GAP_LEN:
            if (line) line->set_dash_gap_len(value.to_double());
            break;
        case Pid::PLAY:
            if (item.is_spanner()) static_cast<Spanner &>(item).set_play_spanner(value.to_bool());
            break;
        case Pid::SLUR_DIRECTION:
            if (slur) slur->set_slur_direction(value.value<DirectionV>());
            break;
        case Pid::SLUR_STYLE_TYPE:
            if (slur) slur->set_style_type(value.value<SlurStyleType>());
            break;
        case Pid::MASK_SLURTIE:
            if (slur) slur->set_mask_slur_tie(value.value<AutoOnOff>());
            break;
        case Pid::SYMBOL:
            if (symbol) symbol->set_sym(value.value<SymId>());
            break;
        case Pid::SYMBOLS_SIZE:
            if (symbol) symbol->set_symbols_size(value.to_double());
            break;
        case Pid::SYMBOL_ANGLE:
            if (symbol) symbol->set_sym_angle(value.to_double());
            break;
        case Pid::SCORE_FONT:
            if (symbol) symbol->set_score_font(item.score()->engraving_fonts()->font_by_name(value.value<loia::String>()));
            break;
        case Pid::TEXT_STYLE:
            if (text) text->set_text_style_type(value.value<TextStyleType>());
            break;
        case Pid::FONT_FACE:
            if (text) text->set_output_format(FormatId::FONT_FAMILY, value.value<loia::String>());
            break;
        case Pid::FONT_SIZE:
            if (text) text->set_output_format(FormatId::FONT_SIZE, value.to_double());
            break;
        case Pid::FONT_STYLE:
            if (text) {
                const auto style = FontStyle(value.to_int());
                text->set_output_format(FormatId::BOLD, bool(style & FontStyle::BOLD));
                text->set_output_format(FormatId::ITALIC, bool(style & FontStyle::ITALIC));
                text->set_output_format(FormatId::UNDERLINE, bool(style & FontStyle::UNDERLINE));
                text->set_output_format(FormatId::STRIKE, bool(style & FontStyle::STRIKE));
            }
            break;
        case Pid::TEXT:
            if (text) text->set_xml_text(value.value<loia::String>());
            break;
        case Pid::ALIGN:
            if (text) text->set_align(value.value<Align>());
            break;
        case Pid::POSITION:
            if (text) text->set_position(value.value<AlignH>());
            break;
        case Pid::TEXT_LINE_SPACING:
            if (text) text->set_text_line_spacing(value.to_double());
            break;
        case Pid::FRAME_TYPE:
            if (text) text->set_frame_type(FrameType(value.to_int()));
            break;
        case Pid::FRAME_WIDTH:
            if (text) text->set_frame_width(value.value<Spatium>());
            break;
        case Pid::FRAME_PADDING:
            if (text) text->set_padding_width(value.value<Spatium>());
            break;
        case Pid::FRAME_ROUND:
            if (text) text->set_frame_round(value.value<Spatium>());
            break;
        case Pid::FRAME_FG_COLOR:
            if (text) text->set_frame_color(value.value<Color>());
            break;
        case Pid::FRAME_BG_COLOR:
            if (text) text->set_bg_color(value.value<Color>());
            break;
        case Pid::TEXT_SCRIPT_ALIGN:
            if (text) text->set_output_format(FormatId::VALIGN, value.to_int());
            break;
        case Pid::DIRECTION:
            if (text) text->set_direction(value.value<DirectionV>());
            break;
        case Pid::CENTER_BETWEEN_STAVES:
            if (text) text->set_center_between_staves(value.value<AutoOnOff>());
            break;
        case Pid::VOICE_ASSIGNMENT:
            if (text) text->set_voice_assignment(value.value<VoiceAssignment>());
            break;
        case Pid::MUSIC_SYMBOL_SIZE:
            if (text) text->set_symbol_size(value.to_double());
            break;
        case Pid::MUSICAL_SYMBOLS_SCALE:
            if (text) text->set_symbol_scale(value.to_double());
            break;
        default: break;
    }
    output_flags(item, pid, flags);
}

void apply_authored_overrides(EngravingItem &item) {
    if (item.is_parenthesis() && (!item.ownership_parent() || !item.ownership_parent()->is_chord())) return;
    if (fragment_owner(item) && item.authored_child.role == AuthoredChildRole::NONE) return;
    const auto key = inferred_key(item);
    if (key.role != AuthoredChildRole::NONE) item.authored_child = key;
    const auto *owner = authored_override_owner(item);
    const auto *table = authored_override_table(owner);
    if (!table || item.authored_child.role == AuthoredChildRole::NONE) return;
    if (item.is_parenthesis() && !valid_child_key(*owner, item.authored_child)) return;
    // Reused output must not retain values from a reset or a previous ordinal.
    for (auto pid :
         {Pid::OFFSET, Pid::MIN_DISTANCE, Pid::AUTOPLACE, Pid::PLACEMENT, Pid::POSITION_LINKED_TO_MASTER, Pid::APPEARANCE_LINKED_TO_MASTER,
          Pid::OFFSET2, Pid::SLUR_UOFF1, Pid::SLUR_UOFF2, Pid::SLUR_UOFF3, Pid::SLUR_UOFF4, Pid::BEND_VERTEX_OFF}) {
        set_child_output_property(item, pid, output_default(item, pid), default_flags(item, pid));
    }
    for (const auto &property : *item.styled_properties())
        set_child_output_property(item, property.pid, output_default(item, property.pid), PropertyFlags::STYLED);
    if (!item.is_text_base()) item.set_size_is_spatium_dependent(true);
    item.set_z_impl(item.is_spanner_segment() ? item.ownership_parent_item()->z() : default_z(item.type()));
    if (item.is_text_base()) {
        auto &text = static_cast<TextBase &>(item);
        const auto *style_entry = table->find(item.authored_child, Pid::TEXT_STYLE);
        const auto style = style_entry ? effective_value(item, *style_entry) : output_default(item, Pid::TEXT_STYLE);
        set_child_output_property(item, Pid::TEXT_STYLE, style, PropertyFlags::NOSTYLE);
        for (const auto &property : *text_style(text.text_style_type())) {
            if (property.pid == Pid::TEXT || property.pid == Pid::TEXT_STYLE) continue;
            set_child_output_property(item, property.pid, text.property_default(property.pid), PropertyFlags::STYLED);
        }
        if (item.authored_child.role == AuthoredChildRole::TUPLET_NUMBER) static_cast<const Tuplet *>(owner)->apply_number_style();
    }
    if (nested_spanner_role(item.authored_child.role) && item.authored_child.subordinal == 0)
        for (auto pid : {Pid::COLOR, Pid::VISIBLE, Pid::PLAY, Pid::LINE_WIDTH, Pid::LINE_STYLE, Pid::DIAGONAL, Pid::DASH_LINE_LEN,
                         Pid::DASH_GAP_LEN, Pid::SLUR_DIRECTION, Pid::SLUR_STYLE_TYPE, Pid::MASK_SLURTIE})
            set_child_output_property(item, pid, output_default(item, pid), default_flags(item, pid));
    if (!nested_spanner_role(item.authored_child.role) || item.authored_child.subordinal != 0) {
        const auto *defaults_owner = item.is_spanner_segment() ? item.ownership_parent_item() : owner;
        const auto role = item.authored_child.role;
        const bool leaf_defaults = role == AuthoredChildRole::SEGMENT_TEXT;
        item.EngravingItem::set_color_impl(leaf_defaults ? item.property_default(Pid::COLOR).value<Color>() :
                                                           defaults_owner->get_property(Pid::COLOR).value<Color>());
        bool visible = leaf_defaults             ? true :
                       defaults_owner->is_note() ? static_cast<const Note *>(defaults_owner)->display_visible() :
                                                   defaults_owner->visible();
        item.EngravingItem::set_visible_impl(visible);
    }
    for (const auto &entry : table->entries)
        if (entry.child == item.authored_child) set_child_output_property(item, entry.pid, effective_value(item, entry), entry.flags);
}

void apply_dot_overrides(const EngravingItem &owner, uint32_t ordinal, NoteDotData &dot) {
    dot.authored_ordinal = ordinal;
    dot.offset = PointF();
    dot.autoplace = true;
    dot.z = default_z(ElementType::NOTEDOT);
    dot.color = owner.configuration()->default_color();
    dot.visible = owner.is_note() ? static_cast<const Note &>(owner).display_visible() : owner.visible();

    const auto *table = authored_override_table(&owner);
    if (!table) return;
    const AuthoredChildKey key{AuthoredChildRole::DOT, ordinal};
    for (const auto &entry : table->entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(owner.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::NOTEDOT); break;
                case Pid::OFFSET: value = PropertyValue::from_value(PointF()); break;
                case Pid::AUTOPLACE: value = true; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(owner, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: dot.color = value.value<Color>(); break;
            case Pid::VISIBLE: dot.visible = value.to_bool(); break;
            case Pid::Z: dot.z = value.to_int(); break;
            case Pid::OFFSET: dot.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: dot.autoplace = value.to_bool(); break;
            default: break;
        }
    }
}

void apply_stem_overrides(const Chord &chord, ChordStemData &stem) {
    stem.offset = PointF();
    stem.autoplace = true;
    stem.z = default_z(ElementType::STEM);
    stem.color = chord.configuration()->default_color();
    stem.visible = true;
    stem.line_width = chord.style().style_s(Sid::STEM_WIDTH);

    const AuthoredOverrideTable &table = chord.authored_overrides;
    const AuthoredChildKey key{AuthoredChildRole::STEM};
    for (const auto &entry : table.entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(chord.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::STEM); break;
                case Pid::OFFSET: value = PropertyValue::from_value(PointF()); break;
                case Pid::AUTOPLACE: value = true; break;
                case Pid::LINE_WIDTH: value = PropertyValue::from_value(chord.style().style_s(Sid::STEM_WIDTH)); break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(chord, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: stem.color = value.value<Color>(); break;
            case Pid::VISIBLE: stem.visible = value.to_bool(); break;
            case Pid::Z: stem.z = value.to_int(); break;
            case Pid::OFFSET: stem.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: stem.autoplace = value.to_bool(); break;
            case Pid::LINE_WIDTH: stem.line_width = value.value<Spatium>(); break;
            default: break;
        }
    }
}

void apply_hook_overrides(const Chord &chord, ChordHookData &hook) {
    hook.offset = PointF();
    hook.autoplace = true;
    hook.z = default_z(ElementType::HOOK);
    hook.color = chord.configuration()->default_color();
    hook.visible = true;
    hook.symbols_size = 1.0;
    hook.sym_angle = 0.0;
    hook.score_font = nullptr;

    const AuthoredOverrideTable &table = chord.authored_overrides;
    const AuthoredChildKey key{AuthoredChildRole::HOOK};
    for (const auto &entry : table.entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(chord.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::HOOK); break;
                case Pid::OFFSET: value = PropertyValue::from_value(PointF()); break;
                case Pid::AUTOPLACE: value = true; break;
                case Pid::SYMBOL: value = PropertyValue::from_value(SymId::ACCIDENTAL_SHARP); break;
                case Pid::SYMBOLS_SIZE: value = 1.0; break;
                case Pid::SYMBOL_ANGLE: value = 0.0; break;
                case Pid::SCORE_FONT: value = PropertyValue::from_value(loia::String()); break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(chord, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: hook.color = value.value<Color>(); break;
            case Pid::VISIBLE: hook.visible = value.to_bool(); break;
            case Pid::Z: hook.z = value.to_int(); break;
            case Pid::OFFSET: hook.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: hook.autoplace = value.to_bool(); break;
            case Pid::SYMBOL: hook.sym = value.value<SymId>(); break;
            case Pid::SYMBOLS_SIZE: hook.symbols_size = value.to_double(); break;
            case Pid::SYMBOL_ANGLE: hook.sym_angle = value.to_double(); break;
            case Pid::SCORE_FONT: hook.score_font = chord.score()->engraving_fonts()->font_by_name(value.value<loia::String>()); break;
            default: break;
        }
    }
}

void apply_stem_slash_overrides(const Chord &chord, ChordStemSlashData &slash) {
    slash.offset = PointF();
    slash.autoplace = true;
    slash.z = default_z(ElementType::STEM_SLASH);
    slash.color = chord.configuration()->default_color();
    slash.visible = true;

    const AuthoredOverrideTable &table = chord.authored_overrides;
    const AuthoredChildKey key{AuthoredChildRole::STEM_SLASH};
    for (const auto &entry : table.entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(chord.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::STEM_SLASH); break;
                case Pid::OFFSET: value = PropertyValue::from_value(PointF()); break;
                case Pid::AUTOPLACE: value = true; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(chord, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: slash.color = value.value<Color>(); break;
            case Pid::VISIBLE: slash.visible = value.to_bool(); break;
            case Pid::Z: slash.z = value.to_int(); break;
            case Pid::OFFSET: slash.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: slash.autoplace = value.to_bool(); break;
            default: break;
        }
    }
}

void apply_chord_parenthesis_overrides(const Chord &chord, uint32_t group_idx, bool is_left, const NoteParenthesisInfo &info,
                                       ParenthesisData &paren) {
    paren.offset = PointF();
    paren.autoplace = true;
    paren.z = default_z(ElementType::PARENTHESIS);
    paren.color = chord.get_property(Pid::COLOR).value<Color>();
    paren.visible = std::ranges::any_of(info.notes(), [](const Note *note) { return note->display_visible(); });
    paren.direction = is_left ? DirectionH::LEFT : DirectionH::RIGHT;

    const AuthoredOverrideTable &table = chord.authored_overrides;
    const AuthoredChildKey key{is_left ? AuthoredChildRole::PAREN_LEFT : AuthoredChildRole::PAREN_RIGHT, group_idx, 0, 1};
    for (const auto &entry : table.entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(chord.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::PARENTHESIS); break;
                case Pid::OFFSET: value = PropertyValue::from_value(PointF()); break;
                case Pid::AUTOPLACE: value = true; break;
                case Pid::HORIZONTAL_DIRECTION: value = DirectionH::LEFT; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(chord, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: paren.color = value.value<Color>(); break;
            case Pid::VISIBLE: paren.visible = value.to_bool(); break;
            case Pid::Z: paren.z = value.to_int(); break;
            case Pid::OFFSET: paren.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: paren.autoplace = value.to_bool(); break;
            case Pid::HORIZONTAL_DIRECTION: paren.direction = value.value<DirectionH>(); break;
            default: break;
        }
    }
}

void apply_value_text_overrides(const EngravingItem &owner, AuthoredChildKey key, ValueTextData &text) {
    text.offset = PointF();
    text.autoplace = true;
    text.visible = true;
    text.z = default_z(text.element_type);
    text.color = owner.configuration()->default_color();
    text.valign = VerticalAlignment::ALIGN_NORMAL;

    const auto *table = authored_override_table(&owner);
    if (table) {
        if (const auto *style_entry = table->find(key, Pid::TEXT_STYLE)) {
            if (style_entry->flags != PropertyFlags::STYLED && style_entry->value.is_valid()) {
                text.text_style_type = style_entry->value.value<TextStyleType>();
            }
        }
    }

    const auto apply_styled_prop = [&](Pid pid, const PropertyValue &val) {
        if (!val.is_valid()) return;
        switch (pid) {
            case Pid::FONT_FACE: text.family = val.value<loia::String>(); break;
            case Pid::FONT_SIZE: text.font_size = val.to_double(); break;
            case Pid::TEXT_LINE_SPACING: text.line_spacing_factor = val.to_double(); break;
            case Pid::SIZE_SPATIUM_DEPENDENT: text.size_spatium_dependent = val.to_bool(); break;
            case Pid::FONT_STYLE: text.font_style = FontStyle(val.to_int()); break;
            case Pid::COLOR: text.color = val.value<Color>(); break;
            case Pid::ALIGN: text.align = val.value<Align>(); break;
            case Pid::POSITION: text.position = val.value<AlignH>(); break;
            case Pid::FRAME_TYPE: text.frame_type = FrameType(val.to_int()); break;
            case Pid::FRAME_PADDING: text.frame_padding = val.value<Spatium>(); break;
            case Pid::FRAME_WIDTH: text.frame_width = val.value<Spatium>(); break;
            case Pid::FRAME_ROUND: text.frame_round = val.value<Spatium>(); break;
            case Pid::FRAME_FG_COLOR: text.frame_fg_color = val.value<Color>(); break;
            case Pid::FRAME_BG_COLOR: text.frame_bg_color = val.value<Color>(); break;
            case Pid::MUSICAL_SYMBOLS_SCALE: text.symbol_scale = val.to_double(); break;
            case Pid::MUSIC_SYMBOL_SIZE: text.symbol_size = val.to_double(); break;
            default: break;
        }
    };

    const TextStyle *ts = text_style(text.text_style_type);
    if (ts) {
        for (const TextStyleProperty &prop : *ts) {
            if (prop.pid == Pid::TEXT || prop.pid == Pid::TEXT_STYLE) continue;
            apply_styled_prop(prop.pid, owner.style().style_v(prop.sid));
        }
    }

    if (!table) return;
    for (const auto &entry : table->entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            if (ts) {
                for (const TextStyleProperty &prop : *ts) {
                    if (prop.pid == entry.pid) {
                        value = owner.style().style_v(prop.sid);
                        break;
                    }
                }
            }
            if (!value.is_valid()) {
                switch (entry.pid) {
                    case Pid::COLOR: value = PropertyValue::from_value(owner.configuration()->default_color()); break;
                    case Pid::VISIBLE: value = true; break;
                    case Pid::Z: value = default_z(text.element_type); break;
                    case Pid::OFFSET: value = PropertyValue::from_value(PointF()); break;
                    case Pid::AUTOPLACE: value = true; break;
                    case Pid::PLACEMENT:
                        value = PropertyValue::from_value(text.element_type == ElementType::HAMMER_ON_PULL_OFF_TEXT ? PlacementV::ABOVE :
                                                                                                                      PlacementV::BELOW);
                        break;
                    default: continue;
                }
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(owner, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: text.color = value.value<Color>(); break;
            case Pid::VISIBLE: text.visible = value.to_bool(); break;
            case Pid::Z: text.z = value.to_int(); break;
            case Pid::OFFSET: text.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: text.autoplace = value.to_bool(); break;
            case Pid::PLACEMENT: text.placement = value.value<PlacementV>(); break;
            case Pid::TEXT: text.xml_text = value.value<loia::String>(); break;
            case Pid::TEXT_SCRIPT_ALIGN: text.valign = VerticalAlignment(value.to_int()); break;
            default: apply_styled_prop(entry.pid, value); break;
        }
    }
}

namespace {
void apply_slur_tie_segment_entries(const EngravingItem &owner, const AuthoredOverrideTable *table, AuthoredChildKey key,
                                    const Color &default_color, bool default_visible, int default_z_val, bool default_autoplace,
                                    SlurTieSegmentData &seg) {
    seg.offset = PointF();
    seg.color = default_color;
    seg.visible = default_visible;
    seg.z = default_z_val;
    seg.autoplace = default_autoplace;
    for (UP &u : seg.ups_arr) {
        u.off = PointF();
    }

    if (!table) return;
    for (const auto &entry : table->entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(owner.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z_val; break;
                case Pid::OFFSET:
                case Pid::SLUR_UOFF1:
                case Pid::SLUR_UOFF2:
                case Pid::SLUR_UOFF3:
                case Pid::SLUR_UOFF4: value = PropertyValue::from_value(PointF()); break;
                case Pid::AUTOPLACE: value = default_autoplace; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(owner, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: seg.color = value.value<Color>(); break;
            case Pid::VISIBLE: seg.visible = value.to_bool(); break;
            case Pid::Z: seg.z = value.to_int(); break;
            case Pid::OFFSET: seg.offset = value.value<PointF>(); break;
            case Pid::AUTOPLACE: seg.autoplace = value.to_bool(); break;
            case Pid::SLUR_UOFF1: seg.ups(Grip::START).off = value.value<PointF>(); break;
            case Pid::SLUR_UOFF2: seg.ups(Grip::BEZIER1).off = value.value<PointF>(); break;
            case Pid::SLUR_UOFF3: seg.ups(Grip::BEZIER2).off = value.value<PointF>(); break;
            case Pid::SLUR_UOFF4: seg.ups(Grip::END).off = value.value<PointF>(); break;
            default: break;
        }
    }
}
} // namespace

void apply_slur_tie_segment_overrides(const EngravingItem &owner, AuthoredChildKey key, SlurTieSegmentData &seg) {
    const Color def_color = owner.get_property(Pid::COLOR).value<Color>();
    const bool def_visible = owner.visible();
    const int def_z = owner.z();
    const bool def_autoplace = owner.autoplace();
    apply_slur_tie_segment_entries(owner, authored_override_table(&owner), key, def_color, def_visible, def_z, def_autoplace, seg);
}

void apply_tapping_half_slur_overrides(const Tapping &tapping, AuthoredChildRole role, bool tab_staff, TappingHalfSlurData &slur) {
    const DirectionV default_dir =
        role == AuthoredChildRole::TAPPING_SLUR_BELOW ? DirectionV::DOWN : (tab_staff ? DirectionV::UP : DirectionV::AUTO);
    slur.is_above = role == AuthoredChildRole::TAPPING_SLUR_ABOVE;
    slur.slur_direction = default_dir;
    slur.style_type = SlurStyleType::SOLID;
    slur.mask_slur_tie = AutoOnOff::AUTO;
    slur.partial_spanner_direction = PartialSpannerDirection::NONE;
    slur.color = tapping.configuration()->default_color();
    slur.z = default_z(ElementType::TAPPING_HALF_SLUR);
    slur.visible = true;
    slur.autoplace = true;

    const AuthoredOverrideTable &table = tapping.authored_overrides;
    const AuthoredChildKey parent_key{role, 0, 0, 0};
    for (const auto &entry : table.entries) {
        if (entry.child != parent_key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(tapping.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::TAPPING_HALF_SLUR); break;
                case Pid::AUTOPLACE: value = true; break;
                case Pid::SLUR_DIRECTION: value = PropertyValue::from_value(default_dir); break;
                case Pid::SLUR_STYLE_TYPE: value = SlurStyleType::SOLID; break;
                case Pid::MASK_SLURTIE: value = AutoOnOff::AUTO; break;
                case Pid::PARTIAL_SPANNER_DIRECTION: value = PartialSpannerDirection::NONE; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(tapping, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: slur.color = value.value<Color>(); break;
            case Pid::VISIBLE: slur.visible = value.to_bool(); break;
            case Pid::Z: slur.z = value.to_int(); break;
            case Pid::AUTOPLACE: slur.autoplace = value.to_bool(); break;
            case Pid::SLUR_DIRECTION: slur.slur_direction = value.value<DirectionV>(); break;
            case Pid::SLUR_STYLE_TYPE: slur.style_type = value.value<SlurStyleType>(); break;
            case Pid::MASK_SLURTIE: slur.mask_slur_tie = value.value<AutoOnOff>(); break;
            case Pid::PARTIAL_SPANNER_DIRECTION: slur.partial_spanner_direction = value.value<PartialSpannerDirection>(); break;
            default: break;
        }
    }

    const AuthoredChildKey seg_key{role, 0, 0, 1};
    apply_slur_tie_segment_entries(tapping, &table, seg_key, slur.color, slur.visible, slur.z, slur.autoplace, slur.seg);
}

namespace {
void apply_line_segment_entries(const SLine &owner, const AuthoredOverrideTable *table, AuthoredChildKey key, ElementType seg_type,
                                const Color &default_color, bool default_visible, int default_z_val, bool default_autoplace,
                                Sid min_dist_sid, bool on_staff, LineSegmentDataBase &seg) {
    const Spatium default_min_dist = min_dist_sid != Sid::NOSTYLE ? owner.style().style_s(min_dist_sid) : 0.5_sp;
    seg.offset = PointF();
    seg.offset2 = PointF();
    seg.track = owner.track();
    seg.system_flag = owner.system_flag();
    seg.color = default_color;
    seg.visible = default_visible;
    seg.z = default_z_val;
    seg.autoplace = default_autoplace;
    seg.min_distance = default_min_dist;
    seg.placement = PlacementV::ABOVE;
    seg.size_spatium_dependent = true;
    seg.on_staff = on_staff;

    if (!table) return;
    for (const auto &entry : table->entries) {
        if (entry.child != key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(owner.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(seg_type); break;
                case Pid::OFFSET:
                case Pid::OFFSET2: value = PropertyValue::from_value(PointF()); break;
                case Pid::MIN_DISTANCE: value = default_min_dist; break;
                case Pid::AUTOPLACE: value = true; break;
                case Pid::PLACEMENT: value = PlacementV::ABOVE; break;
                case Pid::SIZE_SPATIUM_DEPENDENT: value = true; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(owner, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: seg.color = value.value<Color>(); break;
            case Pid::VISIBLE: seg.visible = value.to_bool(); break;
            case Pid::Z: seg.z = value.to_int(); break;
            case Pid::OFFSET: seg.offset = value.value<PointF>(); break;
            case Pid::OFFSET2: seg.offset2 = value.value<PointF>(); break;
            case Pid::MIN_DISTANCE: seg.min_distance = value.value<Spatium>(); break;
            case Pid::AUTOPLACE: seg.autoplace = value.to_bool(); break;
            case Pid::PLACEMENT: seg.placement = value.value<PlacementV>(); break;
            case Pid::SIZE_SPATIUM_DEPENDENT: seg.size_spatium_dependent = value.to_bool(); break;
            default: break;
        }
    }
}
} // namespace

void apply_line_segment_overrides(const SLine &owner, AuthoredChildKey key, LineSegmentDataBase &seg) {
    const ElementType seg_type = spanner_segment_type(owner.type());
    Color def_color = owner.get_property(Pid::COLOR).value<Color>();
    if (owner.is_lyrics_line()) {
        if (owner.is_partial_lyrics_line()) {
            def_color = owner.color();
        } else if (const Lyrics *lyr = to_lyrics_line(&owner)->lyrics()) {
            def_color = lyr->color();
        }
    }
    const Sid min_dist_sid = seg_type == ElementType::PARTIAL_LYRICSLINE_SEGMENT ?
                                 Sid::LYRICS_MIN_TOP_DISTANCE :
                                 spanner_segment_min_distance_sid(seg_type, owner.system_flag());
    apply_line_segment_entries(owner, authored_override_table(&owner), key, seg_type, def_color, owner.visible(), owner.z(),
                               owner.autoplace(), min_dist_sid, !owner.is_glissando(), seg);
}

void apply_guitar_bend_segment_overrides(const GuitarBend &owner, AuthoredChildKey key, GuitarBendSegmentData &seg) {
    apply_line_segment_overrides(owner, key, seg);
    seg.vertex_point_off = PointF();

    const AuthoredOverrideTable *table = authored_override_table(&owner);
    if (!table) return;
    if (const auto *entry = table->find(key, Pid::BEND_VERTEX_OFF)) {
        if (entry->flags == PropertyFlags::STYLED) {
            seg.vertex_point_off = PointF();
        } else if (entry->value.is_valid()) {
            seg.vertex_point_off = entry->unit == AuthoredOverrideUnit::NATIVE ? entry->value.value<PointF>() :
                                                                                 entry->value.value<PointF>() * unit_scale(owner, *entry);
        }
    }
}

void apply_guitar_bend_hold_overrides(const GuitarBend &bend) {
    GuitarBend::LayoutData *ldata = const_cast<GuitarBend &>(bend).mutldata();
    ldata->hold_color = bend.configuration()->default_color();
    ldata->hold_line_width = 0.15_sp;
    ldata->hold_line_style = LineType::DASHED;
    ldata->hold_dash_line_len = 5.0;
    ldata->hold_dash_gap_len = 5.0;
    ldata->hold_visible = true;
    ldata->hold_autoplace = true;
    ldata->hold_z = default_z(ElementType::GUITAR_BEND_HOLD);

    const AuthoredOverrideTable &table = bend.authored_overrides;
    const AuthoredChildKey parent_key{AuthoredChildRole::HOLD_LINE, 0, 0, 0};
    for (const auto &entry : table.entries) {
        if (entry.child != parent_key) continue;
        PropertyValue value;
        if (entry.flags == PropertyFlags::STYLED) {
            switch (entry.pid) {
                case Pid::COLOR: value = PropertyValue::from_value(bend.configuration()->default_color()); break;
                case Pid::VISIBLE: value = true; break;
                case Pid::Z: value = default_z(ElementType::GUITAR_BEND_HOLD); break;
                case Pid::AUTOPLACE: value = true; break;
                case Pid::LINE_STYLE: value = LineType::DASHED; break;
                case Pid::LINE_WIDTH:
                    value = Spatium::from_absolute(
                        bend.style().style_absolute(bend.is_dive() ? Sid::GUITAR_DIVE_LINE_WIDTH_TAB : Sid::GUITAR_BEND_LINE_WIDTH_TAB),
                        bend.spatium());
                    break;
                case Pid::DASH_LINE_LEN:
                case Pid::DASH_GAP_LEN: value = 5.0; break;
                default: continue;
            }
        } else if (entry.unit == AuthoredOverrideUnit::NATIVE) {
            value = entry.value;
        } else {
            const double scale = unit_scale(bend, entry);
            value = property_type(entry.pid) == PType::POINT ? PropertyValue(entry.value.value<PointF>() * scale) :
                                                               PropertyValue(entry.value.to_double() * scale);
        }
        if (!value.is_valid()) continue;
        switch (entry.pid) {
            case Pid::COLOR: ldata->hold_color = value.value<Color>(); break;
            case Pid::VISIBLE: ldata->hold_visible = value.to_bool(); break;
            case Pid::Z: ldata->hold_z = value.to_int(); break;
            case Pid::AUTOPLACE: ldata->hold_autoplace = value.to_bool(); break;
            case Pid::LINE_STYLE: ldata->hold_line_style = value.value<LineType>(); break;
            case Pid::LINE_WIDTH:
                ldata->hold_line_width =
                    value.type() == PType::SPATIUM ? value.value<Spatium>() : Spatium::from_absolute(value.to_double(), bend.spatium());
                break;
            case Pid::DASH_LINE_LEN: ldata->hold_dash_line_len = value.to_double(); break;
            case Pid::DASH_GAP_LEN: ldata->hold_dash_gap_len = value.to_double(); break;
            default: break;
        }
    }
}

void apply_guitar_bend_hold_segment_overrides(const GuitarBend &bend, uint32_t seg_idx, GuitarBendHoldSegmentData &seg) {
    const GuitarBend::LayoutData *ldata = bend.ldata();
    const AuthoredChildKey key{AuthoredChildRole::HOLD_LINE, seg_idx, 0, 1};
    apply_line_segment_entries(bend, authored_override_table(&bend), key, ElementType::GUITAR_BEND_HOLD_SEGMENT, ldata->hold_color,
                               ldata->hold_visible, ldata->hold_z, ldata->hold_autoplace, Sid::NOSTYLE, true, seg);
}

void clone_authored_overrides(AuthoredOverrideTable &destination, const AuthoredOverrideTable &source, EIDRegister &registry) {
    destination = source;
    for (auto &carrier : destination.carriers) {
        const bool group = carrier.child.subordinal == 1 &&
                           (carrier.child.role == AuthoredChildRole::PAREN_LEFT || carrier.child.role == AuthoredChildRole::PAREN_RIGHT);
        carrier.legacy_eid = registry.new_eid(group);
    }
}

} // namespace mu::engraving
