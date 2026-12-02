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

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string_view>

#include <gtest/gtest.h>
#include <loia/array.h>
#include <loia/box.h>
#include <loia/fmt.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/state.h"
#include "engraving/dom/masterscore.h"
#include "engraving/rendering/score/scorerenderer.h"
#include "output_fixture.h"
#include <engrave/engrave.h>

namespace music::test::detail {

loia::Vec<loia::u8> read_file(loia::StrView path) { return engrave::fs::read_file_bytes(path).value_or(loia::Vec<loia::u8>{}); }

loia::String text_of(loia::Span<const loia::u8> bytes) { return loia::String(reinterpret_cast<const char *>(bytes.data()), bytes.size()); }

loia::u32 little32(const loia::u8 *bytes) {
    return loia::u32(bytes[0]) | (loia::u32(bytes[1]) << 8) | (loia::u32(bytes[2]) << 16) | (loia::u32(bytes[3]) << 24);
}

loia::u16 little16(const loia::u8 *bytes) { return loia::u16(bytes[0] | (loia::u16(bytes[1]) << 8)); }

struct Wav {
    loia::u16 format = 0; // 3 = IEEE float
    loia::u16 channels = 0;
    loia::u32 sample_rate = 0;
    loia::u16 bits = 0;
    loia::Vec<float> samples; // interleaved, float32 form only

    double rms() const {
        if (samples.empty()) return 0.0;
        double sum = 0.0;
        for (const float sample : samples) sum += double(sample) * sample;
        return loia::sqrt(sum / double(samples.size()));
    }
};

loia::Optional<Wav> decode_wav(loia::Span<const loia::u8> bytes, loia::String &error) {
    if (bytes.size() < 12 || text_of(bytes.first(4)) != "RIFF" || text_of(bytes.subspan(8, 4)) != "WAVE") {
        error = "not a RIFF/WAVE file";
        return loia::nullopt;
    }
    Wav wav;
    loia::Span<const loia::u8> data;
    for (loia::usize offset = 12; offset + 8 <= bytes.size();) {
        const loia::String type = text_of(bytes.subspan(offset, 4));
        const loia::u32 size = little32(bytes.data() + offset + 4);
        if (offset + 8 + size > bytes.size()) {
            error = "a truncated WAV chunk";
            return loia::nullopt;
        }
        if (type == "fmt ") {
            wav.format = little16(bytes.data() + offset + 8);
            wav.channels = little16(bytes.data() + offset + 10);
            wav.sample_rate = little32(bytes.data() + offset + 12);
            wav.bits = little16(bytes.data() + offset + 22);
        } else if (type == "data") {
            data = bytes.subspan(offset + 8, size);
        }
        offset += 8 + size + (size & 1);
    }
    if (wav.channels == 0 || wav.sample_rate == 0 || data.empty()) {
        error = "a WAV without fmt or data";
        return loia::nullopt;
    }
    if (wav.format != 3 || wav.bits != 32) {
        // Only the float32 form is decoded; the others are checked by header.
        return wav;
    }
    wav.samples.resize(data.size() / 4);
    std::memcpy(wav.samples.data(), data.data(), wav.samples.size() * 4);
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
    if (!document) return loia::nullopt;
    return loia::move(*document);
}

loia::String temp_file(loia::StrView name) {
    static int counter = 0;
    return engrave::fs::join(engrave::fs::temp_directory_path().value(), loia::format("engrave-audio-test-{}-{}", ++counter, name));
}

const loia::String &audio_score() {
    static const loia::String name = "ghost_note.mscx";
    return name;
}

} // namespace music::test::detail

