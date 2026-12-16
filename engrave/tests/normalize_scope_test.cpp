/* SPDX-License-Identifier: GPL-3.0-only */

// Scoped normalization: a qualifying note edit revisits only its dirty source
// measures and skips untouched excerpts, and every edit sequence gives the same
// source, ids, revisions, checkpoints, layout and MIDI as the whole-score
// reference mode (NormalizeTracking::force_full).

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

using namespace engrave::score;
using engrave::harness::make_batch;
using engrave::harness::master_of;

namespace {

// Fixture helpers return values, so a failure there ends the run.
template <class T>
T take(engrave::Result<T> result, loia::StrView what) {
    if (!result) loia::panic(loia::format("{}: {}", what, result.error().message));
    return loia::move(*result);
}

void must(bool ok, loia::StrView what) {
    if (!ok) loia::panic(loia::String(what));
}

// Sequential element ids, so that two documents opened from the same bytes
// hand out the same ids for the same edits.
struct SequentialIds {
    bool previous = MScore::deterministic_ids;

    SequentialIds() { MScore::deterministic_ids = true; }

    ~SequentialIds() { MScore::deterministic_ids = previous; }
};

engrave::Engine &engine() { return *engrave::test::core_env().engine; }

loia::Vec<loia::Pair<loia::String, engrave::Value>> props(loia::StrView name, engrave::Value value) {
    return loia::Vec<loia::Pair<loia::String, engrave::Value>>::of(
        loia::Pair<loia::String, engrave::Value>{loia::String(name), loia::move(value)});
}

loia::Vec<engrave::Pitch> pitches(loia::i32 pitch) { return loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitch, loia::nullopt}); }

void apply(engrave::Document &doc, engrave::Batch batch, loia::StrView label) {
    const auto result = doc.edit(batch, engrave::EditOptions{});
    REQUIRE(result, "{}: {}", label, result ? "" : result.error().message.c_str());
    REQUIRE(!result->rejection, "{}: {}", label, result->rejection ? result->rejection->error.message.c_str() : "");
}

loia::i32 quarters_per_measure(engrave::Document &doc) {
    const Fraction ticks = master_of(doc).first_measure()->ticks();
    return static_cast<loia::i32>((ticks.numerator() * 4) / ticks.denominator());
}

// Four parts (treble, piano with two staves, violin), 40 measures of quarter
// notes with accidentals on three staves, and one linked excerpt per part.
const loia::Vec<loia::u8> &large_fixture() {
    static loia::Vec<loia::u8> bytes;
    if (!bytes.empty()) return bytes;
    auto made = take(engine().create_document({.template_id = "Treble_Clef"}), "create");
    engrave::Document &doc = *made;
    apply(doc, make_batch(engrave::AddPart{"piano"}, engrave::AddPart{"violin"}), "parts");
    const loia::i32 have = static_cast<loia::i32>(master_of(doc).nmeasures());
    if (have < 40) apply(doc, make_batch(engrave::InsertMeasures{loia::nullopt, 40 - have}), "measures");
    const loia::i32 beats = quarters_per_measure(doc);
    engrave::Batch notes;
    for (loia::i32 m = 0; m < 40; ++m) {
        for (const loia::i32 staff : {0, 1, 3}) {
            for (loia::i32 q = 0; q < beats; ++q) {
                const loia::i32 pitch = 60 + (m * 5 + q * 3 + staff) % 13;
                notes.ops.push_back(
                    engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{m}, staff, 0, {q, 4}}, {1, 4}, pitches(pitch)});
            }
        }
    }
    apply(doc, loia::move(notes), "notes");
    loia::Vec<engrave::Ref> parts;
    for (const Part *part : master_of(doc).parts()) parts.push_back(engrave::Ref{engrave::from_engine(part->eid())});
    apply(doc, engrave::Batch{loia::Vec<engrave::Op>::of(engrave::Op{engrave::GenerateExcerpts{loia::move(parts)}})}, "excerpts");
    bytes = take(doc.export_score({.format = engrave::Format::MSCZ}), "save fixture");
    return bytes;
}

loia::Box<engrave::Document> open_bytes(loia::Span<const loia::u8> bytes, bool force_full) {
    auto opened = take(engine().open(bytes), "open fixture");
    master_of(*opened).normalize_tracking.force_full = force_full;
    return opened;
}

loia::Box<engrave::Document> open_golden(loia::StrView name, bool force_full) {
    for (const auto &path : engrave::test::core_env().golden_corpus) {
        if (engrave::fs::filename(path) != name) continue;
        auto opened = take(engine().open(path), name);
        master_of(*opened).normalize_tracking.force_full = force_full;
        return opened;
    }
    loia::panic(loia::format("missing golden fixture: {}", name));
}

