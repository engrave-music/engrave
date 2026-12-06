// Jianpu (numbered notation): pitch spelling, key numbering, layout output on
// a Jianpu staff, and round-trip/edit preservation.

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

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
#include "engraving/dom/key.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/utils.h"
#include "engraving/infrastructure/shape.h"
#include "engraving/rendering/score/beamtremololayout.h"
#include "engraving/types/typesconv.h"
#include "handles_test_fixture.h"

using namespace handles_test;
using namespace mu::engraving;

namespace {

loia::String jianpu_fixture() { return engrave::fs::join(g_source_root, "tests/data/inputs/jianpu-beam.mscx"); }

std::string to_std(loia::StrView text) { return std::string(text.data(), text.size()); }

std::string jianpu_source_with(std::string_view before_first_chord) {
    auto xml = read_text(jianpu_fixture());
    const auto at = xml.find("<Chord>");
    if (at == std::string::npos) throw std::runtime_error("jianpu fixture has no chord");
    xml.insert(at, before_first_chord);
    return xml;
}

std::string jianpu_score(loia::StrView measures) {
    auto xml = read_text(jianpu_fixture());
    const auto first = xml.find("<Measure>");
    const auto end = xml.find("</Staff>", first);
    if (first == std::string::npos || end == std::string::npos) throw std::runtime_error("jianpu fixture has no measures");
    return xml.replace(first, end - first, measures.data(), measures.size());
}

constexpr std::string_view pitched_type = "<StaffType group=\"pitched\"><name>stdNormal</name></StaffType>";
constexpr std::string_view four_four = "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";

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
    for (Segment *s = score.first_segment(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST))
        if (auto *item = s->element(track); item && item->is_chord_rest()) result.push_back(to_chord_rest(item));
    return result;
}

void render(engrave::Document &document) {
    const auto svg = document.render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(svg) << svg.error().message.c_str();
    ASSERT_FALSE(svg->pages.empty());
}

std::string c_major_digit(int pitch) {
    static constexpr std::array<char, 12> digits = {'1', 0, '2', 0, '3', '4', 0, '5', 0, '6', 0, '7'};
    return std::string(1, digits[static_cast<size_t>(pitch % 12)]);
}

int c_major_octave(int pitch) { return pitch >= 48 ? (pitch - 48) / 12 : -((47 - pitch) / 12 + 1); }

} // namespace