namespace {

namespace detail = music::test::detail;
using music::test::g_soundfonts;

TEST(Audio, UnrenderedEditsMidiAudioAndSemanticReadsMatchEagerOutput) {
    using mu::engraving::rendering::score::ScoreRenderer;
    static std::size_t item_layouts = 0;

    struct Spy {
        Spy() {
            item_layouts = 0;
            ScoreRenderer::layout_hook = [](const auto *) { ++item_layouts; };
        }

        ~Spy() { ScoreRenderer::layout_hook = nullptr; }
    };

    for (const auto &name : {"ghost_note.mscx", "hairpins_and_repeats.mscx", "tab_grace_prebend.mscx"}) {
        SCOPED_TRACE(name);
        auto eager = detail::open_score(name);
        ASSERT_TRUE(eager);
        auto deferred = detail::open_score(name);
        ASSERT_TRUE(deferred);
        ASSERT_TRUE((*eager)->page_count());
        for (auto *document : {eager->get(), deferred->get()}) {
            auto notes = document->query({.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
            ASSERT_TRUE(notes);
            ASSERT_FALSE(notes->elements.empty());
            ASSERT_TRUE(document->edit(
                engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetPitch{notes->elements.front().id, 67}})}));
        }
        ASSERT_TRUE((*eager)->page_count());
        const auto eager_outline = (*eager)->outline();
        ASSERT_TRUE(eager_outline);
        loia::Array<loia::Vec<loia::u8>, 2> midi;
        for (bool repeats : {false, true}) {
            auto output = (*eager)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = repeats});
            ASSERT_TRUE(output);
            midi[repeats] = loia::move(*output);
        }
        const auto eager_audio = detail::render_audio(**eager, {});
        ASSERT_FALSE(eager_audio.bytes.empty());
        auto &master = *engrave::DocumentAccess::master_score(**deferred);
        const auto revision = (*deferred)->revision();
        const bool repeat_view = master.expand_repeats();
        Spy spy;
        const auto outline = (*deferred)->outline();
        ASSERT_TRUE(outline);
        EXPECT_FALSE(outline->pages.has_value());
        EXPECT_EQ(outline->title, eager_outline->title);
        EXPECT_EQ(outline->composer, eager_outline->composer);
        EXPECT_EQ(outline->duration, eager_outline->duration);
        EXPECT_EQ(outline->measure_count, eager_outline->measure_count);
        ASSERT_TRUE((*deferred)->audio_tracks());
        auto notes = (*deferred)->query(
            {.types = loia::Vec<loia::String>::of(loia::String("Note")), .props = loia::Vec<loia::String>::of(loia::String("pitch"))});
        ASSERT_TRUE(notes);
        ASSERT_FALSE(notes->elements.empty());
        ASSERT_TRUE((*deferred)->get(notes->elements.front().id, loia::Vec<loia::String>::of(loia::String("pitch"))));
        for (bool repeats : {false, true}) {
            auto output = (*deferred)->export_score({.format = engrave::Format::MIDI, .midi_expand_repeats = repeats});
            ASSERT_TRUE(output);
            EXPECT_EQ(*output, midi[repeats]);
            EXPECT_EQ(master.expand_repeats(), repeat_view);
        }
        const auto audio = detail::render_audio(**deferred, {});
        EXPECT_EQ(audio.bytes, eager_audio.bytes);
        EXPECT_EQ(audio.result.frames, eager_audio.result.frames);
        EXPECT_EQ((*deferred)->revision(), revision);
        EXPECT_EQ(item_layouts, 0u);
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 0u);
        EXPECT_TRUE(master.layout_state.dirty);
        ASSERT_TRUE((*deferred)->page_count());
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, 1u);
    }
}

TEST(Audio, EditThenRenderInvalidatesPlayback) {
    auto document = detail::open_score("chordline_path.mscx");
    ASSERT_TRUE(document);
    engrave::RenderOptions render_options;
    render_options.format = engrave::RenderFormat::SVG;
    const auto before_render = (*document)->render(render_options);
    ASSERT_TRUE(before_render);
    const auto before_audio = detail::render_audio(**document, {});
    ASSERT_FALSE(before_audio.bytes.empty());
    const auto notes = (*document)->query(engrave::Query{.types = loia::Vec<loia::String>::of(loia::String("Note")), .limit = 1});
    ASSERT_TRUE(notes);
    ASSERT_FALSE(notes->elements.empty());
    const auto edited = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetPitch{notes->elements.front().id, 85, loia::nullopt}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    const auto after_render = (*document)->render(render_options);
    ASSERT_TRUE(after_render);
    EXPECT_NE(before_render->pages, after_render->pages);
    const auto after_audio = detail::render_audio(**document, {});
    ASSERT_FALSE(after_audio.bytes.empty());
    EXPECT_NE(before_audio.bytes, after_audio.bytes);
    const auto repeated = detail::render_audio(**document, {});
    EXPECT_EQ(after_audio.bytes, repeated.bytes);
}

