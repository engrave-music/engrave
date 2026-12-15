// Native score audio helpers shared by the host and the worker.
//
// Track identity is the score's InstrumentTrackId; the actual rendering lives
// in MuseScore 4's audio engine (engine_audio.cpp) and only runs in a worker
// process. This file keeps the deterministic track description and the MSCZ
// audiosettings.json default mix.

module engrave.api.internal.audio;

import loia;
import engrave.base;
import engrave.score.dom;
import engrave.score.playback;

namespace engrave::runtime {
namespace {

using engrave::score::Instrument;
using engrave::score::InstrumentTrackId;
using engrave::score::Part;
using engrave::score::Score;

// audiosettings.json is tiny; reject pathological archives before parsing.
constexpr loia::usize max_audio_settings_bytes = 1024 * 1024;
constexpr loia::usize max_audio_settings_tracks = 4096;

void apply_settings_output(engrave::AudioMix &output, loia::JsonRef settings) {
    if (const auto volume = settings["volumeDb"].try_f64(); volume && *volume >= -120.0 && *volume <= 24.0) {
        output.volume_db = *volume;
    }
    if (const auto balance = settings["balance"].try_f64(); balance && *balance >= -1.0 && *balance <= 1.0) {
        output.balance = *balance;
    }
}

template <class Output>
void apply_solo_mute(Output &output, loia::JsonRef state) {
    if (const auto solo = state["solo"].try_bool(); solo.has_value()) output.solo = *solo;
    if (const auto mute = state["mute"].try_bool(); mute.has_value()) output.mute = *mute;
}

template <class Fn>
void for_each_track(loia::JsonRef settings, Fn apply) {
    const auto tracks = settings["tracks"].elements();
    if (tracks.size() > max_audio_settings_tracks) return;
    for (const auto &track : tracks) {
        const auto part = track["partId"].try_str();
        const auto instrument = track["instrumentId"].try_str();
        if (part && instrument) {
            apply(TrackIdentityKey{loia::String(*part), loia::String(*instrument)}, track);
        }
    }
}

} // namespace

loia::Vec<ScoreAudioTrackInfo> score_audio_track_info(Score *score) {

    if (!score) {
        loia::panic("score_audio: score must not be null");
    }

    loia::Vec<ScoreAudioTrackInfo> result;
    loia::usize part_index = 0;
    for (const Part *part : score->parts()) {
        if (!part) {
            ++part_index;
            continue;
        }

        for (const InstrumentTrackId &id : part->instrument_track_id_list()) {
            if (!id.is_valid()) {
                continue;
            }
            const Instrument *instrument = part->instrument_by_id(id.instrument_id);
            ScoreAudioTrackInfo info;
            info.id = id;
            info.part_id = part->id().to_string();
            info.instrument_id = id.instrument_id;
            info.part_name = part->part_name();
            info.instrument_name = instrument->track_name();
            info.chord_symbols = false;
            info.part_index = part_index;
            result.push_back(loia::move(info));
        }

        if (part->has_chord_symbol()) {
            ScoreAudioTrackInfo info;
            info.id = engrave::score::playback_chord_symbols_track_id(part->id());
            info.part_id = part->id().to_string();
            info.instrument_id = info.id.instrument_id;
            info.part_name = part->part_name();
            // Mirror PlaybackController's mixer title for the pseudo track.
            info.instrument_name = "Chords." + info.part_name;
            info.chord_symbols = true;
            info.part_index = part_index;
            result.push_back(loia::move(info));
        }

        ++part_index;
    }

    return result;
}

namespace {

const engrave::base::ZipReader::FileInfo *find_zip_entry(loia::Span<const engrave::base::ZipReader::FileInfo> entries, loia::StrView name) {
    for (const auto &entry : entries) {
        if (loia::StrView(entry.file_path) == name) {
            return &entry;
        }
    }
    return nullptr;
}

loia::Optional<loia::Json> read_audio_settings(engrave::base::ZipReader &zip, loia::Span<const engrave::base::ZipReader::FileInfo> entries,
                                               loia::StrView file_path) {
    const auto *entry = find_zip_entry(entries, file_path);
    if (!entry || entry->size > max_audio_settings_bytes) return loia::nullopt;

    const loia::Vec<loia::u8> bytes = zip.file_data(file_path);
    if (zip.has_error() || bytes.empty() || bytes.size() > max_audio_settings_bytes) return loia::nullopt;
    const loia::StrView text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    auto settings = loia::parse_json(text, {.max_depth = 64});
    if (!settings || !settings->is_object()) return loia::nullopt;
    return loia::move(*settings);
}

} // namespace

ScoreAudioMixDefaults score_audio_mix_defaults(loia::StrView mscz_bytes) {
    ScoreAudioMixDefaults result;
    if (mscz_bytes.size() < 4) return result;
    engrave::base::io::ByteView buffer(
        loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(mscz_bytes.data()), mscz_bytes.size()));
    if (!buffer.open(engrave::base::io::IODevice::READ_ONLY)) return result;
    engrave::base::ZipReader zip(&buffer);
    if (zip.has_error()) return result;

