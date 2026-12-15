// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {

void collect_measure_violations(loia::usize score_idx, const Score &score, const Measure &bar, loia::Vec<RhythmViolation> &out) {
    const auto bar_start = bar.tick();
    const auto bar_len = bar.ticks();
    const auto bar_end = bar.end_tick();
    const auto add = [&](loia::String key, loia::StrView message) { out.push_back({loia::move(key), loia::String(message)}); };
    if (bar_len.numerator64() <= 0 || bar_len.denominator64() <= 0 || bar_end != bar_start + bar_len) {
        add(loia::format("bar:{}:{}/{}:{}/{}:len", score_idx, bar_start.numerator64(), bar_start.denominator64(), bar_len.numerator64(),
                         bar_len.denominator64()),
            "measure has a non-positive or inconsistent length");
        return;
    }
    if (const auto *next = bar.next_measure(); next && next->tick() != bar_end) {
        add(loia::format("bar:{}:{}/{}:{}/{}:contig", score_idx, bar_start.numerator64(), bar_start.denominator64(), bar_end.numerator64(),
                         bar_end.denominator64()),
            "adjacent measures are not contiguous");
    }
    const auto ntracks = score.ntracks();
    loia::Vec<Fraction> track_end(ntracks);
    for (auto &end : track_end) end = bar_start;
    loia::Vec<loia::u8> track_seen(ntracks);
    loia::HashSet<const Tuplet *> tuplets;
    for (const auto *seg = bar.first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
        const auto seg_tick = seg->tick();
        if (seg_tick < bar_start || seg_tick >= bar_end) {
            add(loia::format("seg:{}:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), seg_tick.numerator64(),
                             seg_tick.denominator64()),
                "chord or rest segment falls outside its measure");
            continue;
        }
        for (const auto *item : seg->elist()) {
            if (!item || !item->is_chord_rest()) continue;
            const auto *cr = to_chord_rest(item);
            const auto track = cr->track();
            if (track >= ntracks) {
                add(loia::format("cr:{}:{}/{}:{}:track", score_idx, bar_start.numerator64(), bar_start.denominator64(), track),
                    "chord or rest track is outside the score");
                continue;
            }
            const auto written = cr->ticks();
            const auto actual = cr->actual_ticks();
            const auto cr_end = cr->end_tick();
            if (written.numerator64() <= 0 || actual.numerator64() <= 0) {
                add(loia::format("cr:{}:{}/{}:{}:nonpos:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 seg_tick.numerator64(), seg_tick.denominator64()),
                    "chord or rest has a non-positive duration");
                continue;
            }
            if (cr_end <= seg_tick || cr_end > bar_end) {
                add(loia::format("cr:{}:{}/{}:{}:bounds:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 seg_tick.numerator64(), seg_tick.denominator64(), cr_end.numerator64(), cr_end.denominator64()),
                    "chord or rest extends beyond its measure");
            }
            if (track_seen[track] && seg_tick < track_end[track]) {
                add(loia::format("cr:{}:{}/{}:{}:overlap:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 seg_tick.numerator64(), seg_tick.denominator64(), track_end[track].numerator64(),
                                 track_end[track].denominator64()),
                    "overlapping chords or rests in the same voice");
            }
            if (track2voice(track) == 0 && seg_tick > track_end[track]) {
                add(loia::format("cr:{}:{}/{}:{}:v0gap:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 track_end[track].numerator64(), track_end[track].denominator64(), seg_tick.numerator64(),
                                 seg_tick.denominator64()),
                    "primary voice has an uncovered gap in its measure");
            }
            if (cr->is_rest() && cr->is_full_measure_rest() && !cr->tuplet() && actual != bar_len) {
                add(loia::format("cr:{}:{}/{}:{}:fmr:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                                 actual.numerator64(), actual.denominator64()),
                    "full-measure rest does not match its measure's actual length");
            }
            for (const auto *tup = cr->tuplet(); tup; tup = tup->tuplet()) {
                tuplets.insert(tup);
                const auto tup_start = tup->tick();
                const auto tup_actual = tup->actual_ticks();
                if (tup_actual.numerator64() <= 0) continue;
                const auto tup_end = tup_start + tup_actual;
                if (seg_tick < tup_start || cr_end > tup_end) {
                    add(loia::format("tup:{}:{}/{}:{}:member:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(),
                                     track, seg_tick.numerator64(), seg_tick.denominator64(), cr_end.numerator64(), cr_end.denominator64()),
                        "tuplet member falls outside its tuplet");
                }
            }
            track_seen[track] = 1;
            track_end[track] = cr_end;
        }
    }
    for (const auto *tup : tuplets) {
        const auto tup_start = tup->tick();
        const auto tup_actual = tup->actual_ticks();
        const auto track = tup->track();
        if (tup_actual.numerator64() <= 0) {
            add(loia::format("tup:{}:{}/{}:{}:nonpos:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                             tup_start.numerator64(), tup_start.denominator64()),
                "tuplet has a non-positive duration");
            continue;
        }
        const auto tup_end = tup_start + tup_actual;
        if (tup_start < bar_start || tup_end > bar_end) {
            add(loia::format("tup:{}:{}/{}:{}:bounds:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                             tup_start.numerator64(), tup_start.denominator64(), tup_end.numerator64(), tup_end.denominator64()),
                "tuplet extends beyond its measure");
        }

        struct Span {
            Fraction start;
            Fraction end;
        };

        loia::Vec<Span> spans;
        spans.reserve(tup->elements().size());
        bool bad_member = false;
        for (const auto *member : tup->elements()) {
            if (!member) {
                bad_member = true;
                continue;
            }
            const auto m_start = member->tick();
            const auto m_actual = member->actual_ticks();
            if (m_actual.numerator64() <= 0) {
                bad_member = true;
                continue;
            }
            spans.push_back({m_start, m_start + m_actual});
        }
        loia::sort(spans.begin(), spans.end(),
                   [](const Span &a, const Span &b) noexcept { return a.start < b.start || (a.start == b.start && a.end < b.end); });
        Fraction cursor = tup_start;
        bool complete = !bad_member && !spans.empty();
        for (const auto &span : spans) {
            if (span.start != cursor || span.end > tup_end) {
                complete = false;
                break;
            }
            cursor = span.end;
        }
        if (!complete || cursor != tup_end) {
            add(loia::format("tup:{}:{}/{}:{}:coverage:{}/{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                             tup_start.numerator64(), tup_start.denominator64(), tup_end.numerator64(), tup_end.denominator64()),
                "tuplet members do not contiguously cover their tuplet");
        }
    }
    for (loia::usize staff = 0; staff < score.nstaves(); ++staff) {
        const auto track = staff2track(staff, 0);
        if (!track_seen[track] || track_end[track] != bar_end) {
            add(loia::format("v0:{}:{}/{}:{}:{}/{}", score_idx, bar_start.numerator64(), bar_start.denominator64(), track,
                             track_end[track].numerator64(), track_end[track].denominator64()),
                "primary voice does not fill its measure");
        }
    }
}

} // namespace

loia::Vec<RhythmViolation> verify_rhythm(const MasterScore &master) {
    loia::Vec<RhythmViolation> violations;
    const auto scores = const_cast<MasterScore &>(master).score_list();
    for (loia::usize s = 0; s < scores.size(); ++s) {
        for (const auto *bar = scores[s]->first_measure(); bar; bar = bar->next_measure()) {
            collect_measure_violations(s, *scores[s], *bar, violations);
        }
    }
    return violations;
}

} // namespace engrave::score
