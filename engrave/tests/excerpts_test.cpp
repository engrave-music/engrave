// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>
#include <memory>
#include <stdexcept>

#include <loia/fmt.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/render/score_render.h"
#include "engrave/src/runtime/engine_context.h"
#include "engrave/src/runtime/score_io.h"
#include "engrave/src/score/score_excerpts.h"
#include "engrave/src/score/score_metadata.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/instrchange.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/text.h"
#include "engraving/editing/editnote.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/engravingproject.h"
#include "engraving/playback/metaparsers/chordarticulationsparser.h"
#include "engraving/playback/playbackcontext.h"
#include "engraving/playback/renderingcontext.h"
#include "global/io/buffer.h"
#include "global/types/text_ops.h"
#include "importexport/midi/internal/midiexport/exportmidi.h"
#include "importexport/musicxml/internal/export/exportmusicxml.h"
#include <engrave/fs.h>

namespace {
void expect(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

void save(loia::StrView path, loia::StrView bytes) {
    expect(bool(engrave::fs::write_file_string(path, bytes)), "Cannot write test output");
}

loia::String finalized_native_export(const music::EngineContext &context, const music::ScoreProject &project) {
    engrave::assign_missing_ids(*project->master_score());
    return music::export_native_score(context, project, "mscz", 0).value();
}

std::string export_selection(const music::EngineContext &context, mu::engraving::Score *score, bool midi) {
    loia::Vec<loia::u8> bytes;
    muse::io::Buffer buffer(&bytes);
    buffer.open(muse::io::IODevice::WRITE_ONLY);
    if (midi) {
        mu::iex::midi::ExportMidi writer(score, &context.articulation_profiles());
        expect(writer.write(&buffer, true, true), "Excerpt MIDI export failed");
    } else
        expect(mu::iex::musicxml::save_xml(score, &buffer, context.music_xml()), "Excerpt XML export failed");
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

const char *fixture = R"(<score-partwise version="4.0"><part-list>
<score-part id="P1"><part-name>Violin</part-name><midi-instrument id="I1"><midi-channel>1</midi-channel><midi-program>41</midi-program></midi-instrument></score-part>
<score-part id="P2"><part-name>Cello</part-name><midi-instrument id="I2"><midi-channel>2</midi-channel><midi-program>43</midi-program></midi-instrument></score-part>
</part-list><part id="P1"><measure number="1"><attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure></part>
<part id="P2"><measure number="1"><attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>F</sign><line>4</line></clef></attributes><note><pitch><step>E</step><octave>3</octave></pitch><duration>4</duration><type>whole</type></note></measure></part></score-partwise>)";

// Native 5.00 input, deliberately independent of the MusicXML fixture above and
// of external files. Each case loads a fresh score with an explicit play value.
const char *chordline_fixture = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff><StaffType group="pitched"><name>stdNormal</name></StaffType></Staff>
<trackName>Flute</trackName><Instrument id="flute"><longName>Flute</longName>
<trackName>Flute</trackName><instrumentId>wind.flutes.flute</instrumentId>
<Channel><program value="73"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice>
<Clef><concertClefType>G</concertClefType><transposingClefType>G</transposingClefType></Clef>
<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note>
<ChordLine><play>0</play><subtype>1</subtype></ChordLine></Chord>
</voice></Measure></Staff></Score></museScore>)";

mu::engraving::ChordLine *check_chordline_playback(mu::engraving::Score *score, bool enabled, const char *stage) {
    using namespace mu::engraving;
    using namespace muse::mpe;
    const auto check = [=](bool value, const char *message) {
        if (!value) throw std::runtime_error(std::string(enabled ? "Enabled " : "Disabled ") + stage + ": " + message);
    };
    check(score && score->first_measure(), "Missing measure");
    auto *chord = score->first_measure()->find_chord(Fraction(0, 1), 0);
    check(chord && chord->notes().size() == 1, "Missing fixture chord");
    auto *line = chord->chord_line();
    check(line && line->chord_line_type() == ChordLineType::FALL, "Missing fall");
    check(line->play_chord_line() == enabled, "Playback flag changed");
    check(line->get_property(Pid::PLAY).to_bool() == enabled, "PLAY property changed");

    // Exercise the playback consumer as well as the stored property. A nonempty
    // Fall profile ensures the enabled control cannot pass by emitting nothing.
    auto profile = loia::make_arc<ArticulationsProfile>();
    ArticulationPattern pattern;
    pattern.emplace(0, ArticulationPatternSegment(
                           ArrangementPattern(::muse::mpe::hundred_percent, 0), PitchPattern(2, ::muse::mpe::hundred_percent, 0),
                           ExpressionPattern(2, ::muse::mpe::hundred_percent, dynamic_level_from_type(muse::mpe::DynamicType::NATURAL))));
    profile->set_pattern(ArticulationType::FALL, pattern);
    auto playback = loia::make_arc<PlaybackContext>(score);
    const auto rendering = build_rendering_ctx(chord, 0, profile, playback);
    check(rendering.is_valid(), "Invalid playback rendering context");
    ArticulationMap articulations;
    ChordArticulationsParser::build_chord_articulation_map(chord, rendering, articulations);
    check(articulations.contains(ArticulationType::FALL) == enabled, "Fall playback articulation changed");
    check(articulations.size() == (enabled ? 1u : 0u), "Unexpected playback articulations");
    return line;
}

void test_chordline_playback(const music::EngineContext &context, loia::StrView out, bool enabled) {
    std::string input = chordline_fixture;
    if (enabled) {
        const std::string disabled_play = "<play>0</play>";
        const auto play = input.find(disabled_play);
        expect(play != std::string::npos, "Fixture missing explicit playback flag");
        input.replace(play, disabled_play.size(), "<play>1</play>");
    }
    auto project = music::load_native_score(context, input, "mscx").value();
    auto *master = project->master_score();
    expect(music::list_score_excerpts(master).empty(), "Chordline fixture already has excerpts");
    auto *original = check_chordline_playback(master, enabled, "master before generation");
    expect(music::generate_score_excerpts(master), "Chordline excerpt was not generated");
    expect(music::list_score_excerpts(master).size() == 1, "Expected one chordline excerpt");
    expect(check_chordline_playback(master, enabled, "master after generation") == original, "Generation replaced the master chordline");
    auto *excerpt = music::select_score(master, 0);
    expect(excerpt != master, "Expected a separate excerpt score");
    expect(check_chordline_playback(excerpt, enabled, "generated excerpt") != original, "Expected a cloned chordline in excerpt");

    const auto archive = finalized_native_export(context, project);
    save(engrave::fs::join(out, enabled ? "chordline-enabled.mscz" : "chordline-disabled.mscz"), archive);
    auto reopened = music::load_native_score(context, archive, "mscz").value();
    auto *reopened_master = reopened->master_score();
    expect(music::list_score_excerpts(reopened_master).size() == 1, "Saved chordline excerpt lost");
    expect(!music::generate_score_excerpts(reopened_master), "Saved chordline excerpt regenerated");
    check_chordline_playback(reopened_master, enabled, "reopened master");
    check_chordline_playback(music::select_score(reopened_master, 0), enabled, "reopened excerpt");
}

// The clarinet's transposition makes its written D5 sound as C5 (MIDI 72).
const char *transposing_fixture = R"(<score-partwise version="4.0"><part-list>
<score-part id="P1"><part-name>Piano</part-name></score-part>
<score-part id="P2"><part-name>Clarinet</part-name></score-part>
</part-list><part id="P1"><measure number="1"><attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure></part>
<part id="P2"><measure number="1"><attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef><transpose><diatonic>-1</diatonic><chromatic>-2</chromatic></transpose></attributes><note><pitch><step>D</step><octave>5</octave></pitch><duration>4</duration><type>whole</type></note></measure></part></score-partwise>)";

