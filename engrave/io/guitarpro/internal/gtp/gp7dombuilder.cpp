module;

module engrave.io.guitarpro;

import :gp67_xml;

import loia;
import loia.xml;
import engrave.base;

using namespace engrave::base;

namespace engrave::io::guitarpro {
loia::Pair<int, loia::Box<GPTrack>> GP67DomBuilder::Impl::create_gp7_track(loia::XmlNode track_node, loia::XmlNode version_node) {
    static const auto s_unused = [] {
        using Set = loia::HashSet<loia::StrView>;
        const Set::value_type entries[] = {"Color",
                                           "SystemsDefautLayout",
                                           "SystemsLayout",
                                           "AutoBrush",
                                           "PalmMute",
                                           "AutoAccentuation",
                                           "PlayingStyle",
                                           "UseOneChannelPerString",
                                           "IconId",
                                           "InstrumentSet",
                                           "ForcedSound",
                                           "PlaybackState",
                                           "AudioEngineState",
                                           "Automations"};
        return Set::from_span(entries);
    }();

    int track_idx = engrave::base::text_ops::to_int(xml_attr(track_node, "id"));
    auto track = loia::make_box<GPTrack>(track_idx);
    loia::XmlNode track_child_node = track_node.first_child();
    loia::String version = xml_text(version_node);

    while (track_child_node) {
        loia::StrView node_name = xml_node_name(track_child_node);
        if (node_name == "Name") {
            track->set_name(xml_text(track_child_node));
        } else if (node_name == "RSE") {
            GPTrack::RSE rse = read_track_rse(track_child_node);
            track->set_rse(rse);
        } else if (node_name == "MidiConnection") {
            int midi_channel = read_midi_channel(track_child_node);
            track->set_midi_channel(midi_channel);
        } else if (node_name == "ShortName") {
            track->set_short_name(xml_text(track_child_node));
        } else if (node_name == "Sounds") {
            int programm = read_midi_programm(track_child_node);
            loia::XmlNode sound_node = track_child_node.first_child();
            while (sound_node) {
                GPTrack::Sound sound = read_sounds(sound_node);
                track->add_sound(sound);

                sound_node = sound_node.next_sibling();
            }
            track->set_programm(programm);
        } else if (node_name == "Staves") {
            loia::XmlNode staff_node = track_child_node.first_child();
            int staff_count = 0;
            while (staff_node) {
                loia::XmlNode property_node = staff_node.first_child();
                // there is a bug in gp v 7.0.0
                // All parts marked to use flat for tuning string,
                // but in real world gp uses tuning presets
                // so we have to ignore <Flats/> and <TuningFlat> props
                read_track_properties(property_node, track.get(), version == "7");
                staff_node = staff_node.next_sibling();
                staff_count++;
            }
            track->set_staff_count(staff_count);
        } else if (node_name == "NotationPatch") {
            loia::XmlNode inner_node = track_child_node.child("LineCount");
            if (inner_node) {
                track->set_line_count(engrave::base::text_ops::to_int(xml_text(inner_node)));
            }
        } else if (node_name == "Transpose") {
            loia::XmlNode octave_node = track_child_node.child("Octave");
            int octave = engrave::base::text_ops::to_int(xml_text(octave_node));
            loia::XmlNode chromatic_node = track_child_node.child("Chromatic");
            int chromatic = engrave::base::text_ops::to_int(xml_text(chromatic_node));
            int transpose = 12 * octave + chromatic;
            track->set_transpose(transpose);
        } else if (node_name == "Lyrics") {
            read_lyrics(track_child_node, track.get());
        } else if (node_name == "Automations") {
            loia::XmlNode automation_node = track_child_node.first_child();
            while (automation_node) {
                GPTrack::SoundAutomation automation = read_track_automation(automation_node);
                if (!automation.type.empty()) {
                    track->add_sound_automation(automation);
                }
                automation_node = automation_node.next_sibling();
            }
        } else if (s_unused.find(node_name) != s_unused.end()) {
            // Ignored nodes
        }

        track_child_node = track_child_node.next_sibling();
    }

    return loia::Pair{track_idx, loia::move(track)};
}

int GP67DomBuilder::Impl::read_midi_channel(loia::XmlNode track_child_node) const {
    int channel = engrave::base::text_ops::to_int(xml_text(track_child_node.child("PrimaryChannel")));

    return channel;
}

int GP67DomBuilder::Impl::read_midi_programm(loia::XmlNode track_child_node) const {
    int programm = engrave::base::text_ops::to_int(xml_text(track_child_node.first_child().child("MIDI").child("Program")));

    return programm;
}

GPTrack::Sound GP67DomBuilder::Impl::read_sounds(loia::XmlNode sound_node) const {
    GPTrack::Sound result;

    result.programm = engrave::base::text_ops::to_int(xml_text(sound_node.child("MIDI").child("Program")));
    result.name = xml_text(sound_node.child("Name"));
    result.label = xml_text(sound_node.child("Label"));
    result.path = xml_text(sound_node.child("Path"));
    result.role = xml_text(sound_node.child("Role"));

    return result;
}

GPTrack::SoundAutomation GP67DomBuilder::Impl::read_track_automation(loia::XmlNode automation_node) const {
    GPTrack::SoundAutomation result;

    loia::String type = xml_text(automation_node.child("Type"));
    if (type != "Sound") {
        return result;
    }

    result.type = type;
    result.linear = xml_text(automation_node.child("Linear")) == "true";
    result.bar = engrave::base::text_ops::to_int(xml_text(automation_node.child("Bar")));
    result.value = xml_text(automation_node.child("Value"));
    result.position = engrave::base::text_ops::to_float(xml_text(automation_node.child("Position")));

    return result;
}
} // namespace engrave::io::guitarpro
