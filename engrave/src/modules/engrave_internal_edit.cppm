// SPDX-License-Identifier: GPL-3.0-only
export module engrave.internal:edit;

import loia;
import engrave;
import engrave.engraving.types;
import engrave.engraving.dom;

export namespace engrave::api {

// Property catalogue support (tools/gen_pid_support.py)

// The catalogue's name of a property: its xml name, or its Pid name when the xml
// name is empty or already claimed by another Pid (see tools/gen_pid_support.py).
loia::StrView name_of(mu::engraving::Pid pid);
// The inverse; Pid::END for a name the catalogue does not know.
mu::engraving::Pid pid_of(loia::StrView name);
// Whether the catalogue lists this element type.
bool has_type(loia::StrView type);
// The properties of an element type, in the catalogue's order (sorted by name).
// Empty for a type the catalogue does not list.
loia::Vec<mu::engraving::Pid> pids_of(loia::StrView type);
// Whether an edit may set the property on an element of the type (its MSCX type
// name); nothing when the catalogue does not list it for the type.
loia::Optional<bool> settable(loia::StrView type, mu::engraving::Pid pid);

loia::Vec<TypeInfo> describe_all();
Result<TypeInfo> describe_type(loia::StrView type);
loia::Vec<StyleInfo> describe_styles();

// Internal value codec

// The internal value codec of the API: the one place that knows how a property
// value type maps to engrave::Value.
using mu::engraving::PType;
using mu::engraving::PropertyValue;

ValueKind kind_of(PType type) noexcept;
Unit unit_of(PType type) noexcept;
// The MSCX tokens of an enum type, in TConv's order.  Empty for the types that
// are not enum, for SYMID (its token set is open: any SMuFL name) and for the
// composite ALIGN and ORNAMENT_INTERVAL tokens.
loia::Span<const loia::StrView> enum_tokens(PType type) noexcept;
// Mirrors TRead::readPropertyValue and XmlWriter::tagProperty: the switch is over
// the property value type, not over the type the value happens to be stored as.
Value to_value(PType type, const PropertyValue &value);
// The inverse.  InvalidArgument when value does not fit the type; a bad enum
// token is InvalidArgument too, never a silent default.
Result<PropertyValue> from_value(PType type, const Value &value);

// Batch edit engine

struct Setting {
    mu::engraving::Pid pid;
    PropertyValue value;
};

using Props = loia::Vec<loia::Pair<loia::String, Value>>;
inline constexpr int lyric_verse_count = 64;
Result<PropertyValue> property_value(mu::engraving::Pid pid, const Value &value);
Result<void> validate_setting(loia::StrView type, const Setting &setting, const mu::engraving::EngravingObject *target = nullptr);
MarkScope annotation_scope(const mu::engraving::EngravingItem &item);
TextMark::Kind text_kind(mu::engraving::ElementType type);
int sounding_pitch(const mu::engraving::Note &note);
SpelledPitch spelling(int pitch, int tpc);
loia::String escape_text_ampersands(loia::StrView text);
Result<loia::Vec<Setting>> settings(const Props &props, loia::StrView type);
void set_setting(mu::engraving::EngravingItem &item, const Setting &setting);
void change_settings(mu::engraving::EngravingItem &item, const loia::Vec<Setting> &props);
Result<void> validate_pitch(const Pitch &pitch, PitchDomain domain);
Result<Pitch> entry_pitch(const Pitch &pitch, const mu::engraving::Staff &staff, mu::engraving::Fraction tick, PitchDomain domain,
                          int linked_ottava = 0, bool use_staff_links = true);
loia::StrView barline_token(loia::StrView input);
loia::StrView hairpin_token(mu::engraving::HairpinType type);
loia::StrView mark_symbol(loia::StrView symbol, bool fermata);
loia::StrView spanner_name(loia::StrView type);
loia::StrView arpeggio_token(mu::engraving::ArpeggioType type);
enum struct Selector { NONE, MEASURE, STAFF, POSITION, PART, NOTE, CHORD, CHORD_REST, ELEMENT };

// Only EIDs can supply a preflight object. The other references depend on
// what preceding operations leave in the score.
struct Target {
    loia::Variant<ElementId, OpRef, SegmentAddress, MeasureIndex, StaffIndex, RelativePosition, PartIndex, ElementAt> ref;
    loia::StrView field;
    mu::engraving::EngravingObject *object = nullptr;
    loia::usize epoch = 0;
    mu::engraving::SourceHandle handle;
    Selector selector = Selector::NONE;
    PitchDomain pitch_mode = PitchDomain::Concert;

