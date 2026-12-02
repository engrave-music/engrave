// Jianpu (numbered notation): pitch spelling, key numbering, the layout output on
// a Jianpu staff, and that rendering it leaves the authored score untouched.
//
// Ported from the tests of MuseScore 82ba7e5736 (durationtype, note, keysig, beam,
// jianpudurationline and jianpuoctavedot) onto tests/data/inputs/jianpu-beam.mscx,
// upstream's beam_data/jianpuBeam.mscx.

#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/tuple.h>
#include <loia/vec.h>

#include "draw/fontmetrics.h"
#include "engrave/src/score/score_semantic.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/jianpudurationline.h"
#include "engraving/dom/jianpuoctavedot.h"
#include "engraving/dom/key.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/notedot.h"
#include "engraving/dom/page.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/utils.h"
#include "engraving/infrastructure/shape.h"
#include "engraving/infrastructure/sourcehandle.h"
#include "engraving/rendering/score/beamtremololayout.h"
#include "engraving/rendering/score/chordlayout.h"
#include "engraving/rendering/score/layoutcontext.h"
#include "engraving/rendering/score/measurelayout.h"
#include "engraving/rendering/score/tlayout.h"
#include "engraving/types/typesconv.h"
#include "handles_test_fixture.h"

using namespace handles_test;
using namespace mu::engraving;

namespace {

loia::String jianpu_fixture() { return engrave::fs::join(g_source_root, "tests/data/inputs/jianpu-beam.mscx"); }

// The fixture with extra markup before its first chord of the first measure.
std::string jianpu_source_with(std::string_view before_first_chord) {
    auto xml = read_text(jianpu_fixture());
    const auto at = xml.find("<Chord>");
    if (at == std::string::npos) throw std::runtime_error("jianpu fixture has no chord");
    xml.insert(at, before_first_chord);
    return xml;
}

std::string to_std(loia::StrView text) { return std::string(text.data(), text.size()); }

// The fixture's header and Jianpu staff around other measures.
std::string jianpu_score(loia::StrView measures) {
    auto xml = read_text(jianpu_fixture());
    const auto first = xml.find("<Measure>");
    const auto end = xml.find("</Staff>", first);
    if (first == std::string::npos || end == std::string::npos) throw std::runtime_error("jianpu fixture has no measures");
    return xml.replace(first, end - first, measures.data(), measures.size());
}

// Starts a measure with a staff type change to the given <StaffType> markup.
std::string staff_type_change(loia::StrView type) { return to_std(loia::format("<StaffTypeChange>{}</StaffTypeChange>", type)); }

constexpr std::string_view jianpu_type = "<StaffType group=\"jianpu\"><name>jianpu</name><lines>0</lines></StaffType>";
constexpr std::string_view pitched_type = "<StaffType group=\"pitched\"><name>stdNormal</name></StaffType>";
constexpr std::string_view four_four = "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";

// Chord and rest tags such as <dots> go before <durationType>, as the writer puts them.
std::string chord(loia::StrView duration, int pitch, int tpc, loia::StrView chord_tags = "", loia::StrView note_tags = "") {
    return to_std(loia::format("<Chord>{}<durationType>{}</durationType><Note>{}<pitch>{}</pitch><tpc>{}</tpc></Note></Chord>", chord_tags,
                               duration, note_tags, pitch, tpc));
}

std::string rest(loia::StrView duration, loia::StrView tags = "") {
    return to_std(loia::format("<Rest>{}<durationType>{}</durationType></Rest>", tags, duration));
}

ChordRest *chord_rest_at(Score &score, Fraction tick, track_idx_t track = 0) {
    Segment *segment = score.tick2segment(tick, true, SegmentType::CHORD_REST);
    EngravingItem *item = segment ? segment->element(track) : nullptr;
    if (!item || !item->is_chord_rest()) throw std::runtime_error(loia::format("no chord rest at {}", tick.ticks()).c_str());
    return to_chord_rest(item);
}

std::vector<ChordRest *> chord_rests(Score &score, track_idx_t track) {
    std::vector<ChordRest *> result;
    for (Segment *s = score.first_segment(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        if (auto *item = s->element(track); item && item->is_chord_rest()) result.push_back(to_chord_rest(item));
    }
    return result;
}

void render(engrave::Document &document) {
    const auto svg = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(svg) << svg.error().message.c_str();
    ASSERT_FALSE(svg->pages.empty());
}

// Natural notes in C: the digit is the scale step counted from C.
std::string c_major_digit(int pitch) {
    static constexpr std::array<char, 12> digits = {'1', 0, '2', 0, '3', '4', 0, '5', 0, '6', 0, '7'};
    return std::string(1, digits[static_cast<size_t>(pitch % 12)]);
}

// Undotted digits in C start at C3 (pitch 48); each further octave is one dot.
int c_major_octave(int pitch) { return pitch >= 48 ? (pitch - 48) / 12 : -((47 - pitch) / 12 + 1); }

} // namespace

TEST(Jianpu, AugmentationAndDiminutionLinesFollowTheDuration) {
    const auto augmentation = [](DurationType type, int dots) {
        TDuration duration(type);
        duration.set_dots(dots);
        return jianpu_augmentation_lines_for_duration(duration);
    };
    // A half is two quarters: one line after the digit; each dot adds half the value.
    EXPECT_EQ(augmentation(DurationType::V_QUARTER, 0), 0);
    EXPECT_EQ(augmentation(DurationType::V_HALF, 0), 1);
    EXPECT_EQ(augmentation(DurationType::V_HALF, 1), 2);
    EXPECT_EQ(augmentation(DurationType::V_HALF, 2), 2);
    EXPECT_EQ(augmentation(DurationType::V_WHOLE, 0), 3);
    EXPECT_EQ(augmentation(DurationType::V_WHOLE, 1), 5);
    EXPECT_EQ(augmentation(DurationType::V_BREVE, 0), 7);
    EXPECT_EQ(augmentation(DurationType::V_LONG, 0), 15);

    const std::pair<DurationType, int> diminution[] = {
        {DurationType::V_LONG, 0},    {DurationType::V_BREVE, 0},  {DurationType::V_WHOLE, 0}, {DurationType::V_HALF, 0},
        {DurationType::V_QUARTER, 0}, {DurationType::V_EIGHTH, 1}, {DurationType::V_16TH, 2},  {DurationType::V_32ND, 3},
        {DurationType::V_64TH, 4},    {DurationType::V_128TH, 5},  {DurationType::V_256TH, 6}, {DurationType::V_512TH, 7},
        {DurationType::V_1024TH, 8},
    };
    for (const auto &[type, lines] : diminution) EXPECT_EQ(jianpu_diminution_lines_for_duration(TDuration(type)), lines) << int(type);

    // A dot of a quarter or more is a line; a smaller one stays a dot. A dotted half is
    // "- -", a double-dotted half "- -" and a dot for the remaining eighth.
    struct ResidualCase {
        DurationType type;
        int dots;
        int left;
    };

    const ResidualCase residual[] = {
        {DurationType::V_EIGHTH, 1, 1}, {DurationType::V_QUARTER, 1, 1}, {DurationType::V_QUARTER, 2, 2}, {DurationType::V_HALF, 1, 0},
        {DurationType::V_HALF, 2, 1},   {DurationType::V_WHOLE, 2, 0},   {DurationType::V_WHOLE, 3, 1},   {DurationType::V_BREVE, 0, 0},
    };
    for (const auto &[type, dots, left] : residual) EXPECT_EQ(jianpu_residual_dots(type, dots), left) << int(type) << "/" << dots;
}

TEST(Jianpu, DigitsAndOctavesFollowTheTonicAndMode) {
    EXPECT_EQ(pitch2_jianpu_octave(36, Tpc::TPC_C, Key::C, KeyMode::MAJOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(48, Tpc::TPC_C, Key::C, KeyMode::MAJOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_C, Key::C, KeyMode::MAJOR), 1);
    EXPECT_EQ(pitch2_jianpu_octave(72, Tpc::TPC_C, Key::C, KeyMode::MAJOR), 2);
    EXPECT_EQ(pitch2_jianpu_octave(43, Tpc::TPC_G, Key::G, KeyMode::MAJOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(48, Tpc::TPC_C, Key::G, KeyMode::MAJOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(55, Tpc::TPC_G, Key::G, KeyMode::MAJOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_C, Key::G, KeyMode::MAJOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(66, Tpc::TPC_F_S, Key::G, KeyMode::MAJOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(67, Tpc::TPC_G, Key::G, KeyMode::MAJOR), 1);
    EXPECT_EQ(pitch2_jianpu_octave(79, Tpc::TPC_G, Key::G, KeyMode::MAJOR), 2);

    // Each mode of the C tonic, from its relative major.
    const std::pair<Key, KeyMode> c_tonics[] = {
        {Key::B_B, KeyMode::DORIAN},  {Key::A_B, KeyMode::PHRYGIAN}, {Key::G, KeyMode::LYDIAN},    {Key::F, KeyMode::MIXOLYDIAN},
        {Key::E_B, KeyMode::AEOLIAN}, {Key::C, KeyMode::IONIAN},     {Key::D_B, KeyMode::LOCRIAN}, {Key::E_B, KeyMode::MINOR},
        {Key::C, KeyMode::MAJOR},     {Key::C, KeyMode::UNKNOWN},    {Key::C, KeyMode::NONE},
    };
    for (const auto &[key, mode] : c_tonics) EXPECT_EQ(jianpu_tonic_tpc(key, mode), Tpc::TPC_C) << int(key) << "/" << int(mode);
    // An unmarked mode is the major key of the signature.
    EXPECT_EQ(jianpu_tonic_tpc(Key::G, KeyMode::UNKNOWN), Tpc::TPC_G);
    EXPECT_EQ(jianpu_tonic_tpc(Key::E_B, KeyMode::UNKNOWN), Tpc::TPC_E_B);

    const auto spelled = [](int tpc, int tonic, KeyMode mode) {
        const auto spelling = tpc2_jianpu(tpc, tonic, mode);
        return spelling.accidental.to_std_string() + spelling.step_name.to_std_string();
    };
    // C Dorian numbers from its second degree: C is 2, E flat is 4, E natural is #4.
    const int c_dorian = jianpu_tonic_tpc(Key::B_B, KeyMode::DORIAN);
    EXPECT_EQ(spelled(Tpc::TPC_C, c_dorian, KeyMode::DORIAN), "2");
    EXPECT_EQ(spelled(Tpc::TPC_E_B, c_dorian, KeyMode::DORIAN), "4");
    EXPECT_EQ(spelled(Tpc::TPC_E, c_dorian, KeyMode::DORIAN), "#4");
    EXPECT_EQ(spelled(Tpc::TPC_F_S, Tpc::TPC_C, KeyMode::MAJOR), "#4");
    EXPECT_EQ(spelled(Tpc::TPC_G_B, Tpc::TPC_C, KeyMode::MAJOR), "b5");
    const int a_minor = jianpu_tonic_tpc(Key::C, KeyMode::MINOR);
    EXPECT_EQ(a_minor, Tpc::TPC_A);
    EXPECT_EQ(spelled(Tpc::TPC_A, a_minor, KeyMode::MINOR), "6");
    EXPECT_EQ(spelled(Tpc::TPC_C, a_minor, KeyMode::MINOR), "1");
    EXPECT_EQ(jianpu_accidental_mark(u"#b"), u"♯♭");

    EXPECT_EQ(pitch2_jianpu_octave(58, Tpc::TPC_B_B, c_dorian, KeyMode::DORIAN), 0);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_C, c_dorian, KeyMode::DORIAN), 0);
    EXPECT_EQ(pitch2_jianpu_octave(57, Tpc::TPC_A, a_minor, KeyMode::MINOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(59, Tpc::TPC_B, a_minor, KeyMode::MINOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_C, a_minor, KeyMode::MINOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(69, Tpc::TPC_A, a_minor, KeyMode::MINOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(72, Tpc::TPC_C, a_minor, KeyMode::MINOR), 1);
}

TEST(Jianpu, KeySignatureNumberingMapsTheTonicAndLabel) {
    KeySigEvent g_major;
    g_major.set_concert_key(Key::G);
    for (int field = 0; field < 3; ++field) {
        KeySigEvent changed = g_major;
        if (field == 0) changed.set_jianpu_numbering(JianpuNumbering::CUSTOM);
        if (field == 1) changed.set_jianpu_tonic_key(Key::D);
        if (field == 2) changed.set_jianpu_tonic_mode(KeyMode::DORIAN);
        EXPECT_FALSE(changed == g_major) << field;
        EXPECT_TRUE(changed != g_major) << field;
    }

    KeySigEvent d_dorian;
    d_dorian.set_concert_key(Key::D);
    d_dorian.set_mode(KeyMode::DORIAN);
    // D major's signature in Dorian is E Dorian.
    EXPECT_EQ(jianpu_key_mapping(d_dorian).mode, KeyMode::DORIAN);
    EXPECT_EQ(jianpu_key_mapping(d_dorian).tonic_tpc, Tpc::TPC_E);
    d_dorian.set_jianpu_numbering(JianpuNumbering::CUSTOM);
    d_dorian.set_jianpu_tonic_key(Key::A_B);
    d_dorian.set_jianpu_tonic_mode(KeyMode::LYDIAN);
    EXPECT_EQ(jianpu_key_mapping(d_dorian).mode, KeyMode::LYDIAN);
    EXPECT_EQ(jianpu_key_mapping(d_dorian).tonic_tpc, Tpc::TPC_A_B);

    const auto label = [](Key key, loia::Optional<KeyMode> mode) {
        KeySigEvent ks;
        ks.set_concert_key(key);
        if (mode) ks.set_mode(*mode);
        return jianpu_key_label(ks).to_std_string();
    };
    EXPECT_EQ(label(Key::C, loia::nullopt), "1=C");
    EXPECT_EQ(label(Key::G, loia::nullopt), "1=G");
    EXPECT_EQ(label(Key::C, KeyMode::NONE), "1=C");
    EXPECT_EQ(label(Key::C, KeyMode::MAJOR), "1=C");
    EXPECT_EQ(label(Key::C, KeyMode::MINOR), "6=A");
    EXPECT_EQ(label(Key::B_B, KeyMode::DORIAN), "2=C");
    EXPECT_EQ(label(Key::E_B, loia::nullopt), "1=E♭");
    KeySigEvent custom;
    custom.set_concert_key(Key::G);
    custom.set_jianpu_numbering(JianpuNumbering::CUSTOM);
    custom.set_jianpu_tonic_key(Key::C);
    custom.set_jianpu_tonic_mode(KeyMode::MAJOR);
    EXPECT_EQ(jianpu_key_label(custom).to_std_string(), "1=C");

    EXPECT_EQ(TConv::to_xml(JianpuNumbering::CUSTOM), "custom");
    EXPECT_EQ(TConv::to_xml(JianpuNumbering::FOLLOW_SCORE_KEY), "followScoreKey");
    EXPECT_EQ(TConv::to_xml(Key::E_B), "Eb");
    EXPECT_EQ(TConv::to_xml(Key::F_S), "F#");
    for (int key = int(Key::MIN); key <= int(Key::MAX); ++key) EXPECT_EQ(TConv::from_xml(TConv::to_xml(Key(key)), Key::INVALID), Key(key));
    EXPECT_EQ(TConv::from_xml("unrecognized", JianpuNumbering::FOLLOW_SCORE_KEY), JianpuNumbering::FOLLOW_SCORE_KEY);
    EXPECT_EQ(TConv::from_xml("unrecognized", Key::C), Key::C);
    EXPECT_EQ(TConv::from_xml("jianpu", StaffGroup::STANDARD), StaffGroup::JIANPU);
    EXPECT_EQ(TConv::from_xml("jianpu", StaffTypes::STANDARD), StaffTypes::JIANPU);
    EXPECT_EQ(TConv::from_xml("jianpu_number", TextStyleType::DEFAULT), TextStyleType::JIANPU_NUMBER);
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::JIANPU)->type(), StaffTypes::JIANPU);
    // The Jianpu group leaves the older defaults alone.
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::TAB)->xml_name(), u"tab6StrSimple");
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::PERCUSSION)->xml_name(), u"perc5Line");
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::STANDARD)->xml_name(), u"stdNormal");

    // A linked staff keeps its own numbering, as it may be a staff of another type.
    for (Pid pid : {Pid::JIANPU_NUMBERING, Pid::JIANPU_TONIC_KEY, Pid::JIANPU_TONIC_MODE}) EXPECT_FALSE(property_link_same_score(pid));
    EXPECT_EQ(property_type(Pid::JIANPU_NUMBERING), PType::JIANPU_NUMBERING);
    EXPECT_EQ(property_type(Pid::JIANPU_TONIC_KEY), PType::KEY);
    EXPECT_EQ(property_type(Pid::JIANPU_TONIC_MODE), PType::KEY_MODE);
}

