#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.fs;
import engrave.score.dom;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

namespace {

using engrave::Batch;
using engrave::Color;
using engrave::ElementId;
using engrave::ErrorCode;
using engrave::ResetProperty;
using engrave::SetProperty;
using engrave::SetStyle;
using engrave::harness::find_id;
using engrave::harness::master_of;
using engrave::harness::open_golden;
using engrave::harness::property;
using engrave::harness::reopen_doc;

auto &g_corpus = engrave::test::core_env().golden_corpus;
auto &g_engine = engrave::test::core_env().engine;

constexpr loia::StrView chordline_fixture = "chordline_path.mscx";

loia::String corpus_path(loia::StrView name) {
    for (const auto &path : g_corpus)
        if (engrave::fs::filename(path) == name) return path;
    return {};
}

template <typename... Ops>
Batch batch_of(Ops &&...ops) {
    return engrave::harness::make_batch(loia::forward<Ops>(ops)...);
}

template <typename... P>
loia::Vec<engrave::Pitch> pitches_of(P... pitches) {
    return loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitches, loia::nullopt}...);
}

loia::Optional<loia::Box<engrave::Document>> make_doc(loia::StrView tmpl = "Treble_Clef") {
    auto made = g_engine->create_document({.template_id = loia::String(tmpl)});
    CHECK(made, "{}", made.error().message.c_str());
    return made ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*made)) : loia::nullopt;
}

loia::String native_source(engrave::Document &document) {
    auto exported = engrave::runtime::export_native_score(
        engrave::DocAccess::context(document), *engrave::DocAccess::master_score(document), engrave::Format::MSCX,
        engrave::runtime::ScoreWriteOptions{.standalone_score = true, .transaction_snapshot = true});
    CHECK(exported, "{}", exported.error().message.c_str());
    return exported ? loia::String(reinterpret_cast<const char *>(exported->data()), exported->size()) : loia::String{};
}

void expect_rejected(const engrave::Result<engrave::EditResult> &res, loia::usize applied, loia::usize op_idx, ErrorCode code) {
    REQUIRE(res, "{}", res.error().message.c_str());
    REQUIRE(res->rejection);
    CHECK(res->applied == applied);
    CHECK(res->rejection->op_index == op_idx);
    CHECK(res->rejection->error.code == code);
    CHECK(!res->rejection->error.poisoned);
}

// --- Named checkpoints & archive limits -------------------------------------

TEST("Checkpoint/RestoresSourceAndIdsBeforeNativeSave") {
    auto document = open_golden(chordline_fixture);
    REQUIRE(document);
    const auto before = native_source(**document);
    loia::Vec<ElementId> ids;
    for (const auto &entry : engrave::live_ids(master_of(**document))) ids.push_back(entry.id);
    REQUIRE((*document)->checkpoint("before"));
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    REQUIRE((*document)->edit(batch_of(engrave::InsertMeasures{outline->measures.front().id, 2})));
    REQUIRE((*document)->restore_checkpoint("before"));
    CHECK(native_source(**document) == before);
    loia::Vec<ElementId> restored_ids;
    for (const auto &entry : engrave::live_ids(master_of(**document))) restored_ids.push_back(entry.id);
    CHECK(restored_ids == ids);
    for (const auto *score : master_of(**document).score_list())
        CHECK(score->layout_data_store()->layout_state.whole_count + score->layout_data_store()->layout_state.range_count == 0u);
    auto reopened = reopen_doc(**document, engrave::Format::MSCZ);
    REQUIRE(reopened);
    const auto restored_outline = (*reopened)->outline();
    REQUIRE(restored_outline);
    CHECK(restored_outline->measures.size() == outline->measures.size());
}

TEST("Checkpoint/RestoresGoldenSourceBytesExactly") {
    for (const auto &path : g_corpus) {
        const loia::StrView name = engrave::fs::filename(path);
        INFO("{}", loia::String(name));
        auto opened = g_engine->open(path);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &document = **opened;
        const auto before = native_source(document);
        REQUIRE(document.checkpoint("source"));
        REQUIRE(document.restore_checkpoint("source"));
        const auto after = native_source(document);
        if (before != after) {
            const auto output = engrave::fs::join(".runtime/checkpoint-diffs", name);
            loia::ignore = engrave::fs::create_directories(output);
            loia::ignore = engrave::fs::write_file_string(engrave::fs::join(output, "before.mscx"), loia::StrView(before));
            loia::ignore = engrave::fs::write_file_string(engrave::fs::join(output, "after.mscx"), loia::StrView(after));
        }
        CHECK(before == after);
    }
}

TEST("Checkpoint/LimitAndCancellationKeepExistingCheckpoint") {
    auto document = open_golden(chordline_fixture);
    REQUIRE(document);
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    const auto mscx_before = (*document)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(mscx_before);
    REQUIRE((*document)->checkpoint("before"));

    // Mid-serialization cancellation leaves document and original checkpoint intact.
    int polls = 0;
    const auto cancelled = (*document)->checkpoint("before", [&] { return ++polls == 64; });
    REQUIRE(!cancelled);
    CHECK(cancelled.error().code == ErrorCode::CANCELLED);
    CHECK(!cancelled.error().poisoned);
    CHECK(polls == 64);
    CHECK((*document)->revision() == revision);
    CHECK(*(*document)->export_score({.format = engrave::Format::MSCX}) == *mscx_before);

    // Byte-limit refusal also keeps original checkpoint intact.
    auto &state = engrave::DocAccess::impl(**document);
    state.checkpoint_byte_limit = 1;
    const auto refused = (*document)->checkpoint("before");
    REQUIRE(!refused);
    CHECK(refused.error().code == ErrorCode::RESOURCE_LIMIT);

    REQUIRE((*document)->edit(batch_of(SetProperty{find_id(**document, "Note"), "color", Color{255, 0, 0}})));
    REQUIRE((*document)->restore_checkpoint("before"));
    CHECK(native_source(**document) == before);
}

TEST("Checkpoint/OversizedCaptureStopsOnBudgetAndReplacesNameNearLimit") {
    // 1. Oversized metadata stops early on byte limit and succeeds once budget grows.
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        auto &master = master_of(**document);
        master.meta_tags()["large metadata"] = loia::String::repeated('&', 48 * 1024);
        auto &state = engrave::DocAccess::impl(**document);
        state.checkpoint_byte_limit = 64 * 1024;
        int limited_polls = 0;
        const auto rejected = (*document)->checkpoint("large", [&] {
            ++limited_polls;
            return false;
        });
        REQUIRE(!rejected);
        CHECK(rejected.error().code == ErrorCode::RESOURCE_LIMIT);
        CHECK(!rejected.error().poisoned);
        CHECK(state.checkpoints.empty());
        state.checkpoint_byte_limit = 1024 * 1024;
        int full_polls = 0;
        REQUIRE((*document)->checkpoint("large", [&] {
            ++full_polls;
            return false;
        }));
        CHECK(limited_polls > 64);
        CHECK(limited_polls < full_polls);
    }

    // 2. Large tempo timeline exhausts budget before serialization (single poll).
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        auto &state = engrave::DocAccess::impl(**document);
        state.checkpoint_byte_limit = 64 * 1024;
        engrave::score::TempoValues tempo;
        for (int tick = 0; tick < 4096; ++tick) tempo.emplace_back(tick, 2.0 + (tick % 2));
        engrave::score::TempoTimeline timeline;
        timeline.rebuild(tempo, {});
        master_of(**document).set_tempo_timeline_override(loia::move(timeline));
        int polls = 0;
        const auto result = (*document)->checkpoint("timeline", [&] {
            ++polls;
            return false;
        });
        REQUIRE(!result);
        CHECK(result.error().code == ErrorCode::RESOURCE_LIMIT);
        CHECK(polls == 1);
        CHECK(state.checkpoints.empty());
    }

    // 3. Replacing an existing checkpoint name near the byte limit reuses its budget.
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        auto &state = engrave::DocAccess::impl(**document);
        const auto baseline = state.capture_snapshot();
        REQUIRE(baseline);
        const loia::String name = loia::String::repeated('x', state.checkpoint_byte_limit - 3 * baseline->byte_count);
        const loia::StrView name_sv(name);
        REQUIRE((*document)->checkpoint(name_sv));
        REQUIRE((*document)->checkpoint("other"));
        const auto note = find_id(**document, "Note");
        const auto original = property(**document, note, "color");
        const engrave::Value red = Color{255, 0, 0};
        REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", red})));
        REQUIRE((*document)->checkpoint(name_sv));
        CHECK(state.checkpoints.size() == 2u);
        REQUIRE((*document)->restore_checkpoint("other"));
        CHECK(property(**document, note, "color") == original);
        REQUIRE((*document)->restore_checkpoint(name_sv));
        CHECK(property(**document, note, "color") == red);
    }
}

