#include <loia/flat_set.h>
#include <loia/hash_map.h>

#include "engraving/dom/range.h"
#include "engraving/editing/edittimesig.h"
#include "engraving/infrastructure/domchildren.h"
#include "read_test_fixture.h"

using namespace read_test;

TEST(Read, NormalizeRepairsNoteOwnedLinesAfterMeasureInsertion) {
    using namespace mu::engraving;
    for (const auto type : {ElementType::GLISSANDO, ElementType::GUITAR_BEND, ElementType::NOTELINE}) {
        auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        auto *measure = master.first_measure();
        auto *first = measure->first(SegmentType::CHORD_REST);
        auto *start = to_chord(first->element(0))->notes().front();
        auto *end = to_chord(first->next(SegmentType::CHORD_REST)->element(0))->notes().front();
        std::unique_ptr<Spanner> line;
        switch (type) {
            case ElementType::GLISSANDO: line.reset(Factory::create_glissando(start)); break;
            case ElementType::GUITAR_BEND: line.reset(Factory::create_guitar_bend(start)); break;
            case ElementType::NOTELINE: line.reset(Factory::create_note_line(start)); break;
            default: FAIL();
        }
        line->set_note_span(start, end);
        EXPECT_FALSE(end->chord()->ends_note_anchored_line());
        start->add(line.get());
        EXPECT_TRUE(end->chord()->ends_note_anchored_line());
        EXPECT_TRUE(master.spanner_map().empty());
        const Fraction old_tick = start->tick();
        master.mutation_session()->begin();
        master.insert_measure(measure);
        const auto count = master.layout_state.whole_count + master.layout_state.range_count;
        normalize_score(master);
        EXPECT_GT(start->tick(), old_tick);
        EXPECT_EQ(line->tick(), start->tick());
        EXPECT_EQ(line->tick2(), end->tick());
        EXPECT_FALSE(line->has_layout_data());
        EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
        start->remove(line.get());
        EXPECT_FALSE(end->chord()->ends_note_anchored_line());
        master.mutation_session()->end(false);
    }
}

// The 4.60 reader used to set the end-chord flag itself; the 5.00 reader never did.
TEST(Read, NoteAnchoredLineEndsMatchAcrossLegacyReadAndNativeReadback) {
    using namespace mu::engraving;
    const auto chord = [](int pitch, int tpc, std::string_view spanners) {
        return to_std_string(loia::format("<Chord><durationType>16th</durationType><Note>{}<pitch>{}</pitch><tpc>{}</tpc></Note></Chord>",
                                          spanners, pitch, tpc));
    };
    const auto start = [](std::string_view type) {
        return to_std_string(
            loia::format("<Spanner type=\"{}\"><{}/><next><location><fractions>1/16</fractions></location></next></Spanner>", type, type));
    };
    const auto end = [](std::string_view type) {
        return to_std_string(
            loia::format("<Spanner type=\"{}\"><prev><location><fractions>-1/16</fractions></location></prev></Spanner>", type));
    };
    const auto score = [&](bool lines) {
        const auto line = [&](std::string_view part) { return lines ? std::string(part) : std::string(); };
        return to_std_string(
            loia::format("<museScore version=\"4.60\"><Score><Division>480</Division><Part><Staff id=\"1\"/>"
                         "<Instrument id=\"piano\"><trackName>Piano</trackName><instrumentId>keyboard.piano</instrumentId>"
                         "</Instrument></Part><Staff id=\"1\"><Measure><voice><TimeSig><sigN>1</sigN><sigD>4</sigD></TimeSig>"
                         "{}{}{}{}</voice></Measure></Staff></Score></museScore>",
                         chord(60, 14, line(start("Glissando"))), chord(64, 18, line(end("Glissando") + start("GuitarBend"))),
                         chord(66, 20, line(end("GuitarBend") + start("NoteLine"))), chord(67, 15, line(end("NoteLine")))));
    };
    const auto flags = [](engrave::Document &document) {
        std::vector<bool> result;
        for (auto *segment = master_of(document).first_measure()->first(SegmentType::CHORD_REST); segment;
             segment = segment->next(SegmentType::CHORD_REST))
            result.push_back(to_chord(segment->element(0))->ends_note_anchored_line());
        return result;
    };
    const auto segment_x = [](engrave::Document &document) {
        auto positions = document.positions(engrave::PositionKind::SEGMENT);
        EXPECT_TRUE(positions) << positions.error().message.c_str();
        std::vector<double> result;
        if (positions)
            for (const auto &element : positions->elements) result.push_back(element.x);
        return result;
    };
    auto plain = g_engine->open(as_bytes(score(false)));
    ASSERT_TRUE(plain);
    auto legacy = g_engine->open(as_bytes(score(true)));
    ASSERT_TRUE(legacy);
    EXPECT_EQ(flags(**legacy), (std::vector<bool>{false, true, true, true}));
    const auto legacy_x = segment_x(**legacy);
    EXPECT_NE(legacy_x, segment_x(**plain));
    auto saved = (*legacy)->export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto readback = g_engine->open(*saved);
    ASSERT_TRUE(readback);
    EXPECT_EQ(flags(**readback), (std::vector<bool>{false, true, true, true}));
    EXPECT_EQ(segment_x(**readback), legacy_x);
}

