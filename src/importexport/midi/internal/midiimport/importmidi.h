// SPDX-License-Identifier: GPL-3.0-only
#ifndef IMPORTMIDI_H
#define IMPORTMIDI_H

#include <loia/str_view.h>

#include "engraving/engravingerrors.h"

namespace mu::engraving {
struct MasterScore;
} // namespace mu::engraving

namespace mu::iex::midi {
//! Reads a complete SMF 0/1 or karaoke file. A failed conversion may leave the score partially populated.
engraving::Err import_midi_from_buffer(engraving::MasterScore *score, loia::StrView bytes);
} // namespace mu::iex::midi

#endif // IMPORTMIDI_H
