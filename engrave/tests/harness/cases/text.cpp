// Evidence cases of AddText and Add.

#include <string>
#include <string_view>
#include <utility>

#include <loia/arc.h>
#include <loia/math.h>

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
#include "engraving/dom/mscore.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/textbase.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"

namespace engrave::harness { namespace {

using mu::engraving::Articulation;
using mu::engraving::Chord;
using mu::engraving::DynamicType;
using mu::engraving::ElementType;
using mu::engraving::EngravingItem;
using mu::engraving::EngravingObject;
using mu::engraving::Lyrics;
using mu::engraving::Segment;

using Expect = loia::UniqueFn<std::string(Document &, const SegmentAddress &) const>;

mu::engraving::track_idx_t track_of(const SegmentAddress &address) { return mu::engraving::staff2track(address.staff, address.voice); }

EngravingItem *find_text(Segment &segment, ElementType type, std::string_view text, mu::engraving::track_idx_t track) {
    for (EngravingItem *item : segment.find_annotations(type, track, track))
        if (item->is_text_base() && to_std(mu::engraving::to_text_base(item)->plain_text()) == text) return item;
    return nullptr;
}

std::string expect_text(Document &document, const SegmentAddress &at, ElementType type, std::string_view text) {
    EngravingItem *item = find_text(segment_of(document, at), type, text, track_of(at));
    if (!item) return to_std(loia::format("the segment holds no {} with the new text", mu::engraving::TConv::to_xml(type)));
    return item->eid().is_valid() ? std::string{} : "the new text has no id";
}

std::string expect_text_in_every_score(Document &document, const SegmentAddress &at, ElementType type, std::string_view text) {
    if (const std::string problem = expect_text(document, at, type, text); !problem.empty()) return problem;
    const EngravingItem *item = find_text(segment_of(document, at), type, text, track_of(at));
    for (const mu::engraving::Excerpt *excerpt : master_of(document).excerpts()) {
        const EngravingItem *copy = item->find_linked_in_score(excerpt->excerpt_score());
        if (!copy || !copy->eid().is_valid()) return "an excerpt has no copy of the new text or it has no id";
        if (to_std(mu::engraving::to_text_base(copy)->plain_text()) != text) return "a copy in an excerpt has another text";
    }
    return {};
}

std::string expect_lyrics(Document &document, const SegmentAddress &at, std::string_view text, int verse) {
    EngravingItem *item = segment_of(document, at).element(track_of(at));
    if (!item || !item->is_chord()) return "the address no longer holds a chord";
    for (const Lyrics *lyrics : mu::engraving::to_chord(item)->lyrics()) {
        if (to_std(lyrics->plain_text()) != text) continue;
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
        if (mu::engraving::SymNames::name_for_sym_id(articulation->sym_id()) != symbol) continue;
        if (!articulation->eid().is_valid()) return "the new articulation has no id";
        return articulation->track() == chord.track() ? std::string{} : "the articulation is on another track";
    }
    return to_std(loia::format("the chord has no '{}' articulation", loia::StrView(symbol.data(), symbol.size())));
}

std::string expect_fermata(Document &document, const SegmentAddress &at, std::string_view symbol) {
    for (EngravingItem *item : segment_of(document, at).find_annotations(ElementType::FERMATA, track_of(at), track_of(at))) {
        if (item->is_fermata() && mu::engraving::SymNames::name_for_sym_id(mu::engraving::to_fermata(item)->sym_id()) == symbol)
            return item->eid().is_valid() ? std::string{} : "the new fermata has no id";
    }
    return to_std(loia::format("the segment has no '{}' fermata", loia::StrView(symbol.data(), symbol.size())));
}

std::string expect_tempo_text(Document &document, const SegmentAddress &at, std::string_view text, double bpm) {
    for (EngravingItem *item : segment_of(document, at).find_annotations(ElementType::TEMPO_TEXT, track_of(at), track_of(at))) {
        const auto &tempo = *mu::engraving::to_tempo_text(item);
        if (to_std(tempo.xml_text()) != text) continue;
        if (!item->eid().is_valid()) return "the new tempo text has no id";
        const double derived = tempo.tempo_bpm();
        return loia::abs(derived - bpm) < 0.01 ? std::string{} : to_std(loia::format("the tempo is {}, not {}", derived, bpm));
    }
    return "the segment has no tempo text with the new text";
}

std::string expect_dynamic(Document &document, const SegmentAddress &at, DynamicType type, std::string_view text) {
    for (EngravingItem *item : segment_of(document, at).find_annotations(ElementType::DYNAMIC, track_of(at), track_of(at))) {
        if (!item->is_dynamic() || mu::engraving::to_dynamic(item)->dynamic_type() != type) continue;
        if (to_std(mu::engraving::to_dynamic(item)->xml_text()) != text) return "the dynamic has another text";
        return item->eid().is_valid() ? std::string{} : "the new dynamic has no id";
    }
    return "the segment has no dynamic of the given type";
}

OpCase add_text_case(std::string name, std::string fixture, std::string style, std::string text, Expect expect) {
    auto at = loia::make_arc<SegmentAddress>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [at, style, text](Document &document) {
                *at = address_in(master_of(document), 0, 0, 0, {0, 1});
                return make_batch(AddText{*at, loia::String(style.data(), style.size()), loia::String(text.data(), text.size())});
            },
        .expect = [at, expect = std::move(expect)](Document &document, const Fingerprint &,
                                                   const Fingerprint &) { return expect(document, *at); },
    };
}

OpCase add_to_segment_case(std::string name, std::string fixture, std::string type, loia::Vec<loia::Pair<loia::String, Value>> props,
                           Expect expect) {
    auto at = loia::make_arc<SegmentAddress>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [at, type, props = loia::move(props)](Document &document) {
                *at = address_in(master_of(document), 0, 0, 0, {0, 1});
                return make_batch(Add{*at, loia::String(type.data(), type.size()), props});
            },
        .expect = [at, expect = std::move(expect)](Document &document, const Fingerprint &,
                                                   const Fingerprint &) { return expect(document, *at); },
    };
}

