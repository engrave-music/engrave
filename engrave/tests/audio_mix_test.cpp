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

Result<loia::Box<Document>> open_with_settings(loia::StrView json, loia::StrView xml = {}) {
    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    if (!buffer.open(base::io::IODevice::WRITE_ONLY)) return fail(ErrorCode::IO, "cannot open buffer");
    base::ZipWriter writer(&buffer);
    auto score =
        piano_score_xml(R"(<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>)");
    writer.add_file("score.mscx", (xml.empty() ? score.view() : xml).as_bytes());
    writer.add_file("META-INF/container.xml",
                    loia::StrView(R"(<container><rootfiles><rootfile full-path="score.mscx"/></rootfiles></container>)").as_bytes());
    writer.add_file("audiosettings.json", json.as_bytes());
    writer.close();
    buffer.close();
    return test::core_env().engine->open(input);
}

loia::Json exported_settings(Document &document, bool excerpt = false) {
    auto bytes = document.export_score({.format = Format::MSCZ});
    if (!bytes) return {};
    base::io::ByteView view(*bytes);
    if (!view.open(base::io::IODevice::READ_ONLY)) return {};
    base::ZipReader zip(&view);
    for (const auto &entry : zip.file_info_list()) {
        if (excerpt ? entry.file_path.starts_with("Excerpts/") && entry.file_path.ends_with("/audiosettings.json") :
                      entry.file_path == "audiosettings.json") {
            auto settings = loia::parse_json(member(zip, entry.file_path));
            if (settings) return loia::move(*settings);
        }
    }
    return {};
}

bool same_json(loia::JsonRef actual, loia::JsonRef expected) { return actual && expected && *actual.ptr() == *expected.ptr(); }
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

