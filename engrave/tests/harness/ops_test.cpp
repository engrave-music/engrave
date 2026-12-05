#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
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
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/state.h"
#include "engrave/tests/core_test_env.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/automation/automationdata.h"
#include "engraving/automation/tempovalues.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/box.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/chordlist.h"
#include "engraving/dom/deadslapped.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/expression.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mmrest.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/parenthesis.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/sharedpart.h"
#include "engraving/dom/spacer.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/spannermap.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/system.h"
#include "engraving/dom/systemtext.h"
#include "engraving/dom/tapping.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textline.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolosinglechord.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/dom/tripletfeel.h"
#include "engraving/dom/tuplet.h"
#include "engraving/editing/editstaffbrackets.h"
#include "engraving/editing/editstyle.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/style/style.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"
#include "global/serialization/zipwriter.h"
#include <engrave/fs.h>

namespace engrave::api {
extern void (*after_batch_step_for_test)(std::size_t);
} // namespace engrave::api

namespace {

using engrave::Batch;
using music::dump_json;
using music::json_equal;
using music::parse_json;
using engrave::Color;
using engrave::ElementId;
using engrave::ErrorCode;
using engrave::ResetProperty;
using engrave::SetProperty;
using engrave::SetStyle;
using engrave::harness::find_id;
using engrave::harness::property;

auto &g_corpus = engrave::test::core_env().golden_corpus;
auto &g_engine = engrave::test::core_env().engine;

loia::String fixture(std::string_view name) {
    const loia::StrView wanted(name.data(), name.size());
    for (const auto &path : g_corpus) {
        if (engrave::fs::filename(path) == wanted) return path;
    }
    return {};
}

loia::Optional<loia::Box<engrave::Document>> open(std::string_view name) {
    const loia::String path = fixture(name);
    EXPECT_FALSE(path.empty()) << name << " is not in the corpus";
    auto document = g_engine->open(path);
    EXPECT_TRUE(document) << name << ": " << document.error().message.c_str();
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

template <typename... Ops>
Batch batch_of(Ops &&...ops) {
    return Batch{loia::Vec<engrave::Op>::of(engrave::Op{loia::forward<Ops>(ops)}...)};
}

template <typename... P>
loia::Vec<engrave::Pitch> pitches_of(P... pitches) {
    return loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitches, loia::nullopt}...);
}

constexpr std::string_view fixture_name = "chordline_path.mscx";

std::string native_source(engrave::Document &document) {
    auto exported = music::export_native_score(engrave::DocumentAccess::context(document), engrave::DocumentAccess::project(document),
                                               "mscx", music::ExportOptions{.standalone_score = true, .transaction_snapshot = true});
    EXPECT_TRUE(exported) << exported.error().message.c_str();
    return exported ? engrave::harness::to_std(*exported) : std::string{};
}

TEST(Checkpoint, RestoresSourceAndIdsBeforeNativeSave) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto before = native_source(**document);
    std::vector<ElementId> ids;
    for (const auto &entry : engrave::live_ids(engrave::harness::master_of(**document))) ids.push_back(entry.id);
    ASSERT_TRUE((*document)->checkpoint("before"));
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE((*document)->edit(batch_of(engrave::InsertMeasures{outline->measures.front().id, 2})));
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
    std::vector<ElementId> restored_ids;
    for (const auto &entry : engrave::live_ids(engrave::harness::master_of(**document))) restored_ids.push_back(entry.id);
    EXPECT_EQ(restored_ids, ids);
    for (const auto *score : engrave::harness::master_of(**document).score_list())
        EXPECT_EQ(score->layout_state.whole_count + score->layout_state.range_count, 0u);
    auto saved = (*document)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(saved->as_span());
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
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

TEST(Checkpoint, LimitRefusalKeepsExistingCheckpoint) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto before = native_source(**document);
    ASSERT_TRUE((*document)->checkpoint("before"));
    auto &state = engrave::DocumentAccess::impl(**document);
    state.checkpoint_byte_limit = 1;
    const auto rejected = (*document)->checkpoint("before");
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, ErrorCode::RESOURCE_LIMIT);
    const auto note = find_id(**document, "Note");
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
}

TEST(Checkpoint, CancelsDuringSerializationAndKeepsOriginalCheckpoint) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto revision = (*document)->revision();
    const auto before = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(before);
    ASSERT_TRUE((*document)->checkpoint("before"));
    int polls = 0;
    const auto rejected = (*document)->checkpoint("before", [&] { return ++polls == 64; });
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, ErrorCode::CANCELLED);
    EXPECT_FALSE(rejected.error().poisoned);
    EXPECT_EQ(polls, 64);
    EXPECT_EQ((*document)->revision(), revision);
    const auto after_cancel = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(after_cancel);
    EXPECT_EQ(*after_cancel, *before);
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{find_id(**document, "Note"), "color", Color{255, 0, 0}})));
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    const auto after_restore = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(after_restore);
    EXPECT_EQ(*after_restore, *before);
}

TEST(Checkpoint, StopsBeforeCompletingAnOversizedCapture) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 48 * 1024);
    auto &state = engrave::DocumentAccess::impl(**document);
    const auto revision = (*document)->revision();
    state.checkpoint_byte_limit = 64 * 1024;
    int limited_polls = 0;
    const auto rejected = (*document)->checkpoint("large", [&] {
        ++limited_polls;
        return false;
    });
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_FALSE(rejected.error().poisoned);
    EXPECT_EQ((*document)->revision(), revision);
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

TEST(Checkpoint, LargeTextCaptureStopsOnLimitAndCancellation) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto added = (*document)->edit(batch_of(engrave::AddText{engrave::RelativePosition{}, "staff", "seed"}));
    ASSERT_TRUE(added && !added->rejection);
    ASSERT_TRUE(added->ops.front().created.front());
    const auto id = *added->ops.front().created.front();
    const auto item = engrave::resolve(engrave::harness::master_of(**document), id);
    ASSERT_TRUE(item && item->object->is_text_base());
    loia::String text = loia::String::repeated('a', 2 * 1024 * 1024);
    for (std::size_t i = 1023; i < text.size(); i += 1024) text[i] = '\n';
    mu::engraving::to_text_base(item->object)->set_xml_text(loia::move(text));

    auto &state = engrave::DocumentAccess::impl(**document);
    state.checkpoint_byte_limit = 64 * 1024;
    int refused_at = 0;
    const auto too_large = (*document)->checkpoint("text", [&] {
        ++refused_at;
        return false;
    });
    ASSERT_FALSE(too_large);
    EXPECT_EQ(too_large.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_TRUE(state.checkpoints.empty());

    state.checkpoint_byte_limit = 8 * 1024 * 1024;
    int polls = 0;
    const auto stopped = (*document)->checkpoint("text", [&] { return ++polls == refused_at + 20; });
    ASSERT_FALSE(stopped);
    EXPECT_EQ(stopped.error().code, ErrorCode::CANCELLED);
    EXPECT_TRUE(state.checkpoints.empty());
    polls = 0;
    ASSERT_TRUE((*document)->checkpoint("text", [&] {
        ++polls;
        return false;
    }));
    EXPECT_GT(polls, refused_at + 100);
}

TEST(Checkpoint, ReplacingANameNearTheLimitReusesItsSpace) {
    auto document = open(fixture_name);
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

TEST(Checkpoint, TempoTimelineCanExhaustTheBudgetBeforeSerialization) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    auto &state = engrave::DocumentAccess::impl(**document);
    state.checkpoint_byte_limit = 64 * 1024;
    mu::engraving::TempoValues tempo;
    for (int tick = 0; tick < 4096; ++tick) tempo.emplace_back(tick, 2.0 + (tick % 2));
    mu::engraving::TempoTimeline timeline;
    timeline.rebuild(tempo, {});
    master.set_tempo_timeline_override(std::move(timeline));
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

TEST(Checkpoint, CompactXmlPreservesWhitespaceInPublicMscx) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const engrave::RelativePosition at{};
    const auto added = (*document)->edit(
        batch_of(engrave::AddText{at, "staff", "  first  line\nsecond  "}, engrave::AddText{at, "lyrics_odd", "  lyric  one\nlyric  two  "},
                 engrave::Add{at, "Harmony", loia::Vec<Prop>::of(Prop{"text", loia::String("no chord")})}));
    ASSERT_TRUE(added && !added->rejection) << (added ? added->rejection->error.message.c_str() : added.error().message.c_str());
    ASSERT_TRUE(added->ops[2].created.front());
    const auto harmony = engrave::resolve(engrave::harness::master_of(**document), *added->ops[2].created.front());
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
    const auto after = (*document)->export_score(mscx);
    ASSERT_TRUE(after);
    EXPECT_EQ(*after, *before);
}

TEST(EditAtomic, CancelledEmptyBatchLeavesTheRevisionUnchanged) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto revision = (*document)->revision();
    for (const auto mode : {engrave::EditMode::Atomic, engrave::EditMode::Prefix}) {
        const auto result = (*document)->edit({}, engrave::EditOptions{.mode = mode, .cancelled = [] { return true; }});
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, ErrorCode::CANCELLED);
        EXPECT_EQ((*document)->revision(), revision);
    }
}

TEST(Checkpoint, RestoresRuntimeTempoForPlayback) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    mu::engraving::TempoTimeline timeline;
    timeline.rebuild(mu::engraving::TempoValues::of(loia::Pair{0, 3.0}), {});
    timeline.set_tempo_multiplier(mu::engraving::BeatsPerSecond(1.5));
    master.set_tempo_timeline_override(timeline);
    ASSERT_TRUE((*document)->checkpoint("tempo"));
    master.set_tempo_timeline_override(loia::nullopt);
    ASSERT_TRUE((*document)->restore_checkpoint("tempo"));
    // Four quarter notes at 4.5 beats per second last eight ninths of a second.
    EXPECT_DOUBLE_EQ(engrave::harness::master_of(**document).tempo_timeline().utick2utime(1920), 8.0 / 9.0);
}

TEST(Checkpoint, InternalRestoreRecoversRevisionWithoutNamedStorage) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &state = engrave::DocumentAccess::impl(**document);
    state.checkpoint_byte_limit = 0;
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    const auto snapshot = state.capture_snapshot();
    ASSERT_TRUE(snapshot) << snapshot.error().message.c_str();
    const auto note = find_id(**document, "Note");
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
    ASSERT_GT((*document)->revision(), revision);
    ASSERT_TRUE(state.restore_snapshot(*snapshot, false));
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(native_source(**document), before);
    const auto missing = (*document)->restore_checkpoint("before");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, ErrorCode::NOT_FOUND);
}

TEST(Checkpoint, PreservesSubToleranceAuthoredOffset) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto note = find_id(**document, "Note");
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "offset", engrave::Point{0.00005, -0.00003}})));
    const auto before = native_source(**document);
    ASSERT_TRUE((*document)->checkpoint("small offset"));
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "offset", engrave::Point{2.0, 3.0}})));
    ASSERT_TRUE((*document)->restore_checkpoint("small offset"));
    EXPECT_EQ(loia::get<engrave::Point>(property(**document, note, "offset")), (engrave::Point{0.00005, -0.00003}));
    EXPECT_EQ(native_source(**document), before);
}

TEST(Checkpoint, RestoresSnapshotAbovePublicImportLimit) {
    auto document = open(fixture_name);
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
    auto &master = engrave::harness::master_of(**document);
    master.meta_tags()["large metadata"] = loia::String(payload.data(), payload.size());
    ASSERT_TRUE((*document)->checkpoint("large"));
    ASSERT_GT(engrave::DocumentAccess::impl(**document).checkpoints.front().snapshot.bytes.size(), 8u * 1024 * 1024);
    master.meta_tags()["large metadata"] = "changed";
    ASSERT_TRUE((*document)->restore_checkpoint("large"));
    EXPECT_TRUE(engrave::harness::to_std(engrave::harness::master_of(**document).meta_tags().at("large metadata")) == payload);
}

TEST(Edit, RepeatedKeySignatureKeepsRevisionAndSource) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    const auto first = outline->measures.front().id;
    ASSERT_TRUE((*document)->edit(batch_of(engrave::SetKeySig{first, 2, loia::nullopt})));
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    ASSERT_TRUE((*document)->edit(batch_of(engrave::SetKeySig{first, 2, loia::nullopt})));
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(native_source(**document), before);
}

TEST(Edit, TupletAcrossNewBarRejectsAndCommitsPrefix) {
    auto document = open("hairpins_and_repeats.mscx");
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    auto *measure = master.first_measure()->next_measure();
    ASSERT_NE(measure, nullptr);
    const auto tick = measure->tick();
    auto *chord = master.find_cr(tick, 0);
    ASSERT_NE(chord, nullptr);
    const auto chord_id = engrave::from_engine(chord->eid());
    ASSERT_TRUE((*document)->edit(batch_of(engrave::AddTuplet{chord_id, chord_id, 3, 2})));
    chord = master.find_cr(tick, 0);
    auto *start = master.find_cr(master.first_measure()->tick(), 0);
    ASSERT_NE(start, nullptr);
    ASSERT_NE(chord, nullptr);
    const auto added = (*document)->edit(
        batch_of(engrave::AddSpanner{"Slur", engrave::from_engine(start->eid()), engrave::from_engine(chord->eid()), {}}));
    ASSERT_TRUE(added) << added.error().message.c_str();
    const auto slur_id = added->ops.front().created.front();
    ASSERT_TRUE(slur_id);
    ASSERT_TRUE(
        (*document)->edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(**document, "Part")})})));
    const auto measure_id = engrave::from_engine(measure->eid());
    const auto note = find_id(**document, "Note");
    ASSERT_TRUE((*document)->checkpoint("prefix"));
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
    const auto prefix = native_source(**document);
    ASSERT_TRUE((*document)->restore_checkpoint("prefix"));
    const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::SetTimeSig{measure_id, {3, 16}},
                                                   SetProperty{note, "color", Color{0, 0, 255}}));
    ASSERT_TRUE(result) << result.error().message.c_str();
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->applied, 1u);
    EXPECT_EQ(result->rejection->op_index, 1u);
    EXPECT_EQ(result->rejection->error.code, ErrorCode::EDIT_REJECTED);
    EXPECT_FALSE(result->rejection->error.poisoned);
    EXPECT_EQ(native_source(**document), prefix);
    EXPECT_TRUE((*document)->page_count());
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{0, 255, 0}})));
}

TEST(Edit, RemovingTimeSigRejectsTupletAcrossRestoredBarBoundary) {
    for (bool at_end : {false, true}) {
        auto document = open("hairpins_and_repeats.mscx");
        ASSERT_TRUE(document);
        auto &master = engrave::harness::master_of(**document);
        ASSERT_TRUE((*document)->edit(batch_of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 16}})));
        auto *measure = master.first_measure()->next_measure()->next_measure();
        ASSERT_NE(measure, nullptr);
        const auto changed = (*document)->edit(batch_of(engrave::SetTimeSig{engrave::from_engine(measure->eid()), {4, 4}}));
        ASSERT_TRUE(changed);
        ASSERT_FALSE(changed->rejection);
        measure = master.first_measure()->next_measure()->next_measure();
        const engrave::SegmentAddress at{
            engrave::from_engine(measure->eid()), 0, 0, {measure->tick().numerator(), measure->tick().denominator()}, "ChordRest"};
        const auto entered = (*document)->edit(batch_of(engrave::EnterNotes{at, {1, 2}, pitches_of(60)}));
        ASSERT_TRUE(entered) << entered.error().message.c_str();
        ASSERT_FALSE(entered->rejection);
        auto *chord = master.find_cr(measure->tick(), 0);
        ASSERT_NE(chord, nullptr);
        const auto chord_id = engrave::from_engine(chord->eid());
        const auto tuplet = (*document)->edit(batch_of(engrave::AddTuplet{chord_id, chord_id, 3, 2}));
        ASSERT_TRUE(tuplet);
        ASSERT_FALSE(tuplet->rejection);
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
        ASSERT_TRUE(result) << result.error().message.c_str();
        ASSERT_TRUE(result->rejection);
        EXPECT_EQ(result->applied, 1u);
        EXPECT_EQ(result->rejection->op_index, 1u);
        EXPECT_EQ(result->rejection->error.code, ErrorCode::EDIT_REJECTED);
        EXPECT_FALSE(result->rejection->error.poisoned);
        EXPECT_EQ(native_source(**document), prefix);
        ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{0, 255, 0}})));
    }
}

