// SPDX-License-Identifier: GPL-3.0-only
export module engrave.api.internal:edit;

import loia;
import engrave;
import :state;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;

export namespace engrave::api {

// Property catalogue support (backed by engrave.score ElementSpec / PropertySpec)

// The catalogue's name of a property: its xml name, or its Pid name when the xml
// name is empty or already claimed by another Pid.
loia::StrView name_of(engrave::score::Pid pid);
// The inverse; Pid::END for a name the catalogue does not know.
engrave::score::Pid pid_of(loia::StrView name);
// Whether the catalogue lists this element type.
bool has_type(loia::StrView type);
// The properties of an element type, in the catalogue's order (sorted by name).
// Empty for a type the catalogue does not list.
loia::Vec<engrave::score::Pid> pids_of(loia::StrView type);
// Whether an edit may set the property on an element of the type (its MSCX type
// name); nothing when the catalogue does not list it for the type.
loia::Optional<bool> settable(loia::StrView type, engrave::score::Pid pid);

loia::Vec<TypeInfo> describe_all();
Result<TypeInfo> describe_type(loia::StrView type);
loia::Vec<StyleInfo> describe_styles();

// Internal value codec

// The internal value codec of the API: the one place that knows how a property
// value type maps to engrave::Value.
using engrave::score::PType;
using engrave::score::PropertyValue;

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

using Setting = engrave::score::PropertySetting;

// Mark payloads use the catalogue's public keys, including disambiguated XML names.
struct MarkPropertyNames {
    loia::StrView slur_direction = name_of(engrave::score::Pid::SLUR_DIRECTION);
    loia::StrView circled_tip = name_of(engrave::score::Pid::HAIRPIN_CIRCLEDTIP);
    loia::StrView glissando_text = name_of(engrave::score::Pid::GLISS_TEXT);
    loia::StrView begin_text = name_of(engrave::score::Pid::BEGIN_TEXT);
    loia::StrView continue_text = name_of(engrave::score::Pid::CONTINUE_TEXT);
    loia::StrView end_text = name_of(engrave::score::Pid::END_TEXT);
    loia::StrView begin_hook = name_of(engrave::score::Pid::BEGIN_HOOK_TYPE);
    loia::StrView end_hook = name_of(engrave::score::Pid::END_HOOK_TYPE);
};

bool tempo_appearance_setting(const Setting &setting);
bool arpeggio_span_setting(const Setting &setting);
void apply_glissando_type(engrave::score::Glissando &line, const Setting &setting);
void apply_linked_trill_type(engrave::score::Trill &trill, const Setting &setting);
Result<engrave::score::BarLineType> parse_barline_type(const loia::String &subtype);
loia::Optional<engrave::score::BarLineType> take_barline_type(loia::Vec<Setting> &settings);

using Props = loia::Vec<loia::Pair<loia::String, Value>>;
inline constexpr int lyric_verse_count = 64;
Result<PropertyValue> property_value(engrave::score::Pid pid, const Value &value);
Result<void> validate_setting(loia::StrView type, const Setting &setting, const engrave::score::EngravingObject *target = nullptr);
MarkScope annotation_scope(const engrave::score::EngravingItem &item);
TextMark::Kind text_kind(engrave::score::ElementType type);
int sounding_pitch(const engrave::score::Note &note);
SpelledPitch spelling(int pitch, int tpc);
Result<loia::Vec<Setting>> settings(const Props &props, loia::StrView type);
void set_setting(engrave::score::EngravingItem &item, const Setting &setting);
void change_settings(engrave::score::EngravingItem &item, const loia::Vec<Setting> &props);
Result<void> validate_pitch(const Pitch &pitch, PitchDomain domain);
Result<Pitch> entry_pitch(const Pitch &pitch, const engrave::score::Staff &staff, engrave::score::Fraction tick, PitchDomain domain,
                          int linked_ottava = 0, bool use_staff_links = true);
// Mark tokens resolve through mark_vocabulary(), the one table of kinds, tokens and aliases.
loia::StrView barline_token(loia::StrView input);
loia::StrView hairpin_token(engrave::score::HairpinType type);
loia::StrView mark_symbol(loia::StrView symbol, bool fermata);
loia::StrView spanner_name(loia::StrView type);
loia::StrView arpeggio_token(engrave::score::ArpeggioType type);
enum struct Selector { NONE, MEASURE, STAFF, POSITION, PART, NOTE, CHORD, CHORD_REST, ELEMENT };

// An onset in the measure an id names, resolved against the live measure.
struct MeasurePosition {
    ElementId measure;
    loia::i32 staff = 0;
    loia::i32 voice = 0;
    Fraction offset;
};

// Only EIDs can supply a preflight object. The other references depend on
// what preceding operations leave in the score.
struct Target {
    loia::Variant<ElementId, OpRef, SegmentAddress, MeasureIndex, StaffIndex, RelativePosition, PartIndex, ElementAt, MeasurePosition> ref;
    loia::StrView field;
    const engrave::score::EngravingObject *object = nullptr;
    loia::usize epoch = 0;
    engrave::score::SourceHandle handle;
    Selector selector = Selector::NONE;
    PitchDomain pitch_mode = PitchDomain::Concert;
    // A mark anchor's narrowing: one of the chord's grace chords, and one of the chord's notes.
    loia::Optional<GraceAttachment> grace;
    loia::Optional<loia::i32> note;

