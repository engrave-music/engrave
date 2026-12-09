// Evidence cases of EnterNotes, SetPitch, SetDuration and Remove.

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/variant.h>

#include "engrave/src/api/handles.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tie.h"

namespace engrave::harness { namespace {

using mu::engraving::Chord;
using mu::engraving::EngravingItem;
using mu::engraving::EngravingObject;
using mu::engraving::Note;

using Matcher = loia::UniqueFn<bool(const EngravingObject &) const>;

loia::Optional<loia::FnRef<bool(const EngravingObject &)>> matcher_ref(const Matcher &match) {
    return match ? loia::Optional<loia::FnRef<bool(const EngravingObject &)>>(match) : loia::nullopt;
}

struct Removal {
    ElementId target;
    loia::Optional<SegmentAddress> at;
    Fraction length;
    loia::Vec<int> remaining;
    loia::Vec<ElementId> linked;
};

bool same(Fraction left, Fraction right) { return left.num * right.den == right.num * left.den; }

SegmentAddress address_of(const mu::engraving::ChordRest &cr) {
    return {.measure = from_engine(cr.measure()->eid()),
            .staff = static_cast<loia::i32>(cr.staff_idx()),
            .voice = static_cast<loia::i32>(cr.voice()),
            .tick = {cr.tick().numerator(), cr.tick().denominator()},
            .kind = "ChordRest"};
}

EngravingItem *item_at(Document &document, const SegmentAddress &address) {
    return segment_of(document, address).element(mu::engraving::staff2track(address.staff, address.voice));
}

EngravingObject *find(Document &document, const Ref &ref) {
    const Result<Resolved> found = loia::holds_alternative<ElementId>(ref) ? resolve(master_of(document), loia::get<ElementId>(ref)) :
                                                                             resolve(master_of(document), loia::get<Address>(ref));
    return found ? found->object : nullptr;
}

Fraction length_of(const EngravingItem &item) {
    const mu::engraving::Fraction ticks = mu::engraving::to_chord_rest(&item)->ticks();
    return {ticks.numerator(), ticks.denominator()};
}

loia::Vec<int> pitches_of(const EngravingItem &item) {
    loia::Vec<int> pitches;
    if (!item.is_chord()) return pitches;
    for (const Note *note : mu::engraving::to_chord(&item)->notes()) pitches.push_back(note->pitch());
    loia::sort(pitches.begin(), pitches.end());
    return pitches;
}

loia::String expect_entered(Document &document, const SegmentAddress &address, Fraction length, loia::Vec<int> pitches) {
    EngravingItem *item = item_at(document, address);
    if (!item) return "nothing was entered";
    if (!same(length_of(*item), length)) return "the entered chord or rest has another length";
    if (pitches.empty()) return item->is_rest() ? loia::String{} : "a rest was not entered";
    if (!item->is_chord()) return "a chord was not entered";
    loia::sort(pitches.begin(), pitches.end());
    return pitches_of(*item) == pitches ? loia::String{} : "the entered chord has other pitches";
}

OpCase enter_case(loia::String name, loia::String fixture, loia::usize measure, loia::i32 staff, loia::i32 voice, Fraction offset,
                  Fraction duration, loia::Vec<Pitch> pitches,
                  loia::UniqueFn<loia::String(Document &, const SegmentAddress &) const> expect) {
    auto at = loia::make_arc<SegmentAddress>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [at, measure, staff, voice, offset, duration, pitches = loia::move(pitches)](Document &document) {
                *at = address_in(master_of(document), measure, staff, voice, offset);
                return make_batch(EnterNotes{*at, duration, pitches});
            },
        .expect = [at, expect = loia::move(expect)](Document &document, const Fingerprint &,
                                                    const Fingerprint &) { return expect(document, *at); },
    };
}

OpCase pitch_case(loia::String name, loia::String fixture, int pitch, loia::Optional<int> tpc, Matcher match = {}) {
    struct Shared {
        ElementId note;
        loia::Vec<int> others;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [shared, match = loia::move(match), pitch, tpc](Document &document) {
                shared->note = find_id(document, "Note", matcher_ref(match));
                const Note &note = *mu::engraving::to_note(&element(document, shared->note));
                shared->others = pitches_of(*note.chord());
                loia::ignore = shared->others.erase_if([&note](int p) { return p == note.pitch(); });
                return make_batch(SetPitch{shared->note, pitch, tpc});
            },
        .expect = [shared, pitch, tpc](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            EngravingObject *object = find(document, shared->note);
            if (!object) return "the note is gone";
            if (!object->is_note()) return "the id no longer names a note";
            Note &note = *mu::engraving::to_note(object);
            if (note.pitch() != pitch) return loia::format("the pitch is {} and not {}", note.pitch(), pitch);
            if (note.tpc1() != (tpc ? *tpc : note.tpc1default(pitch))) return "the concert spelling is another one";
            if (note.staff()->transpose(note.chord()->tick()).is_zero() && note.tpc2() != note.tpc1())
                return "the written spelling differs on a staff that does not transpose";
            const auto chord_pitches = pitches_of(*note.chord());
            for (const int other : shared->others)
                if (!loia::contains(loia::Span<const int>(chord_pitches.data(), chord_pitches.size()), other))
                    return loia::format("the chord lost its pitch {}", other);
            for (const EngravingObject *linked : note.link_list())
                if (linked != &note && linked->is_note() && mu::engraving::to_note(linked)->pitch() != pitch)
                    return "a linked note kept its pitch";
            return {};
        },
    };
}

OpCase duration_case(loia::String name, loia::String fixture, loia::String type, Fraction duration) {
    struct Shared {
        ElementId chord_rest;
        SegmentAddress at;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [shared, type, duration](Document &document) {
                shared->chord_rest = find_id(document, type);
                shared->at = address_of(*mu::engraving::to_chord_rest(&element(document, shared->chord_rest)));
                return make_batch(SetDuration{shared->chord_rest, duration});
            },
        .expect = [shared, duration](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            EngravingObject *object = find(document, shared->chord_rest);
            if (!object) return "the chord or rest is gone";
            if (item_at(document, shared->at) != object) return "the segment holds another element";
            return same(length_of(*mu::engraving::to_engraving_item(object)), duration) ? loia::String{} : "it has another length";
        },
    };
}

OpCase remove_case(loia::String name, loia::String fixture, loia::String type, Matcher match,
                   loia::UniqueFn<loia::String(Document &, const Removal &) const> expect) {
    auto removal = loia::make_arc<Removal>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [removal, type, match = loia::move(match)](Document &document) {
                *removal = {};
                removal->target = find_id(document, type, matcher_ref(match));
                EngravingObject &object = element(document, removal->target);
                for (const EngravingObject *linked : object.link_list())
                    if (linked != &object && takes_id(*linked) && linked->eid().is_valid())
                        removal->linked.push_back(from_engine(linked->eid()));
                if (object.is_engraving_item() && mu::engraving::to_engraving_item(&object)->is_chord_rest()) {
                    EngravingItem &item = *mu::engraving::to_engraving_item(&object);
                    removal->at = address_of(*mu::engraving::to_chord_rest(&item));
                    removal->length = length_of(item);
                } else if (object.is_note()) {
                    Note &note = *mu::engraving::to_note(&object);
                    removal->at = address_of(*note.chord());
                    removal->remaining = pitches_of(*note.chord());
                    loia::ignore = removal->remaining.erase_if([&note](int p) { return p == note.pitch(); });
                }
                return make_batch(Remove{removal->target});
            },
        .expect = [removal, expect = loia::move(expect)](Document &document, const Fingerprint &,
                                                         const Fingerprint &) { return expect(document, *removal); },
    };
}

