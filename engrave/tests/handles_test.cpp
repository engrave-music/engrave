#include <stdlib.h>

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.draw;
import engrave;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.api.internal;
import engrave.test_core;

using namespace handles_test;

TEST("Handles/H1Inventory") {
    const loia::String inventory_path = engrave::fs::join(engrave::test::source_root(), "engrave/tests/handle_inventory.json");
    REQUIRE(!g_corpus.empty());
    loia::BTreeMap<loia::String, Evidence> evidence;

    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        INFO("{}", path.c_str());
        const loia::StrView fname = engrave::fs::filename(path);
        inventory_evidence(**document, fname, evidence);
    }

    // Not only what the corpus shows: a type an operation can create is measured too,
    // so adding an Add pair or a creating operation fails here until the inventory says
    // what class the new type has.
    loia::HashSet<loia::String> created;
    if (auto document = created_types_document(created)) {
        INFO("types created through the edit API");
        inventory_evidence(**document, "created", evidence);
    }
    for (const char *type :
         {"Articulation", "Chord", "Clef", "Dynamic", "Fermata",   "HairPin",    "LayoutBreak", "Lyrics", "Measure", "Note", "Part",
          "Rest",         "Score", "Slur", "Staff",   "StaffText", "SystemText", "Tempo",       "Tie",    "Tuplet",  "VBox"}) {
        CHECK(created.contains(loia::StrView(type)), "the edit API did not create a {}; does it still create one?", type);
    }
    REQUIRE(!evidence.empty(), "no corpus score opens");

    loia::BTreeMap<loia::String, loia::String> observed;
    for (const auto &[type, row] : evidence) {
        if (type == "Segment") {
            observed[type] = class_name(IdClass::ADDRESS);
        } else if (row.assigned > 0) {
            // The walk hands this type out, so every id it gave must survive a save.
            if (row.kept != row.assigned) {
                CHECK(false, "{}: only {} of {} ids survived a save", type, row.kept, row.assigned);
                continue;
            }
            observed[type] = class_name(IdClass::PERSISTED);
        } else {
            // The walk hands nothing out for this type, so only its declared class is left
            // to pin: an element layout builds, one an address reaches, or one whose id
            // only the file carries.
            observed[type] = class_name(row.declared);
        }
        CHECK(class_name(row.declared) == observed[type], "{} is declared {}, the corpus shows {}", type, class_name(row.declared),
              observed[type]);
    }

    if (g_update_inventory) {
        loia::JsonObject types = loia::JsonObject::sorted();
        // A row this run did not see is kept: the corpus a regeneration is run with is no
        // reason to forget what the walk was measured to do with a type.
        if (engrave::fs::is_regular_file(inventory_path)) {
            const loia::String old_text = read_text(inventory_path);
            const auto old = engrave::runtime::parse_sorted_json(old_text.view());
            if (old && old->contains("types")) {
                int kept = 0;
                for (const auto &[type, value] : engrave::runtime::json_at(*old, "types").members()) {
                    types.set(type.view(), value);
                    if (!observed.contains(type)) ++kept;
                }
                if (kept) loia::println("kept {} row(s) this corpus did not show", kept);
            }
        }
        for (const auto &[type, value] : observed) types.set(type.view(), value);
        engrave::runtime::Json document = engrave::runtime::sorted_json_obj({
            {"note", "The id class of every element type the corpus shows or an operation can create. persisted: the "
                     "writer stores its id and a reload restores it; layout: created by layout, so the next pass hands "
                     "out a new id; address: reached through an Address instead; session: alive in memory but not "
                     "written. This test fails when a type is missing here or its class changed."},
            {"types", engrave::runtime::Json(loia::move(types))},
        });
        const loia::String dumped = engrave::runtime::dump_json(document, 2) + '\n';
        REQUIRE(engrave::fs::write_file_string(inventory_path, dumped));
        loia::println("wrote {} types to {}", observed.size(), inventory_path);
        return;
    }

    REQUIRE(engrave::fs::is_regular_file(inventory_path), "no {}; run --update-inventory", inventory_path.c_str());
    const loia::String inventory_text = read_text(inventory_path);
    const auto inventory = engrave::runtime::parse_sorted_json(inventory_text.view());
    REQUIRE(inventory, "{} is not JSON", inventory_path.c_str());
    const auto &declared = engrave::runtime::json_at(*inventory, "types");
    for (const auto &[type, value] : observed) {
        REQUIRE(declared.contains(type.view()), "{} is unclassified ({}); add it to {}", type, value, inventory_path.c_str());
        CHECK(engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(declared, type.view())) == value, "the class of {} changed",
              type);
    }
    for (const auto &[type, value] : declared.members()) {
        loia::ignore = value;
        if (!observed.contains(type)) loia::println("note: {} is no longer in the corpus", type);
    }
}

TEST("Handles/H2IdsBeforeTheFirstSave") {
    REQUIRE(!g_corpus.empty());
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        INFO("{}", path.c_str());
        expect_first_ids(**document);
    }

    const auto templates = g_engine->templates();
    REQUIRE(templates.size() >= 40u);
    for (const auto &info : templates) {
        auto document = g_engine->create_document({.template_path = info.path});
        REQUIRE(document, "{}: {}", info.id.c_str(), document.error().message.c_str());
        INFO("{}", ("template " + info.id).c_str());
        expect_first_ids(**document);
    }
}

// --- H3 -------------------------------------------------------------------