TEST(Read, TimeSigRewriteReanchorsCrossBoundaryNoteOwnedLines) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
</voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    const auto measure_notes = [](Measure *measure) {
        std::vector<Note *> notes;
        for (auto *seg = measure->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
            if (auto *el = seg->element(0); el && el->is_chord()) {
                notes.push_back(to_chord(el)->up_note());
            }
        }
        return notes;
    };

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    Measure *m3 = m2 ? m2->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2 && m3);

    const auto m1_notes = measure_notes(m1);
    const auto m2_notes = measure_notes(m2);
    const auto m3_notes = measure_notes(m3);
    ASSERT_EQ(m1_notes.size(), 3u);
    ASSERT_EQ(m2_notes.size(), 3u);
    ASSERT_EQ(m3_notes.size(), 2u);

    auto add_line = [&](Spanner *line, Note *start, Note *end) {
        line->set_note_span(start, end);
        master.add_element(line);
    };
    add_line(Factory::create_glissando(m1_notes[0]), m1_notes[0], m2_notes[0]);
    auto *incoming_bend = Factory::create_guitar_bend(m1_notes[1]);
    incoming_bend->set_bend_type(GuitarBendType::BEND);
    add_line(incoming_bend, m1_notes[1], m2_notes[1]);
    add_line(Factory::create_note_line(m1_notes[2]), m1_notes[2], m2_notes[2]);
    add_line(Factory::create_glissando(m2_notes[0]), m2_notes[0], m3_notes[0]);
    auto *outgoing_bend = Factory::create_guitar_bend(m2_notes[1]);
    outgoing_bend->set_bend_type(GuitarBendType::BEND);
    add_line(outgoing_bend, m2_notes[1], m3_notes[1]);
    engrave::assign_missing_ids(master);

    std::vector<SourceHandle> disposed_handles{registry.enroll(*m2)};
    for (Note *n : m2_notes) {
        disposed_handles.push_back(registry.enroll(*n));
    }

    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(m2->eid()), {3, 4}})}));

    for (const SourceHandle &handle : disposed_handles) {
        EXPECT_EQ(registry.item_from_handle(handle), nullptr);
    }

    std::vector<Spanner *> live_lines;
    for (auto *obj : engrave::document_objects(master)) {
        if (obj->is_glissando() || obj->is_guitar_bend() || obj->is_note_line()) {
            live_lines.push_back(to_spanner(obj));
        }
    }
    ASSERT_EQ(live_lines.size(), 5u);

    size_t gliss_count = 0;
    size_t bend_count = 0;
    size_t noteline_count = 0;
    for (Spanner *sp : live_lines) {
        gliss_count += sp->is_glissando() ? 1u : 0u;
        bend_count += sp->is_guitar_bend() ? 1u : 0u;
        noteline_count += sp->is_note_line() ? 1u : 0u;
        ASSERT_TRUE(sp->start_element() && sp->start_element()->is_note());
        ASSERT_TRUE(sp->end_element() && sp->end_element()->is_note());
        Note *start = to_note(sp->start_element());
        Note *end = to_note(sp->end_element());
        EXPECT_TRUE(source_attached(*start));
        EXPECT_TRUE(source_attached(*end));
        EXPECT_TRUE(registry.handle_of(start).is_valid());
        EXPECT_TRUE(registry.handle_of(end).is_valid());
        EXPECT_EQ(sp->ownership_parent(), start);
        EXPECT_EQ(std::ranges::count(start->spanner_for(), sp), 1);
        EXPECT_EQ(std::ranges::count(end->spanner_back(), sp), 1);
        EXPECT_TRUE(end->chord()->ends_note_anchored_line());
        EXPECT_EQ(sp->tick(), start->tick());
        EXPECT_EQ(sp->tick2(), end->tick());
    }
    EXPECT_EQ(gliss_count, 2u);
    EXPECT_EQ(bend_count, 2u);
    EXPECT_EQ(noteline_count, 1u);

    for (Note *n : m1_notes) {
        ASSERT_EQ(n->spanner_for().size(), 1u);
    }
    EXPECT_EQ(to_note(m1_notes[0]->spanner_for().front()->end_element())->pitch(), 65);
    EXPECT_EQ(to_note(m1_notes[1]->spanner_for().front()->end_element())->pitch(), 67);
    EXPECT_EQ(to_note(m1_notes[2]->spanner_for().front()->end_element())->pitch(), 69);
    EXPECT_EQ(to_note(m1_notes[2]->spanner_for().front()->end_element())->tick(), Fraction(6, 4));
    for (Note *n : m3_notes) {
        ASSERT_EQ(n->spanner_back().size(), 1u);
    }
    EXPECT_EQ(to_note(m3_notes[0]->spanner_back().front()->start_element())->pitch(), 65);
    EXPECT_EQ(to_note(m3_notes[1]->spanner_back().front()->start_element())->pitch(), 67);

    auto rendered = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(rendered) << rendered.error().message.c_str();
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved);
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    ASSERT_TRUE((*reopened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST(Read, ScoreRangeWriteDiscardsCrossBoundaryNoteLinesWithDisposedStart) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>half</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2);

    Note *start_gliss = to_chord(m1->first(SegmentType::CHORD_REST)->element(0))->up_note();
    Note *start_bend = to_chord(m1->first(SegmentType::CHORD_REST)->next(SegmentType::CHORD_REST)->element(0))->up_note();
    Note *end_gliss = to_chord(m2->first(SegmentType::CHORD_REST)->element(0))->up_note();
    Note *end_bend = to_chord(m2->first(SegmentType::CHORD_REST)->next(SegmentType::CHORD_REST)->element(0))->up_note();

    auto *gliss = Factory::create_glissando(start_gliss);
    gliss->set_note_span(start_gliss, end_gliss);
    master.add_element(gliss);

    auto *bend = Factory::create_guitar_bend(start_bend);
    bend->set_bend_type(GuitarBendType::BEND);
    bend->set_note_span(start_bend, end_bend);
    master.add_element(bend);

    const SourceHandle m1_handle = registry.enroll(*m1);
    const SourceHandle m2_handle = registry.enroll(*m2);

    {
        Command cmd(master);
        ScoreRange range;
        range.read(m2->first(), nullptr);

        master.remove_measures(m1, m2, true);
        Measure *replacement = Factory::create_measure(&master);
        replacement->set_timesig(Fraction(4, 4));
        replacement->set_ticks(Fraction(4, 4));
        replacement->set_tick(Fraction(0, 1));
        MeasureBase *inserted[] = {replacement};
        mutate_insert_measures(&master, nullptr, inserted);
        ASSERT_TRUE(range.write(&master, Fraction(0, 1)));
        cmd.commit();
    }

    EXPECT_EQ(registry.item_from_handle(m1_handle), nullptr);
    EXPECT_EQ(registry.item_from_handle(m2_handle), nullptr);

    for (auto *obj : engrave::document_objects(master)) {
        EXPECT_FALSE(obj->is_glissando());
        EXPECT_FALSE(obj->is_guitar_bend());
        if (obj->is_note()) {
            Note *note = to_note(obj);
            EXPECT_TRUE(note->spanner_for().empty());
            EXPECT_TRUE(note->spanner_back().empty());
            EXPECT_FALSE(note->chord()->ends_note_anchored_line());
        }
    }
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCX}));
}

namespace {
// C4 D4 E4(half) | F4 G4 A4(half) | 4/4 B4(half) C5(half), one staff.
constexpr std::string_view note_line_rewrite_xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
</voice></Measure>
<Measure><voice>
<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord>
</voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

bool is_note_owned_line(const mu::engraving::EngravingObject *object) {
    return object->is_glissando() || object->is_guitar_bend() || object->is_note_line();
}

/// Every note-owned line that starts on a note or grace note of the score's chords.
std::vector<mu::engraving::Spanner *> live_note_lines(mu::engraving::Score &score) {
    using namespace mu::engraving;
    std::vector<Spanner *> lines;
    auto collect = [&](const Chord *chord) {
        for (const Note *note : chord->notes()) {
            for (Spanner *sp : note->spanner_for()) {
                if (is_note_owned_line(sp)) lines.push_back(sp);
            }
        }
    };
    for (Segment *s = score.first_segment(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        for (EngravingItem *e : s->elist()) {
            if (!e || !e->is_chord()) continue;
            for (const Chord *grace : to_chord(e)->grace_notes()) collect(grace);
            collect(to_chord(e));
        }
    }
    return lines;
}

/// A line whose old notes were deleted under it ends up parked on the score's dummy.
size_t parked_note_lines(mu::engraving::Score &score) {
    return static_cast<size_t>(std::ranges::count_if(score.dummy()->owned(), is_note_owned_line));
}

mu::engraving::Chord *chord_at(mu::engraving::Score &score, mu::engraving::Fraction tick, mu::engraving::track_idx_t track = 0) {
    mu::engraving::ChordRest *cr = score.find_cr(tick, track);
    return cr && cr->is_chord() && cr->tick() == tick ? mu::engraving::to_chord(cr) : nullptr;
}

void expect_line_on(const mu::engraving::Spanner *line, int start_pitch, mu::engraving::Fraction start_tick, int end_pitch,
                    mu::engraving::Fraction end_tick) {
    using namespace mu::engraving;
    ASSERT_TRUE(line->start_element() && line->start_element()->is_note());
    ASSERT_TRUE(line->end_element() && line->end_element()->is_note());
    const Note *start = to_note(line->start_element());
    const Note *end = to_note(line->end_element());
    EXPECT_EQ(start->pitch(), start_pitch);
    EXPECT_EQ(start->tick(), start_tick);
    EXPECT_EQ(end->pitch(), end_pitch);
    EXPECT_EQ(end->tick(), end_tick);
    EXPECT_EQ(line->ownership_parent(), start);
    EXPECT_EQ(std::ranges::count(start->spanner_for(), line), 1);
    EXPECT_EQ(std::ranges::count(end->spanner_back(), line), 1);
}
} // namespace

TEST(Read, TimeSigRewriteKeepsNoteLinesOnGeneratedTieContinuations) {
    using namespace mu::engraving;
    enum class Anchor { ENDS_ON_CONTINUATION, START_TO_CONTINUATION, GRACE_ON_CONTINUATION };
    for (const Anchor anchor : {Anchor::ENDS_ON_CONTINUATION, Anchor::START_TO_CONTINUATION, Anchor::GRACE_ON_CONTINUATION}) {
        // 4/4 joins the two halves of the split E4 back into one measure; in 5/8 the first half is split again at 5/8.
        for (const engrave::Fraction meter : {engrave::Fraction{4, 4}, engrave::Fraction{5, 8}}) {
            SCOPED_TRACE(loia::format("anchor {} meter {}/{}", static_cast<int>(anchor), meter.num, meter.den).c_str());
            auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
            ASSERT_TRUE(opened) << opened.error().message.c_str();
            auto &document = **opened;
            auto &master = master_of(document);

            // 3/4 splits E4 (2/4, a half) at the barline 3/4 into a quarter and a continuation tied by a generated tie.
            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
            Chord *c4 = chord_at(master, Fraction(0, 1));
            Chord *e4 = chord_at(master, Fraction(2, 4));
            Chord *continuation = chord_at(master, Fraction(3, 4));
            Chord *f4 = chord_at(master, Fraction(4, 4));
            ASSERT_TRUE(c4 && e4 && continuation && f4);
            ASSERT_EQ(continuation->up_note()->pitch(), 64);
            ASSERT_TRUE(continuation->up_note()->tie_back() && continuation->up_note()->tie_back()->generated());

            Note *grace_note = nullptr;
            if (anchor == Anchor::GRACE_ON_CONTINUATION) {
                Command cmd(master);
                master.set_grace_note(e4, 59, NoteType::ACCIACCATURA, Constants::division / 2);
                grace_note = master.set_grace_note(continuation, 62, NoteType::ACCIACCATURA, Constants::division / 2);
                cmd.commit();
                ASSERT_EQ(continuation->grace_notes().size(), 1u);
            }
            Spanner *line = nullptr;
            switch (anchor) {
                case Anchor::ENDS_ON_CONTINUATION:
                    line = Factory::create_glissando(c4->up_note());
                    line->set_note_span(c4->up_note(), continuation->up_note());
                    break;
                case Anchor::START_TO_CONTINUATION:
                    line = Factory::create_note_line(e4->up_note());
                    line->set_note_span(e4->up_note(), continuation->up_note());
                    break;
                case Anchor::GRACE_ON_CONTINUATION:
                    line = Factory::create_glissando(grace_note);
                    line->set_note_span(grace_note, f4->up_note());
                    break;
            }
            master.add_element(line);
            engrave::assign_missing_ids(master);

            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

            const auto lines = live_note_lines(master);
            ASSERT_EQ(lines.size(), 1u);
            const Fraction e4_last_part = meter == engrave::Fraction{5, 8} ? Fraction(5, 8) : Fraction(2, 4);
            switch (anchor) {
                case Anchor::ENDS_ON_CONTINUATION: expect_line_on(lines.front(), 60, Fraction(0, 1), 64, Fraction(3, 4)); break;
                case Anchor::START_TO_CONTINUATION: expect_line_on(lines.front(), 64, e4_last_part, 64, Fraction(3, 4)); break;
                case Anchor::GRACE_ON_CONTINUATION: {
                    expect_line_on(lines.front(), 62, Fraction(3, 4), 65, Fraction(4, 4));
                    const Note *start = to_note(lines.front()->start_element());
                    ASSERT_TRUE(start->chord()->is_grace());
                    const Chord *main = to_chord(start->chord()->ownership_parent());
                    EXPECT_EQ(main->tick(), Fraction(3, 4));
                    EXPECT_EQ(main->up_note()->pitch(), 64);
                    ASSERT_EQ(main->grace_notes().size(), 1u);
                    const Chord *e4_first = chord_at(master, Fraction(2, 4));
                    ASSERT_NE(e4_first, nullptr);
                    ASSERT_EQ(e4_first->grace_notes().size(), 1u);
                    EXPECT_EQ(e4_first->grace_notes().front()->up_note()->pitch(), 59);
                    break;
                }
            }
            const Chord *new_continuation = chord_at(master, Fraction(3, 4));
            ASSERT_NE(new_continuation, nullptr);
            ASSERT_NE(new_continuation->up_note()->tie_back(), nullptr);
            EXPECT_EQ(new_continuation->up_note()->tie_back()->start_note()->tick(), e4_last_part);
            EXPECT_EQ(parked_note_lines(master), 0u);
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        }
    }
}

TEST(Read, TimeSigRewriteStillJoinsUnanchoredGeneratedTieContinuations) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
    ASSERT_NE(chord_at(master, Fraction(3, 4)), nullptr);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));
    const Chord *e4 = chord_at(master, Fraction(2, 4));
    ASSERT_NE(e4, nullptr);
    EXPECT_EQ(e4->ticks(), Fraction(1, 2));
    EXPECT_EQ(e4->up_note()->tie_for(), nullptr);
    EXPECT_EQ(chord_at(master, Fraction(3, 4)), nullptr);
}

