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

#include <loia/algo.h>
#include <loia/diag.h>
#include <loia/expected.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/try.h>
#include <loia/types.h>
#include <pugixml.hpp>

#include "engraving/dom/arpeggio.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/box.h"
#include "engraving/dom/bracketitem.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/fingering.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/glissando.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/measurerepeat.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ottava.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rehearsalmark.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/stringdata.h"
#include "engraving/dom/stringtunings.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textline.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolobar.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/volta.h"
#include "engraving/types/symid.h"
#include "gtp/gp67dombuilder.h"
#include "gtp/gpconverter.h"
#include "importgtp.h"
#include "log.h"

using namespace mu;
using namespace muse;
using namespace muse::io;
using namespace mu::engraving;

namespace mu::iex::guitarpro {
namespace {
constexpr int gpx_max_depth = 4;
constexpr int gpx_max_file_bytes = 64 * 1024 * 1024;
constexpr int gpx_max_decompressed_bytes = 128 * 1024 * 1024;
} // namespace

const loia::HashMap<loia::String, loia::String> GuitarPro6::instrument_mapping = [] {
    using Map = loia::HashMap<loia::String, loia::String>;
    const Map::value_type entries[] = {
        {"2Mrcs", "maracas"},
        {"a-bass4", "acoustic-bass"},
        {"a-bass5", "acoustic-bass"},
        {"a-bass6", "acoustic-bass"},
        {"alt-c", "alto"},
        {"alt-s", "alto"},
        {"a-piano-gs", "piano"},
        {"a-piano-ss", "piano"},
        {"bass-c", "bass"},
        {"bass-flt-c", "bass-flute"},
        {"bassn", "bassoon"},
        {"bass-s", "bass"},
        {"basstuba-eb", "bass-eb-tuba"},
        {"bnj4", "banjo"},
        {"bnj5", "banjo"},
        {"bnj6", "banjo"},
        {"bongo", "bongos"},
        {"brthns", "baritone-horn"},
        {"brtn-c", "baritone"},
        {"brtn-s", "baritone"},
        {"cbs", "cabasa"},
        {"cello", "violoncello"},
        {"china", "chinese-tom-toms"},
        {"clrnt-a", "a-clarinet"},
        {"clrnt-bb-bass", "bass-clarinet"},
        {"clrnt-bb", "bb-clarinet"},
        {"clrnt-c", "c-clarinet"},
        {"clrnt-d", "d-clarinet"},
        {"clrnt-eb", "eb-clarinet"},
        {"clrnt", "clarinet"},
        {"clst-gs", "celesta"},
        {"clst-ss", "celesta"},
        {"clvs", "claves"},
        {"cngKit", "congas"},
        {"conga", "congas"},
        {"cowbell", "cowbell"},
        {"crash", "crash-cymbal"},
        {"cstnt", "castanets"},
        {"ctbassn", "contrabassoon"},
        {"ctbass", "contrabass"},
        {"cuicaKit", "cuica"},
        {"cuica", "cuica"},
        {"drmkt", "drumset"},
        {"e-bass4", "bass-guitar"},
        {"e-bass5", "bass-guitar"},
        {"e-bass6", "bass-guitar"},
        {"e-gtr12", "electric-guitar-treble-clef"},
        {"e-gtr6", "electric-guitar-treble-clef"},
        {"e-gtr7", "electric-guitar-treble-clef"},
        {"e-gtr8", "electric-guitar-treble-clef"},
        {"em-organ-gs", "organ"},
        {"em-organ-ss", "organ"},
        {"en-horn", "english-horn"},
        {"e-piano-gs", "electric-piano"},
        {"e-piano-ss", "electric-piano"},
        {"flt-c", "flute"},
        {"flt-g", "alto-flute"},
        {"flt-whstl", "tin-whistle"},
        {"fr-horn", "horn"},
        {"grcss", "bass-drum"}, //grancassa is an alternative name for bass drum
        {"guiro", "guiro"},
        {"harp-gs", "harp"},
        {"harp-ss", "harp"},
        {"hclap", "hand-clap"},
        {"hihat", "hi-hat"},
        {"hrpch-gs", "harpsichord"},
        {"hrpch-ss", "harpsichord"},
        {"jngl-bell", "sleigh-bells"},
        {"klmb", "kalimba"},
        {"mrcs", "maracas"},
        {"n-gtr6", "guitar-nylon-treble-clef"},
        {"n-gtr7", "guitar-nylon-treble-clef"},
        {"n-gtr8", "guitar-nylon-treble-clef"},
        {"oboe", "oboe"},
        {"ocrn", "ocarina"},
        {"pccl", "piccolo"},
        {"pedalhihat", "hi-hat"},
        {"pnflt", "pan-flute"},
        {"ptt", "cymbal"}, //piatti is cymbal in italian
        {"rec", "recorder"},
        {"ride", "ride-cymbal"},
        {"rvs-cymb", "cymbal"},
        {"sax-alt-eb", "alto-saxophone"},
        {"sax-bar-eb", "baritone-saxophone"},
        {"sax-bass-eb", "bass-saxophone"},
        {"sax-ms-f", "mezzo-soprano-saxophone"},
        {"sax-sop-bb", "soprano-saxophone"},
        {"sax-ten-bb", "tenor-saxophone"},
        {"sax-ten-c", "melody-saxophone"},
        {"s-bass4", "electric-bass"},
        {"s-bass5", "5-string-electric-bass"},
        {"s-gtr12", "guitar-steel-treble-clef"},
        {"s-gtr6", "guitar-steel-treble-clef"},
        {"s-gtr7", "guitar-steel-treble-clef"},
        {"s-gtr8", "guitar-steel-treble-clef"},
        {"shkr", "percussion"},
        {"shmsn", "shamisen"},
        {"shn", "sheng"},
        {"snare", "snare-drum"},
        {"snr", "snare-drum"},
        {"snt-brass-gs", "brass-synthesizer"},
        {"snt-brass-ss", "brass-synthesizer"},
        //{"snt-key-gs",    ""},
        //{"snt-key-ss",    ""},
        //{"snt-seq-gs",    ""},
        //{"snt-seq-ss",    ""},
        {"snt-lead-gs", "poly-synth"},
        {"snt-lead-ss", "poly-synth"},
        {"snt-pad", "pad-synth"},
        {"snt-pad-gs", "pad-synth"},
        {"snt-pad-ss", "pad-synth"},
        {"splash", "splash-cymbal"},
        {"sprn-c", "soprano"},
        {"sprn-s", "soprano"},
        {"tmbrn", "tambourine"}, // to be mapped
        {"Tambourine-Perc", "tambourine"},
        {"Tambourine", "tambourine"},
        {"tmblKit", "timbales"},
        {"tmbl", "timbales"},
        {"tmpn", "timpani"},
        {"tnklbll", "tubular-bells"}, //The short form does not match but this is very likely due to the description
        {"tnr-c", "tenor"},
        {"tnr-s", "tenor"},
        {"Triangle-Percu", "triangle"},
        {"trmbn-bb-bass", "bass-trombone"},
        {"trmbn-bb", "tenor-trombone"},
        {"trmbn-bb-treble", "trombone-treble"},
        {"trmbn-eb", "alto-trombone"},
        {"trmpt-a", "a-trumpet"},
        {"trmpt-bb", "bb-trumpet"},
        {"trmpt-c-bass", "c-bass-trumpet"},
        {"trmpt-c", "c-trumpet"},
        {"trmpt-d", "d-trumpet"},
        {"trmpt-eb-bass", "eb-bass-trumpet"},
        {"trmpt-eb", "eb-trumpet"},
        {"trmpt-e", "e-trumpet"},
        {"trmpt-f", "f-trumpet"},
        {"trmpt-flgh", "flugelhorn"},
        {"trngl", "triangle"},
        {"ukll4", "ukulele"},
        {"vbrphn", "vibraphone"},
        {"vbrslp", "vibraslap"}, // to be mapped
        {"vla", "viola"},
        {"vln", "violin"},
        {"wdblckKit", "wood-blocks"},
        {"wdblck", "wood-blocks"},
        {"whstlKit", "slide-whistle"},
        {"whstl", "tin-whistle"},
        {"xlphn", "xylophone"}};
    return Map::from_span(entries);
}();

loia::Optional<loia::Box<GP67DomBuilder>> GuitarPro6::create_gp_dom_builder() const {
    return loia::make_box<GP67DomBuilder>(GP67DomBuilder::Version::GP6);
}

//---------------------------------------------------------
//   tryReadBit
//---------------------------------------------------------

loia::Optional<int> GuitarPro6::try_read_bit(loia::Vec<loia::u8> *buffer) {
    if (gpx_eof_) {
        return loia::nullopt;
    }
    // calculate the byte index by dividing the position in bits by the bits per byte
    loia::usize byte_index = static_cast<loia::usize>(position) / bits_in_byte;
    if (byte_index >= buffer->size()) {
        gpx_eof_ = true;
        return loia::nullopt;
    }

    // calculate our offset so we know how much to bit shift
    int byte_offset = ((bits_in_byte - 1) - (position % bits_in_byte));

    // calculate the bit which we want to read
    const loia::u8 byte = (*buffer)[byte_index];
    int bit = ((byte >> byte_offset) & 0x01);

    // increment our current position so we know this bit has been read
    position++;
    return bit; // return the bit we calculated
}

//---------------------------------------------------------
//   tryReadBits
//---------------------------------------------------------

loia::Optional<int> GuitarPro6::try_read_bits(loia::Vec<loia::u8> *buffer, int bits_to_read) {
    if (bits_to_read < 0 || bits_to_read > 32) {
        set_read_error("Invalid bit count in Guitar Pro data");
        return loia::nullopt;
    }
    loia::u32 bits = 0;
    for (int i = (bits_to_read - 1); i >= 0; i--) {
        const auto bit = try_read_bit(buffer);
        if (!bit) {
            return loia::nullopt;
        }
        bits |= (static_cast<loia::u32>(*bit) << i);
    }
    return static_cast<int>(bits);
}

//---------------------------------------------------------
//   tryReadBitsReversed
//---------------------------------------------------------

loia::Optional<int> GuitarPro6::try_read_bits_reversed(loia::Vec<loia::u8> *buffer, int bits_to_read) {
    if (bits_to_read < 0 || bits_to_read > 32) {
        set_read_error("Invalid bit count in Guitar Pro data");
        return loia::nullopt;
    }
    loia::u32 bits = 0;
    for (int i = 0; i < bits_to_read; i++) {
        const auto bit = try_read_bit(buffer);
        if (!bit) {
            return loia::nullopt;
        }
        bits |= static_cast<loia::u32>(*bit) << i;
    }
    return static_cast<int>(bits);
}

//---------------------------------------------------------
//   getBytes
//---------------------------------------------------------

loia::Expected<loia::Vec<loia::u8>, loia::String> GuitarPro6::get_bytes(loia::Vec<loia::u8> *buffer, int offset, int length) {
    if (offset < 0 || length < 0) {
        return loia::Unexpected(loia::String("Invalid Guitar Pro file range"));
    }
    const loia::usize start = static_cast<loia::usize>(offset);
    if (length == 0) {
        return loia::Vec<loia::u8>{};
    }
    if (start >= buffer->size()) {
        return loia::Unexpected(loia::String("Guitar Pro file block is outside the archive"));
    }

    loia::Vec<loia::u8> new_bytes;
    // compute new bytes from our buffer and return byte array
    for (int i = 0; i < length && start + static_cast<loia::usize>(i) < buffer->size(); i++) {
        new_bytes.push_back((*buffer)[start + static_cast<loia::usize>(i)]);
    }
    return new_bytes;
}

//---------------------------------------------------------
//   readInteger
//---------------------------------------------------------

loia::Expected<int, loia::String> GuitarPro6::read_integer(loia::Vec<loia::u8> *buffer, int offset) {
    if (offset < 0 || static_cast<loia::usize>(offset) > buffer->size() || buffer->size() - static_cast<loia::usize>(offset) < 4) {
        return loia::Unexpected(loia::String("Unexpected end of compressed Guitar Pro data"));
    }
    // assign four bytes and take them from the buffer
    loia::u8 bytes[4];
    bytes[0] = (*buffer)[static_cast<loia::usize>(offset) + 0];
    bytes[1] = (*buffer)[static_cast<loia::usize>(offset) + 1];
    bytes[2] = (*buffer)[static_cast<loia::usize>(offset) + 2];
    bytes[3] = (*buffer)[static_cast<loia::usize>(offset) + 3];
    // increment positioning so we keep track of where we are
    position += sizeof(int) * bits_in_byte;
    // bit shift in order to compute our integer value and return
    const loia::u32 value = (static_cast<loia::u32>(bytes[3]) << 24) | (static_cast<loia::u32>(bytes[2]) << 16) |
                            (static_cast<loia::u32>(bytes[1]) << 8) | static_cast<loia::u32>(bytes[0]);
    return static_cast<int>(value);
}

//---------------------------------------------------------
//   readString
//---------------------------------------------------------

loia::Expected<loia::Vec<loia::u8>, loia::String> GuitarPro6::read_string(loia::Vec<loia::u8> *buffer, int offset, int length) {
    if (offset < 0 || length < 0 || static_cast<loia::usize>(offset) > buffer->size()) {
        return loia::Unexpected(loia::String("Unexpected end of compressed Guitar Pro data"));
    }

    loia::Vec<loia::u8> filename;
    const loia::usize start = static_cast<loia::usize>(offset);
    const loia::usize available = buffer->size() - start;
    const loia::usize limit = loia::min(static_cast<loia::usize>(length), available);
    // compute the string by iterating through the buffer
    for (loia::usize i = 0; i < limit; i++) {
        const loia::u8 char_value = (*buffer)[start + i];
        if (char_value == 0) {
            break;
        }
        filename.push_back(char_value);
    }
    return filename;
}

void GuitarPro6::read_gpif(loia::Vec<loia::u8> *data) {
    if (!data || data->empty()) {
        set_read_error("Guitar Pro file has no score.gpif data");
        return;
    }

    pugi::xml_document dom_doc;
    const pugi::xml_parse_result parse_result = dom_doc.load_buffer(data->data(), data->size());
    if (!parse_result) {
        LOGE() << muse::text_ops::from_utf8(parse_result.description());
        set_read_error("Malformed Guitar Pro score.gpif");
        return;
    }
    const pugi::xml_node dom_elem = dom_doc.document_element();
    if (!dom_elem) {
        set_read_error("Malformed Guitar Pro score.gpif");
        return;
    }

    auto builder = create_gp_dom_builder();
    if (!builder) {
        set_read_error("Unsupported Guitar Pro score.gpif");
        return;
    }

    loia::DiagScope<loia::String> gpif_diag;
    (*builder)->build_gp_dom_model(dom_elem);
    if (const auto *err = gpif_diag.get_if()) {
        set_read_error(*err);
        gpif_diag.propagate();
        return;
    }

    GPConverter score_builder(score, (*builder)->get_gp_dom_model());
    score_builder.convert_gp();
    if (const auto *err = gpif_diag.get_if()) {
        set_read_error(*err);
        gpif_diag.propagate();
        return;
    }
    gpif_read_ = true;
}

//---------------------------------------------------------
//   parseFile
//---------------------------------------------------------

loia::Expected<void, loia::String> GuitarPro6::parse_file(loia::StrView filename, loia::Vec<loia::u8> *data) {
    // test to check if we are dealing with the score
    if (filename == "score.gpif") {
        read_gpif(data);
        if (read_error_) {
            return loia::Unexpected(*read_error_);
        }
    }
    return {};
}

//---------------------------------------------------------
//   readGPX
//---------------------------------------------------------

loia::Expected<void, loia::String> GuitarPro6::read_gpx(loia::Vec<loia::u8> *buffer) { return read_gpx(buffer, 0); }

loia::Expected<void, loia::String> GuitarPro6::read_gpx(loia::Vec<loia::u8> *buffer, int depth) {
    if (!buffer || buffer->size() < sizeof(int)) {
        return loia::Unexpected(loia::String("Unexpected end of Guitar Pro data"));
    }
    if (depth >= ::mu::iex::guitarpro::gpx_max_depth) {
        return loia::Unexpected(loia::String("Guitar Pro data is nested too deeply"));
    }

    // Each decompressed buffer is a complete GPX stream of its own.
    position = 0;
    gpx_eof_ = false;
    // start by reading the file header. It will tell us if the byte array is compressed.
    LOIA_TRY_LET(const int file_header, read_integer(buffer, 0));

    if (file_header == gpx_header_compressed) {
        // this is  a compressed file.
        if (buffer->size() < 2 * sizeof(int)) {
            return loia::Unexpected(loia::String("Unexpected end of compressed Guitar Pro data"));
        }
        LOIA_TRY_LET(const int length, read_integer(buffer, position / bits_in_byte));
        if (length <= 0 || length > ::mu::iex::guitarpro::gpx_max_decompressed_bytes) {
            return loia::Unexpected(loia::String("Invalid compressed Guitar Pro data length"));
        }

        loia::Vec<loia::u8> bcfs_buffer;
        bcfs_buffer.reserve(loia::min<loia::usize>(static_cast<loia::usize>(length), 1024 * 1024));
        // The token stream of GPX fixtures can stop a few bytes short of the length it declares
        // (the tail of the last sector is padding the writer never compressed), so hitting EOF
        // mid-token ends the stream and keeps what was decoded.
        while (bcfs_buffer.size() < static_cast<loia::usize>(length)) {
            // read the bit indicating compression information
            const auto flag = try_read_bits(buffer, 1);
            if (!flag) {
                if (read_error_) return loia::Unexpected(*read_error_);
                break;
            }

            if (*flag) {
                const auto bits = try_read_bits(buffer, 4);
                if (!bits) {
                    if (read_error_) return loia::Unexpected(*read_error_);
                    break;
                }
                const auto offs = try_read_bits_reversed(buffer, *bits);
                if (!offs) {
                    if (read_error_) return loia::Unexpected(*read_error_);
                    break;
                }
                const auto size = try_read_bits_reversed(buffer, *bits);
                if (!size) {
                    if (read_error_) return loia::Unexpected(*read_error_);
                    break;
                }

                if (*offs < 0 || *offs > static_cast<int>(bcfs_buffer.size()) || (*size > 0 && *offs == 0)) {
                    return loia::Unexpected(loia::String("Invalid back-reference in compressed Guitar Pro data"));
                }
                if (bcfs_buffer.size() + static_cast<loia::usize>(*size) > ::mu::iex::guitarpro::gpx_max_decompressed_bytes) {
                    return loia::Unexpected(loia::String("Decompressed Guitar Pro data is too large"));
                }
                // A back-reference may overlap what it writes (size > offs): the
                // encoder's runs repeat the pattern, so the decoder does too. Taking
                // only min(size, offs) bytes leaves the stream one short of the
                // length it declares, which the length guard then rejects.
                const loia::usize pos = bcfs_buffer.size() - static_cast<loia::usize>(*offs);
                for (int i = 0; i < *size; i++) {
                    bcfs_buffer.push_back(bcfs_buffer[pos + static_cast<loia::usize>(i) % static_cast<loia::usize>(*offs)]);
                }
            } else {
                const auto size = try_read_bits_reversed(buffer, 2);
                if (!size) {
                    if (read_error_) return loia::Unexpected(*read_error_);
                    break;
                }
                if (*size < 0 || bcfs_buffer.size() + static_cast<loia::usize>(*size) > ::mu::iex::guitarpro::gpx_max_decompressed_bytes) {
                    return loia::Unexpected(loia::String("Decompressed Guitar Pro data is too large"));
                }
                for (int i = 0; i < *size; i++) {
                    const auto byte = try_read_bits(buffer, 8);
                    if (!byte) {
                        if (read_error_) return loia::Unexpected(*read_error_);
                        break;
                    }
                    bcfs_buffer.push_back(static_cast<loia::u8>(*byte));
                }
                if (gpx_eof_) {
                    break;
                }
            }
        }
        // recurse on the decompressed file stored as a byte array
        return read_gpx(&bcfs_buffer, depth + 1);
    } else if (file_header == gpx_header_uncompressed) {
        // this is an uncompressed file - strip the header off
        buffer->erase(buffer->begin(), buffer->begin() + sizeof(int));
        const loia::usize sector_size = 0x1000;
        int offset = 0;
        while ((offset = (offset + static_cast<int>(sector_size))) + 3 < static_cast<int>(buffer->size())) {
            LOIA_TRY_LET(const int new_int, read_integer(buffer, offset));
            if (new_int == 2) {
                const int index_file_name = (offset + 4);
                const int index_file_size = (offset + 0x8C);
                const int index_of_block = (offset + 0x94);

                // create a byte array and put information about files found in it
                loia::Vec<loia::u8> file_bytes;
                int block_count = 0;
                while (true) {
                    LOIA_TRY_LET(const int block, read_integer(buffer, index_of_block + (4 * block_count)));
                    ++block_count;
                    if (block == 0) {
                        break;
                    }
                    if (block < 0 || static_cast<loia::usize>(block) > buffer->size() / sector_size) {
                        return loia::Unexpected(loia::String("Invalid Guitar Pro file block"));
                    }
                    LOIA_TRY_LET(auto chunk, get_bytes(buffer, block * static_cast<int>(sector_size), static_cast<int>(sector_size)));
                    file_bytes.append_range(chunk);
                    if (file_bytes.size() > static_cast<loia::usize>(::mu::iex::guitarpro::gpx_max_file_bytes)) {
                        return loia::Unexpected(loia::String("Guitar Pro file is too large"));
                    }
                }
                // get file information and read the file
                LOIA_TRY_LET(const int file_size, read_integer(buffer, index_file_size));
                if (file_size < 0 || file_size > ::mu::iex::guitarpro::gpx_max_file_bytes) {
                    return loia::Unexpected(loia::String("Invalid Guitar Pro file size"));
                }
                if (file_bytes.size() >= static_cast<loia::usize>(file_size)) {
                    LOIA_TRY_LET(loia::Vec<loia::u8> filename_bytes, read_string(buffer, index_file_name, 127));
                    const loia::StrView filename(reinterpret_cast<const char *>(filename_bytes.data()), filename_bytes.size());
                    LOIA_TRY_LET(loia::Vec<loia::u8> data, get_bytes(&file_bytes, 0, file_size));
                    LOIA_TRY_VOID(parse_file(filename, &data));
                }
            }
        }
    }
    return {};
}

//---------------------------------------------------------
//   read
//---------------------------------------------------------

bool GuitarPro6::read(IODevice *io) {
    f = io;
    previous_tempo = -1;
    position = 0;
    gpx_eof_ = false;
    gpif_read_ = false;
    read_error_.reset();
    // decompress and read files contained within GPX file
    loia::Vec<loia::u8> ba = io->read_all();
    if (ba.empty()) {
        return false;
    }

    if (auto res = read_gpx(&ba); !res) {
        set_read_error(res.error());
        return false;
    }

    return gpif_read_ && !read_error_;
}
} // namespace mu::iex::guitarpro
