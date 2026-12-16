module;

#include <loia/macros/test.h>

module engrave.test_core;

import loia;
import loia.test;
import engrave.score.dom;
import engrave.api.internal;

namespace read_test {

loia::String g_assets;

loia::Vec<loia::String> g_corpus;

engrave::Engine *g_engine = nullptr;

loia::usize position_of(loia::StrView text, loia::StrView needle, loia::usize from) {
    const auto at = text.find(needle, from);
    CHECK(at.has_value(), "fixture lacks {}", needle);
    return at ? *at : text.size();
}

void insert_at(loia::String &text, loia::usize pos, loia::StrView what) { text = text.substr(0, pos) + what + text.substr(pos); }

void insert_before(loia::String &text, loia::StrView marker, loia::StrView what) { insert_at(text, position_of(text, marker), what); }

void erase_range(loia::String &text, loia::usize pos, loia::usize count) { text = text.substr(0, pos) + text.substr(pos + count); }

void replace_range(loia::String &text, loia::usize pos, loia::usize count, loia::StrView with) {
    text = text.substr(0, pos) + with + text.substr(pos + count);
}

void replace_first(loia::String &text, loia::StrView from, loia::StrView to) {
    replace_range(text, position_of(text, from), from.size(), to);
}

void replace_all(loia::String &text, loia::StrView from, loia::StrView to) {
    loia::String result;
    loia::usize cursor = 0;
    for (auto at = text.find(from); at; at = text.find(from, cursor)) {
        result += text.view().substr(cursor, *at - cursor);
        result += to;
        cursor = *at + from.size();
    }
    result += text.view().substr(cursor);
    text = loia::move(result);
}

loia::String read_text(loia::StrView path) {
    auto text = engrave::fs::read_file_string(path);
    return text ? loia::move(*text) : loia::String{};
}

loia::Vec<loia::u8> as_bytes(loia::StrView text) {
    const auto *data = reinterpret_cast<const loia::u8 *>(text.data());
    return {data, data + text.size()};
}

loia::StrView as_text(loia::Span<const loia::u8> bytes) {
    if (bytes.empty()) return {};
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

loia::Optional<loia::Box<engrave::Document>> open_path(loia::StrView path) {
    auto document = g_engine->open(path);
    CHECK(document, "{}: {}", path, document.error().message.c_str());
    if (document) CHECK((*document)->page_count());
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

MasterScore &master_of(engrave::Document &document) {
    MasterScore *master = engrave::DocAccess::master_score(document);
    CHECK(master != nullptr);
    return *master;
}

loia::i64 ticks_of(const engrave::Fraction &value) { return value.num * whole_note_ticks / value.den; }

loia::String write470_fixture() { return engrave::fs::join(engrave::test::source_root(), "engrave/tests/data/write470/minimal.mscx"); }

loia::String formatted_text_fixture() {
    auto source = read_text(write470_fixture());
    insert_before(source, "<Chord>", "<StaffText><text><b><font size=\"20\"/><font face=\"Edwin\"/>hello</b>\nworld</text></StaffText>");
    return source;
}

engrave::score::TextBase *staff_text_of(MasterScore &master) {
    for (auto *item : master.first_measure()->first(engrave::score::SegmentType::CHORD_REST)->annotations()) {
        if (item->is_staff_text()) return engrave::score::to_text_base(item);
    }
    return nullptr;
}

engrave::score::Chord *add_test_grace(engrave::score::Chord *chord, engrave::score::NoteType type) {
    using namespace engrave::score;
    Chord *grace = Factory::copy_chord(chord->score(), *chord);
    grace->set_note_type(type);
    grace->set_duration_type(DurationType::V_EIGHTH);
    grace->set_ticks(Fraction(1, 8));
    chord->add(grace);
    return grace;
}

const char *type_name(const engrave::runtime::Json &kind) {
    const loia::StrView value = engrave::runtime::json_as<loia::StrView>(kind);
    if (value == "chord") return "Chord";
    if (value == "rest") return "Rest";
    if (value == "measureRepeat") return "MeasureRepeat";
    return "unknown";
}

Row event_row(loia::StrView type, int tick, loia::usize staff, loia::usize voice, int ticks) {
    return loia::format("{} tick={} staff={} voice={} ticks={}", type, tick, staff, voice, ticks);
}

Row note_row(int tick, loia::usize staff, loia::usize voice, int pitch) {
    return loia::format("Note tick={} staff={} voice={} pitch={}", tick, staff, voice, pitch);
}

loia::String value_text(const engrave::runtime::Json &value) {
    return value.is_string() ? engrave::runtime::json_as<loia::String>(value) : engrave::runtime::dump_json(value);
}

// The rows the semantic dump reports for one score body.
void oracle_rows(const engrave::runtime::Json &body, loia::BTreeMultiSet<Row> &rows) {
    const engrave::runtime::Json &events = engrave::runtime::json_at(body, "events");
    for (loia::usize staff = 0; staff < events.size(); ++staff) {
        for (loia::usize voice = 0; voice < events[staff].size(); ++voice) {
            for (const engrave::runtime::Json &item : events[staff][voice].elements()) {
                const int tick = engrave::runtime::json_as<int>(engrave::runtime::json_at(item, "tick"));
                const int ticks = engrave::runtime::json_as<int>(engrave::runtime::json_at(item, "ticks"));
                rows.insert(event_row(type_name(engrave::runtime::json_at(item, "kind")), tick, staff, voice, ticks));
                if (!item.contains("notes")) continue;
                for (const engrave::runtime::Json &note : engrave::runtime::json_at(item, "notes").elements()) {
                    rows.insert(note_row(tick, staff, voice, engrave::runtime::json_as<int>(engrave::runtime::json_at(note, "pitch"))));
                }
            }
        }
    }
    for (const engrave::runtime::Json &signature : engrave::runtime::json_at(body, "signatures").elements()) {
        const loia::String type = engrave::runtime::json_as<loia::String>(engrave::runtime::json_at(signature, "type"));
        const int tick = engrave::runtime::json_as<int>(engrave::runtime::json_at(signature, "tick"));
        const loia::usize staff = engrave::runtime::json_as<loia::usize>(engrave::runtime::json_at(signature, "staff"));
        if (type == "Clef") {
            // The clef token depends on the score's concert pitch setting; the tick and
            // the staff are what the walk has to agree on.
            rows.insert(loia::format("Clef tick={} staff={}", tick, staff));
            continue;
        }
        rows.insert(
            loia::format("{} tick={} staff={} value={}", type, tick, staff, value_text(engrave::runtime::json_at(signature, "value"))));
    }
}

const PropertyRead *property(const engrave::ElementInfo &element, loia::StrView name) {
    for (const PropertyRead &read : element.props) {
        if (read.name == name) return &read;
    }
    return nullptr;
}

loia::i64 int_property(const engrave::ElementInfo &element, loia::StrView name) {
    const PropertyRead *read = property(element, name);
    CHECK(read != nullptr, "{} {} has no {}", element.type.c_str(), engrave::to_string(element.id).c_str(), name);
    if (!read || !loia::holds_alternative<loia::i64>(read->value)) return -1;
    return loia::get<loia::i64>(read->value);
}

// The rows a query reports, in the same form as oracle_rows.
void query_rows(loia::Span<const engrave::ElementInfo> elements, loia::BTreeMultiSet<Row> &rows) {
    for (const engrave::ElementInfo &element : elements) {
        const auto tick = static_cast<int>(ticks_of(element.tick));
        const auto staff = static_cast<loia::usize>(element.staff);
        const auto voice = static_cast<loia::usize>(element.voice);
        if (element.type == "Note") {
            rows.insert(note_row(tick, staff, voice, static_cast<int>(int_property(element, "pitch"))));
        } else if (element.type == "Chord" || element.type == "Rest" || element.type == "MeasureRepeat") {
            rows.insert(event_row(element.type, tick, staff, voice, static_cast<int>(ticks_of(element.duration))));
        } else if (element.type == "Clef") {
            rows.insert(loia::format("Clef tick={} staff={}", tick, staff));
        } else if (element.type == "KeySig") {
            rows.insert(loia::format("KeySig tick={} staff={} value={}", tick, staff, int_property(element, "concertKey")));
        } else if (element.type == "TimeSig") {
            const PropertyRead *read = property(element, "timesig");
            CHECK(read != nullptr, "a TimeSig has no timesig");
            const auto &sig = loia::get<engrave::Fraction>(read->value);
            rows.insert(loia::format("TimeSig tick={} staff={} value={}/{}", tick, staff, sig.num, sig.den));
        } else {
            CHECK(false, "the comparison covers no {}", element.type.c_str());
        }
    }
}

/// Compares two row sets, reporting the rows whose counts differ rather than the whole
/// set.
void expect_same_rows(const loia::BTreeMultiSet<Row> &expected, const loia::BTreeMultiSet<Row> &actual, loia::StrView what) {
    loia::FlatMap<Row, int> wanted;
    for (const Row &row : expected) ++wanted[row];
    loia::FlatMap<Row, int> got;
    for (const Row &row : actual) ++got[row];
    int reported = 0;
    for (const auto &[row, count] : wanted) {
        const auto found = got.find(row);
        const int mine = found == got.end() ? 0 : found->second;
        if (mine == count) continue;
        if (reported++ < 20) {
            CHECK(false, "{}: {} appears {} time(s) in the query, {} in the oracle", what, row, mine, count);
        }
    }
    for (const auto &[row, count] : got) {
        if (wanted.contains(row)) continue;
        if (reported++ < 20) CHECK(false, "{}: the query has {} {} time(s), the oracle none", what, row, count);
    }
    if (reported > 20) CHECK(false, "{}: {} more row(s) differ", what, reported - 20);
}

loia::Vec<loia::String> names(loia::Span<const loia::StrView> values) {
    loia::Vec<loia::String> result;
    result.reserve(values.size());
    for (loia::StrView value : values) result.emplace_back(value);
    return result;
}

/// Every element of the comparison's types in one score, asked for measure window by
/// measure window so that a large score stays under the result cap, and page by page
/// so that paging is part of every corpus run.
loia::Vec<engrave::ElementInfo> read_all(engrave::Document &document, const engrave::ScoreSel &score, loia::usize measures) {
    loia::Vec<engrave::ElementInfo> elements;
    for (loia::usize first = 0; first < measures; first += engrave::max_query_measures) {
        engrave::Query request;
        request.score = score;
        request.types = names(compared_types);
        request.props = names(compared_props);
        request.first_measure = static_cast<loia::i32>(first);
        request.measure_count = static_cast<loia::i32>(loia::min(engrave::max_query_measures, measures - first));
        for (loia::usize cursor = 0;;) {
            request.cursor = cursor;
            auto page = document.query(request);
            if (!page) {
                CHECK(false, "query: {}", page.error().message.c_str());
                return elements;
            }
            for (auto &el : page->elements) elements.push_back(loia::move(el));
            if (!page->next_cursor) break;
            cursor = *page->next_cursor;
        }
    }
    return elements;
}

loia::String corpus_file(loia::InitList<loia::StrView> extensions) {
    for (const auto &path : g_corpus) {
        if (extensions.size() == 0) return path;
        const loia::StrView ext = engrave::fs::extension(path);
        for (loia::StrView extension : extensions) {
            if (ext == extension) return path;
        }
    }
    return {};
}

/// The first corpus score that has an element of a type.
loia::Optional<loia::Box<engrave::Document>> open_with(loia::StrView type) {
    for (const auto &path : g_corpus) {
        auto document = g_engine->open(path);
        if (!document) continue;
        engrave::Query request;
        request.types = loia::Vec<loia::String>::of(loia::String(type));
        const auto found = (*document)->query(request);
        if (found && !found->elements.empty()) return loia::move(*document);
    }
    return loia::nullopt;
}

loia::u64 layout_count(const engrave::score::Score &score) {
    return score.layout_data_store()->layout_state.whole_count + score.layout_data_store()->layout_state.range_count;
}

loia::String dynamics_musicxml(loia::StrView direction, loia::StrView notations, loia::StrView note_attributes) {
    return loia::format(R"xml(<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef>
</attributes>{}<note {}><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration>
<type>whole</type><notations>{}</notations></note></measure></part></score-partwise>)xml",
                        direction, note_attributes, notations);
}

loia::Vec<engrave::score::Dynamic *> imported_dynamics(engrave::Document &document) {
    engrave::Query query;
    query.types = loia::Vec<loia::String>::of("Dynamic");
    const auto result = document.query(query);
    CHECK(result);
    loia::Vec<engrave::score::Dynamic *> dynamics;
    if (!result) return dynamics;
    for (const auto &row : result->elements) {
        const auto element = engrave::resolve(master_of(document), row.id);
        CHECK(element);
        if (element) dynamics.push_back(static_cast<engrave::score::Dynamic *>(element->object));
    }
    return dynamics;
}

// Parse the exported document before reopening it: successful import alone does
// not establish that literal text was serialized as well-formed XML.
loia::Optional<loia::Box<engrave::Document>> dynamics_native_roundtrip(engrave::Document &document, loia::StrView expected_text,
                                                                       engrave::Format format) {
    const auto saved = document.export_score({.format = format});
    CHECK(saved);
    if (!saved) return loia::nullopt;
    if (format == engrave::Format::MSCX && !expected_text.empty()) {
        CHECK(as_text(*saved).contains(loia::format("<text>{}</text>", expected_text)));
    }
    if (format == engrave::Format::MSCX) {
        engrave::base::XmlStreamReader reader(*saved);
        while (!reader.at_end()) reader.read_next();
        CHECK(!reader.is_error(), "{}", reader.error_string().c_str());
    }
    auto reopened = g_engine->open(*saved, {.format = format});
    CHECK(reopened);
    return reopened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*reopened)) : loia::nullopt;
}

