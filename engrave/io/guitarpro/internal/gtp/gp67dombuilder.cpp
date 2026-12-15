module;

#include "engrave/base/macros/global.h"

module engrave.iex.guitarpro;

import :gp67_xml;

import loia;
import loia.xml;
import muse.global;
import engrave;
import engrave.engraving.types;
import engrave.iex.effects;

using namespace engrave::base;

namespace engrave::io::guitarpro {

static void report_gp_error(loia::StrView detail) {
    if (loia::perform<engrave::io::OnImportDiagnostic>(engrave::io::OnImportDiagnostic::Request{engrave::Severity::WARNING, detail}) ==
        engrave::io::ImportRecovery::Abort) {
        loia::emit_diag(loia::String(detail));
    }
}

template <typename T>
static T *try_resolve_gpif_reference(loia::HashMap<int, T> &objects, int id) {
    if (const auto object = objects.get(id)) {
        return &*object;
    }
    report_gp_error("Unresolved Guitar Pro object reference");
    return nullptr;
}

GP67DomBuilder::Impl::Impl(Version version) : version_(version), gp_dom(loia::make_box<GPDomModel>()) {}

GP67DomBuilder::GP67DomBuilder(Version version) : impl_(loia::make_box<Impl>(version)) {}

GP67DomBuilder::~GP67DomBuilder() = default;

GP67DomBuilder::BuildStatus GP67DomBuilder::build_from_gpif(const loia::Vec<loia::u8> &data) {
    loia::XmlDocument dom_doc;
    const auto parse_result = dom_doc.load(loia::Span<const loia::u8>(data.data(), data.size()));
    if (!parse_result) {
        LOGE() << engrave::base::text_ops::from_utf8(parse_result.error().message());
        return BuildStatus::MALFORMED_XML;
    }
    const loia::XmlNode dom_elem = dom_doc.document_element();
    if (!dom_elem) {
        return BuildStatus::NO_ROOT_ELEMENT;
    }
    impl_->build_gp_dom_model(dom_elem);
    return BuildStatus::OK;
}

loia::Box<GPDomModel> GP67DomBuilder::get_gp_dom_model() { return impl_->get_gp_dom_model(); }

void GP67DomBuilder::Impl::build_gp_dom_model(loia::XmlNode dom_elem) {
    loia::XmlNode revision;
    loia::XmlNode score_node, master_track, audio_tracks, each_track, master_bars, bars, voices, beats, notes, rhythms;

    loia::XmlNode gpversion, encoding;

    auto node_map = [&] {
        using Map = loia::HashMap<loia::StrView, loia::XmlNode *>;
        const Map::value_type entries[] = {{"GPRevision", &revision},
                                           {"Score", &score_node},
                                           {"MasterTrack", &master_track},
                                           {"AudioTracks", &audio_tracks},
                                           {"Tracks", &each_track},
                                           {"MasterBars", &master_bars},
                                           {"Bars", &bars},
                                           {"Voices", &voices},
                                           {"Beats", &beats},
                                           {"Notes", &notes},
                                           {"Rhythms", &rhythms},
                                           {"GPVersion", &gpversion},
                                           {"Encoding", &encoding}};
        return Map::from_span(entries);
    }();

    auto assign_map = [&node_map](loia::XmlNode node) {
        auto iter = node_map.find(xml_node_name(node));
        if (iter != node_map.end()) {
            *(iter->second) = node;
        }
    };

    for (loia::XmlNode current = dom_elem.first_child(); current; current = current.next_sibling()) {
        assign_map(current);
    }

    build_gp_rhythms(rhythms);
    build_gp_notes(notes);
    build_gp_beats(beats);
    build_gp_voices(voices);
    build_gp_bars(bars);
    build_gp_master_bars(master_bars);

    build_gp_score(score_node);
    build_gp_master_tracks(master_track);
    build_gp_audio_tracks(audio_tracks);
    build_gp_tracks(each_track, gpversion);
}

loia::Box<GPDomModel> GP67DomBuilder::Impl::get_gp_dom_model() { return loia::move(gp_dom); }

void GP67DomBuilder::Impl::build_gp_score(loia::XmlNode score_node) {
    // Contains list of unused info
    static const auto s_unused_nodes = [] {
        using Set = loia::HashSet<loia::StrView>;
        const Set::value_type entries[] = {"FirstPageFooter",           "FirstPageHeader",    "PageFooter", "PageHeader",
                                           "ScoreSystemsDefaultLayout", "ScoreSystemsLayout", "PageSetup"};
        return Set::from_span(entries);
    }();

    loia::Box<GPScore> score = loia::make_box<GPScore>();
    loia::XmlNode current_node = score_node.first_child();
    while (current_node) {
        loia::StrView node_name = xml_node_name(current_node);
        if (node_name == "Title") {
            score->set_title(xml_text(current_node));
        } else if (node_name == "Subtitle" || node_name == "SubTitle") {
            score->set_sub_title(xml_text(current_node));
        } else if (node_name == "Artist") {
            score->set_artist(xml_text(current_node));
        } else if (node_name == "Album") {
            score->set_album(xml_text(current_node));
        } else if (node_name == "Words") {
            score->set_poet(xml_text(current_node));
        } else if (node_name == "Music") {
            score->set_composer(xml_text(current_node));
        } else if (node_name == "Copyright") {
            // Currently we ignore Copyright info
        } else if (node_name == "Tabber") {
            // Currently we ignore Tabber info
        } else if (node_name == "Instructions" || node_name == "Notices") {
            // Currently we ignore score unrelated texts
        } else if (node_name == "MultiVoice") {
            /// gp saves the value "1>" instead of "1"
            loia::String multi_voice_string = xml_text(current_node);
            if (!multi_voice_string.empty()) {
                score->set_multi_voice(engrave::base::text_ops::to_int(multi_voice_string.view().substr(0, 1)));
            }
        } else if (s_unused_nodes.find(node_name) != s_unused_nodes.end()) {
            // Ignored nodes, which specify unused specifics (e.g. default layout, footers e.t.c.)
        }

        current_node = current_node.next_sibling();
    }
    gp_dom->add_gp_score(loia::move(score));
}

void GP67DomBuilder::Impl::build_gp_master_tracks(loia::XmlNode master_track) {
    loia::Box<GPMasterTracks> master_tracks = loia::make_box<GPMasterTracks>();

    loia::XmlNode current_node = master_track.first_child();
    while (current_node) {
        loia::StrView node_name = xml_node_name(current_node);
        if (node_name == "Automations") {
            master_tracks->set_tempo_map(read_tempo_map(current_node));
        } else if (node_name == "RSE") {
            //! TODO volume and pan(balance) of mixer are set here
        } else if (node_name == "Tracks") {
            loia::String tracks = xml_text(current_node);
            loia::usize tracks_count = engrave::base::text_ops::split(tracks, ' ').size();
            master_tracks->set_tracks_count(tracks_count);
        }

        current_node = current_node.next_sibling();
    }

    gp_dom->add_gp_master_tracks(loia::move(master_tracks));
}

void GP67DomBuilder::Impl::build_gp_audio_tracks(loia::XmlNode audio_track) {
    loia::XmlNode current_node = audio_track.first_child();
    while (current_node) {
        current_node = current_node.next_sibling();
    }
}

void GP67DomBuilder::Impl::build_gp_tracks(loia::XmlNode tracks_node, loia::XmlNode version_node) {
    loia::BTreeMap<int, loia::Box<GPTrack>> tracks;
    loia::XmlNode current_node = tracks_node.first_child();
    while (current_node) {
        tracks.insert(create_gp_track(current_node, version_node));
        current_node = current_node.next_sibling();
    }

    gp_dom->add_gp_tracks(loia::move(tracks));
}

void GP67DomBuilder::Impl::build_gp_master_bars(loia::XmlNode master_bars_node) {
    loia::Vec<loia::Box<GPMasterBar>> master_bars;

    loia::XmlNode inner_node = master_bars_node.first_child();
    int master_bar_idx = 0;
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);