TEST(Jianpu, KeySignatureNumberingRoundTripsAndFollowsEdits) {
    auto document = open_text(jianpu_source_with("<KeySig><eid>Z_Z</eid><concertKey>2</concertKey><mode>major</mode>"
                                                 "<jianpuNumbering>custom</jianpuNumbering><jianpuTonicKey>Eb</jianpuTonicKey>"
                                                 "<jianpuTonicMode>phrygian</jianpuTonicMode></KeySig>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *segment = master.first_measure()->find_segment(SegmentType::KEY_SIG, Fraction(0, 1));
    ASSERT_NE(segment, nullptr);
    auto *keysig = to_key_sig(segment->element(0));
    ASSERT_NE(keysig, nullptr);
    ASSERT_FALSE(keysig->generated());
    EXPECT_EQ(keysig->get_property(Pid::JIANPU_NUMBERING).type(), PType::JIANPU_NUMBERING);
    EXPECT_EQ(keysig->get_property(Pid::JIANPU_NUMBERING).value<JianpuNumbering>(), JianpuNumbering::CUSTOM);
    EXPECT_EQ(keysig->get_property(Pid::JIANPU_TONIC_KEY).type(), PType::KEY);
    EXPECT_EQ(keysig->get_property(Pid::JIANPU_TONIC_KEY).value<Key>(), Key::E_B);
    EXPECT_EQ(keysig->get_property(Pid::JIANPU_TONIC_MODE).value<KeyMode>(), KeyMode::PHRYGIAN);
    EXPECT_EQ(keysig->property_default(Pid::JIANPU_NUMBERING).value<JianpuNumbering>(), JianpuNumbering::FOLLOW_SCORE_KEY);
    EXPECT_EQ(keysig->property_default(Pid::JIANPU_TONIC_KEY).value<Key>(), Key::C);
    EXPECT_EQ(keysig->property_default(Pid::JIANPU_TONIC_MODE).value<KeyMode>(), KeyMode::MAJOR);
    EXPECT_EQ(master.staff(0)->key_sig_event(Fraction(0, 1)), keysig->key_sig_event());

    const auto written = export_mscx(**document);
    for (const auto tag :
         {"<jianpuNumbering>custom</jianpuNumbering>", "<jianpuTonicKey>Eb</jianpuTonicKey>", "<jianpuTonicMode>phrygian</jianpuTonicMode>",
          "<StaffType group=\"jianpu\">", "<jianpuTextStyle>jianpu_number</jianpuTextStyle>"})
        EXPECT_NE(written.find(tag), std::string::npos) << tag;
    auto reopened = reopen(**document);
    ASSERT_TRUE(reopened);
    EXPECT_EQ(master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1)), keysig->key_sig_event());

    // Eb Phrygian numbers its tonic 3.
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "3=E♭");
    EXPECT_TRUE(keysig->ldata()->key_symbols.empty());

    const auto id = engine_id(*keysig);
    auto edited = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "jianpuTonicKey", engrave::Enum{"D"}},
                                                         engrave::SetProperty{id, "jianpuTonicMode", engrave::Enum{"major"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "1=D");
    EXPECT_EQ(master.staff(0)->key_sig_event(Fraction(0, 1)).jianpu_tonic_key(), Key::D);
    edited = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "jianpuNumbering", engrave::Enum{"followScoreKey"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    render(**document);
    // Follow the signature: two sharps, D major.
    EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "1=D");
    EXPECT_EQ(export_mscx(**document).find("<jianpuNumbering>"), std::string::npos);

    const auto rejected = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "jianpuTonicKey", engrave::Enum{"invalid"}})});
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, ErrorCode::INVALID_ARGUMENT);
}

TEST(Jianpu, LayoutDrawsDigitsDotsLinesAndRestsInsteadOfNoteheads) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    ASSERT_TRUE(master.staff(0)->is_jianpu_staff(Fraction(0, 1)));
    render(**document);

    const StaffType *type = master.staff(0)->staff_type(Fraction(0, 1));
    EXPECT_EQ(type->group(), StaffGroup::JIANPU);
    EXPECT_EQ(type->jianpu_font().family(), muse::draw::Font::FontFamily(u"FreeSans"));
    EXPECT_GT(type->jianpu_box_h(), 0.0);

    int chords = 0, rests = 0, lined = 0, dotted = 0, beamed = 0;
    for (track_idx_t track = 0; track < 2; ++track) {
        for (ChordRest *cr : chord_rests(master, track)) {
            if (cr->is_rest()) {
                ++rests;
                const auto *rest = to_rest(cr);
                EXPECT_EQ(rest->ldata()->sym, SymId::NO_SYM);
                EXPECT_TRUE(rest->dot_list().empty());
                EXPECT_DOUBLE_EQ(rest->ldata()->bbox().height(), type->jianpu_box_h() * rest->mag_s());
                // The fixture's half rest is "0 -": one augmentation line after the zero.
                const size_t lines = rest->duration_type().type() == DurationType::V_HALF ? 1 : 0;
                ASSERT_EQ(rest->jianpu_duration_lines().size(), lines);
                const double zero_width = muse::draw::FontMetrics(type->jianpu_font()).width(muse::String(u"0"));
                EXPECT_DOUBLE_EQ(rest->ldata()->jianpu_digit_box.width(), zero_width);
                for (const JianpuDurationLine *line : rest->jianpu_duration_lines()) {
                    ++lined;
                    EXPECT_DOUBLE_EQ(line->ldata()->len, zero_width);
                    EXPECT_DOUBLE_EQ(line->ldata()->pos().x(), zero_width * 1.2);
                    EXPECT_EQ(line->chord_rest(), rest);
                    // The line takes space like the rest: its staff y is the rest's own.
                    EXPECT_DOUBLE_EQ(line->pos().y(), rest->pos().y());
                    EXPECT_GE(rest->shape().right(), line->pos().x() + line->ldata()->bbox().right());
                }
                continue;
            }
            ++chords;
            Chord *chord = to_chord(cr);
            EXPECT_EQ(chord->stem(), nullptr);
            EXPECT_EQ(chord->hook(), nullptr);
            EXPECT_TRUE(chord->ledger_lines().empty());
            const int lines = chord->duration_type().type() == DurationType::V_HALF ? 1 : 0;
            ASSERT_EQ(chord->jianpu_duration_lines().size(), size_t(lines));
            for (const JianpuDurationLine *line : chord->jianpu_duration_lines()) {
                ++lined;
                const Note *up = chord->up_note();
                // One head width long and 1.2 head widths after the digit.
                EXPECT_DOUBLE_EQ(line->ldata()->len, up->head_width());
                EXPECT_DOUBLE_EQ(line->ldata()->pos().x(), up->pos().x() + up->bbox_x_shift() + up->head_width() * 1.2);
                EXPECT_DOUBLE_EQ(line->ldata()->line_width, master.style().style_absolute(Sid::JIANPU_DURATION_LINE_THICKNESS));
                EXPECT_EQ(line->chord_rest(), chord);
                EXPECT_EQ(line->track(), chord->track());
                const Shape shape = chord->shape();
                EXPECT_GE(shape.right(), line->pos().x() + line->ldata()->bbox().right());
            }
            if (chord->beam()) {
                ++beamed;
                EXPECT_DOUBLE_EQ(chord->beam()->slope(), 0.0);
            }
            for (const Note *note : chord->notes()) {
                // The fixture's notes are naturals in C major.
                EXPECT_EQ(note->jianpu_digit().to_std_string(), c_major_digit(note->pitch())) << note->pitch();
                EXPECT_TRUE(note->jianpu_accidental().is_empty());
                EXPECT_TRUE(!note->accidental() || note->accidental()->ldata()->is_skip_draw());
                const int octave = c_major_octave(note->pitch());
                ASSERT_EQ(note->jianpu_octave_dots().size(), size_t(loia::abs(octave))) << note->pitch();
                for (const JianpuOctaveDot *dot : note->jianpu_octave_dots()) {
                    ++dotted;
                    EXPECT_EQ(dot->ldata()->above, octave > 0);
                    EXPECT_EQ(dot->note(), note);
                    EXPECT_EQ(dot->track(), note->track());
                    EXPECT_DOUBLE_EQ(dot->ldata()->radius, master.style().style_absolute(Sid::JIANPU_OCTAVE_DOT_RADIUS) * note->mag());
                    EXPECT_GT(dot->ldata()->len, 0.0);
                }
            }
        }
    }
    EXPECT_EQ(chords, 37);
    EXPECT_EQ(rests, 6);
    EXPECT_EQ(lined, 1);
    EXPECT_GT(dotted, 0);
    EXPECT_GT(beamed, 0);

    // The generated header key signature shows the tonic of the C major default.
    auto *keysig_segment = master.first_measure()->find_rendered_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    ASSERT_NE(keysig_segment, nullptr);
    const auto *keysig = to_key_sig(keysig_segment->effective_element(0));
    ASSERT_NE(keysig, nullptr);
    EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "1=C");
}

