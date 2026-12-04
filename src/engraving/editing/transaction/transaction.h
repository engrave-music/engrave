#pragma once
#include <memory>

#include <loia/fn.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "dom/score.h"
#include "global/types/translatablestring.h"

namespace mu::engraving {
struct Part;
struct Staff;
struct MStaff;
struct SharedPart;
struct StringTunings;
struct StringData;
struct Instrument;
struct Excerpt;
struct BracketItem;
struct TextBase;
struct Segment;
struct Measure;
struct MeasureBase;
struct NoteParenthesisInfo;
struct AuthoredStaveSharingState;

struct StyleValue {
    Sid id;
    PropertyValue value;
};

struct DetachedRoot {
    SourceHandle owner;
    loia::Variant<SourceHandle, MStaff *, Excerpt *, NoteParenthesisInfo *, const RangeLock *> object;
};

void defer_root(EngravingObject &owner, decltype(DetachedRoot::object) object);

void apply_property(EngravingObject &object, Pid id, const PropertyValue &value, PropertyFlags flags, bool reset_path);
void apply_text_line_property(EngravingObject &object, const PropertyValue &value);
void apply_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags);
void apply_part_membership(Part &part, size_t index, bool adding);
void apply_part_label(Part &part, Fraction tick, const loia::String &value, bool long_name);
void apply_staff_membership(Staff &staff, staff_idx_t index, bool adding);
void apply_staff_brackets(Staff &staff, size_t level, BracketType type, size_t span, bool adding);
void apply_staff_tracks(Measure &measure, staff_idx_t first, staff_idx_t last, bool adding);
bool style_value_refreshes_chords(Sid id);
void apply_style_values(Score &score, loia::Span<const StyleValue> values);
void apply_style_replacement(Score &score, const MStyle &style, bool overlap = false);

struct Transaction {
    void change_property(EngravingObject *object, Pid id, const PropertyValue &value, PropertyFlags flags = PropertyFlags::NOSTYLE,
                         bool reset_path = false);
    void change_style_values(Score &score, loia::Span<const StyleValue> values);
    void replace_style(Score &score, const MStyle &style, bool overlap = false);
    void change_bracket_property(BracketItem &item, Pid id, const PropertyValue &value, PropertyFlags flags);
    void change_text_line_property(EngravingObject &object, const PropertyValue &value);
    void change_text_format(TextBase &text, Pid id, const PropertyValue &value, PropertyFlags flags);
    void add_element(EngravingItem *item);
    void remove_element(EngravingItem *item);
    void replace_element(EngravingItem *before, EngravingItem *after);
    void reparent_element(EngravingItem *item, EngravingItem *parent, staff_idx_t staff);
    void reparent_segment(Segment *item, Measure *parent, Fraction tick);
    void link_objects(EngravingObject *item, EngravingObject *peer);
    void unlink_object(EngravingObject *item);
    void change_mstaff(Measure *measure, MStaff *row, staff_idx_t index, bool adding);
    void add_mstaff(Measure *measure, std::unique_ptr<MStaff> row, staff_idx_t index);
    void change_staff_tracks(Measure *measure, staff_idx_t first, staff_idx_t last, bool adding);
    void change_staff_brackets(Staff *staff, size_t level, BracketType type, size_t span, bool adding);
    void change_staff_membership(Staff *staff, staff_idx_t index, bool adding);

    void change_part_membership(Part *part, size_t index, bool adding);
    void change_part_label(Fraction tick, Part *part, const loia::String &value, bool long_name);

    void change_shared_origin(SharedPart *shared, Part *origin, bool connecting);
    void change_stave_sharing_state(SharedPart &part, const Fraction &tick, const AuthoredStaveSharingState *state);
    void change_excerpt_membership(Excerpt *excerpt, bool adding);

    void insert_time(Score &score, Fraction tick, Fraction length, bool unmanaged = false);
    void change_measures(MeasureBase *first, MeasureBase *last, bool adding, bool move_staff_type_changes = true);

    void change_measure_repeat_count(Measure *measure, int count, staff_idx_t staff);
};

struct TransactionManager {
    explicit TransactionManager(MasterScore *master) : master_score_(master) {}

    ~TransactionManager();
    void transaction(const muse::TranslatableString &description, loia::FnRef<void(Transaction &)> func);
    void begin_transaction(const muse::TranslatableString &description);
    void end_transaction(bool failed = false);
    void prepare_commit();
    void commit_prepared();

    Transaction *current_transaction() { return active_ ? &transaction_ : nullptr; }

    Transaction &current_or_dummy_transaction() { return transaction_; }

    void cleanup_detached();
    loia::Vec<DetachedRoot> detached_roots;
private:
    MasterScore *master_score_;
    Transaction transaction_;
    bool active_ = false;
};
} // namespace mu::engraving
