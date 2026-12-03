#include <vector>

#include "global/hashmap.h"
#include "global/log.h"
#include "gp67dombuilder.h"

using namespace muse;

namespace mu::iex::guitarpro {
std::pair<int, std::unique_ptr<GPTrack>> GP67DomBuilder::create_gp7_track(pugi::xml_node track_node, pugi::xml_node version_node) {
    static const muse::HashSet<std::string_view> s_unused = {"Color",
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

    int track_idx = xml_attr(track_node, "id").to_int();
    auto track = std::make_unique<GPTrack>(track_idx);
    pugi::xml_node track_child_node = track_node.first_child();
    String version = xml_text(version_node);

    while (track_child_node) {
        std::string_view node_name = xml_node_name(track_child_node);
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
            pugi::xml_node sound_node = track_child_node.first_child();
            while (sound_node) {
                GPTrack::Sound sound = read_sounds(sound_node);
                track->add_sound(sound);

                sound_node = sound_node.next_sibling();
            }
            track->set_programm(programm);
        } else if (node_name == "Staves") {
            pugi::xml_node staff_node = track_child_node.first_child();
            int staff_count = 0;
            while (staff_node) {
                pugi::xml_node property_node = staff_node.first_child();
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
            pugi::xml_node inner_node = track_child_node.child("LineCount");
            if (inner_node) {
                track->set_line_count(xml_text(inner_node).to_int());
            }
        } else if (node_name == "Transpose") {
            pugi::xml_node octave_node = track_child_node.child("Octave");
            int octave = xml_text(octave_node).to_int();
            pugi::xml_node chromatic_node = track_child_node.child("Chromatic");
            int chromatic = xml_text(chromatic_node).to_int();
            int transpose = 12 * octave + chromatic;
            track->set_transpose(transpose);
        } else if (node_name == "Lyrics") {
            read_lyrics(track_child_node, track.get());
        } else if (node_name == "Automations") {
            pugi::xml_node automation_node = track_child_node.first_child();
            while (automation_node) {
                GPTrack::SoundAutomation automation = read_track_automation(automation_node);
                if (!automation.type.is_empty()) {
                    track->add_sound_automation(automation);
                }
                automation_node = automation_node.next_sibling();
            }
        } else if (s_unused.find(node_name) != s_unused.end()) {
            // Ignored nodes
        }

        track_child_node = track_child_node.next_sibling();
    }

    return std::make_pair(track_idx, std::move(track));
}

int GP67DomBuilder::read_midi_channel(pugi::xml_node track_child_node) const {
    int channel = xml_text(track_child_node.child("PrimaryChannel")).to_int();

    return channel;
}

int GP67DomBuilder::read_midi_programm(pugi::xml_node track_child_node) const {
    int programm = xml_text(track_child_node.first_child().child("MIDI").child("Program")).to_int();

    return programm;
}

GPTrack::Sound GP67DomBuilder::read_sounds(pugi::xml_node sound_node) const {
    GPTrack::Sound result;

    result.programm = xml_text(sound_node.child("MIDI").child("Program")).to_int();
    result.name = xml_text(sound_node.child("Name"));
    result.label = xml_text(sound_node.child("Label"));
    result.path = xml_text(sound_node.child("Path"));
    result.role = xml_text(sound_node.child("Role"));

    return result;
}

GPTrack::SoundAutomation GP67DomBuilder::read_track_automation(pugi::xml_node automation_node) const {
    GPTrack::SoundAutomation result;

    String type = xml_text(automation_node.child("Type"));
    if (type != u"Sound") {
        return result;
    }

    result.type = type;
    result.linear = xml_text(automation_node.child("Linear")) == u"true";
    result.bar = xml_text(automation_node.child("Bar")).to_int();
    result.value = xml_text(automation_node.child("Value"));
    result.position = xml_text(automation_node.child("Position")).to_float();

    return result;
}
} // namespace mu::iex::guitarpro