TEST("AudioMix/Ms4StandardWriterAndReaderRoundTrip") {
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
    writer.add_file("audiosettings.json", loia::StrView(R"({"tracks":[
                        {"partId":"1","instrumentId":"piano","soundfont":"Abbey-Steinway-D-v1.9.sf2"},
                        {"partId":"2","instrumentId":"drumset","soundfont":"Black_Pearl_5-1.1-Studio-128-0.sf2"}
                    ]})")
                                              .as_bytes());
    writer.close();
    buffer.close();

    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    auto initial = (*doc)->audio_mix();
    REQUIRE((initial && initial->tracks.size() == 2u));

    SetAudioMix patch{.reverb = true, .reverb_send = 0.05};
    patch.tracks.push_back({.track = initial->tracks[0].track, .gain_db = -8.0, .pan = -0.1});
    patch.tracks.push_back({.track = initial->tracks[1].track, .gain_db = 0.7, .pan = 0.0});
    REQUIRE(!refused((*doc)->set_audio_mix(patch)));
    auto changed = (*doc)->audio_mix();
    REQUIRE(changed);

    auto out500 = (*doc)->export_score({.format = Format::MSCZ});
    REQUIRE(out500);
    auto out470 = (*doc)->export_score({.format = Format::MSCZ, .native_version = "4.70"});
    REQUIRE(out470, "{}", out470.error().message);

    for (const auto &archive_bytes : loia::Array{&*out500, &*out470}) {
        base::io::ByteView view(*archive_bytes);
        REQUIRE(view.open(base::io::IODevice::READ_ONLY));
        base::ZipReader zip(&view);
        auto audio = loia::parse_json(member(zip, "audiosettings.json"));
        REQUIRE(audio);
        CHECK((*audio)["activeSoundProfile"].str_or() == "MuseScore Basic");
        CHECK((*audio)["reverb"].try_bool().value_or(false));
        CHECK((*audio)["reverbSend"].try_f64().value_or(-1.0) == 0.05);
        REQUIRE((*audio)["aux"].elements().size() == 2u);
        const auto reverb_fx = (*audio)["aux"][0]["out"]["fxChain"]["0"];
        CHECK(reverb_fx["active"].try_bool().value_or(false));
        CHECK(reverb_fx["chainOrder"].try_i64().value_or(-1) == 0);
        CHECK(reverb_fx["resourceMeta"]["id"].str_or() == "Muse Reverb");
        CHECK(reverb_fx["resourceMeta"]["type"].str_or() == "muse_plugin");
        CHECK(reverb_fx["resourceMeta"]["vendor"].str_or() == "Muse");
        CHECK(reverb_fx["resourceMeta"]["hasNativeEditorSupport"].try_bool().value_or(false));

        const auto piano = (*audio)["tracks"][0];
        CHECK(piano["soundfont"].str_or() == "Abbey-Steinway-D-v1.9.sf2");
        CHECK(piano["in"]["resourceMeta"]["type"].str_or() == "fluid_soundfont");
        CHECK(piano["in"]["resourceMeta"]["vendor"].str_or() == "Fluid");
        CHECK(piano["in"]["resourceMeta"]["id"].str_or() == "Abbey-Steinway-D-v1.9");
        CHECK(piano["in"]["resourceMeta"]["attributes"]["soundFontName"].str_or() == "Abbey-Steinway-D-v1.9");
        CHECK(piano["in"]["resourceMeta"]["attributes"]["playbackSetupData"].str_or() == "keyboards.piano");
        CHECK(!piano["in"]["resourceMeta"]["hasNativeEditorSupport"].try_bool().value_or(true));
        CHECK(piano["in"]["unitConfiguration"].is_object());
        REQUIRE(piano["out"]["auxSends"].elements().size() == 1u);
        CHECK(piano["out"]["auxSends"][0]["active"].try_bool().value_or(false));
        CHECK(piano["out"]["auxSends"][0]["signalAmount"].try_f64().value_or(-1.0) == 0.05);

        const auto drum = (*audio)["tracks"][1];
        CHECK(drum["soundfont"].str_or() == "Black_Pearl_5-1.1-Studio-128-0.sf2");
        CHECK(drum["in"]["resourceMeta"]["id"].str_or() == "Black_Pearl_5-1.1-Studio-128-0");
        CHECK(drum["in"]["resourceMeta"]["attributes"]["soundFontName"].str_or() == "Black_Pearl_5-1.1-Studio-128-0");
        CHECK(!drum["in"]["resourceMeta"]["attributes"]["playbackSetupData"].str_or().empty());
        REQUIRE(drum["out"]["auxSends"].elements().size() == 1u);
        CHECK(drum["out"]["auxSends"][0]["active"].try_bool().value_or(false));
        CHECK(drum["out"]["auxSends"][0]["signalAmount"].try_f64().value_or(-1.0) == 0.05);

        auto reopened = test::core_env().engine->open(*archive_bytes);
        REQUIRE(reopened);
        auto reopened_mix = (*reopened)->audio_mix();
        REQUIRE((reopened_mix && reopened_mix->tracks.size() == changed->tracks.size()));
        if (archive_bytes == &*out500) {
            CHECK(*reopened_mix == *changed);
        } else {
            CHECK(reopened_mix->master == changed->master);
            CHECK(reopened_mix->reverb == changed->reverb);
            CHECK(reopened_mix->reverb_send == changed->reverb_send);
            for (loia::usize i = 0; i < changed->tracks.size(); ++i) {
                CHECK(reopened_mix->tracks[i].track.instrument_id == changed->tracks[i].track.instrument_id);
                CHECK(reopened_mix->tracks[i].gain_db == changed->tracks[i].gain_db);
                CHECK(reopened_mix->tracks[i].pan == changed->tracks[i].pan);
                CHECK(reopened_mix->tracks[i].mute == changed->tracks[i].mute);
                CHECK(reopened_mix->tracks[i].solo == changed->tracks[i].solo);
                CHECK(reopened_mix->tracks[i].soundfont == changed->tracks[i].soundfont);
                CHECK(reopened_mix->tracks[i].bank == changed->tracks[i].bank);
                CHECK(reopened_mix->tracks[i].program == changed->tracks[i].program);
            }
        }
    }

    // Clearing track 0's SoundFont removes both "soundfont" and stale FluidSynth "in".
    SetAudioMix clear;
    clear.tracks.push_back({.track = initial->tracks[0].track, .soundfont = loia::String("")});
    REQUIRE(!refused((*doc)->set_audio_mix(clear)));
    auto cleared_out = (*doc)->export_score({.format = Format::MSCZ});
    REQUIRE(cleared_out);
    base::io::ByteView cleared_view(*cleared_out);
    REQUIRE(cleared_view.open(base::io::IODevice::READ_ONLY));
    base::ZipReader cleared_zip(&cleared_view);
    auto cleared_json = loia::parse_json(member(cleared_zip, "audiosettings.json"));
    REQUIRE(cleared_json);
    CHECK(!(*cleared_json)["tracks"][0].contains("soundfont"));
    CHECK(!(*cleared_json)["tracks"][0].contains("in"));
    CHECK((*cleared_json)["tracks"][1]["in"]["resourceMeta"]["id"].str_or() == "Black_Pearl_5-1.1-Studio-128-0");
    auto cleared_reopened = test::core_env().engine->open(*cleared_out);
    REQUIRE(cleared_reopened);
    CHECK(!(*cleared_reopened)->audio_mix()->tracks[0].soundfont.has_value());
    CHECK((*cleared_reopened)->audio_mix()->tracks[1].soundfont == loia::Optional<loia::String>("Black_Pearl_5-1.1-Studio-128-0.sf2"));
}

