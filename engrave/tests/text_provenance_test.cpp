// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.base;
import engrave.mpe;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.playback;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;
using read_test::DeletePtr;

namespace {

engrave::score::MasterScore &master_of(Document &doc) { return engrave::harness::master_of(doc); }

Result<loia::Box<Document>> doc_with_part(loia::StrView instrument_id) {
    auto doc = blank_pair();
    if (!doc) return doc;
    const auto edited = (*doc)->edit(make_batch(AddPart{loia::String(instrument_id)}, RemovePart{PartIndex{0}}));
    if (!edited) return loia::Unexpected(edited.error());
    if (edited->rejection) return loia::Unexpected(edited->rejection->error);
    return doc;
}

TEST("TextOps/EscapeAndUnescapeExactlyOneLayer") {
    using engrave::score::TextBase;
    CHECK(TextBase::escape(loia::String("<a & 'b'>")) == "&lt;a &amp; &apos;b&apos;&gt;");
    CHECK(TextBase::un_escape(loia::String("&amp;apos;&amp;quot;&amp;lt;")) == "&apos;&quot;&lt;");
    auto doc = blank_pair();
    REQUIRE(doc);
    DeletePtr<engrave::score::Text> text(engrave::score::Factory::create_text(master_of(**doc).dummy()));
    text->set_xml_text("a\tb\nc");
    CHECK(text->plain_text() == "a b\nc");
    text->set_xml_text("x<b>élan &amp; 音</b>y");
    CHECK(text->plain_text() == "xélan & 音y");
}

TEST("TextOps/StyledRunsKeepAuthoredSpellingsAndBaseStyle") {
    using namespace engrave::score;
    const StyledText plain("one & <two> \"three\" 'four'");
    CHECK(plain.is_plain());
    CHECK(plain.runs().empty());
    CHECK(serialize_rich_text_xml(plain) == "one &amp; &lt;two&gt; &quot;three&quot; 'four'");
    CHECK(parse_rich_text_xml(serialize_rich_text_xml(plain)) == plain);
    constexpr loia::StrView source = " <b><i><u><s><sub>a</sub><sup>b</sup></s></u></i></b>"
                                     "<font face=\"A &amp; B\"/><font size=\"13.50\"/><font color=\"#FF0000\"/>音"
                                     "\n\n<b></b><unknown x=\"a\"/><sym>dynamicPiano</sym><sym>notKnown</sym>\n";
    const auto rich = parse_rich_text_xml(source);
    REQUIRE(!rich.is_plain());
    CHECK(serialize_rich_text_xml(rich) == source);
    auto copy = rich;
    copy.append_text("tail");
    CHECK(copy != rich);
    CHECK(serialize_rich_text_xml(rich) == source);
    loia::Vec<TextBlock> blocks;
    rich.create_blocks(nullptr, CharFormat{}, blocks, true);
    REQUIRE(blocks.size() == 4u);
    const auto &first = blocks[0].fragments();
    REQUIRE(first.size() == 4u);
    CHECK(first[1].format.bold());
    CHECK(first[1].format.italic());
    CHECK(first[1].format.underline());
    CHECK(first[1].format.strike());
    CHECK(first[1].format.valign() == VerticalAlignment::ALIGN_SUB_SCRIPT);
    CHECK(first[2].format.valign() == VerticalAlignment::ALIGN_SUPER_SCRIPT);
    CHECK(first[3].format.font_family() == "A & B");
    CHECK(first[3].format.font_size() == 13.5);
    CHECK(first[3].format.text_color() == engrave::base::Color::red_color);
    REQUIRE(blocks[2].fragments().size() == 1u);
    CHECK(blocks[2].fragments().front().format.font_family() == "ScoreText");
    constexpr loia::StrView references = "&amp;&lt;&gt;&quot;&apos;&#65;&#x00041;&#x1D11E; \"' >\r\n\t";
    const auto decoded = parse_rich_text_xml(references);
    CHECK(decoded.plain_text(nullptr) == "&<>\"'AA\U0001D11E \"' >\r\n ");
    CHECK(serialize_rich_text_xml(decoded) == references);
    auto entity_runs = parse_rich_text_xml("&#112;&#10;&#x21;");
    entity_runs.create_blocks(nullptr, CharFormat{}, blocks, true);
    REQUIRE(blocks.size() == 2u);
    CHECK(blocks.front().eol());
    CHECK(serialize_rich_text_xml(entity_runs) == "&#112;&#10;&#x21;");
    CHECK(Dynamic::classify(entity_runs) == DynamicType::P);
    CHECK(serialize_rich_text_xml(entity_runs) == "<sym>dynamicPiano</sym>&#10;&#x21;");
    CHECK(parse_rich_text_xml("").empty());
    auto nested = parse_rich_text_xml("<b>a<b>b</b>c</b>d<sup>x<sub>y</sub>z</sup>");
    nested.create_blocks(nullptr, CharFormat{}, blocks, true);
    REQUIRE(blocks.size() == 1u);
    const auto &fragments = blocks.front().fragments();
    REQUIRE(fragments.size() == 5u);
    CHECK(fragments.front().text == "abc");
    CHECK(fragments.front().format.bold());
    CHECK(!fragments[1].format.bold());
    CHECK(fragments.back().format.valign() == VerticalAlignment::ALIGN_SUPER_SCRIPT);
}

TEST("TextOps/ResetFontPropertiesIndependentlyPreservesRuns") {
    using namespace engrave::score;
    auto doc = blank_pair();
    REQUIRE(doc);
    auto *segment = master_of(**doc).first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(segment);
    DeletePtr<StaffText> text(Factory::create_staff_text(segment));
    text->set_track(0);
    text->set_xml_text(R"(<font face="A &amp; B"/><font size="27"/><b>x &amp; y</b><sup>2</sup>)");
    text->check_custom_formatting();
    text->reset_property_linked(Pid::FONT_SIZE);
    CHECK(!text->xml_text().contains("font size"));
    CHECK(text->xml_text().contains("A &amp; B"));
    CHECK(text->xml_text().contains("<b>"));
    text->reset_property_linked(Pid::FONT_FACE);
    CHECK(!text->xml_text().contains("font face"));
    CHECK(text->xml_text().contains("<b>"));
    text->reset_property_linked(Pid::FONT_STYLE);
    CHECK(text->xml_text() == "x &amp; y<sup>2</sup>");
    CHECK(text->plain_text() == "x & y2");
}

TEST("TextOps/PlainTextRoundTripAllTypes") {
    using namespace engrave::score;
    auto doc = blank_pair();
    REQUIRE(doc);
    auto &score = master_of(**doc);
    Segment *seg = score.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(seg != nullptr);
    ChordRest *cr = to_chord_rest(seg->element(0));
    REQUIRE(cr != nullptr);

    constexpr loia::StrView samples[] = {"a & b", "a &amp; b", "<b>x</b>", "1 < 2", "&lt;"};

    DeletePtr<StaffText> staff_text(Factory::create_staff_text(seg));
    DeletePtr<SystemText> system_text(Factory::create_system_text(seg));
    DeletePtr<Expression> expression(Factory::create_expression(seg));
    DeletePtr<Lyrics> lyrics(Factory::create_lyrics(cr));
    DeletePtr<Harmony> harmony(Factory::create_harmony(seg));
    DeletePtr<TempoText> tempo_text(Factory::create_tempo_text(seg));
    DeletePtr<Dynamic> dynamic(Factory::create_dynamic(seg));
    DeletePtr<RehearsalMark> rehearsal(Factory::create_rehearsal_mark(seg));
    DeletePtr<Text> generic_text(Factory::create_text(score.dummy()));

    TextBase *items[] = {staff_text.get(), system_text.get(), expression.get(), lyrics.get(),      harmony.get(),
                         tempo_text.get(), dynamic.get(),     rehearsal.get(),  generic_text.get()};
    for (TextBase *item : items) {
        item->set_track(0);
        for (const loia::StrView sample : samples) {
            item->set_plain_text(PlainText{sample});
            CHECK(item->plain_text() == sample, "type={} sample={}", item->type_name(), sample);
            CHECK(engrave::base::is_valid_xml_fragment(item->xml_text().view()), "type={} xml={}", item->type_name(), item->xml_text());
        }
    }

    // Harmony also parses standard chord symbols cleanly via set_plain_text.
    harmony->set_plain_text(PlainText{"Cmaj7"});
    CHECK(harmony->plain_text() == "Cmaj7");
    CHECK(harmony->harmony_name() == "Cmaj7");

    // Dynamic plain text preserves dynamic_type without corrupting markup.
    dynamic->set_dynamic_type(DynamicType::MF);
    dynamic->set_plain_text(PlainText{"mf & espressivo"});
    CHECK(dynamic->dynamic_type() == DynamicType::MF);
    CHECK(dynamic->plain_text() == "mf & espressivo");
}

TEST("TextOps/RichTextValidation") {
    using namespace engrave::score;
    auto doc = blank_pair();
    REQUIRE(doc);
    auto &score = master_of(**doc);
    Segment *seg = score.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(seg != nullptr);
    DeletePtr<StaffText> text(Factory::create_staff_text(seg));
    text->set_track(0);

    for (const loia::StrView bad : {"a & b", "1 < 2", "<b>unclosed", "a &bad; b", "a ]]> b"}) {
        const auto res = text->set_rich_text(RichText{bad});
        CHECK(!res, "expected rejection for '{}'", bad);
        if (!res) CHECK(res.error().code == ErrorCode::INVALID_ARGUMENT);
    }

    for (const loia::StrView good : {"<b>x</b>", "<sym>metNoteQuarterUp</sym> = 102", "A &amp; B", "<i>1 &lt; 2</i>"}) {
        const auto res = text->set_rich_text(RichText{good});
        CHECK(res, "expected acceptance for '{}'", good);
        CHECK(text->xml_text() == good);
    }

    CHECK(rich_to_plain("<b>A &amp; B</b>") == "A & B");
    CHECK(rich_to_plain("<sym>keyboardPedalPed</sym> &amp; <sym>keyboardPedalUp</sym>") == "Ped. & *");
    CHECK(rich_to_plain("&amp;lt;") == "&lt;");
}

TEST("TextOps/OutOfRangeTempo") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto *seg = master_of(**doc).first_measure()->first(engrave::score::SegmentType::CHORD_REST);
    DeletePtr<engrave::score::TempoText> tempo(engrave::score::Factory::create_tempo_text(seg));
    for (double bpm : {1e20, 1e-20, 1000.0}) {
        CHECK(refused((*doc)->edit(make_batch(SetTempo{.at = onset(0).at, .bpm = bpm}))));
        CHECK(!tempo->set_tempo_mark({.rate_bpm = bpm}));
    }
    CHECK(tempo->xml_text().empty());
}

