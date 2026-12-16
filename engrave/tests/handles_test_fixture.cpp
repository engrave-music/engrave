module;

#include <loia/macros/test.h>

module engrave.test_core;

import loia;
import loia.test;
import engrave.base;
import engrave.api.internal;

namespace handles_test {

loia::String g_assets;

loia::Vec<loia::String> g_corpus;

loia::Vec<loia::String> g_engine_args;
// --assets and --corpus again, for the child
loia::String g_program;

bool g_deterministic = false;

bool g_update_inventory = false;

engrave::Engine *g_engine = nullptr;

loia::String read_text(loia::StrView path) {
    const auto text = engrave::fs::read_file_string(path);
    return text ? loia::String(*text) : loia::String{};
}

loia::Span<const loia::u8> as_bytes(loia::StrView text) { return text.as_bytes(); }

loia::String text_of(const loia::Vec<loia::u8> &bytes) { return loia::String(reinterpret_cast<const char *>(bytes.data()), bytes.size()); }

loia::String spliced(loia::StrView text, loia::usize pos, loia::usize count, loia::StrView with) {
    loia::String out = loia::String::with_capacity(text.size() - count + with.size());
    out.append(text.substr(0, pos));
    out.append(with);
    out.append(text.substr(pos + count));
    return out;
}

const char *class_name(IdClass value) {
    switch (value) {
        case IdClass::PERSISTED: return "persisted";
        case IdClass::LAYOUT: return "layout";
        case IdClass::ADDRESS: return "address";
        case IdClass::SESSION: return "session";
    }
    return "unknown";
}

MasterScore &master_of(engrave::Document &document) {
    MasterScore *master = engrave::DocAccess::master_score(document);
    CHECK(master != nullptr);
    return *master;
}

/// Whether an id still names an element that is part of the score.
bool live(MasterScore &master, const ElementId &id) { return engrave::resolve(master, id).has_value(); }

ElementId engine_id(const EngravingObject &object) { return engrave::from_engine(object.eid()); }

loia::String id_text(const EngravingObject &object) { return engrave::to_string(engine_id(object)); }

loia::String object_name(const EngravingObject &object) { return loia::String(object.type_name()); }

/// Where an element is, for the inventory's evidence.
loia::String detail(const EngravingObject &object) {
    if (!object.is_engraving_item()) return object_name(object);
    const auto &item = static_cast<const EngravingItem &>(object);
    return loia::format("tick={} track={} parent={}", item.tick().ticks(), static_cast<long long>(item.track()),
                        item.parent() ? item.parent()->type_name() : "null");
}

Note *first_note(Score &score) {
    Note *found = nullptr;
    score.scan_elements([&](const EngravingItem *item) {
        if (!found && item->is_note()) found = engrave::score::to_note(score.resolve(engrave::score::ItemId{item->dom_id()}));
    });
    return found;
}

Segment *first_segment(Score &score, SegmentType kind) {
    for (MeasureBase *mb = score.first(); mb; mb = mb->next()) {
        if (!mb->is_measure()) continue;
        if (engrave::score::to_measure(mb)->is_mm_rest()) continue;
        if (Segment *segment = engrave::score::to_measure(mb)->first(kind)) return segment;
    }
    return nullptr;
}

engrave::score::ChordRest *first_chord_rest(Score &score) {
    for (MeasureBase *mb = score.first(); mb; mb = mb->next()) {
        if (!mb->is_measure()) continue;
        if (engrave::score::to_measure(mb)->is_mm_rest()) continue;
        for (Segment *segment = engrave::score::to_measure(mb)->first(SegmentType::CHORD_REST); segment; segment = segment->next()) {
            for (engrave::score::track_idx_t track = 0; track < score.nstaves() * engrave::score::voices; ++track) {
                EngravingItem *element = segment->element(track);
                if (element && element->is_chord_rest()) return engrave::score::to_chord_rest(element);
            }
        }
    }
    return nullptr;
}

/// The first element of a type that the walk hands an id out for.
EngravingObject *first_live(MasterScore &master, ElementType type) {
    for (const engrave::LiveId &entry : engrave::live_ids(master)) {
        if (entry.object->type() == type) return entry.object;
    }
    return nullptr;
}

loia::Optional<loia::Box<engrave::Document>> open_path(loia::StrView path) {
    auto document = g_engine->open(path);
    CHECK(document, "{}: {}", path, document.error().message.c_str());
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

loia::Optional<loia::Box<engrave::Document>> open_text(loia::StrView text, engrave::OpenOptions options) {
    auto document = g_engine->open(as_bytes(text), options);
    CHECK(document, "{}", document.error().message.c_str());
    return document ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*document)) : loia::nullopt;
}