Measure *measure_at(Score &score, loia::i32 index) {
    Measure *measure = score.first_measure();
    for (loia::i32 i = 0; measure && i < index; ++i) measure = measure->next_measure();
    must(measure != nullptr, "no such measure");
    return measure;
}

ChordRest *chord_rest_at(engrave::Document &doc, loia::i32 measure, loia::i32 staff, loia::i32 nth) {
    loia::i32 seen = 0;
    for (Segment &segment : measure_at(master_of(doc), measure)->segments()) {
        if (!segment.is_chord_rest_type()) continue;
        auto *item = segment.element(staff2track(staff, 0));
        if (!item || !item->is_chord_rest()) continue;
        if (seen++ == nth) return to_chord_rest(item);
    }
    loia::panic(loia::format("no chord or rest {} in measure {} staff {}", nth, measure, staff));
}

engrave::ElementId chord_id(engrave::Document &doc, loia::i32 measure, loia::i32 staff, loia::i32 nth) {
    return engrave::harness::id_of(*chord_rest_at(doc, measure, staff, nth));
}

engrave::ElementId note_id(engrave::Document &doc, loia::i32 measure, loia::i32 staff, loia::i32 nth) {
    ChordRest *cr = chord_rest_at(doc, measure, staff, nth);
    must(cr->is_chord(), "not a chord");
    return engrave::harness::id_of(*to_chord(cr)->notes().front());
}

engrave::ElementId measure_id(engrave::Document &doc, loia::i32 index) {
    return engrave::harness::id_of(*measure_at(master_of(doc), index));
}

loia::String ids_text(const loia::Vec<engrave::ElementId> &ids) {
    loia::String out;
    for (const auto &id : ids) out += engrave::to_string(id) + " ";
    return out;
}

// Compare source and IDs at each step. Render and export MIDI once per sequence.
struct Observed {
    loia::String result;
    loia::String semantic;
    loia::Vec<loia::String> ids;
    loia::Vec<loia::String> mscx;
    loia::u64 revision = 0;
};

loia::Vec<engrave::ScoreSel> selections(engrave::Document &doc) {
    loia::Vec<engrave::ScoreSel> out = loia::Vec<engrave::ScoreSel>::of(engrave::ScoreSel{});
    for (loia::usize i = 0; i < master_of(doc).excerpts().size(); ++i) out.push_back(engrave::harness::excerpt(doc, i));
    return out;
}

Observed observe(engrave::Document &doc, loia::String result) {
    Observed seen;
    seen.result = loia::move(result);
    for (const auto &sel : selections(doc)) {
        const auto mscx = take(doc.export_score({.format = engrave::Format::MSCX, .score = sel}), "MSCX export");
        seen.mscx.emplace_back(reinterpret_cast<const char *>(mscx.data()), mscx.size());
    }
    auto print = engrave::harness::fingerprint(doc);
    seen.semantic = loia::move(print.semantic);
    seen.ids = loia::move(print.ids);
    seen.revision = print.revision;
    return seen;
}

// One document of a differential pair; records what each step returns.
struct Session {
    loia::Box<engrave::Document> doc;
    loia::Vec<Observed> trace;
    // Per step: how the edit's normalizations ran (not compared). A restored
    // checkpoint rebuilds the master, so totals are summed here.
    loia::String paths;
    NormalizeStats total;

    NormalizeStats stats() { return master_of(*doc).normalize_tracking.stats; }

    void edit(engrave::Batch batch, engrave::EditMode mode = engrave::EditMode::Atomic) {
        const auto before = stats();
        const auto result = doc->edit(batch, engrave::EditOptions{.mode = mode});
        const auto after = stats();
        const auto &master = master_of(*doc);
        const auto &cache = master.rhythm_baseline;
        if (cache.document_epoch == master.document_epoch) {
            loia::HashMap<loia::String, loia::u64> expected;
            for (const auto &v : verify_structure(master)) ++expected[v.key];
            REQUIRE(expected.size() == cache.multiplicity.size());
            for (const auto &[key, count] : expected) {
                const auto it = cache.multiplicity.find(key);
                REQUIRE(it != cache.multiplicity.end());
                CHECK(it->second == count);
            }
        }
        total.full_runs += after.full_runs - before.full_runs;
        total.narrow_runs += after.narrow_runs - before.narrow_runs;
        total.measure_visits += after.measure_visits - before.measure_visits;
        total.escalations += after.escalations - before.escalations;
        total.carried += after.carried - before.carried;
        paths += loia::format("[{}: {}n/{}f/{}v] ", trace.size(), after.narrow_runs - before.narrow_runs,
                              after.full_runs - before.full_runs, after.measure_visits - before.measure_visits);
        loia::String text;
        if (!result) {
            text = loia::format("error {}", static_cast<int>(result.error().code));
        } else {
            text = loia::format("rev={} applied={} reject={} created={} removed={} replaced={}", result->revision, result->applied,
                                result->rejection ? static_cast<loia::i64>(result->rejection->op_index) : -1, ids_text(result->created),
                                ids_text(result->removed), ids_text(result->replaced));
            for (const auto &op : result->ops) {
                for (const auto &made : op.created) text += made ? engrave::to_string(*made) + "," : loia::String("-,");
                text += ";";
            }
        }
        trace.push_back(observe(*doc, loia::move(text)));
    }