TEST("Handles/H3IdsSurviveSaveAndRestore") {
    REQUIRE(!g_corpus.empty());
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        INFO("{}", path.c_str());
        const auto before = element_map(**document);
        CHECK(!before.empty());

        auto reloaded = reopen(**document);
        if (!reloaded) continue;
        expect_same_ids(before, element_map(**reloaded), "a save and reload");

        // A snapshot restore is the same write and read again.
        auto restored = reopen(**reloaded);
        if (!restored) continue;
        expect_same_ids(before, element_map(**restored), "the second round trip");
        expect_inv(**reloaded);
        expect_inv(**restored);
    }
}

// --- H4 -------------------------------------------------------------------

TEST("Handles/H4ExportLeavesIdsAndRevisionAlone") {
    REQUIRE(!g_corpus.empty());
    for (const auto &path : g_corpus) {
        auto document = open_path(path);
        if (!document) continue;
        INFO("{}", path.c_str());
        const auto before = element_map(**document);
        const loia::String first = export_mscz(**document);
        const loia::String second = export_mscz(**document);
        CHECK(!first.empty());
        CHECK(unzip_entries(first) == unzip_entries(second), "two exports of one score differ");
        CHECK(element_map(**document) == before, "an export changed an id");
        CHECK((*document)->revision() == 1u);
        expect_inv(**document);
    }
}

// --- H5 -------------------------------------------------------------------

TEST("Handles/H5aLinksAcrossExcerpts") {
    // Excerpt generation links a part's elements as clones in the excerpt score.  It needs
    // notes to link, which a template-built score has none of, so the corpus is the source.
    int checked = 0;
    for (const auto &path : g_corpus) {
        if (engrave::fs::extension(path) != ".mscx") continue;
        auto document = open_path(path);
        if (!document) continue;
        INFO("{}", path.c_str());
        MasterScore &master = master_of(**document);
        if (master.excerpts().empty()) REQUIRE(engrave::runtime::generate_score_excerpts(&master).has_value());
        if (master.excerpts().empty()) continue;
        engrave::assign_missing_ids(master);

        // A note of the master and its clone in an excerpt: any note whose link group holds
        // a note of another score.
        Note *master_note = nullptr;
        Note *excerpt_note = nullptr;
        for (const engrave::LiveId &entry : engrave::live_ids(master)) {
            if (master_note || entry.object->type() != ElementType::NOTE) continue;
            if (entry.object->score() != &master) continue; // the master's own note, not a clone
            for (EngravingObject *linked : entry.object->link_list()) {
                if (!linked->is_note() || linked->score() == &master) continue;
                master_note = engrave::score::to_note(entry.object);
                excerpt_note = engrave::score::to_note(linked);
                break;
            }
        }
        if (!master_note || !excerpt_note) continue;
        ++checked;

        const ElementId master_id = engine_id(*master_note);
        const ElementId excerpt_id = engine_id(*excerpt_note);
        CHECK(master_note->eid() != excerpt_note->eid(), "the excerpt clone shares the master's id");
        CHECK(live(master, master_id));
        CHECK(live(master, excerpt_id));

        // A property set on the master propagates to the excerpt clone.
        const engrave::base::draw::Color red(255, 0, 0);
        commit(master, [&](MasterScore &) {
            master_note->change_property(engrave::score::Pid::COLOR, red, engrave::score::PropertyFlags::NOSTYLE);
        });
        CHECK(excerpt_note->color() == red, "the property did not reach the linked element");
        CHECK(live(master, master_id), "a property edit lost the element's id");

        REQUIRE((*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{engrave::Remove{master_id}})}));
        CHECK(!live(master, master_id), "the removed element still resolves");
        CHECK(!live(master, excerpt_id), "the linked clone survived the removal");
        expect_inv(**document);
        break; // one linked score is what this test needs; the first with notes is enough
    }
    CHECK(checked > 0, "no corpus score has a linked note");
}

TEST("Handles/H5bRemovingAPartLeavesNoId") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    MasterScore &master = master_of(**document);
    // A save gives the parts and their staves their ids.
    CHECK(!export_mscz(**document).empty());
    expect_inv(**document);

    loia::HashSet<loia::String> seen;
    for (const engrave::LiveId &entry : engrave::live_ids(master)) seen.insert(engrave::to_string(entry.id));

    const engrave::score::InstrumentIndex index = engrave::score::search_template_index_for_id(loia::String("piano"));
    REQUIRE(index.instr_template != nullptr);
    for (int round = 0; round < 3; ++round) {
        master.append_part(index.instr_template);
        REQUIRE(master.parts().size() > 1u);
        Part *part = master.parts().back();
        engrave::assign_missing_ids(master);
        const ElementId part_id = engine_id(*part);
        CHECK(seen.insert(engrave::to_string(part_id)).second, "a new part inherited an id");
        for (Staff *staff : part->staves()) {
            if (!staff->eid().is_valid()) continue;
            CHECK(seen.insert(id_text(*staff)).second, "a new staff inherited an id");
        }
        expect_inv(**document);

        master.cmd_remove_part(part);
        engrave::assign_missing_ids(master);
        expect_inv(**document);
        CHECK(!live(master, part_id), "the removed part still resolves");
    }

    // An excerpt is a score, not an element, and leaves no entry either.
    if (master.excerpts().empty()) REQUIRE(engrave::runtime::generate_score_excerpts(&master).has_value());
    REQUIRE(!master.excerpts().empty());
    engrave::assign_missing_ids(master);
    engrave::score::Excerpt *excerpt = master.excerpts().front();
    const ElementId excerpt_id = engine_id(*excerpt->excerpt_score());
    expect_inv(**document);
    master.remove_excerpt(excerpt);
    delete excerpt;
    engrave::assign_missing_ids(master);
    expect_inv(**document);
    CHECK(!live(master, excerpt_id), "the removed excerpt still resolves");

    // The same round through the edit API: a part and its staves get fresh ids and
    // leave none behind.
    for (int round = 0; round < 3; ++round) {
        auto added = (*document)->edit(engrave::Batch{loia::Vec<engrave::Op>::of(engrave::Op{engrave::AddPart{"piano", loia::nullopt}})});
        REQUIRE(added, "{}", added.error().message.c_str());
        REQUIRE(!added->ops.empty());
        REQUIRE(!added->ops.front().created.empty());
        const ElementId part_id = *added->ops.front().created.front();
        for (const auto &id : added->ops.front().created) {
            REQUIRE(id, "a created part or staff has no id");
            CHECK(seen.insert(engrave::to_string(*id)).second, "a new part or staff inherited an id");
        }
        expect_inv(**document);

        auto removed = (*document)->edit(engrave::Batch{loia::Vec<engrave::Op>::of(engrave::Op{engrave::RemovePart{part_id}})});
        REQUIRE(removed, "{}", removed.error().message.c_str());
        expect_inv(**document);
        CHECK(!live(master, part_id), "the removed part still resolves");
    }
}

