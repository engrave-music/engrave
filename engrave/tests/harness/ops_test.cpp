#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/hash_map.h>
#include <loia/limits.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/state.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/tests/core_test_env.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/automation/tempovalues.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/chordlist.h"
#include "engraving/dom/deadslapped.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/timesig.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/infrastructure/mscreader.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"
#include "global/serialization/zipwriter.h"
#include <engrave/fs.h>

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

constexpr std::string_view kFixture = "chordline_path.mscx";

loia::String corpus_path(std::string_view name) {
    const loia::StrView wanted(name.data(), name.size());
    for (const auto &path : g_corpus)
        if (engrave::fs::filename(path) == wanted) return path;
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

loia::Optional<loia::Box<engrave::Document>> make_doc(std::string_view tmpl = "Treble_Clef") {
    auto made = g_engine->create_document({.template_id = loia::String(tmpl.data(), tmpl.size())});
    EXPECT_TRUE(made) << made.error().message.c_str();
    return made ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*made)) : loia::nullopt;
}

std::string native_source(engrave::Document &document) {
    auto exported = music::export_native_score(engrave::DocumentAccess::context(document), engrave::DocumentAccess::project(document),
                                               "mscx", music::ExportOptions{.standalone_score = true, .transaction_snapshot = true});
    EXPECT_TRUE(exported) << exported.error().message.c_str();
    return exported ? engrave::harness::to_std(*exported) : std::string{};
}

void expect_rejected(const engrave::Result<engrave::EditResult> &res, std::size_t applied, std::size_t op_idx, ErrorCode code) {
    ASSERT_TRUE(res) << res.error().message.c_str();
    ASSERT_TRUE(res->rejection);
    EXPECT_EQ(res->applied, applied);
    EXPECT_EQ(res->rejection->op_index, op_idx);
    EXPECT_EQ(res->rejection->error.code, code);
    EXPECT_FALSE(res->rejection->error.poisoned);
}

// --- Named checkpoints & archive limits -------------------------------------

TEST(Checkpoint, RestoresSourceAndIdsBeforeNativeSave) {
    auto document = open_golden(kFixture);
    ASSERT_TRUE(document);
    const auto before = native_source(**document);
    std::vector<ElementId> ids;
    for (const auto &entry : engrave::live_ids(master_of(**document))) ids.push_back(entry.id);
    ASSERT_TRUE((*document)->checkpoint("before"));
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE((*document)->edit(batch_of(engrave::InsertMeasures{outline->measures.front().id, 2})));
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
    std::vector<ElementId> restored_ids;
    for (const auto &entry : engrave::live_ids(master_of(**document))) restored_ids.push_back(entry.id);
    EXPECT_EQ(restored_ids, ids);
    for (const auto *score : master_of(**document).score_list())
        EXPECT_EQ(score->layout_state.whole_count + score->layout_state.range_count, 0u);
    auto reopened = reopen_doc(**document, engrave::Format::MSCZ);
    ASSERT_TRUE(reopened);
    const auto restored_outline = (*reopened)->outline();
    ASSERT_TRUE(restored_outline);
    EXPECT_EQ(restored_outline->measures.size(), outline->measures.size());
}

TEST(Checkpoint, RestoresGoldenSourceBytesExactly) {
    for (const auto &path : g_corpus) {
        const loia::StrView name = engrave::fs::filename(path);
        SCOPED_TRACE(std::string(name.data(), name.size()));
        auto opened = g_engine->open(path);
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        const auto before = native_source(document);
        ASSERT_TRUE(document.checkpoint("source"));
        ASSERT_TRUE(document.restore_checkpoint("source"));
        const auto after = native_source(document);
        if (before != after) {
            const auto output = engrave::fs::join(".runtime/checkpoint-diffs", name);
            loia::ignore = engrave::fs::create_directories(output);
            loia::ignore =
                engrave::fs::write_file_string(engrave::fs::join(output, "before.mscx"), loia::StrView(before.data(), before.size()));
            loia::ignore =
                engrave::fs::write_file_string(engrave::fs::join(output, "after.mscx"), loia::StrView(after.data(), after.size()));
        }
        EXPECT_TRUE(before == after);
    }
}

TEST(Checkpoint, LimitAndCancellationKeepExistingCheckpoint) {
    auto document = open_golden(kFixture);
    ASSERT_TRUE(document);
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    const auto mscx_before = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(mscx_before);
    ASSERT_TRUE((*document)->checkpoint("before"));

    // Mid-serialization cancellation leaves document and original checkpoint intact.
    int polls = 0;
    const auto cancelled = (*document)->checkpoint("before", [&] { return ++polls == 64; });
    ASSERT_FALSE(cancelled);
    EXPECT_EQ(cancelled.error().code, ErrorCode::CANCELLED);
    EXPECT_FALSE(cancelled.error().poisoned);
    EXPECT_EQ(polls, 64);
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(*(*document)->export_score({.format = engrave::Format::MSCX}), *mscx_before);

    // Byte-limit refusal also keeps original checkpoint intact.
    auto &state = engrave::DocumentAccess::impl(**document);
    state.checkpoint_byte_limit = 1;
    const auto refused = (*document)->checkpoint("before");
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().code, ErrorCode::RESOURCE_LIMIT);

    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{find_id(**document, "Note"), "color", Color{255, 0, 0}})));
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
}

TEST(Checkpoint, OversizedCaptureStopsOnBudgetAndReplacesNameNearLimit) {
    // 1. Oversized metadata stops early on byte limit and succeeds once budget grows.
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        master.meta_tags()["large metadata"] = loia::String::repeated('&', 48 * 1024);
        auto &state = engrave::DocumentAccess::impl(**document);
        state.checkpoint_byte_limit = 64 * 1024;
        int limited_polls = 0;
        const auto rejected = (*document)->checkpoint("large", [&] {
            ++limited_polls;
            return false;
        });
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, ErrorCode::RESOURCE_LIMIT);
        EXPECT_FALSE(rejected.error().poisoned);
        EXPECT_TRUE(state.checkpoints.empty());
        state.checkpoint_byte_limit = 1024 * 1024;
        int full_polls = 0;
        ASSERT_TRUE((*document)->checkpoint("large", [&] {
            ++full_polls;
            return false;
        }));
        EXPECT_GT(limited_polls, 64);
        EXPECT_LT(limited_polls, full_polls);
    }

    // 2. Large tempo timeline exhausts budget before serialization (single poll).
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        auto &state = engrave::DocumentAccess::impl(**document);
        state.checkpoint_byte_limit = 64 * 1024;
        mu::engraving::TempoValues tempo;
        for (int tick = 0; tick < 4096; ++tick) tempo.emplace_back(tick, 2.0 + (tick % 2));
        mu::engraving::TempoTimeline timeline;
        timeline.rebuild(tempo, {});
        master_of(**document).set_tempo_timeline_override(std::move(timeline));
        int polls = 0;
        const auto result = (*document)->checkpoint("timeline", [&] {
            ++polls;
            return false;
        });
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, ErrorCode::RESOURCE_LIMIT);
        EXPECT_EQ(polls, 1);
        EXPECT_TRUE(state.checkpoints.empty());
    }

    // 3. Replacing an existing checkpoint name near the byte limit reuses its budget.
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        const auto &state = engrave::DocumentAccess::impl(**document);
        const auto baseline = state.capture_snapshot();
        ASSERT_TRUE(baseline);
        const std::string name(state.checkpoint_byte_limit - 3 * baseline->byte_count, 'x');
        const loia::StrView name_sv(name.data(), name.size());
        ASSERT_TRUE((*document)->checkpoint(name_sv));
        ASSERT_TRUE((*document)->checkpoint("other"));
        const auto note = find_id(**document, "Note");
        const auto original = property(**document, note, "color");
        const engrave::Value red = Color{255, 0, 0};
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", red})));
        ASSERT_TRUE((*document)->checkpoint(name_sv));
        EXPECT_EQ(state.checkpoints.size(), 2u);
        ASSERT_TRUE((*document)->restore_checkpoint("other"));
        EXPECT_EQ(property(**document, note, "color"), original);
        ASSERT_TRUE((*document)->restore_checkpoint(name_sv));
        EXPECT_EQ(property(**document, note, "color"), red);
    }
}