    // An edit the scoped mode must normalize per dirty measure only.
    void narrow(engrave::Batch batch, loia::StrView label) {
        const auto before = total;
        edit(loia::move(batch));
        if (master_of(*doc).normalize_tracking.force_full) return;
        CHECK(total.full_runs == before.full_runs, "{}: expected only measure-scoped normalization", label);
        CHECK(total.narrow_runs > before.narrow_runs, "{}: expected a measure-scoped normalization", label);
    }

    // An edit whose dependencies the scoped mode must not bound.
    void full(engrave::Batch batch, loia::StrView label) {
        const auto before = total;
        edit(loia::move(batch));
        if (master_of(*doc).normalize_tracking.force_full) return;
        CHECK(total.full_runs > before.full_runs, "{}: expected a whole-score normalization", label);
        CHECK(total.narrow_runs == before.narrow_runs, "{}: the scoped path must not run", label);
    }

    // A direct DOM change outside any batch, as legacy callers make it.
    void direct(loia::FnRef<void(MasterScore &)> change) {
        MasterScore &master = master_of(*doc);
        change(master);
        master.set_layout_all();
        // Finish the direct source edit before observing it. Rendering no longer normalizes the score.
        normalize_document(master);
        trace.push_back(observe(*doc, "direct"));
    }

    void checkpoint(loia::StrView name) {
        const auto made = doc->checkpoint(name);
        trace.push_back(observe(*doc, made ? loia::String("checkpoint") : loia::String("checkpoint failed")));
    }

    void restore(loia::StrView name) {
        // Restore rebuilds the project, so the reference mode is set again.
        const bool force_full = master_of(*doc).normalize_tracking.force_full;
        const auto restored = doc->restore_checkpoint(name);
        master_of(*doc).normalize_tracking.force_full = force_full;
        trace.push_back(observe(*doc, restored ? loia::String("restore") : loia::String("restore failed")));
    }
};

void expect_same(Session &scoped, Session &full, loia::StrView label) {
    REQUIRE(scoped.trace.size() == full.trace.size(), "{}", label);
    for (loia::usize i = 0; i < scoped.trace.size(); ++i) {
        const Observed &a = scoped.trace[i];
        const Observed &b = full.trace[i];
        CHECK(a.result == b.result, "{} step {}: {} vs {}", label, i, a.result, b.result);
        CHECK(a.revision == b.revision, "{} step {}", label, i);
        CHECK(a.ids == b.ids, "{} step {}: element ids", label, i);
        CHECK(a.semantic == b.semantic, "{} step {}: semantic dump", label, i);
        CHECK(a.mscx == b.mscx, "{} step {}: native MSCX", label, i);
    }
    const auto a = selections(*scoped.doc);
    const auto b = selections(*full.doc);
    REQUIRE(a.size() == b.size());
    for (loia::usize i = 0; i < a.size(); ++i) {
        const auto lhs = take(scoped.doc->render({.score = a[i], .format = engrave::RenderFormat::SVG}), "SVG render");
        const auto rhs = take(full.doc->render({.score = b[i], .format = engrave::RenderFormat::SVG}), "SVG render");
        CHECK(lhs.pages == rhs.pages, "{} score {}: SVG pages", label, i);
    }
    const auto midi = take(scoped.doc->export_score({.format = engrave::Format::MIDI}), "MIDI export");
    const auto reference = take(full.doc->export_score({.format = engrave::Format::MIDI}), "MIDI export");
    CHECK(midi == reference, "{}: MIDI", label);
}

