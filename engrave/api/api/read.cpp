// The read API: outline(), query() and get().  They answer from the live document
// through the handle walk, the property catalogue and the value codec.
// the value codec, and take the music the engine itself derives - the metadata, the
// staves, the measures, the signatures - from the score code in
// engrave/api/score/, so that a read says what the host's own tools said.

module engrave;

import loia;
import engrave.base;
import engrave.score.types;
import engrave.score.dom;
import engrave.api.internal;

namespace engrave {
namespace {

using engrave::score::ChordRest;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::MasterScore;
using engrave::score::Measure;
using engrave::score::MeasureBase;
using engrave::score::Page;
using engrave::score::Part;
using engrave::score::Pid;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::Spanner;
using engrave::score::Staff;
using engrave::score::StaffGroup;
using engrave::score::StaffType;

// Ticks per whole note: the engine divides a quarter note into Constants::DIVISION.
constexpr loia::i64 whole_note_ticks = 4 * engrave::score::Constants::division;

// Outline positions retain their tick-grid representation.
Fraction whole_notes(int ticks) { return {ticks, whole_note_ticks}; }

// Whether a is before b. Inputs have positive denominators; comparisons cover
// the full int64 range without overflowing on unreduced fractions.
bool before(const Fraction &a, const Fraction &b) noexcept { return a < b; }

Fraction fraction_of(const engrave::score::Fraction &value) { return {value.numerator64(), value.denominator64()}; }

Fraction musical_time(engrave::score::Fraction value) {
    value.reduce();
    return fraction_of(value);
}

loia::String plain_text(const loia::String &text) { return text; }

PropertyRead finish_property_read(Pid pid, const engrave::score::PropertyValue &actual, const engrave::score::PropertyValue &fallback,
                                  bool styled) {
    const engrave::score::PType type = engrave::score::property_type(pid);
    PropertyRead read;
    read.name = api::name_of(pid);
    read.value = api::to_value(type, actual);
    if (fallback.is_valid() && api::kind_of(type) == ValueKind::ENUM) {
        // Some source defaults are typed sentinels (e.g. ClefType::INVALID),
        // not serializable enum tokens. Compare their engine values directly.
        read.is_default = actual == fallback;
    } else if (fallback.is_valid()) {
        const Value default_value = api::to_value(type, fallback);
        const auto *actual_fraction = loia::get_if<Fraction>(&read.value);
        const auto *default_fraction = loia::get_if<Fraction>(&default_value);
        // A written signature can carry meaning in its unreduced terms.
        read.is_default = actual_fraction && default_fraction ?
                              actual_fraction->num == default_fraction->num && actual_fraction->den == default_fraction->den :
                              read.value == default_value;
    }
    read.styled = styled;
    return read;
}

PropertyRead read_property(const EngravingObject &object, Pid pid) {
    const auto actual = object.get_property(pid);
    const engrave::score::PropertyValue fallback = object.property_default(pid);
    bool styled = object.is_styled(pid);
    if (styled && pid == Pid::PLACEMENT && object.is_engraving_item() &&
        engrave::score::to_engraving_item(&object)->has_voice_assignment_properties()) {
        styled = object.get_property(Pid::DIRECTION).value<engrave::score::DirectionV>() == engrave::score::DirectionV::AUTO;
    }
    return finish_property_read(pid, actual, fallback, styled);
}

engrave::score::PropertyValue scaled_override_value(const Spanner &spanner, const engrave::score::AuthoredOverrideEntry &entry) {
    if (entry.unit == engrave::score::AuthoredOverrideUnit::NATIVE) return entry.value;
    const double scale = entry.unit == engrave::score::AuthoredOverrideUnit::SPATIUM ? spanner.style().spatium() : engrave::score::dpmm;
    if (engrave::score::property_type(entry.pid) == engrave::score::PType::POINT) {
        return entry.value.value<engrave::score::PointF>() * scale;
    }
    return entry.value.to_double() * scale;
}

loia::Vec<Pid> spanner_segment_pids(engrave::score::ElementType segment_type) {
    using engrave::score::ElementType;
    switch (segment_type) {
        case ElementType::SLUR_SEGMENT:
        case ElementType::TIE_SEGMENT:
        case ElementType::LAISSEZ_VIB_SEGMENT:
        case ElementType::PARTIAL_TIE_SEGMENT:
        case ElementType::HAMMER_ON_PULL_OFF_SEGMENT:
        case ElementType::TAPPING_HALF_SLUR_SEGMENT: {
            constexpr Pid k_pids[] = {
                Pid::APPEARANCE_LINKED_TO_MASTER,
                Pid::AUTOPLACE,
                Pid::COLOR,
                Pid::EXCLUDE_FROM_OTHER_PARTS,
                Pid::EXCLUDE_VERTICAL_ALIGN,
                Pid::GENERATED,
                Pid::HAS_PARENTHESES,
                Pid::MIN_DISTANCE,
                Pid::OFFSET,
                Pid::OFFSET2,
                Pid::PLACEMENT,
                Pid::POSITION_LINKED_TO_MASTER,
                Pid::SIZE_SPATIUM_DEPENDENT,
                Pid::SLUR_UOFF1,
                Pid::SLUR_UOFF2,
                Pid::SLUR_UOFF3,
                Pid::SLUR_UOFF4,
                Pid::SYSTEM_FLAG,
                Pid::TICK,
                Pid::TRACK,
                Pid::VISIBLE,
                Pid::VOICE,
                Pid::Z,
            };
            loia::Vec<Pid> out;
            out.reserve(loia::Span(k_pids).size());
            for (const Pid pid : k_pids) out.push_back(pid);
            return out;
        }
        case ElementType::GLISSANDO_SEGMENT:
        case ElementType::GRADUAL_TEMPO_CHANGE_SEGMENT:
        case ElementType::GUITAR_BEND_HOLD_SEGMENT:
        case ElementType::HAIRPIN_SEGMENT:
        case ElementType::HARMONIC_MARK_SEGMENT:
        case ElementType::LET_RING_SEGMENT:
        case ElementType::LYRICSLINE_SEGMENT:
        case ElementType::NOTELINE_SEGMENT:
        case ElementType::OTTAVA_SEGMENT:
        case ElementType::PALM_MUTE_SEGMENT:
        case ElementType::PARTIAL_LYRICSLINE_SEGMENT:
        case ElementType::PEDAL_SEGMENT:
        case ElementType::PICK_SCRAPE_SEGMENT:
        case ElementType::RASGUEADO_SEGMENT:
        case ElementType::TEXTLINE_SEGMENT:
        case ElementType::TRILL_SEGMENT:
        case ElementType::VIBRATO_SEGMENT:
        case ElementType::VOLTA_SEGMENT:
        case ElementType::WHAMMY_BAR_SEGMENT: {
            constexpr Pid k_pids[] = {
                Pid::APPEARANCE_LINKED_TO_MASTER,
                Pid::AUTOPLACE,
                Pid::COLOR,
                Pid::EXCLUDE_FROM_OTHER_PARTS,
                Pid::EXCLUDE_VERTICAL_ALIGN,
                Pid::GENERATED,
                Pid::HAS_PARENTHESES,
                Pid::MIN_DISTANCE,
                Pid::OFFSET,
                Pid::OFFSET2,
                Pid::PLACEMENT,
                Pid::POSITION_LINKED_TO_MASTER,
                Pid::SIZE_SPATIUM_DEPENDENT,
                Pid::SYSTEM_FLAG,
                Pid::TICK,
                Pid::TRACK,
                Pid::VISIBLE,
                Pid::VOICE,
                Pid::Z,
            };
            loia::Vec<Pid> out;
            out.reserve(loia::Span(k_pids).size());
            for (const Pid pid : k_pids) out.push_back(pid);
            return out;
        }
        case ElementType::GUITAR_BEND_SEGMENT: {
            constexpr Pid k_pids[] = {
                Pid::APPEARANCE_LINKED_TO_MASTER,
                Pid::AUTOPLACE,
                Pid::BEND_VERTEX_OFF,
                Pid::COLOR,
                Pid::EXCLUDE_FROM_OTHER_PARTS,
                Pid::EXCLUDE_VERTICAL_ALIGN,
                Pid::GENERATED,
                Pid::HAS_PARENTHESES,
                Pid::MIN_DISTANCE,
                Pid::OFFSET,
                Pid::OFFSET2,
                Pid::PLACEMENT,
                Pid::POSITION_LINKED_TO_MASTER,
                Pid::SIZE_SPATIUM_DEPENDENT,
                Pid::SYSTEM_FLAG,
                Pid::TICK,
                Pid::TRACK,
                Pid::VISIBLE,
                Pid::VOICE,
                Pid::Z,
            };
            loia::Vec<Pid> out;
            out.reserve(loia::Span(k_pids).size());
            for (const Pid pid : k_pids) out.push_back(pid);
            return out;
        }
        default: return api::pids_of(engrave::score::TConv::to_xml(segment_type));
    }
}

PropertyRead read_spanner_segment_property(const Spanner &spanner, loia::u32 index, engrave::score::ElementType segment_type, Pid pid) {
    using engrave::score::AuthoredChildKey;
    using engrave::score::AuthoredChildRole;
    using engrave::score::ElementType;
    using engrave::score::PlacementV;
    using engrave::score::PointF;
    using engrave::score::PropertyFlags;
    using engrave::score::PropertyValue;
    using engrave::score::Sid;

    const AuthoredChildKey key{AuthoredChildRole::SPANNER_SEGMENT, index};
    const auto *entry = spanner.authored_overrides.find(key, pid);
    const auto override_or = [&](const PropertyValue &inherited, const PropertyValue &default_val) -> PropertyValue {
        if (!entry) return inherited;
        if (entry->flags == PropertyFlags::STYLED) return default_val.is_valid() ? default_val : inherited;
        return entry->value.is_valid() ? scaled_override_value(spanner, *entry) : inherited;
    };

    PropertyValue actual;
    PropertyValue fallback;
    bool styled = false;

    switch (pid) {
        case Pid::APPEARANCE_LINKED_TO_MASTER:
        case Pid::POSITION_LINKED_TO_MASTER:
            fallback = segment_type == ElementType::GUITAR_BEND_SEGMENT ? spanner.property_default(pid) : PropertyValue(true);
            actual = segment_type == ElementType::GUITAR_BEND_SEGMENT ? spanner.get_property(pid) :
                                                                        override_or(spanner.get_property(pid), fallback);
            break;
        case Pid::AUTOPLACE: {
            fallback = true;
            const bool flag_enabled = override_or(spanner.get_property(pid), fallback).to_bool();
            actual = spanner.score() && spanner.style().style_b(Sid::AUTOPLACE_ENABLED) && flag_enabled;
            break;
        }
        case Pid::COLOR:
            if (spanner.is_s_line()) {
                fallback = spanner.property_default(pid);
                actual = spanner.get_property(pid);
            } else {
                fallback = PropertyValue::from_value(spanner.configuration()->default_color());
                actual = override_or(spanner.get_property(pid), fallback);
            }
            break;
        case Pid::EXCLUDE_FROM_OTHER_PARTS:
            actual = spanner.get_property(pid);
            fallback = spanner.property_default(pid);
            break;
        case Pid::EXCLUDE_VERTICAL_ALIGN:
            actual = false;
            fallback = false;
            break;
        case Pid::GENERATED:
            if (segment_type == ElementType::LYRICSLINE_SEGMENT || segment_type == ElementType::PARTIAL_LYRICSLINE_SEGMENT) {
                actual = spanner.get_property(pid);
                fallback = spanner.property_default(pid);
            } else {
                actual = false;
                fallback = false;
            }
            break;
        case Pid::HAS_PARENTHESES:
            actual = PropertyValue::from_value(engrave::score::ParenthesesMode::NONE);
            fallback = actual;
            break;
        case Pid::MIN_DISTANCE: {
            const Sid sid = engrave::score::spanner_segment_min_distance_sid(segment_type, spanner.system_flag());
            fallback = sid != Sid::NOSTYLE ? spanner.style_value(pid, sid) : PropertyValue(engrave::score::Spatium(0.0));
            actual = override_or(fallback, fallback);
            styled = sid != Sid::NOSTYLE && (!entry || entry->flags == PropertyFlags::STYLED);
            break;
        }
        case Pid::OFFSET:
        case Pid::OFFSET2:
        case Pid::BEND_VERTEX_OFF:
        case Pid::SLUR_UOFF1:
        case Pid::SLUR_UOFF2:
        case Pid::SLUR_UOFF3:
        case Pid::SLUR_UOFF4:
            fallback = PropertyValue::from_value(PointF());
            actual = override_or(fallback, fallback);
            break;
        case Pid::PLACEMENT:
            if (segment_type == ElementType::TRILL_SEGMENT || segment_type == ElementType::VIBRATO_SEGMENT) {
                actual = spanner.get_property(pid);
                fallback = spanner.property_default(pid);
            } else {
                fallback = PropertyValue::from_value(PlacementV::BELOW);
                const bool system_s_line =
                    engrave::score::spanner_segment_min_distance_sid(segment_type, spanner.system_flag()) != Sid::NOSTYLE;
                PlacementV place =
                    system_s_line ? spanner.placement() : override_or(spanner.get_property(pid), fallback).value<PlacementV>();
                if (place == PlacementV::ABOVE && spanner.is_system_object_below_bottom_staff()) {
                    place = PlacementV::BELOW;
                }
                actual = PropertyValue::from_value(place);
            }
            break;
        case Pid::SIZE_SPATIUM_DEPENDENT:
            fallback = spanner.property_default(pid);
            actual = override_or(PropertyValue(true), fallback);
            break;
        case Pid::SYSTEM_FLAG:
            actual = spanner.system_flag();
            fallback = spanner.property_default(pid);
            break;
        case Pid::TICK:
            actual = spanner.tick();
            fallback = spanner.property_default(pid);
            break;
        case Pid::TRACK:
            actual = spanner.track();
            fallback = spanner.property_default(pid);
            break;
        case Pid::VISIBLE:
            fallback = true;
            actual = override_or(spanner.visible(), fallback);
            break;
        case Pid::VOICE:
            actual = spanner.voice();
            fallback = spanner.property_default(pid);
            break;
        case Pid::Z: {
            const int def_z = engrave::score::default_z(segment_type);
            fallback = def_z;
            const int z = override_or(spanner.z(), fallback).to_int();
            actual = z == -1 ? def_z : z;
            break;
        }
        default:
            actual = spanner.get_property(pid);
            fallback = spanner.property_default(pid);
            break;
    }

    return finish_property_read(pid, actual, fallback, styled);
}

// The Pids a list of catalogue names names.  NotFound for a name the catalogue does
// not know, before anything is read.
Result<loia::Vec<Pid>> named_pids(const loia::Vec<loia::String> &names) {
    loia::Vec<Pid> pids;
    pids.reserve(names.size());
    for (const loia::String &name : names) {
        const Pid pid = api::pid_of(name);
        if (pid == Pid::END)
            return loia::Unexpected(
                Error{.code = ErrorCode::NOT_FOUND, .message = loia::format("no property '{}'", name), .reason = Reason::PROPERTY_UNKNOWN});
        pids.push_back(pid);
    }
    return pids;
}

bool has_property(const loia::Vec<Pid> &pids, Pid pid) { return loia::find(pids.begin(), pids.end(), pid) != pids.end(); }

int score_index(const MasterScore &master, const Score *score) {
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
    loia::Vec<const Measure *> measures;
    loia::Vec<Fraction> ticks;
    loia::Vec<loia::i32> printed_numbers;

    explicit MeasureLookup(const Score &score) {
        loia::i32 printed = 0;
        for (auto *measure : score.measures_view()) {
            measures.push_back(measure);
            ticks.push_back(fraction_of(measure->tick()));
            printed_numbers.push_back(measure->exclude_from_numbering() ? 0 : ++printed);
        }
    }

    loia::i32 index_of_tick(const Fraction &tick, bool end_barline) const {
        const auto found =
            end_barline ? loia::lower_bound(ticks.begin(), ticks.end(), tick) : loia::upper_bound(ticks.begin(), ticks.end(), tick);
        if (found == ticks.begin()) return -1;
        const auto index = static_cast<loia::usize>(found - ticks.begin() - 1);
        const auto end = fraction_of(measures[index]->end_tick());
        return (tick < end || (end_barline && tick == end)) ? static_cast<loia::i32>(index) : -1;
    }

    loia::i32 index_of(const Measure *measure) const {
        const auto found = loia::find(measures.begin(), measures.end(), measure);
        return found == measures.end() ? -1 : static_cast<loia::i32>(found - measures.begin());
    }
};

engrave::score::Fraction duration_of(const EngravingItem &item) {
    if (item.is_chord_rest()) {
        const auto &rest = static_cast<const ChordRest &>(item);
        // A grace note has no length of its own in this model.
        if (rest.is_chord() && engrave::score::to_chord(&rest)->is_grace()) return {};
        return rest.actual_ticks();
    }
    if (item.is_spanner()) return static_cast<const Spanner &>(item).ticks();
    return {};
}

// The position of an element and the measure it sits in.
struct Where {
    Fraction tick;
    Fraction duration;
    loia::i32 measure_index = -1;
    loia::Optional<ElementId> measure;
    loia::Optional<Fraction> offset;
};

Where where_of(const EngravingObject &object, const MeasureLookup &index) {
    Where where;
    if (object.is_measure()) {
        const Measure *measure = engrave::score::to_measure(&object);
        where.tick = musical_time(measure->tick());
        where.duration = musical_time(measure->ticks());
        where.measure_index = index.index_of(measure);
    } else if (object.is_engraving_item()) {
        const auto &item = static_cast<const EngravingItem &>(object);
        where.tick = musical_time(item.tick());
        where.duration = musical_time(duration_of(item));
        const auto *barline_segment = item.is_segment() ? &item : item.is_bar_line() ? item.ownership_parent() : nullptr;
        const bool end_barline =
            barline_segment && barline_segment->is_segment() && engrave::score::to_segment(barline_segment)->is_end_bar_line_type();
        where.measure_index = index.index_of_tick(where.tick, end_barline);
    } else {
        return where; // the score, a part or a staff: not at a position
    }
    if (where.measure_index >= 0) {
        const Measure *measure = index.measures[static_cast<loia::usize>(where.measure_index)];
        where.offset =
            object.is_measure() ? Fraction{} : musical_time(engrave::score::to_engraving_item(&object)->tick() - measure->tick());
        if (measure->eid().is_valid()) where.measure = from_engine(measure->eid());
    }
    return where;
}

// The staff and voice an element sits on; both -1 for an element that is not on one.
loia::Pair<loia::i32, loia::i32> staff_and_voice(const EngravingObject &object) {
    if (!object.is_engraving_item()) return {-1, -1};
    const auto track = static_cast<const EngravingItem &>(object).track();
    if (track == engrave::base::nidx) return {-1, -1};
    return {static_cast<loia::i32>(track / engrave::score::voices), static_cast<loia::i32>(track % engrave::score::voices)};
}

// The nearest element above this one that has an id.  The score itself is not one:
// it is the document, not the element's parent.
loia::Optional<ElementId> parent_of(const EngravingObject &object) {
    for (const EngravingObject *parent = object.ownership_parent(); parent; parent = parent->ownership_parent()) {
        if (parent->type() == engrave::score::ElementType::SCORE) return loia::nullopt;
        if (parent->eid().is_valid()) return from_engine(parent->eid());
    }
    return loia::nullopt;
}

// The ids of an element's link group, master first.  Empty when it has no links.
loia::Vec<ElementId> links_of(const EngravingObject &object, const MasterScore &master) {
    loia::Vec<ElementId> links;
    if (!object.has_links()) return links;
    loia::Vec<loia::Pair<int, ElementId>> ordered;
    for (const EngravingObject *member : object.link_list()) {
        if (!member || !member->eid().is_valid()) continue;
        ordered.emplace_back(score_index(master, member->score()), from_engine(member->eid()));
    }
    loia::sort(ordered.begin(), ordered.end());
    links.reserve(ordered.size());
    for (const auto &[index, id] : ordered) links.push_back(id);
    return links;
}

loia::Optional<LayoutBox> spanner_box_of(const Spanner &spanner, const Score &score) {
    engrave::score::page_idx_t target_page = engrave::base::nidx;
    engrave::score::RectF combined;
    auto merge_rect = [&](const engrave::score::System *system, const engrave::score::RectF &rect) {
        if (!system || !system->page() || rect.is_empty()) return;
        const engrave::score::page_idx_t page_idx = score.page_idx(system->page());
        if (page_idx == engrave::base::nidx) return;
        if (target_page == engrave::base::nidx) {
            target_page = page_idx;
            combined = rect;
        } else if (page_idx == target_page) {
            combined |= rect;
        }
    };
    if (spanner.is_slur_tie()) {
        for (const auto &seg : static_cast<const engrave::score::SlurTie &>(spanner).slur_segments()) {
            merge_rect(seg.system, seg.bbox().translated(seg.page_pos()));
        }
    } else if (spanner.is_s_line() || spanner.is_lyrics_line()) {
        const auto *line = static_cast<const engrave::score::SLine *>(&spanner);
        auto collect_line = [&](const auto &segments) {
            for (const auto &seg : segments) {
                merge_rect(seg.system, seg.bbox.translated(seg.page_pos(line)));
            }
        };
        switch (spanner.type()) {
            case engrave::score::ElementType::LYRICSLINE:
            case engrave::score::ElementType::PARTIAL_LYRICSLINE:
                collect_line(static_cast<const engrave::score::LyricsLine &>(spanner).lyrics_segments());
                break;
            case engrave::score::ElementType::TRILL:
                collect_line(static_cast<const engrave::score::Trill &>(spanner).trill_segments());
                break;
            case engrave::score::ElementType::VIBRATO:
                collect_line(static_cast<const engrave::score::Vibrato &>(spanner).vibrato_segments());
                break;
            case engrave::score::ElementType::GLISSANDO:
                collect_line(static_cast<const engrave::score::Glissando &>(spanner).glissando_segments());
                break;
            case engrave::score::ElementType::GUITAR_BEND:
                collect_line(static_cast<const engrave::score::GuitarBend &>(spanner).bend_segments());
                break;
            default:
                if (spanner.is_text_line_base()) {
                    collect_line(static_cast<const engrave::score::TextLineBase &>(spanner).text_line_segments());
                }
                break;
        }
    }
    if (target_page == engrave::base::nidx || combined.is_empty()) return loia::nullopt;
    return LayoutBox{static_cast<loia::i32>(target_page), combined.x(), combined.y(), combined.width(), combined.height()};
}

loia::Optional<LayoutBox> box_of(const EngravingItem &source, const Score &score) {
    const EngravingItem *copy = score.layout_copy(source);
    const EngravingItem &item = copy ? *copy : source;
    if (item.is_spanner()) {
        return spanner_box_of(static_cast<const Spanner &>(item), score);
    }
    const MeasureBase *base = item.find_measure_base();
    const Page *page = base ? base->page() : nullptr;
    if (!page) return loia::nullopt;
    const engrave::score::page_idx_t index = score.page_idx(page);
    if (index == engrave::base::nidx) return loia::nullopt;
    const engrave::score::RectF box = item.page_bounding_rect(engrave::score::LdAccess::MAYBE_NOTINITED);
    return LayoutBox{static_cast<loia::i32>(index), box.x(), box.y(), box.width(), box.height()};
}

loia::StrView staff_group(StaffGroup group) {
    switch (group) {
        case StaffGroup::STANDARD: return "pitched";
        case StaffGroup::PERCUSSION: return "percussion";
        case StaffGroup::TAB: return "tablature";
        case StaffGroup::JIANPU: return "jianpu";
    }
    return "unknown";
}

// A part's index in its score's part list, which is what StaffInfo::part means.
loia::i32 part_index(const Score &score, const Part *part) {
    const auto &parts = score.parts();
    const auto found = loia::find(parts.begin(), parts.end(), part);
    return found == parts.end() ? -1 : static_cast<loia::i32>(found - parts.begin());
}

void fill_parts(Outline &outline, const Score &score) {
    for (const Part *part : score.parts()) {
        PartInfo info;
        if (part->eid().is_valid()) info.id = from_engine(part->eid());
        info.name = plain_text(part->long_name());
        info.instrument_id = part->instrument_id();
        for (const Staff *staff : part->staves()) {
            StaffInfo row;
            if (staff->eid().is_valid()) row.id = from_engine(staff->eid());
            row.index = static_cast<loia::i32>(staff->idx());
            row.part = part_index(score, part);
            const StaffType *type = staff->staff_type(engrave::score::Fraction(0, 1));
            if (type) {
                row.group = staff_group(type->group());
                row.lines = type->lines();
                row.invisible = type->invisible();
            }
            info.staves.push_back(loia::move(row));
        }
        outline.parts.push_back(loia::move(info));
    }
}

void fill_measures(Outline &outline, const Score &score) {
    loia::i32 printed = 0;
    for (auto *measure : score.measures_view()) {
        MeasureInfo info;
        if (measure->eid().is_valid()) info.id = from_engine(measure->eid());
        info.index = static_cast<loia::i32>(outline.measures.size());
        info.tick = whole_notes(measure->tick().ticks());
        info.duration = whole_notes(measure->ticks().ticks());
        info.pickup = measure->exclude_from_numbering();
        info.printed_measure = info.pickup ? 0 : ++printed;
        outline.measures.push_back(loia::move(info));
    }
}

// The time signatures, key signatures and tempo markings of a score, in the order a
// score shows them: by tick, then staff, then type.
void fill_signatures(Outline &outline, const Score &score) {
    for (auto *measure : score.measures_view()) {
        for (auto *segment : measure->segments_view()) {
            if (segment->is_time_sig_type() || segment->is_key_sig_type()) {
                for (const EngravingItem *item : segment->elist()) {
                    if (!item || item->generated()) continue;
                    SignatureInfo info;
                    if (item->is_time_sig()) {
                        const auto *time = engrave::score::to_time_sig(item);
                        if (time->is_courtesy()) continue;
                        info.type = "TimeSig";
                        info.timesig = fraction_of(time->sig());
                    } else if (item->is_key_sig()) {
                        const auto *key = engrave::score::to_key_sig(item);
                        if (key->is_courtesy()) continue;
                        info.type = "KeySig";
                        info.key = static_cast<loia::i32>(key->concert_key());
                        info.written_key = static_cast<loia::i32>(key->key());
                    } else {
                        continue;
                    }
                    info.tick = whole_notes(item->tick().ticks());
                    info.staff = staff_and_voice(*item).first;
                    if (takes_id(*item) && item->eid().is_valid()) info.id = from_engine(item->eid());
                    outline.signatures.push_back(loia::move(info));
                }
            }
            for (const EngravingItem *item : segment->annotations()) {
                if (!item || item->generated() || !item->is_tempo_text()) continue;
                const auto *tempo = engrave::score::to_tempo_text(item);
                SignatureInfo info;
                info.type = "Tempo";
                info.tick = whole_notes(item->tick().ticks());
                info.bpm = loia::round(tempo->tempo().val * 60.0 * 1e4) / 1e4;
                info.text = tempo->readable_text();
                if (takes_id(*tempo) && tempo->eid().is_valid()) info.id = from_engine(tempo->eid());
                if (const auto dur = tempo->duration(); dur.is_valid() && dur.fraction().is_not_zero()) {
                    info.beat_unit = musical_time(dur.fraction());
                }
                outline.signatures.push_back(loia::move(info));
            }
        }
    }
    loia::sort(outline.signatures.begin(), outline.signatures.end(), [](const SignatureInfo &a, const SignatureInfo &b) noexcept {
        if (before(a.tick, b.tick)) return true;
        if (before(b.tick, a.tick)) return false;
        if (a.staff != b.staff) return a.staff < b.staff;
        return a.type < b.type;
    });
}

loia::Optional<loia::i32> current_pages(const Score &score, const DocumentState &document) {
    if (!document.has_current_layout(score)) return loia::nullopt;
    return static_cast<loia::i32>(score.npages());
}

void fill_excerpts(Outline &outline, const DocumentState &document) {
    for (const engrave::score::Excerpt *excerpt : document.master->excerpts()) {
        const Score *score = excerpt ? excerpt->excerpt_score() : nullptr;
        if (!score) continue;
        ExcerptInfo info;
        if (score->eid().is_valid()) info.id = from_engine(score->eid());
        info.name = plain_text(excerpt->name());
        info.pages = current_pages(*score, document);
        outline.excerpts.push_back(loia::move(info));
    }
}

// The measure window a query asks for, as a half-open index range.
struct MeasureWindow {
    loia::i32 first = 0;
    loia::i32 last = 0; // one past the last measure
    bool given = false;
};

Result<MeasureWindow> measure_window(const Query &request, const Score &score, const MasterScore &master) {
    const loia::usize count = score.nmeasures();
    const auto last_index = static_cast<loia::i64>(count);
    MeasureWindow window;
    if ((request.first_measure || request.measure_count) && (request.from_measure || request.to_measure)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a query names its measure window by index or by id, not both");
    }
    if (!request.first_measure && !request.measure_count && !request.from_measure && !request.to_measure) {
        return window; // the whole score
    }
    const auto index_of = [&](const ElementId &id, loia::StrView what) -> Result<loia::i32> {
        const Result<ConstResolved> found = resolve(master, id);
        if (!found) return loia::Unexpected(found.error());
        if (found->object->type() != engrave::score::ElementType::MEASURE) {
            return fail(ErrorCode::INVALID_ARGUMENT, loia::format("{} is not a measure", what));
        }
        const MeasureLookup index(score);
        const auto position = index.index_of(engrave::score::to_measure(found->object));
        if (position < 0) return fail(ErrorCode::INVALID_ARGUMENT, loia::format("{} is not a measure of the score", what));
        return position;
    };
    if (request.from_measure) {
        const Result<loia::i32> first = index_of(*request.from_measure, "from_measure");
        if (!first) return loia::Unexpected(first.error());
        window.first = *first;
    } else {
        window.first = request.first_measure.value_or(0);
    }
    loia::i64 last;
    if (request.to_measure) {
        const Result<loia::i32> end = index_of(*request.to_measure, "to_measure");
        if (!end) return loia::Unexpected(end.error());
        last = loia::i64{*end} + 1;
    } else if (request.measure_count) {
        last = loia::i64{window.first} + *request.measure_count;
    } else {
        last = last_index;
    }
    window.given = true;
    if (window.first < 0 || last < window.first || last > last_index || last > loia::max_value<loia::i32>()) {
        return loia::Unexpected(
            Error{.code = ErrorCode::INVALID_ARGUMENT,
                  .message = "the measure window extends outside the score",
                  .reason = Reason::INDEX_OUT_OF_RANGE,
                  .range = IndexRange{IndexRange::Kind::MEASURE,
                                      window.first < 0 || window.first >= last_index ?
                                          window.first :
                                          static_cast<loia::i32>(loia::min(last - 1, loia::i64{loia::max_value<loia::i32>()})),
                                      count}});
    }
    window.last = static_cast<loia::i32>(last);
    if (static_cast<loia::usize>(window.last - window.first) > max_query_measures) {
        return fail(ErrorCode::INVALID_ARGUMENT, loia::format("a measure window is at most {} measures wide", max_query_measures));
    }
    return window;
}

bool contains(const loia::Vec<loia::i32> &values, loia::i32 value) {
    return loia::find(values.begin(), values.end(), value) != values.end();
}

// The sort key of a result: score, measure, tick, staff, voice, type, id.  Every field
// is a value of the element itself, so the order survives paging and repeated calls.
struct Order {
    int score = 0;
    loia::i32 measure = -1;
    Fraction tick;
    loia::i32 staff = -1;
    loia::i32 voice = -1;
    loia::StrView type; // the engine's static type name
    ElementId id;

