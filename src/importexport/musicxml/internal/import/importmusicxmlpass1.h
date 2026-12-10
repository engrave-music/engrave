/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/engravingerrors.h"
#include "global/serialization/xmlstreamreader.h"
#include "musicxmlpart.h"
#include "musicxmltupletstate.h"

namespace mu::engraving {
struct Fraction;
struct Score;
struct Part;
struct VBox;
} // namespace mu::engraving

namespace mu::iex::musicxml {
struct VoiceOverlapDetector;

//---------------------------------------------------------
//   PageFormat
//---------------------------------------------------------

struct PageFormat {
    engraving::SizeF size;         // automatically initialized (to invalid)
    double printable_width = 5;    // _width - left margin - right margin
    double even_left_margin = 0.2; // values in inch
    double odd_left_margin = 0.2;
    double even_top_margin = 0.2;
    double even_bottom_margin = 0.2;
    double odd_top_margin = 0.2;
    double odd_bottom_margin = 0.2;
    bool twosided = false;
};

typedef loia::Pair<int, int> StartStop;
typedef loia::Vec<StartStop> StartStopList;

//---------------------------------------------------------
//   MusicXmlOctaveShiftDesc
//---------------------------------------------------------

struct MusicXmlOctaveShiftDesc {
    enum class Type : char { UP, DOWN, STOP, NONE };
    Type tp;
    short size;
    engraving::Fraction time;
    short num;

    inline MusicXmlOctaveShiftDesc() : tp(Type::NONE), size(0), num(-1) {}

    inline MusicXmlOctaveShiftDesc(Type input_tp, short input_size, engraving::Fraction tm)
        : tp(input_tp), size(input_size), time(tm), num(-1) {}
};

//---------------------------------------------------------
//   MusicXmlPartGroup
//---------------------------------------------------------

struct MusicXmlPartGroup {
    int span = 0;
    int start = 0;
    engraving::BracketType type = engraving::BracketType::NO_BRACKET;
    bool barline_span = false;
    muse::draw::Color color;
    loia::usize column = 0;
};

using MusicXmlPartGroupList = loia::Vec<MusicXmlPartGroup>;
typedef loia::HashMap<loia::String, engraving::Part *> PartMap;
using MusicXmlPartGroupMap = loia::BTreeMap<int, MusicXmlPartGroup>;

//---------------------------------------------------------
//   CreditWords
//    a single parsed MusicXML credit-words element
//---------------------------------------------------------

struct CreditWords {
    int page = 0;
    loia::String type;
    double default_x = 0.0;
    double default_y = 0.0;
    double font_size = 0.0;
    loia::String justify;
    loia::String h_align;
    loia::String v_align;
    loia::String words;

    inline CreditWords(int p, loia::String tp, double dx, double dy, double fs, loia::String j, loia::String ha, loia::String va,
                       loia::String w) {
        page = p;
        type = tp;
        default_x = dx;
        default_y = dy;
        font_size = fs;
        justify = j;
        h_align = ha;
        v_align = va;
        words = w;
    }
};

typedef loia::Vec<CreditWords *> CreditWordsList;

//---------------------------------------------------------
//   declarations
//---------------------------------------------------------

bool is_likely_credit_text(const loia::String &text, const bool case_insensitive);
bool is_likely_subtitle_text(const loia::String &text, const bool case_insensitive);

//---------------------------------------------------------
//   MusicXmlParserPass1
//---------------------------------------------------------

struct MusicXmlLogger;
struct MusicXmlConfiguration;

struct MusicXmlParserPass1 {
    MusicXmlParserPass1(engraving::Score *score, const MusicXmlConfiguration &configuration, MusicXmlLogger *logger);
    MusicXmlParserPass1(const MusicXmlParserPass1 &) = delete;
    MusicXmlParserPass1 &operator=(const MusicXmlParserPass1 &) = delete;
    ~MusicXmlParserPass1();

    inline const MusicXmlConfiguration *configuration() const { return &configuration_; }