TEST(Audio, EachEncoderWritesItsContainer) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document) << "the corpus has no " << detail::audio_score().c_str();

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
        ASSERT_GT(rendered.bytes.size(), 0u) << entry.name << " produced nothing";
        EXPECT_TRUE(entry.magic(rendered.bytes)) << entry.name << " does not start with its container";
        EXPECT_GT(rendered.result.frames, 0u) << entry.name;
        EXPECT_GT(rendered.result.bytes, 0u) << entry.name;
        EXPECT_NEAR(rendered.result.seconds, double(rendered.result.frames) / 44100.0, 0.01) << entry.name;
        if (entry.format == engrave::AudioFormat::WAV) {
            loia::String error;
            const auto wav = detail::decode_wav(rendered.bytes, error);
            ASSERT_TRUE(wav) << error.c_str();
            EXPECT_EQ(wav->channels, 2);
            EXPECT_EQ(wav->sample_rate, 44100u);
            EXPECT_EQ(wav->samples.size(), rendered.result.frames * 2);
            EXPECT_GT(wav->rms(), 1e-4) << "the render is silent";
        }
    }
}

TEST(Audio, TheSinkReceivesTheStreamInChunks) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions options;
    options.format = engrave::AudioFormat::WAV;
    const detail::Rendered rendered = detail::render_audio(**document, options);
    ASSERT_GT(rendered.bytes.size(), 0u);
    // A 4.8 s float32 stereo WAV is about 1.7 MiB, so the 1 MiB chunk size shows.
    EXPECT_GE(rendered.chunks.size(), 2u) << "the sink saw one chunk for " << rendered.bytes.size() << " bytes";
    loia::usize total = 0;
    for (const loia::usize chunk : rendered.chunks) total += chunk;
    EXPECT_EQ(total, rendered.bytes.size());
    EXPECT_EQ(rendered.result.bytes, rendered.bytes.size());
}

TEST(Audio, EncodedFileBudgetDoesNotPublishPartialAudio) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        SCOPED_TRACE(std::string_view(fmt_sv.data(), fmt_sv.size()));
        engrave::AudioOptions options;
        options.format = format;
        const auto original = detail::render_audio(**document, options);
        ASSERT_FALSE(original.bytes.empty());
        options.max_bytes = original.bytes.size() + 1;
        const auto bounded = detail::render_audio(**document, options);
        EXPECT_EQ(bounded.bytes, original.bytes);
        EXPECT_EQ(bounded.result.bytes, original.bytes.size());

        for (const loia::usize limit : {original.bytes.size() / 2, original.bytes.size() - 1}) {
            options.max_bytes = limit;
            loia::usize delivered = 0;
            const auto failed =
                (*document)->render_audio(options, [&delivered](loia::Span<const loia::u8> chunk) { delivered += chunk.size(); });
            ASSERT_FALSE(failed);
            EXPECT_EQ(failed.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
            EXPECT_EQ(delivered, 0u);
        }
        options.max_bytes.reset();
        EXPECT_EQ(detail::render_audio(**document, options).bytes, original.bytes);
    }
}

TEST(Audio, IntegerWavStopsAtTheByteLimit) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    for (const int depth : {16, 24}) {
        engrave::AudioOptions options;
        options.bit_depth = depth;
        options.max_bytes = 64;
        loia::usize delivered = 0;
        const auto failed =
            (*document)->render_audio(options, [&delivered](loia::Span<const loia::u8> bytes) { delivered += bytes.size(); });
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
        EXPECT_EQ(delivered, 0u);
        options.max_bytes.reset();
        const auto original = detail::render_audio(**document, options);
        ASSERT_FALSE(original.bytes.empty());
        options.max_bytes = original.bytes.size() + 1;
        EXPECT_EQ(detail::render_audio(**document, options).bytes, original.bytes);
    }
}

TEST(Audio, TotalWriteBudgetIncludesWavHeaderPatches) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions options;
    const auto original = detail::render_audio(**document, options);
    ASSERT_FALSE(original.bytes.empty());
    options.max_bytes = original.bytes.size();
    options.max_write_bytes = original.bytes.size();
    loia::usize delivered = 0;
    const auto failed = (*document)->render_audio(options, [&delivered](loia::Span<const loia::u8> bytes) { delivered += bytes.size(); });
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
    EXPECT_EQ(delivered, 0u);
    options.max_write_bytes = original.bytes.size() + 8;
    EXPECT_EQ(detail::render_audio(**document, options).bytes, original.bytes);
}

