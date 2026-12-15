// Evidence cases of AddText and Add.

import loia;
import engrave.score.types;
import engrave.score.dom;
import engrave.test_core;

namespace engrave::harness { namespace {

using engrave::score::Articulation;
using engrave::score::Chord;
using engrave::score::DynamicType;
using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::Lyrics;
using engrave::score::Segment;

using Expect = loia::UniqueFn<loia::String(Document &, const SegmentAddress &) const>;

engrave::score::track_idx_t track_of(const SegmentAddress &address) { return engrave::score::staff2track(address.staff, address.voice); }

EngravingItem *find_text(Segment &segment, ElementType type, loia::StrView text, engrave::score::track_idx_t track) {
    for (EngravingItem *item : segment.find_annotations(type, track, track))
        if (item->is_text_base() && engrave::score::to_text_base(item)->plain_text() == text) return item;
    return nullptr;
}

loia::String expect_text(Document &document, const SegmentAddress &at, ElementType type, loia::StrView text) {
    EngravingItem *item = find_text(segment_of(document, at), type, text, track_of(at));
    if (!item) return loia::format("the segment holds no {} with the new text", engrave::score::TConv::to_xml(type));
    return item->eid().is_valid() ? loia::String{} : "the new text has no id";
}

loia::String expect_text_in_every_score(Document &document, const SegmentAddress &at, ElementType type, loia::StrView text) {
    if (const loia::String problem = expect_text(document, at, type, text); !problem.empty()) return problem;
    const EngravingItem *item = find_text(segment_of(document, at), type, text, track_of(at));
    for (const engrave::score::Excerpt *excerpt : master_of(document).excerpts()) {
        const EngravingItem *copy = item->find_linked_in_score(excerpt->excerpt_score());
        if (!copy || !copy->eid().is_valid()) return "an excerpt has no copy of the new text or it has no id";
        if (engrave::score::to_text_base(copy)->plain_text() != text) return "a copy in an excerpt has another text";
    }
    return {};
}

loia::String expect_lyrics(Document &document, const SegmentAddress &at, loia::StrView text, int verse) {
    EngravingItem *item = segment_of(document, at).element(track_of(at));
    if (!item || !item->is_chord()) return "the address no longer holds a chord";
    for (const Lyrics *lyrics : engrave::score::to_chord(item)->lyrics()) {
        if (lyrics->plain_text() != text) continue;
        if (!lyrics->eid().is_valid()) return "the new lyrics have no id";
        if (lyrics->track() != track_of(at)) return "the lyrics are on another track";
        return lyrics->verse() == verse ? loia::String{} : "the lyrics got another verse";
    }
    return "the chord has no lyrics with the new text";
}

loia::String expect_articulation(Document &document, const ElementId &chord_id, loia::StrView symbol) {
    const EngravingObject &anchor = element(document, chord_id);
    if (!anchor.is_chord()) return "the anchor is no longer a chord";
    const Chord &chord = *engrave::score::to_chord(&anchor);
    for (const Articulation *articulation : chord.articulations()) {
        if (engrave::score::SymNames::name_for_sym_id(articulation->sym_id()) != symbol) continue;
        if (!articulation->eid().is_valid()) return "the new articulation has no id";
        return articulation->track() == chord.track() ? loia::String{} : "the articulation is on another track";
    }
    return loia::format("the chord has no '{}' articulation", symbol);
}

loia::String expect_fermata(Document &document, const SegmentAddress &at, loia::StrView symbol) {
    for (EngravingItem *item : segment_of(document, at).find_annotations(ElementType::FERMATA, track_of(at), track_of(at))) {
        if (item->is_fermata() && engrave::score::SymNames::name_for_sym_id(engrave::score::to_fermata(item)->sym_id()) == symbol)
            return item->eid().is_valid() ? loia::String{} : "the new fermata has no id";
    }
    return loia::format("the segment has no '{}' fermata", symbol);
}

loia::String expect_tempo_text(Document &document, const SegmentAddress &at, loia::StrView text, double bpm) {
    for (EngravingItem *item : segment_of(document, at).find_annotations(ElementType::TEMPO_TEXT, track_of(at), track_of(at))) {
        const auto &tempo = *engrave::score::to_tempo_text(item);
        if (tempo.xml_text() != text) continue;
        if (!item->eid().is_valid()) return "the new tempo text has no id";
        const double derived = tempo.tempo_bpm();
        return loia::abs(derived - bpm) < 0.01 ? loia::String{} : loia::format("the tempo is {}, not {}", derived, bpm);
    }
    return "the segment has no tempo text with the new text";
}

loia::String expect_dynamic(Document &document, const SegmentAddress &at, DynamicType type, loia::StrView text) {
    for (EngravingItem *item : segment_of(document, at).find_annotations(ElementType::DYNAMIC, track_of(at), track_of(at))) {
        if (!item->is_dynamic() || engrave::score::to_dynamic(item)->dynamic_type() != type) continue;
        if (engrave::score::to_dynamic(item)->xml_text() != text) return "the dynamic has another text";
        return item->eid().is_valid() ? loia::String{} : "the new dynamic has no id";
    }
    return "the segment has no dynamic of the given type";
}

OpCase add_text_case(loia::String name, loia::String fixture, loia::String style, loia::String text, Expect expect, bool rich = false) {
    auto at = loia::make_arc<SegmentAddress>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [at, style, text, rich](Document &document) {
                *at = address_in(master_of(document), 0, 0, 0, {0, 1});
                return make_batch(AddText{*at, loia::String(style), loia::String(text), loia::nullopt, rich});
            },
        .expect = [at, expect = loia::move(expect)](Document &document, const Fingerprint &,
                                                    const Fingerprint &) { return expect(document, *at); },
    };
}

OpCase add_to_segment_case(loia::String name, loia::String fixture, loia::String type, loia::Vec<loia::Pair<loia::String, Value>> props,
                           Expect expect) {
    auto at = loia::make_arc<SegmentAddress>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [at, type, props = loia::move(props)](Document &document) {
                *at = address_in(master_of(document), 0, 0, 0, {0, 1});
                return make_batch(Add{*at, loia::String(type), props});
            },
        .expect = [at, expect = loia::move(expect)](Document &document, const Fingerprint &,
                                                    const Fingerprint &) { return expect(document, *at); },
    };
}

OpCase add_to_chord_case(loia::String name, loia::String fixture, loia::String type, loia::Vec<loia::Pair<loia::String, Value>> props,
                         loia::UniqueFn<loia::String(Document &, const ElementId &) const> expect) {
    auto chord = loia::make_arc<ElementId>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [chord, type, props = loia::move(props)](Document &document) {
                *chord = find_id(document, "Chord");
                return make_batch(Add{*chord, loia::String(type), props});
            },
        .expect = [chord, expect = loia::move(expect)](Document &document, const Fingerprint &,
                                                       const Fingerprint &) { return expect(document, *chord); },
    };
}

using Prop = loia::Pair<loia::String, Value>;
using Props = loia::Vec<Prop>;

const bool registered = register_cases({
    add_text_case("AddText lyrics", "lyrics.mscx", "lyrics_odd", "la",
                  [](Document &document, const SegmentAddress &at) { return expect_lyrics(document, at, "la", 1); }),
    add_text_case(
        "AddText tempo text", "repeat_with_2_voltas.mscx", "tempo", "<sym>metNoteQuarterUp</sym> = 90",
        [](Document &document, const SegmentAddress &at) {
            return expect_tempo_text(document, at, "<sym>metNoteQuarterUp</sym> = 90", 90.0);
        },
        true),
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