TEST(Edit, NonrepresentableRewritePoisonsAndCheckpointRestoresExactBytes) {
    auto document = open("hairpins_and_repeats.mscx");
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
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
    const auto blocked = (*document)->edit({});
    ASSERT_FALSE(blocked);
    EXPECT_EQ(blocked.error().code, ErrorCode::POISONED);
    const auto save = (*document)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_FALSE(save);
    EXPECT_EQ(save.error().code, ErrorCode::POISONED);
    const auto surviving = engrave::resolve(master, *slur_id);
    ASSERT_TRUE(surviving);
    EXPECT_EQ(mu::engraving::to_spanner(surviving->object)->end_element(), nullptr);
    EXPECT_TRUE((*document)->query({.types = loia::Vec<loia::String>::of("Slur")}));
    EXPECT_TRUE((*document)->page_count());
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
}

TEST(EditAtomic, LateRejectionRestoresLinkedIdsRevisionsVersionsAndCheckpoints) {
    auto document = open("linked_parts.mscx");
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    ASSERT_FALSE(master.excerpts().empty());
    auto &excerpt = *master.excerpts().front()->excerpt_score();
    const auto excerpt_id = engrave::from_engine(excerpt.eid());
    const auto notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes);
    const auto linked = std::ranges::find_if(notes->elements, [](const auto &note) { return note.links.size() > 1; });
    ASSERT_NE(linked, notes->elements.end());
    const auto note_id = linked->id;
    const auto links = linked->links;
    const auto style = (*document)->edit(
        batch_of(SetStyle{loia::nullopt, "staffDistance", 9.25}, SetStyle{engrave::ScoreSel{excerpt_id}, "staffDistance", 11.75}));
    ASSERT_TRUE(style && !style->rejection);
    master.set_mscore_version("4.6.3");
    master.set_mscore_revision(170);
    excerpt.set_mscore_version("4.7.0");
    excerpt.set_mscore_revision(195);
    master.restore_source_revisions(9, 4);
    mu::engraving::TempoTimeline timeline;
    timeline.rebuild(mu::engraving::TempoValues::of(loia::Pair{0, 3.0}), {});
    timeline.set_tempo_multiplier(mu::engraving::BeatsPerSecond(1.5));
    master.set_tempo_timeline_override(std::move(timeline));

    const auto before = native_source(**document);
    const engrave::ExportOptions master_xml{.format = engrave::Format::MSCX};
    const engrave::ExportOptions excerpt_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{excerpt_id}};
    const auto public_before = (*document)->export_score(master_xml);
    const auto excerpt_before = (*document)->export_score(excerpt_xml);
    ASSERT_TRUE(public_before && excerpt_before);
    const auto revision = (*document)->revision();
    const auto original_color = property(**document, note_id, "color");
    ASSERT_TRUE((*document)->checkpoint("before"));
    auto &state = engrave::DocumentAccess::impl(**document);
    ASSERT_EQ(state.checkpoints.size(), 1u);
    state.checkpoint_byte_limit = state.checkpoints.front().byte_count;
    const auto checkpoint_bytes = state.checkpoints.front().snapshot.bytes;
    const auto checkpoint_charge = state.checkpoints.front().byte_count;

    const auto result =
        (*document)->edit(batch_of(SetProperty{note_id, "color", Color{255, 0, 0}}, engrave::SetPitch{engrave::OpRef{0, 0}, 65}),
                          engrave::EditOptions{.expected_revision = revision});
    ASSERT_TRUE(result) << result.error().message.c_str();
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->rejection->op_index, 1u);
    EXPECT_EQ(result->rejection->error.code, ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(result->rejection->error.op_index, 1u);
    EXPECT_EQ(result->applied, 0u);
    EXPECT_TRUE(result->ops.empty());
    EXPECT_TRUE(result->created.empty());
    EXPECT_TRUE(result->removed.empty());
    EXPECT_TRUE(result->replaced.empty());
    EXPECT_EQ(result->revision, revision);
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(native_source(**document), before);
    {
        const auto public_after = (*document)->export_score(master_xml);
        const auto excerpt_after = (*document)->export_score(excerpt_xml);
        ASSERT_TRUE(public_after && excerpt_after);
        EXPECT_EQ(*public_after, *public_before);
        EXPECT_EQ(*excerpt_after, *excerpt_before);
    }
    EXPECT_EQ(property(**document, note_id, "color"), original_color);
    for (const auto &id : links) EXPECT_TRUE((*document)->get(id));
    const auto after_notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(after_notes);
    const auto after = std::ranges::find(after_notes->elements, note_id, &engrave::ElementInfo::id);
    ASSERT_NE(after, after_notes->elements.end());
    EXPECT_EQ(after->links, links);
    const auto &restored = engrave::harness::master_of(**document);
    ASSERT_FALSE(restored.excerpts().empty());
    const auto &restored_excerpt = *restored.excerpts().front()->excerpt_score();
    EXPECT_EQ(engrave::from_engine(restored_excerpt.eid()), excerpt_id);
    EXPECT_EQ(restored.source_revision(), 9u);
    EXPECT_EQ(restored.saved_revision(), 4u);
    EXPECT_EQ(restored.mscore_version(), "4.6.3");
    EXPECT_EQ(restored.mscore_revision(), 170);
    EXPECT_EQ(restored_excerpt.mscore_version(), "4.7.0");
    EXPECT_EQ(restored_excerpt.mscore_revision(), 195);
    EXPECT_DOUBLE_EQ(restored.tempo_timeline().utick2utime(1920), 8.0 / 9.0);
    ASSERT_EQ(state.checkpoints.size(), 1u);
    EXPECT_EQ(state.checkpoints.front().name, "before");
    EXPECT_EQ(state.checkpoints.front().byte_count, checkpoint_charge);
    EXPECT_EQ(state.checkpoints.front().snapshot.bytes, checkpoint_bytes);

    const auto committed = (*document)->edit(batch_of(SetProperty{note_id, "color", Color{0, 0, 255}}), engrave::EditOptions{});
    ASSERT_TRUE(committed) << committed.error().message.c_str();
    EXPECT_FALSE(committed->rejection);
    EXPECT_EQ(committed->applied, 1u);
    EXPECT_EQ((*document)->revision(), revision + 1);
    EXPECT_EQ(property(**document, note_id, "color"), (engrave::Value{Color{0, 0, 255}}));
    ASSERT_TRUE((*document)->restore_checkpoint("before"));
    EXPECT_EQ(native_source(**document), before);
    {
        const auto public_restored = (*document)->export_score(master_xml);
        const auto excerpt_restored = (*document)->export_score(excerpt_xml);
        ASSERT_TRUE(public_restored && excerpt_restored);
        EXPECT_EQ(*public_restored, *public_before);
        EXPECT_EQ(*excerpt_restored, *excerpt_before);
    }
}

TEST(EditAtomic, CancelsBeforeCapturingOrApplyingEdits) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    const auto measure_count = outline->measures.size();
    const auto revision = (*document)->revision();
    int polls = 0;
    const Batch batch = batch_of(engrave::InsertMeasures{outline->measures.front().id, 1});
    const auto rejected = (*document)->edit(batch, engrave::EditOptions{.cancelled = [&] {
                                                ++polls;
                                                return true;
                                            }});
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, ErrorCode::CANCELLED);
    EXPECT_EQ(rejected.error().message, "edit cancelled");
    EXPECT_FALSE(rejected.error().poisoned);
    EXPECT_EQ(polls, 1);
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ((*document)->outline()->measures.size(), measure_count);
    ASSERT_TRUE((*document)->edit(batch, engrave::EditOptions{}));
    EXPECT_EQ((*document)->revision(), revision + 1);
    EXPECT_EQ((*document)->outline()->measures.size(), measure_count + 1);
}

TEST(EditAtomic, RestoresAfterRejectionDuringMeasureRewrite) {
    auto document = open("hairpins_and_repeats.mscx");
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    auto *first = master.first_measure();
    auto *second = first->next_measure();
    const auto measure_id = engrave::from_engine(second->eid());
    const auto slur = (*document)->edit(batch_of(engrave::AddSpanner{"Slur",
                                                                     engrave::from_engine(master.find_cr(first->tick(), 0)->eid()),
                                                                     engrave::from_engine(master.find_cr(second->tick(), 0)->eid()),
                                                                     {}}));
    ASSERT_TRUE(slur);
    ASSERT_EQ(slur->applied, 1u);
    const auto slur_id = *slur->ops.front().created.front();
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();

    const auto result = (*document)->edit(batch_of(engrave::SetTimeSig{measure_id, {1, 5}}), engrave::EditOptions{});
    ASSERT_TRUE(result) << result.error().message.c_str();
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->rejection->op_index, 0u);
    EXPECT_FALSE(result->rejection->error.poisoned);
    EXPECT_EQ(result->applied, 0u);
    EXPECT_EQ((*document)->revision(), revision);
    const auto restored = engrave::resolve(engrave::harness::master_of(**document), slur_id);
    ASSERT_TRUE(restored);
    const auto *endpoint = mu::engraving::to_spanner(restored->object)->end_element();
    ASSERT_NE(endpoint, nullptr);
    EXPECT_EQ(endpoint->tick(), (mu::engraving::Fraction{1, 1}));
    EXPECT_EQ(native_source(**document), before);
}

TEST(EditAtomic, RestoresAfterCommitThrows) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    constexpr auto exhausted = loia::max_value<std::uint64_t>();
    engrave::harness::master_of(**document).restore_source_revisions(exhausted, 10);
    const auto before = native_source(**document);
    const auto revision = (*document)->revision();
    const auto note = find_id(**document, "Note");
    const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}), engrave::EditOptions{});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ErrorCode::EDIT_REJECTED);
    EXPECT_FALSE(result.error().op_index);
    EXPECT_FALSE(result.error().poisoned);
    EXPECT_TRUE(result.error().applied_ops.empty());
    EXPECT_EQ((*document)->revision(), revision);
    const auto &restored = engrave::harness::master_of(**document);
    EXPECT_EQ(restored.source_revision(), exhausted);
    EXPECT_EQ(restored.saved_revision(), 10u);
    EXPECT_EQ(native_source(**document), before);
}

TEST(EditAtomic, StructuralRollbackAndCommitShareLargeMetaTagsCowWithoutXml) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    const auto measure_count = outline->measures.size();
    // 14 MiB of '&' would expand to 70 MiB of XML (above the 64 MiB ZIP entry limit);
    // ScoreCheckpoint shares meta_tags_ via O(1) COW with zero XML serialization.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    const char *const orig_data_ptr = static_cast<const mu::engraving::Score &>(master).meta_tags().at("large metadata").data();
    const auto revision = (*document)->revision();
    const auto source_revision = master.source_revision();
    const auto rejected = (*document)->edit(
        batch_of(engrave::InsertMeasures{outline->measures.front().id, 1}, SetProperty{engrave::OpRef{0, 99}, "color", Color{0, 0, 0}}),
        engrave::EditOptions{});
    ASSERT_TRUE(rejected) << rejected.error().message.c_str();
    ASSERT_TRUE(rejected->rejection);
    EXPECT_EQ(rejected->rejection->op_index, 1u);
    EXPECT_FALSE(rejected->rejection->error.poisoned);
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(master.source_revision(), source_revision);
    EXPECT_EQ((*document)->outline()->measures.size(), measure_count);
    EXPECT_EQ(static_cast<const mu::engraving::Score &>(master).meta_tags().at("large metadata").data(), orig_data_ptr);

    const auto committed = (*document)->edit(batch_of(engrave::InsertMeasures{outline->measures.front().id, 1}), engrave::EditOptions{});
    ASSERT_TRUE(committed) << committed.error().message.c_str();
    EXPECT_FALSE(committed->rejection);
    EXPECT_EQ((*document)->revision(), revision + 1);
    EXPECT_EQ((*document)->outline()->measures.size(), measure_count + 1);
    EXPECT_EQ(static_cast<const mu::engraving::Score &>(master).meta_tags().at("large metadata").data(), orig_data_ptr);
}

TEST(EditAtomic, DeltaRollbackRestoresLinkedPropertiesStyleAndBreakWithoutSnapshot) {
    auto document = open("linked_parts.mscx");
    ASSERT_TRUE(document);
    auto &master = engrave::harness::master_of(**document);
    ASSERT_FALSE(master.excerpts().empty());
    auto &excerpt = *master.excerpts().front()->excerpt_score();
    const auto excerpt_id = engrave::from_engine(excerpt.eid());
    const auto notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes);
    const auto linked = std::ranges::find_if(notes->elements, [](const auto &note) { return note.links.size() > 1; });
    ASSERT_NE(linked, notes->elements.end());
    const auto note_id = linked->id;
    const auto first_measure_id = engrave::from_engine(master.first_measure()->eid());

    const auto before = native_source(**document);
    const engrave::ExportOptions master_xml{.format = engrave::Format::MSCX};
    const engrave::ExportOptions excerpt_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{excerpt_id}};
    const auto public_before = (*document)->export_score(master_xml);
    const auto excerpt_before = (*document)->export_score(excerpt_xml);
    ASSERT_TRUE(public_before && excerpt_before);
    const auto revision = (*document)->revision();
    const auto source_revision = master.source_revision();
    const auto original_color = property(**document, note_id, "color");

    // Mutates linked note color, master & excerpt styles, and adds a line break before failing on OpRef.
    const auto rejected = (*document)->edit(
        batch_of(SetProperty{note_id, "color", Color{255, 0, 0}}, SetStyle{loia::nullopt, "staffDistance", 13.5},
                 SetStyle{engrave::ScoreSel{excerpt_id}, "staffDistance", 15.25}, engrave::SetLayoutBreak{first_measure_id, "line", true},
                 SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 255, 0}}),
        engrave::EditOptions{.expected_revision = revision});
    ASSERT_TRUE(rejected) << rejected.error().message.c_str();
    ASSERT_TRUE(rejected->rejection);
    EXPECT_EQ(rejected->rejection->op_index, 4u);
    EXPECT_FALSE(rejected->rejection->error.poisoned);
    EXPECT_EQ(rejected->applied, 0u);
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(master.source_revision(), source_revision);
    EXPECT_FALSE(master.normalize_state.dirty);
    EXPECT_EQ(property(**document, note_id, "color"), original_color);
    EXPECT_EQ(native_source(**document), before);
    {
        const auto public_after = (*document)->export_score(master_xml);
        const auto excerpt_after = (*document)->export_score(excerpt_xml);
        ASSERT_TRUE(public_after && excerpt_after);
        EXPECT_EQ(*public_after, *public_before);
        EXPECT_EQ(*excerpt_after, *excerpt_before);
    }

    // Leaf delta edits succeed and roll back even when XML metadata exceeds the 64 MiB snapshot entry limit.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    const auto committed = (*document)->edit(
        batch_of(SetProperty{note_id, "color", Color{0, 0, 255}}, SetStyle{loia::nullopt, "staffDistance", 12.0}), engrave::EditOptions{});
    ASSERT_TRUE(committed) << committed.error().message.c_str();
    EXPECT_FALSE(committed->rejection);
    EXPECT_EQ(committed->applied, 2u);
    EXPECT_EQ((*document)->revision(), revision + 1);
    EXPECT_EQ(property(**document, note_id, "color"), (engrave::Value{Color{0, 0, 255}}));

    const auto reset_rejected =
        (*document)->edit(batch_of(engrave::ResetProperty{note_id, "color"}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}),
                          engrave::EditOptions{});
    ASSERT_TRUE(reset_rejected) << reset_rejected.error().message.c_str();
    ASSERT_TRUE(reset_rejected->rejection);
    EXPECT_EQ((*document)->revision(), revision + 1);
    EXPECT_EQ(property(**document, note_id, "color"), (engrave::Value{Color{0, 0, 255}}));
}