TEST("Checkpoint/PreservesWhitespaceRuntimeTempoSubToleranceOffsetAndInternalRestore") {
    // Whitespace preservation across checkpoint + public MSCX.
    {
        using Prop = loia::Pair<loia::String, engrave::Value>;
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        const engrave::RelativePosition at{};
        const auto added = (*document)->edit(batch_of(
            engrave::AddText{at, "staff", "  first  line\nsecond  "}, engrave::AddText{at, "lyrics_odd", "  lyric  one\nlyric  two  "},
            engrave::Add{at, "Harmony", loia::Vec<Prop>::of(Prop{"text", loia::String("no chord")})}));
        REQUIRE((added && !added->rejection));
        const auto harmony = engrave::resolve(master_of(**document), *added->ops[2].created.front());
        REQUIRE((harmony && harmony->object->is_harmony()));
        auto *symbol = engrave::score::to_harmony(harmony->object);
        REQUIRE(!symbol->chords().empty());
        symbol->chords().front()->set_text_name("  chord  one\nchord  two  ");
        const engrave::ExportOptions mscx{.format = engrave::Format::MSCX};
        const auto before = (*document)->export_score(mscx);
        REQUIRE(before);
        const loia::StrView xml(reinterpret_cast<const char *>(before->data()), before->size());
        CHECK(xml.contains("<text>  first  line<br/>second  </text>"));
        CHECK(xml.contains("<text>  lyric  one<br/>lyric  two  </text>"));
        CHECK(xml.contains("<name>  chord  one\nchord  two  </name>"));
        REQUIRE((*document)->checkpoint("whitespace"));
        REQUIRE((*document)->restore_checkpoint("whitespace"));
        CHECK(*(*document)->export_score(mscx) == *before);
    }

    // Runtime tempo override + sub-tolerance offset + internal snapshot restore with 0 named budget.
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        const auto note = find_id(**document, "Note");
        REQUIRE((*document)->edit(batch_of(SetProperty{note, "offset", engrave::Point{0.00005, -0.00003}})));
        auto &master = master_of(**document);
        engrave::score::TempoTimeline timeline;
        timeline.rebuild(engrave::score::TempoValues::of(loia::Pair{0, 3.0}), {});
        timeline.set_tempo_multiplier(engrave::score::BeatsPerSecond(1.5));
        master.set_tempo_timeline_override(timeline);

        const auto before = native_source(**document);
        REQUIRE((*document)->checkpoint("state"));
        master.set_tempo_timeline_override(loia::nullopt);
        REQUIRE((*document)->edit(batch_of(SetProperty{note, "offset", engrave::Point{2.0, 3.0}})));
        REQUIRE((*document)->restore_checkpoint("state"));
        CHECK((loia::get<engrave::Point>(property(**document, note, "offset"))) == (engrave::Point{0.00005, -0.00003}));
        CHECK_NEAR(master_of(**document).tempo_timeline().utick2utime(1920), 8.0 / 9.0, 1e-9);
        CHECK(native_source(**document) == before);

        auto &state = engrave::DocAccess::impl(**document);
        state.checkpoint_byte_limit = 0;
        const auto revision = (*document)->revision();
        const auto snapshot = state.capture_snapshot();
        REQUIRE(snapshot);
        REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
        REQUIRE((*document)->revision() > revision);
        REQUIRE(state.restore_snapshot(*snapshot, false));
        CHECK((*document)->revision() == revision);
        CHECK(native_source(**document) == before);
        const auto missing = (*document)->restore_checkpoint("missing");
        REQUIRE(!missing);
        CHECK(missing.error().code == ErrorCode::NOT_FOUND);
    }
}

TEST("Checkpoint/RestoresSnapshotAbovePublicImportLimit") {
    auto document = open_golden(chordline_fixture);
    REQUIRE(document);
    loia::String payload = loia::String::repeated(' ', 16 * 1024 * 1024);
    constexpr loia::StrView alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    loia::u32 random = 0x9e3779b9;
    for (char &value : payload) {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        value = alphabet[random & 63];
    }
    master_of(**document).meta_tags()["large metadata"] = loia::String(payload);
    REQUIRE((*document)->checkpoint("large"));
    REQUIRE(engrave::DocAccess::impl(**document).checkpoints.front().snapshot.bytes.size() > 8u * 1024 * 1024);
    master_of(**document).meta_tags()["large metadata"] = "changed";
    REQUIRE((*document)->restore_checkpoint("large"));
    CHECK(master_of(**document).meta_tags().at("large metadata") == payload);
}

TEST("Checkpoint/UnreadableExcerptLeavesTheLiveDocumentIntact") {
    auto document = open_golden("linked_parts.mscx");
    REQUIRE(document);
    REQUIRE((*document)->checkpoint("linked"));
    auto &snapshot = engrave::DocAccess::impl(**document).checkpoints.front().snapshot;
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    auto original = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::READ_ONLY, loia::move(snapshot.bytes));
    engrave::base::ZipReader source(&original);
    const auto entries = source.file_info_list();
    for (bool corrupt : {false, true}) {
        INFO("{}", corrupt);
        loia::Vec<loia::u8> archive;
        auto out = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY, &archive);
        engrave::base::ZipWriter writer(&out, engrave::base::ZipWriter::Compression::STORE);
        const loia::String marker = "damaged excerpt payload";
        bool replaced = false;
        for (const auto &entry : entries) {
            const loia::String name(entry.file_path.data(), entry.file_path.size());
            if (!replaced && name.starts_with("Excerpts/") && name.ends_with(".mscx")) {
                writer.add_file(name, corrupt ?
                                          loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(marker.data()), marker.size()) :
                                          loia::Span<const loia::u8>{});
                replaced = true;
            } else {
                writer.add_file(name, source.file_data(name));
            }
        }
        writer.close();
        REQUIRE((replaced && !writer.has_error()));
        if (corrupt) {
            loia::StrView raw(reinterpret_cast<const char *>(archive.data()), archive.size());
            const auto payload = raw.find(marker);
            REQUIRE(payload);
            archive[*payload] = 'X';
        }
        snapshot.bytes = loia::move(archive);
        const auto result = (*document)->restore_checkpoint("linked");
        REQUIRE(!result);
        CHECK(result.error().code == ErrorCode::IO);
        CHECK(result.error().message.contains("cannot read excerpt"));
        CHECK((*document)->revision() == revision);
        CHECK(native_source(**document) == before);
    }
}

