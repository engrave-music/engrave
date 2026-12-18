// The audio half of the output API: audio_tracks() and render_audio().  Every
// render goes through the public API only, with the SoundFonts main() loaded
// (the first is the default; a second one, when given, is the per-track
// alternative).
//
// The audio comparison (features within the recorded tolerances) is done by
// the superproject's scripts/test_a4_output.py on this binary's probe; here the
// checks are the ones a golden cannot make: each encoder writes its container,
// the sink receives the stream in order, the SoundFont list and the per-track
// choice reach the renderer, the reverb switch changes the mix, options are
// validated, and D4 holds: a second render in this process equals a fresh one.

#include <loia/macros/test.h>

import loia;
import loia.initializer_list;
import engrave.fs;
import loia.test;
import engrave.base;
import engrave;
import engrave.score.dom;
import engrave.render;
import engrave.api.internal.audio;
import engrave.api.internal;
import engrave.test_output;
import engrave.test_source;

namespace engrave::runtime::test::detail {

loia::Vec<loia::u8> read_file(loia::StrView path) { return engrave::fs::read_file_bytes(path).value_or(loia::Vec<loia::u8>{}); }

loia::String text_of(loia::Span<const loia::u8> bytes) { return loia::String(reinterpret_cast<const char *>(bytes.data()), bytes.size()); }

loia::u32 little32(const loia::u8 *b) {
    return loia::u32(b[0]) | (loia::u32(b[1]) << 8) | (loia::u32(b[2]) << 16) | (loia::u32(b[3]) << 24);
}

loia::u16 little16(const loia::u8 *b) { return loia::u16(b[0] | (loia::u16(b[1]) << 8)); }

struct Wav {
    loia::u16 format = 0; // 3 = IEEE float
    loia::u16 channels = 0;
    loia::u32 sample_rate = 0;
    loia::u16 bits = 0;
    loia::Vec<float> samples; // interleaved, float32 form only

    double rms() const {
        if (samples.empty()) return 0.0;
        double sum = 0.0;
        for (const float s : samples) sum += double(s) * s;
        return loia::sqrt(sum / double(samples.size()));
    }
};

loia::Optional<Wav> decode_wav(loia::Span<const loia::u8> bytes) {
    if (bytes.size() < 12 || text_of(bytes.first(4)) != "RIFF" || text_of(bytes.subspan(8, 4)) != "WAVE") return loia::nullopt;
    Wav wav;
    loia::Span<const loia::u8> data;
    for (loia::usize off = 12; off + 8 <= bytes.size();) {
        const loia::String type = text_of(bytes.subspan(off, 4));
        const loia::u32 size = little32(bytes.data() + off + 4);
        if (off + 8 + size > bytes.size()) return loia::nullopt;
        if (type == "fmt ") {
            wav.format = little16(bytes.data() + off + 8);
            wav.channels = little16(bytes.data() + off + 10);
            wav.sample_rate = little32(bytes.data() + off + 12);
            wav.bits = little16(bytes.data() + off + 22);
        } else if (type == "data") {
            data = bytes.subspan(off + 8, size);
        }
        off += 8 + size + (size & 1);
    }
    if (wav.channels == 0 || wav.sample_rate == 0 || data.empty()) return loia::nullopt;
    if (wav.format == 3 && wav.bits == 32) {
        wav.samples.resize(data.size() / 4);
        loia::mem_copy(wav.samples.data(), data.data(), wav.samples.size() * 4);
    }
    return wav;
}

struct Rendered {
    loia::Vec<loia::u8> bytes;
    loia::Vec<loia::usize> chunks;
    engrave::AudioRenderResult result;
};

Rendered render_audio(engrave::Document &document, const engrave::AudioOptions &options) {
    Rendered rendered;
    const auto result = document.render_audio(options, [&rendered](loia::Span<const loia::u8> chunk) {
        rendered.chunks.push_back(chunk.size());
        rendered.bytes.append_range(chunk);
    });
    if (result) rendered.result = *result;
    return rendered;
}

loia::Optional<loia::Box<engrave::Document>> open_score(loia::StrView name) {
    const loia::String path = corpus_file(name);
    if (path.empty()) return loia::nullopt;
    auto document = g_engine->open(path);
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

loia::String temp_file(loia::StrView name) {
    static int counter = 0;
    return engrave::fs::join(engrave::fs::temp_directory_path().value(), loia::format("engrave-audio-test-{}-{}", ++counter, name));
}

int run_audio_probe(loia::StrView score_path, loia::StrView out_path, loia::Vec<loia::String> extra = {}, bool with_soundfonts = true) {
    auto args = loia::Vec<loia::String>::of("--assets=" + g_assets, "--audio=" + loia::String(score_path), loia::String("--format=wav"),
                                            "--out=" + loia::String(out_path));
    if (with_soundfonts) {
        for (const auto &sf : g_soundfonts) args.push_back("--soundfont=" + sf);
    }
    for (auto &arg : extra) args.push_back(loia::move(arg));
    return run_probe(args);
}

loia::String make_audiosettings_zip(loia::StrView json) {
    loia::Vec<loia::u8> zip_bytes;
    engrave::base::io::Buffer buf(&zip_bytes);
    CHECK(buf.open(engrave::base::io::IODevice::WRITE_ONLY));
    engrave::base::ZipWriter writer(&buf);
    writer.add_file("audiosettings.json", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(json.data()), json.size()));
    writer.close();
    return loia::String(reinterpret_cast<const char *>(zip_bytes.data()), zip_bytes.size());
}

const loia::String &audio_score() {
    static const loia::String name = "ghost_note.mscx";
    return name;
}

} // namespace engrave::runtime::test::detail

namespace {

namespace detail = engrave::runtime::test::detail;
using engrave::runtime::test::g_soundfonts;

TEST("Audio/UnrenderedEditsMidiAudioAndSemanticReadsMatchEagerOutput") {
    using engrave::score::rendering::score::ScoreRenderer;
    static loia::usize item_layouts = 0;

    struct Spy {
        Spy() {
            item_layouts = 0;
            ScoreRenderer::layout_hook = [](const auto *) { ++item_layouts; };
        }

        ~Spy() { ScoreRenderer::layout_hook = nullptr; }
    };

    for (const auto &name : {"ghost_note.mscx", "hairpins_and_repeats.mscx", "tab_grace_prebend.mscx"}) {
        INFO("{}", name);
        auto eager = detail::open_score(name);
        REQUIRE(eager);
        auto deferred = detail::open_score(name);
        REQUIRE(deferred);
        REQUIRE((*eager)->page_count());
        for (auto *document : {eager->get(), deferred->get()}) {
            auto notes = document->query({.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
            REQUIRE(notes);
            REQUIRE(!notes->elements.empty());
            REQUIRE(document->edit(
                engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetPitch{notes->elements.front().id, 67}})}));
        }
        REQUIRE((*eager)->page_count());
        const auto eager_outline = (*eager)->outline();
        REQUIRE(eager_outline);
        loia::Array<loia::Vec<loia::u8>, 2> midi;
        for (bool repeats : {false, true}) {
            auto output = (*eager)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = repeats});
            REQUIRE(output);
            midi[repeats] = loia::move(*output);
        }
        const auto eager_audio = detail::render_audio(**eager, {});
        REQUIRE(!eager_audio.bytes.empty());
        auto &master = *engrave::DocAccess::master_score(**deferred);
        const auto revision = (*deferred)->revision();
        const bool repeat_view = master.expand_repeats();
        Spy spy;
        const auto outline = (*deferred)->outline();
        REQUIRE(outline);
        CHECK(!outline->pages.has_value());
        CHECK(outline->title == eager_outline->title);
        CHECK(outline->composer == eager_outline->composer);
        CHECK(outline->duration == eager_outline->duration);
        CHECK(outline->measure_count == eager_outline->measure_count);
        REQUIRE((*deferred)->audio_tracks());
        auto notes = (*deferred)->query(
            {.types = loia::Vec<loia::String>::of(loia::String("Note")), .props = loia::Vec<loia::String>::of(loia::String("pitch"))});
        REQUIRE(notes);
        REQUIRE(!notes->elements.empty());
        REQUIRE((*deferred)->get(notes->elements.front().id, loia::Vec<loia::String>::of(loia::String("pitch"))));
        for (bool repeats : {false, true}) {
            auto output = (*deferred)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = repeats});
            REQUIRE(output);
            CHECK(*output == midi[repeats]);
            CHECK(master.expand_repeats() == repeat_view);
        }
        const auto audio = detail::render_audio(**deferred, {});
        CHECK(audio.bytes == eager_audio.bytes);
        CHECK(audio.result.frames == eager_audio.result.frames);
        CHECK((*deferred)->revision() == revision);
        CHECK(item_layouts == 0u);
        CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 0u);
        CHECK(master.layout_data_store()->layout_state.dirty);
        REQUIRE((*deferred)->page_count());
        CHECK(master.layout_data_store()->layout_state.whole_count + master.layout_data_store()->layout_state.range_count == 1u);
    }
}