// --- H8 -------------------------------------------------------------------

TEST("Handles/H8ReplacedElementsLoseTheirId") {
    auto document = open_with(ElementType::CLEF);
    REQUIRE(document, "no corpus score has a clef with an id");
    MasterScore &master = master_of(**document);

    // A ChangeElement swaps the element for a new one: the old id goes, and a new one
    // takes its place at the same position.
    EngravingItem *clef = engrave::score::to_engraving_item(first_live(master, ElementType::CLEF));
    REQUIRE(clef != nullptr);
    Measure *measure = master.tick2measure(clef->tick());
    REQUIRE(measure != nullptr);
    Segment *clef_segment = nullptr;
    for (Segment *segment = measure->first(); segment && !clef_segment; segment = segment->next()) {
        if (segment->element(clef->track()) == clef) clef_segment = segment;
    }
    REQUIRE(clef_segment != nullptr, "no segment holds the clef");
    const ElementId clef_id = engine_id(*clef);
    const auto before = engrave::live_ids(master);
    commit(master, [&](MasterScore &) {
        auto *replacement = engrave::score::Factory::create_clef(clef_segment);
        replacement->set_clef_type(engrave::score::ClefType::F);
        replacement->set_track(clef->track());
        engrave::score::mutate_replace_element(clef, replacement);
    });
    const engrave::IdDiff diff = engrave::diff_ids(before.as_span(), engrave::live_ids(master).as_span());
    CHECK(!diff.replaced.empty(), "the replaced clef kept its id");
    CHECK(!diff.created.empty());
    for (const ElementId &id : diff.replaced) {
        CHECK(!live(master, id), "a replaced id still resolves");
    }
    CHECK(!live(master, clef_id), "the replaced clef still resolves");
    expect_inv(**document);

    // A duration change keeps a chord whose new length fits where it is (the length is
    // a property then) and rebuilds it otherwise; either way the diff and the resolver
    // agree on whether the old id still names the chord.
    engrave::score::ChordRest *chord_rest = engrave::score::to_chord_rest(first_live(master, ElementType::CHORD));
    REQUIRE(chord_rest != nullptr, "the walk hands out no chord");
    const ElementId chord_id = engine_id(*chord_rest);
    const auto before_change = engrave::live_ids(master);
    commit(master, [&](MasterScore &) { master.change_c_rlen(chord_rest, engrave::score::Fraction(1, 2)); });
    const engrave::IdDiff change = engrave::diff_ids(before_change.as_span(), engrave::live_ids(master).as_span());
    const bool dropped = loia::contains(change.replaced.as_span(), chord_id) || loia::contains(change.removed.as_span(), chord_id);
    CHECK(live(master, chord_id) != dropped, "the diff and the resolver disagree about the chord");
    expect_inv(**document);
}

TEST("Handles/H9DuplicateIdsInTheInput") {
    const CraftedInput input = crafted_input();
    if (input.master.empty()) SKIP("no imported corpus score to write a current MSCX from");
    const auto types = id_types(input.master);
    REQUIRE(types.size() >= 4u);

    // (a) two elements of the same type claim one id, (b) two types share one id.  Only
    // ids the file itself carries can be duplicated.
    const auto spans = eid_spans(input.master);
    loia::HashSet<loia::String> in_file;
    for (const auto &[start, end] : spans) in_file.insert(input.master.substr(start, end - start));
    loia::BTreeMap<loia::String, loia::Vec<loia::String>> by_type;
    for (const auto &[id, type] : types) {
        if (in_file.contains(id)) by_type[type].push_back(id);
    }
    loia::String same_a;
    loia::String same_b;
    loia::String other;
    loia::String same_type;
    for (const auto &[type, ids] : by_type) {
        if (!same_a.empty() || ids.size() < 2) continue;
        same_type = type;
        same_a = ids[0];
        same_b = ids[1];
    }
    for (const auto &[type, ids] : by_type) {
        if (ids.empty() || type == same_type) continue;
        other = ids.front();
        break;
    }
    REQUIRE(!same_b.empty(), "no two elements share a type");
    REQUIRE(!other.empty(), "the score has only one element type");

    // (a) two elements of the same type claim one id, (b) two types share one id.  Only
    // ids the file itself carries can be duplicated, and only where the reader keeps both
    // elements: it replaces some of what it read (a measure it rebuilt, for one).
    loia::String duplicate;
    for (const auto &[type, ids] : by_type) {
        if (ids.size() < 2) continue;
        loia::String candidate = with_copied_id(input.master, ids[1], ids[0]);
        if (candidate == input.master || !reader_sees_duplicate(candidate)) continue;
        duplicate = loia::move(candidate);
        break;
    }
    REQUIRE(!duplicate.empty(), "no two elements of one type that the reader keeps share an id");
    expect_repaired(duplicate);

    bool crossed = false;
    for (const auto &[from_type, from_ids] : by_type) {
        for (const auto &[to_type, to_ids] : by_type) {
            if (from_type == to_type || from_ids.empty() || to_ids.empty()) continue;
            loia::String candidate = with_copied_id(input.master, from_ids.front(), to_ids.front());
            if (candidate == input.master || !reader_sees_duplicate(candidate)) continue;
            expect_repaired(candidate);
            crossed = true;
            break;
        }
        if (crossed) break;
    }
    CHECK(crossed, "two types cannot be given one id");

    // (c) an element a <linkedTo> names appears twice: the link still has one target.
    if (!input.excerpt.empty()) {
        constexpr loia::StrView open_tag = "<linkedTo>";
        if (const auto at = input.excerpt.find(open_tag)) {
            const loia::usize start = *at + open_tag.size();
            const auto close = input.excerpt.find("</linkedTo>", start);
            REQUIRE(close);
            const loia::String target = input.excerpt.substr(start, *close - start);
            const auto excerpt_types = id_types(input.excerpt);
            const auto candidate =
                loia::find_if(excerpt_types.begin(), excerpt_types.end(), [&target](const auto &entry) { return entry.first != target; });
            REQUIRE(candidate != excerpt_types.end());
            expect_repaired(with_copied_id(input.excerpt, candidate->first, target));
        }
    }
}

