// SPDX-License-Identifier: GPL-3.0-only
module;

#include <loia/macros/assert.h>

export module engrave.iex.midi;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;

// --- src/importexport/midi/internal/midiimport/importmidi.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::iex::midi {
//! Reads a complete SMF 0/1 or karaoke file. A failed conversion may leave the score partially populated.
engraving::Err import_midi_from_buffer(engraving::MasterScore *score, loia::StrView bytes);
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_chordname.h ---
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

export namespace mu::iex::midi {
struct MTrack;

namespace MidiChordName {
void find_chord_names(const loia::BTreeMultiMap<int, MTrack> &tracks);
void set_chord_names(loia::Vec<MTrack> &tracks);
} // namespace MidiChordName
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_clef.h ---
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

export namespace mu::iex::midi { namespace MidiClef {
bool has_g_fclefs(const engraving::InstrumentTemplate *templ);
void create_clefs(engraving::Staff *staff, int index_of_operation, bool is_drum_track);
engraving::ClefType clef_type_from_average_pitch(int average_pitch);
}} // namespace mu::iex::midi::MidiClef

// --- src/importexport/midi/internal/midiimport/importmidi_drum.h ---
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

export namespace mu::iex::midi {
struct MTrack;

namespace MidiDrum {
void split_drum_voices(loia::BTreeMultiMap<int, MTrack> &tracks);
void split_drum_tracks(loia::BTreeMultiMap<int, MTrack> &tracks);
void set_staff_bracket_for_drums(loia::Vec<MTrack> &tracks);
} // namespace MidiDrum
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_fraction.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction {
    ReducedFraction();
    ReducedFraction(int z, int n);
    explicit ReducedFraction(const engraving::Fraction &);

    inline engraving::Fraction fraction() const { return engraving::Fraction(numerator_, denominator_); }

    inline int numerator() const { return numerator_; }

    inline int denominator() const { return denominator_; }

    static ReducedFraction from_ticks(int ticks);
    ReducedFraction reduced() const;

    inline ReducedFraction abs_value() const { return ReducedFraction(loia::abs(numerator_), loia::abs(denominator_)); }

    inline double to_double() const { return numerator_ * 1.0 / denominator_; }

    int ticks() const;
    void reduce();

    inline bool is_identical_to(const ReducedFraction &f) const { return f.numerator_ == numerator_ && f.denominator_ == denominator_; }

    ReducedFraction &operator+=(const ReducedFraction &);
    ReducedFraction &operator-=(const ReducedFraction &);
    ReducedFraction &operator*=(const ReducedFraction &);
    ReducedFraction &operator*=(int);
    ReducedFraction &operator/=(const ReducedFraction &);
    ReducedFraction &operator/=(int);

    inline ReducedFraction operator+(const ReducedFraction &v) const { return ReducedFraction(*this) += v; }

    inline ReducedFraction operator-(const ReducedFraction &v) const { return ReducedFraction(*this) -= v; }

    inline ReducedFraction operator*(const ReducedFraction &v) const { return ReducedFraction(*this) *= v; }

    inline ReducedFraction operator*(int v) const { return ReducedFraction(*this) *= v; }

    inline ReducedFraction operator/(const ReducedFraction &v) const { return ReducedFraction(*this) /= v; }

    inline ReducedFraction operator/(int v) const { return ReducedFraction(*this) /= v; }

    bool operator==(const ReducedFraction &) const noexcept;
    loia::StrongOrdering operator<=>(const ReducedFraction &) const noexcept;

private:
    void prevent_overflow();

    int numerator_;
    int denominator_;
};

ReducedFraction to_muse_score_ticks(int tick, int old_division, bool is_division_in_tps);
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_key.h ---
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

export namespace mu::iex::midi {
struct MTrack;

namespace MidiKey {
void assign_key_list_to_staff(const engraving::KeyList &kl, engraving::Staff *staff);
void recognize_main_key_sig(loia::Vec<MTrack> &tracks);
} // namespace MidiKey
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_lyrics.h ---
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

export namespace mu::iex::midi {
struct MidiFile;
struct MTrack;

namespace MidiLyrics {
void extract_lyrics_to_midi_data(const MidiFile *mf);
void set_lyrics_to_score(loia::Vec<MTrack> &tracks);
loia::Vec<loia::String> make_lyrics_list_for_ui();
} // namespace MidiLyrics
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_meter.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction;

namespace MidiTuplet {
struct TupletData;
} // namespace MidiTuplet

namespace Meter {
enum class DurationType : char { NOTE, REST };

bool is_simple(const ReducedFraction &bar_fraction);
bool is_compound(const ReducedFraction &bar_fraction);
bool is_complex(const ReducedFraction &bar_fraction);
bool is_duple(const ReducedFraction &bar_fraction);
bool is_triple(const ReducedFraction &bar_fraction);
bool is_quadruple(const ReducedFraction &bar_fraction);
bool is_quintuple(const ReducedFraction &bar_fraction);
bool is_septuple(const ReducedFraction &bar_fraction);

ReducedFraction beat_length(const ReducedFraction &bar_fraction);

struct DivisionInfo;

DivisionInfo metric_divisions_of_bar(const ReducedFraction &bar_fraction);
DivisionInfo metric_divisions_of_tuplet(const MidiTuplet::TupletData &tuplet, int tuplet_start_level);

// result in vector: first elements - all tuplets info, one at the end - bar division info
loia::Vec<DivisionInfo> division_info(const ReducedFraction &bar_fraction, const loia::Vec<MidiTuplet::TupletData> &tuplets_in_bar);

// tick is counted from the beginning of bar
int level_of_tick(const ReducedFraction &tick, const loia::Vec<DivisionInfo> &divs_info);

loia::Vec<int> metric_levels_of_bar(const ReducedFraction &bar_fraction, const loia::Vec<DivisionInfo> &divs_info,
                                    const ReducedFraction &min_duration);

bool is_simple_note_duration(const ReducedFraction &duration); // quarter, half, eighth, 16th ...

// division lengths of bar, each can be a tuplet length
loia::Vec<ReducedFraction> divisions_of_bar_for_tuplets(const ReducedFraction &bar_fraction);

// duration and all tuplets should belong to the same voice
// nested tuplets are not allowed
loia::Vec<loia::Pair<ReducedFraction, engraving::TDuration>>
to_duration_list(const ReducedFraction &start_tick_in_bar, const ReducedFraction &end_tick_in_bar, const ReducedFraction &bar_fraction,
                 const loia::Vec<MidiTuplet::TupletData> &tuplets_in_bar, DurationType duration_type, bool use_dots,
                 bool print_rest_remains = true);
} // namespace Meter
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_operation.h ---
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

export namespace mu::iex::midi {
// all enums below should have default indexes like 0, 1, 2...
// text names for enum items are in TracksModel class

namespace MidiOperations {
enum class QuantValue { Q_4 = 0, Q_8, Q_16, Q_32, Q_64, Q_128, Q_256, Q_512, Q_1024, Q_INVALID = -1 };

enum class VoiceCount { V_1 = 0, V_2, V_3, V_4 };

enum class Swing { NONE = 0, SWING, SHUFFLE };

enum class TimeSigNumerator { TWO = 0, THREE, FOUR, FIVE, SIX, SEVEN, NINE, TWELVE, FIFTEEN, TWENTY_ONE };

enum class TimeSigDenominator { TWO = 0, FOUR, EIGHT, SIXTEEN, THIRTY_TWO };
} // namespace MidiOperations
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_simplify.h ---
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

export namespace mu::iex::midi {
struct MTrack;

namespace Simplify {
void simplify_durations_for_drums(loia::BTreeMultiMap<int, MTrack> &tracks, const engraving::TimeSigMap *sigmap);
void simplify_durations_not_drums(loia::BTreeMultiMap<int, MTrack> &tracks, const engraving::TimeSigMap *sigmap);
} // namespace Simplify
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_swing.h ---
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

export namespace mu::iex::midi { namespace Swing {
void detect_swing(engraving::Staff *staff, MidiOperations::Swing swing_type);
}} // namespace mu::iex::midi::Swing

// --- src/importexport/midi/internal/midiimport/importmidi_tempo.h ---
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

export namespace mu::iex::midi {
struct MTrack;
struct ReducedFraction;

namespace MidiTempo {
ReducedFraction time2_tick(double time, double ticks_per_sec);
double find_basic_tempo(const loia::BTreeMultiMap<int, MTrack> &tracks, bool is_human_performance);
void set_tempo(const loia::BTreeMultiMap<int, MTrack> &tracks, engraving::Score *score);
} // namespace MidiTempo
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_tie.h ---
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

export namespace mu::iex::midi { namespace MidiTie {
bool is_tied_for(const engraving::Segment *seg, mu::engraving::track_idx_t strack, mu::engraving::voice_idx_t voice);
bool is_tied_back(const engraving::Segment *seg, mu::engraving::track_idx_t strack, mu::engraving::voice_idx_t voice);

struct TieStateMachine {
    enum class State : char { UNTIED, TIED_FOR, TIED_BOTH, TIED_BACK };