    inline bool is_position() const {
        return loia::holds_alternative<SegmentAddress>(ref) || loia::holds_alternative<RelativePosition>(ref) ||
               loia::holds_alternative<MeasurePosition>(ref);
    }

    // The offset of a position that counts from its measure's start, where a missing segment may be created.
    inline loia::Optional<Fraction> offset() const {
        if (const auto *relative = loia::get_if<RelativePosition>(&ref)) return relative->offset;
        if (const auto *at = loia::get_if<MeasurePosition>(&ref)) return at->offset;
        return loia::nullopt;
    }
};

struct Position {
    SegmentAddress address;
    engrave::score::Measure *measure;
};

struct ConstPosition {
    SegmentAddress address;
    const engrave::score::Measure *measure;
};

struct SegmentTrack {
    engrave::score::Segment *segment;
    engrave::score::track_idx_t track;
};

struct ConstSegmentTrack {
    const engrave::score::Segment *segment;
    engrave::score::track_idx_t track;
};

Result<engrave::score::EngravingObject *> element_at(engrave::score::Measure &measure, const ElementAt &at, Selector selector,
                                                     PitchDomain mode);
Result<const engrave::score::EngravingObject *> element_at(const engrave::score::Measure &measure, const ElementAt &at, Selector selector,
                                                           PitchDomain mode);
Result<engrave::score::Note *> selected_note(engrave::score::Chord &chord, const ElementAt &at, PitchDomain mode = PitchDomain::Concert);
Result<const engrave::score::Note *> selected_note(const engrave::score::Chord &chord, const ElementAt &at,
                                                   PitchDomain mode = PitchDomain::Concert);

struct BatchGuard;
struct Step;

// Source selectors are shared by property reads, lock previews and edits.
struct TargetContext {
    inline explicit TargetContext(const engrave::score::MasterScore &master) : source_(master) {}

    // The operation being prepared or run.
    inline loia::usize op() const { return op_; }

    Result<Target> property_target(const Ref &ref) const;
    Result<Target> target(const Ref &ref, loia::StrView field, Selector selector = Selector::NONE) const;
    // A mark's anchor: its event or grace chord by id, or the chord or rest at its position.
    Result<Target> target(const MarkAnchor &anchor, loia::StrView field, Selector selector = Selector::POSITION) const;
    Result<Target> position_target(const EditAddress &at, bool chord_rest_only) const;
    Result<Target> position_target(const EntryAddress &at) const;
    Result<ConstPosition> const_position(const Target &target);
    Result<const engrave::score::Segment *> const_segment(const ConstPosition &position, const Target &target,
                                                          bool allow_missing = false) const;
    Result<ConstSegmentTrack> const_segment_track(const Target &target);
    // While running: the live element. A target is resolved again when an earlier
    // operation changed more than properties, since it may have removed it.
    Result<const engrave::score::EngravingObject *> const_object(const Target &target,
                                                                 const engrave::score::Score *ordinal_score = nullptr);
    Result<const engrave::score::Measure *> const_measure_at(MeasureIndex index, const engrave::score::Score *ordinal_score = nullptr);
    Result<void> check_scope(const engrave::score::EngravingObject &object) const;
    Result<ScoreSel> style_selection(const loia::Optional<ScoreSel> &selection) const;
    Result<const engrave::score::Score *> score(const ScoreSel &selection) const;

private:
    inline const engrave::score::Score &target_score(const engrave::score::Score *ordinal_score = nullptr) const {
        if (ordinal_score) return *ordinal_score;
        if (scoped_score_) return *scoped_score_;
        return source_;
    }