        if (node_name == "MasterBar") {
            master_bars.push_back(create_gp_master_bar(inner_node));
            master_bars.back()->set_id(master_bar_idx);
            master_bar_idx++;
        }

        inner_node = inner_node.next_sibling();
    }

    gp_dom->add_gp_master_bars(loia::move(master_bars));
}

void GP67DomBuilder::Impl::build_gp_bars(loia::XmlNode bars_node) {
    loia::HashMap<int, loia::Box<GPBar>> bars;

    loia::XmlNode inner_node = bars_node.first_child();
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "Bar") {
            bars.insert(create_gp_bar(inner_node));
        }

        inner_node = inner_node.next_sibling();
    }

    bars_value.swap(bars);
}

void GP67DomBuilder::Impl::build_gp_voices(loia::XmlNode voices_node) {
    loia::HashMap<int, loia::Box<GPVoice>> voices;

    loia::XmlNode inner_node = voices_node.first_child();
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "Voice") {
            voices.insert(create_gp_voice(inner_node));
        }

        inner_node = inner_node.next_sibling();
    }

    this->voices.swap(voices);
}

void GP67DomBuilder::Impl::build_gp_beats(loia::XmlNode beats_node) {
    loia::HashMap<int, loia::Arc<GPBeat>> beats;

    loia::XmlNode inner_node = beats_node.first_child();
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "Beat") {
            auto beat_entry = create_gp_beat(inner_node);
            if (beat_entry.second->has_rhythm()) {
                beats.insert(loia::move(beat_entry));
            }
        }

        inner_node = inner_node.next_sibling();
    }

    beats_value.swap(beats);
}

void GP67DomBuilder::Impl::build_gp_notes(loia::XmlNode notes_node) {
    loia::HashMap<int, loia::Arc<GPNote>> notes;

    loia::XmlNode inner_node = notes_node.first_child();

    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "Note") {
            notes.insert(create_gp_note(inner_node));
        }

        inner_node = inner_node.next_sibling();
    }

    this->notes.swap(notes);
}

void GP67DomBuilder::Impl::build_gp_rhythms(loia::XmlNode rhythms_node) {
    loia::HashMap<int, loia::Arc<GPRhythm>> rhythms;

    loia::XmlNode inner_node = rhythms_node.first_child();
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "Rhythm") {
            rhythms.insert(create_gp_rhythm(inner_node));
        }

        inner_node = inner_node.next_sibling();
    }

    rhythms_value.swap(rhythms);
}

loia::Vec<GPMasterTracks::Automation> GP67DomBuilder::Impl::read_tempo_map(loia::XmlNode current_node) {
    loia::Vec<GPMasterTracks::Automation> tempo_map;
    loia::XmlNode current_automation = current_node.first_child();
    while (current_automation) {
        if (xml_node_name(current_automation) == "Automation") {
            loia::XmlNode ln = current_automation.child("Linear");
            loia::XmlNode first_child = current_automation.first_child();
            const bool is_tempo =
                xml_node_name(first_child) == "Type" ? (xml_text(first_child) == "Tempo") : (xml_node_name(first_child) == "Tempo");
            if (is_tempo) {
                GPMasterTracks::Automation tempo;
                tempo.type = GPMasterTracks::Automation::Type::TEMPO;
                loia::String str = xml_text(current_automation.child("Value"));
                loia::Vec<loia::StrView> tempo_value = engrave::base::text_ops::split(str, ' ');
                tempo.value = tempo_value.empty() ? 0.0 : engrave::base::text_ops::to_double(tempo_value[0]);
                tempo.tempo_unit = tempo_value.size() > 1 ? static_cast<int>(engrave::base::text_ops::to_double(tempo_value[1])) : 0;
                tempo.bar = engrave::base::text_ops::to_int(xml_text(current_automation.child("Bar")));
                tempo.position = engrave::base::text_ops::to_float(xml_text(current_automation.child("Position")));
                tempo.linear = (xml_text(ln) == "true");
                loia::XmlNode label_elem = current_automation.child("Text");
                if (label_elem.first_child()) {
                    tempo.text = xml_text(label_elem);
                }

                tempo_map.push_back(tempo);
            }
        }
        current_automation = current_automation.next_sibling();
    }

    return tempo_map;
}

loia::Box<GPMasterTracks> GP67DomBuilder::Impl::create_gp_master_track([[maybe_unused]] loia::XmlNode metadata) {
    return loia::make_box<GPMasterTracks>();
}

loia::Box<GPMasterBar> GP67DomBuilder::Impl::create_gp_master_bar(loia::XmlNode master_bar_node) {
    static const auto s_unused = [] {
        loia::HashSet<loia::StrView> unused;
        unused.insert("XProperties");
        return unused;
    }();

    auto triplet_feel_type = [](loia::String &&str) {
        if (str == "Triplet8th") {
            return GPMasterBar::TripletFeelType::TRIPLET8TH;
        }
        if (str == "Triplet16th") {
            return GPMasterBar::TripletFeelType::TRIPLET16TH;
        }
        if (str == "Dotted8th") {
            return GPMasterBar::TripletFeelType::DOTTED8TH;
        }
        if (str == "Dotted16th") {
            return GPMasterBar::TripletFeelType::DOTTED16TH;
        }
        if (str == "Scottish8th") {
            return GPMasterBar::TripletFeelType::SCOTTISH8TH;
        }
        if (str == "Scottish16th") {
            return GPMasterBar::TripletFeelType::SCOTTISH16TH;
        }
        return GPMasterBar::TripletFeelType::NONE;
    };

    loia::Box<GPMasterBar> master_bar = loia::make_box<GPMasterBar>();

    loia::XmlNode inner_node = master_bar_node.first_child();

    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);

        if (node_name == "Time") {
            master_bar->set_time_sig(read_time_sig(inner_node));
        } else if (node_name == "Repeat") {
            master_bar->set_repeat(read_repeat(inner_node));
        } else if (node_name == "AlternateEndings") {
            master_bar->set_alternative_ending(read_ending(inner_node));
        } else if (node_name == "Key") {
            master_bar->set_key_sig(read_key_sig(inner_node), read_use_flats(inner_node));
        } else if (node_name == "Bars") {
            const loia::String bars_element = xml_text(inner_node);
            const loia::Vec<loia::StrView> bars = engrave::base::text_ops::split(bars_element, ' ');
            for (const loia::StrView bar_idx : bars) {
                int idx = engrave::base::text_ops::to_int(bar_idx);
                if (auto *bar_ref = try_resolve_gpif_reference(bars_value, idx)) {
                    loia::Box<GPBar> bar = loia::move(*bar_ref);
                    bars_value.erase(idx);
                    master_bar->add_gp_bar(loia::move(bar));
                } else {
                    master_bar->add_gp_bar(loia::make_box<GPBar>());
                }
            }
        } else if (node_name == "TripletFeel") {
            master_bar->set_triplet_feel(triplet_feel_type(xml_text(inner_node)));
        } else if (node_name == "Fermatas") {
            master_bar->set_fermatas(read_fermatas(inner_node));
        } else if (node_name == "Section") {
            master_bar->set_section(read_master_bar_section(inner_node));
        } else if (node_name == "Directions") {
            master_bar->set_directions(read_repeats_jumps(inner_node));
        } else if (node_name == "DoubleBar") {
            master_bar->set_barline_type(GPMasterBar::BarlineType::DOUBLE);
        } else if (node_name == "FreeTime") {
            master_bar->set_free_time(true);
        } else if (s_unused.find(node_name) != s_unused.end()) {
            // Ignored
        }

        inner_node = inner_node.next_sibling();
    }

    return master_bar;
}