TEST("Audio/EditThenRenderInvalidatesPlayback") {
    auto document = detail::open_score("ghost_note.mscx");
    REQUIRE(document);
    engrave::RenderOptions render_options;
    render_options.format = engrave::RenderFormat::SVG;
    const auto before_render = (*document)->render(render_options);
    REQUIRE(before_render);
    const auto before_audio = detail::render_audio(**document, {});
    REQUIRE(!before_audio.bytes.empty());
    const auto notes = (*document)->query(engrave::Query{.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
    REQUIRE(notes);
    REQUIRE(!notes->elements.empty());
    const auto edited = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetPitch{notes->elements.front().id, 85, loia::nullopt}})});
    REQUIRE(edited, "{}", edited.error().message.c_str());
    const auto after_render = (*document)->render(render_options);
    REQUIRE(after_render);
    CHECK(before_render->pages != after_render->pages);
    const auto after_audio = detail::render_audio(**document, {});
    REQUIRE(!after_audio.bytes.empty());
    CHECK(before_audio.bytes != after_audio.bytes);
    const auto repeated = detail::render_audio(**document, {});
    CHECK(after_audio.bytes == repeated.bytes);
}

TEST("Audio/EachEncoderWritesItsContainer") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document, "the corpus has no {}", detail::audio_score().c_str());

    struct Case {
        engrave::AudioFormat format;
        bool (*magic)(loia::Span<const loia::u8>);
        const char *name;
    };

    const Case cases[] = {
        {engrave::AudioFormat::WAV, [](loia::Span<const loia::u8> b) { return b.size() > 12 && detail::text_of(b.first(4)) == "RIFF"; },
         "WAV"},
        {engrave::AudioFormat::FLAC, [](loia::Span<const loia::u8> b) { return b.size() > 4 && detail::text_of(b.first(4)) == "fLaC"; },
         "FLAC"},
        {engrave::AudioFormat::OPUS, [](loia::Span<const loia::u8> b) { return b.size() > 4 && detail::text_of(b.first(4)) == "OggS"; },
         "Opus in Ogg"},
        {engrave::AudioFormat::MP3,
         [](loia::Span<const loia::u8> b) {
             return b.size() > 4 && (detail::text_of(b.first(3)) == "ID3" || (b[0] == 0xff && (b[1] & 0xe0) == 0xe0));
         },
         "MP3"},
    };

    for (const Case &entry : cases) {
        engrave::AudioOptions options;
        options.format = entry.format;
        const detail::Rendered rendered = detail::render_audio(**document, options);
        REQUIRE(rendered.bytes.size() > 0u, "{} produced nothing", entry.name);
        CHECK(entry.magic(rendered.bytes), "{} does not start with its container", entry.name);
        CHECK(rendered.result.frames > 0u, "{}", entry.name);
        CHECK(rendered.result.bytes > 0u, "{}", entry.name);
        CHECK_NEAR(rendered.result.seconds, double(rendered.result.frames) / 44100.0, 0.01, "{}", entry.name);
        if (entry.format == engrave::AudioFormat::WAV) {
            const auto wav = detail::decode_wav(rendered.bytes);
            REQUIRE(wav);
            CHECK(wav->channels == 2);
            CHECK(wav->sample_rate == 44100u);
            CHECK(wav->samples.size() == rendered.result.frames * 2);
            CHECK(wav->rms() > 1e-4, "the render is silent");
        }
    }
}

TEST("Audio/TheSinkReceivesTheStreamInChunks") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const detail::Rendered rendered = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    REQUIRE(rendered.bytes.size() > 0u);
    CHECK(rendered.chunks.size() >= 2u);
    loia::usize total = 0;
    for (const loia::usize chunk : rendered.chunks) total += chunk;
    CHECK(total == rendered.bytes.size());
    CHECK(rendered.result.bytes == rendered.bytes.size());
}

TEST("Audio/ByteBudgetsRejectWithoutPublishingAndIncludeHeaderPatches") {
    auto document = detail::open_score("ghost_note.mscx");
    REQUIRE(document);
    const auto expect_limit = [&](const engrave::AudioOptions &options) {
        loia::usize delivered = 0;
        const auto failed =
            (*document)->render_audio(options, [&delivered](loia::Span<const loia::u8> chunk) { delivered += chunk.size(); });
        REQUIRE(!failed);
        CHECK(failed.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
        CHECK(delivered == 0u);
    };

    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        INFO("{}", fmt_sv);
        engrave::AudioOptions options{.format = format};
        const auto original = detail::render_audio(**document, options);
        REQUIRE(!original.bytes.empty());
        options.max_bytes = original.bytes.size() - 1;
        expect_limit(options);
        options.max_bytes = original.bytes.size() + 1;
        CHECK(detail::render_audio(**document, options).bytes == original.bytes);
    }

    // Integer WAV (16/24-bit) stops at the byte limit without publishing partial audio.
    for (const int depth : {16, 24}) {
        engrave::AudioOptions options{.bit_depth = depth};
        const auto original = detail::render_audio(**document, options);
        REQUIRE(!original.bytes.empty());
        options.max_bytes = 64;
        expect_limit(options);
        options.max_bytes = original.bytes.size() + 1;
        CHECK(detail::render_audio(**document, options).bytes == original.bytes);
    }

    // max_write_bytes accounts for the 8-byte WAV header patch in end().
    engrave::AudioOptions wav_opts;
    const auto wav = detail::render_audio(**document, wav_opts);
    REQUIRE(!wav.bytes.empty());
    wav_opts.max_bytes = wav.bytes.size();
    wav_opts.max_write_bytes = wav.bytes.size();
    expect_limit(wav_opts);
    wav_opts.max_write_bytes = wav.bytes.size() + 8;
    CHECK(detail::render_audio(**document, wav_opts).bytes == wav.bytes);
}

// D4: render_audio drops per-render state between renders, so a failed/aborted render
// does not poison the next render and a second render equals a fresh process.
TEST("Audio/FailedSinkDoesNotPoisonNextRender") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const engrave::AudioOptions options{.format = engrave::AudioFormat::WAV};
    const auto expected = detail::render_audio(**document, options);
    REQUIRE(!expected.bytes.empty());
    engrave::AudioOptions limited = options;
    limited.max_bytes = 1;
    const auto failed = (*document)->render_audio(limited, [](loia::Span<const loia::u8>) {});
    REQUIRE(!failed);
    CHECK(failed.error().code == engrave::ErrorCode::RESOURCE_LIMIT);
    CHECK(expected.bytes == detail::render_audio(**document, options).bytes);
}

TEST("Audio/OutputOpenFailureReturnsIoAndNextRenderSucceeds") {
    const auto cache = detail::temp_file("blocked-output-cache");
    CHECK(detail::run_audio_probe(engrave::runtime::test::corpus_file(detail::audio_score()), cache,
                                  loia::Vec<loia::String>::of(loia::String("--test-output-open-failure"))) == 0);
    CHECK(!engrave::fs::exists(cache));
}

TEST("Audio/SecondRenderEqualsAFreshProcess") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const engrave::AudioOptions options{.format = engrave::AudioFormat::WAV};
    const detail::Rendered first = detail::render_audio(**document, options);
    const detail::Rendered second = detail::render_audio(**document, options);
    REQUIRE(!first.bytes.empty());
    CHECK(second.bytes == first.bytes);

    REQUIRE(engrave::fs::is_regular_file(engrave::runtime::test::probe_binary()));
    const auto out = detail::temp_file("fresh.wav");
    REQUIRE(detail::run_audio_probe(engrave::runtime::test::corpus_file(detail::audio_score()), out) == 0);
    const loia::Vec<loia::u8> fresh = detail::read_file(out);
    loia::ignore = engrave::fs::remove(out);
    REQUIRE(!fresh.empty());
    CHECK(fresh == second.bytes);
}