template <class Script>
void differential(loia::FnRef<loia::Box<engrave::Document>(bool)> open, Script &&script, loia::StrView label,
                  NormalizeStats *scoped_stats = nullptr) {
    Session scoped{open(false), {}, {}, {}};
    Session full{open(true), {}, {}, {}};
    script(scoped);
    script(full);
    loia::eprintln("normalize scope: {} scoped steps (narrow/full runs, measures visited): {}", label, scoped.paths);
    expect_same(scoped, full, label);
    CHECK(full.total.narrow_runs == 0u, "{}", label);
    if (scoped_stats) *scoped_stats = scoped.total;
}

engrave::Op failing_op() {
    // Prepares fine, fails at run time after the earlier operations wrote.
    return engrave::SetProperty{engrave::OpRef{0, 99}, "color", engrave::Color{0, 0, 0}};
}

} // namespace

TEST("NormalizeScope/SingleNoteEditVisitsOnlyItsMeasureAndSkipsUntouchedExcerpts") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    auto scoped = open_bytes(bytes.as_span(), false);
    auto full = open_bytes(bytes.as_span(), true);
    MasterScore &scoped_master = master_of(*scoped);
    REQUIRE(scoped_master.excerpts().size() == 3u);
    const loia::usize measures = scoped_master.nmeasures();
    const loia::usize scores = scoped_master.score_list().size();
    REQUIRE(measures >= 40u);

    const auto edit_one = [](engrave::Document &doc) {
        const auto before = master_of(doc).normalize_tracking.stats;
        apply(doc, make_batch(engrave::SetPitch{note_id(doc, 20, 0, 1), 66, loia::nullopt}), "SetPitch");
        const auto after = master_of(doc).normalize_tracking.stats;
        NormalizeStats delta;
        delta.full_runs = after.full_runs - before.full_runs;
        delta.narrow_runs = after.narrow_runs - before.narrow_runs;
        delta.measure_visits = after.measure_visits - before.measure_visits;
        delta.scores_normalized = after.scores_normalized - before.scores_normalized;
        delta.scores_skipped = after.scores_skipped - before.scores_skipped;
        delta.escalations = after.escalations - before.escalations;
        return delta;
    };
    const NormalizeStats narrow = edit_one(*scoped);
    const NormalizeStats reference = edit_one(*full);

    loia::eprintln("normalize scope: single SetPitch on {} measures x {} scores: scoped {} visits ({} narrow, {} full runs, {} scores, "
                   "{} skipped); whole-score {} visits ({} full runs, {} scores)",
                   measures, scores, narrow.measure_visits, narrow.narrow_runs, narrow.full_runs, narrow.scores_normalized,
                   narrow.scores_skipped, reference.measure_visits, reference.full_runs, reference.scores_normalized);
    CHECK(narrow.full_runs == 0u);
    CHECK(narrow.narrow_runs >= 1u);
    CHECK(narrow.escalations == 0u);
    // The master and the treble part's excerpt: anchors + content of one measure each.
    CHECK(narrow.scores_normalized == 2u);
    CHECK(narrow.measure_visits <= 4u);
    // The piano and violin excerpts hold no linked copy of the note.
    CHECK(narrow.scores_skipped >= 2u);
    CHECK(reference.narrow_runs == 0u);
    CHECK(reference.full_runs >= 1u);
    CHECK(reference.measure_visits >= 3u * measures * scores);
    CHECK(!scoped_master.normalize_state.dirty());

    // Same observable result.
    Session a{loia::move(scoped), {}, {}, {}};
    Session b{loia::move(full), {}, {}, {}};
    a.trace.push_back(observe(*a.doc, "after"));
    b.trace.push_back(observe(*b.doc, "after"));
    expect_same(a, b, "single SetPitch");
}