loia::Pair<int, loia::Box<GPBar>> GP67DomBuilder::Impl::create_gp_bar(loia::XmlNode bar_node) {
    auto clef_type = [](const loia::String &clef) {
        if (clef == "C4") {
            return GPBar::ClefType::C4;
        } else if (clef == "C3") {
            return GPBar::ClefType::C3;
        } else if (clef == "F4") {
            return GPBar::ClefType::F4;
        } else if (clef == "G2") {
            return GPBar::ClefType::G2;
        } else {
            return GPBar::ClefType::NEUTRAL;
        }
    };

    auto ottavia_type = [](const loia::String &ott) {
        if (ott == "8va") {
            return GPBar::OttaviaType::VA8;
        } else if (ott == "15ma") {
            return GPBar::OttaviaType::MA15;
        } else if (ott == "8vb") {
            return GPBar::OttaviaType::VB8;
        } else if (ott == "15mb") {
            return GPBar::OttaviaType::MB15;
        } else {
            return GPBar::OttaviaType::REGULAR;
        }
    };
    auto simile_mark_type = [](const loia::String &str) {
        if (str == "Simple") {
            return GPBar::SimileMark::SIMPLE;
        } else if (str == "FirstOfDouble") {
            return GPBar::SimileMark::FIRST_OF_DOUBLE;
        } else if (str == "SecondOfDouble") {
            return GPBar::SimileMark::SECOND_OF_DOUBLE;
        } else {
            return GPBar::SimileMark::NONE;
        }
    };

    loia::Box<GPBar> bar = loia::make_box<GPBar>();

    loia::XmlNode inner_node = bar_node.first_child();
    int bar_idx = engrave::base::text_ops::to_int(xml_attr(bar_node, "id"));
    bar->set_id(bar_idx);

    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);

        if (node_name == "Clef") {
            bar->set_clef_type(clef_type(xml_text(inner_node)));
        } else if (node_name == "Ottavia") {
            bar->set_ottavia_type(ottavia_type(xml_text(inner_node)));
        } else if (node_name == "SimileMark") {
            bar->set_simile_mark(simile_mark_type(xml_text(inner_node)));
        } else if (node_name == "Voices") {
            loia::String voices_element = xml_text(inner_node);
            loia::Vec<loia::StrView> voices = engrave::base::text_ops::split(voices_element, ' ');
            int current_position = -1;
            for (const loia::StrView voice_idx : voices) {
                current_position++;
                int idx = engrave::base::text_ops::to_int(voice_idx);
                if (idx == -1) {
                    continue;
                }

                if (auto *voice_ref = try_resolve_gpif_reference(this->voices, idx)) {
                    loia::Box<GPVoice> voice = loia::move(*voice_ref);
                    voice->set_position(current_position);
                    this->voices.erase(idx);
                    bar->add_gp_voice(loia::move(voice));
                }
            }
        }

        inner_node = inner_node.next_sibling();
    }

    return loia::Pair{bar_idx, loia::move(bar)};
}

loia::Pair<int, loia::Box<GPVoice>> GP67DomBuilder::Impl::create_gp_voice(loia::XmlNode voice_node) {
    loia::Box<GPVoice> voice = loia::make_box<GPVoice>();

    loia::XmlNode inner_node = voice_node.first_child();
    int voice_idx = engrave::base::text_ops::to_int(xml_attr(voice_node, "id"));
    voice->set_id(voice_idx);

    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "Beats") {
            loia::String beats_element = xml_text(inner_node);
            loia::Vec<loia::StrView> beats = engrave::base::text_ops::split(beats_element, ' ');
            for (const loia::StrView beat_idx : beats) {
                int idx = engrave::base::text_ops::to_int(beat_idx);
                if (auto *beat_ref = try_resolve_gpif_reference(beats_value, idx)) {
                    voice->add_gp_beat(*beat_ref);
                }
            }
        }

        inner_node = inner_node.next_sibling();
    }

    return loia::Pair{voice_idx, loia::move(voice)};
}

