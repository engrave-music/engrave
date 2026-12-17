#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.score.dom;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {
loia::String member(engrave::base::ZipReader &zip, loia::StrView path) {
    const auto bytes = zip.file_data(path);
    return loia::String(loia::StrView(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
}
} // namespace

TEST("Archive/PreservesBytesAndPatchesOnlyMixFields") {
    loia::Vec<loia::u8> input;
    engrave::base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(engrave::base::io::IODevice::WRITE_ONLY));
    engrave::base::ZipWriter writer(&buffer);
    auto score =
        piano_score_xml(R"(<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>)");
    const auto add = [&](loia::StrView name, loia::StrView text) { writer.add_file(name, text.as_bytes()); };
    add("score.mscx", score);
    add("META-INF/container.xml", R"(<container><rootfiles><rootfile full-path="score.mscx"/></rootfiles></container>)");
    add("viewsettings.json", R"({ "zoom" : 140 })");
    add("custom/binary", loia::StrView("ab\0cd", 5));
    add("Thumbnails/thumbnail.png", "original");
    add("Excerpts/gone/custom", "orphan");
    add("audiosettings.json", R"({"other":42,"master":{"fx":true},"tracks":[{"partId":"1","instrumentId":"piano","out":{"plugin":7}}]})");
    writer.close();
    buffer.close();
    auto doc = engrave::test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    auto unchanged = (*doc)->export_score_with_warnings({.format = Format::MSCZ});
    REQUIRE(unchanged);
    engrave::base::io::ByteView original(unchanged->bytes);
    REQUIRE(original.open(engrave::base::io::IODevice::READ_ONLY));
    engrave::base::ZipReader before(&original);
    CHECK(member(before, "Thumbnails/thumbnail.png") == "original");
    CHECK(!before.file_exists("Excerpts/gone/custom"));
    CHECK(any_of_in(unchanged->archive, [](const auto &m) { return m.action == ArchiveAction::DROPPED_ORPHAN; }));
    auto initial = (*doc)->audio_mix();
    REQUIRE((initial && !initial->tracks.empty()));
    REQUIRE((*doc)->checkpoint("mix"));
    SetAudioMix patch{.master = MixPatch{.gain_db = -7, .pan = 0.25}, .reverb = false, .reverb_send = 0.5};
    patch.tracks.push_back({.track = initial->tracks.front().track, .gain_db = -4, .pan = -0.5, .solo = true});
    auto failed = (*doc)->edit(make_batch(patch, single(0, 60, 9)), EditOptions{.mode = EditMode::Atomic});
    REQUIRE((failed && failed->rejection));
    CHECK(*(*doc)->audio_mix() == *initial);
    REQUIRE(!refused((*doc)->set_audio_mix(patch)));
    auto changed = (*doc)->audio_mix();
    REQUIRE(changed);
    CHECK(changed->master.volume_db == -7);
    CHECK(changed->tracks.front().gain_db == -4);
    auto out = (*doc)->export_score_with_warnings({.format = Format::MSCZ});
    REQUIRE(out);
    engrave::base::io::ByteView saved(out->bytes);
    REQUIRE(saved.open(engrave::base::io::IODevice::READ_ONLY));
    engrave::base::ZipReader zip(&saved);
    CHECK(member(zip, "custom/binary") == loia::StrView("ab\0cd", 5));
    CHECK(member(zip, "viewsettings.json") == R"({ "zoom" : 140 })");
    CHECK(!zip.file_exists("Thumbnails/thumbnail.png"));
    CHECK(any_of_in(out->archive, [](const auto &m) { return m.action == ArchiveAction::DROPPED_STALE; }));
    CHECK(any_of_in(out->warnings, [](const auto &w) { return w.code == "ARCHIVE_MEMBER_UNVERIFIED"; }));
    auto manifest = member(zip, "META-INF/container.xml");
    CHECK(manifest.contains("custom/binary"));
    CHECK(!manifest.contains("Thumbnails/"));
    auto audio = loia::parse_json(member(zip, "audiosettings.json"));
    REQUIRE(audio);
    CHECK((*audio)["other"].try_f64().value_or(0) == 42);
    CHECK((*audio)["master"]["fx"].try_bool().value_or(false));
    CHECK((*audio)["tracks"][0]["out"]["plugin"].try_f64().value_or(0) == 7);
    auto reopened = engrave::test::core_env().engine->open(out->bytes);
    REQUIRE(reopened);
    CHECK(*(*reopened)->audio_mix() == *changed);
    auto compatible = (*doc)->export_score_with_warnings({.format = Format::MSCZ, .native_version = "4.70"});
    REQUIRE(compatible, "{}", compatible.error().message);
    engrave::base::io::ByteView legacy(compatible->bytes);
    REQUIRE(legacy.open(engrave::base::io::IODevice::READ_ONLY));
    engrave::base::ZipReader older(&legacy);
    CHECK(member(older, "custom/binary") == loia::StrView("ab\0cd", 5));
    CHECK(member(older, "audiosettings.json") == member(zip, "audiosettings.json"));
    CHECK(!older.file_exists("Thumbnails/thumbnail.png"));
    const auto &master = read_test::master_of(**doc);
    CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
    REQUIRE((*doc)->restore_checkpoint("mix"));
    CHECK(*(*doc)->audio_mix() == *initial);
}

