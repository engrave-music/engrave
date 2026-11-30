// The read API: outline(), query() and get().  They answer from the live document
// through the handle walk (handles.h), the property catalogue (pid_support.h) and
// the value codec, and take the music the engine itself derives - the metadata, the
// staves, the measures, the signatures - from the score code in
// engrave/src/score/, so that a read says what the host's own tools said.

#include <cmath>
#include <limits>
#include <string>
#include <variant>

#include <base/algo.h>
#include <base/expected.h>
#include <base/fmt.h>
#include <base/optional.h>
#include <base/span.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>
#include <base/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/pid_support.h"
#include "engrave/src/api/state.h"
#include "engrave/src/api/value_codec.h"
#include "engrave/src/score/score_metadata.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/engravingobject.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/linkedobjects.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurebase.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/property.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/textbase.h"
#include "engraving/dom/timesig.h"
#include "engraving/engravingproject.h"
#include "engraving/types/constants.h"
#include "engraving/types/typesconv.h"
#include "global/hashmap.h"
#include <engrave/document.h>
#include <engrave/query.h>

namespace engrave {
namespace {

using mu::engraving::ChordRest;
using mu::engraving::EngravingItem;
using mu::engraving::EngravingObject;
using mu::engraving::MasterScore;
using mu::engraving::Measure;
using mu::engraving::MeasureBase;
using mu::engraving::Page;
using mu::engraving::Part;
using mu::engraving::Pid;
using mu::engraving::Score;
using mu::engraving::Segment;
using mu::engraving::Spanner;
using mu::engraving::Staff;
using mu::engraving::StaffGroup;
using mu::engraving::StaffType;

base::Unexpected<Error> fail(ErrorCode code, base::String message) { return base::Unexpected(Error{code, base::move(message)}); }

// Ticks per whole note: the engine divides a quarter note into Constants::DIVISION.
constexpr base::i64 whole_note_ticks = 4 * mu::engraving::Constants::division;

// Outline positions retain their tick-grid representation.
Fraction whole_notes(int ticks) { return {ticks, whole_note_ticks}; }

// Whether a is before b. Inputs have positive denominators; comparisons cover
// the full int64 range without overflowing on unreduced fractions.
bool before(const Fraction &a, const Fraction &b) { return a < b; }

Fraction fraction_of(const mu::engraving::Fraction &value) { return {value.numerator64(), value.denominator64()}; }

Fraction musical_time(mu::engraving::Fraction value) {
    value.reduce();
    return fraction_of(value);
}

base::String plain_text(const muse::String &text) { return text.to_base_string(); }

// --- properties -----------------------------------------------------------

PropertyRead read_property(const EngravingObject &object, Pid pid) {
    const mu::engraving::PType type = mu::engraving::property_type(pid);
    PropertyRead read;
    read.name = api::name_of(pid);
    const auto actual = object.get_property(pid);
    read.value = api::to_value(type, actual);
    const mu::engraving::PropertyValue fallback = object.property_default(pid);
    if (fallback.is_valid() && api::kind_of(type) == ValueKind::ENUM) {
        // Some source defaults are typed sentinels (e.g. ClefType::INVALID),
        // not serializable enum tokens. Compare their engine values directly.
        read.is_default = actual == fallback;
    } else if (fallback.is_valid()) {
        const Value default_value = api::to_value(type, fallback);
        const auto *actual_fraction = std::get_if<Fraction>(&read.value);
        const auto *default_fraction = std::get_if<Fraction>(&default_value);
        // A written signature can carry meaning in its unreduced terms.
        read.is_default = actual_fraction && default_fraction ?
                              actual_fraction->num == default_fraction->num && actual_fraction->den == default_fraction->den :
                              read.value == default_value;
    }
    read.styled = object.is_styled(pid);
    if (read.styled && pid == Pid::PLACEMENT && object.is_engraving_item() &&
        mu::engraving::to_engraving_item(&object)->has_voice_assignment_properties()) {
        read.styled = object.get_property(Pid::DIRECTION).value<mu::engraving::DirectionV>() == mu::engraving::DirectionV::AUTO;
    }
    return read;
}

// The Pids a list of catalogue names names.  NotFound for a name the catalogue does
// not know, before anything is read.
Result<base::Vec<Pid>> named_pids(const base::Vec<base::String> &names) {
    base::Vec<Pid> pids;
    pids.reserve(names.size());
    for (const base::String &name : names) {
        const Pid pid = api::pid_of(name);
        if (pid == Pid::END) return fail(ErrorCode::NOT_FOUND, base::format("no property '{}'", name));
        pids.push_back(pid);
    }
    return pids;
}

bool has_property(const base::Vec<Pid> &pids, Pid pid) { return base::find(pids.begin(), pids.end(), pid) != pids.end(); }

// --- where an element is --------------------------------------------------

int score_index(MasterScore &master, const Score *score) {
    int index = 0;
    for (const Score *candidate : master.score_list()) {
        if (candidate == score) return index;
        ++index;
    }
    return -1;
}

// The measures of one score in score order, with the start tick of each, so that the
// measure an element sits in is one search rather than a walk per element.
struct MeasureLookup {
    base::Vec<Measure *> measures;
    base::Vec<Fraction> ticks;

