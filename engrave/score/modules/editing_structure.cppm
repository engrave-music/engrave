// SPDX-License-Identifier: GPL-3.0-only
export module engrave.score.editing:structure;

import loia;
import engrave;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

export namespace engrave::score {

void apply_change_clef_type(Clef *, ClefType cl, ClefType tc);

struct EditClef {
    static void change_clef(Score *score, Staff *ostaff, EngravingItem *e, ClefType ct, bool for_instrument_change = false,
                            Clef *clef_to_relink = nullptr);
};

void apply_change_key_sig(KeySig *k, KeySigEvent new_key_sig, bool sc, bool add_evt_to_staff = true);

struct EditKeySig {
    static void change_key_sig(Score *score, Staff *ostaff, const Fraction &tick, KeySigEvent key);
};

struct EditTimeSig {
    static engrave::Result<void> add_time_sig(Score *score, Measure *fm, staff_idx_t staff_idx, TimeSig *ts, bool local);
    static engrave::Result<void> remove_time_sig(Score *score, TimeSig *ts);

    static engrave::Result<void> rewrite_measures(Score *score, Measure *start_measure, Measure *end_measure, const Fraction &new_time_sig,
                                                  staff_idx_t staff_idx);
    static engrave::Result<void> rewrite_measures(Score *score, Measure *fm, const Fraction &ns, staff_idx_t staff_idx);
};

struct EditMeasure {
    static engrave::Result<void> resize(Measure &measure, Fraction length, bool pickup);
};

struct RhythmViolation {
    loia::String key;
    loia::String message;
};

loia::Vec<RhythmViolation> verify_rhythm(const MasterScore &master);
loia::Vec<RhythmViolation> verify_structure(const MasterScore &master);

struct EditMeasureRepeat {
    // Creates one MeasureRepeat at tick of subtype numMeasures, creating a segment if necessary.
    // Does NOT set measureRepeatCount or do anything else with the measure(s)!
    static MeasureRepeat *add_measure_repeat(Score *score, const Fraction &tick, track_idx_t track, int num_measures);
};

// Source measure-chain mutations preserve linked-score timing.
void insert_measure_chain(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain, bool move_staff_type_changes);
void remove_measure_chain(MeasureBase *first, MeasureBase *last, bool move_staff_type_changes);
void apply_measure_length(Measure *measure, Fraction length);
void apply_measure_repeat_count(Measure *measure, int count, staff_idx_t staff);
void apply_change_mmrest(Measure *input_m, Measure *mmr);
void apply_change_mmrest(const Measure *input_m, Measure *mmr, rendering::score::LayoutDataStore &store);
void apply_time_insertion(Score &score, Fraction tick, Fraction length, bool unmanaged);

struct EditRehearsalMark {
    static loia::String create_rehearsal_mark_text(const Score *score, RehearsalMark *current);

    // Finds next rehearsal mark in the sequence established by previous.
    static loia::String next_rehearsal_mark_text(const RehearsalMark *previous, const RehearsalMark *current);
};

struct EditPart {
    static void remove_parts(Score *score, const loia::Vec<Part *> &parts);
    static void remove_staves(Score *score, const loia::Vec<Staff *> &staves);

    static Staff *append_staff(Score *score, Part *destination_part);

private:
    static void do_append_staff(Score *score, Staff *staff, Part *destination_part, bool create_rests = true);
};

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

using StaveSharingGroup = loia::Vec<Part *>;
using StaveSharingGroups = loia::Vec<StaveSharingGroup>;

struct EditStaveSharing {
    static void handle_remove_part(Part *part);

private:
    static void disconnect_shared_part(SharedPart *shared_part, Part *origin_part);
};

struct MMRestRun {
    const Measure *first;
    const Measure *last = nullptr;
    int count = 0;
    Fraction duration{};
};

bool mm_rest_annotation(ElementType type);
MMRestRun mm_rest_run(const Score &, const MStyle &, const Measure *);
loia::Vec<MMRestRun> mm_rest_plan(const Score &, const MStyle &);

struct EditPageLocks {
    static void add_page_lock(const RangeLock &lock);
    static void remove_page_lock(const RangeLock &lock);

    static void remove_layout_breaks_on_add_page_lock(const RangeLock &lock);

    static void remove_page_locks_on_remove_measures(Score *score, const MeasureBase *m1, const MeasureBase *m2);
    static void remove_page_locks_containing_mm_rests(Score *score, loia::Span<const MMRestRun> runs);
};

struct EditSystemLocks {
    struct PageLockChange {
        RangeLock original;
        loia::Optional<RangeLock> replacement;
    };

    static loia::Vec<PageLockChange> page_lock_changes(const RangeLock &lock);
    static loia::Vec<PageLockChange> page_lock_changes(const MeasureBase *first, const MeasureBase *last);
    static bool add_system_lock(const RangeLock &lock);
    static void remove_system_lock(const RangeLock &lock);

    static bool update_layout_breaks_on_add_system_lock(const RangeLock &lock);
    static void remove_system_locks_on_remove_measures(Score *score, const MeasureBase *m1, const MeasureBase *m2);
    static void remove_system_locks_containing_mm_rests(Score *score, loia::Span<const MMRestRun> runs);
};

} // namespace engrave::score