TEST("TextOps/StructuredTempoRoundTripAndWarning") {
    using namespace engrave::score;
    auto doc = blank_pair();
    REQUIRE(doc);
    auto &score = master_of(**doc);
    Segment *seg = score.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(seg != nullptr);

    // Direct TempoMark coverage across tempo_patterns beat units and dots.
    struct TempoCase {
        DurationType unit;
        loia::u8 dots;
        double bpm;
        double expected_bps;
    };

    const TempoCase cases[] = {
        {DurationType::V_QUARTER, 0, 120.0, 2.0}, {DurationType::V_QUARTER, 1, 80.0, 2.0}, {DurationType::V_QUARTER, 2, 120.0, 3.5},
        {DurationType::V_HALF, 0, 90.0, 3.0},     {DurationType::V_HALF, 1, 60.0, 3.0},    {DurationType::V_EIGHTH, 0, 120.0, 1.0},
        {DurationType::V_EIGHTH, 1, 120.0, 1.5},  {DurationType::V_WHOLE, 0, 60.0, 4.0},   {DurationType::V_16TH, 0, 240.0, 1.0},
    };
    DeletePtr<TempoText> probe(Factory::create_tempo_text(seg));
    probe->set_track(0);
    for (const auto &c : cases) {
        const auto ok = probe->set_tempo_mark(TempoMark{.beat_unit = c.unit, .dots = c.dots, .rate_bpm = c.bpm});
        REQUIRE(ok, "{}", ok ? "" : ok.error().message.c_str());
        CHECK_NEAR(probe->tempo().val, c.expected_bps, 1e-9);
        CHECK(probe->duration().type() == c.unit);
        CHECK(probe->duration().dots() == c.dots);
        // Verify generated markup parses back to the exact same rate.
        const loia::String generated = probe->xml_text();
        CHECK(engrave::base::is_valid_xml_fragment(generated.view()));
        DeletePtr<TempoText> reparsed(Factory::create_tempo_text(seg));
        reparsed->set_track(0);
        reparsed->set_follow_text(true);
        REQUIRE(reparsed->set_rich_text(RichText{generated.view()}));
        CHECK(reparsed->update_tempo());
        CHECK_NEAR(reparsed->tempo().val, c.expected_bps, 1e-9);
    }

    // SetTempo public op sets rate directly and reports beat_unit in SignatureInfo.
    const auto set_res = (*doc)->edit(make_batch(SetTempo{
        .at = onset(0).at,
        .beat_unit = {1, 4},
        .dots = 1,
        .bpm = 96.0,
        .text = loia::String("Allegro & vivo"),
        .rich = false,
        .follow_text = false,
    }));
    REQUIRE(!refused(set_res));
    CHECK(set_res->diagnostics.empty());
    CHECK_NEAR(master_of(**doc).tempo_timeline(false).tempo(0).val, 96.0 * 1.5 / 60.0, 1e-9);
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    const auto sig = find_member(outline->signatures, loia::String("Tempo"), &SignatureInfo::type);
    REQUIRE(sig != outline->signatures.end());
    CHECK(sig->text == "Allegro & vivo");
    REQUIRE(sig->beat_unit.has_value());
    CHECK((*sig->beat_unit == engrave::Fraction{3, 8}));

    auto reopened = handles_test::reopen(**doc);
    REQUIRE(reopened);
    const auto after = (*reopened)->outline();
    REQUIRE(after);
    const auto restored = find_member(after->signatures, loia::String("Tempo"), &SignatureInfo::type);
    REQUIRE(restored != after->signatures.end());
    CHECK(restored->beat_unit == sig->beat_unit);
    CHECK(restored->text == sig->text);
    auto legacy = (*doc)->export_score_with_warnings({.format = Format::MSCX, .native_version = "4.70"});
    REQUIRE(legacy);
    CHECK(!handles_test::text_of(legacy->bytes).contains("<beatUnit"));
    CHECK(loia::any_of(legacy->warnings.begin(), legacy->warnings.end(),
                       [](const auto &w) { return w.code == export_warning_code::tempo_beat_unit; }));

    // Unparseable follow_text edit preserves the existing rate and emits a warning diagnostic.
    const auto tempo_id = *set_res->ops.front().created.front();
    const auto warn_res = (*doc)->edit(
        make_batch(SetProperty{tempo_id, "followText", true}, SetProperty{tempo_id, "text", loia::String("Molto espressivo")}));
    REQUIRE(!refused(warn_res));
    CHECK(!warn_res->diagnostics.empty());
    CHECK(warn_res->diagnostics.front().severity == Severity::WARNING);
    CHECK_NEAR(master_of(**doc).tempo_timeline(false).tempo(0).val, 96.0 * 1.5 / 60.0, 1e-9);

    // A tempo text style follows its text, plain by default and rich on request.
    const auto mark_plain = (*doc)->edit(make_batch(AddText{onset(0, 1).at, "tempo", "♩ = 84"}));
    REQUIRE(!refused(mark_plain));
    CHECK(mark_plain->diagnostics.empty());
    CHECK_NEAR(master_of(**doc).tempo_timeline(false).tempo(engrave::score::Fraction(1, 1).ticks()).val, 1.4, 1e-9);
    const auto mark_bad_rich = (*doc)->edit(make_batch(AddText{.at = onset(0, 1).at, .style = "tempo", .text = "A & B", .rich = true}));
    REQUIRE((!mark_bad_rich || mark_bad_rich->rejection));
}

