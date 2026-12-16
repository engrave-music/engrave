#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.test_core;

using namespace handles_test;

TEST("NativeSave/ColdEqualsWarm") {
    loia::Vec<loia::String> inputs;
    const auto entries = engrave::fs::list_directory(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden"));
    REQUIRE(entries);
    for (const auto &entry : *entries) {
        if (written_by_engine(entry.path) || entry.name == "created.json") inputs.push_back(entry.path);
    }
    for (const auto name :
         {"evening.musicxml", "mmr-boundary.mscx", "segment-purity.mscx", "segment-range.mscx", "stave-sharing.mscx",
          "stave-sharing-voices.mscx", "stave-sharing-mmr.mscx", "native-save-overrides.mscx", "native-save-overrides-460.mscx"})
        inputs.push_back(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs", name));
    loia::sort(inputs.begin(), inputs.end());
    for (const auto &path : inputs) {
        const loia::StrView fname = engrave::fs::filename(path);
        INFO("{}", fname);
        auto opened = engrave::fs::extension(path) == ".json" ? g_engine->open(as_bytes(composition_input())) : g_engine->open(path);
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &document = **opened;
        auto &master = master_of(document);
        expect_no_layout(master);
        const auto membership = [&] {
            loia::BTreeMap<ElementId, EngravingObject *> handles;
            for (const auto &entry : engrave::live_ids(master)) handles.emplace(entry.id, entry.object);
            return handles;
        };
        const auto objects = membership();
        const auto cold = native_captures(document);
        CHECK(membership() == objects);
        expect_no_layout(master);
        CHECK(cold == native_captures(document));
        expect_no_layout(master);
        for (auto *score : native_scores(master)) {
            auto rendered = document.render({.score = score->is_master() ? engrave::ScoreSel{} : engrave::ScoreSel{engine_id(*score)},
                                             .format = engrave::RenderFormat::SVG});
            REQUIRE(rendered, "{}", rendered.error().message.c_str());
            CHECK(score->layout_data_store()->layout_state.whole_count > 0u);
            CHECK(!score->pages().empty());
        }
        CHECK(cold == native_captures(document));
        CHECK(membership() == objects);
    }
}

TEST("NativeSave/HarmonyCreationValidationAndOrderIndependence") {
    using namespace engrave::score;
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;

    for (bool type_first : {false, true}) {
        auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/fbox.mscx"));
        REQUIRE(document);
        auto &master = master_of(**document);
        const engrave::Address at =
            engrave::SegmentAddress{.measure = engine_id(*master.first_measure()), .tick = {0, 1}, .kind = "ChordRest"};
        auto props = Props::of(Prop{"text", loia::String("1")}, Prop{"harmonyType", loia::i64{2}});
        if (type_first) loia::reverse(props.begin(), props.end());
        const auto added = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{engrave::Add{at, "Harmony", props}})});
        REQUIRE(added, "{}", added.error().message.c_str());
        REQUIRE(!added->rejection);
        REQUIRE(added->ops.front().created.size() == 1u);
        REQUIRE(added->ops.front().created.front());
        const auto id = *added->ops.front().created.front();
        const auto item = engrave::resolve(master, id);
        REQUIRE(item);
        auto *harmony = to_harmony(item->object);
        REQUIRE(harmony->chords().size() == 1u);
        CHECK(harmony->harmony_type() == HarmonyType::NASHVILLE);
        CHECK(harmony->chords().front()->root_tpc() == 14);
        CHECK(harmony->is_realizable());
        CHECK(harmony->display_name() == "1");
        expect_no_layout(master);
        const auto saved = (*document)->export_score({.format = engrave::Format::MSCX});
        REQUIRE(saved);
        auto reopened = g_engine->open(saved->as_span(), {.format = engrave::Format::MSCX});
        REQUIRE(reopened);
        const auto found = engrave::resolve(master_of(**reopened), id);
        REQUIRE(found);
        CHECK(to_harmony(found->object)->chords().front()->root_tpc() == 14);
        CHECK(to_harmony(found->object)->harmony_type() == HarmonyType::NASHVILLE);
        CHECK(to_harmony(found->object)->display_name() == "1");
        expect_no_layout(master_of(**reopened));
    }

    for (const Props &props : {Props{}, Props::of(Prop{"text", loia::String{}}), Props::of(Prop{"text", loia::String(" \t\n")}),
                               Props::of(Prop{"text", loia::String("()")}), Props::of(Prop{"text", loia::String("|")})}) {
        auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/fbox.mscx"));
        REQUIRE(document);
        auto &master = master_of(**document);
        const auto before = native_captures(**document);
        const engrave::Address at =
            engrave::SegmentAddress{.measure = engine_id(*master.first_measure()), .tick = {0, 1}, .kind = "ChordRest"};
        const auto added = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{engrave::Add{at, "Harmony", props}})});
        REQUIRE(!added);
        CHECK(added.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
        const auto harmonies = (*document)->query({.types = loia::Vec<loia::String>::of("Harmony")});
        REQUIRE(harmonies);
        CHECK(harmonies->total == 4u);
        CHECK((*document)->revision() == 1u);
        CHECK(native_captures(**document) == before);
        expect_no_layout(master);
    }
}