TEST("NormalizeScope/PhraseAndPropertyEditsMatchWholeScoreReference") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    NormalizeStats stats;
    differential(
        [&](bool force) { return open_bytes(bytes.as_span(), force); },
        [](Session &s) {
            engrave::Document &doc = *s.doc;
            // Accidentals: a sharp then a natural later in the same measure.
            s.narrow(make_batch(engrave::SetPitch{note_id(doc, 5, 0, 0), 61, loia::nullopt},
                                engrave::SetPitch{note_id(doc, 5, 0, 2), 60, loia::nullopt}),
                     "accidentals");
            // Re-enter a phrase in a measure of the piano's upper staff.
            s.narrow(
                make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{12}, 1, 0, {0, 1}}, {1, 8}, pitches(63)},
                           engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{12}, 1, 0, {1, 8}}, {1, 8}, pitches(64)},
                           engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{12}, 1, 0, {1, 4}}, {1, 2}, pitches(66)}),
                "phrase");
            // Second voice, articulation, properties and duration.
            s.narrow(
                make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{25}, 3, 1, {0, 1}}, {1, 4}, pitches(70)},
                           engrave::Add{chord_id(doc, 26, 3, 0), "Articulation", props("symbol", engrave::Enum{"articStaccatoAbove"})},
                           engrave::SetProperty{note_id(doc, 27, 0, 0), "color", engrave::Color{255, 0, 0}},
                           engrave::SetProperty{chord_id(doc, 27, 0, 1), "small", true},
                           engrave::SetDuration{chord_id(doc, 30, 0, 0), {1, 8}}),
                "voice, articulation, properties, duration");
            s.checkpoint("before-remove");
            s.narrow(make_batch(engrave::Remove{note_id(doc, 31, 3, 2)}, engrave::Remove{chord_id(doc, 32, 1, 1)}), "remove");
            s.narrow(make_batch(engrave::AddGraceChord{chord_id(doc, 33, 0, 2),
                                                       engrave::GraceEntry{engrave::GraceKind::Acciaccatura, {1, 8}, pitches(73)}}),
                     "grace chord");
            // Restore rebuilds the project and normalizes it whole, as a load does.
            s.restore("before-remove");
            CHECK(!master_of(doc).normalize_state.dirty());
            s.narrow(make_batch(engrave::SetPitch{note_id(doc, 34, 0, 3), 68, loia::nullopt}), "first edit after restore");
            s.narrow(make_batch(engrave::ResetProperty{note_id(doc, 27, 0, 0), "color"}), "reset property");
        },
        "phrase/property sequence", &stats);
    loia::eprintln("normalize scope: phrase/property sequence: {} narrow, {} full runs, {} measure visits, {} escalations, {} carried",
                   stats.narrow_runs, stats.full_runs, stats.measure_visits, stats.escalations, stats.carried);
    CHECK(stats.narrow_runs >= 8u);
    CHECK(stats.escalations == 0u);
}

TEST("NormalizeScope/StructureAndSignatureEditsFallBackToFull") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    differential([&](bool force) { return open_bytes(bytes.as_span(), force); },
                 [](Session &s) {
                     engrave::Document &doc = *s.doc;
                     s.full(make_batch(engrave::SetKeySig{measure_id(doc, 10), 3, loia::nullopt}), "key signature");
                     s.narrow(make_batch(engrave::SetPitch{note_id(doc, 11, 0, 0), 65, loia::nullopt}), "note after key change");
                     s.full(make_batch(engrave::SetTimeSig{measure_id(doc, 15), {3, 4}}), "time signature");
                     s.full(make_batch(engrave::InsertClef{engrave::RelativePosition{engrave::MeasureIndex{18}, 0, 0, {1, 4}}, "F"}),
                            "clef");
                     s.narrow(make_batch(engrave::SetPitch{note_id(doc, 18, 0, 2), 50, loia::nullopt}), "note after clef");
                     s.full(make_batch(engrave::SetRepeatBarlines{measure_id(doc, 3), true, true, 2}), "repeat");
                     // A note edit far from the repeat stays local.
                     s.narrow(make_batch(engrave::SetPitch{note_id(doc, 36, 3, 1), 72, loia::nullopt}), "note far from repeat");
                     s.full(make_batch(engrave::InsertMeasures{measure_id(doc, 20), 2}), "insert measures");
                     s.full(make_batch(engrave::RemoveMeasures{measure_id(doc, 21), measure_id(doc, 21)}), "remove measures");
                     s.narrow(make_batch(engrave::SetPitch{note_id(doc, 22, 0, 0), 62, loia::nullopt}), "note after measure edits");
                     s.full(make_batch(engrave::SetStyle{loia::nullopt, "concertPitch", true}), "style");
                     s.narrow(make_batch(engrave::SetPitch{note_id(doc, 23, 0, 1), 63, loia::nullopt}), "note after style");
                 },
                 "structure sequence");
}

