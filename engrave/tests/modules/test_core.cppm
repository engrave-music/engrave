// SPDX-License-Identifier: GPL-3.0-only
module;

#include <loia/macros/test.h>

export module engrave.test_core;

export import loia;
export import loia.initializer_list;
export import loia.test;
export import muse.global;
export import muse.draw;
export import engrave;
export import engrave.fs;
export import engrave.testing;
export import engrave.engraving.types;
export import engrave.engraving.dom;
export import engrave.engraving.rendering;
export import engrave.engraving.editing;
export import engrave.engraving.rw;
export import engrave.engraving.playback;
export import engrave.iex.musicxml;
export import engrave.internal;
export import engrave.test_json;

// --- engrave/tests/core_test_env.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::test {

struct CoreTestEnv {
    loia::String program;
    loia::String assets;
    loia::String python;
    loia::String mnx_out;
    loia::Vec<loia::String> engine_args;
    loia::Vec<loia::String> golden_corpus;
    loia::Vec<loia::String> inputs_corpus;
    bool deterministic = false;
    bool update_inventory = false;
    loia::Optional<loia::Box<engrave::Engine>> engine_storage;
    engrave::Engine *engine = nullptr;
    loia::Optional<loia::Box<engrave::Document>> describe_anchor;

    void set_engine(loia::Optional<loia::Box<engrave::Engine>> replacement);
    engrave::Document &ensure_describe_anchor();
};

CoreTestEnv &core_env();

} // namespace engrave::test

// --- engrave/tests/harness/harness.h ---
export namespace engrave::harness {

template <typename... Ops>
Batch make_batch(Ops &&...ops) {
    return Batch{loia::Vec<Op>::of(Op{loia::forward<Ops>(ops)}...)};
}

// Native interop observations around a committed edit.
struct Fingerprint {
    loia::String semantic;       // semantic dump (no layout, no ids)
    loia::Vec<loia::String> ids; // "<id> <type> <score>/<tick>/<track>", sorted
    loia::u64 revision = 0;
};

Fingerprint fingerprint(Document &document);

struct OpCase {
    loia::String name;    // unique across all groups
    loia::String fixture; // a corpus file name
    loia::UniqueFn<Batch(Document &) const> make;
    loia::UniqueFn<loia::String(Document &after, const Fingerprint &before, const Fingerprint &committed) const> expect;
};

bool register_cases(loia::Span<OpCase> cases);

template <loia::usize N>
bool register_cases(OpCase (&&cases)[N]) {
    return register_cases(loia::Span<OpCase>(cases, N));
}

const loia::Vec<OpCase> &registered_cases();

loia::String run_case(Engine &engine, const OpCase &op_case, loia::StrView fixture);

// --- helpers for cases and harness tests ------------------------------------

mu::engraving::MasterScore &master_of(Document &document);
loia::Vec<mu::engraving::Score *> scores_of(Document &document);
loia::Vec<mu::engraving::Measure *> measures_of(mu::engraving::Score *score);
mu::engraving::Measure *measure_at(mu::engraving::Score *score, int index);
mu::engraving::Measure &measure_of(mu::engraving::Score &score, loia::usize index);
ElementId id_of(const mu::engraving::EngravingObject &object);
ElementId find_id(Document &document, loia::StrView type,
                  loia::Optional<loia::FnRef<bool(const mu::engraving::EngravingObject &)>> match = loia::nullopt);
ElementId nth_id(Document &document, loia::StrView type, loia::usize index);
mu::engraving::EngravingObject &element(Document &document, const ElementId &id);
Value property(Document &document, const ElementId &id, loia::StrView name);
ScoreSel excerpt(Document &document, loia::usize index);
SegmentAddress address_in(mu::engraving::Score &score, loia::usize index, loia::i32 staff, loia::i32 voice, Fraction offset);
mu::engraving::Segment &segment_of(Document &document, const SegmentAddress &address);

loia::Optional<loia::Box<Document>> open_golden(loia::StrView name);
loia::Optional<loia::Box<Document>> reopen_doc(Document &document, Format format, ScoreSel score = {}, CaptureOptions capture = {});

} // namespace engrave::harness

