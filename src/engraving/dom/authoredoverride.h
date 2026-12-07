/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/optional.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../infrastructure/eid.h"
#include "property.h"

namespace mu::engraving {
struct Chord;
struct ChordHookData;
struct ChordStemData;
struct ChordStemSlashData;
struct EngravingItem;
struct EngravingObject;
struct GuitarBend;
struct GuitarBendHoldSegmentData;
struct GuitarBendSegmentData;
struct LineSegmentDataBase;
struct NoteDotData;
struct NoteParenthesisInfo;
struct ParenthesisData;
struct SLine;
struct SlurTieSegmentData;
struct Tapping;
struct TappingHalfSlurData;
struct ValueTextData;
class EIDRegister;

enum class AuthoredChildRole : loia::u8 {
    NONE,
    STEM,
    HOOK,
    STEM_SLASH,
    DOT,
    PAREN_LEFT,
    PAREN_RIGHT,
    TUPLET_NUMBER,
    BEAM_FRAGMENT,
    SPANNER_SEGMENT,
    SEGMENT_TEXT,
    // Nested spanners use subordinal 0 for the parent, 1 for segment ordinals.
    HOLD_LINE,
    TAPPING_SLUR_ABOVE,
    TAPPING_SLUR_BELOW
};

// Direction qualifies the legacy fragment ordinal; it is not a system/page key.
struct AuthoredChildKey {
    AuthoredChildRole role = AuthoredChildRole::NONE;
    loia::u8 direction = 0;
    loia::u32 ordinal = 0;
    loia::u32 subordinal = 0;
    AuthoredChildKey() = default;

    AuthoredChildKey(AuthoredChildRole role, loia::u32 ordinal = 0, loia::u8 direction = 0, loia::u32 subordinal = 0)
        : role(role), direction(direction), ordinal(ordinal), subordinal(subordinal) {}

    bool operator==(const AuthoredChildKey &) const noexcept = default;
    bool operator!=(const AuthoredChildKey &) const noexcept = default;

    bool operator<(const AuthoredChildKey &other) const noexcept {
        if (role != other.role) return role < other.role;
        if (ordinal != other.ordinal) return ordinal < other.ordinal;
        if (subordinal != other.subordinal) return subordinal < other.subordinal;
        return direction < other.direction;
    }

    bool operator<=(const AuthoredChildKey &other) const noexcept { return !(other < *this); }

    bool operator>(const AuthoredChildKey &other) const noexcept { return other < *this; }

    bool operator>=(const AuthoredChildKey &other) const noexcept { return !(*this < other); }
};

enum class AuthoredOverrideUnit : loia::u8 { NATIVE, SPATIUM, MILLIMETRE };

struct AuthoredOverrideEntry {
    AuthoredChildKey child;
    Pid pid = Pid::END;
    PropertyValue value;
    PropertyFlags flags = PropertyFlags::NOSTYLE;
    AuthoredOverrideUnit unit = AuthoredOverrideUnit::NATIVE;
};

struct AuthoredOverrideCarrier {
    AuthoredChildKey child;
    ElementType type = ElementType::INVALID;
    EID legacy_eid = EID::invalid();
    track_idx_t track = muse::nidx;
};

struct AuthoredOverrideTable {
    loia::Vec<AuthoredOverrideEntry> entries;
    loia::Vec<AuthoredOverrideCarrier> carriers;

    const AuthoredOverrideEntry *find(AuthoredChildKey child, Pid pid) const;
    void set(AuthoredOverrideEntry entry);
    void erase(AuthoredChildKey child, Pid pid);
    const AuthoredOverrideCarrier *carrier(AuthoredChildKey child) const;
    void set_carrier(AuthoredOverrideCarrier carrier);
    void erase_carrier(AuthoredChildKey child);
    bool has_entries(AuthoredChildKey child) const;
};

bool nested_spanner_role(AuthoredChildRole role);
AuthoredOverrideTable *authored_override_table(EngravingItem *owner);
const AuthoredOverrideTable *authored_override_table(const EngravingItem *owner);
// Values use engine property units; the table retains normalized wire coordinates.
loia::Optional<PropertyValue> child_override(const EngravingItem &owner, AuthoredChildKey key, Pid pid);
bool set_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags);
bool reset_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid);
void apply_dot_overrides(const EngravingItem &owner, loia::u32 ordinal, NoteDotData &dot);
void apply_stem_overrides(const Chord &chord, ChordStemData &stem);
void apply_hook_overrides(const Chord &chord, ChordHookData &hook);
void apply_stem_slash_overrides(const Chord &chord, ChordStemSlashData &slash);
void apply_chord_parenthesis_overrides(const Chord &chord, loia::u32 group_idx, bool is_left, const NoteParenthesisInfo &info,
                                       ParenthesisData &paren);
void apply_value_text_overrides(const EngravingItem &owner, AuthoredChildKey key, ValueTextData &text);
void apply_slur_tie_segment_overrides(const EngravingItem &owner, AuthoredChildKey key, SlurTieSegmentData &seg);
void apply_tapping_half_slur_overrides(const Tapping &tapping, AuthoredChildRole role, bool tab_staff, TappingHalfSlurData &slur);
void apply_line_segment_overrides(const SLine &owner, AuthoredChildKey key, LineSegmentDataBase &seg);
void apply_guitar_bend_segment_overrides(const GuitarBend &owner, AuthoredChildKey key, GuitarBendSegmentData &seg);
void apply_guitar_bend_hold_overrides(const GuitarBend &bend);
void apply_guitar_bend_hold_segment_overrides(const GuitarBend &bend, loia::u32 seg_idx, GuitarBendHoldSegmentData &seg);
void clone_authored_overrides(AuthoredOverrideTable &destination, const AuthoredOverrideTable &source, EIDRegister &registry);

} // namespace mu::engraving