TEST("NormalizeScope/CrossMeasureDependenciesFallBackToFull") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    differential(
        [&](bool force) { return open_bytes(bytes.as_span(), force); },
        [](Session &s) {
            engrave::Document &doc = *s.doc;
            // A note entered across a barline is split and tied; both tie
            // ends are edited, then the end is deleted.
            s.full(make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{6}, 0, 0, {3, 4}}, {1, 2}, pitches(67)}),
                   "tied entry");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 6, 0, 3), 68, loia::nullopt}), "tie start");
            s.full(make_batch(engrave::Remove{note_id(doc, 7, 0, 0)}), "deleted tie end");
            // Slur across measures, an edit under it, then remove its start.
            s.full(make_batch(engrave::AddSpanner{"Slur", chord_id(doc, 8, 0, 2), chord_id(doc, 9, 0, 1), {}}), "slur");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 8, 0, 3), 59, loia::nullopt}), "note under slur");
            s.full(make_batch(engrave::Remove{chord_id(doc, 8, 0, 2)}), "deleted slur start");
            // Hairpin to the end of a later bar, and a note under it.
            s.full(
                make_batch(engrave::AddSpannerToBarEnd{"HairPin", chord_id(doc, 10, 3, 0), engrave::MeasureEnd{measure_id(doc, 11)}, {}}),
                "hairpin");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 11, 3, 1), 77, loia::nullopt}), "note under hairpin");
            // Tuplets, nested, and edits inside them.
            s.full(make_batch(engrave::AddTuplet{chord_id(doc, 13, 0, 0), chord_id(doc, 13, 0, 1), 3, 2}), "tuplet");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 13, 0, 0), 64, loia::nullopt}), "note in tuplet");
            s.full(make_batch(engrave::AddTuplet{chord_id(doc, 13, 0, 0), chord_id(doc, 13, 0, 0), 3, 2}), "nested tuplet");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 13, 0, 0), 65, loia::nullopt}), "note in nested tuplet");
            // Cross-staff: move a piano chord to the lower staff, then edit it.
            s.full(make_batch(engrave::SetProperty{chord_id(doc, 16, 1, 0), "staffMove", loia::i64{1}}), "cross-staff move");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 16, 1, 0), 55, loia::nullopt}), "cross-staff note");
            // Lyrics, and a note in the lyric's measure.
            s.full(make_batch(engrave::AddText{engrave::RelativePosition{engrave::MeasureIndex{19}, 0, 0, {0, 1}}, "lyrics_odd", "la"}),
                   "lyric");
            s.full(make_batch(engrave::SetPitch{note_id(doc, 19, 0, 0), 57, loia::nullopt}), "note with lyric");
            // Hidden staff: hide the violin part directly, then edit it.
            s.direct([](MasterScore &master) { master.parts()[2]->set_show(false); });
            s.narrow(make_batch(engrave::SetPitch{note_id(doc, 24, 3, 0), 74, loia::nullopt}), "hidden staff note");
            s.narrow(
                make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{24}, 3, 0, {1, 4}}, {1, 8}, pitches(75)}),
                "hidden staff entry");
            // Chord symbols are global (fret boxes); notes beside them are not.
            s.full(make_batch(engrave::Add{engrave::RelativePosition{engrave::MeasureIndex{28}, 0, 0, {0, 1}}, "Harmony",
                                           props("text", loia::String("Cmaj7"))}),
                   "harmony");
            s.narrow(make_batch(engrave::SetPitch{note_id(doc, 28, 0, 0), 64, loia::nullopt}), "note beside harmony");
        },
        "cross-measure sequence");
}

TEST("NormalizeScope/FailedAtomicBatchAndPrefixRejectionMatchReference") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    NormalizeStats stats;
    differential([&](bool force) { return open_bytes(bytes.as_span(), force); },
                 [](Session &s) {
                     engrave::Document &doc = *s.doc;
                     s.edit(make_batch(engrave::SetPitch{note_id(doc, 2, 0, 0), 70, loia::nullopt}));
                     // Atomic: the edit is rolled back after the failing op.
                     auto atomic = make_batch(
                         engrave::SetPitch{note_id(doc, 2, 0, 1), 71, loia::nullopt},
                         engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{3}, 0, 0, {0, 1}}, {1, 8}, pitches(72)});
                     atomic.ops.push_back(failing_op());
                     s.edit(loia::move(atomic));
                     // Prefix: the applied prefix commits.
                     auto prefix = make_batch(engrave::SetPitch{note_id(doc, 4, 0, 1), 71, loia::nullopt});
                     prefix.ops.push_back(failing_op());
                     s.edit(loia::move(prefix), engrave::EditMode::Prefix);
                     s.edit(make_batch(engrave::SetPitch{note_id(doc, 2, 0, 1), 69, loia::nullopt}));
                 },
                 "failed batches", &stats);
    CHECK(stats.narrow_runs >= 2u);
}