loia::String export_mscz(engrave::Document &document) {
    auto bytes = document.export_score({.format = engrave::Format::MSCZ});
    CHECK(bytes, "{}", bytes.error().message.c_str());
    return bytes ? text_of(*bytes) : loia::String{};
}

loia::BTreeMap<loia::String, loia::String> unzip_entries(loia::StrView zip_bytes) {
    loia::BTreeMap<loia::String, loia::String> entries;
    auto bytes = loia::Vec<loia::u8>::from_span(as_bytes(zip_bytes));
    engrave::base::io::Buffer buffer(&bytes);
    if (!buffer.open(engrave::base::io::IODevice::READ_ONLY)) return entries;
    engrave::base::ZipReader zip(&buffer);
    if (zip.has_error()) return entries;
    for (const auto &info : zip.file_info_list()) {
        if (!info.is_file) continue;
        const loia::Vec<loia::u8> data = zip.file_data(info.file_path);
        entries[info.file_path] = text_of(data);
    }
    return entries;
}

/// The engine's own MSCX of the score (or of one of its excerpts). The version it
/// carries is the current one, so the reader that repairs ids is the one under test.
loia::String export_mscx(engrave::Document &document, int excerpt_id) {
    engrave::runtime::ScoreWriteOptions options;
    options.excerpt_id = excerpt_id;
    auto exported = engrave::runtime::export_native_score(engrave::DocAccess::context(document),
                                                          *engrave::DocAccess::master_score(document), engrave::Format::MSCX, options);
    CHECK(exported, "{}", exported.error().message.c_str());
    return exported ? loia::String(reinterpret_cast<const char *>(exported->data()), exported->size()) : loia::String{};
}

/// The snapshot path: write the score and read it back into a new document.
loia::Optional<loia::Box<engrave::Document>> reopen(engrave::Document &document) {
    const loia::String mscz = export_mscz(document);
    if (mscz.empty()) return loia::nullopt;
    auto copy = g_engine->open(as_bytes(mscz));
    CHECK(copy, "{}", copy.error().message.c_str());
    return copy ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*copy)) : loia::nullopt;
}

/// A corpus file with one of these extensions (any, when none is given).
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

/// Whether the corpus file is one the engine writes itself, rather than an import that
/// brings its own layout quirks.
bool written_by_engine(loia::StrView path) {
    const loia::StrView extension = engrave::fs::extension(path);
    return extension == ".mscx" || extension == ".mscz" || extension == ".musicxml" || extension == ".mxl";
}