TEST(EditAtomic, TextBaseRichTextAndFrameColorRollbackPreserveExactSource) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    ASSERT_TRUE(
        (*made)->edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::AddText{beat_one, "staff", "seed"})));
    const auto exported = (*made)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(exported) << exported.error().message.c_str();
    std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
    const std::string needle = "<text>seed</text>";
    const auto pos = xml.find(needle);
    ASSERT_NE(pos, std::string::npos);
    xml.replace(pos, needle.size(), "<text><b>Hello</b> <font size=\"14\"/>world</text>");

    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    const auto texts = document.query({.types = loia::Vec<loia::String>::of("StaffText")});
    ASSERT_TRUE(texts && texts->elements.size() == 1u);
    const auto text_id = texts->elements.front().id;

    const auto before = native_source(document);
    EXPECT_NE(before.find("<b>Hello</b>"), std::string::npos);
    EXPECT_NE(before.find("<font size=\"14\"/>world"), std::string::npos);

    for (const engrave::Op &op : std::array<engrave::Op, 3>{
             engrave::Op{ResetProperty{text_id, "FONT_SIZE"}},
             engrave::Op{ResetProperty{text_id, "fontStyle"}},
             engrave::Op{SetProperty{text_id, "FONT_SIZE", 18.0}},
         }) {
        const auto rejected =
            document.edit(batch_of(op, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}), engrave::EditOptions{});
        ASSERT_TRUE(rejected) << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection);
        EXPECT_EQ(rejected->rejection->op_index, 1u);
        EXPECT_FALSE(rejected->rejection->error.poisoned);
        EXPECT_EQ(native_source(document), before);
    }

    const Color color_a{10, 20, 30};
    const Color color_b{200, 50, 60};
    ASSERT_TRUE(document.edit(batch_of(SetProperty{text_id, "color", color_a}, SetProperty{text_id, "frameFgColor", color_b})));
    const auto before_colors = native_source(document);
    const auto rejected_color =
        document.edit(batch_of(SetProperty{text_id, "color", color_b}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}),
                      engrave::EditOptions{});
    ASSERT_TRUE(rejected_color) << rejected_color.error().message.c_str();
    ASSERT_TRUE(rejected_color->rejection);
    EXPECT_EQ(rejected_color->rejection->op_index, 1u);
    EXPECT_EQ(property(document, text_id, "color"), engrave::Value{color_a});
    EXPECT_EQ(property(document, text_id, "frameFgColor"), engrave::Value{color_b});
    EXPECT_EQ(native_source(document), before_colors);
}

TEST(EditAtomic, NoteHeadGroupRollbackPreservesDeadNoteFlag) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    ASSERT_TRUE((*made)->edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)})));
    const auto exported = (*made)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(exported) << exported.error().message.c_str();
    std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
    const auto close_note = xml.find("</Note>");
    ASSERT_NE(close_note, std::string::npos);
    xml.insert(close_note, "<dead>1</dead>");

    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    const auto notes = document.query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes && notes->elements.size() == 1u);
    const auto note_id = notes->elements.front().id;

    const auto before = native_source(document);
    ASSERT_NE(before.find("<dead>1</dead>"), std::string::npos);
    EXPECT_EQ(property(document, note_id, "head"), engrave::Value{engrave::Enum{"normal"}});

    const auto rejected = document.edit(
        batch_of(SetProperty{note_id, "head", engrave::Enum{"diamond"}}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}),
        engrave::EditOptions{});
    ASSERT_TRUE(rejected) << rejected.error().message.c_str();
    ASSERT_TRUE(rejected->rejection);
    EXPECT_EQ(rejected->rejection->op_index, 1u);
    EXPECT_FALSE(rejected->rejection->error.poisoned);
    EXPECT_EQ(native_source(document), before);
}

TEST(EditAtomic, StyleRollbackClearsUnsetMaskTiesFor470Export) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition beat_two{engrave::MeasureIndex{0}, 0, 0, {1, 4}};
    ASSERT_TRUE(document.edit(
        batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::EnterNotes{beat_two, {1, 4}, pitches_of(60)})));
    const auto notes = document.query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes && notes->elements.size() == 2u);
    ASSERT_TRUE(document.edit(batch_of(engrave::AddTie{notes->elements[0].id, notes->elements[1].id})));

    auto &master = engrave::harness::master_of(document);
    ASSERT_FALSE(master.style().has_explicit_value(mu::engraving::Sid::MASK_TIES));
    master.style().clear(mu::engraving::Sid::STAFF_DISTANCE);
    ASSERT_FALSE(master.style().has_explicit_value(mu::engraving::Sid::STAFF_DISTANCE));
    const double expected_staff_dist_abs = master.style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val() * master.style().spatium();
    EXPECT_DOUBLE_EQ(master.style().style_absolute(mu::engraving::Sid::STAFF_DISTANCE), expected_staff_dist_abs);

    const auto before = native_source(document);
    const auto rejected = document.edit(batch_of(SetStyle{loia::nullopt, "maskTies", true}, SetStyle{loia::nullopt, "staffDistance", 13.5},
                                                 SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}),
                                        engrave::EditOptions{});
    ASSERT_TRUE(rejected) << rejected.error().message.c_str();
    ASSERT_TRUE(rejected->rejection);
    EXPECT_EQ(rejected->rejection->op_index, 2u);
    EXPECT_FALSE(rejected->rejection->error.poisoned);
    EXPECT_FALSE(master.style().has_explicit_value(mu::engraving::Sid::MASK_TIES));
    EXPECT_FALSE(master.style().has_explicit_value(mu::engraving::Sid::STAFF_DISTANCE));
    EXPECT_DOUBLE_EQ(master.style().style_absolute(mu::engraving::Sid::STAFF_DISTANCE), expected_staff_dist_abs);
    EXPECT_EQ(native_source(document), before);

    const auto exported470 = document.export_score_with_warnings({.format = engrave::Format::MSCX, .native_version = "4.70"});
    ASSERT_TRUE(exported470) << exported470.error().message.c_str();
    EXPECT_TRUE(exported470->warnings.empty());
}

TEST(EditAtomic, DeltaEligiblePidSweepRestoresExactSourceWithoutSnapshot) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition beat_two{engrave::MeasureIndex{0}, 0, 0, {1, 4}};
    ASSERT_TRUE(document.edit(
        batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(66)}, engrave::EnterNotes{beat_two, {1, 4}, pitches_of(60)})));
    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord")});
    ASSERT_TRUE(chords && chords->elements.size() == 2u);
    const auto chord0_id = chords->elements[0].id;
    const auto chord1_id = chords->elements[1].id;
    ASSERT_TRUE(document.edit(
        batch_of(engrave::Add{chord0_id, "Articulation", loia::Vec<Prop>::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
                 engrave::AddSpanner{"TextLine", chord0_id, chord1_id, {}})));

    const auto notes = document.query({.types = loia::Vec<loia::String>::of("Note")});
    const auto accidentals = document.query({.types = loia::Vec<loia::String>::of("Accidental")});
    const auto articulations = document.query({.types = loia::Vec<loia::String>::of("Articulation")});
    const auto text_lines = document.query({.types = loia::Vec<loia::String>::of("TextLine")});
    ASSERT_TRUE(notes && !notes->elements.empty());
    ASSERT_TRUE(accidentals && !accidentals->elements.empty());
    ASSERT_TRUE(articulations && !articulations->elements.empty());
    ASSERT_TRUE(text_lines && !text_lines->elements.empty());
    const auto note_id = notes->elements.front().id;
    const auto acc_id = accidentals->elements.front().id;
    const auto artic_id = articulations->elements.front().id;
    const auto line_id = text_lines->elements.front().id;

    struct Case {
        ElementId target;
        const char *prop;
        engrave::Value value;
    };

    const std::array<Case, 18> cases{{
        {note_id, "color", Color{255, 0, 0}},
        {note_id, "offset", engrave::Point{0.5, -0.25}},
        {artic_id, "autoplace", false},
        {artic_id, "minDistance", 1.25},
        {note_id, "z", std::int64_t{4200}},
        {line_id, "lineWidth", 0.35},
        {line_id, "lineStyle", engrave::Enum{"dashed"}},
        {line_id, "dashLineLength", 6.0},
        {line_id, "dashGapLength", 4.0},
        {chord0_id, "StemDirection", engrave::Enum{"down"}},
        {note_id, "headType", engrave::Enum{"half"}},
        {note_id, "mirror", engrave::Enum{"right"}},
        {note_id, "dotPosition", engrave::Enum{"up"}},
        {acc_id, "bracket", std::int64_t{1}},
        {note_id, "small", true},
        {chord0_id, "noStem", true},
        {artic_id, "direction", engrave::Enum{"up"}},
        {line_id, "placement", engrave::Enum{"below"}},
    }};

    auto &master = engrave::harness::master_of(document);
    const auto before = native_source(document);
    for (const auto &c : cases) {
        const auto rejected =
            document.edit(batch_of(SetProperty{c.target, c.prop, c.value}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}),
                          engrave::EditOptions{});
        ASSERT_TRUE(rejected) << c.prop << ": " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << c.prop;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << c.prop;
        EXPECT_FALSE(rejected->rejection->error.poisoned) << c.prop;
        EXPECT_EQ(rejected->applied, 0u) << c.prop;
        EXPECT_FALSE(master.normalize_state.dirty) << c.prop;
        EXPECT_EQ(native_source(document), before) << c.prop;
    }

    // Exceeding the 64 MiB snapshot entry limit confirms every case uses EditDeltaLog, not RollbackSnapshot.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    for (const auto &c : cases) {
        const auto rejected =
            document.edit(batch_of(SetProperty{c.target, c.prop, c.value}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}),
                          engrave::EditOptions{});
        ASSERT_TRUE(rejected) << c.prop << " fell back to snapshot: " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << c.prop;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << c.prop;
        EXPECT_FALSE(rejected->rejection->error.poisoned) << c.prop;
    }
}