TEST("NormalizeScope/InvalidationBoundaries") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    auto doc = open_bytes(bytes.as_span(), false);
    MasterScore &master = master_of(*doc);
    const auto full = NormalizeState::Scope::FULL;
    const auto all_full = [&]() {
        bool ok = true;
        for (Score *score : master.score_list()) ok = ok && score->normalize_state.scope == full;
        return ok;
    };
    CHECK(!master.normalize_state.dirty());

    // Admission abort restores the pitch fields without publishing any
    // normalization debt. The universal journal restores structural edits too.
    auto atomic = make_batch(engrave::SetPitch{note_id(*doc, 2, 0, 1), 71, loia::nullopt});
    atomic.ops.push_back(failing_op());
    const auto failed = doc->edit(atomic, engrave::EditOptions{});
    REQUIRE(failed);
    REQUIRE(failed->rejection.has_value());
    for (Score *score : master.score_list()) CHECK(!score->normalize_state.dirty());
    auto structural = make_batch(engrave::InsertMeasures{loia::nullopt, 1});
    structural.ops.push_back(failing_op());
    const auto restored = doc->edit(structural, engrave::EditOptions{});
    REQUIRE(restored);
    REQUIRE(restored->rejection.has_value());
    for (Score *score : master.score_list()) CHECK(!score->normalize_state.dirty());
    const auto before = master.normalize_tracking.stats;
    apply(*doc, make_batch(engrave::SetPitch{note_id(*doc, 2, 0, 1), 71, loia::nullopt}), "after rollback");
    CHECK(master.normalize_tracking.stats.full_runs == before.full_runs);
    CHECK(!master.normalize_state.dirty());

    // set_layout_all and direct whole-score invalidation.
    master.set_layout_all();
    CHECK(all_full());
    CHECK((master.normalize_state.deps & normalize_dep::general) != 0);
    normalize_document(master);
    CHECK(!master.normalize_state.dirty());

    // A layout request outside a session dirties every score in full.
    master.set_layout(measure_at(master, 3)->tick(), 0);
    CHECK(all_full());
    normalize_document(master);

    // During a session, wider repaint requests do not add semantic debt.
    master.mutation_session()->begin();
    record_normalize_change(*to_chord(chord_rest_at(*doc, 4, 0, 0))->notes().front());
    master.set_layout(measure_at(master, 4)->tick(), 0);
    CHECK(master.normalize_state.scope == NormalizeState::Scope::MEASURES);
    CHECK(master.normalize_state.spans.size() == 1u);
    record_normalize_change(*to_chord(chord_rest_at(*doc, 4, 0, 0))->notes().front());
    master.set_layout(measure_at(master, 9)->tick(), 0);
    CHECK(master.normalize_state.scope == NormalizeState::Scope::MEASURES);
    CHECK(master.normalize_state.spans.size() == 1u);
    // Global writes carry their dependency.
    normalize_document(master);
    record_normalize_change(*master.staff(0));
    CHECK(all_full());
    CHECK((master.normalize_state.deps & normalize_dep::midi_mapping) != 0);
    master.mutation_session()->end(true);
    normalize_document(master);
    CHECK(!master.normalize_state.dirty());

    // Checkpoints copy the state by value; restore marks it full.
    const auto generation = master.normalize_state.generation;
    CHECK(generation > 0u);
}

TEST("NormalizeScope/GoldenFixturesMatchReference") {
    SequentialIds ids;

    // TAB bends and fretting chains, prebent graces, linked parts, lyrics,
    // repeats with voltas and pedal lines.
    struct Case {
        const char *fixture;
        loia::i32 staff;
    };

    for (const Case &c :
         {Case{"tab_grace_prebend.mscx", 0}, Case{"linked_parts.mscx", 0}, Case{"lyrics.mscx", 0}, Case{"repeat_with_2_voltas.mscx", 0},
          Case{"pedal.mscx", 0}, Case{"ghost_note.mscx", 0}, Case{"chordline_path.mscx", 0}}) {
        differential([&](bool force) { return open_golden(c.fixture, force); },
                     [&](Session &s) {
                         engrave::Document &doc = *s.doc;
                         MasterScore &master = master_of(doc);
                         // Edit every chord of the first two measures that the API lets us change.
                         loia::Vec<engrave::ElementId> targets;
                         for (Measure *m = master.first_measure(); m && targets.size() < 6; m = m->next_measure()) {
                             for (Segment &segment : m->segments()) {
                                 if (!segment.is_chord_rest_type()) continue;
                                 auto *item = segment.element(staff2track(c.staff, 0));
                                 if (item && item->is_chord() && item->eid().is_valid())
                                     targets.push_back(engrave::harness::id_of(*to_chord(item)->notes().front()));
                             }
                         }
                         for (const auto &target : targets) {
                             s.edit(make_batch(engrave::SetProperty{target, "color", engrave::Color{0, 0, 255}}));
                             s.edit(make_batch(engrave::SetPitch{target, 64, loia::nullopt}));
                         }
                         if (!targets.empty()) s.edit(make_batch(engrave::Remove{targets.front()}));
                     },
                     c.fixture);
    }
}

