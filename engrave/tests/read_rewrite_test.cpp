#include "engraving/editing/edittimesig.h"
#include "read_test_fixture.h"

using namespace read_test;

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

bool is_note_owned_line(const mu::engraving::EngravingObject *object) {
    return object->is_glissando() || object->is_guitar_bend() || object->is_note_line();
}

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

bool split_tuplet_into_two_four(mu::engraving::MasterScore &master) {
    using namespace mu::engraving;
    Command cmd(master);
    Measure *m1 = master.first_measure();
    if (Segment *old_ts = m1->find_segment(SegmentType::TIME_SIG, Fraction(0, 1))) master.remove_element_linked(old_ts);
    if (!EditTimeSig::rewrite_measures(&master, m1, m1, Fraction(2, 4), muse::nidx)) return false;
    Segment *ts_seg = master.first_measure()->ensure_segment(SegmentType::TIME_SIG, Fraction(0, 1));
    TimeSig *ts = Factory::create_time_sig(ts_seg);
    ts->set_sig(Fraction(2, 4));
    ts->set_track(0);
    master.add_element_linked(ts);
    cmd.commit();
    engrave::assign_missing_ids(master);
    return true;
}
} // namespace

TEST(Read, TimeSigRewriteReanchorsNoteLinesAndGeneratedTies) {
    using namespace mu::engraving;

    // Cross-boundary Glissando, GuitarBend, and NoteLine re-anchor cleanly when rewriting m2 into 3/4.
    {
        auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        auto &registry = *master.eid_register();

        Measure *m2 = master.first_measure()->next_measure();
        Note *c4 = chord_at(master, Fraction(0, 1))->up_note();
        Note *d4 = chord_at(master, Fraction(1, 4))->up_note();
        Note *e4 = chord_at(master, Fraction(2, 4))->up_note();
        Note *f4 = chord_at(master, Fraction(4, 4))->up_note();
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        Note *a4 = chord_at(master, Fraction(6, 4))->up_note();
        Note *b4 = chord_at(master, Fraction(8, 4))->up_note();

        auto add_line = [&](Spanner *line, Note *start, Note *end) {
            line->set_note_span(start, end);
            master.add_element(line);
        };
        add_line(Factory::create_glissando(c4), c4, f4);
        auto *bend = Factory::create_guitar_bend(d4);
        bend->set_bend_type(GuitarBendType::BEND);
        add_line(bend, d4, g4);
        add_line(Factory::create_note_line(e4), e4, a4);
        add_line(Factory::create_glissando(f4), f4, b4);
        engrave::assign_missing_ids(master);

        const SourceHandle m2_handle = registry.enroll(*m2);
        const SourceHandle f4_handle = registry.enroll(*f4);
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(m2->eid()), {3, 4}})}));
        EXPECT_EQ(registry.item_from_handle(m2_handle), nullptr);
        EXPECT_EQ(registry.item_from_handle(f4_handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);

        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 4u);
        for (Spanner *sp : lines) {
            Note *start = to_note(sp->start_element());
            Note *end = to_note(sp->end_element());
            EXPECT_TRUE(source_attached(*start) && source_attached(*end));
            EXPECT_EQ(sp->ownership_parent(), start);
            EXPECT_TRUE(end->chord()->ends_note_anchored_line());
            EXPECT_EQ(sp->tick(), start->tick());
            EXPECT_EQ(sp->tick2(), end->tick());
        }
        EXPECT_EQ(to_note(c4->spanner_for().front()->end_element())->pitch(), 65);
        EXPECT_EQ(to_note(d4->spanner_for().front()->end_element())->pitch(), 67);
        EXPECT_EQ(to_note(e4->spanner_for().front()->end_element())->pitch(), 69);
        EXPECT_EQ(to_note(b4->spanner_back().front()->start_element())->pitch(), 65);
        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));

        // Removing the rewritten measures retires crossing/internal note lines without leaving parked objects.
        const auto m2_new = engrave::from_engine(master.first_measure()->next_measure()->eid());
        const auto m3_new = engrave::from_engine(master.first_measure()->next_measure()->next_measure()->eid());
        ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(engrave::RemoveMeasures{m2_new, m3_new})}));
        EXPECT_TRUE(live_note_lines(master).empty());
        EXPECT_EQ(parked_note_lines(master), 0u);
    }

    // Generated tie continuations rejoin when unanchored, but stay split when anchored by a note line.
    for (const bool anchored : {false, true}) {
        SCOPED_TRACE(anchored);
        auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));
        Chord *c4 = chord_at(master, Fraction(0, 1));
        Chord *continuation = chord_at(master, Fraction(3, 4));
        ASSERT_TRUE(c4 && continuation && continuation->up_note()->tie_back() && continuation->up_note()->tie_back()->generated());
        if (anchored) {
            auto *gliss = Factory::create_glissando(c4->up_note());
            gliss->set_note_span(c4->up_note(), continuation->up_note());
            master.add_element(gliss);
            engrave::assign_missing_ids(master);
        }
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));
        if (!anchored) {
            EXPECT_EQ(chord_at(master, Fraction(2, 4))->ticks(), Fraction(1, 2));
            EXPECT_EQ(chord_at(master, Fraction(3, 4)), nullptr);
        } else {
            ASSERT_EQ(live_note_lines(master).size(), 1u);
            expect_line_on(live_note_lines(master).front(), 60, Fraction(0, 1), 64, Fraction(3, 4));
            EXPECT_EQ(parked_note_lines(master), 0u);
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        }
    }
}