TEST(Checkpoint, PreservesWhitespaceRuntimeTempoSubToleranceOffsetAndInternalRestore) {
    // Whitespace preservation across checkpoint + public MSCX.
    {
        using Prop = loia::Pair<loia::String, engrave::Value>;
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        const engrave::RelativePosition at{};
        const auto added = (*document)->edit(batch_of(
            engrave::AddText{at, "staff", "  first  line\nsecond  "}, engrave::AddText{at, "lyrics_odd", "  lyric  one\nlyric  two  "},
            engrave::Add{at, "Harmony", loia::Vec<Prop>::of(Prop{"text", loia::String("no chord")})}));
        ASSERT_TRUE(added && !added->rejection);
        const auto harmony = engrave::resolve(master_of(**document), *added->ops[2].created.front());
        ASSERT_TRUE(harmony && harmony->object->is_harmony());
        auto *symbol = mu::engraving::to_harmony(harmony->object);
        ASSERT_FALSE(symbol->chords().empty());
        symbol->chords().front()->set_text_name("  chord  one\nchord  two  ");
        const engrave::ExportOptions mscx{.format = engrave::Format::MSCX};
        const auto before = (*document)->export_score(mscx);
        ASSERT_TRUE(before);
        const std::string_view xml(reinterpret_cast<const char *>(before->data()), before->size());
        EXPECT_TRUE(xml.contains("<text>  first  line<br/>second  </text>"));
        EXPECT_TRUE(xml.contains("<text>  lyric  one<br/>lyric  two  </text>"));
        EXPECT_TRUE(xml.contains("<name>  chord  one\nchord  two  </name>"));
        ASSERT_TRUE((*document)->checkpoint("whitespace"));
        ASSERT_TRUE((*document)->restore_checkpoint("whitespace"));
        EXPECT_EQ(*(*document)->export_score(mscx), *before);
    }

    // Runtime tempo override + sub-tolerance offset + internal snapshot restore with 0 named budget.
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        const auto note = find_id(**document, "Note");
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "offset", engrave::Point{0.00005, -0.00003}})));
        auto &master = master_of(**document);
        mu::engraving::TempoTimeline timeline;
        timeline.rebuild(mu::engraving::TempoValues::of(loia::Pair{0, 3.0}), {});
        timeline.set_tempo_multiplier(mu::engraving::BeatsPerSecond(1.5));
        master.set_tempo_timeline_override(timeline);

        const auto before = native_source(**document);
        ASSERT_TRUE((*document)->checkpoint("state"));
        master.set_tempo_timeline_override(loia::nullopt);
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "offset", engrave::Point{2.0, 3.0}})));
        ASSERT_TRUE((*document)->restore_checkpoint("state"));
        EXPECT_EQ(loia::get<engrave::Point>(property(**document, note, "offset")), (engrave::Point{0.00005, -0.00003}));
        EXPECT_DOUBLE_EQ(master_of(**document).tempo_timeline().utick2utime(1920), 8.0 / 9.0);
        EXPECT_EQ(native_source(**document), before);

        auto &state = engrave::DocumentAccess::impl(**document);
        state.checkpoint_byte_limit = 0;
        const auto revision = (*document)->revision();
        const auto snapshot = state.capture_snapshot();
        ASSERT_TRUE(snapshot);
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
        ASSERT_GT((*document)->revision(), revision);
        ASSERT_TRUE(state.restore_snapshot(*snapshot, false));
        EXPECT_EQ((*document)->revision(), revision);
        EXPECT_EQ(native_source(**document), before);
        const auto missing = (*document)->restore_checkpoint("missing");
        ASSERT_FALSE(missing);
        EXPECT_EQ(missing.error().code, ErrorCode::NOT_FOUND);
    }
}

TEST(Checkpoint, RestoresSnapshotAbovePublicImportLimit) {
    auto document = open_golden(kFixture);
    ASSERT_TRUE(document);
    std::string payload(16 * 1024 * 1024, ' ');
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::uint32_t random = 0x9e3779b9;
    for (char &value : payload) {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        value = alphabet[random & 63];
    }
    master_of(**document).meta_tags()["large metadata"] = loia::String(payload.data(), payload.size());
    ASSERT_TRUE((*document)->checkpoint("large"));
    ASSERT_GT(engrave::DocumentAccess::impl(**document).checkpoints.front().snapshot.bytes.size(), 8u * 1024 * 1024);
    master_of(**document).meta_tags()["large metadata"] = "changed";
    ASSERT_TRUE((*document)->restore_checkpoint("large"));
    EXPECT_TRUE(engrave::harness::to_std(master_of(**document).meta_tags().at("large metadata")) == payload);
}

TEST(Checkpoint, UnreadableExcerptLeavesTheLiveDocumentIntact) {
    auto document = open_golden("linked_parts.mscx");
    ASSERT_TRUE(document);
    ASSERT_TRUE((*document)->checkpoint("linked"));
    auto &snapshot = engrave::DocumentAccess::impl(**document).checkpoints.front().snapshot;
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    auto original =
        muse::io::Buffer::opened(muse::io::IODevice::READ_ONLY,
                                 loia::Vec<loia::u8>(reinterpret_cast<const loia::u8 *>(snapshot.bytes.data()),
                                                     reinterpret_cast<const loia::u8 *>(snapshot.bytes.data()) + snapshot.bytes.size()));
    muse::ZipReader source(&original);
    const auto entries = source.file_info_list();
    for (bool corrupt : {false, true}) {
        SCOPED_TRACE(corrupt);
        loia::Vec<loia::u8> archive;
        auto out = muse::io::Buffer::opened(muse::io::IODevice::WRITE_ONLY, &archive);
        muse::ZipWriter writer(&out, muse::ZipWriter::Compression::STORE);
        const std::string marker = "damaged excerpt payload";
        bool replaced = false;
        for (const auto &entry : entries) {
            const std::string name(entry.file_path.data(), entry.file_path.size());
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
        ASSERT_TRUE(replaced && !writer.has_error());
        std::string raw(reinterpret_cast<const char *>(archive.data()), archive.size());
        if (corrupt) {
            const auto payload = raw.find(marker);
            ASSERT_NE(payload, std::string::npos);
            raw[payload] = 'X';
        }
        snapshot.bytes = loia::String(raw.data(), raw.size());
        const auto result = (*document)->restore_checkpoint("linked");
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, ErrorCode::IO);
        EXPECT_NE(std::string_view(result.error().message.data(), result.error().message.size()).find("cannot read excerpt"),
                  std::string_view::npos);
        EXPECT_EQ((*document)->revision(), revision);
        EXPECT_EQ(native_source(**document), before);
    }
}

