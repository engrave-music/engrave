// SPDX-License-Identifier: GPL-3.0-only
module engrave.io.mscx:read_internal;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import :xml;
import :read;

namespace engrave::score {

namespace rw {
// Older native files store authored elements inside display MMRs. Restore source
// ownership once during loading, before timeline/repeat/tie finalization.
void restore_mm_rest_sources(Measure &source, Measure &legacy);
} // namespace rw

namespace compat {
struct TremoloCompat {
    DummyParentOr<Chord> parent;
    TremoloSingleChord *single = nullptr;
    TremoloTwoChord *two = nullptr;
};
} // namespace compat

template <typename Context>
AuthoredChildKey &read_child_key(const EngravingItem &item, Context &ctx) {
    return ctx.child_keys[&item];
}

template <typename Context>
EngravingItem *read_child_owner(EngravingItem &item, Context &) {
    auto *owner = item.ownership_parent_item();
    if (!owner) return nullptr;
    return authored_override_table(owner) ? owner : nullptr;
}

template <typename Context>
void begin_child_read(EngravingItem &item, AuthoredChildKey key, Context &ctx) {
    read_child_key(item, ctx) = key;
}

template <typename Context>
void read_child_property(EngravingItem &carrier, Pid pid, const PropertyValue &value, PropertyFlags flags, Context &ctx) {
    auto *owner = read_child_owner(carrier, ctx);
    const auto key = read_child_key(carrier, ctx);
    if (!owner || key.role == AuthoredChildRole::NONE) return;
    auto &table = *authored_override_table(owner);
    if (!table.carrier(key)) table.set_carrier({key, carrier.type(), carrier.master_score()->eid_register()->new_eid(false)});
    loia::Vec<AuthoredOverrideEntry> points;
    if (pid == Pid::SIZE_SPATIUM_DEPENDENT)
        for (const auto &entry : table.entries())
            if (entry.child == key && property_type(entry.pid) == PType::POINT) points.push_back(entry);
    load_child_override(*owner, key, pid, value, flags);
    for (const auto &entry : points) table.set(entry);
}

template <typename Context>
void finish_child_read(EngravingItem &item, Context &ctx, bool final = true) {
    auto *owner = read_child_owner(item, ctx);
    const auto key = read_child_key(item, ctx);
    if (!owner || key.role == AuthoredChildRole::NONE) return;
    auto &table = *authored_override_table(owner);
    // Legacy wire coordinates use the final carrier policy even when its unit tag followed an offset.
    for (auto &entry : table.edit_entries()) {
        if (entry.child != key || property_type(entry.pid) != PType::POINT) continue;
        const bool fixed = entry.pid == Pid::OFFSET2 || entry.pid == Pid::SLUR_UOFF1 || entry.pid == Pid::SLUR_UOFF2 ||
                           entry.pid == Pid::SLUR_UOFF3 || entry.pid == Pid::SLUR_UOFF4 || entry.pid == Pid::BEND_VERTEX_OFF;
        entry.unit = fixed || item.offset_is_spatium_dependent() ? AuthoredOverrideUnit::SPATIUM : AuthoredOverrideUnit::MILLIMETRE;
    }
    const auto *old = table.carrier(key);
    auto eid = item.eid();
    if (!eid.is_valid()) eid = old ? old->legacy_eid : item.master_score()->eid_register()->new_eid(false);
    table.set_carrier({key, item.type(), eid, old ? old->track : engrave::base::nidx});
    if (final) ctx.child_keys.erase(&item);
}

struct AuthoredChildReadState {
    EngravingItem *owner = nullptr;
    AuthoredChildKey key;
    ElementType type = ElementType::INVALID;
    EID eid = EID::invalid();
    track_idx_t track = engrave::base::nidx;
    bool offset_is_spatium_dependent = true;
    bool on_staff = false;
    bool place_above = false;
    loia::Optional<TextStyleType> text_style_type;
};

inline AuthoredChildReadState begin_authored_child_read(EngravingItem &owner, AuthoredChildKey key, ElementType type) {
    AuthoredChildReadState state;
    state.owner = &owner;
    state.key = key;
    state.type = type;
    if (const auto *table = authored_override_table(&owner))
        if (const auto *old = table->carrier(key)) state.track = old->track;
    return state;
}

inline void record_authored_child_property(AuthoredChildReadState &state, Pid pid, const PropertyValue &value, PropertyFlags flags) {
    if (!state.owner || state.key.role == AuthoredChildRole::NONE) return;
    auto *table = authored_override_table(state.owner);
    if (!table) return;
    if (!table->carrier(state.key))
        table->set_carrier({state.key, state.type, state.owner->master_score()->eid_register()->new_eid(false)});
    loia::Vec<AuthoredOverrideEntry> points;
    if (pid == Pid::SIZE_SPATIUM_DEPENDENT)
        for (const auto &entry : table->entries())
            if (entry.child == state.key && property_type(entry.pid) == PType::POINT) points.push_back(entry);
    load_child_override(*state.owner, state.key, pid, value, flags);
    for (const auto &entry : points) table->set(entry);
}

inline void finish_authored_child_read(AuthoredChildReadState &state) {
    if (!state.owner || state.key.role == AuthoredChildRole::NONE) return;
    auto *table = authored_override_table(state.owner);
    if (!table) return;
    // Legacy wire coordinates use the final carrier policy even when its unit tag followed an offset.
    for (auto &entry : table->edit_entries()) {
        if (entry.child != state.key || property_type(entry.pid) != PType::POINT) continue;
        const bool fixed = entry.pid == Pid::OFFSET2 || entry.pid == Pid::SLUR_UOFF1 || entry.pid == Pid::SLUR_UOFF2 ||
                           entry.pid == Pid::SLUR_UOFF3 || entry.pid == Pid::SLUR_UOFF4 || entry.pid == Pid::BEND_VERTEX_OFF;
        entry.unit = fixed || state.offset_is_spatium_dependent ? AuthoredOverrideUnit::SPATIUM : AuthoredOverrideUnit::MILLIMETRE;
    }
    const auto *old = table->carrier(state.key);
    auto eid = state.eid;
    if (!eid.is_valid()) eid = old ? old->legacy_eid : state.owner->master_score()->eid_register()->new_eid(false);
    table->set_carrier({state.key, state.type, eid, state.track});
}

namespace read {

struct ConnectorInfoReader final : ConnectorInfo {
    ConnectorInfoReader(XmlReader &e, ReadContext *ctx, EngravingItem *current, int track = -1);
    ConnectorInfoReader(XmlReader &e, ReadContext *ctx, Score *current, int track = -1);