    void add_seg(const engraving::Segment *seg, mu::engraving::track_idx_t strack);

    inline State state() const { return state_; }

private:
    loia::FlatSet<mu::engraving::voice_idx_t> tied_voices;
    State state_ = State::UNTIED;
};

#ifndef NDEBUG
bool are_ties_consistent(const engraving::Staff *staff);
#endif
}} // namespace mu::iex::midi::MidiTie

// --- src/importexport/midi/internal/midiimport/importmidi_timeline.h ---
export namespace mu::iex::midi {

struct MidiEventId {
    loia::u32 index = kInvalidIndex;
    loia::u32 generation = 0;
    static constexpr loia::u32 kInvalidIndex = ~loia::u32{0};

    constexpr bool valid() const noexcept { return index != kInvalidIndex; }

    constexpr explicit operator bool() const noexcept { return valid(); }

    constexpr bool operator==(const MidiEventId &) const noexcept = default;
};

// Chords and tuplets refer to each other's entries across splits and insertions.
// Paged slot storage keeps live Event addresses stable on growth while generational
// MidiEventId handles catch stale references after erasure and slot reuse.
template <typename Event>
struct MidiTimeline {
    using key_type = ReducedFraction;

    static constexpr loia::u32 kPageShift = 8;
    static constexpr loia::u32 kPageSize = 1u << kPageShift;
    static constexpr loia::u32 kPageMask = kPageSize - 1;
    static constexpr loia::u32 kNullIndex = MidiEventId::kInvalidIndex;

    MidiTimeline() = default;

    MidiTimeline(const MidiTimeline &other) {
        for (const auto entry : other.entries()) {
            insert(entry.tick, entry.event);
        }
    }

    MidiTimeline(MidiTimeline &&other) noexcept
        : pages_(loia::move(other.pages_)), index_(loia::move(other.index_)), head_(loia::exchange(other.head_, nullptr)),
          tail_(loia::exchange(other.tail_, nullptr)), free_head_(loia::exchange(other.free_head_, nullptr)),
          next_fresh_(loia::exchange(other.next_fresh_, 0)), size_(loia::exchange(other.size_, 0)) {}

    MidiTimeline &operator=(MidiTimeline other) noexcept {
        swap(other);
        return *this;
    }

    void swap(MidiTimeline &other) noexcept {
        pages_.swap(other.pages_);
        index_.swap(other.index_);
        loia::swap(head_, other.head_);
        loia::swap(tail_, other.tail_);
        loia::swap(free_head_, other.free_head_);
        loia::swap(next_fresh_, other.next_fresh_);
        loia::swap(size_, other.size_);
    }

    friend void swap(MidiTimeline &lhs, MidiTimeline &rhs) noexcept { lhs.swap(rhs); }

    [[nodiscard]] loia::usize size() const noexcept { return size_; }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] bool is_live(MidiEventId id) const noexcept {
        if (!id.valid() || id.index >= next_fresh_) {
            return false;
        }
        const Slot &s = slot_at(id.index);
        return s.value.has_value() && s.generation == id.generation;
    }

    [[nodiscard]] const ReducedFraction &tick(MidiEventId id) const {
        LOIA_DEBUG_ASSERT(is_live(id));
        return slot_at(id.index).tick;
    }

    [[nodiscard]] Event &event(MidiEventId id) {
        LOIA_DEBUG_ASSERT(is_live(id));
        return *slot_at(id.index).value;
    }

    [[nodiscard]] const Event &event(MidiEventId id) const {
        LOIA_DEBUG_ASSERT(is_live(id));
        return *slot_at(id.index).value;
    }

    [[nodiscard]] MidiEventId first() const noexcept { return head_ ? make_id(*head_) : MidiEventId{}; }

    [[nodiscard]] MidiEventId last() const noexcept { return tail_ ? make_id(*tail_) : MidiEventId{}; }

    [[nodiscard]] MidiEventId next(MidiEventId id) const noexcept {
        if (!id.valid()) {
            return {};
        }
        LOIA_DEBUG_ASSERT(is_live(id));
        const Slot *next_s = slot_at(id.index).next;
        return next_s ? make_id(*next_s) : MidiEventId{};
    }

    [[nodiscard]] MidiEventId prev(MidiEventId id) const noexcept {
        if (!id.valid()) {
            return last();
        }
        LOIA_DEBUG_ASSERT(is_live(id));
        const Slot *prev_s = slot_at(id.index).prev;
        return prev_s ? make_id(*prev_s) : MidiEventId{};
    }

    [[nodiscard]] MidiEventId lower_bound(const ReducedFraction &time) const {
        const auto pos = index_.lower_bound(time);
        return (pos == index_.end()) ? MidiEventId{} : make_id(slot_at(pos->second));
    }

    [[nodiscard]] MidiEventId upper_bound(const ReducedFraction &time) const {
        const auto pos = index_.upper_bound(time);
        return (pos == index_.end()) ? MidiEventId{} : make_id(slot_at(pos->second));
    }

    [[nodiscard]] loia::Pair<MidiEventId, MidiEventId> equal_range(const ReducedFraction &time) const {
        const auto [lo, hi] = index_.equal_range(time);
        return {
            (lo == index_.end()) ? MidiEventId{} : make_id(slot_at(lo->second)),
            (hi == index_.end()) ? MidiEventId{} : make_id(slot_at(hi->second)),
        };
    }

    MidiEventId insert(const ReducedFraction &tick, const Event &event) { return insert_impl(tick, event); }

    MidiEventId insert(const ReducedFraction &tick, Event &&event) { return insert_impl(tick, loia::move(event)); }

    MidiEventId erase(MidiEventId id) {
        LOIA_DEBUG_ASSERT(is_live(id));
        if (!is_live(id)) {
            return {};
        }

        Slot &s = slot_at(id.index);
        auto pos = index_.lower_bound(s.tick);
        while (pos != index_.end() && pos->second != id.index) {
            ++pos;
        }
        LOIA_DEBUG_ASSERT(pos != index_.end());
        if (pos != index_.end()) {
            index_.erase(pos);
        }

        Slot *prev_s = s.prev;
        Slot *next_s = s.next;
        if (prev_s != nullptr) {
            prev_s->next = next_s;
        } else {
            head_ = next_s;
        }
        if (next_s != nullptr) {
            next_s->prev = prev_s;
        } else {
            tail_ = prev_s;
        }

        s.value.reset();
        ++s.generation;
        s.prev = nullptr;
        s.next = free_head_;
        free_head_ = &s;
        --size_;

        return next_s ? make_id(*next_s) : MidiEventId{};
    }

    void clear() noexcept {
        for (Slot *s = head_; s != nullptr;) {
            Slot *next_s = s->next;
            s->value.reset();
            ++s->generation;
            s->prev = nullptr;
            s->next = free_head_;
            free_head_ = s;
            s = next_s;
        }
        index_.clear();
        head_ = nullptr;
        tail_ = nullptr;
        size_ = 0;
    }

private:
    struct Slot {
        Slot *next = nullptr;
        Slot *prev = nullptr;
        ReducedFraction tick;
        loia::u32 self_idx = kNullIndex;
        loia::u32 generation = 0;
        loia::Optional<Event> value;
    };

