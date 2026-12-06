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
#include <string>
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
#include "engrave/src/audio/score_audio.h"
#include "engraving/dom/masterscore.h"
#include "engraving/rendering/score/scorerenderer.h"
#include "global/io/buffer.h"
#include "global/serialization/zipwriter.h"
#include "output_fixture.h"
#include <engrave/engrave.h>

namespace music::test::detail {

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
        std::memcpy(wav.samples.data(), data.data(), wav.samples.size() * 4);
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
    muse::io::Buffer buf(&zip_bytes);
    EXPECT_TRUE(buf.open(muse::io::IODevice::WRITE_ONLY));
    muse::ZipWriter writer(&buf);
    writer.add_file("audiosettings.json", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(json.data()), json.size()));
    writer.close();
    return loia::String(reinterpret_cast<const char *>(zip_bytes.data()), zip_bytes.size());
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
            const auto wav = detail::decode_wav(rendered.bytes);
            ASSERT_TRUE(wav);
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
    const detail::Rendered rendered = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    ASSERT_GT(rendered.bytes.size(), 0u);
    EXPECT_GE(rendered.chunks.size(), 2u);
    loia::usize total = 0;
    for (const loia::usize chunk : rendered.chunks) total += chunk;
    EXPECT_EQ(total, rendered.bytes.size());
    EXPECT_EQ(rendered.result.bytes, rendered.bytes.size());
}

TEST(Audio, ByteBudgetsRejectWithoutPublishingAndIncludeHeaderPatches) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const auto expect_limit = [&](const engrave::AudioOptions &options) {
        loia::usize delivered = 0;
        const auto failed =
            (*document)->render_audio(options, [&delivered](loia::Span<const loia::u8> chunk) { delivered += chunk.size(); });
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, engrave::ErrorCode::RESOURCE_LIMIT);
        EXPECT_EQ(delivered, 0u);
    };

    for (const auto format :
         {engrave::AudioFormat::WAV, engrave::AudioFormat::FLAC, engrave::AudioFormat::OPUS, engrave::AudioFormat::MP3}) {
        const auto fmt_sv = engrave::to_string(format);
        SCOPED_TRACE(std::string_view(fmt_sv.data(), fmt_sv.size()));
        engrave::AudioOptions options{.format = format};
        const auto original = detail::render_audio(**document, options);
        ASSERT_FALSE(original.bytes.empty());
        options.max_bytes = original.bytes.size() + 1;
        EXPECT_EQ(detail::render_audio(**document, options).bytes, original.bytes);
        for (const loia::usize limit : {original.bytes.size() / 2, original.bytes.size() - 1}) {
            options.max_bytes = limit;
            expect_limit(options);
        }
        options.max_bytes.reset();
        EXPECT_EQ(detail::render_audio(**document, options).bytes, original.bytes);
    }

    // Integer WAV (16/24-bit) stops at the byte limit without publishing partial audio.
    for (const int depth : {16, 24}) {
        engrave::AudioOptions options{.bit_depth = depth};
        const auto original = detail::render_audio(**document, options);
        ASSERT_FALSE(original.bytes.empty());
        options.max_bytes = 64;
        expect_limit(options);
        options.max_bytes = original.bytes.size() + 1;
        EXPECT_EQ(detail::render_audio(**document, options).bytes, original.bytes);
    }

    // max_write_bytes accounts for the 8-byte WAV header patch in end().
    engrave::AudioOptions wav_opts;
    const auto wav = detail::render_audio(**document, wav_opts);
    ASSERT_FALSE(wav.bytes.empty());
    wav_opts.max_bytes = wav.bytes.size();
    wav_opts.max_write_bytes = wav.bytes.size();
    expect_limit(wav_opts);
    wav_opts.max_write_bytes = wav.bytes.size() + 8;
    EXPECT_EQ(detail::render_audio(**document, wav_opts).bytes, wav.bytes);
}

// D4: render_audio drops per-render state between renders, so a failed sink
// does not poison the next render and a second render equals a fresh process.
TEST(Audio, FailedSinkDoesNotPoisonNextRender) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const engrave::AudioOptions options{.format = engrave::AudioFormat::WAV};
    const auto expected = detail::render_audio(**document, options);
    ASSERT_FALSE(expected.bytes.empty());
    EXPECT_THROW(loia::ignore = (*document)->render_audio(
                     options, [](loia::Span<const loia::u8>) { throw std::runtime_error("deliberate sink failure"); }),
                 std::runtime_error);
    EXPECT_EQ(expected.bytes, detail::render_audio(**document, options).bytes);
}

