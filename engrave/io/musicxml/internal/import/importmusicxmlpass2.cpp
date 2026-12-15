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

module;

#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.io.musicxml;

import :common;
import :pass1;
import :pass2;

import loia;
import engrave.base;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.render;
import engrave.score.editing;
import engrave.io.effects;

using namespace engrave::base;
using namespace engrave::score;
using namespace engrave::score::rendering::score;
using namespace engrave::io::musicxml;

namespace engrave::io::musicxml {
using engrave::score::Color;
using engrave::score::Fraction;

//---------------------------------------------------------
//   local defines for debug output
//---------------------------------------------------------

//#define DEBUG_VOICE_MAPPER true

constexpr int max_lyrics = 16;

//---------------------------------------------------------
//   function declarations
//---------------------------------------------------------

static void add_tie(const Notation &notation, Note *note, const track_idx_t track, MusicXmlTieMap &tie,
                    loia::Vec<Note *> &unstarted_tie_notes, loia::Vec<Note *> &unended_tie_notes, MusicXmlLogger *logger,
                    const XmlStreamReader *const xmlreader, bool import_layout);

//---------------------------------------------------------
//   support enums / structs / classes
//---------------------------------------------------------

//---------------------------------------------------------
//   MusicXmlTupletDesc
//---------------------------------------------------------

MusicXmlTupletDesc::MusicXmlTupletDesc()
    : type(MusicXmlStartStop::NONE), direction(DirectionV::AUTO), bracket(TupletBracketType::AUTO_BRACKET),
      shownumber(TupletNumberType::SHOW_NUMBER) {
    // nothing
}

//---------------------------------------------------------
//   MusicXmlLyricsExtend
//---------------------------------------------------------

//---------------------------------------------------------
//   init
//---------------------------------------------------------

void MusicXmlLyricsExtend::init() { lyrics_.clear(); }

//---------------------------------------------------------
//   addLyric
//---------------------------------------------------------

// add a single lyric to be extended later
// called when lyric with "extend" or "extend type=start" is found

void MusicXmlLyricsExtend::add_lyric(Lyrics *const lyric) { lyrics_.insert(lyric); }

//---------------------------------------------------------
//   lastChordTicks
//---------------------------------------------------------

// find the duration of the chord starting at or after s and ending at tick

static Fraction last_chord_ticks(const Segment *s, const Fraction &tick, const track_idx_t track) {
    while (s && s->tick() < tick) {
        for (EngravingItem *el : s->elist()) {
            if (el && el->is_chord_rest() && el->track() == track) {
                ChordRest *cr = to_chord_rest(el);
                if (cr->tick() + cr->actual_ticks() == tick) {
                    return cr->actual_ticks();
                }
            }
        }
        s = s->next_cr(engrave::base::nidx, true);
    }
    return Fraction(0, 1);
}

static bool spanner_exists(const loia::Vec<MusicXmlSpannerDesc> &spanners, int number, engrave::score::ElementType element_type) {
    for (const MusicXmlSpannerDesc &desc : spanners) {
        if (desc.nr == number && desc.tp == element_type) {
            return true;
        }
    }

    return false;
}

//---------------------------------------------------------
//   setExtend
//---------------------------------------------------------

// set extend for lyric no in *staff* to end at tick
// called when lyric (with or without "extend") or note with "extend type=stop" is found
// // note that no == -1 means all lyrics in this *track*

void MusicXmlLyricsExtend::set_extend(const int verse, const track_idx_t track, const Fraction &tick,
                                      const Lyrics *prev_added_lyrics = nullptr) {
    loia::Vec<Lyrics *> list;
    for (Lyrics *l : lyrics_) {
        const ChordRest *par = l->chord_rest();
        if (par) {
            // no = -1: stop all extends on this track
            // otherwise, stop all extends in the stave with the same no and placement
            if ((verse == -1 && par->track() == track) || (l->verse() == verse && track2staff(par->track()) == track2staff(track) &&
                                                           prev_added_lyrics && prev_added_lyrics->placement() == l->placement())) {
                Fraction lct = last_chord_ticks(l->segment(), tick, track);
                if (lct > Fraction(0, 1)) {
                    // set lyric tick to the total length from the lyric note
                    // plus all notes covered by the melisma minus the last note length
                    l->set_ticks(tick - par->tick() - lct);
                }
                list.push_back(l);
            }
        }
    }
    // cleanup
    for (Lyrics *l : list) {
        engrave::base::remove(lyrics_, l);
    }
}

//---------------------------------------------------------
//   MusicXmlStepAltOct2Pitch
//---------------------------------------------------------

/**
 Convert MusicXML \a step (0=C, 1=D, etc.) / \a alter / \a octave to midi pitch.
 Note: same code is in pass 1 and in pass 2.
 TODO: combine
 */

static int music_xml_step_alt_oct2_pitch(int step, int alter, int octave) {
    //                       c  d  e  f  g  a   b
    static int table[7] = {0, 2, 4, 5, 7, 9, 11};
    if (step < 0 || step > 6) {
        LOGD("MusicXmlStepAltOct2Pitch: illegal step %d", step);
        return -1;
    }
    int pitch = table[step] + alter + (octave + 1) * 12;

    if (!pitch_is_valid(pitch)) {
        pitch = -1;
    }

    return pitch;
}

//---------------------------------------------------------
//   xmlSetPitch
//---------------------------------------------------------

/**
 Convert MusicXML \a step / \a alter / \a octave to midi pitch,
 set pitch and tpc.
 Note that n's staff and track have not been set yet
 */

static void xml_set_pitch(Note *n, int step, int alter, double tuning, int octave, const int octave_shift, const Instrument *const instr) {
    //LOGD("xmlSetPitch(n=%p, step=%d, alter=%d, octave=%d, octaveShift=%d)",
    //       n, step, alter, octave, octaveShift);

    if (step < 0 || step >= ::engrave::score::step_delta_octave) {
        step = 0;
    }
    alter = loia::clamp(alter, int(AccidentalVal::MIN), int(AccidentalVal::MAX));

    //const Staff* staff = n->score()->staff(track / VOICES);
    //const Instrument* instr = staff->part()->instr();

    const Interval intval = instr->transpose();

    //LOGD("  staff=%p instr=%p dia=%d chro=%d",
    //       staff, instr, static_cast<int>(intval.diatonic), static_cast<int>(intval.chromatic));

    int pitch = music_xml_step_alt_oct2_pitch(step, alter, octave);
    pitch += intval.chromatic;  // assume not in concert pitch
    pitch += 12 * octave_shift; // correct for octave shift
    // ensure sane values
    pitch = loia::clamp(pitch, 0, 127);

    int tpc2 = step2tpc(step, AccidentalVal(alter));
    int tpc1 = Transpose::transpose_tpc(tpc2, intval, true);
    n->set_pitch(pitch, tpc1, tpc2);
    n->set_tuning(tuning);
    //LOGD("  pitch=%d tpc1=%d tpc2=%d", n->pitch(), n->tpc1(), n->tpc2());
}

//---------------------------------------------------------
//   fillGap
//---------------------------------------------------------

/**
 Fill one gap (tstart - tend) in this track in this measure with rest(s).
 */

static void fill_gap(Measure *measure, track_idx_t track, const Fraction &tstart, const Fraction &tend) {
    Fraction ctick = tstart;
    Fraction rest_len = tend - tstart;
    // LOGD("\nfillGIFV     fillGap(measure %p track %d tstart %d tend %d) restLen %d len",
    //        measure, track, tstart, tend, restLen);
    // note: as Constants::division (#ticks in a quarter note) equals 480
    // Constants::division / 64 (#ticks in a 256th note) equals 7.5 but is rounded down to 7
    while (rest_len > Fraction(1, 256)) {
        Fraction len = rest_len;
        TDuration d(DurationType::V_INVALID);
        if (measure->ticks() == rest_len) {
            d.set_type(DurationType::V_MEASURE);
        } else {
            d.set_val(len.ticks());
        }
        Segment *s = measure->get_segment(SegmentType::CHORD_REST, tstart);
        Rest *rest = Factory::create_rest(s, d);
        rest->set_ticks(len);
        rest->set_track(track);
        rest->set_visible(false);
        s->add(rest);
        len = rest->global_ticks();
        // LOGD(" %d", len);
        ctick += len;
        rest_len -= len;
    }
}

//---------------------------------------------------------
//   fillGapsInFirstVoices
//---------------------------------------------------------

/**
 Fill gaps in first voice of every staff in this measure for this part with rest(s).
 */

static void fill_gaps_in_first_voices(Measure *measure, Part *part) {
    IF_ASSERT_FAILED(measure) { return; }
    IF_ASSERT_FAILED(part) { return; }

    Fraction meas_tick = measure->tick();
    Fraction meas_len = measure->ticks();
    Fraction next_meas_tick = meas_tick + meas_len;
    staff_idx_t staff_idx = part->score()->staff_idx(part);
    /*
     LOGD("fillGIFV measure %p part %p idx %d nstaves %d tick %d - %d (len %d)",
     measure, part, staffIdx, part->nstaves(),
     measTick, nextMeasTick, measLen);
     */
    for (staff_idx_t st = 0; st < part->nstaves(); ++st) {
        track_idx_t track = (staff_idx + st) * ::engrave::score::voices;
        Fraction end_of_last_cr = meas_tick;
        for (Segment *s = measure->first(); s; s = s->next()) {
            // LOGD("fillGIFV   segment %p tp %s", s, s->subTypeName());
            EngravingItem *el = s->element(track);
            if (el) {
                // LOGD(" el[%d] %p", track, el);
                if (s->is_chord_rest_type()) {
                    ChordRest *cr = to_chord_rest(el);
                    Fraction cr_tick = cr->tick();
                    Fraction cr_len = cr->global_ticks();
                    Fraction next_cr_tick = cr_tick + cr_len;
                    /*
                     LOGD(" chord/rest tick %d - %d (len %d)",
                     crTick, nextCrTick, crLen);
                     */
                    if (cr_tick > end_of_last_cr) {
                        /*
                         LOGD(" GAP: track %d tick %d - %d",
                         track, endOfLastCR, crTick);
                         */
                        fill_gap(measure, track, end_of_last_cr, cr_tick);
                    }
                    end_of_last_cr = next_cr_tick;
                }
            }
        }
        if (next_meas_tick > end_of_last_cr) {
            /*
             LOGD("fillGIFV   measure end GAP: track %d tick %d - %d",
             track, endOfLastCR, nextMeasTick);
             */
            fill_gap(measure, track, end_of_last_cr, next_meas_tick);
        }
    }
}

//---------------------------------------------------------
//   hasDrumset
//---------------------------------------------------------

/**
 Determine if \a instruments contains a valid drumset.
 This is the case if any instrument has a midi-unpitched element.
 */

static bool has_drumset(const MusicXmlInstruments &instruments) {
    bool res = false;
    for (const auto &p : instruments) {
        // debug: dump the instruments
        //LOGD("instrument: %s %s", ii.key().c_str(), ii.value().to_string().c_str());
        // find valid unpitched values
        int unpitched = p.second.unpitched;
        if (0 <= unpitched && unpitched <= 127) {
            res = true;
        }
    }

    /*
    for (const auto& instr : instruments) {
          // MusicXML elements instrument-name, midi-program, instrument-sound, virtual-library, virtual-name
          // in a shell script use "mscore ... 2>&1 | grep GREP_ME | cut -d' ' -f3-" to extract
          LOGD("GREP_ME '%s',%d,'%s','%s','%s'",
                 instr.name.c_str(),
                 instr.midiProgram + 1,
                 instr.sound.c_str(),
                 instr.virtLib.c_str(),
                 instr.virtName.c_str()
                 );
          }
     */

    return res;
}

//---------------------------------------------------------
//   initDrumset
//---------------------------------------------------------

/**
 Initialize drumset \a drumset.
 */

// first determine if the part contains a drumset
// (this is assumed if any instrument has a valid midi-unpitched element,
// which stored in the MusicXmlInstrument pitch field)
// then if the part contains a drumset, Drumset drumset is initialized

static void init_drumset(Drumset *drumset, const MusicXmlInstruments &instruments) {
    drumset->clear();

    for (const auto &ii : instruments) {
        // debug: also dump the drumset for this part
        //LOGD("initDrumset: instrument: %s %s", ii.key().c_str(), ii.value().to_string().c_str());
        int unpitched = ii.second.unpitched;
        if (0 <= unpitched && unpitched <= 127) {
            drumset->drum(ii.second.unpitched) =
                DrumInstrument(ii.second.name, ii.second.notehead, ii.second.line, ii.second.stem_direction);
        }
    }
}

//---------------------------------------------------------
//   setStaffTypePercussion
//---------------------------------------------------------

/**
 Set staff type to percussion
 */

static void set_staff_type_percussion(Part *part, Drumset *drumset) {
    for (staff_idx_t j = 0; j < part->nstaves(); ++j) {
        if (part->staff(j)->lines(Fraction(0, 1)) == 5 && !part->staff(j)->is_drum_staff(Fraction(0, 1))) {
            part->staff(j)->set_staff_type(Fraction(0, 1), *StaffType::preset(StaffTypes::PERC_DEFAULT));
        }
    }
    // set drumset for instrument
    part->instrument()->set_drumset(drumset);
    part->instrument()->channel(0)->set_bank(128);
}

struct TranspositionSpan {
    loia::usize start;
    loia::usize end;
    loia::StrView pitch;
};

static loia::Optional<TranspositionSpan> find_transposition(const loia::String &name, loia::usize from, bool accidental_required) {
    for (loia::usize cursor = from; cursor < name.size();) {
        const auto step = engrave::base::text_ops::decode_at(name, cursor);
        cursor += step.len;
        const bool space_before = engrave::base::text_ops::is_musicxml_space(step.cp);
        if (!space_before && step.pos != 0) {
            continue;
        }
        const loia::usize pitch = space_before ? cursor : step.pos;
        if (pitch == name.size() || name[pitch] < 'A' || name[pitch] > 'F') {
            continue;
        }
        loia::usize end = pitch + 1;
        const auto accidental = engrave::base::text_ops::decode_at(name, end);
        if (accidental.cp == U'b' || accidental.cp == U'#' || (accidental_required && accidental.cp == U'¯')) {
            end += accidental.len;
        } else if (accidental_required) {
            continue;
        }
        const loia::usize space = engrave::base::text_ops::consume_musicxml_space(name.view().substr(end));
        if (end == name.size() || space != 0) {
            return TranspositionSpan{step.pos, end + space, name.view().substr(pitch, end - pitch)};
        }
    }
    return loia::nullopt;
}

loia::Pair<loia::String, loia::String> process_instr_name(const loia::String &name) {
    loia::String normalized = name;
    engrave::base::text_ops::replace_in_place(normalized, "♭", "b");
    engrave::base::text_ops::replace_in_place(normalized, "♯", "#");
    engrave::base::text_ops::replace_in_place(normalized, "Sax", "Saxophone");
    engrave::base::text_ops::replace_in_place(normalized, "Bari", "Baritone");

    loia::String trait;
    loia::String without_pitch;
    loia::usize copied = 0;
    while (const auto match = find_transposition(normalized, copied, false)) {
        if (trait.empty()) {
            trait = convert_pitch_string_flats_and_sharps_to_unicode(loia::String(match->pitch));
        }
        without_pitch += engrave::base::text_ops::mid(normalized, copied, match->start - copied);
        copied = match->end;
    }
    without_pitch += engrave::base::text_ops::mid(normalized, copied);

    loia::String cleaned;
    const auto view = without_pitch.view();
    for (loia::usize i = 0; i < view.size();) {
        const auto step = engrave::base::text_ops::decode_at(without_pitch, i);
        if (engrave::base::text_ops::is_musicxml_space(step.cp) && view.substr(i + step.len).starts_with("in")) {
            i += step.len + 2;
        } else if (view[i] == '/') {
            i = view.find_first_of("\r\n", i).value_or(view.size());
        } else if (view[i] == '.') {
            ++i;
        } else {
            const loia::usize digit = i + (view[i] == '(');
            if (digit == view.size() || !engrave::base::text_ops::is_unicode_digit(static_cast<unsigned char>(view[digit]))) {
                engrave::base::text_ops::append_char(cleaned, step.cp);
                i += step.len;
                continue;
            }
            i = digit + 1;
            if (i < view.size() && view[i] == ',') {
                ++i;
                i += engrave::base::text_ops::consume_musicxml_space(view.substr(i));
            }
            if (i < view.size() && view[i] == ')') {
                ++i;
            }
        }
    }
    return {loia::move(cleaned), loia::move(trait)};
}

//---------------------------------------------------------
//   createInstrument
//---------------------------------------------------------

/**
 Create an Instrument based on the information in \a mxmlInstr.
 */

static Instrument create_instrument(const MusicXmlInstrument &mxml_instr, const Interval interval) {
    // The interval may not match the instrument's default traitName.
    const auto &[track_name, trait_name] = process_instr_name(mxml_instr.name);
    Trait trait;
    trait.name = trait_name;

    // Initialize instrument with data from MusicXML.
    Instrument instr;
    InstrChannel *channel = instr.channel(0);
    instr.set_music_xml_id(mxml_instr.sound);
    instr.set_track_name(track_name);
    instr.set_long_name(track_name);
    instr.set_short_name(track_name);
    instr.set_trait(trait);
    instr.set_transpose(interval);
    channel->set_bank(0);
    channel->set_program(mxml_instr.midi_program);

    // Is it similar to one of our built-in instruments?
    if (const InstrumentTemplate *templ = combined_template_search(instr)) {
        instr = Instrument::from_template(templ); // Re-initialize with built-in data.
        channel = instr.channel(0);
    } else {
        // set articulations to default (global articulations)
        instr.set_articulation(instrument_catalog().articulations);
        // set default program
        channel->set_program(mxml_instr.midi_program < 0 ? 0 : mxml_instr.midi_program);
    }

    // (Re-)apply values from MusicXML.
    instr.set_track_name(mxml_instr.name);
    instr.set_transpose(interval);
    channel->set_pan(mxml_instr.midi_pan);
    channel->set_volume(mxml_instr.midi_volume);

    return instr;
}

//---------------------------------------------------------
//   updatePartWithInstrument
//---------------------------------------------------------

static void update_part_with_instrument(Part *const part, const MusicXmlInstrument &mxml_instr, const Interval interval,
                                        const bool has_drumset = false) {
    Instrument instr = create_instrument(mxml_instr, interval);
    if (has_drumset) {
        instr.channel(0)->set_bank(128);
    }
    part->set_instrument(instr);
    if (mxml_instr.midi_channel >= 0) {
        part->set_midi_channel(mxml_instr.midi_channel, mxml_instr.midi_port);
    }
    // note: setMidiProgram() does more than simply setting the MIDI program
    if (mxml_instr.midi_program >= 0) {
        part->set_midi_program(mxml_instr.midi_program);
    }
}

//---------------------------------------------------------
//   createInstrumentChange
//---------------------------------------------------------

/**
 Create an InstrumentChange based on the information in \a mxmlInstr.
 */

static InstrumentChange *create_instrument_change(Score *score, const MusicXmlInstrument &mxml_instr, const Interval interval,
                                                  const track_idx_t track, const Instrument *cur_instr) {
    const Instrument instr = create_instrument(mxml_instr, interval);

    if (cur_instr->id() == instr.id() && instr.long_name() == cur_instr->long_name() && instr.short_name() == cur_instr->short_name()) {
        return nullptr;
    }

    InstrumentChange *instr_change = Factory::create_instrument_change(score->dummy(), instr);
    instr_change->set_track(track);

    // for text use instrument name (if known) else use "Instrument change"
    const loia::String text = mxml_instr.name;
    instr_change->set_xml_text(text.empty() ? loia::String("Instrument change") : text);
    instr_change->set_visible(false);

    return instr_change;
}

//---------------------------------------------------------
//   updatePartWithInstrumentChange
//---------------------------------------------------------

static void update_part_with_instrument_change(Part *const part, const MusicXmlInstrument &mxml_instr, const Interval interval,
                                               Segment *const segment, const track_idx_t track, const Fraction tick) {
    const Instrument *cur_instr = part->instrument(tick);
    InstrumentChange *const ic = create_instrument_change(part->score(), mxml_instr, interval, track, cur_instr);

    if (!ic) {
        return;
    }

    segment->add(ic); // note: includes part::setInstrument(instr);

    // setMidiChannel() depends on setInstrument() already been done
    if (mxml_instr.midi_channel >= 0) {
        part->set_midi_channel(mxml_instr.midi_channel, mxml_instr.midi_port, tick);
    }
}

static void set_percussion_instrument(MusicXmlInstrument &mxml_instr, const loia::String &part_name) {
    // If there are multiple unpitched instruments we should set the part's instrument to drumkit or percussion
    if (engrave::base::text_ops::contains_ignore_case(part_name, "drumset") ||
        engrave::base::text_ops::contains_ignore_case(part_name, "drumkit")) {
        mxml_instr = MusicXmlInstrument();
        mxml_instr.name = "Drum Kit";
    } else if (engrave::base::text_ops::contains_ignore_case(part_name, "percussion")) {
        mxml_instr = MusicXmlInstrument();
        mxml_instr.name = "Percussion";
        mxml_instr.sound = "drum.group.set";
    }
}

//---------------------------------------------------------
//   setPartInstruments
//---------------------------------------------------------

/**
 Set instruments for Part \a part
 Note:
 - MusicXmlInstrList: which instrument plays when
 - MusicXmlInstruments: instrument details from score-part and part
 */

static void set_part_instruments(MusicXmlLogger *logger, const XmlStreamReader *xmlreader, Part *part, const loia::String &part_id,
                                 const Score *score, const MusicXmlInstrList &instr_list, const MusicXmlIntervalList &interv_list,
                                 const MusicXmlInstruments &instruments, const loia::String &part_name) {
    if (instruments.empty()) {
        // no instrument details found, create a default instrument
        //LOGD("no instrument details");
        update_part_with_instrument(part, {}, interv_list.interval({0, 1}));
        return;
    }

    if (has_drumset(instruments)) {
        // do not create multiple instruments for a drum part
        //LOGD("hasDrumset");
        MusicXmlInstrument mxml_instr = instruments.begin()->second;
        if (instruments.size() > 1) {
            set_percussion_instrument(mxml_instr, part_name);
        }
        update_part_with_instrument(part, mxml_instr, {}, true);
        return;
    }

    if (instr_list.empty()) {
        // instrument details found, but no instrument ids found
        // -> only a single instrument is playing in the part
        //LOGD("single instrument");
        MusicXmlInstrument mxml_instr = instruments.begin()->second;
        update_part_with_instrument(part, mxml_instr, interv_list.interval({0, 1}));
        return;
    }

    // either a single instrument is playing, or forwards / rests resulted in gaps in the instrument map
    // (and thus multiple entries)
    //LOGD("possibly multiple instruments");
    loia::String prev_instr_id;
    for (auto it = instr_list.cbegin(); it != instr_list.cend(); ++it) {
        Fraction tick = (*it).first;
        if (it == instr_list.cbegin()) {
            prev_instr_id = (*it).second; // first instrument id
            MusicXmlInstrument mxml_instr = engrave::base::value(instruments, prev_instr_id);
            update_part_with_instrument(part, mxml_instr, interv_list.interval(tick));
        } else {
            loia::String instr_id = (*it).second;
            bool must_insert = instr_id != prev_instr_id;
            /*
             LOGD("tick %s previd %s id %s mustInsert %d",
             tick.print().c_str(),
             prevInstrId.c_str(),
             instrId.c_str(),
             mustInsert);
             */
            if (must_insert) {
                const staff_idx_t staff = score->staff_idx(part);
                const track_idx_t track = staff * ::engrave::score::voices;
                //LOGD("instrument change: tick %s (%d) track %d instr '%s'",
                //       tick.print().c_str(), tick.ticks(), track, instrId.c_str());

                Measure *const m = score->tick2measure(tick);
                Segment *const segment = m->get_segment(SegmentType::CHORD_REST, tick);

                if (!segment) {
                    logger->log_error(engrave::base::text_ops::arg("segment for instrument change at tick %1 not found", tick.ticks()),
                                      xmlreader);
                } else if (!engrave::base::contains(instruments, instr_id)) {
                    logger->log_error(engrave::base::text_ops::arg("changed instrument '%1' at tick %2 not found in part '%3'", instr_id,
                                                                   tick.ticks(), part_id),
                                      xmlreader);
                } else {
                    MusicXmlInstrument mxml_instr = engrave::base::value(instruments, instr_id);
                    update_part_with_instrument_change(part, mxml_instr, interv_list.interval(tick), segment, track, tick);
                }
            }
            prev_instr_id = instr_id;
        }
    }
}

//---------------------------------------------------------
//   text2syms
//---------------------------------------------------------

/**
 Convert SMuFL code points to MuseScore <sym>...</sym> notation.
 When \p isDolet is true (i.e. the file was produced by Dolet and the text comes
 from a MusicXML \c \<words\> or \c \<rehearsal\> element), every occurrence of \c $
 or \c Ø within the text is treated as a Dolet-plugin segno/coda shorthand and replaced
 with the corresponding SMuFL symbol — including when embedded in longer strings such as
 "Dal $ al Ø" or "To Ø".  In all other contexts (non-Dolet files, or lyric text) the
 characters are preserved as-is.
 */
namespace xmlpass2 {
static loia::String text2syms(const loia::String &t, const EngravingFontsProvider &fonts, bool is_dolet = false) {
    EngravingFontPtr sf = fonts.fallback_font();
    loia::HashMap<loia::String, SymId> map;
    loia::usize max_string_size = 0; // maximum string size found

    for (int i = int(SymId::NO_SYM); i < int(SymId::LAST_SYM); ++i) {
        SymId id((SymId(i)));
        loia::String string = sf->to_string(id);
        // insert all syms except space to prevent matching all regular spaces
        if (id != SymId::SPACE) {
            map.emplace(string, id);
        }
        if (string.size() > max_string_size) {
            max_string_size = string.size();
        }
    }

    if (is_dolet) {
        map.emplace("$", SymId::SEGNO);
        map.emplace("Ø", SymId::CODA);
    }

    // then look for matches
    loia::String in = t;
    loia::String res;

    while (!in.empty()) {
        // try to find the largest match possible
        int max_match = int(loia::min(in.size(), max_string_size));
        loia::StrView sym;
        while (max_match > 0) {
            loia::String to_be_matched(engrave::base::text_ops::left(in, max_match));
            if (engrave::base::contains(map, to_be_matched)) {
                sym = SymNames::name_for_sym_id(map.at(to_be_matched));
                break;
            }
            max_match--;
        }
        if (max_match > 0) {
            // found a match, add sym to res and remove match from string in
            res += "<sym>";
            res += engrave::base::text_ops::from_ascii(sym);
            res += "</sym>";
            engrave::base::text_ops::remove_range(in, 0, max_match);
        } else {
            const loia::usize length = engrave::base::text_ops::decode_at(in, 0).len;
            res += engrave::base::text_ops::left(in, length);
            engrave::base::text_ops::remove_range(in, 0, length);
        }
    }

    return res;
}
} // namespace xmlpass2

//---------------------------------------------------------
//   nextPartOfFormattedString
//---------------------------------------------------------

// TODO: probably should be shared between pass 1 and 2

namespace xmlpass2 {
static loia::String next_part_of_formatted_string(XmlStreamReader &e, const MusicXmlConfiguration &configuration,
                                                  const EngravingFontsProvider &fonts, bool is_dolet = false) {
    //loia::String lang = e.attribute("xml:lang", "it");
    loia::String font_weight = e.attribute("font-weight");
    loia::String font_size = e.attribute("font-size");
    loia::String font_style = e.attribute("font-style");
    loia::String underline = e.attribute("underline");
    loia::String strike = e.attribute("line-through");
    loia::String font_family = e.attribute("font-family");
    // TODO: color, enclosure, yoffset in only part of the text, ...

    // The XML reader has already resolved character references. A literal
    // "&#65;" here came from "&amp;#65;" and must survive as authored text.
    loia::String txt = e.read_text();
    loia::String syms = xmlpass2::text2syms(txt, fonts, is_dolet);

    loia::String importedtext;

    if (!font_size.empty()) {
        bool ok = true;
        float size = engrave::base::text_ops::to_float(font_size, &ok);
        if (ok) {
            importedtext += engrave::base::text_ops::arg("<font size=\"%1\"/>", size);
        }
    }

    bool need_use_default_font = configuration.need_use_default_font();
    if (!font_family.empty() && txt == syms && !need_use_default_font) {
        // add font family only if no <sym> replacement made
        importedtext += engrave::base::text_ops::arg("<font face=\"%1\"/>", font_family);
    }
    if (font_weight == "bold") {
        importedtext += "<b>";
    }
    if (font_style == "italic") {
        importedtext += "<i>";
    }
    if (!underline.empty()) {
        bool ok = true;
        int lines = engrave::base::text_ops::to_int(underline, &ok);
        if (ok && (lines > 0)) { // 1, 2, or 3 underlines are imported as single underline
            importedtext += "<u>";
        } else {
            underline.clear();
        }
    }
    if (!strike.empty()) {
        bool ok = true;
        int lines = engrave::base::text_ops::to_int(strike, &ok);
        if (ok && (lines > 0)) { // 1, 2, or 3 strikes are imported as single strike
            importedtext += "<s>";
        } else {
            strike.clear();
        }
    }
    if (txt == syms) {
        engrave::base::text_ops::remove_all(txt, "\r"); // convert Windows line break \r\n -> \n
        importedtext += engrave::base::text_ops::xml_escape(txt);
    } else {
        // <sym> replacement made, should be no need for line break or other conversions
        importedtext += syms;
    }
    if (!strike.empty()) {
        importedtext += "</s>";
    }
    if (!underline.empty()) {
        importedtext += "</u>";
    }
    if (font_style == "italic") {
        importedtext += "</i>";
    }
    if (font_weight == "bold") {
        importedtext += "</b>";
    }
    //LOGD("importedtext '%s'", importedtext.c_str());
    return importedtext;
}
} // namespace xmlpass2

//---------------------------------------------------------
//   colorItem
//---------------------------------------------------------

static void color_item(EngravingItem *item, const Color color) {
    if (color.is_valid()) {
        item->set_property(Pid::COLOR, color);
        item->set_property_flags(Pid::COLOR, PropertyFlags::UNSTYLED);
    }
}

// Convert a MusicXML percentage without a locale change or an unsafe cast.
static int music_xml_dynamic_velocity(const loia::String &value, int minimum, int fallback) {
    const loia::StrView text = value.view();
    const auto is_xml_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    const char *first = text.data();
    const char *last = first + text.size();
    while (first != last && is_xml_space(*first)) ++first;
    while (first != last && is_xml_space(*(last - 1))) --last;
    if (first == last) return fallback;
    // Floating-point from_chars accepts a minus sign, but not a leading plus.
    if (*first == '+') {
        if (++first == last || *first == '+' || *first == '-') return fallback;
    }

    const auto parsed = loia::from_chars<double>(loia::StrView(first, static_cast<loia::usize>(last - first)));
    if (!parsed) {
        if (parsed.error() == loia::ParseNumError::Underflow) return minimum;
        if (parsed.error() == loia::ParseNumError::Overflow) return *first == '-' ? minimum : 127;
        return fallback;
    }
    const double percent = *parsed;
    if (percent <= minimum / 0.9) return minimum;
    if (percent >= 127.0 / 0.9) return 127;
    return static_cast<int>(loia::round(percent * 0.9));
}

// readText() keeps only the last character token. Accumulate the tokens
// locally for other-dynamics (including CDATA/comments); never interpret input
// text as TextBase markup. Nested elements are outside MusicXML simple content.
static loia::String read_dynamics_text(XmlStreamReader &e) {
    loia::String text;
    while (!e.at_end()) {
        e.read_next();
        if (e.is_end_element()) {
            break;
        }
        if (e.is_characters()) {
            text += e.text();
        } else if (e.is_start_element()) {
            e.skip_current_element();
        }
    }
    return text;
}

static loia::String dynamic_letters_to_xml(const loia::String &text) {
    loia::String result;
    for (loia::usize i = 0; i < text.size(); ++i) {
        switch (static_cast<unsigned char>(text[i])) {
            case 'p': result += "<sym>dynamicPiano</sym>"; break;
            case 'm': result += "<sym>dynamicMezzo</sym>"; break;
            case 'f': result += "<sym>dynamicForte</sym>"; break;
            case 'r': result += "<sym>dynamicRinforzando</sym>"; break;
            case 's': result += "<sym>dynamicSforzando</sym>"; break;
            case 'z': result += "<sym>dynamicZ</sym>"; break;
            case 'n': result += "<sym>dynamicNiente</sym>"; break;
            default: return {};
        }
    }
    return result;
}

// Protect literal tag-like spans and the contents of matched pairs from the
// dynamic classifier, while allowing ordinary text between spans to classify.
static void append_dynamic_literal(MusicXmlDynamic &result, const loia::String &value) {
    loia::Vec<loia::Pair<loia::usize, loia::usize>> spans;
    loia::Vec<loia::Pair<loia::String, loia::usize>> open_tags;
    loia::usize scan = 0;
    while (scan < value.size()) {
        const auto begin = value.find('<', scan);
        const auto end = begin ? value.find('>', *begin + 1) : loia::nullopt;
        if (!end) {
            break;
        }
        spans.emplace_back(*begin, *end + 1);
        loia::usize name_begin = *begin + 1;
        const bool closing = name_begin < *end && value[name_begin] == '/';
        if (closing) {
            ++name_begin;
        }
        loia::usize name_end = name_begin;
        while (name_end < *end) {
            const unsigned char c = static_cast<unsigned char>(value[name_end]);
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ':')) {
                break;
            }
            ++name_end;
        }
        if (name_end > name_begin) {
            const loia::String name(engrave::base::text_ops::mid(value, name_begin, name_end - name_begin));
            if (closing && !open_tags.empty() && open_tags.back().first == name) {
                spans.emplace_back(open_tags.back().second, *end + 1);
                open_tags.pop_back();
            } else if (!closing && value[*end - 1] != '/') {
                open_tags.emplace_back(name, *begin);
            }
        }
        scan = *end + 1;
    }
    loia::sort(spans.begin(), spans.end());
    loia::Vec<loia::Pair<loia::usize, loia::usize>> merged;
    for (const auto &span : spans) {
        if (!merged.empty() && span.first <= merged.back().second) {
            merged.back().second = loia::max(merged.back().second, span.second);
        } else {
            merged.push_back(span);
        }
    }
    loia::usize cursor = 0;
    for (const auto &[begin, end] : merged) {
        result.text += TextBase::plain_to_xml_text(loia::String(engrave::base::text_ops::mid(value, cursor, begin - cursor)));
        const loia::String literal = TextBase::plain_to_xml_text(loia::String(engrave::base::text_ops::mid(value, begin, end - begin)));
        result.protected_literal_ranges.emplace_back(result.text.size(), literal.size());
        result.text += literal;
        cursor = end;
    }
    result.text += TextBase::plain_to_xml_text(loia::String(engrave::base::text_ops::mid(value, cursor)));
}

// Keep literal text distinct from markup generated from the symbol table.
static MusicXmlDynamic parse_dynamics_container(XmlStreamReader &e, MusicXmlLogger *logger) {
    MusicXmlDynamic result;
    result.color = Color::from_string(e.attribute("color"));
    result.placement = e.attribute("placement");
    result.enclosure = e.attribute("enclosure");
    while (e.read_next_start_element()) {
        if (e.name() == "other-dynamics") {
            const loia::String smufl = e.attribute("smufl");
            const loia::String value = read_dynamics_text(e);
            const SymId id = SymNames::sym_id_by_name(smufl);
            // sym_id_by_name(loia::String) converts to ASCII and then uses a C string.
            // Require an exact round trip to reject lossy/truncated names too.
            const loia::String canonical =
                id == SymId::NO_SYM ? loia::String() : engrave::base::text_ops::from_ascii(SymNames::name_for_sym_id(id));
            // The generated standard block ends before engine/font extensions.
            if (!smufl.empty() && id != SymId::NO_SYM && id < SymId::NOTEHEAD_DOUBLE_WHOLE_ALT && canonical == smufl) {
                result.text += "<sym>" + canonical + "</sym>";
            } else {
                if (!smufl.empty() && logger) {
                    logger->log_error(engrave::base::text_ops::arg("Unsupported dynamics SMuFL name '%1'; using literal text", smufl), &e);
                }
                const loia::String symbols = dynamic_letters_to_xml(value);
                if (smufl.empty() && !symbols.empty()) {
                    result.text += symbols;
                } else {
                    append_dynamic_literal(result, value);
                }
            }
        } else {
            const loia::String name = engrave::base::text_ops::from_ascii(e.name());
            const loia::String symbols = dynamic_letters_to_xml(name);
            // Upstream retains unrecognized tag names as literal dynamics text.
            result.text += symbols.empty() ? TextBase::plain_to_xml_text(name) : symbols;
            e.skip_current_element();
        }
    }
    return result;
}

// Pick one marker prefix absent from the input with a single scan, so many
// protected spans do not cause repeated whole-string searches.
static loia::String dynamic_literal_marker_prefix(const loia::String &text) {
    const loia::StrView input = text.view();
    constexpr loia::StrView prefix = "~LITERAL_";
    loia::HashSet<loia::usize> used;
    loia::usize offset = 0;
    while (const auto found = input.find(prefix, offset)) {
        const loia::usize begin = *found + prefix.size();
        const auto parsed = loia::from_chars_prefix<loia::usize>(input.substr(begin));
        if (parsed && parsed->rest.starts_with('_')) {
            used.insert(parsed->value);
        }
        offset = begin;
    }
    loia::usize nonce = 0;
    while (used.contains(nonce)) {
        ++nonce;
    }
    return engrave::base::text_ops::arg("~LITERAL_%1_", nonce);
}

static Dynamic *create_imported_dynamic(Score *score, const MusicXmlDynamic &entry) {
    Dynamic *dynamic = Factory::create_dynamic(score->dummy());
    // The dynamic classifier also recognizes plain words. Hide markup-looking
    // literals from it temporarily, while still classifying genuine symbols and
    // ordinary prose in the rest of the container.
    loia::String classification_text;
    loia::Vec<loia::Pair<loia::String, loia::String>> protected_literals;
    const loia::String marker_prefix = entry.protected_literal_ranges.empty() ? loia::String() : dynamic_literal_marker_prefix(entry.text);
    loia::usize cursor = 0;
    for (loia::usize i = 0; i < entry.protected_literal_ranges.size(); ++i) {
        const auto [start, length] = entry.protected_literal_ranges[i];
        classification_text += engrave::base::text_ops::mid(entry.text, cursor, start - cursor);
        const loia::String marker = marker_prefix + engrave::base::text_ops::number(i) + "~";
        classification_text += marker;
        protected_literals.emplace_back(marker, loia::String(engrave::base::text_ops::mid(entry.text, start, length)));
        cursor = start + length;
    }
    classification_text += engrave::base::text_ops::mid(entry.text, cursor);
    dynamic->set_dynamic_type(classification_text);
    if (!protected_literals.empty()) {
        const loia::String text = dynamic->xml_text();
        loia::String restored;
        restored.reserve(entry.text.size());
        loia::usize position = 0;
        bool valid = true;
        for (const auto &[marker, literal] : protected_literals) {
            const auto next = text.find(marker, position);
            if (!next) {
                valid = false;
                break;
            }
            restored += engrave::base::text_ops::mid(text, position, *next - position);
            restored += literal;
            position = *next + marker.size();
        }
        if (valid) {
            restored += engrave::base::text_ops::mid(text, position);
        }
        dynamic->set_xml_text(valid ? restored : entry.text);
    }
    color_item(dynamic, entry.color);
    if (entry.enclosure == "circle") {
        dynamic->set_frame_type(FrameType::CIRCLE);
        dynamic->set_property_flags(Pid::FRAME_TYPE, PropertyFlags::UNSTYLED);
    } else if (entry.enclosure == "none") {
        dynamic->set_frame_type(FrameType::NO_FRAME);
        dynamic->set_property_flags(Pid::FRAME_TYPE, PropertyFlags::UNSTYLED);
    } else if (entry.enclosure == "rectangle") {
        dynamic->set_frame_type(FrameType::RECTANGLE);
        dynamic->set_frame_round(0_sp);
        dynamic->set_property_flags(Pid::FRAME_TYPE, PropertyFlags::UNSTYLED);
        dynamic->set_property_flags(Pid::FRAME_ROUND, PropertyFlags::UNSTYLED);
    }
    return dynamic;
}

//---------------------------------------------------------
//   addLyric
//---------------------------------------------------------

/**
 Add a single lyric to the score or delete it (if number too high)
 */

static void add_lyric(MusicXmlLogger *logger, const XmlStreamReader *const xmlreader, ChordRest *cr, Lyrics *l, int lyric_no,
                      MusicXmlLyricsExtend &extended_lyrics) {
    if (lyric_no > ::engrave::io::musicxml::max_lyrics) {
        logger->log_error(engrave::base::text_ops::arg("too much lyrics (>%1)", ::engrave::io::musicxml::max_lyrics), xmlreader);
        delete l;
    } else {
        l->set_verse(lyric_no);
        l->init_text_style_type(l->is_even() ? TextStyleType::LYRICS_EVEN : TextStyleType::LYRICS_ODD, /*preserveDifferent*/ true);
        cr->add(l);
        extended_lyrics.set_extend(lyric_no, cr->track(), cr->tick(), l);
    }
}

//---------------------------------------------------------
//   addLyrics
//---------------------------------------------------------

/**
 Add a notes lyrics to the score
 */

static void add_lyrics(MusicXmlLogger *logger, const XmlStreamReader *const xmlreader, ChordRest *cr,
                       const loia::BTreeMap<int, Lyrics *> &numbrd_lyrics, const loia::BTreeSet<Lyrics *> &ext_lyrics,
                       MusicXmlLyricsExtend &extended_lyrics) {
    for (const auto &[lyric_no, lyric] : numbrd_lyrics) {
        add_lyric(logger, xmlreader, cr, lyric, lyric_no, extended_lyrics);
        if (engrave::base::contains(ext_lyrics, lyric)) {
            extended_lyrics.add_lyric(lyric);
        }
    }
}

static void add_grace_note_lyrics(const loia::BTreeMap<int, Lyrics *> &numbered_lyrics, loia::BTreeSet<Lyrics *> extended_lyrics,
                                  loia::Vec<GraceNoteLyrics> &gn_lyrics) {
    for (const auto &[lyric_no, lyric] : numbered_lyrics) {
        if (lyric) {
            bool extend = engrave::base::contains(extended_lyrics, lyric);
            const GraceNoteLyrics gnl = GraceNoteLyrics(lyric, extend, lyric_no);
            gn_lyrics.push_back(gnl);
        }
    }
}

static void add_inferred_stickings(ChordRest *cr, const loia::Vec<Sticking *> &numbered_stickings) {
    for (Sticking *sticking : numbered_stickings) {
        sticking->set_ownership_parent(cr->segment());
        sticking->set_track(cr->track());
        cr->score()->add_element(sticking);
    }
}

//---------------------------------------------------------
//   addElemOffset
//---------------------------------------------------------

void MusicXmlParserPass2::add_elem_offset(engrave::score::EngravingItem *el, engrave::score::track_idx_t track,
                                          const loia::String &placement, engrave::score::Measure *measure,
                                          const engrave::score::Fraction &tick) {
    if (!measure) {
        return;
    }
    Fraction el_tick = tick;

    if (!placement.empty()) {
        if (el->has_voice_assignment_properties()) {
            el->set_property(Pid::DIRECTION, placement == "above" ? DirectionV::UP : DirectionV::DOWN);
            el->set_property_flags(Pid::DIRECTION, PropertyFlags::UNSTYLED);
        } else {
            el->set_placement(placement == "above" ? PlacementV::ABOVE : PlacementV::BELOW);
            el->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
            if (!el->is_sticking()) {
                el->reset_property(Pid::OFFSET);
            }
        }
    }
    const Fraction &end_tick = measure->score()->end_tick();
    if (el_tick > end_tick) {
        el_tick = end_tick;
    }

    el->set_track(el->is_tempo_text() ? 0 : track); // TempoText must be in track 0
    Segment *s = measure->get_segment(SegmentType::CHORD_REST, el_tick);

    if (el->is_sticking()) {
        if (el->property_flags(Pid::OFFSET) == PropertyFlags::UNSTYLED) {
            const EngravingItem *item = s->element(el->track());
            const Chord *chord = item && item->is_chord() ? to_chord(item) : nullptr;
            const bool has_grace_notes = chord && !chord->grace_notes().empty();

            if (!has_grace_notes) {
                el->reset_property(Pid::OFFSET);
            }
        }
    }

    if (el->system_flag()) {
        const bool finale = pass1_.exporter_software() == MusicXmlExporterSoftware::FINALE;
        Score *score = measure->score();
        Staff *st = score->staff(track2staff(track));

        if (!st->is_system_object_staff() && st->idx() != 0) {
            if (finale) {
                delete el;
                return;
            }
            score->add_system_object_staff(st);
        }

        bool found = false;
        for (EngravingItem *existing_el : engrave::base::values(system_elements(), el_tick.ticks())) {
            if (el->type() == existing_el->type()) {
                if (el->is_text_base()) {
                    TextBase *el_text = to_text_base(el);
                    TextBase *existing_text = to_text_base(existing_el);
                    if (el_text->xml_text() == existing_text->xml_text()) {
                        found = true;
                        break;
                    } else {
                        continue;
                    }
                }
                found = true;
                break;
            }
        }
        if (!found) {
            if (el->is_marker() || el->is_jump()) {
                el->set_ownership_parent(measure);
            } else {
                el->set_ownership_parent(s);
            }
            add_system_element(el, el_tick);
        }
    } else {
        s->add(el);
    }
}

//---------------------------------------------------------
//   calculateTupletDuration
//---------------------------------------------------------

/**
 Calculate the duration of all notes in the tuplet combined
 */

static Fraction calculate_tuplet_duration(const Tuplet *const t) {
    Fraction res;

    for (DurationElement *de : t->elements()) {
        if (de->is_chord_rest()) {
            const ChordRest *cr = to_chord_rest(de);
            const Fraction fraction = cr->ticks(); // TODO : take care of nested tuplets
            if (fraction.is_valid()) {
                res += fraction;
            }
        }
    }
    res /= t->ratio();

    return res;
}

//---------------------------------------------------------
//   determineTupletBaseLen
//---------------------------------------------------------

/**
 Determine tuplet baseLen as determined by the tuplet ratio
 and duration.
 */

static TDuration determine_tuplet_base_len(const Tuplet *const t) {
    Fraction tuplet_fraction;
    Fraction tuplet_full_duration;
    MusicXmlTupletState::determine_tuplet_fraction_and_full_duration(calculate_tuplet_duration(t), tuplet_fraction, tuplet_full_duration);

    Fraction base_len = tuplet_full_duration * Fraction(1, t->ratio().denominator());
    /*
    LOGD("tupletFraction %s tupletFullDuration %s ratio %s baseLen %s",
           tupletFraction.to_string().c_str(),
           tupletFullDuration.to_string().c_str(),
           t->ratio().to_string().c_str(),
           baseLen.to_string().c_str()
           );
     */

    return TDuration(base_len);
}

//---------------------------------------------------------
//   handleTupletStart
//---------------------------------------------------------

static void handle_tuplet_start(const ChordRest *const cr, Tuplet *&tuplet, const int actual_notes, const int normal_notes,
                                const MusicXmlTupletDesc &tuplet_desc) {
    tuplet = Factory::create_tuplet(cr->measure());
    tuplet->set_track(cr->track());
    tuplet->set_ratio(Fraction(actual_notes, normal_notes));
    tuplet->set_tick(cr->tick());
    tuplet->set_bracket_type(tuplet_desc.bracket);
    tuplet->set_number_type(tuplet_desc.shownumber);
    tuplet->set_direction(tuplet_desc.direction);
}

//---------------------------------------------------------
//   handleTupletStop
//---------------------------------------------------------

static void handle_tuplet_stop(Tuplet *&tuplet, const int normal_notes) {
    // allow handleTupletStop to be called w/o error of no tuplet active
    if (!tuplet) {
        return;
    }

    // set baselen
    TDuration td = determine_tuplet_base_len(tuplet);
    tuplet->set_base_len(td);
    Fraction f(normal_notes, td.fraction().denominator());
    f.reduce();
    if (!f.is_valid()) {
        LOGD("MusicXml::import: tuplet stop but note values too small");
        tuplet = nullptr;
        return;
    }
    tuplet->set_ticks(f);
    // TODO determine usefulness of following check
    int total_duration = 0;
    int ticks_per_note = f.ticks() / tuplet->ratio().numerator();
    bool ticks_correct = true;
    for (DurationElement *de : tuplet->elements()) {
        if (de->is_chord_rest()) {
            int global_ticks = de->global_ticks().ticks();
            if (global_ticks != ticks_per_note) {
                ticks_correct = false;
            }
            total_duration += global_ticks;
        }
    }
    if (total_duration != f.ticks()) {
        LOGD("MusicXml::import: tuplet stop but bad duration"); // TODO
    }
    if (!ticks_correct) {
        LOGD("MusicXml::import: tuplet stop but uneven note ticks"); // TODO
    }
    tuplet = 0;
}

//---------------------------------------------------------
//   setElementPropertyFlags
//---------------------------------------------------------

static void set_element_property_flags(EngravingObject *element, const Pid property_id, const loia::String value1,
                                       const loia::String value2 = loia::String()) {
    if (value1.empty()) { // Set as an implicit value
        element->set_property_flags(property_id, PropertyFlags::STYLED);
    } else if (!value1.empty() || !value2.empty()) { // Set as an explicit value
        element->set_property_flags(property_id, PropertyFlags::UNSTYLED);
    }
}

//---------------------------------------------------------
//   addArticulationToChord
//---------------------------------------------------------

static void add_articulation_to_chord(const Notation &notation, ChordRest *cr) {
    const SymId artic_sym = notation.sym_id();
    const loia::String dir = notation.attribute("type");
    const loia::String place = notation.attribute("placement");
    Articulation *na = Factory::create_articulation(cr);
    if (artic_sym != SymId::NO_SYM) {
        na->set_sym_id(artic_sym);
    }
    if (!notation.text().empty()) {
        na->set_text_type(TConv::from_xml(notation.text().view(), ArticulationTextType::NO_TEXT));
    }
    na->set_visible(notation.visible());
    color_item(na, Color::from_string(notation.attribute("color")));

    if (dir == "up" || dir == "down") {
        na->set_up(dir == "up");
        na->set_property_flags(Pid::DIRECTION, PropertyFlags::UNSTYLED);
    }

    // when setting anchor, assume type up/down without explicit placement
    // implies placement above/below
    if (place == "above" || (dir == "up" && place.empty())) {
        na->set_anchor(ArticulationAnchor::TOP);
        na->set_property_flags(Pid::ARTICULATION_ANCHOR, PropertyFlags::UNSTYLED);
    } else if (place == "below" || (dir == "down" && place.empty())) {
        na->set_anchor(ArticulationAnchor::BOTTOM);
        na->set_property_flags(Pid::ARTICULATION_ANCHOR, PropertyFlags::UNSTYLED);
    }

    if (cr->is_chord() && to_chord(cr)->has_articulation(na)) {
        return;
    }

    cr->add(na);
}

//---------------------------------------------------------
//   addFermataToChord
//---------------------------------------------------------

/**
 Add a MusicXML fermata.
 Note: MusicXML common.mod: "The fermata type is upright if not specified."
 */

static void add_fermata_to_chord(const Notation &notation, ChordRest *cr) {
    const SymId artic_sym = notation.sym_id();
    const loia::String direction = notation.attribute("type");
    Segment *seg = cr->segment();
    Fermata *fermata = Factory::create_fermata(parent_or_dummy(seg, cr->score()->dummy()));
    fermata->set_sym_id_and_time_stretch(artic_sym);
    fermata->set_track(cr->track());
    fermata->set_visible(notation.visible());
    color_item(fermata, Color::from_string(notation.attribute("color")));
    if (!direction.empty()) {
        fermata->set_placement(direction == "inverted" ? PlacementV::BELOW : PlacementV::ABOVE);
        fermata->reset_property(Pid::OFFSET);
    } else {
        fermata->set_placement(fermata->property_default(Pid::PLACEMENT).value<PlacementV>());
    }
    set_element_property_flags(fermata, Pid::PLACEMENT, direction);
    if (!seg) {
        LOIA_DEBUG_ASSERT(cr->is_grace());
        cr->add_fermata(fermata); // store for later move to segment
    } else {
        cr->segment()->add(fermata);
    }
}

//---------------------------------------------------------
//   addTapToChord
//---------------------------------------------------------

/**
 Add Tap to Chord.
 */

static void add_tap_to_chord(const Notation &notation, ChordRest *cr) {
    const loia::String place = notation.attribute("placement");
    const TappingHand hand = notation.attribute("hand") == "right" ? TappingHand::RIGHT : TappingHand::LEFT;

    Tapping *tap = Factory::create_tapping(cr);
    tap->set_track(cr->track());
    tap->set_hand(hand);
    if (place == "above") {
        tap->set_anchor(ArticulationAnchor::TOP);
        tap->set_property_flags(Pid::ARTICULATION_ANCHOR, PropertyFlags::UNSTYLED);
    } else if (place == "below") {
        tap->set_anchor(ArticulationAnchor::BOTTOM);
        tap->set_property_flags(Pid::ARTICULATION_ANCHOR, PropertyFlags::UNSTYLED);
    } else {
        tap->set_anchor(ArticulationAnchor::AUTO);
    }
    color_item(tap, Color::from_string(notation.attribute("color")));
    cr->add(tap);
}

//---------------------------------------------------------
//   addMordentToChord
//---------------------------------------------------------

/**
 Add Mordent to Chord.
 */

static void add_mordent_to_chord(const Notation &notation, ChordRest *cr) {
    const loia::String name = notation.name();
    const loia::String attr_long = notation.attribute("long");
    const loia::String attr_appr = notation.attribute("approach");
    const loia::String attr_dep = notation.attribute("departure");
    SymId artic_sym = SymId::NO_SYM; // legal but impossible ArticulationType value here indicating "not found"
    if (name == "inverted-mordent") {
        if ((attr_long.empty() || attr_long == "no") && attr_appr.empty() && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_SHORT_TRILL;
        } else if (attr_long == "yes" && attr_appr.empty() && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_TREMBLEMENT;
        } else if (attr_long == "yes" && attr_appr == "below" && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_UP_PRALL;
        } else if (attr_long == "yes" && attr_appr == "above" && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_PRECOMP_MORDENT_UPPER_PREFIX;
        } else if (attr_long == "yes" && attr_appr.empty() && attr_dep == "below") {
            artic_sym = SymId::ORNAMENT_PRALL_DOWN;
        } else if (attr_long == "yes" && attr_appr.empty() && attr_dep == "above") {
            artic_sym = SymId::ORNAMENT_PRALL_UP;
        }
    } else if (name == "mordent") {
        if ((attr_long.empty() || attr_long == "no") && attr_appr.empty() && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_MORDENT;
        } else if (attr_long == "yes" && attr_appr.empty() && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_PRALL_MORDENT;
        } else if (attr_long == "yes" && attr_appr == "below" && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_UP_MORDENT;
        } else if (attr_long == "yes" && attr_appr == "above" && attr_dep.empty()) {
            artic_sym = SymId::ORNAMENT_DOWN_MORDENT;
        }
    }
    if (artic_sym != SymId::NO_SYM) {
        const loia::String place = notation.attribute("placement");
        Ornament *mordent = Factory::create_ornament(cr);
        mordent->set_sym_id(artic_sym);
        if (place == "above") {
            mordent->set_anchor(ArticulationAnchor::TOP);
        } else if (place == "below") {
            mordent->set_anchor(ArticulationAnchor::BOTTOM);
        } else {
            mordent->set_anchor(ArticulationAnchor::AUTO);
        }
        mordent->set_visible(notation.visible());
        color_item(mordent, Color::from_string(notation.attribute("color")));
        cr->add(mordent);
    } else {
        LOGD("unknown ornament: name '%s' long '%s' approach '%s' departure '%s'", name.c_str(), attr_long.c_str(), attr_appr.c_str(),
             attr_dep.c_str()); // TODO
    }
}

//---------------------------------------------------------
//   addTurnToChord
//---------------------------------------------------------

/**
 Add Turn to Chord.
 */

static void add_turn_to_chord(const Notation &notation, ChordRest *cr) {
    SymId turn_sym = notation.sym_id();
    const loia::String place = notation.attribute("placement");
    if (notation.attribute("slash") == "yes") {
        // TODO: currently this is the only available SMuFL turn with a slash
        turn_sym = SymId::ORNAMENT_TURN_SLASH;
    }
    Ornament *turn = Factory::create_ornament(cr);
    turn->set_sym_id(turn_sym);
    if (place == "above") {
        turn->set_anchor(ArticulationAnchor::TOP);
    } else if (place == "below") {
        turn->set_anchor(ArticulationAnchor::BOTTOM);
    } else {
        turn->set_anchor(ArticulationAnchor::AUTO);
    }
    turn->set_visible(notation.visible());
    color_item(turn, Color::from_string(notation.attribute("color")));
    cr->add(turn);
}

//---------------------------------------------------------
//   addOtherOrnamentToChord
//---------------------------------------------------------

/**
 Add Other Ornament to Chord.
 */

static void add_other_ornament_to_chord(const Notation &notation, ChordRest *cr) {
    const loia::String name = notation.name();
    const loia::String symname = notation.attribute("smufl");
    SymId sym = SymId::NO_SYM; // legal but impossible ArticulationType value here indicating "not found"
    sym = SymNames::sym_id_by_name(symname);

    if (sym != SymId::NO_SYM) {
        Ornament *ornam = Factory::create_ornament(cr);
        ornam->set_sym_id(sym);
        ornam->set_visible(notation.visible());
        color_item(ornam, Color::from_string(notation.attribute("color")));
        cr->add(ornam);
    } else {
        LOGD("unknown ornament: name '%s': '%s'.", name.c_str(), symname.c_str());
    }
}

//---------------------------------------------------------
//   convertArticulationToSymId
//---------------------------------------------------------

/**
 Convert a MusicXML articulation to a chord as a "simple" MuseScore articulation.
 These are the articulations that can be
 - represented by an enum class SymId
 - added to a ChordRest
 Return true (articulation recognized and converted)
 or false (articulation not recognized).
 Note simple implementation: MusicXML syntax is not strictly
 checked, the articulations parent element does not matter.
 */

static bool convert_articulation_to_sym_id(const loia::String &mxml_name, SymId &id) {
    // map MusicXML notations name to MuseScore symbol
    static const auto map = [] {
        using Map = loia::HashMap<loia::String, SymId>;
        const Map::value_type entries[] = {// ornaments
                                           {"delayed-turn", SymId::ORNAMENT_TURN},
                                           {"inverted-turn", SymId::ORNAMENT_TURN_INVERTED},
                                           {"vertical-turn", SymId::ORNAMENT_TURN_UP},
                                           {"inverted-vertical-turn", SymId::ORNAMENT_TURN_UP_S},
                                           {"turn", SymId::ORNAMENT_TURN},
                                           {"shake", SymId::ORNAMENT_TREMBLEMENT_COUPERIN},
                                           {"schleifer", SymId::ORNAMENT_PRECOMP_SLIDE},
                                           {"haydn", SymId::ORNAMENT_HAYDN},
                                           // articulations
                                           {"accent", SymId::ARTIC_ACCENT_ABOVE},
                                           {"strong-accent", SymId::ARTIC_MARCATO_ABOVE},
                                           {"staccato", SymId::ARTIC_STACCATO_ABOVE},
                                           {"tenuto", SymId::ARTIC_TENUTO_ABOVE},
                                           {"detached-legato", SymId::ARTIC_TENUTO_STACCATO_ABOVE},
                                           {"staccatissimo", SymId::ARTIC_STACCATISSIMO_ABOVE},
                                           {"spiccato", SymId::ARTIC_STACCATISSIMO_STROKE_ABOVE},
                                           {"stress", SymId::ARTIC_STRESS_ABOVE},
                                           {"unstress", SymId::ARTIC_UNSTRESS_ABOVE},
                                           {"soft-accent", SymId::ARTIC_SOFT_ACCENT_ABOVE},
                                           // technical
                                           {"up-bow", SymId::STRINGS_UP_BOW},
                                           {"down-bow", SymId::STRINGS_DOWN_BOW},
                                           {"open-string", SymId::BRASS_MUTE_OPEN},
                                           {"thumb-position", SymId::STRINGS_THUMB_POSITION},
                                           {"double-tongue", SymId::DOUBLE_TONGUE_ABOVE},
                                           {"triple-tongue", SymId::TRIPLE_TONGUE_ABOVE},
                                           {"stopped", SymId::BRASS_MUTE_CLOSED},
                                           {"snap-pizzicato", SymId::PLUCKED_SNAP_PIZZICATO_ABOVE},
                                           {"heel", SymId::KEYBOARD_PEDAL_HEEL1},
                                           {"toe", SymId::KEYBOARD_PEDAL_TOE2},
                                           {"fingernails", SymId::PLUCKED_WITH_FINGERNAILS},
                                           {"brass-bend", SymId::BRASS_BEND},
                                           {"flip", SymId::BRASS_FLIP},
                                           {"smear", SymId::BRASS_SMEAR},
                                           {"open", SymId::BRASS_MUTE_OPEN},
                                           {"half-muted", SymId::BRASS_MUTE_HALF_CLOSED}, // ignoring the smufl attribute
                                           {"golpe", SymId::GUITAR_GOLPE},

                                           {"belltree", SymId::HANDBELLS_BELLTREE},
                                           {"damp", SymId::HANDBELLS_DAMP3},
                                           {"echo", SymId::HANDBELLS_ECHO1},
                                           {"gyro", SymId::HANDBELLS_GYRO},
                                           {"hand martellato", SymId::HANDBELLS_HAND_MARTELLATO},
                                           {"mallet lift", SymId::HANDBELLS_MALLET_LFT},
                                           {"mallet table", SymId::HANDBELLS_MALLET_BELL_ON_TABLE},
                                           {"martellato", SymId::HANDBELLS_MARTELLATO},
                                           {"martellato lift", SymId::HANDBELLS_MARTELLATO_LIFT},
                                           {"muted martellato", SymId::HANDBELLS_MUTED_MARTELLATO},
                                           {"pluck lift", SymId::HANDBELLS_PLUCK_LIFT},
                                           {"swing", SymId::HANDBELLS_SWING}};
        return Map::from_span(entries);
    }();

    auto it = map.find(mxml_name);
    if (it != map.end()) {
        id = it->second;
        return true;
    } else {
        id = SymId::NO_SYM;
        return false;
    }
}

//---------------------------------------------------------
//   convertFermataToSymId
//---------------------------------------------------------

/**
 Convert a MusicXML fermata name to a MuseScore fermata.
 */

static SymId convert_fermata_to_sym_id(const loia::String &mxml_name) {
    // map MusicXML fermata name to MuseScore symbol
    static const auto map = [] {
        using Map = loia::HashMap<loia::String, SymId>;
        const Map::value_type entries[] = {
            {"normal", SymId::FERMATA_ABOVE},
            {"angled", SymId::FERMATA_SHORT_ABOVE},
            {"square", SymId::FERMATA_LONG_ABOVE},
            {"double-angled", SymId::FERMATA_VERY_SHORT_ABOVE},
            {"double-square", SymId::FERMATA_VERY_LONG_ABOVE},
            {"double-dot", SymId::FERMATA_LONG_HENZE_ABOVE},
            {"half-curve", SymId::FERMATA_SHORT_HENZE_ABOVE},
            {"curlew", SymId::CURLEW_SIGN},
        };
        return Map::from_span(entries);
    }();

    auto it = map.find(mxml_name);
    if (it != map.end()) {
        return it->second;
    }

    return SymId::FERMATA_ABOVE;
}

//---------------------------------------------------------
//   convertNotehead
//---------------------------------------------------------

/**
 Convert a MusicXML notehead name to a MuseScore headgroup.
 */

static NoteHeadGroup convert_notehead(loia::String mxml_name) {
    // map MusicXML notehead name to a MuseScore headgroup
    static const auto map = [] {
        using Map = loia::HashMap<loia::String, NoteHeadGroup>;
        const Map::value_type entries[] = {{"slash", NoteHeadGroup::HEAD_SLASH},
                                           {"triangle", NoteHeadGroup::HEAD_TRIANGLE_UP},
                                           {"diamond", NoteHeadGroup::HEAD_DIAMOND},
                                           {"cross", NoteHeadGroup::HEAD_PLUS},
                                           {"x", NoteHeadGroup::HEAD_CROSS},
                                           {"circle-x", NoteHeadGroup::HEAD_XCIRCLE},
                                           {"inverted triangle", NoteHeadGroup::HEAD_TRIANGLE_DOWN},
                                           {"slashed", NoteHeadGroup::HEAD_SLASHED1},
                                           {"back slashed", NoteHeadGroup::HEAD_SLASHED2},
                                           {"normal", NoteHeadGroup::HEAD_NORMAL},
                                           {"do", NoteHeadGroup::HEAD_DO},
                                           {"re", NoteHeadGroup::HEAD_RE},
                                           {"mi", NoteHeadGroup::HEAD_MI},
                                           {"fa", NoteHeadGroup::HEAD_FA},
                                           {"fa up", NoteHeadGroup::HEAD_FA},
                                           {"so", NoteHeadGroup::HEAD_SOL},
                                           {"la", NoteHeadGroup::HEAD_LA},
                                           {"ti", NoteHeadGroup::HEAD_TI}};
        return Map::from_span(entries);
    }();

    auto it = map.find(mxml_name);
    if (it != map.end()) {
        return it->second;
    } else {
        LOGD("unknown notehead %s", mxml_name.c_str()); // TODO
    }

    // default: return 0
    return NoteHeadGroup::HEAD_NORMAL;
}

//---------------------------------------------------------
//   addTextToNote
//---------------------------------------------------------

/**
 Add Text to Note.
 */

static void add_text_to_note(loia::i64 byte_offset, loia::String txt, loia::String placement, loia::String font_weight, double font_size,
                             loia::String font_style, loia::String font_family, bool visible, Color color, TextStyleType sub_type,
                             const Score *, Note *note, bool need_use_default_font) {
    if (note) {
        if (!txt.empty()) {
            TextBase *t = Factory::create_fingering(note, sub_type);
            t->set_plain_text(txt);
            if (!font_family.empty() && !need_use_default_font) {
                t->set_family(font_family);
                t->set_property_flags(Pid::FONT_FACE, PropertyFlags::UNSTYLED);
            }
            if (loia::is_normal(font_size) && font_size > 0.0) {
                t->set_size(font_size);
                t->set_property_flags(Pid::FONT_SIZE, PropertyFlags::UNSTYLED);
            }
            if (!font_weight.empty()) {
                t->set_bold(font_weight == "bold");
                t->set_property_flags(Pid::FONT_STYLE, PropertyFlags::UNSTYLED);
            }
            if (!font_style.empty()) {
                t->set_italic(font_style == "italic");
                t->set_property_flags(Pid::FONT_STYLE, PropertyFlags::UNSTYLED);
            }
            if (!placement.empty()) {
                t->set_placement(placement == "below" ? PlacementV::BELOW : PlacementV::ABOVE);
                t->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
                t->reset_property(Pid::OFFSET);
            }
            t->set_visible(visible);
            color_item(t, color);
            note->add(t);
        }
    } else {
        LOGD("%s", engrave::base::text_ops::arg("Error at byte offset %1: no note for text", byte_offset).c_str()); // TODO
    }
}

//---------------------------------------------------------
//   setSLinePlacement
//---------------------------------------------------------

/**
 Helper for direction().
 SLine placement is modified by changing the first segments user offset
 As the SLine has just been created, it does not have any segment yet
 */

static void set_s_line_placement(SLine *sli, const loia::String &placement) {
    if (placement == "above" || placement == "below") {
        if (sli->has_voice_assignment_properties()) {
            sli->set_property(Pid::DIRECTION, placement == "above" ? DirectionV::UP : DirectionV::DOWN);
            sli->set_property_flags(Pid::DIRECTION, PropertyFlags::UNSTYLED);
        } else {
            sli->set_placement(placement == "above" ? PlacementV::ABOVE : PlacementV::BELOW);
            sli->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
            sli->reset_property(Pid::OFFSET);
        }
    }
}

//---------------------------------------------------------
//   handleSpannerStart
//---------------------------------------------------------

// note that in case of overlapping spanners, handleSpannerStart is called for every spanner
// as the spanner map allows only one value per key, this does not hurt at all

static void handle_spanner_start(SLine *new_sp, track_idx_t track, loia::String &placement, const Fraction &tick,
                                 MusicXmlSpannerMap &spanners) {
    new_sp->set_track(track);
    set_s_line_placement(new_sp, placement);
    spanners[new_sp] = loia::Pair<int, int>{tick.ticks(), -1};
}

//---------------------------------------------------------
//   handleSpannerStop
//---------------------------------------------------------

static void handle_spanner_stop(SLine *cur_sp, track_idx_t track2, const Fraction &tick, MusicXmlSpannerMap &spanners) {
    //LOGD("handleSpannerStop(sp %p, track2 %d, tick %s (%d))", cur_sp, track2, tick.print().c_str(), tick.ticks());
    if (!cur_sp) {
        return;
    }

    cur_sp->set_track2(track2);
    spanners[cur_sp].second = tick.ticks();
}

//---------------------------------------------------------
//   The MusicXML parser, pass 2
//---------------------------------------------------------

//---------------------------------------------------------
//   MusicXmlParserPass2
//---------------------------------------------------------

MusicXmlParserPass2::MusicXmlParserPass2(Score *score, MusicXmlParserPass1 &pass1, MusicXmlLogger *logger)
    : divs_(0), score_(score), pass1_(pass1), logger_(logger) {
    // nothing
}

//---------------------------------------------------------
//   addError
//---------------------------------------------------------

void MusicXmlParserPass2::add_error(const loia::String &error) {
    if (!error.empty()) {
        logger_->log_error(error, &e_);
        errors_ += error_string_with_location(e_.byte_offset(), error) + '\n';
    }
}

//---------------------------------------------------------
//   setChordRestDuration
//---------------------------------------------------------

/**
 * Set \a cr duration
 */

static void set_chord_rest_duration(ChordRest *cr, TDuration duration, const Fraction dura) {
    if (duration.is_measure()) {
        cr->set_duration_type(duration);
        cr->set_ticks(dura);
    } else {
        cr->set_duration_type(duration);
        cr->set_ticks(cr->duration_type().fraction());
    }
}

//---------------------------------------------------------
//   addRest
//---------------------------------------------------------

/**
 * Add a rest to the score
 * TODO: display step handling
 */

static Rest *add_rest(Score *, Measure *m, const Fraction &tick, const track_idx_t track, const int move, const TDuration duration,
                      const Fraction dura) {
    Segment *s = m->get_segment(SegmentType::CHORD_REST, tick);
    // Sibelius might export two rests at the same place, ignore the 2nd one
    // <?DoletSibelius Two NoteRests in same voice at same position may be an error?>
    // Same issue may result from trying to import incomplete tuplets
    if (s->element(track)) {
        LOGD("cannot add rest at tick %s (%d) track %zu: element already present", tick.to_string().c_str(), tick.ticks(),
             track); // TODO
        return nullptr;
    }

    Rest *cr = Factory::create_rest(s);
    set_chord_rest_duration(cr, duration, dura);
    cr->set_track(track);
    cr->set_staff_move(move);
    s->add(cr);
    return cr;
}

//---------------------------------------------------------
//   resetTuplets
//---------------------------------------------------------

static void reset_tuplets(Tuplets &tuplets) {
    for (auto &pair : tuplets) {
        Tuplet *tuplet = pair.second;
        if (tuplet) {
            const Fraction actual_duration = tuplet->elements_duration() / tuplet->ratio();
            const Fraction missing_duration = MusicXmlTupletState::missing_tuplet_duration(actual_duration);
            LOGD("tuplet %p not stopped at end of measure, tick %s duration %s missing %s", tuplet, tuplet->tick().to_string().c_str(),
                 actual_duration.to_string().c_str(), missing_duration.to_string().c_str());
            if (!tuplet->elements().empty() && actual_duration > Fraction(0, 1) && missing_duration > Fraction(0, 1)) {
                LOGD("add missing %s to previous tuplet", missing_duration.to_string().c_str());
                const DurationElement *first_element = tuplet->elements()[0];
                // appended the rest to the current end of the tuplet (firstElement->tick() + actualDuration)
                Rest *const extra_rest =
                    add_rest(tuplet->score(), first_element->measure(), first_element->tick() + actual_duration, first_element->track(), 0,
                             TDuration{missing_duration * tuplet->ratio()}, missing_duration);
                if (extra_rest) {
                    extra_rest->set_tuplet(tuplet);
                    tuplet->add(extra_rest);
                }
            }
            const int normal_notes = tuplet->ratio().denominator();
            handle_tuplet_stop(tuplet, normal_notes);
        }
    }
}

//---------------------------------------------------------
//   initPartState
//---------------------------------------------------------

/**
 Initialize members as required for reading the MusicXML part element.
 TODO: factor out part reading into a separate class
 TODO: preferably use automatically initialized variables
 */

void MusicXmlParserPass2::init_part_state(const loia::String &part_id) {
    time_sig_dura_ = Fraction(0, 0); // invalid
    ties_.clear();
    unstarted_tie_notes_.clear();
    unended_tie_notes_.clear();
    last_volta_ = 0;
    has_drumset_ = false;
    for (int i = 0; i < ::engrave::io::musicxml::max_number_level; ++i) {
        slurs_[i] = SlurDesc();
    }
    for (int i = 0; i < ::engrave::io::musicxml::max_number_level; ++i) {
        trills_[i] = 0;
    }
    for (auto &i : glissandi_) {
        i[0] = i[1] = 0;
    }
    pedal_continue_ = 0;
    harmony_ = 0;
    trem_start_ = 0;
    fig_bass_ = 0;
    delayed_ottava_ = 0;
    multi_measure_rest_count_ = -1;
    measure_style_slash_ = MusicXmlSlash::NONE;
    extended_lyrics_.init();
    grace_note_lyrics_.clear();
    inferred_hairpins_.clear();
    inferred_tempo_lines_.clear();
    inferred_perc_.clear();

    nstaves_ = pass1_.get_part(part_id)->nstaves();
    measure_repeat_num_measures_ = loia::Vec<int>::filled(nstaves_, 0);
    measure_repeat_count_ = loia::Vec<int>::filled(nstaves_, 0);
}

//---------------------------------------------------------
//   findIncompleteSpannersInStack
//---------------------------------------------------------

static void find_incomplete_spanners_in_stack(const loia::String &spanner_type, SpannerStack &stack, SpannerSet &res) {
    for (MusicXmlExtendedSpannerDesc &desc : stack) {
        if (desc.sp) {
            LOGD("%s not terminated at end of part", spanner_type.c_str());
            res.insert(desc.sp);
            desc = {};
        }
    }
}

//---------------------------------------------------------
//   findIncompleteSpannersAtPartEnd
//---------------------------------------------------------

SpannerSet MusicXmlParserPass2::find_incomplete_spanners_at_part_end() {
    SpannerSet res;
    find_incomplete_spanners_in_stack("bracket", brackets_, res);
    find_incomplete_spanners_in_stack("wedge", hairpins_, res);
    find_incomplete_spanners_in_stack("octave-shift", ottavas_, res);
    if (pedal_.sp) {
        LOGD("pedal not terminated at end of part");
        res.insert(pedal_.sp);
        pedal_ = {};
    }
    return res;
}

//---------------------------------------------------------
//   cleanupUnterminatedTie
//---------------------------------------------------------
/**
 Delete tie and add Laissez Vibrer where it was
 */

static void cleanup_unterminated_tie(Tie *tie, const Score *score, bool fix_for_cross_staff = false) {
    Note *unterminated_tie_note = tie->start_note();
    const Chord *unterminated_chord = unterminated_tie_note->chord();

    // Dolet 6 doesn't export cross staff information
    // If a tie is unterminated, try to find a candidate to tie it to on a different track/stave
    if (fix_for_cross_staff) {
        const Segment *next_seg = score->tick2left_segment(unterminated_chord->tick() + unterminated_chord->ticks());
        if (next_seg) {
            const Part *part = unterminated_tie_note->part();
            const TrackRange track_range = part->track_range();
            for (track_idx_t track = track_range.start_track; track <= track_range.end_track; ++track) {
                const EngravingItem *el = next_seg->element(track);
                if (el && el->is_chord()) {
                    Note *matching_note = to_chord(el)->find_note(unterminated_tie_note->pitch());
                    if (matching_note && matching_note->tpc() == unterminated_tie_note->tpc()) {
                        tie->set_end_note(matching_note);
                        matching_note->set_tie_back(tie);
                        return;
                    }
                }
            }
        }
    }

    // Delete unterminated ties pending fully featured l.v. ties & ties over repeats
    unterminated_tie_note->remove(tie);
    delete tie;

    // Add Laissez Vibrer instead
    LaissezVib *lv_tie = Factory::create_laissez_vib(unterminated_tie_note);
    unterminated_tie_note->score()->add_element_linked(lv_tie);
}

//---------------------------------------------------------
//   isLikelyIncorrectPartName
//---------------------------------------------------------
/**
 Sibelius exports part names of the form "P#" rather than
 specifying print-object="no". This finds those.
 */

static bool is_likely_incorrect_part_name(const loia::String &part_name) {
    const auto text = part_name.view();
    if (text.size() <= 1 || text.front() != 'P') {
        return false;
    }
    const auto sub = text.substr(1);
    return loia::all_of(sub.begin(), sub.end(),
                        [](char c) noexcept { return engrave::base::text_ops::is_unicode_digit(static_cast<unsigned char>(c)); });
}

//---------------------------------------------------------
// multi-measure rest state handling
//---------------------------------------------------------

// If any multi-measure rest is found, the "create multi-measure rest" style setting is enabled.
// First measure in a multi-measure rest gets setBreakMultiMeasureRest(true), then count down
// the remaining number of measures.
// The first measure after a multi-measure rest gets setBreakMultiMeasureRest(true).
// For all other measures breakMultiMeasureRest is unchanged (stays default (false)).

//---------------------------------------------------------
//   setMultiMeasureRestCount
//---------------------------------------------------------

/**
 Set the multi-measure rest counter.
 */

void MusicXmlParserPass2::set_multi_measure_rest_count(int count) { multi_measure_rest_count_ = count; }

//---------------------------------------------------------
//   getAndDecMultiMeasureRestCount
//---------------------------------------------------------

/**
 Return current multi-measure rest counter.
 Decrement counter if possible (not beyond -1).
 */

int MusicXmlParserPass2::get_and_dec_multi_measure_rest_count() {
    int res = multi_measure_rest_count_;
    if (multi_measure_rest_count_ >= 0) {
        multi_measure_rest_count_--;
    }
    return res;
}

//---------------------------------------------------------
//   skipLogCurrElem
//---------------------------------------------------------

/**
 Skip the current element, log debug as info.
 */

void MusicXmlParserDirection::skip_log_curr_elem() {
    //logger_->log_debug_info(muse::text_ops::arg("skipping '%1'", e_.name()), &e_);
    e_.skip_current_element();
}

//---------------------------------------------------------
//   skipLogCurrElem
//---------------------------------------------------------

/**
 Skip the current element, log debug as info.
 */

void MusicXmlParserPass2::skip_log_curr_elem() {
    //logger_->log_debug_info(muse::text_ops::arg("skipping '%1'", e_.name()), &e_);
    e_.skip_current_element();
}

//---------------------------------------------------------
//   parse
//---------------------------------------------------------

/**
 Parse MusicXML in \a device and extract pass 2 data.
 */

Err MusicXmlParserPass2::parse(const XmlStreamReader &parsed) {
    //LOGD("MusicXmlParserPass2::parse()");
    e_.share_document(parsed);
    Err res = parse();
    //LOGD("MusicXmlParserPass2::parse() res %d", int(res));
    return res;
}

//---------------------------------------------------------
//   parse
//---------------------------------------------------------

/**
 Start the parsing process, after verifying the top-level node is score-partwise
 */

Err MusicXmlParserPass2::parse() {
    bool found = false;
    while (e_.read_next_start_element()) {
        if (e_.name() == "score-partwise") {
            found = true;
            score_partwise();
        } else {
            logger_->log_error("this is not a MusicXML score-partwise file", &e_);
            e_.skip_current_element();
            return Err::FILE_BAD_FORMAT;
        }
    }

    if (!found) {
        logger_->log_error("this is not a MusicXML score-partwise file", &e_);
        return Err::FILE_BAD_FORMAT;
    }

    if (e_.is_error()) {
        if (errors_.empty()) add_error(e_.error_string());
        return Err::FILE_BAD_FORMAT;
    }

    return Err::NO_ERROR;
}

//---------------------------------------------------------
//   createBarline
//---------------------------------------------------------

/*
 * Create a barline of the specified type.
 */

static OwnedPtr<BarLine> create_barline(const Score *score, const track_idx_t track, const BarLineType type, const bool visible,
                                        const loia::String &bar_style, const bool span_staff) {
    OwnedPtr<BarLine> barline(Factory::create_bar_line(score->dummy()));
    barline->set_track(track);
    barline->set_bar_line_type(type);
    barline->set_span_staff(span_staff);
    barline->set_visible(visible);
    if (bar_style == "tick") {
        barline->set_span_from(::engrave::score::barline_span_tic_k1_from);
        barline->set_span_to(::engrave::score::barline_span_tic_k1_to);
    } else if (bar_style == "short") {
        barline->set_span_from(::engrave::score::barline_span_shor_t1_from);
        barline->set_span_to(::engrave::score::barline_span_shor_t1_to);
    }
    return barline;
}

// A final barline or repeated per-staff time signature may replace an earlier
// element. Segment::add overwrites the slot without disposing of the old owner.
static void replace_track_element(Segment *segment, EngravingItem *item) {
    if (auto *previous = segment->element(item->track())) {
        segment->remove(previous);
        delete previous;
    }
    segment->add(item);
}

//---------------------------------------------------------
//   addBarlineToMeasure
//---------------------------------------------------------

/*
 * Add barline to the measure at tick.
 */

static void add_barline_to_measure(Measure *measure, const Fraction tick, OwnedPtr<BarLine> barline) {
    SegmentType st = SegmentType::BAR_LINE;
    if (tick == measure->end_tick()) {
        st = SegmentType::END_BAR_LINE;
    } else if (tick == measure->tick()) {
        st = SegmentType::BEGIN_BAR_LINE;
    }
    Segment *const segment = measure->get_segment(st, tick);
    replace_track_element(segment, barline.release());
}

//---------------------------------------------------------
//   scorePartwise
//---------------------------------------------------------

/**
 Parse the MusicXML top-level (XPath /score-partwise) node.
 */

void MusicXmlParserPass2::score_partwise() {
    while (e_.read_next_start_element()) {
        if (e_.name() == "part") {
            part();
        } else if (e_.name() == "part-list") {
            part_list();
        } else {
            skip_log_curr_elem();
        }
    }
    // set last measure barline to normal or MuseScore will generate light-heavy EndBarline
    // this creates non-generated barlines spanning only the current instrument
    // BarLine::_spanStaff is set using the default in Staff::_barLineSpan
    Measure *const lm = score_->last_measure();
    if (lm && lm->end_bar_line_type() & BarLineType::NORMAL) {
        for (staff_idx_t staffidx = 0; staffidx < score_->nstaves(); ++staffidx) {
            const Staff *staff = score_->staff(staffidx);
            auto b = create_barline(score_, staffidx * ::engrave::score::voices, BarLineType::NORMAL, true, "", staff->bar_line_span());
            add_barline_to_measure(lm, lm->end_tick(), loia::move(b));
        }
    }
    add_error(check_at_end_element(e_, "score-partwise"));

    for (const auto &[_, sys_el] : sys_elements_) {
        score_->add_element_linked(sys_el);

        // Remove potential duplicated text for text and text lines
        const bool el_is_text = (sys_el->is_text_base() || sys_el->is_text_line_base()) && !sys_el->is_marker() && !sys_el->is_jump();
        if (!el_is_text) {
            continue;
        }
        const Score *score = sys_el->score();
        const Segment *seg = score ? score->tick2segment(sys_el->tick(), false, SegmentType::CHORD_REST) : nullptr;
        if (!seg) {
            continue;
        }
        const loia::String sys_el_text =
            sys_el->is_text_base() ? to_text_base(sys_el)->plain_text() : to_text_line_base(sys_el)->begin_text();
        loia::Vec<EngravingItem *> annotations = seg->annotations().to_vec();
        for (EngravingItem *existing_el : annotations) {
            const bool both_text = (existing_el->is_text_base() || existing_el->is_text_line_base()) && el_is_text;
            if (existing_el && existing_el != sys_el && both_text) {
                const loia::String existing_text =
                    existing_el->is_text_base() ? to_text_base(existing_el)->plain_text() : to_text_line_base(existing_el)->begin_text();
                const bool text_matches = existing_text == sys_el_text;
                const bool placement_matches = existing_el->placement() == sys_el->placement();
                const bool staff_matches = existing_el->staff_idx() == sys_el->staff_idx();
                if (text_matches && (!existing_el->system_flag() || staff_matches) && placement_matches) {
                    score_->remove_element(existing_el);
                }
            }
        }
    }
}

//---------------------------------------------------------
//   partList
//---------------------------------------------------------

/**
 Parse the /score-partwise/part-list node.
 */

void MusicXmlParserPass2::part_list() {
    while (e_.read_next_start_element()) {
        if (e_.name() == "score-part") {
            score_part();
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   scorePart
//---------------------------------------------------------

// Parse the /score-partwise/part-list/score-part node.
// TODO: nothing required for pass 2 ?

void MusicXmlParserPass2::score_part() {
    while (e_.read_next_start_element()) {
        if (e_.name() == "midi-instrument") {
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "score-instrument") {
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "part-name") {
            e_.skip_current_element(); // skip but don't log
        } else {
            skip_log_curr_elem();
        }
    }
}

static void create_time_tick(const Score *score, const Fraction &tick, const staff_idx_t staff_idx) {
    Measure *const measure = score->tick2measure(tick);
    if (!measure->find_segment(SegmentType::TIME_TICK | SegmentType::CHORD_REST, tick)) {
        EditTimeTickAnchors::create_time_tick_anchor(measure, tick - measure->tick(), staff_idx);
    }
}

static loia::String replace_part_name_accidentals(const loia::String &part_name) {
    auto match = find_transposition(part_name, 0, true);
    if (!match) {
        return part_name;
    }

    loia::String replacement(engrave::base::text_ops::mid(part_name, match->start, match->end - match->start));
    engrave::base::text_ops::replace_in_place(replacement, "b", "♭");
    engrave::base::text_ops::replace_in_place(replacement, "¯", "♭");
    engrave::base::text_ops::replace_in_place(replacement, "#", "♯");
    loia::String result;
    loia::usize copied = 0;
    do {
        result += engrave::base::text_ops::mid(part_name, copied, match->start - copied);
        result += replacement;
        copied = match->end;
        match = find_transposition(part_name, copied, true);
    } while (match);
    result += engrave::base::text_ops::mid(part_name, copied);
    return result;
}

//---------------------------------------------------------
//   part
//---------------------------------------------------------

/**
 Parse the /score-partwise/part node.
 */

void MusicXmlParserPass2::part() {
    const loia::String id = e_.attribute("id");

    if (!pass1_.has_part(id)) {
        logger_->log_error(engrave::base::text_ops::arg("MusicXmlParserPass2::part cannot find part '%1'", id), &e_);
        skip_log_curr_elem();
        return;
    }

    init_part_state(id);

    const MusicXmlInstruments &instruments = pass1_.get_instruments(id);
    has_drumset_ = has_drumset(instruments);

    // set the part name
    Part *part = pass1_.get_part(id);
    const MusicXmlPart &mxml_part = pass1_.get_music_xml_part(id);
    loia::String part_name = mxml_part.get_name();
    set_part_instruments(logger_, &e_, part, id, score_, pass1_.get_instr_list(id), pass1_.get_intervals(id), instruments, part_name);
    part_name = replace_part_name_accidentals(part_name);
    const bool inconsistent_visibility = mxml_part.get_print_name() != mxml_part.get_print_abbr();
    if (!is_likely_incorrect_part_name(part_name)) {
        part->set_long_name_all(part_name);
    } else {
        part->set_long_name_all("");
    }
    if (!mxml_part.get_abbr().empty()) {
        part->set_plain_short_name_all(mxml_part.get_abbr());
        if (inconsistent_visibility) {
            // TODO: improve logic to set visibility of part names
            part->set_long_name_all("");
        }
    } else {
        part->set_plain_short_name_all("");
    }

    if (pass1_.nparts() == 1 && mxml_part.get_print_name() && mxml_part.get_print_abbr()) {
        score_->style().set(Sid::HIDE_INSTRUMENT_NAME_IF_ONE_INSTRUMENT, false);
    }

#ifdef DEBUG_VOICE_MAPPER
    VoiceList voicelist = _pass1.get_voice_list(id);
    // debug: print voice mapper contents
    LOGD("voiceMapperStats: part '%s'", id.c_str());
    for (auto i = voicelist.cbegin(); i != voicelist.cend(); ++i) {
        LOGD("voiceMapperStats: voice %s staff data %s", i.key().c_str(), i.value().to_string().c_str());
    }
#endif

    // read the measures
    loia::usize nr = 0;  // current measure sequence number (always increments by one for each measure)
    measure_number_ = 0; // written measure number (doesn't always increment by 1)
    while (e_.read_next_start_element()) {
        if (e_.name() == "measure") {
            Fraction t = pass1_.get_measure_start(nr);
            if (t.is_valid()) {
                measure(id, t);
            } else {
                logger_->log_error(engrave::base::text_ops::arg("no valid start time for measure %1", nr + 1), &e_);
                e_.skip_current_element();
            }
            ++nr;
        } else {
            skip_log_curr_elem();
        }
    }

    // stop all remaining extends for this part and add remaining ottava if present
    Measure *lm = part->score()->last_measure();
    if (lm) {
        track_idx_t strack = pass1_.track_for_part(id);
        track_idx_t etrack = strack + part->nstaves() * ::engrave::score::voices;
        Fraction last_tick = lm->end_tick();
        for (track_idx_t trk = strack; trk < etrack; trk++) {
            extended_lyrics_.set_extend(-1, trk, last_tick);
        }
        if (delayed_ottava_ && delayed_ottava_->tick2() < last_tick) {
            handle_spanner_stop(delayed_ottava_, delayed_ottava_->track2(), last_tick, spanners_);
            delayed_ottava_ = nullptr;
        }
    }

    if (configuration()->infer_text_type()) {
        for (Hairpin *hp : inferred_hairpins_) {
            hp->score()->add_element(hp);
        }
        for (GradualTempoChange *line : inferred_tempo_lines_) {
            add_system_element(line, line->tick());
        }
    }

    const SpannerSet incomplete_spanners = find_incomplete_spanners_at_part_end();
    //LOGD("spanner list:");
    auto i = spanners_.cbegin();
    while (i != spanners_.cend()) {
        SLine *const sp = i->first;
        Fraction tick1 = Fraction::from_ticks(i->second.first);
        Fraction tick2 = Fraction::from_ticks(i->second.second);
        //LOGD("spanner %p tp %d isHairpin %d tick1 %s tick2 %s track1 %d track2 %d start %p end %p",
        //       sp, sp->type(), sp->isHairpin(), tick1.to_string().c_str(), tick2.to_string().c_str(),
        //       sp->track(), sp->track2(), sp->startElement(), sp->endElement());
        if (incomplete_spanners.find(sp) == incomplete_spanners.end()) {
            // complete spanner found
            // Create time tick for hairpin
            if (sp->is_hairpin()) {
                create_time_tick(score_, tick1, track2staff(sp->track()));
            }
            sp->set_tick(tick1);
            sp->set_tick2(tick2);
            sp->score()->add_element(sp);
        } else {
            // incomplete spanner -> cleanup
            delete sp;
        }
        ++i;
    }
    spanners_.clear();

    // Clean up any remaining ties
    MusicXmlTieMap tie_map = ties_;
    for (auto &tie : tie_map) {
        if (tie.second) {
            unended_tie_notes_.push_back(tie.second->start_note());
            ties_.erase(tie.first);
        }
    }
    // Find ties between different voices which may have been missed
    for (Note *start_note : unended_tie_notes_) {
        Tie *unended_tie = start_note->tie_for();
        if (!unended_tie) {
            continue;
        }
        const Chord *start_chord = start_note->chord();
        const Measure *start_measure = start_chord ? start_chord->measure() : nullptr;
        for (Note *end_note : unstarted_tie_notes_) {
            if (end_note->tie_back()) {
                continue;
            }
            const Chord *end_chord = end_note->chord();
            if (start_note->pitch() == end_note->pitch() && start_chord->tick() < end_chord->tick() &&
                (start_measure == end_chord->measure() || start_chord->tick() + start_chord->actual_ticks() == end_chord->tick())) {
                unended_tie->set_end_note(end_note);
                end_note->set_tie_back(unended_tie);
            }
        }

        if (!unended_tie->end_note()) {
            // Tie started with no matching end tags
            // Find a note of the same pitch in the same voice immediately following the start chord
            Segment *next_seg = start_chord ? start_chord->segment() : nullptr;
            while (next_seg && next_seg->tick() < start_chord->tick() + start_chord->ticks()) {
                next_seg = next_seg->next_cr(start_chord->track(), true);
            }
            EngravingItem *next_el = next_seg ? next_seg->element(start_note->track()) : nullptr;
            Chord *next_chord = next_el && next_el->is_chord() ? to_chord(next_el) : nullptr;
            Note *matching_note = next_chord ? next_chord->find_note(start_note->pitch()) : nullptr;

            if (matching_note && matching_note->tpc() == start_note->tpc() && matching_note != start_note) {
                unended_tie->set_end_note(matching_note);
                matching_note->set_tie_back(unended_tie);
            } else if (start_chord) {
                // try other voices in the stave
                const Part *p = start_chord->part();
                const TrackRange track_range = p->track_range();
                for (track_idx_t track = track_range.start_track; track < track_range.end_track + ::engrave::score::voices; track++) {
                    next_el = next_seg ? next_seg->element(track) : nullptr;
                    next_chord = next_el && next_el->is_chord() ? to_chord(next_el) : nullptr;
                    if (next_chord && next_chord->v_staff_idx() != start_chord->v_staff_idx()) {
                        continue;
                    }
                    matching_note = next_chord ? next_chord->find_note(start_note->pitch()) : nullptr;
                    if (matching_note && matching_note->tpc() == start_note->tpc() && matching_note != start_note) {
                        unended_tie->set_end_note(matching_note);
                        matching_note->set_tie_back(unended_tie);
                    }
                }
            }
        }

        if (!unended_tie->end_note()) {
            cleanup_unterminated_tie(unended_tie, score_, pass1_.exporter_software() == MusicXmlExporterSoftware::DOLET6);
        }
    }

    ties_.clear();
    unstarted_tie_notes_.clear();
    unended_tie_notes_.clear();

    if (has_drumset_) {
        auto drumset = loia::make_box<Drumset>();
        const MusicXmlInstruments &instruments_after_pass2 = pass1_.get_instruments(id);
        init_drumset(drumset.get(), instruments_after_pass2);
        // set staff type to percussion if incorrectly imported as pitched staff
        // Note: part has been read, staff type already set based on clef type and staff-details
        // but may be incorrect for a percussion staff that does not use a percussion clef
        set_staff_type_percussion(part, drumset.get());
    }

    bool show_part = false;
    for (Staff *staff : part->staves()) {
        if (staff->visible()) {
            show_part = true;
            break;
        }
    }

    part->set_show(show_part);

    add_error(check_at_end_element(e_, "part"));
}

//---------------------------------------------------------
//   findMeasure
//---------------------------------------------------------

/**
 In Score \a score find the measure starting at \a tick.
 */

static Measure *find_measure(const Score *score, const Fraction &tick) {
    for (Measure *m = score->first_measure(); m; m = m->next_measure()) {
        if (m->tick() == tick) {
            return m;
        }
    }
    return 0;
}

//---------------------------------------------------------
//   removeBeam
//---------------------------------------------------------

/**
 Set beam mode for all elements and remove the beam
 */

static void remove_beam(Beam *&beam) {
    for (ChordRest *cr : beam->elements()) {
        cr->set_beam_mode(BeamMode::NONE);
    }
    delete beam;
    beam = nullptr;
}

//---------------------------------------------------------
//   handleBeamAndStemDir
//---------------------------------------------------------

static void handle_beam_and_stem_dir(ChordRest *cr, const BeamMode bm, const DirectionV sd, Beam *&beam, bool has_beaming_info,
                                     Color beam_color, const loia::String fan) {
    if (!cr) {
        return;
    }
    // create a new beam
    if (bm == BeamMode::BEGIN) {
        // if currently in a beam, delete it
        if (beam) {
            LOGD("handleBeamAndStemDir() new beam, removing previous incomplete beam %p", beam);
            remove_beam(beam);
        }
        // create a new beam
        beam = Factory::create_beam(cr->score());
        beam->set_track(cr->track());
        beam->set_direction(sd);
        color_item(beam, beam_color);
        if (!fan.empty() && fan != "none") {
            beam->set_as_feathered(fan == "rit");
        }
    }
    // add ChordRest to beam
    if (beam) {
        // verify still in the same track (if still in the same voice)
        // and in a beam ...
        // (note no check is done on correct order of beam begin/continue/end)
        // TODO: Some BEGINs are being skipped
        if (cr->track() != beam->track()) {
            LOGD("handleBeamAndStemDir() from track %zu to track %zu -> abort beam", beam->track(), cr->track());
            // reset beam mode for all elements and remove the beam
            remove_beam(beam);
        } else if (bm == BeamMode::NONE) {
            LOGD("handleBeamAndStemDir() in beam, bm BeamMode::NONE -> abort beam");
            // reset beam mode for all elements and remove the beam
            remove_beam(beam);
        } else if (!(bm == BeamMode::BEGIN || bm == BeamMode::MID || bm == BeamMode::END || bm == BeamMode::BEGIN16 ||
                     bm == BeamMode::BEGIN32)) {
            LOGD("handleBeamAndStemDir() in beam, bm %d -> abort beam", static_cast<int>(bm));
            // reset beam mode for all elements and remove the beam
            remove_beam(beam);
        } else {
            // actually add cr to the beam
            beam->add(cr);
        }
    }
    // if no beam, set stem direction on chord itself
    if (!beam) {
        to_chord(cr)->set_stem_direction(sd);
        // set beam to none if score has beaming information and note can get beam, otherwise
        // set to auto
        bool can_get_beam = (cr->duration_type().type() >= DurationType::V_EIGHTH && cr->duration_type().type() <= DurationType::V_1024TH);
        if (has_beaming_info && can_get_beam) {
            cr->set_beam_mode(BeamMode::NONE);
        } else {
            cr->set_beam_mode(BeamMode::AUTO);
        }
    }
    // terminate the current beam and add to the score
    if (beam && bm == BeamMode::END) {
        beam = nullptr;
    }
}

//---------------------------------------------------------
//   markUserAccidentals
//---------------------------------------------------------

/**
 Check for "superfluous" accidentals to mark them as USER accidentals.
 The candidate map alterMap is ordered on note address. Check it here segment after segment.
 */

static void mark_user_accidentals(const staff_idx_t first_staff, const loia::usize staves, const Key key, const Measure *measure,
                                  const loia::HashMap<Note *, int> &alter_map) {
    loia::HashMap<int, bool> acc_tmp;

    AccidentalState curr_acc;
    curr_acc.init(key);
    SegmentType st = SegmentType::CHORD_REST;
    for (engrave::score::Segment *segment = measure->first(st); segment; segment = segment->next(st)) {
        for (track_idx_t track = 0; track < staves * ::engrave::score::voices; ++track) {
            EngravingItem *e = segment->element(first_staff * ::engrave::score::voices + track);
            if (!e || !e->is_chord()) {
                continue;
            }
            Chord *chord = to_chord(e);
            for (Note *nt : chord->notes()) {
                if (engrave::base::contains(alter_map, nt)) {
                    int alter = alter_map.at(nt);
                    int ln = abs_step(nt->tpc(), nt->pitch());
                    bool error = false;
                    AccidentalVal curr_acc_val = curr_acc.accidental_val(ln, error);
                    if (error) {
                        continue;
                    }
                    if ((alter == -1 && curr_acc_val == AccidentalVal::FLAT &&
                         nt->accidental()->accidental_type() == AccidentalType::FLAT && !engrave::base::value(acc_tmp, ln, false)) ||
                        (alter == 0 && curr_acc_val == AccidentalVal::NATURAL &&
                         nt->accidental()->accidental_type() == AccidentalType::NATURAL && !engrave::base::value(acc_tmp, ln, false)) ||
                        (alter == 1 && curr_acc_val == AccidentalVal::SHARP &&
                         nt->accidental()->accidental_type() == AccidentalType::SHARP && !engrave::base::value(acc_tmp, ln, false))) {
                        nt->accidental()->set_role(AccidentalRole::USER);
                    } else if (Accidental::is_microtonal(nt->accidental()->accidental_type()) &&
                               nt->accidental()->accidental_type() < AccidentalType::END) {
                        // microtonal accidental
                        nt->accidental()->set_role(AccidentalRole::USER);
                        acc_tmp.emplace(ln, false);
                    } else {
                        acc_tmp.emplace(ln, true);
                    }
                }
            }
        }
    }
}

//---------------------------------------------------------
//   coerceGraceCue
//---------------------------------------------------------

/**
 If the mainChord is small and/or silent, the grace note should likely
 match this. Exporters tend to incorrectly omit <cue> or <type size="cue">
 from grace notes.
 */

static void coerce_grace_cue(Chord *main_chord, Chord *grace_chord) {
    if (main_chord->is_small()) {
        grace_chord->set_small(true);
    }
    bool any_plays = false;
    for (const Note *n : main_chord->notes()) {
        any_plays |= n->play();
    }
    if (!any_plays) {
        for (Note *gn : grace_chord->notes()) {
            gn->set_play(false);
        }
    }
}

//---------------------------------------------------------
//   addGraceChordsAfter
//---------------------------------------------------------

/**
 Move \a gac grace chords from grace chord list \a gcl
 to the chord \a c grace note after list
 */

static void add_grace_chords_after(Chord *c, GraceChordList &gcl, loia::usize &gac) {
    if (!c) {
        return;
    }

    while (gac > 0) {
        if (gcl.size() > 0) {
            Chord *grace_chord = engrave::base::take_first(gcl);
            loia::Vec<EngravingItem *> el = grace_chord->el().to_vec(); // copy, because modified during loop
            for (EngravingItem *e : el) {
                if (e->is_fermata()) {
                    e->set_ownership_parent(c->segment());
                    c->segment()->add(e);
                    grace_chord->remove_fermata(to_fermata(e));
                }
            }
            grace_chord->to_grace_after();
            c->add(grace_chord); // TODO check if same voice ?
            coerce_grace_cue(c, grace_chord);
            LOGD("addGraceChordsAfter chord %p grace after chord %p", c, grace_chord);
        }
        gac--;
    }
}

//---------------------------------------------------------
//   addGraceChordsBefore
//---------------------------------------------------------

/**
 Move grace chords from grace chord list \a gcl
 to the chord \a c grace note before list
 */

static void add_grace_chords_before(Chord *c, GraceChordList &gcl) {
    for (int i = static_cast<int>(gcl.size()) - 1; i >= 0; i--) {
        Chord *gc = gcl[i];
        loia::Vec<EngravingItem *> el = gc->el().to_vec(); // copy, because modified during loop
        for (EngravingItem *e : el) {
            if (e->is_fermata()) {
                e->set_ownership_parent(c->segment());
                c->segment()->add(e);
                gc->remove_fermata(to_fermata(e));
            }
        }
        c->add(gc); // TODO check if same voice ?
        coerce_grace_cue(c, gc);
    }
    gcl.clear();
}

static bool can_add_tempo_text(const Score *const score, const int tick) {
    const Measure *measure = score->tick2measure(Fraction::from_ticks(tick));
    const Segment *segment = measure ? measure->find_segment(SegmentType::CHORD_REST, Fraction::from_ticks(tick)) : nullptr;
    if (!segment) {
        return true;
    }

    for (const EngravingItem *e : segment->annotations()) {
        if (e->is_tempo_text() && to_tempo_text(e)->tempo() != Constants::default_tempo) {
            return false;
        }
    }

    return true;
}

//---------------------------------------------------------
//   measure
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure node.
 */

void MusicXmlParserPass2::measure(const loia::String &part_id, const Fraction time) {
    // "measure numbers" don't have to be actual numbers in MusicXML
    bool is_numeric_measure_number = false;
    int parsed_measure_number = 0;

    loia::StrView number_a = e_.ascii_attribute("number");
    if (!number_a.empty()) {
        if (number_a[0] == 'X') {
            is_numeric_measure_number = false;
        } else if (const auto parsed = engrave::base::text_ops::parse_int<int>(number_a)) {
            parsed_measure_number = *parsed;
            is_numeric_measure_number = true;
        } else {
            parsed_measure_number = 0;
            is_numeric_measure_number = false;
        }
    }

    //LOGD("measure %d start", parsedMeasureNumber);

    Measure *measure = find_measure(score_, time);
    if (!measure) {
        logger_->log_error(engrave::base::text_ops::arg("measure at tick %1 not found!", time.ticks()), &e_);
        skip_log_curr_elem();
        return;
    }

    if (e_.ascii_attribute("implicit") == "yes") {
        // Implicit measure: expect measure number to be unchanged.
        measure->set_exclude_from_numbering(true);
    } else {
        // Normal measure: expect number to have increased by one.
        ++measure_number_;
    }

    if (is_numeric_measure_number) {
        // Actual measure number may differ from expected value.
        measure->set_measure_number_offset(parsed_measure_number - measure_number_);
        measure_number_ = parsed_measure_number;
    }

    // set measure's RepeatFlag to none because musicXML is allowing single measure repeat and no ordering in repeat start and end barlines
    measure->set_repeat_start(false);
    measure->set_repeat_end(false);

    /* TODO: for cutaway measures, i believe we can expect the staff to continue to be cutaway until another
    * print-object="yes" attribute is found. Here is the code that does that, though I don't want to actually commit this until
    * we have the exporter dealing with this sort of stuff as well.
    *
    * When print-object="yes" is encountered, the measure will explicitly be set to visible (see MusicXmlParserPass2::staffDetails)

    MeasureBase* prevBase = measure->prev();
    if (prevBase) {
        Part* part = _pass1.getPart(partId);
        staff_idx_t staffIdx = _score->staffIdx(part);
        if (!toMeasure(prevBase)->visible(staffIdx)) {
            measure->setStaffVisible(staffIdx, false);
        }
    } */

    Fraction measure_time;                      // current time stamp within measure
    Fraction prev_time;                         // time stamp within measure previous chord
    Chord *prev_chord = 0;                      // previous chord
    Fraction measure_dura;                      // current total measure duration
    GraceChordList gcl;                         // grace chords collected sofar
    loia::usize gac = 0;                        // grace after count in the grace chord list
    Beams beams;                                // Current beam for each voice in the current part
    loia::String cv = "1";                      // current voice for chords, default is 1
    FiguredBassList fbl;                        // List of figured bass elements under a single note
    MusicXmlTupletStates tuplet_states;         // Tuplet state for each voice in the current part
    Tuplets tuplets;                            // Current tuplet for each voice in the current part
    DelayedDirectionsList delayed_directions;   // Directions to be added to score *after* collecting all and sorting
    InferredFingeringsList inferred_fingerings; // Directions to be reinterpreted as Fingerings
    ArpeggioMap arp_map;
    DelayedArpMap delayed_arps;
    HarmonyMap delayed_harmony;
    bool measure_has_coda = false;
    loia::String tempo_string; // helper for Dorico imports

    // collect candidates for courtesy accidentals to work out at measure end
    loia::HashMap<Note *, int> alter_map;

    while (e_.read_next_start_element()) {
        if (e_.name() == "attributes") {
            attributes(part_id, measure, time + measure_time);
        } else if (e_.name() == "direction") {
            MusicXmlParserDirection dir(e_, score_, pass1_, *this, logger_);
            if (!tempo_string.empty() && pass1_.exporter_software() == MusicXmlExporterSoftware::DORICO) {
                dir.set_bpm(engrave::base::text_ops::to_double(tempo_string));
                tempo_string.clear();
            }
            dir.direction(part_id, measure, time + measure_time, spanners_, delayed_directions, inferred_fingerings, delayed_harmony,
                          measure_has_coda, segnos_);
        } else if (e_.name() == "figured-bass") {
            FiguredBass *fb = figured_bass();
            if (fb) {
                fbl.push_back(fb);
            }
        } else if (e_.name() == "harmony") {
            harmony(part_id, measure, time + measure_time, delayed_harmony);
        } else if (e_.name() == "note") {
            if (!tempo_string.empty()) {
                // sound tempo="..."
                // create an invisible default TempoText
                // to prevent duplicates, only if none is present yet
                Fraction tick = time + measure_time;

                if (can_add_tempo_text(score_, tick.ticks())) {
                    double tpo = engrave::base::text_ops::to_double(tempo_string) / 60;
                    TempoText *t = Factory::create_tempo_text(score_->dummy());
                    t->set_xml_text(engrave::base::text_ops::arg(
                        "%1 = %2", TempoText::duration2tempo_text_string(TDuration(DurationType::V_QUARTER)), tempo_string));
                    t->set_visible(false);
                    t->set_tempo(tpo);
                    t->set_follow_text(true);

                    add_elem_offset(t, pass1_.track_for_part(part_id), "above", measure, tick);
                }
                tempo_string.clear();
            }

            // Correct delayed ottava tick
            if (delayed_ottava_ && delayed_ottava_->tick2() < time + measure_time) {
                handle_spanner_stop(delayed_ottava_, delayed_ottava_->track2(), time + measure_time, spanners_);
                delayed_ottava_ = nullptr;
            }
            Fraction missing_prev;
            Fraction dura;
            Fraction missing_curr;
            int alt = -10; // any number outside range of xml-tag "alter"
            // note: chord and grace note handling done in note()
            // dura > 0 if valid rest or first note of chord found
            Note *n = note(part_id, measure, time + measure_time, time + prev_time, missing_prev, dura, missing_curr, cv, gcl, gac, beams,
                           fbl, alt, tuplet_states, tuplets, arp_map, delayed_arps);
            if (n && !n->chord()->is_grace()) {
                prev_chord = n->chord(); // remember last non-grace chord
            }
            if (n && n->accidental() && n->accidental()->accidental_type() != AccidentalType::NONE) {
                alter_map.emplace(n, alt);
            }
            if (missing_prev.is_valid()) {
                measure_time += missing_prev;
            }
            if (dura.is_valid() && dura > Fraction(0, 1)) {
                prev_time = measure_time; // save time stamp last chord created
                measure_time += dura;
                if (measure_time > measure_dura) {
                    measure_dura = measure_time;
                }
            }
            if (missing_curr.is_valid()) {
                measure_time += missing_curr;
            }
            //LOGD("added note %p chord %p gac %d", n, n ? n->chord() : 0, gac);
        } else if (e_.name() == "forward") {
            Fraction dura;
            forward(dura);
            if (dura.is_valid()) {
                measure_time += dura;
                if (measure_time > measure_dura) {
                    measure_dura = measure_time;
                }
            }
        } else if (e_.name() == "backup") {
            Fraction dura;
            backup(dura);
            if (dura.is_valid()) {
                if (dura <= measure_time) {
                    measure_time -= dura;
                } else {
                    logger_->log_error("backup beyond measure start", &e_);
                    measure_time.set(0, 1);
                }
                // check if the tick position is smaller than the minimum division resolution
                // (possibly caused by rounding errors) and in that case set position to 0
                if (measure_time.is_not_zero() && (divs_ > 0) && (measure_time < Fraction(1, 4 * divs_))) {
                    logger_->log_error("backup to a fractional tick smaller than the minimum division", &e_);
                    measure_time.set(0, 1);
                }
            }
        } else if (e_.name() == "sound") {
            tempo_string = e_.attribute("tempo");
            e_.skip_current_element();
        } else if (e_.name() == "barline") {
            barline(part_id, measure, time + measure_time);
        } else if (e_.name() == "print") {
            if (score_->parts()[0] == pass1_.get_part(part_id)) {
                // only process for first part
                while (e_.read_next_start_element()) {
                    if (e_.name() == "page-layout") {
                        e_.skip_current_element(); // skip but don't log
                    } else if (e_.name() == "system-layout") {
                        e_.skip_current_element(); // skip but don't log
                    } else if (e_.name() == "staff-layout") {
                        e_.skip_current_element(); // skip but don't log
                    } else if (e_.name() == "measure-layout") {
                        measure_layout(measure);
                    } else {
                        skip_log_curr_elem();
                    }
                }
            } else {
                e_.skip_current_element();
            }
        } else {
            skip_log_curr_elem();
        }

        /*
         LOGD("mTime %s (%s) mDura %s (%s)",
         mTime.print().c_str(),
         mTime.reduced().print().c_str(),
         mDura.print().c_str(),
         mDura.reduced().print().c_str());
         */
        measure_dura.reduce();
        measure_time.reduce();
    }

    // convert remaining grace chords to grace after
    gac = gcl.size();
    add_grace_chords_after(prev_chord, gcl, gac);

    // prevent tuplets from crossing measure boundaries
    reset_tuplets(tuplets);

    // fill possible gaps in voice 1
    Part *part = pass1_.get_part(part_id); // should not fail, we only get here if the part exists
    fill_gaps_in_first_voices(measure, part);

    // Prevent any beams from extending into the next measure
    for (auto &[_, beam] : beams) {
        if (beam) {
            remove_beam(beam);
        }
    }

    // Sort and add inferred fingerings
    loia::sort(inferred_fingerings.begin(), inferred_fingerings.end(),
               // Lambda: sort by absolute value of totalY
               [](const MusicXmlInferredFingering *a, const MusicXmlInferredFingering *b) noexcept -> bool {
                   return loia::abs(a->total_y()) < loia::abs(b->total_y());
               });
    for (MusicXmlInferredFingering *inferred_fingering : inferred_fingerings) {
        if (!inferred_fingering->find_and_add_to_notes(measure)) {
            // Could not find notes to add to; print as direction
            delayed_directions.push_back(inferred_fingering->to_delayed_direction());
        }
        delete inferred_fingering;
    }

    for (auto &del_harmony : delayed_harmony) {
        HarmonyDesc harmony_desc = del_harmony.second;
        Fraction tick = Fraction::from_ticks(del_harmony.first);
        if (FretDiagram *fd = harmony_desc.fret_diagram_) {
            fd->set_track(harmony_desc.track_);
            Segment *s = measure->get_segment(SegmentType::CHORD_REST, tick);
            if (Harmony *harmony = harmony_desc.harmony_) {
                harmony->set_property(Pid::ALIGN, Align(AlignH::HCENTER, AlignV::TOP));
                harmony->set_track(harmony_desc.track_);
                fd->add(harmony);
            }
            s->add(fd);
        } else if (Harmony *harmony = harmony_desc.harmony_) {
            harmony->set_track(harmony_desc.track_);
            Segment *s = measure->get_segment(SegmentType::CHORD_REST, tick);
            s->add(harmony);
        }
    }

    // Sort and add delayed directions
    loia::sort(delayed_directions.begin(), delayed_directions.end(),
               // Lambda: sort by absolute value of totalY
               [](const MusicXmlDelayedDirectionElement *a, const MusicXmlDelayedDirectionElement *b) noexcept -> bool {
                   return loia::abs(a->total_y()) < loia::abs(b->total_y());
               });
    for (MusicXmlDelayedDirectionElement *direction : delayed_directions) {
        add_elem_offset(direction->element(), direction->track(), direction->placement(), direction->measure(), direction->tick());
        delete direction;
    }

    // TODO:
    // - how to handle _timeSigDura.isZero (shouldn't happen ?)
    // - how to handle unmetered music
    if (time_sig_dura_.is_valid() && !time_sig_dura_.is_zero()) {
        measure->set_timesig(time_sig_dura_);
    }

    // mark superfluous accidentals as user accidentals
    const staff_idx_t score_rel_staff = score_->staff_idx(part);
    const Key key = score_->staff(score_rel_staff)->key_sig_event(time).key();
    mark_user_accidentals(score_rel_staff, part->nstaves(), key, measure, alter_map);

    // multi-measure rest handling
    if (get_and_dec_multi_measure_rest_count() == 0) {
        // measure is first measure after a multi-measure rest
        measure->set_break_multi_measure_rest(true);
    }

    set_measure_repeats(score_rel_staff, measure);

    add_error(check_at_end_element(e_, "measure"));
}

//---------------------------------------------------------
//   setMeasureRepeats
//---------------------------------------------------------

/**
 Measure repeat handling, based on values set in measureStyle().
 */

void MusicXmlParserPass2::set_measure_repeats(const staff_idx_t score_rel_staff, Measure *measure) {
    for (staff_idx_t i = 0; i < nstaves_; ++i) {
        staff_idx_t staff_idx = score_rel_staff + i;
        track_idx_t track = staff2track(staff_idx);
        if (measure_repeat_num_measures_[i]) {
            // delete anything already added to measure
            score_->make_gap(measure->first(SegmentType::CHORD_REST), track, measure->stretched_len(score_->staff(staff_idx)), 0);

            if (measure_repeat_count_[i] == measure_repeat_num_measures_[i]) {
                // starting a new one, not continuing a multi-measure group
                measure_repeat_count_[i] = 1;
            } else {
                // continue building measure repeat group
                ++measure_repeat_count_[i];
            }

            if (((measure_repeat_num_measures_[i] % 2) && (measure_repeat_count_[i] - 1 == measure_repeat_num_measures_[i] / 2)) ||
                (!(measure_repeat_num_measures_[i] % 2) && (measure_repeat_count_[i] == measure_repeat_num_measures_[i] / 2))) {
                // MeasureRepeat element goes in center measure of group if odd-numbered,
                // or last measure of first half of group if even-numbered
                EditMeasureRepeat::add_measure_repeat(score_, measure->tick(), track, measure_repeat_num_measures_[i]);
            } else {
                // measures that are part of group but do not contain the element have undisplayed whole rests
                score_->add_rest(measure->tick(), track, TDuration(DurationType::V_MEASURE), 0);
            }
        } else {
            // measureStyle() hit a "stop" element most recently
            measure_repeat_count_[i] = 0;
        }
        measure->set_measure_repeat_count(measure_repeat_count_[i], staff_idx);
    }
}

//---------------------------------------------------------
//   measureLayout
//---------------------------------------------------------

void MusicXmlParserPass2::measure_layout(Measure *measure) {
    while (e_.read_next_start_element()) {
        if (e_.name() == "measure-distance") {
            const Spatium val(e_.read_double() / 10.0);
            if (!measure->prev() || !measure->prev()->is_h_box()) {
                if (auto gap = score_->insert_box(ElementType::HBOX, measure); gap && *gap) {
                    to_h_box(*gap)->set_box_width(val);
                }
            }
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   attributes
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes node.
 */

/* Notes:
 * Number of staves has already been set in pass 1
 * MusicXML order is key, time, clef
 * -> check if it is necessary to insert them in order
 */

void MusicXmlParserPass2::attributes(const loia::String &part_id, Measure *measure, const Fraction &tick) {
    while (e_.read_next_start_element()) {
        if (e_.name() == "clef") {
            clef(part_id, measure, tick);
        } else if (e_.name() == "divisions") {
            divisions();
        } else if (e_.name() == "key") {
            key(part_id, measure, tick);
        } else if (e_.name() == "measure-style") {
            measure_style(measure);
        } else if (e_.name() == "staff-details") {
            staff_details(part_id, measure);
        } else if (e_.name() == "time") {
            time(part_id, measure, tick);
        } else if (e_.name() == "transpose") {
            e_.skip_current_element(); // skip but don't log
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   setStaffLines
//---------------------------------------------------------

/**
 Set stafflines and barline span for a single staff
 */

static void set_staff_lines(Score *score, staff_idx_t staff_idx, int stafflines) {
    score->staff(staff_idx)->set_lines(Fraction(0, 1), stafflines);
    score->staff(staff_idx)->set_bar_line_to(0); // default
}

//---------------------------------------------------------
//   staffDetails
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes/staff-details node.
 */

void MusicXmlParserPass2::staff_details(const loia::String &part_id, Measure *measure) {
    //logDebugTrace("MusicXmlParserPass2::staffDetails");

    Part *part = pass1_.get_part(part_id);
    IF_ASSERT_FAILED(part) { return; }
    loia::usize staves = part->nstaves();

    loia::String str_number = e_.attribute("number");
    int n = 0; // default
    if (!str_number.empty()) {
        n = pass1_.get_music_xml_part(part_id).staff_number_to_index(engrave::base::text_ops::to_int(str_number));
        if (n < 0 || n >= int(staves)) {
            logger_->log_error(engrave::base::text_ops::arg("invalid staff-details number %1 (may be hidden)", str_number), &e_);
            n = 0;
        }
    }

    staff_idx_t staff_idx = score_->staff_idx(part) + n;

    StringData string_data;
    loia::StrView visible = e_.ascii_attribute("print-object");
    loia::StrView spacing = e_.ascii_attribute("print-spacing");
    if (visible == "no") {
        // EITHER:
        //  1) this indicates an empty staff that is hidden
        //  2) this indicates a cutaway measure. if it is a cutaway measure then print-spacing will be yes
        if (spacing == "yes") {
            measure->set_staff_visible(staff_idx, false);
        } else if (measure && !measure->has_voices(staff_idx) && measure->is_only_rests(staff_idx * ::engrave::score::voices)) {
            // measures with print-object="no" are generally exported by exporters such as dolet when empty staves are hidden.
            // for this reason, if we see print-object="no" (and no print-spacing), we can assume that this indicates we should set
            // the hide empty staves style.
            score_->style().set(Sid::HIDE_EMPTY_STAVES, true);
            score_->style().set(Sid::DONT_HIDE_STAVES_IN_FIRST_SYSTEM, false);
        } else {
            // this doesn't apply to a measure, so we'll assume the entire staff has to be hidden.
            score_->staff(staff_idx)->set_visible(false);
        }
    } else if (visible == "yes" || visible.empty()) {
        if (measure) {
            score_->staff(staff_idx)->set_visible(true);
            measure->set_staff_visible(staff_idx, true);
        }
    } else {
        logger_->log_error(loia::String("print-object should be \"yes\" or \"no\""));
    }

    int staff_lines = 0;
    while (e_.read_next_start_element()) {
        if (e_.name() == "staff-lines") {
            // save staff lines for later
            staff_lines = e_.read_int();
            // for a TAB staff also resize the string table and init with zeroes
            if (0 < staff_lines) {
                string_data.string_list() = loia::Vec<InstrString>(staff_lines);
            } else {
                logger_->log_error(engrave::base::text_ops::arg("illegal staff-lines %1", staff_lines), &e_);
            }
        } else if (e_.name() == "line-detail") {
            const Color color = Color::from_string(e_.attribute("color"));
            if (color.is_valid()) {
                score_->staff(staff_idx)->staff_type(Fraction(0, 1))->set_color(color);
            }
            if (e_.attribute("print-object") == "no") {
                score_->staff(staff_idx)->staff_type(Fraction(0, 1))->set_invisible(true);
            }
            e_.skip_current_element();
        } else if (e_.name() == "staff-tuning") {
            staff_tuning(&string_data);
        } else if (e_.name() == "staff-size") {
            const double scaling = e_.double_attribute("scaling", 100.0);
            const Spatium val(e_.read_double() / scaling);
            score_->staff(staff_idx)->set_property(Pid::MAG, scaling / 100.0);
            score_->staff(staff_idx)->set_property(Pid::LINE_DISTANCE, val);
        } else {
            skip_log_curr_elem();
        }
    }

    if (staff_lines > 0) {
        set_staff_lines(score_, staff_idx, staff_lines);
    }

    Instrument *i = part->instrument();
    if (score_->staff(staff_idx)->is_tab_staff(Fraction(0, 1))) {
        if (i->string_data()->frets() == 0) {
            string_data.set_frets(25);
        } else {
            string_data.set_frets(i->string_data()->frets());
        }
        if (string_data.strings() > 0) {
            i->set_string_data(string_data);
        }
    } else if (string_data.strings() > 0) {
        logger_->log_error("trying to change string data for non-TAB staff (not supported)", &e_);
    }
}

//---------------------------------------------------------
//   staffTuning
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes/staff-details/staff-tuning node.
 */

void MusicXmlParserPass2::staff_tuning(StringData *t) {
    //logDebugTrace("MusicXmlParserPass2::staffTuning");

    // ignore <staff-tuning> if not a TAB staff
    if (!t) {
        logger_->log_error("<staff-tuning> on non-TAB staff", &e_);
        skip_log_curr_elem();
        return;
    }

    int line = e_.int_attribute("line");
    int step = 0;
    int alter = 0;
    int octave = 0;
    while (e_.read_next_start_element()) {
        if (e_.name() == "tuning-alter") {
            alter = engrave::base::text_ops::to_int(engrave::base::text_ops::trim_unicode(e_.read_text()));
        } else if (e_.name() == "tuning-octave") {
            octave = e_.read_int();
        } else if (e_.name() == "tuning-step") {
            loia::String str_step = e_.read_text();
            const auto pos = loia::StrView("CDEFGAB").find(str_step);
            if (str_step.size() == 1 && pos && *pos < 7) {
                step = static_cast<int>(*pos);
            } else {
                logger_->log_error(engrave::base::text_ops::arg("invalid step '%1'", str_step), &e_);
            }
        } else {
            skip_log_curr_elem();
        }
    }

    if (0 < line && line <= static_cast<int>(t->string_list().size())) {
        int pitch = music_xml_step_alt_oct2_pitch(step, alter, octave);
        if (pitch >= 0) {
            t->string_list()[line - 1].pitch = pitch;
        } else {
            logger_->log_error(engrave::base::text_ops::arg("invalid string %1 tuning step/alter/oct %2/%3/%4", line, step, alter, octave),
                               &e_);
        }
    }
}

//---------------------------------------------------------
//   measureStyle
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/measure-style node.
 - Initializes the "in multi-measure rest" state
 - Set/reset the "rhythmic/slash notation" state
 */

void MusicXmlParserPass2::measure_style(Measure *measure) {
    loia::StrView staff_number_string = e_.ascii_attribute("number");

    // by default, apply to all staves in part
    int start_staff = 0;
    int end_staff = static_cast<int>(nstaves_) - 1;

    // but if a staff number was specified in the measure-style tag, use that instead
    if (!staff_number_string.empty()) {
        int staff_number = engrave::base::text_ops::parse_int<int>(staff_number_string).value_or(0);
        if (staff_number < 1 || staff_number > static_cast<int>(nstaves_)) {
            logger_->log_error(loia::String("measure-style staff number can only be int from 1 to _nstaves."));
        }
        --staff_number; // convert to 0-based
        end_staff = start_staff = staff_number;
    }

    while (e_.read_next_start_element()) {
        if (e_.name() == "multiple-rest") {
            int multiple_rest = e_.read_int();
            if (multiple_rest > 1) {
                multi_measure_rest_count_ = multiple_rest;
                score_->style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
                measure->set_break_multi_measure_rest(true);
            } else {
                logger_->log_error(engrave::base::text_ops::arg("multiple-rest %1 not supported", multiple_rest), &e_);
            }
        } else if (e_.name() == "measure-repeat") {
            loia::String start_stop = e_.attribute("type");
            // note: possible "slashes" attribute is either redundant with numMeasures or not supported by MuseScore, so ignored either way
            if (start_stop == "start") {
                int num_measures = e_.read_int();
                for (int i = start_staff; i <= end_staff; i++) {
                    measure_repeat_num_measures_[i] = num_measures;
                    measure_repeat_count_[i] =
                        num_measures; // measure repeat(s) haven't actually started yet in current measure, so this is a lie,
                                      // but if we pretend it's true then everything is set for the next measure to restart
                }
            } else { // "stop"
                for (int i = start_staff; i <= end_staff; i++) {
                    measure_repeat_num_measures_[i] = 0;
                }
                e_.skip_current_element(); // since not reading any text inside stop tag, we are done with this element
            }
        } else if (e_.name() == "slash") {
            loia::String type = e_.attribute("type");
            loia::String stems = e_.attribute("use-stems");
            measure_style_slash_ = type == "start" ? (stems == "yes" ? MusicXmlSlash::RHYTHM : MusicXmlSlash::SLASH) : MusicXmlSlash::NONE;
            e_.skip_current_element();
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   preventNegativeTick
//---------------------------------------------------------
/**
  Prevent an offset that would result in a negative tick (set offset to -tick instead, resulting in a tick of 0)
 */

static void prevent_negative_tick(const Fraction &tick, Fraction &offset, MusicXmlLogger *logger) {
    if (tick + offset < Fraction(0, 1)) {
        logger->log_error(engrave::base::text_ops::arg("illegal offset %1 at tick %2", offset.ticks(), tick.ticks()));
        offset = -tick;
    }
}

loia::String MusicXmlParserDirection::placement() const {
    if (placement_.empty() && has_total_y()) {
        return total_y() < 0 ? "above" : "below";
    } else {
        return placement_;
    }
}

static GradualTempoChangeType get_tempo_change_type_from_string(loia::String txt) {
    txt = engrave::base::text_ops::to_lower(txt);
    if (txt.contains("accel")) {
        return GradualTempoChangeType::ACCELERANDO;
    } else if (txt.contains("allarg")) {
        return GradualTempoChangeType::ALLARGANDO;
    } else if (txt == "calando") {
        return GradualTempoChangeType::CALANDO;
    } else if (txt.contains("lent")) {
        return GradualTempoChangeType::LENTANDO;
    } else if (txt == "morendo") {
        return GradualTempoChangeType::MORENDO;
    } else if (txt == "precipitando") {
        return GradualTempoChangeType::PRECIPITANDO;
    } else if (txt.contains("rall")) {
        return GradualTempoChangeType::RALLENTANDO;
    } else if (txt.contains("rit")) {
        return GradualTempoChangeType::RITARDANDO;
    } else if (txt.contains("smorz")) {
        return GradualTempoChangeType::SMORZANDO;
    } else if (txt == "stringendo") {
        return GradualTempoChangeType::STRINGENDO;
    } else {
        return GradualTempoChangeType::UNDEFINED;
    }
}

template <typename LineT>
static void terminate_inferred_line(const loia::Vec<LineT *> &lines, const Fraction &tick, const track_idx_t track, bool infer_text_type) {
    // Check staff and end any lines which are waiting
    if (infer_text_type) {
        // To avoid extending lines which aren't intended to be terminated by their end markings,
        // only extend lines to markings within 24 quarter notes
        static const Fraction max_inferred_line_len = Fraction(24, 4);
        for (TextLineBase *line : lines) {
            Fraction diff = tick - line->tick();
            if (line && line->staff_idx() == track2staff(track) && line->ticks() == Fraction(0, 1) && diff <= max_inferred_line_len) {
                line->set_track2(track);
                line->set_tick2(tick);
            }
        }
    }
}

//---------------------------------------------------------
//   direction
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction node.
 */

void MusicXmlParserDirection::direction(const loia::String &part_id, Measure *measure, const Fraction &tick, MusicXmlSpannerMap &spanners,
                                        DelayedDirectionsList &delayed_directions, InferredFingeringsList &inferred_fingerings,
                                        HarmonyMap &harmony_map, bool &measure_has_coda, SegnoStack &segnos) {
    //LOGD("direction tick %s", tick.print().c_str());

    placement_ = e_.attribute("placement");
    track_ = pass1_.track_for_part(part_id);
    bool is_vocal_staff = pass1_.is_vocal_staff(part_id);
    bool is_percussion_staff = pass1_.is_percussion_staff(part_id);
    bool is_expression_text = false;
    bool delay_ottava = pass1_.exporter_software() == MusicXmlExporterSoftware::SIBELIUS;
    system_direction_ = e_.attribute("system") == "only-top";
    //LOGD("direction track %d", track);
    loia::Vec<MusicXmlSpannerDesc> starts;
    loia::Vec<MusicXmlSpannerDesc> stops;
    bool is_dynamic_range = false;
    bool tempo_text_added = false;

    // note: file order is direction-type first, then staff
    // this means staff is still unknown when direction-type is handled
    // easiest solution is to put spanners on a stop and start list
    // and handle these after the while loop

    // note that placement is a <direction> attribute (which is currently supported by MS)
    // but the <direction-type> children also have formatting attributes
    // (currently NOT supported by MS, at least not for spanners when <direction> children)

    while (e_.read_next_start_element()) {
        if (e_.name() == "direction-type") {
            direction_type(starts, stops);
        } else if (e_.name() == "offset") {
            offset_ = pass1_.calc_ticks(e_.read_int(), pass2_.divs(), &e_);
            prevent_negative_tick(tick, offset_, logger_);
        } else if (e_.name() == "sound") {
            sound();
        } else if (e_.name() == "staff") {
            loia::String str_staff = e_.read_text();
            int staff = pass1_.get_music_xml_part(part_id).staff_number_to_index(engrave::base::text_ops::to_int(str_staff));
            if (staff >= 0) {
                track_ += staff * ::engrave::score::voices;
            }
        } else {
            skip_log_curr_elem();
        }
    }

    handle_repeats(measure, tick + offset_, measure_has_coda, segnos, delayed_directions);
    handle_nmi_cmi(measure, tick + offset_, delayed_directions);
    handle_fraction();
    handle_chord_sym(tick + offset_, harmony_map);
    handle_drum_instrument(is_percussion_staff, tick + offset_);

    // fix for Sibelius 7.1.3 (direct export) which creates metronomes without <sound tempo="..."/>:
    // if necessary, use the value calculated by metronome()
    // note: no floating point comparisons with 0 ...
    if (tpo_sound_ < 0.1 && tpo_metro_ > 0.1) {
        tpo_sound_ = tpo_metro_;
    }

    //LOGD("words '%s' rehearsal '%s' metro '%s' tpo %g",
    //       words_text_.c_str(), rehearsal_text_.c_str(), metro_text_.c_str(), tpo_sound_);

    // create text if any text was found
    if (is_lyric_bracket()) {
        return;
    } else if (is_likely_credit(tick)) {
        Text *inferred_text = add_text_to_header(TextStyleType::COMPOSER);
        if (inferred_text) {
            pass1_.set_has_inferred_header_text(true);
            hide_redundant_header_text(
                inferred_text, loia::Vec<loia::String>::of(loia::String("lyricist"), loia::String("composer"), loia::String("poet")));
        }
    } else if (is_likely_subtitle(tick)) {
        Text *inferred_text = add_text_to_header(TextStyleType::SUBTITLE);
        if (inferred_text) {
            pass1_.set_has_inferred_header_text(true);
            if (score_->meta_tag("source").empty()) {
                score_->set_meta_tag("source", inferred_text->plain_text());
            }
            hide_redundant_header_text(inferred_text, loia::Vec<loia::String>::of(loia::String("source")));
        }
    } else if (is_likely_legally_downloaded(tick)) {
        // Ignore (TBD: print to footer?)
        return;
    } else if (is_likely_tempo_text(track_)) {
        TempoText *tt = Factory::create_tempo_text(score_->dummy());
        tt->set_xml_text(words_text_ + metro_text_);
        if (tpo_sound_ > 0 && can_add_tempo_text(score_, tick.ticks())) {
            double tpo = tpo_sound_ / 60;
            tt->set_tempo(tpo);
            if (tt->plain_text().contains('=')) {
                tt->set_follow_text(true);
            }
        }
        tt->set_visible(visible_);

        pass2_.add_elem_offset(tt, track_, placement(), measure, tick + offset_);
        tempo_text_added = true;
    } else if (is_likely_tempo_line(track_)) {
        loia::String simplified_text = MScoreTextToMusicXml::to_plain_text(words_text_);
        words_text_.clear();

        GradualTempoChangeType gtc = get_tempo_change_type_from_string(simplified_text);

        GradualTempoChange *tempo_line = Factory::create_gradual_tempo_change(score_->dummy());
        tempo_line->set_tempo_change_type(gtc);
        tempo_line->set_begin_text(simplified_text);
        tempo_line->set_continue_text("");
        inferred_tempo_line_start_ = tempo_line;
    } else if (is_likely_sticking()) {
        Sticking *sticking = Factory::create_sticking(score_->dummy());
        sticking->set_xml_text(words_text_);
        if (!real_is_null(relative_x_)) {
            PointF offset = sticking->offset();
            offset.set_x(relative_x_);
            sticking->set_offset(offset);
            sticking->set_property_flags(Pid::OFFSET, PropertyFlags::UNSTYLED);
        }

        // Add element to score later, after collecting all the others and sorting by default-y
        // This allows default-y to be at least respected by the order of elements
        // We also need to check whether the chord at the current tick has a grace note. Directions can appear
        // before the note they apply to, so this may not have been read yet
        MusicXmlDelayedDirectionElement *delayed_direction =
            new MusicXmlDelayedDirectionElement(total_y(), sticking, track_, placement(), measure, tick + offset_);
        delayed_directions.push_back(delayed_direction);
    } else if (is_likely_dynamic_range()) {
        is_dynamic_range = true;
    } else if (!words_text_.empty() || !rehearsal_text_.empty() || !metro_text_.empty()) {
        TextBase *t = 0;
        if (tpo_sound_ > 0.1) {
            if (can_add_tempo_text(score_, tick.ticks())) {
                tpo_sound_ /= 60;
                t = Factory::create_tempo_text(score_->dummy());
                const loia::String raw_words_text = strip_formatting_tags(words_text_);
                loia::String sep = !metro_text_.empty() && !raw_words_text.empty() && raw_words_text.back() != ' ' ? " " : loia::String();
                t->set_xml_text(words_text_ + sep + metro_text_);
                ((TempoText *) t)->set_tempo(tpo_sound_);
                if (t->plain_text().contains('=')) {
                    ((TempoText *) t)->set_follow_text(true);
                }
                tempo_text_added = true;
            }
        } else {
            if (!words_text_.empty() || !metro_text_.empty()) {
                PlayingTechniqueType technique = PlayingTechniqueType::UNDEFINED;
                if (!play_.empty()) {
                    technique = TConv::from_xml(play_.view(), PlayingTechniqueType::UNDEFINED);
                    play_.clear();
                } else {
                    technique = get_playing_technique();
                }
                is_expression_text = words_text_.contains("<i>") && metro_text_.empty() && placement() == "below";
                if (is_expression_text) {
                    t = Factory::create_expression(score_->dummy());
                } else if (system_direction_) {
                    t = Factory::create_system_text(score_->dummy());
                } else if (technique != PlayingTechniqueType::UNDEFINED) {
                    t = Factory::create_play_tech_annotation(score_->dummy(), technique, TextStyleType::STAFF);
                } else {
                    t = Factory::create_staff_text(score_->dummy());
                }
                t->set_xml_text(words_text_ + metro_text_);
            } else {
                t = Factory::create_rehearsal_mark(score_->dummy());
                if (!rehearsal_text_.contains("<b>")) {
                    rehearsal_text_ = "<b></b>" + rehearsal_text_; // explicitly turn bold off
                }
                t->set_xml_text(rehearsal_text_);
                if (!has_default_y_) {
                    t->set_placement(PlacementV::ABOVE); // crude way to force placement TODO improve ?
                    t->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
                    t->reset_property(Pid::OFFSET);
                }
            }
        }

        if (t) {
            if (enclosure_ == "circle") {
                t->set_frame_type(FrameType::CIRCLE);
            } else if (enclosure_ == "none") {
                t->set_frame_type(FrameType::NO_FRAME);
            } else if (enclosure_ == "rectangle") {
                t->set_frame_type(FrameType::RECTANGLE);
                t->set_frame_round(0_sp);
            }

            color_item(t, color_);

            if (configuration()->import_layout()) {
                if (justify_ == "right") {
                    t->set_align(AlignH::RIGHT);
                } else if (justify_ == "center") {
                    t->set_align(AlignH::HCENTER);
                } else {
                    t->set_align(AlignH::LEFT);
                }
            }

            t->set_visible(visible_);

            if (swing_.second != 0) {
                to_staff_text_base(t)->set_swing(true);
                to_staff_text_base(t)->set_swing_parameters(
                    swing_.first, swing_.first ? swing_.second : to_staff_text_base(t)->style().style_i(Sid::SWING_RATIO));
                swing_.second = 0;
            }

            loia::String words_placement = placement_;
            // Case-based defaults
            if (words_placement.empty()) {
                if (is_vocal_staff) {
                    words_placement = "above";
                } else if (is_expression_text) {
                    words_placement = "below";
                }
            }

            loia::String fingering_str = strip_formatting_tags(words_text_);
            engrave::base::text_ops::remove_first_char(fingering_str, U'\u00A0');
            if (is_likely_fingering(fingering_str)) {
                logger_->log_debug_info(engrave::base::text_ops::arg("Inferring fingering: %1", fingering_str));
                t->set_xml_text(fingering_str);
                MusicXmlInferredFingering *inferred_fingering = new MusicXmlInferredFingering(
                    total_y(), t, fingering_str, track_, placement(), measure, tick + offset_, configuration()->need_use_default_font());
                inferred_fingerings.push_back(inferred_fingering);
            } else {
                if (has_total_y()) {
                    // Add element to score later, after collecting all the others and sorting by default-y
                    // This allows default-y to be at least respected by the order of elements
                    MusicXmlDelayedDirectionElement *delayed_direction =
                        new MusicXmlDelayedDirectionElement(total_y(), t, track_, placement(), measure, tick + offset_);
                    delayed_directions.push_back(delayed_direction);
                } else {
                    pass2_.add_elem_offset(t, track_, placement(), measure, tick + offset_);
                }
            }
        }
    } else if (tpo_sound_ > 0) {
        // direction without text but with sound tempo="..."
        // create an invisible default TempoText

        if (can_add_tempo_text(score_, tick.ticks())) {
            double tpo = tpo_sound_ / 60;
            TempoText *t = Factory::create_tempo_text(score_->dummy());
            t->set_xml_text(engrave::base::text_ops::arg(
                "%1 = %2", TempoText::duration2tempo_text_string(TDuration(DurationType::V_QUARTER)), tpo_sound_));
            t->set_visible(false);
            t->set_tempo(tpo);
            t->set_follow_text(true);

            pass2_.add_elem_offset(t, track_, placement(), measure, tick + offset_);
            tempo_text_added = true;
        }
    }

    if (tempo_text_added) {
        const InferredTempoLineStack &lines = pass2_.get_inferred_tempo_line();
        terminate_inferred_line(lines, tick + offset_, track_, configuration()->infer_text_type());
    }
    add_inferred_tempo_line(tick + offset_);

    Dynamic *first_dyn = nullptr;

    // do dynamics
    for (auto it = dynamics_list_.begin(); it != dynamics_list_.end(); ++it) {
        Dynamic *dynamic = create_imported_dynamic(score_, *it);
        // Preserve the existing direction visibility policy.
        dynamic->set_visible(visible_);

        if (is_dynamic_range) {
            if (it == dynamics_list_.begin()) {
                first_dyn = dynamic;
            } else if (it == dynamics_list_.end() - 1 && first_dyn) {
                // append hyphen and this dynamic to first
                first_dyn->set_xml_text(first_dyn->xml_text() + "<sym>dynamicCombinedSeparatorHyphen</sym>" + dynamic->xml_text());
                delete dynamic;
                continue;
            }
        }

        if (!dyna_velocity_.empty()) {
            dynamic->set_velocity(music_xml_dynamic_velocity(dyna_velocity_, 0, 0));
        }

        loia::String dynamics_placement = it->placement;
        // Case-based defaults
        if (dynamics_placement.empty()) {
            dynamics_placement = is_vocal_staff ? "above" : "below";
        }

        const InferredHairpinsStack &hairpins = pass2_.get_inferred_hairpins();
        terminate_inferred_line(hairpins, tick + offset_, track_, configuration()->infer_text_type());

        // Add element to score later, after collecting all the others and sorting by default-y
        // This allows default-y to be at least respected by the order of elements
        MusicXmlDelayedDirectionElement *delayed_direction = new MusicXmlDelayedDirectionElement(
            it->has_total_y ? it->total_y : 100, dynamic, track_, dynamics_placement, measure, tick + offset_);
        delayed_directions.push_back(delayed_direction);
    }

    add_inferred_hairpin(tick + offset_, is_vocal_staff);

    // handle the elems
    for (EngravingItem *elem : elems_) {
        // TODO (?) if (_hasDefaultY) elem->setYoff(_defaultY);
        if (has_total_y()) {
            MusicXmlDelayedDirectionElement *delayed_direction =
                new MusicXmlDelayedDirectionElement(total_y(), elem, track_, placement(), measure, tick + offset_);
            delayed_directions.push_back(delayed_direction);
        } else {
            pass2_.add_elem_offset(elem, track_, placement(), measure, tick + offset_);
        }
    }

    // handle the spanner stops first
    for (MusicXmlSpannerDesc desc : stops) {
        MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({desc.tp, desc.nr});
        if (spdesc.is_stopped) {
            logger_->log_error("spanner already stopped", &e_);
            delete desc.sp;
        } else {
            if (spdesc.is_started) {
                // Adjustments to ottavas by the offset value are unwanted
                const Fraction sp_tick = spdesc.sp && spdesc.sp->is_ottava() ? tick : tick + offset_;
                if (spdesc.sp && spdesc.sp->is_ottava() && delay_ottava) {
                    // Sibelius writes ottava ends 1 note too early
                    pass2_.set_delayed_ottava(spdesc.sp);
                    pass2_.delayed_ottava()->set_track2(track_);
                    pass2_.delayed_ottava()->set_tick2(sp_tick);
                    // need to set tick again later
                    pass2_.clear_spanner(desc);
                } else {
                    handle_spanner_stop(spdesc.sp, track_, sp_tick, spanners);
                    pass2_.clear_spanner(desc);
                }
            } else {
                spdesc.sp = desc.sp;
                const Fraction sp_tick = spdesc.sp && spdesc.sp->is_ottava() ? tick : tick + offset_;
                spdesc.tick2 = sp_tick;
                spdesc.track2 = track_;
                spdesc.is_stopped = true;
            }
        }
    }

    // then handle the spanner starts
    // TBD handle offset ?
    for (MusicXmlSpannerDesc desc : starts) {
        MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({desc.tp, desc.nr});
        if (spdesc.is_started) {
            logger_->log_error("spanner already started", &e_);
            delete desc.sp;
        } else {
            loia::String spanner_placement = placement();
            // Case-based defaults
            if (spanner_placement.empty()) {
                if (desc.sp->is_hairpin()) {
                    spanner_placement = is_vocal_staff ? "above" : "below";
                } else {
                    spanner_placement = total_y() < 0 ? "above" : "below";
                }
            }
            desc.sp->set_visible(visible_);
            if (spdesc.is_stopped) {
                pass2_.add_spanner(desc);
                // handleSpannerStart and handleSpannerStop must be called in order
                // due to allocation of elements in the map
                handle_spanner_start(desc.sp, track_, spanner_placement, tick + offset_, spanners);
                handle_spanner_stop(spdesc.sp, spdesc.track2, spdesc.tick2, spanners);
                pass2_.clear_spanner(desc);
            } else {
                pass2_.add_spanner(desc);
                handle_spanner_start(desc.sp, track_, spanner_placement, tick + offset_, spanners);
                spdesc.is_started = true;
            }
        }
    }
}

//---------------------------------------------------------
//   isLikelyCredit
//---------------------------------------------------------

bool MusicXmlParserDirection::is_likely_credit(const Fraction &tick) const {
    if (!configuration()->infer_text_type()) {
        return false;
    }
    return (tick + offset_ < Fraction(5, 1)) // Only early in the piece
           && rehearsal_text_.empty() && metro_text_.empty() && tpo_sound_ < 0.1 && is_likely_credit_text(words_text_, false);
}

//---------------------------------------------------------
//   isLyricBracket
//    Dolet exports lyric brackets as staff text,
//    which we ought not render.
//---------------------------------------------------------

bool MusicXmlParserDirection::is_lyric_bracket() const {
    if (words_text_.empty()) {
        return false;
    }

    if (!(words_text_.front() == '}' || words_text_.back() == '{')) {
        return false;
    }

    return rehearsal_text_.empty() && metro_text_.empty() && dynamics_list_.empty() && tpo_sound_ < 0.1;
}

bool MusicXmlParserDirection::is_likely_subtitle(const Fraction &tick) const {
    if (!configuration()->infer_text_type()) {
        return false;
    }
    return (tick + offset_ < Fraction(5, 1)) // Only early in the piece
           && rehearsal_text_.empty() && metro_text_.empty() && tpo_sound_ < 0.1 && is_likely_subtitle_text(words_text_, false);
}

bool MusicXmlParserDirection::is_likely_legally_downloaded(const Fraction &tick) const {
    if (!configuration()->infer_text_type()) {
        return false;
    }
    if (tick + offset_ >= Fraction(5, 1) || !rehearsal_text_.empty() || !metro_text_.empty() || tpo_sound_ >= 0.1) {
        return false;
    }

    constexpr loia::StrView prefix = "This music has been legally downloaded.";
    const auto text = words_text_.view();
    for (auto pos = text.find(prefix); pos; pos = text.find(prefix, *pos + prefix.size())) {
        const auto tail = text.substr(*pos + prefix.size());
        const loia::usize space = engrave::base::text_ops::consume_musicxml_space(tail);
        if (space && tail.substr(space).starts_with("Do not photocopy.")) {
            return true;
        }
    }
    return false;
}

bool MusicXmlParserDirection::is_likely_tempo_text(const track_idx_t track) const {
    if (!configuration()->infer_text_type() || words_text_.contains("<i>") || words_text_.contains("“") || words_text_.contains("”") ||
        placement() == "below" || track2staff(track) || words_text_.empty() || swing_.second) {
        return false;
    }

    const loia::String plain_text = MScoreTextToMusicXml::to_plain_text(words_text_);
    static const loia::Array<loia::String, 29> tempo_strs = {
        {"adag",  "alleg",  "andant", "a tempo",  "ballad", "brisk",        "determination", "dolce",      "expressive", "fast",
         "free",  "gently", "grave",  "larg",     "lento",  "stesso tempo", "lively",        "maestoso",   "moderat",    "mosso",
         "prest", "rubato", "slow",   "straight", "tango",  "tempo i",      "tenderly",      "triumphant", "vivace"}};

    for (const loia::String &str : tempo_strs) {
        if (engrave::base::text_ops::contains_ignore_case(plain_text, str)) {
            return true;
        }
    }
    return false;
}

void MusicXmlParserDirection::handle_fraction() {
    if (!configuration()->infer_text_type()) {
        return;
    }

    loia::String raw_words_text = strip_formatting_tags(words_text_);
    static const loia::Array<loia::String, 18> fracs{
        {"1/4", "1/2", "3/4", "1/7", "1/9", "1/10", "1/3", "2/3", "1/5", "2/5", "3/5", "4/5", "1/6", "5/6", "1/8", "3/8", "5/8", "7/8"}};

    for (loia::usize n = 0; n < fracs.size(); n++) {
        if (raw_words_text.contains(fracs[n])) {
            loia::usize p = n <= 2 ? 0x00BC + n : 0x2150 + n - 3;
            engrave::base::text_ops::replace_in_place(raw_words_text, fracs[n],
                                                      engrave::base::text_ops::from_ucs4(static_cast<char32_t>(p)));
            words_text_ = raw_words_text;
            return;
        }
    }
}

bool MusicXmlParserDirection::is_likely_tempo_line(const track_idx_t track) const {
    if (!configuration()->infer_text_type() || words_text_.contains("“") || words_text_.contains("”") || placement() == "below" ||
        track2staff(track) != 0 || words_text_.empty()) {
        return false;
    }

    const loia::String plain_text = MScoreTextToMusicXml::to_plain_text(words_text_);
    constexpr loia::StrView keywords[] = {"accel", "faster", "mosso", "rit", "rubato", "slower", "stretto"};
    const loia::Span<const loia::StrView> keyword_span(keywords);
    const auto text = plain_text.view();
    bool word_start = true;
    for (const auto step : loia::utf8::codepoints(plain_text.view())) {
        if (word_start && loia::any_of(keyword_span.begin(), keyword_span.end(), [&](auto keyword) {
                return engrave::base::text_ops::starts_with_ignore_case(text.substr(step.pos), keyword);
            })) {
            return true;
        }
        word_start = engrave::base::text_ops::is_musicxml_space(step.cp);
    }
    return false;
}

Text *MusicXmlParserDirection::add_text_to_header(const TextStyleType text_style_type) {
    Text *t = Factory::create_text(score_->dummy(), text_style_type);
    t->set_xml_text(loia::String(engrave::base::text_ops::trim_unicode(words_text_)));
    t->renderer()->layout_text1(t, *score_->layout_data_store());
    MeasureBase *const first_measure = score_->measures()->first();
    VBox *vbox = first_measure->is_v_box() ? to_v_box(first_measure) :
                                             MusicXmlParserPass1::create_and_add_v_box_for_credit_words(score_, Fraction(0, 1));
    double spatium = score_->style().style_d(Sid::SPATIUM);
    vbox->set_box_height(vbox->box_height() + Spatium(t->height() / spatium / 2)); // add some height
    vbox->add(t);
    return t;
}

//---------------------------------------------------------
//   hideRedundantHeaderText
//    After inferring header text, hide redundant text.
//    Redundant text is detected by checking all the
//    Text elements of the inferred text's VBox against
//    the contents of the eligible metaTags
//---------------------------------------------------------

void MusicXmlParserDirection::hide_redundant_header_text(const Text *inferred_text, const loia::Vec<loia::String> &meta_tags) {
    if (!inferred_text->parent()->is_v_box()) {
        return;
    }

    for (EngravingItem *e : to_v_box(inferred_text->parent())->el()) {
        if (e == inferred_text || !e->is_text()) {
            continue;
        }

        Text *t = to_text(e);
        for (const loia::String &meta_tag : meta_tags) {
            if (t->plain_text() == score_->meta_tag(meta_tag)) {
                t->set_visible(false);
                continue;
            }
        }
    }
}

//---------------------------------------------------------
//   directionType
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type node.
 */

void MusicXmlParserDirection::direction_type(loia::Vec<MusicXmlSpannerDesc> &starts, loia::Vec<MusicXmlSpannerDesc> &stops) {
    while (e_.read_next_start_element()) {
        const auto parsed_default_y = engrave::base::text_ops::parse_double(e_.ascii_attribute("default-y"));
        has_default_y_ = parsed_default_y.has_value();
        default_y_ = parsed_default_y.value_or(0.0) * -0.1;
        relative_x_ = e_.double_attribute("relative-x") / 10 * score_->style().spatium();
        visible_ = e_.ascii_attribute("print-object") != "no"; // only available for "metronome" and "other-direction"
        const loia::String number = e_.attribute("number");
        int n = 0;
        if (!number.empty()) {
            n = engrave::base::text_ops::to_int(number);
            if (n <= 0) {
                logger_->log_error(engrave::base::text_ops::arg("invalid number %1", number), &e_);
            } else {
                n--; // make zero-based
            }
        }
        const loia::String type = e_.attribute("type");
        color_ = Color::from_string(e_.attribute("color"));
        justify_ = e_.attribute("justify");
        if (e_.name() == "metronome") {
            metro_text_ = metronome(tpo_metro_);
        } else if (e_.name() == "words") {
            enclosure_ = e_.attribute("enclosure");
            font_family_ = e_.attribute("font-family");
            loia::String next_part =
                xmlpass2::next_part_of_formatted_string(e_, *configuration(), *score_->engraving_fonts(), pass1_.dolet());

            text_to_dynamic(next_part);
            text_to_cresc_line(next_part);
            handle_tempo(next_part);
            words_text_ += next_part;
        } else if (e_.name() == "rehearsal") {
            enclosure_ = e_.attribute("enclosure");
            if (enclosure_.empty()) {
                enclosure_ = "square"; // note different default
            }
            rehearsal_text_ += xmlpass2::next_part_of_formatted_string(e_, *configuration(), *score_->engraving_fonts(), pass1_.dolet());
        } else if (e_.name() == "harp-pedals") {
            harp_pedal();
        } else if (e_.name() == "pedal") {
            pedal(type, n, starts, stops);
        } else if (e_.name() == "octave-shift") {
            octave_shift(type, n, starts, stops);
        } else if (e_.name() == "dynamics") {
            dynamics();
        } else if (e_.name() == "bracket") {
            bracket(type, n, starts, stops);
        } else if (e_.name() == "dashes") {
            dashes(type, n, starts, stops);
        } else if (e_.name() == "wedge") {
            wedge(type, n, starts, stops);
        } else if (e_.name() == "coda") {
            const loia::String smufl = e_.attribute("smufl");
            if (!smufl.empty()) {
                words_text_ += "<sym>" + smufl + "</sym>";
            } else {
                words_text_ += "<sym>coda</sym>";
            }
            e_.skip_current_element();
        } else if (e_.name() == "segno") {
            const loia::String smufl = e_.attribute("smufl");
            if (!smufl.empty()) {
                words_text_ += "<sym>" + smufl + "</sym>";
            } else {
                words_text_ += "<sym>segno</sym>";
            }
            e_.skip_current_element();
        } else if (e_.name() == "eyeglasses") {
            words_text_ += "<sym>miscEyeglasses</sym>";
            e_.skip_current_element();
        } else if (e_.name() == "symbol") {
            const loia::String smufl = e_.read_text();
            if (!smufl.empty()) {
                words_text_ += "<sym>" + smufl + "</sym>";
            }
        } else if (e_.name() == "string-mute") {
            if (type == "on") {
                words_text_ += "<sym>stringsMuteOn</sym>";
            } else if (type == "off") {
                words_text_ += "<sym>stringsMuteOff</sym>";
            }
            e_.skip_current_element();
        } else if (e_.name() == "other-direction") {
            other_direction();
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   sound
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/sound node.
 */

void MusicXmlParserDirection::sound() {
    snd_coda_ = e_.attribute("coda");
    snd_dacapo_ = e_.attribute("dacapo");
    snd_dalsegno_ = e_.attribute("dalsegno");
    snd_fine_ = e_.attribute("fine");
    snd_segno_ = e_.attribute("segno");
    snd_to_coda_ = e_.attribute("tocoda");
    tpo_sound_ = e_.double_attribute("tempo");
    dyna_velocity_ = e_.attribute("dynamics");

    const loia::String pizz = e_.attribute("pizzicato");
    if (pizz == "yes") {
        play_ = "pizzicato";
    } else if (pizz == "no") {
        play_ = "natural";
    }

    while (e_.read_next_start_element()) {
        if (e_.name() == "play") {
            play();
        } else if (e_.name() == "swing") {
            swing();
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   play
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/sound/play node.
 */

void MusicXmlParserDirection::play() {
    while (e_.read_next_start_element()) {
        if (e_.name() == "mute") {
            const loia::String muted = e_.read_text();
            play_ = (muted == "off") ? "open" : "mute";
        } else if (e_.name() == "other-play") {
            play_ = e_.attribute("type");
            e_.skip_current_element();
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   swing
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/sound/swing node.
 */

void MusicXmlParserDirection::swing() {
    int swing_numerator = 1;
    int swing_denominator = 1;
    int swing_unit = 0;
    while (e_.read_next_start_element()) {
        if (e_.name() == "straight") {
            // unused
            e_.skip_current_element();
        } else if (e_.name() == "first") {
            swing_denominator = engrave::base::text_ops::to_int(e_.read_text());
        } else if (e_.name() == "second") {
            swing_numerator = engrave::base::text_ops::to_int(e_.read_text());
        } else if (e_.name() == "swing-type") {
            const loia::String swing_type = e_.read_text();
            if (swing_type == "eighth") {
                swing_unit = Constants::division / 2;
            } else if (swing_type == "16th") {
                swing_unit = Constants::division / 4;
            }
        } else if (e_.name() == "swing-style") {
            // unused
            e_.skip_current_element();
        } else {
            skip_log_curr_elem();
        }
    }
    swing_.first = swing_unit;
    swing_.second = (swing_numerator * 100) / swing_denominator;
}

//---------------------------------------------------------
//   dynamics
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/dynamics node.
 */

void MusicXmlParserDirection::dynamics() {
    MusicXmlDynamic dynamic = parse_dynamics_container(e_, logger_);
    // MusicXML dynamics placement is ignored in directions; the parent wins.
    dynamic.placement = placement();
    dynamic.has_total_y = has_total_y();
    dynamic.total_y = total_y();
    if (!dynamic.text.empty()) {
        dynamics_list_.push_back(dynamic);
    }
}

//---------------------------------------------------------
//   harpPedal
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/hair-pedal node.
 */

void MusicXmlParserDirection::harp_pedal() {
    const auto pedal_steps = loia::Vec<loia::String>::of(loia::String("D"), loia::String("C"), loia::String("B"), loia::String("E"),
                                                         loia::String("F"), loia::String("G"), loia::String("A"));
    const Color color = Color::from_string(e_.attribute("color"));

    HarpPedalDiagram *hpd = Factory::create_harp_pedal_diagram(score_->dummy());
    while (e_.read_next_start_element()) {
        int step_index = -1;
        PedalPosition pedpos = PedalPosition::UNSET;
        while (e_.read_next_start_element()) {
            if (e_.name() == "pedal-step") {
                const auto it = loia::find(pedal_steps.begin(), pedal_steps.end(), e_.read_text());
                step_index = static_cast<int>(it - pedal_steps.begin());
            } else if (e_.name() == "pedal-alter") {
                bool ok = false;
                const int alter = engrave::base::text_ops::to_int(engrave::base::text_ops::trim_unicode(e_.read_text()), &ok);
                if (ok && alter >= -1 && alter <= 1) {
                    pedpos = static_cast<PedalPosition>(alter + 1);
                }
            } else {
                skip_log_curr_elem();
            }
        }
        if (step_index >= 0 && step_index < harp_string_no) {
            hpd->set_pedal(static_cast<HarpStringType>(step_index), pedpos);
        }
        color_item(hpd, color);
    }
    elems_.push_back(hpd);
}

void MusicXmlParserDirection::other_direction() {
    // <other-direction> element is used to define any <direction> symbols not yet in the MusicXML format
    const loia::String smufl = e_.attribute("smufl");
    const Color color = Color::from_string(e_.attribute("color"));

    // Read smufl symbol
    if (!smufl.empty()) {
        SymId id = SymNames::sym_id_by_name(smufl, SymId::NO_SYM);
        if (id != SymId::NO_SYM) {
            Symbol *smufl_sym = Factory::create_symbol(score_->dummy());
            smufl_sym->set_sym(id);
            color_item(smufl_sym, color);
            elems_.push_back(smufl_sym);
        }
        e_.skip_current_element();
    } else {
        // TODO: Multiple sets of maps for exporters other than Dolet 6/Sibelius
        // TODO: Add more symbols from Sibelius
        loia::HashMap<loia::String, loia::String> other_direction_strings;
        if (pass1_.dolet()) {
            other_direction_strings.emplace("To Coda", "To Coda");
            other_direction_strings.emplace("Segno", "<sym>segno</sym>");
            other_direction_strings.emplace("CODA", "CODA");
        }
        static const auto other_direction_syms = [] {
            using Map = loia::HashMap<loia::String, SymId>;
            const Map::value_type entries[] = {{loia::String("Rhythm dot"), SymId::AUGMENTATION_DOT},
                                               {loia::String("Whole rest"), SymId::REST_WHOLE},
                                               {loia::String("l.v. down"), SymId::ARTIC_LAISSEZ_VIBRER_BELOW},
                                               {loia::String("8vb"), SymId::OTTAVA_BASSA_VB},
                                               {loia::String("Treble clef"), SymId::G_CLEF},
                                               {loia::String("Bass clef"), SymId::F_CLEF},
                                               {loia::String("Caesura"), SymId::CAESURA},
                                               {loia::String("Thick caesura"), SymId::CAESURA_THICK}};
            return Map::from_span(entries);
        }();
        loia::String t = e_.read_text();
        loia::String val = engrave::base::value(other_direction_strings, t);
        if (!val.empty()) {
            words_text_ += val;
        } else {
            SymId sym = engrave::base::value(other_direction_syms, t);
            Symbol *smufl_sym = Factory::create_symbol(score_->dummy());
            smufl_sym->set_sym(sym);
            color_item(smufl_sym, color);
            elems_.push_back(smufl_sym);
        }
    }
}

static loia::String get_marker_id(const loia::String &words) {
    const auto text = words.view();
    const auto first = text.find('i');
    if (!first) {
        return {};
    }
    const loia::usize end = text.find_first_not_of('i', *first).value_or(text.size());
    return loia::String(text.substr(*first, loia::min<loia::usize>(end - *first, 3)));
}

static bool consume_prefix(loia::StrView &text, loia::StrView prefix) {
    if (!text.starts_with(prefix)) {
        return false;
    }
    text.remove_prefix(prefix.size());
    return true;
}

static bool is_repeat_number(loia::StrView text) { return text.size() <= 3 && !text.find_first_not_of('i'); }

static loia::StrView skip_musicxml_spaces(loia::StrView text) {
    while (const loia::usize space = engrave::base::text_ops::consume_musicxml_space(text)) {
        text.remove_prefix(space);
    }
    return text;
}

static bool is_parenthesized(loia::StrView text) {
    return text.starts_with('(') && text.ends_with(')') && engrave::base::text_ops::find_line_break(text) == engrave::base::text_ops::npos;
}

static RepeatDirection parse_da_capo(loia::StrView text) {
    const bool full = consume_prefix(text, "capo");
    if (!full && !consume_prefix(text, "c")) {
        return {};
    }
    if (!full) {
        consume_prefix(text, ".");
    }
    if (text.empty()) {
        return {"daCapo", {}, {}, {}};
    }
    if (!consume_prefix(text, " ") && full) {
        return {};
    }
    if (text == "al fine") {
        return {"daCapoAlFine", {}, {}, {}};
    }
    if (consume_prefix(text, "al coda")) {
        consume_prefix(text, " ");
        if (is_repeat_number(text)) {
            return {"daCapoAlCoda", {}, {}, text};
        }
    }
    return {};
}

static RepeatDirection parse_dal_segno(loia::StrView text, bool allow_space_before_parenthesis) {
    const auto original = text;
    const bool full = consume_prefix(text, "segno");
    bool full_with_dot = false;
    if (full) {
        full_with_dot = consume_prefix(text, ".");
    } else if (consume_prefix(text, "s")) {
        consume_prefix(text, ".");
        consume_prefix(text, "s");
        consume_prefix(text, ".");
    } else {
        return {};
    }
    const auto segno = original.substr(0, original.size() - text.size());

    if (text.ends_with(" al fine")) {
        text.remove_suffix(8);
        consume_prefix(text, " ");
        const loia::usize length = text.find_first_not_of('i').value_or(text.size());
        const auto number = text.substr(0, length);
        text.remove_prefix(length);
        consume_prefix(text, " ");
        if (is_repeat_number(number) && (text.empty() || is_parenthesized(text))) {
            return {"dalSegnoAlFine", segno, number, {}};
        }
        return {};
    }

    constexpr loia::StrView coda_suffix = " al coda";
    if (const auto suffix = text.rfind(coda_suffix); suffix) {
        auto coda_number = text.substr(*suffix + coda_suffix.size());
        consume_prefix(coda_number, " ");
        if (!is_repeat_number(coda_number)) {
            return {};
        }

        text = text.substr(0, *suffix);
        consume_prefix(text, " ");
        const loia::usize length = text.find_first_not_of('i').value_or(text.size());
        const auto segno_number = text.substr(0, length);
        text.remove_prefix(length);
        if (allow_space_before_parenthesis) {
            consume_prefix(text, " ");
        }
        if (is_repeat_number(segno_number) && (text.empty() || is_parenthesized(text))) {
            return {"dalSegnoAlCoda", segno, segno_number, coda_number};
        }
        return {};
    }

    consume_prefix(text, " ");
    return !full_with_dot && is_repeat_number(text) ? RepeatDirection{"dalSegno", segno, text, {}} : RepeatDirection{};
}

RepeatDirection parse_repeat_direction(loia::StrView text, bool allow_space_before_parenthesis) {
    if (consume_prefix(text, "da ")) {
        return parse_da_capo(text);
    }
    if (consume_prefix(text, "dal ") || consume_prefix(text, "del ")) {
        return parse_dal_segno(text, allow_space_before_parenthesis);
    }
    if (consume_prefix(text, "d")) {
        consume_prefix(text, ".");
        consume_prefix(text, " ");
        if (auto repeat = parse_da_capo(text); !repeat.type.empty()) {
            return repeat;
        }
        return parse_dal_segno(text, allow_space_before_parenthesis);
    }
    if (text == "fine") {
        return {"fine", {}, {}, {}};
    }

    for (const loia::StrView marker : loia::Array<loia::StrView, 3>{"segno", "to coda", "coda"}) {
        auto tail = text;
        if (!consume_prefix(tail, marker)) {
            continue;
        }
        consume_prefix(tail, marker == "segno" ? " segno" : " coda");
        consume_prefix(tail, " ");
        if (is_repeat_number(tail)) {
            return {marker == "to coda" ? "toCoda" : marker, {}, {}, tail};
        }
    }
    return {};
}

loia::String MusicXmlParserDirection::match_repeat(const loia::String &plain_words) const {
    return loia::String(parse_repeat_direction(plain_words.view()).type);
}

static void add_symbols_to_coda(loia::String &words_string, const loia::String &coda_id) {
    // Append correct number of symbols to coda text
    if (!words_string.contains("<sym>coda</sym>")) {
        loia::String end = "\n";
        if (coda_id.size() > 0) {
            end.append(coda_id);
            engrave::base::text_ops::replace_in_place(end, "i", "<sym>coda</sym>");
        } else {
            end.append("<sym>coda</sym>");
        }
        words_string.append(end);
    }
}

//---------------------------------------------------------
//   isLikelyFingering
//---------------------------------------------------------

bool matches_fingering(const loia::String &fingering) {
    auto text = skip_musicxml_spaces(fingering.view());
    constexpr loia::StrView symbols = "012345pimac";
    const auto consume_dash = [](loia::StrView &line) { return consume_prefix(line, "-") || consume_prefix(line, "–"); };
    const auto line_length = [&](loia::StrView line) -> loia::usize {
        const loia::usize size = line.size();
        consume_dash(line);
        line.remove_prefix(engrave::base::text_ops::consume_musicxml_space(line));
        if (line.empty() || !symbols.contains(line.front())) {
            return 0;
        }
        line.remove_prefix(1);
        auto suffix = line;
        if (consume_dash(suffix) && !suffix.empty() && symbols.contains(suffix.front())) {
            return size - suffix.size() + 1;
        }
        return size - line.size();
    };

    loia::usize length = line_length(text);
    if (length == 0) {
        return false;
    }
    text.remove_prefix(length);
    while (text.starts_with('\n') && (length = line_length(text.substr(1))) != 0) {
        text.remove_prefix(length + 1);
    }
    return skip_musicxml_spaces(text).empty();
}

bool MusicXmlParserDirection::is_likely_fingering(const loia::String &fingering_str) const {
    return configuration()->infer_text_type() && rehearsal_text_.empty() && metro_text_.empty() && tpo_sound_ < 0.1 &&
           matches_fingering(fingering_str);
}

//---------------------------------------------------------
//   MusicXmlInferredFingering
//---------------------------------------------------------

MusicXmlInferredFingering::MusicXmlInferredFingering(double total_y, EngravingItem *element, loia::String &text, track_idx_t track,
                                                     loia::String placement, Measure *measure, Fraction tick, bool need_use_default_font)
    : total_y_(total_y), element_(element), text_(text), track_(track), placement_(placement), measure_(measure), tick_(tick),
      need_use_default_font_(need_use_default_font) {
    fingerings_ = engrave::base::text_ops::split_strings(text_, " ");
}

//---------------------------------------------------------
//   roundTick
//---------------------------------------------------------
/**
 Round tick to multiple of gcd of measure
 */

void MusicXmlInferredFingering::round_tick(Measure *measure) {
    measure->compute_ticks();
    int gcd_ticks = Fraction(1, 1).ticks();
    for (auto &s : measure->segments()) {
        if (s.is_chord_rest_type()) {
            gcd_ticks = loia::gcd(gcd_ticks, s.ticks().ticks());
        }
    }
    if (!gcd_ticks || gcd_ticks == Fraction(1, 1).ticks() || !(tick_.ticks() % gcd_ticks)) {
        return;
    }
    int rounded_tick = loia::round(static_cast<double>(tick_.ticks()) / static_cast<double>(gcd_ticks)) * (gcd_ticks);
    tick_ = Fraction::from_ticks(rounded_tick);
}

//---------------------------------------------------------
//   findAndAddToNotes
//---------------------------------------------------------
/**
 Attempts to find an eligible collection of notes to add inferred
 fingerings to. Adds notes and returns true if successful, else no-op
 and returns false.
 */
bool MusicXmlInferredFingering::find_and_add_to_notes(Measure *measure) {
    round_tick(measure);
    loia::Vec<Note *> collected_notes;
    for (track_idx_t track = track_; track < track_ + 4; ++track) {
        Chord *candidate_chord = measure->find_chord(tick(), track);
        if (candidate_chord) {
            if (candidate_chord->notes().size() >= fingerings().size()) {
                loia::Vec<Note *> candidate_notes = candidate_chord->notes().to_vec();
                add_to_notes(candidate_notes);
                return true;
            } else {
                loia::Vec<Note *> next = candidate_chord->notes().to_vec();
                next.reserve(next.size() + collected_notes.size());
                next.append_range(collected_notes.as_span());
                collected_notes = loia::move(next);
                if (collected_notes.size() >= fingerings().size()) {
                    add_to_notes(collected_notes);
                    return true;
                }
            }
        }
    }
    // No suitable notes found
    return false;
}

//---------------------------------------------------------
//   addToNotes
//---------------------------------------------------------
/**
 Add the n fingerings to the first n collected notes
 */
void MusicXmlInferredFingering::add_to_notes(loia::Vec<Note *> &notes) const {
    LOIA_DEBUG_ASSERT(notes.size() >= fingerings_.size());
    for (loia::usize i = 0; i < fingerings_.size(); ++i) {
        // Fingerings in reverse order
        add_text_to_note(-1, fingerings_[fingerings_.size() - 1 - i], placement_, "", -1, "", "", true, Color::black,
                         TextStyleType::FINGERING, notes[i]->score(), notes[i], need_use_default_font_);
    }
}

//---------------------------------------------------------
//   toDelayedDirection
//---------------------------------------------------------

MusicXmlDelayedDirectionElement *MusicXmlInferredFingering::to_delayed_direction() {
    MusicXmlDelayedDirectionElement *dd = new MusicXmlDelayedDirectionElement(total_y_, element_, track_, placement_, measure_, tick_);
    return dd;
}

//---------------------------------------------------------
//   textToDynamic
//---------------------------------------------------------
/**
 Attempts to convert text to dynamic text. No-op if unable.
 */
void MusicXmlParserDirection::text_to_dynamic(loia::String &text) {
    if (!configuration()->infer_text_type()) {
        return;
    }
    loia::String simplified_text = MScoreTextToMusicXml::to_plain_text(text);
    // Correct finale's incorrect dynamic export
    if (pass1_.exporter_software() == MusicXmlExporterSoftware::FINALE) {
        static const auto finale_dynamic_subs = [] {
            using Map = loia::HashMap<loia::String, loia::String>;
            const Map::value_type entries[] = {{"π", "pp"}, {"P", "mp"},  {"F", "mf"}, {"ƒ", "ff"}, {"Ï", "fff"},
                                               {"S", "sf"}, {"ß", "sfz"}, {"Z", "fz"}, {"Í", "fp"}};
            return Map::from_span(entries);
        }();
        if (const auto it = finale_dynamic_subs.find(simplified_text); it != finale_dynamic_subs.end()) {
            simplified_text = it->second;
        }
    }
    // We don't want to count a single 'm', 'r', 's' or 'z' as a whole dynamic
    const bool single_char_dynamic = simplified_text.size() == 1 && loia::StrView("mrsz").contains(simplified_text.view());
    // try to find a dynamic - xml representation or
    // if found add to dynamics list and set text to blank string
    if (!single_char_dynamic && TConv::dynamic_valid(simplified_text.view())) {
        DynamicType dt = TConv::from_xml(simplified_text.view(), DynamicType::OTHER);
        if (dt != DynamicType::OTHER) {
            dyna_velocity_ = engrave::base::text_ops::number(loia::round(Dynamic::dynamic_velocity(dt) / 0.9));
            MusicXmlDynamic dynamic;
            dynamic.text = Dynamic::dynamic_text(dt);
            dynamic.placement = placement();
            dynamic.enclosure = enclosure_;
            dynamic.has_total_y = has_total_y();
            dynamic.total_y = total_y();
            dynamics_list_.push_back(dynamic);
            text.clear();
        }
    }
}

void MusicXmlParserDirection::text_to_cresc_line(loia::String &text) {
    if (!configuration()->infer_text_type()) {
        return;
    }
    loia::String simplified_text = MScoreTextToMusicXml::to_plain_text(text);
    bool cresc = simplified_text.contains("cresc");
    bool dim = simplified_text.contains("dim");
    if (!cresc && !dim) {
        return;
    }

    // Create line
    text.clear();
    Hairpin *line = Factory::create_hairpin(score_->dummy());

    line->set_hairpin_type(cresc ? HairpinType::CRESC_LINE : HairpinType::DIM_LINE);
    line->set_begin_text(simplified_text);
    line->set_continue_text("");
    line->set_property(Pid::LINE_VISIBLE, false);
    inferred_hairpin_start_ = line;
}

void MusicXmlParserDirection::add_inferred_hairpin(const Fraction &tick, const bool is_vocal_staff) {
    if (!configuration()->infer_text_type() || !inferred_hairpin_start_) {
        return;
    }

    inferred_hairpin_start_->set_track(track_);
    inferred_hairpin_start_->set_tick(tick + offset_);

    loia::String spanner_placement = placement_;
    if (placement_.empty()) {
        spanner_placement = is_vocal_staff ? "above" : "below";
    }
    set_s_line_placement(inferred_hairpin_start_, spanner_placement);

    pass2_.add_inferred_hairpin(inferred_hairpin_start_);
}

void MusicXmlParserDirection::add_inferred_tempo_line(const Fraction &tick) {
    if (!configuration()->infer_text_type() || !inferred_tempo_line_start_) {
        return;
    }

    inferred_tempo_line_start_->set_track(track_);
    inferred_tempo_line_start_->set_tick(tick + offset_);

    loia::String spanner_placement = placement();

    set_s_line_placement(inferred_tempo_line_start_, spanner_placement);

    pass2_.add_inferred_tempo_line(inferred_tempo_line_start_);
}

static loia::String find_detached_repeat_number(const Measure *measure, const track_idx_t track, const Fraction tick,
                                                const loia::String &placement, DelayedDirectionsList &directions) {
    DelayedDirectionsList::iterator it;

    for (it = directions.begin(); it != directions.end(); ++it) {
        MusicXmlDelayedDirectionElement *dir = *it;
        EngravingItem *el = dir->element();
        if (dir->track() == track && dir->tick() == tick && dir->placement() == placement && el->is_text_base()) {
            const loia::String text = to_text_base(el)->plain_text();
            if (!text.empty() && text.size() <= 3 && !text.view().find_first_not_of("iI")) {
                directions.erase(it);
                delete el;
                delete dir;
                return " " + text;
            }
        }
    }

    Segment *s = measure->find_segment(SegmentType::CHORD_REST, tick);
    if (s) {
        for (EngravingItem *el : s->annotations()) {
            if (el->tick() == tick && el->track() == track && el->place_above() == (placement == "above") && el->is_text_base()) {
                const loia::String text = to_text_base(el)->plain_text();
                if (!text.empty() && text.size() <= 3 && !text.view().find_first_not_of("iI")) {
                    s->remove_annotation(el);
                    delete el;
                    return " " + text;
                }
            }
        }
    }

    return loia::String();
}

//---------------------------------------------------------
//   handleRepeats
//---------------------------------------------------------

void MusicXmlParserDirection::handle_repeats(Measure *measure, const Fraction tick, bool &measure_has_coda, SegnoStack &segnos,
                                             DelayedDirectionsList &delayed_directions) {
    // Try to recognize the various repeats
    // The explicit repeat attributes of the <sound> element are always honoured;
    // only the purely text-based fallback depends on the inferTextType preference
    loia::String repeat;
    const loia::String plain_words = MScoreTextToMusicXml::to_plain_text(engrave::base::text_ops::to_lower(words_text_));
    const loia::String words_repeat = match_repeat(plain_words);
    if (!snd_coda_.empty()) {
        repeat = "coda";
    } else if (!snd_dacapo_.empty()) {
        // the accompanying words may refine the jump type (e.g. "D.C. al Fine")
        repeat = words_repeat.starts_with("daCapo") ? words_repeat : "daCapo";
    } else if (!snd_dalsegno_.empty()) {
        repeat = words_repeat.starts_with("dalSegno") ? words_repeat : "dalSegno";
    } else if (!snd_fine_.empty()) {
        repeat = "fine";
    } else if (!snd_segno_.empty()) {
        repeat = "segno";
    } else if (!snd_to_coda_.empty()) {
        repeat = "toCoda";
    } else if (configuration()->infer_text_type()) {
        repeat = words_repeat;
    }
    // Check if repeat number has become detached
    if (repeat == "coda" || repeat == "segno") {
        words_text_ += find_detached_repeat_number(measure, track_, tick, placement(), delayed_directions);
    }

    // Check if coda is numbered by checking numerals after 'coda' or 'segno'
    if (repeat == "daCapoAlCoda" || repeat == "toCoda" || repeat == "coda") {
        coda_id_ = get_marker_id(plain_words);
    } else if (repeat == "dalSegnoAlFine" || repeat == "segno" || repeat == "dalSegno") {
        segno_id_ = get_marker_id(plain_words);
    } else if (repeat == "dalSegnoAlCoda") {
        const auto parts = parse_repeat_direction(plain_words.view(), false);
        if (parts.type == "dalSegnoAlCoda") {
            segno_id_ = loia::String(parts.segno_number);
            coda_id_ = loia::String(parts.coda_number);
            if (segno_id_.empty()) {
                for (const auto c : parts.segno_name) {
                    if (c == 's') {
                        segno_id_ += 'i';
                    }
                }
            }
        }
    }

    if (!repeat.empty()) {
        TextBase *tb = nullptr;
        if (coda_id_ == "i") {
            coda_id_.clear();
        }
        if (segno_id_ == "i") {
            segno_id_.clear();
        }
        words_text_ = TextBase::un_escape(words_text_);
        if ((repeat == "coda" || repeat == "toCoda") && measure_has_coda) {
            // If there is already a coda in the bar, discard this marker
            words_text_.clear();
            return;
        } else if ((tb = find_jump(repeat)) || (tb = find_marker(repeat))) {
            if (tb->is_marker()) {
                if (repeat == "segno") {
                    if (Marker *prev_segno = engrave::base::value(segnos, tick.ticks(), nullptr)) {
                        // If there is another segno at this tick, combine their text and increase the label
                        // eg. two segno symbols will have the label 'segnoii'
                        if (prev_segno->xml_text().contains("<sym>segno</sym>") && words_text_.contains("<sym>segno</sym>")) {
                            prev_segno->set_xml_text(prev_segno->xml_text() + " " + words_text_);
                            words_text_.clear();
                            const int segno_count = engrave::base::text_ops::count(prev_segno->xml_text(), "<sym>segno</sym>");
                            const loia::String label = loia::String::repeated('i', static_cast<loia::usize>(segno_count));
                            prev_segno->set_label(prev_segno->label() + label);

                            return;
                        }
                    } else {
                        segnos.emplace(tick.ticks(), to_marker(tb));
                    }
                } else {
                    if (repeat == "coda" || repeat == "toCoda") {
                        measure_has_coda = true;
                        add_symbols_to_coda(words_text_, coda_id_);
                    }
                }
            }

            tb->set_track(track_);
            if (!words_text_.empty()) {
                tb->set_xml_text(words_text_);
                words_text_.clear();
            } else {
                tb->set_visible(false);
            }
            // Sometimes Jumps and Markers are exported on the incorrect side
            // of the barline (i.e. end of mm. 29 vs. beginning of mm. 30).
            // This fixes that.
            bool closer_to_left = tick - measure->tick() < measure->end_tick() - tick;
            if (tb->text_style_type() == TextStyleType::REPEAT_RIGHT && closer_to_left && measure->prev_measure()) {
                measure = measure->prev_measure();
            } else if (tb->text_style_type() == TextStyleType::REPEAT_LEFT && !closer_to_left && measure->next_measure()) {
                measure = measure->next_measure();
            }
            // Temporary solution to indent codas - add a horizontal frame at start of system or midway through
            MeasureBase *prev_measure_base = measure->prev();
            bool hbox = prev_measure_base && prev_measure_base->is_h_box();
            if (tb->is_marker() && to_marker(tb)->marker_type() == MarkerType::CODA && !hbox) {
                if (auto gap = score_->insert_box(ElementType::HBOX, measure); gap && *gap) {
                    to_h_box(*gap)->set_box_width(10_sp);
                }
            }
            tb->set_visible(visible_);
            measure->add(tb);
        }
    }
}

Marker *MusicXmlParserDirection::find_marker(const loia::String &repeat) const {
    Marker *m = nullptr;
    if (repeat == "segno") {
        m = Factory::create_marker(score_->dummy());
        // note: Marker::read() also contains code to set text style based on type
        // avoid duplicated code
        // apparently this MUST be after setTextStyle
        m->set_marker_type(MarkerType::SEGNO);
        m->set_label(m->property_default(Pid::LABEL).value<loia::String>() + segno_id_);
    } else if (repeat == "coda") {
        m = Factory::create_marker(score_->dummy());
        m->set_marker_type(MarkerType::CODA);
        m->set_label(m->property_default(Pid::LABEL).value<loia::String>() + coda_id_);
    } else if (repeat == "fine") {
        m = Factory::create_marker(score_->dummy(), TextStyleType::REPEAT_RIGHT);
        m->set_marker_type(MarkerType::FINE);
        m->reset_property(Pid::LABEL);
    } else if (repeat == "toCoda") {
        m = Factory::create_marker(score_->dummy(), TextStyleType::REPEAT_RIGHT);
        m->set_marker_type(MarkerType::TOCODA);
        m->set_label(m->property_default(Pid::LABEL).value<loia::String>() + coda_id_);
    }
    return m;
}

Jump *MusicXmlParserDirection::find_jump(const loia::String &repeat) const {
    Jump *jp = nullptr;
    if (repeat == "daCapo") {
        jp = Factory::create_jump(score_->dummy());
        jp->set_jump_type(JumpType::DC);
    } else if (repeat == "daCapoAlCoda") {
        jp = Factory::create_jump(score_->dummy());
        jp->set_jump_type(JumpType::DC_AL_CODA);
        jp->set_play_until(jp->play_until() + coda_id_);
        jp->set_continue_at(jp->continue_at() + coda_id_);
    } else if (repeat == "daCapoAlFine") {
        jp = Factory::create_jump(score_->dummy());
        jp->set_jump_type(JumpType::DC_AL_FINE);
    } else if (repeat == "dalSegno") {
        jp = Factory::create_jump(score_->dummy());
        jp->set_jump_type(JumpType::DS);
        jp->set_jump_to(jp->jump_to() + segno_id_);
    } else if (repeat == "dalSegnoAlCoda") {
        jp = Factory::create_jump(score_->dummy());
        jp->set_jump_type(JumpType::DS_AL_CODA);
        jp->set_jump_to(jp->jump_to() + segno_id_);
        jp->set_play_until(jp->play_until() + coda_id_);
        jp->set_continue_at(jp->continue_at() + coda_id_);
    } else if (repeat == "dalSegnoAlFine") {
        jp = Factory::create_jump(score_->dummy());
        jp->set_jump_type(JumpType::DS_AL_FINE);
        jp->set_jump_to(jp->jump_to() + segno_id_);
    }
    return jp;
}

//---------------------------------------------------------
//   handleNmiCmi
//    Dolet strangely exports N.C. chord symbols as the
//    text direction "NmiCmi".
//---------------------------------------------------------

void MusicXmlParserDirection::handle_nmi_cmi(Measure *measure, const Fraction &tick, DelayedDirectionsList &delayed_directions) {
    if (!configuration()->infer_text_type()) {
        return;
    }
    if (!words_text_.contains("NmiCmi")) {
        return;
    }
    Harmony *ha = Factory::create_harmony(score_->dummy());
    HarmonyInfo *info = new HarmonyInfo(score_);
    info->set_root_tpc(Tpc::TPC_INVALID);
    info->set_id(-1);
    info->set_text_name("N.C.");
    ha->set_track(track_);
    ha->add_chord(info);
    MusicXmlDelayedDirectionElement *delayed_direction = new MusicXmlDelayedDirectionElement(total_y(), ha, track_, "above", measure, tick);
    delayed_directions.push_back(delayed_direction);
    engrave::base::text_ops::replace_in_place(words_text_, "NmiCmi", "N.C.");
}

static bool is_likely_chord_name(loia::StrView text) {
    if (text.empty() || !loia::StrView("abcdefg").contains(text.front())) {
        return false;
    }
    text.remove_prefix(1);
    const auto consume_accidental = [&] {
        return consume_prefix(text, "#") || consume_prefix(text, "b") || consume_prefix(text, "♯") || consume_prefix(text, "♭");
    };
    if (consume_accidental()) {
        consume_prefix(text, "\x03");
    }
    if (!consume_prefix(text, "maj") && !consume_prefix(text, "min")) {
        consume_prefix(text, "m");
    }
    if (!text.empty() && loia::StrView("769").contains(text.front())) {
        text.remove_prefix(1);
    }
    if (consume_prefix(text, "add")) {
        consume_accidental();
        if (!consume_prefix(text, "11")) {
            consume_prefix(text, "9");
        }
    } else if (consume_prefix(text, "sus")) {
        if (!text.empty() && (text.front() == '2' || text.front() == '4')) {
            text.remove_prefix(1);
        }
    }
    return text.empty() || is_parenthesized(text);
}

void MusicXmlParserDirection::handle_chord_sym(const Fraction &tick, HarmonyMap &harmony_map) {
    if (!configuration()->infer_text_type() || placement() == "below") {
        return;
    }

    const loia::String plain_words = engrave::base::text_ops::to_lower(words_text_);
    if (!is_likely_chord_name(plain_words.view())) {
        return;
    }

    Harmony *ha = Factory::create_harmony(score_->dummy());
    ha->set_harmony(words_text_);
    ha->set_track(track_);
    ha->set_placement(placement() == "above" ? PlacementV::ABOVE : PlacementV::BELOW);
    ha->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
    ha->reset_property(Pid::OFFSET);
    ha->set_visible(visible_);
    const HarmonyInfo *info = ha->chords().empty() ? nullptr : ha->chords().front();
    const ChordDescription *desc = info ? info->descr() : nullptr;
    HarmonyDesc new_harmony_desc(track_, ha, nullptr);

    const int ticks = tick.ticks();
    bool insert = true;
    for (auto itr = harmony_map.begin(); itr != harmony_map.end(); itr++) {
        if (itr->first != ticks) {
            continue;
        }
        HarmonyDesc &found_harmony_desc = itr->second;

        // Don't insert if there is a matching chord symbol
        // This symbol doesn't have a fret diagram, so no need to check that here
        if (track2staff(found_harmony_desc.track_) == track2staff(track_) && found_harmony_desc.descr() == desc) {
            insert = false;
        }
    }

    if (insert) {
        harmony_map.emplace(ticks, new_harmony_desc);
    }
    words_text_.clear();
}

loia::Optional<double> substitute_tempo_note(loia::String &words, bool sibelius, const loia::String &font_family) {
    struct TempoNote {
        loia::StrView glyph;
        loia::StrView symbol;
        DurationType duration;
    };

    static constexpr TempoNote sibelius_notes[] = {
        {"y", "<sym>metNote32ndUp</sym>", DurationType::V_32ND},
        {"x", "<sym>metNote16thUp</sym>", DurationType::V_16TH},
        {"e", "<sym>metNote8thUp</sym>", DurationType::V_EIGHTH},
        {"q", "<sym>metNoteQuarterUp</sym>", DurationType::V_QUARTER},
        {"h", "<sym>metNoteHalfUp</sym>", DurationType::V_HALF},
        {"w", "<sym>metNoteWhole</sym>", DurationType::V_WHOLE},
        {"V", "<sym>metNoteDoubleWholeSquare</sym>", DurationType::V_BREVE},
        {"W", "<sym>metNoteDoubleWhole</sym>", DurationType::V_BREVE},
    };
    static constexpr TempoNote met_times_notes[] = {
        {"Œ", "<sym>metNoteQuarterUp</sym>", DurationType::V_QUARTER},
        {"Ó", "<sym>metNoteHalfUp</sym>", DurationType::V_HALF},
    };

    loia::Span<const TempoNote> notes;
    if (sibelius) {
        notes = sibelius_notes;
    } else if (font_family == "MetTimes Plain") {
        notes = met_times_notes;
    } else {
        return loia::nullopt;
    }

    const loia::String plain = MScoreTextToMusicXml::to_plain_text(words);
    const auto text = plain.view();
    const auto last_digit = text.find_last_of("0123456789");
    if (!last_digit) {
        return loia::nullopt;
    }

    loia::Optional<double> tempo;
    loia::String result;
    loia::usize copied = 0;
    for (loia::usize line = 0; line < *last_digit;) {
        const loia::usize line_length = engrave::base::text_ops::find_line_break(text.substr(line));
        const loia::usize line_end = line_length == engrave::base::text_ops::npos ? text.size() : line + line_length;

        // Prefer the rightmost complete equation on the first matching line.
        for (loia::usize cursor = loia::min(line_end, *last_digit); cursor > line;) {
            const auto step = engrave::base::text_ops::decode_before(plain, cursor);
            const loia::usize pos = step.pos;
            cursor = pos;
            const auto glyph = text.substr(pos, step.len);
            const auto note = loia::find_if(notes.begin(), notes.end(), [&](const TempoNote &n) noexcept { return n.glyph == glyph; });
            if (note == notes.end()) {
                continue;
            }
            const bool dotted = text.substr(pos + note->glyph.size()).starts_with('.');
            const loia::usize after_note = pos + note->glyph.size() + dotted;
            auto rhs = skip_musicxml_spaces(text.substr(after_note, line_end - after_note));
            if (!consume_prefix(rhs, "=")) {
                continue;
            }
            const auto digit = loia::find_if(rhs.begin(), rhs.end(), [](char c) noexcept {
                return engrave::base::text_ops::is_unicode_digit(static_cast<unsigned char>(c));
            });
            if (digit == rhs.end()) {
                continue;
            }

            if (copied == 0) {
                rhs.remove_prefix(digit - rhs.begin());
                bool ok = false;
                const double bpm = engrave::base::text_ops::to_double(rhs.substr(0, engrave::base::text_ops::digit_count(rhs)), &ok);
                TDuration duration(note->duration);
                duration.set_dots(dotted);
                if (ok && duration.is_valid()) {
                    const auto fraction = duration.fraction();
                    tempo = 4 * fraction.numerator() * bpm / fraction.denominator();
                }
            }
            result += engrave::base::text_ops::mid(plain, copied, pos - copied);
            result += note->symbol;
            if (dotted) {
                result.append("<sym>space</sym><sym>metAugmentationDot</sym>");
            }
            copied = after_note;
            break;
        }
        line = line_end + engrave::base::text_ops::decode_at(plain, line_end).len;
    }
    if (copied != 0) {
        result += engrave::base::text_ops::mid(plain, copied);
        words = loia::move(result);
    }
    return tempo;
}

void MusicXmlParserDirection::handle_tempo(loia::String &words_string) {
    if (configuration()->infer_text_type()) {
        if (const auto tempo = substitute_tempo_note(words_string, pass1_.sib_or_dolet(), font_family_)) {
            tpo_metro_ = *tempo;
        }
    }
}

static bool is_sticking_text(loia::StrView text) { return !text.empty() && !text.find_first_not_of("lrbLRB"); }

bool MusicXmlParserDirection::is_likely_sticking() {
    if (!configuration()->infer_text_type()) {
        return false;
    }

    loia::String plain_words = MScoreTextToMusicXml::to_plain_text(words_text_);
    return is_sticking_text(plain_words.view()) && rehearsal_text_.empty() && metro_text_.empty() && tpo_sound_ < 0.1;
}

bool MusicXmlParserDirection::is_likely_dynamic_range() const {
    if (!configuration()->infer_text_type()) {
        return false;
    }

    const loia::String raw_words_text = strip_formatting_tags(words_text_);

    // If there are two dynamics and a hyphen in a single direction node, this is most likely something like "mp-f"
    return (raw_words_text == "-" || raw_words_text == "—") && dynamics_list_.size() == 2;
}

PlayingTechniqueType infer_playing_technique(const loia::String &words_text) {
    const loia::String simplified = engrave::base::text_ops::to_lower(MScoreTextToMusicXml::to_plain_text(words_text));
    loia::String plain_words;
    plain_words.reserve(simplified.size());
    for (const auto step : loia::utf8::codepoints(simplified.view())) {
        if (step.cp != U'.' && step.cp != U',' && step.cp != U';' && step.cp != U':') {
            engrave::base::text_ops::append_char(plain_words, step.cp);
        }
    }

    // Ordered longest-first so specific phrases match before their substrings
    // (e.g. "without mute" before "mute", "con sord" before "ord")
    static constexpr loia::Array<loia::Pair<loia::StrView, PlayingTechniqueType>, 27> text_to_play_technique_type = {{
        {"palm mute", PlayingTechniqueType::UNDEFINED}, {"palmmute", PlayingTechniqueType::UNDEFINED},
        {"without mute", PlayingTechniqueType::OPEN},   {"distortion", PlayingTechniqueType::DISTORTION},
        {"senza sord", PlayingTechniqueType::OPEN},     {"harmonics", PlayingTechniqueType::HARMONICS},
        {"overdrive", PlayingTechniqueType::OVERDRIVE}, {"sul pont", PlayingTechniqueType::SUL_PONTICELLO},
        {"sul tast", PlayingTechniqueType::SUL_TASTO},  {"con sord", PlayingTechniqueType::MUTE},
        {"detache", PlayingTechniqueType::DETACHE},     {"martele", PlayingTechniqueType::MARTELE},
        {"natural", PlayingTechniqueType::NATURAL},     {"no mute", PlayingTechniqueType::OPEN},
        {"unmuted", PlayingTechniqueType::OPEN},        {"vibrato", PlayingTechniqueType::VIBRATO},
        {"legato", PlayingTechniqueType::LEGATO},       {"normal", PlayingTechniqueType::NATURAL},
        {"legno", PlayingTechniqueType::COL_LEGNO},     {"open", PlayingTechniqueType::OPEN},
        {"arco", PlayingTechniqueType::NATURAL},        {"jazz", PlayingTechniqueType::JAZZ_TONE},
        {"mute", PlayingTechniqueType::MUTE},           {"pizz", PlayingTechniqueType::PIZZICATO},
        {"sord", PlayingTechniqueType::MUTE},           {"trem", PlayingTechniqueType::TREMOLO},
        {"ord", PlayingTechniqueType::NATURAL},
    }};

    const auto view = plain_words.view();
    for (const auto &[phrase, technique] : text_to_play_technique_type) {
        if (view.contains(phrase)) {
            return technique;
        }
    }

    return PlayingTechniqueType::UNDEFINED;
}

PlayingTechniqueType MusicXmlParserDirection::get_playing_technique() const {
    if (!configuration()->infer_text_type()) {
        return PlayingTechniqueType::UNDEFINED;
    }

    return infer_playing_technique(words_text_);
}

void MusicXmlParserDirection::handle_drum_instrument(bool is_perc, Fraction tick) const {
    if (!configuration()->infer_text_type() || words_text_.empty() || !rehearsal_text_.empty() || !metro_text_.empty() ||
        tpo_sound_ > 0.1 || !is_perc) {
        return;
    }

    loia::String without_to;
    const auto text = words_text_.view();
    for (loia::usize i = 0; i < text.size();) {
        if (engrave::base::text_ops::starts_with_ignore_case(text.substr(i), "to ")) {
            i += 3;
        } else {
            const auto step = engrave::base::text_ops::decode_at(words_text_, i);
            engrave::base::text_ops::append_char(without_to, step.cp);
            i += step.len;
        }
    }
    loia::String without_parentheses;
    const auto view = without_to.view();
    for (loia::usize line = 0; line < view.size();) {
        const loia::usize end = view.find_first_of("\r\n", line).value_or(view.size());
        const auto part = view.substr(line, end - line);
        const auto open = part.find('(');
        const auto close = part.rfind(')');
        if (open && close && *open < *close) {
            without_parentheses += part.substr(0, *open);
            without_parentheses += part.substr(*close + 1);
        } else {
            without_parentheses += part;
        }
        if (end != view.size()) {
            without_parentheses += view[end];
        }
        line = end + 1;
    }
    const loia::String plain_words = MScoreTextToMusicXml::to_plain_text(without_parentheses);

    const InstrumentTemplate *it = search_template_for_instr_name_list(loia::Vec<loia::String>::of(plain_words), true, false);

    // Ignore marching percussion, as these won't map correctly to the standard drumkit
    if (it && it->family_id() != "batterie") {
        int pitch = it->use_drumset && it->drumset ? it->drumset->next_pitch(0) : 0;

        // Text under the staff will be for voice 2 and 4 even if it's in voice 1
        track_idx_t track = placement() == "below" && !(track_ & 1) ? track_ + 1 : track_;

        InferredPercInstr instr = InferredPercInstr(pitch, track, it->id, tick);
        pass2_.add_inferred_perc_instr(instr);
    }
}

//---------------------------------------------------------
//   bracket
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/bracket node.
 */

void MusicXmlParserDirection::bracket(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts,
                                      loia::Vec<MusicXmlSpannerDesc> &stops) {
    const loia::StrView line_end = e_.ascii_attribute("line-end");
    const loia::StrView line_type = e_.ascii_attribute("line-type");
    const loia::StrView end_length = e_.ascii_attribute("end-length");
    const bool is_wavy = line_type == "wavy";
    const ElementType element_type = is_wavy ? ElementType::TRILL : ElementType::TEXTLINE;
    const MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({element_type, number});
    if (type == "start") {
        if (spanner_exists(starts, number, element_type)) {
            logger_->log_error(engrave::base::text_ops::arg("%1 with number %2 already started",
                                                            engrave::base::text_ops::from_ascii(TConv::to_xml(element_type)), number),
                               &e_);
            e_.skip_current_element();
            return;
        }
        SLine *sline = spdesc.is_stopped ? spdesc.sp : 0;
        if ((sline && sline->is_trill()) || (!sline && is_wavy)) {
            if (!sline) {
                sline = Factory::create_trill(score_->dummy());
            }
            Trill *trill = to_trill(sline);
            trill->set_trill_type(TrillType::PRALLPRALL_LINE);

            if (!line_end.empty() && line_end != "none") {
                logger_->log_error(loia::String("line-end not supported for line-type \"wavy\""));
            }
        } else if ((sline && sline->is_text_line()) || (!sline && !is_wavy)) {
            if (!sline) {
                sline = Factory::create_text_line(score_->dummy());
                sline->set_system_flag(system_direction_);
            }
            TextLine *text_line = to_text_line(sline);
            // if (placement.empty()) placement = "above";  // TODO ? set default

            if (!end_length.empty()) {
                double length = engrave::base::text_ops::parse_double(end_length).value_or(0.0);
                text_line->set_begin_hook_height(Spatium(line_end == "both" ? length / 20 : length / 10));
                text_line->set_property_flags(Pid::BEGIN_HOOK_HEIGHT, PropertyFlags::UNSTYLED);
            }
            if (line_end == "up") {
                text_line->set_begin_hook_type(HookType::HOOK_90);
            } else if (line_end == "down") {
                text_line->set_begin_hook_type(HookType::HOOK_90);
                text_line->set_begin_hook_height(-1 * text_line->begin_hook_height());
            } else if (line_end == "both") {
                text_line->set_begin_hook_type(HookType::HOOK_90T);
            } else if (line_end == "arrow") {
                text_line->set_begin_hook_type(HookType::ARROW_FILLED);
            } else if (line_end == "none") {
                text_line->set_begin_hook_type(HookType::NONE);
            }

            // hack: combine with a previous words element
            if (!words_text_.empty()) {
                // TextLine supports only limited formatting, remove all (compatible with 1.3)
                text_line->set_begin_text(MScoreTextToMusicXml::to_plain_text(words_text_));
                words_text_.clear();
            }

            if (line_type == "solid") {
                text_line->set_line_style(LineType::SOLID);
                text_line->set_property_flags(Pid::LINE_STYLE, PropertyFlags::UNSTYLED);
            } else if (line_type == "dashed") {
                text_line->set_line_style(LineType::DASHED);
                text_line->set_property_flags(Pid::LINE_STYLE, PropertyFlags::UNSTYLED);
            } else if (line_type == "dotted") {
                text_line->set_line_style(LineType::DOTTED);
                text_line->set_property_flags(Pid::LINE_STYLE, PropertyFlags::UNSTYLED);
            } else if (line_type != "wavy") {
                logger_->log_error(
                    engrave::base::text_ops::arg("unsupported line-type: %1", engrave::base::text_ops::from_ascii(line_type)), &e_);
            }
            color_item(text_line, Color::from_string(e_.attribute("color")));
        }

        starts.push_back(MusicXmlSpannerDesc(sline, element_type, number));
    } else if (type == "stop") {
        if (spanner_exists(stops, number, element_type)) {
            logger_->log_error(engrave::base::text_ops::arg("%1 with number %2 already stopped",
                                                            engrave::base::text_ops::from_ascii(TConv::to_xml(element_type)), number),
                               &e_);
            e_.skip_current_element();
            return;
        }
        SLine *sline = spdesc.is_started ? spdesc.sp : 0;
        if ((sline && sline->is_trill()) || (!sline && is_wavy)) {
            if (!sline) {
                sline = Factory::create_trill(score_->dummy());
            }
            if (!line_end.empty() && line_end != "none") {
                logger_->log_error(loia::String("line-end not supported for line-type \"wavy\""));
            }
        } else if ((sline && sline->is_text_line()) || (!sline && !is_wavy)) {
            if (!sline) {
                sline = Factory::create_text_line(score_->dummy());
            }
            TextLine *text_line = to_text_line(sline);

            if (!end_length.empty()) {
                double length = engrave::base::text_ops::parse_double(end_length).value_or(0.0);
                text_line->set_end_hook_height(Spatium(line_end == "both" ? length / 20 : length / 10));
                text_line->set_property_flags(Pid::END_HOOK_HEIGHT, PropertyFlags::UNSTYLED);
            }
            if (line_end == "up") {
                text_line->set_end_hook_type(HookType::HOOK_90);
            } else if (line_end == "down") {
                text_line->set_end_hook_type(HookType::HOOK_90);
                text_line->set_end_hook_height(-1 * text_line->end_hook_height());
            } else if (line_end == "both") {
                text_line->set_end_hook_type(HookType::HOOK_90T);
            } else if (line_end == "arrow") {
                text_line->set_end_hook_type(HookType::ARROW_FILLED);
            } else if (line_end == "none") {
                text_line->set_end_hook_type(HookType::NONE);
            }
        }

        stops.push_back(MusicXmlSpannerDesc(sline, element_type, number));
    }
    e_.skip_current_element();
}

//---------------------------------------------------------
//   dashes
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/dashes node.
 */

void MusicXmlParserDirection::dashes(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts,
                                     loia::Vec<MusicXmlSpannerDesc> &stops) {
    const MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({ElementType::HAIRPIN, number});
    if (type == "start") {
        if (spanner_exists(starts, number, ElementType::HAIRPIN)) {
            logger_->log_error(engrave::base::text_ops::arg("hairpin with number %1 already started", number), &e_);
            e_.skip_current_element();
            return;
        }
        TextLineBase *b = spdesc.is_stopped ? to_text_line_base(spdesc.sp) : Factory::create_text_line(score_->dummy());
        // if (placement.empty()) placement = "above";  // TODO ? set default

        // hack: combine with a previous words element
        if (!words_text_.empty()) {
            // TextLine supports only limited formatting, remove all (compatible with 1.3)
            loia::String simplified_text = MScoreTextToMusicXml::to_plain_text(words_text_);
            if (is_likely_tempo_line(track_)) {
                b = Factory::create_gradual_tempo_change(score_->dummy());
                GradualTempoChangeType gtc = get_tempo_change_type_from_string(simplified_text);
                to_gradual_tempo_change(b)->set_tempo_change_type(gtc);
            }
            b->set_begin_text(simplified_text);
            words_text_.clear();
        }

        b->set_begin_hook_type(HookType::NONE);
        b->set_end_hook_type(HookType::NONE);
        b->set_line_style(LineType::DASHED);
        // TODO brackets and dashes now share the same storage
        // because they both use ElementType::TEXTLINE
        // use MusicXML specific type instead
        starts.push_back(MusicXmlSpannerDesc(b, ElementType::TEXTLINE, number));
    } else if (type == "stop") {
        if (spanner_exists(stops, number, ElementType::HAIRPIN)) {
            logger_->log_error(engrave::base::text_ops::arg("hairpin with number %1 already stopped", number), &e_);
            e_.skip_current_element();
            return;
        }
        TextLineBase *b = spdesc.is_started ? to_text_line_base(spdesc.sp) : Factory::create_text_line(score_->dummy());
        stops.push_back(MusicXmlSpannerDesc(b, ElementType::TEXTLINE, number));
    }
    e_.skip_current_element();
}

//---------------------------------------------------------
//   octaveShift
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/octave-shift node.
 */

void MusicXmlParserDirection::octave_shift(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts,
                                           loia::Vec<MusicXmlSpannerDesc> &stops) {
    const MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({ElementType::OTTAVA, number});
    if (type == "up" || type == "down") {
        if (spanner_exists(starts, number, ElementType::OTTAVA)) {
            logger_->log_error(engrave::base::text_ops::arg("ottava with number %1 already started", number), &e_);
            e_.skip_current_element();
            return;
        }
        int ottavasize = e_.int_attribute("size");
        if (!(ottavasize == 8 || ottavasize == 15 || ottavasize == 22)) {
            logger_->log_error(engrave::base::text_ops::arg("unknown octave-shift size %1", ottavasize), &e_);
        } else {
            Ottava *o = spdesc.is_stopped ? to_ottava(spdesc.sp) : Factory::create_ottava(score_->dummy());

            if (type == "down") {
                placement_ = placement_.empty() ? "above" : placement_;
                if (ottavasize == 8) {
                    o->set_ottava_type(OttavaType::OTTAVA_8VA);
                } else if (ottavasize == 15) {
                    o->set_ottava_type(OttavaType::OTTAVA_15MA);
                } else if (ottavasize == 22) {
                    o->set_ottava_type(OttavaType::OTTAVA_22MA);
                }
            } else if (type == "up") {
                placement_ = placement_.empty() ? "below" : placement_;
                if (ottavasize == 8) {
                    o->set_ottava_type(OttavaType::OTTAVA_8VB);
                } else if (ottavasize == 15) {
                    o->set_ottava_type(OttavaType::OTTAVA_15MB);
                } else if (ottavasize == 22) {
                    o->set_ottava_type(OttavaType::OTTAVA_22MB);
                }
            }

            color_item(o, Color::from_string(e_.attribute("color")));

            starts.push_back(MusicXmlSpannerDesc(o, ElementType::OTTAVA, number));
        }
    } else if (type == "stop") {
        if (spanner_exists(stops, number, ElementType::OTTAVA)) {
            logger_->log_error(engrave::base::text_ops::arg("ottava with number %1 already stopped", number), &e_);
            e_.skip_current_element();
            return;
        }
        Ottava *o = spdesc.is_started ? to_ottava(spdesc.sp) : Factory::create_ottava(score_->dummy());
        stops.push_back(MusicXmlSpannerDesc(o, ElementType::OTTAVA, number));
    }
    e_.skip_current_element();
}

//---------------------------------------------------------
//   pedal
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/pedal node.
 */

void MusicXmlParserDirection::pedal(const loia::String &type, const int /* number */, loia::Vec<MusicXmlSpannerDesc> &starts,
                                    loia::Vec<MusicXmlSpannerDesc> &stops) {
    const int number{0};
    loia::StrView line = e_.ascii_attribute("line");
    loia::String sign = e_.attribute("sign");
    const Color color = Color::from_string(e_.attribute("color"));

    // We have found that many exporters omit "sign" even when one is originally present,
    // therefore we will default to "yes", even though this is technically against the spec.
    bool override_default_sign = true; // TODO: set this flag based on the exporting software
    if (sign.empty()) {
        if (line != "yes" || (override_default_sign && type == "start")) {
            sign = "yes"; // MusicXML 2.0 compatibility
        } else if (line == "yes") {
            sign = "no"; // MusicXML 2.0 compatibility
        }
    }
    MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({ElementType::PEDAL, number});
    if (type == "start" || type == "resume" || type == "sostenuto") {
        if (spdesc.is_started && !spdesc.is_stopped) {
            // Previous pedal unterminated
            // if previous pedal was a change, create a new change instead of a new pedal start
            if (to_pedal(spdesc.sp)->begin_hook_type() == HookType::HOOK_45) {
                Pedal *p = Factory::create_pedal(score_->dummy());
                p->set_begin_hook_type(HookType::HOOK_45);
                p->set_end_hook_type(HookType::HOOK_90);
                if (line == "yes") {
                    p->set_line_visible(true);
                } else {
                    p->set_line_visible(false);
                }
                if (sign == "no") {
                    p->set_begin_text("");
                    p->set_continue_text("");
                    p->set_end_text("");
                }
                color_item(p, color);
                starts.push_back(MusicXmlSpannerDesc(p, ElementType::PEDAL, number));
                e_.skip_current_element();

                return;
            } else {
                // likely an unrecorded "discontinue", so delete the line.
                pass2_.delete_handled_spanner(spdesc.sp);
                spdesc.is_started = false;
            }
        }
        Pedal *p = spdesc.is_stopped ? to_pedal(spdesc.sp) : Factory::create_pedal(score_->dummy());
        if (line == "yes") {
            p->set_line_visible(true);
        } else {
            p->set_line_visible(false);
        }
        if (!p->line_visible() || sign == "yes") {
            p->set_begin_text(score_->style().style_st(Sid::PEDAL_TEXT));
            p->set_continue_text(score_->style().style_st(Sid::PEDAL_CONTINUE_TEXT));
            if (type == "sostenuto") {
                p->set_begin_text("<sym>keyboardPedalSost</sym>");
                p->set_continue_text("<sym>keyboardPedalParensLeft</sym><sym>keyboardPedalSost</sym><sym>keyboardPedalParensRight</sym>");
            }
        } else {
            p->set_begin_text("");
            p->set_continue_text("");
            p->set_begin_hook_type(type == "resume" ? HookType::NONE : HookType::HOOK_90);
        }
        p->set_end_hook_type(HookType::NONE);
        color_item(p, color);
        starts.push_back(MusicXmlSpannerDesc(p, ElementType::PEDAL, number));
    } else if (type == "stop" || type == "discontinue") {
        Pedal *p = spdesc.is_started ? to_pedal(spdesc.sp) : Factory::create_pedal(score_->dummy());
        if (line == "yes") {
            p->set_line_visible(true);
        } else if (line == "no") {
            p->set_line_visible(false);
        }
        if ((!p->line_visible() || sign == "yes") && p->end_hook_type() == HookType::NONE) {
            p->set_end_text("<sym>keyboardPedalUp</sym>");
        } else {
            p->set_end_hook_type(type == "discontinue" ? HookType::NONE : HookType::HOOK_90);
        }
        stops.push_back(MusicXmlSpannerDesc(p, ElementType::PEDAL, number));
    } else if (type == "change") {
        // pedal change is implemented as two separate pedals
        // first stop the first one
        if (spdesc.is_started && !spdesc.is_stopped) {
            Pedal *p = to_pedal(spdesc.sp);
            p->set_end_hook_type(HookType::HOOK_45);
            if (line == "yes") {
                p->set_line_visible(true);
            } else if (line == "no") {
                p->set_line_visible(false);
            }
            stops.push_back(MusicXmlSpannerDesc(p, ElementType::PEDAL, number));
        } else {
            logger_->log_error(loia::String("\"change\" type pedal created without existing pedal"), &e_);
        }
        // then start a new one
        Pedal *p = Factory::create_pedal(score_->dummy());
        p->set_begin_hook_type(HookType::HOOK_45);
        p->set_end_hook_type(HookType::HOOK_90);
        if (line == "yes") {
            p->set_line_visible(true);
        } else {
            p->set_line_visible(false);
        }
        if (sign == "no") {
            p->set_begin_text("");
            p->set_continue_text("");
        }
        color_item(p, color);
        starts.push_back(MusicXmlSpannerDesc(p, ElementType::PEDAL, number));
    } else if (type == "continue") {
        // ignore
    } else {
        LOGD("unknown pedal type %s", type.c_str());
    }

    e_.skip_current_element();
}

//---------------------------------------------------------
//   wedge
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/wedge node.
 */

void MusicXmlParserDirection::wedge(const loia::String &type, const int number, loia::Vec<MusicXmlSpannerDesc> &starts,
                                    loia::Vec<MusicXmlSpannerDesc> &stops) {
    loia::StrView niente = e_.ascii_attribute("niente");
    const MusicXmlExtendedSpannerDesc &spdesc = pass2_.get_spanner({ElementType::HAIRPIN, number});
    if (type == "crescendo" || type == "diminuendo") {
        if (spanner_exists(starts, number, ElementType::HAIRPIN)) {
            logger_->log_error(engrave::base::text_ops::arg("hairpin with number %1 already started", number), &e_);
            e_.skip_current_element();
            return;
        }
        Hairpin *h = spdesc.is_stopped ? to_hairpin(spdesc.sp) : Factory::create_hairpin(score_->dummy());
        h->set_hairpin_type(type == "crescendo" ? HairpinType::CRESC_HAIRPIN : HairpinType::DIM_HAIRPIN);
        if (niente == "yes") {
            h->set_hairpin_circled_tip(true);
        }
        color_item(h, Color::from_string(e_.attribute("color")));
        loia::StrView line_type = e_.ascii_attribute("line-type");
        if (line_type == "dashed") {
            h->set_line_style(LineType::DASHED);
        } else if (line_type == "dotted") {
            h->set_line_style(LineType::DOTTED);
        }
        const loia::String spread = e_.attribute("spread");
        if (!spread.empty() && configuration()->import_layout()) {
            const Spatium val(engrave::base::text_ops::to_double(spread) / 10.0);
            h->set_hairpin_height(val);
        }
        starts.push_back(MusicXmlSpannerDesc(h, ElementType::HAIRPIN, number));
    } else if (type == "stop") {
        if (spanner_exists(stops, number, ElementType::HAIRPIN)) {
            logger_->log_error(engrave::base::text_ops::arg("hairpin with number %1 already stopped", number), &e_);
            e_.skip_current_element();
            return;
        }
        Hairpin *h = spdesc.is_started ? to_hairpin(spdesc.sp) : Factory::create_hairpin(score_->dummy());
        if (niente == "yes") {
            h->set_hairpin_circled_tip(true);
        }
        stops.push_back(MusicXmlSpannerDesc(h, ElementType::HAIRPIN, number));
    }
    e_.skip_current_element();
}

//---------------------------------------------------------
//   toString
//---------------------------------------------------------

loia::String MusicXmlExtendedSpannerDesc::to_string() const {
    loia::String sp_str = sp ? loia::String(sp->eid().to_string()) : "null";
    return engrave::base::text_ops::arg("sp %1 tp %2 tick2 %3 track2 %4 %5 %6", sp_str, tick2.to_string(), static_cast<int>(track2),
                                        is_started ? "started" : "", is_stopped ? "stopped" : "");
}

//---------------------------------------------------------
//   addSpanner
//---------------------------------------------------------

void MusicXmlParserPass2::add_spanner(const MusicXmlSpannerDesc &d) {
    MusicXmlExtendedSpannerDesc &spdesc = get_spanner(d);
    spdesc.sp = d.sp;
}

//---------------------------------------------------------
//   getSpanner
//---------------------------------------------------------

MusicXmlExtendedSpannerDesc &MusicXmlParserPass2::get_spanner(const MusicXmlSpannerDesc &d) {
    if (d.tp == ElementType::HAIRPIN && 0 <= d.nr && d.nr < ::engrave::io::musicxml::max_number_level) {
        return hairpins_[d.nr];
    } else if (d.tp == ElementType::OTTAVA && 0 <= d.nr && d.nr < ::engrave::io::musicxml::max_number_level) {
        return ottavas_[d.nr];
    } else if (d.tp == ElementType::PEDAL && 0 == d.nr) {
        return pedal_;
    } else if ((d.tp == ElementType::TEXTLINE || d.tp == ElementType::TRILL) && 0 <= d.nr &&
               d.nr < ::engrave::io::musicxml::max_number_level) {
        return brackets_[d.nr];
    }
    logger_->log_error(engrave::base::text_ops::arg("invalid number %1", d.nr + 1), &e_);
    return dummy_new_music_xml_spanner_desc_;
}

//---------------------------------------------------------
//   clearSpanner
//---------------------------------------------------------

void MusicXmlParserPass2::clear_spanner(const MusicXmlSpannerDesc &d) {
    MusicXmlExtendedSpannerDesc &spdesc = get_spanner(d);
    spdesc = {};
}

//---------------------------------------------------------
//   deleteHandledSpanner
//---------------------------------------------------------
/**
 Delete a spanner that's already been added to _spanners.
 This is used to remove pedal markings that are never stopped
 */

void MusicXmlParserPass2::delete_handled_spanner(SLine *const &spanner) {
    engrave::base::remove(spanners_, spanner);
    delete spanner;
}

InferredPercInstr MusicXmlParserPass2::inferred_perc_instr(const Fraction &tick, const track_idx_t track_idx) {
    InferredPercInstr instr = InferredPercInstr();

    for (InferredPercList::iterator iter = inferred_perc_.begin(); iter != inferred_perc_.end();) {
        if (iter->tick == tick && iter->track == track_idx) {
            instr = *iter;
            iter = inferred_perc_.erase(iter);
            break;
        } else {
            ++iter;
        }
    }

    return instr;
}

//---------------------------------------------------------
//   metronome
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/direction/direction-type/metronome node.
 Convert to text and set r to calculated tempo.
 */

loia::String MusicXmlParserDirection::metronome(double &r) {
    r = 0;
    loia::String tempo_text;
    loia::String per_minute;
    bool parenth = e_.ascii_attribute("parentheses") == "yes";

    if (parenth) {
        tempo_text += "(";
    }

    TDuration dur1;
    TDuration dur2;

    while (e_.read_next_start_element()) {
        if (e_.name() == "metronome-note" || e_.name() == "metronome-relation") {
            skip_log_curr_elem();
            continue;
        }
        loia::String txt = e_.read_text();
        if (e_.name() == "beat-unit") {
            // set first dur that is still invalid
            if (!dur1.is_valid()) {
                dur1.set_type(TConv::from_xml(txt.view(), DurationType::V_INVALID));
            } else if (!dur2.is_valid()) {
                dur2.set_type(TConv::from_xml(txt.view(), DurationType::V_INVALID));
            }
        } else if (e_.name() == "beat-unit-dot") {
            if (dur2.is_valid()) {
                dur2.set_dots(1);
            } else if (dur1.is_valid()) {
                dur1.set_dots(1);
            }
        } else if (e_.name() == "per-minute") {
            per_minute = txt;
        } else {
            skip_log_curr_elem();
        }
    }

    if (dur1.is_valid()) {
        tempo_text += TempoText::duration2tempo_text_string(dur1);
    }
    if (dur2.is_valid()) {
        tempo_text += " = ";
        tempo_text += TempoText::duration2tempo_text_string(dur2);
    } else if (!per_minute.empty()) {
        tempo_text += " = ";
        tempo_text += per_minute;
    }
    if (dur1.is_valid() && !dur2.is_valid() && !per_minute.empty()) {
        bool ok;
        double d = engrave::base::text_ops::to_double(per_minute, &ok);
        if (ok) {
            // convert fraction to beats per minute
            r = 4 * dur1.fraction().numerator() * d / dur1.fraction().denominator();
        }
    }

    if (parenth) {
        tempo_text += ")";
    }

    return tempo_text;
}

//---------------------------------------------------------
//   determineBarLineType
//---------------------------------------------------------

static bool determine_bar_line_type(const loia::String &bar_style, const loia::String &repeat, BarLineType &type, bool &visible,
                                    const MusicXmlExporterSoftware &exporter) {
    // set defaults
    type = BarLineType::NORMAL;
    visible = true;

    if (bar_style == "light-heavy" && repeat == "backward") {
        type = BarLineType::END_REPEAT;
    } else if (bar_style == "heavy-light" && repeat == "forward") {
        type = BarLineType::START_REPEAT;
    } else if (bar_style == "light-heavy" && repeat == "forward" && exporter == MusicXmlExporterSoftware::NOTEFLIGHT) {
        type = BarLineType::START_REPEAT;
    } else if (bar_style == "light-heavy" && repeat.empty()) {
        type = BarLineType::END;
    } else if (bar_style == "heavy-light" && repeat.empty()) {
        type = BarLineType::REVERSE_END;
    } else if (bar_style == "regular") {
        type = BarLineType::NORMAL;
    } else if (bar_style == "dashed") {
        type = BarLineType::BROKEN;
    } else if (bar_style == "dotted") {
        type = BarLineType::DOTTED;
    } else if (bar_style == "light-light") {
        type = BarLineType::DOUBLE;
        /*
        } else if (barStyle == "heavy-light") {
         ;
         */
    } else if (bar_style == "heavy-heavy") {
        type = BarLineType::DOUBLE_HEAVY;
    } else if (bar_style == "heavy") {
        type = BarLineType::HEAVY;
    } else if (bar_style == "none") {
        visible = false;
    } else if (bar_style.empty()) {
        if (repeat == "backward") {
            type = BarLineType::END_REPEAT;
        } else if (repeat == "forward") {
            type = BarLineType::START_REPEAT;
        } else {
            return false;
        }
    } else if ((bar_style == "tick") || (bar_style == "short")) {
        // handled later (as normal barline with different parameters)
    } else {
        LOGD("unsupported bar type <%s>", bar_style.c_str()); // TODO
        return false;
    }

    return true;
}

//---------------------------------------------------------
//   barline
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/barline node.
 */

/*
 Following barline types are automatically generated by MuseScore in an EndBarLine segment at the end of a measure:
 - normal (excluding tick and short)
 - start repeat
 - end-start repeat
 - end repeat
 - final (at the end of the score only)
 The other barline types can also be in an EndBarLine segment at the end of a measure, but are NOT generated
 Mid-measure barlines are in a BarLine segment and are NOT generated
 Following barline types can only be at the end of a measure:
 - start repeat
 - end-start repeat
 - end repeat
 - final
Regular barlines should not be added at the start or end of a measure, as that could lead to inconsistent behaviour.
 */

void MusicXmlParserPass2::barline(const loia::String &part_id, Measure *measure, const Fraction &tick) {
    loia::StrView loc = e_.ascii_attribute("location");
    if (loc.empty()) {
        loc = "right";
    }
    // Place barline in correct place
    Fraction loc_tick = tick;
    if (loc == "left") {
        loc_tick = measure->tick();
    } else if (loc == "right") {
        loc_tick = measure->end_tick();
    }

    const loia::String coda_label = e_.attribute("coda");
    const loia::String segno_label = e_.attribute("segno");

    loia::String bar_style;
    Color barline_color;
    loia::String ending_number;
    loia::String ending_type;
    Color ending_color;
    loia::String ending_text;
    loia::String repeat;
    bool print_ending = true;

    while (e_.read_next_start_element()) {
        if (e_.name() == "bar-style") {
            barline_color = Color::from_string(e_.attribute("color"));
            bar_style = e_.read_text();
        } else if (e_.name() == "segno") {
            const Color segno_color = Color::from_string(e_.attribute("color"));
            const loia::StrView segno_symbol = e_.ascii_attribute("smufl");
            Measure *marked_measure = (loc == "right") ? measure->next_measure() : measure;
            if (marked_measure == nullptr) {
                logger_->log_error("coda or segno marker cannot be placed at the end of the score", &e_);
                e_.skip_current_element();
                continue;
            }
            Marker *m = Factory::create_marker(marked_measure);
            m->set_marker_type(MarkerType::SEGNO);
            if (!segno_symbol.empty()) {
                m->set_xml_text("<sym>" + engrave::base::text_ops::from_ascii(segno_symbol) + "</sym>");
            }
            if (!segno_label.empty()) {
                m->set_label(segno_label);
            }
            if (segno_color.is_valid()) {
                color_item(m, segno_color);
            }
            add_elem_offset(m, 0, "above", marked_measure, marked_measure->tick());
            e_.skip_current_element();
        } else if (e_.name() == "coda") {
            const Color coda_color = Color::from_string(e_.attribute("color"));
            const loia::StrView coda_symbol = e_.ascii_attribute("smufl");
            Measure *marked_measure = (loc == "right") ? measure->next_measure() : measure;
            if (marked_measure == nullptr) {
                logger_->log_error("coda or segno marker cannot be placed at the end of the score", &e_);
                e_.skip_current_element();
                continue;
            }
            Marker *m = Factory::create_marker(marked_measure);
            m->set_marker_type(MarkerType::CODA);
            if (!coda_symbol.empty()) {
                m->set_xml_text("<sym>" + engrave::base::text_ops::from_ascii(coda_symbol) + "</sym>");
            }
            if (!coda_label.empty()) {
                m->set_label(coda_label);
            }
            if (coda_color.is_valid()) {
                color_item(m, coda_color);
            }
            add_elem_offset(m, 0, "above", marked_measure, marked_measure->tick());
            e_.skip_current_element();
        } else if (e_.name() == "fermata") {
            const Color fermata_color = Color::from_string(e_.attribute("color"));
            const loia::String fermata_type = e_.attribute("type");
            SegmentType st = SegmentType::BAR_LINE;
            if (loc_tick == measure->end_tick()) {
                st = SegmentType::END_BAR_LINE;
            } else if (loc_tick == measure->tick()) {
                st = SegmentType::BEGIN_BAR_LINE;
            }
            Segment *const segment = measure->get_segment(st, loc_tick);
            const track_idx_t track = pass1_.track_for_part(part_id);
            Fermata *fermata = Factory::create_fermata(segment);
            fermata->set_sym_id(convert_fermata_to_sym_id(e_.read_text()));
            fermata->set_track(track);
            segment->add(fermata);
            color_item(fermata, fermata_color);
            if (fermata_type == "inverted") {
                fermata->set_placement(PlacementV::BELOW);
                fermata->reset_property(Pid::OFFSET);
            } else if (fermata_type.empty()) {
                fermata->set_placement(fermata->property_default(Pid::PLACEMENT).value<PlacementV>());
            }

            // Terminate tempo lines
            const InferredTempoLineStack &lines = get_inferred_tempo_line();
            terminate_inferred_line(lines, loc_tick, track, configuration()->infer_text_type());
        } else if (e_.name() == "ending") {
            ending_number = e_.attribute("number");
            ending_type = e_.attribute("type");
            ending_color = Color::from_string(e_.attribute("color"));
            print_ending = e_.ascii_attribute("print-object") != "no";
            ending_text = e_.read_text();
        } else if (e_.name() == "repeat") {
            repeat = e_.attribute("direction");
            int count = engrave::base::text_ops::to_int(e_.attribute("times"));
            if (!count) {
                count = 2;
            }
            measure->set_repeat_count(count);
            bool repeat_bar_tips = !e_.attribute("winged").empty() && e_.attribute("winged") != "none";
            score_->change_style_val(Sid::REPEAT_BAR_TIPS, repeat_bar_tips);
            e_.skip_current_element();
        } else {
            skip_log_curr_elem();
        }
    }

    BarLineType type = BarLineType::NORMAL;
    bool visible = true;
    if (determine_bar_line_type(bar_style, repeat, type, visible, pass1_.exporter_software())) {
        const track_idx_t track = pass1_.track_for_part(part_id);
        if (type & BarLineType::START_REPEAT) {
            // combine start_repeat flag with current state initialized during measure parsing
            measure->set_repeat_start(true);
        } else if (type & BarLineType::END_REPEAT) {
            // combine end_repeat flag with current state initialized during measure parsing
            measure->set_repeat_end(true);
        } else {
            if (bar_style != "regular" || barline_color.is_valid() || loc == "middle") {
                // Add barline to the first voice of every staff in the part,
                // and span every barline except the last
                const Part *part = pass1_.get_part(part_id);
                staff_idx_t nstaves = part->nstaves();
                for (staff_idx_t i = 0; i < nstaves; ++i) {
                    const Staff *staff = part->staff(i);
                    const bool span_staff = nstaves > 1 ? i < nstaves - 1 : staff->bar_line_span();
                    track_idx_t current_track = track + (i * ::engrave::score::voices);
                    auto b = create_barline(measure->score(), current_track, type, visible, bar_style, span_staff);
                    color_item(b.get(), barline_color);
                    add_barline_to_measure(measure, loc_tick, loia::move(b));
                }
            }
        }
    }

    do_ending(part_id, measure, ending_number, ending_type, ending_color, ending_text, print_ending);
}

//---------------------------------------------------------
//   findRedundantVolta
//---------------------------------------------------------
static Volta *find_redundant_volta(const track_idx_t track, const Measure *measure) {
    auto spanners = measure->score()->spanner_map().find_overlapping(measure->tick().ticks(), measure->end_tick().ticks());
    for (auto spanner : spanners) {
        if (spanner.value->is_volta() && track2staff(spanner.value->track()) != track2staff(track)) {
            return to_volta(spanner.value);
        }
    }
    return nullptr;
}

//---------------------------------------------------------
//   doEnding
//---------------------------------------------------------

void MusicXmlParserPass2::do_ending(const loia::String &part_id, Measure *measure, const loia::String &number, const loia::String &type,
                                    const Color color, const loia::String &text, const bool print) {
    if (!(number.empty() && type.empty())) {
        if (number.empty()) {
            logger_->log_error("empty ending number", &e_);
        } else if (type.empty()) {
            logger_->log_error("empty ending type", &e_);
        } else {
            loia::Vec<loia::StrView> sl = engrave::base::text_ops::split(number, ',', true);
            loia::Vec<int> i_ending_numbers;
            bool unsupported = false;
            for (const loia::StrView s : sl) {
                int i_ending_number = engrave::base::text_ops::to_int(s);
                if (i_ending_number <= 0) {
                    unsupported = true;
                    break;
                }
                i_ending_numbers.push_back(i_ending_number);
            }

            if (unsupported) {
                logger_->log_error(engrave::base::text_ops::arg("unsupported ending number '%1'", number), &e_);
            } else {
                // Ignore if it is hidden and redundant
                Volta *redundant_volta = find_redundant_volta(pass1_.track_for_part(part_id), measure);
                if (!print && redundant_volta) {
                    logger_->log_debug_info("Ignoring redundant hidden Volta", &e_);
                } else if (type == "start") {
                    Volta *volta = Factory::create_volta(score_->dummy());
                    volta->set_track(pass1_.track_for_part(part_id));
                    volta->set_text(text.empty() ? number : text);
                    // LVIFIX TODO also support endings "1 - 3"
                    volta->endings().clear();
                    engrave::base::join(volta->endings(), i_ending_numbers);
                    volta->set_tick(measure->tick());
                    score_->add_element(volta);
                    last_volta_ = volta;
                    volta->set_visible(print);
                    color_item(volta, color);
                } else if (type == "stop") {
                    if (last_volta_) {
                        last_volta_->set_volta_type(Volta::Type::CLOSED);
                        last_volta_->set_tick2(measure->tick() + measure->ticks());
                        // Assume print-object was handled at the start
                        last_volta_ = 0;
                    } else if (!redundant_volta) {
                        logger_->log_error("ending stop without start", &e_);
                    }
                } else if (type == "discontinue") {
                    if (last_volta_) {
                        last_volta_->set_volta_type(Volta::Type::OPEN);
                        last_volta_->set_tick2(measure->tick() + measure->ticks());
                        // Assume print-object was handled at the start
                        last_volta_ = 0;
                    } else if (!redundant_volta) {
                        logger_->log_error("ending discontinue without start", &e_);
                    }
                } else {
                    logger_->log_error(engrave::base::text_ops::arg("unsupported ending type '%1'", type), &e_);
                }

                // Delete any hidden redundant voltas before
                while (redundant_volta && !redundant_volta->visible()) {
                    score_->remove_element(redundant_volta);
                    delete redundant_volta;
                    redundant_volta = find_redundant_volta(pass1_.track_for_part(part_id), measure);
                }
            }
        }
    }
}

//---------------------------------------------------------
//   addSymToSig
//---------------------------------------------------------

/**
 Add a symbol defined as key-step \a step , -alter \a alter and -accidental \a accid to \a sig.
 */

static void add_sym_to_sig(KeySigEvent &sig, const loia::String &step, const loia::String &alter, const loia::String &accid,
                           const loia::String &smufl) {
    //LOGD("addSymToSig(step '%s' alt '%s' acc '%s')",
    //       step.c_str(), alter.c_str(), accid.c_str());

    SymId id = music_xml_string2acc_sym_id(accid, smufl);

    if (id == SymId::NO_SYM) {
        bool ok;
        double d;
        d = engrave::base::text_ops::to_double(alter, &ok);
        AccidentalType acc_tp_alter = ok ? microtonal_guess(d) : AccidentalType::NONE;
        loia::String s = accidental_type2_music_xml_string(acc_tp_alter);
        if (s == "other") {
            s = accidental_type2_smufl_music_xml_string(acc_tp_alter);
        }
        id = music_xml_string2acc_sym_id(s);
    }

    if (step.size() == 1 && id != SymId::NO_SYM) {
        const loia::StrView table = "CDEFGAB";
        if (const auto pos = table.find(step)) {
            CustDef cd;
            cd.degree = static_cast<int>(*pos);
            cd.sym = id;
            sig.custom_key_defs().push_back(cd);
            sig.set_custom(true);
        }
    }
}

//---------------------------------------------------------
//   addKey
//---------------------------------------------------------

/**
 Add a KeySigEvent to the score.
 */

static void add_key(const KeySigEvent key, const Color key_color, const bool print_obj, Score *score, Measure *measure,
                    const staff_idx_t staff_idx, const Fraction &tick) {
    Key oldkey = score->staff(staff_idx)->key(tick);
    // TODO only if different custom key ?
    if (oldkey != key.key() || key.custom() || key.is_atonal()) {
        // new key differs from key in effect at this tick
        Segment *s = measure->get_segment(SegmentType::KEY_SIG, tick);
        KeySig *keysig = Factory::create_key_sig(s);
        keysig->set_track(staff_idx * ::engrave::score::voices);
        keysig->set_key_sig_event(key);
        keysig->set_visible(print_obj);
        color_item(keysig, key_color);
        s->add(keysig);
        //currKeySig->setKeySigEvent(key);
    }
}

//---------------------------------------------------------
//   flushAlteredTone
//---------------------------------------------------------

/**
 If a valid key-step, -alter, -accidental combination has been read,
 convert it to a key symbol and add to the key.
 Clear key-step, -alter, -accidental.
 */

static void flush_altered_tone(KeySigEvent &kse, loia::String &step, loia::String &alt, loia::String &acc, loia::String &smufl) {
    //LOGD("flushAlteredTone(step '%s' alt '%s' acc '%s')",
    //       step.c_str(), alt.c_str(), acc.c_str());

    if (step.empty() && alt.empty() && acc.empty()) {
        return; // nothing to do
    }
    // step and alt are required, but also accept step and acc
    if (!step.empty() && (!alt.empty() || !acc.empty())) {
        add_sym_to_sig(kse, step, alt, acc, smufl);
    } else {
        LOGD("flushAlteredTone invalid combination of step '%s' alt '%s' acc '%s')", step.c_str(), alt.c_str(), acc.c_str()); // TODO
    }

    // clean up
    step.clear();
    alt.clear();
    acc.clear();
}

//---------------------------------------------------------
//   key
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes/key node.
 */

// TODO: check currKeySig handling

void MusicXmlParserPass2::key(const loia::String &part_id, Measure *measure, const Fraction &tick) {
    loia::String str_keyno = e_.attribute("number");
    int keyno = -1; // assume no number (see below)
    if (!str_keyno.empty()) {
        keyno = pass1_.get_music_xml_part(part_id).staff_number_to_index(engrave::base::text_ops::to_int(str_keyno));
        if (keyno < 0) {
            // conversion error (-1), assume staff 0
            logger_->log_error(engrave::base::text_ops::arg("invalid key number '%1'", str_keyno), &e_);
            keyno = 0;
        }
    }
    const bool print_object = e_.ascii_attribute("print-object") != "no";
    const Color key_color = Color::from_string(e_.attribute("color"));

    // for custom keys, a single altered tone is described by
    // key-step (required),  key-alter (required) and key-accidental (optional)
    // none, one or more altered tone may be present
    // a simple state machine is required to detect them
    KeySigEvent key;
    loia::String key_step;
    loia::String key_alter;
    loia::String key_accidental;
    loia::String smufl;

    while (e_.read_next_start_element()) {
        if (e_.name() == "fifths") {
            Key t_key = Key(e_.read_int());
            Key c_key = t_key;
            Interval v = pass1_.get_part(part_id)->instrument()->transpose();
            if (!v.is_zero() && !score_->style().style_b(Sid::CONCERT_PITCH)) {
                c_key = Transpose::transpose_key(t_key, v);
                // if there are more than 6 accidentals in transposing key, it cannot be PreferSharpFlat::AUTO
                Part *part = pass1_.get_part(part_id);
                if ((t_key > 6 || t_key < -6) && part->prefer_sharp_flat() == PreferSharpFlat::AUTO) {
                    part->set_prefer_sharp_flat(PreferSharpFlat::NONE);
                }
            }
            key.set_concert_key(c_key);
            key.set_key(t_key);
        } else if (e_.name() == "mode") {
            key.set_mode(TConv::from_xml(e_.read_text().view(), KeyMode::UNKNOWN));
        } else if (e_.name() == "cancel") {
            skip_log_curr_elem(); // TODO ??
        } else if (e_.name() == "key-step") {
            flush_altered_tone(key, key_step, key_alter, key_accidental, smufl);
            key_step = e_.read_text();
        } else if (e_.name() == "key-alter") {
            key_alter = engrave::base::text_ops::trim_unicode(e_.read_text());
        } else if (e_.name() == "key-accidental") {
            smufl = e_.attribute("smufl");
            key_accidental = e_.read_text();
        } else {
            skip_log_curr_elem();
        }
    }
    flush_altered_tone(key, key_step, key_alter, key_accidental, smufl);

    loia::usize nstaves = pass1_.get_part(part_id)->nstaves();
    staff_idx_t staff_idx = pass1_.track_for_part(part_id) / ::engrave::score::voices;
    if (keyno == -1) {
        // apply key to all staves in the part
        for (staff_idx_t i = 0; i < nstaves; ++i) {
            add_key(key, key_color, print_object, score_, measure, staff_idx + i, tick);
        }
    } else if (keyno < static_cast<int>(nstaves)) {
        add_key(key, key_color, print_object, score_, measure, staff_idx + keyno, tick);
    }
}

//---------------------------------------------------------
//   clef
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes/clef node.
 */

void MusicXmlParserPass2::clef(const loia::String &part_id, Measure *measure, const Fraction &tick) {
    ClefType clef = ClefType::G;
    StaffTypes st = StaffTypes::STANDARD;

    loia::String c;
    int i = 0;
    int line = -1;

    const loia::String str_clefno = e_.attribute("number");
    const bool after_barline = e_.ascii_attribute("after-barline") == "yes";
    const bool print_object = e_.ascii_attribute("print-object") != "no";
    const Color clef_color = Color::from_string(e_.attribute("color"));

    while (e_.read_next_start_element()) {
        if (e_.name() == "sign") {
            c = e_.read_text();
        } else if (e_.name() == "line") {
            line = e_.read_int();
        } else if (e_.name() == "clef-octave-change") {
            i = e_.read_int();
            if (i && !(c == "F" || c == "G" || c == "C")) {
                LOGD("clef-octave-change only implemented for F and G key"); // TODO
            }
        } else {
            skip_log_curr_elem();
        }
    }

    //some software (Primus) don't include line and assume some default
    // it's permitted by MusicXML 2.0 XSD
    if (line == -1) {
        if (c == "G") {
            line = 2;
        } else if (c == "F") {
            line = 4;
        } else if (c == "C") {
            line = 3;
        }
    }

    if (c == "G" && i == 0 && line == 2) {
        clef = ClefType::G;
    } else if (c == "G" && i == 1 && line == 2) {
        clef = ClefType::G8_VA;
    } else if (c == "G" && i == 2 && line == 2) {
        clef = ClefType::G15_MA;
    } else if (c == "G" && i == -1 && line == 2) {
        clef = ClefType::G8_VB;
    } else if (c == "G" && i == -2 && line == 2) {
        clef = ClefType::G15_MB;
    } else if (c == "G" && i == 0 && line == 1) {
        clef = ClefType::G_1;
    } else if (c == "F" && i == 0 && line == 3) {
        clef = ClefType::F_B;
    } else if (c == "F" && i == 0 && line == 4) {
        clef = ClefType::F;
    } else if (c == "F" && i == 1 && line == 4) {
        clef = ClefType::F_8VA;
    } else if (c == "F" && i == 2 && line == 4) {
        clef = ClefType::F_15MA;
    } else if (c == "F" && i == -1 && line == 4) {
        clef = ClefType::F8_VB;
    } else if (c == "F" && i == -2 && line == 4) {
        clef = ClefType::F15_MB;
    } else if (c == "F" && i == 0 && line == 5) {
        clef = ClefType::F_C;
    } else if (c == "C") {
        if (line == 5) {
            clef = ClefType::C5;
        } else if (line == 4) {
            if (i == -1) {
                clef = ClefType::C4_8VB;
            } else {
                clef = ClefType::C4;
            }
        } else if (line == 3) {
            clef = ClefType::C3;
        } else if (line == 2) {
            clef = ClefType::C2;
        } else if (line == 1) {
            clef = ClefType::C1;
        }
    } else if (c == "percussion") {
        clef = ClefType::PERC;
        if (has_drumset_) {
            st = StaffTypes::PERC_DEFAULT;
        }
    } else if (c == "TAB") {
        clef = ClefType::TAB;
        st = StaffTypes::TAB_DEFAULT;
    } else {
        LOGD("clef: unknown clef <sign=%s line=%d oct ch=%d>", c.c_str(), line, i); // TODO
    }

    Part *part = pass1_.get_part(part_id);
    IF_ASSERT_FAILED(part) { return; }

    // TODO: check error handling for
    // - single staff
    // - multi-staff with same clef
    int clefno = 0; // default
    if (!str_clefno.empty()) {
        clefno = pass1_.get_music_xml_part(part_id).staff_number_to_index(engrave::base::text_ops::to_int(str_clefno));
    }
    if (clefno < 0 || clefno >= int(part->nstaves())) {
        // conversion error (0) or other issue, assume staff 1
        // Also for Cubase 6.5.5 which generates clef number="2" in a single staff part
        // Same fix is required in pass 1 and pass 2
        logger_->log_error(engrave::base::text_ops::arg("invalid clef number '%1'", str_clefno), &e_);
        clefno = 0;
    }

    Segment *s;
    ClefToBarlinePosition position = ClefToBarlinePosition::AUTO;
    // check if the clef change needs to be in the previous measure
    if (!after_barline && (tick == measure->tick()) && measure->prev_measure()) {
        s = measure->prev_measure()->get_segment(SegmentType::CLEF, tick);
        if (measure->prev_measure()->repeat_end()) {
            position = ClefToBarlinePosition::BEFORE;
        }
    } else {
        s = measure->get_segment(tick.is_not_zero() ? SegmentType::CLEF : SegmentType::HEADER_CLEF, tick);
        if (measure->prev_measure() && !measure->prev_measure()->repeat_end()) {
            position = ClefToBarlinePosition::AFTER;
        }
    }

    Clef *clefs = Factory::create_clef(s);
    clefs->set_clef_type(clef);
    clefs->set_visible(print_object);
    clefs->set_clef_to_barline_position(position);
    color_item(clefs, clef_color);
    track_idx_t track = pass1_.track_for_part(part_id) + clefno * ::engrave::score::voices;
    clefs->set_track(track);
    s->add(clefs);

    // set the correct staff type
    // note that clef handling should probably done in pass1
    staff_idx_t staff_idx = score_->staff_idx(part) + clefno;
    int lines = score_->staff(staff_idx)->lines(Fraction(0, 1));
    if (tick.is_zero()) { // changing staff type not supported (yet ?)
        score_->staff(staff_idx)->set_staff_type(tick, *StaffType::preset(st));
        score_->staff(staff_idx)->set_lines(tick, lines); // preserve previously set staff lines
        score_->staff(staff_idx)->set_bar_line_to(0);     // default
    }
}

//---------------------------------------------------------
//   determineTimeSig
//---------------------------------------------------------

/**
 Determine the time signature based on \a beats, \a beatType and \a timeSymbol.
 Sets return parameters \a st, \a bts, \a btp.
 Return true if OK, false on error.
 */

// TODO: share between pass 1 and pass 2

static bool determine_time_sig(const loia::String &beats, const loia::String &beat_type, const loia::String &time_symbol, TimeSigType &st,
                               int &bts, int &btp) {
    // initialize
    st = TimeSigType::NORMAL;
    bts = 0; // the beats (max 4 separated by "+") as integer
    btp = 0; // beat-type as integer
    // determine if timesig is valid
    if (time_symbol == "cut") {
        st = TimeSigType::ALLA_BREVE;
    } else if (time_symbol == "common") {
        st = TimeSigType::FOUR_FOUR;
    } else if (time_symbol == "single-number") {
        // let pass
    } else if (!time_symbol.empty() && time_symbol != "normal") {
        LOGD("determineTimeSig: time symbol <%s> not recognized", time_symbol.c_str()); // TODO
        return false;
    }

    btp = engrave::base::text_ops::to_int(beat_type);
    loia::Vec<loia::StrView> list = engrave::base::text_ops::split(beats, '+');
    for (loia::usize i = 0; i < list.size(); i++) {
        bts += engrave::base::text_ops::to_int(list[i]);
    }

    // determine if bts and btp are valid
    if (bts <= 0 || btp <= 0) {
        LOGD("determineTimeSig: beats=%s and/or beat-type=%s not recognized", beats.c_str(), beat_type.c_str()); // TODO
        return false;
    }

    return true;
}

//---------------------------------------------------------
//   time
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes/time node.
 */

void MusicXmlParserPass2::time(const loia::String &part_id, Measure *measure, const Fraction &tick) {
    loia::String beats;
    loia::String beat_type;
    loia::String time_symbol = e_.attribute("symbol");
    bool print_object = e_.ascii_attribute("print-object") != "no";
    const Color time_color = Color::from_string(e_.attribute("color"));

    while (e_.read_next_start_element()) {
        if (e_.name() == "beats") {
            beats = e_.read_text();
        } else if (e_.name() == "beat-type") {
            beat_type = e_.read_text();
        } else {
            skip_log_curr_elem();
        }
    }

    if (!beats.empty() && !beat_type.empty()) {
        // determine if timesig is valid
        TimeSigType st = TimeSigType::NORMAL;
        int bts = 0; // total beats as integer (beats may contain multiple numbers, separated by "+")
        int btp = 0; // beat-type as integer
        if (determine_time_sig(beats, beat_type, time_symbol, st, bts, btp)) {
            time_sig_dura_ = Fraction(bts, btp);
            Fraction fraction_t_sig = Fraction(bts, btp);
            for (loia::usize i = 0; i < pass1_.get_part(part_id)->nstaves(); ++i) {
                Segment *s = measure->get_segment(SegmentType::TIME_SIG, tick);
                TimeSig *timesig = Factory::create_time_sig(s);
                timesig->set_visible(print_object);
                color_item(timesig, time_color);
                track_idx_t track = pass1_.track_for_part(part_id) + i * ::engrave::score::voices;
                timesig->set_track(track);
                timesig->set_sig(fraction_t_sig, st);
                // handle simple compound and single time signatures
                if (beats.contains('+')) {
                    timesig->set_numerator_string(beats);
                    timesig->set_denominator_string(beat_type);
                } else if (time_symbol == "single-number") {
                    timesig->set_numerator_string(beats);
                }
                replace_track_element(s, timesig);
            }
        }
    }

    if (print_object && score_->style().style_v(Sid::TIME_SIG_PLACEMENT) == TimeSigPlacement::ACROSS_STAVES) {
        track_idx_t track = pass1_.track_for_part(part_id);
        Staff *st = score_->staff(track2staff(track));
        if (!st->is_system_object_staff() && st->idx() != 0) {
            score_->add_system_object_staff(st);
        }
    }
}

//---------------------------------------------------------
//   divisions
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/attributes/divisions node.
 */

void MusicXmlParserPass2::divisions() {
    divs_ = e_.read_int();
    if (!(divs_ > 0)) {
        logger_->log_error("illegal divisions", &e_);
    }
}

//---------------------------------------------------------
//   isWholeMeasureRest
//---------------------------------------------------------

/**
 * Determine whole measure rest.
 */

// By convention, whole measure rests do not have a "type" element
// As of MusicXML 3.0, this can be indicated by an attribute "measure",
// but for backwards compatibility the "old" convention still has to be supported.
// Also verify the rest fits exactly in the measure, as some programs
// (e.g. Cakewalk SONAR X2 Studio [Version: 19.0.0.306]) leave out
// the type for all rests.
// Sibelius calls all whole-measure rests "whole", even if the duration != 4/4

static bool is_whole_measure_rest(const loia::String &type, const Fraction rest_duration, const Fraction measure_duration) {
    if (!rest_duration.is_valid() || !measure_duration.is_valid()) {
        return false;
    }

    return (type.empty() && rest_duration == measure_duration) || (type == "whole" && rest_duration == measure_duration);
}

//---------------------------------------------------------
//   determineDuration
//---------------------------------------------------------

/**
 * Determine duration for a note or rest.
 * This includes whole measure rest detection.
 */

static TDuration determine_duration(const bool is_rest, const bool measure_rest, const loia::String &type, const int dots,
                                    const Fraction chord_rest_duration, const Fraction measure_duration) {
    //LOGD("determineDuration %s, type <%s>, dots %d, duration %s, measure duration %s",
    //      isRest ? "rest" : "chord", durationType.c_str(), dots, chordRestDuration.to_string().c_str(), measureDuration.to_string().c_str());

    TDuration res;
    if (is_rest && (measure_rest || is_whole_measure_rest(type, chord_rest_duration, measure_duration))) {
        res.set_type(DurationType::V_MEASURE);
    } else if (type.empty()) {
        // If no type, set duration type based on duration.
        // Note that sometimes unusual duration (e.g. 261/256) are found.
        res.set_val(chord_rest_duration.ticks());
    } else {
        res.set_type(TConv::from_xml(type.view(), DurationType::V_INVALID));
        res.set_dots(dots);
        if (!res.is_valid()) {
            res.set_type(DurationType::V_QUARTER); // default, TODO: use measureDuration ?
        }
    }

    //LOGD("-> duration %hhd, dots %d, ticks %s",
    //      res.type(), res.dots(), chordRestDuration.to_string().c_str());

    return res;
}

//---------------------------------------------------------
//   findOrCreateChord
//---------------------------------------------------------

/**
 * Find (or create if not found) the chord at \a tick and \a track.
 * Note: staff move is a note property in MusicXML, but chord property in MuseScore
 * This is simply ignored here, effectively using the last chords value.
 */

static Chord *find_or_create_chord(Score *, Measure *m, const Fraction &tick, const int track, const int move, const TDuration duration,
                                   const Fraction dura, BeamMode bm, bool small) {
    //LOGD("findOrCreateChord tick %d track %d dur ticks %d ticks %s bm %hhd",
    //       tick, track, duration.ticks(), dura.print().c_str(), bm);
    Chord *c = m->find_chord(tick, track);
    if (c == 0) {
        Segment *s = m->get_segment(SegmentType::CHORD_REST, tick);
        c = Factory::create_chord(s);
        // better not to force beam end, as the beam palette does not support it
        if (bm == BeamMode::END) {
            c->set_beam_mode(BeamMode::AUTO);
        } else {
            c->set_beam_mode(bm);
        }
        c->set_track(track);
        // Chord is initialized with the smallness of its first note.
        // If a non-small note is added later, this is handled in handleSmallness.
        c->set_small(small);

        set_chord_rest_duration(c, duration, dura);
        s->add(c);
    }
    c->set_staff_move(move);
    return c;
}

//---------------------------------------------------------
//   graceNoteType
//---------------------------------------------------------

/**
 * convert duration and slash to grace note type
 */

NoteType grace_note_type(const TDuration duration, const bool slash) {
    NoteType nt = NoteType::APPOGGIATURA;
    if (slash) {
        nt = NoteType::ACCIACCATURA;
    } else {
        if (duration.type() == DurationType::V_QUARTER) {
            nt = NoteType::GRACE4;
        } else if (duration.type() == DurationType::V_16TH) {
            nt = NoteType::GRACE16;
        } else if (duration.type() == DurationType::V_32ND) {
            nt = NoteType::GRACE32;
        }
    }
    return nt;
}

//---------------------------------------------------------
//   createGraceChord
//---------------------------------------------------------

/**
 * Create a grace chord.
 */

static Chord *create_grace_chord(Score *score, const int track, const TDuration duration, const bool slash, const bool small) {
    Chord *c = Factory::create_chord(score->dummy());
    c->set_note_type(grace_note_type(duration, slash));
    c->set_track(track);
    // Chord is initialized with the smallness of its first note.
    // If a non-small note is added later, this is handled in handleSmallness.
    c->set_small(small);
    // note grace notes have no durations, use default fraction 0/1
    set_chord_rest_duration(c, duration, Fraction());
    return c;
}

//---------------------------------------------------------
//   handleDisplayStep
//---------------------------------------------------------

/**
 * convert display-step and display-octave to staff line
 */

static void handle_display_step(ChordRest *cr, int step, int octave, const Fraction &tick, double spatium) {
    if (0 <= step && step <= 6 && 0 <= octave && octave <= 9) {
        //LOGD("rest step=%d oct=%d", step, octave);
        ClefType clef = cr->staff()->clef(tick);
        int po = ClefInfo::pitch_offset(clef);
        //LOGD(" clef=%hhd po=%d step=%d", clef, po, step);
        int dp = 7 * (octave + 2) + step;
        //LOGD(" dp=%d po-dp=%d", dp, po-dp);
        cr->ryoffset() = (po - dp + 3) * spatium / 2;
    }
}

//---------------------------------------------------------
//   handleSmallness
//---------------------------------------------------------

static void handle_smallness(bool cue_or_small, Note *note, Chord *c) {
    if (cue_or_small) {
        note->set_small(!c->is_small()); // Avoid redundant smallness
    } else {
        note->set_small(false);
        if (c->is_small()) {
            // What was a small chord becomes small notes in a non-small chord
            c->set_small(false);
            for (Note *other_note : c->notes()) {
                if (note != other_note) {
                    other_note->set_small(true);
                }
            }
        }
    }
}

//---------------------------------------------------------
//   setNoteHead
//---------------------------------------------------------

/**
 Set the notehead parameters.
 */

static void set_note_head(Note *note, const loia::String &notehead_filled) {
    if (notehead_filled == "no") {
        note->set_head_type(NoteHeadType::HEAD_HALF);
    } else if (notehead_filled == "yes") {
        note->set_head_type(NoteHeadType::HEAD_QUARTER);
    }
}

//---------------------------------------------------------
//   computeBeamMode
//---------------------------------------------------------

/**
 Calculate the beam mode based on the collected beamTypes.
 */

static BeamMode compute_beam_mode(const loia::HashMap<int, loia::String> &beam_types) {
    // Start with uniquely-handled beam modes
    if (engrave::base::value(beam_types, 1) == "continue" && engrave::base::value(beam_types, 2) == "begin") {
        return BeamMode::BEGIN16;
    } else if (engrave::base::value(beam_types, 1) == "continue" && engrave::base::value(beam_types, 2) == "continue" &&
               engrave::base::value(beam_types, 3) == "begin") {
        return BeamMode::BEGIN32;
    }
    // Generic beam modes are naive to all except the first beam
    else if (engrave::base::value(beam_types, 1) == "begin") {
        return BeamMode::BEGIN;
    } else if (engrave::base::value(beam_types, 1) == "continue") {
        return BeamMode::MID;
    } else if (engrave::base::value(beam_types, 1) == "end") {
        return BeamMode::END;
    } else {
        // backward-hook, forward-hook, and other unknown combinations
        return BeamMode::AUTO;
    }
}

//---------------------------------------------------------
//   addFiguredBassElements
//---------------------------------------------------------

/**
 Add the figured bass elements.
 */

static void add_figured_bass_elements(FiguredBassList &fbl, const Fraction note_start_time, const int ms_track, const Fraction dura,
                                      Measure *measure) {
    if (!fbl.empty()) {
        Fraction s_tick = note_start_time; // starting tick
        for (FiguredBass *fb : fbl) {
            fb->set_track(ms_track);
            // No duration tag defaults ticks() to 0; set to note value
            if (fb->ticks().is_zero()) {
                fb->set_ticks(dura);
            }
            // TODO: set correct onNote value
            Segment *s = measure->get_segment(SegmentType::CHORD_REST, s_tick);
            s->add(fb);
            s_tick += fb->ticks();
        }
        fbl.clear();
    }
}

//---------------------------------------------------------
//   addTremolo
//---------------------------------------------------------

static void add_tremolo(ChordRest *cr, const int tremolo_nr, const loia::String &tremolo_type, const loia::String &smufl,
                        const Color &color, Chord *&trem_start, MusicXmlLogger *logger, const XmlStreamReader *const xmlreader,
                        Fraction &time_mod) {
    if (!cr->is_chord()) {
        return;
    }
    if (tremolo_nr) {
        //LOGD("tremolo %d type '%s' ticks %d tremStart %p", tremoloNr, tremoloType.c_str(), ticks, _tremStart);
        if (tremolo_nr >= 1 && tremolo_nr <= 6) {
            if (tremolo_type.empty() || tremolo_type == "single") {
                TremoloType type = TremoloType::INVALID_TREMOLO;
                switch (tremolo_nr) {
                    case 1: type = TremoloType::R8; break;
                    case 2: type = TremoloType::R16; break;
                    case 3: type = TremoloType::R32; break;
                    case 4: type = TremoloType::R64; break;
                    case 5: type = TremoloType::R128; break;
                    case 6: type = TremoloType::R256; break;
                }

                if (type != TremoloType::INVALID_TREMOLO) {
                    TremoloSingleChord *tremolo = Factory::create_tremolo_single_chord(engrave::score::to_chord(cr));
                    tremolo->set_tremolo_type(type);
                    color_item(tremolo, color);
                    cr->add(tremolo);
                }
            } else if (tremolo_type == "start") {
                if (trem_start) {
                    logger->log_error("MusicXml::import: double tremolo start", xmlreader);
                }
                trem_start = to_chord(cr);
                // timeMod takes into account also the factor 2 of a two-note tremolo
                if (time_mod.is_valid() && ((time_mod.denominator() % 2) == 0)) {
                    time_mod.set_denominator(time_mod.denominator() / 2);
                }
            } else if (tremolo_type == "stop") {
                if (trem_start) {
                    TremoloType type = TremoloType::INVALID_TREMOLO;
                    switch (tremolo_nr) {
                        case 1: type = TremoloType::C8; break;
                        case 2: type = TremoloType::C16; break;
                        case 3: type = TremoloType::C32; break;
                        case 4: type = TremoloType::C64; break;
                        case 5: type = TremoloType::C128; break;
                        case 6: type = TremoloType::C256; break;
                    }

                    if (type != TremoloType::INVALID_TREMOLO) {
                        TremoloTwoChord *tremolo = Factory::create_tremolo_two_chord(engrave::score::to_chord(cr));
                        tremolo->set_tremolo_type(type);
                        color_item(tremolo, color);
                        tremolo->set_chords(trem_start, to_chord(cr));
                        // fixup chord duration and type
                        const Fraction trem_dur = cr->ticks() * Fraction(1, 2);
                        tremolo->chord1()->set_duration_type(trem_dur);
                        tremolo->chord1()->set_ticks(trem_dur);
                        tremolo->chord2()->set_duration_type(trem_dur);
                        tremolo->chord2()->set_ticks(trem_dur);
                        // add tremolo to first chord (only)
                        trem_start->add(tremolo);
                    }
                    // timeMod takes into account also the factor 2 of a two-note tremolo
                    if (time_mod.is_valid() && ((time_mod.denominator() % 2) == 0)) {
                        time_mod.set_denominator(time_mod.denominator() / 2);
                    }
                } else {
                    logger->log_error("MusicXml::import: double tremolo stop w/o start", xmlreader);
                }
                trem_start = nullptr;
            }
        } else {
            logger->log_error(engrave::base::text_ops::arg("unknown tremolo type %1", tremolo_nr), xmlreader);
        }
    } else if (tremolo_nr == 0 && (tremolo_type == "unmeasured" || tremolo_type.empty() || smufl == "buzzRoll")) {
        // Out of all the SMuFL unmeasured tremolos, we only support 'buzzRoll'
        TremoloSingleChord *tremolo = Factory::create_tremolo_single_chord(engrave::score::to_chord(cr));
        tremolo->set_tremolo_type(TremoloType::BUZZ_ROLL);
        color_item(tremolo, color);
        cr->add(tremolo);
    } else if (!smufl.empty() && smufl != "buzzRoll") {
        logger->log_error(loia::String("MusicXml::import: only buzzRoll glyph is supported for unmeasured tremolos"), xmlreader);
    }
}

//---------------------------------------------------------
//   setPitch
//---------------------------------------------------------

// TODO: refactor: optimize parameters

static void set_pitch(Note *note, const MusicXmlInstruments &instruments, const loia::String &instrument_id, const MusicXmlNotePitch &mnp,
                      const int octave_shift, const Instrument *const instrument) {
    if (mnp.unpitched()) {
        if (has_drumset(instruments) && engrave::base::contains(instruments, instrument_id)) {
            // step and oct are display-step and ...-oct
            // get pitch from instrument definition in drumset instead
            int unpitched = instruments.at(instrument_id).unpitched;
            note->set_pitch(loia::clamp(unpitched, 0, 127));
            note->set_tpc_from_pitch();
        } else {
            //LOGD("disp step %d oct %d", displayStep, displayOctave);
            xml_set_pitch(note, mnp.display_step(), 0, 0.0, mnp.display_octave(), 0, instrument);
        }
    } else {
        xml_set_pitch(note, mnp.step(), mnp.alter(), mnp.tuning(), mnp.octave(), octave_shift, instrument);
    }
}

//---------------------------------------------------------
//   setDrumset
//---------------------------------------------------------

// set drumset information
// note that in MuseScore, the drumset contains defaults for notehead,
// line and stem direction, while a MusicXML file contains actuals.
// the MusicXML values for each note are simply copied to the defaults

static void set_drumset(Chord *c, MusicXmlParserPass1 &pass1, const loia::String &part_id, const loia::String &instrument_id,
                        const Fraction &note_start_time, const MusicXmlNotePitch &mnp, const DirectionV stem_dir,
                        const NoteHeadGroup head_group) {
    // determine staff line based on display-step / -octave and clef type
    const ClefType clef = c->staff()->clef(note_start_time);
    const int po = ClefInfo::pitch_offset(clef);
    const int pitch = music_xml_step_alt_oct2_pitch(mnp.display_step(), 0, mnp.display_octave());
    int line = po - abs_step(pitch);

    // correct for number of staff lines
    // see ExportMusicXml::unpitch2xml for explanation
    // TODO handle other # staff lines ?
    int staff_lines = c->staff()->lines(Fraction(0, 1));
    if (staff_lines == 1) {
        line -= 8;
    }
    if (staff_lines == 3) {
        line -= 2;
    }

    // the drum palette cannot handle stem direction AUTO,
    // overrule if necessary
    DirectionV overruled_stem_dir = stem_dir;
    if (stem_dir == DirectionV::AUTO) {
        if (line > 4) {
            overruled_stem_dir = DirectionV::DOWN;
        } else {
            overruled_stem_dir = DirectionV::UP;
        }
    }
    // this should be done in pass 1, would make _pass1 const here
    pass1.set_drumset_default(part_id, instrument_id, head_group, line, overruled_stem_dir);
}

void MusicXmlParserPass2::xml_set_drumset_pitch(Note *note, const Chord *chord, const Staff *staff, int step, int octave,
                                                NoteHeadGroup head_group, DirectionV &stem_dir, Instrument *instrument) {
    Drumset *ds = instrument->drumset();
    // get line
    // determine staff line based on display-step / -octave and clef type
    const ClefType clef = staff->clef(chord->tick());
    const int po = ClefInfo::pitch_offset(clef);
    const int pitch = music_xml_step_alt_oct2_pitch(step, 0, octave);
    int line = po - abs_step(pitch);
    const int staff_lines = staff->lines(chord->tick());
    if (staff_lines == 1) {
        line -= 8;
    }
    if (staff_lines == 3) {
        line -= 2;
    }

    const int first_drum = ds->next_pitch(0);
    int cur_drum = first_drum;
    int new_pitch = pitch;
    bool match_found = false;
    do {
        if (ds->line(cur_drum) == line) {
            if (ds->note_head(cur_drum) == head_group) {
                new_pitch = cur_drum;
                match_found = true;
                break;
            }
        }
        cur_drum = ds->next_pitch(cur_drum);
    } while (cur_drum != first_drum);

    // Find inferred instruments at this tick
    if (configuration()->infer_text_type()) {
        InferredPercInstr instr = inferred_perc_instr(chord->tick(), chord->track());
        if (instr.track != engrave::base::nidx) {
            // Clear old instrument
            ds->drum(new_pitch) = DrumInstrument();

            new_pitch = instr.pitch;
            if (stem_dir == DirectionV::AUTO) {
                stem_dir = chord->voice() & 1 ? DirectionV::DOWN : DirectionV::UP;
            }
            ds->drum(new_pitch) = DrumInstrument(instr.name, head_group, line, stem_dir, static_cast<int>(chord->voice()));
        }
    }

    // If there is no exact match add an entry to the drumkit with the XML line and notehead
    if (!match_found) {
        // Create new instrument in drumkit
        if (stem_dir == DirectionV::AUTO) {
            if (line > 4) {
                stem_dir = DirectionV::DOWN;
            } else {
                stem_dir = DirectionV::UP;
            }
        }

        ds->drum(new_pitch) = DrumInstrument("drum", head_group, line, stem_dir, static_cast<int>(chord->voice()));
    } else if (stem_dir == DirectionV::AUTO) {
        if (ds->voice(new_pitch) != static_cast<int>(chord->voice())) {
            stem_dir = chord->voice() & 1 ? DirectionV::DOWN : DirectionV::UP;
        } else {
            stem_dir = ds->stem_direction(new_pitch);
        }
    }

    note->set_pitch(new_pitch);
    note->set_tpc_from_pitch();
}

//---------------------------------------------------------
//   note
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note node.
 */

Note *MusicXmlParserPass2::note(const loia::String &part_id, Measure *measure, const Fraction s_time, const Fraction prev_s_time,
                                Fraction &missing_prev, Fraction &dura, Fraction &missing_curr, loia::String &current_voice,
                                GraceChordList &gcl, loia::usize &gac, Beams &curr_beams, FiguredBassList &fbl, int &alt,
                                MusicXmlTupletStates &tuplet_states, Tuplets &tuplets, ArpeggioMap &arp_map, DelayedArpMap &delayed_arps) {
    if (e_.ascii_attribute("print-spacing") == "no") {
        note_print_spacing_no(dura);
        return 0;
    }

    bool chord = false;
    bool cue = false;
    bool is_small = false;
    bool grace = false;
    bool rest = false;
    bool measure_rest = false;
    int staff = 0;
    loia::String type;
    loia::String voice;
    DirectionV stem_dir = DirectionV::AUTO;
    bool no_stem = false;
    bool has_head = true;
    NoteHeadGroup head_group = NoteHeadGroup::HEAD_NORMAL;
    NoteHeadScheme head_scheme = NoteHeadScheme::HEAD_AUTO;
    const Color note_color = Color::from_string(e_.attribute("color"));
    Color notehead_color;
    Color stem_color;
    Color beam_color;
    bool notehead_parentheses = false;
    loia::String notehead_filled;
    // velocity as a percentage of the MIDI 1.0 default forte value of 90;
    // an explicit dynamics="0" means a silent note, which the score model can
    // only represent as velocity 1 (velocity 0 means "unset")
    const bool has_dynamics = e_.has_attribute("dynamics");
    const int velocity = has_dynamics ? music_xml_dynamic_velocity(e_.attribute("dynamics"), 1, 1) : 1;
    bool grace_slash = false;
    double grace_steal_following = -1.0;
    double grace_steal_previous = -1.0;
    bool print_object = e_.ascii_attribute("print-object") != "no";
    bool print_lyric = (print_object && e_.ascii_attribute("print-lyric") != "no") || e_.ascii_attribute("print-lyric") == "yes";
    bool is_single_drumset = false;
    BeamMode bm;
    loia::HashMap<int, loia::String> beam_types;
    loia::String beam_fan;
    loia::String instrument_id;
    loia::String tie_type;
    MusicXmlParserLyric lyric{
        pass1_.get_music_xml_part(part_id).lyric_number_handler(), e_, score_, *configuration(), logger_, pass1_.is_vocal_staff(part_id)};
    MusicXmlParserNotations notations{e_, score_, logger_, *this};

    MusicXmlNoteDuration mnd{divs_, logger_, &pass1_};
    MusicXmlNotePitch mnp{logger_};

    while (e_.read_next_start_element()) {
        if (mnp.read_properties(e_, score_)) {
            // element handled
        } else if (mnd.read_properties(e_)) {
            // element handled
        } else if (e_.name() == "accidental") {
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "beam") {
            beam_color = Color::from_string(e_.attribute("color"));
            beam_fan = e_.attribute("fan");
            beam(beam_types);
        } else if (e_.name() == "chord") {
            chord = true;
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "cue") {
            cue = true;
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "grace") {
            grace = true;
            grace_slash = e_.ascii_attribute("slash") == "yes";
            grace_steal_following = e_.double_attribute("steal-time-following", -1.0);
            grace_steal_previous = e_.double_attribute("steal-time-previous", -1.0);
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "instrument") {
            instrument_id = e_.attribute("id");
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "lyric") {
            // lyrics on grace notes not (yet) supported by MuseScore
            // add to main note instead
            lyric.parse(print_lyric);
        } else if (e_.name() == "notations") {
            notations.parse();
            add_error(notations.errors());
        } else if (e_.name() == "notehead") {
            notehead_color = Color::from_string(e_.attribute("color"));
            notehead_parentheses = e_.ascii_attribute("parentheses") == "yes";
            notehead_filled = e_.attribute("filled");
            loia::String notehead_value = e_.read_text();
            if (notehead_value == "none") {
                has_head = false;
            } else if (notehead_value == "named" && pass1_.exporter_software() == MusicXmlExporterSoftware::NOTEFLIGHT) {
                head_scheme = NoteHeadScheme::HEAD_PITCHNAME;
            } else {
                head_group = convert_notehead(notehead_value);
            }
        } else if (e_.name() == "notehead-text") {
            loia::String notehead_text;
            while (e_.read_next_start_element()) {
                if (e_.name() == "display-text") {
                    notehead_text = e_.read_text();
                } else if (e_.name() == "accidental-text") {
                    e_.skip_current_element();
                } else {
                    skip_log_curr_elem();
                }
            }
            if (notehead_text.size() == 1) {
                const bool is_german = notehead_text == "H" || (notehead_text == "B" && mnp.alter());
                head_scheme = is_german ? NoteHeadScheme::HEAD_PITCHNAME_GERMAN : NoteHeadScheme::HEAD_PITCHNAME;
            } else {
                static constexpr loia::Array<loia::StrView, 7> names = {"Do", "Re", "Mi", "Fa", "Sol", "La", "Si"};
                if (mnp.step() < 0 || static_cast<loia::usize>(mnp.step()) >= names.size()) {
                    add_error(loia::String("invalid MusicXML pitch step"));
                    if (loia::perform<engrave::io::OnImportDiagnostic>(engrave::io::OnImportDiagnostic::Request{
                            engrave::Severity::WARNING, "invalid MusicXML pitch step"}) == engrave::io::ImportRecovery::Abort) {
                        e_.raise_error(loia::String("invalid MusicXML pitch step"));
                        while (e_.read_next_start_element()) {
                            e_.skip_current_element();
                        }
                        return nullptr;
                    }
                } else {
                    const bool is_fixed = engrave::base::text_ops::from_ascii(names[mnp.step()]) == notehead_text;
                    head_scheme = is_fixed ? NoteHeadScheme::HEAD_SOLFEGE_FIXED : NoteHeadScheme::HEAD_SOLFEGE;
                }
            }
        } else if (e_.name() == "rest") {
            rest = true;
            measure_rest = e_.ascii_attribute("measure") == "yes";
            mnp.display_step_octave(e_);
        } else if (e_.name() == "staff") {
            bool ok = false;
            loia::String str_staff = e_.read_text();
            staff = pass1_.get_music_xml_part(part_id).staff_number_to_index(engrave::base::text_ops::to_int(str_staff, &ok));
            if (!ok) {
                // error already reported in pass 1
                staff = -1;
            }
        } else if (e_.name() == "stem") {
            stem_color = Color::from_string(e_.attribute("color"));
            stem(stem_dir, no_stem);
        } else if (e_.name() == "tie") {
            tie_type = e_.attribute("type");
            e_.skip_current_element();
        } else if (e_.name() == "type") {
            is_small = e_.ascii_attribute("size") == "cue" || e_.ascii_attribute("size") == "grace-cue";
            type = e_.read_text();
        } else if (e_.name() == "voice") {
            voice = e_.read_text();
        } else {
            skip_log_curr_elem();
        }
    }

    // Bug fix for Sibelius 7.1.3 which does not write <voice> for notes with <chord>
    if (!chord) {
        // remember voice
        current_voice = voice;
    } else if (voice.empty()) {
        // use voice from last note w/o <chord>
        voice = current_voice;
    }

    // Assume voice 1 if voice is empty (legal in a single voice part)
    if (voice.empty()) {
        voice = "1";
    }

    // Define currBeam based on currentVoice to handle multi-voice beaming (and instantiate if not already)
    if (!engrave::base::contains(curr_beams, current_voice)) {
        curr_beams.emplace(current_voice, (Beam *) nullptr);
    }
    Beam *&curr_beam = curr_beams[current_voice];

    bm = compute_beam_mode(beam_types);

    // check for timing error(s) and set dura
    // keep in this order as checkTiming() might change dura
    loia::String error_str = mnd.check_timing(type, rest, grace);
    dura = mnd.duration();
    if (!error_str.empty()) {
        logger_->log_error(error_str, &e_);
    }

    IF_ASSERT_FAILED(pass1_.get_part(part_id)) { return nullptr; }

    // At this point all checks have been done, the note should be added
    // note: in case of error exit from here, the postponed <note> children
    // must still be skipped

    int ms_move = 0;
    int ms_track = 0;
    int ms_voice = 0;

    int voice_int = pass1_.voice_to_int(voice);
    if (!pass1_.determine_staff_move_voice(part_id, staff, voice_int, ms_move, ms_track, ms_voice)) {
        logger_->log_debug_info(engrave::base::text_ops::arg("could not map staff %1 voice '%2'", staff + 1, voice), &e_);
        add_error(check_at_end_element(e_, "note"));
        return 0;
    }

    // start time for note:
    // - sTime for non-chord / first chord note
    // - prevTime for others
    Fraction note_start_time = chord ? prev_s_time : s_time;
    Fraction time_mod = mnd.time_mod();

    // determine tuplet state, used twice (before and after note allocation)
    MusicXmlTupletFlags tuplet_action;

    // handle tuplet state for the previous chord or rest
    if (!chord && !grace) {
        Tuplet *tuplet = tuplets[voice];
        MusicXmlTupletState &tuplet_state = tuplet_states[voice];
        tuplet_action = tuplet_state.determine_tuplet_action(mnd.duration(), time_mod, notations.tuplet_desc().type, mnd.normal_type(),
                                                             missing_prev, missing_curr);
        if (tuplet_action & MusicXmlTupletFlag::STOP_PREVIOUS) {
            // tuplet start while already in tuplet
            if (missing_prev.is_valid() && missing_prev > Fraction(0, 1)) {
                const int track = ms_track + ms_voice;
                Rest *const extra_rest =
                    add_rest(score_, measure, note_start_time, track, ms_move, TDuration{missing_prev * tuplet->ratio()}, missing_prev);
                if (extra_rest) {
                    extra_rest->set_tuplet(tuplet);
                    tuplet->add(extra_rest);
                    note_start_time += missing_prev;
                }
            }
            // recover by simply stopping the current tuplet first
            const int normal_notes = time_mod.numerator();
            handle_tuplet_stop(tuplet, normal_notes);
        }
    }

    Chord *c{nullptr};
    ChordRest *cr{nullptr};
    Note *note{nullptr};

    TDuration duration = determine_duration(rest, measure_rest, type, mnd.dots(), dura, measure->ticks());

    Part *part = pass1_.get_part(part_id);
    Instrument *instrument = part->instrument(note_start_time);
    const MusicXmlInstruments &instruments = pass1_.get_instruments(part_id);
    is_single_drumset = instrument->drumset() && instruments.size() == 1;
    // begin allocation
    if (rest) {
        if (!grace) {
            const int track = ms_track + ms_voice;
            cr = add_rest(score_, measure, note_start_time, track, ms_move, duration, dura);
        } else {
            LOGD("ignoring grace rest");
        }
    } else {
        if (!grace) {
            // regular note
            // if there is already a chord just add to it
            // else create a new one
            // this basically ignores <chord/> errors
            c = find_or_create_chord(score_, measure, note_start_time, ms_track + ms_voice, ms_move, duration, dura, bm, is_small || cue);
        } else {
            // grace note
            // TODO: check if explicit stem direction should also be set for grace notes
            // (the DOM parser does that, but seems to have no effect on the autotester)
            if (!chord || gcl.empty()) {
                c = create_grace_chord(score_, ms_track + ms_voice, duration, grace_slash, is_small || cue);
                // TODO FIX
                // the setStaffMove() below results in identical behaviour as 2.0:
                // grace note will be at the wrong staff with the wrong pitch,
                // seems to use the line value calculated for the right staff
                // leaving it places the note at the wrong staff with the right pitch
                // this affects only grace notes where staff move differs from
                // the main note, e.g. DebuMandSample.xml first grace in part 2
                // c->setStaffMove(msMove);
                // END TODO
                gcl.push_back(c);
            } else {
                c = gcl.back();
            }
        }
        note = Factory::create_note(c);
        const staff_idx_t ottava_staff = (ms_track - pass1_.track_for_part(part_id)) / ::engrave::score::voices;
        const int octave_shift = pass1_.octave_shift(part_id, ottava_staff, note_start_time);
        const Staff *st = c->staff();
        if (is_single_drumset && mnp.unpitched() && instrument_id.empty()) {
            xml_set_drumset_pitch(note, c, st, mnp.display_step(), mnp.display_octave(), head_group, stem_dir, instrument);
        } else {
            set_pitch(note, instruments, instrument_id, mnp, octave_shift, instrument);
        }
        c->add(note);
        cr = c;
    }
    // end allocation

    if (rest) {
        const track_idx_t track = ms_track + ms_voice;
        if (cr) {
            if (curr_beam) {
                if (curr_beam->track() == track) {
                    cr->set_beam_mode(BeamMode::MID);
                    curr_beam->add(cr);
                } else {
                    remove_beam(curr_beam);
                }
            } else {
                cr->set_beam_mode(BeamMode::NONE);
            }
            cr->set_small(is_small);
            color_item(cr, note_color);
            cr->set_visible(print_object);
            handle_display_step(cr, mnp.display_step(), mnp.display_octave(), note_start_time, score_->style().spatium());
        }
    } else {
        handle_smallness(cue || is_small, note, c);
        note->set_play(!cue); // cue notes don't play
        if (head_group != NoteHeadGroup::HEAD_NORMAL) {
            note->set_head_group(head_group);
        }
        if (head_scheme != NoteHeadScheme::HEAD_AUTO && !mnp.unpitched()) {
            note->set_head_scheme(head_scheme);
        }
        color_item(note, note_color);
        if (c->notes().size() == 1) {
            const auto color = stem_color.is_valid() ? stem_color : note_color;
            if (color.is_valid()) c->authored_overrides.set({{AuthoredChildRole::STEM}, Pid::COLOR, color, PropertyFlags::UNSTYLED});
        }
        set_note_head(note, notehead_filled);
        if (notehead_parentheses) {
            note->set_parentheses_mode(ParenthesesMode::BOTH);
        }
        color_item(note, notehead_color);
        note->set_visible(has_head && print_object);
        if (!print_object)
            c->authored_overrides.set({{AuthoredChildRole::STEM}, Pid::VISIBLE, false});
        else
            c->authored_overrides.erase({AuthoredChildRole::STEM}, Pid::VISIBLE);

        if (!grace) {
            // regular note
            // handle beam
            if (!chord) {
                handle_beam_and_stem_dir(c, bm, stem_dir, curr_beam, pass1_.has_beaming_info(), beam_color, beam_fan);
            }

            // append any grace chord after chord to the previous chord
            Chord *const prev_chord = measure->find_chord(prev_s_time, ms_track + ms_voice);
            if (prev_chord && prev_chord != c) {
                add_grace_chords_after(prev_chord, gcl, gac);
            }

            // append any grace chord
            add_grace_chords_before(c, gcl);
        }

        if (mnd.calculated_duration().is_valid() && mnd.specified_duration().is_valid() && mnd.calculated_duration().is_not_zero() &&
            mnd.calculated_duration() != mnd.specified_duration()) {
            // convert duration into note length
            Fraction duration_mult{(mnd.specified_duration() / mnd.calculated_duration()).reduced()};
            duration_mult = (1000 * duration_mult).reduced();
            const int note_len = duration_mult.numerator() / duration_mult.denominator();

            NoteEventList nel;
            NoteEvent ne;
            ne.set_len(note_len);
            nel.push_back(ne);
            note->set_play_events(nel);
            if (c) {
                c->set_play_event_type(PlayEventType::USER);
            }
        }

        if (has_dynamics) {
            note->set_user_velocity(velocity);
        }

        if (mnp.unpitched() && !is_single_drumset) {
            set_drumset(c, pass1_, part_id, instrument_id, note_start_time, mnp, stem_dir, head_group);
        }

        // accidental handling
        //LOGD("note acc %p type %hhd acctype %hhd",
        //       acc, acc ? acc->accidentalType() : static_cast<mu::engraving::AccidentalType>(0), accType);
        Accidental *acc = mnp.acc();
        if (!acc && mnp.acc_type() != AccidentalType::NONE) {
            acc = Factory::create_accidental(score_->dummy());
            acc->set_accidental_type(mnp.acc_type());
        }

        if (acc) {
            acc->set_visible(print_object);
            note->add(acc);
            // save alter value for user accidental
            if (acc->accidental_type() != AccidentalType::NONE) {
                alt = mnp.alter();
            }
        }

        c->set_no_stem(no_stem);
    }

    // cr can be 0 here (if a rest cannot be added)
    // TODO: complete and cleanup handling this case
    if (cr) {
        cr->set_visible(print_object);
    }

    // handle notations
    if (cr) {
        notations.add_to_score(cr, note, note_start_time, slurs_, glissandi_, spanners_, trills_, ties_, unstarted_tie_notes_,
                               unended_tie_notes_, arp_map, delayed_arps);

        // if no tie added yet, convert the "tie" into "tied" and add it.
        if (note && !note->tie_for() && !note->tie_back() && !tie_type.empty()) {
            Notation notation = Notation("tied");
            const loia::String type2 = "type";
            notation.add_attribute(type2, tie_type);
            add_tie(notation, note, cr->track(), ties_, unstarted_tie_notes_, unended_tie_notes_, logger_, &e_,
                    configuration()->import_layout());
        }
    }

    if (grace) {
        const bool after_by_steal_time = grace_steal_previous >= 0.0 && c && c->note_type() != NoteType::ACCIACCATURA;
        if (grace_steal_following < 0.0 && (after_by_steal_time || notations.must_stop_grace_after())) {
            // handle grace after state: remember current grace list size
            gac = gcl.size();
        }
    }

    // handle tremolo before handling tuplet (two note tremolos modify timeMod)
    if (cr && notations.has_tremolo()) {
        add_tremolo(cr, notations.tremolo_nr(), notations.tremolo_type(), notations.tremolo_smufl(), notations.tremolo_color(), trem_start_,
                    logger_, &e_, time_mod);
    }

    // handle tuplet state for the current chord or rest
    if (cr) {
        if (!chord && !grace) {
            Tuplet *&tuplet = tuplets[voice];
            // do tuplet if valid time-modification is not 1/1 and is not 1/2 (tremolo)
            // TODO: check interaction tuplet and tremolo handling
            if (time_mod.is_valid() && time_mod != Fraction(1, 1) && time_mod != Fraction(1, 2)) {
                const int actual_notes = time_mod.denominator();
                const int normal_notes = time_mod.numerator();
                if (tuplet_action & MusicXmlTupletFlag::START_NEW) {
                    // create a new tuplet
                    handle_tuplet_start(cr, tuplet, actual_notes, normal_notes, notations.tuplet_desc());
                }
                if (tuplet && tuplet_action & MusicXmlTupletFlag::ADD_CHORD) {
                    cr->set_tuplet(tuplet);
                    tuplet->add(cr);
                }
                if (tuplet && tuplet_action & MusicXmlTupletFlag::STOP_CURRENT) {
                    if (missing_curr.is_valid() && missing_curr > Fraction(0, 1)) {
                        LOGD("add missing %s to current tuplet", missing_curr.to_string().c_str());
                        const int track = ms_track + ms_voice;
                        Rest *const extra_rest = add_rest(score_, measure, note_start_time + dura, track, ms_move,
                                                          TDuration{missing_curr * tuplet->ratio()}, missing_curr);
                        if (extra_rest) {
                            extra_rest->set_tuplet(tuplet);
                            tuplet->add(extra_rest);
                        }
                    }
                    handle_tuplet_stop(tuplet, normal_notes);
                }
            } else if (tuplet) {
                // stop any still incomplete tuplet
                handle_tuplet_stop(tuplet, 2);
            }
        }
    }

    // Add all lyrics from grace notes attached to this chord
    if (c && !c->grace_notes().empty() && !grace_note_lyrics_.empty()) {
        for (GraceNoteLyrics gnl : grace_note_lyrics_) {
            if (gnl.lyric) {
                add_lyric(logger_, &e_, cr, gnl.lyric, gnl.no, extended_lyrics_);
                if (gnl.extend) {
                    extended_lyrics_.add_lyric(gnl.lyric);
                }
            }
        }
        grace_note_lyrics_.clear();
    }

    if (cr) {
        add_inferred_stickings(cr, lyric.inferred_stickings());
    }

    // add lyrics found by lyric
    if (cr && !grace) {
        // add lyrics and stop corresponding extends
        add_lyrics(logger_, &e_, cr, lyric.numbered_lyrics(), lyric.extended_lyrics(), extended_lyrics_);
        if (rest) {
            // stop all extends
            extended_lyrics_.set_extend(-1, cr->track(), cr->tick());
        }
    } else if (c && grace) {
        // Add grace note lyrics to main chord later
        add_grace_note_lyrics(lyric.numbered_lyrics(), lyric.extended_lyrics(), grace_note_lyrics_);
    }

    // add figured bass element
    add_figured_bass_elements(fbl, note_start_time, ms_track, dura, measure);

    // convert to slash or rhythmic notation if needed
    // TODO in the case of slash notation, we assume that given notes do in fact correspond to slash beats
    if (c && measure_style_slash_ != MusicXmlSlash::NONE) {
        c->set_slash(true, measure_style_slash_ == MusicXmlSlash::SLASH);
    }

    // don't count chord or grace note duration
    // note that this does not check the MusicXML requirement that notes in a chord
    // cannot have a duration longer than the first note in the chord
    if (chord || grace) {
        dura.set(0, 1);
    }

    add_error(check_at_end_element(e_, "note"));

    return note;
}

//---------------------------------------------------------
//   notePrintSpacingNo
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note node for a note with print-spacing="no".
 These are handled like a forward: only moving the time forward.
 */

void MusicXmlParserPass2::note_print_spacing_no(Fraction &dura) {
    //_logger->logDebugTrace("MusicXmlParserPass1::notePrintSpacingNo", &_e);

    bool chord = false;
    bool grace = false;

    while (e_.read_next_start_element()) {
        if (e_.name() == "chord") {
            chord = true;
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "duration") {
            duration(dura);
        } else if (e_.name() == "grace") {
            grace = true;
            e_.skip_current_element(); // skip but don't log
        } else {
            e_.skip_current_element(); // skip but don't log
        }
    }

    // don't count chord or grace note duration
    // note that this does not check the MusicXML requirement that notes in a chord
    // cannot have a duration longer than the first note in the chord
    if (chord || grace) {
        dura.set(0, 1);
    }

    add_error(check_at_end_element(e_, "note"));
}

//---------------------------------------------------------
//   duration
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/duration node.
 */

void MusicXmlParserPass2::duration(Fraction &dura) {
    dura.set(0, 0); // invalid unless set correctly
    const loia::String element_text = e_.read_text();
    if (engrave::base::text_ops::to_int(element_text) > 0) {
        dura = pass1_.calc_ticks(engrave::base::text_ops::to_int(element_text), divs_, &e_);
    } else {
        logger_->log_error(engrave::base::text_ops::arg("illegal duration %1", dura.to_string()), &e_);
    }
    //LOGD("duration %s valid %d", dura.print().c_str(), dura.isValid());
}

static FiguredBassItem::Modifier music_xml2_modifier(const loia::String prefix) {
    if (prefix == "sharp") {
        return FiguredBassItem::Modifier::SHARP;
    } else if (prefix == "flat") {
        return FiguredBassItem::Modifier::FLAT;
    } else if (prefix == "natural") {
        return FiguredBassItem::Modifier::NATURAL;
    } else if (prefix == "double-sharp") {
        return FiguredBassItem::Modifier::DOUBLESHARP;
    } else if (prefix == "flat-flat") {
        return FiguredBassItem::Modifier::DOUBLEFLAT;
    } else if (prefix == "sharp-sharp") {
        return FiguredBassItem::Modifier::DOUBLESHARP;
    } else if (prefix == "cross") {
        return FiguredBassItem::Modifier::CROSS;
    } else if (prefix == "backslash") {
        return FiguredBassItem::Modifier::BACKSLASH;
    } else if (prefix == "slash") {
        return FiguredBassItem::Modifier::SLASH;
    } else {
        return FiguredBassItem::Modifier::NONE;
    }
}

//---------------------------------------------------------
//   figure
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/harmony/figured-bass/figure node.
 Return the result as a FiguredBassItem.
 */

FiguredBassItem *MusicXmlParserPass2::figure(const int idx, const bool paren, FiguredBass *parent) {
    FiguredBassItem *fgi = parent->create_item(idx);

    // read the figure
    while (e_.read_next_start_element()) {
        if (e_.name() == "extend") {
            loia::StrView type = e_.ascii_attribute("type");
            if (type == "start") {
                fgi->set_cont_line(FiguredBassItem::ContLine::EXTENDED);
            } else if (type == "continue") {
                fgi->set_cont_line(FiguredBassItem::ContLine::EXTENDED);
            } else if (type == "stop") {
                fgi->set_cont_line(FiguredBassItem::ContLine::SIMPLE);
            }
            e_.skip_current_element();
        } else if (e_.name() == "figure-number") {
            const Color color = Color::from_string(e_.attribute("color"));
            loia::String val = e_.read_text();
            int i_val = engrave::base::text_ops::to_int(val);
            // MusicXML spec states figure-number is a number
            // MuseScore can only handle single digit
            if (1 <= i_val && i_val <= 9) {
                fgi->set_digit(i_val);
                color_item(fgi, color);
            } else {
                logger_->log_error(engrave::base::text_ops::arg("incorrect figure-number '%1'", val), &e_);
            }
        } else if (e_.name() == "prefix") {
            fgi->set_prefix(music_xml2_modifier(e_.read_text()));
        } else if (e_.name() == "suffix") {
            fgi->set_suffix(music_xml2_modifier(e_.read_text()));
        } else {
            skip_log_curr_elem();
        }
    }

    // set parentheses
    if (paren) {
        // parenthesis open
        if (fgi->prefix() != FiguredBassItem::Modifier::NONE) {
            fgi->set_parenth1(FiguredBassItem::Parenthesis::ROUNDOPEN); // before prefix
        } else if (fgi->digit() != ::engrave::score::fbi_digit_none) {
            fgi->set_parenth2(FiguredBassItem::Parenthesis::ROUNDOPEN); // before digit
        } else if (fgi->suffix() != FiguredBassItem::Modifier::NONE) {
            fgi->set_parenth3(FiguredBassItem::Parenthesis::ROUNDOPEN); // before suffix
        }
        // parenthesis close
        if (fgi->suffix() != FiguredBassItem::Modifier::NONE) {
            fgi->set_parenth4(FiguredBassItem::Parenthesis::ROUNDCLOSED); // after suffix
        } else if (fgi->digit() != ::engrave::score::fbi_digit_none) {
            fgi->set_parenth3(FiguredBassItem::Parenthesis::ROUNDCLOSED); // after digit
        } else if (fgi->prefix() != FiguredBassItem::Modifier::NONE) {
            fgi->set_parenth2(FiguredBassItem::Parenthesis::ROUNDCLOSED); // after prefix
        }
    }

    return fgi;
}

//---------------------------------------------------------
//   figuredBass
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/harmony/figured-bass node.
 TODO check description:
 // Set the FiguredBass state based on the MusicXML <figured-bass> node de.
 // Note that onNote and ticks must be set by the MusicXML importer,
 // as the required context is not present in the items DOM tree.
 // Exception: if a <duration> element is present, tick can be set.
 Return the result as a FiguredBass if valid, non-empty figure(s) are found.
 Return 0 in case of error.
 */

FiguredBass *MusicXmlParserPass2::figured_bass() {
    FiguredBass *fb = Factory::create_figured_bass(score_->dummy());

    const bool parentheses = e_.ascii_attribute("parentheses") == "yes";
    const bool print_object = e_.ascii_attribute("print-object") != "no";
    const loia::String placement = e_.attribute("placement");

    color_item(fb, Color::from_string(e_.attribute("color")));
    fb->set_visible(print_object);

    loia::String normalized_text;
    int idx = 0;
    while (e_.read_next_start_element()) {
        if (e_.name() == "duration") {
            Fraction dura;
            duration(dura);
            if (dura.is_valid() && dura > Fraction(0, 1)) {
                fb->set_ticks(dura);
            }
        } else if (e_.name() == "figure") {
            FiguredBassItem *p_item = figure(idx++, parentheses, fb);
            p_item->set_track(0 /* TODO fb->track() */);
            p_item->set_ownership_parent(fb);
            fb->append_item(p_item);
            // add item normalized text
            if (!normalized_text.empty()) {
                normalized_text.push_back('\n');
            }
            normalized_text.append(p_item->normalized_text());
        } else {
            skip_log_curr_elem();
            delete fb;
            return 0;
        }
    }

    fb->set_xml_text(normalized_text); // this is the text to show while editing

    fb->set_placement(placement == "above" ? PlacementV::ABOVE : PlacementV::BELOW);
    fb->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
    fb->reset_property(Pid::OFFSET);

    if (normalized_text.empty()) {
        delete fb;
        return 0;
    }

    return fb;
}

//---------------------------------------------------------
//   frame
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/harmony/frame node.
 Return the result as a FretDiagram.
  Notes:
 - MusicXML's first-fret is a positive integer equivalent to MuseScore's FretDiagram::_fretOffset
 - it is one-based in MusicXML and zero-based in MuseScore
 - in MusicXML fret numbers are absolute, in MuseScore they are relative to the fretOffset,
   which affects both single strings and barres
 */

FretDiagram *MusicXmlParserPass2::frame() {
    FretDiagram *fd = Factory::create_fret_diagram(score_->dummy());

    color_item(fd, Color::from_string(e_.attribute("color")));

    // Format: fret: string
    loia::BTreeMap<int, int> b_starts;
    loia::BTreeMap<int, int> b_ends;

    while (e_.read_next_start_element()) {
        if (e_.name() == "first-fret") {
            bool ok{};
            int val = e_.read_int(&ok);
            if (ok && val > 0) {
                fd->set_fret_offset(val - 1);
            } else {
                logger_->log_error(engrave::base::text_ops::arg("FretDiagram::readMusicXml: illegal first-fret %1", val), &e_);
            }
        } else if (e_.name() == "frame-frets") {
            int val = e_.read_int();
            if (val > 0) {
                fd->set_property(Pid::FRET_FRETS, val);
                if (val != fd->property_default(Pid::FRET_FRETS).to_int()) {
                    fd->set_property_flags(Pid::FRET_FRETS, PropertyFlags::UNSTYLED);
                }
            } else {
                logger_->log_error(engrave::base::text_ops::arg("FretDiagram::readMusicXml: illegal frame-fret %1", val), &e_);
            }
        } else if (e_.name() == "frame-note") {
            int fret = -1;
            int string = -1;
            int actual_string = -1;
            while (e_.read_next_start_element()) {
                if (e_.name() == "fret") {
                    fret = e_.read_int();
                } else if (e_.name() == "string") {
                    string = e_.read_int();
                    actual_string = fd->strings() - string;
                } else if (e_.name() == "barre") {
                    // Keep barres to be added later
                    loia::String t = e_.attribute("type");
                    if (t == "start") {
                        b_starts[fret] = actual_string;
                    } else if (t == "stop") {
                        b_ends[fret] = actual_string;
                    } else {
                        logger_->log_error(engrave::base::text_ops::arg("FretDiagram::readMusicXml: illegal frame-note barre type %1", t),
                                           &e_);
                    }
                    skip_log_curr_elem();
                } else {
                    skip_log_curr_elem();
                }
            }
            logger_->log_debug_info(engrave::base::text_ops::arg("FretDiagram::readMusicXml string %1 fret %2", string, fret), &e_);

            if (string > 0) {
                if (fret == 0) {
                    fd->set_marker(actual_string, FretMarkerType::CIRCLE);
                } else if (fret > 0) {
                    if (fd->marker(actual_string).mtype == FretMarkerType::CROSS) {
                        fd->set_marker(actual_string, FretMarkerType::NONE);
                    }
                    fd->set_dot(actual_string, fret - fd->fret_offset(), true);
                }
            } else {
                logger_->log_error(engrave::base::text_ops::arg("FretDiagram::readMusicXml: illegal frame-note string %1", string), &e_);
            }
        } else if (e_.name() == "frame-strings") {
            int val = e_.read_int();
            if (val > 0) {
                fd->set_strings(val);
                for (int i = 0; i < val; ++i) {
                    // MXML Spec: any string without a dot or other marker has a closed string
                    // cross marker above it.
                    fd->set_marker(i, FretMarkerType::CROSS);
                }
            } else {
                logger_->log_error(engrave::base::text_ops::arg("FretDiagram::readMusicXml: illegal frame-strings %1", val), &e_);
            }
        } else {
            skip_log_curr_elem();
        }
    }

    // Finally add barres
    for (auto const &i : b_starts) {
        int fret = i.first;
        int start_string = i.second;

        if (b_ends.find(fret) == b_ends.end()) {
            continue;
        }

        int end_string = b_ends[fret];
        fd->set_barre(start_string, end_string, fret - fd->fret_offset());
    }

    return fd;
}

//---------------------------------------------------------
//   harmony
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/harmony node.
 */

void MusicXmlParserPass2::harmony(const loia::String &part_id, [[maybe_unused]] Measure *measure, const Fraction &s_time,
                                  HarmonyMap &harmony_map) {
    track_idx_t track = pass1_.track_for_part(part_id);

    Staff *staff = score_->staff(track2staff(track));
    Key key = staff ? staff->key(s_time) : Key::INVALID;

    const Color color = Color::from_string(e_.attribute("color"));
    const loia::String font_family = e_.attribute("font-family");
    const loia::String placement = e_.attribute("placement");
    const bool print_object = e_.ascii_attribute("print-object") != "no";

    loia::String kind, kind_text, function_text, inversion_text, symbols, parens;
    loia::Vec<HDegree> degree_list;

    FretDiagram *fd = nullptr;
    Harmony *ha = Factory::create_harmony(score_->dummy());
    HarmonyInfo *info = new HarmonyInfo(score_);
    Fraction offset;
    if (!placement.empty()) {
        ha->set_placement(placement == "below" ? PlacementV::BELOW : PlacementV::ABOVE);
        ha->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
        ha->reset_property(Pid::OFFSET);
    }
    while (e_.read_next_start_element()) {
        if (e_.name() == "root") {
            if (info->root_tpc() != Tpc::TPC_INVALID) {
                const ChordDescription *d = harmony_from_xml(info, score_, kind, kind_text, symbols, parens, degree_list);
                info->set_id(d->id);
                info->set_text_name(d->names.front());
                ha->add_chord(info);
                degree_list.clear();
                info = new HarmonyInfo(score_);
            }
            loia::String step;
            int alter = 0;
            bool invalid_root = false;
            while (e_.read_next_start_element()) {
                if (e_.name() == "root-step") {
                    // attributes: print-style
                    step = e_.read_text();
                    if (e_.has_attribute("text")) {
                        if (e_.attribute("text").empty()) {
                            invalid_root = true;
                        }
                    }
                } else if (e_.name() == "root-alter") {
                    // attributes: print-object, print-style
                    //             location (left-right)
                    alter = engrave::base::text_ops::to_int(engrave::base::text_ops::trim_unicode(e_.read_text()));
                } else {
                    skip_log_curr_elem();
                }
            }
            if (invalid_root) {
                info->set_root_tpc(Tpc::TPC_INVALID);
            } else {
                info->set_root_tpc(step2tpc(step, AccidentalVal(alter)));
            }
        } else if (e_.name() == "function") {
            // deprecated in MusicXML 4.0
            // attributes: print-style
            info->set_root_tpc(Tpc::TPC_INVALID);
            info->set_bass_tpc(Tpc::TPC_INVALID);
            function_text = e_.read_text();
            ha->set_harmony_type(HarmonyType::ROMAN);
        } else if (e_.name() == "numeral") {
            info->set_root_tpc(Tpc::TPC_INVALID);
            info->set_bass_tpc(Tpc::TPC_INVALID);
            while (e_.read_next_start_element()) {
                if (e_.name() == "numeral-root") {
                    function_text = e_.attribute("text");
                    const loia::String numeral_root = e_.read_text();
                    if (function_text.empty() || engrave::base::text_ops::is_unicode_digit(static_cast<unsigned char>(function_text[0]))) {
                        ha->set_harmony_type(HarmonyType::NASHVILLE);
                        set_harmony_root_tpc_from_function(info, ha, numeral_root, key);
                    } else {
                        ha->set_harmony_type(HarmonyType::ROMAN);
                    }
                } else if (e_.name() == "numeral-alter") {
                    const int alter = engrave::base::text_ops::to_int(e_.read_text());
                    switch (alter) {
                        case -1: set_harmony_root_tpc_from_function(info, ha, "b" + harmony_xml_function(info, ha, key), key); break;
                        case 1: set_harmony_root_tpc_from_function(info, ha, "#" + harmony_xml_function(info, ha, key), key); break;
                        default: break;
                    }
                } else {
                    skip_log_curr_elem();
                }
            }
        } else if (e_.name() == "kind") {
            // attributes: use-symbols  yes-no
            //             text, stack-degrees, parentheses-degree, bracket-degrees,
            //             print-style, halign, valign
            kind_text = e_.attribute("text");
            symbols = e_.attribute("use-symbols");
            parens = e_.attribute("parentheses-degrees");
            kind = e_.read_text();
            if (kind == "none") {
                info->set_root_tpc(Tpc::TPC_INVALID);
            }
        } else if (e_.name() == "inversion") {
            const int inversion = engrave::base::text_ops::to_int(e_.read_text());
            switch (inversion) {
                case 1: inversion_text = "6"; break;
                case 2: inversion_text = "64"; break;
                default: inversion_text = ""; break;
            }
        } else if (e_.name() == "bass") {
            loia::String step;
            int alter = 0;
            while (e_.read_next_start_element()) {
                if (e_.name() == "bass-step") {
                    // attributes: print-style
                    step = e_.read_text();
                } else if (e_.name() == "bass-alter") {
                    // attributes: print-object, print-style
                    //             location (left-right)
                    alter = engrave::base::text_ops::to_int(engrave::base::text_ops::trim_unicode(e_.read_text()));
                } else {
                    skip_log_curr_elem();
                }
            }
            info->set_bass_tpc(step2tpc(step, AccidentalVal(alter)));
        } else if (e_.name() == "degree") {
            int degree_value = 0;
            int degree_alter = 0;
            loia::String degree_type;
            while (e_.read_next_start_element()) {
                if (e_.name() == "degree-value") {
                    degree_value = e_.read_int();
                } else if (e_.name() == "degree-alter") {
                    degree_alter = engrave::base::text_ops::to_int(engrave::base::text_ops::trim_unicode(e_.read_text()));
                } else if (e_.name() == "degree-type") {
                    degree_type = e_.read_text();
                } else {
                    skip_log_curr_elem();
                }
            }
            if (degree_value <= 0 || degree_value > 13 || degree_alter < -2 || degree_alter > 2 ||
                (degree_type != "add" && degree_type != "alter" && degree_type != "subtract")) {
                logger_->log_error(engrave::base::text_ops::arg("incorrect degree: degreeValue=%1 degreeAlter=%2 degreeType=%3",
                                                                degree_value, degree_alter, degree_type),
                                   &e_);
            } else {
                if (degree_type == "add") {
                    degree_list.emplace_back(degree_value, degree_alter, HDegreeType::ADD);
                } else if (degree_type == "alter") {
                    degree_list.emplace_back(degree_value, degree_alter, HDegreeType::ALTER);
                } else if (degree_type == "subtract") {
                    degree_list.emplace_back(degree_value, degree_alter, HDegreeType::SUBTRACT);
                }
            }
        } else if (e_.name() == "frame") {
            fd = frame();
        } else if (e_.name() == "level") {
            skip_log_curr_elem();
        } else if (e_.name() == "offset") {
            offset = pass1_.calc_ticks(e_.read_int(), divs_, &e_);
            prevent_negative_tick(s_time, offset, logger_);
        } else if (e_.name() == "staff") {
            loia::usize nstaves = pass1_.get_part(part_id)->nstaves();
            loia::String str_staff = e_.read_text();
            int staff_idx = pass1_.get_music_xml_part(part_id).staff_number_to_index(engrave::base::text_ops::to_int(str_staff));
            if (staff_idx >= 0 && staff_idx < int(nstaves)) {
                track += staff_idx * ::engrave::score::voices;
            } else {
                logger_->log_error(engrave::base::text_ops::arg("invalid staff %1", str_staff), &e_);
            }
        } else {
            skip_log_curr_elem();
        }
    }

    const ChordDescription *d = nullptr;
    if (info->root_tpc() != Tpc::TPC_INVALID || ha->harmony_type() == HarmonyType::NASHVILLE) {
        d = harmony_from_xml(info, score_, kind, kind_text, symbols, parens, degree_list);
    }
    if (d) {
        info->set_id(d->id);
        info->set_text_name(d->names.front());
    } else {
        info->set_id(-1);
        loia::String text_name = function_text + kind_text + inversion_text;
        info->set_text_name(text_name);
    }
    ha->add_chord(info);

    ha->set_visible(print_object);
    if (placement == "below") {
        ha->set_placement(PlacementV::BELOW);
        ha->reset_property(Pid::OFFSET);
    }
    color_item(ha, color);
    if (!font_family.empty()) {
        ha->set_family(font_family);
        ha->set_property_flags(Pid::FONT_FACE, PropertyFlags::UNSTYLED);
    }

    const HarmonyDesc new_harmony_desc(track, ha, fd);
    bool insert = true;
    if (pass1_.sib_or_dolet()) {
        const int ticks = (s_time + offset).ticks();
        for (auto itr = harmony_map.begin(); itr != harmony_map.end(); itr++) {
            if (itr->first != ticks) {
                continue;
            }
            HarmonyDesc &found_harmony_desc = itr->second;
            if (track2staff(found_harmony_desc.track_) == track2staff(track) && found_harmony_desc.harmony_ &&
                found_harmony_desc.descr() == info->descr()) {
                if (found_harmony_desc.harmony_ && found_harmony_desc.fret_diagram_visible() == new_harmony_desc.fret_diagram_visible()) {
                    // Matching harmony with matching visibility of fret diagram.  No need to add
                    insert = false;
                } else if (fd && fd->visible() && !found_harmony_desc.fret_diagram_visible()) {
                    // Matching harmony without a fret diagram found at this tick, replace with this harmony and its fret diagram
                    found_harmony_desc.harmony_ = ha;
                    found_harmony_desc.fret_diagram_ = fd;
                    found_harmony_desc.track_ = track;
                    insert = false;
                }
            }
        }
    }

    if (insert) {
        // No harmony at this tick, add to the map
        harmony_map.emplace((s_time + offset).ticks(), new_harmony_desc);
    }
}

//---------------------------------------------------------
//   beam
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/beam node.
 Collects beamTypes, used in computeBeamMode.
 */

void MusicXmlParserPass2::beam(loia::HashMap<int, loia::String> &beam_types) {
    const auto parsed_beam_no = engrave::base::text_ops::parse_int<int>(e_.ascii_attribute("number"));
    loia::String s = e_.read_text();

    beam_types.emplace(parsed_beam_no.value_or(1), s);
}

//---------------------------------------------------------
//   forward
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/forward node.
 */

void MusicXmlParserPass2::forward(Fraction &dura) {
    while (e_.read_next_start_element()) {
        if (e_.name() == "duration") {
            duration(dura);
        } else if (e_.name() == "staff") {
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "voice") {
            e_.skip_current_element(); // skip but don't log
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   backup
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/backup node.
 */

void MusicXmlParserPass2::backup(Fraction &dura) {
    while (e_.read_next_start_element()) {
        if (e_.name() == "duration") {
            duration(dura);
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   MusicXmlParserLyric
//---------------------------------------------------------

MusicXmlParserLyric::MusicXmlParserLyric(const LyricNumberHandler lyric_number_handler, XmlStreamReader &e, Score *score,
                                         const MusicXmlConfiguration &configuration, MusicXmlLogger *logger, bool is_voice_staff)
    : lyric_number_handler_(lyric_number_handler), e_(e), score_(score), configuration_(configuration), logger_(logger),
      is_voice_staff_(is_voice_staff) {
    // nothing
}

//---------------------------------------------------------
//   skipLogCurrElem
//---------------------------------------------------------

/**
 Skip the current element, log debug as info.
 */

void MusicXmlParserLyric::skip_log_curr_elem() {
    //logger_->log_debug_info(muse::text_ops::arg("skipping '%1'", e_.name()), &e_);
    e_.skip_current_element();
}

void MusicXmlParserLyric::read_elision(loia::String &formatted_text) {
    const loia::String text = e_.read_text();
    const loia::String smufl = e_.attribute("smufl");
    if (!text.empty()) {
        formatted_text += text;
    } else if (!smufl.empty()) {
        formatted_text += "<sym>" + smufl + "</sym>";
    } else {
        formatted_text += "<sym>lyricsElision</sym>";
    }
}

//---------------------------------------------------------
//   parse
//---------------------------------------------------------

void MusicXmlParserLyric::parse(bool visibility) {
    bool has_extend = false;
    const loia::String lyric_number = e_.attribute("number");
    const Color lyric_color = Color::from_string(e_.attribute("color"));
    const bool print_lyric = visibility ? e_.ascii_attribute("print-object") != "no" : e_.ascii_attribute("print-object") == "yes";
    placement_ = e_.attribute("placement");
    double rel_x = e_.double_attribute("relative-x") * 0.1 * ::engrave::score::dpmm;
    relative_y_ = e_.double_attribute("relative-y") * -0.1 * ::engrave::score::dpmm;
    default_y_ = e_.double_attribute("default-y") * -0.1 * ::engrave::score::dpmm;
    LyricsSyllabic syllabic = LyricsSyllabic::SINGLE;

    loia::String extend_type;
    loia::String formatted_text;

    while (e_.read_next_start_element()) {
        if (e_.name() == "elision") {
            read_elision(formatted_text);
        } else if (e_.name() == "extend") {
            has_extend = true;
            extend_type = e_.attribute("type");
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "syllabic") {
            loia::String syll = e_.read_text();
            if (syll == "single") {
                syllabic = LyricsSyllabic::SINGLE;
            } else if (syll == "begin") {
                syllabic = LyricsSyllabic::BEGIN;
            } else if (syll == "end") {
                syllabic = LyricsSyllabic::END;
            } else if (syll == "middle") {
                syllabic = LyricsSyllabic::MIDDLE;
            } else {
                LOGD("unknown syllabic %s", syll.c_str()); // TODO
            }
        } else if (e_.name() == "text") {
            formatted_text += xmlpass2::next_part_of_formatted_string(e_, configuration_, *score_->engraving_fonts());
        } else {
            skip_log_curr_elem();
        }
    }

    // if no lyric read (e.g. only 'extend "type=stop"'), no further action required
    if (formatted_text.empty()) {
        return;
    }

    const int lyric_no = lyric_number_handler_.get_lyric_no(lyric_number);
    if (lyric_no < 0) {
        logger_->log_error("invalid lyrics number (<0)", &e_);
        return;
    } else if (lyric_no > ::engrave::io::musicxml::max_lyrics) {
        logger_->log_error(engrave::base::text_ops::arg("too much lyrics (>%1)", ::engrave::io::musicxml::max_lyrics), &e_);
        return;
    } else if (engrave::base::contains(numbered_lyrics_, lyric_no)) {
        logger_->log_error(engrave::base::text_ops::arg("duplicate lyrics number (%1)", lyric_number), &e_);
        return;
    }

    TextBase *item = nullptr;
    if (is_likely_sticking(formatted_text, syllabic, has_extend)) {
        item = Factory::create_sticking(score_->dummy());
    } else {
        item = Factory::create_lyrics(score_->dummy());
    }

    //LOGD("formatted lyric '%s'", formatted_text.c_str());
    item->set_xml_text(formatted_text);
    color_item(item, lyric_color);
    item->set_visible(print_lyric);

    item->set_placement(placement() == "above" ? PlacementV::ABOVE : PlacementV::BELOW);
    item->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
    item->reset_property(Pid::OFFSET);

    if (!real_is_null(rel_x)) {
        PointF offset = item->offset();
        offset.set_x(rel_x);
        item->set_offset(offset);
        item->set_property_flags(Pid::OFFSET, PropertyFlags::UNSTYLED);
    }

    if (item->is_lyrics()) {
        // Add lyric
        Lyrics *l = to_lyrics(item);
        l->set_syllabic(syllabic);
        numbered_lyrics_[lyric_no] = l;

        if (has_extend && (extend_type.empty() || extend_type == "start") &&
            (l->syllabic() == LyricsSyllabic::SINGLE || l->syllabic() == LyricsSyllabic::END)) {
            extended_lyrics_.insert(l);
        }
    } else if (item->is_sticking()) {
        // Add sticking
        Sticking *s = to_sticking(item);
        inferred_stickings_.push_back(s);
    }
}

loia::String MusicXmlParserLyric::placement() const {
    if (placement_ == "" && has_total_y()) {
        return total_y() < 0 ? "above" : "below";
    } else {
        return placement_;
    }
}

bool MusicXmlParserLyric::is_likely_sticking(const loia::String &text, const LyricsSyllabic syllabic, const bool has_extend) {
    if (!configuration_.infer_text_type()) {
        return false;
    }
    loia::String plain_words = MScoreTextToMusicXml::to_plain_text(text);
    return is_sticking_text(plain_words.view()) && syllabic == LyricsSyllabic::SINGLE && !has_extend && !is_voice_staff_;
}

//---------------------------------------------------------
//   slur
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/slur node.
 */

void MusicXmlParserNotations::slur() {
    Notation notation = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "notations");
    notation.set_visible(visible_);
    notations_.push_back(notation);

    // any grace note containing a slur stop means
    // last note of a grace after set has been found
    // -> remember slur stop
    if (notation.attribute("type") == "stop") {
        slur_stop_ = true;
    } else if (notation.attribute("type") == "start") {
        slur_start_ = true;
    }

    e_.skip_current_element(); // skip but don't log
}

//---------------------------------------------------------
//   addSlur
//---------------------------------------------------------

static void add_slur(const Notation &notation, SlurStack &slurs, ChordRest *cr, Note *note, const Fraction &tick, MusicXmlLogger *logger,
                     const XmlStreamReader *const xmlreader, bool import_layout) {
    int slur_no = engrave::base::text_ops::to_int(notation.attribute("number"));
    if (slur_no > 0) {
        slur_no--;
    }
    const loia::String slur_type = notation.attribute("type");

    const track_idx_t track = cr->track();
    Score *score = cr->score();

    // PriMus Music-Notation by Columbussoft (build 10093) generates overlapping
    // slurs that do not have a number attribute to distinguish them.
    // The duplicates must be ignored, to prevent memory allocation issues,
    // which caused a MuseScore crash
    // Similar issues happen with Sibelius 7.1.3 (direct export)

    if (slur_type == "start") {
        if (slurs[slur_no].is_start()) {
            // slur start when slur already started: report error
            logger->log_error(loia::String("ignoring duplicate slur start"), xmlreader);
        } else if (slurs[slur_no].is_stop()) {
            // slur start when slur already stopped: wrap up
            Slur *new_slur = slurs[slur_no].slur();
            slurs[slur_no] = SlurDesc();

            if (new_slur->end_element() == cr && note) {
                delete new_slur;

                // Slur starts & ends on same chord - add lv instead
                LaissezVib *lv_tie = Factory::create_laissez_vib(note);
                note->score()->add_element_linked(lv_tie);
                return;
            }
            const Fraction tick2 = new_slur->end_element()->tick();
            if (tick2 < tick) {
                logger->log_error(loia::String("slur end is before slur start"), xmlreader);
                delete new_slur;
                return;
            }
            new_slur->set_track(track);
            new_slur->set_tick(tick);
            new_slur->set_start_element(cr);
            new_slur->set_tick2(tick2);
            score->add_element(new_slur);
        } else {
            // slur start for new slur: init
            Slur *new_slur = notation.name() == "slur" ? Factory::create_slur(score->dummy()) :
                                                         to_slur(Factory::create_hammer_on_pull_off(score->dummy()));
            const loia::String line_type = notation.attribute("line-type");
            if (line_type == "dashed") {
                new_slur->set_style_type(SlurStyleType::DASHED);
            } else if (line_type == "dotted") {
                new_slur->set_style_type(SlurStyleType::DOTTED);
            } else if (line_type == "solid" || line_type.empty()) {
                new_slur->set_style_type(SlurStyleType::SOLID);
            }
            new_slur->set_visible(notation.visible());
            color_item(new_slur, Color::from_string(notation.attribute("color")));
            new_slur->set_tick(tick);
            new_slur->set_start_element(cr);
            if (import_layout) {
                const loia::String orientation = notation.attribute("orientation");
                const loia::String placement = notation.attribute("placement");
                if (orientation == "over" || placement == "above") {
                    new_slur->set_slur_direction(DirectionV::UP);
                } else if (orientation == "under" || placement == "below") {
                    new_slur->set_slur_direction(DirectionV::DOWN);
                } else if (!orientation.empty() || !placement.empty()) {
                    logger->log_error(engrave::base::text_ops::arg("unknown slur orientation/placement: %1/%2", orientation, placement),
                                      xmlreader);
                }
            }
            new_slur->set_track(track);
            new_slur->set_track2(track);
            slurs[slur_no].start(new_slur);
        }
    } else if (slur_type == "stop") {
        if (slurs[slur_no].is_start()) {
            // slur stop when slur already started: wrap up
            Slur *new_slur = slurs[slur_no].slur();
            slurs[slur_no] = SlurDesc();

            if (new_slur->start_element() == cr && note) {
                delete new_slur;

                // Slur starts & ends on same chord - add lv instead
                LaissezVib *lv_tie = Factory::create_laissez_vib(note);
                note->score()->add_element_linked(lv_tie);
                return;
            }

            if (!(cr->is_grace())) {
                new_slur->set_tick2(tick);
                new_slur->set_track2(track);
            }
            new_slur->set_end_element(cr);
            score->add_element(new_slur);
        } else if (slurs[slur_no].is_stop()) {
            // slur stop when slur already stopped: report error
            logger->log_error(loia::String("ignoring duplicate slur stop"), xmlreader);
        } else {
            // slur stop for new slur: init
            Slur *new_slur = Factory::create_slur(score->dummy());
            if (!(cr->is_grace())) {
                new_slur->set_track2(track);
            }
            new_slur->set_end_element(cr);
            slurs[slur_no].stop(new_slur);
        }
    } else if (slur_type == "continue") {
        // ignore
    } else {
        logger->log_error(engrave::base::text_ops::arg("unknown slur type %1", slur_type), xmlreader);
    }
}

//---------------------------------------------------------
//   tied
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/tied node.
 */

void MusicXmlParserNotations::tied() {
    Notation notation = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "notations");
    notation.set_visible(visible_);
    // Make sure "stops" get processed before "starts"
    if (notation.attribute("type") == "stop") {
        notations_.insert(notations_.begin(), notation);
    } else {
        notations_.push_back(notation);
    }
    loia::String tied_type = notation.attribute("type");
    if (tied_type != "start" && tied_type != "stop" && tied_type != "let-ring") {
        logger_->log_error(engrave::base::text_ops::arg("unknown tied type %1", tied_type), &e_);
    }

    e_.skip_current_element(); // skip but don't log
}

//---------------------------------------------------------
//   dynamics
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/dynamics node.
 */

void MusicXmlParserNotations::dynamics() {
    // The existing notation importer does not apply the parent visibility to
    // note-attached dynamics; preserve that policy when grouping children.
    const MusicXmlDynamic dynamic = parse_dynamics_container(e_, logger_);
    if (!dynamic.text.empty()) {
        dynamics_list_.push_back(dynamic);
    }
}

//---------------------------------------------------------
//   articulations
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/articulations node.
 Note that some notations attach to notes only in MuseScore,
 which means trying to attach them to a rest will crash,
 as in that case note is 0.
 */

void MusicXmlParserNotations::articulations() {
    while (e_.read_next_start_element()) {
        SymId id{SymId::NO_SYM};
        if (convert_articulation_to_sym_id(engrave::base::text_ops::from_ascii(e_.name()), id)) {
            if (e_.name() == "detached-legato") {
                Notation artic = Notation::notation_with_attributes("tenuto", e_.attributes(), "articulations", SymId::ARTIC_TENUTO_ABOVE);
                artic.set_visible(visible_);
                notations_.push_back(artic);
                artic = Notation::notation_with_attributes("staccato", e_.attributes(), "articulations", SymId::ARTIC_STACCATO_ABOVE);
                artic.set_visible(visible_);
                notations_.push_back(artic);
            } else {
                Notation artic = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(),
                                                                    "articulations", id);
                artic.set_visible(visible_);
                notations_.push_back(artic);
            }
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "breath-mark") {
            loia::Vec<XmlStreamReader::Attribute> attributes = e_.attributes();
            loia::String value = e_.read_text();
            engrave::score::SymId breath = SymId::NO_SYM;
            if (value == "tick") {
                breath = SymId::BREATH_MARK_TICK;
            } else if (value == "upbow") {
                breath = SymId::BREATH_MARK_UPBOW;
            } else if (value == "salzedo") {
                breath = SymId::BREATH_MARK_SALZEDO;
            } else {
                // Use comma as the default symbol
                breath = SymId::BREATH_MARK_COMMA;
            }
            Notation notation = Notation::notation_with_attributes("breath", attributes, "articulations", breath);
            notation.set_visible(visible_);
            notations_.push_back(notation);
        } else if (e_.name() == "caesura") {
            loia::Vec<XmlStreamReader::Attribute> attributes = e_.attributes();
            loia::String value = e_.read_text();
            engrave::score::SymId caesura = SymId::NO_SYM;
            if (value == "curved") {
                caesura = SymId::CAESURA_CURVED;
            } else if (value == "short") {
                caesura = SymId::CAESURA_SHORT;
            } else if (value == "thick") {
                caesura = SymId::CAESURA_THICK;
            } else if (value == "single") {
                caesura = SymId::CAESURA_SINGLE_STROKE;
            } else { // Use as the default symbol
                caesura = SymId::CAESURA;
            }
            Notation notation = Notation::notation_with_attributes("breath", attributes, "articulations", caesura);
            notation.set_visible(visible_);
            notations_.push_back(notation);
        } else if (e_.name() == "doit" || e_.name() == "falloff" || e_.name() == "plop" || e_.name() == "scoop") {
            Notation artic = Notation::notation_with_attributes("chord-line", e_.attributes(), "articulations");
            artic.set_sub_type(engrave::base::text_ops::from_ascii(e_.name()));
            artic.set_visible(visible_);
            notations_.push_back(artic);
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "other-articulation") {
            const loia::String smufl = e_.attribute("smufl");
            SymId sid = SymNames::sym_id_by_name(smufl, SymId::NO_SYM);
            Notation artic =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "articulations", sid);
            const loia::String artic_text = e_.read_text();
            artic.set_text(artic_text);

            if (!smufl.empty() || !artic_text.empty()) {
                artic.set_visible(visible_);
                notations_.push_back(artic);
            }
        } else {
            skip_log_curr_elem();
        }
    }
}

//---------------------------------------------------------
//   ornaments
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/ornaments node.
 */

void MusicXmlParserNotations::ornaments() {
    bool trill_mark = false;
    // <trill-mark placement="above"/>
    while (e_.read_next_start_element()) {
        SymId id{SymId::NO_SYM};
        if (convert_articulation_to_sym_id(engrave::base::text_ops::from_ascii(e_.name()), id)) {
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "ornaments", id);
            notation.set_visible(visible_);
            notations_.push_back(notation);
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "trill-mark") {
            trill_mark = true;
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "wavy-line") {
            bool wavy_line_type_was_start = (wavy_line_type_ == "start");
            wavy_line_type_ = e_.attribute("type");
            wavy_line_no_ = e_.int_attribute("number");
            if (wavy_line_no_ > 0) {
                wavy_line_no_--;
            }
            // any grace note containing a wavy-line stop means
            // last note of a grace after set has been found
            // remember wavy-line stop
            if (wavy_line_type_ == "stop") {
                wavy_line_stop_ = true;
            }
            // check for start and stop on same note
            if (wavy_line_type_was_start && wavy_line_type_ == "stop") {
                wavy_line_type_ = "startstop";
            }
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "tremolo") {
            has_tremolo_ = true;
            tremolo_color_ = Color::from_string(e_.attribute("color"));
            tremolo_type_ = e_.attribute("type");
            tremolo_smufl_ = e_.attribute("smufl");
            tremolo_nr_ = e_.read_int();
        } else if (e_.name() == "inverted-mordent" || e_.name() == "mordent") {
            mordent_normal_or_inverted();
        } else if (e_.name() == "other-ornament") {
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "ornaments");
            notation.set_visible(visible_);
            notations_.push_back(notation);
            e_.skip_current_element(); // skip but don't log
        } else {
            skip_log_curr_elem();
        }
    }

    // note that mscore wavy line already implicitly includes a trillsym
    // so don't add an additional one
    if (trill_mark && wavy_line_type_ != "start" && wavy_line_type_ != "startstop") {
        Notation ornament = Notation::notation_with_attributes("trill-mark", e_.attributes(), "ornaments", SymId::ORNAMENT_TRILL);
        ornament.set_visible(visible_);
        notations_.push_back(ornament);
    }
}

//---------------------------------------------------------
//   technical
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/technical node.
 */

void MusicXmlParserNotations::technical() {
    while (e_.read_next_start_element()) {
        SymId id{SymId::NO_SYM};
        const loia::String smufl = e_.attribute("smufl");
        if (!smufl.empty()) {
            id = SymNames::sym_id_by_name(smufl, SymId::NO_SYM);
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "technical", id);
            notation.set_visible(visible_);
            notations_.push_back(notation);
            e_.skip_current_element();
        } else if (convert_articulation_to_sym_id(engrave::base::text_ops::from_ascii(e_.name()), id)) {
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "technical", id);
            notation.set_visible(visible_);
            notations_.push_back(notation);
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "fingering" || e_.name() == "fret" || e_.name() == "pluck" || e_.name() == "string" || e_.name() == "tap") {
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "technical");
            notation.set_text(e_.read_text());
            notation.set_visible(visible_);
            notations_.push_back(notation);
        } else if (e_.name() == "harmonic") {
            harmonic();
        } else if (e_.name() == "handbell") {
            const loia::Vec<XmlStreamReader::Attribute> attributes = e_.attributes();
            convert_articulation_to_sym_id(e_.read_text(), id);
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), attributes, "technical", id);
            notation.set_visible(visible_);
            notations_.push_back(notation);
        } else if (e_.name() == "harmon-mute") {
            harmon_mute();
        } else if (e_.name() == "hole") {
            hole();
        } else if (e_.name() == "tap") {
            id = (e_.attribute("hand") == "left") ? SymId::GUITAR_LEFT_HAND_TAPPING : SymId::GUITAR_RIGHT_HAND_TAPPING;
            Notation notation =
                Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "technical");
            notation.set_visible(visible_);
            notations_.push_back(notation);
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "other-technical") {
            other_technical();
        } else {
            skip_log_curr_elem();
        }
    }
}

void MusicXmlParserNotations::other_technical() {
    const Color color = Color::from_string(e_.attribute("color"));
    const loia::String text = e_.read_text();

    if (text == "z") {
        // Buzz roll
        has_tremolo_ = true;
        tremolo_nr_ = 0;
        tremolo_type_ = "unmeasured";
        tremolo_color_ = color;
    }
}

//---------------------------------------------------------
//   harmonic
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/technical/harmonic node.
 */

void MusicXmlParserNotations::harmonic() {
    Notation notation = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "technical",
                                                           SymId::STRINGS_HARMONIC);

    while (e_.read_next_start_element()) {
        loia::String name = engrave::base::text_ops::from_ascii(e_.name());
        if (name == "natural") {
            notation.set_sub_type(name);
            notation.set_visible(visible_);
            e_.skip_current_element();     // skip but don't log
        } else if (name == "artificial") { // TODO: add artificial harmonic when supported by MuseScore
            logger_->log_error(engrave::base::text_ops::arg("unsupported harmonic type/pitch '%1'", name), &e_);
            notation.set_sym_id(SymId::NO_SYM);
            e_.skip_current_element();
        } else {
            e_.skip_current_element();
        }
    }

    notations_.push_back(notation);
}

//---------------------------------------------------------
//   harmonMute
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/technical/harmon-mute node.
 */

void MusicXmlParserNotations::harmon_mute() {
    engrave::score::SymId mute = SymId::BRASS_HARMON_MUTE_CLOSED;
    const loia::Vec<XmlStreamReader::Attribute> attributes = e_.attributes();
    while (e_.read_next_start_element()) {
        loia::String name = engrave::base::text_ops::from_ascii(e_.name());
        if (name == "harmon-closed") {
            const loia::String location = e_.attribute("location");
            loia::String value = e_.read_text();
            if (value == "yes") {
                mute = SymId::BRASS_HARMON_MUTE_CLOSED;
            } else if (value == "no") {
                mute = SymId::BRASS_HARMON_MUTE_STEM_OPEN;
            } else if (value == "half") {
                if (location == "left") {
                    mute = SymId::BRASS_HARMON_MUTE_STEM_HALF_LEFT;
                } else if (location == "right") {
                    mute = SymId::BRASS_HARMON_MUTE_STEM_HALF_RIGHT;
                } else {
                    logger_->log_error(engrave::base::text_ops::arg("unsupported harmon-closed location '%1'", location), &e_);
                    mute = SymId::BRASS_HARMON_MUTE_STEM_HALF_LEFT;
                }
            }
        } else {
            e_.skip_current_element();
        }
    }
    Notation notation = Notation::notation_with_attributes("harmon-closed", attributes, "technical", mute);
    notation.set_visible(visible_);
    notations_.push_back(notation);
}

//---------------------------------------------------------
//   hole
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/technical/hole node.
 */

void MusicXmlParserNotations::hole() {
    engrave::score::SymId hole = SymId::NO_SYM;
    const loia::Vec<XmlStreamReader::Attribute> attributes = e_.attributes();
    while (e_.read_next_start_element()) {
        if (e_.name() == "hole-closed") {
            const loia::String location = e_.attribute("location");
            const loia::String value = e_.read_text();
            if (value == "yes") {
                hole = SymId::WIND_CLOSED_HOLE;
            } else if (value == "no") {
                hole = SymId::WIND_OPEN_HOLE;
            } else if (value == "half") {
                if (location == "bottom") {
                    hole = SymId::WIND_HALF_CLOSED_HOLE2;
                } else if (location == "right") {
                    hole = SymId::WIND_HALF_CLOSED_HOLE1;
                } else {
                    logger_->log_error(engrave::base::text_ops::arg("unsupported hole-closed location '%1'", location), &e_);
                    hole = SymId::WIND_HALF_CLOSED_HOLE3;
                }
            }
        } else {
            e_.skip_current_element();
        }
    }
    Notation notation = Notation::notation_with_attributes("hole-closed", attributes, "technical", hole);
    notation.set_visible(visible_);
    notations_.push_back(notation);
}

//---------------------------------------------------------
//   addTechnical
//---------------------------------------------------------

void MusicXmlParserNotations::add_technical(const Notation &notation, Note *note) {
    const loia::String placement = notation.attribute("placement");
    const loia::String font_weight = notation.attribute("font-weight");
    const double font_size = engrave::base::text_ops::to_double(notation.attribute("font-size"));
    const loia::String font_style = notation.attribute("font-style");
    const loia::String font_family = notation.attribute("font-family");
    const Color color = Color::from_string(notation.attribute("color"));
    if (notation.name() == "fingering") {
        // TODO: distinguish between keyboards (style TextStyleName::FINGERING)
        // and (plucked) strings (style TextStyleName::LH_GUITAR_FINGERING)
        add_text_to_note(e_.byte_offset(), notation.text(), placement, font_weight, font_size, font_style, font_family, notation.visible(),
                         color, TextStyleType::FINGERING, score_, note, pass2_.configuration()->need_use_default_font());
    } else if (notation.name() == "fret") {
        int fret = engrave::base::text_ops::to_int(notation.text());
        if (note) {
            if (note->staff()->is_tab_staff(Fraction(0, 1))) {
                note->set_fret(fret);
            }
        } else {
            logger_->log_error("no note for fret", &e_);
        }
    } else if (notation.name() == "pluck") {
        add_text_to_note(e_.byte_offset(), notation.text(), placement, font_weight, font_size, font_style, font_family, notation.visible(),
                         color, TextStyleType::RH_GUITAR_FINGERING, score_, note, pass2_.configuration()->need_use_default_font());
    } else if (notation.name() == "string") {
        if (note) {
            if (note->staff()->is_tab_staff(Fraction(0, 1))) {
                note->set_string(engrave::base::text_ops::to_int(notation.text()) - 1);
            } else {
                add_text_to_note(e_.byte_offset(), notation.text(), placement, font_weight, font_size, font_style, font_family,
                                 notation.visible(), color, TextStyleType::STRING_NUMBER, score_, note,
                                 pass2_.configuration()->need_use_default_font());
            }
        } else {
            logger_->log_error("no note for string", &e_);
        }
    } else if (notation.name() == "tap") {
        if (note) {
            add_tap_to_chord(notation, note->chord());
        } else {
            logger_->log_error("no note for tap", &e_);
        }
    }
}

void MusicXmlParserNotations::arpeggio() {
    arpeggio_type_ = e_.attribute("direction");
    if (arpeggio_type_.empty()) {
        arpeggio_type_ = "none";
    }
    arpeggio_no_ = e_.int_attribute("number");
    if (arpeggio_no_ == 0) {
        arpeggio_no_ = 1;
    }
    arpeggio_color_ = Color::from_string(e_.attribute("color"));
    e_.skip_current_element(); // skip but don't log
}

//---------------------------------------------------------
//   mordentNormalOrInverted
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/ornaments/mordent
 and /score-partwise/part/measure/note/notations/ornaments/inverted-mordent nodes.
 */

void MusicXmlParserNotations::mordent_normal_or_inverted() {
    Notation notation = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "ornaments");
    notation.set_text(e_.read_text());
    notation.set_visible(visible_);
    notations_.push_back(notation);
}

//---------------------------------------------------------
//   glissandoSlide
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/glissando
 and /score-partwise/part/measure/note/notations/slide nodes.
 */

void MusicXmlParserNotations::glissando_slide() {
    Notation notation = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "notations");
    notation.set_text(e_.read_text());
    notations_.push_back(notation);
}

//---------------------------------------------------------
//   addGlissandoSlide
//---------------------------------------------------------

static void add_glissando_slide(const Notation &notation, Note *note, Glissando *glissandi[::engrave::io::musicxml::max_number_level][2],
                                MusicXmlSpannerMap &spanners, MusicXmlLogger *logger, const XmlStreamReader *const xmlreader) {
    int glissando_number = engrave::base::text_ops::to_int(notation.attribute("number"));
    if (glissando_number > 0) {
        glissando_number--;
    }
    const loia::String glissando_type = notation.attribute("type");
    const bool glissando_tag = notation.name() != "slide";
    const loia::String line_type = notation.attribute("line-type");
    Glissando *&gliss = glissandi[glissando_number][glissando_tag];

    const Fraction tick = note->tick();
    const track_idx_t track = note->track();

    if (glissando_type == "start") {
        const loia::String glissando_text = notation.text();
        if (gliss) {
            logger->log_error(engrave::base::text_ops::arg("overlapping glissando/slide number %1", glissando_number + 1), xmlreader);
        } else if (!note) {
            logger->log_error(engrave::base::text_ops::arg("no note for glissando/slide number %1 start", glissando_number + 1), xmlreader);
        } else {
            gliss = Factory::create_glissando(note);
            gliss->set_start_element(note);
            gliss->set_tick(tick);
            gliss->set_track(track);
            gliss->set_visible(notation.visible());
            color_item(gliss, Color::from_string(notation.attribute("color")));
            if (line_type == "dashed") {
                gliss->set_line_style(LineType::DASHED);
            } else if (line_type == "dotted") {
                gliss->set_line_style(LineType::DOTTED);
            } else if (line_type == "solid" || line_type.empty()) {
                gliss->set_line_style(LineType::SOLID);
            }
            gliss->set_text(glissando_text);
            gliss->set_glissando_type(glissando_tag || (line_type == "wavy") ? GlissandoType::WAVY : GlissandoType::STRAIGHT);
            const GlissandoStyle instrument_style = note->part()->instrument(tick)->glissando_style();
            if (instrument_style != gliss->glissando_style()) {
                gliss->set_glissando_style(instrument_style);
                // the instrument's style, not the score's: keep it when the score is saved
                gliss->set_property_flags(Pid::GLISS_STYLE, PropertyFlags::UNSTYLED);
            }
            spanners[gliss] = loia::Pair<int, int>{tick.ticks(), -1};
            // LOGD("glissando/slide=%p inserted at first tick %d", gliss, tick);
        }
    } else if (glissando_type == "stop") {
        if (!gliss) {
            logger->log_error(engrave::base::text_ops::arg("glissando/slide number %1 stop without start", glissando_number + 1),
                              xmlreader);
        } else if (!note) {
            logger->log_error(engrave::base::text_ops::arg("no note for glissando/slide number %1 stop", glissando_number + 1), xmlreader);
        } else if (gliss->tick() == tick) {
            // A gliss starting and ending on the same tick is a fall
            ChordLine *cl = Factory::create_chord_line(note->chord());
            cl->set_chord_line_type(ChordLineType::FALL);
            cl->set_wavy(gliss->glissando_type() == GlissandoType::WAVY ? true : false);
            cl->set_straight(true);
            cl->set_ownership_parent(note);
            note->chord()->add(cl);
            spanners.erase(gliss);
            delete gliss;
            gliss = nullptr;
        } else {
            // Remove glissandos longer than 16 beats
            if ((tick + note->chord()->ticks()) - gliss->tick() >= Fraction(4, 1)) {
                logger->log_error(engrave::base::text_ops::arg("glissando/slide number %1 too long (%2)", glissando_number + 1,
                                                               ((tick + note->chord()->ticks()) - gliss->tick()).ticks()),
                                  xmlreader);
                spanners.erase(gliss);
            } else {
                spanners[gliss].second = tick.ticks() + note->chord()->ticks().ticks();
                gliss->set_end_element(note);
                gliss->set_tick2(tick);
                gliss->set_track2(track);
                // LOGD("glissando/slide=%p second tick %d", gliss, tick);
            }
            gliss = nullptr;
        }
    } else {
        logger->log_error(engrave::base::text_ops::arg("unknown glissando/slide type %1", glissando_type), xmlreader);
    }
}

//---------------------------------------------------------
//   addArpeggio
//---------------------------------------------------------

static void add_arpeggio(ChordRest *cr, loia::String &arpeggio_type, int arpeggio_no, Color arpeggio_color, ArpeggioMap &arp_map,
                         DelayedArpMap &delayed_arps) {
    if (cr->is_rest() && !arpeggio_type.empty()) {
        // If the arpeggio is attached to a rest, store to add to the next available chord
        DelayedArpeggio delayed_arp(arpeggio_type, arpeggio_no);
        delayed_arps.emplace(cr->tick().ticks(), delayed_arp);
    } else {
        // Retrieve stored arpeggio to add to this chord
        DelayedArpeggio delayed_arp = engrave::base::value(delayed_arps, cr->tick().ticks(), DelayedArpeggio("", 0));
        if (!delayed_arp.arpeggio_type_.empty()) {
            arpeggio_type = delayed_arp.arpeggio_type_;
            arpeggio_no = delayed_arp.arpeggio_no_;
            delayed_arps.erase(cr->tick().ticks());
        }
    }

    // If no current arpeggio with same number add new
    // If not, expand span
    // no support for arpeggio on rest
    const loia::Vec<MusicXmlArpeggioDesc> arps = engrave::base::values(arp_map, cr->tick().ticks());
    Arpeggio *cur_arp = nullptr;
    for (const MusicXmlArpeggioDesc arp : arps) {
        if (arp.no == arpeggio_no) {
            cur_arp = arp.arp;
        }
    }

    if (cur_arp) {
        track_idx_t chord_track = cr->track();
        track_idx_t arp_track = cur_arp->track();
        track_idx_t span = cr->track() - cur_arp->track();
        if (chord_track > arp_track && span != 0) {
            cur_arp->set_span(static_cast<int>(span + 1));
        }
    } else {
        if (!arpeggio_type.empty() && cr->is_chord()) {
            Arpeggio *arpeggio = Factory::create_arpeggio(engrave::score::to_chord(cr));
            arpeggio->set_arpeggio_type(ArpeggioType::NORMAL);
            if (arpeggio_type == "up") {
                arpeggio->set_arpeggio_type(ArpeggioType::UP);
            } else if (arpeggio_type == "down") {
                arpeggio->set_arpeggio_type(ArpeggioType::DOWN);
            } else if (arpeggio_type == "non-arpeggiate") {
                arpeggio->set_arpeggio_type(ArpeggioType::BRACKET);
            }
            color_item(arpeggio, arpeggio_color);
            // there can be only one
            if (!(to_chord(cr))->arpeggio()) {
                cr->add(arpeggio);

                MusicXmlArpeggioDesc arp_desc(arpeggio, arpeggio_no);
                arp_map.emplace(cr->tick().ticks(), arp_desc);
            }
        }
    }
}

//---------------------------------------------------------
//   addTie
//---------------------------------------------------------

static void add_tie(const Notation &notation, Note *note, const track_idx_t track, MusicXmlTieMap &ties,
                    loia::Vec<Note *> &unstarted_tie_notes, loia::Vec<Note *> &unended_tie_notes, MusicXmlLogger *logger,
                    const XmlStreamReader *const xmlreader, bool import_layout) {
    IF_ASSERT_FAILED(note) { return; }

    const loia::String type = notation.attribute("type");
    const loia::String orientation = notation.attribute("orientation");
    const loia::String placement = notation.attribute("placement");
    const loia::String line_type = notation.attribute("line-type");

    TieLocation loc = TieLocation(note->pitch(), note->track());

    if (type.empty()) {
        // ignore, nothing to do
    } else if (type == "start") {
        if (Tie *active_tie = engrave::base::value(ties, loc, nullptr)) {
            logger->log_error(loia::String("Tie already active"), xmlreader);
            unended_tie_notes.push_back(active_tie->start_note());
            ties.erase(loc);
        }
        ties[loc] = Factory::create_tie(note);
        Tie *curr_tie = ties[loc];
        note->set_tie_for(curr_tie);
        curr_tie->set_start_note(note);
        curr_tie->set_track(track);
        curr_tie->set_visible(notation.visible());
        color_item(curr_tie, Color::from_string(notation.attribute("color")));

        if (import_layout) {
            if (orientation == "over" || placement == "above") {
                curr_tie->set_slur_direction(DirectionV::UP);
            } else if (orientation == "under" || placement == "below") {
                curr_tie->set_slur_direction(DirectionV::DOWN);
            } else if (!orientation.empty() || !placement.empty()) {
                logger->log_error(engrave::base::text_ops::arg("unknown tied orientation/placement: %1/%2", orientation, placement),
                                  xmlreader);
            }
        }

        if (line_type == "dashed") {
            curr_tie->set_style_type(SlurStyleType::DASHED);
        } else if (line_type == "dotted") {
            curr_tie->set_style_type(SlurStyleType::DOTTED);
        } else if (line_type == "solid" || line_type.empty()) {
            curr_tie->set_style_type(SlurStyleType::SOLID);
        }
        curr_tie = nullptr;
    } else if (type == "stop") {
        if (Tie *curr_tie = engrave::base::value(ties, loc, nullptr)) {
            const Note *start_note = curr_tie->start_note();
            const Chord *start_chord = start_note ? start_note->chord() : nullptr;
            const Chord *end_chord = note->chord();
            const Measure *start_measure = start_chord ? start_chord->measure() : nullptr;
            if (start_measure == end_chord->measure() ||
                (start_chord && start_chord->tick() + start_chord->measure()->ticks() >= end_chord->tick())) {
                // only connect if they're in the same bar or no further than a full measure apart
                curr_tie->set_end_note(note);
                note->set_tie_back(curr_tie);
            } else {
                logger->log_error(loia::String("Intervening note in voice"), xmlreader);
                unstarted_tie_notes.push_back(note);
                unended_tie_notes.push_back(curr_tie->start_note());
            }
            ties.erase(loc);
        } else {
            unstarted_tie_notes.push_back(note);
            logger->log_error(loia::String("Non-started tie terminated. No-op."), xmlreader);
        }
    } else if (type == "let-ring") {
        LaissezVib *lv_tie = Factory::create_laissez_vib(note);
        lv_tie->set_visible(notation.visible());
        color_item(lv_tie, Color::from_string(notation.attribute("color")));

        if (import_layout) {
            if (orientation == "over" || placement == "above") {
                lv_tie->set_slur_direction(DirectionV::UP);
            } else if (orientation == "under" || placement == "below") {
                lv_tie->set_slur_direction(DirectionV::DOWN);
            } else if (!orientation.empty() || !placement.empty()) {
                logger->log_error(engrave::base::text_ops::arg("unknown tied orientation/placement: %1/%2", orientation, placement),
                                  xmlreader);
            }
        }

        if (line_type == "dashed") {
            lv_tie->set_style_type(SlurStyleType::DASHED);
        } else if (line_type == "dotted") {
            lv_tie->set_style_type(SlurStyleType::DOTTED);
        } else if (line_type == "solid" || line_type.empty()) {
            lv_tie->set_style_type(SlurStyleType::SOLID);
        }

        note->score()->add_element_linked(lv_tie);
    } else {
        logger->log_error(engrave::base::text_ops::arg("unknown tied type %1", type), xmlreader);
    }
}

//---------------------------------------------------------
//   addWavyLine
//---------------------------------------------------------

static void add_wavy_line(ChordRest *cr, const Fraction &tick, const int wavy_line_no, const loia::String &wavy_line_type,
                          MusicXmlSpannerMap &spanners, TrillStack &trills, MusicXmlLogger *logger,
                          const XmlStreamReader *const xmlreader) {
    if (!wavy_line_type.empty()) {
        const Fraction ticks = cr->ticks();
        const track_idx_t track = cr->track();
        Trill *&trill = trills[wavy_line_no];
        if (wavy_line_type == "start" || wavy_line_type == "startstop") {
            if (trill) {
                logger->log_error(engrave::base::text_ops::arg("overlapping wavy-line number %1", wavy_line_no + 1), xmlreader);
            } else {
                trill = Factory::create_trill(cr->score()->dummy());
                trill->set_track(track);
                trill->set_track2(track);

                trill->set_ornament(Factory::create_ornament(cr));
                trill->ornament()->set_anchor(ArticulationAnchor::AUTO);

                if (wavy_line_type == "start") {
                    spanners[trill] = loia::Pair<int, int>{tick.ticks(), -1};
                    // LOGD("trill=%p inserted at first tick %d", trill, tick);
                }
                if (wavy_line_type == "startstop") {
                    spanners[trill] = loia::Pair<int, int>{tick.ticks(), tick.ticks() + ticks.ticks()};
                    trill = nullptr;
                    // LOGD("trill=%p inserted at first tick %d second tick %d", trill, tick, tick);
                }
            }
        } else if (wavy_line_type == "stop") {
            if (!trill) {
                logger->log_error(engrave::base::text_ops::arg("wavy-line number %1 stop without start", wavy_line_no + 1), xmlreader);
            } else {
                spanners[trill].second = tick.ticks() + ticks.ticks();
                // LOGD("trill=%p second tick %d", trill, tick);
                trill = nullptr;
            }
        } else {
            logger->log_error(engrave::base::text_ops::arg("unknown wavy-line type %1", wavy_line_type), xmlreader);
        }
    }
}

//---------------------------------------------------------
//   addBreath
//---------------------------------------------------------

static void add_breath(const Notation &notation, ChordRest *cr) {
    const SymId breath = notation.sym_id();
    const loia::String placement = notation.attribute("placement");

    Segment *const seg = cr->measure()->get_segment(SegmentType::BREATH, cr->tick() + cr->ticks());
    Breath *const b = Factory::create_breath(seg);
    // b->setTrack(trk + voice); TODO check next line
    b->set_track(cr->track());
    b->set_sym_id(breath);
    b->set_visible(notation.visible());
    b->set_placement(placement == "below" ? PlacementV::BELOW : PlacementV::ABOVE);
    b->set_property_flags(Pid::PLACEMENT, PropertyFlags::UNSTYLED);
    color_item(b, Color::from_string(notation.attribute("color")));
    seg->add(b);
}

//---------------------------------------------------------
//   addChordLine
//---------------------------------------------------------

static void add_chord_line(const Notation &notation, Note *note, MusicXmlLogger *logger, const XmlStreamReader *const xmlreader) {
    const loia::String chord_line_type = notation.sub_type();
    const loia::String line_type = notation.attribute("line-type");
    const loia::String line_shape = notation.attribute("line-shape");
    if (!chord_line_type.empty()) {
        if (note) {
            ChordLine *const chordline = Factory::create_chord_line(note->chord());
            if (chord_line_type == "falloff") {
                chordline->set_chord_line_type(ChordLineType::FALL);
            } else if (chord_line_type == "doit") {
                chordline->set_chord_line_type(ChordLineType::DOIT);
            } else if (chord_line_type == "plop") {
                chordline->set_chord_line_type(ChordLineType::PLOP);
            } else if (chord_line_type == "scoop") {
                chordline->set_chord_line_type(ChordLineType::SCOOP);
            }
            if (line_shape == "straight") {
                chordline->set_straight(true);
            }
            if (line_type == "wavy") {
                chordline->set_wavy(true);
            } else if (!line_type.empty() && line_type != "solid") {
                logger->log_error(engrave::base::text_ops::arg("unsupported line-type: %1", line_type), xmlreader);
            }
            chordline->set_visible(notation.visible());
            color_item(chordline, Color::from_string(notation.attribute("color")));
            note->chord()->add(chordline);
        } else {
            logger->log_error(engrave::base::text_ops::arg("no note for %1", chord_line_type), xmlreader);
        }
    }
}

//---------------------------------------------------------
//   notationWithAttributes
//---------------------------------------------------------

/**
 Helper function to create Notation with initial attributes.
 */

Notation Notation::notation_with_attributes(const loia::String &name, const loia::Vec<XmlStreamReader::Attribute> &attributes,
                                            const loia::String &parent, const SymId &sym_id) {
    Notation notation = Notation(name, parent, sym_id);
    for (const XmlStreamReader::Attribute &attr : attributes) {
        notation.add_attribute(engrave::base::text_ops::from_ascii(attr.name), attr.value);
    }
    return notation;
}

//---------------------------------------------------------
//   addAttribute
//---------------------------------------------------------

void Notation::add_attribute(const loia::String &name, const loia::String &value) { attributes_.emplace(name, value); }

//---------------------------------------------------------
//   attribute
//---------------------------------------------------------

loia::String Notation::attribute(const loia::String &name) const {
    const auto it = attributes_.find(name);
    return (it != attributes_.end()) ? it->second : loia::String();
}

//---------------------------------------------------------
//   print
//---------------------------------------------------------

loia::String Notation::print() const {
    loia::String res = name_;

    for (auto const &pair : attributes_) {
        res += " ";
        res += pair.first;
        res += " ";
        res += pair.second;
    }

    if (!text_.empty()) {
        res += " ";
        res += text_;
    }
    return res;
}

//---------------------------------------------------------
//   MusicXmlParserNotations
//---------------------------------------------------------

MusicXmlParserNotations::MusicXmlParserNotations(XmlStreamReader &e, Score *score, MusicXmlLogger *logger, MusicXmlParserPass2 &pass2)
    : e_(e), pass2_(pass2), score_(score), logger_(logger) {
    // nothing
}

//---------------------------------------------------------
//   addError
//---------------------------------------------------------

// notes:
// when the parser gets out of sync, only a single error stack is reported
// even when e.g. two incorrect notations are present
// line number will be added by pass 2

void MusicXmlParserNotations::add_error(const loia::String &error) {
    if (!error.empty()) {
        logger_->log_error(error, &e_);
        errors_ += error;
    }
}

//---------------------------------------------------------
//   skipLogCurrElem
//---------------------------------------------------------

/**
 Skip the current element, log debug as info.
 */

void MusicXmlParserNotations::skip_log_curr_elem() {
    //logger_->log_debug_info(muse::text_ops::arg("skipping '%1'", e_.name()), &e_);
    e_.skip_current_element();
}

//---------------------------------------------------------
//   parse
//---------------------------------------------------------

void MusicXmlParserNotations::parse() {
    visible_ = e_.ascii_attribute("print-object") != "no";

    while (e_.read_next_start_element()) {
        if (e_.name() == "arpeggiate") {
            arpeggio();
        } else if (e_.name() == "articulations") {
            articulations();
        } else if (e_.name() == "dynamics") {
            dynamics();
        } else if (e_.name() == "fermata") {
            fermata();
        } else if (e_.name() == "glissando") {
            glissando_slide();
        } else if (e_.name() == "hammer-on") {
            slur();
        } else if (e_.name() == "non-arpeggiate") {
            arpeggio_color_ = Color::from_string(e_.attribute("color"));
            arpeggio_type_ = "non-arpeggiate";
            e_.skip_current_element(); // skip but don't log
        } else if (e_.name() == "ornaments") {
            ornaments();
        } else if (e_.name() == "pull-off") {
            slur();
        } else if (e_.name() == "slur") {
            slur();
        } else if (e_.name() == "slide") {
            glissando_slide();
        } else if (e_.name() == "technical") {
            technical();
        } else if (e_.name() == "tied") {
            tied();
        } else if (e_.name() == "tuplet") {
            tuplet();
        } else if (e_.name() == "other-notation") {
            other_notation();
        } else {
            skip_log_curr_elem();
        }
    }

    /*
    for (const auto& notation : _notations) {
          LOGD("%s", notation.print().c_str());
          }
     */

    add_error(check_at_end_element(e_, "notations"));
}

//---------------------------------------------------------
//   addNotation
//---------------------------------------------------------

void MusicXmlParserNotations::add_notation(const Notation &notation, ChordRest *const cr, Note *const note) {
    if (notation.sym_id() != SymId::NO_SYM) {
        if (notation.name() == "breath") {
            add_breath(notation, cr);
        } else if (notation.name() == "fermata") {
            add_fermata_to_chord(notation, cr);

            // Terminate tempo line
            const InferredTempoLineStack &lines = pass2_.get_inferred_tempo_line();
            terminate_inferred_line(lines, cr->tick(), cr->track(), pass2_.configuration()->infer_text_type());
        } else if (notation.parent() == "ornaments") {
            add_turn_to_chord(notation, cr);
        } else {
            add_articulation_to_chord(notation, cr);
        }
    } else if (notation.parent() == "ornaments") {
        if (notation.name() == "mordent" || notation.name() == "inverted-mordent") {
            add_mordent_to_chord(notation, cr);
        } else if (notation.name() == "other-ornament") {
            add_other_ornament_to_chord(notation, cr);
        }
    } else if (notation.parent() == "articulations") {
        if (note && notation.name() == "chord-line") {
            add_chord_line(notation, note, logger_, &e_);
        }
    } else {
        // LOGD("addNotation: notation has been skipped: %s %s", notation.name().c_str(), notation.parent().c_str());
    }
}

//---------------------------------------------------------
//   addToScore
//---------------------------------------------------------

/**
 Add the notations found to the score.
 Note that some notations attach to notes only in MuseScore,
 which means trying to attach them to a rest will crash,
 as in that case note is a nullptr.
 */

void MusicXmlParserNotations::add_to_score(ChordRest *const cr, Note *const note, const Fraction &tick, SlurStack &slurs,
                                           Glissando *glissandi[::engrave::io::musicxml::max_number_level][2], MusicXmlSpannerMap &spanners,
                                           TrillStack &trills, MusicXmlTieMap &ties, loia::Vec<Note *> &unstarted_tie_notes,
                                           loia::Vec<Note *> &unended_tie_notes, ArpeggioMap &arp_map, DelayedArpMap &delayed_arps) {
    add_arpeggio(cr, arpeggio_type_, arpeggio_no_, arpeggio_color_, arp_map, delayed_arps);
    add_wavy_line(cr, tick, wavy_line_no_, wavy_line_type_, spanners, trills, logger_, &e_);

    for (const Notation &notation : notations_) {
        if (notation.sym_id() != SymId::NO_SYM) {
            add_notation(notation, cr, note);
        } else if (notation.name() == "slur" || notation.name() == "hammer-on" || notation.name() == "pull-off") {
            add_slur(notation, slurs, cr, note, tick, logger_, &e_, pass2_.configuration()->import_layout());
        } else if (note && (notation.name() == "glissando" || notation.name() == "slide")) {
            add_glissando_slide(notation, note, glissandi, spanners, logger_, &e_);
        } else if (note && notation.name() == "tied") {
            add_tie(notation, note, cr->track(), ties, unstarted_tie_notes, unended_tie_notes, logger_, &e_,
                    pass2_.configuration()->import_layout());
        } else if (note && notation.parent() == "technical") {
            add_technical(notation, note);
        } else {
            add_notation(notation, cr, note);
        }
    }

    for (const MusicXmlDynamic &d : dynamics_list_) {
        Dynamic *dynamic = create_imported_dynamic(score_, d);
        pass2_.add_elem_offset(dynamic, cr->track(), d.placement, cr->measure(), tick);
    }
}

//---------------------------------------------------------
//   stem
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/stem node.
 */

void MusicXmlParserPass2::stem(DirectionV &sd, bool &nost) {
    // defaults
    sd = DirectionV::AUTO;
    nost = false;

    loia::String s = e_.read_text();

    if (s == "up") {
        sd = DirectionV::UP;
    } else if (s == "down") {
        sd = DirectionV::DOWN;
    } else if (s == "none") {
        nost = true;
    } else if (s == "double") {
    } else {
        logger_->log_error(engrave::base::text_ops::arg("unknown stem direction %1", s), &e_);
    }
}

//---------------------------------------------------------
//   fermata
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/fermata node.
 Note: MusicXML common.mod: "An empty fermata element represents a normal fermata."
 */

void MusicXmlParserNotations::fermata() {
    Notation notation = Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "notations");
    const loia::String fermata_text = e_.read_text();

    notation.set_sym_id(convert_fermata_to_sym_id(fermata_text));
    notation.set_text(fermata_text);
    notation.set_visible(visible_);
    notations_.push_back(notation);
}

//---------------------------------------------------------
//   tuplet
//---------------------------------------------------------

/**
 Parse the /score-partwise/part/measure/note/notations/tuplet node.
 */

void MusicXmlParserNotations::tuplet() {
    const loia::String tuplet_type = e_.attribute("type");
    const loia::String tuplet_placement = e_.attribute("placement");
    const loia::String tuplet_bracket = e_.attribute("bracket");
    const loia::String tuplet_show_number = e_.attribute("show-number");

    // ignore possible children (currently not supported)
    e_.skip_current_element();

    if (tuplet_type == "start") {
        tuplet_desc_.type = MusicXmlStartStop::START;
    } else if (tuplet_type == "stop") {
        tuplet_desc_.type = MusicXmlStartStop::STOP;
    } else if (!tuplet_type.empty() && tuplet_type != "start" && tuplet_type != "stop") {
        logger_->log_error(engrave::base::text_ops::arg("unknown tuplet type '%1'", tuplet_type), &e_);
    }

    // set bracket, leave at default if unspecified
    if (tuplet_bracket == "yes") {
        tuplet_desc_.bracket = TupletBracketType::SHOW_BRACKET;
    } else if (tuplet_bracket == "no") {
        tuplet_desc_.bracket = TupletBracketType::SHOW_NO_BRACKET;
    }

    // set number, default is "actual" (=NumberType::SHOW_NUMBER)
    if (tuplet_show_number == "both") {
        tuplet_desc_.shownumber = TupletNumberType::SHOW_RELATION;
    } else if (tuplet_show_number == "none") {
        tuplet_desc_.shownumber = TupletNumberType::NO_TEXT;
    } else {
        tuplet_desc_.shownumber = TupletNumberType::SHOW_NUMBER;
    }

    // set number and bracket placement
    if (tuplet_placement == "above") {
        tuplet_desc_.direction = DirectionV::UP;
    } else if (tuplet_placement == "below") {
        tuplet_desc_.direction = DirectionV::DOWN;
    } else if (tuplet_placement.empty()) {
        // ignore
    } else {
        logger_->log_error(engrave::base::text_ops::arg("unknown tuplet placement: %1", tuplet_placement), &e_);
    }
}

void MusicXmlParserNotations::other_notation() {
    const loia::String type = e_.attribute("type");
    const loia::String smufl = e_.attribute("smufl");

    if (!smufl.empty()) {
        SymId id = SymNames::sym_id_by_name(smufl, SymId::NO_SYM);
        Notation notation =
            Notation::notation_with_attributes(engrave::base::text_ops::from_ascii(e_.name()), e_.attributes(), "notations", id);
        notation.set_visible(visible_);
        notations_.push_back(notation);
        e_.skip_current_element();
    }
}

//---------------------------------------------------------
//   MusicXmlParserDirection
//---------------------------------------------------------

/**
 MusicXmlParserDirection constructor.
 */

MusicXmlParserDirection::MusicXmlParserDirection(XmlStreamReader &e, Score *score, MusicXmlParserPass1 &pass1, MusicXmlParserPass2 &pass2,
                                                 MusicXmlLogger *logger)
    : e_(e), score_(score), pass1_(pass1), pass2_(pass2), logger_(logger), has_default_y_(false), default_y_(0.0), has_relative_y_(false),
      relative_y_(0.0), tpo_metro_(0), tpo_sound_(0), offset_(0, 1) {
    // nothing
}

bool HarmonyDesc::fret_diagram_visible() const { return fret_diagram_ ? fret_diagram_->visible() : false; }

const ChordDescription *HarmonyDesc::descr() const {
    return harmony_ && !harmony_->chords().empty() ? harmony_->chords().front()->descr() : nullptr;
}
} // namespace engrave::io::musicxml