    friend bool operator<(const Order &a, const Order &b) noexcept {
        if (a.score != b.score) return a.score < b.score;
        if (a.measure != b.measure) return a.measure < b.measure;
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.staff != b.staff) return a.staff < b.staff;
        if (a.voice != b.voice) return a.voice < b.voice;
        if (a.type != b.type) return a.type < b.type;
        return a.id < b.id;
    }
};

} // namespace

Result<Outline> Document::outline(const ScoreSel &selection) const {
    DocAccess::impl(*this).engine->check_thread();
    const MasterScore &master = *DocAccess::impl(*this).master;
    const auto selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    const Score &score = **selected;

    Outline outline;
    // The engine's own metadata derivation (title recognition, the tempo and time
    // signature summary, the measure count), read directly rather than through the
    // full metadata JSON, which would also extract lyrics, parts and frame text.
    engrave::runtime::ScoreSummary summary = engrave::runtime::score_summary(score);
    outline.title = loia::move(summary.title);
    outline.subtitle = loia::move(summary.subtitle);
    outline.composer = loia::move(summary.composer);
    outline.poet = loia::move(summary.poet);
    outline.timesig = loia::move(summary.timesig);
    outline.mscore_version = loia::move(summary.mscore_version);
    outline.file_version = summary.file_version;
    outline.pages = current_pages(score, DocAccess::impl(*this));
    outline.measure_count = summary.measures;
    outline.key = summary.keysig;
    outline.duration = summary.duration;

    fill_parts(outline, score);
    fill_measures(outline, score);
    fill_signatures(outline, score);
    fill_excerpts(outline, DocAccess::impl(*this));
    return outline;
}