    struct SlotPage {
        loia::Array<Slot, kPageSize> slots;
    };

public:
    struct EntryRef {
        MidiEventId id;
        const ReducedFraction &tick;
        Event &event;
    };

    struct ConstEntryRef {
        MidiEventId id;
        const ReducedFraction &tick;
        const Event &event;
    };

    struct EntrySentinel {};

    template <bool IsConst>
    struct EntryIterator {
        using SlotPtr = loia::conditional_t<IsConst, const Slot *, Slot *>;
        using Ref = loia::conditional_t<IsConst, ConstEntryRef, EntryRef>;

        SlotPtr slot = nullptr;
        SlotPtr stop = nullptr;

        [[nodiscard]] Ref operator*() const noexcept {
            LOIA_DEBUG_ASSERT(slot != nullptr && slot->value.has_value());
            return Ref{MidiEventId{slot->self_idx, slot->generation}, slot->tick, *slot->value};
        }

        EntryIterator &operator++() noexcept {
            LOIA_DEBUG_ASSERT(slot != nullptr);
            slot = slot->next;
            return *this;
        }

        [[nodiscard]] bool operator==(EntrySentinel) const noexcept { return slot == stop || slot == nullptr; }
    };

    // Read-only or in-place-mutating forward range view over live slots.
    // Callers must not insert into or erase from the same MidiTimeline during iteration;
    // use MidiEventId handles with next()/erase() when mutating timeline structure.
    template <bool IsConst>
    struct EntryRange {
        using SlotPtr = loia::conditional_t<IsConst, const Slot *, Slot *>;

        SlotPtr begin_slot = nullptr;
        SlotPtr stop_slot = nullptr;

        [[nodiscard]] EntryIterator<IsConst> begin() const noexcept { return EntryIterator<IsConst>{begin_slot, stop_slot}; }

        [[nodiscard]] EntrySentinel end() const noexcept { return {}; }
    };

    [[nodiscard]] EntryRange<false> entries() noexcept { return EntryRange<false>{head_, nullptr}; }

    [[nodiscard]] EntryRange<true> entries() const noexcept { return EntryRange<true>{head_, nullptr}; }

    [[nodiscard]] EntryRange<false> entries(MidiEventId from, MidiEventId to = {}) noexcept {
        LOIA_DEBUG_ASSERT(!from.valid() || is_live(from));
        LOIA_DEBUG_ASSERT(!to.valid() || is_live(to));
        return EntryRange<false>{
            from.valid() ? &slot_at(from.index) : nullptr,
            to.valid() ? &slot_at(to.index) : nullptr,
        };
    }

    [[nodiscard]] EntryRange<true> entries(MidiEventId from, MidiEventId to = {}) const noexcept {
        LOIA_DEBUG_ASSERT(!from.valid() || is_live(from));
        LOIA_DEBUG_ASSERT(!to.valid() || is_live(to));
        return EntryRange<true>{
            from.valid() ? &slot_at(from.index) : nullptr,
            to.valid() ? &slot_at(to.index) : nullptr,
        };
    }

    [[nodiscard]] EntryRange<false> entries_at(const ReducedFraction &time) {
        const auto [lo, hi] = index_.equal_range(time);
        return EntryRange<false>{
            (lo == index_.end()) ? nullptr : &slot_at(lo->second),
            (hi == index_.end()) ? nullptr : &slot_at(hi->second),
        };
    }

    [[nodiscard]] EntryRange<true> entries_at(const ReducedFraction &time) const {
        const auto [lo, hi] = index_.equal_range(time);
        return EntryRange<true>{
            (lo == index_.end()) ? nullptr : &slot_at(lo->second),
            (hi == index_.end()) ? nullptr : &slot_at(hi->second),
        };
    }

private:
    Slot &slot_at(loia::u32 idx) noexcept { return pages_[idx >> kPageShift]->slots[idx & kPageMask]; }

    const Slot &slot_at(loia::u32 idx) const noexcept { return pages_[idx >> kPageShift]->slots[idx & kPageMask]; }

    static MidiEventId make_id(const Slot &s) noexcept { return MidiEventId{s.self_idx, s.generation}; }

    Slot &allocate_slot() {
        if (free_head_ != nullptr) {
            Slot *s = free_head_;
            free_head_ = s->next;
            return *s;
        }
        if (next_fresh_ == pages_.size() * kPageSize) {
            pages_.push_back(loia::make_box<SlotPage>());
        }
        const loia::u32 idx = next_fresh_++;
        Slot &s = slot_at(idx);
        s.self_idx = idx;
        return s;
    }

    template <typename E>
    MidiEventId insert_impl(const ReducedFraction &tick, E &&event) {
        auto pos = index_.upper_bound(tick);
        Slot *next_s = (pos == index_.end()) ? nullptr : &slot_at(pos->second);
        Slot &s = allocate_slot();

        struct SlotGuard {
            MidiTimeline &self;
            Slot *slot;
            bool committed = false;

            ~SlotGuard() noexcept {
                if (!committed) {
                    slot->value.reset();
                    slot->prev = nullptr;
                    slot->next = self.free_head_;
                    self.free_head_ = slot;
                }
            }
        } guard{*this, &s};

        s.value.emplace(loia::forward<E>(event));
        index_.emplace_hint(pos, tick, s.self_idx);
        guard.committed = true;

        s.tick = tick;
        Slot *prev_s = (next_s == nullptr) ? tail_ : next_s->prev;
        s.prev = prev_s;
        s.next = next_s;
        if (prev_s != nullptr) {
            prev_s->next = &s;
        } else {
            head_ = &s;
        }
        if (next_s != nullptr) {
            next_s->prev = &s;
        } else {
            tail_ = &s;
        }
        ++size_;

        return MidiEventId{s.self_idx, s.generation};
    }

    loia::Vec<loia::Box<SlotPage>> pages_;
    loia::BTreeMultiMap<ReducedFraction, loia::u32> index_;
    Slot *head_ = nullptr;
    Slot *tail_ = nullptr;
    Slot *free_head_ = nullptr;
    loia::u32 next_fresh_ = 0;
    loia::usize size_ = 0;
};

} // namespace mu::iex::midi

template <>
struct loia::Hash<mu::iex::midi::MidiEventId> {
    using is_avalanching = void;