TEST(Jianpu, AugmentationAndDiminutionLinesFollowTheDuration) {
    const auto augmentation = [](DurationType type, int dots) {
        TDuration duration(type);
        duration.set_dots(dots);
        return jianpu_augmentation_lines_for_duration(duration);
    };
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

    const std::pair<Key, KeyMode> c_tonics[] = {
        {Key::B_B, KeyMode::DORIAN},  {Key::A_B, KeyMode::PHRYGIAN}, {Key::G, KeyMode::LYDIAN},    {Key::F, KeyMode::MIXOLYDIAN},
        {Key::E_B, KeyMode::AEOLIAN}, {Key::C, KeyMode::IONIAN},     {Key::D_B, KeyMode::LOCRIAN}, {Key::E_B, KeyMode::MINOR},
        {Key::C, KeyMode::MAJOR},     {Key::C, KeyMode::UNKNOWN},    {Key::C, KeyMode::NONE},
    };
    for (const auto &[key, mode] : c_tonics) EXPECT_EQ(jianpu_tonic_tpc(key, mode), Tpc::TPC_C) << int(key) << "/" << int(mode);
    EXPECT_EQ(jianpu_tonic_tpc(Key::G, KeyMode::UNKNOWN), Tpc::TPC_G);
    EXPECT_EQ(jianpu_tonic_tpc(Key::E_B, KeyMode::UNKNOWN), Tpc::TPC_E_B);

    const auto spelled = [](int tpc, int tonic, KeyMode mode) {
        const auto spelling = tpc2_jianpu(tpc, tonic, mode);
        return to_std(spelling.accidental) + to_std(spelling.step_name);
    };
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
    EXPECT_EQ(jianpu_accidental_mark("#b"), "♯♭");

    EXPECT_EQ(pitch2_jianpu_octave(58, Tpc::TPC_B_B, c_dorian, KeyMode::DORIAN), 0);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_C, c_dorian, KeyMode::DORIAN), 0);
    EXPECT_EQ(pitch2_jianpu_octave(57, Tpc::TPC_A, a_minor, KeyMode::MINOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(59, Tpc::TPC_B, a_minor, KeyMode::MINOR), -1);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_C, a_minor, KeyMode::MINOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(69, Tpc::TPC_A, a_minor, KeyMode::MINOR), 0);
    EXPECT_EQ(pitch2_jianpu_octave(72, Tpc::TPC_C, a_minor, KeyMode::MINOR), 1);

    // Invalid keys fall back to C; B# of pitch 0 sits an octave below C at pitch 0.
    for (const Key key : {Key::INVALID, Key(-20), Key(20)}) {
        EXPECT_EQ(jianpu_tonic_tpc(key, KeyMode::MAJOR), Tpc::TPC_C);
        EXPECT_EQ(pitch2_jianpu_octave(48, Tpc::TPC_C, key, KeyMode::MAJOR), 0);
    }
    EXPECT_EQ(jianpu_key_label(KeySigEvent()), "1=C");
    EXPECT_EQ(pitch2_jianpu_octave(0, Tpc::TPC_C, Tpc::TPC_C, KeyMode::MAJOR), -4);
    EXPECT_EQ(pitch2_jianpu_octave(0, Tpc::TPC_B_S, Tpc::TPC_C, KeyMode::MAJOR), -5);
    EXPECT_EQ(pitch2_jianpu_octave(60, Tpc::TPC_B_S, Tpc::TPC_C, KeyMode::MAJOR), 0);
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
        return to_std(jianpu_key_label(ks));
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
    EXPECT_EQ(jianpu_key_label(custom), "1=C");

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
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::TAB)->xml_name(), "tab6StrSimple");
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::PERCUSSION)->xml_name(), "perc5Line");
    EXPECT_EQ(StaffType::get_default_preset(StaffGroup::STANDARD)->xml_name(), "stdNormal");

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
    EXPECT_EQ(keysig->get_property(Pid::JIANPU_NUMBERING).value<JianpuNumbering>(), JianpuNumbering::CUSTOM);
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

    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label, "3=E♭");
    EXPECT_TRUE(keysig->ldata()->key_symbols.empty());

    const auto id = engine_id(*keysig);
    auto edited = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "jianpuTonicKey", engrave::Enum{"D"}},
                                                         engrave::SetProperty{id, "jianpuTonicMode", engrave::Enum{"major"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label, "1=D");
    EXPECT_EQ(master.staff(0)->key_sig_event(Fraction(0, 1)).jianpu_tonic_key(), Key::D);
    edited = (*document)->edit(
        engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{id, "jianpuNumbering", engrave::Enum{"followScoreKey"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label, "1=D");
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
    EXPECT_EQ(type->jianpu_font().family(), muse::draw::Font::FontFamily("FreeSans"));
    EXPECT_GT(type->jianpu_box_h(), 0.0);

    int chords = 0, rests = 0, lined = 0, dotted = 0, beamed = 0;
    for (track_idx_t track = 0; track < 2; ++track) {
        for (ChordRest *cr : chord_rests(master, track)) {
            if (cr->is_rest()) {
                ++rests;
                const auto *r = to_rest(cr);
                EXPECT_EQ(r->ldata()->sym, SymId::NO_SYM);
                EXPECT_TRUE(r->dot_list().empty());
                EXPECT_DOUBLE_EQ(r->ldata()->bbox().height(), type->jianpu_box_h() * r->mag_s());
                const size_t lines = r->duration_type().type() == DurationType::V_HALF ? 1 : 0;
                ASSERT_EQ(r->jianpu_duration_lines().size(), lines);
                const double zero_width = muse::draw::FontMetrics(type->jianpu_font()).width(loia::String("0"));
                EXPECT_DOUBLE_EQ(r->ldata()->jianpu_digit_box.width(), zero_width);
                for (const ChordRest::JianpuDurationLineData &line : r->jianpu_duration_lines()) {
                    ++lined;
                    EXPECT_DOUBLE_EQ(line.len, zero_width);
                    EXPECT_DOUBLE_EQ(line.pos.x(), zero_width * 1.2);
                    EXPECT_DOUBLE_EQ(line.pos.y(), r->pos().y());
                    EXPECT_GE(r->shape().right(), line.pos.x() + line.bbox.right());
                }
                continue;
            }
            ++chords;
            Chord *c = to_chord(cr);
            EXPECT_EQ(c->stem(), nullptr);
            EXPECT_EQ(c->hook(), nullptr);
            EXPECT_TRUE(c->ledger_lines().empty());
            const int lines = c->duration_type().type() == DurationType::V_HALF ? 1 : 0;
            ASSERT_EQ(c->jianpu_duration_lines().size(), size_t(lines));
            for (const ChordRest::JianpuDurationLineData &line : c->jianpu_duration_lines()) {
                ++lined;
                const Note *up = c->up_note();
                EXPECT_DOUBLE_EQ(line.len, up->head_width());
                EXPECT_DOUBLE_EQ(line.pos.x(), up->pos().x() + up->bbox_x_shift() + up->head_width() * 1.2);
                EXPECT_DOUBLE_EQ(line.line_width, master.style().style_absolute(Sid::JIANPU_DURATION_LINE_THICKNESS));
                EXPECT_EQ(line.track, c->track());
                EXPECT_GE(c->shape().right(), line.pos.x() + line.bbox.right());
            }
            if (c->beam()) {
                ++beamed;
                EXPECT_DOUBLE_EQ(c->beam()->slope(), 0.0);
            }
            for (const Note *note : c->notes()) {
                EXPECT_EQ(to_std(note->jianpu_digit()), c_major_digit(note->pitch())) << note->pitch();
                EXPECT_TRUE(note->jianpu_accidental().empty());
                EXPECT_TRUE(!note->accidental() || note->accidental()->ldata()->is_skip_draw());
                const int octave = c_major_octave(note->pitch());
                ASSERT_EQ(note->jianpu_octave_dots().size(), size_t(loia::abs(octave))) << note->pitch();
                for (const Note::JianpuOctaveDotData &dot : note->jianpu_octave_dots()) {
                    ++dotted;
                    EXPECT_EQ(dot.above, octave > 0);
                    EXPECT_EQ(dot.track, note->track());
                    EXPECT_DOUBLE_EQ(dot.radius, master.style().style_absolute(Sid::JIANPU_OCTAVE_DOT_RADIUS) * note->mag());
                    EXPECT_GT(dot.len, 0.0);
                }
            }
        }
    }
    EXPECT_EQ(chords, 37);
    EXPECT_EQ(rests, 6);
    EXPECT_EQ(lined, 1);
    EXPECT_GT(dotted, 0);
    EXPECT_GT(beamed, 0);

    auto *keysig_segment = master.first_measure()->find_rendered_segment_r(SegmentType::KEY_SIG, Fraction(0, 1));
    ASSERT_NE(keysig_segment, nullptr);
    const auto *keysig = to_key_sig(keysig_segment->effective_element(0));
    ASSERT_NE(keysig, nullptr);
    EXPECT_EQ(keysig->ldata()->jianpu_label, "1=C");
}

TEST(Jianpu, ChordStackingGraceBeamHorizontalBeamsAndSecondVoice) {
    // 1. Chord digits stack highest on top in one column.
    {
        auto document = open_text(jianpu_source_with("<Chord><eid>Y_Y</eid><durationType>quarter</durationType>"
                                                     "<Note><eid>X_X</eid><pitch>60</pitch><tpc>14</tpc></Note>"
                                                     "<Note><eid>W_W</eid><pitch>64</pitch><tpc>18</tpc></Note>"
                                                     "<Note><eid>V_V</eid><pitch>67</pitch><tpc>15</tpc></Note></Chord>"));
        ASSERT_TRUE(document);
        render(**document);
        auto *c = to_chord(chord_rests(master_of(**document), 0).front());
        ASSERT_EQ(c->notes().size(), 3u);
        const double x = c->notes().front()->x();
        double above = loia::max_value<double>();
        for (const Note *note : c->notes()) {
            EXPECT_DOUBLE_EQ(note->x(), x);
            EXPECT_LT(note->y(), above);
            above = note->y();
        }
        EXPECT_EQ(c->up_note()->jianpu_digit(), "5");
    }

    // 2. Single grace note gets its own flat diminution beam.
    {
        auto document = open_text(jianpu_source_with("<Chord><eid>U_U</eid><acciaccatura/><durationType>eighth</durationType>"
                                                     "<Note><eid>T_T</eid><pitch>62</pitch><tpc>16</tpc></Note></Chord>"));
        ASSERT_TRUE(document);
        render(**document);
        auto *main = to_chord(chord_rests(master_of(**document), 0).front());
        ASSERT_EQ(main->grace_notes().size(), 1u);
        Chord *grace = main->grace_notes().front();
        Beam *beam = grace->beam();
        ASSERT_NE(beam, nullptr);
        EXPECT_TRUE(beam->is_grace());
        ASSERT_EQ(beam->rendered_elements().size(), 1u);
        ASSERT_EQ(beam->beam_segments().size(), 1u);
        EXPECT_NEAR(beam->beam_segments().front().line.x2() - beam->beam_segments().front().line.x1(), grace->ldata()->bbox().width(),
                    0.001);
    }

    // 3. Beams are horizontal without rewriting authored BEAM_NO_SLOPE or dragged fragments.
    {
        auto xml = read_text(jianpu_fixture());
        constexpr std::string_view beam_id = "<eid>A_E</eid>";
        xml.insert(xml.find(beam_id) + beam_id.size(), "<Fragment><y1>1.25</y1><y2>2.5</y2></Fragment>");
        auto document = open_text(xml);
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        const auto cold_native = native_captures(**document);
        render(**document);
        int beams = 0;
        for (ChordRest *cr : chord_rests(master, 0)) {
            Beam *beam = cr->beam();
            if (!beam || beam->rendered_elements().front() != cr) continue;
            ++beams;
            EXPECT_TRUE(rendering::score::BeamTremoloLayout::no_slope(beam));
            EXPECT_FALSE(beam->get_property(Pid::BEAM_NO_SLOPE).to_bool());
            EXPECT_DOUBLE_EQ(beam->slope(), 0.0);
            for (const BeamSegment &seg : beam->beam_segments()) EXPECT_DOUBLE_EQ(seg.line.y1(), seg.line.y2());
        }
        EXPECT_GT(beams, 0);
        EXPECT_EQ(native_captures(**document), cold_native);
    }

    // 4. Second voice stacks below the first.
    {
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
            EXPECT_GT(baseline(lower) - baseline(upper), master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE));
        }
        EXPECT_GT(shared, 0);
    }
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
    ASSERT_TRUE(cold_outline && cold_outline->parts.size() == 1u && cold_outline->parts.front().staves.size() == 1u);
    EXPECT_EQ(cold_outline->parts.front().staves.front().group, "jianpu");

    for (int cycle = 0; cycle < 2; ++cycle) {
        SCOPED_TRACE(cycle);
        render(**document);
        size_t dots = 0, lines = 0;
        for (ChordRest *cr : chord_rests(master, 0)) {
            lines += cr->jianpu_duration_lines().size();
            if (cr->is_chord())
                for (const Note *note : to_chord(cr)->notes()) dots += note->jianpu_octave_dots().size();
        }
        master.scan_elements([](EngravingItem *item) {
            EXPECT_NE(item->type(), ElementType::JIANPU_OCTAVE_DOT);
            EXPECT_NE(item->type(), ElementType::JIANPU_DURATION_LINE);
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
                    EXPECT_TRUE(note->jianpu_digit().empty());
                }
        }
        EXPECT_EQ(source_native(master), cold_source);
    }
}