TEST(Audio, OutputOpenFailureReturnsIoAndNextRenderSucceeds) {
    const auto cache = detail::temp_file("blocked-output-cache");
    EXPECT_EQ(detail::run_audio_probe(music::test::corpus_file(detail::audio_score()), cache,
                                      loia::Vec<loia::String>::of(loia::String("--test-output-open-failure"))),
              0);
    EXPECT_FALSE(engrave::fs::exists(cache));
}

TEST(Audio, SecondRenderEqualsAFreshProcess) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const engrave::AudioOptions options{.format = engrave::AudioFormat::WAV};
    const detail::Rendered first = detail::render_audio(**document, options);
    const detail::Rendered second = detail::render_audio(**document, options);
    ASSERT_FALSE(first.bytes.empty());
    EXPECT_EQ(second.bytes, first.bytes);

    ASSERT_TRUE(engrave::fs::is_regular_file(music::test::probe_binary()));
    const auto out = detail::temp_file("fresh.wav");
    ASSERT_EQ(detail::run_audio_probe(music::test::corpus_file(detail::audio_score()), out), 0);
    const loia::Vec<loia::u8> fresh = detail::read_file(out);
    loia::ignore = engrave::fs::remove(out);
    ASSERT_FALSE(fresh.empty());
    EXPECT_EQ(fresh, second.bytes);
}

// Gate coverage without capture hooks: the process-wide Engine survives both orderings.
TEST(Audio, MixedScoreOrdersEqualFreshProcesses) {
    const loia::String root = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/playback_dod");
    const loia::Array<loia::String, 2> paths{engrave::fs::join(root, "mixed_score_a.mscx"),
                                             engrave::fs::join(root, "mixed_score_b.musicxml")};
    loia::Array<loia::Vec<loia::u8>, 2> fresh;
    for (loia::usize i = 0; i < paths.size(); ++i) {
        const auto out = detail::temp_file("mixed-fresh.wav");
        ASSERT_EQ(detail::run_audio_probe(paths[i], out), 0);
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
            EXPECT_EQ(detail::render_audio(**opened, {}).bytes, fresh[i]);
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

    const engrave::AudioOptions options{.format = engrave::AudioFormat::WAV};
    const detail::Rendered defaults = detail::render_audio(**document, options);
    ASSERT_FALSE(defaults.bytes.empty());
    if (g_soundfonts.size() < 2) GTEST_SKIP() << "pass --soundfont= twice to compare two SoundFonts";

    engrave::AudioOptions per_track = options;
    engrave::AudioTrackOptions choice;
    choice.track = track_list->tracks.front().track;
    choice.soundfont = 1;
    per_track.tracks.push_back(choice);
    const detail::Rendered alternate = detail::render_audio(**document, per_track);
    ASSERT_FALSE(alternate.bytes.empty());
    EXPECT_NE(alternate.bytes, defaults.bytes);

    choice.soundfont = loia::String(engrave::fs::stem(music::test::g_engine->capabilities().soundfonts[1]));
    per_track.tracks.front() = choice;
    EXPECT_EQ(detail::render_audio(**document, per_track).bytes, alternate.bytes);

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
    const detail::Rendered reverb = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    const detail::Rendered direct = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV, .reverb = false});
    ASSERT_FALSE(reverb.bytes.empty());
    ASSERT_EQ(direct.bytes.size(), reverb.bytes.size());
    EXPECT_NE(direct.bytes, reverb.bytes);
    const auto wav = detail::decode_wav(direct.bytes);
    ASSERT_TRUE(wav);
    EXPECT_GT(wav->rms(), 1e-4);
}

TEST(Audio, EncoderSettingsReachTheEncoder) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const detail::Rendered float32 = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    const detail::Rendered int16 = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV, .bit_depth = 16});
    const auto wav = detail::decode_wav(int16.bytes);
    ASSERT_TRUE(wav);
    EXPECT_EQ(wav->bits, 16);
    EXPECT_EQ(wav->format, 1);
    EXPECT_LT(int16.bytes.size(), float32.bytes.size());

    const detail::Rendered small = detail::render_audio(**document, {.format = engrave::AudioFormat::MP3, .bitrate_kbps = 64});
    const detail::Rendered large = detail::render_audio(**document, {.format = engrave::AudioFormat::MP3, .bitrate_kbps = 320});
    ASSERT_FALSE(small.bytes.empty());
    EXPECT_LT(small.bytes.size(), large.bytes.size());
}