TEST(Read, TimeSigRewritePreservesLinkedStaffAndExcerptNoteLines) {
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
    ASSERT_TRUE(document.edit({loia::Vec<engrave::Op>::of(
        engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::from_engine(master.parts().front()->eid()))})}));
    Score *part = master.excerpts().front()->excerpt_score();
    ASSERT_NE(part, nullptr);

    const PointF part_gliss_offset = PointF(1.25, -2.5) * part->style().spatium();
    const PointF part_seg_off2 = PointF(0.75, 1.5) * part->style().spatium();
    const AuthoredChildKey seg_key{AuthoredChildRole::SPANNER_SEGMENT, 0};
    {
        Command cmd(master);
        Note *f4 = chord_at(master, Fraction(4, 4))->up_note();
        Note *g4 = chord_at(master, Fraction(5, 4))->up_note();
        auto *gliss = Factory::create_glissando(f4);
        gliss->set_note_span(f4, g4);
        master.add_element_linked(gliss);

        Spanner *part_gliss = to_spanner(gliss->find_linked_in_staff(part->staff(0)));
        ASSERT_NE(part_gliss, nullptr);
        part_gliss->change_property(Pid::OFFSET, part_gliss_offset, PropertyFlags::UNSTYLED);
        ASSERT_TRUE(set_child_override(*part_gliss, seg_key, Pid::OFFSET2, part_seg_off2, PropertyFlags::NOSTYLE));

        // Add an unlinked excerpt-only NoteLine.
        Note *part_c4 = chord_at(*part, Fraction(0, 1))->up_note();
        Note *part_d4 = chord_at(*part, Fraction(1, 4))->up_note();
        auto *part_only = Factory::create_note_line(part_c4);
        part_only->set_note_span(part_c4, part_d4);
        part->add_element_linked(part_only, false);
        cmd.commit();
    }
    engrave::assign_missing_ids(master);

    for (const engrave::Fraction meter : {engrave::Fraction{3, 4}, engrave::Fraction{4, 4}}) {
        SCOPED_TRACE(loia::format("meter {}/{}", meter.num, meter.den).c_str());
        std::vector<SourceHandle> old_lines;
        for (Score *score : {static_cast<Score *>(&master), part})
            for (Spanner *line : live_note_lines(*score)) old_lines.push_back(registry.enroll(*line));

        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), meter})}));

        for (const SourceHandle &handle : old_lines) EXPECT_EQ(registry.item_from_handle(handle), nullptr);
        EXPECT_EQ(parked_note_lines(master), 0u);
        EXPECT_EQ(parked_note_lines(*part), 0u);

        const auto master_lines = live_note_lines(master);
        const auto part_lines = live_note_lines(*part);
        ASSERT_EQ(master_lines.size(), 2u);
        ASSERT_EQ(part_lines.size(), 3u);

        Spanner *p_gliss = nullptr;
        Spanner *p_only = nullptr;
        for (Spanner *line : part_lines) {
            if (line->is_note_line())
                p_only = line;
            else if (line->staff_idx() == 0)
                p_gliss = line;
        }
        ASSERT_TRUE(p_gliss && p_only);
        expect_line_on(p_only, 60, Fraction(0, 1), 62, Fraction(1, 4));
        EXPECT_FALSE(p_only->has_links());
        expect_line_on(p_gliss, 65, Fraction(4, 4), 67, Fraction(5, 4));
        EXPECT_EQ(p_gliss->link_count(), 4u);
        EXPECT_EQ(p_gliss->offset(), part_gliss_offset);
        EXPECT_FALSE(p_gliss->is_position_linked_to_master());
        EXPECT_TRUE(p_gliss->is_appearance_linked_to_master());
        ASSERT_TRUE(child_override(*p_gliss, seg_key, Pid::OFFSET2).has_value());
        EXPECT_EQ(child_override(*p_gliss, seg_key, Pid::OFFSET2)->value<PointF>(), part_seg_off2);
    }

    // Still-linked appearance properties still propagate from master without clobbering unlinked position.
    const Color master_color(20, 120, 220);
    Spanner *m_gliss = live_note_lines(master).front();
    Spanner *p_gliss = to_spanner(m_gliss->find_linked_in_staff(part->staff(0)));
    ASSERT_NE(p_gliss, nullptr);
    {
        Command cmd(master);
        m_gliss->change_property(Pid::COLOR, PropertyValue::from_value(master_color), PropertyFlags::UNSTYLED);
        cmd.commit();
    }
    EXPECT_EQ(p_gliss->get_property(Pid::COLOR).value<Color>(), master_color);
    EXPECT_EQ(p_gliss->offset(), part_gliss_offset);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    const auto saved = document.export_score({.format = engrave::Format::MSCX});
    ASSERT_TRUE(saved);
    ASSERT_TRUE(g_engine->open(*saved));
}

