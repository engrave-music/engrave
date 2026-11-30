// SPDX-License-Identifier: GPL-3.0-only
// Bounded structural queries over the live engraving DOM.
#include "score_query.h"

#include <stdexcept>
#include <vector>

#include <base/algo.h>
#include <base/fmt.h>
#include <base/optional.h>
#include <base/span.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>
#include <base/vec.h>

#include "engraving/dom/chord.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/spannermap.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tie.h"
#include "engraving/infrastructure/eid.h"
#include "engraving/infrastructure/eidregister.h"
#include "global/hashmap.h"

namespace music {
using namespace mu::engraving;

namespace {

constexpr base::usize max_region_measures = 128;
constexpr base::usize max_note_results = 4096;
constexpr base::usize max_projection_measures = 1024;
constexpr base::usize max_projection_notes = 16384;
constexpr base::usize max_projection_spans = 4096;
constexpr base::usize max_projection_parts = 256;
constexpr base::usize projection_block_measures = 128;

base::Vec<Measure *> standard_measures(Score *score) {
    base::Vec<Measure *> measures;
    for (Measure *measure = score->first_measure(); measure; measure = measure->next_measure()) {
        measures.push_back(measure);
    }
    return measures;
}

base::String stable_eid_string(const EngravingObject *object) {
    if (!object) throw std::runtime_error("Cannot assign an EID to a null score object");
    EID eid = object->eid();
    if (!eid.is_valid()) eid = object->assign_new_eid();
    if (!eid.is_valid()) throw std::runtime_error("Failed to assign a stable score EID");
    return base::String(eid.to_std_string());
}

base::Vec<staff_idx_t> part_staff_indices(Score *score, Part *part) {
    base::Vec<staff_idx_t> result;
    if (!part) throw std::invalid_argument("Score region part is null");
    for (Staff *staff : part->staves()) {
        const staff_idx_t index = score->staff_idx(staff);
        if (index == muse::nidx) throw std::runtime_error("Part staff is not present in the score");
        result.push_back(index);
    }
    if (result.empty()) throw std::runtime_error("Part has no staves");
    return result;
}

Measure *enclosed_measure(EngravingItem *item) {
    for (EngravingObject *object = item; object; object = object->ownership_parent()) {
        if (object->is_measure()) return to_measure(object);
    }
    return nullptr;
}

Part *item_part(EngravingItem *item) {
    Staff *staff = item ? item->staff() : nullptr;
    return staff ? staff->part() : nullptr;
}

// Per-score data shared by every region captured from the same DOM state. The
// measure list and the spanner map are scanned once so a whole-score snapshot
// does not repeat that work for every 128-measure block.
struct QueryCapture {
    base::Vec<Measure *> measures;
    muse::HashMap<const Measure *, base::usize> measure_indices;
    muse::HashMap<const Measure *, base::String> measure_ids;
    muse::HashMap<const Part *, muse::HashSet<const Chord *>> spanned_chords;
    base::Vec<Spanner *> spanners;
};

QueryCapture make_query_capture(Score *score) {
    QueryCapture capture;
    capture.measures = standard_measures(score);
    capture.measure_indices.reserve(capture.measures.size());
    for (base::usize i = 0; i < capture.measures.size(); ++i) capture.measure_indices.emplace(capture.measures[i], i);

    // Chord-anchored slurs and other spanners are not exposed through Note's
    // spanner lists, so collect their chords per part in the same pass.
    muse::HashSet<const Spanner *> seen;
    for (const auto &entry : score->spanner_map().map()) {
        Spanner *spanner = entry.second;
        if (!spanner || !seen.insert(spanner).second) continue;
        capture.spanners.push_back(spanner);
        if (spanner->is_tie()) continue;
        Part *part = item_part(spanner);
        if (!part) continue;
        auto &chords = capture.spanned_chords[part];
        const auto add_anchor_chord = [&](EngravingItem *anchor) {
            if (!anchor) return;
            if (anchor->is_chord())
                chords.insert(to_chord(anchor));
            else if (anchor->is_note())
                chords.insert(to_note(anchor)->chord());
        };
        add_anchor_chord(spanner->start_element());
        add_anchor_chord(spanner->end_element());
    }
    return capture;
}

base::String measure_id(QueryCapture &capture, Measure *measure) {
    const auto found = capture.measure_ids.find(measure);
    if (found != capture.measure_ids.end()) return found->second;
    base::String id = stable_eid_string(measure);
    capture.measure_ids.emplace(measure, id);
    return id;
}

// Measure and segment anchors carry no meaningful voice; every other anchor
// must match the requested voice, when one was requested.
bool voice_matches(base::Optional<unsigned> voice, const EngravingItem *anchor) {
    if (!voice || !anchor || anchor->is_measure() || anchor->is_segment()) return true;
    return static_cast<unsigned>(anchor->voice()) == *voice;
}

bool anchor_inside(const QueryCapture &capture, Part *part, base::usize first, base::usize last, EngravingItem *anchor) {
    if (!anchor) return false;
    // Note/chord/rest anchors must match the selected part.
    if (!anchor->is_measure() && !anchor->is_segment()) {
        const Part *anchor_part = item_part(anchor);
        if (anchor_part && anchor_part != part) return false;
    }
    Measure *anchor_measure = enclosed_measure(anchor);
    const auto found = capture.measure_indices.find(anchor_measure);
    if (found == capture.measure_indices.end()) return false;
    return found->second >= first && found->second < last;
}

// Captures the notes of one part/measure window. note_limit caps the returned
// notes; the whole-score snapshot passes the remaining projection capacity so
// the public 4096-note region cap is not inherited by its blocks.
base::Vec<NoteView> capture_region_notes(QueryCapture &capture, Score *score, Part *part, base::usize part_index, base::usize first,
                                         base::usize last, base::Span<const unsigned> voices, base::Optional<unsigned> voice,
                                         base::Optional<base::usize> note_limit, bool detect_cross_region, bool &cross_region) {
    base::Vec<NoteView> notes;
    const base::Vec<staff_idx_t> staff_indices = part_staff_indices(score, part);
    // An anchor in another voice is outside the requested voice window rather
    // than a reason to ignore the whole tie or spanner.
    const auto inside = [&](EngravingItem *anchor) {
        return voice_matches(voice, anchor) && anchor_inside(capture, part, first, last, anchor);
    };
    const auto spanned = capture.spanned_chords.find(part);
    const auto *spanned_chords = spanned == capture.spanned_chords.end() ? nullptr : &spanned->second;

    for (base::usize index = first; index < last; ++index) {
        Measure *measure = capture.measures[index];
        for (Segment *segment = measure->first(SegmentType::CHORD_REST); segment; segment = segment->next(SegmentType::CHORD_REST)) {
            for (const staff_idx_t staff_index : staff_indices) {
                for (const unsigned current_voice : voices) {
                    EngravingItem *item = segment->element(staff2track(staff_index, current_voice));
                    if (!item || !item->is_chord()) continue;
                    Chord *chord = to_chord(item);
                    // Grace notes have no independent duration in this model and
                    // are explicitly outside the stable pitch-edit contract.
                    if (chord->is_grace()) continue;
                    if (voice && static_cast<unsigned>(chord->voice()) != *voice) continue;
                    for (Note *note : chord->notes()) {
                        if (!note) continue;
                        if (note_limit && notes.size() >= *note_limit) {
                            throw ScoreQueryLimit("Score query exceeds the note result bound");
                        }

                        Measure *note_measure = chord->measure();
                        base::usize note_measure_index = index;
                        const auto measure_pos = capture.measure_indices.find(note_measure);
                        if (measure_pos != capture.measure_indices.end()) {
                            note_measure_index = measure_pos->second;
                        }
                        const base::String note_measure_id = measure_id(capture, note_measure ? note_measure : measure);

                        const bool tied = note->tie_for() != nullptr || note->tie_back() != nullptr;
                        const bool is_spanned = !note->spanner_for().empty() || !note->spanner_back().empty() ||
                                                (spanned_chords && spanned_chords->count(chord) != 0);

                        if (detect_cross_region && tied) {
                            if (note->tie_for() && !inside(note->tie_for()->end_note())) {
                                cross_region = true;
                            }
                            if (note->tie_back() && !inside(note->tie_back()->start_note())) {
                                cross_region = true;
                            }
                        }
                        if (detect_cross_region && !cross_region && is_spanned) {
                            const auto crosses = [&](const std::vector<Spanner *> &spanners) {
                                for (Spanner *spanner : spanners) {
                                    if (!spanner) continue;
                                    EngravingItem *start = spanner->start_element();
                                    EngravingItem *end = spanner->end_element();
                                    if (!start && !end) continue;
                                    // Ignore a spanner only when neither anchor
                                    // belongs to this query; one anchor in
                                    // another voice lies outside the window.
                                    if (!voice_matches(voice, start) && !voice_matches(voice, end)) continue;
                                    if (!inside(start) || !inside(end)) return true;
                                }
                                return false;
                            };
                            if (crosses(note->spanner_for()) || crosses(note->spanner_back())) cross_region = true;
                        }

                        notes.push_back({stable_eid_string(note), note_measure_id, part_index, chord->staff_idx(), note_measure_index,
                                         static_cast<unsigned>(chord->voice()), chord->tick().ticks(), chord->actual_ticks().ticks(),
                                         note->pitch(), tied, is_spanned});
                    }
                }
            }
        }
    }
    return notes;
}
} // namespace

ScoreRegionView query_score_region(mu::engraving::MasterScore *score, const ScoreRegion &region) {
    if (!score) throw std::invalid_argument("A master score is required");
    if (region.measure_count > ::music::max_region_measures)
        throw std::invalid_argument("Score region exceeds the 128-measure query bound");
    if (region.voice && *region.voice >= ::mu::engraving::voices) throw std::invalid_argument("Score region voice must be in 0..3");

    const std::vector<Part *> &parts = score->parts();
    if (region.part_index >= parts.size()) throw std::invalid_argument("Score region part index is out of range");
    Part *part = parts[region.part_index];

    QueryCapture capture = make_query_capture(score);
    const base::Vec<Measure *> &measures = capture.measures;
    if (region.first_measure > measures.size() || region.measure_count > measures.size() - region.first_measure) {
        throw std::invalid_argument("Score region measure range is out of bounds");
    }

    ScoreRegionView view;
    const base::usize first = region.first_measure;
    const base::usize last = first + region.measure_count;
    view.measures.reserve(region.measure_count);
    for (base::usize index = first; index < last; ++index) {
        Measure *measure = measures[index];
        view.measures.push_back({measure_id(capture, measure), index, measure->tick().ticks(), measure->ticks().ticks()});
    }

    base::Vec<unsigned> voices;
    if (region.voice) {
        voices.push_back(*region.voice);
    } else {
        for (unsigned voice = 0; voice < static_cast<unsigned>(::mu::engraving::voices); ++voice) voices.push_back(voice);
    }

    // A tie or spanner is cross-region when either anchor lies outside the
    // requested part/measure/voice window.
    bool cross_region = false;
    if (last > first) {
        const int region_start = measures[first]->tick().ticks();
        const int region_end = measures[last - 1]->end_tick().ticks();
        const auto inside = [&](EngravingItem *anchor) {
            return voice_matches(region.voice, anchor) && anchor_inside(capture, part, first, last, anchor);
        };
        for (Spanner *spanner : capture.spanners) {
            if (item_part(spanner) != part) continue;
            // Skip only when neither anchor is in the requested voice; an
            // anchor in another voice is outside the window, so such a spanner
            // still crosses it.
            if (!voice_matches(region.voice, spanner->start_element()) && !voice_matches(region.voice, spanner->end_element())) {
                continue;
            }
            const bool start_inside = inside(spanner->start_element());
            const bool end_inside = inside(spanner->end_element());
            if (start_inside != end_inside) {
                cross_region = true;
            } else if (!start_inside && !end_inside && !spanner->is_tie()) {
                const int spanner_start = spanner->tick().ticks();
                const int spanner_end = spanner_start + spanner->ticks().ticks();
                if (spanner_end > region_start && spanner_start < region_end) cross_region = true;
            }
        }
    }

    view.notes = capture_region_notes(capture, score, part, region.part_index, first, last, voices, region.voice, ::music::max_note_results,
                                      true, cross_region);
    view.has_cross_region_spanners = cross_region;
    return view;
}

ScoreReadProjection snapshot_score_projection(mu::engraving::MasterScore *score) {
    if (!score) throw std::invalid_argument("A master score is required");
    ScoreReadProjection projection;
    projection.part_count = score->parts().size();
    const auto unavailable = [&](const char *reason) {
        ScoreReadProjection result;
        result.part_count = projection.part_count;
        result.unavailable_reason = reason;
        return result;
    };
    if (projection.part_count > ::music::max_projection_parts) return unavailable("Score exceeds 256-part snapshot limit");

    QueryCapture capture = make_query_capture(score);
    if (capture.measures.size() > ::music::max_projection_measures) return unavailable("Score exceeds 1024-measure snapshot limit");
    // Check the spanner bound before capturing notes: an over-budget score is
    // unavailable regardless of how many notes it holds.
    if (capture.spanners.size() > ::music::max_projection_spans) return unavailable("Score exceeds 4096-spanner snapshot limit");

    projection.measures.reserve(capture.measures.size());
    for (base::usize index = 0; index < capture.measures.size(); ++index) {
        Measure *measure = capture.measures[index];
        projection.measures.push_back({measure_id(capture, measure), index, measure->tick().ticks(), measure->ticks().ticks()});
    }

    base::Vec<unsigned> all_voices;
    for (unsigned voice = 0; voice < static_cast<unsigned>(::mu::engraving::voices); ++voice) all_voices.push_back(voice);

    for (base::usize part = 0; part < projection.part_count; ++part) {
        for (base::usize first = 0; first < capture.measures.size(); first += ::music::projection_block_measures) {
            const base::usize count = base::min(::music::projection_block_measures, capture.measures.size() - first);
            const base::usize remaining = ::music::max_projection_notes - projection.notes.size();
            bool unused_cross_region = false;
            base::Vec<NoteView> notes;
            try {
                notes = capture_region_notes(capture, score, score->parts()[part], part, first, first + count, all_voices, base::nullopt,
                                             remaining, false, unused_cross_region);
            } catch (const ScoreQueryLimit &) {
                return unavailable("Score exceeds 16384-note snapshot limit");
            }
            projection.notes.reserve(projection.notes.size() + notes.size());
            for (NoteView &note : notes) {
                projection.notes.push_back(base::move(note));
            }
        }
    }

    const auto part_index = [&](const Part *part) -> base::Optional<base::usize> {
        const auto &parts = score->parts();
        const auto it = base::find(parts.begin(), parts.end(), part);
        if (it == parts.end()) return {};
        return static_cast<base::usize>(it - parts.begin());
    };
    const auto endpoint = [&](EngravingItem *item) {
        ScoreSpanEndpoint result;
        if (!item) return result;
        result.part_index = part_index(item_part(item));
        if (!item->is_measure() && !item->is_segment()) result.voice = static_cast<unsigned>(item->voice());
        const auto it = capture.measure_indices.find(enclosed_measure(item));
        if (it != capture.measure_indices.end()) result.measure_index = it->second;
        return result;
    };
    muse::HashSet<const Spanner *> captured;
    const auto capture_span = [&](Spanner *span) {
        if (!span || !captured.insert(span).second) return true;
        if (projection.spans.size() == ::music::max_projection_spans) return false;
        projection.spans.push_back({part_index(item_part(span)), endpoint(span->start_element()), endpoint(span->end_element()),
                                    span->tick().ticks(), span->tick2().ticks(), span->is_tie()});
        return true;
    };
    for (Spanner *span : capture.spanners) {
        if (!capture_span(span)) return unavailable("Score exceeds 4096-spanner snapshot limit");
    }
    // Ties are not guaranteed to be present in SpannerMap.
    for (auto *measure : capture.measures) {
        for (auto *segment = measure->first(SegmentType::CHORD_REST); segment; segment = segment->next(SegmentType::CHORD_REST)) {
            for (track_idx_t track = 0; track < score->ntracks(); ++track) {
                auto *item = segment->element(track);
                if (!item || !item->is_chord()) continue;
                for (auto *note : to_chord(item)->notes()) {
                    if (!capture_span(note->tie_for()) || !capture_span(note->tie_back()))
                        return unavailable("Score exceeds 4096-spanner snapshot limit");
                    for (auto *span : note->spanner_for())
                        if (!capture_span(span)) return unavailable("Score exceeds 4096-spanner snapshot limit");
                    for (auto *span : note->spanner_back())
                        if (!capture_span(span)) return unavailable("Score exceeds 4096-spanner snapshot limit");
                }
            }
        }
    }
    projection.complete = true;
    return projection;
}

ScoreRegionView query_score_projection(const ScoreReadProjection &projection, const ScoreRegion &region) {
    if (!projection.complete)
        throw ScoreQueryLimit(base::format("Score projection unavailable: {}", projection.unavailable_reason).c_str());
    if (region.part_index >= projection.part_count || region.measure_count > ::music::max_region_measures ||
        (region.voice && *region.voice >= ::mu::engraving::voices) || region.first_measure > projection.measures.size() ||
        region.measure_count > projection.measures.size() - region.first_measure)
        throw std::invalid_argument("Score projection region is out of bounds");
    ScoreRegionView result;
    const base::usize first = region.first_measure, end = first + region.measure_count;
    result.measures.assign(projection.measures.begin() + first, projection.measures.begin() + end);
    for (const auto &note : projection.notes) {
        if (note.part_index != region.part_index || note.measure_index < first || note.measure_index >= end ||
            (region.voice && note.voice != *region.voice))
            continue;
        if (result.notes.size() == ::music::max_note_results) throw ScoreQueryLimit("Score region query exceeds 4096 notes");
        result.notes.push_back(note);
    }
    const auto inside = [&](const ScoreSpanEndpoint &point) {
        return point.measure_index && *point.measure_index >= first && *point.measure_index < end &&
               (!point.part_index || *point.part_index == region.part_index) &&
               (!region.voice || !point.voice || *point.voice == *region.voice);
    };
    const auto span_voice_matches = [&](const ScoreSpanEndpoint &point) {
        return !region.voice || !point.voice || *point.voice == *region.voice;
    };
    if (first != end) {
        const int first_tick = projection.measures[first].tick;
        const int last_tick = projection.measures[end - 1].tick + projection.measures[end - 1].duration_ticks;
        for (const auto &span : projection.spans) {
            const bool belongs = (span.part_index && *span.part_index == region.part_index) ||
                                 (span.start.part_index && *span.start.part_index == region.part_index) ||
                                 (span.end.part_index && *span.end.part_index == region.part_index);
            if (!belongs) continue;
            // Skip a spanner only when neither anchor belongs to the requested
            // voice; an anchor in another voice counts as outside the window.
            if (!span_voice_matches(span.start) && !span_voice_matches(span.end)) continue;
            const bool start_inside = inside(span.start), end_inside = inside(span.end);
            if (start_inside != end_inside ||
                (!start_inside && !end_inside && !span.tie && span.last_tick > first_tick && span.first_tick < last_tick)) {
                result.has_cross_region_spanners = true;
                break;
            }
        }
    }
    return result;
}
} // namespace music
