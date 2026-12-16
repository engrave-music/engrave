/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

module;

#include "engrave/base/macros/global.h"

module engrave.io.midi;

import loia;
import engrave.base;
import engrave.mpe;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.playback;

using namespace engrave::score;

namespace engrave::io::midi {
namespace {

constexpr int k_pitch_bend_center = 8192;
constexpr int k_pitch_bend_max = 16383;
constexpr double k_pitch_bend_range_rpn_semitones = 12.0;
constexpr double k_pitch_bend_range_default_semitones = 2.0;
constexpr engrave::base::mpe::timestamp_t k_dynamic_step_us = 30000;

bool check_budget(loia::u64 bytes = 0) {
    if (auto *budget = engrave::base::io::active_write_budget) {
        return bytes ? budget->charge(bytes) : budget->poll();
    }
    return true;
}

bool is_bend_articulation(engrave::base::mpe::ArticulationType type) {
    using AT = engrave::base::mpe::ArticulationType;
    switch (type) {
        case AT::BRASS_BEND:
        case AT::MULTIBEND:
        case AT::SLIDE_OUT_UP:
        case AT::CONTINUOUS_GLISSANDO:
        case AT::FALL:
        case AT::QUICK_FALL:
        case AT::DOIT:
        case AT::PLOP:
        case AT::SCOOP:
        case AT::SLIDE_OUT_DOWN:
        case AT::SLIDE_IN_ABOVE:
        case AT::SLIDE_IN_BELOW: return true;
        default: return false;
    }
}

int expression_level(engrave::base::mpe::dynamic_level_t dynamic_level) {
    using namespace engrave::base::mpe;
    static constexpr dynamic_level_t k_min_level = dynamic_level_from_type(engrave::base::mpe::DynamicType::PPP);
    static constexpr dynamic_level_t k_max_level = dynamic_level_from_type(engrave::base::mpe::DynamicType::FFF);
    static constexpr int k_min_volume = 16;
    static constexpr int k_max_volume = 127;
    static constexpr int k_volume_step = 16;

    if (dynamic_level <= k_min_level) return k_min_volume;
    if (dynamic_level >= k_max_level) return k_max_volume;

    float step_count = static_cast<float>(dynamic_level - k_min_level) / static_cast<float>(dynamic_level_step);
    if (dynamic_level == dynamic_level_from_type(engrave::base::mpe::DynamicType::NATURAL)) {
        step_count -= 0.5f;
    }
    const int result = static_cast<int>(loia::lround(k_min_volume + step_count * k_volume_step));
    return loia::clamp(result, k_min_volume, k_max_volume);
}

int note_velocity(const engrave::base::mpe::NoteRecord &note, loia::Span<const engrave::base::mpe::CurvePoint> expression_curve,
                  bool supports_single_note_dynamics) {
    if (note.velocity_override.has_value()) {
        return loia::clamp(static_cast<int>(loia::lround(*note.velocity_override * 127.0f)), 1, 127);
    }
    if (supports_single_note_dynamics) {
        const float fraction = expression_curve.empty() ? 0.5f : engrave::base::mpe::velocity_fraction(expression_curve);
        return loia::clamp(static_cast<int>(loia::lround(fraction * 127.0f * note.velocity_scale)), 1, 127);
    }
    const engrave::base::mpe::dynamic_level_t level =
        expression_curve.empty() ? note.nominal_dynamic_level : engrave::base::mpe::max_amplitude_level(expression_curve);
    return loia::clamp(static_cast<int>(loia::lround(expression_level(level) * note.velocity_scale)), 1, 127);
}

loia::u8 note_pitch_index(engrave::base::mpe::pitch_level_t pitch_level) {
    const float steps = engrave::base::mpe::zero_pitch_level_midi_equivalent +
                        static_cast<float>(pitch_level) / static_cast<float>(engrave::base::mpe::pitch_level_step);
    return static_cast<loia::u8>(loia::clamp(loia::floor(steps + 0.5f), 0.0f, 127.0f));
}

double note_tuning_semitones(engrave::base::mpe::pitch_level_t pitch_level, loia::u8 midi_pitch) {
    const int semitones = static_cast<int>(midi_pitch) - engrave::base::mpe::zero_pitch_level_midi_equivalent;
    const engrave::base::mpe::pitch_level_t delta = pitch_level - semitones * engrave::base::mpe::pitch_level_step;
    return static_cast<double>(delta) / static_cast<double>(engrave::base::mpe::pitch_level_step);
}

int pitch_bend_from_semitones(double semitones, double range_semitones) {
    const long offset = loia::lround(semitones * (static_cast<double>(k_pitch_bend_center) / range_semitones));
    return loia::clamp(k_pitch_bend_center + static_cast<int>(offset), 0, k_pitch_bend_max);
}

int pitch_bend_from_level(engrave::base::mpe::pitch_level_t pitch_level, double range_semitones) {
    const double semitones = static_cast<double>(pitch_level) / static_cast<double>(engrave::base::mpe::pitch_level_step);
    return pitch_bend_from_semitones(semitones, range_semitones);
}

MidiEvent make_pitch_bend(loia::u8 channel, int value) {
    return MidiEvent(ME_PITCHBEND, channel, static_cast<loia::u8>(value & 0x7f), static_cast<loia::u8>((value >> 7) & 0x7f));
}

// MIDI files cannot hold a zero-tick pause, so caesura/fermata pauses from
// TempoTimeline are expanded into extra measure-aligned ticks with temporary
// tempo events, keeping barlines aligned and mapping MPE timestamps to SMF ticks.
struct MidiTimeMap {
    struct PauseEntry {
        int utick = 0;
        double start_nominal_secs = 0.0;
        int offset_before = 0;
        int offset_after = 0;
    };

    const TempoTimeline &timeline;
    loia::Vec<PauseEntry> pauses;
    loia::BTreeMap<int, double> tempo_events;
    bool ok = true;

    MidiTimeMap(const MasterScore *master, const TempoTimeline &tl, bool expand_repeats) : timeline(tl) {
        const TimeSigMap *sigmap = master->sigmap();
        const RepeatList &repeats = master->repeat_list(expand_repeats);
        int cumulative_offset = 0;

        for (const TempoTimePoint &point : timeline.points()) {
            if (!check_budget(sizeof(PauseEntry))) {
                ok = false;
                return;
            }
            if (point.pause <= 0.0) {
                tempo_events[point.utick + cumulative_offset] = point.bps;
                continue;
            }

            const int written_tick = repeats.utick2tick(point.utick);
            const Fraction ts(sigmap->timesig(written_tick).timesig());
            const double quarters_per_measure = (4.0 * ts.numerator()) / ts.denominator();
            const int pause_ticks = static_cast<int>(quarters_per_measure * Constants::division);
            const int offset_before = cumulative_offset;
            const int offset_after = cumulative_offset + pause_ticks;

            tempo_events[point.utick + offset_before] = quarters_per_measure / point.pause;
            pauses.push_back(PauseEntry{point.utick, point.time - point.pause, offset_before, offset_after});
            cumulative_offset = offset_after;
            tempo_events[point.utick + offset_after] = point.bps;
        }
    }