TEST(Audio, OptionsAreValidated) {
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const auto code_of = [&document](const engrave::AudioOptions &options,
                                     loia::usize *written = nullptr) -> loia::Optional<engrave::ErrorCode> {
        const auto result = (*document)->render_audio(options, [written](loia::Span<const loia::u8> b) {
            if (written) *written += b.size();
        });
        return result ? loia::nullopt : loia::Optional<engrave::ErrorCode>(result.error().code);
    };

    loia::usize written = 0;
    EXPECT_EQ(code_of({.format = static_cast<engrave::AudioFormat>(4)}, &written), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(written, 0u);
    EXPECT_EQ(code_of({.sample_rate = 48000}), engrave::ErrorCode::UNSUPPORTED);
    EXPECT_EQ(code_of({.sample_rate = 44100}), loia::nullopt);
    EXPECT_EQ(code_of({.tracks = loia::Vec<engrave::AudioTrackOptions>::of(engrave::AudioTrackOptions{.preset = "Grand Piano"})}),
              engrave::ErrorCode::UNSUPPORTED);
    EXPECT_EQ(code_of({.tracks = loia::Vec<engrave::AudioTrackOptions>::of(engrave::AudioTrackOptions{.track = 99})}),
              engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.tracks = loia::Vec<engrave::AudioTrackOptions>::of(engrave::AudioTrackOptions{.track = 0},
                                                                           engrave::AudioTrackOptions{.track = 0})}),
              engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.format = engrave::AudioFormat::FLAC, .bit_depth = 16}), loia::nullopt);
    EXPECT_EQ(code_of({.format = engrave::AudioFormat::FLAC, .bit_depth = 32}), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.format = engrave::AudioFormat::MP3, .bit_depth = 16}), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.format = engrave::AudioFormat::WAV, .bitrate_kbps = 192}), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.format = engrave::AudioFormat::MP3, .bitrate_kbps = 1000}), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.reverb_send = 1.5}), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.master_volume_db = 25.0}), engrave::ErrorCode::INVALID_ARGUMENT);
    EXPECT_EQ(code_of({.tracks = loia::Vec<engrave::AudioTrackOptions>::of(engrave::AudioTrackOptions{.track = 0, .balance = 2.0})}),
              engrave::ErrorCode::INVALID_ARGUMENT);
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

TEST(Audio, ScoreAudioMixDefaultsDosGuardsForceMuteAndInstrumentChange) {
    // 1. Empty / non-zip and malformed audiosettings.json partial recovery.
    EXPECT_TRUE(music::score_audio_mix_defaults("").is_neutral());
    EXPECT_TRUE(music::score_audio_mix_defaults("not a zip archive").is_neutral());
    constexpr loia::StrView partial = R"({
        "master":{"volumeDb":"-6","balance":0.25},
        "tracks":[
            {"partId":1,"instrumentId":"piano"},
            {"partId":"1","instrumentId":"piano","out":{"volumeDb":-6.125,"balance":2},
             "soloMuteState":{"solo":1,"mute":true}},
            {"partId":"1","instrumentId":"piano","out":{"volumeDb":12}}
        ]
    })";
    const auto mix = music::score_audio_mix_defaults(detail::make_audiosettings_zip(partial));
    EXPECT_EQ(mix.master.volume_db, 0.0);
    EXPECT_EQ(mix.master.balance, 0.25);
    ASSERT_EQ(mix.tracks.size(), 1u);
    const auto &output = mix.tracks.at({"1", "piano"});
    EXPECT_EQ(output.volume_db, -6.125);
    EXPECT_EQ(output.balance, 0.0);
    EXPECT_TRUE(output.muted);
    EXPECT_FALSE(output.solo);

    // 2. Hostile 100-deep JSON and >1 MiB uncompressed entry DoS guards.
    const std::string nested = std::string(100, '[') + std::string(100, ']');
    EXPECT_TRUE(music::score_audio_mix_defaults(detail::make_audiosettings_zip({nested.data(), nested.size()})).is_neutral());
    const std::string huge(1024 * 1024 + 16, ' ');
    EXPECT_TRUE(music::score_audio_mix_defaults(detail::make_audiosettings_zip({huge.data(), huge.size()})).is_neutral());

    // 3. derive_force_mute silences non-solo tracks and marks mix non-neutral.
    music::AudioMix forced;
    forced.tracks.push_back({0, music::AudioOutputParams{.solo = true}});
    forced.tracks.push_back({1, music::AudioOutputParams{}});
    music::derive_force_mute(forced);
    EXPECT_FALSE(forced.tracks[0].output.force_mute);
    EXPECT_TRUE(forced.tracks[1].output.force_mute);
    EXPECT_FALSE(music::is_neutral_mix(forced));

    // 4. Instrument changes expose one track per instrument sharing the part identity.
    const auto changed_path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "src/engraving/tests/instrumentchange_data/change-ref.mscx");
    auto changed = music::test::g_engine->open(changed_path);
    ASSERT_TRUE(changed) << changed.error().message.c_str();
    const auto tracks = music::score_audio_track_info(engrave::DocumentAccess::master_score(**changed));
    ASSERT_EQ(tracks.size(), 3u);
    EXPECT_EQ(tracks[0].part_id, tracks[1].part_id);
    EXPECT_NE(tracks[0].instrument_id, tracks[1].instrument_id);
}