TEST("TextOps/PercussionHeadInheritanceAndOverride") {
    using namespace engrave::score;
    auto doc = doc_with_part("drumset");
    REQUIRE(doc);
    // Enter two closed hi-hats (42, default HEAD_CROSS) at beats 0 and 1.
    const auto entered =
        (*doc)->edit(make_batch(EnterDrums{RelativePosition{MeasureIndex{0}, 0, 0, {0, 1}}, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{42})},
                                EnterDrums{RelativePosition{MeasureIndex{0}, 0, 0, {1, 4}}, {1, 4}, loia::Vec<DrumKey>::of(DrumKey{42})}));
    REQUIRE(!refused(entered));

    auto &score = master_of(**doc);
    Chord *c0 = to_chord(score.find_cr(engrave::score::Fraction(0, 1), 0));
    Chord *c1 = to_chord(score.find_cr(engrave::score::Fraction(1, 4), 0));
    REQUIRE((c0 && c1));
    Note *inherited_note = c0->find_note(42);
    Note *override_note = c1->find_note(42);
    REQUIRE((inherited_note && override_note));

    // Neither note has an authored head override yet; both inherit HEAD_CROSS from the kit.
    CHECK(!inherited_note->has_authored_head_group());
    CHECK(inherited_note->head_group() == NoteHeadGroup::HEAD_CROSS);

    const auto ov_id = *entered->ops[1].created[1];
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{ov_id, "head", Enum{"normal"}}))));
    auto normal = handles_test::reopen(**doc);
    REQUIRE(normal);
    auto *hat = to_chord(master_of(**normal).find_cr(engrave::score::Fraction(1, 4), 0))->find_note(42);
    REQUIRE(hat);
    CHECK(hat->authored_head_group() == NoteHeadGroup::HEAD_NORMAL);

    // Explicitly override the second note to HEAD_DIAMOND.
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{ov_id, "head", Enum{"diamond"}}))));
    CHECK(!inherited_note->has_authored_head_group());
    CHECK(override_note->has_authored_head_group());
    CHECK(override_note->head_group() == NoteHeadGroup::HEAD_DIAMOND);

    // NoteMusic::head reports only the authored override, not the inherited kit default.
    const auto window = (*doc)->read_music({});
    REQUIRE(window);
    const auto &events = window->measures.front().voices.front().events;
    REQUIRE(events.size() >= 2u);
    const auto &n0 = loia::get<ChordMusic>(events[0].body).notes.front();
    const auto &n1 = loia::get<ChordMusic>(events[1].body).notes.front();
    CHECK(!n0.attrs.head.has_value());
    CHECK(n1.attrs.head == loia::String("diamond"));

    // Changing the drumkit head updates the inherited note automatically while leaving the authored override intact.
    Drumset *kit = score.parts().front()->instrument(engrave::score::Fraction(0, 1))->drumset();
    REQUIRE(kit != nullptr);
    kit->drum(42).notehead = NoteHeadGroup::HEAD_TRIANGLE_UP;
    CHECK(inherited_note->head_group() == NoteHeadGroup::HEAD_TRIANGLE_UP);
    CHECK(override_note->head_group() == NoteHeadGroup::HEAD_DIAMOND);

    // MSCX round-trip treats kit-matching head as inherited and preserves override.
    const auto saved = (*doc)->export_score({.format = Format::MSCX});
    REQUIRE(saved);
    auto reopened = test::core_env().engine->open(*saved, {.format = Format::MSCX});
    REQUIRE(reopened);
    auto &reopened_score = master_of(**reopened);
    const Note *rn0 = to_chord(reopened_score.find_cr(engrave::score::Fraction(0, 1), 0))->find_note(42);
    const Note *rn1 = to_chord(reopened_score.find_cr(engrave::score::Fraction(1, 4), 0))->find_note(42);
    REQUIRE((rn0 && rn1));
    CHECK(!rn0->has_authored_head_group());
    CHECK(rn0->head_group() == NoteHeadGroup::HEAD_TRIANGLE_UP);
    CHECK(rn1->has_authored_head_group());
    CHECK(rn1->head_group() == NoteHeadGroup::HEAD_DIAMOND);
}

