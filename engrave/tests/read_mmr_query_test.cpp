#include <loia/hash_map.h>

#include "importexport/midi/internal/midishared/midifile.h"
#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, MissingNativeDisplayIdentitiesAreFinalizedBeforeSaving) {
    auto source = mmr_source();
    const auto first_measure = source.find("<Measure>") + std::string("<Measure>").size();
    source.insert(first_measure, "<MeasureNumber><text>99</text></MeasureNumber>");
    auto opened = g_engine->open(as_bytes(source));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *number = master.first_measure()->mstaves().front().measure_number();
    ASSERT_NE(number, nullptr);
    EXPECT_FALSE(number->generated());
    EXPECT_TRUE(number->eid().is_valid());
    ASSERT_TRUE((*opened)->checkpoint("number"));
    auto legacy = mmr_source();
    const auto after_first = legacy.find("</Measure>") + std::string("</Measure>").size();
    legacy.insert(after_first, "<Measure><multiMeasureRest>2</multiMeasureRest><voice>"
                               "<KeySig><concertKey>3</concertKey><actualKey>3</actualKey></KeySig>"
                               "<Rest><durationType>measure</durationType></Rest></voice></Measure>");
    auto reopened = g_engine->open(as_bytes(legacy));
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    auto &restored = master_of(**reopened);
    EXPECT_EQ(restored.first_measure()->mm_rest(), nullptr);
    auto *key = restored.first_measure()->find_segment_r(mu::engraving::SegmentType::KEY_SIG, mu::engraving::Fraction(0, 1));
    ASSERT_NE(key, nullptr);
    ASSERT_NE(key->element(0), nullptr);
    EXPECT_EQ(mu::engraving::to_key_sig(key->element(0))->key(), mu::engraving::Key::A);
    EXPECT_EQ(restored.layout_state.whole_count + restored.layout_state.range_count, 0u);
    EXPECT_TRUE((*reopened)->checkpoint("mmr"));
}

TEST(Read, LegacyMmrLocksAndStaffTextRecoverAcrossEmbeddedExcerpt) {
    using namespace mu::engraving;
    const auto score = [](std::string_view first, std::string_view last, std::string_view display) {
        return to_std_string(
            loia::format(R"(<Score><Division>480</Division><Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part><Staff id="1">
<Measure><eid>{}</eid><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><multiMeasureRest>2</multiMeasureRest><eid>{}</eid><mmRestLast>{}</mmRestLast>
<MeasureNumber><text>91</text></MeasureNumber><MMRestRange><text>bars</text></MMRestRange><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><eid>{}</eid><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
<SystemLocks><systemLock><startMeasure>{}</startMeasure><endMeasure>{}</endMeasure></systemLock></SystemLocks></Score>)",
                         first, display, last, last, display, last));
    };
    auto input = score("A_A", "B_B", "C_C");
    input.insert(input.rfind("</Score>"), score("D_D", "E_E", "F_F"));
    auto opened = g_engine->open(as_bytes("<museScore version=\"5.00\">" + input + "</museScore>"));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    ASSERT_EQ(master.excerpts().size(), 1u);
    for (auto *source : master.score_list()) {
        EXPECT_EQ(source->first_measure()->mm_rest(), nullptr);
        const auto locks = source->system_locks()->all_locks();
        ASSERT_EQ(locks.size(), 1u);
        EXPECT_EQ(locks.front().start_mb(), source->first_measure());
        EXPECT_EQ(locks.front().end_mb(), source->last_measure());
        const auto &row = source->first_measure()->mstaves().front();
        ASSERT_NE(row.measure_number(), nullptr);
        ASSERT_NE(row.mm_range_text(), nullptr);
        EXPECT_EQ(row.measure_number()->xml_text(), "91");
        EXPECT_EQ(row.mm_range_text()->xml_text(), "[bars]");
    }
    const auto write = [&] {
        muse::io::Buffer buffer;
        buffer.open(muse::io::IODevice::WRITE_ONLY);
        rw::WriteInOutData inout(&master);
        inout.ctx.set_inline_style(true);
        inout.ctx.set_inline_excerpts(true);
        EXPECT_TRUE(mu::engraving::write::Writer().write_score(&master, &buffer, &inout));
        return std::string(reinterpret_cast<const char *>(buffer.data().data()), buffer.data().size());
    };
    const auto cold = write();
    EXPECT_TRUE((*opened)->checkpoint("legacy-source"));
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
    EXPECT_EQ(write(), cold);
    for (auto *source : master.score_list()) {
        source->layout_data_store()->clear();
        EXPECT_EQ(source->system_locks()->all_locks().front().start_mb(), source->first_measure());
    }
}

TEST(Read, BoundedNativeWritePreservesDisabledAutoplace) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.style().set(mu::engraving::Sid::AUTOPLACE_ENABLED, false);
    auto *chord = mu::engraving::to_chord(master.first_measure()->first(mu::engraving::SegmentType::CHORD_REST)->element(0));
    chord->notes().front()->set_autoplace(false);
    auto complete = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(complete);
    const auto offset = std::string(reinterpret_cast<const char *>(complete->data()), complete->size()).find("<autoplace>0</autoplace>");
    ASSERT_NE(offset, std::string::npos);
    const auto limited = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = offset + 5}});
    ASSERT_FALSE(limited);
    EXPECT_EQ(limited.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_FALSE(master.style().style_b(mu::engraving::Sid::AUTOPLACE_ENABLED));
}

TEST(Read, MmrCopiesKeepSourceRepeatsTempoHarmonyAndBeamingGroups) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Style>"), "<createMultiMeasureRests>1</createMultiMeasureRests>");
    const auto begin = source.find("<Chord>");
    const auto end = source.find("</Chord>", begin) + std::string("</Chord>").size();
    source.replace(begin, end - begin, "<Rest><durationType>measure</durationType></Rest>");
    source.insert(source.find("</Measure>") + std::string("</Measure>").size(),
                  "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *marker = Factory::create_marker(first);
    marker->set_track(0);
    marker->set_marker_type(MarkerType::SEGNO);
    first->add(marker);
    auto *jump = Factory::create_jump(last);
    jump->set_track(0);
    jump->set_jump_type(JumpType::DS);
    last->add(jump);
    auto *segment = first->first(SegmentType::CHORD_REST);
    auto *tempo = Factory::create_tempo_text(segment);
    tempo->set_track(0);
    tempo->set_tempo(BeatsPerSecond(1.0));
    tempo->set_follow_text(false);
    segment->add(tempo);
    auto *harmony = Factory::create_harmony(segment);
    harmony->set_track(0);
    harmony->set_harmony("C");
    segment->add(harmony);
    master.parts().front()->update_harmony_channels(false);
    master.rebuild_midi_mapping();
    auto *signature = master.staff(0)->time_sig(Fraction(0, 1));
    ASSERT_NE(signature, nullptr);
    Groups custom;
    custom.add_stop(240, DurationType::V_EIGHTH, BeamMode::BEGIN);
    signature->set_groups(custom);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    master.do_layout();
    auto *display = first->mm_rest();
    ASSERT_NE(display, nullptr);
    EXPECT_EQ(jump->find_measure(), last);
    EXPECT_EQ(marker->find_measure(), first);
    EXPECT_EQ(tempo->find_measure(), first);
    EXPECT_EQ(harmony->find_measure(), first);
    ASSERT_NE(master.layout_copy(*tempo), nullptr);
    EXPECT_NE(master.layout_copy(*tempo), tempo);
    EXPECT_EQ(master.layout_copy(*tempo)->find_measure(), display);
    EXPECT_TRUE(master.layout_copy(*tempo)->is_layout_copy());
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_document(master);
    master.init_automation();
    EXPECT_EQ(master.repeat_list(true).ticks(), 2 * master.end_tick().ticks());
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(0).val, 1.0);
    EXPECT_EQ(master.staff(0)->time_sig(Fraction(0, 1)), signature);
    EXPECT_EQ(master.staff(0)->group(Fraction(0, 1)), custom);
    const auto annotations = segment->annotations();
    EXPECT_EQ(std::ranges::count(annotations, harmony), 1);
    EXPECT_EQ(std::ranges::count(annotations, tempo), 1);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    PlaybackScoreBuilder builder;
    using namespace muse::mpe;
    auto profile = loia::make_arc<ArticulationsProfile>();
    ArticulationPattern pattern;
    pattern.emplace(0, ArticulationPatternSegment(ArrangementPattern(hundred_percent, 0),
                                                  PitchPattern(ArticulationMap::expected_size, ten_percent, 0),
                                                  ExpressionPattern(ArticulationMap::expected_size, ten_percent, 0)));
    profile->set_pattern(ArticulationType::STANDARD, pattern);
    builder.profiles.profiles.fill(profile);
    auto playback = builder.build(&master);
    std::size_t chord_notes = 0;
    for (const auto &[id, events] : playback.tracks) chord_notes += events.notes.size();
    EXPECT_GT(chord_notes, 0u); // The source contains rests only; these are chord-symbol events.
}

TEST(Read, MmrRenderKeepsSemanticQueryAndOutlineSourceIdentity) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *segment = first->first(SegmentType::CHORD_REST);
    auto *tempo = Factory::create_tempo_text(segment);
    tempo->set_track(0);
    tempo->set_tempo(BeatsPerSecond(1.0));
    tempo->set_follow_text(false);
    tempo->set_xml_text("Andante");
    segment->add(tempo);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    engrave::assign_missing_ids(master);
    const auto id = engrave::from_engine(tempo->eid());
    const auto before = document.outline();
    ASSERT_TRUE(before);
    engrave::Query query;
    query.types = loia::Vec<loia::String>::of("Tempo", "TimeSig", "Clef");
    const auto before_items = document.query(query);
    ASSERT_TRUE(before_items);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    const auto after = document.outline();
    const auto after_items = document.query(query);
    ASSERT_TRUE(after);
    ASSERT_TRUE(after_items);
    ASSERT_EQ(after->signatures.size(), before->signatures.size());
    for (std::size_t i = 0; i < before->signatures.size(); ++i) {
        EXPECT_EQ(after->signatures[i].type, before->signatures[i].type);
        EXPECT_EQ(after->signatures[i].tick, before->signatures[i].tick);
        EXPECT_EQ(after->signatures[i].bpm, before->signatures[i].bpm);
    }
    ASSERT_EQ(after_items->elements.size(), before_items->elements.size());
    for (std::size_t i = 0; i < before_items->elements.size(); ++i) {
        const auto &a = before_items->elements[i];
        const auto &b = after_items->elements[i];
        EXPECT_EQ(a.id, b.id);
        EXPECT_EQ(a.measure, b.measure);
        EXPECT_EQ(a.tick, b.tick);
    }
    EXPECT_EQ(tempo->ownership_parent(), segment);
    EXPECT_TRUE(document.get(id, loia::Vec<loia::String>::of("text")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    query.layout_boxes = true;
    const auto boxes = document.query(query);
    ASSERT_TRUE(boxes);
    const auto found = std::ranges::find(boxes->elements, id, &engrave::ElementInfo::id);
    ASSERT_NE(found, boxes->elements.end());
    EXPECT_TRUE(found->box.has_value());
    ASSERT_NE(master.layout_copy(*tempo), nullptr);
    EXPECT_EQ(master.layout_copy(*tempo)->find_measure(), first->mm_rest());
    // Rebuild and dissolve overlays without deleting or registering source items.
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, false);
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    EXPECT_EQ(master.layout_copy(*tempo), nullptr);
    EXPECT_EQ(tempo->ownership_parent(), segment);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(master.layout_copy(*tempo), nullptr);
    segment->remove(tempo);
    delete tempo;
    master.set_layout_all();
    ASSERT_TRUE(document.page_count());
    EXPECT_TRUE(first->mm_rest()->first(SegmentType::CHORD_REST)->annotations().empty());
}