// --- H10 ------------------------------------------------------------------

TEST("Handles/H10MalformedIdsInTheInput") {
    const CraftedInput input = crafted_input();
    if (input.master.empty()) SKIP("no imported corpus score to write a current MSCX from");
    const loia::String &source = input.master;
    const auto spans = eid_spans(source);
    REQUIRE(spans.size() >= 8u);
    const loia::usize victim = 5;

    const auto malformed = loia::Vec<loia::StrView>::of("",                          // empty
                                                        "A",                         // no separator
                                                        "A_B_C",                     // three halves
                                                        "!_A",                       // a character outside the alphabet
                                                        "AAAAAAAAAAAA_AAAAAAAAAAAA", // halves longer than 11 characters
                                                        "_"                          // two empty halves
    );
    for (const loia::StrView value : malformed) {
        INFO("eid '{}'", value);
        const loia::String text = with_eid(source, victim, value);
        REQUIRE(text != source);
        auto document = open_text(text);
        REQUIRE(document);
        MasterScore &master = master_of(**document);
        CHECK(master.eid_register()->repairs().malformed == 1u);
        CHECK(warned_about(**document, "malformed"));
        CHECK(!engrave::live_ids(master).empty());
        expect_inv(**document);
        // The element got a fresh id, so a caller can still name it.
        CHECK(live(master, engrave::live_ids(master).front().id));

        auto strict = g_engine->open(as_bytes(text), {.strict_ids = true});
        REQUIRE(!strict, "strict ids accepted '{}'", value);
        CHECK(strict.error().code == ErrorCode::INVALID_INPUT);
    }

    // Two texts that differ but decode to one id: a half keeps its low 64 bits, so
    // the top two bits of an 11-character half do not count.
    const loia::String colliding = with_eid(with_eid(source, victim, "AAAAAAAAAAP_AAAAAAAAAAP"), victim + 1, "AAAAAAAAAAf_AAAAAAAAAAf");
    auto document = open_text(colliding);
    REQUIRE(document);
    CHECK(master_of(**document).eid_register()->repairs().duplicate == 1u);
    expect_inv(**document);
}

TEST("Handles/LegacyMalformedEidAndMissingSpannerPayload") {
    constexpr loia::StrView bad_eid_460 = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.60">
  <Score>
    <Part id="1">
      <Staff><StaffType group="pitched"><name>stdNormal</name></StaffType></Staff>
      <Instrument id="piano"><trackName>Piano</trackName></Instrument>
    </Part>
    <Staff id="1">
      <Measure>
        <voice>
          <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
          <Chord>
            <eid>!_A</eid>
            <durationType>whole</durationType>
            <Note><pitch>60</pitch><tpc>14</tpc></Note>
          </Chord>
        </voice>
      </Measure>
    </Staff>
  </Score>
</museScore>
)";
    auto repaired = open_text(bad_eid_460);
    REQUIRE(repaired);
    CHECK(master_of(**repaired).eid_register()->repairs().malformed == 1u);
    auto strict = g_engine->open(as_bytes(bad_eid_460), {.strict_ids = true});
    REQUIRE(!strict);
    CHECK(strict.error().code == ErrorCode::INVALID_INPUT);

    // Matching start/end legacy Slur connectors without a <Slur> payload must not crash.
    constexpr loia::StrView missing_payload_460 = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.60">
  <Score>
    <Part id="1">
      <Staff><StaffType group="pitched"><name>stdNormal</name></StaffType></Staff>
      <Instrument id="piano"><trackName>Piano</trackName></Instrument>
    </Part>
    <Staff id="1">
      <Measure>
        <voice>
          <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
          <Chord>
            <durationType>half</durationType>
            <Spanner type="Slur">
              <next><location><fractions>1/2</fractions></location></next>
            </Spanner>
            <Note><pitch>60</pitch><tpc>14</tpc></Note>
          </Chord>
          <Chord>
            <durationType>half</durationType>
            <Spanner type="Slur">
              <prev><location><fractions>-1/2</fractions></location></prev>
            </Spanner>
            <Note><pitch>62</pitch><tpc>16</tpc></Note>
          </Chord>
        </voice>
      </Measure>
    </Staff>
  </Score>