TEST("IncrementalVerify/LinkedPitchAppearanceAndLocalLinesMatchReferenceWithoutScanningRows") {
    SequentialIds ids;
    const auto &bytes = large_fixture();
    differential(
        [&](bool force) { return open_bytes(bytes.as_span(), force); },
        [](Session &s) {
            auto &doc = *s.doc;
            auto &master = master_of(doc);
            s.edit(make_batch(engrave::SetPitch{note_id(doc, 4, 0, 0), 66, loia::nullopt}));
            const auto before = s.stats();
            s.narrow(make_batch(engrave::SetProperty{note_id(doc, 4, 0, 1), "color", engrave::Color{5, 90, 150}}), "color");
            s.narrow(make_batch(engrave::AddSpanner{"Slur", chord_id(doc, 4, 0, 0), chord_id(doc, 4, 0, 3), {}}), "local slur");
            s.narrow(make_batch(engrave::AddSpanner{"HairPin", chord_id(doc, 4, 0, 0), chord_id(doc, 4, 0, 3), {}}), "local hairpin");
            s.narrow(make_batch(engrave::SetPitch{note_id(doc, 4, 0, 1), 69, loia::nullopt}), "pitch under local lines");
            s.narrow(make_batch(engrave::SetProperty{note_id(doc, 4, 0, 1), "color", engrave::Color{50, 5, 120}}),
                     "appearance under lines");
            s.narrow(make_batch(engrave::Add{chord_id(doc, 4, 0, 1), "Articulation", props("symbol", engrave::Enum{"articStaccatoAbove"})}),
                     "articulation under lines");
            if (!master.normalize_tracking.force_full) {
                CHECK(s.stats().local_spanners >= before.local_spanners + 2);
                CHECK(s.stats().rhythm_rows == before.rhythm_rows);
                CHECK(s.stats().baseline_rebuilds == before.baseline_rebuilds);
            }
            master.invalidate_repeat_list();
            s.edit(make_batch(engrave::SetPitch{note_id(doc, 5, 0, 0), 65, loia::nullopt}));
            CHECK(!master.repeat_list_stale());
        },
        "certified linked edits");
}

TEST("IncrementalVerify/SignatureAtJumpAndStaleRepeatListsMatchReference") {
    SequentialIds ids;
    differential(
        [](bool force) {
            auto path = engrave::fs::join(engrave::test::source_root(),
                                          "engrave/tests/score/playback/playbackmodel_data/da_capo_al_fine/da_capo_al_fine.mscx");
            auto doc = take(engine().open(path), "jump fixture");
            master_of(*doc).normalize_tracking.force_full = force;
            return doc;
        },
        [](Session &s) {
            auto &doc = *s.doc;
            auto &master = master_of(doc);
            s.full(make_batch(engrave::SetKeySig{measure_id(doc, 0), 2, loia::nullopt}), "jump destination");
            s.full(make_batch(engrave::SetKeySig{measure_id(doc, 5), -2, loia::nullopt}), "jump origin");
            master.invalidate_repeat_list();
            s.edit(make_batch(engrave::SetPitch{note_id(doc, 5, 0, 1), 66, loia::nullopt}));
            CHECK(!master.repeat_list_stale());
            CHECK(!master.repeat_ties_pending());
        },
        "jump signatures");
}

TEST("IncrementalVerify/UntrackedDirectPropertyWriteInSessionNormalizes") {
    auto doc = take(engine().create_document({.template_id = "Treble_Clef"}), "create");
    apply(*doc, make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}}, {1, 4}, pitches(60)}),
          "enter c4");
    auto &master = master_of(*doc);
    ChordRest *cr = chord_rest_at(*doc, 0, 0, 0);
    REQUIRE(cr->is_chord());
    Note *note = to_chord(cr)->notes().front();
    REQUIRE(note->accidental() == nullptr);

    master.mutation_session()->run([&] {
        note->set_property(Pid::PITCH, 61);
        note->set_property(Pid::TPC1, 21);
        note->set_property(Pid::TPC2, 21);
    });

    REQUIRE(note->accidental() != nullptr);
    CHECK(note->accidental()->accidental_type() == AccidentalType::SHARP);
}