TEST(Jianpu, ChordDigitsStackHighestOnTopInOneColumn) {
    auto document = open_text(jianpu_source_with("<Chord><eid>Y_Y</eid><durationType>quarter</durationType>"
                                                 "<Note><eid>X_X</eid><pitch>60</pitch><tpc>14</tpc></Note>"
                                                 "<Note><eid>W_W</eid><pitch>64</pitch><tpc>18</tpc></Note>"
                                                 "<Note><eid>V_V</eid><pitch>67</pitch><tpc>15</tpc></Note></Chord>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    auto *chord = to_chord(chord_rests(master, 0).front());
    ASSERT_EQ(chord->notes().size(), 3u);
    const double x = chord->notes().front()->x();
    double above = loia::max_value<double>();
    for (const Note *note : chord->notes()) {
        EXPECT_DOUBLE_EQ(note->x(), x);
        // notes() runs from low to high pitch; each digit sits above the previous one.
        EXPECT_LT(note->y(), above);
        above = note->y();
    }
    EXPECT_EQ(chord->up_note()->jianpu_digit().to_std_string(), "5");
}

TEST(Jianpu, SingleGraceNoteGetsItsOwnDiminutionBeam) {
    auto document = open_text(jianpu_source_with("<Chord><eid>U_U</eid><acciaccatura/><durationType>eighth</durationType>"
                                                 "<Note><eid>T_T</eid><pitch>62</pitch><tpc>16</tpc></Note></Chord>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    auto *main = to_chord(chord_rests(master, 0).front());
    ASSERT_EQ(main->grace_notes().size(), 1u);
    Chord *grace = main->grace_notes().front();
    Beam *beam = grace->beam();
    ASSERT_NE(beam, nullptr);
    EXPECT_TRUE(beam->is_grace());
    ASSERT_EQ(beam->rendered_elements().size(), 1u);
    EXPECT_EQ(beam->rendered_elements().front(), grace);
    ASSERT_EQ(beam->beam_segments().size(), 1u);
    EXPECT_NEAR(beam->beam_segments().front()->line.x2() - beam->beam_segments().front()->line.x1(), grace->ldata()->bbox().width(), 0.001);
}

TEST(Jianpu, BeamsAreHorizontalWithoutRewritingTheAuthoredBeam) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    int beams = 0;
    for (ChordRest *cr : chord_rests(master, 0)) {
        Beam *beam = cr->beam();
        if (!beam || beam->rendered_elements().front() != cr) continue;
        ++beams;
        EXPECT_TRUE(rendering::score::BeamTremoloLayout::no_slope(beam));
        EXPECT_FALSE(beam->get_property(Pid::BEAM_NO_SLOPE).to_bool()) << "the style default stays the authored value";
        EXPECT_DOUBLE_EQ(beam->slope(), 0.0);
        EXPECT_DOUBLE_EQ(beam->beam_width(), master.style().style_absolute(Sid::JIANPU_DIMINUTION_BEAM_THICKNESS) * beam->mag() *
                                                 (beam->is_grace() ? master.style().style_d(Sid::GRACE_NOTE_MAG) : 1.0));
        for (const BeamSegment *segment : beam->beam_segments()) EXPECT_DOUBLE_EQ(segment->line.y1(), segment->line.y2());
    }
    EXPECT_GT(beams, 0);
}

TEST(Jianpu, SecondVoiceStacksBelowTheFirst) {
    auto xml = read_text(jianpu_fixture());
    const auto end = xml.find("</Measure>");
    ASSERT_NE(end, std::string::npos);
    xml.insert(end, "<voice><Chord><eid>S_S</eid><durationType>whole</durationType>"
                    "<Note><eid>R_R</eid><pitch>48</pitch><tpc>14</tpc></Note></Chord></voice>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    int shared = 0;
    for (Segment *s = master.first_segment(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        auto *upper = s->element(0);
        auto *lower = s->element(1);
        if (!upper || !lower) continue;
        ++shared;
        const auto baseline = [](EngravingItem *item) {
            return item->is_chord() ? to_chord(item)->up_note()->ldata()->pos().y() : item->ldata()->pos().y();
        };
        EXPECT_GT(baseline(lower) - baseline(upper), master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE))
            << s->tick().ticks();
    }
    EXPECT_GT(shared, 0);
}

TEST(Jianpu, RenderingLeavesTheSourceHandlesAndQueriesUntouched) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    expect_no_layout(master);
    const auto cold_native = native_captures(**document);
    const auto cold_source = source_native(master);
    const auto cold_semantic = music::dump_json(music::semantic_dump(&master));
    const auto cold_objects = engrave::document_objects(master);
    const auto cold_handles = master.eid_register()->size();
    const auto cold_outline = (*document)->outline();
    ASSERT_TRUE(cold_outline);
    ASSERT_EQ(cold_outline->parts.size(), 1u);
    ASSERT_EQ(cold_outline->parts.front().staves.size(), 1u);
    EXPECT_EQ(cold_outline->parts.front().staves.front().group, "jianpu");

    for (int cycle = 0; cycle < 2; ++cycle) {
        SCOPED_TRACE(cycle);
        render(**document);
        size_t dots = 0, lines = 0;
        for (EngravingObject *object : cold_objects) {
            EXPECT_FALSE(object->is_jianpu_octave_dot() || object->is_jianpu_duration_line());
        }
        master.scan_elements([&](EngravingItem *item) {
            if (!item->is_jianpu_octave_dot() && !item->is_jianpu_duration_line()) return;
            item->is_jianpu_octave_dot() ? ++dots : ++lines;
            EXPECT_FALSE(source_object(*item));
            EXPECT_TRUE(item->generated());
            // Layout output: drawn, but not a child of its authored owner.
            const auto &siblings = item->ownership_parent()->children();
            EXPECT_EQ(std::find(siblings.begin(), siblings.end(), item), siblings.end());
        });
        EXPECT_GT(dots, 0u);
        EXPECT_EQ(lines, 1u);
        EXPECT_EQ(engrave::document_objects(master), cold_objects);
        EXPECT_EQ(master.eid_register()->size(), cold_handles);
        EXPECT_EQ(source_native(master), cold_source);
        EXPECT_EQ(music::dump_json(music::semantic_dump(&master)), cold_semantic);
        EXPECT_EQ(native_captures(**document), cold_native);

        master.layout_data_store()->clear();
        for (ChordRest *cr : chord_rests(master, 0)) {
            EXPECT_TRUE(cr->jianpu_duration_lines().empty());
            if (cr->is_chord())
                for (Note *note : to_chord(cr)->notes()) {
                    EXPECT_TRUE(note->jianpu_octave_dots().empty());
                    EXPECT_TRUE(note->jianpu_digit().is_empty());
                }
        }
        EXPECT_EQ(source_native(master), cold_source);
    }
}

TEST(Jianpu, SvgDrawsTheFreeSansDigitsAndRests) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    // The default Jianpu face is a bundled font, not the tablature fallback (FreeSerif).
    const auto &fonts = engrave::DocumentAccess::context(**document).fonts_database();
    EXPECT_EQ(fonts.actual_font(muse::draw::FontDataKey(u"FreeSans"), muse::draw::Font::Type::TABLATURE).family(),
              muse::draw::Font::FontFamily(u"FreeSans"));
    const auto *type = master_of(**document).staff(0)->staff_type(Fraction(0, 1));
    muse::draw::Font serif(type->jianpu_font());
    serif.set_family(u"FreeSerif", muse::draw::Font::Type::TABLATURE);
    EXPECT_NE(muse::draw::FontMetrics(serif).tight_bounding_rect(u"01234567").height(), type->jianpu_box_h());

    const auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(svg) << svg.error().message.c_str();
    ASSERT_EQ(svg->pages.size(), 1u);
    EXPECT_GT(text_of(svg->pages.front()).size(), 1000u);

    const auto png = (*document)->render({.format = engrave::RenderFormat::PNG, .dpi = 72});
    ASSERT_TRUE(png) << png.error().message.c_str();
    ASSERT_EQ(png->pages.size(), 1u);
    EXPECT_GT(png->pages.front().size(), 1000u);
}

TEST(Jianpu, RestsKeepTheDotsTheirLinesDoNotShow) {
    auto document =
        open_text(jianpu_score(loia::format("<Measure><voice>{}{}{}{}{}{}</voice></Measure><Measure><voice>{}{}</voice></Measure>",
                                            four_four, rest("quarter", "<dots>1</dots>"), rest("eighth", "<dots>1</dots>"), rest("16th"),
                                            rest("quarter"), rest("eighth"), rest("half", "<dots>2</dots>"), rest("eighth"))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);

    struct Expected {
        Fraction tick;
        size_t lines;
        size_t dots;
    };

    // "0." for the dotted quarter and the dotted eighth; "0 - - ." for the 3.5
    // quarters of the double-dotted half.
    for (const auto &[tick, lines, dots] : {Expected{{0, 1}, 0, 1}, Expected{{3, 8}, 0, 1}, Expected{{1, 1}, 2, 1}}) {
        SCOPED_TRACE(tick.ticks());
        const auto *r = to_rest(chord_rest_at(master, tick));
        ASSERT_EQ(r->jianpu_duration_lines().size(), lines);
        ASSERT_EQ(r->dot_list().size(), dots);
        double marks_right = r->ldata()->jianpu_digit_box.right();
        for (const JianpuDurationLine *line : r->jianpu_duration_lines())
            marks_right = std::max(marks_right, line->pos().x() + line->ldata()->bbox().right());
        for (const NoteDot *dot : r->dot_list()) {
            EXPECT_TRUE(dot->visible());
            EXPECT_GT(dot->pos().x(), marks_right);
            EXPECT_DOUBLE_EQ(dot->pos().y(), 0.0) << "on the centre line of the digit";
            EXPECT_GT(r->shape().bbox().right(), dot->pos().x());
        }
    }
}

// A double-dotted half shows its first dot as a line: the dot left is the second
// authored dot and takes that dot's overrides.
TEST(Jianpu, ResidualDotsTakeTheOverridesOfTheirAuthoredDot) {
    constexpr std::string_view dots = "<NoteDot><visible>0</visible><color r=\"255\" g=\"0\" b=\"0\" a=\"255\"/></NoteDot>"
                                      "<NoteDot><color r=\"0\" g=\"0\" b=\"255\" a=\"255\"/></NoteDot>";
    const auto note = loia::format("<Chord><dots>2</dots><durationType>half</durationType>"
                                   "<Note><pitch>67</pitch><tpc>15</tpc>{}</Note></Chord>",
                                   dots);
    const auto double_dotted_rest = loia::format("<Rest><dots>2</dots><durationType>half</durationType>{}</Rest>", dots);
    auto document = open_text(jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure><Measure><voice>{}{}</voice></Measure>",
                                                        four_four, note, rest("eighth"), double_dotted_rest, rest("eighth"))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    const auto *chord = to_chord(chord_rest_at(master, {0, 1}));
    const auto *r = to_rest(chord_rest_at(master, {1, 1}));
    for (const auto *residual : {&chord->up_note()->dots(), &r->dot_list()}) {
        ASSERT_EQ(residual->size(), 1u);
        const NoteDot *dot = residual->front();
        EXPECT_EQ(dot->authored_child.ordinal, 1u);
        EXPECT_TRUE(dot->visible());
        EXPECT_EQ(dot->color(), Color(0, 0, 255));
    }
}

TEST(Jianpu, RestDotsFollowTheDrawnZeroOnAScaledStaff) {
    auto xml = jianpu_score(loia::format("<Measure><voice>{}{}{}{}</voice></Measure>", four_four, rest("quarter", "<dots>1</dots>"),
                                         rest("eighth"), rest("half")));
    constexpr std::string_view lines = "<lines>0</lines>";
    xml.insert(xml.find(lines) + lines.size(), "<mag>1.5</mag>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    const auto *r = to_rest(chord_rest_at(master, {0, 1}));
    ASSERT_DOUBLE_EQ(r->mag(), 1.5);
    // TDraw draws the zero in the staff's Jianpu font at mag_s.
    muse::draw::Font font(master.staff(0)->staff_type_for_element(r)->jianpu_font());
    font.set_point_size_f(font.point_size_f() * r->mag_s());
    const double zero_width = muse::draw::FontMetrics(font).width(muse::String(u"0"));
    EXPECT_DOUBLE_EQ(r->ldata()->jianpu_digit_box.width(), zero_width);
    ASSERT_EQ(r->dot_list().size(), 1u);
    EXPECT_DOUBLE_EQ(r->dot_list().front()->pos().x(), zero_width + master.style().style_absolute(Sid::DOT_NOTE_DISTANCE) * r->mag());
}

TEST(Jianpu, RestsInABeamGroupKeepTheirOwnUnderlines) {
    constexpr std::string_view begin = "<BeamMode>begin</BeamMode>";
    constexpr std::string_view mid = "<BeamMode>mid</BeamMode>";
    // A sixteenth rest first, then one between a sixteenth and an eighth.
    auto document = open_text(jianpu_score(loia::format(
        "<Measure><voice>{}{}{}{}{}{}</voice></Measure><Measure><voice>{}{}{}{}{}</voice></Measure>", four_four, rest("16th", begin),
        chord("eighth", 62, 16, mid), chord("16th", 64, 18, mid), chord("quarter", 65, 13), chord("half", 67, 15),
        chord("16th", 62, 16, begin), rest("16th", mid), chord("eighth", 64, 18, mid), chord("quarter", 65, 13), chord("half", 67, 15))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);

    using Segments = std::vector<loia::Tuple<int, int, int>>;
    const auto segments = [&](Fraction tick) {
        Segments result;
        const Beam *beam = chord_rest_at(master, tick)->beam();
        if (!beam) {
            ADD_FAILURE() << "no beam at " << tick.ticks();
            return result;
        }
        for (const BeamSegment *segment : beam->beam_segments())
            result.emplace_back(segment->level, segment->start_tick.ticks(), segment->end_tick.ticks());
        std::ranges::sort(result);
        return result;
    };
    // Ticks of 480 per quarter. Each underline level spans every chord or rest at
    // least that short, and one alone gets a full-width underline.
    EXPECT_EQ(segments({0, 1}), (Segments{{0, 0, 360}, {1, 0, 0}, {1, 360, 360}}));
    EXPECT_EQ(segments({1, 1}), (Segments{{0, 1920, 2160}, {1, 1920, 2040}}));
}

TEST(Jianpu, ARestBetweenEighthsUnderlinesItsOwnDigit) {
    constexpr std::string_view begin = "<BeamMode>begin</BeamMode>";
    constexpr std::string_view mid = "<BeamMode>mid</BeamMode>";
    // "1 0 2." with one line under all three and a second under the sixteenth rest alone.
    auto document = open_text(jianpu_score(loia::format(
        "<Measure><voice>{}{}{}{}{}{}</voice></Measure>", four_four, chord("eighth", 60, 14, begin), rest("16th", mid),
        chord("eighth", 62, 16, loia::format("{}<dots>1</dots>", mid)), chord("eighth", 64, 18, begin), chord("half", 65, 13))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    auto *r = to_rest(chord_rest_at(master, {1, 8}));
    const Beam *beam = r->beam();
    ASSERT_NE(beam, nullptr);
    ASSERT_EQ(beam->rendered_elements().size(), 3u);
    std::vector<const BeamSegment *> second_level;
    for (const BeamSegment *segment : beam->beam_segments())
        if (segment->level == 1) second_level.push_back(segment);
    ASSERT_EQ(second_level.size(), 1u);
    const double beam_x = beam->page_pos().x();
    const double rest_x = r->page_pos().x();
    EXPECT_NEAR(beam_x + second_level.front()->line.x1(), rest_x + r->ldata()->jianpu_digit_box.left(), 0.001);
    EXPECT_NEAR(beam_x + second_level.front()->line.x2(), rest_x + r->ldata()->jianpu_digit_box.right(), 0.001);
}

TEST(Jianpu, VoiceBandsFollowTheStaffTypeOfEachMeasure) {
    const auto voices = loia::format("<voice>{}</voice><voice>{}</voice>", chord("whole", 67, 15), chord("whole", 60, 14));
    const auto voices_after_time =
        loia::format("<voice>{}{}</voice><voice>{}</voice>", four_four, chord("whole", 67, 15), chord("whole", 60, 14));
    const auto source = [&](bool jianpu_first, bool jianpu_second) {
        const auto change = jianpu_first == jianpu_second ? std::string() : staff_type_change(jianpu_second ? jianpu_type : pitched_type);
        auto xml = jianpu_score(loia::format("<Measure>{}</Measure><Measure>{}{}</Measure>", voices_after_time, change, voices));
        if (!jianpu_first) {
            const auto start = xml.find("<StaffType group=\"jianpu\">");
            const auto end = xml.find("</StaffType>", start) + std::string_view("</StaffType>").size();
            xml.replace(start, end - start, pitched_type);
        }
        return xml;
    };
    const auto baseline = [](ChordRest *cr) { return to_chord(cr)->up_note()->ldata()->pos().y(); };

    auto pitched = open_text(source(false, false));
    ASSERT_TRUE(pitched);
    render(**pitched);
    for (const bool jianpu_first : {false, true}) {
        SCOPED_TRACE(jianpu_first ? "Jianpu to pitched" : "pitched to Jianpu");
        auto mixed = open_text(source(jianpu_first, !jianpu_first));
        ASSERT_TRUE(mixed);
        auto &master = master_of(**mixed);
        render(**mixed);
        ASSERT_EQ(master.first_measure()->system(), master.first_measure()->next_measure()->system());
        const Fraction jianpu_tick = jianpu_first ? Fraction(0, 1) : Fraction(1, 1);
        const Fraction pitched_tick = jianpu_first ? Fraction(1, 1) : Fraction(0, 1);
        ASSERT_TRUE(master.staff(0)->is_jianpu_staff(jianpu_tick));
        ASSERT_FALSE(master.staff(0)->is_jianpu_staff(pitched_tick));

        EXPECT_GT(baseline(chord_rest_at(master, jianpu_tick, 1)) - baseline(chord_rest_at(master, jianpu_tick, 0)),
                  master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE));
        // The pitched measure keeps its notes on their staff lines, as on a pitched staff.
        for (const track_idx_t track : {track_idx_t(0), track_idx_t(1)})
            EXPECT_DOUBLE_EQ(baseline(chord_rest_at(master, pitched_tick, track)),
                             baseline(chord_rest_at(master_of(**pitched), pitched_tick, track)))
                << track;
    }
}

TEST(Jianpu, GeneratedMarksFollowTheVisibilityOfTheirOwners) {
    // Pitch 72 in C is "1" with two dots above, and a half has one line.
    auto document = open_text(jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure><Measure><voice>{}{}</voice></Measure>",
                                                        four_four, chord("half", 72, 14, "", "<visible>0</visible>"),
                                                        rest("half", "<visible>0</visible>"), chord("half", 72, 14), rest("half"))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    const auto marks_of = [](ChordRest *cr) {
        std::vector<const EngravingItem *> marks(cr->jianpu_duration_lines().begin(), cr->jianpu_duration_lines().end());
        if (cr->is_chord())
            for (const Note *note : to_chord(cr)->notes())
                marks.insert(marks.end(), note->jianpu_octave_dots().begin(), note->jianpu_octave_dots().end());
        return marks;
    };
    render(**document);
    ChordRest *hidden_chord = chord_rest_at(master, {0, 1});
    ChordRest *hidden_rest = chord_rest_at(master, {1, 2});
    ChordRest *shown_chord = chord_rest_at(master, {1, 1});
    ChordRest *gap = chord_rest_at(master, {3, 2});
    for (ChordRest *cr : {hidden_chord, shown_chord}) ASSERT_EQ(marks_of(cr).size(), 3u);
    for (ChordRest *cr : {hidden_rest, gap}) ASSERT_EQ(marks_of(cr).size(), 1u);
    for (ChordRest *cr : {hidden_chord, hidden_rest})
        for (const EngravingItem *mark : marks_of(cr)) EXPECT_FALSE(mark->visible()) << mark->type_name();
    for (ChordRest *cr : {shown_chord, gap})
        for (const EngravingItem *mark : marks_of(cr)) EXPECT_TRUE(mark->visible()) << mark->type_name();

    // A gap rest is not drawn; the marks of its layout as a rest go with it.
    to_rest(gap)->set_gap(true);
    master.invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    render(**document);
    EXPECT_TRUE(marks_of(gap).empty());
    master.scan_elements([&](EngravingItem *item) {
        if (item->is_jianpu_duration_line()) EXPECT_NE(to_jianpu_duration_line(item)->chord_rest(), gap);
    });
}

// Note::hidden marks the overlapped copy of a note: it stays visible, but TDraw skips
// its digit, so its marks must not show alone.
TEST(Jianpu, HiddenOverlappedNotesDrawNoMarks) {
    // Pitch 72 in C is "1" with two dots above, and a half has one line.
    auto document = open_text(
        jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, chord("half", 72, 14), chord("half", 72, 14))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *hidden = to_chord(chord_rest_at(master, {0, 1}));
    auto *shown = to_chord(chord_rest_at(master, {1, 2}));
    hidden->up_note()->set_hidden(true);
    render(**document);
    ASSERT_TRUE(hidden->up_note()->visible());
    for (const Chord *chord : {hidden, shown}) {
        SCOPED_TRACE(chord == hidden ? "hidden" : "shown");
        ASSERT_EQ(chord->up_note()->jianpu_octave_dots().size(), 2u);
        ASSERT_EQ(chord->jianpu_duration_lines().size(), 1u);
        for (const JianpuOctaveDot *dot : chord->up_note()->jianpu_octave_dots()) EXPECT_EQ(dot->visible(), chord == shown);
        EXPECT_EQ(chord->jianpu_duration_lines().front()->visible(), chord == shown);
    }
}

namespace {
// A chord of C4 and G4, its G4 invisible or not; layout tests may mark it overlapped.
std::string c_and_g(loia::StrView duration, int dots, loia::StrView top_tags) {
    const auto dotted = dots ? loia::format("<dots>{}</dots>", dots) : loia::String();
    return to_std(loia::format("<Chord>{}<durationType>{}</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>"
                               "<Note>{}<pitch>67</pitch><tpc>15</tpc></Note></Chord>",
                               dotted, duration, top_tags));
}
} // namespace

// A hidden top digit leaves its slot empty, so the augmentation lines and the dots they
// leave go beside the highest digit still drawn, as for a chord of that digit alone.
TEST(Jianpu, DurationMarksFollowTheTopDrawnDigit) {
    struct Duration {
        std::string_view type;
        int dots;
        size_t lines;
        size_t residual_dots;
        std::string fill;
    };

    // "1 -", "1." and "1 - - ." for a half, a dotted quarter and a double-dotted half.
    const Duration durations[] = {
        {"half", 0, 1, 0, rest("half")}, {"quarter", 1, 0, 1, rest("eighth") + rest("half")}, {"half", 2, 2, 1, rest("eighth")}};
    for (const auto &duration : durations) {
        SCOPED_TRACE(loia::format("{} with {} dots", duration.type, duration.dots).c_str());
        const auto alone =
            to_std(loia::format("<Chord>{}<durationType>{}</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>",
                                duration.dots ? loia::format("<dots>{}</dots>", duration.dots) : loia::String(), duration.type));
        // One measure each: the C4 alone, then the G4 invisible, then the G4 overlapped.
        std::string measures;
        for (const auto &chord :
             {alone, c_and_g(duration.type, duration.dots, "<visible>0</visible>"), c_and_g(duration.type, duration.dots, "")})
            measures += to_std(loia::format("<Measure><voice>{}{}{}</voice></Measure>", measures.empty() ? four_four : std::string_view(),
                                            chord, duration.fill));
        auto document = open_text(jianpu_score(measures));
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        const auto *reference = to_chord(chord_rest_at(master, {0, 1}));
        auto *invisible_top = to_chord(chord_rest_at(master, {1, 1}));
        auto *overlapped_top = to_chord(chord_rest_at(master, {2, 1}));
        overlapped_top->up_note()->set_hidden(true);
        render(**document);

        const Note *drawn = reference->up_note();
        ASSERT_EQ(reference->jianpu_duration_lines().size(), duration.lines);
        ASSERT_EQ(drawn->dots().size(), duration.residual_dots);
        for (const Chord *chord : {invisible_top, overlapped_top}) {
            SCOPED_TRACE(chord == invisible_top ? "invisible top" : "overlapped top");
            ASSERT_EQ(chord->notes().size(), 2u);
            const Note *low = chord->notes().front();
            const Note *top = chord->notes().back();
            ASSERT_EQ(top->epitch(), 67);
            ASSERT_NE(low->y(), top->y());
            ASSERT_EQ(chord->jianpu_duration_lines().size(), duration.lines);
            for (size_t i = 0; i < duration.lines; ++i) {
                const JianpuDurationLine *line = chord->jianpu_duration_lines()[i];
                EXPECT_TRUE(line->visible());
                EXPECT_DOUBLE_EQ(line->pos().y(), low->pos().y());
                EXPECT_DOUBLE_EQ(line->pos().x(), reference->jianpu_duration_lines()[i]->pos().x());
            }
            EXPECT_TRUE(top->dots().empty());
            ASSERT_EQ(low->dots().size(), duration.residual_dots);
            for (size_t i = 0; i < duration.residual_dots; ++i) {
                const NoteDot *dot = low->dots()[i];
                EXPECT_TRUE(dot->visible());
                // The dot left is the last authored one.
                EXPECT_EQ(dot->authored_child.ordinal, size_t(duration.dots) - 1);
                EXPECT_DOUBLE_EQ(dot->pos().x(), drawn->dots()[i]->pos().x());
                EXPECT_DOUBLE_EQ(dot->pos().y(), drawn->dots()[i]->pos().y());
            }
        }
    }
}

// "1 - - ." writes the dot a double-dotted half leaves after its last line, as a rest
// does; the chord shape holds it there for spacing and skylines.
TEST(Jianpu, ResidualDotsFollowTheLastDurationLine) {
    const auto alone = "<Chord><dots>2</dots><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
    auto document = open_text(jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure><Measure><voice>{}{}</voice></Measure>",
                                                        four_four, alone, rest("eighth"), c_and_g("half", 2, ""), rest("eighth"))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    for (const Fraction tick : {Fraction(0, 1), Fraction(1, 1)}) {
        SCOPED_TRACE(tick.ticks());
        const auto *chord = to_chord(chord_rest_at(master, tick));
        ASSERT_EQ(chord->jianpu_duration_lines().size(), 2u);
        const Note *top = chord->notes().back();
        ASSERT_EQ(top->dots().size(), 1u);
        const NoteDot *dot = top->dots().front();
        ASSERT_TRUE(dot->visible());
        const JianpuDurationLine *last = chord->jianpu_duration_lines().back();
        // Both in chord coordinates: the dot is the note's child, the line the chord's.
        const RectF dot_rect = dot->ldata()->bbox().translated(dot->pos() + top->pos());
        const RectF line_rect = last->ldata()->bbox().translated(last->pos());
        EXPECT_GT(dot_rect.left(), line_rect.right());
        const auto held = std::ranges::count_if(
            chord->shape().elements(), [&](const ShapeElement &element) { return element.item() == dot && RectF(element) == dot_rect; });
        EXPECT_EQ(held, 1);
    }
}

// A chord with no digit drawn shows none of its marks, the dot its lines leave included.
TEST(Jianpu, AnUndrawnDottedChordShowsNoResidualDot) {
    auto document = open_text(
        jianpu_score(loia::format("<Measure><voice>{}{}{}{}</voice></Measure><Measure><voice>{}{}</voice></Measure>", four_four,
                                  c_and_g("quarter", 1, ""), rest("eighth"), rest("half"), c_and_g("half", 2, ""), rest("eighth"))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::vector<Chord *> chords;
    for (const Fraction tick : {Fraction(0, 1), Fraction(1, 1)}) {
        auto *chord = to_chord(chord_rest_at(master, tick));
        for (Note *note : chord->notes()) note->set_hidden(true);
        chords.push_back(chord);
    }
    render(**document);
    for (const Chord *chord : chords) {
        SCOPED_TRACE(chord->tick().ticks());
        for (const Note *note : chord->notes()) {
            ASSERT_TRUE(note->visible());
            for (const NoteDot *dot : note->dots()) EXPECT_FALSE(dot->visible());
        }
        for (const JianpuDurationLine *line : chord->jianpu_duration_lines()) EXPECT_FALSE(line->visible());
    }
    EXPECT_EQ(chords.back()->jianpu_duration_lines().size(), 2u);
}

// Spacing and skylines read the chord shape, so it has to hold the lines where they end up.
TEST(Jianpu, ChordShapeHoldsTheFinalDurationLines) {
    auto document = open_text(jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, c_and_g("half", 0, ""),
                                                        c_and_g("half", 0, "<visible>0</visible>"))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    for (const Fraction tick : {Fraction(0, 1), Fraction(1, 2)}) {
        SCOPED_TRACE(tick.ticks());
        const auto *chord = to_chord(chord_rest_at(master, tick));
        ASSERT_EQ(chord->jianpu_duration_lines().size(), 1u);
        const JianpuDurationLine *line = chord->jianpu_duration_lines().front();
        const RectF drawn = line->ldata()->bbox().translated(line->pos());
        const auto held = [&](const Shape &shape, PointF origin) {
            return std::ranges::count_if(shape.elements(), [&](const ShapeElement &element) {
                return element.item() == line && RectF(element).translated(origin) == drawn.translated(chord->pos());
            });
        };
        EXPECT_EQ(held(chord->shape(), chord->pos()), 1);
        EXPECT_EQ(held(chord->segment()->staff_shape(0), PointF()), 1);
    }
}

// A <StaffType group="jianpu"> without <name>jianpu</name> keeps the standard preset
// name, but its group makes it a Jianpu staff, as the writer and queries treat it.
TEST(Jianpu, TheJianpuGroupAloneMakesAJianpuStaff) {
    auto xml =
        jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, chord("half", 62, 16), chord("half", 62, 16)));
    const auto start = xml.find("<StaffType group=\"jianpu\">");
    ASSERT_NE(start, std::string::npos);
    const auto end = xml.find("</StaffType>", start) + std::string_view("</StaffType>").size();
    xml.replace(start, end - start, "<StaffType group=\"jianpu\"><lines>0</lines></StaffType>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    const StaffType *type = master.staff(0)->staff_type(Fraction(0, 1));
    ASSERT_EQ(type->group(), StaffGroup::JIANPU);
    ASSERT_EQ(type->type(), StaffTypes::STANDARD);
    EXPECT_TRUE(master.staff(0)->is_jianpu_staff(Fraction(0, 1)));
    render(**document);
    for (ChordRest *cr : chord_rests(master, 0)) {
        const auto *chord = to_chord(cr);
        EXPECT_EQ(chord->stem(), nullptr);
        EXPECT_EQ(chord->up_note()->jianpu_digit().to_std_string(), "2");
        EXPECT_EQ(chord->jianpu_duration_lines().size(), 1u);
    }
    EXPECT_NE(export_mscx(**document).find("<StaffType group=\"jianpu\">"), std::string::npos);
}

// Styles are in spatium units and the digit font and box in default-spatium units, so
// all the geometry scales with the spatium. A small digit keeps the dot distance.
TEST(Jianpu, GeometryScalesWithTheSpatiumAndTheNoteSize) {
    struct Geometry {
        double box;
        double dot_gap;
        double small_box;
        double small_dot_gap;
        double below_dot_gap;
        double stack;
        double beam_gap;
        double label_height;
        double label_width;
    };

    // Pitch 60 in C is "1" with a dot above, 64 "3" with a dot above, 36 "1" with a dot below.
    const auto pair = "<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>"
                      "<Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>";
    const auto measure = loia::format("<Measure><voice>{}{}{}{}{}</voice></Measure>", four_four, pair,
                                      chord("eighth", 60, 14, "", "<small>1</small>"), chord("quarter", 36, 14), chord("half", 67, 15));
    const auto geometry = [&](std::string_view spatium) -> loia::Optional<Geometry> {
        auto xml = jianpu_score(measure);
        const auto at = xml.find("<spatium>");
        if (at == std::string::npos) return loia::nullopt;
        xml.replace(at, xml.find("</spatium>", at) - at, to_std(loia::format("<spatium>{}", spatium)));
        auto document = open_text(xml);
        if (!document) return loia::nullopt;
        auto &master = master_of(**document);
        render(**document);
        const auto *beamed = to_chord(chord_rest_at(master, {0, 1}));
        const Note *top = beamed->up_note();
        const Note *low = beamed->notes().front();
        const Note *small = to_chord(chord_rest_at(master, {1, 8}))->up_note();
        const Note *below = to_chord(chord_rest_at(master, {1, 4}))->up_note();
        const Beam *beam = beamed->beam();
        if (top->jianpu_octave_dots().size() != 1 || small->jianpu_octave_dots().size() != 1 || below->jianpu_octave_dots().size() != 1 ||
            !small->is_small() || !beam || beam->beam_segments().empty())
            return loia::nullopt;
        const auto *keysig_segment = master.first_measure()->find_rendered_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
        const auto *keysig = keysig_segment ? to_key_sig(keysig_segment->effective_element(0)) : nullptr;
        if (!keysig) return loia::nullopt;
        const auto dot_y = [](const Note *note) { return note->jianpu_octave_dots().front()->pos().y(); };
        return Geometry{
            .box = top->ldata()->jianpu_digit_box.height(),
            .dot_gap = top->ldata()->jianpu_digit_box.top() - dot_y(top),
            .small_box = small->ldata()->jianpu_digit_box.height(),
            .small_dot_gap = small->ldata()->jianpu_digit_box.top() - dot_y(small),
            .below_dot_gap = dot_y(below) - below->ldata()->jianpu_digit_box.bottom(),
            .stack = low->pos().y() - top->pos().y(),
            .beam_gap = beam->page_pos().y() + beam->beam_segments().front()->line.y1() -
                        (top->page_pos().y() + top->ldata()->jianpu_digit_box.bottom()),
            .label_height = keysig->ldata()->bbox().height(),
            .label_width = keysig->ldata()->bbox().width(),
        };
    };
    const auto base = geometry("1.75");
    const auto large = geometry("2.5");
    ASSERT_TRUE(base);
    ASSERT_TRUE(large);
    const double scale = 2.5 / 1.75;
    const auto expect_scaled = [&](double Geometry::*field, std::string_view name) {
        // Font metrics round to their raster, the other values scale exactly.
        EXPECT_NEAR((*large).*field / ((*base).*field), scale, 0.01 * scale) << name;
    };
    expect_scaled(&Geometry::box, "digit box");
    expect_scaled(&Geometry::dot_gap, "dot gap");
    expect_scaled(&Geometry::below_dot_gap, "dot gap below");
    expect_scaled(&Geometry::stack, "chord stack");
    expect_scaled(&Geometry::beam_gap, "beam gap");
    expect_scaled(&Geometry::label_height, "key label height");
    expect_scaled(&Geometry::label_width, "key label width");
    for (const auto &g : {*base, *large}) {
        EXPECT_GT(g.dot_gap, 0.0);
        EXPECT_NEAR(g.small_box / g.box, 0.7, 1e-9) << "the small note magnification";
        EXPECT_NEAR(g.small_dot_gap, g.dot_gap, 1e-9);
        EXPECT_NEAR(g.below_dot_gap, g.dot_gap, 1e-9);
    }
}

// The voice band of a lower voice clears its grace digits too, which stack above its digits.
TEST(Jianpu, VoiceBandsClearGraceDigits) {
    // Pitches 48 and 50 in C are "1" and "2" without dots.
    const auto lower = "<Chord><acciaccatura/><durationType>eighth</durationType><Note><pitch>50</pitch><tpc>16</tpc></Note></Chord>" +
                       chord("whole", 48, 14);
    auto document = open_text(
        jianpu_score(loia::format("<Measure><voice>{}{}</voice><voice>{}</voice></Measure>", four_four, chord("whole", 48, 14), lower)));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    const Note *upper = to_chord(chord_rest_at(master, {0, 1}, 0))->up_note();
    const auto *main = to_chord(chord_rest_at(master, {0, 1}, 1));
    ASSERT_EQ(main->grace_notes().size(), 1u);
    const Note *grace = main->grace_notes().front()->up_note();
    ASSERT_TRUE(upper->jianpu_octave_dots().empty());
    ASSERT_TRUE(grace->jianpu_octave_dots().empty());
    ASSERT_LT(grace->page_pos().y(), main->up_note()->page_pos().y());
    const double upper_bottom = upper->page_pos().y() + upper->ldata()->bbox().bottom();
    const double grace_top = grace->page_pos().y() + grace->ldata()->bbox().top();
    EXPECT_GE(grace_top - upper_bottom, master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE) - 1e-9);
}

namespace {
// Two voices in each of the measures, with a slur over the two halves of the second voice.
std::string slurred_lower_voice_score(int measure_count) {
    std::string upper;
    for (int i = 0; i < 4; ++i) upper += chord("quarter", 60, 14);
    std::string measures;
    std::string slurs;
    for (int i = 0; i < measure_count; ++i) {
        const auto lower =
            loia::format("<Chord><eid>S{}_S{}</eid><durationType>half</durationType><Note><pitch>48</pitch><tpc>14</tpc></Note></Chord>"
                         "<Chord><eid>E{}_E{}</eid><durationType>half</durationType><Note><pitch>50</pitch><tpc>16</tpc></Note></Chord>",
                         i, i, i, i);
        measures += to_std(
            loia::format("<Measure><voice>{}{}</voice><voice>{}</voice></Measure>", i ? std::string_view() : four_four, upper, lower));
        slurs += to_std(loia::format("<Slur><startElement>S{}_S{}</startElement><endElement>E{}_E{}</endElement><eid>R{}_R{}</eid>"
                                     "<track>1</track></Slur>",
                                     i, i, i, i, i, i));
    }
    auto xml = jianpu_score(measures);
    xml.insert(xml.find("</Score>"), to_std(loia::format("<SpannerMap>{}</SpannerMap>", slurs)));
    return xml;
}

const SpannerSegment *first_slur_segment(const Chord *start) {
    for (const Spanner *spanner : start->starting_spanners())
        if (spanner->is_slur() && !spanner->spanner_segments().empty()) return spanner->spanner_segments().front();
    return nullptr;
}
} // namespace

// Relaying out the last system of a page tries the next page's first measure on it and
// evicts it again. That measure returns to its voice bands, while the slurs its system
// laid out for those bands stay where they are.
TEST(Jianpu, EvictedMeasureKeepsTheSlursOfItsSystem) {
    auto document = open_text(slurred_lower_voice_score(160));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    ASSERT_GE(master.pages().size(), 2u);
    const System *first_on_page = master.pages()[1]->systems().front();
    Measure *evicted = first_on_page->first_measure();
    Measure *last_on_previous_page = evicted->prev_measure();
    ASSERT_NE(last_on_previous_page->system()->page(), first_on_page->page());

    const auto *band_chord = to_chord(chord_rest_at(master, evicted->tick(), 1));
    const auto *before = first_slur_segment(band_chord);
    ASSERT_NE(before, nullptr);
    ASSERT_EQ(before->system(), first_on_page);
    const PointF pos_before = before->pos();
    const double band_before = band_chord->up_note()->pos().y();
    ASSERT_GT(band_before, 0.0) << "the lower voice sits in a lower band";

    master.invalidate_layout(last_on_previous_page->tick(), last_on_previous_page->end_tick());
    render(**document);
    ASSERT_EQ(evicted->system(), first_on_page);
    EXPECT_DOUBLE_EQ(band_chord->up_note()->pos().y(), band_before);
    const auto *after = first_slur_segment(band_chord);
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->system(), first_on_page);
    EXPECT_DOUBLE_EQ(after->pos().y(), pos_before.y());
    EXPECT_DOUBLE_EQ(after->pos().x(), pos_before.x());
}

// A relaid measure starts off its voice bands again, while its system keeps the slur
// segments laid out for them, as when SystemLayout::collect_system evicts it back. Its
// slurs then move only as far as its band does: not at all for the same content, and
// with the band when its upper voice gains a dot below, which pushes the lower band down.
TEST(Jianpu, RelaidMeasureSlursFollowTheirBand) {
    using namespace mu::engraving::rendering::score;
    auto document = open_text(slurred_lower_voice_score(2));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    Measure *relaid = master.first_measure()->next_measure();
    System *system = relaid->system();
    ASSERT_EQ(system, master.first_measure()->system());
    const auto *band_chord = to_chord(chord_rest_at(master, relaid->tick(), 1));
    const auto *slur = first_slur_segment(band_chord);
    ASSERT_NE(slur, nullptr);
    ASSERT_EQ(slur->system(), system);
    const PointF slur_before = slur->pos();
    const double band_before = band_chord->up_note()->pos().y();
    ASSERT_GT(band_before, 0.0) << "the lower voice sits in a lower band";
    Note *upper = to_chord(chord_rest_at(master, relaid->tick(), 0))->up_note();

    for (const bool dot_below : {false, true}) {
        SCOPED_TRACE(dot_below ? "dot below" : "same content");
        // C2 is "1" with a dot below.
        if (dot_below) upper->set_pitch(36, Tpc::TPC_C, Tpc::TPC_C);
        master.cmd_state().lock();
        {
            LayoutContext ctx(&master);
            relaid->mutldata()->set_need_layout(true);
            MeasureLayout::layout_measure(relaid, ctx);
            const std::array<const MeasureBase *, 1> relaid_measures{relaid};
            ChordLayout::layout_voice_offsets(system, 0, ctx, relaid_measures);
        }
        master.cmd_state().unlock();
        ASSERT_EQ(upper->jianpu_octave_dots().size(), 1u);
        ASSERT_EQ(upper->jianpu_octave_dots().front()->ldata()->above, !dot_below);
        const double band_moved = band_chord->up_note()->pos().y() - band_before;
        if (dot_below) {
            ASSERT_GT(band_moved, 0.0) << "the lower band clears the new dot";
        } else {
            ASSERT_DOUBLE_EQ(band_moved, 0.0);
        }
        EXPECT_NEAR(slur->pos().y() - slur_before.y(), band_moved, 1e-9);
        EXPECT_DOUBLE_EQ(slur->pos().x(), slur_before.x());
    }
}

// Rest alignment and full measure rest clearance run after the voice bands; on a
// Jianpu staff they would lift a "0" off its band and its lines.
TEST(Jianpu, RestsKeepTheirVoiceBandAndLines) {
    const auto measure_rest = "<Rest><durationType>measure</durationType><duration>4/4</duration></Rest>";
    std::string lower;
    for (int i = 0; i < 4; ++i) lower += chord("quarter", 72, 14); // "1" with two dots above
    auto xml = jianpu_score(loia::format("<Measure><voice>{}{}</voice><voice>{}</voice></Measure>"
                                         "<Measure><voice>{}{}{}</voice><voice>{}</voice></Measure>",
                                         four_four, measure_rest, lower, rest("half"), rest("quarter"), rest("quarter"), lower));
    // Closer bands than the 0.75 sp clearance the full measure rest check asks for.
    xml.insert(xml.find("</Style>"), "<jianpuVoiceVerticalDistance>0.2</jianpuVoiceVerticalDistance>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    const auto *full = to_rest(chord_rest_at(master, {0, 1}));
    ASSERT_TRUE(full->is_full_measure_rest());
    ASSERT_EQ(full->measure()->system(), master.first_measure()->next_measure()->system());
    const double band = full->pos().y();
    for (const Fraction tick : {Fraction(1, 1), Fraction(3, 2), Fraction(7, 4)}) {
        SCOPED_TRACE(tick.ticks());
        const auto *r = to_rest(chord_rest_at(master, tick));
        EXPECT_DOUBLE_EQ(r->pos().y(), band);
        for (const JianpuDurationLine *line : r->jianpu_duration_lines()) EXPECT_DOUBLE_EQ(line->pos().y(), r->pos().y());
    }
    EXPECT_EQ(to_rest(chord_rest_at(master, {1, 1}))->jianpu_duration_lines().size(), 1u);
    const Note *below = to_chord(chord_rest_at(master, {0, 1}, 1))->up_note();
    ASSERT_EQ(below->jianpu_octave_dots().size(), 2u);
    // The first dot above is the highest.
    const double dots_top =
        below->page_pos().y() + below->jianpu_octave_dots().front()->pos().y() + below->jianpu_octave_dots().front()->ldata()->bbox().top();
    EXPECT_NEAR(dots_top - (full->page_pos().y() + full->ldata()->bbox().bottom()),
                master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE), 1e-9);
}

// A Jianpu staff has no lines; its staff, system and measure still take up space.
TEST(Jianpu, ALoneStaffHasAPositiveHeight) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    ASSERT_EQ(master.staff(0)->lines(Fraction(0, 1)), 0);
    EXPECT_GE(master.staff(0)->staff_height(), 0.0);
    ASSERT_FALSE(master.systems().empty());
    for (const System *system : master.systems()) {
        EXPECT_GT(system->staff(0)->bbox().height(), 0.0);
        EXPECT_GT(system->height(), 0.0);
        for (const MeasureBase *mb : system->measures()) EXPECT_GT(mb->height(), 0.0) << mb->tick().ticks();
    }
}

TEST(Jianpu, InvalidKeysNumberFromCAndLowSharpsKeepTheirOctave) {
    for (const Key key : {Key::INVALID, Key(-20), Key(20)}) {
        SCOPED_TRACE(int(key));
        EXPECT_EQ(jianpu_tonic_tpc(key, KeyMode::MAJOR), Tpc::TPC_C);
        EXPECT_EQ(pitch2_jianpu_octave(48, Tpc::TPC_C, key, KeyMode::MAJOR), 0);
        KeySigEvent custom;
        custom.set_jianpu_numbering(JianpuNumbering::CUSTOM);
        custom.set_jianpu_tonic_key(key);
        EXPECT_EQ(jianpu_key_mapping(custom).tonic_tpc, Tpc::TPC_C);
    }
    // A key signature event without a key labels C, not F flat.
    EXPECT_EQ(KeySigEvent().key(), Key::INVALID);
    EXPECT_EQ(jianpu_key_label(KeySigEvent()).to_std_string(), "1=C");

    // B sharp of pitch 0 is a "7" an octave below the "1" of C at pitch 0.
    EXPECT_EQ(pitch2_jianpu_octave(0, Tpc::TPC_C, Tpc::TPC_C, KeyMode::MAJOR), -4);
    EXPECT_EQ(pitch2_jianpu_octave(0, Tpc::TPC_B_S, Tpc::TPC_C, KeyMode::MAJOR), -5);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_B_S, Tpc::TPC_C, KeyMode::MAJOR), 0);
}

// A key signature in a palette has no staff to pass its key to.
TEST(Jianpu, DetachedKeySignatureTakesItsProperties) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    std::unique_ptr<KeySig> keysig(Factory::create_key_sig(master.dummy()));
    ASSERT_EQ(keysig->staff(), nullptr);
    EXPECT_TRUE(keysig->set_property(Pid::KEY_CONCERT, int(Key::D)));
    EXPECT_TRUE(keysig->set_property(Pid::KEY, int(Key::E)));
    EXPECT_TRUE(keysig->set_property(Pid::KEYSIG_MODE, KeyMode::DORIAN));
    EXPECT_TRUE(keysig->set_property(Pid::JIANPU_NUMBERING, JianpuNumbering::CUSTOM));
    EXPECT_TRUE(keysig->set_property(Pid::JIANPU_TONIC_KEY, Key::A_B));
    EXPECT_TRUE(keysig->set_property(Pid::JIANPU_TONIC_MODE, KeyMode::LYDIAN));
    EXPECT_EQ(keysig->concert_key(), Key::D);
    EXPECT_EQ(keysig->key(), Key::E);
    EXPECT_EQ(keysig->mode(), KeyMode::DORIAN);
    // A flat Lydian numbers its tonic 4.
    EXPECT_EQ(jianpu_key_label(keysig->key_sig_event()).to_std_string(), "4=A♭");
}

// A shared tie whose start note has no shared copy has no start note; the digit then
// keeps its accidental, as a digit without a tie does.
TEST(Jianpu, ATieWithoutAStartNoteKeepsTheAccidental) {
    // F sharp in C is "♯4".
    auto document = open_text(
        jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, chord("half", 66, 20), chord("half", 66, 20))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    Note *start = to_chord(chord_rest_at(master, {0, 1}))->up_note();
    Note *end = to_chord(chord_rest_at(master, {1, 2}))->up_note();
    ASSERT_EQ(end->ldata()->jianpu_accidental, u"♯");
    std::unique_ptr<Tie> tie(Factory::create_tie(end));
    end->set_tie_back(tie.get());
    tie->set_note_span(nullptr, end);
    rendering::score::TLayout::layout_note(end, end->mutldata());
    EXPECT_EQ(end->ldata()->jianpu_accidental, u"♯");
    tie->set_note_span(start, end);
    rendering::score::TLayout::layout_note(end, end->mutldata());
    EXPECT_TRUE(end->ldata()->jianpu_accidental.is_empty()) << "tied from the same spelling";
    end->set_tie_back(nullptr);
}

TEST(Jianpu, AccidentalsTakeTheirSpaceBeforeTheDigit) {
    std::string run;
    for (int i = 0; i < 4; ++i) run += chord("32nd", 60, 14) + chord("32nd", 66, 20); // C, then F sharp: "♯4"
    auto document = open_text(jianpu_score(
        loia::format("<Measure><voice>{}{}{}{}</voice></Measure>", four_four, run, chord("quarter", 64, 18), chord("half", 67, 15))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);

    int sharps = 0;
    const Note *previous = nullptr;
    for (ChordRest *cr : chord_rests(master, 0)) {
        const Note *note = to_chord(cr)->up_note();
        const Note::LayoutData *ldata = note->ldata();
        if (!ldata->jianpu_accidental.is_empty()) {
            ++sharps;
            EXPECT_EQ(ldata->jianpu_accidental, u"♯");
            const RectF accidental = ldata->jianpu_accidental_box;
            ASSERT_TRUE(accidental.is_valid());
            EXPECT_LE(accidental.right(), ldata->jianpu_digit_baseline.x());
            EXPECT_LE(note->shape().bbox().left(), accidental.left());
            EXPECT_LE(cr->shape().bbox().left(), accidental.left() + note->pos().x());
            // Spacing keeps the previous digit clear of the accidental.
            ASSERT_NE(previous, nullptr);
            EXPECT_LE(previous->page_pos().x() + previous->ldata()->jianpu_digit_box.right(), note->page_pos().x() + accidental.left());
        }
        // The digit draws in its own box, wherever the shape reaches.
        EXPECT_DOUBLE_EQ(ldata->jianpu_digit_baseline.y(), ldata->jianpu_digit_box.bottom());
        previous = note;
    }
    EXPECT_EQ(sharps, 4);
}

namespace {
// The drawn digit and accidental of a Jianpu note, measured as TDraw draws them.
RectF jianpu_note_ink(const Note *note) {
    muse::draw::Font font(note->staff()->staff_type_for_element(note)->jianpu_font());
    font.set_point_size_f(font.point_size_f() * note->mag_s());
    const Note::LayoutData *ldata = note->ldata();
    RectF ink = muse::draw::FontMetrics(font).tight_bounding_rect(ldata->jianpu_digit).translated(ldata->jianpu_digit_baseline);
    if (!ldata->jianpu_accidental.is_empty()) {
        font.set_point_size_f(font.point_size_f() * Note::LayoutData::jianpu_accidental_mag);
        ink = ink.united(
            muse::draw::FontMetrics(font).tight_bounding_rect(ldata->jianpu_accidental).translated(ldata->jianpu_accidental_baseline));
    }
    return ink;
}

bool contains(const RectF &outer, const RectF &inner) {
    constexpr double eps = 1e-9;
    return outer.left() <= inner.left() + eps && outer.right() >= inner.right() - eps && outer.top() <= inner.top() + eps &&
           outer.bottom() >= inner.bottom() - eps;
}
} // namespace

// A large Jianpu font draws digits wider than the notehead-wide digit box.
TEST(Jianpu, LargeDigitsTakeTheirInkIntoSpacing) {
    std::string run;
    for (int i = 0; i < 4; ++i) run += chord("16th", 64, 18) + chord("16th", 66, 20); // "3 ♯4"
    auto xml = jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, run, chord("half", 67, 15)));
    xml.insert(xml.find("</Style>"), "<jianpuNumberFontSize>30</jianpuNumberFontSize>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);

    const Note *previous = nullptr;
    int wider = 0;
    for (ChordRest *cr : chord_rests(master, 0)) {
        const Note *note = to_chord(cr)->up_note();
        const RectF ink = jianpu_note_ink(note);
        if (ink.width() > note->ldata()->jianpu_digit_box.width()) ++wider;
        EXPECT_TRUE(contains(note->ldata()->bbox(), ink)) << note->pitch();
        EXPECT_TRUE(contains(cr->shape().bbox(), ink.translated(note->pos())));
        if (previous) EXPECT_LE(previous->page_pos().x() + jianpu_note_ink(previous).right(), note->page_pos().x() + ink.left());
        previous = note;
    }
    EXPECT_GT(wider, 0) << "the font overflows the digit box";
}

// A large font draws digits wider than the notehead-wide digit box; the lines start
// past the drawn digit, also under a hidden top digit.
TEST(Jianpu, DurationLinesClearALargeDigit) {
    auto xml = jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, c_and_g("half", 0, ""),
                                         c_and_g("half", 0, "<visible>0</visible>")));
    xml.insert(xml.find("</Style>"), "<jianpuNumberFontSize>30</jianpuNumberFontSize>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    for (const Fraction tick : {Fraction(0, 1), Fraction(1, 2)}) {
        SCOPED_TRACE(tick.ticks());
        const auto *chord = to_chord(chord_rest_at(master, tick));
        const Note *digit = tick.is_zero() ? chord->up_note() : chord->notes().front();
        const RectF ink = jianpu_note_ink(digit).translated(digit->pos());
        ASSERT_GT(ink.width(), digit->head_width()) << "the font overflows the digit box";
        ASSERT_EQ(chord->jianpu_duration_lines().size(), 1u);
        const JianpuDurationLine *line = chord->jianpu_duration_lines().front();
        EXPECT_GT(line->pos().x() + line->ldata()->bbox().left(), ink.right());
        EXPECT_DOUBLE_EQ(line->pos().y(), digit->pos().y());
    }
}