TEST(EditAtomic, MasterReadLeavesTheExactAggregateZipBudgetAvailable) {
    constexpr std::size_t entry_limit = 64 * 1024 * 1024;
    constexpr loia::StrView master_xml("<museScore version=\"5.00\"><Score/></museScore>");
    const loia::Vec<loia::u8> master(reinterpret_cast<const loia::u8 *>(master_xml.data()),
                                     reinterpret_cast<const loia::u8 *>(master_xml.data()) + master_xml.size());
    loia::Vec<loia::u8> archive;
    {
        auto out = muse::io::Buffer::opened(muse::io::IODevice::WRITE_ONLY, &archive);
        muse::ZipWriter writer(&out);
        writer.add_file("score.mscx", master);
        loia::Vec<loia::u8> padding(entry_limit);
        for (const auto *name : {"Pictures/one", "Pictures/two", "Pictures/three"}) writer.add_file(name, padding);
        padding.resize(entry_limit - master.size());
        writer.add_file("Pictures/last", padding);
        writer.close();
        ASSERT_FALSE(writer.has_error());
    }
    auto in = muse::io::Buffer::opened(muse::io::IODevice::READ_ONLY, &archive);
    mu::engraving::MscReader reader({.device = &in});
    ASSERT_TRUE(reader.open());
    EXPECT_EQ(reader.read_score_file(), master);
    for (const auto *name : {"one", "two", "three"}) EXPECT_EQ(reader.read_image_file(name).size(), entry_limit);
    EXPECT_EQ(reader.read_image_file("last").size(), entry_limit - master.size());
    EXPECT_FALSE(reader.has_error());
    EXPECT_TRUE(reader.read_score_file().empty());
    EXPECT_TRUE(reader.has_error());
}

// --- Public EditMode::Atomic smoke & cancellation ---------------------------

TEST(EditAtomic, PublicRollbackSmokeCancellationAndCommitThrow) {
    // 1. Late rejection restores linked state, versions, tempo override, and named checkpoints.
    {
        auto document = open_golden("linked_parts.mscx");
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        ASSERT_FALSE(master.excerpts().empty());
        auto &excerpt = *master.excerpts().front()->excerpt_score();
        const auto excerpt_id = engrave::from_engine(excerpt.eid());
        const auto note_id = find_id(**document, "Note");
        master.set_mscore_version("4.6.3");
        master.set_mscore_revision(170);
        excerpt.set_mscore_version("4.7.0");
        excerpt.set_mscore_revision(195);
        master.restore_source_revisions(9, 4);
        mu::engraving::TempoTimeline timeline;
        timeline.rebuild(mu::engraving::TempoValues::of(loia::Pair{0, 3.0}), {});
        timeline.set_tempo_multiplier(mu::engraving::BeatsPerSecond(1.5));
        master.set_tempo_timeline_override(std::move(timeline));
        ASSERT_TRUE((*document)->checkpoint("before"));

        const auto before = native_source(**document);
        const auto revision = (*document)->revision();
        const auto original_color = property(**document, note_id, "color");
        const auto res =
            (*document)->edit(batch_of(SetProperty{note_id, "color", Color{255, 0, 0}}, engrave::SetPitch{engrave::OpRef{0, 0}, 65}),
                              engrave::EditOptions{.expected_revision = revision});
        expect_rejected(res, 0u, 1u, ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(res->ops.empty() && res->created.empty() && res->removed.empty() && res->replaced.empty());
        EXPECT_EQ(res->revision, revision);
        EXPECT_EQ((*document)->revision(), revision);
        EXPECT_EQ(property(**document, note_id, "color"), original_color);
        EXPECT_EQ(native_source(**document), before);
        const auto &restored = master_of(**document);
        EXPECT_EQ(restored.source_revision(), 9u);
        EXPECT_EQ(restored.saved_revision(), 4u);
        EXPECT_EQ(restored.mscore_version(), "4.6.3");
        EXPECT_EQ(restored.excerpts().front()->excerpt_score()->mscore_version(), "4.7.0");
        EXPECT_EQ(engrave::from_engine(restored.excerpts().front()->excerpt_score()->eid()), excerpt_id);
        EXPECT_DOUBLE_EQ(restored.tempo_timeline().utick2utime(1920), 8.0 / 9.0);
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note_id, "color", Color{0, 0, 255}}), engrave::EditOptions{}));
        ASSERT_TRUE((*document)->restore_checkpoint("before"));
        EXPECT_EQ(native_source(**document), before);
    }

    // 2. Cancellation before capture/mutation (both empty and non-empty).
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        const auto revision = (*document)->revision();
        const auto measures = (*document)->outline()->measures.size();
        for (const auto mode : {engrave::EditMode::Atomic, engrave::EditMode::Prefix}) {
            const auto res = (*document)->edit({}, engrave::EditOptions{.mode = mode, .cancelled = [] { return true; }});
            ASSERT_FALSE(res);
            EXPECT_EQ(res.error().code, ErrorCode::CANCELLED);
            EXPECT_EQ((*document)->revision(), revision);
        }
        int polls = 0;
        const Batch batch = batch_of(engrave::InsertMeasures{(*document)->outline()->measures.front().id, 1});
        const auto rejected = (*document)->edit(batch, engrave::EditOptions{.cancelled = [&] {
                                                    ++polls;
                                                    return true;
                                                }});
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, ErrorCode::CANCELLED);
        EXPECT_FALSE(rejected.error().poisoned);
        EXPECT_EQ(polls, 1);
        EXPECT_EQ((*document)->outline()->measures.size(), measures);
    }

    // 3. Commit-phase rejection (exhausted source_revision) rolls back without poisoning.
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        constexpr auto exhausted = loia::max_value<std::uint64_t>();
        master_of(**document).restore_source_revisions(exhausted, 10);
        const auto before = native_source(**document);
        const auto revision = (*document)->revision();
        const auto result =
            (*document)->edit(batch_of(SetProperty{find_id(**document, "Note"), "color", Color{255, 0, 0}}), engrave::EditOptions{});
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, ErrorCode::EDIT_REJECTED);
        EXPECT_FALSE(result.error().op_index);
        EXPECT_FALSE(result.error().poisoned);
        EXPECT_TRUE(result.error().applied_ops.empty());
        EXPECT_EQ((*document)->revision(), revision);
        EXPECT_EQ(master_of(**document).source_revision(), exhausted);
        EXPECT_EQ(master_of(**document).saved_revision(), 10u);
        EXPECT_EQ(native_source(**document), before);
    }
}