// D4: the engine keeps state between renders (tracks, synthesizer instances,
// reverb tails). render_audio drops it before every render, so the second
// render in this process must equal a render in a fresh process.
TEST(Audio, FailedSinkDoesNotPoisonNextRender) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions options;
    options.format = engrave::AudioFormat::WAV;
    const auto expected = detail::render_audio(**document, options);
    ASSERT_FALSE(expected.bytes.empty());
    EXPECT_THROW(loia::ignore = (*document)->render_audio(
                     options, [](loia::Span<const loia::u8>) { throw std::runtime_error("deliberate sink failure"); }),
                 std::runtime_error);
    const auto recovered = detail::render_audio(**document, options);
    EXPECT_EQ(expected.bytes, recovered.bytes);
}

TEST(Audio, OutputOpenFailureReturnsIoAndNextRenderSucceeds) {
    const auto cache = detail::temp_file("blocked-output-cache");
    auto arguments =
        loia::Vec<loia::String>::of("--assets=" + music::test::g_assets, "--audio=" + music::test::corpus_file(detail::audio_score()),
                                    loia::String("--format=wav"), "--out=" + cache, loia::String("--test-output-open-failure"));
    for (const auto &soundfont : g_soundfonts) arguments.push_back("--soundfont=" + soundfont);
    EXPECT_EQ(music::test::run_probe(arguments), 0);
    EXPECT_FALSE(engrave::fs::exists(cache));
}

TEST(Audio, SecondRenderEqualsAFreshProcess) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document) << "the corpus has no " << detail::audio_score().c_str();
    engrave::AudioOptions options;
    options.format = engrave::AudioFormat::WAV;

    const detail::Rendered first = detail::render_audio(**document, options);
    const detail::Rendered second = detail::render_audio(**document, options);
    ASSERT_FALSE(first.bytes.empty());
    ASSERT_EQ(second.bytes.size(), first.bytes.size());
    EXPECT_EQ(second.bytes, first.bytes) << "the second render in one process differs from the first";

    ASSERT_TRUE(engrave::fs::is_regular_file(music::test::probe_binary())) << "no probe at " << music::test::probe_binary().c_str();
    const auto out = detail::temp_file("fresh.wav");
    auto arguments = loia::Vec<loia::String>::of("--assets=" + music::test::g_assets);
    for (const auto &soundfont : g_soundfonts) arguments.push_back("--soundfont=" + soundfont);
    arguments.push_back("--audio=" + music::test::corpus_file(detail::audio_score()));
    arguments.push_back("--format=wav");
    arguments.push_back("--out=" + out);
    ASSERT_EQ(music::test::run_probe(arguments), 0) << "the probe failed";
    const loia::Vec<loia::u8> fresh = detail::read_file(out);
    loia::ignore = engrave::fs::remove(out);
    ASSERT_FALSE(fresh.empty());
    EXPECT_EQ(fresh, second.bytes) << "the second in-process render differs from a fresh-process render";
}

// Gate coverage without capture hooks: the process-wide Engine survives both orderings.
TEST(Audio, MixedScoreOrdersEqualFreshProcesses) {
    const loia::String root = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/playback_dod");
    const loia::Array<loia::String, 2> paths{engrave::fs::join(root, "mixed_score_a.mscx"),
                                             engrave::fs::join(root, "mixed_score_b.musicxml")};
    loia::Array<loia::Vec<loia::u8>, 2> fresh;
    for (loia::usize i = 0; i < paths.size(); ++i) {
        const auto out = detail::temp_file("mixed-fresh.wav");
        auto args = loia::Vec<loia::String>::of("--assets=" + music::test::g_assets, "--audio=" + paths[i], loia::String("--format=wav"),
                                                "--out=" + out);
        for (const auto &font : g_soundfonts) args.push_back("--soundfont=" + font);
        ASSERT_EQ(music::test::run_probe(args), 0);
        fresh[i] = detail::read_file(out);
        loia::ignore = engrave::fs::remove(out);
        ASSERT_FALSE(fresh[i].empty());
    }
    ASSERT_NE(fresh[0], fresh[1]);
    for (const auto &order : {loia::Array<int, 3>{0, 1, 0}, loia::Array<int, 3>{1, 0, 1}}) {
        for (const int i : order) {
            SCOPED_TRACE(paths[i].c_str());
            auto opened = music::test::g_engine->open(paths[i]);
            ASSERT_TRUE(opened) << opened.error().message.c_str();
            const auto actual = detail::render_audio(**opened, {});
            ASSERT_FALSE(actual.bytes.empty());
            EXPECT_EQ(actual.bytes, fresh[i]);
        }
    }
}

