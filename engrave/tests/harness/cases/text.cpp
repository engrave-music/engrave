// Evidence cases of AddText and Add.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <loia/arc.h>
#include <loia/math.h>

#include "engrave/src/api/handles.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/fermata.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/textbase.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"

namespace engrave::harness { namespace {

using mu::engraving::Articulation;
using mu::engraving::Chord;
using mu::engraving::Dynamic;
using mu::engraving::DynamicType;
using mu::engraving::ElementType;
using mu::engraving::EngravingItem;
using mu::engraving::EngravingObject;
using mu::engraving::Lyrics;
using mu::engraving::Measure;
using mu::engraving::Score;
using mu::engraving::Segment;
using mu::engraving::SymId;
using mu::engraving::TextBase;

using Expect = loia::UniqueFn<std::string(Document &, const SegmentAddress &) const>;

// --- the document as the checks find it ----------------------------------------

Measure &measure_of(Score &score, std::size_t index) {
    Measure *measure = score.first_measure();
    for (std::size_t i = 0; i < index && measure; ++i) measure = measure->next_measure();
    if (!measure) throw std::invalid_argument(to_std(loia::format("the score has no measure {}", index)));
    return *measure;
}

// A ChordRest segment of a score's measure, with the staff and the voice it belongs to.
SegmentAddress address_in(Score &score, std::size_t index, std::int32_t staff, std::int32_t voice, Fraction offset) {
    const Measure &measure = measure_of(score, index);
    const mu::engraving::Fraction tick =
        measure.tick() + mu::engraving::Fraction(static_cast<int>(offset.num), static_cast<int>(offset.den));
    SegmentAddress address;
    address.measure = from_engine(measure.eid());
    address.staff = staff;
    address.voice = voice;
    address.tick = {tick.numerator(), tick.denominator()};
    address.kind = "ChordRest";
    return address;
}

Segment &segment_of(Document &document, const SegmentAddress &address) {
    const Result<Resolved> found = resolve(master_of(document), Address{address});
    if (!found) throw std::invalid_argument(found.error().message.c_str());
    return *mu::engraving::to_segment(found->object);
}

mu::engraving::track_idx_t track_of(const SegmentAddress &address) { return mu::engraving::staff2track(address.staff, address.voice); }

// --- what a case made ----------------------------------------------------------

// The text of a type at an address's track, found by its text: no fixture has the
// text a case writes.
EngravingItem *find_text(Segment &segment, ElementType type, std::string_view text, mu::engraving::track_idx_t track) {
    for (EngravingItem *item : segment.find_annotations(type, track, track)) {
        if (item->is_text_base() && mu::engraving::to_text_base(item)->plain_text().to_std_string() == text) return item;
    }
    return nullptr;
}

std::string expect_text(Document &document, const SegmentAddress &at, ElementType type, std::string_view text) {
    EngravingItem *item = find_text(segment_of(document, at), type, text, track_of(at));
    if (!item) return to_std(loia::format("the segment holds no {} with the new text", mu::engraving::TConv::to_xml(type).ascii()));
    return item->eid().is_valid() ? std::string{} : "the new text has no id";
}

// A system object is copied to every score; each copy takes its own id.
std::string expect_text_in_every_score(Document &document, const SegmentAddress &at, ElementType type, std::string_view text) {
    const std::string problem = expect_text(document, at, type, text);
    if (!problem.empty()) return problem;
    const EngravingItem *item = find_text(segment_of(document, at), type, text, track_of(at));
    for (const mu::engraving::Excerpt *excerpt : master_of(document).excerpts()) {
        const EngravingItem *copy = item->find_linked_in_score(excerpt->excerpt_score());
        if (!copy) return "an excerpt has no copy of the new text";
        if (!copy->eid().is_valid()) return "a copy in an excerpt has no id";
        if (mu::engraving::to_text_base(copy)->plain_text().to_std_string() != text) return "a copy in an excerpt has another text";
    }
    return {};
}

std::string expect_lyrics(Document &document, const SegmentAddress &at, std::string_view text, int verse) {
    Segment &segment = segment_of(document, at);
    EngravingItem *item = segment.element(track_of(at));
    if (!item || !item->is_chord()) return "the address no longer holds a chord";
    for (const Lyrics *lyrics : mu::engraving::to_chord(item)->lyrics()) {
        if (lyrics->plain_text().to_std_string() != text) continue;
        if (!lyrics->eid().is_valid()) return "the new lyrics have no id";
        if (lyrics->track() != track_of(at)) return "the lyrics are on another track";
        return lyrics->verse() == verse ? std::string{} : "the lyrics got another verse";
    }
    return "the chord has no lyrics with the new text";
}

std::string expect_articulation(Document &document, const ElementId &chord_id, std::string_view symbol) {
    const EngravingObject &anchor = element(document, chord_id);
    if (!anchor.is_chord()) return "the anchor is no longer a chord";
    const Chord &chord = *mu::engraving::to_chord(&anchor);
    for (const Articulation *articulation : chord.articulations()) {
        if (mu::engraving::SymNames::name_for_sym_id(articulation->sym_id()).ascii() != symbol) continue;
        if (!articulation->eid().is_valid()) return "the new articulation has no id";
        return articulation->track() == chord.track() ? std::string{} : "the articulation is on another track";
    }
    return to_std(loia::format("the chord has no '{}' articulation", loia::StrView(symbol.data(), symbol.size())));
}

std::string expect_fermata(Document &document, const SegmentAddress &at, std::string_view symbol) {
    Segment &segment = segment_of(document, at);
    for (EngravingItem *item : segment.find_annotations(ElementType::FERMATA, track_of(at), track_of(at))) {
        if (!item->is_fermata()) continue;
        if (mu::engraving::SymNames::name_for_sym_id(mu::engraving::to_fermata(item)->sym_id()).ascii() != symbol) continue;
        return item->eid().is_valid() ? std::string{} : "the new fermata has no id";
    }
    return to_std(loia::format("the segment has no '{}' fermata", loia::StrView(symbol.data(), symbol.size())));
}

// A tempo text: the text it was made with, and the tempo it derived from it.
std::string expect_tempo_text(Document &document, const SegmentAddress &at, std::string_view text, double bpm) {
    Segment &segment = segment_of(document, at);
    for (EngravingItem *item : segment.find_annotations(ElementType::TEMPO_TEXT, track_of(at), track_of(at))) {
        const auto &tempo = *mu::engraving::to_tempo_text(item);
        if (tempo.xml_text().to_std_string() != text) continue;
        if (!item->eid().is_valid()) return "the new tempo text has no id";
        const double derived = tempo.tempo_bpm();
        return loia::abs(derived - bpm) < 0.01 ? std::string{} : to_std(loia::format("the tempo is {}, not {}", derived, bpm));
    }
    return "the segment has no tempo text with the new text";
}

std::string expect_dynamic(Document &document, const SegmentAddress &at, DynamicType type, std::string_view text) {
    Segment &segment = segment_of(document, at);
    for (EngravingItem *item : segment.find_annotations(ElementType::DYNAMIC, track_of(at), track_of(at))) {
        if (!item->is_dynamic() || mu::engraving::to_dynamic(item)->dynamic_type() != type) continue;
        if (mu::engraving::to_dynamic(item)->xml_text().to_std_string() != text) return "the dynamic has another text";
        return item->eid().is_valid() ? std::string{} : "the new dynamic has no id";
    }
    return "the segment has no dynamic of the given type";
}

// --- the cases ------------------------------------------------------------------

// AddText at one staff and voice of a position; the check reads the segment.
OpCase add_text_case(std::string name, std::string fixture, std::size_t measure, std::int32_t staff, std::int32_t voice, Fraction offset,
                     std::string style, std::string text, Expect expect) {
    struct Shared {
        SegmentAddress at;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [shared, measure, staff, voice, offset, style, text](Document &document) {
                shared->at = address_in(master_of(document), measure, staff, voice, offset);
                return Batch{loia::Vec<Op>::of(
                    Op{AddText{shared->at, loia::String(style.data(), style.size()), loia::String(text.data(), text.size())}})};
            },
        .expect = [shared, expect = std::move(expect)](Document &document, const Fingerprint &,
                                                       const Fingerprint &) { return expect(document, shared->at); },
    };
}

// Add on a segment of the master score.
OpCase add_to_segment_case(std::string name, std::string fixture, std::size_t measure, std::int32_t staff, std::int32_t voice,
                           Fraction offset, std::string type, loia::Vec<loia::Pair<loia::String, Value>> props, Expect expect) {
    struct Shared {
        SegmentAddress at;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [shared, measure, staff, voice, offset, type, props = loia::move(props)](Document &document) {
                shared->at = address_in(master_of(document), measure, staff, voice, offset);
                return Batch{loia::Vec<Op>::of(Op{Add{shared->at, loia::String(type.data(), type.size()), props}})};
            },
        .expect = [shared, expect = std::move(expect)](Document &document, const Fingerprint &,
                                                       const Fingerprint &) { return expect(document, shared->at); },
    };
}

// Add on the first chord of the fixture.
OpCase add_to_chord_case(std::string name, std::string fixture, std::string type, loia::Vec<loia::Pair<loia::String, Value>> props,
                         loia::UniqueFn<std::string(Document &, const ElementId &) const> expect) {
    struct Shared {
        ElementId chord;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [shared, type, props = loia::move(props)](Document &document) {
                shared->chord = find_id(document, "Chord");
                return Batch{loia::Vec<Op>::of(Op{Add{shared->chord, loia::String(type.data(), type.size()), props}})};
            },
        .expect = [shared, expect = std::move(expect)](Document &document, const Fingerprint &,
                                                       const Fingerprint &) { return expect(document, shared->chord); },
    };
}

using Prop = loia::Pair<loia::String, Value>;
using Props = loia::Vec<Prop>;

const bool registered = register_cases({
    add_text_case("AddText staff text", "chordline_path.mscx", 0, 0, 0, {0, 1}, "staff", "dolce",
                  [](Document &document, const SegmentAddress &at) { return expect_text(document, at, ElementType::STAFF_TEXT, "dolce"); }),
    add_text_case("AddText lyrics", "lyrics.mscx", 0, 0, 0, {0, 1}, "lyrics_odd", "la",
                  [](Document &document, const SegmentAddress &at) { return expect_lyrics(document, at, "la", 1); }),
    add_text_case("AddText tempo text", "repeat_with_2_voltas.mscx", 0, 0, 0, {0, 1}, "tempo", "<sym>metNoteQuarterUp</sym> = 90",
                  [](Document &document, const SegmentAddress &at) {
                      return expect_tempo_text(document, at, "<sym>metNoteQuarterUp</sym> = 90", 90.0);
                  }),
    add_text_case("AddText system text in linked parts", "linked_parts.mscx", 0, 0, 0, {0, 1}, "system", "solo",
                  [](Document &document, const SegmentAddress &at) {
                      return expect_text_in_every_score(document, at, ElementType::SYSTEM_TEXT, "solo");
                  }),

    add_to_chord_case(
        "Add articulation to a chord", "chordline_path.mscx", "Articulation", Props::of(Prop{"symbol", Enum{"articStaccatoAbove"}}),
        [](Document &document, const ElementId &chord) { return expect_articulation(document, chord, "articStaccatoAbove"); }),
    add_to_segment_case("Add fermata to a segment", "chordline_path.mscx", 0, 0, 0, {0, 1}, "Fermata",
                        Props::of(Prop{"symbol", Enum{"fermataAbove"}}),
                        [](Document &document, const SegmentAddress &at) { return expect_fermata(document, at, "fermataAbove"); }),
    add_to_segment_case(
        "Add dynamic to a segment", "hairpins_and_repeats.mscx", 0, 0, 0, {0, 1}, "Dynamic",
        Props::of(Prop{"DYNAMIC_TYPE", Enum{"ff"}}, Prop{"text", loia::String("<sym>dynamicFF</sym>")}),
        [](Document &document, const SegmentAddress &at) { return expect_dynamic(document, at, DynamicType::FF, "<sym>dynamicFF</sym>"); }),
    add_to_segment_case("Add staff text in linked parts", "linked_parts.mscx", 0, 0, 0, {0, 1}, "StaffText",
                        Props::of(Prop{"text", loia::String("dolce")}),
                        [](Document &document, const SegmentAddress &at) {
                            return expect_text_in_every_score(document, at, ElementType::STAFF_TEXT, "dolce");
                        }),
    add_to_segment_case(
        "Add tempo text to a segment", "repeat_with_2_voltas.mscx", 0, 0, 0, {0, 1}, "Tempo",
        Props::of(Prop{"text", loia::String("Vivace")}),
        [](Document &document, const SegmentAddress &at) { return expect_text(document, at, ElementType::TEMPO_TEXT, "Vivace"); }),
});

}} // namespace engrave::harness
