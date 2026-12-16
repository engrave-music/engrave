// SPDX-License-Identifier: GPL-3.0-only
module engrave.score.editing;

import loia;
import engrave;
import engrave.score.types;
import engrave.score.dom;

namespace engrave::score {
namespace {

loia::Optional<Fraction> reduce_engine_fraction(loia::i64 num, loia::i64 den) {
    if (den <= 0) return loia::nullopt;
    // Taking the remainder first keeps INT64_MIN out of loia::gcd.
    const auto divisor = loia::gcd(num % den, den);
    num /= divisor;
    den /= divisor;
    if (num < loia::min_value<int>() || num > loia::max_value<int>() || den > loia::max_value<int>()) return loia::nullopt;
    return Fraction(static_cast<int>(num), static_cast<int>(den));
}

} // namespace

bool EditRests::has_authored_attachments(const Rest &target) {
    for (const auto *link : target.link_list()) {
        const auto *rest = to_rest(link);
        if (!rest->lyrics().empty() || !rest->el().empty() || rest->dead_slapped() || rest->authored_beam()) return true;
    }
    return false;
}

ChordRest *EditRests::covering(Measure &measure, const Fraction &tick, track_idx_t track) {
    EngravingItem *previous = nullptr;
    for (auto *segment = measure.first(SegmentType::CHORD_REST); segment && segment->tick() < tick;
         segment = segment->next(SegmentType::CHORD_REST)) {
        if (auto *item = segment->element(track)) previous = item;
    }
    if (!previous || !previous->is_chord_rest()) return nullptr;
    auto *rhythm = to_chord_rest(previous);
    return tick < rhythm->end_tick() ? rhythm : nullptr;
}

loia::Optional<Fraction> EditRests::split_duration(const Fraction &length, const Fraction &unit) {
    const auto offset = reduce_engine_fraction(length.numerator64(), length.denominator64());
    if (!offset) return loia::nullopt;
    const auto local = *offset / unit;
    const auto duration = reduce_engine_fraction(local.numerator64(), local.denominator64());
    // A rest can only be split at multiples of the shortest notated duration.
    const auto shortest = TDuration(DurationType::V_1024TH).fraction();
    if (!duration || shortest.denominator() % duration->denominator() != 0) return loia::nullopt;
    return duration;
}

engrave::Result<SplitRests> EditRests::split_at(Measure &measure, const Fraction &tick, track_idx_t track, Rest *covering, Tuplet *tuplet) {
    Score *score = measure.score();
    const Staff *staff = score->staff(track2staff(track));
    const auto begin = covering ? covering->tick() : measure.tick();
    const auto end = covering ? covering->end_tick() : measure.end_tick();
    const auto leading = split_duration(tick - begin, actual_ticks({1, 1}, tuplet, staff->time_stretch(begin)));
    const auto trailing = split_duration(end - tick, actual_ticks({1, 1}, tuplet, staff->time_stretch(tick)));
    if (!leading || !trailing)
        return loia::Unexpected(
            engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "the entry position does not split into notated rests"});
    // make_gap visits only the chord/rests at and after its start.
    const auto originals = covering ? covering->link_list() : SmallLinkList{};
    if (covering) score->remove_element_linked(covering);
    auto left = score->set_rests(begin, track, *leading, true, tuplet);
    if (left.empty())
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "the engine could not enter the leading rest"});
    auto right = score->set_rests(tick, track, *trailing, true, tuplet);
    if (right.empty())
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::EDIT_REJECTED, "the engine could not enter the trailing rest"});
    // Empty secondary voices normally start with implicit gaps. This split
    // authors the leading silence so normalization retains it as a rest.
    for (auto *rest : left) rest->set_gap(false);
    // The leading rest at the original onset inherits compatible dot overrides.
    // Appearance applies to every piece, independently on each linked staff.
    for (auto *owner : originals) {
        auto *original = to_rest(owner);
        for (const auto *side : loia::Array{&left, &right}) {
            for (auto *rest : *side) {
                auto *piece = original == covering ? rest : rest->find_linked_in_staff(original->staff());
                if (!piece) continue;
                if (rest == left.front())
                    score->master_score()->mutation_session()->carry(*original, *to_rest(piece));
                else {
                    piece->set_visible(original->visible());
                    piece->trigger_layout();
                    piece->set_color(original->color());
                    piece->trigger_layout();
                }
            }
        }
    }
    Segment *start_segment = right.front()->segment();
    return SplitRests{loia::move(left), loia::move(right), start_segment};
}

} // namespace engrave::score
