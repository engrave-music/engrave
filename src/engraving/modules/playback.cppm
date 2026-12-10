module;
#include <loia/macros/assert.h>

#include "muse/macros/global.h"

export module engrave.engraving.playback;

import loia;
import loia.initializer_list;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;

export extern "C++" {
    namespace mu::engraving {
    struct PlaybackContextReleaseTestAccess;
    } // namespace mu::engraving
}

// --- src/engraving/automation/internal/scoreautomationcontroller.h ---
export extern "C++" {
    /*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

    namespace mu::engraving {

    struct ScoreAutomationController {
        void init(Score *score);
        void ensure_initialized(Score *score);

        void insert_time(const Fraction &tick, const Fraction &len, const loia::Vec<RepeatSegmentInfo> &old_segments);
        void update(const ScoreChanges &changes);

        void edit_points(const AutomationCurveKey &key, AutomationPointEdits &edits);

        inline AutomationDataConstPtr automation_data() const { return automation_data_; }

        inline void set_automation_data(AutomationDataPtr data) { automation_data_ = loia::move(data); }

        const TempoTimeline &tempo_timeline(bool expand_repeats = true) const;
        void set_tempo_multiplier(const BeatsPerSecond &bps);

        void set_tempo_timeline_override(loia::Optional<TempoTimeline> timeline);

        inline RuntimeTempoState runtime_tempo_state() const { return {tempo_timeline_.tempo_multiplier(), tempo_timeline_override_}; }

        inline const TempoTimeline *tempo_timeline_override() const {
            return tempo_timeline_override_ ? &*tempo_timeline_override_ : nullptr;
        }

        inline void restore_runtime_tempo_state(RuntimeTempoState state) {
            set_tempo_multiplier(state.multiplier);
            tempo_timeline_override_ = loia::move(state.override_timeline);
        }

    private:
        friend struct CheckpointAccess;
        void ensure_unique_automation_data();

        struct UpdateRequest {
            int tick_from = 0;
            staff_idx_t staff_idx_from = muse::nidx;
            staff_idx_t staff_idx_to = muse::nidx;
            bool include_tempo = false;
            bool include_dynamics = false;
        };

        struct StaffRange {
            StaffRange(const Score *score, staff_idx_t staff_idx_from, staff_idx_t staff_idx_to);

            staff_idx_t from = 0;
            staff_idx_t to = 0;
            bool is_full = true;
            loia::BTreeSet<muse::ID> staff_ids; // only populated when !isFull

            bool contains(staff_idx_t staff_idx) const;
            bool contains(const muse::ID &staff_id) const;
        };

        struct MirrorRange {
            int from = 0;
            int to_exclusive = 0;
            int tick_offset = 0;
        };

        struct AnacrusisMeasureInfo {
            const Measure *measure = nullptr;
            int tick_offset = 0;
            loia::Optional<utick_t> next_measure_u_tick; // next measure in the same repeat pass, if any
        };

        using DynamicPriorities = loia::BTreeMap<AutomationCurveKey, loia::BTreeMap<utick_t, int>>;
        using MeasureRepeats = loia::Vec<loia::Pair<const MeasureRepeat *, int>>;

        struct UpdateContext {
            UpdateRequest request;
            AutomationCurveMap curves;
            utick_t clear_from_u_tick = 0;
            DynamicPriorities dynamic_priorities;
            MeasureRepeats measure_repeats;
            loia::Optional<BeatsPerSecond> tempo_primo;
            PausesMap pauses;
            PausesMap no_repeat_pauses; // repeat-agnostic twin of pauses
            loia::Vec<AnacrusisMeasureInfo> anacrusis_measures;

            inline AutomationCurve &tempo_curve() { return curves[tempo_key]; }

            const AutomationCurve *existing_tempo = nullptr;

            inline const AutomationCurve &tempo_for_dynamics() const { return existing_tempo ? *existing_tempo : curves.at(tempo_key); }

            AutomationCurve no_repeat_tempo_curve; // repeat-agnostic Tempo curve
            loia::Vec<loia::Pair<utick_t, int>> pending_tempo_resets;
            BeatsPerSecond tempo_multiplier = 1.0;
        };

        struct DynamicInfo {
            struct Ordinary {
                real_t value = 0;
            };

            struct SingleNote {
                real_t value = 0;
                loia::Optional<utick_t> next_tick; // tick of the next segment, if any (recovery point)
            };

            struct Compound {
                real_t start_value = 0;
                real_t end_value = 0;
                utick_t end_point_tick = 0; // tick + velocityChangeLength (arrival point)
            };

            utick_t tick = 0;
            EID eid = EID::invalid();
            int priority = 0;
            loia::Variant<Ordinary, SingleNote, Compound> kind = Ordinary{};
        };

        struct HairpinInfo {
            utick_t from = 0;
            utick_t to = 0;
            EID eid = EID::invalid();
            int priority = 0;
            bool is_crescendo = false;
            loia::Optional<real_t> nominal_value_from;
            loia::Optional<real_t> nominal_value_to;
        };

        struct TempoOverride {
            const AutomationCurveKey &key;
            const AutomationCurve &curve;
        };

        void update(const UpdateRequest &request, const AutomationCurveMap &curves,
                    loia::Optional<TempoOverride> tempo_override = loia::nullopt);
        void full_rebuild(const AutomationCurveMap &curves);

        static void copy_curves_for_rebuild(const AutomationCurveMap &curves, const StaffRange &range,
                                            loia::Optional<TempoOverride> tempo_override, UpdateContext &ctx);

        static void add_segment_points(const Segment *segment, int tick_offset, const StaffRange &range, UpdateContext &ctx);
        static void add_dynamic_points(const Dynamic *dynamic, int tick_offset, const StaffRange &range, UpdateContext &ctx);
        static void add_dynamic_points(const DynamicInfo &info, const AutomationCurveKey &key, UpdateContext &ctx);

        static void add_spanner_points(const Score *score, int repeat_start_tick, int repeat_end_tick, int tick_offset,
                                       const StaffRange &range, UpdateContext &ctx);
        static void add_hairpin_points(const Hairpin *hairpin, int tick_offset, const loia::Vec<AutomationCurveKey> &keys,
                                       UpdateContext &ctx);
        static void add_hairpin_points(const HairpinInfo &info, const AutomationCurveKey &key, UpdateContext &ctx);

        static void fill_voice_curves_from_base(UpdateContext &ctx);

        static void collect_measure_repeats(const Segment *segment, int tick_offset, const StaffRange &range, MeasureRepeats &result);
        static void add_measure_repeat_points(UpdateContext &ctx);

        void mirror_authored_points_to_repeats(UpdateContext &ctx);
        void fill_no_repeat_tempo_curve(const AutomationCurve &tempo_curve, AutomationCurve &no_repeat_tempo_curve);

        static void collect_pauses(const Measure *measure, int tick_offset, PausesMap &pauses, PausesMap &no_repeat_pauses);
        static void add_tempo_text_point(const TempoText *tt, int tick_offset, UpdateContext &ctx);
        static void add_fermata_stretch_points(const Fermata *fermata, int tick_offset, double stretch, UpdateContext &ctx);
        static void add_gradual_tempo_change_points(const GradualTempoChange *tempo_change, int tick_offset, UpdateContext &ctx);
        static void add_volta_tempo_reset_point(const Volta *volta, UpdateContext &ctx);
        static void resolve_pending_tempo_resets(UpdateContext &ctx);
        static void fix_anacrusis_tempo(UpdateContext &ctx);

        static bool try_add_dynamic_point(AutomationCurve &curve, loia::BTreeMap<utick_t, int> &tick_prio_map, utick_t tick,
                                          const AutomationPoint &point, int priority);
        static void add_dynamic_point(AutomationCurve &curve, loia::BTreeMap<utick_t, int> &tick_prio_map, utick_t tick,
                                      const AutomationPoint &point, int priority);
        static void set_tempo_point(utick_t tick, int tick_offset, real_t normalized_bps, UpdateContext &ctx,
                                    loia::Optional<EID> item_id = loia::nullopt);
        //! NOTE: for callers that already know no point exists at tick (e.g. via lower_bound) - skips the redundant lookup
        static void set_tempo_point(AutomationCurve::iterator hint, utick_t tick, int tick_offset, real_t normalized_bps,
                                    UpdateContext &ctx, loia::Optional<EID> item_id = loia::nullopt);
        static void set_no_repeat_tempo_point(utick_t raw_tick, const AutomationPoint &point, UpdateContext &ctx);

        static loia::Vec<AutomationCurveKey> resolve_keys(const EngravingItem *item, AutomationType type, const StaffRange &range);

        void mirror_edits_to_repeats(const AutomationCurveKey &key, AutomationPointEdits &edits);

        static void mirror_point_if_in_range(const AutomationPointEdit &local_edit, const MirrorRange &range,
                                             AutomationPointEdits &all_edits);

        static void mirror_to_measure_repeats(const RepeatSegment *target_seg, const StaffRange &range,
                                              const AutomationPointEdit &local_edit, AutomationPointEdits &all_edits);

        Score *score_ = nullptr;
        AutomationDataPtr automation_data_;
        TempoTimeline tempo_timeline_;
        TempoTimeline flattened_tempo_timeline_;
        loia::Optional<TempoTimeline> tempo_timeline_override_;
    };
    } // namespace mu::engraving
} // extern "C++"

// --- src/engraving/playback/mapping/setupdatatable.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
struct SetupSubCategories {
    loia::Array<muse::mpe::SoundSubCategory, 7> values{};
    unsigned count = 0;

    constexpr SetupSubCategories() = default;

    consteval SetupSubCategories(loia::InitList<muse::mpe::SoundSubCategory> categories) {
        const auto end = loia::copy(categories.begin(), categories.end(), values.begin());
        // Match SoundSubCategories' set ordering and uniqueness.
        loia::sort(values.begin(), end);
        auto out = values.begin();
        for (auto it = values.begin(); it != end; ++it) {
            if (out == values.begin() || *(out - 1) != *it) {
                *out++ = *it;
            }
        }
        count = static_cast<unsigned>(out - values.begin());
    }
};

struct SetupDataEntry {
    loia::StrView id;

    struct {
        muse::mpe::SoundId sound_id;
        muse::mpe::SoundCategory category;
        SetupSubCategories sub_categories{};
    } data;
};

template <loia::usize N>
consteval auto sorted_setup_data(const SetupDataEntry (&entries)[N]) {
    loia::Array<loia::usize, N> order{};
    for (loia::usize i = 0; i < N; ++i) {
        order[i] = i;
    }
    loia::sort(order.begin(), order.end(), [&entries](auto a, auto b) noexcept {
        // Lookup must prefer the first source entry when keys repeat.
        const int cmp = entries[a].id.compare(entries[b].id);
        return cmp == 0 ? a < b : cmp < 0;
    });

    loia::Array<SetupDataEntry, N> sorted{};
    for (loia::usize i = 0; i < N; ++i) {
        sorted[i] = entries[order[i]];
    }
    return sorted;
}

muse::mpe::PlaybackSetupData resolve_setup_data(loia::Span<const SetupDataEntry> entries, loia::StrView id);
} // namespace mu::engraving

// --- src/engraving/playback/mapping/setupresolverbase.h ---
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

export namespace mu::engraving {
template <class T>
struct SetupDataResolverBase {
    static bool resolve(const Instrument *instrument, muse::mpe::PlaybackSetupData &result) {
        LOIA_DEBUG_ASSERT(instrument);
        if (!instrument) {
            return false;
        }

        result = T::do_resolve(instrument);
        result.supports_single_note_dynamics = instrument->single_note_dynamics();
        result.music_xml_sound_id = loia::Optional(instrument->music_xml_id());

        return result.is_valid();
    }
};
} // namespace mu::engraving

// --- src/engraving/playback/playbackcontext.h ---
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

export namespace mu::engraving {

struct PlaybackContext {
    explicit PlaybackContext(const Score *score);
    void release(loia::FnRef<void()> step);

    muse::mpe::dynamic_level_t appliable_dynamic_level(const track_idx_t track_idx, const int nominal_position_tick) const;

    loia::Pair<muse::mpe::timestamp_t, PlayingTechniqueType> playing_technique(const track_idx_t track_idx,
                                                                               const int nominal_position_tick) const;
    muse::mpe::timestamp_t find_playing_technique_timestamp(const track_idx_t track_idx, PlayingTechniqueType type,
                                                            const int start_from_tick) const;

    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::SoundPresetChangeEventList>
    sound_presets(const track_idx_t track_from, const track_idx_t track_to,
                  loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;
    muse::mpe::SoundPresetChangeEventList sound_presets(const track_idx_t track_idx, const int nominal_position_tick) const;

    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::TextArticulationEventList>
    text_articulations(const track_idx_t track_from, const track_idx_t track_to,
                       loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;
    muse::mpe::TextArticulationEvent text_articulation(const track_idx_t track_idx, const int nominal_position_tick) const;

    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::SyllableEventList>
    syllables(const track_idx_t track_from, const track_idx_t track_to,
              loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;
    muse::mpe::SyllableEvent syllable(const track_idx_t track_idx, const int nominal_position_tick) const;

    muse::mpe::DynamicAutomationLayers dynamic_level_layers(const track_idx_t track_from, const track_idx_t track_to,
                                                            loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;

    bool has_sound_flags(const track_idx_t track_from, const track_idx_t track_to) const;

    loia::Expected<bool, muse::StoreLimit> update(const track_idx_t track_from, const track_idx_t track_to, const int tick_from,
                                                  const int tick_to, bool expand_repeats = true,
                                                  loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt);
    void clear(const track_idx_t track_from, const track_idx_t track_to, const int tick_from, const int tick_to);

private:
    friend struct PlaybackContextReleaseTestAccess;
    using SoundPresetsMap = loia::FlatMap<int /*nominalPositionTick*/, muse::mpe::SoundPresetChangeEventList>;
    using SoundPresetsByTrack = loia::FlatMap<track_idx_t, SoundPresetsMap>;

    using TextArticulationMap = loia::FlatMap<int /*nominalPositionTick*/, muse::mpe::TextArticulationEvent>;
    using TextArticulationsByTrack = loia::FlatMap<track_idx_t, TextArticulationMap>;

    using SyllableMap = loia::FlatMap<int /*nominalPositionTick*/, muse::mpe::SyllableEvent>;
    using SyllablesByTrack = loia::FlatMap<track_idx_t, SyllableMap>;

    using PlayTechniquesMap = loia::FlatMap<int /*nominalPositionTick*/, mu::engraving::PlayingTechniqueType>;
    using PlayTechniquesByTrack = loia::FlatMap<track_idx_t, PlayTechniquesMap>;

    // Flags are applied in read/insertion order, with the first flag on each staff winning.
    // This preserves the Windows baseline when several all-staff flags compete for an unflagged staff.
    using SoundFlagMap = muse::Buf<loia::Pair<staff_idx_t, const SoundFlag *>>;

    void update_play_tech_map(const Part *part, const PlayTechAnnotation *annotation, const int segment_position_tick);
    void update_sound_preset_and_text_articulation_map(const Part *part, const SoundFlagMap &flags_on_segment,
                                                       const int segment_position_tick);
    void update_syllable_map(const TextBase *text, const int segment_position_tick);

    loia::Expected<void, muse::StoreLimit> handle_segment_annotations(const Segment *segment, const int segment_position_tick,
                                                                      const track_idx_t track_from, const track_idx_t track_to);
    loia::Expected<void, muse::StoreLimit> handle_segment_elements(const RepeatSegment *repeat, const Segment *segment,
                                                                   const int segment_position_tick, const track_idx_t track_from,
                                                                   const track_idx_t track_to,
                                                                   loia::Vec<const MeasureRepeat *> &found_measure_repeats);
    void handle_measure_repeats(const loia::Vec<const MeasureRepeat *> &measure_repeats, const int tick_position_offset);

    const AutomationCurve *dynamics_curve(const track_idx_t track_idx) const;

    bool has_only_one_lyrics_verse(const RepeatSegment *repeat, const track_idx_t track) const;

    const Score *score_ = nullptr;

    loia::FlatSet<track_idx_t> used_tracks_;
    mutable loia::HashMap<track_idx_t, const AutomationCurve *> dynamics_curve_by_track_;
    SoundPresetsByTrack sound_presets_by_track_;
    TextArticulationsByTrack text_articulations_by_track_;
    SyllablesByTrack syllables_by_track_;
    PlayTechniquesByTrack play_techniques_by_track_;

    loia::HashMap<const ChordRest *, int> current_verse_num_by_chord_rest_;
    loia::FlatMap<track_idx_t, loia::FlatSet<int /*tick*/>> multi_verse_lyrics_position_map_;
};

