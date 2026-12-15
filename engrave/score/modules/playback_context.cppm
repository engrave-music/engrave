// SPDX-License-Identifier: GPL-3.0-only
export module engrave.engraving.playback:context;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :utils;

export extern "C++" {
    namespace engrave::score {
    struct PlaybackContextReleaseTestAccess;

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
            staff_idx_t staff_idx_from = engrave::base::nidx;
            staff_idx_t staff_idx_to = engrave::base::nidx;
            bool include_tempo = false;
            bool include_dynamics = false;
        };

        struct StaffRange {
            StaffRange(const Score *score, staff_idx_t staff_idx_from, staff_idx_t staff_idx_to);

            staff_idx_t from = 0;
            staff_idx_t to = 0;
            bool is_full = true;
            loia::BTreeSet<engrave::base::ID> staff_ids; // only populated when !isFull

            bool contains(staff_idx_t staff_idx) const;
            bool contains(const engrave::base::ID &staff_id) const;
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
    } // namespace engrave::score
} // extern "C++"

export namespace engrave::score {

struct PlaybackContext {
    explicit PlaybackContext(const Score *score);
    void release(loia::FnRef<void()> step);

    engrave::base::mpe::dynamic_level_t appliable_dynamic_level(const track_idx_t track_idx, const int nominal_position_tick) const;

    loia::Pair<engrave::base::mpe::timestamp_t, PlayingTechniqueType> playing_technique(const track_idx_t track_idx,
                                                                                        const int nominal_position_tick) const;
    engrave::base::mpe::timestamp_t find_playing_technique_timestamp(const track_idx_t track_idx, PlayingTechniqueType type,
                                                                     const int start_from_tick) const;