TEST(Jianpu, SvgDrawsTheFreeSansDigitsAndRests) {
    auto document = open_path(jianpu_fixture());
    ASSERT_TRUE(document);
    const auto &fonts = engrave::DocumentAccess::context(**document).fonts_database();
    EXPECT_EQ(fonts.actual_font(muse::draw::FontDataKey("FreeSans"), muse::draw::Font::Type::TABLATURE).family(),
              muse::draw::Font::FontFamily("FreeSans"));
    const auto *type = master_of(**document).staff(0)->staff_type(Fraction(0, 1));
    muse::draw::Font serif(type->jianpu_font());
    serif.set_family("FreeSerif", muse::draw::Font::Type::TABLATURE);
    EXPECT_NE(muse::draw::FontMetrics(serif).tight_bounding_rect("01234567").height(), type->jianpu_box_h());

    const auto svg = (*document)->render({.format = engrave::RenderFormat::SVG});
    ASSERT_TRUE(svg) << svg.error().message.c_str();
    ASSERT_EQ(svg->pages.size(), 1u);
    EXPECT_GT(text_of(svg->pages.front()).size(), 1000u);

    const auto png = (*document)->render({.format = engrave::RenderFormat::PNG, .dpi = 72});
    ASSERT_TRUE(png) << png.error().message.c_str();
    ASSERT_EQ(png->pages.size(), 1u);
    EXPECT_GT(png->pages.front().size(), 1000u);
}