TEST("NativeSave/KeepsAuthoredOverridesAndOmitsGeometry") {
    using namespace engrave::score;

    auto document = open_text(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Beam><eid>Z_Z</eid><Fragment><y1>-3.25</y1><y2>-2.5</y2></Fragment></Beam>
<Chord><durationType>eighth</durationType><Note><eid>B_B</eid><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><eid>C_C</eid><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note>
<TremoloTwoChord><subtype>c16</subtype><Fragment><y1>1.25</y1><y2>2.75</y2></Fragment></TremoloTwoChord></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
</voice></Measure><Measure><voice>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Rest><durationType>half</durationType></Rest></voice></Measure></Staff><SpannerMap>
<Slur><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/8</ticks>
<SlurSegment no="0"><o2 x="1.5" y="-0.75"/><minDistance>3.25</minDistance></SlurSegment></Slur>
<Pedal><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks>
<Segment><subtype>0</subtype><offset x="2" y="1"/><off2 x="-1" y="0.5"/></Segment></Pedal>
</SpannerMap></Score></museScore>)");
    REQUIRE(document);
    auto &master = master_of(**document);
    const auto fixture_xml = [&] {
        using namespace engrave::base::io;
        auto buffer = Buffer::opened(IODevice::WRITE_ONLY);
        rw::WriteInOutData inout(&master);
        inout.ctx.omit_environment = true;
        inout.ctx.embed_style_diff = true;
        inout.ctx.set_inline_excerpts(true);
        CHECK(write::Writer().write_score(&master, &buffer, &inout));
        return text_of(buffer.data());
    };
    const auto reference = fixture_xml();
    CHECK(!reference.contains("<programVersion>"));
    CHECK(!reference.contains("<synti>"));
    CHECK(reference.contains("<y1>-3.25</y1>"));
    const auto cold = native_captures(**document);
    expect_no_layout(master);
    const auto &xml = cold.begin()->second;
    CHECK(xml.contains("<programVersion>"));
    for (const auto authored : {"<minDistance>3.25</minDistance>", "<y1>-3.25</y1>", "<y2>-2.5</y2>", "<y1>1.25</y1>", "<y2>2.75</y2>",
                                "<o2 x=\"1.5\" y=\"-0.75\"", "<offset x=\"2\" y=\"1\"", "<off2 x=\"-1\" y=\"0.5\""})
        CHECK(xml.contains(authored), "{}", authored);
    auto copy = open_text(xml);
    REQUIRE(copy);
    const auto &spanners = master_of(**copy).spanner_map().map();
    auto slur = loia::find_if(spanners.begin(), spanners.end(), [](const auto &entry) { return entry.second->is_slur(); });
    REQUIRE(slur != spanners.end());
    const auto *distance = slur->second->authored_overrides.find({AuthoredChildRole::SPANNER_SEGMENT}, Pid::MIN_DISTANCE);
    REQUIRE(distance != nullptr);
    CHECK_NEAR(distance->value.value<Spatium>().val(), 3.25, 1e-9);
    REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
    const auto warm = native_captures(**document);
    CHECK(fixture_xml() == reference);
    CHECK(cold == warm);
    for (const auto &[key, saved] : warm) {
        CHECK(!saved.contains("<l1>"), "{}", key);
        CHECK(!saved.contains("<l2>"), "{}", key);
        const auto first = saved.find("<Beam>");
        REQUIRE(first.has_value());
        CHECK(!saved.find("<Beam>", *first + 1).has_value());
    }
}