    int offset_at_utick(int utick) const {
        if (pauses.empty()) return 0;
        const auto it =
            loia::upper_bound(pauses.begin(), pauses.end(), utick, [](int t, const PauseEntry &entry) noexcept { return t < entry.utick; });
        return it == pauses.begin() ? 0 : (it - 1)->offset_after;
    }

    int utick_to_smf(int utick) const { return loia::max(0, utick + offset_at_utick(utick)); }

    int timestamp_to_smf(engrave::base::mpe::timestamp_t us, bool prefer_before_pause = false) const {
        const double secs = static_cast<double>(us) / 1'000'000.0;
        const int utick = timeline.utime2utick(secs);
        if (pauses.empty()) return loia::max(0, utick);

        if (prefer_before_pause) {
            const double nominal_secs = secs * timeline.tempo_multiplier().val;
            const auto it = loia::lower_bound(pauses.begin(), pauses.end(), utick,
                                              [](const PauseEntry &entry, int t) noexcept { return entry.utick < t; });
            if (it != pauses.end() && it->utick == utick && nominal_secs <= it->start_nominal_secs + 1e-6) {
                return loia::max(0, utick + it->offset_before);
            }
        }
        return utick_to_smf(utick);
    }
};

// Priority ensures canonical SMF ordering at equal ticks:
// meta/setup -> note-off -> bend center reset -> dynamic channel setup -> controllers/active bend -> note-on.
enum struct EventOrder : loia::u8 {
    META_OR_SETUP = 0,
    NOTE_OFF = 1,
    BEND_RESET = 2,
    DYN_SETUP = 3,
    CONTROL = 4,
    NOTE_ON = 5,
};

struct PendingEvent {
    int tick = 0;
    EventOrder order = EventOrder::CONTROL;
    MidiEvent event;
    bool discard = false;
};

struct BendPoint {
    int tick = 0;
    int value = k_pitch_bend_center;
};

struct LoweredNote {
    loia::usize track_idx = 0;
    int port = 0;
    loia::u8 base_channel = 0;
    loia::u8 assigned_channel = 0;
    const InstrChannel *instr_channel = nullptr;
    loia::u8 midi_pitch = 0;
    loia::u8 velocity = 0;
    int start_tick = 0;
    int end_tick = 0;
    int bend_end_tick = 0;
    bool has_start = false;
    bool has_end = false;
    bool has_non_center_bend = false;
    bool use_snd = false;
    engrave::base::mpe::timestamp_t actual_timestamp = 0;
    engrave::base::mpe::duration_t actual_duration = 0;
    loia::Span<const engrave::base::mpe::DynamicPoint> dynamic_curve;
    loia::Vec<BendPoint> bend_points;
    loia::Optional<int> bend_reset_tick;
};

const InstrChannel *resolve_track_channel(const MasterScore *master, const Instrument *instr,
                                          loia::Span<const engrave::base::mpe::ArticulationRecord> articulations) {
    if (!instr || instr->channel().empty()) return nullptr;
    auto find_named = [&](const char *name) -> const InstrChannel * {
        for (const InstrChannel *ch : instr->channel()) {
            if (ch && ch->name() == name) {
                return master->playback_channel(ch);
            }
        }
        return nullptr;
    };
    for (const engrave::base::mpe::ArticulationRecord &art : articulations) {
        using AT = engrave::base::mpe::ArticulationType;
        if (art.type == AT::PIZZICATO || art.type == AT::SNAP_PIZZICATO) {
            if (const InstrChannel *ch = find_named("pizzicato")) return ch;
        } else if (art.type == AT::MUTE) {
            if (const InstrChannel *ch = find_named("mute")) return ch;
        } else if (art.type == AT::PALM_MUTE) {
            if (const InstrChannel *ch = find_named(InstrChannel::palm_mute_name)) return ch;
        }
    }
    return master->playback_channel(instr->channel(0));
}

// Reconcile overlapping same-pitch notes across all tracks sharing (port, channel, pitch)
// so an earlier note's release never cuts off a later sounding unison prematurely.
bool reconcile_unisons(const loia::Vec<MidiTrack> &tracks, loia::Vec<loia::Vec<PendingEvent>> &pending) {
    struct NoteRef {
        int tick = 0;
        EventOrder order = EventOrder::NOTE_OFF;
        loia::usize track_idx = 0;
        loia::usize event_idx = 0;
    };

    loia::Vec<NoteRef> refs;
    for (loia::usize ti = 0; ti < pending.size(); ++ti) {
        if (!check_budget()) return false;
        const auto &list = pending[ti];
        for (loia::usize ei = 0; ei < list.size(); ++ei) {
            if (!list[ei].discard && list[ei].event.type() == ME_NOTEON) {
                if (!check_budget(sizeof(NoteRef))) return false;
                refs.push_back(NoteRef{list[ei].tick, list[ei].order, ti, ei});
            }
        }
    }
    if (refs.empty()) return true;

    loia::sort(refs.begin(), refs.end(), [](const NoteRef &a, const NoteRef &b) noexcept {
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.order != b.order) return a.order < b.order;
        if (a.track_idx != b.track_idx) return a.track_idx < b.track_idx;
        return a.event_idx < b.event_idx;
    });

    struct UnisonKey {
        int port = 0;
        loia::u8 channel = 0;
        loia::u8 pitch = 0;

        bool operator<(const UnisonKey &o) const noexcept {
            if (port != o.port) return port < o.port;
            if (channel != o.channel) return channel < o.channel;
            return pitch < o.pitch;
        }
    };

    struct UnisonState {
        loia::u32 active_count = 0;
        loia::usize active_track = 0;
        loia::usize active_event_idx = 0;
        int last_on_tick = -1;
    };

    loia::FlatMap<UnisonKey, UnisonState> states;
    loia::Vec<loia::Pair<loia::usize, PendingEvent>> additions;

    for (const NoteRef &ref : refs) {
        if (!check_budget()) return false;
        PendingEvent &pe = pending[ref.track_idx][ref.event_idx];
        const UnisonKey key{tracks[ref.track_idx].out_port(), pe.event.channel(), pe.event.pitch()};
        UnisonState &st = states[key];

        if (pe.event.velo() == 0) {
            if (st.active_count == 0 || --st.active_count > 0) {
                pe.discard = true;
            } else if (ref.track_idx != st.active_track) {
                // Hoist the final note-off onto the track that struck the active note.
                pe.discard = true;
                if (!check_budget(sizeof(loia::Pair<loia::usize, PendingEvent>))) return false;
                additions.emplace_back(st.active_track, PendingEvent{pe.tick, EventOrder::NOTE_OFF, pe.event, false});
            }
        } else {
            if (st.active_count > 0) {
                if (st.last_on_tick == pe.tick) {
                    // Simultaneous unison attack on the same (port, channel, pitch): keep the louder attack
                    // and hold until the longest note releases.
                    MidiEvent &active_ev = pending[st.active_track][st.active_event_idx].event;
                    if (pe.event.velo() > active_ev.velo()) {
                        active_ev.set_velo(pe.event.velo());
                    }
                    pe.discard = true;
                    ++st.active_count;
                } else {
                    // Staggered overlap: close the earlier note right before restriking.
                    if (!check_budget(sizeof(loia::Pair<loia::usize, PendingEvent>))) return false;
                    additions.emplace_back(st.active_track, PendingEvent{pe.tick, EventOrder::NOTE_OFF,
                                                                         MidiEvent(ME_NOTEON, key.channel, key.pitch, 0), false});
                    ++st.active_count;
                    st.active_track = ref.track_idx;
                    st.active_event_idx = ref.event_idx;
                    st.last_on_tick = pe.tick;
                }
            } else {
                st.active_count = 1;
                st.active_track = ref.track_idx;
                st.active_event_idx = ref.event_idx;
                st.last_on_tick = pe.tick;
            }
        }
    }