TEST(EditAtomic, WidenedSingleFieldPidsAndExclusionsUseExpectedRollbackPath) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition beat_one_and{engrave::MeasureIndex{0}, 0, 0, {1, 8}};
    ASSERT_TRUE(document.edit(
        batch_of(engrave::EnterNotes{beat_one, {1, 8}, pitches_of(66)}, engrave::EnterNotes{beat_one_and, {1, 8}, pitches_of(60)})));
    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord")});
    ASSERT_TRUE(chords && chords->elements.size() == 2u);
    const auto chord0_id = chords->elements[0].id;
    const auto chord1_id = chords->elements[1].id;
    ASSERT_TRUE(document.edit(
        batch_of(engrave::AddGraceChord{chord0_id, engrave::GraceEntry{engrave::GraceKind::Acciaccatura, {1, 8}, pitches_of(67)}},
                 engrave::Add{chord0_id, "Articulation", loia::Vec<Prop>::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
                 engrave::AddSpanner{"TextLine", chord0_id, chord1_id, {}})));

    const auto all_chords = document.query({.types = loia::Vec<loia::String>::of("Chord")});
    const auto notes = document.query({.types = loia::Vec<loia::String>::of("Note")});
    const auto articulations = document.query({.types = loia::Vec<loia::String>::of("Articulation")});
    const auto text_lines = document.query({.types = loia::Vec<loia::String>::of("TextLine")});
    ASSERT_TRUE(all_chords && all_chords->elements.size() == 3u);
    ASSERT_TRUE(notes && notes->elements.size() >= 2u);
    ASSERT_TRUE(articulations && articulations->elements.size() == 1u);
    ASSERT_TRUE(text_lines && text_lines->elements.size() == 1u);

    auto grace_it = std::ranges::find_if(all_chords->elements, [&](const auto &c) { return c.id != chord0_id && c.id != chord1_id; });
    ASSERT_NE(grace_it, all_chords->elements.end());
    const auto grace_chord_id = grace_it->id;
    const auto note_id = notes->elements.front().id;
    const auto artic_id = articulations->elements.front().id;
    const auto line_id = text_lines->elements.front().id;
    const auto first_measure_id = engrave::from_engine(engrave::harness::master_of(document).first_measure()->eid());

    struct Case {
        ElementId target;
        const char *prop;
        engrave::Value value;
    };

    const std::array<Case, 20> cases{{
        {line_id, "sizeIsSpatiumDependent", false},
        {note_id, "excludeVerticalAlign", true},
        {note_id, "ghost", true},
        {note_id, "tuning", 12.5},
        {note_id, "velocity", std::int64_t{96}},
        {note_id, "veloType", engrave::Enum{"offset"}},
        {note_id, "play", false},
        {note_id, "fixed", true},
        {note_id, "fixedLine", std::int64_t{3}},
        {note_id, "headScheme", engrave::Enum{"name-pitch"}},
        {note_id, "centOffset", 50.0},
        {note_id, "hideGeneratedParentheses", true},
        {chord1_id, "BeamMode", engrave::Enum{"begin"}},
        {grace_chord_id, "showStemSlash", false},
        {chord0_id, "combineVoice", engrave::Enum{"on"}},
        {artic_id, "anchor", std::int64_t{2}},
        {artic_id, "ornamentStyle", engrave::Enum{"baroque"}},
        {line_id, "diagonal", true},
        {line_id, "lineVisible", false},
        {note_id, "visible", false},
    }};

    auto &master = engrave::harness::master_of(document);
    const auto before = native_source(document);
    for (const auto &c : cases) {
        const auto rejected =
            document.edit(batch_of(SetProperty{c.target, c.prop, c.value}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}),
                          engrave::EditOptions{});
        ASSERT_TRUE(rejected) << c.prop << ": " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << c.prop;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << c.prop;
        EXPECT_FALSE(rejected->rejection->error.poisoned) << c.prop;
        EXPECT_FALSE(master.normalize_state.dirty) << c.prop;
        EXPECT_EQ(native_source(document), before) << c.prop;
    }

    // Commit non-default values, then verify ResetProperty rollback restores exact pre-batch MSCX.
    ASSERT_TRUE(
        document.edit(batch_of(SetProperty{note_id, "ghost", true}, SetProperty{note_id, "visible", false},
                               SetProperty{line_id, "lineVisible", false}, SetProperty{chord1_id, "BeamMode", engrave::Enum{"begin"}})));
    const auto before_reset = native_source(document);
    const std::array<std::pair<ElementId, const char *>, 4> reset_cases{{
        {note_id, "ghost"},
        {note_id, "visible"},
        {line_id, "lineVisible"},
        {chord1_id, "BeamMode"},
    }};
    for (const auto &[target, prop] : reset_cases) {
        const auto rejected = document.edit(
            batch_of(ResetProperty{target, prop}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}), engrave::EditOptions{});
        ASSERT_TRUE(rejected) << "reset " << prop << ": " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << prop;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << prop;
        EXPECT_EQ(native_source(document), before_reset) << prop;
    }

    // Exceeding the 64 MiB snapshot budget proves every widened PID uses EditDeltaLog and excluded ops fall back to RollbackSnapshot.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    for (const auto &c : cases) {
        const auto rejected =
            document.edit(batch_of(SetProperty{c.target, c.prop, c.value}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}),
                          engrave::EditOptions{});
        ASSERT_TRUE(rejected) << c.prop << " fell back to snapshot: " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << c.prop;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << c.prop;
    }
    for (const auto &[target, prop] : reset_cases) {
        const auto rejected = document.edit(
            batch_of(ResetProperty{target, prop}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}), engrave::EditOptions{});
        ASSERT_TRUE(rejected) << "reset " << prop << " fell back to snapshot: " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << prop;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << prop;
    }

    // Fan-out properties and structural ops also roll back in-memory under 14 MiB metadata via ScoreCheckpoint.
    const std::array<std::pair<const char *, engrave::Batch>, 7> fanout_batches{{
        {"Chord visible", batch_of(SetProperty{chord0_id, "visible", false}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
        {"Chord play", batch_of(SetProperty{chord0_id, "play", false}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
        {"Chord color",
         batch_of(SetProperty{chord0_id, "color", Color{10, 20, 30}}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
        {"Note head",
         batch_of(SetProperty{note_id, "head", engrave::Enum{"diamond"}}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
        {"Note dead", batch_of(SetProperty{note_id, "dead", true}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
        {"Remove", batch_of(engrave::Remove{artic_id}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
        {"SetPitch + SetLayoutBreak", batch_of(engrave::SetPitch{note_id, 62}, engrave::SetLayoutBreak{first_measure_id, "line", true},
                                               SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}})},
    }};
    for (const auto &[label, batch] : fanout_batches) {
        const auto res = document.edit(batch, engrave::EditOptions{});
        ASSERT_TRUE(res) << label << ": " << res.error().message.c_str();
        ASSERT_TRUE(res->rejection) << label;
        EXPECT_EQ(res->rejection->op_index, batch.ops.size() - 1) << label;
        EXPECT_FALSE(res->rejection->error.poisoned) << label;
    }
    master.meta_tags().erase("large metadata");
    EXPECT_EQ(native_source(document), before_reset);
}

TEST(EditAtomic, TextBaseLinkedFormattingAndColorCouplingUseDeltaLog) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    ASSERT_TRUE(
        (*made)->edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::AddText{beat_one, "staff", "seed"})));
    const auto exported = (*made)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(exported) << exported.error().message.c_str();
    std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
    const std::string needle = "<text>seed</text>";
    const auto pos = xml.find(needle);
    ASSERT_NE(pos, std::string::npos);
    xml.replace(pos, needle.size(), "<text><b>Hello</b> <font size=\"14\"/>world</text>");

    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    ASSERT_TRUE(document.edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(document, "Part")})},
                                       engrave::Add{beat_one, "Dynamic", loia::Vec<Prop>::of(Prop{"text", loia::String("f")})},
                                       engrave::Add{beat_one, "Harmony", loia::Vec<Prop>::of(Prop{"text", loia::String("C")})},
                                       engrave::AddText{beat_one, "tempo", "Allegro"})));

    auto &master = engrave::harness::master_of(document);
    ASSERT_EQ(master.excerpts().size(), 1u);
    const auto excerpt_id = engrave::from_engine(master.excerpts().front()->excerpt_score()->eid());
    const auto master_texts = document.query({.types = loia::Vec<loia::String>::of("StaffText")});
    const auto excerpt_texts = document.query({.score = engrave::ScoreSel{excerpt_id}, .types = loia::Vec<loia::String>::of("StaffText")});
    const auto dynamics = document.query({.types = loia::Vec<loia::String>::of("Dynamic")});
    const auto harmonies = document.query({.types = loia::Vec<loia::String>::of("Harmony")});
    const auto tempos = document.query({.types = loia::Vec<loia::String>::of("Tempo")});
    ASSERT_TRUE(master_texts && master_texts->elements.size() == 1u);
    ASSERT_TRUE(excerpt_texts && excerpt_texts->elements.size() == 1u);
    ASSERT_TRUE(dynamics && dynamics->elements.size() == 1u);
    ASSERT_TRUE(harmonies && harmonies->elements.size() == 1u);
    ASSERT_TRUE(tempos && tempos->elements.size() == 1u);

    const auto text_id = master_texts->elements.front().id;
    const auto excerpt_text_id = excerpt_texts->elements.front().id;
    const engrave::ExportOptions master_xml{.format = engrave::Format::MSCX};
    const engrave::ExportOptions excerpt_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{excerpt_id}};

    const auto before_master = native_source(document);
    const auto before_public_master = document.export_score(master_xml);
    const auto before_public_excerpt = document.export_score(excerpt_xml);
    ASSERT_TRUE(before_public_master && before_public_excerpt);

    const std::array<std::pair<const char *, engrave::Op>, 21> text_ops{{
        {"text master", SetProperty{text_id, "text", loia::String("Updated")}},
        {"text excerpt", SetProperty{excerpt_text_id, "text", loia::String("Part only")}},
        {"family", SetProperty{text_id, "family", loia::String("Leland")}},
        {"FONT_SIZE set", SetProperty{text_id, "FONT_SIZE", 18.0}},
        {"FONT_SIZE reset", ResetProperty{text_id, "FONT_SIZE"}},
        {"fontStyle set", SetProperty{text_id, "fontStyle", std::int64_t{3}}},
        {"fontStyle reset", ResetProperty{text_id, "fontStyle"}},
        {"family reset", ResetProperty{text_id, "family"}},
        {"textLineSpacing", SetProperty{text_id, "textLineSpacing", 1.5}},
        {"align", SetProperty{text_id, "align", engrave::Enum{"center,baseline"}}},
        {"position", SetProperty{text_id, "position", engrave::Enum{"center"}}},
        {"frameType", SetProperty{text_id, "frameType", std::int64_t{1}}},
        {"frameWidth", SetProperty{text_id, "frameWidth", 0.25}},
        {"framePadding", SetProperty{text_id, "framePadding", 0.4}},
        {"frameRound", SetProperty{text_id, "frameRound", 2.0}},
        {"frameFgColor", SetProperty{text_id, "frameFgColor", Color{10, 80, 160}}},
        {"frameBgColor", SetProperty{text_id, "frameBgColor", Color{240, 240, 200}}},
        {"centerBetweenStaves", SetProperty{text_id, "centerBetweenStaves", engrave::Enum{"on"}}},
        {"color coupled", SetProperty{text_id, "color", Color{220, 30, 40}}},
        {"offset excerpt", SetProperty{excerpt_text_id, "offset", engrave::Point{1.0, -0.5}}},
        {"visible", SetProperty{text_id, "visible", false}},
    }};

    for (const auto &[label, op] : text_ops) {
        const auto rejected =
            document.edit(batch_of(op, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}), engrave::EditOptions{});
        ASSERT_TRUE(rejected) << label << ": " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << label;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << label;
        EXPECT_FALSE(rejected->rejection->error.poisoned) << label;
        EXPECT_EQ(native_source(document), before_master) << label;
        const auto after_m = document.export_score(master_xml);
        const auto after_e = document.export_score(excerpt_xml);
        ASSERT_TRUE(after_m && after_e) << label;
        EXPECT_EQ(*after_m, *before_public_master) << label;
        EXPECT_EQ(*after_e, *before_public_excerpt) << label;
    }

    // Verify color/frameFgColor decoupling rollback under delta log (when color is set equal to frameFgColor).
    const Color color_a{10, 20, 30};
    const Color color_b{200, 50, 60};
    ASSERT_TRUE(document.edit(batch_of(SetProperty{text_id, "color", color_a}, SetProperty{text_id, "frameFgColor", color_b})));
    const auto before_decoupled = native_source(document);
    const auto before_decoupled_excerpt = document.export_score(excerpt_xml);
    ASSERT_TRUE(before_decoupled_excerpt);

    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    for (const auto &[label, op] : text_ops) {
        const auto rejected =
            document.edit(batch_of(op, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}), engrave::EditOptions{});
        ASSERT_TRUE(rejected) << label << " fell back to snapshot: " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << label;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << label;
    }
    {
        const auto rejected =
            document.edit(batch_of(SetProperty{text_id, "color", color_b}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}}),
                          engrave::EditOptions{});
        ASSERT_TRUE(rejected) << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection);
        EXPECT_EQ(property(document, text_id, "color"), engrave::Value{color_a});
        EXPECT_EQ(property(document, text_id, "frameFgColor"), engrave::Value{color_b});
        EXPECT_EQ(property(document, excerpt_text_id, "color"), engrave::Value{color_a});
        EXPECT_EQ(property(document, excerpt_text_id, "frameFgColor"), engrave::Value{color_b});
    }
    master.meta_tags().erase("large metadata");
    EXPECT_EQ(native_source(document), before_decoupled);
    {
        const auto after_e = document.export_score(excerpt_xml);
        ASSERT_TRUE(after_e);
        EXPECT_EQ(*after_e, *before_decoupled_excerpt);
    }

    // Additional TextBase subclasses and text PIDs also roll back in-memory under 14 MiB metadata via ScoreCheckpoint.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    const std::array<std::pair<const char *, engrave::Batch>, 6> extra_text_batches{{
        {"Dynamic text", batch_of(SetProperty{dynamics->elements.front().id, "color", Color{1, 2, 3}},
                                  SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}})},
        {"Harmony text", batch_of(SetProperty{harmonies->elements.front().id, "color", Color{1, 2, 3}},
                                  SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}})},
        {"Tempo text", batch_of(SetProperty{tempos->elements.front().id, "color", Color{1, 2, 3}},
                                SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}})},
        {"TEXT_STYLE",
         batch_of(SetProperty{text_id, "style", engrave::Enum{"expression"}}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}})},
        {"TEXT_SCRIPT_ALIGN",
         batch_of(SetProperty{text_id, "TEXT_SCRIPT_ALIGN", std::int64_t{1}}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}})},
        {"TEXT_LINKED_TO_MASTER",
         batch_of(SetProperty{excerpt_text_id, "textLinkedToMaster", false}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 0, 0}})},
    }};
    for (const auto &[label, batch] : extra_text_batches) {
        const auto res = document.edit(batch, engrave::EditOptions{});
        ASSERT_TRUE(res) << label << ": " << res.error().message.c_str();
        ASSERT_TRUE(res->rejection) << label;
        EXPECT_EQ(res->rejection->op_index, 1u) << label;
        EXPECT_FALSE(res->rejection->error.poisoned) << label;
    }
    master.meta_tags().erase("large metadata");
    EXPECT_EQ(native_source(document), before_decoupled);
}

TEST(EditAtomic, SetPitchDeltaRollbackRestoresMasterAndTransposedExcerpt) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    ASSERT_TRUE(document.edit(batch_of(engrave::AddPart{"horn"})));
    const engrave::RelativePosition horn_b1{engrave::MeasureIndex{0}, 1, 0, {0, 1}};
    const engrave::RelativePosition horn_b2{engrave::MeasureIndex{0}, 1, 0, {1, 4}};
    ASSERT_TRUE(document.edit(
        batch_of(engrave::EnterNotes{horn_b1, {1, 4}, pitches_of(60)}, engrave::EnterNotes{horn_b2, {1, 4}, pitches_of(65)})));
    auto &master = engrave::harness::master_of(document);
    ASSERT_EQ(master.parts().size(), 2u);
    const auto horn_part_id = engrave::from_engine(master.parts()[1]->eid());
    ASSERT_TRUE(document.edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{horn_part_id})})));
    ASSERT_EQ(master.excerpts().size(), 1u);
    const auto excerpt_id = engrave::from_engine(master.excerpts().front()->excerpt_score()->eid());

    const auto master_notes = document.query({.types = loia::Vec<loia::String>::of("Note")});
    const auto excerpt_notes = document.query({.score = engrave::ScoreSel{excerpt_id}, .types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(master_notes && master_notes->elements.size() == 2u);
    ASSERT_TRUE(excerpt_notes && excerpt_notes->elements.size() == 2u);

    const auto note0_id = master_notes->elements[0].id;
    const auto note1_id = master_notes->elements[1].id;
    const auto excerpt_note0_id = excerpt_notes->elements[0].id;
    const auto orig_pitch0 = property(document, note0_id, "pitch");
    const auto orig_tpc1_0 = property(document, note0_id, "tpc");
    const auto orig_tpc2_0 = property(document, note0_id, "tpc2");
    const auto orig_excerpt_tpc2 = property(document, excerpt_note0_id, "tpc2");
    EXPECT_NE(orig_tpc1_0, orig_tpc2_0);

    const engrave::ExportOptions master_xml{.format = engrave::Format::MSCX};
    const engrave::ExportOptions excerpt_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{excerpt_id}};
    const auto before_native = native_source(document);
    const auto before_master = document.export_score(master_xml);
    const auto before_excerpt = document.export_score(excerpt_xml);
    ASSERT_TRUE(before_master && before_excerpt);

    // Repitch to chromatic pitches (61, 66) that would introduce accidentals if semantics ran mid-batch, then fail.
    for (const auto &target_id : {note0_id, excerpt_note0_id}) {
        const auto rejected = document.edit(batch_of(engrave::SetPitch{target_id, 61}, engrave::SetPitch{note1_id, 66},
                                                     SetProperty{engrave::OpRef{0, 0}, "color", Color{255, 0, 0}}),
                                            engrave::EditOptions{});
        ASSERT_TRUE(rejected) << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection);
        EXPECT_EQ(rejected->rejection->op_index, 2u);
        EXPECT_FALSE(rejected->rejection->error.poisoned);
        EXPECT_EQ(property(document, note0_id, "pitch"), orig_pitch0);
        EXPECT_EQ(property(document, note0_id, "tpc"), orig_tpc1_0);
        EXPECT_EQ(property(document, note0_id, "tpc2"), orig_tpc2_0);
        EXPECT_EQ(property(document, excerpt_note0_id, "tpc2"), orig_excerpt_tpc2);
        const auto accs = document.query({.types = loia::Vec<loia::String>::of("Accidental")});
        ASSERT_TRUE(accs);
        EXPECT_TRUE(accs->elements.empty());
        EXPECT_EQ(native_source(document), before_native);
        const auto after_m = document.export_score(master_xml);
        const auto after_e = document.export_score(excerpt_xml);
        ASSERT_TRUE(after_m && after_e);
        EXPECT_EQ(*after_m, *before_master);
        EXPECT_EQ(*after_e, *before_excerpt);
    }

    // Confirm SetPitch runs on EditDeltaLog even when XML metadata exceeds the snapshot limit.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    const auto delta_rejected = document.edit(
        batch_of(engrave::SetPitch{note0_id, 61}, SetProperty{engrave::OpRef{0, 0}, "color", Color{255, 0, 0}}), engrave::EditOptions{});
    ASSERT_TRUE(delta_rejected) << delta_rejected.error().message.c_str();
    ASSERT_TRUE(delta_rejected->rejection);
    EXPECT_EQ(delta_rejected->rejection->op_index, 1u);
    EXPECT_EQ(property(document, note0_id, "pitch"), orig_pitch0);
    EXPECT_EQ(property(document, note0_id, "tpc"), orig_tpc1_0);
    EXPECT_EQ(property(document, note0_id, "tpc2"), orig_tpc2_0);
    master.meta_tags().erase("large metadata");
    EXPECT_EQ(native_source(document), before_native);
}