loia::String chordline_offset_fixture() {
    return read_text(engrave::fs::join(engrave::test::source_root(), "engrave/tests/data/chordline-offsets/offsets-500.mscx"));
}

loia::Vec<const engrave::score::ChordLine *> offset_test_lines(const engrave::score::Score &score) {
    loia::Vec<const engrave::score::ChordLine *> lines;
    score.scan_elements([&](const engrave::score::EngravingItem *item) {
        if (item->is_chord_line()) lines.push_back(engrave::score::to_chord_line(item));
    });
    return lines;
}

loia::String legacy_segment_fixture(loia::StrView spanners) {
    return loia::String(R"(<museScore version="5.00"><Score><Division>480</Division><Style><spatium>1.75</spatium></Style>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel><program value="0"/></Channel></Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><eid>B_B</eid><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><eid>C_C</eid><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
</voice></Measure></Staff><SpannerMap>)") +
           spanners + "</SpannerMap></Score></museScore>";
}

loia::String cross_staff_grace_beam_fixture(bool after, int anchor_index) {
    auto xml = legacy_segment_fixture("");
    insert_before(xml, "</Part>", "<Staff><StaffType group=\"pitched\"/></Staff>");
    insert_before(xml, "<SpannerMap>",
                  "<Staff id=\"2\"><Measure><voice><Rest><durationType>whole</durationType></Rest></voice></Measure></Staff>");
    loia::String grace_xml;
    for (int i = 0; i < 3; ++i) {
        const int index = after ? 2 - i : i;
        if (index == anchor_index) grace_xml += "<Beam><eid>F_F</eid></Beam>";
        grace_xml += "<Chord>";
        grace_xml += after ? "<grace8after/>" : "<acciaccatura/>";
        grace_xml += "<durationType>eighth</durationType>";
        if (index == 0) grace_xml += "<staffMove>1</staffMove>";
        grace_xml += "<Note><pitch>" + loia::format("{}", 65 + i) + "</pitch><tpc>13</tpc></Note></Chord>";
    }
    insert_before(xml, "<Chord>", grace_xml);
    return xml;
}