using PlaybackContextPtr = loia::Optional<loia::Arc<PlaybackContext>>;
} // namespace mu::engraving

// --- src/engraving/playback/playbackrelease.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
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
} // namespace mu::engraving

// --- src/engraving/playback/playbacksetupdataresolver.h ---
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

export namespace mu::engraving {

struct PlaybackSetupDataResolver {
    void resolve_setup_data(const Instrument *instrument, muse::mpe::PlaybackSetupData &result) const;
    void resolve_chord_symbols_setup_data(const Instrument *instrument, muse::mpe::PlaybackSetupData &result) const;
    void resolve_metronome_setup_data(muse::mpe::PlaybackSetupData &result) const;
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/glissandosrenderer.h ---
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

export namespace mu::engraving {
struct NoteEmitter;
struct NominalNoteCtx;

struct GlissandosRenderer {
    static muse::mpe::duration_t discrete_glissando_step_duration(const Note *note, const muse::mpe::duration_t note_duration);

    static void render_discrete_glissando(const Note *note, NominalNoteCtx &ctx, const NoteEmitter &emitter);
    static void render_continuous_glissando(const Note *note, NominalNoteCtx &ctx, const NoteEmitter &emitter);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/noteemitter.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
struct NominalNoteCtx;

struct BendPoint {
    muse::mpe::timestamp_t actual_timestamp;
    muse::mpe::duration_t actual_duration;
    muse::mpe::pitch_level_t nominal_pitch_level;
};

struct BendCollector {
    loia::Vec<BendPoint> points;
    loia::Optional<muse::mpe::ArticulationMap> start_articulations;
};

struct NoteEmitter {
    inline NoteEmitter(muse::mpe::TrackEvents &track, muse::mpe::timestamp_t group_timestamp, muse::mpe::FreezeProgress &progress)
        : track_(&track), progress_(&progress), group_timestamp_(group_timestamp) {}

    inline explicit NoteEmitter(BendCollector &collector) : collector_(&collector) {}

