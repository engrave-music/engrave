#pragma once

#include <base/str_view.h>

#include "engraving/engravingerrors.h"

namespace mu::engraving {
struct MasterScore;
} // namespace mu::engraving

namespace music {
//! typed entry for the MIDI/KAR importer.
//!
//! `bytes` is the complete Standard MIDI File (SMF 0/1) image, including
//! karaoke lyric/text meta events. The caller supplies the file bytes in memory.
//! On success the score has parts, measures, notes, lyrics, keys,
//! tempo and chord symbols populated by the ordinary MuseScore MIDI-import
//! pipeline; the caller remains responsible for layout/setup.
//!
//! The importer keeps process-global options/cache state only for the duration
//! of the call and removes its temporary entry before returning.  A non-NoError
//! result must be treated as a failed import (the score may be partially
//! populated).
mu::engraving::Err import_midi_score(mu::engraving::MasterScore *score, base::StrView bytes);
} // namespace music
