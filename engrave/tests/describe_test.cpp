// Tests of the describe catalogue, of the value codec and of the pid support table.
//
//   engrave_describe_test --assets=<resources> <score file or directory>...
//
// The score files are the corpus: they supply one live instance per element type,
// so the table can be checked against the engine itself.  A type the corpus does
// not contain is skipped and counted.
//
// The corpus is read with the library's own loader (music::load_native_score), not
// through a Document, because the engine's objects are what the table is about.

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.draw;
import engrave;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.api.internal;
import engrave.test_core;

namespace {

using engrave::Enum;
using engrave::ErrorCode;
using engrave::Opaque;
using engrave::Point;
using engrave::Size;
using engrave::Unit;
using engrave::Value;

template <class Props>
bool props_sorted(const Props &props) {
    for (loia::usize i = 1; i < props.size(); ++i) {
        if (props[i].name < props[i - 1].name) return false;
    }
    return true;
}

using engrave::ValueKind;
using engrave::score::ElementType;
using engrave::score::EngravingObject;
using engrave::score::PType;
using engrave::score::Pid;
using engrave::score::PropertyValue;

auto &g_assets = engrave::test::core_env().assets;
auto &g_corpus_files = engrave::test::core_env().inputs_corpus;
auto &g_engine = engrave::test::core_env().engine;

loia::String read_file(loia::StrView path) {
    const auto text = engrave::fs::read_file_string(path);
    return text ? loia::String(text->data(), text->size()) : loia::String{};
}

const char *backend_name(engrave::Format format) {
    switch (format) {
        case engrave::Format::MSCZ: return "mscz";
        case engrave::Format::MSCX: return "mscx";
        case engrave::Format::MUSIC_XML: return "musicxml";
        case engrave::Format::MXL: return "mxl";
        case engrave::Format::MIDI: return "midi";
        case engrave::Format::GUITAR_PRO: return "gp";
    }
    return "";
}

// One loaded corpus score per file, with the first live instance of each type.
struct Corpus {
    loia::Vec<loia::Box<engrave::score::MasterScore>> scores;
    loia::HashMap<ElementType, const EngravingObject *> instances;
    loia::Vec<loia::String> unreadable;

    void add(const EngravingObject *object) { instances.try_emplace(object->type(), object); }

    // The engine's scanElements visits an item's children, not the item, so the
    // walk adds every level itself: the score's parts and staves, then each
    // measure's segments and their elements.
    void add_score(engrave::score::Score *score) {
        // This corpus check covers display types as well as authored elements.
        score->ensure_layout();
        add(score);
        for (engrave::score::Part *part : score->parts()) {
            add(part);
            for (engrave::score::Staff *staff : part->staves()) add(staff);
        }
        const auto scan = [this](const engrave::score::EngravingItem *item) {
            add(item);
            item->scan_elements([this](const engrave::score::EngravingItem *child) { add(child); });
        };
        for (engrave::score::MeasureBase *base = score->first(); base; base = base->next()) {
            add(base);
            if (!base->is_measure()) continue;
            auto *measure = engrave::score::to_measure(base);
            add(measure);
            for (engrave::score::Segment *segment = measure->first(); segment; segment = segment->next()) {
                add(segment);
                for (engrave::score::track_idx_t track = 0; track < score->nstaves() * engrave::score::voices; ++track)
                    if (engrave::score::EngravingItem *item = segment->element(track)) scan(item);
                for (engrave::score::EngravingItem *item : segment->annotations()) scan(item);
            }
        }
        // The engine's own walk reaches the system-level items (pages, systems,
        // instrument names, brackets) that the measure walk above does not.
        score->scan_elements([this](const engrave::score::EngravingItem *item) { add(item); });
    }

