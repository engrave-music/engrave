// SPDX-License-Identifier: GPL-3.0-only
export module engrave.score.playback:utils;

import loia;
import engrave.base;
import engrave.mpe;
import engrave.score.types;
import engrave.score.dom;

export namespace engrave::score {

// Remove from the back: no vector shifts, and unordered_dense erases without a bulk bucket clear.
template <class Container, class Step>
void drain_playback_back(Container &items, const Step &step) {
    while (!items.empty()) {
        if constexpr (requires { typename Container::mapped_type; }) {
            auto back_it = items.end();
            --back_it;
            auto &value = back_it->second;
            if constexpr (requires {
                              value.begin();
                              value.erase(value.begin());
                          }) {
                drain_playback_back(value, step);
            }
        }
        if constexpr (requires { items.pop_back(); }) {
            items.pop_back();
        } else {
            auto back_it = items.end();
            --back_it;
            items.erase(back_it);
        }
        step();
    }
}

// As with PlaybackScore release, finish cleanup before reporting a latched cancellation.
// Returns false if checkpoint returned true during drain; true otherwise.
template <class Release>
bool release_playback_polled(loia::Optional<loia::FnRef<bool()>> checkpoint, Release release) {
    bool cancelled = false;
    const auto poll = [&] {
        if (checkpoint && !cancelled && (*checkpoint)()) {
            cancelled = true;
        }
    };
    loia::usize remaining = 4096;
    poll();
    release([&] {
        if (--remaining == 0) {
            poll();
            remaining = 4096;
        }
    });
    poll();
    return !cancelled;
}

// Arrangement utilities

inline engrave::base::mpe::timestamp_t timestamp_from_ticks(const Score *score, const int tick) {
    return score->tempo_timeline().utick2utime(tick) * 1000000;
}

inline int timestamp_to_tick(const Score *score, const engrave::base::mpe::timestamp_t timestamp) {
    return score->tempo_timeline().utime2utick(timestamp / 1000000.f);
}

// Returns the pause at `tick` in microseconds, or 0
inline engrave::base::mpe::duration_t pause_us(const Score *score, const int tick, const int tick_position_offset) {
    const TempoTimeline &timeline = score->tempo_timeline();
    const auto pause_it = timeline.pauses().find(tick + tick_position_offset);
    if (pause_it == timeline.pauses().end()) {
        return 0;
    }

    double secs = pause_it->second / timeline.tempo_multiplier().val;
    return engrave::base::real_is_null(secs) ? 0 : secs * 1000000;
}

inline engrave::base::mpe::duration_t duration_from_start_and_end_tick(const Score *score, const int start_tick, const int end_tick,
                                                                       const int tick_position_offset) {
    engrave::base::mpe::timestamp_t start_timestamp = timestamp_from_ticks(score, start_tick + tick_position_offset);
    engrave::base::mpe::timestamp_t end_timestamp = timestamp_from_ticks(score, end_tick + tick_position_offset);
    engrave::base::mpe::duration_t pause = pause_us(score, end_tick, tick_position_offset);

    return end_timestamp - start_timestamp - pause;
}

inline engrave::base::mpe::duration_t duration_from_start_and_ticks(const Score *score, const int start_tick, const int duration_ticks,
                                                                    const int tick_position_offset) {
    return duration_from_start_and_end_tick(score, start_tick, start_tick + duration_ticks, tick_position_offset);
}

inline engrave::base::mpe::TimestampAndDuration timestamp_and_duration_from_start_and_duration_ticks(const Score *score,
                                                                                                     const int start_tick,
                                                                                                     const int duration_ticks,
                                                                                                     const int tick_position_offset) {
    int start_tick_with_offset = start_tick + tick_position_offset;
    engrave::base::mpe::timestamp_t start_timestamp = timestamp_from_ticks(score, start_tick_with_offset);
    engrave::base::mpe::timestamp_t end_timestamp = timestamp_from_ticks(score, start_tick_with_offset + duration_ticks);
    engrave::base::mpe::duration_t pause = pause_us(score, start_tick + duration_ticks, tick_position_offset);
    engrave::base::mpe::duration_t duration = end_timestamp - start_timestamp - pause;

    return {start_timestamp, duration};
}

inline engrave::base::mpe::duration_t duration_from_tempo_and_ticks(const double beats_per_second, const int duration_ticks,
                                                                    const int ticks_per_beat = Constants::division) {
    float beats_number = static_cast<float>(duration_ticks) / static_cast<float>(ticks_per_beat);

    return (beats_number / beats_per_second) * 1000000;
}

inline int ticks_from_tempo_and_duration(const double beats_per_second, const engrave::base::mpe::duration_t duration,
                                         const int ticks_per_beat = Constants::division) {
    return (duration * beats_per_second * ticks_per_beat) / 1000000;
}

inline constexpr int crotchet_ticks = Constants::division;
inline constexpr int quaver_ticks = Constants::division / 2;
inline constexpr int semiquaver_ticks = Constants::division / 4;
inline constexpr int demisemiquaver_ticks = Constants::division / 8;

inline const double prestissimo_bps_bound = engrave::base::real_round(200 /*bpm*/ / 60.f /*secs*/, 2);
inline const double presto_bps_bound = engrave::base::real_round(168 /*bpm*/ / 60.f /*secs*/, 2);
inline const double allegro_bps_bound = engrave::base::real_round(120 /*bpm*/ / 60.f /*secs*/, 2);
inline const double moderato_bps_bound = engrave::base::real_round(108 /*bpm*/ / 60.f /*secs*/, 2);
inline const double andante_bps_bound = engrave::base::real_round(76 /*bpm*/ / 60.f /*secs*/, 2);
inline const double adagio_bps_bound = engrave::base::real_round(66 /*bpm*/ / 60.f /*secs*/, 2);
inline const double lento_bps_bound = engrave::base::real_round(40 /*bpm*/ / 60.f /*secs*/, 2);
inline const double grave_bps_bound = engrave::base::real_round(20 /*bpm*/ / 60.f /*secs*/, 2);

// Pitch utilities

inline engrave::base::mpe::PitchClass pitch_class_from_tpc(const int tpc) {
    switch (tpc) {
        // C
        case TPC_D_BB:
        case TPC_C:
        case TPC_B_S:
        case TPC_A_SSS: return engrave::base::mpe::PitchClass::C;
        case TPC_E_BBB:
        case TPC_D_B:
        case TPC_C_S:
        case TPC_B_SS: return engrave::base::mpe::PitchClass::C_SHARP;

        // D
        case TPC_F_BBB:
        case TPC_E_BB:
        case TPC_D:
        case TPC_C_SS:
        case TPC_B_SSS: return engrave::base::mpe::PitchClass::D;
        case TPC_F_BB:
        case TPC_E_B:
        case TPC_D_S:
        case TPC_C_SSS: return engrave::base::mpe::PitchClass::D_SHARP;

        // E
        case TPC_G_BBB:
        case TPC_F_B:
        case TPC_E:
        case TPC_D_SS: return engrave::base::mpe::PitchClass::E;

        // F
        case TPC_G_BB:
        case TPC_F:
        case TPC_E_S:
        case TPC_D_SSS: return engrave::base::mpe::PitchClass::F;
        case TPC_A_BBB:
        case TPC_G_B:
        case TPC_F_S:
        case TPC_E_SS: return engrave::base::mpe::PitchClass::F_SHARP;

        // G
        case TPC_A_BB:
        case TPC_G:
        case TPC_F_SS:
        case TPC_E_SSS: return engrave::base::mpe::PitchClass::G;
        case TPC_B_BBB:
        case TPC_A_B:
        case TPC_G_S:
        case TPC_F_SSS: return engrave::base::mpe::PitchClass::G_SHARP;

        // A
        case TPC_C_BBB:
        case TPC_B_BB:
        case TPC_A:
        case TPC_G_SS: return engrave::base::mpe::PitchClass::A;
        case TPC_C_BB:
        case TPC_B_B:
        case TPC_A_S:
        case TPC_G_SSS: return engrave::base::mpe::PitchClass::A_SHARP;

        // B
        case TPC_D_BBB:
        case TPC_C_B:
        case TPC_B:
        case TPC_A_SS: return engrave::base::mpe::PitchClass::B;

        default: return engrave::base::mpe::PitchClass::UNDEFINED;
    }
}

inline engrave::base::mpe::octave_t actual_octave(const int nominal_octave, const engrave::base::mpe::PitchClass nominal_pitch_class,
                                                  const AccidentalVal accidental) {
    int shift = static_cast<int>(nominal_pitch_class) - static_cast<int>(accidental);

    constexpr int lower_bound = 0;
    constexpr int upper_bound = engrave::base::mpe::steps_per_octave - 1;

    if (shift < lower_bound) {
        return static_cast<engrave::base::mpe::octave_t>(nominal_octave + 1);
    }

    if (shift > upper_bound) {
        return static_cast<engrave::base::mpe::octave_t>(nominal_octave - 1);
    }

    return static_cast<engrave::base::mpe::octave_t>(nominal_octave);
}

inline engrave::base::mpe::pitch_level_t note_pitch_level(const int note_tpc, const int note_octave, const double tuning_cents = 0.0) {
    engrave::base::mpe::PitchClass pitch_class = pitch_class_from_tpc(note_tpc);

    double tuning_factor = tuning_cents / 100.0;

    engrave::base::mpe::pitch_level_t result =
        engrave::base::mpe::pitch_level(pitch_class, actual_octave(note_octave, pitch_class, tpc2alter(note_tpc)));
    result += tuning_factor * engrave::base::mpe::pitch_level_step;

    return result;
}

// Sorted lookup tables

// Immutable contiguous lookup. Stable sorting preserves the first initializer for duplicate keys.
template <class K, class V, loia::usize N>
struct SortedTable {
    loia::Array<loia::Pair<K, V>, N> entries;