// Gate coverage without capture hooks: the process-wide Engine survives both orderings.
TEST("Audio/MixedScoreOrdersEqualFreshProcesses") {
    const loia::String root = engrave::fs::join(engrave::test::source_root(), "tests/data/playback_dod");
    const loia::Array<loia::String, 2> paths{engrave::fs::join(root, "mixed_score_a.mscx"),
                                             engrave::fs::join(root, "mixed_score_b.musicxml")};
    loia::Array<loia::Vec<loia::u8>, 2> fresh;
    for (loia::usize i = 0; i < paths.size(); ++i) {
        const auto out = detail::temp_file("mixed-fresh.wav");
        REQUIRE(detail::run_audio_probe(paths[i], out) == 0);
        fresh[i] = detail::read_file(out);
        loia::ignore = engrave::fs::remove(out);
        REQUIRE(!fresh[i].empty());
    }
    REQUIRE(fresh[0] != fresh[1]);
    for (const auto &order : {loia::Array<int, 3>{0, 1, 0}, loia::Array<int, 3>{1, 0, 1}}) {
        for (const int i : order) {
            INFO("{}", paths[i].c_str());
            auto opened = engrave::runtime::test::g_engine->open(paths[i]);
            REQUIRE(opened, "{}", opened.error().message.c_str());
            CHECK(detail::render_audio(**opened, {}).bytes == fresh[i]);
        }
    }
}

TEST("Audio/TheSoundFontListSelectsTheDefaultAndPerTrack") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    REQUIRE(g_soundfonts.size() >= 1u);
    const auto track_list = (*document)->audio_tracks();
    REQUIRE(track_list, "{}", track_list.error().message.c_str());
    REQUIRE(!track_list->tracks.empty());

    const engrave::AudioOptions options{.format = engrave::AudioFormat::WAV};
    const detail::Rendered defaults = detail::render_audio(**document, options);
    REQUIRE(!defaults.bytes.empty());
    auto original = (*document)->audio_mix();
    REQUIRE(original);
    auto overridden = options;
    overridden.tracks.push_back({.track = track_list->tracks.front().ref, .gain_db = -30, .pan = -1});
    auto quiet = detail::render_audio(**document, overridden);
    REQUIRE(!quiet.bytes.empty());
    CHECK(quiet.bytes != defaults.bytes);
    CHECK(*(*document)->audio_mix() == *original);
    if (g_soundfonts.size() < 2) SKIP("pass --soundfont= twice to compare two SoundFonts");

    engrave::AudioOptions per_track = options;
    engrave::TrackMixPatch choice;
    choice.track = track_list->tracks.front().ref;
    choice.soundfont = engrave::AssetRef{engrave::runtime::test::g_engine->assets(engrave::AssetKind::SOUNDFONT)[1].id};
    per_track.tracks.push_back(choice);
    const detail::Rendered alternate = detail::render_audio(**document, per_track);
    REQUIRE(!alternate.bytes.empty());
    CHECK(alternate.bytes != defaults.bytes);

    choice.soundfont = loia::String(engrave::fs::stem(engrave::runtime::test::g_engine->capabilities().soundfonts[1]));
    per_track.tracks.front() = choice;
    CHECK(detail::render_audio(**document, per_track).bytes == alternate.bytes);

    choice.soundfont = loia::String("no such font");
    per_track.tracks.front() = choice;
    const auto missing = (*document)->render_audio(per_track, [](loia::Span<const loia::u8>) {});
    REQUIRE(!missing);
    CHECK(missing.error().code == engrave::ErrorCode::NOT_FOUND);

    choice.soundfont = engrave::AssetRef{engrave::AssetId{99999}};
    per_track.tracks.front() = choice;
    const auto out_of_range = (*document)->render_audio(per_track, [](loia::Span<const loia::u8>) {});
    REQUIRE(!out_of_range);
    CHECK(out_of_range.error().reason == engrave::Reason::ASSET_UNKNOWN);
}

TEST("Audio/TheReverbSwitchChangesTheMix") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const detail::Rendered reverb = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    const detail::Rendered direct = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV, .reverb = false});
    REQUIRE(!reverb.bytes.empty());
    REQUIRE(direct.bytes.size() == reverb.bytes.size());
    CHECK(direct.bytes != reverb.bytes);
    const auto wav = detail::decode_wav(direct.bytes);
    REQUIRE(wav);
    CHECK(wav->rms() > 1e-4);
}

TEST("Audio/EncoderSettingsReachTheEncoder") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const detail::Rendered float32 = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    const detail::Rendered int16 = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV, .bit_depth = 16});
    const auto wav = detail::decode_wav(int16.bytes);
    REQUIRE(wav);
    CHECK(wav->bits == 16);
    CHECK(wav->format == 1);
    CHECK(int16.bytes.size() < float32.bytes.size());

    const detail::Rendered small = detail::render_audio(**document, {.format = engrave::AudioFormat::MP3, .bitrate_kbps = 64});
    const detail::Rendered large = detail::render_audio(**document, {.format = engrave::AudioFormat::MP3, .bitrate_kbps = 320});
    REQUIRE(!small.bytes.empty());
    CHECK(small.bytes.size() < large.bytes.size());
}

TEST("Audio/OptionsAreValidated") {
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const auto code_of = [&document](const engrave::AudioOptions &options,
                                     loia::usize *written = nullptr) -> loia::Optional<engrave::ErrorCode> {
        const auto result = (*document)->render_audio(options, [written](loia::Span<const loia::u8> b) {
            if (written) *written += b.size();
        });
        return result ? loia::nullopt : loia::Optional<engrave::ErrorCode>(result.error().code);
    };

    loia::usize written = 0;
    CHECK(code_of({.format = static_cast<engrave::AudioFormat>(4)}, &written) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(written == 0u);
    CHECK(code_of({.sample_rate = 48000}) == engrave::ErrorCode::UNSUPPORTED);
    CHECK(code_of({.sample_rate = 44100}) == loia::nullopt);
    CHECK(code_of({.tracks = loia::Vec<engrave::TrackMixPatch>::of(engrave::TrackMixPatch{.preset = "Grand Piano"})}) ==
          engrave::ErrorCode::UNSUPPORTED);
    CHECK(code_of({.tracks = loia::Vec<engrave::TrackMixPatch>::of(engrave::TrackMixPatch{.track = {}})}) ==
          engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.tracks = loia::Vec<engrave::TrackMixPatch>::of(
                       engrave::TrackMixPatch{.track = (*document)->audio_mix()->tracks.front().track},
                       engrave::TrackMixPatch{.track = (*document)->audio_mix()->tracks.front().track})}) ==
          engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.format = engrave::AudioFormat::FLAC, .bit_depth = 16}) == loia::nullopt);
    CHECK(code_of({.format = engrave::AudioFormat::FLAC, .bit_depth = 32}) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.format = engrave::AudioFormat::MP3, .bit_depth = 16}) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.format = engrave::AudioFormat::WAV, .bitrate_kbps = 192}) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.format = engrave::AudioFormat::MP3, .bitrate_kbps = 1000}) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.reverb_send = 1.5}) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.master_volume_db = 25.0}) == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(code_of({.tracks = loia::Vec<engrave::TrackMixPatch>::of(engrave::TrackMixPatch{
                       .track = (*document)->audio_mix()->tracks.front().track, .pan = 2.0})}) == engrave::ErrorCode::INVALID_ARGUMENT);
}