    loia::FlatMap<engrave::base::mpe::timestamp_t, engrave::base::mpe::SoundPresetChangeEventList>
    sound_presets(const track_idx_t track_from, const track_idx_t track_to,
                  loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;
    engrave::base::mpe::SoundPresetChangeEventList sound_presets(const track_idx_t track_idx, const int nominal_position_tick) const;

    loia::FlatMap<engrave::base::mpe::timestamp_t, engrave::base::mpe::TextArticulationEventList>
    text_articulations(const track_idx_t track_from, const track_idx_t track_to,
                       loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;
    engrave::base::mpe::TextArticulationEvent text_articulation(const track_idx_t track_idx, const int nominal_position_tick) const;

    loia::FlatMap<engrave::base::mpe::timestamp_t, engrave::base::mpe::SyllableEventList>
    syllables(const track_idx_t track_from, const track_idx_t track_to,
              loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;
    engrave::base::mpe::SyllableEvent syllable(const track_idx_t track_idx, const int nominal_position_tick) const;

    engrave::base::mpe::DynamicAutomationLayers dynamic_level_layers(const track_idx_t track_from, const track_idx_t track_to,
                                                                     loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) const;

    bool has_sound_flags(const track_idx_t track_from, const track_idx_t track_to) const;

    loia::Expected<bool, engrave::base::StoreLimit> update(const track_idx_t track_from, const track_idx_t track_to, const int tick_from,
                                                           const int tick_to, bool expand_repeats = true,
                                                           loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt);
    void clear(const track_idx_t track_from, const track_idx_t track_to, const int tick_from, const int tick_to);

private:
    friend struct PlaybackContextReleaseTestAccess;
    using SoundPresetsMap = loia::FlatMap<int /*nominalPositionTick*/, engrave::base::mpe::SoundPresetChangeEventList>;
    using SoundPresetsByTrack = loia::FlatMap<track_idx_t, SoundPresetsMap>;

    using TextArticulationMap = loia::FlatMap<int /*nominalPositionTick*/, engrave::base::mpe::TextArticulationEvent>;
    using TextArticulationsByTrack = loia::FlatMap<track_idx_t, TextArticulationMap>;

    using SyllableMap = loia::FlatMap<int /*nominalPositionTick*/, engrave::base::mpe::SyllableEvent>;
    using SyllablesByTrack = loia::FlatMap<track_idx_t, SyllableMap>;

    using PlayTechniquesMap = loia::FlatMap<int /*nominalPositionTick*/, engrave::score::PlayingTechniqueType>;
    using PlayTechniquesByTrack = loia::FlatMap<track_idx_t, PlayTechniquesMap>;

    // Flags are applied in read/insertion order, with the first flag on each staff winning.
    // This preserves the Windows baseline when several all-staff flags compete for an unflagged staff.
    using SoundFlagMap = engrave::base::Buf<loia::Pair<staff_idx_t, const SoundFlag *>>;

    void update_play_tech_map(const Part *part, const PlayTechAnnotation *annotation, const int segment_position_tick);
    void update_sound_preset_and_text_articulation_map(const Part *part, const SoundFlagMap &flags_on_segment,
                                                       const int segment_position_tick);
    void update_syllable_map(const TextBase *text, const int segment_position_tick);

    loia::Expected<void, engrave::base::StoreLimit> handle_segment_annotations(const Segment *segment, const int segment_position_tick,
                                                                               const track_idx_t track_from, const track_idx_t track_to);
    loia::Expected<void, engrave::base::StoreLimit> handle_segment_elements(const RepeatSegment *repeat, const Segment *segment,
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

struct PlaybackBuildError {
    enum class Kind : loia::u8 {
        Cancelled,
        StoreLimit,
        BudgetLimit,
    };

    Kind kind = Kind::Cancelled;
    const char *message = "";
};

// A missing scope builds the full model. An empty selection keeps only the metronome entry.
using PlaybackScope = InstrumentTrackIdSet;

// One export's repeat-expanded MPE tracks, sorted by id.
struct PlaybackScore {
    PlaybackContextPtr context;
    loia::Vec<loia::Pair<InstrumentTrackId, engrave::base::mpe::TrackEvents>> tracks;
    loia::usize renderer_calls = 0;

    //! Finds or creates the track; the reference is valid until the next track is created
    engrave::base::mpe::TrackEvents &track(const InstrumentTrackId &id);
    const engrave::base::mpe::TrackEvents *find(const InstrumentTrackId &id) const;
    // Drains nontrivial owners before freeing buffers. Always finishes cleanup; returns false if checkpoint cancelled.
    bool release(loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt);
};

//! Builds an export snapshot on the score's owner thread.
struct PlaybackScoreBuilder {
    // Resolved profile data, owned by this builder.
    engrave::base::mpe::ArticulationProfileBundle profiles;
    bool play_repeats = true;
    bool metronome_enabled = false;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Test only: installed as FreezeProgress::dump_note for the whole build (new-path dump A)
    loia::UniqueFn<loia::String(const engrave::base::mpe::TrackEvents &, const engrave::base::mpe::NoteRecord &,
                                const engrave::base::mpe::ArticulationMap &) const>
        dump_note;
#endif

    // checkpoint runs between walk steps and inside the freeze loops; returning true aborts and discards
    // the partial store. charge_bytes, when set, receives incremental flat-store buffer growth in bytes
    // and returns false when the working-memory budget is exceeded. Returns StoreLimit when a buffer would
    // leave the uint32 format. Even a measureless score retains the empty metronome entry.
    loia::Expected<PlaybackScore, PlaybackBuildError> build(Score *score, loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt,
                                                            loia::Optional<loia::FnRef<bool(loia::u64)>> charge_bytes = loia::nullopt,
                                                            const loia::Optional<PlaybackScope> &scope = loia::nullopt) const;
};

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
    engrave::base::mpe::DynamicAutomationLayers dynamics;
    loia::FlatMap<engrave::base::mpe::timestamp_t, engrave::base::mpe::SoundPresetChangeEventList> sound_presets;
    loia::FlatMap<engrave::base::mpe::timestamp_t, engrave::base::mpe::TextArticulationEventList> text_articulations;
    loia::FlatMap<engrave::base::mpe::timestamp_t, engrave::base::mpe::SyllableEventList> syllables;
};

} // namespace engrave::score