TEST(Jianpu, VoiceBandsClearAnAccidentalAboveTheDigit) {
    // F sharp in C is "♯4"; the first voice's C3 has no dot below.
    auto document = open_text(jianpu_score(loia::format("<Measure><voice>{}{}</voice><voice>{}</voice></Measure>", four_four,
                                                        chord("whole", 48, 14), chord("whole", 54, 20))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    const Note *upper = to_chord(chord_rest_at(master, {0, 1}, 0))->up_note();
    const Note *lower = to_chord(chord_rest_at(master, {0, 1}, 1))->up_note();
    ASSERT_TRUE(upper->jianpu_octave_dots().empty());
    ASSERT_TRUE(lower->ldata()->jianpu_accidental_box.is_valid());
    EXPECT_TRUE(contains(lower->ldata()->bbox(), lower->ldata()->jianpu_accidental_box));
    const double upper_bottom = upper->page_pos().y() + upper->ldata()->bbox().bottom();
    const double accidental_top = lower->page_pos().y() + lower->ldata()->jianpu_accidental_box.top();
    EXPECT_GE(accidental_top - upper_bottom, master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE) - 1e-9);
}

TEST(Jianpu, PageQueriesFindANoteByItsAccidental) {
    auto document = open_text(
        jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, chord("half", 66, 20), chord("half", 67, 15))));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    master.ensure_layout();
    Note *note = to_chord(chord_rest_at(master, {0, 1}))->up_note();
    const RectF accidental = note->ldata()->jianpu_accidental_box;
    const RectF digit = note->ldata()->jianpu_digit_box;
    ASSERT_TRUE(accidental.is_valid());
    // The part of the accidental left of the digit box.
    ASSERT_LT(accidental.left(), digit.left());
    const RectF only_accidental =
        RectF(accidental.left(), accidental.top(), std::min(accidental.right(), digit.left()) - accidental.left(), accidental.height())
            .adjusted(1e-3, 1e-3, -1e-3, -1e-3)
            .translated(note->page_pos());
    ASSERT_FALSE(master.pages().empty());
    EXPECT_TRUE(std::ranges::contains(master.pages().front()->items(only_accidental), note));
}