    inline bool is_position() const {
        return loia::holds_alternative<SegmentAddress>(ref) || loia::holds_alternative<RelativePosition>(ref);
    }
};

struct Position {
    SegmentAddress address;
    mu::engraving::Measure *measure;
};

struct SegmentTrack {
    mu::engraving::Segment *segment;
    mu::engraving::track_idx_t track;
};

Result<mu::engraving::EngravingObject *> element_at(mu::engraving::Measure &measure, const ElementAt &at, Selector selector,
                                                    PitchDomain mode);
Result<mu::engraving::Note *> selected_note(mu::engraving::Chord &chord, const ElementAt &at, PitchDomain mode = PitchDomain::Concert);

struct BatchGuard;

bool can_defer_note_entry(const mu::engraving::MasterScore &master, const Batch &batch);

struct EditContext {
    inline explicit EditContext(mu::engraving::MasterScore &master) : master_(master) {}

    inline mu::engraving::MasterScore &master() const { return master_; }

    // The operation being prepared or run.
    inline loia::usize op() const { return op_; }

    Result<Target> property_target(const Ref &ref) const;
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

    inline void warn(loia::String message) { diagnostics_.push_back({Severity::WARNING, loia::move(message)}); }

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
    loia::Optional<ScoreSel> scope_;
    mu::engraving::Score *scoped_score_ = nullptr;
    loia::usize op_ = 0;
    loia::usize epoch_ = 0; // advanced by every operation that changed more than properties
    loia::Vec<loia::Vec<mu::engraving::SourceHandle>> created_;
    loia::Vec<mu::engraving::SourceHandle> repitched_;
    loia::Vec<Diagnostic> diagnostics_;
};

// Applies an operation after all independent inputs have been prepared.
struct Step {
    template <class F>
        requires(!loia::SameAs<loia::remove_cvref_t<F>, Step> && loia::Invocable<F &, EditContext &>)
    Step(F &&fn) : apply_(loia::forward<F>(fn)) {}

    inline Result<void> operator()(EditContext &context) { return apply_(context); }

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
Result<Step> prepare(EditContext &context, const SetPickup &op);
bool has_authored_attachments(const mu::engraving::Rest &rest);
Result<void> resize_measure(mu::engraving::Measure &measure, mu::engraving::Fraction length, bool pickup);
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
Result<Step> prepare(EditContext &context, const AddMarking &op);
Result<Step> prepare_add(EditContext &context, const Add &op, mu::engraving::ArticulationTextType text_type);
Result<Step> prepare_lyric(EditContext &context, Target anchor, loia::String text, const LyricOptions &options, const Props &props);
Result<Step> prepare_clef(EditContext &context, Target target, loia::String clef, const Props &props);

// Owns references to the current score throughout a single edit transaction.
struct BatchGuard {
    explicit BatchGuard(Document &document);

    Result<EditResult> run(loia::Vec<Step> steps);

private:
    friend struct ::engrave::Document;

    Result<void> admit(loia::Optional<loia::u64> expected_revision) const;
    Result<loia::Vec<Step>> prepare_batch(const Batch &batch);
    Result<EditResult> execute(loia::Vec<Step> steps, EditMode mode);

    Document &document_;
    EditContext context_;
    // Per operation: whether its mutations are classified for scoped normalization.
    loia::Vec<bool> classified_;
    bool defer_note_entry_ = false;
};

} // namespace engrave::api