    explicit MeasureLookup(Score &score) {
        for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
            measures.push_back(measure);
            ticks.push_back(fraction_of(measure->tick()));
        }
    }

    base::i32 index_of_tick(const Fraction &tick, bool end_barline) const {
        const auto found =
            end_barline ? base::lower_bound(ticks.begin(), ticks.end(), tick) : base::upper_bound(ticks.begin(), ticks.end(), tick);
        if (found == ticks.begin()) return -1;
        const auto index = static_cast<base::usize>(found - ticks.begin() - 1);
        const auto end = fraction_of(measures[index]->end_tick());
        return (tick < end || (end_barline && tick == end)) ? static_cast<base::i32>(index) : -1;
    }

    base::i32 index_of(const Measure *measure) const {
        const auto found = base::find(measures.begin(), measures.end(), measure);
        return found == measures.end() ? -1 : static_cast<base::i32>(found - measures.begin());
    }
};

mu::engraving::Fraction duration_of(const EngravingItem &item) {
    if (item.is_chord_rest()) {
        const auto &rest = static_cast<const ChordRest &>(item);
        // A grace note has no length of its own in this model.
        if (rest.is_chord() && mu::engraving::to_chord(&rest)->is_grace()) return {};
        return rest.actual_ticks();
    }
    if (item.is_spanner()) return static_cast<const Spanner &>(item).ticks();
    return {};
}

// The position of an element and the measure it sits in.
struct Where {
    Fraction tick;
    Fraction duration;
    base::i32 measure_index = -1;
    base::Optional<ElementId> measure;
};

Where where_of(const EngravingObject &object, const MeasureLookup &index) {
    Where where;
    if (object.is_measure()) {
        const Measure *measure = mu::engraving::to_measure(&object);
        where.tick = musical_time(measure->tick());
        where.duration = musical_time(measure->ticks());
        where.measure_index = index.index_of(measure);
    } else if (object.is_engraving_item()) {
        const auto &item = static_cast<const EngravingItem &>(object);
        where.tick = musical_time(item.tick());
        where.duration = musical_time(duration_of(item));
        const auto *barline_segment = item.is_segment() ? &item : item.is_bar_line() ? item.ownership_parent() : nullptr;
        const bool end_barline =
            barline_segment && barline_segment->is_segment() && mu::engraving::to_segment(barline_segment)->is_end_bar_line_type();
        where.measure_index = index.index_of_tick(where.tick, end_barline);
    } else {
        return where; // the score, a part or a staff: not at a position
    }
    if (where.measure_index >= 0) {
        const Measure *measure = index.measures[static_cast<base::usize>(where.measure_index)];
        if (measure->eid().is_valid()) where.measure = from_engine(measure->eid());
    }
    return where;
}

// The staff and voice an element sits on; both -1 for an element that is not on one.
base::Pair<base::i32, base::i32> staff_and_voice(const EngravingObject &object) {
    if (!object.is_engraving_item()) return {-1, -1};
    const auto track = static_cast<const EngravingItem &>(object).track();
    if (track == muse::nidx) return {-1, -1};
    return {static_cast<base::i32>(track / mu::engraving::voices), static_cast<base::i32>(track % mu::engraving::voices)};
}

// The nearest element above this one that has an id.  The score itself is not one:
// it is the document, not the element's parent.
base::Optional<ElementId> parent_of(const EngravingObject &object) {
    for (EngravingObject *parent = object.ownership_parent(); parent; parent = parent->ownership_parent()) {
        if (parent->type() == mu::engraving::ElementType::SCORE) return base::nullopt;
        if (parent->eid().is_valid()) return from_engine(parent->eid());
    }
    return base::nullopt;
}

// The ids of an element's link group, master first.  Empty when it has no links.
base::Vec<ElementId> links_of(const EngravingObject &object, MasterScore &master) {
    base::Vec<ElementId> links;
    const mu::engraving::LinkedObjects *group = object.links();
    if (!group) return links;
    base::Vec<base::Pair<int, ElementId>> ordered;
    for (const EngravingObject *member : *group) {
        if (!member || !member->eid().is_valid()) continue;
        ordered.emplace_back(score_index(master, member->score()), from_engine(member->eid()));
    }
    base::sort(ordered.begin(), ordered.end());
    links.reserve(ordered.size());
    for (const auto &[index, id] : ordered) links.push_back(id);
    return links;
}

base::Optional<LayoutBox> box_of(const EngravingItem &source, const Score &score) {
    const EngravingItem *copy = score.layout_copy(source);
    const EngravingItem &item = copy ? *copy : source;
    const MeasureBase *base = const_cast<EngravingItem &>(item).find_measure_base();
    const Page *page = base ? base->page() : nullptr;
    if (!page) return base::nullopt;
    const mu::engraving::page_idx_t index = score.page_idx(page);
    if (index == muse::nidx) return base::nullopt;
    const mu::engraving::RectF box = item.page_bounding_rect(mu::engraving::LdAccess::MAYBE_NOTINITED);
    return LayoutBox{static_cast<base::i32>(index), box.x(), box.y(), box.width(), box.height()};
}

// --- the outline ----------------------------------------------------------

base::StrView staff_group(StaffGroup group) {
    switch (group) {
        case StaffGroup::STANDARD: return "pitched";
        case StaffGroup::PERCUSSION: return "percussion";
        case StaffGroup::TAB: return "tablature";
        case StaffGroup::JIANPU: return "jianpu";
    }
    return "unknown";
}

// A part's index in its score's part list, which is what StaffInfo::part means.
base::i32 part_index(const Score &score, const Part *part) {
    const auto &parts = score.parts();
    const auto found = base::find(parts.begin(), parts.end(), part);
    return found == parts.end() ? -1 : static_cast<base::i32>(found - parts.begin());
}

void fill_parts(Outline &outline, Score &score) {
    for (Part *part : score.parts()) {
        PartInfo info;
        if (part->eid().is_valid()) info.id = from_engine(part->eid());
        info.name = plain_text(part->long_name());
        info.instrument_id = part->instrument_id().to_base_string();
        for (Staff *staff : part->staves()) {
            StaffInfo row;
            if (staff->eid().is_valid()) row.id = from_engine(staff->eid());
            row.index = static_cast<base::i32>(staff->idx());
            row.part = part_index(score, part);
            const StaffType *type = staff->staff_type(mu::engraving::Fraction(0, 1));
            if (type) {
                row.group = staff_group(type->group());
                row.lines = type->lines();
                row.invisible = type->invisible();
            }
            info.staves.push_back(base::move(row));
        }
        outline.parts.push_back(base::move(info));
    }
}

void fill_measures(Outline &outline, Score &score) {
    for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
        MeasureInfo info;
        if (measure->eid().is_valid()) info.id = from_engine(measure->eid());
        info.index = static_cast<base::i32>(outline.measures.size());
        info.tick = whole_notes(measure->tick().ticks());
        info.duration = whole_notes(measure->ticks().ticks());
        outline.measures.push_back(base::move(info));
    }
}