TEST(Jianpu, TablatureRelayoutDropsTheJianpuMarks) {
    constexpr std::string_view guitar = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff><StaffType group="jianpu"><name>jianpu</name><lines>0</lines></StaffType></Staff>
<Instrument id="classical-guitar"><instrumentId>strings.guitar.nylon</instrumentId>
<StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData>
</Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>76</pitch><tpc>18</tpc><string>0</string><fret>12</fret></Note></Chord>
<Rest><durationType>half</durationType></Rest>
</voice></Measure><Measure><voice>
<Rest><dots>1</dots><durationType>quarter</durationType></Rest>
<Rest><durationType>eighth</durationType></Rest>
<Rest><durationType>half</durationType></Rest>
</voice></Measure></Staff></Score></museScore>)";
    auto document = open_text(guitar);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);
    auto *chord = to_chord(chord_rest_at(master, {0, 1}));
    ChordRest *r = chord_rest_at(master, {1, 2});
    auto *dotted = to_rest(chord_rest_at(master, {1, 1}));
    ASSERT_FALSE(chord->up_note()->jianpu_octave_dots().empty());
    ASSERT_EQ(chord->jianpu_duration_lines().size(), 1u);
    ASSERT_EQ(r->jianpu_duration_lines().size(), 1u);
    ASSERT_EQ(dotted->dot_list().size(), 1u);

    // The relayout reuses the layout data of the Jianpu pass. Rests with duration
    // symbols take their dots from the symbol.
    StaffType tab = *StaffType::preset(StaffTypes::TAB_6COMMON);
    tab.set_gen_durations(true);
    tab.set_show_rests(true);
    master.staff(0)->set_staff_type(Fraction(0, 1), tab);
    master.invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
    render(**document);
    ASSERT_TRUE(master.staff(0)->is_tab_staff(Fraction(0, 1)));
    ASSERT_NE(dotted->tab_dur(), nullptr);
    EXPECT_TRUE(chord->up_note()->jianpu_octave_dots().empty());
    EXPECT_TRUE(chord->jianpu_duration_lines().empty());
    EXPECT_TRUE(r->jianpu_duration_lines().empty());
    EXPECT_TRUE(dotted->dot_list().empty());
    master.scan_elements([](EngravingItem *item) {
        EXPECT_FALSE(item->is_jianpu_octave_dot() || item->is_jianpu_duration_line());
        EXPECT_FALSE(item->is_note_dot() && item->ownership_parent() && item->ownership_parent()->is_rest());
    });
}

