/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

module engrave.iex.midi;

import loia;

namespace engrave::io::midi { namespace {
struct Gm1ProgramData {
    GM1Program program;
    loia::StrView midi_name;
};

static constexpr loia::Array g_m1_program_data = {
    Gm1ProgramData{GM1Program::ACOUSTIC_GRAND_PIANO, "Grand Piano"},
    Gm1ProgramData{GM1Program::BRIGHT_ACOUSTIC_PIANO, "Bright Piano"},
    Gm1ProgramData{GM1Program::ELECTRIC_GRAND_PIANO, "E.Grand"},
    Gm1ProgramData{GM1Program::HONKY_TONK_PIANO, "Honky-tonk"},
    Gm1ProgramData{GM1Program::ELECTRIC_PIANO1, "E.Piano"},
    Gm1ProgramData{GM1Program::ELECTRIC_PIANO2, "E.Piano 2"},
    Gm1ProgramData{GM1Program::HARPSICHORD, "Harpsichord"},
    Gm1ProgramData{GM1Program::CLAVI, "Clav."},
    Gm1ProgramData{GM1Program::CELESTA, "Celesta"},
    Gm1ProgramData{GM1Program::GLOCKENSPIEL, "Glockenspiel"},
    Gm1ProgramData{GM1Program::MUSIC_BOX, "Music Box"},
    Gm1ProgramData{GM1Program::VIBRAPHONE, "Vibraphone"},
    Gm1ProgramData{GM1Program::MARIMBA, "Marimba"},
    Gm1ProgramData{GM1Program::XYLOPHONE, "Xylophone"},
    Gm1ProgramData{GM1Program::TUBULAR_BELLS, "Tubular Bells"},
    Gm1ProgramData{GM1Program::DULCIMER, "Dulcimer"},
    Gm1ProgramData{GM1Program::DRAWBAR_ORGAN, "Drawbar Organ"},
    Gm1ProgramData{GM1Program::PERCUSSIVE_ORGAN, "Perc. Organ"},
    Gm1ProgramData{GM1Program::ROCK_ORGAN, "Rock Organ"},
    Gm1ProgramData{GM1Program::CHURCH_ORGAN, "Church Organ"},
    Gm1ProgramData{GM1Program::REED_ORGAN, "Reed Organ"},
    Gm1ProgramData{GM1Program::ACCORDION, "Akkordion"},
    Gm1ProgramData{GM1Program::HARMONICA, "Harmonica"},
    Gm1ProgramData{GM1Program::TANGO_ACCORDION, "Bandoneon"},
    Gm1ProgramData{GM1Program::ACOUSTIC_GUITAR_NYLON, "Nylon Gtr."},
    Gm1ProgramData{GM1Program::ACOUSTIC_GUITAR_STEEL, "Steel Gtr."},
    Gm1ProgramData{GM1Program::ELECTRIC_GUITAR_JAZZ, "Jazz Guitar"},
    Gm1ProgramData{GM1Program::ELECTRIC_GUITAR_CLEAN, "Clean Guitar"},
    Gm1ProgramData{GM1Program::ELECTRIC_GUITAR_MUTED, "Muted Guitar"},
    Gm1ProgramData{GM1Program::OVERDRIVEN_GUITAR, "Overdrive Gtr"},
    Gm1ProgramData{GM1Program::DISTORTION_GUITAR, "DistortionGtr"},
    Gm1ProgramData{GM1Program::GUITAR_HARMONICS, "Gtr.Harmonics"},
    Gm1ProgramData{GM1Program::ACOUSTIC_BASS, "Acoustic Bass"},
    Gm1ProgramData{GM1Program::ELECTRIC_BASS_FINGER, "Fingered Bass"},
    Gm1ProgramData{GM1Program::ELECTRIC_BASS_PICK, "Picked Bass"},
    Gm1ProgramData{GM1Program::FRETLESS_BASS, "Fretless Bass"},
    Gm1ProgramData{GM1Program::SLAP_BASS1, "Slap Bass 1"},
    Gm1ProgramData{GM1Program::SLAP_BASS2, "Slap Bass 2"},
    Gm1ProgramData{GM1Program::SYNTH_BASS1, "Synth Bass 1"},
    Gm1ProgramData{GM1Program::SYNTH_BASS2, "Synth Bass 2"},
    Gm1ProgramData{GM1Program::VIOLIN, "Violin"},
    Gm1ProgramData{GM1Program::VIOLA, "Viola"},
    Gm1ProgramData{GM1Program::CELLO, "Cello"},
    Gm1ProgramData{GM1Program::CONTRABASS, "Contrabass"},
    Gm1ProgramData{GM1Program::TREMOLO_STRINGS, "Tremolo Str."},
    Gm1ProgramData{GM1Program::PIZZICATO_STRINGS, "PizzicatoStr."},
    Gm1ProgramData{GM1Program::ORCHESTRAL_HARP, "Harp"},
    Gm1ProgramData{GM1Program::TIMPANI, "Timpani"},
    Gm1ProgramData{GM1Program::STRING_ENSEMBLE1, "Strings 1"},
    Gm1ProgramData{GM1Program::STRING_ENSEMBLE2, "Strings 2"},
    Gm1ProgramData{GM1Program::SYNTH_STRINGS1, "Syn.Strings 1"},
    Gm1ProgramData{GM1Program::SYNTH_STRINGS2, "Syn.Strings 2"},
    Gm1ProgramData{GM1Program::CHOIR_AAHS, "Choir Aahs"},
    Gm1ProgramData{GM1Program::VOICE_OOHS, "Voice Oohs"},
    Gm1ProgramData{GM1Program::SYNTH_VOICE, "Synth Voice"},
    Gm1ProgramData{GM1Program::ORCHESTRA_HIT, "Orchestra Hit"},
    Gm1ProgramData{GM1Program::TRUMPET, "Trumpet"},
    Gm1ProgramData{GM1Program::TROMBONE, "Trombone"},
    Gm1ProgramData{GM1Program::TUBA, "Tuba"},
    Gm1ProgramData{GM1Program::MUTED_TRUMPET, "Muted Trumpet"},
    Gm1ProgramData{GM1Program::FRENCH_HORN, "French Horn"},
    Gm1ProgramData{GM1Program::BRASS_SECTION, "Brass Section"},
    Gm1ProgramData{GM1Program::SYNTH_BRASS1, "Synth Brass 1"},
    Gm1ProgramData{GM1Program::SYNTH_BRASS2, "Synth Brass 2"},
    Gm1ProgramData{GM1Program::SOPRANO_SAX, "Soprano Sax"},
    Gm1ProgramData{GM1Program::ALTO_SAX, "Alto Sax"},
    Gm1ProgramData{GM1Program::TENOR_SAX, "Tenor Sax"},
    Gm1ProgramData{GM1Program::BARITONE_SAX, "Baritone Sax"},
    Gm1ProgramData{GM1Program::OBOE, "Oboe"},
    Gm1ProgramData{GM1Program::ENGLISH_HORN, "English Horn"},
    Gm1ProgramData{GM1Program::BASSOON, "Bassoon"},
    Gm1ProgramData{GM1Program::CLARINET, "Clarinet"},
    Gm1ProgramData{GM1Program::PICCOLO, "Piccolo"},
    Gm1ProgramData{GM1Program::FLUTE, "Flute"},
    Gm1ProgramData{GM1Program::RECORDER, "Recorder"},
    Gm1ProgramData{GM1Program::PAN_FLUTE, "Pan Flute"},
    Gm1ProgramData{GM1Program::BLOWN_BOTTLE, "Blown Bottle"},
    Gm1ProgramData{GM1Program::SHAKUHACHI, "Shakuhachi"},
    Gm1ProgramData{GM1Program::WHISTLE, "Whistle"},
    Gm1ProgramData{GM1Program::OCARINA, "Ocarina"},
    Gm1ProgramData{GM1Program::LEAD1_SQUARE, "Square Wave"},
    Gm1ProgramData{GM1Program::LEAD2_SAWTOOTH, "Saw Wave"},
    Gm1ProgramData{GM1Program::LEAD3_CALLIOPE, "Calliope"},
    Gm1ProgramData{GM1Program::LEAD4_CHIFF, "Chiffer Lead"},
    Gm1ProgramData{GM1Program::LEAD5_CHARANG, "Charang"},
    Gm1ProgramData{GM1Program::LEAD6_VOICE, "Solo Vox"},
    Gm1ProgramData{GM1Program::LEAD7_FIFTHS, "Fifth Saw"},
    Gm1ProgramData{GM1Program::LEAD8_BASS_AND_LEAD, "Bass Lead"},
    Gm1ProgramData{GM1Program::PAD1_NEW_AGE, "New Age Pad"},
    Gm1ProgramData{GM1Program::PAD2_WARM, "Warm Pad"},
    Gm1ProgramData{GM1Program::PAD3_POLYSYNTH, "Polysynth Pad"},
    Gm1ProgramData{GM1Program::PAD4_CHOIR, "Choir Pad"},
    Gm1ProgramData{GM1Program::PAD5_BOWED, "Bowed Pad"},
    Gm1ProgramData{GM1Program::PAD6_METALLIC, "Metallic Pad"},
    Gm1ProgramData{GM1Program::PAD7_HALO, "Halo Pad"},
    Gm1ProgramData{GM1Program::PAD8_SWEEP, "Sweep Pad"},
    Gm1ProgramData{GM1Program::F_X1_RAIN, "Rain"},
    Gm1ProgramData{GM1Program::F_X2_SOUNDTRACK, "Soundtrack"},
    Gm1ProgramData{GM1Program::F_X3_CRYSTAL, "Crystal"},
    Gm1ProgramData{GM1Program::F_X4_ATMOSPHERE, "Athmosphere"},
    Gm1ProgramData{GM1Program::F_X5_BRIGHTNESS, "Brightness"},
    Gm1ProgramData{GM1Program::F_X6_GOBLINS, "Goblins"},
    Gm1ProgramData{GM1Program::F_X7_ECHOES, "Echoes"},
    Gm1ProgramData{GM1Program::F_X8_SCI_FI, "Sci-Fi"},
    Gm1ProgramData{GM1Program::SITAR, "Sitar"},
    Gm1ProgramData{GM1Program::BANJO, "Banjo"},
    Gm1ProgramData{GM1Program::SHAMISEN, "Shamisen"},
    Gm1ProgramData{GM1Program::KOTO, "Koto"},
    Gm1ProgramData{GM1Program::KALIMBA, "Kalimba"},
    Gm1ProgramData{GM1Program::BAG_PIPE, "Bagpipe"},
    Gm1ProgramData{GM1Program::FIDDLE, "Fiddle"},
    Gm1ProgramData{GM1Program::SHANAI, "Shanai"},
    Gm1ProgramData{GM1Program::TINKLE_BELL, "Tinkle Bell"},
    Gm1ProgramData{GM1Program::AGOGO, "Agogo"},
    Gm1ProgramData{GM1Program::STEEL_DRUMS, "Steel Drums"},
    Gm1ProgramData{GM1Program::WOODBLOCK, "Woodblock"},
    Gm1ProgramData{GM1Program::TAIKO_DRUM, "Taiko Drum"},
    Gm1ProgramData{GM1Program::MELODIC_TOM, "Melodic Drum"},
    Gm1ProgramData{GM1Program::SYNTH_DRUM, "Synth Drum"},
    Gm1ProgramData{GM1Program::REVERSE_CYMBAL, "Rev. Cymbal"},
    Gm1ProgramData{GM1Program::GUITAR_FRET_NOISE, "GtrFret Noise"},
    Gm1ProgramData{GM1Program::BREATH_NOISE, "Breath Noise"},
    Gm1ProgramData{GM1Program::SEASHORE, "Seashore"},
    Gm1ProgramData{GM1Program::BIRD_TWEET, "Bird Tweed"},
    Gm1ProgramData{GM1Program::TELEPHONE_RING, "Telephone"},
    Gm1ProgramData{GM1Program::HELICOPTER, "Helicopter"},
    Gm1ProgramData{GM1Program::APPLAUSE, "Applaus"},
    Gm1ProgramData{GM1Program::GUNSHOT, "Gunshot"},
};
static_assert(::engrave::io::midi::g_m1_program_data.size() == 128);
}} // namespace engrave::io::midi

loia::StrView engrave::io::midi::get_midi_name(const GM1Program program) {
    const auto &data = ::engrave::io::midi::g_m1_program_data[static_cast<loia::usize>(program)];

    return data.midi_name;
}