// The time signatures, key signatures and tempo markings of a score, in the order a
// score shows them: by tick, then staff, then type.
void fill_signatures(Outline &outline, Score &score) {
    for (Measure *measure = score.first_measure(); measure; measure = measure->next_measure()) {
        for (Segment *segment = measure->first(); segment; segment = segment->next()) {
            if (segment->is_time_sig_type() || segment->is_key_sig_type()) {
                for (EngravingItem *item : segment->elist()) {
                    if (!item || item->generated()) continue;
                    SignatureInfo info;
                    if (item->is_time_sig()) {
                        const auto *time = mu::engraving::to_time_sig(item);
                        if (time->is_courtesy()) continue;
                        info.type = "TimeSig";
                        info.timesig = fraction_of(time->sig());
                    } else if (item->is_key_sig()) {
                        const auto *key = mu::engraving::to_key_sig(item);
                        if (key->is_courtesy()) continue;
                        info.type = "KeySig";
                        info.key = static_cast<base::i32>(key->concert_key());
                    } else {
                        continue;
                    }
                    info.tick = whole_notes(item->tick().ticks());
                    info.staff = staff_and_voice(*item).first;
                    if (takes_id(*item) && item->eid().is_valid()) info.id = from_engine(item->eid());
                    outline.signatures.push_back(base::move(info));
                }
            }
            for (EngravingItem *item : segment->annotations()) {
                if (!item || item->generated() || !item->is_tempo_text()) continue;
                const auto *tempo = mu::engraving::to_tempo_text(item);
                SignatureInfo info;
                info.type = "Tempo";
                info.tick = whole_notes(item->tick().ticks());
                info.bpm = std::round(tempo->tempo().val * 60.0 * 1e4) / 1e4;
                info.text = plain_text(tempo->plain_text());
                if (takes_id(*tempo) && tempo->eid().is_valid()) info.id = from_engine(tempo->eid());
                outline.signatures.push_back(base::move(info));
            }
        }
    }
    base::sort(outline.signatures.begin(), outline.signatures.end(), [](const SignatureInfo &a, const SignatureInfo &b) {
        if (before(a.tick, b.tick)) return true;
        if (before(b.tick, a.tick)) return false;
        if (a.staff != b.staff) return a.staff < b.staff;
        return a.type < b.type;
    });
}

