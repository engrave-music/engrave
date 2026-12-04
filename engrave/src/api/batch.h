#pragma once

#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/unique_fn.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "draw/types/color.h"
#include "engraving/dom/property.h"
#include "engraving/infrastructure/sourcehandle.h"
#include "engraving/style/styledef.h"
#include "engraving/types/propertyvalue.h"
#include "engraving/types/types.h"
#include <engrave/document.h>
#include <engrave/edit.h>
#include <engrave/error.h>

namespace mu::engraving {
struct ChordRest;
struct EngravingItem;
struct EngravingObject;
struct MasterScore;
struct Measure;
struct MeasureBase;
struct Note;
struct Score;
struct Segment;
} // namespace mu::engraving

namespace engrave::api {

enum struct Selector { NONE, MEASURE, STAFF, POSITION };

// Only EIDs can supply a preflight object. The other references depend on
// what preceding operations leave in the score.
struct Target {
    loia::Variant<ElementId, OpRef, SegmentAddress, MeasureIndex, StaffIndex, RelativePosition> ref;
    loia::StrView field;
    mu::engraving::EngravingObject *object = nullptr;
    loia::usize epoch = 0;
    mu::engraving::SourceHandle handle;

    bool is_position() const { return loia::holds_alternative<SegmentAddress>(ref) || loia::holds_alternative<RelativePosition>(ref); }
};

struct Position {
    SegmentAddress address;
    mu::engraving::Measure *measure;
};

struct SegmentTrack {
    mu::engraving::Segment *segment;
    mu::engraving::track_idx_t track;
};

struct BatchGuard;

// Typed inverse log for provably-closed leaf edits in EditMode::Atomic.
struct EditDeltaLog {
    struct PropertyDelta {
        mu::engraving::SourceHandle handle;
        mu::engraving::Pid pid;
        mu::engraving::PropertyValue old_value;
        mu::engraving::PropertyFlags old_flags;
        bool is_item = false;
        bool old_generated = false;
        bool old_pos_linked = false;
        bool old_app_linked = false;
    };

    struct TextPropertyDelta {
        mu::engraving::SourceHandle handle;
        mu::engraving::Pid pid = mu::engraving::Pid::END;
        mu::engraving::PropertyValue old_value;
        mu::engraving::PropertyFlags old_flags = mu::engraving::PropertyFlags::NOSTYLE;
        loia::String old_xml_text;
        mu::engraving::PropertyFlags old_text_flags = mu::engraving::PropertyFlags::NOSTYLE;
        loia::String old_font_family;
        double old_font_size = 0.0;
        mu::engraving::FontStyle old_font_style = mu::engraving::FontStyle::NORMAL;
        muse::draw::Color old_frame_color;
        mu::engraving::PropertyFlags old_frame_color_flags = mu::engraving::PropertyFlags::NOSTYLE;
        bool old_generated = false;
        bool old_pos_linked = false;
        bool old_app_linked = false;
        bool old_text_linked = false;
    };

    struct PitchDelta {
        mu::engraving::SourceHandle handle;
        int old_pitch = 0;
        int old_tpc1 = 0;
        int old_tpc2 = 0;
    };

    struct AddedItemDelta {
        loia::Vec<mu::engraving::SourceHandle> handles;
    };

    struct StyleDelta {
        mu::engraving::SourceHandle score_handle;
        mu::engraving::Sid sid;
        mu::engraving::PropertyValue old_value;
    };

    struct AddedBreakDelta {
        mu::engraving::SourceHandle measure_handle;
        mu::engraving::SourceHandle break_handle;
    };

    using Entry = loia::Variant<PropertyDelta, TextPropertyDelta, PitchDelta, AddedItemDelta, StyleDelta, AddedBreakDelta>;

    loia::Vec<Entry> entries;
    loia::u64 source_revision = 0;
    loia::u64 saved_revision = 0;
    loia::u64 document_revision = 0;

    void record_property(mu::engraving::MasterScore &master, mu::engraving::EngravingObject &target, mu::engraving::Pid pid);
    void record_pitch(mu::engraving::MasterScore &master, mu::engraving::Note &target);
    void record_added_item(mu::engraving::MasterScore &master, mu::engraving::EngravingItem &created);
    void record_style(mu::engraving::MasterScore &master, mu::engraving::Score &score, mu::engraving::Sid sid);
    void record_added_break(mu::engraving::MasterScore &master, mu::engraving::MeasureBase &measure, mu::engraving::EngravingItem &added);
    void rollback(mu::engraving::MasterScore &master);
};

bool can_defer_note_entry(const mu::engraving::MasterScore &master, const Batch &batch);

struct EditContext {
    explicit EditContext(mu::engraving::MasterScore &master) : master_(master) {}

    mu::engraving::MasterScore &master() const { return master_; }

    EditDeltaLog *delta_log() const { return delta_log_; }

    // The operation being prepared or run.
    loia::usize op() const { return op_; }

