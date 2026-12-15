// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.test;
import muse.global;
import engrave;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.playback;
import engrave.iex.midi;
import engrave.internal;
import engrave.test_core;

using namespace engrave::score;
using namespace engrave::io::midi;

namespace {

engrave::Engine &engine() { return *engrave::test::core_env().engine; }

loia::Optional<loia::Box<engrave::Document>> open_mscx(loia::StrView xml) {
    const loia::Span<const loia::u8> bytes(reinterpret_cast<const loia::u8 *>(xml.data()), xml.size());
    auto opened = engine().open(bytes, {.format = engrave::Format::MSCX});
    CHECK(opened, "{}", (opened ? "" : opened.error().message.c_str()));
    return opened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*opened)) : loia::nullopt;
}

loia::String mscx_score(loia::StrView name, loia::StrView instr_id, loia::StrView instr_body, loia::StrView measures) {
    loia::String xml = R"(<?xml version="1.0" encoding="UTF-8"?><museScore version="4.60"><Score><Division>480</Division>)"
                       R"(<Part id="1"><Staff id="1"><StaffType group="pitched"><name>stdNormal</name></StaffType></Staff><trackName>)";
    xml += name;
    xml += R"(</trackName><Instrument id=")";
    xml += instr_id;
    xml += R"("><trackName>)";
    xml += name;
    xml += "</trackName>";
    xml += instr_body;
    xml += R"(</Instrument></Part><Staff id="1">)";
    xml += measures;
    xml += "</Staff></Score></museScore>";
    return xml;
}

loia::String piano_score(loia::StrView measures) {
    return mscx_score("Piano", "piano", R"(<Channel><program value="0"/></Channel>)", measures);
}

loia::String violin_score(loia::StrView measures) {
    return mscx_score("Violin", "violin",
                      R"(<Channel><program value="40"/></Channel><Channel name="pizzicato"><program value="45"/></Channel>)", measures);
}

MidiFile parse_smf(loia::Span<const loia::u8> bytes) {
    auto raw = loia::Vec<loia::u8>::from_span(bytes);
    engrave::base::io::Buffer buf(&raw);
    CHECK(buf.open(engrave::base::io::IODevice::READ_ONLY));
    MidiFile mf;
    CHECK(mf.read(&buf));
    return mf;
}

MidiFile export_smf(engrave::Document &doc, bool midi_rpns = true) {
    const auto exported = doc.export_score({.format = engrave::Format::MIDI, .midi_rpns = midi_rpns});
    CHECK(exported, "{}", (exported ? "" : exported.error().message.c_str()));
    return exported ? parse_smf(*exported) : MidiFile{};
}

int track_port(const MidiTrack &track) {
    for (const auto &[tick, ev] : track.events()) {
        if (ev.type() == ME_META && ev.meta_type() == META_PORT_CHANGE && ev.len() >= 1) {
            return ev.edata()[0];
        }
    }
    return 0;
}

int pitch_bend_value(const MidiEvent &ev) { return static_cast<int>(ev.data_a()) | (static_cast<int>(ev.data_b()) << 7); }

struct NoteSpan {
    int on = 0;
    int off = 0;
    loia::u8 channel = 0;
    loia::u8 pitch = 0;
    loia::u8 velocity = 0;
};

loia::Vec<NoteSpan> collect_note_spans(const MidiTrack &track) {
    loia::Vec<NoteSpan> spans;
    loia::BTreeMap<loia::Pair<loia::u8, loia::u8>, loia::Pair<int, loia::u8>> active;
    for (const auto &[tick, ev] : track.events()) {
        if (ev.type() == ME_NOTEON && ev.velo() > 0) {
            const auto key = loia::Pair<loia::u8, loia::u8>{ev.channel(), ev.pitch()};
            CHECK(active.count(key) == 0u, "overlapping NoteOn without prior NoteOff at tick {}", tick);
            active[key] = {tick, ev.velo()};
        } else if ((ev.type() == ME_NOTEON && ev.velo() == 0) || ev.type() == ME_NOTEOFF) {
            const auto key = loia::Pair<loia::u8, loia::u8>{ev.channel(), ev.pitch()};
            const auto it = active.find(key);
            CHECK(it != active.end(), "unmatched NoteOff at tick {}", tick);
            if (it != active.end()) {
                spans.push_back(NoteSpan{it->second.first, tick, ev.channel(), ev.pitch(), it->second.second});
                active.erase(it);
            }
        }
    }
    CHECK(active.empty(), "unterminated NoteOn left active at end of track");
    return spans;
}

