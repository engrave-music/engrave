#pragma once

#include <loia/arc.h>
#include <loia/vec.h>

#include "gpbeat.h"

namespace mu::iex::guitarpro {
struct GPVoice {

    inline void add_gp_beat(const loia::Arc<GPBeat> &b) { beats_value.push_back(b); }

    inline void set_id(int id) { id_value = id; }

    inline void set_position(int pos) { pos_value = pos; }

    inline int position() const { return pos_value; }

    inline const loia::Vec<loia::Arc<GPBeat>> &beats() const { return beats_value; }

private:

    int id_value = -1; // imported id
    int pos_value = 0; // for defining correct track number
    loia::Vec<loia::Arc<GPBeat>> beats_value;
};
} // namespace mu::iex::guitarpro