TEST(Read, InsertBeforeRenderedMmrKeepsTempoAndRepeatMarkersOnSourceMeasures) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *marker = Factory::create_marker(first);
    marker->set_track(0);
    marker->set_marker_type(MarkerType::SEGNO);
    first->add(marker);
    auto *jump = Factory::create_jump(last);
    jump->set_track(0);
    jump->set_jump_type(JumpType::DS);
    last->add(jump);
    auto *segment = first->first(SegmentType::CHORD_REST);
    auto *tempo = Factory::create_tempo_text(segment);
    tempo->set_track(0);
    tempo->set_tempo(BeatsPerSecond(1.0));
    tempo->set_follow_text(false);
    segment->add(tempo);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    engrave::assign_missing_ids(master);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::InsertMeasures{.before = engrave::Ref{engrave::from_engine(first->eid())}, .count = 1})}));
    EXPECT_EQ(tempo->find_measure(), first);
    EXPECT_EQ(marker->find_measure(), first);
    EXPECT_EQ(jump->find_measure(), last);
    EXPECT_EQ(tempo->tick(), Fraction(1, 1));
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(0).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(1920).val, 1.0);
    EXPECT_EQ(master.repeat_list(true).ticks(), 5 * whole_note_ticks);
    EXPECT_TRUE(document.get(engrave::from_engine(marker->eid()), loia::Vec<loia::String>::of("text")));
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, MmrBreathPauseSurvivesSourceLengthChangeWithoutLayout) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source()), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *segment = last->get_segment_r(SegmentType::BREATH, last->ticks());
    auto *breath = Factory::create_breath(segment);
    breath->set_track(0);
    breath->set_pause(1.0);
    segment->add(breath);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    const auto before = master.tempo_timeline(false).utick2utime(master.end_tick().ticks());
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(first->eid())}, "timesigActual", engrave::Fraction{2, 1}})}));
    EXPECT_EQ(breath->find_measure(), last);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(master.end_tick().ticks()), before + 2.0);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, ExcerptClonesSourceAfterRenderedMmrBoundaryBecomesStale) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(mmr_source(true)), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *jump = Factory::create_jump(last);
    jump->set_track(0);
    jump->set_jump_type(JumpType::DC);
    last->add(jump);
    master.set_layout_all();
    normalize_document(master);
    master.init_automation();
    engrave::assign_missing_ids(master);
    ASSERT_TRUE(document.page_count());
    ASSERT_NE(first->next_measure()->mm_rest(), nullptr);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(first->eid())}, "timesigActual", engrave::Fraction{2, 1}})}));
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *part_score = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part_score, nullptr);
    EXPECT_EQ(part_score->end_tick(), master.end_tick());
    EXPECT_EQ(part_score->last_measure()->tick(), master.last_measure()->tick());
    for (auto *measure = part_score->first_measure(); measure; measure = measure->next_measure()) EXPECT_EQ(measure->mm_rest(), nullptr);
    const auto found = std::ranges::find_if(part_score->last_measure()->el(), [](const auto *item) { return item->is_jump(); });
    ASSERT_NE(found, part_score->last_measure()->el().end());
    EXPECT_EQ((*found)->tick(), jump->tick());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    EXPECT_EQ(part_score->layout_state.whole_count + part_score->layout_state.range_count, 0u);
}

TEST(Read, NativeMasterExportLeavesGeneratedExcerptsCold) {
    for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        auto opened = g_engine->open(write470_fixture());
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        const auto outline = document.outline();
        ASSERT_TRUE(outline);
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
        ASSERT_EQ(master.excerpts().size(), 1u);
        auto *part = master.excerpts().front()->excerpt_score();
        ASSERT_NE(part, nullptr);
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, 0u);
        ASSERT_TRUE(document.export_score({.format = format}));
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, 0u);
        EXPECT_TRUE(master.pages().empty());
        EXPECT_TRUE(part->pages().empty());
        ASSERT_TRUE(document.export_score({.format = format}));
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_EQ(part->layout_state.whole_count + part->layout_state.range_count, 0u);
    }
}

TEST(Read, LegacyMmrMarkersRestoreTheCorrectSourceEndpoint) {
    using namespace mu::engraving;
    const auto fixture = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/mmr/legacy_source_ownership.mscx");
    for (const auto version : {"4.60", "5.00"}) {
        struct MarkerCase {
            const char *type;
            const char *style;
            const char *label;
            bool at_end;
        };

        for (const auto &[type, style, label, at_end] :
             {MarkerCase{"fine", "repeat_right", "fine", true}, MarkerCase{"coda", "repeat_right", "coda", true},
              MarkerCase{"user", "repeat_right", "custom-end", true}, MarkerCase{"user", "repeat_left", "custom-start", false}}) {
            SCOPED_TRACE(std::string(version) + ":" + label);
            auto source = read_text(fixture);
            source.replace(source.find("5.00"), 4, version);
            const auto jump = source.find("<Jump>");
            const auto jump_end = source.find("</Jump>", jump) + std::string("</Jump>").size();
            source.replace(jump, jump_end - jump,
                           loia::format("<Marker><style>{}</style><label>{}</label><markerType>{}</markerType><text>{}</text></Marker>",
                                        style, label, type, label)
                               .c_str());
            const bool fine = std::string_view(type) == "fine";
            source.insert(source.rfind("</Staff>"),
                          std::string("<Measure>") +
                              (fine ? "<Jump><jumpTo>start</jumpTo><playUntil>fine</playUntil><text>D.C. al Fine</text></Jump>" : "") +
                              "<voice><Rest><durationType>measure</durationType></Rest></voice></Measure>");
            auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
            ASSERT_TRUE(opened);
            auto &document = **opened;
            auto &master = master_of(document);
            auto *expected = at_end ? master.first_measure()->next_measure() : master.first_measure();
            const auto found = std::ranges::find_if(expected->el(), [](const auto *item) { return item->is_marker(); });
            ASSERT_NE(found, expected->el().end());
            EXPECT_EQ(to_marker(*found)->label(), label);
            EXPECT_EQ((*found)->tick(), expected->tick());
            if (fine) EXPECT_EQ(master.repeat_list(true).ticks(), 5 * whole_note_ticks);
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
            const auto saved = document.export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            auto reloaded = g_engine->open(*saved, {.format = engrave::Format::MSCX});
            ASSERT_TRUE(reloaded);
            auto &copy = master_of(**reloaded);
            auto *copy_measure = at_end ? copy.first_measure()->next_measure() : copy.first_measure();
            EXPECT_TRUE(std::ranges::any_of(copy_measure->el(), [](const auto *item) { return item->is_marker(); }));
            if (fine) EXPECT_EQ(copy.repeat_list(true).ticks(), 5 * whole_note_ticks);
        }
    }
}

TEST(Read, NativeLoadRestoresLegacyMmrSourceOwnershipBeforePlayback) {
    using namespace mu::engraving;
    const auto path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/mmr/legacy_source_ownership.mscx");
    auto opened = g_engine->open(path);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    auto *last = master.last_measure();
    auto *segment = first->first(SegmentType::CHORD_REST);
    const auto tempo = std::ranges::find_if(segment->annotations(), [](const auto *item) { return item->is_tempo_text(); });
    ASSERT_NE(tempo, segment->annotations().end());
    EXPECT_EQ((*tempo)->find_measure(), first);
    const auto jump = std::ranges::find_if(last->el(), [](const auto *item) { return item->is_jump(); });
    ASSERT_NE(jump, last->el().end());
    auto *breaths = last->find_segment_r(SegmentType::BREATH, last->ticks());
    ASSERT_NE(breaths, nullptr);
    ASSERT_NE(breaths->element(0), nullptr);
    EXPECT_EQ(breaths->element(0)->find_measure(), last);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(0).val, 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(master.end_tick().ticks()), 9.0);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
}

TEST(Read, NormalizeResolvesSpannerEndsAgainstRealMeasuresWithMmRests) {
    using namespace mu::engraving;
    auto source = read_text(write470_fixture());
    source.insert(source.find("</Style>"), "<createMultiMeasureRests>1</createMultiMeasureRests>");
    const auto chord_begin = source.find("<Chord>");
    const auto chord_end = source.find("</Chord>", chord_begin) + std::string("</Chord>").size();
    source.replace(chord_begin, chord_end - chord_begin, "<Rest><durationType>measure</durationType></Rest>");
    source.insert(source.find("</Measure>") + std::string("</Measure>").size(),
                  "<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>");
    auto opened = g_engine->open(as_bytes(source), {.format = engrave::Format::MSCX});
    ASSERT_TRUE(opened);
    ASSERT_TRUE((*opened)->page_count());
    auto &master = master_of(**opened);
    ASSERT_NE(master.first_measure(), master.last_measure());
    ASSERT_NE(master.first_measure()->mm_rest(), nullptr);
    std::array<Spanner *, 2> spanners{Factory::create_trill(master.dummy()), Factory::create_ottava(master.dummy())};
    for (auto *spanner : spanners) {
        spanner->set_track(0);
        spanner->set_track2(0);
        spanner->set_tick(Fraction(0, 1));
        spanner->set_tick2(master.end_tick());
        master.add_spanner(spanner, false);
    }
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master);
    for (auto *spanner : spanners) {
        ASSERT_NE(spanner->end_element(), nullptr);
        EXPECT_EQ(spanner->end_element()->find_measure(), master.last_measure());
        EXPECT_FALSE(spanner->has_layout_data());
    }
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    const auto &repeats = master.repeat_list(false);
    ASSERT_EQ(repeats.size(), 1u);
    EXPECT_EQ(repeats.front()->first_measure(), master.first_measure());
    EXPECT_EQ(repeats.front()->last_measure(), master.last_measure());
    for (auto *measure : repeats.front()->measure_list()) EXPECT_FALSE(measure->is_mm_rest());
}

TEST(Read, NormalizeRepairsLyricDurationsAndTieTicksWithoutLayout) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *lyrics = Factory::create_lyrics(chord);
    lyrics->set_track(chord->track());
    lyrics->set_ticks(Fraction(2, 1));
    chord->add(lyrics);
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master);
    EXPECT_EQ(lyrics->ticks(), Fraction(0, 1));
    EXPECT_EQ(lyrics->separator(), nullptr);
    EXPECT_FALSE(lyrics->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);

    auto tied = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
    ASSERT_TRUE(tied);
    auto &tie_score = master_of(**tied);
    std::vector<Tie *> ties;
    for (auto *object : engrave::document_objects(tie_score)) {
        if (object->is_note()) {
            if (auto *tie = to_note(object)->tie_for()) {
                ties.push_back(tie);
                tie->set_tick(Fraction(10, 1));
            }
        }
    }
    ASSERT_FALSE(ties.empty());
    tie_score.set_layout_all();
    const auto tie_count = tie_score.layout_state.whole_count + tie_score.layout_state.range_count;
    normalize_score(tie_score);
    for (auto *tie : ties) EXPECT_EQ(tie->tick(), tie->start_note()->chord()->tick());
    EXPECT_EQ(tie_score.layout_state.whole_count + tie_score.layout_state.range_count, tie_count);
}

TEST(Read, NormalizeKeepsOffNoteAnchorsOutOfSourceAndDoesNotLayOut) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *hairpin = Factory::create_hairpin(master.dummy());
    hairpin->set_track(0);
    hairpin->set_track2(0);
    hairpin->set_tick(Fraction(1, 4));
    hairpin->set_tick2(Fraction(3, 4));
    master.add_spanner(hairpin, false);
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    const auto objects = engrave::document_objects(master);
    normalize_score(master);
    EXPECT_EQ(engrave::document_objects(master), objects);
    EXPECT_EQ(master.first_measure()->find_segment(SegmentType::TIME_TICK, Fraction(1, 4)), nullptr);
    EXPECT_EQ(master.first_measure()->find_segment(SegmentType::TIME_TICK, Fraction(3, 4)), nullptr);
    EXPECT_FALSE(hairpin->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, ExplicitFullLayoutNormalizesLegacyDirectPitchChanges) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->notes().front();
    const int line = note->line();
    ASSERT_FALSE(master.normalize_state.dirty);
    note->set_pitch(note->pitch() + 12);
    master.do_layout();
    EXPECT_EQ(note->line(), line - 7);
}

TEST(Read, FullStaffSemanticNormalizationDoesNotLayOut) {
    using namespace mu::engraving;
    auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "four_flutes.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.parts()[1]->set_show(false);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(voices));
    auto *note = chord->notes().front();
    const int expected = note->line();
    note->set_line(invalid_line);
    master.set_layout_all();
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master, {.include_hidden_staves = false});
    EXPECT_EQ(note->line(), invalid_line);
    prepare_semantic_edit(master);
    EXPECT_EQ(note->line(), expected);
    EXPECT_TRUE(master.normalize_state.includes_hidden_staves);
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, SemanticNoteLineAndCrossMeasureUpdatesDoNotAllocateLayout) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *original = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    std::unique_ptr<Chord> chord(Factory::copy_chord(*original));
    auto *note = chord->notes().front();
    ASSERT_FALSE(note->has_layout_data());
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    note->set_line(invalid_line);
    note->update_line();
    EXPECT_NE(note->line(), invalid_line);
    EXPECT_FALSE(note->has_layout_data());
    chord->set_cross_measure(CrossMeasure::FIRST);
    EXPECT_TRUE(normalize_cross_measure(*chord, false));
    EXPECT_EQ(chord->cross_measure(), CrossMeasure::UNKNOWN);
    EXPECT_FALSE(normalize_cross_measure(*chord, false));
    EXPECT_FALSE(chord->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
}

TEST(Read, UnlaidElementsHaveImmutableTypedLayoutDefaults) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::unique_ptr<mu::engraving::Chord> first_owner(mu::engraving::Factory::create_chord(master.dummy()));
    auto &first = *first_owner;
    std::unique_ptr<mu::engraving::Chord> second_owner(mu::engraving::Factory::create_chord(master.dummy()));
    auto &second = *second_owner;
    const mu::engraving::Chord &query = first;
    const mu::engraving::EngravingItem &base_query = first;
    EXPECT_FALSE(first.has_layout_data());
    EXPECT_FALSE(second.has_layout_data());
    EXPECT_EQ(query.ldata(), second.ldata());
    EXPECT_EQ(base_query.ldata(), query.ldata());
    EXPECT_EQ(query.pos(), muse::PointF());
    EXPECT_TRUE(query.shape().empty());
    EXPECT_TRUE(query.ldata()->bbox().is_null());
    EXPECT_EQ(query.z(), mu::engraving::default_z(query.type()));
    // Reading a default must leave it unresolved; explicit copies preserve z separately.
    std::unique_ptr<mu::engraving::MeasureRepeat> z_probe(mu::engraving::Factory::create_measure_repeat(master.dummy()));
    EXPECT_EQ(z_probe->z(), mu::engraving::default_z(mu::engraving::ElementType::MEASURE_REPEAT));
    EXPECT_EQ(query.get_property(mu::engraving::Pid::Z).to_int(), query.z());
    EXPECT_FALSE(first.has_layout_data());
    mu::engraving::EngravingItem::disconnect_all_origin_items(&first);
    EXPECT_FALSE(first.has_layout_data());
    auto *data = first.mutldata();
    EXPECT_TRUE(first.has_layout_data());
    EXPECT_NE(data, second.ldata());
    data->set_pos(3.0, 4.0);
    EXPECT_EQ(query.pos(), muse::PointF(3.0, 4.0));
    EXPECT_EQ(second.pos(), muse::PointF());
    EXPECT_FALSE(second.has_layout_data());
}