TEST("AudioMix/PatchingExistingMs4PreservesMuseSoundsAuxAndUnitConfig") {
    constexpr loia::StrView two_part_xml = R"(<?xml version="1.0" encoding="UTF-8"?>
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

    constexpr loia::StrView ms4_settings = R"({
        "activeSoundProfile": "MuseSounds",
        "aux": [
            {
                "out": {
                    "balance": 0,
                    "fxChain": {
                        "0": {
                            "active": true,
                            "chainOrder": 0,
                            "resourceMeta": {
                                "attributes": {},
                                "hasNativeEditorSupport": true,
                                "id": "Muse Reverb",
                                "type": "muse_plugin",
                                "vendor": "Muse"
                            },
                            "unitConfiguration": {"roomSize": 0.7}
                        }
                    },
                    "volumeDb": -1.5
                }
            },
            {
                "out": {
                    "balance": 0,
                    "fxChain": {"0": {"id": "Delay"}},
                    "volumeDb": 0
                }
            }
        ],
        "master": {"balance": 0, "fxChain": {}, "volumeDb": -1.0},
        "tracks": [
            {
                "in": {
                    "resourceMeta": {
                        "attributes": {"playbackSetupData": "last.last.last", "soundFontName": "MS Basic"},
                        "hasNativeEditorSupport": false,
                        "id": "MS Basic",
                        "type": "fluid_soundfont",
                        "vendor": "Fluid"
                    },
                    "unitConfiguration": {"customFluid": 9}
                },
                "instrumentId": "piano",
                "out": {
                    "auxSends": [
                        {"active": true, "signalAmount": 0.3},
                        {"active": true, "signalAmount": 0.25}
                    ],
                    "balance": 0,
                    "fxChain": {"0": {"id": "EQ"}},
                    "volumeDb": -4
                },
                "partId": "1",
                "soloMuteState": {"mute": false, "solo": false}
            },
            {
                "in": {
                    "resourceMeta": {
                        "attributes": {"museName": "Drum Kit", "playbackSetupData": "percussions.drumset.5_piece"},
                        "hasNativeEditorSupport": false,
                        "id": "178",
                        "type": "muse_sampler_sound_pack",
                        "vendor": "MuseSounds"
                    },
                    "unitConfiguration": {"msState": "keep"}
                },
                "instrumentId": "drumset",
                "out": {
                    "auxSends": [
                        {"active": true, "signalAmount": 0.4},
                        {"active": true, "signalAmount": 0.25}
                    ],
                    "balance": 0,
                    "fxChain": {},
                    "volumeDb": 0
                },
                "partId": "2",
                "soloMuteState": {"mute": false, "solo": false}
            },
            {
                "in": {
                    "resourceMeta": {
                        "attributes": {"playbackSetupData": "last.last.last", "soundFontName": "MS Basic"},
                        "hasNativeEditorSupport": false,
                        "id": "MS Basic",
                        "type": "fluid_soundfont",
                        "vendor": "Fluid"
                    },
                    "unitConfiguration": {}
                },
                "instrumentId": "metronome",
                "out": {"balance": 0, "fxChain": {}, "volumeDb": 0},
                "partId": "999"
            }
        ]
    })";

    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
    base::ZipWriter writer(&buffer);
    writer.add_file("score.mscx", two_part_xml.as_bytes());
    writer.add_file("META-INF/container.xml",
                    loia::StrView(R"(<container><rootfiles><rootfile full-path="score.mscx"/></rootfiles></container>)").as_bytes());
    writer.add_file("audiosettings.json", ms4_settings.as_bytes());
    writer.close();
    buffer.close();

    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    auto initial = (*doc)->audio_mix();
    REQUIRE((initial && initial->tracks.size() == 2u));
    CHECK(initial->reverb);
    CHECK(initial->reverb_send == 0.3);
    CHECK(initial->tracks[0].soundfont == loia::Optional<loia::String>("MS Basic"));
    CHECK(!initial->tracks[1].soundfont.has_value());

    SetAudioMix patch{.reverb = false, .reverb_send = 0.12};
    patch.tracks.push_back({.track = initial->tracks[1].track, .gain_db = -3.0});
    REQUIRE(!refused((*doc)->set_audio_mix(patch)));

    auto out = (*doc)->export_score({.format = Format::MSCZ});
    REQUIRE(out);
    base::io::ByteView view(*out);
    REQUIRE(view.open(base::io::IODevice::READ_ONLY));
    base::ZipReader zip(&view);
    auto audio = loia::parse_json(member(zip, "audiosettings.json"));
    REQUIRE(audio);

    CHECK((*audio)["activeSoundProfile"].str_or() == "MuseSounds");
    CHECK((*audio)["aux"][0]["out"]["volumeDb"].try_f64().value_or(0.0) == -1.5);
    CHECK((*audio)["aux"][0]["out"]["fxChain"]["0"]["unitConfiguration"]["roomSize"].try_f64().value_or(0.0) == 0.7);
    CHECK((*audio)["aux"][1]["out"]["fxChain"]["0"]["id"].str_or() == "Delay");

    // Piano FluidSynth track keeps its unitConfiguration, fxChain, and auxSends[1].
    const auto piano = (*audio)["tracks"][0];
    CHECK(piano["in"]["resourceMeta"]["id"].str_or() == "MS Basic");
    CHECK(piano["in"]["unitConfiguration"]["customFluid"].try_i64().value_or(0) == 9);
    CHECK(piano["out"]["fxChain"]["0"]["id"].str_or() == "EQ");
    REQUIRE(piano["out"]["auxSends"].elements().size() == 2u);
    CHECK(!piano["out"]["auxSends"][0]["active"].try_bool().value_or(true));
    CHECK(piano["out"]["auxSends"][0]["signalAmount"].try_f64().value_or(-1.0) == 0.12);
    CHECK(piano["out"]["auxSends"][1]["signalAmount"].try_f64().value_or(-1.0) == 0.25);

    // Drumset MuseSounds track preserves its MuseSounds "in" and auxSends[1] untouched.
    const auto drum = (*audio)["tracks"][1];
    CHECK(drum["in"]["resourceMeta"]["type"].str_or() == "muse_sampler_sound_pack");
    CHECK(drum["in"]["resourceMeta"]["id"].str_or() == "178");
    CHECK(drum["in"]["unitConfiguration"]["msState"].str_or() == "keep");
    CHECK(!drum.contains("soundfont"));
    REQUIRE(drum["out"]["auxSends"].elements().size() == 2u);
    CHECK(!drum["out"]["auxSends"][0]["active"].try_bool().value_or(true));
    CHECK(drum["out"]["auxSends"][0]["signalAmount"].try_f64().value_or(-1.0) == 0.12);
    CHECK(drum["out"]["auxSends"][1]["signalAmount"].try_f64().value_or(-1.0) == 0.25);

    // Metronome track stays untouched and does not gain auxSends.
    const auto metro = (*audio)["tracks"][2];
    CHECK(metro["instrumentId"].str_or() == "metronome");
    CHECK(!metro["out"].contains("auxSends"));
}