loia::String expect_removed_chord(Document &document, const Removal &removal) {
    if (find(document, removal.target)) return "the chord is still there";
    for (const ElementId &linked : removal.linked)
        if (find(document, linked)) return "a linked copy is still there";
    if (!removal.at) return "the case did not record where the chord sat";
    EngravingItem *item = item_at(document, *removal.at);
    if (!item || !item->is_rest()) return "no rest took its place";
    return same(length_of(*item), removal.length) ? loia::String{} : "the rest has another length";
}

loia::String expect_removed_note(Document &document, const Removal &removal) {
    if (find(document, removal.target)) return "the note is still there";
    if (!removal.at) return "the case did not record where the chord sat";
    EngravingItem *item = item_at(document, *removal.at);
    if (!item || !item->is_chord()) return "the chord went with the note";
    return pitches_of(*item) == removal.remaining ? loia::String{} : "the chord lost another note";
}

const bool registered = register_cases({
    enter_case("EnterNotes rest replaces a chord", "chordline_path.mscx", 0, 0, 0, {0, 1}, {1, 4}, {},
               [](Document &document, const SegmentAddress &at) { return expect_entered(document, at, {1, 4}, loia::Vec<int>{}); }),
    enter_case(
        "EnterNotes chord replaces a rest", "chordline_path.mscx", 0, 0, 0, {3, 4}, {1, 4},
        loia::Vec<Pitch>::of(Pitch{60}, Pitch{64}, Pitch{67}),
        [](Document &document, const SegmentAddress &at) { return expect_entered(document, at, {1, 4}, loia::Vec<int>::of(60, 64, 67)); }),
    enter_case("EnterNotes tied across a barline", "chordline_path.mscx", 0, 0, 0, {3, 4}, {1, 2}, loia::Vec<Pitch>::of(Pitch{65}),
               [](Document &document, const SegmentAddress &at) -> loia::String {
                   if (loia::String problem = expect_entered(document, at, {1, 4}, loia::Vec<int>::of(65)); !problem.empty())
                       return problem;
                   const Note &note = *mu::engraving::to_chord(item_at(document, at))->notes().front();
                   if (!note.tie_for()) return "the tie to the next bar is missing";
                   const Note *next = note.tie_for()->end_note();
                   if (!next || next->pitch() != 65) return "the tie ends on another pitch";
                   return {};
               }),

    pitch_case("SetPitch with a spelling", "chordline_path.mscx", 63, 11),
    pitch_case("SetPitch note of a chord", "layout_elements.mscx", 53, loia::nullopt,
               [](const EngravingObject &object) { return mu::engraving::to_note(&object)->pitch() == 52; }),
    pitch_case("SetPitch linked part", "linked_parts.mscx", 74, loia::nullopt),

    duration_case("SetDuration shorter", "chordline_path.mscx", "Chord", {1, 8}),
    duration_case("SetDuration longer in a hairpin score", "hairpins_and_repeats.mscx", "Chord", {1, 2}),
    duration_case("SetDuration of a rest", "chordline_path.mscx", "Rest", {1, 8}),

    remove_case("Remove a chord", "chordline_path.mscx", "Chord", {}, expect_removed_chord),
    remove_case(
        "Remove a note of a chord", "layout_elements.mscx", "Note",
        [](const EngravingObject &object) {
            const Chord *chord = mu::engraving::to_note(&object)->chord();
            return chord && chord->notes().size() == 3;
        },
        expect_removed_note),
    remove_case("Remove a dynamic", "hairpins_and_repeats.mscx", "Dynamic", {},
                [](Document &document, const Removal &removal) {
                    return find(document, removal.target) ? loia::String("the dynamic is still there") : loia::String{};
                }),
});

}} // namespace engrave::harness