TEST(Jianpu, DraggedBeamDrawsFlatAndKeepsItsAuthoredEnds) {
    auto xml = read_text(jianpu_fixture());
    constexpr std::string_view beam_id = "<eid>A_E</eid>";
    xml.insert(xml.find(beam_id) + beam_id.size(), "<Fragment><y1>1.25</y1><y2>2.5</y2></Fragment>");
    auto document = open_text(xml);
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    const auto cold_native = native_captures(**document);
    render(**document);

    Beam *beam = chord_rests(master, 0).front()->beam();
    ASSERT_NE(beam, nullptr);
    const auto *dragged = beam->authored_overrides.find({AuthoredChildRole::BEAM_FRAGMENT}, Pid::BEAM_POS);
    ASSERT_NE(dragged, nullptr);
    EXPECT_DOUBLE_EQ(beam->slope(), 0.0);
    ASSERT_FALSE(beam->beam_segments().empty());
    for (const BeamSegment *segment : beam->beam_segments()) EXPECT_DOUBLE_EQ(segment->line.y1(), segment->line.y2());
    const auto ends = dragged->value.value<PairF>();
    EXPECT_DOUBLE_EQ(ends.first, 1.25);
    EXPECT_DOUBLE_EQ(ends.second, 2.5);
    EXPECT_EQ(native_captures(**document), cold_native);
}