loia::Pair<int, loia::Arc<GPBeat>> GP67DomBuilder::Impl::create_gp_beat(loia::XmlNode beat_node) {
    static const auto s_unused = [] {
        using Set = loia::HashSet<loia::StrView>;
        const Set::value_type entries[] = {"Bank", "StemOrientation", "ConcertPitchStemOrientation", "Ottavia"};
        return Set::from_span(entries);
    }();

    auto dynamic_type = [](loia::String &&str) -> GPBeat::DynamicType {
        if (str == "FFF") {
            return GPBeat::DynamicType::FFF;
        } else if (str == "FF") {
            return GPBeat::DynamicType::FF;
        } else if (str == "F") {
            return GPBeat::DynamicType::F;
        } else if (str == "MF") {
            return GPBeat::DynamicType::MF;
        } else if (str == "MP") {
            return GPBeat::DynamicType::MP;
        } else if (str == "P") {
            return GPBeat::DynamicType::P;
        } else if (str == "PP") {
            return GPBeat::DynamicType::PP;
        } else {
            return GPBeat::DynamicType::PPP;
        }
    };
    auto legato_type = [](const loia::String &origin, const loia::String &destination) {
        if (origin == "true" && destination == "false") {
            return GPBeat::LegatoType::START;
        } else if (origin == "true" && destination == "true") {
            return GPBeat::LegatoType::MEDIATE;
        } else if (origin == "false" && destination == "true") {
            return GPBeat::LegatoType::END;
        } else {
            return GPBeat::LegatoType::NONE;
        }
    };
    auto arpeggio_type = [](const loia::String &arp) {
        if (arp == "Up") {
            return GPBeat::Arpeggio::UP;
        } else if (arp == "Down") {
            return GPBeat::Arpeggio::DOWN;
        }
        return GPBeat::Arpeggio::NONE;
    };
    auto grace_notes = [](const loia::String &gn) {
        if (gn == "OnBeat") {
            return GPBeat::GraceNotes::ON_BEAT;
        } else if (gn == "BeforeBeat") {
            return GPBeat::GraceNotes::BEFORE_BEAT;
        }
        return GPBeat::GraceNotes::NONE;
    };
    auto fadding_type = [](const loia::String &str) {
        if (str == "FadeIn") {
            return GPBeat::Fadding::FADE_IN;
        } else if (str == "FadeOut") {
            return GPBeat::Fadding::FADE_OUT;
        } else if (str == "VolumeSwell") {
            return GPBeat::Fadding::VOLUME_SWELL;
        }
        return GPBeat::Fadding::NONE;
    };
    auto hairpin_type = [](const loia::String &str) {
        if (str == "Crescendo") {
            return GPBeat::Hairpin::CRESCENDO;
        } else if (str == "Decrescendo") {
            return GPBeat::Hairpin::DECRESCENDO;
        }
        return GPBeat::Hairpin::NONE;
    };
    auto wah_type = [](const loia::String &str) {
        if (str == "Open") {
            return GPBeat::Wah::OPEN;
        } else if (str == "Closed") {
            return GPBeat::Wah::CLOSED;
        } else {
            return GPBeat::Wah::NONE;
        }
    };

    auto golpe_type = [](const loia::String &str) {
        if (str == "Finger") {
            return GPBeat::Golpe::FINGER;
        } else if (str == "Thumb") {
            return GPBeat::Golpe::THUMB;
        }

        return GPBeat::Golpe::NONE;
    };

    auto ottava_type = [](const loia::String &ott) {
        if (ott == "8va") {
            return GPBeat::OttavaType::VA8;
        } else if (ott == "15ma") {
            return GPBeat::OttavaType::MA15;
        } else if (ott == "8vb") {
            return GPBeat::OttavaType::VB8;
        } else if (ott == "15mb") {
            return GPBeat::OttavaType::MB15;
        }
        LOGE() << "wrong ottava type: " << ott;
        return GPBeat::OttavaType::NONE;
    };

    loia::Arc<GPBeat> beat = loia::make_arc<GPBeat>();

    loia::XmlNode inner_node = beat_node.first_child();
    int beat_idx = engrave::base::text_ops::to_int(xml_attr(beat_node, "id"));
    beat->set_id(beat_idx);
    bool saw_rhythm = false;

    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);

        if (node_name == "Dynamic") {
            GPBeat::DynamicType dynamic = dynamic_type(xml_text(inner_node));
            beat->set_dynamic(dynamic);
        } else if (node_name == "Legato") {
            loia::String origin = xml_attr(inner_node, "origin");
            loia::String destination = xml_attr(inner_node, "destination");
            GPBeat::LegatoType legato = legato_type(origin, destination);
            beat->set_legato_type(legato);
        } else if (node_name == "Rhythm") {
            saw_rhythm = true;
            int r_idx = engrave::base::text_ops::to_int(xml_attr(inner_node, "ref"));
            if (auto *rhythm_ref = try_resolve_gpif_reference(rhythms_value, r_idx)) {
                beat->add_gp_rhythm(*rhythm_ref);
            }
        } else if (node_name == "Notes") {
            loia::String notes_str = xml_text(inner_node);
            loia::Vec<loia::StrView> str_list = engrave::base::text_ops::split(notes_str, ' ');
            for (const auto str_idx : str_list) {
                int idx = engrave::base::text_ops::to_int(str_idx);
                if (auto *note_ref = try_resolve_gpif_reference(this->notes, idx)) {
                    beat->add_gp_note(*note_ref);
                }
            }
            beat->sort_gp_notes();
        } else if (node_name == "GraceNotes") {
            beat->set_grace_notes(grace_notes(xml_text(inner_node)));
        } else if (node_name == "Arpeggio") {
            beat->set_arpeggio(arpeggio_type(xml_text(inner_node)));
        } else if (node_name == "Properties") {
            read_beat_properties(inner_node, beat.get());
        } else if (node_name == "Chord") {
            beat->set_diagram_idx(engrave::base::text_ops::to_int(xml_text(inner_node)));
        } else if (node_name == "Timer") {
            beat->set_time(engrave::base::text_ops::to_int(xml_text(inner_node)));
        } else if (node_name == "FreeText") {
            beat->set_free_text(xml_text(inner_node));
        } else if (node_name == "Fadding") {
            beat->set_fadding(fadding_type(xml_text(inner_node)));
        } else if (node_name == "Hairpin") {
            beat->set_hairpin(hairpin_type(xml_text(inner_node)));
        } else if (node_name == "Tremolo") {
            GPBeat::Tremolo tr;
            loia::String tr_str = xml_text(inner_node);
            loia::Vec<loia::StrView> tr_list = engrave::base::text_ops::split(tr_str, '/');
            if (tr_list.size() < 2) {
                report_gp_error("invalid GP tremolo");
            } else {
                bool num_ok = false;
                bool denom_ok = false;
                tr.numerator = engrave::base::text_ops::to_int(tr_list[0], &num_ok);
                tr.denominator = engrave::base::text_ops::to_int(tr_list[1], &denom_ok);
                if (!num_ok || !denom_ok || tr.denominator <= 0) {
                    report_gp_error("invalid GP tremolo");
                } else {
                    beat->set_tremolo(tr);
                }
            }
        } else if (node_name == "Wah") {
            beat->set_wah(wah_type(xml_text(inner_node)));
        } else if (node_name == "Golpe") {
            beat->set_golpe(golpe_type(xml_text(inner_node)));
        } else if (node_name == "Lyrics") {
            // this code reads lyrics for the beat (only one line).
            loia::XmlNode lyr_node = inner_node.child("Line");
            beat->set_lyrics(xml_text(lyr_node));
        } else if (node_name == "Ottavia") {
            beat->set_ottava_type(ottava_type(xml_text(inner_node)));
        } else if (node_name == "Whammy" || node_name == "WhammyExtend") {
            beat->set_whammy(read_whammy(inner_node));
        } else if (node_name == "DeadSlapped") {
            beat->set_dead_slapped(true);
        } else if (node_name == "TransposedPitchStemOrientation") {
            beat->set_stem_orientation_up(xml_text(inner_node) == "Upward");
        } else if (node_name == "TransposedPitchStemOrientationUserDefined") {
            beat->set_stem_orientation_user_defined(true);
        } else if (node_name == "XProperties") {
            read_beat_x_properties(inner_node, beat.get());
        } else if (s_unused.find(node_name) != s_unused.end()) {
            // Ignored nodes
        }

        inner_node = inner_node.next_sibling();
    }

    if (!saw_rhythm && !beat->has_rhythm()) {
        report_gp_error("Guitar Pro beat missing rhythm");
    }

    return loia::Pair{beat_idx, loia::move(beat)};
}