base::Optional<base::i32> current_pages(const Score &score, base::u64 revision, base::u64 font_generation) {
    const auto &state = score.layout_state;
    if (state.dirty || state.revision != revision || state.font_generation != font_generation) return base::nullopt;
    return static_cast<base::i32>(score.npages());
}

void fill_excerpts(Outline &outline, MasterScore &master, base::u64 revision, base::u64 font_generation) {
    for (const mu::engraving::Excerpt *excerpt : master.excerpts()) {
        Score *score = excerpt ? excerpt->excerpt_score() : nullptr;
        if (!score) continue;
        ExcerptInfo info;
        if (score->eid().is_valid()) info.id = from_engine(score->eid());
        info.name = plain_text(excerpt->name());
        info.pages = current_pages(*score, revision, font_generation);
        outline.excerpts.push_back(base::move(info));
    }
}

// --- the query ------------------------------------------------------------

// The measure window a query asks for, as a half-open index range.
struct MeasureWindow {
    base::i32 first = 0;
    base::i32 last = 0; // one past the last measure
    bool given = false;
};

Result<MeasureWindow> measure_window(const Query &request, Score &score, MasterScore &master) {
    const base::usize count = score.nmeasures();
    const auto last_index = static_cast<base::i64>(count);
    MeasureWindow window;
    if ((request.first_measure || request.measure_count) && (request.from_measure || request.to_measure)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a query names its measure window by index or by id, not both");
    }
    if (!request.first_measure && !request.measure_count && !request.from_measure && !request.to_measure) {
        return window; // the whole score
    }
    const auto index_of = [&](const ElementId &id, base::StrView what) -> Result<base::i32> {
        const Result<Resolved> found = resolve(master, id);
        if (!found) return base::Unexpected(found.error());
        if (found->object->type() != mu::engraving::ElementType::MEASURE) {
            return fail(ErrorCode::INVALID_ARGUMENT, base::format("{} is not a measure", what));
        }
        const MeasureLookup index(score);
        const auto position = index.index_of(mu::engraving::to_measure(found->object));
        if (position < 0) return fail(ErrorCode::INVALID_ARGUMENT, base::format("{} is not a measure of the score", what));
        return position;
    };
    if (request.from_measure) {
        const Result<base::i32> first = index_of(*request.from_measure, "from_measure");
        if (!first) return base::Unexpected(first.error());
        window.first = *first;
    } else {
        window.first = request.first_measure.value_or(0);
    }
    base::i64 last;
    if (request.to_measure) {
        const Result<base::i32> end = index_of(*request.to_measure, "to_measure");
        if (!end) return base::Unexpected(end.error());
        last = base::i64{*end} + 1;
    } else if (request.measure_count) {
        last = base::i64{window.first} + *request.measure_count;
    } else {
        last = last_index;
    }
    window.given = true;
    if (window.first < 0 || last < window.first || last > last_index || last > std::numeric_limits<base::i32>::max()) {
        return fail(ErrorCode::INVALID_ARGUMENT,
                    base::format("the measure window [{}, {}) is not inside the score's {} measure(s)", window.first, last, count));
    }
    window.last = static_cast<base::i32>(last);
    if (static_cast<base::usize>(window.last - window.first) > max_query_measures) {
        return fail(ErrorCode::INVALID_ARGUMENT, base::format("a measure window is at most {} measures wide", max_query_measures));
    }
    return window;
}