TEST(Audio, TheSoundFontListSelectsTheDefaultAndPerTrack) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    ASSERT_GE(g_soundfonts.size(), 1u);
    const auto track_list = (*document)->audio_tracks();
    ASSERT_TRUE(track_list) << track_list.error().message.c_str();
    ASSERT_FALSE(track_list->tracks.empty());
    const loia::i32 track = track_list->tracks.front().track;

    engrave::AudioOptions options;
    options.format = engrave::AudioFormat::WAV;
    const detail::Rendered defaults = detail::render_audio(**document, options);
    ASSERT_FALSE(defaults.bytes.empty());

    if (g_soundfonts.size() < 2) {
        GTEST_SKIP() << "pass --soundfont= twice to compare two SoundFonts";
    }
    engrave::AudioOptions per_track = options;
    engrave::AudioTrackOptions choice;
    choice.track = track;
    choice.soundfont = 1;
    per_track.tracks.push_back(choice);
    const detail::Rendered alternate = detail::render_audio(**document, per_track);
    ASSERT_FALSE(alternate.bytes.empty());
    EXPECT_NE(alternate.bytes, defaults.bytes) << "the per-track SoundFont did not reach the render";

    engrave::AudioTrackOptions by_name = choice;
    by_name.soundfont = loia::String(engrave::fs::stem(music::test::g_engine->capabilities().soundfonts[1]));
    per_track.tracks.front() = by_name;
    const detail::Rendered named = detail::render_audio(**document, per_track);
    ASSERT_FALSE(named.bytes.empty());
    EXPECT_EQ(named.bytes, alternate.bytes) << "selecting the SoundFont by name differs from its index";

    choice.soundfont = loia::String("no such font");
    per_track.tracks.front() = choice;
    const auto missing = (*document)->render_audio(per_track, [](loia::Span<const loia::u8>) {});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, engrave::ErrorCode::NOT_FOUND);

    choice.soundfont = 7;
    per_track.tracks.front() = choice;
    const auto out_of_range = (*document)->render_audio(per_track, [](loia::Span<const loia::u8>) {});
    ASSERT_FALSE(out_of_range);
    EXPECT_EQ(out_of_range.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
}

TEST(Audio, TheReverbSwitchChangesTheMix) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions wet;
    wet.format = engrave::AudioFormat::WAV;
    engrave::AudioOptions dry = wet;
    dry.reverb = false;
    const detail::Rendered reverb = detail::render_audio(**document, wet);
    const detail::Rendered direct = detail::render_audio(**document, dry);
    ASSERT_FALSE(reverb.bytes.empty());
    ASSERT_EQ(direct.bytes.size(), reverb.bytes.size());
    EXPECT_NE(direct.bytes, reverb.bytes) << "the reverb switch did not change the render";
    loia::String error;
    const auto wav = detail::decode_wav(direct.bytes, error);
    ASSERT_TRUE(wav) << error.c_str();
    EXPECT_GT(wav->rms(), 1e-4) << "the dry render is silent";
}

TEST(Audio, EncoderSettingsReachTheEncoder) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions options;
    options.format = engrave::AudioFormat::WAV;
    const detail::Rendered float32 = detail::render_audio(**document, options);

    options.bit_depth = 16;
    const detail::Rendered int16 = detail::render_audio(**document, options);
    ASSERT_FALSE(int16.bytes.empty());
    loia::String error;
    const auto wav = detail::decode_wav(int16.bytes, error);
    ASSERT_TRUE(wav) << error.c_str();
    EXPECT_EQ(wav->bits, 16);
    EXPECT_EQ(wav->format, 1) << "16-bit WAV is not integer PCM";
    EXPECT_LT(int16.bytes.size(), float32.bytes.size());

    engrave::AudioOptions lossy;
    lossy.format = engrave::AudioFormat::MP3;
    lossy.bitrate_kbps = 64;
    const detail::Rendered small = detail::render_audio(**document, lossy);
    lossy.bitrate_kbps = 320;
    const detail::Rendered large = detail::render_audio(**document, lossy);
    ASSERT_FALSE(small.bytes.empty());
    ASSERT_FALSE(large.bytes.empty());
    EXPECT_LT(small.bytes.size(), large.bytes.size()) << "a higher bitrate did not make a larger MP3";
}