loia::Pair<int, loia::Arc<GPNote>> GP67DomBuilder::Impl::create_gp_note(loia::XmlNode note_node) {
    auto tie_type = [](const loia::String &origin, const loia::String &destination) -> GPNote::TieType {
        if (origin == "true" && destination == "false") {
            return GPNote::TieType::START;
        } else if (origin == "true" && destination == "true") {
            return GPNote::TieType::MEDIATE;
        } else if (origin == "false" && destination == "true") {
            return GPNote::TieType::END;
        } else {
            return GPNote::TieType::NONE;
        }
    };
    auto vibrato_type = [](const loia::String &str) {
        if (str == "Wide") {
            return GPNote::VibratoType::WIDE;
        } else if (str == "Slight") {
            return GPNote::VibratoType::SLIGHT;
        } else {
            return GPNote::VibratoType::NONE;
        }
    };
    auto ornament_type = [](const loia::String &str) {
        if (str == "UpperMordent") {
            return GPNote::Ornament::UPPER_MORDENT;
        } else if (str == "LowerMordent") {
            return GPNote::Ornament::LOWER_MORDENT;
        } else if (str == "InvertedTurn") {
            return GPNote::Ornament::INVERTED_TURN;
        } else if (str == "Turn") {
            return GPNote::Ornament::TURN;
        } else {
            return GPNote::Ornament::NONE;
        }
    };

    auto note = loia::make_arc<GPNote>();
    int note_idx = engrave::base::text_ops::to_int(xml_attr(note_node, "id"));
    note->set_id(note_idx);

    loia::XmlNode inner_node = note_node.first_child();
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);

        if (node_name == "Accidental") {
            auto accidentals = [] {
                using Map = loia::HashMap<loia::String, int>;
                const Map::value_type entries[] = {{"DoubleFlat", -2}, {"Flat", -1}, {"Natural", 0}, {"Sharp", +1}, {"DoubleSharp", +2}};
                return Map::from_span(entries);
            }();

            loia::String accidental_name = xml_text(inner_node);

            if (accidentals.find(accidental_name) != accidentals.end()) {
                note->set_accidental(accidentals[accidental_name]);
            }
        }
        if (node_name == "InstrumentArticulation") {}
        if (node_name == "Properties") {
            read_note_properties(inner_node, note.get());
        }
        if (node_name == "XProperties") {
            read_note_x_properties(inner_node, note.get());
        }
        if (node_name == "Tie") {
            loia::String origin = xml_attr(inner_node, "origin");
            loia::String destination = xml_attr(inner_node, "destination");
            GPNote::TieType tie = tie_type(origin, destination);
            note->set_tie_type(tie);
        }
        if (node_name == "LetRing") {
            note->set_let_ring(true);
        } else if (node_name == "AntiAccent") {
            note->set_ghost_note(xml_text(inner_node) == "Normal");
        } else if (node_name == "Accent") {
            note->set_accent(engrave::base::text_ops::to_u_int(xml_text(inner_node)));
        } else if (node_name == "LeftFingering") {
            loia::String finger = xml_text(inner_node);
            if (finger == "Open") {
                finger = "0";
            } else if (finger == "P") {
                finger = "t";
            } else if (finger == "I") {
                finger = "1";
            } else if (finger == "M") {
                finger = "2";
            } else if (finger == "A") {
                finger = "3";
            } else if (finger == "C") {
                finger = "4";
            }
            note->set_left_fingering(finger);
        } else if (node_name == "RightFingering") {
            note->set_right_fingering(engrave::base::text_ops::to_lower(xml_text(inner_node)));
        } else if (node_name == "Vibrato") {
            note->set_vibrato_type(vibrato_type(xml_text(inner_node)));
        } else if (node_name == "Trill") {
            note->set_trill_fret(engrave::base::text_ops::to_int(xml_text(inner_node)));
        } else if (node_name == "Ornament") {
            note->set_ornament(ornament_type(xml_text(inner_node)));
        }

        inner_node = inner_node.next_sibling();
    }

    return loia::Pair{note_idx, loia::move(note)};
}

loia::Pair<int, loia::Arc<GPRhythm>> GP67DomBuilder::Impl::create_gp_rhythm(loia::XmlNode rhythm_node) {
    auto rhythm_type = [](const loia::String &str) -> GPRhythm::RhytmType {
        if (str == "Whole") {
            return GPRhythm::RhytmType::WHOLE;
        } else if (str == "Half") {
            return GPRhythm::RhytmType::HALF;
        } else if (str == "Quarter") {
            return GPRhythm::RhytmType::QUARTER;
        } else if (str == "Eighth") {
            return GPRhythm::RhytmType::EIGHTH;
        } else if (str == "16th") {
            return GPRhythm::RhytmType::SIXTEENTH;
        } else if (str == "32nd") {
            return GPRhythm::RhytmType::THIRTY_SECOND;
        } else {
            return GPRhythm::RhytmType::SIXTY_FOURTH;
        }
    };

    loia::Arc<GPRhythm> rhythm = loia::make_arc<GPRhythm>();

    loia::XmlNode inner_node = rhythm_node.first_child();
    int rhythm_idx = engrave::base::text_ops::to_int(xml_attr(rhythm_node, "id"));
    while (inner_node) {
        loia::StrView node_name = xml_node_name(inner_node);
        if (node_name == "NoteValue") {
            auto rh_type = rhythm_type(xml_text(inner_node));
            rhythm->set_rhytm(rh_type);
        }
        if (node_name == "AugmentationDot") {
            rhythm->set_dot_count(engrave::base::text_ops::to_int(xml_attr(inner_node, "count")));
        } else if (node_name == "PrimaryTuplet") {
            int num = engrave::base::text_ops::to_int(xml_attr(inner_node, "num"));
            int denom = engrave::base::text_ops::to_int(xml_attr(inner_node, "den"));
            rhythm->set_tuplet({num, denom});
        }

        inner_node = inner_node.next_sibling();
    }

    return loia::Pair{rhythm_idx, loia::move(rhythm)};
}

GPTrack::RSE GP67DomBuilder::Impl::read_track_rse(loia::XmlNode track_child_node) const {
    loia::XmlNode inner_node = track_child_node.first_child();
    loia::StrView node_name = xml_node_name(inner_node);

    if (inner_node && node_name == "ChannelStrip") {
        inner_node = inner_node.child("Parameters");
        if (inner_node) {
            loia::String str = xml_text(inner_node);
            loia::Vec<loia::StrView> str_list = engrave::base::text_ops::split(str, ' ');
            if (str_list.size() <= 12) {
                report_gp_error("invalid GP track RSE parameters");
                return GPTrack::RSE();
            }
            GPTrack::RSE rse;
            rse.pan = engrave::base::text_ops::to_float(str_list[11]);
            rse.volume = engrave::base::text_ops::to_float(str_list[12]);
            return rse;
        }
    }

    return GPTrack::RSE();
}

GPMasterBar::KeySig GP67DomBuilder::Impl::read_key_sig(loia::XmlNode key_node) const {
    const loia::XmlNode accidental_count = key_node.child("AccidentalCount");
    const loia::XmlNode mode_node = key_node.child("Mode");

    loia::String mode_name = xml_text(mode_node);

    GPMasterBar::KeySig::Mode mode = GPMasterBar::KeySig::Mode::MAJOR;
    if (mode_name == "Minor") {
        mode = GPMasterBar::KeySig::Mode::MINOR;
    }

    int key_count = engrave::base::text_ops::to_int(xml_text(accidental_count));

    return GPMasterBar::KeySig{GPMasterBar::KeySig::Accidentals(key_count), mode};
}

bool GP67DomBuilder::Impl::read_use_flats(loia::XmlNode key_node) const {
    const loia::XmlNode transpose_as = key_node.child("TransposeAs");
    if (!transpose_as) {
        return false;
    }
    return xml_text(transpose_as) == "Flats";
}

GPMasterBar::TimeSig GP67DomBuilder::Impl::read_time_sig(loia::XmlNode time_node) const {
    const loia::String time = xml_text(time_node);
    const loia::Vec<loia::StrView> time_sig = engrave::base::text_ops::split(time, '/');
    if (time_sig.size() < 2) {
        report_gp_error("invalid GP time signature");
        return GPMasterBar::TimeSig{4, 4};
    }
    bool num_ok = false;
    bool denom_ok = false;
    const int numerator = engrave::base::text_ops::to_int(time_sig[0], &num_ok);
    const int denominator = engrave::base::text_ops::to_int(time_sig[1], &denom_ok);
    if (!num_ok || !denom_ok || numerator <= 0 || denominator <= 0) {
        report_gp_error("invalid GP time signature");
        return GPMasterBar::TimeSig{4, 4};
    }
    return GPMasterBar::TimeSig{numerator, denominator};
}