TEST("Audio/AudioTracksReportTheDefaultsAndTheExcerpt") {
    auto document = detail::open_score("custom_part_name.mscx");
    REQUIRE(document, "the corpus has no custom_part_name.mscx");
    const auto tracks = (*document)->audio_tracks();
    REQUIRE(tracks, "{}", tracks.error().message.c_str());
    REQUIRE(!tracks->tracks.empty());
    CHECK(tracks->tracks.front().part == 0);
    for (loia::usize index = 0; index < tracks->tracks.size(); ++index) {
        CHECK(tracks->tracks[index].track == static_cast<loia::i32>(index));
        CHECK(!tracks->tracks[index].part_id.empty());
        CHECK(tracks->tracks[index].mix.volume_db >= -120.0);
        CHECK(tracks->tracks[index].mix.volume_db <= 24.0);
    }

    // fixtures/audio/mix_parts.mscz's audiosettings.json mutes its Violin, and
    // its Violin excerpt's own file plays it; the default mix must say both
    // (fixtures/audio is part of the corpus).
    auto mixed = detail::open_score("mix_parts.mscz");
    if (!mixed) {
        loia::eprintln("note: fixtures/audio/mix_parts.mscz is not in the corpus; "
                       "the default mix and the excerpt mix were not checked");
        return;
    }
    const auto mix = (*mixed)->audio_tracks();
    REQUIRE(mix, "{}", mix.error().message.c_str());
    const auto violin = loia::find_if(mix->tracks.begin(), mix->tracks.end(),
                                      [](const engrave::AudioTrackInfo &track) { return track.instrument_id == "violin"; });
    REQUIRE(violin != mix->tracks.end(), "mix_parts.mscz has no violin track");
    CHECK(violin->mix.mute, "mix_parts.mscz's muted Violin is not in the default mix");

    const auto outline = (*mixed)->outline();
    REQUIRE(outline);
    REQUIRE(outline->excerpts.size() >= 2u);
    const auto excerpt_tracks = (*mixed)->audio_tracks(engrave::ScoreSel{outline->excerpts.front().id});
    REQUIRE(excerpt_tracks, "{}", excerpt_tracks.error().message.c_str());
    CHECK(excerpt_tracks->tracks.size() < mix->tracks.size(), "an excerpt lists every part of the master");
    REQUIRE(!excerpt_tracks->tracks.empty());
    CHECK(!excerpt_tracks->tracks.front().mix.mute, "the Violin excerpt kept the master's mute instead of its own audiosettings");
}

TEST("Audio/ScoreAudioMixDefaultsDosGuardsForceMuteAndInstrumentChange") {
    // 1. Empty / non-zip and malformed audiosettings.json partial recovery.
    CHECK(engrave::runtime::score_audio_mix_defaults("").is_neutral());
    CHECK(engrave::runtime::score_audio_mix_defaults("not a zip archive").is_neutral());
    constexpr loia::StrView partial = R"({
        "master":{"volumeDb":"-6","balance":0.25},
        "tracks":[
            {"partId":1,"instrumentId":"piano"},
            {"partId":"1","instrumentId":"piano","out":{"volumeDb":-6.125,"balance":2},
             "soloMuteState":{"solo":1,"mute":true}},
            {"partId":"1","instrumentId":"piano","out":{"volumeDb":12}}
        ]
    })";
    const auto mix = engrave::runtime::score_audio_mix_defaults(detail::make_audiosettings_zip(partial));
    CHECK(mix.master.volume_db == 0.0);
    CHECK(mix.master.balance == 0.25);
    REQUIRE(mix.tracks.size() == 1u);
    const auto &output = mix.tracks.at({"1", "piano"});
    CHECK(output.volume_db == -6.125);
    CHECK(output.balance == 0.0);
    CHECK(output.mute);
    CHECK(!output.solo);

    // 2. Hostile 100-deep JSON and >1 MiB uncompressed entry DoS guards.
    const loia::String nested = loia::String::repeated('[', 100) + loia::String::repeated(']', 100);
    CHECK(engrave::runtime::score_audio_mix_defaults(detail::make_audiosettings_zip({nested.data(), nested.size()})).is_neutral());
    const loia::String huge = loia::String::repeated(' ', 1024 * 1024 + 16);
    CHECK(engrave::runtime::score_audio_mix_defaults(detail::make_audiosettings_zip({huge.data(), huge.size()})).is_neutral());

    // 3. Default mix mutes chord-symbol tracks and preserves solo/mute state.
    engrave::runtime::ScoreAudioMixDefaults defaults;
    defaults.tracks.emplace(engrave::runtime::TrackIdentityKey{"1", "piano"}, engrave::AudioMix{.solo = true});
    auto track_infos = loia::Vec<engrave::runtime::ScoreAudioTrackInfo>::of(
        engrave::runtime::ScoreAudioTrackInfo{.part_id = "1", .instrument_id = "piano"},
        engrave::runtime::ScoreAudioTrackInfo{.part_id = "1", .instrument_id = "chords", .chord_symbols = true});
    const auto resolved = engrave::runtime::score_audio_default_mix(defaults, track_infos.as_span());
    CHECK(!defaults.is_neutral());
    REQUIRE(resolved.tracks.size() == 2u);
    CHECK(resolved.tracks[0].solo);
    CHECK(!resolved.tracks[0].mute);
    CHECK(resolved.tracks[1].mute);

    // 4. Instrument changes expose one track per instrument sharing the part identity.
    const auto changed_path = engrave::fs::join(engrave::test::source_root(), "engrave/tests/score/instrumentchange_data/change-ref.mscx");
    auto changed = engrave::runtime::test::g_engine->open(changed_path);
    REQUIRE(changed, "{}", changed.error().message.c_str());
    const auto tracks = engrave::runtime::score_audio_track_info(engrave::DocAccess::master_score(**changed));
    REQUIRE(tracks.size() == 3u);
    CHECK(tracks[0].part_id == tracks[1].part_id);
    CHECK(tracks[0].instrument_id != tracks[1].instrument_id);
}

// EngineOptions::audio_sample_rate is the engine's fixed rate: the probe in a
// fresh process renders at 48000 Hz with the same duration as the 44100 Hz render.
TEST("Audio/TheEngineSampleRateReachesTheEncoder") {
    const auto out = detail::temp_file("48k.wav");
    REQUIRE(detail::run_audio_probe(engrave::runtime::test::corpus_file(detail::audio_score()), out,
                                    loia::Vec<loia::String>::of(loia::String("--sample-rate=48000"))) == 0);
    const auto bytes = detail::read_file(out);
    loia::ignore = engrave::fs::remove(out);
    const auto wav = detail::decode_wav(bytes);
    REQUIRE(wav);
    CHECK(wav->sample_rate == 48000u);

    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const detail::Rendered base = detail::render_audio(**document, {});
    REQUIRE(base.result.frames > 0u);
    CHECK_NEAR(double(wav->samples.size() / 2) / 48000.0, double(base.result.frames) / 44100.0, 0.002);
}

// An excerpt renders as the master with the parts the excerpt does not have
// muted (masternotation.cpp:748-770): the same length, the excerpt's parts only.
TEST("Audio/AnExcerptRendersAsTheMasterWithItsOwnParts") {
    auto document = detail::open_score("mix_parts.mscz");
    if (!document) SKIP("fixtures/audio/mix_parts.mscz is not in the corpus");
    const auto outline = (*document)->outline();
    REQUIRE(outline);
    REQUIRE(outline->excerpts.size() >= 2u);

    const detail::Rendered full = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    const detail::Rendered part =
        detail::render_audio(**document, {.score = engrave::ScoreSel{outline->excerpts.front().id}, .format = engrave::AudioFormat::WAV});
    REQUIRE(!full.bytes.empty());
    REQUIRE(!part.bytes.empty());
    CHECK(part.result.frames == full.result.frames);
    CHECK(part.bytes != full.bytes);
}

TEST("Audio/AnEngineWithoutSoundFontsCannotRender") {
    const auto out = detail::temp_file("nosf.wav");
    CHECK(detail::run_audio_probe(engrave::runtime::test::corpus_file(detail::audio_score()), out, {}, false) == 2);
    loia::ignore = engrave::fs::remove(out);
}

} // namespace

