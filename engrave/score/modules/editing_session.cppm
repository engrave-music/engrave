// SPDX-License-Identifier: GPL-3.0-only
module;
#include <loia/macros/assert.h>

export module engrave.score.editing:session;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;

export namespace engrave::score {
struct ChildOverride {
    SourceHandle owner;
    AuthoredChildKey key;
};
enum struct MeasureDecorationSlot { MeasureNumber, MMRestRange, SpacerUp, SpacerDown };

struct MeasureDecoration {
    SourceHandle measure;
    staff_idx_t staff;
    MeasureDecorationSlot slot;
};
enum struct MMRestDecorationSlot { Rest, SpacerUp, SpacerDown, SpacerFixed };

struct MMRestDecorationTarget {
    SourceHandle first, last;
    staff_idx_t staff;
    MMRestDecorationSlot slot;
};

struct StaffBracket {
    SourceHandle staff;
    loia::u32 column;
};
enum struct SystemDecorationSlot { DividerLeft, DividerRight };

struct SystemDecoration {
    SourceHandle start_measure;
    SystemDecorationSlot slot;
};

using AuthoredTarget = loia::Variant<ChildOverride, MeasureDecoration, MMRestDecorationTarget, StaffBracket, SystemDecoration>;

} // namespace engrave::score