</museScore>
)";
    auto safe = open_text(missing_payload_460);
    REQUIRE(safe);
    expect_inv(**safe);
}

// --- H11 ------------------------------------------------------------------

TEST("Handles/H11StaleHandles") {
    REQUIRE(g_corpus.size() >= 2u);
    const auto path = corpus_file({".mscx"});
    REQUIRE(!path.empty());
    ElementId id;
    {
        auto document = open_path(path);
        REQUIRE(document);
        Note *note = first_note(master_of(**document));
        REQUIRE(note != nullptr);
        id = engine_id(*note);
        CHECK(live(master_of(**document), id));
        expect_inv(**document);
    }

    // Ids are document-scoped: the same file opened twice hands out the same ids, so
    // an id of the closed document is a documented false match in the new one.
    auto same = open_path(path);
    REQUIRE(same);
    MasterScore &master = master_of(**same);
    const auto same_ids = engrave::live_ids(master);
    const bool present = loia::any_of(same_ids.as_span(), [&id](const engrave::LiveId &entry) { return entry.id == id; });
    CHECK(present == live(master, id), "the same file gave a different id set, or the id resolves differently");

    // An id of another document is not found.
    auto other = open_path(corpus_file({".musicxml"}));
    REQUIRE(other);
    MasterScore &other_master = master_of(**other);
    loia::HashSet<loia::String> other_texts;
    for (const engrave::LiveId &entry : engrave::live_ids(other_master)) other_texts.insert(engrave::to_string(entry.id));
    int checked = 0;
    for (const engrave::LiveId &entry : same_ids) {
        if (other_texts.contains(engrave::to_string(entry.id))) continue;
        const auto resolved = engrave::resolve(other_master, entry.id);
        REQUIRE(!resolved, "another document's id resolves");
        CHECK(resolved.error().code == ErrorCode::NOT_FOUND);
        ++checked;
        break;
    }
    CHECK(checked == 1);

    // An id the snapshot path preserved still works.
    auto restored = reopen(**same);
    REQUIRE(restored);
    CHECK(live(master_of(**restored), id));

    // Generated and layout elements never carry an id, so no caller can hold one.
    for (EngravingObject *object : engrave::document_objects(master)) {
        if (engrave::id_class(*object) == IdClass::PERSISTED) continue;
        if (engrave::id_class(*object) == IdClass::SESSION) continue; // the file stores one
        CHECK(!object->eid().is_valid(), "{} has an id", object_name(*object));
    }
    for (EngravingObject *object : engrave::document_objects(master)) {
        if (!object->is_engraving_item() || !static_cast<EngravingItem &>(*object).generated()) continue;
        CHECK(!engrave::takes_id(*object), "{} is handed out", object_name(*object));
    }
    expect_inv(**same);
}

// --- H12 ------------------------------------------------------------------

TEST("Handles/H12Addresses") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    MasterScore &master = master_of(**document);

    Segment *segment = first_segment(master, SegmentType::CHORD_REST);
    REQUIRE(segment != nullptr);
    const auto address = engrave::address_of(*segment);
    REQUIRE(address, "a chord-rest segment has no address");
    const auto first = engrave::resolve(master, *address);
    REQUIRE(first, "{}", first.error().message.c_str());
    CHECK(first->object == segment);
    CHECK(first->writable);

    // Unrelated edits leave the address alone.
    Note *note = first_note(master);
    REQUIRE(note != nullptr);
    commit(master, [&](MasterScore &) {
        note->change_property(engrave::score::Pid::COLOR, engrave::base::draw::Color(0, 0, 255), engrave::score::PropertyFlags::NOSTYLE);
    });
    const auto second = engrave::resolve(master, *address);
    REQUIRE(second, "{}", second.error().message.c_str());
    CHECK(second->object == segment);

    // The address fails once its measure is gone.
    Measure *measure = segment->measure()->next_measure();
    if (!measure) measure = segment->measure();
    Segment *doomed = measure->first(SegmentType::CHORD_REST);
    REQUIRE(doomed != nullptr);
    const auto doomed_address = engrave::address_of(*doomed);
    REQUIRE(doomed_address);
    commit(master, [&](MasterScore &) { master.delete_measures(measure, measure); });
    const auto gone = engrave::resolve(master, *doomed_address);
    CHECK(!gone, "an address of a removed measure still resolves");
    expect_inv(**document);

    // Layout addresses are read-only and name the layout object. Edits no longer
    // lay out, so this direct resolve requests geometry the way get() does.
    master.ensure_layout();
    const auto page = engrave::resolve(master, engrave::PageAddress{.score = {}, .index = 0});
    REQUIRE(page, "{}", page.error().message.c_str());
    CHECK(!page->writable);
    REQUIRE(page->object->type() == ElementType::PAGE);
    const auto page_address = engrave::address_of(*page->object);
    REQUIRE(page_address);
    const auto page_again = engrave::resolve(master, *page_address);
    REQUIRE(page_again);
    CHECK(page_again->object == page->object);

    const auto system = engrave::resolve(master, engrave::SystemAddress{.score = {}, .page = 0, .index = 0});
    REQUIRE(system, "{}", system.error().message.c_str());
    CHECK(!system->writable);
    REQUIRE(system->object->type() == ElementType::SYSTEM);
    const auto system_address = engrave::address_of(*system->object);
    REQUIRE(system_address);
    const auto system_again = engrave::resolve(master, *system_address);
    REQUIRE(system_again);
    CHECK(system_again->object == system->object);

    // A missing position is a stale handle, an unknown kind a caller error.
    const auto missing = engrave::resolve(master, engrave::PageAddress{.score = {}, .index = 9999});
    REQUIRE(!missing);
    CHECK(missing.error().code == ErrorCode::STALE_HANDLE);
    auto bad_kind = loia::get<engrave::SegmentAddress>(*address);
    bad_kind.kind = "NoSuchSegment";
    const auto bad = engrave::resolve(master, engrave::Address{bad_kind});
    REQUIRE(!bad);
    CHECK(bad.error().code == ErrorCode::INVALID_ARGUMENT);
}