    explicit SortedTable(loia::Pair<K, V> (&&values)[N]) {
        for (loia::usize i = 0; i < N; ++i) {
            entries[i] = loia::move(values[i]);
        }
        auto comp = [](const auto &a, const auto &b) noexcept { return loia::Less{}(a.first, b.first); };
        loia::insertion_sort(entries.begin(), entries.end(), comp);
    }

    auto cend() const { return entries.end(); }

    auto end() const { return entries.end(); }

    auto find(const K &key) const {
        auto it = loia::lower_bound(entries.begin(), entries.end(), key,
                                    [](const auto &entry, const K &k) noexcept { return loia::Less{}(entry.first, k); });
        return it != entries.end() && !loia::Less{}(key, it->first) ? it : entries.end();
    }
};

template <class K, class V, loia::usize N>
auto make_sorted_table(loia::Pair<K, V> (&&values)[N]) {
    return SortedTable<K, V, N>(loia::move(values));
}

template <class T, loia::usize N>
constexpr auto sorted_values(T (&&values)[N]) {
    loia::Array<T, N> result{};
    for (loia::usize i = 0; i < N; ++i) {
        result[i] = loia::move(values[i]);
    }
    loia::sort(result.begin(), result.end());
    return result;
}

// Expression utilities

inline constexpr engrave::base::mpe::dynamic_level_t natural_dynamic_level =
    engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::NATURAL);