    Result<Target> target(const Ref &ref, loia::StrView field, Selector selector = Selector::NONE) const;
    Result<Target> position_target(const EditAddress &at, bool chord_rest_only) const;
    Result<Target> position_target(const EntryAddress &at) const;
    Result<Position> position(const Target &target) const;
    Result<mu::engraving::Segment *> segment(const Position &position, const Target &target, bool allow_missing = false) const;
    Result<SegmentTrack> segment_track(const Target &target) const;
    Result<mu::engraving::ChordRest *> chord_rest_at(const Target &target) const;
    // While running: the live element. A target is resolved again when an earlier
    // operation changed more than properties, since it may have removed it.
    Result<mu::engraving::EngravingObject *> object(const Target &target) const;
    Result<ScoreSel> style_selection(const loia::Optional<ScoreSel> &selection) const;
    Result<mu::engraving::Score *> score(const ScoreSel &selection) const;

    // Records an element the running operation created, for OpRef and OpResult.
    void created(mu::engraving::EngravingObject *object);
    // Records a note whose pitch the running operation changed; its ties are
    // checked when the batch commits.
    void repitched(mu::engraving::EngravingObject &note);
    // Explicit semantic dependency barrier. Invalidates cached targets.
    void prepare_semantics();

private:
    friend struct BatchGuard;

    Result<mu::engraving::Measure *> measure_at(MeasureIndex index) const;
    Result<void> check_scope(const mu::engraving::EngravingObject &object) const;

    mu::engraving::MasterScore &master_;
    EditDeltaLog *delta_log_ = nullptr;
    loia::Optional<ScoreSel> scope_;
    mu::engraving::Score *scoped_score_ = nullptr;
    loia::usize op_ = 0;
    loia::usize epoch_ = 0; // advanced by every operation that changed more than properties
    loia::Vec<loia::Vec<mu::engraving::SourceHandle>> created_;
    loia::Vec<mu::engraving::SourceHandle> repitched_;
};

// Applies an operation after all independent inputs have been prepared.
struct Step {
    template <class F>
        requires(!loia::SameAs<loia::remove_cvref_t<F>, Step> && loia::Invocable<F &, EditContext &>)
    Step(F &&fn) : apply_(loia::forward<F>(fn)) {}

    Result<void> operator()(EditContext &context) { return apply_(context); }

private:
    loia::UniqueFn<Result<void>(EditContext &)> apply_;
};

Result<Step> prepare(EditContext &context, const SetProperty &op);
Result<Step> prepare(EditContext &context, const ResetProperty &op);
Result<Step> prepare(EditContext &context, const SetStyle &op);
Result<Step> prepare(EditContext &context, const EnterNotes &op);
Result<Step> prepare(EditContext &context, const AddGraceChord &op);
Result<Step> prepare(EditContext &context, const EnterDrums &op);
Result<Step> prepare(EditContext &context, const SetPitch &op);
Result<Step> prepare(EditContext &context, const SetDuration &op);
Result<Step> prepare(EditContext &context, const Remove &op);
Result<Step> prepare(EditContext &context, const InsertMeasures &op);
Result<Step> prepare(EditContext &context, const RemoveMeasures &op);
Result<Step> prepare(EditContext &context, const SetTimeSig &op);
Result<Step> prepare(EditContext &context, const SetKeySig &op);
Result<Step> prepare(EditContext &context, const InsertClef &op);
Result<Step> prepare(EditContext &context, const SetLayoutBreak &op);
Result<Step> prepare(EditContext &context, const AddPart &op);
Result<Step> prepare(EditContext &context, const RemovePart &op);
Result<Step> prepare(EditContext &context, const AddStaff &op);
Result<Step> prepare(EditContext &context, const RemoveStaff &op);
Result<Step> prepare(EditContext &context, const GenerateExcerpts &op);
Result<Step> prepare(EditContext &context, const AddSpanner &op);
Result<Step> prepare(EditContext &context, const AddSpannerToBarEnd &op);
Result<Step> prepare(EditContext &context, const AddVolta &op);
Result<Step> prepare(EditContext &context, const SetRepeatBarlines &op);
Result<Step> prepare(EditContext &context, const AddTie &op);
Result<Step> prepare(EditContext &context, const AddTuplet &op);
Result<Step> prepare(EditContext &context, const AddText &op);
Result<Step> prepare(EditContext &context, const Add &op);

// Owns references to the current score throughout a single edit transaction.
struct BatchGuard {
    explicit BatchGuard(Document &document);

    Result<EditResult> run(loia::Vec<Step> steps);

private:
    friend struct ::engrave::Document;

    Result<void> admit(loia::Optional<loia::u64> expected_revision) const;
    Result<loia::Vec<Step>> prepare_batch(const Batch &batch);
    Result<EditResult> execute(loia::Vec<Step> steps, EditMode mode);

    void attach_delta_log(EditDeltaLog *log) { context_.delta_log_ = log; }

    Document &document_;
    EditContext context_;
    bool defer_note_entry_ = false;
    bool defer_leaf_semantics_ = false;
    bool defer_leaf_requires_delta_ = false;
    bool delta_rollback_eligible_ = false;
};

} // namespace engrave::api
