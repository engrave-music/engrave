// Evidence cases of InsertMeasures, RemoveMeasures, SetTimeSig, SetKeySig,
// InsertClef and SetLayoutBreak.

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/io.h>

#include "engrave/tests/harness/harness.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/timesig.h"
#include "engraving/types/typesconv.h"

namespace engrave::harness { namespace {

using mu::engraving::ClefType;
using mu::engraving::EngravingItem;
using mu::engraving::Key;
using mu::engraving::KeySig;
using mu::engraving::LayoutBreak;
using mu::engraving::LayoutBreakType;
using mu::engraving::Measure;
using mu::engraving::MeasureBase;
using mu::engraving::Score;
using mu::engraving::Segment;
using mu::engraving::SegmentType;
using mu::engraving::Staff;
using mu::engraving::TConv;
using mu::engraving::TimeSig;

loia::usize count_of(const Fingerprint &print, loia::StrView type) {
    loia::usize count = 0;
    for (const loia::String &row : print.ids) {
        const auto space = row.find(' ');
        if (!space) continue;
        const loia::StrView rest = loia::StrView(row).substr(*space + 1);
        if (rest.substr(0, rest.find(' ').value_or(rest.size())) == type) ++count;
    }
    return count;
}

bool has_id(const Fingerprint &print, const ElementId &id) {
    const loia::String prefix = to_string(id) + " ";
    return loia::any_of(print.ids.begin(), print.ids.end(), [&prefix](const loia::String &row) { return row.starts_with(prefix); });
}

bool break_on(const MeasureBase &measure, LayoutBreakType kind) {
    switch (kind) {
        case LayoutBreakType::LINE: return measure.line_break();
        case LayoutBreakType::PAGE: return measure.page_break();
        case LayoutBreakType::SECTION: return measure.section_break();
        case LayoutBreakType::NOBREAK: return measure.no_break();
    }
    return false;
}

bool has_break_element(const MeasureBase &measure, LayoutBreakType kind) {
    for (const EngravingItem *item : measure.el()) {
        if (item->is_layout_break() && static_cast<const LayoutBreak *>(item)->layout_break_type() == kind) return true;
    }
    return false;
}

loia::Vec<loia::Vec<ClefType>> clefs_of(Document &document, const mu::engraving::Fraction &tick) {
    loia::Vec<loia::Vec<ClefType>> clefs;
    for (Score *score : scores_of(document)) {
        loia::Vec<ClefType> row;
        for (loia::usize staff = 0; staff < score->nstaves(); ++staff) row.push_back(score->staff(staff)->clef(tick));
        clefs.push_back(loia::move(row));
    }
    return clefs;
}

loia::Vec<loia::Vec<Key>> keys_of(Document &document, const mu::engraving::Fraction &tick) {
    loia::Vec<loia::Vec<Key>> keys;
    for (Score *score : scores_of(document)) {
        loia::Vec<Key> row;
        const Measure *measure = score->tick2measure(tick);
        const Segment *segment = measure ? measure->find_segment(SegmentType::KEY_SIG, tick) : nullptr;
        for (loia::usize staff = 0; staff < score->nstaves(); ++staff) {
            const EngravingItem *item = segment ? segment->element(staff * ::mu::engraving::voices) : nullptr;
            row.push_back(item && item->is_key_sig() ? static_cast<const KeySig *>(item)->concert_key() : Key::INVALID);
        }
        keys.push_back(loia::move(row));
    }
    return keys;
}

OpCase insert_case(loia::String name, loia::String fixture, int at, int count) {
    auto was = loia::make_arc<loia::Vec<ElementId>>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [was, at, count](Document &document) {
                was->clear();
                for (Score *score : scores_of(document)) was->push_back(id_of(measure_of(*score, loia::usize(at))));
                return make_batch(InsertMeasures{.before = Ref{was->front()}, .count = count});
            },
        .expect = [was, at, count](Document &document, const Fingerprint &before, const Fingerprint &after) -> loia::String {
            const loia::Vec<Score *> scores = scores_of(document);
            if (count_of(after, "Measure") != count_of(before, "Measure") + loia::usize(count) * scores.size())
                return loia::format("the score does not have {} more measures per part", count);
            for (loia::usize s = 0; s < scores.size(); ++s) {
                const Measure *moved = measure_at(scores[s], at + count);
                if (!moved || id_of(*moved) != (*was)[s]) return loia::format("part {} lost the measure it had at {}", s, at);
                for (int i = 0; i < count; ++i) {
                    const Measure *made = measure_at(scores[s], at + i);
                    if (!made) return loia::format("part {} has no measure at {}", s, at + i);
                    if (made->timesig() != moved->timesig()) return "an inserted measure took another time signature";
                    if (has_id(before, id_of(*made))) return "an inserted measure holds an id that was taken already";
                    if (!has_id(after, id_of(*made))) return "an inserted measure was given no id";
                }
            }
            return {};
        },
    };
}

OpCase append_frame_case() {
    return {
        .name = "InsertMeasures a frame at the end",
        .fixture = "repeat_with_2_voltas.mscx",
        .make = [](Document &) { return make_batch(InsertMeasures{.before = loia::nullopt, .count = 1, .kind = "VBox"}); },
        .expect = [](Document &document, const Fingerprint &before, const Fingerprint &after) -> loia::String {
            if (count_of(after, "VBox") != count_of(before, "VBox") + 1) return "the frame count is not one higher";
            MeasureBase *last = master_of(document).last();
            if (!last || !last->is_v_box()) return "the master does not end with the frame";
            if (!has_id(after, id_of(*last))) return "the new frame has no id";
            return {};
        },
    };
}

OpCase remove_case(loia::String name, loia::String fixture, int from, int count) {
    struct Shared {
        loia::Vec<loia::Vec<ElementId>> removed;
        loia::Vec<loia::Vec<ElementId>> left;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [shared, from, count](Document &document) {
                shared->removed.clear();
                shared->left.clear();
                for (Score *score : scores_of(document)) {
                    const loia::Vec<Measure *> measures = measures_of(score);
                    if (from + count > int(measures.size())) loia::panic("the fixture is too short");
                    loia::Vec<ElementId> removed;
                    loia::Vec<ElementId> left;
                    for (int i = 0; i < int(measures.size()); ++i)
                        (i < from || i >= from + count ? left : removed).push_back(id_of(*measures[loia::usize(i)]));
                    shared->removed.push_back(loia::move(removed));
                    shared->left.push_back(loia::move(left));
                }
                const auto &master = shared->removed.front();
                return make_batch(RemoveMeasures{master.front(), master.back()});
            },
        .expect = [shared, count](Document &document, const Fingerprint &before, const Fingerprint &after) -> loia::String {
            const loia::Vec<Score *> scores = scores_of(document);
            if (count_of(before, "Measure") != count_of(after, "Measure") + loia::usize(count) * scores.size())
                return "the measure count did not drop by the removed range";
            for (loia::usize s = 0; s < scores.size(); ++s) {
                loia::Vec<ElementId> now;
                for (Measure *measure : measures_of(scores[s])) now.push_back(id_of(*measure));
                if (now != shared->left[s]) return loia::format("part {} does not keep the measures it had", s);
                for (const ElementId &id : shared->removed[s])
                    if (has_id(after, id)) return "a removed measure still has its id";
            }
            return {};
        },
    };
}

OpCase time_sig_case(loia::String name, loia::String fixture, int at, Fraction sig) {
    auto tick = loia::make_arc<mu::engraving::Fraction>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [tick, at, sig](Document &document) {
                Measure &target = measure_of(master_of(document), loia::usize(at));
                *tick = target.tick();
                return make_batch(SetTimeSig{.measure = id_of(target), .sig = sig});
            },
        .expect = [tick, sig](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            const mu::engraving::Fraction wanted(int(sig.num), int(sig.den));
            for (Score *score : scores_of(document)) {
                Measure *measure = score->tick2measure(*tick);
                if (!measure) return "the measure at the tick is gone";
                if (measure->timesig() != wanted) return "the measure kept its time signature";
                if (measure->ticks() != wanted) return "the measure kept its length";
                const Segment *segment = measure->find_segment(SegmentType::TIME_SIG, measure->tick());
                const EngravingItem *item = segment ? segment->element(0) : nullptr;
                if (!item || !item->is_time_sig()) return "the measure starts without a time signature";
                if (static_cast<const TimeSig *>(item)->sig() != wanted) return "the time signature element kept its value";
                for (Measure *each = measure; each; each = each->next_measure())
                    if (each->timesig() != wanted) return "a measure after it kept its time signature";
            }
            return {};
        },
    };
}