TEST("EditAtomic/MasterReadLeavesTheExactAggregateZipBudgetAvailable") {
    constexpr loia::usize entry_limit = 64 * 1024 * 1024;
    constexpr loia::StrView master_xml("<museScore version=\"5.00\"><Score/></museScore>");
    const loia::Vec<loia::u8> master(reinterpret_cast<const loia::u8 *>(master_xml.data()),
                                     reinterpret_cast<const loia::u8 *>(master_xml.data()) + master_xml.size());
    loia::Vec<loia::u8> archive;
    {
        auto out = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY, &archive);
        engrave::base::ZipWriter writer(&out);
        writer.add_file("score.mscx", master);
        loia::Vec<loia::u8> padding(entry_limit);
        for (const auto *name : {"Pictures/one", "Pictures/two", "Pictures/three"}) writer.add_file(name, padding);
        padding.resize(entry_limit - master.size());
        writer.add_file("Pictures/last", padding);
        writer.close();
        REQUIRE(!writer.has_error());
    }
    auto in = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::READ_ONLY, &archive);
    engrave::score::MscReader reader({.device = &in});
    REQUIRE(reader.open());
    CHECK(reader.read_score_file() == master);
    for (const auto *name : {"one", "two", "three"}) CHECK(reader.read_image_file(name).size() == entry_limit);
    CHECK(reader.read_image_file("last").size() == entry_limit - master.size());
    CHECK(!reader.has_error());
    CHECK(reader.read_score_file().empty());
    CHECK(reader.has_error());
}

// --- Public EditMode::Atomic smoke & cancellation ---------------------------

TEST("EditAtomic/PublicRollbackSmokeCancellationAndCommitThrow") {
    // 1. Late rejection restores linked state, versions, tempo override, and named checkpoints.
    {
        auto document = open_golden("linked_parts.mscx");
        REQUIRE(document);
        auto &master = master_of(**document);
        REQUIRE(!master.excerpts().empty());
        auto &excerpt = *master.excerpts().front()->excerpt_score();
        const auto excerpt_id = engrave::from_engine(excerpt.eid());
        const auto note_id = find_id(**document, "Note");
        master.set_mscore_version("4.6.3");
        master.set_mscore_revision(170);
        excerpt.set_mscore_version("4.7.0");
        excerpt.set_mscore_revision(195);
        master.restore_source_revisions(9, 4);
        engrave::score::TempoTimeline timeline;
        timeline.rebuild(engrave::score::TempoValues::of(loia::Pair{0, 3.0}), {});
        timeline.set_tempo_multiplier(engrave::score::BeatsPerSecond(1.5));
        master.set_tempo_timeline_override(loia::move(timeline));
        REQUIRE((*document)->checkpoint("before"));

        const auto before = native_source(**document);
        const auto revision = (*document)->revision();
        const auto original_color = property(**document, note_id, "color");
        const auto res =
            (*document)->edit(batch_of(SetProperty{note_id, "color", Color{255, 0, 0}}, engrave::SetPitch{engrave::OpRef{0, 0}, 65}),
                              engrave::EditOptions{.expected_revision = revision});
        expect_rejected(res, 0u, 1u, ErrorCode::INVALID_ARGUMENT);
        CHECK((res->ops.empty() && res->created.empty() && res->removed.empty() && res->replaced.empty()));
        CHECK(res->revision == revision);
        CHECK((*document)->revision() == revision);
        CHECK(property(**document, note_id, "color") == original_color);
        CHECK(native_source(**document) == before);
        const auto &restored = master_of(**document);
        CHECK(restored.source_revision() == 9u);
        CHECK(restored.saved_revision() == 4u);
        CHECK(restored.mscore_version() == "4.6.3");
        CHECK(restored.excerpts().front()->excerpt_score()->mscore_version() == "4.7.0");
        CHECK(engrave::from_engine(restored.excerpts().front()->excerpt_score()->eid()) == excerpt_id);
        CHECK_NEAR(restored.tempo_timeline().utick2utime(1920), 8.0 / 9.0, 1e-9);
        REQUIRE((*document)->edit(batch_of(SetProperty{note_id, "color", Color{0, 0, 255}}), engrave::EditOptions{}));
        REQUIRE((*document)->restore_checkpoint("before"));
        CHECK(native_source(**document) == before);
    }

    // 2. Cancellation before capture/mutation (both empty and non-empty).
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        const auto revision = (*document)->revision();
        const auto measures = (*document)->outline()->measures.size();
        for (const auto mode : {engrave::EditMode::Atomic, engrave::EditMode::Prefix}) {
            const auto res = (*document)->edit({}, engrave::EditOptions{.mode = mode, .cancelled = [] { return true; }});
            REQUIRE(!res);
            CHECK(res.error().code == ErrorCode::CANCELLED);
            CHECK((*document)->revision() == revision);
        }
        int polls = 0;
        const Batch batch = batch_of(engrave::InsertMeasures{(*document)->outline()->measures.front().id, 1});
        const auto rejected = (*document)->edit(batch, engrave::EditOptions{.cancelled = [&] {
                                                    ++polls;
                                                    return true;
                                                }});
        REQUIRE(!rejected);
        CHECK(rejected.error().code == ErrorCode::CANCELLED);
        CHECK(!rejected.error().poisoned);
        CHECK(polls == 1);
        CHECK((*document)->outline()->measures.size() == measures);
    }

    // 3. Commit-phase rejection (exhausted source_revision) rolls back without poisoning.
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        constexpr auto exhausted = loia::max_value<loia::u64>();
        master_of(**document).restore_source_revisions(exhausted, 10);
        const auto before = native_source(**document);
        const auto revision = (*document)->revision();
        const auto result =
            (*document)->edit(batch_of(SetProperty{find_id(**document, "Note"), "color", Color{255, 0, 0}}), engrave::EditOptions{});
        REQUIRE(!result);
        CHECK(result.error().code == ErrorCode::EDIT_REJECTED);
        CHECK(!result.error().op_index);
        CHECK(!result.error().poisoned);
        CHECK(result.error().applied_ops.empty());
        CHECK((*document)->revision() == revision);
        CHECK(master_of(**document).source_revision() == exhausted);
        CHECK(master_of(**document).saved_revision() == 10u);
        CHECK(native_source(**document) == before);
    }
}

// --- Edit semantics ---------------------------------------------------------

TEST("Edit/RepeatedKeySignatureKeepsRevisionAndSource") {
    auto document = open_golden(chordline_fixture);
    REQUIRE(document);
    const auto first = (*document)->outline()->measures.front().id;
    REQUIRE((*document)->edit(batch_of(engrave::SetKeySig{first, 2, loia::nullopt})));
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    REQUIRE((*document)->edit(batch_of(engrave::SetKeySig{first, 2, loia::nullopt})));
    CHECK((*document)->revision() == revision);
    CHECK(native_source(**document) == before);
}

