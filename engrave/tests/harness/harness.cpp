module;

#include <loia/macros/test.h>

module engrave.test_core;

import loia;
import loia.test;
import engrave.fs;
import engrave.score.dom;
import engrave.api.internal;

namespace engrave::harness {
namespace {
using engrave::score::EngravingObject;
using engrave::score::MasterScore;
using engrave::score::Measure;
using engrave::score::Score;
using engrave::score::Segment;

loia::String inv(Document &document) {
    MasterScore &master = master_of(document);
    loia::HashSet<const EngravingObject *> objects;
    for (EngravingObject *object : document_objects(master)) objects.insert(object);
    for (const auto &[eid, object] : master.eid_register()->entries()) {
        if (object->eid() != eid) return eid.to_string() + ": the reverse entry disagrees";
        if (id_class(*object) == IdClass::PERSISTED && !objects.contains(object) && !in_score(master, object))
            return eid.to_string() + " names an element that left the document";
    }
    for (const LiveId &entry : live_ids(master)) {
        if (master.eid_register()->item_from_eid(to_engine(entry.id)) != entry.object)
            return to_string(entry.id) + " names another element";
    }
    for (const EngravingObject *object : objects) {
        if (takes_id(*object) && !object->eid().is_valid()) return loia::String(object->type_name()) + " has no id";
    }
    return {};
}

loia::Vec<OpCase> &cases() {
    static loia::Vec<OpCase> all;
    return all;
}
} // namespace

Fingerprint fingerprint(Document &document) {
    MasterScore &master = master_of(document);
    Fingerprint print;
    print.semantic = engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master), 1);
    for (const LiveId &entry : live_ids(master)) {
        print.ids.push_back(loia::format("{} {} {}/{}/{}", to_string(entry.id), entry.object->type_name(), entry.placement.score,
                                         entry.placement.tick, entry.placement.track));
    }
    loia::sort(print.ids.begin(), print.ids.end());
    print.revision = document.revision();
    return print;
}

bool register_cases(loia::Span<OpCase> group) {
    for (OpCase &op_case : group) cases().push_back(loia::move(op_case));
    return true;
}

const loia::Vec<OpCase> &registered_cases() { return cases(); }

MasterScore &master_of(Document &document) { return *DocAccess::master_score(document); }

loia::Vec<Score *> scores_of(Document &document) {
    const auto &list = master_of(document).score_list();
    loia::Vec<Score *> scores;
    for (Score *score : list) scores.push_back(score);
    return scores;
}

loia::Vec<Measure *> measures_of(Score *score) {
    loia::Vec<Measure *> measures;
    for (Measure *measure = score->first_measure(); measure; measure = measure->next_measure()) measures.push_back(measure);
    return measures;
}

Measure *measure_at(Score *score, int index) {
    Measure *measure = score->first_measure();
    for (int i = 0; i < index && measure; ++i) measure = measure->next_measure();
    return measure;
}

Measure &measure_of(Score &score, loia::usize index) {
    Measure *measure = measure_at(&score, static_cast<int>(index));
    if (!measure) loia::panic(loia::format("the score has no measure {}", index));
    return *measure;
}

ElementId id_of(const EngravingObject &object) {
    if (!object.eid().is_valid()) loia::panic(loia::format("a {} has no id", object.type_name()));
    return from_engine(object.eid());
}

ElementId find_id(Document &document, loia::StrView type, loia::Optional<loia::FnRef<bool(const EngravingObject &)>> match) {
    // Document order, not id order: an imported score gets new random ids on every open.
    for (const EngravingObject *object : document_objects(master_of(document))) {
        if (object->type_name() != type || !takes_id(*object) || !object->eid().is_valid()) continue;
        if (!match || (*match)(*object)) return from_engine(object->eid());
    }
    loia::panic(loia::format("the fixture has no matching {} with an id", type));
}

ElementId nth_id(Document &document, loia::StrView type, loia::usize index) {
    loia::usize seen = 0;
    return find_id(document, type, [&seen, index](const EngravingObject &) { return seen++ == index; });
}

EngravingObject &element(Document &document, const ElementId &id) {
    const auto found = resolve(master_of(document), id);
    if (!found) loia::panic(found.error().message);
    return *found->object;
}