TEST(Audio, UnrecognizedFormatWritesNoBytes) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions options;
    options.format = static_cast<engrave::AudioFormat>(4);
    loia::usize bytes_written = 0;
    const auto result = (*document)->render_audio(options, [&](loia::Span<const loia::u8> bytes) { bytes_written += bytes.size(); });
    EXPECT_EQ(bytes_written, 0u);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, engrave::ErrorCode::INVALID_ARGUMENT);
}

TEST(Audio, OptionsAreValidated) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const auto sink = [](loia::Span<const loia::u8>) {};
    const auto code_of = [&document, &sink](engrave::AudioOptions options) -> loia::Optional<engrave::ErrorCode> {
        const auto result = (*document)->render_audio(options, sink);
        return result ? loia::nullopt : loia::Optional<engrave::ErrorCode>(result.error().code);
    };

    engrave::AudioOptions options;
    options.sample_rate = 48000;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::UNSUPPORTED) << "a sample rate other than the engine's";
    options.sample_rate = 44100;
    EXPECT_EQ(code_of(options), loia::nullopt) << "the engine's own sample rate";

    options = {};
    engrave::AudioTrackOptions track;
    track.preset = "Grand Piano";
    options.tracks.push_back(track);
    EXPECT_EQ(code_of(options), engrave::ErrorCode::UNSUPPORTED) << "a preset";

    options = {};
    options.tracks.push_back(engrave::AudioTrackOptions{.track = 99});
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a track that does not exist";
    options = {};
    options.tracks.push_back(engrave::AudioTrackOptions{.track = 0});
    options.tracks.push_back(engrave::AudioTrackOptions{.track = 0});
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a track named twice";

    options = {};
    options.bit_depth = 16;
    options.format = engrave::AudioFormat::FLAC;
    EXPECT_EQ(code_of(options), loia::nullopt) << "FLAC takes 16 bits";
    options.bit_depth = 32;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "FLAC takes no float samples";
    options = {};
    options.bit_depth = 16;
    options.format = engrave::AudioFormat::MP3;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a bit depth for a lossy format";
    options = {};
    options.bitrate_kbps = 192;
    options.format = engrave::AudioFormat::WAV;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a bitrate for a lossless format";
    options = {};
    options.bitrate_kbps = 1000;
    options.format = engrave::AudioFormat::MP3;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a bitrate above the range";

    options = {};
    options.reverb_send = 1.5;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a reverb send above 1";
    options = {};
    options.master_volume_db = 25.0;
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a master volume above 24 dB";
    options = {};
    options.tracks.push_back(engrave::AudioTrackOptions{.track = 0, .balance = 2.0});
    EXPECT_EQ(code_of(options), engrave::ErrorCode::INVALID_ARGUMENT) << "a balance outside [-1, 1]";
}

TEST(Audio, AudioTracksReportTheDefaultsAndTheExcerpt) {
    auto document = detail::open_score("custom_part_name.mscx");
    ASSERT_TRUE(document) << "the corpus has no custom_part_name.mscx";
    const auto tracks = (*document)->audio_tracks();
    ASSERT_TRUE(tracks) << tracks.error().message.c_str();
    ASSERT_FALSE(tracks->tracks.empty());
    for (loia::usize index = 0; index < tracks->tracks.size(); ++index) {
        EXPECT_EQ(tracks->tracks[index].track, static_cast<loia::i32>(index));
        EXPECT_FALSE(tracks->tracks[index].part_id.empty());
        EXPECT_GE(tracks->tracks[index].mix.volume_db, -120.0);
        EXPECT_LE(tracks->tracks[index].mix.volume_db, 24.0);
    }

    // fixtures/audio/mix_parts.mscz's audiosettings.json mutes its Violin, and
    // its Violin excerpt's own file plays it; the default mix must say both
    // (fixtures/audio is part of the corpus).
    auto mixed = detail::open_score("mix_parts.mscz");
    if (!mixed) {
        std::fprintf(stderr, "note: fixtures/audio/mix_parts.mscz is not in the corpus; "
                             "the default mix and the excerpt mix were not checked\n");
        return;
    }
    const auto mix = (*mixed)->audio_tracks();
    ASSERT_TRUE(mix) << mix.error().message.c_str();
    const auto violin = std::find_if(mix->tracks.begin(), mix->tracks.end(),
                                     [](const engrave::AudioTrackInfo &track) { return track.instrument_id == "violin"; });
    ASSERT_NE(violin, mix->tracks.end()) << "mix_parts.mscz has no violin track";
    EXPECT_TRUE(violin->mix.mute) << "mix_parts.mscz's muted Violin is not in the default mix";

    const auto outline = (*mixed)->outline();
    ASSERT_TRUE(outline);
    ASSERT_GE(outline->excerpts.size(), 2u);
    const auto excerpt_tracks = (*mixed)->audio_tracks(engrave::ScoreSel{outline->excerpts.front().id});
    ASSERT_TRUE(excerpt_tracks) << excerpt_tracks.error().message.c_str();
    EXPECT_LT(excerpt_tracks->tracks.size(), mix->tracks.size()) << "an excerpt lists every part of the master";
    ASSERT_FALSE(excerpt_tracks->tracks.empty());
    EXPECT_FALSE(excerpt_tracks->tracks.front().mix.mute) << "the Violin excerpt kept the master's mute instead of its own audiosettings";
}