TEST(Read, MeasureRepeatCopiesPreserveZWhenConvertedToRest) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    for (const bool read_source : {false, true}) {
        for (const int explicit_z : {-1, 4321}) {
            std::unique_ptr<mu::engraving::MeasureRepeat> repeat(mu::engraving::Factory::create_measure_repeat(master.dummy()));
            repeat->set_z(explicit_z);
            const int expected = explicit_z == -1 ? mu::engraving::default_z(mu::engraving::ElementType::MEASURE_REPEAT) : explicit_z;
            if (read_source) {
                EXPECT_EQ(repeat->z(), expected);
            }
            std::unique_ptr<mu::engraving::Rest> rest(mu::engraving::Factory::copy_rest(*repeat));
            EXPECT_EQ(rest->type(), mu::engraving::ElementType::REST);
            EXPECT_EQ(rest->z(), expected);
            loia::Vec<loia::u8> bytes;
            muse::io::Buffer buffer(&bytes);
            ASSERT_TRUE(buffer.open(muse::io::IODevice::WRITE_ONLY));
            {
                mu::engraving::XmlWriter xml(&buffer);
                mu::engraving::write::TWrite::write_property(rest.get(), xml, mu::engraving::Pid::Z);
                xml.flush();
            }
            const std::string serialized(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            EXPECT_NE(serialized.find("<z>" + std::to_string(expected) + "</z>"), std::string::npos);
        }
    }
}

TEST(Read, GraceNoteQueryResultsAreIndependent) {
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::unique_ptr<mu::engraving::Chord> chord_owner(mu::engraving::Factory::create_chord(master.dummy()));
    auto &chord = *chord_owner;
    auto *grace = mu::engraving::Factory::create_chord(master.dummy());
    grace->set_note_type(mu::engraving::NoteType::ACCIACCATURA);
    chord.add(grace);
    const auto &all = chord.grace_notes_before();
    ASSERT_EQ(all.size(), 1);
    EXPECT_EQ(all.front(), grace);
    EXPECT_TRUE(chord.grace_notes_before(true).empty());
    EXPECT_EQ(all.size(), 1);
    EXPECT_TRUE(chord.grace_notes_before(true).empty());
    auto *after = mu::engraving::Factory::create_chord(master.dummy());
    after->set_note_type(mu::engraving::NoteType::GRACE8_AFTER);
    after->set_grace_index(1);
    chord.add(after);
    auto *last = mu::engraving::Factory::create_chord(master.dummy());
    last->set_note_type(mu::engraving::NoteType::GRACE16_AFTER);
    last->set_grace_index(2);
    chord.add(last);
    const auto &after_all = chord.grace_notes_after();
    ASSERT_EQ(after_all.size(), 2);
    EXPECT_EQ(after_all.front(), last);
    EXPECT_EQ(after_all.back(), after);
    EXPECT_EQ(after_all.at(1), after);
    const loia::Vec<mu::engraving::Chord *> owned = after_all;
    EXPECT_EQ(owned, loia::Vec<mu::engraving::Chord *>::of(last, after));
    EXPECT_TRUE(chord.grace_notes_after(true).empty());
    EXPECT_EQ(after_all.size(), 2);
    EXPECT_FALSE(chord.has_layout_data());
}

TEST(Read, GraceGroupsAreOwnedByLayoutScope) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    Segment *segment = master.first_measure()->first(SegmentType::CHORD_REST);
    Chord *chord = to_chord(segment->element(0));
    add_test_grace(chord, NoteType::ACCIACCATURA);
    EXPECT_EQ(grace_group_count(&master), 0);
    // A retained segment clone has elements and empty attachment slots.
    std::unique_ptr<Segment> retained(segment->clone());
    {
        LayoutContext context(&master);
        ChordLayout::append_grace_notes(chord, context);
        const GraceNotesGroup *group = context.grace_group(chord, false);
        ASSERT_NE(group, nullptr);
        EXPECT_EQ(group->parent(), chord);
        ASSERT_EQ(segment->pre_appended_item(0), group);
        {
            LayoutContext nested(&master);
            nested.update_grace_group(chord, false);
        }
        EXPECT_EQ(segment->pre_appended_item(0), group);
    }
    EXPECT_EQ(grace_group_count(&master), 0);
    EXPECT_THROW(
        {
            LayoutContext context(&master);
            ChordLayout::append_grace_notes(chord, context);
            throw std::runtime_error("unwind layout");
        },
        std::runtime_error);
    EXPECT_EQ(grace_group_count(&master), 0);
    master.do_layout();
    EXPECT_EQ(grace_group_count(&master), 0);
    // No edit invalidation is needed between runs, even for a hidden staff.
    master.parts().front()->set_show(false);
    Chord *grace = chord->grace_notes().front();
    chord->remove(grace);
    delete grace;
    master.do_layout();
    EXPECT_EQ(grace_group_count(&master), 0);
}

TEST(Read, GraceGroupsDoNotSurviveRepeatedScoreLayout) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/tab_grace_prebend.mscx"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    EXPECT_EQ(grace_group_count(&master), 0);
    auto baseline = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(baseline);
    for (int run = 0; run < 2; ++run) {
        master.do_layout();
        EXPECT_EQ(grace_group_count(&master), 0);
        auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered);
        EXPECT_EQ(rendered->pages, baseline->pages);
    }
}

TEST(Read, GraceSpacingIsIndependentOfPreviousLayoutContext) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    Measure *measure = master.first_measure();
    Segment *segment = measure->first(SegmentType::CHORD_REST);
    add_test_grace(to_chord(segment->element(0)), NoteType::ACCIACCATURA);
    master.do_layout();
    const auto expected = segment->staff_shape(0).size();
    for (int run = 0; run < 2; ++run) {
        {
            LayoutContext context(&master);
            MeasureLayout::update_grace_notes(measure, context);
            EXPECT_EQ(segment->staff_shape(0).size(), expected);
        }
        EXPECT_EQ(grace_group_count(&master), 0);
    }
}

TEST(Read, SlurGraceGroupsDoNotSurviveRepeatedScoreLayout) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/slurs.mscz"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    EXPECT_EQ(grace_group_count(&master), 0);
    auto baseline = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(baseline);
    for (int run = 0; run < 2; ++run) {
        master.do_layout();
        EXPECT_EQ(grace_group_count(&master), 0);
        auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
        ASSERT_TRUE(rendered);
        EXPECT_EQ(rendered->pages, baseline->pages);
    }
}

TEST(Read, GraceLayoutScopeClearsMovedSegmentAfterSourceDeletion) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto source = read_text(write470_fixture());
    const auto start = source.find("<Measure>");
    const auto end = source.find("</Measure>", start);
    ASSERT_NE(start, std::string::npos);
    ASSERT_NE(end, std::string::npos);
    std::string second = source.substr(start, end + std::string_view("</Measure>").size() - start);
    for (const auto &[from, to] : {std::pair{"C_C", "H_H"}, {"D_D", "I_I"}, {"E_E", "J_J"}, {"F_F", "K_K"}, {"G_G", "L_L"}}) {
        const auto pos = second.find(from);
        ASSERT_NE(pos, std::string::npos);
        second.replace(pos, std::char_traits<char>::length(from), to);
    }
    source.insert(end + std::string_view("</Measure>").size(), second);
    auto opened = g_engine->open(as_bytes(source));
    ASSERT_TRUE(opened);
    auto document = std::move(*opened);
    auto &master = master_of(*document);
    Measure *measure = master.first_measure();
    Measure *next = measure->next_measure();
    ASSERT_NE(next, nullptr);
    Segment *source_segment = measure->first(SegmentType::CHORD_REST);
    Chord *chord = to_chord(source_segment->element(0));
    Chord *grace = add_test_grace(chord, NoteType::GRACE8_AFTER);
    ASSERT_EQ(chord->end_tick(), measure->end_tick());
    Segment *clef_segment = measure->get_segment(SegmentType::CLEF, measure->end_tick());
    if (!clef_segment->element(0)) {
        Clef *clef = Factory::create_clef(clef_segment);
        clef->set_track(0);
        clef_segment->add(clef);
    }
    {
        LayoutContext context(&master);
        ChordLayout::append_grace_notes(chord, context);
        ASSERT_EQ(context.grace_group(chord, true)->appended_segment(), clef_segment);
        ASSERT_EQ(clef_segment->pre_appended_item(0), context.grace_group(chord, true));
        mutate_reparent_segment(clef_segment, next, Fraction(0, 1));
        ASSERT_EQ(clef_segment->measure(), next);
        chord->remove(grace);
        delete grace;
        source_segment->remove(chord);
        delete chord;
    }
    EXPECT_EQ(clef_segment->pre_appended_item(0), nullptr);
    EXPECT_EQ(grace_group_count(&master), 0);
}

TEST(Read, GraceLayoutScopeSurvivesDeletedNonemptyMergedSegment) {
    using namespace mu::engraving;
    using namespace mu::engraving::rendering::score;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    Measure *measure = master.first_measure();
    Chord *first = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
    first->set_duration_type(DurationType::V_HALF);
    first->set_ticks(Fraction(1, 2));
    Segment *segment = measure->get_segment(SegmentType::CHORD_REST, measure->tick() + Fraction(1, 2));
    Chord *second = Factory::copy_chord(*first);
    second->set_track(0);
    segment->add(second);
    Chord *after = add_test_grace(first, NoteType::GRACE8_AFTER);
    Chord *before = add_test_grace(second, NoteType::ACCIACCATURA);
    {
        LayoutContext context(&master);
        ChordLayout::append_grace_notes(first, context);
        ChordLayout::append_grace_notes(second, context);
        const GraceNotesGroup *merged = context.grace_group(first, true);
        ASSERT_EQ(segment->pre_appended_item(0), merged);
        ASSERT_EQ(merged->size(), 2);
        EXPECT_NE(std::find(merged->begin(), merged->end(), before), merged->end());
        measure->remove(segment);
        delete segment;
        // Group teardown must not dereference either the freed grace or segment.
    }
    EXPECT_EQ(grace_group_count(&master), 0);
    {
        LayoutContext context(&master);
        const GraceNotesGroup &fresh = context.update_grace_group(first, true);
        ASSERT_EQ(fresh.size(), 1);
        EXPECT_EQ(fresh.front(), after);
    }
    EXPECT_EQ(grace_group_count(&master), 0);
}

// Palette-only elements are ignored by both supported native readers.
TEST(Read, UnknownActionIconIsSkipped) {
    for (const std::string version : {"4.60", "5.00"}) {
        std::string fixture = read_text(write470_fixture());
        fixture.replace(fixture.find("4.70"), 4, version);
        const auto voice = fixture.find("<voice>") + std::string("<voice>").size();
        fixture.insert(voice, "<ActionIcon><action>insert-vbox</action></ActionIcon>");
        auto document = g_engine->open(as_bytes(fixture));
        ASSERT_TRUE(document) << document.error().message.c_str();
        auto saved = (*document)->export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved) << saved.error().message.c_str();
        const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
        EXPECT_EQ(xml.find("<ActionIcon>"), std::string::npos);
    }
}

TEST(Read, NativeViewModesRenderAsPagesAndRoundTrip) {
    auto baseline = g_engine->open(as_bytes(read_text(write470_fixture())));
    ASSERT_TRUE(baseline);
    auto expected = (*baseline)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(expected);
    auto baseline_saved = (*baseline)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(baseline_saved);
    auto baseline_reopened = g_engine->open(*baseline_saved);
    ASSERT_TRUE(baseline_reopened);
    auto expected_reopened = (*baseline_reopened)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(expected_reopened);
    for (const std::string version : {"4.60", "5.00"}) {
        for (const std::string mode : {"line", "system"}) {
            std::string fixture = read_text(write470_fixture());
            fixture.replace(fixture.find("4.70"), 4, version);
            fixture.insert(fixture.find("<Score>") + 7, "<layoutMode>" + mode + "</layoutMode>");
            auto document = g_engine->open(as_bytes(fixture));
            ASSERT_TRUE(document) << document.error().message.c_str();
            auto rendered = (*document)->render({.format = engrave::RenderFormat::SVG});
            ASSERT_TRUE(rendered) << rendered.error().message.c_str();
            EXPECT_EQ(rendered->pages, expected->pages);
            auto saved = (*document)->export_score({.format = engrave::Format::MSCX});
            ASSERT_TRUE(saved);
            const std::string xml(reinterpret_cast<const char *>(saved->data()), saved->size());
            EXPECT_NE(xml.find("<layoutMode>" + mode + "</layoutMode>"), std::string::npos);
            auto reopened = g_engine->open(*saved);
            ASSERT_TRUE(reopened);
            auto again = (*reopened)->render({.format = engrave::RenderFormat::SVG});
            ASSERT_TRUE(again);
            EXPECT_EQ(again->pages, expected_reopened->pages);
        }
    }
}