TEST("Edit/TupletAcrossNewBarRejectsAndCommitsPrefix") {
    auto document = open_golden("hairpins_and_repeats.mscx");
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure()->next_measure();
    REQUIRE(measure != nullptr);
    const auto tick = measure->tick();
    auto *chord = master.find_cr(tick, 0);
    REQUIRE(chord != nullptr);
    REQUIRE((*document)->edit(batch_of(engrave::AddTuplet{engrave::from_engine(chord->eid()), engrave::from_engine(chord->eid()), 3, 2})));
    chord = master.find_cr(tick, 0);
    auto *start = master.find_cr(master.first_measure()->tick(), 0);
    REQUIRE((start && chord));
    REQUIRE(
        (*document)->edit(batch_of(engrave::AddSpanner{"Slur", engrave::from_engine(start->eid()), engrave::from_engine(chord->eid()), {}},
                                   engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(**document, "Part")})})));
    const auto measure_id = engrave::from_engine(measure->eid());
    const auto note = find_id(**document, "Note");
    REQUIRE((*document)->checkpoint("prefix"));
    REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
    const auto prefix = native_source(**document);
    REQUIRE((*document)->restore_checkpoint("prefix"));
    const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::SetTimeSig{measure_id, {3, 16}},
                                                   SetProperty{note, "color", Color{0, 0, 255}}),
                                          engrave::EditOptions{.mode = engrave::EditMode::Prefix});
    expect_rejected(result, 1u, 1u, ErrorCode::EDIT_REJECTED);
    CHECK(native_source(**document) == prefix);
    CHECK((*document)->page_count());
    REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", Color{0, 255, 0}})));
}

TEST("Edit/RemovingTimeSigRejectsTupletAcrossRestoredBarBoundary") {
    for (bool at_end : {false, true}) {
        auto document = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(document);
        auto &master = master_of(**document);
        REQUIRE((*document)->edit(batch_of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 16}})));
        auto *measure = master.first_measure()->next_measure()->next_measure();
        REQUIRE(measure != nullptr);
        REQUIRE((*document)->edit(batch_of(engrave::SetTimeSig{engrave::from_engine(measure->eid()), {4, 4}})));
        measure = master.first_measure()->next_measure()->next_measure();
        const engrave::SegmentAddress at{
            engrave::from_engine(measure->eid()), 0, 0, {measure->tick().numerator(), measure->tick().denominator()}, "ChordRest"};
        REQUIRE((*document)->edit(batch_of(engrave::EnterNotes{at, {1, 2}, pitches_of(60)})));
        auto *chord = master.find_cr(measure->tick(), 0);
        REQUIRE(chord != nullptr);
        const auto cid = engrave::from_engine(chord->eid());
        REQUIRE((*document)->edit(batch_of(engrave::AddTuplet{cid, cid, 3, 2})));
        auto *signature = measure->first(engrave::score::SegmentType::TIME_SIG)->element(0);
        if (at_end) {
            master.mutation_session()->begin();
            auto *previous = measure->prev_measure();
            engrave::score::mutate_reparent_segment(engrave::score::to_time_sig(signature)->segment(), previous, previous->ticks());
            master.mutation_session()->end();
        }
        const auto signature_id = engrave::from_engine(signature->eid());
        const auto note = find_id(**document, "Note");
        REQUIRE((*document)->checkpoint("prefix"));
        REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
        const auto prefix = native_source(**document);
        REQUIRE((*document)->restore_checkpoint("prefix"));
        const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::Remove{signature_id}),
                                              engrave::EditOptions{.mode = engrave::EditMode::Prefix});
        expect_rejected(result, 1u, 1u, ErrorCode::EDIT_REJECTED);
        CHECK(native_source(**document) == prefix);
        REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", Color{0, 255, 0}})));
    }
}

TEST("Edit/SpannerPublicationAcrossNestedScopes") {
    auto document = make_doc();
    REQUIRE(document);
    auto &master = master_of(**document);
    engrave::score::OwnedPtr<engrave::score::Slur> slur(engrave::score::Factory::create_slur(master.dummy()));
    auto &map = master.spanner_map();
    const auto &view = map;
    slur->set_tick({0, 1});
    slur->set_ticks({1, 4});
    {
        engrave::score::SpannerMapBatchScope outer(map);
        map.add_spanner(slur.get());
        {
            engrave::score::SpannerMapBatchScope inner(map);
            slur->set_tick({1, 4});
            slur->set_ticks({1, 2});
        }
        map.publish_index();
        CHECK(view.find_overlapping(0, 0).empty());
        int matches = 0;
        view.for_each_overlapping(480, 480, [&](const auto &iv) { matches += iv.value == slur.get(); });
        CHECK(matches == 1);
        REQUIRE(map.remove_spanner(slur.get()));
    }
    CHECK(view.find_contained(0, 2000).empty());
}

TEST("Edit/SpannerMembershipUsesRegisteredTicksAcrossMovesAndDuplicateEntries") {
    auto document = make_doc();
    REQUIRE(document);
    auto &master = master_of(**document);
    engrave::score::OwnedPtr<engrave::score::Slur> slur(engrave::score::Factory::create_slur(master.dummy()));
    auto &map = master.spanner_map();
    const engrave::score::SpannerId id{slur->dom_id()};
    CHECK(!map.contains(id));
    slur->set_tick({1, 4});
    slur->set_ticks({1, 4});
    map.add_spanner(slur.get());
    const auto &view = map;
    const int start = slur->tick().ticks();
    const auto &first = view.find_overlapping(start, start);
    REQUIRE(first.size() == 1u);
    CHECK(view.find_contained(0, start - 1).empty());
    REQUIRE(first.size() == 1u);
    CHECK(first.front().value == slur.get());
    slur->set_ticks({1, 2});
    CHECK(view.find_overlapping(3 * start, 3 * start, true).size() == 1u);
    CHECK(engrave::id_class(*slur) == engrave::IdClass::PERSISTED);
    slur->set_tick({0, 1});
    CHECK(view.find_overlapping(3 * start, 3 * start).empty());
    CHECK(view.find_overlapping(0, 0).size() == 1u);
    map.add_spanner(slur.get());
    CHECK(map.registered_tick(id) == 0);
    slur->set_tick({2, 4});
    REQUIRE(map.remove_spanner(slur.get()));
    CHECK(map.registered_tick(id) == engrave::score::Fraction(1, 4).ticks());
    REQUIRE(map.remove_spanner(slur.get()));
    CHECK(!map.contains(id));
    CHECK(view.find_overlapping(0, 4 * start).empty());
    CHECK(engrave::id_class(*slur) == engrave::IdClass::SESSION);
}

TEST("Edit/SpannerCommitDiffMatchesFullIdTraversal") {
    auto document = open_golden("hairpins_and_repeats.mscx");
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *first = master.first_measure();
    auto *last = first->next_measure();
    REQUIRE(last);
    auto *start = master.find_cr(first->tick(), 0);
    auto *end = master.find_cr(last->tick(), 0);
    REQUIRE((start && end));
    const auto before = engrave::live_ids(master);
    const auto edit =
        (*document)->edit(batch_of(engrave::AddSpanner{"Slur", engrave::from_engine(start->eid()), engrave::from_engine(end->eid()), {}},
                                   engrave::AddStaff{engrave::from_engine(master.parts().front()->eid())}));
    REQUIRE((edit && !edit->rejection));
    REQUIRE(edit->ops[0].created.front());
    const auto slur = engrave::resolve(master, *edit->ops[0].created.front());
    REQUIRE(slur);
    CHECK(engrave::id_class(*slur->object) == engrave::IdClass::PERSISTED);
    CHECK(master.spanner_map().contains(engrave::score::SpannerId{slur->object->dom_id()}));
    const auto native = native_source(**document);
    engrave::assign_missing_ids(master); // Independent bootstrap walk outside a batch.
    CHECK(native_source(**document) == native);
    const auto expected = engrave::diff_ids(before.as_span(), engrave::live_ids(master).as_span());
    CHECK(edit->created == expected.created);
    CHECK(edit->removed == expected.removed);
    CHECK(edit->replaced == expected.replaced);
}