    inline ConnectorInfoReader *prev() const { return static_cast<ConnectorInfoReader *>(prev_); }

    inline ConnectorInfoReader *next() const { return static_cast<ConnectorInfoReader *>(next_); }

    EngravingItem *connector();
    const EngravingItem *connector() const;
    EngravingItem *release_connector();

    bool read();
    void update();
    void add_to_score(bool paste_mode);

    static void read_connector(loia::Box<ConnectorInfoReader> info, XmlReader &e, ReadContext &ctx);

    static void read_add_connector(ChordRest *item, ConnectorInfoReader *info, bool paste_mode);
    static void read_add_connector(Measure *item, ConnectorInfoReader *info, bool paste_mode);
    static void read_add_connector(Note *item, ConnectorInfoReader *info, bool paste_mode);
    static void read_add_connector(Score *item, ConnectorInfoReader *info, bool paste_mode);

private:
    void read_endpoint_location(Location &l);
    Fraction cur_tick() const;

    XmlReader *reader_ = nullptr;
    ReadContext *ctx_ = nullptr;
    EngravingItem *connector_ = nullptr;
    EngravingObject *connector_receiver_ = nullptr;
};

struct MeasureRead {
    static void read_measure(Measure *measure, XmlReader &xml, ReadContext &ctx, int staff_idx);

private:
    static void read_voice(Measure *measure, XmlReader &e, ReadContext &ctx, int staff_idx, bool irregular);
};

struct StaffRead {
    static void read_staff(Score *score, XmlReader &, ReadContext &ctx);
};

} // namespace read
} // namespace engrave::score
