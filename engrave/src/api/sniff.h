#pragma once

#include <base/optional.h>
#include <base/str_view.h>

#include <engrave/output.h>

namespace engrave {

bool looks_like_xml(base::StrView data);

// The format the content identifies itself as, in this order: a zip whose
// META-INF/container.xml lists an .mscx (MSCZ) or a MusicXML rootfile (MXL),
// or that holds Content/score.gpif (GP7); a MIDI header; an XML document whose
// root is <museScore> (MSCX) or <score-partwise>/<score-timewise> (MusicXML);
// the Guitar Pro and Power Tab magics.
base::Optional<Format> sniff_format(base::StrView data);

base::Optional<Format> format_from_extension(base::StrView name);

} // namespace engrave