TEST("Edit/NonrepresentableRewritePoisonsAndCheckpointRestoresExactBytes") {
    auto document = open_golden("hairpins_and_repeats.mscx");
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure()->next_measure();
    const auto measure_id = engrave::from_engine(measure->eid());
    auto *start = master.find_cr(master.first_measure()->tick(), 0);
    auto *end = master.find_cr(measure->tick(), 0);
    REQUIRE((start && end));
    const auto added =
        (*document)->edit(batch_of(engrave::AddSpanner{"Slur", engrave::from_engine(start->eid()), engrave::from_engine(end->eid()), {}}));
    REQUIRE(added);
    const auto slur_id = added->ops.front().created.front();
    REQUIRE(slur_id);
    const auto note = find_id(**document, "Note");
    const auto before = native_source(**document);
    REQUIRE((*document)->checkpoint("before"));
    const auto failed = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::SetTimeSig{measure_id, {1, 5}}),
                                          engrave::EditOptions{.mode = engrave::EditMode::Prefix});
    REQUIRE(!failed);
    CHECK(failed.error().poisoned);
    CHECK(failed.error().op_index == 1u);
    CHECK(failed.error().applied_ops == (loia::Vec<loia::usize>::of(loia::usize{0})));
    CHECK((*document)->edit({}).error().code == ErrorCode::POISONED);
    CHECK((*document)->export_score({.format = engrave::Format::MSCZ}).error().code == ErrorCode::POISONED);
    const auto surviving = engrave::resolve(master, *slur_id);
    REQUIRE(surviving);
    CHECK(engrave::score::to_spanner(surviving->object)->end_element() == nullptr);
    CHECK((*document)->query({.types = loia::Vec<loia::String>::of("Slur")}));
    CHECK((*document)->page_count());
    REQUIRE((*document)->restore_checkpoint("before"));
    CHECK(native_source(**document) == before);
    REQUIRE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
}

TEST("Edit/StaticPreflightAndRevisionSemantics") {
    auto document = open_golden(chordline_fixture);
    REQUIRE(document);
    const auto note = find_id(**document, "Note");
    const auto before = native_source(**document);
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    const auto first = outline->measures.front().id;
    const auto last = outline->measures.back().id;
    const SetProperty red{note, "color", Color{255, 0, 0}};

    // No-op edits keep revision; stale expected_revision conflicts.
    CHECK((*document)->edit({})->revision == 1u);
    CHECK((*document)->edit(batch_of(SetProperty{note, "color", property(**document, note, "color")}))->revision == 1u);
    const auto conflict = (*document)->edit(batch_of(red), 7);
    REQUIRE(!conflict);
    CHECK(conflict.error().code == ErrorCode::REVISION_CONFLICT);
    CHECK((*document)->revision() == 1u);

    // Preflight errors fail before earlier writes and never poison.
    struct Bad {
        engrave::Op op;
        ErrorCode code;
    };

    const Bad bad[] = {
        {engrave::InsertMeasures{note, 1}, ErrorCode::INVALID_ARGUMENT},
        {engrave::RemoveMeasures{note, first}, ErrorCode::INVALID_ARGUMENT},
        {engrave::RemoveMeasures{first, note}, ErrorCode::INVALID_ARGUMENT},
        {engrave::RemoveMeasures{last, first}, ErrorCode::INVALID_ARGUMENT},
        {engrave::EnterNotes{engrave::SegmentAddress{note, 0, 0, {0, 1}, "ChordRest"}, {1, 4}, pitches_of(60)},
         ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "noSuchProperty", 1.0}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "color", loia::i64{3}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "pitch", loia::i64{60}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "beamMode", engrave::Enum{"auto"}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "fret", loia::i64{4294967297LL}}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{loia::nullopt, "measureNumberInterval", loia::i64{4294967297LL}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{ElementId{1, 2}, "color", Color{}}, ErrorCode::NOT_FOUND},
        {SetProperty{engrave::OpRef{1, 0}, "color", Color{}}, ErrorCode::INVALID_ARGUMENT},
        {ResetProperty{note, "noSuchProperty"}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{loia::nullopt, "noSuchStyle", 1.0}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{loia::nullopt, "staffDistance", true}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{engrave::ScoreSel{ElementId{1, 2}}, "staffDistance", 9.0}, ErrorCode::NOT_FOUND},
    };
    for (const Bad &entry : bad) {
        const auto result = (*document)->edit(batch_of(red, entry.op));
        REQUIRE(!result);
        CHECK(result.error().code == entry.code, "{}", result.error().message.c_str());
        CHECK(result.error().op_index == 1u);
        CHECK((*document)->revision() == 1u);
        CHECK(native_source(**document) == before);
        CHECK(!result.error().poisoned);
        CHECK(result.error().applied_ops.empty());
    }

    // Later excerpt target is validated before any excerpt is created.
    const auto part = find_id(**document, "Part");
    const auto bad_ex =
        (*document)->edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part}, engrave::Ref{note})}));
    expect_rejected(bad_ex, 0u, 0u, ErrorCode::INVALID_ARGUMENT);
    CHECK(native_source(**document) == before);

    // Committed edit advances revision.
    const auto committed = (*document)->edit(batch_of(red), 1);
    REQUIRE(committed);
    CHECK(committed->revision == 2u);
    CHECK((*document)->revision() == 2u);
    REQUIRE(committed->ops.size() == 1u);
    CHECK((committed->ops[0].created.empty() && committed->created.empty() && committed->removed.empty() && committed->replaced.empty()));
}

TEST("Edit/SegmentAddressesResolveAfterEarlierNoteEntry") {
    auto made = make_doc();
    REQUIRE(made);
    auto &document = **made;
    auto &master = master_of(document);
    const auto measure = engrave::from_engine(master.first_measure()->eid());
    const engrave::SegmentAddress beat_one{measure, 0, 0, {0, 1}, "ChordRest"};
    const engrave::SegmentAddress beat_two{measure, 0, 0, {1, 4}, "ChordRest"};
    const auto missing = document.get(engrave::Address{beat_two});
    REQUIRE(!missing);
    CHECK(missing.error().code == ErrorCode::STALE_HANDLE);

    const auto batch =
        document.edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::EnterNotes{beat_two, {1, 4}, pitches_of(62)},
                               engrave::AddText{beat_two, "Staff", "second beat"}));
    REQUIRE((batch && !batch->rejection));
    REQUIRE(batch->applied == 3u);
    for (const auto &[tick, pitch] : {loia::Pair{engrave::score::Fraction{0, 1}, 60}, {{1, 4}, 62}}) {
        const auto *entered = master.find_cr(tick, 0);
        REQUIRE((entered && entered->is_chord()));
        CHECK(engrave::score::to_chord(entered)->notes().front()->pitch() == pitch);
        CHECK(entered->ticks() == (engrave::score::Fraction{1, 4}));
    }
    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord"), .measure_count = 1});
    REQUIRE((chords && chords->elements.size() == 2u));
    CHECK(chords->elements.front().tick.num == 0);
    CHECK(chords->elements.back().tick.num == 1);
    CHECK(chords->elements.back().tick.den == 4);
    CHECK(chords->elements.back().duration.num == 1);
    CHECK(chords->elements.back().duration.den == 4);
}

