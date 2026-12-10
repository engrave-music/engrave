module;
#include <loia/macros/assert.h>

export module engrave.engraving.editing;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;

// --- src/engraving/editing/addremoveelement.h ---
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

export namespace mu::engraving {
void validate_element_add(EngravingItem &item);
void prepare_element_removal(EngravingItem &item);
void apply_element_add(EngravingItem &item);
void apply_element_remove(EngravingItem &item);
void apply_element_replace(EngravingItem &before, EngravingItem &after);
void apply_element_reparent(EngravingItem &item, EngravingItem &parent, track_idx_t track);
void apply_segment_reparent(Segment &segment, Measure &parent, Fraction tick);
} // namespace mu::engraving

// --- src/engraving/editing/editcapo.h ---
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

export namespace mu::engraving {

struct EditCapo {
    static void update_notation_for_capo_change(const CapoParams &old_params, const CapoParams &new_params, const Staff *staff,
                                                int start_tick, int end_tick);

private:
    struct UpdateCtx {
        const Staff *staff = nullptr;
        const StringData *string_data = nullptr;
        CapoParams params = {};
        int note_offset = 0;
        bool update_ignored_strings = false;
        bool possible_fret_conflict = false;
    };

    static void apply_capo_transpose(int start_tick, int end_tick, UpdateCtx &ctx);
    static void update(Note *note, const UpdateCtx &ctx);
    static void update_string(Note *note, const UpdateCtx &ctx);

    static void handle_mode_change(const CapoParams &old_params, const CapoParams &new_params, int start_tick, int end_tick,
                                   UpdateCtx &ctx);
    static void handle_fret_change(const CapoParams &old_params, const CapoParams &new_params, int start_tick, int end_tick,
                                   UpdateCtx &ctx);
    static void handle_string_changed(const CapoParams &new_params, int start_tick, int end_tick, UpdateCtx &ctx);
    static void handle_active_changed(const CapoParams &new_params, int start_tick, int end_tick, UpdateCtx &ctx);
};
} // namespace mu::engraving

// --- src/engraving/editing/editchord.h ---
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

export namespace mu::engraving {

struct EditChord {
    static void add_chord_parentheses(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked = true, bool generated = false);
    static void remove_chord_parentheses(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked = true, bool generated = false);

    static bool toggle_articulation(Score *score, EngravingItem *el, Articulation *a);

private:

    static void add_parentheses_to_notes(Chord *chord, loia::Vec<Note *> notes, bool add_to_linked = true, bool generated = false);
    static void remove_parentheses_from_note(Chord *chord, Note *note, const NoteParenthesisInfo *group, bool remove_from_linked = true);
    static void clear_parenthesis_group(Chord *chord, loia::Vec<Note *> notes, const NoteParenthesisInfo *group,
                                        bool remove_from_linked = true);
};

void apply_change_span_arpeggio(Chord *chord, Arpeggio *span_arp);

void apply_add_note_parenthesis_info(Chord *chord, NoteParenthesisInfo note_paren_info);

void apply_remove_note_parenthesis_info(Chord *chord, const NoteParenthesisInfo *note_paren_info);

void apply_remove_single_note_parentheses(Chord *chord, Note *note, const NoteParenthesisInfo *group);
} // namespace mu::engraving

// --- src/engraving/editing/editclef.h ---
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

export namespace mu::engraving {
void apply_change_clef_type(Clef *, ClefType cl, ClefType tc);

struct EditClef {

    static void change_clef(Score *score, Staff *ostaff, EngravingItem *e, ClefType ct, bool for_instrument_change = false,
                            Clef *clef_to_relink = nullptr);
};
} // namespace mu::engraving

// --- src/engraving/editing/editkeysig.h ---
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

export namespace mu::engraving {

void apply_change_key_sig(KeySig *k, KeySigEvent new_key_sig, bool sc, bool add_evt_to_staff = true);

struct EditKeySig {
    static void change_key_sig(Score *score, Staff *ostaff, const Fraction &tick, KeySigEvent key);
};
} // namespace mu::engraving

// --- src/engraving/editing/editmeasurerepeat.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct EditMeasureRepeat {

    // Creates one MeasureRepeat at tick of subtype numMeasures, creating a segment if necessary.
    // Does NOT set measureRepeatCount or do anything else with the measure(s)!
    static MeasureRepeat *add_measure_repeat(Score *score, const Fraction &tick, track_idx_t track, int num_measures);
};
} // namespace mu::engraving

// --- src/engraving/editing/editmeasures.h ---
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