TEST("ExportMidi/StaffDynamicsGivePianoHandsIndependentVelocities") {
    auto doc = open_mscx(R"(<museScore version="5.00"><Score><Division>480</Division>
      <Part id="1"><Staff id="1"/><Staff id="2"/><trackName>Piano</trackName>
      <Instrument id="piano"><trackName>Piano</trackName><Channel><program value="0"/></Channel></Instrument></Part>
      <Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
      <Chord><durationType>whole</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff>
      <Staff id="2"><Measure><voice>
      <Chord><durationType>whole</durationType><Note><pitch>48</pitch><tpc>14</tpc></Note></Chord></voice></Measure></Staff>
      </Score></museScore>)");
    REQUIRE(doc);
    const auto dynamic = [](int staff, const char *value) {
        return engrave::AddMarking{
            .type = "dynamic", .anchor = engrave::ElementAt{.at = {{0}, staff}, .staff_explicit = true}, .value = value, .scope = "staff"};
    };
    const auto edit = (*doc)->edit({loia::Vec<engrave::Op>::of(dynamic(0, "f"), dynamic(1, "p"))});
    REQUIRE((edit && !edit->rejection));
    const auto midi = export_smf(**doc);
    int right = 0, left = 0;
    for (const auto &track : midi.tracks()) {
        for (const auto &note : collect_note_spans(track)) {
            if (note.pitch == 72) right = note.velocity;
            if (note.pitch == 48) left = note.velocity;
        }
    }
    CHECK(left > 0);
    CHECK(right > left, "right {}, left {}", right, left);
}