TEST("Edit/RelativeNoteBatchPublishesFinalIdsAndNormalizesLikeSingleEntries") {
    auto batched = make_doc();
    auto sequential = make_doc();
    REQUIRE((batched && sequential));
    const loia::Array pitches{66, 65, 67, 69};
    Batch batch;
    for (int beat = 0; beat < 4; ++beat) {
        engrave::EnterNotes entry{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {beat, 4}}, {1, 4}, pitches_of(pitches[beat])};
        batch.ops.push_back(entry);
        const auto result = (*sequential)->edit(batch_of(entry));
        REQUIRE((result && !result->rejection));
    }
    const auto old_rest = find_id(**batched, "Rest");
    const auto result = (*batched)->edit(batch);
    REQUIRE((result && !result->rejection));
    REQUIRE(result->applied == pitches.size());
    CHECK(loia::contains(result->replaced.as_span(), old_rest));
    CHECK((*batched)->get(old_rest).error().code == ErrorCode::NOT_FOUND);

    auto &master = master_of(**batched);
    for (int beat = 0; beat < 4; ++beat) {
        auto *rhythm = master.find_cr(engrave::score::Fraction(beat, 4), 0);
        REQUIRE((rhythm && rhythm->is_chord()));
        CHECK(rhythm->ticks() == (engrave::score::Fraction{1, 4}));
        const auto *note = engrave::score::to_chord(rhythm)->notes().front();
        CHECK(note->pitch() == pitches[beat]);
        const auto &made = result->ops[beat].created;
        REQUIRE(made.size() == 2u);
        CHECK(made[0] == engrave::from_engine(rhythm->eid()));
        CHECK(made[1] == engrave::from_engine(note->eid()));
        CHECK((*batched)->get(*made[1]));
    }
    CHECK(*(*batched)->page_count() == *(*sequential)->page_count());
    const engrave::ExportOptions xml{.format = engrave::Format::MUSIC_XML};
    CHECK(*(*batched)->export_score(xml) == *(*sequential)->export_score(xml));
}

TEST("Edit/DeferredNoteEntryMatchesSequentialIdDiffPrefixRejectionAndOverflowGuards") {
    // 1. Sequential vs batched ID diff identity.
    {
        auto seed = make_doc();
        REQUIRE(seed);
        REQUIRE((*seed)->edit(batch_of(engrave::InsertMeasures{(*seed)->outline()->measures.front().id, 3})));
        const auto input = (*seed)->export_score({.format = engrave::Format::MSCX});
        REQUIRE(input);

        struct DeterministicIds {
            bool previous = loia::exchange(engrave::score::MScore::deterministic_ids, true);

            ~DeterministicIds() { engrave::score::MScore::deterministic_ids = previous; }
        } deterministic;

        auto batched = g_engine->open(input->as_span());
        auto sequential = g_engine->open(input->as_span());
        REQUIRE((batched && sequential));
        Batch batch;
        engrave::EditResult expected;
        for (int m = 0; m < 3; ++m) {
            const engrave::EnterNotes entry{engrave::RelativePosition{engrave::MeasureIndex{m}, 0, 0, {0, 1}}, {1, 1}, pitches_of(60 + m)};
            batch.ops.push_back(entry);
            const auto single = (*sequential)->edit(batch_of(entry));
            REQUIRE((single && !single->rejection));
            expected.ops.push_back(single->ops.front());
            expected.created.append_range(single->created.as_span());
            expected.removed.append_range(single->removed.as_span());
            expected.replaced.append_range(single->replaced.as_span());
        }
        loia::sort(expected.created.begin(), expected.created.end());
        loia::sort(expected.removed.begin(), expected.removed.end());
        loia::sort(expected.replaced.begin(), expected.replaced.end());
        const auto actual = (*batched)->edit(batch);
        REQUIRE((actual && !actual->rejection));
        CHECK(actual->created == expected.created);
        CHECK(actual->removed == expected.removed);
        CHECK(actual->replaced == expected.replaced);
        REQUIRE(actual->ops.size() == expected.ops.size());
        for (loia::usize i = 0; i < actual->ops.size(); ++i) CHECK(actual->ops[i].created == expected.ops[i].created);
    }

    // 2. Prefix publication after mid-batch rejection.
    {
        auto made = make_doc();
        REQUIRE(made);
        auto &document = **made;
        auto &master = master_of(document);
        REQUIRE(document.edit(batch_of(engrave::InsertMeasures{document.outline()->measures.front().id, 3})));
        const auto *second = master.first_measure()->next_measure();
        auto *rest = engrave::score::to_rest(master.find_cr(second->tick(), 0));
        REQUIRE((rest && rest->is_full_measure_rest()));
        rest->add(engrave::score::Factory::create_dead_slapped(rest));
        const auto entry = [](int m, int p) {
            return engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{m}, 0, 0, {0, 1}}, {1, 4}, pitches_of(p)};
        };
        const auto rev = document.revision();
        const auto partial =
            document.edit(batch_of(entry(0, 66), entry(1, 62), entry(2, 64)), engrave::EditOptions{.mode = engrave::EditMode::Prefix});
        REQUIRE((partial && partial->rejection));
        CHECK(partial->rejection->op_index == 1u);
        CHECK(!partial->rejection->error.poisoned);
        CHECK(partial->applied == 1u);
        CHECK(document.revision() == rev + 1);
        CHECK(!master.normalize_state.dirty());
        CHECK(master.normalize_state.includes_hidden_staves);
        const auto id = *partial->ops.front().created.back();
        CHECK(property(document, id, "pitch") == (engrave::Value{loia::i64{66}}));
        const auto third_tick = second->next_measure()->tick();
        REQUIRE(master.find_cr(third_tick, 0)->is_rest());
        REQUIRE(document.edit(batch_of(entry(2, 64))));
        CHECK(master.find_cr(third_tick, 0)->is_chord());
    }

    // 3. Unrepresentable/huge denominator overflow guards in can_defer_note_entry.
    {
        auto made = make_doc();
        REQUIRE(made);
        auto &document = **made;
        auto &master = master_of(document);
        REQUIRE(document.edit(batch_of(engrave::InsertMeasures{document.outline()->measures.front().id, 4})));
        const engrave::EnterNotes disjoint_ok{engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}}, {1, 4}, pitches_of(64)};
        CHECK(!engrave::api::can_defer_note_entry(
            master,
            batch_of(
                engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 2147483647}}, {1, 4}, pitches_of(60)},
                disjoint_ok)));
        const Batch overflow_start = batch_of(
            engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{4}, 0, 0, {1, 1600000000}}, {1, 4}, pitches_of(60)},
            disjoint_ok);
        CHECK(!engrave::api::can_defer_note_entry(master, overflow_start));
        expect_rejected(document.edit(overflow_start, engrave::EditOptions{.mode = engrave::EditMode::Prefix}), 0u, 0u,
                        ErrorCode::EDIT_REJECTED);
        CHECK(!engrave::api::can_defer_note_entry(
            master, batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{2}, 0, 0, {100000001, 1000000000}},
                                                 {1, 4},
                                                 pitches_of(60)},
                             disjoint_ok)));
        CHECK(engrave::api::can_defer_note_entry(
            master,
            batch_of(
                engrave::EnterNotes{
                    engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {500000001, 999999996}}, {1, 4}, pitches_of(62)},
                engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 1000000000}}, {1, 4}, pitches_of(60)})));
    }
}

TEST("Edit/NonemptyPrefixEditPollsCancellationBeforeMutating") {
    auto made = make_doc();
    REQUIRE(made);
    auto &document = **made;
    const auto revision = document.revision();
    int polls = 0;
    const auto result = document.edit(
        batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}}, {1, 4}, pitches_of(60)}),
        {.mode = engrave::EditMode::Prefix, .cancelled = [&] {
             ++polls;
             return true;
         }});
    REQUIRE(!result);
    CHECK(result.error().code == ErrorCode::CANCELLED);
    CHECK(polls == 1);
    CHECK(document.revision() == revision);
    CHECK(master_of(document).find_cr({0, 1}, 0)->is_rest());
}