TEST("Handles/SegmentTicksValidateBeforeResolvingOrEditing") {
    const auto fixture =
        loia::find_if(g_corpus.as_span(), [](const auto &path) { return engrave::fs::filename(path) == "linked_parts.mscx"; });
    REQUIRE(fixture != g_corpus.end());
    auto document = open_path(*fixture);
    REQUIRE(document);
    MasterScore &master = master_of(**document);
    Segment *segment = first_segment(master, SegmentType::CHORD_REST);
    REQUIRE(segment != nullptr);
    const auto resolved_address = engrave::address_of(*segment);
    REQUIRE(resolved_address);
    auto address = loia::get<engrave::SegmentAddress>(*resolved_address);
    REQUIRE(address.tick.num == 0);
    const loia::i64 low = loia::min_value<int>();
    const loia::i64 high = loia::max_value<int>();

    // The entire component range is accepted, including unreduced zero.
    for (const auto tick : {engrave::Fraction{0, 1}, {0, high - 1}, {0, high}}) {
        address.tick = tick;
        const auto found = engrave::resolve(master, engrave::Address{address});
        REQUIRE(found, "{}{}{}: {}", tick.num, '/', tick.den, found.error().message.c_str());
        CHECK(found->object == segment);
        CHECK((*document)->get(engrave::Ref{engrave::Address{address}}));
    }
    for (const auto tick : {engrave::Fraction{low, 1}, {low + 1, 1}, {high - 1, 1}, {high, 1}}) {
        address.tick = tick;
        const auto found = (*document)->get(engrave::Ref{engrave::Address{address}});
        REQUIRE(!found);
        CHECK(found.error().code == ErrorCode::STALE_HANDLE);
    }
    // Equivalent large fractions must still resolve a nonzero position in a
    // later measure, without overflowing the measure-relative lookup.
    Measure *later_measure = segment->measure()->next_measure();
    REQUIRE(later_measure != nullptr);
    Segment *later_segment = later_measure->first(SegmentType::CHORD_REST);
    REQUIRE(later_segment != nullptr);
    const auto later_address = engrave::address_of(*later_segment);
    REQUIRE(later_address);
    auto equivalent = loia::get<engrave::SegmentAddress>(*later_address);
    REQUIRE(equivalent.tick.num > 0);
    const loia::i64 scale = loia::min(high / equivalent.tick.num, high / equivalent.tick.den);
    REQUIRE(scale > 1);
    equivalent.tick.num *= scale;
    equivalent.tick.den *= scale;
    const auto same_position = engrave::resolve(master, engrave::Address{equivalent});
    REQUIRE(same_position, "{}", same_position.error().message.c_str());
    CHECK(same_position->object == later_segment);

    // Adding two int fractions can leave 64-bit engine terms. The exact
    // absolute position is 2/1, not the wrapped numerator -4.
    const auto old_measure_tick = later_measure->tick();
    const auto old_relative_tick = later_segment->rtick();
    later_measure->set_tick(engrave::score::Fraction(static_cast<int>(high), static_cast<int>(high - 1)));
    later_segment->set_rtick(engrave::score::Fraction(static_cast<int>(high - 2), static_cast<int>(high - 1)));
    const auto wide_address = engrave::address_of(*later_segment);
    equivalent.tick = {2, 1};
    const auto wide_position = engrave::resolve(master, engrave::Address{equivalent});
    equivalent.tick = {-4, high - 1};
    const auto wrapped_position = engrave::resolve(master, engrave::Address{equivalent});
    later_measure->set_tick(engrave::score::Fraction(1, static_cast<int>(high - 1)));
    later_segment->set_rtick(engrave::score::Fraction(1, static_cast<int>(high)));
    const auto unrepresentable_address = engrave::address_of(*later_segment);
    later_measure->set_tick(old_measure_tick);
    later_segment->set_rtick(old_relative_tick);
    REQUIRE(wide_address);
    const auto written_tick = loia::get<engrave::SegmentAddress>(*wide_address).tick;
    CHECK(written_tick.num == 2);
    CHECK(written_tick.den == 1);
    REQUIRE(wide_position, "{}", wide_position.error().message.c_str());
    CHECK(wide_position->object == later_segment);
    REQUIRE(!wrapped_position);
    CHECK(wrapped_position.error().code == ErrorCode::STALE_HANDLE);
    CHECK(!unrepresentable_address);

    for (const auto tick : {engrave::Fraction{low - 1, 1},
                            {high + 1, 1},
                            {4294967296LL, 1},
                            {loia::min_value<loia::i64>(), 1},
                            {loia::max_value<loia::i64>(), 1},
                            {0, high + 1},
                            {0, loia::max_value<loia::i64>()},
                            {0, 0},
                            {0, -1},
                            {0, loia::min_value<loia::i64>()}}) {
        address.tick = tick;
        const auto found = (*document)->get(engrave::Ref{engrave::Address{address}});
        REQUIRE(!found, "{}{}{}", tick.num, '/', tick.den);
        CHECK(found.error().code == ErrorCode::INVALID_ARGUMENT);
    }

    // This used to wrap to tick zero and add text at the first segment.
    address.tick = {4294967296LL, 1};
    const auto before = (*document)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(before);
    const auto revision = (*document)->revision();
    const auto edit = (*document)->edit(
        {loia::Vec<engrave::Op>::of(engrave::Op{engrave::AddText{engrave::Address{address}, "staff", "wrong position"}})});
    REQUIRE(!edit);
    CHECK(edit.error().code == ErrorCode::INVALID_ARGUMENT);
    CHECK((*document)->revision() == revision);
    const auto after = (*document)->export_score({.format = engrave::Format::MSCX});
    REQUIRE(after);
    CHECK(*after == *before);

    // A foreign or missing measure keeps the usual handle error even if the
    // rest of the address is malformed.
    address.measure = {0, 0};
    const auto missing = (*document)->get(engrave::Ref{engrave::Address{address}});
    REQUIRE(!missing);
    CHECK(missing.error().code == ErrorCode::NOT_FOUND);
}