TEST("Audio/ManagedSoundFontsPreserveNamesAndSeparateEqualBasenames", loia::test::Tag::Serial) {
    using namespace engrave::runtime::test;
    namespace fs = engrave::fs;
    if (g_soundfonts.size() < 2) SKIP("pass two different SoundFonts");
    const auto a_dir = detail::temp_file("first");
    const auto b_dir = detail::temp_file("second");
    REQUIRE(fs::create_directory(a_dir).value_or(false));
    REQUIRE(fs::create_directory(b_dir).value_or(false));
    const auto a = fs::join(a_dir, "Piano.sf2");
    const auto b = fs::join(b_dir, "Piano.sf2");
    const auto alias = fs::join(b_dir, "Alias.sf2");
    const auto cleanup = loia::make_defer([&] {
        for (const auto &path : {a, b, alias, a_dir, b_dir}) loia::ignore = fs::remove(path);
    });
    REQUIRE(fs::copy_file(g_soundfonts[0], a));
    REQUIRE(fs::copy_file(g_soundfonts[1], b));
    REQUIRE(fs::copy_file(g_soundfonts[1], alias));
    const ManagedTestEngine managed(loia::Vec<loia::String>::of(a));
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const auto startup = g_engine->soundfont_selection();
    REQUIRE(startup.size() == 1u);
    CHECK(startup[0].source_path == a);
    CHECK(fs::filename(startup[0].retained_path) == "Piano.sf2");
    CHECK(startup[0].retained_path != a);
    CHECK(!fs::status(startup[0].retained_path)->is_writable_perm());
    REQUIRE(fs::remove(a).value_or(false));
    const auto first = detail::render_audio(**document, {});
    REQUIRE(!first.bytes.empty());

    REQUIRE(fs::copy_file(g_soundfonts[0], a));
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(a, b, alias, b)));
    const auto files = g_engine->capabilities().soundfonts;
    REQUIRE(files.size() == 4u);
    CHECK(files[0] == startup[0].retained_path);
    CHECK(files[1] != files[0]);
    CHECK(files[1] == files[3]);
    CHECK(files[2] != files[1]);
    CHECK(fs::filename(files[1]) == "Piano.sf2");
    CHECK(fs::filename(files[2]) == "Alias.sf2");
    CHECK(!fs::status(files[1])->is_writable_perm());
    for (const auto &path : {a, b, alias}) REQUIRE(fs::remove(path).value_or(false));
    const auto render = [&](loia::String name) {
        engrave::TrackMixPatch track;
        track.track = (*document)->audio_mix()->tracks.front().track;
        track.soundfont = loia::move(name);
        return detail::render_audio(**document, {.tracks = loia::Vec<engrave::TrackMixPatch>::of(track)}).bytes;
    };
    const auto second = render(b);
    REQUIRE(!second.empty());
    CHECK(first.bytes != second);
    CHECK(render("Piano") == first.bytes);
    CHECK(render("Alias") == second);
    CHECK(render(files[1]) == second);
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(files[1])));
    CHECK(fs::exists(files[0]));
    CHECK(!fs::exists(files[2]));
    CHECK(fs::exists(files[1]));
    CHECK(detail::render_audio(**document, {}).bytes == second);
    REQUIRE(g_engine->set_soundfonts({}));
    CHECK(!fs::exists(files[1]));
    CHECK(!fs::exists(fs::parent_path(files[1])));
}

TEST("RuntimeAssets/ReplacedSoundFontsKeepTheirSourceNamesAndKind") {
    using namespace engrave::runtime::test;
    REQUIRE(!g_soundfonts.empty());
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);

    struct Restore {
        ~Restore() { loia::ignore = g_engine->set_soundfonts(g_soundfonts); }
    } restore;

    REQUIRE(g_engine->set_soundfonts(g_soundfonts));
    const auto selection = g_engine->capabilities().soundfonts;
    REQUIRE(selection.size() == g_soundfonts.size());
    for (const auto &path : selection) g_retained_for_cleanup.push_back(path);

    const auto lower = [](loia::StrView text) {
        loia::String result(text);
        for (char &c : result)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return result;
    };
    for (loia::usize i = 0; i < g_soundfonts.size(); ++i) {
        const auto source = engrave::fs::absolute(g_soundfonts[i]);
        REQUIRE(source);
        // The retained copy is a different file of the same .sf2/.sf3 kind.
        CHECK(selection[i] != *source);
        CHECK(lower(engrave::fs::extension(selection[i])) == lower(engrave::fs::extension(*source)));

        engrave::TrackMixPatch track;
        track.track = (*document)->audio_mix()->tracks.front().track;
        track.soundfont = engrave::AssetRef{selection[i]};
        const auto by_index = detail::render_audio(**document, {.tracks = loia::Vec<engrave::TrackMixPatch>::of(track)});
        REQUIRE(!by_index.bytes.empty());
        // Selection by the caller's names behaves as after Engine::create, and the
        // retained path listed by capabilities() keeps working.
        for (const loia::String name :
             {loia::String(engrave::fs::stem(*source)), loia::String(engrave::fs::filename(*source)), *source, selection[i]}) {
            track.soundfont = name;
            const auto by_name = detail::render_audio(**document, {.tracks = loia::Vec<engrave::TrackMixPatch>::of(track)});
            CHECK(by_name.bytes == by_index.bytes, "SoundFont {} selected as '{}'", i, name);
        }
    }

    engrave::TrackMixPatch unknown;
    unknown.track = (*document)->audio_mix()->tracks.front().track;
    unknown.soundfont = loia::String("no such font");
    const auto missing =
        (*document)->render_audio({.tracks = loia::Vec<engrave::TrackMixPatch>::of(unknown)}, [](loia::Span<const loia::u8>) {});
    REQUIRE(!missing);
    CHECK(missing.error().code == engrave::ErrorCode::NOT_FOUND);
    CHECK(missing.error().reason == engrave::Reason::ASSET_UNKNOWN);
}

TEST("RuntimeAssets/SoundFontReplacementChangesTheNextRenderIsAtomicAndABAIdentical") {
    using namespace engrave::runtime::test;
    if (g_soundfonts.size() < 2) SKIP("pass two different SoundFonts");
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    const auto revision = (*document)->revision();
    const auto mix_before = (*document)->audio_tracks();
    REQUIRE(mix_before);

    struct Restore {
        ~Restore() { loia::ignore = g_engine->set_soundfonts(g_soundfonts); }
    } restore;

    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    const auto first = detail::render_audio(**document, {});
    REQUIRE(!first.bytes.empty());
    const auto copy = detail::temp_file("replacement.sf2");
    REQUIRE(engrave::fs::copy_file(g_soundfonts[1], copy, true));
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(copy)));
    const auto selection = g_engine->capabilities().soundfonts;
    REQUIRE(selection.size() == 1u);
    g_retained_for_cleanup = selection;
    CHECK(selection[0] != copy);
    loia::ignore = engrave::fs::remove(copy);
    const auto second = detail::render_audio(**document, {});
    REQUIRE(!second.bytes.empty());
    CHECK(first.bytes != second.bytes);
    engrave::TrackMixPatch by_path_track;
    by_path_track.track = (*document)->audio_mix()->tracks.front().track;
    by_path_track.soundfont = selection[0];
    CHECK(detail::render_audio(**document, {.tracks = loia::Vec<engrave::TrackMixPatch>::of(by_path_track)}).bytes == second.bytes);

    auto missing = g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0], copy));
    REQUIRE(!missing);
    CHECK(missing.error().code == engrave::ErrorCode::NOT_FOUND);
    const auto bad = detail::temp_file("malformed.sf2");
    REQUIRE(engrave::fs::write_file_string(bad, loia::StrView("RIFF\x04\0\0\0sfbk", 12)));
    auto invalid = g_engine->set_soundfonts(loia::Vec<loia::String>::of(bad));
    loia::ignore = engrave::fs::remove(bad);
    REQUIRE(!invalid);
    CHECK(invalid.error().code == engrave::ErrorCode::INVALID_INPUT);
    CHECK(g_engine->capabilities().soundfonts == selection);
    CHECK(detail::render_audio(**document, {}).bytes == second.bytes);

    REQUIRE(g_engine->set_soundfonts({}));
    auto disabled = (*document)->render_audio({}, [](loia::Span<const loia::u8>) {});
    REQUIRE(!disabled);
    CHECK(disabled.error().code == engrave::ErrorCode::UNSUPPORTED);

    // Returning to SoundFont A must match the initial A render bit-for-bit.
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    CHECK(detail::render_audio(**document, {}).bytes == first.bytes);

    REQUIRE(g_engine->set_soundfonts(g_soundfonts));
    CHECK((*document)->revision() == revision);
    const auto mix_after = (*document)->audio_tracks();
    REQUIRE(mix_after);
    REQUIRE(mix_after->tracks.size() == mix_before->tracks.size());
    CHECK(mix_after->master.volume_db == mix_before->master.volume_db);
    CHECK(mix_after->master.balance == mix_before->master.balance);
    for (loia::usize i = 0; i < mix_after->tracks.size(); ++i) {
        CHECK(mix_after->tracks[i].mix.volume_db == mix_before->tracks[i].mix.volume_db);
        CHECK(mix_after->tracks[i].mix.balance == mix_before->tracks[i].mix.balance);
        CHECK(mix_after->tracks[i].mix.mute == mix_before->tracks[i].mix.mute);
        CHECK(mix_after->tracks[i].mix.solo == mix_before->tracks[i].mix.solo);
    }
}