// EngineOptions::audio_sample_rate is the engine's fixed rate: the probe in a
// fresh process renders at 48000 Hz with the same duration as the 44100 Hz render.
TEST(Audio, TheEngineSampleRateReachesTheEncoder) {
    const auto out = detail::temp_file("48k.wav");
    ASSERT_EQ(detail::run_audio_probe(music::test::corpus_file(detail::audio_score()), out,
                                      loia::Vec<loia::String>::of(loia::String("--sample-rate=48000"))),
              0);
    const auto bytes = detail::read_file(out);
    loia::ignore = engrave::fs::remove(out);
    const auto wav = detail::decode_wav(bytes);
    ASSERT_TRUE(wav);
    EXPECT_EQ(wav->sample_rate, 48000u);

    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const detail::Rendered base = detail::render_audio(**document, {});
    ASSERT_GT(base.result.frames, 0u);
    EXPECT_NEAR(double(wav->samples.size() / 2) / 48000.0, double(base.result.frames) / 44100.0, 0.002);
}

// An excerpt renders as the master with the parts the excerpt does not have
// muted (masternotation.cpp:748-770): the same length, the excerpt's parts only.
TEST(Audio, AnExcerptRendersAsTheMasterWithItsOwnParts) {
    auto document = detail::open_score("mix_parts.mscz");
    if (!document) GTEST_SKIP() << "fixtures/audio/mix_parts.mscz is not in the corpus";
    const auto outline = (*document)->outline();
    ASSERT_TRUE(outline);
    ASSERT_GE(outline->excerpts.size(), 2u);

    const detail::Rendered full = detail::render_audio(**document, {.format = engrave::AudioFormat::WAV});
    const detail::Rendered part =
        detail::render_audio(**document, {.score = engrave::ScoreSel{outline->excerpts.front().id}, .format = engrave::AudioFormat::WAV});
    ASSERT_FALSE(full.bytes.empty());
    ASSERT_FALSE(part.bytes.empty());
    EXPECT_EQ(part.result.frames, full.result.frames);
    EXPECT_NE(part.bytes, full.bytes);
}

TEST(Audio, AnEngineWithoutSoundFontsCannotRender) {
    const auto out = detail::temp_file("nosf.wav");
    EXPECT_EQ(detail::run_audio_probe(music::test::corpus_file(detail::audio_score()), out, {}, false), 2);
    loia::ignore = engrave::fs::remove(out);
}

} // namespace

TEST(RuntimeAssets, SoundFontReplacementChangesTheNextRenderIsAtomicAndABAIdentical) {
    using namespace music::test;
    if (g_soundfonts.size() < 2) GTEST_SKIP() << "pass two different SoundFonts";
    auto document = detail::open_score(detail::audio_score());
    ASSERT_TRUE(document);
    const auto revision = (*document)->revision();
    const auto mix_before = (*document)->audio_tracks();
    ASSERT_TRUE(mix_before);

    struct Restore {
        ~Restore() { loia::ignore = g_engine->set_soundfonts(g_soundfonts); }
    } restore;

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
    engrave::AudioTrackOptions by_path_track;
    by_path_track.track = 0;
    by_path_track.soundfont = selection[0];
    EXPECT_EQ(detail::render_audio(**document, {.tracks = loia::Vec<engrave::AudioTrackOptions>::of(by_path_track)}).bytes, second.bytes);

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

    // Returning to SoundFont A must match the initial A render bit-for-bit.
    ASSERT_TRUE(g_engine->set_soundfonts(loia::Vec<loia::String>::of(g_soundfonts[0])));
    EXPECT_EQ(detail::render_audio(**document, {}).bytes, first.bytes);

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