    void emit(const muse::mpe::NoteEmitInput &input, const muse::mpe::ArticulationMap &articulations,
              loia::Span<const muse::mpe::CurvePoint> custom_pitch_curve = {}) const;
    void emit(const NominalNoteCtx &ctx, bool clamp_negative_timestamp = false) const;

private:
    muse::mpe::TrackEvents *track_ = nullptr;
    muse::mpe::FreezeProgress *progress_ = nullptr;
    muse::mpe::timestamp_t group_timestamp_ = 0;
    BendCollector *collector_ = nullptr;
};
} // namespace mu::engraving

// --- src/engraving/playback/utils/arrangementutils.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
inline muse::mpe::timestamp_t timestamp_from_ticks(const Score *score, const int tick) {
    return score->tempo_timeline().utick2utime(tick) * 1000000;
}

inline int timestamp_to_tick(const Score *score, const muse::mpe::timestamp_t timestamp) {
    return score->tempo_timeline().utime2utick(timestamp / 1000000.f);
}

// Returns the pause at `tick` in microseconds, or 0
inline muse::mpe::duration_t pause_us(const Score *score, const int tick, const int tick_position_offset) {
    const TempoTimeline &timeline = score->tempo_timeline();
    const auto pause_it = timeline.pauses().find(tick + tick_position_offset);
    if (pause_it == timeline.pauses().end()) {
        return 0;
    }

    double secs = pause_it->second / timeline.tempo_multiplier().val;
    return muse::real_is_null(secs) ? 0 : secs * 1000000;
}

inline muse::mpe::duration_t duration_from_start_and_end_tick(const Score *score, const int start_tick, const int end_tick,
                                                              const int tick_position_offset) {
    muse::mpe::timestamp_t start_timestamp = timestamp_from_ticks(score, start_tick + tick_position_offset);
    muse::mpe::timestamp_t end_timestamp = timestamp_from_ticks(score, end_tick + tick_position_offset);
    muse::mpe::duration_t pause = pause_us(score, end_tick, tick_position_offset);

    return end_timestamp - start_timestamp - pause;
}

inline muse::mpe::duration_t duration_from_start_and_ticks(const Score *score, const int start_tick, const int duration_ticks,
                                                           const int tick_position_offset) {
    return duration_from_start_and_end_tick(score, start_tick, start_tick + duration_ticks, tick_position_offset);
}

inline muse::mpe::TimestampAndDuration timestamp_and_duration_from_start_and_duration_ticks(const Score *score, const int start_tick,
                                                                                            const int duration_ticks,
                                                                                            const int tick_position_offset) {
    int start_tick_with_offset = start_tick + tick_position_offset;
    muse::mpe::timestamp_t start_timestamp = timestamp_from_ticks(score, start_tick_with_offset);
    muse::mpe::timestamp_t end_timestamp = timestamp_from_ticks(score, start_tick_with_offset + duration_ticks);
    muse::mpe::duration_t pause = pause_us(score, start_tick + duration_ticks, tick_position_offset);
    muse::mpe::duration_t duration = end_timestamp - start_timestamp - pause;

    return {start_timestamp, duration};
}

inline muse::mpe::duration_t duration_from_tempo_and_ticks(const double beats_per_second, const int duration_ticks,
                                                           const int ticks_per_beat = Constants::division) {
    float beats_number = static_cast<float>(duration_ticks) / static_cast<float>(ticks_per_beat);

    return (beats_number / beats_per_second) * 1000000;
}

inline int ticks_from_tempo_and_duration(const double beats_per_second, const muse::mpe::duration_t duration,
                                         const int ticks_per_beat = Constants::division) {
    return (duration * beats_per_second * ticks_per_beat) / 1000000;
}

inline constexpr int crotchet_ticks = Constants::division;
inline constexpr int quaver_ticks = Constants::division / 2;
inline constexpr int semiquaver_ticks = Constants::division / 4;
inline constexpr int demisemiquaver_ticks = Constants::division / 8;

inline const double prestissimo_bps_bound = muse::real_round(200 /*bpm*/ / 60.f /*secs*/, 2);
inline const double presto_bps_bound = muse::real_round(168 /*bpm*/ / 60.f /*secs*/, 2);
inline const double allegro_bps_bound = muse::real_round(120 /*bpm*/ / 60.f /*secs*/, 2);
inline const double moderato_bps_bound = muse::real_round(108 /*bpm*/ / 60.f /*secs*/, 2);
inline const double andante_bps_bound = muse::real_round(76 /*bpm*/ / 60.f /*secs*/, 2);
inline const double adagio_bps_bound = muse::real_round(66 /*bpm*/ / 60.f /*secs*/, 2);
inline const double lento_bps_bound = muse::real_round(40 /*bpm*/ / 60.f /*secs*/, 2);
inline const double grave_bps_bound = muse::real_round(20 /*bpm*/ / 60.f /*secs*/, 2);
} // namespace mu::engraving

// --- src/engraving/playback/utils/pitchutils.h ---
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

export namespace mu::engraving {
inline muse::mpe::PitchClass pitch_class_from_tpc(const int tpc) {
    switch (tpc) {
        // C
        case TPC_D_BB:
        case TPC_C:
        case TPC_B_S:
        case TPC_A_SSS: return muse::mpe::PitchClass::C;
        case TPC_E_BBB:
        case TPC_D_B:
        case TPC_C_S:
        case TPC_B_SS: return muse::mpe::PitchClass::C_SHARP;

        // D
        case TPC_F_BBB:
        case TPC_E_BB:
        case TPC_D:
        case TPC_C_SS:
        case TPC_B_SSS: return muse::mpe::PitchClass::D;
        case TPC_F_BB:
        case TPC_E_B:
        case TPC_D_S:
        case TPC_C_SSS: return muse::mpe::PitchClass::D_SHARP;

        // E
        case TPC_G_BBB:
        case TPC_F_B:
        case TPC_E:
        case TPC_D_SS: return muse::mpe::PitchClass::E;

        // F
        case TPC_G_BB:
        case TPC_F:
        case TPC_E_S:
        case TPC_D_SSS: return muse::mpe::PitchClass::F;
        case TPC_A_BBB:
        case TPC_G_B:
        case TPC_F_S:
        case TPC_E_SS: return muse::mpe::PitchClass::F_SHARP;

        // G
        case TPC_A_BB:
        case TPC_G:
        case TPC_F_SS:
        case TPC_E_SSS: return muse::mpe::PitchClass::G;
        case TPC_B_BBB:
        case TPC_A_B:
        case TPC_G_S:
        case TPC_F_SSS: return muse::mpe::PitchClass::G_SHARP;

        // A
        case TPC_C_BBB:
        case TPC_B_BB:
        case TPC_A:
        case TPC_G_SS: return muse::mpe::PitchClass::A;
        case TPC_C_BB:
        case TPC_B_B:
        case TPC_A_S:
        case TPC_G_SSS: return muse::mpe::PitchClass::A_SHARP;

        // B
        case TPC_D_BBB:
        case TPC_C_B:
        case TPC_B:
        case TPC_A_SS: return muse::mpe::PitchClass::B;

        default: return muse::mpe::PitchClass::UNDEFINED;
    }
}

inline muse::mpe::octave_t actual_octave(const int nominal_octave, const muse::mpe::PitchClass nominal_pitch_class,
                                         const AccidentalVal accidental) {
    int shift = static_cast<int>(nominal_pitch_class) - static_cast<int>(accidental);

    constexpr int lower_bound = 0;
    constexpr int upper_bound = muse::mpe::steps_per_octave - 1;

    if (shift < lower_bound) {
        return static_cast<muse::mpe::octave_t>(nominal_octave + 1);
    }

    if (shift > upper_bound) {
        return static_cast<muse::mpe::octave_t>(nominal_octave - 1);
    }

    return static_cast<muse::mpe::octave_t>(nominal_octave);
}

inline muse::mpe::pitch_level_t note_pitch_level(const int note_tpc, const int note_octave, const double tuning_cents = 0.0) {
    muse::mpe::PitchClass pitch_class = pitch_class_from_tpc(note_tpc);

    double tuning_factor = tuning_cents / 100.0;

    muse::mpe::pitch_level_t result = muse::mpe::pitch_level(pitch_class, actual_octave(note_octave, pitch_class, tpc2alter(note_tpc)));
    result += tuning_factor * muse::mpe::pitch_level_step;

    return result;
}
} // namespace mu::engraving

// --- src/engraving/playback/utils/sortedtable.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {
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
} // namespace mu::engraving

// --- src/engraving/playback/mapping/keyboardssetupdataresolver.h ---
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

export namespace mu::engraving {
struct KeyboardsSetupDataResolver : SetupDataResolverBase<KeyboardsSetupDataResolver> {
    static muse::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};
} // namespace mu::engraving

// --- src/engraving/playback/mapping/percussionssetupdataresolver.h ---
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

export namespace mu::engraving {
struct PercussionsSetupDataResolver : SetupDataResolverBase<PercussionsSetupDataResolver> {
    static muse::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};
} // namespace mu::engraving

// --- src/engraving/playback/mapping/stringssetupdataresolver.h ---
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

export namespace mu::engraving {
struct StringsSetupDataResolver : SetupDataResolverBase<StringsSetupDataResolver> {
    static muse::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};
} // namespace mu::engraving

// --- src/engraving/playback/mapping/voicessetupdataresolver.h ---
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

export namespace mu::engraving {
struct VoicesSetupDataResolver : SetupDataResolverBase<VoicesSetupDataResolver> {
    static muse::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};
} // namespace mu::engraving

// --- src/engraving/playback/mapping/windssetupdataresolver.h ---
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

export namespace mu::engraving {
struct WindsSetupDataResolver : SetupDataResolverBase<WindsSetupDataResolver> {
    static muse::mpe::PlaybackSetupData do_resolve(const Instrument *instrument);
};
} // namespace mu::engraving

// --- src/engraving/playback/flatplaybackscore.h ---
// SPDX-License-Identifier: GPL-3.0-only

export namespace mu::engraving {

struct PlaybackBuildError {
    enum class Kind : loia::u8 {
        Cancelled,
        StoreLimit,
        BudgetLimit,
    };

    Kind kind = Kind::Cancelled;
    const char *message = "";
};

//! NOTE: the flat playback store of one export: one TrackEvents per legacy model track, sorted by id.
//! A track is created exactly when the legacy model creates its map entry during the shared walk
struct PlaybackScore {
    PlaybackContextPtr context;
    loia::Vec<loia::Pair<InstrumentTrackId, muse::mpe::TrackEvents>> tracks;