TEST(Read, InstrumentLabelNumberFlags500) {
    const auto path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "engrave/tests/data/upstream-label/show-number-short-500.mscx");
    const std::string fixture = read_text(path);
    constexpr std::string_view short_tag = "<showNumberShort>0</showNumberShort>";
    const auto position = fixture.find(short_tag);
    ASSERT_NE(position, std::string::npos);

    const auto check_flags = [](engrave::Document &document, bool long_flag, bool short_flag) {
        const auto &parts = master_of(document).parts();
        ASSERT_EQ(parts.size(), 1u);
        const auto *instrument = parts.front()->instrument();
        ASSERT_NE(instrument, nullptr);
        const auto &label = instrument->instrument_label();
        EXPECT_EQ(label.number(), 1);
        EXPECT_EQ(label.show_number_long(), long_flag);
        EXPECT_EQ(label.show_number_short(), short_flag);
    };
    const auto check_roundtrip = [&](const std::string &xml, bool long_flag, bool short_flag) {
        auto document = g_engine->open(as_bytes(xml), {.format = engrave::Format::MSCX});
        ASSERT_TRUE(document) << document.error().message.c_str();
        check_flags(**document, long_flag, short_flag);
        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            SCOPED_TRACE(format == engrave::Format::MSCX ? "MSCX" : "MSCZ");
            const auto saved = (*document)->export_score({.format = format, .native_version = "5.00"});
            ASSERT_TRUE(saved) << saved.error().message.c_str();
            auto reopened = g_engine->open(*saved, {.format = format});
            ASSERT_TRUE(reopened) << reopened.error().message.c_str();
            check_flags(**reopened, long_flag, short_flag);
        }
    };

    // The reported file omits showNumberLong: its default must stay true.
    {
        SCOPED_TRACE("short only; long defaults to true");
        check_roundtrip(fixture, true, false);
    }
    for (bool long_false : {false, true}) {
        SCOPED_TRACE(long_false ? "short omitted; long false" : "both flags omitted");
        std::string xml = fixture;
        xml.replace(position, short_tag.size(), long_false ? "<showNumberLong>0</showNumberLong>" : "");
        check_roundtrip(xml, !long_false, true);
    }
    for (bool long_flag : {false, true}) {
        for (bool short_flag : {false, true}) {
            for (bool short_first : {false, true}) {
                SCOPED_TRACE(loia::format("long={}, short={}, short_first={}", long_flag, short_flag, short_first).c_str());
                const auto long_xml = to_std_string(loia::format("<showNumberLong>{}</showNumberLong>", int(long_flag)));
                const auto short_xml = to_std_string(loia::format("<showNumberShort>{}</showNumberShort>", int(short_flag)));
                std::string xml = fixture;
                xml.replace(position, short_tag.size(), short_first ? short_xml + long_xml : long_xml + short_xml);
                check_roundtrip(xml, long_flag, short_flag);
            }
        }
    }
}

TEST(Read, RepeatRepairPublishesExplicitChanges) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    auto *session = master.mutation_session();
    auto *first = master.first_measure()->first(SegmentType::CHORD_REST)->element(0);
    auto *second_measure = master.first_measure()->next_measure();
    auto *second = second_measure->first(SegmentType::CHORD_REST)->element(0);
    auto *slur = Factory::create_slur(master.dummy());
    slur->set_start_element(first);
    slur->set_end_element(second);
    slur->set_track(0);
    slur->set_track2(0);
    slur->set_tick(first->tick());
    slur->set_ticks(second->tick() - first->tick());
    slur->set_incoming(true);
    session->begin();
    master.add_element_linked(slur);
    session->end();
    ASSERT_TRUE(slur->is_incoming());
    session->begin();
    mutate_property(second_measure, Pid::REPEAT_END, false);
    session->prepare_commit();
    EXPECT_FALSE(slur->is_incoming());
    session->end();
    EXPECT_FALSE(second_measure->repeat_end());
    EXPECT_FALSE(slur->is_incoming());
}

TEST(Read, RepeatChangeAndTieInOneBatchMatchSeparateBatches) {
    using namespace mu::engraving;
    std::vector<loia::Tuple<int, bool, bool>> expected;
    loia::Vec<loia::u8> expected_midi;
    for (bool combined : {false, true}) {
        auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *repeat_measure = master.first_measure()->next_measure();
        auto *note = to_chord(repeat_measure->first(SegmentType::CHORD_REST)->element(0))->up_note();
        const auto repeat_ref = engrave::Ref{engrave::from_engine(repeat_measure->eid())};
        const auto note_ref = engrave::Ref{engrave::from_engine(note->eid())};
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", false})}));
        if (combined) {
            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true}, engrave::AddTie{note_ref})}));
        } else {
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetProperty{repeat_ref, "repeatEnd", true})}));
            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::AddTie{note_ref})}));
        }
        ASSERT_NE(note->tie_for(), nullptr);
        ASSERT_NE(note->tie_for()->tie_jump_points(), nullptr);
        std::vector<loia::Tuple<int, bool, bool>> actual;
        for (const auto *point : *note->tie_for()->tie_jump_points()) {
            actual.emplace_back(point->note()->tick().ticks(), point->active(), point->following_note());
        }
        ASSERT_EQ(actual.size(), 2u);
        EXPECT_NE(to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie(), nullptr);
        const auto midi = document.export_score({.format = engrave::Format::MIDI});
        ASSERT_TRUE(midi);
        if (!combined) {
            expected = actual;
            expected_midi = *midi;
        } else {
            EXPECT_EQ(actual, expected);
            EXPECT_EQ(*midi, expected_midi);
        }
        const auto saved = document.export_score({.format = engrave::Format::MSCX});
        ASSERT_TRUE(saved);
        auto reopened = g_engine->open(*saved, {.format = engrave::Format::MSCX});
        ASSERT_TRUE(reopened);
        auto &reloaded = master_of(**reopened);
        EXPECT_NE(to_chord(reloaded.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note()->incoming_partial_tie(),
                  nullptr);
    }
}

TEST(Read, ActualMeasureLengthRefreshesFollowingTempo) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(repeat_edit_xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *measure = master.first_measure()->next_measure();
    auto *following = measure->next_measure();
    EXPECT_EQ(following->tick().ticks(), 3840);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(3839).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(3840).val, 1.0);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::SetProperty{engrave::Ref{engrave::from_engine(measure->eid())}, "timesigActual", engrave::Fraction{1, 2}})}));
    EXPECT_EQ(following->tick().ticks(), 2880);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(2879).val, 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).tempo(2880).val, 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).tempo(5760).val, 1.0);
}

TEST(Read, PlaybackFinalizationPublishesStableReadsAndReplay) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time></attributes>
<direction><sound tempo="120"/></direction>
<barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    auto *session = master.mutation_session();
    const auto before = music::dump_json(music::semantic_dump(&master), 1);
    const AutomationCurveMap automation = (*master.automation_data())->curves();
    const auto count = layout_count(master);
    const auto *first = master.repeat_list(true).front();
    for (int i = 0; i < 4; ++i) {
        for (bool expand : {false, true}) {
            const auto &repeats = master.repeat_list(expand);
            const auto &tempo = master.tempo_timeline(expand);
            EXPECT_EQ(repeats.utick2tick(1920), expand ? 0 : 1920);
            EXPECT_DOUBLE_EQ(tempo.utick2utime(1920), 2.0);
            EXPECT_EQ(tempo.utime2utick(2.0), 1920);
            EXPECT_DOUBLE_EQ(tempo.tempo(0).val, 2.0);
        }
    }
    EXPECT_EQ(master.repeat_list(true).front(), first);
    EXPECT_TRUE((*master.automation_data())->curves() == automation);
    EXPECT_EQ(layout_count(master), count);
    EXPECT_EQ(music::dump_json(music::semantic_dump(&master), 1), before);

    session->begin();
    mutate_property(master.first_measure(), Pid::REPEAT_COUNT, 3);
    session->end();
    EXPECT_EQ(master.repeat_list(true).ticks(), 5760);
    EXPECT_EQ(master.repeat_list(false).ticks(), 1920);

    TempoText *mark = nullptr;
    master.scan_elements([&mark](EngravingItem *item) {
        if (item->is_tempo_text()) mark = to_tempo_text(item);
    });
    ASSERT_NE(mark, nullptr);
    const auto midi_before = document.export_score({.format = engrave::Format::MIDI});
    ASSERT_TRUE(midi_before);
    session->begin();
    mutate_property(mark, Pid::TEMPO, BeatsPerSecond(1.0));
    session->end();
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 4.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 4.0);
    const auto midi_after = document.export_score({.format = engrave::Format::MIDI});
    ASSERT_TRUE(midi_after);
    EXPECT_NE(*midi_after, *midi_before);
    ASSERT_TRUE(master.set_tempo_multiplier(BeatsPerSecond(2.0)));
    master.init_automation();
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 2.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 2.0);
    TempoTimeline override;
    override.rebuild(TempoValues::of(loia::Pair{0, 4.0}), {});
    master.set_tempo_timeline_override(override);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 1.0);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(false).utick2utime(1920), 1.0);
    master.set_tempo_timeline_override(loia::nullopt);
    EXPECT_DOUBLE_EQ(master.tempo_timeline(true).utick2utime(1920), 2.0);
    AutomationPoint point;
    point.value.out_value = normalize_tempo(BeatsPerSecond(3.0));
    auto edits = AutomationPointEdits::of(AutomationPointEdit{480, AutomationPointEdit::SetPoint{point}});
    master.apply_automation_points(tempo_key, edits);
    const auto authored = (*master.automation_data())->curve(tempo_key).at(480);
    master.init_automation();
    EXPECT_EQ((*master.automation_data())->curve(tempo_key).at(480), authored);
    EXPECT_FALSE((*master.automation_data())->curve(tempo_key).at(480).generated);
    const auto measures = document.query({.types = loia::Vec<loia::String>::of("Measure")});
    ASSERT_TRUE(measures);
    ASSERT_FALSE(measures->elements.empty());
    ASSERT_TRUE(document.edit(
        {loia::Vec<engrave::Op>::of(engrave::InsertMeasures{.before = engrave::Ref{measures->elements.front().id}, .count = 1})}));
    const auto shifted_data = master.automation_data();
    const auto &shifted = (*shifted_data)->curve(tempo_key);
    ASSERT_TRUE(shifted.contains(2400));
    EXPECT_EQ(shifted.at(2400), authored);
}

TEST(Read, VoltaAndJumpReplayPublishesRepeatState) {
    using namespace mu::engraving;

    struct ReplayCase {
        const char *type;
        Pid property;
        PropertyValue replacement;
        const char *fixture;
    };

    for (const auto &[type, property, replacement, fixture] :
         {ReplayCase{"Volta", Pid::VOLTA_ENDING, PropertyValue::from_value(loia::Vec<int>::of(2)),
                     "tests/data/inputs/golden/repeat_with_2_voltas.mscx"},
          ReplayCase{"Jump", Pid::JUMP_TO, PropertyValue(loia::String("invalid-target")),
                     "src/engraving/tests/playback/playbackmodel_data/da_capo_al_fine/da_capo_al_fine.mscx"}}) {
        auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, fixture));
        ASSERT_TRUE(document) << type;
        auto &master = master_of(**document);
        EngravingItem *target = nullptr;
        master.scan_elements([&](EngravingItem *item) {
            if ((std::string_view(type) == "Volta" && item->is_volta()) || (std::string_view(type) == "Jump" && item->is_jump()))
                target = item;
        });
        if (std::string_view(type) == "Volta") {
            for (const auto &[tick, spanner] : master.spanner()) {
                if (spanner->is_volta() && (!target || spanner->tick() < target->tick())) target = spanner;
            }
        }
        ASSERT_NE(target, nullptr) << type;
        auto signature = [&master] {
            std::vector<int> result;
            for (const auto *segment : master.repeat_list(true)) {
                result.insert(result.end(), {segment->tick, segment->utick, segment->len(), segment->playback_count});
            }
            return result;
        };
        const auto before = signature();
        auto *session = master.mutation_session();
        session->begin();
        mutate_property(target, property, replacement);
        session->end();
        const auto after = signature();
        EXPECT_NE(after, before) << type;
        // An explicit independent rebuild must agree with the already published state.
        master.invalidate_repeat_list();
        master.update_repeat_list(false);
        EXPECT_EQ(signature(), after) << type;
    }
}

TEST(Read, GeometryBoundaryReusesFreshLayout) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    master.invalidate_layout(mu::engraving::Fraction(0, 1), mu::engraving::Fraction(-1, 1));
    const auto count = layout_count(master);
    ASSERT_TRUE((*document)->render({}));
    EXPECT_EQ(layout_count(master), count + 1);
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE((*document)->render({}));
        ASSERT_TRUE((*document)->page_count());
        ASSERT_TRUE((*document)->positions(engrave::PositionKind::MEASURE));
        ASSERT_TRUE((*document)->query({.types = loia::Vec<loia::String>::of("Note"), .layout_boxes = true}));
        ASSERT_TRUE((*document)->export_score({.format = engrave::Format::MSCX}));
    }
    EXPECT_EQ(layout_count(master), count + 1);
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto after_edit = layout_count(master);
    EXPECT_EQ(after_edit, count + 1); // Edits preserve pending geometry until the boundary.
    ASSERT_TRUE((*document)->render({}));
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), after_edit + 1);
}

