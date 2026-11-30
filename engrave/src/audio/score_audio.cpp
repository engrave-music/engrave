// Native score audio helpers shared by the host and the worker.
//
// Track identity is the score's InstrumentTrackId; the actual rendering lives
// in MuseScore 4's audio engine (engine_audio.cpp) and only runs in a worker
// process. This file keeps the deterministic track description and the MSCZ
// audiosettings.json default mix.

#include "score_audio.h"

#include <stdexcept>
#include <string>
#include <vector>

#include <base/algo.h>
#include <base/optional.h>
#include <base/span.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>
#include <base/vec.h>

#include "engraving/dom/instrument.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/playback/playbackwalk.h"
#include "global/flatset.h"
#include "global/io/byteview.h"
#include "global/serialization/json_fields.h"
#include "global/serialization/zipreader.h"

namespace music {
namespace {

using mu::engraving::Instrument;
using mu::engraving::InstrumentTrackId;
using mu::engraving::Part;
using mu::engraving::Score;

// audiosettings.json is tiny; reject pathological archives before parsing.
constexpr base::usize max_audio_settings_bytes = 1024 * 1024;
constexpr base::usize max_audio_settings_tracks = 4096;

namespace json = muse::json;

void apply_settings_output(AudioOutputParams &output, const glz::generic &settings) {
    if (const auto *volume = json::member(settings, "volumeDb").get_if<double>(); volume && *volume >= -120.0 && *volume <= 24.0) {
        output.volume_db = *volume;
    }
    if (const auto *balance = json::member(settings, "balance").get_if<double>(); balance && *balance >= -1.0 && *balance <= 1.0) {
        output.balance = *balance;
    }
}

template <class Output>
void apply_solo_mute(Output &output, const glz::generic &state) {
    if (const auto *solo = json::member(state, "solo").get_if<bool>()) output.solo = *solo;
    if (const auto *mute = json::member(state, "mute").get_if<bool>()) output.muted = *mute;
}

template <class Fn>
void for_each_track(const glz::generic &settings, Fn apply) {
    const auto &tracks = json::array(json::member(settings, "tracks"));
    if (tracks.size() > max_audio_settings_tracks) return;
    for (const auto &track : tracks) {
        const auto *part = json::member(track, "partId").get_if<std::string>();
        const auto *instrument = json::member(track, "instrumentId").get_if<std::string>();
        if (part && instrument) apply(TrackIdentityKey{base::String(*part), base::String(*instrument)}, track);
    }
}

} // namespace

base::Vec<ScoreAudioTrackInfo> score_audio_track_info(Score *score) {
    if (!score) {
        throw std::invalid_argument("score_audio: score must not be null");
    }

    base::Vec<ScoreAudioTrackInfo> result;
    base::usize part_index = 0;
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
            info.part_id = base::String(part->id().to_std_string());
            info.instrument_id = base::String(id.instrument_id.to_std_string());
            info.part_name = base::String(part->part_name().to_std_string());
            info.instrument_name = base::String(instrument->track_name().to_std_string());
            info.chord_symbols = false;
            info.part_index = part_index;
            result.push_back(base::move(info));
        }

        if (part->has_chord_symbol()) {
            ScoreAudioTrackInfo info;
            info.id = mu::engraving::playback_chord_symbols_track_id(part->id());
            info.part_id = base::String(part->id().to_std_string());
            info.instrument_id = base::String(info.id.instrument_id.to_std_string());
            info.part_name = base::String(part->part_name().to_std_string());
            // Mirror PlaybackController's mixer title for the pseudo track.
            info.instrument_name = "Chords." + info.part_name;
            info.chord_symbols = true;
            info.part_index = part_index;
            result.push_back(base::move(info));
        }

        ++part_index;
    }

    return result;
}

