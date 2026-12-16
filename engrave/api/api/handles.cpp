module engrave.api.internal;

import loia;
import engrave.score.dom;
import engrave.score.editing;

namespace engrave {
namespace {

using engrave::score::ElementType;
using engrave::score::EngravingItem;
using engrave::score::EngravingObject;
using engrave::score::MasterScore;
using engrave::score::Measure;
using engrave::score::Page;
using engrave::score::Part;
using engrave::score::Score;
using engrave::score::Segment;
using engrave::score::SegmentType;
using engrave::score::Spanner;
using engrave::score::Staff;
using engrave::score::System;

// No position: an object that is not in a measure at a track.
constexpr int no_position = -1;

loia::Optional<Fraction> address_tick(const engrave::score::Fraction &value) {
    const loia::i64 num = value.numerator64();
    const loia::i64 den = value.denominator64();
    const auto low = loia::min_value<int>();
    const auto high = loia::max_value<int>();
    if (den <= 0) return loia::nullopt;
    if (num >= low && num <= high && den <= high) return Fraction{num, den};

    // Preserve existing representations when they fit; otherwise reduce the
    // exact terms so an equivalent representable address can still be returned.
    const auto bits = static_cast<loia::u64>(num);
    const auto magnitude = num < 0 ? loia::u64{0} - bits : bits;
    const auto divisor = loia::gcd(magnitude, static_cast<loia::u64>(den));
    const auto reduced_num = magnitude / divisor;
    const auto reduced_den = static_cast<loia::u64>(den) / divisor;
    const auto max_magnitude = static_cast<loia::u64>(high) + (num < 0 ? 1u : 0u);
    if (reduced_num > max_magnitude || reduced_den > static_cast<loia::u64>(high)) return loia::nullopt;
    const auto signed_num = static_cast<loia::i64>(reduced_num);
    return Fraction{num < 0 ? -signed_num : signed_num, static_cast<loia::i64>(reduced_den)};
}

using engrave::score::MeasureBase;

template <typename Function>
void visit_measure_base(auto *mb, const Function &visit) {
    // scanElements skips what is on a hidden staff and never hands out a chord
    // itself (only its notes, stem and the rest), so a measure's own lists and
    // segments are walked as well, and a chord is reached through its parts.
    const auto visit_item = [&visit](auto *item) {
        visit(item);
        if (item->is_note() && engrave::score::source_object(*item)) {
            const auto &note = *engrave::score::to_note(item);
            visit(note.tie_for());
            if (auto *tie = note.tie_back(); tie && tie->is_partial_tie() && !tie->start_element()) visit(tie);
            for (auto *spanner : note.spanner_for())
                if (spanner->anchor() == Spanner::Anchor::NOTE) visit(spanner);
        }
        auto *parent = item->parent();
        if (parent && parent->is_chord_rest()) visit(parent);
        // A beam is referred to by the chords it joins, not held by a measure.
        if (item->is_chord_rest()) visit(engrave::score::to_chord_rest(item)->authored_beam());
    };
    constexpr bool const_walk = loia::is_const_v<loia::remove_pointer_t<decltype(mb)>>;
    const auto visit_tree = [&visit_item](auto *item) {
        visit_item(item);
        item->scan_elements([&visit_item, item](const EngravingItem *scanned) {
            if constexpr (const_walk) {
                visit_item(scanned);
            } else {
                if (EngravingItem *mut = item->score() ? item->score()->resolve(engrave::score::ItemId{scanned->dom_id()}) : nullptr)
                    visit_item(mut);
            }
        });
    };
    visit(mb);
    if (!mb->is_measure()) {
        visit_tree(mb);
        return;
    }
    auto *measure = engrave::score::to_measure(mb);

    for (auto *item : measure->el()) visit_tree(item);
    for (const auto &staff : measure->mstaves()) {
        visit(staff.measure_number());
        visit(staff.mm_range_text());
        for (const auto &record : staff.decorations)
            for (auto id : record.children) visit_tree(measure->score()->resolve(id));
        if (auto *spacer = staff.vspacer_up()) visit_tree(spacer);
        if (auto *spacer = staff.vspacer_down()) visit_tree(spacer);
    }
    for (auto *segment : measure->segments_view()) {
        for (auto *item : segment->elist()) {
            if (item) visit_tree(item);
        }
        for (auto *item : segment->annotations()) visit_tree(item);
    }
}

template <typename Function>
void for_each_object(auto &master, const Function &func) {
    loia::HashSet<const EngravingObject *> seen;
    const auto visit = [&func, &seen](auto *object) {
        if (object && engrave::score::source_object(*object) && seen.insert(object).second) func(*object);
    };
    for (auto *score : master.score_list()) {
        visit(score);
        for (auto *part : score->parts()) visit(part);
        for (auto *staff : score->staves()) {
            visit(staff);
            for (auto *bracket : score->brackets(staff->idx())) visit(bracket);
        }
        for (auto entry : score->spanner()) visit(entry.second);
        for (auto *mb : score->measures()->items()) visit_measure_base(mb, visit);
    }
}

} // namespace

bool in_score(MasterScore &master, const EngravingObject *object) {
    const EngravingObject *top = object;
    while (const EngravingObject *parent = top->ownership_parent()) top = parent;
    if (top == &master) return true;
    if (top->is_score()) {
        for (const auto *excerpt : master.excerpts())
            if (excerpt->excerpt_score() == top) return true;
        return false;
    }
    // Unplaced spanner segments and their children belong to the registered
    // source spanner even before a system exposes them through scan_elements.
    if (!top->is_spanner() || !top->score()) return false;
    return top->score()->spanner_map().contains(engrave::score::SpannerId{top->dom_id()});
}

namespace {

// The single-bit segment types an Address can name, with the token that names each.
struct SegmentKind {
    SegmentType type;
    loia::StrView token;
};

constexpr SegmentKind segment_kinds[] = {
    {SegmentType::BEGIN_BAR_LINE, "BeginBarLine"},
    {SegmentType::HEADER_CLEF, "HeaderClef"},
    {SegmentType::KEY_SIG, "KeySig"},
    {SegmentType::AMBITUS, "Ambitus"},
    {SegmentType::BREATH, "Breath"},
    {SegmentType::TIME_SIG, "TimeSig"},
    {SegmentType::START_REPEAT_BAR_LINE, "StartRepeatBarLine"},
    {SegmentType::CLEF_START_REPEAT_ANNOUNCE, "ClefStartRepeatAnnounce"},
    {SegmentType::KEY_SIG_START_REPEAT_ANNOUNCE, "KeySigStartRepeatAnnounce"},
    {SegmentType::TIME_SIG_START_REPEAT_ANNOUNCE, "TimeSigStartRepeatAnnounce"},
    {SegmentType::CLEF, "Clef"},
    {SegmentType::BAR_LINE, "BarLine"},
    {SegmentType::TIME_TICK, "TimeTick"},
    {SegmentType::CHORD_REST, "ChordRest"},
    {SegmentType::CLEF_REPEAT_ANNOUNCE, "ClefRepeatAnnounce"},
    {SegmentType::KEY_SIG_REPEAT_ANNOUNCE, "KeySigRepeatAnnounce"},
    {SegmentType::TIME_SIG_REPEAT_ANNOUNCE, "TimeSigRepeatAnnounce"},
    {SegmentType::END_BAR_LINE, "EndBarLine"},
    {SegmentType::KEY_SIG_ANNOUNCE, "KeySigAnnounce"},
    {SegmentType::TIME_SIG_ANNOUNCE, "TimeSigAnnounce"},
};

SegmentType segment_type_of(loia::StrView token) {
    for (const SegmentKind &kind : segment_kinds) {
        if (kind.token == token) return kind.type;
    }
    return SegmentType::INVALID;
}

loia::StrView segment_token(SegmentType type) {
    for (const SegmentKind &kind : segment_kinds) {
        if (kind.type == type) return kind.token;
    }
    return "Invalid";
}

template <typename ResultType, typename Items>
Result<ResultType> resolve_at(const Items &items, loia::i32 index, loia::StrView what) {
    if (index < 0 || static_cast<loia::usize>(index) >= items.size()) {
        return loia::Unexpected(
            Error{.code = ErrorCode::STALE_HANDLE,
                  .message = loia::format("the requested {} is outside the layout", what),
                  .reason = Reason::INDEX_OUT_OF_RANGE,
                  .range = IndexRange{what == "page" ? IndexRange::Kind::PAGE : IndexRange::Kind::ELEMENT, index, items.size()}});
    }
    return ResultType{items[static_cast<loia::usize>(index)], false};
}

} // namespace

IdClass id_class(const EngravingObject &object) {
    if (object.is_engraving_item() && static_cast<const EngravingItem &>(object).is_layout_copy()) return IdClass::LAYOUT;
    switch (object.type()) {
        case ElementType::BRACKET_ITEM: return IdClass::PERSISTED;
        case ElementType::MMREST_RANGE:
        case ElementType::MEASURE_NUMBER:
            return static_cast<const EngravingItem &>(object).generated() ? IdClass::LAYOUT : IdClass::PERSISTED;
        case ElementType::SEGMENT: {
            const auto &segment = static_cast<const Segment &>(object);
            const auto *parent = segment.ownership_parent();
            if (parent && parent->is_measure()) {
                const auto *measure = engrave::score::to_measure(parent);
                if (measure->is_mm_rest() || segment.is_layout_owned()) return IdClass::LAYOUT;
            }
            return IdClass::ADDRESS;
        }
        // Layout builds these from what is written (a chord builds its stem, a system its
        // brackets), so an id on one is not in the file and does not survive the next layout
        // pass.  RootItem and DummyParent belong to the score itself.
        case ElementType::SYSTEM:
        case ElementType::PAGE:
        case ElementType::INSTRUMENT_NAME:
        case ElementType::FIGURED_BASS_ITEM:
        case ElementType::PARENTHESIS:
        case ElementType::ROOT_ITEM:
        case ElementType::DUMMY: return IdClass::LAYOUT;
        default: break;
    }
    // A multi-measure rest is layout's: it replaces a range of measures, and so is
    // everything it holds.
    if (object.is_measure() && engrave::score::to_measure(&object)->is_mm_rest()) return IdClass::LAYOUT;
    if (object.is_engraving_item()) {
        const Measure *measure = static_cast<const EngravingItem &>(object).find_measure();
        if (measure && measure->is_mm_rest()) return IdClass::LAYOUT;
    }
    if (object.is_spanner()) {
        const Score *score = object.score();
        if (!score) return IdClass::SESSION;
        if (engrave::score::to_spanner(&object)->anchor() == Spanner::Anchor::NOTE) return IdClass::PERSISTED;
        return score->spanner_map().contains(engrave::score::SpannerId{object.dom_id()}) ? IdClass::PERSISTED : IdClass::SESSION;
    }
    // Whatever layout hangs off a layout object (the text of a tuplet, a notehead of a
    // grace group) is rebuilt with it.
    const EngravingObject *parent = object.ownership_parent();
    if (parent && id_class(*parent) == IdClass::LAYOUT) return IdClass::LAYOUT;
    return IdClass::PERSISTED;
}

bool takes_id(const EngravingObject &object) {
    if (id_class(object) != IdClass::PERSISTED) return false;
    if (!object.is_engraving_item()) return true;
    const auto &item = static_cast<const EngravingItem &>(object);
    // Measure rewrites generate ties that the native writer persists.
    if (item.generated() && !item.is_tie() && !item.is_partial_tie() && !item.is_laissez_vib()) return false;
    // The writer stores no id for an empty text (a template's empty title, subtitle or
    // poet placeholder), so one of those has none until it has text.
    return !item.is_text() || !static_cast<const engrave::score::TextBase &>(item).empty();
}

engrave::score::EID to_engine(const ElementId &id) { return engrave::score::EID::from_parts(id.hi, id.lo); }

ElementId from_engine(const engrave::score::EID &id) { return {id.first(), id.second()}; }

// One explicit load/create/restore bootstrap. Subsequent edits maintain this graph
// through collection hooks; this walk is never a resolution fallback.
static void initialize_membership(MasterScore &master) {
    auto &registry = *master.eid_register();
    registry.begin_membership();
    registry.set_live(master, true);
    for (Score *score : master.score_list()) {
        if (score != &master) engrave::score::source_child_added(master, score);
        for (Part *part : score->parts()) engrave::score::source_child_added(*score, part);
        for (Staff *staff : score->staves())
            if (staff->part()) engrave::score::source_child_added(*staff->part(), staff);
        for (loia::usize i = 0; i < score->nstaves(); ++i)
            for (auto *bracket : score->brackets(i)) engrave::score::source_child_added(*score, bracket);
        for (auto entry : score->spanner()) engrave::score::source_child_added(*score, entry.second);
        for (auto *base : score->measure_bases_view()) engrave::score::source_child_added(*score, base);
    }
}

// A trill owns a serialized ornament even when its layout parent is still
// the dummy chord. Like authored measure labels it needs a native ID, but is
// not a standalone child of the anchor chord in the public source registry.
static void identify_trill_ornament(EngravingObject &object) {
    if (!object.is_trill()) return;
    auto *ornament = engrave::score::to_trill(&object)->ornament();
    if (ornament && !ornament->eid().is_valid()) ornament->assign_new_eid();
}

// Use the same source order as the bootstrap walk. Pool slot order differs from
// score order, which is observable when IDs are sequential.
static void assign_touched_ids(MasterScore &master) {
    struct Pending {
        bool score_roots = false;
        // A singleton can be published directly. For ties, consume that tick's
        // map range to retain the ordering of simultaneous spanners.
        loia::BTreeMap<int, EngravingObject *> spanners;
        loia::BTreeMap<loia::u32, MeasureBase *> bases;

        void include_base(EngravingObject *object) {
            for (auto *parent = object; parent; parent = parent->ownership_parent()) {
                if (!parent->is_measure_base()) continue;
                auto *base = engrave::score::to_measure_base(parent)->top();
                if (base->list_index() != MeasureBase::invalid_list_index) bases.emplace(base->list_index(), base);
                return;
            }
        }
    };

    loia::HashMap<Score *, Pending> pending;
    loia::Vec<EngravingObject *> trills;
    auto &registry = *master.eid_register();
    for (const auto &slot : registry.touched_slots()) {
        const engrave::score::SourceHandle handle{registry.document_id(), slot.id};
        auto *object = registry.live_item(handle);
        if (!object) continue;
        if (object->is_trill()) trills.push_back(object);
        if (!object->is_measure() && (registry.published(handle) || !takes_id(*object))) continue;
        auto &work = pending[object->score()];
        if (!object->is_engraving_item() || object->is_staff() || object->is_bracket_item()) {
            work.score_roots = true;
            continue;
        }
        if (object->is_spanner()) {
            if (const auto tick = object->score()->spanner_map().registered_tick(engrave::score::SpannerId{object->dom_id()})) {
                auto [it, inserted] = work.spanners.emplace(*tick, object);
                if (!inserted) it->second = nullptr;
                continue;
            }
        }
        if (object->is_beam()) {
            for (auto *anchor : engrave::score::to_beam(object)->elements()) work.include_base(anchor);
        } else if (object->is_spanner()) {
            const auto *spanner = engrave::score::to_spanner(object);
            work.include_base(spanner->start_element() ? spanner->start_element() : spanner->end_element());
        } else {
            work.include_base(object);
        }
    }
    // Assigning an ID can enroll another slot and invalidate touched_slots().
    for (auto *trill : trills) identify_trill_ornament(*trill);
    if (pending.empty()) return;
    const auto identify = [&](EngravingObject *object) {
        if (!object || registry.published(registry.handle_of(object)) || !engrave::score::source_object(*object) || !takes_id(*object))
            return;
        if (!object->eid().is_valid()) object->assign_new_eid();
        registry.publish(*object);
    };
    const auto scores = master.score_list();
    for (Score *score : scores) {
        const auto found = pending.find(score);
        if (found == pending.end()) continue;
        auto &work = found->second;
        if (work.score_roots) {
            identify(score);
            for (auto *part : score->parts()) identify(part);
            for (auto *staff : score->staves()) {
                identify(staff);
                for (auto *bracket : score->brackets(staff->idx())) identify(bracket);
            }
        }
        const auto spanners = score->spanner();
        for (const auto &[tick, single] : work.spanners) {
            if (single) {
                identify(single);
            } else {
                const auto end = spanners.upper_bound(tick);
                for (auto it = spanners.lower_bound(tick); it != end; ++it) identify(it->second);
            }
        }
        for (auto entry : work.bases) visit_measure_base(entry.second, identify);
    }
}

void assign_missing_ids(MasterScore &master) {
    if (master.eid_register()->tracking_ids() && master.eid_register()->membership_ready()) {
        assign_touched_ids(master);
        return;
    }
    loia::HashSet<const EngravingObject *> document;
    const bool initial = !master.eid_register()->membership_ready();
    for_each_object(master, [&document, &master](EngravingObject &object) {
        document.insert(&object);
        identify_trill_ornament(object);
        if (takes_id(object)) {
            if (!object.eid().is_valid()) object.assign_new_eid();
            master.eid_register()->publish(object);
        }
    });
    // An id whose element is no longer part of the document must go as well: a read can
    // replace what it built (an excerpt score's first pass, a tie whose other end is
    // missing), and such an entry would answer for an element no caller can address.
    // An element the walk does not hand out but that is still in a score (a guitar bend
    // on its note) keeps the id the file gave it, so that a save writes the same id again.
    // Detached roots retain their EIDs until reinsertion or batch cleanup.
    if (!master.mutation_session()->is_active()) {
        for (const auto &[eid, object] : master.eid_register()->entries()) {
            if (!document.contains(object) && !in_score(master, object)) master.eid_register()->remove_item(object);
        }
    }
    if (initial) initialize_membership(master);
}

loia::Vec<EngravingObject *> document_objects(MasterScore &master) {
    loia::Vec<EngravingObject *> objects;
    for_each_object(master, [&objects](EngravingObject &object) { objects.push_back(&object); });
    return objects;
}

template <typename Entry>
static loia::Vec<Entry> collect_live_ids(auto &master) {
    loia::Vec<Entry> ids;
    for_each_object(master, [&master, &ids](auto &object) {
        if (!takes_id(object)) return;
        const engrave::score::EID eid = object.eid();
        if (eid.is_valid())
            ids.push_back(
                {from_engine(eid), &object, master.eid_register()->id_state(master.eid_register()->handle_of(&object).id).placement});
    });
    loia::sort(ids.begin(), ids.end(), [](const Entry &a, const Entry &b) noexcept { return a.id < b.id; });
    return ids;
}

loia::Vec<LiveId> live_ids(MasterScore &master) { return collect_live_ids<LiveId>(master); }

loia::Vec<ConstLiveId> live_ids(const MasterScore &master) { return collect_live_ids<ConstLiveId>(master); }

IdDiff diff_ids(loia::Span<const LiveId> before, loia::Span<const LiveId> after) {
    const auto contains = [](loia::Span<const LiveId> ids, ElementId id) {
        const auto it = loia::lower_bound(ids.begin(), ids.end(), id,
                                          [](const LiveId &entry, const ElementId &target) noexcept { return entry.id < target; });
        return it != ids.end() && it->id == id;
    };
    loia::Vec<loia::Pair<Placement, loia::usize>> appeared;
    for (const auto &entry : after)
        if (!contains(before, entry.id)) appeared.emplace_back(entry.placement, 0);
    loia::sort(appeared.begin(), appeared.end());
    for (auto it = appeared.begin(); it != appeared.end();) {
        const auto end = loia::upper_bound(it, appeared.end(), it->first,
                                           [](const auto &placement, const auto &entry) noexcept { return placement < entry.first; });
        it->second = static_cast<loia::usize>(end - it);
        it = end;
    }

    IdDiff diff;
    for (const LiveId &entry : after) {
        if (!contains(before, entry.id)) diff.created.push_back(entry.id);
    }
    for (const LiveId &entry : before) {
        if (contains(after, entry.id)) continue;
        auto count = loia::lower_bound(appeared.begin(), appeared.end(), entry.placement,
                                       [](const auto &item, const auto &placement) noexcept { return item.first < placement; });
        if (entry.placement.track == no_position || count == appeared.end() || count->first != entry.placement || count->second == 0) {
            diff.removed.push_back(entry.id);
        } else {
            --count->second;
            diff.replaced.push_back(entry.id);
        }
    }
    loia::sort(diff.created.begin(), diff.created.end());
    loia::sort(diff.removed.begin(), diff.removed.end());
    loia::sort(diff.replaced.begin(), diff.replaced.end());
    return diff;
}

IdDiff batch_id_diff(MasterScore &master) {
    auto &registry = *master.eid_register();
    loia::Vec<LiveId> before, after;
    for (const auto &initial : registry.touched_slots()) {
        if (initial.published && initial.eid.is_valid()) before.push_back({from_engine(initial.eid), nullptr, initial.placement});
        const auto current = registry.id_state(initial.id);
        if (current.published && current.eid.is_valid()) after.push_back({from_engine(current.eid), nullptr, current.placement});
    }
    loia::sort(before.begin(), before.end(), [](const LiveId &a, const LiveId &b) noexcept { return a.id < b.id; });
    loia::sort(after.begin(), after.end(), [](const LiveId &a, const LiveId &b) noexcept { return a.id < b.id; });
    return diff_ids(before.as_span(), after.as_span());
}

template <typename ResultType>
static Result<ResultType> resolve_id(auto &registry, const ElementId &id) {
    const engrave::score::EID eid = to_engine(id);
    const auto handle = registry.handle_from_eid(eid);
    if (!handle.is_valid()) return fail(ErrorCode::NOT_FOUND, loia::format("no element has id {}", to_string(id)));
    auto *object = registry.live_item(handle);
    if (!object || !registry.published(handle)) {
        return fail(ErrorCode::STALE_HANDLE, loia::format("the element with id {} is not part of the score", to_string(id)));
    }
    return ResultType{object, true};
}

const EngravingObject *find_published_item(const MasterScore &master, const ElementId &id) {
    const auto item = resolve_id<ConstResolved>(*master.eid_register(), id);
    return item ? item->object : nullptr;
}

Result<Resolved> resolve(MasterScore &master, const ElementId &id) { return resolve_id<Resolved>(*master.eid_register(), id); }

Result<ConstResolved> resolve(const MasterScore &master, const ElementId &id) {
    return resolve_id<ConstResolved>(*master.eid_register(), id);
}

ScoreSel selection_of(const Score &score) {
    ScoreSel selection;
    if (!score.is_master()) selection.excerpt = from_engine(score.eid());
    return selection;
}

// The score a selection names.
template <typename ScoreType>
static Result<ScoreType *> select_score_impl(auto &master, const ScoreSel &selection) {
    if (!selection.excerpt) return &master;
    using ResolvedType = loia::conditional_t<loia::is_const_v<ScoreType>, ConstResolved, Resolved>;
    const Result<ResolvedType> found = resolve_id<ResolvedType>(*master.eid_register(), *selection.excerpt);
    if (!found) return loia::Unexpected(found.error());
    if (found->object->type() != ElementType::SCORE) {
        return loia::Unexpected(
            Error{ErrorCode::INVALID_ARGUMENT, loia::format("the selection names a {}, not a score", found->object->type_name())});
    }
    return engrave::score::to_score(found->object);
}

Result<Score *> select_score(MasterScore &master, const ScoreSel &selection) { return select_score_impl<Score>(master, selection); }

Result<const Score *> select_score(const MasterScore &master, const ScoreSel &selection) {
    return select_score_impl<const Score>(master, selection);
}

loia::Optional<engrave::score::Fraction> to_reduced_engine_fraction(Fraction value) {
    if (value.den <= 0) return loia::nullopt;
    // Taking the remainder first keeps INT64_MIN out of loia::gcd.
    const auto divisor = loia::gcd(value.num % value.den, value.den);
    value.num /= divisor;
    value.den /= divisor;
    if (value.num < loia::min_value<int>() || value.num > loia::max_value<int>() || value.den > loia::max_value<int>())
        return loia::nullopt;
    return engrave::score::Fraction(static_cast<int>(value.num), static_cast<int>(value.den));
}

Result<void> validate_segment_address(const SegmentAddress &address) {
    if (segment_type_of(address.kind) == SegmentType::INVALID)
        return fail(ErrorCode::INVALID_ARGUMENT, loia::format("'{}' is not a segment type", address.kind));
    const Fraction &tick = address.tick;
    if (tick.num < loia::min_value<int>() || tick.num > loia::max_value<int>() || tick.den <= 0 || tick.den > loia::max_value<int>()) {
        return loia::Unexpected(Error{.code = ErrorCode::INVALID_ARGUMENT,
                                      .message = "a segment position must fit the engine's fraction with a positive denominator",
                                      .reason = Reason::UNREPRESENTABLE_TIME});
    }
    return {};
}

template <typename MeasureType>
static Result<MeasureType *> segment_measure_impl(auto &master, const SegmentAddress &address) {
    const auto measure = resolve(master, address.measure);
    if (!measure) return loia::Unexpected(measure.error());
    if (!measure->object->is_measure()) return fail(ErrorCode::INVALID_ARGUMENT, "a segment address names a measure");
    return engrave::score::to_measure(measure->object);
}

Result<Measure *> segment_measure(MasterScore &master, const SegmentAddress &address) {
    return segment_measure_impl<Measure>(master, address);
}

Result<const Measure *> segment_measure(const MasterScore &master, const SegmentAddress &address) {
    return segment_measure_impl<const Measure>(master, address);
}

template <typename SegmentTypePtr>
static SegmentTypePtr find_segment_impl(auto &measure, const SegmentAddress &address, bool *ambiguous) {
    SegmentTypePtr found = nullptr;
    const SegmentType kind = segment_type_of(address.kind);
    // Compare absolute positions to avoid overflow in the subtraction from the bar's start.
    for (auto *candidate : measure.segments_view()) {
        if (!candidate->is_type(kind)) continue;
        const auto position = candidate->tick();
        if (position.denominator64() > 0 &&
            detail::compare_fraction(position.numerator64(), position.denominator64(), address.tick.num, address.tick.den) == 0) {
            if (!ambiguous) return candidate;
            if (found) {
                *ambiguous = true;
                return nullptr;
            }
            found = candidate;
        }
    }
    return found;
}

Segment *find_segment(Measure &measure, const SegmentAddress &address, bool *ambiguous) {
    return find_segment_impl<Segment *>(measure, address, ambiguous);
}

const Segment *find_segment(const Measure &measure, const SegmentAddress &address, bool *ambiguous) {
    return find_segment_impl<const Segment *>(measure, address, ambiguous);
}

Error missing_segment(const SegmentAddress &address) {
    return {.code = ErrorCode::STALE_HANDLE,
            .message = loia::format("the {} segment no longer exists at this position", address.kind),
            .reason = Reason::STALE_SEGMENT};
}

Result<ResolvedSpannerSegment> resolve_spanner_segment(const MasterScore &master, const SpannerSegmentAddress &address) {
    const Result<ConstResolved> spanner = resolve(master, address.spanner);
    if (!spanner) return loia::Unexpected(spanner.error());
    if (!spanner->object->is_spanner()) {
        return fail(ErrorCode::INVALID_ARGUMENT, "a spanner segment address names a spanner");
    }
    const Spanner *sp = engrave::score::to_spanner(spanner->object);
    if (address.index < 0 || static_cast<loia::usize>(address.index) >= sp->nsegments()) {
        return loia::Unexpected(Error{.code = ErrorCode::STALE_HANDLE,
                                      .message = "the requested segment is outside the spanner",
                                      .reason = Reason::INDEX_OUT_OF_RANGE,
                                      .range = IndexRange{IndexRange::Kind::ELEMENT, address.index, sp->nsegments()}});
    }
    return ResolvedSpannerSegment{sp, static_cast<loia::u32>(address.index), engrave::score::spanner_segment_type(sp->type())};
}

template <typename ResultType>
static Result<ResultType> resolve_address_impl(auto &master, const Address &address) {
    return loia::visit(
        [&master](const auto &value) -> Result<ResultType> {
            using T = loia::decay_t<decltype(value)>;
            if constexpr (loia::SameAs<T, SegmentAddress>) {
                const auto measure = segment_measure(master, value);
                if (!measure) return loia::Unexpected(measure.error());
                if (auto valid = validate_segment_address(value); !valid) return loia::Unexpected(valid.error());
                if (auto *segment = find_segment(**measure, value)) return ResultType{segment, id_class(*segment) != IdClass::LAYOUT};
                return loia::Unexpected(missing_segment(value));
            } else if constexpr (loia::SameAs<T, PageAddress>) {
                const auto selected = select_score(master, value.score);
                if (!selected) return fail(ErrorCode::STALE_HANDLE, selected.error().message);
                return resolve_at<ResultType>((*selected)->pages(), value.index, "page");
            } else if constexpr (loia::SameAs<T, SystemAddress>) {
                const auto selected = select_score(master, value.score);
                if (!selected) return fail(ErrorCode::STALE_HANDLE, selected.error().message);
                const Result<ResultType> page = resolve_at<ResultType>((*selected)->pages(), value.page, "page");
                if (!page) return page;
                return resolve_at<ResultType>(engrave::score::to_page(page->object)->systems(), value.index, "system");
            } else {
                const Result<ResolvedSpannerSegment> segment = resolve_spanner_segment(master, value);
                if (!segment) return loia::Unexpected(segment.error());
                return fail(ErrorCode::INVALID_ARGUMENT, "spanner segments are read-only and do not resolve to a DOM object");
            }
        },
        address);
}

Result<Resolved> resolve(MasterScore &master, const Address &address) { return resolve_address_impl<Resolved>(master, address); }

Result<ConstResolved> resolve(const MasterScore &master, const Address &address) {
    return resolve_address_impl<ConstResolved>(master, address);
}

loia::Optional<Address> address_of(const EngravingObject &object) {
    if (object.type() == ElementType::SEGMENT) {
        const auto &segment = static_cast<const Segment &>(object);
        const Measure *measure = segment.measure();
        if (!measure || !measure->eid().is_valid()) return loia::nullopt;
        SegmentAddress address;
        address.measure = from_engine(measure->eid());
        const auto tick = address_tick(segment.tick());
        if (!tick) return loia::nullopt;
        address.tick = *tick;
        address.kind = segment_token(segment.segment_type());
        return Address{address};
    }
    if (object.type() == ElementType::PAGE) {
        const auto &page = static_cast<const Page &>(object);
        const Score *score = page.score();
        if (!score) return loia::nullopt;
        PageAddress address;
        address.score = selection_of(*score);
        address.index = static_cast<loia::i32>(score->page_idx(&page));
        return Address{address};
    }
    if (object.type() == ElementType::SYSTEM) {
        const auto &system = static_cast<const System &>(object);
        const Score *score = system.score();
        const Page *page = system.page();
        if (!score || !page) return loia::nullopt;
        SystemAddress address;
        address.score = selection_of(*score);
        address.page = static_cast<loia::i32>(score->page_idx(page));
        const auto &systems = page->systems();
        const auto index = loia::find(systems.begin(), systems.end(), &system);
        if (index == systems.end()) return loia::nullopt;
        address.index = static_cast<loia::i32>(index - systems.begin());
        return Address{address};
    }
    return loia::nullopt;
}

loia::Vec<Diagnostic> id_repairs(MasterScore &master) {
    const engrave::score::EIDRepairCount repairs = master.eid_register()->repairs();
    loia::Vec<Diagnostic> diagnostics;
    if (repairs.malformed > 0) {
        diagnostics.push_back({Severity::WARNING,
                               loia::format("{} element id(s) were malformed and ignored; those elements got new ids", repairs.malformed)});
    }
    if (repairs.duplicate > 0) {
        diagnostics.push_back(
            {Severity::WARNING, loia::format("{} element(s) shared an id with another; each got a new id", repairs.duplicate)});
    }
    return diagnostics;
}

} // namespace engrave
