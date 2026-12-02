#include <cstdio>
#include <cstdlib>

#include <loia/str_view.h>

#include "engrave/src/api/state.h"
#include <engrave/audio.h>
#include <engrave/error.h>
#include <engrave/output.h>

namespace engrave {

void check(bool condition, loia::StrView message) noexcept {
    if (condition) [[likely]]
        return;
    std::fprintf(stderr, "engrave: contract violation: %.*s\n", static_cast<int>(message.size()), message.data());
    std::fflush(stderr);
    std::abort();
}

loia::StrView to_string(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::INVALID_ARGUMENT: return "InvalidArgument";
        case ErrorCode::INVALID_INPUT: return "InvalidInput";
        case ErrorCode::UNSUPPORTED_FORMAT: return "UnsupportedFormat";
        case ErrorCode::NOT_FOUND: return "NotFound";
        case ErrorCode::STALE_HANDLE: return "StaleHandle";
        case ErrorCode::RESOURCE_LIMIT: return "ResourceLimit";
        case ErrorCode::UNSUPPORTED: return "Unsupported";
        case ErrorCode::IO: return "Io";
        case ErrorCode::REVISION_CONFLICT: return "RevisionConflict";
        case ErrorCode::EDIT_REJECTED: return "EditRejected";
        case ErrorCode::POISONED: return "Poisoned";
        case ErrorCode::CANCELLED: return "Cancelled";
    }
    return "Unknown";
}

loia::StrView to_string(Format format) noexcept {
    switch (format) {
        case Format::MSCZ: return "MSCZ";
        case Format::MSCX: return "MSCX";
        case Format::MUSIC_XML: return "MusicXML";
        case Format::MXL: return "MXL";
        case Format::MIDI: return "MIDI";
        case Format::GUITAR_PRO: return "Guitar Pro";
        case Format::MNX: return "MNX";
    }
    return "Unknown";
}

loia::StrView to_string(RenderFormat format) noexcept {
    switch (format) {
        case RenderFormat::PDF: return "PDF";
        case RenderFormat::PNG: return "PNG";
        case RenderFormat::SVG: return "SVG";
    }
    return "Unknown";
}

loia::StrView to_string(AudioFormat format) noexcept {
    switch (format) {
        case AudioFormat::WAV: return "WAV";
        case AudioFormat::FLAC: return "FLAC";
        case AudioFormat::OPUS: return "Opus";
        case AudioFormat::MP3: return "MP3";
    }
    return "Unknown";
}

} // namespace engrave