Value property(Document &document, const ElementId &id, loia::StrView name) {
    const engrave::score::Pid pid = api::pid_of(name);
    if (pid == engrave::score::Pid::END) loia::panic(loia::format("no property '{}'", name));
    return api::to_value(engrave::score::property_type(pid), element(document, id).get_property(pid));
}

ScoreSel excerpt(Document &document, loia::usize index) {
    const auto &excerpts = master_of(document).excerpts();
    if (index >= excerpts.size()) loia::panic(loia::format("the fixture has no excerpt {}", index));
    return {from_engine(excerpts[index]->excerpt_score()->eid())};
}

SegmentAddress address_in(Score &score, loia::usize index, loia::i32 staff, loia::i32 voice, Fraction offset) {
    const Measure &measure = measure_of(score, index);
    const engrave::score::Fraction tick =
        measure.tick() + engrave::score::Fraction(static_cast<int>(offset.num), static_cast<int>(offset.den));
    return {.measure = from_engine(measure.eid()),
            .staff = staff,
            .voice = voice,
            .tick = {tick.numerator(), tick.denominator()},
            .kind = "ChordRest"};
}

Segment &segment_of(Document &document, const SegmentAddress &address) {
    const Result<Resolved> found = resolve(master_of(document), Address{address});
    if (!found) loia::panic(found.error().message);
    return *engrave::score::to_segment(found->object);
}

loia::Optional<loia::Box<Document>> open_golden(loia::StrView name) {
    const auto &env = engrave::test::core_env();
    const auto found = loia::find_if(env.golden_corpus.begin(), env.golden_corpus.end(),
                                     [name](const loia::String &path) { return engrave::fs::filename(path) == name; });
    CHECK(found != env.golden_corpus.end(), "{} is not in the corpus", name);
    if (found == env.golden_corpus.end()) return loia::nullopt;
    auto document = env.engine->open(*found);
    CHECK(document, "{}: {}", name, document.error().message.c_str());
    return document ? loia::Optional<loia::Box<Document>>(loia::move(*document)) : loia::nullopt;
}

loia::Optional<loia::Box<Document>> reopen_doc(Document &document, Format format, ScoreSel score, CaptureOptions capture) {
    auto saved = document.export_score({.format = format, .score = score, .capture = loia::move(capture)});
    CHECK(saved, "{}", saved.error().message.c_str());
    if (!saved) return loia::nullopt;
    auto reopened = engrave::test::core_env().engine->open(saved->as_span(), {.format = format});
    CHECK(reopened, "{}", reopened.error().message.c_str());
    return reopened ? loia::Optional<loia::Box<Document>>(loia::move(*reopened)) : loia::nullopt;
}

loia::String run_case(Engine &engine, const OpCase &op_case, loia::StrView fixture) {
    auto opened = engine.open(fixture);
    if (!opened) return "fail: " + opened.error().message;
    auto document = loia::move(*opened);
    const auto after_layout = [](Document &doc) {
        for (Score *score : master_of(doc).score_list()) score->ensure_layout();
        return fingerprint(doc);
    };
    const Fingerprint before = after_layout(*document);
    const Batch batch = op_case.make(*document);
    const auto result = document->edit(batch, before.revision);
    if (!result) return loia::format("fail: the batch failed: {}", to_string(result.error().code));
    const Fingerprint after = after_layout(*document);
    if (after.revision != before.revision + 1) return loia::format("fail: revision {} after {}", after.revision, before.revision);
    if (const loia::String problem = inv(*document); !problem.empty()) return "fail: INV: " + problem;
    if (const loia::String problem = op_case.expect(*document, before, after); !problem.empty()) return "fail: " + problem;

    const auto saved = document->export_score({.format = Format::MSCZ});
    if (!saved) return "fail: the save failed";
    auto reopened = engine.open(saved->as_span());
    if (!reopened) return "fail: the reopen failed";
    const Fingerprint again = after_layout(**reopened);
    if (again.semantic != after.semantic) return "fail: the reopen changed the semantic dump";
    if (again.ids != after.ids) return "fail: the reopen changed the ids";
    return {};
}
} // namespace engrave::harness
