// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <base/span.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/vec.h>
#include <pugixml.hpp>

namespace mu::engraving {
struct Score;
struct Chord;
struct Note;
} // namespace mu::engraving

namespace engrave::write470 {

struct ConnectorIssue {
    pugi::xml_node node;
    base::String detail;
};

struct LegacyNote {
    const mu::engraving::Note *note;
    pugi::xml_node xml;
    int pitch, string, line;
};

base::Vec<LegacyNote> legacy_notes(pugi::xml_node chord, const mu::engraving::Chord &dom, void (*poll)());
bool sort_legacy_percussion_notes(base::Vec<LegacyNote> &notes, const mu::engraving::Chord &dom, void (*poll)());
bool is_legacy_connector(base::StrView type, base::StrView receiver);
base::Vec<ConnectorIssue> reconstruct_connectors(pugi::xml_node root, base::Span<mu::engraving::Score *const> scores, void (*poll)());

} // namespace engrave::write470