mu::engraving::Note *first_measure_note(mu::engraving::Score *score, mu::engraving::track_idx_t track) {
    auto *chord = score->first_measure()->find_chord(mu::engraving::Fraction(0, 1), track);
    expect(chord && chord->notes().size() == 1, "Transposing fixture note is missing");
    return chord->notes().front();
}

// No view ever opens a headless excerpt, so MutationSession::end alone has to carry a linked
// master edit into it. Reading the excerpt's own export back checks the written
// spelling that the master note's in-memory pitch cannot show.
void test_unopened_excerpt_follows_master_edit(const music::EngineContext &context) {
    using namespace mu::engraving;
    auto project = music::load_native_score(context, transposing_fixture, "musicxml").value();
    auto *master = project->master_score();
    expect(music::generate_score_excerpts(master), "Transposing excerpts were not generated");
    expect(music::list_score_excerpts(master).size() == 2, "Expected one excerpt per transposing fixture part");
    expect(!music::select_score(master, 1)->is_open(), "Generated excerpt unexpectedly has an open view");

    Note *clarinet_note = first_measure_note(master, staff2track(master->parts()[1]->staff(0)->idx()));
    expect(clarinet_note->pitch() == 72, "Clarinet fixture note does not sound C5");
    master->mutation_session()->begin();
    EditNote::change_pitch(master, clarinet_note, 73, Tpc::TPC_C_S, Tpc::TPC_D_S);
    master->mutation_session()->end();

    music::ExportOptions clarinet_excerpt;
    clarinet_excerpt.excerpt_id = 1;
    const auto xml = music::export_native_score(context, project, "musicxml", clarinet_excerpt).value();
    auto reopened = music::load_native_score(context, xml, "musicxml").value();
    expect(reopened->master_score()->parts().size() == 1, "Excerpt export contained other parts");
    const Note *exported = first_measure_note(reopened->master_score(), 0);
    expect(exported->pitch() == 73, "Unopened excerpt export lost the linked pitch edit");
    expect(exported->tpc2() == Tpc::TPC_D_S, "Unopened excerpt export lost the written D#5 spelling");
}