TEST(Jianpu, MultiMeasureLayoutCoversResidualDotsUnderlinesAccidentalsAndVisibility) {
    constexpr std::string_view begin = "<BeamMode>begin</BeamMode>";
    constexpr std::string_view mid = "<BeamMode>mid</BeamMode>";
    const auto m1 = loia::format("<Measure><voice>{}{}{}{}{}{}</voice></Measure>", four_four, rest("16th", begin),
                                 chord("eighth", 62, 16, mid), chord("16th", 64, 18, mid), chord("quarter", 65, 13), chord("half", 67, 15));
    const auto m2 = loia::format("<Measure><voice>{}{}</voice></Measure>", chord("half", 60, 14, "<dots>2</dots>"), rest("eighth"));
    const auto m3 = loia::format("<Measure><voice>{}{}{}{}</voice></Measure>", chord("quarter", 60, 14), chord("quarter", 66, 20),
                                 rest("quarter", "<dots>1</dots>"), rest("eighth"));
    const auto m4 = loia::format("<Measure><voice>{}{}</voice></Measure>",
                                 "<Chord><durationType>half</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>"
                                 "<Note><visible>0</visible><pitch>67</pitch><tpc>15</tpc></Note></Chord>",
                                 chord("half", 72, 14, "", "<visible>0</visible>"));
    auto document = open_text(jianpu_score(loia::format("{}{}{}{}", m1, m2, m3, m4)));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    render(**document);

    // 1. Beamed 16th rest + eighth + 16th keeps underline beam segments over the rest.
    using Segments = std::vector<loia::Tuple<int, int, int>>;
    Segments segs;
    const Beam *beam = chord_rest_at(master, {0, 1})->beam();
    ASSERT_NE(beam, nullptr);
    for (const BeamSegment &seg : beam->beam_segments()) segs.emplace_back(seg.level, seg.start_tick.ticks(), seg.end_tick.ticks());
    std::ranges::sort(segs);
    EXPECT_EQ(segs, (Segments{{0, 0, 360}, {1, 0, 0}, {1, 360, 360}}));

    // 2. Double-dotted half ("1 - - .") places residual dot after the last duration line.
    const auto *dd_chord = to_chord(chord_rest_at(master, {1, 1}));
    ASSERT_EQ(dd_chord->jianpu_duration_lines().size(), 2u);
    ASSERT_EQ(dd_chord->up_note()->dots().size(), 1u);
    const NoteDotData &dd_dot = dd_chord->up_note()->dots().front();
    const auto &last_line = dd_chord->jianpu_duration_lines().back();
    EXPECT_GT(dd_dot.bbox.translated(dd_dot.effective_pos() + dd_chord->up_note()->pos()).left(),
              last_line.bbox.translated(last_line.pos).right());

    // 3. F# accidental sits left of digit baseline without overlapping previous C digit; dotted rest keeps dot.
    const Note *c_note = to_chord(chord_rest_at(master, {2, 1}))->up_note();
    const Note *fs_note = to_chord(chord_rest_at(master, {9, 4}))->up_note();
    EXPECT_EQ(fs_note->ldata()->jianpu_accidental, "♯");
    EXPECT_LE(fs_note->ldata()->jianpu_accidental_box.right(), fs_note->ldata()->jianpu_digit_baseline.x());
    EXPECT_LE(c_note->page_pos().x() + c_note->ldata()->jianpu_digit_box.right(),
              fs_note->page_pos().x() + fs_note->ldata()->jianpu_accidental_box.left());
    const auto *dotted_rest = to_rest(chord_rest_at(master, {5, 2}));
    ASSERT_EQ(dotted_rest->dot_list().size(), 1u);
    EXPECT_GT(dotted_rest->dot_list().front().effective_pos().x(), dotted_rest->ldata()->jianpu_digit_box.right());

    // 4. Hidden top note moves duration line to lower drawn note; fully hidden note hides all generated marks.
    const auto *partial_hidden = to_chord(chord_rest_at(master, {3, 1}));
    ASSERT_EQ(partial_hidden->jianpu_duration_lines().size(), 1u);
    EXPECT_TRUE(partial_hidden->jianpu_duration_lines().front().visible);
    EXPECT_DOUBLE_EQ(partial_hidden->jianpu_duration_lines().front().pos.y(), partial_hidden->notes().front()->pos().y());
    const auto *all_hidden = to_chord(chord_rest_at(master, {7, 2}));
    ASSERT_EQ(all_hidden->jianpu_duration_lines().size(), 1u);
    EXPECT_FALSE(all_hidden->jianpu_duration_lines().front().visible);
    for (const auto &dot : all_hidden->up_note()->jianpu_octave_dots()) EXPECT_FALSE(dot.visible);
}