inline const auto ordinary_dynamic_levels = engrave::score::make_sorted_table<DynamicType, engrave::base::mpe::dynamic_level_t>(
    {{DynamicType::N, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::PPPPPPPPP)},
     {DynamicType::PPPPPP, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::PPPPPP)},
     {DynamicType::PPPPP, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::PPPPP)},
     {DynamicType::PPPP, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::PPPP)},
     {DynamicType::PPP, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::PPP)},
     {DynamicType::PP, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::PP)},
     {DynamicType::P, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::P)},
     {DynamicType::MP, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::MP)},
     {DynamicType::MF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::MF)},
     {DynamicType::F, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::F)},
     {DynamicType::FF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FF)},
     {DynamicType::FFF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FFF)},
     {DynamicType::FFFF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FFFF)},
     {DynamicType::FFFFF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FFFFF)},
     {DynamicType::FFFFFF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FFFFFF)}});

inline bool is_ordinary_dynamic_type(const DynamicType type) {
    return ::engrave::score::ordinary_dynamic_levels.find(type) != ::engrave::score::ordinary_dynamic_levels.cend();
}

inline engrave::base::mpe::dynamic_level_t
dynamic_level_from_ordinary_type(const DynamicType type,
                                 const engrave::base::mpe::dynamic_level_t def_level = ::engrave::score::natural_dynamic_level) {
    auto search = ::engrave::score::ordinary_dynamic_levels.find(type);
    if (search != ::engrave::score::ordinary_dynamic_levels.cend()) {
        return search->second;
    }

    return def_level;
}

inline const auto single_note_dynamic_levels = engrave::score::make_sorted_table<DynamicType, engrave::base::mpe::dynamic_level_t>(
    {{DynamicType::SF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::F)},
     {DynamicType::SFZ, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::F)},
     {DynamicType::SFF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FF)},
     {DynamicType::SFFZ, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FF)},
     {DynamicType::SFFF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FFF)},
     {DynamicType::SFFFZ, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::FFF)},
     {DynamicType::RFZ, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::F)},
     {DynamicType::RF, engrave::base::mpe::dynamic_level_from_type(engrave::base::mpe::DynamicType::F)}});

