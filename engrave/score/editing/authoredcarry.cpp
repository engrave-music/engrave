// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

extern "C++" {
namespace engrave::score {

loia::Vec<DroppedOverride> carry_overrides(const EngravingItem &from, EngravingItem &to) {
    LayoutReadBarrier barrier;
    loia::Vec<DroppedOverride> dropped;
    if (!(from.is_chord() || from.is_rest()) || !(to.is_chord() || to.is_rest())) return dropped;
    const bool same_kind = from.type() == to.type();
    const bool in_place = &from == &to;
    if (!in_place) {
        if (to.visible() != from.visible()) to.set_property(Pid::VISIBLE, from.visible());
        to.set_property_flags(Pid::VISIBLE, from.property_flags(Pid::VISIBLE));
        if (to.color() != from.color()) to.set_property(Pid::COLOR, PropertyValue::from_value(from.color()));
        to.set_property_flags(Pid::COLOR, from.property_flags(Pid::COLOR));
        to.set_appearance_linked_to_master(from.is_appearance_linked_to_master());
    }

    auto transfer = [&](const EngravingItem &source, EngravingItem *dest) {
        const auto &table = *authored_override_table(&source);
        const auto keep = [&](AuthoredChildKey key) {
            if (!dest) return false;
            if (key.role == AuthoredChildRole::DOT) return key.ordinal < loia::u32(to_chord_rest(&to)->actual_dots());
            if (in_place) return true;
            return source.is_chord() && (key.role == AuthoredChildRole::STEM || key.role == AuthoredChildRole::HOOK ||
                                         key.role == AuthoredChildRole::STEM_SLASH);
        };
        AuthoredOverrideTable carried;
        for (const auto &entry : table.entries()) {
            if (keep(entry.child))
                carried.edit_entries().push_back(entry);
            else
                dropped.push_back({source.eid(), entry.child, entry.pid});
        }
        for (const auto &carrier : table.carriers())
            if (keep(carrier.child)) carried.edit_carriers().push_back(carrier);
        if (dest) *authored_override_table(dest) = loia::move(carried);
    };
    transfer(from, same_kind ? &to : nullptr);
    if (from.is_chord()) {
        auto *next = to.is_chord() ? to_chord(&to) : nullptr;
        const auto *chord = to_chord(&from);
        if (next)
            next->set_stem_user_length(chord->stem_user_length());
        else if (!chord->stem_user_length().is_zero())
            dropped.push_back({from.eid(), {AuthoredChildRole::STEM}, Pid::USER_LEN});
        loia::usize i = 0;
        for (auto *note : chord->notes()) {
            transfer(*note, next && i < next->notes().size() ? next->notes()[i] : nullptr);
            ++i;
        }
    }
    return dropped;
}

void MutationSession::carry(const EngravingItem &from, EngravingItem &to) {
    auto dropped = carry_overrides(from, to);
    dropped_overrides.append_range(dropped.as_span());
}

} // namespace engrave::score
} // extern "C++"