TEST("AudioMix/DesktopMs4OnlyReadsSoundFontAndAuxSendsFallback") {
    // 1. Preset resource ID with attributes.soundFontName + active auxSends[0].
    auto doc1 = open_with_settings(R"({
        "tracks": [{
            "partId": "1",
            "instrumentId": "piano",
            "in": {
                "resourceMeta": {
                    "attributes": {"soundFontName": "Abbey-Steinway-D-v1.9"},
                    "id": "Abbey-Steinway-D-v1.9\\0\\0",
                    "type": "fluid_soundfont",
                    "vendor": "Fluid"
                }
            },
            "out": {"auxSends": [{"active": true, "signalAmount": 0.42}]}
        }]
    })");
    REQUIRE(doc1, "{}", doc1.error().message);
    auto mix1 = (*doc1)->audio_mix();
    REQUIRE((mix1 && mix1->tracks.size() == 1u));
    CHECK(mix1->tracks[0].soundfont == loia::Optional<loia::String>("Abbey-Steinway-D-v1.9"));
    CHECK(mix1->reverb);
    CHECK(mix1->reverb_send == 0.42);

    // 2. Fallback to resourceMeta.id when soundFontName is absent + inactive auxSends[0].
    auto doc2 = open_with_settings(R"({
        "tracks": [{
            "partId": "1",
            "instrumentId": "piano",
            "in": {
                "resourceMeta": {
                    "attributes": {},
                    "id": "MS Basic",
                    "type": "fluid_soundfont",
                    "vendor": "Fluid"
                }
            },
            "out": {"auxSends": [{"active": false, "signalAmount": 0.15}]}
        }]
    })");
    REQUIRE(doc2, "{}", doc2.error().message);
    auto mix2 = (*doc2)->audio_mix();
    REQUIRE((mix2 && mix2->tracks.size() == 1u));
    CHECK(mix2->tracks[0].soundfont == loia::Optional<loia::String>("MS Basic"));
    CHECK(!mix2->reverb);
    CHECK(mix2->reverb_send == 0.15);

    // 3. Bypassed aux[0] Muse Reverb disables reverb even when auxSends[0].active is true.
    auto doc3 = open_with_settings(R"({
        "aux": [{"out": {"fxChain": {"0": {"active": false, "resourceMeta": {"id": "Muse Reverb"}}}}}],
        "tracks": [{
            "partId": "1",
            "instrumentId": "piano",
            "out": {"auxSends": [{"active": true, "signalAmount": 0.25}]}
        }]
    })");
    REQUIRE(doc3, "{}", doc3.error().message);
    auto mix3 = (*doc3)->audio_mix();
    REQUIRE(mix3);
    CHECK(!mix3->reverb);
    CHECK(mix3->reverb_send == 0.25);
}