    //! Finds or creates the track; the reference is valid until the next track is created
    muse::mpe::TrackEvents &track(const InstrumentTrackId &id);
    const muse::mpe::TrackEvents *find(const InstrumentTrackId &id) const;
    // Drains nontrivial owners before freeing buffers. Always finishes cleanup; returns false if checkpoint cancelled.
    bool release(loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt);
};

//! Builds an export snapshot on the score's owner thread.
struct PlaybackScoreBuilder {
    // Resolved profile data, owned by this builder.
    muse::mpe::ArticulationProfileBundle profiles;
    bool play_repeats = true;
    bool metronome_enabled = false;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Test only: installed as FreezeProgress::dump_note for the whole build (new-path dump A)
    loia::UniqueFn<loia::String(const muse::mpe::TrackEvents &, const muse::mpe::NoteRecord &, const muse::mpe::ArticulationMap &) const>
        dump_note;
#endif

    // checkpoint runs between walk steps and inside the freeze loops; returning true aborts and discards
    // the partial store. charge_bytes, when set, receives incremental flat-store buffer growth in bytes
    // and returns false when the working-memory budget is exceeded. Returns StoreLimit when a buffer would
    // leave the uint32 format. An empty score gives an empty store.
    loia::Expected<PlaybackScore, PlaybackBuildError>
    build(Score *score, loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt,
          loia::Optional<loia::FnRef<bool(loia::u64)>> charge_bytes = loia::nullopt) const;
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/bendsrenderer.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::engraving {
struct RenderingContext;
struct GraceChordCtx;

struct BendsRenderer {
    static bool is_multibend_part(const Note *note);

    static void render(const Note *note, const RenderingContext &ctx, const NoteEmitter &emitter);

private:
    struct BendTimeFactors {
        float start_factor = 0.f;
        float target_factor = 1.f;
        float end_factor = 1.f;
    };

    using PitchOffsets = loia::Vec<loia::Pair<muse::mpe::timestamp_t, muse::mpe::pitch_level_t>>;
    using BendTimeFactorMap = loia::FlatMap<muse::mpe::timestamp_t, BendTimeFactors>;

    static void render_multibend(const Note *start_note, const RenderingContext &start_note_ctx, const NoteEmitter &emitter);
    static void render_note(const Note *note, const RenderingContext &ctx, const NoteEmitter &emitter);
    static void render_grace_note(const Note *note, const GraceChordCtx &ctx, const NoteEmitter &emitter);
    static void render_slight_bend(const Note *note, const GuitarBend *bend, const RenderingContext &ctx, BendCollector &collector);
    static void render_scoop(const Note *note, const GuitarBend *bend, const RenderingContext &ctx, BendCollector &collector);
    static void render_dip(const Note *note, const GuitarBend *bend, const RenderingContext &ctx, BendCollector &collector);

    static BendTimeFactors time_factors(const GuitarBend *bend);

    static RenderingContext build_rendering_context(const Note *note, const RenderingContext &initial_ctx);
    static void emit_bend(const Note *start_note, const RenderingContext &start_note_ctx, BendCollector &collector,
                          const BendTimeFactorMap &time_factor_map, const NoteEmitter &emitter);
    static loia::Vec<muse::mpe::CurvePoint> build_pitch_curve(muse::mpe::timestamp_t bend_start_time,
                                                              muse::mpe::duration_t total_bend_duration, const PitchOffsets &pitch_offsets,
                                                              const BendTimeFactorMap &time_factor_map);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderingcontext.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
struct RenderingContext {
    muse::mpe::timestamp_t nominal_timestamp = 0;
    muse::mpe::duration_t nominal_duration = 0;
    muse::mpe::dynamic_level_t nominal_dynamic_level = 0;
    int nominal_position_start_tick = 0;
    int nominal_position_end_tick = 0;
    int nominal_duration_ticks = 0;
    int position_tick_offset = 0;

    BeatsPerSecond beats_per_second = 0;
    TimeSigFrac time_signature_fraction;

    muse::mpe::ArticulationMap common_articulations;

    const Score *score = nullptr;
    const muse::mpe::ArticulationsProfilePtr profile;
    const PlaybackContextPtr playback_ctx;

    inline bool is_valid() const {
        return score && profile && playback_ctx && beats_per_second > 0 && nominal_duration > 0 && nominal_duration_ticks > 0;
    }
};

inline RenderingContext build_rendering_ctx(const Chord *chord, const int tick_position_offset,
                                            const muse::mpe::ArticulationsProfilePtr profile, const PlaybackContextPtr playback_ctx,
                                            muse::mpe::ArticulationMap articulations = {}) {
    int chord_pos_tick = chord->tick().ticks();
    int chord_duration_ticks = chord->actual_ticks().ticks();
    int chord_pos_tick_with_offset = chord_pos_tick + tick_position_offset;

    const Score *score = chord->score();

    auto chord_tn_d =
        timestamp_and_duration_from_start_and_duration_ticks(score, chord_pos_tick, chord_duration_ticks, tick_position_offset);

    BeatsPerSecond bps = score->multiplied_tempo_at_utick(chord_pos_tick_with_offset);
    TimeSigFrac time_signature_fraction = score->sigmap()->timesig(chord_pos_tick).timesig();

    RenderingContext ctx{chord_tn_d.timestamp,
                         chord_tn_d.duration,
                         (*playback_ctx)->appliable_dynamic_level(chord->track(), chord_pos_tick_with_offset),
                         chord_pos_tick,
                         chord_pos_tick + chord_duration_ticks,
                         chord_duration_ticks,
                         tick_position_offset,
                         bps,
                         time_signature_fraction,
                         loia::move(articulations),
                         score,
                         profile,
                         playback_ctx};

    return ctx;
}

struct NominalNoteCtx {
    voice_idx_t voice_idx = 0;
    staff_idx_t staff_idx = 0;
    muse::mpe::timestamp_t timestamp = 0;
    muse::mpe::duration_t duration = 0;
    BeatsPerSecond tempo = 0;
    muse::mpe::dynamic_level_t dynamic_level = 0;
    float user_velocity_fraction = 0.f;

    muse::mpe::pitch_level_t pitch_level = 0;

    const RenderingContext &chord_ctx;
    muse::mpe::ArticulationMap articulations;

    inline explicit NominalNoteCtx(const Note *note, const RenderingContext &ctx)
        : voice_idx(note->voice()), staff_idx(note->staff_idx()), timestamp(ctx.nominal_timestamp), duration(ctx.nominal_duration),
          tempo(ctx.beats_per_second), dynamic_level(ctx.nominal_dynamic_level), user_velocity_fraction(note->user_velocity_fraction()),
          pitch_level(note_pitch_level(note->playing_tpc(), note->playing_octave(), note->playing_tuning())), chord_ctx(ctx),
          articulations(ctx.common_articulations) {}

    NominalNoteCtx(const Note *, RenderingContext &&) = delete;
};

} // namespace mu::engraving

// --- src/engraving/playback/utils/expressionutils.h ---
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

export namespace mu::engraving {
inline constexpr muse::mpe::dynamic_level_t natural_dynamic_level = muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::NATURAL);

inline const auto ordinary_dynamic_levels = mu::engraving::make_sorted_table<DynamicType, muse::mpe::dynamic_level_t>(
    {{DynamicType::N, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::PPPPPPPPP)},
     {DynamicType::PPPPPP, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::PPPPPP)},
     {DynamicType::PPPPP, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::PPPPP)},
     {DynamicType::PPPP, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::PPPP)},
     {DynamicType::PPP, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::PPP)},
     {DynamicType::PP, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::PP)},
     {DynamicType::P, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::P)},
     {DynamicType::MP, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::MP)},
     {DynamicType::MF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::MF)},
     {DynamicType::F, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::F)},
     {DynamicType::FF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FF)},
     {DynamicType::FFF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FFF)},
     {DynamicType::FFFF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FFFF)},
     {DynamicType::FFFFF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FFFFF)},
     {DynamicType::FFFFFF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FFFFFF)}});

inline bool is_ordinary_dynamic_type(const DynamicType type) {
    return ::mu::engraving::ordinary_dynamic_levels.find(type) != ::mu::engraving::ordinary_dynamic_levels.cend();
}

inline muse::mpe::dynamic_level_t
dynamic_level_from_ordinary_type(const DynamicType type,
                                 const muse::mpe::dynamic_level_t def_level = ::mu::engraving::natural_dynamic_level) {
    auto search = ::mu::engraving::ordinary_dynamic_levels.find(type);
    if (search != ::mu::engraving::ordinary_dynamic_levels.cend()) {
        return search->second;
    }

    return def_level;
}

inline const auto single_note_dynamic_levels = mu::engraving::make_sorted_table<DynamicType, muse::mpe::dynamic_level_t>(
    {{DynamicType::SF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::F)},
     {DynamicType::SFZ, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::F)},
     {DynamicType::SFF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FF)},
     {DynamicType::SFFZ, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FF)},
     {DynamicType::SFFF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FFF)},
     {DynamicType::SFFFZ, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::FFF)},
     {DynamicType::RFZ, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::F)},
     {DynamicType::RF, muse::mpe::dynamic_level_from_type(muse::mpe::DynamicType::F)}});

inline bool is_single_note_dynamic_type(const DynamicType type) {
    return ::mu::engraving::single_note_dynamic_levels.find(type) != ::mu::engraving::single_note_dynamic_levels.cend();
}