TEST(Read, TimeSigRewritesRetireInternalNoteOwnedLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    Note *c4 = chord_at(master, Fraction(0, 1))->up_note();
    Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
    Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
    Note *a4 = chord_at(master, Fraction(6, 4))->up_note();
    auto *note_line = Factory::create_note_line(c4);
    note_line->set_note_span(c4, d4);
    master.add_element(note_line);
    auto *gliss = Factory::create_glissando(g4);
    gliss->set_note_span(g4, a4);
    master.add_element(gliss);
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}, engrave::Fraction{2, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Spanner *line : live_note_lines(master)) old_lines.push_back(registry.enroll(*line));
        ASSERT_EQ(old_lines.size(), 2u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 2u);
        for (const Spanner *line : lines) {
            EXPECT_TRUE(registry.handle_of(line).is_valid());
            if (line->is_note_line()) {
                expect_line_on(line, 60, Fraction(0, 1), 62, Fraction(1, 4));
            } else {
                expect_line_on(line, 67, Fraction(5, 4), 69, Fraction(6, 4));
            }
        }
    }
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    ASSERT_TRUE(g_engine->open(*saved));
}

TEST(Read, RemoveMeasuresRetiresInternalAndCrossingNoteOwnedLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
    Note *f4 = chord_at(master, Fraction(4, 4))->up_note();
    Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
    auto *crossing = Factory::create_glissando(d4);
    crossing->set_note_span(d4, f4);
    master.add_element(crossing);
    auto *internal = Factory::create_guitar_bend(f4);
    internal->set_bend_type(GuitarBendType::BEND);
    internal->set_note_span(f4, g4);
    master.add_element(internal);
    engrave::assign_missing_ids(master);
    const SourceHandle crossing_handle = registry.enroll(*crossing);
    const SourceHandle internal_handle = registry.enroll(*internal);

    const auto second = engrave::from_engine(master.first_measure()->next_measure()->eid());
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::RemoveMeasures{second, second})}));

    EXPECT_EQ(registry.item_from_handle(crossing_handle), nullptr);
    EXPECT_EQ(registry.item_from_handle(internal_handle), nullptr);
    EXPECT_TRUE(live_note_lines(master).empty());
    EXPECT_TRUE(d4->spanner_for().empty());
    EXPECT_EQ(parked_note_lines(master), 0u);
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCX}));
}

TEST(Read, TimeSigRewritesKeepOneNoteLinePerLinkedStaff) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    {
        Command cmd(master);
        Staff *source = master.staff(0);
        Staff *linked = Factory::create_staff(source->part());
        linked->set_part(source->part());
        master.insert_staff_tracked(linked, 1, false);
        Excerpt::clone_staff(source, linked);
        cmd.commit();
    }
    ASSERT_EQ(master.nstaves(), 2u);
    {
        Command cmd(master);
        Note *f4 = chord_at(master, Fraction(4, 4))->up_note();
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        auto *gliss = Factory::create_glissando(f4);
        gliss->set_note_span(f4, g4);
        master.add_element_linked(gliss);
        cmd.commit();
    }
    ASSERT_EQ(live_note_lines(master).size(), 2u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Spanner *line : live_note_lines(master)) old_lines.push_back(registry.enroll(*line));

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 2u);
        loia::FlatSet<staff_idx_t> staves;
        for (const Spanner *line : lines) {
            expect_line_on(line, 65, Fraction(4, 4), 67, Fraction(5, 4));
            staves.insert(to_note(line->start_element())->staff_idx());
            EXPECT_EQ(to_note(line->end_element())->staff_idx(), to_note(line->start_element())->staff_idx());
            ASSERT_TRUE(line->has_links());
            EXPECT_EQ(line->link_count(), 2u);
        }
        const staff_idx_t expected_staves[] = {0, 1};
        EXPECT_EQ(staves, loia::FlatSet<staff_idx_t>::from_span(expected_staves));
    }
}

TEST(Read, TimeSigRewritesKeepOneNoteLinePerExcerpt) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);
    {
        Command cmd(master);
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        Note *a4 = chord_at(master, Fraction(6, 4))->up_note();
        auto *gliss = Factory::create_glissando(g4);
        gliss->set_note_span(g4, a4);
        master.add_element_linked(gliss);
        cmd.commit();
    }
    ASSERT_EQ(live_note_lines(master).size(), 1u);
    ASSERT_EQ(live_note_lines(*part).size(), 1u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Score *score : {static_cast<Score *>(&master), part}) {
            for (Spanner *line : live_note_lines(*score)) old_lines.push_back(registry.enroll(*line));
        }
        ASSERT_EQ(old_lines.size(), 2u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        const auto master_lines = live_note_lines(master);
        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(master_lines.size(), 1u);
        ASSERT_EQ(part_lines.size(), 1u);
        for (Score *score : {static_cast<Score *>(&master), part}) {
            EXPECT_EQ(parked_note_lines(*score), 0u);
            const Spanner *line = live_note_lines(*score).front();
            expect_line_on(line, 67, Fraction(5, 4), 69, Fraction(6, 4));
            EXPECT_EQ(line->score(), score);
            EXPECT_EQ(to_note(line->start_element())->score(), score);
        }
        ASSERT_TRUE(master_lines.front()->has_links());
        EXPECT_TRUE(master_lines.front()->is_linked(part_lines.front()));
    }
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCZ}));
}