// Translate the historical composition input, including its part/instrument metadata.
loia::String composition_input() {
    const loia::String raw = read_text(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/created.json"));
    const auto score = engrave::runtime::parse_json(raw);
    if (!score) loia::panic("invalid created.json");
    const auto escaped = [](const engrave::runtime::Json &value) {
        return engrave::base::text_ops::xml_escape(engrave::runtime::json_as<loia::String>(value));
    };
    const auto parts = engrave::runtime::json_at(*score, "parts").elements();
    loia::String xml = "<score-partwise version=\"4.0\"><work><work-title>" + escaped(engrave::runtime::json_at(*score, "title")) +
                       "</work-title></work><part-list>";
    for (loia::usize i = 0; i < parts.size(); ++i) {
        const auto id = loia::format("P{}", i + 1);
        const auto name = escaped(engrave::runtime::json_at(parts[i], "name"));
        xml += loia::format("<score-part id=\"{}\"><part-name>{}</part-name><score-instrument id=\"{}-I1\">"
                            "<instrument-name>{}</instrument-name></score-instrument><midi-instrument id=\"{}-I1\">"
                            "<midi-channel>{}</midi-channel><midi-program>{}</midi-program></midi-instrument></score-part>",
                            id, name, id, name, id, i < 9 ? i + 1 : i + 2,
                            engrave::runtime::json_as<int>(engrave::runtime::json_at(parts[i], "midiProgram")));
    }
    xml += "</part-list>";
    const loia::Pair<int, loia::StrView> type_entries[] = {
        {120, "16th"}, {240, "eighth"}, {480, "quarter"}, {960, "half"}, {1920, "whole"}};
    const auto types = loia::HashMap<int, loia::StrView>::from_span(type_entries);
    constexpr loia::StrView steps = "CCDDEFFGGAAB";
    for (loia::usize i = 0; i < parts.size(); ++i) {
        xml += loia::format("<part id=\"P{}\">", i + 1);
        int number = 0;
        for (const auto &measure : engrave::runtime::json_at(parts[i], "measures").elements()) {
            xml += loia::format("<measure number=\"{}\">", ++number);
            if (number == 1) {
                xml += "<attributes><divisions>480</divisions><time><beats>4</beats><beat-type>4</beat-type></time>"
                       "<clef><sign>G</sign><line>2</line></clef></attributes>";
                if (i == 0) {
                    const int tempo = engrave::runtime::json_as<int>(engrave::runtime::json_at(*score, "tempo"));
                    xml += loia::format("<direction><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>{}"
                                        "</per-minute></metronome></direction-type><sound tempo=\"{}\"/></direction>",
                                        tempo, tempo);
                }
            }
            for (const auto &note : engrave::runtime::json_at(measure, "notes").elements()) {
                const auto pitches = engrave::runtime::json_at(note, "pitches").elements();
                const int ticks = engrave::runtime::json_as<int>(engrave::runtime::json_at(note, "ticks"));
                for (loia::usize n = 0; n < loia::max(loia::usize{1}, pitches.size()); ++n) {
                    xml += n ? "<note><chord/>" : "<note>";
                    if (pitches.empty())
                        xml += "<rest/>";
                    else {
                        const int pitch = engrave::runtime::json_as<int>(pitches[n]);
                        xml += loia::format("<pitch><step>{}</step>{}<octave>{}</octave></pitch>", steps[pitch % 12],
                                            pitch % 12 == 1 || pitch % 12 == 3 || pitch % 12 == 6 || pitch % 12 == 8 || pitch % 12 == 10 ?
                                                "<alter>1</alter>" :
                                                "",
                                            pitch / 12 - 1);
                    }
                    xml += loia::format("<duration>{}</duration><voice>1</voice><type>{}</type></note>", ticks, types.at(ticks));
                }
            }
            xml += "</measure>";
        }
        xml += "</part>";
    }
    return xml + "</score-partwise>";
}

loia::Vec<Score *> native_scores(MasterScore &master) {
    auto scores = loia::Vec<Score *>::of(&master);
    for (auto *excerpt : master.excerpts()) scores.push_back(excerpt->excerpt_score());
    return scores;
}

void expect_no_layout(MasterScore &master) {
    for (const auto *score : native_scores(master)) {
        CHECK(score->layout_data_store()->layout_state.whole_count == 0u);
        CHECK(score->layout_data_store()->layout_state.range_count == 0u);
        CHECK(score->pages().empty());
    }
}

loia::BTreeMap<loia::String, loia::String> native_captures(engrave::Document &document, bool legacy) {
    loia::BTreeMap<loia::String, loia::String> captures;
    for (auto *score : native_scores(master_of(document))) {
        for (auto format : {engrave::Format::MSCX, engrave::Format::MSCZ}) {
            for (const char *version : {"5.00", "4.70"}) {
                if (!legacy && loia::StrView(version) == "4.70") continue;
                engrave::ExportOptions options{.format = format, .native_version = version};
                if (!score->is_master()) options.score.excerpt = engine_id(*score);
                const auto key = loia::format("{}/{}/{}", id_text(*score), version, format == engrave::Format::MSCX ? "mscx" : "mscz");
                INFO("{}", key);
                const auto output = document.export_score(options);
                CHECK(output, "{}", output.error().message.c_str());
                if (!output) continue;
                const auto data = text_of(*output);
                if (format == engrave::Format::MSCX) {
                    captures[key] = data;
                } else {
                    auto entries = unzip_entries(data);
                    CHECK(entries.contains("score.mscx"));
                    for (const auto &[name, xml] : entries) {
                        if (name.ends_with(".mscx")) captures[key + "/" + name] = xml;
                    }
                }
            }
        }
    }
    return captures;
}

loia::String source_native(Score &score) {
    engrave::base::io::Buffer buffer;
    buffer.open(engrave::base::io::IODevice::WRITE_ONLY);
    engrave::score::rw::WriteInOutData inout(&score);
    inout.ctx.set_inline_style(true);
    CHECK(engrave::score::write::Writer().write_score(&score, &buffer, &inout));
    return loia::String(reinterpret_cast<const char *>(buffer.data().data()), buffer.data().size());
}

/// What an element is beyond its id: its type, where it sits, and a payload that a
/// save and reload has to preserve.
loia::String payload(const EngravingObject &object) {
    if (object.type() == ElementType::NOTE) {
        const auto &note = static_cast<const Note &>(object);
        return loia::format("pitch={} tpc={}", note.pitch(), note.tpc1());
    }
    if (object.type() == ElementType::MEASURE) {
        return loia::format("ticks={}", static_cast<const Measure &>(object).ticks().ticks());
    }
    if (object.is_chord_rest()) {
        const auto &element = static_cast<const engrave::score::ChordRest &>(object);
        return loia::format("ticks={}", element.duration_type().ticks().ticks());
    }
    if (object.is_text_base()) {
        return "text=" + static_cast<const engrave::score::TextBase &>(object).plain_text();
    }
    return {};
}

loia::String describe(const engrave::LiveId &entry) {
    const EngravingObject &object = *entry.object;
    return loia::format("{} score={} tick={} track={} {}", object.type_name(), entry.placement.score, entry.placement.tick,
                        entry.placement.track, payload(object));
}

/// Every id of the document and what it names, keyed by the id's text so that a
/// failure prints ids rather than bytes.
loia::BTreeMap<loia::String, loia::String> element_map(engrave::Document &document) {
    loia::BTreeMap<loia::String, loia::String> elements;
    for (const engrave::LiveId &entry : engrave::live_ids(master_of(document))) {
        elements.emplace(engrave::to_string(entry.id), describe(entry));
    }
    return elements;
}

/// Compares two element maps, reporting the ids that differ rather than the whole map.
void expect_same_ids(const loia::BTreeMap<loia::String, loia::String> &before, const loia::BTreeMap<loia::String, loia::String> &after,
                     loia::StrView what) {
    for (const auto &[id, description] : before) {
        const auto found = after.find(id);
        if (found == after.end()) {
            CHECK(false, "{}: the reload dropped {} ({})", what, id, description);
            continue;
        }
        CHECK(found->second == description, "{}: {} names something else", what, id);
    }
    for (const auto &[id, description] : after) {
        if (!before.contains(id)) CHECK(false, "{}: the reload added {} ({})", what, id, description);
    }
}

/// The first corpus score that has an element of this type with an id.
loia::Optional<loia::Box<engrave::Document>> open_with(ElementType type) {
    for (const auto &path : g_corpus) {
        if (!written_by_engine(path)) continue;
        auto document = g_engine->open(path);
        if (!document) continue;
        if (first_live(*engrave::DocAccess::master_score(**document), type)) return loia::move(*document);
    }
    return loia::nullopt;
}

void expect_inv(engrave::Document &document) {
    MasterScore &master = master_of(document);
    loia::HashSet<const EngravingObject *> objects;
    for (EngravingObject *object : engrave::document_objects(master)) objects.insert(object);

    // The register is a bijection: an entry's element reports that id, and the id of a
    // persisted element names an element of the document.
    loia::HashSet<loia::String> registered;
    for (const auto &[eid, object] : master.eid_register()->entries()) {
        const loia::String text = eid.to_string();
        REQUIRE(eid.is_valid(), "an invalid id is registered");
        CHECK(object->eid() == eid, "{}: the reverse entry disagrees", text);
        CHECK(registered.insert(text).second, "{} is registered twice", text);
        if (engrave::id_class(*object) != IdClass::PERSISTED) continue; // an id that layout
        // or a read may drop is not handed out, so it is the engine's own entry.
        // Detached items retain private EIDs until destruction.
        if (!master.eid_register()->live_item(master.eid_register()->handle_of(object))) continue;
        CHECK((objects.contains(object) || engrave::in_score(master, object)), "{} ({}) left the document", text, object->type_name());
    }

    // Every element that should have an id has one, and the register maps it back to it.
    for (const engrave::LiveId &entry : engrave::live_ids(master)) {
        const loia::String entry_id = engrave::to_string(entry.id);
        CHECK(registered.contains(entry_id), "{} {} is not registered", object_name(*entry.object), entry_id);
        CHECK(master.eid_register()->item_from_eid(engrave::to_engine(entry.id)) == entry.object, "{} names another element", entry_id);
        CHECK(master.eid_register()->live_item(master.eid_register()->handle_of(entry.object)) == entry.object,
              "{} is absent from source membership", object_name(*entry.object));
    }
    for (EngravingObject *object : engrave::document_objects(master)) {
        if (!engrave::takes_id(*object)) continue;
        CHECK(object->eid().is_valid(), "{} has no id", object_name(*object));
    }
}

int class_strength(IdClass value) {
    switch (value) {
        case IdClass::PERSISTED: return 3;
        case IdClass::SESSION: return 2;
        case IdClass::ADDRESS: return 1;
        case IdClass::LAYOUT: return 0;
    }
    return -1;
}

/// Feeds one open document to the inventory: what class each type declares, and whether
/// the ids the walk hands out survive the score's own write and read.
void inventory_evidence(engrave::Document &document, loia::StrView source, loia::BTreeMap<loia::String, Evidence> &evidence) {
    MasterScore &master = master_of(document);

    // The id of every object, and whether the walk is what gave it: the objects
    // the walk leaves alone get one here, so a save can show what it is worth. A
    // generated element stays out of it: it never gets one and its ids do not name
    // anything a caller can hold.
    struct Probed {
        loia::String type;
        bool assigned = false;
        loia::String detail;
    };

    loia::BTreeMap<ElementId, Probed> probed;
    for (EngravingObject *object : engrave::document_objects(master)) {
        Evidence &row = evidence[object_name(*object)];
        const IdClass own = engrave::id_class(*object);
        if (class_strength(own) > row.strength) {
            row.declared = own;
            row.strength = class_strength(own);
        }
        if (engrave::takes_id(*object)) {
            ++row.assigned;
            CHECK(object->eid().is_valid(), "{} has no id", object_name(*object));
            probed.emplace(engine_id(*object), Probed{object_name(*object), true, detail(*object)});
        } else if (!object->is_engraving_item() || !static_cast<const EngravingItem &>(*object).generated()) {
            ++row.others;
            if (!object->eid().is_valid()) object->assign_new_eid();
            probed.emplace(engine_id(*object), Probed{object_name(*object), false, detail(*object)});
        }
    }

    auto reloaded = reopen(document);
    if (!reloaded) return;
    loia::BTreeMap<ElementId, loia::String> after;
    for (EngravingObject *object : engrave::document_objects(master_of(**reloaded))) {
        if (object->eid().is_valid()) after.emplace(engine_id(*object), object_name(*object));
    }
    for (const auto &[id, entry] : probed) {
        const auto found = after.find(id);
        if (found == after.end() || found->second != entry.type) {
            if (entry.assigned) loia::eprintln("LOST {} {} {} {}", source, entry.type, engrave::to_string(id), entry.detail);
            continue;
        }
        Evidence &row = evidence[entry.type];
        ++(entry.assigned ? row.kept : row.other_kept);
    }
}

/// A score with one instance of every type an operation can create, made through the
/// public edit API on a template. The corpus cannot show a type it has no instance of,
/// so the Add pair table and the other creating operations are measured here too.
loia::Optional<loia::Box<engrave::Document>> created_types_document(loia::HashSet<loia::String> &types) {
    auto created = g_engine->create_document({.template_id = "Treble_Clef"});
    if (!created) {
        CHECK(false, "the Treble_Clef template: {}", created.error().message.c_str());
        return loia::nullopt;
    }
    loia::Box<engrave::Document> document = loia::move(*created);
    engrave::Document &doc = *document;
    const auto outline = doc.outline();
    if (!outline || outline->measures.empty() || outline->parts.empty()) {
        CHECK(false, "the Treble_Clef template has no measure or no part");
        return loia::nullopt;
    }
    const ElementId first_measure = outline->measures.front().id;
    const ElementId first_part = outline->parts.front().id;
    const auto address = [first_measure](loia::i64 num, loia::i64 den) {
        engrave::SegmentAddress at;
        at.measure = first_measure;
        at.staff = 0;
        at.voice = 0;
        at.tick = {num, den};
        at.kind = "ChordRest";
        return at;
    };
    // What the operations before this one made, for the operations that name an element
    // of their own batch or of an earlier one.
    loia::Vec<loia::Optional<ElementId>> chords;
    loia::Optional<ElementId> note;
    const auto apply = [&doc, &types](loia::StrView what, const engrave::Op &op) -> loia::Optional<engrave::EditResult> {
        loia::HashSet<const EngravingObject *> before;
        for (EngravingObject *object : engrave::document_objects(master_of(doc))) before.insert(object);
        auto result = doc.edit(engrave::Batch{loia::Vec<engrave::Op>::of(op)});
        if (!result) {
            CHECK(false, "{}: {}: {}", what, engrave::to_string(result.error().code), result.error().message.c_str());
            return loia::nullopt;
        }
        for (EngravingObject *object : engrave::document_objects(master_of(doc))) {
            if (!before.contains(object)) types.insert(object_name(*object));
        }
        return loia::move(*result);
    };
    const auto enter = [&](loia::StrView what, loia::i64 num, loia::i64 den,
                           loia::Vec<engrave::Pitch> pitches) -> loia::Optional<ElementId> {
        const auto result = apply(what, engrave::EnterNotes{address(num, den), {1, 4}, loia::move(pitches)});
        if (!result || result->ops.empty() || result->ops[0].created.empty()) return loia::nullopt;
        return result->ops[0].created.front();
    };

    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;

    const loia::Optional<ElementId> first = enter(
        "EnterNotes a chord", 0, 1, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60, loia::nullopt}, engrave::Pitch{64, loia::nullopt}));
    const loia::Optional<ElementId> second =
        enter("EnterNotes a second chord", 1, 4, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60, loia::nullopt}));
    enter("EnterNotes a rest", 2, 4, {});
    if (!first || !second) return document;
    // The first note of the first chord, for AddTie.
    {
        const auto found = engrave::resolve(master_of(doc), *first);
        if (found && found->object && found->object->is_chord()) {
            const auto &notes = engrave::score::to_chord(found->object)->notes();
            if (!notes.empty()) note = engrave::from_engine(notes.front()->eid());
        }
    }

    apply("Add an articulation", engrave::Add{*first, "Articulation", Props::of(Prop{"symbol", engrave::Enum{"articStaccatoAbove"}})});
    apply("Add a fermata", engrave::Add{address(0, 1), "Fermata", Props::of(Prop{"symbol", engrave::Enum{"fermataAbove"}})});
    apply("Add a dynamic",
          engrave::Add{address(0, 1), "Dynamic",
                       Props::of(Prop{"DYNAMIC_TYPE", engrave::Enum{"ff"}}, Prop{"text", loia::String("<sym>dynamicFF</sym>")})});
    apply("Add a staff text", engrave::Add{address(0, 1), "StaffText", Props::of(Prop{"text", loia::String("dolce")})});
    apply("Add a tempo", engrave::Add{address(0, 1), "Tempo", Props::of(Prop{"text", loia::String("Allegro")})});
    apply("AddText lyrics", engrave::AddText{address(0, 1), "lyrics_odd", "la"});
    apply("AddText system text", engrave::AddText{address(0, 1), "system", "solo"});
    apply("AddSpanner a slur", engrave::AddSpanner{"Slur", *first, *second, {}});
    apply("AddSpanner a hairpin", engrave::AddSpanner{"HairPin", *first, *second, {}});
    if (note) apply("AddTie", engrave::AddTie{*note});
    apply("AddTuplet", engrave::AddTuplet{*second, *second, 3, 2});
    apply("InsertClef", engrave::InsertClef{.at = address(0, 1), .clef = "F"});
    apply("InsertMeasures a measure", engrave::InsertMeasures{.before = loia::nullopt, .count = 1, .kind = "Measure"});
    apply("InsertMeasures a frame", engrave::InsertMeasures{.before = loia::nullopt, .count = 1, .kind = "VBox"});
    apply("SetLayoutBreak", engrave::SetLayoutBreak{first_measure, "line", true});
    apply("AddPart", engrave::AddPart{"flute", loia::nullopt});
    apply("AddStaff", engrave::AddStaff{first_part});
    apply("GenerateExcerpts", engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{first_part})});
    return document;
}