TEST("TextOps/GlissandoHarpAndExcerptStyle") {
    using namespace engrave::score;
    auto doc = doc_with_part("harp");
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60), single(1, 67), add_mark(GlissandoMark{}, onset(0), onset(1))))));
    auto &score = master_of(**doc);
    Chord *c0 = to_chord(score.find_cr(engrave::score::Fraction(0, 1), 0));
    REQUIRE((c0 && !c0->notes().empty() && !c0->notes().front()->spanner_for().empty()));
    Glissando *gliss = to_glissando(c0->notes().front()->spanner_for().front());
    REQUIRE(gliss != nullptr);
    CHECK(gliss->is_harp_gliss());

    // Set an unstyled non-diatonic style (WHITE_KEYS): on harp, effective style clamps to DIATONIC,
    // without overwriting the authored value.
    const auto gliss_id = *(*doc)->read_music({})->spanners.front().id;
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{gliss_id, "glissandoStyle", Enum{"whitekeys"}}))));
    CHECK(!gliss->is_styled(Pid::GLISS_STYLE));
    CHECK(gliss->authored_glissando_style() == GlissandoStyle::WHITE_KEYS);
    CHECK(gliss->glissando_style() == GlissandoStyle::DIATONIC);

    auto reopened = handles_test::reopen(**doc);
    REQUIRE(reopened);
    auto *start = to_chord(master_of(**reopened).find_cr(engrave::score::Fraction(0, 1), 0))->notes().front();
    REQUIRE(!start->spanner_for().empty());
    auto *saved = to_glissando(start->spanner_for().front());
    CHECK(saved->authored_glissando_style() == GlissandoStyle::WHITE_KEYS);
    CHECK(saved->glissando_style() == GlissandoStyle::DIATONIC);
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{gliss_id, "glissandoStyle", Enum{"diatonic"}}))));
    CHECK(gliss->authored_glissando_style() == GlissandoStyle::DIATONIC);
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{gliss_id, "glissandoStyle", Enum{"whitekeys"}}))));

    // Switching the part's instrument from harp to piano restores the preserved authored WHITE_KEYS style.
    score.parts().front()->instrument(engrave::score::Fraction(0, 1))->set_id("piano");
    CHECK(!gliss->is_harp_gliss());
    CHECK(gliss->glissando_style() == GlissandoStyle::WHITE_KEYS);

    // Incoming-only excerpt glissando updates on style change without layout.
    auto multi = doc_with_part("violin");
    REQUIRE(multi);
    REQUIRE(!refused((*multi)->edit(make_batch(single(0, 60), single(1, 67), GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));
    auto &mscore = master_of(**multi);
    REQUIRE(!mscore.excerpts().empty());
    Score *excerpt = mscore.excerpts().front()->excerpt_score();
    Chord *end_chord = to_chord(excerpt->find_cr(engrave::score::Fraction(1, 4), 0));
    REQUIRE((end_chord && !end_chord->notes().empty()));
    Note *end_note = end_chord->notes().front();

    // Attach an incoming-only glissando (start_element == nullptr, owned only via spanner_back).
    Glissando *incoming = Factory::create_glissando(end_note);
    incoming->set_track(end_note->track());
    incoming->set_track2(end_note->track());
    incoming->set_end_element(end_note);
    incoming->set_tick2(end_note->tick());
    end_note->add_spanner_back(incoming);
    CHECK(incoming->is_styled(Pid::GLISS_STYLE));
    CHECK(incoming->glissando_style() == GlissandoStyle::CHROMATIC);

    // Change the excerpt's style WITHOUT running layout; incoming-only glissando must update.
    excerpt->change_style_val(Sid::GLISSANDO_STYLE, GlissandoStyle::PORTAMENTO);
    CHECK(incoming->glissando_style() == GlissandoStyle::PORTAMENTO);
    end_note->remove_spanner_back(incoming);
    delete incoming;
}

TEST("TextOps/PreBendGhostIsDisplayOnly") {
    using namespace engrave::score;
    auto doc = handles_test::open_text(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="guitar-acoustic"/></Part><Staff id="1"><Measure><voice>
<Chord><durationType>half</durationType><Note><eid>N_N</eid><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><eid>O_O</eid><GuitarBend><track>0</track><track2>0</track2>
<startElement>N_N</startElement><endElement>O_O</endElement><guitarBendType>pre-bend</guitarBendType></GuitarBend>
<pitch>66</pitch><tpc>20</tpc></Note></Chord></voice></Measure></Staff></Score></museScore>)");
    REQUIRE(doc);
    auto copy = handles_test::reopen(**doc);
    REQUIRE(copy);
    for (auto *document : {doc->get(), copy->get()}) {
        auto *note = to_chord(master_of(*document).find_cr(engrave::score::Fraction(0, 1), 0))->notes().front();
        CHECK(note->derived_bend_ghost());
        CHECK(note->attack() == engrave::base::mpe::NoteAttack::NORMAL);
    }
}

TEST("TextOps/DeadAndGhostProvenance") {
    using namespace engrave::score;
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto entered = (*doc)->edit(make_batch(single(0, 60)));
    REQUIRE(!refused(entered));
    const auto note_id = *entered->ops.front().created[1];
    auto &score = master_of(**doc);
    Note *note = to_chord(score.find_cr(engrave::score::Fraction(0, 1), 0))->notes().front();
    REQUIRE(note != nullptr);

    // Set authored diamond head, then toggle dead on and off: diamond head must survive!
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{note_id, "head", Enum{"diamond"}}))));
    CHECK(note->head_group() == NoteHeadGroup::HEAD_DIAMOND);
    CHECK(!note->dead_note());
    CHECK(note->attack() == engrave::base::mpe::NoteAttack::NORMAL);

    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{note_id, "dead", true}))));
    CHECK(note->dead_note());
    CHECK(note->attack() == engrave::base::mpe::NoteAttack::DEAD);
    CHECK(note_attack(note) == engrave::base::mpe::NoteAttack::DEAD);
    // Display head is cross while authored head remains diamond.
    CHECK(note->display_head_group() == NoteHeadGroup::HEAD_CROSS);
    CHECK(note->head_group() == NoteHeadGroup::HEAD_DIAMOND);

    auto reopened = handles_test::reopen(**doc);
    REQUIRE(reopened);
    auto *saved = to_chord(master_of(**reopened).find_cr(engrave::score::Fraction(0, 1), 0))->notes().front();
    CHECK(saved->dead_note());
    CHECK(saved->authored_head_group() == NoteHeadGroup::HEAD_DIAMOND);
    auto legacy = (*doc)->export_score({.format = Format::MSCX, .native_version = "4.70"});
    REQUIRE(legacy);
    CHECK(handles_test::text_of(*legacy).contains("<head>cross</head>"));

    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{note_id, "dead", false}))));
    CHECK(!note->dead_note());
    CHECK(note->attack() == engrave::base::mpe::NoteAttack::NORMAL);
    CHECK(note->head_group() == NoteHeadGroup::HEAD_DIAMOND);
    CHECK(note->display_head_group() == NoteHeadGroup::HEAD_DIAMOND);

    // Setting head to cross does NOT mutate dead_note.
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{note_id, "head", Enum{"cross"}}))));
    CHECK(note->head_group() == NoteHeadGroup::HEAD_CROSS);
    CHECK(!note->dead_note());

    // Ghost note sets NoteAttack::GHOST and populates NoteMusic::ghost.
    REQUIRE(!refused((*doc)->edit(make_batch(SetProperty{note_id, "ghost", true}))));
    CHECK(note->ghost());
    CHECK(!note->dead_note());
    CHECK(note->attack() == engrave::base::mpe::NoteAttack::GHOST);
    CHECK(note_attack(note) == engrave::base::mpe::NoteAttack::GHOST);
    const auto window = (*doc)->read_music({});
    REQUIRE(window);
    const auto &note_music = loia::get<ChordMusic>(window->measures.front().voices.front().events.front().body).notes.front();
    CHECK(note_music.attrs.ghost);
    CHECK(!note_music.attrs.dead);
}

