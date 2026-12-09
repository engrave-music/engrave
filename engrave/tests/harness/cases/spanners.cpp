// Evidence cases of AddSpanner, AddTie and AddTuplet.

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/flat_set.h>
#include <loia/io.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/value_codec.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordrest.h"
#include "engraving/dom/durationtype.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/property.h"
#include "engraving/dom/score.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/utils.h"
#include "engraving/types/fraction.h"

namespace engrave::harness { namespace {

using mu::engraving::ChordRest;
using mu::engraving::EngravingObject;
using mu::engraving::Note;
using mu::engraving::Score;
using mu::engraving::Spanner;
using mu::engraving::Tuplet;

loia::Vec<loia::Vec<ChordRest *>> tracks(Document &document) {
    loia::FlatMap<mu::engraving::track_idx_t, loia::Vec<ChordRest *>> by_track;
    for (EngravingObject *object : document_objects(master_of(document))) {
        if (!object->is_chord_rest() || object->score() != &master_of(document)) continue;
        if (!takes_id(*object) || !object->eid().is_valid()) continue;
        ChordRest *rest = mu::engraving::to_chord_rest(object);
        if (!rest->is_grace()) by_track[rest->track()].push_back(rest);
    }
    loia::Vec<loia::Vec<ChordRest *>> out;
    for (auto &[track, rests] : by_track) {
        loia::sort(rests.begin(), rests.end(), [](const ChordRest *a, const ChordRest *b) noexcept { return a->tick() < b->tick(); });
        out.push_back(loia::move(rests));
    }
    return out;
}

loia::Pair<ChordRest *, ChordRest *> neighbours(Document &document) {
    for (const auto &rests : tracks(document))
        for (loia::usize i = 1; i < rests.size(); ++i)
            if (rests[i - 1]->tick() + rests[i - 1]->ticks() == rests[i]->tick()) return {rests[i - 1], rests[i]};
    loia::panic("the fixture has no two neighbouring chord rests to span");
}

Note *tiable_note(Document &document) {
    for (const auto &rests : tracks(document))
        for (ChordRest *rest : rests) {
            if (!rest->is_chord()) continue;
            for (Note *note : mu::engraving::to_chord(rest)->notes()) {
                Note *end = mu::engraving::search_tie_note(note);
                if (!note->tie_for() && !note->tie_back() && end && !end->tie_back()) return note;
            }
        }
    loia::panic("the fixture has no note that a tie can follow");
}

bool tuplet_fits(const ChordRest &rest, int actual, int normal) {
    if (rest.is_chord()) {
        const auto &notes = mu::engraving::to_chord(&rest)->notes();
        if (loia::any_of(notes.begin(), notes.end(), [](const Note *note) { return note->tie_for() || note->tie_back(); })) return false;
    }
    const mu::engraving::Fraction base = rest.ticks().reduced() * mu::engraving::Fraction(1, normal);
    return mu::engraving::TDuration::is_valid(base) &&
           rest.score()->can_add_tuplet(&rest, mu::engraving::Fraction(actual, normal), mu::engraving::TDuration(base));
}

loia::Vec<ChordRest *> tuplet_rests(Document &document, loia::usize count, int actual, int normal) {
    for (const auto &rests : tracks(document)) {
        if (count == 0 || count > rests.size()) continue;
        for (loia::usize i = 0; i + count <= rests.size(); ++i) {
            bool fits = true;
            for (loia::usize j = i; j < i + count && fits; ++j) {
                if (!tuplet_fits(*rests[j], actual, normal)) fits = false;
                if (j > i && rests[j - 1]->tick() + rests[j - 1]->ticks() != rests[j]->tick()) fits = false;
            }
            if (fits) {
                loia::Vec<ChordRest *> picked;
                for (loia::usize j = i; j < i + count; ++j) picked.push_back(rests[j]);
                return picked;
            }
        }
    }
    loia::panic("the fixture has no chord rest a tuplet divides");
}

OpCase spanner_case(loia::String name, loia::String fixture, loia::String type, bool exact_end,
                    loia::Vec<loia::Pair<loia::String, Value>> props = {}) {
    struct Span {
        mu::engraving::Fraction from;
        mu::engraving::Fraction to;
        loia::Vec<const Spanner *> existing;
    };

    auto span = loia::make_arc<Span>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [span, type, props](Document &document) {
                const auto ends = neighbours(document);
                span->from = ends.first->tick();
                span->to = ends.second->tick();
                const loia::Vec<Spanner *> spanners = master_of(document).spanner_list();
                span->existing.clear();
                for (const Spanner *spanner : spanners) span->existing.push_back(spanner);
                return make_batch(AddSpanner{type, id_of(*ends.first), id_of(*ends.second), props});
            },
        .expect = [span, type, exact_end, props](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            const loia::Vec<Score *> scores = scores_of(document);
            for (loia::usize i = 0; i < scores.size(); ++i) {
                const auto list = scores[i]->spanner_list();
                if (loia::none_of(list.begin(), list.end(), [&type](const Spanner *s) { return s->type_name() == type; }))
                    return loia::format("score {} has no {}", i, type);
            }
            Spanner *found = nullptr;
            for (Spanner *spanner : scores.front()->spanner_list()) {
                if (spanner->type_name() == type &&
                    loia::find(span->existing.begin(), span->existing.end(), spanner) == span->existing.end()) {
                    found = spanner;
                    break;
                }
            }
            if (!found) return loia::format("the edit added no {}", type);
            if (found->tick() != span->from) return loia::format("the {} starts at another tick", type);
            if (exact_end ? found->tick2() != span->to : found->tick2() < span->to)
                return loia::format("the {} ends at another tick", type);
            for (const auto &[prop_name, value] : props) {
                const mu::engraving::Pid pid = api::pid_of(prop_name);
                if (api::to_value(mu::engraving::property_type(pid), found->get_property(pid)) != value)
                    return loia::format("the {} did not take '{}'", type, prop_name);
            }
            return {};
        },
    };
}

OpCase tie_case(loia::String name, loia::String fixture) {
    struct Tied {
        ElementId start;
        ElementId end;
        mu::engraving::Fraction tick;
        mu::engraving::track_idx_t track = 0;
    };

    auto tied = loia::make_arc<Tied>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [tied](Document &document) {
                Note *note = tiable_note(document);
                Note *end = mu::engraving::search_tie_note(note);
                tied->start = id_of(*note);
                tied->end = id_of(*end);
                tied->tick = note->chord()->tick();
                tied->track = note->track();
                return make_batch(AddTie{tied->start});
            },
        .expect = [tied](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            Note *note = mu::engraving::to_note(&element(document, tied->start));
            Note *end = mu::engraving::to_note(&element(document, tied->end));
            if (!note->tie_for()) return "the note has no tie";
            if (note->tie_for()->end_note() != end) return "the tie ends at another note";
            if (end->tie_back() != note->tie_for()) return "the end note does not point back at the tie";
            const loia::Vec<Score *> scores = scores_of(document);
            for (loia::usize i = 0; i < scores.size(); ++i) {
                ChordRest *rest = scores[i]->find_cr(tied->tick, tied->track);
                if (!rest || !rest->is_chord()) return loia::format("score {} has no chord at the tied note", i);
                const auto &notes = mu::engraving::to_chord(rest)->notes();
                if (loia::none_of(notes.begin(), notes.end(), [](const Note *copy) { return copy->tie_for() != nullptr; }))
                    return loia::format("score {} did not get the tie", i);
            }
            return {};
        },
    };
}