// --- engrave/tests/handles_test_fixture.h ---
// Element handles: the inventory (H1), the ids a score has after open and create
// (H2), what survives a save and a replay (H3, H4), linked parts (H5), deletion and
// replacement (H7, H8), hostile ids in the input (H9, H10), stale handles (H11),
// addresses (H12) and determinism (H13).  Every test ends with INV: the register is
// a bijection onto the elements that are part of the score, and every element that
// should have an id has one.
//
//   engrave_handles_test --assets=<resources> [--corpus=<file or dir>]... [options]
//   --deterministic       create the engine with sequential ids (H13's child)
//   --update-inventory    rewrite handle_inventory.json from the corpus
//

export namespace handles_test {

using engrave::ElementId;

using engrave::ErrorCode;

using engrave::IdClass;

using mu::engraving::ElementType;

using mu::engraving::EngravingItem;

using mu::engraving::EngravingObject;

using mu::engraving::MasterScore;

using mu::engraving::Measure;

using mu::engraving::MeasureBase;

using mu::engraving::Note;

using mu::engraving::Part;

using mu::engraving::Score;

using mu::engraving::Segment;

using mu::engraving::SegmentType;

using mu::engraving::Staff;
extern loia::String g_assets;
extern loia::String g_inventory;
extern loia::String g_source_root;
extern loia::Vec<loia::String> g_corpus;
extern loia::Vec<loia::String> g_engine_args;
extern loia::String g_program;
extern bool g_deterministic;
extern bool g_update_inventory;
extern engrave::Engine *g_engine;

loia::String read_text(loia::StrView path);
loia::Span<const loia::u8> as_bytes(loia::StrView text);
loia::String text_of(const loia::Vec<loia::u8> &bytes);
/// `text` with `count` bytes from `pos` replaced by `with` (an insertion when `count` is 0).
loia::String spliced(loia::StrView text, loia::usize pos, loia::usize count, loia::StrView with);

const char *class_name(IdClass value);
MasterScore &master_of(engrave::Document &document);
/// Whether an id still names an element that is part of the score.
bool live(MasterScore &master, const ElementId &id);
ElementId engine_id(const EngravingObject &object);
loia::String id_text(const EngravingObject &object);
loia::String object_name(const EngravingObject &object);
/// Where an element is, for the inventory's evidence.
loia::String detail(const EngravingObject &object);

Note *first_note(Score &score);
Segment *first_segment(Score &score, SegmentType kind);
mu::engraving::ChordRest *first_chord_rest(Score &score);
/// The first element of a type that the walk hands an id out for.
EngravingObject *first_live(MasterScore &master, ElementType type);

/// One mutation session on the score, so that the engine's edit commands may run.
struct Command {
    explicit Command(MasterScore &score) : score_(score) {
        score_.cmd_state().clear_error();
        score_.mutation_session()->begin();
    }

    ~Command() {
        if (open_) score_.mutation_session()->end(true);
    }

    Command(const Command &) = delete;
    Command &operator=(const Command &) = delete;