// --- H13 ------------------------------------------------------------------

TEST("Handles/H13DeterministicIds") {
    // The engine is one per process and deterministic ids are a process-global
    // switch, so the check runs in a child process of this same binary.
    REQUIRE(!g_deterministic, "already the deterministic child");
    loia::String command = "\"" + g_program + "\" --deterministic --filter=Handles/H13IdsWithDeterministicEngine";
#ifdef _WIN32
    command = "call " + command; // cmd strips the first quote of a command that starts with one
#endif
    for (const auto &argument : g_engine_args) command += " \"" + argument + "\"";
    const loia::String log = engrave::fs::join(engrave::fs::temp_directory_path().value_or("."), "engrave-handles-h13.log");
    command += " > \"" + log + "\" 2>&1";
    const int status = ::system(command.c_str());
    if (status != 0) {
        loia::eprintln("the deterministic child failed: {}\n{}", command, read_text(log));
    }
    CHECK(status == 0, "the deterministic child failed");
}

TEST("Handles/H13IdsWithDeterministicEngine") {
    if (!g_deterministic) SKIP("only meaningful in the --deterministic child");
    auto first = open_path(g_corpus.front());
    REQUIRE(first);
    auto second = open_path(g_corpus.front());
    REQUIRE(second);
    CHECK(element_map(**second) == element_map(**first), "two opens of one file disagree");
    expect_inv(**first);
    expect_inv(**second);
    auto carrier_document = open_text(R"(<museScore version="5.00"><Score><eid>B_B</eid>
      <Part><Staff id="1"/><Instrument><Channel/></Instrument></Part>
      <Staff id="1"><Measure><voice><Chord><durationType>whole</durationType>
      <Stem><userLen>1</userLen></Stem><Note><eid>C_C</eid><pitch>60</pitch><tpc>14</tpc></Note>
      </Chord></voice></Measure></Staff></Score></museScore>)");
    REQUIRE(carrier_document);
    auto &carrier_master = master_of(**carrier_document);
    auto *carrier_note = first_note(carrier_master);
    REQUIRE(carrier_note != nullptr);
    CHECK(carrier_note->eid().to_string() == "C_C");
    const auto *carrier = carrier_note->chord()->authored_overrides.carrier({engrave::score::AuthoredChildRole::STEM});
    REQUIRE(carrier != nullptr);
    CHECK(carrier->legacy_eid.to_string() != "C_C");
    auto restored = reopen(**carrier_document);
    REQUIRE(restored);
    CHECK(master_of(**restored).eid_register()->repairs().duplicate == 0u);
}

TEST("Handles/RegistryIdentityUpdatesKeepTheRuntimeHandle") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *note = first_note(master);
    REQUIRE(note != nullptr);
    auto &registry = *master.eid_register();
    const auto old_eid = note->eid();
    const auto handle = registry.handle_of(note);
    const auto replacement = registry.new_eid_for_item(note);
    REQUIRE(replacement != old_eid);
    CHECK(registry.handle_of(note) == handle);
    CHECK(registry.item_from_eid(old_eid) == nullptr);
    CHECK(registry.item_from_eid(replacement) == note);
    const auto repairs = registry.repairs().duplicate;
    CHECK(!registry.register_item_eid(replacement, &master));
    CHECK(registry.repairs().duplicate == repairs + 1);
    CHECK(registry.item_from_handle(handle) == note);
    CHECK(note->eid() == replacement);
    expect_inv(**document);
}

TEST("Handles/RegistryHandlesAreDocumentScopedAndReadOnly") {
    const auto path = corpus_file({".mscx"});
    auto first = open_path(path);
    auto second = open_path(path);
    REQUIRE(first);
    REQUIRE(second);
    auto &a = *master_of(**first).eid_register();
    auto &b = *master_of(**second).eid_register();
    auto *note = first_note(master_of(**first));
    REQUIRE(note != nullptr);
    const auto handle = a.handle_of(note);
    REQUIRE(handle.is_valid());
    CHECK(b.item_from_handle(handle) == nullptr);
    const auto before = a.entries();
    for (int i = 0; i != 100; ++i) {
        CHECK(a.item_from_handle(handle) == note);
        CHECK(a.item_from_eid(note->eid()) == note);
        CHECK(a.handle_of(note) == handle);
    }
    CHECK(a.entries() == before);
    CHECK(a.item_from_handle({}) == nullptr);
    auto invalid = handle;
    invalid.id.slot = loia::max_value<loia::u32>();
    CHECK(a.item_from_handle(invalid) == nullptr);
    invalid = handle;
    invalid.id = engrave::score::DomId::make(handle.id.slot, handle.id.generation() + 1u, handle.id.type());
    CHECK(a.item_from_handle(invalid) == nullptr);
    expect_inv(**first);
    expect_inv(**second);
}