    void load(const loia::String &file) {
        const loia::String bytes = read_file(file);
        const auto format = engrave::sniff_format(bytes);
        if (!format) {
            unreadable.push_back(file);
            return;
        }
        auto loaded = engrave::runtime::load_native_score(engrave::DocAccess::context(engrave::test::core_env().ensure_describe_anchor()),
                                                          bytes, backend_name(*format));
        if (!loaded) {
            unreadable.push_back(file);
            return;
        }
        scores.push_back(loia::move(*loaded));
        engrave::score::MasterScore *master = scores.back().get();
        add_score(master);
        for (engrave::score::Excerpt *excerpt : master->excerpts()) add_score(excerpt->excerpt_score());
    }
};

bool is_enum_without_tokens(PType type) {
    for (const PType declared : {PType::SYMID, PType::ALIGN, PType::ORNAMENT_INTERVAL, PType::ACCIDENTAL_ROLE, PType::HOOK_TYPE})
        if (declared == type) return true;
    return false;
}

loia::Vec<PType> all_types() {
    loia::Vec<PType> types;
    for (int type = 0; type <= int(PType::GROUPS); ++type) types.push_back(PType(type));
    return types;
}

// A value of each kind, and an enum token for each enum type.
Value sample(PType type) {
    switch (engrave::api::kind_of(type)) {
        case ValueKind::BOOL: return true;
        case ValueKind::INT:
            switch (type) {
                // Enums exchanged as their integer accept only their enumerators.
                case PType::ORNAMENT_SHOW_ACCIDENTAL:
                case PType::CLEF_TO_BARLINE_POS:
                case PType::SLUR_STYLE_TYPE:
                case PType::NOTELINE_PLACEMENT_TYPE: return loia::i64(1);
                default: return loia::i64(42);
            }
        case ValueKind::REAL: return 1.5;
        case ValueKind::STRING: return loia::String("text");
        case ValueKind::POINT: return Point{1.5, -2.5};
        case ValueKind::SIZE: return Size{3.5, 4.5};
        case ValueKind::COLOR: return engrave::Color{1, 2, 3, 4};
        case ValueKind::FRACTION: return engrave::Fraction{3, 4};
        case ValueKind::INT_LIST: return loia::Vec<loia::i64>::of(1, 2, 3);
        case ValueKind::ENUM: {
            const auto tokens = engrave::api::enum_tokens(type);
            if (!tokens.empty()) return Enum{loia::String(tokens.front())};
            switch (type) {
                case PType::SYMID: return Enum{"noteheadBlack"};
                case PType::ALIGN: return Enum{"left,top"};
                case PType::ORNAMENT_INTERVAL: return Enum{"second,auto"};
                case PType::ACCIDENTAL_ROLE: return Enum{"0"};
                case PType::HOOK_TYPE: return Enum{"0"};
                default: return Enum{"unspecified"};
            }
        }
        case ValueKind::OPAQUE: return Opaque{"read-only"};
    }
    return {};
}

// A property value each Opaque kind maps from.
PropertyValue opaque_sample(PType type) {
    switch (type) {
        case PType::DRAW_PATH: return PropertyValue(engrave::base::draw::PainterPath());
        case PType::GROUPS: return PropertyValue(engrave::score::GroupNodes());
        case PType::PITCH_VALUES: return PropertyValue(engrave::score::PitchValues());
        case PType::DURATION_TYPE_WITH_DOTS: return PropertyValue(engrave::score::DurationTypeWithDots());
        default: return PropertyValue();
    }
}

ElementType element_type(loia::StrView name) { return engrave::score::TConv::from_xml(name, ElementType::INVALID); }

PType value_type(loia::StrView name) { return engrave::score::property_type(engrave::api::pid_of(name)); }

bool contains(const loia::Vec<loia::String> &list, loia::StrView text) {
    for (const auto &item : list) {
        if (item == text) return true;
    }
    return false;
}

} // namespace

TEST("ValueCodec/RoundTripsEveryType") {
    int opaque = 0;
    for (const PType type : all_types()) {
        if (type == PType::UNDEFINED) {
            CHECK((loia::holds_alternative<loia::Monostate>(engrave::api::to_value(type, PropertyValue()))));
            continue;
        }
        if (engrave::api::kind_of(type) == ValueKind::OPAQUE) {
            CHECK((loia::holds_alternative<Opaque>(engrave::api::to_value(type, opaque_sample(type)))), "{}", int(type));
            ++opaque;
            continue;
        }
        const Value value = sample(type);
        const auto property = engrave::api::from_value(type, value);
        REQUIRE(property, "{}: {}", int(type), property.error().message.c_str());
        CHECK(engrave::api::to_value(type, *property) == value, "{}", int(type));
    }
    CHECK(opaque == 4, "DRAW_PATH, GROUPS, PITCH_VALUES and DURATION_TYPE_WITH_DOTS");
}

