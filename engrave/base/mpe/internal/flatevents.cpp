// SPDX-License-Identifier: GPL-3.0-only

module engrave.mpe;

import loia;
import engrave.base;

namespace engrave::base::mpe {
namespace {
loia::Expected<loia::u32, StoreLimit> take_seq(TrackEvents &track) noexcept {
    const loia::u32 seq = track.next_seq;
    const auto next = try_checked_grow(seq, 1);
    if (!next) {
        return loia::Unexpected(next.error());
    }
    track.next_seq = *next;
    return seq;
}

template <class T>
loia::Expected<loia::u32, StoreLimit> buffer_end(const Buf<T> &buf) noexcept {
    return try_checked_grow<T>(buf.size(), 0);
}

template <class Curve>
Span append_curve(TrackEvents &track, const Curve &curve, FreezeProgress &progress,
                  loia::Optional<loia::FnRef<percentage_t(percentage_t) const>> scale = loia::nullopt) {
    if (progress.stopped()) {
        return {};
    }
    const auto first = buffer_end(track.curve_points);
    if (!first) {
        progress.set_limit(first.error());
        return {};
    }
    Span span{*first, 0};
    for (const auto &[at, value] : curve) {
        if (!try_emplace_checked(track.curve_points, CurvePoint{at, scale ? (*scale)(value) : value})) {
            progress.set_limit();
            return {};
        }
        if (!progress.advance()) {
            return {};
        }
    }
    const auto end = buffer_end(track.curve_points);
    if (!end) {
        progress.set_limit(end.error());
        return {};
    }
    span.count = *end - span.first;
    return span;
}

Span append_articulations(TrackEvents &track, const ArticulationMap &articulations, FreezeProgress &progress) {
    if (progress.stopped()) {
        return {};
    }
    const auto first = buffer_end(track.articulations);
    if (!first) {
        progress.set_limit(first.error());
        return {};
    }
    Span span{*first, 0};
    for (const auto &[type, data] : articulations) {
        if (data.meta.type != type) {
            loia::panic("articulation key differs from its meta type");
        }
        if (!try_emplace_checked(track.articulations, ArticulationRecord{data.meta.timestamp, data.meta.overall_duration, type})) {
            progress.set_limit();
            return {};
        }
        if (!progress.advance()) {
            return {};
        }
    }
    const auto end = buffer_end(track.articulations);
    if (!end) {
        progress.set_limit(end.error());
        return {};
    }
    span.count = *end - span.first;
    return span;
}

void append_note(TrackEvents &track, const NoteRecord &record, [[maybe_unused]] const ArticulationMap &articulations,
                 FreezeProgress &progress) {
    if (progress.stopped()) {
        return;
    }
    if (!try_emplace_checked(track.notes, record)) {
        progress.set_limit();
        return;
    }
#ifdef ENGRAVE_PLAYBACK_HARNESS
    if (progress.dump_note) {
        track.note_dumps.push_back((*progress.dump_note)(track, record, articulations));
    }
#endif
    progress.advance();
}

Span append_pitch_curve(TrackEvents &track, const ArticulationMap &articulations, loia::Span<const CurvePoint> custom_pitch_curve,
                        FreezeProgress &progress) {
    if (progress.stopped()) {
        return {};
    }
    if (!custom_pitch_curve.empty()) {
        for (loia::usize i = 1; i < custom_pitch_curve.size(); ++i) {
            if (custom_pitch_curve[i].at <= custom_pitch_curve[i - 1].at) {
                loia::panic("custom pitch curve must have strictly ascending keys");
            }
        }
        const auto *begin = track.curve_points.data();
        const auto *end = begin + track.curve_points.size();
        const bool aliases_pool =
            !track.curve_points.empty() && !loia::Less{}(custom_pitch_curve.data(), begin) && loia::Less{}(custom_pitch_curve.data(), end);
        if (aliases_pool) {
            const loia::usize src_first = static_cast<loia::usize>(custom_pitch_curve.data() - begin);
            const loia::usize src_count = custom_pitch_curve.size();
            const auto grown = try_checked_grow<CurvePoint>(track.curve_points.size(), src_count);
            if (!grown) {
                progress.set_limit(grown.error());
                return {};
            }
            if (const auto reserved = try_reserve_checked(track.curve_points, *grown); !reserved) {
                progress.set_limit(reserved.error());
                return {};
            }
            const auto first = buffer_end(track.curve_points);
            if (!first) {
                progress.set_limit(first.error());
                return {};
            }
            const Span span{*first, 0};
            for (loia::usize i = 0; i < src_count; ++i) {
                const CurvePoint point = track.curve_points[src_first + i];
                if (!try_emplace_checked(track.curve_points, point)) {
                    progress.set_limit();
                    return {};
                }
                if (!progress.advance()) {
                    return {};
                }
            }
            const auto pool_end = buffer_end(track.curve_points);
            if (!pool_end) {
                progress.set_limit(pool_end.error());
                return {};
            }
            return {span.first, *pool_end - span.first};
        }
        return append_curve(track, custom_pitch_curve, progress);
    }

    const auto &curve = articulations.average_pitch_offset_map();
    const pitch_level_t average_pitch_range = articulations.average_pitch_range();
    if (average_pitch_range == 0 || average_pitch_range == pitch_level_step) {
        return append_curve(track, curve, progress);
    }

    const float ratio = static_cast<float>(average_pitch_range) / static_cast<float>(pitch_level_step);
    const float pattern_unit_ratio = pitch_level_step / static_cast<float>(one_percent);
    constexpr double min_level = loia::min_value<pitch_level_t>();
    constexpr double max_level = loia::max_value<pitch_level_t>();
    const auto scale = [=](pitch_level_t value) {
        return static_cast<pitch_level_t>(
            loia::clamp(real_round(static_cast<float>(value) * ratio * pattern_unit_ratio, 0), min_level, max_level));
    };
    return append_curve(track, curve, progress, scale);
}

Span append_expression_curve(TrackEvents &track, const NoteEmitInput &input, const ArticulationMap &articulations,
                             FreezeProgress &progress) {
    if (progress.stopped()) {
        return {};
    }
    const auto &curve = articulations.average_dynamic_offset_map();
    if (curve.empty()) {
        const auto end = buffer_end(track.curve_points);
        if (!end) {
            progress.set_limit(end.error());
            return {};
        }
        return {*end, 0};
    }

    const dynamic_level_t articulation_dynamic_level = articulations.average_max_amplitude_level();
    constexpr dynamic_level_t natural_dynamic_level = dynamic_level_from_type(DynamicType::NATURAL);
    const auto dynamic_range = loia::max(articulations.average_dynamic_range(), dynamic_level_step);
    const double amplitude_diff = static_cast<double>(articulation_dynamic_level) - natural_dynamic_level;
    const double amplification_diff = loia::trunc(amplitude_diff * dynamic_range / dynamic_level_step);
    const double actual_dynamic_level = input.nominal_dynamic_level + amplification_diff;

    if (articulation_dynamic_level == 0 || actual_dynamic_level == articulation_dynamic_level) {
        return append_curve(track, curve, progress);
    }

    const double ratio = actual_dynamic_level / articulation_dynamic_level;
    constexpr double min_level = loia::min_value<dynamic_level_t>();
    constexpr double max_level = loia::max_value<dynamic_level_t>();
    const auto scale = [=](dynamic_level_t value) {
        return static_cast<dynamic_level_t>(loia::clamp(real_round(value * ratio, 0), min_level, max_level));
    };
    return append_curve(track, curve, progress, scale);
}

template <typename T>
T mult(T value, float factor) {
    return static_cast<T>(static_cast<float>(value) * factor);
}

template <class Event>
void freeze_cold(TrackEvents &track, const timestamp_t group_timestamp, const Event &event, FreezeProgress &progress) {
    if (progress.stopped()) {
        return;
    }
    const auto seq = take_seq(track);
    if (!seq) {
        progress.set_limit(seq.error());
        return;
    }
    track.cold.push_back(ColdEvent{group_timestamp, *seq, event});
    progress.advance();
}

template <class Event>
void freeze_cold_list(TrackEvents &track, const timestamp_t group_timestamp, loia::Span<const Event> events, FreezeProgress &progress) {
    if (progress.stopped()) {
        return;
    }
    if (events.empty()) {
        emit_empty_group(track, group_timestamp, progress);
        return;
    }
    for (const Event &event : events) {
        freeze_cold(track, group_timestamp, event, progress);
        if (progress.stopped()) {
            return;
        }
    }
}
} // namespace

NoteTiming compute_note_timing(const NoteEmitInput &input, const ArticulationMap &articulations) {
    NoteTiming timing{input.nominal_timestamp, input.nominal_duration};
    if (!articulations.empty() && input.nominal_duration != infinite_duration) {
        timing.actual_duration = mult(input.nominal_duration, percentage_to_factor(articulations.average_duration_factor()));
        timing.actual_timestamp += mult(input.nominal_duration, percentage_to_factor(articulations.average_timestamp_offset()));
    }
    if (input.clamp_negative_timestamp && timing.actual_timestamp < 0) {
        if (timing.actual_duration != infinite_duration) {
            timing.actual_duration += timing.actual_timestamp;
        }
        timing.actual_timestamp = 0;
    }
    // A muted attack keeps its written spacing but sounds for at most 40 ms.
    if (input.attack == NoteAttack::DEAD && timing.actual_duration > 0) {
        const auto gate = loia::clamp<duration_t>(input.nominal_duration / 5, 1, 40'000);
        timing.actual_duration = loia::min(timing.actual_duration, gate);
    }
    return timing;
}

void emit_note(TrackEvents &track, const timestamp_t group_timestamp, const NoteEmitInput &input, const ArticulationMap &articulations,
               loia::Span<const CurvePoint> custom_pitch_curve, FreezeProgress &progress) {
    if (progress.stopped()) {
        return;
    }
    const auto seq = take_seq(track);
    if (!seq) {
        progress.set_limit(seq.error());
        return;
    }
    NoteRecord record;
    record.group_timestamp = group_timestamp;
    record.seq = *seq;
    const NoteTiming timing = compute_note_timing(input, articulations);
    record.nominal_timestamp = input.nominal_timestamp;
    record.actual_timestamp = timing.actual_timestamp;
    record.nominal_duration = input.nominal_duration;
    record.actual_duration = timing.actual_duration;
    record.bps = input.bps;
    record.nominal_pitch_level = input.nominal_pitch_level;
    record.nominal_dynamic_level = input.nominal_dynamic_level;
    if (!real_is_null(input.required_velocity_fraction)) {
        record.velocity_override = input.required_velocity_fraction;
    } else if (input.attack == NoteAttack::GHOST) {
        record.velocity_scale = 0.5f;
    } else if (input.attack == NoteAttack::DEAD) {
        record.velocity_scale = 0.6f;
    }
    record.staff_layer = input.staff_layer;
    record.voice_layer = input.voice_layer;

    record.articulations = append_articulations(track, articulations, progress);
    if (progress.stopped()) {
        return;
    }
    record.pitch_curve = append_pitch_curve(track, articulations, custom_pitch_curve, progress);
    if (progress.stopped()) {
        return;
    }
    record.expression_curve = append_expression_curve(track, input, articulations, progress);
    if (progress.stopped()) {
        return;
    }
    append_note(track, record, articulations, progress);
}

void emit_empty_group(TrackEvents &track, const timestamp_t group_timestamp, FreezeProgress &progress) {
    if (progress.stopped()) {
        return;
    }
    const auto seq = take_seq(track);
    if (!seq) {
        progress.set_limit(seq.error());
        return;
    }
    if (!try_emplace_checked(track.empty_groups, EmptyGroup{group_timestamp, *seq})) {
        progress.set_limit();
        return;
    }
    progress.advance();
}

void freeze_cold_events(TrackEvents &track, const timestamp_t group_timestamp, loia::Span<const SoundPresetChangeEvent> events,
                        FreezeProgress &progress) {
    freeze_cold_list(track, group_timestamp, events, progress);
}

void freeze_cold_events(TrackEvents &track, const timestamp_t group_timestamp, loia::Span<const TextArticulationEvent> events,
                        FreezeProgress &progress) {
    freeze_cold_list(track, group_timestamp, events, progress);
}

void freeze_cold_events(TrackEvents &track, const timestamp_t group_timestamp, loia::Span<const SyllableEvent> events,
                        FreezeProgress &progress) {
    freeze_cold_list(track, group_timestamp, events, progress);
}

void freeze_dynamics(TrackEvents &track, const DynamicAutomationLayers &dynamics, FreezeProgress &progress) {
    track.dynamic_layers.clear();
    track.dynamic_points.clear();
    if (progress.stopped()) {
        return;
    }

    for (const auto &[layer, curve] : dynamics) {
        const auto first = buffer_end(track.dynamic_points);
        if (!first) {
            progress.set_limit(first.error());
            return;
        }
        DynamicLayer record{layer, {*first, 0}};
        for (const auto &[at, point] : *curve) {
            if (!try_emplace_checked(track.dynamic_points, DynamicPoint{at, point})) {
                progress.set_limit();
                return;
            }
            if (!progress.advance()) {
                return;
            }
        }
        const auto end = buffer_end(track.dynamic_points);
        if (!end) {
            progress.set_limit(end.error());
            return;
        }
        record.points.count = *end - record.points.first;
        if (!try_emplace_checked(track.dynamic_layers, record)) {
            progress.set_limit();
            return;
        }
    }
}

} // namespace engrave::base::mpe