    [[nodiscard]] constexpr loia::u64 operator()(const mu::iex::midi::MidiEventId &id) const noexcept {
        const loia::u64 packed = (static_cast<loia::u64>(id.generation) << 32) | static_cast<loia::u64>(id.index);
        return loia::Hash<loia::u64>{}(packed);
    }
};

// --- src/importexport/midi/internal/midiimport/importmidi_beat.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction;
struct MidiChord;
struct MTrack;

namespace MidiBeat {
void remove_every2nd_beat(loia::BTreeSet<ReducedFraction> &beat_set);
void find_beat_locations(const MidiTimeline<MidiChord> &all_chords, engraving::TimeSigMap *sigmap, double ticks_per_sec);

void adjust_chords_to_beats(loia::BTreeMultiMap<int, MTrack> &tracks);
void set_time_signature(engraving::TimeSigMap *sigmap);
} // namespace MidiBeat
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_quant.h ---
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

export namespace mu::iex::midi {
struct MidiChord;
struct MTrack;
struct ReducedFraction;

namespace MidiTuplet {
struct TupletData;
} // namespace MidiTuplet

namespace Quantize {
ReducedFraction quant_value_to_fraction(MidiOperations::QuantValue quant_value);
MidiOperations::QuantValue fraction_to_quant_value(const ReducedFraction &fraction);
MidiOperations::QuantValue default_quant_value_from_preferences();

ReducedFraction find_quant_for_range(const MidiTimeline<MidiChord> &chords, MidiEventId beg, MidiEventId end,
                                     const ReducedFraction &basic_quant);

ReducedFraction find_quantized_tuplet_chord_on_time(const ReducedFraction &on_time, const ReducedFraction &tuplet_len,
                                                    const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start);

ReducedFraction find_quantized_chord_on_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

// <offTime, resulting quant>
loia::Pair<ReducedFraction, ReducedFraction>
find_quantized_tuplet_note_off_time(const ReducedFraction &on_time, const ReducedFraction &off_time, const ReducedFraction &tuplet_len,
                                    const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start);

// <offTime, resulting quant>
loia::Pair<ReducedFraction, ReducedFraction> find_quantized_note_off_time(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                                          const ReducedFraction &basic_quant);

ReducedFraction find_min_quantized_on_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

ReducedFraction find_max_quantized_tuplet_off_time(const ReducedFraction &on_time, const MidiChord &chord,
                                                   const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio,
                                                   const ReducedFraction &range_start);

ReducedFraction find_max_quantized_off_time(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

ReducedFraction find_on_time_tuplet_quant_error(const ReducedFraction &on_time, const ReducedFraction &tuplet_len,
                                                const ReducedFraction &tuplet_ratio, const ReducedFraction &range_start);

ReducedFraction find_on_time_quant_error(const ReducedFraction &on_time, const MidiChord &chord, const ReducedFraction &basic_quant);

ReducedFraction find_off_time_tuplet_quant_error(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                 const ReducedFraction &tuplet_len, const ReducedFraction &tuplet_ratio,
                                                 const ReducedFraction &range_start);

ReducedFraction find_off_time_quant_error(const ReducedFraction &on_time, const ReducedFraction &off_time,
                                          const ReducedFraction &basic_quant);

void set_if_human_performance(const loia::BTreeMultiMap<int, MTrack> &tracks, engraving::TimeSigMap *sigmap);

ReducedFraction quantize_value(const ReducedFraction &value, const ReducedFraction &quant);

ReducedFraction quant_for_len(const ReducedFraction &note_len, const ReducedFraction &basic_quant);

ReducedFraction quantize_to_large(const ReducedFraction &time, const ReducedFraction &quant);

void quantize_chords(MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets,
                     const engraving::TimeSigMap *sigmap, const ReducedFraction &basic_quant);
} // namespace Quantize
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_tuplet.h ---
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

export namespace mu::iex::midi {
struct MidiChord;
struct MidiNote;
struct MTrack;

namespace MidiTuplet {
struct TupletInfo;

struct TupletData {
    int voice;
    ReducedFraction on_time;
    ReducedFraction len;
    int tuplet_number;
    loia::Vec<engraving::DurationElement *> elements;
};

struct TupletLimits {
    // ratio - for conversion from tuplet durations to regular durations
    // for example, 8th note in triplet * 3/2 = regular 8th note
    ReducedFraction ratio;
    int min_note_count;
    int min_note_count_add_voice;
    int min_note_count_staccato;
    int min_note_count_human;
};

const TupletLimits &tuplet_limits(int tuplet_number);

void remove_empty_tuplets(MTrack &track);

bool has_non_trivial_chord(const ReducedFraction &chord_on_time, const loia::Vec<MidiNote> &notes, const ReducedFraction &tuplet_on_time,
                           const ReducedFraction &tuplet_len);

bool is_tuplet_useless(int voice, const ReducedFraction &on_time, const ReducedFraction &len, const ReducedFraction &max_chord_length,
                       const MidiTimeline<MidiChord> &chords);

MidiEventId remove_tuplet(MidiEventId tuplet_id, MidiTimeline<TupletData> &tuplets, const ReducedFraction &max_chord_length,
                          MidiTimeline<MidiChord> &chords);

MidiEventId remove_tuplet_if_empty(MidiEventId tuplet_id, MidiTimeline<TupletData> &tuplets, const ReducedFraction &max_chord_length,
                                   MidiTimeline<MidiChord> &chords);

const TupletInfo &tuplet_from_id(int id, const loia::Vec<TupletInfo> &tuplets);
TupletInfo &tuplet_from_id(int id, loia::Vec<TupletInfo> &tuplets);

loia::Pair<ReducedFraction, ReducedFraction> tuplet_interval(const TupletInfo &tuplet, const MidiTimeline<MidiChord> &chords,
                                                             const ReducedFraction &basic_quant);

loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>>
find_tuplet_intervals(const loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant);

loia::Vec<TupletData> find_tuplets_in_bar_for_duration(int voice, const ReducedFraction &bar_start_tick,
                                                       const ReducedFraction &duration_on_time, const ReducedFraction &duration_len,
                                                       const MidiTimeline<TupletData> &tuplet_events);

loia::Vec<MidiEventId> find_tuplets_for_time_range(int voice, const ReducedFraction &on_time, const ReducedFraction &len,
                                                   const MidiTimeline<TupletData> &tuplet_events, bool strict_comparison);

MidiEventId find_tuplet_containing_time(int voice, const ReducedFraction &time, const MidiTimeline<TupletData> &tuplet_events,
                                        bool strict_comparison);

// Find tuplets and set bar indexes

void find_all_tuplets(MidiTimeline<TupletData> &tuplets, MidiTimeline<MidiChord> &chords, const engraving::TimeSigMap *sigmap,
                      const ReducedFraction &basic_quant);

ReducedFraction find_on_time_between_chords(MidiEventId chord_id, const MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant,
                                            const ReducedFraction &bar_start);

#ifndef NDEBUG

bool are_all_tuplets_referenced(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events);

bool are_tuplet_references_valid(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplet_events);

bool is_tuplet_range_ok(const ReducedFraction &chord_on_time, const MidiChord &chord, const MidiTimeline<TupletData> &tuplets);

bool are_tuplet_ranges_ok(const MidiTimeline<MidiChord> &chords, const MidiTimeline<TupletData> &tuplets);

bool are_all_tuplets_different(const MidiTimeline<TupletData> &tuplets);

#endif
} // namespace MidiTuplet
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_tuplet_detect.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction;
struct MidiChord;

namespace MidiTuplet {
struct TupletInfo;

loia::Vec<TupletInfo> detect_tuplets(MidiEventId start_bar_chord_id, MidiEventId end_bar_chord_id, const ReducedFraction &start_bar_tick,
                                     const ReducedFraction &bar_fraction, MidiTimeline<MidiChord> &chords,
                                     const ReducedFraction &basic_quant, int bar_index);
} // namespace MidiTuplet
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_tuplet_filter.h ---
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

export namespace mu::iex::midi {
struct MidiChord;
struct ReducedFraction;

namespace MidiTuplet {
struct TupletInfo;

void filter_tuplets(loia::Vec<TupletInfo> &tuplets, const MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant);
} // namespace MidiTuplet
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_tuplet_tonotes.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction;

namespace MidiTuplet {
struct TupletData;

void add_element_to_tuplet(int voice, const ReducedFraction &on_time, const ReducedFraction &len, engraving::DurationElement *el,
                           MidiTimeline<TupletData> &tuplets);

void create_tuplet_notes(engraving::Staff *staff, const MidiTimeline<TupletData> &tuplets);

#ifndef NDEBUG
bool have_tuplets_enough_elements(const engraving::Staff *staff);
#endif
} // namespace MidiTuplet
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_tuplet_voice.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction;
struct MidiChord;

namespace MidiTuplet {
struct TupletInfo;

struct TiedTuplet {
    int tuplet_id;
    int voice;
    MidiEventId chord;                // chord the tuplet is tied with
    loia::Vec<int> tied_note_indexes; // indexes of tied notes of that chord
};

int tuplet_voice_limit();

void set_voices_from_prev_bars(loia::Vec<TiedTuplet> &back_tied_tuplets, loia::Vec<TupletInfo> &tuplets,
                               loia::BTreeSet<int> &pending_tuplets, const loia::HashSet<MidiEventId> &pending_non_tuplets,
                               loia::BTreeMap<int, loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>>> &tuplet_intervals,
                               loia::BTreeMap<int, loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>>> &back_tuplet_intervals,
                               MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant, const ReducedFraction &bar_start);

bool exclude_extra_voice_tuplets(loia::Vec<TupletInfo> &tuplets, loia::Vec<MidiEventId> &non_tuplets,
                                 loia::Vec<TiedTuplet> &back_tied_tuplets, const MidiTimeline<MidiChord> &chords,
                                 const ReducedFraction &basic_quant, const ReducedFraction &bar_start, int bar_index);

loia::Vec<TiedTuplet> find_back_tied_tuplets(const MidiTimeline<MidiChord> &chords, const loia::Vec<TupletInfo> &tuplets,
                                             const ReducedFraction &prev_bar_start, const ReducedFraction &start_bar_tick,
                                             const ReducedFraction &basic_quant, int current_bar_index);

void assign_voices(loia::Vec<TupletInfo> &tuplets, loia::Vec<MidiEventId> &non_tuplets, loia::Vec<TiedTuplet> &back_tied_tuplets,
                   MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant, const ReducedFraction &bar_start, int bar_index);

loia::Pair<ReducedFraction, ReducedFraction> chord_interval(MidiEventId chord_id, const MidiTimeline<MidiChord> &chords,
                                                            const ReducedFraction &basic_quant, const ReducedFraction &bar_start);

#ifndef NDEBUG

bool have_overlapping_voices(const loia::Vec<MidiEventId> &non_tuplets, const loia::Vec<TupletInfo> &tuplets,
                             const loia::Vec<TiedTuplet> &back_tied_tuplets, const MidiTimeline<MidiChord> &chords,
                             const ReducedFraction &basic_quant, const ReducedFraction &bar_start);

#endif
} // namespace MidiTuplet
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_voice.h ---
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

export namespace mu::iex::midi {
struct MTrack;
struct MidiChord;

namespace MidiTuplet {
struct TupletData;
} // namespace MidiTuplet

namespace MidiVoice {
loia::usize to_int_voice_count(MidiOperations::VoiceCount value);
int voice_limit();
bool separate_voices(loia::BTreeMultiMap<int, MTrack> &tracks, const engraving::TimeSigMap *sigmap);

bool split_chord_to_voice(MidiEventId &chord_id, const loia::HashSet<int> &notes_to_move, int new_voice, MidiTimeline<MidiChord> &chords,
                          MidiTimeline<MidiTuplet::TupletData> &tuplets,
                          loia::BTreeMultiMap<ReducedFraction, MidiEventId> &inserted_tuplets, const ReducedFraction &max_chord_length,
                          bool allow_parallel_tuplets = false);

#ifndef NDEBUG

bool are_voices_same(const MidiTimeline<MidiChord> &chords, const MidiTimeline<MidiTuplet::TupletData> &tuplets);

#endif
} // namespace MidiVoice
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midishared/generalmidi.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::iex::midi {
// General MIDI Level 1 program numbers
enum class GM1Program : loia::u8 {
    // 0-7: Piano
    ACOUSTIC_GRAND_PIANO = 0,
    BRIGHT_ACOUSTIC_PIANO,
    ELECTRIC_GRAND_PIANO,
    HONKY_TONK_PIANO,
    ELECTRIC_PIANO1,
    ELECTRIC_PIANO2,
    HARPSICHORD,
    CLAVI,
    // 8-15: Chromatic Percussion
    CELESTA,
    GLOCKENSPIEL,
    MUSIC_BOX,
    VIBRAPHONE,
    MARIMBA,
    XYLOPHONE,
    TUBULAR_BELLS,
    DULCIMER,
    // 16-23: Organ
    DRAWBAR_ORGAN,
    PERCUSSIVE_ORGAN,
    ROCK_ORGAN,
    CHURCH_ORGAN,
    REED_ORGAN,
    ACCORDION,
    HARMONICA,
    TANGO_ACCORDION,
    // 24-31: Guitar
    ACOUSTIC_GUITAR_NYLON,
    ACOUSTIC_GUITAR_STEEL,
    ELECTRIC_GUITAR_JAZZ,
    ELECTRIC_GUITAR_CLEAN,
    ELECTRIC_GUITAR_MUTED,
    OVERDRIVEN_GUITAR,
    DISTORTION_GUITAR,
    GUITAR_HARMONICS,
    // 32-39: Bass
    ACOUSTIC_BASS,
    ELECTRIC_BASS_FINGER,
    ELECTRIC_BASS_PICK,
    FRETLESS_BASS,
    SLAP_BASS1,
    SLAP_BASS2,
    SYNTH_BASS1,
    SYNTH_BASS2,
    // 40-47: Strings
    VIOLIN,
    VIOLA,
    CELLO,
    CONTRABASS,
    TREMOLO_STRINGS,
    PIZZICATO_STRINGS,
    ORCHESTRAL_HARP,
    TIMPANI,
    // 48-55: Ensemble
    STRING_ENSEMBLE1,
    STRING_ENSEMBLE2,
    SYNTH_STRINGS1,
    SYNTH_STRINGS2,
    CHOIR_AAHS,
    VOICE_OOHS,
    SYNTH_VOICE,
    ORCHESTRA_HIT,
    // 56-63: Brass
    TRUMPET,
    TROMBONE,
    TUBA,
    MUTED_TRUMPET,
    FRENCH_HORN,
    BRASS_SECTION,
    SYNTH_BRASS1,
    SYNTH_BRASS2,
    // 64-71: Reed
    SOPRANO_SAX,
    ALTO_SAX,
    TENOR_SAX,
    BARITONE_SAX,
    OBOE,
    ENGLISH_HORN,
    BASSOON,
    CLARINET,
    // 72-79: Pipe
    PICCOLO,
    FLUTE,
    RECORDER,
    PAN_FLUTE,
    BLOWN_BOTTLE,
    SHAKUHACHI,
    WHISTLE,
    OCARINA,
    // 80-87: Synth Lead
    LEAD1_SQUARE,
    LEAD2_SAWTOOTH,
    LEAD3_CALLIOPE,
    LEAD4_CHIFF,
    LEAD5_CHARANG,
    LEAD6_VOICE,
    LEAD7_FIFTHS,
    LEAD8_BASS_AND_LEAD,
    // 88-95: Synth Pad
    PAD1_NEW_AGE,
    PAD2_WARM,
    PAD3_POLYSYNTH,
    PAD4_CHOIR,
    PAD5_BOWED,
    PAD6_METALLIC,
    PAD7_HALO,
    PAD8_SWEEP,
    // 96-103: Synth Effects
    F_X1_RAIN,
    F_X2_SOUNDTRACK,
    F_X3_CRYSTAL,
    F_X4_ATMOSPHERE,
    F_X5_BRIGHTNESS,
    F_X6_GOBLINS,
    F_X7_ECHOES,
    F_X8_SCI_FI,
    // 104-111: Ethnic
    SITAR,
    BANJO,
    SHAMISEN,
    KOTO,
    KALIMBA,
    BAG_PIPE,
    FIDDLE,
    SHANAI,
    // 112-119: Percussive
    TINKLE_BELL,
    AGOGO,
    STEEL_DRUMS,
    WOODBLOCK,
    TAIKO_DRUM,
    MELODIC_TOM,
    SYNTH_DRUM,
    REVERSE_CYMBAL,
    // 120-127: Sound Effects
    GUITAR_FRET_NOISE,
    BREATH_NOISE,
    SEASHORE,
    BIRD_TWEET,
    TELEPHONE_RING,
    HELICOPTER,
    APPLAUSE,
    GUNSHOT,
};

constexpr loia::Optional<GM1Program> to_gm1_program(const loia::u8 v) {
    if (v > 127) {
        return loia::nullopt;
    }

    return GM1Program{v};
}

constexpr loia::u8 to_midi_data(const GM1Program p) { return static_cast<loia::u8>(p); }

loia::StrView get_midi_name(GM1Program);
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_chord.h ---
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

export namespace mu::iex::midi {
struct MidiNote {
    int pitch = 0;
    int velo = 0;
    ReducedFraction off_time;
    engraving::Tie *tie = nullptr;
    bool staccato = false;
    bool is_in_tuplet = false;
    // for offTime quantization
    MidiEventId tuplet;
    // for notation simplification - final quant value
    ReducedFraction off_time_quant = ReducedFraction(-1, 1); // invalid by default
    // to assign lyrics
    ReducedFraction orig_on_time;
};

struct MidiChord {
    int voice = 0;
    loia::Vec<MidiNote> notes;
    bool is_in_tuplet = false;
    int bar_index = -1;
    // for onTime quantization
    MidiEventId tuplet;

    inline bool is_staccato() const {
        for (const auto &note : notes) {
            if (note.staccato) {
                return true;
            }
        }
        return false;
    }
};

struct MTrack;

namespace MChord {
bool is_grand_staff_program(GM1Program);

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick);

MidiEventId find_first_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &start_range_tick,
                                      const ReducedFraction &end_range_tick, MidiEventId start_chord_id, MidiEventId end_chord_id);

MidiEventId find_end_chord_in_range(const MidiTimeline<MidiChord> &chords, const ReducedFraction &end_range_tick,
                                    MidiEventId start_chord_id, MidiEventId end_chord_id);

ReducedFraction min_note_off_time(const loia::Vec<MidiNote> &notes);
ReducedFraction max_note_off_time(const loia::Vec<MidiNote> &notes);
ReducedFraction min_note_len(const ReducedFraction &on_time, const MidiChord &chord);
ReducedFraction max_note_len(const ReducedFraction &on_time, const MidiChord &chord);

const ReducedFraction &min_allowed_duration();
ReducedFraction find_min_duration(const ReducedFraction &on_time, const loia::Vec<MidiChord> &midi_chords, const ReducedFraction &length);
void sort_notes_by_pitch(MidiTimeline<MidiChord> &chords);
void sort_notes_by_length(MidiTimeline<MidiChord> &chords);

void collect_chords(loia::BTreeMultiMap<int, MTrack> &tracks, const ReducedFraction &human_tol_coeff,
                    const ReducedFraction &non_human_tol_coeff);

void collect_chords(MTrack &track, const ReducedFraction &human_tol_coeff, const ReducedFraction &non_human_tol_coeff);

void remove_overlapping_notes(loia::BTreeMultiMap<int, MTrack> &tracks);
void merge_chords_with_equal_on_time_and_voice(loia::BTreeMultiMap<int, MTrack> &tracks);
void split_unequal_chords(loia::BTreeMultiMap<int, MTrack> &tracks);
int chord_average_pitch(const loia::Vec<MidiNote> &notes, int beg, int end);
int chord_average_pitch(const loia::Vec<MidiNote> &notes);

ReducedFraction find_max_chord_length(const MidiTimeline<MidiChord> &chords);

loia::Vec<MidiEventId> find_chords_for_time_range(int voice, const ReducedFraction &on_time, const ReducedFraction &off_time,
                                                  const MidiTimeline<MidiChord> &chords, const ReducedFraction &max_chord_length);

void set_bar_indexes(MidiTimeline<MidiChord> &chords, const ReducedFraction &basic_quant, const ReducedFraction &last_tick,
                     const engraving::TimeSigMap *sigmap);

#ifndef NDEBUG

bool are_on_time_values_different(const MidiTimeline<MidiChord> &chords);
bool are_bar_indexes_successive(const MidiTimeline<MidiChord> &chords);
bool are_notes_long_enough(const MidiTimeline<MidiChord> &chords);
bool is_last_tick_valid(const ReducedFraction &last_tick, const MidiTimeline<MidiChord> &chords);
bool is_last_tick_valid(const ReducedFraction &last_tick, const loia::BTreeMultiMap<int, MTrack> &tracks);
bool are_bar_indexes_set(const MidiTimeline<MidiChord> &chords);

#endif
} // namespace MChord
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_inner.h ---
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

// ---------------------------------------------------------------------------------------
// These inner classes definitions are used in cpp files only
// Include this header to link tests
// ---------------------------------------------------------------------------------------

export namespace mu::iex::midi {
struct MidiTimeSig;

namespace Meter {
// max level for tuplets: duration cannot go over the tuplet boundary
// this level should be greater than any other level
inline constexpr int tuplet_boundary_level = 10;

struct MaxLevel {
    int level = 0;                 // 0 - the biggest, whole bar level; other: -1, -2, ...
    int level_count = 0;           // number of positions with 'level' value
    ReducedFraction pos = {-1, 1}; // first position with value 'level'; -1 - undefined pos
};

struct DivLengthInfo {
    ReducedFraction len;
    int level;
};

struct DivisionInfo {
    ReducedFraction on_time; // division start tick (tick is counted from the beginning of bar)
    ReducedFraction len;     // length of this whole division
    bool is_tuplet = false;
    loia::Vec<DivLengthInfo> div_lengths; // lengths of 'len' subdivisions
};

enum class DurationType : char;

ReducedFraction user_time_sig_to_fraction(MidiOperations::TimeSigNumerator time_sig_numerator,
                                          MidiOperations::TimeSigDenominator time_sig_denominator);
MidiOperations::TimeSigNumerator fraction_numerator_to_user_value(int n);
MidiOperations::TimeSigDenominator fraction_denominator_to_user_value(int z);
} // namespace Meter

struct MidiTrack;
struct MidiChord;
struct MidiEvent;

struct MTrack {
    // chords store tuplet iterators, so we need to copy class explicitly
    MTrack() = default;
    MTrack(const MTrack &other);
    MTrack(MTrack &&) noexcept = default;
    MTrack &operator=(const MTrack &other);
    MTrack &operator=(MTrack &&) noexcept = default;

