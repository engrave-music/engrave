// Native score audio helpers shared by the host and the worker.
//
// Track identity is the score's InstrumentTrackId; the actual rendering lives
// in MuseScore 4's audio engine (engine_audio.cpp) and only runs in a worker
// process. This file keeps the deterministic track description and the MSCZ
// audiosettings.json default mix.

module engrave.api.internal.audio;

import loia;
import engrave.audio;
import engrave.base;
import engrave.mpe;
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

MixPatch read_levels(loia::JsonRef levels, loia::JsonRef switches) {
    MixPatch patch;
    if (const auto volume = levels["volumeDb"].try_f64(); volume && *volume >= -120.0 && *volume <= 24.0) patch.gain_db = *volume;
    if (const auto balance = levels["balance"].try_f64(); balance && *balance >= -1.0 && *balance <= 1.0) patch.pan = *balance;
    patch.solo = switches["solo"].try_bool();
    patch.mute = switches["mute"].try_bool();
    return patch;
}

void apply_levels(AudioMix &output, const MixPatch &patch) {
    output.volume_db = patch.gain_db.value_or(output.volume_db);
    output.balance = patch.pan.value_or(output.balance);
    output.solo = patch.solo.value_or(output.solo);
    output.mute = patch.mute.value_or(output.mute);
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

loia::Optional<loia::String> read_track_soundfont(loia::JsonRef track) {
    if (const auto sf = track["soundfont"].try_str()) {
        return loia::String(*sf);
    }
    const auto meta = track["in"]["resourceMeta"];
    // A linked part with its own instrument input does not inherit a master SoundFont.
    if (meta["type"].str_or() != "fluid_soundfont") {
        if (!meta["type"].str_or().empty()) return loia::String{};
        return loia::nullopt;
    }
    if (const auto name = meta["attributes"]["soundFontName"].try_str(); name && !name->empty()) {
        return loia::String(*name);
    }
    if (const auto id = meta["id"].try_str(); id && !id->empty()) {
        // Preset resource IDs have the form "<soundfont>\\<bank>\\<program>"; keep the SoundFont name.
        const auto sep = id->find('\\');
        const loia::StrView stem = sep ? id->substr(0, *sep) : *id;
        if (!stem.empty()) return loia::String(stem);
    }
    return loia::nullopt;
}

bool aux_reverb_disabled(loia::JsonRef settings) {
    const auto aux = settings["aux"].elements();
    if (aux.empty()) return false;
    const auto &reverb_aux = aux[0];
    const auto out = reverb_aux["out"];
    if (reverb_aux["soloMuteState"]["mute"].bool_or() || out["mute"].bool_or() || out["soloMuteState"]["mute"].bool_or()) return true;
    for (const auto &[key, fx] : out["fxChain"].members())
        if (fx["resourceMeta"]["id"].str_or() == "Muse Reverb") return !fx["active"].bool_or(true);
    return false;
}

} // namespace

loia::Vec<ScoreAudioTrackInfo> score_audio_track_info(const Score *score) {

    if (!score) {
        loia::panic("score_audio: score must not be null");
    }

    loia::Vec<ScoreAudioTrackInfo> result;
    auto resolve_program = [](const engrave::base::mpe::PlaybackSetupData &setup_data, ScoreAudioTrackInfo &info) {
        if (!setup_data.is_valid()) return;
        info.playback_setup_data = setup_data.to_string();
        const auto &programs = engrave::base::audio::synth::find_programs(setup_data);
        if (!programs.empty()) {
            info.bank = programs.front().bank;
            info.program = programs.front().program;
        }
    };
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
            if (instrument) {
                resolve_program(engrave::score::resolve_instrument_setup_data(instrument), info);
            }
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
            if (const Instrument *instrument = part->instrument()) {
                resolve_program(engrave::score::resolve_chord_symbols_setup_data(instrument), info);
            }
            result.push_back(loia::move(info));
        }

        ++part_index;
    }

    return result;
}