export namespace mu::engraving {
// Source measure-chain mutations preserve linked-score timing.
void insert_measure_chain(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain, bool move_staff_type_changes);
void remove_measure_chain(MeasureBase *first, MeasureBase *last, bool move_staff_type_changes);
void apply_measure_length(Measure *measure, Fraction length);
void apply_measure_repeat_count(Measure *measure, int count, staff_idx_t staff);

void apply_change_mmrest(Measure *input_m, Measure *mmr);

} // namespace mu::engraving

// --- src/engraving/editing/editnote.h ---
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

export namespace mu::engraving {

struct EditNote {

    static void change_accidental(Score *score, Note *note, AccidentalType accidental);
    static void change_pitch(Score *score, Note *note, int pitch, int tpc1, int tpc2);

private:
    static void change_accidental2(Note *n, int pitch, int tpc);
};

} // namespace mu::engraving

// --- src/engraving/editing/editpagelocks.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::engraving {

struct EditPageLocks {
    static void add_page_lock(const RangeLock &lock);
    static void remove_page_lock(const RangeLock &lock);

    static void remove_layout_breaks_on_add_page_lock(const RangeLock &lock);

    static void remove_page_locks_on_remove_measures(Score *score, const MeasureBase *m1, const MeasureBase *m2);
    static void remove_page_locks_containing_mm_rests(Score *score);
    static void update_page_locks_on_create_mm_rests(Score *score, Measure *first, Measure *last);
};
} // namespace mu::engraving

// --- src/engraving/editing/editparentheses.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct EditParentheses {

    static void add_parentheses_to_notes(const loia::Vec<Note *> &notes);
};
} // namespace mu::engraving

// --- src/engraving/editing/editpart.h ---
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

export namespace mu::engraving {

struct EditPart {

    static void remove_parts(Score *score, const loia::Vec<Part *> &parts);
    static void remove_staves(Score *score, const loia::Vec<Staff *> &staves);

    static Staff *append_staff(Score *score, Part *destination_part);

private:
    static void do_append_staff(Score *score, Staff *staff, Part *destination_part, bool create_rests = true);
};
} // namespace mu::engraving

// --- src/engraving/editing/editrehearsalmark.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct EditRehearsalMark {

    static loia::String create_rehearsal_mark_text(const Score *score, RehearsalMark *current);

    // Finds next rehearsal mark in the sequence established by previous.
    static loia::String next_rehearsal_mark_text(const RehearsalMark *previous, const RehearsalMark *current);
};
} // namespace mu::engraving

// --- src/engraving/editing/editspanner.h ---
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

export namespace mu::engraving {
void apply_change_spanner_elements(Spanner *s, EngravingItem *se, EngravingItem *ee);

void apply_change_start_end_spanner(Spanner *sp, EngravingItem *s, EngravingItem *e);
} // namespace mu::engraving

// --- src/engraving/editing/editstaffbrackets.h ---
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

export namespace mu::engraving {

struct EditStaffBrackets {
    static void add_bracket_tracked(Score *score, Staff *staff, loia::usize level, BracketType type, loia::usize span);

    static void fill_brackets(Score *score, staff_idx_t staff_idx, loia::usize idx);
    static void clean_brackets(Score *score, staff_idx_t staff_idx);

    static void adjust_brackets_del(Score *score, loia::usize sidx, loia::usize eidx);

    static void set_bracket_type(Score *score, staff_idx_t staff_idx, loia::usize idx, BracketType val);
    static void set_bracket_span(Score *score, staff_idx_t staff_idx, loia::usize idx, loia::usize val);
    static void set_bracket_visible(Score *score, staff_idx_t staff_idx, loia::usize idx, bool v);
    static void change_bracket_column(Score *score, staff_idx_t staff_idx, loia::usize old_column, loia::usize new_column);
    static void add_bracket(Score *score, staff_idx_t staff_idx, BracketItem *);
    static void insert_bracket(Score *score, staff_idx_t staff_idx, BracketItem *b);
};

} // namespace mu::engraving

// --- src/engraving/editing/editstavesharing.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

export namespace mu::engraving {

using StaveSharingGroup = loia::Vec<Part *>;
using StaveSharingGroups = loia::Vec<StaveSharingGroup>;

struct EditStaveSharing {

    static void handle_remove_part(Part *part);

private:

    static void disconnect_shared_part(SharedPart *shared_part, Part *origin_part);
};
} // namespace mu::engraving

// --- src/engraving/editing/editstyle.h ---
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

export namespace mu::engraving {

struct EditStyle {
    static bool load_style(Score *score, muse::io::IODevice &dev, bool ign = false, bool overlap = false);
};
} // namespace mu::engraving

// --- src/engraving/editing/editsystemlocks.h ---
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