    // Publish identities after source finalization.
    void commit() {
        score_.mutation_session()->end(false);
        open_ = false;
        engrave::assign_missing_ids(score_);
    }

private:
    MasterScore &score_;
    bool open_ = true;
};

template <typename Function>
void commit(MasterScore &master, const Function &function) {
    Command command(master);
    function(master);
    command.commit();
}

loia::Optional<loia::Box<engrave::Document>> open_path(loia::StrView path);
loia::Optional<loia::Box<engrave::Document>> open_text(loia::StrView text, engrave::OpenOptions options = {});
loia::String export_mscz(engrave::Document &document);
loia::BTreeMap<loia::String, loia::String> unzip_entries(loia::StrView zip_bytes);
/// The engine's own MSCX of the score (or of one of its excerpts). The version it
/// carries is the current one, so the reader that repairs ids is the one under test.
loia::String export_mscx(engrave::Document &document, int excerpt_id = -1);
/// The snapshot path: write the score and read it back into a new document.
loia::Optional<loia::Box<engrave::Document>> reopen(engrave::Document &document);

/// A corpus file with one of these extensions (any, when none is given).
loia::String corpus_file(loia::InitList<loia::StrView> extensions);
/// Whether the corpus file is one the engine writes itself, rather than an import that
/// brings its own layout quirks.
bool written_by_engine(loia::StrView path);
// Translate the historical composition input, including its part/instrument metadata.
loia::String composition_input();
loia::Vec<Score *> native_scores(MasterScore &master);
void expect_no_layout(MasterScore &master);
loia::BTreeMap<loia::String, loia::String> native_captures(engrave::Document &document, bool legacy = false);
loia::String source_native(Score &score);

/// What an element is beyond its id: its type, where it sits, and a payload that a
/// save and reload has to preserve.
loia::String payload(const EngravingObject &object);
loia::String describe(const engrave::LiveId &entry);
/// Every id of the document and what it names, keyed by the id's text so that a
/// failure prints ids rather than bytes.
loia::BTreeMap<loia::String, loia::String> element_map(engrave::Document &document);
/// Compares two element maps, reporting the ids that differ rather than the whole map.
void expect_same_ids(const loia::BTreeMap<loia::String, loia::String> &before, const loia::BTreeMap<loia::String, loia::String> &after,
                     loia::StrView what);
/// The first corpus score that has an element of this type with an id.
loia::Optional<loia::Box<engrave::Document>> open_with(ElementType type);

void expect_inv(engrave::Document &document);

struct Evidence {
    IdClass declared = IdClass::PERSISTED;
    int assigned = 0;   // instances the walk gives an id
    int kept = 0;       // of those, how many kept that id through a reload
    int others = 0;     // other instances (not generated)
    int other_kept = 0; // of those, how many kept the id the probe gave them
    // The class of the strongest instance seen: a multi-measure rest and everything it
    // holds is layout's, but the measure and barline types are not, so one instance's
    // class does not decide the type's.
    int strength = -1;
};

int class_strength(IdClass value);
/// Feeds one open document to the inventory: what class each type declares, and whether
/// the ids the walk hands out survive the score's own write and read.
void inventory_evidence(engrave::Document &document, loia::StrView source, loia::BTreeMap<loia::String, Evidence> &evidence);
/// A score with one instance of every type an operation can create, made through the
/// public edit API on a template. The corpus cannot show a type it has no instance of,
/// so the Add pair table and the other creating operations are measured here too.
loia::Optional<loia::Box<engrave::Document>> created_types_document(loia::HashSet<loia::String> &types);

void expect_first_ids(engrave::Document &document);

/// A current-version MSCX of an imported corpus score, plus one of its excerpts:
/// the files the 5.00 reader reads, which is the reader that repairs ids.
struct CraftedInput {
    loia::String master;
    loia::String excerpt;
};

CraftedInput crafted_input();
/// The spans of the text inside every <eid> element.
loia::Vec<loia::Pair<loia::usize, loia::usize>> eid_spans(loia::StrView text);
/// The text with the n-th id replaced.
loia::String with_eid(loia::StrView text, loia::usize index, loia::StrView value);
/// The text with every id `from` renamed to `to`, which gives two elements one id.
loia::String with_copied_id(loia::StrView text, loia::StrView from, loia::StrView to);
/// A corpus MSCX file that has ids of its own and, if asked, a tag.
loia::String corpus_mscx(loia::StrView tag);
/// The id texts of a corpus file, with the type of the element each names.
loia::BTreeMap<loia::String, loia::String> id_types(loia::StrView text);
bool warned_about(engrave::Document &document, loia::StrView text);

/// Whether the crafted text gives the reader a duplicate to repair.
bool reader_sees_duplicate(loia::StrView text);
void expect_repaired(loia::StrView text);

} // namespace handles_test

// --- engrave/tests/read_test_fixture.h ---
// The read API: outline(), query() and get(), against the score code, which walks
// the same score independently.
//
//   engrave_read_test --assets=<resources> [--corpus=<file or dir>]...
//
// The corpus test compares a query with the semantic dump (engrave/src/score/
// score_semantic.cpp).  The comparison is exact and covers the element kinds both
// walks report: for every score of a document, master and excerpts,
//   - each chord, rest and measure repeat of every staff and voice, with its tick and
//     length in ticks;
//   - each note of those chords, with its pitch;
//   - each time signature, key signature and clef, with its tick, staff and value.
// A query over the same types must give one row per dump row with the same fields and
// no row of its own.  What the dump reports and a query does not is out of scope:
// annotations, spanners, frame elements, and everything layout builds.