bool json_nesting_ok(base::StrView text, base::usize max_depth = 64) {
    base::usize depth = 0;
    bool in_string = false;
    bool escape = false;
    for (char c : text) {
        if (escape) {
            escape = false;
            continue;
        }
        if (in_string) {
            if (c == '\\') {
                escape = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            ++depth;
            if (depth > max_depth) return false;
        } else if (c == '}' || c == ']') {
            if (depth > 0) {
                --depth;
            }
        }
    }
    return true;
}

namespace {

const muse::ZipReader::FileInfo *find_zip_entry(const std::vector<muse::ZipReader::FileInfo> &entries, base::StrView name) {
    for (const auto &entry : entries) {
        if (base::StrView(entry.file_path.to_std_string()) == name) {
            return &entry;
        }
    }
    return nullptr;
}

base::Optional<glz::generic> read_audio_settings(muse::ZipReader &zip, const std::vector<muse::ZipReader::FileInfo> &entries,
                                                 base::StrView file_path) {
    const auto *entry = find_zip_entry(entries, file_path);
    if (!entry || entry->size > max_audio_settings_bytes) return base::nullopt;

    const muse::ByteArray bytes = zip.file_data(std::string(file_path.data(), file_path.size()));
    if (zip.has_error() || bytes.empty() || bytes.size() > max_audio_settings_bytes) return base::nullopt;
    const auto text = json::text(bytes);
    if (!json_nesting_ok(text)) return base::nullopt;

    auto settings = glz::read_json<glz::generic>(text);
    if (!settings || !settings->is_object()) return base::nullopt;
    return base::move(*settings);
}

} // namespace

ScoreAudioMixDefaults score_audio_mix_defaults(base::StrView mscz_bytes) {
    ScoreAudioMixDefaults result;
    if (mscz_bytes.size() < 4) return result;
    try {
        muse::io::ByteView buffer(base::Span<const base::u8>(reinterpret_cast<const base::u8 *>(mscz_bytes.data()), mscz_bytes.size()));
        if (!buffer.open(muse::io::IODevice::READ_ONLY)) return result;
        muse::ZipReader zip(&buffer);
        if (zip.has_error()) return result;

        const auto file_infos = zip.file_info_list();
        if (file_infos.empty() || file_infos.size() > 4096) return result;

        if (const auto settings = read_audio_settings(zip, file_infos, "audiosettings.json")) {
            apply_settings_output(result.master, json::member(*settings, "master"));
            for_each_track(*settings, [&](auto key, const glz::generic &track) {
                AudioOutputParams output;
                apply_settings_output(output, json::member(track, "out"));
                apply_solo_mute(output, json::member(track, "soloMuteState"));
                result.tracks.emplace(base::move(key), output);
            });
        }

        base::Vec<base::String> excerpt_names;
        for (const auto &entry : file_infos) {
            const base::String path(entry.file_path.to_std_string());
            if (path.starts_with("Excerpts/") && (path.ends_with(".mscx") || path.ends_with(".MSCX"))) {
                const base::usize slash = path.find('/', 9);
                if (slash != base::String::npos) {
                    base::String name = path.substr(9, slash - 9);
                    if (!name.empty() && base::find(excerpt_names.begin(), excerpt_names.end(), name) == excerpt_names.end()) {
                        excerpt_names.push_back(base::move(name));
                    }
                }
            }
        }
        for (const auto &entry : file_infos) {
            const base::String path(entry.file_path.to_std_string());
            if (path.starts_with("Excerpts/") && path.ends_with("/audiosettings.json")) {
                base::String name = path.substr(9, path.size() - 9 - 18);
                if (!name.empty() && base::find(excerpt_names.begin(), excerpt_names.end(), name) == excerpt_names.end()) {
                    excerpt_names.push_back(base::move(name));
                }
            }
        }

        result.excerpt_tracks_by_index.resize(excerpt_names.size());
        for (base::usize i = 0; i < excerpt_names.size(); ++i) {
            const base::String &name = excerpt_names[i];
            const base::String file_path = "Excerpts/" + name + "/audiosettings.json";
            const auto settings = read_audio_settings(zip, file_infos, file_path);
            if (!settings) continue;
            const auto *tracks = json::member(*settings, "tracks").get_if<glz::generic::array_t>();
            if (!tracks || tracks->size() > max_audio_settings_tracks) continue;

            TrackSoloMuteMap solo_mute_map;
            for_each_track(*settings, [&](auto key, const glz::generic &track) {
                TrackSoloMute state;
                apply_solo_mute(state, json::member(track, "soloMuteState"));
                solo_mute_map.emplace(base::move(key), state);
            });
            result.excerpt_tracks_by_index[i] = solo_mute_map;
            result.excerpt_tracks_by_name[name] = base::move(solo_mute_map);
        }
    } catch (...) {
        // A damaged archive or unexpected JSON shape is not a score-open error.
        return {};
    }
    return result;
}

AudioMix score_audio_default_mix(const ScoreAudioMixDefaults &defaults, base::Span<const ScoreAudioTrackInfo> tracks, int excerpt_id,
                                 base::StrView excerpt_name) {
    const TrackSoloMuteMap *excerpt_solo_mute = excerpt_id >= 0 ? defaults.get_excerpt_map(excerpt_id, excerpt_name) : nullptr;

    AudioMix mix;
    mix.master = defaults.master;
    mix.tracks.reserve(tracks.size());
    for (base::usize index = 0; index < tracks.size(); ++index) {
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
        mix.tracks.push_back(AudioTrackParams{static_cast<base::i64>(index), output});
    }

    derive_force_mute(mix);
    for (base::usize index = 0; index < tracks.size(); ++index) {
        if (tracks[index].chord_symbols) {
            mix.tracks[index].output.muted = true;
            mix.tracks[index].output.force_mute = true;
        }
    }
    return mix;
}

} // namespace music