TEST("ValueCodec/RoundTripsEveryEnumToken") {
    int tokens = 0;
    for (const PType type : all_types()) {
        if (engrave::api::kind_of(type) != ValueKind::ENUM) continue;
        const auto listed = engrave::api::enum_tokens(type);
        CHECK((!listed.empty() || is_enum_without_tokens(type)), "{} lists no tokens", int(type));
        for (const loia::StrView token : listed) {
            const auto property = engrave::api::from_value(type, Enum{loia::String(token)});
            REQUIRE(property, "{} token '{}': {}", int(type), loia::StrView(token.data(), token.size()), property.error().message.c_str());
            CHECK(engrave::api::to_value(type, *property) == Value(Enum{loia::String(token)}), "{}", int(type));
            ++tokens;
        }
    }
    CHECK(tokens > 400, "the enum token tables");
}

TEST("ValueCodec/RejectsWhatDoesNotFitTheType") {
    const auto unknown = engrave::api::from_value(PType::ALIGN_H, Enum{"no-such-token"});
    REQUIRE(!unknown);
    CHECK(unknown.error().code == ErrorCode::INVALID_ARGUMENT);

    const auto wrong_kind = engrave::api::from_value(PType::BOOL, loia::i64(1));
    REQUIRE(!wrong_kind);
    CHECK(wrong_kind.error().code == ErrorCode::INVALID_ARGUMENT);

    const auto wrong_size = engrave::api::from_value(PType::SIZE, Point{1, 2});
    REQUIRE(!wrong_size);
    CHECK(wrong_size.error().code == ErrorCode::INVALID_ARGUMENT);

    // A caller's integer has to fit what the engine stores; the probe of finding 3 of
    // the edit validation set an int style to 4294967297 and got 1 back.
    for (const loia::i64 too_big : {loia::i64{4294967297LL}, loia::i64{1} << 32, loia::i64{-4294967295LL}}) {
        const auto overflow = engrave::api::from_value(PType::INT, too_big);
        REQUIRE(!overflow, "{}", too_big);
        CHECK(overflow.error().code == ErrorCode::INVALID_ARGUMENT, "{}", too_big);
        const auto fraction = engrave::api::from_value(PType::FRACTION, engrave::Fraction{too_big, 1});
        REQUIRE(!fraction, "{}", too_big);
        CHECK(fraction.error().code == ErrorCode::INVALID_ARGUMENT, "{}", too_big);
    }
    for (const loia::i64 negative : {loia::i64{-1}, loia::i64{-4294967295LL}}) {
        const auto size = engrave::api::from_value(PType::SIZE_T, negative);
        REQUIRE(!size, "{}", negative);
        CHECK(size.error().code == ErrorCode::INVALID_ARGUMENT, "{}", negative);
    }
    const auto list = engrave::api::from_value(PType::INT_VEC, loia::Vec<loia::i64>::of(1, 4294967297LL, 3));
    REQUIRE(!list);
    CHECK(list.error().code == ErrorCode::INVALID_ARGUMENT);
    const auto fraction = engrave::api::from_value(PType::FRACTION, engrave::Fraction{1, 4294967297LL});
    REQUIRE(!fraction);
    CHECK(fraction.error().code == ErrorCode::INVALID_ARGUMENT);

    for (const PType type : {PType::DRAW_PATH, PType::GROUPS, PType::PITCH_VALUES, PType::DURATION_TYPE_WITH_DOTS}) {
        const auto read_only = engrave::api::from_value(type, Opaque{"draw_path"});
        REQUIRE(!read_only);
        CHECK(read_only.error().code == ErrorCode::UNSUPPORTED, "{}", int(type));
    }
}