    void init_part_state(const loia::String &part_id);
    engraving::Err parse(loia::Span<const loia::u8> data);
    engraving::Err parse();

    inline loia::String errors() const { return errors_; }

    void score_partwise();
    void identification();
    void credit(CreditWordsList &credits);
    void defaults();
    void page_layout(PageFormat &pf, const double conversion);
    void part_list(MusicXmlPartGroupList &part_group_list);
    void part_group(const int score_parts, MusicXmlPartGroupList &part_group_list, MusicXmlPartGroupMap &part_groups,
                    loia::String &cur_part_group_name);
    void score_part(const loia::String &cur_part_group_name);
    void score_instrument(const loia::String &part_id, const loia::String &cur_part_group_name);
    void set_style(const loia::String &type, const double val);
    void midi_instrument(const loia::String &part_id);
    void part();
    void measure(const loia::String &part_id, const engraving::Fraction c_time, engraving::Fraction &mdur, VoiceOverlapDetector &vod,
                 const int measure_nr);
    void print(const int measure_nr);
    void attributes(const loia::String &part_id, const engraving::Fraction c_time);
    void clef(const loia::String &part_id);
    void time(const engraving::Fraction c_time);
    void transpose(const loia::String &part_id, const engraving::Fraction &tick);
    void divisions();
    void direction(const loia::String &part_id, const engraving::Fraction &c_time);
    void direction_type(const engraving::Fraction c_time, loia::Vec<MusicXmlOctaveShiftDesc> &starts,
                        loia::Vec<MusicXmlOctaveShiftDesc> &stops);
    void handle_octave_shift(const engraving::Fraction &c_time, const loia::String &type, short size, MusicXmlOctaveShiftDesc &desc);
    void notations(MusicXmlStartStop &tuplet_start_stop);
    void note(const loia::String &part_id, const engraving::Fraction &c_time, engraving::Fraction &missing_prev, engraving::Fraction &dura,
              engraving::Fraction &missing_curr, VoiceOverlapDetector &vod, MusicXmlTupletStates &tuplet_states);
    void note_print_spacing_no(engraving::Fraction &dura);
    engraving::Fraction calc_ticks(const int &int_ticks, const int &input_divisions, const muse::XmlStreamReader *xml_reader);

    inline engraving::Fraction calc_ticks(const int &int_ticks) { return calc_ticks(int_ticks, divs_, &e_); }

    void duration(engraving::Fraction &dura, muse::XmlStreamReader &e);

    inline void duration(engraving::Fraction &dura) { duration(dura, e_); }

    void forward(engraving::Fraction &dura);
    void backup(engraving::Fraction &dura);
    void time_modification(engraving::Fraction &time_mod);
    void pitch(int &step, float &alter, int &oct);
    void rest();
    void skip_log_curr_elem();
    bool determine_measure_length(loia::Vec<engraving::Fraction> &ml) const;
    VoiceList get_voice_list(const loia::String &id) const;
    bool determine_staff_move_voice(const loia::String &id, const int mx_staff, const int &mx_voice, int &ms_move, int &ms_track,
                                    int &ms_voice) const;
    int voice_to_int(const loia::String &voice);
    engraving::track_idx_t track_for_part(const loia::String &id) const;
    bool has_part(const loia::String &id) const;

    inline engraving::Part *get_part(const loia::String &id) const { return muse::value(part_map_, id); }

    inline const MusicXmlPart &get_music_xml_part(const loia::String &id) const {
        static const MusicXmlPart empty;
        auto it = parts_.find(id);
        return it != parts_.end() ? it->second : empty;
    }

    inline loia::usize nparts() const { return parts_.size(); }

    inline MusicXmlInstruments get_instruments(const loia::String &id) const { return muse::value(instruments_, id); }

    void set_drumset_default(const loia::String &id, const loia::String &instr_id, const engraving::NoteHeadGroup hg, const int line,
                             const engraving::DirectionV sd);
    MusicXmlInstrList get_instr_list(const loia::String &id) const;
    MusicXmlIntervalList get_intervals(const loia::String &id) const;
    engraving::Fraction get_measure_start(const loia::usize i) const;
    int octave_shift(const loia::String &id, const engraving::staff_idx_t staff, const engraving::Fraction &f) const;