TEST(Read, DirtyLayoutRangeSurvivesCommandReset) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_TRUE((*document)->page_count());
    using mu::engraving::Fraction;
    master.set_layout(Fraction(1, 4), 0);
    master.cmd_state().reset();
    master.set_layout(Fraction(3, 4), 0);
    master.cmd_state().reset();
    EXPECT_TRUE(master.layout_state.dirty);
    EXPECT_EQ(master.layout_state.start, Fraction(1, 4));
    EXPECT_EQ(master.layout_state.end, Fraction(3, 4));
    const auto count = layout_count(master);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), count + 1);
    EXPECT_FALSE(master.layout_state.dirty);
    ASSERT_TRUE((*document)->page_count());
    EXPECT_EQ(layout_count(master), count + 1);
}

TEST(Read, LayoutRangeIncludesEveryOverlappingSpanner) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    using mu::engraving::Fraction;
    // Neither endpoint of the union belongs to every spanner. The previous
    // loop discarded the earlier interval's extension on every iteration.
    for (const auto &range : {std::pair{Fraction(0, 1), Fraction(3, 4)}, std::pair{Fraction(1, 4), Fraction(1, 1)}}) {
        auto *hairpin = mu::engraving::Factory::create_hairpin(master.dummy());
        hairpin->set_track(0);
        hairpin->set_tick(range.first);
        hairpin->set_tick2(range.second);
        master.add_spanner(hairpin);
    }
    master.layout_state.dirty = false; // Isolate expansion from insertion dirtiness.
    master.do_layout_range(Fraction(1, 2), Fraction(5, 8));
    EXPECT_EQ(master.layout_state.last_start, Fraction(0, 1));
    EXPECT_GE(master.layout_state.last_end, Fraction(1, 1));
}

// Replacement keeps a full layout pending. Counter deltas are meaningful within
// each Score lifetime, not across project replacement.

TEST(Read, PositionsExpandRepeatsInRawPageUnitsWithoutEditing) {
    constexpr std::string_view xml = R"(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes><barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><repeat direction="backward"/></barline></measure></part>
</score-partwise>)";
    auto opened = g_engine->open(as_bytes(xml), {.format = engrave::Format::MUSIC_XML});
    ASSERT_TRUE(opened);
    auto &document = **opened;
    const auto revision = document.revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = document.positions(kind);
        ASSERT_TRUE(positions);
        ASSERT_EQ(positions->elements.size(), 1u);
        ASSERT_EQ(positions->events.size(), 2u);
        EXPECT_EQ(positions->elements[0].id, 0);
        EXPECT_EQ(positions->elements[0].page, 0);
        EXPECT_EQ(positions->events[0].elid, 0);
        EXPECT_EQ(positions->events[0].position, 0);
        EXPECT_EQ(positions->events[1].elid, 0);
        EXPECT_EQ(positions->events[1].position, 2000);
        EXPECT_GT(positions->page_width, 9000.0);
        EXPECT_LT(positions->page_width, 11000.0);
        EXPECT_GT(positions->page_height, 12000.0);
        EXPECT_GT(positions->elements[0].sy, 0.0);
        if (kind == engrave::PositionKind::SEGMENT) {
            EXPECT_EQ(positions->elements[0].x, loia::trunc(positions->elements[0].x));
            EXPECT_EQ(positions->elements[0].y, loia::trunc(positions->elements[0].y));
        }
    }
    EXPECT_EQ(document.revision(), revision);
}

TEST(Read, PositionsUsePageLocalCoordinatesOnLaterPages) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "slurs.mscz"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto pages = (*document)->page_count();
    ASSERT_TRUE(pages);
    ASSERT_GE(*pages, 2);
    const auto positions = (*document)->positions(engrave::PositionKind::MEASURE);
    ASSERT_TRUE(positions);
    EXPECT_NEAR(positions->page_width, 9921.264, 1.0);
    EXPECT_NEAR(positions->page_height, 1417.32, 1.0);
    const auto second_page = std::ranges::find_if(positions->elements, [](const auto &e) { return e.page == 1; });
    ASSERT_NE(second_page, positions->elements.end());
    EXPECT_NEAR(second_page->x, 708.6612, 1.0);
    EXPECT_NEAR(second_page->y, 578.6674, 1.0);
    EXPECT_LT(second_page->y, positions->page_height);
    for (const auto &element : positions->elements) {
        EXPECT_GE(element.page, 0);
        EXPECT_LT(element.page, *pages);
    }
    EXPECT_EQ((*document)->revision(), 1u);
}

TEST(Read, PositionCaptureLimitsAndCancellation) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto original = (*document)->positions(kind);
        ASSERT_TRUE(original);
        ASSERT_FALSE(original->elements.empty());
        const auto size = engrave::position_payload_bytes(*original);
        ASSERT_GT(size, 0u);
        const auto rejected = (*document)->positions(kind, {}, {.max_bytes = size - 1});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "position payload limit");
        const auto bounded = (*document)->positions(kind, {}, {.max_bytes = size + 1});
        ASSERT_TRUE(bounded);
        EXPECT_EQ(bounded->page_width, original->page_width);
        EXPECT_EQ(bounded->page_height, original->page_height);
        ASSERT_EQ(bounded->elements.size(), original->elements.size());
        ASSERT_EQ(bounded->events.size(), original->events.size());
        for (std::size_t i = 0; i < bounded->elements.size(); ++i) {
            const auto &a = bounded->elements[i];
            const auto &b = original->elements[i];
            EXPECT_EQ(a.id, b.id);
            EXPECT_EQ(a.page, b.page);
            EXPECT_DOUBLE_EQ(a.x, b.x);
            EXPECT_DOUBLE_EQ(a.y, b.y);
            EXPECT_DOUBLE_EQ(a.sx, b.sx);
            EXPECT_DOUBLE_EQ(a.sy, b.sy);
        }
        for (std::size_t i = 0; i < bounded->events.size(); ++i) {
            EXPECT_EQ(bounded->events[i].elid, original->events[i].elid);
            EXPECT_EQ(bounded->events[i].position, original->events[i].position);
        }
        ASSERT_FALSE(original->events.empty());
        const std::size_t elements = original->elements.size();
        const auto pass = elements + original->events.size();
        for (const std::size_t stop : {3uz, 3 + elements, 3 + pass, 3 + pass + elements, 3 + 2 * pass}) {
            std::size_t checks = 0;
            const auto cancelled = (*document)->positions(kind, {}, {.cancelled = [&] { return ++checks == stop; }});
            ASSERT_FALSE(cancelled);
            EXPECT_EQ(cancelled.error().code, ErrorCode::CANCELLED);
            EXPECT_EQ(cancelled.error().message, "position capture cancelled");
            EXPECT_EQ(checks, stop);
        }
    }
}

TEST(Read, ExcerptPositionsMatchTheLegacyWriterAndSelectionErrors) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_FALSE(outline->excerpts.empty());
    const engrave::ScoreSel excerpt{outline->excerpts.front().id};
    const auto revision = (*document)->revision();
    for (const auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
        const auto positions = (*document)->positions(kind, excerpt);
        ASSERT_TRUE(positions);
        ASSERT_FALSE(positions->elements.empty());
        const auto pages = (*document)->page_count(excerpt);
        ASSERT_TRUE(pages);
        auto selected = engrave::select_score(master_of(**document), excerpt);
        ASSERT_TRUE(selected);
        const auto legacy = music::score_positions(*selected, kind == engrave::PositionKind::SEGMENT);
        EXPECT_DOUBLE_EQ(positions->page_width, music::json_as<double>(music::json_at(music::json_at(legacy, "pageSize"), "width")));
        EXPECT_DOUBLE_EQ(positions->page_height, music::json_as<double>(music::json_at(music::json_at(legacy, "pageSize"), "height")));
        EXPECT_NEAR(positions->page_width, 9921.2598, 0.1);
        EXPECT_NEAR(positions->page_height, 14031.4961, 0.1);
        const auto &legacy_elements = music::json_at(legacy, "elements");
        const auto &legacy_events = music::json_at(legacy, "events");
        ASSERT_EQ(positions->elements.size(), legacy_elements.size());
        ASSERT_EQ(positions->events.size(), legacy_events.size());
        for (std::size_t i = 0; i < positions->elements.size(); ++i) {
            const auto &element = positions->elements[i];
            const auto &expected = legacy_elements[i];
            EXPECT_EQ(element.id, static_cast<int>(i));
            EXPECT_GE(element.page, 0);
            EXPECT_LT(element.page, *pages);
            EXPECT_DOUBLE_EQ(element.x, music::json_as<double>(music::json_at(expected, "x")));
            EXPECT_DOUBLE_EQ(element.y, music::json_as<double>(music::json_at(expected, "y")));
            EXPECT_DOUBLE_EQ(element.sx, music::json_as<double>(music::json_at(expected, "sx")));
            EXPECT_DOUBLE_EQ(element.sy, music::json_as<double>(music::json_at(expected, "sy")));
            EXPECT_EQ(element.page, music::json_as<int>(music::json_at(expected, "page")));
            if (kind == engrave::PositionKind::SEGMENT) {
                EXPECT_EQ(element.x, loia::trunc(element.x));
                EXPECT_EQ(element.y, loia::trunc(element.y));
            }
        }
        for (std::size_t i = 0; i < positions->events.size(); ++i) {
            EXPECT_EQ(positions->events[i].elid, music::json_as<int>(music::json_at(legacy_events[i], "elid")));
            EXPECT_EQ(positions->events[i].position, music::json_as<int>(music::json_at(legacy_events[i], "position")));
        }
    }
    EXPECT_EQ((*document)->revision(), revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {missing}), ErrorCode::NOT_FOUND, "missing score");
    const auto notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(notes);
    ASSERT_FALSE(notes->elements.empty());
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, {notes->elements.front().id}), ErrorCode::INVALID_ARGUMENT,
                "note is not a score");
    expect_code((*document)->positions(static_cast<engrave::PositionKind>(99)), ErrorCode::INVALID_ARGUMENT, "unknown kind");

    // Keep the removed score alive in the engine's id registry while checking
    // that it is no longer reachable from the document, then restore ownership.
    MasterScore &master = master_of(**document);
    auto *removed = master.excerpts().front();
    master.remove_excerpt(removed);
    expect_code((*document)->outline(excerpt), ErrorCode::STALE_HANDLE, "stale outline");
    expect_code((*document)->positions(engrave::PositionKind::MEASURE, excerpt), ErrorCode::STALE_HANDLE, "stale score");
    master.add_excerpt(removed);
}

TEST(Read, ExcerptExportsReopenAsIndependentScores) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "chordline_path.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto full = (*document)->outline();
    ASSERT_TRUE(full);
    ASSERT_GE(full->parts.size(), 2u);
    const engrave::Batch create{loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(full->parts[1].id)})};
    ASSERT_TRUE((*document)->edit(create));
    const auto with_excerpt = (*document)->outline();
    ASSERT_TRUE(with_excerpt);
    ASSERT_EQ(with_excerpt->excerpts.size(), 1u);
    const engrave::ScoreSel selection{with_excerpt->excerpts.front().id};
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{selection, "staffDistance", 9.0})}));
    const auto source = (*document)->outline(selection);
    ASSERT_TRUE(source);
    ASSERT_EQ(source->parts.size(), 1u);
    const auto source_notes = (*document)->query(
        {.score = selection, .types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
    ASSERT_TRUE(source_notes);
    ASSERT_FALSE(source_notes->elements.empty());
    const auto pitches = [](const engrave::QueryResult &notes) {
        std::vector<std::int64_t> result;
        for (const auto &note : notes.elements) {
            if (!note.props.empty()) result.push_back(loia::get<std::int64_t>(note.props.front().value));
        }
        std::ranges::sort(result);
        return result;
    };
    const auto revision = (*document)->revision();
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        SCOPED_TRACE(to_std_view(engrave::to_string(format)));
        const auto exported = (*document)->export_score({.format = format, .score = selection});
        ASSERT_TRUE(exported);
        if (format == engrave::Format::MSCX) {
            const std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
            EXPECT_EQ(xml.find("<linkedTo>"), std::string::npos) << "this one-staff excerpt must not refer to master-score elements";
            const auto bounded =
                (*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() + 1}});
            ASSERT_TRUE(bounded);
            EXPECT_EQ(*bounded, *exported);
            expect_code((*document)->export_score({.format = format, .score = selection, .capture = {.max_bytes = exported->size() - 1}}),
                        ErrorCode::RESOURCE_LIMIT, "standalone excerpt output limit");
        }
        auto reopened = g_engine->open(*exported, {.format = format});
        ASSERT_TRUE(reopened) << reopened.error().message.c_str();
        const auto part = (*reopened)->outline();
        ASSERT_TRUE(part);
        EXPECT_EQ(part->parts.size(), 1u);
        EXPECT_TRUE(part->excerpts.empty());
        if (format != engrave::Format::MIDI) {
            EXPECT_EQ(part->parts.front().name, source->parts.front().name);
            EXPECT_EQ(part->measure_count, source->measure_count);
            EXPECT_EQ(part->title, source->title);
        }
        const auto notes =
            (*reopened)->query({.types = loia::Vec<loia::String>::of("Note"), .props = loia::Vec<loia::String>::of("pitch")});
        ASSERT_TRUE(notes);
        EXPECT_EQ(pitches(*notes), pitches(*source_notes));
        if (format == engrave::Format::MSCX || format == engrave::Format::MSCZ) {
            EXPECT_DOUBLE_EQ(master_of(**reopened).style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val(), 9.0);
            EXPECT_EQ(master_of(**reopened).meta_tag("workTitle"), master_of(**document).meta_tag("workTitle"));
            EXPECT_EQ(master_of(**reopened).meta_tag("partName"), with_excerpt->excerpts.front().name);
        }
    }
    EXPECT_EQ((*document)->revision(), revision);
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = {missing}}), ErrorCode::NOT_FOUND,
                "missing excerpt export");
    const auto master_notes = (*document)->query({.types = loia::Vec<loia::String>::of("Note"), .limit = 1});
    ASSERT_TRUE(master_notes);
    ASSERT_FALSE(master_notes->elements.empty());
    expect_code((*document)->export_score({.format = engrave::Format::MUSIC_XML, .score = {master_notes->elements.front().id}}),
                ErrorCode::INVALID_ARGUMENT, "note is not an excerpt");
    auto *removed = master_of(**document).excerpts().front();
    master_of(**document).remove_excerpt(removed);
    expect_code((*document)->export_score({.format = engrave::Format::MSCZ, .score = selection}), ErrorCode::STALE_HANDLE,
                "stale excerpt export");
    master_of(**document).add_excerpt(removed);
}