TEST("Archive/LinkedPartMixSurvivesSave") {
    auto doc = open_fixture(
        piano_score_xml(R"(<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>)"));
    REQUIRE(doc);
    const auto part = (*doc)->outline()->parts.front().id;
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}))));
    const ScoreSel selected{(*doc)->outline()->excerpts.front().id};
    auto initial = (*doc)->audio_mix(selected);
    REQUIRE((initial && !initial->tracks.empty()));
    SetAudioMix patch{.score = selected, .master = MixPatch{.gain_db = -3}, .reverb = false, .reverb_send = 0.6};
    patch.tracks.push_back({.track = initial->tracks.front().track, .gain_db = -5, .pan = 0.5, .mute = true});
    REQUIRE(!refused((*doc)->set_audio_mix(patch)));
    auto out = (*doc)->export_score_with_warnings({.format = Format::MSCZ});
    REQUIRE(out);
    auto reopened = engrave::test::core_env().engine->open(out->bytes);
    REQUIRE(reopened);
    auto outline = (*reopened)->outline();
    REQUIRE((outline && !outline->excerpts.empty()));
    auto mix = (*reopened)->audio_mix(ScoreSel{outline->excerpts.front().id});
    REQUIRE((mix && !mix->tracks.empty()));
    CHECK(mix->master.volume_db == -3);
    CHECK(mix->tracks.front().gain_db == -5);
    CHECK(mix->tracks.front().pan == 0.5);
    CHECK(mix->tracks.front().mute);
    CHECK(!mix->reverb);
    CHECK(mix->reverb_send == 0.6);
    CHECK((*reopened)->audio_mix()->master.volume_db == 0);
}

TEST("AudioMix/LivePartOrdinalAndCreatedPart") {
    for (const auto &part : loia::Array{Ref{PartIndex{0}}, Ref{OpRef{0}}}) {
        auto doc = blank_pair();
        REQUIRE(doc);
        const auto old = (*doc)->outline()->parts.front().id;
        SetAudioMix patch;
        patch.tracks.push_back({.mute = true, .part = part});
        const auto result = (*doc)->edit(make_batch(AddPart{"violin", Ref{PartIndex{0}}}, patch));
        REQUIRE(!refused(result));
        auto mix = (*doc)->audio_mix();
        REQUIRE((mix && mix->tracks.size() == 2u));
        CHECK(mix->tracks[0].track.part == *result->ops.front().created.front());
        CHECK(mix->tracks[0].mute);
        CHECK(mix->tracks[1].track.part == old);
        CHECK(!mix->tracks[1].mute);
    }
}

