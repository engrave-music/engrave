// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <loia/fmt.h>
#include <loia/io.h>
#include <loia/string.h>
#include <loia/tuple.h>
#include <loia/variant.h>

#include "global/types/text_ops.h"
#include "mpe/flatevents.h"

namespace music::test {
struct LegacyDump {
    loia::StrBuf &out;

    void bits(float value) { loia::format_to(out, " f32:{:08x}", std::bit_cast<std::uint32_t>(value)); }

    void bits(double value) { loia::format_to(out, " f64:{:016x}", std::bit_cast<std::uint64_t>(value)); }

    void text(const loia::String &value) {
        // Dump UTF-16 code units, including embedded NULs, without locale conversion.
        const loia::Vec<char16_t> u16 = muse::text_ops::to_u16_vec(value);
        loia::format_to(out, " {}:", u16.size());
        for (const char16_t ch : u16) loia::format_to(out, "{:04x}", static_cast<unsigned>(ch));
    }

    void quoted(loia::StrView value) {
        out.push_back('"');
        for (char ch : value) {
            if (ch == '"' || ch == '\\') out.push_back('\\');
            out.push_back(ch);
        }
        out.push_back('"');
    }

    template <typename Curve>
    void curve(const Curve &value) {
        loia::format_to(out, " curve {}", value.size());
        for (const auto &[key, item] : value) loia::format_to(out, " {}:{}", +key, +item);
        out.push_back('\n');
    }

    void segment(const muse::mpe::ArticulationPatternSegment &value) {
        loia::format_to(out, "segment {} {}\n", value.arrangement_pattern.duration_factor_value,
                        value.arrangement_pattern.timestamp_offset_value);
        curve(value.pitch_pattern.pitch_offset_map);
        curve(value.expression_pattern.dynamic_offset_map);
    }

    void note(const muse::mpe::TrackEvents &track, const muse::mpe::NoteRecord &n, const muse::mpe::ArticulationMap &articulations) {
        loia::format_to(out, "event 1\narrangement {} {} {} {} {} {}", n.nominal_timestamp, n.actual_timestamp, n.nominal_duration,
                        n.actual_duration, +n.voice_layer, +n.staff_layer);
        bits(n.bps);
        loia::format_to(out, "\npitch {}\n", n.nominal_pitch_level);
        curve(track.pitch_curve(n).value());
        loia::format_to(out, "expression {} {}", n.nominal_dynamic_level, n.velocity_override.has_value() ? 1 : 0);
        if (n.velocity_override) bits(*n.velocity_override);
        out.push_back('\n');
        curve(track.expression_curve(n).value());
        articulation_data(articulations);
    }

    void articulation_data(const muse::mpe::ArticulationMap &arts) {
        loia::format_to(out, "articulations {}\n", arts.size());
        for (const auto &[key, data] : arts) {
            const auto &m = data.meta;
            loia::format_to(out, "art {} {} {} {} {} {}\n", +static_cast<int>(key), static_cast<int>(m.type), m.timestamp,
                            m.overall_duration, m.overall_pitch_changes_range, m.overall_dynamic_changes_range);
            const auto &pattern = muse::mpe::pattern_or_empty(m.pattern);
            loia::format_to(out, "pattern {}\n", pattern.size());
            for (const auto &[at, part] : pattern) {
                loia::format_to(out, "at {}\n", at);
                segment(part);
            }
            segment(data.applied_pattern_segment());
            loia::format_to(out, "occupied {} {} {} {}\n", data.occupied_from_value, data.occupied_to_value,
                            data.occupied_pitch_changes_range, data.occupied_dynamic_changes_range);
        }
        loia::format_to(out, "averages {} {} {} {} {}\n", arts.average_duration_factor(), arts.average_timestamp_offset(),
                        arts.average_pitch_range(), arts.average_max_amplitude_level(), arts.average_dynamic_range());
        curve(arts.average_pitch_offset_map());
        curve(arts.average_dynamic_offset_map());
    }

    // These IDs are part of Dump A's format.
    void cold_event(const muse::mpe::TextArticulationEvent &event) { text_event(2, event); }

    void cold_event(const muse::mpe::SoundPresetChangeEvent &event) {
        loia::format_to(out, "event 3\npreset {}", +event.layer_idx);
        text(event.code);
        out.push_back('\n');
    }

    void cold_event(const muse::mpe::SyllableEvent &event) { text_event(4, event); }