TEST(Read, TimeSigRewritePreservesExcerptOnlyNoteOwnedLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);

    // Split E4 at 3/4 first so we also cover an excerpt-only line anchored on a generated-tie continuation.
    // Rewriting 8/4 into 3/4 produces three 3/4 measures (9/4), shifting the untouched 4/4 B4 measure to 9/4.
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
    {
        Command cmd(master);
        Chord *part_c4_chord = chord_at(*part, Fraction(0, 1));
        Chord *part_e4_cont_chord = chord_at(*part, Fraction(3, 4));
        Chord *part_a4_chord = chord_at(*part, Fraction(6, 4));
        Chord *part_b4_chord = chord_at(*part, Fraction(9, 4));
        ASSERT_TRUE(part_c4_chord && part_e4_cont_chord && part_a4_chord && part_b4_chord);
        Note *part_c4 = part_c4_chord->up_note();
        Note *part_e4_cont = part_e4_cont_chord->up_note();
        Note *part_a4 = part_a4_chord->up_note();
        Note *part_b4 = part_b4_chord->up_note();
        ASSERT_TRUE(part_e4_cont->tie_back() && part_e4_cont->tie_back()->generated());

        auto *internal = Factory::create_note_line(part_c4);
        internal->set_note_span(part_c4, part_e4_cont);
        part->add_element_linked(internal, false);

        auto *crossing = Factory::create_glissando(part_a4);
        crossing->set_note_span(part_a4, part_b4);
        part->add_element_linked(crossing, false);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);
    ASSERT_TRUE(live_note_lines(master).empty());
    ASSERT_EQ(live_note_lines(*part).size(), 2u);

    for (const engrave::Fraction meter : {engrave::Fraction{4, 4}, engrave::Fraction{2, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_part_lines;
        for (Spanner *line : live_note_lines(*part)) old_part_lines.push_back(registry.enroll(*line));
        ASSERT_EQ(old_part_lines.size(), 2u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_part_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_TRUE(live_note_lines(master).empty());
        EXPECT_EQ(parked_note_lines(master), 0u);
        EXPECT_EQ(parked_note_lines(*part), 0u);

        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(part_lines.size(), 2u);
        for (const Spanner *line : part_lines) {
            EXPECT_EQ(line->score(), part);
            EXPECT_FALSE(line->has_links());
            EXPECT_EQ(to_note(line->start_element())->score(), part);
            EXPECT_EQ(to_note(line->end_element())->score(), part);
            if (line->is_note_line()) {
                expect_line_on(line, 60, Fraction(0, 1), 64, Fraction(3, 4));
            } else {
                // Rewriting 9/4 into 4/4 pads to 12/4 (3/1), which is also an exact multiple of 2/4.
                expect_line_on(line, 69, Fraction(6, 4), 71, Fraction(3, 1));
            }
        }
    }

    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    auto reopened = g_engine->open(*saved);
    ASSERT_TRUE(reopened) << reopened.error().message.c_str();
    EXPECT_TRUE(live_note_lines(master_of(**reopened)).empty());
    ASSERT_EQ(master_of(**reopened).excerpts().size(), 1u);
    EXPECT_EQ(live_note_lines(*master_of(**reopened).excerpts().front()->excerpt_score()).size(), 2u);
}

TEST(Read, TimeSigRewritePreservesNonPrimaryLinkedStaffNoteLines) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();
    {
        Command cmd(master);
        Staff *source = master.staff(0);
        Staff *linked = Factory::create_staff(source->part());
        linked->set_part(source->part());
        master.insert_staff_tracked(linked, 1, false);
        Excerpt::clone_staff(source, linked);
        cmd.commit();
    }
    ASSERT_EQ(master.nstaves(), 2u);

    const track_idx_t secondary_track = staff2track(1);
    {
        Command cmd(master);
        Note *c4_secondary = chord_at(master, Fraction(0, 1), secondary_track)->up_note();
        Note *d4_secondary = chord_at(master, Fraction(1, 4), secondary_track)->up_note();
        Note *f4_secondary = chord_at(master, Fraction(4, 4), secondary_track)->up_note();
        Note *g4_secondary = chord_at(master, Fraction(5, 4), secondary_track)->up_note();
        ASSERT_TRUE(c4_secondary && d4_secondary && f4_secondary && g4_secondary);

        auto *secondary_only = Factory::create_note_line(c4_secondary);
        secondary_only->set_note_span(c4_secondary, d4_secondary);
        master.add_element_linked(secondary_only, false);

        auto *linked_from_secondary = Factory::create_glissando(f4_secondary);
        linked_from_secondary->set_note_span(f4_secondary, g4_secondary);
        master.add_element_linked(linked_from_secondary, true);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);
    ASSERT_EQ(live_note_lines(master).size(), 3u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}, engrave::Fraction{2, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Spanner *line : live_note_lines(master)) old_lines.push_back(registry.enroll(*line));
        ASSERT_EQ(old_lines.size(), 3u);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 3u);

        size_t note_line_count = 0;
        loia::HashSet<staff_idx_t> gliss_staves;
        for (const Spanner *line : lines) {
            const staff_idx_t st_idx = to_note(line->start_element())->staff_idx();
            EXPECT_EQ(to_note(line->end_element())->staff_idx(), st_idx);
            if (line->is_note_line()) {
                ++note_line_count;
                EXPECT_EQ(st_idx, 1u);
                EXPECT_FALSE(line->has_links());
                expect_line_on(line, 60, Fraction(0, 1), 62, Fraction(1, 4));
            } else {
                gliss_staves.insert(st_idx);
                ASSERT_TRUE(line->has_links());
                EXPECT_EQ(line->link_count(), 2u);
                expect_line_on(line, 65, Fraction(4, 4), 67, Fraction(5, 4));
            }
        }
        EXPECT_EQ(note_line_count, 1u);
        EXPECT_EQ(gliss_staves.size(), 2u);
        EXPECT_TRUE(gliss_staves.contains(0));
        EXPECT_TRUE(gliss_staves.contains(1));
    }
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_TRUE(document.export_score({.format = engrave::Format::MSCX}));
}

TEST(Read, TimeSigRewriteKeepsPrimaryNoteLineUnlinked) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    {
        Command cmd(master);
        Staff *staff = master.staff(0);
        Staff *linked = Factory::create_staff(staff->part());
        master.insert_staff_tracked(linked, 1, false);
        Excerpt::clone_staff(staff, linked);
        cmd.commit();
    }
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *excerpt = master.excerpts().front()->excerpt_score();
    {
        Command cmd(master);
        auto *start = chord_at(master, Fraction(0, 1))->up_note();
        auto *end = chord_at(master, Fraction(1, 4))->up_note();
        auto *line = Factory::create_note_line(start);
        line->set_note_span(start, end);
        master.add_element_linked(line, false);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
    const auto lines = live_note_lines(master);
    ASSERT_EQ(lines.size(), 1u);
    expect_line_on(lines.front(), 60, Fraction(0, 1), 62, Fraction(1, 4));
    EXPECT_EQ(lines.front()->staff_idx(), 0u);
    EXPECT_FALSE(lines.front()->has_links());
    EXPECT_TRUE(live_note_lines(*excerpt).empty());
}