TEST("RuntimeAssets/MissingRetainedSoundFontFailsRenderInsteadOfProducingSilence", loia::test::Tag::Serial) {
    using namespace engrave::runtime::test;
    namespace fs = engrave::fs;
    if (g_soundfonts.empty()) SKIP("pass at least one SoundFont");
    const auto copy = detail::temp_file("vanishing.sf2");
    const auto cleanup = loia::make_defer([&] { loia::ignore = fs::remove(copy); });
    REQUIRE(fs::copy_file(g_soundfonts[0], copy, true));

    const ManagedTestEngine managed({});
    auto document = detail::open_score(detail::audio_score());
    REQUIRE(document);
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(copy)));
    REQUIRE(fs::remove(copy).value_or(false));

    const auto selection = g_engine->soundfont_selection();
    REQUIRE(selection.size() == 1u);
    const loia::String retained = selection[0].retained_path;
    REQUIRE(fs::is_regular_file(retained));
    REQUIRE(fs::set_read_only(retained, false));
    REQUIRE(fs::remove(retained).value_or(false));

    // Reused metadata skips revalidation; FluidTrackSource must fail the track
    // when FluidSynth cannot load the missing file rather than emitting silence.
    const auto rendered = (*document)->render_audio({}, [](loia::Span<const loia::u8>) {});
    REQUIRE(!rendered);
    CHECK(rendered.error().code == engrave::ErrorCode::ENGINE_FAILURE);
}

namespace {

// Builds a tiny valid SF2 containing a single preset (bank 0, program 0) backed
// by a short sine sample, so tests can exercise per-track SoundFont routing and
// FluidSynth bank/program substitution without external extra SoundFonts.
loia::Vec<loia::u8> make_minimal_bank0_sf2() {
    const auto push_u16 = [](loia::Vec<loia::u8> &out, loia::u16 v) {
        out.push_back(static_cast<loia::u8>(v & 0xFFu));
        out.push_back(static_cast<loia::u8>((v >> 8) & 0xFFu));
    };
    const auto push_u32 = [](loia::Vec<loia::u8> &out, loia::u32 v) {
        out.push_back(static_cast<loia::u8>(v & 0xFFu));
        out.push_back(static_cast<loia::u8>((v >> 8) & 0xFFu));
        out.push_back(static_cast<loia::u8>((v >> 16) & 0xFFu));
        out.push_back(static_cast<loia::u8>((v >> 24) & 0xFFu));
    };
    const auto push_fourcc = [](loia::Vec<loia::u8> &out, loia::StrView tag) {
        for (loia::usize i = 0; i < 4; ++i) out.push_back(static_cast<loia::u8>(tag[i]));
    };
    const auto push_padded = [](loia::Vec<loia::u8> &out, loia::StrView text, loia::usize width) {
        for (loia::usize i = 0; i < width; ++i) out.push_back(i < text.size() ? static_cast<loia::u8>(text[i]) : 0);
    };
    const auto make_chunk = [&](loia::StrView tag, loia::Span<const loia::u8> body) {
        loia::Vec<loia::u8> out;
        push_fourcc(out, tag);
        push_u32(out, static_cast<loia::u32>(body.size()));
        out.append_range(body);
        if (body.size() & 1u) out.push_back(0);
        return out;
    };
    const auto make_list = [&](loia::StrView form, loia::Span<const loia::u8> body) {
        loia::Vec<loia::u8> payload;
        push_fourcc(payload, form);
        payload.append_range(body);
        return make_chunk("LIST", payload);
    };

    // INFO list
    loia::Vec<loia::u8> ifil;
    push_u16(ifil, 2);
    push_u16(ifil, 1);
    const loia::StrView isng_str("EMU8000\0", 8);
    const loia::StrView inam_str("MinimalBank0\0\0", 14);
    loia::Vec<loia::u8> info_body;
    info_body.append_range(make_chunk("ifil", ifil));
    info_body.append_range(make_chunk("isng", isng_str.as_bytes()));
    info_body.append_range(make_chunk("INAM", inam_str.as_bytes()));
    const auto info = make_list("INFO", info_body);

    // sdta list: 128 samples of sine wave + 64 trailing zeros (SF2 requires >= 46 zeros).
    loia::Vec<loia::u8> smpl;
    for (int i = 0; i < 128; ++i) {
        const double angle = 2.0 * 3.14159265358979323846 * double(i) / 32.0;
        const auto s = static_cast<loia::i16>(loia::sin(angle) * 20000.0);
        push_u16(smpl, static_cast<loia::u16>(s));
    }
    for (int i = 0; i < 64; ++i) push_u16(smpl, 0);
    const auto sdta = make_list("sdta", make_chunk("smpl", smpl));

    // pdta list
    loia::Vec<loia::u8> phdr;
    push_padded(phdr, "Piano", 20);
    push_u16(phdr, 0); // preset
    push_u16(phdr, 0); // bank
    push_u16(phdr, 0); // bag
    push_u32(phdr, 0);
    push_u32(phdr, 0);
    push_u32(phdr, 0);
    push_padded(phdr, "EOP", 20);
    push_u16(phdr, 0);
    push_u16(phdr, 0);
    push_u16(phdr, 1);
    push_u32(phdr, 0);
    push_u32(phdr, 0);
    push_u32(phdr, 0);

    loia::Vec<loia::u8> pbag;
    push_u16(pbag, 0);
    push_u16(pbag, 0);
    push_u16(pbag, 1);
    push_u16(pbag, 0);

    loia::Vec<loia::u8> pmod(10);

    loia::Vec<loia::u8> pgen;
    push_u16(pgen, 41); // instrument
    push_u16(pgen, 0);
    push_u16(pgen, 0);
    push_u16(pgen, 0);

    loia::Vec<loia::u8> inst;
    push_padded(inst, "Inst", 20);
    push_u16(inst, 0);
    push_padded(inst, "EOI", 20);
    push_u16(inst, 1);

    loia::Vec<loia::u8> ibag;
    push_u16(ibag, 0);
    push_u16(ibag, 0);
    push_u16(ibag, 2);
    push_u16(ibag, 0);

    loia::Vec<loia::u8> imod(10);

    loia::Vec<loia::u8> igen;
    push_u16(igen, 54); // sampleModes = loop continuously
    push_u16(igen, 1);
    push_u16(igen, 53); // sampleID
    push_u16(igen, 0);
    push_u16(igen, 0);
    push_u16(igen, 0);

    loia::Vec<loia::u8> shdr;
    push_padded(shdr, "Sine", 20);
    push_u32(shdr, 0);     // start
    push_u32(shdr, 128);   // end
    push_u32(shdr, 0);     // startLoop
    push_u32(shdr, 64);    // endLoop
    push_u32(shdr, 44100); // sampleRate
    shdr.push_back(60);    // origPitch
    shdr.push_back(0);     // pitchCorrection
    push_u16(shdr, 0);     // sampleLink
    push_u16(shdr, 1);     // monoSample
    for (int i = 0; i < 46; ++i) shdr.push_back(0);

    loia::Vec<loia::u8> pdta_body;
    pdta_body.append_range(make_chunk("phdr", phdr));
    pdta_body.append_range(make_chunk("pbag", pbag));
    pdta_body.append_range(make_chunk("pmod", pmod));
    pdta_body.append_range(make_chunk("pgen", pgen));
    pdta_body.append_range(make_chunk("inst", inst));
    pdta_body.append_range(make_chunk("ibag", ibag));
    pdta_body.append_range(make_chunk("imod", imod));
    pdta_body.append_range(make_chunk("igen", igen));
    pdta_body.append_range(make_chunk("shdr", shdr));
    const auto pdta = make_list("pdta", pdta_body);

    loia::Vec<loia::u8> riff_body;
    push_fourcc(riff_body, "sfbk");
    riff_body.append_range(info);
    riff_body.append_range(sdta);
    riff_body.append_range(pdta);
    return make_chunk("RIFF", riff_body);
}

} // namespace