export namespace read_test {

using engrave::ElementId;

using engrave::ErrorCode;

using engrave::PropertyRead;

using mu::engraving::MasterScore;

// A whole note in the engine's ticks, which is what a Fraction in the API counts.
inline constexpr loia::i64 whole_note_ticks = 4 * mu::engraving::Constants::division;
extern loia::String g_assets;
extern loia::Vec<loia::String> g_corpus;
extern engrave::Engine *g_engine;

/// Owns a `new`-allocated object and deletes it on scope exit.
template <typename T>
class DeletePtr {
public:
    DeletePtr() = default;

    explicit DeletePtr(T *ptr) noexcept : ptr_(ptr) {}

    ~DeletePtr() { delete ptr_; }

    DeletePtr(const DeletePtr &) = delete;
    DeletePtr &operator=(const DeletePtr &) = delete;

    DeletePtr(DeletePtr &&other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

    DeletePtr &operator=(DeletePtr &&other) noexcept {
        if (this != &other) reset(other.release());
        return *this;
    }

    T *get() const noexcept { return ptr_; }

    T *operator->() const noexcept { return ptr_; }

    T &operator*() const noexcept { return *ptr_; }

    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    T *release() noexcept {
        T *ptr = ptr_;
        ptr_ = nullptr;
        return ptr;
    }

    void reset(T *ptr = nullptr) noexcept {
        T *old = ptr_;
        ptr_ = ptr;
        delete old;
    }

private:
    T *ptr_ = nullptr;
};

/// In-place edits of fixture XML. `position_of` fails the test and returns `text.size()` when the
/// needle is absent; the others edit at a position the caller already holds.
loia::usize position_of(loia::StrView text, loia::StrView needle, loia::usize from = 0);
void insert_at(loia::String &text, loia::usize pos, loia::StrView what);
void insert_before(loia::String &text, loia::StrView marker, loia::StrView what);
void erase_range(loia::String &text, loia::usize pos, loia::usize count);
void replace_range(loia::String &text, loia::usize pos, loia::usize count, loia::StrView with);
void replace_first(loia::String &text, loia::StrView from, loia::StrView to);
void replace_all(loia::String &text, loia::StrView from, loia::StrView to);

loia::String read_text(loia::StrView path);
loia::Vec<loia::u8> as_bytes(loia::StrView text);
loia::StrView as_text(loia::Span<const loia::u8> bytes);
loia::Optional<loia::Box<engrave::Document>> open_path(loia::StrView path);
MasterScore &master_of(engrave::Document &document);
loia::i64 ticks_of(const engrave::Fraction &value);
loia::String write470_fixture();

struct ItemLayoutSpy {
    static inline loia::usize count = 0;

    ItemLayoutSpy() {
        count = 0;
        mu::engraving::rendering::score::ScoreRenderer::layout_hook = [](const auto *) { ++count; };
    }

    ~ItemLayoutSpy() { mu::engraving::rendering::score::ScoreRenderer::layout_hook = nullptr; }
};

loia::String formatted_text_fixture();
mu::engraving::TextBase *staff_text_of(MasterScore &master);
mu::engraving::Chord *add_test_grace(mu::engraving::Chord *chord, mu::engraving::NoteType type);

/// Checks the error a call must fail with, without reading .error() of a success.
template <typename T>
void expect_code(const engrave::Result<T> &result, ErrorCode expected, loia::StrView what) {
    if (result) {
        CHECK(false, "{}: the call succeeded", what);
        return;
    }
    CHECK(result.error().code == expected, "{}: {}", what, result.error().message.c_str());
}

/// One mutation session on the score, so that an engine command may run (the batch API is
/// S6's; a read test drives the primitive the same way the handle tests do).
struct Command {
    explicit Command(MasterScore &score) : score_(score) {
        score_.cmd_state().clear_error();
        score_.mutation_session()->begin();
    }

