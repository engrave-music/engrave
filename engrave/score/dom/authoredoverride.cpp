module engrave.score.dom:impl_authoredoverride;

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
import :beam;
import :slurs;
import :lines;
import :notation;
import :lyrics_harmony;
import :staff;
import :parts;
import :score;

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score {
namespace {
auto entry_position(auto &entries, AuthoredChildKey key, Pid pid) {
    return loia::lower_bound(entries.begin(), entries.end(), loia::Pair(key, pid), [](const auto &entry, const auto &value) noexcept {
        return entry.child < value.first || (entry.child == value.first && entry.pid < value.second);
    });
}

auto carrier_position(auto &carriers, AuthoredChildKey key) {
    return loia::lower_bound(carriers.begin(), carriers.end(), key,
                             [](const auto &entry, auto value) noexcept { return entry.child < value; });
}

bool number_style_property(Pid pid);

bool supported_property(AuthoredChildRole role, Pid pid) {
    using Role = AuthoredChildRole;
    if (role == Role::SEGMENT_TEXT && number_style_property(pid)) return true;
    if (role == Role::BEAM_FRAGMENT) return pid == Pid::BEAM_POS;
    const bool text = role == Role::TUPLET_NUMBER || role == Role::SEGMENT_TEXT;
    const bool line = role == Role::SPANNER_SEGMENT || role == Role::HOLD_LINE;
    const bool tapping = role == Role::TAPPING_SLUR_ABOVE || role == Role::TAPPING_SLUR_BELOW;
    switch (pid) {
        case Pid::AUTOPLACE:
        case Pid::VISIBLE:
        case Pid::Z:
        case Pid::OFFSET:
        case Pid::COLOR:
        case Pid::POSITION_LINKED_TO_MASTER:
        case Pid::APPEARANCE_LINKED_TO_MASTER: return role != Role::NONE;
        case Pid::LINE_WIDTH: return role == Role::STEM || role == Role::HOLD_LINE;
        case Pid::SYMBOL:
        case Pid::SYMBOLS_SIZE:
        case Pid::SYMBOL_ANGLE:
        case Pid::SCORE_FONT: return role == Role::HOOK;
        case Pid::HORIZONTAL_DIRECTION: return role == Role::PAREN_LEFT || role == Role::PAREN_RIGHT;
        case Pid::SLUR_DIRECTION:
        case Pid::SLUR_STYLE_TYPE:
        case Pid::PARTIAL_SPANNER_DIRECTION:
        case Pid::MASK_SLURTIE: return tapping;
        case Pid::SLUR_UOFF1:
        case Pid::SLUR_UOFF2:
        case Pid::SLUR_UOFF3:
        case Pid::SLUR_UOFF4: return tapping || role == Role::SPANNER_SEGMENT;
        case Pid::SUBTYPE:
        case Pid::OFFSET2: return line;
        case Pid::BEND_VERTEX_OFF: return role == Role::SPANNER_SEGMENT;
        case Pid::LINE_STYLE:
        case Pid::DASH_LINE_LEN:
        case Pid::DASH_GAP_LEN: return role == Role::HOLD_LINE;
        case Pid::PLAY: return nested_spanner_role(role);
        case Pid::MIN_DISTANCE:
        case Pid::SIZE_SPATIUM_DEPENDENT:
        case Pid::PLACEMENT: return text || line;
        case Pid::TEXT_STYLE:
        case Pid::TEXT:
        case Pid::TEXT_SCRIPT_ALIGN:
        case Pid::TEXT_LINE_SPACING:
        case Pid::FRAME_TYPE:
        case Pid::FRAME_PADDING:
        case Pid::FRAME_WIDTH:
        case Pid::FRAME_ROUND:
        case Pid::FRAME_FG_COLOR:
        case Pid::FRAME_BG_COLOR:
        case Pid::MUSICAL_SYMBOLS_SCALE:
        case Pid::MUSIC_SYMBOL_SIZE:
        case Pid::TEXT_LINKED_TO_MASTER: return text;
        default: return false;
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

bool fixed_spatium_property(Pid pid) {
    return pid == Pid::OFFSET2 || pid == Pid::SLUR_UOFF1 || pid == Pid::SLUR_UOFF2 || pid == Pid::SLUR_UOFF3 || pid == Pid::SLUR_UOFF4 ||
           pid == Pid::BEND_VERTEX_OFF;
}

double unit_scale(const EngravingItem &item, const AuthoredOverrideEntry &entry) {
    return entry.unit == AuthoredOverrideUnit::SPATIUM    ? item.style().spatium() :
           entry.unit == AuthoredOverrideUnit::MILLIMETRE ? ::engrave::score::dpmm :
                                                            1.0;
}

PropertyValue effective_value(const EngravingItem &item, const AuthoredOverrideEntry &entry) {
    if (entry.flags == PropertyFlags::STYLED) return item.property_default(entry.pid);
    if (entry.unit == AuthoredOverrideUnit::NATIVE) return entry.value;
    const double scale = unit_scale(item, entry);
    if (property_type(entry.pid) == PType::POINT) return entry.value.value<PointF>() * scale;
    return entry.value.to_double() * scale;
}

} // namespace

bool nested_spanner_role(AuthoredChildRole role) {
    return role == AuthoredChildRole::HOLD_LINE || role == AuthoredChildRole::TAPPING_SLUR_ABOVE ||
           role == AuthoredChildRole::TAPPING_SLUR_BELOW;
}

AuthoredOverrideTable::~AuthoredOverrideTable() noexcept = default;
AuthoredOverrideTable::AuthoredOverrideTable(const AuthoredOverrideTable &) = default;
AuthoredOverrideTable::AuthoredOverrideTable(AuthoredOverrideTable &&) noexcept = default;
AuthoredOverrideTable &AuthoredOverrideTable::operator=(const AuthoredOverrideTable &) = default;
AuthoredOverrideTable &AuthoredOverrideTable::operator=(AuthoredOverrideTable &&) noexcept = default;

const AuthoredOverrideEntry *AuthoredOverrideTable::find(AuthoredChildKey child, Pid pid) const {
    auto &entries = storage_.read().entries;
    const auto it = entry_position(entries, child, pid);
    return it != entries.end() && it->child == child && it->pid == pid ? &*it : nullptr;
}

void AuthoredOverrideTable::set(AuthoredOverrideEntry entry) {
    auto &entries = storage_.ensure().entries;
    auto it = entry_position(entries, entry.child, entry.pid);
    if (it != entries.end() && it->child == entry.child && it->pid == entry.pid)
        *it = loia::move(entry);
    else
        entries.insert(it, loia::move(entry));
}

void AuthoredOverrideTable::erase(AuthoredChildKey child, Pid pid) {
    if (!storage_) return;
    auto &entries = storage_.ensure().entries;
    auto it = entry_position(entries, child, pid);
    if (it != entries.end() && it->child == child && it->pid == pid) entries.erase(it);
}

const AuthoredOverrideCarrier *AuthoredOverrideTable::carrier(AuthoredChildKey child) const {
    auto &carriers = storage_.read().carriers;
    const auto it = carrier_position(carriers, child);
    return it != carriers.end() && it->child == child ? &*it : nullptr;
}

void AuthoredOverrideTable::set_carrier(AuthoredOverrideCarrier carrier) {
    auto &carriers = storage_.ensure().carriers;
    auto it = carrier_position(carriers, carrier.child);
    if (it != carriers.end() && it->child == carrier.child)
        *it = loia::move(carrier);
    else
        carriers.insert(it, loia::move(carrier));
}

void AuthoredOverrideTable::erase_carrier(AuthoredChildKey child) {
    if (!storage_) return;
    auto &carriers = storage_.ensure().carriers;
    auto it = carrier_position(carriers, child);
    if (it != carriers.end() && it->child == child) carriers.erase(it);
}

bool AuthoredOverrideTable::has_entries(AuthoredChildKey child) const {
    auto &entries = storage_.read().entries;
    auto it = entry_position(entries, child, Pid::SUBTYPE);
    return it != entries.end() && it->child == child;
}

template <typename Item>
static auto override_table_for(Item *owner)
    -> loia::conditional_t<loia::is_const_v<Item>, const AuthoredOverrideTable *, AuthoredOverrideTable *> {
    using Tremolo = loia::conditional_t<loia::is_const_v<Item>, const TremoloTwoChord, TremoloTwoChord>;
    if (!owner) return nullptr;
    switch (owner->type()) {
        case ElementType::TAPPING: return &to_tapping(owner)->authored_overrides;
        case ElementType::CHORD: return &to_chord(owner)->authored_overrides;
        case ElementType::NOTE: return &to_note(owner)->authored_overrides;
        case ElementType::MMREST:
        case ElementType::REST: return &to_rest(owner)->authored_overrides;
        case ElementType::TUPLET: return &to_tuplet(owner)->authored_overrides;
        case ElementType::BEAM: return &to_beam(owner)->authored_overrides;
        case ElementType::TREMOLO_TWOCHORD: return &static_cast<Tremolo *>(owner)->authored_overrides;
        default: return owner->is_spanner() ? &to_spanner(owner)->authored_overrides : nullptr;
    }
}

AuthoredOverrideTable *authored_override_table(EngravingItem *owner) { return override_table_for(owner); }

const AuthoredOverrideTable *authored_override_table(const EngravingItem *owner) { return override_table_for(owner); }

loia::usize spanner_segment_bound(const Spanner &spanner) {
    const auto end = spanner.tick2();
    auto *first = spanner.score()->tick2measure(spanner.tick());
    loia::usize count = 1;
    for (auto *m = first ? first->next_measure() : nullptr; m && m->tick() <= end; m = m->next_measure()) ++count;
    return count;
}

bool valid_child_key(const EngravingItem &owner, AuthoredChildKey key) {
    if (key.direction > 1 || (key.direction && key.role != AuthoredChildRole::BEAM_FRAGMENT)) return false;
    if (key.role == AuthoredChildRole::SEGMENT_TEXT && owner.is_hammer_on_pull_off()) {
        const auto *spanner = to_spanner(&owner);
        loia::u32 count = 0;
        for (auto *cr = spanner->find_start_cr(); cr && cr->is_chord() && cr->tick() < spanner->tick2(); cr = to_chord(cr)->next()) ++count;
        return key.ordinal < spanner_segment_bound(*spanner) && key.subordinal < count;
    }
    if (key.subordinal > 1 || (key.subordinal && !nested_spanner_role(key.role) && key.role != AuthoredChildRole::PAREN_LEFT &&
                               key.role != AuthoredChildRole::PAREN_RIGHT))
        return false;
    switch (key.role) {
        case AuthoredChildRole::STEM:
        case AuthoredChildRole::HOOK:
        case AuthoredChildRole::STEM_SLASH: return !key.ordinal && owner.is_chord();
        case AuthoredChildRole::DOT: {
            if (owner.is_mm_rest())
                return key.ordinal < loia::u32(to_mm_rest(&owner)->actual_dots()) || authored_override_table(&owner)->carrier(key);
            const auto *cr = owner.is_note() ? to_note(&owner)->chord() : owner.is_rest() ? to_chord_rest(&owner) : nullptr;
            return cr && key.ordinal < loia::u32(cr->actual_dots());
        }
        case AuthoredChildRole::PAREN_LEFT:
        case AuthoredChildRole::PAREN_RIGHT:
            return owner.is_chord() && key.subordinal == 1 &&
                   (key.ordinal < static_cast<const Chord &>(owner).note_parentheses().size() ||
                    (key.ordinal == ~loia::u32{0} && authored_override_table(&owner)->carrier(key)));
        case AuthoredChildRole::TUPLET_NUMBER: return !key.ordinal && owner.is_tuplet();
        case AuthoredChildRole::BEAM_FRAGMENT: {
            if (!owner.is_beam()) return owner.type() == ElementType::TREMOLO_TWOCHORD && !key.ordinal;
            const auto members = to_beam(&owner)->source_elements();
            return key.ordinal < beam_fragment_bound(members);
        }
        case AuthoredChildRole::SPANNER_SEGMENT: return owner.is_spanner() && key.ordinal < spanner_segment_bound(*to_spanner(&owner));
        case AuthoredChildRole::SEGMENT_TEXT: return owner.is_guitar_bend() && key.ordinal < spanner_segment_bound(*to_spanner(&owner));
        case AuthoredChildRole::HOLD_LINE:
            return owner.is_guitar_bend() && (key.subordinal ? key.ordinal < spanner_segment_bound(*to_spanner(&owner)) : !key.ordinal);
        case AuthoredChildRole::TAPPING_SLUR_ABOVE:
        case AuthoredChildRole::TAPPING_SLUR_BELOW: return owner.is_tapping();
        default: return false;
    }
}

namespace {
template <typename Item>
Item *routed_owner(Item &owner, AuthoredChildKey key, Pid pid) {
    if (key.role == AuthoredChildRole::STEM && pid == Pid::USER_LEN && owner.is_chord()) return &owner;
    if (key.role == AuthoredChildRole::TUPLET_NUMBER && number_style_property(pid) && owner.is_tuplet()) return &owner;
    if (key.role == AuthoredChildRole::SPANNER_SEGMENT && owner.is_text_line_base()) {
        const auto &properties = TextLineBase::text_line_base_property_ids();
        if (pid == Pid::TEXT_STYLE || loia::find(properties.begin(), properties.end(), pid) != properties.end()) return &owner;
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
        for (loia::u32 i = 0; i < key.ordinal; ++i) ensure_source_carrier(owner, table, {AuthoredChildRole::DOT, i});
    table.set_carrier({key, carrier_type(owner, key), owner.master_score()->eid_register()->new_eid(false)});
}
} // namespace

loia::Optional<PropertyValue> child_override(const EngravingItem &owner, AuthoredChildKey key, Pid pid) {
    if (!valid_child_key(owner, key)) return loia::nullopt;
    if (key.role == AuthoredChildRole::STEM && pid == Pid::USER_LEN && owner.is_chord())
        return static_cast<const Chord &>(owner).stem_user_length();
    if (auto *routed = routed_owner(owner, key, pid)) return routed->get_property(pid);
    const auto *table = authored_override_table(&owner);
    const auto *entry = table ? table->find(key, pid) : nullptr;
    return entry ? loia::Optional(effective_value(owner, *entry)) : loia::nullopt;
}

bool accepts_child_override(const EngravingItem &owner, AuthoredChildKey key, Pid pid) {
    return valid_child_key(owner, key) && (routed_owner(owner, key, pid) || supported_property(key.role, pid));
}

bool set_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags) {
    if (!accepts_child_override(owner, key, pid)) return false;
    return load_child_override(owner, key, pid, value, flags);
}

// During import, durations and spanner endpoints can still be unresolved. Keep dormant records intact.
bool load_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags) {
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
    if (!table) return false;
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
    table->set(loia::move(entry));
    if (pid == Pid::SIZE_SPATIUM_DEPENDENT) {
        for (auto &point : table->edit_entries()) {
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

void apply_dot_overrides(const EngravingItem &owner, loia::u32 ordinal, NoteDotData &dot) {
    dot.authored_ordinal = ordinal;
    dot.offset = PointF();
    dot.autoplace = true;
    dot.z = default_z(ElementType::NOTEDOT);
    dot.color = owner.configuration()->default_color();
    dot.visible = owner.is_note() ? static_cast<const Note &>(owner).display_visible() : owner.visible();

    const auto *table = authored_override_table(&owner);
    if (!table) return;
    const AuthoredChildKey key{AuthoredChildRole::DOT, ordinal};
    for (const auto &entry : table->entries()) {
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
    for (const auto &entry : table.entries()) {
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
    for (const auto &entry : table.entries()) {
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
    for (const auto &entry : table.entries()) {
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

void apply_chord_parenthesis_overrides(const Chord &chord, loia::u32 group_idx, bool is_left, const NoteParenthesisInfo &info,
                                       ParenthesisData &paren) {
    paren.offset = PointF();
    paren.autoplace = true;
    paren.z = default_z(ElementType::PARENTHESIS);
    paren.color = chord.get_property(Pid::COLOR).value<Color>();
    const auto notes = info.notes();
    paren.visible = loia::any_of(notes.begin(), notes.end(), [](const Note *note) noexcept { return note->display_visible(); });
    paren.direction = is_left ? DirectionH::LEFT : DirectionH::RIGHT;

    const AuthoredOverrideTable &table = chord.authored_overrides;
    const AuthoredChildKey key{is_left ? AuthoredChildRole::PAREN_LEFT : AuthoredChildRole::PAREN_RIGHT, group_idx, 0, 1};
    for (const auto &entry : table.entries()) {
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

    if (key.role == AuthoredChildRole::TUPLET_NUMBER && owner.is_tuplet()) {
        text.color = owner.color();
        text.visible = owner.visible();
        text.has_symbol_scale = true;
        for (Pid pid :
             loia::Array{Pid::FONT_FACE, Pid::FONT_STYLE, Pid::FONT_SIZE, Pid::ALIGN, Pid::POSITION, Pid::SIZE_SPATIUM_DEPENDENT}) {
            apply_styled_prop(pid, owner.get_property(pid));
        }
    }

    if (!table) return;
    for (const auto &entry : table->entries()) {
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
            case Pid::TEXT: text.content = parse_rich_text_xml(value.value<loia::String>()); break;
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
    for (const auto &entry : table->entries()) {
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
    for (const auto &entry : table.entries()) {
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
    for (const auto &entry : table->entries()) {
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
    const bool on_staff =
        !owner.is_glissando() && !owner.is_note_line() && (!owner.is_text_line() || owner.anchor() != Spanner::Anchor::NOTE);
    apply_line_segment_entries(owner, authored_override_table(&owner), key, seg_type, def_color, owner.visible(), owner.z(),
                               owner.autoplace(), min_dist_sid, on_staff, seg);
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

void apply_guitar_bend_hold_overrides(const GuitarBend &bend, rendering::score::LayoutDataStore &store) {
    GuitarBend::LayoutData *ldata = store.mut_data(bend);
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
    for (const auto &entry : table.entries()) {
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

void apply_guitar_bend_hold_overrides(GuitarBend &bend) {
    static_cast<void>(bend.mutldata());
    if (auto *store = bend.score() ? bend.score()->layout_data_store() : nullptr) {
        apply_guitar_bend_hold_overrides(bend, *store);
    }
}

void apply_guitar_bend_hold_segment_overrides(const GuitarBend &bend, loia::u32 seg_idx, GuitarBendHoldSegmentData &seg) {
    const GuitarBend::LayoutData *ldata = bend.ldata();
    const AuthoredChildKey key{AuthoredChildRole::HOLD_LINE, seg_idx, 0, 1};
    apply_line_segment_entries(bend, authored_override_table(&bend), key, ElementType::GUITAR_BEND_HOLD_SEGMENT, ldata->hold_color,
                               ldata->hold_visible, ldata->hold_z, ldata->hold_autoplace, Sid::NOSTYLE, true, seg);
}

void clone_authored_overrides(AuthoredOverrideTable &destination, const AuthoredOverrideTable &source, EIDRegister &registry) {
    destination = source;
    if (destination.carriers().empty()) return;
    for (auto &carrier : destination.edit_carriers()) {
        const bool group = carrier.child.subordinal == 1 &&
                           (carrier.child.role == AuthoredChildRole::PAREN_LEFT || carrier.child.role == AuthoredChildRole::PAREN_RIGHT);
        carrier.legacy_eid = registry.new_eid(group);
    }
}

} // namespace engrave::score
