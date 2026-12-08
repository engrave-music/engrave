// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Dump B reconstructs groups from the records' (group key, emission ordinal)
// pairs and the empty-group marks.

#include <algorithm>
#include <bit>
#include <cstdint>
#include <string>
#include <vector>

#include <loia/fmt.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/tuple.h>
#include <loia/variant.h>

#include "engraving/playback/flatplaybackscore.h"
#include "global/types/text_ops.h"

namespace music::test {
struct FlatProjection {
    loia::StrBuf out;

    void units(const loia::String &text) {
        // Dump UTF-16 code units to keep Dump B identical across UTF-16/UTF-8 String representations.
        const loia::Vec<char16_t> u16 = muse::text_ops::to_u16_vec(text);
        loia::format_to(out, " {}:", u16.size());
        for (const char16_t ch : u16) loia::format_to(out, "{:04x}", static_cast<unsigned>(ch));
    }

    template <class Opt>
    void bytes(const Opt &text) {
        if (!text.has_value()) {
            out.append(" -");
            return;
        }
        loia::format_to(out, " {}:", text->size());
        for (const unsigned char c : *text) loia::format_to(out, "{:02x}", static_cast<unsigned>(c));
    }

    void points(const char *label, loia::Span<const muse::mpe::CurvePoint> curve) {
        loia::format_to(out, "{} {}", label, curve.size());
        for (const muse::mpe::CurvePoint &point : curve)
            loia::format_to(out, " {}:{}", static_cast<long long>(point.at), static_cast<long long>(point.value));
        out.push_back('\n');
    }

    void note(const muse::mpe::TrackEvents &track, const muse::mpe::NoteRecord &n) {
        loia::format_to(out, "note {} {} {} {} {:016x} {} {} ", n.nominal_timestamp, n.actual_timestamp, n.nominal_duration,
                        n.actual_duration, std::bit_cast<std::uint64_t>(n.bps), static_cast<long long>(n.nominal_pitch_level),
                        static_cast<long long>(n.nominal_dynamic_level));
        if (n.velocity_override.has_value())
            loia::format_to(out, "{:08x}", std::bit_cast<std::uint32_t>(n.velocity_override.value()));
        else
            out.push_back('-');
        loia::format_to(out, " {} {}\n", static_cast<unsigned long long>(n.staff_layer), static_cast<unsigned long long>(n.voice_layer));
        const auto articulations = track.note_articulations(n).value();
        loia::format_to(out, "arts {}", articulations.size());
        for (const muse::mpe::ArticulationRecord &a : articulations)
            loia::format_to(out, " {}:{}:{}", static_cast<int>(a.type), a.timestamp, a.overall_duration);
        out.push_back('\n');
        points("pitch", track.pitch_curve(n).value());
        points("expression", track.expression_curve(n).value());
    }

    void cold(const muse::mpe::ColdEvent &c) {
        using namespace muse::mpe;
        switch (c.event.index()) {
            case 0: {
                const auto &t = loia::get<TextArticulationEvent>(c.event);
                loia::format_to(out, "text {} {}", static_cast<unsigned long long>(t.layer_idx), static_cast<unsigned>(t.flags));
                units(t.text);
                break;
            }
            case 1: {
                const auto &p = loia::get<SoundPresetChangeEvent>(c.event);
                loia::format_to(out, "preset {}", static_cast<unsigned long long>(p.layer_idx));
                units(p.code);
                break;
            }
            default: {
                const auto &s = loia::get<SyllableEvent>(c.event);
                loia::format_to(out, "syllable {} {}", static_cast<unsigned long long>(s.layer_idx), static_cast<unsigned>(s.flags));
                units(s.text);
                break;
            }
        }
        out.push_back('\n');
    }

    void track(const mu::engraving::InstrumentTrackId &id, const muse::mpe::TrackEvents &track) {
        loia::format_to(out, "track {}", id.part_id.to_uint64());
        units(id.instrument_id);
        out.push_back('\n');
        const muse::mpe::PlaybackSetupData &setup = track.setup;
        loia::format_to(out, "setup {} {}", static_cast<int>(setup.category), setup.supports_single_note_dynamics ? 1 : 0);
        units(setup.id);
        loia::format_to(out, " {}", setup.sub_categories.size());
        for (const loia::String &sub : setup.sub_categories) units(sub);
        bytes(setup.score_id);
        bytes(setup.music_xml_sound_id);
        out.push_back('\n');

        loia::format_to(out, "dynamics {}\n", track.dynamic_layers.size());
        for (const muse::mpe::DynamicLayer &layer : track.dynamic_layers) {
            const auto layer_points = track.layer_points(layer).value();
            loia::format_to(out, "layer {} {}\n", static_cast<unsigned long long>(layer.layer), layer_points.size());
            for (const muse::mpe::DynamicPoint &p : layer_points) {
                loia::format_to(out, "point {} {} {:016x}", p.at, p.point.in_value.index(),
                                std::bit_cast<std::uint64_t>(p.point.out_value.raw()));
                if (p.point.in_value.index() == 1) {
                    const auto &arrival = loia::get<1>(p.point.in_value);
                    for (const double v : {arrival.value.raw(), arrival.ease.t.raw(), arrival.ease.value.raw()}) {
                        loia::format_to(out, " {:016x}", std::bit_cast<std::uint64_t>(v));
                    }
                }
                out.push_back('\n');
            }
        }

        // (group, seq, kind, index); kind 0 note, 1 cold, 2 empty mark
        std::vector<loia::Tuple<muse::mpe::timestamp_t, std::uint32_t, int, std::size_t>> order;
        for (std::size_t i = 0; i < track.notes.size(); ++i) order.emplace_back(track.notes[i].group_timestamp, track.notes[i].seq, 0, i);
        for (std::size_t i = 0; i < track.cold.size(); ++i) order.emplace_back(track.cold[i].group_timestamp, track.cold[i].seq, 1, i);
        for (std::size_t i = 0; i < track.empty_groups.size(); ++i)
            order.emplace_back(track.empty_groups[i].group_timestamp, track.empty_groups[i].seq, 2, i);
        std::sort(order.begin(), order.end());

        std::size_t groups = 0;
        for (std::size_t i = 0; i < order.size(); ++i)
            if (i == 0 || loia::get<0>(order[i]) != loia::get<0>(order[i - 1])) ++groups;
        loia::format_to(out, "groups {}\n", groups);
        for (std::size_t begin = 0; begin < order.size();) {
            std::size_t end = begin;
            std::size_t events = 0;
            while (end < order.size() && loia::get<0>(order[end]) == loia::get<0>(order[begin])) {
                if (loia::get<2>(order[end]) != 2) ++events;
                ++end;
            }
            loia::format_to(out, "group {} {}\n", loia::get<0>(order[begin]), events);
            for (std::size_t i = begin; i < end; ++i) {
                const std::size_t index = loia::get<3>(order[i]);
                if (loia::get<2>(order[i]) == 0)
                    note(track, track.notes[index]);
                else if (loia::get<2>(order[i]) == 1)
                    cold(track.cold[index]);
            }
            begin = end;
        }
    }

    void score(const mu::engraving::PlaybackScore &score) {
        out.append("projection-v2\n");
        for (const auto &[id, events] : score.tracks) track(id, events);
        // The terminator lets a reader reject a truncated projection
        loia::format_to(out, "end-projection {}\n", score.tracks.size());
    }

    loia::StrView view() const noexcept { return out.view(); }

    std::string str() const { return std::string(out.view().data(), out.view().size()); }
};
} // namespace music::test
