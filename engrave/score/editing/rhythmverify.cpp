// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {

// The full verifier and incremental patches share this exact ordered emitter.
void emit_row(loia::usize score_idx, const Score &score, const Measure &bar, loia::Vec<RhythmViolation> &out,
              loia::HashSet<DomId> *inputs = nullptr) {
    const auto depend = [&](const DurationElement &event) {
        if (!inputs) return;
        for (const EngravingObject *at = &event; at && !at->is_score(); at = at->parent()) {
            inputs->insert(at->dom_id());
            if (at->is_measure()) break;
        }
        for (auto *ancestor = event.tuplet(); ancestor; ancestor = ancestor->tuplet()) inputs->insert(ancestor->dom_id());
    };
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
            if (cr->tuplet()) depend(*cr);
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
            depend(*member);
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

RhythmPatch inspect_row(MasterScore &master, loia::usize ordinal, const Score &score, const Measure &bar, const RhythmBaseline *before,
                        loia::String &failure) {
    ++master.normalize_tracking.stats.rhythm_rows;
    RhythmPatch patch{{score.dom_id(), bar.dom_id()}, {}, {}};
    loia::Vec<RhythmViolation> violations;
    loia::HashSet<DomId> inputs;
    emit_row(ordinal, score, bar, violations, &inputs);
    for (auto input : inputs) patch.inputs.push_back(input);
    loia::HashMap<loia::String, loia::usize> indices;
    for (auto &v : violations) {
        // Compare with the frozen global set, even when a previous row repaired this key.
        if (before && failure.empty() && !before->multiplicity.contains(v.key))
            failure = loia::format("measure rhythm integrity violation: {}", v.message);
        const auto [it, inserted] = indices.emplace(v.key, patch.defects.size());
        if (inserted)
            patch.defects.push_back({loia::move(v.key), 1});
        else
            ++patch.defects[it->second].count;
    }
    return patch;
}

void add_row(RhythmBaseline &baseline, RhythmPatch &&patch) {
    for (const auto &d : patch.defects) baseline.multiplicity[d.key] += d.count;
    if (!patch.defects.empty()) baseline.nonempty.emplace(patch.row, loia::move(patch.defects));
    for (auto id : patch.inputs) baseline.readers[id].insert(patch.row);
    if (!patch.inputs.empty()) baseline.inputs.emplace(patch.row, loia::move(patch.inputs));
}

void subtract_row(RhythmBaseline &baseline, RhythmRowId row) {
    if (auto it = baseline.nonempty.find(row); it != baseline.nonempty.end()) {
        for (const auto &d : it->second) {
            auto count = baseline.multiplicity.find(d.key);
            if (count == baseline.multiplicity.end() || count->second < d.count) loia::panic("inconsistent rhythm baseline");
            count->second -= d.count;
            if (!count->second) baseline.multiplicity.erase(d.key);
        }
        baseline.nonempty.erase(row);
    }
    if (auto it = baseline.inputs.find(row); it != baseline.inputs.end()) {
        for (auto id : it->second) {
            auto &readers = baseline.readers[id];
            readers.erase(row);
            if (readers.empty()) baseline.readers.erase(id);
        }
        baseline.inputs.erase(row);
    }
}

RhythmBaseline scan_document(MasterScore &master, const RhythmBaseline *before, loia::String &failure) {
    ++master.normalize_tracking.stats.baseline_rebuilds;
    RhythmBaseline result;
    loia::usize ordinal = 0;
    for (auto *score : master.score_list_view()) {
        result.ordinals.emplace(score->dom_id(), ordinal);
        for (auto *bar = score->first_measure(); bar; bar = bar->next_measure())
            add_row(result, inspect_row(master, ordinal, *score, *bar, before, failure));
        ++ordinal;
    }
    result.document_epoch = master.document_epoch;
    return result;
}

bool ordinals_match(MasterScore &master, const RhythmBaseline &baseline) noexcept {
    loia::usize ordinal = 0;
    for (auto *score : master.score_list_view()) {
        const auto it = baseline.ordinals.find(score->dom_id());
        if (it == baseline.ordinals.end() || it->second != ordinal) return false;
        ++ordinal;
    }
    return ordinal == baseline.ordinals.size();
}

} // namespace

extern "C++" {
void MutationSession::ensure_baseline() {
    auto &master = *master_score_;
    if (!master.normalize_tracking.force_full && master.rhythm_baseline.document_epoch == master.document_epoch &&
        ordinals_match(master, master.rhythm_baseline)) {
        return;
    }
    loia::String unused;
    master.rhythm_baseline = scan_document(master, nullptr, unused);
}

loia::Expected<void, loia::String> MutationSession::stage_rhythm() {
    auto &master = *master_score_;
    const auto &baseline = master.rhythm_baseline;
    const auto *before = master.cmd_state().mutation_count ? &baseline : nullptr;
    patches_.clear();
    replacement_.reset();
    prepared_epoch_ = 0;
    loia::String failure;
    bool full = master.normalize_tracking.force_full || impact.scope >= EditScope::PartTopology ||
                (impact.effects & (edit_effect::stretch | edit_effect::topology));
    if (!full && (impact.effects & edit_effect::rhythm)) {
        struct Dirty {
            loia::usize ordinal;
            Score *score;
            Measure *bar;
        };

        loia::Vec<Dirty> dirty;
        for (auto row : impact.rows) {
            auto ordinal = baseline.ordinals.find(row.score);
            auto *score = master.resolve_score_slot(row.score);
            if (!score || ordinal == baseline.ordinals.end()) {
                full = true;
                break;
            }
            auto *bar = resolve_dom_handle(score, MeasureId{row.bar});
            if (!bar || bar->score() != score || score->measures()->at(bar->list_index()) != bar) {
                patches_.push_back({row, {}, {}});
                continue;
            }
            dirty.push_back({ordinal->second, score, bar});
        }
        if (!full) {
            // List order remains authoritative even for duplicate or malformed ticks.
            loia::sort(dirty.begin(), dirty.end(), [](const Dirty &a, const Dirty &b) noexcept {
                return a.ordinal < b.ordinal || (a.ordinal == b.ordinal && a.bar->list_index() < b.bar->list_index());
            });
            for (const auto &d : dirty) patches_.push_back(inspect_row(master, d.ordinal, *d.score, *d.bar, before, failure));
        }
    }
    if (full) replacement_ = scan_document(master, before, failure);
    if (!failure.empty()) return loia::Unexpected(loia::move(failure));
    prepared_epoch_ = master.document_epoch;
    return {};
}

void MutationSession::publish_rhythm() {
    auto &baseline = master_score_->rhythm_baseline;
    if (replacement_)
        baseline = loia::move(*replacement_);
    else {
        // Subtract only at publication. No failed prepare or abort can consume the old keys.
        for (auto &patch : patches_) {
            subtract_row(baseline, patch.row);
            add_row(baseline, loia::move(patch));
        }
    }
    baseline.document_epoch = prepared_epoch_;
    discard_rhythm();
}

void MutationSession::discard_rhythm() {
    patches_.clear();
    replacement_.reset();
    impact = {};
    prepared_epoch_ = 0;
}

} // extern "C++"

loia::Vec<RhythmViolation> verify_rhythm(const MasterScore &master) {
    loia::Vec<RhythmViolation> violations;
    const auto scores = master.score_list();
    for (loia::usize s = 0; s < scores.size(); ++s) {
        for (const auto *bar = scores[s]->first_measure(); bar; bar = bar->next_measure()) {
            emit_row(s, *scores[s], *bar, violations);
        }
    }
    return violations;
}

} // namespace engrave::score