TEST("Audio/PerTrackMixSoundFontRoutingAndPresetSubstitutionWarnings", loia::test::Tag::Serial) {
    using namespace engrave::runtime::test;
    namespace fs = engrave::fs;
    if (g_soundfonts.empty()) SKIP("pass at least one SoundFont");

    const auto minimal_sf2 = detail::temp_file("minimal-bank0.sf2");
    const auto cleanup = loia::make_defer([&] { loia::ignore = fs::remove(minimal_sf2); });
    const auto sf2_bytes = make_minimal_bank0_sf2();
    REQUIRE(fs::write_file_bytes(minimal_sf2, sf2_bytes));

    const ManagedTestEngine managed(loia::Vec<loia::String>::of(g_soundfonts[0], minimal_sf2));
    const loia::String gm_name(fs::filename(g_soundfonts[0]));
    const loia::String min_name(fs::filename(minimal_sf2));

    constexpr loia::StrView score_xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"><StaffType group="pitched"/></Staff>
<Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><trackName>Piano</trackName>
<Channel><program value="0"/></Channel></Instrument></Part>
<Part id="2"><Staff id="2"><StaffType group="percussion"/></Staff>
<Instrument id="drumset"><instrumentId>drum.group.set</instrumentId><trackName>Drumset</trackName><useDrumset>1</useDrumset>
<Channel><controller ctrl="0" value="1"/><controller ctrl="32" value="0"/><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>half</durationType></Rest></voice></Measure></Staff>
<Staff id="2"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>36</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>half</durationType></Rest></voice></Measure></Staff>
</Score></museScore>)";

    auto doc = g_engine->open(score_xml.as_bytes());
    REQUIRE(doc, "{}", doc.error().message);

    // 1. Default render uses GM SoundFont (index 0): Drumset bank 128 prog 0 resolves cleanly without warnings.
    auto tracks = (*doc)->audio_tracks();
    REQUIRE((tracks && tracks->tracks.size() == 2u));
    CHECK(tracks->tracks[0].soundfont == loia::Optional<loia::String>(gm_name));
    CHECK(tracks->tracks[0].bank == loia::Optional<int>(0));
    CHECK(tracks->tracks[0].program == loia::Optional<int>(0));
    CHECK(tracks->tracks[1].soundfont == loia::Optional<loia::String>(gm_name));
    CHECK(tracks->tracks[1].bank == loia::Optional<int>(128));
    CHECK(tracks->tracks[1].program == loia::Optional<int>(0));

    const auto baseline = detail::render_audio(**doc, {});
    REQUIRE(!baseline.bytes.empty());
    CHECK(baseline.result.warnings.empty());

    // 2. Route Piano to minimal-bank0.sf2 via SetAudioMix -> persists in MSCZ, changes render, matches per-render override.
    auto mix = (*doc)->audio_mix();
    REQUIRE((mix && mix->tracks.size() == 2u));
    engrave::SetAudioMix piano_override;
    engrave::TrackMixPatch piano_patch;
    piano_patch.track = mix->tracks[0].track;
    piano_patch.soundfont = loia::String(fs::stem(minimal_sf2));
    piano_override.tracks.push_back(loia::move(piano_patch));
    const auto set_ok = (*doc)->set_audio_mix(piano_override);
    REQUIRE((set_ok && !set_ok->rejection));
    CHECK((*doc)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>(min_name));
    CHECK((*doc)->audio_tracks()->tracks[0].soundfont == loia::Optional<loia::String>(min_name));
    CHECK((*doc)->audio_tracks()->tracks[1].soundfont == loia::Optional<loia::String>(gm_name));

    const auto routed = detail::render_audio(**doc, {});
    REQUIRE(!routed.bytes.empty());
    CHECK(routed.bytes != baseline.bytes);
    CHECK(routed.result.warnings.empty());

    // Reopening from MSCZ preserves the per-track SoundFont override and renders identically.
    const auto saved = (*doc)->export_score({.format = engrave::Format::MSCZ});
    REQUIRE(saved);
    auto reopened = g_engine->open(*saved);
    REQUIRE(reopened);
    CHECK((*reopened)->audio_mix()->tracks[0].soundfont == loia::Optional<loia::String>(min_name));
    CHECK(detail::render_audio(**reopened, {}).bytes == routed.bytes);

    // 3. Route Drumset (bank 128, prog 0) to minimal-bank0.sf2 -> emits AUDIO_PRESET_SUBSTITUTED warning!
    engrave::SetAudioMix drum_override;
    engrave::TrackMixPatch drum_patch;
    drum_patch.track = mix->tracks[1].track;
    drum_patch.soundfont = min_name;
    drum_override.tracks.push_back(loia::move(drum_patch));
    const auto set_drum = (*doc)->set_audio_mix(drum_override);
    REQUIRE((set_drum && !set_drum->rejection));

    const auto substituted = detail::render_audio(**doc, {});
    REQUIRE(!substituted.bytes.empty());
    CHECK(loia::any_of(substituted.result.warnings.span(), [&](const engrave::ExportWarning &w) {
        return w.code == engrave::export_warning_code::audio_preset_substituted && w.message.contains("bank 128 program 0") &&
               w.message.contains(min_name);
    }));

    // 4. Reloading the saved score in an engine without minimal-bank0.sf2 emits AUDIO_SOUNDFONT_FALLBACK and still renders.
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    auto fallback_doc = g_engine->open(*saved);
    REQUIRE(fallback_doc);
    const auto fallback = detail::render_audio(**fallback_doc, {});
    REQUIRE(!fallback.bytes.empty());
    CHECK(fallback.bytes == baseline.bytes);
    CHECK(loia::any_of(fallback.result.warnings.span(), [&](const engrave::ExportWarning &w) {
        return w.code == engrave::export_warning_code::audio_soundfont_fallback && w.message.contains(min_name);
    }));
}

TEST("Audio/DuplicateSoundFontFilenamesRejectAmbiguityAndSurviveReorder", loia::test::Tag::Serial) {
    using namespace engrave::runtime::test;
    namespace fs = engrave::fs;
    if (g_soundfonts.empty()) SKIP("pass at least one SoundFont");

    const auto base_dir = detail::temp_file("dup-sf-dirs");
    const auto dir_a = fs::join(base_dir, "dirA");
    const auto dir_b = fs::join(base_dir, "dirB");
    const auto sf_a = fs::join(dir_a, "SharedName.sf2");
    const auto sf_b = fs::join(dir_b, "SharedName.sf2");
    const auto cleanup = loia::make_defer([&] { loia::ignore = fs::remove_all(base_dir); });
    REQUIRE(fs::create_directories(dir_a).has_value());
    REQUIRE(fs::create_directories(dir_b).has_value());
    REQUIRE(fs::copy_file(g_soundfonts[0], sf_a, true));
    REQUIRE(fs::write_file_bytes(sf_b, make_minimal_bank0_sf2()));

    const ManagedTestEngine managed(loia::Vec<loia::String>::of(sf_a, sf_b));
    constexpr loia::StrView score_xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"><StaffType group="pitched"/></Staff>
<Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><trackName>Piano</trackName>
<Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>half</durationType></Rest></voice></Measure></Staff>
</Score></museScore>)";
    auto doc = g_engine->open(score_xml.as_bytes());
    REQUIRE(doc);
    const auto track = (*doc)->audio_mix()->tracks.front().track;

    // Ambiguous filename "SharedName.sf2" must be rejected rather than silently picking index 0.
    engrave::SetAudioMix ambiguous;
    engrave::TrackMixPatch amb_patch;
    amb_patch.track = track;
    amb_patch.soundfont = loia::String("SharedName.sf2");
    ambiguous.tracks.push_back(loia::move(amb_patch));
    const auto amb_res = (*doc)->set_audio_mix(ambiguous);
    REQUIRE(!amb_res);
    CHECK(amb_res.error().code == engrave::ErrorCode::INVALID_ARGUMENT);
    CHECK(amb_res.error().message.contains("ambiguous"));

    // Selecting dirB/SharedName.sf2 by canonical path persists an unambiguous path and renders dirB audio.
    engrave::SetAudioMix select_b;
    engrave::TrackMixPatch b_patch;
    b_patch.track = track;
    b_patch.soundfont = sf_b;
    select_b.tracks.push_back(loia::move(b_patch));
    const auto ok_b = (*doc)->set_audio_mix(select_b);
    REQUIRE((ok_b && !ok_b->rejection));
    const auto persisted = (*doc)->audio_mix()->tracks.front().soundfont;
    REQUIRE(persisted.has_value());
    CHECK(*persisted != "SharedName.sf2");

    const auto render_b_before = detail::render_audio(**doc, {});
    REQUIRE(!render_b_before.bytes.empty());

    // Reorder SoundFonts to [sf_b, sf_a]: saved canonical path still routes to sf_b, and exact registry
    // name "SharedName" still resolves to sf_a (not sf_b at index 0!).
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(sf_b, sf_a)));
    CHECK(detail::render_audio(**doc, {}).bytes == render_b_before.bytes);

    engrave::TrackMixPatch by_reg_a;
    by_reg_a.track = track;
    by_reg_a.soundfont = loia::String("SharedName");
    const auto render_a_by_reg = detail::render_audio(**doc, {.tracks = loia::Vec<engrave::TrackMixPatch>::of(by_reg_a)});
    engrave::TrackMixPatch by_path_a;
    by_path_a.track = track;
    by_path_a.soundfont = sf_a;
    const auto render_a_by_path = detail::render_audio(**doc, {.tracks = loia::Vec<engrave::TrackMixPatch>::of(by_path_a)});
    CHECK(render_a_by_reg.bytes == render_a_by_path.bytes);
    CHECK(render_a_by_reg.bytes != render_b_before.bytes);
}