TEST("NativeSave/WriterFailureCarriesItsDiagnostic") {
    // The writer reports why it stopped; the export error used to say only that it failed.
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *note = first_note(master);
    REQUIRE(note != nullptr);
    master.eid_register()->remove_item(note);
    REQUIRE(!note->eid().is_valid());
    for (const auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
        const auto saved = (*document)->export_score({.format = format});
        REQUIRE(!saved, "{}", int(format));
        CHECK(saved.error().code == engrave::ErrorCode::ENGINE_FAILURE, "{}", int(format));
        CHECK(saved.error().message.contains("missing EID for Note"), "{}", saved.error().message.c_str());
    }
}

TEST("NativeSave/LinkedPartEditSavesColdAndPreservesAppearanceUnlink") {
    using namespace engrave::score;
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/linked_parts.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto note = engrave::resolve(master, *engrave::element_id_from_string("NB_NB"));
    REQUIRE((note && note->object->is_note()));
    REQUIRE((*document)->render({.format = engrave::RenderFormat::SVG}));
    REQUIRE((*document)->edit({loia::Vec<engrave::Op>::of(
        engrave::Op{engrave::SetProperty{engine_id(*note->object), "color", engrave::Color{200, 10, 20, 255}}})}));
    for (auto *selected : native_scores(master)) {
        engrave::ExportOptions options{.format = engrave::Format::MSCZ};
        if (!selected->is_master()) options.score.excerpt = engine_id(*selected);
        loia::Vec<loia::Pair<loia::u64, loia::u64>> counts;
        for (auto *score : native_scores(master))
            counts.push_back({score->layout_data_store()->layout_state.whole_count, score->layout_data_store()->layout_state.range_count});
        const auto saved = (*document)->export_score(options);
        REQUIRE(saved);
        loia::usize index = 0;
        for (auto *score : native_scores(master)) {
            const loia::Pair<loia::u64, loia::u64> current{score->layout_data_store()->layout_state.whole_count,
                                                           score->layout_data_store()->layout_state.range_count};
            CHECK(current == counts[index++]);
        }
        auto copy = g_engine->open(saved->as_span(), {.format = engrave::Format::MSCZ});
        REQUIRE(copy);
        auto &reloaded = master_of(**copy);
        const auto edited = engrave::resolve(reloaded, *engrave::element_id_from_string("NB_NB"));
        REQUIRE((edited && edited->object->is_note()));
        CHECK(to_note(edited->object)->color() == engrave::base::draw::Color(200, 10, 20, 255));
        CHECK(!to_note(edited->object)->is_appearance_linked_to_master());
        if (selected->is_master()) {
            const auto peer = engrave::resolve(reloaded, *engrave::element_id_from_string("I_I"));
            REQUIRE((peer && peer->object->is_note()));
            CHECK(to_note(peer->object)->color() == engrave::base::draw::Color(0, 0, 0, 255));
            const auto links = edited->object->link_list();
            CHECK(loia::find(links.begin(), links.end(), peer->object) != links.end());
            REQUIRE((*copy)->edit({loia::Vec<engrave::Op>::of(
                engrave::Op{engrave::SetProperty{engine_id(*peer->object), "color", engrave::Color{10, 80, 150, 255}}})}));
            CHECK(to_note(edited->object)->color() == engrave::base::draw::Color(200, 10, 20, 255));
        } else {
            CHECK(!(engrave::resolve(reloaded, *engrave::element_id_from_string("I_I"))));
            loia::FlatSet<ElementId> links;
            for (const auto *linked : edited->object->link_list()) links.insert(engine_id(*linked));
            const ElementId expected_links[] = {*engrave::element_id_from_string("4_4"), *engrave::element_id_from_string("NB_NB")};
            CHECK(links == (loia::FlatSet<ElementId>::from_span(expected_links)));
        }
    }
    const auto cold = native_captures(**document);
    for (auto *score : native_scores(master)) {
        REQUIRE((*document)->render({.score = score->is_master() ? engrave::ScoreSel{} : engrave::ScoreSel{engine_id(*score)},
                                     .format = engrave::RenderFormat::SVG}));
    }
    CHECK(cold == native_captures(**document));
}