    const engrave::score::MasterScore &source_;

protected:
    friend struct BatchGuard;

    Result<const engrave::score::EngravingObject *> narrowed(const Target &target, const engrave::score::EngravingObject *object) const;

    // Lazily extend each score prefix through the largest requested ordinal.
    struct MeasureCache {
        loia::u64 version = 0;
        loia::Vec<const engrave::score::Measure *> prefix;
    };

    loia::HashMap<engrave::score::DomId, MeasureCache> measures_;
    loia::Optional<ScoreSel> scope_;
    engrave::score::Score *scoped_score_ = nullptr;
    loia::usize op_ = 0;
    loia::usize epoch_ = 0; // advanced by every operation that changed more than properties
    loia::Vec<loia::Vec<engrave::score::SourceHandle>> created_;
};

struct EditContext : TargetContext {
    inline explicit EditContext(engrave::score::MasterScore &master) : TargetContext(master), master_(master) {}

    inline engrave::score::MasterScore &master() const { return master_; }

    inline bool cancelled() const { return cancelled_ && (*cancelled_)(); }

    Result<engrave::score::Score *> score(const ScoreSel &selection) const;
    Result<Position> position(const Target &target);
    Result<engrave::score::Segment *> segment(const Position &position, const Target &target, bool allow_missing = false) const;
    Result<SegmentTrack> segment_track(const Target &target);
    Result<engrave::score::ChordRest *> chord_rest_at(const Target &target);
    Result<engrave::score::EngravingObject *> object(const Target &target, engrave::score::Score *ordinal_score = nullptr);
    Result<engrave::score::Measure *> measure_at(MeasureIndex index, const engrave::score::Score *ordinal_score = nullptr);

    // Records an element the running operation created, for OpRef and OpResult.
    void created(engrave::score::EngravingObject *object);

    inline DocumentState *document_state() const noexcept { return document_; }

    Result<void> stage_mix(const SetAudioMix &mix);

    inline void warn(loia::String message) { diagnostics_.push_back({Severity::WARNING, loia::move(message)}); }

    // Records a note whose pitch the running operation changed; its ties are
    // checked when the batch commits.
    void repitched(engrave::score::EngravingObject &note);
    // Explicit semantic dependency barrier. Invalidates cached targets.
    void prepare_semantics(engrave::score::NormalizeDeps reads);

    // Sub-operations of the running operation, scoped to one score. An OpRef inside
    // them counts from the first sub-operation, and what they create is reported, in
    // order, as created by the enclosing operation. A failure carries the
    // sub-operation's index in Error::op_index.
    struct Nested;
    Result<Nested> prepare_nested(const ScoreSel &score, loia::Span<const Op> ops);
    Result<void> run_nested(Nested &nested);

private:
    friend struct BatchGuard;