TEST(Read, MscxMasterExportRetainsStyle) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto original = (*document)->outline();
    ASSERT_TRUE(original);
    ASSERT_FALSE(original->excerpts.empty());
    ASSERT_TRUE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::SetStyle{{}, "staffDistance", 9.0})}));
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(exported);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    EXPECT_DOUBLE_EQ(master_of(**reopened).style().style_s(mu::engraving::Sid::STAFF_DISTANCE).val(), 9.0);
    const auto outline = (*reopened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->excerpts.size(), original->excerpts.size());
    EXPECT_EQ(outline->excerpts.front().name, original->excerpts.front().name);
}

TEST(Read, ScoreCaptureLimitsAndCancellation) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    for (const auto format :
         {engrave::Format::MSCX, engrave::Format::MSCZ, engrave::Format::MUSIC_XML, engrave::Format::MXL, engrave::Format::MIDI}) {
        SCOPED_TRACE(to_std_view(engrave::to_string(format)));
        auto tick = std::time(nullptr) / 2;
        auto original = (*document)->export_score({.format = format});
        ASSERT_TRUE(original);
        ASSERT_FALSE(original->empty());
        auto bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        // ZIP stores the current time in two-second units. Retry a pair that
        // happened to straddle that boundary, so identical writers compare
        // exactly without masking any archive bytes.
        for (int attempt = 0;
             attempt < 2 && (format == engrave::Format::MSCZ || format == engrave::Format::MXL) && tick != std::time(nullptr) / 2;
             ++attempt) {
            tick = std::time(nullptr) / 2;
            original = (*document)->export_score({.format = format});
            ASSERT_TRUE(original);
            bounded = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() + 1}});
        }
        ASSERT_TRUE(bounded) << bounded.error().message.c_str();
        EXPECT_EQ(*bounded, *original);
        const auto rejected = (*document)->export_score({.format = format, .capture = {.max_bytes = original->size() - 1}});
        expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "score output limit");
        const auto workspace = (*document)->export_score({.format = format, .capture = {.max_working_bytes = 64}});
        expect_code(workspace, ErrorCode::RESOURCE_LIMIT, "score workspace limit");
        int checks = 0;
        const auto cancelled = (*document)->export_score({.format = format, .capture = {.cancelled = [&] { return ++checks == 20; }}});
        expect_code(cancelled, ErrorCode::CANCELLED, "cancelled score capture");
        EXPECT_EQ(checks, 20);
    }
    int checks = 0;
    EXPECT_THROW(std::ignore = (*document)->export_score({.format = engrave::Format::MSCZ, .capture = {.cancelled = [&]() -> bool {
                                                                                               if (++checks == 20)
                                                                                                   throw std::runtime_error(
                                                                                                       "capture callback failure");
                                                                                               return false;
                                                                                           }}}),
                 std::runtime_error);
    EXPECT_EQ(checks, 20);
    EXPECT_TRUE((*document)->export_score({.format = engrave::Format::MSCZ}));
}

TEST(Read, MpeMidiExportRendersGuitarBendAndHonorsOptions) {
    using namespace mu::engraving;
    using namespace mu::iex::midi;
    const auto parse_smf = [](loia::Span<const loia::u8> bytes) {
        auto raw = loia::Vec<loia::u8>::from_span(bytes);
        muse::io::Buffer buf(&raw);
        EXPECT_TRUE(buf.open(muse::io::IODevice::READ_ONLY));
        MidiFile mf;
        EXPECT_TRUE(mf.read(&buf));
        return mf;
    };

    // Defect 032: modern GuitarBend renders pitch-bend curves in MIDI export too.
    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/bend.gp"));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &doc = **opened;
        const auto rpn_on = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = true});
        const auto rpn_off = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = false});
        ASSERT_TRUE(rpn_on && rpn_off);
        EXPECT_NE(*rpn_on, *rpn_off);

        const MidiFile mf_on = parse_smf(*rpn_on);
        const MidiFile mf_off = parse_smf(*rpn_off);
        ASSERT_EQ(mf_on.tracks().size(), master_of(doc).nstaves());
        int non_center_bends = 0;
        int center_resets = 0;
        bool saw_rpn_range_12 = false;
        int note_ons_on = 0;
        for (const MidiTrack &tr : mf_on.tracks()) {
            for (const auto &[tick, ev] : tr.events()) {
                if (ev.type() == ME_PITCHBEND) {
                    if (ev.data_a() == 0 && ev.data_b() == 64)
                        ++center_resets;
                    else
                        ++non_center_bends;
                } else if (ev.type() == ME_CONTROLLER && ev.controller() == CTRL_HDATA && ev.value() == 12) {
                    saw_rpn_range_12 = true;
                } else if (ev.type() == ME_NOTEON && ev.velo() > 0) {
                    ++note_ons_on;
                }
            }
        }
        EXPECT_GT(non_center_bends, 0) << "GuitarBend must emit non-center SMF pitch-bend events";
        EXPECT_GT(center_resets, 0) << "GuitarBend must reset pitch bend back to center";
        EXPECT_TRUE(saw_rpn_range_12);
        EXPECT_GT(note_ons_on, 0);

        int rpn_ccs_off = 0;
        int note_ons_off = 0;
        for (const MidiTrack &tr : mf_off.tracks()) {
            for (const auto &[tick, ev] : tr.events()) {
                if (ev.type() == ME_CONTROLLER &&
                    (ev.controller() == CTRL_LRPN || ev.controller() == CTRL_HRPN || ev.controller() == CTRL_HDATA)) {
                    ++rpn_ccs_off;
                } else if (ev.type() == ME_NOTEON && ev.velo() > 0) {
                    ++note_ons_off;
                }
            }
        }
        EXPECT_EQ(rpn_ccs_off, 0);
        EXPECT_EQ(note_ons_off, note_ons_on);
    }

    // Repeat expansion toggle.
    {
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        const auto exp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = true});
        const auto unexp = (*opened)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = false});
        ASSERT_TRUE(exp && unexp);
        const auto count_notes = [&](loia::Span<const loia::u8> b) {
            int n = 0;
            for (const MidiTrack &tr : parse_smf(b).tracks()) {
                for (const auto &[tick, ev] : tr.events()) {
                    if (ev.type() == ME_NOTEON && ev.velo() > 0) ++n;
                }
            }
            return n;
        };
        EXPECT_GT(count_notes(*exp), count_notes(*unexp));
        EXPECT_GT(count_notes(*unexp), 0);
    }
}

TEST(Read, LargeScoreCaptureStopsBeforeMaterializingTheOutput) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    master_of(**document).set_meta_tag("workTitle", loia::String::repeated('x', 512 * 1024));
    const auto rejected = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = 1024}});
    expect_code(rejected, ErrorCode::RESOURCE_LIMIT, "large score output limit");
    const auto success = (*document)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(success);
    ASSERT_GT(success->size(), 512u * 1024u);
    const auto bounded = (*document)->export_score({.format = engrave::Format::MSCX, .capture = {.max_bytes = success->size() + 1}});
    ASSERT_TRUE(bounded);
    EXPECT_EQ(*bounded, *success);
    auto tick = std::time(nullptr) / 2;
    auto archive = (*document)->export_score({.format = engrave::Format::MSCZ});
    ASSERT_TRUE(archive);
    auto bounded_archive = (*document)->export_score(
        {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    for (int attempt = 0; attempt < 2 && tick != std::time(nullptr) / 2; ++attempt) {
        tick = std::time(nullptr) / 2;
        archive = (*document)->export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(archive);
        bounded_archive = (*document)->export_score(
            {.format = engrave::Format::MSCZ, .capture = {.max_bytes = archive->size() + 1, .max_working_bytes = 16 * 1024 * 1024}});
    }
    ASSERT_TRUE(bounded_archive);
    EXPECT_EQ(*bounded_archive, *archive);
}

TEST(Read, StandaloneExcerptKeepsLinksBetweenItsOwnStaves) {
    const auto it = std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(it, g_corpus.end());
    auto document = open_path(*it);
    ASSERT_TRUE(document);
    const auto full = (*document)->outline();
    ASSERT_TRUE(full);
    ASSERT_FALSE(full->excerpts.empty());
    const engrave::ScoreSel selection{full->excerpts.front().id};
    const auto exported = (*document)->export_score({.format = engrave::Format::MSCX, .score = selection});
    ASSERT_TRUE(exported);
    const std::string xml(reinterpret_cast<const char *>(exported->data()), exported->size());
    loia::HashSet<std::string> seen;
    std::size_t cursor = 0, links = 0;
    while (cursor < xml.size()) {
        const auto eid = xml.find("<eid>", cursor);
        const auto link = xml.find("<linkedTo>", cursor);
        if (eid == std::string::npos && link == std::string::npos) break;
        if (eid < link) {
            const auto end = xml.find("</eid>", eid);
            ASSERT_NE(end, std::string::npos);
            seen.insert(xml.substr(eid + 5, end - eid - 5));
            cursor = end + 6;
        } else {
            const auto end = xml.find("</linkedTo>", link);
            ASSERT_NE(end, std::string::npos);
            EXPECT_TRUE(seen.contains(xml.substr(link + 10, end - link - 10))) << "a standalone link points outside the score or forward";
            ++links;
            cursor = end + 11;
        }
    }
    ASSERT_GT(links, 0u);
    auto reopened = g_engine->open(*exported, {.format = engrave::Format::MSCX});
    ASSERT_TRUE(reopened);
    const auto outline = (*reopened)->outline();
    ASSERT_TRUE(outline);
    ASSERT_EQ(outline->parts.size(), 1u);
    EXPECT_EQ(outline->parts.front().staves.size(), 2u);
    const auto notes = (*reopened)->query({.types = loia::Vec<loia::String>::of("Note")});
    ASSERT_TRUE(notes);
    EXPECT_TRUE(std::ranges::any_of(notes->elements, [](const auto &note) { return note.links.size() >= 2; }));
}

TEST(Read, MatchesTheSemanticOracle) {
    ASSERT_FALSE(g_corpus.empty());
    int scores = 0;
    std::size_t rows = 0;
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        SCOPED_TRACE(path.c_str());
        MasterScore &master = master_of(**document);
        const music::Json dump = music::semantic_dump(&master);

        const auto outline = (*document)->outline();
        ASSERT_TRUE(outline) << outline.error().message.c_str();
        const std::size_t measures = outline->measures.size();

        loia::BTreeMultiSet<Row> expected;
        oracle_rows(dump, expected);
        loia::BTreeMultiSet<Row> actual;
        query_rows(read_all(**document, {}, measures), actual);
        expect_same_rows(expected, actual, "the master score");
        rows += expected.size();
        ++scores;

        // Every outline part/staff/measure ID must resolve cleanly and keep score order.
        for (std::size_t i = 0; i < outline->parts.size(); ++i) {
            const engrave::PartInfo &part = outline->parts[i];
            EXPECT_TRUE((*document)->get(part.id).has_value()) << "the part id does not resolve";
            ASSERT_FALSE(part.staves.empty());
            for (const engrave::StaffInfo &staff : part.staves) {
                EXPECT_TRUE((*document)->get(staff.id).has_value()) << "the staff id does not resolve";
                EXPECT_EQ(staff.part, static_cast<std::int32_t>(i));
                EXPECT_GE(staff.lines, 0);
            }
        }
        ASSERT_EQ(outline->measures.size(), master.nmeasures());
        for (std::size_t i = 0; i < outline->measures.size(); ++i) {
            const engrave::MeasureInfo &measure = outline->measures[i];
            EXPECT_EQ(measure.index, static_cast<std::int32_t>(i));
            EXPECT_GT(measure.duration.num, 0);
            if (i > 0) EXPECT_LE(ticks_of(outline->measures[i - 1].tick), ticks_of(measure.tick));
            const auto read = (*document)->get(measure.id);
            ASSERT_TRUE(read) << "measure " << i << ": " << read.error().message.c_str();
        }

        // Compare outline signatures and tempi against the independent semantic_dump walker.
        loia::BTreeMultiSet<std::string> expected_sigs;
        for (const music::Json &signature : music::json_at(dump, "signatures").elements()) {
            const loia::String type = music::json_as<loia::String>(music::json_at(signature, "type"));
            if (type == "Clef") continue;
            expected_sigs.insert(
                to_std_string(loia::format("{} tick={} staff={}", type, music::json_as<int>(music::json_at(signature, "tick")),
                                           music::json_as<std::size_t>(music::json_at(signature, "staff")))));
        }
        loia::BTreeMultiSet<std::string> actual_sigs;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type == "Tempo") continue;
            actual_sigs.insert(to_std_string(
                loia::format("{} tick={} staff={}", signature.type, static_cast<int>(ticks_of(signature.tick)), signature.staff)));
        }
        EXPECT_EQ(expected_sigs, actual_sigs) << "the outline's signatures are not the dump's";

        loia::BTreeMultiSet<std::string> expected_tempi;
        for (const music::Json &annotation : music::json_at(dump, "annotations").elements()) {
            if (music::json_as<loia::StrView>(music::json_at(annotation, "type")) != "Tempo") continue;
            expected_tempi.insert(
                to_std_string(loia::format("tick={} bpm={} text={}", music::json_as<int>(music::json_at(annotation, "tick")),
                                           music::json_as<double>(music::json_at(annotation, "bpm")),
                                           music::json_as<loia::StrView>(music::json_at(annotation, "text")))));
        }
        loia::BTreeMultiSet<std::string> actual_tempi;
        for (const engrave::SignatureInfo &signature : outline->signatures) {
            if (signature.type != "Tempo") continue;
            actual_tempi.insert(to_std_string(
                loia::format("tick={} bpm={} text={}", static_cast<int>(ticks_of(signature.tick)), signature.bpm, signature.text)));
        }
        EXPECT_EQ(expected_tempi, actual_tempi) << "the outline's tempo markings are not the dump's";

        // The excerpts are separate scores with ids of their own; the dump lists each
        // one's body under its name, in master order.  Two excerpts of one part name are
        // told apart by their order, which both lists keep.
        std::size_t next = 0;
        for (const music::Json &listed : music::json_at(dump, "excerpts").elements()) {
            if (!listed.contains("score")) continue;
            const loia::String name = music::json_as<loia::String>(music::json_at(listed, "name"));
            while (next < outline->excerpts.size() && outline->excerpts[next].name != name) ++next;
            if (next == outline->excerpts.size()) {
                ADD_FAILURE() << "the outline has no excerpt named '" << name.c_str() << "'";
                continue;
            }
            const engrave::ExcerptInfo &excerpt = outline->excerpts[next++];
            const auto excerpt_outline = (*document)->outline(engrave::ScoreSel{excerpt.id});
            ASSERT_TRUE(excerpt_outline) << excerpt_outline.error().message.c_str();
            loia::BTreeMultiSet<Row> excerpt_expected;
            oracle_rows(music::json_at(listed, "score"), excerpt_expected);
            loia::BTreeMultiSet<Row> excerpt_actual;
            query_rows(read_all(**document, engrave::ScoreSel{excerpt.id}, excerpt_outline->measures.size()), excerpt_actual);
            expect_same_rows(excerpt_expected, excerpt_actual, "the excerpt '" + excerpt.name + "'");
            rows += excerpt_expected.size();
        }
    }
    ASSERT_GT(scores, 0) << "no corpus score opens";
    std::printf("corpus: %d score(s), %zu compared row(s)\n", scores, rows);
    ASSERT_GT(rows, 0u) << "the corpus comparison saw no element";
}

