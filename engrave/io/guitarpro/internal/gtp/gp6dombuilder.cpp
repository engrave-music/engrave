module;

module engrave.iex.guitarpro;

import :gp67_xml;

import loia;
import loia.xml;
import muse.global;

using namespace engrave::base;

namespace engrave::io::guitarpro {
loia::Pair<int, loia::Box<GPTrack>> GP67DomBuilder::Impl::create_gp6_track(loia::XmlNode track_node,
                                                                           [[maybe_unused]] loia::XmlNode version_node) {
    static const auto s_unused_nodes = [] {
        using Set = loia::HashSet<loia::StrView>;
        const Set::value_type entries[] = {
            "Color", // we don't use icon color for the tracks
            "SystemsDefaultLayout",
            "SystemsLayout",          // we have our own layout algorithms
            "SystemsDefautLayout",    // GP has a typo here :)
            "PalmMute",               // currently our synthesizer is unable to simulate this feature
            "AutoAccentuation",       // currently our synthesizer is unable to simulate this feature
            "PlayingStyle",           // currently we ignore playing style
            "UseOneChannelPerString", // we have our own channel management system in synth
            "PartSounding",           // don't know what this is
            "PlaybackState"           // ignored
        };
        return Set::from_span(entries);
    }();

    int track_idx = engrave::base::text_ops::to_int(xml_attr(track_node, "id"));
    auto track = loia::make_box<GPTrack>(track_idx);
    loia::XmlNode track_child_node = track_node.first_child();

    while (track_child_node) {
        loia::StrView node_name = xml_node_name(track_child_node);
        if (node_name == "Name") {
            track->set_name(xml_text(track_child_node));
        } else if (node_name == "RSE") {
            GPTrack::RSE rse = read_track_rse(track_child_node);
            track->set_rse(rse);

            loia::XmlNode bank_changes_node = track_child_node.child("BankChanges");
            if (bank_changes_node) {
                loia::XmlNode bank_change = bank_changes_node.first_child();
                while (bank_change) {
                    GPTrack::SoundAutomation automation = read_rse_pick_up(bank_change);
                    track->add_sound_automation(automation);
                    bank_change = bank_change.next_sibling();
                }
            }
        } else if (node_name == "GeneralMidi") {
            if (track_child_node.first_child()) {
                auto programm = engrave::base::text_ops::to_int(xml_text(track_child_node.child("Program")));
                track->set_programm(programm);
                int midi_channel = engrave::base::text_ops::to_int(xml_text(track_child_node.child("PrimaryChannel")));
                track->set_midi_channel(midi_channel);
            }
        } else if (node_name == "ShortName") {
            track->set_short_name(xml_text(track_child_node));
        } else if (node_name == "Properties") {
            read_track_properties(track_child_node, track.get(), false);
        } else if (node_name == "Instrument") {
            set_up_instrument(track_child_node, track.get());
        } else if (node_name == "Lyrics") {
            read_lyrics(track_child_node, track.get());
        } else if (s_unused_nodes.find(node_name) != s_unused_nodes.end()) {
            // these nodes are not used (see comment to the sUnusedNodes variable)
        }

        track_child_node = track_child_node.next_sibling();
    }

    return loia::Pair{track_idx, loia::move(track)};
}

void GP67DomBuilder::Impl::set_up_instrument(loia::XmlNode track_child_node, GPTrack *track) {
    loia::String ref = xml_attr(track_child_node, "ref");
    track->set_instrument(ref);
    if (ref.ends_with("-gs") || ref.starts_with('2')) { // grand staff
        track->set_staff_count(2);
    }

    if (ref.contains("gtr") || ref.contains("bass")) {
        //! NOTE Guitar notation is transposed to octave by default (see music grammar)
        track->set_transpose(-12);

        track->set_is_guitar(true);
    }
}

GPTrack::SoundAutomation GP67DomBuilder::Impl::read_rse_pick_up(loia::XmlNode bank_changes_node) const {
    GPTrack::SoundAutomation result;

    result.bar = engrave::base::text_ops::to_int(xml_attr(bank_changes_node, "barIndex"));
    result.value = xml_attr(bank_changes_node, "bankId");
    result.position = engrave::base::text_ops::to_float(xml_attr(bank_changes_node, "tickOffset"));

    return result;
}
} // namespace engrave::io::guitarpro
