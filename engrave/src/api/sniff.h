#pragma once

#include <loia/optional.h>
#include <loia/str_view.h>

#include <engrave/output.h>

namespace engrave {

bool looks_like_xml(loia::StrView data);

// The format the content identifies itself as, in this order: a zip whose
// META-INF/container.xml lists an .mscx (MSCZ) or a MusicXML rootfile (MXL),
// or that holds Content/score.gpif (GP7); a MIDI header; an XML document whose
// root is <museScore> (MSCX) or <score-partwise>/<score-timewise> (MusicXML);
// the Guitar Pro and Power Tab magics.
loia::Optional<Format> sniff_format(loia::StrView data);

loia::Optional<Format> format_from_extension(loia::StrView name);

} // namespace engrave