TEST(Jianpu, KeyEditsKeepTheCustomNumbering) {
    auto document = open_text(jianpu_source_with("<KeySig><eid>Z_Z</eid><concertKey>2</concertKey>"
                                                 "<jianpuNumbering>custom</jianpuNumbering><jianpuTonicKey>Eb</jianpuTonicKey>"
                                                 "<jianpuTonicMode>phrygian</jianpuTonicMode></KeySig>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *keysig = to_key_sig(master.first_measure()->find_segment(SegmentType::KEY_SIG, Fraction(0, 1))->element(0));
    const auto id = engine_id(*keysig);
    for (const auto &[property, key] : {std::pair{"concertKey", 3}, std::pair{"actualKey", 4}}) {
        SCOPED_TRACE(property);
        const auto edited =
            (*document)->edit(engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, property, std::int64_t(key)})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        EXPECT_EQ(keysig->jianpu_numbering(), JianpuNumbering::CUSTOM);
        EXPECT_EQ(keysig->jianpu_tonic_key(), Key::E_B);
        EXPECT_EQ(keysig->jianpu_tonic_mode(), KeyMode::PHRYGIAN);
        EXPECT_EQ(master.staff(0)->key_sig_event(Fraction(0, 1)), keysig->key_sig_event());
        render(**document);
        EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "3=E♭");

        auto reopened = reopen(**document);
        ASSERT_TRUE(reopened);
        const KeySigEvent saved = master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1));
        EXPECT_EQ(saved, keysig->key_sig_event());
        EXPECT_EQ(saved.jianpu_tonic_key(), Key::E_B);
    }
    EXPECT_EQ(keysig->concert_key(), Key(3));
    EXPECT_EQ(keysig->key(), Key(4));
}