TEST(Jianpu, StaffTypeChangesGroupOnlyStaffAndTablatureRelayout) {
    // 1. Mid-score StaffTypeChange switches between Jianpu voice bands and pitched staff lines.
    {
        const auto voices = loia::format("<voice>{}</voice><voice>{}</voice>", chord("whole", 67, 15), chord("whole", 60, 14));
        const auto voices_t =
            loia::format("<voice>{}{}</voice><voice>{}</voice>", four_four, chord("whole", 67, 15), chord("whole", 60, 14));
        const auto change = loia::format("<StaffTypeChange>{}</StaffTypeChange>", pitched_type);
        auto mixed = open_text(jianpu_score(loia::format("<Measure>{}</Measure><Measure>{}{}</Measure>", voices_t, change, voices)));
        ASSERT_TRUE(mixed);
        auto &master = master_of(**mixed);
        render(**mixed);
        ASSERT_TRUE(master.staff(0)->is_jianpu_staff(Fraction(0, 1)));
        ASSERT_FALSE(master.staff(0)->is_jianpu_staff(Fraction(1, 1)));
        const auto y_of = [&](Fraction tick, track_idx_t track) {
            return to_chord(chord_rest_at(master, tick, track))->up_note()->ldata()->pos().y();
        };
        EXPECT_GT(y_of({0, 1}, 1) - y_of({0, 1}, 0), master.style().style_absolute(Sid::JIANPU_VOICE_VERTICAL_DISTANCE));
        EXPECT_LT(y_of({1, 1}, 0), y_of({1, 1}, 1));
    }

    // 2. <StaffType group="jianpu"> without <name>jianpu</name> still lays out as Jianpu.
    {
        auto xml =
            jianpu_score(loia::format("<Measure><voice>{}{}{}</voice></Measure>", four_four, chord("half", 62, 16), chord("half", 62, 16)));
        const auto start = xml.find("<StaffType group=\"jianpu\">");
        const auto end = xml.find("</StaffType>", start) + std::string_view("</StaffType>").size();
        xml.replace(start, end - start, "<StaffType group=\"jianpu\"><lines>0</lines></StaffType>");
        auto document = open_text(xml);
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        EXPECT_TRUE(master.staff(0)->is_jianpu_staff(Fraction(0, 1)));
        render(**document);
        const auto *c = to_chord(chord_rests(master, 0).front());
        EXPECT_EQ(c->stem(), nullptr);
        EXPECT_EQ(c->up_note()->jianpu_digit(), "2");
        EXPECT_EQ(c->jianpu_duration_lines().size(), 1u);
    }

    // 3. Relayout from Jianpu to Tablature drops Jianpu marks cleanly.
    {
        constexpr std::string_view guitar = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff><StaffType group="jianpu"><name>jianpu</name><lines>0</lines></StaffType></Staff>
<Instrument id="classical-guitar"><instrumentId>strings.guitar.nylon</instrumentId>
<StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData>
</Instrument></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>half</durationType><Note><pitch>76</pitch><tpc>18</tpc><string>0</string><fret>12</fret></Note></Chord>
<Rest><durationType>half</durationType></Rest></voice></Measure></Staff></Score></museScore>)";
        auto document = open_text(guitar);
        ASSERT_TRUE(document);
        auto &master = master_of(**document);
        render(**document);
        auto *c = to_chord(chord_rest_at(master, {0, 1}));
        ASSERT_FALSE(c->up_note()->jianpu_octave_dots().empty());
        ASSERT_EQ(c->jianpu_duration_lines().size(), 1u);
        StaffType tab = *StaffType::preset(StaffTypes::TAB_6COMMON);
        tab.set_gen_durations(true);
        tab.set_show_rests(true);
        master.staff(0)->set_staff_type(Fraction(0, 1), tab);
        master.invalidate_layout(Fraction(0, 1), Fraction(-1, 1));
        render(**document);
        EXPECT_TRUE(master.staff(0)->is_tab_staff(Fraction(0, 1)));
        EXPECT_TRUE(c->up_note()->jianpu_octave_dots().empty());
        EXPECT_TRUE(c->jianpu_duration_lines().empty());
    }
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
        EXPECT_EQ(keysig->ldata()->jianpu_label, "3=E♭");
        auto reopened = reopen(**document);
        ASSERT_TRUE(reopened);
        EXPECT_EQ(master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1)), keysig->key_sig_event());
    }
    EXPECT_EQ(keysig->concert_key(), Key(3));
    EXPECT_EQ(keysig->key(), Key(4));
}

