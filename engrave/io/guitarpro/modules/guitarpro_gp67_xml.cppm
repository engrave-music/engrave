// SPDX-License-Identifier: GPL-3.0-only
// Internal XML DOM seam for GP6/GP7 parsing. Not re-exported by the primary interface.
module engrave.iex.guitarpro:gp67_xml;

import loia;
import loia.xml;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import :gtp_model;
import :gp67_builder;

namespace engrave::io::guitarpro {

inline loia::StrView xml_node_name(loia::XmlNode node) {
    if (!node) {
        return {};
    }
    switch (node.type()) {
        case loia::XmlNodeType::Element:
        case loia::XmlNodeType::Pi:
        case loia::XmlNodeType::Declaration:
        case loia::XmlNodeType::Doctype:
        case loia::XmlNodeType::Document: return node.name();
        case loia::XmlNodeType::Pcdata:
        case loia::XmlNodeType::Cdata:
        case loia::XmlNodeType::Comment: return node.value();
        case loia::XmlNodeType::Null:
        default: return {};
    }
}

inline loia::String xml_text(loia::XmlNode node) {
    if (!node || node.type() != loia::XmlNodeType::Element) {
        return {};
    }
    loia::String result;
    for (loia::XmlNode child = node.first_child(); child; child = child.next_sibling()) {
        const loia::XmlNodeType type = child.type();
        if (type == loia::XmlNodeType::Pcdata || type == loia::XmlNodeType::Cdata) {
            result += engrave::base::text_ops::from_utf8(child.value());
        }
    }
    return result;
}

inline loia::String xml_attr(loia::XmlNode node, const char *name) {
    if (!node || node.type() != loia::XmlNodeType::Element) {
        return {};
    }
    const loia::XmlAttribute attr = node.attribute(name);
    return attr ? engrave::base::text_ops::from_utf8(attr.value()) : loia::String();
}

struct GP67DomBuilder::Impl {

    explicit Impl(Version version);

    void build_gp_dom_model(loia::XmlNode dom_elem);
    loia::Box<GPDomModel> get_gp_dom_model();

    void build_gp_score(loia::XmlNode score_node);
    void build_gp_master_tracks(loia::XmlNode master_track);
    void build_gp_audio_tracks(loia::XmlNode audio_track);
    void build_gp_tracks(loia::XmlNode tracks_node, loia::XmlNode version_node);
    void build_gp_master_bars(loia::XmlNode master_bars);
    void build_gp_bars(loia::XmlNode bars);
    void build_gp_voices(loia::XmlNode voices_node);
    void build_gp_beats(loia::XmlNode beats);
    void build_gp_notes(loia::XmlNode notes_node);
    void build_gp_rhythms(loia::XmlNode rhythms);

    void break_lyrics_on_beats_if_need();
    bool is_lyrics_on_beats() const;

    loia::Pair<int, loia::Box<GPTrack>> create_gp_track(loia::XmlNode track_node, loia::XmlNode version_node);

    loia::Box<GPMasterTracks> create_gp_master_track(loia::XmlNode metadata);
    loia::Box<GPMasterBar> create_gp_master_bar(loia::XmlNode master_bar_node);
    loia::Pair<int, loia::Box<GPBar>> create_gp_bar(loia::XmlNode bar_node);
    loia::Pair<int, loia::Box<GPVoice>> create_gp_voice(loia::XmlNode voice_node);
    loia::Pair<int, loia::Arc<GPBeat>> create_gp_beat(loia::XmlNode beat_node);
    loia::Pair<int, loia::Arc<GPNote>> create_gp_note(loia::XmlNode note_node);
    loia::Pair<int, loia::Arc<GPRhythm>> create_gp_rhythm(loia::XmlNode rhythm_node);

    void read_note_x_properties(loia::XmlNode properties_node, GPNote *n);
    void read_note_properties(loia::XmlNode properties_node, GPNote *n);
    void read_beat_x_properties(loia::XmlNode properties_node, GPBeat *b);
    loia::Box<GPNote::Bend> create_bend(loia::XmlNode property_node);
    GPBeat::Whammy read_whammy(loia::XmlNode elem) const;
    void read_harmonic(loia::XmlNode property_node, GPNote *note) const;

    loia::Vec<GPMasterTracks::Automation> read_tempo_map(loia::XmlNode current_node);
    GPTrack::RSE read_track_rse(loia::XmlNode track_child_node) const;
    GPMasterBar::KeySig read_key_sig(loia::XmlNode key_node) const;
    bool read_use_flats(loia::XmlNode key_node) const;
    GPMasterBar::TimeSig read_time_sig(loia::XmlNode time_node) const;
    void read_track_properties(loia::XmlNode properties_node, GPTrack *track, bool ignore_tuning_flats) const;
    void read_beat_properties(loia::XmlNode properties_node, GPBeat *beat) const;
    void read_diagram(loia::XmlNode items, GPTrack *track) const;
    void read_lyrics(loia::XmlNode items, GPTrack *track) const;
    loia::Vec<GPMasterBar::Fermata> read_fermatas(loia::XmlNode fermatas_node) const;
    loia::Vec<GPMasterBar::Direction> read_repeats_jumps(loia::XmlNode repeats_jumps_node) const;
    loia::Pair<loia::String, loia::String> read_master_bar_section(loia::XmlNode section_node) const;
    GPMasterBar::Repeat read_repeat(loia::XmlNode repeat_node) const;
    loia::Vec<int> read_ending(loia::XmlNode end_node) const;

    loia::HashMap<int, loia::Arc<GPNote>> notes;
    loia::HashMap<int, loia::Arc<GPRhythm>> rhythms_value;
    loia::HashMap<int, loia::Arc<GPBeat>> beats_value;
    loia::HashMap<int, loia::Box<GPVoice>> voices;
    loia::HashMap<int, loia::Box<GPBar>> bars_value;

    Version version_;

    loia::Pair<int, loia::Box<GPTrack>> create_gp6_track(loia::XmlNode track_node, loia::XmlNode version_node);
    void set_up_instrument(loia::XmlNode track_child_node, GPTrack *track);
    GPTrack::SoundAutomation read_rse_pick_up(loia::XmlNode rse_node) const;

    loia::Pair<int, loia::Box<GPTrack>> create_gp7_track(loia::XmlNode track_node, loia::XmlNode version_node);

    int read_midi_channel(loia::XmlNode track_child_node) const;
    int read_midi_programm(loia::XmlNode track_child_node) const;
    GPTrack::Sound read_sounds(loia::XmlNode track_child_node) const;
    GPTrack::SoundAutomation read_track_automation(loia::XmlNode automation_node) const;

    loia::Box<GPDomModel> gp_dom;
};
} // namespace engrave::io::guitarpro