OpCase key_case(loia::String name, loia::String fixture, int at, int key, loia::Optional<int> staff) {
    struct Shared {
        mu::engraving::Fraction tick;
        loia::Vec<loia::Vec<Key>> was;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [shared, at, key, staff](Document &document) {
                Measure &target = measure_of(master_of(document), loia::usize(at));
                shared->tick = target.tick();
                shared->was = keys_of(document, shared->tick);
                loia::Optional<Ref> which;
                if (staff) {
                    if (loia::usize(*staff) >= master_of(document).nstaves()) loia::panic("no such staff");
                    which = id_of(*master_of(document).staff(mu::engraving::staff_idx_t(*staff)));
                }
                return make_batch(SetKeySig{.measure = id_of(target), .key = key, .staff = which});
            },
        .expect = [shared, key, staff](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            const auto now = keys_of(document, shared->tick);
            const loia::Vec<Staff *> group =
                staff ? master_of(document).staff(mu::engraving::staff_idx_t(*staff))->staff_list() : loia::Vec<Staff *>{};
            const loia::Vec<Score *> scores = scores_of(document);
            for (loia::usize s = 0; s < now.size(); ++s) {
                for (loia::usize i = 0; i < now[s].size(); ++i) {
                    const bool changes =
                        !staff || loia::contains(loia::Span<Staff *const>(group.data(), group.size()), scores[s]->staff(i));
                    const Key wanted = changes ? static_cast<Key>(key) : shared->was[s][i];
                    if (now[s][i] != wanted) return loia::format("part {} staff {} has key {}", s, i, int(now[s][i]));
                }
            }
            return {};
        },
    };
}