TEST("Handles/DetachedButParentedSourceRejectsLookup") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *note = first_note(master);
    REQUIRE(note != nullptr);
    auto *chord = note->chord();
    auto &registry = *master.eid_register();
    auto *copy = note->clone();
    copy->assign_new_eid();
    const auto handle = registry.handle_of(copy);
    CHECK(registry.live_item(handle) == nullptr, "construction is not insertion");
    chord->add(copy);
    engrave::assign_missing_ids(master);
    const auto id = engrave::from_engine(copy->eid());
    CHECK(registry.live_item(handle) == copy);
    chord->remove(copy);
    CHECK(copy->ownership_parent() == chord);
    CHECK(registry.item_from_handle(handle) == copy, "detached roots remain alive until batch cleanup");
    const auto result = engrave::resolve(master, id);
    CHECK(!result);
    if (!result) CHECK(result.error().code == ErrorCode::STALE_HANDLE);
    chord->add(copy);
    CHECK(registry.handle_of(copy) == handle);
    CHECK(engrave::resolve(master, id));
    chord->remove(copy);
    delete copy;
    CHECK(registry.item_from_handle(handle) == nullptr);
    expect_inv(**document);
}

TEST("Handles/ClosedDocumentHandlesCannotResolveAfterReopen") {
    const auto path = corpus_file({".mscx"});
    auto first = open_path(path);
    REQUIRE(first);
    auto *note = first_note(master_of(**first));
    REQUIRE(note != nullptr);
    const auto handle = master_of(**first).eid_register()->handle_of(note);
    const auto eid = note->eid();
    first.reset();
    auto reopened = open_path(path);
    REQUIRE(reopened);
    auto &registry = *master_of(**reopened).eid_register();
    CHECK(registry.item_from_handle(handle) == nullptr);
    REQUIRE(registry.item_from_eid(eid) != nullptr);
    CHECK(registry.handle_of(registry.item_from_eid(eid)).document != handle.document);
    expect_inv(**reopened);
}

TEST("Handles/BatchDiffRetainsDestroyedIdentityAcrossSlotReuse") {
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *note = first_note(master);
    REQUIRE(note != nullptr);
    auto *chord = note->chord();
    const auto old_id = engine_id(*note);
    ElementId new_id;
    loia::Vec<engrave::api::Step> steps;
    steps.emplace_back([&](engrave::api::EditContext &) -> engrave::Result<void> {
        auto *replacement = note->clone();
        engrave::score::mutate_remove_element(note);
        delete note;
        replacement->assign_new_eid();
        chord->add(replacement);
        new_id = engine_id(*replacement);
        return {};
    });
    auto result = engrave::api::BatchGuard(**document).run(loia::move(steps));
    REQUIRE(result);
    CHECK(loia::contains(result->created.as_span(), new_id));
    CHECK(loia::contains(result->replaced.as_span(), old_id));
    CHECK(!engrave::resolve(master, old_id));
    CHECK(engrave::resolve(master, new_id));
    expect_inv(**document);
}

TEST("Handles/InsertBeforeRemovalUsesTheOriginalReplacementPosition") {
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/hairpins_and_repeats.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *note = first_note(master);
    REQUIRE(note != nullptr);
    auto *other = note->clone();
    other->set_pitch(64);
    note->chord()->add(other);
    engrave::assign_missing_ids(master);
    const auto id = engine_id(*note);
    const auto measure = engine_id(*note->chord()->measure());
    const auto result =
        (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{engrave::InsertMeasures{measure, 1}}, engrave::Op{engrave::Remove{id}})});
    REQUIRE(result);
    CHECK(loia::contains(result->replaced.as_span(), id));
    CHECK(!loia::contains(result->removed.as_span(), id));
    CHECK(!engrave::resolve(master, id));
    expect_inv(**document);
}

TEST("Handles/EmptyingPublishedTextRemovesItsDiffIdButKeepsItsHandle") {
    auto document = open_path(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/chordline_path.mscx"));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *text = first_live(master, ElementType::TEXT);
    REQUIRE(text != nullptr);
    const auto id = engine_id(*text);
    const auto cleared = (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetProperty{id, "text", loia::String{}}})});
    REQUIRE(cleared);
    CHECK(loia::contains(cleared->removed.as_span(), id));
    CHECK(engrave::resolve(master, id));
    const auto filled =
        (*document)->edit({loia::Vec<engrave::Op>::of(engrave::Op{engrave::SetProperty{id, "text", loia::String{"Restored title"}}})});
    REQUIRE(filled);
    CHECK(loia::contains(filled->created.as_span(), id));
    expect_inv(**document);
}

TEST("Handles/RejectedAnnotationDoesNotBecomeSourceMember") {
    auto document = open_path(corpus_file({".mscx"}));
    REQUIRE(document);
    auto &master = master_of(**document);
    auto *measure = master.first_measure();
    auto *segment = measure->get_segment(SegmentType::END_BAR_LINE, measure->end_tick());
    auto *first = engrave::score::Factory::create_play_count_text(segment);
    first->set_track(0);
    segment->add(first);
    auto *rejected = engrave::score::Factory::create_play_count_text(segment);
    rejected->set_track(0);
    rejected->assign_new_eid();
    auto &registry = *master.eid_register();
    const auto handle = registry.handle_of(rejected);
    segment->add(rejected);
    CHECK(rejected->ownership_parent() == segment);
    CHECK(registry.live_item(handle) == nullptr);
    CHECK(segment->find_annotation(ElementType::PLAY_COUNT_TEXT, 0, 0) == first);
    delete rejected;
    segment->remove(first);
    delete first;
    expect_inv(**document);
}