TEST(EditAtomic, LeafAddAndAddTextWithOpRefChainingUseDeltaLog) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    ASSERT_TRUE(document.edit(batch_of(engrave::AddPart{"violin"})));

    const engrave::RelativePosition s0_b1{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition s0_b2{engrave::MeasureIndex{0}, 0, 0, {1, 4}};
    const engrave::RelativePosition s1_b1{engrave::MeasureIndex{0}, 1, 0, {0, 1}};
    // Staff 0 has beat 1 and beat 2; staff 1 has only a whole rest (no CHORD_REST segment at beat 2 in its excerpt).
    ASSERT_TRUE(
        document.edit(batch_of(engrave::EnterNotes{s0_b1, {1, 4}, pitches_of(60)}, engrave::EnterNotes{s0_b2, {1, 4}, pitches_of(62)},
                               engrave::EnterNotes{s1_b1, {1, 1}, pitches_of(67)})));

    auto &master = engrave::harness::master_of(document);
    ASSERT_EQ(master.parts().size(), 2u);
    ASSERT_TRUE(document.edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(
        engrave::Ref{engrave::from_engine(master.parts()[0]->eid())}, engrave::Ref{engrave::from_engine(master.parts()[1]->eid())})})));
    ASSERT_EQ(master.excerpts().size(), 2u);
    const auto ex0_id = engrave::from_engine(master.excerpts()[0]->excerpt_score()->eid());
    const auto ex1_id = engrave::from_engine(master.excerpts()[1]->excerpt_score()->eid());

    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord")});
    ASSERT_TRUE(chords && chords->elements.size() >= 2u);
    const auto chord0_id = chords->elements.front().id;

    const engrave::ExportOptions master_xml{.format = engrave::Format::MSCX};
    const engrave::ExportOptions ex0_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{ex0_id}};
    const engrave::ExportOptions ex1_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{ex1_id}};
    const auto before_native = native_source(document);
    const auto before_master = document.export_score(master_xml);
    const auto before_ex0 = document.export_score(ex0_xml);
    const auto before_ex1 = document.export_score(ex1_xml);
    ASSERT_TRUE(before_master && before_ex0 && before_ex1);

    const std::array<std::pair<const char *, engrave::Batch>, 5> leaf_add_batches{{
        {"Add Articulation + OpRef",
         batch_of(engrave::Add{chord0_id, "Articulation", loia::Vec<Prop>::of(Prop{"symbol", engrave::Enum{"articStaccatoAbove"}})},
                  SetProperty{engrave::OpRef{0, 0}, "color", Color{255, 0, 0}},
                  SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}})},
        {"Add StaffText + OpRef", batch_of(engrave::Add{s0_b1, "StaffText", loia::Vec<Prop>::of(Prop{"text", loia::String("pizz.")})},
                                           SetProperty{engrave::OpRef{0, 0}, "text", loia::String("arco")},
                                           SetProperty{engrave::OpRef{0, 0}, "fontStyle", std::int64_t{1}},
                                           SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}})},
        {"Add Expression + OpRef", batch_of(engrave::Add{s0_b1, "Expression", loia::Vec<Prop>::of(Prop{"text", loia::String("dolce")})},
                                            SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 128, 255}},
                                            SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}})},
        {"AddText staff + OpRef",
         batch_of(engrave::AddText{s0_b1, "staff", "con sordino"}, SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 180, 0}},
                  SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}})},
        {"AddText system + OpRef",
         batch_of(engrave::AddText{s0_b1, "system", "Section A"}, SetProperty{engrave::OpRef{0, 0}, "frameType", std::int64_t{1}},
                  SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}})},
    }};

    for (const auto &[label, batch] : leaf_add_batches) {
        const auto rejected = document.edit(batch, engrave::EditOptions{});
        ASSERT_TRUE(rejected) << label << ": " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << label;
        EXPECT_EQ(rejected->rejection->op_index, batch.ops.size() - 1) << label;
        EXPECT_FALSE(rejected->rejection->error.poisoned) << label;
        EXPECT_EQ(native_source(document), before_native) << label;
        const auto after_m = document.export_score(master_xml);
        const auto after_0 = document.export_score(ex0_xml);
        const auto after_1 = document.export_score(ex1_xml);
        ASSERT_TRUE(after_m && after_0 && after_1) << label;
        EXPECT_EQ(*after_m, *before_master) << label;
        EXPECT_EQ(*after_0, *before_ex0) << label;
        EXPECT_EQ(*after_1, *before_ex1) << label;
    }

    // Confirm all 5 leaf adds + OpRef chaining use EditDeltaLog under 14 MiB metadata.
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    for (const auto &[label, batch] : leaf_add_batches) {
        const auto rejected = document.edit(batch, engrave::EditOptions{});
        ASSERT_TRUE(rejected) << label << " fell back to snapshot: " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << label;
        EXPECT_EQ(rejected->rejection->op_index, batch.ops.size() - 1) << label;
    }

    // Structural Add/AddText variants (including allocating a missing excerpt segment) roll back in-memory under 14 MiB metadata.
    const std::array<std::pair<const char *, engrave::Batch>, 5> structural_add_batches{{
        {"AddText system missing excerpt segment",
         batch_of(engrave::AddText{s0_b2, "system", "Mid-bar"}, SetProperty{engrave::OpRef{0, 99}, "color", Color{0, 0, 0}})},
        {"Add Dynamic", batch_of(engrave::Add{s0_b1, "Dynamic", loia::Vec<Prop>::of(Prop{"text", loia::String("mf")})},
                                 SetProperty{engrave::OpRef{0, 99}, "color", Color{0, 0, 0}})},
        {"Add Fermata", batch_of(engrave::Add{s0_b1, "Fermata", {}}, SetProperty{engrave::OpRef{0, 99}, "color", Color{0, 0, 0}})},
        {"AddText tempo",
         batch_of(engrave::AddText{s0_b1, "tempo", "Andante"}, SetProperty{engrave::OpRef{0, 99}, "color", Color{0, 0, 0}})},
        {"AddText lyrics_odd",
         batch_of(engrave::AddText{s0_b1, "lyrics_odd", "la"}, SetProperty{engrave::OpRef{0, 99}, "color", Color{0, 0, 0}})},
    }};
    for (const auto &[label, batch] : structural_add_batches) {
        const auto res = document.edit(batch, engrave::EditOptions{});
        ASSERT_TRUE(res) << label << ": " << res.error().message.c_str();
        ASSERT_TRUE(res->rejection) << label;
        EXPECT_EQ(res->rejection->op_index, 1u) << label;
        EXPECT_FALSE(res->rejection->error.poisoned) << label;
    }

    master.meta_tags().erase("large metadata");
    EXPECT_EQ(native_source(document), before_native);
}

TEST(EditAtomic, BaseSubobjectConstructorsInitializeExpectedDefaults) {
    using namespace mu::engraving;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &master = engrave::harness::master_of(**made);
    const MStyle &st = master.style();
    DummyParent *dummy = master.dummy();

    {
        std::unique_ptr<Expression> expr(Factory::create_expression(dummy));
        EXPECT_EQ(expr->text_style_type(), TextStyleType::EXPRESSION);
        EXPECT_EQ(expr->family(), st.style_st(Sid::EXPRESSION_FONT_FACE));
        EXPECT_DOUBLE_EQ(expr->size(), st.style_d(Sid::EXPRESSION_FONT_SIZE));
        EXPECT_EQ(expr->font_style(), st.style_v(Sid::EXPRESSION_FONT_STYLE).value<FontStyle>());
        EXPECT_EQ(expr->get_property(Pid::PLACEMENT).value<PlacementV>(), st.style_v(Sid::EXPRESSION_PLACEMENT).value<PlacementV>());
    }
    {
        std::unique_ptr<StaffText> text(Factory::create_staff_text(dummy));
        EXPECT_EQ(text->text_style_type(), TextStyleType::STAFF);
        EXPECT_EQ(text->family(), st.style_st(Sid::STAFF_TEXT_FONT_FACE));
        EXPECT_DOUBLE_EQ(text->size(), st.style_d(Sid::STAFF_TEXT_FONT_SIZE));
        EXPECT_EQ(text->font_style(), st.style_v(Sid::STAFF_TEXT_FONT_STYLE).value<FontStyle>());
        EXPECT_DOUBLE_EQ(text->symbol_size(), st.style_d(Sid::STAFF_TEXT_MUSICAL_SYMBOL_SIZE));
    }
    {
        std::unique_ptr<Lyrics> lyr(Factory::create_lyrics(dummy));
        EXPECT_EQ(lyr->text_style_type(), TextStyleType::LYRICS_ODD);
        EXPECT_EQ(lyr->family(), st.style_st(Sid::LYRICS_ODD_FONT_FACE));
        EXPECT_DOUBLE_EQ(lyr->size(), st.style_d(Sid::LYRICS_ODD_FONT_SIZE));
        EXPECT_EQ(lyr->font_style(), st.style_v(Sid::LYRICS_ODD_FONT_STYLE).value<FontStyle>());
    }
    {
        std::unique_ptr<SystemText> sys(Factory::create_system_text(dummy));
        EXPECT_EQ(sys->text_style_type(), TextStyleType::SYSTEM);
        EXPECT_TRUE(sys->system_flag());
        EXPECT_EQ(sys->family(), st.style_st(Sid::SYSTEM_TEXT_FONT_FACE));
        EXPECT_DOUBLE_EQ(sys->size(), st.style_d(Sid::SYSTEM_TEXT_FONT_SIZE));
        EXPECT_DOUBLE_EQ(sys->symbol_size(), st.style_d(Sid::SYSTEM_TEXT_MUSICAL_SYMBOL_SIZE));
    }
    {
        std::unique_ptr<TripletFeel> tf(Factory::create_triplet_feel(dummy, TripletFeelType::TRIPLET_8TH));
        EXPECT_EQ(tf->text_style_type(), TextStyleType::SYSTEM);
        EXPECT_TRUE(tf->system_flag());
        EXPECT_DOUBLE_EQ(tf->size(), st.style_d(Sid::SYSTEM_TEXT_FONT_SIZE));
        EXPECT_EQ(tf->font_style(), st.style_v(Sid::SYSTEM_TEXT_FONT_STYLE).value<FontStyle>());
        EXPECT_DOUBLE_EQ(tf->property_default(Pid::FONT_SIZE).to_real(), st.style_d(Sid::SUB_TITLE_FONT_SIZE));
        EXPECT_EQ(tf->property_default(Pid::FONT_STYLE).value<FontStyle>(), st.style_v(Sid::TEMPO_FONT_STYLE).value<FontStyle>());
        EXPECT_EQ(tf->get_property(Pid::PLACEMENT).value<PlacementV>(), st.style_v(Sid::SYSTEM_TEXT_PLACEMENT).value<PlacementV>());
    }
    {
        std::unique_ptr<VBox> vbox(Factory::create_v_box(&master));
        EXPECT_EQ(vbox->box_height(), 10.0_sp);
        EXPECT_TRUE(vbox->line_break());
        EXPECT_EQ(vbox->top_gap(), st.style_s(Sid::SYSTEM_FRAME_DISTANCE));
        EXPECT_EQ(vbox->bottom_gap(), st.style_s(Sid::FRAME_SYSTEM_DISTANCE));
    }
    {
        std::unique_ptr<TBox> tbox(Factory::create_t_box(&master));
        EXPECT_EQ(tbox->box_height(), 1.0_sp);
        EXPECT_TRUE(tbox->line_break());
        ASSERT_NE(tbox->text(), nullptr);
        EXPECT_EQ(tbox->text()->text_style_type(), TextStyleType::FRAME);
    }
    {
        std::unique_ptr<FBox> fbox(Factory::create_f_box(&master));
        EXPECT_EQ(fbox->box_height(), 10.0_sp);
        EXPECT_TRUE(fbox->line_break());
        EXPECT_TRUE(fbox->exclude_from_other_parts());
        EXPECT_FALSE(fbox->is_position_linked_to_master());
        EXPECT_FALSE(fbox->is_appearance_linked_to_master());
    }
    {
        std::unique_ptr<Articulation> artic(Factory::create_articulation(dummy));
        EXPECT_EQ(artic->min_distance(), st.style_s(Sid::ARTICULATION_MIN_DISTANCE));
        EXPECT_EQ(artic->anchor(), ArticulationAnchor(st.style_i(Sid::ARTICULATION_ANCHOR_OTHER)));
    }
    {
        std::unique_ptr<Ornament> orn(Factory::create_ornament(dummy));
        EXPECT_EQ(orn->min_distance(), st.style_s(Sid::ARTICULATION_MIN_DISTANCE));
        EXPECT_EQ(orn->interval_above(), default_ornament_interval);
        EXPECT_EQ(orn->interval_below(), default_ornament_interval);
    }
    {
        std::unique_ptr<Tapping> tap(Factory::create_tapping(dummy));
        EXPECT_EQ(tap->min_distance(), st.style_s(Sid::ARTICULATION_MIN_DISTANCE));
    }
    {
        OwnedPtr<PartialLyricsLine> pll(Factory::create_partial_lyrics_line(dummy));
        EXPECT_EQ(pll->line_width(), st.style_s(Sid::LYRICS_DASH_LINE_THICKNESS));
        EXPECT_EQ(pll->get_property(Pid::PLACEMENT).value<PlacementV>(), st.style_v(Sid::LYRICS_PLACEMENT).value<PlacementV>());
    }
}

TEST(EditAtomic, AutoplaceDeltaRollbackPreservesLocalFlagWhenGlobalAutoplaceDisabled) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    ASSERT_TRUE(
        document.edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::AddText{beat_one, "staff", "dolce"})));
    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord")});
    ASSERT_TRUE(chords && chords->elements.size() == 1u);
    ASSERT_TRUE(document.edit(batch_of(
        engrave::Add{chords->elements.front().id, "Articulation", loia::Vec<Prop>::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
        engrave::SetStyle{loia::nullopt, "autoplaceEnabled", false})));

    const auto staff_texts = document.query({.types = loia::Vec<loia::String>::of("StaffText")});
    const auto articulations = document.query({.types = loia::Vec<loia::String>::of("Articulation")});
    ASSERT_TRUE(staff_texts && staff_texts->elements.size() == 1u);
    ASSERT_TRUE(articulations && articulations->elements.size() == 1u);
    const auto staff_text_id = staff_texts->elements.front().id;
    const auto artic_id = articulations->elements.front().id;

    auto &master = engrave::harness::master_of(document);
    ASSERT_FALSE(master.style().style_b(mu::engraving::Sid::AUTOPLACE_ENABLED));

    auto *staff_text_item = mu::engraving::to_engraving_item(master.eid_register()->item_from_eid(engrave::to_engine(staff_text_id)));
    auto *artic_item = mu::engraving::to_engraving_item(master.eid_register()->item_from_eid(engrave::to_engine(artic_id)));
    ASSERT_NE(staff_text_item, nullptr);
    ASSERT_NE(artic_item, nullptr);
    ASSERT_FALSE(staff_text_item->flag(mu::engraving::ElementFlag::NO_AUTOPLACE));
    ASSERT_FALSE(artic_item->flag(mu::engraving::ElementFlag::NO_AUTOPLACE));
    ASSERT_FALSE(staff_text_item->autoplace());
    ASSERT_FALSE(artic_item->autoplace());

    const auto before_native = native_source(document);
    const auto before_xml = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(before_xml);

    struct AutoplaceTarget {
        const char *label;
        ElementId id;
        mu::engraving::EngravingItem *item;
    };

    // Force EditDeltaLog (snapshot would hit the 64 MiB limit).
    master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    for (const auto &target : std::array<AutoplaceTarget, 2>{
             {{"StaffText autoplace", staff_text_id, staff_text_item}, {"Articulation autoplace", artic_id, artic_item}}}) {
        const auto rejected =
            document.edit(batch_of(SetProperty{target.id, "autoplace", false}, SetProperty{engrave::OpRef{0, 0}, "color", Color{1, 2, 3}}),
                          engrave::EditOptions{});
        ASSERT_TRUE(rejected) << target.label << " fell back to snapshot: " << rejected.error().message.c_str();
        ASSERT_TRUE(rejected->rejection) << target.label;
        EXPECT_EQ(rejected->rejection->op_index, 1u) << target.label;
        EXPECT_FALSE(rejected->rejection->error.poisoned) << target.label;
        EXPECT_FALSE(target.item->flag(mu::engraving::ElementFlag::NO_AUTOPLACE)) << target.label;
    }

    master.meta_tags().erase("large metadata");
    EXPECT_EQ(native_source(document), before_native);
    const auto after_xml = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(after_xml);
    EXPECT_EQ(*after_xml, *before_xml);
}