// Under the score key a minor key numbers its tonic 6; losing the mode would relabel it 1.
TEST(Jianpu, KeyEditsKeepTheScoreKeyMode) {
    auto document = open_text(jianpu_source_with("<KeySig><eid>Z_Z</eid><concertKey>2</concertKey><mode>minor</mode></KeySig>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *keysig = to_key_sig(master.first_measure()->find_segment(SegmentType::KEY_SIG, Fraction(0, 1))->element(0));
    render(**document);
    ASSERT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "6=B");
    const auto id = engine_id(*keysig);

    // Three sharps are F# minor, four C# minor.
    struct KeyCase {
        const char *property;
        int key;
        const char *label;
    };

    for (const auto &[property, key, label] : {KeyCase{"concertKey", 3, "6=F♯"}, KeyCase{"actualKey", 4, "6=C♯"}}) {
        SCOPED_TRACE(property);
        const auto edited =
            (*document)->edit(engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, property, std::int64_t(key)})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        EXPECT_EQ(keysig->mode(), KeyMode::MINOR);
        EXPECT_EQ(master.staff(0)->key_sig_event(Fraction(0, 1)).mode(), KeyMode::MINOR);
        render(**document);
        EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), label);

        auto reopened = reopen(**document);
        ASSERT_TRUE(reopened);
        const KeySigEvent saved = master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1));
        EXPECT_EQ(saved, keysig->key_sig_event());
        EXPECT_EQ(saved.mode(), KeyMode::MINOR);
    }
}

TEST(Jianpu, InactiveTonicIsSavedAndDefaultsWriteNothing) {
    const auto keysig_xml = [](const std::string &written) {
        const auto at = written.find("<KeySig");
        return at == std::string::npos ? std::string() : written.substr(at, written.find("</KeySig>", at) - at);
    };
    auto plain = open_text(jianpu_source_with("<KeySig><eid>Z_Z</eid><concertKey>2</concertKey></KeySig>"));
    ASSERT_TRUE(plain);
    const auto plain_keysig = keysig_xml(export_mscx(**plain));
    ASSERT_FALSE(plain_keysig.empty());
    EXPECT_EQ(plain_keysig.find("jianpu"), std::string::npos) << plain_keysig;

    auto document =
        open_text(jianpu_source_with("<KeySig><eid>Z_Z</eid><concertKey>2</concertKey>"
                                     "<jianpuTonicKey>Eb</jianpuTonicKey><jianpuTonicMode>phrygian</jianpuTonicMode></KeySig>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *keysig = to_key_sig(master.first_measure()->find_segment(SegmentType::KEY_SIG, Fraction(0, 1))->element(0));
    EXPECT_EQ(keysig->jianpu_numbering(), JianpuNumbering::FOLLOW_SCORE_KEY);
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "1=D") << "the inactive tonic leaves the score key in charge";

    const auto written = keysig_xml(export_mscx(**document));
    EXPECT_EQ(written.find("<jianpuNumbering>"), std::string::npos) << written;
    EXPECT_NE(written.find("<jianpuTonicKey>Eb</jianpuTonicKey>"), std::string::npos) << written;
    EXPECT_NE(written.find("<jianpuTonicMode>phrygian</jianpuTonicMode>"), std::string::npos) << written;
    auto reopened = reopen(**document);
    ASSERT_TRUE(reopened);
    EXPECT_EQ(master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1)), keysig->key_sig_event());

    // Switching to a custom numbering picks up the kept tonic: Eb Phrygian numbers its tonic 3.
    const auto edited = (*document)->edit(engrave::Batch{
        .ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{engine_id(*keysig), "jianpuNumbering", engrave::Enum{"custom"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label.to_std_string(), "3=E♭");
}

TEST(Jianpu, DescribeListsTheJianpuKeySignatureProperties) {
    const auto keysig = g_engine->describe("KeySig");
    ASSERT_TRUE(keysig) << keysig.error().message.c_str();
    const auto find = [&](std::string_view name) -> const engrave::PropInfo * {
        const auto it = std::ranges::find(keysig->props, loia::String(loia::StrView(name)), &engrave::PropInfo::name);
        return it == keysig->props.end() ? nullptr : &*it;
    };
    const auto *numbering = find("jianpuNumbering");
    ASSERT_NE(numbering, nullptr);
    EXPECT_TRUE(numbering->settable);
    EXPECT_EQ(numbering->enum_tokens, loia::Vec<loia::String>::of("followScoreKey", "custom"));
    const auto *tonic = find("jianpuTonicKey");
    ASSERT_NE(tonic, nullptr);
    EXPECT_EQ(tonic->enum_tokens.size(), 15u);
    EXPECT_NE(std::ranges::find(tonic->enum_tokens, loia::String("F#")), tonic->enum_tokens.end());
    EXPECT_NE(find("jianpuTonicMode"), nullptr);
    for (const auto type : {"JianpuOctaveDot", "JianpuDurationLine"}) EXPECT_TRUE(g_engine->describe(type)) << type;
}