TEST("AudioMix/ExcerptSoundFontClearRemovesStaleFluidIn") {
    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
    base::ZipWriter writer(&buffer);
    const auto add = [&](loia::StrView name, loia::StrView text) { writer.add_file(name, text.as_bytes()); };
    add_linked_score(writer, "Violin", "Violin", "violin");
    add("audiosettings.json", R"({"tracks":[{"partId":"1","instrumentId":"violin","soundfont":"MasterStrings.sf2"}]})");
    add("Excerpts/Violin/audiosettings.json", R"({"tracks":[{
        "partId":"1",
        "instrumentId":"violin",
        "soundfont":"ExcerptStrings.sf2",
        "in":{"resourceMeta":{"id":"ExcerptStrings","type":"fluid_soundfont","vendor":"Fluid","attributes":{"soundFontName":"ExcerptStrings"}}}
    }]})");
    writer.close();
    buffer.close();

    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc, "{}", doc.error().message);
    const auto outline = (*doc)->outline();
    REQUIRE((outline && outline->excerpts.size() == 1u));
    const ScoreSel excerpt{outline->excerpts.front().id};

    CHECK((*doc)->audio_mix(excerpt)->tracks[0].soundfont == loia::Optional<loia::String>("ExcerptStrings.sf2"));
    SetAudioMix clear_excerpt{.score = excerpt};
    clear_excerpt.tracks.push_back({.track = (*doc)->audio_mix(excerpt)->tracks[0].track, .soundfont = loia::String("")});
    REQUIRE(!refused((*doc)->set_audio_mix(clear_excerpt)));

    REQUIRE(!refused((*doc)->set_audio_mix({.score = excerpt, .master = MixPatch{.gain_db = -2}})));
    auto out = (*doc)->export_score({.format = Format::MSCZ});
    REQUIRE(out);
    base::io::ByteView view(*out);
    REQUIRE(view.open(base::io::IODevice::READ_ONLY));
    base::ZipReader zip(&view);
    loia::String excerpt_audio;
    for (const auto &entry : zip.file_info_list()) {
        if (entry.file_path.starts_with("Excerpts/") && entry.file_path.ends_with("/audiosettings.json")) {
            excerpt_audio = member(zip, entry.file_path);
            break;
        }
    }
    REQUIRE(!excerpt_audio.empty());
    auto ex_json = loia::parse_json(excerpt_audio);
    REQUIRE(ex_json);
    CHECK((*ex_json)["tracks"][0]["soundfont"].try_str() == loia::Optional<loia::StrView>(""));
    CHECK(!(*ex_json)["tracks"][0].contains("in"));

    auto reopened = test::core_env().engine->open(*out);
    REQUIRE(reopened);
    CHECK((*reopened)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>("MasterStrings.sf2"));
    CHECK(!(*reopened)->audio_mix(ScoreSel{(*reopened)->outline()->excerpts.front().id})->tracks[0].soundfont.has_value());
}