inline muse::mpe::dynamic_level_t
dynamic_level_from_single_note_type(const DynamicType type,
                                    const muse::mpe::dynamic_level_t def_level = ::mu::engraving::natural_dynamic_level) {
    auto search = ::mu::engraving::single_note_dynamic_levels.find(type);
    if (search != ::mu::engraving::single_note_dynamic_levels.cend()) {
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
    mu::engraving::make_sorted_table<DynamicType, CompoundDynamic>({{DynamicType::FP, {DynamicType::F, DynamicType::P}},
                                                                    {DynamicType::PF, {DynamicType::P, DynamicType::F}},
                                                                    {DynamicType::SFP, {DynamicType::F, DynamicType::P}},
                                                                    {DynamicType::SFPP, {DynamicType::F, DynamicType::PP}}});

inline bool is_compound_dynamic_type(const DynamicType type) {
    return ::mu::engraving::compound_dynamics.find(type) != ::mu::engraving::compound_dynamics.cend();
}

inline const CompoundDynamic &compound_dynamic_from_type(const DynamicType type) {
    auto search = ::mu::engraving::compound_dynamics.find(type);
    if (search != ::mu::engraving::compound_dynamics.cend()) {
        return search->second;
    }

    static CompoundDynamic empty;
    return empty;
}

inline muse::mpe::ArticulationType articulation_from_play_tech_type(const PlayingTechniqueType technique) {
    switch (technique) {
        case PlayingTechniqueType::NATURAL: return muse::mpe::ArticulationType::STANDARD;
        case PlayingTechniqueType::PIZZICATO: return muse::mpe::ArticulationType::PIZZICATO;
        case PlayingTechniqueType::OPEN: return muse::mpe::ArticulationType::OPEN;
        case PlayingTechniqueType::MUTE: return muse::mpe::ArticulationType::MUTE;
        case PlayingTechniqueType::TREMOLO: return muse::mpe::ArticulationType::TREMOLO64TH;
        case PlayingTechniqueType::DETACHE: return muse::mpe::ArticulationType::DETACHE;
        case PlayingTechniqueType::MARTELE: return muse::mpe::ArticulationType::MARTELE;
        case PlayingTechniqueType::COL_LEGNO: return muse::mpe::ArticulationType::COL_LEGNO;
        case PlayingTechniqueType::SUL_PONTICELLO: return muse::mpe::ArticulationType::SUL_PONT;
        case PlayingTechniqueType::SUL_TASTO: return muse::mpe::ArticulationType::SUL_TASTO;
        case PlayingTechniqueType::DISTORTION: return muse::mpe::ArticulationType::DISTORTION;
        case PlayingTechniqueType::OVERDRIVE: return muse::mpe::ArticulationType::OVERDRIVE;
        case PlayingTechniqueType::HARMONICS: return muse::mpe::ArticulationType::HARMONIC;
        case PlayingTechniqueType::JAZZ_TONE: return muse::mpe::ArticulationType::JAZZ_TONE;
        case PlayingTechniqueType::VIBRATO: return muse::mpe::ArticulationType::VIBRATO;
        case PlayingTechniqueType::LEGATO: return muse::mpe::ArticulationType::LEGATO;
        case PlayingTechniqueType::HANDBELLS_SWING: return muse::mpe::ArticulationType::SWING;
        case PlayingTechniqueType::HANDBELLS_SWING_UP: return muse::mpe::ArticulationType::SWING;
        case PlayingTechniqueType::HANDBELLS_SWING_DOWN: return muse::mpe::ArticulationType::SWING;
        case PlayingTechniqueType::HANDBELLS_ECHO1: return muse::mpe::ArticulationType::ECHO;
        case PlayingTechniqueType::HANDBELLS_ECHO2: return muse::mpe::ArticulationType::ECHO;
        case PlayingTechniqueType::HANDBELLS_LV: return muse::mpe::ArticulationType::PEDAL;
        case PlayingTechniqueType::HANDBELLS_DAMP: return muse::mpe::ArticulationType::STANDARD;
        case PlayingTechniqueType::HANDBELLS_R: return muse::mpe::ArticulationType::RING;
        case PlayingTechniqueType::UNDEFINED: return muse::mpe::ArticulationType::UNDEFINED;
    }

    return muse::mpe::ArticulationType::UNDEFINED;
}

inline const muse::mpe::ArticulationTypeSet grace_note_articulation_types{
    muse::mpe::ArticulationType::ACCIACCATURA,
    muse::mpe::ArticulationType::POST_APPOGGIATURA,
    muse::mpe::ArticulationType::PRE_APPOGGIATURA,
};

inline bool is_grace_note_placed_before_principal_note(const muse::mpe::ArticulationType type) {
    return type == muse::mpe::ArticulationType::ACCIACCATURA || type == muse::mpe::ArticulationType::PRE_APPOGGIATURA;
}

//! Grace precedence when a principal carries several grace groups: before-graces win, and only the selected
//! group is rendered. Shared by the ordinary chord and the multibend renderers so they always agree.
inline constexpr loia::Array<muse::mpe::ArticulationType, 3> grace_type_precedence{
    muse::mpe::ArticulationType::PRE_APPOGGIATURA,
    muse::mpe::ArticulationType::ACCIACCATURA,
    muse::mpe::ArticulationType::POST_APPOGGIATURA,
};

//! The grace type to render for these articulations, or UNDEFINED if there is none.
inline muse::mpe::ArticulationType select_grace_type(const muse::mpe::ArticulationMap &articulations) {
    return muse::mpe::select_articulation(articulations, grace_type_precedence, [](const muse::mpe::ArticulationType type) {
        return grace_note_articulation_types.contains(type);
    });
}

inline void update_articulation_boundaries(const muse::mpe::ArticulationType type, const muse::mpe::timestamp_t nominal_timestamp,
                                           const muse::mpe::duration_t nominal_duration, muse::mpe::ArticulationMap &articulations) {
    if (articulations.empty()) {
        return;
    }

    const muse::mpe::ArticulationAppliedData &articulation_data = articulations.at(type);

    muse::mpe::timestamp_t articulation_occupied_from = nominal_timestamp - articulation_data.meta.timestamp;
    muse::mpe::timestamp_t articulation_occupied_to = nominal_timestamp + nominal_duration - articulation_data.meta.timestamp;

    articulations.update_occupied_range(type,
                                        muse::mpe::occupied_percentage(articulation_occupied_from, articulation_data.meta.overall_duration),
                                        muse::mpe::occupied_percentage(articulation_occupied_to, articulation_data.meta.overall_duration));
}
} // namespace mu::engraving

// --- src/engraving/playback/filters/filterbase.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

export namespace mu::engraving {
template <class T>
struct FilterBase {
    static bool is_item_playable(const EngravingItem *item, const RenderingContext &ctx) {
        IF_ASSERT_FAILED(item) { return false; }

        return T::is_playable(item, ctx);
    }
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/metaparserbase.h ---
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

export namespace mu::engraving {

template <class T>
struct MetaParserBase {
    static void parse(const EngravingItem *item, const RenderingContext &context, muse::mpe::ArticulationMap &result) {
        IF_ASSERT_FAILED(item) { return; }

        T::do_parse(item, context, result);
    }

protected:
    static void append_articulation_data(muse::mpe::ArticulationMeta &&meta, muse::mpe::ArticulationMap &result) {
        result.emplace(meta.type,
                       muse::mpe::ArticulationAppliedData(loia::forward<muse::mpe::ArticulationMeta>(meta), 0, muse::mpe::hundred_percent));
    }
};
} // namespace mu::engraving

// --- src/engraving/playback/playbackeventsrenderer.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
struct NoteEmitter;

struct PlaybackEventsRenderer {
    PlaybackEventsRenderer() = default;

    void render(const EngravingItem *item, const int tick_position_offset, const muse::mpe::ArticulationsProfilePtr profile,
                const PlaybackContextPtr playback_ctx, muse::mpe::TrackEvents &track, muse::mpe::FreezeProgress &progress) const;

    void render(const EngravingItem *item, const muse::mpe::timestamp_t actual_timestamp, const muse::mpe::duration_t actual_duration,
                const muse::mpe::dynamic_level_t actual_dynamic_level, const PlaybackContextPtr playback_ctx,
                const muse::mpe::ArticulationsProfilePtr profile, muse::mpe::TrackEvents &track, muse::mpe::FreezeProgress &progress) const;

    void render_chord_symbol(const Harmony *chord_symbol, const int ticks_position_offset, const muse::mpe::ArticulationsProfilePtr profile,
                             const PlaybackContextPtr playback_ctx, muse::mpe::TrackEvents &track,
                             muse::mpe::FreezeProgress &progress) const;
    void render_metronome(const Score *score, const Measure *measure, const int ticks_position_offset,
                          const muse::mpe::ArticulationsProfilePtr profile, muse::mpe::TrackEvents &track,
                          muse::mpe::FreezeProgress &progress) const;

private:
    void render_note_events(const Chord *chord, const int tick_position_offset, const muse::mpe::ArticulationsProfilePtr profile,
                            const PlaybackContextPtr playback_ctx, muse::mpe::TrackEvents &track,
                            muse::mpe::FreezeProgress &progress) const;

    void render_fixed_note_event(const Note *note, const muse::mpe::timestamp_t actual_timestamp,
                                 const muse::mpe::duration_t actual_duration, const muse::mpe::dynamic_level_t actual_dynamic_level,
                                 const PlaybackContextPtr playback_ctx, const muse::mpe::ArticulationsProfilePtr profile,
                                 const NoteEmitter &emitter) const;
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/gracechordcontext.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::engraving {

struct GraceChordCtx {
    RenderingContext principal_chord_ctx;
    //! The group of the requested type
    loia::Vec<loia::Pair<const Chord *, RenderingContext>> grace_chord_ctx_list;
    //! The after-graces when the requested type is a before-grace and the principal has both groups
    loia::Vec<loia::Pair<const Chord *, RenderingContext>> after_grace_chord_ctx_list;

    static GraceChordCtx build_ctx(const Chord *chord, const muse::mpe::ArticulationType type, const RenderingContext &ctx);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/noterenderer.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

export namespace mu::engraving {
struct NoteEmitter;

struct NoteRenderer {
    static bool should_render(const Note *note, const RenderingContext &ctx, const muse::mpe::ArticulationMap &articulations);
    static void render(const Note *note, const RenderingContext &ctx, const NoteEmitter &emitter);

private:
    static void render_partial_tie(const Note *outgoing_note, NominalNoteCtx &outgoing_note_ctx);
    static void render_normal_tie(const Note *first_note, NominalNoteCtx &first_note_ctx);
    static void add_tied_note(const NominalNoteCtx &tied_note_ctx, NominalNoteCtx &first_note_ctx);
    static void update_articulation_boundaries(const muse::mpe::timestamp_t note_timestamp, const muse::mpe::duration_t note_duration,
                                               muse::mpe::ArticulationMap &articulations);
    static void apply_swing_if_need(const Note *note, NominalNoteCtx &note_ctx);

    static NominalNoteCtx build_nominal_note_ctx(const Note *note, const RenderingContext &ctx);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/renderbase.h ---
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

export namespace mu::engraving {
struct NoteEmitter;

template <class T>
struct RenderBase {
    static bool is_able_to_render(const muse::mpe::ArticulationType &type) {
        const muse::mpe::ArticulationTypeSet &supported_types = T::supported_types();

        return supported_types.find(type) != supported_types.cend();
    }

    static void render(const EngravingItem *item, const muse::mpe::ArticulationType preferred_type, const RenderingContext &context,
                       const NoteEmitter &emitter) {
        IF_ASSERT_FAILED(item) { return; }

        T::do_render(item, preferred_type, context, emitter);
    }
};
} // namespace mu::engraving

// --- src/engraving/playback/utils/repeatutils.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
struct PartiallyTiedNoteInfo {
    const RepeatSegment *repeat = nullptr;
    const Note *note = nullptr;

    inline bool is_valid() const { return repeat && note; }
};

inline PartiallyTiedNoteInfo find_outgoing_note_in_previous_repeat(const Note *incoming_note, const RenderingContext &ctx) {
    const RepeatList &repeats = ctx.score->repeat_list();
    auto curr_repeat_it = repeats.find_repeat_segment_from_u_tick(ctx.nominal_position_start_tick + ctx.position_tick_offset);
    if (curr_repeat_it == repeats.cbegin() || curr_repeat_it == repeats.cend()) {
        return PartiallyTiedNoteInfo();
    }

    if (ctx.nominal_position_start_tick + ctx.position_tick_offset != (*curr_repeat_it)->utick) {
        return PartiallyTiedNoteInfo(); // the incoming note is not the first note in this repeat
    }

    auto prev_repeat_it = curr_repeat_it;
    --prev_repeat_it;
    const RepeatSegment *prev_repeat = (*prev_repeat_it);
    const Measure *last_measure = prev_repeat->last_measure();
    if (!last_measure) {
        return PartiallyTiedNoteInfo();
    }

    const ChordRest *last_chord_rest = last_measure->last_chord_rest(incoming_note->track());
    if (!last_chord_rest || !last_chord_rest->is_chord()) {
        return PartiallyTiedNoteInfo();
    }

    const Note *outgoing_note = to_chord(last_chord_rest)->find_note(incoming_note->pitch());
    const Tie *tie = outgoing_note ? outgoing_note->tie_for() : nullptr;
    if (tie && tie->play_spanner()) {
        return {prev_repeat, outgoing_note};
    }

    return PartiallyTiedNoteInfo();
}

inline PartiallyTiedNoteInfo find_incoming_note_in_next_repeat(const Note *outgoing_note, const RenderingContext &ctx) {
    const RepeatList &repeats = ctx.score->repeat_list();
    auto curr_repeat_it = repeats.find_repeat_segment_from_u_tick(ctx.nominal_position_start_tick + ctx.position_tick_offset);
    if (curr_repeat_it == repeats.cend()) {
        return PartiallyTiedNoteInfo();
    }

    const RepeatSegment *curr_repeat = (*curr_repeat_it);
    const int curr_repeat_last_tick = curr_repeat->utick + curr_repeat->len();
    if (ctx.nominal_position_start_tick + ctx.position_tick_offset != curr_repeat_last_tick - ctx.nominal_duration_ticks) {
        return PartiallyTiedNoteInfo(); // the outgoing note is not the last note in this repeat
    }

    auto next_repeat_it = curr_repeat_it;
    ++next_repeat_it;
    if (next_repeat_it == repeats.cend()) {
        return PartiallyTiedNoteInfo();
    }

    const RepeatSegment *next_repeat = (*next_repeat_it);
    const Measure *first_measure = next_repeat->first_measure();
    if (!first_measure) {
        return PartiallyTiedNoteInfo();
    }

    const ChordRest *first_chord_rest = first_measure->first_chord_rest(outgoing_note->track());
    if (!first_chord_rest || !first_chord_rest->is_chord()) {
        return PartiallyTiedNoteInfo();
    }

    const Note *incoming_note = to_chord(first_chord_rest)->find_note(outgoing_note->pitch());
    const Tie *tie = incoming_note ? incoming_note->tie_back() : nullptr;
    if (tie && tie->play_spanner()) {
        return {next_repeat, incoming_note};
    }

    return PartiallyTiedNoteInfo();
}

inline bool notes_in_same_repeat(const Score *score, const Note *note1, const Note *note2, const int tick_position_offset) {
    const RepeatList &repeats = score->repeat_list();
    if (repeats.size() == 1) {
        return true;
    }

    const int first_note_tick = note1->tick().ticks();
    auto repeat_it = repeats.find_repeat_segment_from_u_tick(first_note_tick + tick_position_offset);
    if (repeat_it == repeats.end()) {
        return true;
    }

    const RepeatSegment *repeat = (*repeat_it);
    const int second_note_tick = note2->tick().ticks();

    if (repeat->tick > second_note_tick || repeat->end_tick() <= second_note_tick) {
        return false;
    }

    return true;
}
} // namespace mu::engraving

// --- src/engraving/playback/filters/chordfilter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

export namespace mu::engraving {
struct ChordFilter : FilterBase<ChordFilter> {
protected:
    friend struct FilterBase<ChordFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};
} // namespace mu::engraving

// --- src/engraving/playback/filters/internal/tremolofilter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

export namespace mu::engraving {
struct TremoloFilter : FilterBase<TremoloFilter> {
protected:
    friend struct FilterBase<TremoloFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};
} // namespace mu::engraving

// --- src/engraving/playback/filters/spannerfilter.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

export namespace mu::engraving {
struct SpannerFilter : FilterBase<SpannerFilter> {
    //!HACK Unfortunately, the behavior of different types of "spanners" is not consistent in terms of
    //!     calculation of their durations. This hack would not be actual once we'll get rid of "anchors" system
    static int spanner_actual_duration_ticks(const Spanner *spanner, const int nominal_duration_ticks);
    static bool is_multi_staff_spanner(const Spanner *spanner);

protected:
    friend struct FilterBase<SpannerFilter>;
    static bool is_playable(const EngravingItem *item, const RenderingContext &ctx);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/chordarticulationsparser.h ---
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

export namespace mu::engraving {

struct ChordArticulationsParser : MetaParserBase<ChordArticulationsParser> {
    static void build_chord_articulation_map(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);

protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);

private:
    static void parse_spanners(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_articulation_symbols(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_annotations(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_tremolo(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_arpeggio(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_grace_notes(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_chord_line(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_tapping(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_breath(const Chord *chord, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/annotationsmetaparser.h ---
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

export namespace mu::engraving {
struct AnnotationsMetaParser : MetaParserBase<AnnotationsMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/arpeggiometaparser.h ---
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

export namespace mu::engraving {
struct ArpeggioMetaParser : MetaParserBase<ArpeggioMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/chordlinemetaparser.h ---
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

export namespace mu::engraving {
struct ChordLineMetaParser : MetaParserBase<ChordLineMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);

    static muse::mpe::ArticulationType chord_line_articulation_type(const ChordLineType chord_line_type);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/gracenotesmetaparser.h ---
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

export namespace mu::engraving {
struct GraceNotesMetaParser : MetaParserBase<GraceNotesMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/spannersmetaparser.h ---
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

export namespace mu::engraving {
struct SpannersMetaParser : MetaParserBase<SpannersMetaParser> {
    static bool is_able_to_parse(const EngravingItem *spanner_item);

private:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &spanner_ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/symbolsmetaparser.h ---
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

export namespace mu::engraving {
struct SymbolsMetaParser : MetaParserBase<SymbolsMetaParser> {
    static muse::mpe::ArticulationTypeSet symbol_to_articulations(SymId sym_id, OrnamentStyle ornament_style = OrnamentStyle::DEFAULT);

private:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/internal/tremolometaparser.h ---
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

export namespace mu::engraving {
struct TremoloSingleMetaParser : MetaParserBase<TremoloSingleMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};

struct TremoloTwoMetaParser : MetaParserBase<TremoloTwoMetaParser> {
protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/metaparsers/notearticulationsparser.h ---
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

export namespace mu::engraving {

struct NoteArticulationsParser : MetaParserBase<NoteArticulationsParser> {
    static void build_note_articulation_map(const Note *note, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);

    static void parse_playing_technique(const RenderingContext &ctx, const track_idx_t track_idx, muse::mpe::ArticulationMap &result,
                                        bool sustain_allowed = true);
    static void parse_ghost_note(const Note *note, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_note_head(const Note *note, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_symbols(const Note *note, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_laissez_vibrer(const Note *note, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);
    static void parse_spanners(const Note *note, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);

protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, muse::mpe::ArticulationMap &result);

private:
    static muse::mpe::ArticulationType articulation_type_by_notehead_group(const NoteHeadGroup notehead_group);
    static void append_articulations(const muse::mpe::ArticulationTypeSet &types, const RenderingContext &ctx,
                                     muse::mpe::ArticulationMap &result);
};
} // namespace mu::engraving

// --- src/engraving/playback/playbackwalk.h ---
// SPDX-License-Identifier: GPL-3.0-only

//! The score walk sends rendered events and playback context to a Store:
//!
//!   bool contains(const InstrumentTrackId &) const;           // the track already exists
//!   void touch(const InstrumentTrackId &);                    // creates the track
//!   void resolve_setup(const InstrumentTrackId &, Resolve);   // creates the track, resolve(PlaybackSetupData &)
//!   const PlaybackSetupData *find_setup(const InstrumentTrackId &) const;
//!   void apply_context(const InstrumentTrackId &, PlaybackPartData &, Walk &, bool last_track); // dynamics and context events
//!   void emit(const InstrumentTrackId &, Render);             // creates the track, render(track, progress)

export namespace mu::engraving {
//! The metronome track, present in every walk
inline const InstrumentTrackId &playback_metronome_track_id() {
    static const InstrumentTrackId id{999, loia::String("metronome")};
    return id;
}

inline InstrumentTrackId playback_chord_symbols_track_id(const ID &part_id) { return {part_id, loia::String("chord_symbols")}; }

inline bool is_playback_chord_symbols_track(const InstrumentTrackId &track_id) {
    return track_id == playback_chord_symbols_track_id(track_id.part_id);
}

//! One part's context, applied to each of the part's tracks
struct PlaybackPartData {
    inline explicit PlaybackPartData(loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) : checkpoint_(checkpoint) {}

    template <class F>
        requires(!loia::is_lvalue_reference_v<F> && !loia::SameAs<loia::remove_cvref_t<F>, loia::Optional<loia::FnRef<bool()>>> &&
                 !loia::SameAs<loia::remove_cvref_t<F>, loia::FnRef<bool()>> && !loia::SameAs<loia::remove_cvref_t<F>, loia::NullOptT>)
    explicit PlaybackPartData(F &&) = delete;

    PlaybackPartData(const PlaybackPartData &) = delete;
    PlaybackPartData &operator=(const PlaybackPartData &) = delete;

    inline ~PlaybackPartData() { loia::ignore = release(); }

    inline bool release() {
        if (sound_presets.empty() && text_articulations.empty() && syllables.empty()) return true;
        return release_playback_polled(checkpoint_, [&](const auto &step) {
            drain_playback_back(sound_presets, step);
            drain_playback_back(text_articulations, step);
            drain_playback_back(syllables, step);
        });
    }

    loia::Optional<loia::FnRef<bool()>> checkpoint_ = loia::nullopt;
    muse::mpe::DynamicAutomationLayers dynamics;
    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::SoundPresetChangeEventList> sound_presets;
    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::TextArticulationEventList> text_articulations;
    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::SyllableEventList> syllables;
};

template <class Store, class Profiles = muse::mpe::ArticulationProfileBundle>
struct PlaybackWalk {
    using ChangedTrackIdSet = InstrumentTrackIdSet;

    Score *score = nullptr;
    const PlaybackContextPtr &playback_ctx;
    const PlaybackEventsRenderer &renderer;
    const PlaybackSetupDataResolver &setup_resolver;
    const Profiles *profiles_repository = nullptr;
    loia::Optional<loia::FnRef<bool()>> checkpoint_callback = loia::nullopt;
    bool expand_repeats = true;
    bool metronome_enabled = true;
    Store &store;
    mutable bool cancelled = false;
    loia::Optional<muse::StoreLimit> limit_error;

    bool checkpoint() const {
        if (cancelled || limit_error.has_value() || store.stopped()) {
            return true;
        }
        if (checkpoint_callback && (*checkpoint_callback)()) {
            cancelled = true;
            return true;
        }
        return false;
    }

    bool update(const int tick_from, const int tick_to, const track_idx_t track_from, const track_idx_t track_to,
                ChangedTrackIdSet *track_changes = nullptr) {
        score->master_score()->set_expand_repeats(expand_repeats);
        if (!update_setup_data()) return false;
        if (!update_context(track_from, track_to, tick_from, tick_to)) return false;
        return update_events(tick_from, tick_to, track_from, track_to, track_changes);
    }

    const RepeatList &repeat_list() const {
        score->master_score()->set_expand_repeats(expand_repeats);

        return score->repeat_list();
    }

    muse::mpe::ArticulationsProfilePtr default_articulation_profile(const InstrumentTrackId &track_id) const {
        const muse::mpe::PlaybackSetupData *setup_data = store.find_setup(track_id);
        if (!setup_data) {
            return loia::nullopt;
        }

        if (!profiles_repository) {
            return loia::nullopt;
        }

        return profiles_repository->default_profile(setup_data->category);
    }

    bool update_setup_data() {
        EID score_eid = score->eid();
        if (!score_eid.is_valid()) {
            score_eid = score->assign_new_eid();
        }

        loia::Array<char, EID::max_str_size> score_id_buf{};
        const char *score_id_end = score_eid.to_chars(score_id_buf.data(), score_id_buf.data() + score_id_buf.size());
        loia::String score_id(score_id_buf.data(), static_cast<loia::usize>(score_id_end - score_id_buf.data()));

        for (const Part *part : score->parts()) {
            if (checkpoint()) return false;
            for (const auto &pair : part->instruments()) {
                if (checkpoint()) return false;
                InstrumentTrackId track_id{part->id(), pair.second->id()};
                if (!track_id.is_valid() || store.contains(track_id)) {
                    continue;
                }

                store.resolve_setup(track_id, [&](muse::mpe::PlaybackSetupData &setup_data) {
                    setup_resolver.resolve_setup_data(pair.second, setup_data);
                    setup_data.score_id = score_id;
                });
                if (store.stopped()) return false;
            }

            if (part->has_chord_symbol()) {
                InstrumentTrackId track_id = playback_chord_symbols_track_id(part->id());
                store.resolve_setup(track_id, [&](muse::mpe::PlaybackSetupData &setup_data) {
                    setup_resolver.resolve_chord_symbols_setup_data(part->instrument(), setup_data);
                    setup_data.score_id = score_id;
                });
                if (store.stopped()) return false;
            }
        }

        store.resolve_setup(playback_metronome_track_id(), [&](muse::mpe::PlaybackSetupData &setup_data) {
            setup_resolver.resolve_metronome_setup_data(setup_data);
            setup_data.score_id = score_id;
        });
        return !store.stopped();
    }

    bool update_context(const track_idx_t track_from, const track_idx_t track_to, const int tick_from, const int tick_to) {
        const auto poll = [this] { return checkpoint(); };
        const loia::FnRef<bool()> poll_ref(poll);
        const auto updated = (*playback_ctx)->update(track_from, track_to, tick_from, tick_to, expand_repeats, poll_ref);
        if (!updated.has_value()) {
            limit_error = updated.error();
            return false;
        }
        if (!*updated || checkpoint()) return false;

        for (const Part *part : score->parts()) {
            if (checkpoint()) return false;
            const TrackRange track_range = part->track_range();
            if (track_to <= track_range.start_track || track_from >= track_range.end_track) {
                continue;
            }

            InstrumentTrackIdSet track_ids = part->instrument_track_id_set();
            if (part->has_chord_symbol()) {
                track_ids.insert(playback_chord_symbols_track_id(part->id()));
            }

            if (track_ids.empty()) {
                continue;
            }

            PlaybackPartData data(poll_ref);
            data.dynamics = (*playback_ctx)->dynamic_level_layers(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;
            data.sound_presets = (*playback_ctx)->sound_presets(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;
            data.text_articulations = (*playback_ctx)->text_articulations(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;
            data.syllables = (*playback_ctx)->syllables(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;

            for (auto it = track_ids.cbegin(); it != track_ids.cend(); ++it) {
                if (checkpoint()) return false;
                auto next_it = it;
                ++next_it;
                store.apply_context(*it, data, *this, next_it == track_ids.cend());
                if (checkpoint()) return false;
            }
            if (!data.release()) {
                cancelled = true;
                return false;
            }
        }
        return true;
    }

    bool process_segment(const int tick_position_offset, const Segment *segment, const loia::FlatSet<staff_idx_t> &staff_idx_set,
                         bool is_first_chord_rest_segment_of_measure, ChangedTrackIdSet *track_changes) {
        for (const EngravingItem *item : segment->annotations()) {
            if (checkpoint()) return false;
            if (!item || !item->part()) {
                continue;
            }

            const Harmony *chord_symbol = find_chord_symbol(item);
            if (!chord_symbol) {
                continue;
            }

            staff_idx_t staff_idx = item->staff_idx();
            if (staff_idx_set.find(staff_idx) == staff_idx_set.cend()) {
                continue;
            }

            InstrumentTrackId track_id = playback_chord_symbols_track_id(item->part()->id());

            muse::mpe::ArticulationsProfilePtr profile = default_articulation_profile(track_id);
            if (!profile) {
                LOGE() << "unsupported instrument family: " << item->part()->id().to_uint64();
                continue;
            }

            if (chord_symbol->play()) {
                store.emit(track_id, [&](auto &track, auto &progress) {
                    renderer.render_chord_symbol(chord_symbol, tick_position_offset, profile, playback_ctx, track, progress);
                });
                if (store.stopped()) return false;
            }

            collect_changes_tracks(track_id, track_changes);
        }

        if (segment->is_time_tick_type()) {
            return true; // optimization: search only for annotations
        }

        for (const EngravingItem *item : segment->elist()) {
            if (checkpoint()) return false;
            if (!item || !item->is_chord_rest() || !item->part()) {
                continue;
            }

            staff_idx_t staff_idx = item->staff_idx();
            if (staff_idx_set.find(staff_idx) == staff_idx_set.cend()) {
                continue;
            }

            InstrumentTrackId track_id = id_key(item);

            if (!track_id.is_valid()) {
                continue;
            }

            if (is_first_chord_rest_segment_of_measure) {
                if (item->is_measure_repeat()) {
                    const MeasureRepeat *measure_repeat = to_measure_repeat(item);
                    const Measure *current_measure = measure_repeat->measure();

                    if (!process_measure_repeat(tick_position_offset, measure_repeat, current_measure, staff_idx, track_changes)) {
                        return false;
                    }

                    continue;
                } else if (item->voice() == 0) {
                    const Measure *current_measure = segment->measure();

                    if (current_measure->measure_repeat_count(staff_idx) > 0) {
                        const MeasureRepeat *measure_repeat = current_measure->measure_repeat_element(staff_idx);

                        if (!process_measure_repeat(tick_position_offset, measure_repeat, current_measure, staff_idx, track_changes)) {
                            return false;
                        }
                        continue;
                    }
                }
            }

            if (item->is_rest_family()) {
                continue;
            }

            muse::mpe::ArticulationsProfilePtr profile = default_articulation_profile(track_id);
            if (!profile) {
                LOGE() << "unsupported instrument family: " << item->part()->id().to_uint64();
                continue;
            }

            store.emit(track_id, [&](auto &track, auto &progress) {
                renderer.render(item, tick_position_offset, profile, playback_ctx, track, progress);
            });
            if (store.stopped()) return false;

            collect_changes_tracks(track_id, track_changes);
        }
        return true;
    }

    bool process_measure_repeat(const int tick_position_offset, const MeasureRepeat *measure_repeat, const Measure *current_measure,
                                const staff_idx_t staff_idx, ChangedTrackIdSet *track_changes) {
        if (!measure_repeat || !current_measure) {
            return true;
        }

        const Measure *referring_measure = measure_repeat->referring_measure(current_measure);
        if (!referring_measure) {
            return true;
        }

        IF_ASSERT_FAILED(referring_measure != current_measure) { return true; }

        int current_measure_tick = current_measure->tick().ticks();
        int referring_measure_tick = referring_measure->tick().ticks();
        int repeat_position_tick_offset = current_measure_tick - referring_measure_tick;
        int tick_from = tick_position_offset + repeat_position_tick_offset;

        loia::FlatSet<staff_idx_t> staff_to_process_idx_set;
        staff_to_process_idx_set.insert(staff_idx);
        int chord_rest_segment_num = -1;

        for (const Segment *seg = referring_measure->first(); seg; seg = seg->next()) {
            if (checkpoint()) return false;
            if (!seg->is_chord_rest_type() && !seg->is_time_tick_type()) {
                continue;
            }

            if (seg->is_chord_rest_type()) {
                chord_rest_segment_num++;
            }

            if (!process_segment(tick_from, seg, staff_to_process_idx_set, chord_rest_segment_num == 0, track_changes)) {
                return false;
            }
        }
        return true;
    }

    bool update_events(const int tick_from, const int tick_to, const track_idx_t track_from, const track_idx_t track_to,
                       ChangedTrackIdSet *track_changes = nullptr) {

        const auto dom_staves = score->staff_idx_set_from_range(track_from, track_to, [](const Staff &staff) {
            return staff.is_primary_staff(); // skip linked staves
        });
        if (const auto grown = muse::try_checked_grow<staff_idx_t>(0, dom_staves.size()); !grown) {
            limit_error = grown.error();
            return false;
        }
        loia::FlatSet<staff_idx_t> staff_to_process_idx_set(dom_staves.begin(), dom_staves.end());

        const muse::mpe::ArticulationsProfilePtr metronome_profile = default_articulation_profile(playback_metronome_track_id());
        // Keep an empty metronome track even when metronome rendering is disabled.
        store.touch(playback_metronome_track_id());
        if (store.stopped()) return false;

        for (const RepeatSegment *repeat_segment : repeat_list()) {
            if (checkpoint()) return false;
            int tick_position_offset = repeat_segment->utick - repeat_segment->tick;
            int repeat_start_tick = repeat_segment->tick;
            int repeat_end_tick = repeat_segment->end_tick();

            if (repeat_start_tick > tick_to || repeat_end_tick <= tick_from) {
                continue;
            }

            for (const Measure *measure : repeat_segment->measure_list()) {
                if (checkpoint()) return false;
                int measure_start_tick = measure->tick().ticks();
                int measure_end_tick = measure->end_tick().ticks();

                if (measure_start_tick > tick_to || measure_end_tick <= tick_from) {
                    continue;
                }

                int chord_rest_segment_num = -1;

                for (const Segment *segment = measure->first(); segment; segment = segment->next()) {
                    if (checkpoint()) return false;
                    if (!segment->is_chord_rest_type() && !segment->is_time_tick_type()) {
                        continue;
                    }

                    int segment_start_tick = segment->tick().ticks();
                    // Segment::ticks() is a spacing interval produced from visible
                    // layout shapes. Bound this source event group by the next
                    // musical segment instead, including the first unplaced chord.
                    int segment_end_tick = measure_end_tick;
                    for (const Segment *next = segment->next(); next; next = next->next()) {
                        if (!next->is_chord_rest_type() && !next->is_time_tick_type()) continue;
                        const int next_tick = next->tick().ticks();
                        if (next_tick > segment_start_tick) {
                            segment_end_tick = next_tick;
                            break;
                        }
                    }

                    if (segment_start_tick > tick_to || segment_end_tick <= tick_from) {
                        continue;
                    }

                    if (segment->is_chord_rest_type()) {
                        chord_rest_segment_num++;
                    }

                    if (!process_segment(tick_position_offset, segment, staff_to_process_idx_set, chord_rest_segment_num == 0,
                                         track_changes)) {
                        return false;
                    }
                }

                if (metronome_enabled) {
                    store.emit(playback_metronome_track_id(), [&](auto &track, auto &progress) {
                        renderer.render_metronome(score, measure, tick_position_offset, metronome_profile, track, progress);
                    });
                    if (store.stopped()) return false;
                    collect_changes_tracks(playback_metronome_track_id(), track_changes);
                }
            }
        }
        return true;
    }

    InstrumentTrackId id_key(const EngravingItem *item) const {
        if (item->is_harmony()) {
            return playback_chord_symbols_track_id(item->part()->id());
        }

        return make_instrument_track_id(item);
    }

    static const Harmony *find_chord_symbol(const EngravingItem *item) {
        if (item->is_harmony()) {
            return to_harmony(item);
        } else if (item->is_fret_diagram()) {
            return to_fret_diagram(item)->harmony();
        }

        return nullptr;
    }

    static void collect_changes_tracks(const InstrumentTrackId &track_id, ChangedTrackIdSet *result) {
        if (!result) {
            return;
        }

        result->insert(track_id);
    }
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/arpeggiorenderer.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

export namespace mu::engraving {
struct ArpeggioRenderer : RenderBase<ArpeggioRenderer> {
    static const muse::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const muse::mpe::ArticulationType preferred_type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/chordarticulationsrenderer.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

export namespace mu::engraving {
struct ChordArticulationsRenderer : RenderBase<ChordArticulationsRenderer> {
    static const muse::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const muse::mpe::ArticulationType type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);

private:
    static void render_chord(const Chord *chord, const RenderingContext &ctx, const NoteEmitter &emitter);
    static void render_chord_with_grace_chords(const Chord *chord, const muse::mpe::ArticulationType type, const RenderingContext &ctx,
                                               const NoteEmitter &emitter);
    static bool render_chord_articulations(const Chord *chord, const RenderingContext &ctx, const NoteEmitter &emitter);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/ornamentsrenderer.h ---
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

export namespace mu::engraving {
struct DisclosurePattern;

struct OrnamentsRenderer : RenderBase<OrnamentsRenderer> {
    static const muse::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const muse::mpe::ArticulationType preferred_type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);

private:
    static void apply_tied_notes_duration(const Note *note, const muse::mpe::ArticulationType ornament_type, RenderingContext &ctx);

    static void convert(const muse::mpe::ArticulationType type, const DisclosurePattern &pattern, NominalNoteCtx &&note_ctx,
                        const NoteEmitter &emitter);

    static int alterations_number_by_tempo(const double beats_per_seconds, const int principal_note_duration_ticks,
                                           const DisclosurePattern &pattern);

    static void create_events(const muse::mpe::ArticulationType type, NominalNoteCtx &note_ctx, const int alterations_count,
                              const int available_duration_ticks, const int overall_duration_ticks,
                              const loia::Vec<muse::mpe::pitch_level_t> &pitch_offsets, const NoteEmitter &emitter);
};
} // namespace mu::engraving

// --- src/engraving/playback/renderers/tremolorenderer.h ---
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

export namespace mu::engraving {
struct TremoloRenderer : RenderBase<TremoloRenderer> {
    static const muse::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const muse::mpe::ArticulationType preferred_type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);

private:
    using TremoloTimeCache = loia::HashMap<const Note *, muse::mpe::TimestampAndDuration>;

    static int step_duration_ticks(const Chord *chord, int tremolo_lines);
    static void build_and_append_events(const Chord *chord, const muse::mpe::ArticulationType type, const int step_duration_ticks,
                                        const int start_tick, const RenderingContext &ctx, TremoloTimeCache &tremolo_cache,
                                        const NoteEmitter &emitter);
    static const muse::mpe::TimestampAndDuration &tremolo_time_and_duration(const Note *note, const RenderingContext &ctx,
                                                                            TremoloTimeCache &cache);
};
} // namespace mu::engraving
