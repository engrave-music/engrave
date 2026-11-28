#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <engrave/output.h>

namespace engrave {

bool looks_like_xml(std::string_view data);

// The format the content identifies itself as, in this order: a zip whose
// META-INF/container.xml lists an .mscx (MSCZ) or a MusicXML rootfile (MXL),
// or that holds Content/score.gpif (GP7); a MIDI header; an XML document whose
// root is <museScore> (MSCX) or <score-partwise>/<score-timewise> (MusicXML);
// the Guitar Pro and Power Tab magics.
std::optional<Format> sniff_format(const std::string &data);

std::optional<Format> format_from_extension(std::string_view name);

} // namespace engrave