TEST(Read, TimeSigRewriteUsesLinkedNoteIdentityAcrossTabOrder) {
    using namespace mu::engraving;
    std::string xml(note_line_rewrite_xml);
    for (const auto &[pitch, tpc, added_pitch, added_tpc] : {std::array{60, 14, 64, 18}, std::array{62, 16, 65, 13}}) {
        const auto needle = to_std_string(loia::format("<Note><pitch>{}</pitch><tpc>{}</tpc></Note>", pitch, tpc));
        xml.replace(xml.find(needle), needle.size(),
                    loia::format("<Note><pitch>{}</pitch><tpc>{}</tpc><string>1</string><fret>1</fret></Note>"
                                 "<Note><pitch>{}</pitch><tpc>{}</tpc><string>2</string><fret>9</fret></Note>",
                                 pitch, tpc, added_pitch, added_tpc)
                        .c_str());
    }
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    {
        Command cmd(master);
        auto *standard = master.staff(0);
        auto *tab = Factory::create_staff(standard->part());
        tab->set_staff_type(Fraction(0, 1), *StaffType::get_default_preset(StaffGroup::TAB));
        master.insert_staff_tracked(tab, 1, false);
        Excerpt::clone_staff(standard, tab);
        auto *start = chord_at(master, Fraction(0, 1))->notes().front();
        auto *end = chord_at(master, Fraction(1, 4))->notes().front();
        ASSERT_EQ(start->pitch(), 60);
        ASSERT_EQ(end->pitch(), 62);
        auto *tab_start = to_note(start->find_linked_in_staff(tab));
        auto *tab_end = to_note(end->find_linked_in_staff(tab));
        ASSERT_TRUE(tab_start && tab_end);
        std::ranges::sort(tab_start->chord()->mut_note_ids(), std::greater{}, [&](NoteId id) { return master.resolve(id)->string(); });
        std::ranges::sort(tab_end->chord()->mut_note_ids(), std::greater{}, [&](NoteId id) { return master.resolve(id)->string(); });
        ASSERT_EQ(tab_start->chord()->notes().back(), tab_start);
        ASSERT_EQ(tab_end->chord()->notes().back(), tab_end);
        auto *line = Factory::create_note_line(start);
        line->set_note_span(start, end);
        master.add_element_linked(line);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);
    ASSERT_EQ(live_note_lines(master).size(), 2u);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));
        auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 2u);
        if (lines.front()->staff_idx() != 0) std::swap(lines.front(), lines.back());
        for (auto *line : lines) expect_line_on(line, 60, Fraction(0, 1), 62, Fraction(1, 4));
        ASSERT_TRUE(lines.front()->has_links());
        EXPECT_TRUE(lines.front()->is_linked(lines.back()));
        EXPECT_EQ(lines.front()->start_element()->find_linked_in_staff(master.staff(1)), lines.back()->start_element());
        EXPECT_EQ(lines.front()->end_element()->find_linked_in_staff(master.staff(1)), lines.back()->end_element());
    }
}

static void expect_time_sig_rewrite_preserves_excerpt_grace_ties(bool with_line) {
    using namespace mu::engraving;
    std::string xml(note_line_rewrite_xml);
    for (const auto original : {std::string_view("<pitch>60</pitch><tpc>14</tpc>"), std::string_view("<pitch>71</pitch><tpc>19</tpc>")}) {
        xml.replace(xml.find(original), original.size(), "<pitch>61</pitch><tpc>21</tpc>");
    }
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    auto *excerpt = master.excerpts().front()->excerpt_score();
    auto *outside = chord_at(*excerpt, Fraction(2, 1))->up_note();
    const auto outside_handle = master.eid_register()->enroll(*outside);
    {
        Command cmd(master);
        auto *main = chord_at(*excerpt, Fraction(1, 4));
        auto *grace = Factory::create_chord(excerpt->dummy());
        grace->set_ownership_parent(main);
        grace->set_track(main->track());
        grace->set_note_type(NoteType::ACCIACCATURA);
        grace->set_duration_type(TDuration(DurationType::V_EIGHTH));
        auto *note = Factory::create_note(grace);
        note->set_pitch(61);
        note->set_tpc1(21);
        note->set_tpc2(21);
        grace->add(note);
        excerpt->add_element_linked(grace, false);
        if (with_line) {
            auto *line = Factory::create_note_line(note);
            line->set_note_span(note, chord_at(*excerpt, Fraction(1, 2))->up_note());
            excerpt->add_element_linked(line, false);
        }
        auto add_tie = [&](Note *start, Note *end) {
            auto *tie = Factory::create_tie(start);
            tie->set_start_note(start);
            tie->set_end_note(end);
            tie->set_track(start->track());
            tie->set_track2(end->track());
            excerpt->add_element_tracked(tie);
        };
        add_tie(chord_at(*excerpt, Fraction(0, 1))->up_note(), note);
        add_tie(note, outside);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}, engrave::Fraction{2, 4}}) {
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));
        EXPECT_TRUE(live_note_lines(master).empty());
        EXPECT_TRUE(chord_at(master, Fraction(1, 4))->grace_notes().empty());
        const auto &graces = chord_at(*excerpt, Fraction(1, 4))->grace_notes();
        ASSERT_EQ(graces.size(), 1u);
        EXPECT_FALSE(graces.front()->has_links());
        EXPECT_EQ(graces.front()->note_type(), NoteType::ACCIACCATURA);
        const auto lines = live_note_lines(*excerpt);
        ASSERT_EQ(lines.size(), with_line ? 1u : 0u);
        if (with_line) {
            EXPECT_EQ(lines.front()->start_element(), graces.front()->up_note());
            EXPECT_EQ(lines.front()->end_element(), chord_at(*excerpt, Fraction(1, 2))->up_note());
            EXPECT_FALSE(lines.front()->has_links());
        }
        EXPECT_EQ(graces.front()->up_note()->pitch(), 61);
        auto *grace_note = graces.front()->up_note();
        auto *before = chord_at(*excerpt, Fraction(0, 1))->up_note();
        auto *after = chord_at(*excerpt, excerpt->last_measure()->tick())->up_note();
        EXPECT_EQ(master.eid_register()->item_from_handle(outside_handle), after);
        ASSERT_NE(grace_note->tie_back(), nullptr);
        ASSERT_NE(grace_note->tie_for(), nullptr);
        EXPECT_EQ(before->tie_for(), grace_note->tie_back());
        EXPECT_EQ(after->tie_back(), grace_note->tie_for());
        EXPECT_EQ(grace_note->tie_back()->start_note(), before);
        EXPECT_EQ(grace_note->tie_back()->end_note(), grace_note);
        EXPECT_EQ(grace_note->tie_for()->start_note(), grace_note);
        EXPECT_EQ(grace_note->tie_for()->end_note(), after);
    }
}

TEST(Read, TimeSigRewriteRestoresExcerptOnlyGraceBeforeItsLine) { expect_time_sig_rewrite_preserves_excerpt_grace_ties(true); }

TEST(Read, TimeSigRewriteRestoresExcerptOnlyGraceWithTiesAndNoLine) { expect_time_sig_rewrite_preserves_excerpt_grace_ties(false); }

TEST(Read, TimeSigRewriteKeepsTieIntoAfterGraceOnLastFragment) {
    using namespace mu::engraving;
    for (bool linked : {false, true}) {
        SCOPED_TRACE(linked);
        auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        const Fraction start_tick(1, 2);
        if (linked) {
            auto *main = chord_at(master, start_tick);
            add_test_grace(main, NoteType::ACCIACCATURA);
            auto *after = add_test_grace(main, NoteType::GRACE8_AFTER)->up_note();
            Command cmd(master);
            auto *tie = Factory::create_tie(main->up_note());
            tie->set_start_note(main->up_note());
            tie->set_end_note(after);
            tie->set_track(main->track());
            tie->set_track2(after->track());
            master.add_element_tracked(tie);
            auto *line = Factory::create_note_line(after);
            line->set_note_span(after, chord_at(master, Fraction(1, 1))->up_note());
            master.add_element_linked(line, false);
            cmd.commit();
        }
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
        ASSERT_EQ(master.excerpts().size(), 1u);
        auto *excerpt = master.excerpts().front()->excerpt_score();
        if (!linked) {
            auto *main = chord_at(*excerpt, start_tick);
            add_test_grace(main, NoteType::ACCIACCATURA);
            auto *after = add_test_grace(main, NoteType::GRACE8_AFTER)->up_note();
            Command cmd(master);
            auto *tie = Factory::create_tie(main->up_note());
            tie->set_start_note(main->up_note());
            tie->set_end_note(after);
            tie->set_track(main->track());
            tie->set_track2(after->track());
            excerpt->add_element_tracked(tie);
            cmd.commit();
        }
        engrave::assign_missing_ids(master);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
        const Fraction split_tick(3, 4);
        for (Score *score : {static_cast<Score *>(&master), excerpt}) {
            auto *first = chord_at(*score, start_tick);
            auto *last = chord_at(*score, split_tick);
            ASSERT_NE(first, nullptr);
            ASSERT_NE(last, nullptr);
            ASSERT_TRUE(first->grace_notes_after().empty());
            ASSERT_TRUE(last->grace_notes_before().empty());

            auto *first_note = first->up_note();
            auto *last_note = last->up_note();
            ASSERT_NE(first_note->tie_for(), nullptr);
            EXPECT_EQ(first_note->tie_for()->end_note(), last_note);
            EXPECT_EQ(last_note->tie_back(), first_note->tie_for());
            if (!linked && score == &master) {
                EXPECT_TRUE(first->grace_notes_before().empty());
                EXPECT_TRUE(last->grace_notes_after().empty());
                EXPECT_EQ(last_note->tie_for(), nullptr);
                continue;
            }

            ASSERT_EQ(first->grace_notes_before().size(), 1u);
            ASSERT_EQ(last->grace_notes_after().size(), 1u);
            auto *after = last->grace_notes_after().front()->up_note();
            ASSERT_NE(last_note->tie_for(), nullptr);
            EXPECT_EQ(last_note->tie_for()->start_note(), last_note);
            EXPECT_EQ(last_note->tie_for()->end_note(), after);
            EXPECT_EQ(after->tie_back(), last_note->tie_for());
        }
        if (linked) {
            const auto lines = live_note_lines(master);
            ASSERT_EQ(lines.size(), 1u);
            EXPECT_EQ(lines.front()->start_element(), chord_at(master, split_tick)->grace_notes_after().front()->up_note());
            EXPECT_EQ(lines.front()->end_element(), chord_at(master, Fraction(1, 1))->up_note());
        }
    }
}