// --- Edit semantics ---------------------------------------------------------

TEST(Edit, RepeatedKeySignatureKeepsRevisionAndSource) {
    auto document = open_golden(kFixture);
    ASSERT_TRUE(document);
    const auto first = (*document)->outline()->measures.front().id;
    ASSERT_TRUE((*document)->edit(batch_of(engrave::SetKeySig{first, 2, loia::nullopt})));
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    ASSERT_TRUE((*document)->edit(batch_of(engrave::SetKeySig{first, 2, loia::nullopt})));
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(native_source(**document), before);
}

TEST(Edit, TupletAcrossNewBarRejectsAndCommitsPrefix) {
    auto document = open_golden("hairpins_and_repeats.mscx");
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure()->next_measure();
    ASSERT_NE(measure, nullptr);
    const auto tick = measure->tick();
    auto *chord = master.find_cr(tick, 0);
    ASSERT_NE(chord, nullptr);
    ASSERT_TRUE(
        (*document)->edit(batch_of(engrave::AddTuplet{engrave::from_engine(chord->eid()), engrave::from_engine(chord->eid()), 3, 2})));
    chord = master.find_cr(tick, 0);
    auto *start = master.find_cr(master.first_measure()->tick(), 0);
    ASSERT_TRUE(start && chord);
    ASSERT_TRUE(
        (*document)->edit(batch_of(engrave::AddSpanner{"Slur", engrave::from_engine(start->eid()), engrave::from_engine(chord->eid()), {}},
                                   engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(**document, "Part")})})));
    const auto measure_id = engrave::from_engine(measure->eid());
    const auto note = find_id(**document, "Note");
    ASSERT_TRUE((*document)->checkpoint("prefix"));
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
    const auto prefix = native_source(**document);
    ASSERT_TRUE((*document)->restore_checkpoint("prefix"));
    const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::SetTimeSig{measure_id, {3, 16}},
                                                   SetProperty{note, "color", Color{0, 0, 255}}));
    expect_rejected(result, 1u, 1u, ErrorCode::EDIT_REJECTED);
    EXPECT_EQ(native_source(**document), prefix);
    EXPECT_TRUE((*document)->page_count());
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{0, 255, 0}})));
}

TEST(Edit, RemovingTimeSigRejectsTupletAcrossRestoredBarBoundary) {
    for (bool at_end : {false, true}) {
        auto document = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        ASSERT_TRUE((*document)->edit(batch_of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 16}})));
        auto *measure = master.first_measure()->next_measure()->next_measure();
        ASSERT_NE(measure, nullptr);
        ASSERT_TRUE((*document)->edit(batch_of(engrave::SetTimeSig{engrave::from_engine(measure->eid()), {4, 4}})));
        measure = master.first_measure()->next_measure()->next_measure();
        const engrave::SegmentAddress at{
            engrave::from_engine(measure->eid()), 0, 0, {measure->tick().numerator(), measure->tick().denominator()}, "ChordRest"};
        ASSERT_TRUE((*document)->edit(batch_of(engrave::EnterNotes{at, {1, 2}, pitches_of(60)})));
        auto *chord = master.find_cr(measure->tick(), 0);
        ASSERT_NE(chord, nullptr);
        const auto cid = engrave::from_engine(chord->eid());
        ASSERT_TRUE((*document)->edit(batch_of(engrave::AddTuplet{cid, cid, 3, 2})));
        auto *signature = measure->first(mu::engraving::SegmentType::TIME_SIG)->element(0);
        if (at_end) {
            master.mutation_session()->begin();
            auto *previous = measure->prev_measure();
            mu::engraving::mutate_reparent_segment(mu::engraving::to_time_sig(signature)->segment(), previous, previous->ticks());
            master.mutation_session()->end();
        }
        const auto signature_id = engrave::from_engine(signature->eid());
        const auto note = find_id(**document, "Note");
        ASSERT_TRUE((*document)->checkpoint("prefix"));
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
        const auto prefix = native_source(**document);
        ASSERT_TRUE((*document)->restore_checkpoint("prefix"));
        const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::Remove{signature_id}));
        expect_rejected(result, 1u, 1u, ErrorCode::EDIT_REJECTED);
        EXPECT_EQ(native_source(**document), prefix);
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{0, 255, 0}})));
    }
}

TEST(Edit, NonrepresentableRewritePoisonsAndCheckpointRestoresExactBytes) {
    auto document = open_golden("hairpins_and_repeats.mscx");
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure()->next_measure();
    const auto measure_id = engrave::from_engine(measure->eid());
    auto *start = master.find_cr(master.first_measure()->tick(), 0);
    auto *end = master.find_cr(measure->tick(), 0);
    ASSERT_TRUE(start && end);
    const auto added =
        (*document)->edit(batch_of(engrave::AddSpanner{"Slur", engrave::from_engine(start->eid()), engrave::from_engine(end->eid()), {}}));
    ASSERT_TRUE(added);
    const auto slur_id = added->ops.front().created.front();
    ASSERT_TRUE(slur_id);
    const auto note = find_id(**document, "Note");
    const auto before = native_source(**document);
    ASSERT_TRUE((*document)->checkpoint("before"));
    const auto failed = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::SetTimeSig{measure_id, {1, 5}}));
    ASSERT_FALSE(failed);
    EXPECT_TRUE(failed.error().poisoned);
    EXPECT_EQ(failed.error().op_index, 1u);
    EXPECT_EQ(failed.error().applied_ops, loia::Vec<loia::usize>::of(loia::usize{0}));
    EXPECT_EQ((*document)->edit({}).error().code, ErrorCode::POISONED);
    EXPECT_EQ((*document)->export_score({.format = engrave::Format::MSCZ}).error().code, ErrorCode::POISONED);
    const auto surviving = engrave::resolve(master, *slur_id);
    ASSERT_TRUE(surviving);
    EXPECT_EQ(mu::engraving::to_spanner(surviving->object)->end_element(), nullptr);
    EXPECT_TRUE((*document)->query({.types = loia::Vec<loia::String>::of("Slur")}));
    EXPECT_TRUE((*document)->page_count());
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
}