export namespace mu::engraving {

struct EditSystemLocks {
    static void add_system_lock(const RangeLock &lock);
    static void remove_system_lock(const RangeLock &lock);

    static void update_layout_breaks_on_add_system_lock(const RangeLock &lock);
    static void remove_system_locks_on_remove_measures(Score *score, const MeasureBase *m1, const MeasureBase *m2);
    static void remove_system_locks_containing_mm_rests(Score *score);
    static void update_system_locks_on_create_mm_rests(Score *score, Measure *first, Measure *last);
};
} // namespace mu::engraving

// --- src/engraving/editing/edittie.h ---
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

export namespace mu::engraving {

void apply_change_tie_jump_point_active(TieJumpPointList *jump_point_list, loia::String id, bool active);
} // namespace mu::engraving

// --- src/engraving/editing/edittimesig.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct EditTimeSig {
    static bool add_time_sig(Score *score, Measure *fm, staff_idx_t staff_idx, TimeSig *ts, bool local);
    static bool remove_time_sig(Score *score, TimeSig *ts);

    static bool rewrite_measures(Score *score, Measure *start_measure, Measure *end_measure, const Fraction &new_time_sig,
                                 staff_idx_t staff_idx);
    static bool rewrite_measures(Score *score, Measure *fm, const Fraction &ns, staff_idx_t staff_idx);
};
} // namespace mu::engraving

// --- src/engraving/editing/edittremolo.h ---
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

export namespace mu::engraving {
void apply_move_tremolo(Score *s, Fraction c1, Fraction c2, TremoloTwoChord *tr, track_idx_t t);
} // namespace mu::engraving

// --- src/engraving/editing/editvisibility.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct EditVisibility {

    static void change_dots_visible(EngravingItem *owner, int count, bool visible);
    static void change_chord_child_visible(Chord *chord, AuthoredChildKey key, bool visible);
};
} // namespace mu::engraving

// --- src/engraving/editing/inserttime.h ---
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

export namespace mu::engraving {
void apply_time_insertion(Score &score, Fraction tick, Fraction length, bool unmanaged);
} // namespace mu::engraving