    GM1Program program = GM1Program::ACOUSTIC_GRAND_PIANO;
    engraving::Staff *staff = nullptr;
    const MidiTrack *mtrack = nullptr;
    loia::String name;
    bool has_key = false;
    int index_of_operation = 0;
    int division = 0;
    bool is_division_in_tps = false; // ticks per second
    bool had_initial_notes = false;

    loia::BTreeMultiMap<ReducedFraction, int> volumes;
    MidiTimeline<MidiChord> chords;
    MidiTimeline<MidiTuplet::TupletData> tuplets; // <tupletOnTime, ...>

    void create_notes(const ReducedFraction &last_tick);
    void process_pending_notes(loia::Vec<MidiChord> &midi_chords, int voice, const ReducedFraction &start_chord_tick_frac,
                               const ReducedFraction &next_chord_tick);
    void process_meta(int tick, const MidiEvent &mm);
    void fill_gap_with_rests(engraving::Score *score, int voice, const ReducedFraction &start_chord_tick_frac,
                             const ReducedFraction &rest_length, engraving::track_idx_t track);
    loia::Vec<loia::Pair<ReducedFraction, engraving::TDuration>> to_duration_list(const engraving::Measure *measure, int voice,
                                                                                  const ReducedFraction &start_tick,
                                                                                  const ReducedFraction &len,
                                                                                  Meter::DurationType duration_type);
    void create_keys(engraving::Key default_key, const engraving::KeyList &all_key_list);
    void update_tuplets_from_chords(const MidiTimeline<MidiTuplet::TupletData> &source_tuplets);
    void update_tuplet(MidiEventId &tuplet_id, const MidiTimeline<MidiTuplet::TupletData> &source_tuplets);
};

namespace MidiTuplet {
struct TupletInfo {
    int id;
    ReducedFraction on_time = {-1, 1}; // invalid
    ReducedFraction len = {-1, 1};
    int tuplet_number = -1;
    // <chord onTime, chord id>
    loia::BTreeMap<ReducedFraction, MidiEventId> chords;
    ReducedFraction tuplet_sum_error;
    ReducedFraction regular_sum_error;
    ReducedFraction sum_length_of_rests;
    int first_chord_index = -1;
    loia::BTreeMap<ReducedFraction, int> staccato_chords; // <onTime, note index>
};

bool have_intersection(const loia::Pair<ReducedFraction, ReducedFraction> &interval1,
                       const loia::Pair<ReducedFraction, ReducedFraction> &interval2, bool strict_comparison = true);
bool have_intersection(const loia::Pair<ReducedFraction, ReducedFraction> &interval,
                       const loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>> &intervals, bool strict_comparison = true);
} // namespace MidiTuplet

namespace MidiCharset {
// Decodes a NUL-terminated MIDI meta-event payload.  The requested charset comes
// from the optional MIDI-import operations XML; without one it is UTF-8.
// See importmidi_inner.cpp for the fallback policy.
loia::String convert_to_charset(loia::StrView text);
loia::String default_charset();
loia::String from_uchar(const unsigned char *text);
} // namespace MidiCharset

namespace MidiBar {
ReducedFraction find_bar_start(const ReducedFraction &time, const engraving::TimeSigMap *sigmap);
} // namespace MidiBar

namespace MidiDuration {
double duration_count(const loia::Vec<loia::Pair<ReducedFraction, engraving::TDuration>> &durations);
} // namespace MidiDuration
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_instrument.h ---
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

export namespace mu::iex::midi {
struct MTrack;

namespace MidiInstr {
loia::String instrument_name(GM1Program, bool is_drum_track);
loia::String ms_instr_name(int track_index);
loia::String concatenate_with_comma(const loia::String &left, const loia::String &right);
bool is_grand_staff(const MTrack &t1, const MTrack &t2);
void set_grand_staff_program(loia::Vec<MTrack> &tracks);
void find_instruments_for_all_tracks(const loia::Vec<MTrack> &tracks, bool force_reload = false);
void create_instruments(engraving::Score *score, loia::Vec<MTrack> &tracks);

extern void instrument_templates_changed();
} // namespace MidiInstr
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_lrhand.h ---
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

export namespace mu::iex::midi {
struct MTrack;
struct MidiChord;
struct ReducedFraction;

namespace LRHand {
bool need_to_split(const MidiTimeline<MidiChord> &chords, GM1Program, bool is_drum_track);

void split_into_left_right_hands(loia::BTreeMultiMap<int, MTrack> &tracks);
} // namespace LRHand
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midishared/midievent.h ---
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

export namespace mu::iex::midi {
using uchar = unsigned char;

struct MidiEvent : engraving::MidiCoreEvent {
protected:
    loia::Vec<uchar> edata_value;
    int len_value{0};
    int meta_type_value{0};

public:
    inline MidiEvent() {}