TEST("AudioMix/TrackSendsSurviveGainAndIndependentReverbEdits") {
    constexpr loia::StrView score = R"(<museScore version="5.00"><Score><Division>480</Division>
        <Part id="1"><Staff id="1"/><Instrument id="drumset"/></Part>
        <Part id="2"><Staff id="2"/><Instrument id="piano"/></Part>
        <Part id="3"><Staff id="3"/><Instrument id="guitar-steel"/></Part>
        <Staff id="1"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
        <Staff id="2"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
        <Staff id="3"><Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
    </Score></museScore>)";
    constexpr loia::StrView settings = R"({"tracks":[
        {"partId":"1","instrumentId":"drumset","out":{"auxSends":[{"active":false,"signalAmount":0.10,"extra":7}]}},
        {"partId":"2","instrumentId":"piano","out":{"auxSends":[{"active":true,"signalAmount":0.30}]}},
        {"partId":"3","instrumentId":"guitar-steel","out":{"auxSends":[{"active":true,"signalAmount":0.40},{"active":false}]}}
    ]})";
    auto doc = open_with_settings(settings, score);
    REQUIRE(doc, "{}", doc.error().message);
    auto mix = (*doc)->audio_mix();
    REQUIRE((mix && mix->tracks.size() == 3u));
    SetAudioMix gain;
    gain.tracks.push_back({.track = mix->tracks[0].track, .gain_db = -6});
    REQUIRE(!refused((*doc)->set_audio_mix(gain)));
    const auto original = loia::parse_json(settings);
    REQUIRE(original);
    const auto saved = exported_settings(**doc);
    CHECK(saved["tracks"][0]["out"]["volumeDb"].f64_or() == -6);
    for (loia::usize i = 0; i < 3; ++i)
        CHECK(same_json(saved["tracks"][i]["out"]["auxSends"], (*original)["tracks"][i]["out"]["auxSends"]));

    REQUIRE((*doc)->checkpoint("gain"));
    REQUIRE(!refused((*doc)->set_audio_mix({.reverb = true})));
    const auto enabled = exported_settings(**doc);
    for (loia::usize i = 0; i < 3; ++i) {
        const auto send = enabled["tracks"][i]["out"]["auxSends"][0];
        CHECK(send["active"].bool_or());
        CHECK(same_json(send["signalAmount"], (*original)["tracks"][i]["out"]["auxSends"][0]["signalAmount"]));
    }
    REQUIRE((*doc)->restore_checkpoint("gain"));
    REQUIRE(!refused((*doc)->set_audio_mix({.reverb_send = 0.65})));
    REQUIRE(!refused((*doc)->set_audio_mix(gain)));
    const auto adjusted = exported_settings(**doc);
    for (loia::usize i = 0; i < 3; ++i) {
        const auto send = adjusted["tracks"][i]["out"]["auxSends"][0];
        CHECK(same_json(send["active"], (*original)["tracks"][i]["out"]["auxSends"][0]["active"]));
        CHECK(send["signalAmount"].f64_or() == 0.65);
    }
    REQUIRE(!refused((*doc)->set_audio_mix({.reverb = false})));
    const auto disabled = exported_settings(**doc);
    for (const auto &row : disabled["tracks"].elements()) {
        CHECK(!row["out"]["auxSends"][0]["active"].bool_or(true));
        CHECK(row["out"]["auxSends"][0]["signalAmount"].f64_or() == 0.65);
    }
}