Result<loia::Vec<ElementId>> Document::measure_ids(const ScoreSel &selection) const {
    DocAccess::impl(*this).engine->check_thread();
    const MasterScore &master = *DocAccess::impl(*this).master;
    const auto selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    loia::Vec<ElementId> ids;
    for (auto *measure : (*selected)->measures_view()) ids.push_back(measure->eid().is_valid() ? from_engine(measure->eid()) : ElementId{});
    return ids;
}

static Result<QueryResult> read_query(DocumentRead document, const Query &request) {
    const MasterScore &master = document.master;
    const auto selected = select_score(master, request.score);
    if (!selected) return loia::Unexpected(selected.error());
    const Score &score = **selected;

    if (request.limit == 0) return fail(ErrorCode::INVALID_ARGUMENT, "a query limit is at least 1");
    if (request.limit > max_query_results) {
        return fail(ErrorCode::RESOURCE_LIMIT, loia::format("a query reports at most {} elements at a time", max_query_results));
    }
    for (const loia::String &type : request.types) {
        if (!api::has_type(type)) return fail(ErrorCode::INVALID_ARGUMENT, loia::format("no element type '{}'", type));
    }
    const Result<loia::Vec<Pid>> props = named_pids(request.props);
    if (!props) return loia::Unexpected(props.error());
    const auto nstaves = static_cast<loia::i32>(score.nstaves());
    for (const loia::i32 staff : request.staves) {
        if (staff < 0 || staff >= nstaves) {
            return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                          .message = "the staff is outside the score",
                                          .reason = Reason::INDEX_OUT_OF_RANGE,
                                          .field = loia::String("staff"),
                                          .range = IndexRange{IndexRange::Kind::STAFF, staff, score.nstaves()}});
        }
    }
    for (const loia::i32 voice : request.voices) {
        if (voice < 0 || voice >= static_cast<loia::i32>(engrave::score::voices)) {
            return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                          .message = "the voice is outside the score",
                                          .reason = Reason::INDEX_OUT_OF_RANGE,
                                          .field = loia::String("voice"),
                                          .range = IndexRange{IndexRange::Kind::VOICE, voice, engrave::score::voices}});
        }
    }
    if (request.from_offset || request.to_offset) {
        if (request.from_tick || request.to_tick)
            return fail(ErrorCode::INVALID_ARGUMENT, "measure offsets cannot be combined with absolute positions");
        for (auto bound : loia::Array{request.from_offset, request.to_offset})
            if (bound && (bound->num < 0 || bound->den <= 0))
                return fail(ErrorCode::INVALID_ARGUMENT, "offsets must be nonnegative fractions");
        if (request.from_offset && request.to_offset && before(*request.to_offset, *request.from_offset))
            return fail(ErrorCode::INVALID_ARGUMENT, "to_offset precedes from_offset");
    }
    if ((request.from_tick && request.from_tick->den <= 0) || (request.to_tick && request.to_tick->den <= 0)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a time range must have positive denominators");
    }
    if (request.from_tick && request.to_tick && before(*request.to_tick, *request.from_tick)) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a time range ends before it starts");
    }
    const Result<MeasureWindow> window = measure_window(request, score, master);
    if (!window) return loia::Unexpected(window.error());

    const int index = score_index(master, &score);
    const MeasureLookup measures(score);
    const ScoreSel selection = selection_of(score);
    // The properties of each type the query meets, so that a property an element does
    // not have is left out rather than read.
    loia::HashMap<loia::StrView, loia::Vec<Pid>> type_props;

    const auto matches = [&](const ConstLiveId &entry) -> loia::Optional<Where> {
        const EngravingObject &object = *entry.object;
        if (entry.placement.score != index) return loia::nullopt;
        const loia::StrView type = object.type_name();
        if (!request.types.empty() && loia::find(request.types.begin(), request.types.end(), type) == request.types.end())
            return loia::nullopt;
        const auto [staff, voice] = staff_and_voice(object);
        if (!request.staves.empty() && !contains(request.staves, staff)) return loia::nullopt;
        if (!request.voices.empty() && !contains(request.voices, voice)) return loia::nullopt;
        const Where where = where_of(object, measures);
        if (window->given && (where.measure_index < window->first || where.measure_index >= window->last)) return loia::nullopt;
        if (request.from_offset && (!where.offset || before(*where.offset, *request.from_offset))) return loia::nullopt;
        if (request.to_offset && (!where.offset || !before(*where.offset, *request.to_offset))) return loia::nullopt;
        if (request.from_tick && before(where.tick, *request.from_tick)) return loia::nullopt;
        if (request.to_tick && !before(where.tick, *request.to_tick)) return loia::nullopt;
        return where;
    };

    // Matches are ordered by cheap keys first; only the reported page is built in full
    // (parent, links, layout box and properties).
    struct Row {
        Order order;
        const EngravingObject *object;
        Where where;
    };

    loia::Vec<Row> rows;
    for (const ConstLiveId &entry : live_ids(master)) {
        auto matched = matches(entry);
        if (!matched) continue;
        const EngravingObject &object = *entry.object;
        const auto [staff, voice] = staff_and_voice(object);
        Order order{index, matched->measure_index, matched->tick, staff, voice, object.type_name(), entry.id};
        rows.push_back(Row{loia::move(order), &object, loia::move(*matched)});
    }

    if (rows.size() > max_query_results) {
        return fail(ErrorCode::RESOURCE_LIMIT,
                    loia::format("the query matches {} elements; one query reports at most {}", rows.size(), max_query_results));
    }
    if (request.cursor > rows.size()) {
        return fail(ErrorCode::INVALID_ARGUMENT,
                    loia::format("the cursor {} is past the {} element(s) the query matches", request.cursor, rows.size()));
    }
    loia::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) noexcept { return a.order < b.order; });

    QueryResult result;
    result.total = rows.size();
    const loia::usize end = loia::min(rows.size(), request.cursor + request.limit);
    if (request.layout_boxes) {
        if (auto laid_out = document.ensure_layout(score); !laid_out) return loia::Unexpected(laid_out.error());
    }
    result.elements.reserve(end - request.cursor);
    for (loia::usize i = request.cursor; i < end; ++i) {
        Row &row = rows[i];
        const EngravingObject &object = *row.object;
        const loia::StrView type = object.type_name();

        ElementInfo info;
        info.id = row.order.id;
        info.type = loia::String(type);
        info.score = selection;
        info.measure = loia::move(row.where.measure);
        info.measure_index = row.where.measure_index;
        info.printed_measure =
            row.where.measure_index >= 0 ? measures.printed_numbers[static_cast<loia::usize>(row.where.measure_index)] : -1;
        info.staff = row.order.staff;
        info.voice = row.order.voice;
        info.tick = row.where.tick;
        info.offset = row.where.offset;
        info.duration = row.where.duration;
        info.parent = parent_of(object);
        info.links = links_of(object, master);
        if (object.is_engraving_item()) {
            const auto &item = static_cast<const EngravingItem &>(object);
            info.visible = item.visible();
            if (request.layout_boxes) info.box = box_of(item, score);
        }
        if (!props->empty()) {
            auto &known = type_props[type];
            if (known.empty()) known = api::pids_of(type);
            for (const Pid pid : *props) {
                if (has_property(known, pid)) info.props.push_back(read_property(object, pid));
            }
        }
        result.elements.push_back(loia::move(info));
    }
    if (end < rows.size()) result.next_cursor = end;
    return result;
}