TEST(Edit, StaticPreflightAndRevisionSemantics) {
    auto document = open_golden(kFixture);
    ASSERT_TRUE(document);
    const auto note = find_id(**document, "Note");
    const auto before = native_source(**document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    const auto first = outline->measures.front().id;
    const auto last = outline->measures.back().id;
    const SetProperty red{note, "color", Color{255, 0, 0}};

    // No-op edits keep revision; stale expected_revision conflicts.
    EXPECT_EQ((*document)->edit({})->revision, 1u);
    EXPECT_EQ((*document)->edit(batch_of(SetProperty{note, "color", property(**document, note, "color")}))->revision, 1u);
    const auto conflict = (*document)->edit(batch_of(red), 7);
    ASSERT_FALSE(conflict);
    EXPECT_EQ(conflict.error().code, ErrorCode::REVISION_CONFLICT);
    EXPECT_EQ((*document)->revision(), 1u);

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
        {SetProperty{note, "color", std::int64_t{3}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "pitch", std::int64_t{60}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "beamMode", engrave::Enum{"auto"}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "fret", std::int64_t{4294967297LL}}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{loia::nullopt, "measureNumberInterval", std::int64_t{4294967297LL}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{ElementId{1, 2}, "color", Color{}}, ErrorCode::NOT_FOUND},
        {SetProperty{engrave::OpRef{1, 0}, "color", Color{}}, ErrorCode::INVALID_ARGUMENT},
        {ResetProperty{note, "noSuchProperty"}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{loia::nullopt, "noSuchStyle", 1.0}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{loia::nullopt, "staffDistance", true}, ErrorCode::INVALID_ARGUMENT},
        {SetStyle{engrave::ScoreSel{ElementId{1, 2}}, "staffDistance", 9.0}, ErrorCode::NOT_FOUND},
    };
    for (const Bad &entry : bad) {
        const auto result = (*document)->edit(batch_of(red, entry.op));
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, entry.code) << result.error().message.c_str();
        EXPECT_EQ(result.error().op_index, 1u);
        EXPECT_EQ((*document)->revision(), 1u);
        EXPECT_EQ(native_source(**document), before);
        EXPECT_FALSE(result.error().poisoned);
        EXPECT_TRUE(result.error().applied_ops.empty());
    }

    // Later excerpt target is validated before any excerpt is created.
    const auto part = find_id(**document, "Part");
    const auto bad_ex =
        (*document)->edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part}, engrave::Ref{note})}));
    expect_rejected(bad_ex, 0u, 0u, ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(native_source(**document), before);

    // Committed edit advances revision.
    const auto committed = (*document)->edit(batch_of(red), 1);
    ASSERT_TRUE(committed);
    EXPECT_EQ(committed->revision, 2u);
    EXPECT_EQ((*document)->revision(), 2u);
    ASSERT_EQ(committed->ops.size(), 1u);
    EXPECT_TRUE(committed->ops[0].created.empty() && committed->created.empty() && committed->removed.empty() &&
                committed->replaced.empty());
}

TEST(Edit, SegmentAddressesResolveAfterEarlierNoteEntry) {
    auto made = make_doc();
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = master_of(document);
    const auto measure = engrave::from_engine(master.first_measure()->eid());
    const engrave::SegmentAddress beat_one{measure, 0, 0, {0, 1}, "ChordRest"};
    const engrave::SegmentAddress beat_two{measure, 0, 0, {1, 4}, "ChordRest"};
    const auto missing = document.get(engrave::Address{beat_two});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, ErrorCode::STALE_HANDLE);

    const auto batch =
        document.edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::EnterNotes{beat_two, {1, 4}, pitches_of(62)},
                               engrave::AddText{beat_two, "Staff", "second beat"}));
    ASSERT_TRUE(batch && !batch->rejection);
    ASSERT_EQ(batch->applied, 3u);
    for (const auto &[tick, pitch] : {std::pair{mu::engraving::Fraction{0, 1}, 60}, {{1, 4}, 62}}) {
        const auto *entered = master.find_cr(tick, 0);
        ASSERT_TRUE(entered && entered->is_chord());
        EXPECT_EQ(mu::engraving::to_chord(entered)->notes().front()->pitch(), pitch);
        EXPECT_EQ(entered->ticks(), (mu::engraving::Fraction{1, 4}));
    }
    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord"), .measure_count = 1});
    ASSERT_TRUE(chords && chords->elements.size() == 2u);
    EXPECT_EQ(chords->elements.front().tick.num, 0);
    EXPECT_EQ(chords->elements.back().tick.num, 1);
    EXPECT_EQ(chords->elements.back().tick.den, 4);
    EXPECT_EQ(chords->elements.back().duration.num, 1);
    EXPECT_EQ(chords->elements.back().duration.den, 4);
}

TEST(Edit, RelativeNoteBatchPublishesFinalIdsAndNormalizesLikeSingleEntries) {
    auto batched = make_doc();
    auto sequential = make_doc();
    ASSERT_TRUE(batched && sequential);
    const std::array pitches{66, 65, 67, 69};
    Batch batch;
    for (int beat = 0; beat < 4; ++beat) {
        engrave::EnterNotes entry{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {beat, 4}}, {1, 4}, pitches_of(pitches[beat])};
        batch.ops.push_back(entry);
        const auto result = (*sequential)->edit(batch_of(entry));
        ASSERT_TRUE(result && !result->rejection);
    }
    const auto old_rest = find_id(**batched, "Rest");
    const auto result = (*batched)->edit(batch);
    ASSERT_TRUE(result && !result->rejection);
    ASSERT_EQ(result->applied, pitches.size());
    EXPECT_NE(std::ranges::find(result->replaced, old_rest), result->replaced.end());
    EXPECT_EQ((*batched)->get(old_rest).error().code, ErrorCode::NOT_FOUND);

    auto &master = master_of(**batched);
    for (int beat = 0; beat < 4; ++beat) {
        auto *rhythm = master.find_cr(mu::engraving::Fraction(beat, 4), 0);
        ASSERT_TRUE(rhythm && rhythm->is_chord());
        EXPECT_EQ(rhythm->ticks(), (mu::engraving::Fraction{1, 4}));
        const auto *note = mu::engraving::to_chord(rhythm)->notes().front();
        EXPECT_EQ(note->pitch(), pitches[beat]);
        const auto &made = result->ops[beat].created;
        ASSERT_EQ(made.size(), 2u);
        EXPECT_EQ(made[0], engrave::from_engine(rhythm->eid()));
        EXPECT_EQ(made[1], engrave::from_engine(note->eid()));
        EXPECT_TRUE((*batched)->get(*made[1]));
    }
    EXPECT_EQ(*(*batched)->page_count(), *(*sequential)->page_count());
    const engrave::ExportOptions xml{.format = engrave::Format::MUSIC_XML};
    EXPECT_EQ(*(*batched)->export_score(xml), *(*sequential)->export_score(xml));
}