TEST(Read, TimeSigRewritePreservesExcerptUnlinkedLineOverrides) {
    using namespace mu::engraving;
    auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);

    const PointF part_gliss_offset = PointF(1.25, -2.5) * part->style().spatium();
    const PointF part_seg_off2 = PointF(0.75, 1.5) * part->style().spatium();
    const PointF part_bend_vertex = PointF(0.5, -1.0) * part->style().spatium();
    const Color part_bend_color(35, 110, 180);
    const Color part_noteline_color(200, 40, 60);
    const Spatium part_noteline_width(0.35);
    const AuthoredChildKey seg_key{AuthoredChildRole::SPANNER_SEGMENT, 0};

    {
        Command cmd(master);
        Note *c4 = chord_at(master, Fraction(0, 1))->up_note();
        Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        Note *a4 = chord_at(master, Fraction(6, 4))->up_note();

        auto *gliss = Factory::create_glissando(c4);
        gliss->set_note_span(c4, d4);
        master.add_element_linked(gliss);

        auto *note_line = Factory::create_note_line(g4);
        note_line->set_note_span(g4, a4);
        master.add_element_linked(note_line);

        auto *bend = Factory::create_guitar_bend(d4);
        bend->set_bend_type(GuitarBendType::BEND);
        bend->set_note_span(d4, chord_at(master, Fraction(1, 2))->up_note());
        master.add_element_linked(bend);

        Spanner *part_bend = to_spanner(bend->find_linked_in_score(part));
        ASSERT_NE(part_bend, nullptr);
        part_bend->change_property(Pid::COLOR, PropertyValue::from_value(part_bend_color), PropertyFlags::NOSTYLE);
        part_bend->change_property(Pid::VISIBLE, false, PropertyFlags::NOSTYLE);
        ASSERT_TRUE(set_child_override(*part_bend, seg_key, Pid::BEND_VERTEX_OFF, part_bend_vertex, PropertyFlags::UNSTYLED));

        Spanner *part_gliss = to_spanner(gliss->find_linked_in_score(part));
        Spanner *part_note_line = to_spanner(note_line->find_linked_in_score(part));
        ASSERT_TRUE(part_gliss && part_note_line);

        // Unlink position on part_gliss (leaving appearance linked to master), plus a segment-level override.
        part_gliss->change_property(Pid::OFFSET, part_gliss_offset, PropertyFlags::UNSTYLED);
        ASSERT_TRUE(set_child_override(*part_gliss, seg_key, Pid::OFFSET2, part_seg_off2, PropertyFlags::NOSTYLE));

        // Unlink appearance + PropertyFlags::UNSTYLED on part_note_line (leaving position linked to master).
        part_note_line->change_property(Pid::COLOR, PropertyValue::from_value(part_noteline_color), PropertyFlags::UNSTYLED);
        part_note_line->change_property(Pid::LINE_WIDTH, part_noteline_width, PropertyFlags::UNSTYLED);
        part_note_line->change_property(Pid::VISIBLE, false, PropertyFlags::NOSTYLE);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        const auto master_lines = live_note_lines(master);
        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(master_lines.size(), 3u);
        ASSERT_EQ(part_lines.size(), 3u);

        auto find_by_type = [](const std::vector<Spanner *> &lines, ElementType type) -> Spanner * {
            auto it = std::ranges::find_if(lines, [type](const Spanner *sp) { return sp->type() == type; });
            return it != lines.end() ? *it : nullptr;
        };

        Glissando *m_gliss = to_glissando(find_by_type(master_lines, ElementType::GLISSANDO));
        Glissando *p_gliss = to_glissando(find_by_type(part_lines, ElementType::GLISSANDO));
        NoteLine *m_nl = to_note_line(find_by_type(master_lines, ElementType::NOTELINE));
        NoteLine *p_nl = to_note_line(find_by_type(part_lines, ElementType::NOTELINE));
        auto *m_bend = find_by_type(master_lines, ElementType::GUITAR_BEND);
        auto *p_bend = find_by_type(part_lines, ElementType::GUITAR_BEND);
        ASSERT_TRUE(m_gliss && p_gliss && m_nl && p_nl && m_bend && p_bend);
        ASSERT_TRUE(m_bend->has_links());
        EXPECT_TRUE(m_bend->is_linked(p_bend));
        EXPECT_TRUE(m_bend->visible());
        EXPECT_NE(m_bend->get_property(Pid::COLOR).value<Color>(), part_bend_color);
        EXPECT_FALSE(p_bend->visible());
        EXPECT_EQ(p_bend->get_property(Pid::COLOR).value<Color>(), part_bend_color);
        const auto *bend_override = authored_override_table(p_bend)->find(seg_key, Pid::BEND_VERTEX_OFF);
        ASSERT_NE(bend_override, nullptr);
        EXPECT_EQ(bend_override->flags, PropertyFlags::UNSTYLED);
        EXPECT_EQ(child_override(*p_bend, seg_key, Pid::BEND_VERTEX_OFF)->value<PointF>(), part_bend_vertex);
        EXPECT_FALSE(child_override(*m_bend, seg_key, Pid::BEND_VERTEX_OFF).has_value());
        EXPECT_FALSE(p_bend->is_appearance_linked_to_master());

        ASSERT_TRUE(m_gliss->has_links());
        EXPECT_TRUE(m_gliss->is_linked(p_gliss));
        EXPECT_EQ(m_gliss->offset(), PointF());
        EXPECT_EQ(p_gliss->offset(), part_gliss_offset);
        EXPECT_FALSE(p_gliss->is_position_linked_to_master());
        EXPECT_TRUE(p_gliss->is_appearance_linked_to_master());
        ASSERT_TRUE(child_override(*p_gliss, seg_key, Pid::OFFSET2).has_value());
        EXPECT_EQ(child_override(*p_gliss, seg_key, Pid::OFFSET2)->value<PointF>(), part_seg_off2);
        EXPECT_FALSE(child_override(*m_gliss, seg_key, Pid::OFFSET2).has_value());

        ASSERT_TRUE(m_nl->has_links());
        EXPECT_TRUE(m_nl->is_linked(p_nl));
        EXPECT_TRUE(m_nl->visible());
        EXPECT_EQ(m_nl->property_flags(Pid::LINE_WIDTH), PropertyFlags::STYLED);
        EXPECT_NE(m_nl->get_property(Pid::COLOR).value<Color>(), part_noteline_color);
        EXPECT_FALSE(p_nl->visible());
        EXPECT_EQ(p_nl->get_property(Pid::COLOR).value<Color>(), part_noteline_color);
        EXPECT_EQ(p_nl->line_width(), part_noteline_width);
        EXPECT_EQ(p_nl->property_flags(Pid::LINE_WIDTH), PropertyFlags::UNSTYLED);
        EXPECT_FALSE(p_nl->is_appearance_linked_to_master());
        EXPECT_TRUE(p_nl->is_position_linked_to_master());
    }

    // Verify still-linked property groups propagate from master without clobbering unlinked overrides.
    const auto master_lines = live_note_lines(master);
    const auto part_lines = live_note_lines(*part);
    Spanner *m_gliss = *std::ranges::find_if(master_lines, [](const Spanner *sp) { return sp->is_glissando(); });
    Spanner *p_gliss = *std::ranges::find_if(part_lines, [](const Spanner *sp) { return sp->is_glissando(); });
    Spanner *m_nl = *std::ranges::find_if(master_lines, [](const Spanner *sp) { return sp->is_note_line(); });
    Spanner *p_nl = *std::ranges::find_if(part_lines, [](const Spanner *sp) { return sp->is_note_line(); });

    const Color master_gliss_color(20, 120, 220);
    const PointF master_nl_offset = PointF(-0.5, 1.0) * master.style().spatium();
    {
        Command cmd(master);
        m_gliss->change_property(Pid::COLOR, PropertyValue::from_value(master_gliss_color), PropertyFlags::UNSTYLED);
        m_nl->change_property(Pid::OFFSET, master_nl_offset, PropertyFlags::UNSTYLED);
        cmd.commit();
    }
    EXPECT_EQ(p_gliss->get_property(Pid::COLOR).value<Color>(), master_gliss_color);
    EXPECT_EQ(p_gliss->offset(), part_gliss_offset);
    EXPECT_EQ(p_nl->offset(), master_nl_offset);
    EXPECT_EQ(p_nl->get_property(Pid::COLOR).value<Color>(), part_noteline_color);
    EXPECT_FALSE(p_nl->visible());
    EXPECT_EQ(p_nl->property_flags(Pid::LINE_WIDTH), PropertyFlags::UNSTYLED);

    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved) << saved.error().message.c_str();
    ASSERT_TRUE(g_engine->open(*saved));
}

