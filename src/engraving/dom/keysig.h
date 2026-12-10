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

#pragma once

#include <loia/string.h>

#include "engravingitem.h"
#include "key.h"

namespace mu::engraving {
struct Factory;
struct Segment;

struct KeySig final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::KEYSIG)

    M_PROPERTY2(bool, is_courtesy, set_is_courtesy, false)

public:

    double mag_impl() const;

    void set_key(Key concert_key, Key transposed_key);
    void set_key(Key concert_key);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return ownership_parent() ? (Measure *) ownership_parent()->ownership_parent() : nullptr; }

    inline Key key() const { return sig_.key(); }

    inline Key concert_key() const { return sig_.concert_key(); }

    inline const loia::Vec<CustDef> &custom_key_defs() const { return sig_.custom_key_defs(); }

    inline int deg_in_key(int degree) const { return sig_.deg_in_key(degree); }

    inline SymId sym_in_key(SymId sym, int degree) const { return sig_.sym_in_key(sym, degree); }

    inline bool is_custom() const { return sig_.custom(); }

    inline bool is_atonal() const { return sig_.is_atonal(); }

    bool is_change() const;

    inline const KeySigEvent &key_sig_event() const { return sig_; }

    bool operator==(const KeySig &) const;
    void change_key_sig_event(const KeySigEvent &);

    inline void set_key_sig_event(const KeySigEvent &e) { sig_ = e; }

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) { show_courtesy_ = v; }

    inline KeyMode mode() const { return sig_.mode(); }

    inline void set_mode(KeyMode v) { sig_.set_mode(v); }

    inline JianpuNumbering jianpu_numbering() const { return sig_.jianpu_numbering(); }

    inline void set_jianpu_numbering(JianpuNumbering v) { sig_.set_jianpu_numbering(v); }

    inline Key jianpu_tonic_key() const { return sig_.jianpu_tonic_key(); }

    inline void set_jianpu_tonic_key(Key v) { sig_.set_jianpu_tonic_key(v); }

    inline KeyMode jianpu_tonic_mode() const { return sig_.jianpu_tonic_mode(); }

    inline void set_jianpu_tonic_mode(KeyMode v) { sig_.set_jianpu_tonic_mode(v); }

    PointF staff_offset_impl() const;

    inline bool hide_naturals() const { return hide_naturals_; }

    inline void set_hide_naturals(bool hide) { hide_naturals_ = hide; }

    inline void set_for_instrument_change(bool for_instrument_change) { sig_.set_for_instrument_change(for_instrument_change); }

    inline bool for_instrument_change() const { return sig_.for_instrument_change(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue property_default_impl(Pid id) const;
    EngravingObject *property_delegate_impl(Pid) const;

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Vec<KeySym> key_symbols;
        loia::String jianpu_label; // drawn instead of key_symbols on a Jianpu staff, e.g. "1=C"
    };
    DECLARE_LAYOUTDATA_METHODS(KeySig)

private:
    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    KeySig(DummyParentOr<Segment>);
    KeySig(const KeySig &);

    void add_layout(SymId sym, int line);

    bool show_courtesy_;
    bool hide_naturals_; // used in layout to override score style (needed for the Continuous panel)
    KeySigEvent sig_;
};

inline KeySig *to_key_sig(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_key_sig());
    return static_cast<KeySig *>(e);
}

inline const KeySig *to_key_sig(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_key_sig());
    return static_cast<const KeySig *>(e);
}
} // namespace mu::engraving