TEST("TextOps/SetScoreInfoEmptyStringHandling") {
    using namespace engrave::score;

    // Clearing title on a score without a VBox creates no VBox and matches save/reopen.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        auto &score = master_of(**doc);
        REQUIRE(!score.first()->is_v_box());
        REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = ""}))));
        CHECK(!score.first()->is_v_box());
        CHECK(score.get_text(TextStyleType::TITLE) == nullptr);
        CHECK(score.meta_tag("workTitle").empty());

        auto reopened = handles_test::reopen(**doc);
        REQUIRE(reopened);
        auto &reopened_score = master_of(**reopened);
        CHECK(!reopened_score.first()->is_v_box());
        CHECK(reopened_score.get_text(TextStyleType::TITLE) == nullptr);
        CHECK(reopened_score.meta_tag("workTitle").empty());
    }

    // Clearing metadata-only workTitle without a VBox advances revision and clears metadata without creating a VBox.
    {
        auto doc = handles_test::open_text(R"(<museScore version="5.00"><Score><Division>480</Division>
<metaTag name="workTitle">MetaOnly</metaTag>
<Part><Staff id="1"/><Instrument id="piano"/></Part><Staff id="1"><Measure><voice>
<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure></Staff></Score></museScore>)");
        REQUIRE(doc);
        auto &score = master_of(**doc);
        REQUIRE(!score.first()->is_v_box());
        REQUIRE(score.meta_tag("workTitle") == "MetaOnly");
        const auto rev = (*doc)->revision();
        REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = ""}))));
        CHECK((*doc)->revision() == rev + 1);
        CHECK(!score.first()->is_v_box());
        CHECK(score.get_text(TextStyleType::TITLE) == nullptr);
        CHECK(score.meta_tag("workTitle").empty());

        auto reopened = handles_test::reopen(**doc);
        REQUIRE(reopened);
        auto &reopened_score = master_of(**reopened);
        CHECK(!reopened_score.first()->is_v_box());
        CHECK(reopened_score.get_text(TextStyleType::TITLE) == nullptr);
        CHECK(reopened_score.meta_tag("workTitle").empty());
    }

    // Setting a title then clearing it removes the Text live and matches save/reopen.
    {
        auto doc = blank_pair();
        REQUIRE(doc);
        auto &score = master_of(**doc);
        REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = "Old"}))));
        REQUIRE(score.first()->is_v_box());
        REQUIRE(score.get_text(TextStyleType::TITLE) != nullptr);
        CHECK(score.get_text(TextStyleType::TITLE)->plain_text() == "Old");
        CHECK(score.meta_tag("workTitle") == "Old");

        const auto rev = (*doc)->revision();
        REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = ""}))));
        CHECK((*doc)->revision() == rev + 1);
        CHECK(score.get_text(TextStyleType::TITLE) == nullptr);
        CHECK(score.meta_tag("workTitle").empty());

        auto reopened = handles_test::reopen(**doc);
        REQUIRE(reopened);
        auto &reopened_score = master_of(**reopened);
        CHECK(reopened_score.first()->is_v_box());
        CHECK(reopened_score.get_text(TextStyleType::TITLE) == nullptr);
        CHECK(reopened_score.meta_tag("workTitle").empty());
    }

    // Reading an MSCX with an empty Text inside VBox discards and destroys it cleanly.
    {
        auto doc = handles_test::open_text(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="piano"/></Part><Staff id="1">
<VBox><Text><style>title</style><text></text></Text></VBox>
<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure></Staff></Score></museScore>)");
        REQUIRE(doc);
        auto &score = master_of(**doc);
        REQUIRE(score.first()->is_v_box());
        CHECK(score.get_text(TextStyleType::TITLE) == nullptr);
    }
}