inline bool is_single_note_dynamic_type(const DynamicType type) {
    return ::engrave::score::single_note_dynamic_levels.find(type) != ::engrave::score::single_note_dynamic_levels.cend();
}

inline engrave::base::mpe::dynamic_level_t
dynamic_level_from_single_note_type(const DynamicType type,
                                    const engrave::base::mpe::dynamic_level_t def_level = ::engrave::score::natural_dynamic_level) {
    auto search = ::engrave::score::single_note_dynamic_levels.find(type);
    if (search != ::engrave::score::single_note_dynamic_levels.cend()) {
        return search->second;
    }

    return def_level;
}

struct CompoundDynamic {
    DynamicType from = DynamicType::OTHER;
    DynamicType to = DynamicType::OTHER;

    inline bool is_valid() const { return from != DynamicType::OTHER && to != DynamicType::OTHER; }
};

inline const auto compound_dynamics =
    engrave::score::make_sorted_table<DynamicType, CompoundDynamic>({{DynamicType::FP, {DynamicType::F, DynamicType::P}},
                                                                     {DynamicType::PF, {DynamicType::P, DynamicType::F}},
                                                                     {DynamicType::SFP, {DynamicType::F, DynamicType::P}},
                                                                     {DynamicType::SFPP, {DynamicType::F, DynamicType::PP}}});

inline bool is_compound_dynamic_type(const DynamicType type) {
    return ::engrave::score::compound_dynamics.find(type) != ::engrave::score::compound_dynamics.cend();
}

inline const CompoundDynamic &compound_dynamic_from_type(const DynamicType type) {
    auto search = ::engrave::score::compound_dynamics.find(type);
    if (search != ::engrave::score::compound_dynamics.cend()) {
        return search->second;
    }

    static CompoundDynamic empty;
    return empty;
}

inline const engrave::base::mpe::ArticulationTypeSet grace_note_articulation_types{
    engrave::base::mpe::ArticulationType::ACCIACCATURA,
    engrave::base::mpe::ArticulationType::POST_APPOGGIATURA,
    engrave::base::mpe::ArticulationType::PRE_APPOGGIATURA,
};

inline bool is_grace_note_placed_before_principal_note(const engrave::base::mpe::ArticulationType type) {
    return type == engrave::base::mpe::ArticulationType::ACCIACCATURA || type == engrave::base::mpe::ArticulationType::PRE_APPOGGIATURA;
}

//! Grace precedence when a principal carries several grace groups: before-graces win, and only the selected
//! group is rendered. Shared by the ordinary chord and the multibend renderers so they always agree.
inline constexpr loia::Array<engrave::base::mpe::ArticulationType, 3> grace_type_precedence{
    engrave::base::mpe::ArticulationType::PRE_APPOGGIATURA,
    engrave::base::mpe::ArticulationType::ACCIACCATURA,
    engrave::base::mpe::ArticulationType::POST_APPOGGIATURA,
};

//! The grace type to render for these articulations, or UNDEFINED if there is none.
inline engrave::base::mpe::ArticulationType select_grace_type(const engrave::base::mpe::ArticulationMap &articulations) {
    return engrave::base::mpe::select_articulation(
        articulations, grace_type_precedence,
        [](const engrave::base::mpe::ArticulationType type) { return grace_note_articulation_types.contains(type); });
}

inline void update_articulation_boundaries(const engrave::base::mpe::ArticulationType type,
                                           const engrave::base::mpe::timestamp_t nominal_timestamp,
                                           const engrave::base::mpe::duration_t nominal_duration,
                                           engrave::base::mpe::ArticulationMap &articulations) {
    if (articulations.empty()) {
        return;
    }

    const engrave::base::mpe::ArticulationAppliedData &articulation_data = articulations.at(type);

    engrave::base::mpe::timestamp_t articulation_occupied_from = nominal_timestamp - articulation_data.meta.timestamp;
    engrave::base::mpe::timestamp_t articulation_occupied_to = nominal_timestamp + nominal_duration - articulation_data.meta.timestamp;

    articulations.update_occupied_range(
        type, engrave::base::mpe::occupied_percentage(articulation_occupied_from, articulation_data.meta.overall_duration),
        engrave::base::mpe::occupied_percentage(articulation_occupied_to, articulation_data.meta.overall_duration));
}

engrave::base::mpe::PlaybackSetupData resolve_instrument_setup_data(const Instrument *instrument);
engrave::base::mpe::PlaybackSetupData resolve_chord_symbols_setup_data(const Instrument *instrument);

} // namespace engrave::score