TEST(EditAtomic, AddWithVoicePropFallsBackToSnapshotAndLeavesNoStrayExcerptSegment) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;

    const engrave::RelativePosition v0_b1{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition v2_b1{engrave::MeasureIndex{0}, 0, 2, {0, 1}};
    const engrave::RelativePosition v2_b2{engrave::MeasureIndex{0}, 0, 2, {1, 4}};
    ASSERT_TRUE(
        document.edit(batch_of(engrave::EnterNotes{v0_b1, {1, 1}, pitches_of(60)}, engrave::EnterNotes{v2_b1, {1, 4}, pitches_of(64)},
                               engrave::EnterNotes{v2_b2, {1, 4}, pitches_of(67)})));

    auto &master = engrave::harness::master_of(document);
    ASSERT_TRUE(document.edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(document, "Part")})})));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *excerpt = master.excerpts().front();
    auto *ex_score = excerpt->excerpt_score();
    {
        auto *session = master.mutation_session();
        session->begin();
        excerpt->set_voice_visible(ex_score->staff(0), 2, false);
        session->prepare_commit();
        engrave::assign_missing_ids(master);
        session->commit_prepared();
    }
    const auto ex_id = engrave::from_engine(ex_score->eid());
    const mu::engraving::Fraction beat2(1, 4);
    ASSERT_NE(master.first_measure()->find_segment(mu::engraving::SegmentType::CHORD_REST, beat2), nullptr);
    ASSERT_EQ(ex_score->first_measure()->find_segment(mu::engraving::SegmentType::CHORD_REST, beat2), nullptr);

    const engrave::ExportOptions ex_xml{.format = engrave::Format::MSCX, .score = engrave::ScoreSel{ex_id}};
    const auto before_native = native_source(document);
    const auto before_ex = document.export_score(ex_xml);
    ASSERT_TRUE(before_ex);

    const auto batch =
        batch_of(engrave::Add{v2_b2, "StaffText", loia::Vec<Prop>::of(Prop{"text", loia::String("pizz.")}, Prop{"voice", std::int64_t{0}})},
                 SetProperty{engrave::OpRef{0, 0}, "color", Color{255, 0, 0}}, SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}});

    const auto rejected = document.edit(batch, engrave::EditOptions{});
    ASSERT_TRUE(rejected) << rejected.error().message.c_str();
    ASSERT_TRUE(rejected->rejection);
    EXPECT_EQ(rejected->rejection->op_index, 2u);
    EXPECT_FALSE(rejected->rejection->error.poisoned);
    auto &master_after = engrave::harness::master_of(document);
    auto *ex_score_after = master_after.excerpts().front()->excerpt_score();
    EXPECT_EQ(ex_score_after->first_measure()->find_segment(mu::engraving::SegmentType::CHORD_REST, beat2), nullptr);
    EXPECT_EQ(native_source(document), before_native);
    const auto after_ex = document.export_score(ex_xml);
    ASSERT_TRUE(after_ex);
    EXPECT_EQ(*after_ex, *before_ex);

    // Under 14 MiB metadata, ScoreCheckpoint rolls back Add with initial "voice" prop in-memory without stray segments.
    master_after.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    const auto guarded = document.edit(batch, engrave::EditOptions{});
    ASSERT_TRUE(guarded) << guarded.error().message.c_str();
    ASSERT_TRUE(guarded->rejection);
    EXPECT_EQ(guarded->rejection->op_index, 2u);
    EXPECT_FALSE(guarded->rejection->error.poisoned);
    EXPECT_EQ(
        master_after.excerpts().front()->excerpt_score()->first_measure()->find_segment(mu::engraving::SegmentType::CHORD_REST, beat2),
        nullptr);
}

TEST(EditAtomic, AddExpressionWithParenthesesPropFallsBackToSnapshotWithoutDummyLeak) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made) << made.error().message.c_str();
    auto &document = **made;
    const engrave::RelativePosition beat_one{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
    ASSERT_TRUE(document.edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)})));

    auto count_dummy_parens = [&]() -> std::size_t {
        std::size_t count = 0;
        for (const auto *child : engrave::harness::master_of(document).dummy()->owned()) {
            if (child && child->is_parenthesis()) ++count;
        }
        return count;
    };
    const auto before_parens = count_dummy_parens();
    const auto before_native = native_source(document);

    const auto batch = batch_of(
        engrave::Add{beat_one, "Expression",
                     loia::Vec<Prop>::of(Prop{"text", loia::String("dolce")}, Prop{"parentheses", engrave::Enum{"both"}})},
        SetProperty{engrave::OpRef{0, 0}, "color", Color{0, 128, 255}}, SetProperty{engrave::OpRef{1, 0}, "color", Color{0, 0, 0}});

    const auto rejected = document.edit(batch, engrave::EditOptions{});
    ASSERT_TRUE(rejected) << rejected.error().message.c_str();
    ASSERT_TRUE(rejected->rejection);
    EXPECT_EQ(rejected->rejection->op_index, 2u);
    EXPECT_FALSE(rejected->rejection->error.poisoned);
    EXPECT_EQ(count_dummy_parens(), before_parens);
    EXPECT_EQ(native_source(document), before_native);

    // Under 14 MiB metadata, ScoreCheckpoint rolls back Add with initial "parentheses" prop in-memory without dummy leaks.
    engrave::harness::master_of(document).meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
    const auto guarded = document.edit(batch, engrave::EditOptions{});
    ASSERT_TRUE(guarded) << guarded.error().message.c_str();
    ASSERT_TRUE(guarded->rejection);
    EXPECT_EQ(guarded->rejection->op_index, 2u);
    EXPECT_FALSE(guarded->rejection->error.poisoned);
    EXPECT_EQ(count_dummy_parens(), before_parens);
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

TEST(Checkpoint, UnreadableExcerptLeavesTheLiveDocumentIntact) {
    auto document = open("linked_parts.mscx");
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
        ASSERT_TRUE(replaced);
        ASSERT_FALSE(writer.has_error());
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

TEST(Edit, StaticMeasureErrorsAreRejectedBeforeEarlierWrites) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto before = native_source(**document);
    const auto note = find_id(**document, "Note");
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    const auto first = outline->measures.front().id;
    const auto last = outline->measures.back().id;
    for (const engrave::Op bad : {engrave::Op{engrave::InsertMeasures{note, 1}}, engrave::Op{engrave::RemoveMeasures{note, first}},
                                  engrave::Op{engrave::RemoveMeasures{first, note}}, engrave::Op{engrave::RemoveMeasures{last, first}}}) {
        const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, bad));
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, ErrorCode::INVALID_ARGUMENT);
        EXPECT_EQ(result.error().op_index, 1u);
        EXPECT_EQ(native_source(**document), before);
    }
}

TEST(Edit, SegmentAddressWithNonMeasureIdIsRejectedBeforePrefixWrites) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto note = find_id(**document, "Note");
    const auto color = property(**document, note, "color");
    const auto revision = (*document)->revision();
    const engrave::SegmentAddress bad{note, 0, 0, {0, 1}, "ChordRest"};
    const auto result =
        (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}, engrave::EnterNotes{bad, {1, 4}, pitches_of(60)}));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(result.error().op_index, 1u);
    EXPECT_EQ((*document)->revision(), revision);
    EXPECT_EQ(property(**document, note, "color"), color);
}

TEST(Edit, CommitAdvancesTheRevision) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const ElementId note = find_id(**document, "Note");
    const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}), 1);
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_EQ(result->revision, 2u);
    EXPECT_EQ((*document)->revision(), 2u);
    ASSERT_EQ(result->ops.size(), 1u);
    EXPECT_TRUE(result->ops[0].created.empty());
    EXPECT_TRUE(result->created.empty() && result->removed.empty() && result->replaced.empty());
}

TEST(Edit, ABatchThatChangesNothingKeepsTheRevision) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const ElementId note = find_id(**document, "Note");
    EXPECT_EQ((*document)->edit({})->revision, 1u);
    const auto same = (*document)->edit(batch_of(SetProperty{note, "color", property(**document, note, "color")}));
    ASSERT_TRUE(same) << same.error().message.c_str();
    EXPECT_EQ(same->revision, 1u);
}

TEST(Edit, AStaleRevisionConflicts) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const ElementId note = find_id(**document, "Note");
    const auto result = (*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}}), 7);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ErrorCode::REVISION_CONFLICT);
    EXPECT_EQ((*document)->revision(), 1u);
}

TEST(Edit, PreflightFailureKeepsNativeBytes) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const ElementId note = find_id(**document, "Note");
    const auto before = native_source(**document);
    const SetProperty red{note, "color", Color{255, 0, 0}};

    struct Bad {
        engrave::Op op;
        ErrorCode code;
    };

    const Bad bad[] = {
        {SetProperty{note, "noSuchProperty", 1.0}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "color", std::int64_t{3}}, ErrorCode::INVALID_ARGUMENT},
        {SetProperty{note, "pitch", std::int64_t{60}}, ErrorCode::INVALID_ARGUMENT},         // structural only
        {SetProperty{note, "beamMode", engrave::Enum{"auto"}}, ErrorCode::INVALID_ARGUMENT}, // not a Note property
        // An integer that does not fit the engine's int is not narrowed silently.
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
        EXPECT_EQ(result.error().op_index, 1u) << result.error().message.c_str();
        EXPECT_EQ((*document)->revision(), 1u);
        EXPECT_EQ(native_source(**document), before);
        EXPECT_FALSE(result.error().poisoned);
        EXPECT_TRUE(result.error().applied_ops.empty());
    }
}

TEST(Edit, LaterExcerptTargetIsCheckedBeforeAnyExcerptIsCreated) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto part = find_id(**document, "Part");
    const auto note = find_id(**document, "Note");
    const auto before = native_source(**document);
    const auto result =
        (*document)->edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part}, engrave::Ref{note})}));
    ASSERT_TRUE(result);
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->applied, 0u);
    EXPECT_EQ(result->rejection->op_index, 0u);
    EXPECT_EQ(result->rejection->error.code, ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(native_source(**document), before);
    EXPECT_TRUE((*document)->edit(batch_of(SetProperty{note, "color", Color{255, 0, 0}})));
}

TEST(Edit, SegmentAddressesResolveAfterEarlierNoteEntry) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto measure = engrave::from_engine(master.first_measure()->eid());
    const engrave::SegmentAddress beat_one{measure, 0, 0, {0, 1}, "ChordRest"};
    const engrave::SegmentAddress beat_two{measure, 0, 0, {1, 4}, "ChordRest"};
    const auto missing = document.get(engrave::Address{beat_two});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, ErrorCode::STALE_HANDLE);

    const auto batch =
        document.edit(batch_of(engrave::EnterNotes{beat_one, {1, 4}, pitches_of(60)}, engrave::EnterNotes{beat_two, {1, 4}, pitches_of(62)},
                               engrave::AddText{beat_two, "Staff", "second beat"}));
    ASSERT_TRUE(batch) << batch.error().message.c_str();
    ASSERT_FALSE(batch->rejection) << batch->rejection->error.message.c_str();
    ASSERT_EQ(batch->applied, 3u);
    for (const auto &[tick, pitch] : {std::pair{mu::engraving::Fraction{0, 1}, 60}, {{1, 4}, 62}}) {
        const auto *entered = master.find_cr(tick, 0);
        ASSERT_TRUE(entered && entered->is_chord());
        EXPECT_EQ(mu::engraving::to_chord(entered)->notes().front()->pitch(), pitch);
        EXPECT_EQ(entered->ticks(), (mu::engraving::Fraction{1, 4}));
    }
    const auto chords = document.query({.types = loia::Vec<loia::String>::of("Chord"), .measure_count = 1});
    ASSERT_TRUE(chords);
    ASSERT_EQ(chords->elements.size(), 2u);
    EXPECT_EQ(chords->elements.front().tick.num, 0);
    EXPECT_EQ(chords->elements.front().tick.den, 1);
    const auto &chord = chords->elements.back();
    EXPECT_EQ(chord.tick.num, 1);
    EXPECT_EQ(chord.tick.den, 4);
    EXPECT_EQ(chord.duration.num, 1);
    EXPECT_EQ(chord.duration.den, 4);
}

TEST(Edit, RelativeNoteBatchPublishesFinalIdsAndNormalizesLikeSingleEntries) {
    auto batched = g_engine->create_document({.template_id = "Treble_Clef"});
    auto sequential = g_engine->create_document({.template_id = "Treble_Clef"});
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
    const auto stale = (*batched)->get(old_rest);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, ErrorCode::NOT_FOUND);

    auto &master = engrave::harness::master_of(**batched);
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
        ASSERT_TRUE(made[1]);
        EXPECT_TRUE((*batched)->get(*made[1]));
    }
    const auto pages = (*batched)->page_count();
    const auto seq_pages = (*sequential)->page_count();
    ASSERT_TRUE(pages && seq_pages);
    EXPECT_GT(*pages, 0);
    EXPECT_EQ(*pages, *seq_pages);
    const engrave::ExportOptions xml{.format = engrave::Format::MUSIC_XML};
    const auto actual = (*batched)->export_score(xml);
    const auto seq_actual = (*sequential)->export_score(xml);
    ASSERT_TRUE(actual && seq_actual);
    EXPECT_EQ(*actual, *seq_actual);
}

