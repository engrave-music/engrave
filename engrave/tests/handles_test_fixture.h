#pragma once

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
#include <loia/box.h>
#include <loia/btree.h>
#include <loia/fmt.h>
#include <loia/hash_map.h>
#include <loia/initializer_list.h>
#include <loia/limits.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/batch.h"
#include "engrave/src/api/handles.h"
#include "engrave/src/api/state.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/src/score/export_options.h"
#include "engrave/src/score/json.h"
#include "engrave/src/score/score_excerpts.h"
#include "engrave/tests/test_json.h"
#include "engraving/dom/accidental.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/box.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordbracket.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/fingering.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/guitarbend.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/image.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/partialtie.h"
#include "engraving/dom/playcounttext.h"
#include "engraving/dom/property.h"
#include "engraving/dom/rangelock.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/sharedpart.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/spacer.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/system.h"
#include "engraving/dom/systemdivider.h"
#include "engraving/dom/tapping.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/textline.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tiejumppointlist.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/dom/tuplet.h"
#include "engraving/editing/addremoveelement.h"
#include "engraving/editing/editkeysig.h"
#include "engraving/editing/editmeasures.h"
#include "engraving/editing/editpagelocks.h"
#include "engraving/editing/edittremolo.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/infrastructure/eidregister.h"
#include "engraving/rendering/score/layoutdatastore.h"
#include "engraving/rw/inoutdata.h"
#include "engraving/rw/write/twrite.h"
#include "engraving/rw/write/writecontext.h"
#include "engraving/rw/write/writer.h"
#include "engraving/rw/xmlwriter.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"
#include <engrave/engrave.h>
#include <engrave/fs.h>

namespace handles_test {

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