void test_instrument_lifetimes(const music::EngineContext &context) {
    using namespace mu::engraving;
    auto project = music::load_native_score(context, fixture, "musicxml").value();
    auto *master = project->master_score();
    auto *part = master->parts().front();
    auto *old_playback = master->playback_channel(part->instrument()->channel(0));
    const auto *flute = search_template("flute");
    expect(flute != nullptr, "Flute missing from catalog");
    part->init_from_instr_template(flute);
    old_playback->set_program(42);
    master->rebuild_midi_mapping();
    expect(part->instrument()->channel(0)->program() == 73, "Replacing violin with flute lost its MIDI program");

    auto *segment = master->first_measure()->find_segment(SegmentType::CHORD_REST, Fraction(0, 1));
    expect(segment != nullptr, "Missing chord segment in fixture");
    Instrument change("clarinet");
    change.channel(0)->set_program(71);
    auto *annotation = Factory::create_instrument_change(segment, change);
    annotation->set_track(0);
    segment->add(annotation);
    expect(part->instrument(segment->tick())->channel(0)->program() == 71, "Instrument change did not enter the part timeline");
    segment->remove(annotation);
    expect(part->instrument(segment->tick())->channel(0)->program() == 73, "Removing change did not restore the flute");
    segment->add(annotation);
    expect(part->instrument(segment->tick())->channel(0)->program() == 71, "Reinserting change lost its clarinet channel");
    master->rebuild_midi_mapping();

    expect(music::generate_score_excerpts(master), "Missing instrument-change excerpt");
    auto *excerpt_part = music::select_score(master, 0)->parts().front();
    expect(excerpt_part->instrument()->channel(0)->program() == 73, "Excerpt lost the initial flute");
    expect(excerpt_part->instrument(segment->tick())->channel(0)->program() == 71, "Excerpt lost the clarinet change");
    part->instrument()->channel(0)->set_program(74);
    expect(excerpt_part->instrument()->channel(0)->program() == 73, "Excerpt shares the master's primary instrument");
}

void test_repeat_lifetimes(const char *assets) {
    using namespace mu::engraving;
    const char *endings = R"(<score-partwise version="4.0"><part-list>
<score-part id="P1"><part-name>Flute</part-name></score-part>
</part-list><part id="P1">
<measure number="1"><attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>
<barline location="left"><repeat direction="forward"/></barline>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
<measure number="2"><barline location="left"><ending number="1" type="start"/></barline>
<note><pitch><step>D</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><ending number="1" type="stop"/><repeat direction="backward"/></barline></measure>
<measure number="3"><barline location="left"><ending number="2" type="start"/></barline>
<note><pitch><step>E</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
<barline location="right"><ending number="2" type="stop"/></barline></measure>
</part></score-partwise>)";
    for (int iteration = 0; iteration < 3; ++iteration) {
        music::EngineContext context(assets);
        test_instrument_lifetimes(context);
        auto project = music::load_native_score(context, endings, "musicxml").value();
        auto *master = project->master_score();
        const int bar = Fraction(1, 1).ticks();
        const auto &repeat = master->expanded_repeat_list();
        expect(repeat.ticks() == 4 * bar, "Repeated score must play four measures");
        for (int played = 0; played < 4; ++played) {
            const int written[] = {0, 1, 0, 2};
            expect(repeat.utick2tick(played * bar) == written[played] * bar, "Alternate ending played in the wrong order");
        }
        master->invalidate_repeat_list();
        master->update_repeat_list(false);
        expect(repeat.utick2tick(3 * bar) == 2 * bar, "Rebuilding repeats lost the second ending");
        master->ensure_layout();
        expect(music::render_score(context, master, "pdf", 0).value().starts_with("%PDF-"), "Repeated score PDF rendering failed");
    }
    std::cout << "Three context and document lifecycles passed, including instrument replacement, excerpt cloning, and repeat playback\n";
}

} // namespace