static Result<loia::Vec<PropertyRead>> read_get(DocumentRead document, const Ref &target, const loia::Vec<loia::String> &props) {
    const MasterScore &master = document.master;
    if (const auto *authored = loia::get_if<AuthoredTargetRef>(&target)) {
        return api::read_authored_target(master, *authored, props);
    }
    if (const auto *address = loia::get_if<Address>(&target)) {
        if (const auto *spanner_seg = loia::get_if<SpannerSegmentAddress>(address)) {
            const auto spanner = resolve(master, spanner_seg->spanner);
            if (!spanner) return loia::Unexpected(spanner.error());
            if (!spanner->object->is_spanner()) return fail(ErrorCode::INVALID_ARGUMENT, "a spanner segment address names a spanner");
            if (auto laid_out = document.ensure_layout(*spanner->object->score()); !laid_out) return loia::Unexpected(laid_out.error());
            const Result<ResolvedSpannerSegment> resolved = resolve_spanner_segment(master, *spanner_seg);
            if (!resolved) return loia::Unexpected(resolved.error());
            const loia::StrView type_name = engrave::score::TConv::to_xml(resolved->segment_type);
            const loia::Vec<Pid> known = spanner_segment_pids(resolved->segment_type);
            Result<loia::Vec<Pid>> named = props.empty() ? Result<loia::Vec<Pid>>(known) : named_pids(props);
            if (!named) return loia::Unexpected(named.error());
            for (loia::usize i = 0; i < named->size(); ++i) {
                if (!has_property(known, (*named)[i]))
                    return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                                  .message = loia::format("a {} has no property '{}'", type_name, props[i]),
                                                  .reason = Reason::PROPERTY_NOT_ON_TYPE});
            }
            loia::Vec<PropertyRead> reads;
            reads.reserve(named->size());
            for (const Pid pid : *named) {
                reads.push_back(read_spanner_segment_property(*resolved->spanner, resolved->index, resolved->segment_type, pid));
            }
            return reads;
        }
    }
    const auto read_target = [&]() -> Result<ConstResolved> {
        return loia::visit(
            [&](const auto &value) -> Result<ConstResolved> {
                using T = loia::decay_t<decltype(value)>;
                if constexpr (loia::SameAs<T, OpRef>) {
                    return fail(ErrorCode::INVALID_ARGUMENT, "a batch reference can only be used within its edit");
                } else {
                    if constexpr (loia::SameAs<T, Address>) {
                        const Result<void> prepared = loia::visit(
                            [&](const auto &address) -> Result<void> {
                                using A = loia::decay_t<decltype(address)>;
                                if constexpr (loia::SameAs<A, PageAddress> || loia::SameAs<A, SystemAddress>) {
                                    const auto selected = select_score(master, address.score);
                                    if (!selected) return fail(ErrorCode::STALE_HANDLE, selected.error().message);
                                    return document.ensure_layout(**selected);
                                }
                                return {};
                            },
                            value);
                        if (!prepared) return loia::Unexpected(prepared.error());
                    }
                    if constexpr (loia::SameAs<T, ElementId> || loia::SameAs<T, Address>) {
                        return resolve(master, value);
                    } else if constexpr (loia::SameAs<T, ElementAt> || loia::SameAs<T, PartIndex> || loia::SameAs<T, MeasureIndex> ||
                                         loia::SameAs<T, StaffIndex>) {
                        api::TargetContext context(master);
                        auto prepared = context.property_target(target);
                        if (!prepared) return loia::Unexpected(prepared.error());
                        auto found = context.const_object(*prepared);
                        if (!found) return loia::Unexpected(found.error());
                        return ConstResolved{*found};
                    } else {
                        return fail(ErrorCode::INVALID_ARGUMENT, "relative positions are only available in edit batches");
                    }
                }
            },
            target);
    };
    Result<ConstResolved> resolved = read_target();
    if (!resolved) return loia::Unexpected(resolved.error());
    const loia::Vec<Pid> known = api::pids_of(resolved->object->type_name());
    Result<loia::Vec<Pid>> named = props.empty() ? Result<loia::Vec<Pid>>(known) : named_pids(props);
    if (!named) return loia::Unexpected(named.error());
    for (loia::usize i = 0; i < named->size(); ++i) {
        if (!has_property(known, (*named)[i]))
            return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                          .message = loia::format("a {} has no property '{}'", resolved->object->type_name(), props[i]),
                                          .reason = Reason::PROPERTY_NOT_ON_TYPE});
    }
    loia::Vec<PropertyRead> reads;
    reads.reserve(named->size());
    for (const Pid pid : *named) reads.push_back(read_property(*resolved->object, pid));
    return reads;
}