bool contains(const base::Vec<base::i32> &values, base::i32 value) {
    return base::find(values.begin(), values.end(), value) != values.end();
}

// The sort key of a result: score, measure, tick, staff, voice, type, id.  Every field
// is a value of the element itself, so the order survives paging and repeated calls.
struct Order {
    int score = 0;
    base::i32 measure = -1;
    Fraction tick;
    base::i32 staff = -1;
    base::i32 voice = -1;
    base::String type;
    ElementId id;

    friend bool operator<(const Order &a, const Order &b) {
        if (a.score != b.score) return a.score < b.score;
        if (a.measure != b.measure) return a.measure < b.measure;
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.staff != b.staff) return a.staff < b.staff;
        if (a.voice != b.voice) return a.voice < b.voice;
        if (a.type != b.type) return a.type < b.type;
        return a.id < b.id;
    }
};

Order order_of(const ElementInfo &element, int score) {
    return Order{score, element.measure_index, element.tick, element.staff, element.voice, element.type, element.id};
}

} // namespace

Result<Outline> Document::outline(const ScoreSel &selection) {
    impl_->engine->check_thread();
    MasterScore &master = *impl_->project->master_score();
    const Result<Score *> selected = select_score(master, selection);
    if (!selected) return base::Unexpected(selected.error());
    Score &score = **selected;

    Outline outline;
    // The metadata is the engine's own derivation (title recognition, the tempo and
    // time signature summary, the page and measure counts); only the track list is
    // left out, because it is the audio engine's.
    const music::Json metadata = music::score_metadata(&score, base::Span<const music::ScoreMetadataTrack>{});
    const auto text = [&metadata](base::StrView key) { return music::json_as<base::String>(music::json_at(metadata, key)); };
    outline.title = text("title");
    outline.subtitle = text("subtitle");
    outline.composer = text("composer");
    outline.poet = text("poet");
    outline.timesig = text("timesig");
    outline.mscore_version = text("mscoreVersion");
    outline.file_version = music::json_as<base::i32>(music::json_at(metadata, "fileVersion"));
    outline.pages = current_pages(score, impl_->revision, impl_->engine->font_generation);
    outline.measure_count = music::json_as<base::i32>(music::json_at(metadata, "measures"));
    outline.key = music::json_as<base::i32>(music::json_at(metadata, "keysig"));
    outline.duration = music::json_as<double>(music::json_at(metadata, "duration"));

    fill_parts(outline, score);
    fill_measures(outline, score);
    fill_signatures(outline, score);
    fill_excerpts(outline, master, impl_->revision, impl_->engine->font_generation);
    return outline;
}