namespace {
// 4/4 measure 1 holds a 3:2 half-note triplet [C4 (0), E4 (1/3), G4 (2/3)]; measure 2 has an explicit 4/4 TimeSig.
constexpr std::string_view split_tuplet_xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar"><trackName>Guitar</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>half</baseNote></Tuplet>
<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<endTuplet/>
</voice></Measure>
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>71</pitch><tpc>19</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure>
</Staff></Score></museScore>)";

bool split_tuplet_into_two_four(mu::engraving::MasterScore &master) {
    using namespace mu::engraving;
    Command cmd(master);
    Measure *m1 = master.first_measure();
    Segment *old_ts = m1->find_segment(SegmentType::TIME_SIG, Fraction(0, 1));
    if (old_ts) master.remove_element_linked(old_ts);
    if (!EditTimeSig::rewrite_measures(&master, m1, m1, Fraction(2, 4), muse::nidx)) return false;
    Measure *new_m1 = master.first_measure();
    Segment *ts_seg = new_m1->ensure_segment(SegmentType::TIME_SIG, Fraction(0, 1));
    TimeSig *ts = Factory::create_time_sig(ts_seg);
    ts->set_sig(Fraction(2, 4));
    ts->set_track(0);
    master.add_element_linked(ts);
    cmd.commit();
    engrave::assign_missing_ids(master);
    return true;
}
} // namespace