loia::Optional<ExcerptMixOverrides> read_mix_overrides(loia::Span<const loia::u8> bytes) {
    if (bytes.empty() || bytes.size() > max_audio_settings_bytes) return loia::nullopt;
    const loia::StrView text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    auto settings = loia::parse_json(text, {.max_depth = 64});
    if (!settings || !settings->is_object()) return loia::nullopt;
    ExcerptMixOverrides result;
    result.master = read_levels((*settings)["master"], (*settings)["master"]);
    result.reverb = (*settings)["reverb"].try_bool();
    if (auto send = (*settings)["reverbSend"].try_f64(); send && loia::is_finite(*send) && *send >= 0 && *send <= 1)
        result.reverb_send = *send;
    bool saw_aux_active = false;
    bool any_aux_active = false;
    loia::Optional<double> first_active_send;
    loia::Optional<double> first_any_send;
    for_each_track(*settings, [&](auto key, loia::JsonRef track) {
        if (key.second != "metronome") {
            if (auto sf = read_track_soundfont(track)) {
                result.track_soundfonts.emplace(key, loia::move(*sf));
            }
            const auto aux_sends = track["out"]["auxSends"].elements();
            if (!aux_sends.empty() && aux_sends[0].is_object()) {
                const auto active = aux_sends[0]["active"].try_bool();
                if (active.has_value()) {
                    saw_aux_active = true;
                    if (*active) any_aux_active = true;
                }
                if (const auto amount = aux_sends[0]["signalAmount"].try_f64();
                    amount && loia::is_finite(*amount) && *amount >= 0.0 && *amount <= 1.0) {
                    if (!first_any_send) first_any_send = *amount;
                    if (!first_active_send && (!active.has_value() || *active)) first_active_send = *amount;
                }
            }
        }
        result.tracks.emplace(loia::move(key), read_levels(track["out"], track["soloMuteState"]));
    });
    if (!result.reverb.has_value()) {
        if (aux_reverb_disabled(*settings)) {
            result.reverb = false;
        } else if (saw_aux_active) {
            result.reverb = any_aux_active;
        }
    }
    if (!result.reverb_send) {
        result.reverb_send = first_active_send ? first_active_send : first_any_send;
    }
    return result;
}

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

    for (const auto &entry : file_infos) {
        if (entry.file_path != "audiosettings.json" || entry.size > max_audio_settings_bytes) continue;
        auto bytes = zip.file_data(entry.file_path);
        if (zip.has_error()) break;
        auto settings = read_mix_overrides(bytes.as_span());
        if (!settings) break;
        apply_levels(result.master, settings->master);
        result.reverb = settings->reverb.value_or(result.reverb);
        result.reverb_send = settings->reverb_send.value_or(result.reverb_send);
        for (const auto &[key, patch] : settings->tracks) apply_levels(result.tracks[key], patch);
        for (const auto &[key, sf] : settings->track_soundfonts)
            if (!sf.empty()) result.track_soundfonts[key] = sf;
        break;
    }
    return result;
}

ScoreAudioDefaultMix score_audio_default_mix(const ScoreAudioSettings &defaults, loia::Span<const ScoreAudioTrackInfo> tracks,
                                             const ExcerptMixOverrides *excerpt) {
    ScoreAudioDefaultMix mix{defaults.reverb, defaults.reverb_send, defaults.master};
    if (excerpt) {
        apply_levels(mix.master, excerpt->master);
        mix.reverb = excerpt->reverb.value_or(mix.reverb);
        mix.reverb_send = excerpt->reverb_send.value_or(mix.reverb_send);
    }
    mix.tracks.reserve(tracks.size());
    mix.track_soundfonts.reserve(tracks.size());
    for (const auto &track : tracks) {
        const TrackIdentityKey key{track.part_id, track.instrument_id};
        AudioMix output{.mute = track.chord_symbols};
        loia::Optional<loia::String> sf;
        if (const auto parent = defaults.tracks.find(key); parent != defaults.tracks.end()) {
            output = parent->second;
        }
        if (const auto parent_sf = defaults.track_soundfonts.find(key); parent_sf != defaults.track_soundfonts.end()) {
            sf = parent_sf->second;
        }
        if (excerpt) {
            // Linked parts inherit levels and soundfont overrides but own their track switches.
            output.mute = track.chord_symbols;
            output.solo = false;
            if (const auto found = excerpt->tracks.find(key); found != excerpt->tracks.end()) apply_levels(output, found->second);
            if (const auto found_sf = excerpt->track_soundfonts.find(key); found_sf != excerpt->track_soundfonts.end()) {
                if (found_sf->second.empty())
                    sf.reset();
                else
                    sf = found_sf->second;
            }
        }
        mix.tracks.push_back(output);
        mix.track_soundfonts.push_back(loia::move(sf));
    }
    return mix;
}

} // namespace engrave::runtime