OpCase clef_case(loia::String name, loia::String fixture, int at, int segment, int staff, ClefType clef) {
    struct Shared {
        mu::engraving::Fraction tick;
        loia::Vec<loia::Vec<ClefType>> was;
    };

    auto shared = loia::make_arc<Shared>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [shared, at, segment, staff, clef](Document &document) {
                Measure &measure = measure_of(master_of(document), loia::usize(at));
                Segment *where = measure.first(SegmentType::CHORD_REST);
                for (int i = 0; i < segment && where; ++i) where = where->next(SegmentType::CHORD_REST);
                if (!where) loia::panic("the measure has no such segment");
                shared->tick = where->tick();
                shared->was = clefs_of(document, shared->tick);
                const SegmentAddress address{.measure = id_of(measure),
                                             .staff = staff,
                                             .voice = 0,
                                             .tick = {where->tick().numerator(), where->tick().denominator()},
                                             .kind = "ChordRest"};
                return make_batch(InsertClef{.at = address, .clef = loia::String(TConv::to_xml(clef))});
            },
        .expect = [shared, staff, clef](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            const auto now = clefs_of(document, shared->tick);
            const loia::Vec<Staff *> group = master_of(document).staff(mu::engraving::staff_idx_t(staff))->staff_list();
            const loia::Vec<Score *> scores = scores_of(document);
            for (loia::usize s = 0; s < now.size(); ++s) {
                for (loia::usize i = 0; i < now[s].size(); ++i) {
                    const ClefType wanted = loia::contains(loia::Span<Staff *const>(group.data(), group.size()), scores[s]->staff(i)) ?
                                                clef :
                                                shared->was[s][i];
                    if (now[s][i] != wanted)
                        return loia::format("part {} staff {} has clef {} instead of {}", s, i, int(now[s][i]), int(wanted));
                }
            }
            return {};
        },
    };
}

OpCase break_case(loia::String name, loia::String fixture, int at, LayoutBreakType kind, bool on) {
    auto was = loia::make_arc<loia::Vec<bool>>();
    return {
        .name = loia::move(name),
        .fixture = loia::move(fixture),
        .make =
            [was, at, kind, on](Document &document) {
                was->clear();
                for (Score *score : scores_of(document)) was->push_back(break_on(measure_of(*score, loia::usize(at)), kind));
                Measure &target = measure_of(master_of(document), loia::usize(at));
                return make_batch(SetLayoutBreak{.measure = id_of(target), .kind = loia::String(TConv::to_xml(kind)), .on = on});
            },
        .expect = [was, at, kind, on](Document &document, const Fingerprint &, const Fingerprint &) -> loia::String {
            const loia::Vec<Score *> scores = scores_of(document);
            for (loia::usize s = 0; s < scores.size(); ++s) {
                const Measure *measure = measure_at(scores[s], at);
                if (!measure) return "the measure is gone";
                const bool wanted = s == 0 ? on : (*was)[s];
                if (break_on(*measure, kind) != wanted)
                    return loia::format("part {} measure {} has its break {}", s, at, wanted ? "off" : "on");
                if (has_break_element(*measure, kind) != wanted)
                    return loia::format("part {}: the break element does not match the flag", s);
                if (wanted && kind == LayoutBreakType::PAGE && measure->line_break()) return "a line break survived a page break";
            }
            return {};
        },
    };
}

const bool registered = register_cases({
    insert_case("InsertMeasures two measures before the fourth", "pedal.mscx", 3, 2),
    append_frame_case(),

    remove_case("RemoveMeasures the last measure in linked parts", "linked_parts.mscx", 1, 1),
    remove_case("RemoveMeasures the third and fourth", "repeat_with_2_voltas.mscx", 2, 2),

    time_sig_case("SetTimeSig 3/4 from the second measure", "hairpins_and_repeats.mscx", 1, Fraction{3, 4}),
    time_sig_case("SetTimeSig 6/8 from the fifth measure", "pedal.mscx", 4, Fraction{6, 8}),

    key_case("SetKeySig three sharps on every staff", "linked_parts.mscx", 0, 3, loia::nullopt),
    key_case("SetKeySig three flats on the second staff", "layout_elements.mscx", 1, -3, 1),

    clef_case("InsertClef a treble clef on the lower staff", "pedal.mscx", 2, 0, 1, ClefType::G),
    clef_case("InsertClef a tenor clef mid-measure", "custom_part_name.mscx", 0, 1, 0, ClefType::C3),

    break_case("SetLayoutBreak a page break", "custom_part_name.mscx", 1, LayoutBreakType::PAGE, true),
    break_case("SetLayoutBreak a line break off", "layout_elements.mscx", 5, LayoutBreakType::LINE, false),
});

}} // namespace engrave::harness
