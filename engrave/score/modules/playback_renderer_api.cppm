// SPDX-License-Identifier: GPL-3.0-only
module;
#include "engrave/base/macros/global.h"

export module engrave.engraving.playback:renderer_api;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :utils;
import :context;

export namespace engrave::score {

struct RenderingContext {
    engrave::base::mpe::timestamp_t nominal_timestamp = 0;
    engrave::base::mpe::duration_t nominal_duration = 0;
    engrave::base::mpe::dynamic_level_t nominal_dynamic_level = 0;
    int nominal_position_start_tick = 0;
    int nominal_position_end_tick = 0;
    int nominal_duration_ticks = 0;
    int position_tick_offset = 0;

    BeatsPerSecond beats_per_second = 0;
    TimeSigFrac time_signature_fraction;

    engrave::base::mpe::ArticulationMap common_articulations;

    const Score *score = nullptr;
    const engrave::base::mpe::ArticulationsProfilePtr profile;
    const PlaybackContextPtr playback_ctx;

    inline bool is_valid() const {
        return score && profile && playback_ctx && beats_per_second > 0 && nominal_duration > 0 && nominal_duration_ticks > 0;
    }
};

inline RenderingContext build_rendering_ctx(const Chord *chord, const int tick_position_offset,
                                            const engrave::base::mpe::ArticulationsProfilePtr profile,
                                            const PlaybackContextPtr playback_ctx, engrave::base::mpe::ArticulationMap articulations = {}) {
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

inline engrave::base::mpe::NoteAttack note_attack(const Note *note) {
    using engrave::base::mpe::NoteAttack;
    if (note->dead_note()) return NoteAttack::DEAD;
    return note->ghost() ? NoteAttack::GHOST : NoteAttack::NORMAL;
}

struct NominalNoteCtx {
    voice_idx_t voice_idx = 0;
    staff_idx_t staff_idx = 0;
    engrave::base::mpe::timestamp_t timestamp = 0;
    engrave::base::mpe::duration_t duration = 0;
    BeatsPerSecond tempo = 0;
    engrave::base::mpe::dynamic_level_t dynamic_level = 0;
    float user_velocity_fraction = 0.f;
    engrave::base::mpe::NoteAttack attack;

    engrave::base::mpe::pitch_level_t pitch_level = 0;

    const RenderingContext &chord_ctx;
    engrave::base::mpe::ArticulationMap articulations;

    inline explicit NominalNoteCtx(const Note *note, const RenderingContext &ctx)
        : voice_idx(note->voice()), staff_idx(note->staff_idx()), timestamp(ctx.nominal_timestamp), duration(ctx.nominal_duration),
          tempo(ctx.beats_per_second), dynamic_level(ctx.nominal_dynamic_level), user_velocity_fraction(note->user_velocity_fraction()),
          attack(note_attack(note)), pitch_level(note_pitch_level(note->playing_tpc(), note->playing_octave(), note->playing_tuning())),
          chord_ctx(ctx), articulations(ctx.common_articulations) {}

    NominalNoteCtx(const Note *, RenderingContext &&) = delete;
};

struct BendPoint {
    engrave::base::mpe::timestamp_t actual_timestamp;
    engrave::base::mpe::duration_t actual_duration;
    engrave::base::mpe::pitch_level_t nominal_pitch_level;
};

struct BendCollector {
    loia::Vec<BendPoint> points;
    loia::Optional<engrave::base::mpe::ArticulationMap> start_articulations;
};

struct NoteEmitter {
    inline NoteEmitter(engrave::base::mpe::TrackEvents &track, engrave::base::mpe::timestamp_t group_timestamp,
                       engrave::base::mpe::FreezeProgress &progress)
        : track_(&track), progress_(&progress), group_timestamp_(group_timestamp) {}

    inline explicit NoteEmitter(BendCollector &collector) : collector_(&collector) {}

    void emit(const engrave::base::mpe::NoteEmitInput &input, const engrave::base::mpe::ArticulationMap &articulations,
              loia::Span<const engrave::base::mpe::CurvePoint> custom_pitch_curve = {}) const;
    void emit(const NominalNoteCtx &ctx, bool clamp_negative_timestamp = false) const;

private:
    engrave::base::mpe::TrackEvents *track_ = nullptr;
    engrave::base::mpe::FreezeProgress *progress_ = nullptr;
    engrave::base::mpe::timestamp_t group_timestamp_ = 0;
    BendCollector *collector_ = nullptr;
};

struct GraceChordCtx {
    RenderingContext principal_chord_ctx;
    //! The group of the requested type
    loia::Vec<loia::Pair<const Chord *, RenderingContext>> grace_chord_ctx_list;
    //! The after-graces when the requested type is a before-grace and the principal has both groups
    loia::Vec<loia::Pair<const Chord *, RenderingContext>> after_grace_chord_ctx_list;

    static GraceChordCtx build_ctx(const Chord *chord, const engrave::base::mpe::ArticulationType type, const RenderingContext &ctx);
};

template <class T>
struct MetaParserBase {
    static void parse(const EngravingItem *item, const RenderingContext &context, engrave::base::mpe::ArticulationMap &result) {
        IF_ASSERT_FAILED(item) { return; }

        T::do_parse(item, context, result);
    }

protected:
    static void append_articulation_data(engrave::base::mpe::ArticulationMeta &&meta, engrave::base::mpe::ArticulationMap &result) {
        result.emplace(meta.type, engrave::base::mpe::ArticulationAppliedData(loia::forward<engrave::base::mpe::ArticulationMeta>(meta), 0,
                                                                              engrave::base::mpe::hundred_percent));
    }
};

struct ChordArticulationsParser : MetaParserBase<ChordArticulationsParser> {
    static void build_chord_articulation_map(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);

protected:
    friend MetaParserBase;

    static void do_parse(const EngravingItem *item, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);

private:
    static void parse_spanners(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_articulation_symbols(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_annotations(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_tremolo(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_arpeggio(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_grace_notes(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_chord_line(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_tapping(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
    static void parse_breath(const Chord *chord, const RenderingContext &ctx, engrave::base::mpe::ArticulationMap &result);
};

template <class T>
struct RenderBase {
    static bool is_able_to_render(const engrave::base::mpe::ArticulationType &type) {
        const engrave::base::mpe::ArticulationTypeSet &supported_types = T::supported_types();

        return supported_types.find(type) != supported_types.cend();
    }

    static void render(const EngravingItem *item, const engrave::base::mpe::ArticulationType preferred_type,
                       const RenderingContext &context, const NoteEmitter &emitter) {
        IF_ASSERT_FAILED(item) { return; }

        T::do_render(item, preferred_type, context, emitter);
    }
};

struct BendsRenderer {
    static bool is_multibend_part(const Note *note);

    static void render(const Note *note, const RenderingContext &ctx, const NoteEmitter &emitter);

private:
    struct BendTimeFactors {
        float start_factor = 0.f;
        float target_factor = 1.f;
        float end_factor = 1.f;
    };

    using PitchOffsets = loia::Vec<loia::Pair<engrave::base::mpe::timestamp_t, engrave::base::mpe::pitch_level_t>>;
    using BendTimeFactorMap = loia::FlatMap<engrave::base::mpe::timestamp_t, BendTimeFactors>;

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
    static loia::Vec<engrave::base::mpe::CurvePoint> build_pitch_curve(engrave::base::mpe::timestamp_t bend_start_time,
                                                                       engrave::base::mpe::duration_t total_bend_duration,
                                                                       const PitchOffsets &pitch_offsets,
                                                                       const BendTimeFactorMap &time_factor_map);
};

struct ChordArticulationsRenderer : RenderBase<ChordArticulationsRenderer> {
    static const engrave::base::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const engrave::base::mpe::ArticulationType type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);

private:
    static void render_chord(const Chord *chord, const RenderingContext &ctx, const NoteEmitter &emitter);
    static void render_chord_with_grace_chords(const Chord *chord, const engrave::base::mpe::ArticulationType type,
                                               const RenderingContext &ctx, const NoteEmitter &emitter);
    static bool render_chord_articulations(const Chord *chord, const RenderingContext &ctx, const NoteEmitter &emitter);
};

struct PlaybackEventsRenderer {
    PlaybackEventsRenderer() = default;

    void render(const EngravingItem *item, const int tick_position_offset, const engrave::base::mpe::ArticulationsProfilePtr profile,
                const PlaybackContextPtr playback_ctx, engrave::base::mpe::TrackEvents &track,
                engrave::base::mpe::FreezeProgress &progress) const;

    void render(const EngravingItem *item, const engrave::base::mpe::timestamp_t actual_timestamp,
                const engrave::base::mpe::duration_t actual_duration, const engrave::base::mpe::dynamic_level_t actual_dynamic_level,
                const PlaybackContextPtr playback_ctx, const engrave::base::mpe::ArticulationsProfilePtr profile,
                engrave::base::mpe::TrackEvents &track, engrave::base::mpe::FreezeProgress &progress) const;

    void render_chord_symbol(const Harmony *chord_symbol, const int ticks_position_offset,
                             const engrave::base::mpe::ArticulationsProfilePtr profile, const PlaybackContextPtr playback_ctx,
                             engrave::base::mpe::TrackEvents &track, engrave::base::mpe::FreezeProgress &progress) const;
    void render_metronome(const Score *score, const Measure *measure, const int ticks_position_offset,
                          const engrave::base::mpe::ArticulationsProfilePtr profile, engrave::base::mpe::TrackEvents &track,
                          engrave::base::mpe::FreezeProgress &progress) const;

private:
    void render_note_events(const Chord *chord, const int tick_position_offset, const engrave::base::mpe::ArticulationsProfilePtr profile,
                            const PlaybackContextPtr playback_ctx, engrave::base::mpe::TrackEvents &track,
                            engrave::base::mpe::FreezeProgress &progress) const;

    void render_fixed_note_event(const Note *note, const engrave::base::mpe::timestamp_t actual_timestamp,
                                 const engrave::base::mpe::duration_t actual_duration,
                                 const engrave::base::mpe::dynamic_level_t actual_dynamic_level, const PlaybackContextPtr playback_ctx,
                                 const engrave::base::mpe::ArticulationsProfilePtr profile, const NoteEmitter &emitter) const;
};

} // namespace engrave::score