void expect_first_ids(engrave::Document &document) {
    MasterScore &master = master_of(document);
    loia::HashMap<loia::String, loia::String> by_text;
    int exposed = 0;
    for (EngravingObject *object : engrave::document_objects(master)) {
        if (!engrave::takes_id(*object)) continue;
        const engrave::score::EID eid = object->eid();
        REQUIRE(eid.is_valid(), "{} has no id", object_name(*object));
        // The public text form is the engine's, byte for byte.
        CHECK(engrave::to_string(engrave::from_engine(eid)) == eid.to_string());
        const auto [entry, inserted] = by_text.emplace(eid.to_string(), object_name(*object));
        CHECK(inserted, "id {} names both {} and {}", entry->first, entry->second, object_name(*object));
        ++exposed;
    }
    CHECK(exposed > 0, "the score exposes no element at all");
    expect_inv(document);
}

CraftedInput crafted_input() {
    CraftedInput input;
    for (const auto &path : g_corpus) {
        const loia::StrView extension = engrave::fs::extension(path);
        if (extension != ".musicxml" && extension != ".mxl" && extension != ".mid") continue;
        auto document = open_path(path);
        if (!document) continue;
        MasterScore &master = master_of(**document);
        if (master.excerpts().empty()) loia::ignore = engrave::runtime::generate_score_excerpts(&master);
        engrave::assign_missing_ids(master);
        loia::String written = export_mscx(**document);
        if (!written.contains("version=\"5.00\"")) continue;
        input.master = loia::move(written);
        if (!master.excerpts().empty()) input.excerpt = export_mscx(**document, 0);
        return input;
    }
    return input;
}