    inline MidiEvent(uchar t, uchar c, uchar a, uchar b) : MidiCoreEvent(t, c, a, b), len_value(0) {}

    inline const uchar *edata() const { return edata_value.data(); }

    inline void set_e_data(loia::Vec<uchar> &&d) { edata_value = loia::move(d); }

    inline int len() const { return len_value; }

    inline void set_len(int l) { len_value = l; }

    inline int meta_type() const { return meta_type_value; }

    inline void set_meta_type(int v) { meta_type_value = v; }
};
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midishared/midifile.h ---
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

//! Keep the MIDI event header's byte type available before including it.
using uchar = unsigned char;

export namespace mu::iex::midi {
using MidiIODevice = muse::io::IODevice;

struct MidiTrack {
private:
    loia::BTreeMultiMap<int, MidiEvent> events_value;
    int out_channel_value;
    int out_port_value;
    bool drum_track_value;

public:
    MidiTrack();
    MidiTrack(const MidiTrack &) = default;
    MidiTrack &operator=(const MidiTrack &) = default;
    MidiTrack(MidiTrack &&) noexcept = default;
    MidiTrack &operator=(MidiTrack &&) noexcept = default;
    ~MidiTrack() noexcept;

    bool empty() const;

    inline const loia::BTreeMultiMap<int, MidiEvent> &events() const { return events_value; }