int main(int argc, char **argv) {
    try {
        if (argc != 3) throw std::invalid_argument("Usage: excerpts_test ASSETS OUTPUT_DIRECTORY");
        const auto abs_out = engrave::fs::absolute(argv[2]);
        expect(bool(abs_out), "Cannot resolve output directory");
        const loia::String out = *abs_out;
        expect(engrave::fs::create_directories(out).is_ok(), "Cannot create output directory");
        test_repeat_lifetimes(argv[1]);
        music::EngineContext context(argv[1]);
        test_chordline_playback(context, out, false);
        test_chordline_playback(context, out, true);
        test_unopened_excerpt_follows_master_edit(context);
        auto project = music::load_native_score(context, fixture, "musicxml").value();
        auto *master = project->master_score();
        expect(music::list_score_excerpts(master).empty(), "Unexpected initial excerpts");
        expect(music::generate_score_excerpts(master), "No excerpts generated");
        auto records = music::list_score_excerpts(master);
        expect(records.size() == 2, "Expected one excerpt per part");
        auto *first = music::select_score(master, 0);
        expect(!music::generate_score_excerpts(master), "Repeated generation changed score");
        expect(music::select_score(master, 0) == first && music::list_score_excerpts(master).size() == 2,
               "Repeated generation changed excerpt identity");
        for (int i = 0; i < 2; ++i) {
            auto *selected = music::select_score(master, i);
            selected->ensure_layout(); // The following assertions/export include geometry.
            expect(selected->parts().size() == 1 && selected->nstaves() == 1 && selected->npages() > 0,
                   "Excerpt staff/part/layout filter failed");
            expect(records[i].part_ids[0] == master->parts()[i]->id().to_string(), "Excerpt part ID mismatch");
            save(engrave::fs::join(out, loia::format("part{}.musicxml", i)), export_selection(context, selected, false));
            save(engrave::fs::join(out, loia::format("part{}.mid", i)), export_selection(context, selected, true));
            save(engrave::fs::join(out, loia::format("part{}.svg", i)), music::render_score(context, selected, "svg", 0).value());
        }
        for (int invalid : {-2, 2}) {
            bool rejected = false;
            try {
                music::select_score(master, invalid);
            } catch (const std::out_of_range &) {
                rejected = true;
            }
            expect(rejected, "Invalid excerpt ID accepted");
        }
        const auto archive = finalized_native_export(context, project);
        save(engrave::fs::join(out, "with-excerpts.mscz"), archive);
        auto reopened = music::load_native_score(context, archive, "mscz").value();
        expect(music::list_score_excerpts(reopened->master_score()).size() == 2, "Saved excerpts lost on reopen");
        expect(!music::generate_score_excerpts(reopened->master_score()), "Loaded excerpts were regenerated");
        for (int i = 0; i < 2; ++i) {
            auto *selected = music::select_score(reopened->master_score(), i);
            selected->ensure_layout();
            expect(selected->parts().size() == 1 && selected->npages() > 0, "Reopened excerpt invalid");
            save(engrave::fs::join(out, loia::format("reopened-part{}.musicxml", i)), export_selection(context, selected, false));
        }
        auto hidden = music::load_native_score(context, fixture, "musicxml").value();
        hidden->master_score()->parts()[1]->set_show(false);
        expect(music::generate_score_excerpts(hidden->master_score()), "Visible excerpt missing");
        expect(music::list_score_excerpts(hidden->master_score()).size() == 1, "Hidden part generated excerpt");
        // No title Text exists in this fixture, so workTitle is the selected title source.
        master->set_meta_tag("workTitle", muse::text_ops::from_utf8("\xE4\xB8\xAD\xE6\x96\x87 /\xC2\xA0\xE3\x80\x80"
                                                                    "A.B\xEF\xBB\xBF"
                                                                    "C"));
        expect(music::score_title_filename_safe(master) == "\xE4\xB8\xAD\xE6\x96\x87"
                                                           "_A_B_C",
               "Unicode filename-safe title mismatch");
        music::MetadataTrack binding;
        binding.part_id = master->parts()[0]->id().to_string();
        binding.instrument_id = master->parts()[0]->instrument_id();
        binding.type = "fluid_soundfont";
        binding.name = "Test preset";
        binding.sound_id = "test-resource-id";
        binding.vendor = "must be omitted for Fluid";
        const music::MetadataTrack single_binding[] = {binding};
        const auto metadata = music::score_metadata(master, single_binding);
        const auto &metadata_tracks = music::json_at(metadata, "tracks");
        expect(metadata_tracks.size() == 1 && !metadata_tracks[0].contains("vendor"), "Track metadata incorrect");
        bool duplicate_rejected = false;
        try {
            const music::MetadataTrack dup_bindings[] = {binding, binding};
            music::score_metadata(master, dup_bindings);
        } catch (const std::invalid_argument &) {
            duplicate_rejected = true;
        }
        expect(duplicate_rejected, "Duplicate metadata track accepted");
        save(engrave::fs::join(out, "metadata.json"), music::dump_json(metadata, 2));
        auto track_project = music::load_native_score(context, fixture, "musicxml").value();
        auto *tracks_score = track_project->master_score();
        tracks_score->parts()[0]->set_id(muse::ID(uint64_t(10)));
        tracks_score->parts()[1]->set_id(muse::ID(uint64_t(2)));
        music::MetadataTrack upper = binding, lower = binding;
        upper.part_id = "10";
        upper.instrument_id = tracks_score->parts()[0]->instrument_id();
        lower.part_id = "2";
        lower.instrument_id = tracks_score->parts()[1]->instrument_id();
        lower.type = "vst_plugin";
        lower.vendor = "Actual test vendor";
        lower.sound_id = lower.name;
        lower.category = lower.name;
        const music::MetadataTrack two_tracks[] = {upper, lower};
        const auto sorted_metadata = music::score_metadata(tracks_score, two_tracks);
        const auto &sorted = music::json_at(sorted_metadata, "tracks");
        expect(music::json_as<loia::String>(music::json_at(sorted[0], "partId")) == "2" &&
                   music::json_as<loia::String>(music::json_at(sorted[1], "partId")) == "10",
               "Metadata track order is not numeric");
        expect(music::json_as<loia::String>(music::json_at(sorted[0], "vendor")) == "Actual test vendor" &&
                   !sorted[0].contains("soundId") && !sorted[0].contains("category"),
               "Metadata optional resource fields mismatch");
        for (const auto &bad_part : {"99999", "18446744073709551616", "not-an-id"}) {
            auto bad = lower;
            bad.part_id = bad_part;
            bool rejected = false;
            try {
                const music::MetadataTrack bad_tracks[] = {bad};
                music::score_metadata(tracks_score, bad_tracks);
            } catch (const std::invalid_argument &) {
                rejected = true;
            }
            expect(rejected, "Invalid metadata part accepted");
        }
        lower.instrument_id = "not-an-instrument";
        bool instrument_rejected = false;
        try {
            const music::MetadataTrack bad_inst[] = {lower};
            music::score_metadata(tracks_score, bad_inst);
        } catch (const std::invalid_argument &) {
            instrument_rejected = true;
        }
        expect(instrument_rejected, "Invalid metadata instrument accepted");
        tracks_score->set_meta_tag("workTitle", muse::text_ops::from_utf8("A\xC2\x85\xE1\xA0\x8E"
                                                                          "B\xE2\x80\xA8"
                                                                          "C"));
        expect(music::score_title_filename_safe(tracks_score) == "A\xC2\x85\xE1\xA0\x8E"
                                                                 "B_C",
               "Non-JS whitespace was replaced");
        std::cout << "Excerpt generation/select/idempotence/visibility/save-reopen and Unicode title/track metadata passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