TEST("ExportMidi/OttavaMatchesConcertReadbackAndPreservesWrittenSpelling") {
    for (int shift : loia::Array{12, -12}) {
        auto doc = open_mscx(piano_score(R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
          <Chord><durationType>whole</durationType><Note><pitch>78</pitch><tpc>20</tpc></Note></Chord></voice></Measure>)"));
        REQUIRE(doc);
        const auto edited =
            (*doc)->edit({loia::Vec<engrave::Op>::of(engrave::AddMarking{.type = "ottava",
                                                                         .start = engrave::ElementAt{.staff_explicit = true},
                                                                         .end = engrave::MeasureIndex{0},
                                                                         .subtype = shift > 0 ? "8va" : "8vb"})});
        REQUIRE((edited && !edited->rejection));
        const auto window = (*doc)->read_music({});
        REQUIRE(window);
        const auto &chord = loia::get<engrave::ChordMusic>(window->measures[0].voices[0].events[0].body);
        const auto &pitch = loia::get<engrave::PitchedNote>(chord.notes[0].pitch);
        const auto midi = export_smf(**doc);
        REQUIRE(midi.tracks().size() == 1u);
        const auto notes = collect_note_spans(midi.tracks()[0]);
        REQUIRE(notes.size() == 1u);
        CHECK(pitch.midi == notes[0].pitch);
        CHECK(pitch.midi == 78 + shift);
        CHECK(pitch.concert.step == engrave::StepName::F);
        CHECK(pitch.concert.alter == 1);
        CHECK(pitch.concert.octave == 5 + shift / 12);
        CHECK(pitch.written.step == engrave::StepName::F);
        CHECK(pitch.written.alter == 1);
        CHECK(pitch.written.octave == 5);
    }
}

TEST("ExportMidi/GhostsAreSoftAndDeadNotesAreShortWithoutChangingTheGrid") {
    auto doc = open_mscx(piano_score(R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
      <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
      <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc><ghost>1</ghost></Note></Chord>
      <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc><dead>1</dead></Note></Chord>
      <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc><ghost>1</ghost><velocity>91</velocity></Note></Chord>
      </voice></Measure>)"));
    REQUIRE(doc);
    const auto midi = export_smf(**doc);
    REQUIRE(midi.tracks().size() == 1u);
    const auto notes = collect_note_spans(midi.tracks().front());
    REQUIRE(notes.size() == 4u);
    const int normal = notes[0].velocity;
    CHECK_NEAR(notes[1].velocity, normal * 0.5, 1.0);
    CHECK_NEAR(notes[2].velocity, normal * 0.6, 1.0);
    CHECK(notes[3].velocity == 91);
    const int gate = notes[0].off - notes[0].on;
    CHECK(notes[1].off - notes[1].on == gate);
    CHECK(notes[2].off > notes[2].on);
    CHECK(notes[2].off - notes[2].on <= gate / 10);
    CHECK(notes[3].on - notes[2].on == notes[1].on - notes[0].on);
}

TEST("ExportMidi/DrumkitGhostSnareAndDeadSnareKeepTheirAttacks") {
    auto doc = open_mscx(R"(<museScore version="5.00"><Score><Division>480</Division>
      <Part id="1"><Staff id="1"><StaffType group="percussion"/></Staff><trackName>Drumset</trackName>
      <Instrument id="drumset"><useDrumset>1</useDrumset>
      <Drum pitch="38"><name>Snare</name><head>normal</head><line>3</line><stem>1</stem><voice>0</voice></Drum>
      <Channel><program value="0"/></Channel></Instrument></Part>
      <Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
      <Chord><durationType>quarter</durationType><Note><pitch>38</pitch><tpc>16</tpc></Note></Chord>
      <Chord><durationType>quarter</durationType><Note><pitch>38</pitch><tpc>16</tpc><ghost>1</ghost></Note></Chord>
      <Chord><durationType>quarter</durationType><Note><pitch>38</pitch><tpc>16</tpc><dead>1</dead></Note></Chord>
      <Rest><durationType>quarter</durationType></Rest></voice></Measure></Staff></Score></museScore>)");
    REQUIRE(doc);
    const auto midi = export_smf(**doc);
    REQUIRE(midi.tracks().size() == 1u);
    const auto notes = collect_note_spans(midi.tracks().front());
    REQUIRE(notes.size() == 3u);
    for (const auto &note : notes) CHECK(note.pitch == 38);
    CHECK_NEAR(notes[1].velocity, notes[0].velocity * 0.5, 1.0);
    CHECK_NEAR(notes[2].velocity, notes[0].velocity * 0.6, 1.0);
    CHECK(notes[2].off - notes[2].on < notes[0].off - notes[0].on);
}

TEST("ExportMidi/OverlappingSamePitchUnisonsDoNotCutOffEarly") {
    // Measure 1: staggered overlap C4 [0..960] + C4 [480..1440]
    // Measure 2: nested overlap D4 [1920..3840] + D4 [2400..2880]
    // Measure 3: simultaneous unison E4 [3840..4320] + E4 [3840..4800]
    const loia::String mscx = piano_score(R"(
      <Measure>
        <voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
          <Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord><Rest><durationType>half</durationType></Rest></voice>
        <voice><Rest><durationType>quarter</durationType></Rest>
          <Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord><Rest><durationType>quarter</durationType></Rest></voice>
      </Measure>
      <Measure>
        <voice><Chord><durationType>whole</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice>
        <voice><Rest><durationType>quarter</durationType></Rest>
          <Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord><Rest><durationType>half</durationType></Rest></voice>
      </Measure>
      <Measure>
        <voice><Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
          <Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice>
        <voice><Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord><Rest><durationType>half</durationType></Rest></voice>
      </Measure>)");

    auto doc = open_mscx(mscx);
    REQUIRE(doc);
    const MidiFile mf = export_smf(**doc);
    REQUIRE(mf.tracks().size() == 1u);
    const loia::Vec<NoteSpan> spans = collect_note_spans(mf.tracks()[0]);

    loia::Vec<NoteSpan> c4, d4, e4;
    for (const NoteSpan &s : spans) {
        if (s.pitch == 60) c4.push_back(s);
        if (s.pitch == 62) d4.push_back(s);
        if (s.pitch == 64) e4.push_back(s);
    }

    // Staggered C4: [0..480] then restrike [480..1392] (95% piano gate on 960 ticks) without premature cutoff at 912/960.
    REQUIRE(c4.size() == 2u);
    CHECK(c4[0].on == 0);
    CHECK(c4[0].off == 480);
    CHECK(c4[1].on == 480);
    CHECK(c4[1].off == 1392);

    // Nested D4: [1920..2400] then restrike [2400..3744] (95% gate on whole note) without premature cutoff at 2856/2880.
    REQUIRE(d4.size() == 2u);
    CHECK(d4[0].on == 1920);
    CHECK(d4[0].off == 2400);
    CHECK(d4[1].on == 2400);
    CHECK(d4[1].off == 3744);

    // Simultaneous E4: merged attack at 3840 held through the longer half note at 4752 (not cut off at 4296/4320).
    REQUIRE(e4.size() == 1u);
    CHECK(e4[0].on == 3840);
    CHECK(e4[0].off == 4752);
}

TEST("ExportMidi/ConcurrentGuitarBendsIsolateOnDynamicMelodicChannelsAndScaleWithRpns") {
    // Measure 1: Voice 1 holds unbent E4 (64) across the measure while Voice 2 bends G3 (55) up +2 semitones.
    // Measure 2: Voice 1 bends G3 (55) up +2 semitones while Voice 2 simultaneously bends B3 (59) up +1 semitone.
    const loia::String mscx = mscx_score(
        "Guitar", "guitar-steel",
        R"(<StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData>)"
        R"(<Channel><program value="25"/><volume value="100"/><pan value="64"/></Channel>)",
        R"(<Measure>
        <voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
          <Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc><string>0</string><fret>0</fret></Note></Chord></voice>
        <voice><Chord><durationType>half</durationType><Note><pitch>55</pitch><tpc>15</tpc><string>2</string><fret>0</fret></Note></Chord>
          <Chord><durationType>half</durationType><Note><pitch>57</pitch><tpc>17</tpc><string>2</string><fret>2</fret></Note></Chord></voice>
      </Measure>
      <Measure>
        <voice><Chord><durationType>half</durationType><Note><pitch>55</pitch><tpc>15</tpc><string>2</string><fret>0</fret></Note></Chord>
          <Chord><durationType>half</durationType><Note><pitch>57</pitch><tpc>17</tpc><string>2</string><fret>2</fret></Note></Chord></voice>
        <voice><Chord><durationType>half</durationType><Note><pitch>59</pitch><tpc>19</tpc><string>1</string><fret>0</fret></Note></Chord>
          <Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc><string>1</string><fret>1</fret></Note></Chord></voice>
      </Measure>)");

    auto doc = open_mscx(mscx);
    REQUIRE(doc);
    MasterScore *master = engrave::DocAccess::master_score(**doc);
    REQUIRE(master != nullptr);
    auto note_at = [&](int tick, track_idx_t track) -> Note * {
        Segment *seg = master->tick2segment(Fraction::from_ticks(tick), true, SegmentType::CHORD_REST);
        if (!seg) return nullptr;
        Chord *ch = to_chord(seg->element(track));
        return (ch && !ch->notes().empty()) ? ch->notes()[0] : nullptr;
    };
    REQUIRE(master->add_guitar_bend(GuitarBendType::BEND, note_at(0, 1), note_at(960, 1)) != nullptr);
    REQUIRE(master->add_guitar_bend(GuitarBendType::BEND, note_at(1920, 0), note_at(2880, 0)) != nullptr);
    REQUIRE(master->add_guitar_bend(GuitarBendType::BEND, note_at(1920, 1), note_at(2880, 1)) != nullptr);

    const MidiFile mf_on = export_smf(**doc, true);
    const MidiFile mf_off = export_smf(**doc, false);
    REQUIRE(mf_on.tracks().size() == 1u);
    REQUIRE(mf_off.tracks().size() == 1u);

    const loia::Vec<NoteSpan> spans_on = collect_note_spans(mf_on.tracks()[0]);

    // Find Measure 1 unbent E4 (64) and bent G3 (55).
    const NoteSpan *m1_unbent = nullptr;
    const NoteSpan *m1_bent = nullptr;
    const NoteSpan *m2_bend_a = nullptr;
    const NoteSpan *m2_bend_b = nullptr;
    for (const NoteSpan &s : spans_on) {
        if (s.on < 1920 && s.pitch == 64) m1_unbent = &s;
        if (s.on < 1920 && s.pitch == 55) m1_bent = &s;
        if (s.on >= 1920 && s.pitch == 55) m2_bend_a = &s;
        if (s.on >= 1920 && s.pitch == 59) m2_bend_b = &s;
    }
    REQUIRE(m1_unbent != nullptr);
    REQUIRE(m1_bent != nullptr);
    REQUIRE(m2_bend_a != nullptr);
    REQUIRE(m2_bend_b != nullptr);

    // Bent note overlapping unbent string must isolate onto a free melodic channel (never ch 9).
    CHECK(m1_bent->channel != m1_unbent->channel);
    CHECK(m1_bent->channel != 9u);

    // Two concurrent bends in Measure 2 must run on distinct melodic channels.
    CHECK(m2_bend_a->channel != m2_bend_b->channel);
    CHECK(m2_bend_a->channel != 9u);
    CHECK(m2_bend_b->channel != 9u);

    // Unbent channel must see zero non-center pitch bends during Measure 1, while dynamic channel receives
    // replicated program/RPN setup, non-center bend curve, and center reset.
    bool unbent_ch_bent_in_m1 = false;
    bool dyn_ch_got_program = false;
    bool dyn_ch_got_rpn = false;
    int dyn_m1_peak_on = 8192;
    bool dyn_m1_reset = false;
    int m2_b_peak_on = 8192;
    for (const auto &[tick, ev] : mf_on.tracks()[0].events()) {
        if (ev.type() == ME_PITCHBEND) {
            const int v = pitch_bend_value(ev);
            if (ev.channel() == m1_unbent->channel && tick < 1920 && v != 8192) {
                unbent_ch_bent_in_m1 = true;
            }
            if (ev.channel() == m1_bent->channel && tick <= m1_bent->off) {
                dyn_m1_peak_on = loia::max(dyn_m1_peak_on, v);
                if (tick >= m1_bent->on && v == 8192) dyn_m1_reset = true;
            }
            if (ev.channel() == m2_bend_b->channel && tick >= 1920) {
                m2_b_peak_on = loia::max(m2_b_peak_on, v);
            }
        } else if (ev.channel() == m1_bent->channel) {
            if (ev.type() == ME_PROGRAM && ev.data_b() == 25) dyn_ch_got_program = true;
            if (ev.type() == ME_CONTROLLER && ev.controller() == CTRL_HDATA && ev.value() == 12) dyn_ch_got_rpn = true;
        }
    }
    CHECK(!unbent_ch_bent_in_m1, "unbent string channel must stay centered during concurrent bend");
    CHECK(dyn_ch_got_program);
    CHECK(dyn_ch_got_rpn);
    CHECK(dyn_m1_reset);
    // With midi_rpns = true (±12 semitones): +2 semitones peaks around 8192 + 1365 = 9557, +1 around 8875.
    CHECK_NEAR(dyn_m1_peak_on, 9557, 120);
    CHECK_NEAR(m2_b_peak_on, 8875, 120);

    // With midi_rpns = false (GM default ±2 semitones): no RPN CCs, and +1 semitone scales to ~12288 (+2 to ~16383).
    int rpn_ccs_off = 0;
    int m2_b_peak_off = 8192;
    int dyn_m1_peak_off = 8192;
    const loia::Vec<NoteSpan> spans_off = collect_note_spans(mf_off.tracks()[0]);
    loia::u8 m1_bent_ch_off = 255;
    loia::u8 m2_b_ch_off = 255;
    for (const NoteSpan &s : spans_off) {
        if (s.on < 1920 && s.pitch == 55) m1_bent_ch_off = s.channel;
        if (s.on >= 1920 && s.pitch == 59) m2_b_ch_off = s.channel;
    }
    REQUIRE(m1_bent_ch_off != 255);
    REQUIRE(m2_b_ch_off != 255);
    for (const auto &[tick, ev] : mf_off.tracks()[0].events()) {
        if (ev.type() == ME_CONTROLLER && (ev.controller() == CTRL_LRPN || ev.controller() == CTRL_HRPN || ev.controller() == CTRL_HDATA)) {
            ++rpn_ccs_off;
        } else if (ev.type() == ME_PITCHBEND) {
            const int v = pitch_bend_value(ev);
            if (ev.channel() == m1_bent_ch_off && tick < 1920) dyn_m1_peak_off = loia::max(dyn_m1_peak_off, v);
            if (ev.channel() == m2_b_ch_off && tick >= 1920) m2_b_peak_off = loia::max(m2_b_peak_off, v);
        }
    }
    CHECK(rpn_ccs_off == 0);
    CHECK_NEAR(m2_b_peak_off, 12288, 250);
    CHECK(dyn_m1_peak_off > 15500);
}

TEST("ExportMidi/WriteBudgetRejectsDuringPlaybackScoreConstruction") {
    auto opened = engine().open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/bend.gp"));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &doc = **opened;

    // Tiny working budget must reject during PlaybackScoreBuilder::build before materializing the full store.
    const auto rejected = doc.export_score({.format = engrave::Format::MIDI, .capture = {.max_working_bytes = 1}});
    REQUIRE(!rejected);
    CHECK(rejected.error().code == engrave::ErrorCode::RESOURCE_LIMIT);

    // Direct builder check: aborting on the first growth callback stops before walking notes.
    MasterScore *master = engrave::DocAccess::master_score(doc);
    REQUIRE(master != nullptr);

    loia::u64 first_charge = 0;
    int charge_calls = 0;
    PlaybackScoreBuilder builder;
    const auto built = builder.build(master, {}, [&](loia::u64 bytes) -> bool {
        ++charge_calls;
        first_charge = bytes;
        return false;
    });
    REQUIRE(!built);
    CHECK(built.error().kind == PlaybackBuildError::Kind::BudgetLimit);
    CHECK(charge_calls == 1);
    CHECK(first_charge > 0u);
}

TEST("ExportMidi/ExpressionCC11TracksArticulationChannelSwitches") {
    // Violin (supports single-note dynamics) switching from arco (ch 0) to pizzicato (ch 1) across a crescendo.
    const loia::String mscx = violin_score(R"(
      <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Dynamic><subtype>p</subtype></Dynamic>
        <Spanner type="HairPin"><HairPin><subtype>0</subtype></HairPin>
          <next><location><measures>1</measures><fractions>1/2</fractions></location></next></Spanner>
        <Chord><durationType>half</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
        <Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord></voice></Measure>
      <Measure><voice><PlayTechAnnotation><playTechType>pizzicato</playTechType><text>pizz.</text></PlayTechAnnotation>
        <Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
        <Spanner type="HairPin"><prev><location><measures>-1</measures><fractions>-1/2</fractions></location></prev></Spanner>
        <Dynamic><subtype>ff</subtype></Dynamic>
        <Chord><durationType>half</durationType><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord></voice></Measure>)");

    auto doc = open_mscx(mscx);
    REQUIRE(doc);
    const MidiFile mf = export_smf(**doc);
    REQUIRE(mf.tracks().size() == 1u);

    loia::BTreeSet<loia::u8> note_channels;
    loia::BTreeMap<loia::u8, loia::Vec<int>> cc11_values;
    for (const auto &[tick, ev] : mf.tracks()[0].events()) {
        if (ev.type() == ME_NOTEON && ev.velo() > 0) {
            note_channels.insert(ev.channel());
        } else if (ev.type() == ME_CONTROLLER && ev.controller() == CTRL_EXPRESSION) {
            cc11_values[ev.channel()].push_back(ev.value());
        }
    }

    REQUIRE(note_channels.size() == 2u, "expected distinct arco and pizzicato channels");
    for (loia::u8 ch : note_channels) {
        REQUIRE(cc11_values[ch].size() >= 2u, "channel {} must receive CC11 crescendo updates", int(ch));
        CHECK(cc11_values[ch].front() < cc11_values[ch].back());
    }
}

TEST("ExportMidi/NestedSostenutoSpansReleaseAtOuterEnd") {
    // Voice 1 whole note at tick 0 with LaissezVib spans [192..4032];
    // Voice 2 quarter note at tick 480 with LaissezVib spans [528..3888] (strictly nested inside Voice 1).
    const loia::String mscx = piano_score(R"(
      <Measure>
        <voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
          <Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc><LaissezVib/></Note></Chord></voice>
        <voice><Rest><durationType>quarter</durationType></Rest>
          <Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc><LaissezVib/></Note></Chord>
          <Rest><durationType>half</durationType></Rest></voice>
      </Measure>
      <Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)");

    auto doc = open_mscx(mscx);
    REQUIRE(doc);
    const MidiFile mf = export_smf(**doc);
    REQUIRE(mf.tracks().size() == 1u);

    loia::Vec<loia::Pair<int, int>> cc66;
    for (const auto &[tick, ev] : mf.tracks()[0].events()) {
        if (ev.type() == ME_CONTROLLER && ev.controller() == CTRL_SOSTENUTO) {
            cc66.emplace_back(tick, ev.value());
        }
    }

    REQUIRE(cc66.size() == 2u, "nested sostenuto spans must merge into one on/off pair");
    CHECK(cc66[0].second == 127);
    CHECK(cc66[1].second == 0);
    // Outer span ends at 0.1 * 1920 + 3840 = 4032 ticks (inner would have released early at 3888).
    CHECK(cc66[1].first >= 4000);
}

TEST("ExportMidi/TempoMultiplierMatchesTempoTimelineElapsedTime") {
    const loia::String mscx = piano_score(R"(
      <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Tempo><tempo>2</tempo><text>120</text></Tempo>
        <Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
        <Breath><symbol>caesura</symbol><pause>2</pause></Breath>
        <Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>)");

    auto doc = open_mscx(mscx);
    REQUIRE(doc);
    MasterScore *master = engrave::DocAccess::master_score(**doc);
    REQUIRE(master != nullptr);
    REQUIRE(master->set_tempo_multiplier(BeatsPerSecond(2.0)));

    const double expected_second_note_secs = master->tempo_timeline(true).utick2utime(960);
    // Nominal time before caesura (2 beats at 2 bps = 1.0s) + 2.0s pause = 3.0s; at 2x multiplier = 1.5s.
    CHECK_NEAR(expected_second_note_secs, 1.5, 1e-3);

    const MidiFile mf = export_smf(**doc);
    REQUIRE(mf.tracks().size() == 1u);

    loia::Vec<loia::Pair<int, int>> tempo_us_events;
    int second_note_tick = -1;
    for (const auto &[tick, ev] : mf.tracks()[0].events()) {
        if (ev.type() == ME_META && ev.meta_type() == META_TEMPO && ev.len() == 3) {
            const int us_per_quarter = (ev.edata()[0] << 16) | (ev.edata()[1] << 8) | ev.edata()[2];
            tempo_us_events.emplace_back(tick, us_per_quarter);
        } else if (ev.type() == ME_NOTEON && ev.velo() > 0 && ev.pitch() == 64) {
            second_note_tick = tick;
        }
    }
    REQUIRE(second_note_tick > 960, "caesura pause must expand into extra SMF ticks");
    REQUIRE(tempo_us_events.size() >= 2u);

    // Integrate SMF elapsed seconds from tick 0 to second_note_tick using exported META_TEMPO events.
    double smf_secs = 0.0;
    int cur_tick = 0;
    int cur_us_per_q = 500000;
    for (const auto &[t, us_per_q] : tempo_us_events) {
        if (t >= second_note_tick) break;
        if (t > cur_tick) {
            smf_secs += (static_cast<double>(t - cur_tick) / mf.division()) * (static_cast<double>(cur_us_per_q) / 1'000'000.0);
            cur_tick = t;
        }
        cur_us_per_q = us_per_q;
    }
    if (second_note_tick > cur_tick) {
        smf_secs += (static_cast<double>(second_note_tick - cur_tick) / mf.division()) * (static_cast<double>(cur_us_per_q) / 1'000'000.0);
    }

    CHECK_NEAR(smf_secs, expected_second_note_secs, 5e-3);
}

TEST("ExportMidi/MultiPortArticulationChannelRoutesToMatchingPortTrack") {
    const loia::String mscx = violin_score(R"(
      <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
        <Chord><durationType>whole</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord></voice></Measure>
      <Measure><voice><PlayTechAnnotation><playTechType>pizzicato</playTechType><text>pizz.</text></PlayTechAnnotation>
        <Chord><durationType>whole</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord></voice></Measure>)");

    auto doc = open_mscx(mscx);
    REQUIRE(doc);
    MasterScore *master = engrave::DocAccess::master_score(**doc);
    REQUIRE(master != nullptr);
    REQUIRE(master->parts().size() == 1u);
    Part *part = master->parts()[0];
    InstrChannel *pizz = nullptr;
    for (InstrChannel *ch : part->instrument()->channel()) {
        if (ch->name() == "pizzicato") pizz = ch;
    }
    REQUIRE(pizz != nullptr);
    master->update_midi_mapping(pizz, part, /*midi_port=*/1, /*midi_channel=*/2);

    const MidiFile mf = export_smf(**doc);
    REQUIRE(mf.tracks().size() == 2u, "pizzicato channel on port 1 must route to a track with META_PORT_CHANGE(1)");
    CHECK(track_port(mf.tracks()[0]) == 0);
    CHECK(track_port(mf.tracks()[1]) == 1);

    const loia::Vec<NoteSpan> port0_notes = collect_note_spans(mf.tracks()[0]);
    const loia::Vec<NoteSpan> port1_notes = collect_note_spans(mf.tracks()[1]);
    REQUIRE(port0_notes.size() == 1u);
    CHECK(port0_notes[0].pitch == 69);
    REQUIRE(port1_notes.size() == 1u);
    CHECK(port1_notes[0].pitch == 72);
    CHECK(port1_notes[0].channel == 2);

    bool port1_has_pizz_program = false;
    bool port0_has_ch2_setup = false;
    for (const auto &[tick, ev] : mf.tracks()[0].events()) {
        if (ev.type() == ME_PROGRAM && ev.channel() == 2) port0_has_ch2_setup = true;
    }
    for (const auto &[tick, ev] : mf.tracks()[1].events()) {
        if (ev.type() == ME_PROGRAM && ev.channel() == 2 && ev.data_b() == 45) port1_has_pizz_program = true;
    }
    CHECK(!port0_has_ch2_setup, "port 1 channel setup must not leak onto port 0 track");
    CHECK(port1_has_pizz_program);
}

} // namespace

namespace {

TEST("MidiTupletVoice/SetVoicesFromPrevBarsPropagatesToPrecedingEntryAndTerminates") {
    const ReducedFraction bar_start(1, 1);
    const ReducedFraction basic_quant(1, 4);

    MidiTimeline<MidiChord> chords;
    auto add_chord = [&](ReducedFraction on, ReducedFraction off, int pitch, int voice, int bar) {
        MidiChord c;
        c.voice = voice;
        c.bar_index = bar;
        c.notes.push_back(engrave::io::midi::MidiNote{.pitch = pitch, .velo = 80, .off_time = off});
        return chords.insert(on, c);
    };
    const auto prev_id = add_chord({3, 4}, {5, 4}, 60, 1, 0);
    const auto t1_id = add_chord({1, 1}, {3, 2}, 64, 0, 1);
    const auto t2_id = add_chord({3, 2}, {2, 1}, 67, 0, 1);

    auto make_tuplet = [&](int id, ReducedFraction on, MidiEventId cid) {
        MidiTuplet::TupletInfo t;
        t.id = id;
        t.on_time = on;
        t.len = ReducedFraction(1, 2);
        t.tuplet_number = 3;
        t.chords.insert({chords.tick(cid), cid});
        return t;
    };
    auto tuplets = loia::Vec<MidiTuplet::TupletInfo>::of(make_tuplet(1, {1, 1}, t1_id), make_tuplet(2, {3, 2}, t2_id));
    const int pending_ids[] = {1, 2};
    auto pending_tuplets = loia::BTreeSet<int>::from_span(pending_ids);
    loia::HashSet<engrave::io::midi::MidiEventId> pending_non_tuplets;
    loia::BTreeMap<int, loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>>> tuplet_intervals;
    loia::BTreeMap<int, loia::Vec<loia::Pair<ReducedFraction, ReducedFraction>>> back_tuplet_intervals;

    // Place the unresolved connected entry (tuplet 2, tied to tuplet 1's chord) BEFORE
    // tuplet 1 (voice 1 from previous bar) so a second pass is required to propagate voice 1.
    auto back_tied_tuplets = loia::Vec<MidiTuplet::TiedTuplet>::of(
        MidiTuplet::TiedTuplet{.tuplet_id = 2, .voice = -1, .chord = t1_id, .tied_note_indexes = loia::Vec<int>::of(0)},
        MidiTuplet::TiedTuplet{.tuplet_id = 1, .voice = 1, .chord = prev_id, .tied_note_indexes = loia::Vec<int>::of(0)});

    MidiTuplet::set_voices_from_prev_bars(back_tied_tuplets, tuplets, pending_tuplets, pending_non_tuplets, tuplet_intervals,
                                          back_tuplet_intervals, chords, basic_quant, bar_start);

    REQUIRE(back_tied_tuplets.size() == 2u);
    CHECK(back_tied_tuplets[0].voice == 1);
    CHECK(back_tied_tuplets[1].voice == 1);
    CHECK(chords.event(t1_id).voice == 1);
    CHECK(chords.event(t2_id).voice == 1);
    CHECK(pending_tuplets.empty());
}

} // namespace