TEST(Jianpu, KeyEditsKeepTheScoreKeyMode) {
    auto document = open_text(jianpu_source_with("<KeySig><eid>Z_Z</eid><concertKey>2</concertKey><mode>minor</mode></KeySig>"));
    ASSERT_TRUE(document);
    auto &master = master_of(**document);
    auto *keysig = to_key_sig(master.first_measure()->find_segment(SegmentType::KEY_SIG, Fraction(0, 1))->element(0));
    render(**document);
    ASSERT_EQ(keysig->ldata()->jianpu_label, "6=B");
    const auto id = engine_id(*keysig);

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
        EXPECT_EQ(keysig->ldata()->jianpu_label, label);
        auto reopened = reopen(**document);
        ASSERT_TRUE(reopened);
        EXPECT_EQ(master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1)).mode(), KeyMode::MINOR);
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
    EXPECT_EQ(keysig->ldata()->jianpu_label, "1=D");

    const auto written = keysig_xml(export_mscx(**document));
    EXPECT_EQ(written.find("<jianpuNumbering>"), std::string::npos) << written;
    EXPECT_NE(written.find("<jianpuTonicKey>Eb</jianpuTonicKey>"), std::string::npos) << written;
    EXPECT_NE(written.find("<jianpuTonicMode>phrygian</jianpuTonicMode>"), std::string::npos) << written;
    auto reopened = reopen(**document);
    ASSERT_TRUE(reopened);
    EXPECT_EQ(master_of(**reopened).staff(0)->key_sig_event(Fraction(0, 1)), keysig->key_sig_event());

    const auto edited = (*document)->edit(engrave::Batch{
        .ops = loia::Vec<engrave::Op>::of(engrave::SetProperty{engine_id(*keysig), "jianpuNumbering", engrave::Enum{"custom"}})});
    ASSERT_TRUE(edited) << edited.error().message.c_str();
    render(**document);
    EXPECT_EQ(keysig->ldata()->jianpu_label, "3=E♭");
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
}