    for (auto &[track_idx, ev] : additions) {
        if (!check_budget(sizeof(PendingEvent))) return false;
        pending[track_idx].push_back(loia::move(ev));
    }
    return true;
}

} // namespace

bool ExportMidi::write(MidiIODevice *device, bool midi_expand_repeats, bool export_rp_ns) {
    if (!score_ || !device) return false;
    if (!check_budget()) return false;

    MasterScore *master = score_->master_score();
    if (!master) return false;

    const double pitch_bend_range_semitones = export_rp_ns ? k_pitch_bend_range_rpn_semitones : k_pitch_bend_range_default_semitones;

    midi_file_.set_division(Constants::division);
    midi_file_.set_format(1);
    loia::Vec<MidiTrack> &tracks = midi_file_.tracks();
    tracks.clear();
    tracks.resize(score_->nstaves());

    struct RestoreRepeats {
        MasterScore *master;
        bool expanded;

        ~RestoreRepeats() { master->set_expand_repeats(expanded); }
    } restore{master, master->expand_repeats()};

    // Ensure Staff::swing_map_ reflects any SystemText/StaffText swing markings loaded from MSCX.
    master->update_swing();

    const auto fail_store_limit = [] {
        if (auto *budget = engrave::base::io::active_write_budget) {
            budget->fail(engrave::base::io::WriteBudget::Failure::LIMIT);
        }
        return false;
    };

    // Build the flat repeat-expanded MPE store on the master score (excerpt staves
    // are linked to master staves, so building on master preserves primary staves).
    PlaybackScore playback;
    const auto release_playback = loia::make_defer([&] { loia::ignore = playback.release(); });
    {
        engrave::base::mpe::ArticulationProfileBundle profiles;
        profiles.repository = profiles_;
        PlaybackScoreBuilder builder{loia::move(profiles)};
        builder.play_repeats = midi_expand_repeats;
        builder.metronome_enabled = false;
        auto check_cb = [] { return !check_budget(); };
        auto charge_working = [](loia::u64 bytes) { return check_budget(bytes); };
        const loia::Optional<loia::FnRef<bool(loia::u64)>> charge_ref =
            engrave::base::io::active_write_budget ? loia::Optional<loia::FnRef<bool(loia::u64)>>(charge_working) : loia::nullopt;
        auto built = builder.build(master, loia::FnRef<bool()>(check_cb), charge_ref);
        if (!built) {
            if (built.error().kind == PlaybackBuildError::Kind::StoreLimit) {
                return fail_store_limit();
            }
            return false;
        }
        playback = loia::move(*built);
    }

    const TempoTimeline &timeline = master->tempo_timeline(midi_expand_repeats);
    const RepeatList &repeats = master->repeat_list(midi_expand_repeats);
    const MidiTimeMap time_map(master, timeline, midi_expand_repeats);
    if (!time_map.ok) return false;

    loia::Vec<loia::Vec<PendingEvent>> pending(tracks.size());
    const auto emit = [&](loia::usize track_idx, int tick, EventOrder order, MidiEvent ev) -> bool {
        if (!check_budget(sizeof(PendingEvent))) return false;
        pending[track_idx].push_back(PendingEvent{loia::max(0, tick), order, loia::move(ev), false});
        return true;
    };

    const auto emit_channel_setup = [&](loia::usize track_idx, int tick, EventOrder order, loia::u8 channel, const InstrChannel *ch,
                                        bool include_bank, bool reset_and_rpn) -> bool {
        if (reset_and_rpn) {
            if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_RESET_ALL_CTRL, 0))) return false;
            if (channel != 9 && export_rp_ns) {
                if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_LRPN, 0))) return false;
                if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_HRPN, 0))) return false;
                if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_HDATA, 12))) return false;
                if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_LRPN, 127))) return false;
                if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_HRPN, 127))) return false;
            }
        }
        if (!ch) return true;
        if (include_bank && ch->bank() != 0) {
            if (!emit(track_idx, tick, order,
                      MidiEvent(ME_CONTROLLER, channel, CTRL_HBANK, static_cast<loia::u8>((ch->bank() >> 7) & 0x7f))))
                return false;
            if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_LBANK, static_cast<loia::u8>(ch->bank() & 0x7f))))
                return false;
        }
        if (ch->program() != -1) {
            if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_PROGRAM, static_cast<loia::u8>(ch->program()))))
                return false;
        }
        if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_VOLUME, static_cast<loia::u8>(ch->volume()))))
            return false;
        if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_PANPOT, static_cast<loia::u8>(ch->pan())))) return false;
        if (!emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_REVERB_SEND, static_cast<loia::u8>(ch->reverb()))))
            return false;
        return emit(track_idx, tick, order, MidiEvent(ME_CONTROLLER, channel, CTRL_CHORUS_SEND, static_cast<loia::u8>(ch->chorus())));
    };

    // Map master staff indices to this score's staff indices (filters excerpts cleanly).
    loia::FlatMap<ID, staff_idx_t> master_staff_by_id;
    for (const Staff *st : master->staves()) {
        if (st) master_staff_by_id.emplace(st->id(), st->idx());
    }
    loia::FlatMap<staff_idx_t, staff_idx_t> master_to_local_staff;
    for (staff_idx_t local_idx = 0; local_idx < score_->nstaves(); ++local_idx) {
        const Staff *st = score_->staff(local_idx);
        if (!st) continue;
        if (const auto it = master_staff_by_id.find(st->id()); it != master_staff_by_id.end()) {
            master_to_local_staff.emplace(it->second, local_idx);
        }
    }

    // Reserve all statically mapped channels per MIDI port so dynamic bend channels never collide with them.
    loia::FlatMap<int, loia::u16> static_port_channels;
    for (const Part *part : master->parts()) {
        if (!part) continue;
        for (const auto &pair : part->instruments()) {
            for (const InstrChannel *instr_chan : pair.second->channel()) {
                const InstrChannel *ch = master->playback_channel(instr_chan);
                if (!ch) continue;
                const int ch_port = master->midi_port(ch->channel());
                const loia::u8 channel = static_cast<loia::u8>(master->midi_channel(ch->channel()) & 0x0f);
                static_port_channels[ch_port] |= static_cast<loia::u16>(1u << channel);
            }
        }
    }

    loia::FlatSet<loia::Pair<loia::usize, loia::u8>> configured_track_channels;
    loia::FlatMap<loia::Pair<staff_idx_t, int>, loia::usize> overflow_port_tracks;

    const auto resolve_target_track = [&](staff_idx_t local_staff, int port, loia::u8 channel,
                                          const InstrChannel *ch) -> loia::Optional<loia::usize> {
        if (tracks[local_staff].out_port() == port) {
            return local_staff;
        }
        const auto key = loia::Pair<staff_idx_t, int>{local_staff, port};
        auto it = overflow_port_tracks.find(key);
        loia::usize target_idx = 0;
        if (it == overflow_port_tracks.end()) {
            if (!check_budget(sizeof(MidiTrack) + sizeof(loia::Vec<PendingEvent>))) return loia::nullopt;
            target_idx = tracks.size();
            tracks.emplace_back();
            pending.emplace_back();
            tracks[target_idx].set_out_port(port);
            tracks[target_idx].set_out_channel(channel);
            overflow_port_tracks.emplace(key, target_idx);

            const Staff *staff = score_->staff(local_staff);
            if (staff) {
                const loia::String part_name = staff->part_name();
                const auto *raw = reinterpret_cast<const unsigned char *>(part_name.c_str());
                const loia::usize len = part_name.size() + 1;
                loia::Vec<unsigned char> data(raw, raw + len);
                MidiEvent name_ev;
                name_ev.set_type(ME_META);
                name_ev.set_meta_type(META_TRACK_NAME);
                name_ev.set_e_data(loia::move(data));
                name_ev.set_len(static_cast<int>(len));
                if (!emit(target_idx, 0, EventOrder::META_OR_SETUP, loia::move(name_ev))) return loia::nullopt;
            }
            if (port >= 0 && port <= 127) {
                MidiEvent port_ev;
                port_ev.set_type(ME_META);
                port_ev.set_meta_type(META_PORT_CHANGE);
                port_ev.set_len(1);
                port_ev.set_e_data(loia::Vec<unsigned char>::of(static_cast<unsigned char>(port)));
                if (!emit(target_idx, 0, EventOrder::META_OR_SETUP, loia::move(port_ev))) return loia::nullopt;
            }
        } else {
            target_idx = it->second;
        }
        if (ch && configured_track_channels.emplace(target_idx, channel).second) {
            if (!emit_channel_setup(target_idx, 0, EventOrder::META_OR_SETUP, channel, ch, /*include_bank=*/ch->bank() != 0,
                                    /*reset_and_rpn=*/true)) {
                return loia::nullopt;
            }
        }
        return target_idx;
    };

    // Track metadata, key signatures, time signatures, tempo map, port/channel setup, lyrics, markers.
    if (!tracks.empty()) {
        for (staff_idx_t staff_idx = 0; staff_idx < score_->nstaves(); ++staff_idx) {
            if (!check_budget()) return false;
            Staff *staff = score_->staff(staff_idx);
            Part *part = staff->part();
            tracks[staff_idx].set_out_port(part->midi_port());
            tracks[staff_idx].set_out_channel(part->midi_channel());

            // Track name
            const loia::String part_name = staff->part_name();
            const auto *raw = reinterpret_cast<const unsigned char *>(part_name.c_str());
            const loia::usize len = part_name.size() + 1;
            loia::Vec<unsigned char> data(raw, raw + len);
            MidiEvent name_ev;
            name_ev.set_type(ME_META);
            name_ev.set_meta_type(META_TRACK_NAME);
            name_ev.set_e_data(loia::move(data));
            name_ev.set_len(static_cast<int>(len));
            if (!emit(staff_idx, 0, EventOrder::META_OR_SETUP, loia::move(name_ev))) return false;

            // Time signatures and tempo changes on Track 0
            if (staff_idx == 0) {
                const TimeSigMap *sigmap = master->sigmap();
                for (const RepeatSegment *rs : repeats) {
                    const int start_tick = rs->tick;
                    const int end_tick = rs->end_tick();
                    const int tick_offset = rs->utick - rs->tick;
                    for (auto is = sigmap->lower_bound(start_tick), es = sigmap->lower_bound(end_tick); is != es; ++is) {
                        const Fraction ts(is->second.timesig());
                        int denom_pow = 2;
                        switch (ts.denominator()) {
                            case 1: denom_pow = 0; break;
                            case 2: denom_pow = 1; break;
                            case 4: denom_pow = 2; break;
                            case 8: denom_pow = 3; break;
                            case 16: denom_pow = 4; break;
                            case 32: denom_pow = 5; break;
                            default: LOGD("ExportMidi: unknown time signature %s", ts.to_string().c_str()); break;
                        }
                        MidiEvent ts_ev;
                        ts_ev.set_type(ME_META);
                        ts_ev.set_meta_type(META_TIME_SIGNATURE);
                        ts_ev.set_len(4);
                        ts_ev.set_e_data(loia::Vec<unsigned char>::of(static_cast<unsigned char>(ts.numerator()),
                                                                      static_cast<unsigned char>(denom_pow), 24, 8));
                        if (!emit(0, time_map.utick_to_smf(is->first + tick_offset), EventOrder::META_OR_SETUP, loia::move(ts_ev)))
                            return false;
                    }
                }

                const BeatsPerSecond tempo_multiplier = timeline.tempo_multiplier();
                for (const auto &[tick, bps] : time_map.tempo_events) {
                    const double effective_bps = loia::max(bps * tempo_multiplier.val, 1e-6);
                    const int tempo = static_cast<int>(loia::lrint(1'000'000.0 / effective_bps));
                    MidiEvent tempo_ev;
                    tempo_ev.set_type(ME_META);
                    tempo_ev.set_meta_type(META_TEMPO);
                    tempo_ev.set_len(3);
                    tempo_ev.set_e_data(loia::Vec<unsigned char>::of(static_cast<unsigned char>(tempo >> 16),
                                                                     static_cast<unsigned char>(tempo >> 8),
                                                                     static_cast<unsigned char>(tempo)));
                    if (!emit(0, tick, EventOrder::META_OR_SETUP, loia::move(tempo_ev))) return false;
                }
            }

            // Key signatures
            KeyList *keys = staff->key_list();
            bool initial_key_sig_found = false;
            for (const RepeatSegment *rs : repeats) {
                const int start_tick = rs->tick;
                const int end_tick = start_tick + rs->len();
                const int tick_offset = rs->utick - rs->tick;
                for (auto ik = keys->lower_bound(start_tick), ek = keys->lower_bound(end_tick); ik != ek; ++ik) {
                    MidiEvent key_ev;
                    key_ev.set_type(ME_META);
                    key_ev.set_meta_type(META_KEY_SIGNATURE);
                    key_ev.set_len(2);
                    key_ev.set_e_data(loia::Vec<unsigned char>::of(static_cast<unsigned char>(ik->second.concert_key()), 0));
                    const int tick = ik->first + tick_offset;
                    if (!emit(staff_idx, time_map.utick_to_smf(tick), EventOrder::META_OR_SETUP, loia::move(key_ev))) return false;
                    if (tick == 0) initial_key_sig_found = true;
                }
            }
            if (!initial_key_sig_found) {
                MidiEvent key_ev;
                key_ev.set_type(ME_META);
                key_ev.set_meta_type(META_KEY_SIGNATURE);
                key_ev.set_len(2);
                key_ev.set_e_data(loia::Vec<unsigned char>::of(0, 0));
                if (!emit(staff_idx, 0, EventOrder::META_OR_SETUP, loia::move(key_ev))) return false;
            }

            // Top-staff channel setup for channels sharing this staff's MIDI port.
            if (staff->is_top()) {
                for (const auto &pair : part->instruments()) {
                    for (const InstrChannel *instr_chan : pair.second->channel()) {
                        const InstrChannel *ch = master->playback_channel(instr_chan);
                        if (!ch) continue;
                        if (master->midi_port(ch->channel()) != tracks[staff_idx].out_port()) continue;
                        const loia::u8 channel = static_cast<loia::u8>(master->midi_channel(ch->channel()) & 0x0f);
                        if (!configured_track_channels.emplace(staff_idx, channel).second) continue;
                        if (!emit_channel_setup(staff_idx, 0, EventOrder::META_OR_SETUP, channel, ch, /*include_bank=*/false,
                                                /*reset_and_rpn=*/true)) {
                            return false;
                        }
                    }
                }
            }

            if (tracks[staff_idx].out_port() >= 0 && tracks[staff_idx].out_port() <= 127) {
                MidiEvent port_ev;
                port_ev.set_type(ME_META);
                port_ev.set_meta_type(META_PORT_CHANGE);
                port_ev.set_len(1);
                port_ev.set_e_data(loia::Vec<unsigned char>::of(static_cast<unsigned char>(tracks[staff_idx].out_port())));
                if (!emit(staff_idx, 0, EventOrder::META_OR_SETUP, loia::move(port_ev))) return false;
            }

            // Lyrics (staff-scoped) and RehearsalMarks (Track 0)
            const track_idx_t start_track = staff2track(staff_idx);
            const track_idx_t end_track = staff2track(staff_idx + 1);
            for (const RepeatSegment *rs : repeats) {
                if (!check_budget()) return false;
                const int end_tick = rs->end_tick();
                const int tick_offset = rs->utick - rs->tick;

                // Measure pointers in RepeatSegment belong to master; walk this score's matching measures.
                Measure *first_m = score_->tick2measure(Fraction::from_ticks(rs->tick));
                if (!first_m) continue;

                for (Segment *seg = first_m->first(SegmentType::CHORD_REST); seg && seg->tick().ticks() < end_tick;
                     seg = seg->next1(SegmentType::CHORD_REST)) {
                    for (track_idx_t t = start_track; t < end_track; ++t) {
                        ChordRest *cr = to_chord_rest(seg->element(t));
                        if (!cr) continue;
                        for (const auto &lyric : cr->lyrics()) {
                            const LyricsSyllabic syllabic = lyric->syllabic();
                            loia::String lyric_text = lyric->plain_text();
                            if ((syllabic == LyricsSyllabic::SINGLE || syllabic == LyricsSyllabic::END) &&
                                (lyric_text.empty() || lyric_text.view().back() != ' ')) {
                                lyric_text += " ";
                            }
                            const auto *l_raw = reinterpret_cast<const unsigned char *>(lyric_text.c_str());
                            const loia::usize l_len = lyric_text.size() + 1;
                            loia::Vec<unsigned char> l_data(l_raw, l_raw + l_len);
                            MidiEvent l_ev;
                            l_ev.set_type(ME_META);
                            l_ev.set_meta_type(META_LYRIC);
                            l_ev.set_e_data(loia::move(l_data));
                            l_ev.set_len(static_cast<int>(l_len));
                            if (!emit(staff_idx, time_map.utick_to_smf(cr->tick().ticks() + tick_offset), EventOrder::META_OR_SETUP,
                                      loia::move(l_ev))) {
                                return false;
                            }
                        }
                    }
                }

                if (staff_idx == 0) {
                    for (Segment *seg = first_m->first(SegmentType::DURATION); seg && seg->tick().ticks() < end_tick;
                         seg = seg->next1(SegmentType::DURATION)) {
                        for (EngravingItem *e : seg->annotations()) {
                            if (!e->is_rehearsal_mark()) continue;
                            RehearsalMark *r = to_rehearsal_mark(e);
                            const loia::String r_text = r->plain_text();
                            const auto *r_raw = reinterpret_cast<const unsigned char *>(r_text.c_str());
                            const loia::usize r_len = r_text.size() + 1;
                            loia::Vec<unsigned char> r_data(r_raw, r_raw + r_len);
                            MidiEvent m_ev;
                            m_ev.set_type(ME_META);
                            m_ev.set_meta_type(META_MARKER);
                            m_ev.set_e_data(loia::move(r_data));
                            m_ev.set_len(static_cast<int>(r_len));
                            if (!emit(0, time_map.utick_to_smf(r->segment()->tick().ticks() + tick_offset), EventOrder::META_OR_SETUP,
                                      loia::move(m_ev))) {
                                return false;
                            }
                        }
                    }
                }
            }
        }
    }

    // Phase A: Lower MPE TrackEvents into notes, pedals, and expression curves (auxiliary Metronome & ChordSymbols muted by default).
    loia::Vec<LoweredNote> lowered_notes;
    for (const auto &[track_id, events] : playback.tracks) {
        if (!check_budget()) return false;
        if (track_id == playback_metronome_track_id() || is_playback_chord_symbols_track(track_id)) {
            continue;
        }
        if (events.notes.empty()) {
            continue;
        }

        const Part *part = master->part_by_id(track_id.part_id);
        if (!part) continue;
        const Instrument *instr = part->instrument_by_id(track_id.instrument_id);
        if (!instr) instr = part->instrument();
        if (!instr || instr->channel().empty()) continue;

        const bool use_snd = events.setup.supports_single_note_dynamics;

        loia::FlatMap<engrave::base::mpe::layer_idx_t, loia::Span<const engrave::base::mpe::DynamicPoint>> layer_curves;
        if (use_snd) {
            for (const engrave::base::mpe::DynamicLayer &layer : events.dynamic_layers) {
                const auto pts = events.layer_points(layer);
                if (!pts) return fail_store_limit();
                layer_curves.emplace(layer.layer, *pts);
            }
        }

        // Sort note indices by group_timestamp if not already ascending.
        const loia::usize total_notes = events.notes.size();
        bool ascending = true;
        for (loia::usize i = 1; i < total_notes; ++i) {
            if (events.notes[i].group_timestamp < events.notes[i - 1].group_timestamp) {
                ascending = false;
                break;
            }
        }
        loia::Vec<loia::usize> order;
        if (!ascending) {
            if (!check_budget(total_notes * sizeof(loia::usize))) return false;
            order.resize(total_notes);
            for (loia::usize i = 0; i < total_notes; ++i) order[i] = i;
            loia::stable_sort(order.begin(), order.end(), [&](loia::usize a, loia::usize b) noexcept {
                return events.notes[a].group_timestamp < events.notes[b].group_timestamp;
            });
        }

        // Deduplicate pedal CCs shared by notes in the same chord and merge sostenuto intervals.
        struct PedalKey {
            loia::usize track_idx = 0;
            loia::u8 channel = 0;
            int tick = 0;
            loia::u8 value = 0;

            bool operator<(const PedalKey &o) const noexcept {
                if (track_idx != o.track_idx) return track_idx < o.track_idx;
                if (channel != o.channel) return channel < o.channel;
                if (tick != o.tick) return tick < o.tick;
                return value < o.value;
            }
        };

        loia::FlatSet<PedalKey> emitted_sustain;

        struct SostenutoSpan {
            engrave::base::mpe::timestamp_t start = 0;
            engrave::base::mpe::duration_t duration = 0;
        };

        loia::FlatMap<loia::Pair<loia::usize, loia::u8>, loia::Vec<SostenutoSpan>> sostenuto_spans;
        loia::FlatMap<engrave::base::mpe::layer_idx_t, loia::FlatSet<loia::Pair<loia::usize, loia::u8>>> dynamic_layer_targets;

        for (loia::usize idx = 0; idx < total_notes; ++idx) {
            if (!check_budget()) return false;
            const engrave::base::mpe::NoteRecord &note = events.notes[ascending ? idx : order[idx]];
            const auto staff_it = master_to_local_staff.find(static_cast<staff_idx_t>(note.staff_layer));
            if (staff_it == master_to_local_staff.end()) {
                continue; // Excerpt excludes this staff.
            }
            const staff_idx_t local_staff = staff_it->second;
            const auto articulations_res = events.note_articulations(note);
            if (!articulations_res) return fail_store_limit();
            const auto pitch_curve_res = events.pitch_curve(note);
            if (!pitch_curve_res) return fail_store_limit();
            const auto expr_curve_res = events.expression_curve(note);
            if (!expr_curve_res) return fail_store_limit();
            const loia::Span<const engrave::base::mpe::ArticulationRecord> articulations = *articulations_res;
            const loia::Span<const engrave::base::mpe::CurvePoint> pitch_curve = *pitch_curve_res;
            const loia::Span<const engrave::base::mpe::CurvePoint> expr_curve = *expr_curve_res;

            const InstrChannel *ch = resolve_track_channel(master, instr, articulations);
            if (!ch) continue;
            const int port = master->midi_port(ch->channel());
            const loia::u8 channel = static_cast<loia::u8>(master->midi_channel(ch->channel()) & 0x0f);
            const auto target_track_opt = resolve_target_track(local_staff, port, channel, ch);
            if (!target_track_opt) return false;
            const loia::usize target_track = *target_track_opt;

            const engrave::base::mpe::layer_idx_t layer =
                engrave::base::mpe::make_layer_idx(static_cast<engrave::base::mpe::staff_layer_idx_t>(note.staff_layer), note.voice_layer);
            dynamic_layer_targets[layer].emplace(target_track, channel);

            const loia::u8 midi_pitch = note_pitch_index(note.nominal_pitch_level);
            const double tuning_semitones = note_tuning_semitones(note.nominal_pitch_level, midi_pitch);
            const loia::u8 velocity = static_cast<loia::u8>(note_velocity(note, expr_curve, use_snd));

            const bool has_start = note.actual_duration > 0;
            const bool has_end = note.actual_duration != engrave::base::mpe::infinite_duration;
            const int start_tick = time_map.timestamp_to_smf(note.actual_timestamp, false);
            int end_tick = has_end ? time_map.timestamp_to_smf(note.actual_timestamp + note.actual_duration, true) : start_tick;
            if (has_start && has_end && end_tick <= start_tick) {
                end_tick = start_tick + 1;
            }

            LoweredNote ln;
            ln.track_idx = target_track;
            ln.port = port;
            ln.base_channel = channel;
            ln.assigned_channel = channel;
            ln.instr_channel = ch;
            ln.midi_pitch = midi_pitch;
            ln.velocity = velocity;
            ln.start_tick = start_tick;
            ln.end_tick = end_tick;
            ln.bend_end_tick = end_tick;
            ln.has_start = has_start;
            ln.has_end = has_end;
            ln.use_snd = use_snd;
            ln.actual_timestamp = note.actual_timestamp;
            ln.actual_duration = note.actual_duration;
            if (use_snd) {
                if (const auto curve_it = layer_curves.find(layer); curve_it != layer_curves.end()) {
                    ln.dynamic_curve = curve_it->second;
                }
            }

            bool emitted_bend = false;
            for (const engrave::base::mpe::ArticulationRecord &meta : articulations) {
                if (meta.type == engrave::base::mpe::ArticulationType::STANDARD) continue;

                if (!pitch_curve.empty() && is_bend_articulation(meta.type)) {
                    emitted_bend = true;
                    const engrave::base::mpe::timestamp_t note_end_us = note.actual_timestamp + note.actual_duration;
                    const engrave::base::mpe::timestamp_t bend_end_us = loia::min(meta.timestamp + meta.overall_duration, note_end_us);
                    const int raw_bend_end_tick = time_map.timestamp_to_smf(bend_end_us, true);
                    const int bend_end_tick = has_end ? loia::max(raw_bend_end_tick, start_tick + 1) : raw_bend_end_tick;

                    int prev_bend = -1;
                    for (loia::usize p = 0; p + 1 < pitch_curve.size(); ++p) {
                        const auto &curr = pitch_curve[p];
                        const auto &next = pitch_curve[p + 1];
                        const int curr_val = pitch_bend_from_level(curr.value, pitch_bend_range_semitones);
                        const int next_val = pitch_bend_from_level(next.value, pitch_bend_range_semitones);
                        const engrave::base::mpe::timestamp_t curr_us =
                            meta.timestamp + static_cast<engrave::base::mpe::timestamp_t>(
                                                 meta.overall_duration * engrave::base::mpe::percentage_to_factor(curr.at));
                        const engrave::base::mpe::timestamp_t next_us =
                            meta.timestamp + static_cast<engrave::base::mpe::timestamp_t>(
                                                 meta.overall_duration * engrave::base::mpe::percentage_to_factor(next.at));

                        constexpr engrave::base::mpe::pitch_level_t k_point_weight = engrave::base::mpe::pitch_level_step / 25;
                        const loia::usize point_count =
                            loia::max<loia::usize>(1, static_cast<loia::usize>(loia::abs(next.value - curr.value) / k_point_weight));
                        const auto points = engrave::base::interpolation::lerp(
                            engrave::base::interpolation::Point{static_cast<double>(curr_us), static_cast<double>(curr_val)},
                            engrave::base::interpolation::Point{static_cast<double>(next_us), static_cast<double>(next_val)}, point_count);

                        for (const auto &pt : points) {
                            const auto pt_us = static_cast<engrave::base::mpe::timestamp_t>(loia::llround(pt.x));
                            const int bend_val = loia::clamp(static_cast<int>(loia::lround(pt.y)), 0, k_pitch_bend_max);
                            const int pt_tick = time_map.timestamp_to_smf(pt_us, false);
                            if (pt_us < bend_end_us && pt_tick < bend_end_tick && bend_val != prev_bend) {
                                ln.bend_points.push_back(BendPoint{pt_tick, bend_val});
                                if (bend_val != k_pitch_bend_center) {
                                    ln.has_non_center_bend = true;
                                }
                                prev_bend = bend_val;
                            }
                        }
                    }
                    ln.bend_reset_tick = bend_end_tick;
                    ln.bend_end_tick = loia::max(ln.bend_end_tick, bend_end_tick);
                    continue;
                }

                if (meta.type == engrave::base::mpe::ArticulationType::PEDAL) {
                    if (use_snd && meta.has_start() && !meta.has_end()) continue;
                    if (meta.has_start()) {
                        const int t = time_map.timestamp_to_smf(meta.timestamp, false);
                        if (emitted_sustain.insert(PedalKey{target_track, channel, t, 127}).second) {
                            if (!emit(target_track, t, EventOrder::CONTROL, MidiEvent(ME_CONTROLLER, channel, CTRL_SUSTAIN, 127)))
                                return false;
                        }
                    }
                    if (meta.has_end()) {
                        const int t = time_map.timestamp_to_smf(meta.timestamp + meta.overall_duration, true);
                        if (emitted_sustain.insert(PedalKey{target_track, channel, t, 0}).second) {
                            if (!emit(target_track, t, EventOrder::CONTROL, MidiEvent(ME_CONTROLLER, channel, CTRL_SUSTAIN, 0)))
                                return false;
                        }
                    }
                    continue;
                }

                if (meta.type == engrave::base::mpe::ArticulationType::LAISSEZ_VIBRER) {
                    const engrave::base::mpe::timestamp_t ts =
                        note.actual_timestamp + static_cast<engrave::base::mpe::timestamp_t>(note.actual_duration * 0.1);
                    sostenuto_spans[{target_track, channel}].push_back(SostenutoSpan{ts, meta.overall_duration});
                    continue;
                }
            }

            if (!emitted_bend && channel != 9 && loia::abs(tuning_semitones) > 1e-4) {
                const int tune_val = pitch_bend_from_semitones(tuning_semitones, pitch_bend_range_semitones);
                if (tune_val != k_pitch_bend_center) {
                    ln.bend_points.push_back(BendPoint{start_tick, tune_val});
                    ln.has_non_center_bend = true;
                    if (has_end) {
                        ln.bend_reset_tick = end_tick;
                        ln.bend_end_tick = loia::max(ln.bend_end_tick, end_tick);
                    }
                }
            }

            if (!check_budget(sizeof(LoweredNote) + ln.bend_points.size() * sizeof(BendPoint))) return false;
            lowered_notes.push_back(loia::move(ln));
        }

        // Emit merged overlapping/nested sostenuto pedal spans.
        for (auto &[key, spans] : sostenuto_spans) {
            if (spans.empty()) continue;
            loia::sort(spans.begin(), spans.end(), [](const SostenutoSpan &a, const SostenutoSpan &b) noexcept {
                if (a.start != b.start) return a.start < b.start;
                return a.duration < b.duration;
            });
            engrave::base::mpe::timestamp_t cur_start = spans[0].start;
            engrave::base::mpe::timestamp_t cur_end = spans[0].start + spans[0].duration;
            for (loia::usize i = 1; i < spans.size(); ++i) {
                const engrave::base::mpe::timestamp_t s = spans[i].start;
                const engrave::base::mpe::timestamp_t e = s + spans[i].duration;
                if (s < cur_end || s == cur_start) {
                    cur_end = loia::max(cur_end, e);
                } else {
                    if (!emit(key.first, time_map.timestamp_to_smf(cur_start, false), EventOrder::CONTROL,
                              MidiEvent(ME_CONTROLLER, key.second, CTRL_SOSTENUTO, 127))) {
                        return false;
                    }
                    if (!emit(key.first, time_map.timestamp_to_smf(cur_end, true), EventOrder::CONTROL,
                              MidiEvent(ME_CONTROLLER, key.second, CTRL_SOSTENUTO, 0))) {
                        return false;
                    }
                    cur_start = s;
                    cur_end = e;
                }
            }
            if (!emit(key.first, time_map.timestamp_to_smf(cur_start, false), EventOrder::CONTROL,
                      MidiEvent(ME_CONTROLLER, key.second, CTRL_SOSTENUTO, 127))) {
                return false;
            }
            if (!emit(key.first, time_map.timestamp_to_smf(cur_end, true), EventOrder::CONTROL,
                      MidiEvent(ME_CONTROLLER, key.second, CTRL_SOSTENUTO, 0))) {
                return false;
            }
        }

        // Emit CC11 expression curves across every (track, channel) target used by each layer.
        if (use_snd && !dynamic_layer_targets.empty()) {
            for (const engrave::base::mpe::DynamicLayer &layer : events.dynamic_layers) {
                if (!check_budget()) return false;
                const auto target_it = dynamic_layer_targets.find(layer.layer);
                if (target_it == dynamic_layer_targets.end()) continue;
                const auto curve_res = events.layer_points(layer);
                if (!curve_res) return fail_store_limit();
                const loia::Span<const engrave::base::mpe::DynamicPoint> curve = *curve_res;
                if (curve.empty()) continue;

                loia::Optional<int> last_level;
                bool emit_ok = true;
                engrave::base::mpe::resample_curve(
                    curve, k_dynamic_step_us, [&](engrave::base::mpe::timestamp_t t, engrave::base::real_t normalized) -> bool {
                        const int level = expression_level(engrave::base::mpe::dynamic_level_from_normalized(normalized));
                        if (last_level == level) return true;
                        last_level = level;
                        const int tick = time_map.timestamp_to_smf(t, false);
                        for (const auto &[target_track, channel] : target_it->second) {
                            if (!emit(target_track, tick, EventOrder::CONTROL,
                                      MidiEvent(ME_CONTROLLER, channel, CTRL_EXPRESSION, static_cast<loia::u8>(level)))) {
                                emit_ok = false;
                                return false;
                            }
                        }
                        return true;
                    });
                if (!emit_ok) return false;
            }
        }
    }

    // Phase B: Isolate overlapping bent notes onto free melodic channels so shared-channel pitch bends
    // never detune concurrent unbent notes or collide on pitch-wheel center resets.
    struct TickInterval {
        int start = 0;
        int end = 0;
    };

    loia::FlatMap<int, loia::Vec<loia::usize>> bent_notes_by_port;
    loia::FlatMap<loia::Pair<int, loia::u8>, loia::Vec<TickInterval>> unbent_spans;
    for (loia::usize i = 0; i < lowered_notes.size(); ++i) {
        const LoweredNote &n = lowered_notes[i];
        if (!n.has_start) continue;
        if (n.has_non_center_bend && n.base_channel != 9) {
            bent_notes_by_port[n.port].push_back(i);
        } else {
            const int end = n.has_end ? n.end_tick : n.start_tick + 1;
            unbent_spans[{n.port, n.base_channel}].push_back(TickInterval{n.start_tick, end});
        }
    }

    struct DynamicChannelState {
        int free_at_tick = 0;
        bool initialized = false;
        const InstrChannel *last_instr = nullptr;
    };

    for (auto &[port, indices] : bent_notes_by_port) {
        if (!check_budget()) return false;
        loia::sort(indices.begin(), indices.end(), [&](loia::usize a, loia::usize b) noexcept {
            if (lowered_notes[a].start_tick != lowered_notes[b].start_tick) {
                return lowered_notes[a].start_tick < lowered_notes[b].start_tick;
            }
            return a < b;
        });

        const loia::u16 reserved =
            static_cast<loia::u16>((static_port_channels.contains(port) ? static_port_channels[port] : 0u) | (1u << 9));
        loia::Array<int, 16> base_bend_busy_until{};
        loia::Array<DynamicChannelState, 16> dyn_channels{};

        for (const loia::usize idx : indices) {
            if (!check_budget()) return false;
            LoweredNote &n = lowered_notes[idx];
            const int n_end = n.has_end ? loia::max(n.end_tick, n.bend_end_tick) : loia::max(n.start_tick + 1, n.bend_end_tick);

            bool needs_dynamic = base_bend_busy_until[n.base_channel] > n.start_tick;
            if (!needs_dynamic) {
                if (const auto it = unbent_spans.find({port, n.base_channel}); it != unbent_spans.end()) {
                    for (const TickInterval &u : it->second) {
                        if (u.start < n_end && n.start_tick < u.end) {
                            needs_dynamic = true;
                            break;
                        }
                    }
                }
            }

            if (!needs_dynamic) {
                base_bend_busy_until[n.base_channel] = loia::max(base_bend_busy_until[n.base_channel], n_end);
                continue;
            }

            loia::Optional<loia::u8> allocated;
            for (loia::u8 c = 0; c < 16; ++c) {
                if ((reserved & (1u << c)) != 0) continue;
                if (dyn_channels[c].free_at_tick <= n.start_tick) {
                    allocated = c;
                    break;
                }
            }

            if (!allocated.has_value()) {
                base_bend_busy_until[n.base_channel] = loia::max(base_bend_busy_until[n.base_channel], n_end);
                continue;
            }

            const loia::u8 dyn_ch = *allocated;
            DynamicChannelState &dstate = dyn_channels[dyn_ch];
            n.assigned_channel = dyn_ch;
            dstate.free_at_tick = n_end;

            const bool first_init = !dstate.initialized;
            const bool instr_changed = dstate.last_instr != n.instr_channel;
            if (first_init || instr_changed) {
                if (!emit_channel_setup(n.track_idx, n.start_tick, EventOrder::DYN_SETUP, dyn_ch, n.instr_channel,
                                        /*include_bank=*/true, /*reset_and_rpn=*/first_init)) {
                    return false;
                }
                dstate.initialized = true;
                dstate.last_instr = n.instr_channel;
            }

            if (n.use_snd && !n.dynamic_curve.empty()) {
                const int init_level = expression_level(engrave::base::mpe::dynamic_level_from_normalized(
                    engrave::base::mpe::evaluate_curve_at(n.dynamic_curve, n.actual_timestamp)));
                if (!emit(n.track_idx, n.start_tick, EventOrder::CONTROL,
                          MidiEvent(ME_CONTROLLER, dyn_ch, CTRL_EXPRESSION, static_cast<loia::u8>(init_level)))) {
                    return false;
                }
                if (n.has_end && n.actual_duration > 0) {
                    const engrave::base::mpe::timestamp_t end_us = n.actual_timestamp + n.actual_duration;
                    int last_level = init_level;
                    bool emit_ok = true;
                    engrave::base::mpe::resample_curve(
                        n.dynamic_curve, k_dynamic_step_us,
                        [&](engrave::base::mpe::timestamp_t t, engrave::base::real_t normalized) -> bool {
                            if (t <= n.actual_timestamp) return true;
                            if (t >= end_us) return false;
                            const int level = expression_level(engrave::base::mpe::dynamic_level_from_normalized(normalized));
                            if (level != last_level) {
                                last_level = level;
                                if (!emit(n.track_idx, time_map.timestamp_to_smf(t, false), EventOrder::CONTROL,
                                          MidiEvent(ME_CONTROLLER, dyn_ch, CTRL_EXPRESSION, static_cast<loia::u8>(level)))) {
                                    emit_ok = false;
                                    return false;
                                }
                            }
                            return true;
                        });
                    if (!emit_ok) return false;
                }
            }
        }
    }

    for (const LoweredNote &n : lowered_notes) {
        if (!check_budget()) return false;
        if (n.has_start) {
            if (!emit(n.track_idx, n.start_tick, EventOrder::NOTE_ON, MidiEvent(ME_NOTEON, n.assigned_channel, n.midi_pitch, n.velocity)))
                return false;
        }
        if (n.has_end) {
            if (!emit(n.track_idx, n.end_tick, EventOrder::NOTE_OFF, MidiEvent(ME_NOTEON, n.assigned_channel, n.midi_pitch, 0)))
                return false;
        }
        for (const BendPoint &bp : n.bend_points) {
            if (!emit(n.track_idx, bp.tick, EventOrder::CONTROL, make_pitch_bend(n.assigned_channel, bp.value))) return false;
        }
        if (n.bend_reset_tick.has_value()) {
            if (!emit(n.track_idx, *n.bend_reset_tick, EventOrder::BEND_RESET, make_pitch_bend(n.assigned_channel, k_pitch_bend_center)))
                return false;
        }
    }

    // Phase C: Reconcile overlapping same-pitch unisons across all tracks sharing (port, channel, pitch).
    if (!reconcile_unisons(tracks, pending)) return false;

    // Phase D: Sort each track canonically by (tick, order) and populate MidiFile.
    for (loia::usize i = 0; i < tracks.size(); ++i) {
        if (!check_budget()) return false;
        auto &list = pending[i];
        loia::stable_sort(list.begin(), list.end(), [](const PendingEvent &a, const PendingEvent &b) noexcept {
            if (a.tick != b.tick) return a.tick < b.tick;
            return static_cast<loia::u8>(a.order) < static_cast<loia::u8>(b.order);
        });
        for (const PendingEvent &item : list) {
            if (item.discard) continue;
            if (!check_budget()) return false;
            tracks[i].insert(item.tick, item.event);
        }
    }

    return !midi_file_.write(device);
}

bool ExportMidi::write(loia::StrView name, bool midi_expand_repeats, bool export_rp_ns) {
    auto buffer = engrave::base::io::Buffer::opened(engrave::base::io::IODevice::WRITE_ONLY);
    if (!write(&buffer, midi_expand_repeats, export_rp_ns) || buffer.has_error()) {
        return false;
    }
    const loia::Vec<loia::u8> &bytes = buffer.data();
    return engrave::base::io::file_system()->write_file(name, bytes.as_span()).has_value();
}
} // namespace engrave::io::midi
