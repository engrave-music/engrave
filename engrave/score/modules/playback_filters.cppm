// SPDX-License-Identifier: GPL-3.0-only
module;
#include "engrave/base/macros/global.h"

module engrave.engraving.playback:filters;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :renderer_api;

namespace engrave::score {

struct PartiallyTiedNoteInfo {
    const RepeatSegment *repeat = nullptr;
    const Note *note = nullptr;

    inline bool is_valid() const { return repeat && note; }
};

PartiallyTiedNoteInfo find_outgoing_note_in_previous_repeat(const Note *incoming_note, const RenderingContext &ctx);
PartiallyTiedNoteInfo find_incoming_note_in_next_repeat(const Note *outgoing_note, const RenderingContext &ctx);
bool notes_in_same_repeat(const Score *score, const Note *note1, const Note *note2, const int tick_position_offset);

template <class T>
struct FilterBase {
    static bool is_item_playable(const EngravingItem *item, const RenderingContext &ctx) {
        IF_ASSERT_FAILED(item) { return false; }

        return T::is_playable(item, ctx);
    }
};

struct ChordFilter : FilterBase<ChordFilter> {
protected:
    friend struct FilterBase<ChordFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};

struct TremoloFilter : FilterBase<TremoloFilter> {
protected:
    friend struct FilterBase<TremoloFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};

struct SpannerFilter : FilterBase<SpannerFilter> {
    //!HACK Unfortunately, the behavior of different types of "spanners" is not consistent in terms of
    //!     calculation of their durations. This hack would not be actual once we'll get rid of "anchors" system
    static int spanner_actual_duration_ticks(const Spanner *spanner, const int nominal_duration_ticks);
    static bool is_multi_staff_spanner(const Spanner *spanner);

protected:
    friend struct FilterBase<SpannerFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};

} // namespace engrave::score