TEST(Edit, DeferredNoteEntryMatchesSequentialIdDiffPrefixRejectionAndOverflowGuards) {
    // 1. Sequential vs batched ID diff identity.
    {
        auto seed = make_doc();
        ASSERT_TRUE(seed);
        ASSERT_TRUE((*seed)->edit(batch_of(engrave::InsertMeasures{(*seed)->outline()->measures.front().id, 3})));
        const auto input = (*seed)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(input);

        struct DeterministicIds {
            bool previous = std::exchange(mu::engraving::MScore::test_mode, true);

            ~DeterministicIds() { mu::engraving::MScore::test_mode = previous; }
        } deterministic;

        auto batched = g_engine->open(input->as_span());
        auto sequential = g_engine->open(input->as_span());
        ASSERT_TRUE(batched && sequential);
        Batch batch;
        engrave::EditResult expected;
        for (int m = 0; m < 3; ++m) {
            const engrave::EnterNotes entry{engrave::RelativePosition{engrave::MeasureIndex{m}, 0, 0, {0, 1}}, {1, 1}, pitches_of(60 + m)};
            batch.ops.push_back(entry);
            const auto single = (*sequential)->edit(batch_of(entry));
            ASSERT_TRUE(single && !single->rejection);
            expected.ops.push_back(single->ops.front());
            expected.created.append_range(single->created.as_span());
            expected.removed.append_range(single->removed.as_span());
            expected.replaced.append_range(single->replaced.as_span());
        }
        std::ranges::sort(expected.created);
        std::ranges::sort(expected.removed);
        std::ranges::sort(expected.replaced);
        const auto actual = (*batched)->edit(batch);
        ASSERT_TRUE(actual && !actual->rejection);
        EXPECT_EQ(actual->created, expected.created);
        EXPECT_EQ(actual->removed, expected.removed);
        EXPECT_EQ(actual->replaced, expected.replaced);
        ASSERT_EQ(actual->ops.size(), expected.ops.size());
        for (std::size_t i = 0; i < actual->ops.size(); ++i) EXPECT_EQ(actual->ops[i].created, expected.ops[i].created);
    }

    // 2. Prefix publication after mid-batch rejection.
    {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &document = **made;
        auto &master = master_of(document);
        ASSERT_TRUE(document.edit(batch_of(engrave::InsertMeasures{document.outline()->measures.front().id, 3})));
        const auto *second = master.first_measure()->next_measure();
        auto *rest = mu::engraving::to_rest(master.find_cr(second->tick(), 0));
        ASSERT_TRUE(rest && rest->is_full_measure_rest());
        rest->add(mu::engraving::Factory::create_dead_slapped(rest));
        const auto entry = [](int m, int p) {
            return engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{m}, 0, 0, {0, 1}}, {1, 4}, pitches_of(p)};
        };
        const auto rev = document.revision();
        const auto partial = document.edit(batch_of(entry(0, 66), entry(1, 62), entry(2, 64)));
        ASSERT_TRUE(partial && partial->rejection);
        EXPECT_EQ(partial->rejection->op_index, 1u);
        EXPECT_FALSE(partial->rejection->error.poisoned);
        EXPECT_EQ(partial->applied, 1u);
        EXPECT_EQ(document.revision(), rev + 1);
        EXPECT_FALSE(master.normalize_state.dirty);
        EXPECT_TRUE(master.normalize_state.includes_hidden_staves);
        const auto id = *partial->ops.front().created.back();
        EXPECT_EQ(property(document, id, "pitch"), (engrave::Value{loia::i64{66}}));
        const auto third_tick = second->next_measure()->tick();
        ASSERT_TRUE(master.find_cr(third_tick, 0)->is_rest());
        ASSERT_TRUE(document.edit(batch_of(entry(2, 64))));
        EXPECT_TRUE(master.find_cr(third_tick, 0)->is_chord());
    }

    // 3. Unrepresentable/huge denominator overflow guards in can_defer_note_entry.
    {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &document = **made;
        auto &master = master_of(document);
        ASSERT_TRUE(document.edit(batch_of(engrave::InsertMeasures{document.outline()->measures.front().id, 4})));
        const engrave::EnterNotes disjoint_ok{engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}}, {1, 4}, pitches_of(64)};
        EXPECT_FALSE(engrave::api::can_defer_note_entry(
            master,
            batch_of(
                engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 2147483647}}, {1, 4}, pitches_of(60)},
                disjoint_ok)));
        const Batch overflow_start = batch_of(
            engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{4}, 0, 0, {1, 1600000000}}, {1, 4}, pitches_of(60)},
            disjoint_ok);
        EXPECT_FALSE(engrave::api::can_defer_note_entry(master, overflow_start));
        expect_rejected(document.edit(overflow_start), 0u, 0u, ErrorCode::EDIT_REJECTED);
        EXPECT_FALSE(engrave::api::can_defer_note_entry(
            master, batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{2}, 0, 0, {100000001, 1000000000}},
                                                 {1, 4},
                                                 pitches_of(60)},
                             disjoint_ok)));
        EXPECT_TRUE(engrave::api::can_defer_note_entry(
            master,
            batch_of(
                engrave::EnterNotes{
                    engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {500000001, 999999996}}, {1, 4}, pitches_of(62)},
                engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 1000000000}}, {1, 4}, pitches_of(60)})));
    }
}

TEST(Edit, NonemptyPrefixEditPollsCancellationBeforeMutating) {
    auto made = make_doc();
    ASSERT_TRUE(made);
    auto &document = **made;
    const auto revision = document.revision();
    int polls = 0;
    const auto result = document.edit(
        batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}}, {1, 4}, pitches_of(60)}),
        {.mode = engrave::EditMode::Prefix, .cancelled = [&] {
             ++polls;
             return true;
         }});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ErrorCode::CANCELLED);
    EXPECT_EQ(polls, 1);
    EXPECT_EQ(document.revision(), revision);
    EXPECT_TRUE(master_of(document).find_cr({0, 1}, 0)->is_rest());
}