TEST(Read, FiltersAndPagingAgree) {
    auto document = open_path(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/layout_elements.mscx"));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    const auto measures = static_cast<std::size_t>(outline->measures.size());
    ASSERT_GT(measures, 1u);

    // Every element of the score, in one call.
    engrave::Query all;
    all.limit = engrave::max_query_results;
    const auto full = (*document)->query(all);
    ASSERT_TRUE(full) << full.error().message.c_str();
    ASSERT_EQ(full->total, full->elements.size());
    ASSERT_GT(full->total, 20u) << "the corpus score is too small to page";
    EXPECT_FALSE(full->next_cursor);

    const auto ids = [](loia::Span<const engrave::ElementInfo> elements) {
        std::vector<loia::String> result;
        for (const auto &element : elements) result.push_back(engrave::to_string(element.id));
        return result;
    };
    const std::vector<loia::String> order = ids(full->elements);

    // The same query twice is the same answer, in the same order.
    const auto again = (*document)->query(all);
    ASSERT_TRUE(again) << again.error().message.c_str();
    EXPECT_EQ(ids(again->elements), order) << "a repeated query reordered its results";

    // Page by page, the results concatenate to the one call's, in the same order.
    engrave::Query paged;
    paged.limit = 7;
    std::vector<engrave::ElementInfo> pages;
    std::size_t calls = 0;
    for (std::size_t cursor = 0;;) {
        paged.cursor = cursor;
        const auto page = (*document)->query(paged);
        ASSERT_TRUE(page) << page.error().message.c_str();
        EXPECT_EQ(page->total, full->total) << "paging changed the total";
        pages.insert(pages.end(), page->elements.begin(), page->elements.end());
        if (!page->next_cursor) break;
        EXPECT_EQ(*page->next_cursor, pages.size()) << "the next cursor is not where the page ended";
        cursor = *page->next_cursor;
        if (++calls > full->total) ADD_FAILURE() << "paging does not end";
    }
    EXPECT_EQ(ids(pages), order) << "the pages are not the whole query";

    // A type filter selects exactly the rows of that type.
    engrave::Query typed;
    typed.types = loia::Vec<loia::String>::of("Note");
    typed.limit = engrave::max_query_results;
    const auto notes = (*document)->query(typed);
    ASSERT_TRUE(notes) << notes.error().message.c_str();
    std::size_t notes_in_full = 0;
    for (const auto &element : full->elements) notes_in_full += element.type == "Note";
    EXPECT_EQ(notes->total, notes_in_full);
    for (const auto &element : notes->elements) EXPECT_EQ(element.type, "Note");

    // Adjacent measure windows tile the score.
    std::vector<loia::String> tiled;
    for (std::size_t first = 0; first < measures; ++first) {
        engrave::Query window;
        window.first_measure = static_cast<std::int32_t>(first);
        window.measure_count = 1;
        window.limit = engrave::max_query_results;
        const auto part = (*document)->query(window);
        ASSERT_TRUE(part) << part.error().message.c_str();
        for (const auto &element : part->elements) {
            EXPECT_EQ(element.measure_index, static_cast<std::int32_t>(first));
            tiled.push_back(engrave::to_string(element.id));
        }
    }
    // Every element the whole-score query reported for a measure is in exactly one
    // window; the score and its parts and staves are in none.
    std::vector<loia::String> in_measures;
    for (const auto &element : full->elements) {
        if (element.measure_index >= 0) in_measures.push_back(engrave::to_string(element.id));
    }
    std::ranges::sort(in_measures);
    std::ranges::sort(tiled);
    EXPECT_EQ(tiled, in_measures) << "the measure windows do not tile the score";

    // A staff or a voice filter keeps the elements of that staff or voice and drops
    // the rest.
    if (master_of(**document).nstaves() > 1) {
        engrave::Query staff;
        staff.staves = loia::Vec<loia::i32>::of(1);
        staff.limit = engrave::max_query_results;
        const auto on_staff = (*document)->query(staff);
        ASSERT_TRUE(on_staff) << on_staff.error().message.c_str();
        std::size_t expected = 0;
        for (const auto &element : full->elements) expected += element.staff == 1;
        EXPECT_EQ(on_staff->total, expected);
        for (const auto &element : on_staff->elements) EXPECT_EQ(element.staff, 1);
    }
    engrave::Query voice;
    voice.voices = loia::Vec<loia::i32>::of(2);
    voice.limit = engrave::max_query_results;
    const auto in_voice = (*document)->query(voice);
    ASSERT_TRUE(in_voice) << in_voice.error().message.c_str();
    for (const auto &element : in_voice->elements) EXPECT_EQ(element.voice, 2);

    // A tick range keeps the elements that start inside it.
    engrave::Query ticks;
    ticks.from_tick = engrave::Fraction{1, 4};
    ticks.to_tick = engrave::Fraction{1, 2};
    ticks.limit = engrave::max_query_results;
    const auto in_ticks = (*document)->query(ticks);
    ASSERT_TRUE(in_ticks) << in_ticks.error().message.c_str();
    std::size_t expected = 0;
    for (const auto &element : full->elements) {
        const double start = static_cast<double>(element.tick.num) / static_cast<double>(element.tick.den);
        expected += start >= 0.25 && start < 0.5;
    }
    EXPECT_EQ(in_ticks->total, expected);
}

TEST(Read, ExtremeTickRangesAndMeasureWindows) {
    const auto fixture =
        std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(fixture, g_corpus.end());
    auto document = open_path(*fixture);
    ASSERT_TRUE(document);
    const auto max = loia::max_value<std::int64_t>();
    const auto min = loia::min_value<std::int64_t>();

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Note");
    const auto all = (*document)->query(request);
    ASSERT_TRUE(all);
    ASSERT_GT(all->total, 0u);

    // Zero with an extreme denominator must select the same notes as zero/1.
    request.from_tick = engrave::Fraction{0, max};
    const auto zero = (*document)->query(request);
    ASSERT_TRUE(zero);
    EXPECT_EQ(zero->total, all->total);
    request.from_tick = engrave::Fraction{min, max};
    request.to_tick = engrave::Fraction{max, 1};
    const auto wide = (*document)->query(request);
    ASSERT_TRUE(wide);
    EXPECT_EQ(wide->total, all->total);
    request.from_tick = engrave::Fraction{max, 1};
    request.to_tick.reset();
    const auto beyond = (*document)->query(request);
    ASSERT_TRUE(beyond);
    EXPECT_EQ(beyond->total, 0u);

    // Bounds within one unit in the last place of 1 straddle exactly the
    // notes at tick 1, even though cross products would require 128 bits.
    request.from_tick = engrave::Fraction{max - 1, max};
    request.to_tick = engrave::Fraction{max, max - 1};
    const auto narrow = (*document)->query(request);
    ASSERT_TRUE(narrow);
    const auto at_one = std::ranges::count_if(all->elements, [](const auto &element) { return element.tick.num == element.tick.den; });
    ASSERT_GT(at_one, 0);
    EXPECT_EQ(narrow->total, static_cast<std::size_t>(at_one));
    std::swap(request.from_tick, request.to_tick);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "reversed extreme bounds");

    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick.reset();
    const auto reduced = (*document)->query(request);
    ASSERT_TRUE(reduced);
    request.from_tick = engrave::Fraction{(max - 1) / 2, max - 1};
    const auto unreduced = (*document)->query(request);
    ASSERT_TRUE(unreduced);
    EXPECT_EQ(unreduced->total, reduced->total);

    for (const std::int64_t denominator : {std::int64_t{0}, std::int64_t{-1}, min}) {
        request.from_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid lower denominator");
        request.from_tick.reset();
        request.to_tick = engrave::Fraction{0, denominator};
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "invalid upper denominator");
        request.to_tick.reset();
    }
    const auto max32 = loia::max_value<std::int32_t>();
    const auto min32 = loia::min_value<std::int32_t>();
    for (const auto [first, count] :
         {std::pair{max32, std::int32_t{1}}, std::pair{max32, max32}, std::pair{min32, min32}, std::pair{std::int32_t{0}, min32}}) {
        request.first_measure = first;
        request.measure_count = count;
        expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "out-of-range measure window");
    }
}

TEST(Read, SubTickPositionStaysInTheMeasureBeforeTheBarline) {
    auto made = g_engine->create_document({.template_id = "Treble_Clef"});
    ASSERT_TRUE(made);
    auto &document = **made;
    auto &master = master_of(document);
    auto *first = master.first_measure();
    ASSERT_NE(first->next_measure(), nullptr);
    const auto first_id = engrave::from_engine(first->eid());
    const engrave::SegmentAddress at{first_id, 0, 0, {3, 4}, "ChordRest"};
    const auto entered = document.edit(
        {loia::Vec<engrave::Op>::of(engrave::EnterNotes{at, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60, loia::nullopt})})});
    ASSERT_TRUE(entered) << entered.error().message.c_str();
    ASSERT_FALSE(entered->rejection) << entered->rejection->error.message.c_str();
    auto *chord = master.find_cr({3, 4}, 0);
    ASSERT_TRUE(chord && chord->is_chord());
    chord->segment()->set_rtick({7679, 7680});

    const auto query = document.query({.types = loia::Vec<loia::String>::of("Chord"), .first_measure = 0, .measure_count = 1});
    ASSERT_TRUE(query);
    ASSERT_EQ(query->elements.size(), 1u);
    EXPECT_EQ(query->elements.front().tick, (engrave::Fraction{7679, 7680}));
    EXPECT_EQ(query->elements.front().measure, first_id);
    EXPECT_EQ(query->elements.front().measure_index, 0);
}

