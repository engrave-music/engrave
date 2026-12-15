// SPDX-License-Identifier: GPL-3.0-only
export module engrave.test_playback;

import loia;
import muse.global;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import engrave.engraving.playback;

// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::runtime::test {
struct LegacyDump {
    loia::StrBuf &out;

    void bits(float value) { loia::format_to(out, " f32:{:08x}", loia::bit_cast<loia::u32>(value)); }

    void bits(double value) { loia::format_to(out, " f64:{:016x}", loia::bit_cast<loia::u64>(value)); }

    void text(const loia::String &value) {
        // Dump UTF-16 code units, including embedded NULs, without locale conversion.
        const loia::Vec<char16_t> u16 = engrave::base::text_ops::to_u16_vec(value);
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

    void segment(const engrave::base::mpe::ArticulationPatternSegment &value) {
        loia::format_to(out, "segment {} {}\n", value.arrangement_pattern.duration_factor_value,
                        value.arrangement_pattern.timestamp_offset_value);
        curve(value.pitch_pattern.pitch_offset_map);
        curve(value.expression_pattern.dynamic_offset_map);
    }

    void note(const engrave::base::mpe::TrackEvents &track, const engrave::base::mpe::NoteRecord &n,
              const engrave::base::mpe::ArticulationMap &articulations) {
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

    void articulation_data(const engrave::base::mpe::ArticulationMap &arts) {
        loia::format_to(out, "articulations {}\n", arts.size());
        for (const auto &[key, data] : arts) {
            const auto &m = data.meta;
            loia::format_to(out, "art {} {} {} {} {} {}\n", +static_cast<int>(key), static_cast<int>(m.type), m.timestamp,
                            m.overall_duration, m.overall_pitch_changes_range, m.overall_dynamic_changes_range);
            const auto &pattern = engrave::base::mpe::pattern_or_empty(m.pattern);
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
    void cold_event(const engrave::base::mpe::TextArticulationEvent &event) { text_event(2, event); }

    void cold_event(const engrave::base::mpe::SoundPresetChangeEvent &event) {
        loia::format_to(out, "event 3\npreset {}", +event.layer_idx);
        text(event.code);
        out.push_back('\n');
    }

    void cold_event(const engrave::base::mpe::SyllableEvent &event) { text_event(4, event); }

    template <class Event>
    void text_event(const int id, const Event &event) {
        loia::format_to(out, "event {}\ntext {} {}", id, +event.layer_idx, static_cast<unsigned>(event.flags));
        text(event.text);
        out.push_back('\n');
    }

    void track_header(loia::u64 id, const loia::String &instrument, const engrave::base::mpe::PlaybackSetupData &s) {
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

    void dynamics_point(engrave::base::mpe::timestamp_t at, const engrave::base::mpe::AutomationPoint &point) {
        loia::format_to(out, "point {} {}", at, point.in_value.index());
        bits(point.out_value.raw());
        if (const auto *v = loia::get_if<engrave::base::mpe::AutomationPoint::ExplicitArrival>(&point.in_value)) {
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

    void track(loia::u64 id, const loia::String &instrument, const engrave::base::mpe::TrackEvents &track) {
        using namespace engrave::base::mpe;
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
            loia::u32 seq;
            Kind kind;
            loia::usize index;
        };

        loia::Vec<Entry> entries;
        entries.reserve(track.notes.size() + track.cold.size() + track.empty_groups.size());
        for (loia::usize i = 0; i < track.notes.size(); ++i)
            entries.push_back({track.notes[i].group_timestamp, track.notes[i].seq, Kind::NOTE, i});
        for (loia::usize i = 0; i < track.cold.size(); ++i)
            entries.push_back({track.cold[i].group_timestamp, track.cold[i].seq, Kind::COLD, i});
        for (loia::usize i = 0; i < track.empty_groups.size(); ++i)
            entries.push_back({track.empty_groups[i].group_timestamp, track.empty_groups[i].seq, Kind::EMPTY, i});
        loia::sort(entries.begin(), entries.end(),
                   [](const Entry &a, const Entry &b) noexcept { return loia::tie(a.group, a.seq) < loia::tie(b.group, b.seq); });

        loia::usize groups = 0;
        for (loia::usize i = 0; i < entries.size(); ++i)
            if (i == 0 || entries[i].group != entries[i - 1].group) ++groups;
        loia::format_to(out, "groups {}\n", groups);
        for (loia::usize begin = 0; begin < entries.size();) {
            loia::usize end = begin, events = 0;
            for (; end < entries.size() && entries[end].group == entries[begin].group; ++end)
                if (entries[end].kind != Kind::EMPTY) ++events;
            loia::format_to(out, "group {} {}\n", entries[begin].group, events);
            for (loia::usize i = begin; i < end; ++i) {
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
} // namespace engrave::runtime::test

// SPDX-License-Identifier: GPL-3.0-only

// Dump B reconstructs groups from the records' (group key, emission ordinal)
// pairs and the empty-group marks.

export namespace engrave::runtime::test {
struct FlatProjection {
    loia::StrBuf out;

    void units(const loia::String &text) {
        // Dump UTF-16 code units to keep Dump B identical across UTF-16/UTF-8 String representations.
        const loia::Vec<char16_t> u16 = engrave::base::text_ops::to_u16_vec(text);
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

    void points(const char *label, loia::Span<const engrave::base::mpe::CurvePoint> curve) {
        loia::format_to(out, "{} {}", label, curve.size());
        for (const engrave::base::mpe::CurvePoint &point : curve)
            loia::format_to(out, " {}:{}", static_cast<long long>(point.at), static_cast<long long>(point.value));
        out.push_back('\n');
    }

    void note(const engrave::base::mpe::TrackEvents &track, const engrave::base::mpe::NoteRecord &n) {
        loia::format_to(out, "note {} {} {} {} {:016x} {} {} ", n.nominal_timestamp, n.actual_timestamp, n.nominal_duration,
                        n.actual_duration, loia::bit_cast<loia::u64>(n.bps), static_cast<long long>(n.nominal_pitch_level),
                        static_cast<long long>(n.nominal_dynamic_level));
        if (n.velocity_override.has_value())
            loia::format_to(out, "{:08x}", loia::bit_cast<loia::u32>(n.velocity_override.value()));
        else
            out.push_back('-');
        loia::format_to(out, " {} {}\n", static_cast<unsigned long long>(n.staff_layer), static_cast<unsigned long long>(n.voice_layer));
        const auto articulations = track.note_articulations(n).value();
        loia::format_to(out, "arts {}", articulations.size());
        for (const engrave::base::mpe::ArticulationRecord &a : articulations)
            loia::format_to(out, " {}:{}:{}", static_cast<int>(a.type), a.timestamp, a.overall_duration);
        out.push_back('\n');
        points("pitch", track.pitch_curve(n).value());
        points("expression", track.expression_curve(n).value());
    }

    void cold(const engrave::base::mpe::ColdEvent &c) {
        using namespace engrave::base::mpe;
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

    void track(const engrave::score::InstrumentTrackId &id, const engrave::base::mpe::TrackEvents &track) {
        loia::format_to(out, "track {}", id.part_id.to_uint64());
        units(id.instrument_id);
        out.push_back('\n');
        const engrave::base::mpe::PlaybackSetupData &setup = track.setup;
        loia::format_to(out, "setup {} {}", static_cast<int>(setup.category), setup.supports_single_note_dynamics ? 1 : 0);
        units(setup.id);
        loia::format_to(out, " {}", setup.sub_categories.size());
        for (const loia::String &sub : setup.sub_categories) units(sub);
        bytes(setup.score_id);
        bytes(setup.music_xml_sound_id);
        out.push_back('\n');

        loia::format_to(out, "dynamics {}\n", track.dynamic_layers.size());
        for (const engrave::base::mpe::DynamicLayer &layer : track.dynamic_layers) {
            const auto layer_points = track.layer_points(layer).value();
            loia::format_to(out, "layer {} {}\n", static_cast<unsigned long long>(layer.layer), layer_points.size());
            for (const engrave::base::mpe::DynamicPoint &p : layer_points) {
                loia::format_to(out, "point {} {} {:016x}", p.at, p.point.in_value.index(),
                                loia::bit_cast<loia::u64>(p.point.out_value.raw()));
                if (p.point.in_value.index() == 1) {
                    const auto &arrival = loia::get<1>(p.point.in_value);
                    const double vals[3] = {arrival.value.raw(), arrival.ease.t.raw(), arrival.ease.value.raw()};
                    for (const double v : vals) {
                        loia::format_to(out, " {:016x}", loia::bit_cast<loia::u64>(v));
                    }
                }
                out.push_back('\n');
            }
        }

        // (group, seq, kind, index); kind 0 note, 1 cold, 2 empty mark
        loia::Vec<loia::Tuple<engrave::base::mpe::timestamp_t, loia::u32, int, loia::usize>> order;
        for (loia::usize i = 0; i < track.notes.size(); ++i) order.emplace_back(track.notes[i].group_timestamp, track.notes[i].seq, 0, i);
        for (loia::usize i = 0; i < track.cold.size(); ++i) order.emplace_back(track.cold[i].group_timestamp, track.cold[i].seq, 1, i);
        for (loia::usize i = 0; i < track.empty_groups.size(); ++i)
            order.emplace_back(track.empty_groups[i].group_timestamp, track.empty_groups[i].seq, 2, i);
        loia::sort(order.begin(), order.end());

        loia::usize groups = 0;
        for (loia::usize i = 0; i < order.size(); ++i)
            if (i == 0 || loia::get<0>(order[i]) != loia::get<0>(order[i - 1])) ++groups;
        loia::format_to(out, "groups {}\n", groups);
        for (loia::usize begin = 0; begin < order.size();) {
            loia::usize end = begin;
            loia::usize events = 0;
            while (end < order.size() && loia::get<0>(order[end]) == loia::get<0>(order[begin])) {
                if (loia::get<2>(order[end]) != 2) ++events;
                ++end;
            }
            loia::format_to(out, "group {} {}\n", loia::get<0>(order[begin]), events);
            for (loia::usize i = begin; i < end; ++i) {
                const loia::usize index = loia::get<3>(order[i]);
                if (loia::get<2>(order[i]) == 0)
                    note(track, track.notes[index]);
                else if (loia::get<2>(order[i]) == 1)
                    cold(track.cold[index]);
            }
            begin = end;
        }
    }

    void score(const engrave::score::PlaybackScore &score) {
        out.append("projection-v2\n");
        for (const auto &[id, events] : score.tracks) track(id, events);
        // The terminator lets a reader reject a truncated projection
        loia::format_to(out, "end-projection {}\n", score.tracks.size());
    }

    loia::StrView view() const noexcept { return out.view(); }

    loia::String str() const { return loia::String(out.view()); }
};
} // namespace engrave::runtime::test