OpCase add_to_chord_case(std::string name, std::string fixture, std::string type, loia::Vec<loia::Pair<loia::String, Value>> props,
                         loia::UniqueFn<std::string(Document &, const ElementId &) const> expect) {
    auto chord = loia::make_arc<ElementId>();
    return {
        .name = std::move(name),
        .fixture = std::move(fixture),
        .make =
            [chord, type, props = loia::move(props)](Document &document) {
                *chord = find_id(document, "Chord");
                return make_batch(Add{*chord, loia::String(type.data(), type.size()), props});
            },
        .expect = [chord, expect = std::move(expect)](Document &document, const Fingerprint &,
                                                      const Fingerprint &) { return expect(document, *chord); },
    };
}

using Prop = loia::Pair<loia::String, Value>;
using Props = loia::Vec<Prop>;

const bool registered = register_cases({
    add_text_case("AddText lyrics", "lyrics.mscx", "lyrics_odd", "la",
                  [](Document &document, const SegmentAddress &at) { return expect_lyrics(document, at, "la", 1); }),
    add_text_case("AddText tempo text", "repeat_with_2_voltas.mscx", "tempo", "<sym>metNoteQuarterUp</sym> = 90",
                  [](Document &document, const SegmentAddress &at) {
                      return expect_tempo_text(document, at, "<sym>metNoteQuarterUp</sym> = 90", 90.0);
                  }),
    add_text_case("AddText system text in linked parts", "linked_parts.mscx", "system", "solo",
                  [](Document &document, const SegmentAddress &at) {
                      return expect_text_in_every_score(document, at, ElementType::SYSTEM_TEXT, "solo");
                  }),

    add_to_chord_case(
        "Add articulation to a chord", "chordline_path.mscx", "Articulation", Props::of(Prop{"symbol", Enum{"articStaccatoAbove"}}),
        [](Document &document, const ElementId &chord) { return expect_articulation(document, chord, "articStaccatoAbove"); }),
    add_to_segment_case("Add fermata to a segment", "chordline_path.mscx", "Fermata", Props::of(Prop{"symbol", Enum{"fermataAbove"}}),
                        [](Document &document, const SegmentAddress &at) { return expect_fermata(document, at, "fermataAbove"); }),
    add_to_segment_case(
        "Add dynamic to a segment", "hairpins_and_repeats.mscx", "Dynamic",
        Props::of(Prop{"DYNAMIC_TYPE", Enum{"ff"}}, Prop{"text", loia::String("<sym>dynamicFF</sym>")}),
        [](Document &document, const SegmentAddress &at) { return expect_dynamic(document, at, DynamicType::FF, "<sym>dynamicFF</sym>"); }),
    add_to_segment_case("Add staff text in linked parts", "linked_parts.mscx", "StaffText", Props::of(Prop{"text", loia::String("dolce")}),
                        [](Document &document, const SegmentAddress &at) {
                            return expect_text_in_every_score(document, at, ElementType::STAFF_TEXT, "dolce");
                        }),
});

}} // namespace engrave::harness
