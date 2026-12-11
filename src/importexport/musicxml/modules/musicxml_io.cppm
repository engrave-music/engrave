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

export namespace mu::iex::musicxml {
bool save_mxl(engraving::Score *, muse::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_mxl(engraving::Score *score, const loia::String &name, const MusicXmlConfiguration &configuration);
bool save_xml(engraving::Score *, muse::io::IODevice *, const MusicXmlConfiguration &configuration);
bool save_xml(engraving::Score *, const loia::String &, const MusicXmlConfiguration &configuration);

engraving::Err import_music_xmlfrom_buffer(engraving::Score *score, const loia::String &, loia::Span<const loia::u8> data,
                                           const MusicXmlConfiguration &configuration);
// Each pass starts at the root regardless of the input cursor position.
engraving::Err import_music_xml_document(engraving::Score *score, const loia::String &, const muse::XmlStreamReader &parsed,
                                         const MusicXmlConfiguration &configuration);
engraving::Err import_compressed_music_xml(engraving::MasterScore *score, const loia::String &name, bool force_mode,
                                           const MusicXmlConfiguration &configuration);
engraving::Err import_music_xml(engraving::MasterScore *score, const loia::String &name, bool force_mode,
                                const MusicXmlConfiguration &configuration);
} // namespace mu::iex::musicxml