    inline loia::BTreeMultiMap<int, MidiEvent> &events() { return events_value; }

    inline int out_channel() const { return out_channel_value; }

    void set_out_channel(int n);

    inline int out_port() const { return out_port_value; }

    inline void set_out_port(int n) { out_port_value = n; }

    inline bool drum_track() const { return drum_track_value; }

    void insert(int tick, const MidiEvent &);
    void merge_note_on_off();
};

//---------------------------------------------------------
//   MidiFile
//---------------------------------------------------------

struct MidiFile {
private:
    MidiIODevice *fp;
    loia::Vec<MidiTrack> tracks_value;
    int division_value;
    bool is_division_in_tps_value; ///< ticks per second, alternative - ticks per beat
    int format_value;
    bool no_running_status; ///< do not use running status on output

    int status;
    int click;
    loia::usize read_end; ///< Exclusive end of the device or current track body.

    //! Set when a low-level write() fails. The per-event helpers cannot return
    //! a status, so the top-level write() surfaces the error instead.
    bool write_error = false;
    bool bad_format_ = false;
    loia::String error_;

    void set_read_error(loia::StrView msg);
    void write_event(const MidiEvent &event);

protected:
    // write
    bool write(const void *, loia::i64);
    void write_short(int);
    void write_long(int);
    bool write_track(const MidiTrack &);
    void putvl(unsigned);

    inline void put(unsigned char c) { write(&c, 1); }

    void write_status(int type, int channel);

    // read
    void read(void *, loia::usize);
    loia::Vec<unsigned char> read_payload(loia::usize length);
    int getvl();
    int read_short();
    loia::u32 read_long();
    bool read_event(MidiEvent &);
    bool read_track();

    inline void reset_running_status() { status = -1; }

public:
    MidiFile();
    bool read(MidiIODevice *);
    bool write(MidiIODevice *);

    inline loia::Vec<MidiTrack> &tracks() { return tracks_value; }

    inline const loia::Vec<MidiTrack> &tracks() const { return tracks_value; }

    inline int format() const { return format_value; }

    inline void set_format(int fmt) { format_value = fmt; }

    inline int division() const { return division_value; }

    inline bool is_division_in_tps() const { return is_division_in_tps_value; }

    inline void set_division(int val) { division_value = val; }

    inline bool has_read_error() const { return bad_format_; }

    inline const loia::String &read_error() const { return error_; }

    void separate_channel();
};
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiexport/exportmidi.h ---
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

export namespace mu::iex::midi {
struct ExportMidi {
    inline explicit ExportMidi(engraving::Score *s, const muse::mpe::ArticulationProfilesRepository *profiles = nullptr)
        : score_(s), profiles_(profiles) {}

    bool write(loia::StrView name, bool midi_expand_repeats, bool export_rp_ns);
    bool write(MidiIODevice *device, bool midi_expand_repeats, bool export_rp_ns);

private:
    MidiFile midi_file_;
    engraving::Score *score_ = nullptr;
    const muse::mpe::ArticulationProfilesRepository *profiles_ = nullptr;
};
} // namespace mu::iex::midi

// --- src/importexport/midi/internal/midiimport/importmidi_operations.h ---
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

export namespace mu::iex::midi {
struct ReducedFraction;

namespace MidiCharset {
loia::String default_charset();
} // namespace MidiCharset

namespace Quantize {
MidiOperations::QuantValue default_quant_value_from_preferences();
} // namespace Quantize

namespace MidiOperations {
// operation types are in importmidi_operation.h

// to add an operation one need to add code also to:
//   - importmidi_operation.h,
//   - importmidi_opmodel.cpp (2 places),
//   - importmidi_trmodel.cpp (2 places),
// and - other importmidi files where algorithm requires it

template <typename T>
struct TrackOp {
    explicit TrackOp(T input_default_value) : can_redefine_default_later_value(true) { operation.emplace(-1, input_default_value); }

    const T &value(int track_index) const {
        const auto it = operation.find(track_index);
        if (it == operation.end()) {
            return operation.find(-1)->second;
        }
        return it->second;
    }

    void set_value(int track_index, T value) {
        LOIA_DEBUG_ASSERT(track_index >= 0);

        if (value != this->value(track_index)) {
            operation[track_index] = value;
        }
    }

    const T &default_value() const { return operation.find(-1)->second; }