    template <class Event>
    void text_event(const int id, const Event &event) {
        loia::format_to(out, "event {}\ntext {} {}", id, +event.layer_idx, static_cast<unsigned>(event.flags));
        text(event.text);
        out.push_back('\n');
    }

    void track_header(std::uint64_t id, const loia::String &instrument, const muse::mpe::PlaybackSetupData &s) {
        loia::format_to(out, "track {}", id);
        text(instrument);
        loia::format_to(out, "\nsetup {} {}", static_cast<int>(s.category), s.supports_single_note_dynamics ? 1 : 0);
        text(s.id);
        loia::format_to(out, " {}", s.sub_categories.size());
        for (const auto &sub : s.sub_categories) text(sub);
        loia::format_to(out, " {}", s.score_id.has_value() ? 1 : 0);
        if (s.score_id) {
            out.push_back(' ');
            quoted(*s.score_id);
        }
        loia::format_to(out, " {}", s.music_xml_sound_id.has_value() ? 1 : 0);
        if (s.music_xml_sound_id) {
            out.push_back(' ');
            quoted(*s.music_xml_sound_id);
        }
        out.push_back('\n');
    }

    void dynamics_point(muse::mpe::timestamp_t at, const muse::mpe::AutomationPoint &point) {
        loia::format_to(out, "point {} {}", at, point.in_value.index());
        bits(point.out_value.raw());
        if (const auto *v = loia::get_if<muse::mpe::AutomationPoint::ExplicitArrival>(&point.in_value)) {
            bits(v->value.raw());
            bits(v->ease.t.raw());
            bits(v->ease.value.raw());
        }
        out.push_back('\n');
    }
};

// Dump A rebuilds legacy map order from (group key, emission ordinal) pairs.
struct FlatDump {
    loia::StrBuf &out;

    void track(std::uint64_t id, const loia::String &instrument, const muse::mpe::TrackEvents &track) {
        using namespace muse::mpe;
        if (track.note_dumps.size() != track.notes.size()) loia::panic("dump A: a frozen note has no serialization");
        LegacyDump dump{out};
        dump.track_header(id, instrument, track.setup);
        loia::format_to(out, "dynamics {}\n", track.dynamic_layers.size());
        for (const DynamicLayer &layer : track.dynamic_layers) {
            const auto points = track.layer_points(layer).value();
            loia::format_to(out, "layer {} {}\n", +layer.layer, points.size());
            for (const DynamicPoint &point : points) dump.dynamics_point(point.at, point.point);
        }

        enum class Kind { NOTE, COLD, EMPTY };

        struct Entry {
            timestamp_t group;
            std::uint32_t seq;
            Kind kind;
            std::size_t index;
        };

        std::vector<Entry> entries;
        entries.reserve(track.notes.size() + track.cold.size() + track.empty_groups.size());
        for (std::size_t i = 0; i < track.notes.size(); ++i)
            entries.push_back({track.notes[i].group_timestamp, track.notes[i].seq, Kind::NOTE, i});
        for (std::size_t i = 0; i < track.cold.size(); ++i)
            entries.push_back({track.cold[i].group_timestamp, track.cold[i].seq, Kind::COLD, i});
        for (std::size_t i = 0; i < track.empty_groups.size(); ++i)
            entries.push_back({track.empty_groups[i].group_timestamp, track.empty_groups[i].seq, Kind::EMPTY, i});
        std::sort(entries.begin(), entries.end(),
                  [](const Entry &a, const Entry &b) { return loia::tie(a.group, a.seq) < loia::tie(b.group, b.seq); });

        std::size_t groups = 0;
        for (std::size_t i = 0; i < entries.size(); ++i)
            if (i == 0 || entries[i].group != entries[i - 1].group) ++groups;
        loia::format_to(out, "groups {}\n", groups);
        for (std::size_t begin = 0; begin < entries.size();) {
            std::size_t end = begin, events = 0;
            for (; end < entries.size() && entries[end].group == entries[begin].group; ++end)
                if (entries[end].kind != Kind::EMPTY) ++events;
            loia::format_to(out, "group {} {}\n", entries[begin].group, events);
            for (std::size_t i = begin; i < end; ++i) {
                if (entries[i].kind == Kind::NOTE) {
                    const auto &dump_text = track.note_dumps[entries[i].index];
                    out.append(dump_text.data(), dump_text.size());
                } else if (entries[i].kind == Kind::COLD) {
                    loia::visit([&](const auto &event) { dump.cold_event(event); }, track.cold[entries[i].index].event);
                }
            }
            begin = end;
        }
    }
};
} // namespace music::test