TEST("AudioMix/CommitAndAtomicRollbackReuseLayout") {
    auto doc = blank_pair();
    REQUIRE(doc);
    REQUIRE((*doc)->layout());
    REQUIRE((*doc)->checkpoint("before-mix"));
    const auto revision = (*doc)->revision();
    const auto &master = read_test::master_of(**doc);
    const auto source = master.source_revision();
    const auto before = *(*doc)->layout_stats();
    auto *bar = master.first_measure();
    REQUIRE(!refused((*doc)->set_audio_mix({.master = MixPatch{.mute = true}})));
    const auto committed = *(*doc)->audio_mix();
    CHECK(committed.master.mute);
    CHECK((*doc)->revision() == revision + 1);
    CHECK((*doc)->outline()->pages.has_value());
    REQUIRE((*doc)->layout());
    SetAudioMix invalid;
    invalid.tracks.push_back({.mute = true, .part = Ref{PartIndex{55}}});
    auto failed = (*doc)->edit(make_batch(SetAudioMix{.master = MixPatch{.mute = false}}, invalid));
    REQUIRE((failed && failed->rejection && failed->applied == 0u));
    CHECK(failed->rejection->op_index == 1u);
    CHECK((*doc)->revision() == revision + 1);
    CHECK(*(*doc)->audio_mix() == committed);
    CHECK(master.first_measure() == bar);
    CHECK(master.source_revision() == source);
    REQUIRE((*doc)->layout());
    auto drift = (*doc)->layout_drift("before-mix");
    REQUIRE(drift);
    CHECK(drift->baseline_revision == revision);
    CHECK(drift->current_revision == revision + 1);
    CHECK(drift->items.empty());
    const auto after = *(*doc)->layout_stats();
    CHECK(after.whole_layout_count == before.whole_layout_count);
    CHECK(after.range_layout_count == before.range_layout_count);
}

TEST("AudioMix/ImportedExcerptDefaultsSurviveCheckpointFolderRename") {
    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
    base::ZipWriter writer(&buffer);
    const auto add = [&](loia::StrView name, loia::StrView text) { writer.add_file(name, text.as_bytes()); };
    add_linked_score(writer, "Violin", "Violin", "violin");
    add("Excerpts/Violin/audiosettings.json", R"({"plugin":42,"master":{"volumeDb":-7},"reverb":false,
"tracks":[{"partId":"1","instrumentId":"violin","out":{"balance":0.5},"soloMuteState":{"solo":true}}]})");
    writer.close();
    buffer.close();
    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    const auto outline = (*doc)->outline();
    REQUIRE((outline && outline->excerpts.size() == 1u));
    const ScoreSel part{outline->excerpts.front().id};
    auto before = (*doc)->audio_mix(part);
    REQUIRE((before && !before->tracks.empty()));
    CHECK(before->master.volume_db == -7);
    CHECK(!before->reverb);
    CHECK(before->tracks.front().pan == 0.5);
    CHECK(before->tracks.front().solo);
    REQUIRE((*doc)->checkpoint("import"));
    REQUIRE(!refused((*doc)->set_audio_mix({.score = part, .reverb = true})));
    REQUIRE((*doc)->restore_checkpoint("import"));
    auto *excerpt = read_test::master_of(**doc).excerpts().front();
    CHECK(excerpt->file_name() == "0_Violin");
    auto restored = (*doc)->audio_mix(part);
    REQUIRE(restored);
    CHECK(*restored == *before);

    // Only fields present in the imported settings override later project edits.
    auto project = (*doc)->audio_mix();
    REQUIRE((project && !project->tracks.empty()));
    SetAudioMix patch{.master = MixPatch{.gain_db = -2, .mute = true}};
    patch.tracks.push_back({.track = project->tracks.front().track, .gain_db = -6, .pan = -0.5});
    REQUIRE(!refused((*doc)->set_audio_mix(patch)));
    auto live = (*doc)->audio_mix(part);
    REQUIRE(live);
    CHECK(live->master.volume_db == -7);
    CHECK(live->master.mute);
    CHECK(live->tracks.front().gain_db == -6);
    CHECK(live->tracks.front().pan == 0.5);
    auto standalone = (*doc)->export_score({.format = Format::MSCZ, .score = part});
    REQUIRE(standalone);
    base::io::ByteView bytes(*standalone);
    REQUIRE(bytes.open(base::io::IODevice::READ_ONLY));
    base::ZipReader zip(&bytes);
    auto root = loia::parse_json(member(zip, "audiosettings.json"));
    REQUIRE(root);
    CHECK((*root)["plugin"].try_f64().value_or(0) == 42);
    auto exported = test::core_env().engine->open(*standalone);
    REQUIRE(exported);
    CHECK(*(*exported)->audio_mix() == *live);
    auto reopened = reload(**doc);
    REQUIRE(reopened);
    CHECK(*(*reopened)->audio_mix(part) == *live);
}