/// The spans of the text inside every <eid> element.
loia::Vec<loia::Pair<loia::usize, loia::usize>> eid_spans(loia::StrView text) {
    loia::Vec<loia::Pair<loia::usize, loia::usize>> spans;
    constexpr loia::StrView open = "<eid>";
    constexpr loia::StrView close = "</eid>";
    for (auto at = text.find(open); at; at = text.find(open, *at)) {
        const loia::usize start = *at + open.size();
        const auto end = text.find(close, start);
        if (!end) break;
        spans.push_back({start, *end});
        at = end;
    }
    return spans;
}

/// The text with the n-th id replaced.
loia::String with_eid(loia::StrView text, loia::usize index, loia::StrView value) {
    const auto spans = eid_spans(text);
    if (index >= spans.size()) return loia::String(text);
    return spliced(text, spans[index].first, spans[index].second - spans[index].first, value);
}

/// The text with every id `from` renamed to `to`, which gives two elements one id.
loia::String with_copied_id(loia::StrView text, loia::StrView from, loia::StrView to) {
    const loia::String needle = ">" + loia::String(from) + "<";
    const loia::String replacement = ">" + loia::String(to) + "<";
    loia::String out(text);
    for (auto at = out.find(needle); at; at = out.find(needle, *at + replacement.size())) {
        out = spliced(out, *at, needle.size(), replacement);
    }
    return out;
}