TEST(Edit, DeferredNoteEntryMatchesEverySequentialIdDiff) {
    auto batched = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(batched);
    const auto first = (*batched)->outline()->measures.front().id;
    ASSERT_TRUE((*batched)->edit(batch_of(engrave::InsertMeasures{first, 3})));
    const auto input = (*batched)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(input);

    struct DeterministicIds {
        bool previous = std::exchange(mu::engraving::MScore::test_mode, true);

        ~DeterministicIds() { mu::engraving::MScore::test_mode = previous; }
    } deterministic;

    batched = g_engine->open(input->as_span());
    auto sequential = g_engine->open(input->as_span());
    ASSERT_TRUE(batched && sequential);
    Batch batch;
    engrave::EditResult expected;
    for (int measure = 0; measure < 3; ++measure) {
        const engrave::EnterNotes entry{
            engrave::RelativePosition{engrave::MeasureIndex{measure}, 0, 0, {0, 1}}, {1, 1}, pitches_of(60 + measure)};
        batch.ops.push_back(entry);
        const auto single = (*sequential)->edit(batch_of(entry));
        ASSERT_TRUE(single && !single->rejection);
        ASSERT_EQ(single->ops.size(), 1u);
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

TEST(Edit, DeferredNoteEntryPublishesThePrefixAfterARejection) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto first = document.outline()->measures.front().id;
    ASSERT_TRUE(document.edit(batch_of(engrave::InsertMeasures{first, 3})));
    const auto *second = master.first_measure()->next_measure();
    auto *rest = mu::engraving::to_rest(master.find_cr(second->tick(), 0));
    ASSERT_TRUE(rest && rest->is_full_measure_rest());
    rest->add(mu::engraving::Factory::create_dead_slapped(rest));
    const auto entry = [](int measure, int pitch) {
        return engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{measure}, 0, 0, {0, 1}}, {1, 4}, pitches_of(pitch)};
    };
    const auto revision = document.revision();
    const auto partial = document.edit(batch_of(entry(0, 66), entry(1, 62), entry(2, 64)));
    ASSERT_TRUE(partial) << partial.error().message.c_str();
    ASSERT_TRUE(partial->rejection);
    EXPECT_EQ(partial->rejection->op_index, 1u);
    EXPECT_FALSE(partial->rejection->error.poisoned);
    EXPECT_EQ(partial->applied, 1u);
    EXPECT_EQ(document.revision(), revision + 1);
    EXPECT_FALSE(master.normalize_state.dirty);
    EXPECT_TRUE(master.normalize_state.includes_hidden_staves);
    ASSERT_EQ(partial->ops.size(), 1u);
    ASSERT_EQ(partial->ops.front().created.size(), 2u);
    ASSERT_TRUE(partial->ops.front().created.back());
    const auto id = *partial->ops.front().created.back();
    EXPECT_TRUE(document.get(id));
    EXPECT_EQ(property(document, id, "pitch"), (engrave::Value{loia::i64{66}}));
    const auto third_tick = second->next_measure()->tick();
    ASSERT_TRUE(master.find_cr(third_tick, 0)->is_rest());
    const auto followup = document.edit(batch_of(entry(2, 64)));
    ASSERT_TRUE(followup && !followup->rejection);
    EXPECT_EQ(document.revision(), revision + 2);
    EXPECT_TRUE(master.find_cr(third_tick, 0)->is_chord());
}

TEST(Edit, DeferredNoteEntryDeclinesUnrepresentableAndHugeDenominatorOffsets) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto first = document.outline()->measures.front().id;
    ASSERT_TRUE(document.edit(batch_of(engrave::InsertMeasures{first, 4})));

    // Each negative batch pairs the target entry with a valid disjoint entry in
    // measure 1 so only the intended representability guard declines deferral.
    const engrave::EnterNotes disjoint_ok{engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}}, {1, 4}, pitches_of(64)};

    // 1. rel_end fails int32 representability (den = 4 * 2147483647 > INT_MAX).
    const Batch overflow_rel_end =
        batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 2147483647}}, {1, 4}, pitches_of(60)},
                 disjoint_ok);
    EXPECT_FALSE(engrave::api::can_defer_note_entry(master, overflow_rel_end));

    // 2. rel_end fits int32 (400000001/1600000000), but start = onset(4/1) + offset exceeds INT_MAX numerator.
    const Batch overflow_start =
        batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{4}, 0, 0, {1, 1600000000}}, {1, 4}, pitches_of(60)},
                 disjoint_ok);
    EXPECT_FALSE(engrave::api::can_defer_note_entry(master, overflow_start));
    const auto rejected_start = document.edit(overflow_start);
    ASSERT_TRUE(rejected_start) << rejected_start.error().message.c_str();
    ASSERT_TRUE(rejected_start->rejection);
    EXPECT_EQ(rejected_start->rejection->op_index, 0u);
    EXPECT_EQ(rejected_start->rejection->error.code, engrave::ErrorCode::EDIT_REJECTED);

    // 3. Both rel_end (350000001/1000000000) and start (2100000001/1000000000 in measure 2)
    // fit int32, while abs_end = start + 1/4 (2350000001/1000000000) exceeds INT_MAX.
    const Batch overflow_abs_end = batch_of(
        engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{2}, 0, 0, {100000001, 1000000000}}, {1, 4}, pitches_of(60)},
        disjoint_ok);
    EXPECT_FALSE(engrave::api::can_defer_note_entry(master, overflow_abs_end));

    // 4. All three sums fit int32 and spans are disjoint under large denominators.
    const Batch large_disjoint = batch_of(
        engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {500000001, 999999996}}, {1, 4}, pitches_of(62)},
        engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 1000000000}}, {1, 4}, pitches_of(60)});
    EXPECT_TRUE(engrave::api::can_defer_note_entry(master, large_disjoint));
}

TEST(Edit, NonemptyPrefixEditPollsCancellationBeforeMutating) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto revision = document.revision();
    int polls = 0;
    const auto result = document.edit(
        batch_of(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}}, {1, 4}, pitches_of(60)}),
        {.mode = engrave::EditMode::Prefix, .cancelled = [&] {
             ++polls;
             return true;
         }});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, engrave::ErrorCode::CANCELLED);
    EXPECT_EQ(polls, 1);
    EXPECT_EQ(document.revision(), revision);
    EXPECT_TRUE(master.find_cr({0, 1}, 0)->is_rest());
}

TEST(Edit, OpensMeasureRestAtBeatTwoInPrimaryAndUnusedVoices) {
    for (int voice : {0, 1}) {
        SCOPED_TRACE(voice);
        auto made = g_engine->create_document({.template_id = "Treble_Clef"});
        ASSERT_TRUE(made);
        auto &document = **made;
        auto &master = engrave::harness::master_of(document);
        const auto measure = engrave::from_engine(master.first_measure()->eid());
        const engrave::SegmentAddress beat_two{measure, 0, voice, {1, 4}, "ChordRest"};
        const auto result = document.edit(batch_of(engrave::EnterNotes{beat_two, {1, 4}, pitches_of(64)}));
        ASSERT_TRUE(result) << result.error().message.c_str();
        ASSERT_FALSE(result->rejection) << result->rejection->error.message.c_str();
        const auto *leading = master.find_cr({0, 1}, voice);
        const auto *chord = master.find_cr({1, 4}, voice);
        const auto *trailing = master.find_cr({1, 2}, voice);
        ASSERT_TRUE(leading && leading->is_rest());
        ASSERT_TRUE(chord && chord->is_chord());
        ASSERT_TRUE(trailing && trailing->is_rest());
        EXPECT_EQ(leading->actual_ticks(), (mu::engraving::Fraction{1, 4}));
        EXPECT_EQ(chord->actual_ticks(), (mu::engraving::Fraction{1, 4}));
        EXPECT_EQ(mu::engraving::to_chord(chord)->notes().front()->pitch(), 64);
        EXPECT_EQ(trailing->actual_ticks(), (mu::engraving::Fraction{1, 2}));
        if (voice == 1) EXPECT_TRUE(master.find_cr({0, 1}, 0)->is_full_measure_rest());
    }
}

TEST(Edit, SplitsOrdinaryRestWhenAnotherStaffAlreadyHasTheEntrySegment) {
    using mu::engraving::Fraction;
    auto made = g_engine->create_document({.template_id = "Piano"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto measure = engrave::from_engine(master.first_measure()->eid());
    const engrave::SegmentAddress upper_quarter{measure, 0, 0, {1, 4}, "ChordRest"};
    const engrave::SegmentAddress lower_eighth{measure, 1, 0, {1, 8}, "ChordRest"};
    const auto seeded = document.edit(
        batch_of(engrave::EnterNotes{upper_quarter, {1, 4}, pitches_of(64)}, engrave::EnterNotes{lower_eighth, {1, 8}, pitches_of(48)}));
    ASSERT_TRUE(seeded) << seeded.error().message.c_str();
    ASSERT_FALSE(seeded->rejection) << seeded->rejection->error.message.c_str();
    const auto *original = master.find_cr({0, 1}, 0);
    ASSERT_TRUE(original && original->is_rest());
    ASSERT_EQ(original->actual_ticks(), (Fraction{1, 4}));
    const auto *lower = master.find_cr({1, 8}, mu::engraving::voices);
    ASSERT_TRUE(lower && lower->is_chord());

    const engrave::SegmentAddress upper_eighth{measure, 0, 0, {1, 8}, "ChordRest"};
    const auto entered = document.edit(batch_of(engrave::EnterNotes{upper_eighth, {1, 16}, pitches_of(60)}));
    ASSERT_TRUE(entered) << entered.error().message.c_str();
    ASSERT_FALSE(entered->rejection) << entered->rejection->error.message.c_str();
    const auto *leading = master.find_cr({0, 1}, 0);
    const auto *note = master.find_cr({1, 8}, 0);
    const auto *trailing = master.find_cr({3, 16}, 0);
    ASSERT_TRUE(leading && leading->is_rest());
    ASSERT_TRUE(note && note->is_chord());
    ASSERT_TRUE(trailing && trailing->is_rest());
    EXPECT_EQ(leading->end_tick(), (Fraction{1, 8}));
    EXPECT_EQ(note->end_tick(), (Fraction{3, 16}));
    EXPECT_EQ(trailing->end_tick(), (Fraction{1, 4}));
    EXPECT_EQ(mu::engraving::to_chord(note)->notes().front()->pitch(), 60);
    EXPECT_EQ(master.find_cr({1, 8}, mu::engraving::voices), lower);
}

TEST(Edit, SplitsOrdinaryRestInsideAnEmptyPickup) {
    using mu::engraving::Fraction;
    const std::string_view source = R"(<museScore version="5.00"><Score>
      <Part><Staff id="1"/><trackName>Piano</trackName><Instrument id="piano"/></Part>
      <Staff id="1"><Measure len="1/4"><voice>
        <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>quarter</durationType></Rest>
      </voice></Measure></Staff></Score></museScore>)";
    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(source.data(), source.size())), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = engrave::harness::master_of(document);
    const auto *bar = master.first_measure();
    ASSERT_EQ(bar->ticks(), (Fraction{1, 4}));
    const auto *original = master.find_cr({0, 1}, 0);
    ASSERT_TRUE(original && original->is_rest() && !original->is_full_measure_rest());
    ASSERT_EQ(original->actual_ticks(), (Fraction{1, 4}));

    const engrave::SegmentAddress inside{engrave::from_engine(bar->eid()), 0, 0, {1, 8}, "ChordRest"};
    const auto result = document.edit(batch_of(engrave::EnterNotes{inside, {1, 16}, pitches_of(60)}));
    ASSERT_TRUE(result) << result.error().message.c_str();
    ASSERT_FALSE(result->rejection) << result->rejection->error.message.c_str();
    const auto *leading = master.find_cr({0, 1}, 0);
    const auto *note = master.find_cr({1, 8}, 0);
    const auto *trailing = master.find_cr({3, 16}, 0);
    ASSERT_TRUE(leading && leading->is_rest());
    ASSERT_TRUE(note && note->is_chord());
    ASSERT_TRUE(trailing && trailing->is_rest());
    EXPECT_EQ(leading->end_tick(), (Fraction{1, 8}));
    EXPECT_EQ(note->end_tick(), (Fraction{3, 16}));
    EXPECT_EQ(trailing->end_tick(), (Fraction{1, 4}));
}

TEST(Edit, ReducesNoteEntryTickAndDurationBeforeSplittingRests) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto measure = engrave::from_engine(master.first_measure()->eid());
    const engrave::SegmentAddress at{measure, 0, 0, {500000000, 2000000000}, "ChordRest"};
    const auto result = document.edit(batch_of(engrave::EnterNotes{at, {500000000, 2000000000}, pitches_of(60)}));
    ASSERT_TRUE(result) << result.error().message.c_str();
    ASSERT_FALSE(result->rejection) << result->rejection->error.message.c_str();
    const auto *note = master.find_cr({1, 4}, 0);
    ASSERT_TRUE(note && note->is_chord());
    EXPECT_EQ(note->actual_ticks(), (mu::engraving::Fraction{1, 4}));
    EXPECT_EQ(mu::engraving::to_chord(note)->notes().front()->pitch(), 60);
}

TEST(Edit, InstrumentCatalogMatchesAddedParts) {
    const auto catalog = g_engine->instruments();
    loia::HashSet<std::string> ids;
    for (const auto &entry : catalog) EXPECT_TRUE(ids.insert(engrave::harness::to_std(entry.id)).second) << entry.id.c_str();

    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);

    struct Expected {
        std::string_view id;
        int staves;
        int diatonic;
        int chromatic;
        bool drums;
    };

    for (const Expected expected : {Expected{"piano", 2, 0, 0, false},
                                    {"bb-clarinet", 1, -1, -2, false},
                                    {"horn", 1, -4, -7, false},
                                    {"drumset", 1, 0, 0, true},
                                    {"percussion-synthesizer", 1, 0, 0, true}}) {
        SCOPED_TRACE(expected.id);
        const auto entry = std::ranges::find(catalog, loia::String(expected.id.data(), expected.id.size()), &engrave::InstrumentInfo::id);
        ASSERT_NE(entry, catalog.end());
        EXPECT_EQ(entry->staff_count, expected.staves);
        EXPECT_EQ(entry->transpose.diatonic, expected.diatonic);
        EXPECT_EQ(entry->transpose.chromatic, expected.chromatic);
        EXPECT_EQ(entry->uses_drumset, expected.drums);
        EXPECT_FALSE(entry->group_id.empty());
        if (expected.id == "piano") EXPECT_EQ(entry->name, "Piano");

        const auto added = document.edit(batch_of(engrave::AddPart{entry->id}));
        ASSERT_TRUE(added) << added.error().message.c_str();
        ASSERT_EQ(added->applied, 1u);
        const auto &part = *master.parts().back();
        EXPECT_EQ(part.nstaves(), expected.staves);
        const auto &instrument = *part.instrument();
        EXPECT_EQ(engrave::harness::to_std(instrument.id()), expected.id);
        EXPECT_EQ(instrument.transpose().diatonic, expected.diatonic);
        EXPECT_EQ(instrument.transpose().chromatic, expected.chromatic);
        if (!expected.drums) {
            EXPECT_TRUE(entry->drums.empty());
            EXPECT_EQ(instrument.drumset(), nullptr);
            continue;
        }
        const auto *kit = instrument.drumset();
        ASSERT_NE(kit, nullptr);
        const auto bass = std::ranges::find(entry->drums, 35, &engrave::DrumInfo::key);
        ASSERT_NE(bass, entry->drums.end());
        EXPECT_EQ(bass->name, expected.id == "drumset" ? "Bass Drum 2" : "Acoustic Bass Drum");
        EXPECT_EQ(bass->line, 8);
        EXPECT_EQ(bass->default_voice, 1);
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

TEST(Edit, NoteEntryRejectsAStaffRemovedByThePrefix) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto part = engrave::from_engine(master.parts().front()->eid());
    ASSERT_TRUE(document.edit(batch_of(engrave::AddStaff{part})));
    const auto staff = engrave::from_engine(master.staff(1)->eid());
    const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 1, 0, {0, 1}, "ChordRest"};
    const auto result = document.edit(batch_of(engrave::RemoveStaff{staff}, engrave::EnterNotes{at, {1, 4}, pitches_of(60)}));
    ASSERT_TRUE(result);
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->applied, 1u);
    EXPECT_EQ(result->rejection->op_index, 1u);
    EXPECT_EQ(result->rejection->error.code, ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(master.nstaves(), 1u);
    EXPECT_FALSE(engrave::resolve(master, staff));
    EXPECT_TRUE(master.first_measure()->is_full_measure_rest());
    EXPECT_TRUE(document.edit({}));
}

