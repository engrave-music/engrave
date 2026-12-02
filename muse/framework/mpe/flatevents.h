// SPDX-License-Identifier: GPL-3.0-only
#pragma once

//! NOTE: the flat MPE store (playback DoD design 4.1). One TrackEvents holds a track's frozen
//! playback events as plain records in emission order: every record carries its legacy group
//! key (the renderer's group timestamp) and a per-track emission ordinal shared by notes, cold
//! events and empty groups, so a stable order by (group, seq) is the legacy map order. Owner thread only

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <variant>

#include <base/optional.h>
#include <base/span.h>
#include <base/traits.h>
#include <base/vec.h>

#include "events.h"
#include "flatmap.h"
#include "global/fn.h"
#include "playbacksetupdata.h"

namespace muse::mpe {
struct Span {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};

//! The records of buf that span names; a span outside the buffer throws StoreLimit
template <class T>
base::Span<const T> checked_span(const Buf<T> &buf, const Span span) {
    if (checked_grow<T>(span.first, span.count) > buf.size()) {
        throw StoreLimit{"flat record span exceeds its buffer"};
    }
    return {buf.data() + span.first, span.count};
}

//! The ArticulationMeta fields the sequencer reads; type is also the legacy map key
struct ArticulationRecord {
    timestamp_t timestamp = 0;
    duration_t overall_duration = 0;
    ArticulationType type = ArticulationType::UNDEFINED;

    // As ArticulationMeta::has_start/has_end
    bool has_start() const { return overall_duration > 0; }

    bool has_end() const { return overall_duration != infinite_duration; }
};

//! Selection helpers (select_articulation) read the type of a flat record as of an ArticulationMap entry
inline ArticulationType articulation_type(const ArticulationRecord &record) { return record.type; }

inline bool contains_articulation(base::Span<const ArticulationRecord> articulations, const ArticulationType type) {
    for (const ArticulationRecord &record : articulations) {
        if (record.type == type) {
            return true;
        }
    }
    return false;
}

//! A ValuesCurve entry in the curve's own key and value types (design B3: no narrowing). The sorted-range
//! helpers (amplitude_value_point, velocity_fraction, ...) run on deterministic 32-bit percentage_t everywhere
struct CurvePoint {
    duration_percentage_t at = 0;
    percentage_t value = 0;
};

struct NoteEmitInput {
    timestamp_t nominal_timestamp = 0;
    duration_t nominal_duration = 0;
    voice_layer_idx_t voice_layer = 0;
    staff_layer_idx_t staff_layer = 0;
    pitch_level_t nominal_pitch_level = 0;
    dynamic_level_t nominal_dynamic_level = 0;
    double bps = 0.0;
    bool clamp_negative_timestamp = false;
    float required_velocity_fraction = 0.f;
};

struct NoteTiming {
    timestamp_t actual_timestamp = 0;
    duration_t actual_duration = 0;
};

NoteTiming compute_note_timing(const NoteEmitInput &input, const ArticulationMap &articulations);

struct NoteRecord {
    timestamp_t group_timestamp = 0;
    std::uint32_t seq = 0;
    timestamp_t nominal_timestamp = 0;
    timestamp_t actual_timestamp = 0;
    duration_t nominal_duration = 0;
    duration_t actual_duration = 0;
    double bps = 0.0;
    Span articulations;    // canonical (ascending ArticulationType) order, as the legacy map iterates
    Span pitch_curve;      // key order
    Span expression_curve; // key order
    pitch_level_t nominal_pitch_level = 0;
    dynamic_level_t nominal_dynamic_level = 0;
    base::Optional<float> velocity_override;
    staff_layer_idx_t staff_layer = 0;
    voice_layer_idx_t voice_layer = 0;
};

struct DynamicPoint {
    timestamp_t at = 0;
    AutomationPoint point;
};

struct DynamicLayer {
    layer_idx_t layer = 0;
    Span points;
};

//! Text, preset and syllable events, kept whole for full identity. Not trivially copyable: base::Vec only
struct ColdEvent {
    timestamp_t group_timestamp = 0;
    std::uint32_t seq = 0;
    std::variant<TextArticulationEvent, SoundPresetChangeEvent, SyllableEvent> event;
};

//! A group key emitted with no event; the legacy map keeps such keys
struct EmptyGroup {
    timestamp_t group_timestamp = 0;
    std::uint32_t seq = 0;
};

static_assert(base::is_trivially_copyable_v<Span>);
static_assert(base::is_trivially_copyable_v<ArticulationRecord>);
static_assert(base::is_trivially_copyable_v<CurvePoint>);
static_assert(base::is_trivially_copyable_v<NoteRecord>);
static_assert(base::is_trivially_copyable_v<AutomationPoint>, "DynamicPoint must fall back to std::vector");
static_assert(base::is_trivially_copyable_v<DynamicPoint>);
static_assert(base::is_trivially_copyable_v<DynamicLayer>);
static_assert(base::is_trivially_copyable_v<EmptyGroup>);

// The flat curve entry restores exactly the legacy curve types, whatever their platform width
static_assert(base::is_same_v<pitch_level_t, percentage_t> && base::is_same_v<dynamic_level_t, percentage_t>);
static_assert(base::is_same_v<PitchCurve::key_type, decltype(CurvePoint::at)>);
static_assert(base::is_same_v<PitchCurve::mapped_type, decltype(CurvePoint::value)>);
static_assert(base::is_same_v<ExpressionCurve::key_type, decltype(CurvePoint::at)>);
static_assert(base::is_same_v<ExpressionCurve::mapped_type, decltype(CurvePoint::value)>);
static_assert(base::is_same_v<sorted_key_t<base::Span<const CurvePoint>>, sorted_key_t<PitchCurve>>);
static_assert(base::is_same_v<sorted_value_t<base::Span<const CurvePoint>>, sorted_value_t<PitchCurve>>);
static_assert(base::is_same_v<sorted_value_t<base::Span<const CurvePoint>>, sorted_value_t<ExpressionCurve>>);
static_assert(sizeof(CurvePoint::value) == sizeof(percentage_t) && sizeof(CurvePoint::at) == sizeof(duration_percentage_t));

struct TrackEvents;

//! Bounded cancellation inside the emission loops (design 4.4): checkpoint runs after every
//! k_stride frozen records (notes, articulations, curve points, cold events, empty groups,
//! dynamic points), counted across calls. It may throw to abort; the store is then discarded
struct FreezeProgress {
    static constexpr std::uint32_t k_stride = 4096;