TEST(Read, TimeSigRewritePreservesGraceTiesAndSplitTupletLines) {
    using namespace mu::engraving;

    // After-grace tied from a note split at a barline moves to the last fragment with its tie and note line intact.
    {
        auto opened = g_engine->open(as_bytes(note_line_rewrite_xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        auto *main = chord_at(master, Fraction(1, 2));
        add_test_grace(main, NoteType::ACCIACCATURA);
        auto *after = add_test_grace(main, NoteType::GRACE8_AFTER)->up_note();
        {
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
        engrave::assign_missing_ids(master);
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {3, 4}})}));

        auto *first = chord_at(master, Fraction(1, 2));
        auto *last = chord_at(master, Fraction(3, 4));
        ASSERT_TRUE(first && last);
        EXPECT_EQ(first->grace_notes_before().size(), 1u);
        EXPECT_TRUE(first->grace_notes_after().empty());
        EXPECT_TRUE(last->grace_notes_before().empty());
        ASSERT_EQ(last->grace_notes_after().size(), 1u);
        auto *rewritten_after = last->grace_notes_after().front()->up_note();
        ASSERT_NE(last->up_note()->tie_for(), nullptr);
        EXPECT_EQ(last->up_note()->tie_for()->end_note(), rewritten_after);
        const auto lines = live_note_lines(master);
        ASSERT_EQ(lines.size(), 1u);
        EXPECT_EQ(lines.front()->start_element(), rewritten_after);
        EXPECT_EQ(lines.front()->end_element(), chord_at(master, Fraction(1, 1))->up_note());
    }

    // Recombining a split generated tuplet absorbs an unanchored continuation, but keeps one anchored by a note line or grace.
    for (const bool with_grace_line : {false, true}) {
        SCOPED_TRACE(with_grace_line);
        auto opened = g_engine->open(as_bytes(split_tuplet_xml));
        ASSERT_TRUE(opened);
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_TRUE(split_tuplet_into_two_four(master));

        Chord *c4 = chord_at(master, Fraction(0, 1));
        Chord *e4_first = chord_at(master, Fraction(1, 3));
        Chord *continuation = chord_at(master, Fraction(1, 2));
        Chord *g4 = chord_at(master, Fraction(2, 3));
        ASSERT_TRUE(c4 && e4_first && continuation && g4 && continuation->tuplet() && continuation->tuplet()->generated());

        if (with_grace_line) {
            Command cmd(master);
            Note *grace_note = master.set_grace_note(continuation, 62, NoteType::ACCIACCATURA, Constants::division / 2);
            cmd.commit();
            auto *gliss = Factory::create_glissando(grace_note);
            gliss->set_note_span(grace_note, g4->up_note());
            master.add_element(gliss);
            engrave::assign_missing_ids(master);
        }
        ASSERT_TRUE(
            document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::from_engine(master.first_measure()->eid()), {4, 4}})}));

        if (!with_grace_line) {
            EXPECT_EQ(chord_at(master, Fraction(1, 3))->ticks(), Fraction(1, 2));
            EXPECT_EQ(chord_at(master, Fraction(1, 2)), nullptr);
        } else {
            const Chord *new_cont = chord_at(master, Fraction(1, 2));
            ASSERT_NE(new_cont, nullptr);
            EXPECT_EQ(new_cont->tuplet(), chord_at(master, Fraction(1, 3))->tuplet());
            EXPECT_EQ(new_cont->tuplet()->elements().size(), 4u);
            ASSERT_EQ(live_note_lines(master).size(), 1u);
            expect_line_on(live_note_lines(master).front(), 62, Fraction(1, 2), 67, Fraction(2, 3));
            EXPECT_EQ(parked_note_lines(master), 0u);
            ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
        }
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