loia::String s18_break_fixture(loia::StrView breaks) {
    return loia::String(R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff><StaffType group="pitched"/></Staff><Instrument id="piano"><Channel/></Instrument></Part>
<Staff id="1"><Measure len="1/4"><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>quarter</durationType></Rest></voice>)") +
           breaks + R"(</Measure><Measure len="1/4"><endRepeat>2</endRepeat><voice>
<Rest><durationType>quarter</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
}

loia::String s18_break_xml(loia::StrView type) { return loia::String("<LayoutBreak><subtype>") + type + "</subtype></LayoutBreak>"; }

void expect_s18_breaks(engrave::score::Measure *measure, loia::InitList<engrave::score::LayoutBreakType> expected) {
    expect_s18_breaks(measure, loia::Span<const engrave::score::LayoutBreakType>(expected.begin(), expected.end()));
}

void expect_s18_breaks(engrave::score::Measure *measure, loia::Span<const engrave::score::LayoutBreakType> expected) {
    using namespace engrave::score;
    loia::Vec<LayoutBreakType> actual;
    for (auto *item : measure->el())
        if (item->is_layout_break()) actual.push_back(to_layout_break(item)->layout_break_type());
    CHECK(loia::equal(actual.span(), expected));
    const auto contains = [&](auto type) { return loia::contains(expected, type); };
    CHECK(measure->line_break() == contains(LayoutBreakType::LINE));
    CHECK(measure->page_break() == contains(LayoutBreakType::PAGE));
    CHECK(measure->section_break() == contains(LayoutBreakType::SECTION));
    CHECK(measure->no_break() == contains(LayoutBreakType::NOBREAK));
}