TEST(Edit, RestSplittingInVoicesMultiStaffPickupAndUnreducedFractions) {
    using mu::engraving::Fraction;
    // 1. Opens measure rest at beat 2 in voice 0 and voice 1.
    for (int voice : {0, 1}) {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &master = master_of(**made);
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, voice, {1, 4}, "ChordRest"};
        const auto res = (*made)->edit(batch_of(engrave::EnterNotes{at, {1, 4}, pitches_of(64)}));
        ASSERT_TRUE(res && !res->rejection);
        EXPECT_EQ(master.find_cr({0, 1}, voice)->actual_ticks(), (Fraction{1, 4}));
        EXPECT_EQ(mu::engraving::to_chord(master.find_cr({1, 4}, voice))->notes().front()->pitch(), 64);
        EXPECT_EQ(master.find_cr({1, 2}, voice)->actual_ticks(), (Fraction{1, 2}));
        if (voice == 1) EXPECT_TRUE(master.find_cr({0, 1}, 0)->is_full_measure_rest());
    }

    // 2. Splits ordinary rest when another staff already owns the entry segment.
    {
        auto made = make_doc("Piano");
        ASSERT_TRUE(made);
        auto &master = master_of(**made);
        const auto m0 = engrave::from_engine(master.first_measure()->eid());
        ASSERT_TRUE(
            (*made)->edit(batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {1, 4}, "ChordRest"}, {1, 4}, pitches_of(64)},
                                   engrave::EnterNotes{engrave::SegmentAddress{m0, 1, 0, {1, 8}, "ChordRest"}, {1, 8}, pitches_of(48)})));
        const auto *lower = master.find_cr({1, 8}, mu::engraving::voices);
        ASSERT_TRUE(
            (*made)->edit(batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {1, 8}, "ChordRest"}, {1, 16}, pitches_of(60)})));
        EXPECT_EQ(master.find_cr({0, 1}, 0)->end_tick(), (Fraction{1, 8}));
        EXPECT_EQ(master.find_cr({1, 8}, 0)->end_tick(), (Fraction{3, 16}));
        EXPECT_EQ(master.find_cr({3, 16}, 0)->end_tick(), (Fraction{1, 4}));
        EXPECT_EQ(master.find_cr({1, 8}, mu::engraving::voices), lower);
    }

    // 3. Splits ordinary rest inside an empty pickup bar.
    {
        const std::string_view src = R"(<museScore version="5.00"><Score>
          <Part><Staff id="1"/><trackName>Piano</trackName><Instrument id="piano"/></Part>
          <Staff id="1"><Measure len="1/4"><voice>
            <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>quarter</durationType></Rest>
          </voice></Measure></Staff></Score></museScore>)";
        auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(src.data(), src.size())), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(opened);
        auto &master = master_of(**opened);
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {1, 8}, "ChordRest"};
        const auto res = (*opened)->edit(batch_of(engrave::EnterNotes{at, {1, 16}, pitches_of(60)}));
        ASSERT_TRUE(res && !res->rejection);
        EXPECT_EQ(master.find_cr({0, 1}, 0)->end_tick(), (Fraction{1, 8}));
        EXPECT_EQ(master.find_cr({1, 8}, 0)->end_tick(), (Fraction{3, 16}));
        EXPECT_EQ(master.find_cr({3, 16}, 0)->end_tick(), (Fraction{1, 4}));
    }

    // 4. Reduces unreduced tick & duration before splitting rests.
    {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &master = master_of(**made);
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {500000000, 2000000000}, "ChordRest"};
        const auto res = (*made)->edit(batch_of(engrave::EnterNotes{at, {500000000, 2000000000}, pitches_of(60)}));
        ASSERT_TRUE(res && !res->rejection);
        const auto *note = master.find_cr({1, 4}, 0);
        ASSERT_TRUE(note && note->is_chord());
        EXPECT_EQ(note->actual_ticks(), (Fraction{1, 4}));
        EXPECT_EQ(mu::engraving::to_chord(note)->notes().front()->pitch(), 60);
    }
}

TEST(Edit, InstrumentCatalogMatchesAddedParts) {
    const auto catalog = g_engine->instruments();
    loia::HashSet<std::string> ids;
    for (const auto &entry : catalog) EXPECT_TRUE(ids.insert(engrave::harness::to_std(entry.id)).second) << entry.id.c_str();
    auto made = make_doc();
    ASSERT_TRUE(made);
    auto &master = master_of(**made);

    struct Expected {
        std::string_view id;
        int staves, diatonic, chromatic;
        bool drums;
    };

    for (const Expected exp : {Expected{"piano", 2, 0, 0, false},
                               {"bb-clarinet", 1, -1, -2, false},
                               {"horn", 1, -4, -7, false},
                               {"drumset", 1, 0, 0, true},
                               {"percussion-synthesizer", 1, 0, 0, true}}) {
        SCOPED_TRACE(exp.id);
        const auto entry = std::ranges::find(catalog, loia::String(exp.id.data(), exp.id.size()), &engrave::InstrumentInfo::id);
        ASSERT_NE(entry, catalog.end());
        EXPECT_EQ(entry->staff_count, exp.staves);
        EXPECT_EQ(entry->transpose.diatonic, exp.diatonic);
        EXPECT_EQ(entry->transpose.chromatic, exp.chromatic);
        EXPECT_EQ(entry->uses_drumset, exp.drums);
        EXPECT_FALSE(entry->group_id.empty());
        const auto added = (*made)->edit(batch_of(engrave::AddPart{entry->id}));
        ASSERT_TRUE(added && added->applied == 1u);
        const auto &part = *master.parts().back();
        EXPECT_EQ(part.nstaves(), exp.staves);
        const auto &inst = *part.instrument();
        EXPECT_EQ(engrave::harness::to_std(inst.id()), exp.id);
        EXPECT_EQ(inst.transpose().diatonic, exp.diatonic);
        EXPECT_EQ(inst.transpose().chromatic, exp.chromatic);
        if (!exp.drums) {
            EXPECT_TRUE(entry->drums.empty() && inst.drumset() == nullptr);
            continue;
        }
        const auto *kit = inst.drumset();
        ASSERT_NE(kit, nullptr);
        const auto bass = std::ranges::find(entry->drums, 35, &engrave::DrumInfo::key);
        ASSERT_NE(bass, entry->drums.end());
        EXPECT_EQ(bass->name, exp.id == "drumset" ? "Bass Drum 2" : "Acoustic Bass Drum");
        std::size_t count = 0;
        for (int key = 0; key < mu::engraving::drum_instruments; ++key) {
            if (!kit->is_valid(key)) continue;
            ASSERT_LT(count, entry->drums.size());
            const auto &drum = entry->drums[count++];
            EXPECT_EQ(drum.key, key);
            EXPECT_EQ(drum.line, kit->line(key));
            EXPECT_EQ(drum.default_voice, kit->voice(key));
            EXPECT_EQ(drum.name, kit->name(key));
        }
        EXPECT_EQ(entry->drums.size(), count);
    }
}