export extern "C++" {

    namespace engrave::score {

    struct StyleValue {
        Sid id;
        PropertyValue value;
    };

    struct DetachedStore {
        void retire_source(EngravingObject &owner);
        void retire_layout(EngravingItem *item);
        void retire_mstaff(MStaff &&mstaff);

        void flush_layout();
        void flush_all(MasterScore &master);
        void discard_sources_for_rollback();

        inline bool has_sources() const noexcept { return !sources_.empty() || !excerpts_.empty(); }

        inline bool has_layout() const noexcept { return !layout_items_.empty(); }

        inline loia::Vec<loia::Box<Excerpt>> &excerpts() noexcept { return excerpts_; }

        inline loia::Vec<MStaff> &mstaves() noexcept { return mstaves_; }

    private:
        loia::Vec<SourceHandle> sources_;
        loia::HashSet<DomId> source_ids_;
        loia::Vec<loia::Box<Excerpt>> excerpts_;
        loia::Vec<MStaff> mstaves_;
        loia::Vec<EngravingItem *> layout_items_;
    };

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
    void mutate_remove_excerpt(Excerpt *excerpt);
    void mutate_insert_time(Score &score, Fraction tick, Fraction length, bool unmanaged = false);
    void mutate_insert_measures(Score *score, MeasureBase *before, loia::Span<MeasureBase *const> chain,
                                bool move_staff_type_changes = true);
    void mutate_remove_measures(MeasureBase *first, MeasureBase *last, bool move_staff_type_changes = true);
    void mutate_measure_repeat_count(Measure *measure, int count, staff_idx_t staff);

    struct DroppedOverride {
        EID owner;
        AuthoredChildKey key;
        Pid pid;
    };

    loia::Vec<DroppedOverride> carry_overrides(const EngravingItem &from, EngravingItem &to);

    struct RhythmPatch {
        RhythmRowId row;
        loia::Vec<RhythmDefect> defects;
        loia::Vec<DomId> inputs;
    };

    // Optional, per-document fault injection for the atomic rollback oracle.
    enum struct RollbackPoint : loia::u8 { NONE, NESTED, FRAME, METADATA, BREAK_REMOVED, LOCK_INSTALLED, UNLOCKED, AUTHORED, PREPARE };

    struct RollbackObserver {
        RollbackPoint point = RollbackPoint::NONE;
        loia::usize index = 0;
        bool reached = false;
        loia::Vec<loia::usize> completed;
    };

    struct MutationSession {
        TransactionJournal journal;
        loia::Vec<Excerpt *> provisional_excerpts;
        bool baseline_current = false;
        RollbackObserver *rollback_observer = nullptr;

        inline bool reject_after(RollbackPoint point, loia::usize index = 0) {
            if (!rollback_observer || rollback_observer->point != point || rollback_observer->index != index) return false;
            rollback_observer->reached = true;
            return true;
        }

        inline void completed_step(loia::usize index) {
            if (rollback_observer) rollback_observer->completed.push_back(index);
        }

        EditImpact impact;
        void record_write(EngravingObject &object, Pid property = Pid::END, bool adding = false);
        void record_row(EngravingObject &object);
        loia::Vec<DroppedOverride> dropped_overrides;
        bool mutate_authored(Score &, const AuthoredTarget &, Pid, const PropertyValue &, PropertyFlags, bool reset);
        bool mutate_authored(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value,
                             PropertyFlags flags = PropertyFlags::NOSTYLE, bool reset = false);
        void carry(const EngravingItem &from, EngravingItem &to);

        inline explicit MutationSession(MasterScore *master) : master_score_(master) {}

        ~MutationSession();
        void run(loia::FnRef<void()> func);
        void begin();
        void end(bool failed = false);
        void end_for_rollback();
        loia::Expected<void, loia::String> prepare_commit();
        loia::Expected<void, loia::String> commit_prepared();
        void retire_source(EngravingObject &owner);
        void retire_layout(EngravingItem *item);
        void flush_layout();
        void cleanup_detached();

        inline DetachedStore &detached() noexcept { return detached_; }

        inline const DetachedStore &detached() const noexcept { return detached_; }

        inline bool is_active() const noexcept { return active_; }


    private:
        friend struct ScopedDeferCleanupDetached;

        MasterScore *master_score_;
        DetachedStore detached_;
        friend struct MasterScore;
        void normalize_pending();
        void normalize_commit();
        void prepare_changes();
        void ensure_baseline();
        loia::Expected<void, loia::String> stage_rhythm();
        void publish_prepared();
        void publish_rhythm();
        void discard_rhythm();
        loia::Vec<RhythmPatch> patches_;
        loia::Optional<RhythmBaseline> replacement_;
        loia::u64 prepared_epoch_ = 0;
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

    // Drain earlier retirements before recording. Keep detached sources alive
    // until every journal image has been restored or released.
    struct ScopedTransaction {
        inline explicit ScopedTransaction(MasterScore &master) : master_(master) {
            master_.begin_transaction();
            defer_.emplace(master_.mutation_session());
        }

        inline ~ScopedTransaction() {
            master_.finish_transaction(committed_);
            defer_.reset();
            if (committed_) master_.mutation_session()->cleanup_detached();
        }

        inline void commit() noexcept { committed_ = true; }

        ScopedTransaction(const ScopedTransaction &) = delete;
        ScopedTransaction &operator=(const ScopedTransaction &) = delete;

    private:
        MasterScore &master_;
        loia::Optional<ScopedDeferCleanupDetached> defer_;
        bool committed_ = false;
    };

    } // namespace engrave::score
} // extern "C++"

export namespace engrave::score {

void validate_element_add(EngravingItem &item);
void prepare_element_removal(EngravingItem &item);
void apply_element_add(EngravingItem &item);
void apply_element_remove(EngravingItem &item);
void apply_element_replace(EngravingItem &before, EngravingItem &after);
void apply_element_reparent(EngravingItem &item, EngravingItem &parent, track_idx_t track);
void apply_segment_reparent(Segment &segment, Measure &parent, Fraction tick);

struct EditStyle {
    static bool load_style(Score *score, engrave::base::io::IODevice &dev, bool ign = false, bool overlap = false);
};

struct EditVisibility {
    static void change_dots_visible(EngravingItem *owner, int count, bool visible);
    static void change_chord_child_visible(Chord *chord, AuthoredChildKey key, bool visible);
};

struct Reset {
    static void reset_all_positions(Score *score);
};

} // namespace engrave::score
