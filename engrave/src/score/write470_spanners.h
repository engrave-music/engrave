// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>
#include <pugixml.hpp>

namespace mu::engraving {
struct Score;
struct Chord;
struct Note;
} // namespace mu::engraving

namespace engrave::write470 {

struct ConnectorIssue {
    pugi::xml_node node;
    loia::String detail;
};

struct LegacyNote {
    const mu::engraving::Note *note;
    pugi::xml_node xml;
    int pitch, string, line;
};

loia::Vec<LegacyNote> legacy_notes(pugi::xml_node chord, const mu::engraving::Chord &dom, void (*poll)());
bool sort_legacy_percussion_notes(loia::Vec<LegacyNote> &notes, const mu::engraving::Chord &dom, void (*poll)());
bool is_legacy_connector(loia::StrView type, loia::StrView receiver);
loia::Vec<ConnectorIssue> reconstruct_connectors(pugi::xml_node root, loia::Span<mu::engraving::Score *const> scores, void (*poll)());

} // namespace engrave::write470