TEST("AudioMix/UntouchedExcerptInheritsCurrentMasterUntilEdited") {
    auto doc = open_fixture(piano_score_xml(R"(<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)"));
    REQUIRE(doc);
    const auto part = (*doc)->outline()->parts.front().id;
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}))));
    const ScoreSel excerpt{(*doc)->outline()->excerpts.front().id};
    REQUIRE(!refused((*doc)->set_audio_mix({.master = MixPatch{.mute = true}, .reverb_send = 0.75})));
    auto live = (*doc)->audio_mix(excerpt);
    REQUIRE(live);
    CHECK(live->master.mute);
    CHECK(live->reverb_send == 0.75);
    auto reopened = reload(**doc);
    REQUIRE(reopened);
    CHECK(*(*reopened)->audio_mix(excerpt) == *live);
    REQUIRE(!refused((*doc)->set_audio_mix({.score = excerpt, .master = MixPatch{.gain_db = -4}})));
    REQUIRE(!refused((*doc)->set_audio_mix({.master = MixPatch{.mute = false}})));
    auto independent = (*doc)->audio_mix(excerpt);
    REQUIRE(independent);
    CHECK(independent->master.mute);
    CHECK(independent->master.volume_db == -4);
    auto bytes = (*doc)->export_score({.format = Format::MSCZ, .score = excerpt});
    REQUIRE(bytes);
    auto standalone = test::core_env().engine->open(*bytes);
    REQUIRE(standalone);
    CHECK(*(*standalone)->audio_mix() == *independent);
    auto saved = reload(**doc);
    REQUIRE(saved);
    CHECK(*(*saved)->audio_mix(excerpt) == *independent);
}