    inline const CreditWordsList &credits() const { return credits_; }

    inline bool has_beaming_info() const { return has_beaming_info_; }

    inline bool is_vocal_staff(const loia::String &part_id) const { return parts_.at(part_id).is_vocal_staff(); }

    inline bool is_percussion_staff(const loia::String &part_id) const { return parts_.at(part_id).is_percussion_staff(); }

    static engraving::VBox *create_and_add_v_box_for_credit_words(engraving::Score *score, engraving::Fraction tick);
    void create_default_header(engraving::Score *const score);
    void create_measures_and_vboxes(engraving::Score *const score, const loia::Vec<engraving::Fraction> &ml,
                                    const loia::Vec<engraving::Fraction> &ms, const loia::HashSet<int> &system_start_measure_nrs,
                                    const loia::HashSet<int> &page_start_measure_nrs, const CreditWordsList &cr_words,
                                    const muse::Size &page_size);

    inline void set_has_inferred_header_text(bool b) { has_inferred_header_text_ = b; }

    inline bool has_inferred_header_text() const { return has_inferred_header_text_; }

    inline int max_diff() const { return max_diff_; }

    inline void insert_adjusted_duration(engraving::Fraction key, engraving::Fraction value) { adjusted_durations_.emplace(key, value); }

    inline loia::BTreeMap<engraving::Fraction, engraving::Fraction> &adjusted_durations() { return adjusted_durations_; }

    inline void insert_seen_denominator(int val) { seen_denominators_.emplace(val); }

    inline MusicXmlExporterSoftware exporter_software() const { return exporter_software_; }

    bool sib_or_dolet() const;
    bool dolet() const;

private:
    // functions
    void add_error(const loia::String &error); // Add an error to be shown in the GUI
    void set_exporter_software(loia::String &exporter);
    void set_exporter_styles();

    // generic pass 1 data
    muse::XmlStreamReader e_;
    MusicXmlExporterSoftware exporter_software_ = MusicXmlExporterSoftware::OTHER; // Software which exported the file
    int divs_ = 0;                                                                 // Current MusicXML divisions value
    loia::SegmentedHashMap<loia::String, MusicXmlPart> parts_;                     // Parts data, mapped on part id
    loia::HashSet<int> system_start_measure_nrs_;                                  // Measure numbers of measures starting a page
    loia::HashSet<int> page_start_measure_nrs_;                                    // Measure numbers of measures starting a page
    loia::Vec<engraving::Fraction> measure_length_;                                // Length of each measure
    loia::Vec<engraving::Fraction> measure_start_;                                 // Start time of each measure
    CreditWordsList credits_;                                                      // All credits collected
    PartMap part_map_;                                                             // TODO merge into MusicXmlPart ??
    loia::SegmentedHashMap<loia::String, MusicXmlInstruments> instruments_;        // instruments for each part, mapped on part id
    engraving::Score *score_ = nullptr;                                            // MuseScore score
    const MusicXmlConfiguration &configuration_;
    MusicXmlLogger *logger_ = nullptr; // Error logger
    loia::String errors_;              // Errors to present to the user
    bool has_beaming_info_ = false;    // Whether the score supports or contains beaming info
    bool has_inferred_header_text_ = false;

    // part specific data (TODO: move to part-specific class)
    engraving::Fraction time_sig_dura_;                         // Measure duration according to last timesig read
    loia::HashMap<int, MusicXmlOctaveShiftDesc> octave_shifts_; // Pending octave-shifts
    muse::Size page_size_;                                      // Page width read from defaults

    const int max_diff_ = 5;                                                      // Duration rounding tick threshold;
    loia::BTreeMap<engraving::Fraction, engraving::Fraction> adjusted_durations_; // Rounded durations
    loia::BTreeSet<int> seen_denominators_;                                       // Denominators seen. Used for rounding errors.
};
} // namespace mu::iex::musicxml
