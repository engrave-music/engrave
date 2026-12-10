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
#include <loia/utility.h>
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

    inline IdValue() {}

    inline IdValue(int input_id, const loia::String &input_data) : id(input_id), data(input_data) {}
};

//---------------------------------------------------------
//   SynthesizerGroup
//---------------------------------------------------------

struct SynthesizerGroup : loia::Vec<IdValue> {

public:
    inline const loia::String &name() const { return name_; }

    inline void set_name(const loia::String &s) { name_ = s; }

    inline SynthesizerGroup() : loia::Vec<IdValue>() {}

    inline SynthesizerGroup(const char *n, loia::Vec<IdValue> l) : loia::Vec<IdValue>(loia::move(l)), name_(muse::text_ops::from_utf8(n)) {}

private:
    loia::String name_;
};

//---------------------------------------------------------
//   SynthesizerState
//---------------------------------------------------------

struct SynthesizerState : loia::Vec<SynthesizerGroup> {

public:
    inline SynthesizerState() : loia::Vec<SynthesizerGroup>() {}

    void write(XmlWriter &, bool force = false) const;
    void read(XmlReader &);
    SynthesizerGroup group(const loia::String &name) const;
    bool is_default_synth_soundfont();
    int cc_to_use() const;
    int method() const;

    inline bool is_default() const { return is_default_; }

    inline void set_is_default(bool val) { is_default_ = val; }

private:

    bool is_default_ = true;
};
} // namespace mu::engraving