TEST("AudioMix/ReportsBankProgramAndRoundTripsTrackSoundFontInArchive") {
    constexpr loia::StrView drum_and_piano_xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"><StaffType group="pitched"/></Staff>
<Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><trackName>Piano</trackName>
<Channel><program value="0"/></Channel></Instrument></Part>
<Part id="2"><Staff id="2"><StaffType group="percussion"/></Staff>
<Instrument id="drumset"><instrumentId>drum.group.set</instrumentId><trackName>Drumset</trackName><useDrumset>1</useDrumset>
<Channel><controller ctrl="0" value="1"/><controller ctrl="32" value="0"/><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff>
<Staff id="2"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>36</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff>
</Score></museScore>)";

    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
    base::ZipWriter writer(&buffer);
    writer.add_file("score.mscx", drum_and_piano_xml.as_bytes());
    writer.add_file("META-INF/container.xml",
                    loia::StrView(R"(<container><rootfiles><rootfile full-path="score.mscx"/></rootfiles></container>)").as_bytes());
    writer.add_file(
        "audiosettings.json",
        loia::StrView(
            R"({"tracks":[{"partId":"1","instrumentId":"piano","soundfont":"CustomPiano.sf2","out":{"gain":0}},{"partId":"2","instrumentId":"drumset","out":{"gain":0}}]})")
            .as_bytes());
    writer.close();
    buffer.close();

    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    auto mix = (*doc)->audio_mix();
    REQUIRE((mix && mix->tracks.size() == 2u));
    CHECK(mix->tracks[0].bank == loia::Optional<int>(0));
    CHECK(mix->tracks[0].program == loia::Optional<int>(0));
    CHECK(mix->tracks[0].soundfont == loia::Optional<loia::String>("CustomPiano.sf2"));
    CHECK(mix->tracks[1].bank == loia::Optional<int>(128));
    CHECK(mix->tracks[1].program == loia::Optional<int>(0));
    CHECK(!mix->tracks[1].soundfont.has_value());

    auto tracks = (*doc)->audio_tracks();
    REQUIRE((tracks && tracks->tracks.size() == 2u));
    CHECK(tracks->tracks[0].bank == loia::Optional<int>(0));
    CHECK(tracks->tracks[0].program == loia::Optional<int>(0));
    CHECK(tracks->tracks[0].soundfont == loia::Optional<loia::String>("CustomPiano.sf2"));
    CHECK(tracks->tracks[1].bank == loia::Optional<int>(128));
    CHECK(tracks->tracks[1].program == loia::Optional<int>(0));

    // Setting an unloaded SoundFont on SetAudioMix is rejected with NOT_FOUND / ASSET_UNKNOWN.
    SetAudioMix unknown;
    unknown.tracks.push_back({.track = mix->tracks[1].track, .soundfont = loia::String("NotLoaded.sf2")});
    const auto rejected = (*doc)->set_audio_mix(unknown);
    REQUIRE(!rejected);
    CHECK(rejected.error().code == ErrorCode::NOT_FOUND);
    CHECK(rejected.error().reason == Reason::ASSET_UNKNOWN);

    // Clearing the saved soundfont override with "" persists cleanly on MSCZ round-trip.
    SetAudioMix clear;
    clear.tracks.push_back({.track = mix->tracks[0].track, .soundfont = loia::String("")});
    REQUIRE(!refused((*doc)->set_audio_mix(clear)));
    CHECK(!(*doc)->audio_mix()->tracks[0].soundfont.has_value());

    auto out = (*doc)->export_score({.format = Format::MSCZ});
    REQUIRE(out);
    base::io::ByteView bytes(*out);
    REQUIRE(bytes.open(base::io::IODevice::READ_ONLY));
    base::ZipReader zip(&bytes);
    auto audio_json = loia::parse_json(member(zip, "audiosettings.json"));
    REQUIRE(audio_json);
    CHECK(!(*audio_json)["tracks"][0].contains("soundfont"));
    auto reopened = test::core_env().engine->open(*out);
    REQUIRE(reopened);
    CHECK(!(*reopened)->audio_mix()->tracks[0].soundfont.has_value());
}

TEST("AudioMix/ExcerptSoundFontClearSurvivesRoundTripWithoutReInheritingMaster") {
    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
    base::ZipWriter writer(&buffer);
    const auto add = [&](loia::StrView name, loia::StrView text) { writer.add_file(name, text.as_bytes()); };
    add_linked_score(writer, "Violin", "Violin", "violin");
    add("audiosettings.json", R"({"tracks":[{"partId":"1","instrumentId":"violin","soundfont":"MasterStrings.sf2","out":{"gain":0}}]})");
    writer.close();
    buffer.close();

    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    const auto outline = (*doc)->outline();
    REQUIRE((outline && outline->excerpts.size() == 1u));
    const ScoreSel excerpt{outline->excerpts.front().id};

    // Untouched excerpt inherits master's SoundFont override.
    CHECK((*doc)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>("MasterStrings.sf2"));
    CHECK((*doc)->audio_mix(excerpt)->tracks[0].soundfont == loia::Optional<loia::String>("MasterStrings.sf2"));

    // Clearing the excerpt's SoundFont override persists across MSCZ save & reopen while master keeps its override.
    SetAudioMix clear_excerpt{.score = excerpt};
    clear_excerpt.tracks.push_back({.track = (*doc)->audio_mix(excerpt)->tracks[0].track, .soundfont = loia::String("")});
    REQUIRE(!refused((*doc)->set_audio_mix(clear_excerpt)));
    CHECK(!(*doc)->audio_mix(excerpt)->tracks[0].soundfont.has_value());
    CHECK((*doc)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>("MasterStrings.sf2"));

    auto saved = reload(**doc);
    REQUIRE(saved);
    CHECK((*saved)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>("MasterStrings.sf2"));
    CHECK(!(*saved)->audio_mix(excerpt)->tracks[0].soundfont.has_value());
}