void GP67DomBuilder::Impl::read_note_x_properties(loia::XmlNode properties_node, GPNote *note) {
    loia::XmlNode property_node = properties_node.first_child();

    while (property_node) {
        int property_id = engrave::base::text_ops::to_int(xml_attr(property_node, "id"));

        if (property_id == 688062467) {
            note->set_trill_speed(engrave::base::text_ops::to_int(xml_text(property_node.first_child())));
        }

        property_node = property_node.next_sibling();
    }
}

void GP67DomBuilder::Impl::read_note_properties(loia::XmlNode properties_node, GPNote *note) {

    loia::XmlNode property_node = properties_node.first_child();

    while (property_node) {
        loia::String property_name = xml_attr(property_node, "name");

        if (property_name == "Midi") {
            int midi = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
            note->set_midi(midi);
        }
        if (property_name == "Variation") {
            note->set_variation(engrave::base::text_ops::to_int(xml_text(property_node.first_child())));
        }
        if (property_name == "Element") {
            note->set_element(engrave::base::text_ops::to_int(xml_text(property_node.first_child())));
        } else if (property_name == "String") {
            int string = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
            note->set_string(string);
        } else if (property_name == "Fret") {
            int fret = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
            note->set_fret(fret);
        } else if (property_name == "Octave") {
            int octave = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
            note->set_octave(octave);
        } else if (property_name == "ConcertPitch") {
            loia::XmlNode pitch_node = property_node.first_child();
            loia::XmlNode inner_node = pitch_node.first_child();
            while (inner_node) {
                loia::StrView node_name = xml_node_name(inner_node);
                if (node_name == "Accidental") {
                    auto accidentals = [] {
                        using Map = loia::HashMap<loia::String, int>;
                        const Map::value_type entries[] = {
                            {"bb", -2},
                            {"b", -1},
                            {"#", +1},
                            {"x", +2},
                        };
                        return Map::from_span(entries);
                    }();

                    loia::String accidental_name = xml_text(inner_node);
                    if (!accidental_name.empty() && accidentals.find(accidental_name) != accidentals.end()) {
                        note->set_accidental(accidentals[accidental_name]);
                    } else {
                        note->set_accidental(0);
                    }
                }

                inner_node = inner_node.next_sibling();
            }
        } else if (property_name == "Tone") {
            int tone = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
            note->set_tone(tone);
        } else if (property_name == "Bended") {
            if (xml_node_name(property_node.first_child()) == "Enable") {
                note->set_bend(create_bend(property_node));
            }
        } else if (property_name == "Harmonic" || property_name == "HarmonicFret" || property_name == "HarmonicType") {
            read_harmonic(property_node, note);
        } else if (property_name == "PalmMuted") {
            if (xml_node_name(property_node.first_child()) == "Enable") {
                note->set_palm_mute(true);
            }
        } else if (property_name == "Muted") {
            //! property muted in GP means dead note
            if (xml_node_name(property_node.first_child()) == "Enable") {
                note->set_mute(true);
            }
        } else if (property_name == "Slide") {
            int slide_info = engrave::base::text_ops::to_u_int(xml_text(property_node.first_child()));
            switch (slide_info) {
                case 64: note->set_pick_scrape(GPNote::PickScrape::DOWN); break;
                case 128: note->set_pick_scrape(GPNote::PickScrape::UP); break;
                default: note->set_slides(slide_info); break;
            }
        } else if (property_name == "HopoOrigin") {
            note->set_hammer_on(GPNote::HammerOn::START);
        } else if (property_name == "Tapped") {
            if (xml_node_name(property_node.first_child()) == "Enable") {
                note->set_right_hand_tapping(true);
            }
        } else if (property_name == "LeftHandTapped") {
            if (xml_node_name(property_node.first_child()) == "Enable") {
                note->set_left_hand_tapped(true);
            }
        } else if (property_name == "ShowStringNumber") {
            note->set_show_string_number(true);
        }

        property_node = property_node.next_sibling();
    }

    return;
}

void GP67DomBuilder::Impl::read_beat_x_properties(loia::XmlNode properties_node, GPBeat *beat) {
    loia::XmlNode property_node = properties_node.first_child();

    bool broken_beams = false;
    bool broken_secondary_beams = false;
    bool joined_beams = false;

    while (property_node) {
        int property_id = engrave::base::text_ops::to_int(xml_attr(property_node, "id"));

        if (property_id == 687931393 || property_id == 687935489) {
            // arpeggio/brush ticks
            beat->set_arpeggio_stretch(engrave::base::text_ops::to_double(xml_text(property_node.first_child())) /
                                       engrave::score::Constants::division);
        } else if (property_id == 1124204546) {
            int beam_data = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));

            if (beam_data == 1) {
                joined_beams = true;
            } else if (beam_data == 2) {
                broken_beams = true;
            }
        } else if (property_id == 1124204552) {
            int beam_data = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
            if (beam_data == 1) {
                broken_secondary_beams = true;
            }
        }

        property_node = property_node.next_sibling();
    }

    if (broken_beams) {
        beat->set_beam_mode(GPBeat::BeamMode::BROKEN);
    } else if (broken_secondary_beams) {
        beat->set_beam_mode(joined_beams ? GPBeat::BeamMode::BROKEN2_JOINED : GPBeat::BeamMode::BROKEN2);
    } else if (joined_beams) {
        beat->set_beam_mode(GPBeat::BeamMode::JOINED);
    }
}

GPBeat::Whammy GP67DomBuilder::Impl::read_whammy(loia::XmlNode elem) const {
    GPBeat::Whammy whammy;
    whammy.origin_value = engrave::base::text_ops::to_float(xml_attr(elem, "originValue"));
    whammy.destination_value = engrave::base::text_ops::to_float(xml_attr(elem, "destinationValue"));
    whammy.middle_value = engrave::base::text_ops::to_float(xml_attr(elem, "middleValue"));
    whammy.origin_offset = engrave::base::text_ops::to_float(xml_attr(elem, "originOffset"));
    whammy.middle_offset1 = engrave::base::text_ops::to_float(xml_attr(elem, "middleOffset1"));
    whammy.middle_offset2 = engrave::base::text_ops::to_float(xml_attr(elem, "middleOffset2"));
    whammy.destination_offset = engrave::base::text_ops::to_float(xml_attr(elem, "destinationOffset"));
    return whammy;
}

loia::Box<GPNote::Bend> GP67DomBuilder::Impl::create_bend(loia::XmlNode property_node) {
    loia::Box<GPNote::Bend> bend = loia::make_box<GPNote::Bend>();

    loia::XmlNode current_node = property_node.next_sibling();
    while (current_node) {
        loia::String property_name = xml_attr(current_node, "name");
        if (property_name == "BendDestinationOffset") {
            bend->destination_offset = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        } else if (property_name == "BendDestinationValue") {
            bend->destination_value = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        } else if (property_name == "BendMiddleOffset1") {
            bend->middle_offset1 = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        } else if (property_name == "BendMiddleOffset2") {
            bend->middle_offset2 = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        } else if (property_name == "BendMiddleValue") {
            bend->middle_value = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        } else if (property_name == "BendOriginOffset") {
            bend->origin_offset = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        } else if (property_name == "BendOriginValue") {
            bend->origin_value = engrave::base::text_ops::to_float(xml_text(current_node.first_child()));
        }

        current_node = current_node.next_sibling();
    }

    return bend;
}