    const auto file_infos = zip.file_info_list();
    if (file_infos.empty() || file_infos.size() > 4096) return result;

    const auto read = [&](loia::StrView path, ScoreAudioSettings &dest, bool excerpt) {
        if (excerpt) {
            dest.master = result.master;
            dest.reverb = result.reverb;
            dest.reverb_send = result.reverb_send;
        }
        const auto settings = read_audio_settings(zip, file_infos, path);
        if (!settings) return;
        apply_settings_output(dest.master, (*settings)["master"]);
        apply_solo_mute(dest.master, (*settings)["master"]);
        dest.reverb = (*settings)["reverb"].try_bool().value_or(dest.reverb);
        if (auto send = (*settings)["reverbSend"].try_f64(); send && *send >= 0 && *send <= 1) dest.reverb_send = *send;
        for_each_track(*settings, [&](auto key, loia::JsonRef track) {
            engrave::AudioMix output;
            if (excerpt) {
                if (const auto parent = result.tracks.find(key); parent != result.tracks.end()) {
                    output.volume_db = parent->second.volume_db;
                    output.balance = parent->second.balance;
                }
            }
            apply_settings_output(output, track["out"]);
            apply_solo_mute(output, track["soloMuteState"]);
            dest.tracks.emplace(loia::move(key), output);
        });
    };
    read("audiosettings.json", result, false);

    loia::Vec<loia::String> excerpt_names;
    for (const auto &entry : file_infos) {
        const loia::String &path = entry.file_path;
        if (path.starts_with("Excerpts/") && (path.ends_with(".mscx") || path.ends_with(".MSCX"))) {
            const auto slash = path.find('/', 9);
            if (slash) {
                loia::String name = path.substr(9, *slash - 9);
                if (!name.empty() && loia::find(excerpt_names.begin(), excerpt_names.end(), name) == excerpt_names.end()) {
                    excerpt_names.push_back(loia::move(name));
                }
            }
        }
    }
    for (const auto &entry : file_infos) {
        const loia::String &path = entry.file_path;
        if (path.starts_with("Excerpts/") && path.ends_with("/audiosettings.json")) {
            loia::String name = path.substr(9, path.size() - 9 - 18);
            if (!name.empty() && loia::find(excerpt_names.begin(), excerpt_names.end(), name) == excerpt_names.end()) {
                excerpt_names.push_back(loia::move(name));
            }
        }
    }

    for (const auto &name : excerpt_names) {
        ScoreAudioSettings excerpt;
        read("Excerpts/" + name + "/audiosettings.json", excerpt, true);
        result.excerpts.emplace_back(name, loia::move(excerpt));
    }
    return result;
}

ScoreAudioDefaultMix score_audio_default_mix(const ScoreAudioMixDefaults &defaults, loia::Span<const ScoreAudioTrackInfo> tracks,
                                             int excerpt_id, loia::StrView excerpt_name) {
    const ScoreAudioSettings *settings = &defaults;
    if (excerpt_id >= 0) {
        const auto found = loia::find_if(defaults.excerpts.begin(), defaults.excerpts.end(),
                                         [&](const auto &entry) { return entry.first == excerpt_name; });
        if (found != defaults.excerpts.end())
            settings = &found->second;
        else if (excerpt_name.empty() && static_cast<loia::usize>(excerpt_id) < defaults.excerpts.size())
            settings = &defaults.excerpts[excerpt_id].second;
    }
    ScoreAudioDefaultMix mix{settings->reverb, settings->reverb_send, settings->master};
    mix.tracks.reserve(tracks.size());
    for (const auto &track : tracks) {
        const TrackIdentityKey key{track.part_id, track.instrument_id};
        engrave::AudioMix output{.mute = track.chord_symbols};
        if (const auto parent = defaults.tracks.find(key); parent != defaults.tracks.end()) {
            output.volume_db = parent->second.volume_db;
            output.balance = parent->second.balance;
        }
        if (excerpt_id < 0 || settings != &defaults) {
            if (const auto found = settings->tracks.find(key); found != settings->tracks.end()) output = found->second;
        }
        mix.tracks.push_back(output);
    }
    return mix;
}

} // namespace engrave::runtime