TEST("ValueCodec/IntCodedEnumsAcceptOnlyTheirEnumerators") {
    struct Range {
        PType type;
        loia::i64 first;
        loia::i64 last;
    };

    // A cast used to store 256 as 0 and 3 as a value no enumerator names.
    for (const Range range : {Range{PType::ORNAMENT_SHOW_ACCIDENTAL, 0, 2}, Range{PType::CLEF_TO_BARLINE_POS, 0, 2},
                              Range{PType::SLUR_STYLE_TYPE, -1, 3}, Range{PType::NOTELINE_PLACEMENT_TYPE, 0, 1}}) {
        for (loia::i64 v = range.first; v <= range.last; ++v) {
            const auto property = engrave::api::from_value(range.type, v);
            REQUIRE(property, "{} {}: {}", int(range.type), v, property.error().message.c_str());
            CHECK(engrave::api::to_value(range.type, *property) == Value(v), "{} {}", int(range.type), v);
        }
        for (const loia::i64 v : {range.first - 1, range.last + 1, loia::i64{256}, loia::i64{-256}, loia::i64{4294967297LL}}) {
            const auto rejected = engrave::api::from_value(range.type, v);
            REQUIRE(!rejected, "{} {}", int(range.type), v);
            CHECK(rejected.error().code == ErrorCode::INVALID_ARGUMENT, "{} {}", int(range.type), v);
        }
    }
}

TEST("Describe/ListsEveryImplementedTypeWithSortedProps") {
    const auto types = g_engine->describe();
    CHECK(types.size() == 105u, "the TConv element types that a class declares");
    loia::HashSet<loia::String> names;
    for (const auto &type : types) {
        CHECK(names.insert(loia::String(type.type.data(), type.type.size())).second, "duplicate type {}", type.type.c_str());
        CHECK(element_type(type.type) != ElementType::INVALID, "{}", type.type.c_str());
        CHECK(props_sorted(type.props), "{}", type.type.c_str());
        // Score's getProperty answers nothing: its properties are structural.
        CHECK((!type.props.empty() || type.type == "Score"), "{}", type.type.c_str());
        for (const auto &prop : type.props) {
            CHECK(engrave::api::pid_of(prop.name) != Pid::END, "{} / {}", type.type.c_str(), prop.name.c_str());
            CHECK(!prop.group.empty(), "{}", prop.name.c_str());
            if (prop.kind == ValueKind::ENUM)
                CHECK((!prop.enum_tokens.empty() || is_enum_without_tokens(value_type(prop.name))), "{} / {}", type.type.c_str(),
                      prop.name.c_str());
        }
    }
    CHECK(names.contains("Note"));
    CHECK(names.contains("Accidental"));
    CHECK(names.contains("StaveSharingLabel"));
    CHECK(!names.contains("Dummy"), "DummyParent is no described class");
}

TEST("Describe/NotesTheKindsAndUnits") {
    const auto note = g_engine->describe("Note");
    REQUIRE(note, "{}", note.error().message.c_str());
    CHECK(note->type == "Note");
    const auto find = [&note](loia::StrView name) -> const engrave::PropInfo * {
        const auto it = loia::find_if(note->props.begin(), note->props.end(),
                                      [&](const engrave::PropInfo &prop) noexcept { return prop.name == name; });
        return it == note->props.end() ? nullptr : &*it;
    };
    const auto *pitch = find("pitch");
    REQUIRE(pitch);
    CHECK(pitch->kind == ValueKind::INT);
    CHECK(!pitch->settable, "pitch goes through the engine's pitch edit");
    CHECK(pitch->group == "none");
    const auto *min_distance = find("minDistance");
    REQUIRE(min_distance);
    CHECK(min_distance->kind == ValueKind::REAL);
    CHECK(min_distance->unit == Unit::SPATIUM);
    CHECK(min_distance->group == "position");
    const auto *color = find("color");
    REQUIRE(color);
    CHECK(color->kind == ValueKind::COLOR);
    CHECK(color->unit == Unit::NONE);
    const auto *autoplace = find("autoplace");
    REQUIRE(autoplace);
    CHECK(autoplace->settable);
}

TEST("Describe/UnknownTypeIsNotFound") {
    const auto missing = g_engine->describe("NoSuchElement");
    REQUIRE(!missing);
    CHECK(missing.error().code == ErrorCode::NOT_FOUND);
    CHECK(!missing.error().message.empty());
}