TEST("AudioMix/GainPreservesFluidPresetAndMigratesLegacySoundFont") {
    constexpr loia::StrView settings = R"({"tracks":[{"partId":"1","instrumentId":"piano",
        "in":{"resourceMeta":{"id":"Font\\0\\5","type":"fluid_soundfont","vendor":"Fluid",
            "attributes":{"soundFontName":"Font","playbackSetupData":"custom","opaque":42}},
            "unitConfiguration":{"state":"keep"}}}]})";
    auto doc = open_with_settings(settings);
    REQUIRE(doc);
    SetAudioMix gain;
    gain.tracks.push_back({.gain_db = -4, .part = Ref{PartIndex{0}}});
    REQUIRE(!refused((*doc)->set_audio_mix(gain)));
    const auto original = loia::parse_json(settings);
    REQUIRE(original);
    const auto saved = exported_settings(**doc);
    CHECK(same_json(saved["tracks"][0]["in"], (*original)["tracks"][0]["in"]));
    CHECK(!saved["tracks"][0].contains("soundfont"));

    auto legacy = open_with_settings(R"({"reverb":false,"reverbSend":0.2,
        "tracks":[{"partId":"1","instrumentId":"piano","soundfont":"Old.sf2"}]})");
    REQUIRE(legacy);
    REQUIRE(!refused((*legacy)->set_audio_mix(gain)));
    const auto migrated = exported_settings(**legacy);
    const auto row = migrated["tracks"][0];
    CHECK(row["in"]["resourceMeta"]["type"].str_or() == "fluid_soundfont");
    CHECK(row["in"]["resourceMeta"]["id"].str_or() == "Old");
    CHECK(row["soundfont"].str_or() == "Old.sf2");
    CHECK(!row["out"]["auxSends"][0]["active"].bool_or(true));
    CHECK(row["out"]["auxSends"][0]["signalAmount"].f64_or() == 0.2);
}