Result<QueryResult> Document::query(const Query &request) const { return read_query(DocumentRead{DocAccess::impl(*this)}, request); }

Result<QueryResult> Document::query(const Query &request) { return read_query(DocumentRead{DocAccess::impl(*this)}, request); }

Result<loia::Vec<PropertyRead>> Document::get(const Ref &target, const loia::Vec<loia::String> &props) const {
    return read_get(DocumentRead{DocAccess::impl(*this)}, target, props);
}

Result<loia::Vec<PropertyRead>> Document::get(const Ref &target, const loia::Vec<loia::String> &props) {
    return read_get(DocumentRead{DocAccess::impl(*this)}, target, props);
}

Result<loia::Vec<StyleRead>> Document::styles(const ScoreSel &selection, const loia::Vec<loia::String> &names) const {
    DocAccess::impl(*this).engine->check_thread();
    const MasterScore &master = *DocAccess::impl(*this).master;
    const auto selected = select_score(master, selection);
    if (!selected) return loia::Unexpected(selected.error());
    const Score &score = **selected;
    const auto &style = score.style();
    using engrave::score::StyleDef;
    auto read_one = [&](const StyleDef::StyleValue &sv) -> StyleRead {
        const auto actual = style.style_v(sv.sid);
        const auto actual_val = api::to_value(sv.value_type(), actual);
        const auto def_val = api::to_value(sv.value_type(), sv.default_value);
        return StyleRead{.name = loia::String(sv.xml_name), .value = actual_val, .is_default = actual_val == def_val};
    };
    loia::Vec<StyleRead> out;
    if (names.empty()) {
        for (const auto &sv : StyleDef::style_values) {
            auto row = read_one(sv);
            if (!row.is_default) out.push_back(loia::move(row));
        }
        return out;
    }
    out.reserve(names.size());
    for (const auto &name : names) {
        const StyleDef::StyleValue *found = nullptr;
        for (const auto &sv : StyleDef::style_values) {
            if (sv.xml_name == name.view()) {
                found = &sv;
                break;
            }
        }
        if (!found) return fail(ErrorCode::NOT_FOUND, loia::format("no style '{}'", name));
        out.push_back(read_one(*found));
    }
    return out;
}

} // namespace engrave