TEST(Read, FractionPropertyDefaultsKeepWrittenTerms) {
    const auto fixture =
        std::ranges::find_if(g_corpus, [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    ASSERT_NE(fixture, g_corpus.end());
    auto document = open_path(*fixture);
    ASSERT_TRUE(document);
    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("TimeSig");
    const auto signatures = (*document)->query(request);
    ASSERT_TRUE(signatures);
    ASSERT_FALSE(signatures->elements.empty());
    const auto id = signatures->elements.front().id;
    const auto found = engrave::resolve(master_of(**document), id);
    ASSERT_TRUE(found);
    auto *signature = static_cast<mu::engraving::TimeSig *>(found->object);
    signature->set_sig(mu::engraving::Fraction(2, 2));
    const auto written = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    ASSERT_TRUE(written);
    ASSERT_EQ(written->size(), 1u);
    const auto actual = loia::get<engrave::Fraction>(written->front().value);
    EXPECT_EQ(actual.num, 2);
    EXPECT_EQ(actual.den, 2);
    EXPECT_FALSE(written->front().is_default); // the default is written as 4/4

    signature->set_sig(mu::engraving::Fraction(4, 4));
    const auto default_value = (*document)->get(id, loia::Vec<loia::String>::of("timesig"));
    ASSERT_TRUE(default_value);
    ASSERT_EQ(default_value->size(), 1u);
    EXPECT_TRUE(default_value->front().is_default);
}

TEST(Read, LimitsAreEnforced) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    MasterScore &master = master_of(**document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    const auto measures = static_cast<std::int32_t>(outline->measures.size());

    engrave::Query request;
    request.limit = 0;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a limit of 0");
    request.limit = engrave::max_query_results + 1;
    expect_code((*document)->query(request), ErrorCode::RESOURCE_LIMIT, "a limit over the cap");
    request.limit = engrave::max_query_results;
    request.types = loia::Vec<loia::String>::of("NoSuchType");
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "an unknown type");
    request.types = {};
    request.props = loia::Vec<loia::String>::of("noSuchProperty");
    expect_code((*document)->query(request), ErrorCode::NOT_FOUND, "an unknown property name");
    request.props = {};
    request.staves = loia::Vec<loia::i32>::of(99);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a staff the score has not");
    request.staves = {};
    request.voices = loia::Vec<loia::i32>::of(4);
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a voice over 3");
    request.voices = {};
    request.first_measure = 0;
    request.measure_count = static_cast<std::int32_t>(engrave::max_query_measures) + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window over the measure cap");
    request.measure_count = measures + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window past the last measure");
    request.measure_count.reset();
    request.first_measure = measures + 1;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a window that starts past the end");
    request.first_measure.reset();
    request.from_tick = engrave::Fraction{1, 2};
    request.to_tick = engrave::Fraction{1, 4};
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a reversed tick range");
    request.from_tick.reset();
    request.to_tick.reset();
    request.cursor = 100000;
    expect_code((*document)->query(request), ErrorCode::INVALID_ARGUMENT, "a cursor past the end");
    request.cursor = 0;

    // A score with more elements than one query may report is a ResourceLimit, not a
    // partial answer.  Measures are appended through the engine's own command; the
    // batch API that would do this for a client is S6's.
    {
        Command command(master);
        for (std::size_t i = 0; i <= engrave::max_query_results; ++i) {
            if (!master.Score::insert_measure(mu::engraving::ElementType::MEASURE, nullptr)) {
                GTEST_SKIP() << "the engine did not append a measure";
            }
        }
        command.commit();
    }
    engrave::Query everything;
    everything.types = loia::Vec<loia::String>::of("Measure");
    const auto too_many = (*document)->query(everything);
    ASSERT_FALSE(too_many) << "a query over " << everything.types.front().c_str() << " elements succeeded";
    EXPECT_EQ(too_many.error().code, ErrorCode::RESOURCE_LIMIT);
    EXPECT_FALSE(too_many.error().message.empty());

    // The same score narrowed to a measure window fits again.
    everything.first_measure = 0;
    everything.measure_count = 16;
    const auto window = (*document)->query(everything);
    ASSERT_TRUE(window) << window.error().message.c_str();
    EXPECT_LE(window->total, 16u);
}

TEST(Read, GetReadsProperties) {
    auto document = open_with("Dynamic");
    ASSERT_TRUE(document) << "no corpus score has a dynamic";
    MasterScore &master = master_of(**document);

    // A note: the properties the catalogue lists for its type, and pitch among them.
    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    ASSERT_TRUE(found) << found.error().message.c_str();
    ASSERT_FALSE(found->elements.empty()) << "no note in the corpus score";
    const ElementId note_id = found->elements.front().id;

    const auto all = (*document)->get(note_id);
    ASSERT_TRUE(all) << all.error().message.c_str();
    loia::HashSet<std::string> names;
    for (const PropertyRead &read : *all) names.insert(to_std_string(read.name));
    EXPECT_EQ(names.size(), all->size()) << "a property is reported twice";
    EXPECT_TRUE(names.contains("pitch"));
    const auto pitch = (*document)->get(note_id, loia::Vec<loia::String>::of("pitch"));
    ASSERT_TRUE(pitch) << pitch.error().message.c_str();
    ASSERT_EQ(pitch->size(), 1u);
    EXPECT_EQ((*pitch)[0].name, "pitch");
    EXPECT_TRUE(loia::holds_alternative<std::int64_t>((*pitch)[0].value));
    EXPECT_FALSE((*pitch)[0].styled);
    EXPECT_FALSE((*pitch)[0].is_default) << "pitch has no default to be";

    // A dynamic: minDistance is a style's value until the element sets one.
    engrave::Query dynamics;
    dynamics.types = loia::Vec<loia::String>::of("Dynamic");
    const auto dynamic_found = (*document)->query(dynamics);
    ASSERT_TRUE(dynamic_found) << dynamic_found.error().message.c_str();
    ASSERT_FALSE(dynamic_found->elements.empty()) << "no dynamic in the corpus score";
    const ElementId dynamic_id = dynamic_found->elements.front().id;
    {
        // Whatever the file holds, start from the style's value.
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->reset_property_linked(mu::engraving::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto styled = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(styled) << styled.error().message.c_str();
    ASSERT_EQ(styled->size(), 1u);
    EXPECT_TRUE((*styled)[0].styled) << "minDistance is not reported as styled";
    EXPECT_TRUE((*styled)[0].is_default) << "an untouched style value is not the default";

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->change_property(mu::engraving::Pid::MIN_DISTANCE, mu::engraving::PropertyValue::from_value(2.5),
                                         mu::engraving::PropertyFlags::UNSTYLED);
        command.commit();
    }
    auto changed = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(changed) << changed.error().message.c_str();
    EXPECT_FALSE((*changed)[0].styled) << "a value the element sets is still reported as styled";
    EXPECT_FALSE((*changed)[0].is_default) << "a value the element sets is reported as the default";
    EXPECT_EQ(loia::get<double>((*changed)[0].value), 2.5);

    {
        Command command(master);
        const auto dynamic = engrave::resolve(master, dynamic_id);
        ASSERT_TRUE(dynamic) << dynamic.error().message.c_str();
        dynamic->object->reset_property_linked(mu::engraving::Pid::MIN_DISTANCE);
        command.commit();
    }
    auto reset = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("minDistance"));
    ASSERT_TRUE(reset) << reset.error().message.c_str();
    EXPECT_TRUE((*reset)[0].styled) << "a reset property did not go back to its style";
    EXPECT_TRUE((*reset)[0].is_default) << "a reset property is not the default again";

    // A property name the catalogue does not know, and one the type does not have.
    const auto unknown = (*document)->get(note_id, loia::Vec<loia::String>::of("noSuchProperty"));
    expect_code(unknown, ErrorCode::NOT_FOUND, "an unknown property name");
    const auto foreign = (*document)->get(dynamic_id, loia::Vec<loia::String>::of("concertClefType"));
    expect_code(foreign, ErrorCode::INVALID_ARGUMENT, "a property of another type");
    // A reference only a batch can use.
    expect_code((*document)->get(engrave::OpRef{}), ErrorCode::INVALID_ARGUMENT, "an OpRef");
}

TEST(Read, LayoutBoxesComeFromTheLayout) {
    auto document = open_path(corpus_file({".mscx"}));
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();
    ASSERT_TRUE(outline->pages.has_value());
    ASSERT_GT(*outline->pages, 0);

    engrave::Query request;
    request.types = loia::Vec<loia::String>::of("Measure");
    request.layout_boxes = true;
    const auto measures = (*document)->query(request);
    ASSERT_TRUE(measures) << measures.error().message.c_str();
    ASSERT_EQ(measures->total, outline->measures.size());

    std::int32_t page = 0;
    for (const auto &measure : measures->elements) {
        ASSERT_TRUE(measure.box) << "a laid-out measure has no box";
        EXPECT_GE(measure.box->page, page) << "the pages of the measures go backwards";
        page = measure.box->page;
        EXPECT_LT(measure.box->page, *outline->pages);
        EXPECT_GT(measure.box->width, 0.0);
        EXPECT_GE(measure.box->height, 0.0);
        EXPECT_GE(measure.box->x, 0.0);
        EXPECT_GE(measure.box->y, 0.0);
    }

    // Without the flag, no box is filled in.
    engrave::Query plain;
    plain.types = loia::Vec<loia::String>::of("Measure");
    const auto bare = (*document)->query(plain);
    ASSERT_TRUE(bare) << bare.error().message.c_str();
    for (const auto &measure : bare->elements) EXPECT_FALSE(measure.box);
}

TEST(Read, ErrorsForStaleAndMissingReferences) {
    const auto path = corpus_file({".mscx"});
    ASSERT_FALSE(path.empty());
    auto document = open_path(path);
    ASSERT_TRUE(document);
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline) << outline.error().message.c_str();

    engrave::Query notes;
    notes.types = loia::Vec<loia::String>::of("Note");
    const auto found = (*document)->query(notes);
    ASSERT_TRUE(found) << found.error().message.c_str();
    ASSERT_FALSE(found->elements.empty());
    const ElementId note_id = found->elements.front().id;

    // An id that names nothing is NotFound, in get() and in a measure window alike.
    const ElementId missing{0x1234, 0x5678};
    expect_code((*document)->get(missing), ErrorCode::NOT_FOUND, "an id nothing has");
    engrave::Query window;
    window.from_measure = missing;
    expect_code((*document)->query(window), ErrorCode::NOT_FOUND, "a measure id nothing has");
    // A selection has to name a score.
    engrave::Query wrong_score;
    wrong_score.score = engrave::ScoreSel{note_id};
    expect_code((*document)->query(wrong_score), ErrorCode::INVALID_ARGUMENT, "a selection that names a note");
    wrong_score.score = engrave::ScoreSel{missing};
    expect_code((*document)->query(wrong_score), ErrorCode::NOT_FOUND, "a selection nothing has");
    expect_code((*document)->outline(engrave::ScoreSel{missing}), ErrorCode::NOT_FOUND, "an outline of nothing");
    expect_code((*document)->outline(engrave::ScoreSel{note_id}), ErrorCode::INVALID_ARGUMENT, "an outline of a note");
    // A measure window names a measure of this score.
    engrave::Query not_a_measure;
    not_a_measure.from_measure = note_id;
    expect_code((*document)->query(not_a_measure), ErrorCode::INVALID_ARGUMENT, "a window that names a note");
    engrave::Query both_forms;
    both_forms.first_measure = 0;
    both_forms.from_measure = outline->measures.front().id;
    expect_code((*document)->query(both_forms), ErrorCode::INVALID_ARGUMENT, "a window named twice");

    // A page, a system and a segment that the layout does not have are stale.
    expect_code((*document)->get(engrave::Address{engrave::PageAddress{.score = {}, .index = 9999}}), ErrorCode::STALE_HANDLE,
                "a page past the end");
    expect_code((*document)->get(engrave::Address{engrave::SystemAddress{.score = {}, .page = 9999, .index = 0}}), ErrorCode::STALE_HANDLE,
                "a system on no page");
    expect_code((*document)->get(engrave::Address{engrave::SegmentAddress{
                    .measure = outline->measures.front().id, .tick = engrave::Fraction{1000, 1}, .kind = "ChordRest"}}),
                ErrorCode::STALE_HANDLE, "a segment at no tick");
    // The first page and the first measure's own segment do resolve.
    const auto first_page = (*document)->get(engrave::Address{engrave::PageAddress{.score = {}, .index = 0}});
    ASSERT_TRUE(first_page) << first_page.error().message.c_str();
    EXPECT_FALSE(first_page->empty());
    const auto first_segment = (*document)->get(engrave::Address{
        engrave::SegmentAddress{.measure = outline->measures.front().id, .tick = engrave::Fraction{0, 1}, .kind = "ChordRest"}});
    ASSERT_TRUE(first_segment) << first_segment.error().message.c_str();

    // An id of a document that is gone names nothing in another one.
    const auto other = corpus_file({".musicxml"});
    ASSERT_FALSE(other.empty());
    auto second = open_path(other);
    ASSERT_TRUE(second);
    expect_code((*second)->get(note_id), ErrorCode::NOT_FOUND, "an id of another document");
}