TEST("AudioMix/ExcerptInstrumentSurvivesMuteWithMasterSoundFont") {
    constexpr loia::StrView settings = R"({"tracks":[{"partId":"1","instrumentId":"violin",
        "in":{"resourceMeta":{"id":"178","type":"muse_sampler_sound_pack","vendor":"MuseSounds"},
              "unitConfiguration":{"state":"keep"}}}]})";
    loia::Vec<loia::u8> input;
    base::io::Buffer buffer(&input);
    REQUIRE(buffer.open(base::io::IODevice::WRITE_ONLY));
    base::ZipWriter writer(&buffer);
    add_linked_score(writer, "Violin", "Violin", "violin");
    writer.add_file("audiosettings.json", loia::StrView(R"({"tracks":[{"partId":"1","instrumentId":"violin",
        "in":{"resourceMeta":{"id":"MasterStrings","type":"fluid_soundfont"}}}]})")
                                              .as_bytes());
    writer.add_file("Excerpts/Violin/audiosettings.json", settings.as_bytes());
    writer.close();
    buffer.close();
    auto doc = test::core_env().engine->open(input);
    REQUIRE(doc);
    const auto outline = (*doc)->outline();
    REQUIRE((outline && outline->excerpts.size() == 1u));
    const ScoreSel excerpt{outline->excerpts.front().id};
    CHECK((*doc)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>("MasterStrings"));
    auto mix = (*doc)->audio_mix(excerpt);
    REQUIRE((mix && mix->tracks.size() == 1u));
    CHECK(!mix->tracks[0].soundfont);
    SetAudioMix mute{.score = excerpt};
    mute.tracks.push_back({.track = mix->tracks[0].track, .mute = true});
    REQUIRE(!refused((*doc)->set_audio_mix(mute)));
    const auto original = loia::parse_json(settings);
    REQUIRE(original);
    const auto saved = exported_settings(**doc, true);
    CHECK(same_json(saved["tracks"][0]["in"], (*original)["tracks"][0]["in"]));
    CHECK(!saved["tracks"][0].contains("soundfont"));
    CHECK(saved["tracks"][0]["soloMuteState"]["mute"].bool_or());
}

TEST("AudioMix/ExplicitReverbEnablesMutedBusAndPreservesOtherEffects") {
    for (const bool existing : {false, true}) {
        const auto extra =
            existing ? R"(,"3":{"active":false,"chainOrder":3,"resourceMeta":{"id":"Muse Reverb"},"unitConfiguration":{"room":2}})" : "";
        auto json = loia::String(R"({"aux":[{"soloMuteState":{"mute":true},"out":{
            "mute":true,"soloMuteState":{"mute":true,"solo":true},"volumeDb":-2,
            "fxChain":{"0":{"active":false,"chainOrder":0,"resourceMeta":{"id":"EQ"},"unitConfiguration":{"gain":4}})") +
                    extra +
                    R"(}}}],"tracks":[{"partId":"1","instrumentId":"piano","out":{"auxSends":[{"active":false,"signalAmount":0.4}]}}]})";
        auto settings = loia::parse_json(json);
        REQUIRE(settings);
        auto doc = open_with_settings(json);
        REQUIRE(doc);
        REQUIRE(!refused((*doc)->set_audio_mix({.reverb_send = 0.5})));
        const auto unchanged = exported_settings(**doc);
        CHECK(same_json(unchanged["aux"], (*settings)["aux"]));
        REQUIRE(!refused((*doc)->set_audio_mix({.reverb = true})));
        REQUIRE(!refused((*doc)->set_audio_mix({.master = MixPatch{.gain_db = -4}})));
        const auto saved = exported_settings(**doc);
        const auto bus = saved["aux"][0];
        CHECK(!bus["soloMuteState"]["mute"].bool_or(true));
        CHECK(!bus["out"]["mute"].bool_or(true));
        CHECK(!bus["out"]["soloMuteState"]["mute"].bool_or(true));
        CHECK(bus["out"]["soloMuteState"]["solo"].bool_or());
        CHECK(bus["out"]["volumeDb"].f64_or() == -2);
        const auto chain = bus["out"]["fxChain"];
        REQUIRE(chain.size() == 2u);
        CHECK(same_json(chain["0"], (*settings)["aux"][0]["out"]["fxChain"]["0"]));
        const auto reverb = chain[existing ? "3" : "1"];
        CHECK(reverb["resourceMeta"]["id"].str_or() == "Muse Reverb");
        CHECK(reverb["active"].bool_or());
        CHECK(reverb["chainOrder"].i64_or(-1) == (existing ? 3 : 1));
        if (existing) CHECK(reverb["unitConfiguration"]["room"].i64_or() == 2);
        CHECK(saved["tracks"][0]["out"]["auxSends"][0]["active"].bool_or());
        CHECK(saved["tracks"][0]["out"]["auxSends"][0]["signalAmount"].f64_or() == 0.5);
    }
}