TEST(Edit, PrefixRejectionAndTupletActualDurationEdgeCases) {
    // 1. Note entry rejects a staff removed earlier in the same batch.
    {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &master = master_of(**made);
        ASSERT_TRUE((*made)->edit(batch_of(engrave::AddStaff{engrave::from_engine(master.parts().front()->eid())})));
        const auto staff = engrave::from_engine(master.staff(1)->eid());
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 1, 0, {0, 1}, "ChordRest"};
        expect_rejected((*made)->edit(batch_of(engrave::RemoveStaff{staff}, engrave::EnterNotes{at, {1, 4}, pitches_of(60)})), 1u, 1u,
                        ErrorCode::INVALID_ARGUMENT);
        EXPECT_EQ(master.nstaves(), 1u);
        EXPECT_FALSE(engrave::resolve(master, staff));
    }

    // 2. Unnotatable duration leaves earlier colored measure rest intact.
    {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &master = master_of(**made);
        const auto rest = engrave::from_engine(master.find_cr({0, 1}, 0)->eid());
        const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {0, 1}, "ChordRest"};
        expect_rejected(
            (*made)->edit(batch_of(SetProperty{rest, "color", Color{255, 0, 0}}, engrave::EnterNotes{at, {1, 3}, pitches_of(60, 64)})), 1u,
            1u, ErrorCode::INVALID_ARGUMENT);
        EXPECT_TRUE(master.first_measure()->is_full_measure_rest());
        EXPECT_EQ(property(**made, rest, "color"), (engrave::Value{Color{255, 0, 0}}));
    }

    // 3. Multinote entry uses the tuplet's actual duration at the barline.
    {
        auto made = make_doc();
        ASSERT_TRUE(made);
        auto &master = master_of(**made);
        const auto m0 = engrave::from_engine(master.first_measure()->eid());
        ASSERT_TRUE(
            (*made)->edit(batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {0, 1}, "ChordRest"}, {3, 4}, pitches_of(60)})));
        const auto rest = engrave::from_engine(master.find_cr({3, 4}, 0)->eid());
        ASSERT_TRUE((*made)->edit(batch_of(engrave::AddTuplet{rest, rest, 3, 2})));
        const auto res = (*made)->edit(
            batch_of(engrave::EnterNotes{engrave::SegmentAddress{m0, 0, 0, {5, 6}, "ChordRest"}, {1, 4}, pitches_of(60, 64)}));
        ASSERT_TRUE(res && !res->rejection);
        const auto *entered = master.find_cr({5, 6}, 0);
        ASSERT_TRUE(entered && entered->is_chord());
        EXPECT_EQ(entered->ticks(), (mu::engraving::Fraction{1, 4}));
        EXPECT_EQ(entered->actual_ticks(), (mu::engraving::Fraction{1, 6}));
        std::vector<int> pitches;
        for (const auto *n : mu::engraving::to_chord(entered)->notes()) {
            pitches.push_back(n->pitch());
            EXPECT_EQ(n->tie_for(), nullptr);
        }
        EXPECT_EQ(pitches, (std::vector<int>{60, 64}));
    }

    // 4. Stale-handle rejection commits only the completed prefix and reports created ids.
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        const auto note = find_id(**document, "Note");
        const auto measures = (*document)->outline()->measures.size();
        const auto res = (*document)->edit(batch_of(engrave::InsertMeasures{loia::nullopt, 1}, engrave::Remove{note}, engrave::Remove{note},
                                                    engrave::InsertMeasures{loia::nullopt, 2}));
        expect_rejected(res, 2u, 2u, ErrorCode::STALE_HANDLE);
        EXPECT_EQ((*document)->revision(), 2u);
        EXPECT_EQ((*document)->outline()->measures.size(), measures + 1);
        EXPECT_FALSE(engrave::resolve(master_of(**document), note));
        const auto inserted = engrave::from_engine(master_of(**document).last_measure()->eid());
        EXPECT_EQ(*res->ops[0].created[0], inserted);
        EXPECT_NE(std::ranges::find(res->created, inserted), res->created.end());
    }
}

// --- ChordLine PATH roundtrip & linked reset --------------------------------

TEST(ChordLineEdit, PathRoundTripAndLinkedReset) {
    using mu::engraving::ChordLine;
    using mu::engraving::Pid;
    using mu::engraving::PropertyValue;
    using muse::draw::PainterPath;
    auto line_of = [](engrave::Document &doc) -> ChordLine & {
        return *mu::engraving::to_chord_line(&engrave::harness::element(doc, find_id(doc, "ChordLine")));
    };
    auto run_step = [](engrave::Document &doc, engrave::api::Step step) {
        loia::Vec<engrave::api::Step> steps;
        steps.push_back(loia::move(step));
        return engrave::api::BatchGuard(doc).run(loia::move(steps));
    };

    // 1. Legacy PATH assignment survives MSCX/MSCZ reopen and resets cleanly.
    {
        auto document = open_golden(kFixture);
        ASSERT_TRUE(document);
        auto &line = line_of(**document);
        PainterPath path;
        path.move_to(1.0, 2.0);
        path.cubic_to(3.0, 5.0, 7.0, 11.0, 13.0, 17.0);
        path.line_to(19.0, 23.0);
        ASSERT_TRUE(run_step(**document, [&](engrave::api::EditContext &) -> engrave::Result<void> {
            line.change_property(Pid::PATH, PropertyValue::from_value(path));
            return {};
        }));
        EXPECT_FALSE(line.has_source_offsets());
        EXPECT_TRUE(line.modified());
        for (auto fmt : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            const auto saved = (*document)->export_score({.format = fmt, .native_version = "5.00"});
            ASSERT_TRUE(saved);
            auto reopened = g_engine->open(saved->as_span(), {.format = fmt});
            ASSERT_TRUE(reopened);
            const auto &restored = line_of(**reopened);
            EXPECT_FALSE(restored.has_source_offsets());
            EXPECT_TRUE(restored.modified());
            const auto actual = restored.get_property(Pid::PATH).value<PainterPath>();
            ASSERT_EQ(actual.element_count(), path.element_count());
            for (std::size_t i = 0; i < path.element_count(); ++i) {
                EXPECT_EQ(actual.element_at(i).type, path.element_at(i).type);
                EXPECT_NEAR(actual.element_at(i).x, path.element_at(i).x, 1e-4);
                EXPECT_NEAR(actual.element_at(i).y, path.element_at(i).y, 1e-4);
            }
        }
        ASSERT_TRUE(run_step(**document, [&](engrave::api::EditContext &) -> engrave::Result<void> {
            line.reset_property_linked(Pid::PATH);
            return {};
        }));
        EXPECT_FALSE(line.modified());
    }

    // 2. Public ResetProperty("path") on default path keeps excerpt link intact.
    {
        const auto source = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/chordline-offsets/offsets-500.mscx");
        auto opened = g_engine->open(source);
        ASSERT_TRUE(opened);
        auto &doc = **opened;
        auto &master_line = line_of(doc);
        ASSERT_FALSE(master_line.has_default_path());
        ASSERT_TRUE(doc.edit(batch_of(ResetProperty{find_id(doc, "ChordLine"), "path"})));
        ASSERT_TRUE(master_line.has_default_path());
        ASSERT_TRUE(doc.edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(doc, "Part")})})));
        ChordLine *part_line = nullptr;
        for (auto *linked : master_line.link_list_for_property_propagation()) {
            if (linked->is_chord_line() && !linked->score()->is_master()) {
                part_line = mu::engraving::to_chord_line(linked);
                break;
            }
        }
        ASSERT_NE(part_line, nullptr);
        const auto rev = doc.revision();
        ASSERT_TRUE(doc.edit(batch_of(ResetProperty{engrave::from_engine(part_line->eid()), "path"})));
        EXPECT_EQ(doc.revision(), rev);
        EXPECT_TRUE(part_line->is_appearance_linked_to_master());
    }
}

// --- Registered harness operations ------------------------------------------

TEST(Operations, CommittedCasesKeepTheirBehaviorAndNativeInterop) {
    for (const auto &op_case : engrave::harness::registered_cases()) {
        SCOPED_TRACE(op_case.name);
        const auto path = corpus_path(op_case.fixture);
        ASSERT_FALSE(path.empty());
        EXPECT_EQ(engrave::harness::run_case(*g_engine, op_case, path), "");
    }
}

} // namespace