// EngineOptions::audio_sample_rate is the engine's fixed rate: the probe in a
// fresh process renders at 48000 Hz and the stream says so, with the same
// duration as the 44100 Hz render here.
TEST(Audio, TheEngineSampleRateReachesTheEncoder) {
    const auto out = detail::temp_file("48k.wav");
    auto arguments = loia::Vec<loia::String>::of("--assets=" + music::test::g_assets);
    for (const auto &soundfont : g_soundfonts) arguments.push_back("--soundfont=" + soundfont);
    arguments.push_back("--audio=" + music::test::corpus_file(detail::audio_score()));
    arguments.push_back("--format=wav");
    arguments.push_back("--sample-rate=48000");
    arguments.push_back("--out=" + out);
    ASSERT_EQ(music::test::run_probe(arguments), 0) << "the 48 kHz probe failed";
    const auto bytes = detail::read_file(out);
    loia::ignore = engrave::fs::remove(out);
    loia::String error;
    const auto wav = detail::decode_wav(bytes, error);
    ASSERT_TRUE(wav) << error.c_str();
    EXPECT_EQ(wav->sample_rate, 48000u);

    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    engrave::AudioOptions options;
    const detail::Rendered base = detail::render_audio(**document, options);
    ASSERT_GT(base.result.frames, 0u);
    EXPECT_NEAR(double(wav->samples.size() / 2) / 48000.0, double(base.result.frames) / 44100.0, 0.002)
        << "the 48 kHz render has a different duration";
}

// An excerpt renders as the master with the parts the excerpt does not have
// muted (masternotation.cpp:748-770): the same length, the excerpt's parts only.
TEST(Audio, AnExcerptRendersAsTheMasterWithItsOwnParts) {
    auto document = detail::open_score("mix_parts.mscz");
    if (!document) GTEST_SKIP() << "fixtures/audio/mix_parts.mscz is not in the corpus";
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_GE(outline->excerpts.size(), 2u);

    engrave::AudioOptions master;
    master.format = engrave::AudioFormat::WAV;
    engrave::AudioOptions excerpt = master;
    excerpt.score = engrave::ScoreSel{outline->excerpts.front().id};

    const detail::Rendered full = detail::render_audio(**document, master);
    const detail::Rendered part = detail::render_audio(**document, excerpt);
    ASSERT_FALSE(full.bytes.empty());
    ASSERT_FALSE(part.bytes.empty());
    EXPECT_EQ(part.result.frames, full.result.frames) << "the excerpt has a different length";
    EXPECT_NE(part.bytes, full.bytes) << "the excerpt rendered as the full score";
}

TEST(Audio, AnEngineWithoutSoundFontsCannotRender) {
    const auto out = detail::temp_file("nosf.wav");
    auto arguments =
        loia::Vec<loia::String>::of("--assets=" + music::test::g_assets, "--audio=" + music::test::corpus_file(detail::audio_score()),
                                    loia::String("--format=wav"), "--out=" + out);
    EXPECT_EQ(music::test::run_probe(arguments), 2) << "a SoundFont-less Engine rendered audio";
    loia::ignore = engrave::fs::remove(out);
}

} // namespace