TEST("Edit/RestSplittingInVoicesMultiStaffPickupAndUnreducedFractions") {
    using engrave::score::Fraction;
    // 1. Opens measure rest at beat 2 in voice 0 and voice 1.
    for (int voice : {0, 1}) {
        auto made = make_doc();
        REQUIRE(made);
        auto &master = master_of(**made);
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, voice, {1, 4}, "ChordRest"};
        const auto res = (*made)->edit(batch_of(engrave::EnterNotes{at, {1, 4}, pitches_of(64)}));
        REQUIRE((res && !res->rejection));
        CHECK(master.find_cr({0, 1}, voice)->actual_ticks() == (Fraction{1, 4}));
        CHECK(engrave::score::to_chord(master.find_cr({1, 4}, voice))->notes().front()->pitch() == 64);
        CHECK(master.find_cr({1, 2}, voice)->actual_ticks() == (Fraction{1, 2}));
        if (voice == 1) CHECK(master.find_cr({0, 1}, 0)->is_full_measure_rest());
    }

    // 2. Splits ordinary rest when another staff already owns the entry segment.
    {
        auto made = make_doc("Piano");
        REQUIRE(made);
        auto &master = master_of(**made);
        const auto m0 = engrave::from_engine(master.first_measure()->eid());
        REQUIRE(
            (*made)->edit(batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {1, 4}, "ChordRest"}, {1, 4}, pitches_of(64)},
                                   engrave::EnterNotes{engrave::SegmentAddress{m0, 1, 0, {1, 8}, "ChordRest"}, {1, 8}, pitches_of(48)})));
        const auto *lower = master.find_cr({1, 8}, engrave::score::voices);
        REQUIRE(
            (*made)->edit(batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {1, 8}, "ChordRest"}, {1, 16}, pitches_of(60)})));
        CHECK(master.find_cr({0, 1}, 0)->end_tick() == (Fraction{1, 8}));
        CHECK(master.find_cr({1, 8}, 0)->end_tick() == (Fraction{3, 16}));
        CHECK(master.find_cr({3, 16}, 0)->end_tick() == (Fraction{1, 4}));
        CHECK(master.find_cr({1, 8}, engrave::score::voices) == lower);
    }

    // 3. Splits ordinary rest inside an empty pickup bar.
    {
        const loia::StrView src = R"(<museScore version="5.00"><Score>
          <Part><Staff id="1"/><trackName>Piano</trackName><Instrument id="piano"/></Part>
          <Staff id="1"><Measure len="1/4"><voice>
            <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>quarter</durationType></Rest>
          </voice></Measure></Staff></Score></museScore>)";
        auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(src.data(), src.size())), {.format = engrave::Format::MSCX});
        REQUIRE(opened);
        auto &master = master_of(**opened);
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {1, 8}, "ChordRest"};
        const auto res = (*opened)->edit(batch_of(engrave::EnterNotes{at, {1, 16}, pitches_of(60)}));
        REQUIRE((res && !res->rejection));
        CHECK(master.find_cr({0, 1}, 0)->end_tick() == (Fraction{1, 8}));
        CHECK(master.find_cr({1, 8}, 0)->end_tick() == (Fraction{3, 16}));
        CHECK(master.find_cr({3, 16}, 0)->end_tick() == (Fraction{1, 4}));
    }

    // 4. Reduces unreduced tick & duration before splitting rests.
    {
        auto made = make_doc();
        REQUIRE(made);
        auto &master = master_of(**made);
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {500000000, 2000000000}, "ChordRest"};
        const auto res = (*made)->edit(batch_of(engrave::EnterNotes{at, {500000000, 2000000000}, pitches_of(60)}));
        REQUIRE((res && !res->rejection));
        const auto *note = master.find_cr({1, 4}, 0);
        REQUIRE((note && note->is_chord()));
        CHECK(note->actual_ticks() == (Fraction{1, 4}));
        CHECK(engrave::score::to_chord(note)->notes().front()->pitch() == 60);
    }
}

TEST("Edit/InstrumentCatalogMatchesAddedParts") {
    const auto catalog = g_engine->instruments();
    loia::HashSet<loia::String> ids;
    for (const auto &entry : catalog) CHECK(ids.insert(entry.id).second, "{}", entry.id.c_str());
    auto made = make_doc();
    REQUIRE(made);
    auto &master = master_of(**made);

    struct Expected {
        loia::StrView id;
        int staves, diatonic, chromatic;
        bool drums;
    };

    for (const Expected exp : {Expected{"piano", 2, 0, 0, false},
                               {"bb-clarinet", 1, -1, -2, false},
                               {"horn", 1, -4, -7, false},
                               {"drumset", 1, 0, 0, true},
                               {"percussion-synthesizer", 1, 0, 0, true}}) {
        INFO("{}", exp.id);
        const auto entry =
            loia::find_if(catalog.begin(), catalog.end(), [&exp](const engrave::InstrumentInfo &info) { return info.id == exp.id; });
        REQUIRE(entry != catalog.end());
        CHECK(entry->staff_count == exp.staves);
        CHECK(entry->transpose.diatonic == exp.diatonic);
        CHECK(entry->transpose.chromatic == exp.chromatic);
        CHECK(entry->uses_drumset == exp.drums);
        CHECK(!entry->group_id.empty());
        const auto added = (*made)->edit(batch_of(engrave::AddPart{entry->id}));
        REQUIRE((added && added->applied == 1u));
        const auto &part = *master.parts().back();
        CHECK(part.nstaves() == exp.staves);
        const auto &inst = *part.instrument();
        CHECK(inst.id() == exp.id);
        CHECK(inst.transpose().diatonic == exp.diatonic);
        CHECK(inst.transpose().chromatic == exp.chromatic);
        if (!exp.drums) {
            CHECK((entry->drums.empty() && inst.drumset() == nullptr));
            continue;
        }
        const auto *kit = inst.drumset();
        REQUIRE(kit != nullptr);
        const auto bass =
            loia::find_if(entry->drums.begin(), entry->drums.end(), [](const engrave::DrumInfo &drum) { return drum.key == 35; });
        REQUIRE(bass != entry->drums.end());
        CHECK(bass->name == (exp.id == "drumset" ? "Bass Drum 2" : "Acoustic Bass Drum"));
        loia::usize count = 0;
        for (int key = 0; key < engrave::score::drum_instruments; ++key) {
            if (!kit->is_valid(key)) continue;
            REQUIRE(count < entry->drums.size());
            const auto &drum = entry->drums[count++];
            CHECK(drum.key == key);
            CHECK(drum.line == kit->line(key));
            CHECK(drum.default_voice == kit->voice(key));
            CHECK(drum.name == kit->name(key));
        }
        CHECK(entry->drums.size() == count);
    }
}

