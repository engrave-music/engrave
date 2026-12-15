// SPDX-License-Identifier: GPL-3.0-only
// MuseScore-Studio-CLA-applies
// Copyright (C) 2021-2024 MuseScore Limited and others
export module engrave.iex.musicxml:io;

import loia;
import muse.global;
import muse.draw;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.rw;
import :config;

export namespace engrave::io::musicxml {
bool save_mxl(engrave::score::Score *, engrave::base::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_mxl(engrave::score::Score *score, const loia::String &name, const MusicXmlConfiguration &configuration);
bool save_xml(engrave::score::Score *, engrave::base::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_xml(engrave::score::Score *, const loia::String &, const MusicXmlConfiguration &configuration);

// Each pass starts at the root regardless of the input cursor position.
engrave::score::Err import_music_xml_document(engrave::score::Score *score, const loia::String &,
                                              const engrave::base::XmlStreamReader &parsed, const MusicXmlConfiguration &configuration);
} // namespace engrave::io::musicxml