// --- src/engraving/editing/mutationsession.h ---
export extern "C++" {

    namespace mu::engraving {

    struct StyleValue {
        Sid id;
        PropertyValue value;
    };

    struct DetachedRoot {
        SourceHandle owner;
        loia::Variant<SourceHandle, Excerpt *> object;
    };

    void defer_root(EngravingObject &owner, decltype(DetachedRoot::object) object);

    void apply_property(EngravingObject &object, Pid id, const PropertyValue &value, PropertyFlags flags, bool reset_path);
    void apply_text_line_property(EngravingObject &object, const PropertyValue &value);
    void apply_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags);
    void apply_part_membership(Part &part, loia::usize index, bool adding);
    void apply_part_label(Part &part, Fraction tick, const loia::String &value, bool long_name);
    void apply_staff_membership(Staff &staff, staff_idx_t index, bool adding);
    void apply_staff_brackets(Staff &staff, loia::usize level, BracketType type, loia::usize span, bool adding);
    void apply_staff_tracks(Measure &measure, staff_idx_t first, staff_idx_t last, bool adding);
    bool style_value_refreshes_chords(Sid id);
    void apply_style_values(Score &score, loia::Span<const StyleValue> values);
    void apply_style_replacement(Score &score, const MStyle &style, bool overlap = false);

    void mutate_property(EngravingObject *object, Pid id, const PropertyValue &value, PropertyFlags flags = PropertyFlags::NOSTYLE,
                         bool reset_path = false);
    void mutate_style_values(Score &score, loia::Span<const StyleValue> values);
    void mutate_replace_style(Score &score, const MStyle &style, bool overlap = false);
    void mutate_bracket_property(BracketItem &item, Pid id, const PropertyValue &value, PropertyFlags flags);
    void mutate_text_line_property(EngravingObject &object, const PropertyValue &value);
    void mutate_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags);
    void mutate_add_element(EngravingItem *item);
    void mutate_remove_element(EngravingItem *item);
    void mutate_replace_element(EngravingItem *before, EngravingItem *after);
    void mutate_reparent_element(EngravingItem *item, EngravingItem *parent, staff_idx_t staff);
    void mutate_reparent_segment(Segment *item, Measure *parent, Fraction tick);
    void mutate_link_objects(EngravingObject *item, EngravingObject *peer);
    void mutate_unlink_object(EngravingObject *item);
    void mutate_add_mstaff(Measure *measure, staff_idx_t index);
    void mutate_remove_mstaff(Measure *measure, staff_idx_t index);
    void mutate_staff_tracks(Measure *measure, staff_idx_t first, staff_idx_t last, bool adding);
    void mutate_staff_brackets(Staff *staff, loia::usize level, BracketType type, loia::usize span, bool adding);
    void mutate_staff_membership(Staff *staff, staff_idx_t index, bool adding);
    void mutate_part_membership(Part *part, loia::usize index, bool adding);
    void mutate_part_label(Fraction tick, Part *part, const loia::String &value, bool long_name);
    void mutate_shared_origin(SharedPart *shared, Part *origin, bool connecting);
    void mutate_stave_sharing_state(SharedPart &part, const Fraction &tick, const AuthoredStaveSharingState *state);
    void mutate_excerpt_membership(Excerpt *excerpt, bool adding);
    void mutate_insert_time(Score &score, Fraction tick, Fraction length, bool unmanaged = false);
    void mutate_insert_measures(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain,
                                bool move_staff_type_changes = true);
    void mutate_remove_measures(MeasureBase *first, MeasureBase *last, bool move_staff_type_changes = true);
    void mutate_measure_repeat_count(Measure *measure, int count, staff_idx_t staff);

    struct MutationSession {
        inline explicit MutationSession(MasterScore *master) : master_score_(master) {}

        ~MutationSession();
        void run(loia::FnRef<void()> func);
        void begin();
        void end(bool failed = false);
        void end_for_rollback();
        loia::Expected<void, loia::String> prepare_commit();
        loia::Expected<void, loia::String> commit_prepared();
        void cleanup_detached();

        inline bool is_active() const noexcept { return active_; }

        inline bool is_cleanup_deferred() const noexcept { return defer_cleanup_depth_ > 0; }

        loia::Vec<DetachedRoot> detached_roots;
        loia::Vec<MStaff> detached_mstaves;
    private:
        friend struct ScopedDeferCleanupDetached;

        MasterScore *master_score_;
        bool active_ = false;
        loia::u32 defer_cleanup_depth_ = 0;
    };

    struct ScopedDeferCleanupDetached {
        inline explicit ScopedDeferCleanupDetached(MutationSession *session) noexcept : session_(session) {
            if (session_) ++session_->defer_cleanup_depth_;
        }

        inline ~ScopedDeferCleanupDetached() noexcept {
            if (session_) {
                LOIA_DEBUG_ASSERT(session_->defer_cleanup_depth_ > 0);
                --session_->defer_cleanup_depth_;
            }
        }

        ScopedDeferCleanupDetached(const ScopedDeferCleanupDetached &) = delete;
        ScopedDeferCleanupDetached &operator=(const ScopedDeferCleanupDetached &) = delete;

    private:
        MutationSession *session_ = nullptr;
    };
    } // namespace mu::engraving
} // extern "C++"

// --- src/engraving/editing/navigation.h ---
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

export namespace mu::engraving {

struct ChordRestNavigateOptions {
    bool skip_grace = false;
    bool skip_measure_repeat_rests = true;
    bool disable_over_repeats = false;
};

struct Navigation {
    static ChordRest *next_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static ChordRest *prev_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options = {});
    static Lyrics *last_lyrics_in_measure(const Segment *seg, const staff_idx_t staff_idx, const int no, const PlacementV &placement);
    static Lyrics *prev_lyrics(const Lyrics *lyrics);
    static Lyrics *next_lyrics(const Lyrics *lyrics);
};
} // namespace mu::engraving

// --- src/engraving/editing/noteinput.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct NoteInput {
    static Note *add_note_to_chord(Score *score, Chord *chord, const NoteVal &note_val, bool force_accidental = false,
                                   const loia::FlatSet<SymId> &articulation_ids = {});
};
} // namespace mu::engraving

// --- src/engraving/editing/reset.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

export namespace mu::engraving {

struct Reset {
    static void reset_all_positions(Score *score);
};
} // namespace mu::engraving

// --- src/engraving/editing/transpose.h ---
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

export namespace mu::engraving {
struct Transpose {

    static void transpose_keys(Score *score, staff_idx_t staff_start, staff_idx_t staff_end, const Fraction &ts, const Fraction &tick_end,
                               bool flip);

    static void transposition_changed(Score *score, Part *part, Interval old_v, Fraction tick_start = {0, 1}, Fraction tick_end = {-1, 1});

    static Key transpose_key(Key old_key, const Interval &interval, PreferSharpFlat prefer = PreferSharpFlat::NONE);
    static int transpose_tpc(int tpc, Interval interval, bool use_double_sharps_flats);

    static void transpose_harmony(Harmony *harmony, Interval interval, bool double_sharp_flat = true);
    static void do_transpose_harmony(Harmony *harmony, Interval interval, bool double_sharp_flat = true);
};
} // namespace mu::engraving
