#include "midi_import_adapter.h"

#include <limits>
#include <string>

#include <loia/traits.h>

#include "importexport/midi/internal/midiimport/importmidi.h"

namespace music {
namespace {
constexpr loia::usize max_import_bytes = 8 * 1024 * 1024;

// Meta events whose payload length is read without a bounds/format check by the
// importer.  Keep these in sync with MidiFile::readTrack/readEvent users.
constexpr loia::u8 smf_meta_end_of_track = 0x2f;
constexpr loia::u8 smf_meta_tempo = 0x51;
constexpr loia::u8 smf_meta_time_signature = 0x58;
constexpr loia::u8 smf_meta_key_signature = 0x59;

loia::u8 to_byte(char c) { return static_cast<loia::u8>(static_cast<unsigned char>(c)); }

loia::u16 read_be16(loia::StrView data, loia::usize pos) {
    return static_cast<loia::u16>((static_cast<loia::u16>(to_byte(data[pos])) << 8) | to_byte(data[pos + 1]));
}

loia::u32 read_be32(loia::StrView data, loia::usize pos) {
    return (static_cast<loia::u32>(to_byte(data[pos])) << 24) | (static_cast<loia::u32>(to_byte(data[pos + 1])) << 16) |
           (static_cast<loia::u32>(to_byte(data[pos + 2])) << 8) | static_cast<loia::u32>(to_byte(data[pos + 3]));
}

bool read_byte(loia::StrView data, loia::usize end, loia::usize &pos, loia::u8 &byte) {
    if (pos >= end) {
        return false;
    }
    byte = to_byte(data[pos]);
    ++pos;
    return true;
}

// SMF variable-length quantities are limited to four bytes (28 payload bits).
// MidiFile::getvl accepts up to sixteen, so reject longer encodings here before
// they can overflow its signed int accumulator.
bool read_vlq(loia::StrView data, loia::usize end, loia::usize &pos, loia::u32 &value) {
    loia::u32 result = 0;
    for (int i = 0; i < 4; ++i) {
        loia::u8 byte = 0;
        if (!read_byte(data, end, pos, byte)) {
            return false;
        }
        result = (result << 7) | (byte & 0x7f);
        if ((byte & 0x80) == 0) {
            value = result;
            return true;
        }
    }
    return false;
}

int channel_data_bytes(loia::u8 status) {
    // Only channel messages (0x80..0xef) reach this function.
    const loia::u8 kind = status & 0xf0;
    return (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
}

bool read_channel_data(loia::StrView data, loia::usize end, loia::usize &pos, int count) {
    for (int i = 0; i < count; ++i) {
        loia::u8 byte = 0;
        if (!read_byte(data, end, pos, byte) || (byte & 0x80)) {
            return false;
        }
    }
    return true;
}

bool valid_meta_length(loia::u8 meta_type, loia::u32 length) {
    switch (meta_type) {
        case ::music::smf_meta_end_of_track: return length == 0;
        case ::music::smf_meta_tempo: return length == 3;
        case ::music::smf_meta_time_signature: return length == 4;
        case ::music::smf_meta_key_signature: return length == 2;
        case 0x20: // MIDI channel prefix
        case 0x21: // MIDI port
            return length == 1;
        default: return true;
    }
}

// Division is either ticks per quarter note (nonzero) or SMPTE (fps 24/25/29/30
// with a nonzero ticks-per-frame).  The importer divides by the resulting value.
bool valid_division(loia::u16 division) {
    if ((division & 0x8000u) == 0) {
        return division != 0;
    }

    const int fps = 256 - static_cast<int>(division >> 8);
    const int ticks_per_frame = static_cast<int>(division & 0xffu);
    const bool known_fps = fps == 24 || fps == 25 || fps == 29 || fps == 30;
    return known_fps && ticks_per_frame != 0;
}

// Validates one MTrk chunk body in [begin, end).  The original parser reads
// events without an end boundary and stops only at End Of Track, so every byte
// read here is confined to the declared chunk and EOT is mandatory.  Bytes after
// EOT are left alone: MidiFile::readTrack also skips them.
bool validate_track(loia::StrView data, loia::usize begin, loia::usize end) {
    loia::usize pos = begin;
    int running_status = -1;
    loia::i64 ticks = 0;
    bool saw_end_of_track = false;

    while (pos < end) {
        loia::u32 delta = 0;
        if (!read_vlq(data, end, pos, delta)) {
            return false;
        }
        if (ticks > std::numeric_limits<int>::max() - static_cast<loia::i64>(delta)) {
            return false;
        }
        ticks += static_cast<loia::i64>(delta);

        loia::u8 status = 0;
        if (!read_byte(data, end, pos, status)) {
            return false;
        }

        if (status < 0x80) {
            // Running status.  MidiFile keeps sstatus across meta and sysex
            // events (it only clears `status`), so mirror that per track.
            if (running_status < 0) {
                return false;
            }
            if (!read_channel_data(data, end, pos, channel_data_bytes(static_cast<loia::u8>(running_status)) - 1)) {
                return false;
            }
            continue;
        }

        if (status <= 0xef) {
            running_status = status;
            if (!read_channel_data(data, end, pos, channel_data_bytes(status))) {
                return false;
            }
            continue;
        }

        if (status == 0xff) {
            loia::u8 meta_type = 0;
            loia::u32 length = 0;
            if (!read_byte(data, end, pos, meta_type) || !read_vlq(data, end, pos, length) || !valid_meta_length(meta_type, length) ||
                length > end - pos) {
                return false;
            }
            // The importer divides by tempo and computes 2^denominator using
            // a signed int. Reject values that would make those operations invalid.
            if (meta_type == ::music::smf_meta_tempo && (to_byte(data[pos]) | to_byte(data[pos + 1]) | to_byte(data[pos + 2])) == 0) {
                return false;
            }
            if (meta_type == ::music::smf_meta_time_signature && (to_byte(data[pos]) == 0 || to_byte(data[pos + 1]) > 30)) {
                return false;
            }
            pos += length;
            if (meta_type == ::music::smf_meta_end_of_track) {
                saw_end_of_track = true;
                break;
            }
            continue;
        }

        if (status == 0xf0 || status == 0xf7) {
            // System exclusive / escape.  MidiFile requires a nonempty payload;
            // it tolerates a missing trailing 0xf7, so do not require one.
            loia::u32 length = 0;
            if (!read_vlq(data, end, pos, length) || length == 0 || length > end - pos) {
                return false;
            }
            pos += length;
            continue;
        }

        // System common/realtime status bytes are not valid SMF events.  The
        // original parser skips them as unknown messages; reject them as
        // malformed framing instead.
        return false;
    }

    return saw_end_of_track;
}

// Structural SMF framing validation only.  No smf events are mapped or retained
// here and no allocation is made from an untrusted length.
bool valid_smf(loia::StrView data) {
    if (data.size() < 14 || data.substr(0, 4) != "MThd") {
        return false;
    }
    if (read_be32(data, 4) != 6) {
        return false;
    }

    const loia::u16 format = read_be16(data, 8);
    const loia::u16 track_count = read_be16(data, 10);
    const loia::u16 division = read_be16(data, 12);

    if (format != 0 && format != 1) {
        return false;
    }
    if (track_count == 0 || (format == 0 && track_count != 1)) {
        return false;
    }
    if (!valid_division(division)) {
        return false;
    }

    loia::usize pos = 14;
    for (loia::u16 i = 0; i < track_count; ++i) {
        if (data.size() - pos < 8 || data.substr(pos, 4) != "MTrk") {
            return false;
        }
        const loia::u32 chunk_length = read_be32(data, pos + 4);
        const loia::usize begin = pos + 8;
        if (chunk_length > data.size() - begin) {
            return false;
        }
        const loia::usize end = begin + static_cast<loia::usize>(chunk_length);
        if (!validate_track(data, begin, end)) {
            return false;
        }
        pos = end;
    }

    // Trailing bytes after the declared track chunks are ignored by the
    // original reader, so they are not treated as part of the framing.
    return true;
}
} // namespace

mu::engraving::Err import_midi_score(mu::engraving::MasterScore *score, loia::StrView bytes) {
    if (!score || bytes.empty() || bytes.size() > ::music::max_import_bytes) {
        return mu::engraving::Err::FILE_BAD_FORMAT;
    }
    if (!valid_smf(bytes)) {
        return mu::engraving::Err::FILE_BAD_FORMAT;
    }

    return mu::iex::midi::import_midi_from_buffer(score, std::string(bytes.data(), bytes.size()));
}
} // namespace music