TEST("TextOps/SetScoreInfoPropagatesToLinkedExcerpts") {
    using namespace engrave::score;

    auto doc = doc_with_part("violin");
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = "Old"}, GenerateExcerpts{loia::Vec<Ref>::of(PartIndex{0})}))));

    auto &master = master_of(**doc);
    REQUIRE(!master.excerpts().empty());
    Score *excerpt = master.excerpts().front()->excerpt_score();
    REQUIRE(excerpt != nullptr);
    REQUIRE(master.get_text(TextStyleType::TITLE) != nullptr);
    REQUIRE(excerpt->get_text(TextStyleType::TITLE) != nullptr);
    CHECK(master.get_text(TextStyleType::TITLE)->plain_text() == "Old");
    CHECK(excerpt->get_text(TextStyleType::TITLE)->plain_text() == "Old");

    // Updating the title propagates to both master and linked excerpt header Text and survives save/reopen.
    REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = "New"}))));
    CHECK(master.get_text(TextStyleType::TITLE)->plain_text() == "New");
    CHECK(excerpt->get_text(TextStyleType::TITLE)->plain_text() == "New");

    auto reopened = handles_test::reopen(**doc);
    REQUIRE(reopened);
    auto &reopened_master = master_of(**reopened);
    REQUIRE(!reopened_master.excerpts().empty());
    Score *reopened_excerpt = reopened_master.excerpts().front()->excerpt_score();
    REQUIRE(reopened_excerpt != nullptr);
    REQUIRE(reopened_master.get_text(TextStyleType::TITLE) != nullptr);
    REQUIRE(reopened_excerpt->get_text(TextStyleType::TITLE) != nullptr);
    CHECK(reopened_master.get_text(TextStyleType::TITLE)->plain_text() == "New");
    CHECK(reopened_excerpt->get_text(TextStyleType::TITLE)->plain_text() == "New");

    // Clearing the title removes both master and linked excerpt header Text and survives save/reopen.
    REQUIRE(!refused((*doc)->edit(make_batch(SetScoreInfo{.title = ""}))));
    CHECK(master.get_text(TextStyleType::TITLE) == nullptr);
    CHECK(excerpt->get_text(TextStyleType::TITLE) == nullptr);

    auto reopened_cleared = handles_test::reopen(**doc);
    REQUIRE(reopened_cleared);
    auto &cleared_master = master_of(**reopened_cleared);
    REQUIRE(!cleared_master.excerpts().empty());
    Score *cleared_excerpt = cleared_master.excerpts().front()->excerpt_score();
    REQUIRE(cleared_excerpt != nullptr);
    CHECK(cleared_master.get_text(TextStyleType::TITLE) == nullptr);
    CHECK(cleared_excerpt->get_text(TextStyleType::TITLE) == nullptr);
}

} // namespace