    ~Command() {
        if (open_) score_.mutation_session()->end(false);
    }

    Command(const Command &) = delete;
    Command &operator=(const Command &) = delete;

    void commit() {
        score_.mutation_session()->end(false);
        open_ = false;
        engrave::assign_missing_ids(score_);
    }

private:
    MasterScore &score_;
    bool open_ = true;
};

// One element of the comparison, as a line so that a difference prints readably.
using Row = loia::String;
const char *type_name(const music::Json &kind);
Row event_row(loia::StrView type, int tick, loia::usize staff, loia::usize voice, int ticks);
Row note_row(int tick, loia::usize staff, loia::usize voice, int pitch);
loia::String value_text(const music::Json &value);
// The rows the semantic dump reports for one score body.
void oracle_rows(const music::Json &body, loia::BTreeMultiSet<Row> &rows);
const PropertyRead *property(const engrave::ElementInfo &element, loia::StrView name);
loia::i64 int_property(const engrave::ElementInfo &element, loia::StrView name);
// The rows a query reports, in the same form as oracle_rows.
void query_rows(loia::Span<const engrave::ElementInfo> elements, loia::BTreeMultiSet<Row> &rows);
/// Compares two row sets, reporting the rows whose counts differ rather than the whole
/// set.
void expect_same_rows(const loia::BTreeMultiSet<Row> &expected, const loia::BTreeMultiSet<Row> &actual, loia::StrView what);

inline constexpr loia::StrView compared_types[] = {"Chord", "Rest", "MeasureRepeat", "Note", "Clef", "KeySig", "TimeSig"};

inline constexpr loia::StrView compared_props[] = {"pitch", "timesig", "concertKey"};
loia::Vec<loia::String> names(loia::Span<const loia::StrView> values);
/// Every element of the comparison's types in one score, asked for measure window by
/// measure window so that a large score stays under the result cap, and page by page
/// so that paging is part of every corpus run.
loia::Vec<engrave::ElementInfo> read_all(engrave::Document &document, const engrave::ScoreSel &score, loia::usize measures);

loia::String corpus_file(loia::InitList<loia::StrView> extensions);
/// The first corpus score that has an element of a type.
loia::Optional<loia::Box<engrave::Document>> open_with(loia::StrView type);

loia::u64 layout_count(const mu::engraving::Score &score);

inline constexpr loia::StrView repeat_edit_xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time></attributes>
<barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
<measure number="2"><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure>
<measure number="3"><direction><sound tempo="60"/></direction>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
</part></score-partwise>)";
loia::String dynamics_musicxml(loia::StrView direction, loia::StrView notations, loia::StrView note_attributes = "");
loia::Vec<mu::engraving::Dynamic *> imported_dynamics(engrave::Document &document);
// Parse the exported document before reopening it: successful import alone does
// not establish that literal text was serialized as well-formed XML.
loia::Optional<loia::Box<engrave::Document>> dynamics_native_roundtrip(engrave::Document &document, loia::StrView expected_text = "",
                                                                       engrave::Format format = engrave::Format::MSCX);

loia::String chordline_offset_fixture();
loia::Vec<mu::engraving::ChordLine *> offset_test_lines(mu::engraving::Score &score);
loia::String legacy_segment_fixture(loia::StrView spanners);
loia::String cross_staff_grace_beam_fixture(bool after, int anchor_index);
loia::String s18_break_fixture(loia::StrView breaks);
loia::String s18_break_xml(loia::StrView type);
void expect_s18_breaks(mu::engraving::Measure *measure, loia::Span<const mu::engraving::LayoutBreakType> expected);
void expect_s18_breaks(mu::engraving::Measure *measure, loia::InitList<mu::engraving::LayoutBreakType> expected);
// Compare the output across an explicit ownership boundary, not only a reflow
// which can reuse surviving payloads. Source shells remain transitional L3-L6.
void expect_discard_rebuild_parity(engrave::Document &document, mu::engraving::Score &score, const engrave::ScoreSel &selection = {},
                                   bool require_chord_overrides = false);

} // namespace read_test