OpCase tuplet_case(loia::String name, loia::String fixture, loia::usize count, int actual, int normal) {
    struct Tupleted {
        mu::engraving::track_idx_t track = 0;
        loia::Vec<mu::engraving::Fraction> ticks;
    };

    auto tupleted = loia::make_arc<Tupleted>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [tupleted, count, actual, normal](Document &document) {
                const loia::Vec<ChordRest *> rests = tuplet_rests(document, count, actual, normal);
                tupleted->track = rests.front()->track();
                tupleted->ticks.clear();
                for (const ChordRest *rest : rests) tupleted->ticks.push_back(rest->tick());
                return make_batch(AddTuplet{id_of(*rests.front()), id_of(*rests.back()), actual, normal});
            },
        .expect = [tupleted, actual, normal](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            for (const mu::engraving::Fraction &tick : tupleted->ticks) {
                for (Score *score : scores_of(document)) {
                    const Tuplet *found = nullptr;
                    for (EngravingObject *object : document_objects(master_of(document))) {
                        if (!object->is_tuplet() || object->score() != score) continue;
                        const Tuplet *tuplet = mu::engraving::to_tuplet(object);
                        if (tuplet->tick() == tick && tuplet->track() == tupleted->track) {
                            found = tuplet;
                            break;
                        }
                    }
                    if (!found) return loia::format("a score has no tuplet at tick {}", tick.to_string());
                    if (found->ratio() != mu::engraving::Fraction(actual, normal)) return "the tuplet has another ratio";
                    if (found->elements().size() != static_cast<loia::usize>(actual))
                        return "the tuplet does not hold as many elements as asked";
                }
            }
            return {};
        },
    };
}

const bool registered = register_cases({
    spanner_case("AddSpanner slur", "lyrics.mscx", "Slur", false),
    spanner_case("AddSpanner hairpin with a property", "hairpins_and_repeats.mscx", "HairPin", true,
                 loia::Vec<loia::Pair<loia::String, Value>>::of(loia::Pair<loia::String, Value>{"offset", Point{0.5, 1.5}})),
    tie_case("AddTie over repeats", "hairpins_and_repeats.mscx"),
    tie_case("AddTie in a slurred passage", "slurs.mscz"),
    tuplet_case("AddTuplet on a chord", "chordline_path.mscx", 1, 3, 2),
    tuplet_case("AddTuplet over two chords", "pedal.mscx", 2, 3, 2),
});

}} // namespace engrave::harness
