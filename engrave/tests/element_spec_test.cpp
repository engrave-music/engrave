// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.base;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

namespace {

using engrave::AuthoredTargetRef;
using engrave::ErrorCode;
using engrave::MutationClass;
using engrave::ResetProperty;
using engrave::SetProperty;
using engrave::Value;
using engrave::score::ElementPropertySpec;
using engrave::score::ElementSpec;
using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::Factory;
using engrave::score::MasterScore;
using engrave::score::PType;
using engrave::score::Pid;
using engrave::score::PropertyValue;
using engrave::score::Sid;
using engrave::score::TConv;

constexpr auto k_simple_score = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
<Chord><dots>1</dots><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Rest><durationType>half</durationType></Rest>
</voice></Measure></Staff></Score></museScore>)";

engrave::Result<loia::Box<engrave::Document>> open_xml(loia::StrView xml) {
    return engrave::test::core_env().engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())));
}

MasterScore &master_of(engrave::Document &doc) { return *engrave::DocAccess::impl(doc).master; }

engrave::ElementId engine_id(const EngravingObject &obj) { return engrave::from_engine(obj.eid()); }

// Build a live object for an ElementSpec using Factory (or the score's own live objects).
EngravingObject *make_probe_object(MasterScore &score, ElementType type, loia::Vec<EngravingItem *> &owned_items,
                                   loia::Vec<loia::Box<engrave::score::RootItem>> &owned_roots,
                                   loia::Vec<loia::Box<engrave::score::SharedPart>> &owned_shared) {
    auto *measure = score.first_measure();
    auto *seg = measure ? measure->first(engrave::score::SegmentType::CHORD_REST) : nullptr;
    auto *chord = seg && seg->element(0) && seg->element(0)->is_chord() ? engrave::score::to_chord(seg->element(0)) : nullptr;
    auto *note = chord && !chord->notes().empty() ? chord->notes().front() : nullptr;
    auto *rest = [&]() -> engrave::score::Rest * {
        if (!measure) return nullptr;
        for (auto &s : measure->segments()) {
            if (s.is_chord_rest_type()) {
                if (auto *el = s.element(0); el && el->is_rest()) return engrave::score::to_rest(el);
            }
        }
        return nullptr;
    }();
    auto *sys = (!score.pages().empty() && !score.pages().front()->systems().empty()) ? score.pages().front()->systems().front() : nullptr;

    switch (type) {
        case ElementType::SCORE: return &score;
        case ElementType::PART: return score.parts().empty() ? nullptr : score.parts().front();
        case ElementType::STAFF: return score.staves().empty() ? nullptr : score.staves().front();
        case ElementType::MEASURE: return measure;
        case ElementType::SEGMENT: return seg;
        case ElementType::CHORD: return chord;
        case ElementType::NOTE: return note;
        case ElementType::REST: return rest;
        case ElementType::PAGE: return score.pages().empty() ? nullptr : score.pages().front();
        case ElementType::SYSTEM: return sys;
        case ElementType::ROOT_ITEM: {
            owned_roots.push_back(loia::make_box<engrave::score::RootItem>(&score));
            return owned_roots.back().get();
        }
        case ElementType::BEAM: {
            auto *item = Factory::create_beam(&score);
            item->set_track(0);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::BRACKET_ITEM: {
            auto *item = Factory::create_bracket_item(score.dummy());
            item->set_start_staff_idx(0);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::DEAD_SLAPPED: {
            auto *item = Factory::create_item(ElementType::DEAD_SLAPPED, rest);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::FIGURED_BASS_ITEM: {
            auto *fb = Factory::create_figured_bass(seg);
            fb->set_track(0);
            owned_items.push_back(fb);
            auto *item = Factory::create_figured_bass_item(fb, 0);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::TAPPING_TEXT: {
            auto *tap = Factory::create_tapping(chord);
            tap->set_track(0);
            owned_items.push_back(tap);
            auto *item = Factory::create_tapping_text(tap);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::LYRICSLINE:
        case ElementType::PARTIAL_LYRICSLINE: {
            auto *lyr = Factory::create_lyrics(chord);
            lyr->set_track(0);
            owned_items.push_back(lyr);
            auto *item = Factory::create_item(type, lyr);
            item->set_track(0);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::IMAGE: {
            auto *item = Factory::create_image(score.dummy());
            item->set_size(engrave::score::SizeF(10.0, 10.0));
            item->set_track(0);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::STAFFTYPE_CHANGE: {
            auto *item = Factory::create_staff_type_change(measure);
            item->set_track(0);
            item->set_staff_type(new engrave::score::StaffType(*engrave::score::StaffType::preset(engrave::score::StaffTypes::STANDARD)),
                                 true);
            owned_items.push_back(item);
            return item;
        }
        case ElementType::SHARED_PART: {
            owned_shared.push_back(loia::make_box<engrave::score::SharedPart>(&score));
            return owned_shared.back().get();
        }
        default: {
            EngravingItem *parent = seg;
            if (type == ElementType::ARPEGGIO || type == ElementType::CHORD_BRACKET || type == ElementType::ARTICULATION ||
                type == ElementType::TAPPING || type == ElementType::ORNAMENT || type == ElementType::CHORDLINE ||
                type == ElementType::TREMOLO_SINGLECHORD || type == ElementType::TREMOLO_TWOCHORD || type == ElementType::LYRICS) {
                parent = chord;
            } else if (type == ElementType::NOTEHEAD || type == ElementType::BEND || type == ElementType::GUITAR_BEND ||
                       type == ElementType::FINGERING || type == ElementType::LAISSEZ_VIB || type == ElementType::PARTIAL_TIE ||
                       type == ElementType::ACCIDENTAL) {
                parent = note;
            } else if (type == ElementType::MEASURE_NUMBER || type == ElementType::MMREST_RANGE || type == ElementType::LAYOUT_BREAK ||
                       type == ElementType::JUMP || type == ElementType::SPACER || type == ElementType::TUPLET ||
                       type == ElementType::STAFFTYPE_CHANGE) {
                parent = measure;
            } else if (type == ElementType::SYSTEM_DIVIDER || type == ElementType::INSTRUMENT_NAME) {
                parent = sys;
            }
            EngravingItem *item = Factory::create_item(type, parent ? engrave::score::DummyParentOr<EngravingItem>(parent) : score.dummy());
            if (item) {
                if (item->track() == engrave::base::nidx) item->set_track(0);
                owned_items.push_back(item);
            }
            return item;
        }
    }
}

} // namespace

TEST("ElementSpec/EnumSpecAndTryFromXmlRoundTrip") {
    loia::usize closed_enums = 0;
    loia::usize open_enums = 0;
    loia::usize total_tokens = 0;

    for (int raw = 0; raw <= static_cast<int>(PType::GROUPS); ++raw) {
        const auto pt = static_cast<PType>(raw);
        const auto *spec = engrave::score::enum_spec(pt);
        if (!spec) continue;
        CHECK(spec->type == pt);
        REQUIRE(bool(spec->parse));
        REQUIRE(bool(spec->print));

        // Unknown tokens must always return nullopt.
        CHECK(!spec->parse("__unknown_enum_token_p3b__").has_value(), "PType {}", raw);

        if (spec->open) {
            ++open_enums;
            CHECK(spec->tokens.empty(), "open enum PType {} should have empty token span", raw);
        } else {
            ++closed_enums;
            CHECK(!spec->tokens.empty(), "closed enum PType {} should list tokens", raw);
            for (const loia::StrView token : spec->tokens) {
                const auto parsed = spec->parse(token);
                REQUIRE(parsed.has_value(), "PType {} failed to parse listed token '{}'", raw, token);
                CHECK(spec->print(*parsed) == token, "PType {} round-trip mismatch for '{}'", raw, token);
                ++total_tokens;
            }
        }
    }

    CHECK(closed_enums == 52u);
    CHECK(open_enums == 5u);
    CHECK(total_tokens > 400u);

    // Direct TConv::try_from_xml strictness checks (no silent fallback, no legacy compat aliases).
    CHECK(TConv::try_from_xml<engrave::score::NoteHeadGroup>("diamond") == engrave::score::NoteHeadGroup::HEAD_DIAMOND);
    CHECK(!TConv::try_from_xml<engrave::score::NoteHeadGroup>("not-a-notehead").has_value());
    CHECK(!TConv::try_from_xml<engrave::score::NoteHeadGroup>("0").has_value());
    CHECK(engrave::is_notehead_token("diamond"));
    CHECK(!engrave::is_notehead_token("not-a-notehead"));
    CHECK(!engrave::is_notehead_token("0"));

    CHECK(TConv::try_from_xml<engrave::score::Align>("left,top").has_value());
    CHECK(!TConv::try_from_xml<engrave::score::Align>("left,bogus").has_value());
    CHECK(!TConv::try_from_xml<engrave::score::Align>("left").has_value());

    CHECK(TConv::try_from_xml<engrave::score::OrnamentInterval>("second,auto").has_value());
    CHECK(!TConv::try_from_xml<engrave::score::OrnamentInterval>("second,bogus").has_value());

    CHECK(TConv::try_from_xml<engrave::score::SymId>("noteheadBlack") == engrave::score::SymId::NOTEHEAD_BLACK);
    CHECK(TConv::try_from_xml<engrave::score::SymId>("noSym") == engrave::score::SymId::NO_SYM);
    CHECK(!TConv::try_from_xml<engrave::score::SymId>("notASmuflGlyph").has_value());

    // Key::INVALID is excluded from EnumSpec::parse for PType::KEY.
    const auto key_c = TConv::try_from_xml<engrave::score::Key>("C");
    REQUIRE(key_c.has_value());
    CHECK(*key_c == engrave::score::Key::C);
    CHECK(!engrave::score::enum_spec(PType::KEY)->parse("invalid").has_value());
    CHECK(engrave::score::enum_spec(PType::KEY)->parse("C").has_value());
}

// Intentional pre-existing exceptions on default Factory-built elements where
// get_property returns invalid (e.g. RootItem inline stub, SoundFlag masked base
// Pids, FBox horizontal margins, ElementStyle-only Pids, mode-dependent Pids).
bool is_known_invalid_get(ElementType type, Pid pid) noexcept {
    if (type == ElementType::ROOT_ITEM) return true;
    if (type == ElementType::SOUND_FLAG && (pid == Pid::VISIBLE || pid == Pid::SMALL || pid == Pid::AUTOPLACE)) return true;
    if (type == ElementType::FBOX && (pid == Pid::LEFT_MARGIN || pid == Pid::RIGHT_MARGIN)) return true;
    if (type == ElementType::FRET_DIAGRAM && pid == Pid::FRET_NUM_POS) return true;
    if (type == ElementType::MMREST_RANGE && pid == Pid::HPLACEMENT) return true;
    if ((type == ElementType::TEXTLINE || type == ElementType::NOTELINE) && pid == Pid::PLAY) return true;
    if (type == ElementType::DYNAMIC && pid == Pid::VELO_CHANGE) return true;
    if (type == ElementType::GUITAR_BEND && pid == Pid::BEND_TARGET_TIME_FACTOR) return true;
    return false;
}

// Intentional pre-existing exceptions where a default Factory-built element's
// get_property returns a sentinel or mode-dependent value that set_property
// rejects or normalizes (e.g. FiguredBassItem digit=-1, non-dive GuitarBend,
// default TremoloTwoChord subtype, KeySig concertKey, Symbol scoreFont).
bool is_known_set_exception(ElementType type, Pid pid) noexcept {
    if (type == ElementType::FIGURED_BASS_ITEM && pid == Pid::FBDIGIT) return true;
    if (type == ElementType::GUITAR_BEND && (pid == Pid::GUITAR_DIVE_TAB_POS || pid == Pid::VIBRATO_LINE_TYPE)) return true;
    if (type == ElementType::TREMOLO_TWOCHORD && pid == Pid::TREMOLO_TYPE) return true;
    if (type == ElementType::KEYSIG && (pid == Pid::KEY_CONCERT || pid == Pid::KEY)) return true;
    if (type == ElementType::MMREST_RANGE && pid == Pid::TEXT) return true;
    if ((type == ElementType::NOTEHEAD || type == ElementType::SYMBOL || type == ElementType::SYSTEM_DIVIDER) && pid == Pid::SCORE_FONT)
        return true;
    return false;
}

// ElementStyle-only non-settable properties: get_property_style != NOSTYLE, but
// they have no get_property/set_property handler so MutationClass is DERIVED.
bool is_known_style_exception(ElementType type, Pid pid) noexcept {
    return (type == ElementType::FRET_DIAGRAM && pid == Pid::FRET_NUM_POS) || (type == ElementType::MMREST_RANGE && pid == Pid::HPLACEMENT);
}

TEST("ElementSpec/FactoryPositiveProbeAndStyleAudit") {
    auto doc = open_xml(k_simple_score);
    REQUIRE(doc, "{}", doc.error().message.c_str());
    MasterScore &score = master_of(**doc);
    score.ensure_layout();

    loia::Vec<EngravingItem *> owned_items;
    loia::Vec<loia::Box<engrave::score::RootItem>> owned_roots;
    loia::Vec<loia::Box<engrave::score::SharedPart>> owned_shared;

    loia::usize probed_types = 0;
    loia::usize probed_pairs = 0;
    loia::usize unexpected_invalid_gets = 0;
    loia::usize unexpected_failed_sets = 0;
    loia::usize unexpected_style_mismatches = 0;

    for (const ElementSpec &spec : engrave::score::element_specs()) {
        CHECK(TConv::to_xml(spec.type) == spec.xml_name, "xml_name mismatch for {}", spec.xml_name);
        EngravingObject *obj = make_probe_object(score, spec.type, owned_items, owned_roots, owned_shared);
        REQUIRE(obj != nullptr, "could not construct probe object for {}", spec.xml_name);
        CHECK(obj->type() == spec.type, "probe object type mismatch for {}", spec.xml_name);
        ++probed_types;

        for (const ElementPropertySpec &entry : spec.properties) {
            const auto mc = entry.override_.value_or(engrave::score::property_spec(entry.pid).mutation);
            const PropertyValue val = obj->get_property(entry.pid);
            ++probed_pairs;

            const bool styled = obj->get_property_style(entry.pid) != Sid::NOSTYLE;
            const bool declared_style = mc == engrave::score::MutationClass::STYLE_OVERRIDE;
            if (styled != declared_style && !is_known_style_exception(spec.type, entry.pid)) {
                ++unexpected_style_mismatches;
                CHECK(styled == declared_style, "style mismatch on {} / {} (styled={}, declared={})", spec.xml_name,
                      engrave::score::property_api_name(entry.pid), styled, declared_style);
            }

            if (!val.is_valid()) {
                if (!is_known_invalid_get(spec.type, entry.pid)) {
                    ++unexpected_invalid_gets;
                    CHECK(val.is_valid(), "unexpected invalid get_property on {} / {}", spec.xml_name,
                          engrave::score::property_api_name(entry.pid));
                }
                continue;
            }

            if (engrave::score::is_settable(mc) && !is_known_set_exception(spec.type, entry.pid)) {
                const bool ok = obj->set_property(entry.pid, val);
                if (!ok) {
                    ++unexpected_failed_sets;
                    CHECK(ok, "set_property rejected get_property value on {} / {}", spec.xml_name,
                          engrave::score::property_api_name(entry.pid));
                } else {
                    const PropertyValue after = obj->get_property(entry.pid);
                    if (after != val) {
                        ++unexpected_failed_sets;
                        CHECK(after == val, "non-idempotent set_property on {} / {}", spec.xml_name,
                              engrave::score::property_api_name(entry.pid));
                    }
                }
            }
        }
    }

    for (EngravingItem *item : owned_items) engrave::score::DestroyDispatch::destroy(item);
    owned_items.clear();
    owned_roots.clear();
    owned_shared.clear();

    CHECK(probed_types == 105u);
    CHECK(probed_pairs == 3837u);
    CHECK(unexpected_invalid_gets == 0u);
    CHECK(unexpected_failed_sets == 0u);
    CHECK(unexpected_style_mismatches == 0u);
}

TEST("ElementSpec/AuthoredTargetRefRoundTripLayoutFree") {
    auto doc = open_xml(k_simple_score);
    REQUIRE(doc, "{}", doc.error().message.c_str());
    MasterScore &score = master_of(**doc);

    // Must start with zero layout passes.
    CHECK(score.layout_data_store()->layout_state.whole_count == 0u);
    CHECK(score.layout_data_store()->layout_state.range_count == 0u);

    auto *measure = score.first_measure();
    REQUIRE(measure != nullptr);
    engrave::score::Chord *chord = nullptr;
    for (auto &seg : measure->segments()) {
        if (seg.is_chord_rest_type()) {
            if (auto *el = seg.element(0); el && el->is_chord()) {
                chord = engrave::score::to_chord(el);
                break;
            }
        }
    }
    REQUIRE(chord != nullptr);

    const AuthoredTargetRef stem_ref{
        .owner = engine_id(*chord),
        .role = "stem",
        .ordinal = 0,
        .subordinal = 0,
    };

    const auto visible_only = loia::Vec<loia::String>::of(loia::String("visible"));

    // Initial get returns default/monostate for unset override, with zero layout passes.
    const auto before = (*doc)->get(stem_ref, visible_only);
    REQUIRE(before, "{}", before.error().message.c_str());
    REQUIRE(before->size() == 1u);
    CHECK(before->front().name == "visible");
    CHECK(loia::holds_alternative<loia::Monostate>(before->front().value));
    CHECK(before->front().is_default);
    CHECK(score.layout_data_store()->layout_state.whole_count == 0u);
    CHECK(score.layout_data_store()->layout_state.range_count == 0u);

    // Non-settable structural/derived properties are rejected cleanly.
    const auto bad_structural = (*doc)->edit(engrave::harness::make_batch(SetProperty{stem_ref, "TICK", Value{engrave::Fraction{0, 1}}}));
    REQUIRE(!bad_structural);
    CHECK(bad_structural.error().code == ErrorCode::INVALID_ARGUMENT);

    const auto bad_derived = (*doc)->edit(engrave::harness::make_batch(SetProperty{stem_ref, "generated", Value{true}}));
    REQUIRE(!bad_derived);
    CHECK(bad_derived.error().code == ErrorCode::INVALID_ARGUMENT);

    const auto bad_encoded = (*doc)->edit(engrave::harness::make_batch(SetProperty{stem_ref, "path", Value{engrave::Opaque{"draw_path"}}}));
    REQUIRE(!bad_encoded);
    CHECK(bad_encoded.error().code == ErrorCode::UNSUPPORTED);

    // SetProperty on stem_ref succeeds layout-free and is observable via get().
    const auto set_res = (*doc)->edit(engrave::harness::make_batch(SetProperty{stem_ref, "visible", Value{false}}));
    REQUIRE(set_res, "{}", set_res.error().message.c_str());
    REQUIRE(!set_res->rejection);
    CHECK(score.layout_data_store()->layout_state.whole_count == 0u);
    CHECK(score.layout_data_store()->layout_state.range_count == 0u);

    const auto after_set = (*doc)->get(stem_ref, visible_only);
    REQUIRE(after_set, "{}", after_set.error().message.c_str());
    REQUIRE(after_set->size() == 1u);
    CHECK(after_set->front().value == Value{false});
    CHECK(!after_set->front().is_default);

    const auto all_set = (*doc)->get(stem_ref);
    REQUIRE(all_set, "{}", all_set.error().message.c_str());
    CHECK(loia::any_of(all_set->begin(), all_set->end(),
                       [](const engrave::PropertyRead &r) { return r.name == "visible" && r.value == Value{false}; }));
    CHECK(score.layout_data_store()->layout_state.whole_count == 0u);
    CHECK(score.layout_data_store()->layout_state.range_count == 0u);

    // ResetProperty clears the override layout-free.
    const auto reset_res = (*doc)->edit(engrave::harness::make_batch(ResetProperty{stem_ref, "visible"}));
    REQUIRE(reset_res, "{}", reset_res.error().message.c_str());
    REQUIRE(!reset_res->rejection);
    CHECK(score.layout_data_store()->layout_state.whole_count == 0u);
    CHECK(score.layout_data_store()->layout_state.range_count == 0u);

    const auto after_reset = (*doc)->get(stem_ref, visible_only);
    REQUIRE(after_reset, "{}", after_reset.error().message.c_str());
    REQUIRE(after_reset->size() == 1u);
    CHECK(loia::holds_alternative<loia::Monostate>(after_reset->front().value));
    CHECK(after_reset->front().is_default);
    CHECK(score.layout_data_store()->layout_state.whole_count == 0u);
    CHECK(score.layout_data_store()->layout_state.range_count == 0u);
}

TEST("ElementSpec/DescribePropInfoMutationMatchesSettable") {
    const auto types = engrave::test::core_env().engine->describe();
    REQUIRE(types.size() == 105u);
    loia::usize encoded_count = 0;
    for (const auto &type : types) {
        for (const auto &prop : type.props) {
            const bool expected_settable = prop.mutation == MutationClass::INDEPENDENT || prop.mutation == MutationClass::STYLE_OVERRIDE;
            CHECK(prop.settable == expected_settable, "{} / {}", type.type.c_str(), prop.name.c_str());
            if (prop.mutation == MutationClass::ENCODED) ++encoded_count;
        }
    }
    CHECK(encoded_count == 4u, "GROUP_NODES, bendCurve, path, tremoloBarCurve");
}
