// Native score audio helpers shared by the host and the worker.
//
// Track identity is the score's InstrumentTrackId; the actual rendering lives
// in MuseScore 4's audio engine (engine_audio.cpp) and only runs in a worker
// process. This file keeps the deterministic track description and the MSCZ
// audiosettings.json default mix.

#include "score_audio.h"

#include <stdexcept>
#include <string>

#include <loia/algo.h>
#include <loia/json.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/dom/instrument.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/playback/playbackwalk.h"
#include "global/flatset.h"
#include "global/io/byteview.h"
#include "global/serialization/zipreader.h"

namespace music {
namespace {

using mu::engraving::Instrument;
using mu::engraving::InstrumentTrackId;
using mu::engraving::Part;
using mu::engraving::Score;

// audiosettings.json is tiny; reject pathological archives before parsing.
constexpr loia::usize max_audio_settings_bytes = 1024 * 1024;
constexpr loia::usize max_audio_settings_tracks = 4096;

void apply_settings_output(AudioOutputParams &output, loia::JsonRef settings) {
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
    if (const auto mute = state["mute"].try_bool(); mute.has_value()) output.muted = *mute;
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
        throw std::invalid_argument("score_audio: score must not be null");
    }

    loia::Vec<ScoreAudioTrackInfo> result;
    loia::usize part_index = 0;
    for (const Part *part : score->parts()) {
        if (!part) {
            ++part_index;
            continue;
        }

        // Part::instrumentTrackIdList() dereferences every instrument, so
        // dedupe here after skipping malformed entries. The order matches the
        // engine's iteration by first instrument tick.
        muse::FlatSet<muse::String> seen_instruments;
        for ([[maybe_unused]] const auto &[tick, instrument] : part->instruments()) {
            if (!instrument) {
                continue;
            }
            const InstrumentTrackId id{part->id(), instrument->id()};
            if (!id.is_valid() || !seen_instruments.insert(id.instrument_id).second) {
                continue;
            }

            ScoreAudioTrackInfo info;
            info.id = id;
            info.part_id = loia::String(part->id().to_std_string());
            info.instrument_id = id.instrument_id.to_loia_string();
            info.part_name = part->part_name().to_loia_string();
            info.instrument_name = instrument->track_name().to_loia_string();
            info.chord_symbols = false;
            info.part_index = part_index;
            result.push_back(loia::move(info));
        }

        if (part->has_chord_symbol()) {
            ScoreAudioTrackInfo info;
            info.id = mu::engraving::playback_chord_symbols_track_id(part->id());
            info.part_id = loia::String(part->id().to_std_string());
            info.instrument_id = info.id.instrument_id.to_loia_string();
            info.part_name = part->part_name().to_loia_string();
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

const muse::ZipReader::FileInfo *find_zip_entry(loia::Span<const muse::ZipReader::FileInfo> entries, loia::StrView name) {
    for (const auto &entry : entries) {
        if (loia::StrView(entry.file_path.to_std_string()) == name) {
            return &entry;
        }
    }
    return nullptr;
}

loia::Optional<loia::Json> read_audio_settings(muse::ZipReader &zip, loia::Span<const muse::ZipReader::FileInfo> entries,
                                               loia::StrView file_path) {
    const auto *entry = find_zip_entry(entries, file_path);
    if (!entry || entry->size > max_audio_settings_bytes) return loia::nullopt;

    const muse::ByteArray bytes = zip.file_data(std::string(file_path.data(), file_path.size()));
    if (zip.has_error() || bytes.empty() || bytes.size() > max_audio_settings_bytes) return loia::nullopt;
    const loia::StrView text(bytes.const_char(), bytes.size());
    auto settings = loia::parse_json(text, {.max_depth = 64});
    if (!settings || !settings->is_object()) return loia::nullopt;
    return loia::move(*settings);
}

} // namespace

ScoreAudioMixDefaults score_audio_mix_defaults(loia::StrView mscz_bytes) {
    ScoreAudioMixDefaults result;
    if (mscz_bytes.size() < 4) return result;
    try {
        muse::io::ByteView buffer(loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(mscz_bytes.data()), mscz_bytes.size()));
        if (!buffer.open(muse::io::IODevice::READ_ONLY)) return result;
        muse::ZipReader zip(&buffer);
        if (zip.has_error()) return result;

        const auto file_infos = zip.file_info_list();
        if (file_infos.empty() || file_infos.size() > 4096) return result;

        if (const auto settings = read_audio_settings(zip, file_infos, "audiosettings.json")) {
            apply_settings_output(result.master, (*settings)["master"]);
            for_each_track(*settings, [&](auto key, loia::JsonRef track) {
                AudioOutputParams output;
                apply_settings_output(output, track["out"]);
                apply_solo_mute(output, track["soloMuteState"]);
                result.tracks.emplace(loia::move(key), output);
            });
        }

        loia::Vec<loia::String> excerpt_names;
        for (const auto &entry : file_infos) {
            const loia::String path(entry.file_path.to_std_string());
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
            const loia::String path(entry.file_path.to_std_string());
            if (path.starts_with("Excerpts/") && path.ends_with("/audiosettings.json")) {
                loia::String name = path.substr(9, path.size() - 9 - 18);
                if (!name.empty() && loia::find(excerpt_names.begin(), excerpt_names.end(), name) == excerpt_names.end()) {
                    excerpt_names.push_back(loia::move(name));
                }
            }
        }

        result.excerpt_tracks_by_index.resize(excerpt_names.size());
        for (loia::usize i = 0; i < excerpt_names.size(); ++i) {
            const loia::String &name = excerpt_names[i];
            const loia::String file_path = "Excerpts/" + name + "/audiosettings.json";
            const auto settings = read_audio_settings(zip, file_infos, file_path);
            if (!settings) continue;
            const auto *tracks_arr = (*settings)["tracks"].try_array();
            if (!tracks_arr || tracks_arr->size() > max_audio_settings_tracks) continue;

            TrackSoloMuteMap solo_mute_map;
            for_each_track(*settings, [&](auto key, loia::JsonRef track) {
                TrackSoloMute state;
                apply_solo_mute(state, track["soloMuteState"]);
                solo_mute_map.emplace(loia::move(key), state);
            });
            result.excerpt_tracks_by_index[i] = solo_mute_map;
            result.excerpt_tracks_by_name[name] = loia::move(solo_mute_map);
        }
    } catch (...) {
        // A damaged archive or unexpected JSON shape is not a score-open error.
        return {};
    }
    return result;
}

AudioMix score_audio_default_mix(const ScoreAudioMixDefaults &defaults, loia::Span<const ScoreAudioTrackInfo> tracks, int excerpt_id,
                                 loia::StrView excerpt_name) {
    const TrackSoloMuteMap *excerpt_solo_mute = excerpt_id >= 0 ? defaults.get_excerpt_map(excerpt_id, excerpt_name) : nullptr;

    AudioMix mix;
    mix.master = defaults.master;
    mix.tracks.reserve(tracks.size());
    for (loia::usize index = 0; index < tracks.size(); ++index) {
        const ScoreAudioTrackInfo &track = tracks[index];
        AudioOutputParams output;
        const TrackIdentityKey key{track.part_id, track.instrument_id};
        if (const auto found = defaults.tracks.find(key); found != defaults.tracks.end()) {
            output.volume_db = found->second.volume_db;
            output.balance = found->second.balance;
            if (excerpt_id < 0) {
                output.solo = found->second.solo;
                output.muted = found->second.muted;
            }
        }
        if (excerpt_id >= 0) {
            // An excerpt file owns its solo/mute state; without one the track
            // is neither soloed nor muted.
            if (excerpt_solo_mute) {
                const auto found = excerpt_solo_mute->find(key);
                if (found != excerpt_solo_mute->end()) {
                    output.solo = found->second.solo;
                    output.muted = found->second.muted;
                }
            }
        }
        mix.tracks.push_back(AudioTrackParams{static_cast<loia::i64>(index), output});
    }

    derive_force_mute(mix);
    for (loia::usize index = 0; index < tracks.size(); ++index) {
        if (tracks[index].chord_symbols) {
            mix.tracks[index].output.muted = true;
            mix.tracks[index].output.force_mute = true;
        }
    }
    return mix;
}

} // namespace music
