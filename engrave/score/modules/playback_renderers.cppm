// SPDX-License-Identifier: GPL-3.0-only
module engrave.engraving.playback:renderers;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :renderer_api;

namespace engrave::score {

struct GlissandosRenderer {
    static engrave::base::mpe::duration_t discrete_glissando_step_duration(const Note *note,
                                                                           const engrave::base::mpe::duration_t note_duration);

    static void render_discrete_glissando(const Note *note, NominalNoteCtx &ctx, const NoteEmitter &emitter);
    static void render_continuous_glissando(const Note *note, NominalNoteCtx &ctx, const NoteEmitter &emitter);
};

struct NoteRenderer {
    static bool should_render(const Note *note, const RenderingContext &ctx, const engrave::base::mpe::ArticulationMap &articulations);
    static void render(const Note *note, const RenderingContext &ctx, const NoteEmitter &emitter);

private:
    static void render_partial_tie(const Note *outgoing_note, NominalNoteCtx &outgoing_note_ctx);
    static void render_normal_tie(const Note *first_note, NominalNoteCtx &first_note_ctx);
    static void add_tied_note(const NominalNoteCtx &tied_note_ctx, NominalNoteCtx &first_note_ctx);
    static void update_articulation_boundaries(const engrave::base::mpe::timestamp_t note_timestamp,
                                               const engrave::base::mpe::duration_t note_duration,
                                               engrave::base::mpe::ArticulationMap &articulations);
    static void apply_swing_if_need(const Note *note, NominalNoteCtx &note_ctx);

    static NominalNoteCtx build_nominal_note_ctx(const Note *note, const RenderingContext &ctx);
};

struct ArpeggioRenderer : RenderBase<ArpeggioRenderer> {
    static const engrave::base::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const engrave::base::mpe::ArticulationType preferred_type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);
};

struct DisclosurePattern;

struct OrnamentsRenderer : RenderBase<OrnamentsRenderer> {
    static const engrave::base::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const engrave::base::mpe::ArticulationType preferred_type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);

private:
    static void apply_tied_notes_duration(const Note *note, const engrave::base::mpe::ArticulationType ornament_type,
                                          RenderingContext &ctx);

    static void convert(const engrave::base::mpe::ArticulationType type, const DisclosurePattern &pattern, NominalNoteCtx &&note_ctx,
                        const NoteEmitter &emitter);

    static int alterations_number_by_tempo(const double beats_per_seconds, const int principal_note_duration_ticks,
                                           const DisclosurePattern &pattern);

    static void create_events(const engrave::base::mpe::ArticulationType type, NominalNoteCtx &note_ctx, const int alterations_count,
                              const int available_duration_ticks, const int overall_duration_ticks,
                              const loia::Vec<engrave::base::mpe::pitch_level_t> &pitch_offsets, const NoteEmitter &emitter);
};

struct TremoloRenderer : RenderBase<TremoloRenderer> {
    static const engrave::base::mpe::ArticulationTypeSet &supported_types();

    static void do_render(const EngravingItem *item, const engrave::base::mpe::ArticulationType preferred_type, const RenderingContext &ctx,
                          const NoteEmitter &emitter);

private:
    using TremoloTimeCache = loia::HashMap<const Note *, engrave::base::mpe::TimestampAndDuration>;

    static int step_duration_ticks(const Chord *chord, int tremolo_lines);
    static void build_and_append_events(const Chord *chord, const engrave::base::mpe::ArticulationType type, const int step_duration_ticks,
                                        const int start_tick, const RenderingContext &ctx, TremoloTimeCache &tremolo_cache,
                                        const NoteEmitter &emitter);
    static const engrave::base::mpe::TimestampAndDuration &tremolo_time_and_duration(const Note *note, const RenderingContext &ctx,
                                                                                     TremoloTimeCache &cache);
};

} // namespace engrave::score
