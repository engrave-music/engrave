#ifndef MU_IMPORTEXPORT_GP67DOMBUILDER_H
#define MU_IMPORTEXPORT_GP67DOMBUILDER_H

#include <memory>

#include <loia/box.h>
#include <loia/hash_map.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <pugixml.hpp>

#include "global/types/text_ops.h"
#include "gpdommodel.h"
#include "gptrack.h"

namespace mu::iex::guitarpro {

inline loia::StrView xml_node_name(pugi::xml_node node) {
    if (!node) {
        return {};
    }
    switch (node.type()) {
        case pugi::node_element:
        case pugi::node_pi:
        case pugi::node_declaration:
        case pugi::node_doctype:
        case pugi::node_document: return node.name();
        case pugi::node_pcdata:
        case pugi::node_cdata:
        case pugi::node_comment: return node.value();
        case pugi::node_null:
        default: return {};
    }
}

inline loia::String xml_text(pugi::xml_node node) {
    if (!node || node.type() != pugi::node_element) {
        return {};
    }
    loia::String result;
    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        const pugi::xml_node_type type = child.type();
        if (type == pugi::node_pcdata || type == pugi::node_cdata) {
            result += muse::text_ops::from_utf8(child.value());
        }
    }
    return result;
}

inline loia::String xml_attr(pugi::xml_node node, const char *name) {
    if (!node || node.type() != pugi::node_element) {
        return {};
    }
    const pugi::xml_attribute attr = node.attribute(name);
    return attr ? muse::text_ops::from_utf8(attr.value()) : loia::String();
}

struct GP67DomBuilder {

    enum class Version { GP6, GP7 };
    explicit GP67DomBuilder(Version version);

    void build_gp_dom_model(pugi::xml_node dom_elem);
    loia::Box<GPDomModel> get_gp_dom_model();

protected:

    void build_gp_score(pugi::xml_node score_node);
    void build_gp_master_tracks(pugi::xml_node master_track);
    void build_gp_audio_tracks(pugi::xml_node audio_track);
    void build_gp_tracks(pugi::xml_node tracks_node, pugi::xml_node version_node);
    void build_gp_master_bars(pugi::xml_node master_bars);
    void build_gp_bars(pugi::xml_node bars);
    void build_gp_voices(pugi::xml_node voices_node);
    void build_gp_beats(pugi::xml_node beats);
    void build_gp_notes(pugi::xml_node notes_node);
    void build_gp_rhythms(pugi::xml_node rhythms);

    void break_lyrics_on_beats_if_need();
    bool is_lyrics_on_beats() const;

    loia::Pair<int, loia::Box<GPTrack>> create_gp_track(pugi::xml_node track_node, pugi::xml_node version_node);

    loia::Box<GPMasterTracks> create_gp_master_track(pugi::xml_node metadata);
    loia::Box<GPMasterBar> create_gp_master_bar(pugi::xml_node master_bar_node);
    loia::Pair<int, loia::Box<GPBar>> create_gp_bar(pugi::xml_node bar_node);
    loia::Pair<int, loia::Box<GPVoice>> create_gp_voice(pugi::xml_node voice_node);
    loia::Pair<int, std::shared_ptr<GPBeat>> create_gp_beat(pugi::xml_node beat_node);
    loia::Pair<int, std::shared_ptr<GPNote>> create_gp_note(pugi::xml_node note_node);
    loia::Pair<int, std::shared_ptr<GPRhythm>> create_gp_rhythm(pugi::xml_node rhythm_node);

    void read_note_x_properties(pugi::xml_node properties_node, GPNote *n);
    void read_note_properties(pugi::xml_node properties_node, GPNote *n);
    void read_beat_x_properties(pugi::xml_node properties_node, GPBeat *b);
    loia::Box<GPNote::Bend> create_bend(pugi::xml_node property_node);
    GPBeat::Whammy read_whammy(pugi::xml_node elem) const;
    void read_harmonic(pugi::xml_node property_node, GPNote *note) const;

    loia::Vec<GPMasterTracks::Automation> read_tempo_map(pugi::xml_node current_node);
    GPTrack::RSE read_track_rse(pugi::xml_node track_child_node) const;
    GPMasterBar::KeySig read_key_sig(pugi::xml_node key_node) const;
    bool read_use_flats(pugi::xml_node key_node) const;
    GPMasterBar::TimeSig read_time_sig(pugi::xml_node time_node) const;
    void read_track_properties(pugi::xml_node properties_node, GPTrack *track, bool ignore_tuning_flats) const;
    void read_beat_properties(pugi::xml_node properties_node, GPBeat *beat) const;
    void read_diagram(pugi::xml_node items, GPTrack *track) const;
    void read_lyrics(pugi::xml_node items, GPTrack *track) const;
    loia::Vec<GPMasterBar::Fermata> read_fermatas(pugi::xml_node fermatas_node) const;
    loia::Vec<GPMasterBar::Direction> read_repeats_jumps(pugi::xml_node repeats_jumps_node) const;
    loia::Pair<loia::String, loia::String> read_master_bar_section(pugi::xml_node section_node) const;
    GPMasterBar::Repeat read_repeat(pugi::xml_node repeat_node) const;
    loia::Vec<int> read_ending(pugi::xml_node end_node) const;

    loia::HashMap<int, std::shared_ptr<GPNote>> notes;
    loia::HashMap<int, std::shared_ptr<GPRhythm>> rhythms_value;
    loia::HashMap<int, std::shared_ptr<GPBeat>> beats_value;
    loia::HashMap<int, loia::Box<GPVoice>> voices;
    loia::HashMap<int, loia::Box<GPBar>> bars_value;

    Version version_;

    loia::Pair<int, loia::Box<GPTrack>> create_gp6_track(pugi::xml_node track_node, pugi::xml_node version_node);
    void set_up_instrument(pugi::xml_node track_child_node, GPTrack *track);
    GPTrack::SoundAutomation read_rse_pick_up(pugi::xml_node rse_node) const;

    loia::Pair<int, loia::Box<GPTrack>> create_gp7_track(pugi::xml_node track_node, pugi::xml_node version_node);

    int read_midi_channel(pugi::xml_node track_child_node) const;
    int read_midi_programm(pugi::xml_node track_child_node) const;
    GPTrack::Sound read_sounds(pugi::xml_node track_child_node) const;
    GPTrack::SoundAutomation read_track_automation(pugi::xml_node automation_node) const;

    loia::Box<GPDomModel> gp_dom;
};
} // namespace mu::iex::guitarpro
#endif // MU_IMPORTEXPORT_GP67DOMBUILDER_H