    base::Optional<muse::FnRef<void()>> checkpoint = base::nullopt;
    std::uint32_t pending = 0;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Dump A reads the original articulation data before it leaves the renderer.
    base::Optional<muse::FnRef<std::string(const TrackEvents &, const NoteRecord &, const ArticulationMap &)>> dump_note = base::nullopt;
#endif

    void advance() {
        if (++pending < k_stride) {
            return;
        }
        pending = 0;
        if (checkpoint) {
            (*checkpoint)();
        }
    }
};

struct TrackEvents {
    Buf<NoteRecord> notes;
    Buf<ArticulationRecord> articulations;
    Buf<CurvePoint> curve_points;
    Buf<DynamicLayer> dynamic_layers; // ascending layer
    Buf<DynamicPoint> dynamic_points;
    Buf<EmptyGroup> empty_groups;
    base::Vec<ColdEvent> cold;
    PlaybackSetupData setup; // deferred exception E3
    std::uint32_t next_seq = 0;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    //! Test only: FreezeProgress::dump_note's text for notes[i], when set for the whole export
    base::Vec<std::string> note_dumps;
#endif

    base::Span<const ArticulationRecord> note_articulations(const NoteRecord &note) const {
        return view(articulations, note.articulations);
    }

    base::Span<const CurvePoint> pitch_curve(const NoteRecord &note) const { return view(curve_points, note.pitch_curve); }

    base::Span<const CurvePoint> expression_curve(const NoteRecord &note) const { return view(curve_points, note.expression_curve); }

    base::Span<const DynamicPoint> layer_points(const DynamicLayer &layer) const { return view(dynamic_points, layer.points); }

private:
    template <class T>
    static base::Span<const T> view(const Buf<T> &buf, const Span span) {
        return checked_span(buf, span);
    }
};

// Custom pitch points are supplied in ascending order with unique keys.
void emit_note(TrackEvents &track, timestamp_t group_timestamp, const NoteEmitInput &input, const ArticulationMap &articulations,
               base::Span<const CurvePoint> custom_pitch_curve, FreezeProgress &progress);
void emit_empty_group(TrackEvents &track, timestamp_t group_timestamp, FreezeProgress &progress);

//! Empty context lists preserve their group timestamp.
void freeze_cold_events(TrackEvents &track, timestamp_t group_timestamp, base::Span<const SoundPresetChangeEvent> events,
                        FreezeProgress &progress);
void freeze_cold_events(TrackEvents &track, timestamp_t group_timestamp, base::Span<const TextArticulationEvent> events,
                        FreezeProgress &progress);
void freeze_cold_events(TrackEvents &track, timestamp_t group_timestamp, base::Span<const SyllableEvent> events, FreezeProgress &progress);

//! Replaces the track's dynamics with a copy of the layers
void freeze_dynamics(TrackEvents &track, const DynamicAutomationLayers &dynamics, FreezeProgress &progress);

} // namespace muse::mpe