TEST(RuntimeAssets, SoundFontReplacementChangesTheNextRenderAndIsAtomic) {
    using namespace music::test;
    if (g_soundfonts.size() < 2) GTEST_SKIP() << "pass two different SoundFonts";
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const auto revision = (*document)->revision();
    const auto mix_before = (*document)->audio_tracks();
    ASSERT_TRUE(mix_before);

    // This also exercises setting a font before the first audio render has
    // created the live audio services.
    ASSERT_TRUE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    const auto first = detail::render_audio(**document, {});
    ASSERT_FALSE(first.bytes.empty());
    const auto copy = detail::temp_file("replacement.sf2");
    ASSERT_TRUE(engrave::fs::copy_file(g_soundfonts[1], copy, true));
    ASSERT_TRUE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(copy)));
    const auto selection = g_engine->capabilities().soundfonts;
    ASSERT_EQ(selection.size(), 1u);
    g_retained_for_cleanup = selection;
    EXPECT_NE(selection[0], copy);
    loia::ignore = engrave::fs::remove(copy);
    const auto second = detail::render_audio(**document, {});
    ASSERT_FALSE(second.bytes.empty());
    EXPECT_NE(first.bytes, second.bytes);
    engrave::AudioOptions by_path;
    engrave::AudioTrackOptions track;
    track.track = 0;
    track.soundfont = selection[0];
    by_path.tracks.push_back(track);
    EXPECT_EQ(detail::render_audio(**document, by_path).bytes, second.bytes);

    auto missing = g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0], copy));
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, engrave::ErrorCode::NOT_FOUND);
    const auto bad = detail::temp_file("malformed.sf2");
    ASSERT_TRUE(engrave::fs::write_file_string(bad, loia::StrView("RIFF\x04\0\0\0sfbk", 12)));
    auto invalid = g_engine->set_soundfonts(loia::Vec<loia::String>::of(bad));
    loia::ignore = engrave::fs::remove(bad);
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, engrave::ErrorCode::INVALID_INPUT);
    EXPECT_EQ(g_engine->capabilities().soundfonts, selection);
    EXPECT_EQ(detail::render_audio(**document, {}).bytes, second.bytes);
    ASSERT_TRUE(g_engine->set_soundfonts({}));
    auto disabled = (*document)->render_audio({}, [](loia::Span<const loia::u8>) {});
    ASSERT_FALSE(disabled);
    EXPECT_EQ(disabled.error().code, engrave::ErrorCode::UNSUPPORTED);
    ASSERT_TRUE(g_engine->set_soundfonts(g_soundfonts));
    EXPECT_EQ((*document)->revision(), revision);
    const auto mix_after = (*document)->audio_tracks();
    ASSERT_TRUE(mix_after);
    ASSERT_EQ(mix_after->tracks.size(), mix_before->tracks.size());
    EXPECT_EQ(mix_after->master.volume_db, mix_before->master.volume_db);
    EXPECT_EQ(mix_after->master.balance, mix_before->master.balance);
    for (loia::usize i = 0; i < mix_after->tracks.size(); ++i) {
        EXPECT_EQ(mix_after->tracks[i].mix.volume_db, mix_before->tracks[i].mix.volume_db);
        EXPECT_EQ(mix_after->tracks[i].mix.balance, mix_before->tracks[i].mix.balance);
        EXPECT_EQ(mix_after->tracks[i].mix.mute, mix_before->tracks[i].mix.mute);
        EXPECT_EQ(mix_after->tracks[i].mix.solo, mix_before->tracks[i].mix.solo);
    }
}

TEST(Audio, SoundFontABAIsByteIdentical) {
    if (g_soundfonts.size() < 2) GTEST_SKIP() << "requires two distinct SoundFonts";
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);

    struct Restore {
        ~Restore() { loia::ignore = music::test::g_engine->set_soundfonts(g_soundfonts); }
    } restore;

    ASSERT_TRUE(music::test::g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    const auto a = detail::render_audio(**document, {});
    ASSERT_FALSE(a.bytes.empty());
    ASSERT_TRUE(music::test::g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[1])));
    const auto b = detail::render_audio(**document, {});
    ASSERT_FALSE(b.bytes.empty());
    ASSERT_TRUE(music::test::g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    const auto again = detail::render_audio(**document, {});
    EXPECT_EQ(a.bytes, again.bytes);
    EXPECT_NE(a.bytes, b.bytes);
}