void GP67DomBuilder::Impl::read_harmonic(loia::XmlNode property_node, GPNote *note) const {
    auto harmonic_type = [](const loia::String &str) {
        if (str == "Artificial") {
            return GPNote::Harmonic::Type::ARTIFICIAL;
        } else if (str == "Semi") {
            return GPNote::Harmonic::Type::SEMI;
        } else if (str == "Pinch") {
            return GPNote::Harmonic::Type::PINCH;
        } else if (str == "Feedback") {
            return GPNote::Harmonic::Type::FEED_BACK;
        } else if (str == "Natural") {
            return GPNote::Harmonic::Type::NATURAL;
        } else {
            return GPNote::Harmonic::Type::TAP;
        }
    };

    loia::String property_name = xml_attr(property_node, "name");
    if (property_name == "HarmonicFret") {
        note->set_harmonic_fret(engrave::base::text_ops::to_float(xml_text(property_node.first_child())));
    } else if (property_name == "HarmonicType") {
        note->set_harmonic_type(harmonic_type(xml_text(property_node.first_child())));
    }
}

void GP67DomBuilder::Impl::read_beat_properties(loia::XmlNode properties_node, GPBeat *beat) const {
    auto brush_type = [](const loia::String &brush) {
        if (brush == "Down") {
            return GPBeat::Brush::DOWN;
        }
        return GPBeat::Brush::UP;
    };
    auto vibrato_type = [](const loia::String &str) {
        if (str == "Wide") {
            return GPBeat::VibratoWTremBar::WIDE;
        } else if (str == "Slight") {
            return GPBeat::VibratoWTremBar::SLIGHT;
        } else {
            return GPBeat::VibratoWTremBar::NONE;
        }
    };
    auto rasgueado_type = [](const loia::String &str) {
        if (str == "ii_1") {
            return GPBeat::Rasgueado::II_1;
        } else if (str == "mi_1") {
            return GPBeat::Rasgueado::MII_1;
        } else if (str == "mii_1") {
            return GPBeat::Rasgueado::MII_1;
        } else if (str == "mii_2") {
            return GPBeat::Rasgueado::MII_2;
        } else if (str == "ami_1") {
            return GPBeat::Rasgueado::AMI_1;
        } else if (str == "ami_2") {
            return GPBeat::Rasgueado::AMI_2;
        } else if (str == "pai_1") {
            return GPBeat::Rasgueado::PAI_1;
        } else if (str == "pai_2") {
            return GPBeat::Rasgueado::PAI_2;
        } else if (str == "pei_1") {
            return GPBeat::Rasgueado::PEI_1;
        } else if (str == "pei_2") {
            return GPBeat::Rasgueado::PEI_2;
        } else if (str == "pmp_1") {
            return GPBeat::Rasgueado::PMP_1;
        } else if (str == "pmp_2") {
            return GPBeat::Rasgueado::PMP_2;
        } else if (str == "ppp_1") {
            return GPBeat::Rasgueado::PPP_1;
        } else if (str == "amii_1") {
            return GPBeat::Rasgueado::AMII_1;
        } else if (str == "amip_1") {
            return GPBeat::Rasgueado::AMIP_1;
        } else if (str == "eami_1") {
            return GPBeat::Rasgueado::EAMI_1;
        } else if (str == "eamii_1") {
            return GPBeat::Rasgueado::EAMII_1;
        } else if (str == "peami_1") {
            return GPBeat::Rasgueado::PEAMI_1;
        } else {
            return GPBeat::Rasgueado::NONE;
        }
    };
    auto pick_stroke_type = [](const loia::String &str) {
        if (str == "Up") {
            return GPBeat::PickStroke::UP;
        } else if (str == "Down") {
            return GPBeat::PickStroke::DOWN;
        }
        return GPBeat::PickStroke::NONE;
    };

    GPBeat::Whammy whammy_data;
    bool has_whammy_marker = false;
    loia::XmlNode property_node = properties_node.first_child();

    while (property_node) {
        loia::String property_name = xml_attr(property_node, "name");

        if (property_name == "Popped") {
            if (xml_node_name(property_node.first_child()) == "Enable") {
                beat->set_popped(true);
            }
        } else if (property_name == "Slapped") {
            if (xml_node_name(property_node.first_child()) == "Enable") {
                beat->set_slapped(true);
            }
        } else if (property_name == "Brush") {
            beat->set_brush(brush_type(xml_text(property_node.first_child())));
        } else if (property_name == "VibratoWTremBar") {
            beat->set_vibrato_w_trem_bar(vibrato_type(xml_text(property_node.first_child())));
        } else if (property_name == "Rasgueado") {
            beat->set_rasgueado(rasgueado_type(xml_text(property_node.first_child())));
        } else if (property_name == "PickStroke") {
            beat->set_pick_stroke(pick_stroke_type(xml_text(property_node.first_child())));
        } else if (property_name == "BarreFret") {
            beat->set_barre_fret(engrave::base::text_ops::to_int(xml_text(property_node.first_child())));
        } else if (property_name == "BarreString") {
            beat->set_barre_string(engrave::base::text_ops::to_int(xml_text(property_node.first_child())));
        } else if (property_name == "WhammyBar") {
            has_whammy_marker = true;
        } else if (property_name == "WhammyBarOriginOffset") {
            whammy_data.origin_offset = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        } else if (property_name == "WhammyBarOriginValue") {
            whammy_data.origin_value = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        } else if (property_name == "WhammyBarDestinationValue") {
            whammy_data.destination_value = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        } else if (property_name == "WhammyBarMiddleValue") {
            whammy_data.middle_value = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        } else if (property_name == "WhammyBarDestinationOffset") {
            whammy_data.destination_offset = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        } else if (property_name == "WhammyBarMiddleOffset1") {
            whammy_data.middle_offset1 = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        } else if (property_name == "WhammyBarMiddleOffset2") {
            whammy_data.middle_offset2 = engrave::base::text_ops::to_float(xml_text(property_node.first_child()));
        }

        property_node = property_node.next_sibling();
    }

    if (has_whammy_marker && !whammy_data.is_empty() && !beat->has_whammy()) {
        beat->set_whammy(whammy_data);
    }
}

void GP67DomBuilder::Impl::read_track_properties(loia::XmlNode properties_node, GPTrack *track, bool ignore_tuning_flats) const {
    GPTrack::StaffProperties properties;
    properties.ignore_flats = ignore_tuning_flats;

    loia::XmlNode property_node = properties_node.first_child();

    while (property_node) {
        loia::String property_name = xml_attr(property_node, "name");

        if (property_name == "CapoFret") {
            properties.capo_fret = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
        } else if (property_name == "FretCount") {
            properties.fret_count = engrave::base::text_ops::to_int(xml_text(property_node.first_child()));
        } else if (property_name == "Tuning") {
            loia::String tuning_str = xml_text(property_node.child("Pitches"));
            loia::Vec<int> tunning;
            tunning.reserve(6);
            for (const loia::StrView val : engrave::base::text_ops::split(tuning_str, ' ')) {
                tunning.push_back(engrave::base::text_ops::to_int(val));
            }
            properties.tuning.swap(tunning);
            properties.use_flats = static_cast<bool>(property_node.child("Flat"));
        } else if (property_name == "TuningFlat") {
            properties.use_flats = static_cast<bool>(property_node.child("Enable"));
        } else if (property_name == "DiagramCollection" || property_name == "DiagramWorkingSet") {
            read_diagram(property_node.first_child(), track);
        }

        property_node = property_node.next_sibling();
    }

    track->set_staff_properties(properties);
}