    engrave::score::EngravingObject *mut_object(const engrave::score::EngravingObject *object) const;
    Result<Step> prepare_op(const Op &op);
    loia::Optional<FnRef<bool()>> cancelled_;
    DocumentState *document_ = nullptr;
    loia::Optional<loia::Vec<ScoreMix>> mixes_;
    engrave::score::MasterScore &master_;
    loia::Vec<engrave::score::SourceHandle> repitched_;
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
Result<loia::Vec<PropertyRead>> read_authored_target(const engrave::score::MasterScore &master, const AuthoredTargetRef &ref,
                                                     const loia::Vec<loia::String> &props);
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
Result<Step> prepare(EditContext &context, const SetTempo &op);
Result<Step> prepare(EditContext &context, const AddLyrics &op);
Result<Step> prepare(EditContext &context, const SetScoreInfo &op);
Result<Step> prepare(EditContext &context, const Add &op);
Result<Step> prepare(EditContext &context, const AddMark &op);
Result<Step> prepare(EditContext &context, const WritePhrase &op);
Result<Step> prepare(EditContext &context, const SetAudioMix &op);
Result<Step> prepare(EditContext &context, const LockSystems &op);
Result<loia::Vec<LockConflict>> preview_lock_systems(DocumentRead document, const LockSystems &op);
loia::Vec<LintFinding> source_findings(const engrave::score::Score &score, int first, int last);
loia::Vec<LintFinding> geometry_findings(const engrave::score::Score &score, int first, int last);
Result<Step> prepare_add(EditContext &context, Target anchor, loia::StrView type, const Props &props,
                         engrave::score::ArticulationTextType text_type, bool replace_existing = false,
                         MarkScope mark_scope = MarkScope::INSTRUMENT);
Result<Step> prepare_lyric(EditContext &context, Target anchor, loia::String text, const LyricOptions &options, const Props &props,
                           bool rich = false);
Result<Step> prepare_clef(EditContext &context, Target target, loia::String clef, const Props &props);
// A slur, a glissando or a segment line from start to end; with to_bar_end the end names a measure.
Result<Step> prepare_spanner(EditContext &context, loia::StrView type, Target start, Target end, const Props &props, bool to_bar_end);

struct OperationReads {
    engrave::score::NormalizeDeps semantics = engrave::score::normalize_dep::all;
    bool geometry = false;
};

struct EditContext::Nested {
    ScoreSel score;
    loia::Vec<Step> steps;
    loia::Vec<OperationReads> reads;
};

// Owns references to the current score throughout a single edit transaction.
struct BatchGuard {
    explicit BatchGuard(Document &document, loia::Optional<FnRef<bool()>> cancelled = {});

    Result<EditResult> run(loia::Vec<Step> steps);

private:
    friend struct ::engrave::Document;

    Result<void> admit(loia::Optional<loia::u64> expected_revision) const;
    Result<loia::Vec<Step>> prepare_batch(const Batch &batch);
    Result<EditResult> execute_mix(loia::Vec<Step> steps, EditMode mode);
    Result<EditResult> execute(loia::Span<Step> steps, EditMode mode);

    Document &document_;
    EditContext context_;
    loia::Vec<OperationReads> reads_;
};

} // namespace engrave::api

export extern "C++" {
    namespace engrave::api {

    // Single-pass window text formatter shared by print_window() and Document::read_music(range, print).
    // Defined in music/window_print.cpp (module engrave).
    struct WindowTextBuilder {
        WindowTextBuilder(const WindowPrintOptions &options, loia::i32 first_measure);

        void write_header(const ScoreSel &score, loia::Span<const StaffContext> staves);
        void add_tuplet(const TupletMusic &tuplet);
        void erase_tuplet(ElementId id);

        loia::String format_line(const Mark &mark) const;
        loia::String format_volta(const VoltaMusic &volta) const;
        static loia::usize tail_item_bytes(loia::usize label_bytes) noexcept;
        loia::usize line_tail_bytes(const Mark &mark) const;
        loia::usize volta_tail_bytes(const VoltaMusic &volta) const;

        bool budget_exhausted() const noexcept;
        bool try_append_bar(const MeasureMusic &measure, loia::usize owned_tail_bytes);

        WindowText finish(loia::Span<const Mark> spanners, loia::Span<const VoltaMusic> voltas,
                          loia::Optional<loia::i32> next_measure = loia::nullopt);
        WindowText finish_labels(loia::Span<const loia::String> lines, loia::Span<const loia::String> voltas,
                                 loia::Optional<loia::i32> next_measure = loia::nullopt);

    private:
        loia::String format_bar(const MeasureMusic &measure) const;

        bool ids_ = false;
        loia::usize max_bytes_ = 0;
        loia::i32 first_measure_ = 0;
        ReadPitchMode pitch_mode_ = ReadPitchMode::CONCERT;
        loia::usize tail_ = 0;
        loia::usize printed_ = 0;
        loia::BTreeMap<ElementId, TupletMusic> tuplets_;
        loia::String text_;
    };

    } // namespace engrave::api
} // extern "C++"