    bool can_redefine_default_later() const { return can_redefine_default_later_value; }

    void set_default_value(T value, bool input_can_redefine_default_later = true) {
        LOIA_DEBUG_ASSERT(can_redefine_default_later_value);

        if (!can_redefine_default_later_value) {
            return;
        }
        operation[-1] = value;
        can_redefine_default_later_value = input_can_redefine_default_later;
    }

    void clear() {
        T default_val = default_value();
        operation.clear();
        operation[-1] = default_val;
    }

private:
    // <track index, operation value>
    // if track index == -1 then it's default value (for all tracks)
    loia::HashMap<int, T> operation;
    bool can_redefine_default_later_value;
};

template <typename T>
struct Op {

    explicit Op(T input_default_value)
        : value_value(input_default_value), value_was_set(false), default_value_value{input_default_value},
          can_redefine_default_later_value(true) {}

    T value() const {
        if (!value_was_set) {
            return default_value_value;
        }
        return value_value;
    }

    void set_value(T value) {
        if (value != this->value()) {
            value_value = value;
            value_was_set = true;
        }
    }

    T default_value() const { return default_value_value; }

    bool can_redefine_default_later() const { return can_redefine_default_later_value; }

    void set_default_value(T value, bool input_can_redefine_default_later = true) {
        LOIA_DEBUG_ASSERT(can_redefine_default_later_value);

        if (!can_redefine_default_later_value) {
            return;
        }
        default_value_value = value;
        can_redefine_default_later_value = input_can_redefine_default_later;
    }

private:
    T value_value;
    bool value_was_set;
    T default_value_value;
    bool can_redefine_default_later_value;
};

// values that can be changed

struct Opers {
    // data that cannot be changed by the user
    TrackOp<int> channel = TrackOp<int>(int());
    TrackOp<loia::String> staff_name = TrackOp<loia::String>(loia::String()); // will be converted to unicode later
    TrackOp<loia::String> midi_instr_name = TrackOp<loia::String>(loia::String());
    TrackOp<loia::Vec<const engraving::InstrumentTemplate *>> ms_instr_list =
        TrackOp<loia::Vec<const engraving::InstrumentTemplate *>>(loia::Vec<const engraving::InstrumentTemplate *>());
    TrackOp<bool> is_drum_track = TrackOp<bool>(false);

    // operations for all tracks
    Op<bool> is_human_performance = Op<bool>(false);
    Op<bool> search_pickup_measure = Op<bool>(true);
    Op<bool> measure_count2x_less = Op<bool>(false);
    Op<bool> show_tempo_text = Op<bool>(true);
    Op<bool> show_chord_names = Op<bool>(true);
    Op<TimeSigNumerator> time_sig_numerator = Op<TimeSigNumerator>(TimeSigNumerator::FOUR);
    Op<TimeSigDenominator> time_sig_denominator = Op<TimeSigDenominator>(TimeSigDenominator::FOUR);

    // operations for individual tracks
    TrackOp<int> track_index_after_reorder = TrackOp<int>(0);
    TrackOp<bool> do_import = TrackOp<bool>(true);
    TrackOp<QuantValue> quant_value = TrackOp<QuantValue>(Quantize::default_quant_value_from_preferences());
    TrackOp<bool> search_tuplets = TrackOp<bool>(true);
    TrackOp<bool> search2plets = TrackOp<bool>(false);
    TrackOp<bool> search3plets = TrackOp<bool>(true);
    TrackOp<bool> search4plets = TrackOp<bool>(true);
    TrackOp<bool> search5plets = TrackOp<bool>(true);
    TrackOp<bool> search7plets = TrackOp<bool>(true);
    TrackOp<bool> search9plets = TrackOp<bool>(true);
    TrackOp<bool> use_dots = TrackOp<bool>(true);
    TrackOp<bool> simplify_durations = TrackOp<bool>(true); // for drum tracks - remove rests and ties
    TrackOp<bool> show_staccato = TrackOp<bool>(true);
    TrackOp<bool> do_staff_split = TrackOp<bool>(false); // for drum tracks - split by voices
    TrackOp<VoiceCount> max_voice_count = TrackOp<VoiceCount>(VoiceCount::V_4);
    TrackOp<bool> change_clef = TrackOp<bool>(true);
    TrackOp<Swing> swing = TrackOp<Swing>(Swing::NONE);
    TrackOp<bool> remove_drum_rests = TrackOp<bool>(true);
    TrackOp<int> lyric_track_index = TrackOp<int>(-1); // empty lyric
    TrackOp<int> ms_instr_index = TrackOp<int>(-1);    // for empty instrument list
};

struct HumanBeatData {
    loia::BTreeSet<ReducedFraction> beat_set;
    // to adapt human beats to a different time sig, if necessary
    int added_first_beats = 0;
    int added_last_beats = 0;
    ReducedFraction first_chord_tick;
    ReducedFraction last_chord_tick;
    ReducedFraction time_sig;
    bool measure_count2x_less = false;
};

struct FileData {
    MidiFile midi_file;
    loia::Vec<MTrack> tracks;
    int processings_of_opened_file = 0;
    loia::i64 file_modification_time = 0;
    bool has_tempo_text = false;
    loia::Vec<loia::u8> h_header_data;
    loia::Vec<loia::u8> v_header_data;
    int track_count = 0;
    Opers track_opers;
    loia::String charset = MidiCharset::default_charset();
    // after the user applies MIDI import operations this value should be set
    // to false.
    // tracks of <tick, lyric fragment> from karaoke files: there can be
    // multiple lyric tracks, and lyric track count != MIDI track count in
    // general.
    loia::Vec<loia::BTreeMultiMap<ReducedFraction, loia::String>> lyric_tracks;
    loia::BTreeMultiMap<ReducedFraction, loia::String> chord_names;
    HumanBeatData human_beat_data;
};

struct Data {
    FileData *data();
    const FileData *data() const;

    void add_new_midi_file(const loia::String &file_name);
    int current_track() const;
    void set_midi_file_data(const loia::String &file_name, const MidiFile &midi_file);
    void exclude_midi_file(const loia::String &file_name);
    bool has_midi_file(const loia::String &file_name);
    const MidiFile *midi_file(const loia::String &file_name);
    loia::Vec<loia::String> all_midi_files() const;
    void set_operations_file(const loia::String &file_name);

private:
    friend struct CurrentTrackSetter;
    friend struct CurrentMidiFileSetter;

    loia::String current_midi_file;
    loia::String midi_operations_file;
    int current_track_value = -1;

    loia::BTreeMap<loia::String, FileData> data_value; // <file name, tracks data>
};

// scoped setter of current track
struct CurrentTrackSetter {
    inline CurrentTrackSetter(Data &opers, int track) : opers_value(opers) {
        old_value = opers_value.current_track_value;
        opers_value.current_track_value = track;
    }

    inline ~CurrentTrackSetter() { opers_value.current_track_value = old_value; }

private:
    Data &opers_value;
    int old_value;
    // disallow heap allocation - for stack-only usage
    void *operator new(loia::usize);           // standard new
    void *operator new(loia::usize, void *);   // placement new
    void *operator new[](loia::usize);         // array new
    void *operator new[](loia::usize, void *); // placement array new
};

// scoped setter of current MIDI file
struct CurrentMidiFileSetter {
    inline CurrentMidiFileSetter(Data &opers, const loia::String &file_name) : opers_value(opers) {
        old_value = opers_value.current_midi_file;
        opers_value.current_midi_file = file_name;
    }

    inline ~CurrentMidiFileSetter() { opers_value.current_midi_file = old_value; }

private:
    Data &opers_value;
    loia::String old_value;
    // disallow heap allocation - for stack-only usage
    void *operator new(loia::usize);           // standard new
    void *operator new(loia::usize, void *);   // placement new
    void *operator new[](loia::usize);         // array new
    void *operator new[](loia::usize, void *); // placement array new
};
} // namespace MidiOperations

extern MidiOperations::Data midi_import_operations;
} // namespace mu::iex::midi