TEST(Read, TimeSigRewriteKeepsAfterGraceBeforeGeneratedTieContinuation) {
    using namespace mu::engraving;
    auto add_after_grace = [](Chord *main) {
        auto *grace = Factory::create_chord(main->score()->dummy());
        grace->set_track(main->track());
        grace->set_note_type(NoteType::GRACE8_AFTER);
        grace->set_duration_type(DurationType::V_EIGHTH);
        grace->set_ticks(Fraction(1, 8));
        auto *note = Factory::create_note(grace);
        note->set_pitch(65);
        note->set_tpc1(13);
        note->set_tpc2(13);
        grace->add(note);
        main->add(grace);
    };
    for (const bool in_tuplet : {false, true}) {
        for (const bool linked : {false, true}) {
            SCOPED_TRACE(loia::format("tuplet {} linked {}", in_tuplet, linked).c_str());
            auto opened = g_engine->open(as_bytes(in_tuplet ? split_tuplet_xml : note_line_rewrite_xml));
            ASSERT_TRUE(opened) << opened.error().message.c_str();
            auto &document = **opened;
            auto &master = master_of(document);
            if (in_tuplet) {
                ASSERT_TRUE(split_tuplet_into_two_four(master));
            } else {
                ASSERT_TRUE(document.edit(
                    {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
            }

            const Fraction start_tick = in_tuplet ? Fraction(1, 3) : Fraction(1, 2);
            const Fraction continuation_tick = in_tuplet ? Fraction(1, 2) : Fraction(3, 4);
            auto *first = chord_at(master, start_tick);
            auto *continuation = chord_at(master, continuation_tick);
            ASSERT_TRUE(first && continuation);
            const auto *tie = continuation->up_note()->tie_back();
            ASSERT_TRUE(tie && tie->generated());
            ASSERT_EQ(tie->start_note(), first->up_note());
            if (in_tuplet) {
                ASSERT_TRUE(continuation->tuplet() && continuation->tuplet()->generated());
            }
            if (linked) add_after_grace(first);

            ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
                engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
            ASSERT_EQ(master.excerpts().size(), 1u);
            auto *excerpt = master.excerpts().front()->excerpt_score();
            auto *excerpt_first = chord_at(*excerpt, start_tick);
            ASSERT_NE(excerpt_first, nullptr);
            if (linked) {
                ASSERT_EQ(excerpt_first->grace_notes_after().size(), 1u);
                ASSERT_TRUE(first->grace_notes_after().front()->is_linked(excerpt_first->grace_notes_after().front()));
            } else {
                ASSERT_TRUE(first->grace_notes_after().empty());
                add_after_grace(excerpt_first);
            }
            engrave::assign_missing_ids(master);

            ASSERT_TRUE(document.edit(
                {loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));

            for (Score *score : {static_cast<Score *>(&master), excerpt}) {
                SCOPED_TRACE(score == &master ? "master" : "excerpt");
                const auto *rewritten_first = chord_at(*score, start_tick);
                const auto *rewritten_continuation = chord_at(*score, continuation_tick);
                ASSERT_NE(rewritten_first, nullptr);
                const bool expect_grace = linked || score == excerpt;
                ASSERT_EQ(rewritten_first->grace_notes_after().size(), expect_grace ? 1u : 0u);
                if (expect_grace) {
                    const auto *grace = rewritten_first->grace_notes_after().front();
                    EXPECT_EQ(grace->ownership_parent(), rewritten_first);
                    EXPECT_EQ(grace->tick(), start_tick);
                    EXPECT_EQ(grace->up_note()->pitch(), 65);
                }
                EXPECT_EQ(rewritten_first->end_tick(), continuation_tick);
                ASSERT_NE(rewritten_continuation, nullptr);
                EXPECT_TRUE(rewritten_continuation->grace_notes_after().empty());

                const auto *start = rewritten_first->up_note();
                const auto *end = rewritten_continuation->up_note();
                const auto *rewritten_tie = start->tie_for();
                ASSERT_NE(rewritten_tie, nullptr);
                EXPECT_EQ(rewritten_tie->start_note(), start);
                EXPECT_EQ(rewritten_tie->end_note(), end);
                EXPECT_EQ(end->tie_back(), rewritten_tie);
            }
        }
    }
}

TEST(Read, TimeSigRewriteKeepsNoteLinesOnSplitTupletContinuations) {
    using namespace mu::engraving;

    // Baseline: without an anchored line or grace note, recombining the split generated tuplet absorbs the continuation.
    {
        auto opened = g_engine->open(as_bytes(split_tuplet_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(split_tuplet_into_two_four(master));
        Chord *cont = chord_at(master, Fraction(1, 2));
        ASSERT_NE(cont, nullptr);
        ASSERT_TRUE(cont->tuplet() && cont->tuplet()->generated());
        ASSERT_TRUE(cont->up_note()->tie_back() && cont->up_note()->tie_back()->generated());

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));
        const Chord *c4 = chord_at(master, Fraction(0, 1));
        const Chord *e4 = chord_at(master, Fraction(1, 3));
        const Chord *g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(c4 && e4 && g4);
        EXPECT_EQ(c4->up_note()->pitch(), 60);
        EXPECT_EQ(e4->up_note()->pitch(), 64);
        EXPECT_EQ(e4->ticks(), Fraction(1, 2));
        EXPECT_EQ(e4->up_note()->tie_for(), nullptr);
        EXPECT_EQ(g4->up_note()->pitch(), 67);
        EXPECT_EQ(chord_at(master, Fraction(1, 2)), nullptr);
    }

    enum class Anchor { ENDS_ON_CONTINUATION, START_TO_CONTINUATION, GRACE_ON_CONTINUATION };
    for (const Anchor anchor : {Anchor::ENDS_ON_CONTINUATION, Anchor::START_TO_CONTINUATION, Anchor::GRACE_ON_CONTINUATION}) {
        SCOPED_TRACE(static_cast<int>(anchor));
        auto opened = g_engine->open(as_bytes(split_tuplet_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(split_tuplet_into_two_four(master));

        Chord *c4 = chord_at(master, Fraction(0, 1));
        Chord *e4_first = chord_at(master, Fraction(1, 3));
        Chord *continuation = chord_at(master, Fraction(1, 2));
        Chord *g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(c4 && e4_first && continuation && g4);
        ASSERT_TRUE(continuation->tuplet() && continuation->tuplet()->generated());
        ASSERT_TRUE(continuation->up_note()->tie_back() && continuation->up_note()->tie_back()->generated());

        Note *grace_note = nullptr;
        if (anchor == Anchor::GRACE_ON_CONTINUATION) {
            Command cmd(master);
            master.set_grace_note(e4_first, 59, NoteType::ACCIACCATURA, Constants::division / 2);
            grace_note = master.set_grace_note(continuation, 62, NoteType::ACCIACCATURA, Constants::division / 2);
            cmd.commit();
            ASSERT_EQ(continuation->grace_notes().size(), 1u);
        }

        Spanner *line = nullptr;
        switch (anchor) {
            case Anchor::ENDS_ON_CONTINUATION:
                line = Factory::create_glissando(c4->up_note());
                line->set_note_span(c4->up_note(), continuation->up_note());
                break;
            case Anchor::START_TO_CONTINUATION:
                line = Factory::create_note_line(e4_first->up_note());
                line->set_note_span(e4_first->up_note(), continuation->up_note());
                break;
            case Anchor::GRACE_ON_CONTINUATION:
                line = Factory::create_glissando(grace_note);
                line->set_note_span(grace_note, g4->up_note());
                break;
        }
        master.add_element(line);
        engrave::assign_missing_ids(master);

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));

        const Chord *new_c4 = chord_at(master, Fraction(0, 1));
        const Chord *new_e4_first = chord_at(master, Fraction(1, 3));
        const Chord *new_continuation = chord_at(master, Fraction(1, 2));
        const Chord *new_g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(new_c4 && new_e4_first && new_continuation && new_g4);
        ASSERT_NE(new_continuation->tuplet(), nullptr);
        EXPECT_EQ(new_continuation->tuplet(), new_e4_first->tuplet());
        EXPECT_EQ(new_continuation->tuplet()->elements().size(), 4u);
        ASSERT_NE(new_continuation->up_note()->tie_back(), nullptr);
        EXPECT_EQ(new_continuation->up_note()->tie_back()->start_note(), new_e4_first->up_note());

        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 1u);
        switch (anchor) {
            case Anchor::ENDS_ON_CONTINUATION: expect_line_on(lines.front(), 60, Fraction(0, 1), 64, Fraction(1, 2)); break;
            case Anchor::START_TO_CONTINUATION: expect_line_on(lines.front(), 64, Fraction(1, 3), 64, Fraction(1, 2)); break;
            case Anchor::GRACE_ON_CONTINUATION: {
                expect_line_on(lines.front(), 62, Fraction(1, 2), 67, Fraction(2, 3));
                const Note *start = to_note(lines.front()->start_element());
                ASSERT_TRUE(start->chord()->is_grace());
                EXPECT_EQ(start->chord()->ownership_parent(), new_continuation);
                ASSERT_EQ(new_e4_first->grace_notes().size(), 1u);
                EXPECT_EQ(new_e4_first->grace_notes().front()->up_note()->pitch(), 59);
                ASSERT_EQ(new_continuation->grace_notes().size(), 1u);
                EXPECT_EQ(new_continuation->grace_notes().front()->up_note()->pitch(), 62);
                break;
            }
        }
        EXPECT_EQ(parked_note_lines(master), 0u);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST(Read, TupletAddDoesNotDuplicateExistingElement) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName><instrumentId>keyboard.piano</instrumentId></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>quarter</baseNote></Tuplet>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Rest><durationType>eighth</durationType></Rest>
<Rest><durationType>eighth</durationType></Rest>
<endTuplet/>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Rest><durationType>quarter</durationType></Rest>
<endTuplet/>
<Rest><durationType>half</durationType></Rest>
</voice></Measure></Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    EXPECT_TRUE(master.shared_parts().empty());

    auto *first_chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_NE(first_chord, nullptr);
    Tuplet *inner = first_chord->tuplet();
    ASSERT_NE(inner, nullptr);
    Tuplet *outer = inner->tuplet();
    ASSERT_NE(outer, nullptr);
    ASSERT_EQ(outer->elements().size(), 3u);
    ASSERT_EQ(inner->elements().size(), 3u);

    const auto expected_outer = outer->elements();
    const auto expected_inner = inner->elements();
#ifdef NDEBUG
    for (DurationElement *el : expected_outer) {
        outer->add(el);
    }
    inner->add(first_chord);
    EXPECT_EQ(outer->elements(), expected_outer);
    EXPECT_EQ(inner->elements(), expected_inner);
#else
    EXPECT_DEATH(outer->add(expected_outer[0]), "contains");
    EXPECT_DEATH(inner->add(first_chord), "contains");
    EXPECT_EQ(outer->elements(), expected_outer);
    EXPECT_EQ(inner->elements(), expected_inner);
#endif
}

TEST(Read, NormalizeRepairsGraceTieTicksAfterMeasureInsertion) {
    using namespace mu::engraving;
    auto document = open_path(write470_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure();
    auto *main = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
    auto *before = Factory::copy_chord(*main);
    auto *after = Factory::copy_chord(*main);
    before->set_note_type(NoteType::ACCIACCATURA);
    after->set_note_type(NoteType::GRACE8_AFTER);
    for (auto *grace : {before, after}) {
        grace->set_duration_type(DurationType::V_EIGHTH);
        grace->set_ticks(Fraction(1, 8));
    }
    main->add(before);
    main->add(after);
    auto *start = before->notes().front();
    std::unique_ptr<Tie> tie(Factory::create_tie(start));
    tie->set_end_note(after->notes().front());
    start->add(tie.get());
    const Fraction old_tick = tie->tick();
    master.mutation_session()->begin();
    master.insert_measure(measure);
    const auto count = master.layout_state.whole_count + master.layout_state.range_count;
    normalize_score(master);
    EXPECT_GT(before->tick(), old_tick);
    EXPECT_EQ(tie->tick(), before->tick());
    EXPECT_FALSE(tie->has_layout_data());
    EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
    start->remove(tie.get());
    master.mutation_session()->end(false);
}

TEST(Read, NormalizeCleansInvalidMelismaBeforeRepairingLyricTicks) {
    using namespace mu::engraving;
    for (const auto &[with_separator, ticks] :
         std::array{std::pair{false, Fraction(1, 4)}, std::pair{true, Fraction(1, 4)}, std::pair{false, Lyrics::temp_melisma_ticks},
                    std::pair{true, Lyrics::temp_melisma_ticks}}) {
        for (const auto syllabic : {LyricsSyllabic::BEGIN, LyricsSyllabic::MIDDLE}) {
            auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
            ASSERT_TRUE(document);
            auto &master = master_of(**document);
            auto *segment = master.first_measure()->first(SegmentType::CHORD_REST);
            auto *first = to_chord(segment->element(0));
            auto *second = to_chord(segment->next(SegmentType::CHORD_REST)->element(0));
            auto *lyrics = Factory::create_lyrics(first);
            lyrics->set_track(0);
            lyrics->set_syllabic(syllabic);
            lyrics->set_ticks(ticks);
            first->add(lyrics);
            auto *following = Factory::create_lyrics(second);
            following->set_track(0);
            second->add(following);
            if (with_separator) {
                auto *separator = Factory::create_lyrics_line(lyrics);
                separator->set_track(0);
                separator->set_track2(0);
                separator->set_start_element(first);
                separator->set_end_element(second);
                separator->set_ticks(Fraction(1, 4));
                lyrics->set_separator(separator);
                master.add_unmanaged_spanner(separator);
            }
            lyrics->set_need_remove_invalid_segments();
            ASSERT_TRUE(lyrics->need_remove_invalid_segments());
            master.set_layout_all();
            const auto count = master.layout_state.whole_count + master.layout_state.range_count;
            normalize_score(master);
            EXPECT_EQ(lyrics->ticks(), Fraction(0, 1));
            EXPECT_EQ(lyrics->syllabic(), syllabic == LyricsSyllabic::BEGIN ? LyricsSyllabic::SINGLE : LyricsSyllabic::END);
            EXPECT_EQ(lyrics->separator(), nullptr);
            EXPECT_FALSE(lyrics->need_remove_invalid_segments());
            EXPECT_EQ(master.layout_state.whole_count + master.layout_state.range_count, count);
        }
    }
}