/// A corpus MSCX file that has ids of its own and, if asked, a tag.
loia::String corpus_mscx(loia::StrView tag) {
    for (const auto &path : g_corpus) {
        if (engrave::fs::extension(path) != ".mscx") continue;
        const loia::String text = read_text(path);
        if (!text.contains("<eid>")) continue;
        if (!tag.empty() && !text.contains(tag)) continue;
        return path;
    }
    return {};
}

/// The id texts of a corpus file, with the type of the element each names.
loia::BTreeMap<loia::String, loia::String> id_types(loia::StrView text) {
    loia::BTreeMap<loia::String, loia::String> types;
    auto document = open_text(text);
    if (!document) return types;
    for (const engrave::LiveId &entry : engrave::live_ids(master_of(**document))) {
        types.emplace(engrave::to_string(entry.id), object_name(*entry.object));
    }
    return types;
}

bool warned_about(engrave::Document &document, loia::StrView text) {
    for (const auto &diagnostic : document.diagnostics()) {
        if (diagnostic.severity == engrave::Severity::WARNING && loia::StrView(diagnostic.message).contains(text)) return true;
    }
    return false;
}

/// Whether the crafted text gives the reader a duplicate to repair.
bool reader_sees_duplicate(loia::StrView text) {
    auto document = open_text(text);
    if (!document) return false;
    return master_of(**document).eid_register()->repairs().duplicate > 0;
}

void expect_repaired(loia::StrView text) {
    auto document = open_text(text);
    REQUIRE(document);
    MasterScore &master = master_of(**document);
    // If the reader keeps both elements it repairs the duplicate; if it rebuilds one of
    // them, there is nothing left to repair and the register is consistent either way.
    const bool repaired = master.eid_register()->repairs().any();
    if (repaired) CHECK(warned_about(**document, "shared an id"));
    CHECK(!engrave::live_ids(master).empty());
    expect_inv(**document);

    // The repaired score is usable: it saves and comes back with the same ids.
    const auto before = element_map(**document);
    auto reloaded = reopen(**document);
    if (reloaded) {
        CHECK(element_map(**reloaded) == before);
        expect_inv(**reloaded);
    }

    // A caller that cannot accept the repair asks for strict ids instead.
    auto strict = g_engine->open(as_bytes(text), {.strict_ids = true});
    if (repaired) {
        REQUIRE(!strict);
        CHECK(strict.error().code == ErrorCode::INVALID_INPUT);
    } else {
        CHECK(strict, "a dropped duplicate does not need strict ids to reject it");
    }
}

} // namespace handles_test
