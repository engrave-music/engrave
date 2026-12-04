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

#ifndef MU_ENGRAVING_SYNTHESIZERSTATE_H
#define MU_ENGRAVING_SYNTHESIZERSTATE_H

#include <initializer_list>

#include <loia/span.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "global/types/text_ops.h"

namespace mu::engraving {
struct SynthesizerState;

struct XmlWriter;
struct XmlReader;

//---------------------------------------------------------
//   IdValue
//---------------------------------------------------------

struct IdValue {
    int id = 0;
    loia::String data;

    IdValue() {}

    IdValue(int input_id, const loia::String &input_data) : id(input_id), data(input_data) {}
};

//---------------------------------------------------------
//   SynthesizerGroup
//---------------------------------------------------------

struct SynthesizerGroup : loia::Vec<IdValue> {

public:
    const loia::String &name() const { return name_; }

    void set_name(const loia::String &s) { name_ = s; }

    SynthesizerGroup() : loia::Vec<IdValue>() {}

    SynthesizerGroup(const char *n, loia::Vec<IdValue> l) : loia::Vec<IdValue>(loia::move(l)), name_(muse::text_ops::from_utf8(n)) {}

private:
    loia::String name_;
};

//---------------------------------------------------------
//   SynthesizerState
//---------------------------------------------------------

struct SynthesizerState : loia::Vec<SynthesizerGroup> {

public:
    SynthesizerState(std::initializer_list<SynthesizerGroup> l) { append_range(loia::Span<const SynthesizerGroup>(l.begin(), l.size())); }

    SynthesizerState() : loia::Vec<SynthesizerGroup>() {}

    void write(XmlWriter &, bool force = false) const;
    void read(XmlReader &);
    SynthesizerGroup group(const loia::String &name) const;
    bool is_default_synth_soundfont();
    int cc_to_use() const;
    int method() const;

    bool is_default() const { return is_default_; }

    void set_is_default(bool val) { is_default_ = val; }

private:

    bool is_default_ = true;
};
} // namespace mu::engraving
#endif