TEST("Describe/StylesCoverEveryStyleId") {
    const auto styles = g_engine->describe_styles();
    REQUIRE(styles.size() == loia::usize(engrave::score::Sid::STYLES));
    loia::HashSet<loia::String> names;
    int with_value = 0;
    for (loia::usize i = 0; i < styles.size(); ++i) {
        const auto &style = styles[i];
        CHECK(names.insert(loia::String(style.name.data(), style.name.size())).second, "duplicate style {}", style.name.c_str());
        CHECK(!style.name.empty());
        if (loia::holds_alternative<loia::Monostate>(style.default_value)) continue;
        ++with_value;
        CHECK(style.kind == engrave::api::kind_of(engrave::score::StyleDef::style_values[i].value_type()), "{}", style.name.c_str());
        CHECK(style.unit == engrave::api::unit_of(engrave::score::StyleDef::style_values[i].value_type()), "{}", style.name.c_str());
    }
    CHECK(with_value > 200, "styles with a default value");
    CHECK(names.contains("spatium"));
    CHECK(names.contains("pageWidth"));
}

// The writer omits z when it equals the default, so a default that moves with the
// ElementType ordinals silently drops or changes saved stacking values. The defaults
// stay at the ordinals of ea2b00ee48, around and after the deleted SELECTION and LASSO
// slots (116, 117). The 5.00 types take upstream 08d70c1a6a's ordinals, which move
// ROOT_ITEM and DUMMY up past the deleted STAVE_SHARING_CHANGE slot (154).
TEST("Describe/DefaultStackingOrderIsPinned") {
    using engrave::score::default_z;
    CHECK(default_z(ElementType::INVALID) == 0);
    CHECK(default_z(ElementType::HOOK) == 2800);
    CHECK(default_z(ElementType::TAB_DURATION_SYMBOL) == 11900);
    CHECK(default_z(ElementType::BAGPIPE_EMBELLISHMENT) == 13300);
    CHECK(default_z(ElementType::CHORD) == 12700);
    CHECK(default_z(ElementType::JIANPU_OCTAVE_DOT) == 15200);
    CHECK(default_z(ElementType::JIANPU_DURATION_LINE) == 15300);
    CHECK(default_z(ElementType::ROOT_ITEM) == 15500);
    CHECK(default_z(ElementType::DUMMY) == 15600);
}

TEST("Corpus/EveryPropertyOfEveryCorpusTypeReads") {
    REQUIRE(!g_corpus_files.empty(), "pass score files or directories on the command line");
    Corpus corpus;
    for (const auto &file : g_corpus_files) {
        INFO("{}", file);
        corpus.load(file);
        REQUIRE(!loia::test::current_failed());
    }
    REQUIRE(!corpus.instances.empty());

    loia::Vec<loia::String> skipped;
    loia::Vec<loia::String> without_value;
    int checked = 0;
    int with_corpus = 0;
    for (const auto &type : g_engine->describe()) {
        const auto instance = corpus.instances.find(element_type(type.type));
        if (instance == corpus.instances.end()) {
            skipped.push_back(type.type);
            continue;
        }
        ++with_corpus;
        for (const auto &prop : type.props) {
            const Pid pid = engrave::api::pid_of(prop.name);
            REQUIRE(pid != Pid::END, "{} / {}", type.type.c_str(), prop.name.c_str());
            const PropertyValue value = instance->second->get_property(pid);
            if (!value.is_valid()) {
                without_value.push_back(type.type + " / " + prop.name);
                continue;
            }
            const Value mapped = engrave::api::to_value(engrave::score::property_type(pid), value);
            CHECK(!(loia::holds_alternative<loia::Monostate>(mapped)), "{} / {}", type.type.c_str(), prop.name.c_str());
            if (const auto *token = loia::get_if<Enum>(&mapped); token && !prop.enum_tokens.empty()) {
                CHECK(contains(prop.enum_tokens, token->token), "{} / {}: token '{}' is not in the table", type.type.c_str(),
                      prop.name.c_str(), token->token.c_str());
            }
            ++checked;
        }
    }
    loia::println("corpus: {} file(s), {} unreadable, {} type(s) with an instance, {} checked (type, pid) pair(s), "
                  "{} type(s) skipped, {} pair(s) without a value",
                  g_corpus_files.size(), corpus.unreadable.size(), corpus.instances.size(), checked, skipped.size(), without_value.size());
    for (const auto &file : corpus.unreadable) loia::println("  unreadable: {}", file);
    for (const auto &name : skipped) loia::println("  skipped type: {}", name);
    for (const auto &name : without_value) loia::println("  no value: {}", name);
    CHECK(checked > 1000);
    CHECK(with_corpus > 50);
    CHECK(without_value.size() < 10u, "the table should not claim properties that answer nothing");
}