void GP67DomBuilder::Impl::read_diagram(loia::XmlNode items, GPTrack *track) const {
    loia::XmlNode item = items.first_child();

    while (item) {
        GPTrack::Diagram diagram;

        diagram.id = engrave::base::text_ops::to_int(xml_attr(item, "id"));
        diagram.name = xml_attr(item, "name");

        loia::XmlNode diagram_node = item.first_child();
        diagram.string_count = engrave::base::text_ops::to_int(xml_attr(diagram_node, "stringCount"));
        diagram.fret_count = engrave::base::text_ops::to_int(xml_attr(diagram_node, "fretCount"));
        diagram.base_fret = engrave::base::text_ops::to_int(xml_attr(diagram_node, "baseFret"));

        loia::XmlNode fret_node = diagram_node.first_child();
        while (fret_node) {
            if (xml_node_name(fret_node) == "Fret") {
                int string = engrave::base::text_ops::to_int(xml_attr(fret_node, "string"));
                int fret = engrave::base::text_ops::to_int(xml_attr(fret_node, "fret"));
                diagram.frets[string] = fret;
            }

            fret_node = fret_node.next_sibling();
        }

        track->add_diagram(loia::Pair{diagram.id, loia::move(diagram)});

        item = item.next_sibling();
    }
}

void GP67DomBuilder::Impl::read_lyrics(loia::XmlNode items, GPTrack *track) const {
    loia::XmlNode line_node = items.child("Line");

    // This code doesn't support multiple lines of lyrics.
    if (line_node) {
        loia::XmlNode text_node = line_node.child("Text");
        if (text_node) {
            track->set_lyrics(xml_text(text_node));
        }

        loia::XmlNode offset_node = line_node.child("Offset");
        if (offset_node) {
            track->set_lyrics_offset(engrave::base::text_ops::to_int(xml_text(offset_node)));
        }
    }
}

loia::Vec<int> GP67DomBuilder::Impl::read_ending(loia::XmlNode end_node) const {
    loia::String str = xml_text(end_node);
    loia::Vec<loia::StrView> str_list = engrave::base::text_ops::split(str, ' ');
    loia::Vec<int> ending;
    ending.reserve(str_list.size());
    for (const loia::StrView val : str_list) {
        ending.push_back(engrave::base::text_ops::to_int(val));
    }

    return ending;
}

GPMasterBar::Repeat GP67DomBuilder::Impl::read_repeat(loia::XmlNode repeat_node) const {
    auto repeat_type = [](const loia::String &start, const loia::String &end) {
        if (start == "true" && end == "false") {
            return GPMasterBar::Repeat::Type::START;
        } else if (start == "false" && end == "true") {
            return GPMasterBar::Repeat::Type::END;
        } else if (start == "true" && end == "true") {
            return GPMasterBar::Repeat::Type::START_END;
        }
        return GPMasterBar::Repeat::Type::NONE;
    };

    loia::String start = xml_attr(repeat_node, "start");
    loia::String end = xml_attr(repeat_node, "end");
    int count = engrave::base::text_ops::to_int(xml_attr(repeat_node, "count"));

    GPMasterBar::Repeat repeat{repeat_type(start, end), count};
    return repeat;
}

loia::Pair<loia::String, loia::String> GP67DomBuilder::Impl::read_master_bar_section(loia::XmlNode section_node) const {
    loia::Pair<loia::String, loia::String> section;

    loia::XmlNode node = section_node.first_child();

    while (node) {
        loia::StrView node_name = xml_node_name(node);

        if (node_name == "Letter") {
            section.first = xml_text(node);
        } else if (node_name == "Text") {
            section.second = xml_text(node);
        }

        node = node.next_sibling();
    }

    return section;
}

loia::Vec<GPMasterBar::Fermata> GP67DomBuilder::Impl::read_fermatas(loia::XmlNode fermatas_node) const {
    auto fermata_type = [](const loia::String &str) {
        if (str == "Short") {
            return GPMasterBar::Fermata::Type::SHORT;
        } else if (str == "Medium") {
            return GPMasterBar::Fermata::Type::MEDIUM;
        }
        return GPMasterBar::Fermata::Type::LONG;
    };

    loia::Vec<GPMasterBar::Fermata> fermatas;

    loia::XmlNode fermata_node = fermatas_node.first_child();

    while (fermata_node) {
        GPMasterBar::Fermata fermata;

        loia::XmlNode fermata_property = fermata_node.first_child();
        while (fermata_property) {
            loia::StrView node_name = xml_node_name(fermata_property);
            if (node_name == "Type") {
                fermata.type = fermata_type(xml_text(fermata_property));
            } else if (node_name == "Offset") {
                loia::String str = xml_text(fermata_property);
                loia::Vec<loia::StrView> numbers = engrave::base::text_ops::split(str, '/');
                if (numbers.size() != 2) {
                    report_gp_error("invalid GP fermata offset");
                } else {
                    bool num_ok = false;
                    bool denom_ok = false;
                    const int num = engrave::base::text_ops::to_int(numbers[0], &num_ok);
                    const int denom = engrave::base::text_ops::to_int(numbers[1], &denom_ok);
                    if (!num_ok || !denom_ok || denom <= 0) {
                        report_gp_error("invalid GP fermata offset");
                    } else {
                        fermata.offset_num = num;
                        fermata.offset_denom = denom;
                    }
                }
            } else if (node_name == "Length") {
                fermata.length = engrave::base::text_ops::to_float(xml_text(fermata_property));
            }

            fermata_property = fermata_property.next_sibling();
        }

        fermatas.push_back(fermata);
        fermata_node = fermata_node.next_sibling();
    }

    return fermatas;
}

loia::Vec<GPMasterBar::Direction> GP67DomBuilder::Impl::read_repeats_jumps(loia::XmlNode repeats_jumps_node) const {
    loia::Vec<GPMasterBar::Direction> repeats_jumps;

    loia::XmlNode inner_node = repeats_jumps_node.first_child();

    while (inner_node) {
        GPMasterBar::Direction repeat_jump;
        repeat_jump.type =
            (xml_node_name(inner_node) == "Jump" ? GPMasterBar::Direction::Type::JUMP : GPMasterBar::Direction::Type::REPEAT);
        repeat_jump.name = xml_text(inner_node);

        // GP encodes "To Coda" instructions as Jumps, but MuseScore uses Markers for that
        if ((repeat_jump.name == "DaCoda") || (repeat_jump.name == "DaDoubleCoda")) {
            repeat_jump.type = GPMasterBar::Direction::Type::MARKER;
        }

        repeats_jumps.push_back(repeat_jump);
        inner_node = inner_node.next_sibling();
    }

    return repeats_jumps;
}
} // namespace engrave::io::guitarpro

namespace engrave::io::guitarpro {
loia::Pair<int, loia::Box<GPTrack>> GP67DomBuilder::Impl::create_gp_track(loia::XmlNode track_node, loia::XmlNode version_node) {
    return version_ == Version::GP6 ? create_gp6_track(track_node, version_node) : create_gp7_track(track_node, version_node);
}
} // namespace engrave::io::guitarpro