TEST("Audio/Ms4AudioSettingsExportAndDesktopLoadRender", loia::test::Tag::Serial) {
    using namespace engrave::runtime::test;
    namespace fs = engrave::fs;
    if (g_soundfonts.empty()) SKIP("pass at least one SoundFont");

    const auto sf_dir = detail::temp_file("ms4-sf-dir");
    const auto abbey_sf2 = fs::join(sf_dir, "Abbey-Steinway-D-v1.9.sf2");
    const auto cleanup = loia::make_defer([&] { loia::ignore = fs::remove_all(sf_dir); });
    REQUIRE(fs::create_directories(sf_dir).has_value());
    REQUIRE(fs::write_file_bytes(abbey_sf2, make_minimal_bank0_sf2()));

    const ManagedTestEngine managed(loia::Vec<loia::String>::of(g_soundfonts[0], abbey_sf2));
    constexpr loia::StrView score_xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"><StaffType group="pitched"/></Staff>
<Instrument id="piano"><instrumentId>keyboard.piano</instrumentId><trackName>Piano</trackName>
<Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>half</durationType></Rest></voice></Measure></Staff>
</Score></museScore>)";

    auto doc = g_engine->open(score_xml.as_bytes());
    REQUIRE(doc, "{}", doc.error().message.c_str());
    const auto baseline = detail::render_audio(**doc, {.reverb = true, .reverb_send = 0.05});
    REQUIRE(!baseline.bytes.empty());

    engrave::SetAudioMix patch{.reverb = true, .reverb_send = 0.05};
    engrave::TrackMixPatch piano_patch;
    piano_patch.track = (*doc)->audio_mix()->tracks[0].track;
    piano_patch.soundfont = loia::String("Abbey-Steinway-D-v1.9.sf2");
    patch.tracks.push_back(loia::move(piano_patch));
    const auto edited = (*doc)->set_audio_mix(patch);
    REQUIRE((edited && !edited->rejection));

    const auto routed = detail::render_audio(**doc, {});
    REQUIRE(!routed.bytes.empty());
    CHECK(routed.bytes != baseline.bytes);
    CHECK(routed.result.warnings.empty());

    // Export both 5.00 and 4.70 MSCZ and verify MS4 audiosettings.json payload.
    const auto saved500 = (*doc)->export_score({.format = engrave::Format::MSCZ});
    REQUIRE(saved500);
    const auto saved470 = (*doc)->export_score({.format = engrave::Format::MSCZ, .native_version = "4.70"});
    REQUIRE(saved470, "{}", saved470.error().message.c_str());

    loia::String exported_json_text;
    for (const auto *archive : loia::Array{&*saved500, &*saved470}) {
        engrave::base::io::ByteView view(*archive);
        REQUIRE(view.open(engrave::base::io::IODevice::READ_ONLY));
        engrave::base::ZipReader zip(&view);
        const auto raw = zip.file_data("audiosettings.json");
        const loia::String text(loia::StrView(reinterpret_cast<const char *>(raw.data()), raw.size()));
        if (exported_json_text.empty()) exported_json_text = text;
        auto parsed = loia::parse_json(text);
        REQUIRE(parsed);
        CHECK((*parsed)["activeSoundProfile"].str_or() == "MuseScore Basic");
        CHECK((*parsed)["aux"][0]["out"]["fxChain"]["0"]["resourceMeta"]["id"].str_or() == "Muse Reverb");
        CHECK((*parsed)["tracks"][0]["in"]["resourceMeta"]["id"].str_or() == "Abbey-Steinway-D-v1.9");
        CHECK((*parsed)["tracks"][0]["in"]["resourceMeta"]["attributes"]["soundFontName"].str_or() == "Abbey-Steinway-D-v1.9");
        CHECK((*parsed)["tracks"][0]["in"]["resourceMeta"]["attributes"]["playbackSetupData"].str_or() == "keyboards.piano");
        CHECK((*parsed)["tracks"][0]["out"]["auxSends"][0]["active"].try_bool().value_or(false));
        CHECK((*parsed)["tracks"][0]["out"]["auxSends"][0]["signalAmount"].try_f64().value_or(-1.0) == 0.05);
    }

    // Build a desktop-MS4-only MSCZ (stripping engrave's custom soundfont/reverb/reverbSend keys).
    auto ms4_only = loia::parse_json(exported_json_text);
    REQUIRE(ms4_only);
    ms4_only->try_object()->erase("reverb");
    ms4_only->try_object()->erase("reverbSend");
    (*ms4_only->try_object())["tracks"].try_array()->front().try_object()->erase("soundfont");
    const loia::String stripped = loia::dump_json(*ms4_only);

    loia::Vec<loia::u8> ms4_mscz;
    {
        engrave::base::io::Buffer buf(&ms4_mscz);
        REQUIRE(buf.open(engrave::base::io::IODevice::WRITE_ONLY));
        engrave::base::ZipWriter zw(&buf);
        zw.add_file("score.mscx", score_xml.as_bytes());
        zw.add_file("META-INF/container.xml",
                    loia::StrView(R"(<container><rootfiles><rootfile full-path="score.mscx"/></rootfiles></container>)").as_bytes());
        zw.add_file("audiosettings.json", stripped.view().as_bytes());
        zw.close();
        buf.close();
    }

    // Reopening desktop-MS4-only archive resolves Abbey-Steinway-D-v1.9 by stem and renders identically.
    auto ms4_doc = g_engine->open(ms4_mscz);
    REQUIRE(ms4_doc, "{}", ms4_doc.error().message.c_str());
    auto ms4_mix = (*ms4_doc)->audio_mix();
    REQUIRE(ms4_mix);
    CHECK(ms4_mix->reverb);
    CHECK(ms4_mix->reverb_send == 0.05);
    CHECK(ms4_mix->tracks[0].soundfont == loia::Optional<loia::String>("Abbey-Steinway-D-v1.9"));
    const auto ms4_rendered = detail::render_audio(**ms4_doc, {});
    CHECK(ms4_rendered.bytes == routed.bytes);
    CHECK(ms4_rendered.result.warnings.empty());

    // Without Abbey-Steinway-D-v1.9 loaded, opening succeeds and render gracefully falls back without NOT_FOUND.
    REQUIRE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    auto fallback_doc = g_engine->open(ms4_mscz);
    REQUIRE(fallback_doc, "{}", fallback_doc.error().message.c_str());
    const auto fallback = detail::render_audio(**fallback_doc, {});
    CHECK(fallback.bytes == baseline.bytes);
    CHECK(loia::any_of(fallback.result.warnings.span(), [](const engrave::ExportWarning &w) {
        return w.code == engrave::export_warning_code::audio_soundfont_fallback && w.message.contains("Abbey-Steinway-D-v1.9");
    }));
}