Result<QueryResult> Document::query(const Query &request) {
    impl_->engine->check_thread();
    MasterScore &master = *impl_->project->master_score();
    const Result<Score *> selected = select_score(master, request.score);
    if (!selected) return base::Unexpected(selected.error());
    Score &score = **selected;
    if (request.layout_boxes) impl_->ensure_layout(score);

    if (request.limit == 0) return fail(ErrorCode::INVALID_ARGUMENT, "a query limit is at least 1");
    if (request.limit > max_query_results) {
        return fail(ErrorCode::RESOURCE_LIMIT, base::format("a query reports at most {} elements at a time", max_query_results));
    }
    for (const base::String &type : request.types) {
        if (!api::has_type(type)) return fail(ErrorCode::INVALID_ARGUMENT, base::format("no element type '{}'", type));
    }
    const Result<base::Vec<Pid>> props = named_pids(request.props);
    if (!props) return base::Unexpected(props.error());
    const auto nstaves = static_cast<base::i32>(score.nstaves());
    for (const base::i32 staff : request.staves) {
        if (staff < 0 || staff >= nstaves) {
            return fail(ErrorCode::INVALID_ARGUMENT, base::format("staff {} is not one of the score's {}", staff, nstaves));
        }
    }
    for (const base::i32 voice : request.voices) {
        if (voice < 0 || voice >= static_cast<base::i32>(mu::engraving::voices)) {
            return fail(ErrorCode::INVALID_ARGUMENT, base::format("voice {} is not in 0..{}", voice, mu::engraving::voices - 1));
        }
    }
    if ((request.from_tick && request.from_tick->den <= 0) || (request.to_tick && request.to_tick->den <= 0)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a tick range must have positive denominators");
    }
    if (request.from_tick && request.to_tick && before(*request.to_tick, *request.from_tick)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a tick range ends before it starts");
    }
    const Result<MeasureWindow> window = measure_window(request, score, master);
    if (!window) return base::Unexpected(window.error());

    const int index = score_index(master, &score);
    const MeasureLookup measures(score);
    const ScoreSel selection = selection_of(score);
    // The properties of each type the query meets, so that a property an element does
    // not have is left out rather than read.
    muse::HashMap<base::StrView, base::Vec<Pid>> type_props;

    const auto matches = [&](const LiveId &entry) -> base::Optional<Where> {
        const EngravingObject &object = *entry.object;
        if (entry.placement.score != index) return base::nullopt;
        const base::StrView type = object.type_name();
        if (!request.types.empty() && base::find(request.types.begin(), request.types.end(), type) == request.types.end())
            return base::nullopt;
        const auto [staff, voice] = staff_and_voice(object);
        if (!request.staves.empty() && !contains(request.staves, staff)) return base::nullopt;
        if (!request.voices.empty() && !contains(request.voices, voice)) return base::nullopt;
        const Where where = where_of(object, measures);
        if (window->given && (where.measure_index < window->first || where.measure_index >= window->last)) return base::nullopt;
        if (request.from_tick && before(where.tick, *request.from_tick)) return base::nullopt;
        if (request.to_tick && !before(where.tick, *request.to_tick)) return base::nullopt;
        return where;
    };
    base::Vec<base::Pair<Order, ElementInfo>> rows;
    for (const LiveId &entry : live_ids(master)) {
        const auto matched = matches(entry);
        if (!matched) continue;
        EngravingObject &object = *entry.object;
        const base::StrView type = object.type_name();
        const auto [staff, voice] = staff_and_voice(object);
        const Where &where = *matched;

        ElementInfo info;
        info.id = entry.id;
        info.type = base::String(type);
        info.score = selection;
        info.measure = where.measure;
        info.measure_index = where.measure_index;
        info.staff = staff;
        info.voice = voice;
        info.tick = where.tick;
        info.duration = where.duration;
        info.parent = parent_of(object);
        info.links = links_of(object, master);
        if (object.is_engraving_item()) {
            const auto &item = static_cast<const EngravingItem &>(object);
            if (request.layout_boxes) info.box = box_of(item, score);
        }
        if (!props->empty()) {
            auto &known = type_props[type];
            if (known.empty()) known = api::pids_of(type);
            for (const Pid pid : *props) {
                if (has_property(known, pid)) info.props.push_back(read_property(object, pid));
            }
        }
        rows.emplace_back(order_of(info, index), base::move(info));
    }

    if (rows.size() > max_query_results) {
        return fail(ErrorCode::RESOURCE_LIMIT,
                    base::format("the query matches {} elements; one query reports at most {}", rows.size(), max_query_results));
    }
    base::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    if (request.cursor > rows.size()) {
        return fail(ErrorCode::INVALID_ARGUMENT,
                    base::format("the cursor {} is past the {} element(s) the query matches", request.cursor, rows.size()));
    }

    QueryResult result;
    result.total = rows.size();
    const base::usize end = base::min(rows.size(), request.cursor + request.limit);
    result.elements.reserve(end - request.cursor);
    for (base::usize i = request.cursor; i < end; ++i) result.elements.push_back(base::move(rows[i].second));
    if (end < rows.size()) result.next_cursor = end;
    return result;
}

