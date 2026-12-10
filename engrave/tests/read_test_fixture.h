#pragma once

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

#include <loia/box.h>
#include <loia/btree.h>
#include <loia/fmt.h>
#include <loia/initializer_list.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/time.h>
#include <loia/traits.h>
#include <loia/tuple.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/state.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/score/json.h"
#include "engrave/src/score/score_metadata.h"
#include "engrave/src/score/score_positions.h"
#include "engrave/src/score/score_semantic.h"
#include "engrave/tests/test_json.h"
#include "engraving/automation/automationdata.h"
#include "engraving/automation/tempovalues.h"
#include "engraving/dom/accidental.h"
#include "engraving/dom/anchors.h"
#include "engraving/dom/bagpembell.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/breath.h"
#include "engraving/dom/capo.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordbracket.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/fingering.h"
#include "engraving/dom/glissando.h"
#include "engraving/dom/groups.h"
#include "engraving/dom/guitarbend.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/image.h"
#include "engraving/dom/imageStore.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/jump.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurenumber.h"
#include "engraving/dom/measurerepeat.h"
#include "engraving/dom/mmrest.h"
#include "engraving/dom/mmrestrange.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/noteline.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/ottava.h"
#include "engraving/dom/page.h"
#include "engraving/dom/parenthesis.h"
#include "engraving/dom/part.h"
#include "engraving/dom/property.h"
#include "engraving/dom/rangelock.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/spannermap.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tapping.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/tempotimeline.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/textline.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tiejumppointlist.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/dom/trill.h"
#include "engraving/dom/tuplet.h"
#include "engraving/editing/addremoveelement.h"
#include "engraving/editing/editpart.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/editing/reset.h"
#include "engraving/infrastructure/eidregister.h"
#include "engraving/normalization/normalize.h"
#include "engraving/normalization/notes.h"
#include "engraving/playback/flatplaybackscore.h"
#include "engraving/playback/metaparsers/notearticulationsparser.h"
#include "engraving/rendering/score/chordlayout.h"
#include "engraving/rendering/score/horizontalspacing.h"
#include "engraving/rendering/score/layoutcontext.h"
#include "engraving/rendering/score/layoutdatastore.h"
#include "engraving/rendering/score/measurelayout.h"
#include "engraving/rendering/score/modifydom.h"
#include "engraving/rendering/score/restlayout.h"
#include "engraving/rendering/score/scorerenderer.h"
#include "engraving/rendering/score/systemlayout.h"
#include "engraving/rendering/score/tlayout.h"
#include "engraving/rendering/score/tupletlayout.h"
#include "engraving/rw/inoutdata.h"
#include "engraving/rw/write/twrite.h"
#include "engraving/rw/write/write470diagnostics.h"
#include "engraving/rw/write/writecontext.h"
#include "engraving/rw/write/writer.h"
#include "engraving/rw/xmlwriter.h"
#include "engraving/types/constants.h"
#include "global/io/buffer.h"
#include "importexport/musicxml/internal/musicxmlconfiguration.h"
#include "serialization/xmlstreamreader.h"
#include "serialization/zipreader.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>
#include <engrave/testing/write470.h>

namespace read_test {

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