TEST(Edit, UnnotatableDurationLeavesTheColoredMeasureRest) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto rest = engrave::from_engine(master.find_cr({0, 1}, 0)->eid());
    const engrave::SegmentAddress at{engrave::from_engine(master.first_measure()->eid()), 0, 0, {0, 1}, "ChordRest"};
    const auto result =
        document.edit(batch_of(SetProperty{rest, "color", Color{255, 0, 0}}, engrave::EnterNotes{at, {1, 3}, pitches_of(60, 64)}));
    ASSERT_TRUE(result);
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->applied, 1u);
    EXPECT_EQ(result->rejection->op_index, 1u);
    EXPECT_EQ(result->rejection->error.code, ErrorCode::INVALID_ARGUMENT);
    EXPECT_TRUE(master.first_measure()->is_full_measure_rest());
    EXPECT_EQ(property(document, rest, "color"), (engrave::Value{Color{255, 0, 0}}));
    EXPECT_TRUE(document.edit({}));
}

TEST(Edit, MultinoteEntryUsesTheTupletsActualDurationAtTheBarline) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = engrave::harness::master_of(document);
    const auto measure = engrave::from_engine(master.first_measure()->eid());
    const engrave::SegmentAddress at{measure, 0, 0, {0, 1}, "ChordRest"};
    ASSERT_TRUE(document.edit(batch_of(engrave::EnterNotes{at, {3, 4}, pitches_of(60)})));
    const auto rest = engrave::from_engine(master.find_cr({3, 4}, 0)->eid());
    ASSERT_TRUE(document.edit(batch_of(engrave::AddTuplet{rest, rest, 3, 2})));
    const engrave::SegmentAddress inside{measure, 0, 0, {5, 6}, "ChordRest"};
    const auto result = document.edit(batch_of(engrave::EnterNotes{inside, {1, 4}, pitches_of(60, 64)}));
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_FALSE(result->rejection);
    const auto *entered = master.find_cr({5, 6}, 0);
    ASSERT_TRUE(entered && entered->is_chord());
    EXPECT_EQ(entered->ticks(), (mu::engraving::Fraction{1, 4}));
    EXPECT_EQ(entered->actual_ticks(), (mu::engraving::Fraction{1, 6}));
    std::vector<int> pitches;
    for (const auto *note : mu::engraving::to_chord(entered)->notes()) {
        pitches.push_back(note->pitch());
        EXPECT_EQ(note->tie_for(), nullptr);
    }
    EXPECT_EQ(pitches, (std::vector<int>{60, 64}));
}

TEST(Edit, RejectionCommitsOnlyTheCompletedPrefix) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    const auto note = find_id(**document, "Note");
    const auto measures = (*document)->outline()->measures.size();
    const auto result = (*document)->edit(batch_of(engrave::InsertMeasures{loia::nullopt, 1}, engrave::Remove{note}, engrave::Remove{note},
                                                   engrave::InsertMeasures{loia::nullopt, 2}));
    ASSERT_TRUE(result) << result.error().message.c_str();
    EXPECT_EQ(result->applied, 2u);
    ASSERT_TRUE(result->rejection);
    EXPECT_EQ(result->rejection->op_index, 2u);
    EXPECT_EQ(result->rejection->error.code, ErrorCode::STALE_HANDLE);
    EXPECT_FALSE(result->rejection->error.poisoned);
    EXPECT_EQ((*document)->revision(), 2u);
    EXPECT_EQ((*document)->outline()->measures.size(), measures + 1);
    EXPECT_FALSE(engrave::resolve(engrave::harness::master_of(**document), note));
    ASSERT_EQ(result->ops.size(), 2u);
    ASSERT_FALSE(result->ops[0].created.empty());
    ASSERT_TRUE(result->ops[0].created[0]);
    const auto inserted = engrave::from_engine(engrave::harness::master_of(**document).last_measure()->eid());
    EXPECT_EQ(*result->ops[0].created[0], inserted);
    EXPECT_NE(std::ranges::find(result->created, inserted), result->created.end());
    const auto next = find_id(**document, "Note");
    ASSERT_TRUE((*document)->edit(batch_of(SetProperty{next, "color", Color{255, 0, 0}})));
    EXPECT_EQ(property(**document, next, "color"), (engrave::Value{Color{255, 0, 0}}));
}

// Native PATH commands use the same BatchGuard as public property batches;
// DRAW_PATH intentionally remains opaque in the public value codec.
using mu::engraving::ChordLine;
using mu::engraving::Pid;
using mu::engraving::PropertyValue;
using muse::draw::PainterPath;

ChordLine &chord_line(engrave::Document &document) {
    return *mu::engraving::to_chord_line(&engrave::harness::element(document, find_id(document, "ChordLine")));
}

void seed_controls(ChordLine &line) {
    line.read_source_offsets({muse::PointF(0.25, -0.5), muse::PointF(0.5, 0.25), muse::PointF(-0.75, 0.5), muse::PointF(1.0, -0.25)}, 1.0);
    line.set_modified(true);
}

PainterPath edited_path() {
    PainterPath path;
    path.move_to(1.0, 2.0);
    path.cubic_to(3.0, 5.0, 7.0, 11.0, 13.0, 17.0);
    path.line_to(19.0, 23.0); // Preserve a legacy path beyond an o1-o4 cubic.
    return path;
}

void expect_chord_line(const ChordLine &line, const ChordLine::AppearanceState &expected) {
    const auto actual = line.appearance_state();
    EXPECT_EQ(actual.linked, expected.linked);
    EXPECT_EQ(actual.offsets, expected.offsets);
    EXPECT_EQ(actual.modified, expected.modified);
    EXPECT_EQ(actual.length_x, expected.length_x);
    EXPECT_EQ(actual.length_y, expected.length_y);
    EXPECT_EQ(actual.controls, expected.controls);
    EXPECT_EQ(actual.legacy_path, expected.legacy_path);
    EXPECT_EQ(actual.flags, expected.flags);
    for (size_t i = 0; i < ChordLine::appearance_properties.size(); ++i) {
        // Offset/default paths are layout caches. Only legacy edited PATH is source.
        if (ChordLine::appearance_properties[i] == Pid::PATH && (expected.offsets || !expected.modified)) continue;
        EXPECT_EQ(actual.values[i], expected.values[i]);
    }
}

engrave::Result<engrave::EditResult> chord_line_batch(engrave::Document &document, engrave::api::Step step) {
    loia::Vec<engrave::api::Step> steps;
    steps.push_back(loia::move(step));
    return engrave::api::BatchGuard(document).run(loia::move(steps));
}

engrave::api::Step set_line(ChordLine &line, Pid pid, PropertyValue value) {
    return [&line, pid, value](engrave::api::EditContext &) -> engrave::Result<void> {
        line.change_property(pid, value);
        return {};
    };
}

TEST(ChordLineEdit, PathAssignmentResetAndMode) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &line = chord_line(**document);
    seed_controls(line);
    const auto source = line.appearance_state();
    ASSERT_TRUE(chord_line_batch(**document, set_line(line, Pid::PATH, PropertyValue::from_value(edited_path()))));
    EXPECT_FALSE(line.has_source_offsets());
    EXPECT_TRUE(line.modified());
    ASSERT_TRUE(chord_line_batch(**document, [&line](engrave::api::EditContext &) -> engrave::Result<void> {
        line.reset_property_linked(Pid::PATH);
        return {};
    }));
    EXPECT_FALSE(line.modified());
    EXPECT_FALSE(line.has_source_offsets());
    seed_controls(line);
    ASSERT_TRUE(chord_line_batch(**document, [&line](engrave::api::EditContext &) -> engrave::Result<void> {
        line.reset_property_linked(Pid::PATH);
        return {};
    }));
    EXPECT_TRUE(line.has_source_offsets());
    EXPECT_FALSE(line.modified());
    const loia::Array<muse::PointF, 4> zero{};
    EXPECT_EQ(line.source_offsets(), zero);
    seed_controls(line);
    ASSERT_TRUE(chord_line_batch(**document,
                                 set_line(line, Pid::SIZE_SPATIUM_DEPENDENT, !line.get_property(Pid::SIZE_SPATIUM_DEPENDENT).to_bool())));
    EXPECT_EQ(line.source_offsets(), source.controls);
}

TEST(ChordLineEdit, PathEditAndOffsetResetSurviveNativeReopen) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &line = chord_line(**document);
    seed_controls(line);
    ASSERT_TRUE(chord_line_batch(**document, set_line(line, Pid::PATH, PropertyValue::from_value(edited_path()))));
    const auto expected = edited_path();
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        SCOPED_TRACE(format == engrave::Format::MSCX ? "MSCX" : "MSCZ");
        const auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(saved->as_span(), {.format = format});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto &restored = chord_line(**reopened);
        EXPECT_FALSE(restored.has_source_offsets());
        EXPECT_TRUE(restored.modified());
        const auto actual = restored.get_property(Pid::PATH).value<PainterPath>();
        ASSERT_EQ(actual.element_count(), expected.element_count());
        for (size_t i = 0; i < expected.element_count(); ++i) {
            EXPECT_EQ(actual.element_at(i).type, expected.element_at(i).type);
            // The legacy Path writer stores decimal coordinates at its existing precision.
            EXPECT_NEAR(actual.element_at(i).x, expected.element_at(i).x, 1e-4);
            EXPECT_NEAR(actual.element_at(i).y, expected.element_at(i).y, 1e-4);
        }
    }
    seed_controls(line);
    ASSERT_TRUE(chord_line_batch(**document, [&line](engrave::api::EditContext &) -> engrave::Result<void> {
        line.reset_property_linked(Pid::PATH);
        return {};
    }));
    for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        SCOPED_TRACE(format == engrave::Format::MSCX ? "MSCX" : "MSCZ");
        const auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        auto reopened = g_engine->open(saved->as_span(), {.format = format});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto &restored = chord_line(**reopened);
        EXPECT_TRUE(restored.has_source_offsets());
        EXPECT_EQ(restored.source_offsets(), (loia::Array<muse::PointF, 4>{}));
    }
}

TEST(ChordLineEdit, StyleScalePreservesAuthoredPaths) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &line = chord_line(**document);
    seed_controls(line);
    auto &score = engrave::harness::master_of(**document);
    const auto before = line.appearance_state();
    const double old_spatium = score.style().spatium();
    ASSERT_TRUE(chord_line_batch(**document, [&score, old_spatium](engrave::api::EditContext &) -> engrave::Result<void> {
        score.change_style_val(mu::engraving::Sid::SPATIUM, old_spatium * 2.0);
        return {};
    }));
    for (size_t i = 0; i < 4; ++i) EXPECT_EQ(line.source_offsets()[i], before.controls[i] * 2.0);
}

TEST(ChordLineEdit, EmptyAssignmentIsNotReset) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &line = chord_line(**document);
    seed_controls(line);
    const auto before = line.appearance_state();
    ASSERT_TRUE(chord_line_batch(**document, set_line(line, Pid::PATH, PropertyValue::from_value(PainterPath()))));
    EXPECT_FALSE(line.has_source_offsets());
    EXPECT_TRUE(line.modified());
    EXPECT_TRUE(line.get_property(Pid::PATH).value<PainterPath>().is_empty());
}

TEST(ChordLineEdit, EmptyCachedPathAssignmentSwitchesRepresentation) {
    const auto source = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/chordline-offsets/offsets-500.mscx");
    auto opened = g_engine->open(source);
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto document = loia::move(*opened);
    auto &line = chord_line(*document);
    ASSERT_TRUE(line.has_source_offsets());
    line.set_property(Pid::CHORD_LINE_WAVY, true);
    engrave::harness::master_of(*document).do_layout();
    ASSERT_TRUE(line.get_property(Pid::PATH).value<PainterPath>().is_empty());
    const auto before = line.appearance_state();
    ASSERT_TRUE(chord_line_batch(*document, set_line(line, Pid::PATH, PropertyValue::from_value(PainterPath()))));
    EXPECT_FALSE(line.has_source_offsets());
    EXPECT_TRUE(line.modified());
}

TEST(ChordLineEdit, DefaultPathResetKeepsPartLinked) {
    const auto source = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/chordline-offsets/offsets-500.mscx");
    auto opened = g_engine->open(source);
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto document = loia::move(*opened);
    auto &master_line = chord_line(*document);
    ASSERT_FALSE(master_line.has_default_path());
    const auto initial_revision = document->revision();
    ASSERT_TRUE(document->edit(batch_of(ResetProperty{find_id(*document, "ChordLine"), "path"})));
    EXPECT_EQ(document->revision(), initial_revision + 1);
    ASSERT_TRUE(master_line.has_default_path());
    ASSERT_TRUE(document->edit(batch_of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{find_id(*document, "Part")})})));
    ChordLine *part_line = nullptr;
    for (auto *linked : master_line.link_list_for_property_propagation()) {
        if (linked->is_chord_line() && !linked->score()->is_master()) {
            part_line = mu::engraving::to_chord_line(linked);
            break;
        }
    }
    ASSERT_NE(part_line, nullptr);
    ASSERT_TRUE(part_line->has_default_path());
    ASSERT_TRUE(part_line->is_appearance_linked_to_master());
    const auto revision = document->revision();
    ASSERT_TRUE(document->edit(batch_of(ResetProperty{engrave::from_engine(part_line->eid()), "path"})));
    EXPECT_EQ(document->revision(), revision);
    EXPECT_TRUE(part_line->is_appearance_linked_to_master());
    ASSERT_TRUE(chord_line_batch(*document, set_line(master_line, Pid::VISIBLE, false)));
    EXPECT_FALSE(part_line->get_property(Pid::VISIBLE).to_bool());
}

TEST(ChordLineEdit, LegacyPathSurvivesDisplayCacheReplacement) {
    auto document = open(fixture_name);
    ASSERT_TRUE(document);
    auto &line = chord_line(**document);
    ASSERT_TRUE(chord_line_batch(**document, set_line(line, Pid::PATH, PropertyValue::from_value(edited_path()))));
    const auto before = line.appearance_state();
    const auto path = line.legacy_absolute_path();
    line.mutldata()->path = PainterPath();
    EXPECT_EQ(line.get_property(Pid::PATH), PropertyValue::from_value(path));
    expect_chord_line(line, before);
    std::unique_ptr<ChordLine> copy(line.clone());
    EXPECT_EQ(copy->legacy_absolute_path(), path);
    EXPECT_EQ(copy->get_property(Pid::PATH), PropertyValue::from_value(path));
}

TEST(Operations, CommittedCasesKeepTheirBehaviorAndNativeInterop) {
    for (const auto &op_case : engrave::harness::registered_cases()) {
        SCOPED_TRACE(op_case.name);
        const auto path = fixture(op_case.fixture);
        ASSERT_FALSE(path.empty());
        EXPECT_EQ(engrave::harness::run_case(*g_engine, op_case, path), "");
    }
}

// --- corpus -----------------------------------------------------------------------

} // namespace