TEST(Read, NormalizeRepairsGraceTieTicksAndInvalidLyricMelismas) {
    using namespace mu::engraving;

    // Inserting a measure shifts ticks; normalize_score repairs grace-tie and note-line ticks without layout.
    {
        auto document = open_path(engrave::fs::join(engrave::fs::parent_path(write470_fixture()), "ties_mismatched.mscx"));
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        auto *measure = master.first_measure();
        auto *seg = measure->first(SegmentType::CHORD_REST);
        auto *main = to_chord(seg->element(0));
        auto *next = to_chord(seg->next(SegmentType::CHORD_REST)->element(0));
        auto *before = add_test_grace(main, NoteType::ACCIACCATURA);
        auto *after = add_test_grace(main, NoteType::GRACE8_AFTER);
        auto *start = before->notes().front();
        std::unique_ptr<Tie> tie(Factory::create_tie(start));
        tie->set_end_note(after->notes().front());
        start->add(tie.get());
        std::unique_ptr<Glissando> gliss(Factory::create_glissando(main->up_note()));
        gliss->set_note_span(main->up_note(), next->up_note());
        main->up_note()->add(gliss.get());

        const Fraction old_tick = tie->tick();
        master.mutation_session()->begin();
        master.insert_measure(measure);
        const auto count = layout_count(master);
        normalize_score(master);
        EXPECT_GT(before->tick(), old_tick);
        EXPECT_EQ(tie->tick(), before->tick());
        EXPECT_EQ(gliss->tick(), main->up_note()->tick());
        EXPECT_EQ(gliss->tick2(), next->up_note()->tick());
        EXPECT_EQ(layout_count(master), count);
        start->remove(tie.get());
        main->up_note()->remove(gliss.get());
        master.mutation_session()->end(false);
    }

    // Invalid lyric melisma segments are cleared before repairing lyric ticks.
    for (const auto &[syllabic, ticks] :
         std::array{std::pair{LyricsSyllabic::BEGIN, Lyrics::temp_melisma_ticks}, std::pair{LyricsSyllabic::MIDDLE, Fraction(1, 4)}}) {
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
        auto *separator = Factory::create_lyrics_line(lyrics);
        separator->set_track(0);
        separator->set_track2(0);
        separator->set_start_element(first);
        separator->set_end_element(second);
        separator->set_ticks(Fraction(1, 4));
        lyrics->set_separator(separator);
        master.add_unmanaged_spanner(separator);
        lyrics->set_need_remove_invalid_segments();

        master.set_layout_all();
        const auto count = layout_count(master);
        normalize_score(master);
        EXPECT_EQ(lyrics->ticks(), Fraction(0, 1));
        EXPECT_EQ(lyrics->syllabic(), syllabic == LyricsSyllabic::BEGIN ? LyricsSyllabic::SINGLE : LyricsSyllabic::END);
        EXPECT_EQ(lyrics->separator(), nullptr);
        EXPECT_FALSE(lyrics->need_remove_invalid_segments());
        EXPECT_EQ(layout_count(master), count);
    }
}