TEST("Edit/PrefixRejectionAndTupletActualDurationEdgeCases") {
    // 1. Note entry rejects a staff removed earlier in the same batch.
    {
        auto made = make_doc();
        REQUIRE(made);
        auto &master = master_of(**made);
        REQUIRE((*made)->edit(batch_of(engrave::AddStaff{engrave::from_engine(master.parts().front()->eid())})));
        const auto staff = engrave::from_engine(master.staff(1)->eid());
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 1, 0, {0, 1}, "ChordRest"};
        expect_rejected((*made)->edit(batch_of(engrave::RemoveStaff{staff}, engrave::EnterNotes{at, {1, 4}, pitches_of(60)}),
                                      engrave::EditOptions{.mode = engrave::EditMode::Prefix}),
                        1u, 1u, ErrorCode::INVALID_ARGUMENT);
        CHECK(master.nstaves() == 1u);
        CHECK(!engrave::resolve(master, staff));
    }

    // 2. Unnotatable duration leaves earlier colored measure rest intact.
    {
        auto made = make_doc();
        REQUIRE(made);
        auto &master = master_of(**made);
        const auto rest = engrave::from_engine(master.find_cr({0, 1}, 0)->eid());
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {0, 1}, "ChordRest"};
        expect_rejected(
            (*made)->edit(batch_of(SetProperty{rest, "color", Color{255, 0, 0}}, engrave::EnterNotes{at, {1, 3}, pitches_of(60, 64)}),
                          engrave::EditOptions{.mode = engrave::EditMode::Prefix}),
            1u, 1u, ErrorCode::INVALID_ARGUMENT);
        CHECK(master.first_measure()->is_full_measure_rest());
        CHECK(property(**made, rest, "color") == (engrave::Value{Color{255, 0, 0}}));
    }

    // 3. Multinote entry uses the tuplet's actual duration at the barline.
    {
        auto made = make_doc();
        REQUIRE(made);
        auto &master = master_of(**made);
        const auto m0 = engrave::from_engine(master.first_measure()->eid());
        REQUIRE(
            (*made)->edit(batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {0, 1}, "ChordRest"}, {3, 4}, pitches_of(60)})));
        const auto rest = engrave::from_engine(master.find_cr({3, 4}, 0)->eid());
        REQUIRE((*made)->edit(batch_of(engrave::AddTuplet{rest, rest, 3, 2})));
        const auto res = (*made)->edit(
            batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {5, 6}, "ChordRest"}, {1, 4}, pitches_of(60, 64)}));
        REQUIRE((res && !res->rejection));
        const auto *entered = master.find_cr({5, 6}, 0);
        REQUIRE((entered && entered->is_chord()));
        CHECK(entered->ticks() == (engrave::score::Fraction{1, 4}));
        CHECK(entered->actual_ticks() == (engrave::score::Fraction{1, 6}));
        loia::Vec<int> pitches;
        for (const auto *n : engrave::score::to_chord(entered)->notes()) {
            pitches.push_back(n->pitch());
            CHECK(n->tie_for() == nullptr);
        }
        CHECK(pitches == (loia::Vec<int>::of(60, 64)));
    }

    // 4. Stale-handle rejection commits only the completed prefix and reports created ids.
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        const auto note = find_id(**document, "Note");
        const auto measures = (*document)->outline()->measures.size();
        const auto res = (*document)->edit(batch_of(engrave::InsertMeasures{loia::nullopt, 1}, engrave::Remove{note}, engrave::Remove{note},
                                                    engrave::InsertMeasures{loia::nullopt, 2}),
                                           engrave::EditOptions{.mode = engrave::EditMode::Prefix});
        expect_rejected(res, 2u, 2u, ErrorCode::STALE_HANDLE);
        CHECK((*document)->revision() == 2u);
        CHECK((*document)->outline()->measures.size() == measures + 1);
        CHECK(!engrave::resolve(master_of(**document), note));
        const auto inserted = engrave::from_engine(master_of(**document).last_measure()->eid());
        CHECK(*res->ops[0].created[0] == inserted);
        CHECK(loia::contains(res->created.as_span(), inserted));
    }
}

// --- ChordLine PATH roundtrip & linked reset --------------------------------

TEST("ChordLineEdit/PathRoundTripAndLinkedReset") {
    using engrave::score::ChordLine;
    using engrave::score::Pid;
    using engrave::score::PropertyValue;
    using engrave::base::draw::PainterPath;
    auto line_of = [](engrave::Document &doc) -> ChordLine & {
        return *engrave::score::to_chord_line(&engrave::harness::element(doc, find_id(doc, "ChordLine")));
    };
    auto run_step = [](engrave::Document &doc, engrave::api::Step step) {
        loia::Vec<engrave::api::Step> steps;
        steps.push_back(loia::move(step));
        return engrave::api::BatchGuard(doc).run(loia::move(steps));
    };

    // 1. Legacy PATH assignment survives MSCX/MSCZ reopen and resets cleanly.
    {
        auto document = open_golden(chordline_fixture);
        REQUIRE(document);
        auto &line = line_of(**document);
        PainterPath path;
        path.move_to(1.0, 2.0);
        path.cubic_to(3.0, 5.0, 7.0, 11.0, 13.0, 17.0);
        path.line_to(19.0, 23.0);
        REQUIRE(run_step(**document, [&](engrave::api::EditContext &) -> engrave::Result<void> {
            line.change_property(Pid::PATH, PropertyValue::from_value(path));
            return {};
        }));
        CHECK(!line.has_source_offsets());
        CHECK(line.modified());
        for (auto fmt : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            const auto saved = (*document)->export_score({.format = fmt, .native_version = "5.00"});
            REQUIRE(saved);
            auto reopened = g_engine->open(saved->as_span(), {.format = fmt});
            REQUIRE(reopened);
            const auto &restored = line_of(**reopened);
            CHECK(!restored.has_source_offsets());
            CHECK(restored.modified());
            const auto actual = restored.get_property(Pid::PATH).value<PainterPath>();
            REQUIRE(actual.element_count() == path.element_count());
            for (loia::usize i = 0; i < path.element_count(); ++i) {
                CHECK(actual.element_at(i).type == path.element_at(i).type);
                CHECK_NEAR(actual.element_at(i).x, path.element_at(i).x, 1e-4);
                CHECK_NEAR(actual.element_at(i).y, path.element_at(i).y, 1e-4);
            }
        }
        REQUIRE(run_step(**document, [&](engrave::api::EditContext &) -> engrave::Result<void> {
            line.reset_property_linked(Pid::PATH);
            return {};
        }));
        CHECK(!line.modified());
    }

    // 2. Public ResetProperty("path") on default path keeps excerpt link intact.
    {
        const auto source = engrave::fs::join(engrave::test::source_root(), "engrave/tests/data/chordline-offsets/offsets-500.mscx");
        auto opened = g_engine->open(source);
        REQUIRE(opened);
        auto &doc = **opened;
        auto &master_line = line_of(doc);
        REQUIRE(!master_line.has_default_path());
        REQUIRE(doc.edit(batch_of(ResetProperty{find_id(doc, "ChordLine"), "path"})));
        REQUIRE(master_line.has_default_path());
        REQUIRE(doc.edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(doc, "Part")})})));
        ChordLine *part_line = nullptr;
        for (auto *linked : master_line.link_list_for_property_propagation()) {
            if (linked->is_chord_line() && !linked->score()->is_master()) {
                part_line = engrave::score::to_chord_line(linked);
                break;
            }
        }
        REQUIRE(part_line != nullptr);
        const auto rev = doc.revision();
        REQUIRE(doc.edit(batch_of(ResetProperty{engrave::from_engine(part_line->eid()), "path"})));
        CHECK(doc.revision() == rev);
        CHECK(part_line->is_appearance_linked_to_master());
    }
}

// --- Registered harness operations ------------------------------------------

TEST("Operations/CommittedCasesKeepTheirBehaviorAndNativeInterop") {
    for (const auto &op_case : engrave::harness::registered_cases()) {
        INFO("{}", op_case.name);
        const auto path = corpus_path(op_case.fixture);
        REQUIRE(!path.empty());
        CHECK(engrave::harness::run_case(*g_engine, op_case, path) == "");
    }
}

} // namespace