// Compare the output across an explicit ownership boundary, not only a reflow
// which can reuse surviving payloads. Source shells remain transitional L3-L6.
void expect_discard_rebuild_parity(engrave::Document &document, engrave::score::Score &score, const engrave::ScoreSel &selection,
                                   bool require_chord_overrides) {
    using namespace engrave::score;
    const engrave::RenderOptions render{.score = selection, .format = engrave::RenderFormat::SVG};
    const engrave::ExportOptions save{.format = engrave::Format::MSCX, .score = selection};
    const auto native = document.export_score(save);
    REQUIRE(native);
    const auto baseline = document.render(render);
    REQUIRE(baseline);
    const auto positions = [&] {
        loia::Vec<double> values;
        for (auto kind : {engrave::PositionKind::MEASURE, engrave::PositionKind::SEGMENT}) {
            const auto result = document.positions(kind, selection);
            CHECK(result);
            if (!result) continue;
            values.push_back(result->page_width);
            values.push_back(result->page_height);
            for (const auto &item : result->elements) {
                for (const double value : {double(item.id), item.x, item.y, item.sx, item.sy, double(item.page)}) values.push_back(value);
            }
            for (const auto &event : result->events) {
                values.push_back(double(event.elid));
                values.push_back(double(event.position));
            }
        }
        return values;
    };
    const auto prepared_positions = positions();
    const auto source = engrave::runtime::dump_json(engrave::runtime::semantic_dump(score.master_score()), 1);
    const auto revision = document.revision();
    auto *store = score.layout_data_store();
    REQUIRE(store != nullptr);
    loia::Vec<loia::Pair<const EngravingItem *, AuthoredOverrideTable>> overrides;
    const auto *registry = score.master_score()->eid_register();
    for (const auto &[eid, object] : registry->entries()) {
        if (!object->is_engraving_item() || object->score() != &score || !registry->published(object->source_handle())) continue;
        auto *item = to_engraving_item(object);
        if (const auto *table = authored_override_table(item)) overrides.emplace_back(item, *table);
    }
    if (require_chord_overrides) {
        REQUIRE(loia::any_of(overrides.begin(), overrides.end(),
                             [](const auto &entry) { return entry.first->is_chord() && !entry.second.entries().empty(); }));
    }
    const auto check_source = [&] {
        CHECK(document.revision() == revision);
        CHECK(engrave::runtime::dump_json(engrave::runtime::semantic_dump(score.master_score()), 1) == source);
        for (const auto &[owner, before] : overrides) {
            const auto *after = authored_override_table(owner);
            REQUIRE(after != nullptr);
            REQUIRE(before.entries().size() == after->entries().size());
            REQUIRE(before.carriers().size() == after->carriers().size());
            for (loia::usize i = 0; i < before.entries().size(); ++i) {
                CHECK(before.entries()[i].child == after->entries()[i].child);
                CHECK(before.entries()[i].pid == after->entries()[i].pid);
                CHECK(before.entries()[i].value == after->entries()[i].value);
                CHECK(before.entries()[i].flags == after->entries()[i].flags);
                CHECK(before.entries()[i].unit == after->entries()[i].unit);
            }
            for (loia::usize i = 0; i < before.carriers().size(); ++i) {
                CHECK(before.carriers()[i].child == after->carriers()[i].child);
                CHECK(before.carriers()[i].type == after->carriers()[i].type);
                CHECK(before.carriers()[i].legacy_eid == after->carriers()[i].legacy_eid);
                CHECK(before.carriers()[i].track == after->carriers()[i].track);
            }
        }
    };
    for (int cycle = 0; cycle < 3; ++cycle) {
        INFO("{}", cycle);
        REQUIRE(store->size() > 0u);
        // Exercise page item queries while layout output still contains live shells.
        for (auto *page : score.pages()) loia::ignore = page->items(page->page_bounding_rect());
        const auto layouts = layout_count(score);
        engrave::DocAccess::impl(document).discard_layout_output(score);
        CHECK(score.layout_data_store() == store);
        CHECK(store->size() == 0u);
        CHECK(score.layout_data_store()->layout_state.dirty);
        CHECK(score.layout_data_store()->layout_state.start == Fraction(0, 1));
        CHECK(score.layout_data_store()->layout_state.end == Fraction(-1, 1));
        CHECK(score.pages().empty());
        CHECK(score.systems().empty());
        const auto check_segment = [](const Segment *segment) {
            for (const auto &shape : segment->shapes()) CHECK(shape.empty());
            CHECK(segment->min_left() == 0.0);
            CHECK(segment->min_right() == 0.0);
        };
        for (const MeasureBase *mb = score.first(); mb; mb = mb->next()) {
            if (!mb->is_measure()) continue;
            for (const Segment *seg = to_measure(mb)->first(); seg; seg = seg->next()) check_segment(seg);
        }
        if (const auto *dummy = score.dummy()) {
            for (const auto *child : dummy->owned()) {
                if (child->score() != &score) continue;
                if (child->is_segment()) check_segment(to_segment(child));
            }
        }
        for (const auto *child : score.owned_children()) {
            if (child->score() != &score) continue;
            if (child->is_segment()) check_segment(to_segment(child));
        }
        check_source();
        {
            ItemLayoutSpy reads;
            for (auto *item : engrave::document_objects(*score.master_score())) {
                if (!item->is_engraving_item() || item->score() != &score) continue;
                const auto *view = to_engraving_item(item);
                CHECK(!view->has_layout_data());
                loia::ignore = view->ldata()->bbox();
                loia::ignore = view->shape();
            }
            CHECK(store->size() == 0u);
            CHECK(ItemLayoutSpy::count == 0u);
            CHECK(layout_count(score) == layouts);
        }
        const auto rebuilt = document.render(render);
        REQUIRE(rebuilt);
        CHECK(rebuilt->pages == baseline->pages);
        CHECK(layout_count(score) == layouts + 1);
        CHECK(positions() == prepared_positions);
        const auto saved = document.export_score(save);
        REQUIRE(saved);
        CHECK(*saved == *native);
        check_source();
    }
}

} // namespace read_test