Result<base::Vec<PropertyRead>> Document::get(const Ref &target, const base::Vec<base::String> &props) {
    impl_->engine->check_thread();
    MasterScore &master = *impl_->project->master_score();
    const auto read_target = [&]() -> Result<Resolved> {
        return std::visit(
            [&](const auto &value) -> Result<Resolved> {
                using T = base::decay_t<decltype(value)>;
                if constexpr (base::SameAs<T, OpRef>) {
                    return fail(ErrorCode::INVALID_ARGUMENT, "an OpRef names an element of a batch, not of the document");
                } else {
                    if constexpr (base::SameAs<T, Address>) {
                        const Result<void> prepared = std::visit(
                            [&](const auto &address) -> Result<void> {
                                using A = base::decay_t<decltype(address)>;
                                if constexpr (base::SameAs<A, PageAddress> || base::SameAs<A, SystemAddress>) {
                                    const auto selected = select_score(master, address.score);
                                    if (!selected) return fail(ErrorCode::STALE_HANDLE, selected.error().message);
                                    impl_->ensure_layout(**selected);
                                } else if constexpr (base::SameAs<A, SpannerSegmentAddress>) {
                                    const auto spanner = resolve(master, address.spanner);
                                    if (!spanner) return base::Unexpected(spanner.error());
                                    if (!spanner->object->is_spanner())
                                        return fail(ErrorCode::INVALID_ARGUMENT, "a spanner segment address names a spanner");
                                    impl_->ensure_layout(*spanner->object->score());
                                }
                                return {};
                            },
                            value);
                        if (!prepared) return base::Unexpected(prepared.error());
                    }
                    if constexpr (base::SameAs<T, ElementId> || base::SameAs<T, Address>) {
                        return resolve(master, value);
                    } else {
                        return fail(ErrorCode::INVALID_ARGUMENT, "ordinal and relative selectors are only available in edit batches");
                    }
                }
            },
            target);
    };
    Result<Resolved> resolved = read_target();
    if (!resolved) return base::Unexpected(resolved.error());
    const base::Vec<Pid> known = api::pids_of(resolved->object->type_name());
    Result<base::Vec<Pid>> named = props.empty() ? Result<base::Vec<Pid>>(known) : named_pids(props);
    if (!named) return base::Unexpected(named.error());
    for (base::usize i = 0; i < named->size(); ++i) {
        if (!has_property(known, (*named)[i]))
            return fail(ErrorCode::INVALID_ARGUMENT, base::format("a {} has no property '{}'", resolved->object->type_name(), props[i]));
    }
    base::Vec<PropertyRead> reads;
    reads.reserve(named->size());
    for (const Pid pid : *named) reads.push_back(read_property(*resolved->object, pid));
    return reads;
}

} // namespace engrave
